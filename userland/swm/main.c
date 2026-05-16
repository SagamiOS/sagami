#include "../lib/sagami_syscalls.h"

#define SWM_MAX_WINDOWS 4
#define SWM_SURFACE_PIXELS (260 * 150)

struct DisplayModeInfo {
    unsigned int width;
    unsigned int height;
    unsigned int pitch;
    unsigned int bpp;
    unsigned int framebuffer_size;
};

struct DisplayCommand {
    unsigned int type;
    unsigned int buffer_fd;
    unsigned int x;
    unsigned int y;
    unsigned int width;
    unsigned int height;
};

struct DisplayEvent {
    unsigned int type;
    unsigned int sequence;
};

struct InputEvent {
    unsigned int type;
    int code;
    int value;
    int dx;
    int dy;
    unsigned int buttons;
};

struct SwmSurface {
    int width;
    int height;
    unsigned int* pixels;
};

struct SwmWindow {
    int x;
    int y;
    int width;
    int height;
    unsigned int title_color;
    unsigned int alpha;
    const char* title;
    struct SwmSurface surface;
    int minimized;
};

struct SwmServer {
    int console;
    int display;
    int input;
    int backbuffer_fd;
    struct DisplayModeInfo mode;
    unsigned int* backbuffer;
    int cursor_x;
    int cursor_y;
    int left_button_down;
    int dragging;
    int drag_window;
    int drag_offset_x;
    int drag_offset_y;
    unsigned int frame;
};

static unsigned int g_surface_pixels[SWM_MAX_WINDOWS][SWM_SURFACE_PIXELS];

static struct SwmWindow g_windows[SWM_MAX_WINDOWS] = {
    {48, 64, 320, 216, 0x002E78C2, 255, "Terminal", {260, 150, g_surface_pixels[0]}, 0},
    {208, 132, 340, 230, 0x00465768, 238, "Files", {260, 150, g_surface_pixels[1]}, 0},
    {410, 84, 300, 210, 0x00635A96, 224, "Settings", {260, 150, g_surface_pixels[2]}, 0},
    {150, 310, 280, 176, 0x002C8F7A, 232, "Monitor", {260, 150, g_surface_pixels[3]}, 0},
};

static int strlen_s(const char* text) {
    int length = 0;
    while (text[length] != 0) {
        ++length;
    }
    return length;
}

static void write_literal(int fd, const char* text) {
    sagami_write(fd, text, strlen_s(text));
}

static int clamp_int(int value, int minimum, int maximum) {
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

static unsigned int rgb(unsigned int r, unsigned int g, unsigned int b) {
    return ((r & 0xFFu) << 16) | ((g & 0xFFu) << 8) | (b & 0xFFu);
}

static unsigned int blend_pixel(unsigned int dst, unsigned int src, unsigned int alpha) {
    unsigned int inv = 255u - alpha;
    unsigned int sr = (src >> 16) & 0xFFu;
    unsigned int sg = (src >> 8) & 0xFFu;
    unsigned int sb = src & 0xFFu;
    unsigned int dr = (dst >> 16) & 0xFFu;
    unsigned int dg = (dst >> 8) & 0xFFu;
    unsigned int db = dst & 0xFFu;
    return rgb((sr * alpha + dr * inv) / 255u,
               (sg * alpha + dg * inv) / 255u,
               (sb * alpha + db * inv) / 255u);
}

static void put_pixel(struct SwmServer* server, int x, int y, unsigned int color) {
    if (x < 0 || y < 0 || x >= (int)server->mode.width || y >= (int)server->mode.height) {
        return;
    }
    unsigned int index = (unsigned int)y * (server->mode.pitch / 4u) + (unsigned int)x;
    server->backbuffer[index] = color;
}

static unsigned int get_pixel(struct SwmServer* server, int x, int y) {
    if (x < 0 || y < 0 || x >= (int)server->mode.width || y >= (int)server->mode.height) {
        return 0;
    }
    unsigned int index = (unsigned int)y * (server->mode.pitch / 4u) + (unsigned int)x;
    return server->backbuffer[index];
}

static void fill_rect(struct SwmServer* server, int x, int y, int width, int height, unsigned int color) {
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            put_pixel(server, x + column, y + row, color);
        }
    }
}

static void fill_rect_alpha(struct SwmServer* server, int x, int y, int width, int height, unsigned int color, unsigned int alpha) {
    for (int row = 0; row < height; ++row) {
        for (int column = 0; column < width; ++column) {
            int px = x + column;
            int py = y + row;
            put_pixel(server, px, py, blend_pixel(get_pixel(server, px, py), color, alpha));
        }
    }
}

static void draw_block_text(struct SwmServer* server, int x, int y, const char* text, unsigned int color) {
    int cursor = x;
    for (int i = 0; text[i] != 0; ++i) {
        unsigned int seed = (unsigned int)text[i] * 37u;
        if (text[i] == ' ') {
            cursor += 8;
            continue;
        }
        for (int row = 0; row < 7; ++row) {
            for (int column = 0; column < 5; ++column) {
                if (row == 0 || row == 6 || column == 0 || column == 4 || ((seed + (unsigned int)row * 5u + (unsigned int)column) & 7u) == 0) {
                    fill_rect(server, cursor + column * 2, y + row * 2, 2, 2, color);
                }
            }
        }
        cursor += 13;
    }
}

static void initialize_surface(struct SwmSurface* surface, unsigned int base, unsigned int accent, int variant) {
    for (int y = 0; y < surface->height; ++y) {
        for (int x = 0; x < surface->width; ++x) {
            unsigned int shade = (unsigned int)((x + y + variant * 31) & 31);
            surface->pixels[y * surface->width + x] = blend_pixel(base, accent, shade * 4u);
        }
    }
    for (int row = 18; row < surface->height; row += 28) {
        int width = surface->width - 48 - ((row + variant * 17) % 76);
        for (int y = 0; y < 9; ++y) {
            for (int x = 0; x < width; ++x) {
                surface->pixels[(row + y) * surface->width + 24 + x] = blend_pixel(base, 0x00FFFFFF, 72);
            }
        }
    }
}

static void initialize_surfaces(void) {
    initialize_surface(&g_windows[0].surface, 0x00121720, 0x002F9DE0, 0);
    initialize_surface(&g_windows[1].surface, 0x00E7EDF5, 0x0082A6D6, 1);
    initialize_surface(&g_windows[2].surface, 0x00EAE8F6, 0x00A78FE8, 2);
    initialize_surface(&g_windows[3].surface, 0x0019232A, 0x0036C59A, 3);
}

static void draw_wallpaper(struct SwmServer* server) {
    for (unsigned int y = 0; y < server->mode.height; ++y) {
        for (unsigned int x = 0; x < server->mode.width; ++x) {
            unsigned int r = 16u + ((x * 19u + y * 3u) & 31u);
            unsigned int g = 25u + ((x * 5u + y * 11u) & 35u);
            unsigned int b = 34u + ((x * 3u + y * 7u) & 45u);
            put_pixel(server, (int)x, (int)y, rgb(r, g, b));
        }
    }
    fill_rect_alpha(server, 0, 0, (int)server->mode.width, 34, 0x000B0D12, 230);
    draw_block_text(server, 14, 10, "Sagami Windows Manager", 0x00DCE7F4);
}

static void composite_surface(struct SwmServer* server, struct SwmWindow* window) {
    int client_x = window->x + 10;
    int client_y = window->y + 38;
    int client_w = window->width - 20;
    int client_h = window->height - 48;
    for (int y = 0; y < client_h; ++y) {
        for (int x = 0; x < client_w; ++x) {
            int sx = x * window->surface.width / client_w;
            int sy = y * window->surface.height / client_h;
            unsigned int src = window->surface.pixels[sy * window->surface.width + sx];
            int px = client_x + x;
            int py = client_y + y;
            put_pixel(server, px, py, blend_pixel(get_pixel(server, px, py), src, window->alpha));
        }
    }
}

static void draw_window(struct SwmServer* server, struct SwmWindow* window, int focused) {
    if (window->minimized) {
        return;
    }

    fill_rect_alpha(server, window->x + 8, window->y + 10, window->width, window->height, 0x00000000, 92);
    fill_rect_alpha(server, window->x, window->y, window->width, window->height, focused ? 0x00EEF3FA : 0x00CBD3DE, 232);
    fill_rect(server, window->x, window->y, window->width, 30, focused ? window->title_color : 0x00444B56);
    fill_rect(server, window->x, window->y + 30, window->width, 1, 0x006D7787);
    draw_block_text(server, window->x + 12, window->y + 9, window->title, 0x00FFFFFF);

    int button_x = window->x + window->width - 54;
    fill_rect_alpha(server, button_x, window->y + 8, 10, 10, 0x00FFFFFF, 180);
    fill_rect_alpha(server, button_x + 22, window->y + 8, 10, 10, 0x00FFFFFF, 180);

    composite_surface(server, window);
}

static void draw_cursor(struct SwmServer* server) {
    for (int row = 0; row < 20; ++row) {
        for (int column = 0; column <= row / 2; ++column) {
            put_pixel(server, server->cursor_x + column, server->cursor_y + row, 0x00FFFFFF);
        }
    }
    for (int row = 0; row < 20; ++row) {
        put_pixel(server, server->cursor_x, server->cursor_y + row, 0x00000000);
        put_pixel(server, server->cursor_x + row / 2, server->cursor_y + row, 0x00000000);
    }
}

static void render_frame(struct SwmServer* server) {
    draw_wallpaper(server);
    for (int i = 0; i < SWM_MAX_WINDOWS; ++i) {
        draw_window(server, &g_windows[i], i == SWM_MAX_WINDOWS - 1);
    }
    draw_cursor(server);
}

static int point_in_window(struct SwmWindow* window, int x, int y) {
    return !window->minimized &&
           x >= window->x && x < window->x + window->width &&
           y >= window->y && y < window->y + window->height;
}

static int point_in_titlebar(struct SwmWindow* window, int x, int y) {
    return point_in_window(window, x, y) && y < window->y + 30;
}

static void raise_window(int index) {
    if (index < 0 || index >= SWM_MAX_WINDOWS - 1) {
        return;
    }
    struct SwmWindow selected = g_windows[index];
    for (int i = index; i < SWM_MAX_WINDOWS - 1; ++i) {
        g_windows[i] = g_windows[i + 1];
    }
    g_windows[SWM_MAX_WINDOWS - 1] = selected;
}

static void begin_drag(struct SwmServer* server) {
    for (int i = SWM_MAX_WINDOWS - 1; i >= 0; --i) {
        if (point_in_titlebar(&g_windows[i], server->cursor_x, server->cursor_y)) {
            raise_window(i);
            server->dragging = 1;
            server->drag_window = SWM_MAX_WINDOWS - 1;
            server->drag_offset_x = server->cursor_x - g_windows[server->drag_window].x;
            server->drag_offset_y = server->cursor_y - g_windows[server->drag_window].y;
            return;
        }
        if (point_in_window(&g_windows[i], server->cursor_x, server->cursor_y)) {
            raise_window(i);
            return;
        }
    }
}

static void update_drag(struct SwmServer* server) {
    if (!server->dragging) {
        return;
    }

    struct SwmWindow* window = &g_windows[server->drag_window];
    window->x = clamp_int(server->cursor_x - server->drag_offset_x, -window->width + 64, (int)server->mode.width - 64);
    window->y = clamp_int(server->cursor_y - server->drag_offset_y, 34, (int)server->mode.height - 48);
}

static void handle_input(struct SwmServer* server) {
    while (sagami_poll(server->input) & 1) {
        struct InputEvent event;
        int count = sagami_read(server->input, (char*)&event, sizeof(event));
        if (count != (int)sizeof(event)) {
            break;
        }

        if (event.type == 2) {
            int was_down = server->left_button_down;
            server->cursor_x = clamp_int(server->cursor_x + event.dx, 0, (int)server->mode.width - 20);
            server->cursor_y = clamp_int(server->cursor_y + event.dy, 0, (int)server->mode.height - 22);
            server->left_button_down = (event.buttons & 1u) != 0;

            if (server->left_button_down && !was_down) {
                begin_drag(server);
            } else if (!server->left_button_down && was_down) {
                server->dragging = 0;
            }
            update_drag(server);
        }
    }
}

static void request_page_flip(struct SwmServer* server) {
    struct DisplayCommand command;
    command.type = 1;
    command.buffer_fd = server->backbuffer_fd;
    command.x = 0;
    command.y = 0;
    command.width = server->mode.width;
    command.height = server->mode.height;
    sagami_write(server->display, (const char*)&command, sizeof(command));
}

static int initialize_server(struct SwmServer* server) {
    server->console = sagami_open("/dev/console", 0);
    if (server->console < 0) {
        return -1;
    }
    write_literal(server->console, "Sagami Windows Manager starting\n");

    server->display = sagami_open("/dev/display0", 0);
    server->input = sagami_open("/dev/input/event0", 0);
    if (server->display < 0 || server->input < 0) {
        write_literal(server->console, "swm: device open failed\n");
        return -1;
    }
    if (sagami_read(server->display, (char*)&server->mode, sizeof(server->mode)) != (int)sizeof(server->mode)) {
        write_literal(server->console, "swm: display mode failed\n");
        return -1;
    }

    server->backbuffer_fd = sagami_syscall3(8, server->mode.framebuffer_size, 0, 0);
    if (server->backbuffer_fd < 0) {
        write_literal(server->console, "swm: backbuffer memfd failed\n");
        return -1;
    }
    sagami_syscall3(13, server->backbuffer_fd, server->mode.framebuffer_size, 0);
    server->backbuffer = (unsigned int*)sagami_mmap((void*)0x04400000, server->mode.framebuffer_size, server->backbuffer_fd);
    if ((int)server->backbuffer < 0) {
        write_literal(server->console, "swm: backbuffer mmap failed\n");
        return -1;
    }

    server->cursor_x = (int)server->mode.width / 2;
    server->cursor_y = (int)server->mode.height / 2;
    server->left_button_down = 0;
    server->dragging = 0;
    server->drag_window = 0;
    server->drag_offset_x = 0;
    server->drag_offset_y = 0;
    server->frame = 0;
    initialize_surfaces();
    write_literal(server->console, "swm: primitive compositor ready\n");
    return 0;
}

int main(void) {
    struct SwmServer server;
    if (initialize_server(&server) < 0) {
        return 1;
    }

    render_frame(&server);
    request_page_flip(&server);

    for (;;) {
        handle_input(&server);
        if (sagami_poll(server.display) & 1) {
            struct DisplayEvent event;
            int count = sagami_read(server.display, (char*)&event, sizeof(event));
            if (count == (int)sizeof(event)) {
                ++server.frame;
                render_frame(&server);
                request_page_flip(&server);
            }
        }
    }
    return 0;
}
