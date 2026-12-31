// Kalibre's own VST3 hosting (decision 0192, layer 6; docs/framework/vst3-host.md),
// proved against JUCE's: the same plug-in (Kalibre Test Plugin, which the build
// makes and never installs) played both ways, and one turned upside down and
// added to the other, must leave exact silence; its MIDI out, parameters,
// latency, programs and states must be the same too.
//
// Since 0199 layer 7, piece 8, step d, JUCE's hosting's answers are kept, a file per
// system, in Tests/App/References/hosting/ (KeptSound.h: its sound as a fingerprint
// of its samples, which the same samples alone give), and asked again while JUCE is
// here; Kalibre's hosting is held to them once JUCE has gone.
#include "Check.h"
#include "Clock.h"
#include "Messages.h"
#include "MadeDevice.h"
#include "KeptSound.h"
#include "KeptUi.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Base64.h"
#include "Editors.h"
#include "Files.h"
#include "PluginApart.h"
#include "PluginApartWire.h"
#include "PluginPictures.h"
#include "PluginManager.h"
#include "Plugin.h"
#include "Maths.h"
#include "MidiBuffer.h"
#include "MidiMessage.h"
#include "Vst3Host.h"
#include "AuHost.h"

#include <cmath>
#include <cstdlib>
#include <functional>
#include <optional>
#include <set>
#include <sstream>
#include <tuple>
#include <type_traits>

using namespace kal;
using kf::String;
namespace sound = kal::testing::keptSound;
namespace keptUi = kal::testing::keptUi;

namespace
{
constexpr double rate = 48000;
constexpr int block = 256;

kf::plugins::Description testVst3()
{
    kf::plugins::Description d;
   #ifdef KALIBRE_TEST_VST3
    const auto found = vst3::describe (String (KALIBRE_TEST_VST3));   // as JUCE's scan describes it
    if (! found.empty()) d = found[0];
   #endif
    return d;
}

// The same plug-in as an Audio Unit: made known to this program only, never installed.
kf::plugins::Description testAu()
{
    kf::plugins::Description d;
   #ifdef KALIBRE_TEST_AU
    String error;
    if (! kal::au::registerFile (kf::File (KALIBRE_TEST_AU), d, error)) std::printf ("    the test AU: %s\n", error.toRawUTF8());
   #endif
    return d;
}

// Each kind the test plug-in is built as here: VST3, and on the Mac an AU.
std::vector<kf::plugins::Description> testPlugins()
{
    std::vector<kf::plugins::Description> all { testVst3() };
   #if KF_MAC
    all.push_back (testAu());
   #endif
    return all;
}

// Where JUCE's answers for a plug-in kind are kept: "hosting/vst3-…", "hosting/au-…".
String kept (const kf::plugins::Description& d, const char* what)
{
    return String ("hosting/") + (d.pluginFormatName == "AudioUnit" ? "au-" : "vst3-") + what;
}
// The same, for what rests on the screen (a window's pictures, its size in pixels).
String keptOnScreen (const kf::plugins::Description& d, const char* what) { return kal::testing::references::onThisScreen (kept (d, what)); }


testing::Made byKalibre (const kf::plugins::Description& d)
{
    String error;
    auto p = d.pluginFormatName == "AudioUnit" ? kal::au::create (d, rate, block, error) : kal::vst3::create (d, rate, block, error);
    if (p == nullptr) std::printf ("    Kalibre couldn't make it: %s\n", error.toRawUTF8());
    return p;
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
            p.metre = kf::audio::Position::Metre { 4, 4 };
            return p;
        }
    };
    static Message messageOf (const kf::midi::Event& e) { return Message (e.data, e.numBytes); }
};

template <typename P> constexpr bool isOurs = std::is_same_v<std::decay_t<P>, DeviceInstance>;

// A bus switched on as stereo: its sidechain (an input) or its second output.
template <typename P>
bool stereoOn (P& p, bool input, int index)
{
    auto l = p.getBusesLayout();
    if constexpr (isOurs<P>)
    {
        auto& buses = input ? l.inputs : l.outputs;
        if ((int) buses.size() <= index) return false;
        buses[(size_t) index] = 2;
    }
    return p.setBusesLayout (l);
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

// A second of it: a quiet sine in, chords, its knobs moved now and then, a
// controller message among the notes, the song moving on.
template <typename P, typename SetUp>
Played play (P& p, SetUp&& setUp, int blocks = (int) (rate / block))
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
    auto& params = p.getParameters();
    for (int k = 0; k < blocks; ++k)
    {
        b.clear();
        for (int ch = 0; ch < std::min (2, channels); ++ch)
            for (int i = 0; i < block; ++i) b.setSample (ch, i, 0.25f * (float) std::sin ((k * block + i) * 0.01 * (ch + 1)));
        for (int ch = 2; ch < p.getTotalNumInputChannels(); ++ch)
            for (int i = 0; i < block; ++i) b.setSample (ch, i, 0.125f * (float) std::cos ((k * block + i) * 0.003));
        typename S::Midi midi;
        using M = typename S::Message;
        if (k % 30 == 0) for (int n : { 60, 64, 67 }) midi.addEvent (M::noteOn (1, n + k / 30, (std::uint8_t) (90 + k % 7)), 13 + n % 5);
        if (k % 30 == 20) for (int n : { 60, 64, 67 }) midi.addEvent (M::noteOff (1, n + k / 30), 101);
        if (k % 17 == 3) midi.addEvent (M::controllerEvent (1, 1, k % 128), 7);
        if (k % 25 == 10) params[0]->setValue ((float) (0.3 + 0.2 * std::sin (k * 0.1)));   // Gain
        if (k == blocks / 2) params[1]->setValue (1.0f);                                     // Mode: Half
        if (k == blocks / 3) params[2]->setValue (1.0f);                                     // Invert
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
template <typename P> Played play (P& p) { return play (p, [] (auto&) {}); }

// Its parameters' groups and names, as a host files them: Kalibre's plug-in's tree, or JUCE's.
String groupsOf (const kf::plugins::ParameterGroup& g, int depth = 0)
{
    String s;
    for (auto& node : g.children)
    {
        if (node.group != nullptr) s << String::repeatedString (" ", depth) << "[" << node.group->name << "]\n" << groupsOf (*node.group, depth + 1);
        else if (node.parameter != nullptr && depth > 0) s << String::repeatedString (" ", depth) << node.parameter->getName (64) << "\n";
    }
    return s;
}

bool isOwn (DeviceInstance& p) { return kal::vst3::isOwn (p) || kal::au::isOwn (p); }

// Played by Kalibre's hosting, held to JUCE's played alike (kept, or asked while JUCE is
// here): the same sound, bit for bit, the same MIDI out, the same latency.
template <typename SetUp>
void nullsAsJuce (const kf::plugins::Description& d, const char* what, const char* name, SetUp&& setUp)
{
    auto own = byKalibre (d);
    CHECK (own != nullptr);
    if (own == nullptr) return;
    CHECK (isOwn (*own));
    const auto b = play (*own, setUp);
    auto ours = b.lines();
    // A latency the plug-in changed, passed on: on Linux the test plug-in tells it from its own
    // thread, so it reaches the host as a message (Build 916, the first run alone of JUCE's:
    // JUCE's hosting had made this thread the plug-in's message thread, so it came at once).
    kf::messages::runDispatchLoopUntil (100);
    ours.push_back ("latency " + std::to_string (own->getLatencySamples()));
    std::vector<std::string> juces;
    std::printf ("  %s, %s: %d channels; loudest %.3f; %d MIDI out\n", d.pluginFormatName.toRawUTF8(), what, b.channels, b.loudest, (int) b.midi.size());
    CHECK_EQ (sound::apartFromJuce (kept (d, name), ours, juces), 0);
    CHECK (b.loudest > 0.01f);   // it played something
    CHECK (! b.midi.empty());
}
} // namespace

TEST ("own hosting: the test plug-in is built, and Kalibre's hosting plays it as it says")
{
  for (const auto& d : testPlugins())
  {
    std::printf ("  %s (%s)\n", d.name.toRawUTF8(), d.fileOrIdentifier.toRawUTF8());
    CHECK_EQ (d.name, String ("Kalibre Test Plugin"));
    auto p = byKalibre (d);
    CHECK (p != nullptr);
    if (p == nullptr) continue;
    CHECK_EQ (p->getParameters().size() >= 4, true);
    CHECK_EQ (p->getParameters()[1]->getName (64), String ("Mode"));
    const auto played = play (*p);
    CHECK (played.loudest > 0.01f);
    CHECK (! played.midi.empty());
    if (! played.midi.empty()) CHECK_EQ (std::get<2> (played.midi[0]), 60 + 12);   // an octave up
  }
}

TEST ("own hosting: sound, notes, MIDI out, controllers, knobs moved and the song's position null against JUCE's hosting")
{
    for (const auto& d : testPlugins()) nullsAsJuce (d, "as it comes", "played", [] (auto&) {});
}

TEST ("own hosting: latency, a sidechain and a second output null against JUCE's hosting")
{
  for (const auto& d : testPlugins())
  {
    nullsAsJuce (d, "300 samples late", "played-late", [] (auto& p) { p.getParameters()[3]->setValue (1.0f); });
    nullsAsJuce (d, "its sidechain on", "played-sidechain", [] (auto& p) { CHECK (stereoOn (p, true, 1)); });
    nullsAsJuce (d, "its second output on", "played-second-output", [] (auto& p) { CHECK (stereoOn (p, false, 1)); });
  }
}

namespace
{
// Its parameters, words, programs and buses, a line each, the same for either side.
template <typename P, typename IdOf, typename BusChannels>
std::vector<std::string> describedBy (P& p, IdOf&& idOf, BusChannels&& channelsOf)
{
    std::vector<std::string> out;
    const auto& params = p.getParameters();
    out.push_back ("parameters " + std::to_string ((int) params.size()));
    for (int i = 0; i < (int) params.size(); ++i)
    {
        auto* q = params[(size_t) i];
        std::string line = "'" + q->getName (64).toStdString() + "' steps " + std::to_string (q->getNumSteps()) + " discrete " + std::to_string ((int) q->isDiscrete())
                         + " auto " + std::to_string ((int) q->isAutomatable()) + " default " + sound::number (q->getDefaultValue()) + " value " + sound::number (q->getValue());
        for (float v : { 0.0f, 0.37f, 1.0f }) line += " [" + q->getText (v, 64).toStdString() + "]";
        out.push_back (line + " id " + idOf (q));
    }
    out.push_back ("programs " + std::to_string (p.getNumPrograms()));
    for (int i = 0; i < p.getNumPrograms(); ++i) out.push_back ("program " + std::to_string (i) + " " + p.getProgramName (i).toStdString());
    for (const bool in : { true, false })
    {
        out.push_back (std::string (in ? "inputs " : "outputs ") + std::to_string (p.getBusCount (in)));
        for (int i = 0; i < p.getBusCount (in); ++i)
            out.push_back ("bus " + p.getBus (in, i)->getName().toStdString() + " " + std::to_string (channelsOf (*p.getBus (in, i))));
    }
    out.push_back ("takes MIDI " + std::to_string ((int) p.acceptsMidi()) + " makes MIDI " + std::to_string ((int) p.producesMidi()));
    out.push_back ("bypass " + std::to_string ((int) (p.getBypassParameter() != nullptr)));
    return out;
}
} // namespace

TEST ("own hosting: parameters, their words, programs and buses are as JUCE's hosting gives them")
{
  for (const auto& d : testPlugins())
  {
    auto own = byKalibre (d);
    if (own == nullptr) { CHECK (false); continue; }
    std::printf ("  %s: %d parameters, %d programs\n", d.pluginFormatName.toRawUTF8(), (int) own->getParameters().size(), own->getNumPrograms());
    auto ours = describedBy (*own, [] (kf::audio::Parameter* q) { return q->getParameterID().toStdString(); },
                             [] (const DeviceInstance::Bus& b) { return b.getNumberOfChannels(); });
    CHECK (own->asPlugin() != nullptr);
    const auto groups = own->asPlugin() != nullptr ? groupsOf (own->asPlugin()->parameterTree()) : String();
    for (auto& l : kf::fromLines (groups)) ours.push_back ("group line " + l.toStdString());
    CHECK (groups.contains ("[Tone]"));
    std::vector<std::string> juces;
    CHECK_EQ (sound::apartFromJuce (kept (d, "described"), ours, juces), 0);
    // A program chosen: the same knobs, and the same sound.
    nullsAsJuce (d, "program Loud", "played-loud", [] (auto& p) { p.setCurrentProgram (2); });
  }
}

namespace
{
int widthOf (DeviceInstance& p)
{
    const auto& params = p.getParameters();
    for (size_t i = 0; i < params.size(); ++i) if (params[i]->getName (64) == "Width") return (int) i;
    return -1;
}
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

TEST ("own hosting: a knob the plug-in turns itself reaches Kalibre as through JUCE's hosting")
{
  for (const auto& d : testPlugins())
  {
    auto own = byKalibre (d);
    if (own == nullptr) { CHECK (false); continue; }
    struct Heard : DeviceInstance::Listener
    {
        int index = -1;
        std::vector<float> values;
        void audioProcessorParameterChanged (DeviceInstance*, int i, float v) override { if (i == index) values.push_back (v); }
        void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails&) override {}
    };
    Heard b;
    b.index = widthOf (*own);
    CHECK (b.index >= 0);
    if (b.index < 0) continue;
    own->addListener (&b);
    turnsItself (*own);
    kf::messages::runDispatchLoopUntil (200);
    const float wb = own->getParameters()[(size_t) b.index]->getValue();
    std::printf ("  %s: Width now %.4f; Kalibre told %d times\n", d.pluginFormatName.toRawUTF8(), wb, (int) b.values.size());
    CHECK (std::abs (wb - 100.0f / 127.0f) < 0.01f);   // an AU passes it rounded (both hostings)
    CHECK (! b.values.empty());
    const std::vector<std::string> ours { "width " + std::to_string (b.index) + " now " + sound::number (wb),
                                          "last told " + (b.values.empty() ? std::string ("none") : sound::number (b.values.back())) };
    std::vector<std::string> juces;
    CHECK_EQ (sound::apartFromJuce (kept (d, "turns-itself"), ours, juces), 0);
    own->removeListener (&b);
    own->releaseResources();
  }
}

namespace
{
template <typename P>
void turnForState (P& p)
{
    p.getParameters()[0]->setValue (0.61f);
    p.getParameters()[1]->setValue (0.5f);
    p.getParameters()[3]->setValue (0.5f);
}
template <typename P>
std::string knobsOf (P& p)
{
    std::string s = "knobs";
    for (int i = 0; i < 4; ++i) s += " " + sound::number (p.getParameters()[(size_t) i]->getValue());
    return s;
}
} // namespace

TEST ("own hosting: a state kept by either hosting opens in the other, the same")
{
  for (const auto& d : testPlugins())
  {
    auto own = byKalibre (d);
    if (own == nullptr) { CHECK (false); continue; }
    turnForState (*own);
    const auto fromOwn = own->getStateInformation();
    // JUCE's: its state, its knobs, and a fresh one of JUCE's opening Kalibre's state, played.
    std::vector<std::string> live;
    const auto juces = sound::juceSaid (kept (d, "state"), live);
    CHECK (! juces.empty());
    if (juces.empty()) continue;
    std::string fromJuce;
    CHECK (kf::base64::blockFromText (String (juces[0].substr (6).c_str()), fromJuce));
    std::printf ("  %s states: %d bytes kept by JUCE's hosting, %d by Kalibre's\n", d.pluginFormatName.toRawUTF8(), (int) fromJuce.size(), (int) fromOwn.size());
    CHECK ((std::string (fromOwn.begin(), fromOwn.end()) == fromJuce));   // the same bytes: a song saved either way is the same file

    // JUCE's state opened in a fresh one of Kalibre's: its knobs as kept, and the same sound
    // as a fresh one of JUCE's opening Kalibre's.
    auto ownFresh = byKalibre (d);
    if (ownFresh == nullptr) { CHECK (false); continue; }
    ownFresh->setStateInformation (fromJuce.data(), (int) fromJuce.size());
    std::vector<std::string> ours { "state " + kf::base64::blockToText (fromOwn.data(), fromOwn.size()).toStdString(), knobsOf (*own), "opened " + knobsOf (*ownFresh) };
    const auto b = play (*ownFresh);
    for (auto& l : b.lines()) ours.push_back (l);
    kf::messages::runDispatchLoopUntil (100);   // a latency the plug-in changed, passed on (as above)
    ours.push_back ("latency " + std::to_string (ownFresh->getLatencySamples()));
    CHECK_EQ (sound::apartFromJuce (kept (d, "state"), ours, live), 0);
  }
}

namespace
{
PluginRef refOf (const kf::plugins::Description& d)
{
    PluginRef ref;
    ref.format = d.pluginFormatName.toStdString();
    ref.identifier = d.fileOrIdentifier.toStdString();
    ref.name = d.name.toStdString();
    ref.manufacturer = d.manufacturerName.toStdString();
    ref.uid = d.uniqueId;
    if (auto xml = d.createXml()) ref.description = xml->toString().toStdString();
    return ref;
}

// The test plug-in apart, in a helper, opened there by Kalibre's hosting (and by JUCE's while
// it's here), played both ways; JUCE's answers kept.
void apartNullsAgainstJuce (const kf::plugins::Description& d, std::function<void (std::optional<bool>)> choose)
{
    const auto ref = refOf (d);
    // This plug-in apart, and slow blocks never cut: this compares sound.
    const auto rule = PluginApart::rule();
    const auto deadline = PluginApart::deadlineMicros.load();
    PluginApart::rule() = [&] (const PluginRef& r) { return r.identifier == ref.identifier; };
    PluginApart::deadlineMicros = 30'000'000;
    PluginManager pm;
    auto make = [&] (bool own)
    {
        choose (own);
        String error;
        testing::Made p = testing::create (pm, ref, rate, block, error);
        if (p == nullptr) std::printf ("    apart, %s hosting: %s\n", own ? "Kalibre's" : "JUCE's", error.toRawUTF8());
        return p;
    };
    // What each said: its sound and MIDI each way it was set up, its latency, its state.
    auto says = [&] (DeviceInstance& p, bool own)
    {
        std::vector<std::string> said;
        const std::function<void (DeviceInstance&)> setUps[] {
            [] (DeviceInstance&) {},
            [] (DeviceInstance& q)
            {
                // Latency by its name: an AU lists its knobs in an order of its own.
                for (auto* k : q.getParameters()) if (k->getName (64) == "Latency") k->setValue (1.0f);
                q.setCurrentProgram (1);
            } };
        for (int way = 0; way < 2; ++way)
        {
            const auto x = play (p, setUps[way]);
            kf::messages::runDispatchLoopUntil (100);   // a latency the plug-in changed, passed on
            std::printf ("  apart, %s hosting: loudest %.3f; %d MIDI out; latency %d\n", own ? "Kalibre's" : "JUCE's", x.loudest, (int) x.midi.size(), p.getLatencySamples());
            CHECK (x.loudest > 0.01f);
            for (auto& l : x.lines()) said.push_back (l);
            // The test AU's latency, changed once it's going, reaches JUCE's hosting in a helper only
            // when the helper's messages next wake by themselves (the Mac's notice waits for that,
            // up to a second); Kalibre's hears it at once (0199, layer 4), as for a VST3.
            if (d.pluginFormatName == "VST3" || way == 0) said.push_back ("latency " + std::to_string (p.getLatencySamples()));
            if (own && way == 1) CHECK_EQ (p.getLatencySamples(), 300);
        }
        const auto s = p.getStateInformation();
        said.push_back ("state " + kf::base64::blockToText (s.data(), s.size()).toStdString());
        return said;
    };
    std::vector<std::string> juces;
    auto ownApart = make (true);
    choose ({});   // back to the default
    auto* b = kfOf<PluginApart> (ownApart.get());
    CHECK (b != nullptr);
    if (b != nullptr)
    {
        CHECK (b->hostedByKalibre());
        CHECK_EQ (sound::apartFromJuce (kept (d, "apart"), says (*ownApart, true), juces), 0);
    }
    ownApart.reset();
    PluginApart::rule() = rule;
    PluginApart::deadlineMicros = deadline;
}
} // namespace

TEST ("own hosting, VST3: apart, in its helper, Kalibre's hosting nulls against JUCE's")
{
    apartNullsAgainstJuce (testVst3(), [] (std::optional<bool> own) { vst3::choose (own); });
}

#if KF_MAC
// The test AU is made known to the test program's helpers too (TestAppMain.cpp), as an
// installed one is to every program.
TEST ("own hosting, AU: apart, in its helper, Kalibre's hosting nulls against JUCE's")
{
    const auto d = testAu();
    CHECK (d.fileOrIdentifier.isNotEmpty());
    if (d.fileOrIdentifier.isNotEmpty()) apartNullsAgainstJuce (d, [] (std::optional<bool> own) { au::choose (own); });
}

TEST ("own hosting (0199, layer 4): a latency the plug-in changes while it plays reaches Kalibre, in its helper or not, by either hosting, VST3 and AU; by Kalibre's at once")
{
    for (const auto& d : testPlugins())
    {
        const auto ref = refOf (d);
        const auto rule = PluginApart::rule();
        const auto deadline = PluginApart::deadlineMicros.load();
        // JUCE's hosting too while it's here, the control.
        const std::initializer_list<bool> hostings { true };
        for (const bool apart : { false, true })
            for (const bool own : hostings)
            {
                PluginApart::rule() = [&] (const PluginRef& r) { return apart && r.identifier == ref.identifier; };
                PluginApart::deadlineMicros = 30'000'000;
                if (d.pluginFormatName == "AudioUnit") au::choose (own); else vst3::choose (own);
                PluginManager pm;
                String error;
                testing::Made p = testing::create (pm, ref, rate, block, error);
                CHECK (p != nullptr);
                if (p == nullptr) { std::printf ("    %s\n", error.toRawUTF8()); continue; }
                if (own) CHECK_EQ (kfOf<PluginApart> (p.get()) != nullptr, apart);
                // Playing, as Kalibre's graph does while the sound card runs, the latency
                // turned to 300 samples; the plug-in tells it later, through its messages.
                const auto heard = [&] (auto& q)
                {
                    using S = Side<std::decay_t<decltype (q)>>;
                    q.prepareToPlay (rate, block);
                    CHECK_EQ (q.getLatencySamples(), 0);
                    typename S::Audio b (std::max (q.getTotalNumInputChannels(), q.getTotalNumOutputChannels()), block);
                    typename S::Midi m;
                    for (auto* k : q.getParameters()) if (k->getName (64) == "Latency") k->setValue (1.0f);
                    int blocks = 0;
                    const auto t0 = kf::time::msCounterHiRes();
                    for (; blocks < 300 && q.getLatencySamples() != 300; ++blocks)
                    {
                        b.clear();
                        q.processBlock (b, m);
                        kf::messages::runDispatchLoopUntil (10);
                    }
                    std::printf ("  %s, %s, %s hosting: latency %d after %d blocks, %.0f ms\n", d.pluginFormatName.toRawUTF8(), apart ? "apart" : "in Kalibre",
                                 own ? "Kalibre's" : "JUCE's", q.getLatencySamples(), blocks, kf::time::msCounterHiRes() - t0);
                    CHECK_EQ (q.getLatencySamples(), 300);
                    // Kalibre's hosting hears it within a few blocks. JUCE's hears an Audio Unit's
                    // through the Mac's notice, which waits until the message thread wakes by
                    // itself: a second in a helper, whose loop has nothing else to wake it.
                    if (own || d.pluginFormatName != "AudioUnit" || ! apart) CHECK (blocks <= 25);
                    q.releaseResources();
                };
                if (p.get() != nullptr) heard (*p);
            }
        au::choose ({});   // back to the default
        vst3::choose ({});
        PluginApart::rule() = rule;
        PluginApart::deadlineMicros = deadline;
    }
}
#endif

//==============================================================================
// A plug-in's own window, in a window of Kalibre's own.
#include "PluginWindow.h"
#include "SettingsWindow.h"

namespace
{
namespace refs = kal::testing::references;

bool waitUntil (std::function<bool()> done, int ms = 5000)
{
    for (int waited = 0; waited < ms && ! done(); waited += 10)
        kf::messages::runDispatchLoopUntil (10);
    return done();
}

// How many pixels differ, the two pictures the same size (else all of them). JUCE's are kept
// as PNGs (piece 8, step d), which bring a pixel partly seen through (a window's rounded
// corners) back up to 2 shades off: that much is the same picture.
int differing (const kf::draw::Image& a, const kf::draw::Image& b)
{
    if (! a.isValid() || ! b.isValid() || a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return 1 << 30;
    return keptUi::pixelsApart (a, b, 2);
}

// Pixels more than `shades` of 255 apart in any channel, as the drawing tests measure.
int differingBeyond (const kf::draw::Image& a, const kf::draw::Image& b, int shades)
{
    if (! a.isValid() || ! b.isValid() || a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return 1 << 30;
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
        {
            const kf::draw::Colour p (a.pixel (x, y)), q (b.pixel (x, y));
            if (std::abs ((int) p.getRed() - (int) q.getRed()) > shades || std::abs ((int) p.getGreen() - (int) q.getGreen()) > shades
                || std::abs ((int) p.getBlue() - (int) q.getBlue()) > shades || std::abs ((int) p.getAlpha() - (int) q.getAlpha()) > shades) ++n;
        }
    return n;
}

// Whether a picture shows the test plug-in itself (its orange edge, its blue middle) and
// not something else that was on the screen where it was taken: under CI's Xvfb, where a
// helper's picture comes from the screen, JUCE's once "showed" a file browser left open
// there (12 December), and the test took that for the plug-in drawn.
bool showsTestPlugin (const kf::draw::Image& img)
{
    if (! img.isValid() || img.getWidth() < 20 || img.getHeight() < 20) return false;
    // Its blue a quarter of the way in: its name is written across the very middle (on Linux
    // a white letter there, Build 911).
    const kf::draw::Colour edge (img.pixel (1, img.getHeight() / 2)), middle (img.pixel (img.getWidth() / 4, img.getHeight() / 2));
    return edge.getRed() > edge.getBlue() + 60 && middle.getBlue() > middle.getRed() + 60;
}

// The test plug-in drawn whole: its orange frame at the left, the right and the top, its
// blue in the middle. JUCE's hosting's pictures on Linux are taken from the screen, and
// Build 910 took them before the plug-in's window was all there (the screen behind it,
// then half of it): its pictures are waited for till they show it whole.
bool showsWholeTestPlugin (const kf::draw::Image& img)
{
    if (! showsTestPlugin (img)) return false;
    auto orange = [&] (int x, int y) { const kf::draw::Colour c (img.pixel (x, y)); return c.getRed() > c.getBlue() + 60; };
    return orange (img.getWidth() - 2, img.getHeight() / 2) && orange (img.getWidth() / 2, 1);
}

// What holds a plug-in's window in Kalibre's: how many views the system draws
// (kf::ui::Hosted) there are under `v`, and how many of those are JUCE's part (uikf::Foreign).
void hostedUnder (kf::ui::View& v, int& hosted, int& juce)
{
    (void) juce;
    if (dynamic_cast<kf::ui::Hosted*> (&v) != nullptr) ++hosted;
    for (auto* k : v.children()) hostedUnder (*k, hosted, juce);
}

// What JUCE's hosting's window was (kept a file per system): its size, whether it can be
// resized, and its size made bigger; its pictures as they were (keptUi::juceDrew).
struct JuceWindowSaid
{
    std::vector<std::string> lines;
    kf::draw::Image picture, bigger;
};

} // namespace

TEST ("own hosting: its own window is as JUCE's hosting shows it: its size, resizing and picture")
{
  for (const auto& d : testPlugins())
  {
    auto own = byKalibre (d);
    if (own == nullptr) { CHECK (false); continue; }
    CHECK (testing::hasWindow (*own));
    JuceWindowSaid live;
    const auto juceLines = sound::juceSaid (keptOnScreen (d, "window"), live.lines);
    const auto picture = keptUi::juceDrew (keptOnScreen (d, "window"), live.picture), bigger = keptUi::juceDrew (keptOnScreen (d, "window-bigger"), live.bigger);
    std::vector<std::string> ours;
    {
        PluginWindow b ("Kalibre's hosting", editors::open (*own), {});
        auto* shown = b.panel();
        CHECK (shown != nullptr && ! testing::generic (shown));   // its own window, not a stand-in panel
        if (shown == nullptr) continue;
        b.setTopLeftPosition ({ 120, 140 });
        b.setVisible (true);
        ours = { "size " + std::to_string (shown->getWidth()) + "x" + std::to_string (shown->getHeight()), "resizable " + std::to_string ((int) shown->isResizable()) };
        kf::draw::Image y;
        CHECK (waitUntil ([&] { y = pictures::grab (*shown); return y.isValid() && ! pictures::looksBlank (y) && differing (y, picture) == 0; }));
        std::printf ("  %s pictures: JUCE's %dx%d, Kalibre's %dx%d, %d pixels differ\n", d.pluginFormatName.toRawUTF8(), picture.getWidth(), picture.getHeight(),
                     y.getWidth(), y.getHeight(), differing (y, picture));
        keptUi::show (keptOnScreen (d, "window-own"), y);
        CHECK (! pictures::looksBlank (y));
        CHECK_EQ (differing (y, picture), 0);
        // Made bigger, it takes what the plug-in allows, as through JUCE's hosting, and draws the same again.
        b.setSize (b.getWidth() + 61, b.getHeight() + 37);
        CHECK (waitUntil ([&] { y = pictures::grab (*shown); return differing (y, bigger) == 0; }));
        std::printf ("  made bigger: %dx%d and %dx%d, %d pixels differ\n", bigger.getWidth(), bigger.getHeight(), y.getWidth(), y.getHeight(), differing (y, bigger));
        CHECK_EQ (differing (y, bigger), 0);
        ours.push_back ("bigger " + std::to_string (shown->getWidth()) + "x" + std::to_string (shown->getHeight()));
        b.empty();
    }
    CHECK_EQ (sound::apartFromJuce (keptOnScreen (d, "window"), ours, juceLines), 0);
    CHECK (testing::activeWindow (*own) == nullptr);
    // Opened again: a plug-in told its window went gives a new one.
    auto again = testing::openedWindow (*own);
    CHECK (*again && ! testing::generic (again->get()));
  }
}

namespace
{
// The test VST3 opened in a helper, by Kalibre's hosting or JUCE's, its window shown, and
// the helper's picture of it once it's drawn (an X11 window on Linux is mapped and painted
// a while after it's shown: up to 5 s given).
kf::draw::Image pictureApart (bool own)
{
    const auto d = testVst3();   // an AU registered only here isn't known in a helper
    auto ref = refOf (d);
    ref.manufacturer.clear();
    ref.uid = 0;
    const auto rule = PluginApart::rule();
    PluginApart::rule() = [&] (const PluginRef& r) { return r.identifier == ref.identifier; };
    PluginManager pm;
    vst3::choose (own);
    String error;
    testing::Made p = testing::create (pm, ref, rate, block, error);
    vst3::choose ({});   // back to the default
    PluginApart::rule() = rule;
    auto* stand = kfOf<PluginApart> (p.get());
    CHECK (stand != nullptr);
    if (stand == nullptr) { std::printf ("    %s\n", error.toRawUTF8()); return {}; }
    CHECK (stand->hostedByKalibre() == own);
    CHECK (testing::hasWindow (*p));
    kf::draw::Image img;
    {
        auto shown = testing::openedWindow (*p);   // in a window of Kalibre's own on the screen
        auto* standIn = dynamic_cast<PluginApartEditor*> (shown->get());
        CHECK (standIn != nullptr);
        if (standIn == nullptr) return {};
        CHECK_EQ ((*shown)->getWidth(), 400);
        CHECK_EQ ((*shown)->getHeight(), 300);
        shown->showOnScreen();
        auto& w = stand->windowShared();
        CHECK (waitUntil ([&] { return w.open.load() == 1 && w.shownVisible.load() == 1; }));
        waitUntil ([&] { img = standIn->picture(); return img.isValid() && ! pictures::looksBlank (img); });
        keptUi::show (String ("hosting/vst3-apart-") + (own ? "own" : "juce"), img);
    }
    return img;
}
} // namespace

TEST ("own hosting, VST3: apart, its own window is shown by its helper with Kalibre's hosting")
{
    // JUCE's hosting in the same helper, as the control (kept, a picture per system): Kalibre's must do as well.
    kf::draw::Image live;
    // Where JUCE's helper gave no picture (Linux under CI's Xvfb), none is kept.
    const auto byJuceApart = live.isValid() || ! refs::recording() ? keptUi::juceDrew (refs::onThisScreen ("hosting/vst3-apart"), live) : live;
    const auto ownApart = pictureApart (true);
    std::printf ("  the helper's pictures: JUCE's hosting %dx%d%s, Kalibre's %dx%d%s, %d pixels differ, %d more than 8 of 255\n",
                 byJuceApart.getWidth(), byJuceApart.getHeight(), pictures::looksBlank (byJuceApart) ? " (blank)" : "",
                 ownApart.getWidth(), ownApart.getHeight(), pictures::looksBlank (ownApart) ? " (blank)" : "", differing (byJuceApart, ownApart),
                 differingBeyond (byJuceApart, ownApart, 8));
    CHECK (ownApart.isValid());
    // Kalibre's hosting shows what JUCE's does, in the helper too (where what JUCE's shows is
    // the plug-in: on Linux a stray window on Xvfb's screen can be caught instead, either way).
    // No pixel more than 8 of 255 apart: on the Mac the plug-in's own drawing comes out a
    // shade or two different (how its view is attached in the helper), which the
    // musician's rule says not to chase; measured so with their OK, 14 December.
    // On a Retina screen (twice the pixels) the plug-in's frame comes out half a point over in
    // Kalibre's helper, and its words' edges smoothed their own way: held there to the
    // pictures' yardstick, nothing far apart within a pixel (keptUi::pixelsFarApart). Never
    // seen till piece 9: the check looked for the plug-in's blue on its name, and passed it by.
    const bool retina = byJuceApart.getWidth() > 400;
    if (showsTestPlugin (byJuceApart) || showsTestPlugin (ownApart))
        CHECK_EQ (retina ? keptUi::pixelsFarApart (byJuceApart, ownApart, 96) : differingBeyond (byJuceApart, ownApart, 8), 0);
    // Drawn, where the helper's picture can be taken at all (JUCE's hosting there is the control).
    // On Linux under CI's Xvfb it can't yet, either way: the parity list's "plug-in pictures" row.
    if (showsTestPlugin (byJuceApart)) CHECK (showsTestPlugin (ownApart));
   #if ! KF_LINUX
    CHECK (! pictures::looksBlank (byJuceApart));
    CHECK (showsTestPlugin (byJuceApart));
   #endif
}

#include "Uikf.h"

namespace
{
template <typename P>
auto* parameterNamed (P& p, const char* name)
{
    for (auto* q : p.getParameters()) if (q->getName (64) == name) return q;
    return decltype (p.getParameters()[0]) (nullptr);
}
// Note 126: the plug-in asks for the host's menu.
template <typename P>
void askForMenu (P& p)
{
    using S = Side<std::decay_t<P>>;
    typename S::Audio buffer (std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
    buffer.clear();
    typename S::Midi midi;
    midi.addEvent (S::Message::noteOn (1, 126, (std::uint8_t) 100), 3);
    p.processBlock (buffer, midi);
}
// A silent block, as a host's audio keeps playing them: on Linux, with no window of the
// plug-in's open, neither Kalibre's host nor JUCE's offers it a run loop (JUCE's only through
// its window's plug frame, as Kalibre's), so a value it's told off its own thread (the menu's
// choice, on the message thread) comes back with the next block. Build 915 onwards: before,
// an earlier test's window had left it taking the message thread for its own.
template <typename P>
void playABlock (P& p)
{
    using S = Side<std::decay_t<P>>;
    typename S::Audio buffer (std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
    buffer.clear();
    typename S::Midi midi;
    p.processBlock (buffer, midi);
}
} // namespace

TEST ("own hosting, VST3: a plug-in's right-click menu is shown by Kalibre, as JUCE's hosting shows it: its items, a group as a submenu, a tick, a greyed one; the one chosen told to it")
{
  for (const auto& d : testPlugins())
  {
    if (d.pluginFormatName != "VST3") continue;
    auto own = byKalibre (d);
    if (own == nullptr) { CHECK (false); continue; }
    own->prepareToPlay (rate, block);
    // Kalibre's gives one too.
    askForMenu (*own);
    kf::messages::runDispatchLoopUntil (300);
    CHECK_EQ (parameterNamed (*own, "Brightness")->getValue(), 1.0f);
    if (kal::uikf::ownMenus())   // the Mac's own, held by the test program
    {
    // Held, on the Mac: what it holds, laid out as JUCE's lays the plug-in's items out.
    auto* menu = kal::uikf::heldMenu();
    CHECK (menu != nullptr);
    if (menu == nullptr) continue;
    std::function<String (const kf::ui::Menu&)> say = [&] (const kf::ui::Menu& x)
    {
        String s;
        for (auto& item : x.items())
        {
            if (item.kind == kf::ui::Menu::Item::Kind::separator) { s << "---|"; continue; }
            s << String (item.id) << " " << item.text << (item.enabled ? "" : " (greyed)") << (item.ticked ? " (ticked)" : "");
            if (item.sub != nullptr) s << " [" << say (*item.sub) << "]";
            s << "|";
        }
        return s;
    };
    const auto seen = say (*menu);
    std::printf ("  held: %s\n", seen.toRawUTF8());
    CHECK_EQ (seen, String ("0 Width [2147483647 Half Width|]|---|7 Full Width (ticked)|8 Unavailable (greyed)|"));
    // The ticked one chosen: told to the plug-in (Width all the way up).
    kal::uikf::chooseInHeldMenu (7);
    // Waited for (Build 910's Linux, busy recording, saw it after 300 ms), not a time, blocks playing.
    waitUntil ([&] { playABlock (*own); return parameterNamed (*own, "Width")->getValue() == 1.0f; }, 3000);
    CHECK_EQ (parameterNamed (*own, "Width")->getValue(), 1.0f);
    // The one tagged 0, chosen from its submenu: told as 0 (Width half way).
    askForMenu (*own);
    kf::messages::runDispatchLoopUntil (300);
    CHECK (kal::uikf::heldMenu() != nullptr);
    kal::uikf::chooseInHeldMenu (0x7fffffff);
    waitUntil ([&] { playABlock (*own); return parameterNamed (*own, "Width")->getValue() == 0.5f; }, 3000);
    CHECK_EQ (parameterNamed (*own, "Width")->getValue(), 0.5f);
    }
    else
    {
    // Elsewhere Kalibre's menu is on screen, unless it was let go of at once (it is when the
    // program isn't the one in front): let go of.
    kal::uikf::dismissMenus();
    kf::messages::runDispatchLoopUntil (100);
    }
    own->releaseResources();
  }
}

//==============================================================================
// CLAP (0199 layer 4): Kalibre's own hosting from the start (JUCE has none), proved
// with the test CLAP (Tests/Plugin/TestClap.cpp), as it was and once it's Kalibre's
// own processor.
#include "ClapFormat.h"
#include "Programs.h"

namespace
{
testing::Made testClap (kf::plugins::Description* described = nullptr)
{
    const auto found = kal::clap::describe (KALIBRE_TEST_CLAP);   // CLAP's own format (0199 layer 7, piece 5c)
    if (found.size() != 1) return nullptr;
    if (described != nullptr) *described = found[0];
    kf::String error;
    return kal::clap::create (found[0], 48000.0, 256, error);
}

struct Heard : kf::audio::Parameter::Listener
{
    std::vector<float> values;
    int began = 0, ended = 0;
    void parameterValueChanged (int, float v) override { values.push_back (v); }
    void parameterGestureChanged (int, bool starting) override { (starting ? began : ended)++; }
};
} // namespace

TEST ("stage 6 (0199, layer 7): CLAP's own finding walks folders as JUCE's search did: bundles, files deep in, hidden ones and any case, each once, in the same order; the test CLAP described and still there")
{
    // A made-up place, named by CLAP_PATH, as JUCE's search path was made from it.
    const auto root = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("Kalibre CLAP search");
    root.deleteRecursively();
    root.getChildFile ("A.clap/Contents/MacOS").createDirectory();
    root.getChildFile ("A.clap/Contents/MacOS/A").replaceWithText ("x");
    root.getChildFile ("sub/deeper").createDirectory();
    root.getChildFile ("sub/B.clap").replaceWithText ("x");
    root.getChildFile ("sub/notes.txt").replaceWithText ("x");
    root.getChildFile ("sub/deeper/D.CLAP").replaceWithText ("x");
    root.getChildFile (".hidden.clap").replaceWithText ("x");
    root.getChildFile ("sub/E.clap.txt").replaceWithText ("x");
    const char* had = std::getenv ("CLAP_PATH");
    const std::string was = had != nullptr ? had : "";
   #if KF_WINDOWS
    _putenv_s ("CLAP_PATH", root.getFullPathName().toRawUTF8());
   #else
    setenv ("CLAP_PATH", root.getFullPathName().toRawUTF8(), 1);
   #endif

    std::vector<String> mine;
    for (auto& f : kal::clap::findFiles()) mine.push_back (f);
    // Each once, and the made-up place's as JUCE's rule finds them.
    std::set<std::string> once, inRoot;
    for (auto& f : mine)
    {
        CHECK (once.insert (f.toStdString()).second);
        if (f.startsWith (root.getFullPathName())) inRoot.insert (f.substring (root.getFullPathName().length() + 1).replaceCharacter ('\\', '/').toStdString());
    }
   #if KF_LINUX
    // A.clap, sub/B.clap, .hidden.clap: JUCE's "*.clap" counts case on Linux, as its files do.
    CHECK ((inRoot == std::set<std::string> { "A.clap", "sub/B.clap", ".hidden.clap" }));
   #else
    CHECK ((inRoot == std::set<std::string> { "A.clap", "sub/B.clap", "sub/deeper/D.CLAP", ".hidden.clap" }));
   #endif
    CHECK (kal::clap::mightBe ("/x/Y.clap"));
    CHECK (! kal::clap::mightBe ("/x/Y.vst3"));

   #if KF_WINDOWS
    _putenv_s ("CLAP_PATH", was.c_str());
   #else
    if (had != nullptr) setenv ("CLAP_PATH", was.c_str(), 1); else unsetenv ("CLAP_PATH");
   #endif
    root.deleteRecursively();

    // The test CLAP, described (as the JUCE format class that went described it; its
    // words are checked in "clap hosting: the test CLAP is found and described").
    const auto described = kal::clap::describe (KALIBRE_TEST_CLAP);
    CHECK_EQ ((int) described.size(), 1);
    if (described.size() != 1) return;
    CHECK (kal::clap::stillExists (described[0]));
    auto gone = described[0];
    gone.fileOrIdentifier = "/nowhere/Gone.clap";
    CHECK (! kal::clap::stillExists (gone));
}

TEST ("stage 6 (0199, layer 7, piece 5c): a CLAP's number in the plug-in list is the one JUCE's String gave its id, letters past ASCII and all")
{
    // JUCE read a C string a byte a letter; ids in the wild are ASCII, but a list keeps
    // whatever number was made, so every byte must count as JUCE counted it. JUCE's
    // numbers kept (Tests/App/References/hosting/clap-id-numbers.txt).
    const char* ids[] = { "", "a", "com.kalibre.test-clap", "org.surge-synth-team.surge-xt", "com.u-he.Diva",
                          "caf\xc3\xa9.d\xc3\xa9j\xc3\xa0", "\xff\xfe\x80\x7f", "\xe2\x80\x94 dash", "\xf0\x9f\x8e\xb9.piano" };
    std::vector<std::string> ours, juces;
    int n = 0;
    for (auto* id : ids)
    {
        ours.push_back ("id " + std::to_string (n) + ": " + std::to_string (kal::clap::idNumber (id)));
        ++n;
    }
    CHECK_EQ (refs::differingWords ("hosting/clap-id-numbers.txt", ours), 0);
}

TEST ("clap hosting: the test CLAP is found and described, its knobs, words, buses, latency and saved settings as it gives them")
{
    kf::plugins::Description d;
    auto p = testClap (&d);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    CHECK_EQ (d.name, String ("Kalibre Test CLAP"));
    CHECK_EQ (d.manufacturerName, String ("Kalibre"));
    CHECK_EQ (d.pluginFormatName, String ("CLAP"));
    CHECK_EQ (d.category, String ("Effect"));
    CHECK_EQ (d.version, String ("1.0.0"));
    CHECK_EQ (d.numInputChannels, 2);
    CHECK_EQ (d.numOutputChannels, 2);
    CHECK_EQ (p->getPluginDescription().createIdentifierString(), d.createIdentifierString());
    CHECK_EQ (p->getName(), String ("Kalibre Test CLAP"));
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    // A window on the Mac only (TestClapGuiMac.mm). KF_MAC is defined on the Mac alone.
   #if KF_MAC
    CHECK (testing::hasWindow (*p));
   #else
    CHECK (! testing::hasWindow (*p));
   #endif

    // Its knobs: the hidden one left out; the words its own.
    const auto& params = p->getParameters();
    CHECK_EQ (params.size(), (size_t) 2);
    if (params.size() != 2) return;
    auto* gain = params[0];
    auto* mode = params[1];
    CHECK_EQ (gain->getName (100), String ("Gain"));
    CHECK_EQ (gain->getName (2), String ("Ga"));
    CHECK_EQ (gain->getValue(), 0.5f);
    CHECK_EQ (gain->getDefaultValue(), 0.5f);
    CHECK_EQ (gain->getText (0.5f, 100), String ("1.00 x"));
    CHECK_EQ (gain->getValueForText ("1.50 x"), 0.75f);
    CHECK (gain->isAutomatable());
    CHECK (! gain->isDiscrete());
    CHECK_EQ (gain->getNumSteps(), kf::audio::Parameter::defaultNumSteps());   // JUCE's AudioProcessor::getDefaultNumParameterSteps()
    CHECK_EQ (mode->getName (100), String ("Mode"));
    CHECK (mode->isDiscrete());
    CHECK (! mode->isBoolean());
    CHECK_EQ (mode->getNumSteps(), 3);
    CHECK_EQ (mode->getText (0.5f, 100), String ("Hard"));
    CHECK_EQ (mode->getText (1.0f, 100), String ("Off"));
    CHECK_EQ (mode->getValueForText ("Off"), 1.0f);
    CHECK_EQ (gain->getParameterID(), String ("1"));

    // Its buses: stereo in and out, and its sidechain offered, off at first.
    CHECK_EQ (p->getBusCount (true), 2);
    CHECK_EQ (p->getBusCount (false), 1);
    if (p->getBusCount (true) == 2)
    {
        CHECK_EQ (p->getBus (true, 1)->getName(), String ("Sidechain"));
        CHECK (! p->getBus (true, 1)->isEnabled());
        CHECK_EQ (p->getBus (true, 1)->getLastEnabledChannels(), 2);   // stereo
    }
    CHECK_EQ (p->getTotalNumInputChannels(), 2);
    CHECK_EQ (p->getTotalNumOutputChannels(), 2);
    auto layout = p->getBusesLayout();
    layout.inputs[0] = 1;   // mono
    CHECK (! p->checkBusesLayoutSupported (layout));

    // Its latency, once it's going.
    p->prepareToPlay (48000.0, 256);
    CHECK_EQ (p->getLatencySamples(), 32);
    p->releaseResources();

    // Its state: Gain set while it isn't playing reaches it, is saved, and comes back.
    gain->setValue (0.25f);
    mode->setValue (1.0f);
    kf::messages::runDispatchLoopUntil (200);
    const auto state = p->getStateInformation();
    CHECK_EQ ((int) state.size(), 16);
    if (state.size() == 16)
    {
        double keptValues[2] {};
        std::memcpy (keptValues, state.data(), sizeof keptValues);
        CHECK_EQ (keptValues[0], 0.5);
        CHECK_EQ (keptValues[1], 2.0);
    }
    auto again = testClap();
    CHECK (again != nullptr);
    if (again == nullptr) return;
    again->setStateInformation (state.data(), (int) state.size());
    CHECK_EQ (again->getParameters()[0]->getValue(), 0.25f);
    CHECK_EQ (again->getParameters()[1]->getValue(), 1.0f);
}

TEST ("clap hosting: the test CLAP's sound, its sidechain switched on, notes through, and a knob it turns itself told with its gesture")
{
    auto p = testClap();
    CHECK (p != nullptr);
    if (p == nullptr) return;
    auto* gain = p->getParameters()[0];
    Heard heard;
    gain->addListener (&heard);
    p->prepareToPlay (48000.0, 256);

    // Gain 1.5, a note and controller 7 (Gain to 2, from sample 20, by the plug-in itself).
    gain->setValue (0.75f);
    kf::audio::Buffer<float> buffer (2, 256);
    for (int i = 0; i < 256; ++i) { buffer.setSample (0, i, 0.5f); buffer.setSample (1, i, -0.25f); }
    kf::midi::Buffer midi;
    midi.addEvent (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100), 10);
    midi.addEvent (kf::midi::Message::controllerEvent (1, 7, 127), 20);
    p->processBlock (buffer, midi);
    CHECK_EQ (buffer.getSample (0, 0), 0.5f * 1.5f);
    CHECK_EQ (buffer.getSample (1, 19), -0.25f * 1.5f);
    CHECK_EQ (buffer.getSample (0, 20), 0.5f * 2.0f);
    CHECK_EQ (buffer.getSample (1, 255), -0.25f * 2.0f);
    int notes = 0;
    for (const auto m : midi)
    {
        const kf::midi::Message msg (m.data, m.numBytes);
        CHECK (msg.isNoteOn());
        CHECK_EQ (msg.getNoteNumber(), 61);
        CHECK_EQ (msg.getVelocity(), (std::uint8_t) 100);
        CHECK_EQ (m.samplePosition, 10);
        ++notes;
    }
    CHECK_EQ (notes, 1);
    for (int i = 0; i < 20 && heard.ended == 0; ++i) kf::messages::runDispatchLoopUntil (50);
    CHECK_EQ (heard.began, 1);
    CHECK_EQ (heard.ended, 1);
    CHECK (! heard.values.empty() && heard.values.back() == 1.0f);
    CHECK_EQ (gain->getValue(), 1.0f);

    // The sidechain switched on: half of it added.
    p->releaseResources();
    auto layout = p->getBusesLayout();
    CHECK_EQ (layout.inputs.size(), (size_t) 2);
    if (layout.inputs.size() != 2) return;
    layout.inputs[1] = 2;   // stereo
    CHECK (p->checkBusesLayoutSupported (layout));
    CHECK (p->setBusesLayout (layout));
    CHECK_EQ (p->getTotalNumInputChannels(), 4);
    p->prepareToPlay (48000.0, 256);
    kf::audio::Buffer<float> four (4, 256);
    for (int i = 0; i < 256; ++i) { four.setSample (0, i, 0.5f); four.setSample (1, i, 0.5f); four.setSample (2, i, 0.2f); four.setSample (3, i, -0.2f); }
    kf::midi::Buffer none;
    p->processBlock (four, none);
    const float left = 0.5f * 2.0f + 0.5f * 0.2f, right = 0.5f * 2.0f + 0.5f * -0.2f;
    CHECK_EQ (four.getSample (0, 100), left);
    CHECK_EQ (four.getSample (1, 100), right);
    p->releaseResources();
    gain->removeListener (&heard);
}

TEST ("clap hosting: a CLAP is Kalibre's own plug-in (kf::plugins::Plugin), held for the graph as the built-in devices are")
{
    auto p = testClap();
    CHECK (p != nullptr);
    if (p == nullptr) return;
    CHECK (kal::kfOf<kf::plugins::Plugin> (p.get()) != nullptr);
}

TEST ("own hosting (0199, layer 4): a plug-in's own window is a view the system embeds, put straight in Kalibre's window, and drawn as JUCE's hosting's is")
{
  for (const auto& d : testPlugins())
  {
    auto own = byKalibre (d);
    if (own == nullptr) { CHECK (false); continue; }
    JuceWindowSaid live;
    const auto juceLines = sound::juceSaid (keptOnScreen (d, "window"), live.lines);
    const auto picture = keptUi::juceDrew (keptOnScreen (d, "window"), live.picture);
    {
        PluginWindow b ("Kalibre's hosting", editors::open (*own), {});
        CHECK (! juceLines.empty() && juceLines[0] == "size " + std::to_string (b.getWidth()) + "x" + std::to_string (b.getHeight()));
        b.setTopLeftPosition ({ 120, 140 });
        b.setVisible (true);
        int hosted = 0, viaJuce = 0;
        hostedUnder (static_cast<SettingsWindow&> (b).content(), hosted, viaJuce);
        std::printf ("  %s: %d views the system draws, %d of them JUCE's part\n", d.pluginFormatName.toRawUTF8(), hosted, viaJuce);
        CHECK_EQ (hosted, 1);
        CHECK_EQ (viaJuce, 0);   // in Kalibre's own window, nothing of JUCE's between
        // Drawn as JUCE's hosting draws it, where Kalibre puts it.
        kf::draw::Image y;
        CHECK (waitUntil ([&] { y = pictures::grab (*b.panel()); return differing (y, picture) == 0; }));
        std::printf ("  pictures: %dx%d and %dx%d, %d pixels differ\n", picture.getWidth(), picture.getHeight(), y.getWidth(), y.getHeight(), differing (y, picture));
        CHECK (! pictures::looksBlank (y));
        b.empty();
    }
    CHECK (testing::activeWindow (*own) == nullptr);
  }
}

#if KF_MAC
TEST ("clap hosting (0199, layer 4): the test CLAP's window is a view the system embeds, put straight in Kalibre's window; its own resize followed, Kalibre's passed on")
{
    auto p = testClap();
    if (p == nullptr) { CHECK (false); return; }
    CHECK (testing::hasWindow (*p));
    {
        PluginWindow w ("CLAP", editors::open (*p), {});
        CHECK (! testing::generic (w.panel()));   // its own window
        w.setTopLeftPosition ({ 140, 160 });
        w.setVisible (true);
        int hosted = 0, viaJuce = 0;
        hostedUnder (static_cast<SettingsWindow&> (w).content(), hosted, viaJuce);
        CHECK_EQ (hosted, 1);
        CHECK_EQ (viaJuce, 0);
        auto* shown = w.panel();
        // It asked to be 340 by 220 when it was first shown: the window follows.
        CHECK (waitUntil ([&] { return shown->getWidth() == 340 && shown->getHeight() == 220 && w.getWidth() == 340 && w.getHeight() == 220; }));
        std::printf ("  its own size: %dx%d, the window %dx%d\n", shown->getWidth(), shown->getHeight(), w.getWidth(), w.getHeight());
        kf::draw::Image img;
        CHECK (waitUntil ([&] { img = pictures::grab (*shown); return showsTestPlugin (img); }));
        const float pixels = (float) img.getWidth() / 340.0f;
        std::printf ("  its picture: %dx%d\n", img.getWidth(), img.getHeight());
        CHECK_EQ (img.getHeight(), (int) std::lround (220 * pixels));
        // Made bigger by its window: passed on, and the plug-in draws that big.
        const int inside = (int) std::lround (20 * pixels);   // past its orange edge, 10 points wide (20 pixels on a Retina screen)
        w.setSize (420, 300);
        CHECK (waitUntil ([&] { return shown->getWidth() == 420 && shown->getHeight() == 300; }));
        CHECK (waitUntil ([&] { img = pictures::grab (*shown); return showsTestPlugin (img) && img.getWidth() == (int) std::lround (420 * pixels)
                                                                      && kf::draw::Colour (img.pixel (img.getWidth() - inside, img.getHeight() - inside)).getBlue() > 100; }));
        std::printf ("  made bigger: %dx%d\n", img.getWidth(), img.getHeight());
        // Smaller than it allows: it stays as small as it can be (200 by 100).
        w.setSize (120, 60);
        CHECK (waitUntil ([&] { img = pictures::grab (*shown); return showsTestPlugin (img) && img.getWidth() == (int) std::lround (200 * pixels); }));
        w.empty();
    }
    CHECK (testing::activeWindow (*p) == nullptr);
}

#endif

#if KF_MAC
// The UAT of 21 December: Apple's own Audio Units' windows stretch with what they're put in
// (their view's autoresizing), and Kalibre made what holds them the size they became: each
// made the other bigger for ever, the rack shrunk AUReverb2 to a line ("0% to fit"), and
// Kalibre used a whole core doing nothing. A window left alone keeps its size.
TEST ("own hosting, AU (UAT 21 December): an Audio Unit whose window stretches with what holds it (Apple's AUDelay, AUReverb2) keeps its size in Kalibre's window, and is as big as it says")
{
    for (auto* id : { "AudioUnit:Effects/aufx,dely,appl", "AudioUnit:Effects/aufx,rvb2,appl" })
    {
        const auto found = kal::au::describe (id);
        CHECK (! found.empty());
        if (found.empty()) continue;
        auto own = byKalibre (found.front());
        if (own == nullptr) { CHECK (false); continue; }
        PluginWindow b ("Kalibre's hosting", editors::open (*own), {});
        auto* shown = b.panel();
        CHECK (shown != nullptr && ! testing::generic (shown));
        if (shown == nullptr) continue;
        const int w0 = shown->getWidth(), h0 = shown->getHeight();
        b.setTopLeftPosition ({ 120, 140 });
        b.setVisible (true);
        std::vector<std::pair<int, int>> sizes;
        for (int i = 0; i < 12; ++i)
        {
            kf::messages::runDispatchLoopUntil (100);
            const std::pair<int, int> now { shown->getWidth(), shown->getHeight() };
            if (sizes.empty() || sizes.back() != now) sizes.push_back (now);
        }
        std::printf ("  %s: opened at %dx%d, then", found.front().name.toRawUTF8(), w0, h0);
        for (auto& z : sizes) std::printf (" %dx%d", z.first, z.second);
        std::printf ("\n");
        CHECK_EQ ((int) sizes.size(), 1);   // the one size, all along
        CHECK ((sizes.back() == std::pair<int, int> { w0, h0 }));
        CHECK ((w0 > 100 && w0 < 1200 && h0 > 50 && h0 < 1000));
        b.empty();
    }
}
#endif

TEST ("stage 6 (0199, layer 7): VST3 and Audio Unit plug-ins open in Kalibre's own hosting; KALIBRE_JUCE_HOSTING=on no longer brings JUCE's back, only a test asking for it does")
{
    const char* had = std::getenv ("KALIBRE_JUCE_HOSTING");
    const std::string was = had != nullptr ? had : "";
    auto setSwitch = [] (const char* value)
    {
       #if KF_WINDOWS
        _putenv_s ("KALIBRE_JUCE_HOSTING", value != nullptr ? value : "");
       #else
        if (value != nullptr) setenv ("KALIBRE_JUCE_HOSTING", value, 1); else unsetenv ("KALIBRE_JUCE_HOSTING");
       #endif
    };
    const auto rule = PluginApart::rule();
    PluginApart::rule() = [] (const PluginRef&) { return false; };
    // By default; with the old switch set; and (while JUCE is here) with a test asking for
    // JUCE's (the tests' own JUCE hosting, which is how the comparisons get it).
    const std::initializer_list<int> ways { 0, 1 };
    for (const int way : ways)
    {
        const bool juceAsked = way == 2;
        setSwitch (way == 1 ? "on" : nullptr);
        vst3::choose (juceAsked ? std::optional<bool> (false) : std::nullopt);
        au::choose (juceAsked ? std::optional<bool> (false) : std::nullopt);
        for (const auto& d : testPlugins())
        {
            if (d.fileOrIdentifier.isEmpty()) continue;
            auto ref = refOf (d);
            ref.manufacturer.clear();
            ref.uid = 0;
            PluginManager pm;
            String error;
            testing::Made p = testing::create (pm, ref, rate, block, error);
            CHECK (p != nullptr);
            if (p == nullptr) continue;
            const bool own = p.get() != nullptr && (d.pluginFormatName == "VST3" ? vst3::isOwn (*p) : au::isOwn (*p));
            std::printf ("  %s, %s: %s hosting\n", d.pluginFormatName.toRawUTF8(), way == 0 ? "by default" : way == 1 ? "KALIBRE_JUCE_HOSTING=on" : "a test asking for JUCE's", own ? "Kalibre's" : "JUCE's");
            CHECK (own == ! juceAsked);
        }
    }
    vst3::choose ({});
    au::choose ({});
    setSwitch (had != nullptr ? was.c_str() : nullptr);
    PluginApart::rule() = rule;
}

#if KF_MAC
namespace
{
// A second and a half of sound: a tone and seeded noise, the first knob moved half way
// through; its knobs before, and its state after. The same for either hosting.
template <typename P>
std::vector<std::string> appleSays (P& p)
{
    using S = Side<std::decay_t<P>>;
    std::vector<std::string> said;
    const auto& params = p.getParameters();
    said.push_back ("knobs " + std::to_string ((int) params.size()));
    for (int i = 0; i < (int) params.size(); ++i)
    {
        auto* q = params[(size_t) i];
        said.push_back ("'" + q->getName (64).toStdString() + "' " + sound::number (q->getValue()) + " [" + q->getText (q->getValue(), 64).toStdString() + "]");
    }
    p.prepareToPlay (rate, block);
    const int channels = std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    const int blocks = (int) (1.5 * rate / block);
    typename S::Audio out (channels, blocks * block), b (channels, block);
    kf::Random noise (3);   // JUCE's numbers
    for (int k = 0; k < blocks; ++k)
    {
        b.clear();
        for (int i = 0; i < block; ++i)
        {
            const float s = 0.3f * (float) std::sin ((k * block + i) * 0.03) + 0.1f * (noise.nextFloat() - 0.5f);
            for (int ch = 0; ch < std::min (2, p.getTotalNumInputChannels()); ++ch) b.setSample (ch, i, s);
        }
        if (k == blocks / 2 && params.size() > 0) params[0]->setValue (0.7f);
        typename S::Midi midi;
        p.processBlock (b, midi);
        for (int ch = 0; ch < channels; ++ch) out.copyFrom (ch, k * block, b, ch, 0, block);
    }
    p.releaseResources();
    said.push_back (sound::fingerprint (out));
    return said;
}
} // namespace

TEST ("own hosting (0199, layer 4): Apple's own Audio Units, real plug-ins on every Mac, are the same by both hostings: their knobs, their state, and their sound to silence")
{
    // Left out: AUNetSend (sends over the network), AURoundTripAAC and AUSoundIsolation
    // (an encoder's and a learned model's own timing: not the same twice by either).
    const char* codes[] = { "bpas", "dcmp", "dely", "dist", "filt", "greq", "hpas", "hshf", "lmtr", "lpas", "lshf",
                            "mcmp", "mrev", "nbeq", "nutp", "pmeq", "rogr", "rvb2", "sdly", "tmpt" };
    for (const char* code : codes)
    {
        const auto id = String ("AudioUnit:Effects/aufx,") + code + ",appl";
        const auto found = kal::au::describe (id);
        CHECK (! found.empty());
        if (found.empty()) continue;
        const auto& d = found.front();
        auto b = byKalibre (d);
        CHECK (b != nullptr);
        if (b == nullptr) continue;
        refs::rawLabel() = d.name.toStdString();
        auto ours = appleSays (*b);
        const auto mb = b->getStateInformation();
        ours.push_back ("state " + kf::base64::blockToText (mb.data(), mb.size()).toStdString());
        std::vector<std::string> juces;
        const int apart = sound::apartFromJuce (String ("hosting/apple-") + code, ours, juces);
        std::printf ("  %-22s %3d knobs; %s\n", d.name.toRawUTF8(), (int) b->getParameters().size(), apart == 0 ? "the same as JUCE's hosting" : "apart from JUCE's hosting");
        CHECK_EQ (apart, 0);
    }
}
#endif

//==============================================================================
// What the UAT of 16 December found (docs/uat/2026-12-16): Kalibre crashed as it
// quit with Pro-Q 4 (a CLAP) in the rack, the Mac emptying its pool of objects to
// let go of after Pro-Q's file had been unloaded with its last plug-in.
#if KF_WINDOWS
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif

TEST ("clap hosting (UAT 16 December): a CLAP's file stays loaded once its last plug-in has gone, as a VST3's does, so nothing of it the system still holds outlives its code (Kalibre crashed quitting with Pro-Q 4 in the rack)")
{
    {
        auto p = testClap();
        CHECK (p != nullptr);
        if (p == nullptr) return;
    }
    kf::File binary (KALIBRE_TEST_CLAP);
    if (binary.isDirectory())
    {
        const auto files = binary.getChildFile ("Contents/MacOS").findChildFiles (kf::File::findFiles, false);
        if (! files.empty()) binary = files.front();
    }
   #if KF_WINDOWS
    const std::string path = binary.getFullPathName().toStdString();
    std::wstring wide ((size_t) MultiByteToWideChar (CP_UTF8, 0, path.c_str(), -1, nullptr, 0), L'\0');
    MultiByteToWideChar (CP_UTF8, 0, path.c_str(), -1, wide.data(), (int) wide.size());
    CHECK (GetModuleHandleW (wide.c_str()) != nullptr);
   #else
    void* still = dlopen (binary.getFullPathName().toRawUTF8(), RTLD_LAZY | RTLD_NOLOAD);
    CHECK (still != nullptr);
    if (still != nullptr) dlclose (still);   // NOLOAD's own hold given back
   #endif
}

#include "Controller.h"
#include "DeviceRack.h"
#include "Edit.h"
#include "Engine.h"
#include "MainWindow.h"
#include "KeptViews.h"
#include "PluginViewEditor.h"
#include "TheLook.h"

namespace
{
DeviceRack* rackIn (kf::ui::View& v)
{
    if (auto* r = dynamic_cast<DeviceRack*> (&v)) return r;
    for (auto* k : v.children()) if (auto* r = rackIn (*k)) return r;
    return nullptr;
}
} // namespace

// Kontakt 8 says nothing of its window's size until it's put in Kalibre's, and asks for it
// while it is: the rack had read its size before and wasn't listening yet, and then held it
// to that, 10 points by 10; its own window the same.
TEST ("UAT 22 December: a plug-in that says its window's size only once it's in Kalibre's (Kontakt 8, a black dot) shows at that size in the rack and in a window of its own")
{
    kal::testing::TheLook look;
    const auto d = testVst3();
    CHECK (d.name.isNotEmpty());
    if (d.name.isEmpty()) return;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    c.focusTrack = t;
    c.selectedTracks = { t };
    c.zoneTab = ZoneTab::Devices;
    c.refresh();
    MainWindow window (c, false);
    MainView& view = window.view();
    view.showLowerZone();
    kf::messages::runDispatchLoopUntil (100);
    auto ref = refOf (d);
    ref.manufacturer.clear();
    ref.uid = 0;
    Id dev {};
    c.apply ("Add", [&] (Project& p) { dev = edit::addDevice (p, t, ref, DeviceRole::Instrument); if (auto* x = p.device (dev)) x->windowOff = true; });
    CHECK (waitUntil ([&] { return engine.deviceInstance (dev) != nullptr; }));
    auto* inst = engine.deviceInstance (dev);
    if (inst == nullptr) { window.setVisible (false); return; }
    {
        using S = Side<DeviceInstance>;
        S::Audio buffer (std::max (inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels()), 64);
        buffer.clear();
        S::Midi notes;
        notes.addEvent (S::Message::noteOn (1, 125, (std::uint8_t) 100), 0);
        inst->prepareToPlay (rate, 64);   // no sound card here: played by hand
        inst->processBlock (buffer, notes);
    }
    c.apply ("Window On", [&] (Project& p) { if (auto* x = p.device (dev)) x->windowOff = false; });
    auto* rack = rackIn (view);
    CHECK (rack != nullptr);
    if (rack == nullptr) { window.setVisible (false); return; }
    CHECK (waitUntil ([&] { return rack->editorOf (dev) != nullptr; }));
    kf::messages::runDispatchLoopUntil (100);
    if (auto* editor = rack->editorOf (dev); editor != nullptr)
    {
        CHECK_EQ (editor->getWidth(), 400);
        CHECK_EQ (editor->getHeight(), 300);
        CHECK (! editor->isResizable());   // the late one
    }
    rack->float_ (dev);
    kf::messages::runDispatchLoopUntil (100);
    CHECK_EQ ((int) PluginWindow::all().size(), 1);
    if (! PluginWindow::all().empty())
    {
        auto* own = PluginWindow::all().front();
        CHECK_EQ (own->getWidth(), 400);
        CHECK_EQ (own->getHeight(), 300);
        CHECK (own->panel() != nullptr);
        if (own->panel() != nullptr) CHECK_EQ (own->panel()->getWidth(), 400);
    }
    rack->dock (dev);
    kf::messages::runDispatchLoopUntil (100);
    if (auto* editor = rack->editorOf (dev); editor != nullptr) CHECK_EQ (editor->getWidth(), 400);   // and back in the rack
    window.setVisible (false);
}

// HALion 7, HALion Sonic and Groove Agent SE, asked to be as small as the rack, keep their width
// and only go shorter: most of them cut off (every plug-in opened, the same day).
// IHNY-2 (every plug-in opened, UAT 22 December) marks neither its in nor its out as on by
// default, so Kalibre left both off, handed it no channels, and it crashed as sound began.
TEST ("UAT 22 December: a plug-in that marks none of its outputs on by default has its main in and out on all the same (IHNY-2, crashed as sound began)")
{
    const auto d = testVst3();
    CHECK (d.name.isNotEmpty());
    if (d.name.isEmpty()) return;
    const auto channels = [&]
    {
        kf::String error;
        auto inst = vst3::create (d, 48000, 512, error);
        const auto listed = vst3::describe (d.fileOrIdentifier, false);
        if (listed.empty() || inst == nullptr) return std::pair { -1, -1 };
        CHECK_EQ (listed[0].numOutputChannels, inst->getTotalNumOutputChannels());   // the list says the same
        return inst != nullptr ? std::pair { inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels() } : std::pair { -1, -1 };
    };
    const auto usual = channels();
   #if KF_WINDOWS
    _putenv_s ("KALIBRE_TEST_NO_BUS_ON", "1");
   #else
    setenv ("KALIBRE_TEST_NO_BUS_ON", "1", 1);
   #endif
    const auto none = channels();
   #if KF_WINDOWS
    _putenv_s ("KALIBRE_TEST_NO_BUS_ON", "");
   #else
    unsetenv ("KALIBRE_TEST_NO_BUS_ON");
   #endif
    std::printf ("  as usual %d in, %d out; none on by default %d in, %d out\n", usual.first, usual.second, none.first, none.second);
    CHECK (usual.second >= 2);
    CHECK_EQ (none.first, usual.first);
    CHECK_EQ (none.second, usual.second);
}

TEST ("UAT 22 December: a plug-in whose window stays wide however short it's made (HALion 7, its top and bottom cut off) is shown whole in the rack, shrunk, not cut short")
{
    kal::testing::TheLook look;
    const auto d = testVst3();
    CHECK (d.name.isNotEmpty());
    if (d.name.isEmpty()) return;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    c.focusTrack = t;
    c.selectedTracks = { t };
    c.zoneTab = ZoneTab::Devices;
    c.refresh();
    MainWindow window (c, false);
    MainView& view = window.view();
    view.showLowerZone();
    kf::messages::runDispatchLoopUntil (100);
    auto ref = refOf (d);
    ref.manufacturer.clear();
    ref.uid = 0;
    Id dev {};
    c.apply ("Add", [&] (Project& p) { dev = edit::addDevice (p, t, ref, DeviceRole::Instrument); if (auto* x = p.device (dev)) x->windowOff = true; });
    CHECK (waitUntil ([&] { return engine.deviceInstance (dev) != nullptr; }));
    auto* inst = engine.deviceInstance (dev);
    if (inst == nullptr) { window.setVisible (false); return; }
    {
        using S = Side<DeviceInstance>;
        S::Audio buffer (std::max (inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels()), 64);
        buffer.clear();
        S::Midi notes;
        notes.addEvent (S::Message::noteOn (1, 124, (std::uint8_t) 100), 0);
        inst->prepareToPlay (rate, 64);   // no sound card here: played by hand
        inst->processBlock (buffer, notes);
    }
    c.apply ("Window On", [&] (Project& p) { if (auto* x = p.device (dev)) x->windowOff = false; });
    auto* rack = rackIn (view);
    CHECK (rack != nullptr);
    if (rack == nullptr) { window.setVisible (false); return; }
    CHECK (waitUntil ([&] { return rack->editorOf (dev) != nullptr; }));
    kf::messages::runDispatchLoopUntil (100);
    if (auto* editor = rack->editorOf (dev); editor != nullptr)
    {
        CHECK (editor->isResizable());
        const auto shown = window.ownWindow()->shownOf (*editor);
        std::printf ("  in the rack %d x %d, shown at %.3f\n", editor->getWidth(), editor->getHeight(), shown.scale);
        CHECK_EQ (editor->getWidth(), 400);
        CHECK_EQ (editor->getHeight(), 300);
       #if KF_LINUX
        CHECK_EQ (shown.scale, 1.0f);   // an X window, which nothing can shrink (0139): whole, the part that fits seen
       #else
        CHECK (shown.scale < 0.95f);
        CHECK (shown.scale > 0.2f);
       #endif
    }
    window.setVisible (false);
}

// The test VST3's file, as the system has it loaded.
static kf::File insideTheTestVst3 (const kf::plugins::Description& d)
{
    const kf::File bundle (d.fileOrIdentifier);
   #if KF_MAC
    return bundle.getChildFile ("Contents/MacOS").getChildFile (bundle.getFileNameWithoutExtension());
   #else
    kf::File inside;
    for (auto& f : bundle.getChildFile ("Contents").findChildFiles (kf::File::findFiles, true))
        if (f.hasFileExtension ("so;vst3")) inside = f;
    return inside;
   #endif
}

namespace
{
// The test VST3 played in Kalibre, or in a helper of its own, whichever way the tests are run
// (KALIBRE_PLUGINS_APART): what its windows did is counted where they are.
struct PlayedWhere
{
    explicit PlayedWhere (bool apart)
    {
        PluginApart::rule() = [apart, id = refOf (testVst3()).identifier] (const PluginRef& r) { return apart && r.identifier == id; };
    }
    ~PlayedWhere() { PluginApart::rule() = before; }
    std::function<bool (const PluginRef&)> before = PluginApart::rule();
};

// Set for the helpers a test starts, while it lives.
struct ForHelpers
{
    ForHelpers (const char* n, const std::string& value) : name (n) { set (value.c_str()); }
    ~ForHelpers() { set (nullptr); }
    void set (const char* value)
    {
       #if KF_WINDOWS
        _putenv_s (name, value != nullptr ? value : "");
       #else
        if (value != nullptr) ::setenv (name, value, 1); else ::unsetenv (name);
       #endif
    }
    const char* name;
};

// What the test plug-in's windows did in its helpers, as it told it (Tests/Plugin/Own/Vst3.cpp).
struct ToldByHelpers
{
    kf::File file = [] { const auto f = kf::File::createTempFile (".txt"); f.deleteFile(); return f; }();
    ForHelpers where { "KALIBRE_TEST_TELL", file.getFullPathName().toStdString() };
    ~ToldByHelpers() { file.deleteFile(); }
    int times (const std::string& what) const
    {
        int n = 0;
        std::istringstream lines (file.loadFileAsString().toStdString());
        for (std::string l; std::getline (lines, l);) if (! l.empty() && l.substr (0, l.find_last_not_of ('\r') + 1) == what) ++n;
        return n;
    }
    int in() const { return times ("in") - times ("out"); }
};
} // namespace

static void windowMadeOnce (bool apart)
{
    const PlayedWhere where (apart);
    const ToldByHelpers told;
    kal::testing::TheLook look;
    const auto d = testVst3();
    CHECK (d.name.isNotEmpty());
    if (d.name.isEmpty()) return;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id other = edit::addTrack (c.project, TrackKind::Track, "Other"), t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    c.focusTrack = other;
    c.selectedTracks = { other };
    c.zoneTab = ZoneTab::Devices;
    auto ref = refOf (d);
    ref.manufacturer.clear();
    ref.uid = 0;
    const Id dev = edit::addDevice (c.project, t, ref, DeviceRole::Instrument);
    c.refresh();
    MainWindow window (c, false);
    MainView& view = window.view();
    view.showLowerZone();
    CHECK (waitUntil ([&] { return engine.deviceInstance (dev) != nullptr; }));
    kf::messages::runDispatchLoopUntil (100);
    kf::DynamicLibrary lib;
    CHECK (lib.open (insideTheTestVst3 (d).getFullPathName()));
    auto* here = (int (*)()) lib.getFunction ("kalibreTestViewsMade");
    CHECK (here != nullptr);
    auto* rack = rackIn (view);
    CHECK (rack != nullptr);
    if (here == nullptr || rack == nullptr) { window.setVisible (false); return; }
    CHECK_EQ (kfOf<PluginApart> (engine.deviceInstance (dev)) != nullptr, apart);
    const auto made = [&] { return apart ? told.times ("made") : here(); };
    const int before = made();
    c.focusOn (t);
    CHECK (waitUntil ([&] { return rack->editorOf (dev) != nullptr; }));
    kf::messages::runDispatchLoopUntil (100);
    CHECK_EQ (made() - before, 1);
    // Shown again, and moved out to a window of its own: once each.
    c.focusOn (other);
    kf::messages::runDispatchLoopUntil (100);
    c.focusOn (t);
    CHECK (waitUntil ([&] { return rack->editorOf (dev) != nullptr; }));
    CHECK_EQ (made() - before, 2);
    rack->float_ (dev);
    kf::messages::runDispatchLoopUntil (100);
    CHECK_EQ (made() - before, 3);
    // Asked again and again whether it has one: known.
    for (int i = 0; i < 5; ++i) CHECK (engine.deviceInstance (dev)->hasEditor());
    CHECK_EQ (made() - before, 3);
    rack->dock (dev);
    window.setVisible (false);
}

TEST ("UAT 23 December: choosing a track makes its plug-in's window once, not three times (Kontakt 8 held Kalibre up for seconds)") { windowMadeOnce (false); }
TEST ("plug-ins apart: choosing a track makes its plug-in's window once in its helper too") { windowMadeOnce (true); }

// Every plug-in opened in 1.0.0, 24 December: Melodya crashed Kalibre just after it was taken off its
// track, a job it had queued for its window run once that was gone; and, opened again, by asking for a
// bigger window from inside its last ask, over and over.
#if KF_MAC
namespace
{
// A main window with the test plug-in on its one track, its window in the rack.
struct InTheRack
{
    PlayedWhere where;
    kal::testing::TheLook look;
    PluginManager plugins;
    Engine engine { plugins };
    Controller c { engine };
    std::unique_ptr<MainWindow> window;
    DeviceRack* rack = nullptr;
    kf::plugins::Description d = testVst3();
    kf::DynamicLibrary lib;
    Id track {}, other {};

    explicit InTheRack (bool apart = false) : where (apart)
    {
        c.project = Project();
        other = edit::addTrack (c.project, TrackKind::Track, "Other");
        track = edit::addTrack (c.project, TrackKind::Track, "Keys");
        c.focusTrack = track;
        c.selectedTracks = { track };
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        window = std::make_unique<MainWindow> (c, false);
        window->view().showLowerZone();
        kf::messages::runDispatchLoopUntil (100);
        rack = rackIn (window->view());
        CHECK (rack != nullptr);
        CHECK (d.name.isNotEmpty() && lib.open (insideTheTestVst3 (d).getFullPathName()));
    }
    ~InTheRack() { window->setVisible (false); }

    template <typename F> F ask (const char* name) { auto* f = (F) lib.getFunction (name); CHECK (f != nullptr); return f; }
    Id add()
    {
        auto ref = refOf (d);
        ref.manufacturer.clear();
        ref.uid = 0;
        Id dev {};
        c.apply ("Add", [&] (Project& p) { dev = edit::addDevice (p, track, ref, DeviceRole::Instrument); });
        CHECK (waitUntil ([&] { return rack->editorOf (dev) != nullptr; }));
        kf::messages::runDispatchLoopUntil (100);
        return dev;
    }
    void takeOut (Id dev) { c.apply ("Remove", [&] (Project& p) { edit::removeDevice (p, dev); }); }
};
} // namespace

TEST ("after 1.0.0: a plug-in whose window can't be closed safely (Melodya) has it hidden and shown again, and taken off its track is kept until Kalibre quits; any other's is closed, in its window")
{
    InTheRack r;
    if (r.rack == nullptr) return;
    auto* queue = r.ask<void (*)()> ("kalibreTestQueueJob");
    auto* done = r.ask<int (*)()> ("kalibreTestJobsDone");
    auto* late = r.ask<int (*)()> ("kalibreTestJobsTooLate");
    auto* in = r.ask<int (*)()> ("kalibreTestViewsIn");
    auto* made = r.ask<int (*)()> ("kalibreTestViewsMade");
    auto* outside = r.ask<int (*)()> ("kalibreTestClosedOutside");
    if (queue == nullptr || done == nullptr || late == nullptr || in == nullptr || made == nullptr || outside == nullptr) return;
    const int inBefore = in(), outsideBefore = outside();
    const auto letGo = [&] { r.engine.letGoOfOld (kf::time::msCounter() + 60000); };
    letGo();
    const auto waiting = r.engine.waitingToGo();
    const auto shown = [&] (Id dev) { return waitUntil ([&] { return r.rack->editorOf (dev) != nullptr; }); };

    // Any other plug-in: closed as it's taken off, while it's still in the window, and let go of.
    Id dev = r.add();
    r.takeOut (dev);
    CHECK (waitUntil ([&] { return in() == inBefore; }));
    CHECK_EQ (outside(), outsideBefore);
    kf::messages::runDispatchLoopUntil (100);
    letGo();
    CHECK_EQ (r.engine.waitingToGo(), waiting);

    // One of Melodya's kind.
    auto& makers = KeptViews::makers();
    makers.push_back (r.d.manufacturerName.toStdString());
    dev = r.add();
    const int madeBefore = made(), doneBefore = done(), lateBefore = late();
    const int wide = r.rack->editorOf (dev) != nullptr ? r.rack->editorOf (dev)->getWidth() : 0;
    // Another track, and back: the same window.
    queue();
    r.c.focusOn (r.other);
    CHECK (waitUntil ([&] { return r.rack->editorOf (dev) == nullptr; }));
    r.c.focusOn (r.track);
    CHECK (shown (dev));
    kf::messages::runDispatchLoopUntil (100);
    CHECK_EQ (made(), madeBefore);
    CHECK_EQ (in() - inBefore, 1);
    if (auto* e = r.rack->editorOf (dev))
    {
        CHECK_EQ (e->getWidth(), wide);
        const auto picture = pictures::grab (*e);
        CHECK (picture.isValid() && ! pictures::looksBlank (picture));   // it's drawn there again
    }
    // A window of its own, and back.
    r.rack->float_ (dev);
    kf::messages::runDispatchLoopUntil (100);
    CHECK_EQ (made(), madeBefore);
    if (auto* w = r.rack->floatingWindow (dev); w != nullptr && w->panel() != nullptr)
    {
        const auto picture = pictures::grab (*w->panel());
        CHECK (picture.isValid() && ! pictures::looksBlank (picture));
    }
    r.rack->dock (dev);
    CHECK (shown (dev));
    kf::messages::runDispatchLoopUntil (100);
    CHECK_EQ (made(), madeBefore);
    // Taken off: gone from the rack, its jobs find their window, and it's kept.
    queue();
    r.takeOut (dev);
    CHECK (waitUntil ([&] { return done() - doneBefore == 2; }));
    CHECK_EQ (late(), lateBefore);
    CHECK (r.engine.deviceInstance (dev) == nullptr);
    letGo();
    CHECK_EQ (r.engine.waitingToGo(), waiting + 1);
    CHECK_EQ (in() - inBefore, 1);
    // Until the main window goes, as Kalibre quits.
    r.window.reset();
    CHECK_EQ (in(), inBefore);
    CHECK_EQ (outside(), outsideBefore);
    letGo();
    CHECK_EQ (r.engine.waitingToGo(), waiting);
    makers.pop_back();
    r.window = std::make_unique<MainWindow> (r.c, false);
}

TEST ("after 1.0.0: a plug-in that asks for a bigger window from inside its last ask isn't followed for ever (Melodya, opened a second time, had macOS stop Kalibre)")
{
    InTheRack r;
    if (r.rack == nullptr) return;
    auto* stretched = r.ask<void (*)(bool)> ("kalibreTestAskWhenStretched");
    auto* deepest = r.ask<int (*)()> ("kalibreTestAsksDeepest");
    if (stretched == nullptr || deepest == nullptr) return;
    stretched (true);
    const Id dev = r.add();
    auto* e = dynamic_cast<PluginViewEditor*> (r.rack->editorOf (dev));
    CHECK (e != nullptr);
    if (e != nullptr) e->setSize (500, 360);   // Kalibre's own: its view stretches, and it asks
    kf::messages::runDispatchLoopUntil (100);
    CHECK (deepest() >= 1);
    CHECK (deepest() <= 2);
    if (e != nullptr) CHECK (e->getWidth() < 800);
    stretched (false);
    r.takeOut (dev);
    kf::messages::runDispatchLoopUntil (300);
}

// The same two in a helper of its own, where a crash would take the plug-in's sound with it.
TEST ("plug-ins apart: a plug-in whose window can't be closed safely (Melodya) has it hidden and shown again in its helper too")
{
    const ForHelpers keep ("KALIBRE_TEST_KEEP_VIEWS", testVst3().manufacturerName.toStdString());
    const ToldByHelpers told;
    InTheRack r (true);
    if (r.rack == nullptr) return;
    const auto letGo = [&] { r.engine.letGoOfOld (kf::time::msCounter() + 60000); };
    letGo();
    const auto waiting = r.engine.waitingToGo();
    const Id dev = r.add();
    auto* stand = r.engine.deviceInstance (dev) != nullptr ? kfOf<PluginApart> (r.engine.deviceInstance (dev)) : nullptr;
    CHECK (stand != nullptr);
    if (stand == nullptr) return;
    const auto shown = [&] { return waitUntil ([&] { return r.rack->editorOf (dev) != nullptr && stand->windowShared().shownVisible.load() == 1; }); };
    const auto drawn = [&] (DevicePanel* p)
    {
        auto* e = dynamic_cast<PluginApartEditor*> (p);
        CHECK (e != nullptr);
        if (e == nullptr) return;
        const auto picture = e->picture();
        CHECK (picture.isValid() && ! pictures::looksBlank (picture));
    };
    CHECK (waitUntil ([&] { return told.in() == 1; }));
    const int made = told.times ("made");   // with the one made as it loads, to see whether it has a window
    const auto once = [&]
    {
        CHECK (! stand->hasGone());
        CHECK_EQ (told.times ("made"), made);
        CHECK_EQ (told.in(), 1);
        CHECK_EQ (told.times ("outside"), 0);
    };
    CHECK (shown());
    once();
    const int wide = r.rack->editorOf (dev) != nullptr ? r.rack->editorOf (dev)->getWidth() : 0;
    // Another track, and back, twice: the same window, drawn again.
    for (int i = 0; i < 2; ++i)
    {
        r.c.focusOn (r.other);
        CHECK (waitUntil ([&] { return r.rack->editorOf (dev) == nullptr; }));
        kf::messages::runDispatchLoopUntil (100);
        once();
        r.c.focusOn (r.track);
        CHECK (shown());
        kf::messages::runDispatchLoopUntil (100);
        once();
        if (auto* e = r.rack->editorOf (dev)) { CHECK_EQ (e->getWidth(), wide); drawn (e); }
    }
    // A window of its own, and back.
    r.rack->float_ (dev);
    CHECK (waitUntil ([&] { return stand->windowShared().shownVisible.load() == 1; }));
    kf::messages::runDispatchLoopUntil (100);
    once();
    if (auto* w = r.rack->floatingWindow (dev); w != nullptr && w->panel() != nullptr) drawn (w->panel());
    r.rack->dock (dev);
    CHECK (shown());
    once();
    // Taken off: its helper ends, and what was kept with it, so nothing's left waiting here.
    r.takeOut (dev);
    CHECK (waitUntil ([&] { return r.engine.deviceInstance (dev) == nullptr; }));
    kf::messages::runDispatchLoopUntil (100);
    letGo();
    CHECK_EQ (r.engine.waitingToGo(), waiting);
}

TEST ("plug-ins apart: a plug-in that asks for a bigger window from inside its last ask isn't followed for ever in its helper either")
{
    const ForHelpers asking ("KALIBRE_TEST_ASK_WHEN_STRETCHED", "1");
    const ToldByHelpers told;
    InTheRack r (true);
    if (r.rack == nullptr) return;
    const Id dev = r.add();
    auto* e = dynamic_cast<PluginApartEditor*> (r.rack->editorOf (dev));
    CHECK (e != nullptr);
    if (e == nullptr) return;
    e->setSize (500, 360);
    kf::messages::runDispatchLoopUntil (300);
    CHECK (told.times ("asks 1") >= 1);
    CHECK_EQ (told.times ("asks 3"), 0);
    CHECK (e->getWidth() < 800);
    r.takeOut (dev);
    kf::messages::runDispatchLoopUntil (300);
}
#endif

TEST ("UAT 23 December: a song just opened isn't Edited because its plug-ins say they've changed as they finish loading; it is once one's been turned by hand, or has settled")
{
    const auto d = testVst3();
    CHECK (d.name.isNotEmpty());
    if (d.name.isEmpty()) return;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    auto ref = refOf (d);
    ref.manufacturer.clear();
    ref.uid = 0;
    const Id dev = edit::addDevice (c.project, t, ref, DeviceRole::Instrument);
    c.refresh();
    const auto song = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-uat23-edited.kalibre");
    c.file = song;
    CHECK (c.save());
    // As VST3's setDirty and restartComponent, CLAP's mark_dirty and an AU's do.
    const auto says = [&]
    {
        if (auto* p = engine.deviceInstance (dev)) p->get().tellStateChanged (kf::audio::Processor::Changed::settings);
        kf::messages::runDispatchLoopUntil (20);
    };
    CHECK (c.open (song));
    CHECK (engine.deviceInstance (dev) != nullptr);
    says();
    kf::messages::runDispatchLoopUntil (100);
    says();
    CHECK (! c.dirty);
    auto* knob = engine.deviceInstance (dev)->getParameters()[0];
    knob->beginChangeGesture();
    knob->setValueNotifyingHost (0.4f);
    knob->endChangeGesture();
    kf::messages::runDispatchLoopUntil (20);
    c.dirty = false;
    says();
    CHECK (c.dirty);
    // Settled: believed.
    engine.settleMs = 150;
    CHECK (c.open (song));
    says();
    CHECK (! c.dirty);
    kf::messages::runDispatchLoopUntil (300);
    says();
    CHECK (c.dirty);
    song.deleteFile();
}

TEST ("UAT 22 December: as Kalibre ends each VST3's file is told so (bundleExit), once its plug-ins are gone and not before (never told, Kontakt 8 crashed Kalibre as it quit)")
{
    const auto d = testVst3();
    CHECK (d.name.isNotEmpty());
    auto own = byKalibre (d);
    CHECK (own != nullptr);
    if (own == nullptr) return;
    // The file, as the system has it loaded.
    const kf::File bundle (d.fileOrIdentifier);
   #if KF_MAC
    const auto inside = bundle.getChildFile ("Contents/MacOS").getChildFile (bundle.getFileNameWithoutExtension());
   #else
    kf::File inside;
    for (auto& f : bundle.getChildFile ("Contents").findChildFiles (kf::File::findFiles, true))
        if (f.hasFileExtension ("so;vst3")) inside = f;
   #endif
    kf::DynamicLibrary lib;
    CHECK (lib.open (inside.getFullPathName()));
    auto* started = (int (*)()) lib.getFunction ("kalibreTestStarted");
    CHECK (started != nullptr);
    if (started == nullptr) return;
    CHECK_EQ (started(), 1);
    // The same file written another way is the same file: not started a second time (Build 937).
    const auto file = kf::File (d.fileOrIdentifier);
    auto otherwise = d;
    otherwise.fileOrIdentifier = file.getParentDirectory().getFullPathName() + "//" + file.getFileName();
    CHECK (byKalibre (otherwise) != nullptr);
    kal::editors::Retired::letGoOfAll();
    CHECK_EQ (started(), 1);
   #if KF_WINDOWS
    // Nor by the path of its file inside the bundle, as Windows lists it.
    otherwise.fileOrIdentifier = inside.getFullPathName();
    CHECK (byKalibre (otherwise) != nullptr);
    kal::editors::Retired::letGoOfAll();
    CHECK_EQ (started(), 1);
   #endif
    CHECK (! vst3::endFiles());   // a plug-in of it still open
    CHECK_EQ (started(), 1);
    own = nullptr;
    kal::editors::Retired::letGoOfAll();
    CHECK (vst3::endFiles());
    CHECK_EQ (started(), 0);
    CHECK (vst3::endFiles());   // told once
    CHECK_EQ (started(), 0);
    // Asked for again, it's started again, and plays.
    own = byKalibre (d);
    CHECK (own != nullptr);
    CHECK_EQ (started(), 1);
}

#if KF_MAC
TEST ("UAT 22 December: an Audio Unit's knobs read as the unit has them from the start, not as it says they start (AUReverb2's mix read 50% when it was 0.5%)")
{
    int units = 0, knobs = 0;
    for (const char* name : { "rvb2", "dely", "lpas", "dcmp", "nbeq" })
    {
        const auto found = kal::au::describe (kf::String ("AudioUnit:Effects/aufx,") + name + ",appl");
        if (found.empty()) continue;
        auto own = byKalibre (found.front());
        CHECK (own != nullptr);
        if (own == nullptr) continue;
        ++units;
        std::vector<float> atFirst;
        for (auto* p : own->getParameters()) atFirst.push_back (p->getValue());
        // Its own settings put back: every knob's then read from the unit.
        const auto state = own->getStateInformation();
        own->setStateInformation (state.data(), (int) state.size());
        const auto& after = own->getParameters();
        CHECK_EQ (atFirst.size(), after.size());
        for (size_t i = 0; i < std::min (atFirst.size(), after.size()); ++i, ++knobs)
        {
            const float is = after[i]->getValue();
            if (std::abs (is - atFirst[i]) > 1.0e-4f) std::printf ("    %s, %s: read %f, is %f\n", name, after[i]->getName (64).toRawUTF8(), atFirst[i], is);
            CHECK (std::abs (is - atFirst[i]) <= 1.0e-4f);
        }
    }
    CHECK (units >= 2);
    CHECK (knobs > 5);
}
#endif
