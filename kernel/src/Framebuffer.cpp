#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/BasicDisplay.hpp"
#include "sagami/kernel/BasicRender.hpp"
#include "sagami/kernel/Gpu2d.hpp"
#include "sagami/kernel/Cursor.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/Rtc.hpp"
#include "sagami/kernel/MaterialIcon.hpp"
#include "sagami/kernel/WindowChrome.hpp"
#include "sagami/kernel/generated/WallpaperData.hpp"

#ifndef SAGAMI_BUILD_ID
#define SAGAMI_BUILD_ID "prerelease.unknown"
#endif

namespace sagami::kernel {

namespace {

int32_t maxInt(int32_t a, int32_t b) {
    return a > b ? a : b;
}

int32_t minInt(int32_t a, int32_t b) {
    return a < b ? a : b;
}

int32_t absInt(int32_t value) {
    return value < 0 ? -value : value;
}

bool rectsIntersect(Rect a, Rect b) {
    return a.x < b.x + b.width &&
           a.x + a.width > b.x &&
           a.y < b.y + b.height &&
           a.y + a.height > b.y;
}

Rgba mix(Rgba a, Rgba b, uint32_t amount, uint32_t max_amount) {
    return {
        static_cast<uint8_t>((a.r * (max_amount - amount) + b.r * amount) / max_amount),
        static_cast<uint8_t>((a.g * (max_amount - amount) + b.g * amount) / max_amount),
        static_cast<uint8_t>((a.b * (max_amount - amount) + b.b * amount) / max_amount),
        255,
    };
}

// Coverage of one pixel by the rounded rect, 0..16, from 4x4
// supersampling. The rect is the continuous region
// [x, x+width] x [y, y+height] with corner arcs of `radius`;
// binary in/out tests made the corners visibly jagged (desktop
// icon tiles), so edge pixels blend by their covered fraction.
// Fixed point at 1/8 px: sample centres are odd eighths.
int32_t roundedCoverage(Rect rect, int32_t radius, int32_t x, int32_t y) {
    if (radius <= 0) {
        return x >= rect.x && x < rect.x + rect.width && y >= rect.y &&
                       y < rect.y + rect.height
                   ? 16
                   : 0;
    }
    const int32_t r8 = radius * 8;
    const int32_t inner_left = (rect.x + radius) * 8;
    const int32_t inner_right = (rect.x + rect.width - radius) * 8;
    const int32_t inner_top = (rect.y + radius) * 8;
    const int32_t inner_bottom = (rect.y + rect.height - radius) * 8;
    int32_t covered = 0;
    for (int32_t sy = 0; sy < 4; ++sy) {
        const int32_t py = y * 8 + sy * 2 + 1;
        const int32_t cy = py < inner_top ? inner_top
                           : py > inner_bottom ? inner_bottom : py;
        const int32_t dy = py - cy;
        for (int32_t sx = 0; sx < 4; ++sx) {
            const int32_t px = x * 8 + sx * 2 + 1;
            const int32_t cx = px < inner_left ? inner_left
                               : px > inner_right ? inner_right : px;
            const int32_t dx = px - cx;
            if (dx * dx + dy * dy <= r8 * r8) {
                ++covered;
            }
        }
    }
    return covered;
}

int32_t textWidth(const char* text) {
    return BitmapFont(FontKind::Ui).textWidth(text);
}

void drawRightAlignedText(Framebuffer& framebuffer, BitmapFont& font, int32_t right, int32_t y, const char* text, Rgba color) {
    const int32_t x = right - textWidth(text);
    font.drawText(framebuffer, x + 1, y + 1, text, {0, 0, 0, 210});
    font.drawText(framebuffer, x, y, text, color);
}

} // namespace

Framebuffer::Framebuffer(const FramebufferInfo& info)
    : buffer_(reinterpret_cast<volatile uint8_t*>(static_cast<uintptr_t>(info.address))),
      front_buffer_(reinterpret_cast<volatile uint8_t*>(static_cast<uintptr_t>(info.address))),
      pitch_(info.pitch),
      width_(info.width),
      height_(info.height),
      bpp_(info.bpp),
      type_(info.type),
      red_pos_(info.red_pos),
      green_pos_(info.green_pos),
      blue_pos_(info.blue_pos),
      red_mask_(info.red_mask == 0 ? 8 : info.red_mask),
      green_mask_(info.green_mask == 0 ? 8 : info.green_mask),
      blue_mask_(info.blue_mask == 0 ? 8 : info.blue_mask) {
}

void Framebuffer::setDrawBuffer(volatile uint8_t* buffer) {
    buffer_ = buffer;
}

void Framebuffer::setClip(Rect clip) {
    clip_ = clip;
}

extern "C" void* memcpy(void* dest, const void* src, size_t n);
extern "C" void memset32(uint32_t* dest, uint32_t value, size_t count);

void Framebuffer::copyRectFrom(const Framebuffer& source_buffer, Rect rect) {
    // Render blit through BasicRender. Same-format surfaces take
    // the row-copy path; differing channel layouts convert per
    // pixel instead of copying raw values into wrong channels.
    if (pixelLayout() == source_buffer.pixelLayout()) {
        basicRenderCopyRect(
            const_cast<uint8_t*>(buffer_), pitch_,
            const_cast<const uint8_t*>(source_buffer.buffer_),
            source_buffer.pitch_, width_, height_, clip_, rect);
        return;
    }
    const Rect clipped = clipRectToSurface(rect, width_, height_, clip_);
    for (int32_t y = clipped.y; y < clipped.y + clipped.height; ++y) {
        auto* destination = reinterpret_cast<volatile uint32_t*>(
            buffer_ + static_cast<size_t>(y) * pitch_);
        const auto* source = reinterpret_cast<const volatile uint32_t*>(
            source_buffer.buffer_ +
            static_cast<size_t>(y) * source_buffer.pitch_);
        for (int32_t x = clipped.x; x < clipped.x + clipped.width; ++x) {
            destination[x] = pack(source_buffer.unpack(source[x]));
        }
    }
}

void Framebuffer::presentFrom(const Framebuffer& back_buffer) {
    // Scanout present through BasicDisplay. Only visible pixels
    // are copied (no pitch padding), and differing pitches or
    // channel layouts are handled instead of assumed away.
    if (pixelLayout() == back_buffer.pixelLayout()) {
        basicDisplayPresent(
            const_cast<uint8_t*>(front_buffer_), pitch_,
            const_cast<const uint8_t*>(back_buffer.buffer_),
            back_buffer.pitch_, width_, height_);
        return;
    }
    presentRectFrom(back_buffer,
                    {0, 0, static_cast<int32_t>(width_),
                     static_cast<int32_t>(height_)});
}

void Framebuffer::presentRectFrom(const Framebuffer& back_buffer, Rect rect) {
    if (pixelLayout() == back_buffer.pixelLayout()) {
        basicDisplayPresentRect(
            const_cast<uint8_t*>(front_buffer_), pitch_,
            const_cast<const uint8_t*>(back_buffer.buffer_),
            back_buffer.pitch_, width_, height_, clip_, rect);
        return;
    }
    const Rect clipped = clipRectToSurface(rect, width_, height_, clip_);
    for (int32_t y = clipped.y; y < clipped.y + clipped.height; ++y) {
        auto* destination = reinterpret_cast<volatile uint32_t*>(
            front_buffer_ + static_cast<size_t>(y) * pitch_);
        const auto* source = reinterpret_cast<const volatile uint32_t*>(
            back_buffer.buffer_ +
            static_cast<size_t>(y) * back_buffer.pitch_);
        for (int32_t x = clipped.x; x < clipped.x + clipped.width; ++x) {
            destination[x] = pack(back_buffer.unpack(source[x]));
        }
    }
}

void Framebuffer::clear(Rgba color) {
    fillRect({0, 0, static_cast<int32_t>(width_), static_cast<int32_t>(height_)}, color);
}

void Framebuffer::fillRect(Rect rect, Rgba color) {
    basicRenderFillRect(const_cast<uint8_t*>(buffer_), pitch_,
                        width_, height_, clip_, rect, pack(color));
}

void Framebuffer::drawRect(Rect rect, Rgba color) {
    fillRect({rect.x, rect.y, rect.width, 1}, color);
    fillRect({rect.x, rect.y + rect.height - 1, rect.width, 1}, color);
    fillRect({rect.x, rect.y, 1, rect.height}, color);
    fillRect({rect.x + rect.width - 1, rect.y, 1, rect.height}, color);
}

void Framebuffer::drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Rgba color) {
    const int32_t dx = absInt(x1 - x0);
    const int32_t sx = x0 < x1 ? 1 : -1;
    const int32_t dy = -absInt(y1 - y0);
    const int32_t sy = y0 < y1 ? 1 : -1;
    int32_t error = dx + dy;

    for (;;) {
        if (color.a == 255) {
            putPixel(x0, y0, color);
        } else {
            blendPixel(x0, y0, color, color.a);
        }
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int32_t e2 = error * 2;
        if (e2 >= dy) {
            error += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}

void Framebuffer::drawLineThick(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t thickness, Rgba color) {
    if (thickness <= 1) {
        drawLine(x0, y0, x1, y1, color);
        return;
    }

    const int32_t radius = thickness / 2;
    const int32_t dx = absInt(x1 - x0);
    const int32_t dy = absInt(y1 - y0);
    if (dx >= dy) {
        for (int32_t offset = -radius; offset <= radius; ++offset) {
            drawLine(x0, y0 + offset, x1, y1 + offset, color);
        }
    } else {
        for (int32_t offset = -radius; offset <= radius; ++offset) {
            drawLine(x0 + offset, y0, x1 + offset, y1, color);
        }
    }
}

void Framebuffer::drawRoundedRect(Rect rect, int32_t radius, Rgba color) {
    fillRoundedRect(rect, radius, color, color.a);
}

void Framebuffer::drawSprite(const BitmapSprite& sprite, int32_t x, int32_t y) {
    drawSpriteAlpha(sprite, x, y, 255);
}

void Framebuffer::drawSpriteAlpha(const BitmapSprite& sprite, int32_t x, int32_t y, uint8_t alpha) {
    if (sprite.pixels == nullptr || sprite.width == 0 || sprite.height == 0 || alpha == 0) {
        return;
    }

    const int32_t left = maxInt(x, 0);
    const int32_t top = maxInt(y, 0);
    const int32_t right = minInt(x + static_cast<int32_t>(sprite.width), static_cast<int32_t>(width_));
    const int32_t bottom = minInt(y + static_cast<int32_t>(sprite.height), static_cast<int32_t>(height_));
    if (left >= right || top >= bottom) {
        return;
    }

    for (int32_t py = top; py < bottom; ++py) {
        const uint32_t source_y = static_cast<uint32_t>(py - y);
        for (int32_t px = left; px < right; ++px) {
            const uint32_t source_x = static_cast<uint32_t>(px - x);
            const uint32_t pixel = sprite.pixels[source_y * sprite.width + source_x];
            uint8_t source_alpha = static_cast<uint8_t>(pixel >> 24);
            if (source_alpha == 0) {
                continue;
            }
            source_alpha = static_cast<uint8_t>((static_cast<uint32_t>(source_alpha) * alpha) / 255u);
            const Rgba color {
                static_cast<uint8_t>((pixel >> 16) & 0xFF),
                static_cast<uint8_t>((pixel >> 8) & 0xFF),
                static_cast<uint8_t>(pixel & 0xFF),
                source_alpha,
            };
            blendPixel(px, py, color, source_alpha);
        }
    }
}

void Framebuffer::drawSpriteScaled(const BitmapSprite& sprite, Rect destination, uint8_t alpha) {
    if (sprite.pixels == nullptr || sprite.width == 0 || sprite.height == 0 ||
        destination.width <= 0 || destination.height <= 0 || alpha == 0) {
        return;
    }

    const int32_t left = maxInt(destination.x, 0);
    const int32_t top = maxInt(destination.y, 0);
    const int32_t right = minInt(destination.x + destination.width, static_cast<int32_t>(width_));
    const int32_t bottom = minInt(destination.y + destination.height, static_cast<int32_t>(height_));
    if (left >= right || top >= bottom) {
        return;
    }

    // Bilinear sampling in premultiplied space. Nearest-neighbour
    // made scaled client frames (text especially) look dirty,
    // and interpolating straight colours would bleed the RGB of
    // fully transparent pixels into visible edges.
    for (int32_t py = top; py < bottom; ++py) {
        // Source coordinate of the destination pixel centre, in
        // 1/256 px units, clamped to the source extent.
        int32_t src_y = ((py - destination.y) * 2 + 1) *
                            static_cast<int32_t>(sprite.height) * 128 /
                            destination.height -
                        128;
        const int32_t max_y = (static_cast<int32_t>(sprite.height) - 1) * 256;
        if (src_y < 0) src_y = 0;
        if (src_y > max_y) src_y = max_y;
        const uint32_t y0 = static_cast<uint32_t>(src_y / 256);
        const uint32_t y1 = y0 + 1 < sprite.height ? y0 + 1 : y0;
        const uint32_t fy = static_cast<uint32_t>(src_y % 256);
        for (int32_t px = left; px < right; ++px) {
            int32_t src_x = ((px - destination.x) * 2 + 1) *
                                static_cast<int32_t>(sprite.width) * 128 /
                                destination.width -
                            128;
            const int32_t max_x = (static_cast<int32_t>(sprite.width) - 1) * 256;
            if (src_x < 0) src_x = 0;
            if (src_x > max_x) src_x = max_x;
            const uint32_t x0 = static_cast<uint32_t>(src_x / 256);
            const uint32_t x1 = x0 + 1 < sprite.width ? x0 + 1 : x0;
            const uint32_t fx = static_cast<uint32_t>(src_x % 256);
            const uint32_t corners[4] = {
                sprite.pixels[y0 * sprite.width + x0],
                sprite.pixels[y0 * sprite.width + x1],
                sprite.pixels[y1 * sprite.width + x0],
                sprite.pixels[y1 * sprite.width + x1],
            };
            const uint32_t weights[4] = {
                (256 - fx) * (256 - fy), fx * (256 - fy),
                (256 - fx) * fy, fx * fy,
            };
            uint32_t premul_r = 0, premul_g = 0, premul_b = 0, sum_a = 0;
            for (int i = 0; i < 4; ++i) {
                const uint32_t a = corners[i] >> 24;
                const uint32_t w = weights[i];
                sum_a += a * w;
                premul_r += ((corners[i] >> 16) & 0xFF) * a * w;
                premul_g += ((corners[i] >> 8) & 0xFF) * a * w;
                premul_b += (corners[i] & 0xFF) * a * w;
            }
            // sum_a is alpha * 65536; premul_* are colour*alpha*65536.
            uint32_t source_alpha = (sum_a + 32768) / 65536;
            if (source_alpha == 0) {
                continue;
            }
            const Rgba color {
                static_cast<uint8_t>((premul_r + sum_a / 2) / sum_a),
                static_cast<uint8_t>((premul_g + sum_a / 2) / sum_a),
                static_cast<uint8_t>((premul_b + sum_a / 2) / sum_a),
                static_cast<uint8_t>(source_alpha),
            };
            source_alpha = (source_alpha * alpha + 127) / 255;
            if (source_alpha == 0) {
                continue;
            }
            blendPixel(px, py, color, static_cast<uint8_t>(source_alpha));
        }
    }
}

void Framebuffer::drawSelectionRect(Rect rect) {
    if (rect.width < 0) {
        rect.x += rect.width;
        rect.width = -rect.width;
    }
    if (rect.height < 0) {
        rect.y += rect.height;
        rect.height = -rect.height;
    }
    if (rect.width <= 1 || rect.height <= 1) {
        return;
    }

    blendRect(rect, {46, 152, 255, 255}, 44);
    drawRect(rect, {42, 165, 255, 255});
}

void Framebuffer::blendRect(Rect rect, Rgba color, uint8_t alpha) {
    basicRenderBlendRect(const_cast<uint8_t*>(buffer_), pitch_,
                         width_, height_, clip_, rect, color,
                         alpha, pixelLayout());
}

void Framebuffer::fillRoundedRect(Rect rect, int32_t radius, Rgba color, uint8_t alpha) {
    if (alpha == 0 || rect.width <= 0 || rect.height <= 0) {
        return;
    }
    radius = minInt(radius, minInt(rect.width, rect.height) / 2);
    if (radius <= 0) {
        if (alpha == 255) {
            fillRect(rect, color);
        } else {
            blendRect(rect, color, alpha);
        }
        return;
    }
    const int32_t x0 = maxInt(rect.x, 0);
    const int32_t y0 = maxInt(rect.y, 0);
    const int32_t x1 = maxInt(minInt(rect.x + rect.width, static_cast<int32_t>(width_)), 0);
    const int32_t y1 = maxInt(minInt(rect.y + rect.height, static_cast<int32_t>(height_)), 0);

    // Straight edges and the interior are fully covered; only the
    // four corner squares need supersampled coverage. That keeps
    // large window fills on the fast rect paths.
    const Rect interior[3] {
        {rect.x + radius, rect.y, rect.width - radius * 2, rect.height},
        {rect.x, rect.y + radius, radius, rect.height - radius * 2},
        {rect.x + rect.width - radius, rect.y + radius, radius,
         rect.height - radius * 2},
    };
    for (const Rect& part : interior) {
        if (alpha == 255) {
            fillRect(part, color);
        } else {
            blendRect(part, color, alpha);
        }
    }

    const Rect corners[4] {
        {rect.x, rect.y, radius, radius},
        {rect.x + rect.width - radius, rect.y, radius, radius},
        {rect.x, rect.y + rect.height - radius, radius, radius},
        {rect.x + rect.width - radius, rect.y + rect.height - radius, radius, radius},
    };
    for (const Rect& corner : corners) {
        const int32_t corner_x0 = maxInt(corner.x, x0);
        const int32_t corner_y0 = maxInt(corner.y, y0);
        const int32_t corner_x1 = minInt(corner.x + corner.width, x1);
        const int32_t corner_y1 = minInt(corner.y + corner.height, y1);
        for (int32_t y = corner_y0; y < corner_y1; ++y) {
            for (int32_t x = corner_x0; x < corner_x1; ++x) {
                const int32_t covered = roundedCoverage(rect, radius, x, y);
                if (covered == 0) {
                    continue;
                }
                // Round to nearest so full coverage stays 255.
                const uint8_t blended = static_cast<uint8_t>(
                    (static_cast<uint32_t>(alpha) *
                         static_cast<uint32_t>(covered) +
                     8u) /
                    16u);
                blendPixel(x, y, color, blended);
            }
        }
    }
}

void Framebuffer::blendPixel(int32_t x, int32_t y, Rgba color, uint8_t alpha) {
    if (alpha == 0 || x < 0 || y < 0 || x >= static_cast<int32_t>(width_) || y >= static_cast<int32_t>(height_) ||
        x < clip_.x || y < clip_.y || x >= clip_.x + clip_.width || y >= clip_.y + clip_.height) {
        return;
    }
    auto* pixel = reinterpret_cast<volatile uint32_t*>(buffer_ + static_cast<size_t>(y) * pitch_ + static_cast<size_t>(x) * 4);
    *pixel = blendPixel32(*pixel, color, alpha, pixelLayout());
}

void Framebuffer::drawDesktop(Rgba topbar, Rgba topbar_text, Rgba menu_text) {
    drawDesktop({0, 0, static_cast<int32_t>(width_), static_cast<int32_t>(height_)}, topbar, topbar_text, menu_text);
}

void Framebuffer::drawDesktop(Rect clip, Rgba topbar, Rgba topbar_text, Rgba menu_text) {
    int32_t clip_x0 = clip.x < 0 ? 0 : clip.x;
    int32_t clip_y0 = clip.y < 0 ? 0 : clip.y;
    int32_t clip_x1 = clip.x + clip.width;
    int32_t clip_y1 = clip.y + clip.height;
    if (clip_x1 > static_cast<int32_t>(width_)) clip_x1 = static_cast<int32_t>(width_);
    if (clip_y1 > static_cast<int32_t>(height_)) clip_y1 = static_cast<int32_t>(height_);
    if (clip_x1 <= clip_x0 || clip_y1 <= clip_y0) {
        return;
    }

    const WallpaperBitmap& wallpaper = wallpaperBitmap();
    if (wallpaper.pixels != nullptr && wallpaper.width > 0 && wallpaper.height > 0) {
        if (wallpaper.width == width_ && wallpaper.height == height_) {
            for (int32_t y = clip_y0; y < clip_y1; ++y) {
                auto* row = const_cast<uint8_t*>(buffer_ + static_cast<size_t>(y) * pitch_ + static_cast<size_t>(clip_x0) * 4u);
                const auto* source = reinterpret_cast<const uint8_t*>(wallpaper.pixels + static_cast<size_t>(y) * wallpaper.width + static_cast<size_t>(clip_x0));
                memcpy(row, source, static_cast<size_t>(clip_x1 - clip_x0) * 4u);
            }
        } else {
            for (int32_t y = clip_y0; y < clip_y1; ++y) {
                uint32_t* row = reinterpret_cast<uint32_t*>(const_cast<uint8_t*>(buffer_ + static_cast<size_t>(y) * pitch_));
                const uint32_t source_y = (static_cast<uint32_t>(y) * wallpaper.height) / height_;
                for (int32_t x = clip_x0; x < clip_x1; ++x) {
                    const uint32_t source_x = (static_cast<uint32_t>(x) * wallpaper.width) / width_;
                    row[x] = wallpaper.pixels[source_y * wallpaper.width + source_x];
                }
            }
        }
    } else {
        const Rgba top {30, 80, 140, 255};
        const Rgba bottom {100, 160, 220, 255};
        for (int32_t y = clip_y0; y < clip_y1; ++y) {
            const Rgba color = mix(top, bottom, static_cast<uint32_t>(y), height_ == 0 ? 1 : height_);
            const uint32_t pixel = pack(color);
            uint32_t* row = reinterpret_cast<uint32_t*>(const_cast<uint8_t*>(buffer_ + static_cast<size_t>(y) * pitch_));
            memset32(row + clip_x0, pixel, static_cast<uint32_t>(clip_x1 - clip_x0));
        }
    }

    BitmapFont font;
    const Rect topbar_rect {0, 0, static_cast<int32_t>(width_), chrome::kTopbarHeight};
    if (rectsIntersect(clip, topbar_rect)) {
        fillRect(topbar_rect, topbar);
        const int32_t icon_y = (chrome::kTopbarHeight - chrome::kTopbarIconSize) / 2;
        const int32_t text_y = (chrome::kTopbarHeight - BitmapFont::line_height) / 2;
        const auto menu_item = [&](chrome::TopbarItem item, MaterialIcon icon,
                                   const char* label, Rgba color) {
            drawMaterialIcon(*this, icon, item.x + 6, icon_y, chrome::kTopbarIconSize, color);
            font.drawText(*this, item.x + 6 + chrome::kTopbarIconSize + 6, text_y, label, color);
        };
        menu_item(chrome::kTopbarApplications, MaterialIcon::Apps, "Applications", topbar_text);
        menu_item(chrome::kTopbarTerminal, MaterialIcon::Terminal, "Terminal", menu_text);
        menu_item(chrome::kTopbarFiles, MaterialIcon::Folder, "Files", menu_text);
        menu_item(chrome::kTopbarSettings, MaterialIcon::Settings, "Settings", menu_text);
        menu_item(chrome::kTopbarAbout, MaterialIcon::Info, "About", menu_text);
        char date_time_text[24];
        formatDateTime(readRtcDateTime(), date_time_text, sizeof(date_time_text));
        const int32_t date_width = textWidth(date_time_text);
        const int32_t date_x = static_cast<int32_t>(width_) - 12 - date_width;
        drawMaterialIcon(*this, MaterialIcon::Schedule,
                         date_x - chrome::kTopbarIconSize - 6, icon_y,
                         chrome::kTopbarIconSize, topbar_text);
        font.drawText(*this, date_x, text_y, date_time_text, topbar_text);
    }



    constexpr int32_t kDesktopTaskbarReserve = 40;
    const int32_t build_right = static_cast<int32_t>(width_) - 18;
    const int32_t build_y = static_cast<int32_t>(height_) - kDesktopTaskbarReserve - BitmapFont::line_height * 2 - 18;
    const Rect build_rect {static_cast<int32_t>(width_) - 310, build_y, 300, BitmapFont::line_height * 2};
    if (rectsIntersect(clip, build_rect)) {
        drawRightAlignedText(*this, font, build_right, build_y, "Sagami OS", {245, 247, 250, 255});
        drawRightAlignedText(*this, font, build_right, build_y + BitmapFont::line_height, "Build " SAGAMI_BUILD_ID, {225, 230, 238, 255});
    }
}

void Framebuffer::drawWindow(Rect frame, const char* title_text, MaterialIcon icon, bool focused, bool maximized, Rgba border, Rgba title_bar, Rgba client_bg, Rgba title_color, uint8_t alpha, int32_t hover_button) {
    const int32_t radius = 8;
    if (alpha == 0) {
        return;
    }

    // Colors for unfocused state
    if (!focused) {
        border = mix(border, {0, 0, 0, 30}, 0, 255); // keep border but slightly transparent
        // Use a dimmer title bar
        title_bar = mix(title_bar, {20, 20, 20, 255}, 100, 255);
        title_color = mix(title_color, {150, 150, 150, 255}, 100, 255);
    }

    // Shadow: offset down and right, dark with low alpha - more realistic shadow
    const int32_t shadow_offset_x = 2;
    const int32_t shadow_offset_y = 4;

    // Draw shadow with blur effect (multiple layers)
    for (int i = 0; i < 3; i++) {
        int offset = i * 2;
        uint8_t shadow_alpha = static_cast<uint8_t>(80 / (i + 1));
        Rgba blurred_shadow {0, 0, 0, shadow_alpha};
        Rect blurred_rect {frame.x + shadow_offset_x + offset, frame.y + shadow_offset_y + offset, frame.width, frame.height};
        fillRoundedRect(blurred_rect, radius, blurred_shadow, alpha);
    }

    // Main window background with slight gradient effect
    fillRoundedRect(frame, radius, client_bg, alpha);

    const int32_t title_bar_height = chrome::kTitlebarHeight;
    Rect title_bar_rect {frame.x, frame.y, frame.width, title_bar_height};
    fillRoundedRect(title_bar_rect, radius, title_bar, alpha);

    // Title bar separator line
    Rect separator_rect {frame.x, frame.y + title_bar_height - 1, frame.width, 1};
    uint8_t separator_alpha = focused ? 30 : 15;
    Rgba separator_color {0, 0, 0, separator_alpha};
    fillRect(separator_rect, separator_color);

    // Window icon and title, left aligned. The title is truncated
    // so it can never run under the window buttons.
    BitmapFont font;
    const int32_t icon_y = frame.y + (title_bar_height - chrome::kTitleIconSize) / 2;
    drawMaterialIcon(*this, icon, frame.x + chrome::kTitleIconX, icon_y,
                     chrome::kTitleIconSize, title_color, alpha);
    const int32_t title_max_width = frame.width - chrome::kTitleTextX - chrome::kButtonsWidth - 4;
    char title_buffer[64];
    int32_t title_chars = 0;
    while (title_text[title_chars] != '\0' && title_chars < 63) {
        title_buffer[title_chars] = title_text[title_chars];
        ++title_chars;
    }
    title_buffer[title_chars] = '\0';
    if (font.textWidth(title_buffer) > title_max_width && title_max_width >= 24) {
        while (title_chars > 3 &&
               font.textWidth(title_buffer, static_cast<uint32_t>(title_chars - 3)) +
                       font.textWidth("...") > title_max_width) {
            --title_chars;
        }
        title_buffer[title_chars - 3] = '.';
        title_buffer[title_chars - 2] = '.';
        title_buffer[title_chars - 1] = '.';
    }
    title_buffer[title_chars] = '\0';
    font.drawText(*this, frame.x + chrome::kTitleTextX,
                  frame.y + (title_bar_height - BitmapFont::line_height) / 2,
                  title_buffer, title_color);

    // Window buttons: Material icons (minimize / maximize or
    // restore / close) on rounded tiles. Rects come from
    // WindowChrome.hpp so hit testing matches the drawing.
    const MaterialIcon button_icons[3] = {
        MaterialIcon::Close,
        maximized ? MaterialIcon::Restore : MaterialIcon::Maximize,
        MaterialIcon::Minimize,
    };
    for (int32_t index = 0; index < 3; ++index) {
        const Rect button {frame.x + chrome::buttonX(frame.width, index),
                           frame.y + chrome::kButtonTop,
                           chrome::kButtonSize, chrome::kButtonSize};
        const bool is_close = index == 0;
        Rgba tile = is_close ? Rgba {199, 81, 70, 255}
                             : mix(title_bar, title_color, focused ? 48 : 24, 255);
        if (index == hover_button) {
            tile = is_close ? Rgba {224, 90, 78, 255}
                            : mix(title_bar, title_color, 96, 255);
        }
        if (!focused && !is_close) {
            tile = mix(tile, {20, 20, 20, 255}, 60, 255);
        }
        fillRoundedRect(button, 6, tile, alpha);
        const int32_t glyph_inset = (chrome::kButtonSize - chrome::kButtonIconSize) / 2;
        drawMaterialIcon(*this, button_icons[index],
                         button.x + glyph_inset, button.y + glyph_inset,
                         chrome::kButtonIconSize, {255, 255, 255, 255}, alpha);
    }
}

void Framebuffer::drawCursor(int32_t x, int32_t y, CursorKind kind) {
    const CursorBitmap& cursor = cursorBitmap(kind);
    const int32_t origin_x = x - static_cast<int32_t>(cursor.hotspot_x);
    const int32_t origin_y = y - static_cast<int32_t>(cursor.hotspot_y);

    for (uint32_t row = 0; row < cursor.height; ++row) {
        for (uint32_t column = 0; column < cursor.width; ++column) {
            const uint32_t pixel = cursor.pixels[row * cursor.width + column];
            const uint8_t alpha = static_cast<uint8_t>(pixel >> 24);
            if (alpha == 0) {
                continue;
            }
            const Rgba color {
                static_cast<uint8_t>((pixel >> 16) & 0xFF),
                static_cast<uint8_t>((pixel >> 8) & 0xFF),
                static_cast<uint8_t>(pixel & 0xFF),
                255,
            };
            blendPixel(origin_x + static_cast<int32_t>(column), origin_y + static_cast<int32_t>(row), color, alpha);
        }
    }
}

void Framebuffer::putPixel(int32_t x, int32_t y, Rgba color) {
    if (x < 0 || y < 0 || x >= static_cast<int32_t>(width_) || y >= static_cast<int32_t>(height_) ||
        x < clip_.x || y < clip_.y || x >= clip_.x + clip_.width || y >= clip_.y + clip_.height) {
        return;
    }

    auto* pixel = reinterpret_cast<volatile uint32_t*>(buffer_ + static_cast<size_t>(y) * pitch_ + static_cast<size_t>(x) * 4);
    *pixel = pack(color);
}

namespace {
// Scale an 8-bit channel into a mask_bits-wide field and back. The
// common 8-bit case is exact; wider/narrower firmware channels keep
// their full range instead of overflowing into the next channel.
uint32_t scaleChannel(uint32_t value, uint8_t mask_bits) {
    if (mask_bits == 8) {
        return value;
    }
    const uint32_t max_value = (1u << mask_bits) - 1u;
    return (value * max_value + 127u) / 255u;
}

uint8_t unscaleChannel(uint32_t value, uint8_t mask_bits) {
    if (mask_bits == 8) {
        return static_cast<uint8_t>(value);
    }
    const uint32_t max_value = (1u << mask_bits) - 1u;
    return static_cast<uint8_t>((value * 255u + max_value / 2u) / max_value);
}
} // namespace

uint32_t Framebuffer::pack(Rgba color) const {
    return (scaleChannel(color.r, red_mask_) << red_pos_) |
           (scaleChannel(color.g, green_mask_) << green_pos_) |
           (scaleChannel(color.b, blue_mask_) << blue_pos_);
}

Rgba Framebuffer::unpack(uint32_t pixel) const {
    return {
        unscaleChannel((pixel >> red_pos_) & ((1u << red_mask_) - 1u), red_mask_),
        unscaleChannel((pixel >> green_pos_) & ((1u << green_mask_) - 1u), green_mask_),
        unscaleChannel((pixel >> blue_pos_) & ((1u << blue_mask_) - 1u), blue_mask_),
        255,
    };
}

void Framebuffer::drawGlyph(int32_t x, int32_t y, const uint8_t* glyph, int32_t glyph_width,
                            int32_t glyph_height, int32_t glyph_stride, Rgba color) {
    if (x + glyph_width <= 0 || y + glyph_height <= 0 || x >= static_cast<int32_t>(width_) || y >= static_cast<int32_t>(height_)) {
        return;
    }

    const uint32_t target_pixel = pack(color);
    const bool full_opaque_color = (color.a == 255);

    if (x >= clip_.x && y >= clip_.y && x + glyph_width <= clip_.x + clip_.width && y + glyph_height <= clip_.y + clip_.height) {
        for (int32_t gy = 0; gy < glyph_height; ++gy) {
            volatile uint32_t* row = reinterpret_cast<volatile uint32_t*>(buffer_ + static_cast<size_t>(y + gy) * pitch_) + x;
            for (int32_t gx = 0; gx < glyph_width; ++gx) {
                const uint8_t glyph_alpha = glyph[gy * glyph_stride + gx];
                if (glyph_alpha == 0) {
                    continue;
                }

                if (full_opaque_color && glyph_alpha == 255) {
                    row[gx] = target_pixel;
                } else {
                    const uint32_t alpha = (static_cast<uint32_t>(glyph_alpha) * color.a) / 255u;
                    if (alpha == 255) {
                        row[gx] = target_pixel;
                    } else if (alpha > 0) {
                        const Rgba dst = unpack(row[gx]);
                        const uint8_t dst_r = dst.r;
                        const uint8_t dst_g = dst.g;
                        const uint8_t dst_b = dst.b;
                        const uint32_t inv_alpha = 255u - alpha;
                        const uint32_t r = (static_cast<uint32_t>(color.r) * alpha + static_cast<uint32_t>(dst_r) * inv_alpha) / 255u;
                        const uint32_t g = (static_cast<uint32_t>(color.g) * alpha + static_cast<uint32_t>(dst_g) * inv_alpha) / 255u;
                        const uint32_t b = (static_cast<uint32_t>(color.b) * alpha + static_cast<uint32_t>(dst_b) * inv_alpha) / 255u;
                        row[gx] = pack(Rgba {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 255});
                    }
                }
            }
        }
    } else {
        const int32_t x0 = maxInt(x, clip_.x);
        const int32_t y0 = maxInt(y, clip_.y);
        const int32_t x1 = minInt(x + glyph_width, clip_.x + clip_.width);
        const int32_t y1 = minInt(y + glyph_height, clip_.y + clip_.height);

        if (x0 >= x1 || y0 >= y1) {
            return;
        }

        for (int32_t cy = y0; cy < y1; ++cy) {
            const int32_t gy = cy - y;
            volatile uint32_t* row = reinterpret_cast<volatile uint32_t*>(buffer_ + static_cast<size_t>(cy) * pitch_);
            for (int32_t cx = x0; cx < x1; ++cx) {
                const int32_t gx = cx - x;
                const uint8_t glyph_alpha = glyph[gy * glyph_stride + gx];
                if (glyph_alpha == 0) {
                    continue;
                }

                if (full_opaque_color && glyph_alpha == 255) {
                    row[cx] = target_pixel;
                } else {
                    const uint32_t alpha = (static_cast<uint32_t>(glyph_alpha) * color.a) / 255u;
                    if (alpha == 255) {
                        row[cx] = target_pixel;
                    } else if (alpha > 0) {
                        const Rgba dst = unpack(row[cx]);
                        const uint8_t dst_r = dst.r;
                        const uint8_t dst_g = dst.g;
                        const uint8_t dst_b = dst.b;
                        const uint32_t inv_alpha = 255u - alpha;
                        const uint32_t r = (static_cast<uint32_t>(color.r) * alpha + static_cast<uint32_t>(dst_r) * inv_alpha) / 255u;
                        const uint32_t g = (static_cast<uint32_t>(color.g) * alpha + static_cast<uint32_t>(dst_g) * inv_alpha) / 255u;
                        const uint32_t b = (static_cast<uint32_t>(color.b) * alpha + static_cast<uint32_t>(dst_b) * inv_alpha) / 255u;
                        row[cx] = pack(Rgba {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 255});
                    }
                }
            }
        }
    }
}

} // namespace sagami::kernel
