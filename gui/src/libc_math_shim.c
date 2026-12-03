#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include "string.h"
#include "pmm.h"

int errno = 0;

static FILE _dummy_in  = {0};
static FILE _dummy_out = {1};
static FILE _dummy_err = {2};
FILE* stdin  = &_dummy_in;
FILE* stdout = &_dummy_out;
FILE* stderr = &_dummy_err;

/* ==================== MEMORY ALLOCATION ==================== */

void* malloc(size_t size)              { return kmalloc(size); }
void* calloc(size_t nmemb, size_t sz)  { return kcalloc(nmemb, sz); }
void* realloc(void* ptr, size_t size)  { return krealloc(ptr, size); }
void  free(void* ptr)                  { kfree(ptr); }

void abort(void) { while (1) {} }
void exit(int status) { (void)status; while (1) {} }

int  abs(int x)   { return x < 0 ? -x : x; }
long labs(long x) { return x < 0 ? -x : x; }

static unsigned int g_rand_seed = 123456789U;
void srand(unsigned int seed) { g_rand_seed = seed ? seed : 1U; }
int rand(void) {
    g_rand_seed = g_rand_seed * 1103515245U + 12345U;
    return (int)((g_rand_seed >> 16) & 0x7FFFU);
}

/* ==================== NUMBER PARSING & QSORT ==================== */

long strtol(const char* nptr, char** endptr, int base) {
    const char* s = nptr;
    while (isspace((unsigned char)*s)) s++;
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') { s++; }

    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        s += 2;
    } else if (base == 0) {
        base = (s[0] == '0') ? 8 : 10;
    }

    unsigned long acc = 0;
    const char* start = s;
    while (*s) {
        int d;
        unsigned char c = (unsigned char)*s;
        if (isdigit(c)) d = c - '0';
        else if (isalpha(c)) d = tolower(c) - 'a' + 10;
        else break;
        if (d >= base) break;
        acc = acc * (unsigned long)base + (unsigned long)d;
        s++;
    }
    if (endptr) *endptr = (char*)((s == start) ? nptr : s);
    return neg ? -(long)acc : (long)acc;
}

unsigned long strtoul(const char* nptr, char** endptr, int base) {
    return (unsigned long)strtol(nptr, endptr, base);
}

int atoi(const char* nptr)  { return (int)strtol(nptr, NULL, 10); }
long atol(const char* nptr) { return strtol(nptr, NULL, 10); }

double strtod(const char* nptr, char** endptr) {
    const char* s = nptr;
    while (isspace((unsigned char)*s)) s++;
    double sign = 1.0;
    if (*s == '-') { sign = -1.0; s++; }
    else if (*s == '+') { s++; }

    const char* start = s;
    double val = 0.0;
    while (isdigit((unsigned char)*s)) {
        val = val * 10.0 + (double)(*s - '0');
        s++;
    }
    if (*s == '.') {
        s++;
        double frac = 0.1;
        while (isdigit((unsigned char)*s)) {
            val += (double)(*s - '0') * frac;
            frac *= 0.1;
            s++;
        }
    }
    if (*s == 'e' || *s == 'E') {
        s++;
        int esign = 1;
        if (*s == '-') { esign = -1; s++; }
        else if (*s == '+') { s++; }
        int exp_v = 0;
        while (isdigit((unsigned char)*s)) {
            exp_v = exp_v * 10 + (*s - '0');
            s++;
        }
        double p10 = 1.0;
        for (int i = 0; i < exp_v; i++) p10 *= 10.0;
        if (esign < 0) val /= p10;
        else val *= p10;
    }
    if (endptr) *endptr = (char*)((s == start) ? nptr : s);
    return val * sign;
}

float strtof(const char* nptr, char** endptr) {
    return (float)strtod(nptr, endptr);
}

void qsort(void* base, size_t nmemb, size_t size, int (*compar)(const void*, const void*)) {
    if (!base || nmemb < 2 || size == 0 || !compar) return;
    uint8_t* arr = (uint8_t*)base;
    /* Shell sort: O(N log^2 N), zero recursion/heap, fast for glyph/span arrays */
    for (size_t gap = nmemb >> 1; gap > 0; gap >>= 1) {
        for (size_t i = gap; i < nmemb; i++) {
            size_t j = i;
            while (j >= gap && compar(arr + (j - gap) * size, arr + j * size) > 0) {
                uint8_t* a = arr + (j - gap) * size;
                uint8_t* b = arr + j * size;
                for (size_t k = 0; k < size; k++) {
                    uint8_t t = a[k]; a[k] = b[k]; b[k] = t;
                }
                j -= gap;
            }
        }
    }
}

void* bsearch(const void* key, const void* base, size_t nmemb, size_t size,
              int (*compar)(const void*, const void*)) {
    const uint8_t* arr = (const uint8_t*)base;
    size_t lo = 0, hi = nmemb;
    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        const void* elem = arr + mid * size;
        int cmp = compar(key, elem);
        if (cmp < 0) hi = mid;
        else if (cmp > 0) lo = mid + 1;
        else return (void*)elem;
    }
    return NULL;
}

/* ==================== STDIO SHIM ==================== */

/* Forward to LVGL's full-featured builtin vsnprintf when linked */
extern int lv_vsnprintf(char* buffer, size_t count, const char* format, va_list va);

int vsnprintf(char* str, size_t size, const char* format, va_list ap) {
    return lv_vsnprintf(str, size, format, ap);
}

int snprintf(char* str, size_t size, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    int r = lv_vsnprintf(str, size, format, ap);
    va_end(ap);
    return r;
}

int sprintf(char* str, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    int r = lv_vsnprintf(str, 65536U, format, ap);
    va_end(ap);
    return r;
}

int sscanf(const char* str, const char* format, ...) {
    (void)str; (void)format;
    return 0;
}

int printf(const char* format, ...) { (void)format; return 0; }
int fprintf(FILE* stream, const char* format, ...) { (void)stream; (void)format; return 0; }
FILE* fopen(const char* p, const char* m) { (void)p; (void)m; return NULL; }
int fclose(FILE* s) { (void)s; return 0; }
size_t fread(void* p, size_t s, size_t n, FILE* f) { (void)p; (void)s; (void)n; (void)f; return 0; }
size_t fwrite(const void* p, size_t s, size_t n, FILE* f) { (void)p; (void)s; (void)n; (void)f; return 0; }
int fseek(FILE* s, long o, int w) { (void)s; (void)o; (void)w; return -1; }
long ftell(FILE* s) { (void)s; return -1; }
void rewind(FILE* s) { (void)s; }
int fflush(FILE* s) { (void)s; return 0; }
int ferror(FILE* s) { (void)s; return 0; }
int feof(FILE* s) { (void)s; return 1; }
int fgetc(FILE* s) { (void)s; return EOF; }
int ungetc(int c, FILE* s) { (void)c; (void)s; return EOF; }

/* ==================== HARDWARE x87 FPU MATH ==================== */

double fabs(double x) { return x < 0.0 ? -x : x; }
float  fabsf(float x) { return x < 0.0f ? -x : x; }

double sqrt(double x) {
    if (x <= 0.0) return 0.0;
    double res;
    __asm__ volatile ("fsqrt" : "=t"(res) : "0"(x));
    return res;
}
float sqrtf(float x) { return (float)sqrt((double)x); }

double sin(double x) {
    double res;
    __asm__ volatile ("fsin" : "=t"(res) : "0"(x));
    return res;
}
float sinf(float x) { return (float)sin((double)x); }

double cos(double x) {
    double res;
    __asm__ volatile ("fcos" : "=t"(res) : "0"(x));
    return res;
}
float cosf(float x) { return (float)cos((double)x); }

double tan(double x) {
    double c = cos(x);
    return (c == 0.0) ? 0.0 : (sin(x) / c);
}
float tanf(float x) { return (float)tan((double)x); }

double atan2(double y, double x) {
    double res;
    __asm__ volatile ("fpatan" : "=t"(res) : "0"(x), "u"(y) : "st(1)");
    return res;
}
float atan2f(float y, float x) { return (float)atan2((double)y, (double)x); }

double atan(double x)  { return atan2(x, 1.0); }
float  atanf(float x)  { return (float)atan2((double)x, 1.0); }

double asin(double x) {
    if (x >= 1.0) return M_PI * 0.5;
    if (x <= -1.0) return -M_PI * 0.5;
    return atan2(x, sqrt(1.0 - x * x));
}
float asinf(float x) { return (float)asin((double)x); }

double acos(double x) {
    if (x >= 1.0) return 0.0;
    if (x <= -1.0) return M_PI;
    return atan2(sqrt(1.0 - x * x), x);
}
float acosf(float x) { return (float)acos((double)x); }

double trunc(double x) {
    if (x >= 9007199254740992.0 || x <= -9007199254740992.0) return x;
    long long i = (long long)x;
    return (double)i;
}
float truncf(float x) { return (float)trunc((double)x); }

double floor(double x) {
    double t = trunc(x);
    return (x < t) ? (t - 1.0) : t;
}
float floorf(float x) { return (float)floor((double)x); }

double ceil(double x) {
    double t = trunc(x);
    return (x > t) ? (t + 1.0) : t;
}
float ceilf(float x) { return (float)ceil((double)x); }

double round(double x) {
    return (x >= 0.0) ? floor(x + 0.5) : ceil(x - 0.5);
}
float roundf(float x)  { return (float)round((double)x); }
long  lround(double x) { return (long)round(x); }
long  lroundf(float x) { return (long)round((double)x); }

double fmod(double x, double y) {
    if (y == 0.0) return 0.0;
    double q = trunc(x / y);
    return x - q * y;
}
float fmodf(float x, float y) { return (float)fmod((double)x, (double)y); }

/* Base-2 log & exp via x87 fyl2x / f2xm1 / fscale */
static double log2_x87(double x) {
    if (x <= 0.0) return -HUGE_VAL;
    double res;
    __asm__ volatile (
        "fld1\n\t"
        "fxch %%st(1)\n\t"
        "fyl2x"
        : "=t"(res) : "0"(x) : "st(1)"
    );
    return res;
}

static double exp2_x87(double x) {
    double i_part = floor(x);
    double f_part = x - i_part;
    double res;
    __asm__ volatile (
        "f2xm1\n\t"
        "fld1\n\t"
        "faddp\n\t"
        "fscale\n\t"
        "fstp %%st(1)"
        : "=t"(res) : "0"(f_part), "u"(i_part) : "st(1)"
    );
    return res;
}

double exp(double x)   { return exp2_x87(x * 1.44269504088896340736); }
float  expf(float x)   { return (float)exp((double)x); }
double log(double x)   { return log2_x87(x) * 0.69314718055994530942; }
float  logf(float x)   { return (float)log((double)x); }
double log10(double x) { return log2_x87(x) * 0.30102999566398119521; }
float  log10f(float x) { return (float)log10((double)x); }

double pow(double x, double y) {
    if (y == 0.0) return 1.0;
    if (x == 0.0) return 0.0;
    if (x < 0.0) {
        long long yi = (long long)y;
        if ((double)yi == y) {
            double r = exp2_x87(y * log2_x87(-x));
            return (yi & 1) ? -r : r;
        }
        return 0.0;
    }
    return exp2_x87(y * log2_x87(x));
}
float powf(float x, float y) { return (float)pow((double)x, (double)y); }

double ldexp(double x, int exp_v) {
    double e = (double)exp_v;
    double res;
    __asm__ volatile (
        "fscale\n\t"
        "fstp %%st(1)"
        : "=t"(res) : "0"(x), "u"(e) : "st(1)"
    );
    return res;
}
float ldexpf(float x, int exp_v) { return (float)ldexp((double)x, exp_v); }

double frexp(double x, int* exp_out) {
    if (x == 0.0) { if (exp_out) *exp_out = 0; return 0.0; }
    int neg = (x < 0.0);
    if (neg) x = -x;
    int e = (int)floor(log2_x87(x)) + 1;
    double m = ldexp(x, -e);
    if (m >= 1.0) { m *= 0.5; e++; }
    if (exp_out) *exp_out = e;
    return neg ? -m : m;
}

double hypot(double x, double y) { return sqrt(x * x + y * y); }
float  hypotf(float x, float y) { return (float)sqrt((double)x * (double)x + (double)y * (double)y); }
double fmin(double x, double y)  { return x < y ? x : y; }
float  fminf(float x, float y)   { return x < y ? x : y; }
double fmax(double x, double y)  { return x > y ? x : y; }
float  fmaxf(float x, float y)   { return x > y ? x : y; }
double copysign(double x, double y) { return (y < 0.0) ? -fabs(x) : fabs(x); }
float  copysignf(float x, float y)  { return (y < 0.0f) ? -fabsf(x) : fabsf(x); }

void sincos(double x, double* s, double* c) {
    if (s) *s = sin(x);
    if (c) *c = cos(x);
}
void sincosf(float x, float* s, float* c) {
    if (s) *s = (float)sin((double)x);
    if (c) *c = (float)cos((double)x);
}

/* Freestanding 32-bit x86 64-bit integer division runtime (__divdi3 / __udivmoddi4) */
uint64_t __udivmoddi4(uint64_t num, uint64_t den, uint64_t* rem_p) {
    if (den == 0) {
        if (rem_p) *rem_p = 0;
        return 0;
    }
    uint64_t quot = 0;
    uint64_t qbit = 1;

    while ((int64_t)den >= 0) {
        den <<= 1;
        qbit <<= 1;
    }
    while (qbit) {
        if (den <= num) {
            num -= den;
            quot += qbit;
        }
        den >>= 1;
        qbit >>= 1;
    }
    if (rem_p) *rem_p = num;
    return quot;
}

uint64_t __udivdi3(uint64_t n, uint64_t d) {
    return __udivmoddi4(n, d, NULL);
}

uint64_t __umoddi3(uint64_t n, uint64_t d) {
    uint64_t r = 0;
    __udivmoddi4(n, d, &r);
    return r;
}

int64_t __divdi3(int64_t a, int64_t b) {
    int neg = 0;
    uint64_t ua = (uint64_t)a;
    uint64_t ub = (uint64_t)b;
    if (a < 0) { ua = (uint64_t)(-(a + 1)) + 1U; neg = !neg; }
    if (b < 0) { ub = (uint64_t)(-(b + 1)) + 1U; neg = !neg; }
    uint64_t q = __udivmoddi4(ua, ub, NULL);
    return neg ? -(int64_t)q : (int64_t)q;
}

int64_t __moddi3(int64_t a, int64_t b) {
    int neg = 0;
    uint64_t ua = (uint64_t)a;
    uint64_t ub = (uint64_t)b;
    if (a < 0) { ua = (uint64_t)(-(a + 1)) + 1U; neg = 1; }
    if (b < 0) { ub = (uint64_t)(-(b + 1)) + 1U; }
    uint64_t r = 0;
    __udivmoddi4(ua, ub, &r);
    return neg ? -(int64_t)r : (int64_t)r;
}
