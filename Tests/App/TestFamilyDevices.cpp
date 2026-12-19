// The devices asked for on 19 November (decision 0093): Midular and MIDI Production
// Center with their own REAPER scripts handing them a phrase.
#include "Check.h"
#include "MadeDevice.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "BuiltinInstruments.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "JsfxDevice.h"
#include "MidiMessage.h"
#include "PluginManager.h"
#include "Theme.h"
#include "JuceLook.h"
#include "UiJuce.h"
#include "ReaperScripts.h"
#include "Theme.h"

#include <algorithm>
#include <functional>
#include <map>

using namespace kal;
using namespace juce;

namespace
{
const JsfxSpec& spec (const char* id)
{
    for (auto& s : jsfxDevices()) if (String (s.id) == id) return s;
    return jsfxDevices().front();
}

// The song's position, as the engine gives every plug-in: 120 BPM in 4/4, stopped.
struct StoppedAt120 : AudioPlayHead
{
    int64 samples = 0;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (120.0);
        i.setTimeSignature (TimeSignature { 4, 4 });
        i.setTimeInSamples (samples);
        i.setTimeInSeconds ((double) samples / 48000.0);
        i.setPpqPosition ((double) samples / 24000.0);
        i.setIsPlaying (false);
        return i;
    }
};

// The device's plug-in played a block at a time, as the audio thread does,
// with `held` keys down; the notes it sent come back.
std::vector<int> play (AudioPluginInstance& p, int blocks, std::initializer_list<int> held = {}, bool press = false)
{
    static StoppedAt120 head;
    p.setPlayHead (&head);
    std::vector<int> pitches;
    AudioBuffer<float> b (2, 512);
    for (int i = 0; i < blocks; ++i)
    {
        MidiBuffer m;
        if (press && i == 0) for (int k : held) m.addEvent (MidiMessage::noteOn (1, k, (uint8) 100), 0);
        b.clear();
        p.processBlock (b, m);
        head.samples += 512;
        for (const auto md : m)
        {
            const auto msg = md.getMessage();
            if (msg.isNoteOn()) pitches.push_back (msg.getNoteNumber());
        }
    }
    return pitches;
}

// The same for a device the engine holds, played on Kalibre's own buffers and play head
// (0199 layer 7, piece 5c, step 5, part 4d: no JUCE view of it), as the engine plays it.
struct StoppedAt120Own : kf::audio::PlayHead
{
    int64 samples = 0;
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
    static StoppedAt120Own head;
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
void settle (ReaperScripts& scripts, AudioPluginInstance& p)
{
    for (int i = 0; i < 100; ++i)
    {
        play (p, 1);
        bool waiting = false;
        for (auto& r : scripts.runs) { r->step(); waiting = waiting || r->waiting(); }
        if (! waiting) return;
    }
}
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

#include "LuaTool/LuaTool.h"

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
}

#include "Editors.h"
#include "HostedProcessor.h"
#include "OwnProcessor.h"
#include "PluginProcessor.h"   // ScaleView's own (ThirdParty/ScaleView/Source), to compare with
#include "ScaleViewDevice.h"

namespace
{
// Each render in an engine of its own, so no plug-in carries anything from one to the next.
AudioBuffer<float> renderSong (const Project& p, double seconds, const String& name)
{
    PluginManager plugins;
    Engine engine (plugins);
    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-family-devices");
    dir.createDirectory();
    const auto out = dir.getChildFile (name + ".wav");
    Engine::RenderOptions o;
    o.start = 0; o.end = seconds; o.tail = 0; o.bitDepth = 32;
    kf::String error;
    CHECK (engine.render (p, dir, out, o, {}, error));
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (out));
    AudioBuffer<float> b (2, r ? (int) r->lengthInSamples : 0);
    if (r) r->read (&b, 0, b.getNumSamples(), 0, true, true);
    return b;
}
} // namespace

TEST ("family devices: ScaleView names the chord played through it, and leaves the sound exactly as it was")
{
    // The chord held, as its window reads it.
    testing::Made sv = makeScaleView();
    CHECK (sv != nullptr);
    sv->prepareToPlay (48000, 512);
    AudioBuffer<float> b (2, 512);
    b.clear();
    MidiBuffer m;
    for (int k : { 60, 63, 67, 70 }) m.addEvent (MidiMessage::noteOn (1, k, (uint8) 100), 0);
    sv->processBlock (b, m);
    int passed = 0;
    for (const auto meta : m) passed += meta.getMessage().isNoteOn() ? 1 : 0;
    CHECK_EQ (passed, 4);   // the notes go on to the instrument
    auto* view = kfOf<ScaleViewDevice> (sv.get());   // Kalibre's own copy (0199, layer 4)
    CHECK (view != nullptr);
    if (view) CHECK_EQ (view->getHeldNotes(), (std::vector<int> { 60, 63, 67, 70 }));
    {
        testing::Shown e (testing::openWindow (*sv));
        CHECK (e != nullptr && e->getWidth() > 100);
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
        for (int i = 0; i < jmin (without.getNumSamples(), with.getNumSamples()); ++i)
        {
            worst = jmax (worst, std::abs (without.getSample (ch, i) - with.getSample (ch, i)));
            loudest = jmax (loudest, std::abs (with.getSample (ch, i)));
        }
    CHECK (loudest > 0.01f);
    CHECK_EQ (worst, 0.0f);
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

#include "PluginEditor.h"   // ScaleView's own window (ThirdParty/ScaleView/Source), to compare with
#include "ScaleViewPanel.h"

namespace
{
// ScaleView as it was built in until 0199's layer 4: the family's JUCE plug-in, compiled in.
std::unique_ptr<HostedProcessor> originalScaleView()
{
    PluginDescription d;
    d.name = d.descriptiveName = "ScaleView";
    d.pluginFormatName = "Kalibre";
    d.manufacturerName = "Kalibre";
    d.fileOrIdentifier = "scaleview";
    d.isInstrument = false;
    d.numInputChannels = d.numOutputChannels = 2;
    auto p = std::make_unique<HostedProcessor> (std::make_unique<ScaleViewProcessor>(), d);
    p->passMidiOn = true;
    return p;
}

String savedBy (AudioProcessor& p)
{
    MemoryBlock m;
    p.getStateInformation (m);
    return m.toBase64Encoding();
}

void sameKey (const scaleview::Key& a, const scaleview::Key& b)
{
    CHECK_EQ (a.label, b.label);
    CHECK ((a.lit == b.lit));
    CHECK ((a.names == b.names));
}
} // namespace

TEST ("stage 6 (0199, layer 4): ScaleView is a processor of Kalibre's own, as the original was seen from outside: described, sound and MIDI passed through, the held keys read, its settings saved and read back as the original's, on choices made by chance")
{
    testing::Made made = makeScaleView();
    CHECK (kfOf<ScaleViewDevice> (made.get()) != nullptr);

    auto was = originalScaleView();
    auto& w = static_cast<ScaleViewProcessor&> (was->inner());
    OwnProcessor own (std::make_unique<ScaleViewDevice>());
    auto& o = *kfOf<ScaleViewDevice> (&own);

    // Described as the plug-in list knew it.
    PluginDescription dw, dn;
    was->fillInPluginDescription (dw);
    own.fillInPluginDescription (dn);
    CHECK_EQ (dn.createIdentifierString(), dw.createIdentifierString());
    CHECK_EQ (dn.name, dw.name);
    CHECK_EQ (dn.descriptiveName, dw.descriptiveName);
    CHECK_EQ (dn.pluginFormatName, dw.pluginFormatName);
    CHECK_EQ (dn.manufacturerName, dw.manufacturerName);
    CHECK_EQ (dn.category, dw.category);
    CHECK_EQ (dn.isInstrument, dw.isInstrument);
    CHECK_EQ (dn.numInputChannels, dw.numInputChannels);
    CHECK_EQ (dn.numOutputChannels, dw.numOutputChannels);
    CHECK_EQ (own.getName(), was->getName());
    CHECK_EQ (own.acceptsMidi(), was->acceptsMidi());
    CHECK_EQ (own.producesMidi(), was->producesMidi());
    CHECK_EQ (own.isMidiEffect(), was->isMidiEffect());
    CHECK_EQ (own.getTailLengthSeconds(), was->getTailLengthSeconds());
    CHECK_EQ (testing::hasWindow (own), testing::hasWindow (*was));
    CHECK_EQ (own.getNumPrograms(), was->getNumPrograms());
    CHECK_EQ (own.getProgramName (0), was->getProgramName (0));
    CHECK_EQ (own.getTotalNumInputChannels(), was->getTotalNumInputChannels());
    CHECK_EQ (own.getTotalNumOutputChannels(), was->getTotalNumOutputChannels());
    CHECK_EQ (own.getParameters().size(), was->getParameters().size());
    CHECK_EQ (savedBy (own), savedBy (*was));

    // Choices made by chance, the same on both: the same settings saved, to the byte,
    // and each one's read back by the other.
    Random r (199004);
    const int roots = (int) scaleview::roots.size(), scales = (int) scaleview::scales.size();
    for (int round = 0; round < 400; ++round)
    {
        switch (r.nextInt (6))
        {
            case 0: { const int root = r.nextInt (roots + 1) - 1, scale = r.nextInt (scales + 1) - 1; w.setScale (root, scale); o.setScale (root, scale); break; }
            case 1: { const int h = r.nextInt ((int) scaleview::highlights.size()); w.setHighlightIndex (h); o.setHighlightIndex (h); break; }
            case 2: { const bool b = r.nextBool(); w.setShowNoteNames (b); o.setShowNoteNames (b); break; }
            case 3: { const bool b = r.nextBool(); w.setSimpleNames (b); o.setSimpleNames (b); break; }
            case 4: { const int x = 200 + r.nextInt (1400), y = 100 + r.nextInt (700); w.setEditorSize (x, y); o.setEditorSize (x, y); break; }
            default:
            {
                // Each reads the other's (the same bytes, as checked below), as a song saved and opened.
                MemoryBlock mw, mo;
                was->getStateInformation (mw);
                own.getStateInformation (mo);
                if (r.nextBool()) std::swap (mw, mo);
                own.setStateInformation (mw.getData(), (int) mw.getSize());
                was->setStateInformation (mo.getData(), (int) mo.getSize());
                break;
            }
        }
        CHECK_EQ (savedBy (own), savedBy (*was));
        CHECK_EQ (o.getRootIndex(), w.getRootIndex());
        CHECK_EQ (o.getScaleIndex(), w.getScaleIndex());
        CHECK_EQ (o.getHighlightIndex(), w.getHighlightIndex());
        CHECK_EQ (o.getShowNoteNames(), w.getShowNoteNames());
        CHECK_EQ (o.getSimpleNames(), w.getSimpleNames());
        CHECK_EQ (o.getEditorSize().first, w.getEditorSize().x);
        CHECK_EQ (o.getEditorSize().second, w.getEditorSize().y);
        sameKey (o.getKey(), w.getKey());
    }
    // A random scale is never the one showing.
    for (int i = 0; i < 50; ++i)
    {
        const int root = o.getRootIndex(), scale = o.getScaleIndex();
        o.setRandomScale();
        CHECK (o.getRootIndex() >= 0 && o.getScaleIndex() >= 0);
        CHECK (! (o.getRootIndex() == root && o.getScaleIndex() == scale));
    }

    // Settings written by hand: missing, unknown, yes and no written other ways, half a
    // scale, another device's, not XML at all.
    for (const char* xml : { "<ScaleViewState/>",
                             "<ScaleViewState root=\"D\" scale=\"Dorian\" highlight=\"Nowhere\" simpleNames=\"true\" showNoteNames=\"no\" editorWidth=\"wide\"/>",
                             "<ScaleViewState root=\"E\" scale=\"\" simpleNames=\"yes\" showNoteNames=\"0\" editorHeight=\"321\"/>",
                             "<ScaleViewState root=\"F#\" scale=\"Major\" simpleNames=\" TRUE \" showNoteNames=\"2\"/>",
                             "<SomethingElse root=\"C\" scale=\"Major\"/>" })
    {
        w.setScale (1, 1); o.setScale (1, 1);
        MemoryBlock m;
        AudioProcessor::copyXmlToBinary (*parseXML (String (xml)), m);
        was->setStateInformation (m.getData(), (int) m.getSize());
        own.setStateInformation (m.getData(), (int) m.getSize());
        CHECK_EQ (savedBy (own), savedBy (*was));
        sameKey (o.getKey(), w.getKey());
    }
    {
        const char junk[] = "not settings at all";
        was->setStateInformation (junk, (int) sizeof (junk));
        own.setStateInformation (junk, (int) sizeof (junk));
        CHECK_EQ (savedBy (own), savedBy (*was));
    }

    // Blocks of sound and MIDI by chance: both left exactly as they came, the same keys held.
    was->prepareToPlay (48000, 256);
    own.prepareToPlay (48000, 256);
    for (int block = 0; block < 300; ++block)
    {
        AudioBuffer<float> in (2, 256);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i) in.setSample (ch, i, r.nextFloat() * 2.0f - 1.0f);
        MidiBuffer midi;
        for (int k = r.nextInt (6); k > 0; --k)
        {
            const int at = r.nextInt (256), ch = 1 + r.nextInt (16), note = r.nextInt (128);
            switch (r.nextInt (8))
            {
                case 0: case 1: case 2: midi.addEvent (MidiMessage::noteOn (ch, note, (uint8) r.nextInt (128)), at); break;   // 0 is a note off
                case 3: case 4: midi.addEvent (MidiMessage::noteOff (ch, note, (uint8) r.nextInt (128)), at); break;
                case 5: midi.addEvent (r.nextBool() ? MidiMessage::allNotesOff (ch) : MidiMessage::allSoundOff (ch), at); break;
                case 6: midi.addEvent (MidiMessage::controllerEvent (ch, r.nextInt (128), r.nextInt (128)), at); break;
                default: midi.addEvent (MidiMessage::pitchWheel (ch, r.nextInt (16384)), at); break;
            }
        }
        AudioBuffer<float> bw (in), bo (in);
        MidiBuffer mw (midi), mo (midi);
        was->processBlock (bw, mw);
        own.processBlock (bo, mo);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i)
            {
                CHECK_EQ (bo.getSample (ch, i), in.getSample (ch, i));
                CHECK_EQ (bw.getSample (ch, i), in.getSample (ch, i));
            }
        auto bytesOf = [] (const MidiBuffer& m) { std::vector<uint8> b; for (const auto e : m) { b.push_back ((uint8) e.samplePosition); b.insert (b.end(), e.data, e.data + e.numBytes); } return b; };
        CHECK ((bytesOf (mo) == bytesOf (midi)));
        CHECK ((bytesOf (mw) == bytesOf (midi)));
        CHECK ((o.getHeldNotes() == w.getHeldNotes()));
        CHECK ((o.getHeldMask().first == w.getHeldMask().first && o.getHeldMask().second == w.getHeldMask().second));
    }
    // Getting ready to play again lets go of what was held.
    was->prepareToPlay (48000, 256);
    own.prepareToPlay (48000, 256);
    CHECK (o.getHeldNotes().empty());
}

TEST ("stage 6 (0199, layer 4): ScaleView's window is a view of Kalibre's own, drawn as the original's: each scale, its names shown, hidden or simplified, each highlight, held keys, sizes; its keys open the same menus, and a screen reader hears the same")
{
    // Kalibre's look, as the app has it: its words are laid out by JUCE's shaper.
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    struct Unset { ~Unset() { LookAndFeel::setDefaultLookAndFeel (nullptr); } } unset;
    struct Case { int root, scale, highlight; bool names, simple; std::vector<int> held; int width, height; };
    std::vector<Case> cases { { -1, -1, 0, true, false, {}, 400, 200 },
                              { 0, 0, 0, true, false, {}, 400, 200 },
                              { 0, 0, 0, true, false, { 60, 64, 67 }, 400, 200 },
                              { 3, 1, 2, false, false, { 61 }, 600, 300 },
                              { 5, 2, 1, true, true, { 62, 65, 69, 72 }, 200, 100 },
                              { 7, 3, 3, true, false, {}, 1200, 600 },
                              { 2, 4, 0, true, false, { 50, 57 }, 500, 200 },
                              { 9, 1, 4, true, true, {}, 300, 300 } };
    Random r (1994);
    for (int i = 0; i < 16; ++i)
    {
        Case c { r.nextInt ((int) scaleview::roots.size()), r.nextInt ((int) scaleview::scales.size()),
                 r.nextInt ((int) scaleview::highlights.size()), r.nextBool(), r.nextBool(), {}, 200 + r.nextInt (900), 100 + r.nextInt (450) };
        for (int k = r.nextInt (5); k > 0; --k) c.held.push_back (36 + r.nextInt (48));
        cases.push_back (c);
    }
    for (const auto& c : cases)
    {
        auto was = originalScaleView();
        auto& w = static_cast<ScaleViewProcessor&> (was->inner());
        OwnProcessor own (std::make_unique<ScaleViewDevice>());
        auto& o = *kfOf<ScaleViewDevice> (&own);
        for (auto* p : { static_cast<AudioProcessor*> (was.get()), static_cast<AudioProcessor*> (&own) })
        {
            p->prepareToPlay (48000, 64);
            AudioBuffer<float> b (2, 64);
            b.clear();
            MidiBuffer m;
            for (int k : c.held) m.addEvent (MidiMessage::noteOn (1, k, (uint8) 100), 0);
            p->processBlock (b, m);
        }
        w.setScale (c.root, c.scale); o.setScale (c.root, c.scale);
        w.setHighlightIndex (c.highlight); o.setHighlightIndex (c.highlight);
        w.setShowNoteNames (c.names); o.setShowNoteNames (c.names);
        w.setSimpleNames (c.simple); o.setSimpleNames (c.simple);

        ScaleViewEditor original (w);
        original.setSize (c.width, c.height);
        // Its resize corner is the window's, not ScaleView's drawing: Kalibre's window gives it one too.
        for (auto* child : original.getChildren()) child->setVisible (false);
        ScaleViewPanel panel (o);
        panel.setBounds (0, 0, (float) c.width, (float) c.height);
        uikf::JuceView carrier (panel);
        const auto pw = original.createComponentSnapshot (original.getLocalBounds(), true, 1.0f);
        const auto po = carrier.createComponentSnapshot (carrier.getLocalBounds(), true, 1.0f);
        CHECK_EQ (po.getWidth(), pw.getWidth());
        CHECK_EQ (po.getHeight(), pw.getHeight());
        int differ = 0, beyond = 0;
        for (int y = 0; y < jmin (pw.getHeight(), po.getHeight()); ++y)
            for (int x = 0; x < jmin (pw.getWidth(), po.getWidth()); ++x)
            {
                const auto a = pw.getPixelAt (x, y), b = po.getPixelAt (x, y);
                if (a == b) continue;
                ++differ;
                if (std::abs (a.getRed() - b.getRed()) > 8 || std::abs (a.getGreen() - b.getGreen()) > 8 || std::abs (a.getBlue() - b.getBlue()) > 8) ++beyond;
            }
        if (differ > 0)
            std::printf ("  ScaleView %d,%d at %dx%d: %d pixels differ, %d beyond 8 shades\n", c.root, c.scale, c.width, c.height, differ, beyond);
        if (auto* to = std::getenv ("KALIBRE_OWN_PICTURES"))
        {
            const auto name = String (c.root) + "-" + String (c.scale) + "-" + String (c.width) + "x" + String (c.height);
            for (auto [picture, who] : { std::pair { pw, "original" }, std::pair { po, "own" } })
            {
                FileOutputStream out (File (to).getChildFile ("scaleview-" + name + "-" + who + ".png"));
                out.setPosition (0); out.truncate();
                PNGImageFormat().writeImageToStream (picture, out);
            }
        }
        // The circles, rings and colours to the pixel; the words' edges shaded a hair apart
        // at most (Kalibre sizes words by points, the original by their whole height, so the
        // size comes through a conversion), no more than one pixel in 2,000.
        CHECK (beyond * 2000 <= pw.getWidth() * pw.getHeight());
        // Heard the same: the key, and what's being played.
        CHECK_EQ (String (panel.heardTitle().toStdString()), original.getTitle());
        // The size it was given is kept for next time, as the original keeps it.
        CHECK_EQ (o.getEditorSize().first, w.getEditorSize().x);
        CHECK_EQ (o.getEditorSize().second, w.getEditorSize().y);
    }

    // The same keys open the same menus.
    struct K { int code; int mods; juce_wchar character; };
    for (const auto& k : { K { 'S', 0, 's' }, K { 'S', ModifierKeys::shiftModifier, 'S' }, K { 'S', 0, 0 }, K { 'O', 0, 'o' }, K { 'O', ModifierKeys::shiftModifier, 'O' },
                           K { 'A', 0, 'a' }, K { 'S', ModifierKeys::commandModifier, 's' }, K { 'S', ModifierKeys::ctrlModifier, 's' }, K { 'O', ModifierKeys::altModifier, 'o' },
                           K { ' ', 0, ' ' }, K { -1, 0, 0 }, K { -2, 0, 0 } })
    {
        // -1: Return, -2: Escape, as each names them.
        const int juceCode = k.code == -1 ? KeyPress::returnKey : k.code == -2 ? KeyPress::escapeKey : k.code;
        const int kfCode = k.code == -1 ? kf::ui::Key::enter : k.code == -2 ? kf::ui::Key::escape : k.code;
        int kfMods = 0;
        if (k.mods & ModifierKeys::shiftModifier) kfMods |= kf::ui::Modifiers::shift;
        if (k.mods & ModifierKeys::ctrlModifier) kfMods |= kf::ui::Modifiers::ctrl;
        if (k.mods & ModifierKeys::altModifier) kfMods |= kf::ui::Modifiers::alt;
        if (k.mods & ModifierKeys::commandModifier) kfMods |= kf::ui::Modifiers::command;
        CHECK_EQ ((int) ScaleViewPanel::menuForKey (kf::ui::Key (kfCode, kf::ui::Modifiers (kfMods), (char32_t) k.character)),
                  (int) ScaleViewEditor::menuForKey (KeyPress (juceCode, ModifierKeys (k.mods), k.character)));
    }

   #if KF_MAC
    // Its menus, held open as the tests hold the Mac's own: what they hold, and what choosing does.
    if (uikf::ownMenus())
    {
        ScaleViewDevice o;
        ScaleViewPanel panel (o);
        panel.setBounds (0, 0, 400, 200);
        uikf::JuceView carrier (panel);
        // An item's action comes once the menu has gone, as the Mac's own menu does it.
        auto choose = [] (int id) { uikf::chooseInHeldMenu (id); MessageManager::getInstance()->runDispatchLoopUntil (20); };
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
    AudioBuffer<float> b (2, 512);
    float loudest = 0;
    bool finite = true;
    auto run = [&] (int blocks, std::initializer_list<MidiMessage> at0 = {})
    {
        for (int i = 0; i < blocks; ++i)
        {
            MidiBuffer m;
            if (i == 0) for (auto& msg : at0) m.addEvent (msg, 0);
            b.clear();
            inst->processBlock (b, m);
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < 512; ++s)
                {
                    const float x = b.getSample (ch, s);
                    finite = finite && std::isfinite (x);
                    loudest = jmax (loudest, std::abs (x));
                }
        }
    };
    run (40, { MidiMessage::noteOn (1, 55, (uint8) 100) });
    CHECK (loudest > 0.01f);
    run (40, { MidiMessage::noteOn (1, 60, (uint8) 100), MidiMessage::noteOff (1, 55) });   // legato up a fourth
    run (20, { MidiMessage::controllerEvent (1, 1, 100) });                                  // the mod wheel turns the bore toward a cone
    run (60, { MidiMessage::noteOff (1, 60) });
    CHECK (finite);
    CHECK (loudest < 4.0f);
    // Let go, it falls silent.
    float tail = 0;
    run (20);
    for (int ch = 0; ch < 2; ++ch) tail = jmax (tail, b.getMagnitude (ch, 0, 512));
    CHECK (tail < 1e-4f);

    // Its knobs are saved.
    inst->getParameters()[0]->setValueNotifyingHost (0.7f);
    MemoryBlock state;
    inst->getStateInformation (state);
    testing::Made again = makeInstrument (tromboleseRef());
    again->setStateInformation (state.getData(), (int) state.getSize());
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
            testing::Shown e (testing::openWindow (*inst));
            CHECK (e != nullptr);
            if (! e) continue;
            e->addToDesktop (ComponentPeer::windowHasTitleBar);
            e->setVisible (true);
            const auto until = Time::getMillisecondCounter() + 1500;
            while (Time::getMillisecondCounter() < until)
            {
                MessageManager::getInstance()->runDispatchLoopUntil (20);
                play (*inst, 2);
            }
        }
        MessageManager::getInstance()->runDispatchLoopUntil (50);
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
    return (float) (gfx / jmax (1.0, jsfxVariable (p, "gfx_ext_retina")));
}
double jsfxArray (AudioPluginInstance& p, const char* array, int index) { return jsfxArray (deviceBehind (p), array, index); }
float inView (AudioPluginInstance& p, double gfx) { return inView (deviceBehind (p), gfx); }

template <typename T>
T* findChild (Component& root)
{
    if (auto* t = dynamic_cast<T*> (&root)) return t;
    for (auto* child : root.getChildren())
        if (auto* t = findChild<T> (*child)) return t;
    return nullptr;
}

File writeShufflerSample (const String& name, bool clicky, int length = 48000)
{
    const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-shuffler").getChildFile (name);
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    AudioBuffer<float> b (1, length);
    Random rnd (3);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / 48000.0;
        const double v = clicky ? std::exp (-t * 30) * (rnd.nextFloat() * 2 - 1) * 0.8
                                : 0.6 * std::min (1.0, t * 20) * std::sin (2 * MathConstants<double>::pi * 220 * t);
        b.setSample (0, i, (float) v);
    }
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os (f.createOutputStream().release());
    if (auto w = wav.createWriterFor (os, AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (1).withBitsPerSample (24)))
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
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

    testing::Shown e (testing::openWindow (*inst));
    CHECK (e != nullptr);
    if (! e) return;
    e->addToDesktop (ComponentPeer::windowHasTitleBar);
    e->setVisible (true);
    auto waitFor = [&] (std::function<bool()> done, int ms)
    {
        const auto until = Time::getMillisecondCounter() + (uint32) ms;
        while (! done() && Time::getMillisecondCounter() < until)
        {
            MessageManager::getInstance()->runDispatchLoopUntil (20);
            play (*inst, 1);
        }
        return done();
    };

    // Dragged from the Sounds tab: Kalibre's own drag, a file's path, let go
    // over row A, then over row B (the pointer is where it's let go).
    auto* target = findChild<DragAndDropTarget> (*e);
    CHECK (target != nullptr);
    if (! target) return;
    Component* view = nullptr;
    for (auto* child : e->getChildren()) if (child->getWidth() > 100) view = child;
    CHECK (view != nullptr);
    if (! view) return;
    waitFor ([&] { return jsfxVariable (*inst, "rowB_y") > 0; }, 3000);   // laid out
    for (const auto& f : { pad, click })
    {
        const int row = (int) inView (*inst, jsfxVariable (*inst, f == pad ? "rowA_y" : "rowB_y")) + 20;
        DragAndDropTarget::SourceDetails d (var ("file:" + f.getFullPathName()), nullptr, view->getPosition() + Point<int> (view->getWidth() / 2, row));
        CHECK (target->isInterestedInDragSource (d));
        target->itemDropped (d);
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
    const Point<int> at ((int) inView (*inst, pad0 + bw + 12 * S + (labw - bw - 12 * S) / 2), (int) inView (*inst, rowR + 104 * S + 14 * S));   // in the view's points
    auto mouse = [&] (bool down)
    {
        const MouseEvent ev (Desktop::getInstance().getMainMouseSource(), at.toFloat(),
                             down ? ModifierKeys (ModifierKeys::leftButtonModifier) : ModifierKeys(), MouseInputSource::defaultPressure,
                             0.0f, 0.0f, 0.0f, 0.0f, view, view, Time::getCurrentTime(), at.toFloat(), Time::getCurrentTime(), 1, false);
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
    CHECK (File (clip.audio.file).existsAsFile());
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

    testing::Shown e (testing::openWindow (*inst));
    CHECK (e != nullptr);
    if (! e) return;
    e->addToDesktop (ComponentPeer::windowHasTitleBar);
    e->setVisible (true);
    auto waitFor = [&] (std::function<bool()> done, int ms)
    {
        const auto until = Time::getMillisecondCounter() + (uint32) ms;
        while (! done() && Time::getMillisecondCounter() < until)
        {
            MessageManager::getInstance()->runDispatchLoopUntil (5);
            play (*inst, 1);
        }
        return done();
    };
    auto* target = findChild<DragAndDropTarget> (*e);
    CHECK (target != nullptr);
    if (! target) return;
    Component* view = nullptr;
    for (auto* child : e->getChildren()) if (child->getWidth() > 100) view = child;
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
        DragAndDropTarget::SourceDetails d (var ("file:" + (isLong ? longOne : shortOne).getFullPathName()), nullptr,
                                            view->getPosition() + Point<int> (view->getWidth() / 2, y));
        target->itemDropped (d);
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
    testing::Shown e (testing::openWindow (*inst));
    CHECK (e != nullptr);
    if (! e) return;
    e->addToDesktop (ComponentPeer::windowHasTitleBar);
    e->setVisible (true);
    const double frame = jsfxVariable (*inst, "gfx_seen");
    const auto until = Time::getMillisecondCounter() + 5000;
    while (jsfxVariable (*inst, "gfx_seen") < frame + 3 && Time::getMillisecondCounter() < until)
    {
        MessageManager::getInstance()->runDispatchLoopUntil (20);
        play (*inst, 1);
    }
    CHECK (jsfxVariable (*inst, "gfx_seen") >= frame + 3);   // drawn
    CHECK_EQ (jsfxVariable (*inst, "N_VOICES"), 8.0);
}

#include "JsfxView.h"
#include "DrawJuce.h"
#include "components/graphics_view.h"   // ysfx's own JUCE view, the tests' until piece 8

TEST ("stage 6 (0199, layer 7, piece 6, step 9): a JSFX's own drawing in Kalibre's own view is ysfx's JUCE view's, pixel for pixel, the pointer, its buttons and the wheel told it as ysfx told them")
{
    // What each view told the JSFX and what it drew. One view at a time: two JSFX
    // drawing at once share LICE's fonts (ysfx's issue 44: SWELL's text crashed), and
    // each view keeps only its own JSFX from that.
    struct Seen { double x = 0, y = 0, capDown = 0, wheel = 0, capUp = -1; kf::draw::Image picture; };
    int compared = 0;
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
                const auto until = Time::getMillisecondCounter() + (uint32) ms;
                while (Time::getMillisecondCounter() < until)
                {
                    MessageManager::getInstance()->runDispatchLoopUntil (20);
                    play (*inst, 1);
                }
            };
            const Point<float> at (151.0f, 97.0f);
            std::unique_ptr<YsfxGraphicsView> theirs;
            std::unique_ptr<kal::JsfxView> mine;
            auto juceMouse = [&] (ModifierKeys m)
            {
                return MouseEvent (Desktop::getInstance().getMainMouseSource(), at, m, MouseInputSource::defaultPressure,
                                   0.0f, 0.0f, 0.0f, 0.0f, theirs.get(), theirs.get(), Time::getCurrentTime(), at, Time::getCurrentTime(), 1, false);
            };
            kf::ui::Mouse ours;
            ours.position = { at.x, at.y };
            // The same size, off the screen.
            if (juceView) { theirs = std::make_unique<YsfxGraphicsView>(); theirs->setSize (640, 400); theirs->setEffect (jsfxEffect (*inst)); }
            else { mine = std::make_unique<kal::JsfxView>(); mine->setBounds ({ 0, 0, 640, 400 }); mine->setEffect (jsfxEffect (*inst)); }
            run (1200);
            // The pointer over it.
            if (theirs) static_cast<MouseListener&> (*theirs).mouseMove (juceMouse ({}));
            else mine->mouseMove (ours);
            run (300);
            seen.x = jsfxVariable (*inst, "mouse_x");
            seen.y = jsfxVariable (*inst, "mouse_y");
            // What it drew, before the theme: ysfx's view as JUCE draws it, Kalibre's as the JSFX drew it.
            seen.picture = theirs ? kfImageOf (theirs->createComponentSnapshot (theirs->getLocalBounds(), true, 1.0f)) : mine->frame();
            // A button down and the wheel turned, then the button up.
            if (theirs)
            {
                static_cast<MouseListener&> (*theirs).mouseDown (juceMouse (ModifierKeys (ModifierKeys::leftButtonModifier)));
                static_cast<MouseListener&> (*theirs).mouseWheelMove (juceMouse ({}), MouseWheelDetails { 0.0f, 0.5f, false, false, false });
            }
            else
            {
                auto down = ours;
                down.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton);
                mine->mouseDown (down);
                mine->mouseWheel (ours, kf::ui::Wheel { 0.0f, 0.5f });
            }
            run (300);
            seen.capDown = jsfxVariable (*inst, "mouse_cap");
            seen.wheel = jsfxVariable (*inst, "mouse_wheel");
            if (theirs) static_cast<MouseListener&> (*theirs).mouseUp (juceMouse ({}));
            else mine->mouseUp (ours);
            run (300);
            seen.capUp = jsfxVariable (*inst, "mouse_cap");
            theirs.reset();   // the view goes first, then the JSFX
            mine.reset();
            return seen;
        };
        const auto t = drive (true);
        const auto m = drive (false);
        std::printf ("  %s: the pointer %.0f, %.0f and %.0f, %.0f; mouse_cap %.0f and %.0f, then %.0f and %.0f; mouse_wheel %.0f and %.0f\n",
                     id, t.x, t.y, m.x, m.y, t.capDown, m.capDown, t.capUp, m.capUp, t.wheel, m.wheel);
        CHECK_EQ (m.x, t.x);
        CHECK_EQ (m.y, t.y);
        CHECK (m.x > 0);
        CHECK_EQ (m.capDown, t.capDown);
        CHECK_EQ (m.capUp, t.capUp);
        CHECK_EQ (m.wheel, t.wheel);
        CHECK (m.picture.isValid() && m.picture.getWidth() == 640 && m.picture.getHeight() == 400);
        CHECK (t.picture.getWidth() == 640 && t.picture.getHeight() == 400);
        if (m.picture.getWidth() == 640 && t.picture.getWidth() == 640)
        {
            // A JSFX that moves by the clock (a meter, a blink) may differ a little.
            int apart = 0;
            for (int py = 0; py < 400; ++py)
                for (int px = 0; px < 640; ++px)
                    apart += m.picture.pixel (px, py) != t.picture.pixel (px, py) ? 1 : 0;
            std::printf ("  %s: %d of 256000 pixels apart\n", id, apart);
            CHECK (apart * 100 < 256000);
            ++compared;
        }
    }
    CHECK_EQ (compared, 4);
}

#include "ysfx.h"

TEST ("stage 6 (0199, layer 7, piece 6, step 9): a JSFX's keys reach it from Kalibre's own view as from ysfx's, and its gfx_showmenu is Kalibre's own menu, the one chosen answered on the JSFX's thread")
{
    // A JSFX of the test's own: the keys it's given, in turn, and a menu on a right-click.
    const auto file = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-view-test.jsfx");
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
    auto run = [] (int ms) { const auto until = Time::getMillisecondCounter() + (uint32) ms; while (Time::getMillisecondCounter() < until) MessageManager::getInstance()->runDispatchLoopUntil (20); };
    auto keysOf = [&] (ysfx_t* fx) { return kf::String (var (fx, "n")) + ": " + kf::String (var (fx, "k0")) + " " + kf::String (var (fx, "k1")) + " " + kf::String (var (fx, "k2")) + " " + kf::String (var (fx, "k3")); };

    // F3, Ctrl+A, x, the left arrow: ysfx's view, then Kalibre's (one at a time: ysfx's issue 44).
    kf::String theirKeys, myKeys;
    {
        auto fx = load();
        YsfxGraphicsView theirs;
        theirs.setSize (320, 200);
        theirs.setEffect (fx.get());
        run (300);
        auto& c = static_cast<Component&> (theirs);
        c.keyPressed (KeyPress (KeyPress::F3Key));
        c.keyPressed (KeyPress ('A', ModifierKeys::ctrlModifier, 1));
        c.keyPressed (KeyPress ('X', ModifierKeys(), 'x'));
        c.keyPressed (KeyPress (KeyPress::leftKey));
        run (400);
        theirKeys = keysOf (fx.get());
    }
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
        myKeys = keysOf (fx.get());
        std::printf ("  keys: ysfx's view gave %s; Kalibre's %s\n", theirKeys.toRawUTF8(), myKeys.toRawUTF8());
        CHECK (myKeys == theirKeys);
        CHECK (myKeys.startsWith ("4: "));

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
        const auto until = Time::getMillisecondCounter() + 3000;
        while (uikf::heldMenu() == nullptr && Time::getMillisecondCounter() < until) MessageManager::getInstance()->runDispatchLoopUntil (10);
        CHECK (uikf::heldMenu() != nullptr);
        if (auto* m = uikf::heldMenu()) { describe (*m, ""); uikf::chooseInHeldMenu (5); }
        mine.mouseUp (right);
        run (300);
        CHECK_EQ (seen, std::string ("First 1|Second 2 ticked|Greyed 3 greyed|---|Sub|  Inner 4|  Last 5|Third 6|"));
        CHECK_EQ (var (fx.get(), "chosen"), 5.0);
    }
    file.deleteFile();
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
        for (int ch = 0; ch < 2; ++ch) m = jmax (m, song.getMagnitude (ch, from, jmin (to, song.getNumSamples()) - from));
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
        for (int ch = 0; ch < 2; ++ch) m = jmax (m, s.getMagnitude (ch, 0, s.getNumSamples()));
        return m;
    };
    float quietest = 1e9f, loudest = 0;
    for (int pitch = 52; pitch <= 79; ++pitch)
    {
        const float m = peakOf ({ { pitch, 3 } }, 2.5);
        quietest = jmin (quietest, m);
        loudest = jmax (loudest, m);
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
    AudioBuffer<float> b (2, 512);
    auto run = [&] (int blocks, std::function<void (MidiBuffer&)> first = {})
    {
        for (int i = 0; i < blocks; ++i)
        {
            MidiBuffer m;
            if (first && i == 0) first (m);
            b.clear();
            inst->processBlock (b, m);
            head.samples += 512;
            for (const auto md : m)
            {
                const auto msg = md.getMessage();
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
    run (300, [] (MidiBuffer& m) { m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 100); });   // C3 held 3.2 s
    CHECK_EQ (notesOn.size(), size_t (1));
    if (! notesOn.empty()) CHECK_EQ (notesOn.front(), 60);
    const auto top1 = cc[1].empty() ? 0 : *std::max_element (cc[1].begin(), cc[1].end());
    const auto top11 = cc[11].empty() ? 0 : *std::max_element (cc[11].begin(), cc[11].end());
    CHECK (cc[1].size() > 10);                                    // a curve, not a jump
    CHECK (top1 >= 112 && top1 <= 118);                           // 91 to 115 over 2.6 s, as its README measures
    CHECK (top11 > 95);
    CHECK (std::is_sorted (cc[1].begin(), cc[1].end()));          // rising all the way while held
    cc.clear();
    run (150, [] (MidiBuffer& m) { m.addEvent (MidiMessage::noteOff (1, 60), 0); });   // let go: back down within a second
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
    void block (std::function<void (MidiBuffer&)> notes = {})
    {
        MidiBuffer m;
        if (notes) notes (m);
        AudioBuffer<float> none (0, 512), b (2, 512);
        midi->processBlock (none, m);
        MidiBuffer eaten;
        b.clear();
        legato->processBlock (b, eaten);
        head.samples += 512;
    }
};

void playLine (LegatoPair& a, LegatoPair& b)
{
    for (int i = 0; i < 60; ++i)
    {
        a.block ([i] (MidiBuffer& m)
        {
            if (i == 2) m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 10);
            if (i == 30) m.addEvent (MidiMessage::noteOn (1, 62, (uint8) 100), 10);   // held into: a line
            if (i == 33) m.addEvent (MidiMessage::noteOff (1, 60), 10);
            if (i == 55) m.addEvent (MidiMessage::noteOff (1, 62), 10);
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
        MidiBuffer m;
        if (i == 0) m.addEvent (MidiMessage::noteOn (1, 69, (uint8) 110), 0);   // A, 440 Hz
        AudioBuffer<float> b (2, 512);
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

TEST ("family devices: a JSFX's sliders that REAPER would show are shown above its window, and move it; one with none shows none (0153)")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("legato-creator")));
        CHECK (inst != nullptr);
        if (! inst) return;
        inst->prepareToPlay (48000, 512);
        testing::Shown ed (testing::openWindow (*inst));
        CHECK (ed != nullptr);
        if (! ed) return;
        std::vector<theme::Slider*> sliders;
        std::vector<theme::ComboBox*> lists;
        std::function<void (Component&)> find = [&] (Component& c)
        {
            for (auto* ch : c.getChildren())
            {
                if (auto* s = uikf::viewIn<theme::Slider> (ch)) sliders.push_back (s);
                if (auto* l = uikf::viewIn<theme::ComboBox> (ch)) lists.push_back (l);
                find (*ch);
            }
        };
        find (*ed);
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
        MidiBuffer m;
        AudioBuffer<float> b (2, 512);
        b.clear();
        inst->processBlock (b, m);
        CHECK_EQ (jsfxVariable (*inst, "slider1"), 250.0);
        CHECK_EQ (jsfxVariable (*inst, "slider2"), 1.0);
        CHECK_EQ (sliders.front()->getTextFromValue (sliders.front()->getValue()), String ("250"));

        // AutoCC hides all its sliders: its window alone, as before.
        testing::Made autocc = makeJsfx (jsfxRef (spec ("autocc")));
        testing::Shown ed2 (testing::openWindow (*autocc));
        sliders.clear();
        lists.clear();
        find (*ed2);
        CHECK (sliders.empty() && lists.empty());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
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
            AudioBuffer<float> b (2, 512);
            for (int i = 0; i < 512; ++i)
            {
                const float v = 0.25f * (float) std::sin (MathConstants<double>::twoPi * 220.0 * (double) (blk * 512 + i) / 48000.0);
                b.setSample (0, i, v); b.setSample (1, i, v);
                in.push_back (v);
            }
            MidiBuffer m;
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

TEST ("family devices: a Drawer's window has its own controls, so REAPER's sliders start folded away: one click shows them, and the song keeps which (0154)")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        auto controls = [] (Component& root, std::vector<theme::Slider*>& sliders, theme::HouseButton*& fold)
        {
            std::function<void (Component&)> find = [&] (Component& c)
            {
                for (auto* ch : c.getChildren())
                {
                    if (auto* s = uikf::viewIn<theme::Slider> (ch); s && s->isShowing()) sliders.push_back (s);
                    if (auto* b = uikf::viewIn<theme::HouseButton> (ch); b && b->getTitle() == "Sliders") fold = b;
                    find (*ch);
                }
            };
            find (root);
        };
        // A click arrives as a message: waited for, as a busy computer (CI's Mac) can take longer than a moment.
        auto click = [] (theme::HouseButton& b)
        {
            const auto was = b.getButtonText();
            b.triggerClick();
            const auto end = Time::getMillisecondCounter() + 5000;
            while (b.getButtonText() == was && Time::getMillisecondCounter() < end)
                MessageManager::getInstance()->runDispatchLoopUntil (20);
        };
        testing::Made inst = makeJsfx (jsfxRef (spec ("filter-drawer")));
        CHECK (inst != nullptr);
        if (! inst) return;
        inst->prepareToPlay (48000, 512);
        MemoryBlock saved;
        {
            testing::Shown ed (testing::openWindow (*inst));
            Component screen;   // shown, so isShowing tells
            screen.setSize (2000, 2000);
            screen.addToDesktop (0);
            screen.setVisible (true);
            screen.addAndMakeVisible (*ed);
            std::vector<theme::Slider*> sliders;
            theme::HouseButton* fold = nullptr;
            controls (*ed, sliders, fold);
            CHECK (fold != nullptr);
            if (! fold) return;
            CHECK_EQ (fold->getButtonText(), String ("Show Sliders (7)"));
            CHECK (sliders.empty());
            const int folded = ed->getHeight();
            click (*fold);
            sliders.clear();
            controls (*ed, sliders, fold);
            CHECK_EQ (fold->getButtonText(), String ("Hide Sliders"));
            CHECK_EQ (sliders.size(), size_t (4));                 // Amount, Shift, Mix, Output; three are lists
            CHECK (ed->getHeight() > folded);                       // the window grew to hold them
            screen.removeChildComponent (ed.get());
            inst->getStateInformation (saved);
        }
        // Opened again in a song that kept it open: open.
        testing::Made again = makeJsfx (jsfxRef (spec ("filter-drawer")));
        again->setStateInformation (saved.getData(), (int) saved.getSize());
        {
            testing::Shown ed (testing::openWindow (*again));
            std::vector<theme::Slider*> sliders;
            theme::HouseButton* fold = nullptr;
            controls (*ed, sliders, fold);
            CHECK (fold != nullptr && fold->getButtonText() == "Hide Sliders");
        }
        // EQ Drawer's 52, open: eight rows high, the rest scrolled to.
        testing::Made eq = makeJsfx (jsfxRef (spec ("eq-drawer")));
        {
            testing::Shown ed (testing::openWindow (*eq));
            theme::HouseButton* fold = nullptr;
            std::vector<theme::Slider*> sliders;
            controls (*ed, sliders, fold);
            CHECK (fold != nullptr && fold->getButtonText() == "Show Sliders (52)");
            const int before = ed->getHeight();
            if (fold) click (*fold);
            CHECK (fold != nullptr && fold->getButtonText() == "Hide Sliders");
            CHECK (ed->getHeight() > before);
            CHECK (ed->getHeight() - before <= 8 * theme::px (26) + theme::px (8));
        }
        // Legato Creator draws none of its own: open from the start, as before.
        testing::Made lc = makeJsfx (jsfxRef (spec ("legato-creator")));
        {
            testing::Shown ed (testing::openWindow (*lc));
            theme::HouseButton* fold = nullptr;
            std::vector<theme::Slider*> sliders;
            controls (*ed, sliders, fold);
            CHECK (fold != nullptr && fold->getButtonText() == "Hide Sliders");
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("family devices: EQ Drawer's bands, fitted to a drawing in its window, are what its sliders say: none lost between its window and Kalibre (0154, UAT 3 December)")
{
    // The UAT: a smile drawn, the fit made eight bands (as REAPER's EEL2 makes them
    // outside Kalibre), and five came out switched off.
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("eq-drawer")));
        CHECK (inst != nullptr);
        if (! inst) return;
        StoppedAt120 head;
        inst->setPlayHead (&head);
        inst->prepareToPlay (48000, 512);
        testing::Shown ed (testing::openWindow (*inst));
        Component screen;
        screen.setSize (2000, 1400);
        screen.addToDesktop (0);
        screen.setVisible (true);
        screen.addAndMakeVisible (*ed);
        Component* view = nullptr;
        for (auto* ch : ed->getChildren()) if (ch->getHeight() > 400) view = ch;
        CHECK (view != nullptr);
        if (! view) return;
        auto frames = [&] (int ms)
        {
            for (int t = 0; t < ms; t += 20)
            {
                MessageManager::getInstance()->runDispatchLoopUntil (20);
                AudioBuffer<float> b (2, 512);
                b.clear();
                MidiBuffer m;
                inst->processBlock (b, m);
            }
        };
        frames (600);
        const double cvx = jsfxVariable (*inst, "cvx"), cvy = jsfxVariable (*inst, "cvy"), cvw = jsfxVariable (*inst, "cvw"), cvh = jsfxVariable (*inst, "cvh");
        CHECK (cvw > 100 && cvh > 100);
        if (cvw <= 100) return;
        // The drawing: a wall at the bottom, a bass lift, a dip, a lift at the top (+24 to -36 dB down the canvas).
        auto yFor = [&] (double db) { return jmin (cvy + cvh - 3, cvy + (24.0 - db) / 60.0 * cvh); };
        auto drawn = [] (double f) { return f < 0.05 ? -36 + 40 * f / 0.05 : f < 0.22 ? 4.0 : f < 0.5 ? 4 - 7 * (f - 0.22) / 0.28 : -3 + 8 * (f - 0.5) / 0.5; };
        auto at = [&] (double f) { return juce::Point<float> (inView (*inst, cvx + 1 + f * (cvw - 3)), inView (*inst, yFor (drawn (f)))); };   // in the view's points
        auto ev = [&] (juce::Point<float> p, bool down)
        {
            return MouseEvent (Desktop::getInstance().getMainMouseSource(), p, down ? ModifierKeys (ModifierKeys::leftButtonModifier) : ModifierKeys(),
                               MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, view, view, Time::getCurrentTime(), at (0), Time::getCurrentTime(), 1, true);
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
        screen.removeChildComponent (ed.get());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
// Audio Gen (decision 0156): a drum machine of sixteen sounds, each an equation.

namespace
{
// The song playing at 120 BPM in 4/4 from its start, as the engine tells every plug-in.
struct PlayingAt120 : AudioPlayHead
{
    int64 samples = 0;
    bool playing = true;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (120.0);
        i.setTimeSignature (TimeSignature { 4, 4 });
        i.setTimeInSamples (samples);
        i.setTimeInSeconds ((double) samples / 48000.0);
        i.setPpqPosition ((double) samples / 24000.0);
        i.setIsPlaying (playing);
        return i;
    }
};

// Blocks of Audio Gen played, the first with `first`'s MIDI; both sides come back.
struct Played { std::vector<float> l, r; };
Played runGen (AudioPluginInstance& p, PlayingAt120& head, int blocks, std::function<void (MidiBuffer&)> first = {})
{
    Played out;
    AudioBuffer<float> b (2, 512);
    for (int i = 0; i < blocks; ++i)
    {
        MidiBuffer m;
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
        auto o = runGen (*inst, head, 60, [note] (MidiBuffer& m) { m.addEvent (MidiMessage::noteOn (10, note, (uint8) 120), 0); });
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
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("audio-gen")));
        CHECK (inst != nullptr);
        if (! inst) return;
        PlayingAt120 head;
        head.playing = false;
        inst->setPlayHead (&head);
        inst->prepareToPlay (48000, 512);
        testing::Shown ed (testing::openWindow (*inst));
        Component screen;
        screen.setSize (2000, 1400);
        screen.addToDesktop (0);
        screen.setVisible (true);
        screen.addAndMakeVisible (*ed);
        Component* view = nullptr;
        for (auto* ch : ed->getChildren()) if (ch->getHeight() > 400) view = ch;
        CHECK (view != nullptr);
        if (! view) return;
        auto frames = [&] (int ms)
        {
            for (int t = 0; t < ms; t += 20)
            {
                MessageManager::getInstance()->runDispatchLoopUntil (20);
                runGen (*inst, head, 1);
            }
        };
        frames (600);
        view->grabKeyboardFocus();
        view->keyPressed (KeyPress ('g', ModifierKeys(), 'g'));
        frames (600);
        const double seed = jsfxVariable (*inst, "loop_seed");
        std::printf ("    audio gen: G made loop %.0f\n", seed);
        CHECK (seed != 1.0);
        MemoryBlock saved;
        inst->getStateInformation (saved);
        screen.removeChildComponent (ed.get());

        testing::Made again = makeJsfx (jsfxRef (spec ("audio-gen")));
        CHECK (again != nullptr);
        if (! again) return;
        PlayingAt120 head2;
        head2.playing = false;
        again->setPlayHead (&head2);
        again->prepareToPlay (48000, 512);
        again->setStateInformation (saved.getData(), (int) saved.getSize());
        CHECK_EQ (jsfxVariable (*again, "loop_seed"), seed);
        // What it keeps, heard: every pad from both, the same notes in the same order
        // (its numbers go through 32 bits, as a JSFX's do in REAPER, and are tidied when read).
        for (int note = 36; note < 52; ++note)
        {
            auto hit = [note] (MidiBuffer& m) { m.addEvent (MidiMessage::noteOn (10, note, (uint8) 100), 0); };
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
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("family devices: Audio Gen listens to a drum loop dropped on its window: its tempo, and a sound on each beat (0156)")
{
    // Two bars at 120 BPM: a kick on every beat, a sine falling from 250 to 50 Hz.
    const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-audio-gen").getChildFile ("Kicks 120.wav");
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    {
        AudioBuffer<float> b (1, 192000);
        b.clear();
        for (int beat = 0; beat < 8; ++beat)
        {
            double ph = 0;
            for (int i = 0; i < 18000; ++i)
            {
                const double t = i / 48000.0;
                ph += 2 * MathConstants<double>::pi * 50 * (1 + 4 * std::exp (-t / 0.03)) / 48000.0;
                b.setSample (0, beat * 24000 + i, (float) (0.8 * std::exp (-t / 0.12) * std::sin (ph)));
            }
        }
        WavAudioFormat wav;
        std::unique_ptr<OutputStream> os (f.createOutputStream().release());
        if (auto w = wav.createWriterFor (os, AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (1).withBitsPerSample (24)))
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        testing::Made inst = makeJsfx (jsfxRef (spec ("audio-gen")));
        CHECK (inst != nullptr);
        if (! inst) return;
        PlayingAt120 head;
        head.playing = false;
        inst->setPlayHead (&head);
        inst->prepareToPlay (48000, 512);
        testing::Shown ed (testing::openWindow (*inst));
        Component screen;
        screen.setSize (2000, 1400);
        screen.addToDesktop (0);
        screen.setVisible (true);
        screen.addAndMakeVisible (*ed);
        auto* target = findChild<DragAndDropTarget> (*ed);
        Component* view = nullptr;
        for (auto* ch : ed->getChildren()) if (ch->getHeight() > 400) view = ch;
        CHECK (target != nullptr && view != nullptr);
        if (! target || ! view) return;
        auto frames = [&] (std::function<bool()> done, int ms)
        {
            const auto until = Time::getMillisecondCounter() + (uint32) ms;
            while (! done() && Time::getMillisecondCounter() < until)
            {
                MessageManager::getInstance()->runDispatchLoopUntil (20);
                runGen (*inst, head, 1);
            }
        };
        frames ([] { return false; }, 600);
        DragAndDropTarget::SourceDetails d (var ("file:" + f.getFullPathName()), nullptr, view->getBounds().getCentre());
        CHECK (target->isInterestedInDragSource (d));
        target->itemDropped (d);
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
        screen.removeChildComponent (ed.get());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("themes: the family's Lua tools follow the theme, ImGui's (Midi Catalogue) and gfx's (Orchestration Helper): dark in Kalibre's first, light in a light one")
{
    int light = 0;
    for (int i = 0; i < (int) theme::palettes().size(); ++i) if (theme::palettes()[(size_t) i].light) light = i;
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
            testing::Shown e (testing::openWindow (*inst));
            if (! e) return mean;
            e->setSize (900, 600);
            // A gfx tool draws only on screen (as the UAT found): the window shown for the test.
            e->addToDesktop (0);
            e->setVisible (true);
            for (int k = 0; k < 10; ++k) MessageManager::getInstance()->runDispatchLoopUntil (50);
            const auto im = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
            mean = 0;
            int n = 0;
            for (int y = 0; y < im.getHeight(); y += 3)
                for (int x = 0; x < im.getWidth(); x += 3, ++n) mean += im.getPixelAt (x, y).getPerceivedBrightness();
            mean /= jmax (1, n);
            auto folder = SystemStats::getEnvironmentVariable ("KALIBRE_TEST_PICTURES", {});
            if (folder.isEmpty()) folder = SystemStats::getEnvironmentVariable ("KALIBRE_OWN_PICTURES", {});   // CI keeps them
            if (folder.isNotEmpty())
            {
                const auto f = File (folder).getChildFile (String (id) + "-" + String (theme::palettes()[(size_t) palette].name).replaceCharacter (' ', '-') + ".png");
                f.deleteFile();
                FileOutputStream out (f);
                PNGImageFormat().writeImageToStream (im, out);
            }
            return mean;
        };
        const double first = look (0), lit = look (light);
        theme::usePalette (0);
        std::printf ("    %s: Midnight Yellow %.2f, %s %.2f\n", id, first, theme::palettes()[(size_t) light].name, lit);
        CHECK (first >= 0 && first < 0.35);
        CHECK (lit > 0.6);
    }
}
