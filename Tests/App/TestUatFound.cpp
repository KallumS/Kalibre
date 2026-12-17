// What the full UAT of 23 November found (decision 0133), each first as a
// test that failed.
#include "OwnProcessor.h"
#include "Check.h"
#include "MadeDevice.h"
#include "UiJuce.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "PluginManager.h"
#include "Theme.h"
#include "BuiltinInstruments.h"
#include "AgentTools.h"
#include "Keys.h"
#include "MainComponent.h"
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
using namespace juce;

TEST ("questions: a question with a field to type in has the field ready, its text chosen, so typing replaces it and no key reaches the shortcuts (UAT)")
{
    // The UAT: Rename the Section opened, "Verse" was typed, and its letters
    // went to the window: S soloed a track, R started recording.
    Component host;
    host.setSize (800, 600);
    host.addToDesktop (0);
    host.setVisible (true);
    ui::setHost (&host);

    auto* w = new AlertWindow ("Rename the Section", {}, MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", "Section 1");
    w->addButton ("Rename", 1);
    w->addButton ("Cancel", 0);
    ui::present (w, ModalCallbackFunction::create ([] (int) {}), true);
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    auto* field = w->getTextEditor ("name");
    CHECK (field != nullptr);
    if (field != nullptr)
    {
        CHECK (field->hasKeyboardFocus (false));
        CHECK_EQ (field->getHighlightedText(), String ("Section 1"));
    }
    w->exitModalState (0);
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    ui::setHost (nullptr);
    host.removeFromDesktop();
}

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
    auto* inst = engine.instance (dev);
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
    MessageManager::getInstance()->runDispatchLoopUntil (20);
    CHECK_EQ (c.lastTouched.param, cutoff);
    c.switchAB (dev);
    MessageManager::getInstance()->runDispatchLoopUntil (20);
    c.switchAB (dev);
    MessageManager::getInstance()->runDispatchLoopUntil (20);
    CHECK_EQ (c.lastTouched.param, cutoff);
    c.undo();
    MessageManager::getInstance()->runDispatchLoopUntil (20);
    CHECK_EQ (c.lastTouched.param, cutoff);
}

TEST ("keys: Home and End are named as the Mac names them, not 'home' and 'end'; forward Delete isn't shown as Delete (UAT)")
{
    Keys k;
    k.add ("a", "Stop and Go to the Start", uikf::toKf (KeyPress (KeyPress::homeKey)), [] {});
    k.add ("b", "Go to the End", uikf::toKf (KeyPress (KeyPress::endKey)), [] {});
    k.add ("c", "Delete", uikf::toKf (KeyPress (KeyPress::backspaceKey)), [] {});
    k.add ("d", "Delete (Forward)", uikf::toKf (KeyPress (KeyPress::deleteKey)), [] {});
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
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        MainComponent w (c);
        w.setSize (1440, 900);
        CHECK (w->topBar().tempoLabelFits());
        c.apply ("Tempo", [] (Project& p) { p.tempo.setTempoAt (PPQ * 32, 90.0); });
        MessageManager::getInstance()->runDispatchLoopUntil (100);
        CHECK (w->topBar().tempoLabelFits());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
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
        AudioBuffer<float> b (2, 48000);
        b.clear();
        b.setSample (0, 24000, 1.0f);
        b.setSample (1, 24000, 1.0f);
        WavAudioFormat wav;
        std::unique_ptr<OutputStream> os (click.createOutputStream().release());
        auto w = wav.createWriterFor (os, AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (32));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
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
    auto names = [] (const PopupMenu& m)
    {
        StringArray out;
        std::function<void (const PopupMenu&)> walk = [&] (const PopupMenu& x)
        {
            for (PopupMenu::MenuItemIterator it (x); it.next();)
            {
                if (it.getItem().subMenu) walk (*it.getItem().subMenu);
                else if (! it.getItem().isSectionHeader && ! it.getItem().isSeparator) out.add (it.getItem().text);
            }
        };
        walk (m);
        return out;
    };
    const auto instruments = names (uikf::toJuce (pluginmenu::forSlot (plugins, { DeviceRole::Instrument }, [] (const PluginRef&, DeviceRole) {})));
    CHECK (instruments.contains ("Kalibre Synth"));
    CHECK (instruments.contains ("Kalibre Sampler"));
    CHECK (instruments.contains ("Trombolese"));
    CHECK (! instruments.joinIntoString ("|").contains ("Drum Pads"));
    CHECK (! instruments.joinIntoString ("|").contains ("X/Y Morph"));
    CHECK (! instruments.joinIntoString ("|").contains ("Scan for plug-ins first"));
    const auto effects = names (uikf::toJuce (pluginmenu::forSlot (plugins, { DeviceRole::AudioFx }, [] (const PluginRef&, DeviceRole) {})));
    CHECK (effects.contains ("Reverberator"));
    CHECK (! effects.joinIntoString ("|").contains ("Container"));
    CHECK (! effects.joinIntoString ("|").contains ("Multiband"));
    CHECK (! effects.contains ("Kalibre Synth"));
    // And one chosen plays in a slot: Reverberator in a Container.
    PluginRef chosen;
    for (const auto& d : pluginmenu::ownDevices())
        if (d.name == "Reverberator") chosen = d.ref;
    String error;
    CHECK (plugins.create (chosen, 48000, 512, error) != nullptr);
}

TEST ("drums: right-clicking a pad's name opens its menu, as right-clicking the row does (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        OwnProcessor d (std::make_unique<DrumMachine> (plugins));   // as the engine holds it
        std::unique_ptr<AudioProcessorEditor> ed (d.createEditor());
        ed->setSize (1100, 400);
        ed->addToDesktop (0);
        ed->setVisible (true);
        theme::HouseButton* name = nullptr;
        std::function<void (Component&)> find = [&] (Component& in)
        {
            for (auto* ch : in.getChildren())
            {
                if (auto* b = uikf::viewIn<theme::HouseButton> (ch); b && b->getButtonText() == "Kick" && ! name) name = b;
                find (*ch);
            }
        };
        find (*ed);
        CHECK (name != nullptr);
        if (name)
        {
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), { 5.0f, 5.0f },
                                ModifierKeys (ModifierKeys::rightButtonModifier | ModifierKeys::popupMenuClickModifier),
                                MouseInputSource::defaultPressure, 0, 0, 0, 0, uikf::componentOf (*name), uikf::componentOf (*name), Time::getCurrentTime(), { 5.0f, 5.0f },
                                Time::getCurrentTime(), 1, false);
            uikf::componentOf (*name)->mouseDown (e);
            // The menu comes up asynchronously: a loaded Mac runner can take a while.
            for (int i = 0; i < 40 && ! uikf::menuOpen(); ++i)
                MessageManager::getInstance()->runDispatchLoopUntil (25);
            CHECK (uikf::menuOpen());
            uikf::dismissMenus();
            MessageManager::getInstance()->runDispatchLoopUntil (50);
        }
        d.editorBeingDeleted (ed.get());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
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
    auto* d = kfOf<DrumMachine> (engine.instance (dev));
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
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        uikf::Carried<EuclidEditor> euclid (c);   // Kalibre's own view (0197)
        euclid.setSize (1100, euclid->preferredHeight());
        std::vector<theme::Slider*> dials;
        for (auto* ch : euclid.getChildren())
            if (auto* s = uikf::viewIn<theme::Slider> (ch)) dials.push_back (s);
        CHECK (dials.size() >= 6);
        std::set<int> xs;
        for (auto* d : dials)
        {
            xs.insert (d->getX());
            CHECK (euclid.getLocalBounds().contains (uikf::toJuce (d->getBounds())));
            CHECK (d->getHeight() == dials.front()->getHeight());
            CHECK (d->getTitle() == "Steps" || d->getTitle() == "Hits" || d->getTitle() == "Rotate");
            CHECK (d->getY() >= theme::px (16));   // room for its name over it
        }
        CHECK_EQ (xs.size(), size_t (3));   // three columns, every row the same
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("drum pads: in a short lower zone every one of the sixteen pads shown is whole, the bottom row too (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        String error;
        testing::Made inst = testing::create (plugins, drumPadsRef(), 48000, 512, error);
        CHECK (inst != nullptr);
        if (! inst) return;
        std::unique_ptr<AudioProcessorEditor> ed (inst->createEditorIfNeeded());
        ed->setSize (1120, 220);
        int tiles = 0;
        for (auto* ch : ed->getChildren())
            if (ch->getWidth() >= theme::px (100) && ch->getHeight() >= theme::px (30) && ch->getHeight() < theme::px (100)
                && uikf::viewIn<theme::HouseButton> (ch) == nullptr && uikf::viewIn<theme::Slider> (ch) == nullptr)
            {
                ++tiles;
                CHECK (ed->getLocalBounds().contains (ch->getBounds()));
            }
        CHECK (tiles >= 16);
        inst->editorBeingDeleted (ed.get());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("device rack: every device's name shows over its panel: X/Y Morph, ScaleView, the Note Splitter, and one switched off (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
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
        uikf::Carried<DeviceRack> rack (c);
        rack.setSize (1400, 300);
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        for (int i = 0; i < 3; ++i) CHECK (rack->nameFits (ids[i]));
        c.focusTrack = t2;
        c.sendChangeMessage();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (rack->nameFits (ids[3]));
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("modulators: an LFO's knobs are named Rate, Phase, Both Ways and Amount, over each (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Bass");
        const Id dev = edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
        c.focusTrack = t;
        c.refresh();
        auto* inst = engine.instance (dev);
        CHECK (inst != nullptr);
        if (! inst) return;
        auto* p = inst->getParameters()[0];
        p->beginChangeGesture();
        p->setValueNotifyingHost (0.4f);
        p->endChangeGesture();
        MessageManager::getInstance()->runDispatchLoopUntil (20);
        c.modulateLastTouched (ModKind::Lfo);
        uikf::Carried<DeviceRack> rack (c);
        rack.setSize (1400, 300);
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        StringArray titles;
        std::function<void (Component&)> find = [&] (Component& in)
        {
            for (auto* ch : in.getChildren())
            {
                if (auto* s = uikf::viewIn<theme::Slider> (ch)) titles.add (toJuce (s->getTitle()));
                find (*ch);
            }
        };
        find (rack);
        for (auto* name : { "Rate", "Phase", "Both Ways", "Amount" }) CHECK (titles.contains (name));
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("sampler: in a short lower zone it lays itself out, its knobs in one row, big enough to turn, names clear of the knobs (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        String error;
        testing::Made inst = testing::create (plugins, samplerRef(), 48000, 512, error);
        CHECK (inst != nullptr);
        if (! inst) return;
        std::unique_ptr<AudioProcessorEditor> ed (inst->createEditorIfNeeded());
        // As short as the rack gives it in a short zone: it takes the size, not shown smaller.
        ed->setSize (900, 170);
        CHECK_EQ (ed->getHeight(), 170);
        std::vector<theme::Slider*> knobs;
        std::vector<Component*> labels;   // their carriers (Kalibre's own, 0197)
        std::function<void (Component&)> find = [&] (Component& in)
        {
            for (auto* ch : in.getChildren())
            {
                if (! ch->isVisible()) continue;
                if (auto* s = uikf::viewIn<theme::Slider> (ch)) knobs.push_back (s);
                if (uikf::viewIn<theme::Label> (ch) != nullptr) labels.push_back (ch);
                find (*ch);
            }
        };
        find (*ed);
        CHECK (knobs.size() >= 8);
        CHECK (labels.size() >= 8);
        for (auto* k : knobs)
        {
            CHECK (k->getHeight() >= 40);   // a dial and its value
            const auto kb = ed->getLocalArea (uikf::componentOf (*k)->getParentComponent(), uikf::toJuce (k->getBounds()));
            CHECK (ed->getLocalBounds().contains (kb));
            for (auto* l : labels)
                CHECK (! ed->getLocalArea (l->getParentComponent(), l->getBounds()).intersects (kb));
        }
        inst->editorBeingDeleted (ed.get());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("sampler: an Off/On knob (Loop) switches with a short drag, not two hundred points (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        String error;
        testing::Made inst = testing::create (plugins, samplerRef(), 48000, 512, error);
        CHECK (inst != nullptr);
        if (! inst) return;
        std::unique_ptr<AudioProcessorEditor> ed (inst->createEditorIfNeeded());
        ed->setSize (1000, 300);
        theme::Slider* loop = nullptr;
        std::function<void (Component&)> find = [&] (Component& in)
        {
            for (auto* ch : in.getChildren())
            {
                if (auto* s = uikf::viewIn<theme::Slider> (ch); s && s->getTitle() == "Loop") loop = s;
                find (*ch);
            }
        };
        find (*ed);
        CHECK (loop != nullptr);
        if (loop) CHECK (loop->getMouseDragSensitivity() <= 60);
        inst->editorBeingDeleted (ed.get());
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("ReaImGui tools: Good Idea in the rack fills its panel's height, its New Idea and Insert in reach (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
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
        Component host;
        host.setSize (1400, 600);
        uikf::Carried<DeviceRack> rack (c);
        host.addAndMakeVisible (rack);
        rack.setBounds (0, 0, 1400, 600);
        host.addToDesktop (0);
        host.setVisible (true);
        for (int i = 0; i < 40 && rack->editorOf (dev) == nullptr; ++i)
            MessageManager::getInstance()->runDispatchLoopUntil (25);
        rack->resized();
        auto* ed = rack->editorOf (dev);
        CHECK (ed != nullptr);
        if (ed) CHECK (rack->pluginArea (dev).getHeight() >= 600 - theme::px (30) - 40);
        host.removeFromDesktop();
        host.removeChildComponent (&rack);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("editor bar: at 1110 points wide (1440 with the browser open) every button shows, CC Lanes and Auto too (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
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
        uikf::Carried<LowerZone> zone (c);
        zone.setSize (1110, 400);
        c.sendChangeMessage();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        zone->resized();
        int shown = 0;
        for (auto* ch : zone.getChildren())
            if (auto* b = uikf::viewIn<theme::HouseButton> (ch); b && b->isVisible())
            {
                ++shown;
                CHECK (zone.getLocalBounds().contains (uikf::toJuce (b->getBounds())));
                CHECK (b->getWidth() >= 30);   // not squeezed to nothing at the end
            }
        CHECK (shown >= 15);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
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
    LookAndFeel::setDefaultLookAndFeel (&look);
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
        uikf::Carried<NotationView> view (c);   // on screen as the lower zone has it (0197)
        view.setSize (1400, 500);
        c.sendChangeMessage();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        view.createComponentSnapshot (view.getLocalBounds());
        const float end = view->xOfTick (PPQ * 16);
        CHECK (end > 1400 * 0.75f);
        CHECK (end <= 1400.0f);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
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
    uikf::Carried<StepSequencer> steps (c);   // Kalibre's own view (0197)
    steps.setSize (900, 400);
    const auto cells = steps.getLocalBounds().reduced (theme::px (12)).withTrimmedTop (theme::px (30));
    const Point<int> at (cells.getX() + cells.getWidth() * 7 / 32, cells.getCentreY());
    auto ev = [&] (int clicks)
    {
        return MouseEvent (Desktop::getInstance().getMainMouseSource(), at.toFloat(), ModifierKeys (ModifierKeys::leftButtonModifier),
                           MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &steps, &steps, Time::getCurrentTime(),
                           at.toFloat(), Time::getCurrentTime(), clicks, false);
    };
    auto notesOn = [&]
    {
        int n = 0;
        for (auto& note : c.project.clip (clip)->midi.notes) if (note.from == NoteFrom::Steps) ++n;
        return n;
    };
    steps.mouseDown (ev (1));
    steps.mouseUp (ev (1));
    CHECK_EQ (notesOn(), 1);
    const auto before = c.history.size();
    steps.mouseDown (ev (1));
    steps.mouseUp (ev (1));
    steps.mouseDown (ev (2));
    steps.mouseUp (ev (2));
    steps.mouseDoubleClick (ev (2));
    CHECK_EQ (notesOn(), 1);
    CHECK_EQ (c.history.size(), before + 1);
    c.undo();
    CHECK_EQ (notesOn(), 1);   // back to the step on, not tied
}

TEST ("MIDI files: a four-bar file put at beat 3 is a four-bar clip, not stretched to the next bar line (UAT)")
{
    TemporaryFile tmp (".mid");
    {
        MidiMessageSequence seq;
        for (int q = 0; q < 16; ++q)
        {
            seq.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), q * 480.0);
            seq.addEvent (MidiMessage::noteOff (1, 60), q * 480.0 + 470.0);
        }
        seq.updateMatchedPairs();
        MidiFile mf;
        mf.setTicksPerQuarterNote (480);
        mf.addTrack (seq);
        FileOutputStream out (tmp.getFile());
        mf.writeTo (out);
    }
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    c.refresh();
    CHECK (c.importFile (tmp.getFile(), t, PPQ * 2, {}, {}));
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
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Pad");
        c.project.track (t)->frozen = true;
        c.refresh();
        uikf::Carried<Arrange> arrange (c);
        arrange.setSize (1200, 500);
        arrange.resized();
        uikf::JuceView* header = nullptr;
        std::function<void (Component&)> find = [&] (Component& comp)
        {
            for (auto* ch : comp.getChildren())
            {
                if (auto* h = dynamic_cast<uikf::JuceView*> (ch); h && uikf::viewIn<TrackHeader> (h) != nullptr && uikf::viewIn<TrackHeader> (h)->id == t) header = h;
                else find (*ch);
            }
        };
        find (arrange);
        CHECK (header != nullptr);
        if (header)
        {
            CHECK_EQ (uikf::viewIn<TrackHeader> (header)->footnote(), String ("Frozen"));
            c.project.track (t)->frozen = false;
            CHECK (uikf::viewIn<TrackHeader> (header)->footnote().isEmpty());
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("ruler: a marker's name at a bar line is written after the bar's number, not over it (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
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
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("themes: choosing one says so without an Undo beside it, which would undo something else (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        MainComponent w (c);
        w.setSize (1440, 900);
        w->setTheme (4);
        CHECK (c.message.startsWith ("Theme: "));
        CHECK (! c.messageCanUndo);
        w->setTheme (0);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("export: the message line counts up while the mix is written, so Kalibre isn't seen frozen (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        edit::addTrack (c.project, TrackKind::Track, "One");
        c.refresh();
        MainComponent w (c);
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
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("mixer: with more tracks than fit, the Master's strip is all there, meter and all, beside the loudness (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        for (int i = 0; i < 12; ++i) edit::addTrack (c.project, TrackKind::Track, "Track " + std::to_string (i + 1));
        c.refresh();
        uikf::Carried<Mixer> mixer (c);   // Kalibre's own view (0197)
        mixer.setSize (1100, 300);
        mixer.resized();
        const auto master = mixer->stripShown (c.project.master.id);
        CHECK_EQ (master.getWidth(), theme::px (84));
        CHECK (master.getRight() <= mixer.getWidth() - theme::px (220));
        // A track's strip, scrolled out of sight at the far end: not all there.
        CHECK (mixer->stripShown (c.project.tracks.back().id).getWidth() < theme::px (84));
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("mixer with thousands of tracks: strips are kept when one is added; those out of sight catch up when scrolled to (0175)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        for (int i = 0; i < 60; ++i) edit::addTrack (c.project, TrackKind::Track, "Track " + std::to_string (i + 1));
        c.refresh();
        uikf::Carried<Mixer> mixer (c);   // Kalibre's own view (0197)
        mixer.setSize (1100, 300);
        mixer.resized();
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
        MessageManager::getInstance()->runDispatchLoopUntil (20);
        CHECK (muteOf (first)->getToggleState());
        // Scrolled to the far one: it shows it too.
        view->setViewPosition ((int) far->bounds().x, 0);
        // (Up to 3 s for CI's slow Mac, where 150 ms wasn't always enough.)
        MessageManager::getInstance()->runDispatchLoopUntil (150);
        for (int i = 0; i < 60 && ! muteOf (far)->getToggleState(); ++i) MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (muteOf (far)->getToggleState());
        // A track added: the strips already there are kept, not made again.
        c.addTrack (TrackKind::Track);
        MessageManager::getInstance()->runDispatchLoopUntil (20);
        bool kept = false;
        for (auto* ch : row->children()) kept |= ch == first;
        CHECK (kept);
        CHECK_EQ ((int) row->children().size(), 61);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("ReaImGui tools: a script's window not on screen runs no frames, so tools in the rack don't hold up Kalibre (UAT)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginRef goodIdea;
        for (auto& d : pluginmenu::ownDevices()) if (d.name == "Good Idea") goodIdea = d.ref;
        testing::Made inst = makeLuaTool (goodIdea);
        CHECK (inst != nullptr);
        if (inst)
        {
            inst->prepareToPlay (48000, 512);
            std::unique_ptr<AudioProcessorEditor> ed (inst->createEditorIfNeeded());
            CHECK (ed != nullptr);
            const int first = luaToolFrames (*inst);       // the one that learns its size
            MessageManager::getInstance()->runDispatchLoopUntil (300);
            CHECK_EQ (luaToolFrames (*inst), first);        // not shown: none more
            Component host;
            host.setSize (900, 700);
            host.addAndMakeVisible (*ed);
            host.addToDesktop (0);
            host.setVisible (true);
            MessageManager::getInstance()->runDispatchLoopUntil (1000);
            CHECK (ed->isShowing());
            CHECK (luaToolFrames (*inst) > first);          // shown: it draws
            host.removeChildComponent (ed.get());
            inst->editorBeingDeleted (ed.get());
            ed.reset();
            inst->releaseResources();
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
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
    uikf::Carried<StepSequencer> steps (c);   // Kalibre's own view (0197)
    steps.setSize (900, 400);
    for (auto* ch : steps.getChildren())
        if (auto* b = uikf::viewIn<theme::HouseButton> (ch); b && b->getButtonText() == "Random") b->triggerClick();
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    std::vector<int> pitches;
    for (auto& n : c.project.clip (fresh)->midi.notes) if (n.from == NoteFrom::Steps) pitches.push_back (n.pitch);
    CHECK (! pitches.empty());
    if (! pitches.empty())
    {
        std::sort (pitches.begin(), pitches.end());
        CHECK (std::abs (pitches[pitches.size() / 2] - 33) <= 6);
    }
}
