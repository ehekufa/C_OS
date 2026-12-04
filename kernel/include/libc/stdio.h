#ifndef COS_LIBC_STDIO_H
#define COS_LIBC_STDIO_H

#include <stddef.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _COS_FILE {
    int dummy;
} FILE;

extern FILE* stdin;
extern FILE* stdout;
extern FILE* stderr;

#define EOF      (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

int    snprintf(char* str, size_t size, const char* format, ...);
int    vsnprintf(char* str, size_t size, const char* format, va_list ap);
int    sprintf(char* str, const char* format, ...);
int    sscanf(const char* str, const char* format, ...);
int    printf(const char* format, ...);
int    fprintf(FILE* stream, const char* format, ...);
int    vfprintf(FILE* stream, const char* format, va_list args);
int    putchar(int c);
int    fputc(int c, FILE* stream);

FILE*  fopen(const char* pathname, const char* mode);
int    fclose(FILE* stream);
size_t fread(void* ptr, size_t size, size_t nmemb, FILE* stream);
size_t fwrite(const void* ptr, size_t size, size_t nmemb, FILE* stream);
int    fseek(FILE* stream, long offset, int whence);
long   ftell(FILE* stream);
void   rewind(FILE* stream);
int    fflush(FILE* stream);
int    ferror(FILE* stream);
int    feof(FILE* stream);
int    fgetc(FILE* stream);
int    ungetc(int c, FILE* stream);

#ifdef __cplusplus
}
#endif

#endif
