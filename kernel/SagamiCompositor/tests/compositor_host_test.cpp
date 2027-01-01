// Host unit tests for the Sagami Compositor foundation:
// premultiplied surfaces, the fixed-slot pool, Source Over
// blending (pixel alpha / constant alpha / colour key),
// Z-order, dirty-region damage, box blur, drop shadows, Aero
// glass helpers and backend selection. These run on the build
// host (make test-host-compositor); they prove the software
// compositing logic, not any GPU hardware, which remains
// uninitialised and unverified.

#include "sagami/kernel/SagamiCompositor.hpp"

#include <cstdint>
#include <cstdio>
#include <chrono>
#include <vector>

using namespace sagami::kernel;
using namespace sagami::kernel::compositor;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        ++g_checks;                                                     \
        if (!(cond)) {                                                  \
            ++g_failures;                                               \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

namespace {

// Caller-owned pixel buffer + view, mirroring kernel usage.
struct Owned {
    std::vector<uint32_t> storage;
    Surface surface {};
    Owned(uint32_t width, uint32_t height,
          PixelFormat format = PixelFormat::Argb8888) {
        storage.assign(static_cast<size_t>(width) * height, 0);
        const Status status =
            makeSurface(storage.data(), width, height, format, surface);
        if (status != Status::Ok) {
            std::printf("FAIL Owned surface setup\n");
            ++g_failures;
        }
    }
    PremultipliedPixel at(int32_t x, int32_t y) const {
        return surfacePixel(surface, x, y);
    }
    void set(int32_t x, int32_t y, Rgba color) {
        setSurfacePixel(surface, x, y, premultiply(color));
    }
};

Layer layerOf(const Owned& owned, int32_t x, int32_t y,
              int32_t z = 0) {
    Layer layer {};
    layer.surface = &owned.surface;
    layer.x = x;
    layer.y = y;
    layer.z_order = z;
    return layer;
}

void testFormatsAndColour() {
    const PremultipliedPixel pixel {10, 20, 30, 40};
    CHECK(packPixel(pixel, PixelFormat::Argb8888) == 0x280A141Eu);
    CHECK(packPixel(pixel, PixelFormat::Bgra8888) == 0x1E140A28u);
    CHECK(packPixel(pixel, PixelFormat::Rgba8888) == 0x0A141E28u);
    CHECK(packPixel(pixel, PixelFormat::Abgr8888) == 0x281E140Au);
    CHECK(packPixel(pixel, PixelFormat::Xrgb8888) == 0xFF0A141Eu);
    CHECK(packPixel(pixel, PixelFormat::Bgrx8888) == 0x1E140AFFu);
    for (PixelFormat format :
         {PixelFormat::Argb8888, PixelFormat::Bgra8888,
          PixelFormat::Rgba8888, PixelFormat::Abgr8888}) {
        CHECK(unpackPixel(packPixel(pixel, format), format) == pixel);
        CHECK(formatHasAlpha(format));
    }
    CHECK(!formatHasAlpha(PixelFormat::Xrgb8888));
    CHECK(unpackPixel(0x00112233u, PixelFormat::Xrgb8888).a == 255);

    // Conversion between alpha formats preserves premultiplied
    // values exactly; to X it unpremultiplies (r=64,a=128 is
    // straight r=128) so the visible colour survives.
    const uint32_t argb = packPixel({64, 0, 0, 128},
                                    PixelFormat::Argb8888);
    CHECK(convertPixel(argb, PixelFormat::Argb8888,
                       PixelFormat::Bgra8888) ==
          packPixel({64, 0, 0, 128}, PixelFormat::Bgra8888));
    const PremultipliedPixel as_x = unpackPixel(
        convertPixel(argb, PixelFormat::Argb8888,
                     PixelFormat::Xrgb8888),
        PixelFormat::Xrgb8888);
    CHECK(as_x.r == 128 && as_x.a == 255);
    CHECK(convertPixel(argb, PixelFormat::Argb8888,
                       PixelFormat::Argb8888) == argb);

    const PremultipliedPixel premul = premultiply({255, 128, 0, 128});
    CHECK(premul.r == 128 && premul.g == 64 && premul.a == 128);
    const Rgba straight = unpremultiply(premul);
    CHECK(straight.r == 255 && straight.g == 128 &&
          straight.a == 128);
    CHECK(unpremultiply({0, 0, 0, 0}).a == 0);
    CHECK(premultiply({10, 20, 30, 0}) ==
          (PremultipliedPixel {0, 0, 0, 0}));
}

void testSurfaceValidation() {
    uint32_t buffer[16] {};
    Surface surface {};
    CHECK(makeSurface(nullptr, 4, 4, PixelFormat::Argb8888,
                      surface) == Status::InvalidArgument);
    CHECK(makeSurface(buffer, 0, 4, PixelFormat::Argb8888,
                      surface) == Status::InvalidArgument);
    CHECK(makeSurface(buffer, 4, 4, 3, PixelFormat::Argb8888,
                      surface) == Status::InvalidArgument);
    CHECK(makeSurface(buffer, 20000, 4, PixelFormat::Argb8888,
                      surface) == Status::InvalidArgument);
    CHECK(makeSurface(buffer, 4, 4, 6, PixelFormat::Argb8888,
                      surface) == Status::Ok);
    CHECK(surface.byteSize() == 6u * 4u * 4u);

    // Stride padding is never touched by fills.
    for (uint32_t& value : buffer) {
        value = 0xDEADBEEFu;
    }
    // Rebuild over a big enough buffer with stride 6.
    uint32_t padded[24];
    for (uint32_t& value : padded) {
        value = 0xDEADBEEFu;
    }
    CHECK(makeSurface(padded, 4, 4, 6, PixelFormat::Argb8888,
                      surface) == Status::Ok);
    clearSurface(surface, {255, 0, 0, 255});
    CHECK(padded[0] == 0xFFFF0000u && padded[3] == 0xFFFF0000u);
    CHECK(padded[4] == 0xDEADBEEFu && padded[5] == 0xDEADBEEFu);
    CHECK(surfacePixel(surface, -1, 0).a == 0);
    CHECK(surfacePixel(surface, 4, 0).a == 0);
}

void testPool() {
    alignas(4) static uint8_t backing[4 * 64 * 64];
    SurfacePool pool;
    Surface surface {};
    SurfaceHandle handle {};
    CHECK(pool.acquire(8, 8, PixelFormat::Argb8888, true, surface,
                       handle) == Status::NotInitialized);
    CHECK(pool.init(backing, sizeof(backing), 64 * 64, 5) ==
          Status::InvalidArgument); // backing too small
    CHECK(pool.init(backing, sizeof(backing), 64 * 64, 4) ==
          Status::Ok);
    CHECK(pool.init(backing, sizeof(backing), 64 * 64, 4) ==
          Status::InvalidArgument); // already initialised

    SurfaceHandle handles[4] {};
    for (int i = 0; i < 4; ++i) {
        CHECK(pool.acquire(16, 16, PixelFormat::Argb8888, true,
                           surface, handles[i]) == Status::Ok);
        CHECK(surface.valid() && surfacePixel(surface, 0, 0).a == 0);
    }
    CHECK(pool.stats().slots_in_use == 4);
    CHECK(pool.acquire(16, 16, PixelFormat::Argb8888, true, surface,
                       handle) == Status::PoolExhausted);
    // Larger than a slot: exhaustion, not a crash or allocation.
    CHECK(pool.acquire(64, 64, PixelFormat::Argb8888, true, surface,
                       handle) == Status::PoolExhausted);
    CHECK(pool.acquire(0, 16, PixelFormat::Argb8888, true, surface,
                       handle) == Status::InvalidArgument);

    // Shutdown refuses while slots are checked out (leak).
    CHECK(pool.shutdown() == Status::InvalidArgument);
    CHECK(pool.initialized());

    // Double release and stale handles are rejected.
    CHECK(pool.release(handles[0]) == Status::Ok);
    CHECK(pool.release(handles[0]) == Status::NotAllocated);
    SurfaceHandle reused {};
    CHECK(pool.acquire(16, 16, PixelFormat::Argb8888, false, surface,
                       reused) == Status::Ok);
    CHECK(reused.index == handles[0].index);
    CHECK(pool.release(handles[0]) == Status::NotAllocated);
    CHECK(pool.release(reused) == Status::Ok);

    for (int i = 1; i < 4; ++i) {
        CHECK(pool.release(handles[i]) == Status::Ok);
    }
    CHECK(pool.stats().slots_in_use == 0);
    CHECK(pool.shutdown() == Status::Ok);
    CHECK(pool.shutdown() == Status::NotInitialized);
}

void testBlending() {
    // Pixel alpha Source Over onto opaque black.
    Owned dst(4, 4);
    clearSurface(dst.surface, {0, 0, 0, 255});
    Owned src(4, 4);
    clearSurface(src.surface, {255, 0, 0, 128});
    Layer layer = layerOf(src, 0, 0);
    CompositeStats stats {};
    CHECK(compositeLayers(dst.surface, &layer, 1, dst.surface.bounds(),
                          &stats) == Status::Ok);
    CHECK(dst.at(0, 0).r == 128 && dst.at(0, 0).a == 255);
    CHECK(stats.pixels_blended == 16);
    CHECK(stats.pixels_copied_opaque == 0);

    // Onto transparent: premultiplied result is preserved.
    Owned clear_dst(2, 2);
    clearSurface(clear_dst.surface, {0, 0, 0, 0});
    CHECK(compositeLayers(clear_dst.surface, &layer, 1,
                          clear_dst.surface.bounds()) == Status::Ok);
    CHECK(clear_dst.at(1, 1).r == 128 && clear_dst.at(1, 1).a == 128);

    // Constant alpha over opaque black.
    Owned white(2, 2);
    clearSurface(white.surface, {255, 255, 255, 255});
    Owned black(2, 2);
    clearSurface(black.surface, {0, 0, 0, 255});
    Layer faded = layerOf(white, 0, 0);
    faded.constant_alpha = 128;
    CHECK(compositeLayers(black.surface, &faded, 1,
                          black.surface.bounds()) == Status::Ok);
    CHECK(black.at(0, 0).r == 128 && black.at(0, 0).a == 255);

    // Fully transparent constant alpha skips the layer entirely.
    faded.constant_alpha = 0;
    CompositeStats skip_stats {};
    CHECK(compositeLayers(black.surface, &faded, 1,
                          black.surface.bounds(),
                          &skip_stats) == Status::Ok);
    CHECK(skip_stats.layers_skipped == 1 &&
          skip_stats.layers_drawn == 0);

    // Pixel alpha off: straight colour at full opacity.
    // src premultiplied r=64,a=128 is straight r=128.
    Owned half(1, 1);
    setSurfacePixel(half.surface, 0, 0, {64, 0, 0, 128});
    Owned target(1, 1);
    clearSurface(target.surface, {0, 0, 0, 255});
    Layer no_pixel_alpha = layerOf(half, 0, 0);
    no_pixel_alpha.use_pixel_alpha = false;
    CHECK(compositeLayers(target.surface, &no_pixel_alpha, 1,
                          target.surface.bounds()) == Status::Ok);
    CHECK(target.at(0, 0).r == 128 && target.at(0, 0).a == 255);
}

void testColorKeyAndZOrder() {
    Owned dst(2, 1);
    clearSurface(dst.surface, {0, 0, 255, 255}); // blue
    Owned src(2, 1);
    src.set(0, 0, {255, 0, 255, 255}); // magenta: keyed out
    src.set(1, 0, {0, 255, 0, 255});   // green: drawn
    Layer layer = layerOf(src, 0, 0);
    layer.color_key_enabled = true;
    layer.color_key = {255, 0, 255, 255};
    CompositeStats stats {};
    CHECK(compositeLayers(dst.surface, &layer, 1, dst.surface.bounds(),
                          &stats) == Status::Ok);
    CHECK(dst.at(0, 0).b == 255 && dst.at(0, 0).r == 0);
    CHECK(dst.at(1, 0).g == 255);
    CHECK(stats.pixels_skipped == 1);

    // Colour key compares straight colour, so a translucent
    // magenta pixel is keyed too.
    Owned dst2(1, 1);
    clearSurface(dst2.surface, {0, 0, 255, 255});
    Owned src2(1, 1);
    src2.set(0, 0, {255, 0, 255, 128});
    Layer layer2 = layerOf(src2, 0, 0);
    layer2.color_key_enabled = true;
    layer2.color_key = {255, 0, 255, 0}; // key alpha ignored
    CHECK(compositeLayers(dst2.surface, &layer2, 1,
                          dst2.surface.bounds()) == Status::Ok);
    CHECK(dst2.at(0, 0).b == 255 && dst2.at(0, 0).r == 0);

    // Z-order: array order does not matter, z does; ties keep
    // array order with the later layer on top.
    Owned stack(1, 1);
    clearSurface(stack.surface, {0, 0, 0, 255});
    Owned red(1, 1);
    clearSurface(red.surface, {255, 0, 0, 255});
    Owned green(1, 1);
    clearSurface(green.surface, {0, 255, 0, 255});
    Layer layers[2] = {layerOf(red, 0, 0, 10),
                       layerOf(green, 0, 0, -5)};
    CHECK(compositeLayers(stack.surface, layers, 2,
                          stack.surface.bounds()) == Status::Ok);
    CHECK(stack.at(0, 0).r == 255 && stack.at(0, 0).g == 0);
    Layer tied[2] = {layerOf(red, 0, 0, 3), layerOf(green, 0, 0, 3)};
    CHECK(compositeLayers(stack.surface, tied, 2,
                          stack.surface.bounds()) == Status::Ok);
    CHECK(stack.at(0, 0).g == 255 && stack.at(0, 0).r == 0);
}

void testClippingAndOpaquePath() {
    Owned dst(4, 4);
    clearSurface(dst.surface, {0, 0, 0, 255});
    Owned src(4, 4);
    clearSurface(src.surface, {255, 255, 255, 255});
    // Negative position: only the bottom-right 2x2 lands.
    Layer layer = layerOf(src, -2, -2);
    CHECK(compositeLayers(dst.surface, &layer, 1, dst.surface.bounds()) ==
          Status::Ok);
    CHECK(dst.at(0, 0).r == 255 && dst.at(1, 1).r == 255);
    CHECK(dst.at(2, 2).r == 0);

    // Per-layer clip and destination clip both apply.
    Owned dst2(4, 4);
    clearSurface(dst2.surface, {0, 0, 0, 255});
    Layer clipped = layerOf(src, 0, 0);
    clipped.has_clip = true;
    clipped.clip = {1, 1, 2, 2};
    CHECK(compositeLayers(dst2.surface, &clipped, 1, {0, 0, 2, 4}) ==
          Status::Ok);
    CHECK(dst2.at(1, 1).r == 255);
    CHECK(dst2.at(2, 1).r == 0); // outside destination clip
    CHECK(dst2.at(0, 0).r == 0); // outside layer clip

    // Hostile coordinates clip to nothing instead of wrapping.
    Layer hostile = layerOf(src, 2000000000, 0);
    CompositeStats stats {};
    CHECK(compositeLayers(dst2.surface, &hostile, 1,
                          dst2.surface.bounds(), &stats) == Status::Ok);
    CHECK(stats.layers_skipped == 1);

    // Opaque XRGB -> XRGB takes the row-copy path.
    Owned xdst(8, 8, PixelFormat::Xrgb8888);
    clearSurface(xdst.surface, {0, 0, 0, 255});
    Owned xsrc(8, 8, PixelFormat::Xrgb8888);
    clearSurface(xsrc.surface, {10, 20, 30, 255});
    Layer xlayer = layerOf(xsrc, 0, 0);
    CompositeStats xstats {};
    CHECK(compositeLayers(xdst.surface, &xlayer, 1,
                          xdst.surface.bounds(), &xstats) == Status::Ok);
    CHECK(xstats.pixels_copied_opaque == 64);
    CHECK(xstats.pixels_blended == 0);
    CHECK(xdst.at(7, 7).r == 10 && xdst.at(7, 7).a == 255);

    // Invalid layers are rejected before anything is drawn.
    Layer bad {};
    bad.surface = nullptr;
    bad.visible = true;
    CHECK(compositeLayers(dst2.surface, &bad, 1,
                          dst2.surface.bounds()) ==
          Status::InvalidArgument);
    CHECK(compositeLayers(dst2.surface, nullptr, 1,
                          dst2.surface.bounds()) ==
          Status::InvalidArgument);
    CHECK(compositeLayers(dst2.surface, &clipped, max_layers + 1,
                          dst2.surface.bounds()) ==
          Status::InvalidArgument);
}

void testConvertSurface() {
    Owned src(2, 2, PixelFormat::Bgra8888);
    clearSurface(src.surface, {10, 20, 30, 40});
    Owned dst(2, 2, PixelFormat::Rgba8888);
    CHECK(convertSurfaceRegion(dst.surface, src.surface,
                               src.surface.bounds()) == Status::Ok);
    CHECK(dst.at(0, 0) == src.at(0, 0));
    // In-place conversion is safe.
    CHECK(convertSurfaceRegion(src.surface, src.surface,
                               src.surface.bounds()) == Status::Ok);
    CHECK(src.at(1, 1).a == 40);
}

void testBlur() {
    Owned scratch(16, 16);
    // Uniform surface is unchanged by blur (edge replication,
    // no darkening at the borders).
    Owned uniform(8, 8);
    clearSurface(uniform.surface, {100, 50, 200, 255});
    CHECK(blurBoxRegion(uniform.surface, uniform.surface.bounds(), 3,
                        2, scratch.surface) == Status::Ok);
    CHECK(uniform.at(0, 0).r == 100 && uniform.at(7, 7).b == 200);
    CHECK(uniform.at(0, 0).a == 255);

    // Impulse: one white pixel in 5x5, radius 1, one iteration
    // spreads to a 3x3 block of ~255/9=28, corners stay black.
    Owned impulse(5, 5);
    clearSurface(impulse.surface, {0, 0, 0, 255});
    impulse.set(2, 2, {255, 255, 255, 255});
    CHECK(blurBoxRegion(impulse.surface, impulse.surface.bounds(), 1,
                        1, scratch.surface) == Status::Ok);
    CHECK(impulse.at(2, 2).r == 28);
    CHECK(impulse.at(1, 1).r == 28);
    CHECK(impulse.at(0, 0).r == 0);
    CHECK(impulse.at(2, 2).a == 255);

    // Premultiplied invariant survives blur: no channel may
    // exceed alpha (transparent pixels bleed no colour).
    Owned alpha_edge(8, 8);
    clearSurface(alpha_edge.surface, {0, 0, 0, 0});
    fillSurfaceRect(alpha_edge.surface, {0, 0, 4, 8},
                    {255, 255, 255, 255});
    CHECK(blurBoxRegion(alpha_edge.surface,
                        alpha_edge.surface.bounds(), 2, 2,
                        scratch.surface) == Status::Ok);
    for (int32_t y = 0; y < 8; ++y) {
        for (int32_t x = 0; x < 8; ++x) {
            const PremultipliedPixel p = alpha_edge.at(x, y);
            CHECK(p.r <= p.a && p.g <= p.a && p.b <= p.a);
        }
    }
    // The edge softens: just right of it is partial alpha.
    CHECK(alpha_edge.at(4, 4).a > 0 && alpha_edge.at(4, 4).a < 255);
    // Two iterations reach the left border from the edge, but
    // only faintly: alpha there stays close to opaque.
    CHECK(alpha_edge.at(0, 4).a > 200);

    // Region-limited blur leaves pixels outside alone.
    Owned region(8, 8);
    clearSurface(region.surface, {0, 0, 0, 255});
    region.set(4, 4, {255, 255, 255, 255});
    CHECK(blurBoxRegion(region.surface, {3, 3, 3, 3}, 1, 1,
                        scratch.surface) == Status::Ok);
    CHECK(region.at(4, 4).r > 0 && region.at(4, 4).r < 255);
    CHECK(region.at(0, 0).r == 0);

    // Bad scratch / parameters are rejected.
    Owned tiny(2, 2);
    CHECK(blurBoxRegion(uniform.surface, uniform.surface.bounds(), 1,
                        1, tiny.surface) == Status::InvalidArgument);
    CHECK(blurBoxRegion(uniform.surface, uniform.surface.bounds(), 1,
                        0, scratch.surface) == Status::InvalidArgument);
    CHECK(blurBoxRegion(uniform.surface, uniform.surface.bounds(), 1,
                        1, uniform.surface) == Status::InvalidArgument);
    Owned xscratch(16, 16, PixelFormat::Xrgb8888);
    CHECK(blurBoxRegion(uniform.surface, uniform.surface.bounds(), 1,
                        1, xscratch.surface) ==
          Status::InvalidArgument);
    // Gaussian (binomial) blur: impulse peaks at the centre
    // and falls off smoothly, unlike the flat box profile.
    Owned gauss(9, 9);
    clearSurface(gauss.surface, {0, 0, 0, 255});
    gauss.set(4, 4, {255, 255, 255, 255});
    CHECK(blurGaussianRegion(gauss.surface, gauss.surface.bounds(),
                             4, 1, scratch.surface) == Status::Ok);
    CHECK(gauss.at(4, 4).r > gauss.at(5, 4).r);
    CHECK(gauss.at(5, 4).r > gauss.at(7, 4).r);
    CHECK(gauss.at(7, 4).r > 0);
    CHECK(gauss.at(4, 4).a == 255);
    Owned gauss_uniform(8, 8);
    clearSurface(gauss_uniform.surface, {100, 50, 200, 255});
    CHECK(blurGaussianRegion(gauss_uniform.surface,
                             gauss_uniform.surface.bounds(), 4, 2,
                             scratch.surface) == Status::Ok);
    CHECK(gauss_uniform.at(0, 0).r == 100 &&
          gauss_uniform.at(7, 7).b == 200);

    // Radius 0 is a no-op success.
    CHECK(blurBoxRegion(uniform.surface, uniform.surface.bounds(), 0,
                        1, scratch.surface) == Status::Ok);
    CHECK(uniform.at(0, 0).r == 100);
}

void testShadow() {
    ShadowParams params {};
    params.radius = 8;
    params.alpha = 140;
    uint32_t width = 0;
    uint32_t height = 0;
    CHECK(shadowSurfaceSize(40, 40, params, width, height));
    CHECK(width == 56 && height == 56);
    CHECK(!shadowSurfaceSize(0, 40, params, width, height));

    Owned shadow(width, height);
    Owned scratch(width, height);
    CHECK(generateShadowSurface(shadow.surface, 40, 40, params,
                                scratch.surface) == Status::Ok);
    // Interior keeps peak alpha; corners fade out but the blur
    // reaches them; the falloff is monotonic toward the edge.
    CHECK(shadow.at(28, 28).a == 140);
    CHECK(shadow.at(0, 0).a > 0 && shadow.at(0, 0).a < 140);
    CHECK(shadow.at(0, 28).a < shadow.at(4, 28).a);
    CHECK(shadow.at(4, 28).a < 140);
    CHECK(shadow.at(28, 28).r == 0); // black shadow

    // Radius 0: exact silhouette, nothing outside it.
    ShadowParams sharp {};
    sharp.radius = 0;
    sharp.corner_radius = 0;
    sharp.alpha = 200;
    Owned sharp_shadow(10, 10);
    Owned sharp_scratch(10, 10);
    CHECK(generateShadowSurface(sharp_shadow.surface, 10, 10, sharp,
                                sharp_scratch.surface) == Status::Ok);
    CHECK(sharp_shadow.at(0, 0).a == 200);
    CHECK(sharp_shadow.at(9, 9).a == 200);

    // Composite with offset: below the window darkens, far
    // above it does not.
    Owned dst(80, 80);
    clearSurface(dst.surface, {255, 255, 255, 255});
    ShadowParams drop {};
    drop.offset_x = 6;
    drop.offset_y = 8;
    drop.radius = 4;
    drop.alpha = 160;
    uint32_t sw = 0;
    uint32_t sh = 0;
    CHECK(shadowSurfaceSize(40, 40, drop, sw, sh));
    Owned shadow_surface(sw, sh);
    Owned shadow_scratch(sw, sh);
    CHECK(compositeDropShadow(dst.surface, {20, 20, 40, 40}, drop,
                              shadow_surface.surface,
                              shadow_scratch.surface,
                              dst.surface.bounds()) == Status::Ok);
    // Shadow centre sits at window centre + offset.
    CHECK(dst.at(46, 48).r < 255);
    CHECK(dst.at(40, 4).r == 255);
    CHECK(dst.at(4, 40).r == 255);
}

void testGlass() {
    Owned scratch(32, 32);
    // Uniform backdrop + tint: exact blend arithmetic.
    Owned backdrop(16, 16);
    clearSurface(backdrop.surface, {0, 0, 255, 255});
    Owned dst(16, 16);
    GlassParams glass {};
    glass.tint = {255, 0, 0, 255};
    glass.tint_alpha = 128;
    glass.blur_radius = 4;
    glass.sheen_alpha = 0;
    CHECK(compositeGlassPanel(dst.surface, backdrop.surface,
                              dst.surface.bounds(), glass,
                              scratch.surface) == Status::Ok);
    CHECK(dst.at(8, 8).r == 128 && dst.at(8, 8).b == 127);
    CHECK(dst.at(8, 8).a == 255);

    // Backdrop blur softens a hard edge inside the panel.
    Owned edge_backdrop(32, 16);
    clearSurface(edge_backdrop.surface, {0, 0, 0, 255});
    fillSurfaceRect(edge_backdrop.surface, {16, 0, 16, 16},
                    {255, 255, 255, 255});
    Owned panel(32, 16);
    GlassParams blur_glass {};
    blur_glass.tint_alpha = 0;
    blur_glass.sheen_alpha = 0;
    blur_glass.blur_radius = 4;
    blur_glass.blur_iterations = 2;
    CHECK(compositeGlassPanel(panel.surface, edge_backdrop.surface,
                              panel.surface.bounds(), blur_glass,
                              scratch.surface) == Status::Ok);
    CHECK(panel.at(15, 8).r > 0 && panel.at(15, 8).r < 255);
    CHECK(panel.at(16, 8).r > panel.at(15, 8).r);
    CHECK(panel.at(0, 8).r == 0);
    CHECK(panel.at(31, 8).r == 255);

    // In-place glass (backdrop == destination) works.
    CHECK(compositeGlassPanel(panel.surface, panel.surface,
                              panel.surface.bounds(), blur_glass,
                              scratch.surface) == Status::Ok);

    // Title bar: highlight row lighter, border row darker than
    // the row above it, on a uniform backdrop.
    Owned title_backdrop(32, 16);
    clearSurface(title_backdrop.surface, {80, 80, 80, 255});
    Owned title(32, 16);
    TitleBarGlassParams title_params {};
    title_params.glass.tint_alpha = 0;
    title_params.glass.sheen_alpha = 0;
    title_params.glass.blur_radius = 2;
    CHECK(compositeTitleBarGlass(title.surface,
                                 title_backdrop.surface,
                                 title.surface.bounds(), title_params,
                                 scratch.surface) == Status::Ok);
    CHECK(title.at(16, 0).r > title.at(16, 1).r);
    CHECK(title.at(16, 15).r < title.at(16, 14).r);
    CHECK(title.at(16, 8).r == 80);
}

void testBackendAndCompositor() {
    const BackendInfo software = queryBackend(BackendKind::Software);
    CHECK(software.available && !software.hardware_accelerated);
    const BackendInfo intel = queryBackend(BackendKind::Intel);
    CHECK(!intel.available && intel.hardware_accelerated);
    const BackendInfo nvidia = queryBackend(BackendKind::Nvidia);
    CHECK(!nvidia.available);
    // Selection never returns an unavailable backend.
    CHECK(selectBackend(BackendKind::Intel).kind ==
          BackendKind::Software);
    CHECK(selectBackend(BackendKind::Nvidia).kind ==
          BackendKind::Software);

    Compositor compositor;
    CHECK(!compositor.initialized());
    CHECK(compositor.state() == CompositorState::Uninitialized);
    Owned dst(16, 16);
    clearSurface(dst.surface, {0, 0, 0, 255});
    CHECK(compositor.composite(dst.surface, nullptr, 0) ==
          Status::NotInitialized);
    CHECK(compositor.init(0, 16, BackendKind::Software) ==
          Status::InvalidArgument);
    // Asking for Intel falls back to software, honestly labelled.
    CHECK(compositor.init(16, 16, BackendKind::Intel) == Status::Ok);
    CHECK(compositor.initialized());
    CHECK(compositor.backend().kind == BackendKind::Software);
    CHECK(!compositor.backend().hardware_accelerated);

    Owned src(16, 16);
    clearSurface(src.surface, {255, 255, 255, 255});
    Layer layer = layerOf(src, 0, 0);

    // No damage: composite is a no-op.
    CHECK(!compositor.hasDamage());
    CHECK(compositor.composite(dst.surface, &layer, 1) == Status::Ok);
    CHECK(dst.at(0, 0).r == 0);

    // Damage only redraws the damaged rect, then clears.
    compositor.addDamage({2, 2, 4, 4});
    CHECK(compositor.hasDamage());
    CHECK(compositor.damage().count == 1);
    CHECK(compositor.composite(dst.surface, &layer, 1) == Status::Ok);
    CHECK(dst.at(3, 3).r == 255);
    CHECK(dst.at(0, 0).r == 0);
    CHECK(!compositor.hasDamage());

    // Overlapping damage coalesces (DirtyRegion reuse); far
    // apart damage stays separate; hostile rects are clamped.
    compositor.addDamage({0, 0, 4, 4});
    compositor.addDamage({2, 2, 4, 4});
    CHECK(compositor.damage().count == 1);
    compositor.addDamage({12, 12, 2, 2});
    CHECK(compositor.damage().count == 2);
    compositor.clearDamage();
    compositor.addDamage({2000000000, 0, 2000000000, 4});
    CHECK(!compositor.hasDamage());
    compositor.addDamage({-8, -8, 12, 12});
    CHECK(compositor.damage().count == 1);
    CHECK(compositor.damage().rects[0].x == 0 &&
          compositor.damage().rects[0].width == 4);

    // Full composite ignores damage and clears it.
    CHECK(compositor.compositeFull(dst.surface, &layer, 1) ==
          Status::Ok);
    CHECK(dst.at(0, 0).r == 255 && dst.at(15, 15).r == 255);
    CHECK(!compositor.hasDamage());

    // Destination size must match the compositor.
    Owned wrong(8, 8);
    CHECK(compositor.compositeFull(wrong.surface, &layer, 1) ==
          Status::InvalidArgument);

    compositor.shutdown();
    CHECK(!compositor.initialized());
    CHECK(compositor.compositeFull(dst.surface, &layer, 1) ==
          Status::NotInitialized);
}

} // namespace

void testOcclusionAndBenchmark() {
    // A translucent layer under a structurally opaque layer:
    // covered pixels are culled, visible ones still blend.
    Owned dst(64, 64);
    clearSurface(dst.surface, {0, 0, 0, 255});
    Owned under(64, 64);
    clearSurface(under.surface, {255, 0, 0, 128});
    Owned over(32, 32, PixelFormat::Xrgb8888);
    clearSurface(over.surface, {0, 255, 0, 255});
    Layer layers[2] {};
    layers[0] = layerOf(under, 0, 0, 0);
    layers[1] = layerOf(over, 16, 16, 1);
    CompositeStats stats {};
    CHECK(compositeLayers(dst.surface, layers, 2,
                          dst.surface.bounds(), &stats) ==
          Status::Ok);
    CHECK(stats.pixels_occluded == 32u * 32u);
    CHECK(dst.at(20, 20).g == 255 && dst.at(20, 20).r == 0);
    CHECK(dst.at(4, 4).r > 100);

    // Load measurement: the QEMU scene shape on the host --
    // opaque backdrop, blurred glass panel, 50% layered panel.
    Owned backdrop(1024, 768);
    for (int32_t y = 0; y < 768; ++y) {
        fillSurfaceRect(backdrop.surface, {0, y, 1024, 1},
                        {static_cast<uint8_t>(y / 4),
                         static_cast<uint8_t>(120 + y / 8),
                         static_cast<uint8_t>(220 - y / 8), 255});
    }
    Owned frame(1024, 768);
    Owned scratch(1024, 768);
    Owned layered(340, 230);
    clearSurface(layered.surface, {238, 246, 252, 255});
    Layer stack[1] {};
    stack[0] = layerOf(layered, 360, 250, 0);
    stack[0].constant_alpha = 128;
    GlassParams glass {};
    glass.blur_radius = 4;
    const int iterations = 50;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i) {
        clearSurface(frame.surface, {0, 0, 0, 0});
        Layer back[1] {};
        back[0] = layerOf(backdrop, 0, 0, 0);
        (void)compositeLayers(frame.surface, back, 1,
                        frame.surface.bounds());
        (void)compositeGlassPanel(frame.surface, frame.surface,
                            {190, 140, 460, 300}, glass,
                            scratch.surface);
        (void)compositeLayers(frame.surface, stack, 1,
                        frame.surface.bounds());
    }
    const auto elapsed = std::chrono::duration_cast<
        std::chrono::microseconds>(
        std::chrono::steady_clock::now() - start);
    std::printf("compositor benchmark: 1024x768 backdrop + "
                "460x300 glass blur + 340x230 layered 50%%: "
                "%.2f ms/frame over %d frames (host)\n",
                static_cast<double>(elapsed.count()) /
                    iterations / 1000.0,
                iterations);
}

int main() {
    testFormatsAndColour();
    testSurfaceValidation();
    testPool();
    testBlending();
    testColorKeyAndZOrder();
    testClippingAndOpaquePath();
    testConvertSurface();
    testBlur();
    testShadow();
    testGlass();
    testBackendAndCompositor();
    testOcclusionAndBenchmark();
    std::printf("compositor host tests: %d checks, %d failures\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
