// Kalibre's own LV2 hosting (stage 6, decision 0199 layer 4;
// docs/framework/lv2-host.md), held against JUCE's: Kalibre Test Plugin, built
// as an LV2 here and never installed, found and described both ways. JUCE's
// LV2 hosting is built on the Mac too, for these tests only.
#include "Check.h"
#include "Lv2Host.h"
#include "OwnPlugins.h"
#include "PluginApart.h"
#include "PluginManager.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>
#include <functional>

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
    const auto mine = withLv2Path (folder, [] { return lv2::findFiles(); });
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

    // Described from its bundle and from its URI, every field as JUCE's.
    for (const kf::String id : { bundle, kf::String ("urn:kalibre:testplugin") })
    {
        const auto own = withLv2Path (folder, [&] { return lv2::describe (id); });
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
            CHECK (lv2::stillExists (own[0]));
            CHECK (lv2::needsRescanning (own[0]));
        }
    }
    kf::plugins::Description gone;
    gone.fileOrIdentifier = "urn:kalibre:nothing-here";
    CHECK (! lv2::stillExists (gone));
    CHECK (lv2::describe ("urn:kalibre:nothing-here").empty());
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
    const auto all = withLv2Path (folder, [] { return lv2::describe (bundle); });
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

std::unique_ptr<juce::AudioPluginInstance> byKalibre (const kf::plugins::Description& d = described())
{
    kf::String error;
    auto p = lv2::create (d, rate, block, error);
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
    CHECK (lv2::create (gone, rate, block, ownError) == nullptr);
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

TEST ("own LV2 (0199, layer 4): opened by default with Kalibre's own hosting, KALIBRE_JUCE_HOSTING=lv2 brings JUCE's back; apart, in its helper, Kalibre's nulls against JUCE's")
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
    for (const char* asked : { (const char*) nullptr, "lv2", "on" })
    {
        if (asked != nullptr) ::setenv ("KALIBRE_JUCE_HOSTING", asked, 1); else ::unsetenv ("KALIBRE_JUCE_HOSTING");
        CHECK_EQ (lv2::chosen(), asked == nullptr);
        PluginManager pm;
        juce::String error;
        auto p = withLv2Path (folder, [&] { return pm.create (ref, rate, block, error); });
        std::printf ("  %s: %s\n", asked != nullptr ? asked : "by default",
                     p == nullptr ? ("not opened: " + error).toRawUTF8() : lv2::isOwn (*p) ? "Kalibre's hosting" : "JUCE's hosting");
        if (asked == nullptr) CHECK (p != nullptr && lv2::isOwn (*p));
        else
        {
            CHECK (p == nullptr || ! lv2::isOwn (*p));
           #if JUCE_LINUX
            CHECK (p != nullptr);   // JUCE's LV2 hosting is Kalibre's on Linux only
           #endif
        }
    }
    if (had != nullptr) ::setenv ("KALIBRE_JUCE_HOSTING", was.c_str(), 1); else ::unsetenv ("KALIBRE_JUCE_HOSTING");

    // Apart: the helper told which hosting to use, as for VST3s; Kalibre's there against JUCE's here.
    const auto deadline = PluginApart::deadlineMicros.load();
    PluginApart::rule() = [&] (const PluginRef& r) { return r.identifier == ref.identifier; };
    PluginApart::deadlineMicros = 30'000'000;
    {
        PluginManager pm;
        lv2::choose (true);
        juce::String error;
        auto apart = withLv2Path (folder, [&] { return pm.create (ref, rate, block, error); });
        lv2::choose ({});
        auto* b = dynamic_cast<PluginApart*> (apart.get());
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
                const auto x = play (*juce, setUp), y = play (*b, setUp);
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
#endif
