#pragma once

#include "sagami/kernel/Framebuffer.hpp"

#include <stdint.h>

namespace sagami::kernel {

// Ui: M PLUS 1 Medium, proportional. Used for desktop chrome and apps.
// Console: Cascadia Mono, monospace. Used for terminal text; it is the
// open font closest to the Consolas face Windows cmd uses.
enum class FontKind : uint32_t {
    Ui,
    Console,
};

class BitmapFont {
public:
    // Console cell advance; terminal grid math is based on this.
    static constexpr int32_t advance = 9;
    static constexpr int32_t line_height = 17;

    explicit BitmapFont(FontKind kind = FontKind::Ui) : kind_(kind) {}

    [[nodiscard]] FontKind kind() const { return kind_; }
    [[nodiscard]] int32_t charAdvance(char c) const;
    [[nodiscard]] int32_t textWidth(const char* text) const;
    [[nodiscard]] int32_t textWidth(const char* text, uint32_t length) const;

    void drawText(Framebuffer& framebuffer, int32_t x, int32_t y, const char* text, Rgba color);
    void drawText(Framebuffer& framebuffer, int32_t x, int32_t y, const char* text,
                  uint32_t length, Rgba color);

private:
    FontKind kind_;
};

} // namespace sagami::kernel
