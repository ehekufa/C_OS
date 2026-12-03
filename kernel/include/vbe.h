#ifndef COS_VBE_H
#define COS_VBE_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vbe_mode {
    uint32_t* fb_ptr;
    uint32_t  phys_addr;
    uint32_t  width;
    uint32_t  height;
    uint32_t  pitch;        /* bytes per scanline */
    uint32_t  bpp;
    bool      is_bgr;
} vbe_mode_t;

bool              vbe_init(uint32_t mb_magic, uint32_t mb_addr);
const vbe_mode_t* vbe_get_mode(void);
void              vbe_blit_rect(const uint32_t* src_buf, int src_w, int x, int y, int w, int h);
void              vbe_blit_full(const uint32_t* src_buf);

#ifdef __cplusplus
}
#endif

#endif
