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

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace kf::audio
{
// A file's metadata: names as JUCE's readers give them, each with its text.
using Metadata = std::map<String, String>;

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

    struct Source;   // where the bytes come from: a file or memory

private:
    Reader();
    static std::unique_ptr<Reader> make (std::unique_ptr<Source>, int kinds);

    std::unique_ptr<Source> source;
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

    // Tags, by JUCE's names: in a WAV the Broadcast WAV fields ("bwav ..."),
    // loops ("NumSampleLoops", "Loop0Start" ...), instrument, cues, their
    // labels, notes and regions, RIFF INFO ("INAM", "IART" ...), the ISRC,
    // ACID and Tracktion's loop info; in an AIFF markers, comments and the
    // instrument. Not written: ASWG's iXML (Kalibre never writes it).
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

    ~Writer();

    // Channels the file has and the caller doesn't are written as silence.
    bool write (const float* const* channels, int numSourceChannels, int numSamples);

    // The header with the length so far (also done when destroyed).
    bool flush();

    long long samplesWritten() const noexcept { return (long long) lengthInSamples; }

    struct Sink;   // where the bytes go: a file or memory

private:
    Writer();
    static std::unique_ptr<Writer> make (std::unique_ptr<Sink>, const WriterOptions&, bool aiff);
    void writeHeader();
    bool writeInts (const int* const* data, int numSamples);

    std::unique_ptr<Sink> sink;
    bool isAiff = false, floating = false, failed = false;
    unsigned int numChannels = 0, bitsPerSample = 0;
    double sampleRate = 0;
    int channelMask = 0;
    unsigned long long lengthInSamples = 0, bytesWritten = 0;
    std::string bext, axml, smpl, inst, cue, list, listInfo, acid, trkn, mark, comt;
    std::vector<unsigned char> block;
    std::vector<int> scratch;
};

// For the tests: the text JUCE makes from a block of bytes in a file's tags
// (String::createStringFromData: UTF-16 with its byte-order mark, UTF-8, or
// else Windows-1252), and from bytes taken as UTF-8 up to the first zero.
String textFromData (const char* data, int size);
String textUpToZero (const char* data, size_t size);
} // namespace kf::audio
