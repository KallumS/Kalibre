// Kalibre's own LV2 hosting (stage 6, decision 0199 layer 4;
// docs/framework/lv2-host.md), held against JUCE's: Kalibre Test Plugin, built
// as an LV2 here and never installed, found and described both ways. JUCE's
// LV2 hosting is built on the Mac too, for these tests only.
#include "Check.h"
#include "MadeDevice.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Editors.h"
#include "Lv2Host.h"
#include "Lv2Ui.h"
#include "OwnPlugins.h"
#include "PluginApart.h"
#include "OwnProcessor.h"
#include "PluginManager.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>

#if defined (KALIBRE_TEST_LV2) && JUCE_PLUGINHOST_LV2
 #include "PicturesJuce.h"   // the plug-in pictures, with JUCE images (an API move)
 #include <dlfcn.h>
 #if KF_MAC
  #include <objc/message.h>
  #include <objc/runtime.h>
 #endif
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

#if defined (KALIBRE_TEST_LV2) && JUCE_PLUGINHOST_LV2
using namespace kal;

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

juce::String xmlOf (juce::PluginDescription d)
{
    d.lastInfoUpdateTime = {};
    return d.createXml()->toString();
}

const kf::String bundle = kf::File (KALIBRE_TEST_LV2).getFullPathName();
const std::string folder = kf::File (KALIBRE_TEST_LV2).getParentDirectory().getFullPathName().toStdString();
} // namespace

TEST ("own LV2 (0199, layer 4): Kalibre Test Plugin is found and described as JUCE's LV2 scan finds and describes it")
{
    // Found: its bundle, once for each plug-in in it, among every one in the usual places.
    const auto mine = withLv2Path (folder, [] { return lv2::findFiles (*lv2::newWorld()); });
    CHECK (std::find (mine.begin(), mine.end(), bundle) != mine.end());
    const auto theirs = withLv2Path (folder, []
    {
        juce::LV2PluginFormat format;
        return format.searchPathsForPlugins (format.getDefaultLocationsToSearch(), true, false);
    });
    std::vector<kf::String> theirsOwn;
    for (auto& f : theirs) theirsOwn.push_back (kf::String (f.toStdString()));
    CHECK_EQ (mine, theirsOwn);
    std::printf ("  %d found both ways\n", (int) mine.size());

    CHECK (lv2::mightBe (bundle));
    CHECK (lv2::mightBe ("urn:kalibre:testplugin"));
    CHECK (lv2::mightBe ("https://example.com/plugin"));
    CHECK (! lv2::mightBe ("/usr/lib/thing.so"));

    // Described from its bundle and from its URI, every field as JUCE's (each in a world of its
    // own, as each JUCE format has its own).
    const auto world = withLv2Path (folder, [] { return lv2::newWorld(); });
    for (const kf::String id : { bundle, kf::String ("urn:kalibre:testplugin") })
    {
        const auto own = withLv2Path (folder, [&] { return lv2::describe (*lv2::newWorld(), id); });
        juce::OwnedArray<juce::PluginDescription> found;
        withLv2Path (folder, [&]
        {
            juce::LV2PluginFormat format;
            format.findAllTypesForFile (found, juce::String (id.toStdString()));
            return 0;
        });
        CHECK_EQ ((int) own.size(), found.size());
        CHECK_EQ ((int) own.size(), 1);
        for (int i = 0; i < juce::jmin ((int) own.size(), found.size()); ++i)
        {
            CHECK_EQ (xmlOf (toJuce (own[(size_t) i])), xmlOf (*found[i]));
            std::printf ("  %s\n", xmlOf (*found[i]).toRawUTF8());
        }
        if (! own.empty())
        {
            CHECK_EQ (own[0].fileOrIdentifier, kf::String ("urn:kalibre:testplugin"));
            CHECK_EQ (own[0].name, kf::String ("Kalibre Test Plugin"));
            CHECK_EQ (own[0].manufacturerName, kf::String ("Kalibre"));
            CHECK (lv2::stillExists (*world, own[0]));
            CHECK (lv2::needsRescanning (own[0]));
        }
    }
    kf::plugins::Description gone;
    gone.fileOrIdentifier = "urn:kalibre:nothing-here";
    CHECK (! lv2::stillExists (*world, gone));
    CHECK (lv2::describe (*world, "urn:kalibre:nothing-here").empty());
}

// JUCE's LV2 format reads lilv's world once, as it's made: a plug-in manager's (its format
// manager holds it) knows what was in LV2_PATH and the usual places then, and what it loads
// itself, nothing another manager loaded. Build 882's Linux scan test found the test bundle in
// a later manager's list (loaded by these tests, in Kalibre's one world), not in JUCE's.
TEST ("own LV2 (0199, layer 4): each plug-in manager has its own LV2 world, as JUCE's: what another loaded isn't in its list, and LV2_PATH is read when it's made")
{
    const auto empty = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("Kalibre no LV2s");
    empty.createDirectory();
    const auto nothing = empty.getFullPathName().toStdString();
    const auto has = [] (const std::vector<kf::String>& v) { return std::find (v.begin(), v.end(), bundle) != v.end(); };
    const auto juces = []
    {
        juce::LV2PluginFormat format;
        std::vector<kf::String> out;
        for (auto& f : format.searchPathsForPlugins (format.getDefaultLocationsToSearch(), true, false)) out.push_back (kf::String (f.toStdString()));
        return out;
    };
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
        const auto theirs = withLv2Path (path, juces);
        const auto own = withLv2Path (path, mine);
        std::printf ("  LV2_PATH %s: %d found by JUCE's, %d by Kalibre's; the test plug-in %s and %s\n", path == folder ? "the test plug-in's" : "empty",
                     (int) theirs.size(), (int) own.size(), has (theirs) ? "found" : "not found", has (own) ? "found" : "not found");
        CHECK_EQ (has (theirs), there);
        CHECK (own == theirs);
       #if KF_LINUX
        const auto listed = withLv2Path (path, managers);
        std::printf ("    a new plug-in manager would look at %d, the test plug-in %s\n", (int) listed.size(), has (listed) ? "among them" : "not");
        CHECK (listed == theirs);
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

// In a world of its own made with the test plug-in's folder in LV2_PATH, as JUCE's format above.
testing::Made byKalibre (const kf::plugins::Description& d = described())
{
    kf::String error;
    testing::Made p = lv2::create (withLv2Path (folder, [] { return lv2::newWorld(); }), d, rate, block, error);
    if (p == nullptr) std::printf ("    Kalibre couldn't make it: %s\n", error.toStdString().c_str());
    return p;
}

// A parameter by its name: an LV2 lists them in an order of its own (the bypass, then by URI).
juce::AudioProcessorParameter* named (juce::AudioPluginInstance& p, const char* name)
{
    for (auto* q : p.getParameters())
        if (q->getName (64) == name) return q;
    return nullptr;
}

// A program by its name: JUCE's LV2 hosting numbers them by where lilv put each in memory,
// so not the same from one opening to the next (even JUCE's own); Kalibre's in order of
// their URIs.
void chooseProgram (juce::AudioPluginInstance& p, const char* name)
{
    for (int i = 0; i < p.getNumPrograms(); ++i)
        if (p.getProgramName (i) == name) { p.setCurrentProgram (i); return; }
    CHECK (false);
}

// A play head moving on by each block, as a song's does.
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

struct Played
{
    juce::AudioBuffer<float> audio;
    std::vector<std::tuple<int, int, int, int>> midi;   // block, sample, note, velocity (0: off)
};

using SetUp = std::function<void (juce::AudioPluginInstance&)>;

// A second of it: a quiet sine in, chords, its knobs moved now and then, a controller
// message among the notes, the song moving on (as the VST3 tests play it).
// Something done to it while it plays, before block k.
using During = std::function<void (juce::AudioPluginInstance&, int k)>;

Played play (juce::AudioPluginInstance& p, const SetUp& setUp = {}, const During& during = {}, int blocks = (int) (rate / block))
{
    if (setUp) setUp (p);
    p.prepareToPlay (rate, block);
    Head head;
    p.setPlayHead (&head);
    const int channels = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    Played out;
    out.audio.setSize (channels, blocks * block);
    juce::AudioBuffer<float> b (channels, block);
    auto* gain = named (p, "Gain");
    auto* mode = named (p, "Mode");
    auto* invert = named (p, "Invert");
    CHECK (gain != nullptr && mode != nullptr && invert != nullptr);
    for (int k = 0; k < blocks; ++k)
    {
        b.clear();
        for (int ch = 0; ch < juce::jmin (2, channels); ++ch)
            for (int i = 0; i < block; ++i) b.setSample (ch, i, 0.25f * (float) std::sin ((k * block + i) * 0.01 * (ch + 1)));
        for (int ch = 2; ch < p.getTotalNumInputChannels(); ++ch)   // the sidechain: left and right not the same
            for (int i = 0; i < block; ++i) b.setSample (ch, i, 0.125f * (float) std::cos ((k * block + i) * 0.003 * (ch - 1)));
        juce::MidiBuffer midi;
        if (k % 30 == 0) for (int n : { 60, 64, 67 }) midi.addEvent (juce::MidiMessage::noteOn (1, n + k / 30, (juce::uint8) (90 + k % 7)), 13 + n % 5);
        if (k % 30 == 20) for (int n : { 60, 64, 67 }) midi.addEvent (juce::MidiMessage::noteOff (1, n + k / 30), 101);
        if (k % 17 == 3) midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, k % 128), 7);
        if (gain != nullptr && k % 25 == 10) gain->setValue ((float) (0.3 + 0.2 * std::sin (k * 0.1)));
        if (mode != nullptr && k == blocks / 2) mode->setValue (1.0f);   // Half
        if (invert != nullptr && k == blocks / 3) invert->setValue (1.0f);
        if (during) during (p, k);
        p.processBlock (b, midi);
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (msg.isNoteOnOrOff()) out.midi.emplace_back (k, m.samplePosition, msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0);
        }
        for (int ch = 0; ch < channels; ++ch) out.audio.copyFrom (ch, k * block, b, ch, 0, block);
        head.sample += block;
    }
    p.releaseResources();
    p.setPlayHead (nullptr);
    return out;
}

double leftAfterCancelling (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return 1e9;
    double most = 0;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            most = juce::jmax (most, std::abs ((double) a.getSample (c, i) + (double) -b.getSample (c, i)));
    return most;
}

int samplesThatDiffer (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return -1;
    int n = 0;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            if (a.getSample (c, i) != b.getSample (c, i)) ++n;
    return n;
}

// Its parameters' groups and names, as a host files them.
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

// Played both ways: the same sound, bit for bit, and the same MIDI out and latency.
void nullsBothWays (const char* what, const SetUp& setUp = {}, const During& during = {})
{
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    CHECK (lv2::isOwn (*own));
    CHECK (! lv2::isOwn (*juce));
    const auto a = play (*juce, setUp, during), b = play (*own, setUp, during);
    const double left = leftAfterCancelling (a.audio, b.audio);
    std::printf ("  %s: %d channels, %d samples, %d differ; what's left cancelling: %g; loudest %.3f; %d MIDI out both ways; latency %d and %d\n",
                 what, a.audio.getNumChannels(), a.audio.getNumSamples() * a.audio.getNumChannels(), samplesThatDiffer (a.audio, b.audio), left,
                 a.audio.getMagnitude (0, a.audio.getNumSamples()), (int) a.midi.size(), juce->getLatencySamples(), own->getLatencySamples());
    CHECK_EQ (left, 0.0);
    CHECK_EQ (samplesThatDiffer (a.audio, b.audio), 0);
    CHECK (a.audio.getMagnitude (0, a.audio.getNumSamples()) > 0.01f);   // it played something
    CHECK (a.midi == b.midi);
    CHECK (! a.midi.empty());
    CHECK_EQ (juce->getLatencySamples(), own->getLatencySamples());
}

void setLayout (juce::AudioPluginInstance& p, bool input, int bus)
{
    auto l = p.getBusesLayout();
    (input ? l.inputBuses : l.outputBuses).getReference (bus) = juce::AudioChannelSet::stereo();
    CHECK (p.setBusesLayout (l));
}
} // namespace

TEST ("own LV2 (0199, layer 4): the test plug-in opens, and JUCE's LV2 hosting plays it as it says; a plug-in not there isn't opened, in JUCE's words")
{
    const auto d = described();
    CHECK_EQ (d.fileOrIdentifier, kf::String ("urn:kalibre:testplugin"));
    auto p = byJuce (d);
    CHECK (p != nullptr);
    if (p != nullptr)
    {
        CHECK (named (*p, "Mode") != nullptr);
        const auto played = play (*p);
        std::printf ("  JUCE's: loudest %.3f, %d MIDI out\n", played.audio.getMagnitude (0, played.audio.getNumSamples()), (int) played.midi.size());
        CHECK (played.audio.getMagnitude (0, played.audio.getNumSamples()) > 0.01f);
        CHECK (! played.midi.empty());
        if (! played.midi.empty()) CHECK_EQ (std::get<2> (played.midi[0]), 60 + 12);   // an octave up
    }
    auto own = byKalibre (d);
    CHECK (own != nullptr);
    if (own != nullptr)
    {
        CHECK (lv2::isOwn (*own));
        CHECK_EQ (own->getName(), p != nullptr ? p->getName() : juce::String ("?"));
        CHECK_EQ (xmlOf (own->getPluginDescription()), p != nullptr ? xmlOf (p->getPluginDescription()) : juce::String());   // read when opened: its time aside
    }

    auto gone = d;
    gone.fileOrIdentifier = "urn:kalibre:nothing-here";
    kf::String ownError;
    CHECK (lv2::create (withLv2Path (folder, [] { return lv2::newWorld(); }), gone, rate, block, ownError) == nullptr);
    juce::String juceError;
    juce::LV2PluginFormat format;
    CHECK (format.createInstanceFromDescription (toJuce (gone), rate, block, juceError) == nullptr);
    std::printf ("  not there: \"%s\" and \"%s\"\n", ownError.toStdString().c_str(), juceError.toRawUTF8());
    CHECK_EQ (toJuce (ownError), juceError);
}

TEST ("own LV2 (0199, layer 4): sound, notes, MIDI out, controllers, knobs moved and the song's position null against JUCE's LV2 hosting")
{
    nullsBothWays ("as it comes");
}

TEST ("own LV2 (0199, layer 4): latency, a sidechain, a second output and its bypass null against JUCE's LV2 hosting")
{
    nullsBothWays ("300 samples late", [] (juce::AudioPluginInstance& p)
    {
        if (auto* q = named (p, "Latency")) q->setValue (1.0f);
    });
    nullsBothWays ("its sidechain on", [] (juce::AudioPluginInstance& p) { setLayout (p, true, 1); });
    nullsBothWays ("its second output on", [] (juce::AudioPluginInstance& p) { setLayout (p, false, 1); });
    nullsBothWays ("both on, 100 late", [] (juce::AudioPluginInstance& p)
    {
        setLayout (p, true, 1);
        setLayout (p, false, 1);
        if (auto* q = named (p, "Latency")) q->setValue (0.5f);
    });
    // Its bypass (its "enabled" port turned over) set while it plays, and off again; then
    // played bypassed by the host (as Kalibre's graph plays a bypassed plug-in).
    nullsBothWays ("bypassed a while", {}, [] (juce::AudioPluginInstance& p, int k)
    {
        CHECK (p.getBypassParameter() != nullptr);
        if (auto* q = p.getBypassParameter(); q != nullptr && (k == 40 || k == 120)) q->setValue (k == 40 ? 1.0f : 0.0f);
    });
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    juce::AudioBuffer<float> heard[2];
    int i = 0;
    for (auto* p : { juce.get(), own.get() })
    {
        p->prepareToPlay (rate, block);
        heard[i].setSize (2, 20 * block);
        juce::AudioBuffer<float> b (2, block);
        for (int k = 0; k < 20; ++k)
        {
            for (int s = 0; s < block; ++s)
            {
                b.setSample (0, s, 0.25f * (float) std::sin ((k * block + s) * 0.01));
                b.setSample (1, s, 0.1f);
            }
            juce::MidiBuffer midi;
            if (k == 2) midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 3);
            p->processBlockBypassed (b, midi);
            for (int ch = 0; ch < 2; ++ch) heard[i].copyFrom (ch, k * block, b, ch, 0, block);
        }
        p->releaseResources();
        ++i;
    }
    std::printf ("  played bypassed by the host: %d samples, %d differ\n", 2 * 20 * block, samplesThatDiffer (heard[0], heard[1]));
    CHECK_EQ (samplesThatDiffer (heard[0], heard[1]), 0);
}

TEST ("own LV2 (0199, layer 4): parameters, their words, groups, programs and buses are as JUCE's LV2 hosting gives them")
{
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    auto& a = juce->getParameters();
    auto& b = own->getParameters();
    std::printf ("  %d parameters, %d programs, %d checked\n", b.size(), own->getNumPrograms(), a.size());
    CHECK_EQ (a.size(), b.size());
    CHECK_EQ (a.size(), 7);
    for (int i = 0; i < juce::jmin (a.size(), b.size()); ++i)
    {
        auto* x = dynamic_cast<juce::HostedAudioProcessorParameter*> (a[i]);
        auto* y = dynamic_cast<juce::HostedAudioProcessorParameter*> (b[i]);
        std::printf ("    %d %s (%s): %d steps, default %g, %s\n", i, a[i]->getName (64).toRawUTF8(), x != nullptr ? x->getParameterID().toRawUTF8() : "",
                     a[i]->getNumSteps(), a[i]->getDefaultValue(), a[i]->getText (a[i]->getValue(), 64).toRawUTF8());
        CHECK_EQ (a[i]->getName (64), b[i]->getName (64));
        CHECK_EQ (a[i]->getName (3), b[i]->getName (3));
        CHECK_EQ (a[i]->getLabel(), b[i]->getLabel());
        CHECK_EQ (a[i]->getNumSteps(), b[i]->getNumSteps());
        CHECK_EQ (a[i]->isDiscrete(), b[i]->isDiscrete());
        CHECK_EQ (a[i]->isBoolean(), b[i]->isBoolean());
        CHECK_EQ (a[i]->isAutomatable(), b[i]->isAutomatable());
        CHECK_EQ (a[i]->getDefaultValue(), b[i]->getDefaultValue());
        CHECK_EQ (a[i]->getValue(), b[i]->getValue());
        CHECK_EQ (a[i]->getAllValueStrings(), b[i]->getAllValueStrings());
        CHECK_EQ (a[i]->getCurrentValueAsText(), b[i]->getCurrentValueAsText());
        for (float v : { 0.0f, 0.2f, 0.37f, 0.5f, 0.74f, 1.0f }) CHECK_EQ (a[i]->getText (v, 64), b[i]->getText (v, 64));
        for (const char* t : { "0", "0.5", "1.25", "2", "On", "Off", "Square", "Half", "300", "nonsense" })
            CHECK_EQ (a[i]->getValueForText (t), b[i]->getValueForText (t));
        if (x != nullptr && y != nullptr) CHECK_EQ (x->getParameterID(), y->getParameterID());
        CHECK (y != nullptr);
    }
    CHECK ((juce->getBypassParameter() != nullptr) == (own->getBypassParameter() != nullptr));
    if (juce->getBypassParameter() != nullptr && own->getBypassParameter() != nullptr)
        CHECK_EQ (juce->getBypassParameter()->getParameterIndex(), own->getBypassParameter()->getParameterIndex());
    const auto groups = groupsOf (juce->getParameterTree());
    std::printf ("%s", groups.toRawUTF8());
    CHECK_EQ (groupsOf (own->getParameterTree()), groups);
    CHECK (groups.contains ("[Tone"));

    CHECK_EQ (juce->getNumPrograms(), own->getNumPrograms());
    CHECK_EQ (juce->getNumPrograms(), 3);
    CHECK_EQ (juce->getCurrentProgram(), own->getCurrentProgram());
    juce::StringArray juceNames, ownNames;
    for (int i = 0; i < juce->getNumPrograms(); ++i) juceNames.add (juce->getProgramName (i));
    for (int i = 0; i < own->getNumPrograms(); ++i) ownNames.add (own->getProgramName (i));
    std::printf ("  programs: %s by JUCE's (this time), %s by Kalibre's\n", juceNames.joinIntoString (", ").toRawUTF8(), ownNames.joinIntoString (", ").toRawUTF8());
    CHECK_EQ (ownNames, (juce::StringArray { "Plain", "Quiet", "Loud" }));   // in order of their URIs
    juceNames.sort (false);
    ownNames.sort (false);
    CHECK_EQ (juceNames, ownNames);
    for (int i : { -1, juce->getNumPrograms() }) CHECK_EQ (juce->getProgramName (i), own->getProgramName (i));
    for (const bool in : { true, false })
    {
        CHECK_EQ (juce->getBusCount (in), own->getBusCount (in));
        for (int i = 0; i < juce::jmin (juce->getBusCount (in), own->getBusCount (in)); ++i)
        {
            std::printf ("  %s bus %d: %s, %s\n", in ? "input" : "output", i, juce->getBus (in, i)->getName().toRawUTF8(),
                         juce->getBus (in, i)->getCurrentLayout().getDescription().toRawUTF8());
            CHECK_EQ (juce->getBus (in, i)->getName(), own->getBus (in, i)->getName());
            CHECK (juce->getBus (in, i)->getCurrentLayout() == own->getBus (in, i)->getCurrentLayout());
            CHECK_EQ (juce->getBus (in, i)->isEnabledByDefault(), own->getBus (in, i)->isEnabledByDefault());
        }
    }
    // Layouts it takes and doesn't, as JUCE's.
    for (const auto& [ins, outs] : std::vector<std::pair<std::vector<int>, std::vector<int>>> {
             { { 2, 0 }, { 2, 0 } }, { { 2, 2 }, { 2, 2 } }, { { 0, 2 }, { 2, 0 } }, { { 1, 0 }, { 2, 0 } }, { { 2, 0 }, { 2, 1 } }, { { 2 }, { 2 } } })
    {
        juce::AudioProcessor::BusesLayout l;
        for (int n : ins) l.inputBuses.add (n == 0 ? juce::AudioChannelSet::disabled() : n == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        for (int n : outs) l.outputBuses.add (n == 0 ? juce::AudioChannelSet::disabled() : n == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        CHECK_EQ (juce->checkBusesLayoutSupported (l), own->checkBusesLayoutSupported (l));
    }
    CHECK_EQ (juce->acceptsMidi(), own->acceptsMidi());
    CHECK_EQ (juce->producesMidi(), own->producesMidi());
    CHECK_EQ (juce->getTailLengthSeconds(), own->getTailLengthSeconds());
    CHECK_EQ (juce->getLatencySamples(), own->getLatencySamples());

    // A program chosen: its name, the same knobs, and the same sound.
    chooseProgram (*juce, "Loud");
    chooseProgram (*own, "Loud");
    CHECK_EQ (juce->getProgramName (juce->getCurrentProgram()), own->getProgramName (own->getCurrentProgram()));
    for (int i = 0; i < juce::jmin (a.size(), b.size()); ++i) CHECK_EQ (a[i]->getValue(), b[i]->getValue());
    nullsBothWays ("program Loud", [] (juce::AudioPluginInstance& p) { chooseProgram (p, "Loud"); });
    nullsBothWays ("program Quiet, then a knob", [] (juce::AudioPluginInstance& p)
    {
        chooseProgram (p, "Quiet");
        if (auto* q = named (p, "Width")) q->setValue (0.8f);
    });
}

TEST ("own LV2 (0199, layer 4): a knob the plug-in turns itself reaches Kalibre as through JUCE's LV2 hosting")
{
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    struct Heard : juce::AudioProcessorListener
    {
        int index = -1;
        std::vector<float> values;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float v) override { if (i == index) values.push_back (v); }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    };
    Heard a, b;
    a.index = named (*juce, "Width") != nullptr ? named (*juce, "Width")->getParameterIndex() : -1;
    b.index = named (*own, "Width") != nullptr ? named (*own, "Width")->getParameterIndex() : -1;
    CHECK (a.index >= 0 && a.index == b.index);
    if (a.index < 0) return;
    juce->addListener (&a);
    own->addListener (&b);
    for (auto* p : { juce.get(), own.get() })
    {
        p->prepareToPlay (rate, block);
        juce::AudioBuffer<float> buffer (juce::jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), block);
        for (int k = 0; k < 4; ++k)
        {
            buffer.clear();
            juce::MidiBuffer midi;
            if (k == 1) midi.addEvent (juce::MidiMessage::noteOn (1, 127, (juce::uint8) 100), 10);
            p->processBlock (buffer, midi);
        }
    }
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    const float wa = juce->getParameters()[a.index]->getValue(), wb = own->getParameters()[b.index]->getValue();
    std::printf ("  Width now %.4f and %.4f; Kalibre told %d and %d times, last %.4f and %.4f\n", wa, wb, (int) a.values.size(), (int) b.values.size(),
                 a.values.empty() ? -1.0f : a.values.back(), b.values.empty() ? -1.0f : b.values.back());
    CHECK_EQ (wb, wa);
    CHECK (std::abs (wa - 100.0f / 127.0f) < 0.01f);
    CHECK (! a.values.empty());
    CHECK (! b.values.empty() && ! a.values.empty() && b.values.back() == a.values.back());
    juce->removeListener (&a);
    own->removeListener (&b);
    juce->releaseResources();
    own->releaseResources();
}

TEST ("own LV2 (0199, layer 4): a state kept by either hosting opens in the other, the same")
{
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    // Knobs turned and played (an LV2 hears a property's new value in its next block), then kept.
    auto turn = [] (juce::AudioPluginInstance& p)
    {
        if (auto* q = named (p, "Gain")) q->setValue (0.61f);
        if (auto* q = named (p, "Mode")) q->setValue (0.5f);
        if (auto* q = named (p, "Latency")) q->setValue (0.5f);
        if (auto* q = named (p, "Brightness")) q->setValue (0.13f);
        if (auto* q = p.getBypassParameter()) q->setValue (0.0f);
        p.prepareToPlay (rate, block);
        juce::AudioBuffer<float> buffer (juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
        for (int k = 0; k < 3; ++k)
        {
            juce::MidiBuffer midi;
            buffer.clear();
            p.processBlock (buffer, midi);
        }
        p.releaseResources();
    };
    turn (*juce);
    turn (*own);
    juce::MemoryBlock fromJuce, fromOwn;
    juce->getStateInformation (fromJuce);
    own->getStateInformation (fromOwn);
    std::printf ("  states: %d bytes kept by JUCE's hosting, %d by Kalibre's, %s\n", (int) fromJuce.getSize(), (int) fromOwn.getSize(),
                 fromJuce == fromOwn ? "the same" : "different");
    CHECK (fromJuce == fromOwn);   // the same bytes: a song saved either way is the same file
    juce::MemoryBlock untouched;
    if (auto fresh = byKalibre()) fresh->getStateInformation (untouched);
    CHECK (! (untouched == fromOwn));   // what was turned is in it

    // Each opened in a fresh one of the other: its knobs as the other's, and the same sound.
    auto ownFresh = byKalibre();
    auto juceFresh = byJuce();
    CHECK (ownFresh != nullptr && juceFresh != nullptr);
    if (ownFresh == nullptr || juceFresh == nullptr) return;
    ownFresh->setStateInformation (fromJuce.getData(), (int) fromJuce.getSize());
    juceFresh->setStateInformation (fromOwn.getData(), (int) fromOwn.getSize());
    for (int i = 0; i < juce::jmin (ownFresh->getParameters().size(), juceFresh->getParameters().size()); ++i)
        CHECK_EQ (ownFresh->getParameters()[i]->getValue(), juceFresh->getParameters()[i]->getValue());
    juce::MemoryBlock again, againJuce;
    ownFresh->getStateInformation (again);
    juceFresh->getStateInformation (againJuce);
    CHECK (again == againJuce);
    CHECK (again == fromJuce);   // kept again as it was given
    const auto a = play (*juceFresh), b = play (*ownFresh);
    std::printf ("  opened the other way: %d samples, %d differ; latency %d and %d\n", a.audio.getNumSamples() * a.audio.getNumChannels(),
                 samplesThatDiffer (a.audio, b.audio), juceFresh->getLatencySamples(), ownFresh->getLatencySamples());
    CHECK_EQ (leftAfterCancelling (a.audio, b.audio), 0.0);
    CHECK_EQ (juceFresh->getLatencySamples(), ownFresh->getLatencySamples());
    CHECK_EQ (ownFresh->getLatencySamples(), 100);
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
    if (auto xml = toJuce (d).createXml()) ref.description = xml->toString().toStdString();

    const char* had = std::getenv ("KALIBRE_JUCE_HOSTING");
    const std::string was = had != nullptr ? had : "";
    const auto rule = PluginApart::rule();
    PluginApart::rule() = [] (const PluginRef&) { return false; };
    for (const char* asked : { (const char*) nullptr, "lv2", "on", "a test" })
    {
        const bool testAsks = asked != nullptr && std::string (asked) == "a test";
        if (asked != nullptr && ! testAsks) ::setenv ("KALIBRE_JUCE_HOSTING", asked, 1); else ::unsetenv ("KALIBRE_JUCE_HOSTING");
        lv2::choose (testAsks ? std::optional<bool> (false) : std::nullopt);
        CHECK_EQ (lv2::chosen(), ! testAsks);
        // The manager made with the test plug-in's folder in LV2_PATH, as one that scanned it
        // would have been (its LV2 worlds, JUCE's and Kalibre's, are read as it's made).
        const auto pm = withLv2Path (folder, [] { return std::make_unique<PluginManager>(); });
        juce::String error;
        auto p = withLv2Path (folder, [&] { return testing::create (*pm, ref, rate, block, error); });
        std::printf ("  %s: %s\n", asked != nullptr ? asked : "by default",
                     p == nullptr ? ("not opened: " + error).toRawUTF8() : lv2::isOwn (*p) ? "Kalibre's hosting" : "JUCE's hosting");
        if (! testAsks) CHECK (p != nullptr && lv2::isOwn (*p));
        else
        {
            CHECK (p == nullptr || ! lv2::isOwn (*p));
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
        juce::String error;
        auto apart = withLv2Path (folder, [&] { return testing::create (*pm, ref, rate, block, error); });
        lv2::choose ({});
        auto* b = kfOf<PluginApart> (apart.get());
        CHECK (b != nullptr);
        if (b == nullptr) std::printf ("    apart: %s\n", error.toRawUTF8());
        if (b != nullptr)
        {
            CHECK (b->hostedByKalibre());
            auto juce = byJuce();
            CHECK (juce != nullptr);
            for (auto setUp : std::vector<SetUp> { {}, [] (juce::AudioPluginInstance& p)
                 {
                     if (auto* q = named (p, "Latency")) q->setValue (1.0f);
                     chooseProgram (p, "Quiet");
                 } })
            {
                if (juce == nullptr) break;
                const auto x = play (*juce, setUp), y = play (*apart, setUp);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);   // a latency the plug-in changed, passed on
                std::printf ("  apart: %d samples, %d differ; what's left cancelling: %g; %d MIDI out both ways; latency %d and %d\n",
                             x.audio.getNumSamples() * x.audio.getNumChannels(), samplesThatDiffer (x.audio, y.audio), leftAfterCancelling (x.audio, y.audio),
                             (int) x.midi.size(), juce->getLatencySamples(), b->getLatencySamples());
                CHECK_EQ (leftAfterCancelling (x.audio, y.audio), 0.0);
                CHECK (x.audio.getMagnitude (0, x.audio.getNumSamples()) > 0.01f);
                CHECK (x.midi == y.midi);
                CHECK_EQ (juce->getLatencySamples(), b->getLatencySamples());
            }
        }
    }
    PluginApart::rule() = rule;
    PluginApart::deadlineMicros = deadline;
}
//==============================================================================
// Its window (0199, layer 4): the test plug-in's own (a JUCE editor, in an LV2 UI) shown
// by Kalibre's own LV2 hosting and by JUCE's, side by side. What each hosting gives the
// window and asks of it is watched where it meets the window: the window's descriptor (the
// one both hostings open, from the same library) is wrapped while a test runs, each call
// noted (which hosting's window it was for), then passed on.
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
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    return done();
}
void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

testing::Shown openWindow (juce::AudioPluginInstance& p, int host)
{
    spy::current = host;
    return testing::openWindow (p);
}

// Somewhere on the screen for a window, as a host's window would be (a picture is cut to it).
// On the Mac it's shown without the system's opening animation: while a window opens, the
// Mac draws it a little smaller and growing for about 200 ms, and now and then one of the two
// (seen only in JUCE's) is left showing the last of those frames, a hair too wide (its edges
// blended, its words a pixel to the left), until something in it is drawn again.
struct Shown : juce::Component
{
    Shown (int x, int y, juce::Component& shown)
    {
        setOpaque (true);
        setBounds (x, y, 760, 640);
        addToDesktop (0);
       #if KF_MAC
        if (auto* peer = getPeer())   // [window setAnimationBehavior: NSWindowAnimationBehaviorNone]
            if (auto* window = reinterpret_cast<void* (*) (void*, SEL)> (objc_msgSend) (peer->getNativeHandle(), sel_registerName ("window")))
                reinterpret_cast<void (*) (void*, SEL, long)> (objc_msgSend) (window, sel_registerName ("setAnimationBehavior:"), 2);
       #endif
        setVisible (true);
        // Put where it goes before it's in the window: JUCE's LV2 window on Linux (its
        // XEmbedComponent) is placed as it goes into a window, and follows only its own
        // moves, not its editor's (until the plug-in's window moves or resizes), so one moved
        // after could be left 20 up and left of it: about what Build 882's Linux pictures differed by.
        shown.setTopLeftPosition (20, 20);
        addAndMakeVisible (shown);
    }
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::darkslategrey); }
};

int differingPixels (const juce::Image& a, const juce::Image& b)
{
    if (! a.isValid() || ! b.isValid() || a.getBounds() != b.getBounds()) return 1 << 30;
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) ++n;
    return n;
}

// Where two windows go side by side, as far apart as the screen lets them, each plug-in's
// window on it (in a Shown, 20 in from its top left): CI's Mac's screen is 1024 by 768,
// and the second at 880 across had most of its plug-in's window off it.
std::pair<juce::Point<int>, juce::Point<int>> sideBySide (int width, int height)
{
    auto area = juce::Rectangle<int> (0, 0, 1600, 1000);
    if (const auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) area = d->userArea;
    const int y = std::max (area.getY(), std::min (120, area.getBottom() - height - 60));
    const int xa = std::max (area.getX(), std::min (100, area.getRight() - 2 * width - 100));
    const int xb = std::max (xa + width + 40, std::min (xa + 780, area.getRight() - width - 60));
    return { { xa, y }, { xb, y } };
}

// What a picture is: blank or not, its commonest colour and how much of it that is.
std::string describedPicture (const juce::Image& p)
{
    if (! p.isValid()) return "none";
    std::map<juce::uint32, int> counts;
    for (int y = 0; y < p.getHeight(); ++y)
        for (int x = 0; x < p.getWidth(); ++x) ++counts[p.getPixelAt (x, y).getARGB()];
    const auto most = std::max_element (counts.begin(), counts.end(), [] (const auto& l, const auto& r) { return l.second < r.second; });
    char text[160];
    std::snprintf (text, sizeof text, "%s%d colours, most %08x (%d%%)", pictures::looksBlank (p) ? "blank, " : "", (int) counts.size(),
                   (unsigned) most->first, most->second * 100 / std::max (1, p.getWidth() * p.getHeight()));
    return text;
}

// Where two pictures of one size differ, said so a CI log tells what went wrong: the box
// the differing pixels are in, each picture described, a few pixels of each, and the shift
// of the second (up to 24 each way) that matches the first best.
void sayWhereTheyDiffer (const juce::Image& a, const juce::Image& b)
{
    std::printf ("    JUCE's: %s\n    Kalibre's: %s\n", describedPicture (a).c_str(), describedPicture (b).c_str());
    if (! a.isValid() || ! b.isValid() || a.getBounds() != b.getBounds()) return;
    juce::Rectangle<int> box;
    bool any = false;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
            {
                const juce::Rectangle<int> one (x, y, 1, 1);
                box = any ? box.getUnion (one) : one;
                any = true;
            }
    if (! any) return;
    std::printf ("    they differ from %d,%d to %d,%d\n", box.getX(), box.getY(), box.getRight() - 1, box.getBottom() - 1);
    const int w = a.getWidth(), h = a.getHeight();
    for (const auto& [x, y] : std::vector<std::pair<int, int>> { { 1, 1 }, { w / 2, 20 }, { w / 2, h / 2 }, { 10, h / 2 }, { w - 2, h - 2 },
                                                                  { box.getX(), box.getY() }, { box.getCentreX(), box.getCentreY() } })
        std::printf ("    at %d,%d: %08x and %08x\n", x, y, (unsigned) a.getPixelAt (x, y).getARGB(), (unsigned) b.getPixelAt (x, y).getARGB());
    const juce::Image::BitmapData pa (a, juce::Image::BitmapData::readOnly), pb (b, juce::Image::BitmapData::readOnly);
    int bestX = 0, bestY = 0, bestDiffer = 1 << 30, sampled = 0;
    for (int dy = -24; dy <= 24; ++dy)
        for (int dx = -24; dx <= 24; ++dx)
        {
            int n = 0;
            sampled = 0;
            for (int y = 24; y < h - 24; y += 3)
                for (int x = 24; x < w - 24; x += 3, ++sampled)
                    if (pa.getPixelColour (x, y) != pb.getPixelColour (x + dx, y + dy)) ++n;
            if (n < bestDiffer) { bestDiffer = n; bestX = dx; bestY = dy; }
        }
    std::printf ("    Kalibre's is nearest JUCE's moved %d,%d: %d of %d pixels looked at differ then\n", bestX, bestY, bestDiffer, sampled);
}

// KALIBRE_OWN_PICTURES=<folder> keeps the pictures compared, as the own-hosting tests keep
// theirs (CI keeps Linux's and the Mac's).
void keepPictures (const juce::Image& juceOne, const juce::Image& ownOne, const juce::String& what)
{
    const auto folder = juce::SystemStats::getEnvironmentVariable ("KALIBRE_OWN_PICTURES", {});
    if (folder.isEmpty()) return;
    juce::File (folder).createDirectory();
    for (auto [img, name] : { std::pair (juceOne, "juce"), std::pair (ownOne, "own") })
        if (img.isValid())
        {
            const auto file = juce::File (folder).getChildFile ("LV2 " + juce::String (name) + what + ".png");
            file.deleteFile();
            if (auto out = file.createOutputStream()) juce::PNGImageFormat().writeImageToStream (img, *out);
        }
}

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
void playBlocks (juce::AudioPluginInstance& p, int blocks, int noteAt = -1)
{
    juce::AudioBuffer<float> buffer (juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
    for (int k = 0; k < blocks; ++k)
    {
        buffer.clear();
        juce::MidiBuffer midi;
        if (k == noteAt) midi.addEvent (juce::MidiMessage::noteOn (1, 127, (juce::uint8) 100), 10);
        p.processBlock (buffer, midi);
    }
}

struct Gestures : juce::AudioProcessorListener
{
    int index = -1, begun = 0, ended = 0;
    std::vector<float> values;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float v) override { if (i == index) values.push_back (v); }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int i) override { if (i == index) ++begun; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int i) override { if (i == index) ++ended; }
};
} // namespace

TEST ("own LV2 (0199, layer 4): its window is chosen, made and opened as JUCE's LV2 hosting does: the same things given it, the same size, resizable the same, drawn the same")
{
    spy::Watching watching;
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    CHECK (testing::hasWindow (*juce));
    CHECK_EQ (testing::hasWindow (*own), testing::hasWindow (*juce));
    auto a = openWindow (*juce, spy::juceHost);
    auto b = openWindow (*own, spy::ownHost);
    CHECK (! testing::generic (b.get()));   // its own window, not a stand-in panel
    const auto* ma = spy::lastMade (spy::juceHost);
    const auto* mb = spy::lastMade (spy::ownHost);
    CHECK (ma != nullptr && mb != nullptr);
    if (ma == nullptr || mb == nullptr) return;
    std::printf ("  made for %s: %s, bundle %s, scale %g, rate %g, %d features:", spy::hostNames[0], ma->pluginUri.c_str(), ma->bundlePath.c_str(),
                 (double) ma->scale, (double) ma->sampleRate, (int) ma->features.size());
    for (const auto& f : ma->features) std::printf (" %s", f.substr (f.find_last_of ("/#") + 1).c_str());
    std::printf ("\n  made for %s: %s, bundle %s, scale %g, rate %g, %d features\n", spy::hostNames[1], mb->pluginUri.c_str(), mb->bundlePath.c_str(),
                 (double) mb->scale, (double) mb->sampleRate, (int) mb->features.size());
    CHECK_EQ (mb->pluginUri, ma->pluginUri);
    CHECK_EQ (mb->bundlePath, ma->bundlePath);
    CHECK (mb->features == ma->features);
    CHECK_EQ (mb->scale, ma->scale);
    CHECK_EQ (mb->sampleRate, ma->sampleRate);
    CHECK (mb->widget != nullptr && ma->widget != nullptr);
    // Each port's number by its symbol, as JUCE's says it.
    for (const char* symbol : { "in", "out", "latency", "freeWheeling", "enabled", "nothing" })
        if (ma->portMap != nullptr && mb->portMap != nullptr)
            CHECK_EQ (mb->portMap->port_index (mb->portMap->handle, symbol), ma->portMap->port_index (ma->portMap->handle, symbol));

    std::printf ("  windows: JUCE's %dx%d%s; Kalibre's %dx%d%s\n", a->getWidth(), a->getHeight(), a.isResizable() ? ", resizable" : "",
                 b->getWidth(), b->getHeight(), b.isResizable() ? ", resizable" : "");
    CHECK_EQ (b->getWidth(), a->getWidth());
    CHECK_EQ (b->getHeight(), a->getHeight());
    CHECK (b.isResizable() == a.isResizable());
    CHECK (a.isResizable());   // it says it can resize itself
    const auto toldA = spy::of (spy::juceHost, spy::Event::resized), toldB = spy::of (spy::ownHost, spy::Event::resized);
    std::printf ("  told its size: %d and %d times, last %dx%d and %dx%d\n", (int) toldA.size(), (int) toldB.size(),
                 toldA.empty() ? 0 : toldA.back().w, toldA.empty() ? 0 : toldA.back().h, toldB.empty() ? 0 : toldB.back().w, toldB.empty() ? 0 : toldB.back().h);
    CHECK_EQ (toldB.size(), toldA.size());
    for (std::size_t i = 0; i < std::min (toldA.size(), toldB.size()); ++i) CHECK (toldB[i].w == toldA[i].w && toldB[i].h == toldA[i].h);

    // Shown: its scale given soon, as JUCE's gives it; drawn the same.
    {
        const auto [at, bt] = sideBySide (a->getWidth() + 40, a->getHeight() + 40);
        Shown wa (at.getX(), at.getY(), *a), wb (bt.getX(), bt.getY(), *b);
        CHECK (waitFor ([&] { return ! spy::of (spy::juceHost, spy::Event::scaled).empty() && ! spy::of (spy::ownHost, spy::Event::scaled).empty(); }));
        const auto sa = spy::of (spy::juceHost, spy::Event::scaled), sb = spy::of (spy::ownHost, spy::Event::scaled);
        std::printf ("  scale given: %d and %d times, %g and %g\n", (int) sa.size(), (int) sb.size(), sa.empty() ? -1.0 : (double) sa.back().scale,
                     sb.empty() ? -1.0 : (double) sb.back().scale);
        CHECK_EQ (sb.size(), sa.size());
        CHECK (! sa.empty() && ! sb.empty() && sb.back().scale == sa.back().scale);
        CHECK_EQ (b->getWidth(), a->getWidth());
        CHECK_EQ (b->getHeight(), a->getHeight());
        const auto picturesOf = [&] { return std::pair (juceImageOf (pictures::grabNative (*a)), juceImageOf (pictures::grabNative (*b))); };
        // Drawn the same, pixel for pixel, once both have drawn (the first run after a build
        // reads the screen slowly: up to 10 s given; the last pictures decide).
        waitFor ([&] { auto [x, y] = picturesOf(); return x.isValid() && ! pictures::looksBlank (x) && differingPixels (x, y) == 0; }, 10000);
        auto [x, y] = picturesOf();
        keepPictures (x, y, {});
        const auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        std::printf ("  pictures: %dx%d and %dx%d, %d pixels differ; JUCE's at %d,%d on the screen, Kalibre's at %d,%d; the screen %s, scale %g\n",
                     x.getWidth(), x.getHeight(), y.getWidth(), y.getHeight(), differingPixels (x, y), a->getScreenX(), a->getScreenY(), b->getScreenX(),
                     b->getScreenY(), screen != nullptr ? screen->userArea.toString().toRawUTF8() : "unknown", screen != nullptr ? screen->scale : 0.0);
        if (differingPixels (x, y) != 0) sayWhereTheyDiffer (x, y);
       #if KF_LINUX
        // Where each plug-in's own window is on the screen, and where its editor is.
        for (const auto& [m, e] : { std::pair (ma, a.get()), std::pair (mb, b.get()) })
        {
            int px = 0, py = 0, pw = 0, ph = 0;
            bool seen = false;
            lv2::native::windowOnScreen ((unsigned long) (uintptr_t) m->widget, px, py, pw, ph, seen);
            const double s = e->getPeer() != nullptr ? e->getPeer()->getPlatformScaleFactor() : 1.0;
            std::printf ("    %s plug-in's window at %d,%d, %dx%d%s; its editor at %d,%d\n", spy::hostNames[m->host], px, py, pw, ph, seen ? "" : " (not seen)",
                         (int) std::lround (e->getScreenX() * s), (int) std::lround (e->getScreenY() * s));
        }
       #endif
        if (x.isValid())   // the screen could be read
        {
            CHECK_EQ (differingPixels (x, y), 0);
            CHECK (! pictures::looksBlank (y));
        }
        wa.removeChildComponent (a.get());
        wb.removeChildComponent (b.get());
    }
}

TEST ("own LV2 (0199, layer 4): its window resized by Kalibre, and resizing itself, as through JUCE's LV2 hosting")
{
    spy::Watching watching;
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    auto a = openWindow (*juce, spy::juceHost);
    auto b = openWindow (*own, spy::ownHost);
    Shown wa (100, 120, *a), wb (100 + 780, 120, *b);
    waitFor ([&] { return ! spy::of (spy::juceHost, spy::Event::scaled).empty() && ! spy::of (spy::ownHost, spy::Event::scaled).empty(); });
    pump (100);
    const auto* ma = spy::lastMade (spy::juceHost);
    const auto* mb = spy::lastMade (spy::ownHost);
    CHECK (ma != nullptr && mb != nullptr && ma->resize != nullptr && mb->resize != nullptr);
    if (ma == nullptr || mb == nullptr || ma->resize == nullptr || mb->resize == nullptr) return;

    // What each step told the window of its size, and the sizes after.
    const auto step = [&] (const char* what, const std::function<void (juce::Component&, const spy::Made&)>& doIt)
    {
        const auto before = spy::events.size();
        doIt (*a, *ma);
        doIt (*b, *mb);
        pump (100);
        std::vector<std::pair<int, int>> told[2];
        for (std::size_t i = before; i < spy::events.size(); ++i)
            if (spy::events[i].kind == spy::Event::resized && spy::events[i].host >= 0) told[spy::events[i].host].push_back ({ spy::events[i].w, spy::events[i].h });
        int fa[2] {}, fb[2] {};
       #if KF_MAC
        lv2::native::frameSize (ma->widget, fa[0], fa[1]);
        lv2::native::frameSize (mb->widget, fb[0], fb[1]);
       #endif
        std::printf ("  %s: JUCE's %dx%d, Kalibre's %dx%d; its view %dx%d and %dx%d; told its size %d and %d times", what, a->getWidth(), a->getHeight(),
                     b->getWidth(), b->getHeight(), fa[0], fa[1], fb[0], fb[1], (int) told[0].size(), (int) told[1].size());
        if (! told[0].empty()) std::printf (", last %dx%d", told[0].back().first, told[0].back().second);
        std::printf ("\n");
        CHECK_EQ (b->getWidth(), a->getWidth());
        CHECK_EQ (b->getHeight(), a->getHeight());
        CHECK (told[1] == told[0]);
        CHECK (fb[0] == fa[0] && fb[1] == fa[1]);
    };
    const int w0 = a->getWidth(), h0 = a->getHeight();
    step ("made bigger by Kalibre", [] (juce::Component& e, const spy::Made&) { e.setSize (e.getWidth() + 61, e.getHeight() + 37); });
    CHECK (a->getWidth() == w0 + 61 && a->getHeight() == h0 + 37);
    step ("made smaller by Kalibre", [] (juce::Component& e, const spy::Made&) { e.setSize (e.getWidth() - 100, e.getHeight() - 50); });
    step ("asked for by the window", [] (juce::Component&, const spy::Made& m) { m.resize->ui_resize (m.resize->handle, 333, 222); });
    CHECK (a->getWidth() == 333 && a->getHeight() == 222);
   #if KF_MAC
    step ("its own view resized", [] (juce::Component&, const spy::Made& m) { lv2::native::setFrameSize (m.widget, 350, 260); });
    CHECK (a->getWidth() == 350 && a->getHeight() == 260);
   #endif
    wa.removeChildComponent (a.get());
    wb.removeChildComponent (b.get());
}

TEST ("own LV2 (0199, layer 4): a knob turned in its window reaches Kalibre's parameter, with its gesture, as through JUCE's LV2 hosting")
{
    spy::Watching watching;
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    juce::AudioPluginInstance* both[] { juce.get(), own.get() };
    testing::Shown windows[2];
    Gestures bypassHeard[2], gainHeard[2];
    for (int host : { 0, 1 })
    {
        auto& p = *both[host];
        p.prepareToPlay (rate, block);
        windows[host] = openWindow (p, host);
        bypassHeard[host].index = p.getBypassParameter() != nullptr ? p.getBypassParameter()->getParameterIndex() : -1;
        gainHeard[host].index = named (p, "Gain") != nullptr ? named (p, "Gain")->getParameterIndex() : -1;
        CHECK (bypassHeard[host].index >= 0 && gainHeard[host].index >= 0);
        p.addListener (&bypassHeard[host]);
        p.addListener (&gainHeard[host]);
    }
    pump (100);
    for (int host : { 0, 1 })
    {
        const auto* m = spy::lastMade (host);
        CHECK (m != nullptr && m->touch != nullptr && m->write != nullptr && m->portMap != nullptr);
        if (m == nullptr || m->touch == nullptr || m->write == nullptr || m->portMap == nullptr) return;
        const auto enabled = m->portMap->port_index (m->portMap->handle, "enabled");
        const auto control = m->portMap->port_index (m->portMap->handle, "in");
        // Held, turned (the plug-in's "enabled" off: bypassed), let go; Gain set as a window sets a property.
        m->touch->touch (m->touch->handle, enabled, true);
        const float off = 0.0f;
        m->write (m->controller, enabled, sizeof off, 0, &off);
        const auto set = patchSet (*m, "urn:kalibre:testplugin:gain", 1.5f);
        m->write (m->controller, control, (uint32_t) (set.size() * 4), m->map->map (m->map->handle, LV2_ATOM__eventTransfer), set.data());
        m->touch->touch (m->touch->handle, enabled, false);
        playBlocks (*both[host], 3);
    }
    pump (300);
    for (int host : { 0, 1 })
    {
        auto& p = *both[host];
        std::printf ("  %s: Bypass %.3f (told %d times, held %d, let go %d), Gain %.4f (told %d times)\n", spy::hostNames[host],
                     p.getBypassParameter() != nullptr ? p.getBypassParameter()->getValue() : -1.0f, (int) bypassHeard[host].values.size(),
                     bypassHeard[host].begun, bypassHeard[host].ended, named (p, "Gain") != nullptr ? named (p, "Gain")->getValue() : -1.0f,
                     (int) gainHeard[host].values.size());
    }
    CHECK (juce->getBypassParameter() != nullptr && own->getBypassParameter() != nullptr);
    if (juce->getBypassParameter() == nullptr || own->getBypassParameter() == nullptr) return;
    CHECK_EQ (own->getBypassParameter()->getValue(), juce->getBypassParameter()->getValue());
    CHECK_EQ (juce->getBypassParameter()->getValue(), 1.0f);   // its "enabled" off: bypassed
    CHECK_EQ (named (*own, "Gain")->getValue(), named (*juce, "Gain")->getValue());
    CHECK (std::abs (named (*juce, "Gain")->getValue() - 0.75f) < 1e-6f);   // 1.5 of 0..2
    CHECK (! bypassHeard[0].values.empty() && ! bypassHeard[1].values.empty() && bypassHeard[1].values.back() == bypassHeard[0].values.back());
    CHECK (! gainHeard[0].values.empty() && ! gainHeard[1].values.empty() && gainHeard[1].values.back() == gainHeard[0].values.back());
    CHECK_EQ (bypassHeard[1].begun, bypassHeard[0].begun);
    CHECK_EQ (bypassHeard[1].ended, bypassHeard[0].ended);
    CHECK_EQ (bypassHeard[0].begun, 1);
    CHECK_EQ (bypassHeard[0].ended, 1);
    for (int host : { 0, 1 })
    {
        both[host]->removeListener (&bypassHeard[host]);
        both[host]->removeListener (&gainHeard[host]);
        windows[host].reset();
        both[host]->releaseResources();
    }
}

TEST ("own LV2 (0199, layer 4): a knob turned in Kalibre, and what the plug-in sends, shows in its window as through JUCE's LV2 hosting")
{
    spy::Watching watching;
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    juce::AudioPluginInstance* both[] { juce.get(), own.get() };
    testing::Shown windows[2];
    for (int host : { 0, 1 })
    {
        both[host]->prepareToPlay (rate, block);
        windows[host] = openWindow (*both[host], host);
    }
    // Opened: every value told it, and its output ports'.
    CHECK (waitFor ([&] { return ! spy::distinctMessages (0).empty() && spy::distinctMessages (1).size() >= spy::distinctMessages (0).size(); }));
    pump (200);
    const auto opened = std::pair (spy::distinctMessages (0), spy::distinctMessages (1));
    std::printf ("  told when opened, by %s: %d messages:", spy::hostNames[0], (int) opened.first.size());
    for (const auto& m : opened.first) std::printf (" [%s]", m.c_str());
    std::printf ("\n  by %s: %d messages\n", spy::hostNames[1], (int) opened.second.size());
    CHECK (opened.second == opened.first);
    CHECK (opened.first.size() >= 7);   // its six properties and its bypass at least

    // Turned in Kalibre: told it.
    auto from = spy::events.size();
    for (auto* p : both)
    {
        named (*p, "Gain")->setValue (0.37f);
        p->getBypassParameter()->setValue (1.0f);
    }
    const auto toldOf = [&] (int host, const std::string& what)
    {
        const auto all = spy::distinctMessages (host, from);
        return std::find (all.begin(), all.end(), what) != all.end();
    };
    CHECK (waitFor ([&] { return toldOf (0, "port 8: patch:Set gain = 0.74") && toldOf (1, "port 8: patch:Set gain = 0.74"); }));
    CHECK (waitFor ([&] { return toldOf (0, "port 12: 0") && toldOf (1, "port 12: 0"); }));
    pump (100);
    std::vector<std::vector<uint8_t>> gainBytes[2];
    for (std::size_t i = from; i < spy::events.size(); ++i)
        if (const auto& e = spy::events[i]; e.kind == spy::Event::portEvent && e.host >= 0 && e.port == 8) gainBytes[e.host].push_back (e.bytes);
    std::printf ("  Gain turned: told %d and %d times, %d and %d bytes; %s; then: %d and %d messages\n", (int) gainBytes[0].size(), (int) gainBytes[1].size(),
                 gainBytes[0].empty() ? 0 : (int) gainBytes[0][0].size(), gainBytes[1].empty() ? 0 : (int) gainBytes[1][0].size(),
                 gainBytes[0] == gainBytes[1] ? "the same bytes" : "different bytes", (int) spy::distinctMessages (0, from).size(),
                 (int) spy::distinctMessages (1, from).size());
    for (int host : { 0, 1 })
    {
        std::printf ("    %s:", spy::hostNames[host]);
        for (const auto& m : spy::distinctMessages (host, from)) std::printf (" [%s]", m.c_str());
        std::printf ("\n");
    }
    CHECK (gainBytes[0] == gainBytes[1]);
    // The same messages. (In what order the first ones come depends, with JUCE's, on which of
    // its two timers comes first: the one sending what's changed, or the one giving it.)
    auto sortedA = spy::distinctMessages (0, from), sortedB = spy::distinctMessages (1, from);
    std::sort (sortedA.begin(), sortedA.end());
    std::sort (sortedB.begin(), sortedB.end());
    CHECK (sortedB == sortedA);

    // The plug-in sends its own (note 127 sets Width), from the audio thread: told the window too.
    for (auto* p : both) p->getBypassParameter()->setValue (0.0f);   // playing, not bypassed
    pump (100);
    from = spy::events.size();
    for (auto* p : both) playBlocks (*p, 4, 1);
    const auto widthTold = [&] (int host)
    {
        const auto all = spy::distinctMessages (host, from);
        return std::find (all.begin(), all.end(), "port 9: patch:Set width = 0.79") != all.end();   // its velocity, 100 of 127, as the plug-in keeps it
    };
    CHECK (waitFor ([&] { return widthTold (0) && widthTold (1); }));
    pump (100);
    std::vector<std::vector<uint8_t>> sent[2];
    for (std::size_t i = from; i < spy::events.size(); ++i)
        if (const auto& e = spy::events[i]; e.kind == spy::Event::portEvent && e.host >= 0 && e.port == 9) sent[e.host].push_back (e.bytes);
    std::printf ("  what it sent: %d and %d messages from its output port:", (int) sent[0].size(), (int) sent[1].size());
    for (std::size_t i = from; i < spy::events.size(); ++i)
        if (const auto& e = spy::events[i]; e.kind == spy::Event::portEvent && e.host == 0 && e.port == 9) std::printf (" [%s]", spy::inWords (e).c_str());
    std::printf ("\n");
    CHECK (sent[0] == sent[1]);
    CHECK (! sent[0].empty());
    CHECK (widthTold (0) && widthTold (1));
    for (int host : { 0, 1 })
    {
        windows[host].reset();
        both[host]->releaseResources();
    }
}

TEST ("own LV2 (0199, layer 4): its window closed and opened again, and made again with the plug-in (prepareToPlay), as JUCE's LV2 hosting does")
{
    spy::Watching watching;
    auto juce = byJuce();
    auto own = byKalibre();
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    juce::AudioPluginInstance* both[] { juce.get(), own.get() };
    const auto kinds = [] (int host, std::size_t from)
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
        testing::Shown windows[2];
        for (int host : { 0, 1 }) windows[host] = openWindow (*both[host], host);
        CHECK (! testing::generic (windows[1].get()));
        CHECK_EQ (windows[1]->getWidth(), windows[0]->getWidth());
        CHECK_EQ (windows[1]->getHeight(), windows[0]->getHeight());
        Shown wa (100, 120, *windows[0]), wb (100 + 780, 120, *windows[1]);
        pump (200);
        // Made again with the plug-in, into the same window.
        const auto* kept = windows[1].get();
        for (int host : { 0, 1 })
        {
            spy::current = host;
            both[host]->prepareToPlay (rate, block);
        }
        pump (200);
        CHECK (testing::activeWindow (*own) == kept);
        CHECK_EQ (windows[1]->getWidth(), windows[0]->getWidth());
        CHECK_EQ (windows[1]->getHeight(), windows[0]->getHeight());
        const auto* ma = spy::lastMade (0);
        const auto* mb = spy::lastMade (1);
        CHECK (ma != nullptr && mb != nullptr);
        if (ma != nullptr && mb != nullptr)
        {
            CHECK_EQ (mb->scale, ma->scale);
            CHECK_EQ (mb->sampleRate, ma->sampleRate);
            std::printf ("  made again: scale %g and %g, rate %g and %g\n", (double) ma->scale, (double) mb->scale, (double) ma->sampleRate, (double) mb->sampleRate);
        }
        playBlocks (*juce, 2);
        playBlocks (*own, 2);
        wa.removeChildComponent (windows[0].get());
        wb.removeChildComponent (windows[1].get());
        for (auto& w : windows) w.reset();
        pump (100);
        CHECK (testing::activeWindow (*juce) == nullptr && testing::activeWindow (*own) == nullptr);
        std::printf ("  round %d, JUCE's: %s; Kalibre's: %s; %d and %d made in all\n", round + 1, kinds (0, from).c_str(), kinds (1, from).c_str(),
                     (int) spy::of (0, spy::Event::made).size(), (int) spy::of (1, spy::Event::made).size());
        CHECK_EQ (kinds (1, from), kinds (0, from));
        CHECK_EQ (kinds (0, from), std::string ("made cleaned up made cleaned up "));
        for (auto* p : both) p->releaseResources();
    }
}

TEST ("own LV2 (0199, layer 4): the plug-in deleted with its window open: its window closed first, nothing crashes")
{
    spy::Watching watching;
    auto own = byKalibre();
    CHECK (own != nullptr);
    if (own == nullptr) return;
    own->prepareToPlay (rate, block);
    auto window = openWindow (*own, spy::ownHost);
    juce::Component::SafePointer<juce::Component> shown (window.get());
    {
        Shown backdrop (100, 120, *window);
        pump (200);
        playBlocks (*own, 2, 0);
        window.release();   // whoever showed it holds it only weakly now (as a window of Kalibre's own does)
        own.reset();
        CHECK (shown == nullptr);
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
// files in each, the same text to the byte.
#include "Lv2Bundles.h"
#include <juce_audio_processors_headless/format_types/juce_LV2Resources.h>

TEST ("own LV2 (0199, layer 7, piece 5c, step 9): the LV2 standard's descriptions Kalibre carries are JUCE's, bundle for bundle, file for file, byte for byte")
{
    std::map<std::string, std::string> juces, owns;
    for (const auto& b : juce::lv2::Bundle::getAllBundles())
        for (const auto& r : b.contents) juces[std::string (b.name) + "/" + r.name] = r.contents;
    for (const auto& b : kal::lv2bundles::all())
        for (const auto& r : b.contents) owns[std::string (b.name) + "/" + r.name] = r.contents;
    CHECK_EQ (juces.size(), (size_t) 74);
    CHECK_EQ (owns.size(), juces.size());
    int differ = 0;
    for (const auto& [name, text] : juces)
    {
        const auto it = owns.find (name);
        if (it == owns.end()) { ++differ; std::printf ("    Kalibre hasn't %s\n", name.c_str()); }
        else if (it->second != text) { ++differ; std::printf ("    %s differs (%zu bytes, JUCE's %zu)\n", name.c_str(), it->second.size(), text.size()); }
    }
    for (const auto& [name, text] : owns)
        if (juces.count (name) == 0) { ++differ; std::printf ("    JUCE hasn't %s\n", name.c_str()); }
    CHECK_EQ (differ, 0);
    CHECK_EQ (kal::lv2bundles::all().size(), juce::lv2::Bundle::getAllBundles().size());
}
