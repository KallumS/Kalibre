/*
    kf::audio - Kalibre's own audio files (decision 0195; written again for Kalibre, 0201).

    Reading WAV and AIFF (and, through the decoders in AudioCodecs.cpp, AudioMp3.cpp
    and AudioSystem.cpp, FLAC, Ogg Vorbis, Opus, MP3 and the system's own kinds), and
    writing WAV, AIFF, FLAC, Ogg Vorbis and Opus. Every sample reads as a float (whole
    numbers scaled by 2^-31; a float file's samples as they are), the tags under the
    names Kalibre has always kept them by ("acid tempo", "Loop0Start", "IART" ...), and
    a damaged file is refused or read as it always was: the kept answers in
    Tests/App/References and the app tests (TestOwnAudioFiles.cpp) hold it to that,
    file by file and sample by sample. The manual: docs/framework/audio-files.md.
*/

#pragma once

#include "Files.h"
#include "Text.h"

#include <bit>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kf::audio
{
// A file's tags: each name with its text.
using Metadata = std::map<String, String>;

// The names of the tags Kalibre reads and writes itself.
namespace tags
{
    inline constexpr const char* acidOneShot = "acid one shot";
    inline constexpr const char* acidTempo = "acid tempo";
    inline constexpr const char* riffInfoArtist = "IART";
    inline constexpr const char* riffInfoComment = "CMNT";
    inline constexpr const char* riffInfoDateCreated = "ICRD";
    inline constexpr const char* riffInfoGenre = "GENR";
    inline constexpr const char* riffInfoProductName = "IPRD";
    inline constexpr const char* riffInfoTitle = "INAM";
    inline constexpr const char* riffInfoTrackNumber = "TRCK";
    inline constexpr const char* internationalStandardRecordingCode = "international standard recording code";
}

// A tag's text, or the fallback when the file hasn't it.
String valueOf (const Metadata&, const String& name, const String& fallback = {});

class Reader
{
public:
    // A WAV (RIFF or RF64) or AIFF (AIFF or AIFC), known by its first bytes, not its
    // name; then FLAC, then Ogg Vorbis. Null when it's none of them, or too damaged.
    static std::unique_ptr<Reader> open (const File& file);

    // The same, from bytes in memory (the tests' made-up files).
    static std::unique_ptr<Reader> fromBytes (std::string bytes);

    // Only the one kind.
    static std::unique_ptr<Reader> openWav (const File& file);
    static std::unique_ptr<Reader> openAiff (const File& file);
    static std::unique_ptr<Reader> wavFromBytes (std::string bytes);
    static std::unique_ptr<Reader> aiffFromBytes (std::string bytes);

    // A WAV or AIFF mapped into memory instead of read through a stream (layer 3):
    // samples are made floats straight from the map, nothing copied first, and only
    // the parts read are loaded from the disk. The same answers as open(); null for
    // what open() refuses, and for an empty file.
    static std::unique_ptr<Reader> openMapped (const File& file);
    bool isMapped() const noexcept;

    // FLAC and Ogg Vorbis (layer 4), decoded by Kalibre's own copies of libFLAC and
    // libvorbis. Only in the app's build, which has the codecs (hasCodecs()); null
    // elsewhere.
    static std::unique_ptr<Reader> openFlac (const File& file);
    static std::unique_ptr<Reader> openOgg (const File& file);
    static std::unique_ptr<Reader> flacFromBytes (std::string bytes);
    static std::unique_ptr<Reader> oggFromBytes (std::string bytes);
    // Opus (layer 5), by Kalibre's own copy of opusfile: 48 kHz floats, 1 to 8
    // channels in the usual order. Only when asked for by name: open() doesn't try it.
    // "Opus file".
    static std::unique_ptr<Reader> openOpus (const File& file);
    static std::unique_ptr<Reader> opusFromBytes (std::string bytes);
    static bool hasCodecs() noexcept;

    // MP3 by Kalibre's own reader (layer 5): frames found as Kalibre always has found
    // them (so the same length and every sample at the same place), each decoded by
    // minimp3. Used on Linux, and on Windows before Windows Media. Only in the app's
    // build (hasCodecs()). "MP3 file".
    static std::unique_ptr<Reader> openMp3 (const File& file);
    static std::unique_ptr<Reader> mp3FromBytes (std::string bytes);

    // M4A (AAC and Apple Lossless), CAF, MP3 and the rest through the system's own
    // decoder (layer 5): Core Audio's on the Mac ("CoreAudio supported file", floats,
    // a CAF's tags), Windows Media's on Windows ("Windows Media"). Not tried by open()
    // and fromBytes(), which keep to what Kalibre's own code reads. Null where the
    // system has none (Linux: hasSystemDecoder()).
    static std::unique_ptr<Reader> openSystem (const File& file);
    static std::unique_ptr<Reader> systemFromBytes (std::string bytes);
    static bool hasSystemDecoder() noexcept;

    // Any file (layer 6): each kind whose extensions the file has, in this order: WAV
    // (.wav .bwf), AIFF (.aiff .aif), FLAC, Ogg Vorbis, Opus, then on the Mac the
    // system's and MP3, elsewhere MP3 and, on Windows, the system's; the next tried
    // when one refuses. WAV and AIFF are read mapped into memory where they can be.
    // A WAV, AIFF, FLAC or Ogg file named .mp3 is read as what it is. Null if none
    // reads it.
    static std::unique_ptr<Reader> openAny (const File& file);
    // The extensions the system's decoder is offered (".m4a", ...): Core Audio's own
    // list, or Windows Media's; none on Linux.
    static const std::vector<String>& systemExtensions();
    // Every extension openAny tries, in its order, with repeats.
    static std::vector<String> allExtensions();

    // Another decoder inside Kalibre's reader, so code reading sound needn't know
    // whose it is. readSamples gives 32-bit whole numbers, left-justified (or a
    // float's bits when usesFloatingPointData), into dest[c] from startOffset.
    struct Decoder
    {
        virtual ~Decoder() = default;
        virtual bool readSamples (int* const* dest, int numDestChannels, int startOffset, long long startSample, int numSamples) = 0;
    };
    struct Header
    {
        String formatName;
        double sampleRate = 0;
        unsigned int numChannels = 0, bitsPerSample = 0;
        long long lengthInSamples = 0;
        bool usesFloatingPointData = false;
        Metadata metadata;
    };
    static std::unique_ptr<Reader> fromDecoder (std::unique_ptr<Decoder>, Header);

    ~Reader();

    String formatName;                // "WAV file", "AIFF file", "FLAC file" ...
    double sampleRate = 0;
    unsigned int numChannels = 0;
    unsigned int bitsPerSample = 0;
    long long lengthInSamples = 0;
    bool usesFloatingPointData = false;
    Metadata metadata;

    // Samples as floats: before the start and past the end are silence; channels
    // asked for that the file hasn't are silence, or with fillLeftover a copy of the
    // last one read; a null channel pointer is passed over.
    bool read (float* const* dest, int numDestChannels, long long startSample, int numSamples,
               bool fillLeftoverChannelsWithCopies = false);

    // The lowest and highest sample of each channel over a stretch, for waveforms
    // (silence before the start and past the end counts; nothing read gives 0 and 0).
    struct Levels { float lowest = 0, highest = 0; };
    void readMaxLevels (long long startSample, long long numSamples, Levels* results, int numChannelsToRead);

    struct Source;   // where the bytes come from: a file, memory or a mapped file (AudioSource.h)
    struct Codec;    // a decoder: FLAC, Ogg or Opus (AudioCodecs.cpp), MP3 (AudioMp3.cpp), the system's (AudioSystem.cpp)

private:
    Reader();
    static std::unique_ptr<Reader> makeFrom (std::unique_ptr<Source>, int kinds);
    static std::unique_ptr<Reader> make (std::unique_ptr<Source>, int kinds);
    static std::unique_ptr<Reader> makeFlac (std::unique_ptr<Source>);     // AudioCodecs.cpp, or null
    static std::unique_ptr<Reader> makeOgg (std::unique_ptr<Source>);
    static std::unique_ptr<Reader> makeOpus (std::unique_ptr<Source>);
    static std::unique_ptr<Reader> makeSystem (std::unique_ptr<Source>);   // AudioSystem.cpp
    static std::unique_ptr<Reader> makeMp3 (std::unique_ptr<Source>);      // AudioMp3.cpp, or null
    bool readDecoded (float* const* dest, int numDestChannels, long long startSample, int numSamples, bool fillLeftover);

    // The frames from one sample on: from the map where they're all there, otherwise
    // read into scratch (zeroes past the file's end).
    const unsigned char* framesAt (long long sample, int frames, std::vector<unsigned char>& scratch);

    // Calls fn with the decoder for this file's depth and byte order, which makes one
    // sample a 32-bit whole number, left-justified (a float file's: its bits), so the
    // choice is made once a stretch, not once a sample.
    template <typename Fn>
    void withDecoder (Fn&& fn) const
    {
        constexpr bool machineLittle = std::endian::native == std::endian::little;
        const auto word16 = [] (const unsigned char* p, bool little)
        {
            uint16_t u;
            std::memcpy (&u, p, 2);
            return little == machineLittle ? u : (uint16_t) (u >> 8 | u << 8);
        };
        const auto word32 = [] (const unsigned char* p, bool little)
        {
            uint32_t u;
            std::memcpy (&u, p, 4);
            return little == machineLittle ? u : (u >> 24 | (u >> 8 & 0xff00u) | (u << 8 & 0xff0000u) | u << 24);
        };
        const auto le16 = [word16] (const unsigned char* p) { return (int32_t) ((uint32_t) word16 (p, true) << 16); };
        const auto be16 = [word16] (const unsigned char* p) { return (int32_t) ((uint32_t) word16 (p, false) << 16); };
        const auto le24 = [] (const unsigned char* p) { return (int32_t) (((uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16) << 8); };
        const auto be24 = [] (const unsigned char* p) { return (int32_t) (((uint32_t) p[2] | (uint32_t) p[1] << 8 | (uint32_t) p[0] << 16) << 8); };
        const auto le32 = [word32] (const unsigned char* p) { return (int32_t) word32 (p, true); };
        const auto be32 = [word32] (const unsigned char* p) { return (int32_t) word32 (p, false); };
        // 8 bits: an AIFF's are signed, a WAV's unsigned (128 is silence).
        const auto signed8 = [] (const unsigned char* p) { return (int32_t) ((uint32_t) p[0] << 24); };
        const auto unsigned8 = [] (const unsigned char* p) { return (int32_t) ((uint32_t) (unsigned char) (p[0] - 128) << 24); };
        switch (bitsPerSample)
        {
            case 8:  if (isAiff) fn (signed8); else fn (unsigned8); break;
            case 16: if (littleEndian) fn (le16); else fn (be16); break;
            case 24: if (littleEndian) fn (le24); else fn (be24); break;
            default: if (littleEndian) fn (le32); else fn (be32); break;
        }
    }

    std::unique_ptr<Source> source;
    std::unique_ptr<Codec> codec;
    const unsigned char* mappedBytes = nullptr;   // the whole file, when it's mapped
    long long mappedSize = 0;
    std::vector<unsigned char> scratch;
    long long dataStart = 0;
    int bytesPerFrame = 0;
    bool littleEndian = true;
    bool isAiff = false;
};

// What a new file is to be.
struct WriterOptions
{
    double sampleRate = 44100.0;
    int numChannels = 2;
    int bitsPerSample = 16;             // 8, 16, 24 or 32 (AIFF: 8, 16 or 24)

    // At 32 bits a WAV is floats unless whole numbers are asked for.
    enum class SampleFormat { automatic, integral, floatingPoint };
    SampleFormat sampleFormat = SampleFormat::automatic;

    // FLAC: 0 (the usual level, 5) or 1 to 8 (the compression level). Ogg Vorbis: the
    // quality, tenths from 0 to 10. Opus: the bitrate's choice, 0 automatic, 1 to 11.
    // Ignored by WAV and AIFF.
    int qualityOptionIndex = 0;

    // Ogg Vorbis and Opus: the Ogg stream's serial number, drawn by chance unless set
    // (the tests set one).
    std::optional<int> streamSerial;

    // Tags, by Kalibre's names: in a WAV the Broadcast WAV fields ("bwav ..."), loops
    // ("NumSampleLoops", "Loop0Start" ...), the instrument, cues, their labels, notes
    // and regions, RIFF INFO ("INAM", "IART" ...), the ISRC, ACID's and Tracktion's
    // loop info, and ASWG's tags ("project", "category" ...) in its iXML; in an AIFF
    // markers, comments, the instrument, and its name, author and annotation ("NAME", "AUTH",
    // "ANNO"); in a FLAC, an Ogg Vorbis or an Opus "id3title", "id3artist", "id3album",
    // "id3comment", "id3date", "id3genre", "id3trackNumber" and "isrc".
    Metadata metadata;

    // AIFF: an ID3v2 tag, whole, put in as it is ("ID3 ", where players look for the rest).
    std::vector<std::uint8_t> id3;
};

// A WAV or AIFF written byte for byte as Kalibre always has written them, from floats
// (clipped to full scale, rounded to the nearest, then cut down to the file's depth).
// The header is written at the start and again, with the length, when the writer is
// flushed, finished or destroyed.
class Writer
{
public:
    // A new file (what was there is replaced), or bytes in memory; null for options it
    // can't write (a depth it hasn't, no channels, too many bytes a second).
    static std::unique_ptr<Writer> wav (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> aiff (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> wavInMemory (std::string& bytes, const WriterOptions&);
    static std::unique_ptr<Writer> aiffInMemory (std::string& bytes, const WriterOptions&);

    // FLAC (layer 6), by Kalibre's own copy of libFLAC: 16 or 24 bits, byte for byte
    // the file Kalibre has always written, with no tags. Null without the codecs (the
    // core build).
    static std::unique_ptr<Writer> flac (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> flacInMemory (std::string& bytes, const WriterOptions&);

    // Ogg Vorbis and Opus (0199 layer 7, piece 8, step d), byte for byte, by Kalibre's
    // own copies of libvorbis and libopusenc: Vorbis at quality qualityOptionIndex x
    // 0.1; Opus at its bitrate for qualityOptionIndex (0 automatic, 1 to 11: 64 to 510
    // kbps), at any rate (resampled to 48 kHz), 1 to 8 channels, put in Vorbis's order.
    // Their tags: "encoder", "id3title", "id3artist", "id3album", "id3comment",
    // "id3date", "id3genre", "id3trackNumber". Null where the encoder won't take the
    // options, or without the codecs.
    static std::unique_ptr<Writer> oggVorbis (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> oggVorbisInMemory (std::string& bytes, const WriterOptions&);
    static std::unique_ptr<Writer> opus (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> opusInMemory (std::string& bytes, const WriterOptions&);

    // Another encoder inside Kalibre's writer, so code writing sound needn't know whose
    // it is. writeInts takes 32-bit whole numbers, left-justified, or a float's bits
    // when it writes floats; with takesFloats, floats come to writeFloats as they are.
    struct Encoder
    {
        virtual ~Encoder() = default;   // finishes the file
        virtual bool writeInts (const int* const* data, int numSamples) = 0;
        virtual bool takesFloats() const { return false; }
        virtual bool writeFloats (const float* const*, int /*numChannels*/, int /*numSamples*/) { return false; }
        virtual bool flush() { return true; }
    };
    static std::unique_ptr<Writer> fromEncoder (std::unique_ptr<Encoder>, int numChannels, int bitsPerSample,
                                                double sampleRate, bool floatingPoint);

    ~Writer();

    // Channels the file has and the caller doesn't are written as silence.
    bool write (const float* const* channels, int numSourceChannels, int numSamples);

    // 32-bit whole numbers, left-justified (a 16-bit sample is its value times 65536),
    // or a float's bits for a float file. A null channel, and every one after, is silence.
    bool write (const int* const* data, int numSamples) { return writeInts (data, numSamples); }

    // The header with the length so far (also done when destroyed).
    bool flush();

    // The file finished: all of it handed to the system, and false if any of it wouldn't go (the
    // disk full, or gone). Nothing more can be written. Destroying it finishes it too, unheard.
    bool finish();

    long long samplesWritten() const noexcept { return (long long) lengthInSamples; }
    int getNumChannels() const noexcept { return (int) numChannels; }
    int getBitsPerSample() const noexcept { return (int) bitsPerSample; }
    double getSampleRate() const noexcept { return sampleRate; }
    bool isFloatingPoint() const noexcept { return floating; }

    struct Sink;   // where the bytes go: a file or memory (AudioSource.h)

private:
    Writer();
    static std::unique_ptr<Writer> make (std::unique_ptr<Sink>, const WriterOptions&, bool aiff);
    static std::unique_ptr<Writer> makeFlac (std::unique_ptr<Sink>, const WriterOptions&);
    static std::unique_ptr<Encoder> makeFlacEncoder (Sink&, const WriterOptions&);        // AudioCodecs.cpp, or null
    static std::unique_ptr<Writer> makeEncoded (std::unique_ptr<Sink>, const WriterOptions&, bool opus);
    static std::unique_ptr<Encoder> makeOggVorbisEncoder (Sink&, const WriterOptions&);   // AudioCodecs.cpp, or null
    static std::unique_ptr<Encoder> makeOpusEncoder (Sink&, const WriterOptions&);        // AudioCodecs.cpp, or null
    void writeHeader();
    void writeWavHeader();
    void writeAiffHeader();
    bool writeInts (const int* const* data, int numSamples);

    std::unique_ptr<Sink> sink;
    std::unique_ptr<Encoder> encoder;   // FLAC, or another's: then sink is only what it writes to
    bool isAiff = false, floating = false, failed = false, finished = false;
    unsigned int numChannels = 0, bitsPerSample = 0;
    double sampleRate = 0;
    int channelMask = 0;
    unsigned long long lengthInSamples = 0, bytesWritten = 0;
    std::string bext, ixml, axml, smpl, inst, cue, list, listInfo, acid, trkn, mark, comt, words;   // the tag chunks
    std::vector<unsigned char> block;
    std::vector<int> scratch;
};

// For the tests: a tag's bytes as text (UTF-16 after its mark, UTF-8, or else Windows'
// code page 1252), and bytes taken as UTF-8 up to the first zero.
String textFromData (const char* data, int size);
String textUpToZero (const char* data, size_t size);
} // namespace kf::audio
