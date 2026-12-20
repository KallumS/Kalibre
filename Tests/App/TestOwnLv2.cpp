// Kalibre's own LV2 hosting (stage 6, decision 0199 layer 4;
// docs/framework/lv2-host.md), held against JUCE's: Kalibre Test Plugin, built
// as an LV2 here and never installed, found and described both ways. JUCE's
// LV2 hosting is built on the Mac too, for these tests only.
//
// Since 0199 layer 7, piece 8, step d, JUCE's LV2 hosting's answers are kept, a file per
// system, in Tests/App/References/lv2/ (KeptSound.h: its sound as a fingerprint of its
// samples), and asked again while JUCE is here; Kalibre's hosting is held to them once
// JUCE has gone. What rests on this computer's own folders (the LV2s it has) isn't kept:
// JUCE is asked while it's here.
#include "Check.h"
#include "Messages.h"
#include "MidiBuffer.h"
#include "MidiMessage.h"
#include "MadeDevice.h"
#include "KeptSound.h"
#include "KeptUi.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Base64.h"
#include "Editors.h"
#include "Lv2Host.h"
#include "Lv2Ui.h"
#include "PluginApart.h"
#include "PluginManager.h"
#include "PluginPictures.h"
#include "PluginWindow.h"
#include "Plugin.h"
#include "Screens.h"
#include "XmlElement.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_audio_processors/juce_audio_processors.h>
#endif
#if KALIBRE_TESTS_ASK_JUCE && JUCE_PLUGINHOST_LV2
 #define KAL_ASK_JUCE_LV2 1
 #include "JuceEditorWindow.h"
 #include "OwnPlugins.h"
 #include "PicturesJuce.h"   // the plug-in pictures, with JUCE images
#else
 #define KAL_ASK_JUCE_LV2 0
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <tuple>
#include <type_traits>

#if defined (KALIBRE_TEST_LV2)
 #include <dlfcn.h>
extern "C"
{
 #include "lv2/atom/atom.h"
 #include "lv2/options/options.h"
 #include "lv2/parameters/parameters.h"
 #include "lv2/patch/patch.h"
 #include "lv2/ui/ui.h"
 #include "lv2/urid/urid.h"
}
#endif

#if defined (KALIBRE_TEST_LV2)
using namespace kal;
namespace refs = kal::testing::references;
namespace sound = kal::testing::keptSound;
namespace keptUi = kal::testing::keptUi;

namespace
{
// LV2_PATH as a test wants it while `run` runs; put back after.
template <typename Fn>
auto withLv2Path (const std::string& path, Fn&& run)
{
    const char* before = std::getenv ("LV2_PATH");
    const std::string kept = before != nullptr ? before : "";
    ::setenv ("LV2_PATH", path.c_str(), 1);
    auto result = run();
    if (before != nullptr) ::setenv ("LV2_PATH", kept.c_str(), 1); else ::unsetenv ("LV2_PATH");
    return result;
}

const kf::String bundle = kf::File (KALIBRE_TEST_LV2).getFullPathName();
const std::string folder = kf::File (KALIBRE_TEST_LV2).getParentDirectory().getFullPathName().toStdString();

// A description as its XML says it (its time read aside), the bundle's place on this
// computer as <bundle>, a line each.
std::vector<std::string> linesOf (const kf::String& xml)
{
    std::vector<std::string> out;
    for (auto& l : kf::fromLines (xml.replace (bundle, "<bundle>"))) if (l.trim().isNotEmpty()) out.push_back (l.toStdString());
    return out;
}
// The bundle's time in words, where a description gives it: it's when the test plug-in
// was built, so the kept lines mustn't hold it (each build's is its own).
std::vector<std::string> bundleTimeNamed (std::vector<std::string> lines)
{
    char hex[32];
    std::snprintf (hex, sizeof (hex), "fileTime=\"%llx\"", (unsigned long long) kf::File (KALIBRE_TEST_LV2).getLastModificationTime());
    for (auto& l : lines)
        if (const auto at = l.find (hex); at != std::string::npos) l.replace (at, std::strlen (hex), "fileTime=\"(the bundle's time)\"");
    return lines;
}
std::vector<std::string> xmlOf (kf::plugins::Description d)
{
    d.lastInfoUpdateTime = 0;
    return bundleTimeNamed (linesOf (d.createXml()->toString()));
}
#if KAL_ASK_JUCE_LV2
std::vector<std::string> xmlOf (juce::PluginDescription d)
{
    d.lastInfoUpdateTime = {};
    return bundleTimeNamed (linesOf (kf::String (d.createXml()->toString().toStdString())));
}
#endif
} // namespace

TEST ("own LV2 (0199, layer 4): Kalibre Test Plugin is found and described as JUCE's LV2 scan finds and describes it")
{
    // Found: its bundle, once for each plug-in in it, among every one in the usual places
    // (this computer's: JUCE's list asked while it's here).
    const auto mine = withLv2Path (folder, [] { return lv2::findFiles (*lv2::newWorld()); });
    CHECK (std::find (mine.begin(), mine.end(), bundle) != mine.end());
   #if KAL_ASK_JUCE_LV2
    const auto theirs = withLv2Path (folder, []
    {
        juce::LV2PluginFormat format;
        return format.searchPathsForPlugins (format.getDefaultLocationsToSearch(), true, false);
    });
    std::vector<kf::String> theirsOwn;
    for (auto& f : theirs) theirsOwn.push_back (kf::String (f.toStdString()));
    CHECK_EQ (mine, theirsOwn);
   #endif
    std::printf ("  %d found\n", (int) mine.size());

    CHECK (lv2::mightBe (bundle));
    CHECK (lv2::mightBe ("urn:kalibre:testplugin"));
    CHECK (lv2::mightBe ("https://example.com/plugin"));
    CHECK (! lv2::mightBe ("/usr/lib/thing.so"));

    // Described from its bundle and from its URI, every field as JUCE's (each in a world of its
    // own, as each JUCE format has its own).
    const auto world = withLv2Path (folder, [] { return lv2::newWorld(); });
    std::vector<std::string> ours, juces;
    for (const kf::String id : { bundle, kf::String ("urn:kalibre:testplugin") })
    {
        const auto own = withLv2Path (folder, [&] { return lv2::describe (*lv2::newWorld(), id); });
        CHECK_EQ ((int) own.size(), 1);
        ours.push_back ("described " + std::to_string (own.size()));
        for (auto& d : own) for (auto& l : xmlOf (d)) ours.push_back (l);
       #if KAL_ASK_JUCE_LV2
        juce::OwnedArray<juce::PluginDescription> found;
        withLv2Path (folder, [&]
        {
            juce::LV2PluginFormat format;
            format.findAllTypesForFile (found, juce::String (id.toStdString()));
            return 0;
        });
        juces.push_back ("described " + std::to_string (found.size()));
        for (auto* d : found) for (auto& l : xmlOf (*d)) juces.push_back (l);
       #endif
        if (! own.empty())
        {
            CHECK_EQ (own[0].fileOrIdentifier, kf::String ("urn:kalibre:testplugin"));
            CHECK_EQ (own[0].name, kf::String ("Kalibre Test Plugin"));
            CHECK_EQ (own[0].manufacturerName, kf::String ("Kalibre"));
            CHECK (lv2::stillExists (*world, own[0]));
            CHECK (lv2::needsRescanning (own[0]));
        }
    }
    CHECK_EQ (sound::apartFromJuce ("lv2/described", ours, juces), 0);
    kf::plugins::Description gone;
    gone.fileOrIdentifier = "urn:kalibre:nothing-here";
    CHECK (! lv2::stillExists (*world, gone));
    CHECK (lv2::describe (*world, "urn:kalibre:nothing-here").empty());
}

// JUCE's LV2 format reads lilv's world once, as it's made: a plug-in manager's (its format
// manager holds it) knows what was in LV2_PATH and the usual places then, and what it loads
// itself, nothing another manager loaded. Build 882's Linux scan test found the test bundle in
// a later manager's list (loaded by these tests, in Kalibre's one world), not in JUCE's.
// (What's in the usual places is this computer's own: JUCE's list asked while it's here.)
TEST ("own LV2 (0199, layer 4): each plug-in manager has its own LV2 world, as JUCE's: what another loaded isn't in its list, and LV2_PATH is read when it's made")
{
    const auto empty = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("Kalibre no LV2s");
    empty.createDirectory();
    const auto nothing = empty.getFullPathName().toStdString();
    const auto has = [] (const std::vector<kf::String>& v) { return std::find (v.begin(), v.end(), bundle) != v.end(); };
   #if KAL_ASK_JUCE_LV2
    const auto juces = []
    {
        juce::LV2PluginFormat format;
        std::vector<kf::String> out;
        for (auto& f : format.searchPathsForPlugins (format.getDefaultLocationsToSearch(), true, false)) out.push_back (kf::String (f.toStdString()));
        return out;
    };
   #endif
    const auto mine = [] { return lv2::findFiles (*lv2::newWorld()); };
   #if KF_LINUX
    // A new plug-in manager's list, as a scan would look at it (LV2 listed on Linux only).
    const auto managers = []
    {
        const auto listFolder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("Kalibre LV2 worlds");
        listFolder.deleteRecursively();
        std::vector<kf::String> out;
        {
            PluginManager pm (listFolder);
            for (auto& i : pm.wouldScan())
                if (i.format == "LV2") out.push_back (i.file);
        }
        listFolder.deleteRecursively();
        return out;
    };
   #endif
    // The test bundle loaded by one (kept, as an open manager keeps its), as the scan's helper
    // describes it; then each made after.
    const auto earlier = withLv2Path (folder, []
    {
        auto w = lv2::newWorld();
        CHECK_EQ ((int) lv2::describe (*w, bundle).size(), 1);
        return w;
    });
    for (const auto& [path, there] : { std::pair (nothing, false), std::pair (folder, true), std::pair (nothing, false) })
    {
        const auto own = withLv2Path (path, mine);
        std::printf ("  LV2_PATH %s: %d found by Kalibre's; the test plug-in %s\n", path == folder ? "the test plug-in's" : "empty",
                     (int) own.size(), has (own) ? "found" : "not found");
        CHECK_EQ (has (own), there);
       #if KAL_ASK_JUCE_LV2
        const auto theirs = withLv2Path (path, juces);
        std::printf ("    %d found by JUCE's\n", (int) theirs.size());
        CHECK (own == theirs);
       #endif
       #if KF_LINUX
        const auto listed = withLv2Path (path, managers);
        std::printf ("    a new plug-in manager would look at %d, the test plug-in %s\n", (int) listed.size(), has (listed) ? "among them" : "not");
        CHECK (listed == own);
       #endif
    }
    empty.deleteRecursively();
}
//==============================================================================
// Opened and played (0199, layer 4): the test plug-in by Kalibre's own LV2 hosting and
// by JUCE's, one turned upside down and added to the other, must leave exact silence;
// its MIDI out, parameters, latency, programs and states must be the same too.
namespace
{
constexpr double rate = 48000;
constexpr int block = 256;

kf::plugins::Description described()
{
    const auto all = withLv2Path (folder, [] { return lv2::describe (*lv2::newWorld(), bundle); });
    return all.empty() ? kf::plugins::Description {} : all[0];
}

#if KAL_ASK_JUCE_LV2
std::unique_ptr<juce::AudioPluginInstance> byJuce (const kf::plugins::Description& d = described())
{
    return withLv2Path (folder, [&]
    {
        juce::LV2PluginFormat format;
        juce::String error;
        auto p = format.createInstanceFromDescription (toJuce (d), rate, block, error);
        if (p == nullptr) std::printf ("    JUCE couldn't make it: %s\n", error.toRawUTF8());
        return p;
    });
}
#endif

// In a world of its own made with the test plug-in's folder in LV2_PATH, as JUCE's format above.
testing::Made byKalibre (const kf::plugins::Description& d = described())
{
    kf::String error;
    testing::Made p = lv2::create (withLv2Path (folder, [] { return lv2::newWorld(); }), d, rate, block, error);
    if (p == nullptr) std::printf ("    Kalibre couldn't make it: %s\n", error.toStdString().c_str());
    return p;
}

// A parameter by its name: an LV2 lists them in an order of its own (the bypass, then by URI).
template <typename P>
auto* named (P& p, const char* name)
{
    for (auto* q : p.getParameters())
        if (q->getName (64) == name) return q;
    return decltype (p.getParameters()[0]) (nullptr);
}

// A program by its name: JUCE's LV2 hosting numbers them by where lilv put each in memory,
// so not the same from one opening to the next (even JUCE's own); Kalibre's in order of
// their URIs.
template <typename P>
void chooseProgram (P& p, const char* name)
{
    for (int i = 0; i < p.getNumPrograms(); ++i)
        if (p.getProgramName (i) == name) { p.setCurrentProgram (i); return; }
    CHECK (false);
}

// Either side's buffers, messages and play head: Kalibre's device, or JUCE's hosting's plug-in.
template <typename P> struct Side
{
    using Audio = kf::audio::Buffer<float>;
    using Midi = kf::midi::Buffer;
    using Message = kf::midi::Message;
    // A play head moving on by each block, as a song's does.
    struct Head : kf::audio::PlayHead
    {
        std::int64_t sample = 0;
        std::optional<kf::audio::Position> getPosition() const override
        {
            kf::audio::Position p;
            p.playing = true;
            p.bpm = 120.0;
            p.samples = sample;
            p.seconds = (double) sample / rate;
            p.ppq = (double) sample / rate * 2.0;
            p.barStartPpq = std::floor ((double) sample / rate * 2.0 / 4.0) * 4.0;
            p.barCount = (std::int64_t) std::floor ((double) sample / rate * 2.0 / 4.0);
            p.metre = kf::audio::Position::Metre { 4, 4 };
            return p;
        }
    };
    static Message messageOf (const kf::midi::Event& e) { return Message (e.data, e.numBytes); }
};
#if KAL_ASK_JUCE_LV2
template <> struct Side<juce::AudioPluginInstance>
{
    using Audio = juce::AudioBuffer<float>;
    using Midi = juce::MidiBuffer;
    using Message = juce::MidiMessage;
    struct Head : juce::AudioPlayHead
    {
        juce::int64 sample = 0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setIsPlaying (true);
            p.setBpm (120.0);
            p.setTimeInSamples (sample);
            p.setTimeInSeconds ((double) sample / rate);
            p.setPpqPosition ((double) sample / rate * 2.0);
            p.setPpqPositionOfLastBarStart (std::floor ((double) sample / rate * 2.0 / 4.0) * 4.0);
            p.setBarCount ((juce::int64) std::floor ((double) sample / rate * 2.0 / 4.0));
            p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return p;
        }
    };
    static juce::MidiMessage messageOf (const juce::MidiMessageMetadata& m) { return m.getMessage(); }
};
#endif

template <typename P> constexpr bool isOurs = std::is_same_v<std::decay_t<P>, DeviceInstance>;

// A bus switched on as stereo: its sidechain (an input) or its second output.
template <typename P>
void setLayout (P& p, bool input, int index)
{
    auto l = p.getBusesLayout();
    if constexpr (isOurs<P>)
    {
        auto& buses = input ? l.inputs : l.outputs;
        if ((int) buses.size() > index) buses[(size_t) index] = 2;
    }
   #if KAL_ASK_JUCE_LV2
    else
    {
        auto& buses = input ? l.inputBuses : l.outputBuses;
        if (buses.size() > index) buses.getReference (index) = juce::AudioChannelSet::stereo();
    }
   #endif
    CHECK (p.setBusesLayout (l));
}

struct Played
{
    std::string sound;
    float loudest = 0;
    int channels = 0;
    std::vector<std::tuple<int, int, int, int>> midi;   // block, sample, note, velocity (0: off)
    std::vector<std::string> lines() const
    {
        std::vector<std::string> out { sound };
        for (auto& [k, s, n, v] : midi) out.push_back ("midi " + std::to_string (k) + " " + std::to_string (s) + " " + std::to_string (n) + " " + std::to_string (v));
        return out;
    }
};

struct NoSetUp { template <typename P> void operator() (P&) const {} };
struct NothingDuring { template <typename P> void operator() (P&, int) const {} };

// A second of it: a quiet sine in, chords, its knobs moved now and then, a controller
// message among the notes, the song moving on (as the VST3 tests play it). `during`: something
// done to it while it plays, before block k.
template <typename P, typename SetUp = NoSetUp, typename During = NothingDuring>
Played play (P& p, SetUp&& setUp = {}, During&& during = {}, int blocks = (int) (rate / block))
{
    using S = Side<std::decay_t<P>>;
    setUp (p);
    p.prepareToPlay (rate, block);
    typename S::Head head;
    p.setPlayHead (&head);
    const int channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    typename S::Audio all (channels, blocks * block), b (channels, block);
    Played out;
    out.channels = channels;
    auto* gain = named (p, "Gain");
    auto* mode = named (p, "Mode");
    auto* invert = named (p, "Invert");
    CHECK (gain != nullptr && mode != nullptr && invert != nullptr);
    for (int k = 0; k < blocks; ++k)
    {
        b.clear();
        for (int ch = 0; ch < std::min (2, channels); ++ch)
            for (int i = 0; i < block; ++i) b.setSample (ch, i, 0.25f * (float) std::sin ((k * block + i) * 0.01 * (ch + 1)));
        for (int ch = 2; ch < p.getTotalNumInputChannels(); ++ch)   // the sidechain: left and right not the same
            for (int i = 0; i < block; ++i) b.setSample (ch, i, 0.125f * (float) std::cos ((k * block + i) * 0.003 * (ch - 1)));
        typename S::Midi midi;
        using M = typename S::Message;
        if (k % 30 == 0) for (int n : { 60, 64, 67 }) midi.addEvent (M::noteOn (1, n + k / 30, (std::uint8_t) (90 + k % 7)), 13 + n % 5);
        if (k % 30 == 20) for (int n : { 60, 64, 67 }) midi.addEvent (M::noteOff (1, n + k / 30), 101);
        if (k % 17 == 3) midi.addEvent (M::controllerEvent (1, 1, k % 128), 7);
        if (gain != nullptr && k % 25 == 10) gain->setValue ((float) (0.3 + 0.2 * std::sin (k * 0.1)));
        if (mode != nullptr && k == blocks / 2) mode->setValue (1.0f);   // Half
        if (invert != nullptr && k == blocks / 3) invert->setValue (1.0f);
        during (p, k);
        p.processBlock (b, midi);
        for (const auto m : midi)
        {
            const auto msg = S::messageOf (m);
            if (msg.isNoteOnOrOff()) out.midi.emplace_back (k, m.samplePosition, msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0);
        }
        for (int ch = 0; ch < channels; ++ch) all.copyFrom (ch, k * block, b, ch, 0, block);
        head.sample += block;
    }
    p.releaseResources();
    p.setPlayHead (nullptr);
    out.sound = sound::fingerprint (all);
    out.loudest = all.getMagnitude (0, all.getNumSamples());
    return out;
}

// Its parameters' groups and names, as a host files them: Kalibre's plug-in's tree, or JUCE's.
kf::String groupsOf (const kf::plugins::ParameterGroup& g, int depth = 0)
{
    kf::String s;
    for (auto& node : g.children)
    {
        if (node.group != nullptr)
            s << kf::String::repeatedString (" ", depth) << "[" << node.group->name << "|" << node.group->id << "]\n" << groupsOf (*node.group, depth + 1);
        else if (node.parameter != nullptr) s << kf::String::repeatedString (" ", depth) << node.parameter->getName (64) << "\n";
    }
    return s;
}
#if KAL_ASK_JUCE_LV2
juce::String groupsOf (const juce::AudioProcessorParameterGroup& g, int depth = 0)
{
    juce::String s;
    for (auto* node : g)
    {
        if (auto* sub = node->getGroup())
            s << juce::String::repeatedString (" ", depth) << "[" << sub->getName() << "|" << sub->getID() << "]\n" << groupsOf (*sub, depth + 1);
        else if (auto* p = node->getParameter()) s << juce::String::repeatedString (" ", depth) << p->getName (64) << "\n";
    }
    return s;
}
#endif

// Played by Kalibre's hosting, held to JUCE's played alike (kept, or asked while JUCE is
// here): the same sound, bit for bit, and the same MIDI out and latency.
template <typename SetUp = NoSetUp, typename During = NothingDuring>
void nullsAsJuce (const char* what, const char* name, SetUp setUp = {}, During during = {})
{
    auto own = byKalibre();
    CHECK (own != nullptr);
    if (own == nullptr) return;
    CHECK (lv2::isOwn (*own));
    const auto b = play (*own, setUp, during);
    auto ours = b.lines();
    ours.push_back ("latency " + std::to_string (own->getLatencySamples()));
    std::vector<std::string> juces;
   #if KAL_ASK_JUCE_LV2
    if (auto juce = byJuce())
    {
        const auto a = play (*juce, setUp, during);
        juces = a.lines();
        juces.push_back ("latency " + std::to_string (juce->getLatencySamples()));
    }
   #endif
    std::printf ("  %s: %d channels; loudest %.3f; %d MIDI out; latency %d\n", what, b.channels, b.loudest, (int) b.midi.size(), own->getLatencySamples());
    CHECK_EQ (sound::apartFromJuce (kf::String ("lv2/played-") + name, ours, juces), 0);
    CHECK (b.loudest > 0.01f);   // it played something
    CHECK (! b.midi.empty());
}
} // namespace

TEST ("own LV2 (0199, layer 4): the test plug-in opens, and JUCE's LV2 hosting plays it as it says; a plug-in not there isn't opened, in JUCE's words")
{
    const auto d = described();
    CHECK_EQ (d.fileOrIdentifier, kf::String ("urn:kalibre:testplugin"));
    std::vector<std::string> juces;
   #if KAL_ASK_JUCE_LV2
    if (auto p = byJuce (d))
    {
        CHECK (named (*p, "Mode") != nullptr);
        const auto played = play (*p);
        std::printf ("  JUCE's: loudest %.3f, %d MIDI out\n", played.loudest, (int) played.midi.size());
        CHECK (played.loudest > 0.01f);
        CHECK (! played.midi.empty());
        if (! played.midi.empty()) CHECK_EQ (std::get<2> (played.midi[0]), 60 + 12);   // an octave up
        juces.push_back ("called " + p->getName().toStdString());
        for (auto& l : xmlOf (p->getPluginDescription())) juces.push_back (l);   // read when opened: its time aside
    }
    else CHECK (false);
   #endif
    auto own = byKalibre (d);
    CHECK (own != nullptr);
    std::vector<std::string> ours;
    if (own != nullptr)
    {
        CHECK (lv2::isOwn (*own));
        const auto played = play (*own);
        CHECK (played.loudest > 0.01f);
        if (! played.midi.empty()) CHECK_EQ (std::get<2> (played.midi[0]), 60 + 12);
        ours.push_back ("called " + own->getName().toStdString());
        for (auto& l : xmlOf (own->getPluginDescription())) ours.push_back (l);
    }

    auto gone = d;
    gone.fileOrIdentifier = "urn:kalibre:nothing-here";
    kf::String ownError;
    CHECK (lv2::create (withLv2Path (folder, [] { return lv2::newWorld(); }), gone, rate, block, ownError) == nullptr);
    ours.push_back ("not there: " + ownError.toStdString());
   #if KAL_ASK_JUCE_LV2
    juce::String juceError;
    juce::LV2PluginFormat format;
    CHECK (format.createInstanceFromDescription (toJuce (gone), rate, block, juceError) == nullptr);
    juces.push_back ("not there: " + juceError.toStdString());
   #endif
    std::printf ("  not there: \"%s\"\n", ownError.toStdString().c_str());
    CHECK_EQ (sound::apartFromJuce ("lv2/opened", ours, juces), 0);
}

TEST ("own LV2 (0199, layer 4): sound, notes, MIDI out, controllers, knobs moved and the song's position null against JUCE's LV2 hosting")
{
    nullsAsJuce ("as it comes", "as-it-comes");
}

namespace
{
// Played bypassed by the host (as Kalibre's graph plays a bypassed plug-in).
template <typename P>
std::string playedBypassed (P& p)
{
    using S = Side<std::decay_t<P>>;
    p.prepareToPlay (rate, block);
    typename S::Audio heard (2, 20 * block), b (2, block);
    for (int k = 0; k < 20; ++k)
    {
        for (int s = 0; s < block; ++s)
        {
            b.setSample (0, s, 0.25f * (float) std::sin ((k * block + s) * 0.01));
            b.setSample (1, s, 0.1f);
        }
        typename S::Midi midi;
        if (k == 2) midi.addEvent (S::Message::noteOn (1, 60, (std::uint8_t) 100), 3);
        p.processBlockBypassed (b, midi);
        for (int ch = 0; ch < 2; ++ch) heard.copyFrom (ch, k * block, b, ch, 0, block);
    }
    p.releaseResources();
    return sound::fingerprint (heard);
}
} // namespace

TEST ("own LV2 (0199, layer 4): latency, a sidechain, a second output and its bypass null against JUCE's LV2 hosting")
{
    nullsAsJuce ("300 samples late", "late", [] (auto& p) { if (auto* q = named (p, "Latency")) q->setValue (1.0f); });
    nullsAsJuce ("its sidechain on", "sidechain", [] (auto& p) { setLayout (p, true, 1); });
    nullsAsJuce ("its second output on", "second-output", [] (auto& p) { setLayout (p, false, 1); });
    nullsAsJuce ("both on, 100 late", "both-late", [] (auto& p)
    {
        setLayout (p, true, 1);
        setLayout (p, false, 1);
        if (auto* q = named (p, "Latency")) q->setValue (0.5f);
    });
    // Its bypass (its "enabled" port turned over) set while it plays, and off again; then
    // played bypassed by the host (as Kalibre's graph plays a bypassed plug-in).
    nullsAsJuce ("bypassed a while", "bypassed", NoSetUp {}, [] (auto& p, int k)
    {
        CHECK (p.getBypassParameter() != nullptr);
        if (auto* q = p.getBypassParameter(); q != nullptr && (k == 40 || k == 120)) q->setValue (k == 40 ? 1.0f : 0.0f);
    });
    auto own = byKalibre();
    CHECK (own != nullptr);
    if (own == nullptr) return;
    const std::vector<std::string> ours { playedBypassed (*own) };
    std::vector<std::string> juces;
   #if KAL_ASK_JUCE_LV2
    if (auto juce = byJuce()) juces = { playedBypassed (*juce) };
   #endif
    std::printf ("  played bypassed by the host: %s\n", ours[0].c_str());
    CHECK_EQ (sound::apartFromJuce ("lv2/played-bypassed-by-host", ours, juces), 0);
}

namespace
{
// Its parameters, words, groups, programs and buses, a line each, the same for either side.
template <typename P, typename IdOf, typename Groups, typename BusChannels, typename Supported>
std::vector<std::string> describedBy (P& p, IdOf&& idOf, Groups&& groups, BusChannels&& channelsOf, Supported&& supported)
{
    std::vector<std::string> out;
    const auto& params = p.getParameters();
    out.push_back ("parameters " + std::to_string ((int) params.size()));
    for (int i = 0; i < (int) params.size(); ++i)
    {
        auto* q = params[(size_t) i];
        std::string line = std::to_string (i) + " '" + q->getName (64).toStdString() + "' '" + q->getName (3).toStdString() + "' label '" + q->getLabel().toStdString()
                         + "' steps " + std::to_string (q->getNumSteps()) + " discrete " + std::to_string ((int) q->isDiscrete()) + " boolean " + std::to_string ((int) q->isBoolean())
                         + " auto " + std::to_string ((int) q->isAutomatable()) + " default " + sound::number (q->getDefaultValue()) + " value " + sound::number (q->getValue())
                         + " now [" + q->getCurrentValueAsText().toStdString() + "] all [";
        for (auto& v : q->getAllValueStrings()) line += v.toStdString() + "|";
        line += "]";
        for (float v : { 0.0f, 0.2f, 0.37f, 0.5f, 0.74f, 1.0f }) line += " [" + q->getText (v, 64).toStdString() + "]";
        for (const char* t : { "0", "0.5", "1.25", "2", "On", "Off", "Square", "Half", "300", "nonsense" }) line += " " + sound::number (q->getValueForText (t));
        out.push_back (line + " id " + idOf (q));
    }
    out.push_back ("bypass " + std::string (p.getBypassParameter() != nullptr ? std::to_string (p.getBypassParameter()->getParameterIndex()) : "none"));
    for (auto& l : kf::fromLines (groups (p))) out.push_back ("group line " + l.toStdString());
    out.push_back ("programs " + std::to_string (p.getNumPrograms()) + " current " + std::to_string (p.getCurrentProgram()));
    // Their names sorted: JUCE's LV2 hosting numbers them by where lilv put each in memory.
    std::vector<std::string> names;
    for (int i = 0; i < p.getNumPrograms(); ++i) names.push_back (p.getProgramName (i).toStdString());
    std::sort (names.begin(), names.end());
    for (auto& n : names) out.push_back ("program " + n);
    for (int i : { -1, p.getNumPrograms() }) out.push_back ("program " + std::to_string (i) + " '" + p.getProgramName (i).toStdString() + "'");
    for (const bool in : { true, false })
    {
        out.push_back (std::string (in ? "inputs " : "outputs ") + std::to_string (p.getBusCount (in)));
        for (int i = 0; i < p.getBusCount (in); ++i)
            out.push_back ("bus " + p.getBus (in, i)->getName().toStdString() + " " + std::to_string (channelsOf (*p.getBus (in, i)))
                           + " on at first " + std::to_string ((int) p.getBus (in, i)->isEnabledByDefault()));
    }
    // Layouts it takes and doesn't.
    for (const auto& [ins, outs] : std::vector<std::pair<std::vector<int>, std::vector<int>>> {
             { { 2, 0 }, { 2, 0 } }, { { 2, 2 }, { 2, 2 } }, { { 0, 2 }, { 2, 0 } }, { { 1, 0 }, { 2, 0 } }, { { 2, 0 }, { 2, 1 } }, { { 2 }, { 2 } } })
        out.push_back ("takes " + std::to_string ((int) supported (p, ins, outs)));
    out.push_back ("takes MIDI " + std::to_string ((int) p.acceptsMidi()) + " makes MIDI " + std::to_string ((int) p.producesMidi()));
    out.push_back ("tail " + sound::number (p.getTailLengthSeconds()) + " latency " + std::to_string (p.getLatencySamples()));
    // A program chosen: its name, and the knobs.
    chooseProgram (p, "Loud");
    std::string knobs = "Loud chosen: '" + p.getProgramName (p.getCurrentProgram()).toStdString() + "'";
    for (auto* q : p.getParameters()) knobs += " " + sound::number (q->getValue());
    out.push_back (knobs);
    return out;
}
} // namespace

TEST ("own LV2 (0199, layer 4): parameters, their words, groups, programs and buses are as JUCE's LV2 hosting gives them")
{
    auto own = byKalibre();
    CHECK (own != nullptr);
    if (own == nullptr) return;
    const auto& b = own->getParameters();
    std::printf ("  %d parameters, %d programs\n", (int) b.size(), own->getNumPrograms());
    CHECK_EQ (b.size(), (size_t) 7);
    for (auto* q : b) CHECK (q->getParameterID().isNotEmpty());
    std::vector<kf::String> ownNames;
    for (int i = 0; i < own->getNumPrograms(); ++i) ownNames.push_back (own->getProgramName (i));
    CHECK ((ownNames == std::vector<kf::String> { "Plain", "Quiet", "Loud" }));   // in order of their URIs
    const auto ours = describedBy (*own, [] (kf::audio::Parameter* q) { return q->getParameterID().toStdString(); },
                                   [] (DeviceInstance& p) { return p.asPlugin() != nullptr ? groupsOf (p.asPlugin()->parameterTree()) : kf::String(); },
                                   [] (const DeviceInstance::Bus& bus) { return bus.getNumberOfChannels(); },
                                   [] (DeviceInstance& p, const std::vector<int>& ins, const std::vector<int>& outs) { return p.checkBusesLayoutSupported ({ ins, outs }); });
    CHECK (std::find (ours.begin(), ours.end(), "group line [Tone|urn:kalibre:testplugin#tone]") != ours.end() || std::any_of (ours.begin(), ours.end(), [] (auto& l) { return l.find ("[Tone") != std::string::npos; }));
    std::vector<std::string> juces;
   #if KAL_ASK_JUCE_LV2
    if (auto juce = byJuce())
        juces = describedBy (*juce, [] (juce::AudioProcessorParameter* q)
                             {
                                 auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (q);
                                 return h != nullptr ? h->getParameterID().toStdString() : std::string ("?");
                             },
                             [] (juce::AudioPluginInstance& p) { return kf::String (groupsOf (p.getParameterTree()).toStdString()); },
                             [] (const juce::AudioProcessor::Bus& bus) { return bus.getCurrentLayout().size(); },
                             [] (juce::AudioPluginInstance& p, const std::vector<int>& ins, const std::vector<int>& outs)
                             {
                                 juce::AudioProcessor::BusesLayout l;
                                 const auto set = [] (int n) { return n == 0 ? juce::AudioChannelSet::disabled() : n == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo(); };
                                 for (int n : ins) l.inputBuses.add (set (n));
                                 for (int n : outs) l.outputBuses.add (set (n));
                                 return p.checkBusesLayoutSupported (l);
                             });
   #endif
    CHECK_EQ (sound::apartFromJuce ("lv2/described-opened", ours, juces), 0);
    // A program chosen: the same sound.
    nullsAsJuce ("program Loud", "loud", [] (auto& p) { chooseProgram (p, "Loud"); });
    nullsAsJuce ("program Quiet, then a knob", "quiet-width", [] (auto& p)
    {
        chooseProgram (p, "Quiet");
        if (auto* q = named (p, "Width")) q->setValue (0.8f);
    });
}

namespace
{
// Note 127, velocity 100: the plug-in turns its own Width to 100/127.
template <typename P>
void turnsItself (P& p)
{
    using S = Side<std::decay_t<P>>;
    p.prepareToPlay (rate, block);
    typename S::Audio buffer (std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
    for (int k = 0; k < 4; ++k)
    {
        buffer.clear();
        typename S::Midi midi;
        if (k == 1) midi.addEvent (S::Message::noteOn (1, 127, (std::uint8_t) 100), 10);
        p.processBlock (buffer, midi);
    }
}
} // namespace

TEST ("own LV2 (0199, layer 4): a knob the plug-in turns itself reaches Kalibre as through JUCE's LV2 hosting")
{
    auto own = byKalibre();
    CHECK (own != nullptr);
    if (own == nullptr) return;
    struct Heard : DeviceInstance::Listener
    {
        int index = -1;
        std::vector<float> values;
        void audioProcessorParameterChanged (DeviceInstance*, int i, float v) override { if (i == index) values.push_back (v); }
        void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails&) override {}
    } b;
    b.index = named (*own, "Width") != nullptr ? named (*own, "Width")->getParameterIndex() : -1;
    CHECK (b.index >= 0);
    if (b.index < 0) return;
    own->addListener (&b);
    turnsItself (*own);
    kf::messages::runDispatchLoopUntil (200);
    const float wb = own->getParameters()[(size_t) b.index]->getValue();
    std::printf ("  Width now %.4f; Kalibre told %d times, last %.4f\n", wb, (int) b.values.size(), b.values.empty() ? -1.0f : b.values.back());
    CHECK (std::abs (wb - 100.0f / 127.0f) < 0.01f);
    CHECK (! b.values.empty());
    const std::vector<std::string> ours { "width " + std::to_string (b.index) + " now " + sound::number (wb),
                                          "last told " + (b.values.empty() ? std::string ("none") : sound::number (b.values.back())) };
    std::vector<std::string> juces;
   #if KAL_ASK_JUCE_LV2
    if (auto juce = byJuce())
    {
        struct HeardByJuce : juce::AudioProcessorListener
        {
            int index = -1;
            std::vector<float> values;
            void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float v) override { if (i == index) values.push_back (v); }
            void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        } a;
        a.index = named (*juce, "Width") != nullptr ? named (*juce, "Width")->getParameterIndex() : -1;
        juce->addListener (&a);
        turnsItself (*juce);
        kf::messages::runDispatchLoopUntil (200);
        juces = { "width " + std::to_string (a.index) + " now " + sound::number (a.index >= 0 ? juce->getParameters()[a.index]->getValue() : -1.0f),
                  "last told " + (a.values.empty() ? std::string ("none") : sound::number (a.values.back())) };
        juce->removeListener (&a);
        juce->releaseResources();
    }
   #endif
    CHECK_EQ (sound::apartFromJuce ("lv2/turns-itself", ours, juces), 0);
    own->removeListener (&b);
    own->releaseResources();
}

namespace
{
// Knobs turned and played (an LV2 hears a property's new value in its next block), then kept.
template <typename P>
void turnForState (P& p)
{
    using S = Side<std::decay_t<P>>;
    if (auto* q = named (p, "Gain")) q->setValue (0.61f);
    if (auto* q = named (p, "Mode")) q->setValue (0.5f);
    if (auto* q = named (p, "Latency")) q->setValue (0.5f);
    if (auto* q = named (p, "Brightness")) q->setValue (0.13f);
    if (auto* q = p.getBypassParameter()) q->setValue (0.0f);
    p.prepareToPlay (rate, block);
    typename S::Audio buffer (std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
    for (int k = 0; k < 3; ++k)
    {
        typename S::Midi midi;
        buffer.clear();
        p.processBlock (buffer, midi);
    }
    p.releaseResources();
}
template <typename P>
std::string knobsOf (P& p)
{
    std::string s = "knobs";
    for (auto* q : p.getParameters()) s += " " + sound::number (q->getValue());
    return s;
}
std::string stateLine (const void* data, size_t size) { return "state " + kf::base64::blockToText (data, size).toStdString(); }
} // namespace

TEST ("own LV2 (0199, layer 4): a state kept by either hosting opens in the other, the same")
{
    auto own = byKalibre();
    CHECK (own != nullptr);
    if (own == nullptr) return;
    turnForState (*own);
    const auto fromOwn = own->getStateInformation();
    if (auto fresh = byKalibre()) CHECK (! (fresh->getStateInformation() == fromOwn));   // what was turned is in it
    // JUCE's: its state, and a fresh one of JUCE's opening Kalibre's: its knobs, its state again, played.
    std::vector<std::string> live;
   #if KAL_ASK_JUCE_LV2
    if (auto juce = byJuce())
    {
        turnForState (*juce);
        juce::MemoryBlock fromJuce;
        juce->getStateInformation (fromJuce);
        live.push_back (stateLine (fromJuce.getData(), fromJuce.getSize()));
        if (auto juceFresh = byJuce())
        {
            juceFresh->setStateInformation (fromOwn.data(), (int) fromOwn.size());
            live.push_back ("opened " + knobsOf (*juceFresh));
            juce::MemoryBlock againJuce;
            juceFresh->getStateInformation (againJuce);
            live.push_back ("again " + stateLine (againJuce.getData(), againJuce.getSize()));
            const auto a = play (*juceFresh);
            for (auto& l : a.lines()) live.push_back (l);
            live.push_back ("latency " + std::to_string (juceFresh->getLatencySamples()));
        }
    }
   #endif
    const auto juces = sound::juceSaid ("lv2/state", live);
    CHECK (! juces.empty());
    if (juces.empty()) return;
    std::string fromJuce;
    CHECK (kf::base64::blockFromText (kf::String (juces[0].substr (6).c_str()), fromJuce));
    std::printf ("  states: %d bytes kept by JUCE's hosting, %d by Kalibre's\n", (int) fromJuce.size(), (int) fromOwn.size());
    CHECK ((std::string (fromOwn.begin(), fromOwn.end()) == fromJuce));   // the same bytes: a song saved either way is the same file

    // JUCE's opened in a fresh one of Kalibre's: its knobs as JUCE's opening Kalibre's, and the same sound.
    auto ownFresh = byKalibre();
    CHECK (ownFresh != nullptr);
    if (ownFresh == nullptr) return;
    ownFresh->setStateInformation (fromJuce.data(), (int) fromJuce.size());
    const auto again = ownFresh->getStateInformation();
    CHECK ((std::string (again.begin(), again.end()) == fromJuce));   // kept again as it was given
    std::vector<std::string> ours { stateLine (fromOwn.data(), fromOwn.size()), "opened " + knobsOf (*ownFresh), "again " + stateLine (again.data(), again.size()) };
    const auto b = play (*ownFresh);
    for (auto& l : b.lines()) ours.push_back (l);
    ours.push_back ("latency " + std::to_string (ownFresh->getLatencySamples()));
    CHECK_EQ (ownFresh->getLatencySamples(), 100);
    CHECK_EQ (sound::apartFromJuce ("lv2/state", ours, live), 0);
}

TEST ("own LV2 (0199, layer 4): opened with Kalibre's own hosting (KALIBRE_JUCE_HOSTING=lv2 no longer brings JUCE's back, layer 7; a test asking does); apart, in its helper, Kalibre's nulls against JUCE's")
{
    const auto d = described();
    PluginRef ref;
    ref.format = "LV2";
    ref.identifier = d.fileOrIdentifier.toStdString();
    ref.name = d.name.toStdString();
    ref.manufacturer = d.manufacturerName.toStdString();
    ref.uid = d.uniqueId;
    if (auto xml = d.createXml()) ref.description = xml->toString().toStdString();

    const char* had = std::getenv ("KALIBRE_JUCE_HOSTING");
    const std::string was = had != nullptr ? had : "";
    const auto rule = PluginApart::rule();
    PluginApart::rule() = [] (const PluginRef&) { return false; };
    // By default, with the old switches set, and (while JUCE is here) a test asking for JUCE's.
    std::vector<const char*> ways { nullptr, "lv2", "on" };
   #if KAL_ASK_JUCE_LV2
    ways.push_back ("a test");
   #endif
    for (const char* asked : ways)
    {
        const bool testAsks = asked != nullptr && std::string (asked) == "a test";
        if (asked != nullptr && ! testAsks) ::setenv ("KALIBRE_JUCE_HOSTING", asked, 1); else ::unsetenv ("KALIBRE_JUCE_HOSTING");
        lv2::choose (testAsks ? std::optional<bool> (false) : std::nullopt);
        CHECK_EQ (lv2::chosen(), ! testAsks);
        // The manager made with the test plug-in's folder in LV2_PATH, as one that scanned it
        // would have been (its LV2 worlds, JUCE's and Kalibre's, are read as it's made).
        const auto pm = withLv2Path (folder, [] { return std::make_unique<PluginManager>(); });
        kf::String error;
        auto p = withLv2Path (folder, [&] { return testing::create (*pm, ref, rate, block, error); });
        std::printf ("  %s: %s\n", asked != nullptr ? asked : "by default",
                     p == nullptr ? ("not opened: " + error.toStdString()).c_str() : p.get() != nullptr && lv2::isOwn (*p) ? "Kalibre's hosting" : "JUCE's hosting");
        if (! testAsks) CHECK (p.get() != nullptr && lv2::isOwn (*p));
        else
        {
            CHECK (p.get() == nullptr || ! lv2::isOwn (*p));
           #if KF_LINUX
            CHECK (p != nullptr);   // JUCE's LV2 hosting is Kalibre's on Linux only
           #endif
        }
    }
    lv2::choose ({});
    if (had != nullptr) ::setenv ("KALIBRE_JUCE_HOSTING", was.c_str(), 1); else ::unsetenv ("KALIBRE_JUCE_HOSTING");

    // Apart: the helper told which hosting to use, as for VST3s; Kalibre's there against JUCE's here.
    const auto deadline = PluginApart::deadlineMicros.load();
    PluginApart::rule() = [&] (const PluginRef& r) { return r.identifier == ref.identifier; };
    PluginApart::deadlineMicros = 30'000'000;
    {
        const auto pm = withLv2Path (folder, [] { return std::make_unique<PluginManager>(); });   // as above
        lv2::choose (true);
        kf::String error;
        auto apart = withLv2Path (folder, [&] { return testing::create (*pm, ref, rate, block, error); });
        lv2::choose ({});
        auto* b = kfOf<PluginApart> (apart.get());
        CHECK (b != nullptr);
        if (b == nullptr) std::printf ("    apart: %s\n", error.toStdString().c_str());
        if (b != nullptr)
        {
            CHECK (b->hostedByKalibre());
            const auto setUp = [] (auto& p)
            {
                if (auto* q = named (p, "Latency")) q->setValue (1.0f);
                chooseProgram (p, "Quiet");
            };
            // One of each played twice, as it comes and then set up (what the first round
            // left turned is still turned in the second).
            std::vector<std::string> ours, juces;
           #if KAL_ASK_JUCE_LV2
            auto juce = byJuce();
            CHECK (juce != nullptr);
           #endif
            for (int way = 0; way < 2; ++way)
            {
                const auto y = way == 0 ? play (*apart) : play (*apart, setUp);
                kf::messages::runDispatchLoopUntil (100);   // a latency the plug-in changed, passed on
                std::printf ("  apart: loudest %.3f; %d MIDI out; latency %d\n", y.loudest, (int) y.midi.size(), b->getLatencySamples());
                CHECK (y.loudest > 0.01f);
                for (auto& l : y.lines()) ours.push_back (l);
                ours.push_back ("latency " + std::to_string (apart->getLatencySamples()));
               #if KAL_ASK_JUCE_LV2
                if (juce != nullptr)
                {
                    const auto x = way == 0 ? play (*juce) : play (*juce, setUp);
                    kf::messages::runDispatchLoopUntil (100);
                    for (auto& l : x.lines()) juces.push_back (l);
                    juces.push_back ("latency " + std::to_string (juce->getLatencySamples()));
                }
               #endif
            }
            CHECK_EQ (sound::apartFromJuce ("lv2/apart", ours, juces), 0);
        }
    }
    PluginApart::rule() = rule;
    PluginApart::deadlineMicros = deadline;
}
//==============================================================================
// Its window (0199, layer 4): the test plug-in's own (a JUCE editor, in an LV2 UI) shown
// by Kalibre's own LV2 hosting and by JUCE's. What each hosting gives the window and asks
// of it is watched where it meets the window: the window's descriptor (the one both
// hostings open, from the same library) is wrapped while a test runs, each call noted
// (which hosting's window it was for), then passed on. Since 0199 layer 7, piece 8, step d,
// JUCE's hosting's answers are kept as lines, a file per system (and screen, where they
// rest on its sharpness), and both hostings' windows are Kalibre's own (JUCE's editor in
// one, as Kalibre's plug-in windows held it before), each shown in turn.
namespace
{
namespace spy
{
enum Host { juceHost = 0, ownHost = 1 };
const char* const hostNames[] { "JUCE's", "Kalibre's" };

struct Made
{
    int host = 0;
    LV2UI_Handle handle = nullptr;
    LV2UI_Widget widget = nullptr;
    std::string pluginUri, bundlePath;
    std::vector<std::string> features;
    float scale = -1, sampleRate = -1;
    LV2UI_Write_Function write = nullptr;
    LV2UI_Controller controller = nullptr;
    const LV2UI_Resize* resize = nullptr;
    const LV2UI_Touch* touch = nullptr;
    const LV2UI_Port_Map* portMap = nullptr;
    const LV2_URID_Map* map = nullptr;
    const LV2_URID_Unmap* unmap = nullptr;
};

struct Event
{
    int host = -1;
    enum Kind { made, cleanedUp, portEvent, resized, scaled } kind;
    uint32_t port = 0, format = 0;
    std::vector<uint8_t> bytes;
    int w = 0, h = 0;
    float scale = 0;
};

int current = juceHost;   // whose window is made next
std::vector<Made> made;
std::vector<Event> events;
LV2UI_Descriptor original {};
LV2UI_Resize originalResize {};
LV2_Options_Interface originalOptions {};

int hostOf (LV2UI_Handle h)
{
    for (auto it = made.rbegin(); it != made.rend(); ++it)
        if (it->handle == h) return it->host;
    return -1;
}
const Made* lastMade (int host)
{
    for (auto it = made.rbegin(); it != made.rend(); ++it)
        if (it->host == host) return &*it;
    return nullptr;
}
std::vector<Event> of (int host, Event::Kind kind)
{
    std::vector<Event> out;
    for (const auto& e : events)
        if (e.host == host && e.kind == kind) out.push_back (e);
    return out;
}

template <typename T>
const T* feature (const LV2_Feature* const* features, const char* u)
{
    for (auto* const* f = features; f != nullptr && *f != nullptr; ++f)
        if (std::strcmp ((*f)->URI, u) == 0) return static_cast<const T*> ((*f)->data);
    return nullptr;
}

LV2UI_Handle instantiate (const LV2UI_Descriptor* d, const char* pluginUri, const char* bundlePath, LV2UI_Write_Function write,
                          LV2UI_Controller controller, LV2UI_Widget* widget, const LV2_Feature* const* features)
{
    Made m;
    m.host = current;
    m.pluginUri = pluginUri;
    m.bundlePath = bundlePath;
    for (auto* const* f = features; f != nullptr && *f != nullptr; ++f) m.features.push_back ((*f)->URI);
    m.write = write;
    m.controller = controller;
    m.resize = feature<LV2UI_Resize> (features, LV2_UI__resize);
    m.touch = feature<LV2UI_Touch> (features, LV2_UI__touch);
    m.portMap = feature<LV2UI_Port_Map> (features, LV2_UI__portMap);
    m.map = feature<LV2_URID_Map> (features, LV2_URID__map);
    m.unmap = feature<LV2_URID_Unmap> (features, LV2_URID__unmap);
    if (const auto* options = feature<LV2_Options_Option> (features, LV2_OPTIONS__options); options != nullptr && m.map != nullptr)
        for (const auto* o = options; o->key != 0; ++o)
        {
            const float v = o->value != nullptr && o->size == sizeof (float) ? *static_cast<const float*> (o->value) : -2.0f;
            if (o->key == m.map->map (m.map->handle, LV2_UI__scaleFactor)) m.scale = v;
            if (o->key == m.map->map (m.map->handle, LV2_PARAMETERS__sampleRate)) m.sampleRate = v;
        }
    m.handle = original.instantiate (d, pluginUri, bundlePath, write, controller, widget, features);
    m.widget = widget != nullptr ? *widget : nullptr;
    made.push_back (m);
    Event e;
    e.host = m.host;
    e.kind = Event::made;
    events.push_back (e);
    return m.handle;
}
void cleanup (LV2UI_Handle h)
{
    Event e;
    e.host = hostOf (h);
    e.kind = Event::cleanedUp;
    events.push_back (e);
    original.cleanup (h);
}
void portEvent (LV2UI_Handle h, uint32_t port, uint32_t size, uint32_t format, const void* buffer)
{
    Event e;
    e.host = hostOf (h);
    e.kind = Event::portEvent;
    e.port = port;
    e.format = format;
    e.bytes.assign (static_cast<const uint8_t*> (buffer), static_cast<const uint8_t*> (buffer) + size);
    events.push_back (std::move (e));
    if (original.port_event != nullptr) original.port_event (h, port, size, format, buffer);
}
int uiResize (LV2UI_Feature_Handle h, int w, int hgt)
{
    Event e;
    e.host = hostOf (h);
    e.kind = Event::resized;
    e.w = w;
    e.h = hgt;
    events.push_back (e);
    return originalResize.ui_resize != nullptr ? originalResize.ui_resize (h, w, hgt) : 1;
}
uint32_t optionsGet (LV2_Handle h, LV2_Options_Option* o) { return originalOptions.get != nullptr ? originalOptions.get (h, o) : 0; }
uint32_t optionsSet (LV2_Handle h, const LV2_Options_Option* o)
{
    Event e;
    e.host = hostOf (h);
    e.kind = Event::scaled;
    e.scale = o != nullptr && o->value != nullptr ? *static_cast<const float*> (o->value) : -1.0f;
    events.push_back (e);
    return originalOptions.set != nullptr ? originalOptions.set (h, o) : 0;
}
const void* extensionData (const char* u)
{
    const void* got = original.extension_data != nullptr ? original.extension_data (u) : nullptr;
    if (got == nullptr) return nullptr;
    if (std::strcmp (u, LV2_UI__resize) == 0)
    {
        originalResize = *static_cast<const LV2UI_Resize*> (got);
        static LV2UI_Resize wrapped { nullptr, uiResize };
        return &wrapped;
    }
    if (std::strcmp (u, LV2_OPTIONS__interface) == 0)
    {
        originalOptions = *static_cast<const LV2_Options_Interface*> (got);
        static LV2_Options_Interface wrapped { optionsGet, optionsSet };
        return &wrapped;
    }
    return got;
}

// The test plug-in's window's descriptor wrapped while it's alive, as it was after.
struct Watching
{
    Watching()
    {
        const auto library = std::string (KALIBRE_TEST_LV2) + "/libKalibre Test Plugin.so";
        lib = dlopen (library.c_str(), RTLD_LOCAL | RTLD_NOW);
        CHECK (lib != nullptr);
        using Get = const LV2UI_Descriptor* (*) (uint32_t);
        auto get = lib != nullptr ? reinterpret_cast<Get> (dlsym (lib, "lv2ui_descriptor")) : nullptr;
        CHECK (get != nullptr);
        if (get == nullptr) return;
        // Its own (made when first asked for, in memory the program can write): wrapped in place.
        descriptor = const_cast<LV2UI_Descriptor*> (get (0));
        CHECK (descriptor != nullptr);
        if (descriptor == nullptr) return;
        original = *descriptor;
        descriptor->instantiate = instantiate;
        descriptor->cleanup = cleanup;
        descriptor->port_event = portEvent;
        descriptor->extension_data = extensionData;
        made.clear();
        events.clear();
    }
    ~Watching()
    {
        if (descriptor != nullptr) *descriptor = original;
        if (lib != nullptr) dlclose (lib);
    }
    void* lib = nullptr;
    LV2UI_Descriptor* descriptor = nullptr;
};

// A message the window was given, in words (its URIs by the hosting's own map).
std::string inWords (const Event& e)
{
    const auto* m = lastMade (e.host);
    const auto name = [&] (uint32_t urid) -> std::string
    {
        const char* s = m != nullptr && m->unmap != nullptr ? m->unmap->unmap (m->unmap->handle, urid) : nullptr;
        std::string u = s != nullptr ? s : "?";
        const auto cut = u.find_last_of ("#:");
        return cut != std::string::npos ? u.substr (cut + 1) : u;
    };
    char text[256];
    const auto word = [&] (std::size_t i) { uint32_t v = 0; if (i * 4 + 4 <= e.bytes.size()) std::memcpy (&v, e.bytes.data() + i * 4, 4); return v; };
    const auto number = [&] (std::size_t i) { float v = 0; if (i * 4 + 4 <= e.bytes.size()) std::memcpy (&v, e.bytes.data() + i * 4, 4); return v; };
    if (e.format == 0 && e.bytes.size() == 4) std::snprintf (text, sizeof text, "port %u: %g", e.port, (double) number (0));
    else if (name (e.format) == "eventTransfer" && name (word (1)) == "Object" && name (word (3)) == "Set")
        std::snprintf (text, sizeof text, "port %u: patch:Set %s = %g", e.port, name (word (8)).c_str(), (double) number (14));
    else if (name (e.format) == "eventTransfer" && name (word (1)) == "MidiEvent" && e.bytes.size() >= 11)
        std::snprintf (text, sizeof text, "port %u: MIDI %02x %02x %02x", e.port, e.bytes[8], e.bytes[9], e.bytes[10]);
    else std::snprintf (text, sizeof text, "port %u: %s, %d bytes", e.port, name (e.format).c_str(), (int) e.bytes.size());
    return text;
}
// The messages a hosting's window was given, each once, in the order first given.
std::vector<std::string> distinctMessages (int host, std::size_t from = 0)
{
    std::vector<std::string> out;
    for (std::size_t i = from; i < events.size(); ++i)
        if (events[i].host == host && events[i].kind == Event::portEvent)
            if (const auto w = inWords (events[i]); std::find (out.begin(), out.end(), w) == out.end()) out.push_back (w);
    return out;
}
} // namespace spy

bool waitFor (std::function<bool()> done, int ms = 5000)
{
    for (int waited = 0; waited < ms && ! done(); waited += 10)
        kf::messages::runDispatchLoopUntil (10);
    return done();
}
void pump (int ms) { kf::messages::runDispatchLoopUntil (ms); }

int differingPixels (const kf::draw::Image& a, const kf::draw::Image& b)
{
    if (! a.isValid() || ! b.isValid() || a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return 1 << 30;
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.pixel (x, y) != b.pixel (x, y)) ++n;
    return n;
}

// A hosting's window, either kind, shown in a window of Kalibre's own on the screen: its
// plug-in's view's size, whether it resizes, its picture, and resized by its window.
struct Opened
{
    std::function<int()> width, height;
    std::function<bool()> resizable;
    std::function<void (int, int)> sizeWindow;   // its window's content made this size
    std::function<kf::draw::Image()> picture;
    std::function<const void*()> which;          // the window open, to compare with the device's
    std::function<void()> close;
    explicit operator bool() const { return width != nullptr; }
};

Opened openedByKalibre (DeviceInstance& d, std::shared_ptr<PluginWindow>& holder)
{
    spy::current = spy::ownHost;
    holder = std::make_shared<PluginWindow> ("Kalibre's hosting", editors::open (d), std::function<void()> {});
    auto* w = holder.get();
    auto* shown = w->panel();
    CHECK (shown != nullptr && ! testing::generic (shown));   // its own window, not a stand-in panel
    if (shown == nullptr) return {};
    w->setTopLeftPosition ({ 120, 140 });
    w->setVisible (true);
    Opened o;
    o.width = [w] { return w->panel() != nullptr ? w->panel()->getWidth() : 0; };
    o.height = [w] { return w->panel() != nullptr ? w->panel()->getHeight() : 0; };
    o.resizable = [w] { return w->panel() != nullptr && w->panel()->isResizable(); };
    o.sizeWindow = [w] (int width, int height) { w->setSize (width, height); };
    o.picture = [w] { return w->panel() != nullptr ? pictures::grab (*w->panel()) : kf::draw::Image {}; };
    o.which = [w] { return (const void*) w->panel(); };
    o.close = [&holder] { if (holder) { holder->empty(); holder.reset(); } };
    return o;
}
#if KAL_ASK_JUCE_LV2
Opened openedByJuce (juce::AudioPluginInstance& p, std::shared_ptr<testing::JuceEditorWindow>& holder)
{
    spy::current = spy::juceHost;
    holder = std::make_shared<testing::JuceEditorWindow> ("JUCE's hosting", testing::openRaw (p));
    auto* w = holder.get();
    w->setTopLeftPosition ({ 120, 140 });
    w->setVisible (true);
    Opened o;
    o.width = [w] { return w->otherContent() != nullptr ? w->otherContent()->getWidth() : 0; };
    o.height = [w] { return w->otherContent() != nullptr ? w->otherContent()->getHeight() : 0; };
    o.resizable = [w] { return w->otherContent() != nullptr && editors::isResizable (*w->otherContent()); };
    o.sizeWindow = [w] (int width, int height) { w->setSize (width, height); };
    o.picture = [w] { return w->otherContent() != nullptr ? pictures::grab (*w->otherContent()) : kf::draw::Image {}; };
    o.which = [w] { return testing::OpenWindow::of (w->otherContent()); };
    o.close = [&holder] { if (holder) { holder->empty(); holder.reset(); } };
    return o;
}
#endif

// A patch:Set of one of the plug-in's properties, as a window writes it (an atom, in the
// hosting's own URI map's numbers).
std::vector<uint32_t> patchSet (const spy::Made& m, const char* property, float value)
{
    const auto map = [&] (const char* u) { return m.map->map (m.map->handle, u); };
    uint32_t v = 0;
    std::memcpy (&v, &value, 4);
    return { 56, map (LV2_ATOM__Object),                                       // the atom: its size, its type
             0, map (LV2_PATCH__Set),                                          // the object: no id, a patch:Set
             map (LV2_PATCH__property), 0, 4, map (LV2_ATOM__URID), map (property), 0,
             map (LV2_PATCH__value), 0, 4, map (LV2_ATOM__Float), v, 0 };
}

// A few blocks played: what a window wrote reaches the plug-in, and what it sends goes back.
template <typename P>
void playBlocks (P& p, int blocks, int noteAt = -1)
{
    using S = Side<std::decay_t<P>>;
    typename S::Audio buffer (std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
    for (int k = 0; k < blocks; ++k)
    {
        buffer.clear();
        typename S::Midi midi;
        if (k == noteAt) midi.addEvent (S::Message::noteOn (1, 127, (std::uint8_t) 100), 10);
        p.processBlock (buffer, midi);
    }
}

// The window a device says is open (JUCE's getActiveEditor), as Opened::which gives it.
const void* openNow (DeviceInstance& d) { return testing::activeWindow (d); }
#if KAL_ASK_JUCE_LV2
const void* openNow (juce::AudioPluginInstance& p) { return testing::activeWindow (p).which; }
#endif

std::string hex (const std::vector<uint8_t>& bytes)
{
    std::string s;
    char two[4];
    for (auto b : bytes) { std::snprintf (two, sizeof two, "%02x", b); s += two; }
    return s;
}
std::string sizeLine (const char* what, int w, int h) { return std::string (what) + " " + std::to_string (w) + "x" + std::to_string (h); }

// What a hosting's window was made with, in words (the test plug-in's place as <bundle>).
std::vector<std::string> madeLines (const spy::Made& m)
{
    const auto here = [] (std::string s)
    {
        for (const std::string place : { std::string (KALIBRE_TEST_LV2), kf::File (KALIBRE_TEST_LV2).getFullPathName().toStdString() })
            if (const auto at = s.find (place); at != std::string::npos) s.replace (at, place.size(), "<bundle>");
        return s;
    };
    std::vector<std::string> out { "plug-in " + m.pluginUri, "bundle " + here (m.bundlePath), "scale " + sound::number (m.scale), "rate " + sound::number (m.sampleRate) };
    for (const auto& f : m.features) out.push_back ("feature " + f);
    out.push_back (std::string ("widget ") + (m.widget != nullptr ? "made" : "none"));
    for (const char* symbol : { "in", "out", "latency", "freeWheeling", "enabled", "nothing" })
        out.push_back (std::string ("port ") + symbol + " " + (m.portMap != nullptr ? std::to_string (m.portMap->port_index (m.portMap->handle, symbol)) : "?"));
    return out;
}

// Each hosting's answers to one test, Kalibre's and (while JUCE is here) JUCE's, each with
// its window open in turn: `says` gives the lines, the device, the window and its host.
struct Said
{
    std::vector<std::string> ours, juces;
    kf::draw::Image ourPicture, jucePicture;
};
template <typename Says>
Said windowSays (Says&& says)
{
    Said said;
    {
        spy::Watching watching;
        auto own = byKalibre();
        CHECK (own != nullptr);
        if (own == nullptr) return said;
        std::shared_ptr<PluginWindow> held;
        auto o = openedByKalibre (*own, held);
        CHECK ((bool) o);
        if (o) said.ours = says (*own, o, spy::ownHost, said.ourPicture);
        o.close();
        pump (100);
    }
   #if KAL_ASK_JUCE_LV2
    {
        spy::Watching watching;
        auto juce = byJuce();
        CHECK (juce != nullptr);
        if (juce == nullptr) return said;
        std::shared_ptr<testing::JuceEditorWindow> held;
        auto o = openedByJuce (*juce, held);
        said.juces = says (*juce, o, spy::juceHost, said.jucePicture);
        o.close();
        pump (100);
    }
   #endif
    return said;
}
} // namespace

TEST ("own LV2 (0199, layer 4): its window is chosen, made and opened as JUCE's LV2 hosting does: the same things given it, the same size, resizable the same, drawn the same")
{
    const auto said = windowSays ([] (auto& p, Opened& o, int host, kf::draw::Image& picture)
    {
        std::vector<std::string> lines { std::string ("has a window ") + (testing::hasWindow (p) ? "yes" : "no") };
        const auto* m = spy::lastMade (host);
        CHECK (m != nullptr);
        if (m == nullptr) return lines;
        for (auto& l : madeLines (*m)) lines.push_back (l);
        lines.push_back (sizeLine ("window", o.width(), o.height()));
        lines.push_back (std::string ("resizable ") + (o.resizable() ? "yes" : "no"));
        for (const auto& e : spy::of (host, spy::Event::resized)) lines.push_back (sizeLine ("told its size", e.w, e.h));
        // Shown: its scale given soon; drawn (the first run after a build reads the screen slowly).
        CHECK (waitFor ([&] { return ! spy::of (host, spy::Event::scaled).empty(); }));
        const auto scaled = spy::of (host, spy::Event::scaled);
        lines.push_back ("scale given " + std::to_string (scaled.size()) + " times, last " + (scaled.empty() ? std::string ("none") : sound::number (scaled.back().scale)));
        lines.push_back (sizeLine ("shown", o.width(), o.height()));
        // Its picture once it has settled: the same in three looks 100 ms apart (while a window
        // opens, the Mac draws it a little smaller and growing for about 200 ms, and a plug-in
        // draws again as it's told its values and its size).
        kf::draw::Image last;
        int same = 0;
        waitFor ([&]
        {
            picture = o.picture();
            same = picture.isValid() && ! pictures::looksBlank (picture) && differingPixels (picture, last) == 0 ? same + 1 : 0;
            last = picture;
            if (same < 2) pump (90);
            return same >= 2;
        }, 10000);
        lines.push_back (std::string ("settled ") + (same >= 2 ? "yes" : "no"));
        return lines;
    });
    const auto juces = sound::juceSaid (refs::onThisScreen ("lv2/window"), said.juces);
    const auto juceDrew = keptUi::juceDrew (refs::onThisScreen ("lv2/window"), said.jucePicture);
    for (auto& l : said.ours) std::printf ("    %s\n", l.c_str());
    CHECK_EQ (sound::apartFromJuce (refs::onThisScreen ("lv2/window"), said.ours, said.juces), 0);
    CHECK (std::find (juces.begin(), juces.end(), "resizable yes") != juces.end());   // it says it can resize itself
    // JUCE's kept as a PNG, which brings a pixel partly seen through (the window's rounded
    // corners) back up to 2 shades off: that much is the same picture.
    const int apart = juceDrew.isValid() && said.ourPicture.isValid() ? keptUi::pixelsApart (juceDrew, said.ourPicture, 2) : 1 << 30;
    std::printf ("  pictures: JUCE's %dx%d, Kalibre's %dx%d, %d pixels differ\n", juceDrew.getWidth(), juceDrew.getHeight(), said.ourPicture.getWidth(),
                 said.ourPicture.getHeight(), apart);
    keptUi::show (refs::onThisScreen ("lv2/window-own"), said.ourPicture);
    CHECK (! pictures::looksBlank (said.ourPicture));
    CHECK_EQ (apart, 0);
}

TEST ("own LV2 (0199, layer 4): its window resized by Kalibre, and resizing itself, as through JUCE's LV2 hosting")
{
    const auto said = windowSays ([] (auto&, Opened& o, int host, kf::draw::Image&)
    {
        std::vector<std::string> lines;
        waitFor ([&] { return ! spy::of (host, spy::Event::scaled).empty(); });
        pump (100);
        const auto* m = spy::lastMade (host);
        CHECK (m != nullptr && m->resize != nullptr);
        if (m == nullptr || m->resize == nullptr) return lines;
        // What each step told the window of its size, and the sizes after.
        const auto step = [&] (const char* what, const std::function<void()>& doIt)
        {
            const auto before = spy::events.size();
            doIt();
            pump (100);
            std::string line = sizeLine (what, o.width(), o.height()) + "; told";
            for (std::size_t i = before; i < spy::events.size(); ++i)
                if (spy::events[i].kind == spy::Event::resized && spy::events[i].host == host)
                    line += " " + std::to_string (spy::events[i].w) + "x" + std::to_string (spy::events[i].h);
           #if KF_MAC
            int f[2] {};
            lv2::native::frameSize (m->widget, f[0], f[1]);
            line += "; its view " + std::to_string (f[0]) + "x" + std::to_string (f[1]);
           #endif
            lines.push_back (line);
        };
        const int w0 = o.width(), h0 = o.height();
        step ("made bigger by Kalibre", [&] { o.sizeWindow (w0 + 61, h0 + 37); });
        CHECK (o.width() == w0 + 61 && o.height() == h0 + 37);
        step ("made smaller by Kalibre", [&] { o.sizeWindow (o.width() - 100, o.height() - 50); });
        step ("asked for by the window", [&] { m->resize->ui_resize (m->resize->handle, 333, 222); });
        CHECK (o.width() == 333 && o.height() == 222);
       #if KF_MAC
        step ("its own view resized", [&] { lv2::native::setFrameSize (m->widget, 350, 260); });
        CHECK (o.width() == 350 && o.height() == 260);
       #endif
        return lines;
    });
    for (auto& l : said.ours) std::printf ("    %s\n", l.c_str());
    CHECK (! said.ours.empty());
    CHECK_EQ (sound::apartFromJuce (refs::onThisScreen ("lv2/window-resized"), said.ours, said.juces), 0);
}

namespace
{
// Heard of a parameter: its values, and its gestures begun and ended.
struct Gestures : DeviceInstance::Listener
{
    int index = -1, begun = 0, ended = 0;
    std::vector<float> values;
    void audioProcessorParameterChanged (DeviceInstance*, int i, float v) override { if (i == index) values.push_back (v); }
    void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (DeviceInstance*, int i) override { if (i == index) ++begun; }
    void audioProcessorParameterChangeGestureEnd (DeviceInstance*, int i) override { if (i == index) ++ended; }
};
#if KAL_ASK_JUCE_LV2
struct GesturesByJuce : juce::AudioProcessorListener
{
    int index = -1, begun = 0, ended = 0;
    std::vector<float> values;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float v) override { if (i == index) values.push_back (v); }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int i) override { if (i == index) ++begun; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int i) override { if (i == index) ++ended; }
};
#endif
template <typename P> using GesturesOf = std::conditional_t<isOurs<P>, Gestures,
#if KAL_ASK_JUCE_LV2
    GesturesByJuce
#else
    Gestures
#endif
    >;
template <typename G>
std::string heardLine (const char* what, const G& g)
{
    return std::string (what) + " told " + std::to_string (g.values.size()) + " times, last " + (g.values.empty() ? std::string ("none") : sound::number (g.values.back()))
         + ", held " + std::to_string (g.begun) + ", let go " + std::to_string (g.ended);
}
} // namespace

TEST ("own LV2 (0199, layer 4): a knob turned in its window reaches Kalibre's parameter, with its gesture, as through JUCE's LV2 hosting")
{
    const auto said = windowSays ([] (auto& p, Opened&, int host, kf::draw::Image&)
    {
        using P = std::decay_t<decltype (p)>;
        std::vector<std::string> lines;
        p.prepareToPlay (rate, block);
        GesturesOf<P> bypassHeard, gainHeard;
        bypassHeard.index = p.getBypassParameter() != nullptr ? p.getBypassParameter()->getParameterIndex() : -1;
        gainHeard.index = named (p, "Gain") != nullptr ? named (p, "Gain")->getParameterIndex() : -1;
        CHECK (bypassHeard.index >= 0 && gainHeard.index >= 0);
        if (bypassHeard.index < 0 || gainHeard.index < 0) return lines;
        p.addListener (&bypassHeard);
        p.addListener (&gainHeard);
        pump (100);
        const auto* m = spy::lastMade (host);
        CHECK (m != nullptr && m->touch != nullptr && m->write != nullptr && m->portMap != nullptr);
        if (m != nullptr && m->touch != nullptr && m->write != nullptr && m->portMap != nullptr)
        {
            const auto enabled = m->portMap->port_index (m->portMap->handle, "enabled");
            const auto control = m->portMap->port_index (m->portMap->handle, "in");
            // Held, turned (the plug-in's "enabled" off: bypassed), let go; Gain set as a window sets a property.
            m->touch->touch (m->touch->handle, enabled, true);
            const float off = 0.0f;
            m->write (m->controller, enabled, sizeof off, 0, &off);
            const auto set = patchSet (*m, "urn:kalibre:testplugin:gain", 1.5f);
            m->write (m->controller, control, (uint32_t) (set.size() * 4), m->map->map (m->map->handle, LV2_ATOM__eventTransfer), set.data());
            m->touch->touch (m->touch->handle, enabled, false);
            playBlocks (p, 3);
            pump (300);
            lines.push_back ("bypass " + sound::number (p.getBypassParameter()->getValue()));
            lines.push_back ("gain " + sound::number (named (p, "Gain")->getValue()));
            lines.push_back (heardLine ("bypass", bypassHeard));
            lines.push_back (heardLine ("gain", gainHeard));
            CHECK_EQ (p.getBypassParameter()->getValue(), 1.0f);   // its "enabled" off: bypassed
            CHECK (std::abs (named (p, "Gain")->getValue() - 0.75f) < 1e-6f);   // 1.5 of 0..2
            CHECK_EQ (bypassHeard.begun, 1);
            CHECK_EQ (bypassHeard.ended, 1);
        }
        p.removeListener (&bypassHeard);
        p.removeListener (&gainHeard);
        p.releaseResources();
        return lines;
    });
    for (auto& l : said.ours) std::printf ("    %s\n", l.c_str());
    CHECK (! said.ours.empty());
    CHECK_EQ (sound::apartFromJuce ("lv2/window-turned", said.ours, said.juces), 0);
}

TEST ("own LV2 (0199, layer 4): a knob turned in Kalibre, and what the plug-in sends, shows in its window as through JUCE's LV2 hosting")
{
    const auto said = windowSays ([] (auto& p, Opened&, int host, kf::draw::Image&)
    {
        std::vector<std::string> lines;
        p.prepareToPlay (rate, block);
        // Opened: every value told it, and its output ports'.
        CHECK (waitFor ([&] { return spy::distinctMessages (host).size() >= 7; }));
        pump (200);
        const auto opened = spy::distinctMessages (host);
        for (const auto& m : opened) lines.push_back ("told when opened: " + m);
        CHECK (opened.size() >= 7);   // its six properties and its bypass at least

        // Turned in Kalibre: told it. (In what order the first ones come depends, with JUCE's,
        // on which of its two timers comes first: the one sending what's changed, or the one
        // giving it; so they're kept sorted.)
        auto from = spy::events.size();
        named (p, "Gain")->setValue (0.37f);
        p.getBypassParameter()->setValue (1.0f);
        const auto toldOf = [&] (const std::string& what)
        {
            const auto all = spy::distinctMessages (host, from);
            return std::find (all.begin(), all.end(), what) != all.end();
        };
        CHECK (waitFor ([&] { return toldOf ("port 8: patch:Set gain = 0.74"); }));
        CHECK (waitFor ([&] { return toldOf ("port 12: 0"); }));
        pump (100);
        for (std::size_t i = from; i < spy::events.size(); ++i)
            if (const auto& e = spy::events[i]; e.kind == spy::Event::portEvent && e.host == host && e.port == 8) lines.push_back ("gain told " + hex (e.bytes));
        auto sorted = spy::distinctMessages (host, from);
        std::sort (sorted.begin(), sorted.end());
        for (const auto& m : sorted) lines.push_back ("told when turned: " + m);

        // The plug-in sends its own (note 127 sets Width), from the audio thread: told the window too.
        p.getBypassParameter()->setValue (0.0f);   // playing, not bypassed
        pump (100);
        from = spy::events.size();
        playBlocks (p, 4, 1);
        CHECK (waitFor ([&] { return toldOf ("port 9: patch:Set width = 0.79"); }));   // its velocity, 100 of 127, as the plug-in keeps it
        pump (100);
        int sent = 0;
        for (std::size_t i = from; i < spy::events.size(); ++i)
            if (const auto& e = spy::events[i]; e.kind == spy::Event::portEvent && e.host == host && e.port == 9)
            {
                lines.push_back ("sent " + hex (e.bytes) + " [" + spy::inWords (e) + "]");
                ++sent;
            }
        CHECK (sent > 0);
        p.releaseResources();
        return lines;
    });
    for (auto& l : said.ours) std::printf ("    %s\n", l.c_str());
    CHECK (! said.ours.empty());
    CHECK_EQ (sound::apartFromJuce ("lv2/window-told", said.ours, said.juces), 0);
}

TEST ("own LV2 (0199, layer 4): its window closed and opened again, and made again with the plug-in (prepareToPlay), as JUCE's LV2 hosting does")
{
    // Each hosting in turn: two rounds of its window opened, the plug-in made again under it,
    // played, and closed.
    const auto rounds = [] (auto& p, int host, auto&& open)
    {
        std::vector<std::string> lines;
        const auto kinds = [host] (std::size_t from)
        {
            std::string s;
            for (std::size_t i = from; i < spy::events.size(); ++i)
                if (spy::events[i].host == host && (spy::events[i].kind == spy::Event::made || spy::events[i].kind == spy::Event::cleanedUp))
                    s += spy::events[i].kind == spy::Event::made ? "made " : "cleaned up ";
            return s;
        };
        for (int round = 0; round < 2; ++round)
        {
            const auto from = spy::events.size();
            Opened o = open();
            CHECK ((bool) o);
            if (! o) return lines;
            pump (200);
            lines.push_back (sizeLine ("opened", o.width(), o.height()));
            // Made again with the plug-in, into the same window.
            const void* kept = o.which();
            spy::current = host;
            p.prepareToPlay (rate, block);
            pump (200);
            CHECK (openNow (p) == kept);
            lines.push_back (sizeLine ("made again", o.width(), o.height()));
            if (const auto* m = spy::lastMade (host)) lines.push_back ("made again: scale " + sound::number (m->scale) + ", rate " + sound::number (m->sampleRate));
            playBlocks (p, 2);
            o.close();
            pump (100);
            CHECK (openNow (p) == nullptr);
            lines.push_back ("round " + std::to_string (round + 1) + ": " + kinds (from));
            CHECK_EQ (kinds (from), std::string ("made cleaned up made cleaned up "));
            p.releaseResources();
        }
        return lines;
    };
    std::vector<std::string> ours, juces;
    {
        spy::Watching watching;
        auto own = byKalibre();
        CHECK (own != nullptr);
        if (own == nullptr) return;
        std::shared_ptr<PluginWindow> held;
        ours = rounds (*own, spy::ownHost, [&] { return openedByKalibre (*own, held); });
    }
   #if KAL_ASK_JUCE_LV2
    {
        spy::Watching watching;
        if (auto juce = byJuce())
        {
            std::shared_ptr<testing::JuceEditorWindow> held;
            juces = rounds (*juce, spy::juceHost, [&] { return openedByJuce (*juce, held); });
        }
    }
   #endif
    for (auto& l : ours) std::printf ("    %s\n", l.c_str());
    CHECK (! ours.empty());
    CHECK_EQ (sound::apartFromJuce (refs::onThisScreen ("lv2/window-again"), ours, juces), 0);
}

TEST ("own LV2 (0199, layer 4): the plug-in deleted with its window open: its window closed first, nothing crashes")
{
    spy::Watching watching;
    auto own = byKalibre();
    CHECK (own != nullptr);
    if (own == nullptr) return;
    own->prepareToPlay (rate, block);
    {
        spy::current = spy::ownHost;
        auto window = testing::openedWindow (*own);   // held only as long as its panel lives (in place of JUCE's carrier)
        CHECK (window != nullptr && *window);
        window->showOnScreen();
        pump (200);
        playBlocks (*own, 2, 0);
        own.reset();
        CHECK (! *window);   // its panel gone with it
        pump (300);   // nothing left for the window's timers to touch
    }
    std::printf ("  made %d, cleaned up %d\n", (int) spy::of (spy::ownHost, spy::Event::made).size(), (int) spy::of (spy::ownHost, spy::Event::cleanedUp).size());
    CHECK_EQ (spy::of (spy::ownHost, spy::Event::cleanedUp).size(), spy::of (spy::ownHost, spy::Event::made).size());
}
#endif

//==============================================================================
// The LV2 standard's own descriptions Kalibre builds in (Lv2Bundles.h, written from
// ThirdParty/lv2 by tools/lv2_bundles.py, 0199 layer 7, piece 5c, step 9) are the
// ones JUCE's LV2 hosting built in (juce_LV2Resources.h): the same bundles, the same
// files in each, the same text to the byte (each kept as its size and a fingerprint of it).
#include "Lv2Bundles.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_audio_processors_headless/format_types/juce_LV2Resources.h>
#endif

TEST ("own LV2 (0199, layer 7, piece 5c, step 9): the LV2 standard's descriptions Kalibre carries are JUCE's, bundle for bundle, file for file, byte for byte")
{
    const auto lineOf = [] (const std::string& name, const std::string& text) { return name + " " + std::to_string (text.size()) + " " + kal::testing::references::fingerprint (text); };
    std::map<std::string, std::string> owns;
    for (const auto& b : kal::lv2bundles::all())
        for (const auto& r : b.contents) owns[std::string (b.name) + "/" + r.name] = r.contents;
    std::vector<std::string> ours { "bundles " + std::to_string (kal::lv2bundles::all().size()) };
    for (const auto& [name, text] : owns) ours.push_back (lineOf (name, text));
   #if KALIBRE_TESTS_ASK_JUCE
    std::map<std::string, std::string> juces;
    for (const auto& b : juce::lv2::Bundle::getAllBundles())
        for (const auto& r : b.contents) juces[std::string (b.name) + "/" + r.name] = r.contents;
    CHECK_EQ (juces.size(), (size_t) 74);
    std::vector<std::string> theirs { "bundles " + std::to_string (juce::lv2::Bundle::getAllBundles().size()) };
    for (const auto& [name, text] : juces) theirs.push_back (lineOf (name, text));
    kal::testing::references::keepText ("lv2/bundles.txt", kal::testing::references::joined (theirs));
   #endif
    CHECK_EQ (owns.size(), (size_t) 74);
    CHECK_EQ (kal::testing::references::differingWords ("lv2/bundles.txt", ours), 0);
}
