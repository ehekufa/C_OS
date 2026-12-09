#include "string.h"

void* memcpy(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    while (n >= 4 && (((uintptr_t)d & 3) == 0) && (((uintptr_t)s & 3) == 0)) {
        uint32_t words = n >> 2;
        asm_memcpy32((uint32_t*)d, (const uint32_t*)s, words);
        d += words * 4;
        s += words * 4;
        n &= 3;
        break;
    }
    while (n--) {
        *d++ = *s++;
    }
    return dst;
}

void* memmove(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    if (d == s || n == 0) return dst;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

void* memset(void* dst, int val, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    uint8_t b = (uint8_t)val;
    if (n >= 16) {
        while (((uintptr_t)d & 3) && n) {
            *d++ = b;
            n--;
        }
        uint32_t w = (uint32_t)b | ((uint32_t)b << 8) | ((uint32_t)b << 16) | ((uint32_t)b << 24);
        uint32_t words = n >> 2;
        if (words) {
            asm_memset32((uint32_t*)d, w, words);
            d += words * 4;
            n &= 3;
        }
    }
    while (n--) {
        *d++ = b;
    }
    return dst;
}

int memcmp(const void* a, const void* b, size_t n) {
    const uint8_t* pa = (const uint8_t*)a;
    const uint8_t* pb = (const uint8_t*)b;
    for (size_t i = 0; i < n; i++) {
        if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
    }
    return 0;
}

size_t strlen(const char* s) {
    if (!s) return 0;
    size_t len = 0;
    while (s[len]) len++;
    return len;
}

int strcmp(const char* a, const char* b) {
    while (*a && (*a == *b)) {
        a++;
        b++;
    }
    return (int)(uint8_t)(*a) - (int)(uint8_t)(*b);
}

int strncmp(const char* a, const char* b, size_t n) {
    if (n == 0) return 0;
    while (n-- > 1 && *a && (*a == *b)) {
        a++;
        b++;
    }
    return (int)(uint8_t)(*a) - (int)(uint8_t)(*b);
}

static char to_lower_c(char c) {
    if (c >= 'A' && c <= 'Z') return (char)(c + 32);
    return c;
}

int strcasecmp_k(const char* a, const char* b) {
    while (*a && (to_lower_c(*a) == to_lower_c(*b))) {
        a++;
        b++;
    }
    return (int)(uint8_t)to_lower_c(*a) - (int)(uint8_t)to_lower_c(*b);
}

char* strcpy(char* dst, const char* src) {
    char* out = dst;
    while ((*dst++ = *src++) != 0) {}
    return out;
}

char* strncpy(char* dst, const char* src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = '\0';
    return dst;
}

char* strcat(char* dst, const char* src) {
    char* d = dst + strlen(dst);
    while ((*d++ = *src++) != 0) {}
    return dst;
}

char* strncat(char* dst, const char* src, size_t n) {
    char* d = dst + strlen(dst);
    size_t i = 0;
    for (; i < n && src[i]; i++) d[i] = src[i];
    d[i] = '\0';
    return dst;
}

void* memchr(const void* s, int c, size_t n) {
    const uint8_t* p = (const uint8_t*)s;
    uint8_t uc = (uint8_t)c;
    for (size_t i = 0; i < n; i++) {
        if (p[i] == uc) return (void*)(p + i);
    }
    return NULL;
}

size_t strnlen(const char* s, size_t maxlen) {
    if (!s) return 0;
    size_t len = 0;
    while (len < maxlen && s[len]) len++;
    return len;
}

char* strchr(const char* s, int c) {
    while (*s) {
        if (*s == (char)c) return (char*)s;
        s++;
    }
    return (c == 0) ? (char*)s : NULL;
}

char* strrchr(const char* s, int c) {
    const char* last = NULL;
    while (*s) {
        if (*s == (char)c) last = s;
        s++;
    }
    return (c == 0) ? (char*)s : (char*)last;
}

char* strstr(const char* haystack, const char* needle) {
    if (!*needle) return (char*)haystack;
    size_t nlen = strlen(needle);
    while (*haystack) {
        if (strncmp(haystack, needle, nlen) == 0) return (char*)haystack;
        haystack++;
    }
    return NULL;
}

size_t strspn(const char* s, const char* accept) {
    size_t count = 0;
    while (*s && strchr(accept, *s)) {
        count++;
        s++;
    }
    return count;
}

size_t strcspn(const char* s, const char* reject) {
    size_t count = 0;
    while (*s && !strchr(reject, *s)) {
        count++;
        s++;
    }
    return count;
}

int atoi_k(const char* s) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') s++;
    int sign = 1;
    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') { s++; }
    int val = 0;
    while (*s >= '0' && *s <= '9') {
        val = val * 10 + (*s - '0');
        s++;
    }
    return val * sign;
}

void utoa_k(uint32_t val, char* buf, int base) {
    const char* digits = "0123456789ABCDEF";
    char tmp[36];
    int i = 0;
    if (base < 2 || base > 16) base = 10;
    if (val == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }
    while (val > 0) {
        tmp[i++] = digits[val % (uint32_t)base];
        val /= (uint32_t)base;
    }
    int j = 0;
    while (i > 0) buf[j++] = tmp[--i];
    buf[j] = '\0';
}

void itoa_k(int32_t val, char* buf, int base) {
    if (val < 0 && base == 10) {
        *buf++ = '-';
        utoa_k((uint32_t)(-(int64_t)val), buf, 10);
    } else {
        utoa_k((uint32_t)val, buf, base);
    }
}

int ksnprintf(char* buf, size_t size, const char* fmt, ...) {
    if (!buf || size == 0) return 0;
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);

    size_t pos = 0;
    while (*fmt && pos + 1 < size) {
        if (*fmt != '%') {
            buf[pos++] = *fmt++;
            continue;
        }
        fmt++;
        char pad_char = ' ';
        int width = 0;
        if (*fmt == '0') {
            pad_char = '0';
            fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9') {
            width = width * 10 + (*fmt - '0');
            fmt++;
        }

        char tmp[40];
        const char* str_arg = tmp;

        switch (*fmt) {
            case 'd':
            case 'i':
                itoa_k(__builtin_va_arg(ap, int32_t), tmp, 10);
                break;
            case 'u':
                utoa_k(__builtin_va_arg(ap, uint32_t), tmp, 10);
                break;
            case 'x':
            case 'X':
            case 'p':
                utoa_k(__builtin_va_arg(ap, uint32_t), tmp, 16);
                if (*fmt == 'x') {
                    for (int k = 0; tmp[k]; k++) {
                        if (tmp[k] >= 'A' && tmp[k] <= 'F') tmp[k] = (char)(tmp[k] + 32);
                    }
                }
                break;
            case 'c':
                tmp[0] = (char)__builtin_va_arg(ap, int);
                tmp[1] = '\0';
                break;
            case 's':
                str_arg = __builtin_va_arg(ap, const char*);
                if (!str_arg) str_arg = "(null)";
                break;
            case '%':
                tmp[0] = '%';
                tmp[1] = '\0';
                break;
            default:
                tmp[0] = *fmt;
                tmp[1] = '\0';
                break;
        }

        int len = (int)strlen(str_arg);
        while (len < width && pos + 1 < size) {
            buf[pos++] = pad_char;
            width--;
        }
        while (*str_arg && pos + 1 < size) {
            buf[pos++] = *str_arg++;
        }
        if (*fmt) fmt++;
    }

    buf[pos] = '\0';
    __builtin_va_end(ap);
    return (int)pos;
}
