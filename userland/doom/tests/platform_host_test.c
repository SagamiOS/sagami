/* Host tests for the pure platform logic: input state machine,
 * SFX mixer, MUS synth. Built by run-host-test.sh with the host
 * libc; no SagamiOS syscall and no doomgeneric code involved. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input_sagami.h"
#include "mixer_sagami.h"
#include "mus_sagami.h"

static int fails = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            fails++;                                                    \
        }                                                               \
    } while (0)

static struct sagami_input_event key_event(int code, int value) {
    struct sagami_input_event event;
    memset(&event, 0, sizeof(event));
    event.type = 1;
    event.code = code;
    event.value = value;
    return event;
}

static void test_input(void) {
    struct sagami_input_state state;
    sagami_input_init(&state);
    int pressed;
    unsigned char key;

    /* Real press/release: no synthetic release afterwards. */
    struct sagami_input_event event = key_event(3, 1); /* Up */
    sagami_input_handle(&state, &event, 1000);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 1);
    CHECK(pressed == 1 && key == 0xad);
    event = key_event(3, 0);
    sagami_input_handle(&state, &event, 1100);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 1);
    CHECK(pressed == 0 && key == 0xad);
    sagami_input_poll_synthetic(&state, 5000);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 0);

    /* Press-only kernel: synthetic release after 180 ms, and a
     * repeat refreshes the deadline without a second press. */
    event = key_event(11, 1); /* A */
    sagami_input_handle(&state, &event, 1000);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 1);
    CHECK(pressed == 1 && key == 'a');
    event = key_event(11, 2); /* repeat */
    sagami_input_handle(&state, &event, 1150);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 0);
    sagami_input_poll_synthetic(&state, 1200);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 0);
    sagami_input_poll_synthetic(&state, 1400);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 1);
    CHECK(pressed == 0 && key == 'a');

    /* Once a key has a real release, synthesis stops for that key
     * even if a later press is never released. */
    event = key_event(3, 1);
    sagami_input_handle(&state, &event, 2000);
    sagami_input_next_key(&state, &pressed, &key);
    sagami_input_poll_synthetic(&state, 9000);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 0);

    /* Left+right Shift share one DOOM key, reference counted. */
    event = key_event(106, 1);
    sagami_input_handle(&state, &event, 1000);
    event = key_event(107, 1);
    sagami_input_handle(&state, &event, 1000);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 1);
    CHECK(pressed == 1 && key == (0x80 + 0x36));
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 0);
    event = key_event(106, 0);
    sagami_input_handle(&state, &event, 1100);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 0);
    event = key_event(107, 0);
    sagami_input_handle(&state, &event, 1200);
    CHECK(sagami_input_next_key(&state, &pressed, &key) == 1);
    CHECK(pressed == 0);

    /* Translation spot checks. */
    CHECK(sagami_input_translate(112) == (0x80 + 0x3b)); /* F1 */
    CHECK(sagami_input_translate(105) == 9);             /* Tab */
    CHECK(sagami_input_translate(84) == '1');            /* '!' */
    CHECK(sagami_input_translate(101) == 0xa0);          /* '<' strafe */
    CHECK(sagami_input_translate(1) == 0);               /* CtrlQ */
    CHECK(sagami_input_translate(999) == 0);

    /* Pointer accumulation and wheel. */
    struct sagami_input_event mouse;
    memset(&mouse, 0, sizeof(mouse));
    mouse.type = 2;
    mouse.dx = 5;
    mouse.dy = -3;
    mouse.buttons = 1;
    sagami_input_handle(&state, &mouse, 1000);
    mouse.dx = 2;
    mouse.dy = 1;
    mouse.value = 2; /* wheel steps */
    sagami_input_handle(&state, &mouse, 1000);
    uint32_t buttons;
    int32_t dx, dy, wheel;
    CHECK(sagami_input_take_mouse(&state, &buttons, &dx, &dy, &wheel) == 1);
    CHECK(buttons == 1 && dx == 7 && dy == -2 && wheel == 2);
    CHECK(sagami_input_take_mouse(&state, &buttons, &dx, &dy, &wheel) == 0);
}

static void test_mixer(void) {
    struct sagami_mixer mixer;
    sagami_mixer_init(&mixer);
    static unsigned char loud[11025];
    memset(loud, 255, sizeof(loud));
    static int32_t accum[480 * 2];

    /* Centre pan: both sides equal and positive. */
    memset(accum, 0, sizeof(accum));
    CHECK(sagami_mixer_start(&mixer, 0, loud, sizeof(loud), 11025,
                             127, 128) == 0);
    sagami_mixer_render(&mixer, accum, 480, 48000);
    CHECK(accum[0] > 0 && accum[0] == accum[1]);
    CHECK(sagami_mixer_is_playing(&mixer, 0) == 1);

    /* Full left: right side silent. */
    memset(accum, 0, sizeof(accum));
    sagami_mixer_update_params(&mixer, 0, 127, 0);
    sagami_mixer_render(&mixer, accum, 480, 48000);
    CHECK(accum[0] > 0 && accum[1] == 0);

    /* Short sample deactivates itself; bad channel rejected. */
    static const unsigned char tiny[4] = {255, 255, 255, 255};
    CHECK(sagami_mixer_start(&mixer, 1, tiny, sizeof(tiny), 48000,
                             127, 128) == 0);
    memset(accum, 0, sizeof(accum));
    sagami_mixer_render(&mixer, accum, 480, 48000);
    CHECK(sagami_mixer_is_playing(&mixer, 1) == 0);
    CHECK(sagami_mixer_start(&mixer, 99, tiny, sizeof(tiny), 48000,
                             127, 128) == -1);
    sagami_mixer_stop(&mixer, 0);
    CHECK(sagami_mixer_any_playing(&mixer) == 0);
}

static void test_mus(void) {
    /* One square-lead note A4 for 0.5 s, then release, then end. */
    static const unsigned char song[] = {
        'M', 'U', 'S', 0x1a,
        13, 0,       /* score length */
        18, 0,       /* score start */
        1, 0,        /* primary channels */
        0, 0,        /* secondary channels */
        1, 0,        /* instrument count */
        0, 0,        /* dummy */
        80, 0,       /* instrument list: synth lead */
        0x40, 0, 80,             /* program change ch0 -> 80 */
        0x90, 0xc5, 127, 70,     /* note on 69, velocity, delay 70 */
        0x80, 69, 70,            /* note off 69, delay 70 */
        0x60,                    /* score end */
    };
    struct sagami_mus mus;
    sagami_mus_init(&mus);
    CHECK(sagami_mus_load(&mus, song, sizeof(song)) == 0);
    CHECK(sagami_mus_load(&mus, (const unsigned char*)"NOPE....",
                          8) == -1);
    CHECK(sagami_mus_load(&mus, song, sizeof(song)) == 0);
    sagami_mus_play(&mus, 0);
    CHECK(sagami_mus_is_playing(&mus) == 1);

    static int32_t accum[48000 * 2];
    memset(accum, 0, sizeof(accum));
    sagami_mus_render(&mus, accum, 48000, 48000);
    long energy = 0;
    for (int i = 0; i < 24000 * 2; ++i) {
        energy += labs(accum[i]);
    }
    CHECK(energy > 0);
    /* After release + tail the last 100 ms are silent and the
     * non-looping score has ended. */
    long tail = 0;
    for (int i = 47000 * 2; i < 48000 * 2; ++i) {
        tail += labs(accum[i]);
    }
    CHECK(tail == 0);
    CHECK(sagami_mus_is_playing(&mus) == 0);

    /* Looping restarts instead of ending. */
    sagami_mus_play(&mus, 1);
    memset(accum, 0, sizeof(accum));
    sagami_mus_render(&mus, accum, 48000, 48000);
    CHECK(sagami_mus_is_playing(&mus) == 1);
    sagami_mus_stop(&mus);
    CHECK(sagami_mus_is_playing(&mus) == 0);
}

int main(void) {
    test_input();
    test_mixer();
    test_mus();
    printf(fails ? "PLATFORM FAILURES: %d\n" : "PLATFORM ALL OK\n", fails);
    return fails ? 1 : 0;
}
