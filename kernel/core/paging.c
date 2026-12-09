#include "paging.h"
#include "pmm.h"
#include "string.h"

#define PAGE_PRESENT       0x001U
#define PAGE_WRITABLE      0x002U
#define PAGE_USER          0x004U
#define PAGE_LARGE         0x080U
#define PAGE_FRAME_MASK    0xFFFFF000U
#define PAGE_LARGE_MASK    0xFFC00000U
#define PAGE_DIRECTORY_LEN 1024U
#define PAGE_TABLE_LEN     1024U
#define CR0_PG             (1U << 31)
#define CR0_WP             (1U << 16)
#define CR4_PSE            (1U << 4)

struct paging_space {
    uint32_t* directory;
    bool      is_kernel;
};

static struct paging_space kernel_space;
static struct paging_space* current_space;
static bool paging_active;

static void* allocate_page(void) {
    void* page = kmalloc_aligned(PAGING_PAGE_SIZE, PAGING_PAGE_SIZE);
    if (!page) return NULL;
    uintptr_t address = (uintptr_t)page;
    if ((address & (PAGING_PAGE_SIZE - 1U)) != 0 || address > UINT32_MAX) {
        kfree_aligned(page);
        return NULL;
    }
    memset(page, 0, PAGING_PAGE_SIZE);
    return page;
}

static uint32_t page_physical_address(const void* page) {
    return (uint32_t)(uintptr_t)page & PAGE_FRAME_MASK;
}

static void flush_current_space(void) {
    if (!paging_active || !current_space || !current_space->directory) return;
#ifndef PAGING_TEST
    uint32_t directory = (uint32_t)(uintptr_t)current_space->directory;
    __asm__ volatile ("mov %0, %%cr3" : : "r"(directory) : "memory");
#endif
}

bool paging_user_address_valid(uint32_t address) {
    return address >= PAGING_USER_BASE && address < PAGING_USER_LIMIT;
}

bool paging_init(uint32_t cpu_features_edx) {
    if (paging_active) return true;
    if ((cpu_features_edx & PAGING_CPU_FEATURE_PSE) == 0) return false;

    uint32_t* directory = (uint32_t*)allocate_page();
    if (!directory) return false;

    /* Keep the current low-linked kernel, heap, framebuffer and MMIO pointers valid. */
    for (uint32_t i = 0; i < PAGE_DIRECTORY_LEN; ++i) {
        directory[i] = (i << 22) | PAGE_PRESENT | PAGE_WRITABLE | PAGE_LARGE;
    }

    kernel_space.directory = directory;
    kernel_space.is_kernel = true;

#ifndef PAGING_TEST
    uint32_t cr4;
    __asm__ volatile ("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= CR4_PSE;
    __asm__ volatile ("mov %0, %%cr4" : : "r"(cr4) : "memory");

    uint32_t cr3 = (uint32_t)(uintptr_t)directory;
    __asm__ volatile ("mov %0, %%cr3" : : "r"(cr3) : "memory");

    uint32_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= CR0_PG | CR0_WP;
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");
#endif

    current_space = &kernel_space;
    paging_active = true;
    return true;
}

bool paging_is_active(void) {
    return paging_active;
}

paging_space_t* paging_kernel_space(void) {
    return paging_active ? &kernel_space : NULL;
}

paging_space_t* paging_current_space(void) {
    return paging_active ? current_space : NULL;
}

paging_space_t* paging_space_create(void) {
    if (!paging_active || !kernel_space.directory) return NULL;

    struct paging_space* space = (struct paging_space*)kmalloc(sizeof(*space));
    if (!space) return NULL;
    memset(space, 0, sizeof(*space));

    space->directory = (uint32_t*)allocate_page();
    if (!space->directory) {
        kfree(space);
        return NULL;
    }
    memcpy(space->directory, kernel_space.directory, PAGING_PAGE_SIZE);
    space->is_kernel = false;
    return space;
}

bool paging_space_switch(paging_space_t* space) {
    if (!paging_active || !space || !space->directory) return false;
    if (space == current_space) return true;

#ifndef PAGING_TEST
    uint32_t directory = (uint32_t)(uintptr_t)space->directory;
    __asm__ volatile ("mov %0, %%cr3" : : "r"(directory) : "memory");
#endif
    current_space = space;
    return true;
}

static uint32_t* get_or_create_user_table(struct paging_space* space, uint32_t directory_index) {
    uint32_t entry = space->directory[directory_index];
    if ((entry & PAGE_PRESENT) == 0) return NULL;

    if ((entry & PAGE_LARGE) == 0) {
        if ((entry & PAGE_USER) == 0) return NULL;
        return (uint32_t*)(uintptr_t)(entry & PAGE_FRAME_MASK);
    }

    uint32_t* table = (uint32_t*)allocate_page();
    if (!table) return NULL;

    /* Preserve supervisor identity access for all untouched pages in this 4 MiB region. */
    uint32_t physical_base = entry & PAGE_LARGE_MASK;
    for (uint32_t i = 0; i < PAGE_TABLE_LEN; ++i) {
        table[i] = (physical_base + i * PAGING_PAGE_SIZE) | PAGE_PRESENT | PAGE_WRITABLE;
    }

    uint32_t table_physical = page_physical_address(table);
    space->directory[directory_index] = table_physical | PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER;
    if (space == current_space) flush_current_space();
    return table;
}

bool paging_space_map_user_page(paging_space_t* space, uint32_t virtual_address,
                                const void* initial_data, uint32_t initial_size,
                                uint32_t flags) {
    if (!paging_active || !space || !space->directory || space->is_kernel ||
        !paging_user_address_valid(virtual_address) ||
        (virtual_address & (PAGING_PAGE_SIZE - 1U)) != 0 ||
        initial_size > PAGING_PAGE_SIZE || (initial_size != 0 && !initial_data) ||
        (flags & ~PAGING_USER_PAGE_WRITE) != 0) {
        return false;
    }

    void* frame = allocate_page();
    if (!frame) return false;
    if (initial_size) memcpy(frame, initial_data, initial_size);

    uint32_t directory_index = virtual_address >> 22;
    uint32_t table_index = (virtual_address >> 12) & 0x3FFU;
    uint32_t* table = get_or_create_user_table(space, directory_index);
    if (!table) {
        kfree_aligned(frame);
        return false;
    }

    uint32_t* page_entry = &table[table_index];
    if ((*page_entry & (PAGE_PRESENT | PAGE_USER)) == (PAGE_PRESENT | PAGE_USER)) {
        kfree_aligned(frame);
        return false;
    }

    *page_entry = page_physical_address(frame) | PAGE_PRESENT | PAGE_USER;
    if (flags & PAGING_USER_PAGE_WRITE) *page_entry |= PAGE_WRITABLE;
    if (space == current_space) flush_current_space();
    return true;
}

bool paging_space_query_page(const paging_space_t* space, uint32_t virtual_address,
                             bool* user, bool* writable) {
    if (user) *user = false;
    if (writable) *writable = false;
    if (!paging_active || !space || !space->directory) return false;

    uint32_t directory_entry = space->directory[virtual_address >> 22];
    if ((directory_entry & PAGE_PRESENT) == 0) return false;

    if (directory_entry & PAGE_LARGE) {
        if (user) *user = (directory_entry & PAGE_USER) != 0;
        if (writable) *writable = (directory_entry & PAGE_WRITABLE) != 0;
        return true;
    }

    const uint32_t* table = (const uint32_t*)(uintptr_t)(directory_entry & PAGE_FRAME_MASK);
    uint32_t page_entry = table[(virtual_address >> 12) & 0x3FFU];
    if ((page_entry & PAGE_PRESENT) == 0) return false;

    /* x86 requires permission at both levels; a user PTE under a supervisor PDE is not user. */
    if (user) {
        *user = (directory_entry & PAGE_USER) != 0 && (page_entry & PAGE_USER) != 0;
    }
    if (writable) {
        *writable = (directory_entry & PAGE_WRITABLE) != 0 &&
            (page_entry & PAGE_WRITABLE) != 0;
    }
    return true;
}

bool paging_space_query_user_page(const paging_space_t* space, uint32_t virtual_address,
                                  bool* writable) {
    bool user = false;
    bool page_writable = false;
    if (!paging_user_address_valid(virtual_address) ||
        !paging_space_query_page(space, virtual_address, &user, &page_writable) || !user) {
        if (writable) *writable = false;
        return false;
    }
    if (writable) *writable = page_writable;
    return true;
}

bool paging_space_unmap_user_page(paging_space_t* space, uint32_t virtual_address) {
    if (!paging_active || !space || !space->directory || space->is_kernel ||
        !paging_user_address_valid(virtual_address) ||
        (virtual_address & (PAGING_PAGE_SIZE - 1U)) != 0) {
        return false;
    }

    uint32_t directory_index = virtual_address >> 22;
    uint32_t table_index = (virtual_address >> 12) & 0x3FFU;
    uint32_t directory_entry = space->directory[directory_index];
    if ((directory_entry & (PAGE_PRESENT | PAGE_USER | PAGE_LARGE)) !=
        (PAGE_PRESENT | PAGE_USER)) {
        return false;
    }

    uint32_t* table = (uint32_t*)(uintptr_t)(directory_entry & PAGE_FRAME_MASK);
    uint32_t page_entry = table[table_index];
    if ((page_entry & (PAGE_PRESENT | PAGE_USER)) != (PAGE_PRESENT | PAGE_USER)) return false;

    /* Drop the user translation before returning its physical page to the heap. */
    table[table_index] = (virtual_address & PAGE_FRAME_MASK) | PAGE_PRESENT | PAGE_WRITABLE;
    if (space == current_space) flush_current_space();
    kfree_aligned((void*)(uintptr_t)(page_entry & PAGE_FRAME_MASK));

    bool has_user_pages = false;
    for (uint32_t i = 0; i < PAGE_TABLE_LEN; ++i) {
        if ((table[i] & (PAGE_PRESENT | PAGE_USER)) == (PAGE_PRESENT | PAGE_USER)) {
            has_user_pages = true;
            break;
        }
    }
    if (!has_user_pages) {
        uint32_t identity_large_page = (directory_index << 22) |
            PAGE_PRESENT | PAGE_WRITABLE | PAGE_LARGE;
        space->directory[directory_index] = identity_large_page;
        if (space == current_space) flush_current_space();
        kfree_aligned(table);
    }
    return true;
}

void paging_space_destroy(paging_space_t* space) {
    if (!space || space->is_kernel || !space->directory) return;
    if (space == current_space && !paging_space_switch(&kernel_space)) return;

    const uint32_t first = PAGING_USER_BASE >> 22;
    const uint32_t limit = PAGING_USER_LIMIT >> 22;
    for (uint32_t directory_index = first; directory_index < limit; ++directory_index) {
        uint32_t directory_entry = space->directory[directory_index];
        if ((directory_entry & (PAGE_PRESENT | PAGE_USER | PAGE_LARGE)) !=
            (PAGE_PRESENT | PAGE_USER)) {
            continue;
        }

        uint32_t* table = (uint32_t*)(uintptr_t)(directory_entry & PAGE_FRAME_MASK);
        for (uint32_t i = 0; i < PAGE_TABLE_LEN; ++i) {
            uint32_t page_entry = table[i];
            if ((page_entry & (PAGE_PRESENT | PAGE_USER)) == (PAGE_PRESENT | PAGE_USER)) {
                kfree_aligned((void*)(uintptr_t)(page_entry & PAGE_FRAME_MASK));
            }
        }
        kfree_aligned(table);
    }

    kfree_aligned(space->directory);
    space->directory = NULL;
    kfree(space);
}
