#include <string.h>

#include "mixer_sagami.h"

/* Per-channel gain: a full-scale sample at full volume contributes
 * about 128 * 48 = 6144, so several simultaneous sounds sum without
 * constant clipping; the final clamp handles the rest. */
#define CHANNEL_GAIN 48

void sagami_mixer_init(struct sagami_mixer* mixer) {
    memset(mixer, 0, sizeof(*mixer));
}

static struct sagami_mixer_channel* channel_at(struct sagami_mixer* mixer,
                                               int channel) {
    if (channel < 0 || channel >= SAGAMI_MIXER_CHANNELS) {
        return NULL;
    }
    return &mixer->channels[channel];
}

int sagami_mixer_start(struct sagami_mixer* mixer, int channel,
                       const unsigned char* data, uint32_t length,
                       uint32_t rate, int volume, int separation) {
    struct sagami_mixer_channel* chan = channel_at(mixer, channel);
    if (!chan || !data || length == 0 || rate == 0) {
        return -1;
    }
    chan->data = data;
    chan->length = length;
    chan->rate = rate;
    chan->position = 0;
    chan->volume = volume;
    chan->separation = separation;
    chan->active = 1;
    return 0;
}

void sagami_mixer_stop(struct sagami_mixer* mixer, int channel) {
    struct sagami_mixer_channel* chan = channel_at(mixer, channel);
    if (chan) {
        chan->active = 0;
    }
}

void sagami_mixer_update_params(struct sagami_mixer* mixer, int channel,
                                int volume, int separation) {
    struct sagami_mixer_channel* chan = channel_at(mixer, channel);
    if (chan) {
        chan->volume = volume;
        chan->separation = separation;
    }
}

int sagami_mixer_is_playing(const struct sagami_mixer* mixer, int channel) {
    if (channel < 0 || channel >= SAGAMI_MIXER_CHANNELS) {
        return 0;
    }
    return mixer->channels[channel].active;
}

int sagami_mixer_any_playing(const struct sagami_mixer* mixer) {
    for (int i = 0; i < SAGAMI_MIXER_CHANNELS; ++i) {
        if (mixer->channels[i].active) {
            return 1;
        }
    }
    return 0;
}

static int clamp127(int value) {
    return value < 0 ? 0 : value > 127 ? 127 : value;
}

void sagami_mixer_render(struct sagami_mixer* mixer, int32_t* accum,
                         uint32_t frames, uint32_t output_rate) {
    for (int c = 0; c < SAGAMI_MIXER_CHANNELS; ++c) {
        struct sagami_mixer_channel* chan = &mixer->channels[c];
        if (!chan->active) {
            continue;
        }
        int volume = clamp127(chan->volume);
        int separation = chan->separation < 0 ? 0
                         : chan->separation > 255 ? 255
                                                  : chan->separation;
        /* Constant-power-ish pan: centre keeps both sides at 1.0,
         * extremes silence the opposite side. */
        double left_gain = separation <= 128
                               ? 1.0
                               : (255 - separation) / 127.0;
        double right_gain = separation >= 128
                                ? 1.0
                                : separation / 128.0;
        double gain = CHANNEL_GAIN * (volume / 127.0);
        double step = (double)chan->rate / (double)output_rate;
        for (uint32_t frame = 0; frame < frames; ++frame) {
            uint32_t index = (uint32_t)chan->position;
            if (index >= chan->length) {
                chan->active = 0;
                break;
            }
            double fraction = chan->position - (double)index;
            int sample0 = (int)chan->data[index] - 128;
            int sample1 = index + 1 < chan->length
                              ? (int)chan->data[index + 1] - 128
                              : sample0;
            double sample = sample0 + (sample1 - sample0) * fraction;
            accum[frame * 2] += (int32_t)(sample * gain * left_gain);
            accum[frame * 2 + 1] += (int32_t)(sample * gain * right_gain);
            chan->position += step;
        }
        if (chan->position >= (double)chan->length) {
            chan->active = 0;
        }
    }
}
