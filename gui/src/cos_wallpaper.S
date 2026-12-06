.section .rodata
.balign 16

.global cos_gradient_wallpaper_rgb565_start
.global cos_gradient_wallpaper_rgb565_end
.type cos_gradient_wallpaper_rgb565_start, @object
cos_gradient_wallpaper_rgb565_start:
    .incbin "gui/assets/runtime/cos_gradient_wallpaper.rgb565"
cos_gradient_wallpaper_rgb565_end:
.size cos_gradient_wallpaper_rgb565_start, cos_gradient_wallpaper_rgb565_end - cos_gradient_wallpaper_rgb565_start

.section .note.GNU-stack,"",@progbits
