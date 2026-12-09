#ifndef COS_SERIAL_H
#define COS_SERIAL_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Polled COM1 diagnostics. Logging is best-effort and never blocks indefinitely. */
void serial_write(const char* text);
void serial_write_hex32(uint32_t value);
void serial_log(const char* component, const char* event);

#ifdef __cplusplus
}
#endif

#endif /* COS_SERIAL_H */
