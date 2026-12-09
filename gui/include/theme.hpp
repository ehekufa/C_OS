#ifndef COS_THEME_HPP
#define COS_THEME_HPP

#include "types.h"

enum AccentColorId {
    ACCENT_PRISM = 0,
    ACCENT_FUCHSIA,
    ACCENT_LAVENDER,
    ACCENT_COBALT,
    ACCENT_CORAL,
    ACCENT_CRIMSON,
    ACCENT_GOLD,
    ACCENT_GRAPHITE,
    ACCENT_CYAN,
    ACCENT_COUNT
};

struct AccentPalette {
    uint32_t light_accent;
    uint32_t light_on_accent;
    uint32_t light_accent_tint;
    uint32_t light_on_accent_tint;
    uint32_t light_selection;
    uint32_t light_on_selection;

    uint32_t dark_accent;
    uint32_t dark_on_accent;
    uint32_t dark_accent_tint;
    uint32_t dark_on_accent_tint;
    uint32_t dark_selection;
    uint32_t dark_on_selection;
};

static inline const AccentPalette& get_accent_palette(int idx) {
    static const AccentPalette palettes[ACCENT_COUNT] = {
        /* The original Prism preset remains a muted blue-grey option. */
        { 0xFF566F91U, 0xFFFFFFFFU, 0xFFE5EAF1U, 0xFF2B3A4DU, 0xFFE1E7F0U, 0xFF2B3749U,
          0xFFAFC3DFU, 0xFF1F3047U, 0xFF3A4D66U, 0xFFE2EAF4U, 0xFF303D4FU, 0xFFE8EDF5U },
        /* Fuchsia */
        { 0xFF8E215FU, 0xFFFFFFFFU, 0xFFF5D8E9U, 0xFF3C1029U, 0xFFF0DCE7U, 0xFF351E2AU,
          0xFFF3A0D4U, 0xFF45112FU, 0xFF66334FU, 0xFFFFD8ECU, 0xFF4B3544U, 0xFFF4E0ECU },
        /* Lavender */
        { 0xFF5543A6U, 0xFFFFFFFFU, 0xFFE4DFFFU, 0xFF21164FU, 0xFFE5E0F7U, 0xFF29233AU,
          0xFFBDB1FFU, 0xFF271D62U, 0xFF403779U, 0xFFE7DFFFU, 0xFF3C384FU, 0xFFEAE5F5U },
        /* Cobalt */
        { 0xFF2353B8U, 0xFFFFFFFFU, 0xFFDCE5FFU, 0xFF10244FU, 0xFFDDE3F1U, 0xFF202A3AU,
          0xFFADC7FFU, 0xFF122E66U, 0xFF29467FU, 0xFFD8E3FFU, 0xFF343D50U, 0xFFE1E7F5U },
        /* Coral */
        { 0xFFA3344AU, 0xFFFFFFFFU, 0xFFF8DDE2U, 0xFF42131EU, 0xFFF1DADD, 0xFF382128U,
          0xFFFFAFBDU, 0xFF491521U, 0xFF6A3341U, 0xFFFFD9DFU, 0xFF4D3540U, 0xFFF5E0E4U },
        /* Crimson */
        { 0xFF9F2D39U, 0xFFFFFFFFU, 0xFFF6D9DCU, 0xFF3F1118U, 0xFFEFDBDDU, 0xFF352125U,
          0xFFFFB4ABU, 0xFF4A1117U, 0xFF6B3034U, 0xFFFFDAD6U, 0xFF4C3538U, 0xFFF4E0E0U },
        /* Gold */
        { 0xFF805400U, 0xFFFFFFFFU, 0xFFFFE5B5U, 0xFF332000U, 0xFFEDE0C7U, 0xFF302516,
          0xFFFFCA66U, 0xFF3B2700U, 0xFF5C4300U, 0xFFFFDEAAU, 0xFF463B29U, 0xFFF0E2C8U },
        /* Graphite */
        { 0xFF4D505DU, 0xFFFFFFFFU, 0xFFE2E2ECU, 0xFF1D1F29U, 0xFFE2E2E7U, 0xFF25252BU,
          0xFFC4C5D2U, 0xFF242532U, 0xFF3A3B49U, 0xFFE4E4F0U, 0xFF393941U, 0xFFE8E8EDU },
        /* Furline cyan, tuned for the plum C_OS Nightpaws appearance */
        { 0xFF17646AU, 0xFFFFFFFFU, 0xFFD8F6F3U, 0xFF173A3DU, 0xFFD6F1EFU, 0xFF203B3DU,
          0xFF7FF0F0U, 0xFF150B11U, 0xFF315456U, 0xFFFFECECU, 0xFF3B2B35U, 0xFFFFECECU }
    };
    int safe = (idx >= 0 && idx < ACCENT_COUNT) ? idx : 0;
    return palettes[safe];
}

struct SystemTheme {
    bool     dark_mode;
    int      accent_idx;
    int      wallpaper_idx;
    int      dock_icon_size;    /* 38..48 */
    bool     dock_autohide;
    bool     night_light;
    bool     show_desktop_icons;
    bool     russian_ui;
    int      active_workspace;  /* 0 or 1 */

    uint32_t accent_color() const {
        const AccentPalette& palette = get_accent_palette(accent_idx);
        return dark_mode ? palette.dark_accent : palette.light_accent;
    }
    uint32_t on_accent() const {
        const AccentPalette& palette = get_accent_palette(accent_idx);
        return dark_mode ? palette.dark_on_accent : palette.light_on_accent;
    }
    uint32_t accent_tint() const {
        const AccentPalette& palette = get_accent_palette(accent_idx);
        return dark_mode ? palette.dark_accent_tint : palette.light_accent_tint;
    }
    uint32_t on_accent_tint() const {
        const AccentPalette& palette = get_accent_palette(accent_idx);
        return dark_mode ? palette.dark_on_accent_tint : palette.light_on_accent_tint;
    }
    uint32_t secondary_color() const {
        return dark_mode ? 0xFFD8BCC6U : 0xFF70535FU;
    }
    uint32_t selection() const {
        const AccentPalette& palette = get_accent_palette(accent_idx);
        return dark_mode ? palette.dark_selection : palette.light_selection;
    }
    uint32_t on_selection() const {
        const AccentPalette& palette = get_accent_palette(accent_idx);
        return dark_mode ? palette.dark_on_selection : palette.light_on_selection;
    }
    uint32_t tertiary_color() const {
        return dark_mode ? 0xFFFF8CBEU : 0xFF8F3C5AU;
    }
    uint32_t surface_color() const             { return dark_mode ? 0xFF150B11U : 0xFFFFF8F5U; }
    uint32_t surface_raised() const             { return dark_mode ? 0xFF1E1218U : 0xFFF9E9EDU; }
    uint32_t surface_high() const               { return dark_mode ? 0xFF2B1A24U : 0xFFF1D9E1U; }
    uint32_t surface_highest() const            { return dark_mode ? 0xFF4A2F3AU : 0xFFE8C2CFU; }
    uint32_t text_color() const                 { return dark_mode ? 0xFFFFECECU : 0xFF28151CU; }
    uint32_t muted_text() const                 { return dark_mode ? 0xFFC8AAB4U : 0xFF75545FU; }
    uint32_t outline() const                    { return dark_mode ? 0xFFA77C89U : 0xFFD0B1BBU; }
    uint32_t outline_soft() const               { return dark_mode ? 0xFF593743U : 0xFFE1C9D0U; }
    uint32_t error_color() const                { return dark_mode ? 0xFFFF8891U : 0xFFB3261EU; }

    uint32_t accent_swatch(int idx) const {
        return get_accent_palette(idx).light_accent;
    }

    uint32_t win_bg() const          { return surface_color(); }
    uint32_t sidebar_bg() const      { return surface_raised(); }
    uint32_t header_bg() const       { return surface_raised(); }
    uint32_t card_bg() const         { return surface_high(); }
    uint32_t hover_bg() const        { return surface_highest(); }
    uint32_t selected_row_bg() const { return selection(); }
    uint32_t border_col() const      { return outline_soft(); }
    uint32_t text_primary() const    { return text_color(); }
    uint32_t text_secondary() const  { return muted_text(); }
};

extern SystemTheme g_theme;

#endif
