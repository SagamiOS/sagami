#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/Smp.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/Vfs.hpp"
#include "sagami/kernel/VideoDriver.hpp"

#ifndef SAGAMI_BUILD_ID
#define SAGAMI_BUILD_ID "prerelease.unknown"
#endif

namespace sagami::kernel {
using namespace desktop_internal;
namespace {

const char* kTabs[3] = {"Overview", "System", "Storage"};

Rect tabRect(const AboutLayout& layout, int32_t index) {
    return {layout.tabs.x + 8 + index * 104, layout.tabs.y + 4, 98, 24};
}
Rect actionRect(const AboutLayout& layout, int32_t index) {
    return {layout.body.x + index * 132, layout.body.y + layout.body.height - 30, 124, 26};
}

void cpuBrand(char* out, int32_t capacity) {
    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    auto cpuid = [&](uint32_t leaf, uint32_t& a, uint32_t& b, uint32_t& c, uint32_t& d) {
        asm volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(leaf), "c"(0u));
    };
    char brand[49] {};
    cpuid(0x80000000u, eax, ebx, ecx, edx);
    if (eax >= 0x80000004u) {
        uint32_t* words = reinterpret_cast<uint32_t*>(brand);
        for (uint32_t leaf = 0; leaf < 3; ++leaf) {
            cpuid(0x80000002u + leaf, words[leaf * 4], words[leaf * 4 + 1],
                  words[leaf * 4 + 2], words[leaf * 4 + 3]);
        }
    } else {
        cpuid(0, eax, ebx, ecx, edx);
        uint32_t* words = reinterpret_cast<uint32_t*>(brand);
        words[0] = ebx;
        words[1] = edx;
        words[2] = ecx;
    }
    int32_t index = 0;
    bool previous_space = true;
    for (int32_t i = 0; brand[i] != '\0' && index < capacity - 1; ++i) {
        char c = brand[i];
        if (c < 32 || c > 126) c = ' ';
        if (c == ' ' && previous_space) continue;
        out[index++] = c;
        previous_space = c == ' ';
    }
    if (index > 0 && out[index - 1] == ' ') --index;
    out[index] = '\0';
    if (index == 0) appendText(out, capacity, 0, "x86_64");
}

} // namespace

void Desktop::drawAbout(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    const AboutLayout layout = aboutLayout(window);
    framebuffer.fillRect(layout.content, pal.bg);
    framebuffer.fillRect(layout.tabs, pal.sidebar);
    framebuffer.fillRect({layout.tabs.x, layout.tabs.y + layout.tabs.height - 1,
                          layout.tabs.width, 1}, pal.border);
    for (int32_t i = 0; i < 3; ++i) {
        const Rect rect = tabRect(layout, i);
        drawButton(framebuffer, rect, kTabs[i], pal, g_suite.about.tab == i,
                   pointIn(rect, cursor_x_, cursor_y_));
    }

    const int32_t x = layout.body.x;
    const int32_t width = layout.body.width;
    int32_t y = layout.body.y;
    char value[64];

    if (g_suite.about.tab == 0) {
        // Logo block: flat tile + Material glyph, no ASCII art.
        const Rect tile {x, y, 64, 64};
        framebuffer.fillRect(tile, pal.accent);
        drawMaterialIcon(framebuffer, MaterialIcon::Info, tile.x + 18, tile.y + 18, 28,
                         pal.accent_text);
        font.drawText(framebuffer, x + 80, y + 4, "Sagami OS 0.1", pal.text);
        font.drawText(framebuffer, x + 80, y + 24, "Build " SAGAMI_BUILD_ID, pal.muted);
        font.drawText(framebuffer, x + 80, y + 42, "x86_64  /  GRUB Multiboot2", pal.muted);
        y += 80;
        drawLabelValue(framebuffer, x, y, width, "Kernel", "Sagami-Kernel 0.1", pal);
        y += 24;
        drawLabelValue(framebuffer, x, y, width, "Desktop", "Sagami Desktop", pal);
        y += 24;
        drawLabelValue(framebuffer, x, y, width, "Shell", "Sagami Shell 0.1", pal);
        y += 24;
        formatUptime(value, sizeof(value), static_cast<uint32_t>(timerTicks() / 120));
        drawLabelValue(framebuffer, x, y, width, "Uptime", value, pal);
    } else if (g_suite.about.tab == 1) {
        char brand[56];
        cpuBrand(brand, sizeof(brand));
        font.drawText(framebuffer, x, y, "Processor", pal.muted);
        font.drawText(framebuffer, x, y + 20, brand, pal.text);
        y += 52;
        appendNum(value, sizeof(value), 0, onlineCpuCount());
        drawLabelValue(framebuffer, x, y, width, "CPUs online", value, pal);
        y += 24;
        formatBytes(value, sizeof(value), installedMemoryKib() * 1024ull);
        drawLabelValue(framebuffer, x, y, width, "Installed memory", value, pal);
        y += 24;
        formatBytes(value, sizeof(value), physicalMemoryUsedFrames() * 4096u);
        drawLabelValue(framebuffer, x, y, width, "Memory in use", value, pal);
        y += 24;
        char resolution[24];
        formatResolution(resolution, screen_width_, screen_height_);
        drawLabelValue(framebuffer, x, y, width, "Display", resolution, pal);
        y += 24;
        drawLabelValue(framebuffer, x, y, width, "Video backend",
                       compactVideoBackendName(), pal);
        y += 24;
        appendNum(value, sizeof(value), 0, processCount());
        drawLabelValue(framebuffer, x, y, width, "Processes", value, pal);
    } else {
        formatBytes(value, sizeof(value), ramfsUsedBytes());
        drawLabelValue(framebuffer, x, y, width, "Tmp (ramfs) used", value, pal);
        y += 24;
        appendNum(value, sizeof(value), 0, ramfsNodeCount());
        drawLabelValue(framebuffer, x, y, width, "Tmp nodes", value, pal);
        y += 24;
        VfsStat stat;
        drawLabelValue(framebuffer, x, y, width, "FAT32 disk (/disk)",
                       vfsStat("/disk", stat) ? "mounted" : "not present", pal);
        y += 24;
        drawLabelValue(framebuffer, x, y, width, "Boot media (/iso)",
                       vfsStat("/iso", stat) ? "ISO 9660" : "not present", pal);
        y += 24;
        font.drawText(framebuffer, x, y + 8,
                      "Ramfs contents are lost on reboot.", pal.muted);
    }

    const char* actions[3] = {"Settings", "Monitor", "Files"};
    for (int32_t i = 0; i < 3; ++i) {
        const Rect rect = actionRect(layout, i);
        if (rect.x + rect.width > layout.body.x + width) break;
        drawButton(framebuffer, rect, actions[i], pal, false,
                   pointIn(rect, cursor_x_, cursor_y_));
    }
    char uptime[32];
    formatUptime(uptime, sizeof(uptime), static_cast<uint32_t>(timerTicks() / 120));
    char left[48];
    int32_t index = appendText(left, sizeof(left), 0, "up ");
    appendText(left, sizeof(left), index, uptime);
    drawStatusBar(framebuffer, layout.content, pal, left, "Sagami OS 0.1");
}

bool Desktop::activateAboutControl(const WindowModel& window) {
    const AboutLayout layout = aboutLayout(window);
    for (int32_t i = 0; i < 3; ++i) {
        if (pointIn(tabRect(layout, i), cursor_x_, cursor_y_)) {
            g_suite.about.tab = static_cast<uint8_t>(i);
            render_requested_ = true;
            return true;
        }
    }
    const WindowKind targets[3] = {WindowKind::Settings, WindowKind::TaskManager,
                                   WindowKind::Files};
    for (int32_t i = 0; i < 3; ++i) {
        if (pointIn(actionRect(layout, i), cursor_x_, cursor_y_)) {
            focusWindowByKind(targets[i]);
            render_requested_ = true;
            return true;
        }
    }
    return false;
}

bool Desktop::updateAboutDrag(const WindowModel& window) {
    (void)window;
    return false;
}

} // namespace sagami::kernel
