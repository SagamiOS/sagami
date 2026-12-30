#pragma once
/* Input translation for the SagamiOS DOOM port.
 *
 * Pure logic, no syscalls: the platform layer reads 24-byte records
 * from /dev/input/event0 and feeds them here; host tests drive the
 * same state machine directly.
 *
 * Kernel record (kernel/include/sagami/kernel/InputDevice.hpp):
 *   { u32 type (1=key, 2=pointer); i32 code; i32 value;
 *     i32 dx; i32 dy; u32 buttons; }
 * Key codes are Ps2Keyboard Key enum ordinals. value is 1 for a
 * press today; 0 (release) and 2 (typematic repeat) are handled the
 * moment the kernel reports them. Until then a release is
 * synthesised 180 ms after the last press/repeat of a key, per key:
 * once a key has produced a real release, synthesis stops for that
 * key only, so a kernel that reports releases for some keys cannot
 * leave the others stuck, and vice versa.
 *
 * Pointer records carry dx/dy (dy positive = mouse moved down,
 * screen coordinates) and a button bitfield (1=left, 2=right,
 * 4=middle). value is unused by the kernel today; if it ever
 * carries the wheel delta, it is accumulated as wheel steps.
 */
#include <stdint.h>

struct sagami_input_event {
    uint32_t type;
    int32_t code;
    int32_t value;
    int32_t dx;
    int32_t dy;
    uint32_t buttons;
};

#define SAGAMI_INPUT_KEY_QUEUE 64
#define SAGAMI_INPUT_SYNTHETIC_RELEASE_MS 180u

struct sagami_input_state {
    struct {
        int pressed;
        unsigned char key;
    } queue[SAGAMI_INPUT_KEY_QUEUE];
    int queue_head;
    int queue_tail;
    /* Per kernel code (0..255) and per DOOM key (0..255). Several
     * codes can map to one DOOM key (left/right Shift, 'a'/'A',
     * ','/'<'), so the DOOM key is reference counted. */
    unsigned char code_down[256];
    unsigned char doom_ref[256];
    unsigned char real_release_seen[256];
    uint32_t last_activity_ms[256];
    /* Accumulated pointer motion since the last take. */
    int32_t mouse_dx;
    int32_t mouse_dy;
    int32_t mouse_wheel;
    uint32_t mouse_buttons;
    int mouse_pending;
};

void sagami_input_init(struct sagami_input_state* state);

/* DOOM key for a kernel code, or 0 when unmapped. */
unsigned char sagami_input_translate(int32_t code);

/* Feed one kernel record. now_ms is a monotonic millisecond clock. */
void sagami_input_handle(struct sagami_input_state* state,
                         const struct sagami_input_event* event,
                         uint32_t now_ms);

/* Emit synthetic releases for keys held past the timeout without a
 * real release. Call once per poll. */
void sagami_input_poll_synthetic(struct sagami_input_state* state,
                                 uint32_t now_ms);

/* Pop one queued key transition. Returns 1 when one was available. */
int sagami_input_next_key(struct sagami_input_state* state, int* pressed,
                          unsigned char* key);

/* Take accumulated pointer motion/buttons. Returns 1 when there was
 * movement, a button change, or wheel steps since the last take.
 * dy keeps kernel sign (positive = down); callers feeding DOOM
 * negate it. */
/* Queue a synthetic key transition (used for wheel steps). */
void sagami_input_inject_key(struct sagami_input_state* state, int pressed,
                             unsigned char key);

int sagami_input_take_mouse(struct sagami_input_state* state,
                            uint32_t* buttons, int32_t* dx, int32_t* dy,
                            int32_t* wheel);
