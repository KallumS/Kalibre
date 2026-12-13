/*
    kf::audio - MP3, M4A and the rest, through the system's own decoders
    (decision 0195, layer 5).

    On the Mac, Core Audio's ExtAudioFile, driven step for step as JUCE 9.0.5's
    CoreAudioFormat drives it (juce_CoreAudioFormat.cpp): the same callbacks,
    the same 8192-frame reads into floats, the same channel order for
    surround files (juce_CoreAudioLayouts_mac.h), and a CAF file's tags (its
    "info", "uuid" and "midi" chunks) under JUCE's names. On Windows, the
    Windows Media reader (IWMSyncReader from Wmvcore.dll) as JUCE's
    WindowsMediaAudioFormat drives it (juce_WindowsMediaAudioFormat.cpp). The
    same decoder asked the same things gives the same samples, so these are
    proved sample for sample against JUCE's, not "near enough".

    Where JUCE's would read outside what it was given or never finish (a CAF
    chunk sized to go backwards, a surround file read into fewer channels
    than its channel order needs), this stops or skips instead; the
    differences are listed in docs/framework/audio-files.md.

    Elsewhere (Linux) there's no system decoder: openSystem gives nullptr.
*/

#include "AudioFormats.h"
#include "AudioSource.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

#if defined (__APPLE__)
 #include "Base64.h"
 #include <AudioToolbox/AudioToolbox.h>
#elif defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <objbase.h>
 #include <wmsdk.h>
#endif

namespace kf::audio
{
#if defined (__APPLE__)
namespace
{
//==============================================================================
// JUCE's StringPairArray::set: a name already there, in any case, keeps its
// spelling and takes the new text.
void setIgnoringCase (Metadata& m, const String& key, const String& value)
{
    for (auto& [k, v] : m)
        if (k.equalsIgnoreCase (key)) { v = value; return; }
    m[key] = value;
}

// JUCE's InputStream::readString: bytes up to a zero (or the end), as UTF-8.
String readString (Reader::Source& in)
{
    std::string bytes;
    for (;;)
    {
        const char c = in.readByte();
        if (c == 0) break;
        bytes.push_back (c);
    }
    return String::fromUTF8 (bytes.data(), (int) bytes.size());
}

long long readInt64BE (Reader::Source& in)
{
    unsigned char b[8];
    if (! in.readExactly (b)) return 0;
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | b[i];
    return (long long) v;
}

constexpr uint32_t chunkName (const char (&n)[5])
{
    return ((uint32_t) (unsigned char) n[0] << 24) | ((uint32_t) (unsigned char) n[1] << 16)
         | ((uint32_t) (unsigned char) n[2] << 8) | (uint32_t) (unsigned char) n[3];
}

// position + size as JUCE's int64 sum wraps on this machine.
long long plus (long long a, long long b) { return (long long) ((uint64_t) a + (uint64_t) b); }

//==============================================================================
// Just enough of JUCE's MidiFile for a CAF file's "midi" chunk: its tempo,
// time signature and key events, in the order JUCE finds them.
struct MidiEvent
{
    double time = 0;
    std::vector<unsigned char> data;   // the message, then zeroes, so reads past it are defined

    int size = 0;
    unsigned char at (int i) const { return i < (int) data.size() ? data[(size_t) i] : 0; }
};

struct Vlv { int value = 0, bytesUsed = 0; };

// MidiMessage::readVariableLengthValue.
Vlv readVlv (const unsigned char* data, int maxBytes)
{
    uint32_t v = 0;
    const int limit = std::min (maxBytes, 4);
    for (int used = 0; used < limit; ++used)
    {
        const auto i = data[used];
        v = (v << 7) + (i & 0x7f);
        if (! (i & 0x80)) return { (int) v, used + 1 };
    }
    return {};
}

Vlv readVlv (const MidiEvent& e, int from)
{
    unsigned char b[4];
    for (int i = 0; i < 4; ++i) b[i] = e.at (from + i);
    return readVlv (b, e.size - from);
}

int messageLength (unsigned char first)
{
    static const char lengths[] = {
        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
        2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,  1, 2, 3, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
    return lengths[first & 0x7f];
}

// MidiMessage (const void*, int, int& numBytesUsed, uint8 lastStatusByte, double), sysex with its length.
MidiEvent parseMessage (const unsigned char* src, int sz, int& numBytesUsed, unsigned char lastStatus, double time)
{
    MidiEvent e;
    e.time = time;
    unsigned int byte = *src;
    if (byte < 0x80) { byte = lastStatus; numBytesUsed = -1; }
    else { numBytesUsed = 0; --sz; ++src; }

    if (byte < 0x80) { e.size = 0; return e; }

    if (byte == 0xf0)
    {
        auto d = src;
        bool haveReadAllLengthBytes = false;
        int numVariableLengthSysexBytes = 0;
        while (d < src + sz)
        {
            if (*d >= 0x80)
            {
                if (*d == 0xf7) { ++d; break; }
                if (haveReadAllLengthBytes) break;
                ++numVariableLengthSysexBytes;
            }
            else if (! haveReadAllLengthBytes)
            {
                haveReadAllLengthBytes = true;
                ++numVariableLengthSysexBytes;
            }
            ++d;
        }
        src += numVariableLengthSysexBytes;
        e.size = 1 + (int) (d - src);
        e.data.push_back ((unsigned char) byte);
        e.data.insert (e.data.end(), src, src + (e.size - 1));
        numBytesUsed += numVariableLengthSysexBytes + e.size;
    }
    else if (byte == 0xff)
    {
        const auto left = readVlv (src + 1, sz - 1);
        e.size = std::min (sz + 1, left.bytesUsed + 2 + left.value);
        e.data.push_back (0xff);
        e.data.insert (e.data.end(), src, src + (e.size - 1));
        numBytesUsed += e.size;
    }
    else
    {
        e.size = messageLength ((unsigned char) byte);
        e.data.push_back ((unsigned char) byte);
        if (e.size > 1) e.data.push_back (sz > 0 ? src[0] : 0);
        if (e.size > 2) e.data.push_back (sz > 1 ? src[1] : 0);
        numBytesUsed += std::min (e.size, sz + 1);
    }
    e.data.resize (e.data.size() + 8, 0);
    return e;
}

bool isMeta (const MidiEvent& e, int type) { return e.at (0) == 0xff && e.at (1) == type; }

// MidiMessage::getMetaEventData: where the event's own bytes start.
int metaDataStart (const MidiEvent& e) { return 2 + readVlv (e, 2).bytesUsed; }

std::vector<MidiEvent> readTrack (const unsigned char* data, int size)
{
    double time = 0;
    unsigned char lastStatusByte = 0;
    std::vector<MidiEvent> result;
    while (size > 0)
    {
        const auto delay = readVlv (data, size);
        if (delay.bytesUsed <= 0) break;
        data += delay.bytesUsed;
        size -= delay.bytesUsed;
        time += delay.value;
        if (size <= 0) break;
        int messSize = 0;
        auto mm = parseMessage (data, size, messSize, lastStatusByte, time);
        if (messSize <= 0) break;
        size -= messSize;
        data += messSize;
        const auto first = mm.at (0);
        result.push_back (std::move (mm));   // times only grow, so in order (sort() keeps it)
        if ((first & 0xf0) != 0xf0) lastStatusByte = first;
    }
    return result;
}

uint32_t bigEndian32 (const unsigned char* d) { return ((uint32_t) d[0] << 24) | ((uint32_t) d[1] << 16) | ((uint32_t) d[2] << 8) | d[3]; }
uint16_t bigEndian16 (const unsigned char* d) { return (uint16_t) ((d[0] << 8) | d[1]); }

// MidiFile::readFrom: false where JUCE's says false.
bool readMidiFile (const std::string& bytes, std::vector<std::vector<MidiEvent>>& tracks)
{
    auto d = reinterpret_cast<const unsigned char*> (bytes.data());
    size_t size = bytes.size();
    auto read32 = [&] (uint32_t& v) { if (size < 4) return false; v = bigEndian32 (d); d += 4; size -= 4; return true; };
    auto read16 = [&] (uint16_t& v) { if (size < 2) return false; v = bigEndian16 (d); d += 2; size -= 2; return true; };

    uint32_t ch = 0;
    if (! read32 (ch)) return false;
    if (ch != chunkName ("MThd"))
    {
        bool ok = false;
        if (ch == chunkName ("RIFF"))
            for (int i = 0; i < 8; ++i)
            {
                if (! read32 (ch)) return false;
                if (ch == chunkName ("MThd")) { ok = true; break; }
            }
        if (! ok) return false;
    }
    uint32_t headerLength = 0;
    if (! read32 (headerLength) || headerLength > size) return false;
    uint16_t fileType = 0, numTracks = 0, timeFormat = 0;
    if (! read16 (fileType) || 2 < fileType) return false;
    if (! read16 (numTracks) || (fileType == 0 && numTracks != 1)) return false;
    if (! read16 (timeFormat)) return false;

    for (int track = 0; track < (short) numTracks; ++track)
    {
        uint32_t type = 0, chunkSize = 0;
        if (! read32 (type) || ! read32 (chunkSize)) return false;
        if (size < chunkSize) return false;
        if (type == chunkName ("MTrk")) tracks.push_back (readTrack (d, (int) chunkSize));
        size -= chunkSize;
        d += chunkSize;
    }
    return size == 0;
}

// MidiFile::findAll...Events: every track's matching events, each put after
// those at the same time or earlier (MidiMessageSequence::addEvent).
template <typename Matches>
std::vector<const MidiEvent*> findAll (const std::vector<std::vector<MidiEvent>>& tracks, Matches&& matches)
{
    std::vector<const MidiEvent*> results;
    for (auto& track : tracks)
        for (auto& m : track)
            if (matches (m))
            {
                int i;
                for (i = (int) results.size(); --i >= 0;)
                    if (results[(size_t) i]->time <= m.time) break;
                results.insert (results.begin() + (i + 1), &m);
            }
    return results;
}

// CoreAudioFormatMetatdata::parseMidiChunk's findTempoEvents, findTimeSigEvents, findKeySigEvents.
void midiMetadata (const std::string& block, Metadata& meta)
{
    std::vector<std::vector<MidiEvent>> tracks;
    if (! readMidiFile (block, tracks)) return;
    setIgnoringCase (meta, "midiDataBase64", base64::blockToText (block));

    {
        const auto events = findAll (tracks, [] (const MidiEvent& m) { return isMeta (m, 81); });
        String sequence;
        for (size_t i = 0; i < events.size(); ++i)
        {
            const auto& m = *events[i];
            const int s = metaDataStart (m);
            const double secondsPerQuarter = (double) (((unsigned int) m.at (s) << 16) | ((unsigned int) m.at (s + 1) << 8) | m.at (s + 2)) / 1000000.0;
            const double tempo = secondsPerQuarter > 0.0 ? 60.0 / secondsPerQuarter : 0.0;
            if (tempo > 0.0)
            {
                if (i == 0) setIgnoringCase (meta, "tempo", String (tempo));
                if (events.size() > 1) sequence << String (tempo) << ',' << String (m.time) << ';';
            }
        }
        if (! sequence.isEmpty()) setIgnoringCase (meta, "tempo sequence", sequence);
    }
    {
        const auto events = findAll (tracks, [] (const MidiEvent& m) { return isMeta (m, 0x58); });
        String sequence;
        for (size_t i = 0; i < events.size(); ++i)
        {
            const auto& m = *events[i];
            const int s = metaDataStart (m);
            String timeSig;
            timeSig << (int) m.at (s) << '/' << (int) (1u << (m.at (s + 1) & 31));
            if (i == 0) setIgnoringCase (meta, "time signature", timeSig);
            if (events.size() > 1) sequence << timeSig << ',' << String (m.time) << ';';
        }
        if (! sequence.isEmpty()) setIgnoringCase (meta, "time signature sequence", sequence);
    }
    {
        const auto events = findAll (tracks, [] (const MidiEvent& m) { return m.size >= 2 && isMeta (m, 0x59); });
        static const char* majorKeys[] = { "Cb", "Gb", "Db", "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#" };
        static const char* minorKeys[] = { "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#", "G#", "D#", "A#" };
        String sequence;
        for (size_t i = 0; i < events.size(); ++i)
        {
            const auto& m = *events[i];
            const int s = metaDataStart (m);
            const int key = std::clamp ((int) (signed char) m.at (s) + 7, 0, 14);
            const bool isMajor = m.at (s + 1) == 0;
            String keySig (isMajor ? majorKeys[key] : minorKeys[key]);
            if (! isMajor) keySig << 'm';
            if (i == 0) setIgnoringCase (meta, "key signature", keySig);
            if (events.size() > 1) sequence << keySig << ',' << String (m.time) << ';';
        }
        if (! sequence.isEmpty()) setIgnoringCase (meta, "key signature sequence", sequence);
    }
}

// CoreAudioFormatMetatdata::read: a CAF file's tags, the stream left where it was.
void readCafMetadata (Reader::Source& in, Metadata& meta)
{
    const auto originalPos = in.position;
    const auto fileType = (uint32_t) in.readIntBE();
    in.readShortBE();
    in.readShortBE();

    if (fileType == chunkName ("caff"))
    {
        while (! in.exhausted())
        {
            const auto chunkStart = in.position;
            const auto type = (uint32_t) in.readIntBE();
            const auto size = readInt64BE (in);

            if (type == chunkName ("desc"))
            {
                for (int i = 0; i < 8; ++i) in.readIntBE();   // read, not kept; the rest of the chunk isn't skipped
            }
            else if (type == chunkName ("uuid"))
            {
                const auto start = in.position;
                unsigned char uuid[16] = {};
                in.read (uuid, 16);
                if (std::memcmp (uuid, "\x29\x81\x92\x73\xB5\xBF\x4A\xEF\xB7\x8D\x62\xD1\xEF\x90\xBB\x2C", 16) == 0)
                {
                    const auto numEntries = (uint32_t) in.readIntBE();
                    for (uint32_t i = 0; i < numEntries && in.position < plus (start, size); ++i)
                    {
                        const bool atEnd = in.exhausted();
                        const auto key = readString (in);
                        setIgnoringCase (meta, key, readString (in));
                        if (atEnd) break;   // the rest would all be "" = "", as this one
                    }
                }
                in.setPosition (plus (start, size));
            }
            else if (type == chunkName ("data"))
            {
                if (size == -1) break;   // to the end of the file: the header's done
                in.setPosition (plus (in.position, size));
            }
            else if (type == chunkName ("midi"))
            {
                const auto start = in.position;
                midiMetadata (in.readBlock (size), meta);
                in.setPosition (plus (start, size));
            }
            else if (type == chunkName ("info"))
            {
                const auto numEntries = (uint32_t) in.readIntBE();
                for (uint32_t i = 0; i < numEntries; ++i)
                {
                    const bool atEnd = in.exhausted();
                    const auto key = readString (in);   // the name, then its text (clang's order of JUCE's arguments)
                    setIgnoringCase (meta, key, readString (in));
                    if (atEnd) break;
                }
            }
            else
            {
                in.setPosition (plus (in.position, size));
            }

            if (in.position <= chunkStart) break;   // JUCE's would go round this chunk for ever
        }
    }
    in.setPosition (originalPos);
}

//==============================================================================
// JUCE's AudioChannelSet as the reader uses it: channel types as bits, so a
// set lists them lowest first, whatever order they were added in.
enum : int
{
    unknown = 0, left = 1, right = 2, centre = 3, LFE = 4, leftSurround = 5, rightSurround = 6,
    leftCentre = 7, rightCentre = 8, centreSurround = 9, leftSurroundSide = 10, rightSurroundSide = 11,
    topMiddle = 12, topFrontLeft = 13, topFrontCentre = 14, topFrontRight = 15, topRearLeft = 16,
    topRearCentre = 17, topRearRight = 18, LFE2 = 19, leftSurroundRear = 20, rightSurroundRear = 21,
    wideLeft = 22, wideRight = 23, ambisonicW = 24, ambisonicY = 25, ambisonicZ = 26, ambisonicX = 27,
    topSideLeft = 28, topSideRight = 29, discreteChannel0 = 128
};

struct LayoutEntry { AudioChannelLayoutTag tag; int channels[16]; };

// CoreAudioLayouts::SpeakerLayoutTable, in its order.
const LayoutEntry layoutTable[] = {
    { kAudioChannelLayoutTag_Mono, { centre } },
    { kAudioChannelLayoutTag_Stereo, { left, right } },
    { kAudioChannelLayoutTag_MPEG_3_0_A, { left, right, centre } },
    { kAudioChannelLayoutTag_ITU_2_1, { left, right, centreSurround } },
    { kAudioChannelLayoutTag_MPEG_4_0_A, { left, right, centre, centreSurround } },
    { kAudioChannelLayoutTag_MPEG_5_0_A, { left, right, centre, leftSurround, rightSurround } },
    { kAudioChannelLayoutTag_MPEG_5_1_A, { left, right, centre, LFE, leftSurround, rightSurround } },
    { kAudioChannelLayoutTag_AudioUnit_6_0, { left, right, leftSurround, rightSurround, centre, centreSurround } },
    { kAudioChannelLayoutTag_MPEG_6_1_A, { left, right, centre, LFE, leftSurround, rightSurround, centreSurround } },
    { kAudioChannelLayoutTag_DTS_6_0_A, { leftSurroundSide, rightSurroundSide, left, right, leftSurround, rightSurround } },
    { kAudioChannelLayoutTag_DTS_6_1_A, { leftSurroundSide, rightSurroundSide, left, right, leftSurround, rightSurround, LFE } },
    { kAudioChannelLayoutTag_AudioUnit_7_0, { left, right, leftSurroundSide, rightSurroundSide, centre, leftSurroundRear, rightSurroundRear } },
    { kAudioChannelLayoutTag_AudioUnit_7_0_Front, { left, right, leftSurround, rightSurround, centre, leftCentre, rightCentre } },
    { kAudioChannelLayoutTag_MPEG_7_1_C, { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear } },
    { kAudioChannelLayoutTag_MPEG_7_1_A, { left, right, centre, LFE, leftSurround, rightSurround, leftCentre, rightCentre } },
    { kAudioChannelLayoutTag_Ambisonic_B_Format, { ambisonicW, ambisonicX, ambisonicY, ambisonicZ } },
    { kAudioChannelLayoutTag_Quadraphonic, { left, right, leftSurround, rightSurround } },
    { kAudioChannelLayoutTag_Pentagonal, { left, right, leftSurroundRear, rightSurroundRear, centre } },
    { kAudioChannelLayoutTag_Hexagonal, { left, right, leftSurroundRear, rightSurroundRear, centre, centreSurround } },
    { kAudioChannelLayoutTag_Octagonal, { left, right, leftSurround, rightSurround, centre, centreSurround, wideLeft, wideRight } },
    { kAudioChannelLayoutTag_Atmos_5_1_4, { left, right, centre, LFE, leftSurround, rightSurround, topFrontLeft, topFrontRight, topRearLeft, topRearRight } },
    { kAudioChannelLayoutTag_Atmos_7_1_2, { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topSideLeft, topSideRight } },
    { kAudioChannelLayoutTag_Atmos_5_1_2, { left, right, centre, LFE, leftSurround, rightSurround, topSideLeft, topSideRight } },
    { kAudioChannelLayoutTag_Atmos_7_1_4, { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topFrontLeft, topFrontRight, topRearLeft, topRearRight } },
    { kAudioChannelLayoutTag_Atmos_9_1_6, { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, wideLeft, wideRight, topFrontLeft, topFrontRight, topSideLeft, topSideRight, topRearLeft, topRearRight } },
    { kAudioChannelLayoutTag_StereoHeadphones, { left, right } },
    { kAudioChannelLayoutTag_MatrixStereo, { left, right } },
    { kAudioChannelLayoutTag_MidSide, { centre, discreteChannel0 } },
    { kAudioChannelLayoutTag_XY, { ambisonicX, ambisonicY } },
    { kAudioChannelLayoutTag_Binaural, { left, right } },
    { kAudioChannelLayoutTag_Cube, { left, right, leftSurround, rightSurround, topFrontLeft, topFrontRight, topRearLeft, topRearRight } },
    { kAudioChannelLayoutTag_MPEG_3_0_B, { centre, left, right } },
    { kAudioChannelLayoutTag_MPEG_4_0_B, { centre, left, right, centreSurround } },
    { kAudioChannelLayoutTag_MPEG_5_0_B, { left, right, leftSurround, rightSurround, centre } },
    { kAudioChannelLayoutTag_MPEG_5_0_C, { left, centre, right, leftSurround, rightSurround } },
    { kAudioChannelLayoutTag_MPEG_5_0_D, { centre, left, right, leftSurround, rightSurround } },
    { kAudioChannelLayoutTag_MPEG_5_1_B, { left, right, leftSurround, rightSurround, centre, LFE } },
    { kAudioChannelLayoutTag_MPEG_5_1_C, { left, centre, right, leftSurround, rightSurround, LFE } },
    { kAudioChannelLayoutTag_MPEG_5_1_D, { centre, left, right, leftSurround, rightSurround, LFE } },
    { kAudioChannelLayoutTag_MPEG_7_1_B, { centre, leftCentre, rightCentre, left, right, leftSurround, rightSurround, LFE } },
    { kAudioChannelLayoutTag_Emagic_Default_7_1, { left, right, leftSurround, rightSurround, centre, LFE, leftCentre, rightCentre } },
    { kAudioChannelLayoutTag_SMPTE_DTV, { left, right, centre, LFE, leftSurround, rightSurround, discreteChannel0, discreteChannel0 + 1 } },
    { kAudioChannelLayoutTag_ITU_2_2, { left, right, leftSurround, rightSurround } },
    { kAudioChannelLayoutTag_DVD_4, { left, right, LFE } },
    { kAudioChannelLayoutTag_DVD_5, { left, right, LFE, centreSurround } },
    { kAudioChannelLayoutTag_DVD_6, { left, right, LFE, leftSurround, rightSurround } },
    { kAudioChannelLayoutTag_DVD_10, { left, right, centre, LFE } },
    { kAudioChannelLayoutTag_DVD_11, { left, right, centre, LFE, centreSurround } },
    { kAudioChannelLayoutTag_DVD_18, { left, right, leftSurround, rightSurround, LFE } },
    { kAudioChannelLayoutTag_AAC_6_0, { centre, left, right, leftSurround, rightSurround, centreSurround } },
    { kAudioChannelLayoutTag_AAC_6_1, { centre, left, right, leftSurround, rightSurround, centreSurround, LFE } },
    { kAudioChannelLayoutTag_AAC_7_0, { centre, left, right, leftSurround, rightSurround, leftSurroundRear, rightSurroundRear } },
    { kAudioChannelLayoutTag_AAC_7_1_B, { centre, left, right, leftSurround, rightSurround, leftSurroundRear, rightSurroundRear, LFE } },
    { kAudioChannelLayoutTag_AAC_7_1_C, { centre, left, right, leftSurround, rightSurround, LFE, topFrontLeft, topFrontRight } },
    { kAudioChannelLayoutTag_AAC_Octagonal, { centre, left, right, leftSurround, rightSurround, leftSurroundRear, rightSurroundRear, centreSurround } },
    { kAudioChannelLayoutTag_TMH_10_2_std, { left, right, centre, topFrontCentre, leftSurroundSide, rightSurroundSide, leftSurround, rightSurround, topFrontLeft, topFrontRight, wideLeft, wideRight, topRearCentre, centreSurround, LFE, LFE2 } },
    { kAudioChannelLayoutTag_AC3_1_0_1, { centre, LFE } },
    { kAudioChannelLayoutTag_AC3_3_0, { left, centre, right } },
    { kAudioChannelLayoutTag_AC3_3_1, { left, centre, right, centreSurround } },
    { kAudioChannelLayoutTag_AC3_3_0_1, { left, centre, right, LFE } },
    { kAudioChannelLayoutTag_AC3_2_1_1, { left, right, centreSurround, LFE } },
    { kAudioChannelLayoutTag_AC3_3_1_1, { left, centre, right, centreSurround, LFE } },
    { kAudioChannelLayoutTag_EAC_6_0_A, { left, centre, right, leftSurround, rightSurround, centreSurround } },
    { kAudioChannelLayoutTag_EAC_7_0_A, { left, centre, right, leftSurround, rightSurround, leftSurroundRear, rightSurroundRear } },
    { kAudioChannelLayoutTag_EAC3_6_1_A, { left, centre, right, leftSurround, rightSurround, LFE, centreSurround } },
    { kAudioChannelLayoutTag_EAC3_6_1_B, { left, centre, right, leftSurround, rightSurround, LFE, centreSurround } },
    { kAudioChannelLayoutTag_EAC3_6_1_C, { left, centre, right, leftSurround, rightSurround, LFE, topFrontCentre } },
    { kAudioChannelLayoutTag_EAC3_7_1_A, { left, centre, right, leftSurround, rightSurround, LFE, leftSurroundRear, rightSurroundRear } },
    { kAudioChannelLayoutTag_EAC3_7_1_B, { left, centre, right, leftSurround, rightSurround, LFE, leftCentre, rightCentre } },
    { kAudioChannelLayoutTag_EAC3_7_1_C, { left, centre, right, leftSurround, rightSurround, LFE, leftSurroundSide, rightSurroundSide } },
    { kAudioChannelLayoutTag_EAC3_7_1_D, { left, centre, right, leftSurround, rightSurround, LFE, wideLeft, wideRight } },
    { kAudioChannelLayoutTag_EAC3_7_1_E, { left, centre, right, leftSurround, rightSurround, LFE, topFrontLeft, topFrontRight } },
    { kAudioChannelLayoutTag_EAC3_7_1_F, { left, centre, right, leftSurround, rightSurround, LFE, centreSurround, topMiddle } },
    { kAudioChannelLayoutTag_EAC3_7_1_G, { left, centre, right, leftSurround, rightSurround, LFE, centreSurround, topFrontCentre } },
    { kAudioChannelLayoutTag_EAC3_7_1_H, { left, centre, right, leftSurround, rightSurround, LFE, centreSurround, topFrontCentre } },
    { kAudioChannelLayoutTag_DTS_3_1, { centre, left, right, LFE } },
    { kAudioChannelLayoutTag_DTS_4_1, { centre, left, right, centreSurround, LFE } },
    { kAudioChannelLayoutTag_DTS_6_0_B, { centre, left, right, leftSurroundRear, rightSurroundRear, centreSurround } },
    { kAudioChannelLayoutTag_DTS_6_0_C, { centre, centreSurround, left, right, leftSurroundRear, rightSurroundRear } },
    { kAudioChannelLayoutTag_DTS_6_1_B, { centre, left, right, leftSurroundRear, rightSurroundRear, centreSurround, LFE } },
    { kAudioChannelLayoutTag_DTS_6_1_C, { centre, centreSurround, left, right, leftSurroundRear, rightSurroundRear, LFE } },
    { kAudioChannelLayoutTag_DTS_6_1_D, { centre, left, right, leftSurround, rightSurround, LFE, centreSurround } },
    { kAudioChannelLayoutTag_DTS_7_0, { leftCentre, centre, rightCentre, left, right, leftSurround, rightSurround } },
    { kAudioChannelLayoutTag_DTS_7_1, { leftCentre, centre, rightCentre, left, right, leftSurround, rightSurround, LFE } },
    { kAudioChannelLayoutTag_DTS_8_0_A, { leftCentre, rightCentre, left, right, leftSurround, rightSurround, leftSurroundRear, rightSurroundRear } },
    { kAudioChannelLayoutTag_DTS_8_0_B, { leftCentre, centre, rightCentre, left, right, leftSurround, centreSurround, rightSurround } },
    { kAudioChannelLayoutTag_DTS_8_1_A, { leftCentre, rightCentre, left, right, leftSurround, rightSurround, leftSurroundRear, rightSurroundRear, LFE } },
    { kAudioChannelLayoutTag_DTS_8_1_B, { leftCentre, centre, rightCentre, left, right, leftSurround, centreSurround, rightSurround, LFE } },
};

constexpr AudioChannelLayoutTag hoaTag = (190U << 16) | 0;   // kAudioChannelLayoutTag_HOA_ACN_SN3D

// AudioChannelSet::ambisonic (order).getChannelTypes().
std::vector<int> ambisonicChannels (int order)
{
    std::vector<int> types;
    int toSet = (order + 1) * (order + 1);
    for (auto [first, last] : { std::pair { 24, 27 }, std::pair { 30, 61 }, std::pair { 72, 99 } })
        for (int t = first; t <= last && toSet > 0; ++t, --toSet) types.push_back (t);
    return types;
}

int labelType (AudioChannelLabel label)
{
    if (label >= kAudioChannelLabel_Discrete_0 && label <= kAudioChannelLabel_Discrete_65535)
        return discreteChannel0 + (int) (label - kAudioChannelLabel_Discrete_0);
    switch (label)
    {
        case kAudioChannelLabel_Center: case kAudioChannelLabel_Mono:           return centre;
        case kAudioChannelLabel_Left: case kAudioChannelLabel_HeadphonesLeft:   return left;
        case kAudioChannelLabel_Right: case kAudioChannelLabel_HeadphonesRight: return right;
        case kAudioChannelLabel_LFEScreen:            return LFE;
        case kAudioChannelLabel_LeftSurround:         return leftSurround;
        case kAudioChannelLabel_RightSurround:        return rightSurround;
        case kAudioChannelLabel_LeftCenter:           return leftCentre;
        case kAudioChannelLabel_RightCenter:          return rightCentre;
        case kAudioChannelLabel_CenterSurround:       return centreSurround;
        case kAudioChannelLabel_LeftSurroundDirect:   return leftSurroundSide;
        case kAudioChannelLabel_RightSurroundDirect:  return rightSurroundSide;
        case kAudioChannelLabel_TopCenterSurround:    return topMiddle;
        case kAudioChannelLabel_VerticalHeightLeft:   return topFrontLeft;
        case kAudioChannelLabel_VerticalHeightRight:  return topFrontRight;
        case kAudioChannelLabel_VerticalHeightCenter: return topFrontCentre;
        case kAudioChannelLabel_TopBackLeft:          return topRearLeft;
        case kAudioChannelLabel_RearSurroundLeft:     return leftSurroundRear;
        case kAudioChannelLabel_TopBackRight:         return topRearRight;
        case kAudioChannelLabel_RearSurroundRight:    return rightSurroundRear;
        case kAudioChannelLabel_TopBackCenter:        return topRearCentre;
        case kAudioChannelLabel_LFE2:                 return LFE2;
        case kAudioChannelLabel_LeftWide:             return wideLeft;
        case kAudioChannelLabel_RightWide:            return wideRight;
        case kAudioChannelLabel_Ambisonic_W:          return ambisonicW;
        case kAudioChannelLabel_Ambisonic_X:          return ambisonicX;
        case kAudioChannelLabel_Ambisonic_Y:          return ambisonicY;
        case kAudioChannelLabel_Ambisonic_Z:          return ambisonicZ;
        default:                                      return unknown;
    }
}

void addIfNotThere (std::vector<int>& v, int t) { if (std::find (v.begin(), v.end(), t) == v.end()) v.push_back (t); }

// CoreAudioLayouts::getCoreAudioLayoutChannels: the file's channels' types, in the file's order.
std::vector<int> layoutChannels (const AudioChannelLayout& layout)
{
    std::vector<int> types;
    switch (layout.mChannelLayoutTag & 0xffff0000)
    {
        case kAudioChannelLayoutTag_UseChannelBitmap:
        {
            const auto bits = (uint32_t) (((int32_t) layout.mChannelBitmap & ((1 << 18) - 1)) << 1);
            for (int b = 0; b < 32; ++b)
                if (bits & (1u << b)) types.push_back (b);
            return types;
        }
        case kAudioChannelLayoutTag_UseChannelDescriptions:
            for (UInt32 i = 0; i < layout.mNumberChannelDescriptions; ++i)
                addIfNotThere (types, labelType (layout.mChannelDescriptions[i].mChannelLabel));
            for (int j = 0; types.size() < (size_t) layout.mNumberChannelDescriptions; ++j)
                addIfNotThere (types, discreteChannel0 + j);
            return types;
        case kAudioChannelLayoutTag_DiscreteInOrder:
            for (int i = 0; i < (int) (layout.mChannelLayoutTag & 0xffff); ++i) types.push_back (discreteChannel0 + i);
            return types;
        default:
            break;
    }

    const auto tag = layout.mChannelLayoutTag;
    for (auto& entry : layoutTable)
        if (entry.tag == tag)
        {
            for (int i = 0; i < 16 && entry.channels[i] != unknown; ++i) types.push_back (entry.channels[i]);
            return types;
        }
    const auto numChannels = tag & 0xffff;
    if (tag >= hoaTag && tag <= (hoaTag | 0xffff))
        for (int order = 0; order <= 7; ++order)
            if ((int) numChannels == (order + 1) * (order + 1)) return ambisonicChannels (order);
    for (UInt32 i = 0; i < numChannels; ++i) types.push_back (discreteChannel0 + (int) i);
    return types;
}

//==============================================================================
// JUCE's CoreAudioReader, from the point it has an open stream.
struct CoreAudioCodec final : Reader::Codec
{
    CoreAudioCodec (Reader& r, Reader::Source& in) : reader (r), input (in)
    {
        reader.usesFloatingPointData = true;
        reader.bitsPerSample = 32;
        readCafMetadata (input, reader.metadata);

        auto status = AudioFileOpenWithCallbacks (this, &readCallback, nullptr, &getSizeCallback, nullptr, 0, &audioFileID);
        if (status != noErr) { audioFileID = nullptr; return; }
        status = ExtAudioFileWrapAudioFileID (audioFileID, false, &audioFileRef);
        if (status != noErr) { audioFileRef = nullptr; return; }

        AudioStreamBasicDescription sourceFormat {};
        UInt32 descriptionSize = sizeof (sourceFormat);
        ExtAudioFileGetProperty (audioFileRef, kExtAudioFileProperty_FileDataFormat, &descriptionSize, &sourceFormat);
        reader.numChannels = sourceFormat.mChannelsPerFrame;
        reader.sampleRate = sourceFormat.mSampleRate;

        SInt64 length = reader.lengthInSamples;
        UInt32 lengthSize = sizeof (length);
        if (ExtAudioFileGetProperty (audioFileRef, kExtAudioFileProperty_FileLengthFrames, &lengthSize, &length) == noErr)
            reader.lengthInSamples = length;

        // A file's own channel order, put as JUCE's AudioChannelSet orders them.
        std::vector<int> fileOrder;
        bool hasLayout = false;
        UInt32 layoutSize = 0, isWritable = 0;
        status = AudioFileGetPropertyInfo (audioFileID, kAudioFilePropertyChannelLayout, &layoutSize, &isWritable);
        if (status == noErr && layoutSize >= (sizeof (AudioChannelLayout) - sizeof (AudioChannelDescription)))
        {
            std::vector<unsigned char> layoutBytes (std::max<size_t> (layoutSize, sizeof (AudioChannelLayout)), 0);
            if (AudioFileGetProperty (audioFileID, kAudioFilePropertyChannelLayout, &layoutSize, layoutBytes.data()) == noErr)
            {
                fileOrder = layoutChannels (*reinterpret_cast<const AudioChannelLayout*> (layoutBytes.data()));
                set = fileOrder;
                std::sort (set.begin(), set.end());
                set.erase (std::unique (set.begin(), set.end()), set.end());
                hasLayout = set.size() == (size_t) reader.numChannels;
            }
        }

        AudioStreamBasicDescription destination {};
        destination.mSampleRate = reader.sampleRate;
        destination.mFormatID = kAudioFormatLinearPCM;
        destination.mFormatFlags = kLinearPCMFormatFlagIsFloat | kLinearPCMFormatFlagIsNonInterleaved | kAudioFormatFlagsNativeEndian;
        destination.mBitsPerChannel = sizeof (float) * 8;
        destination.mChannelsPerFrame = reader.numChannels;
        destination.mBytesPerFrame = sizeof (float);
        destination.mFramesPerPacket = 1;
        destination.mBytesPerPacket = destination.mFramesPerPacket * destination.mBytesPerFrame;
        if (ExtAudioFileSetProperty (audioFileRef, kExtAudioFileProperty_ClientDataFormat, sizeof (destination), &destination) != noErr)
            return;

        bufferListBytes.assign (sizeof (AudioBufferList) + reader.numChannels * sizeof (::AudioBuffer), 0);
        bufferList()->mNumberBuffers = reader.numChannels;
        channelMap.resize (reader.numChannels);
        for (unsigned int i = 0; i < reader.numChannels; ++i)
        {
            channelMap[i] = (int) i;
            if (hasLayout && i < fileOrder.size())
                channelMap[i] = (int) (std::find (set.begin(), set.end(), fileOrder[i]) - set.begin());
        }
        ok = true;
    }

    ~CoreAudioCodec() override
    {
        if (audioFileRef != nullptr) ExtAudioFileDispose (audioFileRef);
        if (audioFileID != nullptr) AudioFileClose (audioFileID);
    }

    AudioBufferList* bufferList() { return reinterpret_cast<AudioBufferList*> (bufferListBytes.data()); }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        // AudioFormatReader::clearSamplesBeyondAvailableLength
        const long long available = reader.lengthInSamples - startSample;
        if (available < numSamples)
        {
            for (int i = numDest; --i >= 0;)
                if (dest[i] != nullptr) std::memset (dest[i] + startOffset, 0, (size_t) numSamples * sizeof (int));
            numSamples = (int) available;
        }
        if (numSamples <= 0) return true;

        if (lastReadPosition != startSample)
        {
            if (ExtAudioFileSeek (audioFileRef, startSample) != noErr) return false;
            lastReadPosition = startSample;
        }

        const auto numChannels = (int) reader.numChannels;
        while (numSamples > 0)
        {
            auto numThisTime = std::min (8192, numSamples);
            auto numBytes = (size_t) numThisTime * sizeof (float);
            if (block.size() < (size_t) numThisTime * (size_t) numChannels) block.resize ((size_t) numThisTime * (size_t) numChannels);
            auto* data = block.data();
            for (int j = numChannels; --j >= 0;)
            {
                bufferList()->mBuffers[j].mNumberChannels = 1;
                bufferList()->mBuffers[j].mDataByteSize = (UInt32) numBytes;
                bufferList()->mBuffers[j].mData = data;
                data += numThisTime;
            }

            auto framesToRead = (UInt32) numThisTime;
            if (ExtAudioFileRead (audioFileRef, &framesToRead, bufferList()) != noErr) return false;
            if (framesToRead == 0) break;
            if ((int) framesToRead < numThisTime)
            {
                numThisTime = (int) framesToRead;
                numBytes = (size_t) numThisTime * sizeof (float);
            }

            for (int i = numDest; --i >= 0;)
            {
                const int to = i < numChannels ? channelMap[(size_t) i] : i;
                if (to >= numDest) continue;   // JUCE's would write past the channels it was given
                if (auto* d = dest[to])
                {
                    if (i < numChannels) std::memcpy (d + startOffset, bufferList()->mBuffers[i].mData, numBytes);
                    else std::memset (d + startOffset, 0, numBytes);
                }
            }
            startOffset += numThisTime;
            numSamples -= numThisTime;
            lastReadPosition += numThisTime;
        }
        return true;
    }

    static SInt64 getSizeCallback (void* client) { return static_cast<CoreAudioCodec*> (client)->input.total; }

    static OSStatus readCallback (void* client, SInt64 position, UInt32 requestCount, void* buffer, UInt32* actualCount)
    {
        auto& in = static_cast<CoreAudioCodec*> (client)->input;
        in.setPosition (position);
        *actualCount = (UInt32) in.read (buffer, (int) requestCount);
        return noErr;
    }

    Reader& reader;
    Reader::Source& input;
    AudioFileID audioFileID = nullptr;
    ExtAudioFileRef audioFileRef = nullptr;
    std::vector<int> set, channelMap;
    std::vector<unsigned char> bufferListBytes;
    std::vector<float> block;
    long long lastReadPosition = 0;
    bool ok = false;
};
} // namespace

bool Reader::hasSystemDecoder() noexcept { return true; }

const std::vector<String>& Reader::systemExtensions()
{
    // As JUCE's CoreAudioFormat: every extension Core Audio's file reader
    // knows (kAudioFileGlobalInfo_AllExtensions), with a dot.
    static const std::vector<String> list = []
    {
        std::vector<String> out;
        CFArrayRef extensions = nullptr;
        UInt32 size = sizeof (extensions);
        if (AudioFileGetGlobalInfo (kAudioFileGlobalInfo_AllExtensions, 0, nullptr, &size, &extensions) != noErr || extensions == nullptr)
            return out;
        for (CFIndex i = 0; i < CFArrayGetCount (extensions); ++i)
        {
            auto text = (CFStringRef) CFArrayGetValueAtIndex (extensions, i);
            char buffer[64] = {};
            if (CFStringGetCString (text, buffer, sizeof (buffer), kCFStringEncodingUTF8))
                out.push_back (String ("." + std::string (buffer)));
        }
        CFRelease (extensions);
        return out;
    }();
    return list;
}

std::unique_ptr<Reader> Reader::makeSystem (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "CoreAudio supported file";
    auto codec = std::make_unique<CoreAudioCodec> (*r, *r->source);
    const bool ok = codec->ok;
    r->codec = std::move (codec);
    if (ok) return r;
    return nullptr;
}

#elif defined (_WIN32)
namespace
{
//==============================================================================
// JUCE's JuceIStream: the reader's bytes as a COM stream.
struct SourceStream final : IStream
{
    explicit SourceStream (Reader::Source& in) : source (in) {}

    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG) ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const auto r = --refs; if (r == 0) delete this; return (ULONG) r; }
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        if (out == nullptr) return E_POINTER;
        if (id == __uuidof (IUnknown) || id == __uuidof (IStream) || id == __uuidof (ISequentialStream))
        {
            AddRef();
            *out = static_cast<IStream*> (this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }

    HRESULT STDMETHODCALLTYPE Commit (DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Write (const void*, ULONG, ULONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Clone (IStream**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetSize (ULARGE_INTEGER) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRegion (ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRegion (ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }

    HRESULT STDMETHODCALLTYPE Read (void* dest, ULONG numBytes, ULONG* bytesRead) override
    {
        const auto numRead = source.read (dest, (int) numBytes);
        if (bytesRead != nullptr) *bytesRead = (ULONG) numRead;
        return numRead == (int) numBytes ? S_OK : S_FALSE;
    }

    HRESULT STDMETHODCALLTYPE Seek (LARGE_INTEGER position, DWORD origin, ULARGE_INTEGER* result) override
    {
        auto newPos = (long long) position.QuadPart;
        if (origin == STREAM_SEEK_CUR) newPos += source.position;
        else if (origin == STREAM_SEEK_END) newPos += source.total;
        if (result != nullptr) result->QuadPart = (ULONGLONG) newPos;
        // JUCE's memory stream takes any position (kept within it); its file
        // stream any but one before the start.
        if (newPos < 0 && ! source.clamps) return E_NOTIMPL;
        source.setPosition (newPos);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE CopyTo (IStream* destStream, ULARGE_INTEGER numBytesToDo, ULARGE_INTEGER* bytesRead, ULARGE_INTEGER* bytesWritten) override
    {
        unsigned long long totalCopied = 0;
        auto numBytes = (long long) numBytesToDo.QuadPart;
        while (numBytes > 0 && ! source.exhausted())
        {
            char buffer[1024];
            const auto numToCopy = (int) std::min ((long long) sizeof (buffer), numBytes);
            const auto numRead = source.read (buffer, numToCopy);
            if (numRead <= 0) break;
            destStream->Write (buffer, (ULONG) numRead, nullptr);
            totalCopied += (ULONG) numRead;
        }
        if (bytesRead != nullptr) bytesRead->QuadPart = totalCopied;
        if (bytesWritten != nullptr) bytesWritten->QuadPart = totalCopied;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Stat (STATSTG* stat, DWORD) override
    {
        if (stat == nullptr) return STG_E_INVALIDPOINTER;
        *stat = {};
        stat->type = STGTY_STREAM;
        stat->cbSize.QuadPart = (ULONGLONG) std::max (0LL, source.total);
        return S_OK;
    }

    Reader::Source& source;
    long refs = 1;
};

template <typename T>
struct Com
{
    T* p = nullptr;
    Com() = default;
    Com (const Com&) = delete;
    Com (Com&& other) noexcept : p (other.p) { other.p = nullptr; }
    Com& operator= (const Com&) = delete;
    ~Com() { reset(); }
    void reset() { if (p != nullptr) p->Release(); p = nullptr; }
    T** put() { reset(); return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
    template <typename Other> Com<Other> as() const
    {
        Com<Other> o;
        if (p != nullptr) p->QueryInterface (__uuidof (Other), reinterpret_cast<void**> (o.put()));
        return o;
    }
};

using CreateSyncReader = HRESULT (WINAPI*) (IUnknown*, DWORD, IWMSyncReader**);

// WMMEDIATYPE_Audio, spelled out so nothing needs linking for it.
const GUID audioMediaType = { 0x73647561, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };

// JUCE's WMAudioReader.
struct WindowsMediaCodec final : Reader::Codec
{
    WindowsMediaCodec (Reader& r, Reader::Source& in) : reader (r), input (in)
    {
        library = LoadLibraryW (L"Wmvcore.dll");
        auto create = library != nullptr ? reinterpret_cast<CreateSyncReader> (GetProcAddress (library, "WMCreateSyncReader")) : nullptr;
        if (create == nullptr) return;

        CoInitialize (nullptr);
        HRESULT hr = create (nullptr, WMT_RIGHT_PLAYBACK, syncReader.put());
        if (SUCCEEDED (hr))
        {
            auto* stream = new SourceStream (input);
            hr = syncReader->OpenStream (stream);
            stream->Release();
        }
        if (SUCCEEDED (hr))
        {
            WORD streamNum = 1;
            syncReader->GetStreamNumberForOutput (0, &streamNum);
            syncReader->SetReadStreamSamples (streamNum, false);
            scanFileForDetails();
        }
    }

    ~WindowsMediaCodec() override
    {
        if (syncReader) syncReader->Close();
        syncReader.reset();
        if (library != nullptr) FreeLibrary (library);
    }

    void scanFileForDetails()
    {
        auto headerInfo = syncReader.as<IWMHeaderInfo>();
        if (! headerInfo) return;
        QWORD lengthIn100ns = 0;
        WORD lengthOfLength = sizeof (lengthIn100ns), streamNum = 0;
        WMT_ATTR_DATATYPE dataType;
        headerInfo->GetAttributeByName (&streamNum, L"Duration", &dataType, (BYTE*) &lengthIn100ns, &lengthOfLength);

        auto profile = syncReader.as<IWMProfile>();
        if (! profile) return;
        Com<IWMStreamConfig> config;
        if (FAILED (profile->GetStream (0, config.put()))) return;
        auto props = config.as<IWMMediaProps>();
        if (! props) return;
        DWORD sizeMediaType = 0;
        props->GetMediaType (nullptr, &sizeMediaType);
        std::vector<unsigned char> typeBytes (std::max<size_t> (sizeMediaType, sizeof (WM_MEDIA_TYPE)), 0);
        auto* mediaType = reinterpret_cast<WM_MEDIA_TYPE*> (typeBytes.data());
        props->GetMediaType (mediaType, &sizeMediaType);
        if (mediaType->majortype == audioMediaType && mediaType->pbFormat != nullptr)
        {
            auto* format = reinterpret_cast<const WAVEFORMATEX*> (mediaType->pbFormat);
            reader.sampleRate = format->nSamplesPerSec;
            reader.numChannels = format->nChannels;
            reader.bitsPerSample = format->wBitsPerSample != 0 ? format->wBitsPerSample : 16;
            reader.lengthInSamples = (long long) ((lengthIn100ns * (QWORD) reader.sampleRate) / 10000000);
        }
    }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        if (reader.sampleRate <= 0) return false;
        CoInitialize (nullptr);

        const long long available = reader.lengthInSamples - startSample;
        if (available < numSamples)
        {
            for (int i = numDest; --i >= 0;)
                if (dest[i] != nullptr) std::memset (dest[i] + startOffset, 0, (size_t) numSamples * sizeof (int));
            numSamples = (int) available;
        }

        const auto numChannels = (int) reader.numChannels;
        const auto stride = (int) (reader.numChannels * sizeof (short));
        while (numSamples > 0)
        {
            if (! (bufferedStart <= startSample && startSample < bufferedEnd))
            {
                const bool hasJumped = startSample != bufferedEnd;
                if (hasJumped) syncReader->SetRange ((QWORD) (startSample * 10000000 / (long long) reader.sampleRate), 0);

                Com<INSSBuffer> sampleBuffer;
                QWORD sampleTime = 0, duration = 0;
                DWORD flags = 0, outputNum = 0;
                WORD streamNum = 0;
                const HRESULT hr = syncReader->GetNextSample (1, sampleBuffer.put(), &sampleTime, &duration, &flags, &outputNum, &streamNum);

                if (sampleBuffer)
                {
                    BYTE* rawData = nullptr;
                    DWORD dataLength = 0;
                    sampleBuffer->GetBufferAndLength (&rawData, &dataLength);
                    if (dataLength == 0) return false;
                    // JUCE's Range: setStart keeps the end unless it's now before the start.
                    const long long newStart = hasJumped ? (long long) ((sampleTime * (QWORD) reader.sampleRate) / 10000000) : bufferedEnd;
                    bufferedStart = newStart;
                    bufferedEnd = newStart + std::max (0LL, (long long) dataLength / (long long) stride);
                    if (buffer.size() < dataLength) buffer.resize (dataLength);
                    std::memcpy (buffer.data(), rawData, dataLength);
                }
                else if (hr == NS_E_NO_MORE_SAMPLES)
                {
                    bufferedStart = startSample;
                    bufferedEnd = startSample + 256;
                    if (buffer.size() < 256 * (size_t) stride) buffer.resize (256 * (size_t) stride);
                    std::fill (buffer.begin(), buffer.end(), (unsigned char) 0);
                }
                else
                {
                    return false;
                }
            }

            const auto offsetInBuffer = (int) (startSample - bufferedStart);
            if (offsetInBuffer < 0 || startSample >= bufferedEnd) return false;   // JUCE's would read outside its buffer
            auto* rawData = reinterpret_cast<const short*> (buffer.data() + (size_t) offsetInBuffer * (size_t) stride);
            const auto numToDo = std::min (numSamples, (int) (bufferedEnd - bufferedStart - offsetInBuffer));
            for (int i = 0; i < numDest; ++i)
                if (int* const target = dest[i])
                {
                    int* const dst = target + startOffset;
                    if (i < numChannels)
                    {
                        const short* src = rawData + i;
                        for (int j = 0; j < numToDo; ++j)
                        {
                            dst[j] = (int) (((uint32_t) (unsigned short) *src) << 16);
                            src += numChannels;
                        }
                    }
                    else
                    {
                        std::fill (dst, dst + numToDo, 0);
                    }
                }
            startSample += numToDo;
            startOffset += numToDo;
            numSamples -= numToDo;
        }
        return true;
    }

    Reader& reader;
    Reader::Source& input;
    HMODULE library = nullptr;
    Com<IWMSyncReader> syncReader;
    std::vector<unsigned char> buffer;
    long long bufferedStart = 0, bufferedEnd = 0;
};
} // namespace

bool Reader::hasSystemDecoder() noexcept { return true; }

const std::vector<String>& Reader::systemExtensions()
{
    // WindowsMediaAudioFormat's own list.
    static const std::vector<String> list { ".mp3", ".wmv", ".asf", ".wm", ".wma" };
    return list;
}

std::unique_ptr<Reader> Reader::makeSystem (std::unique_ptr<Source> in)
{
    if (in == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->source = std::move (in);
    r->formatName = "Windows Media";
    r->codec = std::make_unique<WindowsMediaCodec> (*r, *r->source);
    if (r->sampleRate > 0) return r;   // as WindowsMediaAudioFormat::createReaderFor
    return nullptr;
}

#else
bool Reader::hasSystemDecoder() noexcept { return false; }
std::unique_ptr<Reader> Reader::makeSystem (std::unique_ptr<Source>) { return nullptr; }
const std::vector<String>& Reader::systemExtensions() { static const std::vector<String> none; return none; }
#endif
} // namespace kf::audio
