#ifndef COS_CSS_HPP
#define COS_CSS_HPP

#include "theme.hpp"

namespace cos_css {

/* Fixed shell roles resolved once at startup or when SystemTheme changes. */
enum Element : uint8_t {
    DESKTOP = 0,
    WINDOW_ACTIVE,
    WINDOW_INACTIVE,
    WINDOW_TITLE_ACTIVE,
    WINDOW_TITLE_INACTIVE,
    DOCK,
    MENU,
    QUICK_PANEL,
    WIDGETS_PANEL,
    SYSTEM_CARD,
    SEARCH,
    SEARCH_HOVER,
    SEARCH_FOCUSED,
    CARD,
    CARD_HOVER,
    CARD_CONNECTED,
    CONTROL_BUTTON,
    CONTROL_BUTTON_ACTIVE,
    TASK_SLOT,
    TASK_SLOT_RUNNING,
    TASK_SLOT_ACTIVE,
    TRAY,
    TRAY_ACTIVE,
    MENU_ITEM,
    MENU_ITEM_HOVER,
    MENU_ITEM_SELECTED,
    DESKTOP_ICON,
    ELEMENT_COUNT
};

struct Style {
    uint32_t background;  /* 0xRRGGBB */
    uint32_t foreground;  /* 0xRRGGBB */
    uint32_t border;      /* 0xRRGGBB */
    uint32_t shadow;      /* 0xRRGGBB */
    uint32_t sheen;       /* 0xRRGGBB */
    int16_t shadow_x;
    int16_t shadow_y;
    uint8_t background_alpha;
    uint8_t foreground_alpha;
    uint8_t border_alpha;
    uint8_t shadow_alpha;
    uint8_t sheen_alpha;
    uint8_t sheen_color_alpha;
    uint8_t border_width;
    uint8_t border_radius;
    uint8_t shadow_blur;
};

/*
 * The built-in stylesheet is embedded in the kernel. A text override, when
 * present, is appended to it and is limited to 4096 bytes. Parsing happens
 * only here; style() is a constant-time cached lookup in the frame loop.
 */
bool init(const SystemTheme& theme, const char* override_css = nullptr,
          size_t override_length = 0);
bool update_theme(const SystemTheme& theme);
const Style& style(Element element);
bool initialized();

} // namespace cos_css

#endif
