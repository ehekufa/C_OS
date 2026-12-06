#include <raylib.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

static int self_test;
static int test_frames;

int64_t cos_prism_open(void) {
    self_test = getenv("C_OS_RAN_TEST") != NULL;
    if (self_test) return 1;

    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(960, 540, "C_OS Prism | Ran + C11");
    if (!IsWindowReady()) return 0;
    SetExitKey(KEY_ESCAPE);
    SetTargetFPS(30);
    return 1;
}

int64_t cos_prism_should_close(void) {
    if (self_test) return test_frames > 0;
    return WindowShouldClose() ? 1 : 0;
}

int64_t cos_prism_draw(int64_t frame) {
    if (self_test) {
        ++test_frames;
        return frame >= 0 ? 1 : 0;
    }

    const int width = GetScreenWidth();
    const int height = GetScreenHeight();
    const float time = (float)(frame % 240) * 0.02618f;
    const float center_x = width * 0.69f;
    const float center_y = height * 0.46f;
    const float orbit_x = center_x + 108.0f * (float)cos(time);
    const float orbit_y = center_y + 42.0f * (float)sin(time * 0.8f);

    BeginDrawing();
    DrawRectangleGradientV(0, 0, width, height,
                           (Color){89, 38, 94, 255},
                           (Color){29, 71, 127, 255});
    DrawCircleLines((int)center_x, (int)center_y, 216.0f, (Color){197, 164, 255, 115});
    DrawCircleLines((int)center_x, (int)center_y, 152.0f, (Color){230, 167, 210, 90});
    DrawCircleLines((int)center_x, (int)center_y, 91.0f, (Color){45, 77, 145, 220});
    DrawCircle((int)orbit_x, (int)orbit_y, 10.0f, (Color){216, 172, 255, 255});
    DrawCircle((int)(center_x - 68.0f), (int)(center_y + 61.0f), 5.0f, (Color){230, 167, 210, 255});

    DrawText("C_OS", 54, height - 142, 54, (Color){247, 244, 252, 255});
    DrawText("RAN + C11 + RAYLIB", 58, height - 75, 19, (Color){220, 211, 231, 255});
    DrawText("ESC  close", width - 150, height - 37, 16, (Color){247, 244, 252, 220});
    EndDrawing();
    return 1;
}

int64_t cos_prism_close(void) {
    if (!self_test && IsWindowReady()) CloseWindow();
    return 0;
}
