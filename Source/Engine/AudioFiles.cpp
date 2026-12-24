#include "System.h"
#include "Maths.h"
#include "AudioFiles.h"
#include "OwnTypes.h"

namespace kal::audiofile
{

// Kalibre's own reader for the file, whichever of its formats can read it (0199 layer 7,
// piece 5c).
std::unique_ptr<kf::audio::Reader> open (const kf::File& f)
{
    return kf::audio::Reader::openAny (f);
}

// Into the buffer's channels from startSample, from the file's at readerStartSample;
// what the file lacks is silence. Into one or two channels: its left, its right or both
// as asked (neither is both), and if only one of them is read into the first, it's
// copied into the second. Into more, the file's channels in order.
bool read (kf::audio::Reader& r, kf::audio::Buffer<float>& buffer, int startSample, int numSamples,
           std::int64_t readerStartSample, bool useLeft, bool useRight)
{
    if (numSamples <= 0) return true;
    const int into = buffer.getNumChannels();
    if (into > 2)
    {
        std::vector<float*> to ((size_t) into + 1, nullptr);   // ended by a null
        for (int c = 0; c < into; ++c) to[(size_t) c] = buffer.getWritePointer (c, startSample);
        return r.read (to.data(), into, readerStartSample, numSamples, true);
    }

    float* const first = buffer.getWritePointer (0, startSample);
    float* const second = into > 1 ? buffer.getWritePointer (1, startSample) : nullptr;
    float* fromFile[2] = {};   // where the file's left and right go
    if (useLeft == useRight)
    {
        fromFile[0] = first;
        if (r.numChannels > 1) fromFile[1] = second;
    }
    else if (useLeft || r.numChannels == 1)
        fromFile[0] = first;
    else
        fromFile[1] = first;

    if (! r.read (fromFile, 2, readerStartSample, numSamples, true)) return false;
    const bool onlyOne = fromFile[0] == nullptr || fromFile[1] == nullptr;
    if (onlyOne && first != nullptr && second != nullptr)
        std::memcpy (second, first, (size_t) numSamples * sizeof (float));
    return true;
}


kf::String wildcardForAll()
{
    // Every extension Kalibre reads: trimmed, the empty ones gone, "*." put before each,
    // then the later of two alike (ignoring case) dropped, joined with ";".
    std::vector<kf::String> extensions;
    for (const auto& e : kf::audio::Reader::allExtensions())
        if (auto t = e.trim(); t.isNotEmpty())
            extensions.push_back ((t.startsWithChar ('.') ? "*" : "*.") + t);
    kf::removeDuplicates (extensions, true);
    return kf::join (extensions, ";");
}

std::unique_ptr<kf::audio::Writer> writer (const kf::String& format, const kf::File& f, double rate, int channels, int bits,
                                           const kf::audio::Metadata& tags, bool asFloat, const std::vector<std::uint8_t>& id3)
{
    f.deleteFile();
    kf::audio::WriterOptions o;
    o.sampleRate = rate;
    o.numChannels = channels;
    o.bitsPerSample = bits;
    if (asFloat) o.sampleFormat = kf::audio::WriterOptions::SampleFormat::floatingPoint;
    o.metadata = tags;
    o.id3 = id3;
    if (format == "aiff") return kf::audio::Writer::aiff (f, o);
    if (format == "flac") return kf::audio::Writer::flac (f, o);
    return kf::audio::Writer::wav (f, o);
}

std::unique_ptr<kf::audio::Writer> floatWav (const kf::File& f, double rate, int channels)
{
    f.getParentDirectory().createDirectory();
    return writer ("wav", f, rate, kf::largest (1, channels), 32, kf::audio::Metadata(), true);
}

bool write (kf::audio::Writer& w, const kf::audio::Buffer<float>& source, int startSample, int numSamples)
{
    // The source's own channels, from startSample.
    const int channels = source.getNumChannels();
    if (channels <= 0) return false;
    std::vector<const float*> chans ((size_t) channels);
    for (int i = 0; i < channels; ++i) chans[(size_t) i] = source.getReadPointer (i, startSample);
    return w.write (chans.data(), channels, numSamples);
}

bool writeWhole (kf::audio::Writer& w, const kf::audio::Buffer<float>& source, int startSample, int numSamples)
{
    const bool wrote = write (w, source, startSample, numSamples);
    return w.finish() && wrote;
}

bool isFloatWav (const kf::File& f)
{
    if (! f.hasFileExtension ("wav;wave")) return false;
    auto r = kf::audio::Reader::openWav (f);
    return r && r->bitsPerSample == 32 && r->usesFloatingPointData;
}

bool convertToFloatWav (const kf::File& source, const kf::File& destination)
{
    auto r = open (source);
    if (! r) return false;
    const auto part = destination.getSiblingFile (destination.getFileName() + ".part");
    {
        auto w = floatWav (part, r->sampleRate, (int) r->numChannels);
        if (! w) { part.deleteFile(); return false; }
        auto writeBlock = [&w] (const kf::audio::Buffer<float>& b, int n) { return write (*w, b, 0, n); };
        // Copied in blocks of up to 16384 frames (fewer with many channels),
        // whole numbers made floats as the reader makes them.
        const int channels = (int) w->getNumChannels();
        const int block = kf::limit (1, 16384, (1 << 20) / kf::largest (1, channels));
        kf::audio::Buffer<float> buffer (channels, block);
        for (std::int64_t at = 0; at < r->lengthInSamples; at += block)
        {
            const int n = (int) kf::smallest<std::int64_t> (block, r->lengthInSamples - at);
            if (! r->read (buffer.getArrayOfWritePointers(), channels, at, n)
                || ! writeBlock (buffer, n))
            {
                w.reset();
                part.deleteFile();
                return false;
            }
        }
    }
    destination.deleteFile();
    return part.moveFileTo (destination);
}

} // namespace kal::audiofile
