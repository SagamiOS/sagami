/* Sound and music modules for doomgeneric on SagamiOS.
 *
 * Provides DG_sound_module (SFX) and DG_music_module (MUS) so the
 * build can define FEATURE_SOUND without modifying upstream
 * sources. Both feed one output path: a 48 kHz s16 stereo stream
 * written to /dev/dsp in chunks of at most 4096 bytes (the syscall
 * cap). The kernel ring is 16 KiB (~85 ms); sagami_poll() on the
 * dsp fd reports writable bytes, which paces generation so we never
 * run ahead of the hardware. When nothing is playing we write
 * nothing and let the ring drain.
 *
 * SFX mixing lives in mixer_sagami.c, MUS synthesis in
 * mus_sagami.c; this file is only the adapter to doomgeneric's
 * module interface, the WAD, and the dsp device. If /dev/dsp cannot
 * be opened, Init reports failure and DOOM runs silent, as before.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "doomtype.h"
#include "i_sound.h"
#include "mixer_sagami.h"
#include "mus_sagami.h"
#include "sagami_libc.h"
#include "sagami_syscalls.h"
#include "w_wad.h"
#include "z_zone.h"

#define OUTPUT_RATE 48000u
#define PUMP_CHUNK_FRAMES 1024u
#define MAX_PUMP_FRAMES 4800u /* 100 ms catch-up cap */

static int g_dsp_fd = -1;
static struct sagami_mixer g_mixer;
static struct sagami_mus g_mus;
static uint32_t g_last_pump_ms = 0;
static int g_use_sfx_prefix = 1;

static int open_dsp(void) {
    if (g_dsp_fd >= 0) {
        return 1;
    }
    g_dsp_fd = sagami_open("/dev/dsp", 1 /* O_WRONLY */);
    if (g_dsp_fd < 0) {
        printf("doom: could not open /dev/dsp, running silent\n");
        return 0;
    }
    sagami_mixer_init(&g_mixer);
    sagami_mus_init(&g_mus);
    g_last_pump_ms = sagami_platform_ticks_ms();
    printf("doom: sound on /dev/dsp (s16 stereo %u Hz)\n", OUTPUT_RATE);
    return 1;
}

/* Generate and write the audio that is due. Called from the sound
 * module's Update and the music module's Poll, whichever DOOM
 * drives; the elapsed-time accounting makes double calls harmless. */
static void pump_audio(void) {
    if (g_dsp_fd < 0) {
        return;
    }
    uint32_t now = sagami_platform_ticks_ms();
    uint32_t elapsed_ms = now - g_last_pump_ms;
    g_last_pump_ms = now;
    if (!sagami_mixer_any_playing(&g_mixer) &&
        !sagami_mus_is_playing(&g_mus)) {
        return; /* silence: write nothing, ring drains on its own */
    }
    uint32_t frames = elapsed_ms * (OUTPUT_RATE / 1000u);
    if (frames == 0) {
        frames = OUTPUT_RATE / 1000u; /* keep at least 1 ms flowing */
    }
    if (frames > MAX_PUMP_FRAMES) {
        frames = MAX_PUMP_FRAMES;
    }
    int writable = sagami_poll(g_dsp_fd);
    if (writable <= 0) {
        return; /* ring full; drop this slice instead of bursting */
    }
    if (frames > (uint32_t)writable / 4u) {
        frames = (uint32_t)writable / 4u;
    }
    static int32_t accum[PUMP_CHUNK_FRAMES * 2];
    static int16_t output[PUMP_CHUNK_FRAMES * 2];
    while (frames > 0) {
        uint32_t chunk = frames > PUMP_CHUNK_FRAMES ? PUMP_CHUNK_FRAMES
                                                    : frames;
        memset(accum, 0, chunk * 2 * sizeof(int32_t));
        sagami_mixer_render(&g_mixer, accum, chunk, OUTPUT_RATE);
        sagami_mus_render(&g_mus, accum, chunk, OUTPUT_RATE);
        for (uint32_t i = 0; i < chunk * 2; ++i) {
            int32_t sample = accum[i];
            output[i] = (int16_t)(sample > 32767 ? 32767
                                  : sample < -32768 ? -32768
                                                    : sample);
        }
        const char* bytes = (const char*)output;
        size_t remaining = chunk * 4;
        while (remaining > 0) {
            int want = remaining > 4096 ? 4096 : (int)remaining;
            int written = sagami_write(g_dsp_fd, bytes, want);
            if (written <= 0) {
                return;
            }
            bytes += written;
            remaining -= (size_t)written;
        }
        frames -= chunk;
    }
}

/* Entry point for the platform layer's sleep/frame pacing. */
void sagami_sound_pump(void) { pump_audio(); }

/* ------------------------------------------------------------------ */
/* SFX module                                                          */
/* ------------------------------------------------------------------ */

static boolean sfx_init(boolean use_sfx_prefix) {
    g_use_sfx_prefix = use_sfx_prefix;
    return open_dsp() ? true : false;
}

static void sfx_shutdown(void) {
    if (g_dsp_fd >= 0) {
        sagami_close(g_dsp_fd);
        g_dsp_fd = -1;
    }
}

static int sfx_get_lump_num(sfxinfo_t* sfxinfo) {
    char name[16];
    if (g_use_sfx_prefix) {
        snprintf(name, sizeof(name), "DS%s", sfxinfo->name);
        int lump = W_CheckNumForName(name);
        if (lump >= 0) {
            return lump;
        }
    }
    return W_CheckNumForName(sfxinfo->name);
}

/* DMX sound lump: u16 format (3), u16 sample rate, u32 length,
 * then unsigned 8-bit samples with 16 padding samples at each end. */
static int parse_sfx_lump(int lump, const unsigned char** data,
                          uint32_t* length, uint32_t* rate) {
    int lump_length = W_LumpLength((unsigned int)lump);
    const unsigned char* lump_data = W_CacheLumpNum(lump, PU_SOUND);
    if (!lump_data || lump_length <= 0) {
        return -1;
    }
    if (lump_length > 8) {
        unsigned int format = lump_data[0] | (lump_data[1] << 8);
        unsigned int sample_rate = lump_data[2] | (lump_data[3] << 8);
        uint32_t sample_length = (uint32_t)lump_data[4] |
                                 ((uint32_t)lump_data[5] << 8) |
                                 ((uint32_t)lump_data[6] << 16) |
                                 ((uint32_t)lump_data[7] << 24);
        if (format == 3 && sample_rate > 0 && sample_length > 0) {
            if (sample_length > (uint32_t)lump_length - 8) {
                sample_length = (uint32_t)lump_length - 8;
            }
            const unsigned char* samples = lump_data + 8;
            if (sample_length > 32) {
                samples += 16;
                sample_length -= 32;
            }
            *data = samples;
            *length = sample_length;
            *rate = sample_rate;
            return 0;
        }
    }
    /* Not a DMX lump: play it raw at the classic rate rather than
     * dropping the sound entirely. */
    *data = lump_data;
    *length = (uint32_t)lump_length;
    *rate = 11025;
    return 0;
}

static int sfx_start(sfxinfo_t* sfxinfo, int channel, int vol, int sep) {
    if (g_dsp_fd < 0 || channel < 0 ||
        channel >= SAGAMI_MIXER_CHANNELS) {
        return -1;
    }
    const unsigned char* data;
    uint32_t length;
    uint32_t rate;
    if (parse_sfx_lump(sfxinfo->lumpnum, &data, &length, &rate) != 0) {
        return -1;
    }
    if (sagami_mixer_start(&g_mixer, channel, data, length, rate, vol,
                           sep) != 0) {
        return -1;
    }
    return channel;
}

static void sfx_stop(int channel) { sagami_mixer_stop(&g_mixer, channel); }

static boolean sfx_is_playing(int channel) {
    return sagami_mixer_is_playing(&g_mixer, channel) ? true : false;
}

static void sfx_update(void) { pump_audio(); }

static void sfx_update_params(int channel, int vol, int sep) {
    sagami_mixer_update_params(&g_mixer, channel, vol, sep);
}

static void sfx_cache_sounds(sfxinfo_t* sounds, int num_sounds) {
    for (int i = 0; i < num_sounds; ++i) {
        int lump = sfx_get_lump_num(&sounds[i]);
        if (lump >= 0) {
            sounds[i].lumpnum = lump;
            W_CacheLumpNum(lump, PU_STATIC);
        }
    }
}

static snddevice_t sfx_devices[] = {
    SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER,
    SNDDEVICE_SOUNDCANVAS, SNDDEVICE_GENMIDI, SNDDEVICE_AWE32,
};

sound_module_t DG_sound_module = {
    sfx_devices,
    (int)(sizeof(sfx_devices) / sizeof(sfx_devices[0])),
    sfx_init,
    sfx_shutdown,
    sfx_get_lump_num,
    sfx_update,
    sfx_update_params,
    sfx_start,
    sfx_stop,
    sfx_is_playing,
    sfx_cache_sounds,
};

/* ------------------------------------------------------------------ */
/* Music module (MUS synth, see mus_sagami.c)                          */
/* ------------------------------------------------------------------ */

struct song {
    unsigned char* data;
    uint32_t length;
};

static struct song* g_current_song = NULL;

static boolean music_init(void) { return open_dsp() ? true : false; }

static void music_shutdown(void) {
    sagami_mus_stop(&g_mus);
    g_current_song = NULL;
}

static void music_set_volume(int volume) {
    sagami_mus_set_volume(&g_mus, volume);
}

static void music_pause(void) { sagami_mus_pause(&g_mus, 1); }
static void music_resume(void) { sagami_mus_pause(&g_mus, 0); }

static void* music_register_song(void* data, int len) {
    if (!data || len <= 0) {
        return NULL;
    }
    struct song* song = malloc(sizeof(*song));
    if (!song) {
        return NULL;
    }
    song->data = malloc((size_t)len);
    if (!song->data) {
        free(song);
        return NULL;
    }
    memcpy(song->data, data, (size_t)len);
    song->length = (uint32_t)len;
    /* Validate now so a non-MUS lump fails at registration, not
     * silently at play time. */
    struct sagami_mus probe;
    sagami_mus_init(&probe);
    if (sagami_mus_load(&probe, song->data, song->length) != 0) {
        printf("doom: music lump is not MUS data, music unavailable "
               "for this track\n");
        free(song->data);
        free(song);
        return NULL;
    }
    return song;
}

static void music_unregister_song(void* handle) {
    struct song* song = handle;
    if (!song) {
        return;
    }
    if (song == g_current_song) {
        sagami_mus_stop(&g_mus);
        g_current_song = NULL;
    }
    free(song->data);
    free(song);
}

static void music_play_song(void* handle, boolean looping) {
    struct song* song = handle;
    if (!song || g_dsp_fd < 0) {
        return;
    }
    int volume = g_mus.master_volume;
    if (sagami_mus_load(&g_mus, song->data, song->length) != 0) {
        return;
    }
    sagami_mus_set_volume(&g_mus, volume);
    g_current_song = song;
    sagami_mus_play(&g_mus, looping);
    g_last_pump_ms = sagami_platform_ticks_ms();
}

static void music_stop_song(void) {
    sagami_mus_stop(&g_mus);
    g_current_song = NULL;
}

static boolean music_is_playing(void) {
    return sagami_mus_is_playing(&g_mus) ? true : false;
}

static void music_poll(void) { pump_audio(); }

static snddevice_t music_devices[] = {
    SNDDEVICE_SB, SNDDEVICE_PAS, SNDDEVICE_GUS, SNDDEVICE_WAVEBLASTER,
    SNDDEVICE_SOUNDCANVAS, SNDDEVICE_GENMIDI, SNDDEVICE_AWE32,
    SNDDEVICE_ADLIB,
};

music_module_t DG_music_module = {
    music_devices,
    (int)(sizeof(music_devices) / sizeof(music_devices[0])),
    music_init,
    music_shutdown,
    music_set_volume,
    music_pause,
    music_resume,
    music_register_song,
    music_unregister_song,
    music_play_song,
    music_stop_song,
    music_is_playing,
    music_poll,
};

/* Referenced by i_sound.c under FEATURE_SOUND; there is no Timidity
 * here, the MUS synth above replaces it. */
void I_InitTimidityConfig(void) {}

/* Config variables i_sound.c binds under FEATURE_SOUND. There is
 * no libsamplerate here; the mixer resamples linearly. */
int use_libsamplerate = 0;
float libsamplerate_scale = 0.65f;
