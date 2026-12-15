#include "System.h"
#include "Maths.h"
#include "AudioFiles.h"
#include "OwnTypes.h"

namespace kal::audiofile
{
using namespace juce;

namespace
{
// JUCE's reader inside Kalibre's (KALIBRE_JUCE_AUDIO_FILES=on).
struct JuceDecoder final : kf::audio::Reader::Decoder
{
    explicit JuceDecoder (std::unique_ptr<AudioFormatReader> r) : reader (std::move (r)) {}
    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        return reader->readSamples (dest, numDest, startOffset, startSample, numSamples);
    }
    std::unique_ptr<AudioFormatReader> reader;
};
}

bool usingJuce()
{
    static const bool on = []
    {
        const auto v = kf::system::environment ("KALIBRE_JUCE_AUDIO_FILES").trim().toLowerCase();
        return v.isNotEmpty() && v != "off" && v != "0";
    }();
    return on;
}

std::unique_ptr<kf::audio::Reader> open (const kf::File& f)
{
    if (! usingJuce())
        return kf::audio::Reader::openAny (f);

    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (toJuce (f)));
    if (r == nullptr) return nullptr;
    kf::audio::Reader::Header h;
    h.formatName = own (r->getFormatName());
    h.sampleRate = r->sampleRate;
    h.numChannels = r->numChannels;
    h.bitsPerSample = r->bitsPerSample;
    h.lengthInSamples = r->lengthInSamples;
    h.usesFloatingPointData = r->usesFloatingPointData;
    for (int i = 0; i < r->metadataValues.size(); ++i)
        h.metadata[own (r->metadataValues.getAllKeys()[i])] = own (r->metadataValues.getAllValues()[i]);
    return kf::audio::Reader::fromDecoder (std::make_unique<JuceDecoder> (std::move (r)), std::move (h));
}

bool read (kf::audio::Reader& r, AudioBuffer<float>& buffer, int startSample, int numSamples,
           int64 readerStartSample, bool useLeft, bool useRight)
{
    // AudioFormatReader::read (AudioBuffer<float>*, ...), step for step.
    if (numSamples <= 0) return true;
    const int targets = buffer.getNumChannels();

    if (targets <= 2)
    {
        float* dests[2] = { buffer.getWritePointer (0, startSample), targets > 1 ? buffer.getWritePointer (1, startSample) : nullptr };
        float* chans[2] = {};

        if (useLeft == useRight)
        {
            chans[0] = dests[0];
            if (r.numChannels > 1) chans[1] = dests[1];
        }
        else if (useLeft || r.numChannels == 1)
            chans[0] = dests[0];
        else if (useRight)
            chans[1] = dests[0];

        if (! r.read (chans, 2, readerStartSample, numSamples, true)) return false;

        if (targets > 1 && (chans[0] == nullptr || chans[1] == nullptr) && dests[0] != nullptr && dests[1] != nullptr)
            std::memcpy (dests[1], dests[0], (size_t) numSamples * sizeof (float));
        return true;
    }

    std::vector<float*> chans ((size_t) targets + 1, nullptr);
    for (int j = 0; j < targets; ++j)
        chans[(size_t) j] = buffer.getWritePointer (j, startSample);
    return r.read (chans.data(), targets, readerStartSample, numSamples, true);
}

StringPairArray metadataOf (const kf::audio::Reader& r)
{
    StringPairArray out;
    for (const auto& [key, value] : r.metadata)
        out.set (toJuce (key), toJuce (value));
    return out;
}

kf::String wildcardForAll()
{
    if (usingJuce())
    {
        AudioFormatManager fm;
        fm.registerBasicFormats();
        return own (fm.getWildcardForAllFormats());
    }
    // As JUCE's: trimmed, the empty ones gone, "*." put before each, then
    // the later of two alike (ignoring case) dropped, joined with ";".
    std::vector<kf::String> extensions;
    for (const auto& e : kf::audio::Reader::allExtensions())
        if (auto t = e.trim(); t.isNotEmpty())
            extensions.push_back ((t.startsWithChar ('.') ? "*" : "*.") + t);
    kf::removeDuplicates (extensions, true);
    return kf::join (extensions, ";");
}

namespace
{
// JUCE's writer inside Kalibre's (KALIBRE_JUCE_AUDIO_FILES=on).
struct JuceEncoder final : kf::audio::Writer::Encoder
{
    explicit JuceEncoder (std::unique_ptr<AudioFormatWriter> w) : writer (std::move (w)) {}
    bool writeInts (const int* const* data, int n) override { return writer->write (const_cast<const int**> (data), n); }
    bool takesFloats() const override { return true; }
    bool writeFloats (const float* const* data, int channels, int n) override { return writer->writeFromFloatArrays (data, channels, n); }
    bool flush() override { return writer->flush(); }
    std::unique_ptr<AudioFormatWriter> writer;
};

std::unique_ptr<kf::audio::Writer> juceWriter (const kf::String& format, const File& f, double rate, int channels, int bits,
                                               const std::unordered_map<String, String>& tags, bool asFloat)
{
    std::unique_ptr<AudioFormat> fmt;
    if (format == "aiff") fmt = std::make_unique<AiffAudioFormat>();
    else if (format == "flac") fmt = std::make_unique<FlacAudioFormat>();
    else fmt = std::make_unique<WavAudioFormat>();
    std::unique_ptr<OutputStream> stream (f.createOutputStream().release());
    if (! stream) return nullptr;
    auto options = AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels).withBitsPerSample (bits).withMetadataValues (tags);
    if (asFloat) options = options.withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto w = fmt->createWriterFor (stream, options);
    if (! w) return nullptr;
    const bool floating = w->isFloatingPoint();
    return kf::audio::Writer::fromEncoder (std::make_unique<JuceEncoder> (std::move (w)), channels, bits, rate, floating);
}
}

std::unique_ptr<kf::audio::Writer> writer (const kf::String& format, const kf::File& f, double rate, int channels, int bits,
                                           const kf::audio::Metadata& tags, bool asFloat)
{
    f.deleteFile();
    if (usingJuce())
    {
        std::unordered_map<String, String> juceTags;
        for (const auto& [key, value] : tags) juceTags[toJuce (key)] = toJuce (value);
        return juceWriter (format, toJuce (f), rate, channels, bits, juceTags, asFloat);
    }
    kf::audio::WriterOptions o;
    o.sampleRate = rate;
    o.numChannels = channels;
    o.bitsPerSample = bits;
    if (asFloat) o.sampleFormat = kf::audio::WriterOptions::SampleFormat::floatingPoint;
    o.metadata = tags;
    if (format == "aiff") return kf::audio::Writer::aiff (f, o);
    if (format == "flac") return kf::audio::Writer::flac (f, o);
    return kf::audio::Writer::wav (f, o);
}

std::unique_ptr<kf::audio::Writer> writer (const kf::String& format, const kf::File& f, double rate, int channels, int bits,
                                           const std::unordered_map<String, String>& tags, bool asFloat)
{
    if (usingJuce())
    {
        f.deleteFile();
        return juceWriter (format, toJuce (f), rate, channels, bits, tags, asFloat);
    }
    kf::audio::Metadata ownTags;
    for (const auto& [key, value] : tags) ownTags[own (key)] = own (value);
    return writer (format, f, rate, channels, bits, ownTags, asFloat);
}

std::unique_ptr<kf::audio::Writer> floatWav (const kf::File& f, double rate, int channels)
{
    f.getParentDirectory().createDirectory();
    return writer ("wav", f, rate, kf::largest (1, channels), 32, kf::audio::Metadata(), true);
}

bool write (kf::audio::Writer& w, const AudioBuffer<float>& source, int startSample, int numSamples)
{
    // writeFromAudioSampleBuffer: the source's own channels, from startSample.
    const int channels = source.getNumChannels();
    if (channels <= 0) return false;
    std::vector<const float*> chans ((size_t) channels);
    for (int i = 0; i < channels; ++i) chans[(size_t) i] = source.getReadPointer (i, startSample);
    return w.write (chans.data(), channels, numSamples);
}

bool isFloatWav (const kf::File& f)
{
    if (! f.hasFileExtension ("wav;wave")) return false;
    if (usingJuce())
    {
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatReader> r (wav.createReaderFor (toJuce (f).createInputStream().release(), true));
        return r && r->bitsPerSample == 32 && r->usesFloatingPointData;
    }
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
        auto writeBlock = [&w] (const AudioBuffer<float>& b, int n) { return write (*w, b, 0, n); };
        // AudioFormatWriter::writeFromAudioReader: blocks of up to 16384
        // frames (less with many channels), whole numbers made floats as
        // JUCE's reader makes them.
        const int channels = (int) w->getNumChannels();
        const int block = kf::limit (1, 16384, (1 << 20) / kf::largest (1, channels));
        AudioBuffer<float> buffer (channels, block);
        for (int64 at = 0; at < r->lengthInSamples; at += block)
        {
            const int n = (int) kf::smallest<int64> (block, r->lengthInSamples - at);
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
