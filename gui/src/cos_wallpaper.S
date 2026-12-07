.section .rodata
.balign 16

.global cos_wallpaper_rgb565_start
.global cos_wallpaper_rgb565_end
.type cos_wallpaper_rgb565_start, @object
cos_wallpaper_rgb565_start:
    .incbin "gui/assets/runtime/cos_wallpaper.rgb565"
cos_wallpaper_rgb565_end:
.size cos_wallpaper_rgb565_start, cos_wallpaper_rgb565_end - cos_wallpaper_rgb565_start

.section .note.GNU-stack,"",@progbits
