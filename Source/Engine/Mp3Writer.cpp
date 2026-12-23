#include "Maths.h"
#include "Dsp.h"
#include "Resampler.h"
#include "Mp3Writer.h"
#include "AudioFiles.h"
#include "Streams.h"

#include "ProjectTools.h"
#include "Mp3Encoder.h"

namespace kal
{

bool writeMp3 (const kf::File& f, const kf::audio::Buffer<float>& source, double rate, const Metadata& meta, int kbps, kf::String& error, bool asShine)
{
    // MPEG-1 layer III runs at 32, 44.1 or 48 kHz.
    kf::audio::Buffer<float> audio;
    double outRate = rate;
    if (rate != 44100.0 && rate != 48000.0 && rate != 32000.0)
    {
        outRate = 48000.0;
        const kf::dsp::Resampler convert (rate, outRate);
        const int frames = (int) convert.outputFor (source.getNumSamples());
        audio.setSize (2, frames);
        for (int ch = 0; ch < 2; ++ch)
            if (asShine) kf::dsp::LagrangeInterpolator().process (rate / outRate, source.getReadPointer (kf::smallest (ch, source.getNumChannels() - 1)), audio.getWritePointer (ch), frames);   // as the tests' kept files were made
            else convert.process (source.getReadPointer (kf::smallest (ch, source.getNumChannels() - 1)), source.getNumSamples(), audio.getWritePointer (ch), frames);
    }
    else
    {
        audio.setSize (2, source.getNumSamples());
        for (int ch = 0; ch < 2; ++ch) audio.copyFrom (ch, 0, source, kf::smallest (ch, source.getNumChannels() - 1), 0, source.getNumSamples());
    }

    // Kalibre's own encoder (0200), at the song's own loudness: joint stereo, shine's defaults otherwise.
    kf::audio::Mp3Encoder::Settings settings;
    settings.channels = 2;
    settings.sampleRate = (int) outRate;
    settings.kbps = kbps;
    settings.asShine = asShine;
    settings.mode = kf::audio::Mp3Encoder::Mode::jointStereo;
    if (kf::audio::Mp3Encoder::mpegVersion (settings.sampleRate, settings.kbps) < 0) { error = "That bit rate can't be used at this sample rate."; return false; }
    kf::audio::Mp3Encoder encoder (settings);
    if (! encoder.isValid()) { error = "The MP3 encoder couldn't start."; return false; }

    f.deleteFile();
    kf::FileOutputStream out (f);
    if (! out.openedOk()) { error = "The file couldn't be written."; return false; }
    const auto tag = projecttools::id3v2 (meta);
    if (! tag.empty()) out.write (tag.data(), tag.size());

    const int perPass = encoder.samplesPerPass();
    std::vector<int16_t> left ((size_t) perPass), right ((size_t) perPass);
    for (int pos = 0; pos < audio.getNumSamples(); pos += perPass)
    {
        for (int i = 0; i < perPass; ++i)
        {
            const int at = pos + i;
            auto sample = [&] (int ch) { return at < audio.getNumSamples() ? (int16_t) kf::roundToInt (kf::limit (-1.0f, 1.0f, audio.getSample (ch, at)) * 32767.0f) : (int16_t) 0; };
            left[(size_t) i] = sample (0);
            right[(size_t) i] = sample (1);
        }
        const std::int16_t* const channels[2] { left.data(), right.data() };
        if (const auto bytes = encoder.encode (channels); ! bytes.empty()) out.write (bytes.data(), bytes.size());
    }
    if (const auto bytes = encoder.flush(); ! bytes.empty()) out.write (bytes.data(), bytes.size());
    out.flush();
    if (! out.getStatus().wasOk()) { error = audiofile::noRoom; return false; }
    return true;
}

} // namespace kal
