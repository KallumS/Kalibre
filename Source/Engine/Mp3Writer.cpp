#include "Maths.h"
#include "Dsp.h"
#include "Resampler.h"
#include "Mp3Writer.h"
#include "AudioFiles.h"
#include "Streams.h"

#include "ProjectTools.h"
#include "Mp3Encoder.h"

#include <algorithm>
#include <array>
#include <memory>
#include <vector>

namespace kal
{

namespace
{
// How much later than it went in the sound comes out of a decoder: the encoder's part of it, as
// the tag counts it (a decoder adds its own 529).
constexpr int encoderDelay = 528;

std::uint16_t crc16 (std::uint16_t crc, const std::uint8_t* d, size_t n)
{
    for (size_t i = 0; i < n; ++i)
    {
        crc = (std::uint16_t) (crc ^ d[i]);
        for (int b = 0; b < 8; ++b) crc = (std::uint16_t) ((crc & 1) != 0 ? (crc >> 1) ^ 0xa001 : crc >> 1);
    }
    return crc;
}

// The frame most encoders put first and most players read (Xing's, with LAME's part after): how
// many frames there are, and how many samples to leave out at the start and the end, so it starts
// on time and ends where it did (0221). Silent to a player that doesn't know it.
std::vector<std::uint8_t> infoFrame (const std::uint8_t* firstHeader, int kbps, int rate, unsigned int frames, unsigned int audioBytes, int padding, std::uint16_t musicCrc)
{
    std::vector<std::uint8_t> b ((size_t) (144 * kbps * 1000 / rate), 0);
    std::copy (firstHeader, firstHeader + 4, b.begin());
    b[2] = (std::uint8_t) (b[2] & ~2);   // not padded
    size_t at = 4 + 32;                   // past the side information, stereo's
    const auto put = [&b, &at] (std::uint32_t v, int bytes) { for (int i = bytes; --i >= 0;) b[at++] = (std::uint8_t) (v >> (8 * i)); };
    const auto text = [&b, &at] (const char* s) { while (*s != 0) b[at++] = (std::uint8_t) *s++; };
    const auto whole = audioBytes + (unsigned int) b.size();
    text ("Info");                        // one bit rate throughout
    put (0xf, 4);                         // all of: frames, bytes, where each hundredth is, quality
    put (frames, 4);
    put (whole, 4);
    for (int i = 0; i < 100; ++i) put ((std::uint32_t) (i * 256 / 100), 1);
    put (0, 4);
    text ("LAME3.100");                   // whose layout this is: players look for the name before reading on
    put (1, 1);                           // constant bit rate
    put (0, 1);
    put (0, 4); put (0, 2); put (0, 2); put (0, 1);
    put ((std::uint32_t) std::min (kbps, 255), 1);
    put ((std::uint32_t) (encoderDelay << 12 | std::clamp (padding, 0, 4095)), 3);
    put (0, 1); put (0, 1); put (0, 2);
    put (whole, 4);
    put (musicCrc, 2);
    put (crc16 (0, b.data(), at), 2);
    return b;
}
} // namespace

bool writeMp3 (const kf::File& f, const kf::audio::Buffer<float>& source, double rate, const Metadata& meta, int kbps, kf::String& error, bool asShine)
{
    const auto channel = [] (const kf::audio::Buffer<float>& b, int ch) { return b.getReadPointer (kf::smallest (ch, b.getNumChannels() - 1)); };
    kf::audio::Buffer<float> converted;
    const kf::audio::Buffer<float>* from = &source;
    if (asShine && rate != 44100.0 && rate != 48000.0 && rate != 32000.0)   // as the tests' kept files were made
    {
        const int frames = (int) kf::dsp::Resampler (rate, 48000.0).outputFor (source.getNumSamples());
        converted.setSize (2, frames);
        for (int ch = 0; ch < 2; ++ch) kf::dsp::LagrangeInterpolator().process (rate / 48000.0, channel (source, ch), converted.getWritePointer (ch), frames);
        from = &converted;
        rate = 48000.0;
    }
    int at = 0;
    return writeMp3 (f, { from->getNumSamples(), [&] (float* const* into, int count)
    {
        for (int ch = 0; ch < 2; ++ch) std::copy_n (channel (*from, ch) + at, count, into[ch]);
        at += count;
        return true;
    } }, rate, meta, kbps, error, asShine);
}

namespace
{
// A sound brought to another rate as it's asked for, holding only what's being worked out.
class Converted
{
public:
    Converted (const SoundInPieces& given, double from, double to) : source (given), convert (from, to) {}
    std::int64_t frames() const { return convert.outputFor (source.frames); }
    bool next (float* const* into, int count)
    {
        const auto [first, second] = convert.inputFor (made, count);
        const auto drop = (size_t) kf::limit<std::int64_t> (0, (std::int64_t) held[0].size(), first - start);
        const auto more = (int) kf::largest<std::int64_t> (0, kf::smallest (second, source.frames) - read);
        std::array<float*, 2> ends;
        for (size_t ch = 0; ch < 2; ++ch)
        {
            held[ch].erase (held[ch].begin(), held[ch].begin() + (std::ptrdiff_t) drop);
            held[ch].resize (held[ch].size() + (size_t) more);
            ends[ch] = held[ch].data() + held[ch].size() - (size_t) more;
        }
        start += (std::int64_t) drop;
        if (more > 0 && ! source.next (ends.data(), more)) return false;
        read += more;
        for (size_t ch = 0; ch < 2; ++ch) convert.processPart (held[ch].data(), start, (std::int64_t) held[ch].size(), into[ch], made, count);
        made += count;
        return true;
    }

private:
    const SoundInPieces& source;
    kf::dsp::Resampler convert;
    std::array<std::vector<float>, 2> held;   // the source from `start` to `read`
    std::int64_t start = 0, read = 0, made = 0;
};
} // namespace

bool writeMp3 (const kf::File& f, const SoundInPieces& source, double rate, const Metadata& meta, int kbps, kf::String& error, bool asShine)
{
    // MPEG-1 layer III runs at 32, 44.1 or 48 kHz.
    const double outRate = rate != 44100.0 && rate != 48000.0 && rate != 32000.0 ? 48000.0 : rate;
    std::unique_ptr<Converted> converted;
    if (outRate != rate) converted = std::make_unique<Converted> (source, rate, outRate);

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
    // On past the end as far as a decoder is behind, so the last of the sound's in it.
    const auto samples = converted ? converted->frames() : source.frames;
    const auto passes = asShine ? (samples + perPass - 1) / perPass : (samples + encoderDelay + 529 + perPass - 1) / perPass;
    const auto infoAt = out.getPosition();
    const size_t infoSize = asShine ? 0 : (size_t) (144 * kbps * 1000 / settings.sampleRate);
    if (infoSize > 0) out.write (std::vector<std::uint8_t> (infoSize).data(), infoSize);   // written over at the end
    std::vector<std::uint8_t> firstHeader;
    size_t audioBytes = 0;
    std::uint16_t crc = 0;
    const auto give = [&] (std::span<const std::uint8_t> bytes)
    {
        if (bytes.empty()) return;
        for (const auto b : bytes) if (firstHeader.size() < 4) firstHeader.push_back (b); else break;
        audioBytes += bytes.size();
        crc = crc16 (crc, bytes.data(), bytes.size());
        out.write (bytes.data(), bytes.size());
    };
    std::vector<int16_t> left ((size_t) perPass), right ((size_t) perPass);
    constexpr int piece = 65536;
    std::vector<float> l ((size_t) piece), r ((size_t) piece);
    int got = 0, given = 0;   // of the piece
    std::int64_t asked = 0;
    for (std::int64_t pass = 0; pass < passes; ++pass)
    {
        for (int i = 0; i < perPass; ++i)
        {
            if (given == got && asked < samples)
            {
                got = (int) kf::smallest<std::int64_t> (piece, samples - asked);
                given = 0;
                float* const into[] { l.data(), r.data() };
                if (! (converted ? converted->next (into, got) : source.next (into, got))) { error = "The sound couldn't be read back."; return false; }
                asked += got;
            }
            const auto word = [&] (const std::vector<float>& x) { return given < got ? (int16_t) kf::roundToInt (kf::limit (-1.0f, 1.0f, x[(size_t) given]) * 32767.0f) : (int16_t) 0; };
            left[(size_t) i] = word (l);
            right[(size_t) i] = word (r);
            if (given < got) ++given;
        }
        const std::int16_t* const channels[2] { left.data(), right.data() };
        give (encoder.encode (channels));
    }
    give (encoder.flush());
    if (infoSize > 0 && firstHeader.size() == 4 && out.setPosition (infoAt))
    {
        const auto info = infoFrame (firstHeader.data(), kbps, settings.sampleRate, (unsigned int) passes, (unsigned int) audioBytes, (int) (passes * perPass - encoderDelay - samples), crc);
        out.write (info.data(), info.size());
    }
    out.flush();
    if (! out.getStatus().wasOk()) { error = audiofile::noRoom; return false; }
    return true;
}

} // namespace kal
