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
    // On past the end as far as a decoder is behind, so the last of the sound's in it.
    const int samples = audio.getNumSamples();
    const int passes = asShine ? (samples + perPass - 1) / perPass : (samples + encoderDelay + 529 + perPass - 1) / perPass;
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
    for (int pos = 0; pos < passes * perPass; pos += perPass)
    {
        for (int i = 0; i < perPass; ++i)
        {
            const int at = pos + i;
            auto sample = [&] (int ch) { return at < audio.getNumSamples() ? (int16_t) kf::roundToInt (kf::limit (-1.0f, 1.0f, audio.getSample (ch, at)) * 32767.0f) : (int16_t) 0; };
            left[(size_t) i] = sample (0);
            right[(size_t) i] = sample (1);
        }
        const std::int16_t* const channels[2] { left.data(), right.data() };
        give (encoder.encode (channels));
    }
    give (encoder.flush());
    if (infoSize > 0 && firstHeader.size() == 4 && out.setPosition (infoAt))
    {
        const auto info = infoFrame (firstHeader.data(), kbps, settings.sampleRate, (unsigned int) passes, (unsigned int) audioBytes, passes * perPass - encoderDelay - samples, crc);
        out.write (info.data(), info.size());
    }
    out.flush();
    if (! out.getStatus().wasOk()) { error = audiofile::noRoom; return false; }
    return true;
}

} // namespace kal
