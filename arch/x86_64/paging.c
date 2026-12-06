#include "paging.h"
#include "pmm.h"
#include "string.h"

#define PAGE_PRESENT       0x001ULL
#define PAGE_WRITABLE      0x002ULL
#define PAGE_USER          0x004ULL
#define PAGE_LARGE         0x080ULL
#define PAGE_ADDRESS_MASK  0x000FFFFFFFFFF000ULL
#define PAGE_LARGE_MASK    0x000FFFFFFFE00000ULL
#define PAGE_ENTRIES       512U
#define CR0_WRITE_PROTECT  (1ULL << 16)
#define PML4_INDEX(address) (((uint64_t)(address) >> 39) & 0x1FFU)
#define PDPT_INDEX(address) (((uint64_t)(address) >> 30) & 0x1FFU)
#define PD_INDEX(address)   (((uint64_t)(address) >> 21) & 0x1FFU)
#define PT_INDEX(address)   (((uint64_t)(address) >> 12) & 0x1FFU)

struct paging_space {
    uint64_t* pml4;
    uint64_t* pdpt;
    uint64_t* user_pd;
    bool is_kernel;
};

static struct paging_space kernel_space;
static struct paging_space* current_space;
static bool paging_active;

extern uint64_t pml4_table[];

static uint64_t page_physical_address(const void* page) {
    return (uint64_t)(uintptr_t)page & PAGE_ADDRESS_MASK;
}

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

static void flush_current_space(void) {
#ifdef PAGING_TEST
    return;
#else
    if (!paging_active || !current_space || !current_space->pml4) return;
    uint64_t root = page_physical_address(current_space->pml4);
    __asm__ volatile ("mov %0, %%cr3" : : "r"(root) : "memory");
#endif
}

bool paging_init(uint32_t cpu_features_edx) {
    (void)cpu_features_edx;
    if (paging_active) return true;
    if ((pml4_table[0] & PAGE_PRESENT) == 0) return false;

    kernel_space.pml4 = pml4_table;
    kernel_space.pdpt = (uint64_t*)(uintptr_t)(pml4_table[0] & PAGE_ADDRESS_MASK);
    if (!kernel_space.pdpt ||
        (kernel_space.pdpt[1] & PAGE_PRESENT) == 0 ||
        (kernel_space.pdpt[1] & PAGE_LARGE) != 0) {
        memset(&kernel_space, 0, sizeof(kernel_space));
        return false;
    }
    kernel_space.user_pd = (uint64_t*)(uintptr_t)(kernel_space.pdpt[1] & PAGE_ADDRESS_MASK);
    kernel_space.is_kernel = true;
    current_space = &kernel_space;
#ifndef PAGING_TEST
    uint64_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= CR0_WRITE_PROTECT;
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");
#endif
    paging_active = true;
    return true;
}

bool paging_is_active(void) { return paging_active; }

bool paging_user_address_valid(uint32_t address) {
    return address >= PAGING_USER_BASE && address < PAGING_USER_LIMIT;
}

paging_space_t* paging_kernel_space(void) {
    return paging_active ? &kernel_space : NULL;
}

paging_space_t* paging_current_space(void) {
    return paging_active ? current_space : NULL;
}

paging_space_t* paging_space_create(void) {
    if (!paging_active || !kernel_space.pml4 || !kernel_space.pdpt || !kernel_space.user_pd)
        return NULL;

    struct paging_space* space = (struct paging_space*)kmalloc(sizeof(*space));
    if (!space) return NULL;
    memset(space, 0, sizeof(*space));

    space->pml4 = (uint64_t*)allocate_page();
    space->pdpt = (uint64_t*)allocate_page();
    space->user_pd = (uint64_t*)allocate_page();
    if (!space->pml4 || !space->pdpt || !space->user_pd) {
        if (space->user_pd) kfree_aligned(space->user_pd);
        if (space->pdpt) kfree_aligned(space->pdpt);
        if (space->pml4) kfree_aligned(space->pml4);
        kfree(space);
        return NULL;
    }

    memcpy(space->pml4, kernel_space.pml4, PAGING_PAGE_SIZE);
    memcpy(space->pdpt, kernel_space.pdpt, PAGING_PAGE_SIZE);
    memcpy(space->user_pd, kernel_space.user_pd, PAGING_PAGE_SIZE);

    /* Keep identity mappings supervisor-only, except pages explicitly mapped for the user. */
    space->pml4[PML4_INDEX(PAGING_USER_BASE)] =
        page_physical_address(space->pdpt) | PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER;
    space->pdpt[PDPT_INDEX(PAGING_USER_BASE)] =
        page_physical_address(space->user_pd) | PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER;
    space->is_kernel = false;
    return space;
}

bool paging_space_switch(paging_space_t* space) {
    if (!paging_active || !space || !space->pml4) return false;
    if (space == current_space) return true;

#ifndef PAGING_TEST
    uint64_t root = page_physical_address(space->pml4);
    __asm__ volatile ("mov %0, %%cr3" : : "r"(root) : "memory");
#endif
    current_space = space;
    return true;
}

static uint64_t* get_or_create_user_table(struct paging_space* space, uint32_t address) {
    if (!space || space->is_kernel || !paging_user_address_valid(address) ||
        PML4_INDEX(address) != PML4_INDEX(PAGING_USER_BASE) ||
        PDPT_INDEX(address) != PDPT_INDEX(PAGING_USER_BASE)) return NULL;

    uint64_t* pd = space->user_pd;
    uint32_t pd_index = (uint32_t)PD_INDEX(address);
    uint64_t entry = pd[pd_index];
    if ((entry & PAGE_PRESENT) == 0) return NULL;

    if (entry & PAGE_LARGE) {
        uint64_t* table = (uint64_t*)allocate_page();
        if (!table) return NULL;
        uint64_t physical_base = entry & PAGE_LARGE_MASK;
        for (uint32_t i = 0; i < PAGE_ENTRIES; ++i) {
            table[i] = (physical_base + (uint64_t)i * PAGING_PAGE_SIZE) |
                       PAGE_PRESENT | PAGE_WRITABLE;
        }
        pd[pd_index] = page_physical_address(table) |
                       PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER;
        if (space == current_space) flush_current_space();
        return table;
    }

    if ((entry & PAGE_USER) == 0) return NULL;
    return (uint64_t*)(uintptr_t)(entry & PAGE_ADDRESS_MASK);
}

bool paging_space_map_user_page(paging_space_t* space, uint32_t virtual_address,
                                const void* initial_data, uint32_t initial_size,
                                uint32_t flags) {
    if (!paging_active || !space || !space->pml4 || space->is_kernel ||
        !paging_user_address_valid(virtual_address) ||
        (virtual_address & (PAGING_PAGE_SIZE - 1U)) != 0 ||
        initial_size > PAGING_PAGE_SIZE || (initial_size != 0 && !initial_data) ||
        (flags & ~PAGING_USER_PAGE_WRITE) != 0) return false;

    uint64_t* table = get_or_create_user_table(space, virtual_address);
    if (!table) return false;
    uint64_t* page_entry = &table[PT_INDEX(virtual_address)];
    if ((*page_entry & (PAGE_PRESENT | PAGE_USER)) == (PAGE_PRESENT | PAGE_USER)) return false;

    void* frame = allocate_page();
    if (!frame) return false;
    if (initial_size) memcpy(frame, initial_data, initial_size);

    *page_entry = page_physical_address(frame) | PAGE_PRESENT | PAGE_USER;
    if (flags & PAGING_USER_PAGE_WRITE) *page_entry |= PAGE_WRITABLE;
    if (space == current_space) flush_current_space();
    return true;
}

bool paging_space_query_page(const paging_space_t* space, uint32_t virtual_address,
                             bool* user, bool* writable) {
    if (user) *user = false;
    if (writable) *writable = false;
    if (!paging_active || !space || !space->pml4) return false;

    uint64_t pml4_entry = space->pml4[PML4_INDEX(virtual_address)];
    if ((pml4_entry & PAGE_PRESENT) == 0) return false;
    uint64_t* pdpt = (uint64_t*)(uintptr_t)(pml4_entry & PAGE_ADDRESS_MASK);
    uint64_t pdpt_entry = pdpt[PDPT_INDEX(virtual_address)];
    if ((pdpt_entry & PAGE_PRESENT) == 0) return false;

    bool user_access = ((pml4_entry & PAGE_USER) != 0) &&
                       ((pdpt_entry & PAGE_USER) != 0);
    bool writable_access = ((pml4_entry & PAGE_WRITABLE) != 0) &&
                           ((pdpt_entry & PAGE_WRITABLE) != 0);
    if (pdpt_entry & PAGE_LARGE) {
        if (user) *user = user_access;
        if (writable) *writable = writable_access;
        return true;
    }

    uint64_t* pd = (uint64_t*)(uintptr_t)(pdpt_entry & PAGE_ADDRESS_MASK);
    uint64_t pd_entry = pd[PD_INDEX(virtual_address)];
    if ((pd_entry & PAGE_PRESENT) == 0) return false;
    user_access = user_access && ((pd_entry & PAGE_USER) != 0);
    writable_access = writable_access && ((pd_entry & PAGE_WRITABLE) != 0);
    if (pd_entry & PAGE_LARGE) {
        if (user) *user = user_access;
        if (writable) *writable = writable_access;
        return true;
    }

    uint64_t* table = (uint64_t*)(uintptr_t)(pd_entry & PAGE_ADDRESS_MASK);
    uint64_t page_entry = table[PT_INDEX(virtual_address)];
    if ((page_entry & PAGE_PRESENT) == 0) return false;
    if (user) *user = user_access && ((page_entry & PAGE_USER) != 0);
    if (writable) *writable = writable_access && ((page_entry & PAGE_WRITABLE) != 0);
    return true;
}

bool paging_space_query_user_page(const paging_space_t* space, uint32_t virtual_address,
                                  bool* writable) {
    bool user = false;
    bool can_write = false;
    if (!paging_user_address_valid(virtual_address) ||
        !paging_space_query_page(space, virtual_address, &user, &can_write) || !user) {
        if (writable) *writable = false;
        return false;
    }
    if (writable) *writable = can_write;
    return true;
}

bool paging_space_unmap_user_page(paging_space_t* space, uint32_t virtual_address) {
    if (!paging_active || !space || space->is_kernel ||
        !paging_user_address_valid(virtual_address) ||
        (virtual_address & (PAGING_PAGE_SIZE - 1U)) != 0) return false;

    uint32_t pd_index = (uint32_t)PD_INDEX(virtual_address);
    uint64_t pd_entry = space->user_pd[pd_index];
    if ((pd_entry & (PAGE_PRESENT | PAGE_USER | PAGE_LARGE)) !=
        (PAGE_PRESENT | PAGE_USER)) return false;

    uint64_t* table = (uint64_t*)(uintptr_t)(pd_entry & PAGE_ADDRESS_MASK);
    uint64_t* entry = &table[PT_INDEX(virtual_address)];
    if ((*entry & (PAGE_PRESENT | PAGE_USER)) != (PAGE_PRESENT | PAGE_USER)) return false;

    uint64_t frame = *entry & PAGE_ADDRESS_MASK;
    *entry = ((uint64_t)virtual_address & PAGE_ADDRESS_MASK) |
             PAGE_PRESENT | PAGE_WRITABLE;
    if (space == current_space) flush_current_space();
    kfree_aligned((void*)(uintptr_t)frame);

    bool has_user_pages = false;
    for (uint32_t i = 0; i < PAGE_ENTRIES; ++i) {
        if ((table[i] & (PAGE_PRESENT | PAGE_USER)) == (PAGE_PRESENT | PAGE_USER)) {
            has_user_pages = true;
            break;
        }
    }
    if (!has_user_pages) {
        space->user_pd[pd_index] = ((uint64_t)virtual_address & PAGE_LARGE_MASK) |
                                   PAGE_PRESENT | PAGE_WRITABLE | PAGE_LARGE;
        if (space == current_space) flush_current_space();
        kfree_aligned(table);
    }
    return true;
}

void paging_space_destroy(paging_space_t* space) {
    if (!space || space->is_kernel) return;
    if (space == current_space && !paging_space_switch(&kernel_space)) return;

    if (space->user_pd) {
        for (uint32_t i = 0; i < PAGE_ENTRIES; ++i) {
            uint64_t pd_entry = space->user_pd[i];
            if ((pd_entry & PAGE_PRESENT) == 0 || (pd_entry & PAGE_LARGE) != 0) continue;
            uint64_t* table = (uint64_t*)(uintptr_t)(pd_entry & PAGE_ADDRESS_MASK);
            for (uint32_t j = 0; j < PAGE_ENTRIES; ++j) {
                uint64_t page_entry = table[j];
                if ((page_entry & (PAGE_PRESENT | PAGE_USER)) == (PAGE_PRESENT | PAGE_USER)) {
                    kfree_aligned((void*)(uintptr_t)(page_entry & PAGE_ADDRESS_MASK));
                }
            }
            kfree_aligned(table);
        }
        kfree_aligned(space->user_pd);
    }
    if (space->pdpt) kfree_aligned(space->pdpt);
    if (space->pml4) kfree_aligned(space->pml4);
    kfree(space);
}
