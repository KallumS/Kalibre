// KalibreBench: how fast Kalibre is, measured the same way on every build and
// every system (decision 0191, stage 0 of docs/research/OWN-FRAMEWORK.md).
// What each measure means and how to read it: docs/framework/benchmark.md.
//
//   KalibreBench out-folder [--quick | --apart | --changes | --automation [seconds [only]] | --screen [seconds] | --ui]
//
// Writes out-folder/bench.json (every number, for comparing builds) and
// out-folder/bench.md (a table, for people and CI's summary). --quick plays
// shorter and makes smaller songs: a check that it runs, not numbers to keep.
// --apart measures only plug-ins in Kalibre against apart (0192), for work on their speed.
// --screen measures only the window on the real screen (stage 5, 0196).
//
// It touches none of the musician's files: Kalibre's folders are moved to a
// scratch folder first (kf::folders, 0191) and that folder is deleted after.

#include "OwnTypes.h"
#include "OwnTypesJuce.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "System.h"
#include "Clock.h"
#include "Maths.h"
#include "UiJuce.h"
#include "DrawnMenu.h"
#include "DrawJuce.h"
#include "Folders.h"
#include "AudioBuffer.h"
#include "Json.h"
#include "MessageLoop.h"
#include "BuiltinInstruments.h"
#include "Controller.h"
#include "MainComponent.h"
#include "Theme.h"
#include "JuceLook.h"
#include "ProjectFile.h"
#include "Edit.h"
#include "PluginManager.h"
#include "PluginApart.h"
#include "Apart.h"
#include "Arrange.h"
#include "PianoRoll.h"
#include "SettingsWindows.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <thread>

#if KF_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <psapi.h>
 #pragma comment (lib, "psapi.lib")
#else
 #include <sys/resource.h>
 #include <unistd.h>
 #include <cstdio>
 #include <string>
 #if KF_MAC
  #include <libproc.h>
 #endif
#endif

using namespace juce;
using namespace kal;

namespace
{
using SteadyClock = std::chrono::steady_clock;
double msSince (SteadyClock::time_point t) { return std::chrono::duration<double, std::milli> (SteadyClock::now() - t).count(); }

// A sound card that's only a clock: the benchmark calls the engine a block at a
// time, as fast as it can, and times each call.
struct BenchDevice : public kf::audio::Device
{
    explicit BenchDevice (int blockSize) : kf::audio::Device ("Bench", "Bench"), block (blockSize) {}
    int block;
    std::vector<kf::String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<kf::String> getInputChannelNames() override { return {}; }
    std::vector<double> getAvailableSampleRates() override { return { 48000.0 }; }
    std::vector<int> getAvailableBufferSizes() override { return { block }; }
    int getDefaultBufferSize() override { return block; }
    kf::String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    kf::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return block; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};

// One block through the engine, timed in microseconds.
struct BlockRunner
{
    explicit BlockRunner (int n) : buffer (2, n), n (n) {}
    kf::audio::Buffer<float> buffer;
    int n;
    double run (Engine& e)
    {
        buffer.clear();
        float* outs[] { buffer.getWritePointer (0), buffer.getWritePointer (1) };
        const auto t = SteadyClock::now();
        e.audioDeviceIOCallback (nullptr, 0, outs, 2, n);
        return std::chrono::duration<double, std::micro> (SteadyClock::now() - t).count();
    }
};

double peakMemoryMB();   // below
double processMemoryMB (int pid);   // another process's, now: a plug-in's helper (0192)

struct Stats { double mean = 0, p50 = 0, p99 = 0, max = 0; size_t count = 0; };
Stats statsOf (std::vector<double> v)
{
    Stats s;
    if (v.empty()) return s;
    std::sort (v.begin(), v.end());
    double sum = 0;
    for (double x : v) sum += x;
    s.count = v.size();
    s.mean = sum / (double) v.size();
    s.p50 = v[v.size() / 2];
    s.p99 = v[std::min (v.size() - 1, (size_t) ((double) v.size() * 0.99))];
    s.max = v.back();
    return s;
}

//==============================================================================
// The songs: made here, the same on every system, needing nothing installed.
// `tracks` tracks of chords and a bass line looping over 16 bars; with
// `synths`, each played by Kalibre Synth (built in, so every system has it).
// Every `folderEvery` tracks are gathered in a folder, as a big template's are.
//
// With `automated`, each track is as a heavily produced song's is: its volume,
// pan and four of the synth's controls drawn with a point every sixteenth
// (1,024 points a lane over the 64 bars), and two LFOs moving three more.
Project makeSong (int tracks, int notesPerTrack, bool synths, int folderEvery = 0, bool automated = false)
{
    Project p;
    p.name = "Bench";
    p.tempo.setTempoAt (0, 120);
    p.loop = { 0, PPQ * 64, true };
    Id folder = 0;
    for (int i = 0; i < tracks; ++i)
    {
        if (folderEvery > 0 && i % folderEvery == 0)
            folder = edit::addTrack (p, TrackKind::Folder, "Section " + std::to_string (i / folderEvery + 1));
        const Id t = edit::addTrack (p, TrackKind::Track, "Track " + std::to_string (i + 1), 0, folder);
        p.track (t)->colour = 0xff6FA8DC + (unsigned) (i % 7) * 0x00101010;
        const Id dev = synths ? edit::addDevice (p, t, synthRef(), DeviceRole::Instrument) : 0;
        if (automated && dev != 0)
        {
            auto& track = *p.track (t);
            auto lane = [&] (AutoTarget::Kind kind, int param, double phase)
            {
                AutoTarget target;
                target.kind = kind;
                target.device = param >= 0 ? dev : 0;
                target.param = param;
                auto& l = edit::laneFor (track, target, 0.5);
                l.id = p.newId();
                for (Tick at = 0; at < PPQ * 64; at += PPQ / 4)
                    l.points.push_back ({ at, 0.5 + 0.4 * std::sin (phase + (double) at / PPQ * 0.7), at % PPQ == 0 ? 0.3 : 0.0, false });
            };
            lane (AutoTarget::Kind::Volume, -1, 0.0);
            lane (AutoTarget::Kind::Pan, -1, 1.0);
            // Kalibre Synth's Osc Mix, Cutoff, Resonance and Key Track.
            for (int param : { 4, 6, 7, 9 }) lane (AutoTarget::Kind::DeviceParam, param, (double) param);
            for (int m = 0; m < 2; ++m)
            {
                Modulator mod;
                mod.id = p.newId();
                mod.name = "LFO " + std::to_string (m + 1);
                mod.syncBeats = m == 0 ? 1.0 : 0.75;
                if (m == 0) mod.targets = { { dev, 8, 0.5, "Env Amount" }, { dev, 5, 0.2, "Noise" } };
                else mod.targets = { { dev, 2, 0.1, "Osc 2 Pitch" } };
                track.modulators.push_back (mod);
            }
        }
        const Id c = edit::addMidiClip (p, t, 0, PPQ * 64);
        auto& notes = p.clip (c)->midi.notes;
        notes.reserve ((size_t) notesPerTrack);
        // A chord or a bass note every half beat, low tracks lower: sorted by start as they're made.
        for (int k = 0; k < notesPerTrack; ++k)
        {
            Note n;
            n.id = p.newId();
            n.start = (Tick) ((int64_t) k * (PPQ * 64) / std::max (1, notesPerTrack));
            n.length = std::max<Tick> (PPQ / 4, (PPQ * 64) / std::max (1, notesPerTrack));
            n.pitch = 36 + (i * 5 + k * 7) % 60;
            n.velocity = 60 + (k * 13) % 60;
            notes.push_back (n);
        }
        std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b)
                          { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    }
    return p;
}

//==============================================================================
struct Measure
{
    kf::String name, unit, better, about;
    double value = 0;
    kf::json::Value detail;   // null for none
};

struct Results
{
    std::vector<Measure> all;
    void add (const kf::String& name, double value, const kf::String& unit, const kf::String& about, kf::json::Value detail = {}, const kf::String& better = "lower")
    {
        all.push_back ({ name, unit, better, about, value, detail });
        std::printf ("  %-34s %12.3f %s\n", name.toRawUTF8(), value, unit.toRawUTF8());
        std::fflush (stdout);
    }
};

// bench.json's parts, written as JUCE's JSON wrote them (kf::json).
kf::json::Value detailOf (const Stats& s)
{
    kf::json::Value o = kf::json::Value::object();
    o["mean"] = s.mean;
    o["p50"] = s.p50;
    o["p99"] = s.p99;
    o["max"] = s.max;
    o["count"] = (std::int64_t) s.count;
    return o;
}

// Everything Kalibre needs to play a song, made fresh for each measure so one
// can't warm the next.
struct Rig
{
    PluginManager plugins;
    Engine engine { plugins };
    Controller c { engine };
    std::unique_ptr<BenchDevice> device;

    void start (Project song, int blockSize)
    {
        c.project = std::move (song);
        device = std::make_unique<BenchDevice> (blockSize);
        engine.audioDeviceAboutToStart (device.get());
        MessageManager::getInstance()->runDispatchLoopUntil (20);
        c.refresh();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
    void stop()
    {
        if (engine.isPlaying()) c.stop();
        if (device != nullptr) engine.audioDeviceStopped();
    }
    ~Rig() { stop(); }
};

//==============================================================================
// Audio: the engine playing a song, a block at a time. Its "load" is the mean
// time a block takes over the time it lasts (64 samples at 48 kHz: 1.33 ms).
//
// Apart (0192, layer 5): the same song with every synth in a helper of its own,
// the block's deadline its own length as in Kalibre; the helpers' memory too.
void audio (Results& r, int tracks, int blockSize, double seconds, bool automated = false, bool apart = false)
{
    const auto rule = PluginApart::rule();
    if (apart) PluginApart::rule() = [] (const PluginRef& ref) { return ref.identifier == synthRef().identifier; };
    Rig rig;
    rig.start (makeSong (tracks, 64, true, 0, automated), blockSize);
    PluginApart::rule() = rule;
    std::vector<PluginApart*> helpers;
    for (auto& t : rig.c.project.tracks)
        for (auto& d : t.devices)
            if (auto* p = kfOf<PluginApart> (rig.engine.deviceInstance (d.id))) helpers.push_back (p);
    if (apart && (int) helpers.size() != tracks) std::printf ("  (only %d of %d synths went apart)\n", (int) helpers.size(), tracks);
    const int loaded = rig.engine.loadedPlugins();
    rig.c.play();
    BlockRunner block (blockSize);
    const int warm = (int) (48000.0 * 0.5 / blockSize), count = (int) (48000.0 * seconds / blockSize);
    const double blockUs = 1.0e6 * blockSize / 48000.0;
    std::vector<double> us;
    us.reserve ((size_t) count);
    // On a real-time thread, as a sound card's is: on an ordinary one, every helper woken
    // (a real-time thread) took the core from it, which the musician's Kalibre never sees.
    std::thread ([&]
    {
        kf::apart::makeRealtime ((int64_t) blockUs);
        for (int i = 0; i < warm; ++i) block.run (rig.engine);
        for (int i = 0; i < count; ++i) us.push_back (block.run (rig.engine));
    }).join();
    const auto s = statsOf (us);
    const auto name = kf::String (automated ? "automated." : "audio.") + kf::String (apart ? "apart." : "") + kf::String (tracks) + "tracks." + kf::String (blockSize);
    int late = 0;
    double mb = 0;
    for (auto* h : helpers) { late += h->lateBlocks(); mb += processMemoryMB (h->helperProcess().processId()); }
    auto d = detailOf (s);
    if (apart)
    {
        d["helpers"] = (int) helpers.size();
        d["lateBlocks"] = late;
        d["helpersMB"] = mb;
    }
    d["pluginsLoaded"] = loaded;
    d["blockUs"] = blockUs;
    d["threads"] = rig.engine.audioThreads();
    r.add (name + ".load", s.mean / blockUs * 100.0, "% of real time",
           kf::String (tracks) + " tracks of Kalibre Synth" + (apart ? ", each in a helper of its own" : "") + (automated ? ", each with 6 automation lanes (a point every sixteenth) and 2 LFOs" : "")
           + ", " + kf::String (blockSize) + "-sample blocks: the mean block's time over the block's length", d);
    r.add (name + ".p99", s.p99, "us", "the slowest 1 in 100 blocks; a dropout is a block over " + kf::String (blockUs, 0) + " us");
    if (apart && ! helpers.empty())
    {
        r.add (name + ".late", late, "blocks", "blocks a helper didn't answer in time (silence from it), of " + kf::String (count + warm) + " played");
        if (mb > 0) r.add (name + ".helperMB", mb / (double) helpers.size(), "MB", "the memory each helper holds, on average (" + kf::String ((int) helpers.size()) + " helpers)");
    }
}

// Changes while playing: a track with an instrument added while the engine
// plays on another thread, as the audio thread does. How long the change takes
// on the message thread, and the slowest block played while it happened.
void changesWhilePlaying (Results& r, int tracks, int changes, bool synths = true)
{
    Rig rig;
    rig.start (makeSong (tracks, 64, synths, synths ? 0 : 50), 256);
    const kf::String big = synths ? "" : "big.";
    rig.c.play();
    std::atomic<bool> going { true }, changing { false };
    std::atomic<double> worstDuring { 0 }, worstBefore { 0 };
    std::thread audioThread ([&]
    {
        BlockRunner block (256);
        while (going.load())
        {
            const bool during = changing.load();
            const double us = block.run (rig.engine);
            auto& worst = during ? worstDuring : worstBefore;
            if (us > worst.load()) worst.store (us);
            // At most real time's pace, so the change isn't starved of the processor.
            std::this_thread::sleep_for (std::chrono::microseconds ((int) std::max (0.0, 5333.0 - us)));
        }
    });
    std::this_thread::sleep_for (std::chrono::milliseconds (300));
    // Each change made `changes` times, the engine brought up to date after each.
    auto time = [&] (std::function<void (int)> change)
    {
        std::vector<double> ms;
        for (int i = 0; i < changes; ++i)
        {
            change (i);
            changing = true;
            const auto t0 = SteadyClock::now();
            rig.c.refresh();
            ms.push_back (msSince (t0));
            changing = false;
            MessageManager::getInstance()->runDispatchLoopUntil (30);
        }
        return statsOf (ms);
    };
    // The changes a musician makes most: a note moved, a fader moved. Neither changes
    // what's connected to what, so neither should cost the whole song (stage 2, layer 3).
    const auto note = time ([&] (int i)
    {
        auto& t = rig.c.project.tracks[(size_t) i % rig.c.project.tracks.size()];
        if (! t.clips().empty() && ! t.version().clips.front().midi.notes.empty())
            t.version().clips.front().midi.notes.front().pitch += (i % 2 == 0 ? 1 : -1);
    });
    const auto volume = time ([&] (int i)
    {
        rig.c.project.tracks[(size_t) i % rig.c.project.tracks.size()].volumeDb = -1.0 - (i % 6);
    });
    const auto s = time ([&] (int i)
    {
        const Id t = edit::addTrack (rig.c.project, TrackKind::Track, "Added " + std::to_string (i + 1));
        edit::addDevice (rig.c.project, t, synthRef(), DeviceRole::Instrument);
    });
    going = false;
    audioThread.join();
    const kf::String song = kf::String (tracks) + "-track song" + (synths ? "" : " (no plug-ins, in folders of 50)");
    r.add ("change." + big + "note", note.mean, "ms", "a note moved on one track of a " + song + " while it plays: the engine brought up to date", detailOf (note));
    r.add ("change." + big + "volume", volume.mean, "ms", "one track's fader moved in the same song: the engine brought up to date", detailOf (volume));
    r.add ("change." + big + "addTrack", s.mean, "ms", "a track with Kalibre Synth added to a " + song + " while it plays: the engine brought up to date", detailOf (s));
    if (! synths) return;
    kf::json::Value d = kf::json::Value::object();
    d["worstBlockBeforeUs"] = worstBefore.load();
    r.add ("change.worstBlock", worstDuring.load(), "us", "the slowest 256-sample block played while those changes were made (one lasts 5333 us)", d);
}

// A big song: saved, read back, and opened (the engine made ready for it).
void bigSong (Results& r, int tracks, int notesPerTrack, Project& keep)
{
    auto song = makeSong (tracks, notesPerTrack, false, 50);
    auto t0 = SteadyClock::now();
    const auto text = file::save (song);
    r.add ("song.save", msSince (t0), "ms", kf::String (tracks) + " tracks, " + kf::String (tracks * notesPerTrack) + " notes, written as a .kalibre file's text");
    t0 = SteadyClock::now();
    auto loaded = file::load (text);
    r.add ("song.read", msSince (t0), "ms", "the same file's text read back into a song");
    r.add ("song.size", (double) text.size() / 1.0e6, "MB", "the file's size", kf::json::Value::object());
    if (! loaded) { std::printf ("the big song didn't read back\n"); return; }
    const double before = peakMemoryMB();
    Rig rig;
    rig.c.project = std::move (*loaded);
    t0 = SteadyClock::now();
    rig.c.refresh();
    const double openMs = msSince (t0);
    kf::json::Value m = kf::json::Value::object();
    m["peakMemoryBeforeMB"] = before;
    m["peakMemoryAfterMB"] = peakMemoryMB();
    r.add ("song.open", openMs, "ms", "the engine made ready for it (the controller's refresh)", m);
    keep = rig.c.project;
}

// The window: the whole of it drawn into a picture, as many times as asked.
// JUCE's own software drawing, the same on every system; a system's own drawing
// on screen differs (docs/framework/benchmark.md).
void window (Results& r, const Project& song, int frames)
{
    Rig rig;
    rig.c.project = song;
    rig.c.focusTrack = rig.c.project.tracks[1].id;
    rig.c.selectedTracks = { rig.c.focusTrack };
    rig.c.refresh();
    MainComponent w (rig.c);
    w.setSize (1600, 1000);
    auto time = [&] (const kf::String& name, const kf::String& about)
    {
        w->resized();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        (void) w.createComponentSnapshot (w.getLocalBounds(), true, 1.0f);   // the first, warming caches, not counted
        std::vector<double> ms;
        for (int i = 0; i < frames; ++i)
        {
            w.repaint();
            const auto t0 = SteadyClock::now();
            (void) w.createComponentSnapshot (w.getLocalBounds(), true, 1.0f);
            ms.push_back (msSince (t0));
        }
        const auto s = statsOf (ms);
        r.add (name, s.mean, "ms", about, detailOf (s));
    };
    time ("window.arrangement", "the whole window, 1600 x 1000, with the big song's arrangement");
    // An edit answered: a note moved (one undo step, as a drag ends), and the window
    // drawn again. What the musician waits for after every gesture.
    {
        const Id clip = rig.c.project.tracks[1].clips().empty() ? 0 : rig.c.project.tracks[1].clips().front().id;
        std::vector<double> ms;
        for (int i = 0; clip != 0 && i < frames; ++i)
        {
            const auto t0 = SteadyClock::now();
            rig.c.apply ("Move Note", [&] (Project& p)
            {
                if (auto* cl = p.clip (clip); cl != nullptr && ! cl->midi.notes.empty())
                    cl->midi.notes.front().pitch = 48 + i % 24;
            });
            w.repaint();
            (void) w.createComponentSnapshot (w.getLocalBounds(), true, 1.0f);
            ms.push_back (msSince (t0));
        }
        const auto s = statsOf (ms);
        r.add ("response.edit", s.mean, "ms", "a note moved in the big song (one undo step) and the whole window drawn again", detailOf (s));
    }
    // The track with the most notes, its clip in the piano roll.
    Id biggest = 0;
    size_t most = 0;
    for (auto& t : rig.c.project.tracks)
        for (auto& cl : t.clips())
            if (cl.midi.notes.size() > most) { most = cl.midi.notes.size(); biggest = cl.id; }
    if (biggest != 0)
    {
        rig.c.selectClip (biggest);
        rig.c.editor = EditorKind::PianoRoll;
        rig.c.zoneTab = ZoneTab::Editor;
        rig.c.viewChanged();
        time ("window.pianoRoll", "the whole window with a clip of " + kf::String ((int) most) + " notes open in the piano roll");
    }
    rig.c.zoneTab = ZoneTab::Mixer;
    rig.c.viewChanged();
    time ("window.mixer", "the whole window with the mixer open");
}

// The window on the real screen (stage 5, 0196, layer 1): the system's own drawing,
// as the musician sees it, where window.* above is JUCE's software drawing into a
// picture. Each view is moved once a screen refresh (as a scroll or a meter
// would), for a few seconds: how long each frame took to draw, and how many
// frames a second reached the screen. Nothing when there's no screen.
struct Timed : public Component
{
    explicit Timed (Component& inside) { addAndMakeVisible (inside); }
    void resized() override { if (auto* c = getChildComponent (0)) c->setBounds (getLocalBounds()); }
    void paint (Graphics&) override { started = SteadyClock::now(); }
    // A system may draw a frame in several pieces (JUCE paints each changed
    // rectangle): the pieces drawn in one refresh are one frame.
    void paintOverChildren (Graphics&) override
    {
        const double ms = msSince (started);
        if (! frames.empty() && lastRefresh == refresh) frames.back() += ms;
        else frames.push_back (ms);
        lastRefresh = refresh;
    }
    SteadyClock::time_point started;
    std::vector<double> frames;
    int refresh = 0, lastRefresh = -1;
};

// A view, JUCE's or Kalibre's own carried (0197).
template <typename View> View* findView (Component& in) { return uikf::find<View> (in); }

// One clip far bigger than the rest, for the piano roll.
void addBigClip (Project& big, int count)
{
    if (big.tracks.size() <= 1) return;
    auto one = makeSong (1, count, false);
    auto& t = big.tracks[1];
    if (! t.clips().empty() && ! one.tracks.empty() && ! one.tracks[0].clips().empty())
    {
        auto& notes = t.version().clips.front().midi.notes;
        notes = one.tracks[0].clips().front().midi.notes;
        for (auto& n : notes) n.id = big.newId();
    }
}

void screen (Results& r, const Project& song, double seconds)
{
    if (Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr)
    {
        std::printf ("  no screen: the window isn't measured on screen\n");
        return;
    }
    Rig rig;
    rig.c.project = song;
    rig.c.focusTrack = rig.c.project.tracks[1].id;
    rig.c.selectedTracks = { rig.c.focusTrack };
    rig.c.refresh();
    MainComponent w (rig.c);
    Timed timed (w);
    timed.setSize (1600, 1000);
    timed.setOpaque (true);
    timed.addToDesktop (ComponentPeer::windowAppearsOnTaskbar);
    timed.setTopLeftPosition (40, 40);
    timed.setVisible (true);
    MessageManager::getInstance()->runDispatchLoopUntil (500);

    // step: moves the view a little, as a frame of a scroll would.
    auto measure = [&] (const kf::String& name, const kf::String& about, std::function<void()> step)
    {
        timed.resized();
        MessageManager::getInstance()->runDispatchLoopUntil (200);
        timed.frames.clear();
        timed.lastRefresh = -1;
        int refreshes = 0;
        // Once a screen refresh, as JUCE's own animations are driven.
        VBlankAttachment vblank (&timed, [&] { timed.refresh = ++refreshes; step(); });
        const auto t0 = SteadyClock::now();
        MessageManager::getInstance()->runDispatchLoopUntil ((int) (seconds * 1000.0));
        const double took = msSince (t0) / 1000.0;
        const auto s = statsOf (timed.frames);
        auto d = detailOf (s);
        d["framesPerSecond"] = (double) timed.frames.size() / took;
        d["refreshesPerSecond"] = (double) refreshes / took;
        r.add (name + ".draw", s.mean, "ms", about + ": each frame's drawing, on screen", d);
        r.add (name + ".fps", (double) timed.frames.size() / took, "frames/s", about + ": frames that reached the screen a second (the screen's refreshes in detail)", d);
    };

    auto* arrange = findView<Arrange> (w);
    if (arrange != nullptr)
    {
        int frame = 0;
        measure ("screen.arrangement", "the big song's arrangement scrolled down its tracks", [&]
        {
            // Down a track and a half a frame, back up every 200 frames.
            kf::ui::Mouse m;
            m.position = { arrange->getWidth() / 2.0f, arrange->getHeight() / 2.0f };
            kf::ui::Wheel wheel;
            wheel.deltaY = (frame++ / 200) % 2 == 0 ? -0.15f : 0.15f;
            arrange->mouseWheel (m, wheel);
        });
    }
    // The track with the most notes, its clip in the piano roll, scrolled along.
    Id biggest = 0;
    for (size_t most = 0; auto& t : rig.c.project.tracks)
        for (auto& cl : t.clips())
            if (cl.midi.notes.size() > most) { most = cl.midi.notes.size(); biggest = cl.id; }
    if (biggest != 0)
    {
        rig.c.selectClip (biggest);
        rig.c.editor = EditorKind::PianoRoll;
        rig.c.zoneTab = ZoneTab::Editor;
        rig.c.viewChanged();
        MessageManager::getInstance()->runDispatchLoopUntil (200);
        if (auto* roll = findView<PianoRoll> (w))
        {
            int frame = 0;
            measure ("screen.pianoRoll", "its biggest clip in the piano roll, scrolled along", [&]
            {
                kf::ui::Mouse m;
                m.position = { roll->getWidth() / 2.0f, roll->getHeight() / 2.0f };
                kf::ui::Wheel wheel;
                wheel.deltaX = (frame++ / 200) % 2 == 0 ? -0.5f : 0.5f;
                roll->mouseWheel (m, wheel);
            });
        }
    }
    rig.c.zoneTab = ZoneTab::Mixer;
    rig.c.viewChanged();
    MessageManager::getInstance()->runDispatchLoopUntil (200);
    // The mixer drawn again every refresh, as its meters are while playing.
    measure ("screen.mixer", "the mixer, its meters drawn every refresh", [&] { w.repaint(); });
    timed.removeFromDesktop();
}

double processMemoryMB (int pid)
{
    if (pid <= 0) return 0;
   #if KF_WINDOWS
    double mb = 0;
    if (HANDLE h = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD) pid))
    {
        PROCESS_MEMORY_COUNTERS pmc {};
        if (GetProcessMemoryInfo (h, &pmc, sizeof (pmc))) mb = (double) pmc.WorkingSetSize / 1.0e6;
        CloseHandle (h);
    }
    return mb;
   #else
    // Its resident memory, in kilobytes over a thousand, as `ps -o rss=` gave it,
    // asked of the system itself, as ps asks it.
   #if KF_MAC
    proc_taskinfo info {};
    if (proc_pidinfo (pid, PROC_PIDTASKINFO, 0, &info, (int) sizeof (info)) != (int) sizeof (info)) return 0;
    return (double) info.pti_resident_size / 1024.0 / 1.0e3;
   #else
    long size = 0, resident = 0;
    if (FILE* f = std::fopen (("/proc/" + std::to_string (pid) + "/statm").c_str(), "r"))
    {
        if (std::fscanf (f, "%ld %ld", &size, &resident) != 2) resident = 0;
        std::fclose (f);
    }
    return (double) resident * (double) sysconf (_SC_PAGESIZE) / 1024.0 / 1.0e3;
   #endif
   #endif
}

double peakMemoryMB()
{
   #if KF_WINDOWS
    PROCESS_MEMORY_COUNTERS pmc {};
    GetProcessMemoryInfo (GetCurrentProcess(), &pmc, sizeof (pmc));
    return (double) pmc.PeakWorkingSetSize / 1.0e6;
   #else
    rusage u {};
    getrusage (RUSAGE_SELF, &u);
    #if KF_MAC
    return (double) u.ru_maxrss / 1.0e6;   // bytes on the Mac
    #else
    return (double) u.ru_maxrss / 1.0e3;   // kilobytes on Linux
    #endif
   #endif
}

kf::String markdown (const Results& r, const kf::String& heading)
{
    kf::String md = "### " + heading + "\n\n| Measure | Value | What it is |\n| --- | ---: | --- |\n";
    for (auto& m : r.all)
        md << "| `" << m.name << "` | " << kf::String (m.value, m.value < 10 ? 2 : 1) << " " << m.unit << " | " << m.about << " |\n";
    return md;
}
} // namespace

// The rest of the window as it is (stage 5b, 0197, layer 1): what Kalibre's own
// menus, questions, windows and text boxes are held to. Each timed from asking
// to drawn, the first not counted. Nothing when there's no screen (menus and
// windows need one).
void uiTimes (Results& r, const Project& song, int times)
{
    if (Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr)
    {
        std::printf ("  no screen: menus and windows aren't measured\n");
        return;
    }
    Rig rig;
    rig.c.project = song;
    rig.c.refresh();
    MainComponent w (rig.c);
    w.setSize (1600, 1000);
    w.setOpaque (true);
    w.addToDesktop (ComponentPeer::windowAppearsOnTaskbar);
    w.setTopLeftPosition (40, 40);
    w.setVisible (true);
    MessageManager::getInstance()->runDispatchLoopUntil (300);
    auto settle = [] { MessageManager::getInstance()->runDispatchLoopUntil (30); };
    auto measure = [&] (const kf::String& name, const kf::String& about, std::function<double()> once)
    {
        (void) once();   // the first warms caches: not counted
        std::vector<double> ms;
        for (int i = 0; i < times; ++i) ms.push_back (once());
        const auto s = statsOf (ms);
        r.add (name, s.mean, "ms", about, detailOf (s));
    };

    // A menu: the Edit menu, from asked to drawn on screen.
    measure ("ui.menu", "the Edit menu, from asked for to drawn on screen", [&]
    {
        const auto t0 = SteadyClock::now();
        if (uikf::drawnMenus())   // Kalibre's own drawn (0199, layer 5): measured until it's open and drawn, then let go of
        {
            using kf::ui::DrawnMenu;
            uikf::show (w->menuFor (1), &w);
            for (int i = 0; i < 500 && DrawnMenu::levels() == 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (1);
            if (DrawnMenu::levels() > 0)   // drawn once, as JUCE's snapshot below draws its window
            {
                const auto f = DrawnMenu::frameOf (0);
                Image img (Image::ARGB, jmax (1, (int) f.w), jmax (1, (int) f.h), true);
                Graphics g (img);
                kal::JuceCanvas c (g);
                if (auto* level = DrawnMenu::windowOf (0)) level->paint (c, { 0.0f, 0.0f, f.w, f.h });
            }
            const double ms = DrawnMenu::levels() > 0 ? msSince (t0) : -1.0;
            uikf::dismissMenus();
            settle();
            return ms;
        }
       #if KF_MAC
        if (uikf::macMenusOn())   // the Mac's own (0199, layer 2): measured until it's open, then let go of
        {
            double opened = -1.0;
            uikf::closeMacMenuWhenOpen ([&] { opened = msSince (t0); });
            uikf::show (w->menuFor (1), &w);
            for (int i = 0; i < 5000 && opened < 0; ++i) MessageManager::getInstance()->runDispatchLoopUntil (1);
            settle();
            return opened;
        }
       #endif
        const int before = Desktop::getInstance().getNumComponents();
        uikf::show (w->menuFor (1), &w);   // Kalibre's own (0197, layer 3), shown by JUCE's
        Component* shown = nullptr;
        for (int i = 0; i < 500 && shown == nullptr; ++i)
        {
            MessageManager::getInstance()->runDispatchLoopUntil (1);
            if (Desktop::getInstance().getNumComponents() > before)
                shown = Desktop::getInstance().getComponent (Desktop::getInstance().getNumComponents() - 1);
        }
        if (shown != nullptr) (void) shown->createComponentSnapshot (shown->getLocalBounds(), true, 1.0f);
        const double ms = msSince (t0);
        PopupMenu::dismissAllActiveMenus();
        settle();
        return ms;
    });

    // A question in the window (0002): the tempo's, from asked to drawn.
    measure ("ui.question", "a question asked in the window (the tempo's), from asked to drawn", [&]
    {
        const auto t0 = SteadyClock::now();
        kf::ui::Question q ("Tempo", "BPM at the cursor (a change from there on):");   // Kalibre's own (0197, layer 3)
        q.addText ("bpm", "120.00");
        q.addButton ("Set", 1, kf::ui::Question::Key::returnKey);
        q.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        uikf::ask (q);
        (void) w.createComponentSnapshot (w.getLocalBounds(), true, 1.0f);
        const double ms = msSince (t0);
        q.closer() (0);
        settle();
        return ms;
    });

    // A settings window: the Studio's, made, shown and drawn.
    measure ("ui.settingsWindow", "a settings window (File > Studio...), made, shown and drawn", [&]
    {
        const auto t0 = SteadyClock::now();
        auto studio = std::make_unique<StudioWindow> (rig.c);
        studio->setVisible (true);
        (void) studio->snapshot (1.0f);
        const double ms = msSince (t0);
        studio.reset();
        settle();
        return ms;
    });

    // A character typed into a text box, and the box drawn again.
    TextEditor box;
    box.setBounds (20, 60, 300, 28);
    w.addAndMakeVisible (box);
    box.grabKeyboardFocus();
    measure ("ui.type", "a character typed into a text box and the box drawn again", [&]
    {
        const auto t0 = SteadyClock::now();
        box.keyPressed (KeyPress ('a', ModifierKeys(), 'a'));
        (void) box.createComponentSnapshot (box.getLocalBounds(), true, 1.0f);
        const double ms = msSince (t0);
        if (box.getTotalNumChars() > 200) box.clear();
        return ms;
    });
    w.removeChildComponent (&box);

    // The same, into Kalibre's own text box (kf::ui::TextBox, 0197 layer 5).
    theme::TextBox own;
    own.setBounds (20, 60, 300, 28);
    uikf::JuceView ownOnScreen (own);   // carried in the bench's JUCE window
    w.addAndMakeVisible (ownOnScreen);
    own.setVisible (true);
    own.grabKeyboardFocus();
    measure ("ui.typeOwn", "a character typed into Kalibre's own text box and the box drawn again", [&]
    {
        const auto t0 = SteadyClock::now();
        ownOnScreen.keyPressed (KeyPress ('a', ModifierKeys(), 'a'));
        (void) ownOnScreen.createComponentSnapshot (ownOnScreen.getLocalBounds(), true, 1.0f);
        const double ms = msSince (t0);
        if (own.getTotalNumChars() > 200) own.clear();
        return ms;
    });
    w.removeChildComponent (&ownOnScreen);

    // A device's frame (a JSFX's, 760 by 480 on a Retina screen) turned into the theme
    // (theme::deviceColours): its ground, words in a few greys, a meter's gradient.
    Image frame (Image::ARGB, 1520, 960, true);
    {
        Graphics g (frame);
        g.fillAll (Colour (0xff111419));
        kf::Random rnd (7);
        for (int i = 0; i < 400; ++i)
        {
            g.setColour (Colour (0xff8b929d).interpolatedWith (Colour (0xffDDE1E7), rnd.nextFloat()));
            g.setFont (FontOptions (12.0f + rnd.nextFloat() * 10.0f));
            g.drawText ("Chain Link Fence", rnd.nextInt (1400), rnd.nextInt (940), 200, 20, Justification::left);
        }
        g.setGradientFill (ColourGradient (Colour (0xff1C1F29), 0, 600, Colour (0xffF4A848), 1520, 600, false));
        g.fillRect (0, 600, 1520, 120);
    }
    theme::usePalette (4);   // a light one: every colour moves
    measure ("ui.deviceTheme", "a device's 1520x960 frame (a JSFX's on a Retina screen) turned into the theme", [&]
    {
        auto copy = frame.createCopy();
        const auto t0 = SteadyClock::now();
        theme::deviceColours (copy);
        return msSince (t0);
    });
    theme::usePalette (0);
}

int main (int argc, char** argv)
{
    // The plug-in scanner runs the program it's in again as its helper (0047).
    if (argc > 1 && std::strcmp (argv[1], PluginManager::workerFlag) == 0)
        return PluginManager::runWorker (argc, argv);
    if (argc > 1 && std::strcmp (argv[1], PluginApart::helperFlag) == 0)
        return PluginApart::runHelper (argc, argv);
    const bool quick = argc > 2 && std::strcmp (argv[2], "--quick") == 0;
    const bool apartOnly = argc > 2 && std::strcmp (argv[2], "--apart") == 0;
    // Kalibre's folders moved to a scratch folder before anything reads or writes one (0191).
    const auto scratch = kf::File::getSpecialLocation (kf::File::tempDirectory)
                             .getChildFile ("kalibre-bench-" + kf::String (kf::time::nowMs()));
    kf::folders::useInstead (toJuce (scratch));

    ScopedJuceInitialiser_GUI gui;
    kal::useJuceMessageLoop();   // kf's messages and timers (0194, layer 4)
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    const kf::File out = argc > 1 ? kf::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : kf::File::getCurrentWorkingDirectory();
    out.createDirectory();

    const kf::String build = kf::system::environment ("KALIBRE_BUILD", "0");
   #if KF_DEBUG
    const kf::String config = "Debug";
   #else
    const kf::String config = "Release";
   #endif
    std::printf ("KalibreBench, Build %s (%s), %s, %s, %d cores%s\n", build.toRawUTF8(), config.toRawUTF8(),
                 kf::system::operatingSystemName().toRawUTF8(), kf::system::cpuModel().toRawUTF8(),
                 kf::system::numCpus(), quick ? ", quick" : "");

    Results r;
    std::map<std::string, double> memoryAt;
    const auto started = SteadyClock::now();
    const double seconds = quick ? 1.0 : 8.0;
    if (argc > 2 && std::strcmp (argv[2], "--apart-long") == 0)   // one long measure, to profile
    {
        audio (r, 64, 64, 20.0, false, true);
        scratch.deleteRecursively();
        return 0;
    }
    if (argc > 2 && std::strcmp (argv[2], "--automation") == 0)   // only automation's cost, for stage 2's layer 4
    {
        const double secs = argc > 3 ? std::atof (argv[3]) : 8.0;
        if (! (argc > 4 && std::strcmp (argv[4], "only") == 0)) audio (r, 128, 128, secs);   // "only": the automated song alone, to profile
        audio (r, 128, 128, secs, true);
        out.getChildFile ("bench.md").replaceWithText (markdown (r, "KalibreBench --automation, Build " + build + " (" + config + "), "
                                                                     + kf::system::cpuModel()));
        std::printf ("%s\n", out.getChildFile ("bench.md").loadFileAsString().toRawUTF8());
        scratch.deleteRecursively();
        return 0;
    }
    if (argc > 2 && std::strcmp (argv[2], "--ui") == 0)   // only menus, questions, windows and typing, for stage 5b (0197)
    {
        Project big;
        bigSong (r, 500, 10, big);
        uiTimes (r, big, 10);
        out.getChildFile ("bench.md").replaceWithText (markdown (r, "KalibreBench --ui, Build " + build + " (" + config + "), "
                                                                     + kf::system::cpuModel()));
        std::printf ("%s\n", out.getChildFile ("bench.md").loadFileAsString().toRawUTF8());
        scratch.deleteRecursively();
        return 0;
    }
    if (argc > 2 && std::strcmp (argv[2], "--screen") == 0)   // only the window on screen, for stage 5 (0196)
    {
        Project big;
        bigSong (r, 5000, 20, big);
        addBigClip (big, 100000);
        screen (r, big, argc > 3 ? std::atof (argv[3]) : 4.0);
        out.getChildFile ("bench.md").replaceWithText (markdown (r, "KalibreBench --screen, Build " + build + " (" + config + "), "
                                                                     + kf::system::cpuModel()));
        std::printf ("%s\n", out.getChildFile ("bench.md").loadFileAsString().toRawUTF8());
        scratch.deleteRecursively();
        return 0;
    }
    if (argc > 2 && std::strcmp (argv[2], "--changes") == 0)   // only the changes, for stage 2's layer 3
    {
        changesWhilePlaying (r, 128, 10);
        changesWhilePlaying (r, 2000, 10, false);
        out.getChildFile ("bench.md").replaceWithText (markdown (r, "KalibreBench --changes, Build " + build + " (" + config + "), "
                                                                     + kf::system::cpuModel()));
        std::printf ("%s\n", out.getChildFile ("bench.md").loadFileAsString().toRawUTF8());
        scratch.deleteRecursively();
        return 0;
    }
    if (apartOnly)
    {
        for (int tracks : { 16, 64 })
            for (int b : { 64, 128, 512 })
            {
                audio (r, tracks, b, 4.0);
                audio (r, tracks, b, 4.0, false, true);
            }
        out.getChildFile ("bench.md").replaceWithText (markdown (r, "KalibreBench --apart, Build " + build + " (" + config + "), "
                                                                     + kf::system::cpuModel()));
        std::printf ("%s\n", out.getChildFile ("bench.md").loadFileAsString().toRawUTF8());
        scratch.deleteRecursively();
        return 0;
    }
    audio (r, 16, 64, seconds);
    audio (r, 64, 64, seconds);
    audio (r, 64, 512, seconds);
    audio (r, quick ? 64 : 256, 512, seconds);
    // The same tracks without automation and with it: what the automation and modulators cost.
    audio (r, quick ? 16 : 128, 128, seconds);
    audio (r, quick ? 16 : 128, 128, seconds, true);
    memoryAt["audio"] = peakMemoryMB();
    // The same, each synth in a helper of its own (0192): what playing apart costs.
    audio (r, 16, 64, seconds, false, true);
    audio (r, quick ? 16 : 64, 64, seconds, false, true);
    audio (r, quick ? 16 : 64, 512, seconds, false, true);
    audio (r, quick ? 16 : 128, 128, seconds, true, true);
    memoryAt["apart"] = peakMemoryMB();
    changesWhilePlaying (r, quick ? 32 : 128, quick ? 3 : 10);
    memoryAt["changes"] = peakMemoryMB();
    Project big;
    bigSong (r, quick ? 500 : 5000, quick ? 10 : 20, big);
    addBigClip (big, quick ? 10000 : 100000);
    memoryAt["song"] = peakMemoryMB();
    if (! big.tracks.empty()) window (r, big, quick ? 3 : 20);
    memoryAt["window"] = peakMemoryMB();
    if (! big.tracks.empty()) screen (r, big, quick ? 1.0 : 4.0);
    memoryAt["screen"] = peakMemoryMB();
    if (! big.tracks.empty()) uiTimes (r, big, quick ? 3 : 10);
    kf::json::Value mem = kf::json::Value::object();
    for (auto& [section, mb] : memoryAt) mem["after_" + section] = mb;
    r.add ("memory.peak", peakMemoryMB(), "MB", "the most memory the benchmark held at once (detail: the peak after each section)", mem);
    std::printf ("took %.1f s\n", msSince (started) / 1000.0);

    // bench.json: every number, with what it was measured on.
    kf::json::Value root = kf::json::Value::object();
    root["build"] = build.toStdString();
    root["config"] = config.toStdString();
    root["quick"] = quick;
    root["system"] = kf::system::operatingSystemName().toStdString();
    root["cpu"] = kf::system::cpuModel().toStdString();
    root["cores"] = kf::system::numCpus();
    root["when"] = kf::Time::now().toISO8601 (true).toStdString();
    kf::json::Value list = kf::json::Value::array();
    for (auto& m : r.all)
    {
        kf::json::Value o = kf::json::Value::object();
        o["name"] = m.name.toStdString();
        o["value"] = m.value;
        o["unit"] = m.unit.toStdString();
        o["better"] = m.better.toStdString();
        o["about"] = m.about.toStdString();
        if (! m.detail.is_null()) o["detail"] = m.detail;
        list.push_back (std::move (o));
    }
    root["measures"] = std::move (list);
    out.getChildFile ("bench.json").replaceWithText (kal::toJuce (kf::json::toString (root)));
    out.getChildFile ("bench.md").replaceWithText (markdown (r, "KalibreBench, Build " + build + " (" + config + "), "
                                                                + kal::toJuce (kf::system::operatingSystemName()) + ", " + kf::system::cpuModel()));
    std::printf ("wrote %s\n", out.getChildFile ("bench.json").getFullPathName().toRawUTF8());

    LookAndFeel::setDefaultLookAndFeel (nullptr);
    scratch.deleteRecursively();
    kf::folders::useInstead ({});
    return 0;
}
