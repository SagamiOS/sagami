#pragma once
// Win32 runtime: heap, GDI objects and drawing calls.
//
// Handles are small integers encoding (kind, index). DCs draw either
// into the client frame (window DCs, origin at the client area) or
// into a compatible bitmap selected into a memory DC.

#define W32_HEAP_ADDRESS ((void*)0x47000000u)
#define W32_HEAP_SIZE (16 * 1024 * 1024)
static unsigned char* w32_heap;
static int w32_heap_used;
static int w32_heap_fd = -1;

static void w32_heap_init(void) {
    if (w32_heap) return;
    w32_heap_fd = sagami_memfd_create(W32_HEAP_SIZE);
    if (w32_heap_fd < 0) return;
    if (sagami_ftruncate(w32_heap_fd, W32_HEAP_SIZE) < 0) return;
    long mapped = sagami_mmap(W32_HEAP_ADDRESS, W32_HEAP_SIZE, w32_heap_fd);
    if (mapped < 0) return;
    w32_heap = (unsigned char*)W32_HEAP_ADDRESS;
}
static void w32_heap_reset(void) {
    w32_heap_init();
    w32_heap_used = 0;
}
// Bump allocator with a size header; free is a no-op except that the
// whole heap resets between program runs. Honest and predictable for
// the program sizes this runtime targets.
static void* w32_alloc(int size, int zero) {
    if (size < 0) return (void*)0;
    w32_heap_init();
    if (!w32_heap) return (void*)0;
    int total = (size + 16 + 15) & ~15;
    if (w32_heap_used + total > W32_HEAP_SIZE) return (void*)0;
    unsigned char* block = w32_heap + w32_heap_used;
    w32_heap_used += total;
    *(int*)block = size;
    void* ptr = block + 16;
    if (zero) {
        unsigned char* p = (unsigned char*)ptr;
        for (int i = 0; i < size; ++i) p[i] = 0;
    }
    return ptr;
}
static int w32_alloc_size(void* ptr) {
    if (!ptr) return 0;
    return *(int*)((unsigned char*)ptr - 16);
}

enum W32GdiKind {
    W32_GDI_BRUSH = 1,
    W32_GDI_PEN,
    W32_GDI_FONT,
    W32_GDI_BITMAP,
    W32_GDI_REGION,
    W32_GDI_DC,
};
struct W32GdiObject {
    int used;
    int kind;
    w32_u32 color;    // brush/pen color (COLORREF)
    int width;        // pen width / bitmap width
    int height;       // bitmap height / font height
    int style;        // pen style / font weight
    w32_u32* pixels;  // bitmap storage
    int stock;        // stock object: DeleteObject is a no-op
    int x, y;         // region origin (width/height hold the size)
    int shape;        // region shape: 0 rect, 1 ellipse
    int italic;       // font: italic / underline / strikeout
    int underline;
    int strikeout;
};
#define W32_MAX_GDI 128
static struct W32GdiObject w32_gdi[W32_MAX_GDI];

struct W32DC {
    int used;
    int window_index; // -1 = memory DC
    int origin_x, origin_y; // frame coords of logical (0,0)
    w32_u32 text_color;
    w32_u32 bk_color;
    int bk_mode; // 1 transparent, 2 opaque
    int brush, pen, font, bitmap; // gdi indices or -1
    int cur_x, cur_y;
    int clip_x0, clip_y0, clip_x1, clip_y1; // logical coords
    int saved_text_color_stack[4];
};
#define W32_MAX_DC 32
static struct W32DC w32_dcs[W32_MAX_DC];

static void* w32_gdi_handle(int kind, int index) {
    return (void*)(unsigned long)((kind << 16) | (index + 1));
}
static int w32_gdi_index(void* handle, int kind) {
    unsigned long v = (unsigned long)handle;
    if ((int)(v >> 16) != kind) return -1;
    int index = (int)(v & 0xFFFF) - 1;
    if (index < 0 || index >= W32_MAX_GDI || !w32_gdi[index].used ||
        w32_gdi[index].kind != kind) {
        return -1;
    }
    return index;
}
static int w32_gdi_new(int kind) {
    for (int i = 0; i < W32_MAX_GDI; ++i) {
        if (!w32_gdi[i].used) {
            struct W32GdiObject* o = &w32_gdi[i];
            o->used = 1;
            o->kind = kind;
            o->color = 0;
            o->width = 0;
            o->height = 0;
            o->style = 0;
            o->pixels = (w32_u32*)0;
            o->stock = 0;
            o->x = 0;
            o->y = 0;
            o->shape = 0;
            o->italic = 0;
            o->underline = 0;
            o->strikeout = 0;
            return i;
        }
    }
    return -1;
}
static struct W32DC* w32_dc_of(void* handle) {
    unsigned long v = (unsigned long)handle;
    if ((int)(v >> 16) != W32_GDI_DC) return (struct W32DC*)0;
    int index = (int)(v & 0xFFFF) - 1;
    if (index < 0 || index >= W32_MAX_DC || !w32_dcs[index].used)
        return (struct W32DC*)0;
    return &w32_dcs[index];
}
static void* w32_dc_handle(struct W32DC* dc) {
    return w32_gdi_handle(W32_GDI_DC, (int)(dc - w32_dcs));
}
static struct W32DC* w32_dc_new(int window_index) {
    for (int i = 0; i < W32_MAX_DC; ++i) {
        if (!w32_dcs[i].used) {
            struct W32DC* dc = &w32_dcs[i];
            dc->used = 1;
            dc->window_index = window_index;
            dc->text_color = 0;
            dc->bk_color = 0x00FFFFFF;
            dc->bk_mode = 2;
            dc->brush = -1;
            dc->pen = -1;
            dc->font = -1;
            dc->bitmap = -1;
            dc->cur_x = 0;
            dc->cur_y = 0;
            dc->clip_x0 = -10000;
            dc->clip_y0 = -10000;
            dc->clip_x1 = 10000;
            dc->clip_y1 = 10000;
            if (window_index >= 0) {
                int ox, oy;
                w32_client_origin(&ox, &oy);
                dc->origin_x = ox;
                dc->origin_y = oy;
            } else {
                dc->origin_x = 0;
                dc->origin_y = 0;
            }
            return dc;
        }
    }
    return (struct W32DC*)0;
}

// Canvas for a DC: window DCs draw into the frame, memory DCs into
// their selected bitmap.
static int w32_dc_canvas(struct W32DC* dc, struct W32Canvas* c) {
    if (dc->window_index >= 0) {
        if (!w32_frame_open) return 0;
        *c = w32_frame_canvas();
        c->origin_x = dc->origin_x;
        c->origin_y = dc->origin_y;
        // Clip to the client area.
        struct W32Window* top = w32_win(w32_top_index);
        if (top) {
            int cw, ch;
            w32_client_size(top, &cw, &ch);
            c->clip_x0 = dc->origin_x;
            c->clip_y0 = dc->origin_y;
            c->clip_x1 = dc->origin_x + cw;
            c->clip_y1 = dc->origin_y + ch;
        }
        if (dc->origin_x + dc->clip_x0 > c->clip_x0)
            c->clip_x0 = dc->origin_x + dc->clip_x0;
        if (dc->origin_y + dc->clip_y0 > c->clip_y0)
            c->clip_y0 = dc->origin_y + dc->clip_y0;
        if (dc->origin_x + dc->clip_x1 < c->clip_x1)
            c->clip_x1 = dc->origin_x + dc->clip_x1;
        if (dc->origin_y + dc->clip_y1 < c->clip_y1)
            c->clip_y1 = dc->origin_y + dc->clip_y1;
        return 1;
    }
    if (dc->bitmap < 0) return 0;
    struct W32GdiObject* bmp = &w32_gdi[dc->bitmap];
    if (!bmp->pixels) return 0;
    c->pixels = bmp->pixels;
    c->width = bmp->width;
    c->height = bmp->height;
    c->stride = bmp->width;
    c->origin_x = dc->origin_x;
    c->origin_y = dc->origin_y;
    c->clip_x0 = 0;
    c->clip_y0 = 0;
    c->clip_x1 = bmp->width;
    c->clip_y1 = bmp->height;
    if (dc->origin_x + dc->clip_x0 > c->clip_x0)
        c->clip_x0 = dc->origin_x + dc->clip_x0;
    if (dc->origin_y + dc->clip_y0 > c->clip_y0)
        c->clip_y0 = dc->origin_y + dc->clip_y0;
    if (dc->origin_x + dc->clip_x1 < c->clip_x1)
        c->clip_x1 = dc->origin_x + dc->clip_x1;
    if (dc->origin_y + dc->clip_y1 < c->clip_y1)
        c->clip_y1 = dc->origin_y + dc->clip_y1;
    return 1;
}
static w32_u32 w32_dc_brush_color(struct W32DC* dc) {
    if (dc->brush >= 0) return w32_colorref(w32_gdi[dc->brush].color);
    return w32_rgb(255, 255, 255);
}
static w32_u32 w32_dc_pen_color(struct W32DC* dc) {
    if (dc->pen >= 0) return w32_colorref(w32_gdi[dc->pen].color);
    return w32_rgb(0, 0, 0);
}
static int w32_dc_pen_width(struct W32DC* dc) {
    if (dc->pen >= 0 && w32_gdi[dc->pen].width > 0)
        return w32_gdi[dc->pen].width;
    return 1;
}
static int w32_dc_font_height(struct W32DC* dc) {
    if (dc->font >= 0) {
        int h = w32_gdi[dc->font].height;
        if (h < 0) h = -h;
        if (h > 0) return h;
    }
    return 15;
}

// ---- GDI entry points (Win64 calling convention) -------------------
// The PE program calls these through its import address table with
// the Microsoft x64 ABI. The host compiler's default for this target
// is SysV, so every entry point is marked ms_abi.

#define W32_API __attribute__((ms_abi))

static W32_API void* w32_CreateSolidBrush(w32_u32 color) {
    int i = w32_gdi_new(W32_GDI_BRUSH);
    if (i < 0) return (void*)0;
    w32_gdi[i].color = color;
    return w32_gdi_handle(W32_GDI_BRUSH, i);
}
static W32_API void* w32_CreatePen(int style, int width, w32_u32 color) {
    int i = w32_gdi_new(W32_GDI_PEN);
    if (i < 0) return (void*)0;
    w32_gdi[i].style = style;
    w32_gdi[i].width = width;
    w32_gdi[i].color = color;
    return w32_gdi_handle(W32_GDI_PEN, i);
}
static W32_API void* w32_CreateFontA(int height, int width, int esc,
                                     int orient, int weight, w32_u32 italic,
                                     w32_u32 underline, w32_u32 strike,
                                     w32_u32 charset, w32_u32 out_prec,
                                     w32_u32 clip_prec, w32_u32 quality,
                                     w32_u32 pitch_family, const char* face) {
    (void)width; (void)esc; (void)orient;
    (void)charset; (void)out_prec; (void)clip_prec;
    (void)quality; (void)pitch_family; (void)face;
    int i = w32_gdi_new(W32_GDI_FONT);
    if (i < 0) return (void*)0;
    // Negative height is the em height, positive the cell
    // height; both become the drawn glyph height here.
    w32_gdi[i].height = height < 0 ? -height : height;
    w32_gdi[i].style = weight;
    w32_gdi[i].italic = italic != 0;
    w32_gdi[i].underline = underline != 0;
    w32_gdi[i].strikeout = strike != 0;
    return w32_gdi_handle(W32_GDI_FONT, i);
}
struct W32LogFontA {
    int height, width, escapement, orientation, weight;
    unsigned char italic, underline, strikeout, charset;
    unsigned char out_precision, clip_precision, quality;
    unsigned char pitch_and_family;
    char face_name[32];
};
static W32_API void* w32_CreateFontIndirectA(const struct W32LogFontA* lf) {
    if (!lf) return (void*)0;
    return w32_CreateFontA(lf->height, lf->width, lf->escapement,
                           lf->orientation, lf->weight, lf->italic,
                           lf->underline, lf->strikeout, lf->charset,
                           lf->out_precision, lf->clip_precision,
                           lf->quality, lf->pitch_and_family,
                           lf->face_name);
}
static W32_API void* w32_CreateBitmap(int w, int h, w32_u32 planes,
                                      w32_u32 bpp, const void* bits) {
    (void)planes; (void)bpp;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return (void*)0;
    int i = w32_gdi_new(W32_GDI_BITMAP);
    if (i < 0) return (void*)0;
    w32_gdi[i].width = w;
    w32_gdi[i].height = h;
    w32_gdi[i].pixels = (w32_u32*)w32_alloc(w * h * 4, 1);
    if (!w32_gdi[i].pixels) return (void*)0;
    if (bits) {
        const w32_u32* src = (const w32_u32*)bits;
        for (int p = 0; p < w * h; ++p)
            w32_gdi[i].pixels[p] = src[p] | 0xFF000000u;
    }
    return w32_gdi_handle(W32_GDI_BITMAP, i);
}
static W32_API void* w32_CreateCompatibleBitmap(void* hdc, int w, int h) {
    (void)hdc;
    return w32_CreateBitmap(w, h, 1, 32, (const void*)0);
}
static W32_API void* w32_CreateCompatibleDC(void* hdc) {
    (void)hdc;
    struct W32DC* dc = w32_dc_new(-1);
    if (!dc) return (void*)0;
    // Default 1x1 bitmap, like Windows.
    void* bmp = w32_CreateBitmap(1, 1, 1, 32, (const void*)0);
    dc->bitmap = w32_gdi_index(bmp, W32_GDI_BITMAP);
    return w32_dc_handle(dc);
}
static W32_API int w32_DeleteDC(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    dc->used = 0;
    return 1;
}
static W32_API int w32_DeleteObject(void* obj) {
    unsigned long v = (unsigned long)obj;
    int kind = (int)(v >> 16);
    int index = (int)(v & 0xFFFF) - 1;
    if (index < 0 || index >= W32_MAX_GDI || !w32_gdi[index].used ||
        w32_gdi[index].kind != kind) {
        return 0;
    }
    if (w32_gdi[index].stock) return 1;
    w32_gdi[index].used = 0;
    w32_gdi[index].pixels = (w32_u32*)0;
    return 1;
}
static W32_API void* w32_GetStockObject(int index) {
    // Stock objects are created once and marked stock.
    static int stock_indices[24];
    static int stock_ready;
    if (!stock_ready) {
        for (int i = 0; i < 24; ++i) stock_indices[i] = -1;
        stock_ready = 1;
    }
    if (index < 0 || index >= 24) return (void*)0;
    if (stock_indices[index] >= 0) {
        int kind = w32_gdi[stock_indices[index]].kind;
        return w32_gdi_handle(kind, stock_indices[index]);
    }
    int kind = W32_GDI_BRUSH;
    w32_u32 color = 0x00FFFFFF;
    int height = 15;
    switch (index) {
    case 0: color = 0x00FFFFFF; break; // WHITE_BRUSH
    case 1: color = 0x00C0C0C0; break; // LTGRAY_BRUSH
    case 2: color = 0x00808080; break; // GRAY_BRUSH
    case 3: color = 0x00404040; break; // DKGRAY_BRUSH
    case 4: color = 0x00000000; break; // BLACK_BRUSH
    case 5: color = 0x00FFFFFF; break; // NULL_BRUSH (drawn white)
    case 6: kind = W32_GDI_PEN; color = 0x00FFFFFF; break; // WHITE_PEN
    case 7: kind = W32_GDI_PEN; color = 0x00000000; break; // BLACK_PEN
    case 8: kind = W32_GDI_PEN; color = 0x00000000; break; // NULL_PEN
    case 10: case 11: case 12: case 13: case 17: // fonts
        kind = W32_GDI_FONT;
        height = index == 17 ? 15 : 13;
        break;
    case 18: color = 0x00F0F0F0; break; // DC_BRUSH
    case 19: kind = W32_GDI_PEN; color = 0x00000000; break; // DC_PEN
    default: color = 0x00FFFFFF; break;
    }
    int i = w32_gdi_new(kind);
    if (i < 0) return (void*)0;
    w32_gdi[i].color = color;
    w32_gdi[i].height = height;
    w32_gdi[i].width = 1;
    w32_gdi[i].stock = 1;
    stock_indices[index] = i;
    return w32_gdi_handle(kind, i);
}
static W32_API void* w32_SelectObject(void* hdc, void* obj) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return (void*)0;
    unsigned long v = (unsigned long)obj;
    int kind = (int)(v >> 16);
    int index = (int)(v & 0xFFFF) - 1;
    if (index < 0 || index >= W32_MAX_GDI || !w32_gdi[index].used)
        return (void*)0;
    int old = -1;
    switch (kind) {
    case W32_GDI_BRUSH: old = dc->brush; dc->brush = index; break;
    case W32_GDI_PEN: old = dc->pen; dc->pen = index; break;
    case W32_GDI_FONT: old = dc->font; dc->font = index; break;
    case W32_GDI_BITMAP: old = dc->bitmap; dc->bitmap = index; break;
    default: return (void*)0;
    }
    if (old < 0) {
        // Return a stock object of the same kind as the previous one.
        return w32_GetStockObject(kind == W32_GDI_BRUSH ? 0
                                  : kind == W32_GDI_PEN ? 7
                                  : kind == W32_GDI_FONT ? 17
                                                         : 0);
    }
    return w32_gdi_handle(kind, old);
}
static W32_API void* w32_GetCurrentObject(void* hdc, w32_u32 type) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return (void*)0;
    // OBJ_PEN=1 OBJ_BRUSH=2 OBJ_FONT=6 OBJ_BITMAP=7
    if (type == 1 && dc->pen >= 0) return w32_gdi_handle(W32_GDI_PEN, dc->pen);
    if (type == 2 && dc->brush >= 0)
        return w32_gdi_handle(W32_GDI_BRUSH, dc->brush);
    if (type == 6 && dc->font >= 0)
        return w32_gdi_handle(W32_GDI_FONT, dc->font);
    if (type == 7 && dc->bitmap >= 0)
        return w32_gdi_handle(W32_GDI_BITMAP, dc->bitmap);
    return (void*)0;
}
static W32_API w32_u32 w32_SetTextColor(void* hdc, w32_u32 color) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0xFFFFFFFFu;
    w32_u32 old = dc->text_color;
    dc->text_color = color;
    return old;
}
static W32_API w32_u32 w32_GetTextColor(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    return dc ? dc->text_color : 0;
}
static W32_API w32_u32 w32_SetBkColor(void* hdc, w32_u32 color) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0xFFFFFFFFu;
    w32_u32 old = dc->bk_color;
    dc->bk_color = color;
    return old;
}
static W32_API int w32_SetBkMode(void* hdc, int mode) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    int old = dc->bk_mode;
    dc->bk_mode = mode;
    return old;
}
static W32_API int w32_TextOutA(void* hdc, int x, int y, const char* text,
                                int length) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !text) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    int fh = w32_dc_font_height(dc);
    if (dc->bk_mode == 2) {
        int tw = w32_text_width_scaled(text, length, fh);
        w32_fill_rect(&c, x, y, tw, fh, w32_colorref(dc->bk_color));
    }
    {
        int bold = 0, italic = 0, underline = 0;
        if (dc->font >= 0) {
            bold = w32_gdi[dc->font].style >= 600;
            italic = w32_gdi[dc->font].italic;
            underline = w32_gdi[dc->font].underline;
        }
        w32_draw_text_ex(&c, x, y, text, length,
                         w32_colorref(dc->text_color), fh, bold, italic,
                         underline);
    }
    dc->cur_x = x + w32_text_width_scaled(text, length, fh);
    dc->cur_y = y;
    return 1;
}
static W32_API int w32_TextOutW(void* hdc, int x, int y,
                                const unsigned short* text, int length) {
    // UTF-16 to UTF-8 so kana/fullwidth glyphs render instead
    // of '?'. w32_copy_wstr needs a NUL-terminated source, so
    // copy the requested span first.
    unsigned short wide[256];
    char buf[768];
    if (!text) return 0;
    if (length < 0) length = w32_wstrlen(text);
    if (length > 255) length = 255;
    for (int i = 0; i < length; ++i) wide[i] = text[i];
    wide[length] = 0;
    w32_copy_wstr(buf, (int)sizeof(buf), wide);
    return w32_TextOutA(hdc, x, y, buf, -1);
}
static W32_API int w32_ExtTextOutA(void* hdc, int x, int y, w32_u32 options,
                                   const void* rect, const char* text,
                                   w32_u32 length, const int* dx) {
    (void)options; (void)rect; (void)dx;
    return w32_TextOutA(hdc, x, y, text, (int)length);
}
struct W32Size { int cx, cy; };
static W32_API int w32_GetTextExtentPoint32A(void* hdc, const char* text,
                                             int length,
                                             struct W32Size* size) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!size || !text) return 0;
    int fh = dc ? w32_dc_font_height(dc) : 15;
    size->cx = w32_text_width_scaled(text, length, fh);
    size->cy = fh;
    return 1;
}
static W32_API int w32_GetTextExtentPoint32W(
    void* hdc, const unsigned short* text, int length,
    struct W32Size* size) {
    unsigned short wide[256];
    char buf[768];
    if (!text || !size) return 0;
    if (length < 0) length = w32_wstrlen(text);
    if (length > 255) length = 255;
    for (int i = 0; i < length; ++i) wide[i] = text[i];
    wide[length] = 0;
    w32_copy_wstr(buf, (int)sizeof(buf), wide);
    return w32_GetTextExtentPoint32A(hdc, buf, -1, size);
}
static W32_API int w32_Rectangle(void* hdc, int left, int top, int right,
                                 int bottom) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    w32_fill_rect(&c, left, top, right - left, bottom - top,
                  w32_dc_brush_color(dc));
    int pw = w32_dc_pen_width(dc);
    for (int i = 0; i < pw; ++i)
        w32_frame_rect(&c, left + i, top + i, right - left - i * 2,
                       bottom - top - i * 2, w32_dc_pen_color(dc));
    return 1;
}
static W32_API int w32_Ellipse(void* hdc, int left, int top, int right,
                               int bottom) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    w32_ellipse(&c, left, top, right - left, bottom - top,
                w32_dc_brush_color(dc), w32_dc_pen_color(dc), 1);
    return 1;
}
static W32_API int w32_RoundRect(void* hdc, int left, int top, int right,
                                 int bottom, int ew, int eh) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    int radius = (ew < eh ? ew : eh) / 2;
    w32_rounded_fill(&c, left, top, right - left, bottom - top, radius,
                     w32_dc_brush_color(dc));
    w32_rounded_border(&c, left, top, right - left, bottom - top, radius,
                       w32_dc_pen_color(dc));
    return 1;
}
struct W32Point { int x, y; };
static W32_API int w32_MoveToEx(void* hdc, int x, int y,
                                struct W32Point* old) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    if (old) {
        old->x = dc->cur_x;
        old->y = dc->cur_y;
    }
    dc->cur_x = x;
    dc->cur_y = y;
    return 1;
}
static W32_API int w32_LineTo(void* hdc, int x, int y) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    w32_line(&c, dc->cur_x, dc->cur_y, x, y, w32_dc_pen_color(dc),
             w32_dc_pen_width(dc));
    dc->cur_x = x;
    dc->cur_y = y;
    return 1;
}
static W32_API int w32_Polygon(void* hdc, const struct W32Point* points,
                               int count) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !points || count < 2) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    // Scanline fill (even-odd), then outline.
    int min_y = points[0].y, max_y = points[0].y;
    for (int i = 1; i < count; ++i) {
        if (points[i].y < min_y) min_y = points[i].y;
        if (points[i].y > max_y) max_y = points[i].y;
    }
    for (int y = min_y; y <= max_y; ++y) {
        int nodes[64];
        int node_count = 0;
        for (int i = 0, j = count - 1; i < count; j = i++) {
            int yi = points[i].y, yj = points[j].y;
            if ((yi <= y && yj > y) || (yj <= y && yi > y)) {
                int x = points[i].x +
                        (y - yi) * (points[j].x - points[i].x) / (yj - yi);
                if (node_count < 64) nodes[node_count++] = x;
            }
        }
        for (int i = 0; i < node_count; ++i)
            for (int j = i + 1; j < node_count; ++j)
                if (nodes[j] < nodes[i]) {
                    int t = nodes[i];
                    nodes[i] = nodes[j];
                    nodes[j] = t;
                }
        for (int i = 0; i + 1 < node_count; i += 2)
            w32_fill_rect(&c, nodes[i], y, nodes[i + 1] - nodes[i] + 1, 1,
                          w32_dc_brush_color(dc));
    }
    for (int i = 0; i < count; ++i) {
        int j = (i + 1) % count;
        w32_line(&c, points[i].x, points[i].y, points[j].x, points[j].y,
                 w32_dc_pen_color(dc), w32_dc_pen_width(dc));
    }
    return 1;
}
static W32_API int w32_Polyline(void* hdc, const struct W32Point* points,
                                int count) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !points || count < 2) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    for (int i = 0; i + 1 < count; ++i)
        w32_line(&c, points[i].x, points[i].y, points[i + 1].x,
                 points[i + 1].y, w32_dc_pen_color(dc),
                 w32_dc_pen_width(dc));
    return 1;
}
static W32_API int w32_PatBlt(void* hdc, int x, int y, int w, int h,
                              w32_u32 rop) {
    (void)rop;
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    w32_fill_rect(&c, x, y, w, h, w32_dc_brush_color(dc));
    return 1;
}
static W32_API int w32_BitBlt(void* dst_dc, int dx, int dy, int w, int h,
                              void* src_dc, int sx, int sy, w32_u32 rop) {
    (void)rop;
    struct W32DC* dst = w32_dc_of(dst_dc);
    struct W32DC* src = w32_dc_of(src_dc);
    if (!dst || !src) return 0;
    struct W32Canvas dc_canvas, sc_canvas;
    if (!w32_dc_canvas(dst, &dc_canvas)) return 0;
    if (!w32_dc_canvas(src, &sc_canvas)) return 0;
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            int px = sx + i + sc_canvas.origin_x;
            int py = sy + j + sc_canvas.origin_y;
            if (px < 0 || py < 0 || px >= sc_canvas.width ||
                py >= sc_canvas.height) {
                continue;
            }
            w32_u32 pixel = sc_canvas.pixels[py * sc_canvas.stride + px];
            w32_canvas_put(&dc_canvas, dx + i, dy + j,
                           pixel | 0xFF000000u);
        }
    }
    return 1;
}
static W32_API int w32_StretchBlt(void* dst_dc, int dx, int dy, int dw,
                                  int dh, void* src_dc, int sx, int sy,
                                  int sw, int sh, w32_u32 rop) {
    (void)rop;
    struct W32DC* dst = w32_dc_of(dst_dc);
    struct W32DC* src = w32_dc_of(src_dc);
    if (!dst || !src || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return 0;
    struct W32Canvas dc_canvas, sc_canvas;
    if (!w32_dc_canvas(dst, &dc_canvas)) return 0;
    if (!w32_dc_canvas(src, &sc_canvas)) return 0;
    for (int j = 0; j < dh; ++j) {
        for (int i = 0; i < dw; ++i) {
            int px = sx + i * sw / dw + sc_canvas.origin_x;
            int py = sy + j * sh / dh + sc_canvas.origin_y;
            if (px < 0 || py < 0 || px >= sc_canvas.width ||
                py >= sc_canvas.height) {
                continue;
            }
            w32_u32 pixel = sc_canvas.pixels[py * sc_canvas.stride + px];
            w32_canvas_put(&dc_canvas, dx + i, dy + j,
                           pixel | 0xFF000000u);
        }
    }
    return 1;
}
// AlphaBlend / GdiAlphaBlend: BLENDFUNCTION travels by value in one
// register (BlendOp, BlendFlags, SourceConstantAlpha, AlphaFormat).
// AC_SRC_ALPHA (1) uses per-pixel alpha; otherwise the constant.
static W32_API int w32_AlphaBlend(void* dst_dc, int dx, int dy,
                                  int dw, int dh, void* src_dc,
                                  int sx, int sy, int sw, int sh,
                                  w32_u32 blend) {
    struct W32DC* dst = w32_dc_of(dst_dc);
    struct W32DC* src = w32_dc_of(src_dc);
    if (!dst || !src || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0)
        return 0;
    struct W32Canvas dc_canvas, sc_canvas;
    if (!w32_dc_canvas(dst, &dc_canvas)) return 0;
    if (!w32_dc_canvas(src, &sc_canvas)) return 0;
    int constant_alpha = (int)((blend >> 16) & 0xFF);
    int per_pixel = (int)((blend >> 24) & 0xFF) == 1;
    for (int j = 0; j < dh; ++j) {
        for (int i = 0; i < dw; ++i) {
            int px = sx + i * sw / dw + sc_canvas.origin_x;
            int py = sy + j * sh / dh + sc_canvas.origin_y;
            if (px < 0 || py < 0 || px >= sc_canvas.width ||
                py >= sc_canvas.height)
                continue;
            w32_u32 s = sc_canvas.pixels[py * sc_canvas.stride + px];
            int a = per_pixel ? (int)(s >> 24) : constant_alpha;
            if (per_pixel)
                a = a * constant_alpha / 255;
            int tx = dx + i + dc_canvas.origin_x;
            int ty = dy + j + dc_canvas.origin_y;
            if (tx < 0 || ty < 0 || tx >= dc_canvas.width ||
                ty >= dc_canvas.height)
                continue;
            w32_u32 d = dc_canvas.pixels[ty * dc_canvas.stride + tx];
            w32_u32 out = 0xFF000000u;
            for (int shift = 0; shift < 24; shift += 8) {
                int sv = (int)((s >> shift) & 0xFF);
                int dv = (int)((d >> shift) & 0xFF);
                int v = (sv * a + dv * (255 - a)) / 255;
                out |= (w32_u32)v << shift;
            }
            w32_canvas_put(&dc_canvas, dx + i, dy + j, out);
        }
    }
    return 1;
}
// GradientFill / GdiGradientFill: TRIVERTEX {LONG x, y; COLOR16
// Red, Green, Blue, Alpha} with GRADIENT_RECT (mode 0/1) or
// GRADIENT_TRIANGLE (mode 2) meshes.
struct W32TriVertex {
    int x, y;
    unsigned short red, green, blue, alpha;
};
static W32_API int w32_GradientFill(void* hdc, struct W32TriVertex* vertex,
                                    w32_u32 vertex_count, void* mesh,
                                    w32_u32 mesh_count, w32_u32 mode) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !vertex || !mesh) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    const w32_u32* indices = (const w32_u32*)mesh;
    for (w32_u32 m = 0; m < mesh_count; ++m) {
        if (mode == 2) { // triangle: barycentric over bounding box
            w32_u32 ia = indices[m * 3], ib = indices[m * 3 + 1],
                    ic = indices[m * 3 + 2];
            if (ia >= vertex_count || ib >= vertex_count ||
                ic >= vertex_count)
                return 0;
            struct W32TriVertex a = vertex[ia], b = vertex[ib],
                                d = vertex[ic];
            int min_x = a.x, max_x = a.x, min_y = a.y, max_y = a.y;
            if (b.x < min_x) min_x = b.x;
            if (d.x < min_x) min_x = d.x;
            if (b.x > max_x) max_x = b.x;
            if (d.x > max_x) max_x = d.x;
            if (b.y < min_y) min_y = b.y;
            if (d.y < min_y) min_y = d.y;
            if (b.y > max_y) max_y = b.y;
            if (d.y > max_y) max_y = d.y;
            long area = (long)(b.x - a.x) * (d.y - a.y) -
                        (long)(d.x - a.x) * (b.y - a.y);
            if (area == 0) continue;
            for (int y = min_y; y <= max_y; ++y) {
                for (int x = min_x; x <= max_x; ++x) {
                    long w0 = (long)(b.x - x) * (d.y - y) -
                              (long)(d.x - x) * (b.y - y);
                    long w1 = (long)(d.x - x) * (a.y - y) -
                              (long)(a.x - x) * (d.y - y);
                    long w2 = area - w0 - w1;
                    if ((area > 0 && (w0 < 0 || w1 < 0 || w2 < 0)) ||
                        (area < 0 && (w0 > 0 || w1 > 0 || w2 > 0)))
                        continue;
                    int r = (int)((w0 * (a.red >> 8) +
                                   w1 * (b.red >> 8) +
                                   w2 * (d.red >> 8)) / area);
                    int g = (int)((w0 * (a.green >> 8) +
                                   w1 * (b.green >> 8) +
                                   w2 * (d.green >> 8)) / area);
                    int bl = (int)((w0 * (a.blue >> 8) +
                                    w1 * (b.blue >> 8) +
                                    w2 * (d.blue >> 8)) / area);
                    w32_canvas_put(&c, x, y,
                                   0xFF000000u | ((w32_u32)r << 16) |
                                       ((w32_u32)g << 8) | (w32_u32)bl);
                }
            }
        } else { // rect: horizontal (0) or vertical (1) gradient
            w32_u32 ia = indices[m * 2], ib = indices[m * 2 + 1];
            if (ia >= vertex_count || ib >= vertex_count) return 0;
            struct W32TriVertex a = vertex[ia], b = vertex[ib];
            int span = mode == 1 ? b.y - a.y : b.x - a.x;
            if (span <= 0) span = 1;
            for (int y = a.y; y < b.y; ++y) {
                for (int x = a.x; x < b.x; ++x) {
                    int t = mode == 1 ? y - a.y : x - a.x;
                    int r = ((a.red >> 8) * (span - t) +
                             (b.red >> 8) * t) / span;
                    int g = ((a.green >> 8) * (span - t) +
                             (b.green >> 8) * t) / span;
                    int bl = ((a.blue >> 8) * (span - t) +
                              (b.blue >> 8) * t) / span;
                    w32_canvas_put(&c, x, y,
                                   0xFF000000u | ((w32_u32)r << 16) |
                                       ((w32_u32)g << 8) | (w32_u32)bl);
                }
            }
        }
    }
    return 1;
}
static W32_API w32_u32 w32_SetPixel(void* hdc, int x, int y, w32_u32 color) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0xFFFFFFFFu;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0xFFFFFFFFu;
    w32_canvas_put(&c, x, y, w32_colorref(color));
    return color;
}
static W32_API w32_u32 w32_GetPixel(void* hdc, int x, int y) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0xFFFFFFFFu;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0xFFFFFFFFu;
    int px = x + c.origin_x, py = y + c.origin_y;
    if (px < 0 || py < 0 || px >= c.width || py >= c.height)
        return 0xFFFFFFFFu;
    w32_u32 p = c.pixels[py * c.stride + px];
    return ((p & 0xFF) << 16) | (p & 0xFF00) | ((p >> 16) & 0xFF);
}
static W32_API int w32_GetDeviceCaps(void* hdc, int index) {
    (void)hdc;
    switch (index) {
    case 8: return (int)w32_frame.width;   // HORZRES
    case 10: return (int)w32_frame.height; // VERTRES
    case 12: return 32;                    // BITSPIXEL
    case 14: return 1;                     // PLANES
    case 88: return 96;                    // LOGPIXELSX
    case 90: return 96;                    // LOGPIXELSY
    case 4: return 320;                    // HORZSIZE mm
    case 6: return 240;                    // VERTSIZE mm
    default: return 0;
    }
}
struct W32BitmapInfoHeader {
    w32_u32 size;
    int width, height;
    unsigned short planes, bit_count;
    w32_u32 compression, size_image;
    int x_pels, y_pels;
    w32_u32 clr_used, clr_important;
};
static W32_API int w32_StretchDIBits(void* hdc, int dx, int dy, int dw,
                                     int dh, int sx, int sy, int sw, int sh,
                                     const void* bits,
                                     const struct W32BitmapInfoHeader* info,
                                     w32_u32 usage, w32_u32 rop) {
    (void)sx; (void)sy; (void)usage; (void)rop;
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !bits || !info) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    int src_w = info->width;
    int src_h = info->height < 0 ? -info->height : info->height;
    int top_down = info->height < 0;
    int bpp = info->bit_count;
    if (src_w <= 0 || src_h <= 0) return 0;
    const unsigned char* src = (const unsigned char*)bits;
    int row_bytes = ((src_w * bpp + 31) / 32) * 4;
    for (int j = 0; j < dh; ++j) {
        int src_y = sh > 0 ? j * sh / dh : j;
        int row = top_down ? src_y : (src_h - 1 - src_y);
        if (row < 0 || row >= src_h) continue;
        for (int i = 0; i < dw; ++i) {
            int src_x = sw > 0 ? i * sw / dw : i;
            if (src_x < 0 || src_x >= src_w) continue;
            const unsigned char* p = src + row * row_bytes;
            w32_u32 color;
            if (bpp == 32) {
                p += src_x * 4;
                color = w32_rgb(p[2], p[1], p[0]);
            } else if (bpp == 24) {
                p += src_x * 3;
                color = w32_rgb(p[2], p[1], p[0]);
            } else if (bpp == 8) {
                int v = p[src_x];
                color = w32_rgb(v, v, v);
            } else {
                continue;
            }
            w32_canvas_put(&c, dx + i, dy + j, color);
        }
    }
    return dh;
}
static W32_API int w32_SetDIBitsToDevice(void* hdc, int dx, int dy, w32_u32 w,
                                         w32_u32 h, int sx, int sy,
                                         w32_u32 start_scan, w32_u32 scan_lines,
                                         const void* bits,
                                         const struct W32BitmapInfoHeader* info,
                                         w32_u32 usage) {
    (void)start_scan;
    return w32_StretchDIBits(hdc, dx, dy, (int)w, (int)h, sx, sy, (int)w,
                             (int)h, bits, info, usage, 0);
    (void)scan_lines;
}
static W32_API int w32_GetObjectA(void* obj, int size, void* buffer) {
    unsigned long v = (unsigned long)obj;
    int kind = (int)(v >> 16);
    int index = (int)(v & 0xFFFF) - 1;
    if (index < 0 || index >= W32_MAX_GDI || !w32_gdi[index].used) return 0;
    if (!buffer) return 32;
    unsigned char* out = (unsigned char*)buffer;
    for (int i = 0; i < size && i < 64; ++i) out[i] = 0;
    if (kind == W32_GDI_BITMAP && size >= 24) {
        int* fields = (int*)buffer;
        fields[0] = 0; // bmType
        fields[1] = w32_gdi[index].width;
        fields[2] = w32_gdi[index].height;
        fields[3] = w32_gdi[index].width * 4;
        ((unsigned short*)buffer)[8] = 1;
        ((unsigned short*)buffer)[9] = 32;
        return 24;
    }
    if (kind == W32_GDI_BRUSH && size >= 16) {
        int* fields = (int*)buffer;
        fields[0] = 0; // BS_SOLID
        fields[1] = (int)w32_gdi[index].color;
        return 16;
    }
    if (kind == W32_GDI_PEN && size >= 16) {
        int* fields = (int*)buffer;
        fields[0] = w32_gdi[index].style;
        fields[1] = w32_gdi[index].width;
        fields[3] = (int)w32_gdi[index].color;
        return 16;
    }
    return size < 32 ? size : 32;
}
static W32_API int w32_SaveDC(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    dc->saved_text_color_stack[0] = (int)dc->text_color;
    return 1;
}
static W32_API int w32_RestoreDC(void* hdc, int saved) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    (void)saved;
    dc->text_color = (w32_u32)dc->saved_text_color_stack[0];
    return 1;
}
static W32_API void* w32_CreateRectRgn(int left, int top, int right,
                                       int bottom) {
    int i = w32_gdi_new(W32_GDI_REGION);
    if (i < 0) return (void*)0;
    w32_gdi[i].x = left;
    w32_gdi[i].y = top;
    w32_gdi[i].width = right - left;
    w32_gdi[i].height = bottom - top;
    w32_gdi[i].shape = 0;
    return w32_gdi_handle(W32_GDI_REGION, i);
}
static W32_API int w32_SelectClipRgn(void* hdc, void* region) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0; // ERROR
    if (!region) {
        dc->clip_x0 = -10000;
        dc->clip_y0 = -10000;
        dc->clip_x1 = 10000;
        dc->clip_y1 = 10000;
        return 1; // SIMPLEREGION
    }
    int i = w32_gdi_index(region, W32_GDI_REGION);
    if (i < 0) return 0;
    // Elliptical regions clip by their bounding box in the canvas;
    // PtInRegion still tests the ellipse itself.
    dc->clip_x0 = w32_gdi[i].x;
    dc->clip_y0 = w32_gdi[i].y;
    dc->clip_x1 = w32_gdi[i].x + w32_gdi[i].width;
    dc->clip_y1 = w32_gdi[i].y + w32_gdi[i].height;
    return 1; // SIMPLEREGION
}
struct W32TextMetricA {
    int height, ascent, descent, internal_leading, external_leading;
    int ave_char_width, max_char_width, weight, overhang;
    int digitized_aspect_x, digitized_aspect_y;
    unsigned char first_char, last_char, default_char, break_char;
    unsigned char italic, underlined, struck_out, pitch_and_family;
    unsigned char char_set;
};
static W32_API int w32_GetTextMetricsA(void* hdc,
                                       struct W32TextMetricA* tm) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!tm) return 0;
    int fh = dc ? w32_dc_font_height(dc) : 15;
    unsigned char* p = (unsigned char*)tm;
    for (unsigned int i = 0; i < sizeof(*tm); ++i) p[i] = 0;
    tm->height = fh;
    tm->ascent = fh * 4 / 5;
    tm->descent = fh - tm->ascent;
    tm->internal_leading = fh / 8;
    tm->external_leading = 2;
    // Measured from the baked glyphs at this scale, so layout
    // code that trusts TEXTMETRIC agrees with what is drawn.
    tm->ave_char_width = w32_text_width_scaled("abcdefghijklmnopqrstuvwxyz"
                                               "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
                                               52, fh) / 52;
    tm->max_char_width = w32_char_advance_scaled(0x3042, fh);
    tm->weight = dc && dc->font >= 0 && w32_gdi[dc->font].style > 0
                     ? w32_gdi[dc->font].style
                     : 400;
    tm->italic = dc && dc->font >= 0 ? w32_gdi[dc->font].italic : 0;
    tm->underlined =
        dc && dc->font >= 0 ? w32_gdi[dc->font].underline : 0;
    tm->struck_out =
        dc && dc->font >= 0 ? w32_gdi[dc->font].strikeout : 0;
    tm->first_char = 32;
    tm->last_char = 126;
    tm->default_char = '?';
    tm->break_char = ' ';
    return 1;
}
