// Draws the real window, with a demo song, into PNGs: one per view of the
// lower zone. Run on CI so every change can be looked at (decision 0023).
//
//   KalibreRender out-folder [scale]

#include "Clock.h"
#include "Messages.h"
#include <cctype>
#include "App.h"
#include "BuiltFor.h"
#include "Image.h"
#include "MidiFile.h"
#include "Maths.h"
#include "Uikf.h"
#include "Screens.h"
#include "Theme.h"
#include "Folders.h"
#include "System.h"
#include "AudioFiles.h"
#include "AudioBuffer.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "../Tests/App/Demo.h"
#include "BuiltinInstruments.h"
#include "Modulation.h"
#include "DrumMachine.h"
#include "TransientQuestion.h"
#include "DrumPadsDevice.h"
#include "ClipLauncherDevice.h"
#include "ContainerProcessor.h"
#include "Comp.h"
#include "Song.h"
#include "MainView.h"
#include "DeviceRack.h"
#include "Chords.h"
#include "Runs.h"
#include "FxTracks.h"
#include "BattlePass.h"
#include "MultibandProcessor.h"
#include "StereoSplitProcessor.h"
#include "JsfxDevice.h"
#include "LuaTool/LuaTool.h"
#include "NoteSplitter.h"
#include "PianoRoll.h"
#include "OrchestraDialogs.h"
#include "ToolPicker.h"
#include "Arrange.h"
#include "ArticulationManagerView.h"
#include "PluginPictures.h"
#include "PluginManagerView.h"
#include "OwnPictures.h"   // tools/: a view drawn by a window of Kalibre's own (0199 layer 7, piece 8, step e)

#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#else
 #include "WindowLinux.h"
#endif

using namespace kal;

namespace
{
// A sound card that's only a clock: the renderer drives it a block at a time,
// so pictures that need Kalibre playing (the step being played) can be taken.
struct RenderDevice : public kf::audio::Device
{
    RenderDevice() : kf::audio::Device ("Render", "Render") {}
    std::vector<kf::String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<kf::String> getInputChannelNames() override { return {}; }
    std::vector<double> getAvailableSampleRates() override { return { 48000.0 }; }
    std::vector<int> getAvailableBufferSizes() override { return { 512 }; }
    int getDefaultBufferSize() override { return 512; }
    kf::String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    kf::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};

void playFor (Engine& e, double seconds)
{
    const int n = 512, blocks = (int) std::ceil (seconds * 48000 / n);
    kf::audio::Buffer<float> block (2, n);
    for (int b = 0; b < blocks; ++b)
    {
        block.clear();
        float* outs[] { block.getWritePointer (0), block.getWritePointer (1) };
        e.audioDeviceIOCallback (nullptr, 0, outs, 2, n);
    }
}
#if KF_MAC
using OnScreen = kf::ui::MacWindow;
#elif KF_WINDOWS
using OnScreen = kf::ui::WindowsWindow;
#else
using OnScreen = kf::ui::LinuxWindow;
#endif

// The main view in a window of Kalibre's own on the screen, 1440 by 900, as the app's
// (MainWindow): questions are asked over it in windows of their own, under its top bar
// (0199 layer 7, piece 8, step e: a JUCE window, the questions inside it, before).
struct Shown
{
    static OnScreen::Options options()
    {
        OnScreen::Options o;
        o.title = "KalibreRender";
        o.frame = { 40, 40, 1440, 900 };
        return o;
    }
    explicit Shown (Controller& c) : main (c), window (main, options())
    {
        main.setOpaque (true);
        window.show (true);
        ui::setHostView (&main, &main.topBar());
    }
    ~Shown()
    {
        if (ui::hostView() == &main) ui::setHostView (nullptr, nullptr);
        window.hide();
    }
    MainView* operator->() { return &main; }
    int getWidth() const { return main.getWidth(); }
    void repaint() { main.repaint(); }

    // What the window shows (only `part` of it, if given), a question open over it drawn
    // in its place, as on the screen.
    kf::draw::Image picture (float scale, std::optional<kf::draw::IntRect> part = {})
    {
        main.resized();
        kf::messages::runDispatchLoopUntil (50);
        const auto whole = render::pictureOf (main, scale);
        auto* asked = uikf::askedOnScreen();
        const auto at = uikf::screenArea (main);
        const auto qAt = asked != nullptr ? uikf::screenArea (*asked) : std::nullopt;
        kf::draw::Image both = whole;
        if (asked != nullptr && at && qAt)
        {
            const auto question = render::pictureOf (*asked, scale);
            both = kf::draw::Image::drawn (main.getWidth(), main.getHeight(), scale, [&] (kf::draw::Canvas& g)
            {
                g.drawPicture (whole.shared(), { 0, 0, (float) main.getWidth(), (float) main.getHeight() }, 1.0f);
                g.drawPicture (question.shared(), { (float) (qAt->x - at->x), (float) (qAt->y - at->y), (float) qAt->w, (float) qAt->h }, 1.0f);
            });
        }
        if (! part) return both;
        const auto r = part->getIntersection ({ 0, 0, main.getWidth(), main.getHeight() });
        return both.clipped (kf::roundToInt ((float) r.x * scale), kf::roundToInt ((float) r.y * scale),
                             kf::roundToInt ((float) r.w * scale), kf::roundToInt ((float) r.h * scale));
    }

    MainView main;
    OnScreen window;
};

// A view of Kalibre's own inside another.
template <typename V, typename Pred> V* findView (kf::ui::View& in, Pred ok)
{
    for (auto* ch : in.children())
    {
        if (auto* found = findView<V> (*ch, ok)) return found;
        if (auto* v = dynamic_cast<V*> (ch); v != nullptr && ok (*v)) return v;
    }
    return nullptr;
}
} // namespace

#include "RenderSketch.h"   // the orchestral tools' pictures

int main (int argc, char** argv)
{
    // The user guide's pictures in the Mac's words, wherever they're drawn (0139).
    platform::wordsInstead() = &platform::mac;
    // Kalibre's folders moved to a scratch folder before anything reads or writes
    // one (0191), as the benchmark's and the app tests' are: run on the musician's
    // Mac, the renderer wrote their real settings and an autosave (13 December).
    const auto scratch = kf::File::getSpecialLocation (kf::File::tempDirectory)
                             .getChildFile ("kalibre-render-" + kf::String (kf::time::nowMs()));
    kf::folders::useInstead (scratch);
    // kf's messages and timers on the system's own loop (0199 layer 7, piece 8, step e:
    // JUCE's before), and Kalibre's look.
    kf::app::useSystemLoop (argc, const_cast<const char**> (argv));
    uikf::setUpSystem();
    kf::ui::setMotionOn (false);   // each picture as things end up, not caught on the way (0207)
    theme::LookAndFeel look;
    const kf::File out = argc > 1 ? kf::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : kf::File::getCurrentWorkingDirectory();
    const float scale = argc > 2 ? (float) atof (argv[2]) : 1.0f;
    out.createDirectory();
    {
        // A made-up list of plug-ins, some turned off, for the Plug-in Manager (decision 0047).
        const auto pluginFolder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-render-plugins");
        pluginFolder.deleteRecursively();
        pluginFolder.createDirectory();
        {
            kf::XmlElement xml ("KNOWNPLUGINS");
            auto add = [&] (const char* name, const char* maker, const char* format, const char* file, bool instrument)
            {
                kf::plugins::Description d;   // written as a list file, as JUCE wrote it
                d.name = name; d.manufacturerName = maker; d.pluginFormatName = format; d.fileOrIdentifier = file;
                d.isInstrument = instrument; d.numInputChannels = instrument ? 0 : 2; d.numOutputChannels = 2;
                d.uniqueId = d.deprecatedUid = kf::String (name).hashCode();
                d.category = instrument ? "Instrument" : "Fx";
                xml.addChildElement (d.createXml().release());
            };
            add ("Pianoteq 9", "Modartt", "VST3", "/Library/Audio/Plug-Ins/VST3/Pianoteq 9.vst3", true);
            add ("Kontakt 8", "Native Instruments", "VST3", "/Library/Audio/Plug-Ins/VST3/Kontakt 8.vst3", true);
            add ("ValhallaFutureVerb", "Valhalla DSP, LLC", "VST3", "/Library/Audio/Plug-Ins/VST3/ValhallaFutureVerb.vst3", false);
            add ("Cthulhu", "Xfer Records", "VST3", "/Library/Audio/Plug-Ins/VST3/Cthulhu.vst3", false);
            add ("SINE Player", "Orchestral Tools", "AudioUnit", "AudioUnit:Synths/aumu,SINE,OrcT", true);
            add ("Scaler 3", "Scaler Music", "AudioUnit", "AudioUnit:Synths/aumu,Scl3,ScMu", true);
            add ("kHs Filter", "Kilohearts", "CLAP", "/Library/Audio/Plug-Ins/CLAP/kHs Filter.clap", false);
            add ("Superior Drummer 3", "Toontrack", "VST3", "/Library/Audio/Plug-Ins/VST3/Superior Drummer 3.vst3", true);
            add ("Shadow Hills Mastering Compressor", "Plugin Alliance", "VST3", "/Library/Audio/Plug-Ins/VST3/Shadow Hills Mastering Compressor.vst3", false);
            for (auto* f : { "/Library/Audio/Plug-Ins/VST3/Reason Rack Plugin.vst3", "/Library/Audio/Plug-Ins/VST3/Old Synth.vst3",
                             "/Library/Audio/Plug-Ins/VST3/Licence Check.vst3", "/Library/Audio/Plug-Ins/VST3/Falcon.vst3" })
                xml.createNewChildElement ("BLACKLISTED")->setAttribute ("id", f);
            auto* blocked = xml.createNewChildElement ("KALIBRE_BLOCKED");
            auto block = [&] (const char* file, int reason, const char* detail)
            {
                auto* e = blocked->createNewChildElement ("FILE");
                e->setAttribute ("file", file); e->setAttribute ("format", "VST3"); e->setAttribute ("reason", reason); e->setAttribute ("detail", detail);
                return e;
            };
            block ("/Library/Audio/Plug-Ins/VST3/Reason Rack Plugin.vst3", 0, "it aborted, signal 6");
            block ("/Library/Audio/Plug-Ins/VST3/Old Synth.vst3", 2, "");
            block ("/Library/Audio/Plug-Ins/VST3/Licence Check.vst3", 1, "still opening after 120 seconds");
            {
                kf::plugins::Description d;
                d.name = "Falcon"; d.manufacturerName = "UVI"; d.pluginFormatName = "VST3"; d.isInstrument = true;
                d.fileOrIdentifier = "/Library/Audio/Plug-Ins/VST3/Falcon.vst3";
                block ("/Library/Audio/Plug-Ins/VST3/Falcon.vst3", 3, "")->addChildElement (d.createXml().release());
            }
            xml.writeTo (pluginFolder.getChildFile ("Plug-ins.xml"));
        }
        addPainterFormat();
        PluginManager plugins (pluginFolder);
        // Pictures of three of them (0138), made-up windows drawn here: knobs on a panel, keys under an instrument's.
        pictures::setFolder (pluginFolder.getChildFile ("Plug-in Pictures"));
        {
            auto mock = [] (kf::draw::Colour panel, kf::draw::Colour knob, bool keys)
            {
                using kf::draw::Colour;
                return kf::draw::Image::drawn (900, 520, 1.0f, [&] (kf::draw::Canvas& g)
                {
                    for (int y = 0; y < 520; ++y)   // lighter at the top, darker at the bottom
                    {
                        g.setColour (panel.brighter (0.15f).interpolatedWith (panel.darker (0.3f), (float) y / 520.0f));
                        g.fillRect ({ 0, (float) y, 900, 1 });
                    }
                    g.setColour (panel.darker (0.5f));
                    g.fillRect ({ 0, 0, 900, 48 });
                    for (int i = 0; i < 6; ++i)
                    {
                        const float cx = 90.0f + (float) i * 144.0f, cy = keys ? 150.0f : 230.0f;
                        g.setColour (panel.darker (0.6f));
                        g.fillEllipse ({ cx - 46, cy - 46, 92, 92 });
                        g.setColour (knob);
                        g.drawEllipse ({ cx - 40, cy - 40, 80, 80 }, 6.0f);
                        g.drawLine ({ cx, cy }, { cx + 30.0f * std::sin ((float) i), cy - 30.0f * std::cos ((float) i) }, 6.0f);
                    }
                    if (keys)
                    {
                        g.setColour (Colour (0xffffffffu));
                        g.fillRect ({ 20, 330, 860, 170 });
                        g.setColour (Colour (0xff000000u));
                        for (int k = 0; k < 30; ++k) g.fillRect ({ (float) (20 + k * 29), 330, 1, 170 });
                        for (int k = 0; k < 30; ++k) if (k % 7 != 2 && k % 7 != 6) g.fillRect ({ (float) (20 + k * 29 + 19), 330, 18, 100 });
                    }
                });
            };
            auto describe = [&] (const kf::String& name)
            {
                for (auto& d : plugins.known().getTypes()) if (d.name == name) return d;
                return kf::plugins::Description();
            };
            using kf::draw::Colour;
            pictures::keep (mock (Colour (0xff2b3240u), Colour (0xffe0a040u), true), describe ("Kontakt 8"));
            pictures::keep (mock (Colour (0xff5a3b2au), Colour (0xfff0d8b0u), true), describe ("Pianoteq 9"));
            pictures::keep (mock (Colour (0xff1f3d4au), Colour (0xff70e0d0u), false), describe ("ValhallaFutureVerb"));
        }
        // KALIBRE_RENDER_SKETCHES=1: only the orchestral tools' pictures.
        if (kf::system::environment ("KALIBRE_RENDER_SKETCHES").isNotEmpty())
        {
            DeviceRack::pluginsNeedAWindow = false;
            drawSketches (plugins, out, scale);
            scratch.deleteRecursively();
            return 0;
        }
        Engine engine (plugins);
        Controller c (engine);
        c.project = demo::song();
        {
            // A vocal recorded three times round the loop, to show takes and comping.
            const auto wav = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-render-vocal.wav");
            kf::audio::Buffer<float> b (2, 48000 * 16);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float env = 0.5f + 0.5f * std::sin ((float) i / 48000.0f * 3.1f);
                const float v = 0.4f * env * std::sin ((float) i * 0.03f) * (std::sin ((float) i * 0.0002f) > -0.3f ? 1.0f : 0.1f);
                b.setSample (0, i, v);
                b.setSample (1, i, v);
            }
            if (auto w = audiofile::writer ("wav", wav, 48000, 2, 16))
                audiofile::write (*w, b, 0, b.getNumSamples());
            const Id vox = edit::addTrack (c.project, TrackKind::Track, "Vocal");
            c.project.track (vox)->colour = 0xffE07A86;
            Clip rec;
            rec.kind = Clip::Kind::Audio;
            rec.name = "Vocal";
            rec.start = 0;
            rec.audio.file = wav.getFullPathName().toStdString();
            for (auto& pass : comp::audioPasses (rec, 15.0, c.project.tempo, 0, PPQ * 16))
                comp::addTake (c.project, vox, { pass });
            auto& v = c.project.track (vox)->version();
            comp::choose (c.project, vox, v.takes[0].id, PPQ * 4, PPQ * 8);
            v.takesShown = true;
            for (auto& cl : v.clips) { cl.audio.fadeIn = 0.15; cl.audio.fadeOut = 0.3; }
        }
        // Sections (decision 0037).
        song::addSection (c.project, "Intro", 0, PPQ * 8);
        song::addSection (c.project, "Verse", PPQ * 8, PPQ * 16);
        c.focusTrack = c.project.tracks[1].id;
        c.selectedTracks = { c.focusTrack };
        c.cursor = PPQ * 6;
        c.showTempoLane = false;
        c.refresh();
        // Its window is never on the screen: the devices' panels open in the rack anyway,
        // on the Mac too (the picture tests do the same, TestPictures.cpp).
        DeviceRack::pluginsNeedAWindow = false;
        Shown window (c);
        window->setTextSize (1.0f);
        c.say ("This is the message line: what just happened, with Undo; then what is chosen, or what the pointer is over.", false, true);

        auto shoot = [&] (const kf::String& name)
        {
            render::writePng (window.picture (scale), out.getChildFile (name + ".png"));
        };
        // A part of the window, for the homepage's smaller pictures.
        auto shootArea = [&] (const kf::String& name, kf::draw::IntRect area)
        {
            render::writePng (window.picture (scale, area), out.getChildFile (name + ".png"));
        };
        // A view of its own (a window's contents), drawn in a window of Kalibre's own off the screen.
        auto shootView = [&] (kf::ui::View& v, const kf::String& name)
        {
            render::shoot (v, scale, out.getChildFile (name + ".png"));
        };
        c.zoneTab = ZoneTab::Devices;
        c.viewChanged();
        shoot ("1-devices");
        const Id keysClip = c.project.tracks[1].clips().front().id;
        c.selectClip (keysClip);
        c.editor = EditorKind::PianoRoll;
        c.viewChanged();
        // Every theme (decision 0132): the piano roll and the arrangement in each, and all of
        // them on one sheet, two across, each named, for the user guide.
        {
            const int n = (int) theme::palettes().size(), cellW = 720, cellH = 450 + 28;
            std::vector<std::pair<kf::String, kf::draw::Image>> each;
            for (int i = 0; i < n; ++i)
            {
                window->setTheme (i);
                kf::messages::runDispatchLoopUntil (50);
                const kf::String name (theme::palettes()[(size_t) i].name);
                shoot ("theme-" + kf::String (i) + "-" + name.toLowerCase().replace (" ", "-"));
                each.emplace_back (name, window.picture (1.0f));
            }
            const auto sheet = kf::draw::Image::drawn (cellW * 2, cellH * ((n + 1) / 2), 1.0f, [&] (kf::draw::Canvas& sg)
            {
                sg.setColour (kf::draw::Colour (0xff111419u));
                sg.fillAll();
                for (int i = 0; i < n; ++i)
                {
                    const float x = (float) ((i % 2) * cellW), y = (float) ((i / 2) * cellH);
                    sg.setColour (kf::draw::Colour (0xffDDE1E7u));
                    sg.setFont (theme::font (15.0f));
                    sg.drawText (each[(size_t) i].first, { x + 10, y, (float) cellW - 20, 28 }, kf::draw::centredLeft, false);
                    sg.drawPicture (each[(size_t) i].second.shared(), { x, y + 28, (float) cellW, (float) cellH - 28 }, 1.0f);
                }
            });
            render::writePng (sheet, out.getChildFile ("themes.png"));
        }
        window->setTheme (0);
        // The Theme Manager, and the Theme Creator with a colour or two picked (0244).
        {
            auto& themes = window->showThemes();
            render::writePng (themes.snapshot (scale), out.getChildFile ("theme-manager.png"));
            themes.view().newTheme();
            themes.view().setColour (theme::Colour (0xff1D3340), true);
            themes.view().choose (theme::Making::highlight);
            themes.view().setColour (theme::Colour (0xffFF7FB0), true);
            render::writePng (themes.snapshot (scale), out.getChildFile ("theme-creator.png"));
            themes.view().cancel();
            themes.setVisible (false);
        }
        shoot ("2-piano-roll");
        // Ideas from the orchestral DAW (decisions 0157-0161): chord tones on notes, notes coloured by
        // velocity and by pitch, a viola's range dimmed, a run, chords typed on the harmony
        // lane, the CC1 lane as dynamics, and a doubled note lit in the arrangement.
        {
            const Id va = edit::addTrack (c.project, TrackKind::Track, "Violas");
            c.project.track (va)->colour = 0xff7FC8B6;
            c.project.track (va)->ccLanes = { 1 };
            const Id vc = edit::addMidiClip (c.project, va, 0, PPQ * 16);
            c.project.clip (vc)->name = "Violas";
            const std::vector<std::vector<int>> voicing { { 48, 55, 64 }, { 45, 52, 60, 67 }, { 53, 57, 64 }, { 50, 55, 59, 65 } };
            int vel = 50;
            for (size_t i = 0; i < voicing.size(); ++i)
                for (int pitch : voicing[i])
                {
                    Note n; n.start = (Tick) i * PPQ * 3; n.length = PPQ * 3; n.pitch = pitch; n.velocity = vel; vel = vel >= 120 ? 50 : vel + 9;
                    edit::addNote (c.project, vc, n);
                }
            Run run;
            run.start = PPQ * 12; run.length = PPQ * 2; run.from = 55; run.to = 79; run.velocityFrom = 70; run.velocityTo = 120;
            runs::add (c.project, vc, run);
            for (int i = 0; i <= 32; ++i)
            {
                const double x = (double) i / 32.0;
                const int v = (int) (30 + 90 * std::sin (x * 3.14159) * (i < 24 ? 1.0 : 0.7));
                c.project.clip (vc)->midi.events.push_back ({ (Tick) (x * PPQ * 16), EventType::Controller, 0, 1, std::clamp (v, 0, 127) });
            }
            chords::type (c.project, 0, PPQ * 3, "C");
            chords::type (c.project, PPQ * 3, PPQ * 6, "Am7");
            chords::type (c.project, PPQ * 6, PPQ * 9, "Fmaj7");
            chords::type (c.project, PPQ * 9, PPQ * 12, "G7");
            // A flute doubling the violas' top note in the first chord.
            const Id fl = edit::addTrack (c.project, TrackKind::Track, "Flute");
            c.project.track (fl)->colour = 0xff6FA8DC;
            const Id fc = edit::addMidiClip (c.project, fl, 0, PPQ * 16);
            { Note n; n.start = 0; n.length = PPQ * 3; n.pitch = 76; edit::addNote (c.project, fc, n); }
            c.refresh();
            c.selectClip (vc);
            c.editor = EditorKind::PianoRoll;
            c.zoneTab = ZoneTab::Editor;
            c.showChordTones = true;
            c.noteColours = Controller::NoteColours::Velocity;
            c.cc1AsDynamics = true;
            window->lowerHeight = 460;
            c.viewChanged();
            shoot ("58-chord-tones-velocity-range-run");
            c.noteColours = Controller::NoteColours::Pitch;
            c.viewChanged();
            shoot ("59-notes-by-pitch");
            c.noteColours = Controller::NoteColours::Track;
            c.showChordTones = false;
            // The violas' top note pointed at: the flute, an octave up, lit.
            for (auto& n : c.project.clip (vc)->midi.notes) if (n.start == 0 && n.pitch == 64) c.hover (vc, n.id);
            c.viewChanged();
            shoot ("60-doubling-lit");
            c.hover (0);
            // The Run tool (0171): every run's line lit, its ends to drag.
            c.chooseTool (tools::Area::Roll, tools::Tool::Run);
            c.viewChanged();
            shoot ("63-run-tool");
            c.chooseTool (tools::Area::Roll, tools::Tool::Select);
            c.dismiss();
            // Play Chords on (0177): the top bar's button lit, the harmony lane's chords those played.
            c.playChords = true;
            c.say ("Am at 2.1.000. Next: 3.1.000.", false, true);
            c.viewChanged();
            shoot ("65-play-chords");
            c.playChords = false;
            c.dismiss();
            // By Length (0179): a strings map on the violas, the run's short notes spiccato, the chords sustain.
            {
                ArticulationMap m;
                m.id = c.project.newId();
                m.name = "Strings";
                int key = 24;
                for (auto* n : { "Legato", "Sustain", "Spiccato", "Staccato", "Marcato" })
                {
                    Articulation art;
                    art.name = n;
                    art.keyswitch = key++;
                    m.articulations.push_back (art);
                }
                c.project.articulationMaps.push_back (m);
                c.project.track (va)->articulationMap = m.id;
                c.project.track (va)->articulateByLength = true;
                c.focusTrack = va;
                c.refresh();
                c.viewChanged();
                shoot ("66-by-length");
                // Context Quantise (0180): four on the floor and a triplet fill, loose, then quantised to 1/16.
                {
                    const Id dt = edit::addTrack (c.project, TrackKind::Track, "Beat");
                    const Id dc = edit::addMidiClip (c.project, dt, 0, PPQ * 8);
                    const int loose[] { 14, -18, 11, -9, 16, -13, 10, -15 };
                    for (int k = 0; k < 8; ++k) edit::addNote (c.project, dc, { 0, std::max<Tick> (0, k * PPQ + loose[k]), PPQ / 8, 36, 110 });
                    for (int k = 0; k < 3; ++k) edit::addNote (c.project, dc, { 0, PPQ * 2 + k * 320 + loose[(k + 3) % 8], PPQ / 8, 40, 95 });
                    for (int k = 0; k < 6; ++k) edit::addNote (c.project, dc, { 0, PPQ * 6 + k * 160 + loose[(k + 1) % 8], PPQ / 12, 42, 90 });
                    for (int k = 0; k < 4; ++k) edit::addNote (c.project, dc, { 0, PPQ * 4 + k * 240 + loose[(k + 5) % 8], PPQ / 8, 42, 85 });
                    c.focusTrack = dt;
                    c.selectClip (dc);
                    c.editor = EditorKind::PianoRoll;
                    c.grid = PPQ / 4;
                    c.refresh();
                    c.viewChanged();
                    shoot ("67-context-quantise-before");
                    c.contextQuantiseSelection();
                    c.viewChanged();
                    shoot ("68-context-quantise-after");
                    c.undo();
                    edit::removeTrack (c.project, dt);
                    c.selectClip (vc);
                    c.focusTrack = va;
                    c.dismiss();
                    c.refresh();
                }
                c.project.track (va)->articulateByLength = false;
                c.project.track (va)->articulationMap = 0;
                c.project.articulationMaps.pop_back();
                c.refresh();
            }
            c.cc1AsDynamics = false;
            window->lowerHeight = 320;
            edit::removeTrack (c.project, fl);
            edit::removeTrack (c.project, va);
            c.project.chords.clear();
            c.selectClip (keysClip);
            c.refresh();
        }
        // The export queue's window: the same size and buttons however long the queue (0169).
        {
            ExportJob mix; mix.name = "Mix";
            ExportJob stems; stems.name = "Stems"; stems.what = ExportJob::What::AddingStems;
            ExportJob loop; loop.name = "Game Loop"; loop.what = ExportJob::What::Loop; loop.span = ExportJob::Span::Loop;
            c.project.exportQueue = { mix, stems, loop };
            const auto screen = kf::ui::mainScreen() ? kf::ui::mainScreen()->usable() : kf::draw::IntRect { 0, 0, 1440, 900 };   // as asked (0197 layer 6)
            kf::ui::QuestionView queue (orchestra::exportQueueWindow (c), (float) screen.w, (float) screen.h);
            queue.setBounds ({ 0, 0, queue.bounds().w, queue.bounds().h });
            shootView (queue, "61-export-queue");
            c.project.exportQueue.clear();
        }
        // Loading as needed on: each track's Keep Loaded button, the Keys' lit (0167).
        {
            c.adaptiveLoading = true;
            c.project.tracks[1].keepLoaded = true;
            c.refresh();
            shoot ("62-keep-loaded");
            c.project.tracks[1].keepLoaded = false;
            c.adaptiveLoading = false;
            c.refresh();
        }
        // The message line saying what's chosen: a note in the Keys' chords.
        c.dismiss();
        if (const auto* kc = c.project.clip (keysClip); kc && ! kc->midi.notes.empty()) c.selectedNotes = { kc->midi.notes.front().id };
        c.viewChanged();
        // The homepage's: the top bar and the message line, with each track's I/O; the
        // top bar's timer; the arm button four ways.
        shootArea ("53-top-bar-and-io", { 0, 0, window.getWidth(), 423 });
        shootArea ("54-top-bar-timer", { 0, 0, window.getWidth(), 120 });
        {
            const ArmFor ways[] { ArmFor::Audio, ArmFor::Midi, ArmFor::Both, ArmFor::MidiInput };
            std::vector<Id> armed;
            for (auto& t : c.project.tracks)
                if (t.holdsClips() && armed.size() < 4) armed.push_back (t.id);
            for (size_t i = 0; i < armed.size(); ++i) { auto* t = c.project.track (armed[i]); t->armed = true; t->armFor = ways[i]; }
            c.refresh();
            window->resized();
            kf::messages::runDispatchLoopUntil (50);
            kf::draw::IntRect headers;
            std::function<void (kf::ui::View&)> find = [&] (kf::ui::View& v)
            {
                for (auto* ch : v.children())
                {
                    if (auto* h = dynamic_cast<TrackHeader*> (ch); h && h->isVisible()
                        && std::find (armed.begin(), armed.end(), h->id) != armed.end())
                    {
                        const auto a = window.window.window().areaOf (*h).getSmallestIntegerContainer();
                        headers = headers.isEmpty() ? a : headers.getUnion (a);
                    }
                    find (*ch);
                }
            };
            find (window.main);
            if (! headers.isEmpty()) shootArea ("55-arm-four-ways", headers.expanded (4));
            for (auto id : armed) c.project.track (id)->armed = false;
            c.refresh();
        }
        c.selectedNotes.clear();
        // The step sequencer's: a bass line written in steps, a bar after the song, on the Bass.
        Id stepsClip = 0;
        for (auto& t : c.project.tracks)
            if (t.name == "Bass")
            {
                stepsClip = edit::addMidiClip (c.project, t.id, PPQ * 16, PPQ * 4);
                const int line[16] { 45, 0, 45, 57, 0, 45, 52, 0, 43, 0, 43, 55, 0, 48, 50, 52 };
                for (int i = 0; i < 16; ++i)
                    if (line[i] > 0)
                    {
                        Note n;
                        n.start = (PPQ / 4) * i;
                        n.length = PPQ / 8;
                        n.pitch = line[i];
                        n.velocity = 70 + (i % 4 == 0 ? 40 : 0);
                        n.from = NoteFrom::Steps;
                        edit::addNote (c.project, stepsClip, n);
                    }
                c.refresh();
            }
        const Id drumsClip = c.project.tracks[4].clips().front().id;
        for (auto kind : { EditorKind::Drums, EditorKind::Steps, EditorKind::Euclid })
        {
            c.selectClip (kind == EditorKind::Steps && stepsClip ? stepsClip : drumsClip);
            c.editor = kind;
            c.zoneTab = ZoneTab::Editor;
            c.viewChanged();
            shoot (kind == EditorKind::Drums ? "3-drums" : kind == EditorKind::Steps ? "4-steps" : "5-euclidean");
            if (kind == EditorKind::Steps)
            {
                // Playing: the step being played lit, as the homepage shows it.
                RenderDevice device;
                c.engine.audioDeviceAboutToStart (&device);
                kf::messages::runDispatchLoopUntil (20);
                c.refresh();
                c.cursor = c.project.clip (c.selectedClip)->start;
                c.play();
                playFor (c.engine, 1.2);
                window.repaint();
                shoot ("56-steps-playing");
                c.stop();
                c.engine.audioDeviceStopped();
                c.refresh();
            }
        }
        // The bass line in steps goes again: the pictures after are of the demo song as it was.
        if (stepsClip) { edit::removeClips (c.project, { stepsClip }); c.refresh(); }
        c.selectClip (c.project.tracks[5].clips().front().id);
        c.editor = EditorKind::Notation;
        c.viewChanged();
        shoot ("6-notation");
        // AutoCC (decision 0060): a violin line, Auto pressed, in the piano roll and in notation.
        {
            const Id vt = edit::addTrack (c.project, TrackKind::Track, "Violins 1");
            const Id vc = edit::addMidiClip (c.project, vt, 0, PPQ * 16);
            const int line[][3] { { 0, 6, 67 }, { 6, 2, 69 }, { 8, 4, 71 }, { 13, 3, 72 } };   // start, length (beats), pitch
            for (auto& l : line) { Note n; n.start = PPQ * l[0]; n.length = PPQ * l[1]; n.pitch = l[2]; n.velocity = 96; edit::addNote (c.project, vc, n); }
            c.refresh();
            c.selectClip (vc);
            c.autoCc();
            window->lowerHeight = 440;
            c.editor = EditorKind::PianoRoll;
            c.zoneTab = ZoneTab::Editor;
            c.viewChanged();
            shoot ("19-auto-cc-piano-roll");
            c.editor = EditorKind::Notation;
            c.viewChanged();
            shoot ("20-auto-cc-notation");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, vt);
            c.refresh();
        }
        c.zoneTab = ZoneTab::Mixer;
        c.viewChanged();
        shoot ("7-mixer");
        // Versions in the mixer (decision 0050) and the Cue track after the master (decision 0051).
        {
            const auto keep = c.project;
            for (int i : { 1, 2 })
            {
                const Id tid = c.project.tracks[(size_t) i].id;
                edit::newVersion (c.project, tid);
                edit::newVersion (c.project, tid);
                if (i == 2) edit::newVersion (c.project, tid);
            }
            edit::selectVersion (c.project, c.project.tracks[1].id, 1);
            edit::addTrack (c.project, TrackKind::Summing, "Summing");
            edit::addCue (c.project);
            c.project.cue.front().mono = true;
            c.project.cue.front().pan = -0.3;
            c.selectedTracks = { c.project.tracks[1].id, c.project.tracks[2].id };
            c.focusTrack = c.project.tracks[2].id;
            window->lowerHeight = 420;
            c.refresh();
            shoot ("16-mixer-versions-and-cue");
            window->lowerHeight = 320;
            c.project = keep;
            c.focusTrack = c.project.tracks[1].id;
            c.selectedTracks = { c.focusTrack };
            c.refresh();
        }
        // The vocal's takes, with the band folded so they're in view.
        c.project.tracks[0].collapsed = true;
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        shoot ("9-takes");
        // A question near the top, under the top bar (0110).
        {
            kf::ui::Question q ("Save the changes to this project?", "If you don't, they're lost.");   // Kalibre's own window (0197 layer 6)
            q.addButton ("Save", 1, kf::ui::Question::Key::returnKey).addButton ("Don't Save", 2).addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
            uikf::ask (q);
            shoot ("44-question-at-the-top");
            q.closer() (0);
            kf::messages::runDispatchLoopUntil (50);
        }
        // Split at Transients' question (decision 0130): its Sensitivity, and how many clips it makes.
        {
            Id vocalClip = 0;
            for (auto& t : c.project.tracks)
                if (t.name == "Vocal")
                    for (auto& cl : t.clips()) if (! cl.isMidi() && vocalClip == 0) vocalClip = cl.id;
            if (vocalClip != 0)
            {
                askTransients (c, "Split at Transients", { { vocalClip, {} } }, [] (double) {});
                kf::messages::runDispatchLoopUntil (50);
                shoot ("51-split-at-transients");
                if (auto* a = uikf::askedOnScreen()) a->answer (0);
                kf::messages::runDispatchLoopUntil (50);
            }
        }
        window->showBrowser (Browser::Tab::Presets);
        c.zoneTab = ZoneTab::Mixer;
        c.viewChanged();
        shoot ("10-presets-and-loudness");
        // Every sampler player's patches (0183): those on this computer, read in the background.
        window->showBrowser (Browser::Tab::Patches);
        for (int i = 0; i < 100 && window->browserPanel().patchList().getListBoxModel()->getNumRows() <= 1; ++i)
            kf::messages::runDispatchLoopUntil (50);
        shoot ("10b-patches");
        c.say ({});   // how many of each player's this computer has isn't for the pictures after
        // The studio and the keys: windows of their own (0110).
        auto shootWindow = [&] (SettingsWindow& w, const kf::String& name)
        {
            w.setVisible (true);
            kf::messages::runDispatchLoopUntil (100);
            const auto image = w.snapshot (scale);   // Kalibre's own picture and PNG (0199 layer 7, piece 6, step 8)
            const auto f = out.getChildFile (name + ".png");
            f.deleteFile();
            image.writePng (f);
            std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
            w.setVisible (false);
        };
        shootWindow (window->showStudio(), "10-studio");
        // The browser's other tabs, for the user guide (docs/USER-GUIDE.md).
        c.zoneTab = ZoneTab::Devices;
        c.viewChanged();
        window->showBrowser (Browser::Tab::Plugins);
        shoot ("31-browser-plugins");
        // A heading folded away (0138).
        window->browserPanel().setShutHeadings ({ false, true, false });
        shoot ("31-browser-plugins-folded");
        window->browserPanel().setShutHeadings ({ false, false, false });
        // By developer, with a favourite (0185); then as it was.
        if (auto* b = &window->browserPanel())
            {
                const auto keep = b->pluginOrder();
                b->pluginOrder().grouping = browse::Grouping::ByDeveloper;
                const auto types = c.engine.plugins().known().getTypes();
                for (int i = 0; i < types.size() && i < 4; i += 2) b->pluginOrder().favourites.insert (types[i].createIdentifierString().toStdString());
                b->orderChanged();
                shoot ("31-browser-plugins-by-developer");
                b->pluginOrder() = keep;
                b->orderChanged();
            }
        window->showBrowser (Browser::Tab::Audio);
        shoot ("32-browser-audio");
        shootWindow (window->showKeys(), "33-keys");
        // DAW Battle Pass (0111): its welcome, then each page, in its own window.
        {
            const auto data = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-render-battle-pass");
            data.deleteRecursively();
            BattlePass::resourceFolder() = data.getChildFile ("Kalibre");
            BattlePass::reaperFolder() = data.getChildFile ("REAPER");
            BattlePass pass (c);
            pass.show();
            auto* w = pass.window();
            auto shootPass = [&] (const kf::String& name, int wait = 900)
            {
                kf::messages::runDispatchLoopUntil (wait);
                const auto image = w->snapshot (scale);   // Kalibre's own window (0197 layer 7), its own picture and PNG
                const auto f = out.getChildFile (name + ".png");
                f.deleteFile();
                image.writePng (f);
                std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
            };
            pass.run (R"(
                local function up(fn, name)
                    for i = 1, 300 do local n, v = debug.getupvalue(fn, i); if not n then return end; if n == name then return v end end
                end
                local update = up(debug.getregistry().kal_deferred, "update")
                ui = up(update, "ui")
                return "ok")");
            // The welcome, as it is once its lines have come in (a Debug build draws slowly).
            pass.run ("ui.modals[1].t = 3; return 'ok'");
            shootPass ("45-battle-pass-welcome", 4000);
            for (auto* page : { "pass", "quests", "shop", "gear", "loot", "ideas", "trophies", "stats" })
            {
                pass.run (kf::String ("ui.modals = {}; ui.tab = '") + page + "'; return 'ok'");
                shootPass (kf::String ("46-battle-pass-") + page);
            }
            pass.hide();
            data.deleteRecursively();
        }
        // AI agents, switched on (decision 0099).
        {
            const auto was = c.studio;
            auto on = was;
            on.mcpOn = true;
            c.setStudio (on);
            window->browserWidth = 360;
            window->showAgents();
            kf::messages::runDispatchLoopUntil (700);
            window->showAgents();
            shootWindow (window->showStudio(), "39-ai-agents");
            c.setStudio (was);
            window->browserWidth = 320;
        }
        // Song versions 1 and 2 in the top bar (decision 0103): 2 made and playing.
        {
            c.newSongVersion();
            shoot ("41-song-versions");
            c.undo();
            c.say ("This is the message line: what just happened, with Undo; then what is chosen, or what the pointer is over.", false, true);
        }
        // The Sounds tab (decision 0094): a small library of drums, loops and MIDI.
        {
            const auto lib = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-render-library");
            lib.deleteRecursively();
            const auto sounds = lib.getChildFile ("Sounds");
            auto write = [&] (const kf::String& name, double seconds, std::function<float (double)> fn)
            {
                const auto f = sounds.getChildFile (name);
                f.getParentDirectory().createDirectory();
                kf::audio::Buffer<float> b (2, (int) (seconds * 48000));
                for (int i = 0; i < b.getNumSamples(); ++i) { const float v = fn (i / 48000.0); b.setSample (0, i, v); b.setSample (1, i, v); }
                if (auto w = audiofile::writer ("wav", f, 48000, 2, 24))
                    audiofile::write (*w, b, 0, b.getNumSamples());
            };
            kf::Random rnd (7);
            const double pi = kf::pi<double>;
            write ("Drums/Kick Deep.wav", 0.6, [&] (double t) { return (float) (0.9 * std::exp (-t * 9) * std::sin (2 * pi * (50 + 120 * std::exp (-t * 30)) * t)); });
            write ("Drums/Snare Tight.wav", 0.4, [&] (double t) { return (float) (0.7 * std::exp (-t * 14) * (rnd.nextFloat() * 2 - 1)); });
            write ("Drums/Hat Closed.wav", 0.15, [&] (double t) { return (float) (0.5 * std::exp (-t * 40) * (rnd.nextFloat() * 2 - 1)); });
            write ("Drums/Breakbeat 96bpm.wav", 2.5, [&] (double t)
            {
                const double beat = std::fmod (t * 96 / 60, 1.0), half = std::fmod (t * 96 / 30, 2.0);
                return (float) (0.8 * std::exp (-beat * 7) * std::sin (2 * pi * 60 * t) * (half < 1 ? 1.0 : 0.4) + 0.2 * std::exp (-std::fmod (t * 96 / 30, 1.0) * 10) * (rnd.nextFloat() * 2 - 1));
            });
            write ("Loops/Pad Swell 120bpm.wav", 4.0, [&] (double t) { return (float) (0.5 * std::sin (pi * t / 4) * (std::sin (2 * pi * 220 * t) + 0.5 * std::sin (2 * pi * 277 * t))); });
            write ("Loops/Pluck Arp 120bpm.wav", 2.0, [&] (double t) { return (float) (0.7 * std::exp (-std::fmod (t * 4, 1.0) * 6) * std::sin (2 * pi * 440 * t)); });
            write ("Vocals/Ooh Stack.wav", 1.8, [&] (double t) { return (float) (0.6 * std::sin (pi * t / 1.8) * std::sin (2 * pi * 330 * t + std::sin (2 * pi * 5 * t))); });
            auto midi = [&] (const kf::String& name, std::vector<std::array<int, 3>> notes)   // start, length (sixteenths), pitch
            {
                kf::midi::MidiFile mf;
                mf.setTicksPerQuarterNote (480);
                kf::midi::Sequence seq;
                for (auto& n : notes)
                {
                    seq.addEvent (kf::midi::Message::noteOn (1, n[2], (std::uint8_t) 100).withTimeStamp (n[0] * 120));
                    seq.addEvent (kf::midi::Message::noteOff (1, n[2]).withTimeStamp ((n[0] + n[1]) * 120));
                }
                seq.updateMatchedPairs();
                mf.addTrack (seq);
                const auto f = sounds.getChildFile (name);
                f.getParentDirectory().createDirectory();
                kf::FileOutputStream out (f);
                mf.writeTo (out);
            };
            std::vector<std::array<int, 3>> chords;
            const int prog[4][3] { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
            for (int b = 0; b < 4; ++b) for (int k = 0; k < 3; ++k) chords.push_back ({ b * 16, 15, prog[b][k] });
            midi ("MIDI/Chords Am F C G.mid", chords);
            std::vector<std::array<int, 3>> bass;
            const int roots[] { 45, 41, 36, 43 };
            for (int b = 0; b < 4; ++b) for (int i = 0; i < 4; ++i) bass.push_back ({ b * 16 + i * 4, 3, roots[b] + (i == 3 ? 7 : 0) });
            midi ("MIDI/Bass Eighths.mid", bass);
            auto& sv = window->library();
            library::Settings ls;
            ls.folders = { sounds.getFullPathName().toStdString() };
            ls.asked = true;
            for (auto* sub : { "", "/Drums", "/Loops" }) ls.open.insert (sounds.getFullPathName().toStdString() + sub);
            ls.favourites = { sounds.getChildFile ("Drums/Breakbeat 96bpm.wav").getFullPathName().toStdString(),
                              sounds.getChildFile ("Loops").getFullPathName().toStdString() };
            const auto store = lib.getChildFile ("Store");
            store.createDirectory();
            store.getChildFile ("Library Settings.json").replaceWithText (library::toJson (ls));
            sv.useStore (store);
            sv.scanner().waitUntilDone (20000);
            window->browserWidth = 360;
            window->showBrowser (Browser::Tab::Files);
            for (size_t i = 0; i < sv.shown().size(); ++i)
                if (library::nameOf (sv.shown()[i].path) == "Breakbeat 96bpm.wav") sv.list().selectRow ((int) i);
            shoot ("34-sounds");
            sv.settings().flat = true;
            sv.settings().shuffled = true;
            sv.settings().seed = 31;
            sv.refreshRows();
            for (size_t i = 0; i < sv.shown().size(); ++i)
                if (library::nameOf (sv.shown()[i].path) == "Chords Am F C G.mid") sv.list().selectRow ((int) i);
            shoot ("35-sounds-all-items-shuffled");
            // Drums only (0106): each with its kind, read from its name or heard.
            sv.settings().shuffled = false;
            sv.settings().drumsOnly = true;
            sv.refreshRows();
            if (! sv.shown().empty()) sv.list().selectRow (0);
            shoot ("43-sounds-drums");
            sv.settings().drumsOnly = false;
            sv.settings().flat = false;
            sv.settings().shuffled = false;
            sv.useStore (LibraryView::defaultStore());   // not left pointing at the demo
            lib.deleteRecursively();
            window->browserWidth = 320;
        }
        window->hideBrowser();
        // The lower zone shut (decision 0094): a bar along the bottom to open it from.
        window->hideLowerZone();
        shoot ("36-lower-zone-shut");
        window->showLowerZone();
        // An audio clip in the sample editor (decision 0036).
        for (auto& t : c.project.tracks)
            if (t.name == "Vocal" && ! t.clips().empty()) c.selectClip (t.clips().front().id);
        c.zoneTab = ZoneTab::Editor;
        c.viewChanged();
        shoot ("11-sample-editor");
        // The analysers, while a sine plays out of the master (decision 0044).
        if (auto* f = c.engine.fader (c.project.master.id))
            for (int i = 0; i < Fader::tapSize; ++i)
            {
                const float v = 0.5f * std::sin ((float) i * 0.0628f) + 0.1f * std::sin ((float) i * 0.9f);
                f->tapL[(size_t) i] = v;
                f->tapR[(size_t) i] = v * 0.8f;
            }
        c.zoneTab = ZoneTab::Meters;
        c.viewChanged();
        kf::messages::runDispatchLoopUntil (200);
        shoot ("14-meters");
        // The Plug-in Manager's window (decision 0047), its contents drawn on their own.
        {
            PluginManagerView manager (c);   // Kalibre's own view (0197)
            manager.setSize (1040, 560);
            manager.refresh();
            shootView (manager, "15-plugin-manager");
        }
        // The Articulation Manager's window (decision 0072): Note Position Fixer's test maps imported.
        {
            c.articulationFolder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreRender-articulations");
            c.articulationFolder.deleteRecursively();
            const kf::File fixtures = kf::File (KALIBRE_SOURCE_DIR).getChildFile ("Tests/fixtures/articulations");
            c.importArticulationMaps ({ fixtures.getChildFile ("Test Strings.expressionmap"), fixtures.getChildFile ("Test Strings.reabank"),
                                        fixtures.getChildFile ("Test Strings.plist") });
            // Two articulations given their own delays (decision 0082).
            c.setArticulationDelay ("Violins", { 0 }, -40);
            c.setArticulationDelay ("Violins", { 2 }, 25);
            ArticulationManagerView manager (c);   // Kalibre's own view (0197)
            manager.setSize (900, 420);
            manager.refresh();
            for (int i = 0; i < (int) manager.shownRows().size(); ++i)
                if (manager.shownRows()[(size_t) i].map.name == "Violins") manager.choose (i);
            manager.chooseArticulation (0);
            shootView (manager, "24-articulation-manager");
            // A folder imported with its folders, as Art Conductor's are filed (0185).
            {
                const auto top = c.articulationFolder.getChildFile ("Art Conductor");
                for (auto* lib : { "Spitfire/Albion ONE", "Spitfire/Spitfire Symphonic Strings", "Orchestral Tools/Berlin Strings" })
                {
                    top.getChildFile (lib).createDirectory();
                    fixtures.getChildFile ("Test Strings.expressionmap").copyFileTo (top.getChildFile (lib).getChildFile ("Strings.expressionmap"));
                }
                c.importArticulationMaps ({ top });
                manager.refresh();
                for (int i = 0; i < (int) manager.shownRows().size(); ++i)
                    if (kf::String (manager.shownRows()[(size_t) i].map.folder).contains ("Albion")) { manager.choose (i); break; }
                shootView (manager, "24b-articulation-folders");
            }
            c.dismiss();
        }
        // The Container (decision 0055): three plug-ins, one on a band, one on the sides.
        {
            const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums Bus");
            const Id dev = edit::addDevice (c.project, t, containerRef(), DeviceRole::AudioFx);
            c.focusTrack = t;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            if (auto* box = kfOf<ContainerProcessor> (engine.deviceInstance (dev)))
            {
                auto put = [&] (int i, const char* id, const char* name)
                {
                    PluginRef r { "Kalibre", id, name };
                    kf::String error;
                    box->loadPlugin (i, r, error);
                    box->slot (i).ref.name = name;   // shown as a plug-in would be
                };
                put (0, "test-gain:0", "Pro-Q 3");
                put (1, "test-gain:-3", "Saturn 2");
                put (2, "test-latency:64", "Valhalla Room");
                auto set = [] (kf::audio::RangedParameter* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); };
                set (box->slot (1).low, 2000.0f);
                set (box->slot (1).high, 9000.0f);
                set (box->slot (1).gainDb, -2.5f);
                set (box->slot (2).width, 2.0f);
                set (box->slot (2).pan, -0.2f);
                box->slot (0).solo->setValueNotifyingHost (0.0f);
                box->matchLoudness->setValueNotifyingHost (1.0f);
                if (box->onSlotsChanged) box->onSlotsChanged();
            }
            window->lowerHeight = 360;
            shoot ("17-container");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, t);
            c.refresh();
        }
        // The Multiband (decision 0126): four bands, plug-ins on two, a drum loop's spectrum.
        {
            const Id t = edit::addTrack (c.project, TrackKind::Track, "Mix Bus");
            const Id dev = edit::addDevice (c.project, t, multibandRef(), DeviceRole::AudioFx);
            c.focusTrack = t;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            if (auto* mb = kfOf<MultibandProcessor> (engine.deviceInstance (dev)))
            {
                mb->setBands (4);
                auto put = [&] (int b, int i, const char* id, const char* name)
                {
                    PluginRef r { "Kalibre", id, name };
                    kf::String error;
                    mb->loadPlugin (b, i, r, error);
                };
                put (0, 0, "test-gain:0", "Pro-C 2");
                put (2, 0, "test-gain:-2", "Saturn 2");
                put (2, 1, "test-gain:0", "Pro-Q 3");
                // Something to see: noise and two tones through it.
                kf::audio::Buffer<float> b (2, 512);
                kf::midi::Buffer none;
                kf::Random rnd (3);
                for (int k = 0; k < 8; ++k)
                {
                    for (int i = 0; i < 512; ++i)
                    {
                        const float x = 0.08f * (rnd.nextFloat() - 0.5f) + 0.3f * std::sin ((float) (k * 512 + i) * 0.0131f) + 0.1f * std::sin ((float) (k * 512 + i) * 0.39f);
                        b.setSample (0, i, x);
                        b.setSample (1, i, x);
                    }
                    engine.deviceInstance (dev)->processBlock (b, none);   // as the engine holds it (stage 6)
                }
            }
            window->lowerHeight = 380;
            shoot ("47-multiband");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, t);
            c.refresh();
        }
        // Stereo Split (decision 0127): Left, Middle, Right, plug-ins on two parts; a mix spread across the speakers.
        {
            const Id t = edit::addTrack (c.project, TrackKind::Track, "Mix Bus");
            const Id dev = edit::addDevice (c.project, t, stereoSplitRef(), DeviceRole::AudioFx);
            c.focusTrack = t;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            if (auto* ss = kfOf<StereoSplitProcessor> (engine.deviceInstance (dev)))
            {
                auto put = [&] (int p, int i, const char* id, const char* name)
                {
                    PluginRef r { "Kalibre", id, name };
                    kf::String error;
                    ss->loadPlugin (p, i, r, error);
                };
                put (StereoSplitProcessor::left, 0, "test-gain:0", "ValhallaRoom");
                put (StereoSplitProcessor::middle, 0, "test-gain:0", "Pro-C 2");
                put (StereoSplitProcessor::middle, 1, "test-gain:0", "Pro-Q 3");
                // Something to see: a bass in the middle, a pad leaning left, hats on the right, a little noise.
                kf::audio::Buffer<float> b (2, 512);
                kf::midi::Buffer none;
                kf::Random rnd (5);
                for (int k = 0; k < 12; ++k)
                {
                    for (int i = 0; i < 512; ++i)
                    {
                        const float n = (float) (k * 512 + i);
                        const float bass = 0.35f * std::sin (n * 0.0105f), pad = 0.12f * std::sin (n * 0.061f) + 0.08f * std::sin (n * 0.092f);
                        const float hats = 0.05f * (rnd.nextFloat() - 0.5f) + 0.06f * std::sin (n * 0.71f), air = 0.01f * (rnd.nextFloat() - 0.5f);
                        b.setSample (0, i, bass + pad + 0.15f * hats + air);
                        b.setSample (1, i, bass + 0.35f * pad + hats - air);
                    }
                    engine.deviceInstance (dev)->processBlock (b, none);   // as the engine holds it (stage 6)
                }
            }
            window->lowerHeight = 380;
            shoot ("48-stereo-split");
            if (auto* ss = kfOf<StereoSplitProcessor> (engine.deviceInstance (dev)))
            {
                ss->setMode (StereoSplitProcessor::Mode::middleSides);
                PluginRef r { "Kalibre", "test-gain:0", "MicroShift" };
                kf::String error;
                ss->loadPlugin (StereoSplitProcessor::sides, 0, r, error);
            }
            shoot ("49-stereo-split-sides");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, t);
            c.refresh();
        }
        // The Note Splitter (decision 0083): a chord's notes to four string sections.
        {
            const Id st = edit::addTrack (c.project, TrackKind::Track, "Strings Chords");
            const Id dev = edit::addDevice (c.project, st, noteSplitterRef(), DeviceRole::MidiFx);
            std::vector<Id> to;
            for (const char* name : { "Violins I", "Violins II", "Violas" }) to.push_back (edit::addTrack (c.project, TrackKind::Track, name, st));
            to.push_back (0);   // the cellos not chosen yet
            c.project.device (dev)->midiTo = to;
            c.focusTrack = st;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            window->lowerHeight = 340;
            shoot ("25-note-splitter");
            window->lowerHeight = 320;
            for (auto id : to) if (id) edit::removeTrack (c.project, id);
            edit::removeTrack (c.project, st);
            c.refresh();
        }
        // Fix Note Timings and Volume's question (decision 0085).
        {
            kf::ui::QuestionView w (Arrange::fixNotesDialog ({}), 1440.0f, 900.0f);   // its own window, as asked
            w.setBounds ({ 0, 0, w.bounds().w, w.bounds().h });
            shootView (w, "27-fix-note-timings-and-volume");
        }
        // Each note's own delay in the piano roll's lane (decision 0082).
        {
            const auto& chords = c.project.tracks[1].clips();
            if (! chords.empty())
            {
                const Id clip = chords.front().id;
                int k = 0;
                for (auto& n : c.project.clip (clip)->midi.notes) n.delayMs = (k++ % 3 == 0) ? 40.0 : (k % 3 == 1 ? -25.0 : 0.0);
                c.focusTrack = c.project.tracks[1].id;
                c.selectClip (clip);
                c.refresh();
                PianoRoll roll (c);
                roll.setSize (1100, 420);
                roll.showLane (-6);
                shootView (roll, "26-note-delay-lane");
                for (auto& n : c.project.clip (clip)->midi.notes) n.delayMs = 0;
                c.refresh();
            }
        }
        // The toolbox (decision 0092): Control-right-click over the arrangement and the piano roll.
        {
            auto snap = [&] (kf::ui::View& v, const kf::String& name) { shootView (v, name); };
            c.chooseTool (tools::Area::Arrange, tools::Tool::Split);
            {
                ToolBox box (c, tools::Area::Arrange);   // Kalibre's own view (0197)
                box.hovered = 6;   // the pointer on Mute
                snap (box, "28-toolbox-arrangement");
            }
            c.chooseTool (tools::Area::Roll, tools::Tool::Line, 2);
            {
                ToolBox box (c, tools::Area::Roll);
                snap (box, "29-toolbox-piano-roll");
            }
            // A range on two tracks, and muted notes drawn hollow.
            const auto& chords = c.project.tracks[1].clips();
            if (! chords.empty())
            {
                const Id clip = chords.front().id;
                int k = 0;
                for (auto& n : c.project.clip (clip)->midi.notes) n.muted = (k++ % 4 == 1);
                c.selectClip (clip);
                c.selectedNotes.clear();
                std::vector<Id> shown;
                for (auto& t : c.project.tracks) if (t.name == "Strings" || t.name == "Vocal") shown.push_back (t.id);
                c.range = { shown, PPQ * 5, PPQ * 11 };
                c.zoneTab = ZoneTab::Editor;
                c.editor = EditorKind::PianoRoll;
                c.chooseTool (tools::Area::Arrange, tools::Tool::Range);
                c.refresh();
                shoot ("30-range-and-muted-notes");
                for (auto& n : c.project.clip (clip)->midi.notes) n.muted = false;
                c.range = {};
                c.chooseTool (tools::Area::Arrange, tools::Tool::Select);
                c.chooseTool (tools::Area::Roll, tools::Tool::Select);
                c.zoneTab = ZoneTab::Devices;
                c.refresh();
            }
        }
        // An FX track (decision 0172): Reverberator over the master for two clips, the
        // first fading out as the second fades in.
        {
            const Id ft = edit::addTrack (c.project, TrackKind::Fx, "FX");
            edit::moveTrack (c.project, ft, c.project.tracks.front().id, 0);   // at the top, in view
            c.project.track (ft)->colour = 0xffB48EDB;
            for (auto& sp : jsfxDevices())
                if (kf::String (sp.id) == "reverberator") edit::addDevice (c.project, ft, jsfxRef (sp), sp.role);
            const Id a1 = edit::addMidiClip (c.project, ft, PPQ * 4, PPQ * 8);
            const Id a2 = edit::addMidiClip (c.project, ft, PPQ * 10, PPQ * 6);
            c.project.clip (a1)->name = "Wash";
            c.project.clip (a2)->name = "Tail";
            c.project.clip (a1)->audio.fadeIn = 0.6;
            c.project.clip (a1)->audio.fadeOut = 1.2;
            c.project.clip (a2)->audio.fadeIn = 1.2;
            c.project.clip (a2)->audio.fadeOut = 0.4;
            // Each clip with its own automation of the reverb's Mix (0173): a rise in the first, a fall in the second.
            {
                AutomationLane lane;
                lane.id = c.project.newId();
                lane.target.kind = AutoTarget::Kind::DeviceParam;
                lane.target.device = c.project.track (ft)->devices.empty() ? 0 : c.project.track (ft)->devices.front().id;
                lane.target.param = 0;
                lane.target.paramName = "Mix";
                lane.points = { { PPQ * 4, 0.2 }, { PPQ * 11, 0.9 }, { PPQ * 12, 0.9 }, { PPQ * 15, 0.3 } };
                const Project was = c.project;
                c.project.track (ft)->automation.push_back (lane);
                fxtracks::carryAutomation (was, c.project);
            }
            c.focusTrack = ft;
            c.selectedTracks = { ft };
            c.selectClip (a1, false);
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            window->lowerHeight = 420;
            for (int i = 0; i < 10; ++i) kf::messages::runDispatchLoopUntil (40);
            shoot ("64-fx-track");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, ft);
            c.selectedClip = 0;
            c.refresh();
        }
        // The family's JSFX in the rack (decision 0066): Reese Basser, then Reverberator.
        {
            const Id jt = edit::addTrack (c.project, TrackKind::Track, "Reese");
            for (auto& sp : jsfxDevices())
                if (kf::String (sp.id) == "reese-basser" || kf::String (sp.id) == "reverberator") edit::addDevice (c.project, jt, jsfxRef (sp), sp.role);
            c.focusTrack = jt;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            window->lowerHeight = 480;
            for (int i = 0; i < 10; ++i) kf::messages::runDispatchLoopUntil (40);   // their windows draw on a timer
            shoot ("21-jsfx-devices");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, jt);
            c.refresh();
        }
        // AutoCC in the rack (decision 0147), before Kalibre Synth, a key held so its playhead runs.
        {
            const Id at = edit::addTrack (c.project, TrackKind::Track, "Violins 1");
            Id autoccDevice = 0;
            for (auto& sp : jsfxDevices())
                if (kf::String (sp.id) == "autocc") autoccDevice = edit::addDevice (c.project, at, jsfxRef (sp), sp.role);
            edit::addDevice (c.project, at, synthRef(), DeviceRole::Instrument);
            c.focusTrack = at;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            window->lowerHeight = 600;
            if (auto* inst = engine.deviceInstance (autoccDevice))
            {
                inst->prepareToPlay (48000, 512);
                kf::audio::Buffer<float> b (2, 512);
                for (int i = 0; i < 120; ++i)
                {
                    kf::midi::Buffer m;
                    if (i == 0) m.addEvent (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100), 0);
                    b.clear();
                    inst->processBlock (b, m);
                }
            }
            for (int i = 0; i < 12; ++i) kf::messages::runDispatchLoopUntil (40);   // its window draws on a timer
            shoot ("21b-autocc");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, at);
            c.refresh();
        }
        // Modulators in the rack (decision 0148): an LFO on the Synth's cutoff and
        // resonance, an ADSR on its oscillators' mix, and a wavetable drawn by hand (0149).
        {
            const Id mt = edit::addTrack (c.project, TrackKind::Track, "Pad");
            const Id synth = edit::addDevice (c.project, mt, synthRef(), DeviceRole::Instrument);
            c.focusTrack = mt;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            auto name = [&] (int param) { auto* inst = engine.deviceInstance (synth); auto* p = inst ? inst->getParameters()[param] : nullptr; return p ? p->getName (64) : kf::String ("Control"); };
            const Id lfo = c.addModulator (mt, ModKind::Lfo);
            c.addModulatorTarget (mt, lfo, synth, 6, name (6));
            c.addModulatorTarget (mt, lfo, synth, 7, name (7));
            const Id env = c.addModulator (mt, ModKind::Adsr);
            c.addModulatorTarget (mt, env, synth, 4, name (4));
            const Id table = c.addModulator (mt, ModKind::Wavetable);
            c.addModulatorTarget (mt, table, synth, 5, name (5));
            // A shape drawn on it (0149): a rise, a held top, a fall in steps.
            c.apply ("Draw", [&] (Project& p)
            {
                for (auto& m : p.track (mt)->modulators)
                    if (m.id == table)
                    {
                        m.table = modulation::drawable (m.table);
                        modulation::drawLine (m.table, 0.0, -0.9, 0.3, 0.9);
                        modulation::drawLine (m.table, 0.3, 0.9, 0.5, 0.9);
                        for (int k = 0; k < 4; ++k) modulation::drawLine (m.table, 0.5 + k * 0.125, 0.6 - k * 0.45, 0.5 + (k + 1) * 0.125 - 0.001, 0.6 - k * 0.45);
                    }
            });
            // A Random Shape (0150), a fixed roll so the picture is the same each time.
            const Id chance = c.addRandomModulator (mt);
            c.apply ("Roll", [&] (Project& p)
            {
                for (auto& m : p.track (mt)->modulators)
                    if (m.id == chance) m.table = modulation::randomShape (11);
            });
            c.addModulatorTarget (mt, chance, synth, 7, name (7));
            window->lowerHeight = 420;
            c.refresh();
            for (int i = 0; i < 6; ++i) kf::messages::runDispatchLoopUntil (40);
            shoot ("21c-modulators");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, mt);
            c.refresh();
        }
        // Legato Creator either side of Kalibre Synth, and Audio Drawer, in the rack (decision 0153).
        // Filter Drawer, EQ Drawer and Waveshape Drawer, each alone (decision 0154); Audio Gen (0156); Audio Visualizer (0250).
        for (const char* which : { "legato", "drawer", "filter-drawer", "eq-drawer", "waveshape-drawer", "audio-gen", "audio-visualizer" })
        {
            const bool legato = kf::String (which) == "legato";
            const Id jt = edit::addTrack (c.project, TrackKind::Track, legato ? "Violins" : kf::String (which) == "audio-gen" ? "Drums" : "Drawn");
            for (auto& sp : jsfxDevices())
            {
                const kf::String id (sp.id);
                if (legato && (id == "legato-creator-midi" || id == "legato-creator")) edit::addDevice (c.project, jt, jsfxRef (sp), sp.role);
                if (kf::String (which) == "drawer" && id == "audio-drawer") edit::addDevice (c.project, jt, jsfxRef (sp), sp.role);
                if (id == which) edit::addDevice (c.project, jt, jsfxRef (sp), sp.role);
            }
            // The two halves alone, so both windows show: in a song the instrument goes between them.
            c.focusTrack = jt;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            window->lowerHeight = legato ? 420 : 720;
            const bool pictures = kf::String (which) == "audio-visualizer";   // the Mountains, a chord and a beat playing
            auto* heard = pictures ? engine.deviceInstance (c.project.track (jt)->devices.front().id) : nullptr;
            if (heard != nullptr) for (auto* p : heard->getParameters()) if (p->getName (64) == "Visualizer") p->setValueNotifyingHost (8.0f / 24.0f);
            double at = 0;
            for (int i = 0; i < (heard != nullptr ? 60 : 12); ++i)
            {
                for (int k = 0; heard != nullptr && k < 4; ++k)
                {
                    kf::audio::Buffer<float> b (2, 480);
                    kf::midi::Buffer none;
                    for (int n = 0; n < 480; ++n, at += 1.0 / 48000)
                    {
                        double v = 0.5 * std::sin (346 * at) * std::exp (-9 * std::fmod (at, 0.5));
                        for (double f : { 220.0, 277.2, 329.6, 660.0, 1318.5, 2637.0 }) v += 0.06 * std::sin (6.2832 * f * at) * (0.6 + 0.4 * std::sin (at * f / 90));
                        b.setSample (0, n, (float) v); b.setSample (1, n, (float) v);
                    }
                    heard->processBlock (b, none);
                }
                kf::messages::runDispatchLoopUntil (40);   // their windows draw on a timer
            }
            const kf::String w (which);
            shoot (legato ? "21e-legato-creator" : w == "drawer" ? "21f-audio-drawer" : "21g-" + w);
            window->lowerHeight = 320;
            edit::removeTrack (c.project, jt);
            c.refresh();
        }
        // A Clip Launcher track's launcher in the rack (decision 0152): loops and rendered clips, some on.
        {
            const Id lt = edit::addTrack (c.project, TrackKind::Launcher, "Loops");
            const Id dev = c.project.track (lt)->devices.front().id;
            c.focusTrack = lt;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            if (auto* cl = kfOf<ClipLauncherProcessor> (engine.deviceInstance (dev)))
            {
                const auto folder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-render-launcher");
                folder.createDirectory();
                auto sound = [&] (const kf::String& name, double seconds)
                {
                    const auto f = folder.getChildFile (name + ".wav");
                    if (f.existsAsFile()) return f.getFullPathName().toStdString();
                    kf::audio::Buffer<float> b (2, (int) (48000 * seconds));
                    for (int i = 0; i < b.getNumSamples(); ++i)
                        for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.2f * (float) std::sin (i * 0.05));
                    if (auto w = audiofile::writer ("wav", f, 48000, 2, 24))
                        audiofile::write (*w, b, 0, b.getNumSamples());
                    return f.getFullPathName().toStdString();
                };
                auto g = cl->grid();
                g.at (0, 0) = { "Drums 120bpm", sound ("Drums 120bpm", 2.0), 4.0, true };
                g.at (0, 1) = { "Drums Fill", sound ("Drums Fill", 2.0), 4.0, false };
                g.at (1, 0) = { "Bass Riff", sound ("Bass Riff", 4.0), 8.0, true };
                g.at (1, 1) = { "Bass Octaves", sound ("Bass Octaves", 4.0), 8.0, false };
                g.at (2, 0) = { "Pad Swell", sound ("Pad Swell", 8.0), 16.0, true };
                g.at (2, 2) = { "Riff", sound ("Riff", 4.0), 8.0, false };
                g.at (3, 1) = { "Shaker", sound ("Shaker", 1.0), 2.0, true };
                cl->setGrid (g);
            }
            window->lowerHeight = 420;
            c.refresh();
            for (int i = 0; i < 6; ++i) kf::messages::runDispatchLoopUntil (40);
            shoot ("21d-clip-launcher");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, lt);
            c.refresh();
        }
        // Instant Virtual Instrument in the rack (decision 0067), its demo loaded.
        {
            const Id it = edit::addTrack (c.project, TrackKind::Track, "Instant");
            const Id dev = edit::addDevice (c.project, it, instantVirtualInstrumentRef(), DeviceRole::Instrument);
            c.focusTrack = it;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            if (auto* inst = engine.deviceInstance (dev)) loadInstantVirtualInstrumentDemo (*inst);
            window->lowerHeight = 520;
            for (int i = 0; i < 40; ++i) kf::messages::runDispatchLoopUntil (50);   // its analysis, in the background
            shoot ("22-instant-virtual-instrument");
            window->lowerHeight = 320;
            edit::removeTrack (c.project, it);
            c.refresh();
        }
        // The family's ReaImGui tools in the rack (decision 0068), one at a time.
        for (const char* id : { "starting-blocks", "starting-blocks-notation", "midi-catalogue", "orchestration-helper" })
        {
            const Id tt = edit::addTrack (c.project, TrackKind::Track, "Tools");
            for (auto& sp : luaTools())
                if (kf::String (sp.id) == id) edit::addDevice (c.project, tt, luaToolRef (sp), DeviceRole::MidiFx);
            c.focusTrack = tt;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            window->lowerHeight = 560;
            for (int i = 0; i < 12; ++i) kf::messages::runDispatchLoopUntil (40);   // the script draws on a timer
            shoot ("23-" + kf::String (id));
            if (kf::String (id) == "orchestration-helper")
            {
                // Typed into its search box, as from the keyboard.
                // Its panel, Kalibre's own view in the rack (the innermost: the script's own window).
                auto* ed = findView<kal::DevicePanel> (window.main, [] (kal::DevicePanel& p) { return p.device.getName() == "Orchestration Helper"; });
                if (ed != nullptr)
                {
                    // To the script's view, which takes the keys.
                    for (auto ch : std::string ("trombone"))
                        for (auto* v : ed->children()) if (v->keyPressed (kf::ui::Key (std::toupper ((unsigned char) ch), {}, (char32_t) ch))) break;
                    for (int i = 0; i < 12; ++i) kf::messages::runDispatchLoopUntil (40);
                    shoot ("23-orchestration-helper-search");
                }
                else std::printf ("no Orchestration Helper window found\n");
            }
            window->lowerHeight = 320;
            edit::removeTrack (c.project, tt);
            c.refresh();
        }
        // Kalibre's own synth and sampler, side by side (decision 0039).
        {
            const Id synthTrack = edit::addTrack (c.project, TrackKind::Track, "Synth");
            edit::addDevice (c.project, synthTrack, synthRef(), DeviceRole::Instrument);
            edit::addDevice (c.project, synthTrack, samplerRef(), DeviceRole::Instrument);
            c.focusTrack = synthTrack;
            c.zoneTab = ZoneTab::Devices;
            c.refresh();
            window->lowerHeight = 380;
            shoot ("13-synth-and-sampler");
        // File > Export...: every export in one window (0181).
        {
            window->exportChoices();
            shoot ("38-export-window");
            if (auto* a = uikf::askedOnScreen()) a->answer (0);
            kf::messages::runDispatchLoopUntil (50);
        }
        // File > Import...: every import in one window (0189).
        {
            window->importChoices();
            shoot ("38-import-window");
            if (auto* a = uikf::askedOnScreen()) a->answer (0);
            kf::messages::runDispatchLoopUntil (50);
        }
        // What Export the Mix asks first (0097).
        {
            window->exportAudio (false);
            shoot ("38-export-question");
            if (auto* a = uikf::askedOnScreen()) a->answer (0);
            kf::messages::runDispatchLoopUntil (50);
        }
            // Kalibre Sampler cutting a drum loop at its hits, a key each (0095).
            {
                const Id slicer = edit::addTrack (c.project, TrackKind::Track, "Slicer");
                const Id dev = edit::addDevice (c.project, slicer, samplerRef(), DeviceRole::Instrument);
                c.focusTrack = slicer;
                c.refresh();
                kf::messages::runDispatchLoopUntil (100);
                const auto loopFile = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-render-break.wav");
                {
                    kf::audio::Buffer<float> b (2, 96000);
                    kf::Random rnd (3);
                    const double pi = kf::pi<double>;
                    for (int i = 0; i < b.getNumSamples(); ++i)
                    {
                        const double t = i / 48000.0, beat = std::fmod (t * 2, 1.0), eighth = std::fmod (t * 4, 1.0);
                        const bool kick = ((int) (t * 2) % 2) == 0;
                        const float v = (float) ((kick ? 0.9 * std::sin (2 * pi * 55 * t) : 0.6 * (rnd.nextFloat() * 2 - 1)) * std::exp (-beat * 9)
                                                 + 0.25 * (rnd.nextFloat() * 2 - 1) * std::exp (-eighth * 30));
                        b.setSample (0, i, v);
                        b.setSample (1, i, v);
                    }
                    loopFile.deleteFile();
                    if (auto w = audiofile::writer ("wav", loopFile, 48000, 2, 24))
                        audiofile::write (*w, b, 0, b.getNumSamples());
                }
                if (auto* sampler = kfOf<KalibreSampler> (c.engine.deviceInstance (dev)))
                {
                    kf::String error;
                    sampler->load (loopFile, error);
                    auto& mode = sampler->parameter (KalibreSampler::Mode);
                    mode.setValueNotifyingHost (mode.convertTo0to1 (1.0f));
                }
                kf::messages::runDispatchLoopUntil (300);
                shoot ("37-sampler-slices");
                edit::removeTrack (c.project, slicer);
                c.focusTrack = synthTrack;
                c.refresh();
                loopFile.deleteFile();
            }
            // Kalibre Drums (decision 0105): a kit of samples and a synth on a pad, a beat in its steps.
            {
                const Id drumTrack = edit::addTrack (c.project, TrackKind::Track, "Drums");
                const Id dev = edit::addDevice (c.project, drumTrack, drumsRef(), DeviceRole::Instrument);
                c.focusTrack = drumTrack;
                c.refresh();
                if (auto* dm = kfOf<DrumMachine> (c.engine.deviceInstance (dev)))
                {
                    auto kit = dm->kit();
                    const char* names[] { "Kick 808", "Snare Tight", "", "HH Closed 2", "HH Open", "Tom Low", "Tom High", "Crash 1" };
                    for (int i = 0; i < 8; ++i)
                    {
                        if (names[i][0] == 0) continue;
                        const auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-render-drums").getChildFile (kf::String (names[i]) + ".wav");
                        f.getParentDirectory().createDirectory();
                        kf::audio::Buffer<float> b (2, 9600);
                        for (int n = 0; n < b.getNumSamples(); ++n)
                            for (int ch = 0; ch < 2; ++ch) b.setSample (ch, n, (float) (0.5 * std::sin (n * 0.05 * (i + 1)) * std::exp (-n / 2000.0)));
                        f.deleteFile();
                        if (auto w = audiofile::writer ("wav", f, 48000, 2, 24))
                            audiofile::write (*w, b, 0, b.getNumSamples());
                        kit.pads[(size_t) i].sample = f.getFullPathName().toStdString();
                    }
                    kit.pads[2].plugin = synthRef();
                    kit.pads[0].pan = 0;
                    kit.pads[3].volumeDb = -4;
                    const int hits[8][16] = {
                        { 1,0,0,0, 0,0,0,0, 1,0,1,0, 0,0,0,0 }, { 0,0,0,0, 1,0,0,0, 0,0,0,0, 1,0,0,1 }, { 0,0,0,0, 0,0,0,0, 0,0,0,0, 1,0,0,0 },
                        { 1,0,1,0, 1,0,1,0, 1,0,1,0, 1,0,0,0 }, { 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,1,0 }, { 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,1,0,0 },
                        { 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0 }, { 1,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0 } };
                    for (int l = 0; l < 8; ++l)
                        for (int st = 0; st < 16; ++st) kit.pattern.lanes[(size_t) l].velocity[(size_t) st] = hits[l][st] ? (st % 4 == 0 ? 120 : 90) : 0;
                    dm->setKit (kit);
                }
                c.zoneTab = ZoneTab::Devices;
                window->lowerHeight = 380;
                c.refresh();
                kf::messages::runDispatchLoopUntil (300);
                shoot ("42-kalibre-drums");
                edit::removeTrack (c.project, drumTrack);
                c.focusTrack = synthTrack;
                c.refresh();
            }
            // Drum Pads (decision 0128): sixteen of 128 pads, samples and a synth, a pad muted, the kick chosen.
            {
                const Id padTrack = edit::addTrack (c.project, TrackKind::Track, "Pads");
                const Id dev = edit::addDevice (c.project, padTrack, drumPadsRef(), DeviceRole::Instrument);
                c.focusTrack = padTrack;
                c.refresh();
                if (auto* dp = kfOf<DrumPadsProcessor> (c.engine.deviceInstance (dev)))
                {
                    auto kit = dp->kit();
                    const std::pair<int, const char*> sounds[] { { 36, "Kick 808" }, { 37, "Rim Dry" }, { 38, "Snare Tight" }, { 40, "Snare Ghost" },
                                                                 { 42, "HH Closed 2" }, { 44, "HH Pedal" }, { 46, "HH Open" }, { 45, "Tom Low" },
                                                                 { 48, "Tom High" }, { 49, "Crash 1" }, { 51, "Ride Bell" }, { 60, "Shaker" }, { 72, "Vox Hey" } };
                    int n = 0;
                    for (auto& [pad, name] : sounds)
                    {
                        const auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-render-pads").getChildFile (kf::String (name) + ".wav");
                        f.getParentDirectory().createDirectory();
                        kf::audio::Buffer<float> b (2, 4800);
                        for (int i = 0; i < b.getNumSamples(); ++i)
                            for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, (float) (0.5 * std::sin (i * 0.04 * (++n % 7 + 1)) * std::exp (-i / 1500.0)));
                        f.deleteFile();
                        if (auto w = audiofile::writer ("wav", f, 48000, 2, 24))
                            audiofile::write (*w, b, 0, b.getNumSamples());
                        kit.pads[(size_t) pad].sample = f.getFullPathName().toStdString();
                    }
                    kit.pads[39].plugin = synthRef();
                    kit.pads[39].name = "Synth Clap";
                    kit.pads[36].volumeDb = -2.5;
                    kit.pads[36].pan = -0.2;
                    kit.pads[40].mute = true;
                    kit.pads[49].choke = 2;
                    kit.pads[51].choke = 2;
                    dp->setKit (kit);
                    dp->selected = 36;
                }
                c.zoneTab = ZoneTab::Devices;
                window->lowerHeight = 380;
                c.refresh();
                kf::messages::runDispatchLoopUntil (300);
                shoot ("50-drum-pads");
                edit::removeTrack (c.project, padTrack);
                c.focusTrack = synthTrack;
                c.refresh();
            }
            // A short zone: shown smaller to fit, its shape kept (decision 0058).
            window->lowerHeight = 250;
            shoot ("18-fitted-to-a-short-zone");
            window->lowerHeight = 320;
            c.focusTrack = c.project.tracks[1].id;
        }
        c.project.tracks[0].collapsed = false;
        c.showTempoLane = true;
        c.project.tempo.setTempos ({ { 0, 96, true }, { PPQ * 16, 120, false } });
        window->setTextSize (2.0f);
        c.zoneTab = ZoneTab::Editor;
        c.editor = EditorKind::PianoRoll;
        c.selectClip (c.project.tracks[5].clips().front().id);
        c.refresh();
        shoot ("8-text-200");
        // The smaller sizes too (the musician's ask): more of the song in the window.
        window->setTextSize (0.75f);
        shoot ("8-text-75");
        window->setTextSize (0.5f);
        shoot ("8-text-50");
        window->setTextSize (1.0f);
        // The Random button's song (decision 0101), from Kalibre's own instruments.
        c.randomSong ({}, 4242);
        window->hideBrowser();
        window->lowerHeight = 300;
        c.zoneTab = ZoneTab::Mixer;
        c.viewChanged();
        kf::messages::runDispatchLoopUntil (300);
        shoot ("40-random-song");
        ui::setHostView (nullptr, nullptr);
        drawSketches (plugins, out, scale);
    }
    scratch.deleteRecursively();
    kf::folders::useInstead ({});
    return 0;
}
