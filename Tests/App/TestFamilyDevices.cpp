// The devices asked for on 19 November (decision 0093): Midular and MIDI Production
// Center with their own REAPER scripts handing them a phrase.
#include "Check.h"
#include "Held.h"   // a view in a window of Kalibre's own (0199 layer 7, piece 8, step c)
#include "Clock.h"
#include "Messages.h"
#include "MadeDevice.h"
#include "MainHeld.h"
#include "MainView.h"
#include "PluginWindow.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "BuiltinInstruments.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "JsfxDevice.h"
#include "MidiMessage.h"
#include "PluginManager.h"
#include "Theme.h"
#include "Uikf.h"
#include "TheLook.h"
#include "References.h"
#include "WaitUntil.h"
#include "Tree.h"
#include "KeptUi.h"
#include "ReaperScripts.h"
#include "AudioFormats.h"
#include "Base64.h"
#include "Files.h"
#include "Tree.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <functional>
#include <map>
#include <sstream>

using namespace kal;
using kf::String;
namespace refs = kal::testing::references;
namespace keptUi = kal::testing::keptUi;

namespace
{
// An environment variable's words, or none (JUCE's SystemStats::getEnvironmentVariable).
kf::String environment (const char* name)
{
    const char* v = std::getenv (name);
    return v != nullptr ? kf::String::fromUTF8 (v) : kf::String();
}

kf::audio::WriterOptions wavOptions (double rate, int channels, int bits)
{
    kf::audio::WriterOptions o;
    o.sampleRate = rate;
    o.numChannels = channels;
    o.bitsPerSample = bits;
    return o;
}

// A WAV written as JUCE's WavAudioFormat writes it (Kalibre's own writer, byte for byte).
void writeWav (const kf::File& f, const kf::audio::Buffer<float>& b, double rate, int bits)
{
    if (auto w = kf::audio::Writer::wav (f, wavOptions (rate, b.getNumChannels(), bits)))
        w->write (b.getArrayOfReadPointers(), b.getNumChannels(), b.getNumSamples());
}

const JsfxSpec& spec (const char* id)
{
    for (auto& s : jsfxDevices()) if (String (s.id) == id) return s;
    return jsfxDevices().front();
}

// The device played a block at a time, as the audio thread does, with `held` keys down, on
// Kalibre's own buffers and play head (0199 layer 7, piece 5c, step 5, part 4d): 120 BPM in
// 4/4, stopped, as the engine gives every plug-in. The notes it sent come back.
struct StoppedAt120 : kf::audio::PlayHead
{
    std::int64_t samples = 0;
    std::optional<kf::audio::Position> getPosition() const override
    {
        kf::audio::Position i;
        i.bpm = 120.0;
        i.metre = kf::audio::Position::Metre { 4, 4 };
        i.samples = samples;
        i.seconds = (double) samples / 48000.0;
        i.ppq = (double) samples / 24000.0;
        i.playing = false;
        return i;
    }
};
std::vector<int> play (DeviceInstance& p, int blocks, std::initializer_list<int> held = {}, bool press = false)
{
    static StoppedAt120 head;
    p.setPlayHead (&head);
    std::vector<int> pitches;
    kf::audio::Buffer<float> b (2, 512);
    for (int i = 0; i < blocks; ++i)
    {
        kf::midi::Buffer m;
        if (press && i == 0) for (int k : held) m.addEvent (kf::midi::Message::noteOn (1, k, (std::uint8_t) 100), 0);
        b.clear();
        p.processBlock (b, m);
        head.samples += 512;
        for (const auto md : m)
        {
            const kf::midi::Message msg (md.data, md.numBytes, md.samplePosition);
            if (msg.isNoteOn()) pitches.push_back (msg.getNoteNumber());
        }
    }
    return pitches;
}

// A script's deferred work run with the plug-in playing between, until it's done.
void settle (ReaperScripts& scripts, DeviceInstance& p)
{
    for (int i = 0; i < 100; ++i)
    {
        play (p, 1);
        bool waiting = false;
        for (auto& r : scripts.runs) { r->step(); waiting = waiting || r->waiting(); }
        if (! waiting) return;
    }
}
} // namespace

TEST ("family devices: Midular takes the chosen clip's notes through its own importer, and plays them from a key")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Phrase");
    const Id dev = edit::addDevice (c.project, t, jsfxRef (spec ("midular")), DeviceRole::MidiFx);
    const Id clip = edit::addMidiClip (c.project, t, PPQ * 4, PPQ * 4);
    for (int i = 0; i < 4; ++i) edit::addNote (c.project, clip, { 0, i * PPQ, PPQ / 2, 72 + i * 3, 100 });
    c.project.clip (clip)->name = "Up in Thirds";
    c.refresh();
    auto* inst = engine.deviceInstance (dev);
    CHECK (inst != nullptr);
    if (! inst) return;
    CHECK (inst->getParameters().size() >= 57);   // the importer looks for its 57th, Import Ticket
    inst->prepareToPlay (48000, 512);
    play (*inst, 4);

    // Nothing chosen: said so, nothing run.
    c.selectedClips.clear();
    c.selectedClip = 0;
    CHECK (! c.loadChosenClipsInto (dev));
    CHECK (c.message.contains ("Choose a MIDI clip"));

    c.selectClip (clip, false);
    c.selectedClips = { clip };
    CHECK (c.loadChosenClipsInto (dev));
    settle (*c.reaperScripts, *inst);
    CHECK (c.reaperScripts->runs.empty() || ! c.reaperScripts->runs.front()->waiting());
    // The plug-in took it: the mailbox says so (state 3, its ticket acknowledged).
    const double* state = jsfxGmem ("Midular", 2);
    const double* ticket = jsfxGmem ("Midular", 3);
    const double* ack = jsfxGmem ("Midular", 4);
    CHECK (state && *state == 3.0);
    CHECK (ticket && ack && *ticket == *ack && *ack > 0);
    CHECK (! c.message.contains ("hasn"));   // no "hasn't picked it up yet"

    // Holding the root key plays the phrase: its pitches, in their thirds.
    const auto heard = play (*inst, 200, { 60 }, true);
    std::set<int> pitches (heard.begin(), heard.end());
    for (int p : { 72, 75, 78, 81 }) if (! pitches.count (p)) check::fail (__FILE__, __LINE__, "Midular didn't play " + std::to_string (p));

    // Saved with the song: a fresh one from the state plays it too.
    const auto saved = inst->getStateInformation();
    testing::Made again = makeJsfx (jsfxRef (spec ("midular")));
    again->prepareToPlay (48000, 512);
    again->setStateInformation (saved.data(), (int) saved.size());
    // (It reads the phrase back only if @serialize's file_avail says how many
    // values are left, as REAPER's does: ysfx's said 1, mended in cmake/App.cmake.)
    CHECK (jsfxVariable (*again, "md_ser_has") == 1.0);
    const auto heardAgain = play (*again, 200, { 60 }, true);
    std::set<int> pitchesAgain (heardAgain.begin(), heardAgain.end());
    CHECK (pitchesAgain.count (72) && pitchesAgain.count (81));
}

TEST ("family devices: MIDI Production Center loads the chosen clip, from its menu and from its own Load Item button")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Pads");
    const Id dev = edit::addDevice (c.project, t, jsfxRef (spec ("midi-production-center")), DeviceRole::MidiFx);
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
    for (int i = 0; i < 8; ++i) edit::addNote (c.project, clip, { 0, i * PPQ / 2, PPQ / 4, 40 + i, 110 });
    c.refresh();
    auto* inst = engine.deviceInstance (dev);
    CHECK (inst != nullptr);
    if (! inst) return;
    inst->prepareToPlay (48000, 512);
    play (*inst, 4);

    // A new one plays its demo groove from the first pad, as in REAPER.
    {
        testing::Made fresh = makeJsfx (jsfxRef (spec ("midi-production-center")));
        fresh->prepareToPlay (48000, 512);
        play (*fresh, 4);
        CHECK (! play (*fresh, 100, { 36 }, true).empty());
    }

    // The background loader runs while the song has one.
    c.reaperScripts->sync();
    CHECK (c.reaperScripts->backgroundLoader() != nullptr);

    // From the device's menu.
    c.selectedClips = { clip };
    const double before = jsfxGmem ("MIDIProductionCenter", 10) ? *jsfxGmem ("MIDIProductionCenter", 10) : -1;
    CHECK (c.loadChosenClipsInto (dev));
    settle (*c.reaperScripts, *inst);
    const double* ackSeq = jsfxGmem ("MIDIProductionCenter", 10);
    const double* seq = jsfxGmem ("MIDIProductionCenter", 0);
    CHECK (ackSeq && seq && *ackSeq == *seq && *ackSeq > before);
    CHECK (! c.message.contains ("didn"));
    // The phrase went onto the pads: the first plays from the start of the first slice
    // (each pad 16 values from PAD; its region at 14 and 15). Before the pad stride
    // was given a name of its own, the stutter switch (p_st) set it to 0 (P_ST):
    // EEL2's names don't mind case, so every pad was one empty pad.
    {
        const auto pad = (unsigned) jsfxVariable (*inst, "PAD");
        CHECK (jsfxVariable (*inst, "PAD_STRIDE") == 16.0);
        CHECK (jsfxMemory (*inst, pad + 15) - jsfxMemory (*inst, pad + 14) > 0.4);
    }

    // Its own Load Item button: it asks through gmem, the loader answers.
    double id = 0, lo = 0, hi = 0;
    for (auto* p : engine.deviceInstance (dev)->getParameters()) if (p->getName (64) == "Instance ID") jsfxSliderValue (*p, id, lo, hi);
    CHECK (id > 0);
    *jsfxGmem ("MIDIProductionCenter", 20) = id;
    *jsfxGmem ("MIDIProductionCenter", 21) = *jsfxGmem ("MIDIProductionCenter", 21) + 1;
    const double seqBefore = *jsfxGmem ("MIDIProductionCenter", 0);
    for (int i = 0; i < 5; ++i) { c.reaperScripts->backgroundLoader()->step(); play (*inst, 1); }
    CHECK (*jsfxGmem ("MIDIProductionCenter", 0) == seqBefore + 1);
    CHECK (*jsfxGmem ("MIDIProductionCenter", 10) == seqBefore + 1);
    CHECK (*jsfxGmem ("MIDIProductionCenter", 30) > 0);   // its heartbeat: "Loader on"

    // Bank A's first pad (note 36) plays the first slice: its notes come out.
    const auto heard = play (*inst, 100, { 36 }, true);
    CHECK (! heard.empty());

    // Gone from the song, the loader stops.
    c.apply ("Remove", [dev] (Project& p) { edit::removeDevice (p, dev); });
    c.reaperScripts->sync();
    CHECK (c.reaperScripts->backgroundLoader() == nullptr);
}

// MIDI Production Center's review (its ADRs 0012 and 0013): a duplicated track's copy had the
// original's Instance ID, so a clip loaded into one replaced the other's phrase too.
TEST ("family devices: MIDI Production Center on a duplicated track keeps its own phrase when the other is loaded")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Pads");
    const Id dev = edit::addDevice (c.project, t, jsfxRef (spec ("midi-production-center")), DeviceRole::MidiFx);
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
    for (int i = 0; i < 8; ++i) edit::addNote (c.project, clip, { 0, i * PPQ / 2, PPQ / 4, 40 + i, 110 });
    c.refresh();
    auto* first = engine.deviceInstance (dev);
    CHECK (first != nullptr);
    if (! first) return;
    first->prepareToPlay (48000, 512);
    play (*first, 4);

    c.duplicateTracks ({ t }, 1);
    c.refresh();
    Id copyId = 0;
    for (auto& tr : c.project.tracks) for (auto& d : tr.devices) if (d.id != dev && d.plugin.identifier == "jsfx:midi-production-center") copyId = d.id;
    CHECK (copyId != 0);
    auto* copy = copyId != 0 ? engine.deviceInstance (copyId) : nullptr;
    CHECK (copy != nullptr);
    if (! copy) return;
    first = engine.deviceInstance (dev);
    // The copy as it comes with everything the original had, its ID among it.
    const auto state = first->getStateInformation();
    copy->setStateInformation (state.data(), (int) state.size());
    copy->prepareToPlay (48000, 512);
    for (int i = 0; i < 20; ++i) { play (*first, 1); play (*copy, 1); }

    const auto idOf = [] (DeviceInstance& p)
    {
        double id = 0, lo = 0, hi = 0;
        for (auto* q : p.getParameters()) if (q->getName (64) == "Instance ID") jsfxSliderValue (*q, id, lo, hi);
        return id;
    };
    // Its new ID reaches Kalibre as the script's own changes do, by the device's timer.
    const auto told = [&] { return idOf (*copy) == jsfxVariable (*copy, "slider48") && idOf (*first) == jsfxVariable (*first, "slider48"); };
    for (const auto until = kf::time::msCounter() + 10000; ! told() && kf::time::msCounter() < until;) kf::messages::runDispatchLoopUntil (20);
    CHECK (told());
    CHECK (idOf (*first) > 0 && idOf (*copy) > 0);
    CHECK (idOf (*first) != idOf (*copy));

    const double had = jsfxVariable (*copy, "src_n");
    CHECK (had > 8);   // the demo groove
    c.selectedClips = { clip };
    CHECK (c.loadChosenClipsInto (dev));
    for (int i = 0; i < 5; ++i) { settle (*c.reaperScripts, *first); play (*copy, 1); }
    CHECK_EQ (jsfxVariable (*first, "src_n"), 8.0);
    CHECK_EQ (jsfxVariable (*copy, "src_n"), had);
}

#include "LuaTool/LuaTool.h"
#include "EmbeddedLua.h"
#include <regex>
#include <set>

TEST ("family devices: Good Idea's own engine makes an idea; it auditions, plays with the song and goes into the song, drums on channel 10")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Ideas");
    PluginRef ref;
    for (auto& s : luaTools()) if (String (s.id) == "good-idea") ref = luaToolRef (s);
    CHECK (ref.identifier == "tool:good-idea");
    const Id dev = edit::addDevice (c.project, t, ref, DeviceRole::MidiFx);
    c.refresh();
    auto* inst = engine.deviceInstance (dev);
    CHECK (inst != nullptr);
    if (! inst) return;
    CHECK_EQ (luaToolError (*inst), String());

    // An idea of each kind from Good Idea's engine, as New Idea makes one.
    const String make =
        "local T = dofile('<embedded>/tools/good-idea/gi_theory.lua') "
        "local I = dofile('<embedded>/tools/good-idea/gi_idea.lua').init(T) "
        "local st = I.newState() st.kind = %KIND% st.seed = 7 I.clampState(st) "
        "idea = I.make(st, I.meter(4, 4), st.seed) return #idea.block.notes";
    for (auto kind : { "'Motif'", "'Drums'" })
    {
        const auto n = luaToolRun (*inst, make.replace ("%KIND%", kind));
        if (n.getIntValue() <= 0) check::fail (__FILE__, __LINE__, (String ("no notes for ") + kind + ": " + n).toStdString());
    }
    // The drums: on channel 10 (9 from 0).
    CHECK_EQ (luaToolRun (*inst, "for _, n in ipairs(idea.block.notes) do if (n.chan or 0) ~= 9 then return 'no' end end return 'yes'"), String ("yes"));

    // Audition through the device's MIDI out, on channel 10.
    const String place = "local P = dofile('<embedded>/tools/good-idea/gi_place.lua') ";
    CHECK_EQ (luaToolRun (*inst, place + "return tostring(P.previewStart(idea.block, 120))"), String ("true"));
    inst->prepareToPlay (48000, 512);
    kf::audio::Buffer<float> b (2, 512);
    int ons = 0, onTen = 0;
    for (int i = 0; i < 200; ++i)
    {
        kf::midi::Buffer m;
        inst->processBlock (b, m);
        for (const auto meta : m)
            if (const kf::midi::Message msg (meta.data, meta.numBytes, meta.samplePosition); msg.isNoteOn()) { ++ons; onTen += msg.getChannel() == 10 ? 1 : 0; }
    }
    CHECK (ons > 0);
    CHECK_EQ (onTen, ons);

    // Play with REAPER is the device's Play with the Song.
    luaToolRun (*inst, place + "P.follow(idea.block, true)");
    CHECK_EQ (luaToolRun (*inst, "return tostring(host.withSong())"), String ("true"));
    luaToolRun (*inst, place + "P.follow(idea.block, false)");

    // Into the song at the playhead, one undo step; its notes keep their channel.
    c.locate (PPQ * 4);
    const auto steps = c.history.size();
    CHECK_EQ (luaToolRun (*inst, place + "return P.insert(idea.block)"), String ("0"));
    CHECK_EQ (c.history.size(), steps + 1);
    const auto& clips = c.project.track (t)->clips();
    CHECK_EQ (clips.size(), size_t (1));
    if (! clips.empty())
    {
        CHECK_EQ (clips[0].start, PPQ * 4);
        CHECK (! clips[0].midi.notes.empty());
        for (auto& n : clips[0].midi.notes) CHECK_EQ (n.channel, 9);
    }

    // Start at (Good Idea's 0033): the playhead, or the start of its bar.
    c.locate (PPQ * 10);
    CHECK_EQ (luaToolRun (*inst, place + "return P.insert(idea.block, nil, nil, 'Bar')"), String ("0"));
    c.locate (PPQ * 22);
    CHECK_EQ (luaToolRun (*inst, place + "return P.insert(idea.block, nil, nil, 'Cursor')"), String ("0"));
    std::vector<Tick> starts;
    for (auto& clip : c.project.track (t)->clips()) starts.push_back (clip.start);
    for (const Tick at : { PPQ * 8, PPQ * 22 })
        CHECK (std::find (starts.begin(), starts.end(), Tick (at)) != starts.end());

    // Kalibre stands in for its gi_place.lua: everything its window asks of that is there.
    int asked = 0;
    for (const auto& f : embedded::files())
    {
        if (std::string (f.name) != "tools/good-idea/Good Idea.lua") continue;
        const std::string script (f.data, f.size);
        const std::regex call ("Place\\.(\\w+)");
        std::set<std::string> names;
        for (std::sregex_iterator i (script.begin(), script.end(), call), end; i != end; ++i) names.insert ((*i)[1].str());
        for (const auto& name : names)
        {
            ++asked;
            if (luaToolRun (*inst, place + "return type(P." + name + ")") == "nil")
                check::fail (__FILE__, __LINE__, "gi_place.lua has no " + name);
        }
    }
    CHECK (asked > 20);
}

#include "Editors.h"
#include "Clock.h"
#include "ScaleViewDevice.h"
#include "ScaleViewPanel.h"

namespace
{
// Each render in an engine of its own, so no plug-in carries anything from one to the next.
kf::audio::Buffer<float> renderSong (const Project& p, double seconds, const String& name)
{
    PluginManager plugins;
    Engine engine (plugins);
    const auto dir = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-family-devices");
    dir.createDirectory();
    const auto out = dir.getChildFile (name + ".wav");
    Engine::RenderOptions o;
    o.start = 0; o.end = seconds; o.tail = 0; o.bitDepth = 32;
    kf::String error;
    CHECK (engine.render (p, dir, out, o, {}, error));
    auto r = kf::audio::Reader::open (out);   // Kalibre's own reader, JUCE's answers
    kf::audio::Buffer<float> b (2, r ? (int) r->lengthInSamples : 0);
    if (r) r->read (b.getArrayOfWritePointers(), 2, 0, b.getNumSamples(), true);
    return b;
}
} // namespace


TEST ("family devices: ScaleView names the chord played through it, and leaves the sound exactly as it was")
{
    // The chord held, as its window reads it.
    testing::Made sv = makeScaleView();
    CHECK (sv != nullptr);
    sv->prepareToPlay (48000, 512);
    kf::audio::Buffer<float> b (2, 512);
    b.clear();
    kf::midi::Buffer m;
    for (int k : { 60, 63, 67, 70 }) m.addEvent (kf::midi::Message::noteOn (1, k, (std::uint8_t) 100), 0);
    sv->processBlock (b, m);
    int passed = 0;
    for (const auto meta : m) passed += kf::midi::Message (meta.data, meta.numBytes).isNoteOn() ? 1 : 0;
    CHECK_EQ (passed, 4);   // the notes go on to the instrument
    auto* view = kfOf<ScaleViewDevice> (sv.get());   // Kalibre's own copy (0199, layer 4)
    CHECK (view != nullptr);
    if (view) CHECK_EQ (view->getHeldNotes(), (std::vector<int> { 60, 63, 67, 70 }));
    {
        auto e = testing::openedWindow (*sv);   // Kalibre's own window (0199 layer 7, piece 8)
        CHECK (*e && (*e)->getWidth() > 100);
    }

    // In a song, before Kalibre Synth: the render is the same, sample for sample.
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
    edit::addDevice (p, t, synthRef(), DeviceRole::Instrument);
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 4);
    for (int k : { 60, 63, 67, 70 }) edit::addNote (p, clip, { 0, 0, PPQ * 2, k, 100 });
    const auto without = renderSong (p, 2.0, "without-scaleview");
    edit::addDevice (p, t, scaleViewRef(), DeviceRole::MidiFx);
    const auto with = renderSong (p, 2.0, "with-scaleview");
    CHECK (without.getNumSamples() > 0 && without.getNumSamples() == with.getNumSamples());
    float worst = 0, loudest = 0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < std::min (without.getNumSamples(), with.getNumSamples()); ++i)
        {
            worst = std::max (worst, std::abs (without.getSample (ch, i) - with.getSample (ch, i)));
            loudest = std::max (loudest, std::abs (with.getSample (ch, i)));
        }
    CHECK (loudest > 0.01f);
    CHECK_EQ (worst, 0.0f);
}

TEST ("family devices: ScaleView names a chord the sustain pedal holds, keeps channels apart, and lets a pedal go when the song stops (0249)")
{
    DeviceInstance own (std::make_unique<ScaleViewDevice>());
    auto& o = *kfOf<ScaleViewDevice> (&own);
    own.prepareToPlay (48000, 64);
    kf::audio::Buffer<float> b (2, 64);
    b.clear();
    const auto play = [&] (std::vector<kf::midi::Message> messages)
    {
        kf::midi::Buffer m;
        for (const auto& x : messages) m.addEvent (x, 0);
        own.processBlock (b, m);
    };
    using M = kf::midi::Message;
    const std::vector<M> pedalled { M::controllerEvent (1, 64, 127), M::noteOn (1, 60, (std::uint8_t) 100), M::noteOn (1, 64, (std::uint8_t) 100), M::noteOn (1, 67, (std::uint8_t) 100),
                                    M::noteOff (1, 60, (std::uint8_t) 0), M::noteOff (1, 64, (std::uint8_t) 0), M::noteOff (1, 67, (std::uint8_t) 0) };
    play (pedalled);
    CHECK_EQ (o.getHeldNotes(), (std::vector<int> { 60, 64, 67 }));
    play ({ M::controllerEvent (1, 64, 0) });
    CHECK (o.getHeldNotes().empty());
    play ({ M::noteOn (1, 60, (std::uint8_t) 100), M::noteOn (2, 60, (std::uint8_t) 100), M::noteOff (1, 60, (std::uint8_t) 0) });
    CHECK_EQ (o.getHeldNotes(), (std::vector<int> { 60 }));
    own.prepareToPlay (48000, 64);

    struct Head : kf::audio::PlayHead
    {
        bool playing = true;
        std::optional<kf::audio::Position> getPosition() const override { kf::audio::Position p; p.playing = playing; return p; }
    } head;
    own.setPlayHead (&head);
    play (pedalled);
    CHECK_EQ (o.getHeldNotes(), (std::vector<int> { 60, 64, 67 }));
    head.playing = false;
    play ({});
    CHECK (o.getHeldNotes().empty());
    own.setPlayHead (nullptr);
}

TEST ("family devices: ScaleView's window names only the chord meant, not the ones passed through as fingers land (0249)")
{
    kal::testing::TheLook look;
    DeviceInstance own (std::make_unique<ScaleViewDevice>());
    auto& o = *kfOf<ScaleViewDevice> (&own);
    own.prepareToPlay (48000, 64);
    testing::Held<ScaleViewPanel> panel (o);
    panel.setSize (400, 200);
    kf::audio::Buffer<float> b (2, 64);
    b.clear();
    double now = kf::time::msCounterHiRes() + 1.0e6;   // ahead of the window's own frames, which see nothing new
    std::vector<std::string> heard;
    const auto wait = [&] (int ms)
    {
        for (int t = 0; t < ms; t += 5)
        {
            panel->look (now += 5.0);
            const auto title = panel->heardTitle().toStdString();
            if (heard.empty() || heard.back() != title) heard.push_back (title);
        }
    };
    wait (20);
    for (int k : { 60, 64, 67, 71 })
    {
        kf::midi::Buffer m;
        m.addEvent (kf::midi::Message::noteOn (1, k, (std::uint8_t) 100), 0);
        own.processBlock (b, m);
        wait (15);
    }
    wait (100);
    CHECK_EQ (heard, (std::vector<std::string> { "ScaleView: No scale selected", "ScaleView: No scale selected, playing Cmaj7" }));
}

TEST ("family devices: ScaleView added to a song starts on the song's scale, not 'No scale selected' (UAT 23 November)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    c.project.scale.root = 13;   // as the top bar's Scale menu numbers them
    c.project.scale.scale = 1;   // Minor (Natural)
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Chords");
    const Id dev = edit::addDevice (c.project, t, scaleViewRef(), DeviceRole::MidiFx);
    c.refresh();
    auto* view = kfOf<ScaleViewDevice> (engine.deviceInstance (dev));   // Kalibre's own copy (0199, layer 4)
    CHECK (view != nullptr);
    if (! view) return;
    CHECK_EQ (view->getRootIndex(), 13);
    CHECK_EQ (view->getScaleIndex(), 1);
}

#include "ScaleViewPanel.h"

namespace
{
// ScaleView seen from outside, the original (the family's JUCE plug-in, compiled in while
// JUCE is here) or Kalibre's own: its settings saved and read, its sound and MIDI played.
// The original's answers are kept in Tests/App/References/family/, Kalibre's held to them
// (0199 layer 7, piece 8, step d).
struct ScaleSide
{
    std::function<std::string()> state;
    std::function<void (const void*, int)> setState;
    std::function<void()> prepare;
    std::function<void (kf::audio::Buffer<float>&, kf::midi::Buffer&)> play;
};

template <typename Key>
std::string keyLine (const Key& k)
{
    std::string s = "key \"" + k.label + "\" lit ";
    for (bool b : k.lit) s += b ? '1' : '0';
    s += " names";
    for (auto& n : k.names) s += " " + (n.empty() ? std::string ("-") : n);
    return s;
}
inline std::pair<int, int> sizeOf (std::pair<int, int> s) { return s; }

template <typename P>
std::string settingsLine (const P& p)
{
    const auto size = sizeOf (p.getEditorSize());
    return "root " + std::to_string (p.getRootIndex()) + " scale " + std::to_string (p.getScaleIndex())
         + " highlight " + std::to_string (p.getHighlightIndex()) + " names " + std::to_string ((int) p.getShowNoteNames())
         + " simple " + std::to_string ((int) p.getSimpleNames()) + " size " + std::to_string (size.first) + "x" + std::to_string (size.second)
         + " " + keyLine (p.getKey());
}

template <typename P>
std::string heldLine (const P& p)
{
    std::string s = "held";
    for (int n : p.getHeldNotes()) s += " " + std::to_string (n);
    const auto mask = p.getHeldMask();
    return s + " mask " + std::to_string ((std::uint64_t) mask.first) + " " + std::to_string ((std::uint64_t) mask.second);
}

// The script: choices made by chance (kf::Random 199004), settings written by hand, blocks of
// sound and MIDI by chance. A line for what it says after each.
template <typename P>
std::vector<std::string> scaleViewSays (P& p, const ScaleSide& side)
{
    std::vector<std::string> said;
    auto saved = [&] { const auto s = side.state(); return "saved " + kf::base64::blockToText (s).toStdString(); };
    said.push_back (saved());
    kf::Random r (199004);
    const int roots = (int) scaleview::roots.size(), scales = (int) scaleview::scales.size();
    for (int round = 0; round < 400; ++round)
    {
        switch (r.nextInt (6))
        {
            case 0: { const int root = r.nextInt (roots + 1) - 1, scale = r.nextInt (scales + 1) - 1; p.setScale (root, scale); break; }
            case 1: p.setHighlightIndex (r.nextInt ((int) scaleview::highlights.size())); break;
            case 2: p.setShowNoteNames (r.nextBool()); break;
            case 3: p.setSimpleNames (r.nextBool()); break;
            case 4: { const int x = 200 + r.nextInt (1400), y = 100 + r.nextInt (700); p.setEditorSize (x, y); break; }
            default:
            {
                // Its settings read back, as a song saved and opened. (The original and Kalibre's
                // each read the other's while both were here: the same bytes, as each line holds.)
                const auto s = side.state();
                (void) r.nextBool();
                side.setState (s.data(), (int) s.size());
                break;
            }
        }
        said.push_back (saved() + " " + settingsLine (p));
    }

    // Settings written by hand: missing, unknown, yes and no written other ways, half a
    // scale, another device's, not XML at all.
    for (const char* xml : { "<ScaleViewState/>",
                             "<ScaleViewState root=\"D\" scale=\"Dorian\" highlight=\"Nowhere\" simpleNames=\"true\" showNoteNames=\"no\" editorWidth=\"wide\"/>",
                             "<ScaleViewState root=\"E\" scale=\"\" simpleNames=\"yes\" showNoteNames=\"0\" editorHeight=\"321\"/>",
                             "<ScaleViewState root=\"F#\" scale=\"Major\" simpleNames=\" TRUE \" showNoteNames=\"2\"/>",
                             "<SomethingElse root=\"C\" scale=\"Major\"/>" })
    {
        p.setScale (1, 1);
        const auto bytes = kf::xml::toBinary (*kf::parseXML (kf::String (xml)));   // JUCE's copyXmlToBinary's bytes
        side.setState (bytes.data(), (int) bytes.size());
        said.push_back (saved() + " " + settingsLine (p));
    }
    {
        const char junk[] = "not settings at all";
        side.setState (junk, (int) sizeof (junk));
        said.push_back (saved() + " " + settingsLine (p));
    }

    // Blocks of sound and MIDI by chance: left exactly as they came; the keys held said.
    side.prepare();
    for (int block = 0; block < 300; ++block)
    {
        kf::audio::Buffer<float> in (2, 256);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i) in.setSample (ch, i, r.nextFloat() * 2.0f - 1.0f);
        kf::midi::Buffer midi;
        for (int k = r.nextInt (6); k > 0; --k)
        {
            const int at = r.nextInt (256), ch = 1 + r.nextInt (16), note = r.nextInt (128);
            switch (r.nextInt (8))
            {
                case 0: case 1: case 2: midi.addEvent (kf::midi::Message::noteOn (ch, note, (std::uint8_t) r.nextInt (128)), at); break;   // 0 is a note off
                case 3: case 4: midi.addEvent (kf::midi::Message::noteOff (ch, note, (std::uint8_t) r.nextInt (128)), at); break;
                case 5: midi.addEvent (r.nextBool() ? kf::midi::Message::allNotesOff (ch) : kf::midi::Message::allSoundOff (ch), at); break;
                case 6: { const int number = r.nextInt (128), value = r.nextInt (128); midi.addEvent (kf::midi::Message::controllerEvent (ch, number, value), at); break; }   // in order: a call's arguments are drawn in each compiler's own
                default: midi.addEvent (kf::midi::Message::pitchWheel (ch, r.nextInt (16384)), at); break;
            }
        }
        kf::audio::Buffer<float> b (in);
        kf::midi::Buffer m (midi);
        side.play (b, m);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i) CHECK_EQ (b.getSample (ch, i), in.getSample (ch, i));
        auto bytesOf = [] (const kf::midi::Buffer& mb) { std::vector<std::uint8_t> v; for (const auto e : mb) { v.push_back ((std::uint8_t) e.samplePosition); v.insert (v.end(), e.data, e.data + e.numBytes); } return v; };
        CHECK ((bytesOf (m) == bytesOf (midi)));
        said.push_back (heldLine (p));
    }
    // Getting ready to play again lets go of what was held.
    side.prepare();
    said.push_back (heldLine (p));
    return said;
}


ScaleSide sideOf (DeviceInstance& own)
{
    return { [&own] { const auto s = own.getStateInformation(); return std::string (s.begin(), s.end()); },
             [&own] (const void* d, int n) { own.setStateInformation (d, n); },
             [&own] { own.prepareToPlay (48000, 256); },
             [&own] (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) { own.processBlock (b, m); } };
}

std::string yes (bool b) { return b ? "yes" : "no"; }
} // namespace

TEST ("stage 6 (0199, layer 4): ScaleView is a processor of Kalibre's own, as the original was seen from outside: described, sound and MIDI passed through, the held keys read, its settings saved and read back as the original's, on choices made by chance")
{
    testing::Made made = makeScaleView();
    CHECK (kfOf<ScaleViewDevice> (made.get()) != nullptr);

    DeviceInstance own (std::make_unique<ScaleViewDevice>());
    auto& o = *kfOf<ScaleViewDevice> (&own);

    // Described as the plug-in list knew it.
    std::vector<std::string> ours;
    {
        const auto d = own.getPluginDescription();
        ours = { "identifier " + d.createIdentifierString().toStdString(), "name " + d.name.toStdString(), "descriptive name " + d.descriptiveName.toStdString(),
                 "format " + d.pluginFormatName.toStdString(), "maker " + d.manufacturerName.toStdString(), "category " + d.category.toStdString(),
                 "instrument " + yes (d.isInstrument), "ins " + std::to_string (d.numInputChannels), "outs " + std::to_string (d.numOutputChannels),
                 "called " + own.getName().toStdString(), "takes MIDI " + yes (own.acceptsMidi()), "makes MIDI " + yes (own.producesMidi()),
                 "MIDI effect " + yes (own.isMidiEffect()), "tail " + std::to_string (own.getTailLengthSeconds()), "window " + yes (testing::hasWindow (own)),
                 "programs " + std::to_string (own.getNumPrograms()), "program 0 " + own.getProgramName (0).toStdString(),
                 "channels in " + std::to_string (own.getTotalNumInputChannels()), "channels out " + std::to_string (own.getTotalNumOutputChannels()),
                 "parameters " + std::to_string (own.getParameters().size()) };
    }
    const auto says = scaleViewSays (o, sideOf (own));
    ours.insert (ours.end(), says.begin(), says.end());

    // A file per system, though they say the same now: they differed only in the notes held,
    // as each compiler drew a controller's number and value in its own order (Build 910). The
    // "held" lines are the original's with the pedal and the channels kept apart (0249).
    const std::vector<std::string> juceSaid;
    CHECK_EQ (ours, refs::juceWordsOnThisSystem ("family/scaleview-says", juceSaid));

    // A random scale is never the one showing.
    for (int i = 0; i < 50; ++i)
    {
        const int root = o.getRootIndex(), scale = o.getScaleIndex();
        o.setRandomScale();
        CHECK (o.getRootIndex() >= 0 && o.getScaleIndex() >= 0);
        CHECK (! (o.getRootIndex() == root && o.getScaleIndex() == scale));
    }
}

TEST ("stage 6 (0199, layer 4): ScaleView's window is a view of Kalibre's own, drawn as the original's: each scale, its names shown, hidden or simplified, each highlight, held keys, sizes; its keys open the same menus, and a screen reader hears the same")
{
    // Kalibre's look, as the app has it.
    kal::testing::TheLook look;
    struct Case { int root, scale, highlight; bool names, simple; std::vector<int> held; int width, height; };
    std::vector<Case> cases { { -1, -1, 0, true, false, {}, 400, 200 },
                              { 0, 0, 0, true, false, {}, 400, 200 },
                              { 0, 0, 0, true, false, { 60, 64, 67 }, 400, 200 },
                              { 3, 1, 2, false, false, { 61 }, 600, 300 },
                              { 5, 2, 1, true, true, { 62, 65, 69, 72 }, 200, 100 },
                              { 7, 3, 3, true, false, {}, 1200, 600 },
                              { 2, 4, 0, true, false, { 50, 57 }, 500, 200 },
                              { 9, 1, 4, true, true, {}, 300, 300 } };
    kf::Random r (1994);
    for (int i = 0; i < 16; ++i)
    {
        Case c { r.nextInt ((int) scaleview::roots.size()), r.nextInt ((int) scaleview::scales.size()),
                 r.nextInt ((int) scaleview::highlights.size()), r.nextBool(), r.nextBool(), {}, 200 + r.nextInt (900), 100 + r.nextInt (450) };
        for (int k = r.nextInt (5); k > 0; --k) c.held.push_back (36 + r.nextInt (48));
        cases.push_back (c);
    }
    auto setUp = [] (auto& p, auto& device, const Case& c)
    {
        device.prepareToPlay (48000, 64);
        kf::audio::Buffer<float> b (2, 64);
        b.clear();
        kf::midi::Buffer m;
        for (int k : c.held) m.addEvent (kf::midi::Message::noteOn (1, k, (std::uint8_t) 100), 0);
        device.processBlock (b, m);
        p.setScale (c.root, c.scale);
        p.setHighlightIndex (c.highlight);
        p.setShowNoteNames (c.names);
        p.setSimpleNames (c.simple);
    };
    std::vector<std::string> ours, juces;
    int off = 0;
    int number = 0;
    for (const auto& c : cases)
    {
        // Numbered: two cases can have the same scale and size (held keys apart).
        const auto name = kf::String ("family/scaleview-") + kf::String (++number).paddedLeft ('0', 2) + "-" + kf::String (c.root) + "-" + kf::String (c.scale) + "-"
                        + kf::String (c.width) + "x" + kf::String (c.height);
        DeviceInstance own (std::make_unique<ScaleViewDevice>());
        auto& o = *kfOf<ScaleViewDevice> (&own);
        setUp (o, own, c);
        // In a window of Kalibre's own, drawn by the system's own canvas as the window draws it.
        testing::Held<ScaleViewPanel> panel (o);
        panel.setSize (c.width, c.height);
        const auto po = panel.snapshot (1.0f);
        kf::draw::Image pw;
        // Drawn where the original drew: the shapes, colours and words where its were.
        CHECK_EQ (po.getWidth(), c.width);
        CHECK_EQ (po.getHeight(), c.height);
        off += keptUi::offFromJuce (name, po, pw);
        // Heard the same: the key, and what's being played; and the size it was given kept
        // for next time, as the original keeps it.
        ours.push_back (name.toStdString() + ": heard \"" + panel->heardTitle().toStdString() + "\" size "
                        + std::to_string (o.getEditorSize().first) + "x" + std::to_string (o.getEditorSize().second));
    }
    CHECK_EQ (off, 0);
    CHECK_EQ (refs::differingWords ("family/scaleview-window.txt", ours), 0);

    // The same keys open the same menus (each system's own: on Windows and Linux JUCE's
    // command key is Ctrl).
    enum { shift = 1, ctrl = 2, alt = 4, command = 8 };
    struct K { int code; int mods; char32_t character; };
    std::vector<std::string> ourMenus, juceMenus;
    for (const auto& k : { K { 'S', 0, 's' }, K { 'S', shift, 'S' }, K { 'S', 0, 0 }, K { 'O', 0, 'o' }, K { 'O', shift, 'O' },
                           K { 'A', 0, 'a' }, K { 'S', command, 's' }, K { 'S', ctrl, 's' }, K { 'O', alt, 'o' },
                           K { ' ', 0, ' ' }, K { -1, 0, 0 }, K { -2, 0, 0 } })
    {
        // -1: Return, -2: Escape, as each names them.
        const int kfCode = k.code == -1 ? kf::ui::Key::enter : k.code == -2 ? kf::ui::Key::escape : k.code;
        int kfMods = 0;
        if (k.mods & shift) kfMods |= kf::ui::Modifiers::shift;
        if (k.mods & ctrl) kfMods |= kf::ui::Modifiers::ctrl;
        if (k.mods & alt) kfMods |= kf::ui::Modifiers::alt;
        if (k.mods & command) kfMods |= kf::ui::Modifiers::command;
        const auto key = std::to_string (k.code) + " " + std::to_string (k.mods) + " " + std::to_string ((int) k.character) + ": menu ";
        ourMenus.push_back (key + std::to_string ((int) ScaleViewPanel::menuForKey (kf::ui::Key (kfCode, kf::ui::Modifiers (kfMods), k.character))));
    }
    CHECK_EQ (keptUi::linesApart ("family/scaleview-keys", ourMenus, juceMenus), 0);

   #if KF_MAC
    // Its menus, held open as the tests hold the Mac's own: what they hold, and what choosing does.
    if (uikf::ownMenus())
    {
        ScaleViewDevice o;
        testing::Held<ScaleViewPanel> held (o);   // in a window of Kalibre's own
        held.setSize (400, 200);
        auto& panel = *held;
        // An item's action comes once the menu has gone, as the Mac's own menu does it.
        auto choose = [] (int id) { uikf::chooseInHeldMenu (id); kf::messages::runDispatchLoopUntil (20); };
        CHECK (panel.keyPressed (kf::ui::Key ('S', {}, U's')));
        auto* menu = uikf::heldMenu();
        CHECK (menu != nullptr);
        if (menu == nullptr) return;
        CHECK_EQ (menu->items().front().text, kf::String ("Clear Scale"));
        CHECK (menu->items().front().ticked);
        CHECK_EQ ((size_t) menu->getNumItems(), 1 + scaleview::scales.size());
        const auto& dorian = menu->items()[3];
        CHECK_EQ (dorian.text, kf::String (scaleview::scales[1].name));
        CHECK (dorian.sub != nullptr && (size_t) dorian.sub->getNumItems() == scaleview::roots.size());
        choose (1000 + 1 * 100 + 4);
        CHECK_EQ (o.getScaleIndex(), 1);
        CHECK_EQ (o.getRootIndex(), 4);
        panel.mouseUp (kf::ui::Mouse {});
        menu = uikf::heldMenu();
        CHECK (menu != nullptr && menu->find (1000 + 1 * 100 + 4) != nullptr && menu->find (1000 + 1 * 100 + 4)->ticked);
        choose (1);
        CHECK_EQ (o.getScaleIndex(), -1);

        CHECK (panel.keyPressed (kf::ui::Key ('O', {}, U'o')));
        menu = uikf::heldMenu();
        CHECK (menu != nullptr && menu->find (3) != nullptr && menu->find (3)->ticked);
        choose (3);
        CHECK (! o.getShowNoteNames());
        panel.keyPressed (kf::ui::Key ('O', {}, U'o'));
        choose (100 + 2);
        CHECK_EQ (o.getHighlightIndex(), 2);
        panel.keyPressed (kf::ui::Key ('O', {}, U'o'));
        choose (2);
        CHECK (o.getRootIndex() >= 0 && o.getScaleIndex() >= 0);
        kf::ui::Mouse right;
        right.mods = kf::ui::Modifiers (kf::ui::Modifiers::rightButton);
        panel.mouseUp (right);
        menu = uikf::heldMenu();
        CHECK (menu != nullptr && menu->find (4) != nullptr);
        choose (0);
    }
   #endif
}

TEST ("family devices: Trombolese plays a phrase in a song: it speaks, slides between held notes, stays finite, and keeps its settings")
{
    testing::Made inst = makeInstrument (tromboleseRef());
    CHECK (inst != nullptr);
    if (! inst) return;
    CHECK (inst->getParameters().size() >= 7);
    inst->prepareToPlay (48000, 512);
    kf::audio::Buffer<float> b (2, 512);
    float loudest = 0;
    bool finite = true;
    auto run = [&] (int blocks, std::initializer_list<kf::midi::Message> at0 = {})
    {
        for (int i = 0; i < blocks; ++i)
        {
            kf::midi::Buffer m;
            if (i == 0) for (auto& msg : at0) m.addEvent (msg, 0);
            b.clear();
            inst->processBlock (b, m);
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < 512; ++s)
                {
                    const float x = b.getSample (ch, s);
                    finite = finite && std::isfinite (x);
                    loudest = std::max (loudest, std::abs (x));
                }
        }
    };
    run (40, { kf::midi::Message::noteOn (1, 55, (std::uint8_t) 100) });
    CHECK (loudest > 0.01f);
    run (40, { kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100), kf::midi::Message::noteOff (1, 55) });   // legato up a fourth
    run (20, { kf::midi::Message::controllerEvent (1, 1, 100) });                                  // the mod wheel turns the bore toward a cone
    run (60, { kf::midi::Message::noteOff (1, 60) });
    CHECK (finite);
    CHECK (loudest < 4.0f);
    // Let go, it falls silent.
    float tail = 0;
    run (20);
    for (int ch = 0; ch < 2; ++ch) tail = std::max (tail, b.getMagnitude (ch, 0, 512));
    CHECK (tail < 1e-4f);

    // Its knobs are saved.
    inst->getParameters()[0]->setValueNotifyingHost (0.7f);
    const auto state = inst->getStateInformation();
    testing::Made again = makeInstrument (tromboleseRef());
    again->setStateInformation (state.data(), (int) state.size());
    CHECK (std::abs (again->getParameters()[0]->getValue() - 0.7f) < 1e-3f);

    // In a song, rendered: there's sound where the notes are.
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Trombolese");
    edit::addDevice (p, t, tromboleseRef(), DeviceRole::Instrument);
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 4);
    edit::addNote (p, clip, { 0, 0, PPQ * 2, 57, 100 });
    edit::addNote (p, clip, { 0, PPQ * 2, PPQ * 2, 62, 100 });
    const auto song = renderSong (p, 2.0, "trombolese");
    CHECK (song.getMagnitude (0, 0, song.getNumSamples()) > 0.01f);
}

TEST ("family devices: each JSFX's window drawn on the screen for a while, then closed, stops cleanly")
{
    for (const char* id : { "midular", "midi-production-center", "reverberator" })
    {
        testing::Made inst = makeJsfx (jsfxRef (spec (id)));
        inst->prepareToPlay (48000, 512);
        {
            auto e = testing::openedWindow (*inst);   // in a window of Kalibre's own on the screen (0199 layer 7, piece 8)
            CHECK (*e);
            if (! *e) continue;
            e->showOnScreen();
            const auto until = kf::time::msCounter() + 1500;
            while (kf::time::msCounter() < until)
            {
                kf::messages::runDispatchLoopUntil (20);
                play (*inst, 2);
            }
        }
        kf::messages::runDispatchLoopUntil (50);
    }
}

namespace
{
// A value in the JSFX's memory: `array[index]`, `array` a global holding its address.
double jsfxArray (DeviceInstance& p, const char* array, int index)
{
    return jsfxMemory (p, (unsigned int) (jsfxVariable (p, array) + index));
}

// A JSFX that sets gfx_ext_retina measures in its drawing's pixels: on a Retina screen
// two to each of its view's points, and ysfx doubles a mouse event's position to match.
// A place the JSFX gives, in the view's points, so a test's click lands where it's
// meant on every screen, not twice as far on a Retina Mac (11 December).
float inView (DeviceInstance& p, double gfx)
{
    return (float) (gfx / std::max (1.0, jsfxVariable (p, "gfx_ext_retina")));
}

kf::File writeShufflerSample (const String& name, bool clicky, int length = 48000)
{
    const auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-shuffler").getChildFile (name);
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    kf::audio::Buffer<float> b (1, length);
    kf::Random rnd (3);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / 48000.0;
        const double v = clicky ? std::exp (-t * 30) * (rnd.nextFloat() * 2 - 1) * 0.8
                                : 0.6 * std::min (1.0, t * 20) * std::sin (2 * kf::pi<double> * 220 * t);
        b.setSample (0, i, (float) v);
    }
    writeWav (f, b, 48000, 24);
    return f;
}
} // namespace

TEST ("family devices: Transient Shuffler takes samples dragged in from the Sounds tab, and Print puts the result on a new audio track")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Hits");
    const Id dev = edit::addDevice (c.project, t, jsfxRef (spec ("transient-shuffler")), DeviceRole::AudioFx);
    c.refresh();
    auto* inst = engine.deviceInstance (dev);
    CHECK (inst != nullptr);
    if (! inst) return;
    inst->prepareToPlay (48000, 512);
    const auto pad = writeShufflerSample ("Pad.wav", false);
    const auto click = writeShufflerSample ("Click.wav", true);

    auto e = testing::openedWindow (*inst);   // in a window of Kalibre's own on the screen (0199 layer 7, piece 8)
    CHECK (*e);
    if (! *e) return;
    e->showOnScreen();
    auto waitFor = [&] (std::function<bool()> done, int ms)
    {
        const auto until = kf::time::msCounter() + (std::uint32_t) ms;
        while (! done() && kf::time::msCounter() < until)
        {
            kf::messages::runDispatchLoopUntil (20);
            play (*inst, 1);
        }
        return done();
    };

    // Dragged from the Sounds tab: Kalibre's own drag, a file's path, let go
    // over row A, then over row B (the pointer is where it's let go).
    // Kalibre's own drop, as its window hands it on (JUCE's DragAndDropTarget before, 0199 layer 7, piece 8).
    auto* target = testing::findIn<kf::ui::DropTarget> (**e);
    CHECK (target != nullptr);
    if (! target) return;
    kf::ui::View* view = nullptr;
    for (auto* child : (*e)->children()) if (child->getWidth() > 100) view = child;
    CHECK (view != nullptr);
    if (! view) return;
    waitFor ([&] { return jsfxVariable (*inst, "rowB_y") > 0; }, 3000);   // laid out
    for (const auto& f : { pad, click })
    {
        const int row = (int) inView (*inst, jsfxVariable (*inst, f == pad ? "rowA_y" : "rowB_y")) + 20;
        const kf::ui::DragItem d { kf::String (("file:" + f.getFullPathName()).toStdString()), nullptr,
                                   { view->bounds().x + (float) (view->getWidth() / 2), view->bounds().y + (float) row } };
        CHECK (target->interestedInDrag (d));
        target->dropped (d);
        waitFor ([&] { return jsfxArray (*inst, "s_len", f == pad ? 0 : 1) > 0; }, 5000);
        // The sample is in its row partway through a frame of the JSFX's drawing (in the
        // background), and that frame then empties ysfx's list of dropped files: dropped
        // before it ends, the next one was lost now and then. A person can't drop twice
        // within a frame; the test waits for the next one to begin (11 December).
        const double frame = jsfxVariable (*inst, "gfx_seen");
        waitFor ([&] { return jsfxVariable (*inst, "gfx_seen") != frame; }, 5000);
    }
    if (jsfxArray (*inst, "s_len", 1) <= 0)
    {
        // CI's Linux lost the second drop once (1c7f6ba), every later wait
        // timing out too: say whether the JSFX's drawing was still going.
        const double before = jsfxVariable (*inst, "gfx_seen");
        waitFor ([] { return false; }, 1000);
        std::printf ("    the click wasn't taken: the JSFX drew %s in the second after (its clock %.3f, then %.3f)\n",
                     jsfxVariable (*inst, "gfx_seen") != before ? "on" : "nothing", before, jsfxVariable (*inst, "gfx_seen"));
    }
    CHECK (jsfxArray (*inst, "s_len", 0) > 40000);   // A: the pad, a second long
    CHECK (jsfxArray (*inst, "s_len", 1) > 40000);   // B: the click
    CHECK (waitFor ([&] { return jsfxArray (*inst, "s_len", 2) > 0; }, 5000));   // A with B's attack, made

    // Its own Print button, clicked.
    const double S = jsfxVariable (*inst, "S"), pad0 = jsfxVariable (*inst, "pad"), bw = jsfxVariable (*inst, "bw"),
                 labw = jsfxVariable (*inst, "labw"), rowR = jsfxVariable (*inst, "rowR_y");
    const kf::draw::IntPoint at ((int) inView (*inst, pad0 + bw + 12 * S + (labw - bw - 12 * S) / 2), (int) inView (*inst, rowR + 104 * S + 14 * S));   // in the view's points
    auto mouse = [&] (bool down)
    {
        kf::ui::Mouse ev;   // given straight to Kalibre's own view, as JUCE's MouseEvent was to its carrier
        ev.position = ev.screenPosition = ev.downPosition = { (float) at.x, (float) at.y };
        ev.mods = down ? kf::ui::Modifiers (kf::ui::Modifiers::leftButton) : kf::ui::Modifiers();
        ev.clicks = 1;
        ev.time = ev.downTime = kf::time::msCounterHiRes() / 1000.0;
        if (down) { view->mouseMove (ev); view->mouseDown (ev); } else view->mouseUp (ev);
    };
    const size_t tracksBefore = c.project.tracks.size();
    // Its buttons are read in its drawing, which runs in the background: held down until
    // the JSFX has seen the press on Print (its button 23), however slow the machine,
    // then let go. Where the mouse is goes with each event; the real pointer isn't moved.
    mouse (true);
    CHECK (waitFor ([&] { return jsfxVariable (*inst, "ui_active") == 23; }, 10000));
    mouse (false);
    CHECK (waitFor ([&] { return c.project.tracks.size() > tracksBefore; }, 5000));
    if (c.project.tracks.size() <= tracksBefore) return;
    // A new audio track under the device's own, the result on it as a clip at the cursor.
    const auto& made = c.project.tracks[1];
    CHECK_EQ (made.name, std::string ("Hits Transient Shuffler"));
    CHECK_EQ (made.clips().size(), (size_t) 1);
    if (made.clips().empty()) return;
    const auto& clip = made.clips()[0];
    CHECK (! clip.isMidi());
    CHECK (kf::File (clip.audio.file).existsAsFile());
    CHECK (std::abs (clip.audio.sourceLength - 1.0) < 0.05);
    CHECK_EQ (clip.start, c.cursor);
    // One undo step takes it away.
    c.undo();
    CHECK_EQ (c.project.tracks.size(), tracksBefore);
}

TEST ("family devices: Transient Shuffler puts a sample dropped on a row in that row, however soon the drop comes after the pointer got there (its drawing runs in the background)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Hits");
    const Id dev = edit::addDevice (c.project, t, jsfxRef (spec ("transient-shuffler")), DeviceRole::AudioFx);
    c.refresh();
    auto* inst = engine.deviceInstance (dev);
    CHECK (inst != nullptr);
    if (! inst) return;
    inst->prepareToPlay (48000, 512);
    // Two lengths, to tell which sample went where.
    const auto longOne = writeShufflerSample ("Long.wav", false, 48000);
    const auto shortOne = writeShufflerSample ("Short.wav", true, 24000);

    auto e = testing::openedWindow (*inst);   // in a window of Kalibre's own on the screen (0199 layer 7, piece 8)
    CHECK (*e);
    if (! *e) return;
    e->showOnScreen();
    auto waitFor = [&] (std::function<bool()> done, int ms)
    {
        const auto until = kf::time::msCounter() + (std::uint32_t) ms;
        while (! done() && kf::time::msCounter() < until)
        {
            kf::messages::runDispatchLoopUntil (5);
            play (*inst, 1);
        }
        return done();
    };
    // Kalibre's own drop, as its window hands it on (JUCE's DragAndDropTarget before, 0199 layer 7, piece 8).
    auto* target = testing::findIn<kf::ui::DropTarget> (**e);
    CHECK (target != nullptr);
    if (! target) return;
    kf::ui::View* view = nullptr;
    for (auto* child : (*e)->children()) if (child->getWidth() > 100) view = child;
    CHECK (view != nullptr);
    if (! view) return;
    CHECK (waitFor ([&] { return jsfxVariable (*inst, "rowB_y") > 0; }, 3000));   // laid out
    const double longLength = 48000, shortLength = 24000;

    // As Kalibre's own drag from the Sounds tab gives it: the pointer moved there only
    // as the drop comes. Each drop waits for the last to be taken and the JSFX's next
    // frame to begin (a person can't drop twice in a frame), no more.
    int wrong = 0, lost = 0;
    for (int round = 0; round < 16; ++round)
    {
        const int row = round % 2 == 0 ? 0 : 1;
        const bool isLong = (round / 2) % 2 == 0;
        const double was[2] { jsfxArray (*inst, "s_len", 0), jsfxArray (*inst, "s_len", 1) };
        const double want = isLong ? longLength : shortLength;
        const int y = (int) inView (*inst, jsfxVariable (*inst, row == 0 ? "rowA_y" : "rowB_y")) + 20;
        const kf::ui::DragItem d { kf::String (("file:" + (isLong ? longOne : shortOne).getFullPathName()).toStdString()), nullptr,
                                   { view->bounds().x + (float) (view->getWidth() / 2), view->bounds().y + (float) y } };
        target->dropped (d);
        // Each drop changes its row's length (long and short in turn), so something changes.
        waitFor ([&] { return jsfxArray (*inst, "s_len", 0) != was[0] || jsfxArray (*inst, "s_len", 1) != was[1]; }, 3000);
        const double frame = jsfxVariable (*inst, "gfx_seen");
        waitFor ([&] { return jsfxVariable (*inst, "gfx_seen") != frame; }, 3000);
        const double now[2] { jsfxArray (*inst, "s_len", 0), jsfxArray (*inst, "s_len", 1) };
        if (std::abs (now[row] - want) > 1 && now[1 - row] == was[1 - row]) ++lost;
        else if (std::abs (now[row] - want) > 1 || now[1 - row] != was[1 - row])
        {
            ++wrong;
            std::printf ("    drop %d on row %c: A %.0f -> %.0f, B %.0f -> %.0f\n", round, row == 0 ? 'A' : 'B', was[0], now[0], was[1], now[1]);
        }
    }
    CHECK_EQ (wrong, 0);
    CHECK_EQ (lost, 0);
}

TEST ("family devices: Transient Shuffler puts a sample in the row it's dropped on as soon as its window opens, and if the mouse moves on at once (UAT 23 December)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const auto longOne = writeShufflerSample ("LongAtOnce.wav", false, 48000);
    for (const bool movedOn : { false, true })
    {
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Hits");
        const Id dev = edit::addDevice (c.project, t, jsfxRef (spec ("transient-shuffler")), DeviceRole::AudioFx);
        c.refresh();
        auto* inst = engine.deviceInstance (dev);
        CHECK (inst != nullptr);
        if (! inst) return;
        inst->prepareToPlay (48000, 512);
        auto e = testing::openedWindow (*inst);
        CHECK (*e);
        if (! *e) return;
        e->showOnScreen();
        auto* target = testing::findIn<kf::ui::DropTarget> (**e);
        kf::ui::View* view = nullptr;
        for (auto* child : (*e)->children()) if (child->getWidth() > 100) view = child;
        CHECK (target != nullptr && view != nullptr);
        if (target == nullptr || view == nullptr) return;
        auto waitFor = [&] (std::function<bool()> done, int ms)
        {
            const auto until = kf::time::msCounter() + (std::uint32_t) ms;
            while (! done() && kf::time::msCounter() < until) { kf::messages::runDispatchLoopUntil (5); play (*inst, 1); }
            return done();
        };
        if (movedOn) waitFor ([&] { return jsfxVariable (*inst, "rowB_y") > 0; }, 3000);
        // Row B is about two thirds of the way down the window, row A above the middle.
        const float half = (float) view->getHeight() * 0.64f;
        target->dropped ({ kf::String (("file:" + longOne.getFullPathName()).toStdString()), nullptr,
                           { view->bounds().x + (float) (view->getWidth() / 2), view->bounds().y + half } });
        if (movedOn)
        {
            kf::ui::Mouse m;
            m.position = { 100.0f, (float) view->getHeight() * 0.42f };
            view->mouseMove (m);
        }
        waitFor ([&] { return jsfxArray (*inst, "s_len", 0) > 0 || jsfxArray (*inst, "s_len", 1) > 0; }, 5000);
        const double y = inView (*inst, jsfxVariable (*inst, "rowB_y")), high = inView (*inst, jsfxVariable (*inst, "rowB_h"));
        if (half <= y || half >= y + high) std::printf ("    row B is %.0f to %.0f of %d, dropped at %.0f\n", y, y + high, view->getHeight(), half);
        CHECK (half > y && half < y + high);   // it was row B
        CHECK_EQ (jsfxArray (*inst, "s_len", 0), 0.0);
        CHECK_EQ (jsfxArray (*inst, "s_len", 1), 48000.0);
    }
}

TEST ("family devices: Transient Shuffler's window drawing leaves its 8 voices alone: the controls' new values aren't its voice count (Build 887)")
{
    // EEL2's names ignore case: the window's "nv" (each control's new value) was the
    // voice count "NV", so once drawn it played 1 voice (0 with Align Phase off), and
    // while a frame was drawn the sound could walk past the voices into the samples'
    // lengths (Build 887: a dropped sample made the other row a sample longer).
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Hits");
    const Id dev = edit::addDevice (c.project, t, jsfxRef (spec ("transient-shuffler")), DeviceRole::AudioFx);
    c.refresh();
    auto* inst = engine.deviceInstance (dev);
    CHECK (inst != nullptr);
    if (! inst) return;
    inst->prepareToPlay (48000, 512);
    auto e = testing::openedWindow (*inst);   // in a window of Kalibre's own on the screen (0199 layer 7, piece 8)
    CHECK (*e);
    if (! *e) return;
    e->showOnScreen();
    const double frame = jsfxVariable (*inst, "gfx_seen");
    const auto until = kf::time::msCounter() + 5000;
    while (jsfxVariable (*inst, "gfx_seen") < frame + 3 && kf::time::msCounter() < until)
    {
        kf::messages::runDispatchLoopUntil (20);
        play (*inst, 1);
    }
    CHECK (jsfxVariable (*inst, "gfx_seen") >= frame + 3);   // drawn
    CHECK_EQ (jsfxVariable (*inst, "N_VOICES"), 8.0);
}

#include "JsfxView.h"

TEST ("stage 6 (0199, layer 7, piece 6, step 9): a JSFX's own drawing in Kalibre's own view is ysfx's JUCE view's, pixel for pixel, the pointer, its buttons and the wheel told it as ysfx told them")
{
    // What each view told the JSFX and what it drew. One view at a time: two JSFX
    // drawing at once share LICE's fonts (ysfx's issue 44: SWELL's text crashed), and
    // each view keeps only its own JSFX from that.
    struct Seen { double x = 0, y = 0, capDown = 0, wheel = 0, capUp = -1; kf::draw::Image picture; };
    int compared = 0;
    std::vector<std::string> ourLines, theirLines;
    for (const char* id : { "reverberator", "transient-shuffler", "midi-production-center", "midular" })
    {
        auto drive = [&] (bool juceView)
        {
            Seen seen;
            testing::Made inst = makeJsfx (jsfxRef (spec (id)));
            CHECK (inst != nullptr);
            if (! inst) return seen;
            inst->prepareToPlay (48000, 512);
            auto run = [&] (int ms)
            {
                const auto until = kf::time::msCounter() + (std::uint32_t) ms;
                while (kf::time::msCounter() < until)
                {
                    kf::messages::runDispatchLoopUntil (20);
                    play (*inst, 1);
                }
            };
            const kf::draw::Point at (151.0f, 97.0f);
            std::unique_ptr<int> theirs;   // ysfx's view: only while JUCE is here
            (void) juceView;
            std::unique_ptr<kal::JsfxView> mine;
            kf::ui::Mouse ours;
            ours.position = { at.x, at.y };
            // The same size, off the screen.
            if (! theirs) { mine = std::make_unique<kal::JsfxView>(); mine->setBounds ({ 0, 0, 640, 400 }); mine->setEffect (jsfxEffect (*inst)); }
            run (1200);
            // The pointer over it.
            mine->mouseMove (ours);
            run (300);
            seen.x = jsfxVariable (*inst, "mouse_x");
            seen.y = jsfxVariable (*inst, "mouse_y");
            // What it drew, before the theme: ysfx's view as JUCE draws it, Kalibre's as the JSFX drew it.
            seen.picture = mine->frame();
            // A button down and the wheel turned, then the button up.
            {
                auto down = ours;
                down.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton);
                mine->mouseDown (down);
                mine->mouseWheel (ours, kf::ui::Wheel { 0.0f, 0.5f });
            }
            run (300);
            seen.capDown = jsfxVariable (*inst, "mouse_cap");
            seen.wheel = jsfxVariable (*inst, "mouse_wheel");
            mine->mouseUp (ours);
            run (300);
            seen.capUp = jsfxVariable (*inst, "mouse_cap");
            theirs.reset();   // the view goes first, then the JSFX
            mine.reset();
            return seen;
        };
        // ysfx's view's answers kept, a file per system (its pointer rests on the screen's
        // scale, its drawing on the system's fonts): asked while JUCE is here (0199 layer 7, piece 8, step d).
        auto line = [&] (const Seen& v) { return std::string (id) + ": pointer " + std::to_string ((int) v.x) + " " + std::to_string ((int) v.y)
                                                 + " mouse_cap " + std::to_string ((int) v.capDown) + " then " + std::to_string ((int) v.capUp)
                                                 + " mouse_wheel " + std::to_string ((int) v.wheel); };
        const Seen live;
        const auto m = drive (false);
        ourLines.push_back (line (m));
        CHECK (m.x > 0);
        const auto tp = keptUi::juceDrew (refs::onThisScreen (kf::String ("family/jsfx-") + id), live.picture);
        CHECK (m.picture.isValid() && m.picture.getWidth() == 640 && m.picture.getHeight() == 400);
        CHECK (tp.getWidth() == 640 && tp.getHeight() == 400);
        const Seen t { 0, 0, 0, 0, -1, tp };
        if (m.picture.getWidth() == 640 && t.picture.getWidth() == 640)
        {
            // A JSFX that moves by the clock (a meter, a blink) may differ a little.
            int apart = 0;
            for (int py = 0; py < 400; ++py)
                for (int px = 0; px < 640; ++px)
                    apart += m.picture.pixel (px, py) != t.picture.pixel (px, py) ? 1 : 0;
            std::printf ("  %s: %d of 256000 pixels apart\n", id, apart);
            CHECK (apart * 100 < 256000);
            if (apart * 100 >= 256000)
            {
                // What it drew here, to look at and keep once a device's window has changed on
                // purpose: CI uploads both folders (Transient Shuffler 1.4, 0066).
                keptUi::show (kf::String ("family/jsfx-") + id, m.picture);
                if (const char* to = std::getenv ("KALIBRE_DIFFERING_ANSWERS"); to != nullptr && *to != 0)
                {
                    const auto f = kf::File (kf::String (to)).getChildFile (keptUi::pictureName (refs::onThisScreen (kf::String ("family/jsfx-") + id)));
                    f.getParentDirectory().createDirectory();
                    m.picture.writePng (f);
                }
            }
            ++compared;
        }
    }
    CHECK_EQ (compared, 4);
    CHECK_EQ (keptUi::linesApart (refs::onThisScreen ("family/jsfx-pointer"), ourLines, theirLines), 0);
}

#include "ysfx.h"

// Its review's other findings, on the device as Kalibre plays it.
TEST ("family devices: MIDI Production Center leaves no note stuck")
{
    testing::Made p = makeJsfx (jsfxRef (spec ("midi-production-center")));
    CHECK (p != nullptr);
    if (! p) return;
    p->prepareToPlay (48000, 2048);
    auto set = [&] (const char* name, double v)
    {
        auto* q = ysfx_find_var (jsfxEffect (*p), name);
        CHECK (q != nullptr);
        if (q) *q = v;
    };
    std::map<int, int> sounding;   // by channel and pitch
    auto block = [&] (std::initializer_list<kf::midi::Message> in)
    {
        const int samples = 512;
        static StoppedAt120 head;
        p->setPlayHead (&head);
        kf::audio::Buffer<float> b (2, samples);
        b.clear();
        kf::midi::Buffer m;
        int at = 5;
        for (auto& x : in) { m.addEvent (x, at); at += 200; }
        p->processBlock (b, m);
        head.samples += samples;
        for (const auto md : m)
        {
            const kf::midi::Message msg (md.data, md.numBytes, md.samplePosition);
            const int key = msg.getChannel() * 128 + msg.getNoteNumber();
            if (msg.isNoteOn()) sounding[key] = 1;
            else if (msg.isNoteOff()) sounding.erase (key);
        }
    };
    const auto on = [] (int n) { return kf::midi::Message::noteOn (1, n, (std::uint8_t) 100); };
    const auto off = [] (int n) { return kf::midi::Message::noteOff (1, n); };
    block ({}); block ({});

    // A pad's key held while Sample is armed, and let go after it's put off again.
    set ("ui_req_cap", 1); block ({});
    block ({ on (36) });
    CHECK_EQ ((int) sounding.size(), 1);
    set ("ui_req_cap", 1); block ({});
    block ({ off (36) });
    CHECK (sounding.empty());

    // Panic reaches a note passed through.
    sounding.clear();
    block ({ on (20) });
    CHECK_EQ ((int) sounding.size(), 1);
    set ("ui_req_panic", 1); block ({});
    CHECK (sounding.empty());
    block ({ off (20) });

    // A key held while it's made a pad's note.
    sounding.clear();
    block ({ on (20) });
    set ("ui_learn", 1); block ({ on (20) });
    block ({ off (20) });
    CHECK (sounding.empty());
}

TEST ("stage 6 (0199, layer 7, piece 6, step 9): a JSFX's keys reach it from Kalibre's own view, and its gfx_showmenu is Kalibre's own menu, the one chosen answered on the JSFX's thread")
{
    // A JSFX of the test's own: the keys it's given, in turn, and a menu on a right-click.
    const auto file = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-view-test.jsfx");
    file.replaceWithText ("desc:Kalibre's view test\n"
                          "@init\nn = 0; chosen = -1; was = 0;\n"
                          "@gfx 320 200\n"
                          "gfx_r = gfx_g = gfx_b = 1; gfx_rect (10, 10, 30, 20);\n"
                          "while (c = gfx_getchar(); c > 0 ? (n == 0 ? k0 = c : n == 1 ? k1 = c : n == 2 ? k2 = c : n == 3 ? k3 = c : k4 = c; n += 1;); c > 0;);\n"
                          "(mouse_cap & 2) ? (was == 0 ? (was = 1; gfx_x = mouse_x; gfx_y = mouse_y;\n"
                          "    chosen = gfx_showmenu (\"First|!Second|#Greyed||>Sub|Inner|<Last|Third\");)) : was = 0;\n");
    auto load = [&]
    {
        ysfx_config_u config { ysfx_config_new() };
        ysfx_u fx { ysfx_new (config.get()) };
        CHECK (ysfx_load_file (fx.get(), file.getFullPathName().toRawUTF8(), 0) && ysfx_compile (fx.get(), 0));
        ysfx_set_sample_rate (fx.get(), 48000);
        ysfx_set_block_size (fx.get(), 512);
        ysfx_init (fx.get());
        return fx;
    };
    auto var = [] (ysfx_t* fx, const char* name) { const auto* v = ysfx_find_var (fx, name); return v != nullptr ? (double) *v : -99.0; };
    auto run = [] (int ms) { const auto until = kf::time::msCounter() + (std::uint32_t) ms; while (kf::time::msCounter() < until) kf::messages::runDispatchLoopUntil (20); };

    // F3, Ctrl+A, x, the left arrow, as REAPER gives them. (ysfx's own view's answers were kept here
    // until 0251: 13158 257 120 and the arrow backwards, ysfx's faults and not REAPER's.)
    {
        auto fx = load();
        kal::JsfxView mine;
        mine.setBounds ({ 0, 0, 320, 200 });
        mine.setEffect (fx.get());
        run (300);
        using K = kf::ui::Key;
        mine.keyPressed (K (K::F1 + 2));
        mine.keyPressed (K ('A', kf::ui::Modifiers (kf::ui::Modifiers::ctrl), 1));
        mine.keyPressed (K ('X', {}, 'x'));
        mine.keyPressed (K (K::left));
        run (400);
        CHECK_EQ (var (fx.get(), "n"), 4.0);
        CHECK_EQ (var (fx.get(), "k0"), (double) (('f' << 8) | '3'));
        CHECK_EQ (var (fx.get(), "k1"), 1.0);
        CHECK_EQ (var (fx.get(), "k2"), (double) 'x');
        CHECK_EQ (var (fx.get(), "k3"), (double) (('l' << 24) | ('e' << 16) | ('f' << 8) | 't'));

        // A right-click: the JSFX asks for its menu (on its own thread, which waits); chosen once it's open.
        std::string seen;
        std::function<void (const kf::ui::Menu&, const std::string&)> describe = [&] (const kf::ui::Menu& m, const std::string& in)
        {
            for (auto& i : m.items())
            {
                if (i.isSeparator()) { seen += in + "---|"; continue; }
                seen += in + i.text.toStdString() + (i.sub ? "" : " " + std::to_string (i.id)) + (i.ticked ? " ticked" : "") + (i.enabled ? "" : " greyed") + "|";
                if (i.sub) describe (*i.sub, in + "  ");
            }
        };
        kf::ui::Mouse right;
        right.position = { 40, 30 };
        right.mods = kf::ui::Modifiers (kf::ui::Modifiers::rightButton);
        mine.mouseDown (right);
        const auto until = kf::time::msCounter() + 3000;
        while (uikf::heldMenu() == nullptr && kf::time::msCounter() < until) kf::messages::runDispatchLoopUntil (10);
        CHECK (uikf::heldMenu() != nullptr);
        if (auto* m = uikf::heldMenu()) { describe (*m, ""); uikf::chooseInHeldMenu (5); }
        mine.mouseUp (right);
        run (300);
        CHECK_EQ (seen, std::string ("First 1|Second 2 ticked|Greyed 3 greyed|---|Sub|  Inner 4|  Last 5|Third 6|"));
        CHECK_EQ (var (fx.get(), "chosen"), 5.0);
    }
    file.deleteFile();
}

TEST ("family devices: a JSFX's keys are REAPER's: the arrows and named keys as EEL2 writes them, letters with Command, and Command and Shift told with no button down (0251)")
{
    // A JSFX of the test's own: each key it's given with mouse_cap as it reads it, and whether it's
    // EEL2's own spelling of it, as the family's scripts ask (c == 'left').
    const auto file = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-keys-test.jsfx");
    const auto plain = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-no-keys-test.jsfx");
    file.replaceWithText ("desc:Kalibre's keys test\n"
                          "@init\nn = 0; named = 0; drawn = 0;\n"
                          "@gfx 320 200\n"
                          "cap = mouse_cap;\n"
                          "while ((c = gfx_getchar()) > 0) (\n"
                          "  1000[n] = c; 2000[n] = mouse_cap;\n"
                          "  c == (n == 0 ? 'left' : n == 1 ? 'rght' : n == 2 ? 'up' : n == 3 ? 'down' : n == 4 ? 'pgup' : n == 5 ? 'pgdn'\n"
                          "      : n == 6 ? 'home' : n == 7 ? 'end' : n == 8 ? 'ins' : n == 9 ? 'del' : n == 10 ? 'f1' : n == 11 ? 'f12' : -1) ? named += 1;\n"
                          "  last = c; lastcap = mouse_cap; before = n > 0 ? 1000[n - 1]; beforecap = n > 0 ? 2000[n - 1];\n"
                          "  n += 1;\n"
                          ");\ndrawn += 1;\n");
    plain.replaceWithText ("desc:Kalibre's test of a script that never asks for keys\n@init\ndrawn = 0;\n@gfx 320 200\ncap = mouse_cap;\ndrawn += 1;\n");
    auto load = [] (const kf::File& f)
    {
        ysfx_config_u config { ysfx_config_new() };
        ysfx_u fx { ysfx_new (config.get()) };
        CHECK (ysfx_load_file (fx.get(), f.getFullPathName().toRawUTF8(), 0) && ysfx_compile (fx.get(), 0));
        ysfx_set_sample_rate (fx.get(), 48000);
        ysfx_set_block_size (fx.get(), 512);
        ysfx_init (fx.get());
        return fx;
    };
    auto var = [] (ysfx_t* fx, const char* name) { const auto* v = ysfx_find_var (fx, name); return v != nullptr ? (double) *v : -99.0; };
    // However slow its frames are (CI's Mac can take longer than any time guessed here): until it has drawn
    // with what it's been told. Two frames can be on their way already, so the fourth from now.
    auto settle = [&] (ysfx_t* fx) { const double from = var (fx, "drawn"); testing::waitUntil ([&] { return var (fx, "drawn") >= from + 4; }); CHECK (var (fx, "drawn") >= from + 4); };
    // Until it has had so many keys, and that frame is over.
    auto had = [&] (ysfx_t* fx, double keys) { testing::waitUntil ([&] { return var (fx, "n") >= keys; }); settle (fx); };
    using K = kf::ui::Key;
    using M = kf::ui::Modifiers;
    {
        auto fx = load (file);
        kal::JsfxView view;
        view.setBounds ({ 0, 0, 320, 200 });
        view.setEffect (fx.get());
        view.focusGained();
        settle (fx.get());
        // As each system's window gives them: no character with a key that types none.
        for (int code : { (int) K::left, (int) K::right, (int) K::up, (int) K::down, (int) K::pageUp, (int) K::pageDown, (int) K::home,
                          (int) K::end, (int) K::insert, (int) K::deleteForward, (int) K::F1, (int) K::F1 + 11 })
            view.keyPressed (K (code));
        had (fx.get(), 12);
        CHECK_EQ (var (fx.get(), "n"), 12.0);
        CHECK_EQ (var (fx.get(), "named"), 12.0);
        // One key: what it arrives as, and mouse_cap with it.
        auto gives = [&] (K k, double code, double cap)
        {
            const double before = var (fx.get(), "n");
            view.keyPressed (k);
            had (fx.get(), before + 1);
            CHECK_EQ (var (fx.get(), "n"), before + 1.0);
            CHECK_EQ (var (fx.get(), "last"), code);
            CHECK_EQ (var (fx.get(), "lastcap"), cap);
        };
        gives (K (K::tab), 9, 0);
        gives (K (K::tab, M (M::shift)), 9, 8);
        gives (K (K::enter), 13, 0);
        gives (K (K::escape), 27, 0);
        gives (K (K::backspace), 8, 0);
        gives (K ('Z', M (M::command), U'z'), 26, 4);          // the Mac's: Command types its letter
        gives (K ('Z', M (M::command)), 26, 4);                // Windows': with Ctrl, none typed. And twice running.
        gives (K ('Z', M (M::command | M::shift), U'z'), 26, 12);
        gives (K ('Z', M (M::command | M::alt)), 282, 20);
        gives (K ('A', M (M::alt)), 321, 16);
        gives (K ('=', M (M::command), U'='), '=', 4);
        gives (K ('B', M (M::shift), U'B'), 'B', 8);
        gives (K ('B', {}, U'b'), 'b', 0);
       #if KF_MAC
        gives (K ('A', M (M::ctrl)), 1, 32);                   // the Mac's Control: a letter's number too, but not Command's bit
       #endif
        // Two before the next frame: each with the modifiers it was pressed with.
        const double before = var (fx.get(), "n");
        view.keyPressed (K (K::tab, M (M::shift)));
        view.keyPressed (K ('X', {}, U'x'));
        had (fx.get(), before + 2);
        CHECK_EQ (var (fx.get(), "before"), 9.0);
        CHECK_EQ (var (fx.get(), "beforecap"), 8.0);
        CHECK_EQ (var (fx.get(), "last"), (double) 'x');
        CHECK_EQ (var (fx.get(), "lastcap"), 0.0);
        // Without the keys, no modifiers (REAPER's rule).
        view.focusLost();
        view.keyPressed (K ('Q', M (M::command), U'q'));
        had (fx.get(), before + 3);
        CHECK_EQ (var (fx.get(), "lastcap"), 0.0);
    }
    {
        // Nor to a script that never asks for a key.
        auto fx = load (plain);
        kal::JsfxView view;
        view.setBounds ({ 0, 0, 320, 200 });
        view.setEffect (fx.get());
        view.focusGained();
        settle (fx.get());
        kf::ui::Mouse e;
        e.position = { 40, 30 };
        kf::ui::noteModifiers (M (M::shift));
        view.mouseMove (e);
        settle (fx.get());
        CHECK_EQ (var (fx.get(), "cap"), 0.0);
        // With a button down it's told them, as before.
        e.mods = M (M::leftButton | M::shift);
        view.mouseDown (e);
        settle (fx.get());
        CHECK_EQ (var (fx.get(), "cap"), 9.0);
        view.mouseUp (e);
        kf::ui::noteModifiers (M());
    }
    file.deleteFile();
    plain.deleteFile();
}

TEST ("family devices: the Drawers' keys work: Tab and the arrows move a slider, Shift+Tab goes back, Command+Z undoes a stroke, Command+= makes the words bigger (0251)")
{
    kal::testing::TheLook look;
    using K = kf::ui::Key;
    using M = kf::ui::Modifiers;
    testing::Made inst = makeJsfx (jsfxRef (spec ("filter-drawer")));
    CHECK (inst != nullptr);
    if (! inst) return;
    inst->prepareToPlay (48000, 512);
    auto ed = testing::openedWindow (*inst);
    ed->showOnScreen();
    kal::JsfxView* view = nullptr;
    for (auto* ch : (*ed)->children()) if (auto* v = dynamic_cast<kal::JsfxView*> (ch)) view = v;
    CHECK (view != nullptr);
    if (! view) return;
    auto var = [&] (const char* name) { return jsfxVariable (*inst, name); };
    auto until = [&] (const std::function<bool()>& so) { testing::waitUntil ([&] { play (*inst, 1); return so(); }); return so(); };
    // Until it has drawn with what it's been told: two frames can be on their way already.
    auto settle = [&] { const double from = var ("frame_no"); CHECK (until ([&] { return var ("frame_no") >= from + 4; })); };
    view->grabKeyboardFocus();
    CHECK (until ([&] { return var ("cvw") > 100 && var ("cvh") > 100; }));
    settle();
    // Through its window, as the system's keys come, then until the script has answered. (A fixed 120 ms was
    // too short for CI's Mac: a Tab answered late moved the focus past Amount before the arrows.)
    auto press = [&] (K k, const char* changes)
    {
        const double was = var (changes);
        ed->in().key (k);
        const bool answered = until ([&] { return var (changes) != was; });
        CHECK (answered);
        settle();
        return answered;
    };
    // A stroke with the pencil.
    CHECK_EQ (var ("hist_cur"), 0.0);
    const double cvx = var ("cvx"), cvy = var ("cvy"), cvw = var ("cvw"), cvh = var ("cvh");
    CHECK (cvw > 100 && cvh > 100);
    kf::ui::Mouse e;
    e.mods = M (M::leftButton);
    auto at = [&] (double f, double g) { e.position = { inView (*inst, cvx + f * cvw), inView (*inst, cvy + g * cvh) }; };
    at (0.3, 0.3); view->mouseMove (e); settle(); view->mouseDown (e); settle();
    for (int i = 1; i <= 5; ++i) { at (0.3 + 0.05 * i, 0.3 + 0.05 * i); view->mouseDrag (e); settle(); }
    e.mods = M(); view->mouseUp (e); settle();
    CHECK_EQ (var ("hist_cur"), 1.0);
    press (K ('Z', M (M::command), U'z'), "hist_cur");
    CHECK_EQ (var ("hist_cur"), 0.0);
    press (K ('Z', M (M::command | M::shift), U'z'), "hist_cur");
    CHECK_EQ (var ("hist_cur"), 1.0);
    press (K ('Z', M (M::command), U'z'), "hist_cur");
    CHECK_EQ (var ("hist_cur"), 0.0);
    // Tab to Amount (its control 210), then the arrows.
    for (int i = 0; i < 80 && var ("ui_focus") != 210.0; ++i) if (! press (K (K::tab), "ui_focus")) break;
    CHECK_EQ (var ("ui_focus"), 210.0);
    const double amount = var ("slider1");
    press (K (K::right), "slider1");
    const double up = var ("slider1");
    CHECK (up > amount);
    press (K (K::left), "slider1");
    press (K (K::left), "slider1");
    CHECK (var ("slider1") < amount);
    // Shift+Tab: back one, and Tab to it again.
    press (K (K::tab, M (M::shift)), "ui_focus");
    CHECK (var ("ui_focus") != 210.0);
    press (K (K::tab), "ui_focus");
    CHECK_EQ (var ("ui_focus"), 210.0);
    const double words = var ("ui_text");
    press (K ('=', M (M::command), U'='), "ui_text");
    CHECK (var ("ui_text") > words);
    press (K (K::escape), "ui_focus");
    CHECK_EQ (var ("ui_focus"), -1.0);
}

TEST ("family devices: a Command key a device's own script uses is its alone, and every other one is Kalibre's (0251)")
{
    kal::testing::TheLook look;
    using K = kf::ui::Key;
    using M = kf::ui::Modifiers;
    // What each script's keys are, read from the script itself, so an updated one can't come apart from Kalibre's list.
    struct Script { const char* id; const char* file; };
    for (const auto& d : { Script { "audio-drawer", "audio-drawer/ad_ui.jsfx-inc" }, Script { "filter-drawer", "filter-drawer/fd_ui.jsfx-inc" },
                           Script { "eq-drawer", "eq-drawer/ed_ui.jsfx-inc" }, Script { "waveshape-drawer", "waveshape-drawer/ws_ui.jsfx-inc" },
                           Script { "audio-gen", "audio-gen/ag_ui.jsfx-inc" }, Script { "legato-creator", nullptr }, Script { "autocc", nullptr },
                           Script { "audio-visualizer", nullptr }, Script { "reverberator", nullptr } })
    {
        std::string uses = String (d.id) == "legato-creator" || String (d.id) == "audio-visualizer" ? "=+-0" : String (d.id) == "autocc" ? "ZY" : "";
        if (d.file != nullptr)
        {
            const auto text = kf::File (KALIBRE_SOURCE_DIR).getChildFile ("Engines/jsfx").getChildFile (d.file).loadFileAsString().toStdString();
            const auto from = text.find ("c >= 1 && c <= 26 && cmd"), to = text.find (") : cmd &&", from);
            CHECK (from != std::string::npos && to != std::string::npos);
            if (from == std::string::npos || to == std::string::npos) continue;
            const auto part = text.substr (from, to - from);
            for (size_t i = part.find ("c == "); i != std::string::npos; i = part.find ("c == ", i + 1))
                uses += (char) ('A' + std::atoi (part.c_str() + i + 5) - 1);
            CHECK (uses.size() >= 3);
            uses += "=+-0";
        }
        testing::Made inst = makeJsfx (jsfxRef (spec (d.id)));
        CHECK (inst != nullptr);
        if (! inst) continue;
        inst->prepareToPlay (48000, 512);
        auto ed = testing::openedWindow (*inst);
        kal::JsfxView* view = nullptr;
        for (auto* ch : (*ed)->children()) if (auto* v = dynamic_cast<kal::JsfxView*> (ch)) view = v;
        CHECK (view != nullptr);
        if (! view) continue;
        // True: the device's alone. False: left for Kalibre.
        std::string kept, wanted;
        for (char c : std::string ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789=+-"))
        {
            if (view->keyPressed (K (c, M (M::command), (char32_t) std::tolower (c)))) kept += c;
            if (uses.find (c) != std::string::npos) wanted += c;
        }
        std::printf ("    %s keeps Command with %s\n", d.id, kept.empty() ? "nothing" : kept.c_str());
        CHECK_EQ (kept, wanted);
        // Redo is Command+Shift+Z; with Option it's another shortcut, Kalibre's.
        CHECK_EQ (view->keyPressed (K ('Z', M (M::command | M::shift), U'z')), uses.find ('Z') != std::string::npos);
        CHECK (! view->keyPressed (K ('Z', M (M::command | M::alt))));
    }
}

TEST ("family devices: in Kalibre's window, Command+Z in a Drawer leaves the song alone, and after a click outside it is the song's again (0251)")
{
    kal::testing::TheLook look;
    using K = kf::ui::Key;
    using M = kf::ui::Modifiers;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Lead");
    edit::addDevice (c.project, t, jsfxRef (spec ("filter-drawer")), DeviceRole::AudioFx);
    testing::MainHeld main (c);
    main.setSize (1600, 1300);
    c.selectTracks ({ t });
    c.focusTrack = t;
    c.zoneTab = ZoneTab::Devices;
    main->showLowerZone();
    c.refresh();
    kal::JsfxView* view = nullptr;
    std::function<void (kf::ui::View&)> findDrawing = [&] (kf::ui::View& v)
    {
        if (auto* j = dynamic_cast<kal::JsfxView*> (&v)) view = j;
        for (auto* k : v.children()) findDrawing (*k);
    };
    for (int i = 0; i < 100 && view == nullptr; ++i) { kf::messages::runDispatchLoopUntil (30); findDrawing (*main); }
    CHECK (view != nullptr);
    if (! view) return;
    c.apply ("Rename", [&] (Project& p) { p.tracks[0].name = "Changed"; });
    const auto name = [&] { return c.project.tracks[0].name; };
    view->grabKeyboardFocus();
    CHECK (main.window.focused() == view);
    main.window.key (K ('Z', M (M::command), U'z'));
    CHECK_EQ (name(), std::string ("Changed"));
    // Kalibre's own keys still come through it: Command+B, the browser.
    CHECK (main.window.key (K ('B', M (M::command), U'b')));
    main.window.key (K ('B', M (M::command), U'b'));
    // A click on the empty arrangement.
    kf::ui::View* arrangement = nullptr;
    std::function<void (kf::ui::View&)> findArrangement = [&] (kf::ui::View& v)
    {
        if (dynamic_cast<Arrange*> (&v) != nullptr) arrangement = &v;
        for (auto* k : v.children()) findArrangement (*k);
    };
    findArrangement (*main);
    CHECK (arrangement != nullptr);
    if (! arrangement) return;
    kf::draw::Point empty { (float) arrangement->getWidth() * 0.7f, (float) arrangement->getHeight() * 0.8f };
    for (auto* v = arrangement; v != nullptr && v != &*main; v = v->parent()) { empty.x += v->bounds().x; empty.y += v->bounds().y; }
    main.window.mouseDown (empty, M (M::leftButton), 1.0);
    main.window.mouseUp (empty, M(), 1.1);
    CHECK (main.window.focused() != view);
    main.window.key (K ('Z', M (M::command), U'z'));
    CHECK_EQ (name(), std::string ("Lead"));
}

TEST ("family devices: Trombolese plays the UAT's melody (A4 to G5, at 100 BPM) without blowing up: no louder at its end than through it (found in the UAT)")
{
    Project p;
    p.tempo.setTempoAt (0, 100.0);
    const Id t = edit::addTrack (p, TrackKind::Track, "Lead");
    edit::addDevice (p, t, tromboleseRef(), DeviceRole::Instrument);
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 16);
    const struct { int pitch; double start, length; } melody[] {
        { 69, 0, 1 }, { 72, 1, 1 }, { 76, 2, 2 }, { 77, 4, 1 }, { 76, 5, .5 }, { 74, 5.5, .5 }, { 72, 6, 2 },
        { 72, 8, 1 }, { 74, 9, 1 }, { 76, 10, 1 }, { 79, 11, 1 }, { 74, 12, 3 }, { 71, 15, 1 },
    };
    for (auto& n : melody)
        edit::addNote (p, clip, { 0, (Tick) std::llround (n.start * PPQ), (Tick) std::llround (n.length * PPQ), n.pitch, 96 });
    const auto song = renderSong (p, 10.0, "trombolese-uat");
    CHECK (song.getNumSamples() > 0);
    if (song.getNumSamples() == 0) return;
    const int second = 48000;
    auto peakOf = [&] (int from, int to)
    {
        float m = 0;
        for (int ch = 0; ch < 2; ++ch) m = std::max (m, song.getMagnitude (ch, from, std::min (to, song.getNumSamples()) - from));
        return m;
    };
    const float through = peakOf (0, 7 * second), end = peakOf (7 * second, 10 * second);
    std::printf ("    trombolese: peak %.3f through the first 7 s, %.3f after\n", through, end);
    CHECK (through > 0.01f);
    CHECK (end < 1.0f);
    CHECK (end < through * 4.0f);
}

TEST ("family devices: Trombolese's notes are about as loud as each other, held alone or slid between (found in the UAT: B4 six times louder)")
{
    auto peakOf = [] (std::vector<std::pair<int, double>> notes, double seconds)
    {
        Project p;
        p.tempo.setTempoAt (0, 100.0);
        const Id t = edit::addTrack (p, TrackKind::Track, "Lead");
        edit::addDevice (p, t, tromboleseRef(), DeviceRole::Instrument);
        const Id clip = edit::addMidiClip (p, t, 0, PPQ * 16);
        double at = 0;
        for (auto& [pitch, beats] : notes)
        {
            edit::addNote (p, clip, { 0, (Tick) std::llround (at * PPQ), (Tick) std::llround (beats * PPQ), pitch, 96 });
            at += beats;
        }
        const auto s = renderSong (p, seconds, "trombolese-level");
        float m = 0;
        for (int ch = 0; ch < 2; ++ch) m = std::max (m, s.getMagnitude (ch, 0, s.getNumSamples()));
        return m;
    };
    float quietest = 1e9f, loudest = 0;
    for (int pitch = 52; pitch <= 79; ++pitch)
    {
        const float m = peakOf ({ { pitch, 3 } }, 2.5);
        quietest = std::min (quietest, m);
        loudest = std::max (loudest, m);
        if (m > 0.3f) std::printf ("    trombolese: note %d peaks at %.3f\n", pitch, m);
    }
    CHECK (quietest > 0.01f);
    CHECK (loudest < 0.3f);   // at its Volume of -6 dB
    // Touching notes slide from one to the next: never louder than the notes themselves.
    for (auto [from, to] : { std::pair { 74, 71 }, { 79, 74 }, { 72, 65 }, { 60, 76 }, { 76, 60 } })
    {
        const float m = peakOf ({ { from, 3 }, { to, 2 } }, 3.5);
        if (m > 0.3f) std::printf ("    trombolese: %d to %d peaks at %.3f\n", from, to, m);
        CHECK (m < 0.3f);
    }
}

TEST ("family devices: AutoCC plays its CC curves while a key is held: CC1 and CC11 rise and fall back, CC7 and CC21 held, the note passed on (0147)")
{
    testing::Made inst = makeJsfx (jsfxRef (spec ("autocc")));
    CHECK (inst != nullptr);
    if (! inst) return;
    StoppedAt120 head;
    inst->setPlayHead (&head);
    inst->prepareToPlay (48000, 512);
    // Each block's CCs, by number, as the instrument after it would get them; the note-ons too.
    std::map<int, std::vector<int>> cc;
    std::vector<int> notesOn;
    kf::audio::Buffer<float> b (2, 512);
    auto run = [&] (int blocks, std::function<void (kf::midi::Buffer&)> first = {})
    {
        for (int i = 0; i < blocks; ++i)
        {
            kf::midi::Buffer m;
            if (first && i == 0) first (m);
            b.clear();
            inst->processBlock (b, m);
            head.samples += 512;
            for (const auto md : m)
            {
                const auto msg = kf::midi::Message (md.data, md.numBytes);
                if (msg.isController()) cc[msg.getControllerNumber()].push_back (msg.getControllerValue());
                if (msg.isNoteOn()) notesOn.push_back (msg.getNoteNumber());
            }
        }
    };
    run (10);                                                     // at rest: the floors sent once
    CHECK (! cc[1].empty() && cc[1].back() == 91);   // the Default preset's floor
    CHECK (! cc[7].empty() && cc[7].back() == 94);
    CHECK (! cc[21].empty() && cc[21].back() == 92);
    cc.clear();
    run (300, [] (kf::midi::Buffer& m) { m.addEvent (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100), 100); });   // C3 held 3.2 s
    CHECK_EQ (notesOn.size(), size_t (1));
    if (! notesOn.empty()) CHECK_EQ (notesOn.front(), 60);
    const auto top1 = cc[1].empty() ? 0 : *std::max_element (cc[1].begin(), cc[1].end());
    const auto top11 = cc[11].empty() ? 0 : *std::max_element (cc[11].begin(), cc[11].end());
    CHECK (cc[1].size() > 10);                                    // a curve, not a jump
    CHECK (top1 >= 112 && top1 <= 118);                           // 91 to 115 over 2.6 s, as its README measures
    CHECK (top11 > 95);
    CHECK (std::is_sorted (cc[1].begin(), cc[1].end()));          // rising all the way while held
    cc.clear();
    run (150, [] (kf::midi::Buffer& m) { m.addEvent (kf::midi::Message::noteOff (1, 60), 0); });   // let go: back down within a second
    CHECK (! cc[1].empty() && cc[1].back() == 91);
    CHECK (std::is_sorted (cc[1].rbegin(), cc[1].rend()));
    std::printf ("    autocc: CC1 peaked at %d, CC11 at %d\n", top1, top11);
}

//==============================================================================
// Legato Creator and Audio Drawer (decision 0153)

namespace
{
// A legato line played into Legato Creator MIDI on one track: C3 held into D3,
// overlapping, then let go. Each block: the MIDI half, then (as the instrument
// eats the notes) the audio half with no MIDI, on that track, then the other track's.
struct LegatoPair
{
    testing::Made midi, legato;
    StoppedAt120 head;
    LegatoPair()
    {
        for (const char* id : { "legato-creator-midi", "legato-creator" })
        {
            testing::Made inst = makeJsfx (jsfxRef (spec (id)));
            if (inst) { inst->setPlayHead (&head); inst->prepareToPlay (48000, 512); }
            (String (id) == "legato-creator" ? legato : midi) = std::move (inst);
        }
    }
    bool ok() const { return midi && legato; }
    void block (std::function<void (kf::midi::Buffer&)> notes = {})
    {
        kf::midi::Buffer m;
        if (notes) notes (m);
        kf::audio::Buffer<float> none (0, 512), b (2, 512);
        midi->processBlock (none, m);
        kf::midi::Buffer eaten;
        b.clear();
        legato->processBlock (b, eaten);
        head.samples += 512;
    }
};

void playLine (LegatoPair& a, LegatoPair& b)
{
    for (int i = 0; i < 60; ++i)
    {
        a.block ([i] (kf::midi::Buffer& m)
        {
            if (i == 2) m.addEvent (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100), 10);
            if (i == 30) m.addEvent (kf::midi::Message::noteOn (1, 62, (std::uint8_t) 100), 10);   // held into: a line
            if (i == 33) m.addEvent (kf::midi::Message::noteOff (1, 60), 10);
            if (i == 55) m.addEvent (kf::midi::Message::noteOff (1, 62), 10);
        });
        b.block();
    }
}
} // namespace

TEST ("family devices: Legato Creator's two halves find each other by track; a second pair on another track hears nothing of the first's (0153)")
{
    LegatoPair a, b;
    CHECK (a.ok() && b.ok());
    if (! a.ok() || ! b.ok()) return;
    // As the engine places them: A's on track 0 (before and after an instrument), B's on track 1.
    setJsfxPlacement (*a.midi, 0, 0);
    setJsfxPlacement (*a.legato, 0, 2);
    setJsfxPlacement (*b.midi, 1, 0);
    setJsfxPlacement (*b.legato, 1, 2);
    CHECK_EQ (jsfxPlacement (*a.legato), 0);
    CHECK_EQ (jsfxPlacement (*b.legato), 1);
    playLine (a, b);
    CHECK_EQ (jsfxVariable (*a.legato, "n_joined"), 1.0);        // D3 joined to C3
    CHECK_EQ (jsfxVariable (*a.legato, "source"), 1.0);          // reading Legato Creator MIDI
    CHECK_EQ (jsfxVariable (*b.legato, "n_joined"), 0.0);        // nothing of A's line
    CHECK_EQ (jsfxVariable (*b.legato, "source"), 1.0);          // its own MIDI half, on its own track
    // Not a JSFX: no place to set.
    PluginManager plugins;
    String error;
    testing::Made synth = testing::create (plugins, synthRef(), 48000, 512, error);
    CHECK (synth && jsfxPlacement (*synth) == -100);
}

TEST ("family devices: in a song the engine tells each JSFX its track and its place in the chain (0153)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    Id lc[2] {}, midi[2] {};
    for (int i = 0; i < 2; ++i)
    {
        const Id t = edit::addTrack (c.project, TrackKind::Track, i == 0 ? "Violins" : "Cellos");
        midi[i] = edit::addDevice (c.project, t, jsfxRef (spec ("legato-creator-midi")), DeviceRole::MidiFx);
        edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
        lc[i] = edit::addDevice (c.project, t, jsfxRef (spec ("legato-creator")), DeviceRole::AudioFx);
    }
    const Id onMaster = edit::addDevice (c.project, c.project.master.id, jsfxRef (spec ("reverberator")), DeviceRole::AudioFx);
    c.refresh();
    for (int i = 0; i < 2; ++i)
    {
        auto* m = engine.deviceInstance (midi[i]);
        auto* l = engine.deviceInstance (lc[i]);
        CHECK (m && l);
        if (m && l) { CHECK_EQ (jsfxPlacement (*m), i); CHECK_EQ (jsfxPlacement (*l), i); }
    }
    auto* r = engine.deviceInstance (onMaster);
    CHECK (r && jsfxPlacement (*r) == -1);
    // A track moved: told again.
    c.apply ("Move", [] (Project& p) { edit::moveTrack (p, p.tracks[1].id, p.tracks[0].id, 0); });
    if (auto* l = engine.deviceInstance (lc[1])) CHECK_EQ (jsfxPlacement (*l), 0);
}

TEST ("family devices: Audio Drawer plays the library's first shape, a sine, in tune from the keys (0153)")
{
    testing::Made inst = makeJsfx (jsfxRef (spec ("audio-drawer")));
    CHECK (inst != nullptr);
    if (! inst) return;
    StoppedAt120 head;
    inst->setPlayHead (&head);
    inst->prepareToPlay (48000, 512);
    std::vector<float> out;
    for (int i = 0; i < 40; ++i)
    {
        kf::midi::Buffer m;
        if (i == 0) m.addEvent (kf::midi::Message::noteOn (1, 69, (std::uint8_t) 110), 0);   // A, 440 Hz
        kf::audio::Buffer<float> b (2, 512);
        b.clear();
        inst->processBlock (b, m);
        if (i >= 10) out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
    }
    CHECK_EQ (jsfxLoadError (*inst), String());   // 1.0 didn't compile (1e30); 1.0.1 does
    float peak = 0;
    int crossings = 0;
    for (size_t i = 1; i < out.size(); ++i)
    {
        peak = std::max (peak, std::abs (out[i]));
        if ((out[i - 1] < 0) != (out[i] < 0)) ++crossings;
    }
    const double hz = crossings / 2.0 / ((double) out.size() / 48000.0);
    std::printf ("    audio drawer: peak %.3f, %.1f Hz\n", peak, hz);
    CHECK_EQ (jsfxVariable (*inst, "slider1"), -10.0);   // 1.0.2 starts at -10 dB: a drawn wave is full height (UAT 3 December)
    CHECK (peak > 0.05f);
    CHECK (peak < 0.33f);                                // at most -10 dBFS, not 0 dBFS
    CHECK (std::abs (hz - 440.0) < 5.0);
}

TEST ("family devices: Audio Drawer plays each note at its own sample, however short, and a pedal holds its own channel's only (0153, its 1.3.1)")
{
    auto made = []
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("audio-drawer")));
        if (inst) inst->prepareToPlay (48000, 512);
        return inst;
    };
    StoppedAt120 head;
    // Both ways a note comes: held past its block, and begun and let go inside one (1.3 played nothing).
    for (const int off : { -1, 192 })
    {
        testing::Made inst = made();
        CHECK (inst != nullptr);
        if (! inst) return;
        inst->setPlayHead (&head);
        std::vector<float> out;
        for (int i = 0; i < 6; ++i)
        {
            kf::midi::Buffer m;
            if (i == 2)
            {
                m.addEvent (kf::midi::Message::noteOn (1, 69, (std::uint8_t) 110), 64);
                if (off >= 0) m.addEvent (kf::midi::Message::noteOff (1, 69), off);
            }
            kf::audio::Buffer<float> b (2, 512);
            b.clear();
            inst->processBlock (b, m);
            out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
        }
        CHECK_EQ (jsfxLoadError (*inst), String());
        int first = -1;
        for (size_t i = 0; i < out.size() && first < 0; ++i) if (std::abs (out[i]) > 1e-5f) first = (int) i;
        std::printf ("    a note at sample 64 of its block%s: heard from %d\n", off >= 0 ? ", let go at 192" : "", first < 0 ? -1 : first - 1024);
        CHECK (first >= 1024 + 64 && first < 1024 + 64 + 16);   // a sine starts from nothing, under a 2 ms attack
    }
    // Channel 1's pedal down, a note on channel 2 let go: it ends. On channel 1 it's held.
    for (const int channel : { 1, 2 })
    {
        testing::Made inst = made();
        if (! inst) return;
        inst->setPlayHead (&head);
        float late = 0;
        for (int i = 0; i < 100; ++i)
        {
            kf::midi::Buffer m;
            if (i == 0) m.addEvent (kf::midi::Message::controllerEvent (1, 64, 127), 0);
            if (i == 1) m.addEvent (kf::midi::Message::noteOn (channel, 69, (std::uint8_t) 110), 0);
            if (i == 20) m.addEvent (kf::midi::Message::noteOff (channel, 69), 0);
            kf::audio::Buffer<float> b (2, 512);
            b.clear();
            inst->processBlock (b, m);
            if (i >= 90) late = std::max (late, b.getMagnitude (0, 0, 512));   // 0.75 s after it's let go; Release is 0.12
        }
        std::printf ("    channel 1's pedal down, channel %d's note let go: %.4f\n", channel, late);
        CHECK (channel == 1 ? late > 0.05f : late < 0.001f);
    }
}

TEST ("family devices: a JSFX's sliders that REAPER would show are shown above its window, and move it; one with none shows none (0153)")
{
    kal::testing::TheLook look;
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("legato-creator")));
        CHECK (inst != nullptr);
        if (! inst) return;
        inst->prepareToPlay (48000, 512);
        auto ed = testing::openedWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
        CHECK (*ed);
        if (! *ed) return;
        std::vector<theme::Slider*> sliders;
        std::vector<theme::ComboBox*> lists;
        auto find = [&] (kf::ui::View& c)
        {
            for (auto* s : testing::allIn<theme::Slider> (c)) sliders.push_back (s);
            for (auto* l : testing::allIn<theme::ComboBox> (c)) lists.push_back (l);
        };
        find (**ed);
        // Seven settings: six sliders and Style's three choices (Text size is hidden, as in REAPER).
        CHECK_EQ (sliders.size(), size_t (6));
        CHECK_EQ (lists.size(), size_t (1));
        if (sliders.empty() || lists.empty()) return;
        CHECK_EQ (sliders.front()->getTitle(), String ("Transition time (ms)"));
        CHECK_EQ (lists.front()->getNumItems(), 3);
        CHECK_EQ (lists.front()->getItemText (1), String ("Slide"));
        // Moved: the JSFX's own slider follows, as a hand on it would move it (in its next block).
        sliders.front()->setValue (1.0, kf::ui::Slider::Notify::sync);
        lists.front()->setSelectedItemIndex (1, kf::ui::ComboBox::Notify::sync);
        kf::midi::Buffer m;
        kf::audio::Buffer<float> b (2, 512);
        b.clear();
        inst->processBlock (b, m);
        CHECK_EQ (jsfxVariable (*inst, "slider1"), 250.0);
        CHECK_EQ (jsfxVariable (*inst, "slider2"), 1.0);
        CHECK_EQ (sliders.front()->getTextFromValue (sliders.front()->getValue()), String ("250"));

        // AutoCC hides all its sliders: its window alone, as before.
        testing::Made autocc = makeJsfx (jsfxRef (spec ("autocc")));
        auto ed2 = testing::openedWindow (*autocc);
        sliders.clear();
        lists.clear();
        find (**ed2);
        CHECK (sliders.empty() && lists.empty());
    }
}

//==============================================================================
// Filter Drawer, EQ Drawer and Waveshape Drawer (decision 0154)

TEST ("family devices: the Drawers load, and as they start (a flat filter, a flat EQ, a clean curve) leave a sound as it was (0154)")
{
    for (const char* id : { "filter-drawer", "eq-drawer", "waveshape-drawer" })
    {
        testing::Made inst = makeJsfx (jsfxRef (spec (id)));
        CHECK (inst != nullptr);
        if (! inst) continue;
        CHECK_EQ (jsfxLoadError (*inst), String());
        StoppedAt120 head;
        inst->setPlayHead (&head);
        inst->prepareToPlay (48000, 512);
        const int latency = inst->getLatencySamples();
        // A quiet 220 Hz sine, two seconds; what comes out compared with what went in, its delay allowed for.
        std::vector<float> in, out;
        for (int blk = 0; blk < 190; ++blk)
        {
            kf::audio::Buffer<float> b (2, 512);
            for (int i = 0; i < 512; ++i)
            {
                const float v = 0.25f * (float) std::sin (kf::twoPi<double> * 220.0 * (double) (blk * 512 + i) / 48000.0);
                b.setSample (0, i, v); b.setSample (1, i, v);
                in.push_back (v);
            }
            kf::midi::Buffer m;
            inst->processBlock (b, m);
            out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
            head.samples += 512;
        }
        auto differenceAt = [&] (int shift)
        {
            double err = 0, sig = 0;
            for (size_t i = 48000; i + (size_t) shift < out.size(); ++i)
            {
                const double d = (double) out[i + (size_t) shift] - (double) in[i];
                err += d * d;
                sig += (double) in[i] * in[i];
            }
            return 10.0 * std::log10 (std::max (1e-30, err / sig));
        };
        // Lined up within a sample or two of the delay it reports: Waveshape Drawer's oversampling
        // filters delay a low note a fraction of a sample less than a high one (at 1 and 4 kHz
        // it's exactly the 75 it says), as such filters do. The other two are exact.
        int best = latency;
        for (int k = std::max (0, latency - 2); k <= latency + 2; ++k) if (differenceAt (k) < differenceAt (best)) best = k;
        const double db = differenceAt (best);
        std::printf ("    %s: %d samples late (lines up best at %d), the difference %.1f dB under the sound\n", id, latency, best, db);
        CHECK (db < -40.0);
        if (String (id) != "waveshape-drawer") CHECK (db < -120.0 && best == latency);
    }
}

TEST ("family devices: Filter Drawer changed from Natural to Linear while playing sounds nothing twice, then comes out as late as Kalibre makes up for (0154, its 1.4.1)")
{
    testing::Made inst = makeJsfx (jsfxRef (spec ("filter-drawer")));
    CHECK (inst != nullptr);
    if (! inst) return;
    StoppedAt120 head;
    inst->setPlayHead (&head);
    inst->prepareToPlay (48000, 512);
    CHECK_EQ (jsfxLoadError (*inst), String());
    kf::audio::Parameter* phase = nullptr;
    for (auto* p : inst->getParameters()) if (p->getName (64) == "Phase") phase = p;
    CHECK (phase != nullptr);
    if (! phase) return;
    // A single click in, at the end of the block before the change; then one long after it.
    const int change = 20, second = 120, blocks = 160;
    std::vector<float> out;
    int latency = 0;
    for (int i = 0; i < blocks; ++i)
    {
        if (i == change) phase->setValueNotifyingHost (1.0f);
        if (i == second)
        {
            // The delay told to the host, on the timer: waited for.
            const auto end = kf::time::msCounter() + 5000;
            while (inst->getLatencySamples() < 4000 && kf::time::msCounter() < end) kf::messages::runDispatchLoopUntil (20);
            latency = inst->getLatencySamples();
        }
        kf::audio::Buffer<float> b (2, 512);
        b.clear();
        if (i == change - 1) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, 500, 0.5f);
        if (i == second) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, 0, 0.5f);
        kf::midi::Buffer m;
        inst->processBlock (b, m);
        head.samples += 512;
        out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
    }
    auto heard = [&] (int from, int to)
    {
        std::vector<int> at;
        for (int i = from; i < to; ++i) if (std::abs (out[(size_t) i]) > 0.02f) at.push_back (i - from);
        return at;
    };
    const auto across = heard ((change - 1) * 512, second * 512), after = heard (second * 512, blocks * 512);
    std::printf ("    a click across the change: heard %d time(s); one after it: %d late, %d told\n",
                 (int) across.size(), after.empty() ? -1 : after.front(), latency);
    CHECK (across.size() <= 1);
    CHECK_EQ (after.size(), size_t (1));
    if (! after.empty()) CHECK_EQ (after.front(), latency);
}

TEST ("family devices: a Drawer's window has its own controls, so REAPER's sliders start folded away: one click shows them, and the song keeps which (0154)")
{
    kal::testing::TheLook look;
    {
        auto controls = [] (testing::PanelHeld& root, std::vector<theme::Slider*>& sliders, theme::HouseButton*& fold)
        {
            for (auto* s : testing::allIn<theme::Slider> (*root)) if (s->isShowing()) sliders.push_back (s);
            for (auto* b : testing::allIn<theme::HouseButton> (*root)) if (b->getTitle() == "Sliders") fold = b;
        };
        // A click arrives as a message: waited for, as a busy computer (CI's Mac) can take longer than a moment.
        auto click = [] (theme::HouseButton& b)
        {
            const auto was = b.getButtonText();
            b.triggerClick();
            const auto end = kf::time::msCounter() + 5000;
            while (b.getButtonText() == was && kf::time::msCounter() < end)
                kf::messages::runDispatchLoopUntil (20);
        };
        testing::Made inst = makeJsfx (jsfxRef (spec ("filter-drawer")));
        CHECK (inst != nullptr);
        if (! inst) return;
        inst->prepareToPlay (48000, 512);
        std::vector<std::uint8_t> saved;
        {
            auto ed = testing::openedWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
            ed->showOnScreen();   // shown, so isShowing tells
            std::vector<theme::Slider*> sliders;
            theme::HouseButton* fold = nullptr;
            controls (*ed, sliders, fold);
            CHECK (fold != nullptr);
            if (! fold) return;
            CHECK_EQ (fold->getButtonText(), String ("Show Sliders (7)"));
            CHECK (sliders.empty());
            const int folded = (*ed)->getHeight();
            click (*fold);
            sliders.clear();
            controls (*ed, sliders, fold);
            CHECK_EQ (fold->getButtonText(), String ("Hide Sliders"));
            CHECK_EQ (sliders.size(), size_t (4));                 // Amount, Shift, Mix, Output; three are lists
            CHECK ((*ed)->getHeight() > folded);                    // the window grew to hold them
            saved = inst->getStateInformation();
        }
        // Opened again in a song that kept it open: open.
        testing::Made again = makeJsfx (jsfxRef (spec ("filter-drawer")));
        again->setStateInformation (saved.data(), (int) saved.size());
        {
            auto ed = testing::openedWindow (*again);
            std::vector<theme::Slider*> sliders;
            theme::HouseButton* fold = nullptr;
            controls (*ed, sliders, fold);
            CHECK (fold != nullptr && fold->getButtonText() == "Hide Sliders");
        }
        // EQ Drawer's 52, open: eight rows high, the rest scrolled to.
        testing::Made eq = makeJsfx (jsfxRef (spec ("eq-drawer")));
        {
            auto ed = testing::openedWindow (*eq);
            theme::HouseButton* fold = nullptr;
            std::vector<theme::Slider*> sliders;
            controls (*ed, sliders, fold);
            CHECK (fold != nullptr && fold->getButtonText() == "Show Sliders (52)");
            const int before = (*ed)->getHeight();
            if (fold) click (*fold);
            CHECK (fold != nullptr && fold->getButtonText() == "Hide Sliders");
            CHECK ((*ed)->getHeight() > before);
            CHECK ((*ed)->getHeight() - before <= 8 * theme::px (26) + theme::px (8));
        }
        // Legato Creator draws none of its own: open from the start, as before.
        testing::Made lc = makeJsfx (jsfxRef (spec ("legato-creator")));
        {
            auto ed = testing::openedWindow (*lc);
            theme::HouseButton* fold = nullptr;
            std::vector<theme::Slider*> sliders;
            controls (*ed, sliders, fold);
            CHECK (fold != nullptr && fold->getButtonText() == "Hide Sliders");
        }
    }
}

TEST ("family devices: EQ Drawer's bands, fitted to a drawing in its window, are what its sliders say: none lost between its window and Kalibre (0154, UAT 3 December)")
{
    // The UAT: a smile drawn, the fit made eight bands (as REAPER's EEL2 makes them
    // outside Kalibre), and five came out switched off.
    kal::testing::TheLook look;
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("eq-drawer")));
        CHECK (inst != nullptr);
        if (! inst) return;
        StoppedAt120 head;
        inst->setPlayHead (&head);
        inst->prepareToPlay (48000, 512);
        auto ed = testing::openedWindow (*inst);   // on the screen in a window of Kalibre's own (0199 layer 7, piece 8)
        ed->showOnScreen();
        kf::ui::View* view = nullptr;
        for (auto* ch : (*ed)->children()) if (ch->getHeight() > 400) view = ch;
        CHECK (view != nullptr);
        if (! view) return;
        auto frames = [&] (int ms)
        {
            for (int t = 0; t < ms; t += 20)
            {
                kf::messages::runDispatchLoopUntil (20);
                kf::audio::Buffer<float> b (2, 512);
                b.clear();
                kf::midi::Buffer m;
                inst->processBlock (b, m);
            }
        };
        frames (600);
        const double cvx = jsfxVariable (*inst, "cvx"), cvy = jsfxVariable (*inst, "cvy"), cvw = jsfxVariable (*inst, "cvw"), cvh = jsfxVariable (*inst, "cvh");
        CHECK (cvw > 100 && cvh > 100);
        if (cvw <= 100) return;
        // The drawing: a wall at the bottom, a bass lift, a dip, a lift at the top (+24 to -36 dB down the canvas).
        auto yFor = [&] (double db) { return std::min (cvy + cvh - 3, cvy + (24.0 - db) / 60.0 * cvh); };
        auto drawn = [] (double f) { return f < 0.05 ? -36 + 40 * f / 0.05 : f < 0.22 ? 4.0 : f < 0.5 ? 4 - 7 * (f - 0.22) / 0.28 : -3 + 8 * (f - 0.5) / 0.5; };
        auto at = [&] (double f) { return kf::draw::Point (inView (*inst, cvx + 1 + f * (cvw - 3)), inView (*inst, yFor (drawn (f)))); };   // in the view's points
        auto ev = [&] (kf::draw::Point p, bool down)
        {
            kf::ui::Mouse e;   // given straight to Kalibre's own view, as JUCE's MouseEvent was to its carrier
            e.position = e.screenPosition = { p.x, p.y };
            e.downPosition = { at (0).x, at (0).y };
            e.mods = down ? kf::ui::Modifiers (kf::ui::Modifiers::leftButton) : kf::ui::Modifiers();
            e.clicks = 1;
            e.movedSinceDown = true;
            e.time = e.downTime = kf::time::msCounterHiRes() / 1000.0;
            return e;
        };
        view->mouseMove (ev (at (0), false));
        frames (60);
        view->mouseDown (ev (at (0), true));
        frames (60);
        for (int i = 1; i <= 80; ++i) { view->mouseDrag (ev (at (i / 80.0), true)); frames (40); }
        view->mouseUp (ev (at (1), false));
        frames (1500);
        // What the fit holds, band by band, against the band's Type slider (slider 11, 15, 19...).
        const auto ft = (unsigned) jsfxVariable (*inst, "FT");
        int fitted = 0, sliders = 0;
        for (int b = 0; b < 12; ++b)
        {
            const double inFit = jsfxMemory (*inst, ft + (unsigned) b);
            const double onSlider = jsfxVariable (*inst, ("slider" + std::to_string (11 + 4 * b)).c_str());
            fitted += inFit > 0.5 ? 1 : 0;
            sliders += onSlider > 0.5 ? 1 : 0;
            if ((inFit > 0.5) != (onSlider > 0.5)) std::printf ("    band %d: the fit's type %g, its slider %g\n", b + 1, inFit, onSlider);
        }
        std::printf ("    eq drawer: %d bands fitted, %d on its sliders\n", fitted, sliders);
        CHECK (fitted >= 3);   // the stroke reached the canvas and became bands (how many depends on the canvas's size)
        CHECK_EQ (sliders, fitted);

    }
}

//==============================================================================
// Audio Gen (decision 0156): a drum machine of sixteen sounds, each an equation.

namespace
{
// The song playing at 120 BPM in 4/4 from its start, as the engine tells every plug-in.
struct PlayingAt120 : kf::audio::PlayHead
{
    std::int64_t samples = 0;
    bool playing = true;
    std::optional<kf::audio::Position> getPosition() const override
    {
        kf::audio::Position i;
        i.bpm = 120.0;
        i.metre = kf::audio::Position::Metre { 4, 4 };
        i.samples = samples;
        i.seconds = (double) samples / 48000.0;
        i.ppq = (double) samples / 24000.0;
        i.playing = playing;
        return i;
    }
};

// Blocks of Audio Gen played, the first with `first`'s MIDI; both sides come back.
struct Played { std::vector<float> l, r; };
Played runGen (DeviceInstance& p, PlayingAt120& head, int blocks, std::function<void (kf::midi::Buffer&)> first = {})
{
    Played out;
    kf::audio::Buffer<float> b (2, 512);
    for (int i = 0; i < blocks; ++i)
    {
        kf::midi::Buffer m;
        if (first && i == 0) first (m);
        b.clear();
        p.processBlock (b, m);
        head.samples += 512;
        out.l.insert (out.l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
        out.r.insert (out.r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512);
    }
    return out;
}

float peakOfSide (const std::vector<float>& v)
{
    float m = 0;
    for (auto x : v) m = std::max (m, std::abs (x));
    return m;
}
} // namespace

TEST ("family devices: Audio Visualizer leaves the sound as it was, with no delay, and its picture moves with it and settles in silence (0250)")
{
    kal::testing::TheLook look;
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("audio-visualizer")));
        CHECK (inst != nullptr);
        if (! inst) return;
        CHECK_EQ (jsfxLoadError (*inst), String());
        PlayingAt120 head;
        inst->setPlayHead (&head);
        inst->prepareToPlay (48000, 512);
        CHECK_EQ (inst->getLatencySamples(), 0);
        auto ed = testing::openedWindow (*inst);
        ed->showOnScreen();
        float worst = 0;
        long at = 0;
        // About as much sound as the window has time to draw: 5 blocks, 53 ms of it, for each 50.
        auto play = [&] (int ms, float level)
        {
            for (int t = 0; t < ms; t += 50)
            {
                for (int blk = 0; blk < 5; ++blk)
                {
                    kf::audio::Buffer<float> b (2, 512);
                    std::vector<float> was;
                    for (int i = 0; i < 512; ++i, ++at)
                    {
                        const float v = level * (float) std::sin (kf::twoPi<double> * 220.0 * (double) at / 48000.0);
                        b.setSample (0, i, v); b.setSample (1, i, v * 0.5f);
                        was.push_back (v);
                    }
                    kf::midi::Buffer m;
                    inst->processBlock (b, m);
                    if (level > 0) for (int i = 0; i < 512; ++i) worst = std::max ({ worst, std::abs (b.getSample (0, i) - was[(size_t) i]), std::abs (b.getSample (1, i) - was[(size_t) i] * 0.5f) });
                    head.samples += 512;
                }
                kf::messages::runDispatchLoopUntil (50);
            }
        };
        play (1500, 0.4f);
        const double loud = jsfxVariable (*inst, "av_lev");
        CHECK (worst < 1e-12f);   // only the 1e-16 ysfx adds to every script's sound, -320 dB
        CHECK_EQ (jsfxVariable (*inst, "VN"), 25.0);
        CHECK_EQ (jsfxVariable (*inst, "kt_host"), 1.0);   // the themes are Kalibre's own
        CHECK (loud > 0.2);
        play (3000, 0.0f);
        std::printf ("    audio visualizer: %.2f with sound, %.3f in silence, %.1f ms a frame\n", loud, jsfxVariable (*inst, "av_lev"), jsfxVariable (*inst, "frame_cost") * 1000.0);
        CHECK (jsfxVariable (*inst, "av_lev") < loud * 0.1);
        // Right arrow: the next one, kept with the song.
        kf::ui::View* view = nullptr;
        for (auto* ch : (*ed)->children()) if (ch->getHeight() > 400) view = ch;
        CHECK (view != nullptr);
        if (! view) return;
        view->grabKeyboardFocus();
        view->keyPressed (kf::ui::Key (kf::ui::Key::right));
        play (300, 0.4f);
        CHECK_EQ (jsfxVariable (*inst, "vis_now"), 1.0);
        CHECK_EQ (jsfxVariable (*inst, "slider1"), 1.0);
        const auto saved = inst->getStateInformation();
        testing::Made again = makeJsfx (jsfxRef (spec ("audio-visualizer")));
        again->prepareToPlay (48000, 512);
        again->setStateInformation (saved.data(), (int) saved.size());
        CHECK_EQ (jsfxVariable (*again, "slider1"), 1.0);
    }
}

TEST ("family devices: Audio Gen loads as an instrument; its pads, notes 36 and 37, play the loop's kick and snare in stereo; still, it is silent; Volume starts at -10 dB (0156)")
{
    testing::Made inst = makeJsfx (jsfxRef (spec ("audio-gen")));
    CHECK (inst != nullptr);
    if (! inst) return;
    CHECK_EQ (jsfxIdOf (*inst), String ("audio-gen"));
    CHECK (jsfxRef (spec ("audio-gen")).isInstrument);
    PlayingAt120 head;
    head.playing = false;
    inst->setPlayHead (&head);
    inst->prepareToPlay (48000, 512);
    CHECK_EQ (jsfxLoadError (*inst), String());
    CHECK_EQ (jsfxVariable (*inst, "slider1"), -10.0);
    CHECK_EQ (jsfxVariable (*inst, "loop_seed"), 1.0);                   // Loop 1, made when it starts
    CHECK (peakOfSide (runGen (*inst, head, 40).l) < 1e-6f);            // nothing asked, nothing heard (it keeps 1e-16 there against denormals)
    for (int note : { 36, 37 })
    {
        auto o = runGen (*inst, head, 60, [note] (kf::midi::Buffer& m) { m.addEvent (kf::midi::Message::noteOn (10, note, (std::uint8_t) 120), 0); });
        const float l = peakOfSide (o.l), r = peakOfSide (o.r);
        std::printf ("    audio gen: pad %d peaks %.3f left, %.3f right\n", note, l, r);
        CHECK (l > 0.02f && r > 0.02f);
        CHECK (l < 1.0f && r < 1.0f);                                    // nothing clips (the snare's skin and wires peak about 0.64)
        runGen (*inst, head, 200);                                       // rings out
    }
}

TEST ("family devices: Audio Gen's Loop with Project plays the loop in time with the song while it plays, and not when it stops (0156)")
{
    testing::Made inst = makeJsfx (jsfxRef (spec ("audio-gen")));
    CHECK (inst != nullptr);
    if (! inst) return;
    PlayingAt120 head;
    inst->setPlayHead (&head);
    inst->prepareToPlay (48000, 512);
    // Off: the song plays, Audio Gen doesn't.
    CHECK (peakOfSide (runGen (*inst, head, 100).l) < 1e-6f);
    // On (its third slider), from the bar's start: the kick lands on the beat.
    for (auto* p : inst->getParameters()) if (p->getName (64) == "Loop with Project") p->setValueNotifyingHost (1.0f);
    head.samples = 0;
    auto o = runGen (*inst, head, 563);                                 // three bars at 120 BPM: 6 s
    CHECK_EQ (jsfxVariable (*inst, "slider3"), 1.0);
    int first = -1;
    for (size_t i = 0; i < o.l.size() && first < 0; ++i) if (std::abs (o.l[i]) > 0.001f) first = (int) i;
    std::printf ("    audio gen: with the song, first heard at sample %d, peak %.3f\n", first, peakOfSide (o.l));
    CHECK (first >= 0 && first < 48);                                   // within a millisecond of the bar
    CHECK (peakOfSide (o.l) > 0.05f);
    // The third bar is the second again (the first starts from silence; the second has the first's tails).
    double diff = 0, sum = 0;
    for (int i = 96000; i < 192000; ++i) { diff += std::abs (o.l[(size_t) i] - o.l[(size_t) i + 96000]); sum += std::abs (o.l[(size_t) i]); }
    std::printf ("    audio gen: bar 3 against bar 2: %.4f of its level\n", diff / std::max (1e-9, sum));
    CHECK (diff < sum * 0.05);
    // Stopped: it stops, after what rings.
    head.playing = false;
    runGen (*inst, head, 400);
    CHECK (peakOfSide (runGen (*inst, head, 40).l) < 0.0005f);
}

TEST ("family devices: Audio Gen's G in its window makes a new loop, and the song keeps it: opened again, its pads play the same sounds (0156)")
{
    kal::testing::TheLook look;
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("audio-gen")));
        CHECK (inst != nullptr);
        if (! inst) return;
        PlayingAt120 head;
        head.playing = false;
        inst->setPlayHead (&head);
        inst->prepareToPlay (48000, 512);
        auto ed = testing::openedWindow (*inst);   // on the screen in a window of Kalibre's own (0199 layer 7, piece 8)
        ed->showOnScreen();
        kf::ui::View* view = nullptr;
        for (auto* ch : (*ed)->children()) if (ch->getHeight() > 400) view = ch;
        CHECK (view != nullptr);
        if (! view) return;
        auto frames = [&] (int ms)
        {
            for (int t = 0; t < ms; t += 20)
            {
                kf::messages::runDispatchLoopUntil (20);
                runGen (*inst, head, 1);
            }
        };
        frames (600);
        view->grabKeyboardFocus();
        view->keyPressed (kf::ui::Key ('g', {}, U'g'));
        frames (600);
        const double seed = jsfxVariable (*inst, "loop_seed");
        std::printf ("    audio gen: G made loop %.0f\n", seed);
        CHECK (seed != 1.0);
        const auto saved = inst->getStateInformation();


        testing::Made again = makeJsfx (jsfxRef (spec ("audio-gen")));
        CHECK (again != nullptr);
        if (! again) return;
        PlayingAt120 head2;
        head2.playing = false;
        again->setPlayHead (&head2);
        again->prepareToPlay (48000, 512);
        again->setStateInformation (saved.data(), (int) saved.size());
        CHECK_EQ (jsfxVariable (*again, "loop_seed"), seed);
        // What it keeps, heard: every pad from both, the same notes in the same order
        // (its numbers go through 32 bits, as a JSFX's do in REAPER, and are tidied when read).
        for (int note = 36; note < 52; ++note)
        {
            auto hit = [note] (kf::midi::Buffer& m) { m.addEvent (kf::midi::Message::noteOn (10, note, (std::uint8_t) 100), 0); };
            auto a = runGen (*inst, head, 60, hit), b = runGen (*again, head2, 60, hit);
            const float top = peakOfSide (a.l);
            double d = 0;
            for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, (double) std::abs (a.l[i] - b.l[i]));
            if (d > 0.001 * top) std::printf ("    audio gen: pad %d differs by %.6f of %.3f\n", note, d, top);
            CHECK (d <= 0.001 * top);
            runGen (*inst, head, 400);
            runGen (*again, head2, 400);
        }
    }
}

TEST ("family devices: Audio Gen listens to a drum loop dropped on its window: its tempo, and a sound on each beat (0156)")
{
    // Two bars at 120 BPM: a kick on every beat, a sine falling from 250 to 50 Hz.
    const auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-audio-gen").getChildFile ("Kicks 120.wav");
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    {
        kf::audio::Buffer<float> b (1, 192000);
        b.clear();
        for (int beat = 0; beat < 8; ++beat)
        {
            double ph = 0;
            for (int i = 0; i < 18000; ++i)
            {
                const double t = i / 48000.0;
                ph += 2 * kf::pi<double> * 50 * (1 + 4 * std::exp (-t / 0.03)) / 48000.0;
                b.setSample (0, beat * 24000 + i, (float) (0.8 * std::exp (-t / 0.12) * std::sin (ph)));
            }
        }
        writeWav (f, b, 48000, 24);
    }
    kal::testing::TheLook look;
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("audio-gen")));
        CHECK (inst != nullptr);
        if (! inst) return;
        PlayingAt120 head;
        head.playing = false;
        inst->setPlayHead (&head);
        inst->prepareToPlay (48000, 512);
        auto ed = testing::openedWindow (*inst);   // on the screen in a window of Kalibre's own (0199 layer 7, piece 8)
        ed->showOnScreen();
        auto* target = testing::findIn<kf::ui::DropTarget> (**ed);   // Kalibre's own drop (JUCE's DragAndDropTarget before)
        kf::ui::View* view = nullptr;
        for (auto* ch : (*ed)->children()) if (ch->getHeight() > 400) view = ch;
        CHECK (target != nullptr && view != nullptr);
        if (! target || ! view) return;
        auto frames = [&] (std::function<bool()> done, int ms)
        {
            const auto until = kf::time::msCounter() + (std::uint32_t) ms;
            while (! done() && kf::time::msCounter() < until)
            {
                kf::messages::runDispatchLoopUntil (20);
                runGen (*inst, head, 1);
            }
        };
        frames ([] { return false; }, 600);
        const auto vb = view->bounds();
        const kf::ui::DragItem d { kf::String (("file:" + f.getFullPathName()).toStdString()), nullptr, { (float) (int) (vb.x + vb.w / 2), (float) (int) (vb.y + vb.h / 2) } };
        CHECK (target->interestedInDrag (d));
        target->dropped (d);
        frames ([&] { return jsfxVariable (*inst, "heard_bpm") > 0; }, 60000);
        frames ([] { return false; }, 300);
        const double bpm = jsfxVariable (*inst, "heard_bpm");
        // Lane 1's pattern: a hit on every fourth step, beats 1 to 4.
        const auto pat = (unsigned) jsfxVariable (*inst, "PAT");
        int beats = 0, others = 0;
        for (int s = 0; s < 16; ++s)
            if (jsfxMemory (*inst, pat + (unsigned) s) > 0.2) ++(s % 4 == 0 ? beats : others);
        std::printf ("    audio gen: heard %.2f BPM; lane 1 on %d beats, %d other steps\n", bpm, beats, others);
        CHECK (std::abs (bpm - 120.0) < 0.5);
        CHECK_EQ (beats, 4);
        CHECK_EQ (others, 0);

    }
}

TEST ("themes: the family's Lua tools follow the theme, ImGui's (Midi Catalogue) and gfx's (Orchestration Helper): dark in Kalibre's first, light in a light one")
{
    for (const char* id : { "midi-catalogue", "orchestration-helper" })
    {
        auto look = [&] (int palette)
        {
            theme::usePalette (palette);
            PluginManager plugins;
            Engine engine (plugins);
            Controller c (engine);
            c.project = Project();
            const Id t = edit::addTrack (c.project, TrackKind::Track, "Tool");
            PluginRef ref;
            for (auto& s : luaTools()) if (String (s.id) == id) ref = luaToolRef (s);
            const Id dev = edit::addDevice (c.project, t, ref, DeviceRole::MidiFx);
            c.refresh();
            auto* inst = engine.deviceInstance (dev);
            double mean = -1;
            if (! inst) return mean;
            auto e = testing::openedWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
            if (! *e) return mean;
            e->setSize (900, 600);
            // A gfx tool draws only on screen (as the UAT found): the window shown for the test.
            e->showOnScreen();
            for (int k = 0; k < 10; ++k) kf::messages::runDispatchLoopUntil (50);
            const auto im = e->snapshot();
            mean = 0;
            int n = 0;
            for (int y = 0; y < im.getHeight(); y += 3)
                for (int x = 0; x < im.getWidth(); x += 3, ++n) mean += kf::draw::Colour (im.pixel (x, y)).getPerceivedBrightness();
            mean /= std::max (1, n);
            auto folder = environment ("KALIBRE_TEST_PICTURES");
            if (folder.isEmpty()) folder = environment ("KALIBRE_OWN_PICTURES");   // CI keeps them
            if (folder.isNotEmpty())
            {
                const auto f = kf::File (folder).getChildFile (String (id) + "-" + String (theme::palettes()[(size_t) palette].name).replaceCharacter (' ', '-') + ".png");
                f.deleteFile();
                im.writePng (kf::File (f.getFullPathName().toStdString()));
            }
            return mean;
        };
        // The first, the light ones, and those added later (0243).
        for (int i = 0; i < (int) theme::palettes().size(); ++i)
        {
            const auto& p = theme::palettes()[(size_t) i];
            if (i != 0 && ! p.light && i < 11) continue;
            const double mean = look (i);
            std::printf ("    %s: %s %.2f\n", id, p.name, mean);
            if (p.light) CHECK (mean > 0.6);
            else CHECK (mean >= 0 && mean < p.ground.getPerceivedBrightness() + 0.2);   // some dark ones are lighter than others (0243)
        }
        theme::usePalette (0);
    }
}

namespace
{
// How many lines lie across a chosen button: 14 pixels or more of one colour, one to four high,
// the chosen button's own colour above and below them all the way along (0205). Words are
// never so long without a gap, and a chosen card's thin frame over the curve in it isn't a
// button's colour (Build 940, where the pictures are crisper than the Mac's).
int linesAcross (const kf::draw::Image& im, kf::draw::Colour chosen)
{
    const auto is = [&] (int x, int y)
    {
        const kf::draw::Colour c (im.pixel (x, y));
        return std::abs ((int) c.getRed() - (int) chosen.getRed()) <= 12 && std::abs ((int) c.getGreen() - (int) chosen.getGreen()) <= 12
            && std::abs ((int) c.getBlue() - (int) chosen.getBlue()) <= 12;
    };
    int found = 0;
    for (int y = 3; y + 5 < im.getHeight(); ++y)
        for (int x = 0; x < im.getWidth(); ++x)
        {
            int run = 0;
            while (x + run < im.getWidth() && ! is (x + run, y) && is (x + run, y - 1) && is (x + run, y - 2) && is (x + run, y - 3)
                   && (is (x + run, y + 1) || is (x + run, y + 2) || is (x + run, y + 3) || is (x + run, y + 4))) ++run;
            if (run >= 14) ++found;
            x += run;
        }
    return found;
}
int pixelsOf (const kf::draw::Image& im, kf::draw::Colour c)
{
    int n = 0;
    for (int y = 0; y < im.getHeight(); ++y) for (int x = 0; x < im.getWidth(); ++x) n += (im.pixel (x, y) & 0xffffffu) == (c.getARGB() & 0xffffffu);
    return n;
}
void keepPicture (const kf::draw::Image& im, const String& name)
{
    const auto folder = environment ("KALIBRE_TEST_PICTURES");
    if (folder.isEmpty()) return;
    const auto f = kf::File (folder).getChildFile (name.replaceCharacter (' ', '-') + ".png");
    f.deleteFile();
    im.writePng (f);
}
} // namespace

TEST ("themes (0205): what's chosen in the family's scripts is plainly the theme's accent colour in every theme, light ones too, and its word reads on it")
{
    const auto& house = theme::palettes().front();
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        const auto on = theme::deviceColour (house.accent), off = theme::deviceColour (house.control), ink = theme::deviceColour (house.ink);
        const int most = std::max ({ (int) on.getRed(), (int) on.getGreen(), (int) on.getBlue() }), least = std::min ({ (int) on.getRed(), (int) on.getGreen(), (int) on.getBlue() });
        const float dh = std::abs (on.getHue() - theme::accent.getHue());
        std::printf ("    %s: chosen %06x, not %06x, word %.1f:1\n", theme::palettes()[(size_t) i].name, on.getARGB() & 0xffffffu, off.getARGB() & 0xffffffu, theme::contrast (ink, on));
        CHECK (std::min (dh, 1.0f - dh) < 0.04f);         // the accent's hue
        if (theme::palettes()[(size_t) i].light) CHECK (most - least >= 90);   // a colour, not a near-black
        else                                                                   // the accent itself
            CHECK ((std::abs ((int) on.getRed() - (int) theme::accent.getRed()) <= 2 && std::abs ((int) on.getGreen() - (int) theme::accent.getGreen()) <= 2
                    && std::abs ((int) on.getBlue() - (int) theme::accent.getBlue()) <= 2));
        CHECK (theme::contrast (ink, on) >= 4.5);
    }
    theme::usePalette (0);
}

namespace { void tellThemeChanged (kf::ui::View& v) { v.themeChanged(); for (auto* kid : v.children()) tellThemeChanged (*kid); } }

TEST ("themes (0205): a device in a window of its own is told of a new theme too, and drawn again in it")
{
    kal::testing::TheLook look;
    struct Told : kf::ui::View { int times = 0; void themeChanged() override { ++times; } } told;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld main (c);
        main.setSize (1000, 700);
        testing::Made ivi = makeInstantVirtualInstrument();
        ivi->prepareToPlay (48000, 512);
        PluginWindow w ("Instant Virtual Instrument", editors::open (*ivi), {});
        CHECK (w.panel() != nullptr);
        if (w.panel() != nullptr)
        {
            w.panel()->add (told);
            main->setTheme (4);
            CHECK_EQ (told.times, 1);
            w.panel()->remove (told);
        }
        w.empty();
        main->setTheme (0);
    }
}

TEST ("themes (0205): a script's sliders over its window change their names' colour with the theme while they're open")
{
    kal::testing::TheLook look;
    int light = 0;
    for (int i = 0; i < (int) theme::palettes().size(); ++i) if (theme::palettes()[(size_t) i].light) light = i;
    const JsfxSpec* drawer = nullptr;
    for (auto& s : jsfxDevices()) if (String (s.id) == "audio-drawer") drawer = &s;
    CHECK (drawer != nullptr);
    if (! drawer) return;
    // The strip along the top, the same whether it was opened in the theme or the theme chosen after.
    const auto picture = [&] (bool chosenAfter)
    {
        theme::usePalette (chosenAfter ? 0 : light);
        testing::Made inst = makeJsfx (jsfxRef (*drawer));
        inst->prepareToPlay (48000, 512);
        auto e = testing::openedWindow (*inst);
        if (! *e) return kf::draw::Image();
        for (int k = 0; k < 6; ++k) kf::messages::runDispatchLoopUntil (50);
        theme::usePalette (light);
        tellThemeChanged (**e);   // as the main window tells every view
        for (int k = 0; k < 6; ++k) kf::messages::runDispatchLoopUntil (50);
        return e->snapshot();
    };
    const auto a = picture (false), b = picture (true);
    theme::usePalette (0);
    CHECK ((a.isValid() && b.isValid()));
    if (! a.isValid() || ! b.isValid()) return;
    keepPicture (a, "sliders-opened-in-it");
    keepPicture (b, "sliders-chosen-after");
    int differ = 0;
    for (int y = 0; y < std::min (100, a.getHeight()); ++y) for (int x = 0; x < a.getWidth() / 4; ++x) differ += a.pixel (x, y) != b.pixel (x, y);
    std::printf ("    %d pixels of the names' side differ\n", differ);
    CHECK_EQ (differ, 0);
}

TEST ("devices (0205): no line under a chosen button, in Instant Virtual Instrument or the family's own scripts: its colour says it's chosen")
{
    kal::testing::TheLook held;
    int withOneChosen = 0;
    auto accent = theme::accent;
    const auto look = [&] (testing::Made inst, const String& id, bool themed)
    {
        if (inst == nullptr) { CHECK (inst != nullptr); return; }
        inst->prepareToPlay (48000, 512);
        auto e = testing::openedWindow (*inst);
        if (! *e) return;
        (*e)->setOpaque (true);
        e->showOnScreen();   // a gfx tool draws only on screen
        kf::draw::Image im;
        for (int k = 0; k < 12; ++k) kf::messages::runDispatchLoopUntil (50);
        im = e->snapshot();
        const auto on = themed ? accent : theme::accent;
        const int yellow = pixelsOf (im, on), lines = linesAcross (im, on);
        withOneChosen += yellow > 200;
        std::printf ("    %s: %d pixels of the accent, %d lines\n", id.toRawUTF8(), yellow, lines);
        keepPicture (im, "device-" + id + "-" + String (theme::palettes()[(size_t) theme::currentPalette()].name));
        if (lines != 0) std::printf ("  a line under a chosen button in %s\n", id.toRawUTF8());
        CHECK_EQ (lines, 0);
    };
    for (int palette = 0; palette < (int) theme::palettes().size(); ++palette)   // a dark theme, the light ones, and those added later (0243)
    {
        if (palette != 0 && palette < 11 && ! theme::palettes()[(size_t) palette].light) continue;
        theme::usePalette (palette);
        accent = theme::deviceColour (theme::palettes().front().accent);
        look (makeInstantVirtualInstrument(), "instant-virtual-instrument", false);
        for (auto& s : jsfxDevices()) look (makeJsfx (jsfxRef (s)), String (s.id), true);
        for (auto& s : luaTools()) look (makeLuaTool (luaToolRef (s)), String (s.id), true);
    }
    theme::usePalette (0);
    CHECK (withOneChosen >= 12);   // it looked at some
}

TEST ("themes (0205): Instant Virtual Instrument and ScaleView follow the theme: its ground, its words and its accent in every one, and they change with it while open")
{
    kal::testing::TheLook held;
    testing::Made ivi = makeInstantVirtualInstrument(), scale = makeScaleView();
    ivi->prepareToPlay (48000, 512);
    scale->prepareToPlay (48000, 512);
    auto iviWindow = testing::openedWindow (*ivi), scaleWindow = testing::openedWindow (*scale);
    CHECK ((*iviWindow && *scaleWindow));
    if (! *iviWindow || ! *scaleWindow) return;
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        kf::messages::runDispatchLoopUntil (60);
        const String name (theme::palettes()[(size_t) i].name);
        const auto a = iviWindow->snapshot(), b = scaleWindow->snapshot();
        keepPicture (a, "ivi-" + name);
        keepPicture (b, "scaleview-" + name);
        const int iviGround = pixelsOf (a, theme::ground), iviControl = pixelsOf (a, theme::control), iviAccent = pixelsOf (a, theme::accent);
        const int scaleGround = pixelsOf (b, theme::ground), scaleUnlit = pixelsOf (b, theme::rule);
        std::printf ("    %s: ground %d, buttons %d, chosen %d; ScaleView ground %d, circles %d\n", name.toRawUTF8(), iviGround, iviControl, iviAccent, scaleGround, scaleUnlit);
        CHECK (iviGround > a.getWidth() * a.getHeight() / 5);
        CHECK (iviControl > 500);
        CHECK (iviAccent > 100);
        CHECK (scaleGround > b.getWidth() * b.getHeight() / 4);
        CHECK (scaleUnlit > 200);
    }
    theme::usePalette (0);
}

TEST ("devices (0205): every change Kalibre makes to its copies of the family's scripts is there, and written down for the next update to make again")
{
    // Engines/engines.json's "edits": what each was and what it is now (tools/update_engines.py makes them).
    // None is needed since 0210, as the scripts have those changes of their own; any made again is held to this.
    const kf::File root (String (KALIBRE_SOURCE_DIR));
    const auto all = nlohmann::json::parse (root.getChildFile ("Engines/engines.json").loadFileAsString().toStdString());
    int checked = 0;
    for (const auto& engine : all.at ("engines"))
    {
        if (! engine.contains ("edits")) continue;
        for (const auto& [path, edits] : engine.at ("edits").items())
        {
            // Windows' git gives the scripts CR LF.
            const auto now = root.getChildFile (String (path)).loadFileAsString().replace ("\r\n", "\n").toStdString();
            for (const auto& e : edits)
            {
                ++checked;
                const bool made = now.find (e.at ("now").get<std::string>()) != std::string::npos
                               && now.find (e.at ("was").get<std::string>()) == std::string::npos;
                if (! made) std::printf ("  not made: %s\n", path.c_str());
                CHECK (made);
            }
        }
    }
    std::printf ("  %d changes of Kalibre's own\n", checked);
}

// ---- Starting Blocks 2.10 and Starting Blocks Notation 1.7 (0068, amended 30 December) ----

namespace
{
const std::vector<std::pair<const char*, String>> startingBlocks { { "starting-blocks", "StartingBlocks" }, { "starting-blocks-notation", "StartingBlocksNotation" } };
testing::Made toolNamed (const char* id)
{
    for (auto& s : luaTools()) if (String (s.id) == id) return testing::Made (makeLuaTool (luaToolRef (s)));
    return {};
}
String extOf (DeviceInstance& p, const String& section, const char* key) { return luaToolRun (p, "return reaper.GetExtState ('" + section + "', '" + key + "')"); }
void setExtOf (DeviceInstance& p, const String& section, const char* key, const String& value) { luaToolRun (p, "reaper.SetExtState ('" + section + "', '" + key + "', '" + value + "', true)"); }
// Saved with the song, and opened with it again.
testing::Made reopened (DeviceInstance& p, const char* id)
{
    const auto state = p.getStateInformation();
    auto again = toolNamed (id);
    again->setStateInformation (state.data(), (int) state.size());
    return again;
}
// Its block, auditioned: every note's pitch and the sample it starts and stops at.
struct Heard { std::string pitches, all; int left = 0; };
Heard auditioned (DeviceInstance& p, int seconds = 12)
{
    static StoppedAt120 head;
    Heard h;
    p.prepareToPlay (48000, 512);
    p.setPlayHead (&head);
    luaToolRun (p, "host.audition (true)");
    kf::audio::Buffer<float> b (2, 512);
    std::map<int, int> down;
    for (int i = 0; i < seconds * 48000 / 512; ++i)
    {
        kf::midi::Buffer m;
        p.processBlock (b, m);
        for (const auto md : m)
        {
            const kf::midi::Message msg (md.data, md.numBytes, md.samplePosition);
            const int pitch = msg.getNoteNumber(), at = i * 512 + md.samplePosition;
            if (msg.isNoteOn()) { ++down[pitch]; h.pitches += std::to_string (pitch) + " "; h.all += "+" + std::to_string (pitch) + "@" + std::to_string (at) + " "; }
            else if (msg.isNoteOff()) { --down[pitch]; h.all += "-" + std::to_string (pitch) + "@" + std::to_string (at) + " "; }
        }
    }
    for (auto& [pitch, n] : down) h.left += std::abs (n);
    p.setPlayHead (nullptr);
    return h;
}
} // namespace

TEST ("starting blocks: a song saved with 2.7, or the Notation's 1.4, opens with its settings and plays the same notes")
{
    for (auto& [id, section] : startingBlocks)
    {
        // Kept from those versions themselves: a dotted arpeggio in D flat Dorian, larger text, a theme, the light page.
        const auto kept = refs::folder().getChildFile ("family/" + String (id) + "-before-shared-window.state");
        const auto notes = refs::folder().getChildFile ("family/" + String (id) + "-before-shared-window.txt");
        std::string bytes;
        CHECK (kept.loadFileAsData (bytes));
        auto inst = toolNamed (id);
        inst->setStateInformation (bytes.data(), (int) bytes.size());
        CHECK_EQ (luaToolError (*inst), String());
        const auto was = notes.loadFileAsString().replace ("\r\n", "\n").toStdString();
        const auto now = auditioned (*inst);
        CHECK (now.pitches.size() > 20);
        CHECK_EQ (now.left, 0);
        // The same notes on and off in the same order, each within a sample or two (systems round apart).
        std::istringstream a (now.all), b (was);
        int events = 0;
        for (std::string x, y;; ++events)
        {
            const bool one = (bool) (a >> x), other = (bool) (b >> y);
            CHECK_EQ (one, other);
            if (! one || ! other) break;
            CHECK_EQ (x.substr (0, x.find ('@')), y.substr (0, y.find ('@')));
            CHECK (std::abs (std::stoi (x.substr (x.find ('@') + 1)) - std::stoi (y.substr (y.find ('@') + 1))) <= 2);
        }
        CHECK_EQ (events, 56);
        // Every setting it wrote is written again as it was (new ones may join them).
        const auto then = kf::ValueTree::readFromData (bytes.data(), bytes.size()).getChildWithName ("ext");
        int asked = 0;
        for (const auto& item : then)
        {
            const auto key = item.getProperty ("key").toString();
            if (! key.startsWith (section + "/")) continue;
            const auto value = extOf (*inst, section, key.fromFirstOccurrenceOf ("/", false, false).toRawUTF8()).toStdString();
            std::string part;
            for (const char c : item.getProperty ("value").toString().toStdString() + ";")
            {
                if (c != ';') { part += c; continue; }
                ++asked;
                if ((";" + value + ";").find (";" + part + ";") == std::string::npos) check::fail (__FILE__, __LINE__, std::string (id) + " lost " + part + ": " + value);
                part.clear();
            }
        }
        CHECK (asked > 22);
    }
}

TEST ("starting blocks: Random keeps its order, and a length in bars is kept, when the song is saved and opened again")
{
    for (auto& [id, section] : startingBlocks)
    {
        auto first = toolNamed (id);
        setExtOf (*first, section, "state", "cat=Arpeggio;pattern=5;octaves=2;rate=4;lengthMode=Bars;bars=2;gate=80");
        auto made = reopened (*first, id);
        const auto was = auditioned (*made);
        CHECK (was.pitches.size() > 20);
        CHECK_EQ (std::count (was.pitches.begin(), was.pitches.end(), ' '), std::ptrdiff_t (16));   // two bars of 1/8
        auto again = reopened (*made, id);
        CHECK_EQ (auditioned (*again).all, was.all);
        // Another setting changed: shorter notes, in the same order.
        setExtOf (*again, section, "state", extOf (*again, section, "state").replace ("gate=80", "gate=40"));
        const auto shorter = auditioned (*reopened (*again, id));
        CHECK_EQ (shorter.pitches, was.pitches);
        CHECK (shorter.all != was.all);
        CHECK_EQ (luaToolError (*again), String());
    }
}

TEST ("starting blocks: with its window open, a bar is as long as the song's where the playhead is")
{
    struct Head : kf::audio::PlayHead
    {
        int beats = 4;
        std::optional<kf::audio::Position> getPosition() const override
        {
            kf::audio::Position i;
            i.bpm = 120.0; i.ppq = 0.0; i.playing = false;
            i.metre = kf::audio::Position::Metre { beats, 4 };
            return i;
        }
    } head;
    for (auto& [id, section] : startingBlocks)
    {
        auto inst = toolNamed (id);
        CHECK_EQ (luaToolRun (*inst, "local was = host.setBlock host.setBlock = function (n, b) handed = b return was (n, b) end return 'ok'"), String ("ok"));
        inst->prepareToPlay (48000, 512);
        inst->setPlayHead (&head);
        auto e = testing::openedWindow (*inst);
        e->showOnScreen();   // a script draws, and looks at the song, only while it's seen
        for (const int beats : { 3, 5, 4 })
        {
            head.beats = beats;
            kf::audio::Buffer<float> b (2, 512);
            kf::midi::Buffer m;
            inst->processBlock (b, m);
            const auto handed = [&] { return luaToolRun (*inst, "return handed").getDoubleValue(); };
            testing::waitUntil ([&] { return handed() == beats; });
            CHECK_EQ (handed(), (double) beats);
        }
        CHECK_EQ (luaToolError (*inst), String());
        inst->setPlayHead (nullptr);
    }
}

TEST ("starting blocks: Kalibre's sb_place.lua has everything the window asks of it, and says when a block couldn't go into the song or a file")
{
    for (auto& [id, section] : startingBlocks)
    {
        auto inst = toolNamed (id);
        const String place = "local P = dofile ('<embedded>/tools/" + String (id) + "/sb_place.lua') ";
        // What the plug-in only has (dragging out) is asked for first, and Insert at Cursor shown without it.
        int asked = 0;
        for (const auto& f : embedded::files())
        {
            const std::string name (f.name), folder = std::string ("tools/") + id + "/";
            if (name.compare (0, folder.size(), folder) != 0) continue;
            const std::string script (f.data, f.size);
            const std::regex call ("\\bPlace\\.(\\w+)");
            for (std::sregex_iterator i (script.begin(), script.end(), call), end; i != end; ++i)
            {
                const auto what = (*i)[1].str();
                if (what == "dragOut") continue;
                ++asked;
                if (luaToolRun (*inst, place + "return type (P." + what + ")") == "nil") check::fail (__FILE__, __LINE__, "sb_place.lua has no " + what);
            }
        }
        CHECK (asked > 15);

        // Not on a track that takes clips (here, on none): told as it is, not as "No track is selected."
        const String block = "local block = { name = 'Lift', beats = 4, notes = { { start = 0, len = 1, pitch = 60, vel = 100 } } } ";
        CHECK_EQ (luaToolRun (*inst, place + block + "return P.INSERT_FAILED ~= nil and P.insert (block) == P.INSERT_FAILED"), String ("true"));

        // A full disk says so only when the file is written or closed: told, and no half a file left.
        const auto dir = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-starting-blocks");
        dir.deleteRecursively();
        const String full = place + block + "P.setMidi (dofile ('<embedded>/tools/" + id + "/sb_midi.lua')) "
                            "host.exportDir = function() return [[" + dir.getFullPathName() + "]] end host.reveal = function() end "
                            "local open = io.open "
                            "if WHEN ~= 'never' then io.open = function (path, mode) local f = open (path, mode) if not f or mode ~= 'wb' then return f end "
                            "return { write = function (_, s) f:write (s:sub (1, 10)) if WHEN ~= 'write' then return f end end, "
                            "close = function() f:close() if WHEN ~= 'close' then return true end end } end end "
                            "local r = P.export (block) io.open = open "
                            "return r == P.OK and 'saved' or r == P.WRITE_FAILED and 'failed' or tostring (r)";
        for (const char* when : { "write", "close", "never" })
        {
            CHECK_EQ (luaToolRun (*inst, "WHEN = '" + String (when) + "' " + full), String (String (when) == "never" ? "saved" : "failed"));
            CHECK_EQ (dir.findChildFiles (kf::File::findFiles, false).size(), String (when) == "never" ? 1 : 0);
        }
        dir.deleteRecursively();
    }
}

// Midi Evolver 1.4 (0066), carried from its own repository.
namespace
{
// Midi Evolver played `blocks` blocks of 512, keys pressed or let go in the first. Every
// channel and pitch still sounding is kept in `sounding`.
void evolve (DeviceInstance& p, int blocks, const std::vector<kf::midi::Message>& first, std::map<std::pair<int, int>, int>* sounding = nullptr)
{
    static StoppedAt120 head;
    p.setPlayHead (&head);
    kf::audio::Buffer<float> b (2, 512);
    for (int i = 0; i < blocks; ++i)
    {
        kf::midi::Buffer m;
        if (i == 0) for (const auto& k : first) m.addEvent (k, 0);
        b.clear();
        p.processBlock (b, m);
        head.samples += 512;
        if (sounding == nullptr) continue;
        for (const auto md : m)
        {
            const kf::midi::Message msg (md.data, md.numBytes, md.samplePosition);
            if (msg.isNoteOn()) (*sounding)[{ msg.getChannel(), msg.getNoteNumber() }] = 1;
            if (msg.isNoteOff()) sounding->erase ({ msg.getChannel(), msg.getNoteNumber() });
        }
    }
}
std::vector<kf::midi::Message> chord (bool down, int channel = 1)
{
    std::vector<kf::midi::Message> m;
    for (int k : { 48, 52, 55 }) m.push_back (down ? kf::midi::Message::noteOn (channel, k, (std::uint8_t) 100) : kf::midi::Message::noteOff (channel, k));
    return m;
}
kf::audio::Parameter* named (DeviceInstance& p, const char* name)
{
    for (auto* q : p.getParameters()) if (q->getName (64) == name) return q;
    return nullptr;
}
double inUnits (DeviceInstance& p, const char* name)
{
    double v = -1000, lo = 0, hi = 0;
    if (auto* q = named (p, name)) jsfxSliderValue (*q, v, lo, hi);
    return v;
}
kf::ValueTree stateTree (DeviceInstance& p)
{
    const auto s = p.getStateInformation();
    return kf::ValueTree::readFromData (s.data(), s.size());
}
} // namespace

TEST ("family devices: a song saved with Midi Evolver 1.3 opens in 1.4 with its settings, its automation and its take")
{
    // Kept from 1.3 itself (559839b): five settings moved, and a chord held for about four seconds.
    const auto kept = refs::folder().getChildFile ("family/midi-evolver-1.3.state");
    std::string bytes;
    CHECK (kept.loadFileAsData (bytes));
    const auto was = kf::ValueTree::readFromData (bytes.data(), bytes.size());
    CHECK (was.hasType ("jsfx"));

    testing::Made inst = makeJsfx (jsfxRef (spec ("midi-evolver")));
    CHECK (inst != nullptr);
    if (! inst) return;
    CHECK_EQ (jsfxLoadError (*inst), String());
    // What 1.3 had no word for is changed first, to see the song put it back to New Track.
    if (auto* on = named (*inst, "Insert On")) setJsfxSlider (*on, 1);
    inst->setStateInformation (bytes.data(), (int) bytes.size());
    CHECK_EQ (inUnits (*inst, "Shape"), 1.0);
    CHECK_EQ (inUnits (*inst, "Pace (bars)"), 2.0);
    CHECK_EQ (inUnits (*inst, "Variation"), 1.0);
    CHECK_EQ (inUnits (*inst, "Variation Number"), 1234.0);
    CHECK_EQ (inUnits (*inst, "Place Take"), 1.0);
    CHECK_EQ (inUnits (*inst, "Insert On"), 0.0);
    // Automation finds a setting by its place: 1.3's 33 are where they were, the new one after them.
    CHECK_EQ (inst->getParameters().size(), (size_t) 34);
    if (inst->getParameters().size() != 34) return;
    CHECK_EQ (inst->getParameters()[0]->getName (64), String ("Shape"));
    CHECK_EQ (inst->getParameters()[32]->getName (64), String ("Place Take"));
    CHECK_EQ (inst->getParameters()[33]->getName (64), String ("Insert On"));
    // The take, byte for byte, saved again.
    CHECK (jsfxVariable (*inst, "rec_n") > 20);
    CHECK_EQ (jsfxVariable (*inst, "take_ready"), 1.0);
    const auto now = stateTree (*inst);
    CHECK_EQ (now.getProperty ("data").toString(), was.getProperty ("data").toString());
    // And it plays.
    inst->prepareToPlay (48000, 512);
    std::map<std::pair<int, int>, int> sounding;
    evolve (*inst, 100, chord (true), &sounding);
    CHECK (! sounding.empty());
}

TEST ("family devices: Midi Evolver leaves no note sounding when MIDI In changes while a chord is held")
{
    testing::Made inst = makeJsfx (jsfxRef (spec ("midi-evolver")));
    inst->prepareToPlay (48000, 512);
    std::map<std::pair<int, int>, int> sounding;
    evolve (*inst, 300, chord (true), &sounding);
    CHECK (! sounding.empty());
    setJsfxSlider (*named (*inst, "MIDI In"), 5);   // another channel than the keys'
    evolve (*inst, 50, {}, &sounding);
    evolve (*inst, 600, chord (false), &sounding);
    CHECK_EQ (sounding.size(), (size_t) 0);
    CHECK_EQ (jsfxVariable (*inst, "holding"), 0.0);
}

TEST ("family devices: Midi Evolver's Undo brings back the longest take whole, after another hold")
{
    testing::Made inst = makeJsfx (jsfxRef (spec ("midi-evolver")));
    inst->prepareToPlay (48000, 512);
    // A take as long as one can be (100,000 messages): its copy for Undo ends where 1.4's memory does.
    constexpr int most = 100000;
    auto tree = stateTree (*inst);
    std::string blob;
    kf::base64::fromBase64 (tree.getProperty ("data").toString(), blob);
    std::vector<float> values (blob.size() / sizeof (float));
    std::memcpy (values.data(), blob.data(), values.size() * sizeof (float));
    CHECK_EQ (values.size(), (size_t) 14);   // @serialize's, no take yet
    if (values.size() != 14) return;
    values[4] = (float) most;      // rec_n
    values[5] = 5000;              // take_len
    values[11] = 1;                // take_ready
    values[12] = 1;                // take_kind: a hold
    values[13] = most / 2;         // rec_notes
    for (int i = 0; i < most; ++i)
        for (float v : { (float) i / 20, i % 2 == 0 ? 144.0f : 128.0f, (float) (i / 2 % 128), (float) (1 + i % 100) }) values.push_back (v);
    tree.setProperty ("data", kf::base64::toBase64 (values.data(), values.size() * sizeof (float)), nullptr);
    const auto bytes = tree.toBytes();
    inst->setStateInformation (bytes.data(), (int) bytes.size());
    CHECK_EQ (jsfxVariable (*inst, "rec_n"), (double) most);

    auto e = testing::openedWindow (*inst);
    CHECK (*e);
    if (! *e) return;
    e->showOnScreen();
    kf::ui::View* view = nullptr;
    for (auto* child : (*e)->children()) if (child->getWidth() > 100) view = child;
    CHECK (view != nullptr);
    if (! view) return;
    auto waitFor = [&] (std::function<bool()> done)
    {
        const auto until = kf::time::msCounter() + 10000;
        while (! done() && kf::time::msCounter() < until)
        {
            kf::messages::runDispatchLoopUntil (10);
            evolve (*inst, 1, {});
        }
        return done();
    };
    // A button of its window by its number, found in the list its keyboard stops are kept in.
    auto click = [&] (int id)
    {
        kf::ui::Mouse ev;
        const bool found = waitFor ([&]
        {
            const int n = (int) jsfxVariable (*inst, "fl_n");
            for (int i = 0; i < n; ++i)
            {
                const auto at = [&] (int k) { return jsfxArray (*inst, "focus_base", i * 6 + k); };
                if ((int) at (0) != id) continue;
                ev.position = ev.screenPosition = ev.downPosition = { inView (*inst, at (1) + at (3) / 2), inView (*inst, at (2) + at (4) / 2) };
                return true;
            }
            return false;
        });
        CHECK (found);
        if (! found) return;
        ev.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton);
        ev.clicks = 1;
        ev.time = ev.downTime = kf::time::msCounterHiRes() / 1000.0;
        view->mouseMove (ev);
        view->mouseDown (ev);
        // Its buttons are read as it draws: three frames for the press, and for letting go,
        // or the next press looks like the same one still down.
        auto drawn = [&]
        {
            double last = jsfxVariable (*inst, "now_t");
            int frames = 0;
            return waitFor ([&] { const double t = jsfxVariable (*inst, "now_t"); if (t != last) { last = t; ++frames; } return frames >= 3; });
        };
        CHECK (drawn());
        ev.mods = kf::ui::Modifiers();
        view->mouseUp (ev);
        CHECK (drawn());
    };
    if (const auto pictures = environment ("KALIBRE_TEST_PICTURES"); pictures.isNotEmpty())   // the window, to see
    {
        CHECK (waitFor ([&] { return jsfxVariable (*inst, "fl_n") > 0; }));
        for (int width : { 430, 800 })
        {
            e->setSize (width, 1400);
            for (int k = 0; k < 10; ++k) kf::messages::runDispatchLoopUntil (50);
            const auto f = kf::File (pictures).getChildFile ("midi-evolver-" + String (width) + ".png");
            f.deleteFile();
            e->snapshot().writePng (kf::File (f.getFullPathName().toStdString()));
        }
    }
    click (121);   // Clear
    CHECK (waitFor ([&] { return jsfxVariable (*inst, "rec_n") == 0; }));
    evolve (*inst, 200, chord (true));     // a hold in between writes over the take
    evolve (*inst, 50, chord (false));
    CHECK (jsfxVariable (*inst, "rec_n") > 0);
    click (114);   // Undo
    CHECK (waitFor ([&] { return jsfxVariable (*inst, "rec_n") == most; }));
    int wrong = 0;
    for (int i = 0; i < most; i += i < 1000 || i > most - 1000 ? 1 : 97)
        for (int k = 0; k < 4; ++k)
            if (jsfxArray (*inst, "rec_base", i * 4 + k) != (double) values[(size_t) (14 + i * 4 + k)]) ++wrong;
    CHECK_EQ (wrong, 0);
}
