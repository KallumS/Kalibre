/*
    Mp3Writer - an export as an MP3 (decision 0041), through Kalibre's own encoder
    (kf::audio::Mp3Encoder, 0200: shine's bytes, as it was written through shine).

    320 kb/s joint stereo at 44.1 or 48 kHz (anything else is resampled to
    48 kHz first), with the song's details as an ID3v2 tag in front.
*/

#pragma once

#include "AudioBuffer.h"
#include "Model.h"
#include "Files.h"

#include <cstdint>
#include <functional>


namespace kal
{

// A sound given a piece at a time, from its start (0246): `next` puts its next `count` frames
// into two channels; false if they couldn't be had.
struct SoundInPieces
{
    std::int64_t frames = 0;
    std::function<bool (float* const* into, int count)> next;
};
bool writeMp3 (const kf::File&, const SoundInPieces&, double sampleRate, const Metadata&, int kbps, kf::String& error, bool asShine = false);

// The same, of a sound all in memory.
bool writeMp3 (const kf::File&, const kf::audio::Buffer<float>&, double sampleRate, const Metadata&,
               int kbps, kf::String& error, bool asShine = false);   // asShine: for the tests (Mp3Encoder.h)

} // namespace kal
