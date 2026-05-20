#include "sagami/kernel/Audio.hpp"

namespace sagami::kernel {

namespace {

constexpr uint32_t kAudioBufferSize = 0x4000;
constexpr uint32_t kAudioMaxClients = 8;
constexpr uint32_t kAudioMaxSinks = 4;
constexpr uint32_t kDefaultSampleRate = 48000;

struct AudioClient {
    File file;
    uint8_t buffer[kAudioBufferSize] {};
    uint32_t read = 0;
    uint32_t write = 0;
    uint32_t queued = 0;
    uint32_t written_samples = 0;
    bool used = false;
    bool realtime = true;
};

struct AudioSink {
    const char* name = nullptr;
    uint32_t sample_rate = kDefaultSampleRate;
    bool used = false;
};

AudioClient g_clients[kAudioMaxClients];
AudioSink g_sinks[kAudioMaxSinks];
uint32_t g_mixed_samples = 0;

uint32_t stringLength(const char* value) {
    uint32_t length = 0;
    while (value != nullptr && value[length] != '\0') {
        ++length;
    }
    return length;
}

void appendText(char* out, uint32_t& index, uint32_t capacity, const char* text) {
    for (uint32_t i = 0; text != nullptr && text[i] != '\0' && index + 1 < capacity; ++i) {
        out[index++] = text[i];
    }
    if (capacity > 0) {
        out[index] = '\0';
    }
}

void appendUint(char* out, uint32_t& index, uint32_t capacity, uint32_t value) {
    char digits[10];
    uint32_t count = 0;
    if (value == 0) {
        appendText(out, index, capacity, "0");
        return;
    }
    while (value > 0 && count < sizeof(digits)) {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (count > 0 && index + 1 < capacity) {
        out[index++] = digits[--count];
    }
    if (capacity > 0) {
        out[index] = '\0';
    }
}

int16_t clampSample(int32_t sample) {
    if (sample > 32767) {
        return 32767;
    }
    if (sample < -32768) {
        return -32768;
    }
    return static_cast<int16_t>(sample);
}

uint32_t ringWrite(AudioClient& client, const char* input, uint32_t length) {
    uint32_t writable = kAudioBufferSize - client.queued;
    uint32_t count = length;
    if (count > writable) {
        count = client.realtime ? writable : 0;
    }
    count &= ~0x3u;

    for (uint32_t i = 0; i < count; ++i) {
        client.buffer[client.write] = static_cast<uint8_t>(input[i]);
        client.write = (client.write + 1) % kAudioBufferSize;
    }
    client.queued += count;
    client.written_samples += count / 4;
    return count;
}

uint32_t ringRead(AudioClient& client, uint8_t* output, uint32_t length) {
    uint32_t count = length;
    if (count > client.queued) {
        count = client.queued;
    }
    count &= ~0x3u;

    for (uint32_t i = 0; i < count; ++i) {
        output[i] = client.buffer[client.read];
        client.read = (client.read + 1) % kAudioBufferSize;
    }
    client.queued -= count;
    return count;
}

int32_t audioDspWrite(File& file, const char* buffer, uint32_t length) {
    auto* client = static_cast<AudioClient*>(file.private_data);
    if (client == nullptr || buffer == nullptr) {
        return -14;
    }
    return static_cast<int32_t>(ringWrite(*client, buffer, length));
}

int32_t audioDspRead(File&, char* buffer, uint32_t length) {
    if (buffer == nullptr) {
        return -14;
    }
    return static_cast<int32_t>(audioRequestSamples(reinterpret_cast<uint8_t*>(buffer), length));
}

uint32_t audioDspPoll(File& file) {
    auto* client = static_cast<AudioClient*>(file.private_data);
    if (client == nullptr) {
        return 0;
    }
    return kAudioBufferSize - client->queued;
}

int32_t audioDspClose(File& file) {
    auto* client = static_cast<AudioClient*>(file.private_data);
    if (client == nullptr) {
        return 0;
    }
    client->used = false;
    client->read = 0;
    client->write = 0;
    client->queued = 0;
    client->written_samples = 0;
    client->file = {};
    return 0;
}

const FileOps g_audio_dsp_ops {
    .read = audioDspRead,
    .write = audioDspWrite,
    .poll = audioDspPoll,
    .close = audioDspClose,
};

int32_t audioMixerRead(File&, char* buffer, uint32_t length) {
    if (buffer == nullptr) {
        return -14;
    }

    char status[512] {};
    const uint32_t status_length = formatAudioStatus(status, sizeof(status));
    uint32_t count = length;
    if (count > status_length) {
        count = status_length;
    }
    for (uint32_t i = 0; i < count; ++i) {
        buffer[i] = status[i];
    }
    return static_cast<int32_t>(count);
}

uint32_t audioMixerPoll(File&) {
    return 1;
}

const FileOps g_audio_mixer_ops {
    .read = audioMixerRead,
    .poll = audioMixerPoll,
};

File g_audio_mixer {
    .ops = &g_audio_mixer_ops,
};

} // namespace

void initializeAudio() {
    for (uint32_t i = 0; i < kAudioMaxClients; ++i) {
        g_clients[i] = {};
    }
    for (uint32_t i = 0; i < kAudioMaxSinks; ++i) {
        g_sinks[i] = {};
    }
    g_mixed_samples = 0;
    registerAudioSink("software-mixer", kDefaultSampleRate);
}

void registerAudioSink(const char* name, uint32_t sample_rate) {
    for (uint32_t i = 0; i < kAudioMaxSinks; ++i) {
        if (!g_sinks[i].used) {
            g_sinks[i].used = true;
            g_sinks[i].name = name;
            g_sinks[i].sample_rate = sample_rate ? sample_rate : kDefaultSampleRate;
            return;
        }
    }
}

File* audioOpenDsp() {
    for (uint32_t i = 0; i < kAudioMaxClients; ++i) {
        if (!g_clients[i].used) {
            g_clients[i] = {};
            g_clients[i].used = true;
            g_clients[i].realtime = true;
            g_clients[i].file.ops = &g_audio_dsp_ops;
            g_clients[i].file.private_data = &g_clients[i];
            g_clients[i].file.close_on_close = true;
            return &g_clients[i].file;
        }
    }
    return nullptr;
}

File* audioMixerFile() {
    return &g_audio_mixer;
}

uint32_t audioRequestSamples(uint8_t* output, uint32_t bytes) {
    if (output == nullptr) {
        return 0;
    }

    const uint32_t size = bytes & ~0x3u;
    for (uint32_t i = 0; i < size; ++i) {
        output[i] = 0;
    }

    int16_t* mix = reinterpret_cast<int16_t*>(output);
    const uint32_t sample_values = size / sizeof(int16_t);
    uint8_t temp[256];

    for (uint32_t client_index = 0; client_index < kAudioMaxClients; ++client_index) {
        AudioClient& client = g_clients[client_index];
        if (!client.used || client.queued < 4) {
            continue;
        }

        uint32_t mixed_bytes = 0;
        while (mixed_bytes < size) {
            uint32_t chunk = size - mixed_bytes;
            if (chunk > sizeof(temp)) {
                chunk = sizeof(temp);
            }
            chunk = ringRead(client, temp, chunk);
            if (chunk == 0) {
                break;
            }

            auto* samples = reinterpret_cast<int16_t*>(temp);
            const uint32_t sample_count = chunk / sizeof(int16_t);
            const uint32_t sample_offset = mixed_bytes / sizeof(int16_t);
            for (uint32_t i = 0; i < sample_count && sample_offset + i < sample_values; ++i) {
                const int32_t combined = static_cast<int32_t>(mix[sample_offset + i]) + static_cast<int32_t>(samples[i] / 2);
                mix[sample_offset + i] = clampSample(combined);
            }
            mixed_bytes += chunk;
        }
    }

    g_mixed_samples += size / 4;
    return size;
}

AudioStatus audioStatus() {
    AudioStatus status {};
    status.sample_rate = kDefaultSampleRate;
    status.channels = 2;
    status.bits_per_sample = 16;
    status.mixed_samples = g_mixed_samples;

    for (uint32_t i = 0; i < kAudioMaxSinks; ++i) {
        if (g_sinks[i].used) {
            status.device_count++;
            status.sample_rate = g_sinks[i].sample_rate;
        }
    }
    for (uint32_t i = 0; i < kAudioMaxClients; ++i) {
        if (g_clients[i].used) {
            status.client_count++;
            status.queued_bytes += g_clients[i].queued;
        }
    }
    return status;
}

uint32_t formatAudioStatus(char* out, uint32_t capacity) {
    if (out == nullptr || capacity == 0) {
        return 0;
    }

    AudioStatus status = audioStatus();
    uint32_t index = 0;
    appendText(out, index, capacity, "AudioSubsystem: software-mixer\n");
    appendText(out, index, capacity, "Format: s16 stereo ");
    appendUint(out, index, capacity, status.sample_rate);
    appendText(out, index, capacity, "Hz\nSinks: ");
    appendUint(out, index, capacity, status.device_count);
    appendText(out, index, capacity, "\nClients: ");
    appendUint(out, index, capacity, status.client_count);
    appendText(out, index, capacity, "\nQueuedBytes: ");
    appendUint(out, index, capacity, status.queued_bytes);
    appendText(out, index, capacity, "\nMixedSamples: ");
    appendUint(out, index, capacity, status.mixed_samples);
    appendText(out, index, capacity, "\nDevices:\n");
    for (uint32_t i = 0; i < kAudioMaxSinks; ++i) {
        if (!g_sinks[i].used) {
            continue;
        }
        appendText(out, index, capacity, "  ");
        appendText(out, index, capacity, g_sinks[i].name);
        appendText(out, index, capacity, " ");
        appendUint(out, index, capacity, g_sinks[i].sample_rate);
        appendText(out, index, capacity, "Hz\n");
    }
    return stringLength(out);
}

} // namespace sagami::kernel
