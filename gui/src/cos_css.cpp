#include "cos_css.hpp"
#include "string.h"
#include "desktop_stylesheet_generated.hpp"

namespace cos_css {
namespace {

static constexpr size_t CSS_OVERRIDE_MAX = 4096U;
static constexpr size_t CSS_PROPERTY_MAX = 48U;
static constexpr size_t CSS_VALUE_MAX = 160U;

enum CssPropertySlot : uint8_t {
    CSS_BACKGROUND = 0,
    CSS_FOREGROUND,
    CSS_BORDER,
    CSS_BORDER_WIDTH,
    CSS_BORDER_RADIUS,
    CSS_BOX_SHADOW,
    CSS_BACKGROUND_ALPHA,
    CSS_BORDER_ALPHA,
    CSS_SHEEN_ALPHA,
    CSS_SHEEN_COLOR,
    CSS_SHEEN_COLOR_ALPHA,
    CSS_PROPERTY_COUNT
};

static Style g_styles[ELEMENT_COUNT];
static uint8_t g_specificity[ELEMENT_COUNT][CSS_PROPERTY_COUNT];
static char g_override_css[CSS_OVERRIDE_MAX + 1U];
static size_t g_override_length;
static bool g_initialized;

struct CssColor {
    uint32_t rgb;
    uint8_t alpha;
};

struct CssNumber {
    int32_t milli;
    bool percent;
    bool decimal;
};

static bool ascii_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static char ascii_lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c;
}

static void trim_range(const char** begin, const char** end) {
    while (*begin < *end && ascii_space(**begin)) ++*begin;
    while (*end > *begin && ascii_space((*end)[-1])) --*end;
}

static bool range_equal(const char* begin, const char* end, const char* text) {
    size_t length = (size_t)(end - begin);
    if (strlen(text) != length) return false;
    for (size_t i = 0; i < length; ++i)
        if (ascii_lower(begin[i]) != ascii_lower(text[i])) return false;
    return true;
}

static bool range_starts_with(const char* begin, const char* end,
                              const char* text) {
    size_t length = strlen(text);
    if ((size_t)(end - begin) < length) return false;
    for (size_t i = 0; i < length; ++i)
        if (ascii_lower(begin[i]) != ascii_lower(text[i])) return false;
    return true;
}

static void skip_space(const char** cursor, const char* end) {
    while (*cursor < end && ascii_space(**cursor)) ++*cursor;
}

static bool parse_number(const char** cursor, const char* end, CssNumber* out) {
    if (!cursor || !*cursor || !out) return false;
    const char* p = *cursor;
    skip_space(&p, end);
    bool negative = false;
    if (p < end && (*p == '+' || *p == '-')) {
        negative = *p == '-';
        ++p;
    }

    bool has_digit = false;
    int32_t whole = 0;
    while (p < end && *p >= '0' && *p <= '9') {
        has_digit = true;
        if (whole < 100000) {
            whole = whole * 10 + (*p - '0');
            if (whole > 100000) whole = 100000;
        }
        ++p;
    }

    bool decimal = false;
    int32_t fraction = 0;
    int fraction_digits = 0;
    if (p < end && *p == '.') {
        decimal = true;
        ++p;
        while (p < end && *p >= '0' && *p <= '9') {
            has_digit = true;
            if (fraction_digits < 3) {
                fraction = fraction * 10 + (*p - '0');
                ++fraction_digits;
            }
            ++p;
        }
    }
    if (!has_digit) return false;
    while (fraction_digits < 3) {
        fraction *= 10;
        ++fraction_digits;
    }

    bool percent = false;
    if (p < end && *p == '%') {
        percent = true;
        ++p;
    }

    int32_t milli = whole * 1000 + fraction;
    out->milli = negative ? -milli : milli;
    out->percent = percent;
    out->decimal = decimal;
    *cursor = p;
    return true;
}

static int clamp_int(int value, int minimum, int maximum) {
    if (value < minimum) return minimum;
    if (value > maximum) return maximum;
    return value;
}

static uint8_t alpha_from_css(const CssNumber& number) {
    int32_t milli = number.milli;
    if (number.percent) {
        milli = clamp_int(milli, 0, 100000);
        return (uint8_t)((milli * 255 + 50000) / 100000);
    }
    if (milli <= 0) return 0;
    milli = clamp_int(milli, 0, 1000);
    return (uint8_t)((milli * 255 + 500) / 1000);
}

static uint8_t alpha_from_setting(const CssNumber& number) {
    if (number.percent) return alpha_from_css(number);
    if (!number.decimal && number.milli > 1000)
        return (uint8_t)clamp_int((number.milli + 500) / 1000, 0, 255);
    return alpha_from_css(number);
}

static bool parse_alpha(const char* begin, const char* end, uint8_t* alpha) {
    if (!alpha) return false;
    trim_range(&begin, &end);
    const char* p = begin;
    CssNumber number = {};
    if (!parse_number(&p, end, &number)) return false;
    skip_space(&p, end);
    if (p != end) return false;
    *alpha = alpha_from_setting(number);
    return true;
}

static bool parse_channel(const char** cursor, const char* end, uint8_t* channel) {
    CssNumber number = {};
    if (!parse_number(cursor, end, &number)) return false;
    int32_t value;
    if (number.percent) {
        int32_t percent = clamp_int(number.milli, 0, 100000);
        value = (percent * 255 + 50000) / 100000;
    } else {
        value = (number.milli + (number.milli >= 0 ? 500 : -500)) / 1000;
    }
    *channel = (uint8_t)clamp_int((int)value, 0, 255);
    return true;
}

static bool parse_hex_color(const char* begin, const char* end, CssColor* out) {
    if (!out || begin >= end || *begin != '#') return false;
    ++begin;
    size_t length = (size_t)(end - begin);
    uint8_t channels[4] = {0, 0, 0, 255};
    if (length == 3 || length == 4) {
        for (size_t i = 0; i < length; ++i) {
            char c = begin[i];
            int nibble = c >= '0' && c <= '9' ? c - '0' :
                         (ascii_lower(c) >= 'a' && ascii_lower(c) <= 'f'
                          ? ascii_lower(c) - 'a' + 10 : -1);
            if (nibble < 0) return false;
            channels[i] = (uint8_t)(nibble * 17);
        }
    } else if (length == 6 || length == 8) {
        for (size_t i = 0; i < length / 2; ++i) {
            char high_char = begin[i * 2];
            char low_char = begin[i * 2 + 1];
            int high = high_char >= '0' && high_char <= '9' ? high_char - '0' :
                       (ascii_lower(high_char) >= 'a' && ascii_lower(high_char) <= 'f'
                        ? ascii_lower(high_char) - 'a' + 10 : -1);
            int low = low_char >= '0' && low_char <= '9' ? low_char - '0' :
                      (ascii_lower(low_char) >= 'a' && ascii_lower(low_char) <= 'f'
                       ? ascii_lower(low_char) - 'a' + 10 : -1);
            if (high < 0 || low < 0) return false;
            channels[i] = (uint8_t)(high * 16 + low);
        }
    } else {
        return false;
    }
    out->rgb = ((uint32_t)channels[0] << 16) |
               ((uint32_t)channels[1] << 8) | channels[2];
    out->alpha = channels[3];
    return true;
}

static bool theme_variable(const char* begin, const char* end,
                           const SystemTheme& theme, CssColor* out) {
    if (!out) return false;
    uint32_t value;
    if (range_equal(begin, end, "--surface")) value = theme.surface_color();
    else if (range_equal(begin, end, "--surface-raised")) value = theme.surface_raised();
    else if (range_equal(begin, end, "--surface-high")) value = theme.surface_high();
    else if (range_equal(begin, end, "--surface-highest")) value = theme.surface_highest();
    else if (range_equal(begin, end, "--text")) value = theme.text_color();
    else if (range_equal(begin, end, "--text-muted")) value = theme.muted_text();
    else if (range_equal(begin, end, "--outline")) value = theme.outline();
    else if (range_equal(begin, end, "--outline-soft")) value = theme.outline_soft();
    else if (range_equal(begin, end, "--accent")) value = theme.accent_color();
    else if (range_equal(begin, end, "--accent-tint")) value = theme.accent_tint();
    else if (range_equal(begin, end, "--on-accent")) value = theme.on_accent();
    else if (range_equal(begin, end, "--on-accent-tint")) value = theme.on_accent_tint();
    else if (range_equal(begin, end, "--selection")) value = theme.selection();
    else if (range_equal(begin, end, "--on-selection")) value = theme.on_selection();
    else if (range_equal(begin, end, "--shadow"))
        value = theme.dark_mode ? 0xFF0E080BU : 0xFF4A2F3AU;
    else if (range_equal(begin, end, "--error")) value = theme.error_color();
    else return false;

    out->rgb = value & 0x00FFFFFFU;
    out->alpha = 255;
    return true;
}

static bool parse_rgb_function(const char* begin, const char* end,
                               const SystemTheme& theme, CssColor* out) {
    bool has_alpha = range_starts_with(begin, end, "rgba(");
    const char* cursor = begin + (has_alpha ? 5 : 4);
    uint8_t channels[4] = {0, 0, 0, 255};
    for (int i = 0; i < 3; ++i) {
        if (!parse_channel(&cursor, end, &channels[i])) return false;
        skip_space(&cursor, end);
        const bool needs_comma = i < 2 || has_alpha;
        if (cursor >= end || *cursor != (needs_comma ? ',' : ')')) return false;
        ++cursor;
    }
    if (has_alpha) {
        CssNumber alpha_number = {};
        if (!parse_number(&cursor, end, &alpha_number)) return false;
        channels[3] = alpha_from_css(alpha_number);
        skip_space(&cursor, end);
        if (cursor >= end || *cursor != ')') return false;
        ++cursor;
    }
    skip_space(&cursor, end);
    if (cursor != end) return false;
    out->rgb = ((uint32_t)channels[0] << 16) |
               ((uint32_t)channels[1] << 8) | channels[2];
    out->alpha = channels[3];
    (void)theme;
    return true;
}

static bool parse_color(const char* begin, const char* end,
                        const SystemTheme& theme, CssColor* out) {
    if (!out) return false;
    trim_range(&begin, &end);
    if (begin >= end) return false;

    if (range_starts_with(begin, end, "var(") && end[-1] == ')') {
        const char* name_begin = begin + 4;
        const char* name_end = end - 1;
        trim_range(&name_begin, &name_end);
        return theme_variable(name_begin, name_end, theme, out);
    }
    if (*begin == '#') return parse_hex_color(begin, end, out);
    if (range_starts_with(begin, end, "rgba(") ||
        range_starts_with(begin, end, "rgb("))
        return parse_rgb_function(begin, end, theme, out);
    if (range_equal(begin, end, "transparent")) {
        out->rgb = 0;
        out->alpha = 0;
        return true;
    }
    if (range_equal(begin, end, "white")) {
        out->rgb = 0xFFFFFFU;
        out->alpha = 255;
        return true;
    }
    if (range_equal(begin, end, "black")) {
        out->rgb = 0;
        out->alpha = 255;
        return true;
    }
    if (range_equal(begin, end, "red")) {
        out->rgb = 0xFF0000U;
        out->alpha = 255;
        return true;
    }
    if (range_equal(begin, end, "blue")) {
        out->rgb = 0x0000FFU;
        out->alpha = 255;
        return true;
    }
    if (range_equal(begin, end, "gray") || range_equal(begin, end, "grey")) {
        out->rgb = 0x808080U;
        out->alpha = 255;
        return true;
    }
    return false;
}

static bool parse_length(const char* begin, const char* end, int* value) {
    if (!value) return false;
    trim_range(&begin, &end);
    const char* cursor = begin;
    CssNumber number = {};
    if (!parse_number(&cursor, end, &number) || number.percent) return false;
    skip_space(&cursor, end);
    if (cursor < end) {
        if (end - cursor != 2 || ascii_lower(cursor[0]) != 'p' ||
            ascii_lower(cursor[1]) != 'x') return false;
        cursor = end;
    }
    if (cursor != end) return false;
    int32_t rounded = number.milli;
    rounded += rounded >= 0 ? 500 : -500;
    *value = (int)(rounded / 1000);
    return true;
}

static bool parse_box_shadow(const char* begin, const char* end,
                             const SystemTheme& theme, Style* style) {
    if (!style) return false;
    trim_range(&begin, &end);
    if (range_equal(begin, end, "none")) {
        style->shadow = 0;
        style->shadow_alpha = 0;
        style->shadow_x = 0;
        style->shadow_y = 0;
        style->shadow_blur = 0;
        return true;
    }

    int lengths[3] = {0, 0, 0};
    int length_count = 0;
    const char* cursor = begin;
    while (length_count < 3) {
        skip_space(&cursor, end);
        if (cursor >= end) break;
        const char* token_begin = cursor;
        while (cursor < end && !ascii_space(*cursor)) ++cursor;
        const char* token_end = cursor;
        int parsed = 0;
        if (!parse_length(token_begin, token_end, &parsed)) {
            cursor = token_begin;
            break;
        }
        lengths[length_count++] = parsed;
    }
    if (length_count < 2) return false;
    skip_space(&cursor, end);
    CssColor color = {};
    if (!parse_color(cursor, end, theme, &color)) return false;
    style->shadow_x = (int16_t)clamp_int(lengths[0], -64, 64);
    style->shadow_y = (int16_t)clamp_int(lengths[1], -64, 64);
    style->shadow_blur = (uint8_t)clamp_int(length_count == 3 ? lengths[2] : 0, 0, 48);
    style->shadow = color.rgb;
    style->shadow_alpha = color.alpha;
    return true;
}

static uint32_t element_bit(Element element) {
    return 1U << (uint32_t)element;
}

static uint32_t selector_mask(const char* begin, const char* end) {
    trim_range(&begin, &end);
    if (range_equal(begin, end, ".desktop"))
        return element_bit(DESKTOP);
    if (range_equal(begin, end, ".window"))
        return element_bit(WINDOW_ACTIVE) | element_bit(WINDOW_INACTIVE);
    if (range_equal(begin, end, ".window.active"))
        return element_bit(WINDOW_ACTIVE);
    if (range_equal(begin, end, ".window.inactive"))
        return element_bit(WINDOW_INACTIVE);
    if (range_equal(begin, end, ".window-title"))
        return element_bit(WINDOW_TITLE_ACTIVE) | element_bit(WINDOW_TITLE_INACTIVE);
    if (range_equal(begin, end, ".window-title.active"))
        return element_bit(WINDOW_TITLE_ACTIVE);
    if (range_equal(begin, end, ".window-title.inactive"))
        return element_bit(WINDOW_TITLE_INACTIVE);
    if (range_equal(begin, end, ".dock"))
        return element_bit(DOCK);
    if (range_equal(begin, end, ".menu"))
        return element_bit(MENU);
    if (range_equal(begin, end, ".quick-panel"))
        return element_bit(QUICK_PANEL);
    if (range_equal(begin, end, ".widgets-panel"))
        return element_bit(WIDGETS_PANEL);
    if (range_equal(begin, end, ".system-card"))
        return element_bit(SYSTEM_CARD);
    if (range_equal(begin, end, ".search"))
        return element_bit(SEARCH) | element_bit(SEARCH_HOVER) |
               element_bit(SEARCH_FOCUSED);
    if (range_equal(begin, end, ".search.hover"))
        return element_bit(SEARCH_HOVER);
    if (range_equal(begin, end, ".search.focused"))
        return element_bit(SEARCH_FOCUSED);
    if (range_equal(begin, end, ".card"))
        return element_bit(CARD) | element_bit(CARD_HOVER) |
               element_bit(CARD_CONNECTED);
    if (range_equal(begin, end, ".card.hover"))
        return element_bit(CARD_HOVER);
    if (range_equal(begin, end, ".card.connected"))
        return element_bit(CARD_CONNECTED);
    if (range_equal(begin, end, ".control-button"))
        return element_bit(CONTROL_BUTTON) | element_bit(CONTROL_BUTTON_ACTIVE);
    if (range_equal(begin, end, ".control-button.active"))
        return element_bit(CONTROL_BUTTON_ACTIVE);
    if (range_equal(begin, end, ".task-slot"))
        return element_bit(TASK_SLOT) | element_bit(TASK_SLOT_RUNNING) |
               element_bit(TASK_SLOT_ACTIVE);
    if (range_equal(begin, end, ".task-slot.running"))
        return element_bit(TASK_SLOT_RUNNING);
    if (range_equal(begin, end, ".task-slot.active"))
        return element_bit(TASK_SLOT_ACTIVE);
    if (range_equal(begin, end, ".tray"))
        return element_bit(TRAY) | element_bit(TRAY_ACTIVE);
    if (range_equal(begin, end, ".tray.active"))
        return element_bit(TRAY_ACTIVE);
    if (range_equal(begin, end, ".menu-item"))
        return element_bit(MENU_ITEM) | element_bit(MENU_ITEM_HOVER) |
               element_bit(MENU_ITEM_SELECTED);
    if (range_equal(begin, end, ".menu-item.hover"))
        return element_bit(MENU_ITEM_HOVER);
    if (range_equal(begin, end, ".menu-item.selected"))
        return element_bit(MENU_ITEM_SELECTED);
    if (range_equal(begin, end, ".desktop-icon"))
        return element_bit(DESKTOP_ICON);
    return 0;
}

static uint8_t selector_specificity(const char* begin, const char* end) {
    trim_range(&begin, &end);
    uint8_t classes = 0;
    for (const char* cursor = begin; cursor < end; ++cursor) {
        if (*cursor == '.' && classes < 255U) ++classes;
    }
    return classes;
}

static bool specificity_wins(Element element, CssPropertySlot property,
                             uint8_t specificity) {
    uint8_t& previous = g_specificity[(uint32_t)element][(uint32_t)property];
    if (specificity < previous) return false;
    previous = specificity; /* Equal specificity follows normal source order. */
    return true;
}

static void apply_declaration(Element element, const char* property_begin,
                              const char* property_end, const char* value_begin,
                              const char* value_end, uint8_t specificity,
                              const SystemTheme& theme) {
    if ((uint32_t)element >= (uint32_t)ELEMENT_COUNT) return;
    trim_range(&property_begin, &property_end);
    trim_range(&value_begin, &value_end);
    if (property_begin >= property_end || value_begin >= value_end ||
        (size_t)(property_end - property_begin) > CSS_PROPERTY_MAX ||
        (size_t)(value_end - value_begin) > CSS_VALUE_MAX) return;

    Style& current = g_styles[(uint32_t)element];
    CssColor color = {};
    int length = 0;
    uint8_t alpha = 0;
    if (range_equal(property_begin, property_end, "background-color") ||
        range_equal(property_begin, property_end, "background")) {
        if (parse_color(value_begin, value_end, theme, &color)) {
            if (specificity_wins(element, CSS_BACKGROUND, specificity))
                current.background = color.rgb;
            if (specificity_wins(element, CSS_BACKGROUND_ALPHA, specificity))
                current.background_alpha = color.alpha;
        }
    } else if (range_equal(property_begin, property_end, "color")) {
        if (parse_color(value_begin, value_end, theme, &color) &&
            specificity_wins(element, CSS_FOREGROUND, specificity)) {
            current.foreground = color.rgb;
            current.foreground_alpha = color.alpha;
        }
    } else if (range_equal(property_begin, property_end, "border-color")) {
        if (parse_color(value_begin, value_end, theme, &color)) {
            if (specificity_wins(element, CSS_BORDER, specificity))
                current.border = color.rgb;
            if (specificity_wins(element, CSS_BORDER_ALPHA, specificity))
                current.border_alpha = color.alpha;
        }
    } else if (range_equal(property_begin, property_end, "border-width")) {
        if (parse_length(value_begin, value_end, &length) &&
            specificity_wins(element, CSS_BORDER_WIDTH, specificity))
            current.border_width = (uint8_t)clamp_int(length, 0, 4);
    } else if (range_equal(property_begin, property_end, "border-radius")) {
        if (parse_length(value_begin, value_end, &length) &&
            specificity_wins(element, CSS_BORDER_RADIUS, specificity))
            current.border_radius = (uint8_t)clamp_int(length, 0, 64);
    } else if (range_equal(property_begin, property_end, "box-shadow")) {
        Style shadow_style = current;
        if (parse_box_shadow(value_begin, value_end, theme, &shadow_style) &&
            specificity_wins(element, CSS_BOX_SHADOW, specificity)) {
            current.shadow = shadow_style.shadow;
            current.shadow_alpha = shadow_style.shadow_alpha;
            current.shadow_x = shadow_style.shadow_x;
            current.shadow_y = shadow_style.shadow_y;
            current.shadow_blur = shadow_style.shadow_blur;
        }
    } else if (range_equal(property_begin, property_end, "--background-alpha")) {
        if (parse_alpha(value_begin, value_end, &alpha) &&
            specificity_wins(element, CSS_BACKGROUND_ALPHA, specificity))
            current.background_alpha = alpha;
    } else if (range_equal(property_begin, property_end, "--border-alpha")) {
        if (parse_alpha(value_begin, value_end, &alpha) &&
            specificity_wins(element, CSS_BORDER_ALPHA, specificity))
            current.border_alpha = alpha;
    } else if (range_equal(property_begin, property_end, "--sheen-alpha")) {
        if (parse_alpha(value_begin, value_end, &alpha) &&
            specificity_wins(element, CSS_SHEEN_ALPHA, specificity))
            current.sheen_alpha = alpha;
    } else if (range_equal(property_begin, property_end, "--sheen-color")) {
        if (parse_color(value_begin, value_end, theme, &color)) {
            if (specificity_wins(element, CSS_SHEEN_COLOR, specificity))
                current.sheen = color.rgb;
            if (specificity_wins(element, CSS_SHEEN_COLOR_ALPHA, specificity))
                current.sheen_color_alpha = color.alpha;
        }
    }
}

static void apply_selector_list_declaration(
    const char* selector_begin, const char* selector_end,
    const char* property_begin, const char* property_end,
    const char* value_begin, const char* value_end, const SystemTheme& theme) {
    const char* item = selector_begin;
    int parenthesis_depth = 0;
    for (const char* cursor = selector_begin; cursor <= selector_end; ++cursor) {
        if (cursor < selector_end && *cursor == '(') ++parenthesis_depth;
        else if (cursor < selector_end && *cursor == ')' && parenthesis_depth > 0)
            --parenthesis_depth;
        if (cursor == selector_end ||
            (*cursor == ',' && parenthesis_depth == 0)) {
            const uint32_t mask = selector_mask(item, cursor);
            const uint8_t specificity = selector_specificity(item, cursor);
            for (uint32_t i = 0; i < (uint32_t)ELEMENT_COUNT; ++i) {
                if (mask & (1U << i))
                    apply_declaration((Element)i, property_begin, property_end,
                                      value_begin, value_end, specificity, theme);
            }
            item = cursor + 1;
        }
    }
}

static void skip_space_and_comments(const char* css, size_t length,
                                    size_t* cursor) {
    for (;;) {
        while (*cursor < length && ascii_space(css[*cursor])) ++*cursor;
        if (*cursor + 1U >= length || css[*cursor] != '/' ||
            css[*cursor + 1U] != '*') return;
        *cursor += 2U;
        while (*cursor + 1U < length &&
               !(css[*cursor] == '*' && css[*cursor + 1U] == '/')) ++*cursor;
        if (*cursor + 1U < length) *cursor += 2U;
        else *cursor = length;
    }
}

static void parse_stylesheet(const char* css, size_t length,
                             const SystemTheme& theme) {
    if (!css || !length) return;
    size_t cursor = 0;
    while (cursor < length) {
        skip_space_and_comments(css, length, &cursor);
        if (cursor >= length) break;

        const size_t selector_begin = cursor;
        while (cursor < length && css[cursor] != '{' && css[cursor] != '}') ++cursor;
        if (cursor >= length) break;
        if (css[cursor] == '}') {
            ++cursor;
            continue;
        }
        const size_t selector_end = cursor;
        ++cursor;

        while (cursor < length) {
            skip_space_and_comments(css, length, &cursor);
            if (cursor >= length) break;
            if (css[cursor] == '}') {
                ++cursor;
                break;
            }

            const size_t property_begin = cursor;
            while (cursor < length && css[cursor] != ':' &&
                   css[cursor] != ';' && css[cursor] != '}') ++cursor;
            if (cursor >= length) break;
            if (css[cursor] != ':') {
                if (css[cursor] == '}') {
                    ++cursor;
                    break;
                }
                ++cursor;
                continue;
            }
            const size_t property_end = cursor;
            ++cursor;
            const size_t value_begin = cursor;
            int parenthesis_depth = 0;
            while (cursor < length) {
                char c = css[cursor];
                if (c == '(') ++parenthesis_depth;
                else if (c == ')' && parenthesis_depth > 0) --parenthesis_depth;
                else if ((c == ';' || c == '}') && parenthesis_depth == 0) break;
                ++cursor;
            }
            const size_t value_end = cursor;
            apply_selector_list_declaration(css + selector_begin,
                css + selector_end, css + property_begin, css + property_end,
                css + value_begin, css + value_end, theme);
            if (cursor < length && css[cursor] == ';') ++cursor;
            else if (cursor < length && css[cursor] == '}') {
                ++cursor;
                break;
            }
        }
    }
}

static Style base_style(const SystemTheme& theme) {
    Style style = {};
    style.background = theme.surface_raised() & 0x00FFFFFFU;
    style.foreground = theme.text_color() & 0x00FFFFFFU;
    style.border = theme.outline_soft() & 0x00FFFFFFU;
    style.shadow = theme.dark_mode ? 0x0E080BU : 0x4A2F3AU;
    style.sheen = 0xFFFFFFU;
    style.background_alpha = 255;
    style.foreground_alpha = 255;
    style.border_alpha = 255;
    style.sheen_color_alpha = 255;
    return style;
}

static void rebuild_styles(const SystemTheme& theme) {
    const Style initial = base_style(theme);
    memset(g_specificity, 0, sizeof(g_specificity));
    for (uint32_t i = 0; i < (uint32_t)ELEMENT_COUNT; ++i) g_styles[i] = initial;
    g_styles[DESKTOP].background = theme.surface_color() & 0x00FFFFFFU;

    const size_t builtin_length = strlen(COS_DESKTOP_STYLESHEET);
    parse_stylesheet(COS_DESKTOP_STYLESHEET, builtin_length, theme);
    if (g_override_length)
        parse_stylesheet(g_override_css, g_override_length, theme);
    g_initialized = true;
}

} // namespace

bool init(const SystemTheme& theme, const char* override_css,
          size_t override_length) {
    bool override_accepted = true;
    if (override_length > CSS_OVERRIDE_MAX ||
        (override_length && (!override_css ||
         memchr(override_css, '\0', override_length) != nullptr))) {
        override_accepted = false;
        override_length = 0;
    }
    if (override_length) memcpy(g_override_css, override_css, override_length);
    g_override_css[override_length] = '\0';
    g_override_length = override_length;
    rebuild_styles(theme);
    return override_accepted;
}

bool update_theme(const SystemTheme& theme) {
    if (!g_initialized) return false;
    rebuild_styles(theme);
    return true;
}

const Style& style(Element element) {
    if ((uint32_t)element >= (uint32_t)ELEMENT_COUNT) return g_styles[DESKTOP];
    return g_styles[(uint32_t)element];
}

bool initialized() {
    return g_initialized;
}

} // namespace cos_css
