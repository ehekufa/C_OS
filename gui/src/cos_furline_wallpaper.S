.section .rodata
.balign 16

.global cos_furline_wallpaper_rgb565_start
.global cos_furline_wallpaper_rgb565_end
.type cos_furline_wallpaper_rgb565_start, @object
cos_furline_wallpaper_rgb565_start:
    .incbin "gui/assets/runtime/cos_furline_wallpaper.rgb565"
cos_furline_wallpaper_rgb565_end:
.size cos_furline_wallpaper_rgb565_start, cos_furline_wallpaper_rgb565_end - cos_furline_wallpaper_rgb565_start

.section .note.GNU-stack,"",@progbits
