#ifndef LV_CONF_H
#define LV_CONF_H

/* Bare-Metal x86 low-overhead LVGL v9.6.0 Configuration for C_OS */

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888

/* Use our 96 MiB Bare-Metal Kernel Heap via <stdlib.h> (malloc/realloc/free -> kmalloc/krealloc/kfree) */
#define LV_USE_STDLIB_MALLOC    LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING    LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF   LV_STDLIB_BUILTIN

#define LV_STDINT_INCLUDE       <stdint.h>
#define LV_STDDEF_INCLUDE       <stddef.h>
#define LV_STDBOOL_INCLUDE      <stdbool.h>
#define LV_INTTYPES_INCLUDE     <inttypes.h>
#define LV_LIMITS_INCLUDE       <limits.h>
#define LV_STDARG_INCLUDE       <stdarg.h>

#define LV_SPRINTF_USE_FLOAT    1

/* 100% Bare-Metal (No OS / No Linux) */
#define LV_USE_OS               LV_OS_NONE

/* Cap software refreshes at 50 FPS; idle CPUs stay halted between PIT interrupts. */
#define LV_DEF_REFR_PERIOD      20
#define LV_DPI_DEF              130

/* Software 2D Anti-Aliased Renderer */
#define LV_USE_DRAW_SW          1
#define LV_DRAW_SW_COMPLEX      1
#define LV_DRAW_SW_SHADOW_CACHE_SIZE 0
#define LV_DRAW_SW_CIRCLE_CACHE_SIZE 8
#define LV_DRAW_SW_ASM          LV_DRAW_SW_ASM_NONE

#define LV_USE_FLOAT            1
#define LV_USE_MATRIX           1

/* Logging & Asserts (lightweight for bare-metal speed) */
#define LV_USE_LOG              0
#define LV_USE_ASSERT_NULL          0
#define LV_USE_ASSERT_MALLOC        0
#define LV_USE_ASSERT_STYLE         0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ           0

/* TrueType (.ttf) Vector Font Engine (stb_truetype) for Ubuntu Regular/Medium/Mono + Cyrillic */
#define LV_USE_TINY_TTF                 1
#define LV_TINY_TTF_FILE_SUPPORT        0
/* Bound per-font glyph/bitmap caches for low-memory virtual machines. */
#define LV_TINY_TTF_CACHE_GLYPH_CNT     256

/* Built-in fallback font */
#define LV_FONT_MONTSERRAT_14           1
#define LV_FONT_DEFAULT                 &lv_font_montserrat_14
#define LV_TXT_ENC                      LV_TXT_ENC_UTF8

/* Only widgets used by the installer, desktop and bundled apps; keyboard uses buttonmatrix. */
#define LV_USE_ANIMIMG          0
#define LV_USE_ARC              0
#define LV_USE_BAR              1
#define LV_USE_BUTTON           1
#define LV_USE_BUTTONMATRIX     1
#define LV_USE_CALENDAR         0
#define LV_USE_CANVAS           0
#define LV_USE_CHART            1
#define LV_USE_CHECKBOX         0
#define LV_USE_DROPDOWN         1
#define LV_USE_IMAGE            1
#define LV_USE_IMAGEBUTTON      0
#define LV_USE_KEYBOARD         1
#define LV_USE_LABEL            1
#define LV_USE_LED              0
#define LV_USE_LINE             0
#define LV_USE_LIST             0
#define LV_USE_MENU             0
#define LV_USE_MSGBOX           1
#define LV_USE_ROLLER           0
#define LV_USE_SCALE            0
#define LV_USE_SLIDER           1
#define LV_USE_SPAN             0
#define LV_USE_SPINBOX          0
#define LV_USE_SPINNER          0
#define LV_USE_SWITCH           1
#define LV_USE_TEXTAREA         1
#define LV_USE_TABLE            0
#define LV_USE_TABVIEW          0
#define LV_USE_TILEVIEW         0
#define LV_USE_WIN              0

/* The shell styles its controls directly, retaining only the default display theme. */
#define LV_USE_THEME_DEFAULT    1
#define LV_USE_THEME_SIMPLE     0
#define LV_USE_FLEX             1
#define LV_USE_GRID             0

/* Disable external OS-specific codecs/drivers */
#define LV_USE_FS_STDIO         0
#define LV_USE_FS_MEMFS         1
#define LV_FS_MEMFS_LETTER      'M'
#define LV_USE_FS_POSIX         0
#define LV_USE_LODEPNG          1
#define LV_USE_LIBPNG           0
#define LV_USE_TJPGD            1
#define LV_USE_LIBJPEG_TURBO    0
#define LV_USE_BMP              0
#define LV_USE_GIF              0
#define LV_USE_THORVG           0
#define LV_USE_VECTOR_GRAPHIC   0
#define LV_USE_SVG              0

#endif /* LV_CONF_H */
