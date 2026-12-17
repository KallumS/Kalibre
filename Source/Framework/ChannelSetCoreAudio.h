/*
    kf::audio::coreaudio - a Mac speaker layout (Core Audio's AudioChannelLayout and its
    tags) as Kalibre's ChannelSet and back (0199 layer 7, piece 5c, step 5, part 4b),
    ported from JUCE's CoreAudioLayouts rule for rule (AGPLv3, as Kalibre), for the
    Audio Unit host. Like JUCE's, it can't keep the channels' order: a set has none.
    Checked against JUCE's own in Tests/App/TestChannelSet.cpp.
*/

#pragma once

#include "BuiltFor.h"
#include "ChannelSet.h"

#if KF_MAC

#include <CoreAudioTypes/CoreAudioTypes.h>

#include <algorithm>
#include <array>
#include <vector>

namespace kf::audio::coreaudio
{

// The higher-order ambisonic tag (kAudioChannelLayoutTag_HOA_ACN_SN3D), with the count below.
constexpr AudioChannelLayoutTag hoaSN3D = (190U << 16) | 0;

struct TagSpeakers
{
    AudioChannelLayoutTag tag;
    std::array<int, 16> types;   // ChannelSet's types, in Core Audio's order; 0 past the end
};

// JUCE's table: each tag and its speakers by Kalibre's (JUCE's) names. Apple's labels
// that JUCE has no speaker for are given its nearest, so some tags read the same here.
inline const std::vector<TagSpeakers>& table()
{
    using S = ChannelSet;
    constexpr int L = S::left, R = S::right, C = S::centre, Lfe = S::LFE, Ls = S::leftSurround, Rs = S::rightSurround,
                  Lc = S::leftCentre, Rc = S::rightCentre, Cs = S::centreSurround, Lss = S::leftSurroundSide, Rss = S::rightSurroundSide,
                  Tm = S::topMiddle, Tfl = S::topFrontLeft, Tfc = S::topFrontCentre, Tfr = S::topFrontRight,
                  Trl = S::topRearLeft, Trc = S::topRearCentre, Trr = S::topRearRight, Lfe2 = S::LFE2,
                  Lrs = S::leftSurroundRear, Rrs = S::rightSurroundRear, Wl = S::wideLeft, Wr = S::wideRight,
                  Tsl = S::topSideLeft, Tsr = S::topSideRight,
                  W = S::ambisonicW, X = S::ambisonicX, Y = S::ambisonicY, Z = S::ambisonicZ, D0 = S::discreteChannel0;
    static const std::vector<TagSpeakers> t {
        { kAudioChannelLayoutTag_Mono, { C } },
        { kAudioChannelLayoutTag_Stereo, { L, R } },
        { kAudioChannelLayoutTag_MPEG_3_0_A, { L, R, C } },
        { kAudioChannelLayoutTag_ITU_2_1, { L, R, Cs } },
        { kAudioChannelLayoutTag_MPEG_4_0_A, { L, R, C, Cs } },
        { kAudioChannelLayoutTag_MPEG_5_0_A, { L, R, C, Ls, Rs } },
        { kAudioChannelLayoutTag_MPEG_5_1_A, { L, R, C, Lfe, Ls, Rs } },
        { kAudioChannelLayoutTag_AudioUnit_6_0, { L, R, Ls, Rs, C, Cs } },
        { kAudioChannelLayoutTag_MPEG_6_1_A, { L, R, C, Lfe, Ls, Rs, Cs } },
        { kAudioChannelLayoutTag_DTS_6_0_A, { Lss, Rss, L, R, Ls, Rs } },
        { kAudioChannelLayoutTag_DTS_6_1_A, { Lss, Rss, L, R, Ls, Rs, Lfe } },
        { kAudioChannelLayoutTag_AudioUnit_7_0, { L, R, Lss, Rss, C, Lrs, Rrs } },
        { kAudioChannelLayoutTag_AudioUnit_7_0_Front, { L, R, Ls, Rs, C, Lc, Rc } },
        { kAudioChannelLayoutTag_MPEG_7_1_C, { L, R, C, Lfe, Lss, Rss, Lrs, Rrs } },
        { kAudioChannelLayoutTag_MPEG_7_1_A, { L, R, C, Lfe, Ls, Rs, Lc, Rc } },
        { kAudioChannelLayoutTag_Ambisonic_B_Format, { W, X, Y, Z } },
        { kAudioChannelLayoutTag_Quadraphonic, { L, R, Ls, Rs } },
        { kAudioChannelLayoutTag_Pentagonal, { L, R, Lrs, Rrs, C } },
        { kAudioChannelLayoutTag_Hexagonal, { L, R, Lrs, Rrs, C, Cs } },
        { kAudioChannelLayoutTag_Octagonal, { L, R, Ls, Rs, C, Cs, Wl, Wr } },
        { kAudioChannelLayoutTag_Atmos_5_1_4, { L, R, C, Lfe, Ls, Rs, Tfl, Tfr, Trl, Trr } },
        { kAudioChannelLayoutTag_Atmos_7_1_2, { L, R, C, Lfe, Lss, Rss, Lrs, Rrs, Tsl, Tsr } },
        { kAudioChannelLayoutTag_Atmos_5_1_2, { L, R, C, Lfe, Ls, Rs, Tsl, Tsr } },
        { kAudioChannelLayoutTag_Atmos_7_1_4, { L, R, C, Lfe, Lss, Rss, Lrs, Rrs, Tfl, Tfr, Trl, Trr } },
        { kAudioChannelLayoutTag_Atmos_9_1_6, { L, R, C, Lfe, Lss, Rss, Lrs, Rrs, Wl, Wr, Tfl, Tfr, Tsl, Tsr, Trl, Trr } },
        // More uncommon layouts...
        { kAudioChannelLayoutTag_StereoHeadphones, { L, R } },
        { kAudioChannelLayoutTag_MatrixStereo, { L, R } },
        { kAudioChannelLayoutTag_MidSide, { C, D0 } },
        { kAudioChannelLayoutTag_XY, { X, Y } },
        { kAudioChannelLayoutTag_Binaural, { L, R } },
        { kAudioChannelLayoutTag_Cube, { L, R, Ls, Rs, Tfl, Tfr, Trl, Trr } },
        { kAudioChannelLayoutTag_MPEG_3_0_B, { C, L, R } },
        { kAudioChannelLayoutTag_MPEG_4_0_B, { C, L, R, Cs } },
        { kAudioChannelLayoutTag_MPEG_5_0_B, { L, R, Ls, Rs, C } },
        { kAudioChannelLayoutTag_MPEG_5_0_C, { L, C, R, Ls, Rs } },
        { kAudioChannelLayoutTag_MPEG_5_0_D, { C, L, R, Ls, Rs } },
        { kAudioChannelLayoutTag_MPEG_5_1_B, { L, R, Ls, Rs, C, Lfe } },
        { kAudioChannelLayoutTag_MPEG_5_1_C, { L, C, R, Ls, Rs, Lfe } },
        { kAudioChannelLayoutTag_MPEG_5_1_D, { C, L, R, Ls, Rs, Lfe } },
        { kAudioChannelLayoutTag_MPEG_7_1_B, { C, Lc, Rc, L, R, Ls, Rs, Lfe } },
        { kAudioChannelLayoutTag_Emagic_Default_7_1, { L, R, Ls, Rs, C, Lfe, Lc, Rc } },
        { kAudioChannelLayoutTag_SMPTE_DTV, { L, R, C, Lfe, Ls, Rs, D0, D0 + 1 } },   // the matrix's totals as channels of no kind
        { kAudioChannelLayoutTag_ITU_2_2, { L, R, Ls, Rs } },
        { kAudioChannelLayoutTag_DVD_4, { L, R, Lfe } },
        { kAudioChannelLayoutTag_DVD_5, { L, R, Lfe, Cs } },
        { kAudioChannelLayoutTag_DVD_6, { L, R, Lfe, Ls, Rs } },
        { kAudioChannelLayoutTag_DVD_10, { L, R, C, Lfe } },
        { kAudioChannelLayoutTag_DVD_11, { L, R, C, Lfe, Cs } },
        { kAudioChannelLayoutTag_DVD_18, { L, R, Ls, Rs, Lfe } },
        { kAudioChannelLayoutTag_AAC_6_0, { C, L, R, Ls, Rs, Cs } },
        { kAudioChannelLayoutTag_AAC_6_1, { C, L, R, Ls, Rs, Cs, Lfe } },
        { kAudioChannelLayoutTag_AAC_7_0, { C, L, R, Ls, Rs, Lrs, Rrs } },
        { kAudioChannelLayoutTag_AAC_7_1_B, { C, L, R, Ls, Rs, Lrs, Rrs, Lfe } },
        { kAudioChannelLayoutTag_AAC_7_1_C, { C, L, R, Ls, Rs, Lfe, Tfl, Tfr } },
        { kAudioChannelLayoutTag_AAC_Octagonal, { C, L, R, Ls, Rs, Lrs, Rrs, Cs } },
        { kAudioChannelLayoutTag_TMH_10_2_std, { L, R, C, Tfc, Lss, Rss, Ls, Rs, Tfl, Tfr, Wl, Wr, Trc, Cs, Lfe, Lfe2 } },
        { kAudioChannelLayoutTag_AC3_1_0_1, { C, Lfe } },
        { kAudioChannelLayoutTag_AC3_3_0, { L, C, R } },
        { kAudioChannelLayoutTag_AC3_3_1, { L, C, R, Cs } },
        { kAudioChannelLayoutTag_AC3_3_0_1, { L, C, R, Lfe } },
        { kAudioChannelLayoutTag_AC3_2_1_1, { L, R, Cs, Lfe } },
        { kAudioChannelLayoutTag_AC3_3_1_1, { L, C, R, Cs, Lfe } },
        { kAudioChannelLayoutTag_EAC_6_0_A, { L, C, R, Ls, Rs, Cs } },
        { kAudioChannelLayoutTag_EAC_7_0_A, { L, C, R, Ls, Rs, Lrs, Rrs } },
        { kAudioChannelLayoutTag_EAC3_6_1_A, { L, C, R, Ls, Rs, Lfe, Cs } },
        { kAudioChannelLayoutTag_EAC3_6_1_B, { L, C, R, Ls, Rs, Lfe, Cs } },
        { kAudioChannelLayoutTag_EAC3_6_1_C, { L, C, R, Ls, Rs, Lfe, Tfc } },
        { kAudioChannelLayoutTag_EAC3_7_1_A, { L, C, R, Ls, Rs, Lfe, Lrs, Rrs } },
        { kAudioChannelLayoutTag_EAC3_7_1_B, { L, C, R, Ls, Rs, Lfe, Lc, Rc } },
        { kAudioChannelLayoutTag_EAC3_7_1_C, { L, C, R, Ls, Rs, Lfe, Lss, Rss } },
        { kAudioChannelLayoutTag_EAC3_7_1_D, { L, C, R, Ls, Rs, Lfe, Wl, Wr } },
        { kAudioChannelLayoutTag_EAC3_7_1_E, { L, C, R, Ls, Rs, Lfe, Tfl, Tfr } },
        { kAudioChannelLayoutTag_EAC3_7_1_F, { L, C, R, Ls, Rs, Lfe, Cs, Tm } },
        { kAudioChannelLayoutTag_EAC3_7_1_G, { L, C, R, Ls, Rs, Lfe, Cs, Tfc } },
        { kAudioChannelLayoutTag_EAC3_7_1_H, { L, C, R, Ls, Rs, Lfe, Cs, Tfc } },
        { kAudioChannelLayoutTag_DTS_3_1, { C, L, R, Lfe } },
        { kAudioChannelLayoutTag_DTS_4_1, { C, L, R, Cs, Lfe } },
        { kAudioChannelLayoutTag_DTS_6_0_B, { C, L, R, Lrs, Rrs, Cs } },
        { kAudioChannelLayoutTag_DTS_6_0_C, { C, Cs, L, R, Lrs, Rrs } },
        { kAudioChannelLayoutTag_DTS_6_1_B, { C, L, R, Lrs, Rrs, Cs, Lfe } },
        { kAudioChannelLayoutTag_DTS_6_1_C, { C, Cs, L, R, Lrs, Rrs, Lfe } },
        { kAudioChannelLayoutTag_DTS_6_1_D, { C, L, R, Ls, Rs, Lfe, Cs } },
        { kAudioChannelLayoutTag_DTS_7_0, { Lc, C, Rc, L, R, Ls, Rs } },
        { kAudioChannelLayoutTag_DTS_7_1, { Lc, C, Rc, L, R, Ls, Rs, Lfe } },
        { kAudioChannelLayoutTag_DTS_8_0_A, { Lc, Rc, L, R, Ls, Rs, Lrs, Rrs } },
        { kAudioChannelLayoutTag_DTS_8_0_B, { Lc, C, Rc, L, R, Ls, Cs, Rs } },
        { kAudioChannelLayoutTag_DTS_8_1_A, { Lc, Rc, L, R, Ls, Rs, Lrs, Rrs, Lfe } },
        { kAudioChannelLayoutTag_DTS_8_1_B, { Lc, C, Rc, L, R, Ls, Cs, Rs, Lfe } },
    };
    return t;
}

inline std::vector<ChannelSet::ChannelType> typesOf (const TagSpeakers& item)
{
    std::vector<ChannelSet::ChannelType> out;
    for (int t : item.types)
    {
        if (t == ChannelSet::unknown) break;
        out.push_back ((ChannelSet::ChannelType) t);
    }
    return out;
}

// The speakers a tag names, in Core Audio's order (JUCE's getSpeakerLayoutForCoreAudioTag).
inline std::vector<ChannelSet::ChannelType> speakersOf (AudioChannelLayoutTag tag)
{
    for (auto& item : table())
        if (item.tag == tag) return typesOf (item);
    const auto count = tag & 0xffff;
    if (tag >= hoaSN3D && tag <= (hoaSN3D | 0xffff))
        if (const auto order = ChannelSet::getAmbisonicOrderForNumChannels ((int) count); order != -1)
            return ChannelSet::ambisonic (order).getChannelTypes();
    std::vector<ChannelSet::ChannelType> out;
    for (UInt32 i = 0; i < count; ++i) out.push_back ((ChannelSet::ChannelType) (ChannelSet::discreteChannel0 + (int) i));
    return out;
}

// A speaker by Apple's label (JUCE's getChannelTypeFromAudioChannelLabel).
inline ChannelSet::ChannelType typeOfLabel (AudioChannelLabel label) noexcept
{
    using S = ChannelSet;
    if (label >= kAudioChannelLabel_Discrete_0 && label <= kAudioChannelLabel_Discrete_65535)
        return (S::ChannelType) (S::discreteChannel0 + (int) (label - kAudioChannelLabel_Discrete_0));
    switch (label)
    {
        case kAudioChannelLabel_Center:
        case kAudioChannelLabel_Mono:                return S::centre;
        case kAudioChannelLabel_Left:
        case kAudioChannelLabel_HeadphonesLeft:      return S::left;
        case kAudioChannelLabel_Right:
        case kAudioChannelLabel_HeadphonesRight:     return S::right;
        case kAudioChannelLabel_LFEScreen:           return S::LFE;
        case kAudioChannelLabel_LeftSurround:        return S::leftSurround;
        case kAudioChannelLabel_RightSurround:       return S::rightSurround;
        case kAudioChannelLabel_LeftCenter:          return S::leftCentre;
        case kAudioChannelLabel_RightCenter:         return S::rightCentre;
        case kAudioChannelLabel_CenterSurround:      return S::surround;
        case kAudioChannelLabel_LeftSurroundDirect:  return S::leftSurroundSide;
        case kAudioChannelLabel_RightSurroundDirect: return S::rightSurroundSide;
        case kAudioChannelLabel_TopCenterSurround:   return S::topMiddle;
        case kAudioChannelLabel_VerticalHeightLeft:  return S::topFrontLeft;
        case kAudioChannelLabel_VerticalHeightRight: return S::topFrontRight;
        case kAudioChannelLabel_VerticalHeightCenter:return S::topFrontCentre;
        case kAudioChannelLabel_TopBackLeft:         return S::topRearLeft;
        case kAudioChannelLabel_RearSurroundLeft:    return S::leftSurroundRear;
        case kAudioChannelLabel_TopBackRight:        return S::topRearRight;
        case kAudioChannelLabel_RearSurroundRight:   return S::rightSurroundRear;
        case kAudioChannelLabel_TopBackCenter:       return S::topRearCentre;
        case kAudioChannelLabel_LFE2:                return S::LFE2;
        case kAudioChannelLabel_LeftWide:            return S::wideLeft;
        case kAudioChannelLabel_RightWide:           return S::wideRight;
        case kAudioChannelLabel_Ambisonic_W:         return S::ambisonicW;
        case kAudioChannelLabel_Ambisonic_X:         return S::ambisonicX;
        case kAudioChannelLabel_Ambisonic_Y:         return S::ambisonicY;
        case kAudioChannelLabel_Ambisonic_Z:         return S::ambisonicZ;
        default:                                     return S::unknown;
    }
}

// A whole layout's speakers (JUCE's getCoreAudioLayoutChannels): by bitmap, by each
// channel's description, numbered in order, or by its tag.
inline std::vector<ChannelSet::ChannelType> channelsOf (const AudioChannelLayout& layout)
{
    switch (layout.mChannelLayoutTag & 0xffff0000)
    {
        case kAudioChannelLayoutTag_UseChannelBitmap:
            return ChannelSet::fromWaveChannelMask ((std::int32_t) layout.mChannelBitmap).getChannelTypes();
        case kAudioChannelLayoutTag_UseChannelDescriptions:
        {
            std::vector<ChannelSet::ChannelType> out;
            auto addOnce = [&out] (ChannelSet::ChannelType t) { if (std::find (out.begin(), out.end(), t) == out.end()) out.push_back (t); };
            for (UInt32 i = 0; i < layout.mNumberChannelDescriptions; ++i) addOnce (typeOfLabel (layout.mChannelDescriptions[i].mChannelLabel));
            // Labels that come to the same speaker: the rest made up with channels of no kind.
            for (int j = 0; out.size() < (size_t) layout.mNumberChannelDescriptions; ++j)
                addOnce ((ChannelSet::ChannelType) (ChannelSet::discreteChannel0 + j));
            return out;
        }
        case kAudioChannelLayoutTag_DiscreteInOrder:
            return ChannelSet::discreteChannels ((int) layout.mChannelLayoutTag & 0xffff).getChannelTypes();
        default:
            break;
    }
    return speakersOf (layout.mChannelLayoutTag);
}

inline ChannelSet fromCoreAudio (const AudioChannelLayout& layout) { return ChannelSet::channelSetWithChannels (channelsOf (layout)); }
inline ChannelSet fromCoreAudio (AudioChannelLayoutTag tag) { return ChannelSet::channelSetWithChannels (speakersOf (tag)); }

// The tag for a set: ambisonic by its count, else the first in the table with its speakers,
// else so many channels in order.
inline AudioChannelLayoutTag toCoreAudio (const ChannelSet& set)
{
    if (set.getAmbisonicOrder() >= 0) return hoaSN3D | (unsigned) set.size();
    for (auto& item : table())
        if (ChannelSet::channelSetWithChannels (typesOf (item)) == set) return item.tag;
    return kAudioChannelLayoutTag_DiscreteInOrder | (AudioChannelLayoutTag) set.size();
}

// Every tag the table knows, and the ambisonic ones to the fifth order.
inline std::vector<AudioChannelLayoutTag> knownTags()
{
    std::vector<AudioChannelLayoutTag> tags;
    auto addOnce = [&tags] (AudioChannelLayoutTag t) { if (std::find (tags.begin(), tags.end(), t) == tags.end()) tags.push_back (t); };
    for (auto& item : table()) addOnce (item.tag);
    for (unsigned order = 0; order <= 5; ++order) addOnce (hoaSN3D | ((order + 1) * (order + 1)));
    return tags;
}

} // namespace kf::audio::coreaudio

#endif
