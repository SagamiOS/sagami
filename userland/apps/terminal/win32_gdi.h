#pragma once
// Win32 runtime: heap, GDI objects and drawing calls.
//
// Handles are small integers encoding (kind, index). DCs draw either
// into the client frame (window DCs, origin at the client area) or
// into a compatible bitmap selected into a memory DC.

// Address layout inside the 256 MiB user window (0x40000000-
// 0x50000000): terminal ELF at 0x40000000, window frame at
// 0x44000000, PE image 0x45000000-0x49000000 (64 MiB), this heap
// 0x49000000-0x4D000000 (64 MiB), program-file buffer
// 0x4D000000-0x50000000 (48 MiB, win32_command.h). A GPUI-class
// program's image and working set do not fit the old 32/16 MiB
// split; the heap is a bump allocator, so its size is also the
// total allocation budget for one program run.
// Bounded paint-API trace: which drawing calls a real program's
// WM_PAINT makes, with the caller's RVA in the PE image. This is
// how the Start/clock/task-list paint paths are identified.
static int w32_paint_trace_count;
static void w32_paint_trace(const char* api, int x, int y, int w,
                            int h, unsigned int extra,
                            const void* caller) {
    if (w32_paint_trace_count >= 300) return;
    ++w32_paint_trace_count;
    print("win32 trace: paint ");
    print(api);
    print(" rect=");
    // small signed printer (trace helpers live in win32_api.h)
    int vals[4] = {x, y, w, h};
    for (int i = 0; i < 4; ++i) {
        if (i == 1) print(",");
        if (i == 2) print(" ");
        if (i == 3) print("x");
        int v = vals[i];
        if (v < 0) { print("-"); v = -v; }
        print_uint((unsigned int)v);
    }
    print(" extra=0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        int d = (int)((extra >> shift) & 0xF);
        char c = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        printn(&c, 1);
    }
    unsigned long rva = (unsigned long)caller -
                        (unsigned long)w32_image_base;
    print(" caller_rva=0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        int d = (int)((rva >> shift) & 0xF);
        char c = (char)(d < 10 ? '0' + d : 'a' + d - 10);
        printn(&c, 1);
    }
    print("\n");
}
#define W32_PAINT_TRACE(api, x, y, w, h, extra) \
    w32_paint_trace(api, x, y, w, h, (unsigned int)(extra), \
                    __builtin_return_address(0))
#define W32_HEAP_ADDRESS ((void*)0x49000000u)
#define W32_HEAP_SIZE (64 * 1024 * 1024)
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
    W32_GDI_PALETTE,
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
    int hatch;        // brush: -1 solid, else HS_* hatch style
};
#define W32_MAX_GDI 1024
static struct W32GdiObject w32_gdi[W32_MAX_GDI];

struct W32DC {
    int used;
    int window_index; // -1 = memory DC
    int origin_x, origin_y; // frame coords of logical (0,0)
    int base_origin_x, base_origin_y; // origin before org offsets
    int viewport_org_x, viewport_org_y; // SetViewportOrgEx
    int window_org_x, window_org_y;     // SetWindowOrgEx
    int brush_org_x, brush_org_y;       // SetBrushOrgEx (hatch phase)
    int graphics_mode; // GM_COMPATIBLE=1, GM_ADVANCED=2
    float world[6];    // XFORM eM11,eM12,eM21,eM22,eDx,eDy
    int arc_direction; // AD_COUNTERCLOCKWISE=1, AD_CLOCKWISE=2
    int poly_fill_mode; // ALTERNATE=1, WINDING=2
    int text_char_extra; // SetTextCharacterExtra (px per char)
    w32_u32 text_color;
    w32_u32 bk_color;
    int bk_mode; // 1 transparent, 2 opaque
    int brush, pen, font, bitmap; // gdi indices or -1
    int default_bitmap; // DC-owned 1x1, freed by DeleteDC
    int palette; // selected palette gdi index or -1
    int cur_x, cur_y;
    int clip_x0, clip_y0, clip_x1, clip_y1; // logical coords
    int saved_text_color_stack[4];
    struct W32DC* saved_state[4]; // SaveDC snapshots (heap)
};
#define W32_MAX_DC 64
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
            o->hatch = -1;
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
            dc->default_bitmap = -1;
            dc->palette = -1;
            dc->cur_x = 0;
            dc->cur_y = 0;
            dc->viewport_org_x = dc->viewport_org_y = 0;
            dc->window_org_x = dc->window_org_y = 0;
            dc->brush_org_x = dc->brush_org_y = 0;
            dc->graphics_mode = 1; // GM_COMPATIBLE
            dc->world[0] = 1.0f; dc->world[1] = 0.0f;
            dc->world[2] = 0.0f; dc->world[3] = 1.0f;
            dc->world[4] = 0.0f; dc->world[5] = 0.0f;
            dc->arc_direction = 1; // AD_COUNTERCLOCKWISE
            dc->poly_fill_mode = 1; // ALTERNATE
            dc->text_char_extra = 0;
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
            dc->base_origin_x = dc->origin_x;
            dc->base_origin_y = dc->origin_y;
            return dc;
        }
    }
    return (struct W32DC*)0;
}

// Effective device origin of logical (0,0): the DC base origin
// shifted by viewport org, minus window org, plus the world
// transform translation in GM_ADVANCED. (World scale/rotation
// are stored and reported but not applied to rasterisation yet.)
static void w32_dc_effective_origin(struct W32DC* dc, int* ox,
                                    int* oy) {
    *ox = dc->origin_x + dc->viewport_org_x - dc->window_org_x;
    *oy = dc->origin_y + dc->viewport_org_y - dc->window_org_y;
    if (dc->graphics_mode == 2) {
        *ox += (int)dc->world[4];
        *oy += (int)dc->world[5];
    }
}

// Canvas for a DC: window DCs draw into the frame, memory DCs into
// their selected bitmap.
static int w32_dc_canvas(struct W32DC* dc, struct W32Canvas* c) {
    int eff_x, eff_y;
    w32_dc_effective_origin(dc, &eff_x, &eff_y);
    if (dc->window_index >= 0) {
        if (!w32_frame_open) return 0;
        *c = w32_frame_canvas();
        // When rendering into a window surface the canvas origin
        // is the window-local shift; DC origins and clips are in
        // frame coordinates and must be shifted by the same
        // amount. On the direct path the shift is zero.
        int shift_x = c->origin_x, shift_y = c->origin_y;
        c->origin_x = eff_x + shift_x;
        c->origin_y = eff_y + shift_y;
        // Clip to the client area.
        struct W32Window* top = w32_win(w32_top_index);
        if (top) {
            int cw, ch;
            w32_client_size(top, &cw, &ch);
            c->clip_x0 = dc->origin_x + shift_x;
            c->clip_y0 = dc->origin_y + shift_y;
            c->clip_x1 = dc->origin_x + cw + shift_x;
            c->clip_y1 = dc->origin_y + ch + shift_y;
        }
        if (eff_x + dc->clip_x0 + shift_x > c->clip_x0)
            c->clip_x0 = eff_x + dc->clip_x0 + shift_x;
        if (eff_y + dc->clip_y0 + shift_y > c->clip_y0)
            c->clip_y0 = eff_y + dc->clip_y0 + shift_y;
        if (eff_x + dc->clip_x1 + shift_x < c->clip_x1)
            c->clip_x1 = eff_x + dc->clip_x1 + shift_x;
        if (eff_y + dc->clip_y1 + shift_y < c->clip_y1)
            c->clip_y1 = eff_y + dc->clip_y1 + shift_y;
        return 1;
    }
    if (dc->bitmap < 0) return 0;
    struct W32GdiObject* bmp = &w32_gdi[dc->bitmap];
    if (!bmp->pixels) return 0;
    c->pixels = bmp->pixels;
    c->width = bmp->width;
    c->height = bmp->height;
    c->stride = bmp->width;
    c->origin_x = eff_x;
    c->origin_y = eff_y;
    c->clip_x0 = 0;
    c->clip_y0 = 0;
    c->clip_x1 = bmp->width;
    c->clip_y1 = bmp->height;
    if (eff_x + dc->clip_x0 > c->clip_x0)
        c->clip_x0 = eff_x + dc->clip_x0;
    if (eff_y + dc->clip_y0 > c->clip_y0)
        c->clip_y0 = eff_y + dc->clip_y0;
    if (eff_x + dc->clip_x1 < c->clip_x1)
        c->clip_x1 = eff_x + dc->clip_x1;
    if (eff_y + dc->clip_y1 < c->clip_y1)
        c->clip_y1 = eff_y + dc->clip_y1;
    return 1;
}
static w32_u32 w32_dc_brush_color(struct W32DC* dc) {
    if (dc->brush >= 0) return w32_colorref(w32_gdi[dc->brush].color);
    return w32_rgb(255, 255, 255);
}
// Hatch brush pattern (HS_*), 8px period, phase from brush org.
static int w32_hatch_on(int hatch, int x, int y) {
    int px = ((x % 8) + 8) % 8;
    int py = ((y % 8) + 8) % 8;
    switch (hatch) {
    case 0: return py == 0;                    // HS_HORIZONTAL
    case 1: return px == 0;                    // HS_VERTICAL
    case 2: return px == py;                   // HS_FDIAGONAL (\)
    case 3: return px + py == 7;               // HS_BDIAGONAL (/)
    case 4: return px == 0 || py == 0;         // HS_CROSS
    case 5: return px == py || px + py == 7;   // HS_DIAGCROSS
    default: return 1;
    }
}
static int w32_dc_brush_hatch(struct W32DC* dc) {
    if (dc->brush >= 0) return w32_gdi[dc->brush].hatch;
    return -1;
}
// Fill a rect with the selected brush: solid, or hatch lines in
// the brush colour over the background colour (opaque bk mode)
// or untouched pixels (transparent).
static void w32_fill_rect_brush(struct W32DC* dc, struct W32Canvas* c,
                                int x, int y, int w, int h) {
    int hatch = w32_dc_brush_hatch(dc);
    if (hatch < 0) {
        w32_fill_rect(c, x, y, w, h, w32_dc_brush_color(dc));
        return;
    }
    w32_u32 fg = w32_dc_brush_color(dc);
    w32_u32 bg = w32_colorref(dc->bk_color);
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            if (w32_hatch_on(hatch, x + i - dc->brush_org_x,
                             y + j - dc->brush_org_y)) {
                w32_canvas_put(c, x + i, y + j, fg);
            } else if (dc->bk_mode == 2) {
                w32_canvas_put(c, x + i, y + j, bg);
            }
        }
    }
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

static W32_API w32_u32 w32_SetPixel(void* hdc, int x, int y,
                                    w32_u32 color);
static W32_API w32_u32 w32_GetPixel(void* hdc, int x, int y);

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
    dc->default_bitmap = dc->bitmap;
    return w32_dc_handle(dc);
}
static W32_API int w32_DeleteDC(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    // The DC-owned default 1x1 bitmap: SelectObject replaces
    // it and nobody else frees it, so every buffered paint
    // leaked one pool slot (15 per taskbar paint cycle, the
    // 128-slot pool was exhausted within seconds).
    int def = dc->default_bitmap;
    if (def >= 0 && def < W32_MAX_GDI && w32_gdi[def].used &&
        w32_gdi[def].kind == W32_GDI_BITMAP && !w32_gdi[def].stock) {
        w32_gdi[def].used = 0;
        w32_gdi[def].pixels = (w32_u32*)0;
    }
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
    int ok = w32_GetTextExtentPoint32A(hdc, buf, -1, size);
    { static int n; if (n++ < 40) {
        print("win32 trace: GetTextExtent text=");
        print(buf);
        print(" cx="); print_uint((unsigned int)size->cx);
        print(" cy="); print_uint((unsigned int)size->cy);
        print("\n"); } }
    return ok;
}
static W32_API int w32_GetTextExtentExPointA(
    void* hdc, const char* text, int length, int max_width,
    int* fit, int* dx, struct W32Size* size) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!size || !text) return 0;
    if (length < 0) { length = 0; while (text[length]) ++length; }
    int fh = dc ? w32_dc_font_height(dc) : 15;
    int fitted = 0;
    for (int i = 1; i <= length; ++i) {
        int w = w32_text_width_scaled(text, i, fh);
        if (dx) dx[i - 1] = w;
        if (max_width <= 0 || w <= max_width) fitted = i;
    }
    if (fit) *fit = max_width > 0 ? fitted : length;
    size->cx = w32_text_width_scaled(text, length, fh);
    size->cy = fh;
    return 1;
}
static W32_API int w32_GetTextExtentExPointW(
    void* hdc, const unsigned short* text, int length,
    int max_width, int* fit, int* dx, struct W32Size* size) {
    if (!text || !size) return 0;
    if (length < 0) length = w32_wstrlen(text);
    unsigned short wide[512];
    if (length > 511) length = 511;
    for (int i = 0; i < length; ++i) wide[i] = text[i];
    wide[length] = 0;
    char buf[1536];
    w32_copy_wstr(buf, (int)sizeof(buf), wide);
    int narrow_len = 0;
    while (buf[narrow_len]) ++narrow_len;
    return w32_GetTextExtentExPointA(hdc, buf, narrow_len,
                                     max_width, fit, dx, size);
}
static W32_API int w32_Rectangle(void* hdc, int left, int top, int right,
                                 int bottom) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    w32_fill_rect_brush(dc, &c, left, top, right - left,
                        bottom - top);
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
    // Scanline fill honouring SetPolyFillMode: ALTERNATE is
    // even-odd, WINDING fills where the winding number is
    // nonzero. Then the outline.
    int min_y = points[0].y, max_y = points[0].y;
    for (int i = 1; i < count; ++i) {
        if (points[i].y < min_y) min_y = points[i].y;
        if (points[i].y > max_y) max_y = points[i].y;
    }
    for (int y = min_y; y <= max_y; ++y) {
        int nodes[64];
        int dirs[64];
        int node_count = 0;
        for (int i = 0, j = count - 1; i < count; j = i++) {
            int yi = points[i].y, yj = points[j].y;
            if ((yi <= y && yj > y) || (yj <= y && yi > y)) {
                int x = points[i].x +
                        (y - yi) * (points[j].x - points[i].x) / (yj - yi);
                if (node_count < 64) {
                    nodes[node_count] = x;
                    // Edge direction j->i: downward crossing is
                    // +1 winding, upward -1.
                    dirs[node_count] = yi > yj ? 1 : -1;
                    ++node_count;
                }
            }
        }
        for (int i = 0; i < node_count; ++i)
            for (int j = i + 1; j < node_count; ++j)
                if (nodes[j] < nodes[i]) {
                    int t = nodes[i]; nodes[i] = nodes[j]; nodes[j] = t;
                    t = dirs[i]; dirs[i] = dirs[j]; dirs[j] = t;
                }
        if (dc->poly_fill_mode == 2) { // WINDING
            int winding = 0;
            for (int i = 0; i + 1 < node_count; ++i) {
                winding += dirs[i];
                if (winding != 0)
                    w32_fill_rect_brush(dc, &c, nodes[i], y,
                                        nodes[i + 1] - nodes[i] + 1,
                                        1);
            }
        } else { // ALTERNATE
            for (int i = 0; i + 1 < node_count; i += 2)
                w32_fill_rect_brush(dc, &c, nodes[i], y,
                                    nodes[i + 1] - nodes[i] + 1, 1);
        }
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
    if (rop == 0x00F00021u || rop == 0x00A000C9u) // PATCOPY/ROP3
        w32_fill_rect_brush(dc, &c, x, y, w, h);
    else if (rop == 0x00000042u) // BLACKNESS
        w32_fill_rect(&c, x, y, w, h, w32_rgb(0, 0, 0));
    else if (rop == 0x00FF0062u) // WHITENESS
        w32_fill_rect(&c, x, y, w, h, w32_rgb(255, 255, 255));
    else if (rop == 0x005A0049u) { // PATINVERT
        w32_u32 brush = dc->brush >= 0 ? w32_gdi[dc->brush].color
                                       : 0x00FFFFFFu;
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i) {
                w32_u32 cur = w32_GetPixel(hdc, x + i, y + j);
                if (cur != 0xFFFFFFFFu)
                    w32_SetPixel(hdc, x + i, y + j, cur ^ brush);
            }
    } else if (rop == 0x00550009u) { // DSTINVERT: real inversion
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i) {
                w32_u32 cur = w32_GetPixel(hdc, x + i, y + j);
                if (cur != 0xFFFFFFFFu)
                    w32_SetPixel(hdc, x + i, y + j, cur ^ 0x00FFFFFFu);
            }
    } else {
        w32_last_error = 87;
        return 0;
    }
    return 1;
}
// Raster-operation pixel combine for BitBlt/StretchBlt. The
// mask AND/OR two-pass pattern shell code uses for icons needs
// SRCAND/SRCPAINT to be real; treating every ROP as SRCCOPY
// painted the mask itself. Alpha: SRCCOPY keeps source alpha
// (buffered-paint bitmaps carry it), other ops keep the
// destination alpha.
static w32_u32 w32_rop_pixel(w32_u32 rop, w32_u32 src, w32_u32 dst) {
    w32_u32 s = src & 0x00FFFFFFu, d = dst & 0x00FFFFFFu;
    w32_u32 out;
    switch (rop) {
    case 0x00CC0020u:                          // SRCCOPY
        // A fully transparent black source pixel is an untouched
        // composition/cache surface pixel, not opaque black:
        // shell code BitBlts such caches over the taskbar
        // background and expects the background to show through
        // (painting it black made the tray area solid black).
        // GDI-painted opaque black carries alpha 0xFF here.
        // Alpha 0 with colour is a GDI bitmap's reserved byte,
        // not transparency: the Start pearl cache is exactly
        // that shape, and discarding it made the glyph vanish.
        return src == 0 ? dst : (src | 0xFF000000u);
    case 0x008800C6u: out = s & d; break;      // SRCAND
    case 0x00EE0086u: out = s | d; break;      // SRCPAINT
    case 0x00660046u: out = s ^ d; break;      // SRCINVERT
    case 0x00330008u: out = ~s; break;         // NOTSRCCOPY
    case 0x001100A6u: out = ~(s | d); break;   // NOTSRCERASE
    case 0x00440328u: out = s & ~d; break;     // SRCERASE
    case 0x00550009u: out = ~d; break;         // DSTINVERT
    case 0x00000042u: out = 0; break;          // BLACKNESS
    case 0x00FF0062u: out = 0x00FFFFFFu; break;// WHITENESS
    case 0x00C000CAu: out = s; break;          // MERGECOPY (no brush)
    case 0x00BB0226u: out = ~s | d; break;     // MERGEPAINT
    default: return src;
    }
    return (dst & 0xFF000000u) | (out & 0x00FFFFFFu);
}
static W32_API int w32_BitBlt(void* dst_dc, int dx, int dy, int w, int h,
                              void* src_dc, int sx, int sy, w32_u32 rop) {
    W32_PAINT_TRACE("BitBlt", dx, dy, w, h, rop);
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
            int tx = dx + i + dc_canvas.origin_x;
            int ty = dy + j + dc_canvas.origin_y;
            w32_u32 dst_pixel = 0xFF000000u;
            if (tx >= 0 && ty >= 0 && tx < dc_canvas.width &&
                ty < dc_canvas.height)
                dst_pixel =
                    dc_canvas.pixels[ty * dc_canvas.stride + tx];
            w32_canvas_put(&dc_canvas, dx + i, dy + j,
                           w32_rop_pixel(rop, pixel, dst_pixel));
        }
    }
    return 1;
}
static W32_API int w32_StretchBlt(void* dst_dc, int dx, int dy, int dw,
                                  int dh, void* src_dc, int sx, int sy,
                                  int sw, int sh, w32_u32 rop) {
    W32_PAINT_TRACE("StretchBlt", dx, dy, dw, dh, rop);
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
            int tx = dx + i + dc_canvas.origin_x;
            int ty = dy + j + dc_canvas.origin_y;
            w32_u32 dst_pixel = 0xFF000000u;
            if (tx >= 0 && ty >= 0 && tx < dc_canvas.width &&
                ty < dc_canvas.height)
                dst_pixel =
                    dc_canvas.pixels[ty * dc_canvas.stride + tx];
            w32_canvas_put(&dc_canvas, dx + i, dy + j,
                           w32_rop_pixel(rop, pixel, dst_pixel));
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
    W32_PAINT_TRACE("AlphaBlend", dx, dy, dw, dh, blend);
    struct W32DC* dst = w32_dc_of(dst_dc);
    struct W32DC* src = w32_dc_of(src_dc);
    if (!dst || !src || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0)
        return 0;
    struct W32Canvas dc_canvas, sc_canvas;
    if (!w32_dc_canvas(dst, &dc_canvas)) return 0;
    if (!w32_dc_canvas(src, &sc_canvas)) return 0;
    int constant_alpha = (int)((blend >> 16) & 0xFF);
    int per_pixel = (int)((blend >> 24) & 0xFF) == 1;
    if (per_pixel) {
        // A source whose alpha is uniformly 0 is a plain GDI
        // surface (reserved byte), not a fully transparent
        // premultiplied image; treat it as opaque.
        int any_alpha = 0;
        for (int j = 0; j < sh && !any_alpha; ++j)
            for (int i = 0; i < sw; ++i) {
                int px = sx + i + sc_canvas.origin_x;
                int py = sy + j + sc_canvas.origin_y;
                if (px < 0 || py < 0 || px >= sc_canvas.width ||
                    py >= sc_canvas.height)
                    continue;
                w32_u32 v =
                    sc_canvas.pixels[py * sc_canvas.stride + px];
                if (v >> 24) { any_alpha = 1; break; }
                if (v & 0x00FFFFFFu) any_alpha = 2;
            }
        if (any_alpha == 2) per_pixel = 0;
    }
    for (int j = 0; j < dh; ++j) {
        for (int i = 0; i < dw; ++i) {
            int px = sx + i * sw / dw + sc_canvas.origin_x;
            int py = sy + j * sh / dh + sc_canvas.origin_y;
            if (px < 0 || py < 0 || px >= sc_canvas.width ||
                py >= sc_canvas.height)
                continue;
            w32_u32 s = sc_canvas.pixels[py * sc_canvas.stride + px];
            // AC_SRC_ALPHA sources are premultiplied: colour
            // channels already carry the per-pixel alpha, so only
            // the constant alpha scales them. Multiplying colour
            // by the combined alpha again (the old code) darkened
            // every translucent pixel towards black.
            int a = per_pixel ? (int)(s >> 24) : 255;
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
                int src = per_pixel ? sv * constant_alpha / 255
                                    : sv * a / 255;
                int v = src + dv * (255 - a) / 255;
                if (v > 255) v = 255;
                out |= (w32_u32)v << shift;
            }
            w32_canvas_put(&dc_canvas, dx + i, dy + j, out);
        }
    }
    return 1;
}
// TransparentBlt: copy skipping the transparent colour.
// MaskBlt: foreground ROP where the 1bpp mask is 1, background
// ROP where it is 0 (mask DC origin mx,my; a NULL mask means
// plain BitBlt with the foreground ROP).
static W32_API int w32_TransparentBlt(void* dst_dc, int dx, int dy,
                                      int dw, int dh, void* src_dc,
                                      int sx, int sy, int sw, int sh,
                                      w32_u32 transparent) {
    W32_PAINT_TRACE("TransparentBlt", dx, dy, dw, dh, transparent);
    struct W32DC* dst = w32_dc_of(dst_dc);
    struct W32DC* src = w32_dc_of(src_dc);
    if (!dst || !src || dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0)
        return 0;
    struct W32Canvas dc_canvas, sc_canvas;
    if (!w32_dc_canvas(dst, &dc_canvas)) return 0;
    if (!w32_dc_canvas(src, &sc_canvas)) return 0;
    for (int j = 0; j < dh; ++j)
        for (int i = 0; i < dw; ++i) {
            int px = sx + i * sw / dw + sc_canvas.origin_x;
            int py = sy + j * sh / dh + sc_canvas.origin_y;
            if (px < 0 || py < 0 || px >= sc_canvas.width ||
                py >= sc_canvas.height)
                continue;
            w32_u32 pixel =
                sc_canvas.pixels[py * sc_canvas.stride + px];
            if ((pixel & 0x00FFFFFFu) ==
                (transparent & 0x00FFFFFFu))
                continue;
            w32_canvas_put(&dc_canvas, dx + i, dy + j,
                           pixel | 0xFF000000u);
        }
    return 1;
}
static W32_API int w32_MaskBlt(void* dst_dc, int dx, int dy, int w,
                               int h, void* src_dc, int sx, int sy,
                               void* mask_bitmap, int mx, int my,
                               w32_u32 rop) {
    W32_PAINT_TRACE("MaskBlt", dx, dy, w, h, rop);
    w32_u32 fg_rop = rop & 0x00FFFFFFu;
    w32_u32 bg_rop = (rop >> 8) & 0x00FF0000u;
    if (!mask_bitmap)
        return w32_BitBlt(dst_dc, dx, dy, w, h, src_dc, sx, sy,
                          fg_rop);
    struct W32DC* dst = w32_dc_of(dst_dc);
    struct W32DC* src = w32_dc_of(src_dc);
    int mi = w32_gdi_index(mask_bitmap, W32_GDI_BITMAP);
    if (!dst || !src || mi < 0 || !w32_gdi[mi].pixels) return 0;
    struct W32Canvas dc_canvas, sc_canvas;
    if (!w32_dc_canvas(dst, &dc_canvas)) return 0;
    if (!w32_dc_canvas(src, &sc_canvas)) return 0;
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            int px = sx + i + sc_canvas.origin_x;
            int py = sy + j + sc_canvas.origin_y;
            if (px < 0 || py < 0 || px >= sc_canvas.width ||
                py >= sc_canvas.height)
                continue;
            int mxx = mx + i, myy = my + j;
            int mask_on = 1;
            if (mxx >= 0 && myy >= 0 &&
                mxx < w32_gdi[mi].width &&
                myy < w32_gdi[mi].height)
                mask_on = (w32_gdi[mi].pixels[myy * w32_gdi[mi].width +
                                              mxx] &
                           0x00FFFFFFu) != 0;
            int tx = dx + i + dc_canvas.origin_x;
            int ty = dy + j + dc_canvas.origin_y;
            w32_u32 dst_pixel = 0xFF000000u;
            if (tx >= 0 && ty >= 0 && tx < dc_canvas.width &&
                ty < dc_canvas.height)
                dst_pixel =
                    dc_canvas.pixels[ty * dc_canvas.stride + tx];
            w32_u32 src_pixel =
                sc_canvas.pixels[py * sc_canvas.stride + px];
            w32_canvas_put(
                &dc_canvas, dx + i, dy + j,
                w32_rop_pixel(mask_on ? fg_rop : bg_rop, src_pixel,
                              dst_pixel));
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
    W32_PAINT_TRACE("StretchDIBits", dx, dy, dw, dh, rop);
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !bits || !info || dw <= 0 || dh <= 0) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    int src_w = info->width;
    int src_h = info->height < 0 ? -info->height : info->height;
    int top_down = info->height < 0;
    int bpp = info->bit_count;
    if (src_w <= 0 || src_h <= 0) return 0;
    if (sw <= 0) sw = dw;
    if (sh <= 0) sh = dh;
    const unsigned char* src = (const unsigned char*)bits;
    int row_bytes = ((src_w * bpp + 31) / 32) * 4;
    // 8bpp palette follows the header (DIB_RGB_COLORS).
    const unsigned char* palette =
        (const unsigned char*)info + info->size;
    int dib_alpha_opaque = 0;
    if (bpp == 32) {
        // BI_RGB 32bpp: the fourth byte is reserved. When the
        // whole source rect has alpha 0 it is a plain GDI DIB
        // (the Start pearl arrives this way) and must paint
        // opaque; a premultiplied theme DIB has real alpha
        // somewhere and keeps per-pixel blending.
        dib_alpha_opaque = 1;
        int dib_any_rgb = 0;
        for (int j = 0; j < sh; ++j) {
            int src_y = sy + j;
            int row = top_down ? src_y : (src_h - 1 - src_y);
            if (row < 0 || row >= src_h) continue;
            for (int i = 0; i < sw; ++i) {
                int src_x = sx + i;
                if (src_x < 0 || src_x >= src_w) continue;
                const unsigned char* px =
                    src + row * row_bytes + src_x * 4;
                if (px[3]) dib_alpha_opaque = 0;
                if (px[0] || px[1] || px[2]) dib_any_rgb = 1;
            }
        }
        if (!dib_any_rgb) dib_alpha_opaque = 0;
        { static int n; if (n++ < 40) {
            print("win32 trace: StretchDIBits alpha_opaque=");
            print_uint((unsigned int)dib_alpha_opaque);
            print(" any_rgb="); print_uint((unsigned int)dib_any_rgb);
            print(" dstwin="); print_uint((unsigned int)dc->window_index);
            print(" dstbmp="); print_uint((unsigned int)dc->bitmap);
            print(" bits="); print_uint((unsigned int)(unsigned long)bits);
            print(" compression="); print_uint(info->compression);
            print("\n"); } }
    }
    for (int j = 0; j < dh; ++j) {
        int src_y = sy + j * sh / dh;
        int row = top_down ? src_y : (src_h - 1 - src_y);
        if (row < 0 || row >= src_h) continue;
        for (int i = 0; i < dw; ++i) {
            int src_x = sx + i * sw / dw;
            if (src_x < 0 || src_x >= src_w) continue;
            const unsigned char* p = src + row * row_bytes;
            w32_u32 color;
            int alpha = 255;
            if (bpp == 32) {
                p += src_x * 4;
                alpha = dib_alpha_opaque ? 255 : p[3];
                color = ((w32_u32)alpha << 24) |
                        w32_rgb(p[2], p[1], p[0]);
            } else if (bpp == 24) {
                p += src_x * 3;
                color = 0xFF000000u | w32_rgb(p[2], p[1], p[0]);
            } else if (bpp == 8) {
                int v = p[src_x];
                if (usage == 0 && info->size >= 40) {
                    const unsigned char* q = palette + v * 4;
                    color = 0xFF000000u | w32_rgb(q[2], q[1], q[0]);
                } else {
                    color = 0xFF000000u | w32_rgb(v, v, v);
                }
            } else {
                continue;
            }
            int tx = dx + i + c.origin_x;
            int ty = dy + j + c.origin_y;
            w32_u32 dst_pixel = 0xFF000000u;
            if (tx >= 0 && ty >= 0 && tx < c.width && ty < c.height)
                dst_pixel = c.pixels[ty * c.stride + tx];
            if (rop != 0 && rop != 0x00CC0020u) {
                w32_canvas_put(&c, dx + i, dy + j,
                               w32_rop_pixel(rop, color, dst_pixel));
            } else if (alpha == 255) {
                w32_canvas_put(&c, dx + i, dy + j, color);
            } else if (alpha > 0) {
                // 32bpp DIBs from theme/shell code are
                // premultiplied; blend over the destination
                // instead of painting the transparent black.
                // Ignoring alpha here painted the Start button
                // and tray areas solid black.
                w32_u32 out = 0xFF000000u;
                for (int shift = 0; shift < 24; shift += 8) {
                    int sv = (int)((color >> shift) & 0xFF);
                    int dv = (int)((dst_pixel >> shift) & 0xFF);
                    int v = sv + dv * (255 - alpha) / 255;
                    if (v > 255) v = 255;
                    out |= (w32_u32)v << shift;
                }
                w32_canvas_put(&c, dx + i, dy + j, out);
            }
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
    if (!buffer)
        return kind == W32_GDI_FONT ? 60 : 32;
    unsigned char* out = (unsigned char*)buffer;
    for (int i = 0; i < size && i < 128; ++i) out[i] = 0;
    if (kind == W32_GDI_FONT && size >= 28) {
        // LOGFONTA: height/width/.../weight, flags, face[32].
        // A zeroed LOGFONT (height 0, empty face) makes callers
        // that re-create or measure from it size text to 0.
        int* fields = (int*)buffer;
        int fh = w32_gdi[index].height;
        fields[0] = fh > 0 ? -fh : -15; // lfHeight
        fields[1] = 0;                  // lfWidth (auto)
        fields[4] = w32_gdi[index].style > 0
                        ? w32_gdi[index].style : 400; // lfWeight
        out[20] = (unsigned char)w32_gdi[index].italic;
        out[21] = (unsigned char)w32_gdi[index].underline;
        out[22] = (unsigned char)w32_gdi[index].strikeout;
        out[23] = 1;  // lfCharSet DEFAULT_CHARSET
        out[26] = 2;  // lfQuality PROOF_QUALITY-ish
        out[27] = 0;  // lfPitchAndFamily DEFAULT_PITCH
        const char* face = "Segoe UI";
        if (size >= 60) {
            for (int i = 0; face[i] && i < 31; ++i)
                out[28 + i] = (unsigned char)face[i];
            return 60;
        }
        return size;
    }
    if (kind == W32_GDI_BITMAP && size >= 24) {
        // BITMAP (x64): four LONGs, two WORDs, padding, then
        // LPVOID bmBits at offset 24; sizeof is 32. Leaving
        // bmBits zero made callers that tint a DIB in place
        // (Explorer's Start pearl cache) fail before painting.
        int* fields = (int*)buffer;
        fields[0] = 0; // bmType
        fields[1] = w32_gdi[index].width;
        fields[2] = w32_gdi[index].height;
        fields[3] = w32_gdi[index].width * 4;
        ((unsigned short*)buffer)[8] = 1;  // bmPlanes
        ((unsigned short*)buffer)[9] = 32; // bmBitsPixel
        if (size < 32) return size;
        *(void**)((unsigned char*)buffer + 24) =
            (void*)w32_gdi[index].pixels; // bmBits
        if (size >= 72) {
            // DIBSECTION: dsBmih follows the BITMAP.
            int* bih = (int*)((unsigned char*)buffer + 32);
            bih[0] = 40; // biSize
            bih[1] = w32_gdi[index].width;
            bih[2] = w32_gdi[index].x ? w32_gdi[index].height
                                      : -w32_gdi[index].height;
            ((unsigned short*)bih)[6] = 1;  // biPlanes
            ((unsigned short*)bih)[7] = 32; // biBitCount
            bih[4] = 0;                     // biCompression BI_RGB
            bih[5] = w32_gdi[index].width *
                     w32_gdi[index].height * 4; // biSizeImage
            if (size >= 104) return 104;
        }
        return 32;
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
    // Full state snapshot. Saving only the text colour left
    // the selected bitmap/font/brush/clip/origins changed
    // after RestoreDC, so the classic SaveDC -> select
    // offscreen -> draw -> RestoreDC -> BitBlt sequence
    // blitted the wrong surface (the Start glyph cache).
    for (int i = 0; i < 4; ++i) {
        if (dc->saved_state[i]) continue;
        struct W32DC* snap =
            (struct W32DC*)w32_alloc((int)sizeof(*snap), 1);
        if (!snap) return 0;
        *snap = *dc;
        snap->saved_state[0] = snap->saved_state[1] = 0;
        snap->saved_state[2] = snap->saved_state[3] = 0;
        dc->saved_state[i] = snap;
        dc->saved_text_color_stack[i] = (int)dc->text_color;
        return i + 1;
    }
    return 0;
}
static W32_API int w32_RestoreDC(void* hdc, int saved) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    int index = saved > 0 ? saved - 1 : -1;
    if (index < 0) {
        // Negative: pop that many levels from the top.
        int top = -1;
        for (int i = 0; i < 4; ++i)
            if (dc->saved_state[i]) top = i;
        index = top + saved + 1;
    }
    if (index < 0 || index >= 4 || !dc->saved_state[index])
        return 0;
    struct W32DC* snap = dc->saved_state[index];
    struct W32DC* keep[4];
    for (int i = 0; i < 4; ++i) keep[i] = dc->saved_state[i];
    *dc = *snap;
    for (int i = 0; i < 4; ++i)
        dc->saved_state[i] = i < index ? keep[i] : 0;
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

// ---- GDI additions: pen/brush forms, arcs, palette, transforms ---
// These were declared in userland/win32/gdi32.def but had no
// implementation, so a program importing them got the logging
// stub returning 0. Each one below does the real work on the
// same DC/canvas model as the rest of this file.

struct W32LogPen {
    w32_u32 style;
    int width_x, width_y; // POINT lopnWidth (x is the width)
    w32_u32 color;
};
static W32_API void* w32_CreatePenIndirect(const struct W32LogPen* pen) {
    if (!pen) {
        w32_last_error = 87;
        return (void*)0;
    }
    return w32_CreatePen((int)pen->style, pen->width_x, pen->color);
}
static W32_API int w32_GetBkMode(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    return dc->bk_mode;
}
static W32_API void* w32_CreateHatchBrush(int hatch, w32_u32 color) {
    if (hatch < 0 || hatch > 5) {
        w32_last_error = 87;
        return (void*)0;
    }
    int i = w32_gdi_new(W32_GDI_BRUSH);
    if (i < 0) return (void*)0;
    w32_gdi[i].color = color;
    w32_gdi[i].hatch = hatch;
    return w32_gdi_handle(W32_GDI_BRUSH, i);
}

// Angle of a point around a centre, in 1/64 degree units
// counter-clockwise from +x with y down (screen coords), via a
// fixed-point atan2 good to about a degree -- enough to decide
// arc membership per pixel.
static int w32_atan2_deg64(int dy, int dx) {
    if (dx == 0 && dy == 0) return 0;
    int ax = dx < 0 ? -dx : dx;
    int ay = dy < 0 ? -dy : dy;
    // atan(min/max) by a rational approximation, degrees*64.
    int lo = ax < ay ? ax : ay;
    int hi = ax < ay ? ay : ax;
    int t = hi ? lo * 1024 / hi : 0; // tan * 1024, 0..1024
    // atan(t/1024) in degrees*64, fitted at 0/22.5/45 degrees.
    int a = t * 45 * 64 / 1024 - t * t * 8 / 1024;
    if (a < 0) a = 0;
    if (a > 45 * 64) a = 45 * 64;
    int deg;
    if (ax >= ay) deg = a;
    else deg = 90 * 64 - a;
    // dy is screen-down; mathematical CCW flips its sign.
    if (dx >= 0 && dy <= 0) return deg;
    if (dx < 0 && dy <= 0) return 180 * 64 - deg;
    if (dx < 0 && dy > 0) return 180 * 64 + deg;
    return 360 * 64 - deg;
}
// Is angle `a` on the sweep from `start` to `end` following the
// DC arc direction? All in deg64, normalised to [0, 360*64).
static int w32_angle_in_sweep(int a, int start, int end, int clockwise) {
    int full = 360 * 64;
    a = ((a % full) + full) % full;
    start = ((start % full) + full) % full;
    end = ((end % full) + full) % full;
    if (start == end) return 1; // full ellipse
    if (!clockwise) { // counter-clockwise: start -> end increasing
        if (start < end) return a >= start && a <= end;
        return a >= start || a <= end;
    }
    if (start > end) return a <= start && a >= end;
    return a <= start || a >= end;
}
// Shared Arc/Pie/Chord rasteriser. mode: 0 arc (pen only),
// 1 pie (brush fill + radii), 2 chord (brush fill + chord line).
static int w32_arc_common(void* hdc, int left, int top, int right,
                          int bottom, int x1, int y1, int x2, int y2,
                          int mode) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || right <= left || bottom <= top) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    int cx = (left + right) / 2, cy = (top + bottom) / 2;
    int start = w32_atan2_deg64(y1 - cy, x1 - cx);
    int end = w32_atan2_deg64(y2 - cy, x2 - cx);
    int clockwise = dc->arc_direction == 2;
    int w = right - left, h = bottom - top;
    // Chord segment: the chord line joins the ellipse points in
    // the defining-point directions. A pixel belongs to the
    // segment when it is inside the ellipse and on the same side
    // of that line as the arc midpoint (the sector fill alone
    // would also paint the centre triangle for a minor chord).
    float chord_ax = (float)cx, chord_ay = (float)cy;
    float chord_bx = (float)cx, chord_by = (float)cy;
    float chord_mid_x = (float)cx, chord_mid_y = (float)cy;
    if (mode == 2) {
        float rx = w * 0.5f, ry = h * 0.5f;
        const int def_x[2] = {x1, x2};
        const int def_y[2] = {y1, y2};
        float* out_x[2] = {&chord_ax, &chord_bx};
        float* out_y[2] = {&chord_ay, &chord_by};
        for (int k = 0; k < 2; ++k) {
            float dx = (float)(def_x[k] - cx);
            float dy = (float)(def_y[k] - cy);
            float q = (dx / rx) * (dx / rx) + (dy / ry) * (dy / ry);
            float scale = 1.0f;
            if (q > 0.0f) {
                // Newton sqrt(q), then scale = 1/sqrt(q).
                float root = q > 1.0f ? q : 1.0f;
                for (int it = 0; it < 8; ++it)
                    root = 0.5f * (root + q / root);
                scale = 1.0f / root;
            }
            *out_x[k] = cx + dx * scale;
            *out_y[k] = cy + dy * scale;
        }
        // Arc midpoint direction: average of the endpoint unit
        // vectors, flipped for a major (clockwise long) sweep by
        // the sweep test on the centre-facing side below.
        float mx = (chord_ax - cx) / rx + (chord_bx - cx) / rx;
        float my = (chord_ay - cy) / ry + (chord_by - cy) / ry;
        if (mx == 0.0f && my == 0.0f) {
            mx = -(chord_ay - cy) / ry;
            my = (chord_ax - cx) / rx;
        }
        chord_mid_x = cx + mx * rx;
        chord_mid_y = cy + my * ry;
        int mid_angle = w32_atan2_deg64((int)(chord_mid_y - cy),
                                        (int)(chord_mid_x - cx));
        if (!w32_angle_in_sweep(mid_angle, start, end, clockwise)) {
            chord_mid_x = cx - mx * rx;
            chord_mid_y = cy - my * ry;
        }
    }
    float chord_side_mid =
        (chord_bx - chord_ax) * (chord_mid_y - chord_ay) -
        (chord_by - chord_ay) * (chord_mid_x - chord_ax);
    // Endpoints on the ellipse for the closing lines.
    int ex1 = cx, ey1 = cy, ex2 = cx, ey2 = cy;
    int best1 = 1 << 30, best2 = 1 << 30;
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            int nx = (i * 2 - (w - 1)) * 256 / w;
            int ny = (j * 2 - (h - 1)) * 256 / h;
            int v = nx * nx + ny * ny;
            if (v > 256 * 256) continue;
            int px = left + i, py = top + j;
            int a = w32_atan2_deg64(py - cy, px - cx);
            int in = w32_angle_in_sweep(a, start, end, clockwise);
            int edge = v > 220 * 220;
            if (edge) {
                int d1 = (px - x1) * (px - x1) + (py - y1) * (py - y1);
                int d2 = (px - x2) * (px - x2) + (py - y2) * (py - y2);
                // Prefer edge pixels in the radial direction of
                // the defining points.
                if (d1 < best1) { best1 = d1; ex1 = px; ey1 = py; }
                if (d2 < best2) { best2 = d2; ex2 = px; ey2 = py; }
            }
            if (mode == 0) {
                if (edge && in)
                    w32_canvas_put(&c, px, py, w32_dc_pen_color(dc));
            } else if (in && (mode != 2 ||
                       ((chord_bx - chord_ax) * (py - chord_ay) -
                        (chord_by - chord_ay) * (px - chord_ax)) *
                               chord_side_mid >=
                           0.0f)) {
                if (edge) {
                    w32_canvas_put(&c, px, py, w32_dc_pen_color(dc));
                } else if (w32_dc_brush_hatch(dc) >= 0) {
                    w32_fill_rect_brush(dc, &c, px, py, 1, 1);
                } else {
                    w32_canvas_put(&c, px, py,
                                   w32_dc_brush_color(dc));
                }
            }
        }
    }
    if (mode == 1) { // pie: two radii
        w32_line(&c, cx, cy, ex1, ey1, w32_dc_pen_color(dc),
                 w32_dc_pen_width(dc));
        w32_line(&c, cx, cy, ex2, ey2, w32_dc_pen_color(dc),
                 w32_dc_pen_width(dc));
    } else if (mode == 2) { // chord: straight closing line; the
        // fill above is already the segment (see chord_side_mid).
        w32_line(&c, ex1, ey1, ex2, ey2, w32_dc_pen_color(dc),
                 w32_dc_pen_width(dc));
    }
    return 1;
}
static W32_API int w32_Arc(void* hdc, int l, int t, int r, int b,
                           int x1, int y1, int x2, int y2) {
    return w32_arc_common(hdc, l, t, r, b, x1, y1, x2, y2, 0);
}
static W32_API int w32_Pie(void* hdc, int l, int t, int r, int b,
                           int x1, int y1, int x2, int y2) {
    return w32_arc_common(hdc, l, t, r, b, x1, y1, x2, y2, 1);
}
static W32_API int w32_Chord(void* hdc, int l, int t, int r, int b,
                             int x1, int y1, int x2, int y2) {
    return w32_arc_common(hdc, l, t, r, b, x1, y1, x2, y2, 2);
}
static W32_API int w32_AngleArc(void* hdc, int x, int y, w32_u32 radius,
                                float start_deg, float sweep_deg) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    // Convert to Arc form: defining points at start and end.
    // cos/sin by Taylor around quadrant-reduced angle.
    float angles[2] = {start_deg, start_deg + sweep_deg};
    int pts[2][2];
    for (int k = 0; k < 2; ++k) {
        float rad = angles[k] * 3.14159265f / 180.0f;
        // Range-reduce to [-pi, pi].
        while (rad > 3.14159265f) rad -= 6.2831853f;
        while (rad < -3.14159265f) rad += 6.2831853f;
        float r2 = rad * rad;
        float sin_v = rad * (1.0f - r2 / 6.0f + r2 * r2 / 120.0f);
        float cos_v = 1.0f - r2 / 2.0f + r2 * r2 / 24.0f;
        pts[k][0] = x + (int)(cos_v * (float)radius);
        pts[k][1] = y - (int)(sin_v * (float)radius);
    }
    int saved = dc->arc_direction;
    dc->arc_direction = sweep_deg < 0 ? 2 : 1;
    int ok = w32_arc_common(hdc, x - (int)radius, y - (int)radius,
                            x + (int)radius, y + (int)radius,
                            pts[0][0], pts[0][1], pts[1][0],
                            pts[1][1], 0);
    dc->arc_direction = saved;
    if (ok) {
        dc->cur_x = pts[1][0];
        dc->cur_y = pts[1][1];
    }
    return ok;
}
static W32_API int w32_SetArcDirection(void* hdc, int direction) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || (direction != 1 && direction != 2)) return 0;
    int old = dc->arc_direction;
    dc->arc_direction = direction;
    return old;
}
static W32_API int w32_GetArcDirection(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    return dc ? dc->arc_direction : 0;
}
static W32_API int w32_SetPolyFillMode(void* hdc, int mode) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || (mode != 1 && mode != 2)) return 0;
    int old = dc->poly_fill_mode;
    dc->poly_fill_mode = mode;
    return old;
}
static W32_API int w32_GetPolyFillMode(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    return dc ? dc->poly_fill_mode : 0;
}
static W32_API int w32_SetTextCharacterExtra(void* hdc, int extra) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0x80000000;
    int old = dc->text_char_extra;
    dc->text_char_extra = extra;
    return old;
}
static W32_API int w32_GetTextCharacterExtra(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    return dc ? dc->text_char_extra : 0;
}
static W32_API int w32_GetCharWidth32A(void* hdc, w32_u32 first,
                                       w32_u32 last, int* widths) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!widths || last < first || last - first > 65535) return 0;
    int fh = dc ? w32_dc_font_height(dc) : 15;
    for (w32_u32 ch = first; ch <= last; ++ch)
        widths[ch - first] = w32_char_advance_scaled(ch, fh) +
                             (dc ? dc->text_char_extra : 0);
    return 1;
}
static W32_API int w32_GetCharWidthA(void* hdc, w32_u32 first,
                                     w32_u32 last, int* widths) {
    return w32_GetCharWidth32A(hdc, first, last, widths);
}
static W32_API int w32_GetCharWidth32W(void* hdc, w32_u32 first,
                                       w32_u32 last, int* widths) {
    return w32_GetCharWidth32A(hdc, first, last, widths);
}

// Palette: a real entry table. SelectPalette records it on the
// DC, RealizePalette reports the entry count mapped (this
// display is true-colour, so every entry is realised as itself),
// GetNearestColor searches the selected palette, or the identity
// when none is selected.
static W32_API void* w32_CreatePalette(const void* log_palette) {
    if (!log_palette) {
        w32_last_error = 87;
        return (void*)0;
    }
    const unsigned short* head = (const unsigned short*)log_palette;
    int count = head[1]; // palNumEntries
    if (count <= 0 || count > 256) {
        w32_last_error = 87;
        return (void*)0;
    }
    int i = w32_gdi_new(W32_GDI_PALETTE);
    if (i < 0) return (void*)0;
    w32_u32* entries = (w32_u32*)w32_alloc(count * 4, 1);
    if (!entries) {
        w32_gdi[i].used = 0;
        return (void*)0;
    }
    const unsigned char* src = (const unsigned char*)log_palette + 4;
    for (int k = 0; k < count; ++k) {
        // PALETTEENTRY {r,g,b,flags} -> COLORREF 0x00BBGGRR
        entries[k] = (w32_u32)src[k * 4] |
                     ((w32_u32)src[k * 4 + 1] << 8) |
                     ((w32_u32)src[k * 4 + 2] << 16);
    }
    w32_gdi[i].pixels = entries;
    w32_gdi[i].width = count;
    return w32_gdi_handle(W32_GDI_PALETTE, i);
}
static W32_API void* w32_SelectPalette(void* hdc, void* palette,
                                       int force_background) {
    (void)force_background;
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return (void*)0;
    int index = w32_gdi_index(palette, W32_GDI_PALETTE);
    if (index < 0) return (void*)0;
    void* old = dc->palette >= 0
                    ? w32_gdi_handle(W32_GDI_PALETTE, dc->palette)
                    : (void*)0;
    dc->palette = index;
    return old;
}
static W32_API w32_u32 w32_RealizePalette(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0xFFFFFFFFu; // GDI_ERROR
    if (dc->palette < 0) return 0;
    int index = dc->palette;
    if (index >= W32_MAX_GDI || !w32_gdi[index].used) return 0;
    return (w32_u32)w32_gdi[index].width;
}
static W32_API w32_u32 w32_GetNearestColor(void* hdc, w32_u32 color) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0xFFFFFFFFu;
    if (dc->palette < 0) return color & 0x00FFFFFFu;
    int index = dc->palette;
    if (index >= W32_MAX_GDI || !w32_gdi[index].used ||
        !w32_gdi[index].pixels)
        return color & 0x00FFFFFFu;
    int r = (int)(color & 0xFF), g = (int)((color >> 8) & 0xFF);
    int b = (int)((color >> 16) & 0xFF);
    w32_u32 best = w32_gdi[index].pixels[0];
    int best_dist = 1 << 30;
    for (int k = 0; k < w32_gdi[index].width; ++k) {
        w32_u32 e = w32_gdi[index].pixels[k];
        int dr = r - (int)(e & 0xFF);
        int dg = g - (int)((e >> 8) & 0xFF);
        int db = b - (int)((e >> 16) & 0xFF);
        int dist = dr * dr + dg * dg + db * db;
        if (dist < best_dist) {
            best_dist = dist;
            best = e;
        }
    }
    return best;
}
static W32_API w32_u32 w32_GetNearestPaletteIndex(void* palette,
                                                  w32_u32 color) {
    int index = w32_gdi_index(palette, W32_GDI_PALETTE);
    if (index < 0 || !w32_gdi[index].pixels) return 0xFFFFFFFFu;
    int r = (int)(color & 0xFF), g = (int)((color >> 8) & 0xFF);
    int b = (int)((color >> 16) & 0xFF);
    int best = 0, best_dist = 1 << 30;
    for (int k = 0; k < w32_gdi[index].width; ++k) {
        w32_u32 e = w32_gdi[index].pixels[k];
        int dr = r - (int)(e & 0xFF);
        int dg = g - (int)((e >> 8) & 0xFF);
        int db = b - (int)((e >> 16) & 0xFF);
        int dist = dr * dr + dg * dg + db * db;
        if (dist < best_dist) {
            best_dist = dist;
            best = k;
        }
    }
    return (w32_u32)best;
}
static W32_API w32_u32 w32_GetPaletteEntries(void* palette,
                                             w32_u32 start,
                                             w32_u32 count,
                                             void* entries) {
    int index = w32_gdi_index(palette, W32_GDI_PALETTE);
    if (index < 0 || !w32_gdi[index].pixels) return 0;
    if (!entries) return (w32_u32)w32_gdi[index].width;
    unsigned char* dst = (unsigned char*)entries;
    w32_u32 done = 0;
    for (w32_u32 k = 0; k < count && start + k < (w32_u32)w32_gdi[index].width;
         ++k) {
        w32_u32 e = w32_gdi[index].pixels[start + k];
        dst[k * 4] = (unsigned char)(e & 0xFF);
        dst[k * 4 + 1] = (unsigned char)((e >> 8) & 0xFF);
        dst[k * 4 + 2] = (unsigned char)((e >> 16) & 0xFF);
        dst[k * 4 + 3] = 0;
        ++done;
    }
    return done;
}

// Coordinate transforms. Window/viewport orgs shift drawing for
// real (w32_dc_effective_origin); extents are the shared state
// LPtoDP/DPtoLP already use (win32_notepad.h globals are not
// visible here, so the getters below are registered from there
// instead -- see win32_symbols.h).
static W32_API int w32_SetWindowOrgEx(void* hdc, int x, int y,
                                      void* previous) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    if (previous) {
        int* p = (int*)previous;
        p[0] = dc->window_org_x;
        p[1] = dc->window_org_y;
    }
    dc->window_org_x = x;
    dc->window_org_y = y;
    return 1;
}
static W32_API int w32_GetWindowOrgEx(void* hdc, void* point) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !point) return 0;
    int* p = (int*)point;
    p[0] = dc->window_org_x;
    p[1] = dc->window_org_y;
    return 1;
}
static W32_API int w32_SetBrushOrgEx(void* hdc, int x, int y,
                                     void* previous) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    if (previous) {
        int* p = (int*)previous;
        p[0] = dc->brush_org_x;
        p[1] = dc->brush_org_y;
    }
    dc->brush_org_x = x;
    dc->brush_org_y = y;
    return 1;
}
static W32_API int w32_GetBrushOrgEx(void* hdc, void* point) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !point) return 0;
    int* p = (int*)point;
    p[0] = dc->brush_org_x;
    p[1] = dc->brush_org_y;
    return 1;
}
static W32_API int w32_SetGraphicsMode(void* hdc, int mode) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || (mode != 1 && mode != 2)) return 0;
    int old = dc->graphics_mode;
    dc->graphics_mode = mode;
    if (mode == 1) { // GM_COMPATIBLE resets the world transform
        dc->world[0] = 1.0f; dc->world[1] = 0.0f;
        dc->world[2] = 0.0f; dc->world[3] = 1.0f;
        dc->world[4] = 0.0f; dc->world[5] = 0.0f;
    }
    return old;
}
static W32_API int w32_GetGraphicsMode(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    return dc ? dc->graphics_mode : 0;
}
struct W32Xform {
    float eM11, eM12, eM21, eM22, eDx, eDy;
};
static W32_API int w32_SetWorldTransform(void* hdc,
                                         const struct W32Xform* xform) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !xform || dc->graphics_mode != 2) return 0;
    dc->world[0] = xform->eM11; dc->world[1] = xform->eM12;
    dc->world[2] = xform->eM21; dc->world[3] = xform->eM22;
    dc->world[4] = xform->eDx;  dc->world[5] = xform->eDy;
    return 1;
}
static W32_API int w32_GetWorldTransform(void* hdc,
                                         struct W32Xform* xform) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !xform) return 0;
    xform->eM11 = dc->world[0]; xform->eM12 = dc->world[1];
    xform->eM21 = dc->world[2]; xform->eM22 = dc->world[3];
    xform->eDx = dc->world[4];  xform->eDy = dc->world[5];
    return 1;
}
static W32_API int w32_ModifyWorldTransform(
    void* hdc, const struct W32Xform* xform, w32_u32 mode) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || dc->graphics_mode != 2) return 0;
    if (mode == 1) { // MWT_IDENTITY
        dc->world[0] = 1.0f; dc->world[1] = 0.0f;
        dc->world[2] = 0.0f; dc->world[3] = 1.0f;
        dc->world[4] = 0.0f; dc->world[5] = 0.0f;
        return 1;
    }
    if (!xform) return 0;
    float a[6] = {dc->world[0], dc->world[1], dc->world[2],
                  dc->world[3], dc->world[4], dc->world[5]};
    float b[6] = {xform->eM11, xform->eM12, xform->eM21,
                  xform->eM22, xform->eDx, xform->eDy};
    // MWT_LEFTMULTIPLY (2): new = b * a; MWT_RIGHTMULTIPLY (3):
    // new = a * b. Matrix form [m11 m12; m21 m22] + translation,
    // point transformed as x' = x*m11 + y*m21 + dx.
    float* first = mode == 2 ? b : a;
    float* second = mode == 2 ? a : b;
    if (mode != 2 && mode != 3) return 0;
    dc->world[0] = first[0] * second[0] + first[1] * second[2];
    dc->world[1] = first[0] * second[1] + first[1] * second[3];
    dc->world[2] = first[2] * second[0] + first[3] * second[2];
    dc->world[3] = first[2] * second[1] + first[3] * second[3];
    dc->world[4] = first[4] * second[0] + first[5] * second[2] +
                   second[4];
    dc->world[5] = first[4] * second[1] + first[5] * second[3] +
                   second[5];
    return 1;
}
static W32_API int w32_CombineTransform(struct W32Xform* out,
                                        const struct W32Xform* a,
                                        const struct W32Xform* b) {
    if (!out || !a || !b) return 0;
    struct W32Xform r;
    r.eM11 = a->eM11 * b->eM11 + a->eM12 * b->eM21;
    r.eM12 = a->eM11 * b->eM12 + a->eM12 * b->eM22;
    r.eM21 = a->eM21 * b->eM11 + a->eM22 * b->eM21;
    r.eM22 = a->eM21 * b->eM12 + a->eM22 * b->eM22;
    r.eDx = a->eDx * b->eM11 + a->eDy * b->eM21 + b->eDx;
    r.eDy = a->eDx * b->eM12 + a->eDy * b->eM22 + b->eDy;
    *out = r;
    return 1;
}
static W32_API int w32_SetMiterLimit(void* hdc, float limit,
                                     float* old) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || limit < 1.0f) return 0;
    if (old) *old = 10.0f;
    (void)limit; // joins are square in this rasteriser
    return 1;
}
static W32_API int w32_GetMiterLimit(void* hdc, float* limit) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !limit) return 0;
    *limit = 10.0f;
    return 1;
}
