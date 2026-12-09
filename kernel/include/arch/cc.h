#ifndef COS_LWIP_ARCH_CC_H
#define COS_LWIP_ARCH_CC_H

#include <stddef.h>
#include <stdint.h>

#define BYTE_ORDER                      LITTLE_ENDIAN
#define LWIP_PLATFORM_DIAG(x)           do { } while (0)
#define LWIP_PLATFORM_ASSERT(message)    cos_lwip_assert((message), __FILE__, __LINE__)
#define LWIP_CHKSUM_ALGORITHM            3

#define PACK_STRUCT_BEGIN
#define PACK_STRUCT_END
#define PACK_STRUCT_STRUCT              __attribute__((packed))
#define PACK_STRUCT_FIELD(x)            x
#define ALIGNED(n)                      __attribute__((aligned(n)))

uint32_t cos_lwip_random_u32(void);
void cos_lwip_assert(const char* message, const char* file, int line);
#define LWIP_RAND()                     cos_lwip_random_u32()

#endif
