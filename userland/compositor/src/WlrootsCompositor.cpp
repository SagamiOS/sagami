#include "sagami/compositor/WlrootsCompositor.hpp"

extern "C" {
#include <wayland-server-core.h>
}

// Some wlroots releases expose C99 static array parameters in public headers
// (for example float color[static 4]), which C++ cannot parse. Keep this
// compatibility shim local to the C headers.
#define static
extern "C" {
#include <wlr/backend.h>
#include <wlr/render/allocator.h>
#include <wlr/render/pass.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_shm.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>
}
#undef static

#include <cstddef>
#include <cstdio>
#include <memory>

namespace sagami::compositor {

struct WlrootsCompositor::Listeners {
    wl_listener new_output {};
    wl_listener new_xdg_surface {};
    WlrootsCompositor* owner = nullptr;
};

struct WlrootsCompositor::OutputState {
    wlr_output* output = nullptr;
    wl_listener output_frame {};
    wl_listener output_destroy {};
    WlrootsCompositor* owner = nullptr;
};

struct WlrootsCompositor::View {
    wlr_xdg_surface* surface = nullptr;
    wl_listener destroy {};
    WlrootsCompositor* owner = nullptr;
    int x = 80;
    int y = 80;
    float opacity = 1.0f;
};

WlrootsCompositor::WlrootsCompositor()
    : listeners_(std::make_unique<Listeners>()) {
    listeners_->owner = this;
}

WlrootsCompositor::~WlrootsCompositor() {
    if (display_ != nullptr) {
        wl_display_destroy_clients(display_);
    }
    if (backend_ != nullptr) {
        wlr_backend_destroy(backend_);
    }
    if (display_ != nullptr) {
        wl_display_destroy(display_);
    }
}

bool WlrootsCompositor::initialize() {
    wlr_log_init(WLR_INFO, nullptr);

    display_ = wl_display_create();
    if (display_ == nullptr) {
        std::fprintf(stderr, "failed to create wl_display\n");
        return false;
    }

    backend_ = wlr_backend_autocreate(display_, nullptr);
    if (backend_ == nullptr) {
        std::fprintf(stderr, "failed to create wlroots backend\n");
        return false;
    }

    renderer_ = wlr_renderer_autocreate(backend_);
    if (renderer_ == nullptr) {
        std::fprintf(stderr, "failed to create wlroots renderer\n");
        return false;
    }
    wlr_renderer_init_wl_display(renderer_, display_);

    allocator_ = wlr_allocator_autocreate(backend_, renderer_);
    if (allocator_ == nullptr) {
        std::fprintf(stderr, "failed to create wlroots allocator\n");
        return false;
    }

    compositor_ = wlr_compositor_create(display_, 6, renderer_);
    shm_ = wlr_shm_create_with_renderer(display_, 1, renderer_);
    subcompositor_ = wlr_subcompositor_create(display_);
    seat_ = wlr_seat_create(display_, "seat0");
    xdg_shell_ = wlr_xdg_shell_create(display_, 6);
    if (compositor_ == nullptr || shm_ == nullptr || subcompositor_ == nullptr || seat_ == nullptr || xdg_shell_ == nullptr) {
        std::fprintf(stderr, "failed to create core Wayland globals\n");
        return false;
    }

    listeners_->new_output.notify = WlrootsCompositor::handleNewOutput;
    wl_signal_add(&backend_->events.new_output, &listeners_->new_output);

    listeners_->new_xdg_surface.notify = WlrootsCompositor::handleNewXdgSurface;
    wl_signal_add(&xdg_shell_->events.new_surface, &listeners_->new_xdg_surface);

    const char* socket = wl_display_add_socket_auto(display_);
    if (socket == nullptr) {
        std::fprintf(stderr, "failed to create Wayland socket\n");
        return false;
    }
    socket_name_ = socket;

    if (!wlr_backend_start(backend_)) {
        std::fprintf(stderr, "failed to start wlroots backend\n");
        return false;
    }

    std::fprintf(stderr, "Sagami wlroots compositor running on WAYLAND_DISPLAY=%s\n", socket_name_.c_str());
    return true;
}

int WlrootsCompositor::run() {
    if (display_ == nullptr) {
        return 1;
    }

    wl_display_run(display_);
    return 0;
}

void WlrootsCompositor::handleNewOutput(wl_listener* listener, void* data) {
    auto* listeners = reinterpret_cast<Listeners*>(
        reinterpret_cast<char*>(listener) - offsetof(Listeners, new_output));
    listeners->owner->initializeOutput(static_cast<wlr_output*>(data));
}

void WlrootsCompositor::handleOutputFrame(wl_listener* listener, void*) {
    auto* state = reinterpret_cast<OutputState*>(
        reinterpret_cast<char*>(listener) - offsetof(OutputState, output_frame));
    wlr_output* output = state->output;
    if (output == nullptr) {
        return;
    }

    wlr_output_state output_state;
    wlr_output_state_init(&output_state);

    int buffer_age = 0;
    wlr_render_pass* pass = wlr_output_begin_render_pass(output, &output_state, &buffer_age, nullptr);
    if (pass == nullptr) {
        wlr_output_state_finish(&output_state);
        return;
    }

    int width = 0;
    int height = 0;
    wlr_output_effective_resolution(output, &width, &height);

    const wlr_render_rect_options background {
        .box = {
            .x = 0,
            .y = 0,
            .width = width,
            .height = height,
        },
        .color = {
            .r = 0.08f,
            .g = 0.10f,
            .b = 0.13f,
            .a = 1.0f,
        },
        .clip = nullptr,
        .blend_mode = WLR_RENDER_BLEND_MODE_NONE,
    };
    wlr_render_pass_add_rect(pass, &background);

    const bool submitted = wlr_render_pass_submit(pass);
    if (submitted) {
        wlr_output_commit_state(output, &output_state);
    }
    wlr_output_state_finish(&output_state);
    wlr_output_schedule_frame(output);
    static uint32_t frame_count = 0;
    if ((frame_count++ % 120) == 0) {
        std::fprintf(stderr, "rendered frame on %s, views=%zu\n", output->name, state->owner->views_.size());
    }
}

void WlrootsCompositor::handleOutputDestroy(wl_listener* listener, void*) {
    auto* state = reinterpret_cast<OutputState*>(
        reinterpret_cast<char*>(listener) - offsetof(OutputState, output_destroy));
    state->owner->removeOutput(state);
}

void WlrootsCompositor::handleNewXdgSurface(wl_listener* listener, void* data) {
    auto* listeners = reinterpret_cast<Listeners*>(
        reinterpret_cast<char*>(listener) - offsetof(Listeners, new_xdg_surface));
    auto* surface = static_cast<wlr_xdg_surface*>(data);
    std::fprintf(stderr, "new xdg surface: role=%u\n", static_cast<unsigned>(surface->role));
    if (surface->role == WLR_XDG_SURFACE_ROLE_TOPLEVEL) {
        listeners->owner->addView(surface);
    }
}

void WlrootsCompositor::handleViewDestroy(wl_listener* listener, void*) {
    auto* view = reinterpret_cast<View*>(
        reinterpret_cast<char*>(listener) - offsetof(View, destroy));
    wl_list_remove(&view->destroy.link);
    view->owner->removeView(view);
}

bool WlrootsCompositor::initializeOutput(wlr_output* output) {
    if (!wlr_output_init_render(output, allocator_, renderer_)) {
        std::fprintf(stderr, "failed to initialize output rendering\n");
        return false;
    }

    wlr_output_state state;
    wlr_output_state_init(&state);
    wlr_output_state_set_enabled(&state, true);

    wlr_output_mode* mode = wlr_output_preferred_mode(output);
    if (mode != nullptr) {
        wlr_output_state_set_mode(&state, mode);
    }

    if (!wlr_output_commit_state(output, &state)) {
        std::fprintf(stderr, "failed to commit output state\n");
        wlr_output_state_finish(&state);
        return false;
    }
    wlr_output_state_finish(&state);

    auto output_state = std::make_unique<OutputState>();
    output_state->output = output;
    output_state->owner = this;

    output_state->output_frame.notify = WlrootsCompositor::handleOutputFrame;
    wl_signal_add(&output->events.frame, &output_state->output_frame);

    output_state->output_destroy.notify = WlrootsCompositor::handleOutputDestroy;
    wl_signal_add(&output->events.destroy, &output_state->output_destroy);

    std::fprintf(stderr, "new output: %s\n", output->name);
    wlr_output_schedule_frame(output);
    outputs_.push_back(std::move(output_state));
    return true;
}

void WlrootsCompositor::removeOutput(OutputState* output) {
    for (auto it = outputs_.begin(); it != outputs_.end(); ++it) {
        if (it->get() == output) {
            wl_list_remove(&output->output_frame.link);
            wl_list_remove(&output->output_destroy.link);
            outputs_.erase(it);
            return;
        }
    }
}

void WlrootsCompositor::addView(wlr_xdg_surface* surface) {
    auto view = std::make_unique<View>();
    view->surface = surface;
    view->owner = this;
    view->destroy.notify = WlrootsCompositor::handleViewDestroy;
    wl_signal_add(&surface->events.destroy, &view->destroy);
    std::fprintf(stderr, "registered view, total=%zu\n", views_.size() + 1);
    views_.push_back(std::move(view));
}

void WlrootsCompositor::removeView(View* view) {
    for (auto it = views_.begin(); it != views_.end(); ++it) {
        if (it->get() == view) {
            views_.erase(it);
            return;
        }
    }
}

} // namespace sagami::compositor
