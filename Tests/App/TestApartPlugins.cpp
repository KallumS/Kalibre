// Plug-ins apart, layer 2 (decision 0192; docs/framework/plugins-apart.md):
// a plug-in in a helper of its own sounds exactly as it does in Kalibre. The
// plug-in here is Kalibre Synth, played apart (this test program run again as
// its helper, through the Kalibre framework's kf::apart) and together (hosted
// by JUCE, as Kalibre always has): phase cancellation tests, one render
// turned upside down and added to the other, must leave exact silence, for
// the synth alone and for a whole song with heavy automation and modulation.
#include "Check.h"
#include "Held.h"   // a view in a window of Kalibre's own (0199 layer 7, piece 8, step c)
#include "Clock.h"
#include "Messages.h"
#include "MadeDevice.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Controller.h"
#include "Theme.h"
#include "TopBar.h"
#include "BuiltinInstruments.h"
#include "Edit.h"
#include "Editors.h"
#include "Engine.h"
#include "PluginApartWire.h"
#include "PluginPictures.h"
#include "PluginApart.h"
#include "PluginApartWorkgroup.h"
#include "PluginManager.h"
#include "TimedPlugin.h"
#include "Folders.h"
#include "KontaktLoad.h"
#include "SwipeWatch.h"
#include "Window.h"
#include "AudioFormats.h"
#include "Base64.h"
#include "Files.h"
#include "Streams.h"
#include "System.h"
#include "XmlElement.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#else
 #include "WindowLinux.h"
#endif

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>

using namespace kal;
using kf::String;

namespace
{
constexpr double rate = 48000;
constexpr int block = 256;

// Kalibre Synth apart while it's in scope; nothing else.
struct SynthApart
{
    std::function<bool (const PluginRef&)> before = PluginApart::rule();
    int64_t deadline = PluginApart::deadlineMicros.load();
    SynthApart()
    {
        PluginApart::rule() = [] (const PluginRef& r) { return r.identifier == "synth"; };
        PluginApart::deadlineMicros = 30'000'000;   // never late on a busy machine: this compares sound
    }
    ~SynthApart() { PluginApart::rule() = before; PluginApart::deadlineMicros = deadline; }
};

testing::Made make (PluginManager& pm, bool apart)
{
    std::unique_ptr<SynthApart> scope;
    if (apart) scope = std::make_unique<SynthApart>();
    String error;
    testing::Made p = testing::create (pm, synthRef(), rate, block, error);
    if (p == nullptr) std::printf ("    couldn't make it: %s\n", error.toRawUTF8());
    if (p != nullptr) p->prepareToPlay (rate, block);
    return p;
}

int channelsOf (DeviceInstance& p) { return std::max (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()); }

// An environment variable's words, or `otherwise` (JUCE's SystemStats::getEnvironmentVariable).
kf::String environment (const char* name, const kf::String& otherwise)
{
    const char* v = std::getenv (name);
    return v != nullptr ? kf::String::fromUTF8 (v) : otherwise;
}

// The tests' own scratch folder for these.
kf::File apartFolder()
{
    auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Apart");
    f.createDirectory();
    return f;
}

// A WAV the engine wrote, read back (Kalibre's own reader, JUCE's answers).
kf::audio::Buffer<float> readWav (const kf::File& f)
{
    auto r = kf::audio::Reader::open (f);
    if (r == nullptr) return {};
    kf::audio::Buffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
    return b;
}

// Two seconds of chords, the cutoff swept at blocks' starts, and its
// resonance set once mid-way, as automation and a knob would.
kf::audio::Buffer<float> play (DeviceInstance& p, int blocks = (int) (2 * rate / block))
{
    const int channels = channelsOf (p);
    kf::audio::Buffer<float> all (channels, blocks * block), b (channels, block);
    kf::midi::Buffer midi;
    auto& params = p.getParameters();
    for (int k = 0; k < blocks; ++k)
    {
        b.clear();
        midi.clear();
        if (k % 40 == 0) for (int n : { 48, 55, 60, 64 }) midi.addEvent (kf::midi::Message::noteOn (1, n + k / 40, (std::uint8_t) 100), 17);
        if (k % 40 == 30) for (int n : { 48, 55, 60, 64 }) midi.addEvent (kf::midi::Message::noteOff (1, n + k / 40), 101);
        params[6]->setValue ((float) (0.3 + 0.5 * std::sin (k * 0.05)));
        if (k == blocks / 2) params[7]->setValue (0.8f);
        p.processBlock (b, midi);
        for (int c = 0; c < channels; ++c) all.copyFrom (c, k * block, b, c, 0, block);
    }
    return all;
}

// Phase cancellation: b turned upside down and added to a, at 64 bits (0081).
// What's left is the loudest sample of the sum: exactly 0 when they null.
double leftAfterCancelling (const kf::audio::Buffer<float>& a, const kf::audio::Buffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return 1e9;
    double most = 0;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            most = std::max (most, std::abs ((double) a.getSample (c, i) + (double) -b.getSample (c, i)));
    return most;
}

float loudest (const kf::audio::Buffer<float>& a) { return a.getMagnitude (0, a.getNumSamples()); }
} // namespace

TEST ("plug-ins apart: Kalibre Synth played in its helper cancels bit for bit against it played in Kalibre")
{
    PluginManager pm;
    auto together = make (pm, false), again = make (pm, false), apart = make (pm, true);
    CHECK (together != nullptr && again != nullptr && apart != nullptr);
    if (together == nullptr || again == nullptr || apart == nullptr) return;
    CHECK (kfOf<PluginApart> (apart.get()) != nullptr);
    CHECK (kfOf<PluginApart> (together.get()) == nullptr);

    // What it is, told across.
    CHECK (apart->getName() == together->getName());
    CHECK_EQ (apart->getParameters().size(), together->getParameters().size());
    CHECK_EQ (apart->getTotalNumOutputChannels(), together->getTotalNumOutputChannels());
    CHECK (apart->acceptsMidi() == together->acceptsMidi());
    for (size_t i = 0; i < together->getParameters().size(); ++i)
    {
        CHECK (apart->getParameters()[i]->getName (64) == together->getParameters()[i]->getName (64));
        CHECK_EQ (apart->getParameters()[i]->getValue(), together->getParameters()[i]->getValue());
    }

    const auto a = play (*together), b = play (*again), c = play (*apart);
    CHECK (loudest (a) > 0.01f);                     // it played
    CHECK_EQ (leftAfterCancelling (a, b), 0.0);      // the synth is the same each time (the control)
    CHECK_EQ (leftAfterCancelling (a, c), 0.0);      // and apart, it nulls against JUCE's way
    CHECK_EQ (kfOf<PluginApart> (apart.get())->lateBlocks(), 0);
}

TEST ("plug-ins apart: parameters, their words, and the state go across and back")
{
    PluginManager pm;
    auto together = make (pm, false), apart = make (pm, true);
    if (together == nullptr || apart == nullptr) { CHECK (false); return; }
    auto& tp = together->getParameters();
    auto& ap = apart->getParameters();
    for (size_t i : { 2, 4, 6, 7 }) { tp[i]->setValue (0.25f + 0.1f * (float) i / 7); ap[i]->setValue (0.25f + 0.1f * (float) i / 7); }
    CHECK (ap[6]->getText (0.5f, 64) == tp[6]->getText (0.5f, 64));   // the plug-in's own words for a value

    // A block, so the helper has the values: then they read back as the plug-in has them
    // (rounded to its steps), and its state is the same as the one played here.
    kf::audio::Buffer<float> b (channelsOf (*apart), block);
    kf::midi::Buffer m;
    apart->processBlock (b, m);
    for (size_t i : { 2, 4, 6, 7 }) CHECK_EQ (ap[i]->getValue(), tp[i]->getValue());
    const auto sa = apart->getStateInformation(), st = together->getStateInformation();
    CHECK (sa.size() > 0);
    CHECK (sa == st);

    // A state given to it apart is the state it then has: its values come back as it changes them.
    auto other = make (pm, false);
    other->getParameters()[6]->setValue (0.9f);
    const auto so = other->getStateInformation();
    apart->setStateInformation (so.data(), (int) so.size());
    together->setStateInformation (so.data(), (int) so.size());
    apart->processBlock (b, m);   // the plug-in's own changes are heard after a block
    together->processBlock (b, m);
    CHECK_EQ (ap[6]->getValue(), tp[6]->getValue());
    const auto back = apart->getStateInformation(), backTogether = together->getStateInformation();
    CHECK (back == backTogether);   // the same as the synth in Kalibre gives back
}

TEST ("plug-ins apart: a knob turned while nothing plays is in its settings at once, and settings put back after it aren't undone by it")
{
    PluginManager pm;
    auto together = make (pm, false), apart = make (pm, true);
    CHECK (together != nullptr && apart != nullptr);
    if (together == nullptr || apart == nullptr) return;
    const auto both = [&] (const std::function<void (DeviceInstance&)>& f) { f (*together); f (*apart); };
    const auto before = together->getStateInformation();
    const float was = together->getParameters()[6]->getValue();
    both ([] (DeviceInstance& p) { p.getParameters()[6]->setValue (0.9f); });
    CHECK (together->getStateInformation() != before);
    CHECK (apart->getStateInformation() == together->getStateInformation());
    CHECK_EQ (apart->getParameters()[6]->getValue(), together->getParameters()[6]->getValue());
    // Turned, then settings put back, as Undo does: those are what it has, once it plays too.
    both ([&] (DeviceInstance& p)
    {
        p.getParameters()[6]->setValue (0.3f);
        p.setStateInformation (before.data(), (int) before.size());
        kf::audio::Buffer<float> b (channelsOf (p), block);
        kf::midi::Buffer m;
        b.clear();
        p.processBlock (b, m);
    });
    CHECK_EQ (together->getParameters()[6]->getValue(), was);
    CHECK_EQ (apart->getParameters()[6]->getValue(), was);
    CHECK (apart->getStateInformation() == together->getStateInformation());
}

TEST ("plug-ins apart: a helper that goes is silence at once, never a hang")
{
    PluginManager pm;
    auto apart = make (pm, true);
    auto* stand = kfOf<PluginApart> (apart.get());
    if (stand == nullptr) { CHECK (false); return; }
    kf::audio::Buffer<float> b (channelsOf (*apart), block);
    kf::midi::Buffer m;
    m.addEvent (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100), 0);
    apart->processBlock (b, m);
    CHECK (! stand->hasGone());

    stand->helperProcess().stop();   // as if it crashed
    const auto start = std::chrono::steady_clock::now();
    for (int k = 0; k < 20; ++k)
    {
        for (int c = 0; c < b.getNumChannels(); ++c) b.clear (c, 0, block);
        b.setSample (0, 0, 1.0f);   // what's in the buffer isn't let through
        apart->processBlock (b, m);
    }
    const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
    CHECK (stand->hasGone());
    CHECK_EQ (loudest (b), 0.0f);
    CHECK (ms < 1000);
    // Everything else answers at once too.
    CHECK_EQ (apart->getStateInformation().size(), (size_t) 0);
}

TEST ("plug-ins apart: off unless asked, and never for Kalibre's own devices")
{
    PluginRef ref = synthRef();
    CHECK (! PluginApart::rule() (ref));
    PluginRef vst;
    vst.format = "VST3";
    vst.identifier = "/Library/Audio/Plug-Ins/VST3/Nothing.vst3";
    if (environment ("KALIBRE_PLUGINS_APART", "none") != "all")
        CHECK (! PluginApart::rule() (vst));
}

//==============================================================================
namespace
{
// A song as the musician's are: Kalibre Synth on several tracks, chords, and
// heavy automation (volume, pan and four of the synth's controls, a point
// every sixteenth) and two LFOs on each, as KalibreBench's automated song.
Project automatedSong (int tracks)
{
    Project p;
    p.tempo.setTempoAt (0, 120);
    for (int i = 0; i < tracks; ++i)
    {
        const Id t = edit::addTrack (p, TrackKind::Track, "Synth " + std::to_string (i + 1));
        const Id dev = edit::addDevice (p, t, synthRef(), DeviceRole::Instrument);
        auto& track = *p.track (t);
        auto lane = [&] (AutoTarget::Kind kind, int param, double phase)
        {
            AutoTarget target;
            target.kind = kind;
            target.device = param >= 0 ? dev : 0;
            target.param = param;
            auto& l = edit::laneFor (track, target, 0.5);
            l.id = p.newId();
            for (Tick at = 0; at < PPQ * 16; at += PPQ / 4)
                l.points.push_back ({ at, 0.5 + 0.4 * std::sin (phase + i + (double) at / PPQ * 0.7), at % PPQ == 0 ? 0.3 : 0.0, false });
        };
        lane (AutoTarget::Kind::Volume, -1, 0.0);
        lane (AutoTarget::Kind::Pan, -1, 1.0);
        for (int param : { 4, 6, 7, 9 }) lane (AutoTarget::Kind::DeviceParam, param, (double) param);
        for (int m = 0; m < 2; ++m)
        {
            Modulator mod;
            mod.id = p.newId();
            mod.name = "LFO " + std::to_string (m + 1);
            mod.syncBeats = m == 0 ? 1.0 : 0.75;
            // Not the synth's Noise: its noise is seeded from the clock, so a render with it
            // up is different every time, with or without the framework, and can't null.
            if (m == 0) mod.targets = { { dev, 8, 0.5, "Env Amount" }, { dev, 3, 0.2, "Fine" } };
            else mod.targets = { { dev, 2, 0.1, "Osc 2 Pitch" } };
            track.modulators.push_back (mod);
        }
        const Id c = edit::addMidiClip (p, t, 0, PPQ * 16);
        auto& notes = p.clip (c)->midi.notes;
        for (int k = 0; k < 32; ++k)
        {
            Note n;
            n.id = p.newId();
            n.start = (Tick) k * PPQ / 2;
            n.length = PPQ / 3;
            n.pitch = 36 + (i * 5 + k * 7) % 48;
            n.velocity = 60 + (k * 13) % 60;
            notes.push_back (n);
        }
    }
    return p;
}

kf::audio::Buffer<float> renderSong (const Project& p, double seconds, const String& name)
{
    const auto folder = apartFolder();
    PluginManager plugins;
    Engine engine (plugins);
    Engine::RenderOptions o;
    o.start = 0; o.end = seconds; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = folder.getChildFile (name + ".wav");
    out.deleteFile();
    kf::String error;
    CHECK (engine.render (p, folder, out, o, {}, error));
    return readWav (out);
}
} // namespace

TEST ("plug-ins apart: a whole song with heavy automation and modulation nulls against JUCE's way")
{
    const auto song = automatedSong (4);
    const double seconds = 6;   // 12 beats at 120: the notes, every lane's points, both LFOs
    const auto juceWay = renderSong (song, seconds, "together");
    const auto again = renderSong (song, seconds, "together-again");
    int asked = 0;
    kf::audio::Buffer<float> kalibreWay;
    {
        SynthApart scope;
        PluginApart::rule() = [&] (const PluginRef& r) { if (r.identifier != "synth") return false; ++asked; return true; };
        kalibreWay = renderSong (song, seconds, "apart");
    }
    CHECK (asked >= 4);                                     // every track's synth was played apart
    CHECK (juceWay.getNumSamples() >= (int) (seconds * rate) - 1);
    CHECK (loudest (juceWay) > 0.01f);                      // there's music to cancel
    CHECK_EQ (leftAfterCancelling (juceWay, again), 0.0);   // Kalibre renders the same each time (the control)
    CHECK_EQ (leftAfterCancelling (juceWay, kalibreWay), 0.0);
}

//==============================================================================
namespace
{
PluginRef testDevice (const String& identifier)
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = identifier.toStdString();
    r.name = identifier.toStdString();
    r.manufacturer = "Kalibre";
    return r;
}

// One device made both ways, set up alike, played alike: noise in on every
// channel, notes in; its sound must null and its MIDI out be the same, event
// for event. `setUp` runs on each (enabling a bus, setting a parameter).
void nullsApart (const String& identifier, std::function<void (DeviceInstance&)> setUp = {})
{
    PluginManager pm;
    String error;
    testing::Made together = testing::create (pm, testDevice (identifier), rate, block, error);
    testing::Made apart;
    {
        SynthApart scope;
        PluginApart::rule() = [&] (const PluginRef& r) { return String (r.identifier) == identifier; };
        apart = pm.create (testDevice (identifier), rate, block, error);
    }
    CHECK (together != nullptr && apart != nullptr && kfOf<PluginApart> (apart.get()) != nullptr);
    if (together == nullptr || apart == nullptr) { std::printf ("    %s: %s\n", identifier.toRawUTF8(), error.toRawUTF8()); return; }
    for (auto* p : { together.get(), apart.get() })
    {
        if (setUp) setUp (*p);
        p->prepareToPlay (rate, block);
    }
    CHECK (apart->getBusesLayout() == together->getBusesLayout());
    CHECK_EQ (apart->getLatencySamples(), together->getLatencySamples());
    CHECK (apart->producesMidi() == together->producesMidi());

    const int channels = channelsOf (*together), blocks = (int) (rate / block);
    CHECK_EQ (channelsOf (*apart), channels);
    kf::audio::Buffer<float> heard[2] { kf::audio::Buffer<float> (channels, blocks * block), kf::audio::Buffer<float> (channels, blocks * block) };
    std::vector<String> midiHeard[2];
    for (int which = 0; which < 2; ++which)
    {
        auto& p = which == 0 ? *together : *apart;
        kf::Random noise (42);
        kf::audio::Buffer<float> b (channels, block);
        kf::midi::Buffer m;
        for (int k = 0; k < blocks; ++k)
        {
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < block; ++i) b.setSample (c, i, noise.nextFloat() * 2 - 1);
            m.clear();
            if (k % 10 == 0) m.addEvent (kf::midi::Message::noteOn (1, 60 + k % 12, (std::uint8_t) 90), 5);
            if (k % 10 == 7) m.addEvent (kf::midi::Message::noteOff (1, 60 + (k - 7) % 12), 200);
            p.processBlock (b, m);
            for (int c = 0; c < channels; ++c) heard[which].copyFrom (c, k * block, b, c, 0, block);
            for (const auto e : m)
            {
                std::string hex;
                char two[4];
                for (int i = 0; i < e.numBytes; ++i) { std::snprintf (two, sizeof (two), i == 0 ? "%02x" : " %02x", e.data[i]); hex += two; }
                midiHeard[which].push_back (String (k * block + e.samplePosition) + " " + String (hex.c_str()));
            }
        }
    }
    CHECK_EQ (leftAfterCancelling (heard[0], heard[1]), 0.0);
    CHECK (midiHeard[0] == midiHeard[1]);
    CHECK_EQ (kfOf<PluginApart> (apart.get())->lateBlocks(), 0);
}
} // namespace

TEST ("plug-ins apart: Kalibre's test devices null against JUCE's way: MIDI out, latency, a parameter, a sidechain, several outputs")
{
    nullsApart ("test-arp");                     // MIDI it makes
    nullsApart ("test-latency:300");             // its latency told, and its delay
    nullsApart ("test-param-gain", [] (DeviceInstance& p) { p.getParameters()[0]->setValue (0.37f); });
    nullsApart ("test-sidechain", [] (DeviceInstance& p)
    {
        auto l = p.getBusesLayout();
        if (l.inputs.size() > 1) l.inputs[1] = 2;   // stereo
        CHECK (p.setBusesLayout (l));            // the sidechain turned on, as the engine does when one's routed to it
    });
    nullsApart ("test-multiout", [] (DeviceInstance& p)
    {
        auto l = p.getBusesLayout();
        if (l.outputs.size() > 1) l.outputs[1] = 2;   // stereo
        CHECK (p.setBusesLayout (l));            // its second output turned on
    });
}

//==============================================================================
// Crashes (layer 4): a plug-in that crashes in its helper stops only itself.
TEST ("plug-ins apart: a plug-in that crashes stops only itself: the message line names it and why, its helper's report names it, its settings are kept, and Load Again brings it back as it was")
{
    SynthApart scope;
    PluginApart::rule() = [] (const PluginRef& r) { return r.identifier == "test-crash"; };
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums");
    const Id dev = edit::addDevice (c.project, t, testDevice ("test-crash"), DeviceRole::AudioFx);
    c.refresh();
    auto* held = engine.deviceInstance (dev);
    auto* stand = kfOf<PluginApart> (held);
    CHECK (stand != nullptr);
    if (stand == nullptr) return;
    // A block of a steady 0.5 through it: what comes out.
    auto through = [] (DeviceInstance& p)
    {
        kf::audio::Buffer<float> b (std::max ({ 2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels() }), block);
        b.clear();
        for (int i = 0; i < block; ++i) b.setSample (0, i, 0.5f);
        kf::midi::Buffer m;
        p.processBlock (b, m);
        return b.getSample (0, block - 1);
    };
    auto settle = [] (int ms) { kf::messages::runDispatchLoopUntil (ms); };

    stand->getParameters()[0]->setValue (0.5f);   // its gain
    through (*held);
    CHECK_EQ (through (*held), 0.25f);
    c.storeDeviceStates();                        // kept, as a save or the autosave keeps it
    const auto kept = c.project.device (dev)->state;
    CHECK (! kept.empty());
    // A knob turned since, then, over a second later, the one that crashes it.
    stand->getParameters()[0]->setValue (0.75f);
    CHECK_EQ (through (*held), 0.375f);
    settle (1200);

    const auto reports = kf::folders::support().getChildFile ("Crash Reports");
    for (auto& f : reports.findChildFiles (kf::File::findFiles, false, "Kalibre Plug-in Crash *.txt")) f.deleteFile();
    stand->getParameters()[1]->setValue (1.0f);   // Crash: its next block crashes
    const auto start = std::chrono::steady_clock::now();
    CHECK_EQ (through (*held), 0.0f);            // silence, and Kalibre goes on
    CHECK (stand->hasGone());
    CHECK (std::chrono::steady_clock::now() - start < std::chrono::seconds (2));
    for (int i = 0; i < 100 && ! c.message.contains ("Crash Test"); ++i) settle (20);
    std::printf ("    the message line: %s\n", c.message.toRawUTF8());
    CHECK (c.message.contains ("Crash Test"));    // which plug-in
    CHECK (c.message.contains ("Drums"));         // on which track
    CHECK (c.message.contains ("bad memory access"));   // why, from its helper's report
    CHECK (c.messageIsWarning);

    // Its helper's own report, where Kalibre's are, naming the plug-in, and not
    // taken at the next start for Kalibre's own crash.
    const auto written = reports.findChildFiles (kf::File::findFiles, false, "Kalibre Plug-in Crash *.txt");
    CHECK_EQ (written.size(), 1);
    if (! written.empty())   // Kalibre's files (an API move)
    {
        const auto text = written[0].loadFileAsString();
        CHECK (text.contains ("In the plug-in: Crash Test"));
        CHECK (text.contains ("a bad memory access"));
    }
    CHECK (reports.findChildFiles (kf::File::findFiles, false, "Kalibre Crash *.txt").empty());

    // Saved now, the song keeps the settings it had, not an empty state (it was "0.", 11 December).
    c.storeDeviceStates();
    auto gainIn = [] (const std::string& state)
    {
        std::string m;
        kf::base64::blockFromText (String (state.c_str()), m);
        return m.size() >= 4 ? kf::MemoryInputStream (m, false).readFloat() : -1.0f;
    };
    // What Kalibre last had from it: as saved above, or newer if Kalibre asked again since.
    const float saved = gainIn (c.project.device (dev)->state);
    CHECK_EQ (gainIn (kept), 0.5f);
    CHECK (saved == 0.5f || saved == 0.75f);
    CHECK_EQ (c.messageAction, String ("Load Again"));

    // The message line shows it, with Load Again beside it; clicked: a new helper,
    // the settings last kept and the knob turned since; not the Crash that was
    // set in its last second.
    theme::LookAndFeel look;
    {
        testing::Held<TopBar> bar (c);   // in a window of Kalibre's own (0199 layer 7, piece 8)
        bar.setSize (1500, bar->preferredHeight());
        settle (300);   // its timer brings it up to date
        theme::HouseButton* loadAgain = nullptr;
        for (auto* ch : bar->children())
            if (auto* b = dynamic_cast<theme::HouseButton*> (ch); b != nullptr && b->isVisible() && b->getButtonText() == "Load Again") loadAgain = b;
        CHECK (loadAgain != nullptr);
        const auto folder = environment ("KALIBRE_APART_PICTURES", {});
        if (folder.isNotEmpty())
        {
            kf::File (folder).createDirectory();
            bar.snapshot (2.0f).writePng (kf::File (folder).getChildFile ("message-line-load-again.png"));
        }
        if (loadAgain != nullptr && loadAgain->onClick) loadAgain->onClick();
    }
    auto* again = kfOf<PluginApart> (engine.deviceInstance (dev));
    CHECK (again != nullptr);
    if (again == nullptr) return;
    CHECK (! again->hasGone());
    CHECK_EQ (again->getParameters()[0]->getValue(), 0.75f);
    CHECK_EQ (again->getParameters()[1]->getValue(), 0.0f);
    through (*engine.deviceInstance (dev));
    CHECK_EQ (through (*engine.deviceInstance (dev)), 0.375f);   // it plays again, as it was
    CHECK (c.message.startsWith ("Loaded again"));
    CHECK (c.messageAction.isEmpty());
    CHECK (c.stoppedPlugins.empty());
}

//==============================================================================
// Its window (layer 3): the helper shows the plug-in's own window over wherever
// Kalibre shows the stand-in's editor, at the size the plug-in is in Kalibre.
namespace
{
bool waitFor (std::function<bool()> done, int ms = 5000)
{
    for (int waited = 0; waited < ms && ! done(); waited += 10)
        kf::messages::runDispatchLoopUntil (10);
    return done();
}

// A window of Kalibre's own on the screen, as Kalibre's main window holds the rack (0199
// layer 7, piece 6): its view drawn dark, things put in it at their places.
#if KF_MAC
using OwnSystemWindow = kf::ui::MacWindow;
#elif KF_WINDOWS
using OwnSystemWindow = kf::ui::WindowsWindow;
#else
using OwnSystemWindow = kf::ui::LinuxWindow;
#endif
struct Backdrop : kf::ui::View
{
    void paint (kf::draw::Canvas& c) override { c.setColour (kf::draw::Colour (0xff2f4f4f)); c.fillRect (localBounds()); }
};
OwnSystemWindow::Options at (kf::draw::Rect frame)
{
    OwnSystemWindow::Options o;
    o.title = "Plug-in apart";
    o.frame = frame;
    return o;
}
struct OwnScreen
{
    explicit OwnScreen (kf::draw::Rect frame) : window (root, at (frame)) { window.show (false); }
    ~OwnScreen() { window.hide(); }
    kf::draw::IntRect screenAreaOf (const kf::ui::View& v) { return window.window().screenAreaOf (v).toNearestInt(); }
    Backdrop root;
    OwnSystemWindow window;
};

// What the helper last showed is what Kalibre last asked for, there.
bool shownAt (wire::Window& w, kf::draw::IntRect r)
{
    return w.open.load() == 1 && w.shown.load() == w.placed.load() && w.shownVisible.load() == 1
        && kf::draw::IntRect (w.shownX.load(), w.shownY.load(), w.shownWidth.load(), w.shownHeight.load()) == r;
}
bool hidden (wire::Window& w) { return w.shown.load() == w.placed.load() && w.shownVisible.load() == 0; }

// KALIBRE_APART_LOOK=<ms>: held there that long, for a person (or a screenshot) to look.
// Its picture, as the helper shows it: something there, not one colour. With
// KALIBRE_APART_PICTURES=<folder> it's kept there to be looked at.
bool pictured (PluginApartEditor& e, const String& name)
{
    const auto img = e.picture();   // Kalibre's own picture (0199 layer 7, piece 6)
    if (auto folder = environment ("KALIBRE_APART_PICTURES", {}); folder.isNotEmpty() && img.isValid())
    {
        auto f = kf::File (folder).getChildFile (name + ".png");
        f.deleteFile();
        img.writePng (f);
    }
    return img.isValid() && ! pictures::looksBlank (img);
}

void lookFor (const char* what)
{
    const int ms = environment ("KALIBRE_APART_LOOK", "0").getIntValue();
    if (ms <= 0) return;
    std::printf ("    look: %s\n", what);
    std::fflush (stdout);
    kf::messages::runDispatchLoopUntil (ms);
}
} // namespace

TEST ("plug-ins apart: its own window is shown where Kalibre shows it, follows it, and is the size it is in Kalibre")
{
    PluginManager pm;
    auto together = make (pm, false), apart = make (pm, true);
    auto* stand = kfOf<PluginApart> (apart.get());
    if (together == nullptr || stand == nullptr) { CHECK (false); return; }
    CHECK (testing::hasWindow (*apart) == testing::hasWindow (*together));
    CHECK (testing::hasWindow (*apart));

    // Each opened as Kalibre opens a device's window, in a window of Kalibre's own (0199 layer 7, piece 8).
    auto inKalibre = testing::openedWindow (*together), shown = testing::openedWindow (*apart);
    CHECK (*inKalibre && *shown);
    if (! *inKalibre || ! *shown) return;
    CHECK (dynamic_cast<PluginApartEditor*> (shown->get()) != nullptr);
    CHECK_EQ ((*shown)->getWidth(), (*inKalibre)->getWidth());
    CHECK_EQ ((*shown)->getHeight(), (*inKalibre)->getHeight());
    CHECK ((*shown)->isResizable() == (*inKalibre)->isResizable());
    auto& w = stand->windowShared();
    CHECK_EQ (w.open.load(), 1);

    // Kalibre's side as Kalibre holds it: the device's panel, a view of Kalibre's own (0199 layer 7, piece 6).
    shown.reset();
    CHECK (waitFor ([&] { return w.open.load() == 0; }));
    editors::Owned own (editors::open (*apart));
    auto* standIn = dynamic_cast<PluginApartEditor*> (own.get());
    CHECK (standIn != nullptr);
    if (standIn == nullptr) return;
    CHECK (waitFor ([&] { return w.open.load() == 1; }));
    const int width = standIn->getWidth(), height = standIn->getHeight();

    // In a window of its own: where the editor is.
    OwnScreen window ({ 140, 160, (float) width + 80, (float) height + 100 });
    window.root.add (*standIn);
    standIn->setBounds (kf::draw::Rect { 30, 40, (float) width, (float) height });
    CHECK (waitFor ([&] { return shownAt (w, window.screenAreaOf (*standIn)); }));
    lookFor ("whole, in a window of its own");
    CHECK (pictured (*standIn, "whole"));

    // The window moved: it follows.
    window.window.setFrame ({ 260, 210, (float) width + 80, (float) height + 100 });
    CHECK (waitFor ([&] { return shownAt (w, window.screenAreaOf (*standIn)); }));

    // In the rack: cut to the part showing, and shrunk to fit (0058), as the rack's clip holds it.
    struct Part : kf::ui::View
    {
        void paint (kf::draw::Canvas& c) override { c.setColour (kf::draw::Colour (0xffffa500)); c.fillRect (localBounds()); }
    } part;
    window.root.add (part);
    part.setBounds (kf::draw::Rect { 20, 30, (float) (width / 2), (float) (height / 2) });
    window.root.remove (*standIn);
    part.add (*standIn);
    standIn->setBounds (kf::draw::Rect { 0, 0, (float) width, (float) height });
    standIn->setTransform (kf::draw::Transform::scaled (0.5f).translated (-15, -25));
    // What shows: the part, but for what the half-size plug-in, moved up and left, leaves empty.
    const auto showing = [&] { return window.screenAreaOf (part).withTrimmedRight (15).withTrimmedBottom (25); };
    CHECK (waitFor ([&] { return shownAt (w, showing()); }));
    CHECK_EQ (w.offsetX.load(), -15);
    CHECK_EQ (w.offsetY.load(), -25);
    CHECK_EQ (w.scale.load(), 0.5f);
    lookFor ("cut and shrunk to half, as in the rack");
    CHECK (pictured (*standIn, "cut-and-shrunk"));

    // Hidden with what it's in; shown again with it.
    part.setVisible (false);
    CHECK (waitFor ([&] { return hidden (w); }));
    part.setVisible (true);
    CHECK (waitFor ([&] { return shownAt (w, showing()); }));

    // Asked for another size, it takes what the plug-in takes in Kalibre.
    if ((*inKalibre)->isResizable())
    {
        const int wider = (*inKalibre)->getWidth() + 60, taller = (*inKalibre)->getHeight() + 30;
        inKalibre->setSize (wider, taller);
        standIn->setBounds (kf::draw::Rect { 0, 0, (float) wider, (float) taller });
        CHECK_EQ (standIn->getWidth(), (*inKalibre)->getWidth());
        CHECK_EQ (standIn->getHeight(), (*inKalibre)->getHeight());
    }

    // Closed: the helper's window goes.
    part.remove (*standIn);
    own.reset();
    CHECK (waitFor ([&] { return w.open.load() == 0; }));
}

TEST ("plug-ins apart: a press in a window of Kalibre's own brings the plug-in's window back over it, as a click anywhere in Kalibre did with JUCE's windows (0199 layer 7, piece 6, step 11)")
{
    PluginManager pm;
    auto apart = make (pm, true);
    auto* stand = kfOf<PluginApart> (apart.get());
    if (stand == nullptr) { CHECK (false); return; }
    auto& w = stand->windowShared();
    editors::Owned own (editors::open (*apart));
    auto* standIn = dynamic_cast<PluginApartEditor*> (own.get());
    CHECK (standIn != nullptr);
    if (standIn == nullptr) return;
    CHECK (waitFor ([&] { return w.open.load() == 1; }));
    OwnScreen window ({ 140, 160, (float) standIn->getWidth() + 80, (float) standIn->getHeight() + 100 });
    window.root.add (*standIn);
    standIn->setBounds (kf::draw::Rect { 30, 40, (float) standIn->getWidth(), (float) standIn->getHeight() });
    CHECK (waitFor ([&] { return shownAt (w, window.screenAreaOf (*standIn)); }));
    // Pressed twice beside the plug-in, a moment apart: each time it's raised again.
    for (int press = 0; press < 2; ++press)
    {
        const auto before = w.raise.load();
        window.window.window().mouseDown ({ 10, 10 }, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), 1.0 + press);
        window.window.window().mouseUp ({ 10, 10 }, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), 1.05 + press);
        CHECK (waitFor ([&] { return w.raise.load() != before; }));
    }
    window.root.remove (*standIn);
    own.reset();
    CHECK (waitFor ([&] { return w.open.load() == 0; }));
}

//==============================================================================
// Speed (layer 5): a call to a helper is mostly waiting (waking it, and its answer
// coming back), so a thread waiting for one starts what else is ready, other
// helpers' calls among them: plug-ins apart beside each other play at once.
TEST ("plug-ins apart: plug-ins apart beside each other play at once, even on one thread")
{
    if (kf::system::numCpus() < 3) { std::printf ("  (under three cores here: nothing to play at once)\n"); return; }
    PluginManager plugins;
    Project p;
    std::vector<Id> devices;
    for (int i = 0; i < 4; ++i)
        devices.push_back (edit::addDevice (p, edit::addTrack (p, TrackKind::Track, "Busy " + std::to_string (i)), testDevice ("test-busy:2"), DeviceRole::AudioFx));
    Engine::RenderOptions o;
    o.start = 0; o.end = 0.5; o.tail = 0; o.dither = false; o.bitDepth = 32;
    kf::String error;
    // The plan on the audio thread alone, so only overlapping the calls can make it faster.
    // The fastest of three: a shared machine (the CI's) can hold one render up.
    const auto folder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Apart");
    folder.createDirectory();
    auto fastest = [&] (Engine& engine)
    {
        engine.setParallel (false);
        double best = 1.0e9;
        for (int i = 0; i < 3; ++i)
        {
            const auto start = kf::time::msCounterHiRes();
            CHECK (engine.render (p, folder, folder.getChildFile ("busy-apart.wav"), o, {}, error));
            best = std::min (best, kf::time::msCounterHiRes() - start);
        }
        return best;
    };
    Engine inKalibre (plugins);
    const double together = fastest (inKalibre);
    SynthApart scope;
    PluginApart::rule() = [] (const PluginRef& r) { return r.identifier.rfind ("test-busy", 0) == 0; };
    Engine engine (plugins);
    const double apart = fastest (engine);
    int helpers = 0;
    for (auto d : devices) helpers += kfOf<PluginApart> (engine.deviceInstance (d)) != nullptr ? 1 : 0;
    CHECK_EQ (helpers, 4);
    std::printf ("  4 x 2 ms a block on one thread: %.0f ms in Kalibre, %.0f ms apart (the fastest of three)\n", together, apart);
    CHECK (apart < together * 0.7);
}

// A block with automation is played in pieces, cut every 16 samples along a ramp
// (0089); a plug-in apart gets the block in one call with where each piece starts,
// and its helper cuts it the same (layer 5: a call a piece was 16 round trips a block).
TEST ("plug-ins apart: a block with automation goes to the helper in one call, cut in the same pieces")
{
    PluginManager pm;
    auto apart = make (pm, true);
    auto together = make (pm, false);
    CHECK (kfOf<PluginApart> (apart.get()) != nullptr);
    if (apart == nullptr || together == nullptr) return;
    auto* stand = kfOf<PluginApart> (apart.get());
    // Each held as the graph holds it (0199 layer 7, piece 5c): in a device of its own.
    DeviceInstance a (std::make_unique<TimedPlugin> (apart.take())), t (std::make_unique<TimedPlugin> (together.take()));
    kf::audio::Buffer<float> results[2];
    int i = 0;
    for (auto* d : { &a, &t })
    {
        auto* p = kfOf<TimedPlugin> (d);
        d->setRateAndBufferSizeDetails (rate, block);
        d->prepareToPlay (rate, block);
        const int channels = std::max (d->getTotalNumInputChannels(), d->getTotalNumOutputChannels());
        kf::audio::Buffer<float> all (channels, 8 * block), b (channels, block);
        for (int k = 0; k < 8; ++k)
        {
            // The cutoff ramped through the block, as a drawn line plays it.
            auto& c = p->curves[0];
            c.param = p->deviceInstance().getParameters()[6];   // the device's own (0199 layer 7, piece 5c)
            for (int s = 0; s < block; ++s) c.values[(size_t) s] = 0.2f + 0.6f * (float) (k * block + s) / (8.0f * block);
            std::fill (p->breaks.begin(), p->breaks.end(), (std::uint8_t) 0);
            p->curveCount = 1;
            p->curveSamples = block;
            kf::midi::Buffer midi;
            if (k == 0) { const auto on = kf::midi::Message::noteOn (1, 48, (std::uint8_t) 100); midi.addEvent (on.getRawData(), on.getRawDataSize(), 5); }
            b.clear();
            const auto before = stand->soundCalls();
            kf::audio::Buffer<float> view (b.getArrayOfWritePointers(), channels, block);
            d->processBlock (view, midi);
            if (d == &a) CHECK_EQ ((int) (stand->soundCalls() - before), 1);
            for (int ch = 0; ch < channels; ++ch) all.copyFrom (ch, k * block, b, ch, 0, block);
        }
        results[i++] = all;
    }
    CHECK_EQ (leftAfterCancelling (results[0], results[1]), 0.0);
    CHECK (loudest (results[0]) > 0.01f);
}

// The Mac (layer 5): a helper's playing thread joins Kalibre's audio workgroup, so
// macOS schedules it as part of Kalibre's audio. Kalibre hands it over by name (a
// workgroup belongs to one process); here the default output's, as nothing plays.
TEST ("plug-ins apart: on the Mac, a helper's playing thread joins Kalibre's audio workgroup")
{
   #if KF_MAC
    const auto device = apartworkgroup::defaultOutputDevice();
    if (device.isEmpty()) { std::printf ("  (no audio output here: no workgroup to join)\n"); return; }
    apartworkgroup::setDevice (device);
    CHECK (apartworkgroup::serviceName().isNotEmpty());
    PluginManager pm;
    auto apart = make (pm, true);
    auto* stand = kfOf<PluginApart> (apart.get());
    CHECK (stand != nullptr);
    if (stand == nullptr) return;
    kf::audio::Buffer<float> b (std::max (2, channelsOf (*apart)), block);
    kf::midi::Buffer m;
    apart->processBlock (b, m);
    std::printf ("  %s's workgroup: %s\n", device.toRawUTF8(), stand->inWorkgroup() ? "joined" : "not joined");
    CHECK (stand->inWorkgroup());
    apartworkgroup::setDevice ({});
   #else
    std::printf ("  (the Mac's only)\n");
   #endif
}

//==============================================================================
// The parity list's last "not yet"s (docs/framework/plugins-apart.md): each
// checked the same both ways.
namespace
{
// The test plug-in the build makes (Kalibre Test Plugin, VST3): programs, a
// knob it turns itself (its top note turns Width), latency, a window.
PluginRef testPluginRef()
{
    PluginRef r;
   #ifdef KALIBRE_TEST_VST3
    const auto found = vst3::describe (String (KALIBRE_TEST_VST3));   // as JUCE's scan describes it
    if (found.empty()) return r;
    r.format = "VST3";
    r.identifier = found[0].fileOrIdentifier.toStdString();
    r.name = found[0].name.toStdString();
    if (auto xml = found[0].createXml()) r.description = xml->toString().toStdString();
   #endif
    return r;
}

testing::Made makeTestPlugin (PluginManager& pm, bool apart)
{
    const auto ref = testPluginRef();
    if (ref.identifier.empty()) return nullptr;
    SynthApart scope;
    PluginApart::rule() = [apart, id = ref.identifier] (const PluginRef& r) { return apart && r.identifier == id; };
    String error;
    testing::Made p = testing::create (pm, ref, rate, block, error);
    if (p == nullptr) std::printf ("    couldn't make it: %s\n", error.toRawUTF8());
    CHECK (p == nullptr || (kfOf<PluginApart> (p.get()) != nullptr) == apart);
    return p;
}

kf::audio::Buffer<float> playNotes (DeviceInstance& p, int blocks)
{
    const int channels = channelsOf (p);
    kf::audio::Buffer<float> all (channels, blocks * block), b (channels, block);
    kf::midi::Buffer midi;
    for (int k = 0; k < blocks; ++k)
    {
        b.clear();
        midi.clear();
        if (k % 8 == 0) midi.addEvent (kf::midi::Message::noteOn (1, 60 + k % 7, (std::uint8_t) 100), 3);
        if (k % 8 == 5) midi.addEvent (kf::midi::Message::noteOff (1, 60 + (k - 5) % 7), 9);
        p.processBlock (b, midi);
        for (int c = 0; c < channels; ++c) all.copyFrom (c, k * block, b, c, 0, block);
    }
    return all;
}

} // namespace

TEST ("plug-ins apart: freezing a track (its render alone) nulls against JUCE's way")
{
    const auto song = automatedSong (2);
    const Track* first = nullptr;
    for (auto& t : song.tracks) if (t.name == "Synth 1") first = &t;
    CHECK (first != nullptr);
    if (first == nullptr) return;
    auto folder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Apart");
    folder.createDirectory();
    const auto freeze = [&] (bool apart, const String& name)
    {
        std::unique_ptr<SynthApart> scope;
        if (apart) scope = std::make_unique<SynthApart>();
        PluginManager plugins;
        Engine engine (plugins);
        const auto out = folder.getChildFile (name + ".wav");
        out.deleteFile();
        kf::String error;
        CHECK (engine.renderTrack (song, first->id, folder, out, 0, 4, 0, error));
        if (error.isNotEmpty()) std::printf ("    %s\n", error.toRawUTF8());
        return readWav (out);
    };
    const auto together = freeze (false, "frozen-together");
    const auto apart = freeze (true, "frozen-apart");
    std::printf ("  frozen: %d samples both ways? %s; what's left cancelling: %g\n", together.getNumSamples(),
                 together.getNumSamples() == apart.getNumSamples() ? "yes" : "no", leftAfterCancelling (together, apart));
    CHECK (loudest (together) > 0.01f);
    CHECK_EQ (leftAfterCancelling (together, apart), 0.0);
}

TEST ("plug-ins apart: a plug-in that can't be opened says why in the same words both ways")
{
    PluginRef missing;
    missing.format = "VST3";
    missing.identifier = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("No Such Plug-in.vst3").getFullPathName().toStdString();
    missing.name = "No Such Plug-in";
    PluginManager pm;
    String together, apart;
    testing::Made a = testing::create (pm, missing, rate, block, together);
    testing::Made b;
    {
        SynthApart scope;
        PluginApart::rule() = [] (const PluginRef& r) { return r.name == "No Such Plug-in"; };
        b = pm.create (missing, rate, block, apart);
    }
    std::printf ("  in Kalibre: \"%s\"; apart: \"%s\"\n", together.toRawUTF8(), apart.toRawUTF8());
    CHECK (a == nullptr && b == nullptr);
    CHECK (together.isNotEmpty());
    CHECK (apart == together);
}

TEST ("plug-ins apart: programs: the list, the one chosen, renamed, and the sound after a change are as in Kalibre")
{
    PluginManager pm;
    auto together = makeTestPlugin (pm, false);
    auto apart = makeTestPlugin (pm, true);
    CHECK (together != nullptr && apart != nullptr);
    if (together == nullptr || apart == nullptr) return;
    CHECK (together->getNumPrograms() > 1);
    CHECK_EQ (apart->getNumPrograms(), together->getNumPrograms());
    for (int i = 0; i < together->getNumPrograms(); ++i) CHECK (apart->getProgramName (i) == together->getProgramName (i));
    CHECK_EQ (apart->getCurrentProgram(), together->getCurrentProgram());
    for (auto* p : { together.get(), apart.get() })
    {
        p->setCurrentProgram (1);
        // Renamed: Kalibre passes no rename to a plug-in, either way (JUCE's face for a
        // device dropped it), so there's none to give (0199 layer 7, piece 8, step d).
        p->prepareToPlay (rate, block);
    }
    kf::messages::runDispatchLoopUntil (100);   // a latency the program changed, passed on
    CHECK_EQ (apart->getCurrentProgram(), together->getCurrentProgram());
    CHECK (apart->getProgramName (1) == together->getProgramName (1));
    CHECK_EQ (apart->getLatencySamples(), together->getLatencySamples());
    const auto a = playNotes (*together, 80), b = playNotes (*apart, 80);
    std::printf ("  program %d (\"%s\"): latency %d both ways? %s; what's left cancelling: %g\n", apart->getCurrentProgram(),
                 apart->getProgramName (1).toRawUTF8(), together->getLatencySamples(),
                 apart->getLatencySamples() == together->getLatencySamples() ? "yes" : "no", leftAfterCancelling (a, b));
    CHECK (loudest (a) > 0.01f);
    CHECK_EQ (leftAfterCancelling (a, b), 0.0);
    CHECK (together->getStateInformation() == apart->getStateInformation());
}

TEST ("plug-ins apart: a program chosen after a knob turned while nothing plays isn't undone by it")
{
    PluginManager pm;
    auto together = makeTestPlugin (pm, false), apart = makeTestPlugin (pm, true);
    CHECK (together != nullptr && apart != nullptr);
    if (together == nullptr || apart == nullptr) return;
    for (auto* p : { together.get(), apart.get() })
    {
        for (auto* k : p->getParameters()) k->setValue (0.35f);
        p->setCurrentProgram (1);
        playNotes (*p, 4);
    }
    CHECK (apart->getStateInformation() == together->getStateInformation());
}

TEST ("plug-ins apart: a knob the plug-in turns itself reaches Kalibre's listeners as in Kalibre, gestures and all")
{
    PluginManager pm;
    auto together = makeTestPlugin (pm, false);
    auto apart = makeTestPlugin (pm, true);
    CHECK (together != nullptr && apart != nullptr);
    if (together == nullptr || apart == nullptr) return;
    struct Heard : DeviceInstance::Listener
    {
        int index = -1, begun = 0, ended = 0;
        std::vector<float> values;
        void audioProcessorParameterChanged (DeviceInstance*, int i, float v) override { if (i == index) values.push_back (v); }
        void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin (DeviceInstance*, int i) override { if (i == index) ++begun; }
        void audioProcessorParameterChangeGestureEnd (DeviceInstance*, int i) override { if (i == index) ++ended; }
    };
    const auto widthOf = [] (DeviceInstance& p)
    {
        for (auto* q : p.getParameters()) if (q->getName (64) == "Width") return q->getParameterIndex();
        return -1;
    };
    Heard a, b;
    a.index = widthOf (*together);
    b.index = widthOf (*apart);
    CHECK (a.index >= 0 && a.index == b.index);
    if (a.index < 0) return;
    together->addListener (&a);
    apart->addListener (&b);
    for (auto* p : { together.get(), apart.get() })
    {
        p->prepareToPlay (rate, block);
        kf::audio::Buffer<float> buffer (channelsOf (*p), block);
        for (int k = 0; k < 4; ++k)
        {
            buffer.clear();
            kf::midi::Buffer midi;
            if (k == 1) midi.addEvent (kf::midi::Message::noteOn (1, 127, (std::uint8_t) 100), 10);
            p->processBlock (buffer, midi);
        }
    }
    kf::messages::runDispatchLoopUntil (200);
    std::printf ("  Width: %.4f and %.4f; told %d and %d times; gestures %d/%d and %d/%d\n",
                 together->getParameters()[a.index]->getValue(), apart->getParameters()[b.index]->getValue(),
                 (int) a.values.size(), (int) b.values.size(), a.begun, a.ended, b.begun, b.ended);
    CHECK (! a.values.empty());
    CHECK (a.values == b.values);
    CHECK_EQ (apart->getParameters()[b.index]->getValue(), together->getParameters()[a.index]->getValue());
    CHECK_EQ (b.begun, a.begun);
    CHECK_EQ (b.ended, a.ended);
    together->removeListener (&a);
    apart->removeListener (&b);
}

TEST ("plug-ins apart: last touched and MIDI learn: a knob turned on a plug-in apart is the one automated, and a learned controller turns it")
{
    for (bool apart : { false, true })
    {
        std::unique_ptr<SynthApart> scope;
        if (apart) scope = std::make_unique<SynthApart>();
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Bass");
        const Id dev = edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
        c.refresh();
        auto* inst = engine.deviceInstance (dev);
        CHECK (inst != nullptr);
        if (inst == nullptr) continue;
        CHECK ((kfOf<PluginApart> (inst) != nullptr) == apart);
        int cutoff = -1;
        for (int i = 0; i < inst->getParameters().size(); ++i)
            if (inst->getParameters()[i]->getName (32) == "Cutoff") cutoff = i;
        CHECK (cutoff >= 0);
        if (cutoff < 0) continue;
        auto* p = inst->getParameters()[cutoff];
        p->beginChangeGesture();
        p->setValueNotifyingHost (0.3f);
        p->endChangeGesture();
        kf::messages::runDispatchLoopUntil (20);
        CHECK_EQ (c.lastTouched.param, cutoff);
        CHECK (c.lastTouched.device == dev);
        c.learnLastTouched();
        CHECK (engine.learning.load());
        engine.learning = false;
        engine.onLearned (1, 74);
        CHECK_EQ (c.project.midiMappings.size(), size_t (1));
        if (c.project.midiMappings.empty()) continue;
        c.mapped (c.project.midiMappings[0], 0.75);
        kf::messages::runDispatchLoopUntil (20);
        std::printf ("  %s: last touched %d (Cutoff %d); the learned controller set it to %.3f\n", apart ? "apart" : "in Kalibre",
                     c.lastTouched.param, cutoff, p->getValue());
        CHECK (std::abs (p->getValue() - 0.75f) < 1.0e-6f);
    }
}

#if KF_MAC
TEST ("plug-ins apart: a file dropped on a plug-in's own window (Kontakt's .nki, 0190) reaches it in its helper, as in Kalibre")
{
    const auto file = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Dropped Patch.nki");
    file.create();
    for (bool apart : { false, true })
    {
        PluginManager pm;
        auto p = makeTestPlugin (pm, apart);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        p->prepareToPlay (rate, block);
        // In a window of Kalibre's own on the screen (0199 layer 7, piece 8: JUCE's window gone).
        editors::Owned shown (editors::open (*p));
        CHECK (shown != nullptr);
        if (shown == nullptr) continue;
        OwnScreen window ({ 160, 160, (float) shown->getWidth() + 40, (float) shown->getHeight() + 40 });
        window.root.add (*shown);
        shown->setBounds (kf::draw::Rect { 20, 20, (float) shown->getWidth(), (float) shown->getHeight() });
        if (auto* stand = kfOf<PluginApart> (p.get()))
        {
            auto& w = stand->windowShared();
            CHECK (waitFor ([&] { return w.open.load() == 1 && w.shownVisible.load() == 1; }));
        }
        kf::messages::runDispatchLoopUntil (200);
        kf::String said;
        const bool dropped = kontakt::dropFile (*shown, file, { 0.5f, 0.5f }, said);
        // JUCE gives a plug-in its drop a moment later, by a message (so a plug-in's own modal loop can't hold the system's drag).
        // The plug-in's own state, as JUCE's VST3 hosting gives it: its bytes in base64 inside
        // JUCE's XML ("IComponent"). Looked for in the bytes themselves: they have a zero after
        // their first word, so read as text they stop there.
        const auto names = [&]
        {
            const auto state = p->getStateInformation();
            const std::string name = file.getFileName().toStdString();
            auto within = [&] (const std::string& m) { return m.find (name) != std::string::npos; };
            const std::string bytes (state.begin(), state.end());
            if (within (bytes)) return true;
            if (auto xml = kf::xml::fromBinary (state.data(), state.size()))
                for (auto* e : xml->getChildIterator())
                {
                    std::string inner;
                    if (kf::base64::blockFromText (e->getAllSubText().trim(), inner) && within (inner)) return true;
                }
            return false;
        };
        const bool kept = waitFor (names);
        std::printf ("  %s: dropped %s (\"%s\"); its state %s the file\n", apart ? "apart" : "in Kalibre", dropped ? "yes" : "no", said.toRawUTF8(),
                     kept ? "names" : "doesn't name");
        CHECK (kept);
        window.root.remove (*shown);
    }
}
#endif

TEST ("plug-ins apart: a sideways swipe over a plug-in apart moves what holds it (the rack), as over one in Kalibre")
{
    PluginManager pm;
    auto p = makeTestPlugin (pm, true);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    auto* stand = kfOf<PluginApart> (p.get());
    p->prepareToPlay (rate, block);
    if (stand == nullptr) return;
    // In a window of Kalibre's own, in a rack's view (0199 layer 7, piece 6).
    editors::Owned shown (editors::open (*p));
    CHECK (shown != nullptr);
    if (shown == nullptr) return;
    const float width = (float) shown->getWidth(), height = (float) shown->getHeight();
    OwnScreen window ({ 160, 160, width + 40, height + 40 });
    kf::ui::View rack;
    window.root.add (rack);
    rack.setBounds (kf::draw::Rect { 0, 0, width + 40, height + 40 });
    rack.add (*shown);
    shown->setBounds (kf::draw::Rect { 20, 20, width, height });
    float moved = 0;
    auto watch = watchSidewaysSwipes (rack, [&] (float px) { moved += px; return true; });
    auto& w = stand->windowShared();
    CHECK (waitFor ([&] { return w.swipesWanted.load() == 1; }));   // Kalibre wants them: the rack watches
    // As the helper writes one it saw over the plug-in.
    for (float px : { 12.0f, -5.0f })
    {
        const auto n = w.swipesWritten.load();
        w.swipes[n % (uint32_t) wire::Window::maxKeys] = px;
        w.swipesWritten.store (n + 1);
    }
    CHECK (waitFor ([&] { return moved != 0; }));
    kf::messages::runDispatchLoopUntil (50);
    std::printf ("  the rack moved %.0f pixels (12 then -5 sent)\n", moved);
    CHECK_EQ (moved, 7.0f);
    watch.reset();
    CHECK (waitFor ([&] { return w.swipesWanted.load() == 0; }));   // no watch: the plug-in keeps them
    rack.remove (*shown);
}
