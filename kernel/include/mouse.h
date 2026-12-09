#ifndef COS_MOUSE_H
#define COS_MOUSE_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MOUSE_LEFT   0x01
#define MOUSE_RIGHT  0x02
#define MOUSE_MIDDLE 0x04

typedef struct mouse_state {
    int32_t x;
    int32_t y;
    uint8_t buttons;
    int8_t  scroll_delta;
} mouse_state_t;

void mouse_init(int32_t screen_w, int32_t screen_h);
void mouse_set_bounds(int32_t screen_w, int32_t screen_h);
void mouse_get_state(mouse_state_t* out);
void mouse_set_speed(int speed_level); /* 1..5 */
int  mouse_get_speed(void);

#ifdef __cplusplus
}
#endif

#endif
