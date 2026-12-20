/*
    kf::audio - Kalibre's own audio files (decision 0195, layer 2 of stage 4).

    A reader for WAV and AIFF that gives what JUCE's WavAudioFormat and
    AiffAudioFormat give: the same rate, channels, bits and length, every
    sample as the same float (whole numbers scaled by 2^-31, as JUCE's
    readers do; float files copied as they are), and the same metadata under
    the same names (JUCE's metadataValues: "acid tempo", "Loop0Start",
    "IART" and the rest). Damaged files are refused, or read, as JUCE's are.

    No JUCE here: proved against JUCE's readers by the app tests
    (Tests/App/TestOwnAudioFiles.cpp), file by file and sample by sample.
    The manual: docs/framework/audio-files.md.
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
// A file's metadata: names as JUCE's readers give them, each with its text.
using Metadata = std::map<String, String>;

// The names of the tags Kalibre reads and writes itself, as JUCE's
// WavAudioFormat names them.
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

// A value, or the fallback when the file doesn't have it.
String valueOf (const Metadata&, const String& name, const String& fallback = {});

class Reader
{
public:
    // A WAV file (RIFF or RF64) or an AIFF file (AIFF or AIFC), from its
    // first bytes, not its name; nullptr when it's neither, or one that
    // JUCE's readers would refuse too.
    static std::unique_ptr<Reader> open (const File& file);

    // The same, from bytes in memory (the tests' made-up files).
    static std::unique_ptr<Reader> fromBytes (std::string bytes);

    // Only the one kind, as JUCE's WavAudioFormat or AiffAudioFormat alone.
    static std::unique_ptr<Reader> openWav (const File& file);
    static std::unique_ptr<Reader> openAiff (const File& file);
    static std::unique_ptr<Reader> wavFromBytes (std::string bytes);
    static std::unique_ptr<Reader> aiffFromBytes (std::string bytes);

    // The file mapped into memory instead of read through a stream (layer 3):
    // samples are converted straight from the map, nothing copied first, and
    // only the parts read are ever loaded from the disk. The same answers as
    // open(); nullptr for what open() refuses, and for an empty file.
    static std::unique_ptr<Reader> openMapped (const File& file);
    bool isMapped() const noexcept;

    // FLAC and Ogg Vorbis (layer 4), decoded by Kalibre's own copy of
    // libFLAC and libvorbis, as JUCE's FlacAudioFormat and
    // OggVorbisAudioFormat alone read them. open() and fromBytes() try these
    // after WAV and AIFF. Only in the app's build, which has the codecs'
    // sources (hasCodecs()); elsewhere they give nullptr.
    static std::unique_ptr<Reader> openFlac (const File& file);
    static std::unique_ptr<Reader> openOgg (const File& file);
    static std::unique_ptr<Reader> flacFromBytes (std::string bytes);
    static std::unique_ptr<Reader> oggFromBytes (std::string bytes);
    // Opus (layer 5), as JUCE 9's OpusAudioFormat reads it, by Kalibre's own
    // copy of opusfile: 48 kHz floats, 1 to 8 channels in JUCE's order.
    // Asked for by name, as open() doesn't try it. "Opus file".
    static std::unique_ptr<Reader> openOpus (const File& file);
    static std::unique_ptr<Reader> opusFromBytes (std::string bytes);
    static bool hasCodecs() noexcept;

    // MP3, M4A (AAC and Apple Lossless), CAF and the rest (layer 5), through
    // the system's own decoder as JUCE reads them: on the Mac Core Audio's,
    // as CoreAudioFormat ("CoreAudio supported file", floats, a CAF file's
    // tags under JUCE's names); on Windows Windows Media's, as
    // WindowsMediaAudioFormat ("Windows Media"). Not tried by open() and
    // fromBytes(), which keep to what Kalibre's own code reads; layer 6
    // chooses as JUCE's AudioFormatManager does. nullptr where the system
    // has no decoder (Linux: hasSystemDecoder()).
    // MP3 by Kalibre's own reader, as JUCE's MP3AudioFormat reads it (the
    // second half of layer 5): JUCE's way of finding frames, so the same
    // length and every sample at the same place, each frame decoded by
    // minimp3, which agrees with JUCE's decoder to within the last bits of
    // a float. Where JUCE reads MP3 itself: Linux, and Windows (before
    // Windows Media). Only in the app's build (hasCodecs()). "MP3 file".
    static std::unique_ptr<Reader> openMp3 (const File& file);
    static std::unique_ptr<Reader> mp3FromBytes (std::string bytes);

    static std::unique_ptr<Reader> openSystem (const File& file);
    static std::unique_ptr<Reader> systemFromBytes (std::string bytes);
    static bool hasSystemDecoder() noexcept;

    // Any file, chosen as JUCE's AudioFormatManager (registerBasicFormats)
    // chooses (layer 6): each kind whose extensions the file has, in JUCE's
    // order, WAV (.wav .bwf), AIFF (.aiff .aif), FLAC, Ogg Vorbis, Opus,
    // then on the Mac Core Audio and MP3, elsewhere MP3 and, on Windows,
    // Windows Media; the next tried when one refuses. WAV and AIFF are read
    // from the file mapped into memory where it can be. Null if none reads it.
    static std::unique_ptr<Reader> openAny (const File& file);
    // The extensions the system's decoder is offered, as JUCE lists them
    // (".m4a", ...): Core Audio's own list, or Windows Media's; none on Linux.
    static const std::vector<String>& systemExtensions();
    // Every extension openAny tries, in its order, with repeats: as JUCE's
    // formats list theirs (for AudioFormatManager::getWildcardForAllFormats).
    static std::vector<String> allExtensions();

    // Another decoder inside Kalibre's reader, so code reading sound needn't
    // know whose it is (JUCE's readers came this way until 0199 layer 7). readSamples is JUCE's AudioFormatReader::readSamples:
    // whole numbers, or a float's bits when usesFloatingPointData.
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

    String formatName;                // "WAV file" or "AIFF file", JUCE's names
    double sampleRate = 0;
    unsigned int numChannels = 0;
    unsigned int bitsPerSample = 0;
    long long lengthInSamples = 0;
    bool usesFloatingPointData = false;
    Metadata metadata;

    // Samples as floats, as JUCE's AudioFormatReader::read (float* const*, ...)
    // gives them: before the start and past the end are silence; channels
    // asked for that the file hasn't are silence, or with fillLeftover a
    // copy of the last one read (as JUCE's read into an AudioBuffer); a
    // null channel pointer is skipped.
    bool read (float* const* dest, int numDestChannels, long long startSample, int numSamples,
               bool fillLeftoverChannelsWithCopies = false);

    // The lowest and highest sample of each channel over a stretch, for
    // waveforms, as JUCE's AudioFormatReader::readMaxLevels gives them
    // (silence before the start and past the end counts; nothing read gives 0 and 0).
    struct Levels { float lowest = 0, highest = 0; };
    void readMaxLevels (long long startSample, long long numSamples, Levels* results, int numChannelsToRead);

    struct Source;   // where the bytes come from: a file, memory, or a mapped file
    struct Codec;    // a decoder: FLAC or Ogg (AudioCodecs.cpp), MP3 (AudioMp3.cpp), the system's (AudioSystem.cpp)

private:
    Reader();
    static std::unique_ptr<Reader> makeFrom (std::unique_ptr<Source>, int kinds);
    static std::unique_ptr<Reader> make (std::unique_ptr<Source>, int kinds);
    static std::unique_ptr<Reader> makeFlac (std::unique_ptr<Source>);   // AudioCodecs.cpp, or nullptr
    static std::unique_ptr<Reader> makeOgg (std::unique_ptr<Source>);
    static std::unique_ptr<Reader> makeOpus (std::unique_ptr<Source>);   // AudioCodecs.cpp, or nullptr
    static std::unique_ptr<Reader> makeSystem (std::unique_ptr<Source>);   // AudioSystem.cpp
    static std::unique_ptr<Reader> makeMp3 (std::unique_ptr<Source>);      // AudioMp3.cpp, or nullptr
    bool readDecoded (float* const* dest, int numDestChannels, long long startSample, int numSamples, bool fillLeftover);

    // The frames from one sample on, from the map where they're all there,
    // otherwise read into scratch (zeroes past the file's end).
    const unsigned char* framesAt (long long sample, int frames, std::vector<unsigned char>& scratch);
    // Calls fn with the decoder for this file's depth and byte order, which
    // widens one sample to 32 bits as JUCE's AudioData types do (floats: their
    // bits), so the choice is made once per stretch, not once per sample.
    template <typename Fn>
    void withDecoder (Fn&& fn) const
    {
        // Whole words loaded at once (memcpy), their bytes swapped when the
        // file's order isn't the machine's.
        auto load16 = [] (const unsigned char* p, bool little)
        {
            uint16_t u;
            std::memcpy (&u, p, 2);
            if (little != (std::endian::native == std::endian::little)) u = (uint16_t) ((u >> 8) | (u << 8));
            return u;
        };
        auto load32 = [] (const unsigned char* p, bool little)
        {
            uint32_t u;
            std::memcpy (&u, p, 4);
            if (little != (std::endian::native == std::endian::little))
                u = (u >> 24) | ((u >> 8) & 0xff00u) | ((u << 8) & 0xff0000u) | (u << 24);
            return u;
        };
        auto le16 = [load16] (const unsigned char* p) { return (int32_t) ((uint32_t) load16 (p, true) << 16); };
        auto be16 = [load16] (const unsigned char* p) { return (int32_t) ((uint32_t) load16 (p, false) << 16); };
        auto le24 = [] (const unsigned char* p) { return (int32_t) (((uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16)) << 8); };
        auto be24 = [] (const unsigned char* p) { return (int32_t) (((uint32_t) p[2] | ((uint32_t) p[1] << 8) | ((uint32_t) p[0] << 16)) << 8); };
        auto le32 = [load32] (const unsigned char* p) { return (int32_t) load32 (p, true); };
        auto be32 = [load32] (const unsigned char* p) { return (int32_t) load32 (p, false); };
        auto signed8 = [] (const unsigned char* p) { return (int32_t) ((uint32_t) p[0] << 24); };
        auto unsigned8 = [] (const unsigned char* p) { return (int32_t) ((uint32_t) (unsigned char) (p[0] - 128) << 24); };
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

    // As JUCE's AudioFormatWriterOptions::SampleFormat: at 32 bits a WAV is
    // float unless whole numbers are asked for.
    enum class SampleFormat { automatic, integral, floatingPoint };
    SampleFormat sampleFormat = SampleFormat::automatic;

    // FLAC: JUCE's quality option, 0 (its default level, 5) or 1 to 8 (the
    // compression level). Ignored by WAV and AIFF.
    int qualityOptionIndex = 0;

    // Ogg Vorbis and Opus: the Ogg stream's serial number. JUCE's writers
    // draw one by chance (Vorbis's from JUCE's Random, Opus's from the C
    // library's rand()); unset, Kalibre's do the same, and the tests give one.
    std::optional<int> streamSerial;

    // Tags, by JUCE's names: in a WAV the Broadcast WAV fields ("bwav ..."),
    // loops ("NumSampleLoops", "Loop0Start" ...), instrument, cues, their
    // labels, notes and regions, RIFF INFO ("INAM", "IART" ...), the ISRC,
    // ACID and Tracktion's loop info; in an AIFF markers, comments and the
    // instrument; ASWG's tags ("project", "category" ...) in a WAV's iXML.
    Metadata metadata;
};

// A WAV or AIFF written byte for byte as JUCE's WavAudioFormat and
// AiffAudioFormat write it, from floats as JUCE's writeFromFloatArrays takes
// them (clipped to full scale, rounded to the nearest, then cut down to the
// file's depth). The header is written at the start and again, with the
// length, when the writer is finished or destroyed.
class Writer
{
public:
    // A new file (what was there is replaced), or bytes in memory; nullptr
    // where JUCE would refuse the options (a depth it doesn't write, no
    // channels, too many bytes a second).
    static std::unique_ptr<Writer> wav (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> aiff (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> wavInMemory (std::string& bytes, const WriterOptions&);
    static std::unique_ptr<Writer> aiffInMemory (std::string& bytes, const WriterOptions&);

    // FLAC (layer 6), as JUCE's FlacWriter writes it, by Kalibre's own copy
    // of libFLAC: 16 or 24 bits, byte for byte the same file. No tags, as
    // JUCE's writes none. Null without the codecs (the core build).
    static std::unique_ptr<Writer> flac (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> flacInMemory (std::string& bytes, const WriterOptions&);

    // Ogg Vorbis and Opus (0199 layer 7, piece 8, step d), as JUCE's
    // OggVorbisAudioFormat and OpusAudioFormat write them, byte for byte, by
    // Kalibre's own copies of libvorbis and libopusenc: Vorbis at quality
    // qualityOptionIndex x 0.1 (0 to 10); Opus at JUCE's bitrate for it (0
    // automatic, 1 to 11: 64 to 510 kbps), at any rate (resampled to 48 kHz),
    // 1 to 8 channels, put in Vorbis's order. Their tags by JUCE's names
    // ("encoder", "id3title", "id3artist", "id3album", "id3comment",
    // "id3date", "id3genre", "id3trackNumber"). Null where JUCE refuses (the
    // encoder won't take the options), or without the codecs.
    static std::unique_ptr<Writer> oggVorbis (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> oggVorbisInMemory (std::string& bytes, const WriterOptions&);
    static std::unique_ptr<Writer> opus (const File& file, const WriterOptions&);
    static std::unique_ptr<Writer> opusInMemory (std::string& bytes, const WriterOptions&);

    // Another encoder inside Kalibre's writer, so code writing sound needn't
    // know whose it is (JUCE's writers came this way until 0199 layer 7).
    // writeInts is JUCE's AudioFormatWriter::write: 32-bit whole numbers,
    // left-justified, or a float's bits when it writes floats; with
    // takesFloats, floats come to writeFloats as they are instead.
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

    // 32-bit whole numbers, left-justified (a 16-bit sample is its value
    // times 65536), or a float's bits for a float file: JUCE's
    // AudioFormatWriter::write. A null channel, and every one after, is silence.
    bool write (const int* const* data, int numSamples) { return writeInts (data, numSamples); }

    // The header with the length so far (also done when destroyed).
    bool flush();

    long long samplesWritten() const noexcept { return (long long) lengthInSamples; }
    int getNumChannels() const noexcept { return (int) numChannels; }
    int getBitsPerSample() const noexcept { return (int) bitsPerSample; }
    double getSampleRate() const noexcept { return sampleRate; }
    bool isFloatingPoint() const noexcept { return floating; }

    struct Sink;   // where the bytes go: a file or memory

private:
    Writer();
    static std::unique_ptr<Writer> make (std::unique_ptr<Sink>, const WriterOptions&, bool aiff);
    static std::unique_ptr<Writer> makeFlac (std::unique_ptr<Sink>, const WriterOptions&);
    static std::unique_ptr<Encoder> makeFlacEncoder (Sink&, const WriterOptions&);   // AudioCodecs.cpp, or nullptr
    static std::unique_ptr<Writer> makeEncoded (std::unique_ptr<Sink>, const WriterOptions&, bool opus);
    static std::unique_ptr<Encoder> makeOggVorbisEncoder (Sink&, const WriterOptions&);   // AudioCodecs.cpp, or nullptr
    static std::unique_ptr<Encoder> makeOpusEncoder (Sink&, const WriterOptions&);        // AudioCodecs.cpp, or nullptr
    void writeHeader();
    bool writeInts (const int* const* data, int numSamples);

    std::unique_ptr<Sink> sink;
    std::unique_ptr<Encoder> encoder;   // FLAC, or another's: then sink is only what it writes to
    bool isAiff = false, floating = false, failed = false;
    unsigned int numChannels = 0, bitsPerSample = 0;
    double sampleRate = 0;
    int channelMask = 0;
    unsigned long long lengthInSamples = 0, bytesWritten = 0;
    std::string bext, ixml, axml, smpl, inst, cue, list, listInfo, acid, trkn, mark, comt;
    std::vector<unsigned char> block;
    std::vector<int> scratch;
};

// For the tests: the text JUCE makes from a block of bytes in a file's tags
// (String::createStringFromData: UTF-16 with its byte-order mark, UTF-8, or
// else Windows-1252), and from bytes taken as UTF-8 up to the first zero.
String textFromData (const char* data, int size);
String textUpToZero (const char* data, size_t size);
} // namespace kf::audio
