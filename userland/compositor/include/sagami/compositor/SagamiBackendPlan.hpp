#pragma once

#include "SagamiOsAbi.hpp"

namespace sagami::compositor {

// Design anchor for the future wlroots native backend.
//
// sagami_backend:
//   - opens /dev/display0 and /dev/input/event0
//   - exposes a wlr_output backed by the display framebuffer
//   - exposes wlr_input_device events from InputEvent reads
//   - uses memfd/ftruncate/mmap for wl_shm-like buffers
//   - uses socketpair/sendfd/recvfd as the basis for Wayland IPC
//
// Window management mapping:
//   - probe Window becomes future View
//   - titlebar hit-test becomes server-side decoration hit-test
//   - left-button drag becomes interactive move
//   - full backbuffer redraw becomes future scene/effect render pass
//
// This file intentionally has no wlroots dependency so it can be shared with
// early SagamiOS userland builds before the full wlroots port is available.
struct SagamiBackendPlan {
    const char* display_path = abi::display_device;
    const char* input_path = abi::input_device;
};

} // namespace sagami::compositor
