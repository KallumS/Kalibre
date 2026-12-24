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


namespace kal
{

bool writeMp3 (const kf::File&, const kf::audio::Buffer<float>&, double sampleRate, const Metadata&,
               int kbps, kf::String& error, bool asShine = false);   // asShine: for the tests (Mp3Encoder.h)

} // namespace kal
