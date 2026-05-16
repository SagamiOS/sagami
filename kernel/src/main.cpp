#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/Bga.hpp"
#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/DisplayDevice.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/Gdt.hpp"
#include "sagami/kernel/Idt.hpp"
#include "sagami/kernel/InputQueue.hpp"
#include "sagami/kernel/InitProcess.hpp"
#include "sagami/kernel/Multiboot.hpp"
#include "sagami/kernel/Pic.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/Ps2Input.hpp"
#include "sagami/kernel/Scheduler.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Syscall.hpp"
#include "sagami/kernel/UserModeTest.hpp"
#include "sagami/kernel/VboxGuest.hpp"
#include "sagami/kernel/VideoDriver.hpp"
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
}

extern "C" void kernel_main(uint32_t multiboot_magic, uint32_t multiboot_info) {
    using namespace sagami::kernel;

    asm volatile("cli");
    initializeSerial();
    serialWrite("SagamiOS kernel_main\n");
    initializeGdt();

    if (multiboot_magic == kMultiboot2BootloaderMagic) {
        const auto* info = reinterpret_cast<const Multiboot2Info*>(multiboot_info);
        const auto end_addr = multiboot_info + info->total_size;

        uint32_t total_memory_kib = 0;
        for (auto scan_addr = multiboot_info + sizeof(Multiboot2Info); scan_addr < end_addr;) {
            const auto* tag = reinterpret_cast<const Multiboot2Tag*>(scan_addr);
            if (tag->type == kMultiboot2TagTypeEnd) {
                break;
            }
            if (tag->type == kMultiboot2TagTypeBasicMemoryInfo) {
                const auto* memory_tag = reinterpret_cast<const Multiboot2BasicMemoryInfoTag*>(tag);
                total_memory_kib = memory_tag->mem_lower_kib + memory_tag->mem_upper_kib;
            }
            scan_addr += (tag->size + 7) & ~static_cast<uint32_t>(7);
        }
        setTotalMemoryKib(total_memory_kib);
        initializeAcpiPower(info);
        initializeVideoDriver(info);
        initializeVboxGuest();

        auto tag_addr = multiboot_info + sizeof(Multiboot2Info);
        while (tag_addr < end_addr) {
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
                    framebuffer.presentFrom(back_buffer);
                    desktop.renderCursor(framebuffer);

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
                    asm volatile("sti");

                    for (;;) {
                        InputEvent event;
                        while (inputQueue().pop(event)) {
                            if (event.type == InputEventType::Key) {
                                desktop.handleKey(event.key);
                                dirty = true;
                            } else if (event.type == InputEventType::Mouse) {
                                if (desktop.handleMouse(event.mouse.dx, event.mouse.dy, event.mouse.wheel, event.mouse.left, event.mouse.right)) {
                                    dirty = true;
                                }
                            }
                        }

                        if (desktop.consumeRenderRequest()) {
                            dirty = true;
                        }

                        const uint32_t tick = static_cast<uint32_t>(timerTicks());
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
                                dirty = true;
                            }
                        }
                        const Rect old_cursor_rect = desktop.cursorDamageRect();
                        const bool cursor_moved = desktop.animateCursor();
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
                            }
                        }
                        if (tick - last_bga_watch_tick >= kTimerHz) {
                            last_bga_watch_tick = tick;
                            bool video_changed = bgaResolutionWatchdog();
                            video_changed = vboxGuestPollDisplayChange(framebuffer.width(), framebuffer.height()) || video_changed;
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
                                }
                                dirty = true;
                            }
                        }
                        if (tick - last_caret_tick >= kTimerHz / 2) {
                            last_caret_tick = tick;
                            desktop.toggleCaret();
                            if (!moving_window && !selecting_region) {
                                dirty = true;
                            }
                        }

                        if (drag_underlay_requested) {
                            desktop.renderWithoutDraggedWindow(back_buffer);
                            if (drag_damage_pending || selection_damage_pending) {
                                Rect damage_rect = unionRect(previous_drag_rect, current_drag_rect);
                                damage_rect = unionRect(damage_rect, previous_selection_rect);
                                damage_rect = unionRect(damage_rect, current_selection_rect);
                                damage_rect = unionRect(damage_rect, old_cursor_rect);
                                damage_rect = unionRect(damage_rect, new_cursor_rect);
                                drag_buffer.copyRectFrom(back_buffer, damage_rect);
                                desktop.renderDraggedWindow(drag_buffer);
                                desktop.renderSelection(drag_buffer);
                                desktop.renderCursor(drag_buffer);
                                framebuffer.presentRectFrom(drag_buffer, damage_rect);
                            }
                            last_render_tick = tick;
                            dirty = false;
                        } else if (drag_damage_pending || selection_damage_pending) {
                            Rect damage_rect = unionRect(previous_drag_rect, current_drag_rect);
                            damage_rect = unionRect(damage_rect, previous_selection_rect);
                            damage_rect = unionRect(damage_rect, current_selection_rect);
                            damage_rect = unionRect(damage_rect, old_cursor_rect);
                            damage_rect = unionRect(damage_rect, new_cursor_rect);
                            drag_buffer.copyRectFrom(back_buffer, damage_rect);
                            desktop.renderDraggedWindow(drag_buffer);
                            desktop.renderSelection(drag_buffer);
                            desktop.renderCursor(drag_buffer);
                            framebuffer.presentRectFrom(drag_buffer, damage_rect);
                            last_render_tick = tick;
                        } else if (drag_commit_requested || ((dirty && !moving_window && !selecting_region) && tick != last_render_tick)) {
                            desktop.render(back_buffer);
                            framebuffer.presentFrom(back_buffer);
                            desktop.renderCursor(framebuffer);
                            last_render_tick = tick;
                            dirty = false;
                        } else if (cursor_moved) {
                            framebuffer.presentRectFrom(back_buffer, old_cursor_rect);
                            framebuffer.presentRectFrom(back_buffer, new_cursor_rect);
                            desktop.renderCursor(framebuffer);
                            last_render_tick = tick;
                        }

                        if (!desktop.cursorAnimating()) {
                            asm volatile("hlt");
                        }
                    }
                }
            }

            tag_addr += (tag->size + 7) & ~static_cast<uint32_t>(7);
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
