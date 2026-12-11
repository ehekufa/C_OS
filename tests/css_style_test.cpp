#include "cos_css.hpp"

extern "C" int printf(const char* format, ...);
extern "C" long clock(void);

static constexpr double HOST_CLOCKS_PER_SEC = 1000000.0;
static volatile uint32_t g_benchmark_sink;

static bool expect(bool condition, const char* message) {
    if (condition) return true;
    printf("FAIL: %s\n", message);
    return false;
}

static SystemTheme make_theme(bool dark, int accent) {
    SystemTheme theme = {};
    theme.dark_mode = dark;
    theme.accent_idx = accent;
    theme.wallpaper_idx = 4;
    theme.dock_icon_size = 42;
    theme.show_desktop_icons = true;
    theme.russian_ui = true;
    return theme;
}

static bool test_builtin_theme() {
    const SystemTheme theme = make_theme(true, ACCENT_CYAN);
    if (!expect(cos_css::init(theme), "built-in stylesheet initialization failed")) return false;
    if (!expect(cos_css::initialized(), "CSS style cache was not initialized")) return false;
    if (!expect(cos_css::style(cos_css::DESKTOP).background ==
                (theme.surface_color() & 0x00FFFFFFU),
                "desktop background did not resolve its theme variable")) return false;
    if (!expect(cos_css::style(cos_css::WINDOW_ACTIVE).background ==
                (theme.surface_color() & 0x00FFFFFFU),
                "window background did not resolve its theme variable")) return false;
    if (!expect(cos_css::style(cos_css::WINDOW_ACTIVE).border ==
                (theme.text_color() & 0x00FFFFFFU),
                "active window did not use the high-contrast frame")) return false;
    if (!expect(cos_css::style(cos_css::WINDOW_INACTIVE).border ==
                (theme.text_color() & 0x00FFFFFFU),
                "inactive window did not retain the shared frame color")) return false;
    if (!expect(cos_css::style(cos_css::WINDOW_TITLE_ACTIVE).background ==
                (theme.surface_color() & 0x00FFFFFFU),
                "window title bar did not resolve the neutral surface")) return false;
    if (!expect(cos_css::style(cos_css::TASK_SLOT_ACTIVE).background ==
                (theme.accent_tint() & 0x00FFFFFFU),
                "active task slot style was not applied")) return false;
    if (!expect(cos_css::style(cos_css::MENU).border_radius >= 12,
                "menu radius is missing from the CSS cache")) return false;
    if (!expect(cos_css::style(cos_css::DOCK).border_radius == 0 &&
                cos_css::style(cos_css::DOCK).shadow_alpha == 0,
                "taskbar should stay edge-to-edge and flat")) return false;
    return true;
}

static bool test_override_and_theme_rebuild() {
    const SystemTheme dark = make_theme(true, ACCENT_CYAN);
    static const char override_css[] =
        "/* Override declarations cascade over the embedded stylesheet. */\n"
        ".window { background-color: rgba(12, 34, 56, 0.5); "
        "border-color: #112233; border-radius: 7px; "
        "--background-alpha: 0.75; }\n"
        ".window.active { border-color: #abc; border-width: 3px; }\n"
        ".window.inactive { --background-alpha: 0.75; }\n"
        ".menu { box-shadow: 3px 4px 8px rgba(1, 2, 3, 25%); }\n"
        ".dock { --sheen-color: rgba(20, 40, 60, 50%); "
        "--sheen-alpha: 80%; }\n"
        ".search.focused { border-width: 2px; }\n";
    if (!expect(cos_css::init(dark, override_css, sizeof(override_css) - 1U),
                "valid CSS override was rejected")) return false;

    const cos_css::Style& active = cos_css::style(cos_css::WINDOW_ACTIVE);
    const cos_css::Style& inactive = cos_css::style(cos_css::WINDOW_INACTIVE);
    if (!expect(active.background == 0x0C2238U && inactive.background == 0x0C2238U,
                "base .window selector did not cascade to both window states")) return false;
    if (!expect(active.background_alpha == 255 && inactive.background_alpha == 191,
                "CSS alpha parsing or selector specificity is incorrect")) return false;
    if (!expect(active.border == 0xAABBCCU && active.border_width == 3,
                "compound active-window selector did not override the border")) return false;
    if (!expect(inactive.border == 0x112233U && inactive.border_width == 4,
                "CSS class specificity/source-order cascade is incorrect")) return false;
    if (!expect(active.border_radius == 7 && inactive.border_radius == 7,
                "CSS pixel length did not update both window radii")) return false;

    const cos_css::Style& menu = cos_css::style(cos_css::MENU);
    if (!expect(menu.shadow_x == 3 && menu.shadow_y == 4 && menu.shadow_blur == 8,
                "box-shadow geometry was not parsed")) return false;
    if (!expect(menu.shadow == 0x010203U && menu.shadow_alpha == 64,
                "rgba shadow color was not parsed")) return false;
    const cos_css::Style& dock = cos_css::style(cos_css::DOCK);
    const uint8_t effective_sheen_alpha = (uint8_t)(
        ((uint16_t)dock.sheen_alpha * dock.sheen_color_alpha + 127U) / 255U);
    if (!expect(dock.sheen == 0x14283CU && dock.sheen_alpha == 204 &&
                dock.sheen_color_alpha == 128 && effective_sheen_alpha == 102,
                "sheen color alpha was not cascaded and combined with sheen opacity")) return false;
    if (!expect(cos_css::style(cos_css::SEARCH_FOCUSED).border_width == 2,
                "pseudo-state class selector did not resolve")) return false;

    const SystemTheme light = make_theme(false, ACCENT_CORAL);
    if (!expect(cos_css::update_theme(light), "theme style cache rebuild failed")) return false;
    if (!expect(cos_css::style(cos_css::DESKTOP).background ==
                (light.surface_color() & 0x00FFFFFFU),
                "theme change did not refresh semantic CSS colors")) return false;
    if (!expect(cos_css::style(cos_css::MENU).background ==
                (light.surface_raised() & 0x00FFFFFFU),
                "theme change did not refresh panel colors")) return false;
    if (!expect(cos_css::style(cos_css::WINDOW_ACTIVE).background == 0x0C2238U,
                "literal user override was lost on theme change")) return false;
    if (!expect(cos_css::style(cos_css::WINDOW_ACTIVE).border == 0xAABBCCU,
                "literal border override was lost on theme change")) return false;
    return true;
}

static bool test_color_syntax() {
    const SystemTheme theme = make_theme(true, ACCENT_CYAN);
    static const char colors_css[] =
        ".desktop { background-color: rgb(10, 20, 30); "
        "color: rgba(17, 34, 51, 25%); }\n"
        ".card { border-color: #1234; }\n";
    if (!expect(cos_css::init(theme, colors_css, sizeof(colors_css) - 1U),
                "color-format stylesheet was rejected")) return false;
    if (!expect(cos_css::style(cos_css::DESKTOP).background == 0x0A141EU &&
                cos_css::style(cos_css::DESKTOP).background_alpha == 255,
                "rgb() color channels were not parsed")) return false;
    if (!expect(cos_css::style(cos_css::DESKTOP).foreground == 0x112233U &&
                cos_css::style(cos_css::DESKTOP).foreground_alpha == 64,
                "rgba() text color opacity was not preserved")) return false;
    if (!expect(cos_css::style(cos_css::CARD).border == 0x112233U &&
                cos_css::style(cos_css::CARD).border_alpha == 0x44U,
                "#RGBA shorthand color was not parsed")) return false;
    return true;
}

static bool test_override_limits_and_fallback() {
    const SystemTheme theme = make_theme(true, ACCENT_CYAN);
    char oversized[4097];
    for (size_t i = 0; i < sizeof(oversized); ++i) oversized[i] = ' ';
    if (!expect(!cos_css::init(theme, oversized, sizeof(oversized)),
                "oversized stylesheet override was accepted")) return false;
    if (!expect(cos_css::style(cos_css::WINDOW_ACTIVE).background ==
                (theme.surface_color() & 0x00FFFFFFU),
                "oversized override did not fall back to the embedded stylesheet")) return false;

    static const char embedded_nul[] = {'.', 'm', 'e', 'n', 'u', ' ', '{', '\0', 'x', '}', '\0'};
    if (!expect(!cos_css::init(theme, embedded_nul, sizeof(embedded_nul) - 1U),
                "binary data was accepted as a CSS text override")) return false;
    if (!expect(cos_css::style((cos_css::Element)255).background ==
                cos_css::style(cos_css::DESKTOP).background,
                "invalid style id did not safely fall back")) return false;
    return true;
}

static void benchmark_cached_lookup() {
    const SystemTheme theme = make_theme(true, ACCENT_CYAN);
    (void)cos_css::init(theme);
    const uint32_t iterations = 2000000U;
    uint32_t checksum = 0;
    long start = clock();
    for (uint32_t i = 0; i < iterations; ++i) {
        const cos_css::Style& current =
            cos_css::style((cos_css::Element)(i % (uint32_t)cos_css::ELEMENT_COUNT));
        checksum += current.background + current.border_radius + current.shadow_alpha;
    }
    long end = clock();
    g_benchmark_sink = checksum;

    double nanoseconds = 0.0;
    if (start != -1L && end >= start)
        nanoseconds = (double)(end - start) * 1000000000.0 /
                      HOST_CLOCKS_PER_SEC / (double)iterations;
    printf("CSS cached lookup: %u roles, %u lookups, %.1f ns/lookup (sink=%u)\n",
           (uint32_t)cos_css::ELEMENT_COUNT, iterations, nanoseconds,
           (uint32_t)g_benchmark_sink);

    const uint32_t rebuilds = 300U;
    start = clock();
    for (uint32_t i = 0; i < rebuilds; ++i) (void)cos_css::init(theme);
    end = clock();
    double microseconds = 0.0;
    if (start != -1L && end >= start)
        microseconds = (double)(end - start) * 1000000.0 /
                       HOST_CLOCKS_PER_SEC / (double)rebuilds;
    printf("CSS parse/cache rebuild: %u runs, %.1f us/run (startup/theme-change only)\n",
           rebuilds, microseconds);
}

int main() {
    if (!test_builtin_theme() || !test_override_and_theme_rebuild() ||
        !test_color_syntax() || !test_override_limits_and_fallback()) return 1;
    benchmark_cached_lookup();
    printf("CSS style tests passed\n");
    return 0;
}
