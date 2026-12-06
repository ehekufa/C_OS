#include "ran_runtime.h"
#include "ran_minesweeper.h"
#define r_sin(x) sin(x)
#define r_cos(x) cos(x)
#define r_sqrt(x) sqrt(x)
#define r_abs_f64(x) fabs(x)
#define r_atan2(y,x) atan2(y,x)
#define r_rand() rn_random_f64()
static void rn_bootstrap_release_slot(rn_i64_array **slot) { rn_array_free_owned(*slot); *slot = NULL; }
#define r_alloc_array(n) rn_array_alloc(n)
#define r_free(a) rn_bootstrap_release_slot(&(a))
#define r_array_len(a) _Generic((a), rn_frozen_i64: rn_frozen_len, rn_owned_buffer *: rn_buffer_len, const rn_owned_buffer *: rn_buffer_len, default: rn_array_len)(a)
#define r_unicode_class(c) rn_unicode_class(c)
#define r_text_byte_len(s) rn_text_byte_len(s)
#define r_text_copy_bytes(a,i,s) rn_text_copy_bytes(a,i,s,0)
#define r_read_bytes_into(p,a) rn_read_bytes_into(p,a,0)
#define r_write_bytes(p,a,n) rn_write_bytes(p,a,n,0)
#define r_try_write_bytes(p,a,n) rn_try_write_bytes(p,a,n)
#define r_try_replace_bytes(p,a,n) rn_try_replace_bytes(p,a,n)
#define r_try_read_bytes_into(p,a) rn_try_read_bytes_into(p,a)
#define r_open_line_input(p) rn_open_line_input(p)
#define r_read_line_input(h,b) rn_read_line_input(h,b)
#define r_close_line_input(h) rn_close_line_input(h)
#define r_open_line_input_bytes(b,n) rn_open_line_input_bytes(b,n)
#define r_open_directory_input(p) rn_open_directory_input(p)
#define r_read_directory_input(h,b) rn_read_directory_input(h,b)
#define r_close_directory_input(h) rn_close_directory_input(h)
#define r_read_source_into(p,n,a,i) rn_read_source_into(p,n,a,i,0)
#define r_read_project_into(e,m,p,n,a,i) rn_read_project_into(e,m,p,n,a,i,0)
#define r_argument_into(i,a) rn_argument_into(i,a,0)
#define r_source_parent_length(p,n) rn_source_parent_length(p,n,0)
#define r_now_ms() rn_now_ms()
#define r_elapsed_ms(t) rn_elapsed_ms(t)
#define r_delta_seconds(t) rn_delta_seconds(t)
#ifdef __APPLE__
#define RN_FFI_LABEL(s) "_" s
#else
#define RN_FFI_LABEL(s) s
#endif
static void rn_refs_4(rn_i64_array **value, int hold) {
if (hold) rn_array_retain(*value); else rn_array_release(*value);
}
static rn_i64_array *rn_hold_4(rn_i64_array *value) { rn_refs_4(&value, 1); return value; }
static void rn_set_4(rn_i64_array **slot, rn_i64_array *value) {
value = rn_hold_4(value); rn_refs_4(slot, 0); *slot = value;
}
static int64_t rn_fn_1(int64_t rn_v_0, int64_t rn_v_1);
static int64_t rn_fn_2(int64_t rn_v_0, int64_t rn_v_1);
static int64_t rn_fn_3(int64_t rn_v_0, int64_t rn_v_1);
static int64_t rn_fn_4(int64_t rn_v_0);
static void rn_fn_5(void);
static int64_t rn_fn_1(int64_t rn_v_0, int64_t rn_v_1) {
int64_t rn_e_0;
int64_t rn_e_1;
int64_t rn_e_2;
int64_t rn_e_3;
int64_t rn_e_4;
int64_t rn_e_5;
int64_t rn_e_6;
int64_t rn_e_7;
int64_t rn_e_8;
int64_t rn_e_9;
int64_t rn_e_10;
int64_t rn_e_11;
int64_t rn_e_12;
int64_t rn_e_13;
int64_t rn_e_14;
int64_t rn_e_15;
int64_t rn_e_16;
int64_t rn_e_17;
int64_t rn_e_18;
int64_t rn_e_19;
int64_t rn_e_20;
int64_t rn_e_21;
int64_t rn_e_22;
int64_t rn_e_23;
int64_t rn_e_24;
int64_t rn_e_25;
int64_t rn_e_26;
int64_t rn_e_27;
int64_t rn_e_28;
int64_t rn_e_29;
int64_t rn_e_30;
int64_t rn_e_31;
int64_t rn_e_32;
int64_t rn_e_33;
int64_t rn_e_34;
int64_t rn_e_35;
int64_t rn_v_2 = INT64_C(0);
int64_t rn_v_3 = INT64_C(0);
while ((_Bool)(((rn_e_0 = rn_v_3), (rn_e_1 = rn_v_1), rn_e_0 <= rn_e_1))) {
rn_v_2 = ((rn_e_2 = rn_v_2), (rn_e_3 = rn_v_0), rn_i64_add(rn_e_2, rn_e_3));
if ((_Bool)(((rn_e_4 = rn_v_2), (rn_e_5 = INT64_C(2147483647)), rn_e_4 >= rn_e_5))) {
rn_v_2 = ((rn_e_6 = rn_v_2), (rn_e_7 = INT64_C(2147483647)), rn_i64_sub(rn_e_6, rn_e_7));
}
rn_v_3 = ((rn_e_8 = rn_v_3), (rn_e_9 = INT64_C(1)), rn_i64_add(rn_e_8, rn_e_9));
}
int64_t rn_v_4 = INT64_C(0);
while ((_Bool)(((rn_e_10 = rn_v_4), (rn_e_11 = rn_v_1), rn_e_10 <= rn_e_11))) {
rn_v_2 = ((rn_e_14 = ((rn_e_12 = rn_v_2), (rn_e_13 = rn_v_1), rn_i64_add(rn_e_12, rn_e_13))), (rn_e_15 = INT64_C(1)), rn_i64_add(rn_e_14, rn_e_15));
if ((_Bool)(((rn_e_16 = rn_v_2), (rn_e_17 = INT64_C(2147483647)), rn_e_16 >= rn_e_17))) {
rn_v_2 = ((rn_e_18 = rn_v_2), (rn_e_19 = INT64_C(2147483647)), rn_i64_sub(rn_e_18, rn_e_19));
}
rn_v_2 = ((rn_e_22 = ((rn_e_20 = rn_v_2), (rn_e_21 = rn_v_4), rn_i64_add(rn_e_20, rn_e_21))), (rn_e_23 = INT64_C(17)), rn_i64_add(rn_e_22, rn_e_23));
if ((_Bool)(((rn_e_24 = rn_v_2), (rn_e_25 = INT64_C(2147483647)), rn_e_24 >= rn_e_25))) {
rn_v_2 = ((rn_e_26 = rn_v_2), (rn_e_27 = INT64_C(2147483647)), rn_i64_sub(rn_e_26, rn_e_27));
}
rn_v_2 = ((rn_e_28 = rn_v_2), (rn_e_29 = INT64_C(48271)), rn_i64_add(rn_e_28, rn_e_29));
if ((_Bool)(((rn_e_30 = rn_v_2), (rn_e_31 = INT64_C(2147483647)), rn_e_30 >= rn_e_31))) {
rn_v_2 = ((rn_e_32 = rn_v_2), (rn_e_33 = INT64_C(2147483647)), rn_i64_sub(rn_e_32, rn_e_33));
}
rn_v_4 = ((rn_e_34 = rn_v_4), (rn_e_35 = INT64_C(1)), rn_i64_add(rn_e_34, rn_e_35));
}
return rn_v_2;
rn_missing_return("bootstrap function");
return 0;
}
static int64_t rn_fn_2(int64_t rn_v_0, int64_t rn_v_1) {
int64_t rn_e_0;
int64_t rn_e_1;
int64_t rn_e_2;
int64_t rn_e_3;
int64_t rn_e_4;
int64_t rn_e_5;
int64_t rn_e_6;
int64_t rn_e_7;
int64_t rn_e_8;
int64_t rn_e_9;
int64_t rn_e_10;
int64_t rn_e_11;
int64_t rn_e_12;
int64_t rn_e_13;
int64_t rn_e_14;
int64_t rn_e_15;
int64_t rn_e_16;
int64_t rn_e_17;
int64_t rn_e_18;
int64_t rn_e_19;
int64_t rn_e_20;
int64_t rn_e_21;
int64_t rn_e_22;
int64_t rn_e_23;
if ((_Bool)((((rn_e_0 = rn_v_1), (rn_e_1 = INT64_C(0)), rn_e_0 < rn_e_1) || ((rn_e_2 = rn_v_1), (rn_e_3 = INT64_C(81)), rn_e_2 >= rn_e_3)))) {
return INT64_C(0);
}
int64_t rn_v_2 = ((rn_e_4 = rn_v_0), (rn_e_5 = rn_v_1), rn_fn_1(rn_e_4, rn_e_5));
int64_t rn_v_3 = INT64_C(0);
int64_t rn_v_4 = INT64_C(0);
while ((_Bool)(((rn_e_6 = rn_v_4), (rn_e_7 = INT64_C(81)), rn_e_6 < rn_e_7))) {
if ((_Bool)(((rn_e_8 = rn_v_4), (rn_e_9 = rn_v_1), rn_e_8 != rn_e_9))) {
int64_t rn_v_5 = ((rn_e_10 = rn_v_0), (rn_e_11 = rn_v_4), rn_fn_1(rn_e_10, rn_e_11));
if ((_Bool)((((rn_e_12 = rn_v_5), (rn_e_13 = rn_v_2), rn_e_12 < rn_e_13) || ((((rn_e_14 = rn_v_5), (rn_e_15 = rn_v_2), rn_e_14 == rn_e_15) && ((rn_e_16 = rn_v_4), (rn_e_17 = rn_v_1), rn_e_16 < rn_e_17)))))) {
rn_v_3 = ((rn_e_18 = rn_v_3), (rn_e_19 = INT64_C(1)), rn_i64_add(rn_e_18, rn_e_19));
}
}
rn_v_4 = ((rn_e_20 = rn_v_4), (rn_e_21 = INT64_C(1)), rn_i64_add(rn_e_20, rn_e_21));
}
if ((_Bool)(((rn_e_22 = rn_v_3), (rn_e_23 = INT64_C(10)), rn_e_22 < rn_e_23))) {
return INT64_C(1);
}
return INT64_C(0);
rn_missing_return("bootstrap function");
return 0;
}
static int64_t rn_fn_3(int64_t rn_v_0, int64_t rn_v_1) {
int64_t rn_e_0;
int64_t rn_e_1;
int64_t rn_e_2;
int64_t rn_e_3;
int64_t rn_e_4;
int64_t rn_e_5;
int64_t rn_e_6;
int64_t rn_e_7;
int64_t rn_e_8;
int64_t rn_e_9;
int64_t rn_e_10;
int64_t rn_e_11;
int64_t rn_e_12;
int64_t rn_e_13;
int64_t rn_e_14;
int64_t rn_e_15;
int64_t rn_e_16;
int64_t rn_e_17;
int64_t rn_e_18;
int64_t rn_e_19;
int64_t rn_e_20;
int64_t rn_e_21;
int64_t rn_e_22;
int64_t rn_e_23;
int64_t rn_e_24;
int64_t rn_e_25;
int64_t rn_e_26;
int64_t rn_e_27;
int64_t rn_e_28;
int64_t rn_e_29;
int64_t rn_e_30;
int64_t rn_e_31;
int64_t rn_e_32;
int64_t rn_e_33;
int64_t rn_e_34;
int64_t rn_e_35;
int64_t rn_e_36;
int64_t rn_e_37;
int64_t rn_e_38;
int64_t rn_e_39;
int64_t rn_e_40;
int64_t rn_e_41;
int64_t rn_e_42;
int64_t rn_e_43;
int64_t rn_e_44;
int64_t rn_e_45;
if ((_Bool)((((rn_e_0 = rn_v_1), (rn_e_1 = INT64_C(0)), rn_e_0 < rn_e_1) || ((rn_e_2 = rn_v_1), (rn_e_3 = INT64_C(81)), rn_e_2 >= rn_e_3)))) {
return INT64_C(0);
}
int64_t rn_v_2 = INT64_C(0);
int64_t rn_v_3 = rn_v_1;
while ((_Bool)(((rn_e_4 = rn_v_3), (rn_e_5 = INT64_C(9)), rn_e_4 >= rn_e_5))) {
rn_v_3 = ((rn_e_6 = rn_v_3), (rn_e_7 = INT64_C(9)), rn_i64_sub(rn_e_6, rn_e_7));
rn_v_2 = ((rn_e_8 = rn_v_2), (rn_e_9 = INT64_C(1)), rn_i64_add(rn_e_8, rn_e_9));
}
int64_t rn_v_4 = INT64_C(0);
int64_t rn_v_5 = rn_i64_neg(INT64_C(1));
while ((_Bool)(((rn_e_10 = rn_v_5), (rn_e_11 = INT64_C(1)), rn_e_10 <= rn_e_11))) {
int64_t rn_v_6 = rn_i64_neg(INT64_C(1));
while ((_Bool)(((rn_e_12 = rn_v_6), (rn_e_13 = INT64_C(1)), rn_e_12 <= rn_e_13))) {
int64_t rn_v_7 = ((rn_e_14 = rn_v_2), (rn_e_15 = rn_v_5), rn_i64_add(rn_e_14, rn_e_15));
int64_t rn_v_8 = ((rn_e_16 = rn_v_3), (rn_e_17 = rn_v_6), rn_i64_add(rn_e_16, rn_e_17));
if ((_Bool)(((((((rn_e_18 = rn_v_7), (rn_e_19 = INT64_C(0)), rn_e_18 >= rn_e_19) && ((rn_e_20 = rn_v_7), (rn_e_21 = INT64_C(9)), rn_e_20 < rn_e_21)) && ((rn_e_22 = rn_v_8), (rn_e_23 = INT64_C(0)), rn_e_22 >= rn_e_23)) && ((rn_e_24 = rn_v_8), (rn_e_25 = INT64_C(9)), rn_e_24 < rn_e_25)) && ((((rn_e_26 = rn_v_6), (rn_e_27 = INT64_C(0)), rn_e_26 != rn_e_27) || ((rn_e_28 = rn_v_5), (rn_e_29 = INT64_C(0)), rn_e_28 != rn_e_29)))))) {
int64_t rn_v_9 = INT64_C(0);
int64_t rn_v_10 = INT64_C(0);
while ((_Bool)(((rn_e_30 = rn_v_9), (rn_e_31 = rn_v_7), rn_e_30 < rn_e_31))) {
rn_v_10 = ((rn_e_32 = rn_v_10), (rn_e_33 = INT64_C(9)), rn_i64_add(rn_e_32, rn_e_33));
rn_v_9 = ((rn_e_34 = rn_v_9), (rn_e_35 = INT64_C(1)), rn_i64_add(rn_e_34, rn_e_35));
}
rn_v_10 = ((rn_e_36 = rn_v_10), (rn_e_37 = rn_v_8), rn_i64_add(rn_e_36, rn_e_37));
rn_v_4 = ((rn_e_38 = rn_v_4), (rn_e_39 = ((rn_e_40 = rn_v_0), (rn_e_41 = rn_v_10), rn_fn_2(rn_e_40, rn_e_41))), rn_i64_add(rn_e_38, rn_e_39));
}
rn_v_6 = ((rn_e_42 = rn_v_6), (rn_e_43 = INT64_C(1)), rn_i64_add(rn_e_42, rn_e_43));
}
rn_v_5 = ((rn_e_44 = rn_v_5), (rn_e_45 = INT64_C(1)), rn_i64_add(rn_e_44, rn_e_45));
}
return rn_v_4;
rn_missing_return("bootstrap function");
return 0;
}
static int64_t rn_fn_4(int64_t rn_v_0) {
int64_t rn_e_0;
int64_t rn_e_1;
int64_t rn_e_2;
int64_t rn_e_3;
int64_t rn_e_4;
int64_t rn_e_5;
int64_t rn_e_6;
int64_t rn_e_7;
int64_t rn_v_1 = INT64_C(0);
int64_t rn_v_2 = INT64_C(0);
while ((_Bool)(((rn_e_0 = rn_v_2), (rn_e_1 = INT64_C(81)), rn_e_0 < rn_e_1))) {
rn_v_1 = ((rn_e_2 = rn_v_1), (rn_e_3 = ((rn_e_4 = rn_v_0), (rn_e_5 = rn_v_2), rn_fn_2(rn_e_4, rn_e_5))), rn_i64_add(rn_e_2, rn_e_3));
rn_v_2 = ((rn_e_6 = rn_v_2), (rn_e_7 = INT64_C(1)), rn_i64_add(rn_e_6, rn_e_7));
}
return rn_v_1;
rn_missing_return("bootstrap function");
return 0;
}
static void rn_fn_5(void) {
int64_t rn_e_0;
int64_t rn_e_1;
int64_t rn_v_0 = INT64_C(12345);
rn_print_i64(rn_fn_4(rn_v_0));
rn_print_i64(((rn_e_0 = rn_v_0), (rn_e_1 = INT64_C(40)), rn_fn_3(rn_e_0, rn_e_1)));
}

/* Public C ABI generated from Ran source declarations. */
int64_t cos_ran_minesweeper_is_mine(int64_t seed, int64_t cell) { return rn_fn_2(seed, cell); }
int64_t cos_ran_minesweeper_adjacent_mines(int64_t seed, int64_t cell) { return rn_fn_3(seed, cell); }
int64_t cos_ran_minesweeper_board_mine_count(int64_t seed) { return rn_fn_4(seed); }
