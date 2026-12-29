// What the full UAT of 23 November found (decision 0133), each first as a
// test that failed.
#include "AudioFormats.h"
#include "WaitUntil.h"
#include "DeviceInstance.h"
#include "Files.h"
#include "MidiFile.h"
#include "Streams.h"
#include "Messages.h"
#include "Check.h"
#include "MadeDevice.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "PluginManager.h"
#include "Theme.h"
#include "BuiltinInstruments.h"
#include "AgentTools.h"
#include "Keys.h"
#include "MainHeld.h"   // the main view in a window of Kalibre's own (0199 layer 7, piece 8, step c)
#include "PluginMenu.h"
#include "DrumMachine.h"
#include "PatternEditors.h"
#include "DrumPadsDevice.h"
#include "DeviceRack.h"
#include "LowerZone.h"
#include "JsfxDevice.h"
#include "NoteSplitter.h"
#include "MorphProcessor.h"
#include "PianoRoll.h"
#include "NotationView.h"
#include "Arrange.h"
#include "Mixer.h"
#include "LuaTool.h"

using namespace kal;
using kf::String;
using kf::File;

namespace
{
bool has (const std::vector<kf::String>& list, const kf::String& s) { return std::find (list.begin(), list.end(), s) != list.end(); }
kf::String joined (const std::vector<kf::String>& list)
{
    kf::String s;
    for (auto& l : list) s << (s.isEmpty() ? "" : "|") << l;
    return s;
}
} // namespace


TEST ("last touched: switching to B and back, loading a preset or a state, isn't touching: the control last moved by hand stays the one automated (UAT)")
{
    // The UAT: Cutoff turned by hand, then Set B, Set A; Automate the Last
    // Touched Control made a lane for Volume, the last parameter A's state set.
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Bass");
    const Id dev = edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
    c.refresh();
    auto* inst = engine.deviceInstance (dev);
    CHECK (inst != nullptr);
    if (! inst) return;
    int cutoff = -1;
    for (int i = 0; i < inst->getParameters().size(); ++i)
        if (inst->getParameters()[i]->getName (32) == "Cutoff") cutoff = i;
    CHECK (cutoff >= 0);
    if (cutoff < 0) return;
    auto* p = inst->getParameters()[cutoff];
    p->beginChangeGesture();
    p->setValueNotifyingHost (0.3f);
    p->endChangeGesture();
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (c.lastTouched.param, cutoff);
    c.switchAB (dev);
    kf::messages::runDispatchLoopUntil (20);
    c.switchAB (dev);
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (c.lastTouched.param, cutoff);
    c.undo();
    kf::messages::runDispatchLoopUntil (20);
    CHECK_EQ (c.lastTouched.param, cutoff);
}

TEST ("keys: Home and End are named as the Mac names them, not 'home' and 'end'; forward Delete isn't shown as Delete (UAT)")
{
    Keys k;
    k.add ("a", "Stop and Go to the Start", kf::ui::Key (kf::ui::Key::home), [] {});
    k.add ("b", "Go to the End", kf::ui::Key (kf::ui::Key::end), [] {});
    k.add ("c", "Delete", kf::ui::Key (kf::ui::Key::backspace), [] {});
    k.add ("d", "Delete (Forward)", kf::ui::Key (kf::ui::Key::deleteForward), [] {});
    CHECK (k.textFor ("a") != "home" && k.textFor ("a").isNotEmpty());
    CHECK (k.textFor ("b") != "end" && k.textFor ("b").isNotEmpty());
    CHECK (k.textFor ("a").substring (0, 1) != "h");
    CHECK (k.textFor ("d") != k.textFor ("c"));
}

TEST ("agents: one note added is 'Added 1 note', not '1 notes' (UAT)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Lead");
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
    c.refresh();
    auto server = makeAgentServer (c);
    const auto reply = server->handle ("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"add_notes\",\"arguments\":{\"clip\":"
                                       + std::to_string (clip) + ",\"notes\":[{\"pitch\":60,\"start_beat\":0,\"length_beats\":1}]}}}");
    CHECK (reply.find ("Added 1 note:") != std::string::npos);
}

TEST ("top bar: with tempo changes its label 'Tempo (changes)' fits its box, not 'Tempo (chan' (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        CHECK (w->topBar().tempoLabelFits());
        c.apply ("Tempo", [] (Project& p) { p.tempo.setTempoAt (PPQ * 32, 90.0); });
        kf::messages::runDispatchLoopUntil (100);
        CHECK (w->topBar().tempoLabelFits());
    }
}

TEST ("export: a mix over full scale written in whole numbers (24-bit) says it clipped, and by how much; at 32-bit float it doesn't (UAT)")
{
    // The UAT: the mix peaked at +12 dBTP; the 24-bit WAV came out clipped,
    // and "Exported Full UAT.wav." said nothing of it.
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-uat-clip");
    folder.createDirectory();
    const auto click = folder.getChildFile ("click.wav");
    click.deleteFile();
    {
        kf::audio::Buffer<float> b (2, 48000);
        b.clear();
        b.setSample (0, 24000, 1.0f);
        b.setSample (1, 24000, 1.0f);
        kf::audio::WriterOptions options;
        options.sampleRate = 48000;
        options.numChannels = 2;
        options.bitsPerSample = 32;
        auto w = kf::audio::Writer::wav (click, options);
        w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    }
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    for (const char* name : { "One", "Two" })
    {
        const Id t = edit::addTrack (c.project, TrackKind::Track, name);
        Clip clip;
        clip.kind = Clip::Kind::Audio;
        clip.start = 0;
        clip.length = PPQ * 2;
        clip.audio.file = click.getFullPathName().toStdString();
        clip.audio.sourceLength = 1.0;
        edit::addClip (c.project, t, clip);
        c.project.track (t)->pan = 0;
    }
    c.refresh();
    Engine::RenderOptions o;
    o.start = 0;
    o.end = 1.0;
    o.tail = 0;
    o.dither = false;
    o.bitDepth = 24;
    CHECK (c.exportAudio (folder.getChildFile ("loud.wav"), o, false));
    CHECK (c.message.contains ("clip"));
    o.bitDepth = 32;
    CHECK (c.exportAudio (folder.getChildFile ("loud32.wav"), o, false));
    CHECK (! c.message.contains ("clip"));
}

TEST ("plug-in slots: with nothing scanned, a slot's menu offers Kalibre's own devices of its kind, never one that holds plug-ins itself (the musician's answer to the UAT)")
{
    PluginManager plugins;
    auto names = [] (const kf::ui::Menu& m)   // Kalibre's own menu (0199 layer 7, piece 8)
    {
        std::vector<kf::String> out;
        std::function<void (const kf::ui::Menu&)> walk = [&] (const kf::ui::Menu& x)
        {
            for (auto& item : x.items())
            {
                if (item.sub) walk (*item.sub);
                else if (! item.isHeader() && ! item.isSeparator()) out.push_back (item.text);
            }
        };
        walk (m);
        return out;
    };
    const auto instruments = names (pluginmenu::forSlot (plugins, { DeviceRole::Instrument }, [] (const PluginRef&, DeviceRole) {}));
    CHECK (has (instruments, "Kalibre Synth"));
    CHECK (has (instruments, "Kalibre Sampler"));
    CHECK (has (instruments, "Trombolese"));
    CHECK (! joined (instruments).contains ("Drum Pads"));
    CHECK (! joined (instruments).contains ("X/Y Morph"));
    CHECK (! joined (instruments).contains ("Scan for plug-ins first"));
    const auto effects = names (pluginmenu::forSlot (plugins, { DeviceRole::AudioFx }, [] (const PluginRef&, DeviceRole) {}));
    CHECK (has (effects, "Reverberator"));
    CHECK (! joined (effects).contains ("Container"));
    CHECK (! joined (effects).contains ("Multiband"));
    CHECK (! has (effects, "Kalibre Synth"));
    // And one chosen plays in a slot: Reverberator in a Container.
    PluginRef chosen;
    for (const auto& d : pluginmenu::ownDevices())
        if (d.name == "Reverberator") chosen = d.ref;
    kf::String error;   // Kalibre's text (an API move)
    CHECK (plugins.create (chosen, 48000, 512, error) != nullptr);
}

TEST ("drums: right-clicking a pad's name opens its menu, as right-clicking the row does (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        DeviceInstance d (std::make_unique<DrumMachine> (plugins));   // as the engine holds it
        auto ed = testing::heldWindow (d);   // Kalibre's own window on the screen (0199 layer 7, piece 8)
        ed->setSize (1100, 400);
        ed->showOnScreen();
        theme::HouseButton* name = testing::findIn<theme::HouseButton> (**ed, [] (theme::HouseButton& b) { return b.getButtonText() == "Kick"; });
        CHECK (name != nullptr);
        if (name)
        {
            kf::ui::Mouse e;   // a right-click
            e.position = e.screenPosition = e.downPosition = { 5.0f, 5.0f };
            e.mods = kf::ui::Modifiers (kf::ui::Modifiers::rightButton);
            e.clicks = 1;
            e.time = e.downTime = kf::time::msCounterHiRes() / 1000.0;
            name->mouseDown (e);
            // The menu comes up asynchronously: a loaded Mac runner can take a while.
            for (int i = 0; i < 40 && ! uikf::menuOpen(); ++i)
                kf::messages::runDispatchLoopUntil (25);
            CHECK (uikf::menuOpen());
            uikf::dismissMenus();
            kf::messages::runDispatchLoopUntil (50);
        }
    }
}

TEST ("drums: the pattern dragged to the timeline keeps its swing and gate, so the drum grid shows them and editing keeps them (UAT)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums");
    const Id dev = edit::addDevice (c.project, t, drumsRef(), DeviceRole::Instrument);
    c.refresh();
    auto* d = kfOf<DrumMachine> (engine.deviceInstance (dev));
    CHECK (d != nullptr);
    if (! d) return;
    auto k = d->kit();
    k.pattern.lanes[0].velocity[1] = 120;
    k.pattern.swing = 0.3;
    k.pattern.gate = 0.5;
    d->setKit (k);
    const Id made = c.dropDrumPattern (d, t, 0);
    const auto* clip = c.project.clip (made);
    CHECK (clip != nullptr);
    if (! clip) return;
    CHECK (std::abs (clip->drumsFeel.swing - 0.3) < 1.0e-9);
    CHECK (std::abs (clip->drumsFeel.gate - 0.5) < 1.0e-9);
}

TEST ("euclidean: every row's dials line up and fit, each named (Steps, Hits, Rotate) (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::Held<EuclidEditor> euclid (c);   // Kalibre's own view (0197) in a window of its own (0199 layer 7, piece 8)
        euclid.setSize (1100, euclid->preferredHeight());
        std::vector<theme::Slider*> dials;
        for (auto* ch : euclid->children())
            if (auto* s = dynamic_cast<theme::Slider*> (ch)) dials.push_back (s);
        CHECK (dials.size() >= 6);
        std::set<int> xs;
        for (auto* d : dials)
        {
            xs.insert (d->getX());
            CHECK (euclid->localBounds().contains (d->bounds()));
            CHECK (d->getHeight() == dials.front()->getHeight());
            CHECK (d->getTitle() == "Steps" || d->getTitle() == "Hits" || d->getTitle() == "Rotate");
            CHECK (d->getY() >= theme::px (16));   // room for its name over it
        }
        CHECK_EQ (xs.size(), size_t (3));   // three columns, every row the same
    }
}

TEST ("drum pads: in a short lower zone every one of the sixteen pads shown is whole, the bottom row too (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        String error;
        testing::Made inst = testing::create (plugins, drumPadsRef(), 48000, 512, error);
        CHECK (inst != nullptr);
        if (! inst) return;
        auto ed = testing::heldWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
        ed->setSize (1120, 220);
        int tiles = 0;
        for (auto* ch : (*ed)->children())
            if (ch->getWidth() >= theme::px (100) && ch->getHeight() >= theme::px (30) && ch->getHeight() < theme::px (100)
                && dynamic_cast<theme::HouseButton*> (ch) == nullptr && dynamic_cast<theme::Slider*> (ch) == nullptr)
            {
                ++tiles;
                CHECK ((*ed)->localBounds().contains (ch->bounds()));
            }
        CHECK (tiles >= 16);
    }
}

TEST ("device rack: every device's name shows over its panel: X/Y Morph, ScaleView, the Note Splitter, and one switched off (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Chords");
        c.focusTrack = t;
        Id ids[4] {};
        c.apply ("Add", [&] (Project& p)
        {
            ids[0] = edit::addDevice (p, t, scaleViewRef(), DeviceRole::MidiFx);
            ids[1] = edit::addDevice (p, t, noteSplitterRef(), DeviceRole::MidiFx);
            ids[2] = edit::addDevice (p, t, morphRef(), DeviceRole::Instrument);
        });
        const Id t2 = edit::addTrack (c.project, TrackKind::Track, "Off");
        c.apply ("Add", [&] (Project& p) { ids[3] = edit::addDevice (p, t2, synthRef(), DeviceRole::Instrument); p.device (ids[3])->active = false; });
        testing::Held<DeviceRack> rack (c);
        rack.setSize (1400, 300);
        kf::messages::runDispatchLoopUntil (50);
        for (int i = 0; i < 3; ++i) CHECK (rack->nameFits (ids[i]));
        c.focusTrack = t2;
        c.sendChangeMessage();
        kf::messages::runDispatchLoopUntil (50);
        CHECK (rack->nameFits (ids[3]));
    }
}

TEST ("modulators: an LFO's knobs are named Rate, Phase, Both Ways and Amount, over each (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Bass");
        const Id dev = edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
        c.focusTrack = t;
        c.refresh();
        auto* inst = engine.deviceInstance (dev);
        CHECK (inst != nullptr);
        if (! inst) return;
        auto* p = inst->getParameters()[0];
        p->beginChangeGesture();
        p->setValueNotifyingHost (0.4f);
        p->endChangeGesture();
        kf::messages::runDispatchLoopUntil (20);
        c.modulateLastTouched (ModKind::Lfo);
        testing::Held<DeviceRack> rack (c);
        rack.setSize (1400, 300);
        kf::messages::runDispatchLoopUntil (50);
        std::vector<kf::String> titles;
        for (auto* s : testing::allIn<theme::Slider> (*rack)) titles.push_back (s->getTitle());
        for (auto* name : { "Rate", "Phase", "Both Ways", "Amount" }) CHECK (has (titles, name));
    }
}

TEST ("sampler: in a short lower zone it lays itself out, its knobs in one row, big enough to turn, names clear of the knobs (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        String error;
        testing::Made inst = testing::create (plugins, samplerRef(), 48000, 512, error);
        CHECK (inst != nullptr);
        if (! inst) return;
        auto ed = testing::heldWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
        // As short as the rack gives it in a short zone: it takes the size, not shown smaller.
        ed->setSize (900, 170);
        CHECK_EQ ((*ed)->getHeight(), 170);
        const auto knobs = testing::allIn<theme::Slider> (**ed, true);
        const auto labels = testing::allIn<theme::Label> (**ed, true);
        CHECK (knobs.size() >= 8);
        CHECK (labels.size() >= 8);
        for (auto* k : knobs)
        {
            CHECK (k->getHeight() >= 40);   // a dial and its value
            const auto kb = testing::areaIn (**ed, *k);
            CHECK ((*ed)->localBounds().contains (kb));
            for (auto* l : labels)
                CHECK (! testing::areaIn (**ed, *l).intersects (kb));
        }
    }
}

TEST ("sampler: an Off/On knob (Loop) switches with a short drag, not two hundred points (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        String error;
        testing::Made inst = testing::create (plugins, samplerRef(), 48000, 512, error);
        CHECK (inst != nullptr);
        if (! inst) return;
        auto ed = testing::heldWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
        ed->setSize (1000, 300);
        theme::Slider* loop = nullptr;
        for (auto* s : testing::allIn<theme::Slider> (**ed)) if (s->getTitle() == "Loop") loop = s;
        CHECK (loop != nullptr);
        if (loop) CHECK (loop->getMouseDragSensitivity() <= 60);
    }
}

TEST ("ReaImGui tools: Good Idea in the rack fills its panel's height, its New Idea and Insert in reach (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Ideas");
        c.focusTrack = t;
        PluginRef goodIdea;
        for (auto& d : pluginmenu::ownDevices()) if (d.name == "Good Idea") goodIdea = d.ref;
        Id dev = 0;
        c.apply ("Add", [&] (Project& p) { dev = edit::addDevice (p, t, goodIdea, DeviceRole::MidiFx); });
        // On the screen: on the Mac a plug-in's panel waits for a window to be in.
        testing::OnScreen<DeviceRack> rack ({ 100, 100, 1400, 600 }, c);
        for (int i = 0; i < 40 && rack->editorOf (dev) == nullptr; ++i)
            kf::messages::runDispatchLoopUntil (25);
        rack->resized();
        auto* ed = rack->editorOf (dev);
        CHECK (ed != nullptr);
        if (ed) CHECK (rack->pluginArea (dev).getHeight() >= 600 - theme::px (30) - 40);
    }
}

TEST ("editor bar: at 1110 points wide (1440 with the browser open) every button shows, CC Lanes and Auto too (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Lead");
        const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
        c.refresh();
        c.selectClip (clip);
        c.zoneTab = ZoneTab::Editor;
        c.editor = EditorKind::PianoRoll;
        testing::Held<LowerZone> zone (c);
        zone.setSize (1110, 400);
        c.sendChangeMessage();
        kf::messages::runDispatchLoopUntil (50);
        zone->resized();
        int shown = 0;
        for (auto* ch : zone->children())
            if (auto* b = dynamic_cast<theme::HouseButton*> (ch); b && b->isVisible())
            {
                ++shown;
                CHECK (zone->localBounds().contains (b->bounds()));
                CHECK (b->getWidth() >= 30);   // not squeezed to nothing at the end
            }
        CHECK (shown >= 15);
    }
}

TEST ("piano roll: the lane under the notes, set to Pitch Bend, can be cleared from its menu, one undo step, other lanes kept (UAT)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Lead");
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
    auto event = [] (Tick at, EventType type, int number, int value)
    {
        MidiEvent e;
        e.tick = at; e.type = type; e.number = number; e.value = value;
        return e;
    };
    auto& evs = c.project.clip (clip)->midi.events;
    evs.push_back (event (0, EventType::PitchBend, 128, 12000));
    evs.push_back (event (PPQ, EventType::PitchBend, 128, 4000));
    evs.push_back (event (PPQ, EventType::Controller, 1, 90));
    c.refresh();
    c.selectClip (clip);
    PianoRoll roll (c);
    roll.setSize (1000, 600);
    roll.showLane (128);
    const auto steps = c.history.size();
    roll.clearLane();
    const auto& now = c.project.clip (clip)->midi.events;
    CHECK_EQ (now.size(), size_t (1));
    CHECK (now.front().type == EventType::Controller);
    CHECK_EQ (c.history.size(), steps + 1);
}

TEST ("notation: four bars fill the staff's width, not a tenth of it each (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Flute");
        const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 16);
        for (int b = 0; b < 4; ++b) edit::addNote (c.project, clip, { 0, PPQ * 4 * b, PPQ * 4, 72, 90 });
        c.refresh();
        c.selectClip (clip);
        testing::Held<NotationView> view (c);   // as the lower zone has it (0197), in a window of its own (0199 layer 7, piece 8)
        view.setSize (1400, 500);
        view->setVisible (true);   // shown, as the lower zone shows it (JUCE's snapshot drew it hidden too; Kalibre's window draws what shows)
        c.sendChangeMessage();
        kf::messages::runDispatchLoopUntil (50);
        view.snapshot();
        const float end = view->xOfTick (PPQ * 16);
        CHECK (end > 1400 * 0.75f);
        CHECK (end <= 1400.0f);
    }
}

TEST ("steps: a double-click to tie a step is one undo step, the step left on (UAT)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Line");
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
    c.grid = PPQ / 4;
    c.refresh();
    c.selectClip (clip);
    testing::Held<StepSequencer> steps (c);   // Kalibre's own view (0197) in a window of its own (0199 layer 7, piece 8)
    steps.setSize (900, 400);
    const auto cells = kf::draw::IntRect (0, 0, steps.getWidth(), steps.getHeight()).reduced (theme::px (12)).withTrimmedTop (theme::px (30));
    const kf::draw::IntPoint at (cells.getX() + cells.getWidth() * 7 / 32, cells.getCentreY());
    auto ev = [&] (int clicks)
    {
        kf::ui::Mouse e;
        e.position = e.screenPosition = e.downPosition = { (float) at.x, (float) at.y };
        e.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton);
        e.clicks = clicks;
        e.time = e.downTime = kf::time::msCounterHiRes() / 1000.0;
        return e;
    };
    auto notesOn = [&]
    {
        int n = 0;
        for (auto& note : c.project.clip (clip)->midi.notes) if (note.from == NoteFrom::Steps) ++n;
        return n;
    };
    steps->mouseDown (ev (1));
    steps->mouseUp (ev (1));
    CHECK_EQ (notesOn(), 1);
    const auto before = c.history.size();
    steps->mouseDown (ev (1));
    steps->mouseUp (ev (1));
    steps->mouseDown (ev (2));
    steps->mouseUp (ev (2));
    steps->mouseDoubleClick (ev (2));
    CHECK_EQ (notesOn(), 1);
    CHECK_EQ (c.history.size(), before + 1);
    c.undo();
    CHECK_EQ (notesOn(), 1);   // back to the step on, not tied
}

TEST ("MIDI files: a four-bar file put at beat 3 is a four-bar clip, not stretched to the next bar line (UAT)")
{
    const auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-four-bars.mid");
    tmp.deleteFile();
    {
        kf::midi::Sequence seq;
        for (int q = 0; q < 16; ++q)
        {
            seq.addEvent (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100), q * 480.0);
            seq.addEvent (kf::midi::Message::noteOff (1, 60), q * 480.0 + 470.0);
        }
        seq.updateMatchedPairs();
        kf::midi::MidiFile mf;
        mf.setTicksPerQuarterNote (480);
        mf.addTrack (seq);
        kf::FileOutputStream out (tmp);
        mf.writeTo (out);
    }
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    c.refresh();
    CHECK (c.importFile (tmp, t, PPQ * 2, {}, {}));
    const auto& clips = c.project.track (t)->clips();
    CHECK_EQ (clips.size(), size_t (1));
    if (! clips.empty())
    {
        CHECK_EQ (clips.front().start, PPQ * 2);
        CHECK_EQ (clips.front().length, PPQ * 16);
    }
}

TEST ("articulation lane: its names read at 7:1 on every articulation's colour, mint too, in every theme (UAT)")
{
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        theme::usePalette (i);
        for (std::uint32_t colour : { 0xff7FC8B6u, 0xffE3C26Fu, 0xffB892D9u, 0xff6FA8DCu, 0u })
        {
            Articulation a;
            a.colour = colour;
            CHECK (theme::contrast (PianoRoll::articulationFill (a), theme::text) >= 7.0);
        }
    }
    theme::usePalette (0);
}

TEST ("frozen tracks: the header says Frozen, and stops saying it when unfrozen (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Pad");
        c.project.track (t)->frozen = true;
        c.refresh();
        testing::Held<Arrange> arrange (c);   // in a window of Kalibre's own (0199 layer 7, piece 8)
        arrange.setSize (1200, 500);
        arrange->resized();
        auto* header = testing::findIn<TrackHeader> (*arrange, [t] (TrackHeader& h) { return h.id == t; });
        CHECK (header != nullptr);
        if (header)
        {
            CHECK_EQ (header->footnote(), String ("Frozen"));
            c.project.track (t)->frozen = false;
            CHECK (header->footnote().isEmpty());
        }
    }
}

TEST ("ruler: a marker's name at a bar line is written after the bar's number, not over it (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        edit::addTrack (c.project, TrackKind::Track, "Keys");
        Marker mk;
        mk.id = 99;
        mk.name = "B section";
        mk.tick = c.project.tempo.barStart (12);
        c.project.markers.push_back (mk);
        c.refresh();
        Arrange arrange (c);
        arrange.setSize (1200, 500);
        arrange.resized();
        arrange.timeline.startTick = 0;
        arrange.timeline.pixelsPerTick = 120.0 / (PPQ * 4);
        const auto number = arrange.barNumberArea (12);
        const auto name = arrange.markerNameArea (mk);
        CHECK (! number.isEmpty());
        CHECK (! name.isEmpty());
        CHECK (! name.intersects (number));
        CHECK (name.getX() < number.getRight() + theme::px (16));   // still beside its flag
    }
}

TEST ("themes: choosing one says so without an Undo beside it, which would undo something else (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        w->setTheme (4);
        CHECK (c.message.startsWith ("Theme: "));
        CHECK (! c.messageCanUndo);
        w->setTheme (0);
    }
}

TEST ("export: the message line counts up while the mix is written, so Kalibre isn't seen frozen (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        edit::addTrack (c.project, TrackKind::Track, "One");
        c.refresh();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        std::vector<float> seen;
        bool said = false;
        const auto shown = c.onExportProgress;
        CHECK (shown != nullptr);
        c.onExportProgress = [&] (float p)
        {
            if (shown) shown (p);
            seen.push_back (p);
            said = said || c.message.contains ("%");
        };
        Engine::RenderOptions o;
        o.start = 0;
        o.end = 4.0;
        o.tail = 0;
        const auto out = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-progress.wav");
        CHECK (c.exportAudio (out, o, false));
        CHECK (seen.size() >= 2);
        CHECK (std::is_sorted (seen.begin(), seen.end()));
        CHECK (! seen.empty() && seen.back() > 0.9f);
        CHECK (said);
        CHECK (c.message.startsWith ("Exported"));
        out.deleteFile();
    }
}

TEST ("mixer: with more tracks than fit, the Master's strip is all there, meter and all, beside the loudness (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        for (int i = 0; i < 12; ++i) edit::addTrack (c.project, TrackKind::Track, "Track " + std::to_string (i + 1));
        c.refresh();
        testing::Held<Mixer> mixer (c);   // Kalibre's own view (0197) in a window of its own (0199 layer 7, piece 8)
        mixer.setSize (1100, 300);
        mixer->resized();
        const auto master = mixer->stripShown (c.project.master.id);
        CHECK_EQ (master.getWidth(), theme::px (84));
        CHECK (master.getRight() <= mixer.getWidth() - theme::px (220));
        // A track's strip, scrolled out of sight at the far end: not all there.
        CHECK (mixer->stripShown (c.project.tracks.back().id).getWidth() < theme::px (84));
    }
}

TEST ("mixer with thousands of tracks: strips are kept when one is added; those out of sight catch up when scrolled to (0175)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        for (int i = 0; i < 60; ++i) edit::addTrack (c.project, TrackKind::Track, "Track " + std::to_string (i + 1));
        c.refresh();
        testing::Held<Mixer> mixer (c);   // Kalibre's own view (0197) in a window of its own (0199 layer 7, piece 8)
        mixer.setSize (1100, 300);
        mixer->resized();
        theme::Viewport* view = nullptr;   // Kalibre's own (0197 layer 4)
        for (auto* ch : mixer->children()) if (auto* v = dynamic_cast<theme::Viewport*> (ch)) view = v;
        CHECK (view != nullptr);
        if (! view) return;
        auto* row = view->getViewedComponent();
        auto muteOf = [] (kf::ui::View* strip) -> theme::HouseButton*
        {
            for (auto* ch : strip->children()) if (auto* b = dynamic_cast<theme::HouseButton*> (ch); b && b->getTitle() == "Mute") return b;
            return nullptr;
        };
        auto* first = row->children()[0];
        auto* far = row->children()[50];
        CHECK (muteOf (first) != nullptr && muteOf (far) != nullptr);
        if (! muteOf (first) || ! muteOf (far)) return;
        // Both muted: the one in sight shows it at once.
        const Id a = c.project.tracks[0].id, b = c.project.tracks[50].id;
        c.apply ("Mute", [&] (Project& p) { p.track (a)->mute = true; p.track (b)->mute = true; });
        kf::messages::runDispatchLoopUntil (20);
        kal::testing::waitUntil ([&] { return muteOf (first)->getToggleState(); });
        CHECK (muteOf (first)->getToggleState());
        // Scrolled to the far one: it shows it too.
        view->setViewPosition ((int) far->bounds().x, 0);
        // (Up to 3 s for CI's slow Mac, where 150 ms wasn't always enough.)
        kf::messages::runDispatchLoopUntil (150);
        for (int i = 0; i < 60 && ! muteOf (far)->getToggleState(); ++i) kf::messages::runDispatchLoopUntil (50);
        CHECK (muteOf (far)->getToggleState());
        // A track added: the strips already there are kept, not made again.
        c.addTrack (TrackKind::Track);
        kf::messages::runDispatchLoopUntil (20);
        bool kept = false;
        for (auto* ch : row->children()) kept |= ch == first;
        CHECK (kept);
        CHECK_EQ ((int) row->children().size(), 61);
    }
}

TEST ("ReaImGui tools: a script's window not on screen runs no frames, so tools in the rack don't hold up Kalibre (UAT)")
{
    theme::LookAndFeel look;
    {
        PluginRef goodIdea;
        for (auto& d : pluginmenu::ownDevices()) if (d.name == "Good Idea") goodIdea = d.ref;
        testing::Made inst = makeLuaTool (goodIdea);
        CHECK (inst != nullptr);
        if (inst)
        {
            inst->prepareToPlay (48000, 512);
            auto ed = testing::heldWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
            CHECK (*ed);
            const int first = luaToolFrames (*inst);       // the one that learns its size
            kf::messages::runDispatchLoopUntil (300);
            CHECK_EQ (luaToolFrames (*inst), first);        // not shown: none more
            ed->setSize (900, 700);
            ed->showOnScreen();
            kf::messages::runDispatchLoopUntil (1000);
            CHECK ((*ed)->isShowing());
            CHECK (luaToolFrames (*inst) > first);          // shown: it draws
            ed.reset();
            inst->releaseResources();
        }
    }
}

TEST ("steps: Random on a bass track writes its tune down where the bass plays, not in octave 4 (UAT)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Bass");
    const Id played = edit::addMidiClip (c.project, t, 0, PPQ * 4);
    for (int p : { 33, 36, 40, 31, 33, 28 }) edit::addNote (c.project, played, { 0, 0, PPQ / 2, p, 100 });
    const Id fresh = edit::addMidiClip (c.project, t, PPQ * 4, PPQ * 4);
    c.grid = PPQ / 4;
    c.refresh();
    c.selectClip (fresh);
    testing::Held<StepSequencer> steps (c);   // Kalibre's own view (0197) in a window of its own (0199 layer 7, piece 8)
    steps.setSize (900, 400);
    for (auto* ch : steps->children())
        if (auto* b = dynamic_cast<theme::HouseButton*> (ch); b && b->getButtonText() == "Random") b->triggerClick();
    kf::messages::runDispatchLoopUntil (50);
    std::vector<int> pitches;
    for (auto& n : c.project.clip (fresh)->midi.notes) if (n.from == NoteFrom::Steps) pitches.push_back (n.pitch);
    CHECK (! pitches.empty());
    if (! pitches.empty())
    {
        std::sort (pitches.begin(), pitches.end());
        CHECK (std::abs (pitches[pitches.size() / 2] - 33) <= 6);
    }
}

namespace
{
// A sound card running at a rate, never started: what a song's devices are got ready for.
struct CardAt final : kf::audio::Device
{
    explicit CardAt (double r) : kf::audio::Device ("Fake", "Fake"), rate (r) {}
    double rate;
    std::vector<String> getOutputChannelNames() override { return { "1", "2" }; }
    std::vector<String> getInputChannelNames() override { return {}; }
    std::vector<double> getAvailableSampleRates() override { return { 44100, 48000, 96000 }; }
    std::vector<int> getAvailableBufferSizes() override { return { 512 }; }
    int getDefaultBufferSize() override { return 512; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return false; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};
} // namespace

TEST ("UAT 22 December: a song just opened isn't Edited, whatever rate the sound card runs at (Kalibre Drums and Drum Pads read their samples again at the new rate, and said they'd changed)")
{
    for (const auto& ref : { drumsRef(), drumPadsRef(), samplerRef() })
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        CardAt first (48000);
        engine.audioDeviceAboutToStart (&first);
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums");
        c.apply ("Add", [&] (Project& p) { edit::addDevice (p, t, ref, DeviceRole::Instrument); });
        kf::messages::runDispatchLoopUntil (50);
        const auto song = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-uat-edited.kalibre");
        c.file = song;
        CHECK (c.save());
        for (const double rate : { 44100.0, 96000.0, 48000.0 })
        {
            CHECK (c.open (song));
            CHECK (! c.dirty);
            CardAt card (rate);
            engine.audioDeviceAboutToStart (&card);
            kf::messages::runDispatchLoopUntil (100);
            if (c.dirty) std::printf ("    %s, %.0f Hz: Edited\n", ref.name.c_str(), rate);
            CHECK (! c.dirty);
        }
        song.deleteFile();
        engine.audioDeviceStopped();
    }
}

TEST ("UAT 22 December: an agent asking export_mix for a kind Kalibre doesn't write (Ogg, Opus) is told so, and nothing's written (it got a WAV called .ogg, and was told it worked)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const auto server = makeAgentServer (c);
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-uat-agents");
    folder.deleteRecursively();
    for (const char* name : { "Mix.ogg", "Mix.opus", "Mix.m4a", "Mix" })
    {
        const auto f = folder.getChildFile (name);
        const auto answer = nlohmann::json::parse (server->handle (nlohmann::json { { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "tools/call" },
            { "params", { { "name", "export_mix" }, { "arguments", { { "file", f.getFullPathName().toStdString() } } } } } }.dump()));
        CHECK (answer["result"].value ("isError", false));
        const auto words = answer["result"]["content"][0]["text"].get<std::string>();
        CHECK (words.find ("WAV, AIFF, FLAC or MP3") != std::string::npos);
        CHECK (! f.exists());
    }
    CHECK (! folder.exists());
    folder.deleteRecursively();
}
