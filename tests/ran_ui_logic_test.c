#include <assert.h>

#include "ran_ui_logic.h"
#include "serial.h"

void serial_log(const char* tag, const char* message) {
    (void)tag;
    (void)message;
}

int main(void) {
    assert(cos_ran_ui_point_in_rect(0, 0, 0, 0, 10, 10) == 1);
    assert(cos_ran_ui_point_in_rect(9, 9, 0, 0, 10, 10) == 1);
    assert(cos_ran_ui_point_in_rect(10, 9, 0, 0, 10, 10) == 0);
    assert(cos_ran_ui_point_in_rect(9, 10, 0, 0, 10, 10) == 0);
    assert(cos_ran_ui_point_in_rect(-1, 0, 0, 0, 10, 10) == 0);
    assert(cos_ran_ui_point_in_rect(1, 1, 0, 0, 0, 10) == 0);
    assert(cos_ran_ui_point_in_rect(1, 1, 0, 0, 10, -1) == 0);

    assert(cos_ran_ui_menu_selection_step(0, -1, 4) == 0);
    assert(cos_ran_ui_menu_selection_step(0, 1, 4) == 1);
    assert(cos_ran_ui_menu_selection_step(3, 1, 4) == 3);
    assert(cos_ran_ui_menu_selection_step(3, -1, 4) == 2);
    assert(cos_ran_ui_menu_selection_step(-8, 1, 4) == 1);
    assert(cos_ran_ui_menu_selection_step(99, -1, 4) == 2);
    assert(cos_ran_ui_menu_selection_step(2, 1, 0) == 0);
    assert(cos_ran_ui_menu_selection_step(2, -1, -1) == 0);
    return 0;
}
