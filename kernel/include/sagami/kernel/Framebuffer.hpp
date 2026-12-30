#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

enum class CursorKind : uint32_t;
enum class MaterialIcon : uint32_t;

struct Rgba {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;
};

struct Rect {
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = 0;
    int32_t height = 0;
};

struct BitmapSprite {
    uint32_t width = 0;
    uint32_t height = 0;
    const uint32_t* pixels = nullptr; // 0xAARRGGBB
    bool premultiplied_alpha = false;
};

struct FramebufferInfo {
    uint64_t address = 0;
    uint32_t pitch = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint8_t bpp = 0;
    uint8_t type = 0;
    uint8_t red_pos = 16;
    uint8_t green_pos = 8;
    uint8_t blue_pos = 0;
};

class Framebuffer {
public:
    explicit Framebuffer(const FramebufferInfo& info);

    [[nodiscard]] bool valid() const { return buffer_ != nullptr && bpp_ == 32 && type_ == 1; }
    [[nodiscard]] uint32_t width() const { return width_; }
    [[nodiscard]] uint32_t height() const { return height_; }
    [[nodiscard]] size_t byteSize() const { return static_cast<size_t>(pitch_) * height_; }
    [[nodiscard]] uint32_t pitch() const { return pitch_; }

    void setDrawBuffer(volatile uint8_t* buffer);
    void setClip(Rect clip);
    [[nodiscard]] Rect clip() const { return clip_; }
    void copyRectFrom(const Framebuffer& source_buffer, Rect rect);
    void presentFrom(const Framebuffer& back_buffer);
    void presentRectFrom(const Framebuffer& back_buffer, Rect rect);

    void clear(Rgba color);
    void fillRect(Rect rect, Rgba color);
    void blendRect(Rect rect, Rgba color, uint8_t alpha);
    void blendPixel(int32_t x, int32_t y, Rgba color, uint8_t alpha);
    void drawRect(Rect rect, Rgba color);
    void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Rgba color);
    void drawLineThick(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t thickness, Rgba color);
    void drawRoundedRect(Rect rect, int32_t radius, Rgba color);
    void drawSprite(const BitmapSprite& sprite, int32_t x, int32_t y);
    void drawSpriteAlpha(const BitmapSprite& sprite, int32_t x, int32_t y, uint8_t alpha);
    void drawSpriteScaled(const BitmapSprite& sprite, Rect destination, uint8_t alpha = 255);
    void drawSelectionRect(Rect rect);
    void drawDesktop(Rgba topbar = Rgba {0, 0, 0, 255}, Rgba topbar_text = Rgba {255, 255, 255, 255}, Rgba menu_text = Rgba {220, 220, 220, 255});
    void drawDesktop(Rect clip, Rgba topbar = Rgba {0, 0, 0, 255}, Rgba topbar_text = Rgba {255, 255, 255, 255}, Rgba menu_text = Rgba {220, 220, 220, 255});
    void drawWindow(Rect frame, const char* title, MaterialIcon icon, bool focused, bool maximized, Rgba border = Rgba {95, 105, 115, 255}, Rgba title_bar = Rgba {58, 60, 62, 255}, Rgba client_bg = Rgba {0, 0, 0, 255}, Rgba title_color = Rgba {220, 220, 220, 255}, uint8_t alpha = 255, int32_t hover_button = -1);
    void drawCursor(int32_t x, int32_t y, CursorKind kind);
    void drawGlyph(int32_t x, int32_t y, const uint8_t* glyph, int32_t glyph_width,
                   int32_t glyph_height, int32_t glyph_stride, Rgba color);

private:
    void putPixel(int32_t x, int32_t y, Rgba color);
    void fillRoundedRect(Rect rect, int32_t radius, Rgba color, uint8_t alpha);
    [[nodiscard]] uint32_t pack(Rgba color) const;

    volatile uint8_t* buffer_ = nullptr;
    volatile uint8_t* front_buffer_ = nullptr;
    uint32_t pitch_ = 0;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    uint8_t bpp_ = 0;
    uint8_t type_ = 0;
    uint8_t red_pos_ = 16;
    uint8_t green_pos_ = 8;
    uint8_t blue_pos_ = 0;
    Rect clip_ {0, 0, 16384, 16384};
};

} // namespace sagami::kernel
