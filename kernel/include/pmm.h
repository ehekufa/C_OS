#ifndef COS_PMM_H
#define COS_PMM_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

void     memory_init(uint32_t total_ram_kb, uintptr_t reserved_end);
void*    kmalloc(size_t size);
void*    kmalloc_aligned(size_t size, size_t align);
void*    kcalloc(size_t count, size_t size);
void*    krealloc(void* ptr, size_t new_size);
void     kfree(void* ptr);
void     kfree_aligned(void* ptr);

uint32_t memory_get_total_kb(void);
uint32_t memory_get_used_bytes(void);
uint32_t memory_get_heap_size_bytes(void);

#ifdef __cplusplus
}
#endif

#endif
