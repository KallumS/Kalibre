// kf::audio::ChannelSet and its Mac speaker layouts (0199 layer 7, piece 5c, step 5, part 4b)
// against JUCE's AudioChannelSet and CoreAudioLayouts: every answer the same, for every speaker,
// every named set, counts to well past JUCE's named ones, abbreviations good and bad, wave masks
// and, on the Mac, every layout tag JUCE knows.
#include "Check.h"
#include "BuiltFor.h"
#include "ChannelSet.h"
#include "ChannelSetCoreAudio.h"

#include <juce_audio_basics/juce_audio_basics.h>
#if KF_MAC
 #include <juce_audio_basics/native/juce_CoreAudioLayouts_mac.h>
#endif

#include <cstdio>
#include <random>
#include <string>
#include <vector>

using kf::audio::ChannelSet;
using juce::AudioChannelSet;

namespace
{
struct Compare
{
    int differences = 0;
    void same (const std::string& what, const std::string& mine, const std::string& theirs)
    {
        if (mine == theirs) return;
        if (++differences <= 40) std::printf ("  %s: Kalibre's \"%s\", JUCE's \"%s\"\n", what.c_str(), mine.c_str(), theirs.c_str());
    }
    void same (const std::string& what, long long mine, long long theirs) { same (what, std::to_string (mine), std::to_string (theirs)); }
};

std::string typesOf (const ChannelSet& s)
{
    std::string out;
    for (auto t : s.getChannelTypes()) out += std::to_string ((int) t) + ",";
    return out;
}
std::string typesOf (const AudioChannelSet& s)
{
    std::string out;
    for (auto t : s.getChannelTypes()) out += std::to_string ((int) t) + ",";
    return out;
}
std::string text (const kf::String& s) { return s.toStdString(); }
std::string text (const juce::String& s) { return s.toStdString(); }

ChannelSet mineOf (const AudioChannelSet& s)
{
    ChannelSet m;
    for (auto t : s.getChannelTypes()) m.addChannel ((ChannelSet::ChannelType) (int) t);
    return m;
}

// Every function of one set, side by side.
void compareSets (Compare& c, const std::string& name, const ChannelSet& m, const AudioChannelSet& j)
{
    c.same (name + " types", typesOf (m), typesOf (j));
    c.same (name + " size", m.size(), j.size());
    c.same (name + " disabled", m.isDisabled(), j.isDisabled());
    c.same (name + " description", text (m.getDescription()), text (j.getDescription()));
    c.same (name + " speakers", text (m.getSpeakerArrangementAsString()), text (j.getSpeakerArrangementAsString()));
    c.same (name + " discrete", m.isDiscreteLayout(), j.isDiscreteLayout());
    c.same (name + " ambisonic order", m.getAmbisonicOrder(), j.getAmbisonicOrder());
    c.same (name + " wave mask", m.getWaveChannelMask(), j.getWaveChannelMask());
    for (int i = -1; i <= j.size() + 1; ++i)
        c.same (name + " type of " + std::to_string (i), (int) m.getTypeOfChannel (i), (int) j.getTypeOfChannel (i));
    for (int t = 0; t < 140; ++t)
        c.same (name + " index of " + std::to_string (t), m.getChannelIndexForType ((ChannelSet::ChannelType) t),
                j.getChannelIndexForType ((AudioChannelSet::ChannelType) t));
    const auto back = text (j.getSpeakerArrangementAsString());
    c.same (name + " from its speakers", typesOf (ChannelSet::fromAbbreviatedString (back)), typesOf (AudioChannelSet::fromAbbreviatedString (back)));
}

std::vector<std::pair<std::string, std::pair<ChannelSet, AudioChannelSet>>> named()
{
    using M = ChannelSet;
    using J = AudioChannelSet;
    return {
        { "disabled", { M::disabled(), J::disabled() } }, { "mono", { M::mono(), J::mono() } }, { "stereo", { M::stereo(), J::stereo() } },
        { "LCR", { M::createLCR(), J::createLCR() } }, { "LRS", { M::createLRS(), J::createLRS() } }, { "LCRS", { M::createLCRS(), J::createLCRS() } },
        { "5.0", { M::create5point0(), J::create5point0() } }, { "5.1", { M::create5point1(), J::create5point1() } },
        { "6.0", { M::create6point0(), J::create6point0() } }, { "6.1", { M::create6point1(), J::create6point1() } },
        { "6.0 music", { M::create6point0Music(), J::create6point0Music() } }, { "6.1 music", { M::create6point1Music(), J::create6point1Music() } },
        { "7.0", { M::create7point0(), J::create7point0() } }, { "7.0 SDDS", { M::create7point0SDDS(), J::create7point0SDDS() } },
        { "7.1", { M::create7point1(), J::create7point1() } }, { "7.1 SDDS", { M::create7point1SDDS(), J::create7point1SDDS() } },
        { "5.0.2", { M::create5point0point2(), J::create5point0point2() } }, { "5.1.2", { M::create5point1point2(), J::create5point1point2() } },
        { "5.0.4", { M::create5point0point4(), J::create5point0point4() } }, { "5.1.4", { M::create5point1point4(), J::create5point1point4() } },
        { "7.0.2", { M::create7point0point2(), J::create7point0point2() } }, { "7.1.2", { M::create7point1point2(), J::create7point1point2() } },
        { "7.0.4", { M::create7point0point4(), J::create7point0point4() } }, { "7.1.4", { M::create7point1point4(), J::create7point1point4() } },
        { "7.0.6", { M::create7point0point6(), J::create7point0point6() } }, { "7.1.6", { M::create7point1point6(), J::create7point1point6() } },
        { "9.0.4", { M::create9point0point4(), J::create9point0point4() } }, { "9.1.4", { M::create9point1point4(), J::create9point1point4() } },
        { "9.0.6", { M::create9point0point6(), J::create9point0point6() } }, { "9.1.6", { M::create9point1point6(), J::create9point1point6() } },
        { "9.0.4 ITU", { M::create9point0point4ITU(), J::create9point0point4ITU() } }, { "9.1.4 ITU", { M::create9point1point4ITU(), J::create9point1point4ITU() } },
        { "9.0.6 ITU", { M::create9point0point6ITU(), J::create9point0point6ITU() } }, { "9.1.6 ITU", { M::create9point1point6ITU(), J::create9point1point6ITU() } },
        { "quad", { M::quadraphonic(), J::quadraphonic() } }, { "pentagonal", { M::pentagonal(), J::pentagonal() } },
        { "hexagonal", { M::hexagonal(), J::hexagonal() } }, { "octagonal", { M::octagonal(), J::octagonal() } },
    };
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 5c): Kalibre's own channel set gives JUCE's answers: every speaker's name and abbreviation, every named set, every count, abbreviations good and bad, wave masks")
{
    Compare c;
    // Every speaker's names, and back from its abbreviation.
    for (int t = 0; t < 1100; ++t)
    {
        const auto mt = (ChannelSet::ChannelType) t;
        const auto jt = (AudioChannelSet::ChannelType) t;
        const auto n = std::to_string (t);
        c.same ("name of " + n, text (ChannelSet::getChannelTypeName (mt)), text (AudioChannelSet::getChannelTypeName (jt)));
        const auto abbr = text (AudioChannelSet::getAbbreviatedChannelTypeName (jt));
        c.same ("abbreviation of " + n, text (ChannelSet::getAbbreviatedChannelTypeName (mt)), abbr);
        c.same ("type of \"" + abbr + "\"", (int) ChannelSet::getChannelTypeFromAbbreviation (abbr), (int) AudioChannelSet::getChannelTypeFromAbbreviation (abbr));
    }
    for (const char* abbr : { "", " ", "W", "X", "Y", "Z", "Pl", "Pr", "l", "lfe", "LFE", "0", "-1", "1", "12x", "007", "ACN", "ACN64", "acn1", "Tsl ", "\"L\"" })
        c.same (std::string ("type of \"") + abbr + "\"", (int) ChannelSet::getChannelTypeFromAbbreviation (abbr), (int) AudioChannelSet::getChannelTypeFromAbbreviation (abbr));

    // The named sets, every function of each, and every pair's order.
    const auto sets = named();
    for (auto& [name, both] : sets) compareSets (c, name, both.first, both.second);
    for (auto& a : sets)
        for (auto& b : sets)
            c.same (a.first + " < " + b.first, a.second.first < b.second.first, a.second.second < b.second.second);

    // By count: well past JUCE's named ones, and ambisonic to the seventh order.
    for (int n = 0; n <= 70; ++n)
    {
        const auto k = std::to_string (n);
        compareSets (c, "canonical " + k, ChannelSet::canonicalChannelSet (n), AudioChannelSet::canonicalChannelSet (n));
        compareSets (c, "named " + k, ChannelSet::namedChannelSet (n), AudioChannelSet::namedChannelSet (n));
        compareSets (c, "discrete " + k, ChannelSet::discreteChannels (n), AudioChannelSet::discreteChannels (n));
        const auto mine = ChannelSet::channelSetsWithNumberOfChannels (n);
        const auto theirs = AudioChannelSet::channelSetsWithNumberOfChannels (n);
        c.same ("sets of " + k, (long long) mine.size(), theirs.size());
        for (size_t i = 0; i < mine.size() && (int) i < theirs.size(); ++i)
            c.same ("set " + std::to_string (i) + " of " + k, typesOf (mine[i]), typesOf (theirs[(int) i]));
        c.same ("ambisonic order for " + k, ChannelSet::getAmbisonicOrderForNumChannels (n), AudioChannelSet::getAmbisonicOrderForNumChannels (n));
        c.same ("ambisonic order to 3 for " + k, ChannelSet::getAmbisonicOrderForNumChannels (n, 3), AudioChannelSet::getAmbisonicOrderForNumChannels (n, 3));
    }
    for (int order = 0; order <= 7; ++order) compareSets (c, "ambisonic " + std::to_string (order), ChannelSet::ambisonic (order), AudioChannelSet::ambisonic (order));
    compareSets (c, "ambisonic", ChannelSet::ambisonic(), AudioChannelSet::ambisonic());

    // Sets from text: their own speakers, spaces of every kind, quotes, numbers, repeats.
    for (const char* s : { "", "L R", "L  R  C", " L R ", "L\tR\nC\rLfe", "\"L R\" C", "L \"R C", "R L", "L L R", "1 2 3", "3 1", "W X Y Z",
                           "ACN0 ACN4 ACN63", "Pl Pr Bfl", "L R C Lfe Ls Rs Lc Rc Cs Lrs Rrs Tm Tfl Tfc Tfr Trl Trc Trr Wl Wr Lfe2 Lss Rss Tsl Tsr", "nonsense 2" })
        compareSets (c, std::string ("from \"") + s + "\"", ChannelSet::fromAbbreviatedString (s), AudioChannelSet::fromAbbreviatedString (s));

    // Wave masks: the usual, all of them, and more bits than a wave file has.
    for (std::int32_t mask : { 0, 1, 2, 3, 4, 0x3f, 0x60f, 0x3ffff, 0x7ffff, -1, (std::int32_t) 0x80000003 })
        compareSets (c, "wave mask " + std::to_string (mask), ChannelSet::fromWaveChannelMask (mask), AudioChannelSet::fromWaveChannelMask (mask));

    // Sets built and cut by chance: added, taken out, intersected.
    std::mt19937 rnd (11);
    for (int round = 0; round < 300; ++round)
    {
        ChannelSet m, other;
        AudioChannelSet j, jOther;
        juce::Array<AudioChannelSet::ChannelType> list;
        std::vector<ChannelSet::ChannelType> mineList;
        for (int k = 0; k < 12; ++k)
        {
            const int t = (int) (rnd() % 3 == 0 ? 128 + rnd() % 40 : 1 + rnd() % 99);
            if (rnd() % 4 == 0) { m.removeChannel ((ChannelSet::ChannelType) t); j.removeChannel ((AudioChannelSet::ChannelType) t); }
            else { m.addChannel ((ChannelSet::ChannelType) t); j.addChannel ((AudioChannelSet::ChannelType) t); }
            const int u = 1 + (int) (rnd() % 140);
            other.addChannel ((ChannelSet::ChannelType) u);
            jOther.addChannel ((AudioChannelSet::ChannelType) u);
            if (! list.contains ((AudioChannelSet::ChannelType) u)) { list.add ((AudioChannelSet::ChannelType) u); mineList.push_back ((ChannelSet::ChannelType) u); }
        }
        const auto r = std::to_string (round);
        compareSets (c, "by chance " + r, m, j);
        c.same ("by chance " + r + " == the other", m == other, j == jOther);
        c.same ("by chance " + r + " < the other", m < other, j < jOther);
        c.same ("by chance " + r + " from its list", typesOf (ChannelSet::channelSetWithChannels (mineList)), typesOf (AudioChannelSet::channelSetWithChannels (list)));
        m.intersect (other);
        j.intersect (jOther);
        compareSets (c, "by chance " + r + " intersected", m, j);
    }
    std::printf ("  %d differences\n", c.differences);
    CHECK_EQ (c.differences, 0);
}

#if KF_MAC
TEST ("stage 6 (0199, layer 7, piece 5c): Kalibre's own Mac speaker layouts give JUCE's answers: every tag JUCE knows and more, layouts by bitmap, by channel and in order, and each set's tag")
{
    namespace ca = kf::audio::coreaudio;
    Compare c;
    std::vector<AudioChannelLayoutTag> tags;
    for (auto t : juce::CoreAudioLayouts::getKnownCoreAudioTags()) tags.push_back (t);
    const auto mine = ca::knownTags();
    c.same ("known tags", (long long) mine.size(), (long long) tags.size());
    for (size_t i = 0; i < mine.size() && i < tags.size(); ++i) c.same ("known tag " + std::to_string (i), mine[i], tags[i]);
    // Tags JUCE hasn't in its table: numbered, ambisonic of every count, unknown kinds.
    for (unsigned n : { 0u, 1u, 2u, 3u, 4u, 9u, 16u, 17u, 25u, 36u, 49u, 64u, 65u })
    {
        tags.push_back (kAudioChannelLayoutTag_DiscreteInOrder | n);
        tags.push_back (ca::hoaSN3D | n);
        tags.push_back (kAudioChannelLayoutTag_HOA_ACN_N3D | n);
        tags.push_back ((200u << 16) | n);
    }
    for (auto tag : tags)
    {
        const auto t = std::to_string (tag);
        if ((tag & 0xffff0000) != kAudioChannelLayoutTag_DiscreteInOrder)   // JUCE asks for the whole layout for those
        {
            const auto m = ca::fromCoreAudio (tag);
            const auto j = juce::CoreAudioLayouts::fromCoreAudio (tag);
            compareSets (c, "tag " + t, m, j);
            std::string ms, js;
            for (auto s : ca::speakersOf (tag)) ms += std::to_string ((int) s) + ",";
            for (auto s : juce::CoreAudioLayouts::getSpeakerLayoutForCoreAudioTag (tag)) js += std::to_string ((int) s) + ",";
            c.same ("speakers of tag " + t, ms, js);
        }
        AudioChannelLayout l {};
        l.mChannelLayoutTag = tag;
        compareSets (c, "layout " + t, ca::fromCoreAudio (l), juce::CoreAudioLayouts::fromCoreAudio (l));
    }
    // By bitmap.
    for (UInt32 bitmap : { 0u, 1u, 3u, 7u, 0x3fu, 0x3ffffu, 0xffffffffu })
    {
        AudioChannelLayout l {};
        l.mChannelLayoutTag = kAudioChannelLayoutTag_UseChannelBitmap;
        l.mChannelBitmap = bitmap;
        compareSets (c, "bitmap " + std::to_string (bitmap), ca::fromCoreAudio (l), juce::CoreAudioLayouts::fromCoreAudio (l));
    }
    // By each channel's label: Apple's labels, some JUCE has no speaker for, repeats, numbered ones.
    const AudioChannelLabel labels[] = { kAudioChannelLabel_Left, kAudioChannelLabel_Right, kAudioChannelLabel_Center, kAudioChannelLabel_Mono,
                                         kAudioChannelLabel_HeadphonesLeft, kAudioChannelLabel_LFEScreen, kAudioChannelLabel_LeftSurround,
                                         kAudioChannelLabel_RightSurround, kAudioChannelLabel_LeftCenter, kAudioChannelLabel_RightCenter,
                                         kAudioChannelLabel_CenterSurround, kAudioChannelLabel_LeftSurroundDirect, kAudioChannelLabel_RightSurroundDirect,
                                         kAudioChannelLabel_TopCenterSurround, kAudioChannelLabel_VerticalHeightLeft, kAudioChannelLabel_VerticalHeightRight,
                                         kAudioChannelLabel_VerticalHeightCenter, kAudioChannelLabel_TopBackLeft, kAudioChannelLabel_RearSurroundLeft,
                                         kAudioChannelLabel_TopBackRight, kAudioChannelLabel_RearSurroundRight, kAudioChannelLabel_TopBackCenter,
                                         kAudioChannelLabel_LFE2, kAudioChannelLabel_LeftWide, kAudioChannelLabel_RightWide, kAudioChannelLabel_Ambisonic_W,
                                         kAudioChannelLabel_Ambisonic_X, kAudioChannelLabel_Ambisonic_Y, kAudioChannelLabel_Ambisonic_Z,
                                         kAudioChannelLabel_Unknown, kAudioChannelLabel_Unused, kAudioChannelLabel_LeftTotal, kAudioChannelLabel_Discrete_0,
                                         kAudioChannelLabel_Discrete_0 + 5, kAudioChannelLabel_Discrete_65535 };
    std::mt19937 rnd (5);
    for (int round = 0; round < 200; ++round)
    {
        const int count = 1 + (int) (rnd() % 10);
        std::vector<char> memory (offsetof (AudioChannelLayout, mChannelDescriptions) + sizeof (AudioChannelDescription) * (size_t) count, 0);
        auto* l = reinterpret_cast<AudioChannelLayout*> (memory.data());
        l->mChannelLayoutTag = kAudioChannelLayoutTag_UseChannelDescriptions;
        l->mNumberChannelDescriptions = (UInt32) count;
        for (int i = 0; i < count; ++i) l->mChannelDescriptions[i].mChannelLabel = labels[rnd() % std::size (labels)];
        compareSets (c, "described " + std::to_string (round), ca::fromCoreAudio (*l), juce::CoreAudioLayouts::fromCoreAudio (*l));
    }
    // Each set's tag: the named ones, every count, ambisonic.
    std::vector<std::pair<ChannelSet, AudioChannelSet>> sets;
    for (auto& [name, both] : named()) sets.push_back (both);
    for (int n = 0; n <= 40; ++n) sets.push_back ({ ChannelSet::discreteChannels (n), AudioChannelSet::discreteChannels (n) });
    for (int n = 0; n <= 16; ++n)
        for (size_t i = 0; i < ChannelSet::channelSetsWithNumberOfChannels (n).size(); ++i)
            sets.push_back ({ ChannelSet::channelSetsWithNumberOfChannels (n)[i], AudioChannelSet::channelSetsWithNumberOfChannels (n)[(int) i] });
    for (auto& [m, j] : sets) c.same ("tag for " + typesOf (j), ca::toCoreAudio (m), juce::CoreAudioLayouts::toCoreAudio (j));
    std::printf ("  %d differences\n", c.differences);
    CHECK_EQ (c.differences, 0);
}
#endif
