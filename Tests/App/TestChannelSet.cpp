// kf::audio::ChannelSet and its Mac speaker layouts (0199 layer 7, piece 5c, step 5, part 4b)
// against JUCE's AudioChannelSet and CoreAudioLayouts: every answer the same, for every speaker,
// every named set, counts to well past JUCE's named ones, abbreviations good and bad, wave masks
// and, on the Mac, every layout tag JUCE knows. Since piece 8 one scene runs on either (the two
// have the same calls), and JUCE's answers are kept (Tests/App/References/channels/), asked
// live only while JUCE is here.
#include "Check.h"
#include "BuiltFor.h"
#include "ChannelSet.h"
#include "ChannelSetCoreAudio.h"
#include "References.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_audio_basics/juce_audio_basics.h>
 #if KF_MAC
  #include <juce_audio_basics/native/juce_CoreAudioLayouts_mac.h>
 #endif
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using kf::audio::ChannelSet;

namespace
{
namespace refs = kal::testing::references;

// What a scene said: a line a case, its answers each "what=answer".
struct Log
{
    std::vector<std::string> lines;
    std::string line;
    void say (const std::string& what, const std::string& answer) { line += what + "=" + answer + "\x1f"; }
    void say (const std::string& what, long long answer) { say (what, std::to_string (answer)); }
    void next() { lines.push_back (line); line.clear(); }
};

std::string text (const kf::String& s) { return s.toStdString(); }
#if KALIBRE_TESTS_ASK_JUCE
std::string text (const juce::String& s) { return s.toStdString(); }
#endif

template <typename Set>
std::string typesOf (const Set& s)
{
    std::string out;
    for (auto t : s.getChannelTypes()) out += std::to_string ((int) t) + ",";
    return out;
}

// A set made from a list of speakers, each side's list.
ChannelSet withChannels (const ChannelSet*, const std::vector<int>& types)
{
    std::vector<ChannelSet::ChannelType> l;
    for (int t : types) l.push_back ((ChannelSet::ChannelType) t);
    return ChannelSet::channelSetWithChannels (l);
}
#if KALIBRE_TESTS_ASK_JUCE
juce::AudioChannelSet withChannels (const juce::AudioChannelSet*, const std::vector<int>& types)
{
    juce::Array<juce::AudioChannelSet::ChannelType> l;
    for (int t : types) l.add ((juce::AudioChannelSet::ChannelType) t);
    return juce::AudioChannelSet::channelSetWithChannels (l);
}
#endif

// Every function of one set.
template <typename Set>
void describe (Log& log, const std::string& name, const Set& s)
{
    using Type = typename Set::ChannelType;
    log.say (name + " types", typesOf (s));
    log.say (name + " size", s.size());
    log.say (name + " disabled", s.isDisabled());
    log.say (name + " description", text (s.getDescription()));
    log.say (name + " speakers", text (s.getSpeakerArrangementAsString()));
    log.say (name + " discrete", s.isDiscreteLayout());
    log.say (name + " ambisonic order", s.getAmbisonicOrder());
    log.say (name + " wave mask", s.getWaveChannelMask());
    for (int i = -1; i <= s.size() + 1; ++i) log.say (name + " type of " + std::to_string (i), (int) s.getTypeOfChannel (i));
    for (int t = 0; t < 140; ++t) log.say (name + " index of " + std::to_string (t), s.getChannelIndexForType ((Type) t));
    const auto back = text (s.getSpeakerArrangementAsString());
    log.say (name + " from its speakers", typesOf (Set::fromAbbreviatedString (back)));
    log.next();
}

template <typename Set>
std::vector<std::pair<std::string, Set>> named()
{
    using S = Set;
    return {
        { "disabled", S::disabled() }, { "mono", S::mono() }, { "stereo", S::stereo() },
        { "LCR", S::createLCR() }, { "LRS", S::createLRS() }, { "LCRS", S::createLCRS() },
        { "5.0", S::create5point0() }, { "5.1", S::create5point1() },
        { "6.0", S::create6point0() }, { "6.1", S::create6point1() },
        { "6.0 music", S::create6point0Music() }, { "6.1 music", S::create6point1Music() },
        { "7.0", S::create7point0() }, { "7.0 SDDS", S::create7point0SDDS() },
        { "7.1", S::create7point1() }, { "7.1 SDDS", S::create7point1SDDS() },
        { "5.0.2", S::create5point0point2() }, { "5.1.2", S::create5point1point2() },
        { "5.0.4", S::create5point0point4() }, { "5.1.4", S::create5point1point4() },
        { "7.0.2", S::create7point0point2() }, { "7.1.2", S::create7point1point2() },
        { "7.0.4", S::create7point0point4() }, { "7.1.4", S::create7point1point4() },
        { "7.0.6", S::create7point0point6() }, { "7.1.6", S::create7point1point6() },
        { "9.0.4", S::create9point0point4() }, { "9.1.4", S::create9point1point4() },
        { "9.0.6", S::create9point0point6() }, { "9.1.6", S::create9point1point6() },
        { "9.0.4 ITU", S::create9point0point4ITU() }, { "9.1.4 ITU", S::create9point1point4ITU() },
        { "9.0.6 ITU", S::create9point0point6ITU() }, { "9.1.6 ITU", S::create9point1point6ITU() },
        { "quad", S::quadraphonic() }, { "pentagonal", S::pentagonal() },
        { "hexagonal", S::hexagonal() }, { "octagonal", S::octagonal() },
    };
}

template <typename Set>
std::vector<std::string> sets()
{
    using Type = typename Set::ChannelType;
    Log log;
    // Every speaker's names, and back from its abbreviation.
    for (int t = 0; t < 1100; ++t)
    {
        const auto n = std::to_string (t);
        log.say ("name of " + n, text (Set::getChannelTypeName ((Type) t)));
        const auto abbr = text (Set::getAbbreviatedChannelTypeName ((Type) t));
        log.say ("abbreviation of " + n, abbr);
        log.say ("type of \"" + abbr + "\"", (int) Set::getChannelTypeFromAbbreviation (abbr));
        log.next();
    }
    for (const char* abbr : { "", " ", "W", "X", "Y", "Z", "Pl", "Pr", "l", "lfe", "LFE", "0", "-1", "1", "12x", "007", "ACN", "ACN64", "acn1", "Tsl ", "\"L\"" })
        log.say (std::string ("type of \"") + abbr + "\"", (int) Set::getChannelTypeFromAbbreviation (abbr));
    log.next();

    // The named sets, every function of each, and every pair's order.
    const auto all = named<Set>();
    for (auto& [name, s] : all) describe (log, name, s);
    for (auto& a : all)
    {
        for (auto& b : all) log.say (a.first + " < " + b.first, a.second < b.second);
        log.next();
    }

    // By count: well past JUCE's named ones, and ambisonic to the seventh order.
    for (int n = 0; n <= 70; ++n)
    {
        const auto k = std::to_string (n);
        describe (log, "canonical " + k, Set::canonicalChannelSet (n));
        describe (log, "named " + k, Set::namedChannelSet (n));
        describe (log, "discrete " + k, Set::discreteChannels (n));
        const auto ofCount = Set::channelSetsWithNumberOfChannels (n);
        log.say ("sets of " + k, (long long) ofCount.size());
        for (int i = 0; i < (int) ofCount.size(); ++i) log.say ("set " + std::to_string (i) + " of " + k, typesOf (ofCount[(size_t) i]));
        log.say ("ambisonic order for " + k, Set::getAmbisonicOrderForNumChannels (n));
        log.say ("ambisonic order to 3 for " + k, Set::getAmbisonicOrderForNumChannels (n, 3));
        log.next();
    }
    for (int order = 0; order <= 7; ++order) describe (log, "ambisonic " + std::to_string (order), Set::ambisonic (order));
    describe (log, "ambisonic", Set::ambisonic());

    // Sets from text: their own speakers, spaces of every kind, quotes, numbers, repeats.
    for (const char* s : { "", "L R", "L  R  C", " L R ", "L\tR\nC\rLfe", "\"L R\" C", "L \"R C", "R L", "L L R", "1 2 3", "3 1", "W X Y Z",
                           "ACN0 ACN4 ACN63", "Pl Pr Bfl", "L R C Lfe Ls Rs Lc Rc Cs Lrs Rrs Tm Tfl Tfc Tfr Trl Trc Trr Wl Wr Lfe2 Lss Rss Tsl Tsr", "nonsense 2" })
        describe (log, std::string ("from \"") + s + "\"", Set::fromAbbreviatedString (s));

    // Wave masks: the usual, all of them, and more bits than a wave file has.
    for (std::int32_t mask : { 0, 1, 2, 3, 4, 0x3f, 0x60f, 0x3ffff, 0x7ffff, -1, (std::int32_t) 0x80000003 })
        describe (log, "wave mask " + std::to_string (mask), Set::fromWaveChannelMask (mask));

    // Sets built and cut by chance: added, taken out, intersected.
    std::mt19937 rnd (11);
    for (int round = 0; round < 300; ++round)
    {
        Set s, other;
        std::vector<int> list;
        for (int k = 0; k < 12; ++k)
        {
            const int t = (int) (rnd() % 3 == 0 ? 128 + rnd() % 40 : 1 + rnd() % 99);
            if (rnd() % 4 == 0) s.removeChannel ((Type) t);
            else s.addChannel ((Type) t);
            const int u = 1 + (int) (rnd() % 140);
            other.addChannel ((Type) u);
            if (std::find (list.begin(), list.end(), u) == list.end()) list.push_back (u);
        }
        const auto r = std::to_string (round);
        describe (log, "by chance " + r, s);
        log.say ("by chance " + r + " == the other", s == other);
        log.say ("by chance " + r + " < the other", s < other);
        log.say ("by chance " + r + " from its list", typesOf (withChannels ((const Set*) nullptr, list)));
        log.next();
        s.intersect (other);
        describe (log, "by chance " + r + " intersected", s);
    }
    return log.lines;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 5c): Kalibre's own channel set gives JUCE's answers: every speaker's name and abbreviation, every named set, every count, abbreviations good and bad, wave masks")
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("channels/sets.txt", sets<juce::AudioChannelSet>());
   #endif
    const auto ours = sets<ChannelSet>();
    const int apart = refs::differingLines ("channels/sets.txt", ours);
    std::printf ("  %d cases, %d differences\n", (int) ours.size(), apart);
    CHECK_EQ (apart, 0);
}

#if KF_MAC
namespace
{
namespace ca = kf::audio::coreaudio;

// Each side's Mac layouts.
struct KfLayouts
{
    using Set = ChannelSet;
    static std::vector<AudioChannelLayoutTag> known() { return ca::knownTags(); }
    static Set fromTag (AudioChannelLayoutTag t) { return ca::fromCoreAudio (t); }
    static Set fromLayout (const AudioChannelLayout& l) { return ca::fromCoreAudio (l); }
    static std::string speakers (AudioChannelLayoutTag t)
    {
        std::string out;
        for (auto s : ca::speakersOf (t)) out += std::to_string ((int) s) + ",";
        return out;
    }
    static AudioChannelLayoutTag toTag (const Set& s) { return ca::toCoreAudio (s); }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceLayouts
{
    using Set = juce::AudioChannelSet;
    static std::vector<AudioChannelLayoutTag> known()
    {
        std::vector<AudioChannelLayoutTag> tags;
        for (auto t : juce::CoreAudioLayouts::getKnownCoreAudioTags()) tags.push_back (t);
        return tags;
    }
    static Set fromTag (AudioChannelLayoutTag t) { return juce::CoreAudioLayouts::fromCoreAudio (t); }
    static Set fromLayout (const AudioChannelLayout& l) { return juce::CoreAudioLayouts::fromCoreAudio (l); }
    static std::string speakers (AudioChannelLayoutTag t)
    {
        std::string out;
        for (auto s : juce::CoreAudioLayouts::getSpeakerLayoutForCoreAudioTag (t)) out += std::to_string ((int) s) + ",";
        return out;
    }
    static AudioChannelLayoutTag toTag (const Set& s) { return juce::CoreAudioLayouts::toCoreAudio (s); }
};
#endif

template <typename X>
std::vector<std::string> layouts()
{
    using Set = typename X::Set;
    Log log;
    auto tags = X::known();
    log.say ("known tags", (long long) tags.size());
    for (size_t i = 0; i < tags.size(); ++i) log.say ("known tag " + std::to_string (i), tags[i]);
    log.next();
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
            describe (log, "tag " + t, X::fromTag (tag));
            log.say ("speakers of tag " + t, X::speakers (tag));
            log.next();
        }
        AudioChannelLayout l {};
        l.mChannelLayoutTag = tag;
        describe (log, "layout " + t, X::fromLayout (l));
    }
    // By bitmap.
    for (UInt32 bitmap : { 0u, 1u, 3u, 7u, 0x3fu, 0x3ffffu, 0xffffffffu })
    {
        AudioChannelLayout l {};
        l.mChannelLayoutTag = kAudioChannelLayoutTag_UseChannelBitmap;
        l.mChannelBitmap = bitmap;
        describe (log, "bitmap " + std::to_string (bitmap), X::fromLayout (l));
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
        describe (log, "described " + std::to_string (round), X::fromLayout (*l));
    }
    // Each set's tag: the named ones, every count, ambisonic.
    std::vector<Set> all;
    for (auto& [name, s] : named<Set>()) all.push_back (s);
    for (int n = 0; n <= 40; ++n) all.push_back (Set::discreteChannels (n));
    for (int n = 0; n <= 16; ++n)
    {
        const auto ofCount = Set::channelSetsWithNumberOfChannels (n);
        for (int i = 0; i < (int) ofCount.size(); ++i) all.push_back (ofCount[(size_t) i]);
    }
    for (auto& s : all) log.say ("tag for " + typesOf (s), X::toTag (s));
    log.next();
    return log.lines;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 5c): Kalibre's own Mac speaker layouts give JUCE's answers: every tag JUCE knows and more, layouts by bitmap, by channel and in order, and each set's tag")
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("channels/mac-layouts.txt", layouts<JuceLayouts>());
   #endif
    const auto ours = layouts<KfLayouts>();
    const int apart = refs::differingLines ("channels/mac-layouts.txt", ours);
    std::printf ("  %d cases, %d differences\n", (int) ours.size(), apart);
    CHECK_EQ (apart, 0);
}
#endif
