// The Clip Launcher device (decision 0152): clips that play in time with the
// song, chosen by buttons; samples and arrangement clips dragged in.

#include "Check.h"
#include "JuceForTests.h"   // JUCE, which Kalibre's headers no longer bring (an API move)
#include "Messages.h"
#include "MadeDevice.h"
#include "Arrange.h"
#include "BuiltinInstruments.h"
#include "ClipLauncherDevice.h"
#include "OwnProcessor.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "PluginManager.h"
#include "Theme.h"
#include "JuceLook.h"

using namespace kal;
using namespace juce;

namespace
{
struct Head : AudioPlayHead
{
    double ppq = 0, bpm = 120;
    bool playing = true, looping = false;
    double loopStart = 0, loopEnd = 0;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setPpqPosition (ppq);
        p.setBpm (bpm);
        p.setIsPlaying (playing);
        p.setIsLooping (looping);
        p.setLoopPoints (LoopPoints { loopStart, loopEnd });
        return p;
    }
};

// A sound whose every sample says where it is: index / length, left; minus that, right.
File rampFile (const String& name, int frames, double rate = 48000)
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-launcher-tests").getChildFile (name);
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    AudioBuffer<float> b (2, frames);
    for (int i = 0; i < frames; ++i) { b.setSample (0, i, (float) i / (float) frames); b.setSample (1, i, -(float) i / (float) frames); }
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os (f.createOutputStream());
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 2, 32, {}, 0));
    if (w) { os.release(); w->writeFromAudioSampleBuffer (b, 0, frames); }
    return f;
}

// The Clip Launcher as the engine holds it (OwnProcessor, stage 6): JUCE's calls go
// to `held`, the launcher's own to `p`.
struct Launcher
{
    Launcher() : held (std::make_unique<ClipLauncherProcessor>()), p (*kfOf<ClipLauncherProcessor> (&held)) {}
    OwnProcessor held;
    ClipLauncherProcessor& p;
};

// One block at `ppq`; the left channel back.
std::vector<float> play (AudioProcessor& p, Head& head, double ppq, int n = 512)
{
    head.ppq = ppq;
    AudioBuffer<float> b (2, n);
    MidiBuffer m;
    p.processBlock (b, m);
    return std::vector<float> (b.getReadPointer (0), b.getReadPointer (0) + n);
}
} // namespace

TEST ("clip launcher: a clip that's on plays locked to the song's beats, from where the song is; stopped, silence")
{
    Launcher launcher;
    auto& p = launcher.p;
    auto& held = launcher.held;
    Head head;
    held.setPlayHead (&head);
    held.prepareToPlay (48000, 512);
    // Four beats at 120 BPM: 2 s, 96000 frames.
    const auto f = rampFile ("ramp.wav", 96000);
    auto g = p.grid();
    g.at (0, 0) = { "Ramp", f.getFullPathName().toStdString(), 4.0, true };
    p.setGrid (g);
    CHECK (p.loaded (0, 0));
    play (held, head, 0.0);                     // fades in
    play (held, head, 0.1);
    // Two beats in: halfway through it.
    auto out = play (held, head, 2.0);
    CHECK (std::abs (out[0] - 0.5f) < 1e-3f);
    // Two passes and a beat later: a quarter of the way.
    out = play (held, head, 9.0);
    CHECK (std::abs (out[0] - 0.25f) < 1e-3f);
    // Along the block, a sample at a time: 1 / 96000 more each.
    CHECK (std::abs ((out[100] - out[0]) - 100.0f / 96000.0f) < 1e-5f);
    // At 60 BPM it's stretched to the song: still a quarter at beat 9, moving half as fast.
    head.bpm = 60;
    out = play (held, head, 9.0);
    CHECK (std::abs (out[0] - 0.25f) < 1e-3f);
    CHECK (std::abs ((out[100] - out[0]) - 50.0f / 96000.0f) < 1e-5f);
    head.bpm = 120;
    // Stopped: it fades out, then silence.
    head.playing = false;
    play (held, head, 9.0);
    out = play (held, head, 9.0);
    for (auto v : out) CHECK (v == 0.0f);
    CHECK (! p.songPlaying());
}

TEST ("clip launcher: switched off it fades out and stays quiet; two on are added together; the loop range brings them round")
{
    Launcher launcher;
    auto& p = launcher.p;
    auto& held = launcher.held;
    Head head;
    held.setPlayHead (&head);
    held.prepareToPlay (48000, 512);
    const auto f = rampFile ("ramp2.wav", 96000);
    auto g = p.grid();
    g.at (0, 0) = { "A", f.getFullPathName().toStdString(), 4.0, true };
    g.at (1, 2) = { "B", f.getFullPathName().toStdString(), 2.0, true };
    p.setGrid (g);
    play (held, head, 0.0);
    // Beat 1: A a quarter in (0.25), B halfway (0.5).
    auto out = play (held, head, 1.0);
    CHECK (std::abs (out[0] - 0.75f) < 1e-3f);
    // The loop from beat 0 to beat 3, wrapping in this block: after the wrap, from beat 0 again.
    head.looping = true;
    head.loopStart = 0;
    head.loopEnd = 3;
    const double perSample = 2.0 / 48000.0;
    out = play (held, head, 3.0 - 100 * perSample);
    CHECK (std::abs (out[101] - 0.0f) < 2e-3f);   // both at their starts
    head.looping = false;
    g.at (0, 0).on = false;
    g.at (1, 2).on = false;
    p.setGrid (g);
    play (held, head, 1.0);
    out = play (held, head, 1.0);
    for (auto v : out) CHECK (v == 0.0f);
}

TEST ("clip launcher: saved with the song and read back; a sample dropped takes its tempo from its name")
{
    Launcher launcher;
    auto& p = launcher.p;
    auto& held = launcher.held;
    held.prepareToPlay (48000, 512);
    // 4 s at 120 BPM (its name says): 8 beats, whatever the song's tempo.
    const auto f = rampFile ("Break 120bpm.wav", 192000);
    ClipLauncherProcessor::songBpm = [] { return 90.0; };
    p.dropFile (2, 1, f.getFullPathName());
    const auto& s = p.grid().at (2, 1);
    CHECK_EQ (s.name, std::string ("Break 120bpm"));
    CHECK_EQ (s.beats, 8.0);
    CHECK (! s.on);
    // No tempo in its name and no steady hits: the song's. 2 s at 90 is 3 beats.
    const auto g2 = rampFile ("Swell.wav", 96000);
    p.dropFile (0, 0, g2.getFullPathName());
    CHECK_EQ (p.grid().at (0, 0).beats, 3.0);
    ClipLauncherProcessor::songBpm = nullptr;

    MemoryBlock m;
    held.getStateInformation (m);
    Launcher other;
    auto& q = other.p;
    other.held.prepareToPlay (48000, 512);
    other.held.setStateInformation (m.getData(), (int) m.getSize());
    CHECK (q.grid() == p.grid());
    CHECK (q.loaded (2, 1));
}

TEST ("clip launcher: a Clip Launcher track, its launcher loaded; a MIDI clip dragged in is rendered to audio, as long as the clip, one undo step")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id synthTrack = edit::addTrack (c.project, TrackKind::Track, "Lead");
    edit::addDevice (c.project, synthTrack, synthRef(), DeviceRole::Instrument);
    const Id clip = edit::addMidiClip (c.project, synthTrack, PPQ * 4, PPQ * 8);
    for (int i = 0; i < 4; ++i) { Note n; n.start = i * PPQ * 2; n.length = PPQ; n.pitch = 60 + i; n.velocity = 110; edit::addNote (c.project, clip, n); }
    c.project.clip (clip)->name = "Riff";
    c.refresh();
    const Id t = c.addTrack (TrackKind::Launcher);
    CHECK (t != 0);
    CHECK (c.zoneTab == ZoneTab::Devices);   // shown, to drag clips into
    const Id dev = c.project.track (t)->devices.front().id;
    auto* p = kfOf<ClipLauncherProcessor> (engine.deviceInstance (dev));
    CHECK (p != nullptr);
    if (! p) return;
    const auto steps = c.history.size();
    c.clipIntoLauncher (*p, clip, 1, 0);
    const auto& s = p->grid().at (1, 0);
    CHECK_EQ (s.name, std::string ("Riff"));
    CHECK_EQ (s.beats, 8.0);
    CHECK (File (String (s.file)).existsAsFile());
    CHECK (p->loaded (1, 0));
    CHECK_EQ (c.history.size(), steps + 1);
    // As long as the clip: 8 beats at 120, 4 s.
    {
        AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (File (String (s.file))));
        CHECK (r != nullptr);
        if (r)
        {
            CHECK (std::abs ((double) r->lengthInSamples / r->sampleRate - 4.0) < 0.01);
            AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            CHECK (b.getMagnitude (0, b.getNumSamples()) > 0.01f);   // the synth's notes are in it
        }
    }
    // The song keeps it: what the device saves is in the project.
    c.storeDeviceStates();
    {
        MemoryBlock saved;
        CHECK (saved.fromBase64Encoding (String (c.project.device (dev)->state.str())));
        CHECK (saved.toString().contains ("Riff"));
    }
    CHECK (c.undo());
    p = kfOf<ClipLauncherProcessor> (engine.deviceInstance (dev));
    CHECK (p && p->grid().at (1, 0).empty());
}

TEST ("clip launcher: its window: eight by eight; a click on a clip, a column's number, a row's letter chooses what plays; Option-click a row plays only it")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        Launcher launcher;
        auto& p = launcher.p;
        launcher.held.prepareToPlay (48000, 512);
        const auto f = rampFile ("ramp3.wav", 48000);
        auto g = p.grid();
        for (int c = 0; c < 3; ++c)
            for (int r = 0; r < 2; ++r) g.at (c, r) = { "Clip", f.getFullPathName().toStdString(), 4.0, false };
        p.setGrid (g);
        std::unique_ptr<juce::Component> ed (testing::makeWindow (launcher.held));
        // Its own size holds eight rows of clips that can be read: two lines each.
        CHECK (ed->getHeight() >= theme::px (34) + theme::px (26) + 8 * theme::px (34));
        ed->setSize (900, 500);
        // Where things are, as its window lays them out.
        const auto area = ed->getLocalBounds().reduced (theme::px (8)).withTrimmedTop (theme::px (34));
        const int hw = theme::px (34), hh = theme::px (26);
        const int cw = (area.getWidth() - hw) / 8, rh = (area.getHeight() - hh) / 8;
        auto cellAt = [&] (int c, int r) { return juce::Point<int> (area.getX() + hw + c * cw + cw / 2, area.getY() + hh + r * rh + rh / 2); };
        auto columnAt = [&] (int c) { return juce::Point<int> (area.getX() + hw + c * cw + cw / 2, area.getY() + hh / 2); };
        auto rowAt = [&] (int r) { return juce::Point<int> (area.getX() + hw / 2, area.getY() + hh + r * rh + rh / 2); };
        // Its view of Kalibre's own fills the window (0197): the clicks go to it.
        auto* surface = ed->getNumChildComponents() > 0 ? ed->getChildComponent (0) : ed.get();
        auto click = [&] (juce::Point<int> at, ModifierKeys mods = ModifierKeys (ModifierKeys::leftButtonModifier))
        {
            const MouseEvent e (Desktop::getInstance().getMainMouseSource(), at.toFloat(), mods, MouseInputSource::defaultPressure,
                                0.0f, 0.0f, 0.0f, 0.0f, surface, surface, Time::getCurrentTime(), at.toFloat(), Time::getCurrentTime(), 1, false);
            surface->mouseDown (e);
        };
        click (cellAt (1, 1));
        CHECK (p.grid().at (1, 1).on);
        click (cellAt (1, 1));
        CHECK (! p.grid().at (1, 1).on);
        click (columnAt (0));
        CHECK (p.grid().at (0, 0).on && p.grid().at (0, 1).on && ! p.grid().at (1, 0).on);
        click (rowAt (1));
        CHECK (p.grid().at (0, 1).on && p.grid().at (1, 1).on && p.grid().at (2, 1).on);
        click (rowAt (0), ModifierKeys (ModifierKeys::leftButtonModifier | ModifierKeys::altModifier));
        CHECK (p.grid().at (0, 0).on && p.grid().at (1, 0).on && p.grid().at (2, 0).on);
        CHECK (! p.grid().at (0, 1).on && ! p.grid().at (1, 1).on && ! p.grid().at (2, 1).on);
        // The eighth column and row are there to click.
        g = p.grid();
        g.at (7, 7) = { "Last", f.getFullPathName().toStdString(), 4.0, false };
        p.setGrid (g);
        click (cellAt (7, 7));
        CHECK (p.grid().at (7, 7).on);
        click (columnAt (7));
        CHECK (! p.grid().at (7, 7).on);
        click (rowAt (7));
        CHECK (p.grid().at (7, 7).on);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("clip launcher: a clip dragged down out of the arrangement goes as a drag of its own, and stays where it was")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Lead");
        const Id clip = edit::addMidiClip (c.project, t, PPQ * 4, PPQ * 8);
        const Id loops = edit::addTrack (c.project, TrackKind::Launcher, "Loops");
        c.focusTrack = loops;
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        Arrange arrange (c);
        arrange.setSize (1200, 400);
        arrange.resized();
        kf::messages::runDispatchLoopUntil (30);
        // The clip's name bar: the top of where it is.
        juce::Point<int> on;
        for (int y = 0; y < 400 && on.y == 0; ++y)
            for (int x = 0; x < 1200; x += 4)
                if (arrange.clipsInBox ({ x, y, 1, 1 }).count (clip)) { on = { x + 20, y + 4 }; break; }
        CHECK (on.y > 0);
        Id dragged = 0;
        arrange.onClipDraggedOut = [&] (Id id) { dragged = id; };
        auto ev = [&] (juce::Point<int> at, bool moved)
        {
            kf::ui::Mouse m;
            m.position = { (float) at.x, (float) at.y };
            m.downPosition = { (float) on.x, (float) on.y };
            m.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton);
            m.movedSinceDown = moved;
            return m;
        };
        arrange.mouseDown (ev (on, false));
        arrange.mouseDrag (ev (on + juce::Point<int> (0, 30), true));
        CHECK_EQ (dragged, Id (0));
        arrange.mouseDrag (ev ({ on.x, 450 }, true));
        CHECK_EQ (dragged, clip);
        // The press opened the clip in the editor, on its own track; dragged out, the lower
        // zone shows again what it did, so the Clip Launcher it's dragged to is there (the real app).
        CHECK_EQ (c.focusTrack, loops);
        CHECK (c.zoneTab == ZoneTab::Devices);
        arrange.mouseUp (ev ({ on.x, 450 }, true));
        CHECK_EQ (c.project.clip (clip)->start, Tick (PPQ * 4));
        CHECK (c.project.track (t)->clips().size() == 1);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("clip launcher: an export has the clips that are on, in time with the song, as it plays them; those off aren't in it")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    const auto ramp = rampFile ("export-ramp.wav", 96000);    // 4 beats at 120: 0 to 1 over 2 s
    const Id t = edit::addTrack (p, TrackKind::Launcher, "Loops");
    const Id dev = p.track (t)->devices.front().id;
    launcher::Grid g;
    g.at (0, 0) = { "On", ramp.getFullPathName().toStdString(), 4.0, true };
    g.at (1, 0) = { "Off", ramp.getFullPathName().toStdString(), 4.0, false };
    const auto text = launcher::toJson (g);
    p.device (dev)->state = MemoryBlock (text.data(), text.size()).toBase64Encoding().toStdString();
    p.track (t)->pan = 0;

    // From beat 2 (1 s in) for a second: the clip from halfway, as the song would play it there.
    Engine::RenderOptions o;
    o.start = 1.0; o.end = 2.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-launcher-tests").getChildFile ("export.wav");
    kf::String error;
    CHECK (engine.render (p, File::getSpecialLocation (File::tempDirectory), out, o, {}, error));
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (out));
    CHECK (r != nullptr);
    if (! r) return;
    AudioBuffer<float> b (2, (int) r->lengthInSamples);
    r->read (&b, 0, b.getNumSamples(), 0, true, true);
    CHECK (b.getNumSamples() >= 47000);
    // A centred track is 0 dB on each side (0081): the clip's left is its place, 0.5 to 1,
    // and only the one that's on (the other would have doubled it).
    CHECK (std::abs (b.getSample (0, 24000) - 0.75f) < 1e-3f);    // 1.5 s in: three quarters through
    CHECK (std::abs (b.getSample (0, 12000) - 0.625f) < 1e-3f);   // 1.25 s: five eighths
    CHECK (std::abs (b.getSample (0, 36000) - 0.875f) < 1e-3f);
}

TEST ("clip launcher: its track takes audio effects only, the launcher stays; it isn't armed")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    c.refresh();
    const Id t = c.addTrack (TrackKind::Launcher);
    CHECK_EQ (String (c.project.track (t)->name), String ("Clip Launcher"));
    c.addBuiltIn (t, synthRef(), DeviceRole::Instrument);
    CHECK_EQ (c.project.track (t)->devices.size(), size_t (1));
    PluginRef gain; gain.format = "Kalibre"; gain.identifier = "test-gain:0.5"; gain.name = "Gain";
    c.addBuiltIn (t, gain, DeviceRole::AudioFx);
    CHECK_EQ (c.project.track (t)->devices.size(), size_t (2));
    const Id launcherId = c.project.track (t)->devices.front().id;
    c.apply ("Remove", [&] (Project& p) { edit::removeDevice (p, launcherId); });
    CHECK (c.project.device (launcherId) != nullptr);
    CHECK (kfOf<ClipLauncherProcessor> (engine.deviceInstance (launcherId)) != nullptr);
    c.arm (t, ArmFor::Audio);
    CHECK (! c.project.track (t)->armed);
}
