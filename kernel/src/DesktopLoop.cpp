#include "sagami/kernel/DesktopLoop.hpp"

#include "sagami/kernel/Apic.hpp"
#include "sagami/kernel/Audio.hpp"
#include "sagami/kernel/Hda.hpp"
#include "sagami/kernel/Uhci.hpp"
#include "sagami/kernel/Bga.hpp"
#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/DirtyRegion.hpp"
#include "sagami/kernel/DisplayDevice.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Idt.hpp"
#include "sagami/kernel/InputQueue.hpp"
#include "sagami/kernel/InitProcess.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/Ps2Input.hpp"
#include "sagami/kernel/Scheduler.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Syscall.hpp"
#include "sagami/kernel/UserModeTest.hpp"
#include "sagami/kernel/VboxGuest.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/VmwareGuest.hpp"
#include "sagami/kernel/Vfs.hpp"
#include "sagami/kernel/WindowManager.hpp"

namespace sagami::kernel {
namespace {

// Firmware GOP modes on real panels can exceed 4K; the draw buffers
// are allocated to fit, so the cap is a sanity bound (and an
// allocation-failure fallback), not a 3840x2160 assumption.
constexpr uint32_t kBackBufferWidth = 7680;
constexpr uint32_t kBackBufferHeight = 4320;
constexpr uint32_t kTimerHz = 120;

// Draw buffers sized to the actual framebuffer instead of a static
// 3840x2160 pair (about 66 MiB of BSS). They grow on mode changes and
// are never shrunk, so a later smaller mode reuses the same memory.
struct DrawBuffer {
    uint8_t* ptr = nullptr;
    uint32_t frames = 0;

    bool ensure(size_t bytes) {
        const size_t needed_frames = (bytes + kPageSize - 1) /
                                     kPageSize;
        if (needed_frames <= frames) {
            return true;
        }
        if (needed_frames > 0xFFFFFFFFu) {
            return false;
        }
        const uintptr_t memory =
            allocateFrames(static_cast<uint32_t>(needed_frames));
        if (memory == 0) {
            return false;
        }
        if (ptr != nullptr) {
            freeFrames(reinterpret_cast<uintptr_t>(ptr), frames);
        }
        ptr = reinterpret_cast<uint8_t*>(memory);
        frames = static_cast<uint32_t>(needed_frames);
        return true;
    }
};

DrawBuffer g_back_buffer;
DrawBuffer g_drag_buffer;

bool ensureDrawBuffers(size_t bytes) {
    return g_back_buffer.ensure(bytes) && g_drag_buffer.ensure(bytes);
}

} // namespace

bool runDesktopLoop(FramebufferInfo fb_info) {
    Framebuffer framebuffer {fb_info};
    if (!framebuffer.valid()) {
        return false;
    }
    initializeDisplayDevice(fb_info);
    if (framebuffer.width() > kBackBufferWidth || framebuffer.height() > kBackBufferHeight) {
        return false;
    }

    if (!ensureDrawBuffers(framebuffer.byteSize())) {
        serialWrite("desktop: draw buffer allocation failed\n");
        return false;
    }
    Framebuffer back_buffer {fb_info};
    back_buffer.setDrawBuffer(g_back_buffer.ptr);
    Framebuffer drag_buffer {fb_info};
    drag_buffer.setDrawBuffer(g_drag_buffer.ptr);

    Desktop desktop {framebuffer.width(), framebuffer.height()};
    g_desktop = &desktop;
    desktop.render(back_buffer);
    drag_buffer.copyRectFrom(back_buffer, {0, 0, static_cast<int32_t>(framebuffer.width()), static_cast<int32_t>(framebuffer.height())});
    desktop.renderCursor(drag_buffer);
    framebuffer.presentFrom(drag_buffer);
    Rect displayed_cursor_rect = desktop.cursorDamageRect();

    initializeIdt();
    initializeSyscalls();
    initializeVfs();
    if (hdaAvailable()) {
        registerAudioSink("hda", 48000);
    }
    initializeScheduler();
    kernelFdTable().initializeStandardFiles();

    serialWrite("starting init ELF\n");
    runEmbeddedInitProcess();

    initializePit(kTimerHz);
    initializePs2Input();
    setIrqHandler(0, timerIrqHandler);
    setIrqHandler(1, keyboardIrqHandler);
    setIrqHandler(12, mouseIrqHandler);
    if (ps2KeyboardAvailable()) {
        enableIrq(1);
    }
    if (ps2MouseAvailable()) {
        enableIrq(12);
    }
    if (!startLapicTimer(kTimerHz)) {
        enableIrq(0); // PIT timer fallback
    }

#ifdef SAGAMI_RUN_USERMODE_TEST
    serialWrite("starting usermode test\n");
    runUserModeSmokeTest();
#endif

    uint32_t last_render_tick = static_cast<uint32_t>(timerTicks());
    uint32_t last_clock_tick = last_render_tick;
    uint32_t last_caret_tick = last_render_tick;
    uint32_t last_bga_watch_tick = last_render_tick;
    bool dirty = false;
    uint32_t last_client_sequence = 0;
    // Timer liveness watchdog: if neither the LAPIC timer nor the
    // PIT delivers ticks (firmware without HPET/PIT), hlt would
    // sleep until a PS/2 IRQ and USB HID polling would stall.
    // After enough tick-less iterations, busy-poll instead.
    uint32_t watchdog_tick = last_render_tick;
    uint32_t watchdog_iterations = 0;
    bool timer_dead = false;
    DirtyRegion dirty_region;
    dirty_region.reset(framebuffer.width(), framebuffer.height());
    asm volatile("sti");

    for (;;) {
        const uint32_t tick = static_cast<uint32_t>(timerTicks());
        desktop.setAnimationTick(tick);

        uhciPoll();
        if (hdaAvailable()) {
            hdaPoll();
            uint8_t audio_buffer[4096];
            const uint32_t writable = hdaWritableBytes();
            const uint32_t chunk = writable < sizeof(audio_buffer) ? writable : static_cast<uint32_t>(sizeof(audio_buffer));
            if (chunk >= 4) {
                const uint32_t produced = audioRequestSamples(audio_buffer, chunk);
                if (produced > 0) {
                    hdaPlaySamples(audio_buffer, produced);
                }
            }
        }
        InputEvent event;
        while (inputQueue().pop(event)) {
            if (event.type == InputEventType::Key) {
                if (desktop.clientWindowFocused()) {
                    userInputQueue().push(event);
                } else {
                    desktop.handleKey(event.key);
                }
            } else if (event.type == InputEventType::Mouse) {
                if (desktop.handleMouse(event.mouse.dx, event.mouse.dy, event.mouse.wheel, event.mouse.left, event.mouse.right)) {
                    dirty = true;
                }
                int32_t client_x = 0;
                int32_t client_y = 0;
                if (desktop.clientPointer(client_x, client_y)) {
                    InputEvent pointer = event;
                    pointer.abs_x = client_x;
                    pointer.abs_y = client_y;
                    pointer.absolute = true;
                    userInputQueue().push(pointer);
                }
            }
        }

        const uint32_t client_sequence = displayClientFrameSequence();
        if (client_sequence != last_client_sequence) {
            if (displayClientActive()) {
                desktop.showClientWindow();
            } else {
                desktop.hideClientWindow();
            }
            last_client_sequence = client_sequence;
            const Rect client_damage = desktop.clientWindowDamageRect();
            if (client_damage.width > 0 && client_damage.height > 0) {
                dirty = true;
                dirty_region.add(client_damage);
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
            ensureDrawBuffers(static_cast<size_t>(requested_width) * 4 * requested_height) &&
            setVideoMode(requested_width, requested_height, requested_bpp)) {
            const FramebufferInfo next_info = currentFramebufferInfo();
            if (next_info.address != 0) {
                initializeDisplayDevice(next_info);
                framebuffer = Framebuffer {next_info};
                back_buffer = Framebuffer {next_info};
                back_buffer.setDrawBuffer(g_back_buffer.ptr);
                drag_buffer = Framebuffer {next_info};
                drag_buffer.setDrawBuffer(g_drag_buffer.ptr);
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
                if (next_info.width <= kBackBufferWidth && next_info.height <= kBackBufferHeight && next_info.address != 0 &&
                    ensureDrawBuffers(static_cast<size_t>(next_info.pitch) * next_info.height)) {
                    initializeDisplayDevice(next_info);
                    framebuffer = Framebuffer {next_info};
                    back_buffer = Framebuffer {next_info};
                    back_buffer.setDrawBuffer(g_back_buffer.ptr);
                    drag_buffer = Framebuffer {next_info};
                    drag_buffer.setDrawBuffer(g_drag_buffer.ptr);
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
        } else if (drag_commit_requested || ((dirty && !moving_window && !selecting_region) &&
                                              wm::frameDue(tick, last_render_tick, 2))) {
            // Frame pacing: scene presents at most every 2 ticks
            // (60 Hz at the 120 Hz timer). No hardware VSync signal
            // exists on GOP, so this is pacing, not true VSync.
            // Drag/cursor paths above are not paced.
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
            // Copy and present each damaged rect instead of the
            // merged bounding box: disjoint damage no longer
            // copies the undamaged area between rects twice.
            // The cursor rects are part of the dirty set, so
            // the composited cursor is covered.
            for (uint32_t i = 0; i < dirty_region.count; ++i) {
                drag_buffer.copyRectFrom(back_buffer, dirty_region.rects[i]);
            }
            desktop.renderCursor(drag_buffer);
            drag_buffer.setClip(screen_rect);
            for (uint32_t i = 0; i < dirty_region.count; ++i) {
                framebuffer.presentRectFrom(drag_buffer, dirty_region.rects[i]);
            }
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

        if (tick != watchdog_tick) {
            watchdog_tick = tick;
            watchdog_iterations = 0;
            timer_dead = false;
        } else if (!timer_dead && ++watchdog_iterations > 200000) {
            timer_dead = true;
            serialWrite("desktop: timer ticks not advancing, "
                        "busy-polling instead of hlt\n");
        }
        if (!desktop.cursorAnimating() && !timer_dead) {
            asm volatile("hlt");
        } else if (timer_dead) {
            asm volatile("pause");
        }
    }
    return true;
}

} // namespace sagami::kernel
