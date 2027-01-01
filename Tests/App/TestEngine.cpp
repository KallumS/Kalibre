#include "References.h"
#include "Base64.h"
#include "Files.h"
#include "MidiBuffer.h"
#include <thread>
#include "Clock.h"
#include "Check.h"
#include "DeviceInstance.h"
#include "Words.h"
#include "Maths.h"
#include "AudioFormats.h"
#include "MadeDevice.h"
#include "KeptUi.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Demo.h"
#include "Engine.h"

using namespace kal;
using kf::String;
using kf::File;
namespace keptUi = kal::testing::keptUi;

namespace
{
File tempFolder()
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests");
    f.createDirectory();
    return f;
}

// A WAV with one full-scale click at `at` seconds.
File clickFile (double at, double rate = 48000)
{
    const auto f = tempFolder().getChildFile ("click" + String (at) + ".wav");
    f.deleteFile();
    kf::audio::Buffer<float> b (2, (int) (rate * 2));
    b.clear();
    b.setSample (0, (int) (at * rate), 1.0f);
    b.setSample (1, (int) (at * rate), 1.0f);
    kf::audio::WriterOptions wavOptions;
    wavOptions.sampleRate = rate;
    wavOptions.numChannels = 2;
    wavOptions.bitsPerSample = 32;
    if (auto w = kf::audio::Writer::wav (f, wavOptions)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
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

std::vector<int> clicksIn (const File& f)
{
    auto r = kf::audio::Reader::open (f);
    std::vector<int> at;
    if (! r) return at;
    kf::audio::Buffer<float> b (2, (int) r->lengthInSamples);
    r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
    for (int i = 0; i < b.getNumSamples(); ++i)
        if (std::abs (b.getSample (0, i)) > 0.2f) at.push_back (i);
    return at;
}
} // namespace

TEST ("engine: plug-in delay compensation lines up a delayed track with an undelayed one")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    const auto click = clickFile (0.5);
    const Id a = edit::addTrack (p, TrackKind::Track, "Dry");
    const Id b = edit::addTrack (p, TrackKind::Track, "Through a 300-sample plug-in");
    edit::addClip (p, a, audioClip (click, 0, PPQ * 4));
    edit::addClip (p, b, audioClip (click, 0, PPQ * 4));
    PluginRef lag;
    lag.format = "Kalibre";
    lag.identifier = "test-latency:300";
    lag.name = "Latency";
    edit::addDevice (p, b, lag, DeviceRole::AudioFx);
    // Half each, so the two together make one click of 1.0 only when lined up.
    p.track (a)->volumeDb = -6.0206;
    p.track (b)->volumeDb = -6.0206;
    p.track (a)->pan = p.track (b)->pan = 0;

    Engine::RenderOptions o;
    o.start = 0; o.end = 1.0; o.tail = 0.2; o.dither = false; o.bitDepth = 32;
    const auto out = tempFolder().getChildFile ("pdc.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    const auto clicks = clicksIn (out);
    CHECK_EQ (clicks.size(), size_t (1));            // one click, not two 300 samples apart
    if (! clicks.empty()) CHECK (std::abs (clicks.front() - 24000) <= 1);
}

TEST ("engine: a negative track delay plays a track early in a render")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    const auto click = clickFile (0.5);
    const Id t = edit::addTrack (p, TrackKind::Track, "Early");
    p.track (t)->delayMs = -125;
    edit::addClip (p, t, audioClip (click, PPQ, PPQ * 4));   // starts at 0.5 s; the click is 0.5 s in
    Engine::RenderOptions o;
    o.start = 0; o.end = 2.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = tempFolder().getChildFile ("delay.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    const auto clicks = clicksIn (out);
    CHECK_EQ (clicks.size(), size_t (1));
    if (! clicks.empty()) CHECK (std::abs (clicks.front() - (48000 - 6000)) <= 1);
}

TEST ("engine: folders inside folders sum into the master; muting a folder silences what's inside")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    const auto click = clickFile (0.25);
    const Id outer = edit::addTrack (p, TrackKind::Folder, "Outer");
    const Id inner = edit::addTrack (p, TrackKind::Folder, "Inner", 0, outer);
    const Id t = edit::addTrack (p, TrackKind::Track, "Deep", 0, inner);
    edit::addClip (p, t, audioClip (click, 0, PPQ * 2));
    Engine::RenderOptions o;
    o.start = 0; o.end = 0.5; o.tail = 0; o.dither = false; o.bitDepth = 32;
    kf::String error;
    const auto out = tempFolder().getChildFile ("folders.wav");
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    CHECK_EQ (clicksIn (out).size(), size_t (1));
    p.track (outer)->mute = true;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    CHECK_EQ (clicksIn (out).size(), size_t (0));
}

TEST ("engine: a deactivated plug-in is unloaded and comes back with its state")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p = demo::song();
    const Id keys = p.tracks[1].id;
    const Id dev = p.track (keys)->devices.front().id;
    engine.sync (p, keys, tempFolder());
    auto* morph = kfOf<MorphProcessor> (engine.deviceInstance (dev));
    CHECK (morph != nullptr);
    if (! morph) return;
    *morph->x = 0.75f;
    const auto state = engine.stateOf (dev);
    edit::setDeviceActive (p, dev, false, state);
    engine.sync (p, keys, tempFolder());
    CHECK (engine.deviceInstance (dev) == nullptr);
    edit::setDeviceActive (p, dev, true);
    engine.sync (p, keys, tempFolder());
    auto* back = kfOf<MorphProcessor> (engine.deviceInstance (dev));
    CHECK (back != nullptr);
    if (back) CHECK (std::abs (back->x->get() - 0.75f) < 1.0e-4f);
}

TEST ("engine: the X/Y morph plays its sample corners by the pad's weights")
{
    PluginManager plugins;
    DeviceInstance held (std::make_unique<MorphProcessor> (plugins));   // as the engine holds it (stage 6)
    auto& morph = *kfOf<MorphProcessor> (&held);
    const auto click = clickFile (0.0);
    kf::String error;
    CHECK (morph.loadSample (0, click, error));   // A, top left
    held.setPlayConfigDetails (2, 2, 48000, 256);
    held.prepareToPlay (48000, 256);
    kf::audio::Buffer<float> b (2, 256);
    kf::midi::Buffer m;
    *morph.x = 0.0f; *morph.y = 1.0f;             // all A
    b.clear();
    m.addEvent (kf::midi::Message::noteOn (1, 60, 1.0f), 0);
    held.processBlock (b, m);
    CHECK (std::abs (b.getSample (0, 0) - 1.0f) < 0.01f);
    *morph.x = 1.0f; *morph.y = 0.0f;             // all D: A silent
    b.clear();
    m.clear();
    m.addEvent (kf::midi::Message::noteOn (1, 60, 1.0f), 0);
    held.processBlock (b, m);
    CHECK (b.getMagnitude (0, 256) < 1.0e-6f);
}

TEST ("engine: a warped clip at half the tempo is twice as long")
{
    PluginManager plugins;
    Project p;
    p.tempo.setTempoAt (0, 60);
    CachedAudio src;
    src.sampleRate = 48000;
    src.buffer.setSize (2, 48000);
    for (int i = 0; i < 48000; ++i) { src.buffer.setSample (0, i, std::sin (i * 0.05f) * 0.5f); src.buffer.setSample (1, i, std::sin (i * 0.05f) * 0.5f); }
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.start = 0;
    c.audio.sourceBpm = 120;   // a second of a 120 BPM file is two beats
    c.length = PPQ * 2;
    for (auto mode : { WarpMode::Repitch, WarpMode::Granular, WarpMode::Spectral })
    {
        c.audio.warp = mode;
        auto out = AudioCache::render (src, c, p.tempo, 48000);
        // Two beats at 60 BPM: two seconds.
        CHECK (std::abs (out->buffer.getNumSamples() - 96000) < 10);
        CHECK (out->buffer.getRMSLevel (0, 24000, 48000) > 0.1f);
    }
}

TEST ("engine: a spectral warp keeps each sound at its moment: a click stretched, transposed, or both, comes where the tempo puts it, as with Repitch (Signalsmith's own delay was left in: 60 ms late, stretched)")
{
    // A click every half second in two seconds of 120 BPM: at 60 BPM each comes a second
    // apart, transposed or not, as in Repitch's. Spectral smears a click over its block,
    // so where it is is the middle of its energy.
    Project p;
    CachedAudio src;
    src.sampleRate = 48000;
    src.buffer.setSize (2, 96000);
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < 48; ++i)
            for (int c = 0; c < 2; ++c) src.buffer.setSample (c, 12000 + 24000 * k + i, 0.8f * std::sin (kf::twoPi<float> * (float) i / 48.0f));
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.audio.sourceBpm = 120;
    for (auto mode : { WarpMode::Repitch, WarpMode::Spectral })
    for (const auto& [bpm, semitones] : std::vector<std::pair<double, double>> { { 60, 0 }, { 120, 4 }, { 60, -5 }, { 90, 0 } })
    {
        c.audio.warp = mode;
        p.tempo.setTempoAt (0, bpm);
        c.audio.transpose = semitones;
        c.length = PPQ * 4;
        const double stretch = 120.0 / bpm;
        auto out = AudioCache::render (src, c, p.tempo, 48000);
        const int frames = out->buffer.getNumSamples();
        CHECK (std::abs (frames - (int) std::lround (96000 * stretch)) < 10);
        int worst = 0;
        for (int k = 0; k < 4; ++k)
        {
            // Where the click's loudness is, as the middle of its energy in a window around it.
            const int at = (int) std::lround ((12000 + 24000 * k + 24) * stretch);
            double sum = 0, weighted = 0;
            for (int i = kf::largest (0, at - 4800); i < kf::smallest (frames, at + 4800); ++i)
            {
                const double e = (double) out->buffer.getSample (0, i) * out->buffer.getSample (0, i);
                sum += e;
                weighted += e * i;
            }
            const int heard = sum > 0 ? (int) std::lround (weighted / sum) : -1;
            worst = kf::largest (worst, std::abs (heard - at));
        }
        std::printf ("    %s, %g BPM, %+g semitones: each click within %d samples of its moment\n", mode == WarpMode::Spectral ? "spectral" : "repitch", bpm, semitones, worst);
        CHECK (worst <= 96);   // 2 ms (25 samples, 0.5 ms, on 21 December)
    }
}

#include "Controller.h"

TEST ("engine: freezing a track renders it with its plug-ins and unloads them")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const auto click = clickFile (0.5);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Frozen");
    edit::addClip (c.project, t, audioClip (click, 0, PPQ * 4));
    PluginRef lag;
    lag.format = "Kalibre";
    lag.identifier = "test-latency:100";
    const Id dev = edit::addDevice (c.project, t, lag, DeviceRole::AudioFx);
    c.refresh();
    CHECK (engine.deviceInstance (dev) != nullptr);
    c.freeze (t, true);
    CHECK (c.project.track (t)->frozen);
    CHECK (engine.deviceInstance (dev) == nullptr);
    const File frozen (c.project.track (t)->frozenFile);
    CHECK (frozen.existsAsFile());
    const auto clicks = clicksIn (frozen);
    CHECK_EQ (clicks.size(), size_t (1));
    if (! clicks.empty()) CHECK (std::abs (clicks.front() - 24000) <= 1);   // the plug-in's delay compensated
    c.freeze (t, false);
    CHECK (engine.deviceInstance (dev) != nullptr);
}

TEST ("engine: a track's sound reaches another track's plug-in through its sidechain, lined up")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    const auto click = clickFile (0.5);
    const Id kick = edit::addTrack (p, TrackKind::Track, "Kick");
    edit::addClip (p, kick, audioClip (click, 0, PPQ * 4));
    // The kick goes through a 200-sample plug-in, and is kept out of the mix
    // itself: it's heard only through the other track's sidechain.
    PluginRef lag;
    lag.format = "Kalibre";
    lag.identifier = "test-latency:200";
    edit::addDevice (p, kick, lag, DeviceRole::AudioFx);
    const Id bass = edit::addTrack (p, TrackKind::Track, "Bass");
    edit::addClip (p, bass, audioClip (click, 0, PPQ * 4));
    PluginRef sc;
    sc.format = "Kalibre";
    sc.identifier = "test-sidechain";
    const Id dev = edit::addDevice (p, bass, sc, DeviceRole::AudioFx);
    p.device (dev)->sidechainFrom = kick;
    p.track (kick)->output = bass;   // not into the master: send it somewhere it's replaced
    Engine::RenderOptions o;
    o.start = 0; o.end = 1.0; o.tail = 0.2; o.dither = false; o.bitDepth = 32;
    const auto out = tempFolder().getChildFile ("sidechain.wav");
    kf::String error;
    // The kick routed into the bass track and also into its sidechain: allowed, it's not a loop.
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    CHECK (engine.sidechainChannels (dev) == 2);
    p.track (kick)->output = 0;
    p.track (kick)->volumeDb = 0;
    p.track (kick)->mute = false;
    // Now: master hears the kick (delayed by its plug-in, compensated) and the bass track's sidechain copy of it.
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    const auto clicks = clicksIn (out);
    CHECK_EQ (clicks.size(), size_t (1));
    auto r = kf::audio::Reader::open (out);
    kf::audio::Buffer<float> b (2, (int) r->lengthInSamples);
    r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
    if (! clicks.empty()) CHECK (std::abs (b.getSample (0, clicks.front()) - 2.0f) < 0.01f);   // both, together
}

TEST ("midi learn: a learned controller moves a track's volume, pan and mute")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const Id t = c.project.tracks.front().id;
    c.touchedMix (t, AutoTarget::Kind::Volume, "Volume");
    c.learnLastTouched();
    CHECK (engine.learning.load());
    engine.learning = false;
    engine.onLearned (1, 7);
    CHECK_EQ (c.project.midiMappings.size(), size_t (1));
    c.mapped (c.project.midiMappings[0], 60.0 / 66.0);
    CHECK (std::abs (c.project.track (t)->volumeDb) < 1e-6);
    CHECK (std::abs (engine.fader (t)->volumeDb.load()) < 1e-6f);
    c.touchedMix (t, AutoTarget::Kind::Mute, "Mute");
    engine.onLearned (1, 20);
    CHECK_EQ (c.project.midiMappings.size(), size_t (2));
    c.mapped (c.project.midiMappings[1], 1.0);
    CHECK (c.project.track (t)->mute);
    c.forgetMapping (0);
    CHECK_EQ (c.project.midiMappings.size(), size_t (1));
}

TEST ("loudness: an export at -14 LUFS comes out at -14 LUFS, and the master's meter reads it")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    // Four seconds of a 997 Hz tone at -30 dBFS.
    const auto f = tempFolder().getChildFile ("tone.wav");
    f.deleteFile();
    kf::audio::Buffer<float> b (2, 48000 * 4);
    for (int k = 0; k < b.getNumSamples(); ++k)
        for (int ch = 0; ch < 2; ++ch) b.setSample (ch, k, 0.0316f * std::sin (2.0f * 3.14159265f * 997.0f * (float) k / 48000.0f));
    {
        kf::audio::WriterOptions wavOptions;
        wavOptions.sampleRate = 48000;
        wavOptions.numChannels = 2;
        wavOptions.bitsPerSample = 32;
        if (auto w = kf::audio::Writer::wav (f, wavOptions)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    }
    const Id t = edit::addTrack (p, TrackKind::Track, "Tone");
    edit::addClip (p, t, audioClip (f, 0, PPQ * 8));
    Engine::RenderOptions o;
    o.start = 0; o.end = 4.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    o.loudnessTarget = -14.0;
    const auto out = tempFolder().getChildFile ("loud.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    auto r = kf::audio::Reader::open (out);
    kf::audio::Buffer<float> got (2, (int) r->lengthInSamples);
    r->read (got.getArrayOfWritePointers(), got.getNumChannels(), 0, got.getNumSamples(), true);
    const auto measured = loudness::measure (got.getReadPointer (0), got.getReadPointer (1), got.getNumSamples(), 48000);
    CHECK (std::abs (measured.integrated + 14.0) < 0.2);
    // The master fader measured the render as it went: about -30 LUFS before the gain.
    CHECK (std::abs (engine.fader (p.master.id)->loudnessMeter.integrated() + 30.0) < 0.5);
}

TEST ("automation: a mute lane silences a click; a send lane's level is followed; the plug-in's time is counted")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    const auto click = clickFile (0.5);
    const Id t = edit::addTrack (p, TrackKind::Track, "Muted by automation");
    edit::addClip (p, t, audioClip (click, 0, PPQ * 4));
    PluginRef lag;
    lag.format = "Kalibre";
    lag.identifier = "test-latency:10";
    lag.name = "Latency";
    const Id dev = edit::addDevice (p, t, lag, DeviceRole::AudioFx);
    AutoTarget mute;
    mute.kind = AutoTarget::Kind::Mute;
    auto& lane = edit::laneFor (*p.track (t), mute, 0.0);
    lane.id = p.newId();
    edit::addPoint (lane, { 0, 1.0, 0, true });   // muted from the start
    Engine::RenderOptions o;
    o.start = 0; o.end = 1.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = tempFolder().getChildFile ("mute-auto.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    CHECK (clicksIn (out).empty());

    // Unmuted at 0.25 s (half a beat at 120): the click at 0.5 s is heard.
    edit::addPoint (lane, { PPQ / 2, 0.0, 0, true });
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    CHECK_EQ (clicksIn (out).size(), size_t (1));
    CHECK (engine.deviceInstance (dev) != nullptr);   // the plug-in itself, not its stopwatch
}

#include "BuiltinInstruments.h"

TEST ("instruments: the built-in synth and sampler play a track's notes")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Synth");
    edit::addDevice (p, t, synthRef(), DeviceRole::Instrument);
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 4);
    edit::addNote (p, clip, { .start = 0, .length = PPQ, .pitch = 57, .velocity = 110 });
    Engine::RenderOptions o;
    o.start = 0; o.end = 1.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = tempFolder().getChildFile ("synth.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    auto peakOf = [] (const File& f, double from, double to)
    {
        auto r = kf::audio::Reader::open (f);
        if (! r) return 0.0f;
        kf::audio::Buffer<float> b (2, (int) r->lengthInSamples);
        r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
        const int a = (int) (from * r->sampleRate), z = std::min (b.getNumSamples(), (int) (to * r->sampleRate));
        return z > a ? b.getMagnitude (a, z - a) : 0.0f;
    };
    CHECK (peakOf (out, 0.05, 0.4) > 0.05f);    // the note sounds
    CHECK (peakOf (out, 0.95, 1.0) < 0.01f);    // and has stopped by the end

    // The sampler, with a click as its sample, played an octave up: twice as fast, still one click.
    Project q;
    const Id s = edit::addTrack (q, TrackKind::Track, "Sampler");
    const Id dev = edit::addDevice (q, s, samplerRef(), DeviceRole::Instrument);
    KalibreSampler loader;
    kf::String err;
    CHECK (loader.load (clickFile (0.5), err));
    const auto kept = loader.getState();
    q.device (dev)->state = kf::base64::blockToText (kept.data(), kept.size());
    const Id c2 = edit::addMidiClip (q, s, 0, PPQ * 4);
    edit::addNote (q, c2, { .start = 0, .length = PPQ * 2, .pitch = 72, .velocity = 127 });
    const auto out2 = tempFolder().getChildFile ("sampler.wav");
    CHECK (engine.render (q, tempFolder(), out2, o, {}, error));
    const auto clicks = clicksIn (out2);
    CHECK (! clicks.empty());
    if (! clicks.empty()) CHECK (std::abs (clicks.front() - 12000) <= 2);   // 0.5 s of sample in 0.25 s
}

#include "HardwareInsert.h"

namespace
{
std::vector<float> peaksPerChannel (const File& f, int& channels)
{
    auto r = kf::audio::Reader::open (f);
    std::vector<float> out;
    channels = r ? (int) r->numChannels : 0;
    if (! r) return out;
    kf::audio::Buffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
    for (int ch = 0; ch < b.getNumChannels(); ++ch) out.push_back (b.getMagnitude (ch, 0, b.getNumSamples()));
    return out;
}
} // namespace

TEST ("surround: a 5.1 mix exports six channels, a track ahead in the centre and one behind left in the left surround")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    p.surround = SurroundFormat::Surround51;
    const auto click = clickFile (0.5);
    const Id a = edit::addTrack (p, TrackKind::Track, "Ahead");
    edit::addClip (p, a, audioClip (click, 0, PPQ * 4));
    Engine::RenderOptions o;
    o.start = 0; o.end = 1.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = tempFolder().getChildFile ("surround.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    int channels = 0;
    auto pk = peaksPerChannel (out, channels);
    CHECK_EQ (channels, 6);
    if (pk.size() == 6)
    {
        CHECK (pk[2] > 0.9f);                       // centre
        CHECK (pk[0] < 0.01f && pk[1] < 0.01f && pk[4] < 0.01f);
    }
    p.track (a)->pan = -0.94;
    p.track (a)->frontBack = -0.34;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    pk = peaksPerChannel (out, channels);
    if (pk.size() == 6) CHECK (pk[4] > 0.85f && pk[2] < 0.01f);
}

TEST ("routing: an instrument's second output plays on a track of its own; a hardware insert passes sound through when exporting")
{
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    const Id main = edit::addTrack (p, TrackKind::Track, "Multi");
    PluginRef multi;
    multi.format = "Kalibre";
    multi.identifier = "test-multiout";
    multi.name = "Multi-Out Test";
    multi.isInstrument = true;
    const Id dev = edit::addDevice (p, main, multi, DeviceRole::Instrument);
    Engine::RenderOptions o;
    o.start = 0; o.end = 0.5; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = tempFolder().getChildFile ("multiout.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    int channels = 0;
    auto pk = peaksPerChannel (out, channels);
    CHECK (! pk.empty() && pk[0] < 0.001f);         // only its main output: silent
    const Id aux = edit::addTrack (p, TrackKind::Track, "Multi 3-4");
    p.track (aux)->sourceDevice = dev;
    p.track (aux)->sourcePair = 1;
    edit::addDevice (p, aux, hardwareInsertRef(), DeviceRole::AudioFx);
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    pk = peaksPerChannel (out, channels);
    // 0.25 through the pan law's centre (+3 dB on each side of -3 dB): 0.25 at unity.
    CHECK (! pk.empty() && std::abs (pk[0] - 0.25f) < 0.01f);
}

TEST ("chance and timing: an export plays each note as often as its chance says, each within its timing range (decision 0061)")
{
    PluginManager plugins;
    Engine engine (plugins);
    // The sampler, with a click 50 ms into its sample: each note played leaves a click.
    auto make = [] (Project& q, int chance, double timingMs)
    {
        q.tempo.setTempos ({ { 0, 120.0, false } });
        const Id s = edit::addTrack (q, TrackKind::Track, "Hats");
        const Id dev = edit::addDevice (q, s, samplerRef(), DeviceRole::Instrument);
        KalibreSampler loader;
        kf::String err;
        loader.load (clickFile (0.05), err);
        const auto kept = loader.getState();
        q.device (dev)->state = kf::base64::blockToText (kept.data(), kept.size());
        const Id c = edit::addMidiClip (q, s, 0, PPQ * 64);
        for (int i = 0; i < 40; ++i)
        {
            Note n;
            n.start = PPQ + PPQ * i;     // every half second from 0.5 s
            n.length = PPQ / 2;
            n.pitch = 60;
            n.velocity = 127;
            n.chance = chance;
            n.timingMs = timingMs;
            edit::addNote (q, c, n);
        }
    };
    Engine::RenderOptions o;
    o.start = 0; o.end = 21.5; o.tail = 0; o.dither = false; o.bitDepth = 32;
    kf::String error;
    // A click is one sample loud; count those apart from each other.
    auto clicks = [] (const File& f)
    {
        std::vector<int> at;
        for (int i : clicksIn (f)) if (at.empty() || i - at.back() > 100) at.push_back (i);
        return at;
    };

    Project never;
    make (never, 0, 0);
    const auto f0 = tempFolder().getChildFile ("chance0.wav");
    CHECK (engine.render (never, tempFolder(), f0, o, {}, error));
    CHECK (clicks (f0).empty());

    Project half;
    make (half, 50, 0);
    const auto f50 = tempFolder().getChildFile ("chance50.wav");
    CHECK (engine.render (half, tempFolder(), f50, o, {}, error));
    const auto some = clicks (f50);
    CHECK (some.size() >= 8 && some.size() <= 32);

    Project loose;
    make (loose, 100, 20);
    const auto ft = tempFolder().getChildFile ("timing20.wav");
    CHECK (engine.render (loose, tempFolder(), ft, o, {}, error));
    const auto all = clicks (ft);
    CHECK_EQ (all.size(), size_t (40));
    int off = 0;
    for (size_t i = 0; i < all.size(); ++i)
    {
        const int written = (int) ((0.5 + 0.5 * (double) i + 0.05) * 48000);   // the note, then the click 50 ms into the sample
        const int d = all[i] - written;
        CHECK (std::abs (d) <= 20 * 48 + 2);
        if (std::abs (d) > 48) ++off;      // more than a millisecond away
    }
    CHECK (off > 20);   // most land off the grid, either way
}

#include "JsfxDevice.h"
#include "Editors.h"

TEST ("jsfx: the family's JSFX load, each with its sliders as parameters, and keep their state")
{
    for (auto& s : jsfxDevices())
    {
        testing::Made inst = makeJsfx (jsfxRef (s));
        CHECK (inst != nullptr);
        if (! inst) continue;
        const auto error = jsfxLoadError (*inst);
        CHECK (error.isEmpty());                            // compiled
        if (error.isNotEmpty()) { std::printf ("    %s didn't compile: %s\n", s.name, error.toRawUTF8()); continue; }
        // A JSFX with no settings at all (Legato Creator MIDI) has nothing more to check here.
        if (inst->getParameters().empty()) continue;
        inst->prepareToPlay (48000, 512);
        // A slider moved, saved, and loaded into a fresh one.
        auto* p = inst->getParameters()[0];
        p->setValueNotifyingHost (p->getValue() < 0.5f ? 0.8f : 0.2f);
        kf::audio::Buffer<float> b (2, 512);   // Kalibre's own, as the device takes (an API move, 0199 layer 7, piece 8)
        kf::midi::Buffer m;
        b.clear();
        inst->processBlock (b, m);
        const auto state = inst->getStateInformation();
        testing::Made again = makeJsfx (jsfxRef (s));
        again->setStateInformation (state.data(), (int) state.size());
        CHECK (std::abs (again->getParameters()[0]->getValue() - p->getValue()) < 0.01f);
        // Its window opens.
        auto e = testing::openedWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
        CHECK (*e && ! testing::generic (e->get()));
        if (*e) CHECK ((*e)->getWidth() >= s.minWidth && (*e)->getHeight() >= s.minHeight);
    }
}

TEST ("jsfx: Reese Basser and Instrument Creator play a note; Reverberator rings on after a click; Midi Evolver's notes play the synth")
{
    PluginManager plugins;
    Engine engine (plugins);
    auto find = [] (const char* id) -> const JsfxSpec& { for (auto& s : jsfxDevices()) if (String (s.id) == id) return s; return jsfxDevices().front(); };
    auto peakIn = [] (const File& f, double from, double to)
    {
        auto r = kf::audio::Reader::open (f);
        if (! r) return 0.0f;
        kf::audio::Buffer<float> b (2, (int) r->lengthInSamples);
        r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
        const int a = (int) (from * r->sampleRate), z = std::min (b.getNumSamples(), (int) (to * r->sampleRate));
        return z > a ? b.getMagnitude (a, z - a) : 0.0f;
    };
    Engine::RenderOptions o;
    o.start = 0; o.end = 2.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    kf::String error;

    for (const char* id : { "reese-basser", "instrument-creator" })
    {
        Project p;
        const Id t = edit::addTrack (p, TrackKind::Track, id);
        edit::addDevice (p, t, jsfxRef (find (id)), DeviceRole::Instrument);
        const Id clip = edit::addMidiClip (p, t, 0, PPQ * 4);
        edit::addNote (p, clip, { .start = 0, .length = PPQ * 2, .pitch = 48, .velocity = 110 });
        const auto out = tempFolder().getChildFile (String (id) + ".wav");
        CHECK (engine.render (p, tempFolder(), out, o, {}, error));
        const float peak = peakIn (out, 0.0, 1.0);
        CHECK (peak > 0.01f);
        if (peak <= 0.01f) std::printf ("    %s: peak %f\n", id, peak);
    }

    {
        Project p;
        const Id t = edit::addTrack (p, TrackKind::Track, "Reverb");
        edit::addClip (p, t, audioClip (clickFile (0.1), 0, PPQ * 4));
        edit::addDevice (p, t, jsfxRef (find ("reverberator")), DeviceRole::AudioFx);
        const auto out = tempFolder().getChildFile ("reverberator.wav");
        CHECK (engine.render (p, tempFolder(), out, o, {}, error));
        const float tail = peakIn (out, 0.4, 1.5);
        CHECK (tail > 0.0005f);                      // the click rings on in the material
        if (tail <= 0.0005f) std::printf ("    reverberator tail %f\n", tail);
    }

    {
        Project p;
        const Id t = edit::addTrack (p, TrackKind::Track, "Evolving");
        edit::addDevice (p, t, jsfxRef (find ("midi-evolver")), DeviceRole::MidiFx);
        edit::addDevice (p, t, synthRef(), DeviceRole::Instrument);
        const Id clip = edit::addMidiClip (p, t, 0, PPQ * 8);
        for (int pitch : { 48, 52, 55 }) edit::addNote (p, clip, { .start = 0, .length = PPQ * 6, .pitch = pitch, .velocity = 100 });
        o.end = 3.0;
        const auto out = tempFolder().getChildFile ("evolver.wav");
        CHECK (engine.render (p, tempFolder(), out, o, {}, error));
        const float peak = peakIn (out, 0.0, 3.0);
        CHECK (peak > 0.01f);                         // the synth heard what Midi Evolver played
        if (peak <= 0.01f) std::printf ("    evolver: peak %f\n", peak);
    }
}

TEST ("jsfx: Instrument Creator plays every note of a chord")
{
    // Its free voices were scored as the worst ones to take, so a chord was its last note.
    PluginManager plugins;
    Engine engine (plugins);
    const JsfxSpec* spec = nullptr;
    for (auto& s : jsfxDevices()) if (String (s.id) == "instrument-creator") spec = &s;
    CHECK (spec != nullptr);
    if (spec == nullptr) return;
    const std::vector<int> chord { 48, 55, 64, 71 };
    // How strong a pitch is in the chord without one of its notes (-1: the whole chord).
    auto strength = [&] (int pitch, int without)
    {
        Project p;
        const Id t = edit::addTrack (p, TrackKind::Track, "Chord");
        edit::addDevice (p, t, jsfxRef (*spec), DeviceRole::Instrument);
        const Id clip = edit::addMidiClip (p, t, 0, PPQ * 4);
        for (int n : chord) if (n != without) edit::addNote (p, clip, { .start = 0, .length = PPQ * 3, .pitch = n, .velocity = 100 });
        Engine::RenderOptions o;
        o.start = 0; o.end = 1.2; o.tail = 0; o.dither = false; o.bitDepth = 32;
        kf::String error;
        const auto out = tempFolder().getChildFile ("instrument-creator-chord.wav");
        CHECK (engine.render (p, tempFolder(), out, o, {}, error));
        auto r = kf::audio::Reader::open (out);
        if (! r) return 0.0;
        kf::audio::Buffer<float> b (2, (int) r->lengthInSamples);
        r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
        const int from = (int) (0.2 * r->sampleRate), n = b.getNumSamples() - from;
        const double hz = 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
        double best = 0;
        for (double f = hz * 0.98; f <= hz * 1.02; f += 0.5)      // an instrument is never quite in tune
        {
            double re = 0, im = 0;
            for (int i = 0; i < n; ++i)
            {
                const double w = 0.5 - 0.5 * std::cos (2 * 3.14159265358979 * i / n), a = 2 * 3.14159265358979 * f * i / r->sampleRate;
                re += w * b.getSample (0, from + i) * std::cos (a);
                im += w * b.getSample (0, from + i) * std::sin (a);
            }
            best = std::max (best, std::sqrt (re * re + im * im) / n);
        }
        return best;
    };
    for (int n : chord)
    {
        const double with = strength (n, -1), without = strength (n, n);
        CHECK (with > 0.0001 && with > 2 * without);
        if (! (with > 0.0001 && with > 2 * without)) std::printf ("    note %d: %f in the chord, %f without it\n", n, with, without);
    }
}

TEST ("jsfx: Instrument Creator's chords are turned down")
{
    // Eight notes were about 9 dB louder than one; its version 1.5 keeps them near it.
    PluginManager plugins;
    Engine engine (plugins);
    const JsfxSpec* spec = nullptr;
    for (auto& s : jsfxDevices()) if (String (s.id) == "instrument-creator") spec = &s;
    CHECK (spec != nullptr);
    if (spec == nullptr) return;
    auto level = [&] (const std::vector<int>& notes)
    {
        Project p;
        const Id t = edit::addTrack (p, TrackKind::Track, "Chord");
        edit::addDevice (p, t, jsfxRef (*spec), DeviceRole::Instrument);
        const Id clip = edit::addMidiClip (p, t, 0, PPQ * 4);
        for (int n : notes) edit::addNote (p, clip, { .start = 0, .length = PPQ * 3, .pitch = n, .velocity = 100 });
        Engine::RenderOptions o;
        o.start = 0; o.end = 1.2; o.tail = 0; o.dither = false; o.bitDepth = 32;
        kf::String error;
        const auto out = tempFolder().getChildFile ("instrument-creator-level.wav");
        CHECK (engine.render (p, tempFolder(), out, o, {}, error));
        auto r = kf::audio::Reader::open (out);
        if (! r) return 0.0;
        kf::audio::Buffer<float> b (2, (int) r->lengthInSamples);
        r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
        double sum = 0;
        const int from = (int) (0.3 * r->sampleRate);
        for (int i = from; i < b.getNumSamples(); ++i) sum += (double) b.getSample (0, i) * b.getSample (0, i) + (double) b.getSample (1, i) * b.getSample (1, i);
        return std::sqrt (sum / std::max (1, b.getNumSamples() - from));
    };
    double one = 0;
    for (int n : { 48, 60, 72 }) one += level ({ n }) / 3;
    const double louder = 20 * std::log10 (level ({ 48, 52, 55, 59, 62, 65, 69, 72 }) / one);
    CHECK (one > 0.001 && louder > -2 && louder < 6);
    if (! (one > 0.001 && louder > -2 && louder < 6)) std::printf ("    eight notes are %f dB from one of %f\n", louder, one);
}

TEST ("instant virtual instrument: built in, its parameters passed on, its window, its demo played, its state kept")
{
    testing::Made inst = makeInstantVirtualInstrument();
    CHECK (inst != nullptr);
    if (! inst) return;
    CHECK (inst->getParameters().size() >= 15);
    inst->prepareToPlay (48000, 512);
    CHECK (loadInstantVirtualInstrumentDemo (*inst));
    // Its analysis runs in the background: play a held note until it sounds (20 s at most).
    kf::audio::Buffer<float> b (2, 512);   // Kalibre's own, as the device takes (an API move, 0199 layer 7, piece 8)
    float heard = 0;
    for (int i = 0; i < 400 && heard < 0.01f; ++i)
    {
        kf::messages::runDispatchLoopUntil (50);
        kf::midi::Buffer m;
        if (i % 20 == 0) m.addEvent (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 110), 0);
        b.clear();
        inst->processBlock (b, m);
        heard = std::max (heard, b.getMagnitude (0, 512));
    }
    CHECK (heard > 0.01f);
    // A parameter set through Kalibre reaches it, and comes back from its saved state.
    int which = 0;
    for (int i = 0; i < (int) inst->getParameters().size(); ++i)
        if (inst->getParameters()[(size_t) i]->getName (40) == "Brightness") which = i;
    auto* p = inst->getParameters()[(size_t) which];
    CHECK_EQ (p->getName (40), kf::String ("Brightness"));
    p->setValueNotifyingHost (0.25f);
    const auto state = inst->getStateInformation();
    testing::Made again = makeInstantVirtualInstrument();
    again->setStateInformation (state.data(), (int) state.size());
    CHECK (std::abs (p->getValue() - 0.25f) < 0.01f);
    CHECK (std::abs (again->getParameters()[(size_t) which]->getValue() - 0.25f) < 0.01f);
    // Its own window, inside the device's; open, close, open again.
    for (int k = 0; k < 2; ++k)
    {
        auto e = testing::openedWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
        CHECK (*e && (*e)->children().size() == 1);
        CHECK (*e && (*e)->getWidth() > 300 && (*e)->getHeight() > 200);
    }
}

#include "LuaTool/LuaTool.h"

TEST ("lua tools: Starting Blocks, its Notation, Midi Catalogue, Good Idea and Orchestration Helper run their own scripts, play their block, keep their settings")
{
    for (const auto& spec : luaTools())
    {
        testing::Made inst = makeLuaTool (luaToolRef (spec));
        CHECK (inst != nullptr);
        if (! inst) continue;
        CHECK_EQ (luaToolError (*inst), String());
        if (luaToolError (*inst).isNotEmpty()) std::printf ("    %s: %s\n", spec.id, luaToolError (*inst).toRawUTF8());
        CHECK (inst->acceptsMidi() && inst->producesMidi());

        // Its window: the script draws a frame at least once a size.
        {
            auto e = testing::openedWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
            CHECK (*e && (*e)->getWidth() >= 320 && (*e)->getHeight() >= 240);
            kf::messages::runDispatchLoopUntil (200);
            CHECK_EQ (luaToolError (*inst), String());
        }

        // Orchestration Helper draws its page with gfx: something is on it.
        if (spec.gfx)
        {
            CHECK (luaToolRun (*inst, "return gfx.w").getIntValue() >= 320);
            CHECK (luaToolRun (*inst, "return gfx.texth").getIntValue() > 4);
        }

        // Audition plays the block through MIDI out. Midi Catalogue hands its
        // block over when Audition is clicked; the others as soon as they start.
        if (! spec.gfx)
        {
        if (String (spec.id) == "midi-catalogue" || String (spec.id) == "good-idea")
            luaToolRun (*inst, "host.setBlock({ { start = 0, len = 1, pitch = 64, vel = 90 } }, 4)");
        inst->prepareToPlay (48000, 512);
        CHECK_EQ (luaToolRun (*inst, "host.audition(true) return host.auditioning()"), String ("true"));
        kf::audio::Buffer<float> b (2, 512);   // Kalibre's own, as the device takes (an API move, 0199 layer 7, piece 8)
        int ons = 0;
        for (int i = 0; i < 400; ++i)   // about 4 s at 120 bpm: a block's worth
        {
            kf::midi::Buffer m;
            inst->processBlock (b, m);
            for (const auto meta : m) if (kf::midi::Message (meta.data, meta.numBytes).isNoteOn()) ++ons;
        }
        CHECK (ons > 0);
        if (ons == 0) std::printf ("    %s: no notes\n", spec.id);
        }

        // Its settings (REAPER's ExtState) go with the project.
        luaToolRun (*inst, "reaper.SetExtState('kalibre-test', 'k', 'kept', true)");
        const auto state = inst->getStateInformation();
        testing::Made again = makeLuaTool (luaToolRef (spec));
        again->setStateInformation (state.data(), (int) state.size());
        CHECK_EQ (luaToolRun (*again, "return reaper.GetExtState('kalibre-test', 'k')"), String ("kept"));
        CHECK_EQ (luaToolError (*again), String());
    }
}

#include "Uikf.h"
#include "Messages.h"
#include "Folders.h"

TEST ("Orchestration Helper 1.4 (0068): two instruments typed into its window are compared, an accented name is found, Command+D keeps the page, the same in every song")
{
    // Favourites and recent pages are Kalibre's own, one list for every song: none before this test or after it.
    const auto folder = kf::folders::support().getChildFile ("Data").getChildFile ("Orchestration Helper");
    const auto list = folder.getChildFile ("favourites.txt"), visited = folder.getChildFile ("recent.txt");
    struct Clean { kf::File f; Clean (kf::File file) : f (std::move (file)) { f.deleteFile(); } ~Clean() { f.deleteFile(); } } clean (list), cleanToo (visited);
    for (const auto& spec : luaTools())
    {
        if (String (spec.id) != "orchestration-helper") continue;
        testing::Made inst = makeLuaTool (luaToolRef (spec));
        CHECK (inst != nullptr);
        if (! inst) return;
        auto e = testing::openedWindow (*inst);
        CHECK (*e);
        if (! *e) return;
        e->setSize (480, 380);   // small, so a busy computer keeps up
        e->showOnScreen();       // a gfx tool draws only on screen
        // Until it's so, or ten seconds: how fast frames come is the computer's business.
        auto until = [] (const std::function<bool()>& done)
        {
            const auto start = kf::time::msCounterHiRes();
            while (! done() && kf::time::msCounterHiRes() - start < 10000.0) kf::messages::runDispatchLoopUntil (20);
            return done();
        };
        // The script's own view: the one that takes the keys.
        std::function<kf::ui::View* (kf::ui::View&)> taker = [&] (kf::ui::View& v) -> kf::ui::View*
        {
            for (auto* ch : v.children()) if (auto* t = taker (*ch)) return t;
            return v.keyPressed (kf::ui::Key (kf::ui::Key::escape)) ? &v : nullptr;
        };
        auto* view = taker (**e);
        CHECK (view != nullptr);
        if (view == nullptr) return;
        auto type = [&] (const std::u32string& s) { for (auto ch : s) view->keyPressed (kf::ui::Key (ch < 127 ? (int) ch : 0, {}, ch)); };
        // Whether it has drawn these words.
        luaToolRun (*inst, "seen = {} local draw = gfx.drawstr gfx.drawstr = function(s, ...) seen[tostring(s)] = true return draw(s, ...) end");
        auto shows = [&] (const char* what) { return luaToolRun (*inst, "return tostring(seen['" + String (what) + "'] == true)") == String ("true"); };
        // The list itself, and the list as a tool is given it.
        auto kept = [&] { return list.loadFileAsString().removeCharacters ("\r").replaceCharacter ('\n', '|'); };
        auto given = [] (DeviceInstance& d) { return luaToolRun (d, "return (reaper.GetExtState('OrchestrationHelper', 'favourites'):gsub('\\t', '|'))"); };
        // Another song's tool, started before anything is kept.
        testing::Made other = makeLuaTool (luaToolRef (spec));
        luaToolRun (*other, "startedOnce = true");

        type (U"dvo\u0159\u00e1k");
        CHECK (until ([&] { return shows ("dvo\xc5\x99\xc3\xa1k"); }));   // what was typed, in the box (the page has a capital)
        view->keyPressed (kf::ui::Key ('D', kf::ui::Modifiers (kf::ui::Modifiers::command), 0));
        CHECK (until ([&] { return kept().isNotEmpty(); }));
        const auto first = kept();
        CHECK (! first.containsChar ('/'));

        view->keyPressed (kf::ui::Key (kf::ui::Key::escape));
        type (U"flute vs oboe");
        view->keyPressed (kf::ui::Key ('D', kf::ui::Modifiers (kf::ui::Modifiers::command), 0));
        CHECK (until ([&] { return kept() != first; }));
        std::printf ("    favourites: %s\n", kept().toRawUTF8());
        CHECK_EQ (kept(), first + "flute/oboe|");

        // The other, which knows of neither, keeps one of its own: nothing is lost.
        luaToolRun (*other, "reaper.SetExtState('OrchestrationHelper', 'favourites', 'horn', true)");
        CHECK_EQ (kept(), first + "flute/oboe|horn|");
        // And takes it off again: only that one goes.
        luaToolRun (*other, "reaper.SetExtState('OrchestrationHelper', 'favourites', '', true)");
        CHECK_EQ (kept(), first + "flute/oboe|");
        // Its window opened, its script starts again and has them all; opened once more, it carries on.
        { auto w = testing::openedWindow (*other); }
        CHECK_EQ (luaToolRun (*other, "return tostring(startedOnce)"), String ("nil"));
        CHECK_EQ (given (*other), first + "flute/oboe");
        luaToolRun (*other, "startedOnce = true");
        { auto w = testing::openedWindow (*other); }
        CHECK_EQ (luaToolRun (*other, "return tostring(startedOnce)"), String ("true"));

        // A new song has them. A song saved with them and opened after they're gone doesn't bring them back.
        testing::Made fresh = makeLuaTool (luaToolRef (spec));
        CHECK_EQ (given (*fresh), first + "flute/oboe");
        const auto state = inst->getStateInformation();
        list.deleteFile();
        fresh->setStateInformation (state.data(), (int) state.size());
        CHECK_EQ (given (*fresh), String());

        // Recent: a page stayed on goes in by itself. Another song's tool puts its own before it.
        CHECK (until ([&] { return visited.loadFileAsString().startsWith ("flute/oboe"); }));
        auto recent = [&] { return visited.loadFileAsString().removeCharacters ("\r").replaceCharacter ('\n', '|'); };
        auto visit = [] (DeviceInstance& d, const char* pages) { luaToolRun (d, "reaper.SetExtState('OrchestrationHelper', 'recent', '" + String (pages) + "', true)"); };
        const auto was = recent();
        visit (*other, "horn");
        CHECK_EQ (recent(), "horn|" + was);
        testing::Made later = makeLuaTool (luaToolRef (spec));
        CHECK_EQ (luaToolRun (*later, "return (reaper.GetExtState('OrchestrationHelper', 'recent'):gsub('\\t', '|')) .. '|'"), "horn|" + was);
        // Eight at most, the newest first; one visited again only moves.
        for (auto* p : { "a", "b", "c", "d", "e", "f", "g", "h", "c" }) visit (*other, p);
        CHECK_EQ (recent(), String ("c|h|g|f|e|d|b|a|"));
        // Clear Recent in one song clears it for all.
        visit (*later, "");
        CHECK_EQ (recent(), String());
        CHECK_EQ (luaToolError (*inst), String());
        CHECK_EQ (luaToolError (*other), String());
        return;
    }
    CHECK (false);
}

TEST ("stage 6 (0199, layer 7, piece 6, step 9): a Lua tool's gfx.showmenu is Kalibre's own menu: REAPER's string's items, ticks, greyed ones, lines and submenus, the one chosen answered by its number")
{
    for (const auto& spec : luaTools())
    {
        if (! spec.gfx) continue;
        testing::Made inst = makeLuaTool (luaToolRef (spec));
        CHECK (inst != nullptr);
        if (! inst) continue;
        auto e = testing::openedWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
        kf::messages::runDispatchLoopUntil (100);
        std::string seen;
        std::function<void (const kf::ui::Menu&, const std::string&)> describe = [&] (const kf::ui::Menu& m, const std::string& in)
        {
            for (auto& i : m.items())
            {
                if (i.isSeparator()) { seen += in + "---|"; continue; }
                seen += in + i.text.toStdString() + (i.sub ? "" : " " + std::to_string (i.id)) + (i.ticked ? " ticked" : "") + (i.enabled ? "" : " greyed") + "|";
                if (i.sub) describe (*i.sub, in + "  ");
            }
        };
        // Chosen once it's open: Kalibre's own held open by the tests; anything else let go of.
        kf::messages::post ([&]
        {
            if (auto* m = uikf::heldMenu()) { describe (*m, ""); uikf::chooseInHeldMenu (5); }
            else uikf::dismissMenus();
        });
        const auto picked = luaToolRun (*inst, "gfx.x, gfx.y = 10, 20 return gfx.showmenu('First|!Second|#Greyed||>Sub|Inner|<Last|Third')");
        CHECK_EQ (seen, std::string ("First 1|Second 2 ticked|Greyed 3 greyed|---|Sub|  Inner 4|  Last 5|Third 6|"));
        CHECK_EQ (picked, String ("5"));
        CHECK (uikf::heldMenu() == nullptr);
        return;
    }
    CHECK (false);   // no Lua tool draws with gfx
}

TEST ("stage 6 (0199, layer 7, piece 6, step 9): a Lua tool's gfx frame is drawn by Kalibre as JUCE's Graphics drew it: the clear, rectangles filled and framed, a see-through triangle, words, words cut at their box")
{
    for (const auto& spec : luaTools())
    {
        if (! spec.gfx) continue;
        testing::Made inst = makeLuaTool (luaToolRef (spec));
        CHECK (inst != nullptr);
        if (! inst) continue;
        // Words measured by the system that draws them, whatever measurer the app has set (the
        // tests' stand-in gave 115.2 for this: the last letter cut off in Orchestration Helper).
        const auto measured = luaToolRun (*inst, "gfx.setfont (2, 'x', 24, string.byte ('b')) return gfx.measurestr ('WOODWIND')").getDoubleValue();
        const auto system = (double) kf::draw::systemMeasurer().layOut ("WOODWIND", kf::draw::Font { 24.0f, true }).width;
        CHECK (std::abs (measured - system) < 0.01);
        if (auto* to = std::getenv ("KALIBRE_TEST_PICTURES"))   // the script's own window, to look at
        {
            luaToolFrame (*inst, 1520, 1360, 2.0);
            luaToolFrame (*inst, 1520, 1360, 2.0).writePng (kf::File (kf::String (to)).getChildFile ("gfx-" + kf::String (spec.id) + ".png"));
        }
        // The script's own loop replaced by one that draws the same each frame.
        CHECK_EQ (luaToolRun (*inst, "local function draw() "
                                     "gfx.clear = 0x302010 "
                                     "gfx.set (0.9, 0.2, 0.1, 1) gfx.rect (10, 12, 80, 30, 1) "
                                     "gfx.set (0.1, 0.7, 0.3, 1) gfx.rect (100, 12, 60, 30, 0) "
                                     "gfx.set (0.2, 0.4, 0.9, 0.5) gfx.triangle (20, 60, 120, 60, 70, 110) "
                                     "gfx.set (1, 1, 1, 1) gfx.setfont (1, 'Arial', 16) gfx.x, gfx.y = 130, 70 gfx.drawstr ('Kalibre gfx') "
                                     "gfx.x, gfx.y = 10, 120 gfx.drawstr ('cut short by its box', 0, 90, 140) "
                                     "reaper.defer (draw) end "
                                     "reaper.defer (draw) return 'ok'"), String ("ok"));
        const int w = 240, h = 160;
        luaToolFrame (*inst, w, h, 1.0);   // the script's own last deferred frame, then ours
        const auto mine = luaToolFrame (*inst, w, h, 1.0);
        CHECK (mine.isValid() && mine.getWidth() == w && mine.getHeight() == h);
        if (! mine.isValid()) return;

        // JUCE's, as GfxTool drew it before step 9: kept as a picture for each system (its
        // words are the system's), drawn again while JUCE is here (0199 layer 7, piece 8, step d).
        kf::draw::Image juceLive;
        const auto theirs = keptUi::juceDrew ("lua/gfx-frame", juceLive);
        CHECK (theirs.isValid());
        if (! theirs.isValid()) return;
        auto theirPixel = [&] (int x, int y) { return theirs.pixel (x, y); };
        auto apartBy = [] (std::uint32_t a, std::uint32_t b)
        {
            int most = 0;
            for (int shift = 0; shift < 32; shift += 8) most = std::max (most, std::abs ((int) ((a >> shift) & 255) - (int) ((b >> shift) & 255)));
            return most;
        };
        const std::uint32_t clear = 0xff102030u;
        // The shapes pixel for pixel; the words where JUCE put them, as much ink (their edges'
        // smoothing is the system's own: the musician's "needn't match", 0197). Before step 9
        // the words' box cut their tails off (a "g" looked like a "q"): 941 pixels apart.
        int shapesApart = 0, inked = 0, pastBox = 0;
        struct Ink { double sum = 0, x = 0, y = 0; } words[2][2];   // [line][Kalibre's, JUCE's]
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const auto a = mine.pixel (x, y), b = theirPixel (x, y);
                const int line = (y >= 66 && y < 116 && x >= 126) ? 0 : y >= 116 ? 1 : -1;
                if (b != clear) ++inked;
                if (line < 0) { if (apartBy (a, b) > 8) ++shapesApart; continue; }
                for (int k = 0; k < 2; ++k)
                {
                    const double v = (double) apartBy (k == 0 ? a : b, clear);
                    words[line][k].sum += v; words[line][k].x += v * x; words[line][k].y += v * y;
                }
                if (y >= 116 && y < 144 && x >= 91 && a != clear) ++pastBox;
            }
        std::printf ("  %d inked pixels, %d of the shapes' apart\n", inked, shapesApart);
        CHECK (inked > 3000);
        CHECK_EQ (shapesApart, 0);
        for (auto& line : words)
        {
            const double mx = line[0].x / line[0].sum, my = line[0].y / line[0].sum, tx = line[1].x / line[1].sum, ty = line[1].y / line[1].sum;
            std::printf ("  words' ink %.0f against JUCE's %.0f, its middle (%.2f, %.2f) against (%.2f, %.2f)\n", line[0].sum, line[1].sum, mx, my, tx, ty);
            CHECK (line[1].sum > 1000 && std::abs (line[0].sum - line[1].sum) < line[1].sum * 0.08);
            // Across, as JUCE, within half a pixel; down, within a pixel: the Mac's own text puts
            // a line's foot on a whole pixel, where JUCE's softened it across two (kept: Kalibre's
            // windows have drawn their words so since 0197). Windows' DirectWrite weighs a letter's
            // softened edge apart from JUCE's own drawing into a picture: 0.42 across in Build 904
            // (the first limit, 0.4, was set from the Mac alone: corrected, the test being new).
            CHECK (std::abs (mx - tx) < 0.5 && std::abs (my - ty) < 1.0);
        }
        CHECK_EQ (pastBox, 0);
        return;
    }
    CHECK (false);   // no Lua tool draws with gfx
}

TEST ("lua tools: Insert at Cursor puts the block on the device's track at the playhead; Midi Catalogue's parts get a track each; one undo step")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Blocks");
    const auto find = [] (const char* id) { for (auto& s : luaTools()) if (String (s.id) == id) return luaToolRef (s); return PluginRef(); };
    const Id sb = edit::addDevice (c.project, t, find ("starting-blocks"), DeviceRole::MidiFx);
    c.refresh();
    auto* inst = engine.deviceInstance (sb);
    CHECK (inst != nullptr);
    if (! inst) return;
    c.locate (PPQ * 8);

    const String one = "return dofile('<embedded>/tools/starting-blocks/sb_place.lua').insert({ name = 'Lift', beats = 4, "
                       "notes = { { start = 0, len = 1, pitch = 60, vel = 100 }, { start = 1.5, len = 0.5, pitch = 64, vel = 90 } } })";
    CHECK_EQ (luaToolRun (*inst, one), String ("0"));   // Place.OK
    // A script's own files found with Windows' separator too: Lua's package.config says "\\" there,
    // and Orchestration Helper built its data file's path with it (0129: on Windows it hung).
    CHECK_EQ (luaToolRun (*inst, "return type (dofile ('<embedded>/tools/starting-blocks\\\\sb_place.lua'))"), String ("table"));

    const auto& clips = c.project.track (t)->clips();
    CHECK_EQ (clips.size(), size_t (1));
    if (clips.size() == 1)
    {
        CHECK_EQ (clips[0].start, PPQ * 8);
        CHECK_EQ (clips[0].length, PPQ * 4);
        CHECK_EQ (clips[0].name, std::string ("Lift"));
        CHECK_EQ (clips[0].midi.notes.size(), size_t (2));
        if (clips[0].midi.notes.size() == 2) CHECK_EQ (clips[0].midi.notes[1].start, PPQ * 3 / 2);
    }
    CHECK (c.undo());
    CHECK (c.project.track (t)->clips().empty());

    // Midi Catalogue's block across a section: one new track per instrument.
    const Id mc = edit::addDevice (c.project, t, find ("midi-catalogue"), DeviceRole::MidiFx);
    c.refresh();
    auto* cat = engine.deviceInstance (mc);
    CHECK (cat != nullptr);
    if (! cat) return;
    const size_t before = c.project.tracks.size();
    const String parts = "local n = { start = 0, len = 2, pitch = 67, vel = 100 } "
                         "return dofile('<embedded>/tools/midi-catalogue/mc_place.lua').insert({ name = 'Swell', beats = 8, notes = { n, n }, "
                         "parts = { { name = 'Violin I', notes = { n } }, { name = 'Viola', notes = { n } } } })";
    CHECK_EQ (luaToolRun (*cat, parts), String ("0"));
    CHECK_EQ (c.project.tracks.size(), before + 2);
    const int at = c.project.indexOf (t);
    if (at >= 0 && (size_t) at + 2 < c.project.tracks.size())
    {
        CHECK_EQ (c.project.tracks[(size_t) at + 1].name, std::string ("Violin I"));
        CHECK_EQ (c.project.tracks[(size_t) at + 2].name, std::string ("Viola"));
        CHECK_EQ (c.project.tracks[(size_t) at + 1].clips().size(), size_t (1));
    }
    CHECK (c.undo());
    CHECK_EQ (c.project.tracks.size(), before);
}

#include "BuiltinInstruments.h"

namespace
{
kf::audio::Buffer<float> readAll (const File& f)
{
    auto r = kf::audio::Reader::open (f);
    kf::audio::Buffer<float> b;
    if (! r) return b;
    b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
    return b;
}

PluginRef kalibre (const char* id) { PluginRef r; r.format = "Kalibre"; r.identifier = id; r.name = id; return r; }

// A song with everything the graph has to line up: plug-ins of different
// latencies on parallel paths, a folder, a return fed by sends, a sidechain,
// an instrument playing notes, audio clips.
Project busySong (const File& click, int tracks = 6, bool folders = true, bool sends = true)
{
    Project p;
    const Id folder = edit::addTrack (p, TrackKind::Folder, "Band");
    const Id ret = edit::addTrack (p, TrackKind::Return, "Room");
    edit::addDevice (p, ret, kalibre ("test-latency:96"), DeviceRole::AudioFx);
    for (int i = 0; i < tracks; ++i)
    {
        const Id t = edit::addTrack (p, TrackKind::Track, "Track " + std::to_string (i), 0, folders && i < 3 ? folder : 0);
        edit::addClip (p, t, audioClip (click, (Tick) i * PPQ / 3, PPQ * 4));
        edit::addDevice (p, t, kalibre (("test-latency:" + std::to_string (37 * i)).c_str()), DeviceRole::AudioFx);
        edit::addDevice (p, t, kalibre (("test-gain:" + std::to_string (-i)).c_str()), DeviceRole::AudioFx);
        if (sends) edit::addSend (p, t, ret, -6.0 - i);
        p.track (t)->pan = (float) (i - 3) / 3.0f;
    }
    const Id keys = edit::addTrack (p, TrackKind::Track, "Keys");
    edit::addDevice (p, keys, synthRef(), DeviceRole::Instrument);
    edit::addDevice (p, keys, kalibre ("test-latency:211"), DeviceRole::AudioFx);
    const Id clip = edit::addMidiClip (p, keys, 0, PPQ * 8);
    for (int i = 0; i < 8; ++i) { Note n; n.start = (Tick) i * PPQ; n.length = PPQ / 2; n.pitch = 48 + i * 3; edit::addNote (p, clip, n); }
    return p;
}
} // namespace

namespace
{
// The largest difference between two renders, sample by sample.
float largestDifference (const kf::audio::Buffer<float>& a, const kf::audio::Buffer<float>& b)
{
    CHECK_EQ (a.getNumSamples(), b.getNumSamples());
    CHECK_EQ (a.getNumChannels(), b.getNumChannels());
    float worst = 0;
    for (int ch = 0; ch < std::min (a.getNumChannels(), b.getNumChannels()); ++ch)
        for (int i = 0; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i)
            worst = std::max (worst, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
    return worst;
}

// JUCE's graph's render of the busy song, kept before it went (0199 layer 7, piece 5c,
// part 4); recorded on the Mac, so the same to the last bit there, and to the last bits
// of the sums (5 parts in a million) where the maths library differs.
// Recorded again from Kalibre on 24 December (0221, the musician's yes): a note is played on its
// very sample now, where one in this song came a sample early. With the old rounding put back,
// Kalibre's was still JUCE's to the last bit, so that's all that's different.
float leeway() { return KF_MAC ? 0.0f : 1.0e-5f; }
} // namespace

TEST ("multi-core: a song played on every core comes out exactly as JUCE's own graph plays it, delay compensation and all (0078)")
{
    const auto click = clickFile (0.25);
    const auto p = busySong (click);
    Engine::RenderOptions o;
    o.start = 0; o.end = 3.0; o.tail = 0.5; o.dither = false; o.bitDepth = 32;
    // Each from a fresh engine: an instrument's voices carry on from one render to the next.
    // JUCE's own graph is the reference (kept as a file now it's gone); Kalibre's plays on
    // one thread (Use Every Core off) or on every core, summing at 64 bits either way (0081).
    auto render = [&] (bool everyCore, const File& out)
    {
        PluginManager plugins;
        Engine engine (plugins);
        engine.setParallel (everyCore);
        kf::String error;
        CHECK (engine.render (p, tempFolder(), out, o, {}, error));
        return engine.audioGraph().blocksByPlan.load();
    };
    const auto one = tempFolder().getChildFile ("graph-one-thread.wav");
    const auto many = tempFolder().getChildFile ("graph-every-core.wav");
    CHECK (render (false, one) > 100);   // played by the plan
    CHECK (render (true, many) > 100);
    namespace refs = kal::testing::references;
    CHECK (refs::file ("graph/busy-song-juce-graph.wav").existsAsFile());
    const auto r = readAll (refs::file ("graph/busy-song-juce-graph.wav")), a = readAll (one), b = readAll (many);
    CHECK (r.getMagnitude (0, r.getNumSamples()) > 0.1f);   // there's something to compare
    // Lined up as JUCE lined it up; only the sums' last bits differ (theirs were 32-bit).
    const float worst = largestDifference (r, a);
    CHECK (worst < 1.0e-5f);
    if (worst >= 1.0e-5f) std::printf ("  largest difference %g\n", (double) worst);
    // One thread or every core: the same, sample for sample.
    CHECK_EQ (largestDifference (a, b), 0.0f);
}

TEST ("own graph (0193, layer 2): a busy song rendered with Kalibre's own graph is the same, sample for sample, as with JUCE's holding the nodes, and JUCE's graph plays no block")
{
    const auto click = clickFile (0.25);
    const auto p = busySong (click);
    Engine::RenderOptions o;
    o.start = 0; o.end = 3.0; o.tail = 0.5; o.dither = false; o.bitDepth = 32;
    const auto ownHolds = tempFolder().getChildFile ("graph-own.wav");
    int byPlan = 0;
    {
        PluginManager plugins;
        Engine engine (plugins);
        engine.setParallel (true);
        kf::String error;
        CHECK (engine.render (p, tempFolder(), ownHolds, o, {}, error));
        byPlan = engine.audioGraph().blocksByPlan.load();
    }
    std::printf ("  Kalibre's own graph: %d blocks by the plan\n", byPlan);
    CHECK (byPlan > 100);
    // As it was with JUCE's graph holding the nodes (kept before it went, 0199 layer 7).
    namespace refs = kal::testing::references;
    CHECK (refs::file ("graph/busy-song-juce-holds.wav").existsAsFile());
    const auto x = readAll (refs::file ("graph/busy-song-juce-holds.wav")), y = readAll (ownHolds);
    CHECK (x.getMagnitude (0, x.getNumSamples()) > 0.1f);
    const float worst = largestDifference (x, y);
    CHECK (worst <= leeway());
    if (worst > 0) std::printf ("  largest difference %g\n", (double) worst);
}

namespace
{
using Lines = std::vector<std::string>;
kf::String joined (const Lines& l, const char* between)
{
    std::string s;
    for (size_t i = 0; i < l.size(); ++i) s += (i > 0 ? between : "") + l[i];
    return kf::String::fromUTF8 (s.c_str());
}

// A processor that writes down what it's asked: prepared (with what), released.
struct Noted final : kf::audio::Processor
{
    Noted (Lines& l, std::string n) : log (l), name (std::move (n)) {}
    Lines& log;
    std::string name;
    kf::String getName() const override { return kf::String (name.c_str()); }
    void prepareToPlay (double r, int b) override { log.push_back (name + " prepared " + std::to_string ((int) r) + "/" + std::to_string (b)); }
    void releaseResources() override { log.push_back (name + " released"); }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
};
} // namespace

TEST ("own graph (0193, layer 2): each node is prepared and released when JUCE's graph would, and a node taken out is let go of with no block played")
{
    Lines log;
    ParallelGraph g;
    using Kind = ParallelGraph::UpdateKind;
    g.setPlayConfigDetails (0, 2, 48000, 256);
    auto a = g.addNode (std::make_unique<Noted> (log, "A"));          // before the graph's prepared
    log.push_back ("--- prepared");
    g.prepareToPlay (48000, 256);
    log.push_back ("--- B added");
    auto b = g.addNode (std::make_unique<Noted> (log, "B"));          // now: prepared at once
    log.push_back ("--- C added, no update");
    auto c = g.addNode (std::make_unique<Noted> (log, "C"), {}, Kind::none);
    log.push_back ("--- connected");
    g.addConnection ({ { a->nodeID, 0 }, { b->nodeID, 0 } });           // an update: C prepared now
    log.push_back ("--- new block size");
    g.prepareToPlay (48000, 128);
    log.push_back ("--- B taken out");
    const ParallelGraph::Node::Ptr gone = g.removeNode (b->nodeID);
    b = nullptr;
    g.rebuild();
    const bool held = gone->stillHeld();
    log.push_back ("--- released");
    g.releaseResources();
    std::printf ("  Kalibre's own:\n    %s\n", joined (log, "\n    ").toRawUTF8());
    // What JUCE's graph did, kept before it went (0199 layer 7, piece 5c, part 4).
    CHECK (kal::testing::references::kept ("graph/prepared-and-released.txt") == joined (log, "\n") + "\n");
    // Taken out: Kalibre's own graph holds nothing of it once its plan is remade
    // (JUCE's kept it until it next played a block).
    CHECK (! held);
}

namespace
{
// A source (a slow ramp, the same however the blocks fall), and an effect late by `late`
// samples that says so: through one and around it, delay compensation puts a line on
// the quick path.
struct Ramp final : kf::audio::Processor
{
    std::int64_t at = 0;
    kf::String getName() const override { return "Ramp"; }
    Layout layout() const override { Layout l; l.inputs = 0; return l; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer&) override
    {
        for (int i = 0; i < b.getNumSamples(); ++i, ++at)
            for (int ch = 0; ch < b.getNumChannels(); ++ch) b.setSample (ch, i, (float) std::sin ((double) at * 0.01 + ch));
    }
};

struct Late final : kf::audio::Processor
{
    explicit Late (int samples, bool midi = false) : late (samples), takesMidi (midi) { setLatencySamples (late); }
    int late;
    bool takesMidi;
    std::vector<float> ring[2];
    size_t pos = 0;
    kf::String getName() const override { return "Late"; }
    bool acceptsMidi() const override { return takesMidi; }
    bool producesMidi() const override { return takesMidi; }
    void prepareToPlay (double, int) override { for (auto& r : ring) r.assign ((size_t) std::max (1, late), 0.0f); pos = 0; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer&) override
    {
        if (late == 0) return;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            for (int ch = 0; ch < std::min (2, b.getNumChannels()); ++ch)
            {
                const float in = b.getSample (ch, i);
                b.setSample (ch, i, ring[ch][pos]);
                ring[ch][pos] = in;
            }
            pos = (pos + 1) % (size_t) late;
        }
    }
};
} // namespace

TEST ("own graph (0193, layer 2): a change made while playing isn't heard: the delay lines go on with what they held")
{
    // 40 blocks of a ramp through a 300-sample effect and around it; in the second run an
    // unconnected part is added after block 20 and the plan made again.
    using IO = GraphEnd;
    auto play = [] (bool change)
    {
        ParallelGraph g;
        g.setParallel (false);
        g.setPlayConfigDetails (0, 2, 48000, 256);
        g.prepareToPlay (48000, 256);
        auto out = g.addNode (std::make_unique<IO> (IO::audioOutputNode));
        auto ramp = g.addNode (std::make_unique<Ramp>());
        auto late = g.addNode (std::make_unique<Late> (300));
        for (int ch = 0; ch < 2; ++ch)
        {
            g.addConnection ({ { ramp->nodeID, ch }, { late->nodeID, ch } });
            g.addConnection ({ { late->nodeID, ch }, { out->nodeID, ch } });
            g.addConnection ({ { ramp->nodeID, ch }, { out->nodeID, ch } });
        }
        g.rebuild();
        kf::audio::Buffer<float> all (2, 40 * 256), block (2, 256);
        kf::midi::Buffer midi;
        for (int b = 0; b < 40; ++b)
        {
            if (change && b == 20)
            {
                g.addNode (std::make_unique<Late> (0));
                g.rebuild();
            }
            block.clear();
            g.playOwn (block, midi);
            for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, b * 256, block, ch, 0, 256);
        }
        return all;
    };
    auto largest = [] (const kf::audio::Buffer<float>& a, const kf::audio::Buffer<float>& b)
    {
        float worst = 0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < a.getNumSamples(); ++i) worst = std::max (worst, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
        return worst;
    };
    const auto steady = play (false), changed = play (true);
    std::printf ("  the change heard: %g (largest difference)\n", (double) largest (steady, changed));
    CHECK (steady.getMagnitude (0, 40 * 256) > 0.5f);
    CHECK_EQ (largest (steady, changed), 0.0f);
    // What it should be: both paths 300 samples late, added.
    float off = 0;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 300; i < 40 * 256; ++i)
            off = std::max (off, std::abs (steady.getSample (ch, i) - 2.0f * (float) std::sin ((double) (i - 300) * 0.01 + ch)));
    CHECK (off < 1.0e-5f);
    if (off >= 1.0e-5f) std::printf ("  off from twice the ramp, 300 late, by %g\n", (double) off);
}

namespace
{
// Sound in bursts with silence between, each source at moments of its own; every value a
// 65536th, so what they add up to is exact.
struct Bursts final : kf::audio::Processor
{
    explicit Bursts (int i) : which (i) {}
    int which;
    std::int64_t at = 0;
    static float value (int which, int ch, std::int64_t s)
    {
        if (s < 0 || (s / 700 + which * 3) % 5 != 0) return 0.0f;
        return (float) ((s * 7919 + which * 131 + ch * 17) % 4001 - 2000) / 65536.0f;
    }
    kf::String getName() const override { return "Bursts"; }
    Layout layout() const override { Layout l; l.inputs = 0; return l; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer&) override
    {
        for (int i = 0; i < b.getNumSamples(); ++i, ++at)
            for (int ch = 0; ch < b.getNumChannels(); ++ch) b.setSample (ch, i, value (which, ch, at));
    }
};
} // namespace

TEST ("own graph (0203): silent parts are left out of every sum and delay line, and the sound is the sum it should be, sample for sample, through delays, block sizes and changes")
{
    using IO = GraphEnd;
    ParallelGraph g;
    g.setParallel (true);
    g.setPlayConfigDetails (0, 2, 48000, 256);
    g.prepareToPlay (48000, 256);
    auto out = g.addNode (std::make_unique<IO> (IO::audioOutputNode));
    // Half through an effect late by its own amount, the rest straight: delay compensation holds each back to the latest.
    for (int i = 0; i < 12; ++i)
    {
        auto from = g.addNode (std::make_unique<Bursts> (i));
        if (i % 2 == 0)
        {
            auto late = g.addNode (std::make_unique<Late> (100 + i * 90));
            for (int ch = 0; ch < 2; ++ch) g.addConnection ({ { from->nodeID, ch }, { late->nodeID, ch } });
            from = late;
        }
        for (int ch = 0; ch < 2; ++ch) g.addConnection ({ { from->nodeID, ch }, { out->nodeID, ch } });
    }
    g.rebuild();
    const std::int64_t latest = 100 + 10 * 90;
    kf::midi::Buffer midi;
    int wrong = 0, leftOut = 0;
    bool heard = false;
    std::int64_t at = 0;
    for (int b = 0; b < 600; ++b)
    {
        if (b % 97 == 96) { g.addNode (std::make_unique<Late> (0)); g.rebuild(); }   // the plan made again, its lines carried on
        const int n = b % 3 == 0 ? 1 + b * 37 % 256 : 64;
        kf::audio::Buffer<float> block (2, n);
        block.clear();
        g.playOwn (block, midi);
        leftOut += g.quietInLastBlock();
        for (int i = 0; i < n; ++i, ++at)
            for (int ch = 0; ch < 2; ++ch)
            {
                double sum = 0;
                for (int k = 0; k < 12; ++k) sum += (double) Bursts::value (k, ch, at - latest);
                wrong += block.getSample (ch, i) != (float) sum;
                heard = heard || sum != 0;
            }
    }
    CHECK (heard);
    CHECK_EQ (wrong, 0);
    std::printf ("  %d silent inputs left out in 600 blocks of 24\n", leftOut);
    CHECK (leftOut > 600 * 24 / 2);
}

TEST ("own graph (0193, layer 2): Kalibre keeps the parts and connections by JUCE's graph's rules: ids, what may connect, what feeds what, taking out")
{
    using IO = GraphEnd;
    using NodeID = ParallelGraph::NodeID;
    Lines log;
    ParallelGraph g;
    g.setPlayConfigDetails (0, 2, 48000, 256);
    auto out = g.addNode (std::make_unique<IO> (IO::audioOutputNode));
    auto midiIn = g.addNode (std::make_unique<IO> (IO::midiInputNode));
    auto a = g.addNode (std::make_unique<Ramp>());
    auto b = g.addNode (std::make_unique<Late> (10, true));
    auto c = g.addNode (std::make_unique<Late> (0));
    auto chosen = g.addNode (std::make_unique<Late> (0), NodeID { 40 });
    auto again = g.addNode (std::make_unique<Late> (0), NodeID { 40 });   // taken
    auto after = g.addNode (std::make_unique<Late> (0));
    auto num = [] (auto v) { return std::to_string (v); };
    log.push_back ("ids " + num (out->nodeID.uid) + " " + num (midiIn->nodeID.uid) + " " + num (a->nodeID.uid) + " "
                   + num (b->nodeID.uid) + " " + num (c->nodeID.uid) + " " + num (chosen->nodeID.uid) + " "
                   + (again == nullptr ? "refused" : "given") + " " + num (after->nodeID.uid));
    using C = ParallelGraph::Connection;
    const int m = ParallelGraph::midiChannelIndex;
    const std::vector<std::pair<std::string, C>> tries {
        { "a0>b0", { { a->nodeID, 0 }, { b->nodeID, 0 } } },
        { "a0>b0 again", { { a->nodeID, 0 }, { b->nodeID, 0 } } },
        { "a5>b0 (no such channel)", { { a->nodeID, 5 }, { b->nodeID, 0 } } },
        { "a0>b9", { { a->nodeID, 0 }, { b->nodeID, 9 } } },
        { "b0>b1 (itself)", { { b->nodeID, 0 }, { b->nodeID, 1 } } },
        { "midi>b", { { midiIn->nodeID, m }, { b->nodeID, m } } },
        { "midi>c (takes none)", { { midiIn->nodeID, m }, { c->nodeID, m } } },
        { "a midi>b (makes none)", { { a->nodeID, m }, { b->nodeID, m } } },
        { "b0>c0", { { b->nodeID, 0 }, { c->nodeID, 0 } } },
        { "c1>out1", { { c->nodeID, 1 }, { out->nodeID, 1 } } },
        { "out0>a0 (out has no outputs)", { { out->nodeID, 0 }, { a->nodeID, 0 } } },
        { "a0>nobody", { { a->nodeID, 0 }, { NodeID { 999 }, 0 } } },
    };
    auto yes = [] (bool b) { return std::string (b ? "yes" : "no"); };
    for (auto& [name, conn] : tries) log.push_back (name + ": " + yes (g.addConnection (conn)));
    log.push_back ("a feeds out: " + yes (g.isAnInputTo (a->nodeID, out->nodeID)));
    log.push_back ("out feeds a: " + yes (g.isAnInputTo (out->nodeID, a->nodeID)));
    log.push_back ("c feeds b: " + yes (g.isAnInputTo (c->nodeID, b->nodeID)));
    auto list = [&]
    {
        Lines s;
        for (auto& conn : g.getConnections())
            s.push_back (num (conn.source.nodeID.uid) + ":" + num (conn.source.channelIndex) + ">" + num (conn.destination.nodeID.uid) + ":" + num (conn.destination.channelIndex));
        return joined (s, " ").toStdString();
    };
    log.push_back ("connections " + list());
    log.push_back ("take b0>c0 out: " + yes (g.removeConnection ({ { b->nodeID, 0 }, { c->nodeID, 0 } })));
    log.push_back ("take it out again: " + yes (g.removeConnection ({ { b->nodeID, 0 }, { c->nodeID, 0 } })));
    log.push_back ("connections " + list());
    const bool once = g.disconnectNode (c->nodeID), twice = g.disconnectNode (c->nodeID);
    log.push_back ("disconnect c: " + yes (once) + "; again: " + yes (twice));
    const bool removed = g.removeNode (b->nodeID) != nullptr, removedAgain = g.removeNode (b->nodeID) != nullptr;
    log.push_back ("remove b: " + yes (removed) + "; again: " + yes (removedAgain));
    log.push_back ("connections " + list());
    log.push_back ("parts " + num ((int) g.getNodes().size()) + "; b found: " + yes (g.getNodeForId (b->nodeID) != nullptr));
    auto next = g.addNode (std::make_unique<Late> (0));
    log.push_back ("next id " + num (next->nodeID.uid));
    g.clear();
    log.push_back ("cleared: parts " + num ((int) g.getNodes().size()) + ", connections " + num ((int) g.getConnections().size()));
    // What JUCE's graph said, kept before it went (0199 layer 7, piece 5c, part 4).
    const auto juce = kf::fromLines (kal::testing::references::kept ("graph/parts-and-connections.txt"));
    for (int i = 0; i < std::max ((int) juce.size() - 1, (int) log.size()); ++i)
        if (i >= (int) log.size() || i >= (int) juce.size() || juce[(size_t) i].toStdString() != log[(size_t) i])
            std::printf ("  differs: JUCE's \"%s\", Kalibre's own \"%s\"\n", i < (int) juce.size() ? juce[(size_t) i].toRawUTF8() : "",
                         i < (int) log.size() ? log[(size_t) i].c_str() : "");
    CHECK (kal::testing::references::kept ("graph/parts-and-connections.txt") == joined (log, "\n") + "\n");
}

TEST ("own graph (0203): a track's parts are played one after another by the thread that began it: only where paths split does a part go through the queue")
{
    PluginManager plugins;
    Engine engine (plugins);
    engine.setParallel (false);   // counted the same every time: no helper waking late hands anything over
    // Twenty tracks of three devices each: source, devices and fader, one after another.
    Project p;
    for (int i = 0; i < 20; ++i)
    {
        const Id t = edit::addTrack (p, TrackKind::Track, "Track " + std::to_string (i));
        for (int k = 0; k < 3; ++k) edit::addDevice (p, t, kalibre ("test-busy:0"), DeviceRole::AudioFx);
    }
    Engine::RenderOptions o;
    o.start = 0; o.end = 0.2; o.tail = 0; o.dither = false; o.bitDepth = 32;
    kf::String error;
    CHECK (engine.render (p, tempFolder(), tempFolder().getChildFile ("chains.wav"), o, {}, error));
    const int all = engine.audioGraph().playedInLastBlock.load(), queued = engine.audioGraph().handedOut.load();
    std::printf ("  %d parts, %d of them through the queue\n", all, queued);
    CHECK (all >= 100);
    // One for each track, and what has nothing before it.
    CHECK (queued <= 20 + 12);
}

TEST ("multi-core: Use Every Core switched on and straight off again, many times, stops its workers every time")
{
    // A worker started and stopped before it had begun could miss the stop
    // and wait for ever: stopThread then killed it, and the app tests crashed
    // on the Mac (run 149). Each stop here must be quick.
    PluginManager plugins;
    Engine engine (plugins);
    if (ParallelGraph::coresToUse() < 2) { std::printf ("  (one core here: no workers)\n"); return; }
    for (int i = 0; i < 200; ++i)
    {
        engine.setParallel (true);
        const auto start = kf::time::msCounterHiRes();
        engine.setParallel (false);
        const double took = kf::time::msCounterHiRes() - start;
        if (took > 500) { CHECK (took < 500); std::printf ("  stop %d took %.0f ms\n", i, took); return; }
    }
}

TEST ("multi-core: heavy plug-ins on several tracks are played on several threads at once, and faster (0078)")
{
    PluginManager plugins;
    Engine engine (plugins);
    engine.setParallel (true);
    if (engine.audioThreads() < 2) { std::printf ("  (one core here: nothing to spread)\n"); return; }
    Project p;
    for (int i = 0; i < 4; ++i)
    {
        const Id t = edit::addTrack (p, TrackKind::Track, "Heavy " + std::to_string (i));
        edit::addDevice (p, t, kalibre ("test-busy:1"), DeviceRole::AudioFx);
    }
    Engine::RenderOptions o;
    o.start = 0; o.end = 1.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    kf::String error;
    auto timed = [&] (bool parallel)
    {
        engine.setParallel (parallel);
        const auto start = kf::time::msCounterHiRes();
        CHECK (engine.render (p, tempFolder(), tempFolder().getChildFile ("busy.wav"), o, {}, error));
        return kf::time::msCounterHiRes() - start;
    };
    // The fastest of three each, taken in turn: on a shared machine (the CI's Mac) one
    // render can be held up by whatever else is running, and a single timing says so.
    double serial = 1.0e9, spread = 1.0e9;
    for (int i = 0; i < 3; ++i)
    {
        serial = std::min (serial, timed (false));
        spread = std::min (spread, timed (true));
        CHECK (engine.audioGraph().threadsInLastBlock.load() >= 2);
    }
    std::printf ("  %d threads; 4 x 1 ms a block: %.0f ms on one, %.0f ms on every core (the fastest of three)\n", engine.audioThreads(), serial, spread);
    CHECK (spread < serial * 0.8);
}

#if KF_WINDOWS
 #include <windows.h>
#else
 #include <sys/resource.h>
#endif

namespace
{
// The processor time this program has used, every thread's together, in seconds.
double processCpuSeconds()
{
   #if KF_WINDOWS
    FILETIME created, ended, kernel, user;
    GetProcessTimes (GetCurrentProcess(), &created, &ended, &kernel, &user);
    auto seconds = [] (FILETIME f) { return (double) (((std::uint64_t) f.dwHighDateTime << 32) | f.dwLowDateTime) * 1.0e-7; };
    return seconds (kernel) + seconds (user);
   #else
    rusage u {};
    getrusage (RUSAGE_SELF, &u);
    return (double) u.ru_utime.tv_sec + (double) u.ru_utime.tv_usec * 1.0e-6 + (double) u.ru_stime.tv_sec + (double) u.ru_stime.tv_usec * 1.0e-6;
   #endif
}
} // namespace

TEST ("multi-core: with one long chain and nothing beside it, the helpers sleep rather than spin: the processor time is about the time taken (0142)")
{
    PluginManager plugins;
    Engine engine (plugins);
    engine.setParallel (true);
    if (engine.audioThreads() < 3) { std::printf ("  (under three cores here: too few helpers to tell)\n"); return; }
    // Two heavy plug-ins one after the other on one track (Model 77 then Crystallizer), and empty tracks beside it.
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Chain");
    edit::addDevice (p, t, kalibre ("test-busy:1"), DeviceRole::AudioFx);
    edit::addDevice (p, t, kalibre ("test-busy:1"), DeviceRole::AudioFx);
    for (int i = 0; i < 3; ++i) edit::addTrack (p, TrackKind::Track, "Empty " + std::to_string (i));
    Engine::RenderOptions o;
    o.start = 0; o.end = 1.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    kf::String error;
    const int parksBefore = engine.audioGraph().parks.load();
    const double cpu0 = processCpuSeconds();
    const auto wall0 = kf::time::msCounterHiRes();
    CHECK (engine.render (p, tempFolder(), tempFolder().getChildFile ("chain.wav"), o, {}, error));
    const double wall = (kf::time::msCounterHiRes() - wall0) / 1000.0, cpu = processCpuSeconds() - cpu0;
    std::printf ("  %d threads; one chain of 2 x 1 ms a block: %.2f s taken, %.2f s of processor time (%.1f x)\n",
                 engine.audioThreads(), wall, cpu, cpu / wall);
    // Spinning, every helper burned a core for the whole render: (threads) times the time taken.
    CHECK (cpu < wall * 1.6);
    CHECK (engine.audioGraph().parks.load() > parksBefore);
}

#include "AudioFiles.h"
#include "Controller.h"

namespace
{
bool floatWav (const File& f)
{
    auto r = kf::audio::Reader::open (f);
    return r && r->bitsPerSample == 32 && r->usesFloatingPointData;
}
} // namespace

TEST ("freeze: quietly, nothing else reloaded; a 32-bit float render; unfreezing deletes it and brings the plug-ins back as they were; Undo renders it again (0080)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    const Id synth = edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
    const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
    Note n; n.pitch = 60; n.length = PPQ * 2; edit::addNote (c.project, clip, n);
    const Id other = edit::addTrack (c.project, TrackKind::Track, "Other");
    const Id otherSynth = edit::addDevice (c.project, other, synthRef(), DeviceRole::Instrument);
    c.refresh();
    // A setting of the synth's own, to see it come back.
    auto* inst = engine.deviceInstance (synth);
    CHECK (inst != nullptr);
    if (! inst) return;
    auto* param = inst->getParameters()[0];
    param->setValueNotifyingHost (0.73f);
    const float set = param->getValue();
    auto* otherBefore = engine.deviceInstance (otherSynth);

    c.freeze (t, true);
    CHECK (c.project.track (t)->frozen);
    CHECK (engine.deviceInstance (synth) == nullptr);              // unloaded
    CHECK (engine.deviceInstance (otherSynth) == otherBefore);     // the rest never reloaded
    const File render (String (c.project.track (t)->frozenFile));
    CHECK (render.existsAsFile());
    CHECK (floatWav (render));
    CHECK (readAll (render).getMagnitude (0, readAll (render).getNumSamples()) > 0.01f);

    c.freeze (t, false);
    CHECK (! render.existsAsFile());                         // the render is deleted
    CHECK (! c.project.track (t)->frozen);
    auto* back = engine.deviceInstance (synth);
    CHECK (back != nullptr);
    if (back) CHECK (std::abs (back->getParameters()[0]->getValue() - set) < 0.001f);

    c.undo();                                                // frozen again: its render is made again
    CHECK (c.project.track (t)->frozen);
    CHECK (File (String (c.project.track (t)->frozenFile)).existsAsFile());
}

TEST ("bounce in place: a MIDI clip through its track's plug-ins onto a new audio track under it, the clip muted; 32-bit float; one undo step (0080)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
    c.project.track (t)->volumeDb = -3.0;
    const Id clip = edit::addMidiClip (c.project, t, PPQ * 4, PPQ * 4);
    Note n; n.pitch = 64; n.length = PPQ; edit::addNote (c.project, clip, n);
    const Id later = edit::addMidiClip (c.project, t, PPQ * 16, PPQ * 4);
    c.refresh();
    const auto tracksBefore = c.project.tracks.size();
    const auto steps = c.history.size();
    c.bounceInPlace ({ clip });
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK_EQ (c.project.tracks.size(), tracksBefore + 1);
    CHECK_EQ (c.project.indexOf (t) + 1, c.project.indexOf (c.project.tracks[(size_t) c.project.indexOf (t) + 1].id));
    const auto& bounced = c.project.tracks[(size_t) c.project.indexOf (t) + 1];
    CHECK_EQ (bounced.name, std::string ("Keys Bounce"));
    CHECK (std::abs (bounced.volumeDb + 3.0) < 0.001);       // made like its track
    CHECK (bounced.devices.empty());
    CHECK_EQ (bounced.clips().size(), size_t (1));
    if (! bounced.clips().empty())
    {
        const auto& a = bounced.clips().front();
        CHECK (! a.isMidi());
        CHECK_EQ (a.start, Tick (PPQ * 4));
        CHECK (a.length >= PPQ * 4);
        const File f (String (a.audio.file));
        CHECK (floatWav (f));
        const auto b = readAll (f);
        CHECK (b.getMagnitude (0, b.getNumSamples()) > 0.01f);
    }
    CHECK (c.project.clip (clip)->muted);
    CHECK (! c.project.clip (later)->muted);                  // only what was chosen
    c.undo();
    CHECK_EQ (c.project.tracks.size(), tracksBefore);
    CHECK (! c.project.clip (clip)->muted);
}

TEST ("32-bit float: imported audio that isn't is copied into the song's Audio folder as 32-bit float WAV; recordings are written so (0079)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    // A 16-bit WAV.
    const auto f = tempFolder().getChildFile ("sixteen.wav");
    f.deleteFile();
    {
        kf::audio::Buffer<float> b (2, 4800);
        b.clear();
        b.setSample (0, 100, 0.5f);
        kf::audio::WriterOptions wavOptions;
        wavOptions.sampleRate = 48000;
        wavOptions.numChannels = 2;
        wavOptions.bitsPerSample = 16;
        if (auto w = kf::audio::Writer::wav (f, wavOptions)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    }
    CHECK (! audiofile::isFloatWav (f));
    CHECK (c.importFile (f, 0, 0));
    const Clip* imported = nullptr;
    for (auto& t : c.project.tracks) for (auto& cl : t.clips()) imported = &cl;
    CHECK (imported != nullptr);
    if (imported)
    {
        const File copy (String (imported->audio.file));
        CHECK (copy != f);
        CHECK (floatWav (copy));
        CHECK_EQ (imported->name, std::string ("sixteen"));
    }
    // One that is already float is used where it is.
    const auto click = clickFile (0.1);
    CHECK (audiofile::isFloatWav (click));
    CHECK (c.importFile (click, 0, PPQ * 8));
    bool same = false;
    for (auto& t : c.project.tracks) for (auto& cl : t.clips()) same |= File (String (cl.audio.file)) == click;
    CHECK (same);
    // What a recording is written with.
    const auto rec = tempFolder().getChildFile ("writer.wav");
    {
        auto w = audiofile::floatWav (rec, 48000, 2);
        CHECK (w != nullptr);
        kf::audio::Buffer<float> b (2, 10);
        b.clear();
        b.setSample (0, 1, 1.5f);   // over 0 dB, kept
        if (w) audiofile::write (*w, b, 0, 10);
    }
    CHECK (floatWav (rec));
    CHECK (readAll (rec).getSample (0, 1) > 1.4f);
}

TEST ("engine: a freeze and a bounce hear the sidechain from another track (0080)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto click = clickFile (0.5);
    const Id kick = edit::addTrack (c.project, TrackKind::Track, "Kick");
    edit::addClip (c.project, kick, audioClip (click, 0, PPQ * 4));
    edit::addDevice (c.project, kick, PluginRef { "Kalibre", "test-latency:200", "Latency" }, DeviceRole::AudioFx);
    c.project.track (kick)->volumeDb = -12;   // the kick's own level and pan don't change what the sidechain hears
    const Id bass = edit::addTrack (c.project, TrackKind::Track, "Bass");
    const Id silent = edit::addMidiClip (c.project, bass, 0, PPQ * 4);   // something to freeze and bounce
    const Id dev = edit::addDevice (c.project, bass, PluginRef { "Kalibre", "test-sidechain", "Sidechain" }, DeviceRole::AudioFx);
    c.project.device (dev)->sidechainFrom = kick;
    c.refresh();
    // The test device adds what its sidechain hears to its output: the kick, through the bass track.
    c.freeze (bass, true);
    CHECK (c.project.track (bass)->frozen);
    auto clicks = clicksIn (File (c.project.track (bass)->frozenFile));
    CHECK_EQ (clicks.size(), size_t (1));
    if (! clicks.empty()) CHECK (std::abs (clicks.front() - 24000) <= 1);
    c.freeze (bass, false);
    c.bounceInPlace ({ silent });
    const Track* bounced = nullptr;
    for (auto& t : c.project.tracks) if (t.name == "Bass Bounce") bounced = &t;
    CHECK (bounced != nullptr);
    if (! bounced || bounced->clips().empty()) return;
    clicks = clicksIn (File (bounced->clips().front().audio.file));
    CHECK_EQ (clicks.size(), size_t (1));
    CHECK (c.undo());

    // From a folder (the drums' bus) and from a return fed by a send.
    for (bool fromReturn : { false, true })
    {
        c.project = Project();
        const Id bus = edit::addTrack (c.project, fromReturn ? TrackKind::Return : TrackKind::Folder, "Drum Bus");
        const Id k = edit::addTrack (c.project, TrackKind::Track, "Kick", 0, fromReturn ? 0 : bus);
        edit::addClip (c.project, k, audioClip (click, 0, PPQ * 4));
        if (fromReturn) { CHECK (edit::addSend (c.project, k, bus, 0.0)); }
        const Id b = edit::addTrack (c.project, TrackKind::Track, "Bass");
        edit::addMidiClip (c.project, b, 0, PPQ * 4);
        const Id d = edit::addDevice (c.project, b, PluginRef { "Kalibre", "test-sidechain", "Sidechain" }, DeviceRole::AudioFx);
        c.project.device (d)->sidechainFrom = bus;
        c.refresh();
        c.freeze (b, true);
        const auto heard = clicksIn (File (c.project.track (b)->frozenFile));
        if (heard.size() != 1) check::fail (__FILE__, __LINE__, std::string ("from a ") + (fromReturn ? "return" : "folder") + ": " + std::to_string (heard.size()) + " clicks");
        c.freeze (b, false);
    }
}

TEST ("audition: the note-off it schedules is let go if the engine has gone by then")
{
    {
        PluginManager plugins;
        Engine engine (plugins);
        Project p;
        const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
        edit::addDevice (p, t, synthRef(), DeviceRole::Instrument);
        engine.sync (p, 0, File::getSpecialLocation (File::tempDirectory));
        engine.audition (t, 60, 100, 0.05);
    }
    // The engine is gone; its note-off comes due here, and must touch nothing.
    kf::messages::runDispatchLoopUntil (300);
    CHECK (true);
}

#include "AudioTools.h"

namespace
{
void setParam (KalibreSampler& s, int index, float value)
{
    auto& p = s.parameter (index);
    p.setValueNotifyingHost (p.convertTo0to1 (value));
}

// Plays one note for `seconds` (held throughout) and returns the left channel.
std::vector<float> playNote (DeviceInstance& s, int note, double seconds, double rate = 48000)   // the sampler as the engine holds it
{
    s.prepareToPlay (rate, 512);
    std::vector<float> out;
    const int total = (int) (seconds * rate);
    for (int at = 0; at < total; at += 512)
    {
        kf::audio::Buffer<float> b (2, 512);
        kf::midi::Buffer m;
        if (at == 0) m.addEvent (kf::midi::Message::noteOn (1, note, (std::uint8_t) 127), 0);
        s.processBlock (b, m);
        for (int i = 0; i < 512; ++i) out.push_back (b.getSample (0, i));
    }
    return out;
}

double pitchIn (const std::vector<float>& x, double from, double rate = 48000)
{
    const int at = (int) (from * rate);
    return audiotools::pitchOf (x.data() + at, 4096, rate);
}

// Four notes a quarter of a second apart, each a different pitch.
File fourHits()
{
    const double rate = 48000;
    const auto f = tempFolder().getChildFile ("fourhits.wav");
    f.deleteFile();
    kf::audio::Buffer<float> b (2, (int) rate);
    b.clear();
    const double hz[] { 220, 330, 440, 550 };
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < (int) (rate * 0.2); ++i)
        {
            const float v = (float) (0.8 * std::sin (kf::twoPi<double> * hz[k] * i / rate) * std::exp (-i / rate * 3.0));
            b.setSample (0, k * 12000 + i, v);
            b.setSample (1, k * 12000 + i, v);
        }
    kf::audio::WriterOptions wavOptions;
    wavOptions.sampleRate = rate;
    wavOptions.numChannels = 2;
    wavOptions.bitsPerSample = 32;
    if (auto w = kf::audio::Writer::wav (f, wavOptions)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    return f;
}

File sineFile (double hz, double seconds)
{
    const double rate = 48000;
    const auto f = tempFolder().getChildFile ("sine" + String (hz) + ".wav");
    f.deleteFile();
    kf::audio::Buffer<float> b (2, (int) (rate * seconds));
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float v = (float) (0.5 * std::sin (kf::twoPi<double> * hz * i / rate));
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    kf::audio::WriterOptions wavOptions;
    wavOptions.sampleRate = rate;
    wavOptions.numChannels = 2;
    wavOptions.bitsPerSample = 32;
    if (auto w = kf::audio::Writer::wav (f, wavOptions)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    return f;
}
} // namespace

TEST ("sampler: Slices cuts the sample at its hits, a key each from the root (0095)")
{
    DeviceInstance sHeld (std::make_unique<KalibreSampler>());   // as the engine holds it (stage 6)
    auto& s = *kfOf<KalibreSampler> (&sHeld);
    kf::String err;
    CHECK (s.load (fourHits(), err));
    setParam (s, KalibreSampler::Mode, 1);
    const auto points = s.slicePoints();
    CHECK_EQ (points.size(), (size_t) 4);
    for (size_t k = 0; k < points.size() && k < 4; ++k) CHECK (std::abs (points[k] - (int) k * 12000) < 300);
    // The root's third key up plays the third hit (440 Hz), and only it.
    const auto third = playNote (sHeld, 60 + 2, 0.4);
    CHECK (std::abs (pitchIn (third, 0.02) - 440) < 3);
    float after = 0;
    for (size_t i = 13000; i < third.size(); ++i) after = std::max (after, std::abs (third[i]));
    CHECK (after < 1e-4f);   // its slice ended at the next hit
    // Past the last slice, nothing.
    const auto none = playNote (sHeld, 60 + 4, 0.2);
    CHECK (*std::max_element (none.begin(), none.end()) == 0.0f);
    // A low sensitivity hears fewer hits: the quieter last two are left in.
    setParam (s, KalibreSampler::Sensitivity, 0.0f);
    CHECK (s.slicePoints().size() <= 4);
}

TEST ("sampler: Speed in Keys is tape; Granular keeps the pitch at half speed, and Speed 0 holds still (0095)")
{
    DeviceInstance sHeld (std::make_unique<KalibreSampler>());   // as the engine holds it (stage 6)
    auto& s = *kfOf<KalibreSampler> (&sHeld);
    kf::String err;
    CHECK (s.load (sineFile (440, 2.0), err));
    setParam (s, KalibreSampler::Speed, 2.0f);
    const auto fast = playNote (sHeld, 60, 0.5);
    CHECK (std::abs (pitchIn (fast, 0.1) - 880) < 5);
    setParam (s, KalibreSampler::Mode, 2);
    setParam (s, KalibreSampler::Speed, 0.5f);
    const auto grains = playNote (sHeld, 60, 3.0);
    CHECK (std::abs (pitchIn (grains, 1.0) - 440) < 5);
    // At half speed the two seconds last four: still sounding at three.
    float late = 0;
    for (size_t i = (size_t) (2.8 * 48000); i < grains.size(); ++i) late = std::max (late, std::abs (grains[i]));
    CHECK (late > 0.05f);
    // An octave up, the grains are an octave up, the speed unchanged.
    const auto up = playNote (sHeld, 72, 1.0);
    CHECK (std::abs (pitchIn (up, 0.5) - 880) < 8);
    setParam (s, KalibreSampler::Speed, 0.0f);
    const auto held = playNote (sHeld, 60, 3.0);
    float end = 0;
    for (size_t i = (size_t) (2.8 * 48000); i < held.size(); ++i) end = std::max (end, std::abs (held[i]));
    CHECK (end > 0.05f);
}

TEST ("sampler: Granular's spray is the same each time it's played from the start, so an export comes out the same (0097)")
{
    DeviceInstance sHeld (std::make_unique<KalibreSampler>());   // as the engine holds it (stage 6)
    auto& s = *kfOf<KalibreSampler> (&sHeld);
    kf::String err;
    CHECK (s.load (sineFile (440, 2.0), err));
    setParam (s, KalibreSampler::Mode, 2);
    setParam (s, KalibreSampler::Spray, 0.5f);
    s.reset();
    const auto first = playNote (sHeld, 60, 1.0);
    s.reset();
    const auto second = playNote (sHeld, 60, 1.0);
    CHECK (first == second);
    // Another sampler, the same: nothing hangs on the time it was made.
    DeviceInstance tHeld (std::make_unique<KalibreSampler>());
    auto& t = *kfOf<KalibreSampler> (&tHeld);
    CHECK (t.load (sineFile (440, 2.0), err));
    setParam (t, KalibreSampler::Mode, 2);
    setParam (t, KalibreSampler::Spray, 0.5f);
    CHECK (playNote (tHeld, 60, 1.0) == first);
}

namespace
{
// An interface that says it runs at `rate`, as one at 192 kHz would.
struct FakeDevice : public kf::audio::Device
{
    explicit FakeDevice (double r) : kf::audio::Device ("Fake", "Fake"), rate (r) {}
    double rate;
    std::vector<kf::String> getOutputChannelNames() override { return { "1", "2" }; }
    std::vector<kf::String> getInputChannelNames() override { return {}; }
    std::vector<double> getAvailableSampleRates() override { return { 44100, 48000, 88200, 96000, 176400, 192000 }; }
    std::vector<int> getAvailableBufferSizes() override { return { 512 }; }
    int getDefaultBufferSize() override { return 512; }
    kf::String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return false; }
    kf::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};
} // namespace

TEST ("192 kHz: an interface running at 192 kHz plays and exports the song at 192 kHz, in tune and in time (0095)")
{
    PluginManager plugins;
    Engine engine (plugins);
    FakeDevice device (192000);
    engine.audioDeviceAboutToStart (&device);
    kf::messages::runDispatchLoopUntil (50);
    CHECK_EQ (engine.sampleRate(), 192000.0);
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Sampler");
    const Id dev = edit::addDevice (p, t, samplerRef(), DeviceRole::Instrument);
    KalibreSampler loader;
    kf::String err;
    CHECK (loader.load (sineFile (440, 2.0), err));
    const auto kept = loader.getState();
    p.device (dev)->state = kf::base64::blockToText (kept.data(), kept.size());
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 4);
    edit::addNote (p, clip, { .start = PPQ, .length = PPQ * 2, .pitch = 60, .velocity = 127 });   // 0.5 s to 1.5 s at 120
    Engine::RenderOptions o;
    o.start = 0; o.end = 2.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = tempFolder().getChildFile ("192k.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    auto r = kf::audio::Reader::open (out);
    CHECK (r != nullptr);
    if (! r) return;
    CHECK_EQ (r->sampleRate, 192000.0);
    CHECK (std::abs ((double) r->lengthInSamples - 2.0 * 192000) < 512);
    kf::audio::Buffer<float> b (2, (int) r->lengthInSamples);
    r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
    CHECK (b.getMagnitude (0, 0, (int) (0.45 * 192000)) < 1e-4f);     // silent before the note
    CHECK (b.getMagnitude (0, (int) (0.55 * 192000), 19200) > 0.1f);  // sounding just after it starts
    const double hz = audiotools::pitchOf (b.getReadPointer (0, (int) (1.0 * 192000)), 16384, 192000);
    CHECK (std::abs (hz - 440) < 2);
    engine.audioDeviceStopped();
}

namespace
{
// The engine started on an interface that isn't there, a song given to it, and the
// clips' audio waited for (it's read on other threads, and taken up at the next change).
void startWith (Engine& engine, FakeDevice& device, const Project& p)
{
    engine.audioDeviceAboutToStart (&device);
    kf::messages::runDispatchLoopUntil (50);
    for (int tries = 0; tries < 100; ++tries)
    {
        engine.sync (p, 0, tempFolder());
        bool waiting = false;
        for (auto& t : p.tracks)
            if (auto* src = engine.source (t.id))
                if (auto* d = src->data.latest())
                    for (auto& a : d->regionAudio) waiting = waiting || a == nullptr;
        if (! waiting) break;
        kf::messages::runDispatchLoopUntil (50);
    }
}

// What each track plays, as the engine last made it: the same address when it kept it.
std::map<Id, const TrackSource::Data*> playingData (const Engine& engine, const Project& p)
{
    std::map<Id, const TrackSource::Data*> m;
    for (auto& t : p.tracks)
        if (auto* src = engine.source (t.id)) m[t.id] = src->data.latest();
    if (auto* src = engine.source (p.master.id)) m[p.master.id] = src->data.latest();
    return m;
}

// Which tracks' data was made again, by name.
String remade (const Project& p, const std::map<Id, const TrackSource::Data*>& before, const std::map<Id, const TrackSource::Data*>& after)
{
    testing::Words names;
    for (auto& [id, d] : after)
        if (auto it = before.find (id); it == before.end() || it->second != d)
        {
            const auto* t = p.track (id);
            names.add (t != nullptr ? String (t->name) : id == p.master.id ? String ("Master") : String ("?"));
        }
    names.sort (false);
    return names.isEmpty() ? String ("none") : names.joinIntoString (", ");
}
} // namespace

TEST ("quick changes (0193, layer 3): a change remakes what only the tracks it touched play; the rest keep theirs, rewired or not")
{
    const auto click = clickFile (0.25);
    auto p = busySong (click);
    PluginManager plugins;
    Engine engine (plugins);
    FakeDevice device (48000);
    startWith (engine, device, p);
    auto before = playingData (engine, p);
    for (auto& [id, d] : before) CHECK (d != nullptr);
    auto named = [&] (const char* name) { for (auto& t : p.tracks) if (t.name == name) return t.id; return Id (0); };
    const Id keys = named ("Keys"), first = named ("Track 0"), second = named ("Track 1");
    CHECK (keys != 0 && first != 0 && second != 0);
    auto step = [&] (const char* what, std::function<void()> change, const String& expected)
    {
        change();
        engine.sync (p, 0, tempFolder());
        const auto after = playingData (engine, p);
        const auto got = remade (p, before, after);
        std::printf ("  %s: remade %s\n", what, got.toRawUTF8());
        CHECK (got == expected);
        before = after;
    };
    step ("nothing changed", [] {}, "none");
    step ("a note moved on Keys", [&] { p.track (keys)->version().clips.front().midi.notes[2].start += PPQ / 4; }, "Keys");
    step ("a fader moved on Track 0", [&] { p.track (first)->volumeDb = -7.5; }, "Track 0");
    CHECK_EQ (engine.fader (first)->volumeDb, -7.5f);
    step ("a track added (the song rewired)", [&] { edit::addTrack (p, TrackKind::Track, "New"); }, "New");
    step ("a lane drawn on Track 1", [&]
    {
        AutoTarget target;
        target.kind = AutoTarget::Kind::Pan;
        auto& lane = edit::laneFor (*p.track (second), target, 0.5);
        lane.points = { { 0, 0.2, 0.0, false }, { PPQ * 4, 0.8, 0.0, false } };
    }, "Track 1");
    step ("an effect added on Track 0 (rewired, its plug-ins changed)", [&] { edit::addDevice (p, first, kalibre ("test-gain:-3"), DeviceRole::AudioFx); }, "Track 0");
    step ("the tempo changed", [&] { p.tempo.setTempoAt (0, 100); }, "Band, Keys, Master, New, Room, Track 0, Track 1, Track 2, Track 3, Track 4, Track 5");
    // What Keys plays now has its moved note.
    if (auto* d = engine.source (keys)->data.latest()) CHECK (! d->compiled.midi.empty());
    engine.audioDeviceStopped();
}

TEST ("audio thread (0193, layer 5): MIDI made denser by a change has room at once, not when the graph's timer next looks")
{
    // The room a track's MIDI needs is worked out as the song is synced; the plan that
    // makes that room has to be made then too. Made on the graph's timer instead (ten
    // times a second), a burst played before it came was left out (the burst test on CI's Mac, now and then).
    const auto click = clickFile (0.25);
    auto p = busySong (click);
    PluginManager plugins;
    Engine engine (plugins);
    FakeDevice device (48000);
    startWith (engine, device, p);
    for (auto& t : p.tracks)
        if (t.name == "Keys")
            for (auto& c : t.clips())
                if (c.kind == Clip::Kind::Midi)
                    for (int i = 0; i < 2000; ++i)
                        c.midi.events.push_back ({ PPQ + i / 200, EventType::Controller, 0, 1 + i % 100, i % 128 });
    engine.sync (p, 0, tempFolder());   // and straight on: no message loop in between
    engine.locate (0.0);
    engine.play();
    kf::audio::Buffer<float> out (2, 512), in (2, 512);
    in.clear();
    float* outs[] { out.getWritePointer (0), out.getWritePointer (1) };
    const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) };
    for (int i = 0; i < 100; ++i) { out.clear(); engine.audioDeviceIOCallback (ins, 2, outs, 2, 512); }
    int left = engine.audioGraph().midiDropped.load();
    for (auto& t : p.tracks) if (auto* s = engine.source (t.id)) left += s->midiDropped.load();
    std::printf ("  %d MIDI messages left out\n", left);
    CHECK_EQ (left, 0);
    engine.stop();
    engine.audioDeviceStopped();
}

TEST ("stage 6 (0199, layer 3): each track's source is a processor of Kalibre's own; a burst past its holder's first MIDI room, 10,000 controller moves in one block, is all played")
{
    CHECK ((std::is_base_of_v<kf::audio::Processor, TrackSource>));
    const auto click = clickFile (0.25);
    auto p = busySong (click);
    for (auto& t : p.tracks)
        if (t.name == "Keys")
            for (auto& c : t.clips())
                if (c.kind == Clip::Kind::Midi)
                    for (int i = 0; i < 10000; ++i)   // about 90,000 bytes in one block: more than 64 KB
                        c.midi.events.push_back ({ PPQ, EventType::Controller, 0, 1 + i % 100, i % 128 });
    PluginManager plugins;
    Engine engine (plugins);
    FakeDevice device (48000);
    startWith (engine, device, p);
    for (auto& t : p.tracks) CHECK (engine.source (t.id) != nullptr);
    engine.locate (0.0);
    engine.play();
    kf::audio::Buffer<float> out (2, 512), in (2, 512);
    in.clear();
    float* outs[] { out.getWritePointer (0), out.getWritePointer (1) };
    const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) };
    for (int i = 0; i < 100; ++i) { out.clear(); engine.audioDeviceIOCallback (ins, 2, outs, 2, 512); }
    int left = engine.audioGraph().midiDropped.load();
    for (auto& t : p.tracks) if (auto* s = engine.source (t.id)) left += s->midiDropped.load();
    CHECK_EQ (left, 0);
    engine.stop();
    engine.audioDeviceStopped();
}

TEST ("quick changes (0193, layer 3): a song changed many times, a track at a time, sounds as the same song given to a new engine, sample for sample")
{
    const auto click = clickFile (0.25);
    auto p = busySong (click);
    PluginManager plugins;
    Engine engine (plugins);
    FakeDevice device (48000);
    startWith (engine, device, p);
    // Changes of every kind, each given to the engine as the window gives them.
    auto named = [&] (const char* name) { for (auto& t : p.tracks) if (t.name == name) return t.id; return Id (0); };
    const Id keys = named ("Keys"), a = named ("Track 0"), b = named ("Track 4"), ret = named ("Room");
    std::vector<std::function<void()>> changes {
        [&] { p.track (keys)->version().clips.front().midi.notes[1].pitch += 5; },
        [&] { p.track (a)->volumeDb = -4; },
        [&] { edit::addDevice (p, a, kalibre ("test-latency:64"), DeviceRole::AudioFx); },
        [&] { p.track (b)->mute = true; },
        [&] { p.track (b)->mute = false; p.track (b)->pan = 0.5f; },
        [&] { edit::addSend (p, keys, ret, -3.0); },
        [&]
        {
            AutoTarget target;
            target.kind = AutoTarget::Kind::Volume;
            auto& lane = edit::laneFor (*p.track (keys), target, 0.5);
            lane.points = { { 0, 0.3, 0.0, false }, { PPQ * 6, 0.9, 0.0, false } };
        },
        [&] { p.tempo.setTempoAt (PPQ * 2, 132); },
        [&] { edit::addClip (p, b, audioClip (click, PPQ * 5, PPQ * 2)); },
        [&] { p.track (keys)->version().clips.front().midi.notes[3].length *= 2; },
    };
    for (auto& change : changes)
    {
        change();
        engine.sync (p, 0, tempFolder());
        kf::messages::runDispatchLoopUntil (20);
    }
    Engine::RenderOptions o;
    o.start = 0; o.end = 4.0; o.tail = 0.5; o.dither = false; o.bitDepth = 32;
    const auto changed = tempFolder().getChildFile ("quick-changes-changed.wav");
    const auto fresh = tempFolder().getChildFile ("quick-changes-fresh.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), changed, o, {}, error));
    engine.audioDeviceStopped();
    {
        PluginManager plugins2;
        Engine engine2 (plugins2);
        CHECK (engine2.render (p, tempFolder(), fresh, o, {}, error));
    }
    const auto x = readAll (changed), y = readAll (fresh);
    CHECK (x.getMagnitude (0, x.getNumSamples()) > 0.1f);
    CHECK_EQ (x.getNumSamples(), y.getNumSamples());
    float worst = 0;
    for (int ch = 0; ch < std::min (x.getNumChannels(), y.getNumChannels()); ++ch)
        for (int i = 0; i < std::min (x.getNumSamples(), y.getNumSamples()); ++i)
            worst = std::max (worst, std::abs (x.getSample (ch, i) - y.getSample (ch, i)));
    if (worst != 0.0f) std::printf ("  largest difference %g\n", (double) worst);
    CHECK_EQ (worst, 0.0f);
}

#if KF_MAC
// Every allocation on a thread being watched, counted (stage 2, layer 5). Two ways, so it
// counts on every macOS: the allocator's logger (malloc_logger), and each malloc zone's
// own entry points wrapped while watching (macOS 15, CI's, doesn't call the logger: the
// counter's own check saw nothing there). Which thread is asked by pthread_self, not a
// thread_local: a thread's first touch of one can allocate, calling in again, over and
// over until it crashes (CI's Mac, "Bus error").
#include <pthread.h>
#include <malloc/malloc.h>
#include <mach/mach.h>
extern "C" void (*malloc_logger) (uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t);
namespace
{
std::atomic<pthread_t> watchedThread { nullptr };
std::atomic<int> allocationsSeen { 0 };
bool watched() { return watchedThread.load (std::memory_order_relaxed) == pthread_self(); }
void countAllocation (uint32_t type, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t)
{
    if ((type & 2u) != 0 && watched())   // 2: an allocation
        allocationsSeen.fetch_add (1, std::memory_order_relaxed);
}

// Each zone's malloc, calloc, realloc, valloc and memalign, wrapped to count, then put back.
struct Original
{
    malloc_zone_t* zone = nullptr;
    void* (*malloc) (malloc_zone_t*, size_t) = nullptr;
    void* (*calloc) (malloc_zone_t*, size_t, size_t) = nullptr;
    void* (*realloc) (malloc_zone_t*, void*, size_t) = nullptr;
    void* (*valloc) (malloc_zone_t*, size_t) = nullptr;
    void* (*memalign) (malloc_zone_t*, size_t, size_t) = nullptr;
};
Original originals[32];
int count = 0;

struct ZoneHooks
{
    static Original& of (malloc_zone_t* z)
    {
        for (int i = 0; i < count; ++i) if (originals[i].zone == z) return originals[i];
        return originals[0];
    }
    static void seen() { if (watched()) allocationsSeen.fetch_add (1, std::memory_order_relaxed); }
    static void* hMalloc (malloc_zone_t* z, size_t n) { seen(); return of (z).malloc (z, n); }
    static void* hCalloc (malloc_zone_t* z, size_t a, size_t b) { seen(); return of (z).calloc (z, a, b); }
    static void* hRealloc (malloc_zone_t* z, void* p, size_t n) { seen(); return of (z).realloc (z, p, n); }
    static void* hValloc (malloc_zone_t* z, size_t n) { seen(); return of (z).valloc (z, n); }
    static void* hMemalign (malloc_zone_t* z, size_t a, size_t n) { seen(); return of (z).memalign (z, a, n); }

    static bool writable (malloc_zone_t* z, bool yes)
    {
        return vm_protect (mach_task_self(), (vm_address_t) z, sizeof (malloc_zone_t), 0,
                           yes ? (VM_PROT_READ | VM_PROT_WRITE) : VM_PROT_READ) == KERN_SUCCESS;
    }
    ZoneHooks()
    {
        vm_address_t* zones = nullptr;
        unsigned n = 0;
        if (malloc_get_all_zones (mach_task_self(), nullptr, &zones, &n) != KERN_SUCCESS) return;
        for (unsigned i = 0; i < n && count < 32; ++i)
        {
            auto* z = (malloc_zone_t*) zones[i];
            if (z == nullptr || ! writable (z, true)) continue;
            auto& o = originals[count++];
            o = { z, z->malloc, z->calloc, z->realloc, z->valloc, z->memalign };
            z->malloc = hMalloc; z->calloc = hCalloc; z->realloc = hRealloc; z->valloc = hValloc;
            if (z->version >= 5 && z->memalign != nullptr) z->memalign = hMemalign;
            writable (z, false);
        }
    }
    ~ZoneHooks()
    {
        for (int i = 0; i < count; ++i)
        {
            auto& o = originals[i];
            if (! writable (o.zone, true)) continue;
            o.zone->malloc = o.malloc; o.zone->calloc = o.calloc; o.zone->realloc = o.realloc; o.zone->valloc = o.valloc;
            if (o.zone->version >= 5 && o.memalign != nullptr) o.zone->memalign = o.memalign;
            writable (o.zone, false);
        }
        count = 0;
    }
};
} // namespace

namespace
{
int firstBlocks = 0;   // allocationsPlaying's, in the first forty

int allocationsPlaying (bool dense, float& masterLevel, int& selfCheck, int* dropped = nullptr)
{
    const auto click = clickFile (0.25);
    auto p = busySong (click);
    // Automation and a modulator on the synth, as the musician's songs have.
    for (auto& t : p.tracks)
        if (t.name == "Keys")
        {
            const Id synth = t.devices.front().id;
            AutoTarget target;
            target.kind = AutoTarget::Kind::DeviceParam;
            target.device = synth;
            target.param = 6;
            auto& lane = edit::laneFor (t, target, 0.5);
            for (Tick at = 0; at < PPQ * 8; at += PPQ / 4) lane.points.push_back ({ at, 0.5 + 0.4 * std::sin ((double) at / PPQ), 0.2, false });
            AutoTarget vol;
            vol.kind = AutoTarget::Kind::Volume;
            edit::laneFor (t, vol, 0.9).points = { { 0, 0.7, 0.0, false }, { PPQ * 8, 0.9, 0.3, false } };
            Modulator m;
            m.id = p.newId();
            m.targets = { { synth, 8, 0.3, "Env Amount" } };
            t.modulators.push_back (m);
        }
    if (dense)
        for (auto& t : p.tracks)
            if (t.name == "Keys")
                for (auto& c : t.clips())
                    if (c.kind == Clip::Kind::Midi)
                        for (int i = 0; i < 2000; ++i)   // a burst: a controller drawn as dense as it goes, all in one block
                            c.midi.events.push_back ({ PPQ + i / 200, EventType::Controller, 0, 1 + i % 100, i % 128 });
    p.loop = { 0, PPQ * 4, true };   // wrapping too
    PluginManager plugins;
    Engine engine (plugins);
    engine.setParallel (false);   // every node on this thread, the one watched
    FakeDevice device (48000);
    startWith (engine, device, p);
    engine.setLoop (true, 0.0, p.tempo.secondsAt (PPQ * 4));
    engine.locate (0.0);
    engine.play();
    kf::audio::Buffer<float> out (2, 512), in (2, 512);
    in.clear();
    float* outs[] { out.getWritePointer (0), out.getWritePointer (1) };
    const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) };
    auto block = [&] { out.clear(); engine.audioDeviceIOCallback (ins, 2, outs, 2, 512); };
    int played = 0;
    std::thread ([&]
    {
        allocationsSeen = 0;
        malloc_logger = countAllocation;
        // The counter itself, checked: one allocation made while watching is seen.
        auto probeOnce = [&]
        {
            // Two allocations the optimiser can't take away (a new-expression made and freed
            // at once may be, and was, in CI's Release build: the check saw none).
            static void* (*volatile allocate) (size_t) = std::malloc;
            watchedThread = pthread_self();
            void* a = allocate (400);
            void* b = ::operator new (400);
            watchedThread = nullptr;
            std::free (a);
            ::operator delete (b);
            return allocationsSeen.exchange (0);
        };
        selfCheck = probeOnce();
        // Where the logger isn't called (macOS 15), each zone wrapped instead; not otherwise
        // (macOS 27 keeps its zones where they can't be written, and the logger works there).
        std::unique_ptr<ZoneHooks> hooks;
        if (selfCheck < 2)
        {
            hooks = std::make_unique<ZoneHooks>();
            selfCheck = probeOnce();
            std::printf ("  the allocator's logger wasn't called here: each malloc zone wrapped instead\n");
        }
        // From the very first block (0248): the interface's outputs were given their memory in it. The
        // system makes a thread's own variables the first time they're used, which is one, once.
        watchedThread = pthread_self();
        for (int i = 0; i < 40; ++i) block();
        watchedThread = nullptr;
        firstBlocks = allocationsSeen.exchange (0);
        watchedThread = pthread_self();
        for (int i = 0; i < 400; ++i, ++played) block();   // over four seconds, the loop wrapping
        watchedThread = nullptr;
        malloc_logger = nullptr;
        hooks.reset();
    }).join();
    masterLevel = engine.fader (p.master.id) != nullptr ? engine.fader (p.master.id)->level.load() : 0.0f;
    int left = engine.audioGraph().midiDropped.load();
    for (auto& t : p.tracks) if (auto* s = engine.source (t.id)) left += s->midiDropped.load();
    if (dropped != nullptr) *dropped = left;
    engine.stop();
    engine.audioDeviceStopped();
    std::printf ("  %d blocks played, the master at %.3f; %d allocations on the audio thread, %d MIDI messages left out\n", played, (double) masterLevel, allocationsSeen.load(), left);
    return allocationsSeen.exchange (0);
}
} // namespace

TEST ("audio thread (0193, layer 5): a busy song plays, notes, automation, modulators, sends, delays and all, with nothing allocated on the audio thread")
{
    float level = 0;
    int selfCheck = 0;
    const int seen = allocationsPlaying (false, level, selfCheck);
    CHECK (selfCheck >= 2);   // the counter counts (a malloc and an operator new)
    CHECK (firstBlocks <= 1);
    CHECK (level > 0.01f);    // it played
    CHECK_EQ (seen, 0);
}

TEST ("audio thread (0193, layer 5): a burst of MIDI, 2,000 controller moves in one block, is played with nothing allocated on the audio thread")
{
    float level = 0;
    int selfCheck = 0, dropped = -1;
    const int seen = allocationsPlaying (true, level, selfCheck, &dropped);
    CHECK (level > 0.01f);
    CHECK_EQ (seen, 0);
    CHECK_EQ (dropped, 0);   // room made for all of it, beforehand: nothing left out
}
#endif

namespace
{
// A song at 120 BPM: Kalibre Synth playing notes at (start beat, length in beats).
Project synthSong (std::vector<std::pair<double, double>> notes)
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Synth");
    edit::addDevice (p, t, synthRef(), DeviceRole::Instrument);
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 16);
    for (auto [at, len] : notes)
        edit::addNote (p, clip, { .start = (Tick) (at * PPQ), .length = (Tick) (len * PPQ), .pitch = 57, .velocity = 110 });
    p.track (t)->pan = 0;
    return p;
}

kf::audio::Buffer<float> readExport (const File& f, double* rateOut = nullptr)
{
    auto r = kf::audio::Reader::open (f);
    if (! r) return {};
    if (rateOut) *rateOut = r->sampleRate;
    kf::audio::Buffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
    r->read (b.getArrayOfWritePointers(), b.getNumChannels(), 0, b.getNumSamples(), true);
    return b;
}

float loudestIn (const kf::audio::Buffer<float>& b, double from, double to)
{
    const int a = kf::limit (0, b.getNumSamples(), (int) (from * 48000)), z = kf::limit (0, b.getNumSamples(), (int) (to * 48000));
    return z > a ? b.getMagnitude (0, a, z - a) : 0.0f;
}
} // namespace

TEST ("export: Record the Tail lets what's sounding ring out past the end, nothing new, until it's silent; off, it stops on the end (0097)")
{
    PluginManager plugins;
    Engine engine (plugins);
    // A note up to the end (2 s), its 0.3 s release past it; another starting after the end.
    auto p = synthSong ({ { 2.0, 2.0 }, { 5.0, 1.0 } });
    Engine::RenderOptions o;
    o.start = 0; o.end = 2.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    o.ringOut = true;
    const auto out = tempFolder().getChildFile ("ring.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    auto b = readExport (out);
    const double seconds = b.getNumSamples() / 48000.0;
    CHECK (seconds > 2.25 && seconds < 2.45);              // the release, and no more
    CHECK (loudestIn (b, 2.0, 2.1) > 0.01f);               // ringing past the end
    CHECK (loudestIn (b, b.getNumSamples() / 48000.0 - 0.001, 9.0) < 0.005f);  // and ends as it dies away
    // Off: exactly to the end.
    o.ringOut = false;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    b = readExport (out);
    CHECK_EQ (b.getNumSamples(), 96000);
}

TEST ("export: the Second Pass plays the range once unheard and exports the next, so what rings past the end is heard at the start (0097)")
{
    PluginManager plugins;
    Engine engine (plugins);
    // A note at the very end of a two-second range, its release spilling over.
    auto p = synthSong ({ { 3.0, 1.0 } });
    Engine::RenderOptions o;
    o.start = 0; o.end = 2.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto out = tempFolder().getChildFile ("second.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    auto first = readExport (out);
    CHECK (loudestIn (first, 0.0, 0.2) == 0.0f);            // the first pass starts silent
    o.secondPass = true;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    auto second = readExport (out);
    CHECK_EQ (second.getNumSamples(), 96000);                // still exactly the range
    CHECK (loudestIn (second, 0.0, 0.1) > 0.01f);            // the release from the end, heard at the start
    CHECK (loudestIn (second, 0.4, 1.4) < 0.001f);           // then nothing until the note
    CHECK (loudestIn (second, 1.55, 1.95) > 0.05f);          // the note itself, where it was
    // Both: the second pass, then its tail.
    o.ringOut = true;
    CHECK (engine.render (p, tempFolder(), out, o, {}, error));
    auto both = readExport (out);
    CHECK (both.getNumSamples() > 96000 + 48000 / 5);
    CHECK (loudestIn (both, 0.0, 0.1) > 0.01f);
}

TEST ("export: one engine exporting the same song twice makes the same file, sample for sample: nothing carries on from the last (0097)")
{
    PluginManager plugins;
    Engine engine (plugins);
    // A note right up to the end: its release would carry into the next export's start.
    auto p = synthSong ({ { 0.5, 1.0 }, { 3.0, 1.0 } });
    Engine::RenderOptions o;
    o.start = 0; o.end = 2.0; o.tail = 0; o.dither = false; o.bitDepth = 32;
    const auto a = tempFolder().getChildFile ("twice-a.wav"), b = tempFolder().getChildFile ("twice-b.wav");
    kf::String error;
    CHECK (engine.render (p, tempFolder(), a, o, {}, error));
    CHECK (engine.render (p, tempFolder(), b, o, {}, error));
    const auto x = readExport (a), y = readExport (b);
    CHECK_EQ (x.getNumSamples(), y.getNumSamples());
    float worst = 0;
    for (int i = 0; i < std::min (x.getNumSamples(), y.getNumSamples()); ++i) worst = std::max (worst, std::abs (x.getSample (0, i) - y.getSample (0, i)));
    CHECK_EQ (worst, 0.0f);
}

#include "Theme.h"
#include <set>

TEST ("themes: a JSFX's own window follows the theme: Reverberator's dark drawing comes out light in a light theme, and as it was in Kalibre's first")
{
    const JsfxSpec* rev = nullptr;
    for (auto& s : jsfxDevices()) if (String (s.id).containsIgnoreCase ("reverberator")) rev = &s;
    CHECK (rev != nullptr);
    if (! rev) return;
    // The drawing's mean brightness (0 to 1), and how many colours it has (so it's
    // the JSFX's own drawing, not only the ground behind it).
    auto look = [&] (int palette)
    {
        theme::usePalette (palette);
        testing::Made inst = makeJsfx (jsfxRef (*rev));
        inst->prepareToPlay (48000, 512);
        auto e = testing::openedWindow (*inst);   // Kalibre's own window (0199 layer 7, piece 8)
        double mean = 0;
        std::set<std::uint32_t> colours;
        if (! *e) return std::pair<double, size_t> (0, 0);
        (*e)->setOpaque (true);
        // ysfx draws on a thread of its own, on a timer: waited for, until its frame
        // covers the window (every pixel it draws is opaque). Before it, the window is
        // see-through, with scraps of colour enough to look drawn: CI's Mac measured
        // that (brightness 0.00, 106 colours) before its first frame came.
        double opaque = 0;
        for (int i = 0; i < 200 && (colours.size() < 16 || opaque < 0.95); ++i)
        {
            kf::messages::runDispatchLoopUntil (50);
            const auto im = e->snapshot();
            colours.clear();
            mean = 0;
            opaque = 0;
            for (int y = 0; y < im.getHeight(); y += 2)
                for (int x = 0; x < im.getWidth(); x += 2)
                {
                    const auto c = kf::draw::Colour (im.pixel (x, y));   // premultiplied: as it is where it's opaque
                    colours.insert (c.getARGB());
                    mean += c.getPerceivedBrightness();
                    opaque += c.getAlpha() == 255 ? 1 : 0;
                }
            const double n = (double) ((im.getHeight() + 1) / 2) * ((im.getWidth() + 1) / 2);
            mean /= n;
            opaque /= n;
        }
        CHECK (opaque >= 0.95);   // the JSFX's frame came
        std::printf ("    %s: the window %dx%d, %d colours\n", theme::palettes()[(size_t) palette].name, (*e)->getWidth(), (*e)->getHeight(), (int) colours.size());
        // What turning a frame into the theme costs, on a Retina screen (twice the pixels each way).
        {
            auto big = e->snapshot (2.0f);
            theme::deviceColours (big);   // the colours met once
            auto again = big.clipped (0, 0, big.getWidth(), big.getHeight());   // a copy of its own
            const double t0 = kf::time::msCounterHiRes();
            theme::deviceColours (again);
            std::printf ("    a %dx%d frame into the theme: %.2f ms\n", again.getWidth(), again.getHeight(), kf::time::msCounterHiRes() - t0);
        }
        // KALIBRE_TEST_PICTURES=<folder>: the window as it looked, to see (on CI, KALIBRE_OWN_PICTURES's folder, kept).
        auto folder = kf::String (std::getenv ("KALIBRE_TEST_PICTURES") ? std::getenv ("KALIBRE_TEST_PICTURES") : "");
        if (folder.isEmpty()) folder = kf::String (std::getenv ("KALIBRE_OWN_PICTURES") ? std::getenv ("KALIBRE_OWN_PICTURES") : "");
        if (folder.isNotEmpty())
        {
            const auto f = File (folder).getChildFile ("reverberator-" + String (theme::palettes()[(size_t) palette].name).replaceCharacter (' ', '-') + ".png");
            f.deleteFile();
            e->snapshot().writePng (kf::File (f.getFullPathName().toStdString()));
        }
        return std::pair<double, size_t> (mean, colours.size());
    };
    int light = 0;
    for (int i = 0; i < (int) theme::palettes().size(); ++i) if (theme::palettes()[(size_t) i].light) light = i;
    const auto first = look (0), lit = look (light);
    if (std::getenv ("KALIBRE_TEST_PICTURES") != nullptr && *std::getenv ("KALIBRE_TEST_PICTURES")) look (1);
    theme::usePalette (0);
    std::printf ("    Midnight Yellow: brightness %.2f, %d colours; %s: %.2f, %d colours\n", first.first, (int) first.second,
                 theme::palettes()[(size_t) light].name, lit.first, (int) lit.second);
    CHECK (first.second >= 16 && lit.second >= 16);   // the JSFX drew
    CHECK (first.first < 0.35);                        // dark, as Reverberator draws itself
    CHECK (lit.first > 0.6);                           // light, as the theme is
}
