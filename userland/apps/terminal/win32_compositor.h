#pragma once
// Sagami Compositor (Win32 runtime side).
//
// Top-level windows that need glass or layered presentation are
// rendered into their own transparent window-sized surface
// first (the ReactOS layered-window model: independent surface
// per window, freed on destroy), then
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
    // Independent window-sized surface (ReactOS layered-window
    // model): owned by this window, sized to its rect, reused
    // across frames and returned to a free list on destroy.
    w32_u32* surface_pixels;
    int surface_w, surface_h, surface_capacity; // capacity in pixels
};
static struct W32LayeredState w32_layered[W32_MAX_WINDOWS];

// Off-screen surface currently being rendered into, or NULL for
// the direct frame path. w32_frame_canvas() honours this, so GDI,
// controls and the Aero frame all land in the surface unchanged.
static w32_u32* w32_surface_pixels;
static w32_u32* w32_surface_blur_tmp;
static w32_u32* w32_surface_blur_tmp2;
// Pristine premultiplied backdrop snapshot for one window's
// glass strips. All strips blur from this single snapshot:
// blurring strip by strip straight from the back buffer made
// later strips sample the already-blurred (and colourised)
// pixels of earlier strips near their shared edge, which put
// a visible seam along the caption/side-strip boundary.
static w32_u32* w32_surface_blur_src;
// Double buffer: a composite renders into the back buffer and
// is copied to the presented frame only when complete, so a
// half-composited frame (or a backdrop that already contains
// the window being blurred) is never presented.
static w32_u32* w32_compositor_back_pixels;
static w32_u32* w32_compositor_target_pixels;
static w32_u32* w32_compositor_frame_pixels(void) {
    return w32_compositor_target_pixels ? w32_compositor_target_pixels
                                        : w32_frame.pixels;
}
static int w32_surface_window = -1;
// Geometry of the surface currently being rendered into, in
// frame coordinates. The canvas origin is (-x, -y), so all
// existing frame-coordinate drawing lands window-local.
static int w32_surface_win_x, w32_surface_win_y;
static int w32_surface_win_w, w32_surface_win_h;
// Opaque client rects of windows above the one being blended,
// for occlusion clipping: pixels under them are overwritten
// opaquely later in the same composite, so blending (or
// blurring) them is wasted work. Glass frame strips are never
// in this list, so backdrop blur still samples real content.
#define W32_MAX_COVER_RECTS 32
static int w32_cover_rects[W32_MAX_COVER_RECTS][4]; // x0,y0,x1,y1
static int w32_cover_count;
static int w32_compositor_covered(int x, int y) {
    for (int i = 0; i < w32_cover_count; ++i)
        if (x >= w32_cover_rects[i][0] && x < w32_cover_rects[i][2] &&
            y >= w32_cover_rects[i][1] && y < w32_cover_rects[i][3])
            return 1;
    return 0;
}
// Load accounting (item: measure composition cost).
static long w32_compositor_total_ms;
static long w32_compositor_max_ms;
static long w32_compositor_blended_pixels;
static long w32_compositor_occluded_pixels;
static int w32_compositor_surfaces_live;
static int w32_compositor_surfaces_peak;
// Free list of released window surfaces, by capacity.
#define W32_SURFACE_FREELIST 16
static w32_u32* w32_surface_free_pixels[W32_SURFACE_FREELIST];
static int w32_surface_free_capacity[W32_SURFACE_FREELIST];
static void w32_compositor_release_surface(struct W32LayeredState* st) {
    if (!st->surface_pixels) return;
    int slot = -1;
    for (int i = 0; i < W32_SURFACE_FREELIST; ++i)
        if (!w32_surface_free_pixels[i]) { slot = i; break; }
    if (slot < 0) { // keep the largest buffers, drop the smallest
        slot = 0;
        for (int i = 1; i < W32_SURFACE_FREELIST; ++i)
            if (w32_surface_free_capacity[i] <
                w32_surface_free_capacity[slot])
                slot = i;
        if (w32_surface_free_capacity[slot] >= st->surface_capacity) {
            st->surface_pixels = (w32_u32*)0;
            st->surface_w = st->surface_h = st->surface_capacity = 0;
            return;
        }
    }
    w32_surface_free_pixels[slot] = st->surface_pixels;
    w32_surface_free_capacity[slot] = st->surface_capacity;
    st->surface_pixels = (w32_u32*)0;
    st->surface_w = st->surface_h = st->surface_capacity = 0;
}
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
    w32_compositor_release_surface(st);
}
static void w32_compositor_reset(void) {
    for (int i = 0; i < W32_MAX_WINDOWS; ++i)
        w32_compositor_clear_window(i);
    w32_surface_pixels = (w32_u32*)0;
    w32_surface_blur_tmp = (w32_u32*)0;
    w32_surface_blur_tmp2 = (w32_u32*)0;
    w32_surface_blur_src = (w32_u32*)0;
    w32_compositor_back_pixels = (w32_u32*)0;
    w32_compositor_target_pixels = (w32_u32*)0;
    w32_surface_window = -1;
    w32_compositor_frames = 0;
    w32_compositor_surface_frames = 0;
    w32_compositor_blur_frames = 0;
    w32_compositor_shadow_frames = 0;
    w32_cover_count = 0;
    w32_compositor_total_ms = 0;
    w32_compositor_max_ms = 0;
    w32_compositor_blended_pixels = 0;
    w32_compositor_occluded_pixels = 0;
    w32_compositor_surfaces_live = 0;
    w32_compositor_surfaces_peak = 0;
    for (int i = 0; i < W32_SURFACE_FREELIST; ++i) {
        w32_surface_free_pixels[i] = (w32_u32*)0;
        w32_surface_free_capacity[i] = 0;
    }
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
    int sa = ((int)(src >> 24) * constant_alpha + 127) / 255;
    if (sa <= 0) return dst;
    if (sa >= 255) return src | 0xFF000000u;
    int da = (int)(dst >> 24);
    int inv = 255 - sa;
    int out_a = sa + (da * inv + 127) / 255;
    if (out_a <= 0) return 0;
    // Rounded division: truncation darkened every layer.
    int r = ((int)((src >> 16) & 0xFF) * sa +
             ((int)((dst >> 16) & 0xFF) * da * inv + 127) / 255 +
             out_a / 2) / out_a;
    int g = ((int)((src >> 8) & 0xFF) * sa +
             ((int)((dst >> 8) & 0xFF) * da * inv + 127) / 255 +
             out_a / 2) / out_a;
    int b = ((int)(src & 0xFF) * sa +
             ((int)(dst & 0xFF) * da * inv + 127) / 255 +
             out_a / 2) / out_a;
    return w32_rgba(r, g, b, out_a);
}

static int w32_compositor_clamp(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// Backdrop blur for the glass mask of one window.
//
// The backdrop is the back buffer as composited so far: every
// window below this one in Z-order, and never this window
// itself (it renders into its own surface), so there is no
// self-reference or recursive composition. The region plus a
// margin is snapshotted in premultiplied form first; three
// separable box passes over snapshots approximate a Gaussian
// (central limit) with sigma ~= 4 px, close to Aero's blur.
// Premultiplied sampling keeps transparent pixels from
// bleeding colour, and edge replication avoids dark fringes.
// Only glass-mask pixels are written back, colourised the
// Aero way: saturation lifted, then a pale blue milkiness.
static w32_u32 w32_compositor_premultiply(w32_u32 px) {
    int a = (int)(px >> 24);
    if (a >= 255) return px;
    if (a <= 0) return 0;
    int r = ((int)((px >> 16) & 0xFF) * a + 127) / 255;
    int g = ((int)((px >> 8) & 0xFF) * a + 127) / 255;
    int b = ((int)(px & 0xFF) * a + 127) / 255;
    return w32_rgba(r, g, b, a);
}
static w32_u32 w32_compositor_glass_colourise(w32_u32 premul) {
    int a = (int)(premul >> 24);
    if (a <= 0) return 0;
    int r = (int)((premul >> 16) & 0xFF) * 255 / a;
    int g = (int)((premul >> 8) & 0xFF) * 255 / a;
    int b = (int)(premul & 0xFF) * 255 / a;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    // Slight saturation lift (Aero glass colours look richer than the
    // raw backdrop), then a whisper of pale glass blue. The tint
    // blend used to be 12%, which stacked with the translucent
    // caption fill into a milky white overlay that washed the
    // backdrop pattern out; 5% keeps the glass hue without
    // hiding what is behind the window.
    int luma = (r * 54 + g * 182 + b * 19) / 255;
    r = luma + (r - luma) * 108 / 100;
    g = luma + (g - luma) * 108 / 100;
    b = luma + (b - luma) * 108 / 100;
    r = (r * 95 + 196 * 5) / 100;
    g = (g * 95 + 214 * 5) / 100;
    b = (b * 95 + 236 * 5) / 100;
    r = w32_compositor_clamp(r, 0, 255);
    g = w32_compositor_clamp(g, 0, 255);
    b = w32_compositor_clamp(b, 0, 255);
    return w32_rgba(r, g, b, a);
}
// Snapshot the backdrop (premultiplied) for a window rect plus
// the blur margin into w32_surface_blur_src, in frame
// coordinates, edge-clamped. Returns 0 when unavailable.
static int w32_compositor_snapshot_backdrop(int rx0, int ry0,
                                            int rx1, int ry1) {
    if (!w32_frame_open || !w32_surface_blur_src) return 0;
    int fw = (int)w32_frame.width, fh = (int)w32_frame.height;
    const int margin = 12; // radius * passes in blur_rect
    int ex0 = rx0 - margin, ey0 = ry0 - margin;
    int ex1 = rx1 + margin, ey1 = ry1 + margin;
    w32_u32* frame = w32_compositor_frame_pixels();
    for (int y = ey0; y < ey1; ++y) {
        int cy = w32_compositor_clamp(y, 0, fh - 1);
        for (int x = ex0; x < ex1; ++x) {
            int cx = w32_compositor_clamp(x, 0, fw - 1);
            w32_surface_blur_src[cy * fw + cx] =
                w32_compositor_premultiply(frame[cy * fw + cx]);
        }
    }
    return 1;
}
// Blur one rect. When `source` is non-NULL it is a premultiplied
// frame-coordinate backdrop snapshot (see above) and is sampled
// instead of the live back buffer, so several strips of the
// same window all see the same unblurred backdrop.
static void w32_compositor_blur_rect(int index, int rx0, int ry0,
                                     int rx1, int ry1,
                                     const w32_u32* source) {
    struct W32Window* win = w32_win(index);
    if (!win || !w32_frame_open || !w32_surface_blur_tmp ||
        !w32_surface_blur_tmp2)
        return;
    int fw = (int)w32_frame.width, fh = (int)w32_frame.height;
    int x0 = w32_compositor_clamp(rx0, 0, fw);
    int y0 = w32_compositor_clamp(ry0, 0, fh);
    int x1 = w32_compositor_clamp(rx1, 0, fw);
    int y1 = w32_compositor_clamp(ry1, 0, fh);
    if (x1 <= x0 || y1 <= y0) return;
    const int radius = 4;
    const int passes = 3;
    const int margin = radius * passes;
    const int span = radius * 2 + 1;
    w32_u32* frame = w32_compositor_frame_pixels();
    w32_u32* snap = w32_surface_blur_tmp;
    w32_u32* horiz = w32_surface_blur_tmp2;
    int ex0 = x0 - margin, ey0 = y0 - margin;
    int ex1 = x1 + margin, ey1 = y1 + margin;
    // Snapshot (premultiplied), edge-clamped to the frame.
    for (int y = ey0; y < ey1; ++y) {
        int cy = w32_compositor_clamp(y, 0, fh - 1);
        for (int x = ex0; x < ex1; ++x) {
            int cx = w32_compositor_clamp(x, 0, fw - 1);
            int tx = w32_compositor_clamp(x, 0, fw - 1);
            int ty = w32_compositor_clamp(y, 0, fh - 1);
            snap[ty * fw + tx] =
                source ? source[cy * fw + cx]
                       : w32_compositor_premultiply(
                             frame[cy * fw + cx]);
        }
    }
    for (int pass = 0; pass < passes; ++pass) {
        // Horizontal: snap -> horiz over the expanded region.
        for (int y = ey0; y < ey1; ++y) {
            int cy = w32_compositor_clamp(y, 0, fh - 1);
            int sr = 0, sg = 0, sb = 0, sa = 0;
            for (int x = ex0 - radius; x <= ex0 + radius; ++x) {
                int cx = w32_compositor_clamp(x, ex0, ex1 - 1);
                cx = w32_compositor_clamp(cx, 0, fw - 1);
                w32_u32 px = snap[cy * fw + cx];
                sr += (int)((px >> 16) & 0xFF);
                sg += (int)((px >> 8) & 0xFF);
                sb += (int)(px & 0xFF);
                sa += (int)(px >> 24);
            }
            for (int x = ex0; x < ex1; ++x) {
                int tx = w32_compositor_clamp(x, 0, fw - 1);
                horiz[cy * fw + tx] = w32_rgba(
                    (sr + span / 2) / span, (sg + span / 2) / span,
                    (sb + span / 2) / span, (sa + span / 2) / span);
                int out_x = w32_compositor_clamp(x - radius, ex0, ex1 - 1);
                int in_x = w32_compositor_clamp(x + radius + 1, ex0, ex1 - 1);
                out_x = w32_compositor_clamp(out_x, 0, fw - 1);
                in_x = w32_compositor_clamp(in_x, 0, fw - 1);
                w32_u32 po = snap[cy * fw + out_x];
                w32_u32 pi = snap[cy * fw + in_x];
                sr += (int)((pi >> 16) & 0xFF) - (int)((po >> 16) & 0xFF);
                sg += (int)((pi >> 8) & 0xFF) - (int)((po >> 8) & 0xFF);
                sb += (int)(pi & 0xFF) - (int)(po & 0xFF);
                sa += (int)(pi >> 24) - (int)(po >> 24);
            }
        }
        // Vertical: horiz -> snap.
        for (int x = ex0; x < ex1; ++x) {
            int cx = w32_compositor_clamp(x, 0, fw - 1);
            int sr = 0, sg = 0, sb = 0, sa = 0;
            for (int y = ey0 - radius; y <= ey0 + radius; ++y) {
                int cy = w32_compositor_clamp(y, ey0, ey1 - 1);
                cy = w32_compositor_clamp(cy, 0, fh - 1);
                w32_u32 px = horiz[cy * fw + cx];
                sr += (int)((px >> 16) & 0xFF);
                sg += (int)((px >> 8) & 0xFF);
                sb += (int)(px & 0xFF);
                sa += (int)(px >> 24);
            }
            for (int y = ey0; y < ey1; ++y) {
                int ty = w32_compositor_clamp(y, 0, fh - 1);
                snap[ty * fw + cx] = w32_rgba(
                    (sr + span / 2) / span, (sg + span / 2) / span,
                    (sb + span / 2) / span, (sa + span / 2) / span);
                int out_y = w32_compositor_clamp(y - radius, ey0, ey1 - 1);
                int in_y = w32_compositor_clamp(y + radius + 1, ey0, ey1 - 1);
                out_y = w32_compositor_clamp(out_y, 0, fh - 1);
                in_y = w32_compositor_clamp(in_y, 0, fh - 1);
                w32_u32 po = horiz[out_y * fw + cx];
                w32_u32 pi = horiz[in_y * fw + cx];
                sr += (int)((pi >> 16) & 0xFF) - (int)((po >> 16) & 0xFF);
                sg += (int)((pi >> 8) & 0xFF) - (int)((po >> 8) & 0xFF);
                sb += (int)(pi & 0xFF) - (int)(po & 0xFF);
                sa += (int)(pi >> 24) - (int)(po >> 24);
            }
        }
    }
    // Write back the blurred rect, colourised. Pixels under an
    // opaque client above are skipped (occlusion clipping).
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            if (w32_compositor_covered(x, y)) {
                ++w32_compositor_occluded_pixels;
                continue;
            }
            frame[y * fw + x] =
                w32_compositor_glass_colourise(snap[y * fw + x]);
        }
    ++w32_compositor_blur_frames;
}


// Blur exactly the glass area of a window: the whole window
// for blur-behind without a region, the given region, or the
// Aero frame (caption strip + side/bottom margins) otherwise.
// Blurring only the frame strips keeps the cost proportional
// to the glass area, not the whole window.
static void w32_compositor_blur_backdrop(int index) {
    struct W32Window* win = w32_win(index);
    if (!win) return;
    struct W32LayeredState* st = &w32_layered[index];
    if (st->blur_region_set) {
        w32_compositor_blur_rect(index, win->x + st->blur_x,
                                 win->y + st->blur_y,
                                 win->x + st->blur_x + st->blur_w,
                                 win->y + st->blur_y + st->blur_h,
                                 (const w32_u32*)0);
        return;
    }
    if (st->blur_enabled || !w32_window_has_caption(win)) {
        w32_compositor_blur_rect(index, win->x, win->y,
                                 win->x + win->w, win->y + win->h,
                                 (const w32_u32*)0);
        return;
    }
    int left, top, right, bottom;
    w32_frame_insets(win, &left, &top, &right, &bottom);
    int ext_l = st->frame_margins_set ? st->frame_margins[0] : 0;
    int ext_r = st->frame_margins_set ? st->frame_margins[1] : 0;
    int ext_t = st->frame_margins_set ? st->frame_margins[2] : 0;
    int ext_b = st->frame_margins_set ? st->frame_margins[3] : 0;
    if (ext_l < 0 || ext_r < 0 || ext_t < 0 || ext_b < 0) {
        w32_compositor_blur_rect(index, win->x, win->y,
                                 win->x + win->w, win->y + win->h,
                                 (const w32_u32*)0);
        return;
    }
    int top_h = top + ext_t;
    int bot_h = bottom + ext_b;
    int left_w = left + ext_l;
    int right_w = right + ext_r;
    // Caption strip (full width), side strips, bottom strip.
    // One backdrop snapshot for all four strips: each strip's
    // blur kernel reaches 12 px past its edge, into the
    // neighbouring strip, and sampling the live back buffer
    // there re-blurred the neighbour's already colourised
    // output, leaving a seam at every strip boundary.
    const w32_u32* source = (const w32_u32*)0;
    if (w32_compositor_snapshot_backdrop(win->x, win->y,
                                         win->x + win->w,
                                         win->y + win->h))
        source = w32_surface_blur_src;
    w32_compositor_blur_rect(index, win->x, win->y,
                             win->x + win->w, win->y + top_h, source);
    w32_compositor_blur_rect(index, win->x, win->y + top_h,
                             win->x + left_w,
                             win->y + win->h - bot_h, source);
    w32_compositor_blur_rect(index, win->x + win->w - right_w,
                             win->y + top_h, win->x + win->w,
                             win->y + win->h - bot_h, source);
    w32_compositor_blur_rect(index, win->x, win->y + win->h - bot_h,
                             win->x + win->w, win->y + win->h, source);
}

// Soft drop shadow: black with a smooth alpha falloff by distance
// outside the (offset) window rect. Analytic falloff instead of a
// blurred mask keeps it allocation-free and exact at the edges.
static void w32_compositor_draw_shadow(int index, int constant_alpha) {
    struct W32Window* win = w32_win(index);
    if (!win || win->maximized || !w32_frame_open) return;
    int fw = (int)w32_frame.width, fh = (int)w32_frame.height;
    const int radius = 16, offset_x = 0, offset_y = 6;
    int x0 = w32_compositor_clamp(win->x + offset_x - radius, 0, fw);
    int y0 = w32_compositor_clamp(win->y + offset_y - radius, 0, fh);
    int x1 = w32_compositor_clamp(win->x + offset_x + win->w + radius,
                                  0, fw);
    int y1 = w32_compositor_clamp(win->y + offset_y + win->h + radius,
                                  0, fh);
    int peak = (88 * constant_alpha + 127) / 255;
    if (peak <= 0) return;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            int dx = 0, dy = 0;
            int rx = win->x + offset_x, ry = win->y + offset_y;
            if (x < rx) dx = rx - x;
            else if (x >= rx + win->w) dx = x - (rx + win->w) + 1;
            if (y < ry) dy = ry - y;
            else if (y >= ry + win->h) dy = y - (ry + win->h) + 1;
            // Inside the window rect the surface covers the
            // shadow anyway; darkening the backdrop there only
            // muddied the translucent caption.
            if (x >= win->x && x < win->x + win->w &&
                y >= win->y && y < win->y + win->h)
                continue;
            int dist2 = dx * dx + dy * dy;
            if (dist2 >= radius * radius) continue;
            // Smoothstep falloff from peak at the edge to 0.
            int t = 255 - dist2 * 255 / (radius * radius);
            int a = (int)((w32_u64)peak * (w32_u64)t * (w32_u64)t *
                          (w32_u64)(765 - 2 * t) / (255u * 255u * 255u));
            if (a <= 0) continue;
            w32_u32* dst = &w32_compositor_frame_pixels()[y * fw + x];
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
    // Blend exactly the window rect. The old +-24 margin also
    // blended stale surface pixels from wherever the window (or
    // a previous, larger one) used to be, leaving ghost fringes
    // after moves and resizes; the shadow is drawn separately.
    int x0 = w32_compositor_clamp(win->x, 0, fw);
    int y0 = w32_compositor_clamp(win->y, 0, fh);
    int x1 = w32_compositor_clamp(win->x + win->w, 0, fw);
    int y1 = w32_compositor_clamp(win->y + win->h, 0, fh);
    int captioned = w32_window_has_caption(win) && !win->maximized;
    int stride = st->surface_w;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (w32_compositor_covered(x, y)) {
                ++w32_compositor_occluded_pixels;
                continue;
            }
            int lx = x - win->x, ly = y - win->y;
            if (lx < 0 || ly < 0 || lx >= stride ||
                ly >= st->surface_h)
                continue;
            w32_u32 src = w32_surface_pixels[ly * stride + lx];
            if (!(src >> 24)) continue;
            if (use_key && (src & 0x00FFFFFFu) == key) continue;
            int alpha = constant_alpha;
            if (captioned) {
                // Aero corners are rounded: the square client
                // fill must not poke out past the glass frame.
                // 4x supersampled coverage anti-aliases the
                // corner instead of a jagged binary cut.
                int cover = 0;
                for (int sy = 0; sy < 2; ++sy)
                    for (int sx = 0; sx < 2; ++sx)
                        if (w32_rounded_inside(lx * 2 + sx,
                                               ly * 2 + sy,
                                               win->w * 2, win->h * 2,
                                               12))
                            ++cover;
                if (!cover) continue;
                if (cover < 4) alpha = alpha * cover / 4;
            }
            w32_u32* dst = &w32_compositor_frame_pixels()[y * fw + x];
            *dst = w32_compositor_blend_pixel(src, *dst, alpha);
            ++w32_compositor_blended_pixels;
        }
    }
    // Damage includes the shadow extent around the window.
    int dx0 = w32_compositor_clamp(win->x - 18, 0, fw);
    int dy0 = w32_compositor_clamp(win->y - 12, 0, fh);
    int dx1 = w32_compositor_clamp(win->x + win->w + 18, 0, fw);
    int dy1 = w32_compositor_clamp(win->y + win->h + 24, 0, fh);
    if (dx0 < w32_compositor_dirty_x0) w32_compositor_dirty_x0 = dx0;
    if (dy0 < w32_compositor_dirty_y0) w32_compositor_dirty_y0 = dy0;
    if (dx1 > w32_compositor_dirty_x1) w32_compositor_dirty_x1 = dx1;
    if (dy1 > w32_compositor_dirty_y1) w32_compositor_dirty_y1 = dy1;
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
            if (st->ulw_per_pixel && !(src >> 24)) continue;
            if (use_key && (src & 0x00FFFFFFu) == key) continue;
            if (!st->ulw_per_pixel &&
                !(st->ulw_flags & W32_ULW_ALPHA))
                src |= 0xFF000000u;
            if (w32_compositor_covered(dx, dy)) {
                ++w32_compositor_occluded_pixels;
                continue;
            }
            w32_u32* dst = &w32_compositor_frame_pixels()[dy * fw + dx];
            *dst = w32_compositor_blend_pixel(src, *dst,
                                              constant_alpha);
            ++w32_compositor_blended_pixels;
        }
    }
    int dx0 = w32_compositor_clamp(win->x, 0, fw);
    int dy0 = w32_compositor_clamp(win->y, 0, fh);
    int dx1 = w32_compositor_clamp(win->x + st->ulw_width, 0, fw);
    int dy1 = w32_compositor_clamp(win->y + st->ulw_height, 0, fh);
    if (dx0 < w32_compositor_dirty_x0) w32_compositor_dirty_x0 = dx0;
    if (dy0 < w32_compositor_dirty_y0) w32_compositor_dirty_y0 = dy0;
    if (dx1 > w32_compositor_dirty_x1) w32_compositor_dirty_x1 = dx1;
    if (dy1 > w32_compositor_dirty_y1) w32_compositor_dirty_y1 = dy1;
    ++w32_compositor_surface_frames;
}
