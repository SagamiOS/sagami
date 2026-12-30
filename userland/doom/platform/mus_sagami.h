#pragma once
/* MUS music player for the SagamiOS DOOM port.
 *
 * Pure logic, no syscalls and no WAD access. Parses the MUS score
 * format DOOM music lumps use and synthesises it with simple
 * oscillator voices (square/triangle/saw/noise chosen by instrument
 * family, noise bursts for the percussion channel). This is a
 * deliberately small synth, not an OPL emulation: melodies, rhythm,
 * volume, pan, pitch bend and sustain are honoured, timbre is
 * approximate. Output is added into a stereo int32 accumulator like
 * the SFX mixer; clamping is the caller's job.
 */
#include <stdint.h>

#define SAGAMI_MUS_CHANNELS 16
#define SAGAMI_MUS_VOICES 32

struct sagami_mus_channel {
    int program;
    int volume;     /* controller 3, 0..127 */
    int pan;        /* controller 4, 0..127, 64 = centre */
    int expression; /* controller 5, 0..127 */
    int sustain;    /* controller 8 pedal down */
    int bend;       /* pitch wheel 0..255, 128 = centre */
    int velocity;   /* last note velocity on this channel */
};

struct sagami_mus_voice {
    int active;
    int channel;
    int note;
    int waveform; /* 0 square, 1 triangle, 2 saw, 3 noise, 4 sine */
    double phase;
    double frequency;
    double amplitude; /* velocity-scaled peak */
    double envelope;
    int stage; /* 0 attack, 1 decay/sustain, 2 release */
    double decay_rate;   /* per-sample envelope multiplier in stage 1 */
    double sustain_level;
    int released;        /* note-off seen (may wait for pedal) */
    uint32_t noise_state;
};

struct sagami_mus {
    const unsigned char* data;
    uint32_t length;
    uint32_t score_start;
    uint32_t position;
    int loaded;
    int playing;
    int paused;
    int looping;
    int master_volume; /* 0..127 */
    double samples_until_event;
    struct sagami_mus_channel channels[SAGAMI_MUS_CHANNELS];
    struct sagami_mus_voice voices[SAGAMI_MUS_VOICES];
};

void sagami_mus_init(struct sagami_mus* mus);

/* Validate and adopt a MUS lump (borrowed pointer, must outlive
 * playback). Returns 0 on success, -1 if it is not MUS data. */
int sagami_mus_load(struct sagami_mus* mus, const unsigned char* data,
                    uint32_t length);
void sagami_mus_play(struct sagami_mus* mus, int looping);
void sagami_mus_stop(struct sagami_mus* mus);
void sagami_mus_pause(struct sagami_mus* mus, int paused);
int sagami_mus_is_playing(const struct sagami_mus* mus);
void sagami_mus_set_volume(struct sagami_mus* mus, int volume);

/* Add `frames` stereo frames into accum at output_rate. */
void sagami_mus_render(struct sagami_mus* mus, int32_t* accum,
                       uint32_t frames, uint32_t output_rate);
