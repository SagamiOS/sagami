#pragma once

#include "sagami/kernel/File.hpp"

#include <stdint.h>

namespace sagami::kernel {

enum class AudioSampleFormat : uint32_t {
    S16Stereo = 1,
};

struct AudioStatus {
    uint32_t device_count = 0;
    uint32_t client_count = 0;
    uint32_t mixed_samples = 0;
    uint32_t queued_bytes = 0;
    uint32_t sample_rate = 48000;
    uint32_t channels = 2;
    uint32_t bits_per_sample = 16;
};

void initializeAudio();
void registerAudioSink(const char* name, uint32_t sample_rate);

File* audioOpenDsp();
File* audioMixerFile();

uint32_t audioRequestSamples(uint8_t* output, uint32_t bytes);
AudioStatus audioStatus();
uint32_t formatAudioStatus(char* out, uint32_t capacity);

} // namespace sagami::kernel
