/*
 * Embedded Open-Source Ubuntu Font Family TrueType (.ttf) Vector Outlines
 * Parsed at runtime by C_OS's freestanding C++ TrueType Bezier rasterizer
 */
.intel_syntax noprefix
.section .rodata, "a"

.align 16
.global font_ubuntu_regular_start
.global font_ubuntu_regular_end
font_ubuntu_regular_start:
    .incbin "gui/fonts/Ubuntu-Regular.ttf"
font_ubuntu_regular_end:

.align 16
.global font_ubuntu_medium_start
.global font_ubuntu_medium_end
font_ubuntu_medium_start:
    .incbin "gui/fonts/Ubuntu-Medium.ttf"
font_ubuntu_medium_end:

.align 16
.global font_ubuntu_mono_start
.global font_ubuntu_mono_end
font_ubuntu_mono_start:
    .incbin "gui/fonts/UbuntuMono-Regular.ttf"
font_ubuntu_mono_end:

.section .note.GNU-stack,"",@progbits
