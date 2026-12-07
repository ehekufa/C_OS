.section .rodata
.balign 16

/* RGBA sprite atlas: 16 row-major 32x32 frames. See SpriteId in cos_gfx.hpp. */
.global cos_ui_sprites_rgba_start
.global cos_ui_sprites_rgba_end
.type cos_ui_sprites_rgba_start, @object
cos_ui_sprites_rgba_start:
    .incbin "gui/assets/runtime/cos_ui_sprites.rgba"
cos_ui_sprites_rgba_end:
.size cos_ui_sprites_rgba_start, cos_ui_sprites_rgba_end - cos_ui_sprites_rgba_start

.section .note.GNU-stack,"",@progbits
