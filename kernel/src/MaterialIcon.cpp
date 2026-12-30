#include "sagami/kernel/MaterialIcon.hpp"

#include "sagami/kernel/SvgPath.hpp"

// Glyph path data: Google Material Icons (Apache License 2.0, see
// NOTICE). Close/minimize/maximize/restore, terminal, folder,
// settings, apps, monitor and sports_esports are the same paths
// SagamiLinux uses in src/wm/icons.c.
namespace sagami::kernel {
namespace {

const char* glyphPath(MaterialIcon icon) {
    switch (icon) {
    case MaterialIcon::Close:
        return "M19 6.41L17.59 5 12 10.59 6.41 5 5 6.41 10.59 12 5 17.59 6.41 19 12 13.41 17.59 19 19 17.59 13.41 12z";
    case MaterialIcon::Minimize:
        return "M6 19h12v2H6z";
    case MaterialIcon::Maximize:
        return "M18 4H6c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h12c1.1 0 2-.9 2-2V6c0-1.1-.9-2-2-2zm0 14H6V6h12v12z";
    case MaterialIcon::Restore:
        return "M3 5H1v16c0 1.1.9 2 2 2h16v-2H3V5zm18-4H7c-1.1 0-2 .9-2 2v14c0 1.1.9 2 2 2h14c1.1 0 2-.9 2-2V3c0-1.1-.9-2-2-2zm0 16H7V3h14v14z";
    case MaterialIcon::Terminal:
        return "M20 4H4a2 2 0 0 0-2 2v12a2 2 0 0 0 2 2h16c1.1 0 2-.9 2-2V6a2 2 0 0 0-2-2"
               "m0 14H4V8h16zm-2-1h-6v-2h6zM7.5 17l-1.41-1.41L8.67 13l-2.59-2.59L7.5 9l4 4z";
    case MaterialIcon::Folder:
        return "M10 4H4c-1.1 0-1.99.9-1.99 2L2 18c0 1.1.9 2 2 2h16c1.1 0 2-.9 2-2V8c0-1.1-.9-2-2-2h-8l-2-2z";
    case MaterialIcon::Settings:
        return "M19.14 12.94c.04-.3.06-.61.06-.94s-.02-.64-.07-.94l2.03-1.58c.18-.14.23-.41.12-.61l-1.92-3.32c-.12-.22-.37-.29-.59-.22l-2.39.96c-.5-.38-1.03-.7-1.62-.94L14.4 2.81c-.04-.24-.24-.41-.48-.41h-3.84c-.24 0-.43.17-.47.41l-.36 2.54c-.59.24-1.13.57-1.62.94l-2.39-.96c-.22-.08-.47 0-.59.22L2.74 8.87c-.12.21-.08.47.12.61l2.03 1.58c-.05.3-.09.63-.09.94s.02.64.07.94l-2.03 1.58c-.18.14-.23.41-.12.61l1.92 3.32c.12.22.37.29.59.22l2.39-.96c.5.38 1.03.7 1.62.94l.36 2.54c.05.24.24.41.48.41h3.84c.24 0 .44-.17.47-.41l.36-2.54c.59-.24 1.13-.56 1.62-.94l2.39.96c.22.08.47 0 .59-.22l1.92-3.32c.12-.22.07-.47-.12-.61l-2.01-1.58zM12 15.6c-1.98 0-3.6-1.62-3.6-3.6s1.62-3.6 3.6-3.6 3.6 1.62 3.6 3.6-1.62 3.6-3.6 3.6z";
    case MaterialIcon::Info:
        return "M12 2C6.48 2 2 6.48 2 12s4.48 10 10 10 10-4.48 10-10S17.52 2 12 2zm1 15h-2v-6h2v6zm0-8h-2V7h2v2z";
    case MaterialIcon::Monitor:
        // Material "tv" path. The previous hand-adapted data put the
        // outer right edge at x=21, exactly where the inner cutout
        // ends, so the right border vanished; the genuine path
        // reaches x=23 and keeps a 2-unit border on every side.
        return "M21 3H3c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h5v2h8v-2h5c1.1 0 1.99-.9 1.99-2L23 5c0-1.1-.9-2-2-2zm0 14H3V5h18v12z";
    case MaterialIcon::Brush:
        return "M7 14c-1.66 0-3 1.34-3 3 0 1.31-1.16 2-2 2 .92 1.22 2.49 2 4 2 2.21 0 4-1.79 4-4 0-1.66-1.34-3-3-3zm13.71-9.37l-1.34-1.34c-.39-.39-1.02-.39-1.41 0L9 12.25 11.75 15l8.96-8.96c.39-.39.39-1.02 0-1.41z";
    case MaterialIcon::Apps:
        return "M4 8h4V4H4v4zm6 12h4v-4h-4v4zm-6 0h4v-4H4v4zm0-6h4v-4H4v4zm6 0h4v-4h-4v4zm6-10v4h4V4h-4zm-6 4h4V4h-4v4zm6 6h4v-4h-4v4zm0 6h4v-4h-4v4z";
    case MaterialIcon::Schedule:
        return "M11.99 2C6.47 2 2 6.48 2 12s4.47 10 9.99 10C17.52 22 22 17.52 22 12S17.52 2 11.99 2zM12 20c-4.42 0-8-3.58-8-8s3.58-8 8-8 8 3.58 8 8-3.58 8-8 8zm.5-13H11v6l5.25 3.15.75-1.23-4.5-2.67z";
    case MaterialIcon::SportsEsports:
        return "M21.58 16.09l-1.09-7.66A3.996 3.996 0 0 0 16.53 5H7.47C5.48 5 3.79 6.46 3.51 8.43l-1.09 7.66"
               "a2.545 2.545 0 0 0 4.32 2.16L9 16h6l2.25 2.25c.48.48 1.13.75 1.8.75c1.56 0 2.75-1.37 2.53-2.91z"
               "M11 11H9v2H8v-2H6v-1h2V8h1v2h2v1zm4-1c-.55 0-1-.45-1-1s.45-1 1-1 1 .45 1 1-.45 1-1 1"
               "zm2 3c-.55 0-1-.45-1-1s.45-1 1-1 1 .45 1 1-.45 1-1 1z";
    case MaterialIcon::Count:
        return nullptr;
    }
    return nullptr;
}

// Alpha masks are cached per icon and size: parsing and
// rasterising on every frame would waste the render budget.
// Sizes in use are 16/18/40; the cache holds a few of each.
constexpr int32_t kMaxIconSize = 64;
struct AlphaCacheEntry {
    MaterialIcon icon = MaterialIcon::Count;
    int32_t size = 0;
    uint8_t alpha[kMaxIconSize * kMaxIconSize] {};
};
AlphaCacheEntry alpha_cache[24] {};
uint32_t alpha_cache_count = 0;

const uint8_t* alphaFor(MaterialIcon icon, int32_t size) {
    if (size <= 0 || size > kMaxIconSize) return nullptr;
    for (uint32_t i = 0; i < alpha_cache_count; ++i) {
        if (alpha_cache[i].icon == icon && alpha_cache[i].size == size) {
            return alpha_cache[i].alpha;
        }
    }
    if (alpha_cache_count >= 24) return nullptr;
    // The parser holds fixed point buffers; keep it off the stack.
    static SvgPath path;
    if (!path.parse(glyphPath(icon), size)) return nullptr;
    AlphaCacheEntry& entry = alpha_cache[alpha_cache_count];
    if (!path.rasterize(size, entry.alpha)) return nullptr;
    entry.icon = icon;
    entry.size = size;
    ++alpha_cache_count;
    return entry.alpha;
}

} // namespace

void drawMaterialIcon(Framebuffer& framebuffer, MaterialIcon icon,
                      int32_t x, int32_t y, int32_t size, Rgba color,
                      uint8_t alpha) {
    if (alpha == 0) return;
    const uint8_t* mask = alphaFor(icon, size);
    if (mask == nullptr) return;
    for (int32_t py = 0; py < size; ++py) {
        for (int32_t px = 0; px < size; ++px) {
            const uint32_t coverage = mask[py * size + px];
            if (coverage == 0) continue;
            const uint8_t blended = static_cast<uint8_t>(coverage * alpha / 255u);
            framebuffer.blendPixel(x + px, y + py, color, blended);
        }
    }
}

} // namespace sagami::kernel
