#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct sagami_wlroots_display_mode {
    uint32_t width;
    uint32_t height;
    uint32_t pitch;
    uint32_t bpp;
    uint32_t framebuffer_size;
};

struct sagami_wlroots_input_event {
    uint32_t type;
    int32_t code;
    int32_t value;
    int32_t dx;
    int32_t dy;
    uint32_t buttons;
};

struct sagami_wlroots_backend;

struct sagami_wlroots_backend* sagami_wlroots_backend_create(void);
void sagami_wlroots_backend_destroy(struct sagami_wlroots_backend* backend);
int sagami_wlroots_backend_open(struct sagami_wlroots_backend* backend);
int sagami_wlroots_backend_read_mode(struct sagami_wlroots_backend* backend, struct sagami_wlroots_display_mode* mode);
void* sagami_wlroots_backend_mmap_framebuffer(struct sagami_wlroots_backend* backend);
int sagami_wlroots_backend_page_flip(struct sagami_wlroots_backend* backend);
int sagami_wlroots_backend_poll_display(struct sagami_wlroots_backend* backend);
int sagami_wlroots_backend_read_input(struct sagami_wlroots_backend* backend, struct sagami_wlroots_input_event* event);

#ifdef __cplusplus
}
#endif
