// A plug-in with nothing to play rests (decision 0202): a plug-in of the test's own counts
// how often it's called, played through TimedPlugin as the engine plays every device.
#include "Check.h"
#include "JsfxDevice.h"
#include "Maths.h"
#include "MidiMessage.h"
#include "Plugin.h"
#include "TimedPlugin.h"

#include <cmath>
#include <functional>
#include <memory>
#include <random>

using namespace kal;

namespace
{
constexpr double rate = 48000;
constexpr int block = 480;   // a hundredth of a second

// What the test plug-in does and has been asked, kept outside it.
struct Told
{
    int calls = 0;
    double tail = 0;             // as it says
    bool never = false, sleeps = false;
    bool instrument = false;
    double rings = 0.2;          // seconds what comes in goes on sounding, really
    double every = 0, first = 0; // seconds: a click of its own, this often, from `first` on
};

// An effect that rings on, or an instrument that sounds a note while it's held and rings on;
// a knob for its level.
struct Counted final : kf::plugins::Plugin
{
    struct Level final : kf::plugins::PluginParameter
    {
        Counted& owner;
        std::atomic<float> v { 1.0f };
        explicit Level (Counted& o) : PluginParameter ("level", 0, "Level"), owner (o) {}
        float getValue() const override { return v; }
        void setValue (float n) override { v = n; owner.wake(); }
        float getDefaultValue() const override { return 1.0f; }
    };
    Told& told;
    Level* level = nullptr;
    int held = 0;
    double ringing = 0, phase = 0;
    std::int64_t at = 0;
    explicit Counted (Told& t) : told (t)
    {
        kf::plugins::ParameterGroup g;
        auto l = std::make_unique<Level> (*this);
        level = l.get();
        g.add (std::move (l));
        setParameterTree (std::move (g));
    }
    kf::String getName() const override { return "Counted"; }
    kf::plugins::Description describePlugin() const override { kf::plugins::Description d; d.name = "Counted"; d.isInstrument = told.instrument; return d; }
    Layout layout() const override { Layout l; l.inputs = told.instrument ? 0 : 2; l.outputs = 2; return l; }
    bool acceptsMidi() const override { return true; }
    double getTailLengthSeconds() const override { return told.tail; }
    bool tailNeverEnds() const override { return told.never; }
    bool mayRest() const override { return true; }
    bool saysItSleeps() const override { return told.sleeps; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& midi) override
    {
        ++told.calls;
        const int n = b.getNumSamples();
        for (const auto m : midi)
        {
            if ((m.data[0] & 0xf0) == 0x90 && m.data[2] > 0) { ++held; phase = 0; }
            else if ((m.data[0] & 0xf0) == 0x80 || (m.data[0] & 0xf0) == 0x90) held = std::max (0, held - 1);
        }
        for (int i = 0; i < n; ++i)
        {
            const float in = told.instrument ? 0.0f : b.getSample (0, i);
            if (in != 0.0f || held > 0) ringing = told.rings;
            float out = 0;
            if (ringing > 0) { out = in + 0.1f * (float) (ringing / told.rings) * (float) std::sin (phase); phase += 0.05; ringing -= 1.0 / ::rate; }
            else phase = 0;
            const auto first = (std::int64_t) (told.first * ::rate), every = (std::int64_t) (told.every * ::rate);
            if (every > 0 && at >= first && (at - first) % every == 0) out += 0.5f;
            ++at;
            for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, i, out * level->v);
        }
        midi.clear();
    }
};

struct Head final : kf::audio::PlayHead
{
    kf::audio::Position p;
    std::optional<kf::audio::Position> getPosition() const override { return p; }
};

// It, played as the graph plays it.
struct Played
{
    Told& told;
    std::unique_ptr<TimedPlugin> timed;
    Counted* plugin = nullptr;
    Head head;
    kf::audio::Buffer<float> audio { 2, block };
    kf::midi::Buffer midi;
    std::vector<float> heard;
    explicit Played (Told& t) : told (t)
    {
        auto p = std::make_unique<Counted> (told);
        plugin = p.get();
        timed = std::make_unique<TimedPlugin> (std::make_unique<DeviceInstance> (std::move (p)));
        const auto l = timed->layout();
        timed->setBuses ({ l.inputs }, { l.outputs });
        head.p.samples = 0;
        timed->setPlayHead (&head);
        timed->prepareToPlay (rate, block);
        midi.ensureSize (4096);
    }
    // One block; how many calls it made.
    int play (const std::function<void (kf::audio::Buffer<float>&, kf::midi::Buffer&)>& with = {})
    {
        audio.clear();
        midi.clear();
        if (with) with (audio, midi);
        const int was = told.calls;
        timed->processBlock (audio, midi);
        for (int i = 0; i < block; ++i) heard.push_back (audio.getSample (0, i));
        if (head.p.playing) *head.p.samples += block;
        return told.calls - was;
    }
    int playFor (double seconds) { int calls = 0; for (int i = 0; i < (int) std::lround (seconds * rate / block); ++i) calls += play(); return calls; }
};

void note (kf::midi::Buffer& m, int key, bool on, int at = 0)
{
    const auto msg = on ? kf::midi::Message::noteOn (1, key, (std::uint8_t) 100) : kf::midi::Message::noteOff (1, key);
    m.addEvent (msg.getRawData(), msg.getRawDataSize(), at);
}
void controller (kf::midi::Buffer& m, int number, int value)
{
    const auto msg = kf::midi::Message::controllerEvent (1, number, value);
    m.addEvent (msg.getRawData(), msg.getRawDataSize(), 0);
}
} // namespace

TEST ("resting (0202): a plug-in with nothing to play isn't called once it's been silent for its tail and ten seconds, and is again in the very block a sound, a note, a knob, new settings, Play, Stop or a jump comes")
{
    Told told;
    Played p (told);
    CHECK_EQ (p.playFor (9.0), 900);    // still listened to
    CHECK (p.playFor (2.0) < 150);      // then left out
    CHECK_EQ (p.playFor (5.0), 0);
    CHECK (p.timed->isResting());
    // Each wakes it at once, and it rests again after.
    const auto wakes = [&] (const char* what, const std::function<int()>& once)
    {
        const int called = once();
        if (called != 1) std::printf ("  not woken by %s\n", what);
        CHECK_EQ (called, 1);
        CHECK_EQ (p.playFor (9.0), 900);
        p.playFor (3.0);
        CHECK_EQ (p.playFor (1.0), 0);
    };
    wakes ("a sound", [&] { return p.play ([] (auto& a, auto&) { a.setSample (1, block - 1, 1.0e-20f); }); });
    wakes ("a note", [&] { return p.play ([] (auto&, auto& m) { note (m, 60, true); note (m, 60, false, 200); }); });
    wakes ("a knob", [&] { p.plugin->level->setValue (0.5f); return p.play(); });
    wakes ("settings", [&] { p.timed->deviceInstance().setStateInformation ("x", 1); return p.play(); });
    wakes ("Play", [&] { p.head.p.playing = true; return p.play(); });
    wakes ("a jump", [&] { *p.head.p.samples += 48000; return p.play(); });
    wakes ("Stop", [&] { p.head.p.playing = false; return p.play(); });
    wakes ("a jump while stopped", [&] { *p.head.p.samples = 0; return p.play(); });
    wakes ("being made ready again", [&] { p.timed->releaseResources(); p.timed->prepareToPlay (rate, block); return p.play(); });
    // A loop coming round isn't a jump.
    p.head.p.playing = true;
    p.head.p.looping = true;
    p.head.p.loop = kf::audio::Position::Loop { 0.0, 8.0 };
    p.head.p.ppq = 1.0;
    p.play();
    p.playFor (12.0);
    CHECK_EQ (p.play(), 0);
    *p.head.p.samples = 0;
    p.head.p.ppq = 0.0;
    CHECK_EQ (p.play(), 0);
}

TEST ("resting (0202): a plug-in isn't left out while a note is held or the pedal is down, while its tail goes on, offline, or if it plays by itself; one that says it sleeps rests at once")
{
    {   // held, then the pedal
        Told told;
        told.instrument = true;
        Played p (told);
        p.play ([] (auto&, auto& m) { note (m, 60, true); });
        CHECK_EQ (p.playFor (30.0), 3000);
        p.play ([] (auto&, auto& m) { controller (m, 64, 127); note (m, 60, false); });
        CHECK_EQ (p.playFor (30.0), 3000);
        p.play ([] (auto&, auto& m) { controller (m, 64, 0); });
        p.playFor (12.0);
        CHECK_EQ (p.playFor (1.0), 0);
        // A chord let go of by All Notes Off.
        p.play ([] (auto&, auto& m) { note (m, 60, true); note (m, 64, true); note (m, 67, true); });
        CHECK_EQ (p.playFor (12.0), 1200);
        p.play ([] (auto&, auto& m) { controller (m, 123, 0); });
        p.plugin->held = 0;
        p.playFor (12.0);
        CHECK_EQ (p.playFor (1.0), 0);
    }
    {   // a long tail, told and then not
        Told told;
        told.tail = 20;
        Played p (told);
        p.play ([] (auto& a, auto&) { a.setSample (0, 0, 1.0f); });
        CHECK_EQ (p.playFor (29.0), 2900);
        p.playFor (3.0);
        CHECK_EQ (p.playFor (1.0), 0);
        Told untold;
        untold.rings = 30;
        Played q (untold);
        q.play ([] (auto& a, auto&) { a.setSample (0, 0, 1.0f); });
        CHECK_EQ (q.playFor (39.0), 3900);   // heard for 30 s, then ten more
        q.playFor (3.0);
        CHECK_EQ (q.playFor (1.0), 0);       // a long ring isn't playing by itself, in an effect
    }
    {   // one that says its tail never ends (FabFilter's, Kontakt) is given half a minute
        Told told;
        told.never = true;
        Played p (told);
        CHECK_EQ (p.playFor (29.0), 2900);
        p.playFor (3.0);
        CHECK_EQ (p.playFor (1.0), 0);
        told.rings = 1000;
        p.play ([] (auto& a, auto&) { a.setSample (0, 0, 1.0f); });
        CHECK_EQ (p.playFor (100.0), 10000);   // and if it's true, it goes on
    }
    {   // offline
        Told told;
        Played p (told);
        p.playFor (12.0);
        CHECK_EQ (p.playFor (1.0), 0);
        p.timed->setNonRealtime (true);
        CHECK_EQ (p.playFor (30.0), 3000);
    }
    {   // a drum machine of its own, with long rests
        Told told;
        told.instrument = true;
        told.first = 5;
        told.every = 9;
        Played p (told);
        p.playFor (30.0);
        told.every = 40;
        CHECK_EQ (p.playFor (100.0), 10000);
    }
    {   // a CLAP's own word
        Told told;
        told.sleeps = true;
        Played p (told);
        CHECK (p.playFor (1.0) <= 3);
        CHECK_EQ (p.play ([] (auto& a, auto&) { a.setSample (0, 0, 1.0f); }), 1);
        CHECK (p.playFor (1.0) >= 20);   // not while it's still heard
        CHECK_EQ (p.playFor (1.0), 0);
    }
}

TEST ("resting (0202): four minutes of notes, sounds and knobs at random come out the same to the bit with resting and without, and most of it is rested through")
{
    std::vector<float> sound[2];
    int calls[2] {};
    for (const bool rests : { false, true })
    {
        Resting::allowed() = rests;
        for (const bool instrument : { false, true })
        {
            Told told;
            told.instrument = instrument;
            told.rings = 3;
            Played p (told);
            std::mt19937 random (22);
            for (int i = 0; i < 12000; ++i)
            {
                // Now and then, a few seconds of something, then half a minute of nothing.
                const bool busy = i % 4000 < 300 || i > 11900;
                const auto r = busy ? random() % 40 : 99u;
                if (r == 7) p.plugin->level->setValue ((float) (random() % 100) / 100.0f);
                p.play ([&] (auto& a, auto& m)
                {
                    if (r == 1 || r == 2) { note (m, 60 + (int) (random() % 12), true, 5); }
                    if (r >= 3 && r <= 6) { note (m, 60 + (int) (random() % 12), false, 9); }
                    if (r >= 10 && r < 20) a.setSample (0, (int) (random() % block), 0.3f);
                    if (i % 4000 == 299) { controller (m, 123, 0); }
                });
                if (i % 4000 == 299) p.plugin->held = 0;
            }
            calls[rests ? 1 : 0] += told.calls;
            auto& s = sound[rests ? 1 : 0];
            s.insert (s.end(), p.heard.begin(), p.heard.end());
        }
    }
    Resting::allowed() = true;
    std::printf ("  %d blocks played without resting, %d with\n", calls[0], calls[1]);
    CHECK (sound[0] == sound[1]);
    CHECK (std::any_of (sound[0].begin(), sound[0].end(), [] (float x) { return x != 0.0f; }));
    CHECK_EQ (calls[0], 24000);
    CHECK (calls[1] < 15000);
}

namespace
{
// A lane drawn for the plug-in's level as the track's source draws it: `value (i)` at sample i,
// read only where a piece starts; `cut` is where a point falls, or -1.
void drawLane (Played& p, const std::function<float (int)>& value, int cut = -1)
{
    auto& t = *p.timed;
    std::fill (t.breaks.begin(), t.breaks.end(), (std::uint8_t) 0);
    if (cut > 0) t.breaks[(size_t) cut] = 1;
    auto& c = t.curves[0];
    c.param = p.plugin->level;
    t.curveCount = 1;
    for (int from = 0; from < block;)
    {
        c.values[(size_t) from] = value (from);
        int to = std::min (block, from + TimedPlugin::rampPiece);
        if (cut > from && cut < to) to = cut;
        from = to;
    }
    t.curveSamples = block;
}
} // namespace

TEST ("resting (0202): a plug-in whose lane has moved and stands still again rests like any other")
{
    Told told;
    Played p (told);
    // A ramp with a point in its middle: its pieces start at samples a still lane's don't.
    drawLane (p, [] (int i) { return 0.5f + 0.4f * (float) i / (float) block; }, 101);
    CHECK (p.play() > 1);
    int calls = 0;
    for (int b = 0; b < 1500; ++b)   // fifteen seconds of a still lane
    {
        drawLane (p, [] (int) { return 0.9f; });
        const int n = p.play();
        if (b >= 1200) calls += n;
    }
    CHECK (p.timed->isResting());
    CHECK_EQ (calls, 0);
}

TEST ("automation: a plug-in is called afresh only where a lane's value changes, and sounds the same to the bit as in pieces of sixteen")
{
    std::mt19937 dice (7);
    Told told, toldToo;
    told.instrument = toldToo.instrument = true;
    Played p (told);
    Counted other (toldToo);
    other.setBuses ({ 0 }, { 2 });
    other.prepareToPlay (::rate, block);
    int calls = 0, pieces = 0, wrong = 0;
    float now = 1.0f;
    for (int b = 0; b < 400; ++b)
    {
        // Still most of the time; a ramp, or a step where a point falls, now and then.
        const int kind = (int) (dice() % 6), cut = kind == 1 || kind == 2 ? 1 + (int) (dice() % (block - 1)) : -1;
        const float to = kind == 0 || kind == 1 || kind == 2 ? (float) (dice() % 1000) / 1000.0f : now;
        const auto value = [=] (int i)
        {
            if (kind == 0) return now + (to - now) * (float) i / (float) block;   // a ramp throughout
            if (kind == 1) return i < cut ? now : to;                             // a step
            if (kind == 2) return i < cut ? now : now + (to - now) * (float) (i - cut) / (float) (block - cut);
            return now;
        };
        const bool on = b % 40 == 0, off = b % 40 == 30;
        const int at = 0;   // the test plug-in starts a note at the start of what it's handed
        drawLane (p, value, cut);
        const auto notes = [&] (kf::midi::Buffer& m, int first, int end) { if ((on || off) && at >= first && at < end) note (m, 60, on, at - first); };
        calls += p.play ([&] (auto&, auto& m) { notes (m, 0, block); });
        // The same by hand, in pieces of sixteen, cut at the point.
        for (int from = 0; from < block;)
        {
            int end = std::min (block, from + TimedPlugin::rampPiece);
            if (cut > from && cut < end) end = cut;
            other.level->setValue (value (from));
            kf::audio::Buffer<float> piece (2, end - from);
            piece.clear();
            kf::midi::Buffer m;
            notes (m, from, end);
            other.processBlock (piece, m);
            for (int i = from; i < end; ++i) wrong += piece.getSample (0, i - from) != p.audio.getSample (0, i);
            ++pieces;
            from = end;
        }
        now = value (block - 1);
        if (kind <= 2) now = to;
    }
    CHECK_EQ (wrong, 0);
    std::printf ("  %d calls where there were %d\n", calls, pieces);
    CHECK (calls < pieces / 2);
}

namespace
{
// Some of the family's scripts one after another, played as the engine plays them: a second of
// something, long enough of nothing, a second of something again. What came out, and how many
// blocks the last was left out of.
std::pair<std::vector<float>, int> phrase (const std::vector<std::string>& ids, bool resting, bool playing, double nothing)
{
    Resting::allowed() = resting;
    std::pair<std::vector<float>, int> out;
    Head head;
    head.p.samples = 0;
    head.p.playing = playing;
    head.p.bpm = 120.0;
    head.p.ppq = 0.0;
    head.p.seconds = 0.0;
    std::vector<std::unique_ptr<TimedPlugin>> chain;
    for (auto& spec : jsfxDevices())
        if (std::find (ids.begin(), ids.end(), std::string (spec.id)) != ids.end())
        {
            chain.push_back (std::make_unique<TimedPlugin> (makeJsfx (jsfxRef (spec))));
            const auto l = chain.back()->layout();
            chain.back()->setBuses ({ l.inputs }, { l.outputs });
            chain.back()->setPlayHead (&head);
            chain.back()->prepareToPlay (rate, block);
        }
    kf::audio::Buffer<float> audio (2, block);
    kf::midi::Buffer midi;
    midi.ensureSize (4096);
    std::mt19937 random (7);
    const int blocks = (int) ((nothing + 2) * 100);
    for (int i = 0; i < blocks; ++i)
    {
        audio.clear();
        midi.clear();
        const bool something = i < 100 || i >= blocks - 100;
        if (i == 0 || i == blocks - 100) note (midi, 48, true, 3);
        if (i == 60 || i == blocks - 40) note (midi, 48, false, 7);
        if (something) for (int k = 0; k < block; ++k) for (int c = 0; c < 2; ++c) audio.setSample (c, k, ((float) (random() % 2001) / 1000.0f - 1.0f) * 0.4f);
        for (auto& t : chain) t->processBlock (audio, midi);
        out.second += ! chain.empty() && chain.back()->isResting() ? 1 : 0;
        for (int k = 0; k < block; ++k) out.first.push_back (audio.getSample (0, k));
        if (playing) { *head.p.samples += block; *head.p.seconds += 0.01; *head.p.ppq += 0.02; }
    }
    Resting::allowed() = true;
    return out;
}
float loudestOf (const std::vector<float>& x, size_t from, size_t to)
{
    float most = 0;
    for (size_t k = from; k < std::min (to, x.size()); ++k) most = std::max (most, std::abs (x[k]));
    return most;
}
} // namespace

// A script's silence is ysfx's: 1e-16 (-320 dB) added to every sample, so none is exactly zero (UAT 23 December).
TEST ("resting (0202): EQ Drawer, Waveshape Drawer and Audio Visualizer rest once their sound stands still, and come out the same to the bit as played on, playing and stopped, alone and one after another")
{
    struct Way { std::vector<std::string> ids; double nothing; bool playing; };
    for (const auto& w : { Way { { "waveshape-drawer" }, 14, true }, Way { { "waveshape-drawer" }, 14, false }, Way { { "eq-drawer" }, 14, true },
                           Way { { "eq-drawer" }, 14, false }, Way { { "eq-drawer", "waveshape-drawer" }, 26, true }, Way { { "audio-visualizer" }, 14, true } })
    {
        const auto on = phrase (w.ids, false, w.playing, w.nothing), rested = phrase (w.ids, true, w.playing, w.nothing);
        std::printf ("    %s: rested through %d of %d blocks\n", w.ids.back().c_str(), rested.second, (int) on.first.size() / block);
        CHECK (on.first == rested.first);
        CHECK (rested.second > 100);
        CHECK_EQ (on.second, 0);
        CHECK (loudestOf (on.first, on.first.size() - (size_t) rate, on.first.size()) > 0.001f);
    }
}

// Its beating and movement run free of the notes, at another place on every play, so no two plays are the same.
TEST ("resting (0202): Reese Basser rests once a note has died away, and the next note sounds as loud as the first")
{
    const auto rested = phrase ({ "reese-basser" }, true, true, 23);
    const auto n = rested.first.size();
    CHECK (rested.second > 100);
    const float first = loudestOf (rested.first, 0, (size_t) rate / 2), again = loudestOf (rested.first, n - (size_t) rate, n - (size_t) rate / 2);
    std::printf ("    loudest %.3f, then %.3f\n", first, again);
    CHECK (first > 0.01f);
    CHECK (again > first * 0.5f && again < first * 2.0f);
    CHECK_EQ (loudestOf (rested.first, n - (size_t) (rate * 2), n - (size_t) rate - (size_t) block), 0.0f);
}
