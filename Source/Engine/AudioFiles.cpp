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
        const auto v = SystemStats::getEnvironmentVariable ("KALIBRE_JUCE_AUDIO_FILES", {}).trim().toLowerCase();
        return v.isNotEmpty() && v != "off" && v != "0";
    }();
    return on;
}

std::unique_ptr<kf::audio::Reader> open (const File& f)
{
    if (! usingJuce())
        return kf::audio::Reader::openAny (own (f));

    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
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

String wildcardForAll()
{
    if (usingJuce())
    {
        AudioFormatManager fm;
        fm.registerBasicFormats();
        return fm.getWildcardForAllFormats();
    }
    StringArray extensions;
    for (const auto& e : kf::audio::Reader::allExtensions())
        extensions.add (toJuce (e));
    extensions.trim();
    extensions.removeEmptyStrings();
    for (auto& e : extensions)
        e = (e.startsWithChar ('.') ? "*" : "*.") + e;
    extensions.removeDuplicates (true);
    return extensions.joinIntoString (";");
}

std::unique_ptr<AudioFormatWriter> floatWav (const File& f, double rate, int channels)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<OutputStream> stream (f.createOutputStream().release());
    if (! stream) return nullptr;
    WavAudioFormat wav;
    return wav.createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (jmax (1, channels))
                                            .withBitsPerSample (32)
                                            .withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint));
}

bool isFloatWav (const File& f)
{
    if (! f.hasFileExtension ("wav;wave")) return false;
    if (usingJuce())
    {
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
        return r && r->bitsPerSample == 32 && r->usesFloatingPointData;
    }
    auto r = kf::audio::Reader::openWav (own (f));
    return r && r->bitsPerSample == 32 && r->usesFloatingPointData;
}

bool convertToFloatWav (const File& source, const File& destination)
{
    auto r = open (source);
    if (! r) return false;
    const auto part = destination.getSiblingFile (destination.getFileName() + ".part");
    {
        auto w = floatWav (part, r->sampleRate, (int) r->numChannels);
        if (! w) { part.deleteFile(); return false; }
        // AudioFormatWriter::writeFromAudioReader: blocks of up to 16384
        // frames (less with many channels), whole numbers made floats as
        // JUCE's reader makes them.
        const int channels = (int) w->getNumChannels();
        const int block = jlimit (1, 16384, (1 << 20) / jmax (1, channels));
        AudioBuffer<float> buffer (channels, block);
        for (int64 at = 0; at < r->lengthInSamples; at += block)
        {
            const int n = (int) jmin<int64> (block, r->lengthInSamples - at);
            if (! r->read (buffer.getArrayOfWritePointers(), channels, at, n)
                || ! w->writeFromAudioSampleBuffer (buffer, 0, n))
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
