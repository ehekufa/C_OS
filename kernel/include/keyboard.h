#ifndef COS_KEYBOARD_H
#define COS_KEYBOARD_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KEY_NONE       0
#define KEY_UP         0x101
#define KEY_DOWN       0x102
#define KEY_LEFT       0x103
#define KEY_RIGHT      0x104
#define KEY_HOME       0x105
#define KEY_END        0x106
#define KEY_PGUP       0x107
#define KEY_PGDN       0x108
#define KEY_DELETE     0x109
#define KEY_F1         0x110
#define KEY_F2         0x111
#define KEY_F3         0x112
#define KEY_F4         0x113
#define KEY_SUPER      0x120

typedef struct key_event {
    uint16_t key;
    char     ascii;
    bool     pressed;
    bool     shift;
    bool     ctrl;
    bool     alt;
    bool     super;
} key_event_t;

void keyboard_init(void);
bool keyboard_poll(key_event_t* out);
bool keyboard_is_ctrl(void);
bool keyboard_is_shift(void);
bool keyboard_is_alt(void);
bool keyboard_is_super(void);

#ifdef __cplusplus
}
#endif

#endif
