// What the audio UAT of 23 December found (docs/uat/2026-12-23-audio; decision 0221), each
// first as a test that failed: finished files, the Sampler, freezing and bouncing, warping.
#include "Check.h"
#include "Arrange.h"
#include "AudioFiles.h"
#include "AudioFormats.h"
#include "Base64.h"
#include "BuiltinInstruments.h"
#include "Controller.h"
#include "DeviceRack.h"
#include "DeviceInstance.h"
#include "Edit.h"
#include "Engine.h"
#include "Files.h"
#include "Held.h"
#include "KeptUi.h"
#include "Loudness.h"
#include "MainHeld.h"
#include "MainView.h"
#include "Messages.h"
#include "Maths.h"
#include "MidiMessage.h"
#include "Model.h"
#include "Mp3Writer.h"
#include "Playback.h"
#include "PluginManager.h"
#include "ProjectFile.h"
#include "Question.h"
#include "TempoMap.h"
#include "TheLook.h"
#include "TrackProcessors.h"
#include "Uikf.h"
#include "Warp.h"
#include "WarpMenu.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace kal;
using kf::String;
using kf::File;

namespace
{
using Buffer = kf::audio::Buffer<float>;
constexpr double tau = 2.0 * kf::pi<double>;

File folder()
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Audio UAT");
    f.createDirectory();
    return f;
}
Buffer tone (double hz, double rate, double seconds, double level = 0.5)
{
    Buffer b (2, (int) std::lround (seconds * rate));
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (level * std::sin (tau * hz * i / rate)));
    return b;
}
File wav (const Buffer& b, double rate, const char* name)
{
    const auto f = folder().getChildFile (name);
    f.deleteFile();
    auto w = audiofile::floatWav (f, rate, 2);
    CHECK (w != nullptr && audiofile::write (*w, b, 0, b.getNumSamples()));
    return f;
}
// How loud the tone is, and everything that isn't it, in dB beside the tone that went in
// (at `went`), between two places.
struct Heard { double level = 0, added = 0; };
Heard heard (const float* x, int from, int to, double hz, double rate, double went)
{
    double sx = 0, cx = 0, ss = 0, cc = 0, sc = 0;
    for (int i = from; i < to; ++i)
    {
        const double a = tau * hz * i / rate, s = std::sin (a), c = std::cos (a);
        sx += x[i] * s; cx += x[i] * c; ss += s * s; cc += c * c; sc += s * c;
    }
    const double d = ss * cc - sc * sc, A = (sx * cc - cx * sc) / d, B = (cx * ss - sx * sc) / d;
    double left = 0;
    for (int i = from; i < to; ++i)
    {
        const double a = tau * hz * i / rate, e = x[i] - A * std::sin (a) - B * std::cos (a);
        left += e * e;
    }
    return { 20.0 * std::log10 (std::sqrt (A * A + B * B) / went + 1.0e-12), 10.0 * std::log10 (2.0 * left / (to - from) / (went * went) + 1.0e-24) };
}
double loudest (const float* x, int from, int to)
{
    double most = 0;
    for (int i = from; i < to; ++i) most = std::max (most, (double) std::abs (x[i]));
    return 20.0 * std::log10 (most + 1.0e-12);
}

void set (KalibreSampler& s, int which, float to)
{
    auto& p = s.parameter (which);
    p.setValueNotifyingHost (p.convertTo0to1 (to));
}
// A key held for `seconds`, as the engine plays it: the left channel.
std::vector<float> held (KalibreSampler& s, int key, double seconds, double rate = 48000)
{
    s.prepareToPlay (rate, 512);
    std::vector<float> out;
    for (int at = 0; at < (int) (seconds * rate); at += 512)
    {
        Buffer b (2, 512);
        kf::midi::Buffer m;
        if (at == 0) m.addEvent (kf::midi::Message::noteOn (1, key, (std::uint8_t) 127), 0);
        s.processBlock (b, m);
        out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
    }
    return out;
}

// The song as an export makes it, 32-bit, and nothing done to it.
Buffer exported (Engine& engine, const Project& p, double from, double to, bool tail = false)
{
    Engine::RenderOptions o;
    o.start = from; o.end = to; o.tail = 0; o.dither = false; o.bitDepth = 32; o.ringOut = tail;
    const auto f = folder().getChildFile ("exported.wav");
    String error;
    CHECK (engine.render (p, folder(), f, o, {}, error));
    auto r = kf::audio::Reader::open (f);
    Buffer b (2, r ? (int) r->lengthInSamples : 0);
    if (r) r->read (b.getArrayOfWritePointers(), 2, 0, b.getNumSamples());
    return b;
}
double apart (const Buffer& a, const Buffer& b, int from, int to)
{
    double most = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = from; i < to; ++i)
            most = std::max (most, std::abs ((double) (i < a.getNumSamples() ? a.getSample (c, i) : 0.0f) - (i < b.getNumSamples() ? b.getSample (c, i) : 0.0f)));
    return most;
}
Clip audioClip (const File& f, Tick start, Tick length, double seconds)
{
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.start = start;
    c.length = length;
    c.audio.file = f.getFullPathName().toStdString();
    c.audio.sourceLength = seconds;
    return c;
}
// A synth's setting, kept in the song: a long release, so it rings well past its clip.
void ringsFor (Engine& engine, Project& p, Id synth, float seconds)
{
    KalibreSynth s;
    s.prepareToPlay (48000, 512);
    auto& r = s.parameter (KalibreSynth::AR);
    r.setValueNotifyingHost (r.convertTo0to1 (seconds));
    const auto kept = s.getState();
    p.device (synth)->state = kf::base64::blockToText (kept.data(), kept.size());
    (void) engine;
}
} // namespace

TEST ("audio UAT 23 December: a loud low tone in an MP3 is that tone, at its own level, and nothing else (it came out as noise from about -2 dB up)")
{
    const auto f = folder().getChildFile ("loud.mp3");
    double worstLevel = 0, worstAdded = -300;
    for (const double rate : { 44100.0, 48000.0 })
        for (const double hz : { 45.0, 100.0, 440.0, 997.0, 3000.0 })
            for (const double level : { 1.0, 0.89 })
            {
                String error;
                CHECK (writeMp3 (f, tone (hz, rate, 1.0, level), rate, {}, 320, error));
                auto r = kf::audio::Reader::openAny (f);
                CHECK (r != nullptr);
                if (r == nullptr) continue;
                Buffer back (2, (int) rate);
                CHECK (r->read (back.getArrayOfWritePointers(), 2, 0, back.getNumSamples()));
                const auto h = heard (back.getReadPointer (0), (int) rate / 4, (int) rate * 3 / 4, hz, rate, level);
                if (h.added > -60.0) std::printf ("    %.0f Hz at %.2f, %.0f kHz: %+.2f dB, what's added at %.1f dB\n", hz, level, rate / 1000, h.level, h.added);
                worstLevel = std::max (worstLevel, std::abs (h.level));
                worstAdded = std::max (worstAdded, h.added);
            }
    f.deleteFile();
    std::printf ("    levels within %.3f dB; added at most %.1f dB\n", worstLevel, worstAdded);
    CHECK (worstLevel < 0.1);
    CHECK (worstAdded < -60.0);
}

TEST ("audio UAT 23 December: Kalibre Sampler adds nothing to a sample at another key or rate, and folds nothing back down (it mixed the two samples beside each place)")
{
    KalibreSampler s;
    const double gain = 0.5 * std::pow (10.0, -3.0 / 20.0);   // its Volume, as it opens
    double worstLevel = 0, worstAdded = -300, worstFolded = -300;
    for (const double rate : { 48000.0, 44100.0, 96000.0 })
        for (const double hz : { 200.0, 1000.0, 5000.0 })
        {
            String error;
            CHECK (s.load (wav (tone (hz, rate, 6.0), rate, "sampler.wav"), error));
            for (const int up : { -24, -7, 0, 1, 7, 12, 19 })
            {
                const double at = hz * std::pow (2.0, up / 12.0);
                if (at > 18000) continue;
                const auto x = held (s, 60 + up, 1.0);
                const auto h = heard (x.data(), 12000, 40000, at, 48000, gain);
                if (h.added > -80.0) std::printf ("    %.0f Hz in a %.0f kHz file, %+d: %+.3f dB, what's added at %.1f dB\n", hz, rate / 1000, up, h.level, h.added);
                worstLevel = std::max (worstLevel, std::abs (h.level));
                worstAdded = std::max (worstAdded, h.added);
            }
        }
    // Too high to be heard: gone, in Keys and in the grains.
    String error;
    CHECK (s.load (wav (tone (15000, 48000, 6.0), 48000, "sampler-high.wav"), error));
    for (const int mode : { 0, 2 })
        for (const int up : { 12, 19, 31 })
        {
            set (s, KalibreSampler::Mode, (float) mode);
            const auto x = held (s, 60 + up, 0.5);
            const double left = loudest (x.data(), 6000, 20000) - 20.0 * std::log10 (gain);
            if (left > -60.0) std::printf ("    15 kHz %+d in %s: left at %.1f dB\n", up, mode == 0 ? "Keys" : "Granular", left);
            worstFolded = std::max (worstFolded, left);
        }
    std::printf ("    levels within %.3f dB; added at most %.1f dB; too high, left at %.1f dB\n", worstLevel, worstAdded, worstFolded);
    CHECK (worstLevel < 0.05);
    CHECK (worstAdded < -80.0);
    CHECK (worstFolded < -60.0);
}

TEST ("audio UAT 23 December: Kalibre Sampler's loop goes round with no click, whatever the key, and at its own key each sample is the file's")
{
    KalibreSampler s;
    const double gain = 0.5 * std::pow (10.0, -3.0 / 20.0);
    String error;
    const auto file = tone (440, 48000, 0.5);   // 220 whole cycles
    CHECK (s.load (wav (file, 48000, "sampler-loop.wav"), error));
    double apart = 0;
    const auto own = held (s, 60, 0.4);
    for (int i = 480; i < 19000; ++i) apart = std::max (apart, (double) std::abs (own[(size_t) i] - file.getSample (0, i) * (float) (gain * 2)));
    std::printf ("    at its own key, at most %.2g from the file\n", apart);
    CHECK (apart < 1.0e-6);
    set (s, KalibreSampler::Loop, 1.0f);
    for (const int up : { 0, -5, 7, 12, 19, 26 })
    {
        const auto x = held (s, 60 + up, 2.0);
        const auto h = heard (x.data(), 6000, 94000, 440.0 * std::pow (2.0, up / 12.0), 48000, gain);
        std::printf ("    %+d: %+.3f dB, added %.1f dB\n", up, h.level, h.added);
        CHECK (h.added < -65.0);
    }
}

TEST ("audio UAT 23 December: a note on the very edge between two blocks is played, once and on its sample (one was lost now and then, as the edge rounded)")
{
    constexpr int block = 512, blocks = 4000;
    constexpr double rate = 48000;
    int lost = 0, twice = 0, late = 0, all = 0;
    for (const double begins : { 0.0, 1.0 / 3.0, 0.1, 7.7, 100.1 })   // where the song's played from
    {
        Shared shared;
        DeviceInstance held (std::make_unique<TrackSource> (shared, 1));
        auto& source = *kfOf<TrackSource> (&held);
        auto data = std::make_unique<TrackSource::Data>();
        // A note at each block's start, as near as numbers go either side of it.
        for (int k = 1; k < blocks; ++k)
        {
            playback::MidiMessage m;
            m.seconds = begins + k * block / rate;
            if (k % 3 == 1) m.seconds = std::nextafter (m.seconds, 1.0e9);
            if (k % 3 == 2) m.seconds = std::nextafter (m.seconds, 0.0);
            m.bytes[0] = 0x90; m.bytes[1] = (std::uint8_t) (k % 120); m.bytes[2] = 100;
            data->compiled.midi.push_back (m);
        }
        source.data.post (std::move (data));
        held.prepareToPlay (rate, block);
        shared.clock.rate = rate;
        shared.clock.playing = true;
        shared.clock.samples = block;
        std::vector<int> times ((size_t) blocks), off ((size_t) blocks);
        for (int k = 0; k < blocks; ++k)
        {
            shared.clock.start = begins + k * (double) block / rate;   // as an export works out each block's start
            Buffer b (2, block);
            b.clear();
            kf::midi::Buffer midi;
            held.processBlock (b, midi);
            for (const auto m : midi)
                if ((m.data[0] & 0xf0) == 0x90 && m.data[2] != 0)
                {
                    const auto due = (size_t) (m.samplePosition < block / 2 ? k : k + 1);
                    if (due < times.size()) { ++times[due]; off[due] = m.samplePosition < block / 2 ? m.samplePosition : m.samplePosition - block; }
                }
        }
        for (size_t k = 1; k < times.size(); ++k) { ++all; lost += times[k] == 0; twice += times[k] > 1; late += times[k] == 1 && off[k] != 0; }
    }
    std::printf ("    of %d: %d lost, %d twice, %d not on its sample\n", all, lost, twice, late);
    CHECK_EQ (lost, 0);
    CHECK_EQ (twice, 0);
    CHECK_EQ (late, 0);
}

TEST ("audio UAT 23 December: a song changed while it plays loses no note and plays none twice, and a note taken out while it sounds is let go")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 32);
    for (int k = 0; k < 64; ++k) edit::addNote (p, clip, { .start = k * PPQ / 2, .length = PPQ / 4, .pitch = 40 + k % 40, .velocity = 100 });
    Shared shared;
    DeviceInstance held (std::make_unique<TrackSource> (shared, t));
    auto& source = *kfOf<TrackSource> (&held);
    const auto post = [&]
    {
        auto data = std::make_unique<TrackSource::Data>();
        data->compiled = playback::compile (p, *p.track (t));
        data->tempo = p.tempo;
        source.data.post (std::move (data));
    };
    constexpr int block = 512;
    constexpr double rate = 48000;
    post();
    held.prepareToPlay (rate, block);
    shared.clock.rate = rate;
    shared.clock.playing = true;
    shared.clock.samples = block;
    std::map<int, int> sounding;
    int started = 0;
    const auto run = [&] (int from, int to)
    {
        for (int k = from; k < to; ++k)
        {
            shared.clock.start = k * (double) block / rate;
            Buffer b (2, block);
            b.clear();
            kf::midi::Buffer midi;
            held.processBlock (b, midi);
            for (const auto m : midi)
            {
                if ((m.data[0] & 0xf0) == 0x90 && m.data[2] != 0) { ++started; ++sounding[m.data[1]]; }
                else if ((m.data[0] & 0xf0) == 0x80 || (m.data[0] & 0xf0) == 0x90) --sounding[m.data[1]];
            }
        }
    };
    // Four seconds in: sixteen notes begun, the seventeenth about to be. Half of what's been is taken out...
    run (0, 370);   // 3.95 s
    CHECK_EQ (started, 16);
    auto& notes = p.clip (clip)->midi.notes;
    std::erase_if (notes, [] (const Note& n) { return n.start < 8 * PPQ / 2; });
    post();
    run (370, 740);   // to 7.89 s
    CHECK_EQ (started, 32);
    // ...then put before what's to come.
    for (int k = 0; k < 40; ++k) edit::addNote (p, clip, { .start = k * 50, .length = 20, .pitch = 100, .velocity = 100 });
    post();
    run (740, 1110);   // to 11.84 s
    CHECK_EQ (started, 48);
    // A long note, sounding, taken out.
    edit::addNote (p, clip, { .start = 24 * PPQ, .length = 4 * PPQ, .pitch = 110, .velocity = 100 });
    post();
    run (1110, 1150);
    CHECK_EQ (sounding[110], 1);
    std::erase_if (p.clip (clip)->midi.notes, [] (const Note& n) { return n.pitch == 110; });
    post();
    run (1150, 1152);
    CHECK_EQ (sounding[110], 0);
}

TEST ("audio UAT 23 December: a frozen track with Polarity on sounds as it did, not turned over twice")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Kick");
    edit::addClip (c.project, t, audioClip (wav (tone (110, 48000, 1.0), 48000, "polarity.wav"), 0, PPQ * 2, 1.0));
    c.project.track (t)->phaseInvert = true;
    c.refresh();
    const auto before = exported (engine, c.project, 0, 1);
    c.freeze (t, true);
    CHECK (c.project.track (t)->frozen);
    CHECK (apart (before, exported (engine, c.project, 0, 1), 0, 48000) < 1.0e-6);
    c.freeze (t, false);
    // Bounced, it's in the sound, and the new track's own is off.
    std::set<Id> clips;
    for (const auto& clip : c.project.track (t)->clips()) clips.insert (clip.id);
    c.bounceInPlace (clips);
    CHECK (apart (before, exported (engine, c.project, 0, 1), 0, 48000) < 1.0e-6);
}

TEST ("audio UAT 23 December: Bounce in Place keeps the track's Volume, Pan, Mute and Send automation, so it plays as it did")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Pad");
    const Id back = edit::addTrack (c.project, TrackKind::Return, "Echo");
    const Id clip = edit::addClip (c.project, t, audioClip (wav (tone (440, 48000, 2.0), 48000, "lanes.wav"), 0, PPQ * 4, 2.0));
    CHECK (edit::addSend (c.project, t, back, -6.0));
    auto* track = c.project.track (t);
    const auto lane = [&] (AutoTarget::Kind kind, std::vector<std::pair<double, double>> points)
    {
        AutomationLane l;
        l.id = c.project.newId();
        l.target.kind = kind;
        if (kind == AutoTarget::Kind::SendLevel) l.target.send = back;
        for (const auto& [beat, v] : points) { AutoPoint p; p.tick = (Tick) (beat * PPQ); p.value = v; l.points.push_back (p); }
        track->automation.push_back (l);
    };
    lane (AutoTarget::Kind::Volume, { { 0, 0.5 }, { 4, 0.9 } });
    lane (AutoTarget::Kind::Pan, { { 0, 0.1 }, { 4, 0.8 } });
    lane (AutoTarget::Kind::Mute, { { 0, 0 }, { 1, 1 }, { 1.5, 0 } });
    lane (AutoTarget::Kind::SendLevel, { { 0, 0.2 }, { 4, 0.9 } });
    c.refresh();
    const auto before = exported (engine, c.project, 0, 2);
    c.bounceInPlace ({ clip });
    const double off = apart (before, exported (engine, c.project, 0, 2), 0, 96000);
    std::printf ("    at most %.2g apart, at its loudest %.2f\n", off, before.getMagnitude (0, before.getNumSamples()));
    CHECK (before.getMagnitude (0, before.getNumSamples()) > 0.1f);
    CHECK (off < 1.0e-5);
}

TEST ("audio UAT 23 December: a long tail isn't cut at four seconds by Freeze or Bounce in Place, and Record the Tail has a frozen track's too")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    const Id synth = edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
    ringsFor (engine, c.project, synth, 8.0f);
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 2);
    edit::addNote (c.project, clip, { .start = 0, .length = PPQ * 2, .pitch = 57, .velocity = 127 });
    c.refresh();
    const auto live = exported (engine, c.project, 0, 1, true);
    std::printf ("    playing, it rings %.2f s past the end\n", live.getNumSamples() / 48000.0 - 1.0);
    CHECK (live.getNumSamples() > 48000 * 6);
    c.freeze (t, true);
    const auto frozen = exported (engine, c.project, 0, 1, true);
    std::printf ("    frozen, %.2f s\n", frozen.getNumSamples() / 48000.0 - 1.0);
    CHECK (std::abs (frozen.getNumSamples() - live.getNumSamples()) < 48000 / 2);
    CHECK (apart (live, frozen, 0, live.getNumSamples()) < 1.0e-3);
    // A range that stops before the track does: what's still to come of it isn't new sound to ring.
    const auto part = exported (engine, c.project, 0, 0.5, true);
    CHECK (part.getNumSamples() < 48000);
    c.freeze (t, false);
    c.bounceInPlace ({ clip });
    const auto& made = c.project.tracks[(size_t) c.project.indexOf (t) + 1];
    CHECK (! made.clips().empty());
    if (! made.clips().empty()) CHECK (made.clips().front().audio.sourceLength > 6.0);
}

namespace
{
constexpr WarpMode everyWarp[] { WarpMode::Repitch, WarpMode::Spectral, WarpMode::Granular, WarpMode::Beats, WarpMode::Voice, WarpMode::Texture };
const char* warpName (WarpMode m) { return m == WarpMode::Repitch ? "Repitch" : m == WarpMode::Spectral ? "Spectral" : m == WarpMode::Granular ? "Granular" : m == WarpMode::Beats ? "Beats" : m == WarpMode::Voice ? "Voice" : "Texture"; }
CachedAudio soundOf (const Buffer& b)
{
    CachedAudio s;
    s.sampleRate = 48000;
    s.buffer.makeCopyOf (b);
    return s;
}
std::shared_ptr<CachedAudio> warped (const CachedAudio& s, WarpMode mode, double bpm, double semitones, double seconds, Tick length = 0)
{
    TempoMap tempo;
    tempo.setTempoAt (0, bpm);
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.length = length > 0 ? length : (Tick) std::llround (seconds * 2.0 * PPQ);
    c.audio.sourceBpm = 120;
    c.audio.warp = mode;
    c.audio.transpose = semitones;
    return AudioCache::render (s, c, tempo, 48000);
}
// Drums: a hit each half beat, each ringing till the next.
Buffer drums()
{
    Buffer b (2, 12000 * 12);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = (i % 12000) / 48000.0, hz = (i / 12000) % 2 == 0 ? 90.0 : 610.0;
        const auto v = (float) (0.6 * std::exp (-t * 9.0) * std::min (1.0, t / 0.001) * std::sin (tau * hz * t));
        b.setSample (0, i, v);
        b.setSample (1, i, v * 0.8f);
    }
    return b;
}
// Cents from `hz`, by how the tone's phase moves along.
double centsOff (const Buffer& b, double hz)
{
    const int n = 9600, step = 480;
    const auto phase = [&] (int from)
    {
        double s = 0, c = 0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (tau * i / n), a = tau * hz * (from + i) / 48000.0;
            s += w * b.getSample (0, from + i) * std::sin (a);
            c += w * b.getSample (0, from + i) * std::cos (a);
        }
        return std::atan2 (c, s);
    };
    const int first = b.getNumSamples() / 4, last = b.getNumSamples() * 3 / 4 - n;
    double was = phase (first), moved = 0;
    int steps = 0;
    for (int at = first + step; at < last; at += step, ++steps)
    {
        const double now = phase (at);
        moved += std::remainder (now - was, tau);
        was = now;
    }
    return 1200.0 * std::log2 ((hz + moved / steps / tau * 48000.0 / step) / hz);
}
} // namespace

TEST ("audio UAT 23 December: a warped clip cut in two sounds as it did whole, in every way of warping: nothing clicks at the cut")
{
    const auto sound = soundOf (drums());
    for (const auto mode : everyWarp)
        for (const double st : { 0.0, 3.0 })
        {
            const auto whole = warped (sound, mode, 100, st, 3.0);
            double worst = 0;
            for (const Tick cut : { (Tick) (PPQ * 1.37), (Tick) (PPQ * 2.5), (Tick) (PPQ * 3.02) })
            {
                const auto left = warped (sound, mode, 100, st, 3.0, cut);
                worst = std::max (worst, apart (whole->buffer, left->buffer, 0, left->buffer.getNumSamples()));
            }
            if (worst > 1.0e-6) std::printf ("    %s, %+.0f: up to %.3f apart\n", warpName (mode), st, worst);
            CHECK (worst < 1.0e-6);
        }
}

TEST ("audio UAT 23 December: a tone warped or transposed is in tune, whole and nearly alone, in Granular, Spectral and Voice")
{
    for (const auto mode : { WarpMode::Granular, WarpMode::Spectral, WarpMode::Voice })
    {
        double cents = 0, level = 0, added = -300, scattered = -300;
        for (const double hz : { 110.0, 440.0, 1000.0 })
            for (const auto& [bpm, st] : std::vector<std::pair<double, double>> { { 100, 0 }, { 133, 0 }, { 120, -7 }, { 120, 3 }, { 90, 12 } })
            {
                const double at = hz * std::pow (2.0, st / 12.0);
                const auto x = warped (soundOf (tone (hz, 48000, 2.0)), mode, bpm, st, 2.0);
                const double c = centsOff (x->buffer, at);
                const int n = x->buffer.getNumSamples();
                const auto h = heard (x->buffer.getReadPointer (0), n / 4, n * 3 / 4, at, 48000, 0.5);
                if (std::abs (c) > 0.1 || std::abs (h.level) > 0.5) std::printf ("    %s, %.0f Hz at %.0f, %+.0f: %+.2f cents, %+.2f dB\n", warpName (mode), hz, bpm, st, c, h.level);
                cents = std::max (cents, std::abs (c));
                level = std::max (level, std::abs (h.level));
                // Past double its length (12 up is twice as long again), the stretcher scatters what it makes, on purpose.
                auto& most = mode != WarpMode::Granular && std::pow (2.0, st / 12.0) * 120.0 / bpm > 2.0 ? scattered : added;
                most = std::max (most, h.added);
            }
        std::printf ("    %s: within %.3f cents and %.2f dB; added at most %.1f dB, past double length %.1f dB\n", warpName (mode), cents, level, added, scattered);
        CHECK (cents < 0.1);
        CHECK (level < 0.5);
        CHECK (added < (mode == WarpMode::Granular ? -60.0 : -40.0));
        CHECK (scattered < -15.0);
    }
}

TEST ("audio UAT 23 December: Granular keeps each hit on its beat and one hit, and noise as loud as it was")
{
    const auto sound = soundOf (drums());
    for (const double bpm : { 90.0, 100.0, 140.0 })
    {
        const auto x = warped (sound, WarpMode::Granular, bpm, 0, 3.0);
        double worst = 0, wave = 0;
        for (int k = 1; k < 11; ++k)
        {
            const int due = (int) std::lround (k * 12000 * 120.0 / bpm);
            double best = 1.0e9;
            int at = 0;
            for (int off = -480; off <= 480; ++off)
            {
                double d = 0, all = 0;
                for (int i = 0; i < 600; ++i)
                {
                    const double was = sound.buffer.getSample (0, k * 12000 + i), e = x->buffer.getSample (0, due + off + i) - was;
                    d += e * e;
                    all += was * was;
                }
                if (d / all < best) { best = d / all; at = off; }
            }
            worst = std::max (worst, std::abs (at) / 48.0);
            wave = std::max (wave, best);
        }
        std::printf ("    at %.0f: hits within %.2f ms, their first 12 ms %.1f dB from the file's\n", bpm, worst, 10.0 * std::log10 (wave + 1.0e-12));
        CHECK (worst < 1.0);
        CHECK (wave < 0.01);
    }
    Buffer noise (2, 96000);
    std::uint32_t n = 1;
    for (int i = 0; i < 96000; ++i) for (int c = 0; c < 2; ++c) { n = n * 1664525u + 1013904223u; noise.setSample (c, i, (float) ((double) n / 4294967296.0 - 0.5)); }
    const auto power = [] (const Buffer& b) { double p = 0; int k = 0; for (int i = b.getNumSamples() / 4; i < b.getNumSamples() * 3 / 4; ++i, ++k) p += b.getSample (0, i) * b.getSample (0, i); return 10.0 * std::log10 (p / k); };
    for (const double bpm : { 80.0, 111.0, 150.0 })
    {
        const double off = power (warped (soundOf (noise), WarpMode::Granular, bpm, 0, 2.0)->buffer) - power (noise);
        std::printf ("    noise at %.0f: %+.2f dB\n", bpm, off);
        CHECK (std::abs (off) < 0.5);
    }
}

TEST ("audio UAT 23 December: Voice keeps a voice as loud as it was and its mouth's shape, low voices too")
{
    // An "ah": a voice's buzz shaped by three formants.
    const auto mouth = [] (double hz)
    {
        double level = 0;
        for (const auto& [at, width, much] : { std::tuple { 700.0, 110.0, 1.0 }, { 1220.0, 120.0, 0.5 }, { 2600.0, 160.0, 0.25 } })
            level += much / std::sqrt (1.0 + std::pow ((hz - at) / width, 2.0));
        return level;
    };
    double shape = 0, level = 0;
    for (const double note : { 98.0, 110.0, 165.0, 233.0 })
    {
        Buffer b (2, 72000);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            double v = 0;
            for (int k = 1; k * note < 9000; ++k) v += mouth (k * note) * std::sin (tau * k * note * i / 48000.0 + k * k * 0.7);
            for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (v * 0.1));
        }
        const auto rms = [] (const Buffer& x) { double p = 0; int k = 0; for (int i = x.getNumSamples() / 4; i < x.getNumSamples() * 3 / 4; ++i, ++k) p += x.getSample (0, i) * x.getSample (0, i); return 10.0 * std::log10 (p / k); };
        for (const double st : { -7.0, -3.0, 4.0, 7.0 })
        {
            const auto x = warped (soundOf (b), WarpMode::Voice, 120, st, 1.5);
            const double now = note * std::pow (2.0, st / 12.0);
            std::vector<double> off;
            for (int k = 1; k * now < 4000; ++k)
            {
                double s = 0, c = 0;
                constexpr int n = 24000;
                for (int i = 0; i < n; ++i)
                {
                    const double w = 0.5 - 0.5 * std::cos (tau * i / n), a = tau * k * now * i / 48000.0;
                    s += w * x->buffer.getSample (0, 24000 + i) * std::sin (a);
                    c += w * x->buffer.getSample (0, 24000 + i) * std::cos (a);
                }
                off.push_back (20.0 * std::log10 (std::sqrt (s * s + c * c) * 4.0 / n / (mouth (k * now) * 0.1) + 1.0e-9));
            }
            double mean = 0, spread = 0;
            for (const double v : off) mean += v / (double) off.size();
            for (const double v : off) spread += (v - mean) * (v - mean) / (double) off.size();
            const double louder = rms (x->buffer) - rms (b);
            if (std::sqrt (spread) > 2.0 || std::abs (louder) > 0.5) std::printf ("    %.0f Hz %+.0f: %.1f dB from the mouth, level %+.2f dB\n", note, st, std::sqrt (spread), louder);
            shape = std::max (shape, std::sqrt (spread));
            level = std::max (level, std::abs (louder));
        }
    }
    std::printf ("    within %.2f dB of the mouth; level within %.2f dB\n", shape, level);
    CHECK (shape < 2.5);
    CHECK (level < 0.5);
}

//==============================================================================
// Waveforms, exports and the small ones.
namespace
{
// An audio device at a rate of its own, as one plugged in is.
struct RateDevice : public kf::audio::Device
{
    explicit RateDevice (double r) : kf::audio::Device ("Test", "Test"), at (r) {}
    std::vector<String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<String> getInputChannelNames() override { return { "L", "R" }; }
    std::vector<double> getAvailableSampleRates() override { return { at }; }
    std::vector<int> getAvailableBufferSizes() override { return { 512 }; }
    int getDefaultBufferSize() override { return 512; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return at; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
    double at;
};
void plugIn (Engine& e, Controller& c, RateDevice& d)
{
    e.audioDeviceAboutToStart (&d);
    kf::messages::runDispatchLoopUntil (20);
    c.refresh();
}
// How many of a waveform's bars the arrangement draws (a point wide each).
int waveBars (Arrange& arrange)
{
    kf::draw::List list;
    {
        Pen pen (list);
        arrange.draw (pen);
    }
    int n = 0;
    for (const auto& call : list.calls) n += call.op == kf::draw::List::Op::FillRect && call.f[2] == 1.0f && call.f[3] > 12.0f && call.f[3] < 100.0f ? 1 : 0;
    return n;
}
// A song of its own in a folder of its own.
File songIn (Controller& c, const char* name)
{
    const auto dir = folder().getChildFile (name);
    dir.deleteRecursively();
    dir.createDirectory();
    c.file = dir.getChildFile (String (name) + ".kalibre");
    return dir;
}
Id trackOf (Controller& c, const char* name, const File& sound, double seconds)
{
    const Id t = edit::addTrack (c.project, TrackKind::Track, name);
    edit::addClip (c.project, t, audioClip (sound, 0, c.project.tempo.tickAt (seconds), seconds));
    return t;
}
Device builtIn (Project& p, const char* identifier)
{
    Device d;
    d.id = p.newId();
    d.role = DeviceRole::AudioFx;
    d.plugin.format = "Kalibre";
    d.plugin.identifier = identifier;
    d.plugin.name = identifier;
    return d;
}
std::string bytesOf (const File& f)
{
    std::ifstream in (f.getFullPathName().toStdString(), std::ios::binary);
    return { std::istreambuf_iterator<char> (in), {} };
}
} // namespace

TEST ("audio UAT 23 December: a clip whose file is kept in the song's folder has its waveform, once it's there (it was drawn empty for good)")
{
    testing::TheLook look;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songIn (c, "Waveform");
    CHECK (c.file.replaceWithText ("{}"));   // it has been saved: files are told from beside it
    const Id t = trackOf (c, "Tone", dir.getChildFile ("Audio").getChildFile ("tone.wav"), 2.0);
    c.project.track (t)->clips().front().audio.file = "Audio/tone.wav";   // as a song saved with its audio has it
    c.refresh();
    Arrange arrange (c);
    arrange.setSize (1200, 500);
    arrange.timeline.startTick = 0;
    arrange.timeline.pixelsPerTick = 100.0 / PPQ;   // 2 seconds are 400 points
    c.refresh();
    const int lines = waveBars (arrange);   // not there yet: only what else is a point wide
    CHECK (lines < 20);
    dir.getChildFile ("Audio").createDirectory();
    CHECK (wav (tone (440, 48000, 2.0, 0.9), 48000, "for-waveform.wav").copyFileTo (dir.getChildFile ("Audio").getChildFile ("tone.wav")));
    waveBars (arrange);
    kf::messages::runDispatchLoopUntil (900);   // it rises as it's first read
    const int bars = waveBars (arrange) - lines;
    std::printf ("    %d points of 400 have a waveform\n", bars);
    CHECK (bars > 380);
}

TEST ("audio UAT 23 December: a waveform is as long as its clip after the audio device's rate changes (it stopped short, or went on past)")
{
    testing::TheLook look;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "Rate change");
    trackOf (c, "Tone", wav (tone (440, 48000, 2.0, 0.9), 48000, "for-rate.wav"), 2.0);
    RateDevice one (44100), two (96000);
    plugIn (engine, c, one);
    Arrange arrange (c);
    arrange.setSize (1200, 500);
    arrange.timeline.startTick = 0;
    arrange.timeline.pixelsPerTick = 100.0 / PPQ;
    c.refresh();
    waveBars (arrange);
    kf::messages::runDispatchLoopUntil (900);
    const int before = waveBars (arrange);
    plugIn (engine, c, two);
    waveBars (arrange);
    kf::messages::runDispatchLoopUntil (900);
    const int after = waveBars (arrange);
    std::printf ("    %d points at 44.1 kHz, %d at 96 kHz\n", before, after);
    CHECK (before > 380);
    CHECK (std::abs (after - before) < 8);
}

TEST ("audio UAT 23 December: a 32-bit AIFF or FLAC export is a 24-bit one, not an empty file (from the queue, an agent, or an older song's queue)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songIn (c, "Depths");
    trackOf (c, "Tone", wav (tone (440, 48000, 1.0), 48000, "for-depths.wav"), 1.0);
    c.refresh();
    for (const char* format : { "aiff", "flac" })
    {
        ExportJob j;
        j.name = format;
        j.format = format;
        j.bitDepth = 32;
        j.ringOut = false;
        CHECK (c.exportJob (j, dir));
        const auto f = dir.getChildFile (String ("Depths - ") + format + "." + format);
        auto r = kf::audio::Reader::openAny (f);
        CHECK (r != nullptr);
        if (r == nullptr) { std::printf ("    %s: %lld bytes. %s\n", format, (long long) f.getSize(), c.message.toRawUTF8()); continue; }
        CHECK_EQ ((int) r->bitsPerSample, 24);
        Buffer b (2, (int) r->lengthInSamples);
        CHECK (r->read (b.getArrayOfWritePointers(), 2, 0, b.getNumSamples()));
        CHECK (heard (b.getReadPointer (0), 4800, 43200, 440, 48000, 0.5).added < -120.0);
    }
    dir.deleteRecursively();
}

TEST ("audio UAT 23 December: an MP3 says where its sound starts and ends, so players begin it on time and leave nothing off the end")
{
    const auto f = folder().getChildFile ("on-time.mp3");
    for (const double rate : { 44100.0, 48000.0 })
        for (const int samples : { (int) rate, (int) rate + 517 })
        {
            Buffer b (2, samples);
            b.clear();
            const int first = 5000, last = samples - 40;
            for (int ch = 0; ch < 2; ++ch) { b.setSample (ch, first, 0.9f); b.setSample (ch, last, 0.9f); }
            String error;
            CHECK (writeMp3 (f, b, rate, {}, 320, error));
            const auto bytes = bytesOf (f);
            const auto at = bytes.find ("Info");
            CHECK (at != std::string::npos);
            if (at == std::string::npos) continue;
            const auto be = [&bytes] (size_t from, int n) { unsigned int v = 0; for (int i = 0; i < n; ++i) v = v << 8 | (unsigned char) bytes[from + (size_t) i]; return (int) v; };
            const int frames = be (at + 8, 4), trims = be (at + 8 + 4 + 4 + 100 + 4 + 21, 3), start = trims >> 12, end = trims & 4095;
            CHECK (bytes.compare (at + 120, 4, "LAME") == 0);
            CHECK_EQ (frames * 1152 - start - end, samples);
            // Decoded whole, less what the tag says to leave out (and a decoder's own 529): each on its place.
            auto r = kf::audio::Reader::openMp3 (f);
            CHECK (r != nullptr);
            if (r == nullptr) continue;
            Buffer back (2, (int) r->lengthInSamples);
            CHECK (r->read (back.getArrayOfWritePointers(), 2, 0, back.getNumSamples()));
            const auto peakBy = [&] (int from, int to)
            {
                int best = from;
                for (int i = std::max (0, from); i < std::min (to, back.getNumSamples()); ++i) if (std::abs (back.getSample (0, i)) > std::abs (back.getSample (0, best))) best = i;
                return best - (start + 529);
            };
            const int a = peakBy (0, first + 4000), z = peakBy (last - 4000, back.getNumSamples());
            if (a != first || z != last) std::printf ("    %.0f: a click at %d is at %d, one at %d at %d\n", rate, first, a, last, z);
            CHECK_EQ (a, first);
            CHECK_EQ (z, last);
        }
    f.deleteFile();
}

TEST ("audio UAT 23 December: an MP3 to a loudness keeps under -1 dBTP as it's played (its peaks were past what was measured before it was made)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songIn (c, "Peaks");
    // Short bright bursts between quiet: what an MP3 changes the peaks of the most.
    Buffer b (2, 48000 * 3);
    std::uint32_t r = 12345;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        r = r * 1664525u + 1013904223u;
        const float x = (float) (std::int32_t) r / 2147483648.0f, v = std::clamp (x * 6.0f, -1.0f, 1.0f) * (i % 12000 < 900 ? 0.9f : 0.02f);
        for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, v);
    }
    trackOf (c, "Bursts", wav (b, 48000, "for-peaks.wav"), 3.0);
    c.refresh();
    Engine::RenderOptions o;
    o.start = 0; o.end = 3.0; o.tail = 0; o.format = "mp3"; o.loudnessTarget = -9;
    const auto f = dir.getChildFile ("loud.mp3");
    CHECK (c.exportAudio (f, o, false));
    auto reader = kf::audio::Reader::openAny (f);
    CHECK (reader != nullptr);
    if (reader == nullptr) return;
    Buffer back (2, (int) reader->lengthInSamples);
    CHECK (reader->read (back.getArrayOfWritePointers(), 2, 0, back.getNumSamples()));
    const auto m = loudness::measure (back.getReadPointer (0), back.getReadPointer (1), back.getNumSamples(), 48000);
    std::printf ("    played: %.2f LUFS, %.2f dBTP; said: %s\n", m.integrated, m.truePeak, c.message.toRawUTF8());
    CHECK (m.truePeak < -0.9);
    CHECK (std::abs (m.integrated - engine.lastExportLoudness) < 0.3);
}

TEST ("audio UAT 23 December: The Mix asks how many bits, and remembers")
{
    theme::LookAndFeel look;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    testing::MainHeld w (c);
    w.setSize (1440, 900);
    w->exportAudio (false);
    auto* asked = uikf::askedOnScreen();
    CHECK (asked != nullptr);
    if (asked == nullptr) return;
    CHECK_EQ (asked->question().chosen ("bits"), 1);   // 24, as it was
    testing::keptUi::show ("export-the-mix-bits", w.snapshot (2.0f));
    asked->answer (0);
    for (int i = 0; i < 100 && uikf::askedOnScreen() != nullptr; ++i) kf::messages::runDispatchLoopUntil (20);
}

TEST ("audio UAT 23 December: stems that add up do with a plug-in that never plays twice the same, and The Rest is only the rest")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songIn (c, "Chance");
    const Id a = trackOf (c, "Synth", wav (tone (220, 48000, 1.0), 48000, "for-chance-a.wav"), 1.0);
    const Id b = trackOf (c, "Bass", wav (tone (55, 48000, 1.0, 0.3), 48000, "for-chance-b.wav"), 1.0);
    c.project.track (a)->devices.push_back (builtIn (c.project, "test-chance"));
    c.project.track (b)->devices.push_back (builtIn (c.project, "test-chance"));
    c.project.track (a)->volumeDb = -4;
    c.project.track (b)->pan = 0.3f;
    c.refresh();
    for (const bool tail : { false, true })
    {
        ExportJob j;
        j.name = "Stems";
        j.what = ExportJob::What::AddingStems;
        j.ringOut = tail;
        CHECK (c.exportJob (j, dir));
        const auto sub = dir.getChildFile ("Chance - Stems");
        auto r = kf::audio::Reader::openAny (sub.getChildFile ("The Rest (Master and Shared Effects).wav"));
        CHECK (r != nullptr);
        if (r == nullptr) return;
        Buffer rest (2, (int) r->lengthInSamples);
        r->read (rest.getArrayOfWritePointers(), 2, 0, rest.getNumSamples());
        const double most = std::max (loudest (rest.getReadPointer (0), 0, rest.getNumSamples()), loudest (rest.getReadPointer (1), 0, rest.getNumSamples()));
        std::printf ("    The Rest peaks at %.1f dB\n", most);
        CHECK (most < -120.0);
        auto s = kf::audio::Reader::openAny (sub.getChildFile ("Synth.wav"));
        CHECK (s != nullptr);
        if (s == nullptr) return;
        Buffer synth (2, (int) s->lengthInSamples);
        s->read (synth.getArrayOfWritePointers(), 2, 0, synth.getNumSamples());
        CHECK (std::abs (heard (synth.getReadPointer (0), 4800, 43200, 220, 48000, 0.5).level + 4.0) < 0.1);
    }
    // The song's as it was: nothing frozen, its plug-ins loaded.
    CHECK (! c.project.track (a)->frozen);
    CHECK (engine.deviceInstance (c.project.track (a)->devices.front().id) != nullptr);
}

TEST ("audio UAT 23 December: a frozen track's devices say it's frozen, not that they aren't installed")
{
    testing::TheLook look;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "Frozen rack");
    const Id t = trackOf (c, "Tone", wav (tone (220, 48000, 0.5), 48000, "for-rack.wav"), 0.5);
    c.project.track (t)->devices.push_back (builtIn (c.project, "test-chance"));
    c.focusTrack = t;
    c.refresh();
    c.freeze (t, true);
    CHECK (c.project.track (t)->frozen);
    testing::Held<DeviceRack> rack (c);
    rack.setSize (1200, 300);
    kf::messages::runDispatchLoopUntil (50);
    c.refresh();
    kf::messages::runDispatchLoopUntil (50);
    kf::draw::List list;
    rack.window.paint (list, rack->localBounds());
    String said;
    for (const auto& x : list.texts) said << x.text << "\n";
    CHECK (said.contains ("frozen"));
    CHECK (! said.contains ("isn't installed"));
}

TEST ("audio UAT 23 December: Did every export says which were held under their loudness by their peaks")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songIn (c, "Held");
    Buffer b (2, 48000 * 2);
    b.clear();
    for (int i = 0; i < b.getNumSamples(); i += 6000) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.9f);   // all peak
    trackOf (c, "Clicks", wav (b, 48000, "for-held.wav"), 2.0);
    c.refresh();
    ExportJob loud, plain;
    loud.name = "Loud"; loud.loudness = -14; loud.ringOut = false;
    plain.name = "Plain"; plain.ringOut = false;
    c.project.exportQueue = { loud, plain };
    CHECK (c.runExportQueue (dir));
    std::printf ("    %s\n", c.message.toRawUTF8());
    CHECK (c.message.contains ("Loud"));
    CHECK (c.message.contains ("held back"));
    CHECK (! c.message.contains ("Plain"));
}

TEST ("audio UAT 23 December: Every Track makes no files of silence, and two tracks of one name are two files")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songIn (c, "Every");
    const auto sound = wav (tone (440, 48000, 0.5), 48000, "for-every.wav");
    trackOf (c, "Vox", sound, 0.5);
    trackOf (c, "Vox", sound, 0.5);
    edit::addTrack (c.project, TrackKind::Track, "Nothing");
    edit::addTrack (c.project, TrackKind::Return, "Reverb");
    c.refresh();
    Engine::RenderOptions o;
    o.start = 0; o.end = 0.5; o.tail = 0; o.format = "wav";
    CHECK (c.exportAudio (dir.getChildFile ("Song.wav"), o, true));
    String names;
    int n = 0;
    for (const auto& f : dir.findChildFiles (File::findFiles, false, "*.wav")) { names << f.getFileName() << "; "; ++n; }
    std::printf ("    %s\n    %s\n", names.toRawUTF8(), c.message.toRawUTF8());
    CHECK_EQ (n, 2);
    CHECK (! names.contains ("Nothing"));
}

TEST ("audio UAT 23 December: the song's details go into an AIFF and a FLAC, as into a WAV and an MP3")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songIn (c, "Details");
    c.project.metadata.title = "Night Drive";
    c.project.metadata.artist = "Someone";
    c.project.metadata.album = "First";
    c.project.metadata.comment = "Odd";
    c.project.metadata.year = 2026;
    c.project.metadata.isrc = "GBABC2600001";
    trackOf (c, "Tone", wav (tone (440, 48000, 0.5), 48000, "for-details.wav"), 0.5);
    c.refresh();
    Engine::RenderOptions o;
    o.start = 0; o.end = 0.5; o.tail = 0;
    for (const char* format : { "aiff", "flac" })
    {
        o.format = format;
        const auto f = dir.getChildFile (String ("Song.") + format);
        CHECK (c.exportAudio (f, o, false));
        const auto bytes = bytesOf (f);
        for (const char* said : { "Night Drive", "Someone", "First", "Odd", "2026", "GBABC2600001" })
        {
            const bool there = bytes.find (said) != std::string::npos;
            if (! there) std::printf ("    %s has no %s\n", format, said);
            CHECK (there);
        }
        auto r = kf::audio::Reader::openAny (f);
        CHECK (r != nullptr);
        if (r == nullptr) continue;
        CHECK_EQ ((int) r->lengthInSamples, 24000);
        Buffer b (2, 24000);
        CHECK (r->read (b.getArrayOfWritePointers(), 2, 0, 24000));
        CHECK (heard (b.getReadPointer (0), 2400, 21600, 440, 48000, 0.5).added < -120.0);
    }
}

TEST ("audio UAT 23 December: an export at another rate than the song's says so")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songIn (c, "Rates");
    c.project.sampleRate = 44100;
    trackOf (c, "Tone", wav (tone (440, 48000, 0.5), 48000, "for-rates.wav"), 0.5);
    RateDevice d (48000);
    plugIn (engine, c, d);
    Engine::RenderOptions o;
    o.start = 0; o.end = 0.5; o.tail = 0; o.format = "wav";
    CHECK (c.exportAudio (dir.getChildFile ("Song.wav"), o, false));
    std::printf ("    %s\n", c.message.toRawUTF8());
    CHECK (c.message.contains ("48 kHz"));
    CHECK (c.message.contains ("44.1 kHz"));
    c.project.sampleRate = 48000;
    CHECK (c.exportAudio (dir.getChildFile ("Song.wav"), o, false));
    CHECK (! c.message.contains ("kHz"));
}

TEST ("audio UAT 23 December: turning Warp off on a transposed clip says its transposing is kept for when it's warped again")
{
    testing::TheLook look;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    songIn (c, "Transposed");
    const Id t = trackOf (c, "Tone", wav (tone (220, 48000, 1.0), 48000, "for-transposed.wav"), 1.0);
    const Id id = c.project.track (t)->clips().front().id;
    c.project.clip (id)->audio.transpose = 3;
    c.project.clip (id)->audio.warp = WarpMode::Spectral;
    c.refresh();
    const auto off = [&] { const auto m = warpMenu (c, id); for (auto& i : m.items()) if (i.text.startsWith ("Off")) return i; return kf::ui::Menu::Item(); }();
    CHECK (off.action != nullptr);
    if (off.action == nullptr) return;
    off.action();
    std::printf ("    %s\n", c.message.toRawUTF8());
    CHECK (c.message.contains ("+3 semitones"));
    CHECK (std::abs (c.project.clip (id)->audio.transpose - 3.0) < 1.0e-9);
}

TEST ("audio UAT 23 December: a damaged song says so in plain words")
{
    for (const char* text : { "", "{\"kalibre\": 1, \"tracks\": [", "not a song", "{\"kalibre\": 1, \"tracks\": 7}" })
    {
        std::string error;
        const auto p = file::load (text, &error);
        if (! p) std::printf ("    %s\n", error.c_str());
        CHECK (! p || error.empty());
        CHECK (error.find ("json") == std::string::npos);
        CHECK (error.find ("exception") == std::string::npos);
    }
}
