#pragma once

#include <stdint.h>

namespace sagami::kernel {

// Intel High Definition Audio (PCI class 0x04 subclass 0x03) driver.
//
// Scope, honestly: the first HDA controller found is initialised by
// polling (no IRQ handler is installed). CORB/RIRB are used to walk the
// first codec with an audio function group, find a DAC -> pin-complex
// output path (through mixers/selectors if needed), unmute it, and run
// one output stream descriptor as a continuous ring buffer of
// 48 kHz / 16-bit / stereo PCM. Capture, HDMI/DisplayPort audio pins,
// multiple codecs/streams and unsolicited responses are not supported.
// If no output path is found, hdaAvailable() stays false and nothing
// pretends to play.
//
// initializeHda() must be called after initializePhysicalMemory()
// (CORB/RIRB, BDL and the PCM ring come from allocateFrames()).
//
// Intended mixer integration (the caller owns the loop):
//   uint8_t buffer[4096];
//   uint32_t writable = hdaWritableBytes();
//   if (writable > sizeof(buffer)) writable = sizeof(buffer);
//   uint32_t bytes = audioRequestSamples(buffer, writable);
//   hdaPlaySamples(buffer, bytes);
// audioRequestSamples() silence-pads, so feeding whenever there is
// writable space keeps the ring from repeating stale audio. Call
// hdaPoll() (or hdaPlaySamples()) at least every ~100 ms even when not
// feeding: the 32 KiB ring holds about 170 ms, and the played position
// is tracked by sampling the stream position register, so longer gaps
// would make the position ambiguous. Consumed regions are zeroed so an
// underrun loops silence instead of stale audio.

constexpr uint32_t kHdaSampleRate = 48000;
constexpr uint32_t kHdaChannels = 2;
constexpr uint32_t kHdaBitsPerSample = 16;

// Returns true only when a codec output path was configured and the
// output stream is running.
bool initializeHda();
[[nodiscard]] bool hdaAvailable();
// Codecs that answered on the link, whether or not one is usable.
[[nodiscard]] uint32_t hdaCodecCount();
// Bytes of s16 stereo PCM that hdaPlaySamples() would accept right now.
[[nodiscard]] uint32_t hdaWritableBytes();
// Copy PCM into the ring without blocking; returns bytes accepted
// (rounded down to whole stereo frames, possibly less than requested).
uint32_t hdaPlaySamples(const uint8_t* pcm, uint32_t bytes);
// Zero the part of the ring the stream has already consumed.
void hdaPoll();
// Pause/resume the output stream (RUN bit). While paused,
// hdaWritableBytes() reports 0.
void hdaSetPaused(bool paused);
[[nodiscard]] bool hdaPaused();

} // namespace sagami::kernel
