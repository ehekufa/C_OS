#ifndef COS_PAGING_H
#define COS_PAGING_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PAGING_PAGE_SIZE       4096U
#define PAGING_USER_BASE       0x40000000U
#define PAGING_USER_LIMIT      0x80000000U /* exclusive; reserved user virtual window */
#define PAGING_USER_PAGE_WRITE 0x01U
#define PAGING_CPU_FEATURE_PSE (1U << 3)

typedef struct paging_space paging_space_t;

/* Builds supervisor-only identity mappings and enables 4 MiB pages when supported. */
bool paging_init(uint32_t cpu_features_edx);
bool paging_is_active(void);
bool paging_user_address_valid(uint32_t address);

paging_space_t* paging_kernel_space(void);
paging_space_t* paging_space_create(void);
bool            paging_space_switch(paging_space_t* space);
paging_space_t* paging_current_space(void);

/* Map one aligned user page. Initial bytes are copied; the remainder is zero-filled. */
bool paging_space_map_user_page(paging_space_t* space, uint32_t virtual_address,
                                const void* initial_data, uint32_t initial_size,
                                uint32_t flags);
bool            paging_space_unmap_user_page(paging_space_t* space, uint32_t virtual_address);
/* Query the effective present/user/write permissions after both paging levels. */
bool paging_space_query_page(const paging_space_t* space, uint32_t virtual_address,
                             bool* user, bool* writable);
bool paging_space_query_user_page(const paging_space_t* space, uint32_t virtual_address,
                                  bool* writable);
void paging_space_destroy(paging_space_t* space);

#ifdef __cplusplus
}
#endif

#endif /* COS_PAGING_H */
