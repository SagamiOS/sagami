#pragma once
// Win32 runtime: window model and rendering.
//
// The frame submitted to the desktop contains the whole window,
// including a Windows 7 Aero style frame (glass caption, caption
// buttons, rounded corners with real alpha), because the desktop is
// told to use raw-chrome mode for this client. The client area and
// the child controls are drawn from the actual window objects the
// PE program created through CreateWindowEx; WM_PAINT drawing by the
// program itself lands between the background and the controls, the
// same stacking Windows uses.

#include "../../lib/sagami_font.h"
#include "../../lib/sagami_window.h"

typedef unsigned short w32_u16;
typedef unsigned int w32_u32;
typedef unsigned long long w32_u64;
typedef long long w32_i64;

#define W32_MAX_WINDOWS 64
#define W32_MAX_CLASSES 32
#define W32_BORDER 10
#define W32_CAPTION 38
#define W32_FRAME_MAX_W 1024
#define W32_FRAME_MAX_H 720

enum W32ControlKind {
    W32_CTRL_NONE = 0,
    W32_CTRL_BUTTON,
    W32_CTRL_STATIC,
    W32_CTRL_EDIT,
    W32_CTRL_LISTBOX,
    W32_CTRL_COMBOBOX,
    W32_CTRL_SCROLLBAR,
    W32_CTRL_GROUPBOX,
};

struct W32Window {
    int used;
    int parent; // window index or -1
    char class_name[64];
    char title[128];
    char text[512];
    w32_u32 style;
    w32_u32 ex_style;
    int x, y, w, h; // top-level: whole window; child: client coords
    int visible;
    int enabled;
    void* wndproc;
    w32_i64 user_data;
    w32_i64 id;
    void* menu;
    int control_kind;
    int checked;
    int needs_paint;
    int scroll_pos, scroll_min, scroll_max, scroll_page;
    int list_count;
    int list_sel;
    char list_items[24][64];
    int edit_caret;
};

struct W32Class {
    int used;
    char name[64];
    void* proc;
    w32_u32 style;
    w32_u64 bg_brush;
    void* icon;
    void* cursor;
};

static struct W32Window w32_windows[W32_MAX_WINDOWS];
static struct W32Class w32_classes[W32_MAX_CLASSES];
static sagami_window_t w32_frame;
static int w32_frame_open;
static int w32_top_index = -1;   // first visible top-level window
static int w32_focus_index = -1;
static int w32_hover_caption = -1; // 0 min, 1 max, 2 close
static int w32_press_caption = -1;
static int w32_hover_control = -1;
static int w32_press_control = -1;
static int w32_mouse_x, w32_mouse_y, w32_mouse_buttons;
static w32_u32 w32_last_error;
static int w32_quit;
static int w32_quit_code;
static void* w32_image_base;
static char w32_cmdline[256];
static char w32_exe_path[128];

// Message queue (ring).
struct W32Msg {
    int hwnd_index;
    w32_u32 message;
    w32_u64 wparam;
    w32_i64 lparam;
    w32_u32 time;
    int pt_x, pt_y;
};
#define W32_MSG_CAP 128
static struct W32Msg w32_queue[W32_MSG_CAP];
static int w32_queue_head, w32_queue_tail;

static int w32_strlen(const char* s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) ++n;
    return n;
}
static int w32_streq_ci(const char* a, const char* b) {
    if (!a || !b) return 0;
    int i = 0;
    while (a[i] && b[i]) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return 0;
        ++i;
    }
    return a[i] == b[i];
}
static void w32_copy_str(char* dst, int cap, const char* src) {
    int i = 0;
    if (!src) src = "";
    while (i + 1 < cap && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}
// UTF-16LE to ASCII (non-ASCII becomes '?'; the frame font is ASCII).
static void w32_copy_wstr(char* dst, int cap, const unsigned short* src) {
    int i = 0;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    while (i + 1 < cap && src[i]) {
        dst[i] = src[i] < 128 ? (char)src[i] : '?';
        ++i;
    }
    dst[i] = '\0';
}
static int w32_wstrlen(const unsigned short* s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) ++n;
    return n;
}

static struct W32Window* w32_win(int index) {
    if (index < 0 || index >= W32_MAX_WINDOWS) return (struct W32Window*)0;
    if (!w32_windows[index].used) return (struct W32Window*)0;
    return &w32_windows[index];
}
// HWND values are index+1 so NULL stays invalid.
static int w32_index_of(void* hwnd) {
    w32_u64 v = (w32_u64)(unsigned long)hwnd;
    if (v == 0 || v > W32_MAX_WINDOWS) return -1;
    return (int)v - 1;
}
static void* w32_hwnd_of(int index) {
    return (void*)(unsigned long)(index + 1);
}

// ---- frame drawing primitives -------------------------------------

static w32_u32 w32_rgba(int r, int g, int b, int a) {
    return ((w32_u32)a << 24) | ((w32_u32)r << 16) | ((w32_u32)g << 8) |
           (w32_u32)b;
}
static w32_u32 w32_rgb(int r, int g, int b) { return w32_rgba(r, g, b, 255); }
// COLORREF (0x00BBGGRR) to frame pixel.
static w32_u32 w32_colorref(w32_u32 c) {
    return w32_rgb((int)(c & 0xFF), (int)((c >> 8) & 0xFF),
                   (int)((c >> 16) & 0xFF));
}

struct W32Canvas {
    w32_u32* pixels;
    int width, height, stride;
    int origin_x, origin_y;
    int clip_x0, clip_y0, clip_x1, clip_y1;
};

static void w32_canvas_put(struct W32Canvas* c, int x, int y, w32_u32 color) {
    x += c->origin_x;
    y += c->origin_y;
    if (x < c->clip_x0 || y < c->clip_y0 || x >= c->clip_x1 ||
        y >= c->clip_y1 || x < 0 || y < 0 || x >= c->width ||
        y >= c->height) {
        return;
    }
    int a = (int)(color >> 24);
    w32_u32* dst = &c->pixels[y * c->stride + x];
    if (a >= 255) {
        *dst = color;
        return;
    }
    if (a <= 0) return;
    int inv = 255 - a;
    int r = ((int)((color >> 16) & 0xFF) * a +
             (int)((*dst >> 16) & 0xFF) * inv) / 255;
    int g = ((int)((color >> 8) & 0xFF) * a +
             (int)((*dst >> 8) & 0xFF) * inv) / 255;
    int b = ((int)(color & 0xFF) * a + (int)(*dst & 0xFF) * inv) / 255;
    int da = (int)(*dst >> 24);
    int out_a = a + da * inv / 255;
    *dst = w32_rgba(r, g, b, out_a);
}

static void w32_fill_rect(struct W32Canvas* c, int x, int y, int w, int h,
                          w32_u32 color) {
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) w32_canvas_put(c, x + i, y + j, color);
}
static void w32_gradient_v(struct W32Canvas* c, int x, int y, int w, int h,
                           w32_u32 top, w32_u32 bottom) {
    if (h <= 0) return;
    for (int j = 0; j < h; ++j) {
        int t = h == 1 ? 0 : j * 255 / (h - 1);
        int r = (int)((top >> 16) & 0xFF) +
                ((int)((bottom >> 16) & 0xFF) - (int)((top >> 16) & 0xFF)) * t / 255;
        int g = (int)((top >> 8) & 0xFF) +
                ((int)((bottom >> 8) & 0xFF) - (int)((top >> 8) & 0xFF)) * t / 255;
        int b = (int)(top & 0xFF) +
                ((int)(bottom & 0xFF) - (int)(top & 0xFF)) * t / 255;
        int a = (int)(top >> 24) +
                ((int)(bottom >> 24) - (int)(top >> 24)) * t / 255;
        w32_fill_rect(c, x, y + j, w, 1, w32_rgba(r, g, b, a));
    }
}
static void w32_frame_rect(struct W32Canvas* c, int x, int y, int w, int h,
                           w32_u32 color) {
    if (w <= 0 || h <= 0) return;
    w32_fill_rect(c, x, y, w, 1, color);
    w32_fill_rect(c, x, y + h - 1, w, 1, color);
    w32_fill_rect(c, x, y, 1, h, color);
    w32_fill_rect(c, x + w - 1, y, 1, h, color);
}
// Rounded rect with 4x supersampled corners.
static int w32_rounded_inside(int px, int py, int w, int h, int radius) {
    int cx = px < radius ? radius : (px >= w - radius ? w - radius - 1 : px);
    int cy = py < radius ? radius : (py >= h - radius ? h - radius - 1 : py);
    int dx = px - cx, dy = py - cy;
    return dx * dx + dy * dy <= radius * radius;
}
static void w32_rounded_fill(struct W32Canvas* c, int x, int y, int w, int h,
                             int radius, w32_u32 color) {
    if (radius > w / 2) radius = w / 2;
    if (radius > h / 2) radius = h / 2;
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            int cover = 0;
            for (int sy = 0; sy < 2; ++sy)
                for (int sx = 0; sx < 2; ++sx) {
                    int px = i * 2 + sx, py = j * 2 + sy;
                    if (w32_rounded_inside(px, py, w * 2, h * 2, radius * 2))
                        ++cover;
                }
            if (!cover) continue;
            w32_u32 col = color;
            if (cover < 4) {
                int a = (int)(color >> 24) * cover / 4;
                col = (color & 0x00FFFFFFu) | ((w32_u32)a << 24);
            }
            w32_canvas_put(c, x + i, y + j, col);
        }
    }
}
static void w32_rounded_border(struct W32Canvas* c, int x, int y, int w,
                               int h, int radius, w32_u32 color) {
    // Border = rounded fill minus inset rounded fill, drawn as edge
    // pixels whose neighbour is outside.
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            if (!w32_rounded_inside(i, j, w, h, radius)) continue;
            if (w32_rounded_inside(i - 1, j, w, h, radius) &&
                w32_rounded_inside(i + 1, j, w, h, radius) &&
                w32_rounded_inside(i, j - 1, w, h, radius) &&
                w32_rounded_inside(i, j + 1, w, h, radius)) {
                continue;
            }
            w32_canvas_put(c, x + i, y + j, color);
        }
    }
}
static void w32_line(struct W32Canvas* c, int x0, int y0, int x1, int y1,
                     w32_u32 color, int width) {
    int dx = x1 - x0, dy = y1 - y0;
    int steps = dx < 0 ? -dx : dx;
    if ((dy < 0 ? -dy : dy) > steps) steps = dy < 0 ? -dy : dy;
    if (steps == 0) steps = 1;
    for (int i = 0; i <= steps; ++i) {
        int x = x0 + dx * i / steps;
        int y = y0 + dy * i / steps;
        w32_fill_rect(c, x, y, width, width, color);
    }
}
static void w32_ellipse(struct W32Canvas* c, int x, int y, int w, int h,
                        w32_u32 fill, w32_u32 border, int has_fill) {
    if (w <= 0 || h <= 0) return;
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            // normalized ellipse equation in fixed point
            int nx = (i * 2 - (w - 1)) * 256 / w;
            int ny = (j * 2 - (h - 1)) * 256 / h;
            int v = nx * nx + ny * ny;
            if (v > 256 * 256) continue;
            int edge = v > 220 * 220;
            if (edge) w32_canvas_put(c, x + i, y + j, border);
            else if (has_fill) w32_canvas_put(c, x + i, y + j, fill);
        }
    }
}
static int w32_text_width(const char* text, int length) {
    if (length < 0) length = w32_strlen(text);
    return sagami_font_text_width(text, length);
}
// Draw text; scale is font height in px (17 = native). Smaller text
// samples the alpha glyphs down, larger text samples them up.
static void w32_draw_text(struct W32Canvas* c, int x, int y, const char* text,
                          int length, w32_u32 color, int font_height) {
    if (length < 0) length = w32_strlen(text);
    if (font_height <= 0) font_height = 17;
    int cx = x;
    for (int i = 0; i < length; ++i) {
        unsigned char ch = (unsigned char)text[i];
        int adv = sagami_font_char_advance(ch) * font_height / 17;
        if (adv < 1) adv = 1;
        int gw = SAGAMI_FONT_WIDTH * font_height / 17;
        if (gw < 1) gw = 1;
        for (int row = 0; row < font_height; ++row) {
            int src_row = row * SAGAMI_FONT_HEIGHT / font_height;
            for (int col = 0; col < gw; ++col) {
                int src_col = col * SAGAMI_FONT_WIDTH / gw;
                int alpha = sagami_font_pixel(ch, src_row, src_col);
                if (!alpha) continue;
                w32_u32 colr = (color & 0x00FFFFFFu) |
                               ((w32_u32)(alpha * (int)(color >> 24) / 255)
                                << 24);
                w32_canvas_put(c, cx + col, y + row, colr);
            }
        }
        cx += adv;
    }
}
static int w32_text_width_scaled(const char* text, int length,
                                 int font_height) {
    if (font_height <= 0) font_height = 17;
    return w32_text_width(text, length) * font_height / 17;
}

static struct W32Canvas w32_frame_canvas(void) {
    struct W32Canvas c;
    c.pixels = w32_frame.pixels;
    c.width = (int)w32_frame.width;
    c.height = (int)w32_frame.height;
    c.stride = (int)w32_frame.width;
    c.origin_x = 0;
    c.origin_y = 0;
    c.clip_x0 = 0;
    c.clip_y0 = 0;
    c.clip_x1 = c.width;
    c.clip_y1 = c.height;
    return c;
}

// Client-area origin inside the frame for the top-level window.
static void w32_client_origin(int* ox, int* oy) {
    *ox = W32_BORDER;
    *oy = W32_CAPTION;
}
static void w32_client_size(struct W32Window* win, int* cw, int* ch) {
    *cw = win->w - W32_BORDER * 2;
    *ch = win->h - W32_CAPTION - W32_BORDER;
    if (*cw < 0) *cw = 0;
    if (*ch < 0) *ch = 0;
}

static w32_u32 w32_sys_color(int index) {
    switch (index) {
    case 0: return 0x00D8E4EC;  // COLOR_SCROLLBAR
    case 1: return 0x003D6E9E;  // COLOR_BACKGROUND
    case 2: return 0x00994D00;  // COLOR_ACTIVECAPTION
    case 3: return 0x00BFC9D9;  // COLOR_INACTIVECAPTION
    case 4: return 0x00F0F0F0;  // COLOR_MENU
    case 5: return 0x00FFFFFF;  // COLOR_WINDOW
    case 6: return 0x00000000;  // COLOR_WINDOWFRAME
    case 7: return 0x00000000;  // COLOR_MENUTEXT
    case 8: return 0x00000000;  // COLOR_WINDOWTEXT
    case 9: return 0x00000000;  // COLOR_CAPTIONTEXT
    case 10: return 0x00F0F0F0; // COLOR_ACTIVEBORDER
    case 11: return 0x00F4F7FC; // COLOR_INACTIVEBORDER
    case 12: return 0x00ABABAB; // COLOR_APPWORKSPACE
    case 13: return 0x00D77800; // COLOR_HIGHLIGHT (BGR of 0,120,215)
    case 14: return 0x00FFFFFF; // COLOR_HIGHLIGHTTEXT
    case 15: return 0x00F0F0F0; // COLOR_BTNFACE
    case 16: return 0x00A0A0A0; // COLOR_BTNSHADOW
    case 17: return 0x006D6D6D; // COLOR_GRAYTEXT
    case 18: return 0x00000000; // COLOR_BTNTEXT
    case 19: return 0x00F5F5F5; // COLOR_INACTIVECAPTIONTEXT
    case 20: return 0x00FFFFFF; // COLOR_BTNHIGHLIGHT
    case 21: return 0x00696969; // COLOR_3DDKSHADOW
    case 22: return 0x00E3E3E3; // COLOR_3DLIGHT
    case 23: return 0x00000000; // COLOR_INFOTEXT
    case 24: return 0x00E1FFFF; // COLOR_INFOBK
    case 26: return 0x00E5F3FF; // COLOR_HOTLIGHT-ish
    case 27: return 0x00D77800; // COLOR_GRADIENTACTIVECAPTION
    case 28: return 0x00DBEAF9; // COLOR_GRADIENTINACTIVECAPTION
    case 29: return 0x00E5F3FF; // COLOR_MENUHILIGHT
    case 30: return 0x00F0F0F0; // COLOR_MENUBAR
    default: return 0x00F0F0F0;
    }
}

// ---- Windows 7 Aero frame ------------------------------------------

// Caption button rects in frame coords: 0 min, 1 max, 2 close.
static void w32_caption_button_rect(int which, int* x, int* y, int* w,
                                    int* h) {
    // Measured from a Windows 7 Aero reference window: the three
    // caption buttons are the same width, inset from the top and
    // right edges of the glass instead of flush with them.
    int fw = (int)w32_frame.width;
    int btn_w = 42, btn_h = 24, gap = 3;
    *y = 9;
    *h = btn_h;
    *w = btn_w;
    *x = fw - 12 - btn_w - (2 - which) * (btn_w + gap);
}

// One row of a caption button: Aero buttons are not a plain
// two-stop gradient. They have a light top band, a darker glass
// band across the middle, and a light bottom edge (the close
// button is the same shape in red). Colours below are sampled
// from a Windows 7 Aero reference window.
static w32_u32 w32_caption_button_row(int which, int hover, int pressed,
                                      int enabled, int j, int h) {
    // Stops as {position 0..255, r, g, b}.
    static const int normal_stops[5][4] = {
        {0, 205, 216, 234}, {90, 193, 211, 231}, {140, 158, 178, 202},
        {190, 176, 196, 222}, {255, 203, 217, 238}};
    static const int close_stops[5][4] = {
        {0, 226, 178, 168}, {90, 211, 152, 138}, {140, 172, 78, 58},
        {190, 182, 92, 72}, {255, 206, 150, 142}};
    const int (*stops)[4] = which == 2 ? close_stops : normal_stops;
    int t = h <= 1 ? 0 : j * 255 / (h - 1);
    int seg = 0;
    while (seg < 3 && t > stops[seg + 1][0]) ++seg;
    int span = stops[seg + 1][0] - stops[seg][0];
    int f = span <= 0 ? 0 : (t - stops[seg][0]) * 255 / span;
    int r = stops[seg][1] + (stops[seg + 1][1] - stops[seg][1]) * f / 255;
    int g = stops[seg][2] + (stops[seg + 1][2] - stops[seg][2]) * f / 255;
    int b = stops[seg][3] + (stops[seg + 1][3] - stops[seg][3]) * f / 255;
    if (!enabled) {
        r = (r + 205) / 2;
        g = (g + 215) / 2;
        b = (b + 228) / 2;
    } else if (pressed) {
        r = r * 72 / 100;
        g = g * 78 / 100;
        b = b * 88 / 100;
    } else if (hover) {
        r += (255 - r) * 28 / 100;
        g += (255 - g) * 28 / 100;
        b += (255 - b) * 28 / 100;
    }
    return w32_rgba(r, g, b, 255);
}

static void w32_draw_caption_button(struct W32Canvas* c, int which,
                                    int enabled) {
    int x, y, w, h;
    w32_caption_button_rect(which, &x, &y, &w, &h);
    int hover = w32_hover_caption == which;
    int pressed = w32_press_caption == which;
    w32_u32 border = which == 2 ? w32_rgba(110, 60, 52, 255)
                                : w32_rgba(106, 125, 150, 255);
    if (!enabled) border = w32_rgba(140, 155, 175, 255);
    // Rounded on all four corners (radius 3), gradient per row.
    for (int j = 0; j < h; ++j) {
        w32_u32 col = w32_caption_button_row(which, hover, pressed,
                                             enabled, j, h);
        for (int i = 0; i < w; ++i) {
            if (!w32_rounded_inside(i, j, w, h, 3)) continue;
            int edge = !w32_rounded_inside(i - 1, j, w, h, 3) ||
                       !w32_rounded_inside(i + 1, j, w, h, 3) ||
                       !w32_rounded_inside(i, j - 1, w, h, 3) ||
                       !w32_rounded_inside(i, j + 1, w, h, 3);
            w32_canvas_put(c, x + i, y + j, edge ? border : col);
        }
    }
    // Inner top highlight, just inside the border.
    w32_fill_rect(c, x + 3, y + 1, w - 6, 1, w32_rgba(255, 255, 255, 110));
    // Glyph: white with a dark outline on every side, as in Aero.
    int cx = x + w / 2, cy = y + h / 2;
    w32_u32 glyph = w32_rgba(255, 255, 255, enabled ? 255 : 170);
    w32_u32 outline = w32_rgba(52, 64, 80, 220);
    static const int offsets[5][2] = {
        {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {0, 0}};
    for (int pass = 0; pass < 5; ++pass) {
        w32_u32 col = pass == 4 ? glyph : outline;
        int ox = offsets[pass][0], oy = offsets[pass][1];
        if (which == 0) { // minimize: wide bar below centre
            w32_fill_rect(c, cx - 7 + ox, cy + 3 + oy, 15, 3, col);
        } else if (which == 1) { // maximize: thick square
            w32_frame_rect(c, cx - 6 + ox, cy - 6 + oy, 13, 13, col);
            w32_fill_rect(c, cx - 6 + ox, cy - 6 + oy, 13, 3, col);
            w32_fill_rect(c, cx - 6 + ox, cy + 5 + oy, 13, 2, col);
            w32_fill_rect(c, cx - 6 + ox, cy - 6 + oy, 2, 13, col);
            w32_fill_rect(c, cx + 5 + ox, cy - 6 + oy, 2, 13, col);
        } else { // close: bold X
            w32_line(c, cx - 6 + ox, cy - 6 + oy, cx + 6 + ox,
                     cy + 6 + oy, col, 3);
            w32_line(c, cx + 6 + ox, cy - 6 + oy, cx - 6 + ox,
                     cy + 6 + oy, col, 3);
        }
    }
}

// Draw the Aero glass frame + caption for a top-level window.
// The client area is left for the caller (background + WM_PAINT).
static void w32_draw_aero_frame(struct W32Canvas* c, struct W32Window* win,
                                int active) {
    int fw = (int)w32_frame.width;
    int fh = (int)w32_frame.height;
    // Clear to transparent so rounded corners show the desktop.
    for (int i = 0; i < fw * fh; ++i) c->pixels[i] = 0;
    // Glass colours sampled from a Windows 7 Aero reference window.
    // The caption is a pale blue that lightens towards the client
    // area; the side and bottom frame below it is paler still.
    // (An earlier, much more saturated blue did not match.)
    static const int caption_stops[4][4] = {
        {0, 162, 184, 209}, {110, 168, 189, 215},
        {190, 185, 203, 228}, {255, 201, 214, 230}};
    static const int frame_stops[2][4] = {
        {0, 206, 222, 239}, {255, 197, 208, 225}};
    for (int j = 0; j < fh; ++j) {
        const int (*stops)[4];
        int count, t;
        if (j < W32_CAPTION) {
            stops = caption_stops;
            count = 4;
            t = j * 255 / W32_CAPTION;
        } else {
            stops = frame_stops;
            count = 2;
            int span = fh - W32_CAPTION;
            t = span <= 0 ? 255 : (j - W32_CAPTION) * 255 / span;
        }
        int seg = 0;
        while (seg < count - 2 && t > stops[seg + 1][0]) ++seg;
        int span = stops[seg + 1][0] - stops[seg][0];
        int f = span <= 0 ? 0 : (t - stops[seg][0]) * 255 / span;
        int r = stops[seg][1] + (stops[seg + 1][1] - stops[seg][1]) * f / 255;
        int g = stops[seg][2] + (stops[seg + 1][2] - stops[seg][2]) * f / 255;
        int b = stops[seg][3] + (stops[seg + 1][3] - stops[seg][3]) * f / 255;
        if (!active) {
            r = (r + 228) / 2;
            g = (g + 234) / 2;
            b = (b + 240) / 2;
        }
        w32_u32 col = w32_rgba(r, g, b, 255);
        for (int i = 0; i < fw; ++i) {
            if (!w32_rounded_inside(i, j, fw, fh, 6)) continue;
            w32_canvas_put(c, i, j, col);
        }
    }
    // Very subtle diagonal shine in the caption (Aero has one, but
    // it is barely visible; a strong band looks wrong).
    for (int j = 0; j < W32_CAPTION; ++j) {
        for (int i = 0; i < fw; ++i) {
            int d = i - j * 2;
            if (d > fw / 3 && d < fw / 3 + 130) {
                int a = 12 - (d - fw / 3) * 12 / 130;
                if (a > 0)
                    w32_canvas_put(c, i, j, w32_rgba(255, 255, 255, a));
            }
        }
    }
    // Outer border (near-black thin line) + inner highlight.
    w32_rounded_border(c, 0, 0, fw, fh, 6,
                       active ? w32_rgba(32, 42, 54, 255)
                              : w32_rgba(110, 125, 145, 255));
    w32_rounded_border(c, 1, 1, fw - 2, fh - 2, 5,
                       w32_rgba(255, 255, 255, 90));
    // Icon placeholder: pale generic application icon, like the
    // reference (white page, grey border, small coloured panes).
    int ix = 10, iy = 11;
    w32_rounded_fill(c, ix, iy, 16, 16, 2, w32_rgba(246, 248, 250, 255));
    w32_rounded_border(c, ix, iy, 16, 16, 2, w32_rgba(120, 135, 155, 255));
    w32_fill_rect(c, ix + 2, iy + 2, 5, 5, w32_rgba(120, 175, 165, 255));
    w32_fill_rect(c, ix + 8, iy + 2, 4, 5, w32_rgba(205, 220, 235, 255));
    w32_fill_rect(c, ix + 2, iy + 10, 12, 3, w32_rgba(220, 228, 238, 255));
    // Title with a faint Aero glow (white halo, black text).
    const char* title = win->title;
    int tx = 34, ty = 12;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dy) continue;
            w32_draw_text(c, tx + dx, ty + dy, title, -1,
                          w32_rgba(255, 255, 255, 45), 15);
        }
    w32_draw_text(c, tx, ty, title, -1,
                  active ? w32_rgb(0, 0, 0) : w32_rgb(90, 105, 125), 15);
    // Caption buttons (respect WS_MINIMIZEBOX / WS_MAXIMIZEBOX /
    // WS_SYSMENU roughly: always show close, grey the others when
    // the style bits are absent).
    int has_sysmenu = (win->style & 0x00080000u) != 0;
    w32_draw_caption_button(c, 0, (win->style & 0x00020000u) != 0);
    w32_draw_caption_button(c, 1, (win->style & 0x00010000u) != 0);
    w32_draw_caption_button(c, 2, has_sysmenu);
}

// ---- controls --------------------------------------------------------

static void w32_draw_button(struct W32Canvas* c, struct W32Window* win,
                            int x, int y, int index) {
    int w = win->w, h = win->h;
    int hover = w32_hover_control == index;
    int pressed = w32_press_control == index || win->checked;
    int is_default = (win->style & 0xF) == 1; // BS_DEFPUSHBUTTON
    w32_u32 border = !win->enabled ? w32_rgb(173, 178, 181)
                     : hover       ? w32_rgb(60, 127, 177)
                     : is_default  ? w32_rgb(51, 95, 140)
                                   : w32_rgb(112, 112, 112);
    w32_rounded_fill(c, x, y, w, h, 3, border);
    w32_u32 top = pressed   ? w32_rgb(204, 228, 247)
                  : hover   ? w32_rgb(234, 246, 253)
                            : w32_rgb(242, 242, 242);
    w32_u32 bottom = pressed  ? w32_rgb(166, 208, 240)
                     : hover  ? w32_rgb(217, 240, 252)
                              : w32_rgb(235, 235, 235);
    // Gradient inside the rounded border.
    for (int j = 1; j < h - 1; ++j) {
        int t = h <= 2 ? 0 : j * 255 / (h - 1);
        int r = (int)((top >> 16) & 0xFF) +
                ((int)((bottom >> 16) & 0xFF) - (int)((top >> 16) & 0xFF)) * t / 255;
        int g = (int)((top >> 8) & 0xFF) +
                ((int)((bottom >> 8) & 0xFF) - (int)((top >> 8) & 0xFF)) * t / 255;
        int b = (int)(top & 0xFF) +
                ((int)(bottom & 0xFF) - (int)(top & 0xFF)) * t / 255;
        int inset = (j < 3 || j >= h - 3) ? 2 : 1;
        w32_fill_rect(c, x + inset, y + j, w - inset * 2, 1,
                      w32_rgb(r, g, b));
    }
    if (is_default && win->enabled && !pressed) {
        w32_rounded_border(c, x + 1, y + 1, w - 2, h - 2, 3,
                           w32_rgba(120, 190, 240, 160));
    }
    const char* label = win->title[0] ? win->title : win->text;
    int tw = w32_text_width_scaled(label, -1, 15);
    int tx = x + (w - tw) / 2 + (pressed ? 1 : 0);
    int ty = y + (h - 15) / 2 + (pressed ? 1 : 0);
    w32_draw_text(c, tx, ty, label, -1,
                  win->enabled ? w32_rgb(0, 0, 0) : w32_rgb(109, 109, 109),
                  15);
    if (w32_focus_index == index && win->enabled) {
        // Focus rectangle (dotted).
        for (int i = x + 3; i < x + w - 3; i += 2) {
            w32_canvas_put(c, i, y + 3, w32_rgb(0, 0, 0));
            w32_canvas_put(c, i, y + h - 4, w32_rgb(0, 0, 0));
        }
        for (int j = y + 3; j < y + h - 3; ++j) {
            if ((j & 1) == 0) {
                w32_canvas_put(c, x + 3, j, w32_rgb(0, 0, 0));
                w32_canvas_put(c, x + w - 4, j, w32_rgb(0, 0, 0));
            }
        }
    }
}

static void w32_draw_checkbox(struct W32Canvas* c, struct W32Window* win,
                              int x, int y, int radio) {
    int box = 13;
    int by = y + (win->h - box) / 2;
    if (radio) {
        w32_ellipse(c, x, by, box, box, w32_rgb(255, 255, 255),
                    w32_rgb(112, 112, 112), 1);
        if (win->checked)
            w32_ellipse(c, x + 3, by + 3, box - 6, box - 6,
                        w32_rgb(51, 95, 140), w32_rgb(51, 95, 140), 1);
    } else {
        w32_rounded_fill(c, x, by, box, box, 2, w32_rgb(112, 112, 112));
        w32_fill_rect(c, x + 1, by + 1, box - 2, box - 2,
                      w32_rgb(255, 255, 255));
        if (win->checked) {
            w32_line(c, x + 2, by + 7, x + 5, by + 10, w32_rgb(51, 95, 140),
                     2);
            w32_line(c, x + 5, by + 10, x + 11, by + 2,
                     w32_rgb(51, 95, 140), 2);
        }
    }
    const char* label = win->title[0] ? win->title : win->text;
    w32_draw_text(c, x + box + 5, y + (win->h - 15) / 2, label, -1,
                  win->enabled ? w32_rgb(0, 0, 0) : w32_rgb(109, 109, 109),
                  15);
}

static void w32_draw_control(struct W32Canvas* c, int index, int ox, int oy) {
    struct W32Window* win = w32_win(index);
    if (!win || !win->visible) return;
    int x = ox + win->x, y = oy + win->y;
    const char* label = win->title[0] ? win->title : win->text;
    switch (win->control_kind) {
    case W32_CTRL_BUTTON: {
        int type = (int)(win->style & 0xF);
        if (type == 2 || type == 3 || type == 5) { // checkbox family
            w32_draw_checkbox(c, win, x, y, 0);
        } else if (type == 4 || type == 9) { // radio
            w32_draw_checkbox(c, win, x, y, 1);
        } else if (type == 7) { // groupbox
            w32_frame_rect(c, x, y + 7, win->w, win->h - 7,
                           w32_rgb(208, 208, 208));
            w32_fill_rect(c, x + 8, y, w32_text_width_scaled(label, -1, 15) + 6,
                          15, w32_colorref(w32_sys_color(15)));
            w32_draw_text(c, x + 11, y, label, -1, w32_rgb(0, 70, 140), 15);
        } else {
            w32_draw_button(c, win, x, y, index);
        }
        break;
    }
    case W32_CTRL_STATIC: {
        int type = (int)(win->style & 0x1F);
        if (type == 0x10 || type == 0x11) { // SS_ETCHEDHORZ/VERT
            if (type == 0x10) {
                w32_fill_rect(c, x, y, win->w, 1, w32_rgb(160, 160, 160));
                w32_fill_rect(c, x, y + 1, win->w, 1,
                              w32_rgb(255, 255, 255));
            } else {
                w32_fill_rect(c, x, y, 1, win->h, w32_rgb(160, 160, 160));
                w32_fill_rect(c, x + 1, y, 1, win->h,
                              w32_rgb(255, 255, 255));
            }
        } else {
            int align = type & 3;
            int tw = w32_text_width_scaled(label, -1, 15);
            int tx = align == 1 ? x + (win->w - tw) / 2
                     : align == 2 ? x + win->w - tw
                                  : x;
            w32_draw_text(c, tx, y + 1, label, -1,
                          win->enabled ? w32_rgb(0, 0, 0)
                                       : w32_rgb(109, 109, 109),
                          15);
        }
        break;
    }
    case W32_CTRL_EDIT: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(255, 255, 255));
        w32_frame_rect(c, x, y, win->w, win->h,
                       w32_focus_index == index ? w32_rgb(51, 95, 140)
                                                : w32_rgb(171, 173, 179));
        const char* shown = win->text;
        char masked[128];
        if (win->style & 0x0020u) { // ES_PASSWORD
            int n = w32_strlen(shown);
            if (n > 120) n = 120;
            for (int i = 0; i < n; ++i) masked[i] = '*';
            masked[n] = '\0';
            shown = masked;
        }
        if (win->style & 0x0004u) { // ES_MULTILINE: draw lines
            int ly = y + 3;
            const char* p = shown;
            while (*p && ly + 15 < y + win->h) {
                int len = 0;
                while (p[len] && p[len] != '\n') ++len;
                w32_draw_text(c, x + 4, ly, p, len, w32_rgb(0, 0, 0), 15);
                ly += 17;
                p += len + (p[len] == '\n' ? 1 : 0);
            }
        } else {
            w32_draw_text(c, x + 4, y + (win->h - 15) / 2, shown, -1,
                          win->enabled ? w32_rgb(0, 0, 0)
                                       : w32_rgb(109, 109, 109),
                          15);
            if (w32_focus_index == index) {
                int caret_x = x + 4 + w32_text_width_scaled(shown, -1, 15);
                w32_fill_rect(c, caret_x, y + 3, 1, win->h - 6,
                              w32_rgb(0, 0, 0));
            }
        }
        break;
    }
    case W32_CTRL_LISTBOX: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(255, 255, 255));
        w32_frame_rect(c, x, y, win->w, win->h, w32_rgb(171, 173, 179));
        int item_h = 18;
        for (int i = 0; i < win->list_count; ++i) {
            int iy = y + 1 + i * item_h;
            if (iy + item_h > y + win->h - 1) break;
            if (i == win->list_sel) {
                w32_fill_rect(c, x + 1, iy, win->w - 2, item_h,
                              w32_colorref(w32_sys_color(13)));
                w32_draw_text(c, x + 5, iy + 1, win->list_items[i], -1,
                              w32_rgb(255, 255, 255), 15);
            } else {
                w32_draw_text(c, x + 5, iy + 1, win->list_items[i], -1,
                              w32_rgb(0, 0, 0), 15);
            }
        }
        break;
    }
    case W32_CTRL_COMBOBOX: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(255, 255, 255));
        w32_frame_rect(c, x, y, win->w, win->h, w32_rgb(171, 173, 179));
        const char* shown = win->text;
        if (win->list_sel >= 0 && win->list_sel < win->list_count)
            shown = win->list_items[win->list_sel];
        w32_draw_text(c, x + 4, y + (win->h - 15) / 2, shown, -1,
                      w32_rgb(0, 0, 0), 15);
        int bx = x + win->w - 18;
        w32_gradient_v(c, bx, y + 1, 17, win->h - 2, w32_rgb(242, 242, 242),
                       w32_rgb(222, 222, 222));
        w32_frame_rect(c, bx, y, 18, win->h, w32_rgb(171, 173, 179));
        int cx = bx + 9, cy = y + win->h / 2;
        for (int i = 0; i < 4; ++i)
            w32_fill_rect(c, cx - 4 + i, cy - 2 + i, 9 - i * 2, 1,
                          w32_rgb(60, 60, 60));
        break;
    }
    case W32_CTRL_SCROLLBAR: {
        int vertical = (win->style & 1) != 0; // SBS_VERT
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(240, 240, 240));
        int range = win->scroll_max - win->scroll_min;
        if (range < 1) range = 1;
        if (vertical) {
            int track = win->h - 32;
            int thumb_h = track * (win->scroll_page > 0 ? win->scroll_page : 1) /
                          (range + 1);
            if (thumb_h < 12) thumb_h = 12;
            if (thumb_h > track) thumb_h = track;
            int thumb_y = y + 16 +
                          (track - thumb_h) *
                              (win->scroll_pos - win->scroll_min) / range;
            w32_gradient_v(c, x + 1, thumb_y, win->w - 2, thumb_h,
                           w32_rgb(235, 235, 235), w32_rgb(205, 205, 205));
            w32_frame_rect(c, x + 1, thumb_y, win->w - 2, thumb_h,
                           w32_rgb(160, 160, 160));
        } else {
            int track = win->w - 32;
            int thumb_w = track * (win->scroll_page > 0 ? win->scroll_page : 1) /
                          (range + 1);
            if (thumb_w < 12) thumb_w = 12;
            if (thumb_w > track) thumb_w = track;
            int thumb_x = x + 16 +
                          (track - thumb_w) *
                              (win->scroll_pos - win->scroll_min) / range;
            w32_gradient_v(c, thumb_x, y + 1, thumb_w, win->h - 2,
                           w32_rgb(235, 235, 235), w32_rgb(205, 205, 205));
            w32_frame_rect(c, thumb_x, y + 1, thumb_w, win->h - 2,
                           w32_rgb(160, 160, 160));
        }
        break;
    }
    default:
        break;
    }
}

// Render chrome + client background (not controls, not WM_PAINT).
static void w32_render_background(void) {
    struct W32Window* top = w32_win(w32_top_index);
    if (!top || !w32_frame_open) return;
    struct W32Canvas c = w32_frame_canvas();
    w32_draw_aero_frame(&c, top, 1);
    int ox, oy, cw, ch;
    w32_client_origin(&ox, &oy);
    w32_client_size(top, &cw, &ch);
    // Class background brush.
    w32_u32 bg = w32_colorref(w32_sys_color(5));
    for (int i = 0; i < W32_MAX_CLASSES; ++i) {
        if (w32_classes[i].used &&
            w32_streq_ci(w32_classes[i].name, top->class_name)) {
            w32_u64 brush = w32_classes[i].bg_brush;
            if (brush >= 1 && brush <= 31) {
                bg = w32_colorref(w32_sys_color((int)brush - 1));
            }
            break;
        }
    }
    w32_fill_rect(&c, ox, oy, cw, ch, bg);
    // Client edge.
    w32_frame_rect(&c, ox - 1, oy - 1, cw + 2, ch + 2,
                   w32_rgba(140, 165, 190, 220));
}

// Render controls + caption again (after WM_PAINT), then present.
static void w32_render_controls_and_present(void) {
    struct W32Window* top = w32_win(w32_top_index);
    if (!top || !w32_frame_open) return;
    struct W32Canvas c = w32_frame_canvas();
    int ox, oy;
    w32_client_origin(&ox, &oy);
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (win && win->parent == w32_top_index && win->visible) {
            w32_draw_control(&c, i, ox, oy);
        }
    }
    // Caption buttons above everything.
    w32_draw_caption_button(&c, 0, (top->style & 0x00020000u) != 0);
    w32_draw_caption_button(&c, 1, (top->style & 0x00010000u) != 0);
    w32_draw_caption_button(&c, 2, (top->style & 0x00080000u) != 0);
    sagami_window_present(&w32_frame);
}

static void w32_present_full(void) {
    w32_render_background();
    w32_render_controls_and_present();
}
