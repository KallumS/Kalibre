/*
    kf::audio - FLAC and Ogg Vorbis (decision 0195, layer 4) and Opus (layer 5), read
    and written (layer 6; 0199 layer 7, piece 8); written again for Kalibre (0201).

    Decoded and encoded by Kalibre's own copies of libFLAC, libogg, libvorbis, opusfile
    and libopusenc (Source/Framework/codecs, their names made "kf_..."). How they're
    driven decides the samples a file gives (where a read starts, when it seeks, how
    much is decoded at a time) and the bytes a file is written as, so each is driven
    as Kalibre always has driven it: the kept answers in Tests/App/References and the
    audio files tests hold it to that, whole files and damaged ones. Built only in the
    app's build (cmake/App.cmake), where the sources are.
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

#define OV_EXCLUDE_STATIC_CALLBACKS 1   // vorbisfile.h's ready-made callbacks for C's files: Kalibre gives its own

extern "C"
{
 #include "FLAC/all.h"
 #include "ogg/ogg.h"
 #include "opus/opusfile/include/opusfile.h"
 #include "opus/libopusenc/include/opusenc.h"
 #include "vorbis/vorbisenc.h"
 #include "vorbis/codec.h"
 #include "vorbis/vorbisfile.h"
}

namespace kf::audio
{
namespace
{
//==============================================================================
// What the readers share

// A stretch of samples, its end never before its start.
struct Span
{
    long long start = 0, end = 0;

    static Span of (long long s, long long e) { return { s, std::max (s, e) }; }
    static Span at (long long s) { return { s, s }; }
    bool isEmpty() const { return end <= start; }
    long long length() const { return end - start; }
    bool contains (long long x) const { return start <= x && x < end; }
    Span overlap (Span o) const { return of (std::max (start, o.start), std::min (end, o.end)); }
};

// Channels of 32-bit samples (whole numbers for FLAC, floats' bits for Ogg and Opus)
// in one block; a new size keeps nothing and clears nothing.
struct Room
{
    std::unique_ptr<int[]> block;
    size_t capacity = 0;
    int channels = 0, samples = 0;

    void setSize (int numChannels, int numSamples)
    {
        channels = std::max (0, numChannels);
        samples = std::max (0, numSamples);
        const auto needed = (size_t) channels * (size_t) samples;
        if (needed > capacity)
        {
            block.reset (new int[needed]);
            capacity = needed;
        }
    }

    int* channel (int i) { return block.get() + (size_t) i * (size_t) samples; }
};

// A reader that decodes into a buffer of samples (`room`, holding `buffered`) and copies
// from it. A read copies what the buffer holds of the stretch and has it filled where
// it holds none, until the stretch is read or a fill gives nothing more; what's left
// is silence.
struct BufferedCodec : Reader::Codec
{
    // Puts samples from about `from` in the buffer, saying where in `buffered`.
    virtual void fill (long long from) = 0;
    virtual bool usable() const { return true; }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        if (! usable()) return false;
        auto left = Span::of (startSample, startSample + numSamples);
        while (! left.isEmpty())
        {
            if (buffered.contains (left.start))
            {
                const auto here = left.overlap (buffered);
                const auto at = (long long) startOffset + (here.start - startSample);
                for (int i = std::min (numDest, room.channels); --i >= 0;)
                    if (dest[i] != nullptr)
                        std::memcpy (dest[i] + at, room.channel (i) + (here.start - buffered.start), (size_t) here.length() * sizeof (int));
                left = Span::of (here.end, left.end);
                continue;
            }
            fill (left.start);
            if (buffered.isEmpty() || ! buffered.contains (left.start)) break;
        }
        if (! left.isEmpty())
            for (int i = numDest; --i >= 0;)
                if (dest[i] != nullptr)
                    std::memset (dest[i] + startOffset + (left.start - startSample), 0, (size_t) left.length() * sizeof (int));
        return true;
    }

    Room room;
    Span buffered;
};

// Ogg Vorbis's and Opus's way to fill: a whole buffer from the place asked for (not
// before 0), seeking only when the decoder isn't already there, decoding until it's
// full or the stream ends, the rest zeroes.
struct StreamCodec : BufferedCodec
{
    virtual long long tell() = 0;
    virtual void seek (long long sample) = 0;
    // Decodes up to n samples into the buffer from `offset`; how many, 0 or less at the end.
    virtual int decode (int offset, int n) = 0;

    void fill (long long from) override
    {
        const auto start = std::max (0LL, from);
        buffered = Span::of (start, start + room.samples);
        if (buffered.start != tell()) seek (buffered.start);
        int offset = 0, left = (int) buffered.length();
        while (left > 0)
        {
            const int got = decode (offset, left);
            if (got <= 0) break;
            left -= got;
            offset += got;
        }
        if (left > 0)
            for (int i = 0; i < room.channels; ++i)
                std::fill (room.channel (i) + offset, room.channel (i) + offset + left, 0);
    }
};

// A seek asked for by Ogg's libraries, from the start, here or the end: always granted.
int seekIn (Reader::Source& in, long long offset, int whence)
{
    if (whence == SEEK_CUR) offset += in.position;
    else if (whence == SEEK_END) offset += in.total;
    in.setPosition (offset);
    return 0;
}

// The tags Ogg Vorbis and Opus files carry: Kalibre's name for each, and the file's.
constexpr std::pair<const char*, const char*> oggTags[] = { { "encoder", "ENCODER" }, { "id3title", "TITLE" }, { "id3artist", "ARTIST" },
                                                            { "id3album", "ALBUM" }, { "id3comment", "COMMENT" }, { "id3date", "DATE" },
                                                            { "id3genre", "GENRE" }, { "id3trackNumber", "TRACKNUMBER" } };

// Each tag Kalibre has a name for and the options give, by the file's name.
template <typename Add>
void addOggTags (const Metadata& m, Add&& add)
{
    for (const auto& [name, tag] : oggTags)
        if (const auto found = m.find (String (name)); found != m.end() && found->second.isNotEmpty())
            add (tag, found->second.toRawUTF8());
}

// A tag's text: UTF-8, as Vorbis comments are, kept as it is; one that isn't (another
// program's Latin-1, or damaged bytes) taken a byte a letter (21 December, audio-files.md).
String oggTagText (const char* value)
{
    const auto n = std::strlen (value);
    if (isUtf8 (reinterpret_cast<const unsigned char*> (value), (int) n)) return String (std::string (value, n));
    std::string text;
    for (size_t i = 0; i < n; ++i)
    {
        const auto c = (unsigned char) value[i];
        if (c < 0x80) text += (char) c;
        else
        {
            text += (char) (0xc0 | c >> 6);
            text += (char) (0x80 | (c & 0x3f));
        }
    }
    return String (std::move (text));
}

// Opus keeps Vorbis's channel order; Kalibre's is by speaker (left, right, centre, LFE,
// the surrounds, centre surround, the sides, the rears), for 1 to 8 channels. For each
// of Kalibre's channels, Opus's.
std::vector<int> opusChannelOf (int channels)
{
    // Each Opus channel's speaker, by its place in Kalibre's order of speakers.
    static constexpr int speakers[9][8] = { {}, { 3 }, { 1, 2 }, { 1, 3, 2 }, { 1, 2, 5, 6 }, { 1, 3, 2, 5, 6 },
                                            { 1, 3, 2, 5, 6, 4 }, { 1, 3, 2, 5, 6, 9, 4 }, { 1, 3, 2, 10, 11, 20, 21, 4 } };
    std::vector<int> order ((size_t) channels);
    for (int i = 0; i < channels; ++i) order[(size_t) i] = i;
    std::sort (order.begin(), order.end(), [channels] (int a, int b) { return speakers[channels][a] < speakers[channels][b]; });
    return order;
}

//==============================================================================
// FLAC

struct FlacCodec final : BufferedCodec
{
    FlacCodec (Reader& r, Reader::Source& in) : reader (r), input (in)
    {
        reader.lengthInSamples = 0;
        decoder = FLAC__stream_decoder_new();
        ok = FLAC__stream_decoder_init_stream (decoder, read, seekTo, tellAt, lengthOf, atEnd, gotFrame, gotInfo, gotError, this)
               == FLAC__STREAM_DECODER_INIT_STATUS_OK;
        if (! ok) return;
        FLAC__stream_decoder_process_until_end_of_metadata (decoder);
        if (reader.lengthInSamples == 0 && reader.sampleRate > 0)
        {
            // No length in the stream's info: counted by decoding it all, then back to the start.
            countingOnly = true;
            FLAC__stream_decoder_process_until_end_of_stream (decoder);
            countingOnly = false;
            const auto length = reader.lengthInSamples;
            FLAC__stream_decoder_reset (decoder);
            FLAC__stream_decoder_process_until_end_of_metadata (decoder);
            reader.lengthInSamples = length;
        }
    }

    ~FlacCodec() override { FLAC__stream_decoder_delete (decoder); }

    bool usable() const override { return ok; }

    void fill (long long from) override
    {
        if (from >= reader.lengthInSamples)
        {
            buffered = Span::at (from);
            return;
        }
        if (from < buffered.start || std::max (buffered.end, buffered.start + 511) < from)
        {
            // Not next: seek to a multiple of 512 at or before it (libFLAC has been known to
            // crash on seeks more exact), and fill from there on the next turn.
            buffered = Span::at (from & ~511);
            FLAC__stream_decoder_seek_absolute (decoder, (FLAC__uint64) buffered.start);
            return;
        }
        buffered = Span::at (buffered.end);
        FLAC__stream_decoder_process_single (decoder);
    }

    void useInfo (const FLAC__StreamMetadata_StreamInfo& info)
    {
        reader.sampleRate = info.sample_rate;
        reader.bitsPerSample = info.bits_per_sample;
        reader.lengthInSamples = (unsigned int) info.total_samples;   // only 32 bits of it, as Kalibre always has
        reader.numChannels = info.channels;
        room.setSize ((int) reader.numChannels, 2 * (int) info.max_blocksize);
    }

    void useFrame (const FLAC__int32* const channels[], int numSamples)
    {
        if (countingOnly)
        {
            reader.lengthInSamples += numSamples;
            return;
        }
        if (numSamples > room.samples) room.setSize ((int) reader.numChannels, numSamples);
        // Left-justified to 32 bits; a missing channel takes the last one before it.
        const auto shift = 32 - reader.bitsPerSample;
        for (int i = 0; i < (int) reader.numChannels; ++i)
        {
            const FLAC__int32* from = channels[i];
            for (int k = i; from == nullptr && k > 0;) from = channels[--k];
            if (from == nullptr) continue;
            auto* to = room.channel (i);
            for (int j = 0; j < numSamples; ++j) to[j] = (int) ((unsigned int) from[j] << shift);
        }
        buffered = Span::of (buffered.start, buffered.start + numSamples);
    }

    static FlacCodec& of (void* me) { return *static_cast<FlacCodec*> (me); }

    static FLAC__StreamDecoderReadStatus read (const FLAC__StreamDecoder*, FLAC__byte buffer[], size_t* bytes, void* me)
    {
        *bytes = (size_t) std::max (0, of (me).input.read (buffer, (int) *bytes));
        return FLAC__STREAM_DECODER_READ_STATUS_CONTINUE;
    }

    static FLAC__StreamDecoderSeekStatus seekTo (const FLAC__StreamDecoder*, FLAC__uint64 offset, void* me)
    {
        of (me).input.setPosition ((int) offset);   // as an int, as Kalibre always has
        return FLAC__STREAM_DECODER_SEEK_STATUS_OK;
    }

    static FLAC__StreamDecoderTellStatus tellAt (const FLAC__StreamDecoder*, FLAC__uint64* offset, void* me)
    {
        *offset = (FLAC__uint64) of (me).input.position;
        return FLAC__STREAM_DECODER_TELL_STATUS_OK;
    }

    static FLAC__StreamDecoderLengthStatus lengthOf (const FLAC__StreamDecoder*, FLAC__uint64* length, void* me)
    {
        *length = (FLAC__uint64) of (me).input.total;
        return FLAC__STREAM_DECODER_LENGTH_STATUS_OK;
    }

    static FLAC__bool atEnd (const FLAC__StreamDecoder*, void* me) { return of (me).input.exhausted(); }

    static FLAC__StreamDecoderWriteStatus gotFrame (const FLAC__StreamDecoder*, const FLAC__Frame* frame, const FLAC__int32* const buffer[], void* me)
    {
        of (me).useFrame (buffer, (int) frame->header.blocksize);
        return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
    }

    static void gotInfo (const FLAC__StreamDecoder*, const FLAC__StreamMetadata* metadata, void* me) { of (me).useInfo (metadata->data.stream_info); }
    static void gotError (const FLAC__StreamDecoder*, FLAC__StreamDecoderErrorStatus, void*) {}

    Reader& reader;
    Reader::Source& input;
    FLAC__StreamDecoder* decoder = nullptr;
    bool ok = false, countingOnly = false;
};

//==============================================================================
// Ogg Vorbis: 16 bits said, floats given

struct OggCodec final : StreamCodec
{
    OggCodec (Reader& r, Reader::Source& in) : reader (r)
    {
        reader.sampleRate = 0;
        reader.usesFloatingPointData = true;
        ov_callbacks callbacks {};
        callbacks.read_func = read;
        callbacks.seek_func = seekTo;
        callbacks.close_func = close;
        callbacks.tell_func = tellAt;
        if (ov_open_callbacks (&in, &file, nullptr, 0, callbacks) != 0) return;

        auto* comment = ov_comment (&file, -1);
        for (const auto& [name, tag] : oggTags)
            if (const char* value = vorbis_comment_query (comment, tag, 0)) reader.metadata[String (name)] = oggTagText (value);
        const auto* info = ov_info (&file, -1);
        reader.lengthInSamples = (uint32_t) ov_pcm_total (&file, -1);   // only 32 bits of it, as Kalibre always has
        reader.numChannels = (unsigned int) info->channels;
        reader.bitsPerSample = 16;
        reader.sampleRate = (double) info->rate;
        room.setSize ((int) reader.numChannels, (int) std::min<long long> (reader.lengthInSamples, 4096));
    }

    ~OggCodec() override { ov_clear (&file); }

    long long tell() override { return ov_pcm_tell (&file); }
    void seek (long long sample) override { ov_pcm_seek (&file, sample); }

    int decode (int offset, int n) override
    {
        float** channels = nullptr;
        int bitStream = 0;
        const auto got = (int) ov_read_float (&file, &channels, n, &bitStream);
        if (got <= 0) return got;
        for (int i = std::min ((int) reader.numChannels, room.channels); --i >= 0;)
            std::memcpy (room.channel (i) + offset, channels[i], (size_t) got * sizeof (float));
        return got;
    }

    static Reader::Source& in (void* source) { return *static_cast<Reader::Source*> (source); }
    static size_t read (void* to, size_t size, size_t count, void* source) { return (size_t) std::max (0, in (source).read (to, (int) (size * count))) / size; }
    static int seekTo (void* source, ogg_int64_t offset, int whence) { return seekIn (in (source), offset, whence); }
    static int close (void*) { return 0; }
    static long tellAt (void* source) { return (long) in (source).position; }

    Reader& reader;
    OggVorbis_File file {};
};

//==============================================================================
// Opus: always 48 kHz floats, the channels in Kalibre's order

struct OpusCodec final : StreamCodec
{
    OpusCodec (Reader& r, Reader::Source& in) : reader (r)
    {
        reader.sampleRate = 0;
        reader.usesFloatingPointData = true;
        const OpusFileCallbacks callbacks { read, seekTo, tellAt, nullptr };
        int error = 0;
        file = op_open_callbacks (&in, &callbacks, nullptr, 0, &error);
        if (file == nullptr) return;
        // Opus's orders are known for 1 to 8 channels; a file with more is refused.
        const auto channels = op_channel_count (file, -1);
        if (channels < 1 || channels > 8) return;

        reader.lengthInSamples = op_pcm_total (file, -1);
        reader.numChannels = (unsigned int) channels;
        reader.bitsPerSample = 32;
        reader.sampleRate = 48000.0;
        opusOf = opusChannelOf (channels);
        if (const auto* tags = op_tags (file, -1))
            for (const auto& [name, tag] : oggTags)
                if (const char* value = opus_tags_query (tags, tag, 0)) reader.metadata[String (name)] = oggTagText (value);
        room.setSize (channels, (int) std::max (0LL, std::min<long long> (reader.lengthInSamples, 4096)));
        interleaved.resize ((size_t) room.samples * (size_t) channels);
    }

    ~OpusCodec() override
    {
        if (file != nullptr) op_free (file);
    }

    long long tell() override { return op_pcm_tell (file); }
    void seek (long long sample) override { op_pcm_seek (file, sample); }

    int decode (int offset, int n) override
    {
        const int channels = (int) reader.numChannels;
        const auto got = op_read_float (file, interleaved.data(), n * channels, nullptr);
        if (got <= 0) return got;
        for (int i = std::min (channels, room.channels); --i >= 0;)
        {
            auto* to = reinterpret_cast<float*> (room.channel (i) + offset);   // the room holds the floats' bits
            const auto from = opusOf[(size_t) i];
            for (int j = 0; j < got; ++j) to[j] = interleaved[(size_t) (j * channels + from)];
        }
        return got;
    }

    static Reader::Source& in (void* source) { return *static_cast<Reader::Source*> (source); }
    static int read (void* source, unsigned char* to, int bytes) { return in (source).read (to, bytes); }
    static int seekTo (void* source, opus_int64 offset, int whence) { return seekIn (in (source), offset, whence); }
    static opus_int64 tellAt (void* source) { return (opus_int64) in (source).position; }

    Reader& reader;
    OggOpusFile* file = nullptr;
    std::vector<int> opusOf;   // for each of Kalibre's channels, Opus's
    std::vector<float> interleaved;
};

//==============================================================================
// Writing FLAC: 16 or 24 bits, its stream info written again over the first at the end

struct FlacEncoder final : Writer::Encoder
{
    FlacEncoder (Writer::Sink& s, const WriterOptions& o)
        : sink (s), channels ((unsigned) std::max (0, o.numChannels)), bits ((unsigned) o.bitsPerSample),
          streamStart (std::max (0LL, s.position))
    {
        encoder = FLAC__stream_encoder_new();
        if (o.qualityOptionIndex > 0) FLAC__stream_encoder_set_compression_level (encoder, (uint32_t) std::min (8, o.qualityOptionIndex));
        FLAC__stream_encoder_set_do_mid_side_stereo (encoder, channels == 2);
        FLAC__stream_encoder_set_loose_mid_side_stereo (encoder, channels == 2);
        FLAC__stream_encoder_set_channels (encoder, channels);
        FLAC__stream_encoder_set_bits_per_sample (encoder, std::min (24u, bits));
        FLAC__stream_encoder_set_sample_rate (encoder, (unsigned int) o.sampleRate);
        FLAC__stream_encoder_set_blocksize (encoder, 0);
        FLAC__stream_encoder_set_do_escape_coding (encoder, true);
        // Its tags, as Vorbis comments, when it has any.
        addOggTags (o.metadata, [this] (const char* tag, const char* text) { said.push_back (std::string (tag) + "=" + text); });
        if (const auto isrc = o.metadata.find ("isrc"); isrc != o.metadata.end() && isrc->second.isNotEmpty()) said.push_back ("ISRC=" + isrc->second.toStdString());
        if (! said.empty())
        {
            comments.type = FLAC__METADATA_TYPE_VORBIS_COMMENT;
            comments.length = 8;   // the writer's name's length and how many there are (the name itself is the library's to add)
            for (auto& s : said)
            {
                entries.push_back ({ (FLAC__uint32) s.size(), reinterpret_cast<FLAC__byte*> (s.data()) });
                comments.length += 4 + (unsigned) s.size();
            }
            comments.data.vorbis_comment.num_comments = (FLAC__uint32) entries.size();
            comments.data.vorbis_comment.comments = entries.data();
            FLAC__stream_encoder_set_metadata (encoder, blocks, 1);
        }
        ok = FLAC__stream_encoder_init_stream (encoder, wrote, seekTo, tellAt, gotInfo, this) == FLAC__STREAM_ENCODER_INIT_STATUS_OK;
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
        if (shift <= 0) return FLAC__stream_encoder_process (encoder, (const FLAC__int32**) data, (unsigned) numSamples) != 0;
        // Each channel shifted down to the file's depth, up to the first null one.
        shifted.resize ((size_t) channels * (size_t) numSamples);
        pointers.assign ((size_t) channels + 1, nullptr);
        for (unsigned int i = 0; i < channels && data[i] != nullptr; ++i)
        {
            auto* d = shifted.data() + i * (size_t) numSamples;
            pointers[i] = d;
            for (int j = 0; j < numSamples; ++j) d[j] = data[i][j] >> shift;
        }
        return FLAC__stream_encoder_process (encoder, (const FLAC__int32**) pointers.data(), (unsigned) numSamples) != 0;
    }

    // v's low `bytes` bytes, most significant first.
    static void putBE (uint32_t v, unsigned char* at, int bytes)
    {
        for (int i = bytes; --i >= 0; v >>= 8) at[i] = (unsigned char) (v & 0xff);
    }

    // The finished stream info (lengths, sizes, the MD5) over the one written at the start,
    // with its block's length before it.
    void rewriteInfo (const FLAC__StreamMetadata_StreamInfo& info)
    {
        unsigned char block[4 + FLAC__STREAM_METADATA_STREAMINFO_LENGTH];
        unsigned char* b = block + 4;
        const unsigned int channelsLess1 = info.channels - 1, bitsLess1 = info.bits_per_sample - 1;
        putBE (FLAC__STREAM_METADATA_STREAMINFO_LENGTH, block, 4);
        putBE (info.min_blocksize, b, 2);
        putBE (info.max_blocksize, b + 2, 2);
        putBE (info.min_framesize, b + 4, 3);
        putBE (info.max_framesize, b + 7, 3);
        b[10] = (unsigned char) ((info.sample_rate >> 12) & 0xff);
        b[11] = (unsigned char) ((info.sample_rate >> 4) & 0xff);
        b[12] = (unsigned char) (((info.sample_rate & 0x0f) << 4) | (channelsLess1 << 1) | (bitsLess1 >> 4));
        b[13] = (unsigned char) (((bitsLess1 & 0x0f) << 4) | (unsigned int) ((info.total_samples >> 32) & 0x0f));
        putBE ((uint32_t) info.total_samples, b + 14, 4);
        std::memcpy (b + 18, info.md5sum, 16);
        sink.position = streamStart + 4;   // past "fLaC"
        sink.write (block, sizeof (block));
    }

    static FlacEncoder& of (void* me) { return *static_cast<FlacEncoder*> (me); }
    static FLAC__StreamEncoderWriteStatus wrote (const FLAC__StreamEncoder*, const FLAC__byte buffer[], size_t bytes, unsigned, unsigned, void* me)
    {
        return of (me).sink.write (buffer, bytes) ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK : FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
    }
    static FLAC__StreamEncoderSeekStatus seekTo (const FLAC__StreamEncoder*, FLAC__uint64, void*) { return FLAC__STREAM_ENCODER_SEEK_STATUS_UNSUPPORTED; }
    static FLAC__StreamEncoderTellStatus tellAt (const FLAC__StreamEncoder*, FLAC__uint64* at, void* me)
    {
        *at = (FLAC__uint64) of (me).sink.position;
        return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
    }
    static void gotInfo (const FLAC__StreamEncoder*, const FLAC__StreamMetadata* m, void* me) { of (me).rewriteInfo (m->data.stream_info); }

    Writer::Sink& sink;
    FLAC__StreamEncoder* encoder = nullptr;
    std::vector<std::string> said;
    std::vector<FLAC__StreamMetadata_VorbisComment_Entry> entries;
    FLAC__StreamMetadata comments {};
    FLAC__StreamMetadata* blocks[1] { &comments };
    unsigned int channels, bits;
    long long streamStart;
    bool ok = false;
    std::vector<int> shifted;
    std::vector<int*> pointers;
};

//==============================================================================
// Writing Ogg Vorbis and Opus (0199 layer 7, piece 8, step d)

// The stream's serial number: the one asked for, or one by chance.
int serialFor (const WriterOptions& o) { return o.streamSerial.has_value() ? *o.streamSerial : (int) std::random_device {}(); }

// How many channels are given: up to the first null one.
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
        vorbis_info_init (&info);
        if (vorbis_encode_init_vbr (&info, o.numChannels, (long) o.sampleRate, std::clamp ((float) o.qualityOptionIndex * 0.1f, 0.0f, 1.0f)) != 0)
        {
            vorbis_info_clear (&info);
            return;
        }
        ok = true;
        vorbis_comment_init (&comment);
        addOggTags (o.metadata, [this] (const char* tag, const char* text) { vorbis_comment_add_tag (&comment, tag, text); });
        vorbis_analysis_init (&state, &info);
        vorbis_block_init (&state, &block);
        ogg_stream_init (&stream, serialFor (o));
        // The three header packets, each page of them written at once.
        ogg_packet header, comments, codebooks;
        vorbis_analysis_headerout (&state, &comment, &header, &comments, &codebooks);
        for (auto* packet : { &header, &comments, &codebooks }) ogg_stream_packetin (&stream, packet);
        while (ogg_stream_flush (&stream, &page) != 0) writePage();
    }

    ~OggVorbisEncoder() override
    {
        if (! ok) return;
        encode (0);   // none: the end of the stream
        ogg_stream_clear (&stream);
        vorbis_block_clear (&block);
        vorbis_dsp_clear (&state);
        vorbis_comment_clear (&comment);
        vorbis_info_clear (&info);
    }

    bool writeInts (const int* const* data, int numSamples) override
    {
        if (numSamples > 0)
        {
            const double toFloat = 1.0 / 0x80000000u;
            float** const into = vorbis_analysis_buffer (&state, numSamples);
            for (int i = channelsGiven (data, channels); --i >= 0;)
                if (float* d = into[i])
                    for (int j = 0; j < numSamples; ++j) d[j] = (float) (data[i][j] * toFloat);
        }
        encode (numSamples);
        return true;
    }

    // The samples given to the analysis, every block it makes encoded, every page written.
    void encode (int numSamples)
    {
        vorbis_analysis_wrote (&state, numSamples);
        while (vorbis_analysis_blockout (&state, &block) == 1)
        {
            vorbis_analysis (&block, nullptr);
            vorbis_bitrate_addblock (&block);
            while (vorbis_bitrate_flushpacket (&state, &packet))
            {
                ogg_stream_packetin (&stream, &packet);
                while (ogg_stream_pageout (&stream, &page) != 0)
                {
                    writePage();
                    if (ogg_page_eos (&page)) break;
                }
            }
        }
    }

    void writePage()
    {
        sink.write (page.header, (size_t) page.header_len);
        sink.write (page.body, (size_t) page.body_len);
    }

    Writer::Sink& sink;
    int channels;
    bool ok = false;
    ogg_stream_state stream {};
    ogg_page page {};
    ogg_packet packet {};
    vorbis_info info {};
    vorbis_comment comment {};
    vorbis_dsp_state state {};
    vorbis_block block {};
};

struct OpusFileEncoder final : Writer::Encoder
{
    OpusFileEncoder (Writer::Sink& s, const WriterOptions& o) : sink (s), channels (std::max (0, o.numChannels))
    {
        OggOpusComments* comments = ope_comments_create();
        addOggTags (o.metadata, [comments] (const char* tag, const char* text) { ope_comments_add (comments, tag, text); });
        const OpusEncCallbacks callbacks { &wrote, &close };
        int error = 0;
        // libopusenc draws its serial number from rand() as it starts; one asked for is
        // set before a page is written.
        encoder = ope_encoder_create_callbacks (&callbacks, this, comments, (opus_int32) o.sampleRate, channels, channels > 2 ? 1 : 0, &error);
        ope_comments_destroy (comments);
        if (encoder == nullptr || channels < 1 || channels > 8) return;
        ope_encoder_ctl (encoder, OPUS_SET_BITRATE (bitrateFor (o.qualityOptionIndex)));
        if (o.streamSerial.has_value()) ope_encoder_ctl (encoder, OPE_SET_SERIALNO (*o.streamSerial));
        const auto opusOf = opusChannelOf (channels);
        ourOf.resize ((size_t) channels);
        for (int ours = 0; ours < channels; ++ours) ourOf[(size_t) opusOf[(size_t) ours]] = ours;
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
        // The Opus channels up to the last that one given goes to; one among them not
        // given is silence (from a block of zeroes), and every one after it zeroes.
        const int given = channelsGiven (data, channels);
        int opusGiven = 0;
        for (int opus = 0; opus < channels; ++opus)
            if (ourOf[(size_t) opus] < given) opusGiven = opus + 1;
        if (opusGiven > given && (int) silence.size() < numSamples) silence.resize ((size_t) numSamples);
        for (int opus = 0; opus < channels; ++opus)
        {
            const int ours = ourOf[(size_t) opus];
            const int* from = opus >= opusGiven ? nullptr : ours < given ? data[ours] : silence.data();
            float* to = interleaved.data() + opus;
            for (int i = 0; i < numSamples; ++i, to += channels)
                *to = from != nullptr ? (float) ((1.0 / (1.0 + (double) 0x7fffffff)) * from[i]) : 0.0f;
        }
        return ope_encoder_write_float (encoder, interleaved.data(), numSamples) == OPE_OK;
    }

    // The bitrate for a quality option: 0 automatic, 1 to 11 from 64 to 510 kbps.
    static int bitrateFor (int index)
    {
        static constexpr int kbps[] = { 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 510 };
        if (index <= 0) return OPUS_AUTO;
        return 1000 * kbps[std::clamp (index - 1, 0, (int) std::size (kbps) - 1)];
    }

    static int wrote (void* me, const unsigned char* bytes, opus_int32 length)
    {
        return static_cast<OpusFileEncoder*> (me)->sink.write (bytes, (size_t) length) ? 0 : 1;
    }
    static int close (void*) { return 0; }

    Writer::Sink& sink;
    int channels;
    bool ok = false;
    OggOpusEnc* encoder = nullptr;
    std::vector<int> ourOf, silence;   // ourOf: for each Opus channel, Kalibre's
    std::vector<float> interleaved;
};

// An encoder, or null when it didn't start.
template <typename Kind>
std::unique_ptr<Writer::Encoder> started (Writer::Sink& sink, const WriterOptions& o)
{
    auto e = std::make_unique<Kind> (sink, o);
    if (! e->ok) return nullptr;
    return e;
}

} // namespace

bool Reader::hasCodecs() noexcept { return true; }

std::unique_ptr<Writer::Encoder> Writer::makeFlacEncoder (Sink& sink, const WriterOptions& o)      { return started<FlacEncoder> (sink, o); }
std::unique_ptr<Writer::Encoder> Writer::makeOggVorbisEncoder (Sink& sink, const WriterOptions& o) { return started<OggVorbisEncoder> (sink, o); }
std::unique_ptr<Writer::Encoder> Writer::makeOpusEncoder (Sink& sink, const WriterOptions& o)      { return started<OpusFileEncoder> (sink, o); }

std::unique_ptr<Reader> Reader::makeFlac (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "FLAC file";
    r->codec = std::make_unique<FlacCodec> (*r, *r->source);
    return r->sampleRate > 0 ? std::move (r) : nullptr;   // none found: not one
}

std::unique_ptr<Reader> Reader::makeOgg (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "Ogg-Vorbis file";
    r->codec = std::make_unique<OggCodec> (*r, *r->source);
    return r->sampleRate > 0 ? std::move (r) : nullptr;   // none found: not one
}

std::unique_ptr<Reader> Reader::makeOpus (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "Opus file";
    r->codec = std::make_unique<OpusCodec> (*r, *r->source);
    return r->sampleRate > 0 ? std::move (r) : nullptr;   // none found: not one
}
} // namespace kf::audio
