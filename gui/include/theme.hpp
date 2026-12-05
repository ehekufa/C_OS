#ifndef COS_THEME_HPP
#define COS_THEME_HPP

#include "types.h"

enum AccentColorId {
    ACCENT_VIOLET = 0, /* Material You Default (#6750A4 / #D0BCFF) */
    ACCENT_INDIGO,
    ACCENT_TEAL,
    ACCENT_GREEN,
    ACCENT_AMBER,
    ACCENT_CORAL,
    ACCENT_ROSE,
    ACCENT_AUBERGINE,
    ACCENT_COUNT
};

struct Md3SeedPalette {
    uint32_t light_primary;
    uint32_t light_on_primary;
    uint32_t light_primary_cont;
    uint32_t light_on_primary_cont;
    uint32_t light_secondary_cont;
    uint32_t light_on_secondary_cont;

    uint32_t dark_primary;
    uint32_t dark_on_primary;
    uint32_t dark_primary_cont;
    uint32_t dark_on_primary_cont;
    uint32_t dark_secondary_cont;
    uint32_t dark_on_secondary_cont;
};

static inline const Md3SeedPalette& get_md3_seed(int idx) {
    static const Md3SeedPalette seeds[ACCENT_COUNT] = {
        /* 0: Material You Baseline Violet (exact match to deepseek_html_20261203_305fe9.html) */
        { 0xFF6750A4U, 0xFFFFFFFFU, 0xFFEADDFFU, 0xFF21005DU, 0xFFE8DEF8U, 0xFF1D192BU,
          0xFFD0BCFFU, 0xFF381E72U, 0xFF4F378BU, 0xFFEADDFFU, 0xFF4A4458U, 0xFFE8DEF8U },
        /* 1: Windows 11 blue bloom (blue procedural fallback) */
        { 0xFF3B5BA9U, 0xFFFFFFFFU, 0xFFDBE1FFU, 0xFF001849U, 0xFFDBE2F9U, 0xFF151B2CU,
          0xFFB3C5FFU, 0xFF002B74U, 0xFF20428FU, 0xFFDBE1FFU, 0xFF404659U, 0xFFDBE2F9U },
        /* 2: Android Mint / Teal */
        { 0xFF006A6AU, 0xFFFFFFFFU, 0xFF6FF7F6U, 0xFF002020U, 0xFFCCE8E7U, 0xFF051F1FU,
          0xFF4CDADAU, 0xFF003737U, 0xFF004F50U, 0xFF6FF7F6U, 0xFF324B4BU, 0xFFCCE8E7U },
        /* 3: Emerald Forest Green */
        { 0xFF386A20U, 0xFFFFFFFFU, 0xFFB8F397U, 0xFF042100U, 0xFFD9E7CBU, 0xFF131F0DU,
          0xFF9CD67DU, 0xFF0F3900U, 0xFF205107U, 0xFFB8F397U, 0xFF3E4A36U, 0xFFD9E7CBU },
        /* 4: Warm Honey / Amber */
        { 0xFF7D5700U, 0xFFFFFFFFU, 0xFFFFDEA8U, 0xFF271900U, 0xFFECE1CFU, 0xFF251A09U,
          0xFFF9BD48U, 0xFF422C00U, 0xFF5E4100U, 0xFFFFDEA8U, 0xFF544530U, 0xFFECE1CFU },
        /* 5: Terracotta / Coral Red */
        { 0xFFB3261EU, 0xFFFFFFFFU, 0xFFF9DEDCU, 0xFF410E0BU, 0xFFF9DEDCU, 0xFF2C1513U,
          0xFFF2B8B5U, 0xFF601410U, 0xFF8C1D18U, 0xFFF9DEDCU, 0xFF5C3F3DU, 0xFFF9DEDCU },
        /* 6: Sakura Rose */
        { 0xFF984061U, 0xFFFFFFFFU, 0xFFFFD9E2U, 0xFF3E001DU, 0xFFF2DDE2U, 0xFF2B151CU,
          0xFFFFB0C8U, 0xFF5E1133U, 0xFF7B2949U, 0xFFFFD9E2U, 0xFF5A3F47U, 0xFFF2DDE2U },
        /* 7: Deep Plum / Aubergine */
        { 0xFF7D5260U, 0xFFFFFFFFU, 0xFFFFD8E4U, 0xFF31111DU, 0xFFE8DEF8U, 0xFF1D192BU,
          0xFFEFB8C8U, 0xFF492532U, 0xFF633B48U, 0xFFFFD8E4U, 0xFF4A4458U, 0xFFE8DEF8U }
    };
    int safe = (idx >= 0 && idx < ACCENT_COUNT) ? idx : 0;
    return seeds[safe];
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

    /* ===== Exact Material Design 3 Tokens ===== */
    uint32_t md_primary() const {
        const auto& s = get_md3_seed(accent_idx);
        return dark_mode ? s.dark_primary : s.light_primary;
    }
    uint32_t md_on_primary() const {
        const auto& s = get_md3_seed(accent_idx);
        return dark_mode ? s.dark_on_primary : s.light_on_primary;
    }
    uint32_t md_primary_container() const {
        const auto& s = get_md3_seed(accent_idx);
        return dark_mode ? s.dark_primary_cont : s.light_primary_cont;
    }
    uint32_t md_on_primary_container() const {
        const auto& s = get_md3_seed(accent_idx);
        return dark_mode ? s.dark_on_primary_cont : s.light_on_primary_cont;
    }
    uint32_t md_secondary() const {
        return dark_mode ? 0xFFCCC2DCU : 0xFF625B71U;
    }
    uint32_t md_secondary_container() const {
        const auto& s = get_md3_seed(accent_idx);
        return dark_mode ? s.dark_secondary_cont : s.light_secondary_cont;
    }
    uint32_t md_on_secondary_container() const {
        const auto& s = get_md3_seed(accent_idx);
        return dark_mode ? s.dark_on_secondary_cont : s.light_on_secondary_cont;
    }
    uint32_t md_tertiary() const {
        return dark_mode ? 0xFFEFB8C8U : 0xFF7D5260U;
    }
    uint32_t md_surface() const                   { return dark_mode ? 0xFF141218U : 0xFFFEF7FFU; }
    uint32_t md_surface_container() const         { return dark_mode ? 0xFF211F26U : 0xFFF3EDF7U; }
    uint32_t md_surface_container_high() const    { return dark_mode ? 0xFF2B2930U : 0xFFECE6F0U; }
    uint32_t md_surface_container_highest() const { return dark_mode ? 0xFF36343BU : 0xFFE6E0E9U; }
    uint32_t md_on_surface() const                { return dark_mode ? 0xFFE6E0E9U : 0xFF1D1B20U; }
    uint32_t md_on_surface_variant() const        { return dark_mode ? 0xFFCAC4D0U : 0xFF49454FU; }
    uint32_t md_outline() const                   { return dark_mode ? 0xFF938F99U : 0xFF79747EU; }
    uint32_t md_outline_variant() const           { return dark_mode ? 0xFF49454FU : 0xFFCAC4D0U; }
    uint32_t md_error() const                     { return dark_mode ? 0xFFF2B8B5U : 0xFFB3261EU; }

    /* Swatch preview color (always vivid light_primary so palette dots stay distinct) */
    uint32_t seed_swatch(int idx) const {
        return get_md3_seed(idx).light_primary;
    }

    /* ===== Unified Desktop / App Semantic Aliases (Material 3) ===== */
    uint32_t accent_color() const    { return md_primary(); }
    uint32_t win_bg() const          { return md_surface(); }
    uint32_t sidebar_bg() const      { return md_surface_container(); }
    uint32_t header_bg() const       { return md_surface_container(); }
    uint32_t card_bg() const         { return md_surface_container_high(); }
    uint32_t hover_bg() const        { return md_surface_container_highest(); }
    uint32_t selected_row_bg() const { return md_secondary_container(); }
    uint32_t border_col() const      { return md_outline_variant(); }
    uint32_t text_primary() const    { return md_on_surface(); }
    uint32_t text_secondary() const  { return md_on_surface_variant(); }
};

extern SystemTheme g_theme;

#endif
