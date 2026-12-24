// The encoder an MP3 is exported with (0229): MPEG-1 layer III, its noise put where the ear can't
// hear it. Kalibre's own, written from the format (ISO/IEC 11172-3) and what's published on hearing.
// Mp3Encoder.h is the way in; its other half is shine's, step for step, for the tests.
#pragma once

#include <cstdint>
#include <memory>
#include <span>

namespace kf::audio
{
class Mp3Hearing
{
public:
    static constexpr int frame = 1152;   // samples each channel gives a frame

    // 32, 44.1 or 48 kHz, one or two channels, a bit rate layer III has. `flags`: the header's
    // last byte but its mode's extension (the mode, copyright, original and emphasis).
    Mp3Hearing (int channels, int sampleRate, int kbps, std::uint8_t modeAndFlags);
    ~Mp3Hearing();

    // A frame's samples of each channel; the bytes of the frames that are whole by then, one behind
    // or more (it looks a frame ahead for sharp starts, and fills frames with later ones' sound).
    std::span<const std::uint8_t> encode (const float* const* channels);
    // The rest, every frame whole.
    std::span<const std::uint8_t> flush();

private:
    struct State;
    std::unique_ptr<State> state;
};
} // namespace kf::audio
