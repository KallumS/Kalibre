// Tracks played ahead of the block (decision 0204): the same song, played live block by
// block with it on and with it off, is the same to the last bit, whatever's asked of it
// meanwhile; and exports have nothing to do with it.
#include "AheadTrack.h"
#include "AudioFormats.h"
#include "Base64.h"
#include "BuiltinInstruments.h"
#include "Check.h"
#include "Edit.h"
#include "Engine.h"
#include "Files.h"
#include "Messages.h"
#include "PluginManager.h"
#include "TrackProcessors.h"

#include <functional>
#include <map>
#include <random>

using namespace kal;
using kf::File;
using kf::String;

namespace
{
constexpr double rate = 48000;

struct Card final : public kf::audio::Device
{
    explicit Card (int n) : kf::audio::Device ("Test", "Test"), block (n) {}
    int block;
    std::vector<String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<String> getInputChannelNames() override { return {}; }
    std::vector<double> getAvailableSampleRates() override { return { rate }; }
    std::vector<int> getAvailableBufferSizes() override { return { block }; }
    int getDefaultBufferSize() override { return block; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return block; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};

struct Allowed
{
    explicit Allowed (bool on) : was (AheadTrack::allowed.exchange (on)) {}
    ~Allowed() { AheadTrack::allowed = was; }
    bool was;
};

File folder()
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("ahead");
    f.createDirectory();
    return f;
}

// Noise: every sample different, so one out of place shows.
File noise (int seed)
{
    const auto f = folder().getChildFile ("noise" + String (seed) + ".wav");
    f.deleteFile();
    std::mt19937 r ((unsigned) seed);
    kf::audio::Buffer<float> b (2, (int) rate * 4);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, ((float) (r() % 20001) / 10000.0f - 1.0f) * 0.1f);
    kf::audio::WriterOptions o;
    o.sampleRate = rate;
    o.numChannels = 2;
    o.bitsPerSample = 32;
    if (auto w = kf::audio::Writer::wav (f, o)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    return f;
}

PluginRef device (const std::string& id) { PluginRef r; r.format = "Kalibre"; r.identifier = id; r.name = id; return r; }

void draw (Track& t, AutoTarget target, double from, double to)
{
    auto& lane = edit::laneFor (t, target, from);
    lane.points = { { 0, from, 0.0, false }, { PPQ * 3, to, 0.0, false }, { PPQ * 5, from, 0.0, false } };
}

struct Song
{
    Project p;
    std::vector<Id> tracks;
    Id keys = 0, ret = 0;
};

// Noise on several tracks through late and plain devices, a folder, a return with sends of
// different levels, an instrument with notes, lanes on faders, pans, sends and a plug-in's knob.
Song song (bool instrument = true)
{
    Song s;
    auto& p = s.p;
    const Id band = edit::addTrack (p, TrackKind::Folder, "Band");
    s.ret = edit::addTrack (p, TrackKind::Return, "Room");
    edit::addDevice (p, s.ret, device ("test-latency:96"), DeviceRole::AudioFx);
    for (int i = 0; i < 4; ++i)
    {
        const Id t = edit::addTrack (p, TrackKind::Track, "Track " + std::to_string (i), 0, i < 2 ? band : 0);
        s.tracks.push_back (t);
        Clip c;
        c.kind = Clip::Kind::Audio;
        c.start = (Tick) i * PPQ / 7;
        c.length = PPQ * 6;
        c.audio.file = noise (i).getFullPathName().toStdString();
        c.audio.sourceLength = 4.0;
        edit::addClip (p, t, c);
        edit::addDevice (p, t, device ("test-latency:" + std::to_string (300 * i)), DeviceRole::AudioFx);
        const Id knob = edit::addDevice (p, t, device ("test-param-gain"), DeviceRole::AudioFx);
        edit::addSend (p, t, s.ret, -6.0 - i);
        auto& track = *p.track (t);
        track.pan = (float) (i - 2) / 3.0f;
        AutoTarget target;
        target.kind = AutoTarget::Kind::DeviceParam;
        target.device = knob;
        target.param = 0;
        if (i != 3) draw (track, target, 0.2, 0.9);
        target = {};
        target.kind = i == 0 ? AutoTarget::Kind::Volume : i == 1 ? AutoTarget::Kind::Pan : AutoTarget::Kind::SendLevel;
        if (i == 2) target.send = s.ret;
        if (i < 3) draw (track, target, 0.3, 0.7);
        // One with a modulator on its knob, which steps once a block.
        if (i == 3)
        {
            Modulator m;
            m.id = p.newId();
            m.syncBeats = 0.5;
            ModTarget to;
            to.device = knob;
            to.param = 0;
            to.amount = 0.4;
            m.targets.push_back (to);
            track.modulators.push_back (m);
        }
    }
    // One plug-in hears another track, so it and what's after it stay with the block.
    const Id hears = edit::addDevice (p, s.tracks[2], device ("test-sidechain"), DeviceRole::AudioFx);
    p.device (hears)->sidechainFrom = s.tracks[0];
    edit::addDevice (p, s.tracks[2], device ("test-gain:-2"), DeviceRole::AudioFx);
    if (instrument)
    {
        s.keys = edit::addTrack (p, TrackKind::Track, "Keys");
        PluginRef synth;
        synth.format = "Kalibre";
        synth.identifier = "synth";
        synth.name = "Synth";
        const Id player = edit::addDevice (p, s.keys, synth, DeviceRole::Instrument);
        // Its filter's envelope done before the note is: left ringing, the synth lets it run to
        // the buffer's end, so its next note differs with the buffer's size, ahead or not.
        KalibreSynth set;
        auto& release = set.parameter (KalibreSynth::FR);
        release.setValueNotifyingHost (release.convertTo0to1 (0.001f));
        const auto state = set.getState();
        p.device (player)->state = kf::base64::blockToText (state.data(), state.size());
        edit::addDevice (p, s.keys, device ("test-latency:211"), DeviceRole::AudioFx);
        const Id clip = edit::addMidiClip (p, s.keys, 0, PPQ * 8);
        for (int i = 0; i < 16; ++i) { Note n; n.start = (Tick) i * PPQ / 2; n.length = PPQ / 3; n.pitch = 48 + i * 2; edit::addNote (p, clip, n); }
    }
    p.tempo.setTempoAt (PPQ * 2, 131);
    p.tempo.setTempoAt (PPQ * 4, 97, true);
    return s;
}

struct Asked { int at; std::function<void (Engine&, Project&)> what; };

struct Played
{
    kf::audio::Buffer<float> sound;
    int tracks = 0, fromRing = 0, waits = 0;
};

// Played live, `blocks` of `n` samples, with what's asked of it before the blocks it's asked at.
Played play (Project p, bool ahead, int n, int blocks, std::vector<Asked> asked = {}, Id liveTrack = 0)
{
    const Allowed allowed (ahead);
    Played r;
    r.sound.setSize (2, blocks * n);
    r.sound.clear();
    PluginManager plugins;
    Engine engine (plugins);
    engine.setParallel (true);
    Card card (n);
    engine.audioDeviceAboutToStart (&card);
    kf::messages::runDispatchLoopUntil (50);
    for (int tries = 0; tries < 100; ++tries)
    {
        engine.sync (p, liveTrack, folder());
        bool waiting = false;
        for (auto& t : p.tracks)
            if (auto* src = engine.source (t.id))
                if (auto* d = src->data.latest())
                    for (auto& a : d->regionAudio) waiting = waiting || a == nullptr;
        if (! waiting) break;
        kf::messages::runDispatchLoopUntil (20);
    }
    engine.play();
    for (int b = 0; b < blocks; ++b)
    {
        for (auto& a : asked) if (a.at == b) a.what (engine, p);
        float* outs[] { r.sound.getWritePointer (0, b * n), r.sound.getWritePointer (1, b * n) };
        engine.audioDeviceIOCallback (nullptr, 0, outs, 2, n);
        r.tracks = std::max (r.tracks, engine.audioGraph().aheadTracks());
        r.fromRing = std::max (r.fromRing, engine.audioGraph().aheadBlocks());
        // Unevenly, as a busy Mac's blocks come: some straight after one another.
        if (b % 7 < 5) kf::messages::runDispatchLoopUntil (1);
    }
    r.waits = engine.audioGraph().aheadWaits();
    engine.audioDeviceStopped();
    return r;
}

// Samples that differ, from `from` on, and where the first is.
int differing (const Played& a, const Played& b, int from = 0, int to = -1)
{
    int n = 0, first = -1;
    float worst = 0;
    for (int i = from; i < (to < 0 ? a.sound.getNumSamples() : to); ++i)
        for (int c = 0; c < 2; ++c)
            if (const float x = a.sound.getSample (c, i), y = b.sound.getSample (c, i); x != y)
            {
                ++n;
                if (first < 0) first = i;
                worst = std::max (worst, std::abs (x - y));
            }
    if (n > 0) std::printf ("  %d samples differ, from %d, by %g at most\n", n, first, (double) worst);
    return n;
}

void saySo (const Played& r) { std::printf ("  %d tracks ahead, %d of their blocks from the ring, %d waited\n", r.tracks, r.fromRing, r.waits); }
} // namespace

TEST ("ahead (0204): a song played live with its tracks ahead of the block is the same to the bit as without: clips, notes, lanes, modulators, sends, late plug-ins, tempo changes")
{
    if (ParallelGraph::coresToUse() < 2) { std::printf ("  (one core here: nothing ahead)\n"); return; }
    const auto s = song();
    for (const int n : { 64, 128 })
    {
        const int blocks = (int) (3.0 * rate) / n;
        const auto off = play (s.p, false, n, blocks), on = play (s.p, true, n, blocks);
        saySo (on);
        CHECK_EQ (off.tracks, 0);
        CHECK_EQ (on.tracks, 5);
        CHECK (on.fromRing > blocks * 5 / 2);
        CHECK (off.sound.getMagnitude (0, off.sound.getNumSamples()) > 0.05f);
        CHECK_EQ (differing (off, on), 0);
    }
}

TEST ("ahead (0204): a loop's wraps are the same to the bit")
{
    if (ParallelGraph::coresToUse() < 2) return;
    const auto s = song();
    const auto loop = [] (double a, double b) { return std::vector<Asked> { { 0, [=] (Engine& e, Project&) { e.setLoop (true, a, b); } } }; };
    for (auto [a, b] : std::vector<std::pair<double, double>> { { 0.25, 0.7071 }, { 0.1, 0.1075 } })   // the second shorter than a piece
    {
        const auto off = play (s.p, false, 64, 1500, loop (a, b)), on = play (s.p, true, 64, 1500, loop (a, b));
        saySo (on);
        CHECK (on.fromRing > 1500);
        CHECK_EQ (differing (off, on), 0);
    }
}

TEST ("ahead (0204): faders, pans and sends answer in the block they're moved in, as without")
{
    if (ParallelGraph::coresToUse() < 2) return;
    const auto s = song();
    const std::vector<Asked> moves {
        { 400, [&] (Engine& e, Project& p) { p.track (s.tracks[1])->volumeDb = -9; e.sync (p, 0, folder()); } },
        { 700, [&] (Engine& e, Project& p) { p.track (s.tracks[2])->pan = 0.8f; e.sync (p, 0, folder()); } },
        { 900, [&] (Engine& e, Project& p) { p.track (s.tracks[0])->sends.front().gainDb = 0; e.sync (p, 0, folder()); } },
    };
    const auto off = play (s.p, false, 64, 1500, moves), on = play (s.p, true, 64, 1500, moves);
    saySo (on);
    CHECK (on.fromRing > 1500);
    CHECK_EQ (differing (off, on), 0);
}

TEST ("ahead (0204): a track chosen to play and let go of, and a plug-in put in and taken out, change nothing already playing")
{
    if (ParallelGraph::coresToUse() < 2) return;
    const auto s = song();
    Id put = 0;
    const std::vector<Asked> moves {
        { 300, [&] (Engine& e, Project& p) { e.sync (p, s.tracks[1], folder()); } },
        { 420, [&] (Engine& e, Project& p) { e.sync (p, s.keys, folder()); } },
        { 600, [&] (Engine& e, Project& p) { e.sync (p, 0, folder()); } },
        { 800, [&] (Engine& e, Project& p) { put = edit::addDevice (p, s.tracks[2], device ("test-gain:0"), DeviceRole::AudioFx); e.sync (p, 0, folder()); } },
        { 803, [&] (Engine& e, Project& p) { edit::addDevice (p, s.tracks[2], device ("test-gain:0"), DeviceRole::AudioFx); e.sync (p, 0, folder()); } },
        { 1100, [&] (Engine& e, Project& p) { edit::removeDevice (p, put); e.sync (p, 0, folder()); } },
    };
    const auto off = play (s.p, false, 64, 1500, moves), on = play (s.p, true, 64, 1500, moves);
    saySo (on);
    CHECK_EQ (differing (off, on), 0);
}

TEST ("ahead (0204): after a jump, and after stopping and starting again, the song's where it should be within a twentieth of a second, with no click")
{
    if (ParallelGraph::coresToUse() < 2) return;
    const auto s = song (false);   // an instrument's voices ring on from where they were
    const std::vector<Asked> moves {
        { 500, [] (Engine& e, Project&) { e.locate (0.5); } },
        { 900, [] (Engine& e, Project&) { e.stop(); } },
        { 1100, [] (Engine& e, Project&) { e.locate (0.25); e.play(); } },
    };
    const auto off = play (s.p, false, 64, 1500, moves), on = play (s.p, true, 64, 1500, moves);
    saySo (on);
    const int late = (int) (0.05 * rate) + 2048;   // and the plug-ins' own lateness
    CHECK_EQ (differing (off, on, 0, 500 * 64), 0);
    CHECK_EQ (differing (off, on, 500 * 64 + late, 900 * 64), 0);
    CHECK_EQ (differing (off, on, 900 * 64 + late, 1100 * 64), 0);
    CHECK_EQ (differing (off, on, 1100 * 64 + late), 0);
    // Stopped, it's silent.
    CHECK_EQ (on.sound.getMagnitude (900 * 64 + late, 200 * 64 - late), 0.0f);
}

TEST ("ahead (0204): an export is the same to the bit with it on, and plays nothing ahead")
{
    const auto s = song();
    const auto render = [&] (bool on, const char* name)
    {
        const Allowed allowed (on);
        PluginManager plugins;
        Engine engine (plugins);
        engine.setParallel (true);
        Engine::RenderOptions o;
        o.start = 0; o.end = 2.5; o.tail = 0.2; o.dither = false; o.bitDepth = 32;
        String error;
        const auto f = folder().getChildFile (name);
        CHECK (engine.render (s.p, folder(), f, o, {}, error));
        CHECK_EQ (engine.audioGraph().aheadBlocks(), 0);
        Played r;
        if (auto read = kf::audio::Reader::open (f))
        {
            r.sound.setSize (2, (int) read->lengthInSamples);
            read->read (r.sound.getArrayOfWritePointers(), 2, 0, r.sound.getNumSamples(), true);
        }
        return r;
    };
    const auto off = render (false, "off.wav"), on = render (true, "on.wav");
    CHECK (off.sound.getNumSamples() > 100000);
    CHECK_EQ (off.sound.getNumSamples(), on.sound.getNumSamples());
    CHECK_EQ (differing (off, on), 0);
}
