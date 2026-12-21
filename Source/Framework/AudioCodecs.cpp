/*
    kf::audio - FLAC and Ogg Vorbis (decision 0195, layer 4), and Opus
    (layer 5).

    Decoded by Kalibre's own copy of libFLAC, libvorbis and opusfile
    (Source/Framework/codecs, the sources JUCE carries, their names made
    "kf_..."), driven step for step as JUCE 9.0.5's FlacReader, OggReader and
    OpusReader drive JUCE's copy (juce_FlacAudioFormat.cpp,
    juce_OggVorbisAudioFormat.cpp, juce_OpusAudioFormat.cpp):
    the same reservoir, the same seeks and the same callbacks, so a file
    decodes to the same samples here as there, whole or damaged. Built only
    in the app's build (cmake/App.cmake), where the sources are.
*/

#include "AudioFormats.h"
#include "AudioSource.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "CodecNames.h"
#define FLAC__NO_DLL 1

extern "C"
{
 #include "flac/all.h"
 #include "ogg/include/ogg/ogg.h"
 #include "opus/opusfile/include/opusfile.h"
 #include "opus/libopusenc/include/opusenc.h"
}

namespace kf::vorbis
{
 #include "vorbis/include/vorbis/vorbisenc.h"
 #include "vorbis/include/vorbis/codec.h"
 #include "vorbis/include/vorbis/vorbisfile.h"
}

namespace kf::audio
{
namespace
{
// JUCE's Range<int64>, as far as the readers use it: the end is never
// before the start.
struct Span
{
    long long start = 0, end = 0;

    static Span of (long long s, long long e) { return { s, std::max (s, e) }; }
    static Span emptyAt (long long s) { return { s, s }; }
    bool isEmpty() const { return end <= start; }
    long long length() const { return end - start; }
    bool contains (long long x) const { return start <= x && x < end; }
    Span intersection (Span o) const { const auto s = std::max (start, o.start); return of (s, std::min (end, o.end)); }
};

// JUCE's Reservoir::doBufferedRead: copy what the buffer has, refill it
// where it hasn't, until the stretch is read or the stream stops; what
// couldn't be read is returned.
template <typename Buffered, typename ReadFrom, typename Fill>
Span bufferedRead (Span toRead, Buffered&& buffered, ReadFrom&& readFrom, Fill&& fill)
{
    while (! toRead.isEmpty())
    {
        const auto have = buffered();
        if (have.contains (toRead.start))
        {
            const auto inBuffer = toRead.intersection (buffered());
            readFrom (inBuffer);
            toRead = Span::of (inBuffer.end, toRead.end);
        }
        else
        {
            fill (toRead.start);
            const auto now = buffered();
            if (now.isEmpty() || ! now.contains (toRead.start)) break;
        }
    }
    return toRead;
}

// JUCE's AudioBuffer as the readers use it: channels of 32-bit samples
// (whole numbers for FLAC, floats for Ogg) in one block, resized without
// keeping or clearing what was there, as JUCE's setSize (..., false, false, true).
struct Room
{
    std::unique_ptr<int[]> block;
    size_t capacity = 0;
    int channelCount = 0, samples = 0;

    void setSize (int numChannels, int numSamples)
    {
        channelCount = std::max (0, numChannels);
        samples = std::max (0, numSamples);
        const auto needed = (size_t) channelCount * (size_t) samples;
        if (needed > capacity)
        {
            block.reset (new int[needed]);
            capacity = needed;
        }
    }
    int numChannels() const { return channelCount; }
    int* channel (int i) { return block.get() + (size_t) i * (size_t) samples; }
};

void zeroRest (int* const* dest, int numDest, int startOffset, long long startSample, Span rest)
{
    if (rest.isEmpty()) return;
    for (int i = numDest; --i >= 0;)
        if (dest[i] != nullptr)
            std::memset (dest[i] + startOffset + (rest.start - startSample), 0, (size_t) rest.length() * sizeof (int));
}

//==============================================================================
// FLAC, as JUCE's FlacReader.
struct FlacCodec final : Reader::Codec
{
    FlacCodec (Reader& r, Reader::Source& in) : reader (r), input (in)
    {
        reader.lengthInSamples = 0;
        decoder = FLAC__stream_decoder_new();
        ok = FLAC__stream_decoder_init_stream (decoder, readCallback, seekCallback, tellCallback, lengthCallback,
                                               eofCallback, writeCallback, metadataCallback, errorCallback, this)
               == FLAC__STREAM_DECODER_INIT_STATUS_OK;

        if (ok)
        {
            FLAC__stream_decoder_process_until_end_of_metadata (decoder);

            if (reader.lengthInSamples == 0 && reader.sampleRate > 0)
            {
                // No length in the metadata: found by decoding it all, as JUCE does.
                scanningForLength = true;
                FLAC__stream_decoder_process_until_end_of_stream (decoder);
                scanningForLength = false;
                const auto length = reader.lengthInSamples;
                FLAC__stream_decoder_reset (decoder);
                FLAC__stream_decoder_process_until_end_of_metadata (decoder);
                reader.lengthInSamples = length;
            }
        }
    }

    ~FlacCodec() override { FLAC__stream_decoder_delete (decoder); }

    void useMetadata (const FLAC__StreamMetadata_StreamInfo& info)
    {
        reader.sampleRate = info.sample_rate;
        reader.bitsPerSample = info.bits_per_sample;
        reader.lengthInSamples = (unsigned int) info.total_samples;   // JUCE keeps 32 bits of it
        reader.numChannels = info.channels;
        reservoir.setSize ((int) reader.numChannels, 2 * (int) info.max_blocksize);
    }

    void useSamples (const FLAC__int32* const buffer[], int numSamples)
    {
        if (scanningForLength)
        {
            reader.lengthInSamples += numSamples;
            return;
        }

        if (numSamples > reservoir.samples)
            reservoir.setSize ((int) reader.numChannels, numSamples);

        const auto bitsToShift = 32 - reader.bitsPerSample;
        for (int i = 0; i < (int) reader.numChannels; ++i)
        {
            auto* src = buffer[i];
            int n = i;
            while (src == nullptr && n > 0) src = buffer[--n];

            if (src != nullptr)
            {
                auto* dest = reservoir.channel (i);
                for (int j = 0; j < numSamples; ++j)
                    dest[j] = (int) ((unsigned int) src[j] << bitsToShift);
            }
        }
        buffered = Span::of (buffered.start, buffered.start + numSamples);
    }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        if (! ok) return false;

        auto readFrom = [&] (Span span)
        {
            const auto first = span.start - buffered.start;
            const auto writeAt = (long long) startOffset + (span.start - startSample);
            for (int i = std::min (numDest, reservoir.numChannels()); --i >= 0;)
                if (dest[i] != nullptr)
                    std::memcpy (dest[i] + writeAt, reservoir.channel (i) + first, (size_t) span.length() * sizeof (int));
        };

        auto fill = [this] (long long requestedStart)
        {
            if (requestedStart >= reader.lengthInSamples)
            {
                buffered = Span::emptyAt (requestedStart);
                return;
            }

            if (requestedStart < buffered.start || std::max (buffered.end, buffered.start + 511) < requestedStart)
            {
                // JUCE: "had some problems with flac crashing if the read pos is aligned more accurately than this".
                buffered = Span::emptyAt (requestedStart & ~511);
                FLAC__stream_decoder_seek_absolute (decoder, (FLAC__uint64) buffered.start);
                return;
            }

            buffered = Span::emptyAt (buffered.end);
            FLAC__stream_decoder_process_single (decoder);
        };

        const auto rest = bufferedRead (Span::of (startSample, startSample + numSamples), [this] { return buffered; }, readFrom, fill);
        zeroRest (dest, numDest, startOffset, startSample, rest);
        return true;
    }

    static FLAC__StreamDecoderReadStatus readCallback (const FLAC__StreamDecoder*, FLAC__byte buffer[], size_t* bytes, void* me)
    {
        *bytes = (size_t) std::max (0, static_cast<FlacCodec*> (me)->input.read (buffer, (int) *bytes));
        return FLAC__STREAM_DECODER_READ_STATUS_CONTINUE;
    }

    static FLAC__StreamDecoderSeekStatus seekCallback (const FLAC__StreamDecoder*, FLAC__uint64 offset, void* me)
    {
        static_cast<FlacCodec*> (me)->input.setPosition ((int) offset);   // JUCE passes it as an int
        return FLAC__STREAM_DECODER_SEEK_STATUS_OK;
    }

    static FLAC__StreamDecoderTellStatus tellCallback (const FLAC__StreamDecoder*, FLAC__uint64* offset, void* me)
    {
        *offset = (FLAC__uint64) static_cast<FlacCodec*> (me)->input.position;
        return FLAC__STREAM_DECODER_TELL_STATUS_OK;
    }

    static FLAC__StreamDecoderLengthStatus lengthCallback (const FLAC__StreamDecoder*, FLAC__uint64* length, void* me)
    {
        *length = (FLAC__uint64) static_cast<FlacCodec*> (me)->input.total;
        return FLAC__STREAM_DECODER_LENGTH_STATUS_OK;
    }

    static FLAC__bool eofCallback (const FLAC__StreamDecoder*, void* me)
    {
        return static_cast<FlacCodec*> (me)->input.exhausted();
    }

    static FLAC__StreamDecoderWriteStatus writeCallback (const FLAC__StreamDecoder*, const FLAC__Frame* frame,
                                                         const FLAC__int32* const buffer[], void* me)
    {
        static_cast<FlacCodec*> (me)->useSamples (buffer, (int) frame->header.blocksize);
        return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
    }

    static void metadataCallback (const FLAC__StreamDecoder*, const FLAC__StreamMetadata* metadata, void* me)
    {
        static_cast<FlacCodec*> (me)->useMetadata (metadata->data.stream_info);
    }

    static void errorCallback (const FLAC__StreamDecoder*, FLAC__StreamDecoderErrorStatus, void*) {}

    Reader& reader;
    Reader::Source& input;
    FLAC__StreamDecoder* decoder = nullptr;
    Room reservoir;
    Span buffered;
    bool ok = false, scanningForLength = false;
};

//==============================================================================
// Ogg Vorbis, as JUCE's OggReader.
// An Ogg Vorbis or Opus tag's text: UTF-8, as Vorbis comments are, kept as it is; one
// that isn't (another program's Latin-1, or damaged bytes) a byte a letter. JUCE took every
// tag a byte a letter, so "café" came out "cafÃ©" (mended 21 December, audio-files.md).
static std::string oggTagText (const char* value)
{
    const auto* p = reinterpret_cast<const unsigned char*> (value);
    const auto n = std::strlen (value);
    bool utf8 = true;
    for (size_t i = 0; i < n && utf8;)
    {
        const unsigned char c = p[i];
        const int more = c < 0x80 ? 0 : (c >> 5) == 0x6 ? 1 : (c >> 4) == 0xe ? 2 : (c >> 3) == 0x1e ? 3 : -1;
        if (more < 0 || (more == 1 && c < 0xc2) || (more == 3 && c > 0xf4) || (more > 0 && i + (size_t) more >= n)) { utf8 = false; break; }
        for (int k = 1; k <= more; ++k)
            if ((p[i + (size_t) k] & 0xc0) != 0x80) utf8 = false;
        if (utf8 && more == 2)
        {
            const unsigned v = ((c & 0x0fu) << 12) | ((p[i + 1] & 0x3fu) << 6) | (p[i + 2] & 0x3fu);
            if (v < 0x800 || (v >= 0xd800 && v <= 0xdfff)) utf8 = false;
        }
        if (utf8 && more == 3)
        {
            const unsigned v = ((c & 0x07u) << 18) | ((p[i + 1] & 0x3fu) << 12) | ((p[i + 2] & 0x3fu) << 6) | (p[i + 3] & 0x3fu);
            if (v < 0x10000 || v > 0x10ffff) utf8 = false;
        }
        i += (size_t) more + 1;
    }
    if (utf8) return std::string (value, n);
    std::string text;
    for (size_t i = 0; i < n; ++i)
    {
        if (p[i] < 0x80) text += (char) p[i];
        else { text += (char) (0xc0 | (p[i] >> 6)); text += (char) (0x80 | (p[i] & 0x3f)); }
    }
    return text;
}

struct OggCodec final : Reader::Codec
{
    OggCodec (Reader& r, Reader::Source& in) : reader (r), input (in)
    {
        reader.sampleRate = 0;
        reader.usesFloatingPointData = true;

        callbacks.read_func = readCallback;
        callbacks.seek_func = seekCallback;
        callbacks.close_func = closeCallback;
        callbacks.tell_func = tellCallback;

        if (vorbis::ov_open_callbacks (&input, &file, nullptr, 0, callbacks) == 0)
        {
            auto* info = vorbis::ov_info (&file, -1);
            auto* comment = vorbis::ov_comment (&file, -1);
            addMetadataItem (comment, "ENCODER", "encoder");
            addMetadataItem (comment, "TITLE", "id3title");
            addMetadataItem (comment, "ARTIST", "id3artist");
            addMetadataItem (comment, "ALBUM", "id3album");
            addMetadataItem (comment, "COMMENT", "id3comment");
            addMetadataItem (comment, "DATE", "id3date");
            addMetadataItem (comment, "GENRE", "id3genre");
            addMetadataItem (comment, "TRACKNUMBER", "id3trackNumber");

            reader.lengthInSamples = (uint32_t) vorbis::ov_pcm_total (&file, -1);   // JUCE keeps 32 bits of it
            reader.numChannels = (unsigned int) info->channels;
            reader.bitsPerSample = 16;
            reader.sampleRate = (double) info->rate;
            reservoir.setSize ((int) reader.numChannels, (int) std::min<long long> (reader.lengthInSamples, 4096));
        }
    }

    ~OggCodec() override { vorbis::ov_clear (&file); }

    void addMetadataItem (vorbis::vorbis_comment* comment, const char* name, const char* metadataName)
    {
        // UTF-8, as Vorbis comments are (oggTagText); JUCE took a byte a letter.
        if (const char* value = vorbis::vorbis_comment_query (comment, name, 0))
        {
            reader.metadata[String (metadataName)] = String (oggTagText (value));
        }
    }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        auto readFrom = [&] (Span span)
        {
            const auto first = span.start - buffered.start;
            const auto writeAt = (long long) startOffset + (span.start - startSample);
            for (int i = std::min (numDest, reservoir.numChannels()); --i >= 0;)
                if (dest[i] != nullptr)
                    std::memcpy (dest[i] + writeAt, reservoir.channel (i) + first, (size_t) span.length() * sizeof (float));
        };

        auto fill = [this] (long long requestedStart)
        {
            const auto newStart = std::max (0LL, requestedStart);
            buffered = Span::of (newStart, newStart + reservoir.samples);

            if (buffered.start != vorbis::ov_pcm_tell (&file))
                vorbis::ov_pcm_seek (&file, buffered.start);

            int bitStream = 0, offset = 0;
            int numToRead = (int) buffered.length();

            while (numToRead > 0)
            {
                float** dataIn = nullptr;
                const auto samples = (int) vorbis::ov_read_float (&file, &dataIn, numToRead, &bitStream);
                if (samples <= 0) break;

                for (int i = std::min ((int) reader.numChannels, reservoir.numChannels()); --i >= 0;)
                    std::memcpy (reservoir.channel (i) + offset, dataIn[i], (size_t) samples * sizeof (float));

                numToRead -= samples;
                offset += samples;
            }

            if (numToRead > 0)
                for (int i = 0; i < reservoir.numChannels(); ++i)
                    std::fill (reservoir.channel (i) + offset, reservoir.channel (i) + offset + numToRead, 0);
        };

        const auto rest = bufferedRead (Span::of (startSample, startSample + numSamples), [this] { return buffered; }, readFrom, fill);
        zeroRest (dest, numDest, startOffset, startSample, rest);
        return true;
    }

    static size_t readCallback (void* ptr, size_t size, size_t count, void* source)
    {
        return (size_t) std::max (0, static_cast<Reader::Source*> (source)->read (ptr, (int) (size * count))) / size;
    }

    static int seekCallback (void* source, ogg_int64_t offset, int whence)
    {
        auto* in = static_cast<Reader::Source*> (source);
        if (whence == SEEK_CUR) offset += in->position;
        else if (whence == SEEK_END) offset += in->total;
        in->setPosition (offset);
        return 0;
    }

    static int closeCallback (void*) { return 0; }

    static long tellCallback (void* source) { return (long) static_cast<Reader::Source*> (source)->position; }

    Reader& reader;
    Reader::Source& input;
    vorbis::OggVorbis_File file {};
    vorbis::ov_callbacks callbacks {};
    Room reservoir;
    Span buffered;
};

//==============================================================================
// Opus, as JUCE's OpusReader: always 48 kHz floats, the channels put in
// JUCE's order.
struct OpusCodec final : Reader::Codec
{
    OpusCodec (Reader& r, Reader::Source& in) : reader (r), input (in)
    {
        reader.sampleRate = 0;
        reader.usesFloatingPointData = true;

        const OpusFileCallbacks callbacks { readCallback, seekCallback, tellCallback, nullptr };
        int err = 0;
        file = op_open_callbacks (&input, &callbacks, nullptr, 0, &err);

        if (file == nullptr)
            return;

        const auto channels = op_channel_count (file, -1);
        // JUCE's knows Opus's channel orders for 1 to 8 channels only; with
        // more it uses an order that isn't there (an empty std::optional),
        // which can crash. Kalibre's refuses such a file (audio-files.md).
        if (channels < 1 || channels > 8)
            return;

        reader.lengthInSamples = op_pcm_total (file, -1);
        reader.numChannels = (unsigned int) channels;
        setChannelOrder (channels);
        reader.bitsPerSample = 32;
        reader.sampleRate = 48000.0;

        if (const auto* tags = op_tags (file, -1))
        {
            addMetadataItem (tags, "ENCODER",     "encoder");
            addMetadataItem (tags, "TITLE",       "id3title");
            addMetadataItem (tags, "ARTIST",      "id3artist");
            addMetadataItem (tags, "ALBUM",       "id3album");
            addMetadataItem (tags, "COMMENT",     "id3comment");
            addMetadataItem (tags, "DATE",        "id3date");
            addMetadataItem (tags, "GENRE",       "id3genre");
            addMetadataItem (tags, "TRACKNUMBER", "id3trackNumber");
        }

        reservoir.setSize (channels, (int) std::max (0LL, std::min<long long> (reader.lengthInSamples, 4096)));
        interleaved.resize ((size_t) reservoir.samples * (size_t) channels);
    }

    ~OpusCodec() override { if (file != nullptr) op_free (file); }

    // Opus keeps Vorbis's channel order; JUCE puts the channels in the order
    // of its own channel types (AudioChannelSet: left 1, right 2, centre 3,
    // LFE 4, left and right surround 5 and 6, centre surround 9, the sides 10
    // and 11, the rears 20 and 21), as getOpusChannels and OpusChannelMapping
    // do.
    void setChannelOrder (int channels)
    {
        static constexpr int types[9][8] = { {}, { 3 }, { 1, 2 }, { 1, 3, 2 }, { 1, 2, 5, 6 }, { 1, 3, 2, 5, 6 },
                                             { 1, 3, 2, 5, 6, 4 }, { 1, 3, 2, 5, 6, 9, 4 }, { 1, 3, 2, 10, 11, 20, 21, 4 } };
        opusIndexOf.resize ((size_t) channels);
        for (int i = 0; i < channels; ++i)
            opusIndexOf[(size_t) i] = i;
        std::sort (opusIndexOf.begin(), opusIndexOf.end(), [&] (int a, int b) { return types[channels][a] < types[channels][b]; });
    }

    void addMetadataItem (const OpusTags* tags, const char* name, const char* metadataName)
    {
        // UTF-8, as with Ogg Vorbis (oggTagText).
        if (const char* value = opus_tags_query (tags, name, 0))
        {
            reader.metadata[String (metadataName)] = String (oggTagText (value));
        }
    }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        auto readFrom = [&] (Span span)
        {
            const auto first = span.start - buffered.start;
            const auto writeAt = (long long) startOffset + (span.start - startSample);
            for (int i = std::min (numDest, reservoir.numChannels()); --i >= 0;)
                if (dest[i] != nullptr)
                    std::memcpy (dest[i] + writeAt, reservoir.channel (i) + first, (size_t) span.length() * sizeof (float));
        };

        auto fill = [this] (long long requestedStart)
        {
            const auto newStart = std::max (0LL, requestedStart);
            buffered = Span::of (newStart, newStart + reservoir.samples);

            if (buffered.start != op_pcm_tell (file))
                op_pcm_seek (file, buffered.start);

            const int channels = (int) reader.numChannels;
            int offset = 0;
            int numToRead = (int) buffered.length();

            while (numToRead > 0)
            {
                const auto samples = op_read_float (file, interleaved.data(), numToRead * channels, nullptr);
                if (samples <= 0) break;

                for (int i = std::min (channels, reservoir.numChannels()); --i >= 0;)
                {
                    auto* to = reinterpret_cast<float*> (reservoir.channel (i) + offset);   // the reservoir holds the floats' bits
                    const auto from = opusIndexOf[(size_t) i];
                    for (int j = 0; j < samples; ++j)
                        to[j] = interleaved[(size_t) (j * channels + from)];
                }

                numToRead -= samples;
                offset += samples;
            }

            if (numToRead > 0)
                for (int i = 0; i < reservoir.numChannels(); ++i)
                    std::fill (reservoir.channel (i) + offset, reservoir.channel (i) + offset + numToRead, 0);
        };

        const auto rest = bufferedRead (Span::of (startSample, startSample + numSamples), [this] { return buffered; }, readFrom, fill);
        zeroRest (dest, numDest, startOffset, startSample, rest);
        return true;
    }

    static int readCallback (void* source, unsigned char* ptr, int bytes)
    {
        return static_cast<Reader::Source*> (source)->read (ptr, bytes);
    }

    static int seekCallback (void* source, opus_int64 offset, int whence)
    {
        auto* in = static_cast<Reader::Source*> (source);
        if (whence == SEEK_CUR) offset += in->position;
        else if (whence == SEEK_END) offset += in->total;
        in->setPosition (offset);
        return 0;   // JUCE's streams' setPosition says yes
    }

    static opus_int64 tellCallback (void* source) { return (opus_int64) static_cast<Reader::Source*> (source)->position; }

    Reader& reader;
    Reader::Source& input;
    OggOpusFile* file = nullptr;
    std::vector<int> opusIndexOf;   // for each of JUCE's channels, Opus's
    std::vector<float> interleaved;
    Room reservoir;
    Span buffered;
};
} // namespace

//==============================================================================
// FLAC written as JUCE's FlacWriter writes it.
namespace
{
struct FlacEncoder final : Writer::Encoder
{
    FlacEncoder (Writer::Sink& s, const WriterOptions& o) : sink (s), channels ((unsigned) std::max (0, o.numChannels)),
                                                            bits ((unsigned) o.bitsPerSample), streamStart (std::max (0LL, s.position))
    {
        encoder = FLAC__stream_encoder_new();
        if (o.qualityOptionIndex > 0)
            FLAC__stream_encoder_set_compression_level (encoder, (uint32_t) std::min (8, o.qualityOptionIndex));
        FLAC__stream_encoder_set_do_mid_side_stereo (encoder, channels == 2);
        FLAC__stream_encoder_set_loose_mid_side_stereo (encoder, channels == 2);
        FLAC__stream_encoder_set_channels (encoder, channels);
        FLAC__stream_encoder_set_bits_per_sample (encoder, std::min (24u, bits));
        FLAC__stream_encoder_set_sample_rate (encoder, (unsigned int) o.sampleRate);
        FLAC__stream_encoder_set_blocksize (encoder, 0);
        FLAC__stream_encoder_set_do_escape_coding (encoder, true);
        ok = FLAC__stream_encoder_init_stream (encoder, writeCallback, seekCallback, tellCallback, metadataCallback, this)
               == FLAC__STREAM_ENCODER_INIT_STATUS_OK;
    }

    ~FlacEncoder() override
    {
        if (ok) FLAC__stream_encoder_finish (encoder);
        FLAC__stream_encoder_delete (encoder);
    }

    bool writeInts (const int* const* data, int numSamples) override
    {
        if (! ok) return false;
        const int shift = 32 - (int) bits;
        if (shift > 0)
        {
            // JUCE's: each channel shifted down to its bits, until a null one.
            temp.resize ((size_t) channels * (size_t) numSamples);
            pointers.assign ((size_t) channels + 1, nullptr);
            for (unsigned int i = 0; i < channels; ++i)
            {
                if (data[i] == nullptr) break;
                auto* d = temp.data() + i * (size_t) numSamples;
                pointers[i] = d;
                for (int j = 0; j < numSamples; ++j) d[j] = data[i][j] >> shift;
            }
            return FLAC__stream_encoder_process (encoder, (const FLAC__int32**) pointers.data(), (unsigned) numSamples) != 0;
        }
        return FLAC__stream_encoder_process (encoder, (const FLAC__int32**) data, (unsigned) numSamples) != 0;
    }

    static void pack (uint32_t v, unsigned char* b, int bytes)
    {
        b += bytes;
        for (int i = 0; i < bytes; ++i) { *(--b) = (unsigned char) (v & 0xff); v >>= 8; }
    }

    void writeMetadata (const FLAC__StreamMetadata* metadata)
    {
        // JUCE's writeMetaData: the STREAMINFO block written again over the first.
        const auto& info = metadata->data.stream_info;
        unsigned char b[4 + FLAC__STREAM_METADATA_STREAMINFO_LENGTH];
        unsigned char* buffer = b + 4;
        const unsigned int channelsMinus1 = info.channels - 1, bitsMinus1 = info.bits_per_sample - 1;
        pack (FLAC__STREAM_METADATA_STREAMINFO_LENGTH, b, 4);
        pack (info.min_blocksize, buffer, 2);
        pack (info.max_blocksize, buffer + 2, 2);
        pack (info.min_framesize, buffer + 4, 3);
        pack (info.max_framesize, buffer + 7, 3);
        buffer[10] = (unsigned char) ((info.sample_rate >> 12) & 0xff);
        buffer[11] = (unsigned char) ((info.sample_rate >> 4) & 0xff);
        buffer[12] = (unsigned char) (((info.sample_rate & 0x0f) << 4) | (channelsMinus1 << 1) | (bitsMinus1 >> 4));
        buffer[13] = (unsigned char) (((bitsMinus1 & 0x0f) << 4) | (unsigned int) ((info.total_samples >> 32) & 0x0f));
        pack ((uint32_t) info.total_samples, buffer + 14, 4);
        std::memcpy (buffer + 18, info.md5sum, 16);
        sink.position = streamStart + 4;
        sink.write (b, sizeof (b));
    }

    static FLAC__StreamEncoderWriteStatus writeCallback (const FLAC__StreamEncoder*, const FLAC__byte buffer[], size_t bytes, unsigned, unsigned, void* me)
    {
        return static_cast<FlacEncoder*> (me)->sink.write (buffer, bytes) ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK
                                                                          : FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
    }
    static FLAC__StreamEncoderSeekStatus seekCallback (const FLAC__StreamEncoder*, FLAC__uint64, void*) { return FLAC__STREAM_ENCODER_SEEK_STATUS_UNSUPPORTED; }
    static FLAC__StreamEncoderTellStatus tellCallback (const FLAC__StreamEncoder*, FLAC__uint64* at, void* me)
    {
        *at = (FLAC__uint64) static_cast<FlacEncoder*> (me)->sink.position;
        return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
    }
    static void metadataCallback (const FLAC__StreamEncoder*, const FLAC__StreamMetadata* m, void* me) { static_cast<FlacEncoder*> (me)->writeMetadata (m); }

    Writer::Sink& sink;
    FLAC__StreamEncoder* encoder = nullptr;
    unsigned int channels, bits;
    long long streamStart;
    bool ok = false;
    std::vector<int> temp;
    std::vector<int*> pointers;
};
} // namespace

std::unique_ptr<Writer::Encoder> Writer::makeFlacEncoder (Sink& sink, const WriterOptions& o)
{
    auto e = std::make_unique<FlacEncoder> (sink, o);
    if (! e->ok) return nullptr;
    return e;
}

//==============================================================================
// Ogg Vorbis and Opus written as JUCE's OggWriter and OpusWriter write them
// (0199 layer 7, piece 8, step d), step for step.
namespace
{
// JUCE's writers' tags: their names in Kalibre's (and JUCE's) metadata, and in the file.
constexpr std::pair<const char*, const char*> oggTags[] = { { "encoder", "ENCODER" }, { "id3title", "TITLE" }, { "id3artist", "ARTIST" },
                                                            { "id3album", "ALBUM" }, { "id3comment", "COMMENT" }, { "id3date", "DATE" },
                                                            { "id3genre", "GENRE" }, { "id3trackNumber", "TRACKNUMBER" } };

// The serial number: the one asked for, or one by chance (JUCE's Vorbis writer takes
// Random::getSystemRandom().nextInt()).
int serialFor (const WriterOptions& o) { return o.streamSerial.has_value() ? *o.streamSerial : (int) std::random_device {}(); }

// The channels given: up to the first null one (JUCE's are a null-terminated list).
int channelsGiven (const int* const* data, int most)
{
    int n = 0;
    while (n < most && data[n] != nullptr) ++n;
    return n;
}

struct OggVorbisEncoder final : Writer::Encoder
{
    OggVorbisEncoder (Writer::Sink& s, const WriterOptions& o) : sink (s), channels (std::max (0, o.numChannels))
    {
        using namespace kf::vorbis;
        vorbis_info_init (&vi);
        if (vorbis_encode_init_vbr (&vi, o.numChannels, (long) o.sampleRate, std::clamp ((float) o.qualityOptionIndex * 0.1f, 0.0f, 1.0f)) != 0)
        {
            vorbis_info_clear (&vi);
            return;
        }
        ok = true;
        vorbis_comment_init (&vc);
        for (const auto& [key, tag] : oggTags)
            if (const auto it = o.metadata.find (String (key)); it != o.metadata.end() && it->second.isNotEmpty())
                vorbis_comment_add_tag (&vc, tag, it->second.toRawUTF8());
        vorbis_analysis_init (&vd, &vi);
        vorbis_block_init (&vd, &vb);
        ogg_stream_init (&os, serialFor (o));
        ogg_packet header, headerComment, headerCode;
        vorbis_analysis_headerout (&vd, &vc, &header, &headerComment, &headerCode);
        ogg_stream_packetin (&os, &header);
        ogg_stream_packetin (&os, &headerComment);
        ogg_stream_packetin (&os, &headerCode);
        while (ogg_stream_flush (&os, &og) != 0)
        {
            sink.write (og.header, (size_t) og.header_len);
            sink.write (og.body, (size_t) og.body_len);
        }
    }

    ~OggVorbisEncoder() override
    {
        if (! ok) return;
        writeSamples (0);   // a zero-length packet: the end
        using namespace kf::vorbis;
        ogg_stream_clear (&os);
        vorbis_block_clear (&vb);
        vorbis_dsp_clear (&vd);
        vorbis_comment_clear (&vc);
        vorbis_info_clear (&vi);
    }

    bool writeInts (const int* const* data, int numSamples) override
    {
        if (numSamples > 0)
        {
            const double gain = 1.0 / 0x80000000u;
            float** const buffer = kf::vorbis::vorbis_analysis_buffer (&vd, numSamples);
            for (int i = channelsGiven (data, channels); --i >= 0;)
                if (float* dst = buffer[i])
                    for (int j = 0; j < numSamples; ++j) dst[j] = (float) (data[i][j] * gain);
        }
        writeSamples (numSamples);
        return true;
    }

    void writeSamples (int numSamples)
    {
        using namespace kf::vorbis;
        vorbis_analysis_wrote (&vd, numSamples);
        while (vorbis_analysis_blockout (&vd, &vb) == 1)
        {
            vorbis_analysis (&vb, nullptr);
            vorbis_bitrate_addblock (&vb);
            while (vorbis_bitrate_flushpacket (&vd, &op))
            {
                ogg_stream_packetin (&os, &op);
                while (ogg_stream_pageout (&os, &og) != 0)
                {
                    sink.write (og.header, (size_t) og.header_len);
                    sink.write (og.body, (size_t) og.body_len);
                    if (ogg_page_eos (&og)) break;
                }
            }
        }
    }

    Writer::Sink& sink;
    int channels;
    bool ok = false;
    ogg_stream_state os {};
    ogg_page og {};
    ogg_packet op {};
    kf::vorbis::vorbis_info vi {};
    kf::vorbis::vorbis_comment vc {};
    kf::vorbis::vorbis_dsp_state vd {};
    kf::vorbis::vorbis_block vb {};
};

struct OpusFileEncoder final : Writer::Encoder
{
    OpusFileEncoder (Writer::Sink& s, const WriterOptions& o) : sink (s), channels (std::max (0, o.numChannels))
    {
        OggOpusComments* comments = ope_comments_create();
        for (const auto& [key, tag] : oggTags)
            if (const auto it = o.metadata.find (String (key)); it != o.metadata.end() && it->second.isNotEmpty())
                ope_comments_add (comments, tag, it->second.toRawUTF8());
        const OpusEncCallbacks callbacks { &writeCallback, &closeCallback };
        int error = 0;
        // libopusenc draws its serial number from rand() as it starts, as JUCE's does; one asked
        // for is set before a page is written.
        encoder = ope_encoder_create_callbacks (&callbacks, this, comments, (opus_int32) o.sampleRate, channels, channels > 2 ? 1 : 0, &error);
        ope_comments_destroy (comments);
        if (encoder == nullptr || channels < 1 || channels > 8) return;
        ope_encoder_ctl (encoder, OPUS_SET_BITRATE (bitrateFor (o.qualityOptionIndex)));
        if (o.streamSerial.has_value()) ope_encoder_ctl (encoder, OPE_SET_SERIALNO (*o.streamSerial));
        // Opus keeps Vorbis's order; JUCE's channels are in the order of its channel types
        // (as the reader's setChannelOrder): juceOf[an Opus channel] is JUCE's for it.
        static constexpr int types[9][8] = { {}, { 3 }, { 1, 2 }, { 1, 3, 2 }, { 1, 2, 5, 6 }, { 1, 3, 2, 5, 6 },
                                             { 1, 3, 2, 5, 6, 4 }, { 1, 3, 2, 5, 6, 9, 4 }, { 1, 3, 2, 10, 11, 20, 21, 4 } };
        std::vector<int> opusOf ((size_t) channels);
        for (int i = 0; i < channels; ++i) opusOf[(size_t) i] = i;
        std::sort (opusOf.begin(), opusOf.end(), [&] (int a, int b) { return types[channels][a] < types[channels][b]; });
        juceOf.resize ((size_t) channels);
        for (int j = 0; j < channels; ++j) juceOf[(size_t) opusOf[(size_t) j]] = j;
        ok = true;
    }

    ~OpusFileEncoder() override
    {
        if (encoder == nullptr) return;
        if (ok) ope_encoder_drain (encoder);
        ope_encoder_destroy (encoder);
    }

    bool writeInts (const int* const* data, int numSamples) override
    {
        if (numSamples <= 0) return true;
        interleaved.resize ((size_t) numSamples * (size_t) channels);
        // As JUCE's: the Opus channels up to the last of the JUCE channels given, a missing
        // one in between from a buffer of silence, and every one after cleared.
        const int given = channelsGiven (data, channels);
        int opusGiven = 0;
        for (int opus = 0; opus < channels; ++opus)
            if (juceOf[(size_t) opus] < given) opusGiven = opus + 1;
        if (opusGiven > given && (int) silence.size() < numSamples) silence.resize ((size_t) numSamples);
        for (int opus = 0; opus < channels; ++opus)
        {
            const int juce = juceOf[(size_t) opus];
            const int* src = opus >= opusGiven ? nullptr : juce < given ? data[juce] : silence.data();
            float* dst = interleaved.data() + opus;
            for (int i = 0; i < numSamples; ++i, dst += channels)
                *dst = src != nullptr ? (float) ((1.0 / (1.0 + (double) 0x7fffffff)) * src[i]) : 0.0f;
        }
        return ope_encoder_write_float (encoder, interleaved.data(), numSamples) == OPE_OK;
    }

    static int bitrateFor (int index)
    {
        static constexpr int kbps[] = { 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 510 };
        if (index <= 0) return OPUS_AUTO;
        return 1000 * kbps[std::clamp (index - 1, 0, (int) std::size (kbps) - 1)];
    }
    static int writeCallback (void* me, const unsigned char* bytes, opus_int32 length)
    {
        return static_cast<OpusFileEncoder*> (me)->sink.write (bytes, (size_t) length) ? 0 : 1;
    }
    static int closeCallback (void*) { return 0; }

    Writer::Sink& sink;
    int channels;
    bool ok = false;
    OggOpusEnc* encoder = nullptr;
    std::vector<int> juceOf, silence;
    std::vector<float> interleaved;
};
} // namespace

std::unique_ptr<Writer::Encoder> Writer::makeOggVorbisEncoder (Sink& sink, const WriterOptions& o)
{
    auto e = std::make_unique<OggVorbisEncoder> (sink, o);
    if (! e->ok) return nullptr;
    return e;
}

std::unique_ptr<Writer::Encoder> Writer::makeOpusEncoder (Sink& sink, const WriterOptions& o)
{
    auto e = std::make_unique<OpusFileEncoder> (sink, o);
    if (! e->ok) return nullptr;
    return e;
}

bool Reader::hasCodecs() noexcept { return true; }

std::unique_ptr<Reader> Reader::makeFlac (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "FLAC file";
    r->codec = std::make_unique<FlacCodec> (*r, *r->source);
    if (r->sampleRate > 0) return r;   // as FlacAudioFormat::createReaderFor
    return nullptr;
}

std::unique_ptr<Reader> Reader::makeOpus (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "Opus file";
    r->codec = std::make_unique<OpusCodec> (*r, *r->source);
    if (r->sampleRate > 0) return r;   // as OpusAudioFormat::createReaderFor
    return nullptr;
}

std::unique_ptr<Reader> Reader::makeOgg (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "Ogg-Vorbis file";
    r->codec = std::make_unique<OggCodec> (*r, *r->source);
    if (r->sampleRate > 0) return r;
    return nullptr;
}
} // namespace kf::audio
