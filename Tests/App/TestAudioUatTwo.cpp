// What part two of the audio UAT found (docs/uat/2026-12-23-audio, findings 23 to 35; decision
// 0228), each first as a test that failed: where a take lands, surround, the Clip Launcher,
// modulators, Several at Once and the browser's preview.
#include "Check.h"
#include "AudioFiles.h"
#include "AudioFormats.h"
#include "Base64.h"
#include "ClipLauncher.h"
#include "ClipLauncherDevice.h"
#include "Controller.h"
#include "DeviceInstance.h"
#include "Edit.h"
#include "Engine.h"
#include "Files.h"
#include "Library.h"
#include "Loudness.h"
#include "Messages.h"
#include "MidiMessage.h"
#include "Maths.h"
#include "Model.h"
#include "Mp3Writer.h"
#include "PluginManager.h"
#include "PreviewPlayer.h"
#include "Surround.h"
#include "Modulation.h"
#include "OrchestraDialogs.h"
#include "TheLook.h"
#include "OwnAudioDevice.h"
#include "QuestionView.h"
#include "BuiltFor.h"
#include "Draw.h"
#include "TrackProcessors.h"

#include <cmath>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace kal;
using kf::File;
using kf::String;

namespace
{
using Buffer = kf::audio::Buffer<float>;
constexpr double tau = 2.0 * kf::pi<double>;
double dB (double x) { return 20.0 * std::log10 (std::abs (x) + 1.0e-12); }

File folder (const char* name)
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Audio UAT 2").getChildFile (name);
    f.createDirectory();
    return f;
}
File save (const Buffer& b, double rate, const File& f)
{
    f.deleteFile();
    auto w = audiofile::floatWav (f, rate, b.getNumChannels());
    CHECK (w != nullptr && audiofile::write (*w, b, 0, b.getNumSamples()));
    return f;
}
Buffer load (const File& f)
{
    auto r = audiofile::open (f);
    if (! r) { std::printf ("    can't read %s\n", f.getFileName().toRawUTF8()); return Buffer (2, 1); }
    Buffer b ((int) r->numChannels, (int) r->lengthInSamples);
    b.clear();
    r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples());
    return b;
}
Buffer tone (double hz, double rate, double seconds, double level = 0.5)
{
    Buffer b (2, (int) std::lround (seconds * rate));
    for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (level * std::sin (tau * hz * i / rate)));
    return b;
}
Buffer noise (double seconds, double rate, float level, int seed, bool mono = false)
{
    kf::Random r (seed);
    Buffer b (2, (int) std::lround (seconds * rate));
    for (int i = 0; i < b.getNumSamples(); ++i) { b.setSample (0, i, level * (r.nextFloat() * 2 - 1)); b.setSample (1, i, mono ? b.getSample (0, i) : level * (r.nextFloat() * 2 - 1)); }
    return b;
}
struct Heard { double level = 0, added = 0; };
Heard heard (const float* x, int from, int to, double hz, double rate, double went)
{
    double sx = 0, cx = 0, ss = 0, cc = 0, sc = 0;
    for (int i = from; i < to; ++i) { const double a = tau * hz * i / rate, s = std::sin (a), c = std::cos (a); sx += x[i] * s; cx += x[i] * c; ss += s * s; cc += c * c; sc += s * c; }
    const double d = ss * cc - sc * sc, A = (sx * cc - cx * sc) / d, B = (cx * ss - sx * sc) / d;
    double left = 0;
    for (int i = from; i < to; ++i) { const double a = tau * hz * i / rate, e = x[i] - A * std::sin (a) - B * std::cos (a); left += e * e; }
    return { dB (std::sqrt (A * A + B * B) / went), 10.0 * std::log10 (2.0 * left / (to - from) / (went * went) + 1.0e-24) };
}
double apart (const Buffer& a, const Buffer& b, int offset = 0, int from = 0, int to = -1)
{
    double most = 0;
    const int n = to < 0 ? std::min (a.getNumSamples(), b.getNumSamples() - offset) : to;
    for (int c = 0; c < std::min (a.getNumChannels(), b.getNumChannels()); ++c) for (int i = from; i < n; ++i) most = std::max (most, (double) std::abs (a.getSample (c, i) - b.getSample (c, i + offset)));
    return dB (most);
}
std::vector<int> clicksIn (const Buffer& b, float over = 0.3f)
{
    std::vector<int> at;
    for (int i = 0; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > over && (at.empty() || i - at.back() > 2000)) at.push_back (i);
    return at;
}
Id put (Project& p, const char* name, const File& f, Tick start = 0)
{
    const Id t = edit::addTrack (p, TrackKind::Track, name);
    auto r = audiofile::open (f);
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.name = name;
    c.start = start;
    c.audio.file = f.getFullPathName().toStdString();
    c.audio.sourceLength = (double) r->lengthInSamples / r->sampleRate;
    c.audio.fileSampleRate = r->sampleRate;
    c.length = p.tempo.tickAt (p.tempo.secondsAt (start) + c.audio.sourceLength) - start;
    edit::addClip (p, t, c);
    return t;
}
void settle (int ms = 30) { kf::messages::runDispatchLoopUntil (ms); }

// A sound card called by hand, whose output comes back in at its input, as through a cable: that
// long after it's played, as a real one's own delays make it.
struct Card final : public kf::audio::Device
{
    Card (double r, int n, int o, int i) : kf::audio::Device ("Card", "Test"), rate (r), size (n), out (o), in (i) {}
    std::vector<String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<String> getInputChannelNames() override { return { "L", "R" }; }
    std::vector<double> getAvailableSampleRates() override { return { rate }; }
    std::vector<int> getAvailableBufferSizes() override { return { size }; }
    int getDefaultBufferSize() override { return size; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return size; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    int getOutputLatencyInSamples() override { return out; }
    int getInputLatencyInSamples() override { return in; }
    double rate; int size, out, in;
};

struct Studio
{
    Studio (const char* name, double rate = 48000, int size = 512, int out = 0, int in = 0) : home (folder (name)), card (rate, size, out, in)
    {
        c.project = Project();
        c.file = home.getChildFile ("Song.kalibre");
        c.file.replaceWithText ("{}");
        engine.audioDeviceAboutToStart (&card);
        settle();
    }
    Id mic (const char* name = "Vocal")
    {
        const Id t = edit::addTrack (c.project, TrackKind::Track, name);
        c.project.track (t)->armed = true;
        c.project.track (t)->monitor = Monitor::Off;
        c.focusTrack = t;
        return t;
    }
    void ready() { c.refresh(); settle(); c.refresh(); settle(); c.cursor = 0; }
    // Plays: `source` says what's at the inputs for each sample since playing began; else the cable.
    void play (double seconds, std::function<float (int ch, long long at)> source = {})
    {
        const int n = card.size;
        Buffer in (2, n), out (2, n);
        const auto began = kf::time::msCounter();
        for (int b = 0; b < (int) std::ceil (seconds * card.rate / n); ++b)
        {
            // At most half a second ahead of the clock, as a take's sound waits for the disk in 2.7 s of
            // room: 3.6 s of it at once lost two clicks on CI's slowest Mac (Build 959), as no card could.
            while (b * n / card.rate > (kf::time::msCounter() - began) / 1000.0 + 0.5) kf::Thread::sleep (2);
            for (int i = 0; i < n; ++i)
                for (int ch = 0; ch < 2; ++ch)
                {
                    float v = 0;
                    if (source) v = source (ch, gone + i);
                    // The block's own output can't come back in the same block: a cable's delay is a buffer at least.
                    else if (const long long at = gone + i - card.out - card.in; at >= 0 && at < (long long) wire.size()) v = wire[(size_t) at];
                    in.setSample (ch, i, v);
                }
            const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) };
            float* outs[] { out.getWritePointer (0), out.getWritePointer (1) };
            engine.audioDeviceIOCallback (ins, 2, outs, 2, n);
            for (int i = 0; i < n; ++i) wire.push_back (out.getSample (0, i));
            gone += n;
        }
    }
    File home;
    PluginManager plugins;
    Engine engine { plugins };
    Card card;
    Controller c { engine };
    std::vector<float> wire;
    long long gone = 0;
};
Clip* take (Studio& s, Id t) { auto& cl = s.c.project.track (t)->clips(); return cl.empty() ? nullptr : &cl.back(); }

Buffer exported (Studio& s, const char* name, Engine::RenderOptions o, const char* format = "wav")
{
    o.format = format;
    const auto f = s.home.getChildFile (String (name) + "." + format);
    CHECK (s.c.exportAudio (f, o, false));
    return load (f);
}
Engine::RenderOptions plain (double end)
{
    Engine::RenderOptions o;
    o.start = 0; o.end = end; o.tail = 0; o.dither = false; o.bitDepth = 32;
    return o;
}
// Clicks half a second apart from a quarter of a second in, on a track of their own.
Id clickTrack (Studio& s, double seconds)
{
    Buffer clicks (2, (int) (48000 * seconds));
    clicks.clear();
    for (int i = 12000; i < clicks.getNumSamples(); i += 24000) for (int ch = 0; ch < 2; ++ch) clicks.setSample (ch, i, 0.9f);
    return put (s.c.project, "Clicks", save (clicks, 48000, s.home.getChildFile ("clicks.wav")));
}
// How far each click in a clip, as it's played, is from the nearest in the song, in samples.
int furthestOff (Studio& s, const Clip& k, int& count)
{
    const auto got = load (File (String (k.audio.file)));
    const double starts = s.c.project.tempo.secondsAt (k.start), ends = s.c.project.tempo.secondsAt (k.end());
    int most = 0;
    for (const int i : clicksIn (got))
    {
        const double at = starts + i / 48000.0 - k.audio.sourceStart;
        if (at < starts || at >= ends) continue;
        ++count;
        const double off = (at - 0.25) * 2.0;
        most = std::max (most, (int) std::lround (std::abs (off - std::round (off)) * 24000.0));
    }
    return most;
}
} // namespace

TEST ("audio UAT, part two: a take of a click track played back in through a cable lands on the clicks, whatever the card's delays and the plug-ins' (23)")
{
    struct Way { int out, in, size, latency; };
    for (const auto& w : { Way { 64, 64, 128, 0 }, Way { 256, 256, 256, 0 }, Way { 700, 500, 512, 0 }, Way { 700, 500, 512, 2000 } })
    {
        Studio s ("late-takes", 48000, w.size, w.out, w.in);
        clickTrack (s, 3);
        if (w.latency > 0)
        {
            const Id other = put (s.c.project, "Late", save (noise (3, 48000, 0.0001f, 3), 48000, s.home.getChildFile ("quiet.wav")));
            edit::addDevice (s.c.project, other, { "Kalibre", "test-latency:" + std::to_string (w.latency), "Late" }, DeviceRole::AudioFx);
        }
        const Id t = s.mic();
        s.ready();
        s.c.record(); s.play (2.6); s.c.stop(); settle();
        auto* k = take (s, t);
        CHECK (k != nullptr);
        if (k == nullptr) continue;
        CHECK_EQ (k->start, (Tick) 0);
        int count = 0;
        const int off = furthestOff (s, *k, count);
        std::printf ("    %d out, %d in, a plug-in %d late: %d clicks, at most %d samples off\n", w.out, w.in, w.latency, count, off);
        CHECK (count >= 4);
        CHECK (off <= 1);
    }
}

TEST ("audio UAT, part two: takes land on the beat from the middle of the song, round a loop, in a punch and after a count-in too (23)")
{
    const auto check = [] (Studio& s, Id t, const char* how, int clicks, Tick from, Tick to)
    {
        std::vector<const Clip*> all;
        const auto& v = s.c.project.track (t)->version();
        for (auto& k : v.takes) for (auto& c : k.clips) all.push_back (&c);
        if (all.empty()) for (auto& c : v.clips) all.push_back (&c);
        CHECK (! all.empty());
        int count = 0, off = 0;
        for (auto* k : all)
        {
            off = std::max (off, furthestOff (s, *k, count));
            CHECK (k->start >= from && k->end() <= to + 2);
            // Nothing past the end of what was recorded.
            const auto r = audiofile::open (File (String (k->audio.file)));
            CHECK (k->audio.sourceStart + s.c.project.tempo.secondsAt (k->end()) - s.c.project.tempo.secondsAt (k->start) <= (double) r->lengthInSamples / r->sampleRate + 0.001);
        }
        std::printf ("    %s: %d clips, %d clicks, at most %d samples off\n", how, (int) all.size(), count, off);
        CHECK (count >= clicks);
        CHECK (off <= 1);
    };
    {
        Studio s ("late-middle", 48000, 512, 700, 500); clickTrack (s, 4); const Id t = s.mic(); s.ready();
        s.c.cursor = PPQ * 2; s.c.record(); s.play (1.6); s.c.stop(); settle();
        check (s, t, "from the middle", 3, PPQ * 2, PPQ * 6);
    }
    {
        Studio s ("late-loop", 48000, 512, 700, 500); clickTrack (s, 4); const Id t = s.mic(); s.c.project.loop = { PPQ, PPQ * 3, true }; s.ready();
        s.c.cursor = PPQ; s.c.record(); s.play (3.6); s.c.stop(); settle();
        check (s, t, "round a loop", 6, PPQ, PPQ * 3);
        CHECK (s.c.project.track (t)->version().takes.size() >= 3);
    }
    {
        Studio s ("late-punch", 48000, 512, 700, 500); clickTrack (s, 4); const Id t = s.mic(); s.c.project.punch = { PPQ, PPQ * 3, true }; s.ready();
        s.c.record(); s.play (2.0); s.c.stop(); settle();
        check (s, t, "in a punch", 2, PPQ, PPQ * 3);
    }
    {
        Studio s ("late-count", 48000, 512, 700, 500); clickTrack (s, 4); const Id t = s.mic(); s.c.project.metronome.countIn = true; s.c.project.metronome.on = false; s.c.project.metronome.volumeDb = -90; s.ready();
        s.c.cursor = PPQ * 2; s.c.record(); s.play (4.0); s.c.stop(); settle();
        check (s, t, "after a count-in", 3, PPQ * 2, PPQ * 7);
    }
}

TEST ("audio UAT, part two: MIDI played with what's heard is where it was heard, not later (23)")
{
    // A key pressed each time the click comes out of the speakers.
    const auto played = [] (bool instrument)
    {
        Studio s ("late-midi", 48000, 128, 900, 300);
        clickTrack (s, 3);
        const Id other = put (s.c.project, "Late", save (noise (3, 48000, 0.0001f, 3), 48000, s.home.getChildFile ("quiet.wav")));
        edit::addDevice (s.c.project, other, { "Kalibre", "test-latency:2000", "Late" }, DeviceRole::AudioFx);
        const Id t = edit::addTrack (s.c.project, TrackKind::Track, "Keys");
        if (instrument) edit::addDevice (s.c.project, t, { "Kalibre", "synth", "Kalibre Synth" }, DeviceRole::Instrument);
        s.c.project.track (t)->armed = true;
        s.c.project.track (t)->armFor = ArmFor::Midi;
        s.c.focusTrack = t;
        s.ready();
        s.c.record();
        std::vector<long long> at;
        size_t looked = 0;
        long long offAt = -1;
        while (s.gone < 48000 * 27 / 10)
        {
            // What the listener has heard by now, the card's own delay after it was handed over.
            for (; (long long) looked + s.card.out < s.gone && looked < s.wire.size(); ++looked)
                if (std::abs (s.wire[looked]) > 0.3f && (at.empty() || s.gone - at.back() > 5000)) { at.push_back (s.gone); s.engine.playIn (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100)); offAt = s.gone + 4000; }
            if (offAt >= 0 && s.gone >= offAt) { s.engine.playIn (kf::midi::Message::noteOff (1, 60)); offAt = -1; }
            s.play (128 / 48000.0, [] (int, long long) { return 0.0f; });
        }
        s.c.stop(); settle();
        auto* k = take (s, t);
        CHECK (k != nullptr && k->isMidi());
        std::vector<double> late;
        if (k != nullptr) for (auto& n : k->midi.notes) { const double x = s.c.project.tempo.secondsAt (k->start + n.start); const double off = x - 0.25 - 0.5 * std::round ((x - 0.25) * 2.0); late.push_back (off * 48000.0); }
        CHECK (late.size() >= 4);
        double most = 0;
        for (const double x : late) most = std::max (most, std::abs (x));
        std::printf ("    %s: %d notes, at most %.0f samples from what was heard\n", instrument ? "through an instrument" : "no instrument", (int) late.size(), most);
        return most;
    };
    CHECK (played (false) <= 256);   // two of the buffers it's played in
    CHECK (played (true) <= 256);
}

TEST ("audio UAT, part two: a frozen or bounced track in a surround song is where it was (24)")
{
    Studio s ("surround-frozen");
    s.c.project.surround = SurroundFormat::Surround51;
    const Id t = put (s.c.project, "Behind", save (noise (2, 48000, 0.5f, 21), 48000, s.home.getChildFile ("noise.wav")));
    s.c.project.track (t)->pan = -0.7; s.c.project.track (t)->frontBack = -0.6;
    s.ready();
    const auto o = plain (2);
    const auto before = exported (s, "before", o);
    CHECK_EQ (before.getNumChannels(), 6);
    CHECK (before.getMagnitude (4, 0, before.getNumSamples()) > 0.2f);
    s.c.freeze (t, true); settle (100);
    CHECK (s.c.project.track (t)->frozen);
    const double frozen = apart (before, exported (s, "frozen", o));
    s.c.freeze (t, false); settle (100);
    s.c.bounceInPlace ({ s.c.project.track (t)->clips().front().id }); settle (100);
    const double bounced = apart (before, exported (s, "bounced", o));
    std::printf ("    frozen, apart from itself by %.1f dB; bounced, %.1f dB\n", frozen, bounced);
    CHECK (frozen < -120);
    CHECK (bounced < -120);
}

TEST ("audio UAT, part two: an MP3 of a surround mix has every speaker's sound in it, folded down to two (25)")
{
    Studio s ("surround-mp3");
    s.c.project.surround = SurroundFormat::Surround51;
    const auto file = save (tone (1000, 48000, 2, 0.5), 48000, s.home.getChildFile ("tone.wav"));
    const Id t = put (s.c.project, "Tone", file);
    s.ready();
    const auto level = [&] (double pan, double fb, int ch)
    {
        s.c.project.track (t)->pan = pan; s.c.project.track (t)->frontBack = fb; s.c.refresh(); settle();
        const auto b = exported (s, "fold", plain (2), "mp3");
        CHECK_EQ (b.getNumChannels(), 2);
        return heard (b.getReadPointer (ch), 9600, 86400, 1000, 48000, 0.5).level;
    };
    const double centreL = level (0, 1, 0), centreR = level (0, 1, 1), behindL = level (-0.9397, -0.3420, 0), behindR = level (-0.9397, -0.3420, 1), left = level (-0.57735, 1, 0);
    std::printf ("    ahead %.2f and %.2f dB, behind left %.2f and %.2f, at the left speaker %.2f\n", centreL, centreR, behindL, behindR, left);
    CHECK (std::abs (centreL + 3.01) < 0.1 && std::abs (centreR + 3.01) < 0.1);
    CHECK (std::abs (behindL + 3.01) < 0.1 && behindR < -40);
    CHECK (std::abs (left) < 0.1);
    CHECK (s.c.message.containsIgnoreCase ("folded"));   // and it's said
}

TEST ("audio UAT, part two: a loudness target in a surround song listens to every speaker, as broadcasters do (26)")
{
    Studio s ("surround-loud");
    s.c.project.surround = SurroundFormat::Surround51;
    const auto file = save (noise (4, 48000, 0.2f, 21, true), 48000, s.home.getChildFile ("noise.wav"));
    const Id a = put (s.c.project, "Ahead", file), b = put (s.c.project, "Behind", file);
    s.c.project.track (a)->pan = -0.57735; s.c.project.track (a)->frontBack = 1;       // at the left speaker
    s.c.project.track (b)->pan = -0.9397; s.c.project.track (b)->frontBack = -0.3420;  // at the left surround
    s.ready();
    // By the standard (BS.1770): each speaker by itself, the surrounds counted 1.41 times.
    const auto standard = [] (const Buffer& x)
    {
        double sum = 0;
        for (const int ch : { 0, 1, 2, 4, 5 })
        {
            const auto silent = std::vector<float> ((size_t) x.getNumSamples(), 0.0f);
            const auto m = loudness::measure (x.getReadPointer (ch), silent.data(), x.getNumSamples(), 48000);
            if (m.integrated > -90) sum += (ch > 3 ? 1.41 : 1.0) * std::pow (10.0, (m.integrated + 0.691) / 10.0);
        }
        return loudness::toLufs (sum);
    };
    for (const int only : { 0, 1 })
    {
        s.c.project.track (a)->mute = only == 1; s.c.refresh(); settle();
        auto o = plain (4); o.loudnessTarget = -23;
        const auto x = exported (s, only != 0 ? "behind" : "both", o);
        const double is = standard (x);
        std::printf ("    %s, asked for -23: %.2f LUFS (Kalibre says %.2f)\n", only != 0 ? "all behind" : "half behind", is, s.engine.lastExportLoudness);
        CHECK (std::abs (is + 23.0) < 0.15);
        CHECK (std::abs (s.engine.lastExportLoudness - is) < 0.15);
    }
}

TEST ("audio UAT, part two: a stereo sound in a surround song keeps its two sides, and one the same on both sides is a point as it was (27)")
{
    PluginManager plugins;
    Engine engine (plugins);
    const auto home = folder ("surround-sides");
    const auto both = tone (1000, 48000, 1, 0.5);
    auto left = both, turned = both;
    left.clear (1, 0, left.getNumSamples());
    turned.applyGain (1, 0, turned.getNumSamples(), -1.0f);
    // Each speaker's level, and all of them together.
    const auto levels = [&] (const Buffer& b, SurroundFormat f, double pan, double fb, bool mono, double& all)
    {
        Project p; p.surround = f;
        const Id t = put (p, "S", save (b, 48000, home.getChildFile ("s.wav")));
        p.track (t)->pan = pan; p.track (t)->frontBack = fb; p.track (t)->mono = mono;
        Engine own (plugins);
        String error; const auto out = home.getChildFile ("o.wav");
        CHECK (own.render (p, home, out, plain (1), {}, error));
        const auto x = load (out);
        std::vector<double> v; double power = 0;
        for (int ch = 0; ch < x.getNumChannels(); ++ch) { v.push_back (std::pow (10, heard (x.getReadPointer (ch), 4800, 43200, 1000, 48000, 0.5).level / 20)); power += v.back() * v.back(); }
        all = 10 * std::log10 (power + 1e-12);
        std::printf ("    %s:", surround::name (f)); for (const double x2 : v) std::printf (" %.3f", x2); std::printf ("  (all %.2f dB)\n", all);
        return v;
    };
    double all = 0;
    for (const auto f : { SurroundFormat::Quad, SurroundFormat::Surround51, SurroundFormat::Surround71 })
    {
        // Ahead: out of the front left and right, as in a stereo song, and nowhere else.
        auto v = levels (left, f, 0, 1, false, all);
        CHECK (std::abs (all + 3.01) < 0.1);                 // each side as loud, beside the middle, as in stereo
        CHECK (v[0] > 0.70 && v[1] < 0.01);
        v = levels (turned, f, 0, 1, false, all);
        CHECK (std::abs (all) < 0.1);
        CHECK (v[0] > 0.70 && v[1] > 0.70);
        // Behind, its left is still on the left; at a side, neither goes.
        v = levels (left, f, 0, -1, false, all);
        CHECK (std::abs (all + 3.01) < 0.1);
        CHECK (v[f == SurroundFormat::Quad ? 2 : 4] > v[f == SurroundFormat::Quad ? 3 : 5] * 2);
        // (In 5.1 they're both partly in the left surround, where opposites take a little from each other.)
        v = levels (turned, f, -1, 0, false, all);
        CHECK (all > (f == SurroundFormat::Surround51 ? -3.6 : -3.1));
        // The same on both sides: a point, and with Mono on anything is.
        v = levels (both, f, 0, 1, false, all);
        CHECK (std::abs (all) < 0.1);
        if (f != SurroundFormat::Quad) CHECK (v[2] > 0.99);
        v = levels (left, f, 0, 1, true, all);
        CHECK (std::abs (all + 6.02) < 0.1);
        if (f != SurroundFormat::Quad) CHECK (v[2] > 0.49);
    }
}

namespace
{
struct Launcher
{
    explicit Launcher (const File& f, double beats = 4.0) { g.at (0, 0) = { "S", f.getFullPathName().toStdString(), beats, true }; }
    Id on (Project& p) const
    {
        const Id t = edit::addTrack (p, TrackKind::Launcher, "Loops");
        const auto text = launcher::toJson (g);
        p.device (p.track (t)->devices.front().id)->state = kf::base64::blockToText (text.data(), text.size()).toStdString();
        return t;
    }
    launcher::Grid g;
};
Buffer steady (double seconds, float at = 0.5f)
{
    Buffer b (2, (int) (seconds * 48000));
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (ch, i, at);
    return b;
}
// A track playing a steady sound through a gain that a modulator turns down, by up to 0.8.
Id modulated (Project& p, const File& sound, Modulator m)
{
    const Id t = put (p, "DC", sound), d = edit::addDevice (p, t, { "Kalibre", "test-param-gain", "Gain" }, DeviceRole::AudioFx);
    m.id = p.newId();
    m.targets = { { d, 0, -0.8, "Gain" } };
    p.track (t)->modulators.push_back (m);
    return t;
}
// How late the gain moves beside the shape it's told to follow, in samples, and how far off it is on the beat.
std::pair<int, double> lateBy (const float* x, int from, int to, LfoShape shape, double hz)
{
    double best = 1e9, there = 0;
    int late = 0;
    for (int lag = -64; lag <= 2400; lag += 4)
    {
        double sum = 0;
        int n = 0;
        for (int i = from; i < to; i += 7, ++n)
        {
            const double cycle = (i - lag) / 48000.0 * hz, v = modulation::lfoShape (shape, cycle - std::floor (cycle)) * 0.5 + 0.5, e = x[i] / 0.5 - (1.0 - 0.8 * v);
            sum += e * e;
        }
        if (sum / n < best) { best = sum / n; late = lag; }
        if (lag == 0) there = std::sqrt (sum / n);
    }
    return { late, there };
}
} // namespace

TEST ("audio UAT, part two: the Clip Launcher at another tempo adds nothing to its clips and loses nothing of them (28)")
{
    const auto home = folder ("launcher");
    PluginManager plugins;
    int made = 0;
    for (const double hz : { 1000.0, 5000.0, 10000.0, 14000.0 })
        for (const double bpm : { 120.0, 126.0, 90.0, 150.0 })
        {
            const auto f = save (tone (hz, 48000, 2, 0.5), 48000, home.getChildFile ("t" + String (++made) + ".wav"));
            Project p; p.tempo.setTempoAt (0, bpm);
            Launcher (f).on (p);
            Engine engine (plugins);
            String error; const auto out = home.getChildFile ("o.wav");
            CHECK (engine.render (p, home, out, plain (1), {}, error));
            const auto h = heard (load (out).getReadPointer (0), 4800, 48000, hz * bpm / 120, 48000, 0.5);
            std::printf ("    %5.0f Hz at %.0f: level %+.2f dB, added %.1f dB\n", hz, bpm, h.level, h.added);
            CHECK (std::abs (h.level) < 0.1);
            CHECK (h.added < -80);
        }
}

TEST ("audio UAT, part two: the Clip Launcher plays its clips' first hit when the song starts, live and exported; one switched on as it plays still comes in softly (29)")
{
    Studio s ("launcher-first");
    Buffer c (2, 96000);
    c.clear();
    for (int ch = 0; ch < 2; ++ch) for (int k = 0; k < 4; ++k) c.setSample (ch, k * 24000, 0.9f);
    const Id t = Launcher (save (c, 48000, s.home.getChildFile ("clicks.wav"))).on (s.c.project);
    s.ready();
    const auto x = exported (s, "out", plain (2));
    for (int k = 0; k < 4; ++k) CHECK (std::abs (x.getSample (0, k * 24000) - 0.9f) < 1.0e-4f);
    // Live, from the third beat, twice over.
    for (int k = 0; k < 2; ++k)
    {
        s.wire.clear();
        s.engine.locate (1.0); s.engine.play(); s.play (0.4, [] (int, long long) { return 0.0f; });
        CHECK (! s.wire.empty() && std::abs (s.wire[0] - 0.9f) < 1.0e-4f);
        s.engine.stop(); s.play (0.1, [] (int, long long) { return 0.0f; });
    }
    // Switched on in the middle of a steady sound: from nothing, not all at once.
    const auto dc = save (steady (2), 48000, s.home.getChildFile ("dc.wav"));
    auto* device = s.engine.deviceInstance (s.c.project.track (t)->devices.front().id);
    auto* launch = kfOf<ClipLauncherProcessor> (device);
    CHECK (launch != nullptr);
    if (launch == nullptr) return;
    auto g = launch->grid();
    g.at (0, 0) = { "D", dc.getFullPathName().toStdString(), 4.0, false };
    launch->setGrid (g);
    s.engine.locate (0); s.engine.play(); s.play (0.3, [] (int, long long) { return 0.0f; });
    g.at (0, 0).on = true;
    launch->setGrid (g);
    s.wire.clear();
    s.play (0.1, [] (int, long long) { return 0.0f; });
    s.engine.stop();
    float most = std::abs (s.wire[0]);
    for (size_t i = 1; i < s.wire.size(); ++i) most = std::max (most, std::abs (s.wire[i] - s.wire[i - 1]));
    CHECK (most < 0.01f && s.wire.back() > 0.49f);
}

TEST ("audio UAT, part two: a modulator in time with the song is where the song is, exported and live, whatever the buffer; an envelope starts on its note (30)")
{
    PluginManager plugins;
    const auto home = folder ("modulators");
    const auto dc = save (steady (3), 48000, home.getChildFile ("dc.wav"));
    for (const auto shape : { LfoShape::Sine, LfoShape::Square })
        for (const double beats : { 1.0, 0.25 })
        {
            Project p;
            Modulator m; m.kind = ModKind::Lfo; m.shape = shape; m.sync = true; m.syncBeats = beats; m.bipolar = false;
            modulated (p, dc, m);
            Engine engine (plugins);
            String error; const auto out = home.getChildFile ("m.wav");
            CHECK (engine.render (p, home, out, plain (2), {}, error));
            const auto [late, off] = lateBy (load (out).getReadPointer (0), 24000, 72000, shape, 2.0 / beats);
            std::printf ("    %s every %.2f beats: %d samples late, off by %.4f\n", shape == LfoShape::Sine ? "a sine" : "a square", beats, late, off);
            CHECK (std::abs (late) <= 16);
            if (shape == LfoShape::Sine) CHECK (off < 0.01);
        }
    for (const int size : { 64, 2048 })
    {
        Studio s ("mod-live", 48000, size);
        Modulator m; m.sync = true; m.syncBeats = 0.5; m.bipolar = false;
        modulated (s.c.project, dc, m);
        s.ready(); s.engine.locate (0); s.engine.play(); s.play (2, [] (int, long long) { return 0.0f; }); s.engine.stop();
        const auto [late, off] = lateBy (s.wire.data(), 24000, 72000, LfoShape::Sine, 4.0);
        std::printf ("    live, buffers of %d: %d samples late, off by %.4f\n", size, late, off);
        CHECK (std::abs (late) <= 16 && off < 0.01);
    }
    for (const int at : { 12300, 12500, 12700 })
    {
        Project p;
        Modulator m; m.kind = ModKind::Adsr; m.attack = 0.0001; m.sustain = 1; m.decay = 0.0001;
        const Id t = modulated (p, dc, m);
        const Id mc = edit::addMidiClip (p, t, 0, PPQ * 4);
        Note n; n.start = p.tempo.tickAt (at / 48000.0); n.length = PPQ; n.pitch = 60;
        edit::addNote (p, mc, n);
        const int note = (int) std::lround (p.tempo.secondsAt (n.start) * 48000);
        Engine engine (plugins);
        String error; const auto out = home.getChildFile ("e.wav");
        CHECK (engine.render (p, home, out, plain (1), {}, error));
        const auto y = load (out);
        int began = -1, there = -1;
        for (int i = 100; i < y.getNumSamples(); ++i) { if (began < 0 && y.getSample (0, i) < 0.499f) began = i; if (there < 0 && y.getSample (0, i) < 0.105f) there = i; }
        std::printf ("    an envelope on a note at %d: moves from %d, there at %d\n", note, began, there);
        CHECK (began >= note && began <= note + 32);
        CHECK (there >= began && there <= note + 48);
    }
}

TEST ("audio UAT, part two: two exports of a song with a modulator are the same to the bit, by chance too, wherever its knob was left (31)")
{
    PluginManager plugins;
    const auto home = folder ("modulators");
    const auto dc = save (steady (3), 48000, home.getChildFile ("dc.wav"));
    for (const auto shape : { LfoShape::Sine, LfoShape::Square, LfoShape::SampleAndHold })
        for (const bool sync : { true, false })
        {
            Project p;
            Modulator m; m.kind = ModKind::Lfo; m.shape = shape; m.sync = sync; m.syncBeats = 0.25; m.rateHz = 7; m.bipolar = false;
            modulated (p, dc, m);
            Engine engine (plugins);
            String error; Buffer got[2];
            for (int k = 0; k < 2; ++k)
            {
                const auto out = home.getChildFile ("m.wav");
                CHECK (engine.render (p, home, out, plain (k == 0 ? 1.93 : 2), {}, error));   // ending elsewhere
                got[k] = load (out);
            }
            const double off = apart (got[0], got[1]);
            std::printf ("    shape %d, %s: apart by %.1f dB\n", (int) shape, sync ? "in time" : "free", off);
            CHECK (off < -200);
            CHECK (got[0].getMagnitude (0, 0, got[0].getNumSamples()) > 0.2f);
            if (shape == LfoShape::SampleAndHold)   // by chance, but not the same value again and again
            {
                int changes = 0;
                for (int i = 1; i < got[1].getNumSamples(); ++i) if (std::abs (got[1].getSample (0, i) - got[1].getSample (0, i - 1)) > 0.001f) ++changes;
                CHECK (changes >= 8);
            }
        }
}

TEST ("audio UAT, part two: Several at Once says when a mix clips, and when it's at another rate than the song's (32)")
{
    Studio s ("batch");
    s.home.getChildFile ("out").deleteRecursively();
    for (const char* name : { "One", "Two" }) put (s.c.project, name, save (tone (440, 48000, 1, 0.9), 48000, s.home.getChildFile ("t.wav")));
    s.c.project.sampleRate = 44100;
    s.ready();
    Controller::Batch b;
    b.mixWav = true; b.mixMp3 = false; b.ringOut = false; b.midi = true;
    CHECK (s.c.exportBatch (s.home.getChildFile ("out"), b));
    std::printf ("    %s\n", s.c.message.toRawUTF8());
    CHECK (s.c.message.contains ("clips"));
    CHECK (s.c.message.contains ("kHz"));
    CHECK (s.c.message.contains ("Exported 2 things"));
    // Nothing to say when there's nothing wrong.
    for (auto& t : s.c.project.tracks) t.volumeDb = -20;
    s.c.project.sampleRate = 48000;
    s.c.refresh(); settle();
    CHECK (s.c.exportBatch (s.home.getChildFile ("out"), b));
    CHECK (! s.c.message.contains ("clips") && ! s.c.message.contains ("kHz"));
}

TEST ("audio UAT, part two: a preview with Sync comes in on the beat as it's heard, whenever it's ready and whatever the plug-ins' delay (33)")
{
    for (const int latency : { 0, 2000 })
    {
        Studio s ("preview-sync");
        PreviewPlayer pp (s.engine);
        pp.audioDeviceAboutToStart (&s.card);
        Buffer hit (2, 24000);
        hit.clear();
        for (int ch = 0; ch < 2; ++ch) hit.setSample (ch, 0, 0.9f);
        library::Item it; it.kind = library::Kind::Audio; it.path = save (hit, 48000, s.home.getChildFile ("hit.wav")).getFullPathName().toStdString();
        const Id t = put (s.c.project, "Noise", save (noise (20, 48000, 0.1f, 51), 48000, s.home.getChildFile ("noise.wav")));
        if (latency > 0) edit::addDevice (s.c.project, t, { "Kalibre", "test-latency:" + std::to_string (latency), "Late" }, DeviceRole::AudioFx);
        s.ready(); s.engine.locate (0.1); s.engine.play();
        pp.nextBeat = [&] { return s.engine.secondsToNextBeat(); };
        // The card's block: the song's, then the preview's.
        const auto block = [&] (std::vector<float>* into)
        {
            Buffer b (2, 512);
            const float* ins[] { nullptr, nullptr }; float* outs[] { b.getWritePointer (0), b.getWritePointer (1) };
            const double at = s.engine.position();
            s.engine.audioDeviceIOCallback (ins, 0, outs, 2, 512);
            b.clear();
            pp.audioDeviceIOCallback (nullptr, 0, outs, 2, 512);
            if (into != nullptr) for (int i = 0; i < 512; ++i) into->push_back (b.getSample (0, i));
            return at;
        };
        for (const int waited : { 0, 1, 7 })
        {
            pp.play (it, true, 120);
            for (int i = 0; i < 100 && pp.soundLength() != 24000; ++i) settle (5);
            for (int k = 0; k < waited; ++k)
            {
                Buffer b (2, 512); const float* ins[] { nullptr, nullptr }; float* outs[] { b.getWritePointer (0), b.getWritePointer (1) };
                s.engine.audioDeviceIOCallback (ins, 0, outs, 2, 512);
            }
            std::vector<float> got;
            const double at = block (&got);
            for (int k = 0; k < 55; ++k) block (&got);
            int first = -1;
            for (size_t i = 0; i < got.size(); ++i) if (got[i] > 0.3f) { first = (int) i; break; }
            const double when = (at + first / 48000.0 - latency / 48000.0) * 2.0, off = (when - std::round (when)) * 24000.0;
            std::printf ("    plug-ins %d late, %d blocks on: %.1f samples from a beat\n", latency, waited, off);
            CHECK (first >= 0 && std::abs (off) <= 1.0);
            pp.stop(); settle();
            for (int k = 0; k < 4; ++k) block (nullptr);
        }
        s.engine.stop();
    }
}

TEST ("audio UAT, part two: a sound stopped in the browser, or changed for another, doesn't click (34)")
{
    Studio s ("preview-stop");
    PreviewPlayer pp (s.engine);
    pp.audioDeviceAboutToStart (&s.card);
    std::vector<float> got;
    const auto run = [&] (int blocks)
    {
        Buffer b (2, 512);
        for (int k = 0; k < blocks; ++k) { float* outs[] { b.getWritePointer (0), b.getWritePointer (1) }; pp.audioDeviceIOCallback (nullptr, 0, outs, 2, 512); for (int i = 0; i < 512; ++i) got.push_back (b.getSample (0, i)); }
    };
    const auto sharpest = [&] { float most = 0; for (size_t i = 1; i < got.size(); ++i) most = std::max (most, std::abs (got[i] - got[i - 1])); return most; };
    library::Item one, two;
    one.kind = two.kind = library::Kind::Audio;
    one.path = save (tone (50, 48000, 2, 0.9), 48000, s.home.getChildFile ("low.wav")).getFullPathName().toStdString();
    two.path = save (tone (70, 48000, 1.5, 0.9), 48000, s.home.getChildFile ("other.wav")).getFullPathName().toStdString();
    const auto started = [&] (int length) { for (int i = 0; i < 200 && pp.soundLength() != length; ++i) settle (5); };
    pp.play (one, false, 120); started (96000); run (4); pp.stop(); run (4);
    std::printf ("    stopped: at most %.4f from one sample to the next\n", sharpest());
    CHECK (sharpest() < 0.01f);
    CHECK (std::abs (got.back()) < 1.0e-6f);
    pp.play (one, false, 120); started (96000); run (4); pp.play (two, false, 120); started (72000); run (8);
    std::printf ("    another chosen: at most %.4f\n", sharpest());
    CHECK (sharpest() < 0.02f);
    // Sync switched while it plays: carried on in the middle of the new one.
    pp.remake (one, false, 120); started (96000); run (8);
    std::printf ("    made again while it plays: at most %.4f\n", sharpest());
    CHECK (sharpest() < 0.02f);
    pp.stop(); run (2);
}

//==============================================================================
// What the comparison with Fender Studio Pro found (docs/uat/2026-12-24-studio-pro; decision 0229).
TEST ("beside Studio Pro 24 December: exporting a DAWproject says the song's sample rate, as the file can't")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const auto dir = folder ("Rate said");
    c.project = Project();
    c.file = dir.getChildFile ("Song.kalibre");
    c.project.sampleRate = 48000;
    for (const auto to : { dawproject::Program::cubase, dawproject::Program::others })
    {
        CHECK (c.exportDawProject (dir.getChildFile ("Song.dawproject"), to));
        std::printf ("    %s\n", c.message.toRawUTF8());
        CHECK (c.message.contains ("48 kHz"));
    }
}

TEST ("beside Studio Pro 24 December: a mix that clips and is at another rate than the song's says both")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const auto dir = folder ("Both said");
    c.project = Project();
    c.file = dir.getChildFile ("Song.kalibre");
    Buffer b (2, 24000);
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (ch, i, (float) (1.9 * std::sin (tau * 440 * i / 48000.0)));
    const auto f = save (b, 48000, dir.getChildFile ("Loud.wav"));
    auto& t = c.project.tracks.emplace_back();
    t.id = c.project.newId();
    t.name = "Loud";
    Clip clip;
    clip.id = c.project.newId();
    clip.kind = Clip::Kind::Audio;
    clip.length = PPQ;
    clip.audio.file = f.getFullPathName().toStdString();
    clip.audio.sourceLength = 0.5;
    clip.audio.fileSampleRate = 48000;
    clip.audio.fileChannels = 2;
    t.clips().push_back (clip);
    c.refresh();
    c.project.sampleRate = engine.sampleRate() == 96000 ? 48000 : 96000;
    CHECK (c.exportAudio (dir.getChildFile ("Mix.wav"), {}, false));
    std::printf ("    %s\n", c.message.toRawUTF8());
    CHECK (c.message.contains ("it clips"));
    CHECK (c.message.contains ("the song's own is"));
}

TEST ("beside Studio Pro 24 December: the Export Queue's words are all there, however long, on lines as wide as its window")
{
    const String note = "wav 24: Exported 1 Nulls 48 - wav 24.wav, but it clips: its loudest moment is 6.0 dB over full scale. Turn the master down, or export at 32-bit float. It's at 44.1 kHz, the audio device's rate; the song's own is 48 kHz.";
    kal::testing::TheLook look;
    const auto font = kf::ui::look()->questionStyle().message;
    std::function<void (kf::ui::View&, kf::draw::Canvas&)> paintAll = [&] (kf::ui::View& v, kf::draw::Canvas& to) { v.paint (to); for (auto* c : v.children()) paintAll (*c, to); };
    kf::ui::QuestionView w (orchestra::exportNotesWindow ({ note, "short" }), 1440.0f, 900.0f);
    kf::draw::List list;
    paintAll (w, list);
    String said;
    int lines = 0;
    for (const auto& x : list.texts)
    {
        if (x.text.contains ("The exports are done")) continue;
        said << x.text << " ";
        ++lines;
        CHECK (kf::draw::measurer().layOut (x.text, font).width <= 560.0f);
    }
    std::printf ("    %d lines: %s\n", lines, said.toRawUTF8());
    CHECK (said.contains ("the song's own is"));
    CHECK (said.contains ("short"));
    CHECK (lines >= 4);
}

#if KF_MAC || KF_WINDOWS
// Only asked, never opened: nothing on the computer is changed.
TEST ("beside Studio Pro 24 December: a sound card not opened yet says the rate it's at, so a first start leaves the computer's as it is")
{
    for (auto& type : owndevices::makeTypes())
    {
        type->scanForDevices();
        for (const auto& name : type->getDeviceNames (false))
        {
            auto card = type->createDevice (name, {});
            CHECK (card != nullptr);
            if (card == nullptr) continue;
            const auto rates = card->getAvailableSampleRates();
            std::printf ("    %s: %.0f\n", name.toRawUTF8(), card->getCurrentSampleRate());
            CHECK (rates.empty() || card->getCurrentSampleRate() > 0);
        }
    }
}
#endif
