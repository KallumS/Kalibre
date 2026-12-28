// The user guide's pictures of the orchestral tools (0157 to 0178), the harmony
// lane, a plug-in's window buttons and the menus they're chosen from: an
// orchestral sketch, eight bars in D minor, and two small songs, drawn by
// KalibreRender. Taken by hand in the real app until 24 December.
// Included by RenderWindow.cpp alone, after its Shown, RenderDevice and playFor.
#pragma once

#include "DrawnMenu.h"
#include "NoteSelect.h"
#include "QuestionView.h"
#include "TrackPresets.h"

namespace
{
// A plug-in with a window of its own, for the pictures of the buttons over one:
// blue, a light square in it.
struct Painter : public kf::plugins::Plugin
{
    explicit Painter (kf::plugins::Description d) : desc (std::move (d)) {}
    kf::plugins::Description describePlugin() const override { return desc; }
    kf::String getName() const override { return desc.name; }
    Layout layout() const override { Layout l; l.inputs = 0; l.outputs = 2; l.outputOnAtFirst = true; return l; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool hasWindow() const override { return true; }
    struct Panel : public DevicePanel
    {
        explicit Panel (DeviceInstance& p) : DevicePanel (p) { setSize (320, 200); }
        void paint (kf::draw::Canvas& g) override
        {
            g.setColour (kf::draw::Colour (0xff2a7fd4));
            g.fillAll();
            g.setColour (kf::draw::Colour (0xfff0e0a0));
            g.fillRect (getLocalBounds().reduced (100, 60).toFloat());
        }
    };
    kf::plugins::Description desc;
};

struct PainterFormat : public PluginFormat
{
    static kf::plugins::Description painter()
    {
        kf::plugins::Description d;
        d.name = "Painter"; d.manufacturerName = "Kalibre"; d.pluginFormatName = "Fake"; d.fileOrIdentifier = "fake:Painter";
        d.uniqueId = d.deprecatedUid = d.name.hashCode();
        d.isInstrument = true; d.numOutputChannels = 2;
        return d;
    }
    kf::String getName() const override { return "Fake"; }
    std::vector<kf::String> findAll() override { return { "fake:Painter" }; }
    std::vector<kf::plugins::Description> describe (const kf::String&) override { return { painter() }; }
    kf::String nameOf (const kf::String&) override { return "Painter"; }
    bool stillExists (const kf::plugins::Description&) override { return true; }
    std::unique_ptr<DeviceInstance> create (const kf::plugins::Description& d, double, int, kf::String&) override
    {
        return std::make_unique<DeviceInstance> (std::make_unique<Painter> (d));
    }
};

inline void addPainterFormat()
{
    PluginManager::extraFormats() = [] (PluginFormats& formats) { formats.push_back (std::make_unique<PainterFormat>()); };
    DeviceInstance::setPanel<Painter> ([] (DeviceInstance& held, Painter&) -> DevicePanel* { return new Painter::Panel (held); });
}

// An orchestral sketch: woodwinds, brass and strings in folders, eight bars, chords typed.
struct Sketch
{
    Id flute = 0, horn = 0, violins = 0, violas = 0, celli = 0, lead = 0, hall = 0;
    Id tune = 0, chordsClip = 0, pad = 0, high = 0;
};

inline Sketch orchestralSketch (Project& p, bool folders, bool music)
{
    Sketch s;
    p.name = "Sketch";
    p.tempo.setTempoAt (0, 84);
    p.scale.root = 3;    // D
    p.scale.scale = 1;   // Minor (Natural)
    p.loop = { 0, PPQ * 32, true };
    Id winds = 0, brass = 0, strings = 0;
    if (folders) winds = edit::addTrack (p, TrackKind::Folder, "Woodwinds");
    s.flute = edit::addTrack (p, TrackKind::Track, "Flute", 0, winds);
    if (folders) brass = edit::addTrack (p, TrackKind::Folder, "Brass");
    s.horn = edit::addTrack (p, TrackKind::Track, "Horn", 0, brass);
    if (folders) strings = edit::addTrack (p, TrackKind::Folder, "Strings");
    s.violins = edit::addTrack (p, TrackKind::Track, "Violins 1", 0, strings);
    s.violas = edit::addTrack (p, TrackKind::Track, "Violas", 0, strings);
    s.celli = edit::addTrack (p, TrackKind::Track, "Celli", 0, strings);
    s.lead = edit::addTrack (p, TrackKind::Track, "Lead");
    s.hall = edit::addTrack (p, TrackKind::Return, "Hall");
    const std::pair<Id, unsigned> colours[] { { s.flute, 0xff9DCB7A }, { s.horn, 0xffE3C26F }, { s.violins, 0xff6FA8DC }, { s.violas, 0xffB892D9 },
                                              { s.celli, 0xffE07A86 }, { s.lead, 0xff7FC8B6 } };
    for (auto [t, colour] : colours)
    {
        p.track (t)->colour = colour;
        p.track (t)->delayMs = -40;
        edit::addSend (p, t, s.hall, -12);
    }
    edit::addDevice (p, s.lead, synthRef(), DeviceRole::Instrument);
    if (! music) return s;

    const char* names[8] { "Dm", "Bb", "F/A", "A7", "Dm", "Gm", "Bb", "A7" };
    const int voicing[8][3] { { 53, 57, 62 }, { 53, 58, 62 }, { 53, 57, 60 }, { 52, 55, 61 }, { 53, 57, 62 }, { 58, 62, 67 }, { 50, 58, 65 }, { 52, 57, 61 } };
    const int bass[8] { 38, 46, 45, 45, 38, 43, 46, 45 };
    for (int b = 0; b < 8; ++b) chords::type (p, b * PPQ * 4, (b + 1) * PPQ * 4, names[b]);
    struct Step { double beat, length; int pitch; };
    const Step line[] { { 0, 2, 69 }, { 2, 1, 65 }, { 3, 1, 64 }, { 4, 4, 62 }, { 8, 2, 65 }, { 10, 1, 64 }, { 11, 1, 65 }, { 12, 4, 64 },
                        { 16, 2, 69 }, { 18, 1, 74 }, { 19, 1, 72 }, { 20, 4, 70 }, { 24, 2, 74 }, { 26, 1, 72 }, { 27, 1, 70 }, { 28, 4, 69 } };
    auto put = [&] (Id clip, double beat, double length, int pitch, int velocity)
    {
        Note n; n.start = (Tick) (beat * PPQ); n.length = (Tick) (length * PPQ) - PPQ / 16; n.pitch = pitch; n.velocity = velocity;
        edit::addNote (p, clip, n);
    };
    s.tune = edit::addMidiClip (p, s.violins, 0, PPQ * 32);
    p.clip (s.tune)->name = "Tune";
    for (auto& n : line) put (s.tune, n.beat, n.length, n.pitch, 84);
    s.high = edit::addMidiClip (p, s.flute, PPQ * 16, PPQ * 16);
    p.clip (s.high)->name = "Tune 8va";
    for (auto& n : line) if (n.beat >= 16) put (s.high, n.beat - 16, n.length, n.pitch + 12, 72);
    s.chordsClip = edit::addMidiClip (p, s.violas, 0, PPQ * 32);
    p.clip (s.chordsClip)->name = "Chords";
    s.pad = edit::addMidiClip (p, s.horn, PPQ * 16, PPQ * 16);
    p.clip (s.pad)->name = "Pad";
    const Id low = edit::addMidiClip (p, s.celli, 0, PPQ * 32);
    p.clip (low)->name = "Bass";
    for (int b = 0; b < 8; ++b)
    {
        for (int v : voicing[b]) put (s.chordsClip, b * 4, 4, v, 70);
        put (low, b * 4, 4, bass[b], 80);
    }
    const int horns[4] { 57, 55, 58, 57 };
    for (int b = 0; b < 4; ++b) put (s.pad, b * 4, 4, horns[b], 70);
    p.track (s.violins)->ccLanes = { 1 };
    // A swell: pp, ff at bar 5, pp.
    for (int i = 0; i <= 128; ++i)
    {
        const double x = std::abs ((double) i / 64.0 - 1.0);
        p.clip (s.tune)->midi.events.push_back ({ (Tick) (i * PPQ / 4), EventType::Controller, 0, 1, (int) (118 - 100 * x) });
    }
    return s;
}

// A menu as Kalibre draws it (as on Windows and Linux; the Mac's own can't be drawn
// into a picture), over the main window's picture at `at`, its top left in the window.
inline kf::draw::Image withMenu (const kf::draw::Image& under, int w, int h, const kf::ui::Menu& menu, kf::draw::Point at, float scale)
{
    using Drawn = kf::ui::DrawnMenu;
    auto was = Drawn::system();
    Drawn::System none;   // windows with no screen
    none.screenArea = [w, h] (kf::draw::Point) { return kf::draw::Rect { 0, 0, (float) w, (float) h }; };
    none.pointer = [] { return kf::draw::Point { -100, -100 }; };
    none.buttonsDown = [] { return false; };
    none.inFront = [] { return true; };
    none.now = [] { return (uint32_t) kf::time::msCounter(); };
    Drawn::setSystem (none);
    Drawn::Options o;
    o.target = { at.x, at.y, 0, 0 };
    Drawn::show (menu, o, [] (int) {});
    kf::messages::runDispatchLoopUntil (50);
    auto picture = under;
    if (auto* window = Drawn::windowOf (0))
    {
        const auto f = Drawn::frameOf (0);
        const auto drawn = kf::draw::Image::drawn (kf::roundToInt (f.w), kf::roundToInt (f.h), scale,
                                                   [&] (kf::draw::Canvas& g) { window->paint (g, { 0, 0, f.w, f.h }); });
        picture = kf::draw::Image::drawn (w, h, scale, [&] (kf::draw::Canvas& g)
        {
            g.drawPicture (under.shared(), { 0, 0, (float) w, (float) h }, 1.0f);
            g.setColour (kf::draw::Colour (0x60000000u));
            g.fillRect ({ f.x - 2, f.y - 1, f.w + 4, f.h + 5 });
            g.drawPicture (drawn.shared(), f, 1.0f);
        });
    }
    Drawn::dismissAll();
    kf::messages::runDispatchLoopUntil (50);
    Drawn::setSystem (was);
    return picture;
}

inline void drawSketches (PluginManager& plugins, const kf::File& out, float scale)
{
    auto turn = [] (int ms = 60) { kf::messages::runDispatchLoopUntil (ms); };
    auto fresh = [&] (Controller& c, Shown& window)
    {
        window->setTextSize (1.0f);
        window->hideBrowser();
        window->lowerHeight = 320;
        c.showTempoLane = false;
        c.refresh();
    };
    // The question open over the window, drawn, then let go of.
    auto question = [&] (Shown& window, const kf::String& name)
    {
        turn();
        render::writePng (window.picture (scale), out.getChildFile (name + ".png"));
        if (auto* asked = uikf::askedOnScreen()) { if (auto* w = kf::ui::Window::holding (*asked)) w->key (kf::ui::Key (kf::ui::Key::escape, {}, 0)); }
        turn();
    };

    {   // what Kalibre opens with (0230), in a dark theme and the light one
        Engine engine (plugins);
        Controller c (engine);
        Shown window (c);
        fresh (c, window);
        for (auto* name : { "Paper Lanterns", "The Long Road Home", "Glass Garden", "Sketch in D Minor", "Harbour at Night", "Winter Light" })
        {
            kf::folders::music().getChildFile ("Songs").createDirectory();
            c.saveAs (kf::folders::music().getChildFile ("Songs").getChildFile (kf::String (name) + ".kalibre"));
            turn();
        }
        c.templatesFolder().createDirectory();
        for (auto* name : { "Band", "Full Orchestra", "Piano and Voice", "String Quartet" }) c.templatesFolder().getChildFile (kf::String (name) + ".kalibre").replaceWithText ("{}");
        c.newProject();
        c.dismiss();
        window->showStartScreen ([] (std::function<void (updates::Release)>) {});
        turn (300);
        render::writePng (window.picture (scale), out.getChildFile ("70-start-screen.png"));
        const int was = theme::currentPalette();
        for (int i = 0; i < (int) theme::palettes().size(); ++i)
            if (kf::String (theme::palettes()[(size_t) i].name) == kf::String ("Silver Lagoon"))
            {
                window->setTheme (i);
                turn (300);
                render::writePng (window.picture (scale), out.getChildFile ("70-start-screen-light.png"));
                break;
            }
        window->setTheme (was);
        window->hideStartScreen();
    }
    {   // the sketch
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const auto s = orchestralSketch (c.project, true, true);
        c.refresh();
        Shown window (c);
        fresh (c, window);
        auto shoot = [&] (const kf::String& name) { turn(); render::writePng (window.picture (scale), out.getChildFile (name + ".png")); };
        auto area = [&] (const kf::String& name, kf::draw::IntRect r) { turn(); render::writePng (window.picture (scale, r), out.getChildFile (name + ".png")); };

        c.zoneTab = ZoneTab::Editor;
        c.editor = EditorKind::PianoRoll;
        c.selectClip (s.chordsClip);
        c.viewChanged();
        shoot ("70-sketch");
        area ("70-clip-name-bar", { 680, 190, 480, 72 });
        area ("70-transport", window->transportBounds().withSizeKeepingCentre (620, window->transportBounds().getHeight()));

        // The harmony lane's menu, held, then drawn as Kalibre draws one.
        uikf::holdMenusForTests (true);
        if (auto* lane = findView<Arrange> (window.main, [] (Arrange&) { return true; }))
            if (auto* w = kf::ui::Window::holding (*lane))
            {
                const auto a = w->areaOf (*lane);
                // Down the lanes over the tracks to the one whose menu types a chord.
                for (float y = a.y + 20; y < a.y + 140; y += 8)
                {
                    const kf::draw::Point at { a.x + 330, y };
                    w->mouseDown (at, kf::ui::Modifiers (kf::ui::Modifiers::rightButton), 0);
                    w->mouseUp (at, kf::ui::Modifiers (kf::ui::Modifiers::rightButton), 0);
                    turn (30);
                    const auto* menu = uikf::heldMenu();
                    if (menu == nullptr) continue;
                    const auto held = *menu;
                    uikf::dismissMenus();
                    turn (30);
                    if (held.isEmpty() || ! (held.items().front().text.startsWith ("Type a Chord") || held.items().front().text.startsWith ("Change Chord"))) continue;
                    render::writePng (withMenu (window.picture (scale), window.getWidth(), window->getHeight(), held, at, scale),
                                      out.getChildFile ("70-harmony-lane-menu.png"));
                    break;
                }
            }
        uikf::dismissMenus();
        uikf::holdMenusForTests (false);
        turn();

        c.selectClip (s.chordsClip);   // the press on the lane let go of it
        c.cursor = 0;
        c.revoice (0, PPQ * 32, chords::Revoice::VoiceLeading);
        shoot ("70-smooth-voice-leading");
        c.dismiss();

        orchestra::typeChord (c, PPQ * 8, PPQ * 12, "F/A");
        question (window, "70-typing-a-chord");

        // The run into the flute's tune, then its question.
        const Id runClip = edit::addMidiClip (c.project, s.flute, PPQ * 12, PPQ * 4);
        c.project.clip (runClip)->name = "Run";
        c.refresh();
        c.selectClip (runClip);
        c.cursor = PPQ * 12;
        c.viewChanged();
        orchestra::runDialog (c, false);
        question (window, "70-add-a-run");
        Run run;
        run.start = 0; run.length = PPQ * 4; run.from = 69; run.to = 86; run.velocityFrom = 60; run.velocityTo = 110;
        c.addRun (run);
        c.dismiss();

        c.selectClip (s.pad);
        c.selectedNotes.clear();
        c.doubleAtOctave (-1);
        shoot ("70-double-an-octave");
        c.dismiss();

        // The CC 1 lane as dynamics: the zone taller, the lane in view.
        c.selectClip (s.tune);
        c.cc1AsDynamics = true;
        window->lowerHeight = 470;
        c.viewChanged();
        shoot ("70-cc1-as-dynamics");
        window->lowerHeight = 320;

        // Carry On: the tune's note at bar 5, doubled by the flute an octave up and the horn.
        if (auto* cl = c.project.clip (s.tune))
            for (auto& n : cl->midi.notes) if (n.start == PPQ * 16) c.selectedNotes = { n.id };
        c.viewChanged();
        c.carryOn();
        c.refresh();
        shoot ("70-carry-on");

        // Half speed: the tempo reads 42 while it records.
        {
            RenderDevice device;
            c.engine.audioDeviceAboutToStart (&device);
            turn();
            c.cursor = 0;
            c.recordHalfTime();
            for (int i = 0; i < 10; ++i) { playFor (c.engine, 0.14); turn (20); }
            shoot ("70-record-at-half-speed");
            c.stop();
            turn();
            c.engine.audioDeviceStopped();
        }
        c.dismiss();
        for (auto& t : c.project.tracks) t.armed = false;

        const Id second = edit::addTrack (c.project, TrackKind::Track, "Horn 2", s.horn, c.project.track (s.horn)->parent);
        c.refresh();
        c.selectedTracks = { s.horn, second };
        c.focusTrack = s.horn;
        c.viewChanged();
        orchestra::renameTracks (c);
        question (window, "70-rename-the-chosen-tracks");
        c.selectedTracks = { c.project.track (s.violins)->parent };
        c.focusTrack = *c.selectedTracks.begin();
        c.viewChanged();
        orchestra::saveTrackPreset (c);
        question (window, "70-save-a-track-preset");

        // An instrument with nothing to play, waiting unloaded.
        c.focusTrack = s.violins;
        c.selectedTracks = { s.violins };
        c.setAdaptiveLoading (true);
        c.dismiss();
        for (auto& t : c.project.tracks) if (t.isFolder()) t.collapsed = true;
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        shoot ("70-unloaded-until-chosen");
        c.setAdaptiveLoading (false);
    }
    {   // a template: tidied by name, and one an agent builds
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const auto s = orchestralSketch (c.project, false, false);
        c.focusTrack = s.lead;
        c.selectedTracks = { s.lead };
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        Shown window (c);
        fresh (c, window);
        auto shoot = [&] (const kf::String& name) { turn (300); render::writePng (window.picture (scale), out.getChildFile (name + ".png")); };
        orchestra::rememberLibrary (c);
        question (window, "70-remember-library-settings");
        c.selectedTracks.clear();
        c.tidyByName();
        c.focusTrack = s.lead;
        c.refresh();
        shoot ("70-tidied-by-name");
        {
            const auto z = window->lowerBounds();
            render::writePng (window.picture (scale, kf::draw::IntRect (z.x + 8, z.y + 36, 900, 38)), out.getChildFile ("70-device-random.png"));
        }
        c.selectedTracks = {};
        c.focusTrack = s.hall;
        c.zoneTab = ZoneTab::Mixer;
        c.say ("An AI agent added the send from Celli to Hall.", false, true);
        c.refresh();
        shoot ("70-template-built-by-an-agent");
    }
    {   // the chosen notes given to other tracks
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        auto& p = c.project;
        const Id piano = edit::addTrack (p, TrackKind::Track, "Piano");
        const Id violin = edit::addTrack (p, TrackKind::Track, "Violin 1");
        const Id violas = edit::addTrack (p, TrackKind::Track, "Violas");
        const Id flute = edit::addTrack (p, TrackKind::Track, "Flute");
        p.track (piano)->colour = 0xff6FA8DC; p.track (violin)->colour = 0xff7FC8B6; p.track (violas)->colour = 0xffB892D9; p.track (flute)->colour = 0xffE3C26F;
        const Id clip = edit::addMidiClip (p, piano, 0, PPQ * 16);
        p.clip (clip)->name = "Sketch";
        const int voicing[4][3] { { 60, 64, 67 }, { 60, 64, 67 }, { 57, 60, 69 }, { 59, 62, 65 } };
        for (int b = 0; b < 4; ++b)
            for (int v : voicing[b]) { Note n; n.start = b * PPQ * 4; n.length = PPQ * 4 - PPQ / 16; n.pitch = v; n.velocity = 84; edit::addNote (p, clip, n); }
        c.refresh();
        Shown window (c);
        fresh (c, window);
        c.zoneTab = ZoneTab::Editor;
        c.editor = EditorKind::PianoRoll;
        c.selectClip (clip);
        c.viewChanged();
        c.selectNotes (noteselect::What::Top);
        c.viewChanged();
        turn();
        uikf::holdMenusForTests (true);
        using kf::ui::Button;
        if (auto* select = findView<Button> (window.main, [] (Button& b) { return b.getButtonText().startsWith ("Select ") && b.isShowing(); }))
            if (auto* w = kf::ui::Window::holding (*select))
            {
                const auto a = w->areaOf (*select);
                select->click();
                turn();
                if (const auto* menu = uikf::heldMenu())
                    render::writePng (withMenu (window.picture (scale), window.getWidth(), window->getHeight(), kf::ui::Menu (*menu), { a.x + a.w + 8, 70 }, scale),
                                      out.getChildFile ("70-give-the-chosen-notes-menu.png"));
            }
        uikf::dismissMenus();
        uikf::holdMenusForTests (false);
        turn();
        orchestra::giveNotes (c);
        turn();
        if (auto* asked = uikf::askedOnScreen())
            for (const char* name : { "Violin 1", "Flute" })
                if (auto* tick = findView<Button> (*asked, [&] (Button& b) { return b.getButtonText() == kf::String (name); })) tick->setToggleState (true, true);
        question (window, "70-give-the-chosen-notes-to");
        c.giveChosenNotes ({ violin, flute }, false);
        c.refresh();
        turn();
        render::writePng (window.picture (scale), out.getChildFile ("70-notes-given-to-tracks.png"));
    }
    {   // a folder named Strings gathering its family
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        auto& p = c.project;
        const unsigned colours[] { 0xff6FA8DC, 0xff9DCB7A, 0xffB892D9, 0xffE3C26F, 0xffE07A86, 0xff7FC8B6, 0xffE0A070, 0xff8FA0E0 };
        int i = 0;
        for (const char* name : { "Violins 1", "Lead Synth", "Violas", "Celli", "Bass", "Flute" })
            p.track (edit::addTrack (p, TrackKind::Track, name))->colour = colours[i++];
        const Id folder = edit::addTrack (p, TrackKind::Folder, "Strings");
        c.focusTrack = folder;
        c.selectedTracks = { folder };
        c.refresh();
        Shown window (c);
        fresh (c, window);
        window->lowerHeight = 90;
        c.viewChanged();
        turn();
        if (auto* header = findView<TrackHeader> (window.main, [folder] (TrackHeader& h) { return h.id == folder; }))
            if (auto* w = kf::ui::Window::holding (*header))
            {
                const auto a = w->areaOf (*header);
                render::writePng (withMenu (window.picture (scale), window.getWidth(), window->getHeight(), header->menu(), { a.x + 60, a.y + 14 }, scale),
                                  out.getChildFile ("70-move-the-strings-tracks-here.png"));
            }
        c.gatherIntoFolder (folder);
        c.refresh();
        turn();
        render::writePng (window.picture (scale), out.getChildFile ("70-strings-tracks-moved.png"));
    }
    {   // a plug-in's own window: its buttons, and Window Off
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id track = edit::addTrack (c.project, TrackKind::Track, "Painter");
        const auto d = PainterFormat::painter();
        const auto ref = PluginManager::refFor (d);
        const Id dev = edit::addDevice (c.project, track, ref, DeviceRole::Instrument);
        c.focusTrack = track;
        c.selectedTracks = { track };
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        Shown window (c);
        fresh (c, window);
        auto part = [&] (int h) { turn (300); auto r = window->lowerBounds(); return window.picture (scale, kf::draw::IntRect (r.x, r.y + 34, 560, h)); };
        render::writePng (part (44), out.getChildFile ("70-camera-button.png"));
        const auto on = part (250);
        c.apply ("Window Off", [&] (Project& pr) { for (auto& t : pr.tracks) for (auto& dv : t.devices) if (dv.id == dev) dv.windowOff = true; });
        c.refresh();
        const auto off = part (250);
        render::writePng (kf::draw::Image::drawn (560, 504, scale, [&] (kf::draw::Canvas& g)
        {
            g.drawPicture (on.shared(), { 0, 0, 560, 250 }, 1.0f);
            g.drawPicture (off.shared(), { 0, 254, 560, 250 }, 1.0f);
        }), out.getChildFile ("70-window-off.png"));
    }
}
} // namespace
