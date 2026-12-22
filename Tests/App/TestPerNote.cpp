// Per-note expression (decision 0208): on a track set to MPE, a CLAP or VST3 that takes each
// note's own bend, pressure and slide is told them note by note; any other plug-in, and any
// track not set to MPE, hears exactly what it always has.
#include "AudioFormats.h"
#include "Check.h"
#include "ClapFormat.h"
#include "Edit.h"
#include "Engine.h"
#include "Files.h"
#include "MadeDevice.h"
#include "Mpe.h"
#include "PluginApart.h"
#include "PluginManager.h"
#include "TrackProcessors.h"
#include "Vst3Host.h"

#include <cmath>

using namespace kal;
using kf::File;
using kf::String;
using Message = kf::midi::Message;

namespace
{
constexpr double rate = 48000;
constexpr int block = 256;

kf::plugins::Description clapNotes() { const auto f = clap::describe (KALIBRE_TEST_CLAP_NOTES); return f.empty() ? kf::plugins::Description {} : f[0]; }
kf::plugins::Description clapMpe() { const auto f = clap::describe (KALIBRE_TEST_CLAP_MPE); return f.empty() ? kf::plugins::Description {} : f[0]; }
kf::plugins::Description vst3Notes()
{
   #ifdef KALIBRE_TEST_VST3
    const auto f = vst3::describe (String (KALIBRE_TEST_VST3));
    if (! f.empty()) return f[0];
   #endif
    return {};
}

testing::Made made (const kf::plugins::Description& d)
{
    String error;
    auto p = d.pluginFormatName == "CLAP" ? clap::create (d, rate, block, error) : vst3::create (d, rate, block, error);
    if (p == nullptr) std::printf ("    couldn't be made: %s\n", error.toRawUTF8());
    return p;
}

struct Sent { int at; std::vector<std::uint8_t> bytes; };   // a sample, a message

std::vector<std::uint8_t> bend (int channel, double semitones)
{
    const int v = mpe::bendValue (semitones);
    return { (std::uint8_t) (0xe0 | channel), (std::uint8_t) (v & 127), (std::uint8_t) (v >> 7) };
}

std::vector<float> played (DeviceInstance& p, const std::vector<Sent>& sent, bool perNote, int blocks = 40)
{
    p.setPerNote (perNote);
    p.prepareToPlay (rate, block);
    std::vector<float> out;
    for (int b = 0; b < blocks; ++b)
    {
        kf::audio::Buffer<float> buffer (kf::largest (2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
        buffer.clear();
        kf::midi::Buffer midi;
        for (auto& s : sent)
            if (s.at >= b * block && s.at < (b + 1) * block) midi.addEvent (s.bytes.data(), (int) s.bytes.size(), s.at - b * block);
        p.processBlock (buffer, midi);
        for (int i = 0; i < block; ++i) out.push_back (buffer.getSample (0, i));
    }
    p.releaseResources();
    return out;
}

int apart (const std::vector<float>& a, const std::vector<float>& b)
{
    int n = a.size() == b.size() ? 0 : 1 << 20;
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) n += a[i] != b[i] ? 1 : 0;
    return n;
}
float loudest (const std::vector<float>& a) { float m = 0; for (auto v : a) m = std::max (m, std::abs (v)); return m; }
double said (DeviceInstance& p, int parameter) { return p.getParameters()[(size_t) parameter]->getText (p.getParameters()[(size_t) parameter]->getValue(), 32).getDoubleValue(); }

// Two notes at once, the first bent up an octave from its start: G, and C sounding as the C above (G over both,
// so an instrument that adds its voices up by key adds them in the same order).
// After MPE's zone message, as an MPE track's start sends it.
const std::vector<Sent> bentOctave { { 0, { 0xb0, 101, 0 } }, { 0, { 0xb0, 100, 6 } }, { 0, { 0xb0, 6, 15 } }, { 90, bend (1, 12.0) }, { 90, bend (2, 0.0) }, { 100, { 0x91, 60, 100 } }, { 100, { 0x92, 79, 100 } } };
const std::vector<Sent> octaveUp   { { 100, { 0x91, 72, 100 } }, { 100, { 0x92, 79, 100 } } };
} // namespace

TEST ("per-note expression (0208): one note of two bends alone, in a CLAP and a VST3 that take it note by note, and in a plug-in of its own process")
{
    for (const auto& d : { clapNotes(), vst3Notes() })
    {
        std::printf ("  %s (%s)\n", d.name.toRawUTF8(), d.pluginFormatName.toRawUTF8());
        auto p = made (d);
        CHECK (p != nullptr);
        if (p == nullptr) continue;
        const auto want = played (*p, octaveUp, true);
        const auto got = played (*p, bentOctave, true);
        CHECK (loudest (want) > 0.05f);
        CHECK_EQ (apart (want, got), 0);
        // Pressure and slide on one note of the two, half way: heard, and only from there.
        auto moved = octaveUp;
        moved.push_back ({ 5000, { 0xd1, 127 } });
        moved.push_back ({ 7000, { 0xb2, 74, 127 } });
        const auto louder = played (*p, moved, true);
        CHECK_EQ (apart ({ want.begin(), want.begin() + 5000 }, { louder.begin(), louder.begin() + 5000 }), 0);
        CHECK (apart ({ want.begin() + 5000, want.begin() + 7000 }, { louder.begin() + 5000, louder.begin() + 7000 }) > 1500);
        // The same in a process of its own (0192).
        String error;
        const auto ref = PluginManager::refFor (d);
        if (auto stand = PluginApart::create (ref, rate, block, error))
        {
            DeviceInstance held (std::move (stand));
            CHECK_EQ (apart (want, played (held, bentOctave, true)), 0);
        }
        else CHECK (false);
    }
}

TEST ("per-note expression (0208): off, or in a plug-in that takes MPE, MIDI goes as it always has; no move is told twice")
{
    {
        auto p = made (clapNotes());
        CHECK (p != nullptr);
        if (p == nullptr) return;
        const auto off = played (*p, bentOctave, false);
        CHECK_EQ (said (*p, 0), 2.0);   // both bends as MIDI
        played (*p, bentOctave, true);
        CHECK_EQ (said (*p, 0), 2.0);   // and no more of them
        CHECK (apart (off, played (*p, octaveUp, false)) > 1000);
    }
    {
        auto p = made (clapMpe());
        CHECK (p != nullptr);
        if (p == nullptr) return;
        const auto a = played (*p, bentOctave, false), b = played (*p, bentOctave, true);
        CHECK_EQ (apart (a, b), 0);
        CHECK_EQ (said (*p, 0), 4.0);
    }
    {
        auto p = made (vst3Notes());
        CHECK (p != nullptr);
        if (p == nullptr) return;
        std::vector<float> before, after;
        played (*p, octaveUp, true);
        for (auto* q : p->getParameters()) before.push_back (q->getValue());
        played (*p, bentOctave, true);
        for (auto* q : p->getParameters()) after.push_back (q->getValue());
        CHECK ((before == after));      // its stand-ins for MIDI's bends weren't moved
        played (*p, bentOctave, false);
        after.clear();
        for (auto* q : p->getParameters()) after.push_back (q->getValue());
        CHECK ((before != after));      // as they always were, off
    }
}

TEST ("per-note expression (0208): a song: a note drawn bending on a track set to MPE bends alone in its CLAP; the same song not set to MPE sounds as before")
{
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("per-note");
    folder.createDirectory();
    PluginManager plugins;
    const auto ref = PluginManager::refFor (clapNotes());
    const auto song = [&] (bool mpe, int pitch, double semitones)
    {
        Project p;
        const Id t = edit::addTrack (p, TrackKind::Track, "Seaboard");
        p.track (t)->mpe = mpe;
        edit::addDevice (p, t, ref, DeviceRole::Instrument);
        const Id c = edit::addMidiClip (p, t, 0, PPQ * 4);
        Note a { .start = 0, .length = PPQ * 2, .pitch = pitch };
        a.expression = { { 0, semitones, 0.0, 0.0 } };
        edit::addNote (p, c, a);
        edit::addNote (p, c, Note { .start = 0, .length = PPQ * 2, .pitch = 64 });
        Note late { .start = PPQ * 2, .length = PPQ, .pitch = 67 };
        edit::addNote (p, c, late);
        Engine engine (plugins);
        const auto out = folder.getChildFile ("out.wav");
        Engine::RenderOptions o;
        o.sampleRate = rate;
        o.bitDepth = 32;   // no dither
        String error;
        CHECK (engine.render (p, folder, out, o, {}, error));
        std::vector<float> samples;
        if (auto r = kf::audio::Reader::open (out))
        {
            kf::audio::Buffer<float> b (2, (int) r->lengthInSamples);
            r->read (b.getArrayOfWritePointers(), 2, 0, b.getNumSamples());
            samples.assign (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
        }
        return samples;
    };
    const auto bent = song (true, 60, 12.0), up = song (true, 72, 0.0);
    CHECK (loudest (up) > 0.03f);
    std::printf ("  %d samples; %d apart\n", (int) up.size(), apart (bent, up));
    CHECK_EQ (apart (bent, up), 0);   // the song starts on the note, and still says its bend
    CHECK_EQ (apart (song (false, 60, 12.0), song (false, 60, 0.0)), 0);
}

TEST ("per-note expression (0208): playing from a note itself, its bend and its articulation's switch are still sent, just before it; from after it, not")
{
    Project p;
    ArticulationMap map;
    map.id = p.newId();
    map.name = "Strings";
    Articulation longs, shorts;
    longs.name = "Long"; longs.keyswitch = 24;
    shorts.name = "Staccato"; shorts.keyswitch = 25;
    map.articulations = { longs, shorts };
    p.articulationMaps.push_back (map);
    const Id t = edit::addTrack (p, TrackKind::Track, "Violins");
    p.track (t)->articulationMap = map.id;
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 8);
    Note n { .start = PPQ * 2, .length = PPQ, .pitch = 60 };
    n.articulation = 1;
    edit::addNote (p, c, n);
    const double at = p.tempo.secondsAt (PPQ * 2);
    const auto from = [&] (double seconds)
    {
        Shared shared;
        DeviceInstance held (std::make_unique<TrackSource> (shared, t));
        auto& source = *kfOf<TrackSource> (&held);
        auto data = std::make_unique<TrackSource::Data>();
        data->compiled = playback::compile (p, *p.track (t));
        data->tempo = p.tempo;
        source.data.post (std::move (data));
        held.prepareToPlay (rate, block);
        shared.clock.rate = rate;
        shared.clock.playing = true;
        shared.clock.jumped = true;
        shared.clock.start = seconds;
        shared.clock.samples = block;
        kf::audio::Buffer<float> b (2, block);
        b.clear();
        kf::midi::Buffer midi;
        held.processBlock (b, midi);
        std::string heard;
        for (const auto m : midi)
            if ((m.data[0] & 0xf0) == 0x90 && m.data[2] != 0) heard += std::to_string ((int) m.data[1]) + "@" + std::to_string (m.samplePosition) + " ";
        return heard;
    };
    CHECK_EQ (from (at), std::string ("25@0 60@0 "));             // starting on the note
    CHECK_EQ (from (at - 0.002), std::string ("25@48 60@96 "));   // from before, each at its time
    CHECK_EQ (from (at + 0.001), std::string());                  // from after its start: nothing
}
