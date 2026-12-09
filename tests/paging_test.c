#include "paging.h"
#include "pmm.h"
#include "string.h"

/* Linux low-address mappings model i386 physical pages for this hosted test. */
extern void* mmap(void* address, size_t length, int protection, int flags, int fd, long offset);
extern int munmap(void* address, size_t length);

#define TEST_PROT_READ       0x1
#define TEST_PROT_WRITE      0x2
#define TEST_MAP_PRIVATE     0x02
#define TEST_MAP_ANONYMOUS   0x20
#define TEST_MAP_32BIT       0x40

typedef struct test_alloc_header {
    size_t mapping_size;
    size_t requested_size;
} test_alloc_header_t;

static size_t page_round_up(size_t size) {
    return (size + PAGING_PAGE_SIZE - 1U) & ~(size_t)(PAGING_PAGE_SIZE - 1U);
}

void* kmalloc(size_t size) {
    if (size == 0 || size > (size_t)-1 - sizeof(test_alloc_header_t)) return NULL;
    size_t mapping_size = page_round_up(size + sizeof(test_alloc_header_t));
    void* base = mmap(NULL, mapping_size, TEST_PROT_READ | TEST_PROT_WRITE,
                      TEST_MAP_PRIVATE | TEST_MAP_ANONYMOUS | TEST_MAP_32BIT, -1, 0);
    if (base == (void*)(intptr_t)-1) return NULL;
    if ((uintptr_t)base + mapping_size > UINT32_MAX) {
        munmap(base, mapping_size);
        return NULL;
    }

    test_alloc_header_t* header = (test_alloc_header_t*)base;
    header->mapping_size = mapping_size;
    header->requested_size = size;
    return (uint8_t*)base + sizeof(*header);
}

void* kmalloc_aligned(size_t size, size_t alignment) {
    if (alignment < 16U) alignment = 16U;
    if ((alignment & (alignment - 1U)) != 0 ||
        size > (size_t)-1 - alignment - sizeof(void*)) {
        return NULL;
    }
    void* raw = kmalloc(size + alignment + sizeof(void*));
    if (!raw) return NULL;
    uintptr_t aligned = ((uintptr_t)raw + sizeof(void*) + alignment - 1U) &
        ~(uintptr_t)(alignment - 1U);
    ((void**)aligned)[-1] = raw;
    return (void*)aligned;
}

void* kcalloc(size_t count, size_t size) {
    if (size && count > (size_t)-1 / size) return NULL;
    size_t total = count * size;
    void* ptr = kmalloc(total);
    if (ptr) memset(ptr, 0, total);
    return ptr;
}

void* krealloc(void* ptr, size_t new_size) {
    if (!ptr) return kmalloc(new_size);
    if (new_size == 0) {
        kfree(ptr);
        return NULL;
    }
    test_alloc_header_t* header = (test_alloc_header_t*)((uint8_t*)ptr - sizeof(*header));
    void* next = kmalloc(new_size);
    if (!next) return NULL;
    size_t copy_size = header->requested_size < new_size ? header->requested_size : new_size;
    memcpy(next, ptr, copy_size);
    kfree(ptr);
    return next;
}

void kfree(void* ptr) {
    if (!ptr) return;
    test_alloc_header_t* header = (test_alloc_header_t*)((uint8_t*)ptr - sizeof(*header));
    munmap(header, header->mapping_size);
}

void kfree_aligned(void* ptr) {
    if (ptr) kfree(((void**)ptr)[-1]);
}

#define REQUIRE(condition, code) do { if (!(condition)) return (code); } while (0)

int main(void) {
    static const uint8_t initial[] = {0x55, 0x00, 0xAA, 0x7F, 0x13};
    bool writable = false;

    REQUIRE(!paging_is_active(), 1);
    REQUIRE(!paging_init(0), 2); /* No PSE means leave the kernel in its current mode. */
    REQUIRE(!paging_is_active(), 3);
    REQUIRE(paging_space_create() == NULL, 4);

    REQUIRE(paging_user_address_valid(PAGING_USER_BASE), 5);
    REQUIRE(!paging_user_address_valid(PAGING_USER_BASE - 1U), 6);
    REQUIRE(!paging_user_address_valid(PAGING_USER_LIMIT), 7);
    REQUIRE(paging_init(PAGING_CPU_FEATURE_PSE), 8);
    REQUIRE(paging_is_active(), 9);

    paging_space_t* kernel = paging_kernel_space();
    REQUIRE(kernel && paging_current_space() == kernel, 10);
    REQUIRE(!paging_space_map_user_page(kernel, PAGING_USER_BASE, initial,
                                         sizeof(initial), PAGING_USER_PAGE_WRITE), 11);

    paging_space_t* space = paging_space_create();
    REQUIRE(space != NULL, 12);
    REQUIRE(!paging_space_query_user_page(space, PAGING_USER_BASE, &writable), 13);

    /* Match the boot smoke image: user code at BASE, next identity page stays supervisor. */
    const uint32_t code_page = PAGING_USER_BASE;
    REQUIRE(paging_space_map_user_page(space, code_page, initial, sizeof(initial),
                                       PAGING_USER_PAGE_WRITE), 14);
    REQUIRE(paging_space_query_user_page(space, code_page + 7U, &writable), 15);
    REQUIRE(writable, 16);
    REQUIRE(!paging_space_query_user_page(space, code_page + PAGING_PAGE_SIZE, &writable), 47);
    REQUIRE(!writable, 48);
    bool page_user = true;
    REQUIRE(paging_space_query_page(space, code_page + PAGING_PAGE_SIZE,
                                    &page_user, &writable), 49);
    REQUIRE(!page_user && writable, 50); /* Present supervisor identity PTE -> PF error bit 0 is set. */
    REQUIRE(!paging_space_query_user_page(space, code_page - 1U, NULL), 17);
    REQUIRE(!paging_space_map_user_page(space, code_page, initial, sizeof(initial), 0), 18);

    /* The same virtual address has independent permissions in a different space. */
    paging_space_t* other_space = paging_space_create();
    REQUIRE(other_space != NULL, 36);
    REQUIRE(paging_space_map_user_page(other_space, code_page, initial, sizeof(initial), 0), 37);
    REQUIRE(paging_space_query_user_page(other_space, code_page, &writable), 38);
    REQUIRE(!writable, 39);
    REQUIRE(paging_space_query_user_page(space, code_page, &writable) && writable, 40);
    paging_space_destroy(other_space);
    REQUIRE(paging_space_query_user_page(space, code_page, &writable) && writable, 41);

    const uint32_t read_only_page = PAGING_USER_BASE + 3U * PAGING_PAGE_SIZE;
    REQUIRE(paging_space_map_user_page(space, read_only_page, NULL, 0, 0), 42);
    REQUIRE(paging_space_query_user_page(space, read_only_page, &writable), 43);
    REQUIRE(!writable, 44);

    REQUIRE(!paging_space_map_user_page(space, code_page + 1U, initial, sizeof(initial), 0), 19);
    REQUIRE(!paging_space_map_user_page(space, PAGING_USER_LIMIT, initial, sizeof(initial), 0), 20);
    REQUIRE(!paging_space_map_user_page(space, PAGING_USER_BASE - PAGING_PAGE_SIZE,
                                         initial, sizeof(initial), 0), 21);
    REQUIRE(!paging_space_map_user_page(space, code_page + PAGING_PAGE_SIZE, initial,
                                         PAGING_PAGE_SIZE + 1U, 0), 22);
    REQUIRE(!paging_space_map_user_page(space, code_page + PAGING_PAGE_SIZE, NULL, 1, 0), 23);
    REQUIRE(!paging_space_map_user_page(space, code_page + PAGING_PAGE_SIZE, NULL, 0, 0x02U), 24);

    REQUIRE(paging_space_unmap_user_page(space, code_page), 25);
    REQUIRE(!paging_space_query_user_page(space, code_page, NULL), 26);
    REQUIRE(paging_space_query_user_page(space, read_only_page, &writable) && !writable, 27);
    REQUIRE(!paging_space_unmap_user_page(space, code_page), 28);
    REQUIRE(paging_space_unmap_user_page(space, read_only_page), 29);
    REQUIRE(!paging_space_query_user_page(space, read_only_page, NULL), 30);

    const uint32_t active_page = PAGING_USER_BASE + 4U * PAGING_PAGE_SIZE;
    REQUIRE(paging_space_map_user_page(space, active_page, initial, sizeof(initial),
                                       PAGING_USER_PAGE_WRITE), 31);
    REQUIRE(paging_space_switch(space), 32);
    REQUIRE(paging_current_space() == space, 33);
    REQUIRE(paging_space_query_user_page(space, active_page, &writable) && writable, 34);
    paging_space_destroy(space);
    REQUIRE(paging_current_space() == kernel, 35);
    REQUIRE(paging_space_switch(NULL) == false, 45);
    paging_space_destroy(kernel); /* The shared kernel address space is never freed. */
    REQUIRE(paging_current_space() == kernel, 46);
    return 0;
}
