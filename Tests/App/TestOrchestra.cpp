// Ideas from the orchestral DAW in the app (decisions 0157-0167): Half Time and Quick Sample Record,
// stems that add up to the mix, seamless loops, loading as needed, the library database,
// Carry On in the Same Combination, track presets. Played through the live path with a
// stand-in sound card, and rendered.
#include "Check.h"
#include "Browser.h"
#include "KeptUi.h"
#include "TheLook.h"
#include "Held.h"   // a view in a window of Kalibre's own (0199 layer 7, piece 8, step c)
#include "AudioFormats.h"
#include "Base64.h"
#include "Files.h"
#include "Gain.h"
#include "Json.h"
#include "Messages.h"

#include "AudioFiles.h"
#include "BuiltinInstruments.h"
#include "DeviceInstance.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "OrchestraDialogs.h"
#include "PianoRoll.h"
#include "Arrange.h"
#include "PatchMaps.h"
#include "PluginManager.h"
#include "ProjectFile.h"

using namespace kal;
using kf::String;
using kf::File;

namespace
{
struct FakeDevice : public kf::audio::Device
{
    FakeDevice() : kf::audio::Device ("Test", "Test") {}
    std::vector<kf::String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<kf::String> getInputChannelNames() override { return { "L", "R" }; }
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
    kf::audio::Channels getActiveInputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};

File folder()
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("orchestra");
    f.createDirectory();
    return f;
}

void playLive (Engine& e, double seconds)
{
    const int n = 512, blocks = (int) std::ceil (seconds * 48000 / n);
    kf::audio::Buffer<float> in (2, n), block (2, n);
    in.clear();
    for (int b = 0; b < blocks; ++b)
    {
        block.clear();
        const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) };
        float* outs[] { block.getWritePointer (0), block.getWritePointer (1) };
        e.audioDeviceIOCallback (ins, 2, outs, 2, n);
        kf::messages::runDispatchLoopUntil (1);
    }
}

void startLive (Engine& e, FakeDevice& device, Controller& c)
{
    e.audioDeviceAboutToStart (&device);
    kf::messages::runDispatchLoopUntil (20);
    c.refresh();
}

kf::audio::Buffer<float> read (const File& f)
{
    auto r = kf::audio::Reader::open (f);
    kf::audio::Buffer<float> b (2, r ? (int) r->lengthInSamples : 0);
    if (r) r->read (b.getArrayOfWritePointers(), 2, 0, b.getNumSamples(), true);
    return b;
}

// Two seconds of silence with a full-scale click at `at` seconds, in the song's folder.
File clickFile (const String& name, double at, float level = 1.0f)
{
    const auto f = folder().getChildFile (name + ".wav");
    kf::audio::Buffer<float> b (2, 48000 * 2);
    b.clear();
    for (int i = 0; i < 2400; ++i)   // a short burst, so a gain shows in it
    {
        b.setSample (0, (int) (at * 48000) + i, level * std::sin ((float) i * 0.1f));
        b.setSample (1, (int) (at * 48000) + i, level * std::sin ((float) i * 0.1f));
    }
    auto w = audiofile::floatWav (f, 48000, 2);
    audiofile::write (*w, b, 0, b.getNumSamples());
    return f;
}

Clip audioClip (const File& f, Tick start, Tick length)
{
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.start = start;
    c.length = length;
    c.audio.file = f.getFullPathName().toStdString();
    c.audio.sourceLength = 2.0;
    return c;
}

PluginRef gain (float db)
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "test-gain:" + String (db).toStdString();
    r.name = "Gain";
    return r;
}

PluginRef synth()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "synth";
    r.name = "Kalibre Synth";
    r.manufacturer = "Kalibre";
    r.isInstrument = true;
    return r;
}

// A song in a folder of its own, saved, so its files and exports have a place.
void songIn (Controller& c, const String& name)
{
    const auto dir = folder().getChildFile (name);
    dir.deleteRecursively();
    dir.createDirectory();
    c.file = dir.getChildFile (name + ".kalibre");
    c.libraryDatabaseFile = dir.getChildFile ("Library Settings.json");
    c.presetsFolderForTracks = dir.getChildFile ("Track Presets");
}
} // namespace

TEST ("half time record: the song plays at half speed while recording; the notes land at full speed; the tempo comes back")
{
    PluginManager plugins;
    Engine engine (plugins);
    FakeDevice device;
    Controller c (engine);
    c.project = Project();
    songIn (c, "HalfTime");
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Flute");
    c.project.track (t)->armed = true;
    c.project.track (t)->armFor = ArmFor::MidiInput;
    c.focusTrack = t;
    startLive (engine, device, c);
    c.cursor = 0;
    c.recordHalfTime();
    CHECK (c.halfTimeTake());
    CHECK (std::abs (c.project.tempo.bpmAt (0) - 60.0) < 1e-9);
    playLive (engine, 0.5);                               // half a beat at 60 BPM
    engine.playIn (kf::midi::Message::noteOn (1, 72, (std::uint8_t) 100));
    playLive (engine, 1.0);                               // a beat
    engine.playIn (kf::midi::Message::noteOff (1, 72));
    playLive (engine, 0.5);
    c.stop();
    CHECK (! c.halfTimeTake());
    CHECK (std::abs (c.project.tempo.bpmAt (0) - 120.0) < 1e-9);
    const auto& clips = c.project.track (t)->clips();
    CHECK_EQ (clips.size(), (size_t) 1);
    if (clips.empty() || clips.front().midi.notes.empty()) return;
    const auto& n = clips.front().midi.notes.front();
    // Half a beat in and a beat long, in beats: at full speed, a quarter of a second in.
    const Tick start = clips.front().start - clips.front().offset + n.start;
    CHECK (std::abs (start - PPQ / 2) < 40);
    CHECK (std::abs (n.length - PPQ) < 40);
    // Undo takes the take away and leaves the tempo as it was.
    c.undo();
    CHECK (c.project.track (t)->clips().empty());
    CHECK (std::abs (c.project.tempo.bpmAt (0) - 120.0) < 1e-9);
}

TEST ("quick sample record: what's played on an instrument becomes audio on its track")
{
    PluginManager plugins;
    Engine engine (plugins);
    FakeDevice device;
    Controller c (engine);
    c.project = Project();
    songIn (c, "QuickSample");
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Synth");
    edit::addDevice (c.project, t, synth(), DeviceRole::Instrument);
    c.project.track (t)->armed = true;
    c.project.track (t)->armFor = ArmFor::MidiInput;
    c.focusTrack = t;
    startLive (engine, device, c);
    c.cursor = 0;
    c.quickSampleRecord();
    playLive (engine, 0.25);
    engine.playIn (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 110));
    playLive (engine, 0.5);
    engine.playIn (kf::midi::Message::noteOff (1, 60));
    playLive (engine, 0.25);
    c.stop();
    CHECK (! c.quickSampleTake);
    const auto& clips = c.project.track (t)->clips();
    CHECK_EQ (clips.size(), (size_t) 1);
    if (clips.empty()) return;
    CHECK (! clips.front().isMidi());
    const auto audio = read (File (String (clips.front().audio.file)));
    CHECK (audio.getNumSamples() > 0 && audio.getMagnitude (0, 0, audio.getNumSamples()) > 0.01f);
    CHECK_EQ (c.history.undoLabel(), std::string ("Record"));   // one undo step
}

TEST ("stems that add up: every track and the rest, played together, are the mix exactly")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "Stems");
    const Id a = edit::addTrack (c.project, TrackKind::Track, "Drums");
    const Id b = edit::addTrack (c.project, TrackKind::Track, "Bass");
    edit::addClip (c.project, a, audioClip (clickFile ("stem-a", 0.2), 0, PPQ * 4));
    edit::addClip (c.project, b, audioClip (clickFile ("stem-b", 0.25, 0.7f), 0, PPQ * 4));
    edit::addDevice (c.project, b, gain (-3.0f), DeviceRole::AudioFx);
    Device master;   // the master's own effect: 4 dB louder
    master.id = c.project.newId();
    master.role = DeviceRole::AudioFx;
    master.plugin = gain (4.0f);
    c.project.master.devices.push_back (master);
    c.refresh();
    ExportJob j;
    j.name = "Stems";
    j.what = ExportJob::What::AddingStems;
    j.ringOut = false;
    const auto out = folder().getChildFile ("Stems").getChildFile ("Exports");
    CHECK (c.exportJob (j, out));
    const auto sub = out.getChildFile ("Stems - Stems");
    const auto files = sub.findChildFiles (File::findFiles, false, "*.wav");
    CHECK_EQ (files.size(), 3);
    // The mix, rendered as it plays.
    Engine::RenderOptions o;
    o.start = 0; o.end = c.project.tempo.secondsAt (c.project.songEnd()); o.tail = 0; o.dither = false; o.bitDepth = 32;
    kf::String error;
    const auto mixFile = folder().getChildFile ("Stems").getChildFile ("mix.wav");
    CHECK (engine.render (c.project, folder().getChildFile ("Stems"), mixFile, o, {}, error));
    const auto mix = read (mixFile);
    kf::audio::Buffer<float> sum (2, mix.getNumSamples());
    sum.clear();
    for (auto& f : files)
    {
        const auto x = read (f);
        for (int ch = 0; ch < 2; ++ch) sum.addFrom (ch, 0, x, ch, 0, std::min (x.getNumSamples(), sum.getNumSamples()));
    }
    float worst = 0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < mix.getNumSamples(); ++i) worst = std::max (worst, std::abs (sum.getSample (ch, i) - mix.getSample (ch, i)));
    CHECK (worst < 1.0e-6f);
    CHECK (mix.getMagnitude (0, 0, mix.getNumSamples()) > 0.5f);
    // The tracks' own files have no master effect in them: the drums' burst at its own level.
    const auto drums = read (sub.getChildFile ("Drums.wav"));
    CHECK (std::abs (drums.getMagnitude (0, 0, drums.getNumSamples()) - mix.getMagnitude (0, 0, 48000 / 4) / kf::audio::decibelsToGain (4.0f)) < 0.05f);
}

TEST ("fx tracks: a clip turns the track's effects on over the master while it lasts, fading in and out; none leaves the mix untouched")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();   // 120 BPM: a beat is half a second
    songIn (c, "FxTrack");
    // Four seconds of a steady tone.
    const auto toneFile = folder().getChildFile ("FxTrack").getChildFile ("tone.wav");
    {
        kf::audio::Buffer<float> b (2, 48000 * 4);
        for (int i = 0; i < b.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.5f * std::sin ((float) i * 0.05f));
        auto w = audiofile::floatWav (toneFile, 48000, 2);
        audiofile::write (*w, b, 0, b.getNumSamples());
    }
    const Id keys = edit::addTrack (c.project, TrackKind::Track, "Keys");
    auto clip = audioClip (toneFile, 0, PPQ * 8);
    clip.audio.sourceLength = 4.0;
    edit::addClip (c.project, keys, clip);
    auto render = [&] (const String& name)
    {
        c.refresh();
        Engine::RenderOptions o;
        o.start = 0; o.end = 4.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
        kf::String error;
        const auto f = folder().getChildFile ("FxTrack").getChildFile (name + ".wav");
        CHECK (engine.render (c.project, folder().getChildFile ("FxTrack"), f, o, {}, error));
        return read (f);
    };
    auto rms = [] (const kf::audio::Buffer<float>& b, double from, double to)
    {
        return b.getRMSLevel (0, (int) (from * 48000), (int) ((to - from) * 48000));
    };
    auto same = [] (const kf::audio::Buffer<float>& a, const kf::audio::Buffer<float>& b)
    {
        if (a.getNumSamples() != b.getNumSamples()) return false;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < a.getNumSamples(); ++i)
                if (a.getSample (ch, i) != b.getSample (ch, i)) return false;
        return true;
    };
    const auto plain = render ("plain");
    const float dry = rms (plain, 0.1, 3.9);
    CHECK (dry > 0.3f);

    // An FX track with an effect 12 dB down and no clips: the mix exactly as it was.
    const Id fx = edit::addTrack (c.project, TrackKind::Fx, "FX");
    edit::addDevice (c.project, fx, gain (-12.0f), DeviceRole::AudioFx);
    CHECK (same (render ("no-clips"), plain));

    // A clip from 1 s to 2 s: the effect there, and only there.
    const Id region = edit::addMidiClip (c.project, fx, PPQ * 2, PPQ * 2);
    const auto on = render ("clip");
    const float quarter = kf::audio::decibelsToGain (-12.0f);
    CHECK (std::abs (rms (on, 0.1, 0.9) - dry) < 0.002f);
    CHECK (std::abs (rms (on, 1.1, 1.9) - dry * quarter) < 0.002f);
    CHECK (std::abs (rms (on, 2.1, 3.9) - dry) < 0.002f);

    // Faded in over half a second: half way in, sin 45 degrees of the effect.
    c.project.clip (region)->audio.fadeIn = 0.5;
    const auto faded = render ("fade");
    const double g = std::sin (kf::pi<double> / 4);
    CHECK (std::abs (rms (faded, 1.24, 1.26) - dry * (float) (1.0 - g + g * quarter)) < 0.01f);
    CHECK (std::abs (rms (faded, 1.6, 1.9) - dry * quarter) < 0.002f);

    // An effect that delays the sound (480 samples) is lined up with the dry sound it's blended
    // with: half way into the fade the level is as before, not a tone mixed with its own echo.
    {
        PluginRef late;
        late.format = "Kalibre";
        late.identifier = "test-latency:480";
        late.name = "Latency";
        const Id d = edit::addDevice (c.project, fx, late, DeviceRole::AudioFx);
        const auto lined = render ("latency");
        CHECK (std::abs (rms (lined, 1.24, 1.26) - dry * (float) (1.0 - g + g * quarter)) < 0.01f);
        CHECK (std::abs (rms (lined, 1.6, 1.9) - dry * quarter) < 0.002f);
        edit::removeDevice (c.project, d);
    }

    // Muted, or the clip muted: the mix exactly as it was.
    c.project.track (fx)->mute = true;
    CHECK (same (render ("muted"), plain));
    c.project.track (fx)->mute = false;
    c.project.clip (region)->muted = true;
    CHECK (same (render ("clip-muted"), plain));
    c.project.clip (region)->muted = false;

    // Two FX tracks, one after the other: both effects where both have clips.
    const Id fx2 = edit::addTrack (c.project, TrackKind::Fx, "FX 2");
    edit::addDevice (c.project, fx2, gain (-6.0f), DeviceRole::AudioFx);
    edit::addMidiClip (c.project, fx2, PPQ * 3, PPQ * 4);   // 1.5 s to 3.5 s
    const auto both = render ("both");
    const float half = kf::audio::decibelsToGain (-6.0f);
    CHECK (std::abs (rms (both, 1.6, 1.9) - dry * quarter * half) < 0.002f);
    CHECK (std::abs (rms (both, 2.1, 3.4) - dry * half) < 0.002f);
    // A track routed to the FX track, or sending to it, goes to the master instead: nothing plays into it.
    c.project.track (keys)->output = fx2;
    c.project.clip (region)->muted = true;
    const auto routed = render ("routed");
    CHECK (std::abs (rms (routed, 0.1, 1.4) - dry) < 0.002f);
}

TEST ("fx tracks: each clip has its own automation of the track's effects, and takes it where it's moved")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();   // 120 BPM: a beat is half a second
    songIn (c, "FxAutomation");
    const auto toneFile = folder().getChildFile ("FxAutomation").getChildFile ("tone.wav");
    {
        kf::audio::Buffer<float> b (2, 48000 * 4);
        for (int i = 0; i < b.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.5f * std::sin ((float) i * 0.05f));
        auto w = audiofile::floatWav (toneFile, 48000, 2);
        audiofile::write (*w, b, 0, b.getNumSamples());
    }
    const Id keys = edit::addTrack (c.project, TrackKind::Track, "Keys");
    auto clip = audioClip (toneFile, 0, PPQ * 8);
    clip.audio.sourceLength = 4.0;
    edit::addClip (c.project, keys, clip);
    const Id fx = edit::addTrack (c.project, TrackKind::Fx, "FX");
    PluginRef level; level.format = "Kalibre"; level.identifier = "test-param-gain"; level.name = "Gain";
    const Id dev = edit::addDevice (c.project, fx, level, DeviceRole::AudioFx);
    const Id a = edit::addMidiClip (c.project, fx, PPQ * 1, PPQ * 2);   // 0.5 to 1.5 s
    const Id b = edit::addMidiClip (c.project, fx, PPQ * 4, PPQ * 1);   // 2 to 2.5 s
    c.refresh();
    // The gain drawn at half in the first clip, a quarter in the second: one lane on the track.
    c.apply ("Draw Automation", [&] (Project& p)
    {
        AutomationLane lane;
        lane.id = p.newId();
        lane.target.kind = AutoTarget::Kind::DeviceParam;
        lane.target.device = dev;
        lane.target.param = 0;
        lane.target.paramName = "Gain";
        lane.points = { { PPQ * 1, 0.5 }, { PPQ * 3 - 1, 0.5 }, { PPQ * 4, 0.25 }, { PPQ * 5 - 1, 0.25 } };
        p.track (fx)->automation.push_back (lane);
    });
    CHECK_EQ (c.project.clip (a)->automation.size(), size_t (1));
    CHECK_EQ (c.project.clip (b)->automation.size(), size_t (1));
    auto render = [&] (const String& name)
    {
        Engine::RenderOptions o;
        o.start = 0; o.end = 4.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
        kf::String error;
        const auto f = folder().getChildFile ("FxAutomation").getChildFile (name + ".wav");
        CHECK (engine.render (c.project, folder().getChildFile ("FxAutomation"), f, o, {}, error));
        return read (f);
    };
    auto rms = [] (const kf::audio::Buffer<float>& x, double from, double to)
    {
        return x.getRMSLevel (0, (int) (from * 48000), (int) ((to - from) * 48000));
    };
    const auto first = render ("first");
    const float dry = rms (first, 0.05, 0.45);
    CHECK (dry > 0.3f);
    CHECK (std::abs (rms (first, 0.6, 1.4) - dry * 0.5f) < 0.003f);
    CHECK (std::abs (rms (first, 2.05, 2.45) - dry * 0.25f) < 0.003f);
    CHECK (std::abs (rms (first, 3.0, 3.9) - dry) < 0.003f);
    // The first clip moved two seconds later, one undo step: its half goes with it.
    const auto steps = c.history.size();
    c.apply ("Move Clip", [&] (Project& p) { p.clip (a)->start = PPQ * 5; });
    CHECK_EQ (c.history.size(), steps + 1);
    const auto moved = render ("moved");
    CHECK (std::abs (rms (moved, 0.6, 1.4) - dry) < 0.003f);
    CHECK (std::abs (rms (moved, 2.05, 2.45) - dry * 0.25f) < 0.003f);
    CHECK (std::abs (rms (moved, 2.6, 3.4) - dry * 0.5f) < 0.003f);
    // Kept with the song.
    const auto back = file::load (file::save (c.project));
    CHECK (back.has_value() && back->clip (a) && back->clip (a)->automation.size() == 1);
}

TEST ("a folder named Strings gathers the string tracks from outside folders, one undo step, and says which (0176)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id strings = edit::addTrack (c.project, TrackKind::Folder, "Strings");
    for (auto* n : { "Violin", "Bass", "Cello", "Viola", "High Strings", "Horn" }) edit::addTrack (c.project, TrackKind::Track, n);
    c.refresh();
    CHECK_EQ (c.gatherable (strings), 4);
    const auto steps = c.history.size();
    c.gatherIntoFolder (strings);
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK_EQ (c.history.undoLabel(), std::string ("Move the Strings Tracks Here"));
    CHECK (c.message.contains ("Moved 4 tracks into Strings: Violin, Viola, Cello, High Strings"));
    CHECK_EQ (c.gatherable (strings), 0);
    int inside = 0;
    for (auto& t : c.project.tracks) inside += t.parent == strings ? 1 : 0;
    CHECK_EQ (inside, 4);
    c.undo();
    inside = 0;
    for (auto& t : c.project.tracks) inside += t.parent == strings ? 1 : 0;
    CHECK_EQ (inside, 0);
    // A folder named for no family says how to name it.
    const Id ideas = edit::addTrack (c.project, TrackKind::Folder, "Ideas");
    c.refresh();
    c.gatherIntoFolder (ideas);
    CHECK (c.messageIsWarning);
}

TEST ("play chords: chords played on a keyboard revoice the chosen clip's chords one after another, each one undo step; audio follows the root (0177)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id pad = edit::addTrack (c.project, TrackKind::Track, "Pad");
    const Id clip = edit::addMidiClip (c.project, pad, 0, PPQ * 8);
    for (int bar = 0; bar < 2; ++bar)
        for (int pitch : { 60, 64, 67 }) edit::addNote (c.project, clip, { 0, (Tick) bar * PPQ * 4, PPQ * 4, pitch });
    c.refresh();
    c.selectClip (clip);
    c.locate (0);
    c.setPlayChords (true);
    CHECK (c.playChords);
    CHECK (engine.chordInputOn.load());
    auto play = [&] (std::vector<int> keys)
    {
        for (int k : keys) engine.playIn (kf::midi::Message::noteOn (1, k, (std::uint8_t) 100));
        for (int k : keys) engine.playIn (kf::midi::Message::noteOff (1, k));
        kf::messages::runDispatchLoopUntil (50);
    };
    auto classesAt = [&] (Tick start)
    {
        std::set<int> out;
        for (auto& n : c.project.clip (clip)->midi.notes) if (n.start == start) out.insert (n.pitch % 12);
        return out;
    };
    const auto steps = c.history.size();
    play ({ 57, 60, 64 });   // A minor
    CHECK ((classesAt (0) == std::set<int> { 9, 0, 4 }));
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK_EQ (c.history.undoLabel(), std::string ("Play a Chord"));
    CHECK_EQ (c.cursor, PPQ * 4);   // on to the next chord
    play ({ 53, 57, 60 });   // F
    CHECK ((classesAt (PPQ * 4) == std::set<int> { 5, 9, 0 }));
    CHECK (c.message.contains ("last"));
    c.undo();
    CHECK ((classesAt (PPQ * 4) == std::set<int> { 0, 4, 7 }));
    // Off: keys are only heard.
    c.setPlayChords (false);
    play ({ 55, 59, 62 });
    CHECK ((classesAt (0) == std::set<int> { 9, 0, 4 }));
    CHECK (! engine.chordInputOn.load());
    // Nothing chosen: it says how to begin.
    c.selectedClips.clear();
    c.selectedClip = 0;
    c.setPlayChords (true);
    CHECK (c.messageIsWarning);
    c.setPlayChords (false);
}

TEST ("give to: the chosen notes given to tracks ticked, one undo step, said; moved takes them out (0178)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id piano = edit::addTrack (c.project, TrackKind::Track, "Piano");
    const Id vln = edit::addTrack (c.project, TrackKind::Track, "Violin 1");
    const Id fl = edit::addTrack (c.project, TrackKind::Track, "Flute");
    const Id sketch = edit::addMidiClip (c.project, piano, 0, PPQ * 4);
    std::set<Id> top;
    for (int pitch : { 60, 64, 67, 72 })
    {
        const Id n = edit::addNote (c.project, sketch, { 0, 0, PPQ * 2, pitch });
        if (pitch == 72) top.insert (n);
    }
    c.refresh();
    c.selectClip (sketch);
    c.selectedNotes = top;
    const auto steps = c.history.size();
    CHECK_EQ (c.giveChosenNotes ({ vln, fl }, false), 2);
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK_EQ (c.history.undoLabel(), std::string ("Give Notes To Tracks"));
    CHECK (c.message.contains ("Gave 1 note to Violin 1 and Flute"));
    CHECK_EQ (c.project.track (vln)->clips().size(), size_t (1));
    CHECK_EQ (c.project.clip (sketch)->midi.notes.size(), size_t (4));
    c.undo();
    CHECK (c.project.track (vln)->clips().empty());
    // Moved: out of the sketch.
    c.selectedNotes = top;
    c.giveChosenNotes ({ vln }, true);
    CHECK_EQ (c.project.clip (sketch)->midi.notes.size(), size_t (3));
    CHECK (c.selectedNotes.empty());
}

TEST ("context quantise: four on the floor and a triplet fill quantised to 1/16, each kept, one undo step, said (0180)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums");
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 8);
    for (Tick at : { Tick (12), PPQ - 10, PPQ * 2 + 9, PPQ * 3 - 7 }) edit::addNote (c.project, clip, { 0, at, 100, 36 });
    for (Tick at : { PPQ * 4 + 10, PPQ * 4 + 320 - 12, PPQ * 4 + 640 + 11 }) edit::addNote (c.project, clip, { 0, at, 100, 38 });
    c.refresh();
    c.selectClip (clip);
    c.grid = PPQ / 4;
    const auto steps = c.history.size();
    c.contextQuantiseSelection();
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK_EQ (c.history.undoLabel(), std::string ("Context Quantise"));
    std::vector<Tick> at;
    for (auto& n : c.project.clip (clip)->midi.notes) at.push_back (n.start);
    CHECK ((at == std::vector<Tick> { 0, PPQ, PPQ * 2, PPQ * 3, PPQ * 4, PPQ * 4 + 320, PPQ * 4 + 640 }));
    CHECK (c.message.contains ("1 beat in triplets"));
    // Plain Quantise for comparison: the triplet's middle note to the sixteenth grid.
    c.undo();
    c.quantiseSelection();
    bool kept = false;
    for (auto& n : c.project.clip (clip)->midi.notes) kept |= n.start == PPQ * 4 + 320;
    CHECK (! kept);
}

TEST ("seamless loops: the loop with its tail folded in, loop points in the file, and the range with its tail")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "Loop");
    const Id a = edit::addTrack (c.project, TrackKind::Track, "Pad");
    // A note held to the loop's end: its release rings past it, and comes round to its start.
    edit::addDevice (c.project, a, synth(), DeviceRole::Instrument);
    const Id clip = edit::addMidiClip (c.project, a, 0, PPQ * 2);
    Note n; n.start = PPQ; n.length = PPQ; n.pitch = 60; n.velocity = 120;
    edit::addNote (c.project, clip, n);
    c.project.loop = { 0, PPQ * 2, true };   // one second at 120 BPM
    c.refresh();
    ExportJob j;
    j.name = "Loop";
    j.what = ExportJob::What::Loop;
    j.span = ExportJob::Span::Loop;
    j.bitDepth = 32;
    const auto out = folder().getChildFile ("Loop").getChildFile ("Exports");
    CHECK (c.exportJob (j, out));
    const auto looped = read (out.getChildFile ("Loop - Loop.wav"));
    const auto tailed = read (out.getChildFile ("Loop - Loop (With Tail).wav"));
    CHECK_EQ (looped.getNumSamples(), 48000);
    CHECK (tailed.getNumSamples() > 48000);
    // Each sample of the loop is the range's plus what rang on over it, round and round.
    float worst = 0;
    for (int i = 0; i < looped.getNumSamples(); ++i)
    {
        double expect = 0;
        for (int k = i; k < tailed.getNumSamples(); k += 48000) expect += tailed.getSample (0, k);
        worst = std::max (worst, (float) std::abs (expect - looped.getSample (0, i)));
    }
    CHECK (worst < 1.0e-6f);
    auto r = kf::audio::Reader::open (out.getChildFile ("Loop - Loop.wav"));
    CHECK (r != nullptr && r->metadata["NumSampleLoops"] == "1" && r->metadata["Loop0End"] == "47999");
}

TEST ("loading as needed: an empty track's instrument waits unloaded until it's chosen or given a clip")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id playing = edit::addTrack (c.project, TrackKind::Track, "Piano");
    const Id empty = edit::addTrack (c.project, TrackKind::Track, "Celesta");
    const Id d1 = edit::addDevice (c.project, playing, synth(), DeviceRole::Instrument);
    const Id d2 = edit::addDevice (c.project, empty, synth(), DeviceRole::Instrument);
    edit::addMidiClip (c.project, playing, 0, PPQ * 4);
    c.focusTrack = playing;
    c.selectedTracks = { playing };
    c.refresh();
    CHECK (engine.deviceInstance (d2) != nullptr);
    c.adaptiveLoading = true;
    c.refresh();
    CHECK (engine.deviceInstance (d1) != nullptr);
    CHECK (engine.deviceInstance (d2) == nullptr);
    CHECK (c.parked == std::set<Id> { empty });
    CHECK (c.project.device (d2)->active);   // the song itself is unchanged
    c.focusOn (empty);
    CHECK (engine.deviceInstance (d2) != nullptr);
    c.focusOn (playing);
    CHECK (engine.deviceInstance (d2) == nullptr);
    c.newMidiClip (empty, 0, PPQ * 4);
    c.focusOn (playing);
    CHECK (engine.deviceInstance (d2) != nullptr);
    c.adaptiveLoading = false;
}

TEST ("loading as needed: a plug-in, patch or preset put on a new track from the browser is loaded, as its track is chosen (Build 489)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id playing = edit::addTrack (c.project, TrackKind::Track, "Piano");
    edit::addDevice (c.project, playing, synth(), DeviceRole::Instrument);
    edit::addMidiClip (c.project, playing, 0, PPQ * 4);
    c.focusTrack = playing;
    c.selectedTracks = { playing };
    c.adaptiveLoading = true;
    c.refresh();
    auto instrumentOf = [&c] (Id track) -> Id
    {
        if (const auto* t = c.project.track (track))
            for (auto& d : t->devices) if (d.role == DeviceRole::Instrument) return d.id;
        return 0;
    };

    // The Plug-ins tab's + Track, and the Patches tab's (a state given): loaded at once, the new track chosen.
    kf::plugins::Description d;
    CHECK (PluginManager::descriptionFor (synth(), d));
    const Id t = c.addPluginOnNewTrack (d, "Celesta");
    CHECK (t != 0);
    CHECK (c.focusTrack == t);
    CHECK (c.selectedTracks == std::vector<Id> { t });
    CHECK (! c.parked.count (t));
    CHECK (engine.deviceInstance (instrumentOf (t)) != nullptr);

    // A preset's Load on a New Track, the same.
    DeviceInstance synthNow (std::make_unique<KalibreSynth>());   // as the engine holds it (stage 6)
    const auto state = synthNow.getStateInformation();
    kf::json::Value o = kf::json::Value::object();
    o["state"] = kf::base64::blockToText (state.data(), state.size()).toStdString();
    const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("Kalibre Test Loaded.kpreset");
    f.replaceWithText (kf::json::toString (o));
    const Id u = c.presetOnNewTrack (instrumentOf (t), f);
    f.deleteFile();
    CHECK (u != 0 && c.focusTrack == u);
    CHECK (! c.parked.count (u));
    CHECK (engine.deviceInstance (instrumentOf (u)) != nullptr);

    // The one before, no longer chosen and with nothing to play, waits unloaded again.
    CHECK (c.parked.count (t));
    CHECK (engine.deviceInstance (instrumentOf (t)) == nullptr);
    c.adaptiveLoading = false;
}

TEST ("keep loaded: a track's header button stops it being unloaded or frozen for you, one undo step, kept with the song")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id playing = edit::addTrack (c.project, TrackKind::Track, "Piano");
    const Id empty = edit::addTrack (c.project, TrackKind::Track, "Celesta");
    edit::addDevice (c.project, playing, synth(), DeviceRole::Instrument);
    const Id d2 = edit::addDevice (c.project, empty, synth(), DeviceRole::Instrument);
    edit::addMidiClip (c.project, playing, 0, PPQ * 4);
    c.focusTrack = playing;
    c.selectedTracks = { playing };
    c.adaptiveLoading = c.adaptiveFreezing = false;   // whatever was kept from before
    c.refresh();
    testing::Held<Arrange> arrange (c);   // in a window of Kalibre's own (0199 layer 7, piece 8)
    arrange.setSize (1200, 500);
    arrange->resized();
    kf::messages::runDispatchLoopUntil (20);
    auto button = [&] (Id track) -> theme::HouseButton*
    {
        theme::HouseButton* found = nullptr;
        if (auto* h = testing::findIn<TrackHeader> (*arrange, [track] (TrackHeader& th) { return th.id == track; }))
            for (auto* b : h->children())
                if (auto* btn = dynamic_cast<theme::HouseButton*> (b); btn && btn->getTitle() == "Keep Loaded") found = btn;
        return found;
    };
    auto* keep = button (empty);
    CHECK (keep != nullptr);
    if (! keep) return;
    CHECK (! keep->isVisible());   // only while loading or freezing as needed is on
    c.setAdaptiveLoading (true);
    kf::messages::runDispatchLoopUntil (20);
    CHECK (keep->isVisible());
    CHECK (! keep->getToggleState());
    // Only where it could act: the Piano has clips, and freezing is off.
    CHECK (button (playing) != nullptr && ! button (playing)->isVisible());
    CHECK (engine.deviceInstance (d2) == nullptr);
    keep->triggerClick();
    kf::messages::runDispatchLoopUntil (20);
    CHECK (c.project.track (empty)->keepLoaded);
    CHECK (keep->getToggleState());
    CHECK (c.parked.empty());
    CHECK (engine.deviceInstance (d2) != nullptr);
    CHECK_EQ (c.history.undoLabel(), std::string ("Keep Loaded"));
    CHECK (c.trackFootnote (empty) != "Unloaded until chosen");
    // Kept with the song.
    auto back = file::load (file::save (c.project));
    CHECK (back.has_value() && back->track (empty) != nullptr && back->track (empty)->keepLoaded);
    // Not frozen when the computer is busy, either.
    c.adaptiveFreezing = true;
    c.busiestLoad = 0.95;
    c.trackPeakLoad = { { playing, 0.1 }, { empty, 0.8 } };
    edit::addMidiClip (c.project, empty, 0, PPQ * 4);
    c.refresh();
    c.freezeWhatsHeaviest();
    CHECK (! c.project.track (empty)->frozen);
    // Undone: it waits unloaded again (with no clip).
    c.adaptiveFreezing = false;
    c.undo();
    c.undo();
    kf::messages::runDispatchLoopUntil (20);
    CHECK (! c.project.track (empty)->keepLoaded);
    CHECK (engine.deviceInstance (d2) == nullptr);
    c.setAdaptiveLoading (false);
}

TEST ("library database: an instrument added to a track gets its library's settings")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "Library");
    librarydb::Database db;
    librarydb::Entry e;
    e.library = "Kalibre Synth";
    e.delayMs = -45;
    e.rangeLow = 36; e.rangeHigh = 96;
    db.entries = { e };
    c.saveLibraryDatabase (db);
    const Id t = c.addTrack (TrackKind::Track, "Lead");
    c.addBuiltIn (t, synth(), DeviceRole::Instrument);
    CHECK_EQ (c.project.track (t)->delayMs, -45.0);
    CHECK_EQ (c.project.track (t)->rangeLow, 36);
    CHECK (c.message.contains ("Kalibre Synth"));
    // Remembered from a track as it's set up.
    c.project.track (t)->delayMs = -30;
    CHECK (c.rememberLibrarySettings (t, "Kalibre Synth"));
    const auto remembered = c.libraryDatabase();   // kept: a reference into a temporary dangled (the Mac read 0)
    CHECK (! remembered.entries.empty() && remembered.entries.front().delayMs && *remembered.entries.front().delayMs == -30.0);
    // Shared and brought back in.
    const auto shared = folder().getChildFile ("Library").getChildFile ("Shared.json");
    CHECK (c.exportLibraryDatabase (shared));
    c.saveLibraryDatabase ({});
    CHECK_EQ (c.importLibraryDatabase (shared), 1);
}

TEST ("patch maps: a patch's own map goes on with its new track, one undo step, over its library's (0184)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "PatchMap");
    auto mapNamed = [] (const char* name)
    {
        ArticulationMap m;
        m.name = name;
        Articulation a, b;
        a.name = "Long"; a.keyswitch = 24;
        b.name = "Staccato"; b.keyswitch = 25;
        m.articulations = { a, b };
        return m;
    };
    librarydb::Database db;
    librarydb::Entry e;
    e.library = "Kalibre Synth";
    e.delayMs = -45;
    e.map = mapNamed ("The Library's Map");
    db.entries = { e };
    c.saveLibraryDatabase (db);
    kf::plugins::Description d;
    CHECK (PluginManager::descriptionFor (synth(), d));

    const auto patchMap = mapNamed ("OTSYS Violin 1 Attribute");
    const Id t = c.addPluginOnNewTrack (d, "Violins I", {}, [patchMap] (Project& p, Id track) { patchmaps::putOn (p, track, patchMap); });
    const auto* track = c.project.track (t);
    CHECK (track != nullptr);
    if (! track) return;
    CHECK_EQ (track->name, std::string ("Violins I"));
    const auto* m = c.project.articulationMap (track->articulationMap);
    CHECK (m != nullptr && m->name == "OTSYS Violin 1 Attribute");   // the patch's, not the library's
    CHECK (track->articulateByLength);
    CHECK_EQ (track->delayMs, -45.0);                                // the library's delay still
    // The new track, its map and By Length are one undo step (the library's delay its own).
    c.undo();
    c.undo();
    CHECK (c.project.track (t) == nullptr);

    // With no map of its own, the library's map as before.
    const Id u = c.addPluginOnNewTrack (d, "Lead");
    const auto* um = c.project.track (u) ? c.project.articulationMap (c.project.track (u)->articulationMap) : nullptr;
    CHECK (um != nullptr && um->name == "The Library's Map");
}

TEST ("carry on in the same combination: the tracks playing the chosen note are chosen and armed for MIDI")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id fl = edit::addTrack (c.project, TrackKind::Track, "Flute");
    const Id ob = edit::addTrack (c.project, TrackKind::Track, "Oboe");
    const Id vc = edit::addTrack (c.project, TrackKind::Track, "Cello");
    const Id other = edit::addTrack (c.project, TrackKind::Track, "Horn");
    auto noteOn = [&] (Id track, int pitch)
    {
        const Id clip = edit::addMidiClip (c.project, track, 0, PPQ * 4);
        Note n; n.start = 0; n.length = PPQ * 2; n.pitch = pitch;
        return std::pair { clip, edit::addNote (c.project, clip, n) };
    };
    const auto [clip, note] = noteOn (fl, 72);
    noteOn (ob, 72);
    noteOn (vc, 48);
    noteOn (other, 67);
    c.project.track (other)->armed = true;
    c.refresh();
    c.selectClip (clip);
    c.selectedNotes = { note };
    // Pointed at, the note's doublers are found.
    c.hover (clip, note);
    CHECK_EQ (c.doubling.size(), (size_t) 2);
    c.carryOn();
    CHECK ((c.selectedTracks == std::vector<Id> { fl, ob, vc }));
    for (auto id : { fl, ob, vc }) CHECK (c.project.track (id)->armed && c.project.track (id)->armFor == ArmFor::Midi);
    CHECK (! c.project.track (other)->armed);
    c.undo();
    CHECK (c.project.track (other)->armed);
}

TEST ("track presets: saved from the song and loaded into another, beside the chosen track")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "Presets");
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Strings");
    edit::addDevice (c.project, t, synth(), DeviceRole::Instrument);
    c.project.track (t)->delayMs = -80;
    c.refresh();
    const auto f = c.trackPresetsFolder().getChildFile ("My Strings.kalibretrack");
    CHECK (c.saveTrackPreset ({ t }, f));
    c.newProject();
    const Id piano = c.addTrack (TrackKind::Track, "Piano");
    c.focusOn (piano);
    const auto before = c.project.tracks.size();
    CHECK (c.loadTrackPreset (f));
    CHECK_EQ (c.project.tracks.size(), before + 1);
    const int at = c.project.indexOf (piano) + 1;   // just after the chosen track
    CHECK (at < (int) c.project.tracks.size());
    if (at >= (int) c.project.tracks.size()) return;
    const auto& loaded = c.project.tracks[(size_t) at];
    CHECK_EQ (loaded.name, std::string ("Strings"));
    CHECK_EQ (loaded.delayMs, -80.0);
    CHECK (! loaded.devices.empty() && engine.deviceInstance (loaded.devices.front().id) != nullptr);
    CHECK_EQ (c.history.undoLabel(), std::string ("Load Track Preset My Strings"));
}

TEST ("track presets (0217): in the browser's Presets tab whatever track is chosen, found by name, loaded by a double-click into a new song, and on its map; a track's right-click saves one")
{
    testing::TheLook look;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "Presets2");
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Strings");
    edit::addDevice (c.project, t, synth(), DeviceRole::Instrument);
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
    edit::addNote (c.project, clip, { 0, 0, PPQ, 60, 100 });
    c.refresh();
    {
        // The right-click: over the track's own menu.
        testing::Held<Arrange> arrange (c);
        arrange.setSize (1200, 500);
        arrange->resized();
        kf::messages::runDispatchLoopUntil (20);
        auto* h = testing::findIn<TrackHeader> (*arrange, [t] (TrackHeader& th) { return th.id == t; });
        CHECK (h != nullptr);
        bool there = false;
        if (h != nullptr) { const auto m = h->menu(); for (auto& i : m.items()) there = there || (i.text.startsWith ("Save as a Track Preset") && i.enabled); }
        CHECK (there);
    }
    testing::Held<Browser> browser (c);
    browser.setSize (320, 600);
    browser->showTab (Browser::Tab::Presets);
    auto& list = browser->presetList();
    const auto rows = [&] { return list.getListBoxModel()->getNumRows(); };
    CHECK_EQ (rows(), 0);
    CHECK (c.saveTrackPreset ({ t }, c.trackPresetsFolder().getChildFile ("Soft Strings.kalibretrack")));
    kf::messages::runDispatchLoopUntil (60);
    CHECK_EQ (rows(), 1);   // as soon as it's saved
    // A new song, nothing in it: there, and a double-click adds the track, set up, without its clips.
    c.newProject();
    kf::messages::runDispatchLoopUntil (60);
    CHECK_EQ (rows(), 1);
    if (rows() != 1) return;
    CHECK (list.getListBoxModel()->getNameForRow (0).contains ("Soft Strings"));
    browser->look ("zzqx");
    CHECK_EQ (rows(), 0);
    browser->look ("soft");
    CHECK_EQ (rows(), 1);
    browser->look ({});
    testing::keptUi::show ("track-presets-browser", browser.snapshot (2.0f));
    const auto before = c.project.tracks.size();
    list.getListBoxModel()->listBoxItemDoubleClicked (0, {});
    CHECK_EQ (c.project.tracks.size(), before + 1);
    const auto& loaded = c.project.tracks.back();
    CHECK_EQ (loaded.name, std::string ("Strings"));
    CHECK_EQ (loaded.devices.size(), (size_t) 1);
    CHECK (loaded.version().clips.empty());
    browser->showMap (Browser::Tab::Presets);
    kf::messages::runDispatchLoopUntil (100);
    CHECK (browser->mapOf (Browser::Tab::Presets) != nullptr);
    if (auto* map = browser->mapOf (Browser::Tab::Presets)) CHECK_EQ (map->map().size(), 1);
    browser->closeMaps();
}


TEST ("UAT 9 December: a library's name is first guessed from the instrument; duplicating numbers the original too")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Lead");
    edit::addDevice (c.project, t, synth(), DeviceRole::Instrument);
    const Id horn = edit::addTrack (c.project, TrackKind::Track, "Horn");
    c.refresh();
    CHECK_EQ (c.libraryNameFor (t), String ("Kalibre Synth"));
    CHECK_EQ (c.libraryNameFor (horn), String ("Horn"));   // no instrument: its name
    c.duplicateTracks ({ horn }, 2);
    std::vector<std::string> names;
    for (auto& x : c.project.tracks) names.push_back (x.name);
    CHECK ((names == std::vector<std::string> { "Lead", "Horn 1", "Horn 2", "Horn 3" }));
    CHECK_EQ (c.history.undoLabel(), std::string ("Duplicate Tracks 2 Times"));
    // A track already numbered isn't renamed.
    c.duplicateTracks ({ c.project.tracks[3].id }, 1);
    CHECK_EQ (c.project.tracks[4].name, std::string ("Horn 4"));
    CHECK_EQ (c.project.tracks[3].name, std::string ("Horn 3"));
}

TEST ("UAT 9 December: the export queue keeps a warning, writes every track's notation, and leaves out silent stems")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "QueueUat");
    const Id loud = edit::addTrack (c.project, TrackKind::Track, "Loud");
    edit::addClip (c.project, loud, audioClip (clickFile ("queue-loud", 0.2), 0, PPQ * 4));
    edit::addDevice (c.project, loud, gain (12.0f), DeviceRole::AudioFx);   // clips a 24-bit mix
    edit::addTrack (c.project, TrackKind::Track, "Empty");
    edit::addTrack (c.project, TrackKind::Return, "Hall");   // a return nothing is sent to: no file
    std::vector<Id> midi;
    for (auto* name : { "Flute", "Oboe", "Cello" })
    {
        const Id t = edit::addTrack (c.project, TrackKind::Track, name);
        const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
        Note n; n.start = 0; n.length = PPQ; n.pitch = 60; edit::addNote (c.project, clip, n);
        midi.push_back (t);
    }
    c.selectedTracks = { midi[0], midi[1] };   // chosen at the time; the queue takes every track
    c.refresh();
    ExportJob mix; mix.name = "Mix"; mix.ringOut = false;
    ExportJob score; score.name = "Score"; score.what = ExportJob::What::MusicXml;
    ExportJob stems; stems.name = "Stems"; stems.what = ExportJob::What::AddingStems; stems.ringOut = false;
    c.project.exportQueue = { mix, score, stems };
    const auto out = folder().getChildFile ("QueueUat").getChildFile ("Exports");
    c.runExportQueue (out);
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("clips"));
    const auto xml = out.getChildFile ("QueueUat - Score.musicxml").loadFileAsString();
    CHECK (xml.contains ("Flute") && xml.contains ("Oboe") && xml.contains ("Cello"));
    const auto files = out.getChildFile ("QueueUat - Stems").findChildFiles (File::findFiles, false, "*.wav");
    std::vector<String> names;
    for (auto& f : files) names.push_back (f.getFileNameWithoutExtension());
    const auto has = [&] (const char* n) { return std::find (names.begin(), names.end(), String (n)) != names.end(); };
    CHECK (! has ("Empty"));
    CHECK (! has ("Hall"));
    CHECK (has ("Loud"));
    // Taken out of the queue: said, with Undo.
    c.apply ("Take Out of the Export Queue", [] (Project& p) { p.exportQueue.pop_back(); });
    CHECK_EQ (c.project.exportQueue.size(), (size_t) 2);
}

TEST ("UAT 9 December: the export queue's window and its buttons stay put however long the queue")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    struct Shape { kf::draw::IntRect window; std::vector<kf::draw::IntRect> buttons; std::vector<bool> on; };
    auto shape = [&c]
    {
        // Laid out as Kalibre's own question window lays it out over the main window (JUCE's AlertWindow before, 0199 layer 7, piece 8).
        kf::ui::QuestionView w (orchestra::exportQueueWindow (c), 1440.0f, 900.0f);
        auto whole = [] (kf::draw::Rect r) { return kf::draw::IntRect ((int) std::lround (r.x), (int) std::lround (r.y), (int) std::lround (r.w), (int) std::lround (r.h)); };
        Shape s;
        s.window = whole (w.bounds());
        for (int i = 0; i < w.buttonCount(); ++i)
            if (auto* b = w.button (i))
            {
                s.buttons.push_back (whole (b->bounds()));
                s.on.push_back (b->isEnabled());
            }
        return s;
    };
    const auto empty = shape();
    ExportJob a; a.name = "Mix";
    c.project.exportQueue = { a };
    const auto one = shape();
    ExportJob b; b.name = "Every Track Through the Master, for the Film's Dubbing Stage at the End of the Week";
    b.what = ExportJob::What::EveryTrack;
    for (int i = 0; i < 14; ++i) c.project.exportQueue.push_back (b);
    const auto many = shape();
    CHECK_EQ (empty.buttons.size(), (size_t) 4);
    CHECK ((empty.window.getWidth() == one.window.getWidth() && one.window.getWidth() == many.window.getWidth()));
    CHECK ((empty.window.getHeight() == one.window.getHeight() && one.window.getHeight() == many.window.getHeight()));
    CHECK ((empty.buttons == one.buttons && one.buttons == many.buttons));
    // With nothing queued, Take the Last One Out and Export Everything are there, dimmed.
    CHECK ((empty.on == std::vector<bool> { true, false, false, true }));
    CHECK ((many.on == std::vector<bool> { true, true, true, true }));
}

TEST ("UAT 9 December: the piano roll scrolls to show notes moved or added out of view, and only then")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Violins");
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 64);
    Note a; a.start = 0; a.length = PPQ; a.pitch = 60; a.velocity = 90;
    edit::addNote (c.project, clip, a);
    c.refresh();
    c.selectClip (clip);
    PianoRoll roll (c);
    roll.setSize (1000, 700);
    kf::messages::runDispatchLoopUntil (20);
    roll.showClip();
    roll.timeline.pixelsPerTick = 0.2;   // zoomed in: about four bars shown
    roll.timeline.startTick = 0;
    roll.scrollPitch = 72;
    auto shown = [&] (Tick start, int pitch)
    {
        const auto area = roll.notesShown();
        const float x = roll.timeline.x (start);
        const float top = (roll.scrollPitch - (float) pitch) * roll.rowHeight;
        return x >= 0 && x < (float) area.getWidth() && top >= 0 && top + roll.rowHeight <= (float) area.getHeight();
    };
    auto change = [&] (const char* what, std::function<void (MidiData&)> f)
    {
        c.apply (what, [&] (Project& p) { f (p.clip (clip)->midi); });
        kf::messages::runDispatchLoopUntil (20);
    };
    CHECK (shown (0, 60));
    const Id first = c.project.clip (clip)->midi.notes.front().id;
    // Moved far later and higher: the view follows it.
    change ("Move Notes", [&] (MidiData& m) { for (auto& n : m.notes) if (n.id == first) { n.start = PPQ * 40; n.pitch = 100; } });
    CHECK (shown (PPQ * 40, 100));
    // Added far lower, back near the start (octave doubling, a run, a paste).
    change ("Add Notes", [&] (MidiData& m) { Note b; b.id = 9001; b.start = PPQ * 2; b.length = PPQ; b.pitch = 12; m.notes.push_back (b); });
    CHECK (shown (PPQ * 2, 12));
    // Changed but not moved, or added where it's seen: the view stays.
    const double start = roll.timeline.startTick;
    const float top = roll.scrollPitch;
    change ("Velocity", [&] (MidiData& m) { for (auto& n : m.notes) n.velocity = 20; });
    change ("Add Notes", [&] (MidiData& m) { Note b; b.id = 9002; b.start = PPQ * 3; b.length = PPQ; b.pitch = 14; m.notes.push_back (b); });
    CHECK_EQ (roll.timeline.startTick, start);
    CHECK_EQ (roll.scrollPitch, top);
}

TEST ("UAT 9 December: a track waiting unloaded says so on its header")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id a = edit::addTrack (c.project, TrackKind::Track, "Piano");
    const Id b = edit::addTrack (c.project, TrackKind::Track, "Celesta");
    edit::addDevice (c.project, b, synth(), DeviceRole::Instrument);
    edit::addMidiClip (c.project, a, 0, PPQ * 4);
    c.focusTrack = a;
    c.selectedTracks = { a };
    c.adaptiveLoading = true;
    c.refresh();
    CHECK_EQ (c.trackFootnote (b), String ("Unloaded until chosen"));
    CHECK (c.trackFootnote (a).isEmpty());
    c.adaptiveLoading = false;
}

TEST ("UAT 9 December: editing choices are read back when Kalibre starts (they were read through a temporary that had gone)")
{
    PluginManager plugins;
    Engine engine (plugins);
    std::unique_ptr<Controller> first = std::make_unique<Controller> (engine);
    const auto file = first->editingFile();
    const auto kept = file.existsAsFile() ? file.loadFileAsString() : String();   // the musician's own, put back after
    first->noteColours = Controller::NoteColours::Pitch;
    first->showChordTones = true;
    first->adaptiveLoading = true;
    first->transientSensitivity = 0.8;
    first->storeEditingChoices();
    first.reset();
    {
        Controller second (engine);
        CHECK (second.noteColours == Controller::NoteColours::Pitch);
        CHECK (second.showChordTones);
        CHECK (second.adaptiveLoading);
        CHECK (std::abs (second.transientSensitivity - 0.8) < 1e-9);
    }
    if (kept.isNotEmpty()) file.replaceWithText (kept); else file.deleteFile();
}
