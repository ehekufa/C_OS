# Raylib UI on C_OS

C_OS now routes the **entire visible 2D interface** through Raylib's public
2D drawing API: boot splash, installer/OOBE, desktop shell, windows, taskbar and
tray, panels, dialogs, native apps, and browser UI. Screen code submits shapes,
text, icons, sprites, wallpaper, and the software cursor through Raylib calls.
`cos_raylib_ui.hpp` contains small C_OS conveniences for theme colors, integer
geometry, and embedded assets; those helpers call Raylib APIs rather than
rasterizing pixels themselves. The old `cos_gfx` namespace remains as a
compatibility surface for non-migrated external code, but is no longer the
screen code's drawing path.

This is a **bare-metal Raylib port**, not a complete upstream Raylib build.
Raylib 5.5's public headers and license are checked in under
`third_party/raylib/`. Upstream `rshapes.c` supplies the 2D shape algorithms;
`gui/src/raylib_c_os.cpp` implements C_OS window, input, frame, text, and texture
entry points; and `gui/src/raylib_rlgl_fb.cpp` plus the private framebuffer
rasterizer implement a software `rlgl` subset. All of those draw into the
existing C_OS framebuffer—there is no OpenGL/EGL device backend and no second
framebuffer.

## Visible UI coverage

- Boot splash, installer/OOBE, desktop wallpaper, desktop icons, windows,
  chrome, taskbar/tray, menus, quick settings, widgets, dialogs, and native
  application/browser content submit drawing through Raylib's 2D API.
- Raylib shape calls are rasterized by upstream `rshapes.c` through the
  software `rlgl` adapter. The adapter supports 2D lines, triangles and quads,
  per-vertex colors/alpha, texture coordinates, and framebuffer clipping.
- `DrawText`, `DrawTextEx`, `DrawTextPro` (C_OS's current 90-degree rotated
  case), and text measurement are connected to C_OS's embedded Ubuntu font
  faces. Font glyphs are rasterized in software by the existing font backend.
- `LoadTextureFromImage`, `IsTextureValid`, texture updates/unloading, and
  `DrawTexture*` use a bounded software texture registry. Current embedded
  RGBA icons/sprites and the RGB565 desktop wallpaper are uploaded and drawn
  via Raylib texture calls. Supported texture formats are grayscale,
  gray-alpha, R5G6B5, R8G8B8, R5G5B5A1, R4G4B4A4, and R8G8B8A8. Sampling is
  point-filtered; filter/wrap configuration and mipmap generation are limited.
- `BeginDrawing`/`EndDrawing`, target FPS, time, keyboard/mouse state and cursor
  flags are backed by C_OS's PIT, PS/2 and framebuffer services. Dirty-region
  tracking is retained only as C_OS frame scheduling/clipping; scene content
  inside each damage region is drawn using Raylib calls.

The shared Ran UI policy remains separate: `apps/ui_logic.rn` provides scalar
hit-test/menu helpers through generated C and does not render graphics.

## Deliberate port limits

The following are **not** claimed as implemented: upstream `rcore.c`, Raylib's
OpenGL `rlgl`, file-based image codecs (`LoadImage`/`LoadTexture`), full atlas
font loading and all text APIs, 3D/models/shaders, render textures, GPU-only
texture formats, normal window creation/resizing, and Raylib audio. The current
software `rlgl` backend only targets the 2D C_OS framebuffer path. C_OS's
PC-speaker music app remains independent of Raylib audio.

## Regenerating and testing

```sh
SINGULARITY=/path/to/singularity python3 tools/generate_ran_ui_logic.py
make test-raylib-port test-ran-ui-logic test-ran-minesweeper
make -j2 ARCH=i386 kernel
make -j2 ARCH=x86_64 kernel
```

The Ran-generated UI functions use a narrow scalar C ABI; this does not expand
Ran's current FFI or make arbitrary Raylib calls available directly from Ran.
