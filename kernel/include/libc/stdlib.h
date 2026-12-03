#ifndef COS_LIBC_STDLIB_H
#define COS_LIBC_STDLIB_H

#include <stddef.h>
#include "pmm.h"

#ifdef __cplusplus
extern "C" {
#endif

void*  malloc(size_t size);
void*  calloc(size_t nmemb, size_t size);
void*  realloc(void* ptr, size_t size);
void   free(void* ptr);

int    abs(int x);
long   labs(long x);
int    atoi(const char* nptr);
long   atol(const char* nptr);
long   strtol(const char* nptr, char** endptr, int base);
unsigned long strtoul(const char* nptr, char** endptr, int base);
float  strtof(const char* nptr, char** endptr);
double strtod(const char* nptr, char** endptr);
void   qsort(void* base, size_t nmemb, size_t size, int (*compar)(const void*, const void*));
void*  bsearch(const void* key, const void* base, size_t nmemb, size_t size,
               int (*compar)(const void*, const void*));
void   abort(void);
void   exit(int status);
int    rand(void);
void   srand(unsigned int seed);

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX     0x7FFFFFFF

#ifdef __cplusplus
}
#endif

#endif
