#pragma once

#include "sagami_syscalls.h"

typedef unsigned char sagami_u8;
typedef unsigned short sagami_u16;
typedef unsigned int sagami_u32;

#define SAGAMI_GFX_W(ctx) ((ctx)->width)
#define SAGAMI_GFX_H(ctx) ((ctx)->height)
#define SAGAMI_GFX_B(ctx) ((ctx)->bpp / 8u)
#define SAGAMI_GFX_S(ctx) ((ctx)->pitch)
#define SAGAMI_GFX(ctx, x, y) ((ctx)->backbuffer[(y) * ((ctx)->pitch / 4u) + (x)])
#define SAGAMI_SPRITE(sprite, x, y) ((sprite)->pixels[(sprite)->width * (y) + (x)])

#define SAGAMI_RED(color) (((color) >> 16) & 0xFFu)
#define SAGAMI_GRE(color) (((color) >> 8) & 0xFFu)
#define SAGAMI_BLU(color) ((color) & 0xFFu)
#define SAGAMI_ALP(color) (((color) >> 24) & 0xFFu)

enum {
    SAGAMI_ALPHA_OPAQUE = 0,
    SAGAMI_ALPHA_EMBEDDED = 2,
};

enum {
    SAGAMI_DISPLAY_COMMAND_PAGE_FLIP = 1,
    /* Tightly packed width*height 0xAARRGGBB frame composited by the
     * desktop inside a window instead of taking over the screen. */
    SAGAMI_DISPLAY_COMMAND_WINDOW_FRAME = 2,
};

struct sagami_display_mode_info {
    sagami_u32 width;
    sagami_u32 height;
    sagami_u32 pitch;
    sagami_u32 bpp;
    sagami_u32 framebuffer_size;
};

struct sagami_display_command {
    sagami_u32 type;
    sagami_u32 buffer_fd;
    sagami_u32 x;
    sagami_u32 y;
    sagami_u32 width;
    sagami_u32 height;
};

typedef struct sagami_sprite {
    sagami_u16 width;
    sagami_u16 height;
    sagami_u32* pixels;
    sagami_u8 alpha;
} sagami_sprite_t;

typedef struct sagami_gfx_context {
    sagami_u32 width;
    sagami_u32 height;
    sagami_u32 bpp;
    sagami_u32 pitch;
    sagami_u32 framebuffer_size;
    sagami_u32* buffer;
    sagami_u32* backbuffer;
    int display_fd;
    int backbuffer_fd;
} sagami_gfx_context_t;

static inline sagami_u32 sagami_rgb(sagami_u8 r, sagami_u8 g, sagami_u8 b) {
    return 0xFF000000u | ((sagami_u32)r << 16) | ((sagami_u32)g << 8) | b;
}

static inline sagami_u32 sagami_rgba(sagami_u8 r, sagami_u8 g, sagami_u8 b, sagami_u8 a) {
    return ((sagami_u32)a << 24) | ((sagami_u32)r << 16) | ((sagami_u32)g << 8) | b;
}

static inline sagami_u32 sagami_alpha_blend_rgba(sagami_u32 bottom, sagami_u32 top) {
    sagami_u32 alpha = SAGAMI_ALP(top);
    if (alpha == 0) {
        return bottom;
    }
    if (alpha == 255 || SAGAMI_ALP(bottom) == 0) {
        return top;
    }

    sagami_u32 inv = 255u - alpha;
    sagami_u8 r = (sagami_u8)((SAGAMI_RED(top) * alpha + SAGAMI_RED(bottom) * inv) / 255u);
    sagami_u8 g = (sagami_u8)((SAGAMI_GRE(top) * alpha + SAGAMI_GRE(bottom) * inv) / 255u);
    sagami_u8 b = (sagami_u8)((SAGAMI_BLU(top) * alpha + SAGAMI_BLU(bottom) * inv) / 255u);
    return sagami_rgb(r, g, b);
}

static inline int sagami_gfx_open(sagami_gfx_context_t* ctx, void* framebuffer_address) {
    if (!ctx) {
        return -1;
    }

    ctx->display_fd = sagami_open("/dev/display0", 0);
    if (ctx->display_fd < 0) {
        return -1;
    }

    struct sagami_display_mode_info mode;
    if (sagami_read(ctx->display_fd, (char*)&mode, sizeof(mode)) != (int)sizeof(mode)) {
        sagami_close(ctx->display_fd);
        return -1;
    }

    ctx->width = mode.width;
    ctx->height = mode.height;
    ctx->pitch = mode.pitch;
    ctx->bpp = mode.bpp;
    ctx->framebuffer_size = mode.framebuffer_size;
    ctx->buffer = (sagami_u32*)(long)sagami_mmap(framebuffer_address, (int)mode.framebuffer_size, ctx->display_fd);
    ctx->backbuffer = ctx->buffer;
    ctx->backbuffer_fd = -1;
    return (long)ctx->buffer < 0 ? -1 : 0;
}

static inline int sagami_gfx_open_double_buffer(sagami_gfx_context_t* ctx, void* framebuffer_address, void* backbuffer_address) {
    if (sagami_gfx_open(ctx, framebuffer_address) < 0) {
        return -1;
    }

    ctx->backbuffer_fd = sagami_memfd_create((int)ctx->framebuffer_size);
    if (ctx->backbuffer_fd < 0) {
        return -1;
    }
    if (sagami_ftruncate(ctx->backbuffer_fd, (int)ctx->framebuffer_size) < 0) {
        return -1;
    }

    ctx->backbuffer = (sagami_u32*)(long)sagami_mmap(backbuffer_address, (int)ctx->framebuffer_size, ctx->backbuffer_fd);
    return (long)ctx->backbuffer < 0 ? -1 : 0;
}

static inline void sagami_gfx_flip(sagami_gfx_context_t* ctx) {
    if (!ctx || ctx->display_fd < 0 || ctx->backbuffer_fd < 0) {
        return;
    }

    struct sagami_display_command command;
    command.type = SAGAMI_DISPLAY_COMMAND_PAGE_FLIP;
    command.buffer_fd = (sagami_u32)ctx->backbuffer_fd;
    command.x = 0;
    command.y = 0;
    command.width = ctx->width;
    command.height = ctx->height;
    sagami_write(ctx->display_fd, (const char*)&command, sizeof(command));
}

/* Present the backbuffer as a window-sized frame. The backbuffer must
 * hold width*height tightly packed pixels (pitch == width * 4). */
static inline void sagami_gfx_present_window(sagami_gfx_context_t* ctx,
                                             sagami_u32 width,
                                             sagami_u32 height) {
    if (!ctx || ctx->display_fd < 0 || ctx->backbuffer_fd < 0) {
        return;
    }

    struct sagami_display_command command;
    command.type = SAGAMI_DISPLAY_COMMAND_WINDOW_FRAME;
    command.buffer_fd = (sagami_u32)ctx->backbuffer_fd;
    command.x = 0;
    command.y = 0;
    command.width = width;
    command.height = height;
    sagami_write(ctx->display_fd, (const char*)&command, sizeof(command));
}

static inline void sagami_gfx_clear(sagami_gfx_context_t* ctx, sagami_u32 color) {
    if (!ctx || !ctx->backbuffer) {
        return;
    }
    sagami_u32 count = (ctx->pitch / 4u) * ctx->height;
    for (sagami_u32 i = 0; i < count; ++i) {
        ctx->backbuffer[i] = color;
    }
}

static inline void sagami_gfx_putpixel(sagami_gfx_context_t* ctx, int x, int y, sagami_u32 color) {
    if (!ctx || !ctx->backbuffer || x < 0 || y < 0 || x >= (int)ctx->width || y >= (int)ctx->height) {
        return;
    }
    SAGAMI_GFX(ctx, x, y) = color;
}

static inline void sagami_gfx_blendpixel(sagami_gfx_context_t* ctx, int x, int y, sagami_u32 color) {
    if (!ctx || !ctx->backbuffer || x < 0 || y < 0 || x >= (int)ctx->width || y >= (int)ctx->height) {
        return;
    }
    SAGAMI_GFX(ctx, x, y) = sagami_alpha_blend_rgba(SAGAMI_GFX(ctx, x, y), color);
}

static inline void sagami_draw_fill(sagami_gfx_context_t* ctx, sagami_u32 color) {
    sagami_gfx_clear(ctx, color);
}

static inline void sagami_draw_rect(sagami_gfx_context_t* ctx, int x, int y, int width, int height, sagami_u32 color) {
    if (!ctx || width <= 0 || height <= 0) {
        return;
    }
    for (int py = y; py < y + height; ++py) {
        for (int px = x; px < x + width; ++px) {
            sagami_gfx_blendpixel(ctx, px, py, color);
        }
    }
}

static inline void sagami_draw_rect_solid(sagami_gfx_context_t* ctx, int x, int y, int width, int height, sagami_u32 color) {
    if (!ctx || width <= 0 || height <= 0) {
        return;
    }
    for (int py = y; py < y + height; ++py) {
        for (int px = x; px < x + width; ++px) {
            sagami_gfx_putpixel(ctx, px, py, color);
        }
    }
}

static inline void sagami_draw_line(sagami_gfx_context_t* ctx, int x0, int y0, int x1, int y1, sagami_u32 color) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    for (;;) {
        sagami_gfx_blendpixel(ctx, x0, y0, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = err * 2;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static inline void sagami_draw_sprite(sagami_gfx_context_t* ctx, const sagami_sprite_t* sprite, int x, int y) {
    if (!ctx || !sprite || !sprite->pixels) {
        return;
    }
    for (int py = 0; py < sprite->height; ++py) {
        for (int px = 0; px < sprite->width; ++px) {
            sagami_u32 color = SAGAMI_SPRITE(sprite, px, py);
            if (sprite->alpha == SAGAMI_ALPHA_OPAQUE) {
                sagami_gfx_putpixel(ctx, x + px, y + py, color | 0xFF000000u);
            } else {
                sagami_gfx_blendpixel(ctx, x + px, y + py, color);
            }
        }
    }
}
