#include "pmm.h"
#include "string.h"

extern uint8_t __kernel_end[];

typedef struct heap_block {
    uint32_t           magic;
    size_t             size;
    uint8_t            free;
    uint8_t            pad[3];
    struct heap_block* next;
    struct heap_block* prev;
} heap_block_t;

#define HEAP_MAGIC 0xC051BEA9U
#define DEFAULT_HEAP_BYTES (96U * 1024U * 1024U) /* 96 MiB Kernel Heap for 1080p Vector Buffers */

static heap_block_t* heap_head = NULL;
static uint32_t      total_ram_kb_saved = 256 * 1024;
static uint32_t      heap_size_bytes = DEFAULT_HEAP_BYTES;
static uint32_t      used_bytes = 0;

void memory_init(uint32_t total_ram_kb, uintptr_t reserved_end) {
    if (total_ram_kb > 16384) {
        total_ram_kb_saved = total_ram_kb;
    }
    uintptr_t start = (uintptr_t)__kernel_end;
    if (reserved_end > start) start = reserved_end;
    start = (start + 0xFFFU) & ~(uintptr_t)0xFFFU;
    start += 0x10000U; /* 64 KiB guard above kernel BSS and boot modules */

    uint32_t avail_kb = (total_ram_kb_saved > 24576U) ? (total_ram_kb_saved - 16384U) : 49152U;
    uint32_t max_heap = (avail_kb > 98304U) ? DEFAULT_HEAP_BYTES : (avail_kb * 1024U);
    if (max_heap < 48U * 1024U * 1024U) max_heap = 48U * 1024U * 1024U;
    heap_size_bytes = max_heap;

    heap_head        = (heap_block_t*)start;
    heap_head->magic = HEAP_MAGIC;
    heap_head->size  = heap_size_bytes - sizeof(heap_block_t);
    heap_head->free  = 1;
    heap_head->next  = NULL;
    heap_head->prev  = NULL;
    used_bytes       = 0;
}

void* kmalloc(size_t size) {
    if (size == 0 || !heap_head || size > (size_t)-1 - 15U) return NULL;
    size = (size + 15U) & ~15U; /* 16-byte alignment */

    heap_block_t* curr = heap_head;
    while (curr) {
        if (curr->free && curr->size >= size) {
            if (curr->size >= size + sizeof(heap_block_t) + 32U) {
                heap_block_t* split = (heap_block_t*)((uint8_t*)curr + sizeof(heap_block_t) + size);
                split->magic = HEAP_MAGIC;
                split->size  = curr->size - size - sizeof(heap_block_t);
                split->free  = 1;
                split->next  = curr->next;
                split->prev  = curr;
                if (curr->next) curr->next->prev = split;
                curr->next = split;
                curr->size = size;
            }
            curr->free = 0;
            used_bytes += (uint32_t)(curr->size + sizeof(heap_block_t));
            return (void*)((uint8_t*)curr + sizeof(heap_block_t));
        }
        curr = curr->next;
    }
    return NULL;
}

void* kmalloc_aligned(size_t size, size_t align) {
    if (size == 0) return NULL;
    if (align < 16) align = 16;
    if ((align & (align - 1U)) != 0 || align > (size_t)-1 - sizeof(void*) ||
        size > (size_t)-1 - align - sizeof(void*)) {
        return NULL;
    }

    void* raw = kmalloc(size + align + sizeof(void*));
    if (!raw) return NULL;
    uintptr_t addr = ((uintptr_t)raw + sizeof(void*) + align - 1U) & ~(uintptr_t)(align - 1U);
    ((void**)addr)[-1] = raw;
    return (void*)addr;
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
    heap_block_t* block = (heap_block_t*)((uint8_t*)ptr - sizeof(heap_block_t));
    if (block->magic != HEAP_MAGIC) return NULL;
    if (block->size >= new_size) return ptr;

    void* next_ptr = kmalloc(new_size);
    if (!next_ptr) return NULL;
    memcpy(next_ptr, ptr, block->size);
    kfree(ptr);
    return next_ptr;
}

void kfree(void* ptr) {
    if (!ptr) return;
    heap_block_t* block = (heap_block_t*)((uint8_t*)ptr - sizeof(heap_block_t));
    if (block->magic != HEAP_MAGIC || block->free) return;

    block->free = 1;
    if (used_bytes >= block->size + sizeof(heap_block_t)) {
        used_bytes -= (uint32_t)(block->size + sizeof(heap_block_t));
    }

    /* Coalesce next */
    if (block->next && block->next->free) {
        heap_block_t* nxt = block->next;
        block->size += sizeof(heap_block_t) + nxt->size;
        block->next  = nxt->next;
        if (nxt->next) nxt->next->prev = block;
    }
    /* Coalesce prev */
    if (block->prev && block->prev->free) {
        heap_block_t* prv = block->prev;
        prv->size += sizeof(heap_block_t) + block->size;
        prv->next  = block->next;
        if (block->next) block->next->prev = prv;
    }
}

void kfree_aligned(void* ptr) {
    if (!ptr) return;
    kfree(((void**)ptr)[-1]);
}

uint32_t memory_get_total_kb(void) {
    return total_ram_kb_saved;
}

uint32_t memory_get_used_bytes(void) {
    return used_bytes;
}

uint32_t memory_get_heap_size_bytes(void) {
    return heap_size_bytes;
}
