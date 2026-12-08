#include "ran_runtime.h"
#include "ran_ui_logic.h"
#define r_sin(x) sin(x)
#define r_cos(x) cos(x)
#define r_sqrt(x) sqrt(x)
#define r_abs_f64(x) fabs(x)
#define r_atan2(y,x) atan2(y,x)
#define r_rand() rn_random_f64()
static void rn_bootstrap_release_slot(rn_i64_array **slot) { rn_array_free_owned(*slot); *slot = NULL; }
#define r_alloc_array(n) rn_array_alloc(n)
#define r_free(a) rn_bootstrap_release_slot(&(a))
#define r_array_len(a) _Generic((a), rn_frozen_i64: rn_frozen_len, default: rn_array_len)(a)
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
static int64_t rn_fn_1(int64_t rn_v_0, int64_t rn_v_1, int64_t rn_v_2, int64_t rn_v_3, int64_t rn_v_4, int64_t rn_v_5);
static int64_t rn_fn_2(int64_t rn_v_0, int64_t rn_v_1, int64_t rn_v_2);
static int64_t rn_fn_1(int64_t rn_v_0, int64_t rn_v_1, int64_t rn_v_2, int64_t rn_v_3, int64_t rn_v_4, int64_t rn_v_5) {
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
if ((_Bool)((((rn_e_0 = rn_v_4), (rn_e_1 = INT64_C(0)), rn_e_0 <= rn_e_1) || ((rn_e_2 = rn_v_5), (rn_e_3 = INT64_C(0)), rn_e_2 <= rn_e_3)))) {
return INT64_C(0);
}
if ((_Bool)((((rn_e_4 = rn_v_0), (rn_e_5 = rn_v_2), rn_e_4 < rn_e_5) || ((rn_e_6 = rn_v_1), (rn_e_7 = rn_v_3), rn_e_6 < rn_e_7)))) {
return INT64_C(0);
}
if ((_Bool)((((rn_e_8 = rn_v_0), (rn_e_9 = ((rn_e_10 = rn_v_2), (rn_e_11 = rn_v_4), rn_i64_add(rn_e_10, rn_e_11))), rn_e_8 >= rn_e_9) || ((rn_e_12 = rn_v_1), (rn_e_13 = ((rn_e_14 = rn_v_3), (rn_e_15 = rn_v_5), rn_i64_add(rn_e_14, rn_e_15))), rn_e_12 >= rn_e_13)))) {
return INT64_C(0);
}
return INT64_C(1);
rn_missing_return("bootstrap function");
return 0;
}
static int64_t rn_fn_2(int64_t rn_v_0, int64_t rn_v_1, int64_t rn_v_2) {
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
if ((_Bool)(((rn_e_0 = rn_v_2), (rn_e_1 = INT64_C(0)), rn_e_0 <= rn_e_1))) {
return INT64_C(0);
}
int64_t rn_v_3 = rn_v_0;
if ((_Bool)(((rn_e_2 = rn_v_3), (rn_e_3 = INT64_C(0)), rn_e_2 < rn_e_3))) {
rn_v_3 = INT64_C(0);
}
if ((_Bool)(((rn_e_4 = rn_v_3), (rn_e_5 = rn_v_2), rn_e_4 >= rn_e_5))) {
rn_v_3 = ((rn_e_6 = rn_v_2), (rn_e_7 = INT64_C(1)), rn_i64_sub(rn_e_6, rn_e_7));
}
if ((_Bool)((((rn_e_8 = rn_v_1), (rn_e_9 = INT64_C(0)), rn_e_8 < rn_e_9) && ((rn_e_10 = rn_v_3), (rn_e_11 = INT64_C(0)), rn_e_10 > rn_e_11)))) {
rn_v_3 = ((rn_e_12 = rn_v_3), (rn_e_13 = INT64_C(1)), rn_i64_sub(rn_e_12, rn_e_13));
}
if ((_Bool)((((rn_e_14 = rn_v_1), (rn_e_15 = INT64_C(0)), rn_e_14 > rn_e_15) && ((rn_e_18 = ((rn_e_16 = rn_v_3), (rn_e_17 = INT64_C(1)), rn_i64_add(rn_e_16, rn_e_17))), (rn_e_19 = rn_v_2), rn_e_18 < rn_e_19)))) {
rn_v_3 = ((rn_e_20 = rn_v_3), (rn_e_21 = INT64_C(1)), rn_i64_add(rn_e_20, rn_e_21));
}
return rn_v_3;
rn_missing_return("bootstrap function");
return 0;
}

/* Public C ABI generated from Ran UI policy functions. */
int64_t cos_ran_ui_point_in_rect(int64_t point_x, int64_t point_y, int64_t rect_x, int64_t rect_y, int64_t rect_width, int64_t rect_height) { return rn_fn_1(point_x, point_y, rect_x, rect_y, rect_width, rect_height); }
int64_t cos_ran_ui_menu_selection_step(int64_t selection, int64_t direction, int64_t item_count) { return rn_fn_2(selection, direction, item_count); }
