// Plug-ins apart, layer 2 (decision 0192; docs/framework/plugins-apart.md):
// a plug-in in a helper of its own sounds exactly as it does in Kalibre. The
// plug-in here is Kalibre Synth, played apart (this test program run again as
// its helper, through the Kalibre framework's kf::apart) and together (hosted
// by JUCE, as Kalibre always has): phase cancellation tests, one render
// turned upside down and added to the other, must leave exact silence, for
// the synth alone and for a whole song with heavy automation and modulation.
#include "Check.h"
#include "BuiltinInstruments.h"
#include "Edit.h"
#include "Engine.h"
#include "PluginApart.h"
#include "PluginManager.h"

#include <chrono>

using namespace kal;
using namespace juce;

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

std::unique_ptr<AudioPluginInstance> make (PluginManager& pm, bool apart)
{
    std::unique_ptr<SynthApart> scope;
    if (apart) scope = std::make_unique<SynthApart>();
    String error;
    auto p = pm.create (synthRef(), rate, block, error);
    if (p == nullptr) std::printf ("    couldn't make it: %s\n", error.toRawUTF8());
    if (p != nullptr) p->prepareToPlay (rate, block);
    return p;
}

int channelsOf (AudioProcessor& p) { return jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()); }

// Two seconds of chords, the cutoff swept at blocks' starts, and its
// resonance set once mid-way, as automation and a knob would.
AudioBuffer<float> play (AudioPluginInstance& p, int blocks = (int) (2 * rate / block))
{
    const int channels = channelsOf (p);
    AudioBuffer<float> all (channels, blocks * block), b (channels, block);
    MidiBuffer midi;
    auto& params = p.getParameters();
    for (int k = 0; k < blocks; ++k)
    {
        b.clear();
        midi.clear();
        if (k % 40 == 0) for (int n : { 48, 55, 60, 64 }) midi.addEvent (MidiMessage::noteOn (1, n + k / 40, (uint8) 100), 17);
        if (k % 40 == 30) for (int n : { 48, 55, 60, 64 }) midi.addEvent (MidiMessage::noteOff (1, n + k / 40), 101);
        params[6]->setValue ((float) (0.3 + 0.5 * std::sin (k * 0.05)));
        if (k == blocks / 2) params[7]->setValue (0.8f);
        p.processBlock (b, midi);
        for (int c = 0; c < channels; ++c) all.copyFrom (c, k * block, b, c, 0, block);
    }
    return all;
}

// Phase cancellation: b turned upside down and added to a, at 64 bits (0081).
// What's left is the loudest sample of the sum: exactly 0 when they null.
double leftAfterCancelling (const AudioBuffer<float>& a, const AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return 1e9;
    double most = 0;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            most = jmax (most, std::abs ((double) a.getSample (c, i) + (double) -b.getSample (c, i)));
    return most;
}

float loudest (const AudioBuffer<float>& a) { return a.getMagnitude (0, a.getNumSamples()); }
} // namespace

TEST ("plug-ins apart: Kalibre Synth played in its helper cancels bit for bit against it played in Kalibre")
{
    PluginManager pm;
    auto together = make (pm, false), again = make (pm, false), apart = make (pm, true);
    CHECK (together != nullptr && again != nullptr && apart != nullptr);
    if (together == nullptr || again == nullptr || apart == nullptr) return;
    CHECK (dynamic_cast<PluginApart*> (apart.get()) != nullptr);
    CHECK (dynamic_cast<PluginApart*> (together.get()) == nullptr);

    // What it is, told across.
    CHECK (apart->getName() == together->getName());
    CHECK_EQ (apart->getParameters().size(), together->getParameters().size());
    CHECK_EQ (apart->getTotalNumOutputChannels(), together->getTotalNumOutputChannels());
    CHECK (apart->acceptsMidi() == together->acceptsMidi());
    for (int i = 0; i < together->getParameters().size(); ++i)
    {
        CHECK (apart->getParameters()[i]->getName (64) == together->getParameters()[i]->getName (64));
        CHECK_EQ (apart->getParameters()[i]->getValue(), together->getParameters()[i]->getValue());
    }

    const auto a = play (*together), b = play (*again), c = play (*apart);
    CHECK (loudest (a) > 0.01f);                     // it played
    CHECK_EQ (leftAfterCancelling (a, b), 0.0);      // the synth is the same each time (the control)
    CHECK_EQ (leftAfterCancelling (a, c), 0.0);      // and apart, it nulls against JUCE's way
    CHECK_EQ (dynamic_cast<PluginApart*> (apart.get())->lateBlocks(), 0);
}

TEST ("plug-ins apart: parameters, their words, and the state go across and back")
{
    PluginManager pm;
    auto together = make (pm, false), apart = make (pm, true);
    if (together == nullptr || apart == nullptr) { CHECK (false); return; }
    auto& tp = together->getParameters();
    auto& ap = apart->getParameters();
    for (int i : { 2, 4, 6, 7 }) { tp[i]->setValue (0.25f + 0.1f * i / 7); ap[i]->setValue (0.25f + 0.1f * i / 7); }
    CHECK (ap[6]->getText (0.5f, 64) == tp[6]->getText (0.5f, 64));   // the plug-in's own words for a value

    // A block, so the helper has the values: then they read back as the plug-in has them
    // (rounded to its steps), and its state is the same as the one played here.
    AudioBuffer<float> b (channelsOf (*apart), block);
    MidiBuffer m;
    apart->processBlock (b, m);
    for (int i : { 2, 4, 6, 7 }) CHECK_EQ (ap[i]->getValue(), tp[i]->getValue());
    MemoryBlock sa, st;
    apart->getStateInformation (sa);
    together->getStateInformation (st);
    CHECK (sa.getSize() > 0);
    CHECK (sa == st);

    // A state given to it apart is the state it then has: its values come back as it changes them.
    auto other = make (pm, false);
    other->getParameters()[6]->setValue (0.9f);
    MemoryBlock so;
    other->getStateInformation (so);
    apart->setStateInformation (so.getData(), (int) so.getSize());
    together->setStateInformation (so.getData(), (int) so.getSize());
    apart->processBlock (b, m);   // the plug-in's own changes are heard after a block
    together->processBlock (b, m);
    CHECK_EQ (ap[6]->getValue(), tp[6]->getValue());
    MemoryBlock back, backTogether;
    apart->getStateInformation (back);
    together->getStateInformation (backTogether);
    CHECK (back == backTogether);   // the same as the synth in Kalibre gives back
}

TEST ("plug-ins apart: a helper that goes is silence at once, never a hang")
{
    PluginManager pm;
    auto apart = make (pm, true);
    auto* stand = dynamic_cast<PluginApart*> (apart.get());
    if (stand == nullptr) { CHECK (false); return; }
    AudioBuffer<float> b (channelsOf (*apart), block);
    MidiBuffer m;
    m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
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
    MemoryBlock state;
    apart->getStateInformation (state);
    CHECK_EQ (state.getSize(), (size_t) 0);
}

TEST ("plug-ins apart: off unless asked, and never for Kalibre's own devices")
{
    PluginRef ref = synthRef();
    CHECK (! PluginApart::rule() (ref));
    PluginRef vst;
    vst.format = "VST3";
    vst.identifier = "/Library/Audio/Plug-Ins/VST3/Nothing.vst3";
    if (SystemStats::getEnvironmentVariable ("KALIBRE_PLUGINS_APART", "none") != "all")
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

AudioBuffer<float> renderSong (const Project& p, double seconds, const String& name)
{
    auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Apart");
    folder.createDirectory();
    PluginManager plugins;
    Engine engine (plugins);
    Engine::RenderOptions o;
    o.start = 0; o.end = seconds; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = folder.getChildFile (name + ".wav");
    out.deleteFile();
    String error;
    CHECK (engine.render (p, folder, out, o, {}, error));
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (out));
    if (r == nullptr) return {};
    AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    return b;
}
} // namespace

TEST ("plug-ins apart: a whole song with heavy automation and modulation nulls against JUCE's way")
{
    const auto song = automatedSong (4);
    const double seconds = 6;   // 12 beats at 120: the notes, every lane's points, both LFOs
    const auto juceWay = renderSong (song, seconds, "together");
    const auto again = renderSong (song, seconds, "together-again");
    int asked = 0;
    AudioBuffer<float> kalibreWay;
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
void nullsApart (const String& identifier, std::function<void (AudioPluginInstance&)> setUp = {})
{
    PluginManager pm;
    String error;
    auto together = pm.create (testDevice (identifier), rate, block, error);
    std::unique_ptr<AudioPluginInstance> apart;
    {
        SynthApart scope;
        PluginApart::rule() = [&] (const PluginRef& r) { return String (r.identifier) == identifier; };
        apart = pm.create (testDevice (identifier), rate, block, error);
    }
    CHECK (together != nullptr && apart != nullptr && dynamic_cast<PluginApart*> (apart.get()) != nullptr);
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
    AudioBuffer<float> heard[2] { AudioBuffer<float> (channels, blocks * block), AudioBuffer<float> (channels, blocks * block) };
    std::vector<String> midiHeard[2];
    for (int which = 0; which < 2; ++which)
    {
        auto& p = which == 0 ? *together : *apart;
        Random noise (42);
        AudioBuffer<float> b (channels, block);
        MidiBuffer m;
        for (int k = 0; k < blocks; ++k)
        {
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < block; ++i) b.setSample (c, i, noise.nextFloat() * 2 - 1);
            m.clear();
            if (k % 10 == 0) m.addEvent (MidiMessage::noteOn (1, 60 + k % 12, (uint8) 90), 5);
            if (k % 10 == 7) m.addEvent (MidiMessage::noteOff (1, 60 + (k - 7) % 12), 200);
            p.processBlock (b, m);
            for (int c = 0; c < channels; ++c) heard[which].copyFrom (c, k * block, b, c, 0, block);
            for (const auto e : m) midiHeard[which].push_back (String (k * block + e.samplePosition) + " " + String::toHexString (e.data, e.numBytes));
        }
    }
    CHECK_EQ (leftAfterCancelling (heard[0], heard[1]), 0.0);
    CHECK (midiHeard[0] == midiHeard[1]);
    CHECK_EQ (dynamic_cast<PluginApart*> (apart.get())->lateBlocks(), 0);
}
} // namespace

TEST ("plug-ins apart: Kalibre's test devices null against JUCE's way: MIDI out, latency, a parameter, a sidechain, several outputs")
{
    nullsApart ("test-arp");                     // MIDI it makes
    nullsApart ("test-latency:300");             // its latency told, and its delay
    nullsApart ("test-param-gain", [] (AudioPluginInstance& p) { p.getParameters()[0]->setValue (0.37f); });
    nullsApart ("test-sidechain", [] (AudioPluginInstance& p)
    {
        auto l = p.getBusesLayout();
        l.inputBuses.getReference (1) = AudioChannelSet::stereo();
        CHECK (p.setBusesLayout (l));            // the sidechain turned on, as the engine does when one's routed to it
    });
    nullsApart ("test-multiout", [] (AudioPluginInstance& p)
    {
        auto l = p.getBusesLayout();
        l.outputBuses.getReference (1) = AudioChannelSet::stereo();
        CHECK (p.setBusesLayout (l));            // its second output turned on
    });
}
