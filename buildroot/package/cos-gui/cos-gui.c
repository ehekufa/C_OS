#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#define OUTPUT_CAP 4096
#define MENU_COUNT 5

typedef struct {
    int fd;
    uint8_t *pixels;
    size_t map_size;
    struct fb_fix_screeninfo fixed;
    struct fb_var_screeninfo variable;
    unsigned bytes_per_pixel;
} framebuffer_t;

static framebuffer_t fb = { .fd = -1 };
static struct termios saved_termios;
static int have_saved_termios;
static volatile sig_atomic_t stop_requested;

static const char *const menu_items[MENU_COUNT] = {
    "HOME", "RAN", "WI-FI", "SYSTEM", "CONSOLE"
};

static const uint8_t font_alnum[36][7] = {
    /* A-Z */
    {0x0e,0x11,0x11,0x1f,0x11,0x11,0x11}, {0x1e,0x11,0x11,0x1e,0x11,0x11,0x1e},
    {0x0e,0x11,0x10,0x10,0x10,0x11,0x0e}, {0x1e,0x11,0x11,0x11,0x11,0x11,0x1e},
    {0x1f,0x10,0x10,0x1e,0x10,0x10,0x1f}, {0x1f,0x10,0x10,0x1e,0x10,0x10,0x10},
    {0x0e,0x11,0x10,0x17,0x11,0x11,0x0f}, {0x11,0x11,0x11,0x1f,0x11,0x11,0x11},
    {0x0e,0x04,0x04,0x04,0x04,0x04,0x0e}, {0x07,0x02,0x02,0x02,0x12,0x12,0x0c},
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1f},
    {0x11,0x1b,0x15,0x15,0x11,0x11,0x11}, {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
    {0x0e,0x11,0x11,0x11,0x11,0x11,0x0e}, {0x1e,0x11,0x11,0x1e,0x10,0x10,0x10},
    {0x0e,0x11,0x11,0x11,0x15,0x12,0x0d}, {0x1e,0x11,0x11,0x1e,0x14,0x12,0x11},
    {0x0f,0x10,0x10,0x0e,0x01,0x01,0x1e}, {0x1f,0x04,0x04,0x04,0x04,0x04,0x04},
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0e}, {0x11,0x11,0x11,0x11,0x11,0x0a,0x04},
    {0x11,0x11,0x11,0x15,0x15,0x15,0x0a}, {0x11,0x11,0x0a,0x04,0x0a,0x11,0x11},
    {0x11,0x11,0x0a,0x04,0x04,0x04,0x04}, {0x1f,0x01,0x02,0x04,0x08,0x10,0x1f},
    /* 0-9 */
    {0x0e,0x11,0x13,0x15,0x19,0x11,0x0e}, {0x04,0x0c,0x04,0x04,0x04,0x04,0x0e},
    {0x0e,0x11,0x01,0x02,0x04,0x08,0x1f}, {0x1e,0x01,0x01,0x0e,0x01,0x01,0x1e},
    {0x02,0x06,0x0a,0x12,0x1f,0x02,0x02}, {0x1f,0x10,0x10,0x1e,0x01,0x01,0x1e},
    {0x0e,0x10,0x10,0x1e,0x11,0x11,0x0e}, {0x1f,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0e,0x11,0x11,0x0e,0x11,0x11,0x0e}, {0x0e,0x11,0x11,0x0f,0x01,0x01,0x0e}
};

static const uint8_t *glyph_rows(char ch)
{
    static const uint8_t blank[7] = {0,0,0,0,0,0,0};
    static const uint8_t question[7] = {0x0e,0x11,0x01,0x02,0x04,0x00,0x04};
    static const uint8_t dash[7] = {0,0,0,0x1f,0,0,0};
    static const uint8_t underscore[7] = {0,0,0,0,0,0,0x1f};
    static const uint8_t period[7] = {0,0,0,0,0,0x0c,0x0c};
    static const uint8_t comma[7] = {0,0,0,0,0x0c,0x0c,0x08};
    static const uint8_t colon[7] = {0,0x0c,0x0c,0,0x0c,0x0c,0};
    static const uint8_t slash[7] = {0x01,0x02,0x02,0x04,0x08,0x08,0x10};
    static const uint8_t backslash[7] = {0x10,0x08,0x08,0x04,0x02,0x02,0x01};
    static const uint8_t plus[7] = {0,0x04,0x04,0x1f,0x04,0x04,0};
    static const uint8_t equals[7] = {0,0,0x1f,0,0x1f,0,0};
    static const uint8_t exclaim[7] = {0x04,0x04,0x04,0x04,0x04,0,0x04};
    static const uint8_t question_mark[7] = {0x0e,0x11,0x01,0x02,0x04,0,0x04};
    static const uint8_t left_paren[7] = {0x02,0x04,0x08,0x08,0x08,0x04,0x02};
    static const uint8_t right_paren[7] = {0x08,0x04,0x02,0x02,0x02,0x04,0x08};
    static const uint8_t left_bracket[7] = {0x0e,0x08,0x08,0x08,0x08,0x08,0x0e};
    static const uint8_t right_bracket[7] = {0x0e,0x02,0x02,0x02,0x02,0x02,0x0e};
    static const uint8_t quote[7] = {0x0a,0x0a,0x04,0,0,0,0};
    static const uint8_t apostrophe[7] = {0x04,0x04,0x02,0,0,0,0};
    static const uint8_t star[7] = {0,0x15,0x0e,0x1f,0x0e,0x15,0};
    static const uint8_t less[7] = {0x02,0x04,0x08,0x10,0x08,0x04,0x02};
    static const uint8_t greater[7] = {0x08,0x04,0x02,0x01,0x02,0x04,0x08};
    static const uint8_t hash[7] = {0x0a,0x0a,0x1f,0x0a,0x1f,0x0a,0x0a};
    static const uint8_t percent[7] = {0x19,0x19,0x02,0x04,0x08,0x13,0x13};

    ch = (char)toupper((unsigned char)ch);
    if (ch >= 'A' && ch <= 'Z')
        return font_alnum[(unsigned)(ch - 'A')];
    if (ch >= '0' && ch <= '9')
        return font_alnum[26u + (unsigned)(ch - '0')];
    switch (ch) {
    case ' ': return blank;
    case '-': return dash;
    case '_': return underscore;
    case '.': return period;
    case ',': return comma;
    case ':': return colon;
    case '/': return slash;
    case '\\': return backslash;
    case '+': return plus;
    case '=': return equals;
    case '!': return exclaim;
    case '?': return question_mark;
    case '(': return left_paren;
    case ')': return right_paren;
    case '[': return left_bracket;
    case ']': return right_bracket;
    case '\"': return quote;
    case '\'': return apostrophe;
    case '*': return star;
    case '<': return less;
    case '>': return greater;
    case '#': return hash;
    case '%': return percent;
    default: return question;
    }
}

static void restore_terminal(void)
{
    if (have_saved_termios) {
        (void)tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_termios);
        have_saved_termios = 0;
    }
}

static void handle_signal(int sig)
{
    (void)sig;
    stop_requested = 1;
}

static uint32_t channel_value(uint8_t value, struct fb_bitfield field)
{
    uint64_t max_value;
    uint64_t scaled;
    if (field.length == 0)
        return 0;
    max_value = field.length >= 32 ? UINT32_MAX : ((1ULL << field.length) - 1ULL);
    scaled = ((uint64_t)value * max_value + 127ULL) / 255ULL;
    return (uint32_t)(scaled << field.offset);
}

static int framebuffer_open(framebuffer_t *screen)
{
    size_t minimum_size;
    screen->fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (screen->fd < 0)
        return -1;
    if (ioctl(screen->fd, FBIOGET_FSCREENINFO, &screen->fixed) < 0 ||
        ioctl(screen->fd, FBIOGET_VSCREENINFO, &screen->variable) < 0)
        return -1;
    if (screen->fixed.type != FB_TYPE_PACKED_PIXELS ||
        (screen->fixed.visual != FB_VISUAL_TRUECOLOR && screen->fixed.visual != FB_VISUAL_DIRECTCOLOR)) {
        errno = ENODEV;
        return -1;
    }
    if (screen->variable.bits_per_pixel != 16 && screen->variable.bits_per_pixel != 24 &&
        screen->variable.bits_per_pixel != 32) {
        errno = ENODEV;
        return -1;
    }
    screen->bytes_per_pixel = screen->variable.bits_per_pixel / 8U;
    minimum_size = (size_t)screen->fixed.line_length * (size_t)screen->variable.yres_virtual;
    screen->map_size = screen->fixed.smem_len > minimum_size ? screen->fixed.smem_len : minimum_size;
    if (screen->map_size == 0) {
        errno = EINVAL;
        return -1;
    }
    screen->pixels = mmap(NULL, screen->map_size, PROT_READ | PROT_WRITE, MAP_SHARED, screen->fd, 0);
    if (screen->pixels == MAP_FAILED) {
        screen->pixels = NULL;
        return -1;
    }
    (void)ioctl(screen->fd, FBIOBLANK, FB_BLANK_UNBLANK);
    return 0;
}

static void framebuffer_close(framebuffer_t *screen)
{
    if (screen->pixels != NULL)
        (void)munmap(screen->pixels, screen->map_size);
    if (screen->fd >= 0)
        (void)close(screen->fd);
    screen->pixels = NULL;
    screen->fd = -1;
}

static uint32_t map_color(const framebuffer_t *screen, uint32_t rgb)
{
    uint8_t red = (uint8_t)((rgb >> 16) & 0xffU);
    uint8_t green = (uint8_t)((rgb >> 8) & 0xffU);
    uint8_t blue = (uint8_t)(rgb & 0xffU);
    return channel_value(red, screen->variable.red) |
           channel_value(green, screen->variable.green) |
           channel_value(blue, screen->variable.blue) |
           channel_value(0xffU, screen->variable.transp);
}

static void draw_pixel(framebuffer_t *screen, int x, int y, uint32_t rgb)
{
    uint32_t pixel;
    size_t offset;
    uint8_t *destination;
    int bytes;
    if (x < 0 || y < 0 || x >= (int)screen->variable.xres || y >= (int)screen->variable.yres)
        return;
    x += (int)screen->variable.xoffset;
    y += (int)screen->variable.yoffset;
    offset = (size_t)y * screen->fixed.line_length + (size_t)x * screen->bytes_per_pixel;
    if (offset + screen->bytes_per_pixel > screen->map_size)
        return;
    pixel = map_color(screen, rgb);
    destination = screen->pixels + offset;
    bytes = (int)screen->bytes_per_pixel;
    for (int i = 0; i < bytes; ++i)
        destination[i] = (uint8_t)(pixel >> (8 * i));
}

static void fill_rect(framebuffer_t *screen, int x, int y, int width, int height, uint32_t color)
{
    int right = x + width;
    int bottom = y + height;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (right > (int)screen->variable.xres) right = (int)screen->variable.xres;
    if (bottom > (int)screen->variable.yres) bottom = (int)screen->variable.yres;
    for (int py = y; py < bottom; ++py)
        for (int px = x; px < right; ++px)
            draw_pixel(screen, px, py, color);
}

static void draw_rect(framebuffer_t *screen, int x, int y, int width, int height, uint32_t color)
{
    fill_rect(screen, x, y, width, 1, color);
    fill_rect(screen, x, y + height - 1, width, 1, color);
    fill_rect(screen, x, y, 1, height, color);
    fill_rect(screen, x + width - 1, y, 1, height, color);
}

static int draw_text(framebuffer_t *screen, int x, int y, const char *text, uint32_t color, int scale, int max_width)
{
    const int glyph_w = 5 * scale;
    const int glyph_h = 7 * scale;
    const int advance = 6 * scale;
    int origin_x = x;
    for (const unsigned char *p = (const unsigned char *)text; *p != '\0'; ++p) {
        const uint8_t *rows;
        char ch = (*p < 0x80U) ? (char)*p : '?';
        if (ch == '\n') {
            x = origin_x;
            y += glyph_h + scale;
            continue;
        }
        if (x + glyph_w > origin_x + max_width)
            break;
        rows = glyph_rows(ch);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((rows[row] & (1U << (4 - col))) != 0)
                    fill_rect(screen, x + col * scale, y + row * scale, scale, scale, color);
            }
        }
        x += advance;
    }
    return x;
}

static void read_text_file(const char *path, char *out, size_t size, const char *fallback)
{
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        (void)snprintf(out, size, "%s", fallback);
        return;
    }
    if (fgets(out, (int)size, file) == NULL)
        (void)snprintf(out, size, "%s", fallback);
    if (out[0] != '\0') {
        size_t len = strlen(out);
        while (len > 0 && (out[len - 1] == '\n' || out[len - 1] == '\r'))
            out[--len] = '\0';
    }
    (void)fclose(file);
}

static void capture_command(const char *command, char *output, size_t output_size)
{
    int descriptors[2];
    pid_t pid;
    size_t used = 0;
    int status = 0;
    output[0] = '\0';
    if (pipe(descriptors) < 0) {
        (void)snprintf(output, output_size, "Could not create command pipe: %s", strerror(errno));
        return;
    }
    pid = fork();
    if (pid < 0) {
        (void)close(descriptors[0]);
        (void)close(descriptors[1]);
        (void)snprintf(output, output_size, "Could not start command: %s", strerror(errno));
        return;
    }
    if (pid == 0) {
        int nullfd;
        (void)close(descriptors[0]);
        (void)dup2(descriptors[1], STDOUT_FILENO);
        (void)dup2(descriptors[1], STDERR_FILENO);
        (void)close(descriptors[1]);
        nullfd = open("/dev/null", O_RDONLY);
        if (nullfd >= 0) {
            (void)dup2(nullfd, STDIN_FILENO);
            (void)close(nullfd);
        }
        execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        _exit(127);
    }
    (void)close(descriptors[1]);
    for (;;) {
        char buffer[256];
        ssize_t count = read(descriptors[0], buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            break;
        if (used + (size_t)count >= output_size)
            count = (ssize_t)(output_size - used - 1);
        if (count > 0) {
            memcpy(output + used, buffer, (size_t)count);
            used += (size_t)count;
            output[used] = '\0';
        }
    }
    (void)close(descriptors[0]);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) { }
    if (used == 0)
        (void)snprintf(output, output_size, "Command finished (status %d).", WIFEXITED(status) ? WEXITSTATUS(status) : 1);
}

static int select_key(void)
{
    fd_set input;
    struct timeval timeout;
    unsigned char ch;
    FD_ZERO(&input);
    FD_SET(STDIN_FILENO, &input);
    timeout.tv_sec = 0;
    timeout.tv_usec = 100000;
    int ready = select(STDIN_FILENO + 1, &input, NULL, NULL, &timeout);
    if (ready <= 0)
        return -1;
    if (read(STDIN_FILENO, &ch, 1) != 1)
        return -1;
    if (ch == 27) {
        struct timeval short_timeout = { .tv_sec = 0, .tv_usec = 30000 };
        unsigned char second, third;
        FD_ZERO(&input);
        FD_SET(STDIN_FILENO, &input);
        if (select(STDIN_FILENO + 1, &input, NULL, NULL, &short_timeout) <= 0)
            return 27;
        if (read(STDIN_FILENO, &second, 1) != 1 || second != '[')
            return 27;
        FD_ZERO(&input);
        FD_SET(STDIN_FILENO, &input);
        if (select(STDIN_FILENO + 1, &input, NULL, NULL, &short_timeout) <= 0)
            return 27;
        if (read(STDIN_FILENO, &third, 1) != 1)
            return 27;
        if (third == 'A') return 1001;
        if (third == 'B') return 1002;
        if (third == 'C') return 1003;
        if (third == 'D') return 1004;
        return 27;
    }
    if (ch == '\r' || ch == '\n') return 13;
    if (ch == 127 || ch == 8) return 8;
    return (int)ch;
}

static void draw_output(framebuffer_t *screen, int x, int y, int width, int height,
                       const char *output, int scale, uint32_t color)
{
    char copy[OUTPUT_CAP];
    char *line;
    char *save = NULL;
    int line_height = 9 * scale;
    int available_lines = height / line_height;
    if (available_lines < 1) return;
    (void)snprintf(copy, sizeof(copy), "%s", output);
    line = strtok_r(copy, "\n", &save);
    for (int i = 0; line != NULL && i < available_lines; ++i) {
        size_t len = strlen(line);
        while (len > 0 && line[len - 1] == '\r') line[--len] = '\0';
        (void)draw_text(screen, x, y + i * line_height, line, color, scale, width);
        line = strtok_r(NULL, "\n", &save);
    }
}

static void draw_workspace(framebuffer_t *screen, int page, int selected, const char *output)
{
    const uint32_t background = 0x0b1220;
    const uint32_t panel = 0x121e30;
    const uint32_t panel_alt = 0x18283d;
    const uint32_t accent = 0x39c5bb;
    const uint32_t white = 0xeaf2ff;
    const uint32_t muted = 0x9eb0c8;
    int width = (int)screen->variable.xres;
    int height = (int)screen->variable.yres;
    int scale = (width >= 640 && height >= 480) ? 2 : 1;
    int header_h = 48;
    int footer_h = 25;
    int side_w = width >= 800 ? 210 : (width >= 600 ? 178 : 132);
    int margin = 16;
    int content_x = side_w + margin * 2;
    int content_w = width - content_x - margin;
    int content_y = header_h + margin;
    int content_h = height - header_h - footer_h - margin * 2;

    fill_rect(screen, 0, 0, width, height, background);
    fill_rect(screen, 0, 0, width, header_h, panel);
    fill_rect(screen, 0, 0, 5, height, accent);
    (void)draw_text(screen, 18, 16, "C_OS WORKSPACE", white, scale, width - 210);
    (void)draw_text(screen, width - 170, 18, "LIVE RAM", accent, 1, 160);
    fill_rect(screen, 0, height - footer_h, width, footer_h, panel);
    (void)draw_text(screen, 16, height - 18, "ARROWS MOVE  ENTER SELECT  ESC BACK  Q SHELL", muted, 1, width - 25);

    for (int i = 0; i < MENU_COUNT; ++i) {
        int y = content_y + i * 43;
        uint32_t button = (i == selected) ? accent : panel;
        uint32_t text_color = (i == selected) ? background : white;
        fill_rect(screen, margin, y, side_w - margin, 35, button);
        draw_rect(screen, margin, y, side_w - margin, 35, (i == selected) ? accent : panel_alt);
        (void)draw_text(screen, margin + 13, y + 13, menu_items[i], text_color, 1, side_w - margin - 20);
    }

    fill_rect(screen, content_x, content_y, content_w, content_h, panel);
    draw_rect(screen, content_x, content_y, content_w, content_h, panel_alt);
    int x = content_x + 18;
    int y = content_y + 18;
    int text_width = content_w - 36;

    if (page == 0) {
        (void)draw_text(screen, x, y, "WELCOME TO C_OS", white, scale, text_width);
        (void)draw_text(screen, x, y + 42, "A SMALL LINUX SYSTEM BUILT FROM SOURCE.", muted, 1, text_width);
        (void)draw_text(screen, x, y + 66, "SELECT AN APP FROM THE LEFT MENU.", muted, 1, text_width);
        int card_y = y + 112;
        int card_h = content_h - 150;
        if (card_h > 0) {
            fill_rect(screen, x, card_y, text_width, card_h, panel_alt);
            (void)draw_text(screen, x + 14, card_y + 16, "QUICK START", accent, 1, text_width - 28);
            (void)draw_text(screen, x + 14, card_y + 44, "RAN CHECK DOES NOT NEED GCC.", white, 1, text_width - 28);
            (void)draw_text(screen, x + 14, card_y + 68, "USE THE CONSOLE TO INSTALL GCC OR CONNECT WI-FI.", white, 1, text_width - 28);
            (void)draw_text(screen, x + 14, card_y + 92, "COS INSTALL GCC   |   COS WIFI CONNECT SSID", muted, 1, text_width - 28);
        }
    } else if (page == 1) {
        (void)draw_text(screen, x, y, "RAN TOOLS", white, scale, text_width);
        (void)draw_text(screen, x, y + 42, "SINGULARITY CHECK NEEDS NO C COMPILER.", muted, 1, text_width);
        (void)draw_text(screen, x, y + 67, "PRESS ENTER OR R TO CHECK THE SAMPLE.", accent, 1, text_width);
        (void)draw_text(screen, x, y + 98, "/USR/SHARE/C-OS/EXAMPLES/HELLO.RN", white, 1, text_width);
        if (output[0] != '\0')
            draw_output(screen, x, y + 135, text_width, content_h - 155, output, 1, muted);
        else
            (void)draw_text(screen, x, y + 142, "BUILD AND RUN NEED THE OPTIONAL GCC SDK.", muted, 1, text_width);
    } else if (page == 2) {
        (void)draw_text(screen, x, y, "NETWORK", white, scale, text_width);
        (void)draw_text(screen, x, y + 42, "I  SHOW ADDRESSES    S  SCAN WI-FI", accent, 1, text_width);
        (void)draw_text(screen, x, y + 68, "CONNECT FROM THE CONSOLE: COS WIFI CONNECT SSID", muted, 1, text_width);
        if (output[0] != '\0')
            draw_output(screen, x, y + 108, text_width, content_h - 125, output, 1, white);
        else
            (void)draw_text(screen, x, y + 118, "WI-FI PASSWORDS ARE ENTERED WITHOUT ECHO.", muted, 1, text_width);
    } else if (page == 3) {
        struct utsname info;
        char abi[128];
        char line[256];
        (void)draw_text(screen, x, y, "SYSTEM INFORMATION", white, scale, text_width);
        read_text_file("/etc/c-os/abi", abi, sizeof(abi), "ABI UNKNOWN");
        if (uname(&info) == 0) {
            (void)snprintf(line, sizeof(line), "KERNEL: %s", info.release);
            (void)draw_text(screen, x, y + 52, line, muted, 1, text_width);
            (void)snprintf(line, sizeof(line), "ARCH: %s", info.machine);
            (void)draw_text(screen, x, y + 78, line, muted, 1, text_width);
        }
        (void)snprintf(line, sizeof(line), "ABI: %s", abi);
        (void)draw_text(screen, x, y + 104, line, accent, 1, text_width);
        (void)draw_text(screen, x, y + 145, "C_OS IS A TEMPORARY LIVE SYSTEM.", white, 1, text_width);
        (void)draw_text(screen, x, y + 170, "FILES IN THIS SESSION ARE STORED IN RAM.", muted, 1, text_width);
    } else {
        (void)draw_text(screen, x, y, "CONSOLE", white, scale, text_width);
        (void)draw_text(screen, x, y + 48, "PRESS ENTER OR Q TO RETURN TO THE SHELL.", accent, 1, text_width);
        (void)draw_text(screen, x, y + 76, "TYPE EXIT IN THE SHELL TO RETURN HERE.", muted, 1, text_width);
    }
}

static void enter_raw_mode(void)
{
    struct termios raw;
    if (tcgetattr(STDIN_FILENO, &saved_termios) < 0)
        return;
    have_saved_termios = 1;
    raw = saved_termios;
    raw.c_lflag &= (tcflag_t)~(ICANON | ECHO);
    raw.c_iflag &= (tcflag_t)~(IXON | ICRNL | INLCR | IGNCR);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) < 0)
        have_saved_termios = 0;
    else
        (void)atexit(restore_terminal);
}

static int run_workspace(void)
{
    static char output[OUTPUT_CAP];
    int page = 0;
    int selected = 0;
    int redraw = 1;
    output[0] = '\0';
    while (!stop_requested) {
        int key;
        if (redraw) {
            draw_workspace(&fb, page, selected, output);
            redraw = 0;
        }
        key = select_key();
        if (key < 0)
            continue;
        if (key == 1001) {
            if (page == 0)
                selected = (selected + MENU_COUNT - 1) % MENU_COUNT;
            else {
                page = 0;
                output[0] = '\0';
            }
            redraw = 1;
            continue;
        }
        if (key == 1002) {
            if (page == 0)
                selected = (selected + 1) % MENU_COUNT;
            else {
                page = 0;
                output[0] = '\0';
            }
            redraw = 1;
            continue;
        }
        if (key == 1004 || key == 27) {
            page = 0;
            output[0] = '\0';
            redraw = 1;
            continue;
        }
        if (key == 1003) {
            if (page == 0) {
                page = selected;
                output[0] = '\0';
                redraw = 1;
            }
            continue;
        }
        if (key == 'q' || key == 'Q')
            break;
        if (page == 0 && key >= '1' && key <= '5') {
            selected = key - '1';
            page = selected;
            output[0] = '\0';
            redraw = 1;
            continue;
        }
        if (page == 0 && key == 13) {
            page = selected;
            output[0] = '\0';
            redraw = 1;
            continue;
        }
        if (page == 4 && key == 13)
            break;
        if ((page == 1 && (key == 13 || key == 'r' || key == 'R')) ||
            (page == 2 && (key == 'i' || key == 'I'))) {
            const char *command = (page == 1)
                ? "singularity check /usr/share/c-os/examples/hello.rn 2>&1"
                : "cos wifi status 2>&1";
            (void)snprintf(output, sizeof(output), "RUNNING...\n");
            draw_workspace(&fb, page, selected, output);
            capture_command(command, output, sizeof(output));
            redraw = 1;
            continue;
        }
        if (page == 2 && (key == 's' || key == 'S')) {
            (void)snprintf(output, sizeof(output), "SCANNING WI-FI...\n");
            draw_workspace(&fb, page, selected, output);
            capture_command("cos wifi scan 2>&1", output, sizeof(output));
            redraw = 1;
            continue;
        }
        if (page == 2 && (key == 'c' || key == 'C'))
            break;
    }
    return 0;
}

int main(int argc, char **argv)
{
    struct sigaction action;
    if (argc > 1 && (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "version") == 0)) {
        puts("C_OS Framebuffer Workspace 1.0");
        return 0;
    }
    if (!isatty(STDIN_FILENO)) {
        fputs("cos-gui: run this interface from an interactive virtual terminal.\n", stderr);
        return 1;
    }
    if (framebuffer_open(&fb) < 0) {
        fprintf(stderr, "cos-gui: no compatible /dev/fb0 framebuffer (%s).\n", strerror(errno));
        framebuffer_close(&fb);
        return 1;
    }
    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);
    (void)sigaction(SIGINT, &action, NULL);
    (void)sigaction(SIGTERM, &action, NULL);
    (void)sigaction(SIGHUP, &action, NULL);
    enter_raw_mode();
    (void)run_workspace();
    restore_terminal();
    fill_rect(&fb, 0, 0, (int)fb.variable.xres, (int)fb.variable.yres, 0x000000);
    framebuffer_close(&fb);
    (void)write(STDOUT_FILENO, "\033[2J\033[H", 7);
    return 0;
}
