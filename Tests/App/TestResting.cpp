// A plug-in with nothing to play rests (decision 0202): a plug-in of the test's own counts
// how often it's called, played through TimedPlugin as the engine plays every device.
#include "Check.h"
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
