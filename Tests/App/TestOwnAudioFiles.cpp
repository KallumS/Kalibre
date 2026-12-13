/*
    Stage 4 (0195), layer 1: the audio files Kalibre reads, measured first;
    layer 2: Kalibre's own WAV and AIFF reader (kf::audio) proved against JUCE's.
    Layers 3 to 5: mapped reading; FLAC and Ogg; MP3, M4A and CAF through the system's decoder.

    A test set written by JUCE's own writers (nothing downloaded): WAV and AIFF
    at every depth Kalibre meets, 1 to 8 channels, 44.1 to 192 kHz, with loops,
    markers and tags; FLAC and Ogg; and files damaged on purpose. Each is read
    back by JUCE's readers, as Kalibre reads them today, and timed: these are
    the numbers Kalibre's own readers (layers 2 to 5) must match or beat, and
    the answers they must give, sample for sample.
*/

#include "Check.h"

#include "AudioFormats.h"
#include "Mp3Writer.h"

#include <juce_audio_formats/juce_audio_formats.h>


#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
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

//==============================================================================
// Layer 2: kf::audio's reader, file by file and sample by sample against JUCE's.

namespace
{
// What a reader reports, side by side.
std::string headerOf (const AudioFormatReader* r)
{
    if (r == nullptr) return "refused";
    return std::to_string (r->sampleRate) + " Hz, " + std::to_string (r->numChannels) + " ch, " + std::to_string (r->bitsPerSample)
         + " bits" + (r->usesFloatingPointData ? " float" : "") + ", " + std::to_string (r->lengthInSamples) + " frames";
}

std::string headerOf (const kf::audio::Reader* r)
{
    if (r == nullptr) return "refused";
    return std::to_string (r->sampleRate) + " Hz, " + std::to_string (r->numChannels) + " ch, " + std::to_string (r->bitsPerSample)
         + " bits" + (r->usesFloatingPointData ? " float" : "") + ", " + std::to_string (r->lengthInSamples) + " frames";
}

std::map<std::string, std::string> metadataOf (const AudioFormatReader& r)
{
    std::map<std::string, std::string> m;
    for (int i = 0; i < r.metadataValues.size(); ++i)
        m[r.metadataValues.getAllKeys()[i].toStdString()] = r.metadataValues.getAllValues()[i].toStdString();
    return m;
}

std::map<std::string, std::string> metadataOf (const kf::audio::Reader& r)
{
    std::map<std::string, std::string> m;
    for (auto& [k, v] : r.metadata) m[k.toStdString()] = v.toStdString();
    return m;
}

std::string differenceIn (const std::map<std::string, std::string>& a, const std::map<std::string, std::string>& b)
{
    for (auto& [k, v] : a)
    {
        auto it = b.find (k);
        if (it == b.end()) return "JUCE has \"" + k + "\" = \"" + v + "\", kf hasn't";
        if (it->second != v) return "\"" + k + "\": JUCE \"" + v + "\", kf \"" + it->second + "\"";
    }
    for (auto& [k, v] : b)
        if (a.find (k) == a.end()) return "kf has \"" + k + "\" = \"" + v + "\", JUCE hasn't";
    return {};
}

// The same stretch read by both, more channels asked for than the file has;
// empty when every float is the same, bit for bit.
std::string samplesDiffer (AudioFormatReader& j, kf::audio::Reader& k, int64 start, int num)
{
    const int channels = (int) jmin<unsigned int> (j.numChannels, 8) + 1;
    std::vector<std::vector<float>> a ((size_t) channels, std::vector<float> ((size_t) num, 7.0f));
    std::vector<std::vector<float>> b ((size_t) channels, std::vector<float> ((size_t) num, 7.0f));
    std::vector<float*> pa, pb;
    for (int c = 0; c < channels; ++c) { pa.push_back (a[(size_t) c].data()); pb.push_back (b[(size_t) c].data()); }
    const bool okA = j.read (pa.data(), channels, start, num);
    const bool okB = k.read (pb.data(), channels, start, num);
    if (okA != okB) return "read gave " + std::to_string (okA) + " and " + std::to_string (okB);
    for (int c = 0; c < channels; ++c)
        if (std::memcmp (a[(size_t) c].data(), b[(size_t) c].data(), sizeof (float) * (size_t) num) != 0)
            for (int i = 0; i < num; ++i)
                if (std::memcmp (&a[(size_t) c][(size_t) i], &b[(size_t) c][(size_t) i], sizeof (float)) != 0)
                    return "channel " + std::to_string (c) + ", frame " + std::to_string (start + i) + ": JUCE "
                         + std::to_string (a[(size_t) c][(size_t) i]) + ", kf " + std::to_string (b[(size_t) c][(size_t) i]);
    return {};
}

// Whether JUCE's AIFF reader reaches the sound chunk, walking the chunks as
// it does: it stops at a chunk longer than what's left of the file, a
// version or rate it can't take, or a compression it doesn't know. If it
// doesn't, it reads from a place it never set (whatever was in that memory),
// so only what's said about the file can be compared, not what's read.
bool juceFindsAiffSound (const std::string& b)
{
    auto be32 = [&b] (size_t at) { return at + 4 <= b.size() ? ((uint32) (uint8) b[at] << 24) | ((uint32) (uint8) b[at + 1] << 16) | ((uint32) (uint8) b[at + 2] << 8) | (uint32) (uint8) b[at + 3] : 0u; };
    auto is = [&b] (size_t at, const char* t) { return at + 4 <= b.size() && std::memcmp (b.data() + at, t, 4) == 0; };
    if (! is (0, "FORM") || ! (is (8, "AIFF") || is (8, "AIFC"))) return false;
    const int64 end = 8 + (int64) (int32) be32 (4);
    int64 at = 12;
    while (at < end && at < (int64) b.size())
    {
        const auto length = be32 ((size_t) at + 4);
        const int64 body = at + 8;
        if ((int64) length > (int64) b.size() - body) return false;
        if (is ((size_t) at, "SSND")) return true;
        if (is ((size_t) at, "FVER") && be32 ((size_t) body) != 0 && be32 ((size_t) body) != 0xa2805140u) return false;
        if (is ((size_t) at, "COMM"))
        {
            const auto byte0 = (uint8) (body + 8 < (int64) b.size() ? b[(size_t) body + 8] : 0);
            const auto byte1 = (uint8) (body + 9 < (int64) b.size() ? b[(size_t) body + 9] : 0);
            if ((byte0 & 0x80) != 0 || byte0 <= 0x3F || byte0 > 0x40 || (byte0 == 0x40 && byte1 > 0x1C)) return false;
            if (length > 18 && ! (is ((size_t) body + 18, "NONE") || is ((size_t) body + 18, "twos") || is ((size_t) body + 18, "sowt")
                                  || is ((size_t) body + 18, "fl32") || is ((size_t) body + 18, "FL32")))
                return false;
        }
        const int64 chunkEnd = body + length;
        at = chunkEnd + (chunkEnd & 1);
    }
    return false;
}

// Where JUCE's AIFF reader never reached the sound: Kalibre's reads silence.
std::string silentWhereNoSound (kf::audio::Reader& k)
{
    const int channels = (int) k.numChannels;
    const int num = (int) jmin<int64> (k.lengthInSamples, 200'000);
    if (channels <= 0 || num <= 0) return {};
    std::vector<std::vector<float>> b ((size_t) channels, std::vector<float> ((size_t) num, 7.0f));
    std::vector<float*> pb;
    for (auto& c : b) pb.push_back (c.data());
    k.read (pb.data(), channels, 0, num);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < num; ++i)
            if (b[(size_t) c][(size_t) i] != 0.0f)
                return "no sound chunk, but kf read " + std::to_string (b[(size_t) c][(size_t) i]) + " at frame " + std::to_string (i);
    return {};
}

// Everything both readers say about one file; empty when they agree.
std::string compareReaders (AudioFormatReader* j, kf::audio::Reader* k, bool readAll, const std::string& bytes)
{
    const bool aiffWithoutSound = j != nullptr && k != nullptr && j->getFormatName() == "AIFF file" && ! juceFindsAiffSound (bytes);
    if (headerOf (j) != headerOf (k) && ! aiffWithoutSound)
        return "JUCE: " + headerOf (j) + "; kf: " + headerOf (k);
    if (j == nullptr || k == nullptr) return {};
    if (j->getFormatName().toStdString() != k->formatName.toStdString()) return "named " + j->getFormatName().toStdString() + " and " + k->formatName.toStdString();
    if (auto d = differenceIn (metadataOf (*j), metadataOf (*k)); ! d.empty()) return "metadata: " + d;
    if (aiffWithoutSound) return silentWhereNoSound (*k);
    const auto length = j->lengthInSamples;
    if (readAll && length > 0 && length < 20'000'000)
        if (auto d = samplesDiffer (*j, *k, 0, (int) length); ! d.empty()) return d;
    for (const auto [start, num] : { std::pair<int64, int> { 0, 300 }, { -50, 200 }, { length - 120, 300 }, { length / 2, 257 }, { length + 10, 40 } })
        if (auto d = samplesDiffer (*j, *k, start, num); ! d.empty()) return d;
    return {};
}

std::string bytesOf (const File& f)
{
    MemoryBlock mb;
    f.loadFileAsData (mb);
    return mb.toString().isEmpty() && mb.getSize() == 0 ? std::string() : std::string ((const char*) mb.getData(), mb.getSize());
}
} // namespace

TEST ("audio files (0195, layer 2): every WAV and AIFF in the test set reads the same through Kalibre's own reader as JUCE's, tag for tag and sample for sample, and is timed")
{
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Audio File Set 2");
    const auto set = writeTestSet (folder);
    WavAudioFormat wav;
    AiffAudioFormat aiff;
    int compared = 0, opened = 0, mismatched = 0;
    struct Times { double juceOpen = 0, juceRead = 0, kfOpen = 0, kfRead = 0; int files = 0; };
    std::map<String, Times> times;
    for (auto& m : set)
    {
        const bool isWav = m.file.hasFileExtension ("wav"), isAiff = m.file.hasFileExtension ("aiff");
        if (! isWav && ! isAiff) continue;
        ++compared;
        auto& t = times[m.damaged ? String ("damaged") : String (isWav ? "wav" : "aiff")];
        ++t.files;

        auto clock = std::chrono::steady_clock::now();
        std::unique_ptr<AudioFormatReader> j (isWav ? wav.createReaderFor (m.file.createInputStream().release(), true)
                                                    : aiff.createReaderFor (m.file.createInputStream().release(), true));
        t.juceOpen += msSince (clock);
        clock = std::chrono::steady_clock::now();
        auto k = isWav ? kf::audio::Reader::openWav (m.file) : kf::audio::Reader::openAiff (m.file);
        t.kfOpen += msSince (clock);

        if (j != nullptr && k != nullptr && j->lengthInSamples > 0 && j->lengthInSamples < 20'000'000)
        {
            ++opened;
            AudioBuffer<float> a ((int) j->numChannels, (int) j->lengthInSamples), b ((int) k->numChannels, (int) k->lengthInSamples);
            clock = std::chrono::steady_clock::now();
            j->read (a.getArrayOfWritePointers(), a.getNumChannels(), 0, a.getNumSamples());
            t.juceRead += msSince (clock);
            clock = std::chrono::steady_clock::now();
            k->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples());
            t.kfRead += msSince (clock);
        }

        const auto d = compareReaders (j.get(), k.get(), true, bytesOf (m.file));
        if (! d.empty())
        {
            ++mismatched;
            std::printf ("    %s: %s\n", m.file.getFileName().toRawUTF8(), d.c_str());
        }
    }
    std::printf ("    %d WAV and AIFF files compared, %d opened by both, %d differ\n", compared, opened, mismatched);
    for (auto& [name, t] : times)
        std::printf ("    %-8s %3d files   JUCE open %7.2f ms read %8.1f ms   kf open %7.2f ms read %8.1f ms\n", name.toRawUTF8(),
                     t.files, t.juceOpen, t.juceRead, t.kfOpen, t.kfRead);
    CHECK (compared > 100);
    CHECK (opened > 90);
    CHECK_EQ (mismatched, 0);
    folder.deleteRecursively();
}

namespace
{
// Made-up files: written by JUCE's writers with tags chosen by chance, then
// often damaged by chance (cut, bytes changed, a chunk's size made wrong).
std::string madeUp (std::mt19937& rng, bool asAiff)
{
    auto pick = [&rng] (int n) { return (int) (rng() % (uint32) n); };
    const int channels = 1 + pick (3);
    const int bitsChoices[] = { 8, 16, 24, 32 };
    const int bits = bitsChoices[pick (4)];
    const bool asFloat = ! asAiff && bits == 32 && pick (2) == 0;
    const double rate = (double) (8000 + pick (190000));
    const int frames = pick (400);

    AudioBuffer<float> audio (channels, frames);
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < frames; ++i)
            audio.setSample (c, i, (float) ((int) (rng() % 20001) - 10000) / 9000.0f);   // a little past full scale, too

    const char* texts[] = { "", "Kalibre", "caf\xc3\xa9", "\xe2\x99\xab tune", "a b c", "12", "-3", "4.5",
                            "\xf0\x9f\x8e\xb9 keys", "ISRC:GBABC2600001", "x\xc3\xa9y\xc3\xa9z", "0" };
    const char* keys[] = { "bwav description", "bwav originator", "bwav originator ref", "bwav origination date",
                           "bwav origination time", "bwav time reference", "bwav coding history",
                           "NumSampleLoops", "Loop0Start", "Loop0End", "Loop0Type", "Loop1Start", "Loop1End", "Manufacturer",
                           "MidiUnityNote", "Detune", "Gain", "LowNote", "HighNote", "LowVelocity", "HighVelocity",
                           "NumCuePoints", "Cue0Identifier", "Cue0Offset", "Cue1Identifier", "Cue1Offset",
                           "NumCueLabels", "CueLabel0Identifier", "CueLabel0Text", "NumCueNotes", "CueNote0Identifier", "CueNote0Text",
                           "NumCueRegions", "CueRegion0Identifier", "CueRegion0SampleLength", "CueRegion0Text",
                           "IART", "INAM", "ICMT", "ICRD", "IGNR", "GENR", "ISRC", "ISFT", "TRCK", "IPRD", "YEAR",
                           "acid one shot", "acid root set", "acid root note", "acid beats", "acid denominator", "acid numerator",
                           "acid tempo", "acid stretch", "international standard recording code", "tracktion loop info",
                           "IXML_VERSION", "project", "category", "tempo", "notes", "apple one shot", "apple beats", "apple key" };
    std::unordered_map<String, String> meta;
    const int numTags = pick (3) == 0 ? 0 : pick (12);
    for (int i = 0; i < numTags; ++i)
    {
        const String key = keys[pick ((int) std::size (keys))];
        meta[key] = pick (2) == 0 ? String (pick (5000) - 100) : String::fromUTF8 (texts[pick ((int) std::size (texts))]);
    }

    MemoryBlock mb;
    {
        std::unique_ptr<OutputStream> out = std::make_unique<MemoryOutputStream> (mb, false);
        auto options = AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels)
                                                 .withBitsPerSample (bits).withMetadataValues (meta);
        if (asFloat) options = options.withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint);
        std::unique_ptr<AudioFormatWriter> w;
        if (asAiff) w = AiffAudioFormat().createWriterFor (out, options);
        else w = WavAudioFormat().createWriterFor (out, options);
        if (w != nullptr) w->writeFromAudioSampleBuffer (audio, 0, frames);
    }
    std::string bytes ((const char*) mb.getData(), mb.getSize());
    if (bytes.empty()) return bytes;

    switch (pick (6))
    {
        case 0: case 1: break;   // left whole
        case 2: bytes.resize ((size_t) pick ((int) bytes.size())); break;
        case 3: for (int i = pick (6) + 1; --i >= 0;) bytes[(size_t) pick ((int) bytes.size())] = (char) rng(); break;
        case 4:
        {
            // A chunk's size made wrong: the four bytes after a chunk's name.
            std::vector<size_t> at;
            for (size_t i = 12; i + 8 <= bytes.size(); ++i)
                if (std::isupper ((unsigned char) bytes[i]) || std::islower ((unsigned char) bytes[i]))
                    if (std::isalnum ((unsigned char) bytes[i + 1]) && std::isalnum ((unsigned char) bytes[i + 2])) at.push_back (i + 4);
            if (! at.empty())
            {
                const auto p = at[(size_t) pick ((int) at.size())];
                const uint32 v = pick (3) == 0 ? (uint32) rng() : (uint32) pick (200);
                std::memcpy (&bytes[p], &v, 4);
            }
            break;
        }
        default: bytes.resize ((size_t) std::max (0, (int) bytes.size() - pick (60))); break;
    }
    return bytes;
}
} // namespace

TEST ("audio files (0195, layer 2): thousands of made-up WAV and AIFF files, whole or damaged, read the same by Kalibre's own reader as by JUCE's")
{
    std::mt19937 rng (19502);
    int files = 0, opened = 0, mismatched = 0;
    for (int n = 0; n < 3000; ++n)
    {
        const bool asAiff = n % 3 == 2;
        const auto bytes = madeUp (rng, asAiff);
        ++files;
        auto* in = new MemoryInputStream (bytes.data(), bytes.size(), true);
        std::unique_ptr<AudioFormatReader> j (asAiff ? AiffAudioFormat().createReaderFor (in, true) : WavAudioFormat().createReaderFor (in, true));
        auto k = asAiff ? kf::audio::Reader::aiffFromBytes (bytes) : kf::audio::Reader::wavFromBytes (bytes);
        if (j != nullptr && k != nullptr) ++opened;
        const auto d = compareReaders (j.get(), k.get(), true, bytes);
        if (! d.empty() && ++mismatched <= 20)
            std::printf ("    file %d (%s, %d bytes): %s\n", n, asAiff ? "AIFF" : "WAV", (int) bytes.size(), d.c_str());
    }
    std::printf ("    %d made-up files, %d opened by both, %d differ\n", files, opened, mismatched);
    CHECK (opened > 1000);
    CHECK_EQ (mismatched, 0);
}

TEST ("audio files (0195, layer 2): text in tags reads as JUCE's does, as UTF-8, UTF-16 or Windows-1252")
{
    std::mt19937 rng (1952);
    const char* samples[] = { "", "a", "\xe9", "caf\xc3\xa9", "caf\xe9", "\xef\xbb\xbfhello", "\xff\xfeh\0i\0", "\xfe\xff\0h\0i",
                              "\xff\xfe\x3d\xd8\x00\xde", "ab\0cd", "\x80\x81\x9f", "\xc0\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80" };
    const int lengths[] = { 0, 1, 1, 5, 4, 8, 6, 6, 6, 5, 3, 2, 3, 4 };
    int checked = 0;
    for (size_t i = 0; i < std::size (samples); ++i)
    {
        CHECK_EQ (kf::audio::textFromData (samples[i], lengths[i]).toStdString(),
                  String::createStringFromData (samples[i], lengths[i]).toStdString());
        ++checked;
    }
    for (int n = 0; n < 20000; ++n)
    {
        std::string b ((size_t) (rng() % 12), '\0');
        for (auto& c : b) c = (char) (rng() % 4 == 0 ? (rng() % 0x80) : rng());
        if (rng() % 5 == 0 && b.size() >= 2) { b[0] = (char) 0xff; b[1] = (char) 0xfe; }
        const auto juce = String::createStringFromData (b.data(), (int) b.size()).toStdString();
        const auto own = kf::audio::textFromData (b.data(), (int) b.size()).toStdString();
        if (juce != own)
        {
            std::string hex;
            for (auto c : b) { char t[4]; std::snprintf (t, sizeof t, "%02x", (unsigned char) c); hex += t; }
            std::printf ("    %s: JUCE %zu bytes, kf %zu bytes\n", hex.c_str(), juce.size(), own.size());
            CHECK (juce == own);
            break;
        }
        ++checked;
    }
    CHECK (checked > 20000);
}

namespace
{
// One file written both ways, in pieces of the same sizes; empty when every byte matches.
struct WriterCounts { int juceWrote = 0, withTags = 0, toDisk = 0, bytes = 0; };

std::string writersDiffer (std::mt19937& rng, bool asAiff, bool toDisk, WriterCounts& counts)
{
    auto pick = [&rng] (int n) { return (int) (rng() % (uint32) n); };
    const int bitsChoices[] = { 8, 16, 24, 32 };
    const int bits = asAiff ? bitsChoices[pick (3)] : bitsChoices[pick (4)];
    const int channels = pick (5) == 0 ? 1 + pick (10) : 1 + pick (2);
    const double rates[] = { 44100, 48000, 88200, 96000, 192000, 22050, 8000, 11025.0, 44100.5 };
    const double rate = rates[pick ((int) std::size (rates))];
    const int formatChoice = pick (3);
    const int frames = pick (3000);

    std::vector<std::vector<float>> audio ((size_t) channels, std::vector<float> ((size_t) frames));
    for (auto& ch : audio)
        for (auto& x : ch)
            x = pick (50) == 0 ? (float) ((int) (rng() % 5) - 2) * 0.75f            // past full scale, and exactly on it
                               : (float) ((int) (rng() % 2000001) - 1000000) / 1000000.0f;

    const char* keys[] = { "bwav description", "bwav originator", "bwav originator ref", "bwav origination date",
                           "bwav origination time", "bwav time reference", "bwav coding history",
                           "NumSampleLoops", "Loop0Start", "Loop0End", "Loop0Type", "Loop1Start", "Loop1End", "Manufacturer",
                           "MidiUnityNote", "Detune", "Gain", "LowNote", "HighNote", "LowVelocity", "HighVelocity",
                           "NumCuePoints", "Cue0Identifier", "Cue0Offset", "Cue1Identifier", "Cue1Offset", "Cue0Order",
                           "NumCueLabels", "CueLabel0Identifier", "CueLabel0Text", "CueLabel1Identifier", "CueLabel1Text",
                           "NumCueNotes", "CueNote0Identifier", "CueNote0Text", "CueNote0TimeStamp",
                           "NumCueRegions", "CueRegion0Identifier", "CueRegion0SampleLength", "CueRegion0Text",
                           "IART", "INAM", "ICMT", "ICRD", "GENR", "ISRC", "ISFT", "TRCK", "IPRD", "YEAR", "CMNT",
                           "acid one shot", "acid root set", "acid root note", "acid beats", "acid denominator", "acid numerator",
                           "acid tempo", "acid stretch", "international standard recording code", "tracktion loop info",
                           "Loop0StartIdentifier", "Loop1EndIdentifier" };
    const char* texts[] = { "", "Kalibre", "caf\xc3\xa9", "\xe2\x99\xab tune", "12", "-3", "4.5", "120.5", "0", "1", "2", "3",
                            "\xf0\x9f\x8e\xb9 keys", "GBABC2600001", "a long description that runs on and on, past what some fields hold" };
    kf::audio::Metadata ours;
    std::unordered_map<String, String> theirs;
    const int numTags = pick (2) == 0 ? 0 : pick (14);
    for (int i = 0; i < numTags; ++i)
    {
        const std::string key = keys[pick ((int) std::size (keys))];
        const std::string value = pick (2) == 0 ? std::to_string (pick (300) - 20) : texts[pick ((int) std::size (texts))];
        ours[kf::String (key)] = kf::String (value);
        theirs[String (key)] = String::fromUTF8 (value.c_str());
    }

    // JUCE's.
    MemoryBlock mb;
    const auto file = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("kf-writer-test" + String (asAiff ? ".aiff" : ".wav"));
    {
        std::unique_ptr<OutputStream> out = std::make_unique<MemoryOutputStream> (mb, false);
        auto options = AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels)
                                                 .withBitsPerSample (bits).withMetadataValues (theirs);
        if (formatChoice == 1) options = options.withSampleFormat (AudioFormatWriterOptions::SampleFormat::integral);
        if (formatChoice == 2 && bits == 32) options = options.withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint);
        std::unique_ptr<AudioFormatWriter> w = asAiff ? AiffAudioFormat().createWriterFor (out, options) : WavAudioFormat().createWriterFor (out, options);
        if (w == nullptr) return {};
        ++counts.juceWrote;
        counts.withTags += numTags > 0 ? 1 : 0;
        counts.toDisk += toDisk ? 1 : 0;
        std::mt19937 pieces (rng());
        for (int done = 0; done < frames;)
        {
            const int n = std::min (frames - done, 1 + (int) (pieces() % 1500));
            std::vector<const float*> p;
            for (auto& ch : audio) p.push_back (ch.data() + done);
            p.push_back (nullptr);
            w->writeFromFloatArrays (p.data(), channels, n);
            if (pieces() % 4 == 0) w->flush();
            done += n;
        }
    }
    // Kalibre's.
    std::string bytes;
    {
        kf::audio::WriterOptions o;
        o.sampleRate = rate;
        o.numChannels = channels;
        o.bitsPerSample = bits;
        o.sampleFormat = formatChoice == 1 ? kf::audio::WriterOptions::SampleFormat::integral
                       : formatChoice == 2 && bits == 32 ? kf::audio::WriterOptions::SampleFormat::floatingPoint
                       : kf::audio::WriterOptions::SampleFormat::automatic;
        o.metadata = ours;
        std::unique_ptr<kf::audio::Writer> w;
        if (toDisk) w = asAiff ? kf::audio::Writer::aiff (file, o) : kf::audio::Writer::wav (file, o);
        else w = asAiff ? kf::audio::Writer::aiffInMemory (bytes, o) : kf::audio::Writer::wavInMemory (bytes, o);
        if (w == nullptr) return "kf refused what JUCE wrote";
        std::mt19937 pieces (rng() - 1);   // not the same split as JUCE's
        for (int done = 0; done < frames;)
        {
            const int n = std::min (frames - done, 1 + (int) (pieces() % 1500));
            std::vector<const float*> p;
            for (auto& ch : audio) p.push_back (ch.data() + done);
            w->write (p.data(), channels, n);
            if (pieces() % 4 == 0) w->flush();
            done += n;
        }
    }
    if (toDisk) { bytes = bytesOf (file); file.deleteFile(); }

    const std::string juce ((const char*) mb.getData(), mb.getSize());
    counts.bytes += (int) juce.size();
    if (juce == bytes) return {};
    size_t at = 0;
    while (at < juce.size() && at < bytes.size() && juce[at] == bytes[at]) ++at;
    char where[200];
    std::snprintf (where, sizeof where, "%s %d bits, %d ch, %g Hz, format %d, %d frames, %d tags: JUCE %zu bytes, kf %zu, first difference at %zu",
                   asAiff ? "AIFF" : "WAV", bits, channels, rate, formatChoice, frames, numTags, juce.size(), bytes.size(), at);
    return where;
}
} // namespace

TEST ("audio files (0195, layer 2): Kalibre's own writer writes WAV and AIFF byte for byte as JUCE's does, tags and all, to memory and to disk")
{
    std::mt19937 rng (19503);
    int written = 0, differ = 0;
    WriterCounts counts;
    for (int n = 0; n < 3000; ++n)
    {
        const auto d = writersDiffer (rng, n % 3 == 2, n % 50 == 0, counts);
        ++written;
        if (! d.empty() && ++differ <= 15) std::printf ("    case %d: %s\n", n, d.c_str());
    }
    std::printf ("    %d cases, %d written by JUCE (%d with tags, %d to disk, %.1f MB), %d differ\n", written, counts.juceWrote,
                 counts.withTags, counts.toDisk, counts.bytes / 1.0e6, differ);
    CHECK (counts.juceWrote > 2500);
    CHECK (counts.withTags > 1000);
    CHECK_EQ (differ, 0);
}

//==============================================================================
// Layer 3: read from the file mapped into memory, the same answers, timed.

namespace
{
// The Sounds tab's waveform scan (LibraryScanner): the loudest of each of
// 400 stretches, compared stretch by stretch.
std::string levelsDiffer (AudioFormatReader& j, kf::audio::Reader& k)
{
    const int channels = (int) jmin<unsigned int> (2, j.numChannels);
    const auto total = j.lengthInSamples;
    for (int i = 0; i < 400; ++i)
    {
        const auto from = total * i / 400 - (i == 399 ? 50 : 0);
        const auto count = total * (i + 1) / 400 - from + (i == 399 ? 100 : 0);   // past the end, too
        juce::Range<float> a[2];
        kf::audio::Reader::Levels b[2];
        j.readMaxLevels (from, count, a, channels);
        k.readMaxLevels (from, count, b, channels);
        for (int c = 0; c < channels; ++c)
            if (a[c].getStart() != b[c].lowest || a[c].getEnd() != b[c].highest)
                return "levels of stretch " + std::to_string (i) + ", channel " + std::to_string (c) + ": JUCE "
                     + std::to_string (a[c].getStart()) + " to " + std::to_string (a[c].getEnd()) + ", kf "
                     + std::to_string (b[c].lowest) + " to " + std::to_string (b[c].highest);
    }
    return {};
}
} // namespace

TEST ("audio files (0195, layer 3): every WAV and AIFF read from the file mapped into memory gives what JUCE's reader gives, waveform levels too, and is timed")
{
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Audio File Set 3");
    auto set = writeTestSet (folder);

    // Made-up files, whole and damaged, on disk this time so they can be mapped.
    std::mt19937 rng (19504);
    for (int n = 0; n < 300; ++n)
    {
        const bool asAiff = n % 3 == 2;
        const auto bytes = madeUp (rng, asAiff);
        if (bytes.empty()) continue;   // settings JUCE's writer refused
        const auto f = folder.getChildFile ("made-up-" + String (n) + (asAiff ? ".aiff" : ".wav"));
        f.replaceWithData (bytes.data(), bytes.size());
        set.push_back ({ f, 0, 0, 0, 0, true });
    }

    WavAudioFormat wav;
    AiffAudioFormat aiff;
    int compared = 0, mapped = 0, mismatched = 0;
    struct Times { double juce = 0, juceMapped = 0, kf = 0, kfMapped = 0; };
    Times whole, middle, waveform;
    double juceOpen = 0, kfOpen = 0;
    for (auto& m : set)
    {
        const bool isWav = m.file.hasFileExtension ("wav"), isAiff = m.file.hasFileExtension ("aiff");
        if (! isWav && ! isAiff) continue;
        ++compared;
        AudioFormat& format = isWav ? static_cast<AudioFormat&> (wav) : aiff;

        auto clock = std::chrono::steady_clock::now();
        std::unique_ptr<AudioFormatReader> j (format.createReaderFor (m.file.createInputStream().release(), true));
        juceOpen += msSince (clock);
        clock = std::chrono::steady_clock::now();
        auto k = kf::audio::Reader::openMapped (m.file);
        kfOpen += msSince (clock);
        if (k != nullptr && ! k->isMapped()) { ++mismatched; std::printf ("    %s: opened but not mapped\n", m.file.getFileName().toRawUTF8()); }
        if (k != nullptr && k->formatName.toStdString() != (isWav ? "WAV file" : "AIFF file")) k.reset();   // a WAV named .aiff: as JUCE's one format would
        if (k != nullptr) ++mapped;

        auto d = compareReaders (j.get(), k.get(), true, bytesOf (m.file));
        if (d.empty() && j != nullptr && k != nullptr && j->lengthInSamples > 0 && j->lengthInSamples < 20'000'000
            && (j->getFormatName() != "AIFF file" || juceFindsAiffSound (bytesOf (m.file))))
            d = levelsDiffer (*j, *k);
        if (! d.empty() && ++mismatched <= 20) std::printf ("    %s: %s\n", m.file.getFileName().toRawUTF8(), d.c_str());

        // Timed on the test set's whole files: each way read whole, a second
        // from the middle, and the waveform scan.
        if (m.damaged || j == nullptr || k == nullptr) continue;
        std::unique_ptr<MemoryMappedAudioFormatReader> jm (isWav ? wav.createMemoryMappedReader (m.file) : aiff.createMemoryMappedReader (m.file));
        auto ks = kf::audio::Reader::open (m.file);
        if (jm == nullptr || ks == nullptr) continue;
        const int frames = (int) j->lengthInSamples, chans = (int) j->numChannels;
        AudioBuffer<float> buffer (chans, frames);
        auto time = [&] (auto&& fn) { const auto t0 = std::chrono::steady_clock::now(); fn(); return msSince (t0); };
        whole.juce += time ([&] { j->read (buffer.getArrayOfWritePointers(), chans, 0, frames); });
        whole.juceMapped += time ([&] { jm->mapEntireFile(); jm->read (buffer.getArrayOfWritePointers(), chans, 0, frames); });
        whole.kf += time ([&] { ks->read (buffer.getArrayOfWritePointers(), chans, 0, frames); });
        whole.kfMapped += time ([&] { k->read (buffer.getArrayOfWritePointers(), chans, 0, frames); });
        const int second = jmin (frames / 2, (int) j->sampleRate);
        middle.juce += time ([&] { j->read (buffer.getArrayOfWritePointers(), chans, frames / 4, second); });
        middle.juceMapped += time ([&] { jm->read (buffer.getArrayOfWritePointers(), chans, frames / 4, second); });
        middle.kf += time ([&] { ks->read (buffer.getArrayOfWritePointers(), chans, frames / 4, second); });
        middle.kfMapped += time ([&] { k->read (buffer.getArrayOfWritePointers(), chans, frames / 4, second); });
        const int levelChannels = jmin (2, chans);
        auto scan = [&] (auto& reader, auto* levels)
        {
            for (int i = 0; i < 400; ++i) reader.readMaxLevels ((int64) frames * i / 400, (int64) frames * (i + 1) / 400 - (int64) frames * i / 400, levels, levelChannels);
        };
        juce::Range<float> jr[2];
        kf::audio::Reader::Levels kr[2];
        waveform.juce += time ([&] { scan (*j, jr); });
        waveform.juceMapped += time ([&] { scan (*jm, jr); });
        waveform.kf += time ([&] { scan (*ks, kr); });
        waveform.kfMapped += time ([&] { scan (*k, kr); });
    }
    std::printf ("    %d files compared, %d mapped by kf, %d differ; opening: JUCE %.2f ms, kf mapped %.2f ms\n", compared, mapped, mismatched, juceOpen, kfOpen);
    for (auto [name, t] : { std::pair<const char*, Times> { "read whole", whole }, { "a second from the middle", middle }, { "waveform scan", waveform } })
        std::printf ("    %-26s JUCE %8.1f ms   JUCE mapped %8.1f ms   kf %8.1f ms   kf mapped %8.1f ms\n", name, t.juce, t.juceMapped, t.kf, t.kfMapped);
    CHECK (compared > 400);
    CHECK (mapped > 300);
    CHECK_EQ (mismatched, 0);
    CHECK (whole.kfMapped < whole.juce);
    folder.deleteRecursively();
}

//==============================================================================
// Layer 4: FLAC and Ogg Vorbis through Kalibre's own copy of the decoders.

namespace
{
// Reads in a random order, both readers given the same ones in turn, so
// their buffers and seeks are tried as playing and scrubbing would:
// onwards, back, before the start, past the end, long and short.
std::string randomReadsDiffer (AudioFormatReader& j, kf::audio::Reader& k, std::mt19937& rng, int reads)
{
    auto pick = [&rng] (int n) { return n <= 0 ? 0 : (int) (rng() % (uint32) n); };
    const auto length = (int) jmin<int64> (j.lengthInSamples, 50'000'000);
    int64 next = 0;
    for (int i = 0; i < reads; ++i)
    {
        int64 start;
        switch (pick (5))
        {
            case 0: case 1: start = next; break;                            // onwards
            case 2: start = pick (length + 200) - 100; break;               // anywhere
            case 3: start = next - pick (5000); break;                      // a little back
            default: start = length - pick (300); break;                    // near the end
        }
        const int num = 1 + (pick (4) == 0 ? pick (20000) : pick (700));
        if (auto d = samplesDiffer (j, k, start, num); ! d.empty())
            return "read " + std::to_string (i) + " (" + std::to_string (start) + ", " + std::to_string (num) + "): " + d;
        next = start + num;
    }
    return {};
}

// A FLAC or Ogg file written by JUCE's writer with settings chosen by
// chance, and sometimes damaged; empty when JUCE wouldn't write it.
std::string madeUpCompressed (std::mt19937& rng, bool asFlac)
{
    auto pick = [&rng] (int n) { return (int) (rng() % (uint32) n); };
    const int channels = pick (4) == 0 ? 1 + pick (8) : 1 + pick (2);
    const int bits = asFlac ? (pick (2) == 0 ? 16 : 24) : 16;
    const double rates[] = { 44100, 48000, 96000, 22050, 32000, 8000, 192000 };
    const double rate = rates[pick ((int) std::size (rates))];
    const int frames = pick (4) == 0 ? pick (200) : pick (60000);

    AudioBuffer<float> audio (channels, frames);
    for (int c = 0; c < channels; ++c)
    {
        const double f = 50.0 + pick (5000);
        for (int i = 0; i < frames; ++i)
            audio.setSample (c, i, pick (8) == 0 ? (float) ((int) (rng() % 20001) - 10000) / 9000.0f
                                                 : (float) (0.6 * std::sin (2.0 * 3.14159265358979 * f * i / rate)));
    }

    std::unordered_map<String, String> meta;
    if (! asFlac && pick (2) == 0)
    {
        const char* keys[] = { "encoder", "id3title", "id3artist", "id3album", "id3comment", "id3date", "id3genre", "id3trackNumber" };
        const char* texts[] = { "Kalibre", "caf\xc3\xa9", "\xe2\x99\xab tune", "12", "", "\xf0\x9f\x8e\xb9 keys" };
        for (int i = pick (5); --i >= 0;)
            meta[keys[pick ((int) std::size (keys))]] = String::fromUTF8 (texts[pick ((int) std::size (texts))]);
    }

    MemoryBlock mb;
    {
        std::unique_ptr<OutputStream> out = std::make_unique<MemoryOutputStream> (mb, false);
        auto options = AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels).withBitsPerSample (bits)
                                                 .withMetadataValues (meta).withQualityOptionIndex (pick (asFlac ? 9 : 11));
        std::unique_ptr<AudioFormatWriter> w = asFlac ? FlacAudioFormat().createWriterFor (out, options)
                                                      : OggVorbisAudioFormat().createWriterFor (out, options);
        if (w == nullptr) return {};
        w->writeFromAudioSampleBuffer (audio, 0, frames);
    }
    std::string bytes ((const char*) mb.getData(), mb.getSize());
    if (bytes.empty()) return bytes;

    switch (pick (6))
    {
        case 0: case 1: case 2: break;   // left whole
        case 3: bytes.resize ((size_t) pick ((int) bytes.size())); break;
        case 4: for (int i = pick (6) + 1; --i >= 0;) bytes[(size_t) pick ((int) bytes.size())] = (char) rng(); break;
        default: bytes.resize ((size_t) std::max (0, (int) bytes.size() - pick (300))); break;
    }
    return bytes;
}
} // namespace

TEST ("audio files (0195, layer 4): every FLAC and Ogg file in the test set reads the same through Kalibre's own decoders as JUCE's, in any order, and is timed")
{
    CHECK (kf::audio::Reader::hasCodecs());
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Audio File Set 4");
    const auto set = writeTestSet (folder);
    FlacAudioFormat flac;
    OggVorbisAudioFormat ogg;
    std::mt19937 rng (19505);
    int compared = 0, opened = 0, mismatched = 0;
    struct Times { double juceOpen = 0, juceRead = 0, juceMiddle = 0, kfOpen = 0, kfRead = 0, kfMiddle = 0; int files = 0; };
    std::map<String, Times> times;
    for (auto& m : set)
    {
        const bool isFlac = m.file.hasFileExtension ("flac"), isOgg = m.file.hasFileExtension ("ogg");
        if (! isFlac && ! isOgg) continue;
        ++compared;
        AudioFormat& format = isFlac ? static_cast<AudioFormat&> (flac) : ogg;
        auto clock = std::chrono::steady_clock::now();
        std::unique_ptr<AudioFormatReader> j (format.createReaderFor (m.file.createInputStream().release(), true));
        const double juceOpen = msSince (clock);
        clock = std::chrono::steady_clock::now();
        auto k = isFlac ? kf::audio::Reader::openFlac (m.file) : kf::audio::Reader::openOgg (m.file);
        const double kfOpen = msSince (clock);
        if (j != nullptr && k != nullptr) ++opened;

        auto d = compareReaders (j.get(), k.get(), true, bytesOf (m.file));
        if (d.empty() && j != nullptr && k != nullptr)
        {
            if (auto any = kf::audio::Reader::open (m.file); any == nullptr || any->formatName != k->formatName)
                d = "open() didn't find it a " + k->formatName.toStdString();
            else if (auto r = randomReadsDiffer (*j, *k, rng, 60); ! r.empty())
                d = r;
            else if (j->lengthInSamples < 2'000'000)
                d = levelsDiffer (*j, *k);
        }
        if (! d.empty() && ++mismatched <= 20) std::printf ("    %s: %s\n", m.file.getFileName().toRawUTF8(), d.c_str());

        if (m.damaged || j == nullptr || k == nullptr) continue;
        // Timed on fresh readers: read whole, then a second from the middle.
        std::unique_ptr<AudioFormatReader> jt (format.createReaderFor (m.file.createInputStream().release(), true));
        auto kt = isFlac ? kf::audio::Reader::openFlac (m.file) : kf::audio::Reader::openOgg (m.file);
        const int frames = (int) jt->lengthInSamples, chans = (int) jt->numChannels;
        AudioBuffer<float> buffer (chans, jmax (1, frames));
        auto time = [&] (auto&& fn) { const auto t0 = std::chrono::steady_clock::now(); fn(); return msSince (t0); };
        auto& t = times[isFlac ? "flac" : "ogg"];
        ++t.files;
        t.juceOpen += juceOpen;
        t.kfOpen += kfOpen;
        t.juceRead += time ([&] { jt->read (buffer.getArrayOfWritePointers(), chans, 0, frames); });
        t.kfRead += time ([&] { kt->read (buffer.getArrayOfWritePointers(), chans, 0, frames); });
        const int second = jmin (frames / 2, (int) jt->sampleRate);
        t.juceMiddle += time ([&] { jt->read (buffer.getArrayOfWritePointers(), chans, frames / 4, second); });
        t.kfMiddle += time ([&] { kt->read (buffer.getArrayOfWritePointers(), chans, frames / 4, second); });
    }
    std::printf ("    %d FLAC and Ogg files compared, %d opened by both, %d differ\n", compared, opened, mismatched);
    for (auto& [kind, t] : times)
        std::printf ("    %-5s %3d files   JUCE open %7.2f ms read %8.1f ms middle %7.1f ms   kf open %7.2f ms read %8.1f ms middle %7.1f ms\n",
                     kind.toRawUTF8(), t.files, t.juceOpen, t.juceRead, t.juceMiddle, t.kfOpen, t.kfRead, t.kfMiddle);
    CHECK (compared >= 20);
    CHECK (opened >= 20);
    CHECK_EQ (mismatched, 0);
    folder.deleteRecursively();
}

TEST ("audio files (0195, layer 4): hundreds of made-up FLAC and Ogg files, whole or damaged, decode the same by Kalibre's own decoders as by JUCE's")
{
    std::mt19937 rng (19506);
    FlacAudioFormat flac;
    OggVorbisAudioFormat ogg;
    int made = 0, opened = 0, mismatched = 0;
    for (int n = 0; n < 500; ++n)
    {
        const bool asFlac = n % 5 < 3;
        const auto bytes = madeUpCompressed (rng, asFlac);
        if (bytes.empty()) continue;
        ++made;
        std::unique_ptr<AudioFormatReader> j ((asFlac ? static_cast<AudioFormat&> (flac) : ogg)
                                                  .createReaderFor (new MemoryInputStream (bytes.data(), bytes.size(), false), true));
        auto k = asFlac ? kf::audio::Reader::flacFromBytes (bytes) : kf::audio::Reader::oggFromBytes (bytes);
        if (j != nullptr && k != nullptr) ++opened;
        auto d = compareReaders (j.get(), k.get(), true, bytes);
        if (d.empty() && j != nullptr && k != nullptr) d = randomReadsDiffer (*j, *k, rng, 25);
        if (! d.empty() && ++mismatched <= 15) std::printf ("    case %d (%s, %zu bytes): %s\n", n, asFlac ? "FLAC" : "Ogg", bytes.size(), d.c_str());
    }
    std::printf ("    %d made-up files, %d opened by both, %d differ\n", made, opened, mismatched);
    CHECK (made > 450);
    CHECK (opened > 300);
    CHECK_EQ (mismatched, 0);
}

//==============================================================================
// Layer 5: MP3, M4A, Apple Lossless, CAF and the rest, through the system's
// own decoder (Core Audio on the Mac, Windows Media on Windows), against
// JUCE's CoreAudioFormat and WindowsMediaAudioFormat.
#if JUCE_MAC || JUCE_WINDOWS
namespace
{
std::unique_ptr<AudioFormat> systemFormat()
{
   #if JUCE_MAC
    return std::make_unique<CoreAudioFormat>();
   #else
    return std::make_unique<WindowsMediaAudioFormat>();
   #endif
}

// The system's kinds for the set: MP3s by Kalibre's own MP3 writer (shine),
// and on the Mac what afconvert makes from the set's WAVs; some damaged.
std::vector<Made> writeSystemSet (const File& folder, const std::vector<Made>& set)
{
    std::vector<Made> made;
    for (auto& m : set)
    {
        if (m.damaged || ! m.file.hasFileExtension ("wav") || m.bits != 16) continue;
        std::unique_ptr<AudioFormatReader> r (WavAudioFormat().createReaderFor (m.file.createInputStream().release(), true));
        if (r == nullptr) continue;
        const auto stem = m.file.getFileNameWithoutExtension().fromFirstOccurrenceOf ("-", false, false);
        if (m.channels <= 2)
        {
            AudioBuffer<float> audio ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&audio, 0, audio.getNumSamples(), 0, true, true);
            String error;
            const auto mp3 = folder.getChildFile ("mp3-" + stem + ".mp3");
            if (kal::writeMp3 (mp3, audio, r->sampleRate, kal::Metadata { "Test", "Kalibre", "", "", "", "", 2026, 1 }, 320, error))
                made.push_back ({ mp3, m.channels, 16, m.rate, m.frames });
        }
       #if JUCE_MAC
        struct Kind { const char* ext; StringArray args; int maxChannels; };
        const Kind kinds[] = {
            { "m4a",  { "-f", "m4af", "-d", "aac" }, 2 },
            { "alac.m4a", { "-f", "m4af", "-d", "alac" }, 8 },
            { "aac",  { "-f", "adts", "-d", "aac" }, 2 },
            { "aac.caf", { "-f", "caff", "-d", "aac" }, 2 },
            { "caf",  { "-f", "caff", "-d", "BEI16" }, 8 },
        };
        for (auto& k : kinds)
        {
            if (m.channels > k.maxChannels || m.rate > 96000) continue;
            const auto out = folder.getChildFile (String (k.ext).upToFirstOccurrenceOf (".", false, false) + "-" + stem + "." + k.ext);
            StringArray args { "/usr/bin/afconvert" };
            args.addArray (k.args);
            if (m.channels == 6) args.addArray ({ "-l", String (k.ext) == "caf" ? "MPEG_5_1_C" : "MPEG_5_1_A" });
            if (m.channels == 8) args.addArray ({ "-l", String (k.ext) == "caf" ? "Atmos_5_1_2" : "MPEG_7_1_C" });
            args.addArray ({ m.file.getFullPathName(), out.getFullPathName() });
            ChildProcess p;
            if (p.start (args) && p.waitForProcessToFinish (60000) && p.getExitCode() == 0 && out.existsAsFile())
                made.push_back ({ out, m.channels, 16, m.rate, m.frames });
        }
       #endif
    }
    std::vector<Made> damaged;
    for (auto& m : made)
    {
        if (m.channels != 2 || m.rate != 44100) continue;
        MemoryBlock bytes;
        m.file.loadFileAsData (bytes);
        const auto stem = m.file.getFileNameWithoutExtension();
        const auto ext = m.file.getFileExtension();
        const auto cut = folder.getChildFile ("damaged-cut-" + stem + ext);
        cut.replaceWithData (bytes.getData(), bytes.getSize() * 2 / 3);
        damaged.push_back ({ cut, m.channels, m.bits, m.rate, m.frames, true });
        const auto head = folder.getChildFile ("damaged-header-" + stem + ext);
        head.replaceWithData (bytes.getData(), jmin<size_t> (bytes.getSize(), 300));
        damaged.push_back ({ head, m.channels, m.bits, m.rate, m.frames, true });
    }
    made.insert (made.end(), damaged.begin(), damaged.end());
    return made;
}
} // namespace
#endif

TEST ("audio files (0195, layer 5): every MP3, M4A, Apple Lossless, AAC and CAF in the test set reads the same through the system's own decoder as JUCE's, in any order, and is timed")
{
   #if JUCE_MAC || JUCE_WINDOWS
    CHECK (kf::audio::Reader::hasSystemDecoder());
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Audio File Set 5");
    const auto set = writeSystemSet (folder, writeTestSet (folder));
    auto format = systemFormat();
    std::mt19937 rng (19507);
    int compared = 0, opened = 0, juceOpened = 0, mismatched = 0;
    struct Times { double juceOpen = 0, juceRead = 0, juceMiddle = 0, kfOpen = 0, kfRead = 0, kfMiddle = 0; int files = 0; };
    std::map<String, Times> times;
    for (auto& m : set)
    {
        ++compared;
        auto clock = std::chrono::steady_clock::now();
        std::unique_ptr<AudioFormatReader> j (format->createReaderFor (m.file.createInputStream().release(), true));
        if (j != nullptr) ++juceOpened;
        const double juceOpen = msSince (clock);
        clock = std::chrono::steady_clock::now();
        auto k = kf::audio::Reader::openSystem (m.file);
        const double kfOpen = msSince (clock);
        if (j != nullptr && k != nullptr) ++opened;

        auto d = compareReaders (j.get(), k.get(), true, bytesOf (m.file));
        if (d.empty() && j != nullptr && k != nullptr)
            d = randomReadsDiffer (*j, *k, rng, 60);
        if (! d.empty() && ++mismatched <= 20) std::printf ("    %s: %s\n", m.file.getFileName().toRawUTF8(), d.c_str());

        if (m.damaged || j == nullptr || k == nullptr) continue;
        std::unique_ptr<AudioFormatReader> jt (format->createReaderFor (m.file.createInputStream().release(), true));
        auto kt = kf::audio::Reader::openSystem (m.file);
        const int frames = (int) jt->lengthInSamples, chans = (int) jt->numChannels;
        AudioBuffer<float> buffer (chans, jmax (1, frames));
        auto time = [&] (auto&& fn) { const auto t0 = std::chrono::steady_clock::now(); fn(); return msSince (t0); };
        auto& t = times[m.file.getFileName().upToFirstOccurrenceOf ("-", false, false)];
        ++t.files;
        t.juceOpen += juceOpen;
        t.kfOpen += kfOpen;
        t.juceRead += time ([&] { jt->read (buffer.getArrayOfWritePointers(), chans, 0, frames); });
        t.kfRead += time ([&] { kt->read (buffer.getArrayOfWritePointers(), chans, 0, frames); });
        const int second = jmin (frames / 2, (int) jt->sampleRate);
        t.juceMiddle += time ([&] { jt->read (buffer.getArrayOfWritePointers(), chans, frames / 4, second); });
        t.kfMiddle += time ([&] { kt->read (buffer.getArrayOfWritePointers(), chans, frames / 4, second); });
    }
    std::printf ("    %d files compared, %d opened by both, %d differ\n", compared, opened, mismatched);
    for (auto& [kind, t] : times)
        std::printf ("    %-5s %3d files   JUCE open %7.2f ms read %8.1f ms middle %7.1f ms   kf open %7.2f ms read %8.1f ms middle %7.1f ms\n",
                     kind.toRawUTF8(), t.files, t.juceOpen, t.juceRead, t.juceMiddle, t.kfOpen, t.kfRead, t.kfMiddle);
   #if JUCE_MAC
    CHECK (opened >= 50);   // 50 whole files in the set; some damaged ones open too
   #else
    // Windows Server (CI's) may be without Windows Media's Wmvcore.dll: then
    // JUCE's opens nothing either, and only "the same" can be checked.
    if (juceOpened == 0) std::printf ("    Windows Media isn't on this machine: neither opened anything\n");
    else CHECK (opened >= 8);
   #endif
    CHECK_EQ (mismatched, 0);
    folder.deleteRecursively();
   #else
    // Linux has no decoder of its own: nothing is opened this way.
    CHECK (! kf::audio::Reader::hasSystemDecoder());
    CHECK (kf::audio::Reader::systemFromBytes (std::string (4096, 'x')) == nullptr);
   #endif
}

#if JUCE_MAC
namespace
{
void putBE32 (std::string& s, uint32 v) { for (int i = 3; i >= 0; --i) s.push_back ((char) (v >> (i * 8))); }
void putBE64 (std::string& s, int64 v) { for (int i = 7; i >= 0; --i) s.push_back ((char) ((uint64) v >> (i * 8))); }
void putBE16 (std::string& s, uint16 v) { s.push_back ((char) (v >> 8)); s.push_back ((char) v); }
void chunk (std::string& s, const char* type, const std::string& body) { s.append (type, 4); putBE64 (s, (int64) body.size()); s += body; }

std::string vlv (uint32 v)
{
    std::string out (1, (char) (v & 0x7f));
    while ((v >>= 7) != 0) out.insert (out.begin(), (char) ((v & 0x7f) | 0x80));
    return out;
}

// Text as a CAF tag: mostly words, sometimes accents, sometimes bytes that aren't UTF-8.
std::string madeUpText (std::mt19937& rng)
{
    const char* words[] = { "tempo", "TEMPO", "artist", "Kalibre", "caf\xc3\xa9", "key signature", "time signature",
                            "\xe2\x99\xab", "approximate duration in seconds", "", "120", "edit count", "\xff\xfe bad", "a\xc3" };
    std::string s = words[rng() % std::size (words)];
    if (rng() % 4 == 0) s += words[rng() % std::size (words)];
    return s;
}

// A standard MIDI file with tempo, time and key events among notes and
// controllers, as a "midi" chunk holds; sometimes one JUCE won't read.
std::string madeUpMidi (std::mt19937& rng)
{
    auto pick = [&rng] (int n) { return (int) (rng() % (uint32) n); };
    const int numTracks = 1 + pick (3);
    const int fileType = pick (8) == 0 ? pick (4) : (numTracks == 1 ? 0 : 1);
    std::string out;
    if (pick (10) == 0) { out += "RIFF"; putBE32 (out, 1234); out += "RMIDdata"; }
    out += "MThd";
    putBE32 (out, pick (10) == 0 ? 8 : 6);
    putBE16 (out, (uint16) fileType);
    putBE16 (out, (uint16) numTracks);
    putBE16 (out, (uint16) (pick (2) == 0 ? 480 : 960));
    for (int t = 0; t < numTracks; ++t)
    {
        std::string track;
        for (int e = pick (30); --e >= 0;)
        {
            track += vlv (pick (3) == 0 ? 0 : (uint32) pick (pick (10) == 0 ? 100000 : 2000));
            switch (pick (9))
            {
                case 0: { const int us = pick (10) == 0 ? pick (3) : 300000 + pick (900000);
                          track += "\xff\x51\x03"; track.push_back ((char) (us >> 16)); track.push_back ((char) (us >> 8)); track.push_back ((char) us); break; }
                case 1: track += "\xff\x58\x04"; track.push_back ((char) (1 + pick (12))); track.push_back ((char) pick (6)); track += std::string ("\x18\x08", 2); break;
                case 2: track += "\xff\x59\x02"; track.push_back ((char) (pick (8) == 0 ? pick (40) - 20 : pick (15) - 7)); track.push_back ((char) (pick (3) == 0)); break;
                case 3: { const auto text = madeUpText (rng); track += "\xff\x01" + vlv ((uint32) text.size()) + text; break; }
                case 4: { const std::string data (1 + (size_t) pick (6), '\x10'); track += "\xf0" + vlv ((uint32) data.size() + 1) + data + "\xf7"; break; }
                case 5: track.push_back ((char) (0xc0 | pick (16))); track.push_back ((char) pick (128)); break;
                default:
                    if (pick (3) != 0) track.push_back ((char) (0x80 | (pick (3) << 4) | pick (16)));   // else running status
                    track.push_back ((char) pick (128));
                    track.push_back ((char) pick (128));
                    break;
            }
        }
        track += std::string ("\x00\xff\x2f\x00", 4);
        out += pick (20) == 0 ? "XTrk" : "MTrk";
        putBE32 (out, (uint32) track.size());
        out += track;
    }
    if (pick (12) == 0) out += "junk";
    if (pick (12) == 0) out.resize ((size_t) pick ((int) out.size() + 1));
    return out;
}

// A CAF of plain samples with tags, a channel order and a tempo map chosen
// by chance, as Logic's Apple Loops and other programs write; sometimes damaged.
std::string madeUpCaf (std::mt19937& rng)
{
    auto pick = [&rng] (int n) { return (int) (rng() % (uint32) n); };
    const int channels = pick (3) == 0 ? 1 + pick (12) : 1 + pick (2);
    const int bits = pick (3) == 0 ? 32 : (pick (2) == 0 ? 16 : 24);
    const bool isFloat = bits == 32 && pick (2) == 0, little = pick (2) == 0;
    const double rates[] = { 44100, 48000, 96000, 22050, 8000 };
    const int frames = pick (5) == 0 ? pick (50) : pick (30000);

    std::string s = "caff";
    putBE16 (s, 1);
    putBE16 (s, 0);
    {
        std::string desc;
        double rate = rates[pick ((int) std::size (rates))];
        uint64 rateBits;
        std::memcpy (&rateBits, &rate, 8);
        putBE64 (desc, (int64) rateBits);
        desc += "lpcm";
        putBE32 (desc, (isFloat ? 1u : 0u) | (little ? 2u : 0u));
        putBE32 (desc, (uint32) (channels * bits / 8));
        putBE32 (desc, 1);
        putBE32 (desc, (uint32) channels);
        putBE32 (desc, (uint32) bits);
        chunk (s, "desc", desc);
    }

    auto addTagChunks = [&]
    {
        switch (pick (6))
        {
            case 0:
            {
                std::string info;
                const int n = pick (5);
                putBE32 (info, (uint32) n);
                for (int i = 0; i < n; ++i) { info += madeUpText (rng); info.push_back (0); info += madeUpText (rng); info.push_back (0); }
                chunk (s, "info", info);
                break;
            }
            case 1:
            {
                std::string uuid = pick (4) == 0 ? std::string (16, 'u')
                                                 : std::string ("\x29\x81\x92\x73\xB5\xBF\x4A\xEF\xB7\x8D\x62\xD1\xEF\x90\xBB\x2C", 16);
                const int n = pick (4);
                putBE32 (uuid, (uint32) (n + pick (3)));
                for (int i = 0; i < n; ++i) { uuid += madeUpText (rng); uuid.push_back (0); uuid += madeUpText (rng); uuid.push_back (0); }
                chunk (s, "uuid", uuid);
                break;
            }
            case 2: case 3: chunk (s, "midi", madeUpMidi (rng)); break;
            case 4: chunk (s, "free", std::string ((size_t) pick (40), '\0')); break;
            default: break;
        }
    };
    for (int i = pick (4); --i >= 0;) addTagChunks();

    if (pick (3) != 0)   // a channel order
    {
        // Core Audio's kAudioChannelLayoutTag_ numbers (CoreAudioTypes.h, whose AudioBuffer clashes with JUCE's here):
        // Mono, Stereo, MPEG 5.1 A, C and D, AudioUnit 6.0, MPEG 7.1 C, DTS 6.0 A, Atmos 5.1.2 and 7.1.4,
        // Ambisonic B, MidSide, SMPTE DTV, AAC 6.0, DTS 8.1 B, EAC3 7.1 H, Quadraphonic, TMH 10.2, Emagic 7.1.
        static const uint32 tags[] = { 0x00640001u, 0x00650002u, 0x00790006u, 0x007b0006u, 0x007c0006u, 0x008b0006u, 0x00800008u,
                                       0x00aa0006u, 0x00c20008u, 0x00c0000cu, 0x006b0004u, 0x00680002u, 0x00820008u, 0x008d0006u,
                                       0x00b50009u, 0x00a70008u, 0x006c0004u, 0x00910010u, 0x00810008u };
        constexpr uint32 useBitmap = 0x00010000u, useDescriptions = 0, discreteInOrder = 0x00930000u;
        std::string chan;
        uint32 tag;
        std::vector<uint32> labels;
        uint32 bitmap = 0;
        switch (pick (6))
        {
            case 0: tag = useBitmap; bitmap = (uint32) rng() & (pick (2) == 0 ? 0x3fu : 0x3ffffu); break;
            case 1:
            {
                tag = useDescriptions;
                // Left, Right, Center, LFE, Ls, Rs, Mono, Rear Surround Left, Top Back Center, Ambisonic W,
                // Discrete 0 and 7, Unknown, and a number Core Audio hasn't.
                static const uint32 choices[] = { 1, 2, 3, 4, 5, 6, 0x2a, 0x21, 0x11, 0xc8, 0x10000, 0x10007, 0xffffffffu, 9999 };
                for (int i = 0; i < channels; ++i) labels.push_back (choices[pick ((int) std::size (choices))]);
                break;
            }
            case 2: tag = discreteInOrder | (uint32) channels; break;
            case 3: tag = (190u << 16) | (uint32) channels; break;
            default: tag = tags[pick ((int) std::size (tags))]; break;
        }
        putBE32 (chan, tag);
        putBE32 (chan, bitmap);
        putBE32 (chan, (uint32) labels.size());
        for (auto l : labels) { putBE32 (chan, l); putBE32 (chan, 0); putBE32 (chan, 0); putBE32 (chan, 0); putBE32 (chan, 0); }
        chunk (s, "chan", chan);
    }

    std::string data;
    putBE32 (data, 0);   // edit count
    const int bytesPerSample = bits / 8;
    for (int i = 0; i < frames * channels; ++i)
    {
        const double v = std::sin (i * 0.0123 + (i % channels)) * 0.7;
        if (isFloat)
        {
            const float f = (float) v;
            uint32 b;
            std::memcpy (&b, &f, 4);
            for (int k = 0; k < 4; ++k) data.push_back ((char) (b >> ((little ? k : 3 - k) * 8)));
        }
        else
        {
            const auto n = (int32) (v * (bits == 16 ? 32767.0 : bits == 24 ? 8388607.0 : 2147483647.0));
            for (int k = 0; k < bytesPerSample; ++k) data.push_back ((char) (n >> ((little ? k : bytesPerSample - 1 - k) * 8)));
        }
    }
    const bool lastWithoutSize = pick (4) == 0;
    if (lastWithoutSize) { s += "data"; putBE64 (s, -1); s += data; }
    else
    {
        chunk (s, "data", data);
        for (int i = pick (3); --i >= 0;) addTagChunks();   // tags after the samples
    }

    switch (pick (8))
    {
        case 0: s.resize ((size_t) pick ((int) s.size() + 1)); break;   // cut short
        case 1: if (data.size() > 8) for (int i = pick (5) + 1; --i >= 0;) s[s.size() - 1 - (size_t) pick ((int) data.size() - 4)] = (char) rng(); break;
        default: break;
    }
    return s;
}
} // namespace

TEST ("audio files (0195, layer 5): thousands of made-up CAF files, with tags, tempo maps and channel orders chosen by chance, whole or damaged, read the same through Core Audio as JUCE's")
{
    std::mt19937 rng (19508);
    CoreAudioFormat format;
    int made = 0, opened = 0, withTags = 0, withMidi = 0, mismatched = 0;
    for (int n = 0; n < 2500; ++n)
    {
        const auto bytes = madeUpCaf (rng);
        ++made;
        std::unique_ptr<AudioFormatReader> j (format.createReaderFor (new MemoryInputStream (bytes.data(), bytes.size(), false), true));
        auto k = kf::audio::Reader::systemFromBytes (bytes);
        if (j != nullptr && k != nullptr)
        {
            ++opened;
            if (j->metadataValues.size() > 0) ++withTags;
            if (j->metadataValues.containsKey ("midiDataBase64")) ++withMidi;
        }
        auto d = compareReaders (j.get(), k.get(), true, bytes);
        if (d.empty() && j != nullptr && k != nullptr) d = randomReadsDiffer (*j, *k, rng, 20);
        if (! d.empty() && ++mismatched <= 15) std::printf ("    case %d (%zu bytes): %s\n", n, bytes.size(), d.c_str());
    }
    std::printf ("    %d made-up CAF files, %d opened by both (%d with tags, %d with a tempo map), %d differ\n", made, opened, withTags, withMidi, mismatched);
    CHECK (opened > 1200);
    CHECK (withMidi > 100);
    CHECK_EQ (mismatched, 0);
}
#endif

// A folder of real music, when asked for (KALIBRE_AUDIO_FOLDER, and
// KALIBRE_AUDIO_COUNT files at most, 300 unless said): every MP3, M4A, AAC
// and CAF in it read the same through the system's decoder as JUCE's. CI
// hasn't a folder like that, so it passes there having read nothing.
TEST ("audio files (0195, layer 5): a folder of real music, when one is given, reads the same through the system's own decoder as JUCE's")
{
   #if JUCE_MAC || JUCE_WINDOWS
    const auto where = SystemStats::getEnvironmentVariable ("KALIBRE_AUDIO_FOLDER", {});
    if (where.isEmpty()) return;
    const int most = SystemStats::getEnvironmentVariable ("KALIBRE_AUDIO_COUNT", "300").getIntValue();
    auto format = systemFormat();
    std::mt19937 rng (19509);
    int compared = 0, opened = 0, mismatched = 0;
    double juceMs = 0, kfMs = 0;
    for (const auto& entry : RangedDirectoryIterator (File (where), true, "*.mp3;*.m4a;*.aac;*.caf;*.mp4", File::findFiles))
    {
        if (compared >= most) break;
        const auto f = entry.getFile();
        ++compared;
        std::unique_ptr<AudioFormatReader> j (format->createReaderFor (f.createInputStream().release(), true));
        auto k = kf::audio::Reader::openSystem (kf::File (f));
        if (j != nullptr && k != nullptr) ++opened;
        auto d = compareReaders (j.get(), k.get(), false, {});
        if (d.empty() && j != nullptr && k != nullptr)
        {
            const auto length = (int) jmin<int64> (j->lengthInSamples, 600 * 48000);
            const int chans = (int) j->numChannels;
            AudioBuffer<float> a (chans, jmax (1, length)), b (chans, jmax (1, length));
            auto t0 = std::chrono::steady_clock::now();
            j->read (a.getArrayOfWritePointers(), chans, 0, length);
            juceMs += msSince (t0);
            t0 = std::chrono::steady_clock::now();
            k->read (b.getArrayOfWritePointers(), chans, 0, length);
            kfMs += msSince (t0);
            for (int c = 0; c < chans && d.empty(); ++c)
                if (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), sizeof (float) * (size_t) length) != 0)
                    d = "channel " + std::to_string (c) + " differs read whole";
            if (d.empty()) d = randomReadsDiffer (*j, *k, rng, 10);
        }
        if (! d.empty() && ++mismatched <= 20) std::printf ("    %s: %s\n", f.getFileName().toRawUTF8(), d.c_str());
    }
    std::printf ("    %d files from %s, %d opened by both, %d differ; read whole: JUCE %.0f ms, kf %.0f ms\n",
                 compared, where.toRawUTF8(), opened, mismatched, juceMs, kfMs);
    CHECK_EQ (mismatched, 0);
   #endif
}
