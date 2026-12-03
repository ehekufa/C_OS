#include "apps.hpp"
#include "theme.hpp"
#include "font.hpp"
#include "vector2d.hpp"
#include "math_util.hpp"
#include "rtc.h"
#include "pit.h"
#include "cpu.h"
#include "pmm.h"
#include "string.h"

static const char* k_chip_names[4] = { "Java", "Kotlin", "Compose", "Flutter" };

MaterialYouWindow::MaterialYouWindow(int px, int py, int pw, int ph)
    : Window("My App — Material You", ICON_MATERIAL_YOU, px, py, pw, ph, true),
      scroll_y(0),
      active_nav(0),
      selected_chip(0),
      prev_chip(0),
      banner_visible(true),
      notif_enabled(true),
      autosave_enabled(false),
      progress_pct(40),
      last_prog_tick(0),
      input_len(0),
      input_focused(false),
      contact_count(3),
      fab_seq(14),
      log_count(0),
      snack_visible(false),
      snack_undo_kind(0),
      snack_expire_tick(0),
      dialog_visible(false),
      dialog_kind(0) {
    input_text[0] = '\0';
    last_sent_text[0] = '\0';
    snack_msg[0] = '\0';
    snack_action[0] = '\0';

    strcpy(contacts[0].initial, "A");
    strcpy(contacts[0].name, "Анна Смирнова");
    strcpy(contacts[0].sub, "Привет! Как дела?");
    contacts[0].color_role = 0;

    strcpy(contacts[1].initial, "М");
    strcpy(contacts[1].name, "Максим Петров");
    strcpy(contacts[1].sub, "Созвон в 15:00");
    contacts[1].color_role = 1;

    strcpy(contacts[2].initial, "К");
    strcpy(contacts[2].name, "Команда разработки");
    strcpy(contacts[2].sub, "Новый релиз готов — C_OS Material 3");
    contacts[2].color_role = 2;

    append_log("Приложение запущено (Material You)");
    append_log("Android UI · Material Design 3");
}

void MaterialYouWindow::append_log(const char* msg) {
    rtc_time_t rt;
    rtc_read(&rt);
    char entry[72];
    ksnprintf(entry, sizeof(entry), "[%02u:%02u:%02u] %s", rt.hour, rt.minute, rt.second, msg);

    if (log_count < 10) {
        strncpy(logs[log_count++], entry, 71);
        logs[log_count - 1][71] = '\0';
    } else {
        for (int i = 0; i < 9; i++) {
            strcpy(logs[i], logs[i + 1]);
        }
        strncpy(logs[9], entry, 71);
        logs[9][71] = '\0';
    }
}

void MaterialYouWindow::show_snack(const char* msg, const char* action_lbl, int undo_kind) {
    strncpy(snack_msg, msg, sizeof(snack_msg) - 1);
    snack_msg[sizeof(snack_msg) - 1] = '\0';
    if (action_lbl && action_lbl[0]) {
        strncpy(snack_action, action_lbl, sizeof(snack_action) - 1);
        snack_action[sizeof(snack_action) - 1] = '\0';
    } else {
        snack_action[0] = '\0';
    }
    snack_undo_kind   = undo_kind;
    snack_visible     = true;
    snack_expire_tick = pit_get_ticks() + 4500U;
}

void MaterialYouWindow::trigger_snack_undo() {
    int kind = snack_undo_kind;
    snack_visible = false;
    snack_undo_kind = 0;

    if (kind == 1) {
        selected_chip = prev_chip;
        char buf[64];
        ksnprintf(buf, sizeof(buf), "Отменено, вернули: %s", k_chip_names[selected_chip]);
        append_log(buf);
        show_snack("Действие отменено", "", 0);
    } else if (kind == 2) {
        append_log("Filled button отменено");
        show_snack("Действие отменено", "", 0);
    } else if (kind == 3) {
        strcpy(input_text, last_sent_text);
        input_len = (int)strlen(input_text);
        append_log("Текст возвращён в поле");
        show_snack("Текст возвращён", "", 0);
    } else if (kind == 4) {
        if (contact_count > 3) {
            contact_count--;
            append_log("Отменено добавление контакта");
            show_snack("Добавление отменено", "", 0);
        }
    } else if (kind == 5) {
        banner_visible = true;
        append_log("Баннер возвращён");
    }
}

void MaterialYouWindow::send_input_message() {
    if (input_len <= 0) {
        show_snack("Сначала введите сообщение", "ОК", 0);
        return;
    }
    strcpy(last_sent_text, input_text);
    char lbuf[72];
    ksnprintf(lbuf, sizeof(lbuf), "Отправлено: %s", input_text);
    append_log(lbuf);
    show_snack(lbuf, "Вернуть", 3);
    input_text[0] = '\0';
    input_len = 0;
}

static void draw_info_circle_icon(Canvas& cv, int cx, int cy, uint32_t col) {
    cv.fill_circle(cx, cy, 10, col);
    uint32_t cut = g_theme.md_primary_container();
    cv.fill_circle(cx, cy - 4, 1, cut);
    cv.fill_round_rect(cx - 1, cy - 1, 2, 6, 1, cut);
}

static void draw_bottom_nav_icon(Canvas& cv, int cx, int cy, int idx, uint32_t col) {
    int x16 = cx * 16 + 8;
    int y16 = cy * 16 + 8;
    if (idx == 0) {
        /* Material Home house icon */
        VectorPath hp;
        hp.move_to_16(x16, y16 - 112);
        hp.line_to_16(x16 - 128, y16 + 4);
        hp.line_to_16(x16 - 84, y16 + 4);
        hp.line_to_16(x16 - 84, y16 + 104);
        hp.line_to_16(x16 - 24, y16 + 104);
        hp.line_to_16(x16 - 24, y16 + 24);
        hp.line_to_16(x16 + 24, y16 + 24);
        hp.line_to_16(x16 + 24, y16 + 104);
        hp.line_to_16(x16 + 84, y16 + 104);
        hp.line_to_16(x16 + 84, y16 + 4);
        hp.line_to_16(x16 + 128, y16 + 4);
        hp.close_contour();
        hp.fill_to_canvas(cv, col, 245);
    } else if (idx == 1) {
        /* Material Search magnifier */
        cv.stroke_circle(cx - 2, cy - 2, 5, 2, col, 245);
        cv.draw_capsule_16(x16 + 20, y16 + 20, x16 + 100, y16 + 100, 16, col, 245);
    } else {
        /* Material Profile person */
        cv.fill_circle(cx, cy - 4, 4, col, 245);
        VectorPath shoulders;
        shoulders.move_to_16(x16 - 112, y16 + 104);
        shoulders.quad_to_16(x16 - 112, y16 + 24, x16, y16 + 24);
        shoulders.quad_to_16(x16 + 112, y16 + 24, x16 + 112, y16 + 104);
        shoulders.close_contour();
        shoulders.fill_to_canvas(cv, col, 245);
    }
}

void MaterialYouWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    (void)focused;
    const int appbar_h = 54;
    const int botnav_h = 66;

    uint32_t surf      = g_theme.md_surface();
    uint32_t surf_cont = g_theme.md_surface_container();
    uint32_t surf_high = g_theme.md_surface_container_high();
    uint32_t surf_max  = g_theme.md_surface_container_highest();
    uint32_t on_surf   = g_theme.md_on_surface();
    uint32_t on_var    = g_theme.md_on_surface_variant();
    uint32_t primary   = g_theme.md_primary();
    uint32_t on_prim   = g_theme.md_on_primary();
    uint32_t prim_cont = g_theme.md_primary_container();
    uint32_t on_pcont  = g_theme.md_on_primary_container();
    uint32_t sec_cont  = g_theme.md_secondary_container();
    uint32_t on_scont  = g_theme.md_on_secondary_container();
    uint32_t outline   = g_theme.md_outline();
    uint32_t out_var   = g_theme.md_outline_variant();

    /* ===== 1. Rounded Window Surface Clips (Top App Bar / Body / Bottom Nav) ===== */
    uint32_t bar_bg = (scroll_y > 4) ? surf_high : surf_cont;

    cv.set_clip(cx, cy, cw, appbar_h);
    cv.fill_round_rect(cx, cy, cw, appbar_h + 24, 22, bar_bg);

    cv.set_clip(cx, cy + appbar_h, cw, ch - appbar_h - botnav_h);
    cv.fill_rect(cx, cy + appbar_h, cw, ch - appbar_h - botnav_h, surf);

    cv.set_clip(cx, cy + ch - botnav_h, cw, botnav_h);
    cv.fill_round_rect(cx, cy + ch - botnav_h - 24, cw, botnav_h + 24, 22, surf_cont);
    cv.reset_clip();

    cv.fill_rect(cx + 1, cy + appbar_h, cw - 2, 1, out_var);
    cv.fill_rect(cx + 1, cy + ch - botnav_h, cw - 2, 1, out_var);

    /* ===== 2. Material 3 Top App Bar ===== */
    /* Hamburger Menu button */
    int mbx = cx + 26, mby = cy + appbar_h / 2;
    cv.fill_circle(mbx, mby, 17, surf_high, 120);
    for (int r = -1; r <= 1; r++) {
        cv.draw_capsule_16((mbx - 8) * 16, (mby + r * 5) * 16, (mbx + 8) * 16, (mby + r * 5) * 16, 12, on_var);
    }

    cos_font::draw_text(cv, cx + 52, cy + 16, "My App", on_surf, false, false, 20);

    /* Theme Toggle button (Crisp Crescent Moon in Light mode, Sun in Dark mode) */
    int tbx = cx + cw - 134, tby = mby;
    cv.fill_circle(tbx, tby, 16, surf_high);
    if (g_theme.dark_mode) {
        cv.fill_circle(tbx, tby, 5, primary);
        for (int k = 0; k < 8; k++) {
            int ang = k * 128;
            int r0x = tbx * 16 + (cos_math::cos1024(ang) * 7 * 16) / 256;
            int r0y = tby * 16 + (cos_math::sin1024(ang) * 7 * 16) / 256;
            int r1x = tbx * 16 + (cos_math::cos1024(ang) * 10 * 16) / 256;
            int r1y = tby * 16 + (cos_math::sin1024(ang) * 10 * 16) / 256;
            cv.draw_capsule_16(r0x, r0y, r1x, r1y, 10, primary);
        }
    } else {
        cv.fill_circle(tbx - 1, tby, 7, on_var);
        cv.fill_circle(tbx + 4, tby - 3, 6, surf_high);
    }

    /* More 3-dots button */
    int obx = cx + cw - 98, oby = mby;
    cv.fill_circle(obx, oby, 16, surf_high, 120);
    cv.fill_circle(obx, oby - 5, 2, on_var);
    cv.fill_circle(obx, oby,     2, on_var);
    cv.fill_circle(obx, oby + 5, 2, on_var);

    /* Subtle Window Minimize & Close controls on far right */
    cos_icons::draw_window_button(cv, cx + cw - 54, mby, WINBTN_MINIMIZE, surf_max, on_var);
    cos_icons::draw_window_button(cv, cx + cw - 24, mby, WINBTN_CLOSE,    surf_max, on_var);

    /* ===== 3. Scrollable Material 3 Body (Adaptive right rail keeps FAB clear of switches!) ===== */
    int body_y = cy + appbar_h + 1;
    int body_h = ch - appbar_h - botnav_h - 2;
    cv.set_clip(cx + 2, body_y, cw - 4, body_h);

    int pad_x = cx + 20;
    int inner_w = cw - 98;
    int y = body_y + 12 - scroll_y;

    if (active_nav == 1) {
        /* ===== ПОИСК (Search Tab) ===== */
        cv.fill_round_gradient_diag(pad_x, y, inner_w, 72, 16, prim_cont, sec_cont);
        cos_font::draw_text(cv, pad_x + 18, y + 14, "Поиск Material You", on_pcont, true, false, 19);
        cos_font::draw_text(cv, pad_x + 18, y + 42, "Мгновенный фильтр контактов, чипов и логов C_OS", on_pcont, false, false, 13);
        y += 88;

        /* Search Pill Bar */
        cv.draw_vector_panel(pad_x, y, inner_w, 46, 23, surf_high, surf_high, primary, 24);
        const char* q = (input_len > 0) ? input_text : "Введите запрос на вкладке Главная или с клавиатуры...";
        cos_font::draw_text_clipped(cv, pad_x + 20, y + 15, inner_w - 40, q, (input_len > 0) ? on_surf : on_var, false, 14);
        y += 62;

        cos_font::draw_text(cv, pad_x, y, "Найденные контакты и модули", primary, true, false, 14);
        y += 24;

        cv.draw_vector_panel(pad_x, y, inner_w, contact_count * 56 + 8, 14, surf_high, surf_high, 0, 0);
        for (int i = 0; i < contact_count; i++) {
            int ry = y + 4 + i * 56;
            uint32_t av_c = (contacts[i].color_role == 0) ? g_theme.md_tertiary()
                          : (contacts[i].color_role == 1) ? primary : g_theme.md_secondary();
            cv.fill_circle(pad_x + 32, ry + 28, 18, av_c);
            cos_font::draw_text_centered(cv, pad_x + 32, ry + 19, contacts[i].initial, 0xFFFFFFFFU, true, 15);
            cos_font::draw_text(cv, pad_x + 62, ry + 10, contacts[i].name, on_surf, true, false, 15);
            cos_font::draw_text_clipped(cv, pad_x + 62, ry + 31, inner_w - 76, contacts[i].sub, on_var, false, 13);
            if (i + 1 < contact_count) {
                cv.fill_rect(pad_x + 16, ry + 55, inner_w - 32, 1, out_var);
            }
        }
    } else if (active_nav == 2) {
        /* ===== ПРОФИЛЬ (Android Device & User Profile Tab) ===== */
        cv.fill_round_gradient_diag(pad_x, y, inner_w, 92, 18, prim_cont, sec_cont);
        cv.fill_circle(pad_x + 44, y + 46, 26, primary);
        cos_font::draw_text_centered(cv, pad_x + 44, y + 34, "C", on_prim, true, 22);
        cos_font::draw_text(cv, pad_x + 84, y + 22, "Пользователь C_OS", on_pcont, true, false, 19);
        cos_font::draw_text(cv, pad_x + 84, y + 49, "Android 16 Desktop · Material Design 3", on_pcont, false, false, 13);
        y += 108;

        cv.draw_vector_panel(pad_x, y, inner_w, 174, 14, surf_high, surf_high, 0, 0);
        cos_font::draw_text(cv, pad_x + 16, y + 14, "Параметры системы Bare-Metal", primary, true, false, 14);
        cos_font::draw_text(cv, pad_x + 16, y + 42, "Ядро ОС:", on_var, false, false, 14);
        cos_font::draw_text(cv, pad_x + 150, y + 42, "Чистый Assembly + C + C++ (без Linux)", on_surf, true, false, 14);

        cos_font::draw_text(cv, pad_x + 16, y + 70, "Процессор:", on_var, false, false, 14);
        cos_font::draw_text_clipped(cv, pad_x + 150, y + 70, inner_w - 166, cpu_get_info()->brand, on_surf, false, 13);

        char mem_s[64];
        ksnprintf(mem_s, sizeof(mem_s), "%u КБ используется / %u МБ ОЗУ",
                  memory_get_used_bytes() / 1024U, memory_get_total_kb() / 1024U);
        cos_font::draw_text(cv, pad_x + 16, y + 98, "Память:", on_var, false, false, 14);
        cos_font::draw_text(cv, pad_x + 150, y + 98, mem_s, on_surf, false, false, 14);

        cos_font::draw_text(cv, pad_x + 16, y + 126, "Рендеринг:", on_var, false, false, 14);
        cos_font::draw_text(cv, pad_x + 150, y + 126, "TrueType (.ttf) + 16x SDF Vector UI", primary, true, false, 14);
    } else {
        /* ===== ГЛАВНАЯ (Exact Replica of deepseek_html_20261203_305fe9.html) ===== */

        /* [A] Hero Gradient Card */
        cv.fill_round_gradient_diag(pad_x, y, inner_w, 76, 16, prim_cont, sec_cont);
        cos_font::draw_text(cv, pad_x + 18, y + 15, "Материальный дизайн", on_pcont, false, false, 21);
        cos_font::draw_text(cv, pad_x + 18, y + 45, "Material You · Adaptive · Modern", on_pcont, false, false, 13);
        y += 90;

        /* [B] Material Info Banner */
        if (banner_visible) {
            cv.draw_vector_panel(pad_x, y, inner_w, 50, 12, prim_cont, prim_cont, 0, 0);
            draw_info_circle_icon(cv, pad_x + 24, y + 25, on_pcont);
            cos_font::draw_text_clipped(cv, pad_x + 44, y + 17, inner_w - 84,
                                        "Это демонстрация интерфейса в стиле Android Material Design 3.",
                                        on_pcont, false, 13);
            cos_font::draw_text_centered(cv, pad_x + inner_w - 28, y + 17, "OK", primary, true, 14);
            y += 62;
        }

        /* [C] Outlined Text Field ("Введите сообщение") */
        uint32_t tf_brd = input_focused ? primary : outline;
        int tf_bw16     = input_focused ? 32 : 16;
        cv.draw_vector_panel(pad_x, y, inner_w, 48, 6, surf, surf, tf_brd, tf_bw16);
        if (input_focused || input_len > 0) {
            int lbl_w = cos_font::text_width("Введите сообщение", false, 11) + 10;
            cv.fill_rect(pad_x + 10, y - 6, lbl_w, 12, surf);
            cos_font::draw_text(cv, pad_x + 15, y - 6, "Введите сообщение",
                                input_focused ? primary : on_var, true, false, 11);
            char disp[104];
            ksnprintf(disp, sizeof(disp), "%s%s", input_text, input_focused ? "|" : "");
            cos_font::draw_text_clipped(cv, pad_x + 15, y + 16, inner_w - 30, disp, on_surf, false, 14);
        } else {
            cos_font::draw_text(cv, pad_x + 15, y + 16, "Введите сообщение", on_var, false, false, 14);
        }
        y += 62;

        /* [D] Section: Категория + Filter Chips */
        cos_font::draw_text(cv, pad_x, y, "Категория", primary, true, false, 14);
        y += 22;
        int chip_x = pad_x;
        for (int c = 0; c < 4; c++) {
            bool sel = (selected_chip == c);
            int tw = cos_font::text_width(k_chip_names[c], false, 13);
            int chw = tw + (sel ? 42 : 28);
            if (sel) {
                cv.draw_vector_panel(chip_x, y, chw, 32, 8, sec_cont, sec_cont, 0, 0);
                /* Checkmark vector glyph */
                cv.draw_capsule_16((chip_x + 11) * 16, (y + 16) * 16, (chip_x + 15) * 16, (y + 20) * 16, 12, on_scont);
                cv.draw_capsule_16((chip_x + 15) * 16, (y + 20) * 16, (chip_x + 22) * 16, (y + 12) * 16, 12, on_scont);
                cos_font::draw_text(cv, chip_x + 28, y + 9, k_chip_names[c], on_scont, true, false, 13);
            } else {
                cv.draw_vector_panel(chip_x, y, chw, 32, 8, surf, surf, outline, 16);
                cos_font::draw_text(cv, chip_x + 14, y + 9, k_chip_names[c], on_var, false, false, 13);
            }
            chip_x += chw + 8;
        }
        y += 46;

        /* [E] Section: Кнопки (Filled / Tonal / Outlined) */
        cos_font::draw_text(cv, pad_x, y, "Кнопки", primary, true, false, 14);
        y += 22;
        /* Filled */
        cv.draw_vector_panel(pad_x, y, 96, 38, 19, primary, primary, 0, 0);
        cos_font::draw_text_centered(cv, pad_x + 48, y + 11, "Filled", on_prim, true, 14);
        /* Tonal */
        cv.draw_vector_panel(pad_x + 106, y, 96, 38, 19, sec_cont, sec_cont, 0, 0);
        cos_font::draw_text_centered(cv, pad_x + 154, y + 11, "Tonal", on_scont, true, 14);
        /* Outlined */
        cv.draw_vector_panel(pad_x + 212, y, 108, 38, 19, surf, surf, outline, 16);
        cos_font::draw_text_centered(cv, pad_x + 266, y + 11, "Outlined", primary, true, 14);
        y += 52;

        /* [F] Material 3 Switches Card (Тёмная тема / Уведомления / Автосохранение) */
        cv.draw_vector_panel(pad_x, y, inner_w, 156, 12, surf_high, surf_high, 0, 0);
        const char* sw_labels[3] = { "Тёмная тема", "Уведомления", "Автосохранение" };
        bool sw_vals[3] = { g_theme.dark_mode, notif_enabled, autosave_enabled };
        for (int s = 0; s < 3; s++) {
            int sy = y + s * 52;
            cos_font::draw_text(cv, pad_x + 16, sy + 17, sw_labels[s], on_surf, false, false, 15);
            cv.draw_md3_switch(pad_x + inner_w - 68, sy + 10, sw_vals[s],
                               primary, on_prim, surf_max, outline);
            if (s < 2) {
                cv.fill_rect(pad_x + 16, sy + 51, inner_w - 32, 1, out_var);
            }
        }
        y += 170;

        /* [G] Progress Bar Card ("Загрузка" + animated %) */
        cv.draw_vector_panel(pad_x, y, inner_w, 58, 12, surf_high, surf_high, 0, 0);
        cos_font::draw_text(cv, pad_x + 16, y + 12, "Загрузка", on_var, false, false, 14);
        char pstr[16];
        ksnprintf(pstr, sizeof(pstr), "%d%%", progress_pct);
        cos_font::draw_text(cv, pad_x + inner_w - 48, y + 12, pstr, on_surf, true, false, 14);
        int pbx = pad_x + 16, pbw = inner_w - 32, pby = y + 38;
        cv.fill_round_rect(pbx, pby, pbw, 5, 2, surf_max);
        int pfw = (pbw * progress_pct) / 100;
        if (pfw > 2) cv.fill_round_rect(pbx, pby, pfw, 5, 2, primary);
        y += 72;

        /* [H] Section: Недавние + Contacts List */
        cos_font::draw_text(cv, pad_x, y, "Недавние", primary, true, false, 14);
        y += 22;
        int list_h = contact_count * 54 + 6;
        cv.draw_vector_panel(pad_x, y, inner_w, list_h, 12, surf_high, surf_high, 0, 0);
        for (int i = 0; i < contact_count; i++) {
            int ry = y + 3 + i * 54;
            uint32_t av_c = (contacts[i].color_role == 0) ? g_theme.md_tertiary()
                          : (contacts[i].color_role == 1) ? primary : g_theme.md_secondary();
            cv.fill_circle(pad_x + 32, ry + 27, 17, av_c);
            cos_font::draw_text_centered(cv, pad_x + 32, ry + 18, contacts[i].initial, 0xFFFFFFFFU, true, 15);
            cos_font::draw_text(cv, pad_x + 60, ry + 9, contacts[i].name, on_surf, false, false, 15);
            cos_font::draw_text_clipped(cv, pad_x + 60, ry + 30, inner_w - 74, contacts[i].sub, on_var, false, 13);
            if (i + 1 < contact_count) {
                cv.fill_rect(pad_x + 16, ry + 53, inner_w - 32, 1, out_var);
            }
        }
        y += list_h + 16;

        /* [I] Section: Журнал (Event Log Box) */
        cos_font::draw_text(cv, pad_x, y, "Журнал", primary, true, false, 14);
        y += 22;
        int log_box_h = 112;
        cv.draw_vector_panel(pad_x, y, inner_w, log_box_h, 6, surf, surf, outline, 16);
        int lbl_w = cos_font::text_width("Лог событий", false, 11) + 10;
        cv.fill_rect(pad_x + 10, y - 6, lbl_w, 12, surf);
        cos_font::draw_text(cv, pad_x + 15, y - 6, "Лог событий", primary, true, false, 11);

        int start_idx = cos_math::max_i(0, log_count - 5);
        for (int li = start_idx; li < log_count; li++) {
            int ly_row = y + 12 + (li - start_idx) * 18;
            cos_font::draw_text_clipped(cv, pad_x + 12, ly_row, inner_w - 24, logs[li], on_var, false, 12);
        }
        y += log_box_h + 24;
    }

    /* Thin Material Scrollbar */
    if (active_nav == 0) {
        int sb_h = cos_math::max_i(36, (body_h * body_h) / 960);
        int sb_y = body_y + 4 + ((body_h - sb_h - 8) * cos_math::clamp_i(scroll_y, 0, 520)) / 520;
        cv.fill_round_rect(cx + cw - 8, sb_y, 4, sb_h, 2, out_var, 190);
    }

    cv.reset_clip();

    /* ===== 4. Floating Action Button (FAB 52x52, radius 16, --md-primary-container) ===== */
    int fab_x = cx + cw - 68;
    int fab_y = cy + ch - botnav_h - 66;
    cv.draw_shadow(fab_x, fab_y, 52, 52, 16, 8, 85);
    cv.draw_vector_panel(fab_x, fab_y, 52, 52, 16, prim_cont, prim_cont, 0, 0);
    /* Crisp '+' icon */
    cv.draw_capsule_16((fab_x + 18) * 16, (fab_y + 26) * 16, (fab_x + 34) * 16, (fab_y + 26) * 16, 16, on_pcont);
    cv.draw_capsule_16((fab_x + 26) * 16, (fab_y + 18) * 16, (fab_x + 26) * 16, (fab_y + 34) * 16, 16, on_pcont);

    /* ===== 5. Floating Material 3 Snackbar (above FAB) ===== */
    if (snack_visible) {
        int sn_x = cx + 16;
        int sn_w = cw - 96;
        int sn_y = cy + ch - botnav_h - 60;
        cv.draw_shadow(sn_x, sn_y, sn_w, 44, 8, 8, 95);
        cv.draw_vector_panel(sn_x, sn_y, sn_w, 44, 8, 0xFF313033U, 0xFF313033U, 0, 0);
        int max_msg_w = snack_action[0] ? (sn_w - 96) : (sn_w - 28);
        cos_font::draw_text_clipped(cv, sn_x + 14, sn_y + 14, max_msg_w, snack_msg, 0xFFF4EFF4U, false, 13);
        if (snack_action[0]) {
            cos_font::draw_text_centered(cv, sn_x + sn_w - 44, sn_y + 14, snack_action, 0xFFD0BCFFU, true, 13);
        }
    }

    /* ===== 6. Material 3 Bottom Navigation Bar (Главная / Поиск / Профиль) ===== */
    static const char* nav_labels[3] = { "Главная", "Поиск", "Профиль" };
    int nav_y = cy + ch - botnav_h;
    int col_w = cw / 3;
    for (int n = 0; n < 3; n++) {
        int ncx = cx + col_w * n + col_w / 2;
        bool act = (active_nav == n);
        if (act) {
            /* Exact 64x32 rounded-16 indicator pill */
            cv.draw_vector_panel(ncx - 32, nav_y + 8, 64, 30, 15, sec_cont, sec_cont, 0, 0);
        }
        draw_bottom_nav_icon(cv, ncx, nav_y + 23, n, act ? on_scont : on_var);
        cos_font::draw_text_centered(cv, ncx, nav_y + 43, nav_labels[n], act ? on_surf : on_var, act, 12);
    }

    /* ===== 7. Material 3 Modal Dialog Scrim (radius-xl: 28px) ===== */
    if (dialog_visible) {
        cv.set_clip(cx + 1, cy + 1, cw - 2, ch - 2);
        cv.fill_round_rect(cx, cy, cw, ch, 22, 0xFF000000U, 105);

        int dw = cos_math::min_i(380, cw - 48);
        int dh = 204;
        int dx = cx + (cw - dw) / 2;
        int dy = cy + (ch - dh) / 2;

        cv.draw_shadow(dx, dy, dw, dh, 28, 14, 110);
        cv.draw_vector_panel(dx, dy, dw, dh, 28, surf_high, surf_high, out_var, 16);

        draw_info_circle_icon(cv, dx + dw / 2, dy + 30, primary);
        cos_font::draw_text_centered(cv, dx + dw / 2, dy + 52, dialog_title, on_surf, false, 20);
        cos_font::draw_text_centered(cv, dx + dw / 2, dy + 92, dialog_body, on_var, false, 13);

        /* Actions: [Отмена] (Text btn) + [Primary] (Filled pill btn) */
        cos_font::draw_text_centered(cv, dx + dw - 168, dy + dh - 42, "Отмена", primary, true, 14);
        cv.draw_vector_panel(dx + dw - 122, dy + dh - 52, 102, 36, 18, primary, primary, 0, 0);
        cos_font::draw_text_centered(cv, dx + dw - 71, dy + dh - 42, dialog_ok_lbl, on_prim, true, 14);
        cv.reset_clip();
    }
}

void MaterialYouWindow::on_mouse_down(int lx, int ly, uint8_t button) {
    if (button != 1) return;
    const int appbar_h = 54;
    const int botnav_h = 66;

    /* [1] Modal Dialog active -> intercept clicks */
    if (dialog_visible) {
        int dw = cos_math::min_i(380, w - 48);
        int dh = 204;
        int dx = (w - dw) / 2;
        int dy = (h - dh) / 2;

        if (lx >= dx + dw - 122 && lx <= dx + dw - 20 && ly >= dy + dh - 52 && ly <= dy + dh - 16) {
            int k = dialog_kind;
            dialog_visible = false;
            if (k == 1) {
                append_log("Диалог: подтверждено");
                show_snack("Действие выполнено", "ОК", 0);
            } else {
                append_log("Меню закрыто");
            }
            return;
        }
        /* Cancel or click outside dialog */
        dialog_visible = false;
        append_log("Диалог: отменено");
        show_snack("Отменено пользователем", "", 0);
        return;
    }

    /* [2] Top App Bar buttons */
    if (ly < appbar_h) {
        int mby = appbar_h / 2;
        /* Hamburger Menu */
        if ((lx - 26) * (lx - 26) + (ly - mby) * (ly - mby) <= 324) {
            dialog_kind = 2;
            strcpy(dialog_title, "Меню");
            strcpy(dialog_body, "Боковое меню (Navigation Drawer) Material 3.");
            strcpy(dialog_ok_lbl, "Закрыть");
            dialog_visible = true;
            return;
        }
        /* Theme toggle button */
        int tbx = w - 134;
        if ((lx - tbx) * (lx - tbx) + (ly - mby) * (ly - mby) <= 324) {
            g_theme.dark_mode = !g_theme.dark_mode;
            append_log(g_theme.dark_mode ? "Тема: тёмная" : "Тема: светлая");
            return;
        }
        /* More 3-dots button */
        int obx = w - 98;
        if ((lx - obx) * (lx - obx) + (ly - mby) * (ly - mby) <= 324) {
            show_snack("Дополнительные опции Material You", "ОК", 0);
            return;
        }
        return;
    }

    /* [3] Bottom Navigation Bar */
    if (ly >= h - botnav_h) {
        int n = cos_math::clamp_i(lx / (w / 3), 0, 2);
        if (active_nav != n) {
            active_nav = n;
            static const char* nav_names[3] = { "Навигация -> Главная", "Навигация -> Поиск", "Навигация -> Профиль" };
            append_log(nav_names[n]);
        }
        return;
    }

    /* [4] FAB (+ Add Contact) */
    int fab_x = w - 68;
    int fab_y = h - botnav_h - 66;
    if (lx >= fab_x && lx <= fab_x + 52 && ly >= fab_y && ly <= fab_y + 52) {
        static const char* first_names[5] = { "Ольга", "Иван", "Сергей", "Мария", "Дмитрий" };
        static const char* initials[5]    = { "О", "И", "С", "М", "Д" };
        if (contact_count < 12) {
            int pick = fab_seq % 5;
            ContactItem& ci = contacts[contact_count++];
            strcpy(ci.initial, initials[pick]);
            ksnprintf(ci.name, sizeof(ci.name), "%s %d", first_names[pick], fab_seq);
            strcpy(ci.sub, "Добавлено только что");
            ci.color_role = 1;
            fab_seq += 7;

            char lbuf[72];
            ksnprintf(lbuf, sizeof(lbuf), "Добавлен контакт: %s", ci.name);
            append_log(lbuf);
            char sbuf[72];
            ksnprintf(sbuf, sizeof(sbuf), "Добавлено: %s", ci.name);
            show_snack(sbuf, "Отменить", 4);
        }
        return;
    }

    /* [5] Snackbar Action button */
    if (snack_visible && snack_action[0]) {
        int sn_x = 16;
        int sn_w = w - 96;
        int sn_y = h - botnav_h - 60;
        if (lx >= sn_x + sn_w - 88 && lx <= sn_x + sn_w && ly >= sn_y && ly <= sn_y + 44) {
            if (snack_undo_kind != 0) trigger_snack_undo();
            else snack_visible = false;
            return;
        }
    }

    if (active_nav != 0) return;

    /* [6] Main Scrollable Content Hit-Testing */
    int pad_x = 20;
    int inner_w = w - 98;
    int y = appbar_h + 1 + 12 - scroll_y;

    y += 90; /* Hero */

    if (banner_visible) {
        if (ly >= y && ly <= y + 50 && lx >= pad_x + inner_w - 64 && lx <= pad_x + inner_w) {
            banner_visible = false;
            append_log("Баннер закрыт");
            show_snack("Баннер скрыт", "Показать", 5);
            return;
        }
        y += 62;
    }

    /* TextField focus */
    if (ly >= y && ly <= y + 48 && lx >= pad_x && lx <= pad_x + inner_w) {
        input_focused = true;
        return;
    } else {
        input_focused = false;
    }
    y += 62;

    /* Filter Chips */
    y += 22;
    if (ly >= y && ly <= y + 32) {
        int chip_x = pad_x;
        for (int c = 0; c < 4; c++) {
            bool sel = (selected_chip == c);
            int chw = cos_font::text_width(k_chip_names[c], false, 13) + (sel ? 42 : 28);
            if (lx >= chip_x && lx <= chip_x + chw) {
                if (selected_chip != c) {
                    prev_chip = selected_chip;
                    selected_chip = c;
                    char lbuf[64];
                    ksnprintf(lbuf, sizeof(lbuf), "Категория: %s", k_chip_names[c]);
                    append_log(lbuf);
                    char sbuf[64];
                    ksnprintf(sbuf, sizeof(sbuf), "Выбрано: %s", k_chip_names[c]);
                    show_snack(sbuf, "Отмена", 1);
                }
                return;
            }
            chip_x += chw + 8;
        }
    }
    y += 46;

    /* Buttons (Filled / Tonal / Outlined) */
    y += 22;
    if (ly >= y && ly <= y + 38) {
        if (lx >= pad_x && lx <= pad_x + 96) {
            append_log("Filled button нажата");
            show_snack("Filled button нажата", "Отмена", 2);
            return;
        }
        if (lx >= pad_x + 106 && lx <= pad_x + 202) {
            send_input_message();
            return;
        }
        if (lx >= pad_x + 212 && lx <= pad_x + 320) {
            dialog_kind = 1;
            strcpy(dialog_title, "Подтверждение");
            strcpy(dialog_body, "Вы уверены, что хотите выполнить действие?");
            strcpy(dialog_ok_lbl, "Продолжить");
            dialog_visible = true;
            return;
        }
    }
    y += 52;

    /* Material 3 Switches Card */
    if (ly >= y && ly <= y + 156 && lx >= pad_x && lx <= pad_x + inner_w) {
        int row = (ly - y) / 52;
        if (row == 0) {
            g_theme.dark_mode = !g_theme.dark_mode;
            append_log(g_theme.dark_mode ? "Тема: тёмная" : "Тема: светлая");
        } else if (row == 1) {
            notif_enabled = !notif_enabled;
            append_log(notif_enabled ? "Уведомления: вкл" : "Уведомления: выкл");
            show_snack(notif_enabled ? "Уведомления включены" : "Уведомления выключены", "", 0);
        } else if (row == 2) {
            autosave_enabled = !autosave_enabled;
            append_log(autosave_enabled ? "Автосохранение: вкл" : "Автосохранение: выкл");
            show_snack(autosave_enabled ? "Автосохранение включено" : "Автосохранение выключено", "", 0);
        }
        return;
    }
}

void MaterialYouWindow::on_scroll(int delta) {
    if (active_nav != 0) return;
    scroll_y = cos_math::clamp_i(scroll_y - delta * 28, 0, 520);
}

void MaterialYouWindow::on_key(const key_event_t& ev) {
    if (!ev.pressed) return;
    if (dialog_visible && ev.ascii == 27) {
        dialog_visible = false;
        show_snack("Отменено пользователем", "", 0);
        return;
    }
    if (!input_focused) return;

    if (ev.ascii == '\b') {
        if (input_len > 0) input_text[--input_len] = '\0';
    } else if (ev.ascii == '\n') {
        send_input_message();
    } else if (ev.ascii >= 32 && ev.ascii < 127 && input_len < 88) {
        input_text[input_len++] = ev.ascii;
        input_text[input_len] = '\0';
    }
}

bool MaterialYouWindow::on_tick(uint32_t ticks) {
    bool changed = false;
    if (snack_visible && ticks >= snack_expire_tick) {
        snack_visible = false;
        changed = true;
    }
    if (ticks - last_prog_tick >= 1400U) {
        last_prog_tick = ticks;
        progress_pct = (progress_pct >= 100) ? 0 : (progress_pct + 2);
        changed = true;
    }
    return changed;
}
