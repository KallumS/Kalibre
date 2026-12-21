/*
    kf::audio::coreaudio - a Mac speaker layout (Core Audio's AudioChannelLayout and its
    tags) as Kalibre's ChannelSet and back, for the Audio Unit host (0199 layer 7, piece
    5c, step 5, part 4b; written again for Kalibre, 0201). A set has no order, so a
    layout's own order isn't kept. Held to the answers kept from JUCE's CoreAudioLayouts
    (Tests/App/TestChannelSet.cpp), so plug-ins are offered the same layouts as before.
*/

#pragma once

#include "BuiltFor.h"
#include "ChannelSet.h"

#if KF_MAC

#include <CoreAudioTypes/CoreAudioTypes.h>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace kf::audio::coreaudio
{

// The higher-order ambisonic tag (kAudioChannelLayoutTag_HOA_ACN_SN3D), with the count below.
constexpr AudioChannelLayoutTag hoaSN3D = (190U << 16) | 0;

// Each tag Kalibre knows and its speakers in Core Audio's order, in ChannelSet's short
// names (a number for a channel of no kind). A speaker Kalibre has no type for is given
// its nearest, so some tags come to the same set; where they do, the first here is the
// one a set is given back. Mid-side and SMPTE DTV's matrix totals are channels of no kind.
struct TagWords
{
    AudioChannelLayoutTag tag;
    const char* speakers;
};

inline constexpr TagWords tagWords[] = {
    { kAudioChannelLayoutTag_Mono,                "C" },
    { kAudioChannelLayoutTag_Stereo,              "L R" },
    { kAudioChannelLayoutTag_MPEG_3_0_A,          "L R C" },
    { kAudioChannelLayoutTag_ITU_2_1,             "L R Cs" },
    { kAudioChannelLayoutTag_MPEG_4_0_A,          "L R C Cs" },
    { kAudioChannelLayoutTag_MPEG_5_0_A,          "L R C Ls Rs" },
    { kAudioChannelLayoutTag_MPEG_5_1_A,          "L R C Lfe Ls Rs" },
    { kAudioChannelLayoutTag_AudioUnit_6_0,       "L R Ls Rs C Cs" },
    { kAudioChannelLayoutTag_MPEG_6_1_A,          "L R C Lfe Ls Rs Cs" },
    { kAudioChannelLayoutTag_DTS_6_0_A,           "Lss Rss L R Ls Rs" },
    { kAudioChannelLayoutTag_DTS_6_1_A,           "Lss Rss L R Ls Rs Lfe" },
    { kAudioChannelLayoutTag_AudioUnit_7_0,       "L R Lss Rss C Lrs Rrs" },
    { kAudioChannelLayoutTag_AudioUnit_7_0_Front, "L R Ls Rs C Lc Rc" },
    { kAudioChannelLayoutTag_MPEG_7_1_C,          "L R C Lfe Lss Rss Lrs Rrs" },
    { kAudioChannelLayoutTag_MPEG_7_1_A,          "L R C Lfe Ls Rs Lc Rc" },
    { kAudioChannelLayoutTag_Ambisonic_B_Format,  "W X Y Z" },
    { kAudioChannelLayoutTag_Quadraphonic,        "L R Ls Rs" },
    { kAudioChannelLayoutTag_Pentagonal,          "L R Lrs Rrs C" },
    { kAudioChannelLayoutTag_Hexagonal,           "L R Lrs Rrs C Cs" },
    { kAudioChannelLayoutTag_Octagonal,           "L R Ls Rs C Cs Wl Wr" },
    { kAudioChannelLayoutTag_Atmos_5_1_4,         "L R C Lfe Ls Rs Tfl Tfr Trl Trr" },
    { kAudioChannelLayoutTag_Atmos_7_1_2,         "L R C Lfe Lss Rss Lrs Rrs Tsl Tsr" },
    { kAudioChannelLayoutTag_Atmos_5_1_2,         "L R C Lfe Ls Rs Tsl Tsr" },
    { kAudioChannelLayoutTag_Atmos_7_1_4,         "L R C Lfe Lss Rss Lrs Rrs Tfl Tfr Trl Trr" },
    { kAudioChannelLayoutTag_Atmos_9_1_6,         "L R C Lfe Lss Rss Lrs Rrs Wl Wr Tfl Tfr Tsl Tsr Trl Trr" },
    { kAudioChannelLayoutTag_StereoHeadphones,    "L R" },
    { kAudioChannelLayoutTag_MatrixStereo,        "L R" },
    { kAudioChannelLayoutTag_MidSide,             "C 1" },
    { kAudioChannelLayoutTag_XY,                  "X Y" },
    { kAudioChannelLayoutTag_Binaural,            "L R" },
    { kAudioChannelLayoutTag_Cube,                "L R Ls Rs Tfl Tfr Trl Trr" },
    { kAudioChannelLayoutTag_MPEG_3_0_B,          "C L R" },
    { kAudioChannelLayoutTag_MPEG_4_0_B,          "C L R Cs" },
    { kAudioChannelLayoutTag_MPEG_5_0_B,          "L R Ls Rs C" },
    { kAudioChannelLayoutTag_MPEG_5_0_C,          "L C R Ls Rs" },
    { kAudioChannelLayoutTag_MPEG_5_0_D,          "C L R Ls Rs" },
    { kAudioChannelLayoutTag_MPEG_5_1_B,          "L R Ls Rs C Lfe" },
    { kAudioChannelLayoutTag_MPEG_5_1_C,          "L C R Ls Rs Lfe" },
    { kAudioChannelLayoutTag_MPEG_5_1_D,          "C L R Ls Rs Lfe" },
    { kAudioChannelLayoutTag_MPEG_7_1_B,          "C Lc Rc L R Ls Rs Lfe" },
    { kAudioChannelLayoutTag_Emagic_Default_7_1,  "L R Ls Rs C Lfe Lc Rc" },
    { kAudioChannelLayoutTag_SMPTE_DTV,           "L R C Lfe Ls Rs 1 2" },
    { kAudioChannelLayoutTag_ITU_2_2,             "L R Ls Rs" },
    { kAudioChannelLayoutTag_DVD_4,               "L R Lfe" },
    { kAudioChannelLayoutTag_DVD_5,               "L R Lfe Cs" },
    { kAudioChannelLayoutTag_DVD_6,               "L R Lfe Ls Rs" },
    { kAudioChannelLayoutTag_DVD_10,              "L R C Lfe" },
    { kAudioChannelLayoutTag_DVD_11,              "L R C Lfe Cs" },
    { kAudioChannelLayoutTag_DVD_18,              "L R Ls Rs Lfe" },
    { kAudioChannelLayoutTag_AAC_6_0,             "C L R Ls Rs Cs" },
    { kAudioChannelLayoutTag_AAC_6_1,             "C L R Ls Rs Cs Lfe" },
    { kAudioChannelLayoutTag_AAC_7_0,             "C L R Ls Rs Lrs Rrs" },
    { kAudioChannelLayoutTag_AAC_7_1_B,           "C L R Ls Rs Lrs Rrs Lfe" },
    { kAudioChannelLayoutTag_AAC_7_1_C,           "C L R Ls Rs Lfe Tfl Tfr" },
    { kAudioChannelLayoutTag_AAC_Octagonal,       "C L R Ls Rs Lrs Rrs Cs" },
    { kAudioChannelLayoutTag_TMH_10_2_std,        "L R C Tfc Lss Rss Ls Rs Tfl Tfr Wl Wr Trc Cs Lfe Lfe2" },
    { kAudioChannelLayoutTag_AC3_1_0_1,           "C Lfe" },
    { kAudioChannelLayoutTag_AC3_3_0,             "L C R" },
    { kAudioChannelLayoutTag_AC3_3_1,             "L C R Cs" },
    { kAudioChannelLayoutTag_AC3_3_0_1,           "L C R Lfe" },
    { kAudioChannelLayoutTag_AC3_2_1_1,           "L R Cs Lfe" },
    { kAudioChannelLayoutTag_AC3_3_1_1,           "L C R Cs Lfe" },
    { kAudioChannelLayoutTag_EAC_6_0_A,           "L C R Ls Rs Cs" },
    { kAudioChannelLayoutTag_EAC_7_0_A,           "L C R Ls Rs Lrs Rrs" },
    { kAudioChannelLayoutTag_EAC3_6_1_A,          "L C R Ls Rs Lfe Cs" },
    { kAudioChannelLayoutTag_EAC3_6_1_B,          "L C R Ls Rs Lfe Cs" },
    { kAudioChannelLayoutTag_EAC3_6_1_C,          "L C R Ls Rs Lfe Tfc" },
    { kAudioChannelLayoutTag_EAC3_7_1_A,          "L C R Ls Rs Lfe Lrs Rrs" },
    { kAudioChannelLayoutTag_EAC3_7_1_B,          "L C R Ls Rs Lfe Lc Rc" },
    { kAudioChannelLayoutTag_EAC3_7_1_C,          "L C R Ls Rs Lfe Lss Rss" },
    { kAudioChannelLayoutTag_EAC3_7_1_D,          "L C R Ls Rs Lfe Wl Wr" },
    { kAudioChannelLayoutTag_EAC3_7_1_E,          "L C R Ls Rs Lfe Tfl Tfr" },
    { kAudioChannelLayoutTag_EAC3_7_1_F,          "L C R Ls Rs Lfe Cs Tm" },
    { kAudioChannelLayoutTag_EAC3_7_1_G,          "L C R Ls Rs Lfe Cs Tfc" },
    { kAudioChannelLayoutTag_EAC3_7_1_H,          "L C R Ls Rs Lfe Cs Tfc" },
    { kAudioChannelLayoutTag_DTS_3_1,             "C L R Lfe" },
    { kAudioChannelLayoutTag_DTS_4_1,             "C L R Cs Lfe" },
    { kAudioChannelLayoutTag_DTS_6_0_B,           "C L R Lrs Rrs Cs" },
    { kAudioChannelLayoutTag_DTS_6_0_C,           "C Cs L R Lrs Rrs" },
    { kAudioChannelLayoutTag_DTS_6_1_B,           "C L R Lrs Rrs Cs Lfe" },
    { kAudioChannelLayoutTag_DTS_6_1_C,           "C Cs L R Lrs Rrs Lfe" },
    { kAudioChannelLayoutTag_DTS_6_1_D,           "C L R Ls Rs Lfe Cs" },
    { kAudioChannelLayoutTag_DTS_7_0,             "Lc C Rc L R Ls Rs" },
    { kAudioChannelLayoutTag_DTS_7_1,             "Lc C Rc L R Ls Rs Lfe" },
    { kAudioChannelLayoutTag_DTS_8_0_A,           "Lc Rc L R Ls Rs Lrs Rrs" },
    { kAudioChannelLayoutTag_DTS_8_0_B,           "Lc C Rc L R Ls Cs Rs" },
    { kAudioChannelLayoutTag_DTS_8_1_A,           "Lc Rc L R Ls Rs Lrs Rrs Lfe" },
    { kAudioChannelLayoutTag_DTS_8_1_B,           "Lc C Rc L R Ls Cs Rs Lfe" },
};

// A tag's speakers, in its order.
inline std::vector<ChannelSet::ChannelType> typesIn (const char* words)
{
    std::vector<ChannelSet::ChannelType> types;
    std::string word;
    for (const char* c = words;; ++c)
    {
        if (*c != ' ' && *c != 0)
        {
            word += *c;
            continue;
        }
        if (! word.empty()) types.push_back (ChannelSet::getChannelTypeFromAbbreviation (String (word)));
        word.clear();
        if (*c == 0) return types;
    }
}

inline const TagWords* entryFor (AudioChannelLayoutTag tag)
{
    const auto found = std::find_if (std::begin (tagWords), std::end (tagWords), [tag] (const TagWords& t) { return t.tag == tag; });
    return found == std::end (tagWords) ? nullptr : found;
}

// The speakers a tag names, in its order: from the table; an ambisonic tag's by its count;
// any other, its count of channels of no kind.
inline std::vector<ChannelSet::ChannelType> speakersOf (AudioChannelLayoutTag tag)
{
    if (const auto* known = entryFor (tag)) return typesIn (known->speakers);
    const auto count = (int) (tag & 0xffff);
    if ((tag & 0xffff0000) == hoaSN3D)
        if (const int order = ChannelSet::getAmbisonicOrderForNumChannels (count); order >= 0)
            return ChannelSet::ambisonic (order).getChannelTypes();
    return ChannelSet::discreteChannels (count).getChannelTypes();
}

// A speaker by Apple's label; a discrete label as a channel of no kind; unknown for the rest.
inline ChannelSet::ChannelType typeOfLabel (AudioChannelLabel label) noexcept
{
    using S = ChannelSet;
    if (label >= kAudioChannelLabel_Discrete_0 && label <= kAudioChannelLabel_Discrete_65535)
        return (S::ChannelType) (S::discreteChannel0 + (int) (label - kAudioChannelLabel_Discrete_0));
    static constexpr std::pair<AudioChannelLabel, S::ChannelType> labels[] = {
        { kAudioChannelLabel_Left, S::left },                      { kAudioChannelLabel_Right, S::right },
        { kAudioChannelLabel_HeadphonesLeft, S::left },            { kAudioChannelLabel_HeadphonesRight, S::right },
        { kAudioChannelLabel_Center, S::centre },                  { kAudioChannelLabel_Mono, S::centre },
        { kAudioChannelLabel_LFEScreen, S::LFE },                  { kAudioChannelLabel_LFE2, S::LFE2 },
        { kAudioChannelLabel_LeftSurround, S::leftSurround },      { kAudioChannelLabel_RightSurround, S::rightSurround },
        { kAudioChannelLabel_LeftCenter, S::leftCentre },          { kAudioChannelLabel_RightCenter, S::rightCentre },
        { kAudioChannelLabel_CenterSurround, S::surround },
        { kAudioChannelLabel_LeftSurroundDirect, S::leftSurroundSide }, { kAudioChannelLabel_RightSurroundDirect, S::rightSurroundSide },
        { kAudioChannelLabel_RearSurroundLeft, S::leftSurroundRear }, { kAudioChannelLabel_RearSurroundRight, S::rightSurroundRear },
        { kAudioChannelLabel_LeftWide, S::wideLeft },              { kAudioChannelLabel_RightWide, S::wideRight },
        { kAudioChannelLabel_TopCenterSurround, S::topMiddle },
        { kAudioChannelLabel_VerticalHeightLeft, S::topFrontLeft }, { kAudioChannelLabel_VerticalHeightCenter, S::topFrontCentre },
        { kAudioChannelLabel_VerticalHeightRight, S::topFrontRight },
        { kAudioChannelLabel_TopBackLeft, S::topRearLeft },        { kAudioChannelLabel_TopBackCenter, S::topRearCentre },
        { kAudioChannelLabel_TopBackRight, S::topRearRight },
        { kAudioChannelLabel_Ambisonic_W, S::ambisonicW },         { kAudioChannelLabel_Ambisonic_X, S::ambisonicX },
        { kAudioChannelLabel_Ambisonic_Y, S::ambisonicY },         { kAudioChannelLabel_Ambisonic_Z, S::ambisonicZ },
    };
    for (const auto& [l, type] : labels)
        if (l == label) return type;
    return S::unknown;
}

// A whole layout's speakers: by the WAV-style bitmap, by each channel's label (each speaker
// once, made up to the count with channels of no kind where labels came to the same one),
// so many channels in order, or by its tag.
inline std::vector<ChannelSet::ChannelType> channelsOf (const AudioChannelLayout& layout)
{
    const auto kind = layout.mChannelLayoutTag & 0xffff0000;
    if (kind == kAudioChannelLayoutTag_UseChannelBitmap)
        return ChannelSet::fromWaveChannelMask ((std::int32_t) layout.mChannelBitmap).getChannelTypes();
    if (kind == kAudioChannelLayoutTag_DiscreteInOrder)
        return ChannelSet::discreteChannels ((int) (layout.mChannelLayoutTag & 0xffff)).getChannelTypes();
    if (kind != kAudioChannelLayoutTag_UseChannelDescriptions) return speakersOf (layout.mChannelLayoutTag);

    std::vector<ChannelSet::ChannelType> types;
    const auto addNew = [&types] (ChannelSet::ChannelType t)
    {
        if (std::find (types.begin(), types.end(), t) == types.end()) types.push_back (t);
    };
    const auto count = (size_t) layout.mNumberChannelDescriptions;
    for (size_t i = 0; i < count; ++i) addNew (typeOfLabel (layout.mChannelDescriptions[i].mChannelLabel));
    for (int extra = 0; types.size() < count; ++extra) addNew ((ChannelSet::ChannelType) (ChannelSet::discreteChannel0 + extra));
    return types;
}

inline ChannelSet fromCoreAudio (const AudioChannelLayout& layout) { return ChannelSet::channelSetWithChannels (channelsOf (layout)); }
inline ChannelSet fromCoreAudio (AudioChannelLayoutTag tag) { return ChannelSet::channelSetWithChannels (speakersOf (tag)); }

// A set's tag: ambisonic by its count; else the first tag whose speakers are the set's;
// else its count of channels in order.
inline AudioChannelLayoutTag toCoreAudio (const ChannelSet& set)
{
    if (set.getAmbisonicOrder() >= 0) return hoaSN3D | (AudioChannelLayoutTag) set.size();
    for (const auto& t : tagWords)
        if (ChannelSet::channelSetWithChannels (typesIn (t.speakers)) == set) return t.tag;
    return kAudioChannelLayoutTag_DiscreteInOrder | (AudioChannelLayoutTag) set.size();
}

// Every tag in the table, then the ambisonic ones to the fifth order, each once.
inline std::vector<AudioChannelLayoutTag> knownTags()
{
    std::vector<AudioChannelLayoutTag> tags;
    const auto addNew = [&tags] (AudioChannelLayoutTag t)
    {
        if (std::find (tags.begin(), tags.end(), t) == tags.end()) tags.push_back (t);
    };
    for (const auto& t : tagWords) addNew (t.tag);
    for (AudioChannelLayoutTag order = 0; order <= 5; ++order) addNew (hoaSN3D | ((order + 1) * (order + 1)));
    return tags;
}

} // namespace kf::audio::coreaudio

#endif
