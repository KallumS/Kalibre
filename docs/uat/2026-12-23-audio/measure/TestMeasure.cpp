// To run it again: copy it to Tests/App, add it to cmake/App.cmake beside TestTrackHelpers.cpp, build KalibreAppTests, and run
//   KALIBRE_FOLDERS=<a scratch folder> build/KalibreAppTests_artefacts/Debug/KalibreAppTests "measure "
// Its files are in the temporary folder's KalibreAppTests/KalibreMeasure, for ffmpeg. Take it out again after: it checks nothing.
//
// The second part of the audio UAT of 23 December: recording, surround, modulators, Several at Once,
// the Clip Launcher and the browser's preview, measured. It prints; it judges nothing.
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
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreMeasure").getChildFile (name);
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
        for (int b = 0; b < (int) std::ceil (seconds * card.rate / n); ++b)
        {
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
} // namespace

TEST ("measure recording: what's in the file, where the take is put, at other rates and buffers")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
        for (const int size : { 32, 512, 1024 })
        {
            Studio s ("rec-exact", rate, size);
            const Id t = s.mic();
            s.ready();
            kf::Random r (5);
            std::vector<float> sent;
            s.c.record();
            s.play (1.0, [&] (int ch, long long at) { if (ch == 0) { sent.push_back ((r.nextFloat() * 2 - 1) * (at % 1000 == 0 ? 1.9f : 0.9f)); return sent.back(); } return -sent.back() * 0.5f; });
            s.c.stop();
            settle();
            auto* k = take (s, t);
            if (! k) { std::printf ("    %g/%d: nothing recorded: %s\n", rate, size, s.c.message.toRawUTF8()); continue; }
            const auto got = load (File (String (k->audio.file)));
            double worst = 0; for (int i = 0; i < std::min (got.getNumSamples(), (int) sent.size()); ++i) worst = std::max ({ worst, (double) std::abs (got.getSample (0, i) - sent[(size_t) i]), (double) std::abs (got.getSample (1, i) + sent[(size_t) i] * 0.5f) });
            std::printf ("    %g Hz, %d: %d frames of %d sent; start tick %lld, source start %g s, file rate %g; apart %.1f dB\n", rate, size, got.getNumSamples(), (int) sent.size(), (long long) k->start, k->audio.sourceStart, k->audio.fileSampleRate, dB (worst));
        }
}

TEST ("measure recording: a click track played out and recorded back in through a cable, where it lands")
{
    struct Way { const char* name; int out, in, size; int latency; bool monitor; };
    for (const auto& w : { Way { "no delays", 0, 0, 512, 0, false }, Way { "a card: 256 out, 256 in", 256, 256, 256, 0, false }, Way { "a card: 700 out, 500 in", 700, 500, 512, 0, false },
                           Way { "the same, a plug-in 2000 late elsewhere", 700, 500, 512, 2000, false } })
    {
        Studio s ("rec-cable", 48000, w.size, w.out, w.in);
        Buffer clicks (2, 48000 * 3);
        clicks.clear();
        for (int i = 12000; i < clicks.getNumSamples(); i += 24000) for (int ch = 0; ch < 2; ++ch) clicks.setSample (ch, i, 0.9f);
        put (s.c.project, "Clicks", save (clicks, 48000, s.home.getChildFile ("clicks.wav")));
        if (w.latency > 0)
        {
            const Id other = put (s.c.project, "Late", save (Buffer (noise (3, 48000, 0.0001f, 3)), 48000, s.home.getChildFile ("quiet.wav")));
            edit::addDevice (s.c.project, other, { "Kalibre", "test-latency:" + std::to_string (w.latency), "Late" }, DeviceRole::AudioFx);
        }
        const Id t = s.mic();
        s.ready();
        s.c.record();
        s.play (2.6);
        s.c.stop();
        settle();
        auto* k = take (s, t);
        if (! k) { std::printf ("    %s: nothing recorded: %s\n", w.name, s.c.message.toRawUTF8()); continue; }
        const auto got = load (File (String (k->audio.file)));
        const auto heardIn = clicksIn (got);
        std::printf ("    %s: graph %d late; clip at %.6f s, source start %.6f s;", w.name, s.engine.latencySamples(), s.c.project.tempo.secondsAt (k->start), k->audio.sourceStart);
        for (size_t i = 0; i < heardIn.size(); ++i)
        {
            const double at = s.c.project.tempo.secondsAt (k->start) + heardIn[i] / 48000.0 - k->audio.sourceStart;
            std::printf (" click %zu %+.2f ms", i + 1, (at - 0.25 - 0.5 * (double) i) * 1000.0);
        }
        std::printf ("\n");
    }
}

TEST ("measure recording: loops, punch, a count-in, from the middle, with tempo changes")
{
    // The input says where the song is: sample number since playing began.
    const auto says = [] (int, long long at) { return (float) ((double) at / 1.0e6); };
    const auto look = [] (Studio& s, const char* name, Id t, double expectAt)
    {
        for (auto& cl : s.c.project.track (t)->clips())
        {
            const auto got = load (File (String (cl.audio.file)));
            const int i = std::min (got.getNumSamples() - 1, (int) std::lround (cl.audio.sourceStart * 48000));
            std::printf ("    %s: clip %.5f to %.5f s, its first sample was sent %.0f samples after play (expected %.0f)\n", name, s.c.project.tempo.secondsAt (cl.start), s.c.project.tempo.secondsAt (cl.end()), got.getSample (0, i) * 1.0e6, expectAt);
        }
        std::printf ("      takes %zu; said: %s\n", s.c.project.track (t)->version().takes.size(), s.c.message.toRawUTF8());
    };
    {
        Studio s ("rec-middle"); const Id t = s.mic(); s.c.project.tempo.setTempoAt (0, 97); s.ready();
        s.c.cursor = PPQ * 3 + 77; s.engine.locate (s.c.project.tempo.secondsAt (s.c.cursor));
        s.c.record(); s.play (1.0, says); s.c.stop(); settle(); look (s, "from beat 3 and a bit, 97 BPM", t, 0);
    }
    {
        Studio s ("rec-loop"); const Id t = s.mic(); s.c.project.loop = { PPQ, PPQ * 3, true }; s.ready();
        s.c.cursor = PPQ; s.engine.locate (0.5);
        s.c.record(); s.play (3.5, says); s.c.stop(); settle(); look (s, "a loop of 1 s, 3.5 times", t, 0);
        for (auto& k : s.c.project.track (t)->version().takes) for (auto& cl : k.clips) std::printf ("      a take: %.5f to %.5f s, from %.5f s in the file (whole loops: %.5f)\n", s.c.project.tempo.secondsAt (cl.start), s.c.project.tempo.secondsAt (cl.end()), cl.audio.sourceStart, cl.audio.sourceStart);
    }
    {
        Studio s ("rec-punch"); const Id t = s.mic(); s.c.project.punch = { PPQ, PPQ * 2, true }; s.ready();
        s.c.record(); s.play (1.5, says); s.c.stop(); settle(); look (s, "punched in at 0.5 s, out at 1 s", t, 24000);
    }
    {
        Studio s ("rec-count"); const Id t = s.mic(); s.ready(); s.engine.setCountIn (1.001);
        s.c.cursor = PPQ * 2; s.engine.locate (1.0);
        s.c.record(); s.play (2.5, says); s.c.stop(); settle(); look (s, "after a count-in of 1.001 s", t, 48048);
    }
}

TEST ("measure recording: a Summing track's recording of the master beside the export, Capture Audio, and monitoring")
{
    for (const int latency : { 0, 1000 })
    {
        Studio s ("rec-sum");
        const Id t = put (s.c.project, "Noise", save (noise (2, 48000, 0.4f, 11), 48000, s.home.getChildFile ("noise.wav")));
        if (latency > 0) edit::addDevice (s.c.project, t, { "Kalibre", "test-latency:1000", "Late" }, DeviceRole::AudioFx);
        const Id sum = edit::addTrack (s.c.project, TrackKind::Summing, "Sum");
        s.c.project.track (sum)->armed = true;
        s.ready();
        s.c.record(); s.play (1.5, [] (int, long long) { return 0.0f; }); s.c.stop(); settle();
        auto* k = take (s, sum);
        if (! k) { std::printf ("    summing: nothing: %s\n", s.c.message.toRawUTF8()); continue; }
        const auto got = load (File (String (k->audio.file)));
        const auto from = load (s.home.getChildFile ("noise.wav"));
        const int lead = (int) std::lround (k->audio.sourceStart * 48000), at = (int) std::lround (s.c.project.tempo.secondsAt (k->start) * 48000);
        double worst = 0; for (int i = 0; i < 48000; ++i) worst = std::max (worst, (double) std::abs (got.getSample (0, lead + i) - from.getSample (0, at + i)));
        std::printf ("    a Summing track, %d late: clip at sample %d, from %d in its file: apart from the song %.1f dB\n", latency, at, lead, dB (worst));
    }
}

TEST ("measure surround: each format's channels, a pan round the room, a stereo sound, the bus, dither")
{
    PluginManager plugins;
    Engine engine (plugins);
    const auto home = folder ("surround");
    const auto one = save (tone (1000, 48000, 1.0, 0.5), 48000, home.getChildFile ("tone.wav"));
    Buffer wide = tone (1000, 48000, 1.0, 0.5);
    wide.applyGain (1, 0, wide.getNumSamples(), -1.0f);
    const auto sides = save (wide, 48000, home.getChildFile ("sides.wav"));
    Buffer left = tone (1000, 48000, 1.0, 0.5);
    left.clear (1, 0, left.getNumSamples());
    const auto leftOnly = save (left, 48000, home.getChildFile ("left.wav"));
    Engine::RenderOptions o; o.start = 0; o.end = 1; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto levels = [&] (const Project& p, const char* name, const char* format = "wav")
    {
        String error; o.format = format;
        const auto out = home.getChildFile (String (name) + "." + format);
        if (! engine.render (p, home, out, o, {}, error)) { std::printf ("    %s: %s\n", name, error.toRawUTF8()); return; }
        const auto b = load (out);
        double power = 0; std::printf ("    %-34s %d ch:", name, b.getNumChannels());
        for (int ch = 0; ch < b.getNumChannels(); ++ch) { const auto h = heard (b.getReadPointer (ch), 4800, 43200, 1000, 48000, 0.5); power += std::pow (10, h.level / 10); std::printf (" %6.1f", std::max (h.level, -99.0)); }
        std::printf ("  (all %.2f dB)\n", 10 * std::log10 (power + 1e-12));
    };
    for (const auto f : { SurroundFormat::Quad, SurroundFormat::Surround51, SurroundFormat::Surround71 })
    {
        Project p; p.surround = f; const Id t = put (p, "Tone", one); const std::string n = surround::name (f);
        for (const auto& [name, pan, fb] : std::vector<std::tuple<const char*, double, double>> { { "ahead", 0, 1 }, { "left ahead", -1, 1 }, { "left", -1, 0 }, { "left behind", -1, -1 }, { "behind", 0, -1 }, { "right", 1, 0 }, { "the middle of the room", 0, 0 } })
        { p.track (t)->pan = pan; p.track (t)->frontBack = fb; levels (p, (n + " " + name).c_str()); }
    }
    for (const auto f : { SurroundFormat::Stereo, SurroundFormat::Surround51 })
    {
        const std::string n = surround::name (f);
        { Project p; p.surround = f; put (p, "L", leftOnly); levels (p, (n + ", a sound only on its left").c_str()); }
        { Project p; p.surround = f; put (p, "S", sides); levels (p, (n + ", sides turned over").c_str()); }
    }
    // Through a folder and a return, and what the format changes for the files.
    for (const char* format : { "wav", "aiff", "flac", "mp3" }) { Project p; p.surround = SurroundFormat::Surround51; put (p, "T", one); o.bitDepth = 24; levels (p, (std::string ("5.1 ahead, as ") + format).c_str(), format); }
    o.bitDepth = 32;
    { Project p; p.surround = SurroundFormat::Surround51; const Id t = put (p, "T", one); p.track (t)->pan = -1; p.track (t)->frontBack = -0.5; p.master.volumeDb = -6; levels (p, "5.1 behind left, master -6"); }
    { Project p; p.surround = SurroundFormat::Surround51; const Id t = put (p, "T", one); p.track (t)->pan = -1; p.track (t)->frontBack = -0.5; edit::addDevice (p, p.master.id, { "Kalibre", "test-gain:-6", "Gain" }, DeviceRole::AudioFx); levels (p, "5.1 behind left, a -6 dB plug-in on the master"); }
    { Project p; p.surround = SurroundFormat::Surround51; const Id t = put (p, "T", one); p.track (t)->pan = -1; p.track (t)->frontBack = -0.5; const Id bus = edit::addTrack (p, TrackKind::Folder, "Folder"); p.track (t)->parent = bus; p.track (bus)->volumeDb = -6; levels (p, "5.1 behind left, in a folder at -6"); }
}

TEST ("measure surround: the master's plug-in 1000 late, every channel together?; loudness of a mix that's behind; frozen and bounced")
{
    Studio s ("surround-2");
    const auto one = save (noise (4, 48000, 0.5f, 21, true), 48000, s.home.getChildFile ("noise.wav"));
    s.c.project.surround = SurroundFormat::Surround51;
    const Id a = put (s.c.project, "Ahead", one), b = put (s.c.project, "Behind", one);
    s.c.project.track (a)->pan = -0.5774; s.c.project.track (a)->frontBack = 1;      // exactly at the left speaker
    s.c.project.track (b)->pan = -0.9397; s.c.project.track (b)->frontBack = -0.3420; // exactly at the left surround
    const Id late = edit::addDevice (s.c.project, s.c.project.master.id, { "Kalibre", "test-latency:1000", "Late" }, DeviceRole::AudioFx);
    s.ready();
    Engine::RenderOptions o; o.start = 0; o.end = 4; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = s.home.getChildFile ("late.wav");
    CHECK (s.c.exportAudio (out, o, false));
    const auto from = load (one);
    auto got = load (out);
    const auto lagOf = [&] (int ch) { double best = 0; int lag = 0; for (int l = -2100; l <= 2100; ++l) { double sum = 0; for (int i = 5000; i < 9000; ++i) if (i + l >= 0) sum += from.getSample (0, i) * got.getSample (ch, i + l); if (std::abs (sum) > std::abs (best)) { best = sum; lag = l; } } return lag; };
    std::printf ("    a plug-in 1000 late on the master: left %d late, left surround %d late\n", lagOf (0), lagOf (4));
    s.c.apply ("x", [late] (Project& p) { edit::removeDevice (p, late); }); settle();
    // To -23 LUFS: with everything, and with only what's behind. (ffmpeg says how loud they are.)
    for (const int only : { 0, 1 })
    {
        s.c.project.track (a)->mute = only == 1; s.c.refresh(); settle();
        o.loudnessTarget = -23; const auto f = s.home.getChildFile (only ? "loud-behind.wav" : "loud-both.wav");
        s.c.exportAudio (f, o, false); std::printf ("    %s: Kalibre says %.2f LUFS\n", f.getFileName().toRawUTF8(), s.engine.lastExportLoudness);
    }
    o.loudnessTarget = 0; s.c.project.track (a)->mute = false; s.c.refresh(); settle();
    const auto before = s.home.getChildFile ("before.wav"), after = s.home.getChildFile ("after.wav"); s.c.exportAudio (before, o, false);
    s.c.freeze (b, true); settle (200); s.c.exportAudio (after, o, false);
    const auto x = load (before), y = load (after);
    std::printf ("    frozen (%s): apart by %.1f dB;", s.c.project.track (b)->frozen ? "yes" : "no", apart (x, y));
    for (int ch = 0; ch < 6; ++ch) std::printf (" %.1f/%.1f", dB (x.getMagnitude (ch, 0, x.getNumSamples())), dB (y.getMagnitude (ch, 0, y.getNumSamples())));
    std::printf ("\n");
}

TEST ("measure modulators: how late, how smooth, the same twice, frozen the same, each kind")
{
    PluginManager plugins;
    Engine engine (plugins);
    const auto home = folder ("mod");
    Buffer ones (2, 48000 * 4); for (int c = 0; c < 2; ++c) for (int i = 0; i < ones.getNumSamples(); ++i) ones.setSample (c, i, 0.5f);
    const auto dc = save (ones, 48000, home.getChildFile ("dc.wav"));
    for (const auto shape : { LfoShape::Sine, LfoShape::Square, LfoShape::SampleAndHold })
        for (const double beats : { 1.0, 0.25 })
            for (const bool sync : { true, false })
            {
                Project p; const Id t = put (p, "DC", dc); const Id d = edit::addDevice (p, t, { "Kalibre", "test-param-gain", "Gain" }, DeviceRole::AudioFx);
                Modulator m; m.id = p.newId(); m.kind = ModKind::Lfo; m.shape = shape; m.sync = sync; m.syncBeats = beats; m.rateHz = 2.0 / beats; m.bipolar = false; m.targets = { { d, 0, -0.8, "Gain" } };
                p.track (t)->modulators.push_back (m);
                Engine::RenderOptions o; o.start = 0; o.end = 4; o.tail = 0; o.dither = false; o.bitDepth = 32; String error;
                Engine engine (plugins); Buffer got[2]; for (int k = 0; k < 2; ++k) { const auto f = home.getChildFile ("m.wav"); CHECK (engine.render (p, home, f, o, {}, error)); got[k] = load (f); }
                // Beside what the shape says, at the best shift.
                const double freq = 2.0 / beats; double best = 1e9; int late = 0; double worstAt0 = 0;
                if (shape != LfoShape::SampleAndHold)
                    for (int lag = -64; lag <= 1100; lag += 4)
                    {
                        double sum = 0; int n = 0;
                        for (int i = 24000; i < 72000; i += 7) { const double v = modulation::lfoShape (shape, std::fmod ((i - lag) / 48000.0 * freq, 1.0)) * 0.5 + 0.5; const double e = got[0].getSample (0, i) / 0.5 - (1.0 - 0.8 * v); sum += e * e; ++n; }
                        if (sum / n < best) { best = sum / n; late = lag; }
                        if (lag == 0) worstAt0 = std::sqrt (sum / n);
                    }
                std::printf ("    shape %d, %s, every %.2f beat: %d samples late (%.1f ms), off by %.4f of the gain where it should be; exported twice, apart %.1f dB in the first 11 ms, %.1f after\n", (int) shape, sync ? "in time" : "free", beats, late, late / 48.0, worstAt0, apart (got[0], got[1], 0, 0, 513), apart (got[0], got[1], 0, 1024));
            }
}

TEST ("measure modulators: played live at other buffers, beside the export")
{
    for (const int size : { 32, 128, 512, 2048 })
    {
        Studio s ("mod-live", 48000, size);
        Buffer ones (2, 48000 * 3); for (int c = 0; c < 2; ++c) for (int i = 0; i < ones.getNumSamples(); ++i) ones.setSample (c, i, 0.5f);
        const Id t = put (s.c.project, "DC", save (ones, 48000, s.home.getChildFile ("dc.wav"))); const Id d = edit::addDevice (s.c.project, t, { "Kalibre", "test-param-gain", "Gain" }, DeviceRole::AudioFx);
        Modulator m; m.id = s.c.project.newId(); m.syncBeats = 0.5; m.bipolar = false; m.targets = { { d, 0, -0.8, "Gain" } }; s.c.project.track (t)->modulators.push_back (m);
        s.ready(); s.engine.locate (0); s.engine.play(); s.play (2.0, [] (int, long long) { return 0.0f; }); s.engine.stop();
        double best = 1e9; int late = 0;
        for (int lag = -64; lag <= 4200; lag += 4) { double sum = 0; for (int i = 24000; i < 72000; i += 7) { const double v = std::sin (tau * (i - lag) / 48000.0 * 4.0) * 0.5 + 0.5, e = s.wire[(size_t) i] / 0.5 - (1.0 - 0.8 * v); sum += e * e; } if (sum < best) { best = sum; late = lag; } }
        std::printf ("    live, buffers of %d: the LFO's %d samples late (%.1f ms)\n", size, late, late / 48.0);
    }
}

TEST ("measure Several at Once: each file beside the one made by itself")
{
    Studio s ("batch");
    s.home.getChildFile ("out").deleteRecursively();
    put (s.c.project, "Noise", save (noise (3, 48000, 0.3f, 31), 48000, s.home.getChildFile ("n.wav")));
    put (s.c.project, "Tone", save (tone (440, 48000, 3, 0.9), 48000, s.home.getChildFile ("t.wav")));
    s.c.project.metadata.title = "Batch"; s.c.project.metadata.artist = "Me";
    s.ready();
    const auto out = s.home.getChildFile ("out"), alone = s.home.getChildFile ("alone"); alone.createDirectory();
    Controller::Batch b; b.stems = true; b.midi = true; b.loudness = -14; b.ringOut = false;
    std::printf ("    %s\n", s.c.exportBatch (out, b) ? "ok" : "not ok"); std::printf ("    said: %s\n", s.c.message.toRawUTF8());
    Engine::RenderOptions o; o.start = 0; o.end = s.c.project.tempo.secondsAt (s.c.project.songEnd()); o.tail = 0;
    s.c.exportAudio (alone.getChildFile ("Mix.wav"), o, false); std::printf ("    by itself it says: %s\n", s.c.message.toRawUTF8());
    o.format = "mp3"; s.c.exportAudio (alone.getChildFile ("Mix.mp3"), o, false);
    o.format = "wav"; o.loudnessTarget = -14; s.c.exportAudio (alone.getChildFile ("Loud.wav"), o, false);
    o.loudnessTarget = 0; s.c.exportAudio (alone.getChildFile ("S.wav"), o, true);
    for (const auto& f : out.findChildFiles (File::findFiles, true)) std::printf ("    %s (%lld bytes)\n", f.getRelativePathFrom (out).toRawUTF8(), (long long) f.getSize());
    std::printf ("    the mix apart by %.1f dB, the MP3 %.1f, at -14 %.1f\n", apart (load (out.getChildFile ("Song.wav")), load (alone.getChildFile ("Mix.wav"))), apart (load (out.getChildFile ("Song.mp3")), load (alone.getChildFile ("Mix.mp3"))), apart (load (out.getChildFile ("Song (-14 LUFS).wav")), load (alone.getChildFile ("Loud.wav"))));
}

namespace
{
struct Grid
{
    launcher::Grid g;
    Id on (Project& p) const
    {
        const Id t = edit::addTrack (p, TrackKind::Launcher, "Loops");
        const auto text = launcher::toJson (g);
        p.device (p.track (t)->devices.front().id)->state = kf::base64::blockToText (text.data(), text.size()).toStdString();
        return t;
    }
};
} // namespace

TEST ("measure the Clip Launcher: beside the same clip in the arrangement; its volume; other tempos; other rates; its seam")
{
    const auto home = folder ("launcher");
    PluginManager plugins;
    int made = 0;
    const auto named = [&] { return String ("s") + String (++made) + ".wav"; };
    Engine::RenderOptions o; o.start = 0; o.end = 2; o.tail = 0; o.dither = false; o.bitDepth = 32; String error;
    const auto render = [&] (const Project& p) { Engine engine (plugins); const auto f = home.getChildFile ("o.wav"); CHECK (engine.render (p, home, f, o, {}, error)); return load (f); };
    const auto n = save (noise (2, 48000, 0.4f, 41), 48000, home.getChildFile ("noise.wav"));   // 4 beats at 120
    {
        Project p; put (p, "Clip", n); const auto x = render (p);
        for (const double db : { 0.0, -6.0, 6.0 }) { Project q; Grid g; g.g.at (0, 0) = { "N", n.getFullPathName().toStdString(), 4.0, true }; g.g.at (0, 0).gainDb = db; g.on (q); auto y = render (q); y.applyGain ((float) std::pow (10, -db / 20)); std::printf ("    at %+.0f dB, apart from the clip by %.1f dB after its first 5 ms\n", db, apart (x, y, 0, 480)); }
    }
    for (const double hz : { 1000.0, 5000.0, 10000.0, 15000.0 })
        for (const double bpm : { 120.0, 126.0, 90.0, 160.0 })
        {
            const auto f = save (tone (hz, 48000, 2.0, 0.5), 48000, home.getChildFile (named()));
            Project q; q.tempo.setTempoAt (0, bpm); Grid g; g.g.at (0, 0) = { "T", f.getFullPathName().toStdString(), 4.0, true }; g.on (q); const auto y = render (q);
            const auto h = heard (y.getReadPointer (0), 4800, 48000, hz * bpm / 120, 48000, 0.5);
            std::printf ("    %5.0f Hz, song at %.0f: %.0f Hz, level %+.2f dB, added %.1f dB\n", hz, bpm, hz * bpm / 120, h.level, h.added);
        }
    // Its first moments, and starting in the middle of the song.
    {
        Buffer c (2, 96000); c.clear(); for (int ch = 0; ch < 2; ++ch) for (int k = 0; k < 4; ++k) c.setSample (ch, k * 24000, 0.9f);
        const auto f = save (c, 48000, home.getChildFile (named())); Project q; Grid g; g.g.at (0, 0) = { "C", f.getFullPathName().toStdString(), 4.0, true }; g.on (q); const auto y = render (q);
        std::printf ("    clicks on the beat:"); for (int k = 0; k < 4; ++k) std::printf (" %.3f", y.getSample (0, k * 24000)); std::printf (" (0.9 each)\n");
        q.tempo.setTempoAt (PPQ * 2, 150); const auto z = render (q); std::printf ("    with a tempo change at beat 2, at:"); for (const int at : clicksIn (z, 0.2f)) std::printf (" %d", at); std::printf (" (24000, 48000, 67200, 86400)\n");
    }
    for (const double rate : { 44100.0, 96000.0 })
    {
        const auto f = save (tone (5000, rate, 2.0, 0.5), rate, home.getChildFile (named())); Project q; Grid g; g.g.at (0, 0) = { "T", f.getFullPathName().toStdString(), 4.0, true }; g.on (q); const auto y = render (q); const auto h = heard (y.getReadPointer (0), 4800, 90000, 5000, 48000, 0.5);
        std::printf ("    a %.0f Hz file at its own tempo: 5 kHz level %+.3f dB, added %.1f dB\n", rate, h.level, h.added);
    }
    {
        o.end = 6; const auto f = save (tone (1000, 48000, 2.0, 0.5), 48000, home.getChildFile (named())); Project q; Grid g; g.g.at (0, 0) = { "T", f.getFullPathName().toStdString(), 4.0, true }; g.on (q); const auto y = render (q);
        const auto h = heard (y.getReadPointer (0), 4800, 280000, 1000, 48000, 0.5); std::printf ("    three times round, a whole number of cycles: added %.1f dB\n", h.added);
    }
}

TEST ("measure the browser's preview: its level, its sound, where it starts with Sync, its end and its stop")
{
    Studio s ("preview");
    PreviewPlayer pp (s.engine);
    pp.audioDeviceAboutToStart (&s.card);
    const auto run = [&] (int blocks, std::vector<float>& into)
    {
        Buffer b (2, 512);
        for (int k = 0; k < blocks; ++k) { float* outs[] { b.getWritePointer (0), b.getWritePointer (1) }; pp.audioDeviceIOCallback (nullptr, 0, outs, 2, 512); for (int i = 0; i < 512; ++i) into.push_back (b.getSample (0, i)); }
    };
    const auto n = save (noise (1, 48000, 0.5f, 51), 48000, s.home.getChildFile ("noise.wav"));
    library::Item it; it.path = n.getFullPathName().toStdString(); it.kind = library::Kind::Audio;
    pp.play (it, false, 120); for (int i = 0; i < 100 && ! pp.isPlaying(); ++i) settle (10);
    std::vector<float> got; run (110, got); const auto from = load (n); double worst = 0; for (int i = 0; i < 48000; ++i) worst = std::max (worst, (double) std::abs (got[(size_t) i] / 0.8f - from.getSample (0, i)));
    std::printf ("    a sound: %.2f dB beside its file, otherwise apart by %.1f dB; after its end, %.1f dB\n", dB (0.8), dB (worst), dB (*std::max_element (got.begin() + 48000, got.end())));
    // Stopped in the middle of a deep tone at its highest.
    const auto low = save (tone (50, 48000, 2, 0.9), 48000, s.home.getChildFile ("low.wav")); it.path = low.getFullPathName().toStdString();
    pp.play (it, false, 120); settle (200); got.clear(); run (4, got); pp.stop(); const float last = got.back(); const size_t cut = got.size(); run (2, got);
    std::printf ("    stopped: from %.3f to %.3f in one sample\n", last, got[cut]);
    pp.play (it, false, 120); settle (200); got.clear(); run (4, got); it.path = n.getFullPathName().toStdString(); pp.play (it, false, 120); settle (200); const size_t next = got.size(); run (1, got); std::printf ("    another chosen while it plays: from %.3f to %.3f in one sample\n", got[next - 1], got[next]);
    // Sync: told the next beat's that far away.
    Buffer c (2, 24000); c.clear(); for (int ch = 0; ch < 2; ++ch) c.setSample (ch, 0, 0.9f); it.path = save (c, 48000, s.home.getChildFile ("hit.wav")).getFullPathName().toStdString();
    put (s.c.project, "Noise", n); s.ready(); s.engine.locate (0.1); s.engine.play();
    pp.nextBeat = [&] { return PreviewPlayer::secondsToNextBeat (s.engine, s.c.project.tempo); };
    const auto both = [&] (int blocks, std::vector<float>& into, double& at) { for (int k = 0; k < blocks; ++k) { if (k == 0) at = s.engine.position(); Buffer b (2, 512); const float* ins[] { nullptr, nullptr }; float* outs[] { b.getWritePointer (0), b.getWritePointer (1) }; s.engine.audioDeviceIOCallback (ins, 0, outs, 2, 512); b.clear(); pp.audioDeviceIOCallback (nullptr, 0, outs, 2, 512); for (int i = 0; i < 512; ++i) into.push_back (b.getSample (0, i)); } };
    for (const int waited : { 0, 1 })
    {
        double at = 0; std::vector<float> v; pp.play (it, true, 120);
        // The sound's made on another thread while the song plays on: `waited` blocks between its being ready and its being heard.
        for (int i = 0; i < 100 && pp.soundLength() != 24000; ++i) settle (5);
        settle (30); if (waited > 0) { std::vector<float> w; double x; for (int k = 0; k < waited; ++k) { Buffer b (2, 512); const float* ins[] { nullptr, nullptr }; float* outs[] { b.getWritePointer (0), b.getWritePointer (1) }; s.engine.audioDeviceIOCallback (ins, 0, outs, 2, 512); } (void) w; (void) x; }
        both (60, v, at); int hit = -1; for (size_t i = 0; i < v.size(); ++i) if (v[i] > 0.3f) { hit = (int) i; break; }
        const double when = at + hit / 48000.0; std::printf ("    in time: heard at %.5f s of the song, %.2f ms from a beat (%d blocks after it was ready)\n", when, (when - std::round (when * 2) / 2) * 1000, waited); pp.stop(); settle();
    }
    // At another tempo with Sync, how long, and MIDI.
    library::Item loop = it; loop.path = n.getFullPathName().toStdString(); loop.bpm = 120; loop.bpmFrom = library::Item::TempoFrom::Name;
    for (const double bpm : { 120.0, 100.0, 150.0 }) { const auto r = PreviewPlayer::render (loop, true, bpm, 48000); std::printf ("    a 1 s loop at 120 in a song at %.0f: %.4f s (%.4f)\n", bpm, r ? r->getNumSamples() / 48000.0 : -1.0, 120.0 / bpm); }
    s.engine.stop();
}

TEST ("measure modulators: an envelope and a follower, where they start; surround: bounced in place, and in stereo beside it")
{
    PluginManager plugins;
    const auto home = folder ("mod2");
    Buffer ones (2, 48000 * 2); for (int c = 0; c < 2; ++c) for (int i = 0; i < ones.getNumSamples(); ++i) ones.setSample (c, i, 0.5f);
    const auto dc = save (ones, 48000, home.getChildFile ("dc.wav"));
    for (const int at : { 12300, 12500, 12700 })
    {
        Project p; const Id t = put (p, "DC", dc); const Id d = edit::addDevice (p, t, { "Kalibre", "test-param-gain", "Gain" }, DeviceRole::AudioFx);
        const Id mc = edit::addMidiClip (p, t, 0, PPQ * 4); Note n; n.start = p.tempo.tickAt (at / 48000.0); n.length = PPQ; n.pitch = 60; edit::addNote (p, mc, n);
        Modulator m; m.id = p.newId(); m.kind = ModKind::Adsr; m.attack = 0.0001; m.sustain = 1; m.decay = 0.0001; m.targets = { { d, 0, -0.8, "Gain" } }; p.track (t)->modulators.push_back (m);
        Engine engine (plugins); Engine::RenderOptions o; o.start = 0; o.end = 1; o.tail = 0; o.dither = false; o.bitDepth = 32; String error;
        const auto f = home.getChildFile ("e.wav"); CHECK (engine.render (p, home, f, o, {}, error)); const auto y = load (f);
        int began = -1, there = -1; for (int i = 100; i < y.getNumSamples(); ++i) { if (began < 0 && y.getSample (0, i) < 0.499f) began = i; if (there < 0 && y.getSample (0, i) < 0.105f) there = i; }
        std::printf ("    a 0.1 ms envelope, its note at sample %d: moves from %d, there at %d (%+.1f to %+.1f ms)\n", (int) std::lround (p.tempo.secondsAt (n.start) * 48000), began, there, (began - at) / 48.0, (there - at) / 48.0);
    }
    for (const auto f : { SurroundFormat::Stereo, SurroundFormat::Surround51 })
    {
        Studio s (f == SurroundFormat::Stereo ? "bounce-2" : "bounce-6"); const Id t = put (s.c.project, "N", save (noise (2, 48000, 0.5f, 77, true), 48000, s.home.getChildFile ("n.wav"))); s.c.project.surround = f; if (f != SurroundFormat::Stereo) { s.c.project.track (t)->pan = -0.9397; s.c.project.track (t)->frontBack = -0.3420; }
        s.ready(); Engine::RenderOptions o; o.start = 0; o.end = 2; o.tail = 0; o.dither = false; o.bitDepth = 32; const auto a = s.home.getChildFile ("a.wav"), b = s.home.getChildFile ("b.wav"), z = s.home.getChildFile ("z.wav");
        s.c.exportAudio (a, o, false); s.c.freeze (t, true); settle (100); s.c.exportAudio (b, o, false);
        const auto x = load (a), y = load (b); std::printf ("    %s, frozen:", surround::name (f)); for (int ch = 0; ch < x.getNumChannels(); ++ch) std::printf (" %.1f/%.1f", dB (x.getMagnitude (ch, 0, x.getNumSamples())), dB (y.getMagnitude (ch, 0, y.getNumSamples()))); std::printf ("; the frozen file has %d channels\n", load (File (String (s.c.project.track (t)->frozenFile))).getNumChannels());
        s.c.freeze (t, false); settle (100); s.c.bounceInPlace ({ s.c.project.track (t)->clips().front().id }); settle (100); s.c.exportAudio (z, o, false);
        const auto w = load (z); std::printf ("    %s, bounced:", surround::name (f)); for (int ch = 0; ch < x.getNumChannels(); ++ch) std::printf (" %.1f/%.1f", dB (x.getMagnitude (ch, 0, x.getNumSamples())), dB (w.getMagnitude (ch, 0, w.getNumSamples()))); std::printf ("  %s\n", s.c.message.toRawUTF8());
    }
}
