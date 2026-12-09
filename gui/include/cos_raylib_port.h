#ifndef COS_RAYLIB_PORT_H
#define COS_RAYLIB_PORT_H

/*
 * C_OS platform hooks for the Raylib 5.5 API subset implemented by the
 * freestanding framebuffer port. Raylib's public API types live in raylib.h;
 * kernel input events are forwarded through scalar hooks so the Raylib key
 * names cannot collide with C_OS's legacy KEY_* macros.
 */
#include "raylib.h"

#ifdef __cplusplus
extern "C" {
#endif

void cos_raylib_post_key_event(int key, int ascii, bool pressed, bool super_down);
void cos_raylib_sync_modifiers(bool shift_down, bool ctrl_down, bool alt_down);
void cos_raylib_post_mouse_state(int x, int y, unsigned int buttons, int scroll_delta);

#ifdef __cplusplus
}
#endif

#endif /* COS_RAYLIB_PORT_H */
