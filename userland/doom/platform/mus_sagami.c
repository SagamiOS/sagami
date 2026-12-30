#include <string.h>

#include "mus_sagami.h"

/* MUS delay units run at 140 per second. */
#define MUS_TICKS_PER_SECOND 140.0
/* Peak amplitude of one voice at full velocity/volume. */
#define VOICE_GAIN 7000.0

static uint16_t read_u16le(const unsigned char* data) {
    return (uint16_t)(data[0] | (data[1] << 8));
}

void sagami_mus_init(struct sagami_mus* mus) {
    memset(mus, 0, sizeof(*mus));
    mus->master_volume = 127;
    for (int i = 0; i < SAGAMI_MUS_CHANNELS; ++i) {
        mus->channels[i].volume = 127;
        mus->channels[i].pan = 64;
        mus->channels[i].expression = 127;
        mus->channels[i].bend = 128;
        mus->channels[i].velocity = 127;
    }
}

int sagami_mus_load(struct sagami_mus* mus, const unsigned char* data,
                    uint32_t length) {
    if (!data || length < 16 || memcmp(data, "MUS\x1a", 4) != 0) {
        return -1;
    }
    uint32_t score_start = read_u16le(data + 6);
    if (score_start >= length) {
        return -1;
    }
    int master_volume = mus->master_volume;
    sagami_mus_init(mus);
    mus->master_volume = master_volume;
    mus->data = data;
    mus->length = length;
    mus->score_start = score_start;
    mus->position = score_start;
    mus->loaded = 1;
    return 0;
}

static void all_voices_off(struct sagami_mus* mus, int immediate) {
    for (int i = 0; i < SAGAMI_MUS_VOICES; ++i) {
        if (!mus->voices[i].active) {
            continue;
        }
        if (immediate) {
            mus->voices[i].active = 0;
        } else {
            mus->voices[i].stage = 2;
            mus->voices[i].released = 1;
        }
    }
}

void sagami_mus_play(struct sagami_mus* mus, int looping) {
    if (!mus->loaded) {
        return;
    }
    all_voices_off(mus, 1);
    for (int i = 0; i < SAGAMI_MUS_CHANNELS; ++i) {
        mus->channels[i].volume = 127;
        mus->channels[i].pan = 64;
        mus->channels[i].expression = 127;
        mus->channels[i].sustain = 0;
        mus->channels[i].bend = 128;
        mus->channels[i].velocity = 127;
    }
    mus->position = mus->score_start;
    mus->samples_until_event = 0;
    mus->looping = looping;
    mus->paused = 0;
    mus->playing = 1;
}

void sagami_mus_stop(struct sagami_mus* mus) {
    mus->playing = 0;
    all_voices_off(mus, 1);
}

void sagami_mus_pause(struct sagami_mus* mus, int paused) {
    mus->paused = paused;
}

int sagami_mus_is_playing(const struct sagami_mus* mus) {
    return mus->playing && !mus->paused;
}

void sagami_mus_set_volume(struct sagami_mus* mus, int volume) {
    mus->master_volume = volume < 0 ? 0 : volume > 127 ? 127 : volume;
}

/* Frequency of a MIDI note, A4 = 440 Hz, via semitone ratios. */
static double note_frequency(int note) {
    static const double ratios[12] = {
        1.0, 1.0594630943592953, 1.122462048309373,
        1.189207115002721, 1.2599210498948732, 1.3348398541700344,
        1.4142135623730951, 1.4983070768766815, 1.5874010519681994,
        1.681792830507429, 1.7817974362806785, 1.8877486253633868,
    };
    int semitones = note - 69;
    int octave = semitones >= 0 ? semitones / 12 : -((-semitones + 11) / 12);
    int step = semitones - octave * 12;
    double frequency = 440.0 * ratios[step];
    while (octave > 0) {
        frequency *= 2;
        octave--;
    }
    while (octave < 0) {
        frequency /= 2;
        octave++;
    }
    return frequency;
}

/* Waveform and envelope shape by General MIDI instrument family. */
static void instrument_shape(int program, int* waveform,
                             double* sustain_level, double* decay_seconds) {
    int family = program / 8;
    switch (family) {
    case 0:  *waveform = 1; *sustain_level = 0.15; *decay_seconds = 1.2; break; /* piano */
    case 1:  *waveform = 0; *sustain_level = 0.2;  *decay_seconds = 0.8; break; /* chromatic perc. */
    case 2:  *waveform = 0; *sustain_level = 0.85; *decay_seconds = 0.3; break; /* organ */
    case 3:  *waveform = 2; *sustain_level = 0.2;  *decay_seconds = 0.9; break; /* guitar */
    case 4:  *waveform = 1; *sustain_level = 0.55; *decay_seconds = 0.6; break; /* bass */
    case 5:  *waveform = 2; *sustain_level = 0.8;  *decay_seconds = 1.5; break; /* strings */
    case 6:  *waveform = 2; *sustain_level = 0.8;  *decay_seconds = 1.2; break; /* ensemble */
    case 7:  *waveform = 2; *sustain_level = 0.75; *decay_seconds = 0.5; break; /* brass */
    case 8:  *waveform = 0; *sustain_level = 0.8;  *decay_seconds = 0.4; break; /* reed */
    case 9:  *waveform = 1; *sustain_level = 0.85; *decay_seconds = 0.4; break; /* pipe */
    case 10: *waveform = 0; *sustain_level = 0.7;  *decay_seconds = 0.6; break; /* synth lead */
    case 11: *waveform = 1; *sustain_level = 0.85; *decay_seconds = 2.0; break; /* synth pad */
    case 12: *waveform = 0; *sustain_level = 0.4;  *decay_seconds = 1.0; break; /* synth fx */
    case 13: *waveform = 1; *sustain_level = 0.3;  *decay_seconds = 0.8; break; /* ethnic */
    case 14: *waveform = 1; *sustain_level = 0.05; *decay_seconds = 0.25; break; /* percussive */
    default: *waveform = 3; *sustain_level = 0.2;  *decay_seconds = 0.6; break; /* sound effects */
    }
}

static struct sagami_mus_voice* allocate_voice(struct sagami_mus* mus) {
    struct sagami_mus_voice* quietest = NULL;
    for (int i = 0; i < SAGAMI_MUS_VOICES; ++i) {
        if (!mus->voices[i].active) {
            return &mus->voices[i];
        }
        if (!quietest ||
            mus->voices[i].envelope < quietest->envelope) {
            quietest = &mus->voices[i];
        }
    }
    return quietest; /* steal the quietest voice */
}

static void note_on(struct sagami_mus* mus, int channel, int note,
                    uint32_t output_rate) {
    struct sagami_mus_channel* chan = &mus->channels[channel];
    struct sagami_mus_voice* voice = allocate_voice(mus);
    memset(voice, 0, sizeof(*voice));
    voice->active = 1;
    voice->channel = channel;
    voice->note = note;
    voice->amplitude = VOICE_GAIN * (chan->velocity / 127.0);
    voice->noise_state = 0x1234567u + (uint32_t)(note * 2654435761u);
    if (channel == 15) {
        /* Percussion: kick is a low sine thump, the rest are noise
         * bursts whose length follows the drum type. */
        if (note == 35 || note == 36) {
            voice->waveform = 4;
            voice->frequency = 60;
            voice->sustain_level = 0;
            voice->decay_rate = 1.0 - 1.0 / (0.12 * output_rate);
        } else {
            voice->waveform = 3;
            voice->frequency = 0;
            voice->sustain_level = 0;
            double seconds = (note == 42 || note == 44) ? 0.04
                             : note == 46 ? 0.25
                                          : 0.12;
            voice->decay_rate = 1.0 - 1.0 / (seconds * output_rate);
        }
        voice->stage = 1;
        voice->envelope = 1;
        voice->released = 1; /* one-shot */
        return;
    }
    double decay_seconds;
    instrument_shape(chan->program, &voice->waveform,
                     &voice->sustain_level, &decay_seconds);
    voice->frequency = note_frequency(note);
    voice->decay_rate =
        1.0 - 1.0 / (decay_seconds * (double)output_rate);
    voice->stage = 0;
    voice->envelope = 0;
}

static void note_off(struct sagami_mus* mus, int channel, int note) {
    for (int i = 0; i < SAGAMI_MUS_VOICES; ++i) {
        struct sagami_mus_voice* voice = &mus->voices[i];
        if (voice->active && voice->channel == channel &&
            voice->note == note && !voice->released) {
            voice->released = 1;
            if (!mus->channels[channel].sustain) {
                voice->stage = 2;
            }
        }
    }
}

static void pedal_up(struct sagami_mus* mus, int channel) {
    for (int i = 0; i < SAGAMI_MUS_VOICES; ++i) {
        struct sagami_mus_voice* voice = &mus->voices[i];
        if (voice->active && voice->channel == channel &&
            voice->released) {
            voice->stage = 2;
        }
    }
}

static int next_byte(struct sagami_mus* mus) {
    if (mus->position >= mus->length) {
        return -1;
    }
    return mus->data[mus->position++];
}

/* Process events until a delay is read; returns delay in MUS ticks,
 * or -1 at score end. */
static int process_events(struct sagami_mus* mus, uint32_t output_rate) {
    for (;;) {
        int event = next_byte(mus);
        if (event < 0) {
            return -1;
        }
        int last_in_group = event & 0x80;
        int type = (event >> 4) & 7;
        int channel = event & 15;
        struct sagami_mus_channel* chan = &mus->channels[channel];
        switch (type) {
        case 0: { /* release note */
            int note = next_byte(mus);
            if (note >= 0) {
                note_off(mus, channel, note & 0x7f);
            }
            break;
        }
        case 1: { /* play note */
            int note = next_byte(mus);
            if (note < 0) {
                return -1;
            }
            if (note & 0x80) {
                int volume = next_byte(mus);
                if (volume >= 0) {
                    chan->velocity = volume & 0x7f;
                }
            }
            note_on(mus, channel, note & 0x7f, output_rate);
            break;
        }
        case 2: { /* pitch bend, 128 = centre, +-2 semitones */
            int bend = next_byte(mus);
            if (bend >= 0) {
                chan->bend = bend;
            }
            break;
        }
        case 3: { /* system event */
            int controller = next_byte(mus);
            if (controller == 10 || controller == 11) {
                for (int i = 0; i < SAGAMI_MUS_VOICES; ++i) {
                    if (mus->voices[i].active &&
                        mus->voices[i].channel == channel) {
                        mus->voices[i].stage = 2;
                        mus->voices[i].released = 1;
                    }
                }
            } else if (controller == 14) {
                chan->volume = 127;
                chan->pan = 64;
                chan->expression = 127;
                chan->bend = 128;
                chan->sustain = 0;
            }
            break;
        }
        case 4: { /* change controller */
            int controller = next_byte(mus);
            int value = next_byte(mus);
            if (controller < 0 || value < 0) {
                return -1;
            }
            value &= 0x7f;
            switch (controller) {
            case 0: chan->program = value; break;
            case 3: chan->volume = value; break;
            case 4: chan->pan = value; break;
            case 5: chan->expression = value; break;
            case 8: {
                int down = value >= 64;
                if (chan->sustain && !down) {
                    pedal_up(mus, channel);
                }
                chan->sustain = down;
                break;
            }
            default: break; /* bank/modulation/reverb/chorus: no-op */
            }
            break;
        }
        case 6: /* score end */
            return -1;
        default: /* 5 = end of measure, 7 = unused: no payload */
            break;
        }
        if (last_in_group) {
            int delay = 0;
            int byte;
            do {
                byte = next_byte(mus);
                if (byte < 0) {
                    return -1;
                }
                delay = delay * 128 + (byte & 0x7f);
            } while (byte & 0x80);
            return delay;
        }
    }
}

static double waveform_sample(struct sagami_mus_voice* voice) {
    double phase = voice->phase;
    switch (voice->waveform) {
    case 0: return phase < 0.5 ? 0.6 : -0.6;
    case 1: return phase < 0.5 ? phase * 4 - 1 : 3 - phase * 4;
    case 2: return (phase * 2 - 1) * 0.7;
    case 3: {
        uint32_t state = voice->noise_state;
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        voice->noise_state = state;
        return ((int32_t)(state >> 16) / 32768.0) * 0.8;
    }
    default: { /* sine via a short Taylor series on [-pi, pi] */
        double x = phase * 6.283185307179586;
        if (x > 3.141592653589793) {
            x -= 6.283185307179586;
        }
        double x2 = x * x;
        return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42)));
    }
    }
}

static void render_voices(struct sagami_mus* mus, int32_t* accum,
                          uint32_t frames, uint32_t output_rate) {
    double master = mus->master_volume / 127.0;
    for (int v = 0; v < SAGAMI_MUS_VOICES; ++v) {
        struct sagami_mus_voice* voice = &mus->voices[v];
        if (!voice->active) {
            continue;
        }
        struct sagami_mus_channel* chan = &mus->channels[voice->channel];
        double channel_gain = (chan->volume / 127.0) *
                              (chan->expression / 127.0) * master;
        double left_gain = chan->pan <= 64 ? 1.0 : (127 - chan->pan) / 63.0;
        double right_gain = chan->pan >= 64 ? 1.0 : chan->pan / 64.0;
        /* Pitch bend: +-2 semitones over the 0..255 range. */
        double bend_semitones = (chan->bend - 128) / 64.0;
        double bend_factor = 1.0 + bend_semitones * 0.0594631;
        double step = voice->frequency * bend_factor / output_rate;
        double attack_step = 1.0 / (0.005 * output_rate);
        double release_step = 1.0 / (0.08 * output_rate);
        for (uint32_t frame = 0; frame < frames; ++frame) {
            if (voice->stage == 0) {
                voice->envelope += attack_step;
                if (voice->envelope >= 1) {
                    voice->envelope = 1;
                    voice->stage = 1;
                }
            } else if (voice->stage == 1) {
                voice->envelope =
                    voice->sustain_level +
                    (voice->envelope - voice->sustain_level) *
                        voice->decay_rate;
                if (voice->released && voice->sustain_level == 0 &&
                    voice->envelope < 0.001) {
                    voice->active = 0;
                    break;
                }
            } else {
                voice->envelope -= release_step;
                if (voice->envelope <= 0) {
                    voice->active = 0;
                    break;
                }
            }
            double sample = waveform_sample(voice) * voice->amplitude *
                            voice->envelope * channel_gain;
            accum[frame * 2] += (int32_t)(sample * left_gain);
            accum[frame * 2 + 1] += (int32_t)(sample * right_gain);
            voice->phase += step;
            if (voice->phase >= 1) {
                voice->phase -= (int)voice->phase;
            }
        }
    }
}

void sagami_mus_render(struct sagami_mus* mus, int32_t* accum,
                       uint32_t frames, uint32_t output_rate) {
    if (!mus->loaded || mus->paused) {
        return;
    }
    if (mus->playing) {
        /* Walk the score in slices so events land near their tick. */
        uint32_t done = 0;
        /* Also process an event that falls exactly on the end of
         * the buffer, so score-end/loop is not deferred a frame. */
        while (done < frames || mus->samples_until_event <= 0) {
            if (mus->samples_until_event <= 0) {
                int delay = process_events(mus, output_rate);
                if (delay < 0) {
                    if (mus->looping) {
                        mus->position = mus->score_start;
                        mus->samples_until_event = 0;
                        continue;
                    }
                    mus->playing = 0;
                    break;
                }
                mus->samples_until_event =
                    delay * (double)output_rate / MUS_TICKS_PER_SECOND;
                if (mus->samples_until_event <= 0) {
                    continue;
                }
            }
            if (done >= frames) {
                break;
            }
            uint32_t slice = frames - done;
            if ((double)slice > mus->samples_until_event) {
                slice = (uint32_t)mus->samples_until_event;
                if (slice == 0) {
                    slice = 1;
                }
            }
            render_voices(mus, accum + done * 2, slice, output_rate);
            mus->samples_until_event -= slice;
            done += slice;
        }
        return;
    }
    /* Score finished: let release tails ring out. */
    render_voices(mus, accum, frames, output_rate);
}
