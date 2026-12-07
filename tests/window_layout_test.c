#include <assert.h>
#include <stdio.h>

#include "window_layout.h"

static void test_work_area_and_halves(void) {
    cos_window_rect_t full = cos_window_placement_rect(
        COS_WINDOW_PLACE_MAXIMIZED, 1280, 720, 68, 8);
    assert(full.x == 8 && full.y == 8 && full.w == 1264 && full.h == 636);

    cos_window_rect_t left = cos_window_placement_rect(
        COS_WINDOW_PLACE_LEFT, 1280, 720, 68, 8);
    cos_window_rect_t right = cos_window_placement_rect(
        COS_WINDOW_PLACE_RIGHT, 1280, 720, 68, 8);
    assert(left.x == 8 && left.y == 8 && left.w == 632 && left.h == 636);
    assert(right.x == 640 && right.y == 8 && right.w == 632 && right.h == 636);
    assert(left.x + left.w == right.x);
    assert(right.x + right.w == 1272);
}

static void test_odd_width_and_small_display(void) {
    cos_window_rect_t left = cos_window_placement_rect(
        COS_WINDOW_PLACE_LEFT, 801, 600, 60, 8);
    cos_window_rect_t right = cos_window_placement_rect(
        COS_WINDOW_PLACE_RIGHT, 801, 600, 60, 8);
    assert(left.w + right.w == 785);
    assert(left.x + left.w == right.x);
    assert(right.x + right.w == 793);
    assert(left.h == right.h && left.h > 0);

    cos_window_rect_t tiny = cos_window_placement_rect(
        COS_WINDOW_PLACE_LEFT, 1, 1, 8, 64);
    assert(tiny.w >= 1 && tiny.h >= 1);
}

static void test_drag_snap_edges(void) {
    assert(cos_window_drag_snap_target(0, 200, 1280, 14, 8) == COS_WINDOW_PLACE_LEFT);
    assert(cos_window_drag_snap_target(1279, 200, 1280, 14, 8) == COS_WINDOW_PLACE_RIGHT);
    assert(cos_window_drag_snap_target(700, 0, 1280, 14, 8) == COS_WINDOW_PLACE_MAXIMIZED);
    assert(cos_window_drag_snap_target(640, 240, 1280, 14, 8) == COS_WINDOW_PLACE_NORMAL);
}

int main(void) {
    test_work_area_and_halves();
    test_odd_width_and_small_display();
    test_drag_snap_edges();
    puts("window placement tests passed");
    return 0;
}
