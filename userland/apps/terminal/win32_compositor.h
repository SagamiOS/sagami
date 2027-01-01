#pragma once
// Sagami Compositor (Win32 runtime side).
//
// Top-level windows that need glass or layered presentation are
// rendered into a transparent off-screen surface first, then
// composited back to front over the frame with a blurred backdrop,
// a soft drop shadow, constant alpha, colour-key transparency and
// per-pixel alpha. Ordinary opaque windows keep the direct path.
//
// Surface pixels are straight (non-premultiplied) 0xAARRGGBB, the
// same layout as the client frame. UpdateLayeredWindow source
// bitmaps are premultiplied by the Windows contract and are
// un-premultiplied on the way in (see win32_explorer_ui.h).
//
// The kernel-side counterpart (surface/blend/blur/shadow/backend
// primitives for the native desktop) is
// kernel/include/sagami/kernel/SagamiCompositor.hpp. The software
// backend is the only available one today; Intel/NVIDIA hardware
// backends register as unavailable there until GPU initialisation
// exists, so nothing here claims hardware acceleration.

#define W32_WS_EX_LAYERED 0x00080000u
#define W32_LWA_COLORKEY 0x00000001u
#define W32_LWA_ALPHA 0x00000002u
#define W32_ULW_COLORKEY 0x00000001u
#define W32_ULW_ALPHA 0x00000002u
#define W32_ULW_OPAQUE 0x00000004u
#define W32_AC_SRC_OVER 0x00u
#define W32_AC_SRC_ALPHA 0x01u

struct W32LayeredState {
    int set;              // SetLayeredWindowAttributes was called
    w32_u32 key_color;    // COLORREF colour key
    unsigned char alpha;  // constant alpha (LWA_ALPHA)
    w32_u32 flags;        // LWA_*
    // UpdateLayeredWindow surface (owned copy, straight alpha).
    w32_u32* ulw_pixels;
    int ulw_width, ulw_height, ulw_capacity;
    unsigned char ulw_alpha; // BLENDFUNCTION SourceConstantAlpha
    int ulw_per_pixel;       // BLENDFUNCTION AlphaFormat==AC_SRC_ALPHA
    w32_u32 ulw_flags;       // ULW_*
    w32_u32 ulw_key_color;   // COLORREF (ULW_COLORKEY)
    int blur_enabled;        // DwmEnableBlurBehindWindow
    int blur_region_set;     // blur region rect is valid
    int blur_x, blur_y, blur_w, blur_h; // window coords
    int frame_margins[4];    // DwmExtendFrameIntoClientArea L/R/T/B
    int frame_margins_set;
};
static struct W32LayeredState w32_layered[W32_MAX_WINDOWS];

// Off-screen surface currently being rendered into, or NULL for
// the direct frame path. w32_frame_canvas() honours this, so GDI,
// controls and the Aero frame all land in the surface unchanged.
static w32_u32* w32_surface_pixels;
static w32_u32* w32_surface_blur_tmp;
static int w32_surface_window = -1;
static int w32_compositor_frames;
static int w32_compositor_surface_frames;
static int w32_compositor_blur_frames;
static int w32_compositor_shadow_frames;

// Dirty region of the last composite (frame coords), for the
// present path and diagnostics. The frame is still presented
// whole: the desktop client protocol has no partial present yet.
static int w32_compositor_dirty_x0, w32_compositor_dirty_y0;
static int w32_compositor_dirty_x1, w32_compositor_dirty_y1;

static void w32_compositor_clear_window(int index) {
    if (index < 0 || index >= W32_MAX_WINDOWS) return;
    struct W32LayeredState* st = &w32_layered[index];
    // ulw_pixels comes from the bump heap, which resets between
    // program runs; dropping the pointer is the free.
    st->set = 0;
    st->key_color = 0;
    st->alpha = 255;
    st->flags = 0;
    st->ulw_pixels = (w32_u32*)0;
    st->ulw_width = st->ulw_height = st->ulw_capacity = 0;
    st->ulw_alpha = 255;
    st->ulw_per_pixel = 0;
    st->ulw_flags = 0;
    st->ulw_key_color = 0;
    st->blur_enabled = 0;
    st->blur_region_set = 0;
    st->blur_x = st->blur_y = st->blur_w = st->blur_h = 0;
    st->frame_margins[0] = st->frame_margins[1] = 0;
    st->frame_margins[2] = st->frame_margins[3] = 0;
    st->frame_margins_set = 0;
}
static void w32_compositor_reset(void) {
    for (int i = 0; i < W32_MAX_WINDOWS; ++i)
        w32_compositor_clear_window(i);
    w32_surface_pixels = (w32_u32*)0;
    w32_surface_blur_tmp = (w32_u32*)0;
    w32_surface_window = -1;
    w32_compositor_frames = 0;
    w32_compositor_surface_frames = 0;
    w32_compositor_blur_frames = 0;
    w32_compositor_shadow_frames = 0;
}

// Does this top-level need the surface path? Captioned windows get
// Aero glass (translucent frame over a blurred backdrop); layered
// and blur-behind windows need it for their alpha to mean anything.
static int w32_compositor_needs_surface(int index) {
    struct W32Window* win = w32_win(index);
    if (!win || win->parent >= 0) return 0;
    if (w32_window_has_caption(win)) return 1;
    if (win->ex_style & W32_WS_EX_LAYERED) return 1;
    struct W32LayeredState* st = &w32_layered[index];
    return st->blur_enabled || st->ulw_pixels != (w32_u32*)0;
}

// Straight-alpha source-over of one pixel with an extra constant
// alpha multiplier. Exact at the endpoints (0 = dst, 255 = src).
static w32_u32 w32_compositor_blend_pixel(w32_u32 src, w32_u32 dst,
                                          int constant_alpha) {
    int sa = (int)(src >> 24) * constant_alpha / 255;
    if (sa <= 0) return dst;
    if (sa >= 255) return src | 0xFF000000u;
    int da = (int)(dst >> 24);
    int inv = 255 - sa;
    int out_a = sa + da * inv / 255;
    if (out_a <= 0) return 0;
    int r = ((int)((src >> 16) & 0xFF) * sa +
             (int)((dst >> 16) & 0xFF) * da * inv / 255) / out_a;
    int g = ((int)((src >> 8) & 0xFF) * sa +
             (int)((dst >> 8) & 0xFF) * da * inv / 255) / out_a;
    int b = ((int)(src & 0xFF) * sa +
             (int)(dst & 0xFF) * da * inv / 255) / out_a;
    return w32_rgba(r, g, b, out_a);
}

static int w32_compositor_clamp(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// Separable box blur of the frame backdrop inside a rect, written
// back only where `glass` says the frame is translucent: the
// caption strip and the side/bottom frame margins for captioned
// windows, the blur region (or whole window) otherwise. Two box
// passes approximate a Gaussian well enough for glass.
static void w32_compositor_blur_backdrop(int index) {
    struct W32Window* win = w32_win(index);
    if (!win || !w32_frame_open || !w32_surface_blur_tmp) return;
    struct W32LayeredState* st = &w32_layered[index];
    int fw = (int)w32_frame.width, fh = (int)w32_frame.height;
    int x0 = w32_compositor_clamp(win->x, 0, fw);
    int y0 = w32_compositor_clamp(win->y, 0, fh);
    int x1 = w32_compositor_clamp(win->x + win->w, 0, fw);
    int y1 = w32_compositor_clamp(win->y + win->h, 0, fh);
    if (x1 <= x0 || y1 <= y0) return;
    const int radius = 7;
    w32_u32* frame = w32_frame.pixels;
    w32_u32* tmp = w32_surface_blur_tmp;
    for (int pass = 0; pass < 2; ++pass) {
        // Horizontal: frame -> tmp (only the window rect rows).
        for (int y = y0; y < y1; ++y) {
            int sr = 0, sg = 0, sb = 0, sa = 0;
            for (int x = x0 - radius; x <= x0 + radius; ++x) {
                int cx = w32_compositor_clamp(x, 0, fw - 1);
                w32_u32 p = frame[y * fw + cx];
                sr += (int)((p >> 16) & 0xFF);
                sg += (int)((p >> 8) & 0xFF);
                sb += (int)(p & 0xFF);
                sa += (int)(p >> 24);
            }
            int span = radius * 2 + 1;
            for (int x = x0; x < x1; ++x) {
                tmp[y * fw + x] =
                    w32_rgba(sr / span, sg / span, sb / span, sa / span);
                int out_x = w32_compositor_clamp(x - radius, 0, fw - 1);
                int in_x = w32_compositor_clamp(x + radius + 1, 0, fw - 1);
                w32_u32 po = frame[y * fw + out_x];
                w32_u32 pi = frame[y * fw + in_x];
                sr += (int)((pi >> 16) & 0xFF) - (int)((po >> 16) & 0xFF);
                sg += (int)((pi >> 8) & 0xFF) - (int)((po >> 8) & 0xFF);
                sb += (int)(pi & 0xFF) - (int)(po & 0xFF);
                sa += (int)(pi >> 24) - (int)(po >> 24);
            }
        }
        // Vertical: tmp -> frame, glass mask only.
        int left, top, right, bottom;
        w32_frame_insets(win, &left, &top, &right, &bottom);
        int ext_l = st->frame_margins_set ? st->frame_margins[0] : 0;
        int ext_r = st->frame_margins_set ? st->frame_margins[1] : 0;
        int ext_t = st->frame_margins_set ? st->frame_margins[2] : 0;
        int ext_b = st->frame_margins_set ? st->frame_margins[3] : 0;
        if (ext_l < 0 || ext_r < 0 || ext_t < 0 || ext_b < 0)
            ext_l = ext_r = ext_t = ext_b = 1 << 20; // sheet of glass
        for (int x = x0; x < x1; ++x) {
            int sr = 0, sg = 0, sb = 0, sa = 0;
            for (int y = y0 - radius; y <= y0 + radius; ++y) {
                int cy = w32_compositor_clamp(y, 0, fh - 1);
                // Rows outside the window rect were not blurred
                // horizontally; sample the frame there instead.
                w32_u32 p = (cy >= y0 && cy < y1) ? tmp[cy * fw + x]
                                                  : frame[cy * fw + x];
                sr += (int)((p >> 16) & 0xFF);
                sg += (int)((p >> 8) & 0xFF);
                sb += (int)(p & 0xFF);
                sa += (int)(p >> 24);
            }
            int span = radius * 2 + 1;
            for (int y = y0; y < y1; ++y) {
                int lx = x - win->x, ly = y - win->y;
                int glass;
                if (st->blur_region_set) {
                    glass = lx >= st->blur_x && ly >= st->blur_y &&
                            lx < st->blur_x + st->blur_w &&
                            ly < st->blur_y + st->blur_h;
                } else if (w32_window_has_caption(win)) {
                    glass = ly < top + ext_t || lx < left + ext_l ||
                            lx >= win->w - right - ext_r ||
                            ly >= win->h - bottom - ext_b;
                } else {
                    glass = 1;
                }
                if (glass) {
                    frame[y * fw + x] = w32_rgba(sr / span, sg / span,
                                                 sb / span, sa / span);
                }
                int out_y = w32_compositor_clamp(y - radius, 0, fh - 1);
                int in_y = w32_compositor_clamp(y + radius + 1, 0, fh - 1);
                w32_u32 po = (out_y >= y0 && out_y < y1)
                                 ? tmp[out_y * fw + x]
                                 : frame[out_y * fw + x];
                w32_u32 pi = (in_y >= y0 && in_y < y1)
                                 ? tmp[in_y * fw + x]
                                 : frame[in_y * fw + x];
                sr += (int)((pi >> 16) & 0xFF) - (int)((po >> 16) & 0xFF);
                sg += (int)((pi >> 8) & 0xFF) - (int)((po >> 8) & 0xFF);
                sb += (int)(pi & 0xFF) - (int)(po & 0xFF);
                sa += (int)(pi >> 24) - (int)(po >> 24);
            }
        }
    }
    ++w32_compositor_blur_frames;
}

// Soft drop shadow: black with a smooth alpha falloff by distance
// outside the (offset) window rect. Analytic falloff instead of a
// blurred mask keeps it allocation-free and exact at the edges.
static void w32_compositor_draw_shadow(int index, int constant_alpha) {
    struct W32Window* win = w32_win(index);
    if (!win || win->maximized || !w32_frame_open) return;
    int fw = (int)w32_frame.width, fh = (int)w32_frame.height;
    const int radius = 18, offset_x = 0, offset_y = 8;
    int x0 = w32_compositor_clamp(win->x + offset_x - radius, 0, fw);
    int y0 = w32_compositor_clamp(win->y + offset_y - radius, 0, fh);
    int x1 = w32_compositor_clamp(win->x + offset_x + win->w + radius,
                                  0, fw);
    int y1 = w32_compositor_clamp(win->y + offset_y + win->h + radius,
                                  0, fh);
    int peak = 110 * constant_alpha / 255;
    if (peak <= 0) return;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            int dx = 0, dy = 0;
            int rx = win->x + offset_x, ry = win->y + offset_y;
            if (x < rx) dx = rx - x;
            else if (x >= rx + win->w) dx = x - (rx + win->w) + 1;
            if (y < ry) dy = ry - y;
            else if (y >= ry + win->h) dy = y - (ry + win->h) + 1;
            int dist2 = dx * dx + dy * dy;
            if (dist2 >= radius * radius) continue;
            // Smoothstep falloff from peak at the edge to 0.
            int t = 255 - dist2 * 255 / (radius * radius);
            int a = (int)((w32_u64)peak * (w32_u64)t * (w32_u64)t *
                          (w32_u64)(765 - 2 * t) / (255u * 255u * 255u));
            if (a <= 0) continue;
            w32_u32* dst = &w32_frame.pixels[y * fw + x];
            *dst = w32_compositor_blend_pixel(w32_rgba(0, 0, 0, a),
                                              *dst, 255);
        }
    }
    ++w32_compositor_shadow_frames;
}

// Composite the rendered surface (frame-sized, transparent where
// the window did not draw) over the frame, honouring the layered
// attributes: constant alpha, colour key, per-pixel alpha.
static void w32_compositor_blend_surface(int index) {
    struct W32Window* win = w32_win(index);
    if (!win || !w32_frame_open || !w32_surface_pixels) return;
    struct W32LayeredState* st = &w32_layered[index];
    int fw = (int)w32_frame.width, fh = (int)w32_frame.height;
    int constant_alpha = 255;
    int use_key = 0;
    w32_u32 key = 0;
    if ((win->ex_style & W32_WS_EX_LAYERED) && st->set &&
        (st->flags & W32_LWA_ALPHA))
        constant_alpha = st->alpha;
    if ((win->ex_style & W32_WS_EX_LAYERED) && st->set &&
        (st->flags & W32_LWA_COLORKEY)) {
        use_key = 1;
        key = w32_colorref(st->key_color) & 0x00FFFFFFu;
    }
    int x0 = w32_compositor_clamp(win->x - 24, 0, fw);
    int y0 = w32_compositor_clamp(win->y - 24, 0, fh);
    int x1 = w32_compositor_clamp(win->x + win->w + 24, 0, fw);
    int y1 = w32_compositor_clamp(win->y + win->h + 24, 0, fh);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            w32_u32 src = w32_surface_pixels[y * fw + x];
            if (!(src >> 24)) continue;
            if (use_key && (src & 0x00FFFFFFu) == key) continue;
            w32_u32* dst = &w32_frame.pixels[y * fw + x];
            *dst = w32_compositor_blend_pixel(src, *dst,
                                              constant_alpha);
        }
    }
    if (x0 < w32_compositor_dirty_x0) w32_compositor_dirty_x0 = x0;
    if (y0 < w32_compositor_dirty_y0) w32_compositor_dirty_y0 = y0;
    if (x1 > w32_compositor_dirty_x1) w32_compositor_dirty_x1 = x1;
    if (y1 > w32_compositor_dirty_y1) w32_compositor_dirty_y1 = y1;
    ++w32_compositor_surface_frames;
}

// Composite an UpdateLayeredWindow surface at the window rect.
static void w32_compositor_blend_ulw(int index) {
    struct W32Window* win = w32_win(index);
    struct W32LayeredState* st = &w32_layered[index];
    if (!win || !w32_frame_open || !st->ulw_pixels) return;
    int fw = (int)w32_frame.width, fh = (int)w32_frame.height;
    int constant_alpha = st->ulw_alpha;
    if (st->set && (st->flags & W32_LWA_ALPHA))
        constant_alpha = constant_alpha * st->alpha / 255;
    int use_key = (st->ulw_flags & W32_ULW_COLORKEY) != 0;
    w32_u32 key = w32_colorref(st->ulw_key_color) & 0x00FFFFFFu;
    for (int y = 0; y < st->ulw_height; ++y) {
        int dy = win->y + y;
        if (dy < 0 || dy >= fh) continue;
        for (int x = 0; x < st->ulw_width; ++x) {
            int dx = win->x + x;
            if (dx < 0 || dx >= fw) continue;
            w32_u32 src = st->ulw_pixels[y * st->ulw_width + x];
            if (use_key && (src & 0x00FFFFFFu) == key) continue;
            if (!st->ulw_per_pixel &&
                !(st->ulw_flags & W32_ULW_ALPHA))
                src |= 0xFF000000u;
            w32_u32* dst = &w32_frame.pixels[dy * fw + dx];
            *dst = w32_compositor_blend_pixel(src, *dst,
                                              constant_alpha);
        }
    }
    ++w32_compositor_surface_frames;
}
