/*
    Stage 4 (0195), layer 1: the audio files Kalibre reads, measured first.

    A test set written by JUCE's own writers (nothing downloaded): WAV and AIFF
    at every depth Kalibre meets, 1 to 8 channels, 44.1 to 192 kHz, with loops,
    markers and tags; FLAC and Ogg; and files damaged on purpose. Each is read
    back by JUCE's readers, as Kalibre reads them today, and timed: these are
    the numbers Kalibre's own readers (layers 2 to 5) must match or beat, and
    the answers they must give, sample for sample.
*/

#include "Check.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>

using namespace juce;

namespace
{
struct Made
{
    File file;
    int channels = 0, bits = 0;
    double rate = 0;
    int64 frames = 0;
    bool damaged = false;
};

AudioBuffer<float> sound (int channels, int frames, double rate, std::mt19937& rng)
{
    // A tone on each channel at its own pitch, some noise, and the extremes, so
    // every bit of every depth is used.
    AudioBuffer<float> b (channels, frames);
    std::uniform_real_distribution<float> noise (-0.05f, 0.05f);
    for (int ch = 0; ch < channels; ++ch)
    {
        auto* d = b.getWritePointer (ch);
        const double hz = 110.0 * (ch + 1);
        for (int i = 0; i < frames; ++i)
            d[i] = (float) (0.8 * std::sin (2.0 * MathConstants<double>::pi * hz * i / rate)) + noise (rng);
        if (frames > 2) { d[0] = 1.0f; d[1] = -1.0f; }
    }
    return b;
}

bool write (AudioFormat& format, const File& f, const AudioBuffer<float>& audio, double rate, int bits, bool asFloat,
            const std::unordered_map<String, String>& meta = {})
{
    f.deleteFile();
    std::unique_ptr<OutputStream> out (f.createOutputStream().release());
    if (! out) return false;
    auto options = AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (audio.getNumChannels())
                                             .withBitsPerSample (bits).withMetadataValues (meta);
    if (asFloat) options = options.withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto w = format.createWriterFor (out, options);
    return w && w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
}

// The set: the same on every system, written fresh into the test's folder.
std::vector<Made> writeTestSet (const File& folder)
{
    folder.deleteRecursively();
    folder.createDirectory();
    std::mt19937 rng (195);
    std::vector<Made> made;
    WavAudioFormat wav;
    AiffAudioFormat aiff;
    FlacAudioFormat flac;
    OggVorbisAudioFormat ogg;
    const double rates[] = { 44100, 48000, 96000, 192000 };
    const int channelCounts[] = { 1, 2, 6, 8 };
    for (const int bits : { 8, 16, 24, 32 })
        for (const bool asFloat : { false, true })
        {
            if (asFloat && bits != 32) continue;
            for (const auto rate : rates)
                for (const int ch : channelCounts)
                {
                    if (rate > 96000 && ch > 2) continue;   // big enough already
                    const int frames = (int) (rate * 0.75) + (int) (rng() % 1000);
                    const auto audio = sound (ch, frames, rate, rng);
                    const auto name = String (bits) + (asFloat ? "f" : "") + "-" + String ((int) rate) + "-" + String (ch);
                    std::unordered_map<String, String> meta;
                    if (ch == 2 && rate == 48000)   // the tags Kalibre reads and writes
                    {
                        meta = { { WavAudioFormat::bwavDescription, "Kalibre test" }, { WavAudioFormat::bwavOriginator, "Kalibre" },
                                 { WavAudioFormat::bwavOriginationDate, "2026-12-12" }, { WavAudioFormat::bwavTimeReference, "48000" },
                                 { "NumSampleLoops", "1" }, { "Loop0Start", "100" }, { "Loop0End", String (frames - 100) }, { "Loop0Type", "0" },
                                 { "NumCuePoints", "1" }, { "Cue0Identifier", "1" }, { "Cue0Offset", "2400" },
                                 { WavAudioFormat::riffInfoArtist, "Kalibre" }, { WavAudioFormat::riffInfoTitle, "Test \xc3\xa9" } };
                    }
                    const auto w = folder.getChildFile ("wav-" + name + ".wav");
                    if (write (wav, w, audio, rate, bits, asFloat, meta)) made.push_back ({ w, ch, bits, rate, frames });
                    if (! asFloat)
                    {
                        const auto a = folder.getChildFile ("aiff-" + name + ".aiff");
                        if (write (aiff, a, audio, rate, bits, false)) made.push_back ({ a, ch, bits, rate, frames });
                    }
                    if ((bits == 16 || bits == 24) && ! asFloat && ch <= 8 && rate <= 96000)
                    {
                        const auto fl = folder.getChildFile ("flac-" + name + ".flac");
                        if (write (flac, fl, audio, rate, bits, false)) made.push_back ({ fl, ch, bits, rate, frames });
                    }
                    if (bits == 16 && ch <= 2 && rate <= 48000)
                    {
                        const auto o = folder.getChildFile ("ogg-" + name + ".ogg");
                        if (write (ogg, o, audio, rate, 16, false)) made.push_back ({ o, ch, bits, rate, frames });
                    }
                }
        }
    // Damaged on purpose: cut short, a header only, a chunk's size wrong, nothing at all.
    std::vector<Made> damaged;
    for (auto& m : made)
    {
        if (! m.file.hasFileExtension ("wav;aiff") || m.channels != 2 || m.rate != 44100) continue;
        MemoryBlock bytes;
        m.file.loadFileAsData (bytes);
        const auto stem = m.file.getFileNameWithoutExtension();
        const auto ext = m.file.getFileExtension();
        const auto cut = folder.getChildFile ("damaged-cut-" + stem + ext);
        cut.replaceWithData (bytes.getData(), bytes.getSize() * 2 / 3);
        damaged.push_back ({ cut, m.channels, m.bits, m.rate, m.frames, true });
        const auto head = folder.getChildFile ("damaged-header-" + stem + ext);
        head.replaceWithData (bytes.getData(), jmin<size_t> (bytes.getSize(), 60));
        damaged.push_back ({ head, m.channels, m.bits, m.rate, m.frames, true });
        MemoryBlock wrong (bytes);
        if (wrong.getSize() > 48) { wrong[40] = (char) 0xff; wrong[41] = (char) 0xff; wrong[42] = (char) 0x7f; }
        const auto bad = folder.getChildFile ("damaged-size-" + stem + ext);
        bad.replaceWithData (wrong.getData(), wrong.getSize());
        damaged.push_back ({ bad, m.channels, m.bits, m.rate, m.frames, true });
    }
    const auto empty = folder.getChildFile ("damaged-empty.wav");
    empty.replaceWithText ({});
    damaged.push_back ({ empty, 0, 0, 0, 0, true });
    made.insert (made.end(), damaged.begin(), damaged.end());
    return made;
}

double msSince (std::chrono::steady_clock::time_point t)
{
    return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count();
}
} // namespace

TEST ("audio files (0195, layer 1): a test set of every kind Kalibre reads, written by JUCE and read back by JUCE, timed")
{
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Audio File Set");
    const auto set = writeTestSet (folder);
    CHECK (set.size() > 100);

    AudioFormatManager fm;
    fm.registerBasicFormats();
    struct Kind { int files = 0; double openMs = 0, readMs = 0, middleMs = 0; int64 bytes = 0; };
    std::map<String, Kind> kinds;
    int readWhole = 0, refused = 0, damagedRead = 0;
    for (auto& m : set)
    {
        const auto kind = m.damaged ? String ("damaged") : m.file.getFileName().upToFirstOccurrenceOf ("-", false, false);
        auto& k = kinds[kind];
        ++k.files;
        k.bytes += m.file.getSize();
        auto t = std::chrono::steady_clock::now();
        std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (m.file));
        k.openMs += msSince (t);
        if (! r) { ++refused; continue; }
        if (m.damaged) { ++damagedRead; continue; }
        CHECK_EQ ((int) r->numChannels, m.channels);
        CHECK_EQ ((int) r->sampleRate, (int) m.rate);
        if (! m.file.hasFileExtension ("ogg")) CHECK_EQ ((int64) r->lengthInSamples, m.frames);   // Ogg pads its last page
        AudioBuffer<float> all ((int) r->numChannels, (int) r->lengthInSamples);
        t = std::chrono::steady_clock::now();
        if (r->read (&all, 0, (int) r->lengthInSamples, 0, true, true)) ++readWhole;
        k.readMs += msSince (t);
        AudioBuffer<float> second ((int) r->numChannels, (int) r->sampleRate);
        t = std::chrono::steady_clock::now();
        r->read (&second, 0, jmin ((int) r->sampleRate, (int) (r->lengthInSamples / 2)), r->lengthInSamples / 4, true, true);
        k.middleMs += msSince (t);
    }
    std::printf ("    %d files: %d read whole, %d refused, %d damaged ones JUCE still opens\n", (int) set.size(), readWhole, refused, damagedRead);
    for (auto& [name, k] : kinds)
        std::printf ("    %-8s %3d files %8.1f MB   open %7.2f ms   read %8.1f ms   a second from the middle %7.2f ms\n", name.toRawUTF8(),
                     k.files, (double) k.bytes / 1.0e6, k.openMs, k.readMs, k.middleMs);
    CHECK (refused >= 1);   // the empty file at least
}
