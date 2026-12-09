#ifndef COS_STRING_H
#define COS_STRING_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

void*  memcpy(void* dst, const void* src, size_t n);
void*  memmove(void* dst, const void* src, size_t n);
void*  memset(void* dst, int val, size_t n);
int    memcmp(const void* a, const void* b, size_t n);
void*  memchr(const void* s, int c, size_t n);

void   asm_memset32(uint32_t* dst, uint32_t val, uint32_t count);
void   asm_memcpy32(uint32_t* dst, const uint32_t* src, uint32_t count);

size_t strlen(const char* s);
size_t strnlen(const char* s, size_t maxlen);
int    strcmp(const char* a, const char* b);
int    strncmp(const char* a, const char* b, size_t n);
int    strcasecmp_k(const char* a, const char* b);
char*  strcpy(char* dst, const char* src);
char*  strncpy(char* dst, const char* src, size_t n);
char*  strcat(char* dst, const char* src);
char*  strncat(char* dst, const char* src, size_t n);
char*  strchr(const char* s, int c);
char*  strrchr(const char* s, int c);
char*  strstr(const char* haystack, const char* needle);
size_t strspn(const char* s, const char* accept);
size_t strcspn(const char* s, const char* reject);
char*  strpbrk(const char* s, const char* accept);

int    atoi_k(const char* s);
void   itoa_k(int32_t val, char* buf, int base);
void   utoa_k(uint32_t val, char* buf, int base);
int    ksnprintf(char* buf, size_t size, const char* fmt, ...);

#ifdef __cplusplus
}
#endif

#endif
