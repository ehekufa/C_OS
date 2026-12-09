.section .rodata
.balign 4

.global cos_start_logo_32_start
.global cos_start_logo_32_end
.type cos_start_logo_32_start, @object
cos_start_logo_32_start:
    .incbin "gui/assets/runtime/icons/c_os_logo_32.rgba"
cos_start_logo_32_end:
.size cos_start_logo_32_start, cos_start_logo_32_end - cos_start_logo_32_start

.section .note.GNU-stack,"",@progbits
