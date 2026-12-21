// kf::audio, Source/Framework/AudioFormats.h (decision 0195, layer 2 of stage 4): Kalibre's own WAV and AIFF
// reader and writer, on their own. Against JUCE's, file by file and byte for
// byte: Tests/App/TestOwnAudioFiles.cpp.
#include "Check.h"
#include "AudioFormats.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>

namespace
{
std::vector<std::vector<float>> tone (int channels, int frames)
{
    std::vector<std::vector<float>> audio ((size_t) channels, std::vector<float> ((size_t) frames));
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < frames; ++i)
            audio[(size_t) c][(size_t) i] = (float) (0.5 * std::sin (0.01 * (c + 1) * i));
    return audio;
}

std::string written (bool aiff, int bits, kf::audio::WriterOptions::SampleFormat format, const std::vector<std::vector<float>>& audio,
                     const kf::audio::Metadata& tags = {})
{
    kf::audio::WriterOptions o;
    o.sampleRate = 48000;
    o.numChannels = (int) audio.size();
    o.bitsPerSample = bits;
    o.sampleFormat = format;
    o.metadata = tags;
    std::string bytes;
    {
        auto w = aiff ? kf::audio::Writer::aiffInMemory (bytes, o) : kf::audio::Writer::wavInMemory (bytes, o);
        CHECK (w != nullptr);
        std::vector<const float*> p;
        for (auto& ch : audio) p.push_back (ch.data());
        CHECK (w->write (p.data(), (int) p.size(), (int) audio[0].size()));
    }
    return bytes;
}
} // namespace

TEST ("audio files: a WAV and an AIFF written by Kalibre read back with the same samples, to their depth")
{
    using Format = kf::audio::WriterOptions::SampleFormat;
    const auto audio = tone (2, 1000);
    for (const bool aiff : { false, true })
        for (const int bits : { 8, 16, 24, 32 })
        {
            if (aiff && bits == 32) continue;
            const auto bytes = written (aiff, bits, Format::integral, audio);
            auto r = kf::audio::Reader::fromBytes (bytes);
            CHECK (r != nullptr);
            if (r == nullptr) continue;
            CHECK_EQ (r->formatName.toStdString(), std::string (aiff ? "AIFF file" : "WAV file"));
            CHECK_EQ ((int) r->bitsPerSample, bits);
            CHECK_EQ ((int) r->numChannels, 2);
            CHECK_EQ ((long long) r->lengthInSamples, 1000LL);
            CHECK_EQ (r->sampleRate, 48000.0);
            CHECK (! r->usesFloatingPointData);

            std::vector<float> l (1000), rr (1000);
            float* dest[] = { l.data(), rr.data() };
            CHECK (r->read (dest, 2, 0, 1000));
            const double step = std::ldexp (1.0, 1 - bits);   // one step of the depth
            double worst = 0;
            for (int i = 0; i < 1000; ++i) worst = std::max (worst, std::abs ((double) l[(size_t) i] - audio[0][(size_t) i]));
            CHECK (worst <= step);
        }
}

TEST ("audio files: 32-bit WAV is float unless whole numbers are asked for, and float comes back exactly")
{
    using Format = kf::audio::WriterOptions::SampleFormat;
    const auto audio = tone (1, 300);
    auto r = kf::audio::Reader::fromBytes (written (false, 32, Format::automatic, audio));
    CHECK (r != nullptr && r->usesFloatingPointData);
    std::vector<float> back (300);
    float* dest[] = { back.data() };
    r->read (dest, 1, 0, 300);
    CHECK (std::memcmp (back.data(), audio[0].data(), 300 * sizeof (float)) == 0);
    auto ints = kf::audio::Reader::fromBytes (written (false, 32, Format::integral, audio));
    CHECK (ints != nullptr && ! ints->usesFloatingPointData);
}

TEST ("audio files: loops, RIFF INFO tags and an ISRC written in a WAV are read back under the same names")
{
    using Format = kf::audio::WriterOptions::SampleFormat;
    kf::audio::Metadata tags { { "NumSampleLoops", "1" }, { "Loop0Start", "0" }, { "Loop0End", "999" }, { "Loop0Type", "0" },
                               { "INAM", "Caf\xc3\xa9 Song" }, { "IART", "Kalibre" }, { "international standard recording code", "GBABC2600001" } };
    const auto bytes = written (false, 24, Format::integral, tone (2, 1000), tags);
    auto r = kf::audio::Reader::fromBytes (bytes);
    CHECK (r != nullptr);
    if (r == nullptr) return;
    CHECK_EQ (kf::audio::valueOf (r->metadata, "Loop0End").toStdString(), std::string ("999"));
    CHECK_EQ (kf::audio::valueOf (r->metadata, "INAM").toStdString(), std::string ("Caf\xc3\xa9 Song"));
    CHECK_EQ (kf::audio::valueOf (r->metadata, "IART").toStdString(), std::string ("Kalibre"));
    CHECK_EQ (kf::audio::valueOf (r->metadata, "international standard recording code").toStdString(), std::string ("GBABC2600001"));
    CHECK_EQ (kf::audio::valueOf (r->metadata, "MetaDataSource").toStdString(), std::string ("WAV"));
}

TEST ("audio files: reads before the start, past the end and of channels the file hasn't are silence")
{
    using Format = kf::audio::WriterOptions::SampleFormat;
    auto r = kf::audio::Reader::fromBytes (written (false, 16, Format::integral, tone (1, 100)));
    CHECK (r != nullptr);
    if (r == nullptr) return;
    std::vector<float> a (50, 9.0f), b (50, 9.0f);
    float* dest[] = { a.data(), b.data() };
    CHECK (r->read (dest, 2, -20, 50));
    for (int i = 0; i < 20; ++i) CHECK_EQ (a[(size_t) i], 0.0f);
    for (auto x : b) CHECK_EQ (x, 0.0f);
    CHECK (r->read (dest, 2, 90, 50));
    for (int i = 10; i < 50; ++i) CHECK_EQ (a[(size_t) i], 0.0f);
    CHECK (r->read (dest, 2, 0, 50, true));   // or a copy of the last channel read, if asked
    CHECK (std::memcmp (a.data(), b.data(), 50 * sizeof (float)) == 0);
}

TEST ("audio files: what isn't a WAV or AIFF, or is only the start of one, is refused")
{
    CHECK (kf::audio::Reader::fromBytes ("") == nullptr);
    CHECK (kf::audio::Reader::fromBytes ("hello, world, this is not audio") == nullptr);
    CHECK (kf::audio::Reader::fromBytes (std::string ("RIFF\x04\0\0\0WAVE", 12)) == nullptr);
    CHECK (kf::audio::Reader::open (kf::File ("/no/such/folder/sound.wav")) == nullptr);
    CHECK (kf::audio::Reader::openMapped (kf::File ("/no/such/folder/sound.wav")) == nullptr);
}

TEST ("audio files: an AIFF's cue notes, short and long, are written with their own lengths and read back")
{
    // Windows' CI found a note's length written wrong: the writer kept a
    // reference into a copy of the text that was already gone (decision 0195).
    using Format = kf::audio::WriterOptions::SampleFormat;
    const std::string longText (300, 'x');
    kf::audio::Metadata tags { { "NumCueNotes", "3" }, { "CueNote0Text", "3" }, { "CueNote1Text", "Kalibre" }, { "CueNote2Text", longText } };
    const auto bytes = written (true, 16, Format::automatic, tone (1, 100), tags);
    const auto comt = bytes.find ("COMT");
    CHECK (comt != std::string::npos);
    if (comt == std::string::npos) return;
    // Each note: a time (4 bytes), an identifier (2), then its length with the 0 that ends it (2).
    const auto lengthAt = [&bytes] (size_t at) { return ((unsigned char) bytes[at] << 8) | (unsigned char) bytes[at + 1]; };
    size_t at = comt + 10;
    for (const auto& text : { std::string ("3"), std::string ("Kalibre"), longText })
    {
        CHECK_EQ (lengthAt (at + 6), (int) text.size() + 1);
        CHECK_EQ (bytes.substr (at + 8, text.size()), text);
        at += 8 + text.size() + 1;
        at += at & 1;
    }
    auto r = kf::audio::Reader::fromBytes (bytes);
    CHECK (r != nullptr);
    if (r == nullptr) return;
    CHECK_EQ (kf::audio::valueOf (r->metadata, "CueNote1Text").toStdString(), std::string ("Kalibre"));
    CHECK_EQ (kf::audio::valueOf (r->metadata, "CueNote2Text").toStdString(), longText);
}
