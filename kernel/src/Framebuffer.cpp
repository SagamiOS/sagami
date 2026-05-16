#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/Cursor.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/Rtc.hpp"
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

Rgba mix(Rgba a, Rgba b, uint32_t amount, uint32_t max_amount) {
    return {
        static_cast<uint8_t>((a.r * (max_amount - amount) + b.r * amount) / max_amount),
        static_cast<uint8_t>((a.g * (max_amount - amount) + b.g * amount) / max_amount),
        static_cast<uint8_t>((a.b * (max_amount - amount) + b.b * amount) / max_amount),
        255,
    };
}

bool inRoundedRect(Rect rect, int32_t radius, int32_t x, int32_t y) {
    if (radius <= 0) {
        return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
    }

    const int32_t left = rect.x;
    const int32_t right = rect.x + rect.width - 1;
    const int32_t top = rect.y;
    const int32_t bottom = rect.y + rect.height - 1;
    if (x < left || x > right || y < top || y > bottom) {
        return false;
    }

    const int32_t cx = x < left + radius ? left + radius : (x > right - radius ? right - radius : x);
    const int32_t cy = y < top + radius ? top + radius : (y > bottom - radius ? bottom - radius : y);
    const int32_t dx = x - cx;
    const int32_t dy = y - cy;
    return dx * dx + dy * dy <= radius * radius;
}

int32_t textWidth(const char* text) {
    int32_t length = 0;
    while (text[length] != '\0') {
        ++length;
    }
    return length * BitmapFont::advance;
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
      blue_pos_(info.blue_pos) {
}

void Framebuffer::setDrawBuffer(volatile uint8_t* buffer) {
    buffer_ = buffer;
}

extern "C" void* memcpy(void* dest, const void* src, size_t n);

void Framebuffer::copyRectFrom(const Framebuffer& source_buffer, Rect rect) {
    const int32_t x0 = maxInt(rect.x, 0);
    const int32_t y0 = maxInt(rect.y, 0);
    const int32_t x1 = maxInt(minInt(rect.x + rect.width, static_cast<int32_t>(width_)), 0);
    const int32_t y1 = maxInt(minInt(rect.y + rect.height, static_cast<int32_t>(height_)), 0);
    if (x0 >= x1 || y0 >= y1) {
        return;
    }

    const size_t row_bytes = static_cast<size_t>(x1 - x0) * 4u;
    for (int32_t y = y0; y < y1; ++y) {
        auto* destination = const_cast<uint8_t*>(buffer_ + static_cast<size_t>(y) * pitch_ + static_cast<size_t>(x0) * 4u);
        const auto* source = const_cast<const uint8_t*>(source_buffer.buffer_ + static_cast<size_t>(y) * source_buffer.pitch_ + static_cast<size_t>(x0) * 4u);
        memcpy(destination, source, row_bytes);
    }
}

void Framebuffer::presentFrom(const Framebuffer& back_buffer) {
    memcpy(const_cast<uint8_t*>(front_buffer_), const_cast<uint8_t*>(back_buffer.buffer_), static_cast<size_t>(height_) * pitch_);
}

void Framebuffer::presentRectFrom(const Framebuffer& back_buffer, Rect rect) {
    const int32_t x0 = maxInt(rect.x, 0);
    const int32_t y0 = maxInt(rect.y, 0);
    const int32_t x1 = maxInt(minInt(rect.x + rect.width, static_cast<int32_t>(width_)), 0);
    const int32_t y1 = maxInt(minInt(rect.y + rect.height, static_cast<int32_t>(height_)), 0);
    if (x0 >= x1 || y0 >= y1) {
        return;
    }

    const size_t row_bytes = static_cast<size_t>(x1 - x0) * 4u;
    for (int32_t y = y0; y < y1; ++y) {
        auto* destination = const_cast<uint8_t*>(front_buffer_ + static_cast<size_t>(y) * pitch_ + static_cast<size_t>(x0) * 4u);
        const auto* source = const_cast<const uint8_t*>(back_buffer.buffer_ + static_cast<size_t>(y) * back_buffer.pitch_ + static_cast<size_t>(x0) * 4u);
        memcpy(destination, source, row_bytes);
    }
}

void Framebuffer::clear(Rgba color) {
    fillRect({0, 0, static_cast<int32_t>(width_), static_cast<int32_t>(height_)}, color);
}

extern "C" void memset32(uint32_t* dest, uint32_t value, size_t count);

void Framebuffer::fillRect(Rect rect, Rgba color) {
    const int32_t x0 = maxInt(rect.x, 0);
    const int32_t y0 = maxInt(rect.y, 0);
    const int32_t x1 = maxInt(minInt(rect.x + rect.width, static_cast<int32_t>(width_)), 0);
    const int32_t y1 = maxInt(minInt(rect.y + rect.height, static_cast<int32_t>(height_)), 0);
    
    if (x0 >= x1 || y0 >= y1) return;

    const uint32_t pixel = pack(color);
    const uint32_t width = x1 - x0;

    for (int32_t y = y0; y < y1; ++y) {
        uint32_t* row = reinterpret_cast<uint32_t*>(const_cast<uint8_t*>(buffer_ + static_cast<size_t>(y) * pitch_)) + x0;
        memset32(row, pixel, width);
    }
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

    for (int32_t py = top; py < bottom; ++py) {
        const uint32_t source_y = static_cast<uint32_t>((py - destination.y) * static_cast<int32_t>(sprite.height) / destination.height);
        for (int32_t px = left; px < right; ++px) {
            const uint32_t source_x = static_cast<uint32_t>((px - destination.x) * static_cast<int32_t>(sprite.width) / destination.width);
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
    const int32_t x0 = maxInt(rect.x, 0);
    const int32_t y0 = maxInt(rect.y, 0);
    const int32_t x1 = maxInt(minInt(rect.x + rect.width, static_cast<int32_t>(width_)), 0);
    const int32_t y1 = maxInt(minInt(rect.y + rect.height, static_cast<int32_t>(height_)), 0);

    for (int32_t y = y0; y < y1; ++y) {
        for (int32_t x = x0; x < x1; ++x) {
            blendPixel(x, y, color, alpha);
        }
    }
}

void Framebuffer::fillRoundedRect(Rect rect, int32_t radius, Rgba color, uint8_t alpha) {
    const int32_t x0 = maxInt(rect.x, 0);
    const int32_t y0 = maxInt(rect.y, 0);
    const int32_t x1 = maxInt(minInt(rect.x + rect.width, static_cast<int32_t>(width_)), 0);
    const int32_t y1 = maxInt(minInt(rect.y + rect.height, static_cast<int32_t>(height_)), 0);

    if (alpha == 255 && radius > 0) {
        fillRect({rect.x + radius, rect.y, rect.width - radius * 2, rect.height}, color);
        fillRect({rect.x, rect.y + radius, radius, rect.height - radius * 2}, color);
        fillRect({rect.x + rect.width - radius, rect.y + radius, radius, rect.height - radius * 2}, color);

        const Rect corners[4] {
            {rect.x, rect.y, radius, radius},
            {rect.x + rect.width - radius, rect.y, radius, radius},
            {rect.x, rect.y + rect.height - radius, radius, radius},
            {rect.x + rect.width - radius, rect.y + rect.height - radius, radius, radius},
        };
        for (uint32_t corner = 0; corner < 4; ++corner) {
            const int32_t corner_x0 = maxInt(corners[corner].x, x0);
            const int32_t corner_y0 = maxInt(corners[corner].y, y0);
            const int32_t corner_x1 = minInt(corners[corner].x + corners[corner].width, x1);
            const int32_t corner_y1 = minInt(corners[corner].y + corners[corner].height, y1);
            for (int32_t y = corner_y0; y < corner_y1; ++y) {
                for (int32_t x = corner_x0; x < corner_x1; ++x) {
                    if (inRoundedRect(rect, radius, x, y)) {
                        putPixel(x, y, color);
                    }
                }
            }
        }
        return;
    }

    for (int32_t y = y0; y < y1; ++y) {
        for (int32_t x = x0; x < x1; ++x) {
            if (inRoundedRect(rect, radius, x, y)) {
                blendPixel(x, y, color, alpha);
            }
        }
    }
}

void Framebuffer::blendPixel(int32_t x, int32_t y, Rgba color, uint8_t alpha) {
    if (alpha == 0 || x < 0 || y < 0 || x >= static_cast<int32_t>(width_) || y >= static_cast<int32_t>(height_)) {
        return;
    }
    if (alpha == 255) {
        putPixel(x, y, color);
        return;
    }

    auto* pixel = reinterpret_cast<volatile uint32_t*>(buffer_ + static_cast<size_t>(y) * pitch_ + static_cast<size_t>(x) * 4);
    const uint32_t existing = *pixel;
    const uint8_t dst_r = static_cast<uint8_t>((existing >> red_pos_) & 0xFF);
    const uint8_t dst_g = static_cast<uint8_t>((existing >> green_pos_) & 0xFF);
    const uint8_t dst_b = static_cast<uint8_t>((existing >> blue_pos_) & 0xFF);
    const uint32_t inv_alpha = 255u - alpha;
    const Rgba blended {
        static_cast<uint8_t>((static_cast<uint32_t>(color.r) * alpha + static_cast<uint32_t>(dst_r) * inv_alpha) / 255u),
        static_cast<uint8_t>((static_cast<uint32_t>(color.g) * alpha + static_cast<uint32_t>(dst_g) * inv_alpha) / 255u),
        static_cast<uint8_t>((static_cast<uint32_t>(color.b) * alpha + static_cast<uint32_t>(dst_b) * inv_alpha) / 255u),
        255,
    };
    *pixel = pack(blended);
}

void Framebuffer::drawDesktop(Rgba topbar, Rgba topbar_text, Rgba menu_text) {
    const WallpaperBitmap& wallpaper = wallpaperBitmap();
    if (wallpaper.pixels != nullptr && wallpaper.width > 0 && wallpaper.height > 0) {
        if (wallpaper.width == width_ && wallpaper.height == height_) {
            for (uint32_t y = 0; y < height_; ++y) {
                auto* row = const_cast<uint8_t*>(buffer_ + static_cast<size_t>(y) * pitch_);
                const auto* source = reinterpret_cast<const uint8_t*>(wallpaper.pixels + static_cast<size_t>(y) * wallpaper.width);
                memcpy(row, source, static_cast<size_t>(width_) * 4u);
            }
        } else {
            for (uint32_t y = 0; y < height_; ++y) {
                uint32_t* row = reinterpret_cast<uint32_t*>(const_cast<uint8_t*>(buffer_ + static_cast<size_t>(y) * pitch_));
                const uint32_t source_y = (y * wallpaper.height) / height_;
                for (uint32_t x = 0; x < width_; ++x) {
                    const uint32_t source_x = (x * wallpaper.width) / width_;
                    row[x] = wallpaper.pixels[source_y * wallpaper.width + source_x];
                }
            }
        }
    } else {
        const Rgba top {30, 80, 140, 255};
        const Rgba bottom {100, 160, 220, 255};
        for (uint32_t y = 0; y < height_; ++y) {
            const Rgba color = mix(top, bottom, y, height_ == 0 ? 1 : height_);
            const uint32_t pixel = pack(color);
            uint32_t* row = reinterpret_cast<uint32_t*>(const_cast<uint8_t*>(buffer_ + static_cast<size_t>(y) * pitch_));
            memset32(row, pixel, width_);
        }
    }

    fillRect({0, 0, static_cast<int32_t>(width_), 26}, topbar);
    
    BitmapFont font;
    font.drawText(*this, 10, 6, "Applications", topbar_text);
    font.drawText(*this, 128, 6, "Terminal", menu_text);
    font.drawText(*this, 234, 6, "Files", menu_text);
    font.drawText(*this, 316, 6, "Settings", menu_text);
    font.drawText(*this, 444, 6, "About", menu_text);
    char date_time_text[24];
    formatDateTime(readRtcDateTime(), date_time_text, sizeof(date_time_text));
    font.drawText(*this, static_cast<int32_t>(width_) - 210, 6, date_time_text, topbar_text);

    // Sidebar icons (simplified)
    const Rgba icon_bg {40, 40, 40, 180};
    fillRect({10, 40, 40, 40}, icon_bg); // Terminal icon placeholder
    fillRect({10, 90, 40, 40}, icon_bg); // Gears icon placeholder
    fillRect({10, 140, 40, 40}, icon_bg); // Doom icon placeholder

    const int32_t build_right = static_cast<int32_t>(width_) - 18;
    const int32_t build_y = static_cast<int32_t>(height_) - BitmapFont::line_height * 2 - 18;
    drawRightAlignedText(*this, font, build_right, build_y, "Sagami OS", {245, 247, 250, 255});
    drawRightAlignedText(*this, font, build_right, build_y + BitmapFont::line_height, "Build " SAGAMI_BUILD_ID, {225, 230, 238, 255});
}

void Framebuffer::drawWindow(Rect frame, const char* title_text, bool focused, Rgba border, Rgba title_bar, Rgba client_bg, Rgba title_color) {
    const int32_t radius = 10;
    if (!focused) {
        border = mix(border, {160, 168, 180, 255}, 3, 8);
        title_bar = mix(title_bar, client_bg, 3, 8);
        title_color = mix(title_color, {122, 132, 148, 255}, 3, 8);
    }

    fillRoundedRect(frame, radius, border, 255);
    fillRoundedRect({frame.x + 1, frame.y + 1, frame.width - 2, frame.height - 2}, radius - 1, client_bg, 255);
    fillRoundedRect({frame.x + 1, frame.y + 1, frame.width - 2, 30}, radius - 1, title_bar, 255);
    fillRect({frame.x + 1, frame.y + 25, frame.width - 2, 7}, title_bar);
    fillRect({frame.x + 1, frame.y + 32, frame.width - 2, frame.height - 33}, client_bg);

    // Title Text (Centered)
    BitmapFont font;
    font.drawText(*this, frame.x + 10, frame.y + 6, title_text, title_color);

    // Window controls
    const Rgba control = title_color;
    fillRect({frame.x + frame.width - 73, frame.y + 15, 7, 2}, control);
    drawRect({frame.x + frame.width - 48, frame.y + 12, 8, 8}, control);
    font.drawText(*this, frame.x + frame.width - 22, frame.y + 7, "x", control);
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
    if (x < 0 || y < 0 || x >= static_cast<int32_t>(width_) || y >= static_cast<int32_t>(height_)) {
        return;
    }

    auto* pixel = reinterpret_cast<volatile uint32_t*>(buffer_ + static_cast<size_t>(y) * pitch_ + static_cast<size_t>(x) * 4);
    *pixel = pack(color);
}

uint32_t Framebuffer::pack(Rgba color) const {
    return (static_cast<uint32_t>(color.r) << red_pos_) |
           (static_cast<uint32_t>(color.g) << green_pos_) |
           (static_cast<uint32_t>(color.b) << blue_pos_);
}

} // namespace sagami::kernel
