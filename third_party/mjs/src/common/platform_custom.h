/* Minimal platform shim for embedding MJS in the freestanding C_OS kernel. */
#ifndef CS_COMMON_PLATFORMS_PLATFORM_CUSTOM_H_
#define CS_COMMON_PLATFORMS_PLATFORM_CUSTOM_H_
#if CS_PLATFORM == CS_P_CUSTOM

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#ifndef DIRSEP
#define DIRSEP '/'
#endif
#ifndef SIZE_T_FMT
#define SIZE_T_FMT "u"
#endif
#ifndef INT64_FMT
#define INT64_FMT "lld"
#endif
#ifndef INT64_X_FMT
#define INT64_X_FMT "llx"
#endif
#ifndef INVALID_SOCKET
#define INVALID_SOCKET (-1)
#endif
#ifndef MG_NET_IF
#define MG_NET_IF MG_NET_IF_NULL
#endif
#ifndef MG_SSL_IF
#define MG_SSL_IF MG_SSL_IF_MBEDTLS
#endif

#define to64(x) strtoll((x), NULL, 10)
typedef int sock_t;

#endif /* CS_PLATFORM == CS_P_CUSTOM */
#endif /* CS_COMMON_PLATFORMS_PLATFORM_CUSTOM_H_ */
