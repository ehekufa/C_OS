#ifndef COS_THEME_HPP
#define COS_THEME_HPP

#include "types.h"

enum AccentColorId {
    ACCENT_ORANGE = 0,
    ACCENT_AUBERGINE,
    ACCENT_BLUE,
    ACCENT_TEAL,
    ACCENT_GREEN,
    ACCENT_YELLOW,
    ACCENT_RED,
    ACCENT_PINK,
    ACCENT_COUNT
};

struct SystemTheme {
    bool     dark_mode;
    int      accent_idx;
    int      wallpaper_idx;
    int      dock_icon_size;    /* 36..48 */
    bool     dock_autohide;
    bool     night_light;
    bool     show_desktop_icons;
    bool     russian_ui;
    int      active_workspace;  /* 0 or 1 */

    uint32_t accent_color() const {
        static const uint32_t palette[ACCENT_COUNT] = {
            0xFFE95420U, /* Ubuntu Orange */
            0xFF77216FU, /* Ubuntu Aubergine */
            0xFF3584E4U, /* GNOME Blue */
            0xFF2190A4U, /* Teal */
            0xFF2EC27EU, /* Green */
            0xFFD58D00U, /* Amber/Yellow */
            0xFFE01B24U, /* Red */
            0xFFD56199U  /* Pink */
        };
        int idx = (accent_idx >= 0 && accent_idx < ACCENT_COUNT) ? accent_idx : 0;
        return palette[idx];
    }

    uint32_t win_bg() const          { return dark_mode ? 0xFF242428U : 0xFFFAFAFCU; }
    uint32_t sidebar_bg() const      { return dark_mode ? 0xFF1E1E22U : 0xFFF2F2F5U; }
    uint32_t header_bg() const       { return dark_mode ? 0xFF2B2B30U : 0xFFF6F5F8U; }
    uint32_t card_bg() const         { return dark_mode ? 0xFF303036U : 0xFFFFFFFFU; }
    uint32_t hover_bg() const        { return dark_mode ? 0xFF383840U : 0xFFE6E6ECU; }
    uint32_t selected_row_bg() const { return dark_mode ? 0xFF3A3A42U : 0xFFE2E2E8U; }
    uint32_t border_col() const      { return dark_mode ? 0xFF3C3C44U : 0xFFDCDCE2U; }
    uint32_t text_primary() const    { return dark_mode ? 0xFFF4F4F7U : 0xFF222226U; }
    uint32_t text_secondary() const  { return dark_mode ? 0xFFA6A6B2U : 0xFF656570U; }
};

extern SystemTheme g_theme;

#endif
