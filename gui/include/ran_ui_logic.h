#ifndef COS_RAN_UI_LOGIC_H
#define COS_RAN_UI_LOGIC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Generated from apps/ui_logic.rn. Coordinates use half-open rectangles. */
int64_t cos_ran_ui_point_in_rect(int64_t point_x, int64_t point_y,
                                 int64_t rect_x, int64_t rect_y,
                                 int64_t rect_width, int64_t rect_height);
/* direction < 0 moves up; direction > 0 moves down; result is clamped. */
int64_t cos_ran_ui_menu_selection_step(int64_t selection, int64_t direction,
                                       int64_t item_count);

#ifdef __cplusplus
}
#endif

#endif /* COS_RAN_UI_LOGIC_H */
