#include "../lib/sagami_syscalls.h"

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

struct ProbeCompositor {
    int console;
    int display;
    int input;
    struct DisplayModeInfo mode;
    unsigned int* framebuffer;
    unsigned int* backbuffer;
    int backbuffer_fd;
    int cursor_x;
    int cursor_y;
    unsigned int frame;
    int left_button_down;
    int dragging;
    int drag_window;
    int drag_offset_x;
    int drag_offset_y;
    unsigned int initialized_frontbuffer;
};

struct Window {
    int x;
    int y;
    int width;
    int height;
    unsigned int title_color;
    unsigned int body_color;
};

static struct Window g_windows[2] = {
    {96, 104, 420, 260, 0x003F84C5, 0x00E8EEF4},
    {300, 210, 460, 280, 0x00535D6B, 0x00EDF2F7},
};

static void write_literal(int fd, const char* text) {
    int length = 0;
    while (text[length] != 0) {
        ++length;
    }
    sagami_write(fd, text, length);
}

static void put_pixel(struct ProbeCompositor* compositor, unsigned int x, unsigned int y, unsigned int color) {
    if (x >= compositor->mode.width || y >= compositor->mode.height) {
        return;
    }

    unsigned int index = (y * compositor->mode.pitch + x * 4) / 4;
    compositor->framebuffer[index] = color;
}

static void fill_rect(struct ProbeCompositor* compositor, unsigned int x, unsigned int y, unsigned int width, unsigned int height, unsigned int color) {
    for (unsigned int row = 0; row < height; ++row) {
        for (unsigned int column = 0; column < width; ++column) {
            put_pixel(compositor, x + column, y + row, color);
        }
    }
}

static void draw_cursor(struct ProbeCompositor* compositor) {
    for (int row = 0; row < 18; ++row) {
        for (int column = 0; column <= row / 2; ++column) {
            put_pixel(compositor, compositor->cursor_x + column, compositor->cursor_y + row, 0x00FFFFFF);
        }
    }
    for (int row = 0; row < 18; ++row) {
        put_pixel(compositor, compositor->cursor_x, compositor->cursor_y + row, 0x00000000);
        put_pixel(compositor, compositor->cursor_x + row / 2, compositor->cursor_y + row, 0x00000000);
    }
}

static void draw_background(struct ProbeCompositor* compositor) {
    unsigned int background = 0x0025323C;
    unsigned int panel = 0x001A1D22;
    unsigned int accent = 0x0000AAFF;

    fill_rect(compositor, 0, 0, compositor->mode.width, compositor->mode.height, background);
    fill_rect(compositor, 0, 0, compositor->mode.width, 36, panel);
    fill_rect(compositor, 16, 9, 120, 18, accent);
}

static void draw_window(struct ProbeCompositor* compositor, const struct Window* window) {
    fill_rect(compositor, window->x + 8, window->y + 8, window->width, window->height, 0x00000000);
    fill_rect(compositor, window->x, window->y, window->width, window->height, window->body_color);
    fill_rect(compositor, window->x, window->y, window->width, 30, window->title_color);
    fill_rect(compositor, window->x + 20, window->y + 58, window->width - 90, 14, 0x00C8D2DC);
    fill_rect(compositor, window->x + 20, window->y + 86, window->width - 160, 14, 0x00B8C4D0);
}

static void render_frame(struct ProbeCompositor* compositor) {
    draw_background(compositor);
    draw_window(compositor, &g_windows[0]);
    draw_window(compositor, &g_windows[1]);

    draw_cursor(compositor);
}

static int titlebar_hit_test(struct ProbeCompositor* compositor, const struct Window* window) {
    return compositor->cursor_x >= window->x &&
           compositor->cursor_x < window->x + window->width &&
           compositor->cursor_y >= window->y &&
           compositor->cursor_y < window->y + 30;
}

static int window_hit_test(struct ProbeCompositor* compositor, const struct Window* window) {
    return compositor->cursor_x >= window->x &&
           compositor->cursor_x < window->x + window->width &&
           compositor->cursor_y >= window->y &&
           compositor->cursor_y < window->y + window->height;
}

static void raise_window(int index) {
    if (index != 0) {
        return;
    }
    struct Window selected = g_windows[0];
    g_windows[0] = g_windows[1];
    g_windows[1] = selected;
}

static void begin_drag(struct ProbeCompositor* compositor) {
    for (int i = 1; i >= 0; --i) {
        if (titlebar_hit_test(compositor, &g_windows[i])) {
            raise_window(i);
            compositor->dragging = 1;
            compositor->drag_window = 1;
            compositor->drag_offset_x = compositor->cursor_x - g_windows[1].x;
            compositor->drag_offset_y = compositor->cursor_y - g_windows[1].y;
            return;
        }
        if (window_hit_test(compositor, &g_windows[i])) {
            raise_window(i);
            return;
        }
    }
}

static void update_drag(struct ProbeCompositor* compositor) {
    if (!compositor->dragging) {
        return;
    }
    g_windows[compositor->drag_window].x = compositor->cursor_x - compositor->drag_offset_x;
    g_windows[compositor->drag_window].y = compositor->cursor_y - compositor->drag_offset_y;
}

static void request_page_flip(struct ProbeCompositor* compositor, unsigned int x, unsigned int y, unsigned int width, unsigned int height) {
    struct DisplayCommand command;
    command.type = 1;
    command.buffer_fd = compositor->backbuffer_fd;
    command.x = x;
    command.y = y;
    command.width = width;
    command.height = height;
    sagami_write(compositor->display, (const char*)&command, sizeof(command));
}

static void handle_input(struct ProbeCompositor* compositor) {
    while (sagami_poll(compositor->input) & 1) {
        struct InputEvent event;
        int count = sagami_read(compositor->input, (char*)&event, sizeof(event));
        if (count != (int)sizeof(event)) {
            break;
        }

        if (event.type == 2) {
            int was_down = compositor->left_button_down;
            compositor->cursor_x += event.dx;
            compositor->cursor_y += event.dy;
            if (compositor->cursor_x < 0) {
                compositor->cursor_x = 0;
            }
            if (compositor->cursor_y < 0) {
                compositor->cursor_y = 0;
            }
            if (compositor->cursor_x > (int)compositor->mode.width - 20) {
                compositor->cursor_x = (int)compositor->mode.width - 20;
            }
            if (compositor->cursor_y > (int)compositor->mode.height - 22) {
                compositor->cursor_y = (int)compositor->mode.height - 22;
            }

            compositor->left_button_down = (event.buttons & 1) != 0;
            if (compositor->left_button_down && !was_down) {
                begin_drag(compositor);
            }
            if (!compositor->left_button_down && was_down) {
                compositor->dragging = 0;
            }
            update_drag(compositor);
        }
    }
}

static int initialize_compositor(struct ProbeCompositor* compositor) {
    compositor->console = sagami_open("/dev/console", 0);
    if (compositor->console < 0) {
        return -1;
    }

    write_literal(compositor->console, "Sagami compositor skeleton\n");

    compositor->display = sagami_open("/dev/display0", 0);
    compositor->input = sagami_open("/dev/input/event0", 0);
    if (compositor->display < 0 || compositor->input < 0) {
        write_literal(compositor->console, "device open failed\n");
        return -1;
    }

    if (sagami_read(compositor->display, (char*)&compositor->mode, sizeof(compositor->mode)) != (int)sizeof(compositor->mode)) {
        write_literal(compositor->console, "display mode failed\n");
        return -1;
    }

    compositor->framebuffer = (unsigned int*)sagami_mmap((void*)0x04020000, compositor->mode.framebuffer_size, compositor->display);
    if ((int)compositor->framebuffer < 0) {
        write_literal(compositor->console, "display mmap failed\n");
        return -1;
    }

    compositor->backbuffer_fd = sagami_syscall3(8, 0, 0, 0);
    if (compositor->backbuffer_fd < 0) {
        write_literal(compositor->console, "backbuffer memfd failed\n");
        return -1;
    }
    sagami_syscall3(13, compositor->backbuffer_fd, compositor->mode.framebuffer_size, 0);
    compositor->backbuffer = (unsigned int*)sagami_mmap((void*)0x04400000, compositor->mode.framebuffer_size, compositor->backbuffer_fd);
    if ((int)compositor->backbuffer < 0) {
        write_literal(compositor->console, "backbuffer mmap failed\n");
        return -1;
    }
    compositor->framebuffer = compositor->backbuffer;

    compositor->cursor_x = (int)compositor->mode.width / 2;
    compositor->cursor_y = (int)compositor->mode.height / 2;
    compositor->frame = 0;
    compositor->left_button_down = 0;
    compositor->dragging = 0;
    compositor->drag_window = 0;
    compositor->drag_offset_x = 0;
    compositor->drag_offset_y = 0;
    compositor->initialized_frontbuffer = 0;
    write_literal(compositor->console, "compositor ready\n");
    return 0;
}

int main(void) {
    struct ProbeCompositor compositor;
    if (initialize_compositor(&compositor) < 0) {
        return 1;
    }

    render_frame(&compositor);
    request_page_flip(&compositor, 0, 0, compositor.mode.width, compositor.mode.height);
    compositor.initialized_frontbuffer = 1;

    unsigned int completed_frames = 0;
    unsigned int vblank_divider = 0;
    while (completed_frames < 180) {
        handle_input(&compositor);

        if (sagami_poll(compositor.display) & 1) {
            struct DisplayEvent event;
            int count = sagami_read(compositor.display, (char*)&event, sizeof(event));
            if (count == (int)sizeof(event) && event.type == 2) {
                ++vblank_divider;
                if ((vblank_divider % 3) != 0) {
                    request_page_flip(&compositor, 0, 0, compositor.mode.width, compositor.mode.height);
                    continue;
                }

                ++completed_frames;
                compositor.frame += 2;
                render_frame(&compositor);
                request_page_flip(&compositor, 0, 0, compositor.mode.width, compositor.mode.height);
            }
        }
    }

    write_literal(compositor.console, "compositor skeleton done\n");
    sagami_close(compositor.input);
    sagami_close(compositor.backbuffer_fd);
    sagami_close(compositor.display);
    sagami_close(compositor.console);
    return 0;
}
