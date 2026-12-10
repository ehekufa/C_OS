#ifndef COS_WINDOW_LAYOUT_H
#define COS_WINDOW_LAYOUT_H

#include "types.h"

typedef enum cos_window_placement {
    COS_WINDOW_PLACE_NORMAL = 0,
    COS_WINDOW_PLACE_LEFT,
    COS_WINDOW_PLACE_RIGHT,
    COS_WINDOW_PLACE_MAXIMIZED
} cos_window_placement_t;

typedef struct cos_window_rect {
    int x;
    int y;
    int w;
    int h;
} cos_window_rect_t;

static inline cos_window_rect_t cos_window_placement_rect(cos_window_placement_t placement,
                                                          int screen_w, int screen_h,
                                                          int panel_h, int margin) {
    if (screen_w < 1) screen_w = 1;
    if (screen_h < 1) screen_h = 1;
    if (panel_h < 0) panel_h = 0;
    if (panel_h >= screen_h) panel_h = screen_h - 1;
    if (margin < 0) margin = 0;

    int work_w = screen_w - margin * 2;
    int work_h = screen_h - panel_h - margin * 2;
    if (work_w < 1) work_w = 1;
    if (work_h < 1) work_h = 1;
    cos_window_rect_t rect = {margin, margin, work_w, work_h};

    if (placement == COS_WINDOW_PLACE_LEFT) {
        rect.w = work_w / 2;
        if (rect.w < 1) rect.w = 1;
    } else if (placement == COS_WINDOW_PLACE_RIGHT) {
        rect.w = work_w - work_w / 2;
        rect.x += work_w / 2;
        if (rect.w < 1) rect.w = 1;
    }
    return rect;
}

static inline cos_window_rect_t cos_window_clamp_rect(cos_window_rect_t rect,
                                                       int screen_w, int screen_h,
                                                       int panel_h, int min_visible) {
    if (screen_w < 1) screen_w = 1;
    if (screen_h < 1) screen_h = 1;
    if (panel_h < 0) panel_h = 0;
    if (rect.w < 1) rect.w = 1;
    if (rect.h < 1) rect.h = 1;
    if (min_visible < 1) min_visible = 1;
    if (min_visible > screen_w) min_visible = screen_w;
    if (min_visible > rect.w) min_visible = rect.w;

    int min_x = -rect.w + min_visible;
    int max_x = screen_w - min_visible;
    if (rect.x < min_x) rect.x = min_x;
    if (rect.x > max_x) rect.x = max_x;

    int min_y = screen_h >= 4 ? 4 : 0;
    int max_y = screen_h - panel_h - 52;
    if (max_y < min_y) max_y = min_y;
    if (rect.y < min_y) rect.y = min_y;
    if (rect.y > max_y) rect.y = max_y;
    return rect;
}

static inline cos_window_rect_t cos_window_drag_rect(cos_window_rect_t rect,
                                                      int pointer_x, int pointer_y,
                                                      int grab_x, int grab_y,
                                                      int screen_w, int screen_h,
                                                      int panel_h, int min_visible) {
    rect.x = pointer_x - grab_x;
    rect.y = pointer_y - grab_y;
    return cos_window_clamp_rect(rect, screen_w, screen_h, panel_h, min_visible);
}

static inline cos_window_placement_t cos_window_drag_snap_target(int mouse_x, int mouse_y,
                                                                  int screen_w,
                                                                  int edge_threshold,
                                                                  int top_threshold) {
    if (screen_w < 1) return COS_WINDOW_PLACE_NORMAL;
    if (mouse_y <= top_threshold) return COS_WINDOW_PLACE_MAXIMIZED;
    if (mouse_x <= edge_threshold) return COS_WINDOW_PLACE_LEFT;
    if (mouse_x >= screen_w - 1 - edge_threshold) return COS_WINDOW_PLACE_RIGHT;
    return COS_WINDOW_PLACE_NORMAL;
}

#endif
