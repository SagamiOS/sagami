#pragma once
/* Small SFX mixer for the SagamiOS DOOM port.
 *
 * Pure logic, no syscalls and no WAD access: the sound adapter hands
 * it unsigned 8-bit mono samples (the DMX lump payload) and it
 * resamples/mixes them into a stereo int32 accumulator at the
 * output rate. Host tests drive it directly. Clamping to int16 is
 * the caller's job, after music has been added too.
 */
#include <stdint.h>

#define SAGAMI_MIXER_CHANNELS 16

struct sagami_mixer_channel {
    const unsigned char* data; /* unsigned 8-bit, 128 = silence */
    uint32_t length;
    uint32_t rate;   /* source sample rate, Hz */
    double position; /* source sample position */
    int volume;      /* 0..127 */
    int separation;  /* 0 = full left, 128 = centre, 255 = full right */
    int active;
};

struct sagami_mixer {
    struct sagami_mixer_channel channels[SAGAMI_MIXER_CHANNELS];
};

void sagami_mixer_init(struct sagami_mixer* mixer);

/* Start (or restart) a channel. Returns 0, or -1 for a bad channel
 * or empty sample. */
int sagami_mixer_start(struct sagami_mixer* mixer, int channel,
                       const unsigned char* data, uint32_t length,
                       uint32_t rate, int volume, int separation);
void sagami_mixer_stop(struct sagami_mixer* mixer, int channel);
void sagami_mixer_update_params(struct sagami_mixer* mixer, int channel,
                                int volume, int separation);
int sagami_mixer_is_playing(const struct sagami_mixer* mixer, int channel);
int sagami_mixer_any_playing(const struct sagami_mixer* mixer);

/* Add `frames` stereo frames into accum (interleaved L/R, caller
 * zeroes it). Channels that run out deactivate themselves. */
void sagami_mixer_render(struct sagami_mixer* mixer, int32_t* accum,
                         uint32_t frames, uint32_t output_rate);
