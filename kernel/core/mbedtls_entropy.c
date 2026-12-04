#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "mbedtls/entropy.h"

static bool cpu_has_rdrand(void) {
    static int cached = -1;
    if (cached >= 0) return cached != 0;

    uint32_t eax = 1, ebx = 0, ecx = 0, edx = 0;
    __asm__ volatile("cpuid"
                     : "+a"(eax), "=b"(ebx), "+c"(ecx), "=d"(edx)
                     :
                     : "memory");
    (void)ebx;
    (void)edx;
    cached = (ecx & (1U << 30)) != 0;
    return cached != 0;
}

static bool rdrand32(uint32_t* value) {
    if (!value || !cpu_has_rdrand()) return false;
    for (unsigned attempt = 0; attempt < 10; attempt++) {
        unsigned char ready;
        uint32_t sample;
        __asm__ volatile("rdrand %0; setc %1"
                         : "=r"(sample), "=qm"(ready)
                         :
                         : "cc");
        if (ready) {
            *value = sample;
            return true;
        }
    }
    return false;
}

/* Mbed TLS registers this callback as a strong entropy source. RDRAND is
 * supported by the selected v86 CPU and uses crypto.getRandomValues() there. */
int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen) {
    (void)data;
    if (!olen || (len && !output)) return -1;
    *olen = 0;

    size_t done = 0;
    while (done < len) {
        uint32_t word;
        if (!rdrand32(&word)) {
            if (done) memset(output, 0, done);
            return -1;
        }
        size_t take = len - done;
        if (take > sizeof(word)) take = sizeof(word);
        memcpy(output + done, &word, take);
        done += take;
    }

    *olen = done;
    return 0;
}
