#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/Bga.hpp"
#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/DisplayDevice.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/Gdt.hpp"
#include "sagami/kernel/Hardware.hpp"
#include "sagami/kernel/Idt.hpp"
#include "sagami/kernel/InputQueue.hpp"
#include "sagami/kernel/InitProcess.hpp"
#include "sagami/kernel/Multiboot.hpp"
#include "sagami/kernel/Network.hpp"
#include "sagami/kernel/Pic.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/Ps2Input.hpp"
#include "sagami/kernel/Scheduler.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Syscall.hpp"
#include "sagami/kernel/UserModeTest.hpp"
#include "sagami/kernel/VboxGuest.hpp"
#include "sagami/kernel/VmwareGuest.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/UsbHci.hpp"
#include "sagami/kernel/Vfs.hpp"

namespace sagami::kernel {
Desktop* g_desktop = nullptr;
}
#include "sagami/kernel/VgaText.hpp"

#include <stdint.h>

namespace {
constexpr uint32_t kBackBufferWidth = 3840;
constexpr uint32_t kBackBufferHeight = 2160;
constexpr uint32_t kTimerHz = 120;
alignas(16) uint8_t g_back_buffer[kBackBufferWidth * kBackBufferHeight * 4];
alignas(16) uint8_t g_drag_buffer[kBackBufferWidth * kBackBufferHeight * 4];

int32_t minInt(int32_t a, int32_t b) {
    return a < b ? a : b;
}

int32_t maxInt(int32_t a, int32_t b) {
    return a > b ? a : b;
}

sagami::kernel::Rect unionRect(sagami::kernel::Rect a, sagami::kernel::Rect b) {
    if (a.width <= 0 || a.height <= 0) {
        return b;
    }
    if (b.width <= 0 || b.height <= 0) {
        return a;
    }

    const int32_t x0 = minInt(a.x, b.x);
    const int32_t y0 = minInt(a.y, b.y);
    const int32_t x1 = maxInt(a.x + a.width, b.x + b.width);
    const int32_t y1 = maxInt(a.y + a.height, b.y + b.height);
    return {x0, y0, x1 - x0, y1 - y0};
}

sagami::kernel::Rect clampRectToScreen(sagami::kernel::Rect rect, uint32_t width, uint32_t height) {
    const int32_t screen_width = static_cast<int32_t>(width);
    const int32_t screen_height = static_cast<int32_t>(height);
    int32_t x0 = rect.x;
    int32_t y0 = rect.y;
    int32_t x1 = rect.x + rect.width;
    int32_t y1 = rect.y + rect.height;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > screen_width) x1 = screen_width;
    if (y1 > screen_height) y1 = screen_height;
    if (x1 <= x0 || y1 <= y0) {
        return {0, 0, 0, 0};
    }
    return {x0, y0, x1 - x0, y1 - y0};
}

struct DirtyRegion {
    static constexpr uint32_t max_rects = 24;
    sagami::kernel::Rect rects[max_rects] {};
    uint32_t count = 0;
    uint32_t screen_width = 0;
    uint32_t screen_height = 0;

    void reset(uint32_t width, uint32_t height) {
        screen_width = width;
        screen_height = height;
        clear();
    }

    void clear() {
        count = 0;
    }

    void add(sagami::kernel::Rect rect) {
        rect = clampRectToScreen(rect, screen_width, screen_height);
        if (rect.width <= 0 || rect.height <= 0) {
            return;
        }

        if (count < max_rects) {
            rects[count++] = rect;
            return;
        }

        sagami::kernel::Rect merged = rects[0];
        for (uint32_t i = 1; i < count; ++i) {
            merged = unionRect(merged, rects[i]);
        }
        rects[0] = unionRect(merged, rect);
        count = 1;
    }

    void addFullScreen() {
        rects[0] = {0, 0, static_cast<int32_t>(screen_width), static_cast<int32_t>(screen_height)};
        count = 1;
    }

    [[nodiscard]] bool empty() const {
        return count == 0;
    }

    [[nodiscard]] sagami::kernel::Rect merged() const {
        if (count == 0) {
            return {0, 0, 0, 0};
        }

        sagami::kernel::Rect result = rects[0];
        for (uint32_t i = 1; i < count; ++i) {
            result = unionRect(result, rects[i]);
        }
        return result;
    }
};

uint32_t installedMemoryKibFromMultiboot(const sagami::kernel::Multiboot2Info* info) {
    using namespace sagami::kernel;

    if (info == nullptr) {
        return 0;
    }

    const uintptr_t start = reinterpret_cast<uintptr_t>(info) + sizeof(Multiboot2Info);
    const uintptr_t end = reinterpret_cast<uintptr_t>(info) + info->total_size;
    uint32_t basic_memory_kib = 0;
    uint64_t highest_memory_end = 0;

    for (uintptr_t scan_addr = start; scan_addr < end;) {
        const auto* tag = reinterpret_cast<const Multiboot2Tag*>(scan_addr);
        if (tag->type == kMultiboot2TagTypeEnd) {
            break;
        }

        if (tag->type == kMultiboot2TagTypeBasicMemoryInfo) {
            const auto* memory_tag = reinterpret_cast<const Multiboot2BasicMemoryInfoTag*>(tag);
            basic_memory_kib = memory_tag->mem_upper_kib + 1024u;
        } else if (tag->type == kMultiboot2TagTypeMemoryMap && tag->size >= sizeof(Multiboot2MemoryMapTag)) {
            const auto* memory_map = reinterpret_cast<const Multiboot2MemoryMapTag*>(tag);
            const uintptr_t entries_start = scan_addr + sizeof(Multiboot2MemoryMapTag);
            const uintptr_t entries_end = scan_addr + tag->size;
            for (uintptr_t entry_addr = entries_start;
                 memory_map->entry_size >= sizeof(Multiboot2MemoryMapEntry) && entry_addr + sizeof(Multiboot2MemoryMapEntry) <= entries_end;
                 entry_addr += memory_map->entry_size) {
                const auto* entry = reinterpret_cast<const Multiboot2MemoryMapEntry*>(entry_addr);
                if (entry->type != kMultiboot2MemoryAvailable) {
                    continue;
                }
                const uint64_t entry_end = entry->base_addr + entry->length;
                if (entry_end > highest_memory_end) {
                    highest_memory_end = entry_end;
                }
            }
        }

        scan_addr += (tag->size + 7u) & ~static_cast<uintptr_t>(7);
    }

    if (highest_memory_end > 0) {
        const uint64_t total_kib = highest_memory_end / 1024u;
        return total_kib > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<uint32_t>(total_kib);
    }

    return basic_memory_kib;
}
}

extern "C" void kernel_main(uintptr_t multiboot_magic, uintptr_t multiboot_info) {
    using namespace sagami::kernel;

    asm volatile("cli");
    initializeSerial();
    serialWrite("SagamiOS kernel_main\n");
    initializeGdt();

    if (multiboot_magic == kMultiboot2BootloaderMagic) {
        const auto* info = reinterpret_cast<const Multiboot2Info*>(multiboot_info);
        const auto end_addr = multiboot_info + info->total_size;

        setTotalMemoryKib(installedMemoryKibFromMultiboot(info));
        initializeAcpiPower(info);
        initializeVideoDriver(info);
        initializeHardwareDevices();
        initializeNetwork();
        initializeVboxGuest();
        initializeUsbHci();

        auto tag_addr = reinterpret_cast<uintptr_t>(multiboot_info) + sizeof(Multiboot2Info);
        while (tag_addr < reinterpret_cast<uintptr_t>(end_addr)) {
            const auto* tag = reinterpret_cast<const Multiboot2Tag*>(tag_addr);
            if (tag->type == kMultiboot2TagTypeEnd) {
                break;
            }

            if (tag->type == kMultiboot2TagTypeFramebuffer) {
                const auto* fb_tag = reinterpret_cast<const Multiboot2FramebufferTag*>(tag);
                FramebufferInfo fb_info {
                    .address = fb_tag->framebuffer_addr,
                    .pitch = fb_tag->framebuffer_pitch,
                    .width = fb_tag->framebuffer_width,
                    .height = fb_tag->framebuffer_height,
                    .bpp = fb_tag->framebuffer_bpp,
                    .type = fb_tag->framebuffer_type,
                    .red_pos = fb_tag->color_info[0],
                    .green_pos = fb_tag->color_info[2],
                    .blue_pos = fb_tag->color_info[4],
                };
                if (videoDriverReady()) {
                    fb_info = currentFramebufferInfo();
                }

                Framebuffer framebuffer {fb_info};
                if (framebuffer.valid()) {
                    initializeDisplayDevice(fb_info);
                    if (framebuffer.width() > kBackBufferWidth || framebuffer.height() > kBackBufferHeight) {
                        break;
                    }

                    Framebuffer back_buffer {fb_info};
                    back_buffer.setDrawBuffer(g_back_buffer);
                    Framebuffer drag_buffer {fb_info};
                    drag_buffer.setDrawBuffer(g_drag_buffer);

                    Desktop desktop {framebuffer.width(), framebuffer.height()};
                    g_desktop = &desktop;
                    desktop.render(back_buffer);
                    drag_buffer.copyRectFrom(back_buffer, {0, 0, static_cast<int32_t>(framebuffer.width()), static_cast<int32_t>(framebuffer.height())});
                    desktop.renderCursor(drag_buffer);
                    framebuffer.presentFrom(drag_buffer);
                    Rect displayed_cursor_rect = desktop.cursorDamageRect();

                    remapPic();
                    initializeIdt();
                    initializeSyscalls();
                    initializeVfs();
                    initializeScheduler();
                    kernelFdTable().initializeStandardFiles();

                    serialWrite("starting init ELF\n");
                    runEmbeddedInitProcess();

                    initializePit(kTimerHz);
                    initializePs2Input();
                    setIrqHandler(0, timerIrqHandler);
                    setIrqHandler(1, keyboardIrqHandler);
                    setIrqHandler(12, mouseIrqHandler);
                    setIrqMask(0, false);
                    setIrqMask(1, false);
                    setIrqMask(2, false);
                    setIrqMask(12, false);

#ifdef SAGAMI_RUN_USERMODE_TEST
                    serialWrite("starting usermode test\n");
                    runUserModeSmokeTest();
#endif

                    uint32_t last_render_tick = static_cast<uint32_t>(timerTicks());
                    uint32_t last_clock_tick = last_render_tick;
                    uint32_t last_caret_tick = last_render_tick;
                    uint32_t last_bga_watch_tick = last_render_tick;
                    bool dirty = false;
                    DirtyRegion dirty_region;
                    dirty_region.reset(framebuffer.width(), framebuffer.height());
                    asm volatile("sti");

                    for (;;) {
                        const uint32_t tick = static_cast<uint32_t>(timerTicks());
                        desktop.setAnimationTick(tick);

                        InputEvent event;
                        while (inputQueue().pop(event)) {
                            if (event.type == InputEventType::Key) {
                                desktop.handleKey(event.key);
                            } else if (event.type == InputEventType::Mouse) {
                                if (desktop.handleMouse(event.mouse.dx, event.mouse.dy, event.mouse.wheel, event.mouse.left, event.mouse.right)) {
                                    dirty = true;
                                }
                            }
                        }

                        if (tick - last_caret_tick >= kTimerHz / 2) {
                            last_caret_tick = tick;
                            if (!desktop.movingWindow() && !desktop.selectingRegion()) {
                                desktop.toggleCaret();
                            }
                        }

                        Rect render_damage {};
                        if (desktop.consumeRenderDamage(render_damage)) {
                            dirty = true;
                            dirty_region.add(render_damage);
                        }

                        uint32_t requested_width = 0;
                        uint32_t requested_height = 0;
                        uint32_t requested_bpp = 32;
                        if (desktop.consumeVideoModeRequest(requested_width, requested_height, requested_bpp) &&
                            requested_width <= kBackBufferWidth && requested_height <= kBackBufferHeight &&
                            setVideoMode(requested_width, requested_height, requested_bpp)) {
                            const FramebufferInfo next_info = currentFramebufferInfo();
                            if (next_info.address != 0) {
                                initializeDisplayDevice(next_info);
                                framebuffer = Framebuffer {next_info};
                                back_buffer = Framebuffer {next_info};
                                back_buffer.setDrawBuffer(g_back_buffer);
                                drag_buffer = Framebuffer {next_info};
                                drag_buffer.setDrawBuffer(g_drag_buffer);
                                desktop.resize(next_info.width, next_info.height);
                                displayed_cursor_rect = desktop.cursorDamageRect();
                                dirty = true;
                                dirty_region.reset(next_info.width, next_info.height);
                                dirty_region.addFullScreen();
                            }
                        }
                        const Rect old_cursor_rect = displayed_cursor_rect;
                        const bool cursor_moved = desktop.animateCursor();
                        const bool window_animated = desktop.animateWindows(tick);
                        if (window_animated) {
                            dirty = true;
                            Rect animation_damage {};
                            if (desktop.consumeWindowAnimationDamage(animation_damage)) {
                                dirty_region.add(animation_damage);
                            } else {
                                dirty_region.addFullScreen();
                            }
                        }
                        if (cursor_moved) {
                            desktop.updateMovingWindowFromCursor();
                            desktop.updateSelectionFromCursor();
                        }
                        const Rect new_cursor_rect = desktop.cursorDamageRect();
                        const bool drag_underlay_requested = desktop.consumeDragUnderlayRequest();
                        const bool drag_commit_requested = desktop.consumeDragCommitRequest();
                        Rect previous_drag_rect {};
                        Rect current_drag_rect {};
                        const bool drag_damage_pending = desktop.consumeDragDamage(previous_drag_rect, current_drag_rect);
                        Rect previous_selection_rect {};
                        Rect current_selection_rect {};
                        const bool selection_damage_pending = desktop.consumeSelectionDamage(previous_selection_rect, current_selection_rect);
                        const bool moving_window = desktop.movingWindow();
                        const bool selecting_region = desktop.selectingRegion();
                        if (tick - last_clock_tick >= kTimerHz) {
                            last_clock_tick = tick;
                            if (!moving_window && !selecting_region) {
                                dirty = true;
                                dirty_region.add({
                                    static_cast<int32_t>(framebuffer.width()) - 230,
                                    0,
                                    230,
                                    28,
                                });
                            }
                        }
                        if (tick - last_bga_watch_tick >= kTimerHz) {
                            last_bga_watch_tick = tick;
                            bool video_changed = bgaResolutionWatchdog();
                            video_changed = vboxGuestPollDisplayChange(framebuffer.width(), framebuffer.height()) || video_changed;
                            video_changed = vmwareGuestPollDisplayChange(framebuffer.width(), framebuffer.height()) || video_changed;
                            if (video_changed) {
                                const FramebufferInfo next_info = currentFramebufferInfo();
                                if (next_info.width <= kBackBufferWidth && next_info.height <= kBackBufferHeight && next_info.address != 0) {
                                    initializeDisplayDevice(next_info);
                                    framebuffer = Framebuffer {next_info};
                                    back_buffer = Framebuffer {next_info};
                                    back_buffer.setDrawBuffer(g_back_buffer);
                                    drag_buffer = Framebuffer {next_info};
                                    drag_buffer.setDrawBuffer(g_drag_buffer);
                                    desktop.resize(next_info.width, next_info.height);
                                    displayed_cursor_rect = desktop.cursorDamageRect();
                                    dirty_region.reset(next_info.width, next_info.height);
                                }
                                dirty = true;
                                dirty_region.addFullScreen();
                            }
                        }
                        if (drag_underlay_requested) {
                            if (drag_damage_pending || selection_damage_pending) {
                                const Rect screen_rect {0, 0, static_cast<int32_t>(framebuffer.width()), static_cast<int32_t>(framebuffer.height())};
                                Rect damage_rect = unionRect(previous_drag_rect, current_drag_rect);
                                damage_rect = unionRect(damage_rect, previous_selection_rect);
                                damage_rect = unionRect(damage_rect, current_selection_rect);
                                damage_rect = unionRect(damage_rect, old_cursor_rect);
                                damage_rect = unionRect(damage_rect, new_cursor_rect);
                                back_buffer.setClip(damage_rect);
                                desktop.renderWithoutDraggedWindow(back_buffer, damage_rect);
                                back_buffer.setClip(screen_rect);
                                drag_buffer.setClip(damage_rect);
                                drag_buffer.copyRectFrom(back_buffer, damage_rect);
                                desktop.renderDraggedWindow(drag_buffer);
                                desktop.renderSelection(drag_buffer);
                                desktop.renderCursor(drag_buffer);
                                drag_buffer.setClip(screen_rect);
                                framebuffer.presentRectFrom(drag_buffer, damage_rect);
                                displayed_cursor_rect = new_cursor_rect;
                            }
                            last_render_tick = tick;
                            dirty = false;
                            dirty_region.clear();
                        } else if (drag_damage_pending || selection_damage_pending) {
                            const Rect screen_rect {0, 0, static_cast<int32_t>(framebuffer.width()), static_cast<int32_t>(framebuffer.height())};
                            Rect damage_rect = unionRect(previous_drag_rect, current_drag_rect);
                            damage_rect = unionRect(damage_rect, previous_selection_rect);
                            damage_rect = unionRect(damage_rect, current_selection_rect);
                            damage_rect = unionRect(damage_rect, old_cursor_rect);
                            damage_rect = unionRect(damage_rect, new_cursor_rect);
                            drag_buffer.setClip(damage_rect);
                            drag_buffer.copyRectFrom(back_buffer, damage_rect);
                            desktop.renderDraggedWindow(drag_buffer);
                            desktop.renderSelection(drag_buffer);
                            desktop.renderCursor(drag_buffer);
                            drag_buffer.setClip(screen_rect);
                            framebuffer.presentRectFrom(drag_buffer, damage_rect);
                            displayed_cursor_rect = new_cursor_rect;
                            last_render_tick = tick;
                            dirty_region.clear();
                        } else if (drag_commit_requested || ((dirty && !moving_window && !selecting_region) && tick != last_render_tick)) {
                            const Rect screen_rect {0, 0, static_cast<int32_t>(framebuffer.width()), static_cast<int32_t>(framebuffer.height())};
                            if (drag_commit_requested || dirty_region.empty()) {
                                dirty_region.addFullScreen();
                            }
                            dirty_region.add(old_cursor_rect);
                            dirty_region.add(new_cursor_rect);
                            const Rect cursor_composited_rect = dirty_region.merged();
                            for (uint32_t i = 0; i < dirty_region.count; ++i) {
                                back_buffer.setClip(dirty_region.rects[i]);
                                desktop.render(back_buffer, dirty_region.rects[i]);
                            }
                            back_buffer.setClip(screen_rect);
                            drag_buffer.setClip(cursor_composited_rect);
                            drag_buffer.copyRectFrom(back_buffer, cursor_composited_rect);
                            desktop.renderCursor(drag_buffer);
                            drag_buffer.setClip(screen_rect);
                            framebuffer.presentRectFrom(drag_buffer, cursor_composited_rect);
                            displayed_cursor_rect = new_cursor_rect;
                            last_render_tick = tick;
                            dirty = false;
                            dirty_region.clear();
                        } else if (cursor_moved) {
                            const Rect screen_rect {0, 0, static_cast<int32_t>(framebuffer.width()), static_cast<int32_t>(framebuffer.height())};
                            const Rect cursor_damage = unionRect(old_cursor_rect, new_cursor_rect);
                            drag_buffer.setClip(cursor_damage);
                            drag_buffer.copyRectFrom(back_buffer, cursor_damage);
                            desktop.renderCursor(drag_buffer);
                            drag_buffer.setClip(screen_rect);
                            framebuffer.presentRectFrom(drag_buffer, cursor_damage);
                            displayed_cursor_rect = new_cursor_rect;
                            last_render_tick = tick;
                        }

                        if (!desktop.cursorAnimating()) {
                            asm volatile("hlt");
                        }
                    }
                }
            }

            tag_addr += (tag->size + 7) & ~static_cast<uintptr_t>(7);
        }
    }

    VgaText vga;
    vga.clear();
    vga.writeLine("SagamiOS");
    vga.writeLine("Booted by GRUB on QEMU.");
    vga.writeLine("Framebuffer unavailable; using VGA text fallback.");
    vga.writeLine("");
    vga.writeLine("Next target:");
    vga.writeLine("- framebuffer");
    vga.writeLine("- input event queue");
    vga.writeLine("- Linux-like window compositor");

    for (;;) {
        asm volatile("hlt");
    }
}
