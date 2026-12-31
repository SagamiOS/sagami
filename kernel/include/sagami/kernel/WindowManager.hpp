#pragma once

// Window-manager policy, separated from the Desktop renderer and
// from kernel services: z-order (normal band below the always-on-top
// band, like Windows), modal blocking, work-area clamping on
// resolution changes, frame pacing, and soft-shadow parameters.
// The Desktop owns the window list and drawing; this module only
// decides. It has no kernel dependencies beyond Rect.

#include "sagami/kernel/Framebuffer.hpp"

#include <stdint.h>

namespace sagami::kernel::wm {

// Index a raised window should occupy in a back-to-front array.
// A normal window rises to the top of the normal band but stays
// below every always-on-top window; a topmost window rises above
// all. `topmost[i]` describes the array before removal of the
// raised window at `index`; the result is in the array after
// removal (count - 1 entries).
uint32_t raiseInsertionIndex(const bool* topmost, uint32_t count,
                             uint32_t index);

// A visible modal window blocks activation of every other window.
// Returns the blocking index, or -1 when nothing blocks `index`.
int32_t modalBlocker(const bool* modal, const bool* visible,
                     uint32_t count, uint32_t index);

// Keep a frame reachable inside the work area (below the top bar,
// above the taskbar) after a resolution/monitor change. Frames
// larger than the work area are shrunk to fit.
Rect clampFrameToWorkArea(Rect frame, uint32_t screen_width,
                          uint32_t screen_height, int32_t top_bar,
                          int32_t taskbar);

// Frame pacing: present scene damage at most once per interval
// (the desktop timer runs at 120 Hz, so 2 ticks = 60 Hz). Drag and
// cursor updates bypass pacing at the call site. There is no
// hardware VSync signal on the GOP framebuffer, so this is pacing,
// not true VSync.
bool frameDue(uint32_t tick, uint32_t last_present_tick,
              uint32_t interval_ticks);

// Soft shadow: layered translucent rects approximating a blurred
// drop shadow. Layer 0 is the widest/faintest.
struct ShadowLayer {
    int32_t offset_x;
    int32_t offset_y;
    int32_t spread;
    uint8_t alpha;
};
uint32_t shadowLayers(bool focused, uint8_t window_alpha,
                      ShadowLayer* out, uint32_t capacity);

} // namespace sagami::kernel::wm
