#ifndef COS_RAN_RUNTIME_H
#define COS_RAN_RUNTIME_H

/* Minimal freestanding ABI used by the checked-in generated Minesweeper C. */
#include "types.h"

#ifndef INT64_C
#define INT64_C(value) value##LL
#endif

typedef struct rn_i64_array rn_i64_array;
typedef struct rn_owned_buffer rn_owned_buffer;
typedef struct { const int64_t* values; int64_t length; } rn_frozen_i64;

void rn_print_i64(int64_t value);
void rn_set_arguments(int argc, char** argv);
void rn_i64_overflow(void);
void rn_i64_div_zero(void);
int64_t rn_i64_neg(int64_t value);
int64_t rn_i64_add(int64_t left, int64_t right);
int64_t rn_i64_sub(int64_t left, int64_t right);
void rn_array_free_owned(rn_i64_array* array);
void rn_array_retain(rn_i64_array* array);
void rn_array_release(rn_i64_array* array);
void rn_missing_return(const char* function_name);

#endif
