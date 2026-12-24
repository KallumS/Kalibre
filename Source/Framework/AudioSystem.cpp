/*
    kf::audio - MP3, M4A and the rest, through the system's own decoders
    (decision 0195, layer 5; written again for Kalibre, 0201).

    On the Mac, Core Audio's ExtAudioFile, fed the file's bytes through its
    callbacks and asked for floats, a channel to each buffer, 8192 frames at a
    time; a surround file's channels put in Kalibre's order of speakers
    (ChannelSet's, lowest type first), and a CAF file's tags read from its
    "info", "uuid" and "midi" chunks. On Windows, the Windows Media reader
    (IWMSyncReader from Wmvcore.dll), giving 16-bit samples. Asked the same
    things in the same order, a decoder gives the same samples, so these are
    held sample for sample to the answers kept in Tests/App/References, not
    "near enough".

    Where a damaged file would have the reader go outside what it was given or
    never finish (a CAF chunk sized to go backwards, a surround file read into
    fewer channels than its order needs), it stops or skips instead; the
    differences are listed in docs/framework/audio-files.md.

    Elsewhere (Linux) there's no system decoder: openSystem gives nullptr.
*/

#include "AudioFormats.h"
#include "AudioSource.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#if defined (__APPLE__)
 #include "Base64.h"
 #include "ChannelSet.h"
 #include "MidiFile.h"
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
// A CAF file's tags.

// A tag set: a name already there, in any case, keeps its spelling and takes the new text.
void putTag (Metadata& tags, const String& name, const String& text)
{
    for (auto& [k, v] : tags)
        if (k.equalsIgnoreCase (name)) { v = text; return; }
    tags[name] = text;
}

// Bytes up to a zero (or the end of the file), as UTF-8.
String zeroEnded (Reader::Source& in)
{
    std::string bytes;
    for (char c = in.readByte(); c != 0; c = in.readByte())
        bytes.push_back (c);
    return String::fromUTF8 (bytes.data(), (int) bytes.size());
}

long long bigEndian64 (Reader::Source& in)
{
    unsigned char b[8];
    if (! in.readExactly (b)) return 0;
    uint64_t v = 0;
    for (auto byte : b) v = (v << 8) | byte;
    return (long long) v;
}

constexpr uint32_t fourCC (const char (&n)[5])
{
    return ((uint32_t) (unsigned char) n[0] << 24) | ((uint32_t) (unsigned char) n[1] << 16)
         | ((uint32_t) (unsigned char) n[2] << 8) | (uint32_t) (unsigned char) n[3];
}

// Where a chunk's size takes the stream: the sum wrapping as 64-bit integers do.
long long after (long long at, long long size) { return (long long) ((uint64_t) at + (uint64_t) size); }

// Name and text pairs, `count` of them while the stream is before `endsAt`. Past the
// file's end every pair would be "" and "", so one is read there and no more.
void readTextPairs (Reader::Source& in, uint32_t count, long long endsAt, Metadata& tags)
{
    for (uint32_t i = 0; i < count && in.position < endsAt; ++i)
    {
        const bool atEnd = in.exhausted();
        const auto name = zeroEnded (in);
        putTag (tags, name, zeroEnded (in));
        if (atEnd) return;
    }
}

// A meta event's byte, 0 past its end (a short event's bytes are read as zeroes).
int byteOf (const midi::Message& m, int i) { return i < m.getRawDataSize() ? m.getRawData()[i] : 0; }

// Where a meta event's own bytes start, after its type and length.
int metaStart (const midi::Message& m) { return (int) (m.getMetaEventData() - m.getRawData()); }

// The "midi" chunk, a Standard MIDI file: the tempo, time signature and key it starts
// with, and where it has more than one, each with its tick ("120,0;90,1920;"); the
// file itself kept too, in Base64. Nothing from a file that doesn't read.
void putTempoMapTags (const std::string& block, Metadata& tags)
{
    midi::MidiFile file;
    if (! file.readFrom (block.data(), block.size(), false)) return;
    putTag (tags, "midiDataBase64", base64::blockToText (block));

    // Each of the events in turn, said by `say` ("" for one to leave out).
    auto putEvents = [&] (const midi::Sequence& events, const char* firstName, const char* listName, auto&& say)
    {
        const int count = events.getNumEvents();
        String list;
        for (int i = 0; i < count; ++i)
        {
            const auto& m = events.getEventPointer (i)->message;
            const String word = say (m);
            if (word.isEmpty()) continue;
            if (i == 0) putTag (tags, firstName, word);
            if (count > 1) list << word << ',' << String (m.getTimeStamp()) << ';';
        }
        if (! list.isEmpty()) putTag (tags, listName, list);
    };

    midi::Sequence tempos, times, keys;
    file.findAllTempoEvents (tempos);
    file.findAllTimeSigEvents (times);
    file.findAllKeySigEvents (keys);

    putEvents (tempos, "tempo", "tempo sequence", [] (const midi::Message& m)
    {
        const int s = metaStart (m);
        const auto microseconds = (unsigned int) (byteOf (m, s) << 16 | byteOf (m, s + 1) << 8 | byteOf (m, s + 2));
        const double secondsPerQuarter = microseconds / 1000000.0;
        const double bpm = secondsPerQuarter > 0.0 ? 60.0 / secondsPerQuarter : 0.0;
        return bpm > 0.0 ? String (bpm) : String();
    });
    putEvents (times, "time signature", "time signature sequence", [] (const midi::Message& m)
    {
        const int s = metaStart (m);
        String word;
        word << byteOf (m, s) << '/' << (int) (1u << (byteOf (m, s + 1) & 31));
        return word;
    });
    putEvents (keys, "key signature", "key signature sequence", [] (const midi::Message& m)
    {
        static const char* major[] = { "Cb", "Gb", "Db", "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#" };
        static const char* minor[] = { "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#", "G#", "D#", "A#" };
        const int s = metaStart (m);
        const int fifths = std::clamp ((int) (signed char) byteOf (m, s) + 7, 0, 14);
        const bool isMajor = byteOf (m, s + 1) == 0;
        String word (isMajor ? major[fifths] : minor[fifths]);
        if (! isMajor) word << 'm';
        return word;
    });
}

// The tags of a CAF file's chunks, up to its sound where that runs to the file's end;
// the stream left where it was. A chunk that would take the stream back stops it.
void readCafTags (Reader::Source& in, Metadata& tags)
{
    static const unsigned char textPairsUuid[16] = { 0x29, 0x81, 0x92, 0x73, 0xB5, 0xBF, 0x4A, 0xEF,
                                                     0xB7, 0x8D, 0x62, 0xD1, 0xEF, 0x90, 0xBB, 0x2C };
    const auto startedAt = in.position;
    const bool isCaf = (uint32_t) in.readIntBE() == fourCC ("caff");
    in.readShortBE();   // the version
    in.readShortBE();   // and flags

    while (isCaf && ! in.exhausted())
    {
        const auto chunkAt = in.position;
        const auto type = (uint32_t) in.readIntBE();
        const auto size = bigEndian64 (in);
        const auto bodyAt = in.position;

        if (type == fourCC ("desc"))
        {
            for (int i = 0; i < 8; ++i) in.readIntBE();   // the format, read past; what follows it isn't
        }
        else if (type == fourCC ("info"))
        {
            readTextPairs (in, (uint32_t) in.readIntBE(), std::numeric_limits<long long>::max(), tags);
        }
        else if (type == fourCC ("uuid"))
        {
            unsigned char uuid[16] = {};
            in.read (uuid, 16);
            if (std::memcmp (uuid, textPairsUuid, 16) == 0)
                readTextPairs (in, (uint32_t) in.readIntBE(), after (bodyAt, size), tags);
            in.setPosition (after (bodyAt, size));
        }
        else if (type == fourCC ("midi"))
        {
            putTempoMapTags (in.readBlock (size), tags);
            in.setPosition (after (bodyAt, size));
        }
        else if (type == fourCC ("data") && size == -1)
        {
            break;   // the sound runs to the file's end
        }
        else
        {
            in.setPosition (after (bodyAt, size));
        }

        if (in.position <= chunkAt) break;
    }
    in.setPosition (startedAt);
}

//==============================================================================
// A file's channel order, as Kalibre's speaker types.

using Speaker = ChannelSet::ChannelType;

// The speakers of a named Core Audio layout, in the file's order; empty for one not named.
std::vector<int> namedLayout (AudioChannelLayoutTag tag)
{
    using enum ChannelSet::ChannelType;
    struct Named { AudioChannelLayoutTag tag; Speaker speakers[16]; };
    static const Named layouts[] = {
        { kAudioChannelLayoutTag_Mono, { centre } },
        { kAudioChannelLayoutTag_Stereo, { left, right } },
        { kAudioChannelLayoutTag_StereoHeadphones, { left, right } },
        { kAudioChannelLayoutTag_MatrixStereo, { left, right } },
        { kAudioChannelLayoutTag_Binaural, { left, right } },
        { kAudioChannelLayoutTag_MidSide, { centre, discreteChannel0 } },
        { kAudioChannelLayoutTag_XY, { ambisonicX, ambisonicY } },
        { kAudioChannelLayoutTag_Ambisonic_B_Format, { ambisonicW, ambisonicX, ambisonicY, ambisonicZ } },

        // MPEG's
        { kAudioChannelLayoutTag_MPEG_3_0_A, { left, right, centre } },
        { kAudioChannelLayoutTag_MPEG_3_0_B, { centre, left, right } },
        { kAudioChannelLayoutTag_MPEG_4_0_A, { left, right, centre, centreSurround } },
        { kAudioChannelLayoutTag_MPEG_4_0_B, { centre, left, right, centreSurround } },
        { kAudioChannelLayoutTag_MPEG_5_0_A, { left, right, centre, leftSurround, rightSurround } },
        { kAudioChannelLayoutTag_MPEG_5_0_B, { left, right, leftSurround, rightSurround, centre } },
        { kAudioChannelLayoutTag_MPEG_5_0_C, { left, centre, right, leftSurround, rightSurround } },
        { kAudioChannelLayoutTag_MPEG_5_0_D, { centre, left, right, leftSurround, rightSurround } },
        { kAudioChannelLayoutTag_MPEG_5_1_A, { left, right, centre, LFE, leftSurround, rightSurround } },
        { kAudioChannelLayoutTag_MPEG_5_1_B, { left, right, leftSurround, rightSurround, centre, LFE } },
        { kAudioChannelLayoutTag_MPEG_5_1_C, { left, centre, right, leftSurround, rightSurround, LFE } },
        { kAudioChannelLayoutTag_MPEG_5_1_D, { centre, left, right, leftSurround, rightSurround, LFE } },
        { kAudioChannelLayoutTag_MPEG_6_1_A, { left, right, centre, LFE, leftSurround, rightSurround, centreSurround } },
        { kAudioChannelLayoutTag_MPEG_7_1_A, { left, right, centre, LFE, leftSurround, rightSurround, leftCentre, rightCentre } },
        { kAudioChannelLayoutTag_MPEG_7_1_B, { centre, leftCentre, rightCentre, left, right, leftSurround, rightSurround, LFE } },
        { kAudioChannelLayoutTag_MPEG_7_1_C, { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear } },

        // ITU's, Audio Units', the shapes and Logic's
        { kAudioChannelLayoutTag_ITU_2_1, { left, right, centreSurround } },
        { kAudioChannelLayoutTag_ITU_2_2, { left, right, leftSurround, rightSurround } },
        { kAudioChannelLayoutTag_AudioUnit_6_0, { left, right, leftSurround, rightSurround, centre, centreSurround } },
        { kAudioChannelLayoutTag_AudioUnit_7_0, { left, right, leftSurroundSide, rightSurroundSide, centre, leftSurroundRear, rightSurroundRear } },
        { kAudioChannelLayoutTag_AudioUnit_7_0_Front, { left, right, leftSurround, rightSurround, centre, leftCentre, rightCentre } },
        { kAudioChannelLayoutTag_Quadraphonic, { left, right, leftSurround, rightSurround } },
        { kAudioChannelLayoutTag_Pentagonal, { left, right, leftSurroundRear, rightSurroundRear, centre } },
        { kAudioChannelLayoutTag_Hexagonal, { left, right, leftSurroundRear, rightSurroundRear, centre, centreSurround } },
        { kAudioChannelLayoutTag_Octagonal, { left, right, leftSurround, rightSurround, centre, centreSurround, wideLeft, wideRight } },
        { kAudioChannelLayoutTag_Cube, { left, right, leftSurround, rightSurround, topFrontLeft, topFrontRight, topRearLeft, topRearRight } },
        { kAudioChannelLayoutTag_Emagic_Default_7_1, { left, right, leftSurround, rightSurround, centre, LFE, leftCentre, rightCentre } },
        { kAudioChannelLayoutTag_SMPTE_DTV, { left, right, centre, LFE, leftSurround, rightSurround, discreteChannel0, (Speaker) (discreteChannel0 + 1) } },
        { kAudioChannelLayoutTag_TMH_10_2_std, { left, right, centre, topFrontCentre, leftSurroundSide, rightSurroundSide, leftSurround, rightSurround, topFrontLeft, topFrontRight, wideLeft, wideRight, topRearCentre, centreSurround, LFE, LFE2 } },

        // Dolby Atmos
        { kAudioChannelLayoutTag_Atmos_5_1_2, { left, right, centre, LFE, leftSurround, rightSurround, topSideLeft, topSideRight } },
        { kAudioChannelLayoutTag_Atmos_5_1_4, { left, right, centre, LFE, leftSurround, rightSurround, topFrontLeft, topFrontRight, topRearLeft, topRearRight } },
        { kAudioChannelLayoutTag_Atmos_7_1_2, { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topSideLeft, topSideRight } },
        { kAudioChannelLayoutTag_Atmos_7_1_4, { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topFrontLeft, topFrontRight, topRearLeft, topRearRight } },
        { kAudioChannelLayoutTag_Atmos_9_1_6, { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, wideLeft, wideRight, topFrontLeft, topFrontRight, topSideLeft, topSideRight, topRearLeft, topRearRight } },

        // DVD's
        { kAudioChannelLayoutTag_DVD_4, { left, right, LFE } },
        { kAudioChannelLayoutTag_DVD_5, { left, right, LFE, centreSurround } },
        { kAudioChannelLayoutTag_DVD_6, { left, right, LFE, leftSurround, rightSurround } },
        { kAudioChannelLayoutTag_DVD_10, { left, right, centre, LFE } },
        { kAudioChannelLayoutTag_DVD_11, { left, right, centre, LFE, centreSurround } },
        { kAudioChannelLayoutTag_DVD_18, { left, right, leftSurround, rightSurround, LFE } },

        // AAC's
        { kAudioChannelLayoutTag_AAC_6_0, { centre, left, right, leftSurround, rightSurround, centreSurround } },
        { kAudioChannelLayoutTag_AAC_6_1, { centre, left, right, leftSurround, rightSurround, centreSurround, LFE } },
        { kAudioChannelLayoutTag_AAC_7_0, { centre, left, right, leftSurround, rightSurround, leftSurroundRear, rightSurroundRear } },
        { kAudioChannelLayoutTag_AAC_7_1_B, { centre, left, right, leftSurround, rightSurround, leftSurroundRear, rightSurroundRear, LFE } },
        { kAudioChannelLayoutTag_AAC_7_1_C, { centre, left, right, leftSurround, rightSurround, LFE, topFrontLeft, topFrontRight } },
        { kAudioChannelLayoutTag_AAC_Octagonal, { centre, left, right, leftSurround, rightSurround, leftSurroundRear, rightSurroundRear, centreSurround } },

        // AC-3's and E-AC-3's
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

        // DTS's
        { kAudioChannelLayoutTag_DTS_3_1, { centre, left, right, LFE } },
        { kAudioChannelLayoutTag_DTS_4_1, { centre, left, right, centreSurround, LFE } },
        { kAudioChannelLayoutTag_DTS_6_0_A, { leftSurroundSide, rightSurroundSide, left, right, leftSurround, rightSurround } },
        { kAudioChannelLayoutTag_DTS_6_0_B, { centre, left, right, leftSurroundRear, rightSurroundRear, centreSurround } },
        { kAudioChannelLayoutTag_DTS_6_0_C, { centre, centreSurround, left, right, leftSurroundRear, rightSurroundRear } },
        { kAudioChannelLayoutTag_DTS_6_1_A, { leftSurroundSide, rightSurroundSide, left, right, leftSurround, rightSurround, LFE } },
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

    std::vector<int> speakers;
    for (const auto& named : layouts)
        if (named.tag == tag)
        {
            for (auto s : named.speakers)
                if (s != unknown) speakers.push_back (s);
            break;
        }
    return speakers;
}

// A channel's label as a speaker type.
int speakerOf (AudioChannelLabel label)
{
    using enum ChannelSet::ChannelType;
    if (label >= kAudioChannelLabel_Discrete_0 && label <= kAudioChannelLabel_Discrete_65535)
        return discreteChannel0 + (int) (label - kAudioChannelLabel_Discrete_0);
    switch (label)
    {
        case kAudioChannelLabel_Center: case kAudioChannelLabel_Mono:           return centre;
        case kAudioChannelLabel_Left: case kAudioChannelLabel_HeadphonesLeft:   return left;
        case kAudioChannelLabel_Right: case kAudioChannelLabel_HeadphonesRight: return right;
        case kAudioChannelLabel_LFEScreen:            return LFE;
        case kAudioChannelLabel_LFE2:                 return LFE2;
        case kAudioChannelLabel_LeftSurround:         return leftSurround;
        case kAudioChannelLabel_RightSurround:        return rightSurround;
        case kAudioChannelLabel_LeftCenter:           return leftCentre;
        case kAudioChannelLabel_RightCenter:          return rightCentre;
        case kAudioChannelLabel_CenterSurround:       return centreSurround;
        case kAudioChannelLabel_LeftSurroundDirect:   return leftSurroundSide;
        case kAudioChannelLabel_RightSurroundDirect:  return rightSurroundSide;
        case kAudioChannelLabel_RearSurroundLeft:     return leftSurroundRear;
        case kAudioChannelLabel_RearSurroundRight:    return rightSurroundRear;
        case kAudioChannelLabel_LeftWide:             return wideLeft;
        case kAudioChannelLabel_RightWide:            return wideRight;
        case kAudioChannelLabel_TopCenterSurround:    return topMiddle;
        case kAudioChannelLabel_VerticalHeightLeft:   return topFrontLeft;
        case kAudioChannelLabel_VerticalHeightCenter: return topFrontCentre;
        case kAudioChannelLabel_VerticalHeightRight:  return topFrontRight;
        case kAudioChannelLabel_TopBackLeft:          return topRearLeft;
        case kAudioChannelLabel_TopBackCenter:        return topRearCentre;
        case kAudioChannelLabel_TopBackRight:         return topRearRight;
        case kAudioChannelLabel_Ambisonic_W:          return ambisonicW;
        case kAudioChannelLabel_Ambisonic_X:          return ambisonicX;
        case kAudioChannelLabel_Ambisonic_Y:          return ambisonicY;
        case kAudioChannelLabel_Ambisonic_Z:          return ambisonicZ;
        default:                                      return unknown;
    }
}

constexpr AudioChannelLayoutTag hoaTag = (190U << 16) | 0;   // kAudioChannelLayoutTag_HOA_ACN_SN3D

// The speaker of each of the file's channels, in the file's order.
std::vector<int> fileSpeakers (const AudioChannelLayout& layout)
{
    const auto tag = layout.mChannelLayoutTag;
    const auto count = (int) (tag & 0xffff);
    std::vector<int> speakers;
    auto addNew = [&] (int s) { if (std::find (speakers.begin(), speakers.end(), s) == speakers.end()) speakers.push_back (s); };

    switch (tag & 0xffff0000)
    {
        case kAudioChannelLayoutTag_UseChannelBitmap:
            // Bit b is speaker b + 1, from the left (1) to the top rear right (18).
            for (int b = 0; b < 18; ++b)
                if (layout.mChannelBitmap & (1u << b)) speakers.push_back (b + 1);
            return speakers;

        case kAudioChannelLayoutTag_UseChannelDescriptions:
        {
            const auto described = layout.mNumberChannelDescriptions;
            for (UInt32 i = 0; i < described; ++i)
                addNew (speakerOf (layout.mChannelDescriptions[i].mChannelLabel));
            for (int n = 0; speakers.size() < (size_t) described; ++n)   // a speaker named twice: the next free numbered one
                addNew (ChannelSet::discreteChannel0 + n);
            return speakers;
        }

        case kAudioChannelLayoutTag_DiscreteInOrder:
            for (int i = 0; i < count; ++i) speakers.push_back (ChannelSet::discreteChannel0 + i);
            return speakers;

        default:
            break;
    }

    speakers = namedLayout (tag);
    if (! speakers.empty()) return speakers;

    if (tag >= hoaTag && tag <= (hoaTag | 0xffff))
        for (int order = 0; order <= 7; ++order)
            if (count == (order + 1) * (order + 1))
            {
                for (int acn = 0; acn < count; ++acn) speakers.push_back (ChannelSet::ambisonicACN (acn));
                return speakers;
            }
    for (int i = 0; i < count; ++i) speakers.push_back (ChannelSet::discreteChannel0 + i);
    return speakers;
}

//==============================================================================
// Core Audio's file reader, on the reader's bytes.
struct CoreAudioCodec final : Reader::Codec
{
    static constexpr int framesAtATime = 8192;

    CoreAudioCodec (Reader& r, Reader::Source& in) : reader (r), input (in)
    {
        reader.usesFloatingPointData = true;
        reader.bitsPerSample = 32;
        readCafTags (input, reader.metadata);
        if (! open()) return;
        const auto order = channelOrder();
        if (! askForFloats()) return;
        mapChannels (order);
        ok = true;
    }

    ~CoreAudioCodec() override
    {
        if (extFile != nullptr) ExtAudioFileDispose (extFile);
        if (file != nullptr) AudioFileClose (file);
    }

    // The file opened on the callbacks, and its rate, channels and length.
    bool open()
    {
        if (AudioFileOpenWithCallbacks (this, &readCallback, nullptr, &sizeCallback, nullptr, 0, &file) != noErr)
        {
            file = nullptr;
            return false;
        }
        if (ExtAudioFileWrapAudioFileID (file, false, &extFile) != noErr)
        {
            extFile = nullptr;
            return false;
        }

        AudioStreamBasicDescription format {};
        UInt32 size = sizeof (format);
        ExtAudioFileGetProperty (extFile, kExtAudioFileProperty_FileDataFormat, &size, &format);
        reader.numChannels = format.mChannelsPerFrame;
        reader.sampleRate = format.mSampleRate;

        SInt64 frames = reader.lengthInSamples;
        size = sizeof (frames);
        if (ExtAudioFileGetProperty (extFile, kExtAudioFileProperty_FileLengthFrames, &size, &frames) == noErr)
            reader.lengthInSamples = frames;
        return true;
    }

    // The file's speakers in its own order, where it says them; `speakers` their set.
    std::vector<int> channelOrder()
    {
        UInt32 size = 0, writable = 0;
        if (AudioFileGetPropertyInfo (file, kAudioFilePropertyChannelLayout, &size, &writable) != noErr
             || size < sizeof (AudioChannelLayout) - sizeof (AudioChannelDescription))
            return {};
        std::vector<unsigned char> bytes (std::max<size_t> (size, sizeof (AudioChannelLayout)), 0);
        if (AudioFileGetProperty (file, kAudioFilePropertyChannelLayout, &size, bytes.data()) != noErr)
            return {};

        auto order = fileSpeakers (*reinterpret_cast<const AudioChannelLayout*> (bytes.data()));
        speakers = order;
        std::sort (speakers.begin(), speakers.end());
        speakers.erase (std::unique (speakers.begin(), speakers.end()), speakers.end());
        hasLayout = speakers.size() == (size_t) reader.numChannels;
        return order;
    }

    // Floats out, each channel in a buffer of its own.
    bool askForFloats()
    {
        AudioStreamBasicDescription floats {};
        floats.mSampleRate = reader.sampleRate;
        floats.mFormatID = kAudioFormatLinearPCM;
        floats.mFormatFlags = kLinearPCMFormatFlagIsFloat | kLinearPCMFormatFlagIsNonInterleaved | kAudioFormatFlagsNativeEndian;
        floats.mBitsPerChannel = 32;
        floats.mChannelsPerFrame = reader.numChannels;
        floats.mBytesPerFrame = sizeof (float);
        floats.mFramesPerPacket = 1;
        floats.mBytesPerPacket = sizeof (float);
        return ExtAudioFileSetProperty (extFile, kExtAudioFileProperty_ClientDataFormat, sizeof (floats), &floats) == noErr;
    }

    // Where each of the file's channels goes: its own place, or with a layout, its
    // speaker's place among the file's speakers, lowest type first.
    void mapChannels (const std::vector<int>& order)
    {
        const auto channels = (size_t) reader.numChannels;
        bufferListBytes.assign (sizeof (AudioBufferList) + channels * sizeof (::AudioBuffer), 0);
        buffers()->mNumberBuffers = (UInt32) channels;
        placeOf.resize (channels);
        for (size_t i = 0; i < channels; ++i)
            placeOf[i] = hasLayout && i < order.size()
                       ? (int) (std::find (speakers.begin(), speakers.end(), order[i]) - speakers.begin())
                       : (int) i;
    }

    AudioBufferList* buffers() { return reinterpret_cast<AudioBufferList*> (bufferListBytes.data()); }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        // What's past the end is silence.
        const long long available = reader.lengthInSamples - startSample;
        if (available < numSamples)
        {
            for (int i = 0; i < numDest; ++i)
                if (dest[i] != nullptr) std::memset (dest[i] + startOffset, 0, (size_t) numSamples * sizeof (int));
            numSamples = (int) available;
        }
        if (numSamples <= 0) return true;

        if (readTo != startSample)
        {
            if (ExtAudioFileSeek (extFile, startSample) != noErr) return false;
            readTo = startSample;
        }

        while (numSamples > 0)
        {
            const int frames = decode (std::min (framesAtATime, numSamples));
            if (frames < 0) return false;
            if (frames == 0)
            {
                // It ended before the file said it would (cut short; or a few samples early, as macOS
                // 26 ends some): silence, not what the memory held before (0226).
                for (int i = 0; i < numDest; ++i)
                    if (dest[i] != nullptr) std::memset (dest[i] + startOffset, 0, (size_t) numSamples * sizeof (int));
                break;
            }
            copyOut (dest, numDest, startOffset, frames);
            startOffset += frames;
            numSamples -= frames;
            readTo += frames;
        }
        return true;
    }

    // Up to `frames` decoded into the buffers: how many came, or -1 where it failed.
    int decode (int frames)
    {
        const auto channels = (int) reader.numChannels;
        if (block.size() < (size_t) frames * (size_t) channels) block.resize ((size_t) frames * (size_t) channels);
        for (int c = 0; c < channels; ++c)
        {
            auto& b = buffers()->mBuffers[c];
            b.mNumberChannels = 1;
            b.mDataByteSize = (UInt32) ((size_t) frames * sizeof (float));
            b.mData = block.data() + (size_t) c * (size_t) frames;
        }
        auto got = (UInt32) frames;
        if (ExtAudioFileRead (extFile, &got, buffers()) != noErr) return -1;
        return (int) std::min (got, (UInt32) frames);
    }

    // Each of the destination's channels, highest first: the file's channel there put in
    // its place (none past the destination's channels), silence past the file's.
    void copyOut (int* const* dest, int numDest, int offset, int frames)
    {
        const auto channels = (int) reader.numChannels;
        const auto bytes = (size_t) frames * sizeof (float);
        for (int i = numDest; --i >= 0;)
        {
            const int place = i < channels ? placeOf[(size_t) i] : i;
            if (place >= numDest || dest[place] == nullptr) continue;
            if (i < channels) std::memcpy (dest[place] + offset, buffers()->mBuffers[i].mData, bytes);
            else std::memset (dest[place] + offset, 0, bytes);
        }
    }

    static SInt64 sizeCallback (void* client) { return static_cast<CoreAudioCodec*> (client)->input.total; }

    static OSStatus readCallback (void* client, SInt64 position, UInt32 count, void* buffer, UInt32* got)
    {
        auto& in = static_cast<CoreAudioCodec*> (client)->input;
        in.setPosition (position);
        *got = (UInt32) in.read (buffer, (int) count);
        return noErr;
    }

    Reader& reader;
    Reader::Source& input;
    AudioFileID file = nullptr;
    ExtAudioFileRef extFile = nullptr;
    std::vector<int> speakers, placeOf;
    bool hasLayout = false;
    std::vector<unsigned char> bufferListBytes;
    std::vector<float> block;
    long long readTo = 0;
    bool ok = false;
};
} // namespace

bool Reader::hasSystemDecoder() noexcept { return true; }

// Every extension Core Audio's file reader knows, each with its dot.
const std::vector<String>& Reader::systemExtensions()
{
    static const std::vector<String> list = []
    {
        std::vector<String> out;
        CFArrayRef extensions = nullptr;
        UInt32 size = sizeof (extensions);
        if (AudioFileGetGlobalInfo (kAudioFileGlobalInfo_AllExtensions, 0, nullptr, &size, &extensions) != noErr || extensions == nullptr)
            return out;
        for (CFIndex i = 0; i < CFArrayGetCount (extensions); ++i)
        {
            char text[64] = {};
            if (CFStringGetCString ((CFStringRef) CFArrayGetValueAtIndex (extensions, i), text, sizeof (text), kCFStringEncodingUTF8))
                out.push_back (String ("." + std::string (text)));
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
    const bool opened = codec->ok;
    r->codec = std::move (codec);
    if (opened) return r;
    return nullptr;
}

#elif defined (_WIN32)
namespace
{
//==============================================================================
// The reader's bytes as a COM stream, for Windows Media to read from (it only reads).
struct SourceStream final : IStream
{
    explicit SourceStream (Reader::Source& in) : source (in) {}

    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG) ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const auto left = --refs; if (left == 0) delete this; return (ULONG) left; }
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        if (out == nullptr) return E_POINTER;
        *out = nullptr;
        if (id != __uuidof (IUnknown) && id != __uuidof (IStream) && id != __uuidof (ISequentialStream))
            return E_NOINTERFACE;
        AddRef();
        *out = static_cast<IStream*> (this);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Read (void* dest, ULONG numBytes, ULONG* bytesRead) override
    {
        const auto got = source.read (dest, (int) numBytes);
        if (bytesRead != nullptr) *bytesRead = (ULONG) got;
        return got == (int) numBytes ? S_OK : S_FALSE;
    }

    // Any place within the bytes, or, for bytes in memory, before or after them too
    // (kept to their ends); a file's refuses one before its start.
    HRESULT STDMETHODCALLTYPE Seek (LARGE_INTEGER by, DWORD origin, ULARGE_INTEGER* result) override
    {
        auto to = (long long) by.QuadPart;
        if (origin == STREAM_SEEK_CUR) to += source.position;
        else if (origin == STREAM_SEEK_END) to += source.total;
        if (result != nullptr) result->QuadPart = (ULONGLONG) to;
        if (to < 0 && ! source.clamps) return E_NOTIMPL;
        source.setPosition (to);
        return S_OK;
    }

    // Copied on, 1 KB at a time, to the stream's end: numBytes only limits each
    // piece, as it always has (Windows Media asks for no more than there is).
    HRESULT STDMETHODCALLTYPE CopyTo (IStream* to, ULARGE_INTEGER numBytes, ULARGE_INTEGER* bytesRead, ULARGE_INTEGER* bytesWritten) override
    {
        unsigned long long copied = 0;
        const auto wanted = (long long) numBytes.QuadPart;
        while (wanted > 0 && ! source.exhausted())
        {
            char bytes[1024];
            const auto got = source.read (bytes, (int) std::min ((long long) sizeof (bytes), wanted));
            if (got <= 0) break;
            to->Write (bytes, (ULONG) got, nullptr);
            copied += (ULONG) got;
        }
        if (bytesRead != nullptr) bytesRead->QuadPart = copied;
        if (bytesWritten != nullptr) bytesWritten->QuadPart = copied;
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

    HRESULT STDMETHODCALLTYPE Commit (DWORD) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE Write (const void*, ULONG, ULONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Clone (IStream**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetSize (ULARGE_INTEGER) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Revert() override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE LockRegion (ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnlockRegion (ULARGE_INTEGER, ULARGE_INTEGER, DWORD) override { return E_NOTIMPL; }

    Reader::Source& source;
    long refs = 1;
};

// A COM object held: released when it goes.
template <typename T>
struct Com
{
    T* p = nullptr;
    Com() = default;
    Com (const Com&) = delete;
    Com (Com&& other) noexcept : p (std::exchange (other.p, nullptr)) {}
    Com& operator= (const Com&) = delete;
    ~Com() { reset(); }
    void reset() { if (p != nullptr) p->Release(); p = nullptr; }
    T** put() { reset(); return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }

    // The same object as another of its interfaces (none if it hasn't it).
    template <typename Other> Com<Other> as() const
    {
        Com<Other> other;
        if (p != nullptr) p->QueryInterface (__uuidof (Other), reinterpret_cast<void**> (other.put()));
        return other;
    }
};

using CreateSyncReader = HRESULT (WINAPI*) (IUnknown*, DWORD, IWMSyncReader**);

// WMMEDIATYPE_Audio, spelled out so nothing needs linking for it.
const GUID audioMediaType = { 0x73647561, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71 } };

// Times in Windows Media are in 100 ns steps.
constexpr long long stepsASecond = 10000000;

// Windows Media's reader: its samples kept a buffer at a time, 16 bits each, interleaved.
struct WindowsMediaCodec final : Reader::Codec
{
    WindowsMediaCodec (Reader& r, Reader::Source& in) : reader (r), input (in)
    {
        library = LoadLibraryW (L"Wmvcore.dll");
        auto create = library != nullptr ? reinterpret_cast<CreateSyncReader> (GetProcAddress (library, "WMCreateSyncReader")) : nullptr;
        if (create == nullptr) return;

        CoInitialize (nullptr);
        if (FAILED (create (nullptr, WMT_RIGHT_PLAYBACK, syncReader.put()))) return;
        auto* stream = new SourceStream (input);
        const HRESULT opened = syncReader->OpenStream (stream);
        stream->Release();
        if (FAILED (opened)) return;

        WORD streamNumber = 1;
        syncReader->GetStreamNumberForOutput (0, &streamNumber);
        syncReader->SetReadStreamSamples (streamNumber, false);
        readDetails();
    }

    ~WindowsMediaCodec() override
    {
        if (syncReader) syncReader->Close();
        syncReader.reset();
        if (library != nullptr) FreeLibrary (library);
    }

    // The file's length, and from its first stream's format, its rate, channels and depth.
    void readDetails()
    {
        auto header = syncReader.as<IWMHeaderInfo>();
        if (! header) return;
        QWORD length = 0;
        WORD lengthSize = sizeof (length), streamNumber = 0;
        WMT_ATTR_DATATYPE type;
        header->GetAttributeByName (&streamNumber, L"Duration", &type, (BYTE*) &length, &lengthSize);

        auto profile = syncReader.as<IWMProfile>();
        if (! profile) return;
        Com<IWMStreamConfig> config;
        if (FAILED (profile->GetStream (0, config.put()))) return;
        auto props = config.as<IWMMediaProps>();
        if (! props) return;

        DWORD typeSize = 0;
        props->GetMediaType (nullptr, &typeSize);
        std::vector<unsigned char> typeBytes (std::max<size_t> (typeSize, sizeof (WM_MEDIA_TYPE)), 0);
        auto* media = reinterpret_cast<WM_MEDIA_TYPE*> (typeBytes.data());
        props->GetMediaType (media, &typeSize);
        if (media->majortype != audioMediaType || media->pbFormat == nullptr) return;

        const auto* format = reinterpret_cast<const WAVEFORMATEX*> (media->pbFormat);
        reader.sampleRate = format->nSamplesPerSec;
        reader.numChannels = format->nChannels;
        reader.bitsPerSample = format->wBitsPerSample != 0 ? format->wBitsPerSample : 16;
        reader.lengthInSamples = (long long) ((length * (QWORD) reader.sampleRate) / (QWORD) stepsASecond);
    }

    int frameBytes() const { return (int) (reader.numChannels * sizeof (short)); }

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        if (reader.sampleRate <= 0) return false;
        CoInitialize (nullptr);

        // What's past the end is silence.
        const long long available = reader.lengthInSamples - startSample;
        if (available < numSamples)
        {
            for (int i = 0; i < numDest; ++i)
                if (dest[i] != nullptr) std::memset (dest[i] + startOffset, 0, (size_t) numSamples * sizeof (int));
            numSamples = (int) available;
        }

        while (numSamples > 0)
        {
            if (! (bufferedFrom <= startSample && startSample < bufferedTo) && ! fetch (startSample)) return false;
            const auto offset = (int) (startSample - bufferedFrom);
            if (offset < 0 || startSample >= bufferedTo) return false;   // what came isn't where it was asked for
            const auto frames = std::min (numSamples, (int) (bufferedTo - bufferedFrom - offset));
            copyOut (dest, numDest, startOffset, offset, frames);
            startSample += frames;
            startOffset += frames;
            numSamples -= frames;
        }
        return true;
    }

    // The next buffer of samples, from `wanted` where that's not where the last ended;
    // 256 frames of silence past the last. False where Windows Media fails.
    bool fetch (long long wanted)
    {
        const bool jumped = wanted != bufferedTo;
        if (jumped) syncReader->SetRange ((QWORD) (wanted * stepsASecond / (long long) reader.sampleRate), 0);

        Com<INSSBuffer> sample;
        QWORD time = 0, duration = 0;
        DWORD flags = 0, output = 0;
        WORD streamNumber = 0;
        const HRESULT got = syncReader->GetNextSample (1, sample.put(), &time, &duration, &flags, &output, &streamNumber);

        if (sample)
        {
            BYTE* bytes = nullptr;
            DWORD size = 0;
            sample->GetBufferAndLength (&bytes, &size);
            if (size == 0) return false;
            bufferedFrom = jumped ? (long long) ((time * (QWORD) reader.sampleRate) / (QWORD) stepsASecond) : bufferedTo;
            bufferedTo = bufferedFrom + std::max (0LL, (long long) size / (long long) frameBytes());
            if (buffer.size() < size) buffer.resize (size);
            std::memcpy (buffer.data(), bytes, size);
            return true;
        }
        if (got != NS_E_NO_MORE_SAMPLES) return false;

        bufferedFrom = wanted;
        bufferedTo = wanted + 256;
        if (buffer.size() < 256 * (size_t) frameBytes()) buffer.resize (256 * (size_t) frameBytes());
        std::fill (buffer.begin(), buffer.end(), (unsigned char) 0);
        return true;
    }

    // `frames` from the buffer's frame `from`, each 16-bit sample the top of a 32-bit one;
    // silence in channels past the file's.
    void copyOut (int* const* dest, int numDest, int offset, int from, int frames)
    {
        const auto channels = (int) reader.numChannels;
        const auto* samples = reinterpret_cast<const short*> (buffer.data() + (size_t) from * (size_t) frameBytes());
        for (int c = 0; c < numDest; ++c)
        {
            int* const to = dest[c] != nullptr ? dest[c] + offset : nullptr;
            if (to == nullptr) continue;
            if (c >= channels) { std::fill (to, to + frames, 0); continue; }
            for (int f = 0; f < frames; ++f)
                to[f] = (int) ((uint32_t) (unsigned short) samples[(size_t) f * (size_t) channels + (size_t) c] << 16);
        }
    }

    Reader& reader;
    Reader::Source& input;
    HMODULE library = nullptr;
    Com<IWMSyncReader> syncReader;
    std::vector<unsigned char> buffer;
    long long bufferedFrom = 0, bufferedTo = 0;
};
} // namespace

bool Reader::hasSystemDecoder() noexcept { return true; }

// What Windows Media reads.
const std::vector<String>& Reader::systemExtensions()
{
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
    if (r->sampleRate > 0) return r;   // a file it found a sound stream in
    return nullptr;
}

#else
bool Reader::hasSystemDecoder() noexcept { return false; }
std::unique_ptr<Reader> Reader::makeSystem (std::unique_ptr<Source>) { return nullptr; }
const std::vector<String>& Reader::systemExtensions() { static const std::vector<String> none; return none; }
#endif
} // namespace kf::audio
