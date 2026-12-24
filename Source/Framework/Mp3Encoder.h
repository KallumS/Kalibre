// Kalibre's own MP3 encoder (0200): MPEG audio layer III, written after shine's
// (https://github.com/toots/shine, commit ab5e352, LGPL-2.0, used under its
// section 3 as GPL: Kalibre's is the GPL v3), step for step: asked to
// (Settings::asShine) it writes what shine wrote, byte for byte, and otherwise the
// same at the right loudness and with every frame its length; but MPEG 1, which every
// export is, goes to Mp3Hearing.h's, which puts its noise where it isn't heard (0229). Fixed point but for a few tables made at its
// start, as shine's. MPEG 1 at 32, 44.1 and 48 kHz; MPEG 2 at 16, 22.05 and
// 24; MPEG 2.5 at 8, 11.025 and 12; mono or stereo.
#pragma once

#include <cstdint>
#include <memory>
#include <span>

namespace kf::audio
{
class Mp3Hearing;

class Mp3Encoder
{
public:
    // shine's modes and emphases, as the frame header writes them.
    enum class Mode { stereo = 0, jointStereo = 1, dualChannel = 2, mono = 3 };
    enum class Emphasis { none = 0, fiftyFifteen = 1, ccitt = 3 };

    struct Settings
    {
        int channels = 2;            // 1 or 2
        int sampleRate = 44100;
        int kbps = 128;              // shine's default
        Mode mode = Mode::jointStereo;
        Emphasis emphasis = Emphasis::none;
        bool copyright = false;
        bool original = true;        // shine's default
        // Shine's own bytes, its two faults too: 9/8 as loud (1.02 dB) as what it's given,
        // and frames a byte short at 32 kHz and 192 kbps, which no player can follow (UAT
        // 22 December). For the tests, which hold the rest to shine's kept answers.
        bool asShine = false;
    };

    // The MPEG version a rate and bitrate make (3 MPEG 1, 2 MPEG 2, 0 MPEG 2.5), as shine's
    // shine_check_config: -1 when it can't encode them.
    static int mpegVersion (int sampleRate, int kbps);

    explicit Mp3Encoder (const Settings&);
    ~Mp3Encoder();
    Mp3Encoder (const Mp3Encoder&) = delete;
    Mp3Encoder& operator= (const Mp3Encoder&) = delete;

    // False when the rate and bitrate can't be encoded (as shine_initialise's null).
    bool isValid() const { return state != nullptr || hearing != nullptr; }

    // Samples each channel gives a pass: 1152 for MPEG 1, 576 for MPEG 2 and 2.5.
    int samplesPerPass() const;

    // One pass: samplesPerPass() samples of each channel (`stride` apart, 1 for one array a
    // channel, 2 for left and right taken in turn); the bytes of what's complete, valid
    // until the next call (shine_encode_buffer and _interleaved).
    std::span<const std::uint8_t> encode (const std::int16_t* const* channels);
    std::span<const std::uint8_t> encodeInterleaved (const std::int16_t* samples);
    // The same from floats, never rounded to 16 bits on the way but by shine's way.
    std::span<const std::uint8_t> encode (const float* const* channels);

    // What's left once the last pass is given: the last frame's last bytes (as shine, up to three
    // still in the cache are left out: shine_flush).
    std::span<const std::uint8_t> flush();

    struct State;

private:
    std::unique_ptr<State> state;
    std::unique_ptr<Mp3Hearing> hearing;   // MPEG 1, unless as shine
    bool stereo = false;
    std::span<const std::uint8_t> encodePass (int stride);
};
} // namespace kf::audio
