#pragma once

#include <memory>
#include <string>
#include <vector>

struct wl_display;
struct wl_listener;
struct wlr_allocator;
struct wlr_backend;
struct wlr_compositor;
struct wlr_output;
struct wlr_renderer;
struct wlr_seat;
struct wlr_shm;
struct wlr_subcompositor;
struct wlr_xdg_shell;
struct wlr_xdg_surface;

namespace sagami::compositor {

class WlrootsCompositor {
public:
    WlrootsCompositor();
    ~WlrootsCompositor();

    WlrootsCompositor(const WlrootsCompositor&) = delete;
    WlrootsCompositor& operator=(const WlrootsCompositor&) = delete;

    bool initialize();
    int run();

private:
    struct Listeners;
    struct OutputState;
    struct View;

    static void handleNewOutput(struct wl_listener* listener, void* data);
    static void handleOutputFrame(struct wl_listener* listener, void* data);
    static void handleOutputDestroy(struct wl_listener* listener, void* data);
    static void handleNewXdgSurface(struct wl_listener* listener, void* data);
    static void handleViewDestroy(struct wl_listener* listener, void* data);

    bool initializeOutput(wlr_output* output);
    void removeOutput(OutputState* output);
    void addView(wlr_xdg_surface* surface);
    void removeView(View* view);

    wl_display* display_ = nullptr;
    wlr_backend* backend_ = nullptr;
    wlr_renderer* renderer_ = nullptr;
    wlr_allocator* allocator_ = nullptr;
    wlr_compositor* compositor_ = nullptr;
    wlr_shm* shm_ = nullptr;
    wlr_subcompositor* subcompositor_ = nullptr;
    wlr_seat* seat_ = nullptr;
    wlr_xdg_shell* xdg_shell_ = nullptr;
    std::string socket_name_;
    std::unique_ptr<Listeners> listeners_;
    std::vector<std::unique_ptr<OutputState>> outputs_;
    std::vector<std::unique_ptr<View>> views_;
};

} // namespace sagami::compositor
