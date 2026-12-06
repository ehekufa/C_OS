.section .rodata
.balign 16

.global cos_app_icons_rgba_start
.global cos_app_icons_rgba_end
.type cos_app_icons_rgba_start, @object
cos_app_icons_rgba_start:
    .incbin "gui/assets/runtime/cos_app_icons.rgba"
cos_app_icons_rgba_end:
.size cos_app_icons_rgba_start, cos_app_icons_rgba_end - cos_app_icons_rgba_start

.section .note.GNU-stack,"",@progbits
