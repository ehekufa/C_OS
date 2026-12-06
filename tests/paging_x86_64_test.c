#include "paging.h"
#include "pmm.h"
#include "string.h"

#include <stdlib.h>

/* Hosted fixture for the x86-64 bootstrap's low identity-mapped page tables. */
extern void* mmap(void* address, size_t length, int protection, int flags, int fd, long offset);
extern int munmap(void* address, size_t length);

#define TEST_PROT_READ       0x1
#define TEST_PROT_WRITE      0x2
#define TEST_MAP_PRIVATE     0x02
#define TEST_MAP_ANONYMOUS   0x20
#define TEST_MAP_32BIT       0x40
#define PAGE_PRESENT         0x001ULL
#define PAGE_WRITABLE        0x002ULL
#define PAGE_LARGE           0x080ULL
#define TEST_PAGE_ENTRIES    512U

uint64_t pml4_table[TEST_PAGE_ENTRIES] __attribute__((aligned(PAGING_PAGE_SIZE)));
static uint64_t test_pdpt[TEST_PAGE_ENTRIES] __attribute__((aligned(PAGING_PAGE_SIZE)));
static uint64_t test_kernel_pd[TEST_PAGE_ENTRIES] __attribute__((aligned(PAGING_PAGE_SIZE)));

void* kmalloc(size_t size) { return malloc(size); }
void kfree(void* ptr) { free(ptr); }

void* kmalloc_aligned(size_t size, size_t alignment) {
    if (size != PAGING_PAGE_SIZE || alignment != PAGING_PAGE_SIZE) return NULL;
    void* page = mmap(NULL, size, TEST_PROT_READ | TEST_PROT_WRITE,
                      TEST_MAP_PRIVATE | TEST_MAP_ANONYMOUS | TEST_MAP_32BIT, -1, 0);
    if (page == (void*)(intptr_t)-1 ||
        ((uintptr_t)page & (alignment - 1U)) != 0 ||
        (uintptr_t)page + size > UINT32_MAX) {
        if (page != (void*)(intptr_t)-1) munmap(page, size);
        return NULL;
    }
    return page;
}

void kfree_aligned(void* ptr) {
    if (ptr) munmap(ptr, PAGING_PAGE_SIZE);
}

#define REQUIRE(condition, code) do { if (!(condition)) return (code); } while (0)

static void setup_boot_tables(void) {
    memset(pml4_table, 0, sizeof(pml4_table));
    memset(test_pdpt, 0, sizeof(test_pdpt));
    for (uint32_t i = 0; i < TEST_PAGE_ENTRIES; ++i) {
        uint64_t physical = 0x40000000ULL + (uint64_t)i * 0x200000ULL;
        test_kernel_pd[i] = physical | PAGE_PRESENT | PAGE_WRITABLE | PAGE_LARGE;
    }

    pml4_table[0] = ((uintptr_t)test_pdpt & 0x000FFFFFFFFFF000ULL) |
                    PAGE_PRESENT | PAGE_WRITABLE;
    test_pdpt[1] = ((uintptr_t)test_kernel_pd & 0x000FFFFFFFFFF000ULL) |
                   PAGE_PRESENT | PAGE_WRITABLE;
}

int main(void) {
    static const uint8_t initial[] = {0x55, 0x00, 0xAA, 0x7F, 0x13};
    bool user = false;
    bool writable = false;

    setup_boot_tables();
    REQUIRE(!paging_is_active(), 1);
    REQUIRE(paging_init(0), 2); /* Long mode's PAE bootstrap is already active. */
    REQUIRE(paging_is_active(), 3);
    REQUIRE(paging_user_address_valid(PAGING_USER_BASE), 4);
    REQUIRE(!paging_user_address_valid(PAGING_USER_BASE - 1U), 5);
    REQUIRE(!paging_user_address_valid(PAGING_USER_LIMIT), 6);

    paging_space_t* kernel = paging_kernel_space();
    REQUIRE(kernel != NULL && paging_current_space() == kernel, 7);
    REQUIRE(paging_space_query_page(kernel, PAGING_USER_BASE, &user, &writable), 8);
    REQUIRE(!user && writable, 9);
    REQUIRE(!paging_space_map_user_page(kernel, PAGING_USER_BASE, initial,
                                         sizeof(initial), PAGING_USER_PAGE_WRITE), 10);

    paging_space_t* space = paging_space_create();
    REQUIRE(space != NULL, 11);
    REQUIRE(paging_space_query_page(space, PAGING_USER_BASE, &user, &writable), 12);
    REQUIRE(!user && writable, 13); /* Inherited large identity mapping remains supervisor-only. */
    REQUIRE(!paging_space_query_user_page(space, PAGING_USER_BASE, &writable), 14);
    REQUIRE(!paging_space_query_user_page(space, PAGING_USER_LIMIT, &writable), 47);

    REQUIRE(paging_space_map_user_page(space, PAGING_USER_BASE, initial, sizeof(initial),
                                       PAGING_USER_PAGE_WRITE), 15);
    REQUIRE(paging_space_query_user_page(space, PAGING_USER_BASE + 7U, &writable), 16);
    REQUIRE(writable, 17);
    REQUIRE(!paging_space_query_user_page(space, PAGING_USER_BASE + PAGING_PAGE_SIZE,
                                          &writable), 18);
    REQUIRE(!writable, 19);
    REQUIRE(paging_space_query_page(space, PAGING_USER_BASE + PAGING_PAGE_SIZE,
                                    &user, &writable), 20);
    REQUIRE(!user && writable, 21);

    paging_space_t* other = paging_space_create();
    REQUIRE(other != NULL, 22);
    REQUIRE(paging_space_map_user_page(other, PAGING_USER_BASE, initial,
                                       sizeof(initial), 0), 23);
    REQUIRE(paging_space_query_user_page(other, PAGING_USER_BASE, &writable), 24);
    REQUIRE(!writable, 25);
    REQUIRE(paging_space_query_user_page(space, PAGING_USER_BASE, &writable) && writable, 26);
    paging_space_destroy(other);

    const uint32_t read_only = PAGING_USER_BASE + 3U * PAGING_PAGE_SIZE;
    REQUIRE(paging_space_map_user_page(space, read_only, NULL, 0, 0), 27);
    REQUIRE(paging_space_query_user_page(space, read_only, &writable), 28);
    REQUIRE(!writable, 29);
    REQUIRE(!paging_space_map_user_page(space, read_only, NULL, 0, 0), 30);
    REQUIRE(!paging_space_map_user_page(space, PAGING_USER_BASE + 1U, initial,
                                         sizeof(initial), 0), 31);
    REQUIRE(!paging_space_map_user_page(space, PAGING_USER_LIMIT, initial,
                                         sizeof(initial), 0), 32);
    REQUIRE(!paging_space_map_user_page(space, PAGING_USER_BASE, NULL, 1, 0), 33);
    REQUIRE(!paging_space_map_user_page(space, PAGING_USER_BASE,
                                         initial, sizeof(initial), 0x02U), 34);

    REQUIRE(paging_space_unmap_user_page(space, PAGING_USER_BASE), 35);
    REQUIRE(!paging_space_query_user_page(space, PAGING_USER_BASE, NULL), 36);
    REQUIRE(paging_space_query_page(space, PAGING_USER_BASE, &user, &writable), 37);
    REQUIRE(!user && writable, 38); /* Unmapped user PTE falls back to supervisor identity map. */
    REQUIRE(!paging_space_unmap_user_page(space, PAGING_USER_BASE), 39);
    REQUIRE(paging_space_unmap_user_page(space, read_only), 40);

    const uint32_t active = PAGING_USER_BASE + 4U * PAGING_PAGE_SIZE;
    REQUIRE(paging_space_map_user_page(space, active, initial, sizeof(initial),
                                       PAGING_USER_PAGE_WRITE), 41);
    REQUIRE(paging_space_switch(space), 42);
    REQUIRE(paging_current_space() == space, 43);
    paging_space_destroy(space);
    REQUIRE(paging_current_space() == kernel, 44);
    REQUIRE(!paging_space_switch(NULL), 45);
    paging_space_destroy(kernel); /* The bootstrap PML4 is never freed. */
    REQUIRE(paging_current_space() == kernel, 46);
    return 0;
}
