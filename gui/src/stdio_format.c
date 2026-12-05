#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <limits.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(double) == sizeof(uint64_t) && FLT_RADIX == 2 &&
               DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
               "freestanding formatter requires IEEE-754 binary64 doubles");

/* Small freestanding printf formatter used by the GUI/kernel shims. */
typedef struct format_out {
    char* buffer;
    size_t capacity;
    size_t used;
    size_t total;
} format_out_t;

static void out_char(format_out_t* out, char c) {
    if (out->buffer && out->capacity && out->used + 1 < out->capacity) out->buffer[out->used++] = c;
    if (out->total < (size_t)INT_MAX) ++out->total;
}

static void out_bytes(format_out_t* out, const char* text, size_t length) {
    for (size_t i = 0; i < length; ++i) out_char(out, text[i]);
}

static size_t u64_digits(uint64_t value, unsigned base, bool upper, char* out) {
    char reverse[66];
    size_t n = 0;
    const char* digits = upper ? "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ" : "0123456789abcdefghijklmnopqrstuvwxyz";
    if (base < 2 || base > 36) base = 10;
    do {
        reverse[n++] = digits[value % base];
        value /= base;
    } while (value && n < sizeof(reverse));
    for (size_t i = 0; i < n; ++i) out[i] = reverse[n - i - 1];
    out[n] = '\0';
    return n;
}

static uint64_t unsigned_argument(va_list* ap, int length) {
    switch (length) {
        case 1: return (unsigned char)va_arg(*ap, unsigned int); /* hh */
        case 2: return (unsigned short)va_arg(*ap, unsigned int); /* h */
        case 3: return va_arg(*ap, unsigned long); /* l */
        case 4: return va_arg(*ap, unsigned long long); /* ll */
        case 5: return va_arg(*ap, size_t); /* z */
        case 6: return va_arg(*ap, uintmax_t); /* j */
        case 7: return (uint64_t)va_arg(*ap, size_t); /* unsigned counterpart of ptrdiff_t */
        default: return va_arg(*ap, unsigned int);
    }
}

static int64_t signed_argument(va_list* ap, int length) {
    switch (length) {
        case 1: return (signed char)va_arg(*ap, int);
        case 2: return (short)va_arg(*ap, int);
        case 3: return va_arg(*ap, long);
        case 4: return va_arg(*ap, long long);
        case 5: return va_arg(*ap, ptrdiff_t);
        case 6: return va_arg(*ap, intmax_t);
        case 7: return va_arg(*ap, ptrdiff_t);
        default: return va_arg(*ap, int);
    }
}

static void emit_number(format_out_t* out, uint64_t value, bool negative,
                        unsigned base, bool upper, bool alternate, bool plus,
                        bool space, bool left, bool zero, int width, int precision,
                        bool pointer) {
    char digits[68];
    size_t length = u64_digits(value, base, upper, digits);
    if (precision == 0 && value == 0 && !pointer) length = 0;
    size_t zeroes = precision > (int)length ? (size_t)(precision - (int)length) : 0;
    char sign = negative ? '-' : (plus ? '+' : (space ? ' ' : 0));
    char prefix[2];
    size_t prefix_length = 0;
    if (pointer) { prefix[0] = '0'; prefix[1] = 'x'; prefix_length = 2; }
    else if (alternate && value != 0 && base == 16) {
        prefix[0] = '0'; prefix[1] = upper ? 'X' : 'x'; prefix_length = 2;
    } else if (alternate && base == 8 && zeroes == 0 && (length == 0 || digits[0] != '0')) {
        prefix[0] = '0'; prefix_length = 1;
    }
    size_t raw = length + zeroes + prefix_length + (sign ? 1U : 0U);
    size_t padding = width > (int)raw ? (size_t)(width - (int)raw) : 0;
    if (!left && !(zero && precision < 0)) {
        while (padding > 0) { out_char(out, ' '); --padding; }
    }
    if (sign) out_char(out, sign);
    if (prefix_length) out_bytes(out, prefix, prefix_length);
    if (!left && zero && precision < 0) {
        while (padding > 0) { out_char(out, '0'); --padding; }
    }
    while (zeroes > 0) { out_char(out, '0'); --zeroes; }
    out_bytes(out, digits, length);
    if (left) while (padding > 0) { out_char(out, ' '); --padding; }
}

static void emit_padded_text(format_out_t* out, const char* text, size_t length,
                             int width, bool left) {
    size_t padding = width > (int)length ? (size_t)(width - (int)length) : 0;
    if (!left) while (padding > 0) { out_char(out, ' '); --padding; }
    out_bytes(out, text, length);
    if (left) while (padding > 0) { out_char(out, ' '); --padding; }
}

static uint64_t round_to_even(double value) {
    uint64_t integral = (uint64_t)value;
    double fraction = value - (double)integral;
    if (fraction > 0.5 || (fraction == 0.5 && (integral & 1U))) ++integral;
    return integral;
}

static uint64_t round_fraction_to_even(double value, uint64_t scale, uint64_t whole) {
    double scaled = value * (double)scale;
    uint64_t integral = (uint64_t)scaled;
    double fraction = scaled - (double)integral;
    bool odd = scale == 1U ? ((whole + integral) & 1U) != 0 : (integral & 1U) != 0;
    if (fraction > 0.5 || (fraction == 0.5 && odd)) ++integral;
    return integral;
}

#define FIXED_BIGINT_BASE 1000000000U
#define FIXED_BIGINT_LIMBS 40U

/* Every binary64 value at or above 2^64 is integral. Convert its significand
 * to base 10^9, then shift it exactly instead of overflowing uint64_t. */
static size_t make_large_fixed(double value, int precision, bool alternate,
                               char* out, size_t capacity) {
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    uint32_t exponent_field = (uint32_t)((bits >> 52) & 0x7FFU);
    if (exponent_field == 0 || exponent_field == 0x7FFU) return 0;

    uint64_t significand = (bits & 0x000FFFFFFFFFFFFFULL) | (1ULL << 52);
    int binary_shift = (int)exponent_field - 1023 - 52;
    if (binary_shift < 0) return 0;

    uint32_t limbs[FIXED_BIGINT_LIMBS];
    size_t limb_count = 0;
    while (significand) {
        limbs[limb_count++] = (uint32_t)(significand % FIXED_BIGINT_BASE);
        significand /= FIXED_BIGINT_BASE;
    }
    if (!limb_count) limbs[limb_count++] = 0;

    for (int bit = 0; bit < binary_shift; ++bit) {
        uint64_t carry = 0;
        for (size_t i = 0; i < limb_count; ++i) {
            uint64_t doubled = (uint64_t)limbs[i] * 2U + carry;
            limbs[i] = (uint32_t)(doubled % FIXED_BIGINT_BASE);
            carry = doubled / FIXED_BIGINT_BASE;
        }
        if (carry) {
            if (limb_count == FIXED_BIGINT_LIMBS) return 0;
            limbs[limb_count++] = (uint32_t)carry;
        }
    }

    char leading[16];
    size_t leading_length = u64_digits(limbs[limb_count - 1U], 10, false, leading);
    size_t integer_length = leading_length + (limb_count - 1U) * 9U;
    size_t suffix_length = precision ? (size_t)precision + 1U : (alternate ? 1U : 0U);
    if (integer_length + suffix_length + 1U > capacity) return 0;

    size_t used = 0;
    memcpy(out + used, leading, leading_length);
    used += leading_length;
    for (size_t i = limb_count - 1U; i > 0; --i) {
        uint32_t chunk = limbs[i - 1U];
        for (int digit = 8; digit >= 0; --digit) {
            out[used + (size_t)digit] = (char)('0' + chunk % 10U);
            chunk /= 10U;
        }
        used += 9U;
    }
    if (precision || alternate) out[used++] = '.';
    for (int i = 0; i < precision; ++i) out[used++] = '0';
    out[used] = '\0';
    return used;
}

static size_t make_fixed(double value, int precision, bool alternate, char* out, size_t capacity) {
    if (precision < 0) precision = 6;
    if (precision > 12) precision = 12;
    if (value < 0.0) value = -value;
    if (!capacity) return 0;
    if (value >= 0x1p64) return make_large_fixed(value, precision, alternate, out, capacity);

    uint64_t scale = 1;
    for (int i = 0; i < precision; ++i) scale *= 10U;

    uint64_t whole = (uint64_t)value;
    double fractional_value = value - (double)whole;
    uint64_t fraction = round_fraction_to_even(fractional_value, scale, whole);
    if (fraction >= scale) {
        fraction -= scale;
        ++whole;
    }

    char whole_text[32];
    size_t whole_len = u64_digits(whole, 10, false, whole_text);
    size_t point_and_fraction = precision ? (size_t)precision + 1U : (alternate ? 1U : 0U);
    if (whole_len + point_and_fraction + 1U > capacity) return 0;
    memcpy(out, whole_text, whole_len);
    size_t used = whole_len;
    if (precision || alternate) out[used++] = '.';
    if (precision) {
        uint64_t divisor = scale / 10U;
        for (int i = 0; i < precision; ++i) {
            uint64_t digit = divisor ? fraction / divisor : 0;
            out[used++] = (char)('0' + (digit % 10U));
            if (divisor) fraction %= divisor;
            if (divisor > 1) divisor /= 10U;
            else divisor = 0;
        }
    }
    out[used] = '\0';
    return used;
}

static double scale_decimal(double value, int power) {
    while (power >= 100) { value *= 1.0e100; power -= 100; }
    while (power <= -100) { value /= 1.0e100; power += 100; }
    double scale = 1.0;
    if (power > 0) {
        for (int i = 0; i < power; ++i) scale *= 10.0;
        value *= scale;
    } else if (power < 0) {
        for (int i = 0; i > power; --i) scale *= 10.0;
        value /= scale;
    }
    return value;
}

static double normalize_decimal(double value, int* exponent) {
    *exponent = 0;
    if (value <= 0.0) return 0.0;
    double original = value;
    while (value >= 10.0 && *exponent < 400) { value /= 10.0; ++*exponent; }
    while (value < 1.0 && *exponent > -400) { value *= 10.0; --*exponent; }
    if (*exponent > 0 && *exponent <= 308) {
        double scale = 1.0;
        for (int i = 0; i < *exponent; ++i) scale *= 10.0;
        value = original / scale;
    }
    return value;
}

static size_t make_scientific(double value, int precision, bool upper,
                              bool alternate, char* out, size_t capacity) {
    if (precision < 0) precision = 6;
    if (precision > 12) precision = 12;
    int exponent = 0;
    (void)normalize_decimal(value, &exponent);
    uint64_t scale = 1;
    for (int i = 0; i < precision; ++i) scale *= 10U;

    uint64_t rounded = round_to_even(scale_decimal(value, precision - exponent));
    if (rounded >= scale * 10U) {
        rounded /= 10U;
        ++exponent;
    }
    uint64_t whole = scale ? rounded / scale : rounded;
    uint64_t fraction = scale ? rounded % scale : 0;
    unsigned magnitude = (unsigned)(exponent < 0 ? -exponent : exponent);
    size_t exponent_digits = magnitude >= 100U ? 3U : 2U;
    size_t mantissa_length = 1U + ((precision || alternate) ? (size_t)precision + 1U : 0U);
    size_t required = mantissa_length + 2U + exponent_digits + 1U;
    if (!capacity || required > capacity) return 0;

    size_t used = 0;
    out[used++] = (char)('0' + (whole % 10U));
    if (precision || alternate) out[used++] = '.';
    if (precision) {
        uint64_t divisor = scale / 10U;
        for (int i = 0; i < precision; ++i) {
            uint64_t digit = divisor ? fraction / divisor : 0;
            out[used++] = (char)('0' + (digit % 10U));
            if (divisor) fraction %= divisor;
            if (divisor > 1) divisor /= 10U;
            else divisor = 0;
        }
    }
    out[used++] = upper ? 'E' : 'e';
    out[used++] = exponent < 0 ? '-' : '+';
    if (magnitude >= 100U) out[used++] = (char)('0' + (magnitude / 100U) % 10U);
    else if (magnitude < 10U) out[used++] = '0';
    if (magnitude >= 10U) out[used++] = (char)('0' + (magnitude / 10U) % 10U);
    out[used++] = (char)('0' + magnitude % 10U);
    out[used] = '\0';
    return used;
}

static size_t trim_fraction(char* text, size_t length) {
    size_t point = length;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] == '.') { point = i; break; }
    }
    if (point == length) return length;
    while (length > point + 1U && text[length - 1U] == '0') text[--length] = '\0';
    if (length == point + 1U) text[--length] = '\0';
    return length;
}

static size_t make_float(double value, char spec, int precision, bool alternate, char* out, size_t capacity) {
    bool upper = spec == 'F' || spec == 'E' || spec == 'G';
    if (value != value) {
        const char* word = upper ? "NAN" : "nan";
        memcpy(out, word, 4);
        return 3;
    }
    if (isinf(value)) {
        const char* word = upper ? "INF" : "inf";
        memcpy(out, word, 4);
        return 3;
    }

    double magnitude = value < 0.0 ? -value : value;
    if (precision < 0) precision = 6;
    if (precision > 12) precision = 12;
    if (spec == 'g' || spec == 'G') {
        int significant = precision == 0 ? 1 : precision;
        if (significant > 9) significant = 9;

        int exponent = 0;
        (void)normalize_decimal(magnitude, &exponent);
        if (magnitude > 0.0) {
            uint64_t scale = 1;
            for (int i = 1; i < significant; ++i) scale *= 10U;
            uint64_t rounded = round_to_even(scale_decimal(magnitude,
                                                          significant - 1 - exponent));
            if (rounded >= scale * 10U) ++exponent;
        }

        if (magnitude > 0.0 && (exponent < -4 || exponent >= significant)) {
            size_t length = make_scientific(magnitude, significant - 1, upper,
                                            alternate, out, capacity);
            if (!alternate && length) {
                char* e = strchr(out, upper ? 'E' : 'e');
                if (e) {
                    size_t mantissa_length = (size_t)(e - out);
                    size_t suffix_length = length - mantissa_length;
                    size_t trimmed = trim_fraction(out, mantissa_length);
                    memmove(out + trimmed, e, suffix_length + 1U);
                    length = trimmed + suffix_length;
                }
            }
            return length;
        }

        int decimals = significant - exponent - 1;
        if (magnitude == 0.0) decimals = significant - 1;
        if (decimals < 0) decimals = 0;
        if (decimals > 12) decimals = 12;
        size_t length = make_fixed(magnitude, decimals, alternate, out, capacity);
        if (!alternate && length) length = trim_fraction(out, length);
        return length;
    }
    if (spec == 'e' || spec == 'E')
        return make_scientific(magnitude, precision, upper, alternate, out, capacity);
    return make_fixed(magnitude, precision, alternate, out, capacity);
}

static int format_vsnprintf(char* buffer, size_t capacity, const char* format, va_list input) {
    format_out_t out = {buffer, capacity, 0, 0};
    va_list ap;
    va_copy(ap, input);
    if (!format) format = "(null)";
    while (*format) {
        if (*format != '%') { out_char(&out, *format++); continue; }
        ++format;
        if (*format == '%') { out_char(&out, '%'); ++format; continue; }
        bool left = false, plus = false, space = false, alternate = false, zero = false;
        bool parsing = true;
        while (parsing) {
            switch (*format) {
                case '-': left = true; ++format; break;
                case '+': plus = true; ++format; break;
                case ' ': space = true; ++format; break;
                case '#': alternate = true; ++format; break;
                case '0': zero = true; ++format; break;
                default: parsing = false; break;
            }
        }
        int width = 0;
        if (*format == '*') {
            width = va_arg(ap, int); ++format;
            if (width < 0) {
                left = true;
                width = width == INT_MIN ? 1024 : -width;
            }
        } else {
            while (*format >= '0' && *format <= '9') {
                if (width < 100000) width = width * 10 + (*format - '0');
                ++format;
            }
        }
        int precision = -1;
        if (*format == '.') {
            ++format;
            precision = 0;
            if (*format == '*') {
                precision = va_arg(ap, int); ++format;
                if (precision < 0) precision = -1;
            } else {
                while (*format >= '0' && *format <= '9') {
                    if (precision < 100000) precision = precision * 10 + (*format - '0');
                    ++format;
                }
            }
        }
        int length = 0;
        if (*format == 'h') { ++format; length = 2; if (*format == 'h') { ++format; length = 1; } }
        else if (*format == 'l') { ++format; length = 3; if (*format == 'l') { ++format; length = 4; } }
        else if (*format == 'z') { ++format; length = 5; }
        else if (*format == 'j') { ++format; length = 6; }
        else if (*format == 't') { ++format; length = 7; }
        else if (*format == 'L') { ++format; length = 8; }
        char spec = *format;
        if (!spec) break;
        ++format;
        if (spec == 's') {
            if (precision > 65536) precision = 65536;
        } else if (precision > 32) {
            precision = 32;
        }
        if (width > 1024) width = 1024;

        if (spec == 'd' || spec == 'i') {
            int64_t value = signed_argument(&ap, length);
            bool negative = value < 0;
            uint64_t magnitude = negative ? (uint64_t)(-(value + 1)) + 1U : (uint64_t)value;
            emit_number(&out, magnitude, negative, 10, false, false, plus, space,
                        left, zero, width, precision, false);
        } else if (spec == 'u' || spec == 'o' || spec == 'x' || spec == 'X') {
            unsigned base = spec == 'o' ? 8U : ((spec == 'x' || spec == 'X') ? 16U : 10U);
            emit_number(&out, unsigned_argument(&ap, length), false, base, spec == 'X',
                        alternate, false, false, left, zero, width, precision, false);
        } else if (spec == 'p') {
            uintptr_t value = (uintptr_t)va_arg(ap, void*);
            emit_number(&out, (uint64_t)value, false, 16, false, false, false, false,
                        left, zero, width, precision, true);
        } else if (spec == 'c') {
            char c = (char)va_arg(ap, int);
            emit_padded_text(&out, &c, 1, width, left);
        } else if (spec == 's') {
            const char* text = va_arg(ap, const char*);
            if (!text) text = "(null)";
            size_t n = 0;
            if (precision >= 0) {
                while (n < (size_t)precision && text[n]) ++n;
            } else {
                n = strlen(text);
            }
            emit_padded_text(&out, text, n, width, left);
        } else if (spec == 'n') {
            void* ptr = va_arg(ap, void*);
            if (ptr) {
                if (length == 1) *(signed char*)ptr = (signed char)out.total;
                else if (length == 2) *(short*)ptr = (short)out.total;
                else if (length == 3) *(long*)ptr = (long)out.total;
                else if (length == 4) *(long long*)ptr = (long long)out.total;
                else if (length == 5) *(ptrdiff_t*)ptr = (ptrdiff_t)out.total;
                else if (length == 6) *(intmax_t*)ptr = (intmax_t)out.total;
                else if (length == 7) *(ptrdiff_t*)ptr = (ptrdiff_t)out.total;
                else *(int*)ptr = (int)out.total;
            }
        } else if (spec == 'f' || spec == 'F' || spec == 'e' || spec == 'E' || spec == 'g' || spec == 'G') {
            double value = length == 8 ? (double)va_arg(ap, long double) : va_arg(ap, double);
            bool negative = value < 0.0 || (value == 0.0 && __builtin_signbit(value));
            char sign = negative ? '-' : (plus ? '+' : (space ? ' ' : 0));
            /* Fixed-format DBL_MAX can occupy 309 integer digits plus precision. */
            char number[384];
            size_t n = make_float(value, spec, precision, alternate, number, sizeof(number));
            size_t pad = width > (int)(n + (sign ? 1U : 0U)) ? (size_t)(width - (int)(n + (sign ? 1U : 0U))) : 0;
            if (!left && !zero) while (pad > 0) { out_char(&out, ' '); --pad; }
            if (sign) out_char(&out, sign);
            if (!left && zero) while (pad > 0) { out_char(&out, '0'); --pad; }
            out_bytes(&out, number, n);
            if (left) while (pad > 0) { out_char(&out, ' '); --pad; }
        } else {
            out_char(&out, '%');
            out_char(&out, spec);
        }
    }
    if (capacity && buffer) buffer[out.used] = '\0';
    va_end(ap);
    return (int)out.total;
}

int vsnprintf(char* str, size_t size, const char* format, va_list ap) {
    return format_vsnprintf(str, size, format, ap);
}

int snprintf(char* str, size_t size, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    int result = format_vsnprintf(str, size, format, ap);
    va_end(ap);
    return result;
}

int sprintf(char* str, const char* format, ...) {
    va_list ap;
    va_start(ap, format);
    int result = format_vsnprintf(str, 65536U, format, ap);
    va_end(ap);
    return result;
}
