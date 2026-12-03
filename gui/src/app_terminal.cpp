#include "apps.hpp"
#include "desktop.hpp"
#include "theme.hpp"
#include "wallpaper.hpp"
#include "font.hpp"
#include "vfs.h"
#include "cpu.h"
#include "pmm.h"
#include "pit.h"
#include "rtc.h"
#include "pci.h"
#include "idt.h"
#include "vbe.h"
#include "speaker.h"
#include "string.h"

TerminalWindow::TerminalWindow(int px, int py)
    : Window("Terminal — user@cos-quokka", ICON_TERMINAL, px, py, 640, 408, false),
      line_count(0), input_len(0) {
    memset(lines, 0, sizeof(lines));
    memset(input_buf, 0, sizeof(input_buf));
    cwd_idx = vfs_resolve("/home/user", 0);
    if (cwd_idx < 0) cwd_idx = 0;

    print_line("C_OS 25.10 (Questing Quokka) [Bare-Metal i686 Kernel - No Linux]");
    print_line("Type 'help' or 'neofetch' to inspect the bare-metal system.");
    print_line("");
}

void TerminalWindow::print_line(const char* s) {
    if (!s) s = "";
    if (line_count < MAX_LINES) {
        strncpy(lines[line_count++], s, LINE_LEN - 1);
    } else {
        for (int i = 1; i < MAX_LINES; i++) {
            memcpy(lines[i - 1], lines[i], LINE_LEN);
        }
        strncpy(lines[MAX_LINES - 1], s, LINE_LEN - 1);
    }
}

void TerminalWindow::execute_command(const char* raw_cmd) {
    char prompt_echo[LINE_LEN];
    char cwd_path[48];
    vfs_get_path(cwd_idx, cwd_path, sizeof(cwd_path));
    ksnprintf(prompt_echo, sizeof(prompt_echo), "user@cos:%s$ %s", cwd_path, raw_cmd);
    print_line(prompt_echo);

    while (*raw_cmd == ' ') raw_cmd++;
    if (*raw_cmd == '\0') return;

    char cmd[32];
    int ci = 0;
    while (*raw_cmd && *raw_cmd != ' ' && ci + 1 < (int)sizeof(cmd)) {
        cmd[ci++] = *raw_cmd++;
    }
    cmd[ci] = '\0';
    while (*raw_cmd == ' ') raw_cmd++;
    const char* arg = raw_cmd;

    if (strcmp(cmd, "help") == 0) {
        print_line("Built-in C_OS Shell Commands:");
        print_line("  neofetch  uname     cpuinfo   lspci     free      irq");
        print_line("  ls        cd <dir>  pwd       cat <f>   mkdir <d> touch <f>");
        print_line("  rm <f>    ps        date      uptime    calc      beep");
        print_line("  theme <light|dark>  wallpaper <0..10>   clear     reboot/poweroff");
    } else if (strcmp(cmd, "clear") == 0) {
        line_count = 0;
    } else if (strcmp(cmd, "uname") == 0) {
        print_line("C_OS cos-quokka 25.10-baremetal i686 Pure-ASM-C-CPP (Zero Linux)");
    } else if (strcmp(cmd, "neofetch") == 0 || strcmp(cmd, "fastfetch") == 0) {
        const cpu_info_t* cpu = cpu_get_info();
        const vbe_mode_t* vbe = vbe_get_mode();
        char b1[LINE_LEN], b2[LINE_LEN], b3[LINE_LEN], b4[LINE_LEN];
        ksnprintf(b1, sizeof(b1), "   .---.      user@cos-quokka");
        ksnprintf(b2, sizeof(b2), "  / o o \\     OS: C_OS 25.10 Questing Quokka (i686)");
        print_line(b1);
        print_line(b2);
        print_line(" |   >   |    Kernel: C_OS Bare-Metal (ASM + C + C++)");
        ksnprintf(b3, sizeof(b3), "  \\ --- /     Display: %ux%ux%u VBE  |  Uptime: %us",
                  vbe->width, vbe->height, vbe->bpp, pit_get_seconds());
        print_line(b3);
        ksnprintf(b4, sizeof(b4), "   '---'      CPU: %s", cpu->brand);
        print_line(b4);
        ksnprintf(b1, sizeof(b1), "              Memory: %u KB Heap / %u MB Total",
                  memory_get_used_bytes() / 1024U, memory_get_total_kb() / 1024U);
        print_line(b1);
    } else if (strcmp(cmd, "cpuinfo") == 0) {
        const cpu_info_t* cpu = cpu_get_info();
        char buf[LINE_LEN];
        ksnprintf(buf, sizeof(buf), "Vendor : %s", cpu->vendor);
        print_line(buf);
        ksnprintf(buf, sizeof(buf), "Brand  : %s", cpu->brand);
        print_line(buf);
        ksnprintf(buf, sizeof(buf), "Family : %u  Model: %u  Stepping: %u",
                  cpu->family, cpu->model, cpu->stepping);
        print_line(buf);
    } else if (strcmp(cmd, "lspci") == 0) {
        int n = pci_get_device_count();
        for (int i = 0; i < n; i++) {
            const pci_device_t* d = pci_get_device(i);
            char buf[LINE_LEN];
            ksnprintf(buf, sizeof(buf), "%02x:%02x.%u [%04x:%04x] %s",
                      d->bus, d->slot, d->func, d->vendor_id, d->device_id,
                      pci_class_name(d->class_code, d->subclass));
            print_line(buf);
        }
    } else if (strcmp(cmd, "free") == 0) {
        char buf[LINE_LEN];
        ksnprintf(buf, sizeof(buf), "Total Physical RAM : %u MB", memory_get_total_kb() / 1024U);
        print_line(buf);
        ksnprintf(buf, sizeof(buf), "Kernel Heap Used   : %u KB / %u KB",
                  memory_get_used_bytes() / 1024U, memory_get_heap_size_bytes() / 1024U);
        print_line(buf);
    } else if (strcmp(cmd, "irq") == 0) {
        char buf[LINE_LEN];
        ksnprintf(buf, sizeof(buf), "IRQ0 (PIT): %u   IRQ1 (KBD): %u   IRQ12 (MOUSE): %u",
                  irq_get_count(0), irq_get_count(1), irq_get_count(12));
        print_line(buf);
    } else if (strcmp(cmd, "pwd") == 0) {
        print_line(cwd_path);
    } else if (strcmp(cmd, "ls") == 0) {
        int target = (*arg) ? vfs_resolve(arg, cwd_idx) : cwd_idx;
        if (target < 0) {
            print_line("ls: path not found");
            return;
        }
        int kids[64];
        int cnt = vfs_list_children(target, kids, 64);
        char row[LINE_LEN];
        row[0] = '\0';
        for (int i = 0; i < cnt; i++) {
            const vfs_node_t* kn = vfs_get_node(kids[i]);
            if (!kn) continue;
            char entry[64];
            ksnprintf(entry, sizeof(entry), "%s%s  ", kn->name, kn->type == VFS_TYPE_DIR ? "/" : "");
            if (strlen(row) + strlen(entry) >= LINE_LEN - 2) {
                print_line(row);
                row[0] = '\0';
            }
            strcat(row, entry);
        }
        if (row[0]) print_line(row);
    } else if (strcmp(cmd, "cd") == 0) {
        const char* dest = (*arg) ? arg : "/home/user";
        int idx = vfs_resolve(dest, cwd_idx);
        const vfs_node_t* n = vfs_get_node(idx);
        if (n && n->type == VFS_TYPE_DIR) cwd_idx = idx;
        else print_line("cd: directory not found");
    } else if (strcmp(cmd, "cat") == 0) {
        int idx = vfs_resolve(arg, cwd_idx);
        const vfs_node_t* n = vfs_get_node(idx);
        if (!n || n->type != VFS_TYPE_FILE || !n->data) {
            print_line("cat: file not found");
            return;
        }
        const char* p = n->data;
        char lbuf[LINE_LEN];
        while (*p) {
            int k = 0;
            while (*p && *p != '\n' && k + 1 < LINE_LEN) lbuf[k++] = *p++;
            lbuf[k] = '\0';
            if (*p == '\n') p++;
            print_line(lbuf);
        }
    } else if (strcmp(cmd, "mkdir") == 0) {
        if (*arg) vfs_mkdir(cwd_idx, arg);
        else print_line("usage: mkdir <dirname>");
    } else if (strcmp(cmd, "touch") == 0) {
        if (*arg) vfs_create_file(cwd_idx, arg, "");
        else print_line("usage: touch <filename>");
    } else if (strcmp(cmd, "rm") == 0) {
        int idx = vfs_resolve(arg, cwd_idx);
        if (idx > 0 && vfs_delete(idx)) print_line("removed.");
        else print_line("rm: cannot remove");
    } else if (strcmp(cmd, "ps") == 0) {
        print_line("PID   STATE    NAME");
        print_line("  1   RUN      kernel_idle + irq_dispatch");
        print_line("  2   RUN      gnome_shell_compositor");
        int wc = cos_desktop::get_window_count();
        for (int i = 0; i < wc; i++) {
            const Window* win = cos_desktop::get_window(i);
            if (win && win->visible) {
                char buf[LINE_LEN];
                ksnprintf(buf, sizeof(buf), " %2d   GUI      %s", 10 + i, win->title);
                print_line(buf);
            }
        }
    } else if (strcmp(cmd, "date") == 0) {
        rtc_time_t rt;
        rtc_read(&rt);
        char buf[LINE_LEN];
        ksnprintf(buf, sizeof(buf), "%04u-%02u-%02u %02u:%02u:%02u UTC (CMOS RTC)",
                  rt.year, rt.month, rt.day, rt.hour, rt.minute, rt.second);
        print_line(buf);
    } else if (strcmp(cmd, "uptime") == 0) {
        char buf[LINE_LEN];
        ksnprintf(buf, sizeof(buf), "up %u seconds (%u PIT ticks @ 1000 Hz)",
                  pit_get_seconds(), pit_get_ticks());
        print_line(buf);
    } else if (strcmp(cmd, "echo") == 0) {
        print_line(arg);
    } else if (strcmp(cmd, "calc") == 0) {
        int a = atoi_k(arg);
        const char* p = arg;
        while (*p && *p != '+' && *p != '-' && *p != '*' && *p != '/') p++;
        if (*p) {
            char op = *p++;
            int b = atoi_k(p);
            int r = 0;
            if (op == '+') r = a + b;
            else if (op == '-') r = a - b;
            else if (op == '*') r = a * b;
            else if (op == '/' && b != 0) r = a / b;
            char buf[LINE_LEN];
            ksnprintf(buf, sizeof(buf), "= %d", r);
            print_line(buf);
        } else {
            print_line("usage: calc 42 + 58");
        }
    } else if (strcmp(cmd, "theme") == 0) {
        if (strcmp(arg, "dark") == 0) g_theme.dark_mode = true;
        else if (strcmp(arg, "light") == 0) g_theme.dark_mode = false;
        else g_theme.dark_mode = !g_theme.dark_mode;
        print_line(g_theme.dark_mode ? "Switched to Yaru Dark." : "Switched to Yaru Light.");
    } else if (strcmp(cmd, "wallpaper") == 0) {
        int idx = atoi_k(arg);
        cos_wallpaper::set_active(idx);
        g_theme.wallpaper_idx = cos_wallpaper::get_active();
        print_line(cos_wallpaper::get_name(g_theme.wallpaper_idx));
    } else if (strcmp(cmd, "beep") == 0) {
        speaker_beep_ms(784, 60);
        print_line("Beep! (PIT Channel 2 @ 784 Hz)");
    } else if (strcmp(cmd, "reboot") == 0) {
        system_reboot();
    } else if (strcmp(cmd, "poweroff") == 0 || strcmp(cmd, "shutdown") == 0) {
        system_poweroff();
    } else {
        char err[LINE_LEN];
        ksnprintf(err, sizeof(err), "%s: command not found (try 'help')", cmd);
        print_line(err);
    }
}

void TerminalWindow::draw_content(Canvas& cv, int cx, int cy, int cw, int ch, bool focused) {
    /* Authentic Ubuntu Yaru dark aubergine terminal background */
    cv.fill_rect(cx, cy, cw, ch, 0xFF24091EU);

    int ty = cy + 8;
    for (int i = 0; i < line_count; i++) {
        if (ty + 16 > cy + ch - 22) break;
        uint32_t col = 0xFFEEEEEC;
        if (strncmp(lines[i], "user@cos:", 9) == 0) col = 0xFF8AE234;
        cos_font::draw_text(cv, cx + 10, ty, lines[i], col, false, true);
        ty += 16;
    }

    /* Active prompt line */
    char cwd_path[40];
    vfs_get_path(cwd_idx, cwd_path, sizeof(cwd_path));
    char prompt[LINE_LEN + 48];
    ksnprintf(prompt, sizeof(prompt), "user@cos:%s$ %s", cwd_path, input_buf);
    cos_font::draw_text(cv, cx + 10, cy + ch - 24, prompt, 0xFFFCE94F, false, true);

    if (focused) {
        int cur_x = cx + 10 + (int)strlen(prompt) * 8;
        cv.fill_rect(cur_x, cy + ch - 23, 8, 15, 0xFFE95420U);
    }
}

void TerminalWindow::on_key(const key_event_t& ev) {
    if (!ev.pressed) return;
    if (ev.ctrl && (ev.ascii == 'l' || ev.ascii == 'L')) {
        line_count = 0;
        return;
    }
    if (ev.ascii == '\n') {
        input_buf[input_len] = '\0';
        execute_command(input_buf);
        input_len = 0;
        input_buf[0] = '\0';
    } else if (ev.ascii == '\b') {
        if (input_len > 0) {
            input_buf[--input_len] = '\0';
        }
    } else if (ev.ascii >= 32 && ev.ascii <= 126) {
        if (input_len + 1 < LINE_LEN - 16) {
            input_buf[input_len++] = ev.ascii;
            input_buf[input_len] = '\0';
        }
    }
}
