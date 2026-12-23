// What the UAT of 23 December found (docs/uat/2026-12-23), each first as a test that failed.
#include "AgentTools.h"
#include "Arrange.h"
#include "Browser.h"
#include "AudioFormats.h"
#include "BuiltinInstruments.h"
#include "Check.h"
#include "Controller.h"
#include "Controls.h"
#include "DeviceInstance.h"
#include "Edit.h"
#include "Engine.h"
#include "Files.h"
#include "Folders.h"
#include "Gain.h"
#include "HardwareInsert.h"
#include "Held.h"
#include "KeptUi.h"
#include "Loudness.h"
#include "MadeDevice.h"
#include "MainHeld.h"
#include "Messages.h"
#include "Mixer.h"
#include "MorphProcessor.h"
#include "PluginManager.h"
#include "SampleEditor.h"
#include "Theme.h"
#include "TrackProcessors.h"
#include "TheLook.h"

#include <cmath>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <random>

using namespace kal;
using kf::File;
using kf::String;

namespace
{
void settle (int ms = 30) { kf::messages::runDispatchLoopUntil (ms); }

// A sound card that says how often it's asked how late it plays (each time, on the Mac, a
// slow question to the system), and is driven by hand.
struct Card final : public kf::audio::Device
{
    Card() : kf::audio::Device ("Card", "Test") {}
    std::vector<String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<String> getInputChannelNames() override { return {}; }
    std::vector<double> getAvailableSampleRates() override { return { 48000 }; }
    std::vector<int> getAvailableBufferSizes() override { return { 512 }; }
    int getDefaultBufferSize() override { return 512; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { opened = true; return {}; }
    void close() override { stop(); opened = false; }
    bool isOpen() override { return opened; }
    void start (kf::audio::DeviceCallback* c) override { if (c != nullptr) c->audioDeviceAboutToStart (this); callback = c; }
    void stop() override { if (auto* c = std::exchange (callback, nullptr)) c->audioDeviceStopped(); }
    bool isPlaying() override { return callback != nullptr; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return 48000; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { ++asked; return 480; }
    int getInputLatencyInSamples() override { return 0; }
    void drive (int blocks)
    {
        std::vector<float> l (512), r (512);
        float* outs[] { l.data(), r.data() };
        for (int i = 0; i < blocks && callback != nullptr; ++i) callback->audioDeviceIOCallback (nullptr, 0, outs, 2, 512);
    }
    bool opened = false;
    int asked = 0;
    kf::audio::DeviceCallback* callback = nullptr;
};

struct Cards final : public kf::audio::DeviceType
{
    explicit Cards (Card*& made) : DeviceType ("Test"), last (made) {}
    void scanForDevices() override {}
    std::vector<String> getDeviceNames (bool in) const override { return in ? std::vector<String> {} : std::vector<String> { "Card" }; }
    int getDefaultDeviceIndex (bool in) const override { return in ? -1 : 0; }
    int getIndexOfDevice (kf::audio::Device* d, bool in) const override { return d != nullptr && ! in ? 0 : -1; }
    bool hasSeparateInputsAndOutputs() const override { return false; }
    std::unique_ptr<kf::audio::Device> createDevice (const String& out, const String&) override
    {
        if (out.isEmpty()) return nullptr;
        auto c = std::make_unique<Card>();
        last = c.get();
        return c;
    }
    Card*& last;
};

struct Rig
{
    Rig() : engine (plugins), c (engine) { c.project = Project(); }
    void play (Card& card, int blocks) { for (int i = 0; i < blocks; ++i) engineBlock (card); }
    void engineBlock (Card&)
    {
        std::vector<float> l (512), r (512);
        float* outs[] { l.data(), r.data() };
        engine.audioDeviceIOCallback (nullptr, 0, outs, 2, 512);
    }
    PluginManager plugins;
    Engine engine;
    Controller c;
    testing::TheLook look;
};

File folder (const char* name)
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreUat23").getChildFile (name);
    f.deleteRecursively();
    f.createDirectory();
    return f;
}

// Noise, with a full-scale click every half a second (so it can't be made as loud as asked).
File noise (const File& in, int seed, float level, bool clicks = false, double seconds = 4.0)
{
    const auto f = in.getChildFile ("noise" + String (seed) + ".wav");
    std::mt19937 r ((unsigned) seed);
    kf::audio::Buffer<float> b (2, (int) (48000 * seconds));
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (c, i, clicks && i % 24000 < 24 ? 0.95f : ((float) (r() % 20001) / 10000.0f - 1.0f) * level);
    kf::audio::WriterOptions o;
    o.sampleRate = 48000;
    o.numChannels = 2;
    o.bitsPerSample = 32;
    if (auto w = kf::audio::Writer::wav (f, o)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    return f;
}

Id audioTrack (Project& p, const char* name, const File& f, double seconds = 4.0)
{
    const Id t = edit::addTrack (p, TrackKind::Track, name);
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.length = p.tempo.tickAt (seconds);
    c.audio.file = f.getFullPathName().toStdString();
    c.audio.sourceLength = seconds;
    edit::addClip (p, t, c);
    return t;
}

kf::audio::Buffer<float> read (const File& f)
{
    kf::audio::Buffer<float> b;
    if (auto r = kf::audio::Reader::open (f))
    {
        b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
    }
    return b;
}

PluginRef testDevice (const std::string& id) { PluginRef r; r.format = "Kalibre"; r.identifier = r.name = id; return r; }

template <typename V>
void every (kf::ui::View& v, const std::function<void (V&)>& f)
{
    if (auto* it = dynamic_cast<V*> (&v)) f (*it);
    const auto kids = v.children();
    for (auto* k : kids) every<V> (*k, f);
}
} // namespace

TEST ("UAT 23 December: in Touch, letting go of a control returns to the lane as it was; Latch goes on with the last value")
{
    for (const auto mode : { AutoMode::Touch, AutoMode::Latch })
    {
        Rig r;
        Card card;
        r.engine.audioDeviceAboutToStart (&card);
        auto& p = r.c.project;
        const Id t = edit::addTrack (p, TrackKind::Track, "Bass");
        p.track (t)->autoMode = mode;
        AutoTarget target;
        target.kind = AutoTarget::Kind::Volume;
        auto& lane = edit::laneFor (*p.track (t), target, 0.2);
        lane.id = p.newId();
        lane.points = { { 0, 0.2, 0, false }, { PPQ * 64, 0.2, 0, false } };
        r.c.refresh();
        r.c.play();
        r.play (card, 100);   // about a second
        CHECK (r.c.playhead() > 0);
        const Tick taken = r.c.playhead();
        r.c.writeAutomation (t, target, 0.9, 1);
        r.play (card, 50);
        r.c.writeAutomation (t, target, 0.9, 0);
        r.play (card, 50);
        r.c.writeAutomation (t, target, 0.9, 2);
        const Tick letGo = r.c.playhead();
        r.play (card, 100);
        r.c.stop();
        const auto& after = p.track (t)->automation.front();
        CHECK (std::abs (edit::valueAt (after, letGo, 0) - 0.9) < 0.01);
        CHECK (std::abs (edit::valueAt (after, taken / 2, 0) - 0.2) < 0.01);   // nor what came before the touch
        CHECK (std::abs (edit::valueAt (after, letGo + PPQ * 8, 0) - (mode == AutoMode::Touch ? 0.2 : 0.9)) < (mode == AutoMode::Touch ? 0.01 : 0.2));
        CHECK_EQ (r.c.history.undoLabel(), std::string ("Write Automation"));
        r.engine.audioDeviceStopped();
    }
}

TEST ("UAT 23 December: exporting every track plays only what each file needs, and each file's the same to the bit")
{
    const auto in = folder ("tracks");
    const auto one = noise (in, 1, 0.1f), two = noise (in, 2, 0.1f), three = noise (in, 3, 0.1f);
    Rig r;
    auto& p = r.c.project;
    const Id band = edit::addTrack (p, TrackKind::Folder, "Band");
    const Id a = audioTrack (p, "One", one), b = audioTrack (p, "Two", two), d = audioTrack (p, "Three", three);
    p.track (b)->parent = band;
    const Id room = edit::addTrack (p, TrackKind::Return, "Room");
    edit::addDevice (p, a, testDevice ("test-count:0"), DeviceRole::AudioFx);
    edit::addDevice (p, a, testDevice ("test-latency:300"), DeviceRole::AudioFx);
    edit::addDevice (p, b, testDevice ("test-count:1"), DeviceRole::AudioFx);
    const Id ducked = edit::addDevice (p, d, testDevice ("test-sidechain"), DeviceRole::AudioFx);
    p.device (ducked)->sidechainFrom = b;
    edit::addSend (p, a, room, -6.0);
    edit::addSend (p, d, room, -3.0);
    const Id four = audioTrack (p, "Four", three);
    edit::addDevice (p, four, testDevice ("test-count:2"), DeviceRole::AudioFx);
    edit::addSend (p, four, room, -3.0);
    p.track (four)->sends.back().preFader = true;   // still heard in the return, whatever's soloed
    r.c.refresh();
    settle();
    Engine::RenderOptions o;
    o.end = 2.0;
    o.tail = 0;
    o.bitDepth = 32;
    o.dither = false;
    // What each file should hold: as it was made before, everything played.
    auto& counts = blocksCounted();
    const auto out = folder ("tracks-out");
    for (auto& n : counts) n = 0;
    CHECK (r.c.exportAudio (out.getChildFile ("Song.wav"), o, true));
    const int first = counts[0], second = counts[1];
    std::printf ("    blocks played: One %d, Two %d\n", first, second);
    // Two seconds is about 190 blocks: each needed by its own file alone, but Four, always heard in the return.
    CHECK (first > 0 && first < 300);
    CHECK (second > 0 && second < 300);
    CHECK (counts[2] > 900);
    // The same samples as one render of the song with that track soloed and all of it wired.
    for (Id t : { a, b, d, four, room })
    {
        Project copy = p;
        for (auto& x : copy.tracks) x.solo = x.id == t;
        String error;
        const auto whole = out.getChildFile ("whole.wav");
        auto all = o;
        all.playEverything = true;
        CHECK (r.engine.render (copy, r.c.projectFolder(), whole, all, {}, error));
        const auto want = read (whole), got = read (out.getChildFile ("Song - " + String (p.track (t)->name) + ".wav"));
        CHECK (want.getNumSamples() > 90000);
        CHECK_EQ (want.getNumSamples(), got.getNumSamples());
        int differ = 0;
        for (int ch = 0; ch < 2 && want.getNumSamples() == got.getNumSamples(); ++ch)
            for (int i = 0; i < want.getNumSamples(); ++i) if (want.getSample (ch, i) != got.getSample (ch, i)) ++differ;
        CHECK_EQ (differ, 0);
        if (t != d) CHECK (want.getMagnitude (0, want.getNumSamples()) > 0.0001f);   // Three's device plays its sidechain, silent when it isn't heard
    }
}

TEST ("UAT 23 December: how late the sound card plays is asked as it starts, not on every block (on the Mac most of an idle Kalibre's work)")
{
    kf::folders::support().getChildFile ("Audio.xml").deleteFile();
    Card* card = nullptr;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    std::vector<std::unique_ptr<kf::audio::DeviceType>> kinds;
    kinds.push_back (std::make_unique<Cards> (card));
    engine.startAudioWith (std::move (kinds), false);
    c.refresh();
    settle (50);
    CHECK (card != nullptr && card->callback != nullptr);
    if (card == nullptr) return;
    card->asked = 0;
    card->drive (200);
    CHECK_EQ (card->asked, 0);
}

namespace
{
// How much of the window is asked to be drawn again.
struct Drawn : kf::ui::WindowSystem
{
    void redraw (kf::draw::Rect r) override { area += (double) r.w * (double) r.h; ++times; where.push_back (r); }
    double area = 0;
    int times = 0;
    std::vector<kf::draw::Rect> where;
};
}

TEST ("UAT 23 December: with nothing playing and nothing changing the window hardly draws, whichever tab's below")
{
    for (const auto tab : { ZoneTab::Mixer, ZoneTab::Devices, ZoneTab::Editor })
    {
        Rig r;
        auto& p = r.c.project;
        for (int i = 0; i < 6; ++i) edit::addTrack (p, TrackKind::Track, "Track " + std::to_string (i));
        const Id clip = edit::addMidiClip (p, p.tracks.front().id, 0, PPQ * 8);
        r.c.selectedClip = clip;
        r.c.zoneTab = tab;
        r.c.refresh();
        testing::MainHeld w (r.c);
        w->showLowerZone();
        Drawn drawn;
        w.window.setSystem (&drawn);
        settle (1500);   // its opening done
        drawn.area = 0;
        drawn.times = 0;
        drawn.where.clear();
        settle (1000);
        const double whole = w.getWidth() * (double) w.getHeight();
        std::printf ("    tab %d: %d redraws, %.2f windows' worth in a second\n", (int) tab, drawn.times, drawn.area / whole);
        CHECK (drawn.area < whole * 0.2);
        CHECK (drawn.times < 30);
        w.window.setSystem (nullptr);
    }
}

TEST ("UAT 23 December: a knob turned on one of Kalibre's own devices is one undo step, named after it, and comes back")
{
    Rig r;
    auto& p = r.c.project;
    const Id t = edit::addTrack (p, TrackKind::Track, "Bass");
    const Id dev = edit::addDevice (p, t, synthRef(), DeviceRole::Instrument);
    r.c.refresh();
    settle();
    const auto cutoff = [&]() -> kf::audio::Parameter*
    {
        for (auto* x : r.engine.deviceInstance (dev)->getParameters()) if (x->getName (32) == "Cutoff") return x;
        return nullptr;
    };
    CHECK (cutoff() != nullptr);
    if (cutoff() == nullptr) return;
    const float was = cutoff()->getValue();
    const auto turn = [&] (float to)
    {
        cutoff()->beginChangeGesture();
        for (int i = 1; i <= 5; ++i) { cutoff()->setValueNotifyingHost (was + (to - was) * (float) i / 5.0f); settle (5); }
        cutoff()->endChangeGesture();
        settle();
    };
    const auto steps = r.c.history.size();
    r.c.dirty = false;
    turn (0.3f);
    CHECK (r.c.dirty);
    CHECK_EQ (r.c.history.size(), steps + 1);
    CHECK_EQ (r.c.history.undoLabel(), std::string ("Cutoff"));
    settle (450);   // a wheel's notches, close together, are one step; a second drag is its own
    turn (0.6f);
    CHECK_EQ (r.c.history.size(), steps + 2);
    r.c.undo();
    settle();
    CHECK (std::abs (cutoff()->getValue() - 0.3f) < 0.01f);
    r.c.undo();
    settle();
    CHECK (std::abs (cutoff()->getValue() - was) < 0.01f);
    r.c.redo();
    settle();
    CHECK (std::abs (cutoff()->getValue() - 0.3f) < 0.01f);
    // Picked up and put down where it was: nothing to undo.
    const auto now = r.c.history.size();
    cutoff()->beginChangeGesture();
    cutoff()->endChangeGesture();
    settle();
    CHECK_EQ (r.c.history.size(), now);
    // Something undone in the meantime doesn't take the knob with it.
    r.c.apply ("Rename", [&] (Project& q) { q.track (t)->name = "Low"; });
    r.c.undo();
    settle();
    CHECK (std::abs (cutoff()->getValue() - 0.3f) < 0.01f);
}

TEST ("UAT 23 December: at the lower zone's usual height a strip with sends keeps its fader, and nothing's over anything")
{
    kf::ui::setMotionOn (false);
    Rig r;
    auto& p = r.c.project;
    std::vector<Id> returns, tracks;
    for (int i = 0; i < 6; ++i) tracks.push_back (edit::addTrack (p, TrackKind::Track, "Track " + std::to_string (i)));
    for (int i = 0; i < 5; ++i) returns.push_back (edit::addTrack (p, TrackKind::Return, "Return " + std::to_string (i)));
    for (int i = 0; i < 6; ++i) for (int s = 0; s < i; ++s) edit::addSend (p, tracks[(size_t) i], returns[(size_t) s], -6.0 * s);
    r.c.refresh();
    testing::Held<Mixer> mixer (r.c);
    for (const float size : { 1.0f, 1.25f })
        for (const int height : { 262, 300, 420, 620 })
        {
            theme::setScale (size);
            mixer.setSize (1200, (int) ((float) height * size));
            settle();
            testing::keptUi::show ("mixer-sends-" + String (height) + (size > 1 ? "-big" : ""), mixer.snapshot (2.0f));
            for (int i = 0; i < 6; ++i)
            {
                std::vector<kf::ui::View*> parts;
                kf::ui::Slider* fader = nullptr;
                int sends = 0;
                every<kf::ui::View> (*mixer, [&] (kf::ui::View& v)
                {
                    if (v.parent() == nullptr || mixer->stripIdOf (*v.parent()) != tracks[(size_t) i] || ! v.isVisible() || v.bounds().empty()) return;
                    if (auto* s = dynamic_cast<kf::ui::Slider*> (&v))
                    {
                        if (s->title() == "Volume") fader = s;
                        if (s->title().startsWith ("Send to")) ++sends;
                    }
                    if (dynamic_cast<kf::ui::Slider*> (&v) || dynamic_cast<kf::ui::Button*> (&v)) parts.push_back (&v);
                });
                CHECK (fader != nullptr);
                if (fader == nullptr) continue;
                CHECK_EQ (sends, i);
                CHECK (fader->bounds().h >= (float) theme::px (16 + 40));
                for (auto* a : parts)
                {
                    CHECK (a->bounds().bottom() <= (float) a->parent()->getHeight());
                    CHECK (a->bounds().w >= 14 && a->bounds().h >= 14);
                    for (auto* b : parts)
                        if (a < b && a->bounds().intersects (b->bounds()))
                        {
                            std::printf ("    %d high, %d sends: %s over %s\n", height, i, a->title().toRawUTF8(), b->title().toRawUTF8());
                            CHECK (false);
                        }
                }
            }
        }
    theme::setScale (1.0f);
    kf::ui::setMotionOn (true);
}

TEST ("UAT 23 December: Export Several at Once makes the mix at -14 LUFS a file of its own, the plain WAV left as it is, and says how loud it could be made")
{
    const auto in = folder ("batch"), out = folder ("batch-out");
    Rig r;
    audioTrack (r.c.project, "Quiet", noise (in, 5, 0.01f, true));
    r.c.refresh();
    settle();
    Controller::Batch b;
    b.mixWav = true;
    b.mixMp3 = false;
    b.ringOut = false;
    b.loudness = -14.0;
    CHECK (r.c.exportBatch (out, b));
    const auto plain = out.getChildFile ("Mix.wav"), loud = out.getChildFile ("Mix (-14 LUFS).wav");
    CHECK (plain.existsAsFile());
    CHECK (loud.existsAsFile());
    const auto x = read (plain), y = read (loud);
    CHECK (std::abs (x.getMagnitude (0, x.getNumSamples()) - 0.95f) < 0.01f);   // as it was
    std::printf ("    %s\n", r.c.message.toRawUTF8());
    CHECK (r.c.message.contains ("LUFS"));       // held back: it says so, and where it got to
    CHECK (r.c.message.contains ("peaks"));
    // Asked for by itself, it's made by itself.
    const auto alone = folder ("batch-alone");
    b.mixWav = false;
    CHECK (r.c.exportBatch (alone, b));
    CHECK (alone.getChildFile ("Mix (-14 LUFS).wav").existsAsFile());
    CHECK (! alone.getChildFile ("Mix.wav").existsAsFile());
    (void) y;
}

TEST ("UAT 23 December: a new song, or one opened, starts at bar 1 and the first track, wherever the last was scrolled to")
{
    Rig r;
    for (int i = 0; i < 40; ++i) edit::addTrack (r.c.project, TrackKind::Track, "Track");
    r.c.refresh();
    testing::Held<Arrange> arrange (r.c);
    arrange.setSize (1000, 500);
    arrange->timeline.startTick = PPQ * 100;
    arrange->scrollDownTo (300);
    CHECK (arrange->scrolledDown() > 0);
    r.c.apply ("Rename", [] (Project& p) { p.tracks.front().name = "A"; });
    settle();
    CHECK_EQ (arrange->timeline.startTick, (double) PPQ * 100);   // an edit leaves it
    r.c.newProject();
    settle();
    CHECK_EQ (arrange->timeline.startTick, 0.0);
    CHECK_EQ (arrange->scrolledDown(), 0);
}

namespace
{
void feed (Fader& f, float level, int blocks)
{
    kf::midi::Buffer m;
    for (int k = 0; k < blocks; ++k)
    {
        kf::audio::Buffer<float> b (2, 512);
        for (int i = 0; i < 512; ++i) { const auto v = level * (float) std::sin (0.05 * (k * 512 + i)); b.setSample (0, i, v); b.setSample (1, i, v); }
        f.processBlock (b, m);
    }
}
}

TEST ("UAT 23 December: the loudness numbers are the song's: not started again by adding a track, nor fed by an export, and gone with a new song")
{
    Rig r;
    edit::addTrack (r.c.project, TrackKind::Track, "One");
    r.c.refresh();
    auto* f = r.engine.fader (r.c.project.master.id);
    CHECK (f != nullptr);
    if (f == nullptr) return;
    f->prepareToPlay (48000, 512);
    feed (*f, 0.25f, 400);
    const double before = f->loudnessMeter.integrated();
    CHECK (before > -30 && before < -5);
    // Made ready again at the same rate, as when a track's added.
    f->prepareToPlay (48000, 512);
    CHECK_EQ (f->loudnessMeter.integrated(), before);
    // An export, much louder.
    f->setNonRealtime (true);
    feed (*f, 2.0f, 400);
    f->setNonRealtime (false);
    CHECK_EQ (f->loudnessMeter.integrated(), before);
    // The panel shows the meter's own true peak, not the highest it ever saw.
    testing::Held<LoudnessPanel> panel (r.c);
    panel.setSize (220, 300);
    feed (*f, 1.4f, 50);
    panel->tick();
    CHECK (panel->truePeakShown() > 0.0);
    f->resetLoudness = true;
    feed (*f, 0.1f, 50);
    panel->tick();
    CHECK_EQ (panel->truePeakShown(), f->loudnessMeter.truePeakDb());
    CHECK (panel->truePeakShown() < -10.0);
    // Another rate: started again, as it must be.
    f->prepareToPlay (96000, 512);
    CHECK (f->loudnessMeter.integrated() <= -99.0);
    f->prepareToPlay (48000, 512);
    feed (*f, 0.25f, 400);
    r.c.newProject();
    settle();
    f = r.engine.fader (r.c.project.master.id);
    CHECK (f != nullptr);
    if (f == nullptr) return;
    feed (*f, 0.0f, 1);   // the next block played
    CHECK (f->loudnessMeter.integrated() <= -99.0);
    // Not played yet, it has no reading to lose: an export's is shown, each export's its own, until it plays.
    for (const float level : { 0.5f, 0.1f })
    {
        f->prepareToPlay (48000, 512);
        f->setNonRealtime (true);
        feed (*f, level, 400);
        f->setNonRealtime (false);
        CHECK (std::abs (f->loudnessMeter.integrated() - (before + 20.0 * std::log10 (level / 0.25))) < 0.5);
    }
    feed (*f, 0.0f, 1);
    CHECK (f->loudnessMeter.integrated() <= -99.0);
}

TEST ("UAT 23 December: scrolled sideways over a fader or a knob, a view that scrolls sideways scrolls and the control stays; up and down still turns it")
{
    struct Row : kf::ui::View
    {
        Row() { add (across); across.setScrollBarsShown (false, true); across.setViewedComponent (&strip); strip.add (fader); strip.setSize (2000, 200); fader.setBounds (20, 20, 40, 150); fader.setRange (0.0, 1.0, 0.0); fader.setValue (0.5); }
        void resized() override { across.setBounds (0, 0, getWidth(), getHeight()); }
        kf::ui::View strip;
        kf::ui::Viewport across;
        kf::ui::Slider fader { kf::ui::Slider::Style::linearVertical, kf::ui::Slider::TextBox::none };
    };
    testing::Held<Row> row;
    row.setSize (400, 220);
    double now = 1.0;
    const auto wheel = [&] (float x, float y) { now += 0.02; row.window.wheel ({ 40, 90 }, { x, y, false, true, false }, {}, now); };
    for (int i = 0; i < 6; ++i) wheel (-0.1f, i % 2 ? -0.12f : 0.02f);   // a hand's sideways swipe is never quite level
    CHECK_EQ (row->fader.getValue(), 0.5);
    CHECK (row->across.getViewPositionX() > 0);
    // Later, up and down is the fader's (back under the pointer).
    row->across.setViewPosition (0, 0);
    now += 2.0;
    wheel (0.0f, 0.2f);
    CHECK (row->fader.getValue() != 0.5);
    // Nowhere to go sideways: a sideways wheel turns it, as ever.
    row->strip.setSize (380, 200);
    row->fader.setValue (0.5);
    now += 2.0;
    wheel (-0.2f, 0.0f);
    CHECK (row->fader.getValue() != 0.5);
}

// ---- The report's small things ----

TEST ("UAT 23 December, small things: a search that finds nothing says so, and an empty Presets tab says why")
{
    Rig r;
    edit::addTrack (r.c.project, TrackKind::Track, "One");
    r.c.refresh();
    testing::Held<Browser> browser (r.c);
    browser.setSize (320, 600);
    for (auto tab : { Browser::Tab::Plugins, Browser::Tab::Files })
    {
        browser->showTab (tab);
        browser->look ("zzqx");
        CHECK (browser->nothingSaid (tab).contains ("zzqx"));
    }
    browser->look ({});
    browser->showTab (Browser::Tab::Presets);
    CHECK (browser->nothingSaid (Browser::Tab::Presets).contains ("Save"));
}

TEST ("UAT 23 December, small things: the browser's buttons have room for their names, however narrow it is")
{
    Rig r;
    edit::addTrack (r.c.project, TrackKind::Track, "One");
    r.c.refresh();
    testing::Held<Browser> browser (r.c);
    for (int width : { 240, 270, 320 })
    {
        browser.setSize (width, 600);
        for (auto tab : { Browser::Tab::Plugins, Browser::Tab::Patches, Browser::Tab::Files })
        {
            browser->showTab (tab);
            settle();
            testing::keptUi::show ("browser-names-" + String (width) + "-" + String ((int) tab), browser.snapshot (2.0f));
            every<theme::HouseButton> (*browser, [&] (theme::HouseButton& b)
            {
                for (kf::ui::View* v = &b; v != nullptr; v = v->parent()) if (! v->isVisible()) return;
                if (b.getButtonText().isEmpty() || b.getWidth() <= 0) return;
                // As it's drawn: its words, squeezed a little at most.
                const auto font = theme::font (b.getHeight() < theme::px (24) ? theme::smallPoints : theme::bodyPoints);
                const auto wants = (float) kf::draw::textWidthInt (b.getButtonText(), font) * 0.75f;
                if (wants > (float) b.getWidth() - 4) std::printf ("    %d wide: %s wants %.0f, has %d\n", width, b.getButtonText().toRawUTF8(), wants, b.getWidth() - 4);
                CHECK (wants <= (float) b.getWidth() - 4);
            });
        }
    }
}

TEST ("UAT 23 December, small things: the Clip Launcher's rows can be read at the rack's usual height")
{
    Rig r;
    const Id t = r.c.addTrack (TrackKind::Launcher, "Launcher");
    r.c.refresh();
    settle();
    auto* inst = r.engine.deviceInstance (r.c.project.track (t)->devices.front().id);
    CHECK (inst != nullptr);
    if (inst == nullptr) return;
    auto ed = testing::heldWindow (*inst);
    ed->setSize (850, 190);
    testing::keptUi::show ("launcher-short", ed->snapshot (2.0f));
    auto* surface = (*ed)->children().empty() ? ed->get() : (*ed)->children().front();
    // A row's height, by where a click on a row's letter starts and stops choosing another row: from
    // the picture, the tallest box in the rows' own colour under the first column.
    const auto pic = ed->snapshot (1.0f);
    const int x = 34 + 8 + 20;
    int tallest = 0, run = 0;
    const auto lane = theme::lane.getARGB();
    for (int y = 0; y < pic.getHeight(); ++y)
    {
        run = pic.pixel (x, y) == lane ? run + 1 : 0;
        tallest = std::max (tallest, run);
    }
    std::printf ("    a row's box is %d high\n", tallest);
    CHECK (tallest >= 15);
    (void) surface;
}

TEST ("UAT 23 December, small things: the sample editor shows a Reversed clip backwards, and a range dragged there is the sound under it")
{
    const auto in = folder ("reversed");
    const auto f = in.getChildFile ("swell.wav");
    {
        kf::audio::Buffer<float> b (1, 48000);
        for (int i = 0; i < 48000; ++i) b.setSample (0, i, (float) std::sin (i * 0.2) * (float) i / 48000.0f);   // quiet, then loud
        kf::audio::WriterOptions o;
        o.sampleRate = 48000; o.numChannels = 1; o.bitsPerSample = 32;
        if (auto w = kf::audio::Writer::wav (f, o)) w->write (b.getArrayOfReadPointers(), 1, b.getNumSamples());
    }
    Rig r;
    const Id t = audioTrack (r.c.project, "Swell", f);
    const Id clip = r.c.project.track (t)->clips()[0].id;
    r.c.selectedClip = clip;
    r.c.refresh();
    testing::Held<SampleEditor> editor (r.c);
    editor.setSize (800, 240);
    const auto ink = [&] (int from, int to)
    {
        const auto pic = editor.snapshot (1.0f);
        int n = 0;
        // Nothing within two steps of the ground: its shading is the ground's own colour, which Linux' drawing
        // can round to one beside it (Build 949).
        const auto ground = theme::lane.getARGB();
        const auto apart = [&] (std::uint32_t p) { int most = 0; for (int s : { 0, 8, 16 }) most = std::max (most, std::abs ((int) ((p >> s) & 255) - (int) ((ground >> s) & 255))); return most; };
        for (int y = 45; y < 200; ++y) for (int x = from; x < to; ++x) if (apart (pic.pixel (x, y)) > 2) ++n;
        std::printf ("    %d to %d across: %d of the waveform\n", from, to, n);
        return n;
    };
    editor->load();
    CHECK (ink (600, 780) > 2 * ink (20, 200));
    r.c.apply ("Reverse", [clip] (Project& p) { edit::reverseClip (p, clip); });
    settle();
    editor->load();
    testing::keptUi::show ("sample-editor-reversed", editor.snapshot (2.0f));
    CHECK (r.c.project.clip (clip) != nullptr && r.c.project.clip (clip)->audio.reversed);
    CHECK (ink (20, 200) > 2 * ink (600, 780));
    // Dragged over its left quarter: the file's last quarter.
    editor.window.mouseDown ({ 8, 100 }, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), 1.0);
    editor.window.mouseDrag ({ 204, 100 }, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), 1.1);
    editor.window.mouseUp ({ 204, 100 }, {}, 1.2);
    CHECK (editor->chosen().first > 35000);
    CHECK (editor->chosen().second > 47000);
}

TEST ("UAT 23 December, small things: an AI agent's list has each of Kalibre's own devices once")
{
    Rig r;
    // Its own are in the list of plug-ins found, too, once there's been a scan.
    for (const char* n : { "Kalibre Synth", "Kalibre Sampler" })
    {
        kf::plugins::Description d;
        d.name = n;
        d.pluginFormatName = d.manufacturerName = "Kalibre";
        d.fileOrIdentifier = String (n).toLowerCase();
        d.isInstrument = true;
        r.engine.plugins().known().addType (d);
    }
    auto server = makeAgentServer (r.c);
    const auto answer = nlohmann::json::parse (server->handle (nlohmann::json { { "jsonrpc", "2.0" }, { "id", 1 }, { "method", "tools/call" },
        { "params", { { "name", "list_plugins" }, { "arguments", { { "search", "Kalibre" } } } } } }.dump()));
    const auto list = nlohmann::json::parse (answer["result"]["content"][0]["text"].get<std::string>());
    std::map<std::string, int> times;
    for (auto& d : list) ++times[d["name"].get<std::string>()];
    CHECK (times["Kalibre Synth"] == 1 && times["Kalibre Sampler"] == 1 && times["Kalibre Drums"] == 1);
    for (auto& [name, n] : times) if (n > 1) { std::printf ("    %s: %d times\n", name.c_str(), n); CHECK_EQ (n, 1); }
}

TEST ("UAT 23 December, small things: numbers: never minus nothing, and the Hardware Insert's gain and its outputs' names can be read")
{
    kf::audio::ParameterFloat tune ("tune", 1, "Tune", kf::audio::Range<float> (-24.0f, 24.0f, 0.01f), 0.0f);
    CHECK_EQ (tune.getText (tune.convertTo0to1 (-0.001f), 0), String ("0.00"));
    CHECK_EQ (tune.getText (tune.convertTo0to1 (-0.5f), 0), String ("-0.50"));
    Rig r;
    const Id t = edit::addTrack (r.c.project, TrackKind::Track, "Outboard");
    const Id dev = edit::addDevice (r.c.project, t, hardwareInsertRef(), DeviceRole::AudioFx);
    r.c.refresh();
    auto* inst = r.engine.deviceInstance (dev);
    CHECK (inst != nullptr);
    if (inst == nullptr) return;
    auto ed = testing::heldWindow (*inst);
    settle();
    testing::keptUi::show ("hardware-insert", ed->snapshot (2.0f));
    int names = 0;
    every<theme::HouseButton> (**ed, [&] (theme::HouseButton& b)
    {
        ++names;
        CHECK ((float) kf::draw::textWidthInt (b.getButtonText(), theme::font (theme::bodyPoints)) <= (float) b.getWidth() - 4);
    });
    CHECK_EQ (names, 3);
    every<kf::ui::Slider> (**ed, [&] (kf::ui::Slider& s) { CHECK_EQ (s.getTextFromValue (0.0).upToFirstOccurrenceOf (" ", false, false), String ("0.0")); });
}

TEST ("UAT 23 December, small things: a factory preset stays ticked only while the knobs are as it set them")
{
    KalibreSynth synth;
    CHECK_EQ (synth.getCurrentProgram(), 0);
    synth.setCurrentProgram (3);
    CHECK_EQ (synth.getCurrentProgram(), 3);
    auto* cutoff = synth.getParameters()[(int) KalibreSynth::Cutoff];
    const float was = cutoff->getValue();
    cutoff->setValueNotifyingHost (0.9f);
    CHECK_EQ (synth.getCurrentProgram(), -1);
    cutoff->setValueNotifyingHost (was);
    CHECK_EQ (synth.getCurrentProgram(), 3);
}

TEST ("UAT 23 December, small things: a menu asked for at the foot of the screen goes up, to show whole")
{
    CHECK_EQ (uikf::menuTopFor (900, 400, 0, 1000), 900.0);    // room below
    CHECK_EQ (uikf::menuTopFor (60, 400, 0, 1000), 400.0);     // none: up as far as it needs
    CHECK_EQ (uikf::menuTopFor (60, 5000, 0, 1000), 1000.0);   // taller than the screen: its top at the screen's
    CHECK_EQ (uikf::menuTopFor (-500, 400, -900, 100), -500.0);
}

TEST ("UAT 23 December, small things: two of the song's articulation maps with one name are told apart by their keys")
{
    Project p;
    ArticulationMap a { 1, "Violins I (SINE)", { { "Sustain", 96 } }, {} }, b { 2, "Violins I (SINE)", { { "Sustain", 52 } }, {} }, other { 3, "Cellos", { { "Sustain", 24 } }, {} };
    p.articulationMaps = { a, b, other };
    CHECK (p.mapShownAs (a) != p.mapShownAs (b));
    CHECK (String (p.mapShownAs (a)).startsWith ("Violins I (SINE)"));
    CHECK_EQ (p.mapShownAs (other), std::string ("Cellos"));
    p.articulationMaps = { a, other };
    CHECK_EQ (p.mapShownAs (a), a.name);
}

TEST ("UAT 23 December, small things: Send To sends every chosen track there; MIDI and Final Cut XML are named after the song; Open twice asks once")
{
    Rig r;
    auto& p = r.c.project;
    std::vector<Id> tracks;
    for (int i = 0; i < 3; ++i) tracks.push_back (edit::addTrack (p, TrackKind::Track, "Track " + std::to_string (i)));
    const Id verb = edit::addTrack (p, TrackKind::Return, "Verb");
    r.c.refresh();
    r.c.focusTrack = tracks[0];
    r.c.selectedTracks = { tracks[0], tracks[1] };
    const auto steps = r.c.history.size();
    r.c.sendTo (tracks[0], verb);
    CHECK_EQ (r.c.project.track (tracks[0])->sends.size(), (size_t) 1);
    CHECK_EQ (r.c.project.track (tracks[1])->sends.size(), (size_t) 1);
    CHECK_EQ (r.c.project.track (tracks[2])->sends.size(), (size_t) 0);
    CHECK_EQ (r.c.history.size(), steps + 1);
    r.c.sendTo (tracks[2], verb);   // not one of those chosen: itself alone
    CHECK_EQ (r.c.project.track (tracks[2])->sends.size(), (size_t) 1);
    CHECK_EQ (r.c.project.track (tracks[1])->sends.size(), (size_t) 1);

    r.c.file = folder ("named").getChildFile ("My Song.kalibre");
    r.c.file.replaceWithText ("{}");
    testing::MainHeld main (r.c);
    main->exportMidi();
    CHECK (uikf::heldFilePanel() != nullptr);
    if (auto* panel = uikf::heldFilePanel()) CHECK_EQ (panel->start.getFileName(), String ("My Song.mid"));
    uikf::answerHeldFilePanel ({});
    main->exportFinalCut();
    if (auto* panel = uikf::heldFilePanel()) CHECK_EQ (panel->start.getFileName(), String ("My Song.xml"));
    uikf::answerHeldFilePanel ({});
    settle();
    r.c.dirty = false;
    main->openFile();
    CHECK (uikf::heldFilePanel() != nullptr);
    r.c.dirty = true;   // would ask whether to save first
    main->openFile();
    settle();
    CHECK (uikf::askedOnScreen() == nullptr);
    CHECK (uikf::heldFilePanel() != nullptr);
    uikf::answerHeldFilePanel ({});
    settle();
}

TEST ("UAT 23 December, small things: a track Kalibre froze itself is unfrozen, when chosen, without a step in Undo")
{
    const auto in = folder ("unfreeze");
    Rig r;
    const Id a = audioTrack (r.c.project, "Busy", noise (in, 9, 0.1f)), b = edit::addTrack (r.c.project, TrackKind::Track, "Other");
    r.c.file = in.getChildFile ("Song.kalibre");
    r.c.refresh();
    r.c.focusOn (b);
    r.c.apply ("Rename", [&] (Project& p) { p.track (b)->name = "Another"; });
    r.c.freezeItself (a);
    CHECK (r.c.project.track (a)->frozen);
    r.c.focusOn (a);
    CHECK (! r.c.project.track (a)->frozen);
    CHECK_EQ (String (r.c.history.undoLabel()), String ("Rename"));
    r.c.undo();
    CHECK (! r.c.project.track (a)->frozen);
    CHECK_EQ (r.c.project.track (b)->name, std::string ("Other"));
}

TEST ("UAT 23 December, small things: a strip scrolled into sight shows how loud it is, not how loud it was")
{
    Rig r;
    std::vector<Id> tracks;
    for (int i = 0; i < 30; ++i) tracks.push_back (edit::addTrack (r.c.project, TrackKind::Track, "Track"));
    r.c.refresh();
    testing::Held<Mixer> mixer (r.c);
    mixer.setSize (700, 420);
    settle (200);
    auto* port = testing::findIn<theme::Viewport> (*mixer);
    CHECK (port != nullptr);
    if (port == nullptr) return;
    port->setViewPosition (100000, 0);
    settle (200);
    const auto quiet = mixer.snapshot (1.0f);
    port->setViewPosition (0, 0);
    settle (200);
    if (auto* f = r.engine.fader (tracks.back())) { feed (*f, 0.9f, 4); feed (*f, 0.0f, 400); }   // played, then stopped, while out of sight
    port->setViewPosition (100000, 0);
    settle (120);
    const auto now = mixer.snapshot (1.0f);
    int other = 0;
    for (int y = 0; y < now.getHeight(); ++y) for (int x = 0; x < now.getWidth(); ++x) if (now.pixel (x, y) != quiet.pixel (x, y)) { if (++other <= 3) std::printf ("    differs at %d, %d: %08x, was %08x\n", x, y, now.pixel (x, y), quiet.pixel (x, y)); }
    CHECK_EQ (other, 0);
}

TEST ("UAT 23 December, small things: a new song, or one opened, starts with the playhead at its start")
{
    Rig r;
    const auto saved = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreUat23").getChildFile ("Playhead.kalibre");
    saved.getParentDirectory().createDirectory();
    CHECK (r.c.saveAs (saved));
    r.engine.locate (3.5);
    CHECK (r.engine.position() > 3.0);
    r.c.newProject();
    CHECK_EQ (r.engine.position(), 0.0);
    r.engine.locate (3.5);
    CHECK (r.c.open (saved));
    CHECK_EQ (r.engine.position(), 0.0);
}
