// Beats, Voice and Texture, three more ways to warp (decision 0219).
#include "Check.h"
#include "AudioTools.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "Held.h"
#include "Image.h"
#include "KeptUi.h"
#include "Maths.h"
#include "Messages.h"
#include "PluginManager.h"
#include "TempoMap.h"
#include "TheLook.h"
#include "Theme.h"
#include "Uikf.h"
#include "Warp.h"
#include "WarpMenu.h"

#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <tuple>
#include <utility>
#include <vector>

using namespace kal;
using kf::String;

namespace
{
using Buffer = kf::audio::Buffer<float>;
constexpr double rate = 48000;

CachedAudio sound (int frames, const std::function<float (int channel, int at)>& f)
{
    CachedAudio s;
    s.sampleRate = rate;
    s.buffer.setSize (2, frames);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < frames; ++i) s.buffer.setSample (c, i, f (c, i));
    return s;
}
// Two bars at 120: a drum each half beat, low ones and high, each ringing on until the next.
constexpr int each = 12000, drums = 16;
CachedAudio loop()
{
    return sound (each * drums, [] (int c, int i)
    {
        const double t = (i % each) / rate, hz = (i / each) % 2 == 0 ? 110.0 : 700.0;
        return (float) ((c == 0 ? 0.7 : 0.5) * std::exp (-t * 7.0) * std::min (1.0, t / 0.001) * std::sin (2.0 * kf::pi<double> * hz * t));
    });
}
std::shared_ptr<CachedAudio> warped (const CachedAudio& s, WarpMode mode, double bpm, double semitones = 0, double grainMs = 80, double random = 0.25)
{
    TempoMap tempo;
    tempo.setTempoAt (0, bpm);
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.length = (Tick) std::llround (s.buffer.getNumSamples() / rate * 2.0 * PPQ);
    c.audio.sourceBpm = 120;
    c.audio.warp = mode;
    c.audio.transpose = semitones;
    c.audio.grainMs = grainMs;
    c.audio.grainRandom = random;
    return AudioCache::render (s, c, tempo, rate);
}
double steepest (const Buffer& b)
{
    double most = 0;
    for (int i = 1; i < b.getNumSamples(); ++i) most = std::max (most, (double) std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));
    return most;
}
bool same (const Buffer& a, const Buffer& b)
{
    if (a.getNumSamples() != b.getNumSamples()) return false;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) if (a.getSample (c, i) != b.getSample (c, i)) return false;
    return true;
}
// How far from `due` the 20 ms of `in` from `hit` are in `out`, to the bit, if they are.
std::optional<int> whereIs (const Buffer& in, int hit, const Buffer& out, int due)
{
    for (int off = 0; off < 500; ++off)
        for (const int o : { due - off, due + off })
        {
            bool all = o >= 0 && o + 960 <= out.getNumSamples();
            for (int c = 0; c < 2 && all; ++c)
                for (int i = 0; i < 960 && all; ++i) all = out.getSample (c, o + i) == in.getSample (c, hit + i);
            if (all) return o - due;
        }
    return std::nullopt;
}
// How loud hz is, over the middle of the sound: by short windows, so a note whose phase wanders is all counted.
double amount (const Buffer& b, double hz)
{
    constexpr int n = 4096;
    double power = 0;
    int windows = 0;
    for (int from = b.getNumSamples() / 4; from + n < b.getNumSamples() * 3 / 4; from += n / 2, ++windows)
    {
        double s = 0, c = 0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * kf::pi<double> * i / n), a = 2.0 * kf::pi<double> * hz * i / rate;
            s += w * b.getSample (0, from + i) * std::sin (a);
            c += w * b.getSample (0, from + i) * std::cos (a);
        }
        power += (s * s + c * c) * 16.0 / n / n;
    }
    return std::sqrt (power / windows);
}
// An "ah": a voice's buzz shaped by three formants.
double mouth (double hz)
{
    double level = 0;
    for (const auto& [at, width, much] : { std::tuple { 700.0, 110.0, 1.0 }, { 1220.0, 120.0, 0.5 }, { 2600.0, 160.0, 0.25 } })
        level += much / std::sqrt (1.0 + std::pow ((hz - at) / width, 2.0));
    return level;
}
CachedAudio voice (double note)
{
    return sound ((int) rate * 2, [note] (int, int i)
    {
        double v = 0;
        for (int k = 1; k * note < 12000; ++k) v += mouth (k * note) * std::sin (2.0 * kf::pi<double> * k * note * i / rate + k * k * 0.7);
        return (float) (v * 0.1);
    });
}
} // namespace

TEST ("warping (0219): Beats moves each hit to its time and leaves its sound alone: its first 20 ms the file's own, to the bit, slower and faster")
{
    const auto s = loop();
    for (const double bpm : { 60.0, 90.0, 97.3, 110.0, 128.0, 140.0, 180.0 })
    {
        const auto out = warped (s, WarpMode::Beats, bpm);
        int moved = 0, latest = 0;
        for (int k = 0; k < drums; ++k)
        {
            const auto at = whereIs (s.buffer, each * k, out->buffer, (int) std::llround (each * k * 120.0 / bpm));
            moved += at.has_value() ? 1 : 0;
            latest = std::max (latest, std::abs (at.value_or (0)));
        }
        CHECK (latest <= 48);   // within a thousandth of a second of its time
        CHECK_EQ (moved, drums);
    }
}

TEST ("warping (0219): Beats never clicks: nothing in it is steeper than in the loop itself, slower, faster, or transposed; and nothing is played twice")
{
    const auto s = loop();
    const double own = steepest (s.buffer);
    for (const double bpm : { 60.0, 100.0, 119.0, 121.0, 140.0, 200.0 })
    {
        const auto out = warped (s, WarpMode::Beats, bpm);
        CHECK (out->buffer.getRMSLevel (0, 0, out->buffer.getNumSamples()) > 0.02f);
        CHECK (steepest (out->buffer) < own * 1.05);
        // As many hits as there were: slower, the next one's start isn't heard early, at the end of the one
        // before (faster, the hits come before the ones before have died down, and can't be counted by ear).
        if (bpm < 120) CHECK_EQ (audiotools::transients (out->buffer.getArrayOfReadPointers(), 2, out->buffer.getNumSamples(), rate).size(), (size_t) drums);
    }
    CHECK (steepest (warped (s, WarpMode::Beats, 100, -5)->buffer) < own * 1.05);
    // Up an octave: twice as steep, and no more.
    CHECK (steepest (warped (s, WarpMode::Beats, 100, 12)->buffer) < own * 2.1);
    // Held notes, cut where there's nothing to hide it: a sine that swells twice a beat.
    const auto held = sound (96000, [] (int, int i) { return (float) (0.4 * (i % 24000 < 12000 ? 0.05 : 1.0) * std::sin (2.0 * kf::pi<double> * 220.0 * i / rate)); });
    CHECK (steepest (warped (held, WarpMode::Beats, 90)->buffer) < steepest (held.buffer) * 1.1);
}

TEST ("warping (0219): Beats follows warp markers, plays backwards, and is the same every time; with no hits to cut at it's the sound at its own speed")
{
    const auto s = loop();
    TempoMap tempo;
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.length = PPQ * 8;
    c.audio.sourceBpm = 120;
    c.audio.warp = WarpMode::Beats;
    // The fifth hit, half a second into each bar's second half, a sixteenth late.
    c.audio.markers = { { 0.0, 0 }, { 1.0, PPQ * 2 + PPQ / 4 }, { 4.0, PPQ * 8 } };
    const auto out = AudioCache::render (s, c, tempo, rate);
    const auto late = whereIs (s.buffer, each * 4, out->buffer, 54000);
    CHECK (late.has_value() && std::abs (*late) <= 48);
    CHECK (same (out->buffer, AudioCache::render (s, c, tempo, rate)->buffer));
    c.audio.reversed = true;
    CHECK (AudioCache::render (s, c, tempo, rate)->buffer.getRMSLevel (0, 0, 96000) > 0.02f);

    const auto pad = sound (96000, [] (int, int i) { return (float) (0.3 * std::min (1.0, i / 48000.0) * std::sin (2.0 * kf::pi<double> * 220.0 * i / rate)); });
    const auto faster = warped (pad, WarpMode::Beats, 140);
    for (int i = 0; i < 60000; ++i) if (faster->buffer.getSample (0, i) != pad.buffer.getSample (0, i)) { CHECK (false); break; }
}

TEST ("warping (0219): at the song's own tempo, untransposed, each new way is the file itself, to the bit")
{
    const auto s = loop();
    for (const auto mode : { WarpMode::Beats, WarpMode::Voice, WarpMode::Texture }) CHECK (same (warped (s, mode, 120)->buffer, s.buffer));
}

TEST ("warping (0219): Spectral is the same every time, stretched past double too (its chance came from the clock: an export was never quite what was heard)")
{
    const auto s = loop();
    for (const double bpm : { 100.0, 50.0, 40.0 }) CHECK (same (warped (s, WarpMode::Spectral, bpm)->buffer, warped (s, WarpMode::Spectral, bpm)->buffer));
}

TEST ("warping (0219): Voice moves the pitch and leaves the mouth alone: transposed, each harmonic is as loud as that mouth would make it; Spectral moves the mouth too")
{
    const double note = 140;
    const auto s = voice (note);
    for (const double semitones : { -12.0, -7.0, -5.0, -3.0, 3.0, 5.0, 7.0, 12.0 })
    {
        const double now = note * std::pow (2.0, semitones / 12.0);
        // How far each harmonic to 3 kHz is from the mouth's own shape, in dB, their level apart.
        const auto away = [&] (WarpMode mode)
        {
            const auto out = warped (s, mode, 100, semitones);
            std::vector<double> d, weight;
            double mean = 0, all = 0;
            for (int k = 1; k * now < 3000; ++k)
            {
                d.push_back (20.0 * std::log10 (amount (out->buffer, k * now) / 0.1 / mouth (k * now) + 1.0e-9));
                weight.push_back (mouth (k * now));
                mean += d.back() * weight.back();
                all += weight.back();
            }
            mean /= all;
            double sum = 0;
            for (size_t i = 0; i < d.size(); ++i) sum += weight[i] * (d[i] - mean) * (d[i] - mean);
            return std::pair { std::sqrt (sum / all), mean };
        };
        const auto kept = away (WarpMode::Voice), moved = away (WarpMode::Spectral);
        std::printf ("    %+3.0f: Voice %.1f dB from the mouth (level %+.1f), Spectral %.1f\n", semitones, kept.first, kept.second, moved.first);
        CHECK (kept.first < 4.0);
        CHECK (kept.first < moved.first * 0.6);
        CHECK (std::abs (kept.second) < 4.0);
    }
    // Not transposed, there's no mouth to keep: it's Spectral, to the bit.
    CHECK (same (warped (s, WarpMode::Voice, 100)->buffer, warped (s, WarpMode::Spectral, 100)->buffer));
}

TEST ("warping (0219): Texture is as loud as the sound at any grain size and randomness, on its pitch, and the same every time; both sliders change it")
{
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> any (-0.3f, 0.3f);
    std::vector<float> hiss (96000);
    for (auto& v : hiss) v = any (rng);
    const auto noise = sound (96000, [&] (int, int i) { return hiss[(size_t) i]; });
    const auto chord = sound (96000, [] (int, int i)
    {
        double v = 0;
        for (const double hz : { 220.0, 277.18, 329.63, 1318.5 }) v += 0.12 * std::sin (2.0 * kf::pi<double> * hz * i / rate);
        return (float) v;
    });
    double worst = 0;
    for (const auto* s : { &noise, &chord })
        for (const double ms : { 10.0, 40.0, 80.0, 200.0, 500.0 })
            for (const double random : { 0.0, 0.25, 1.0 })
                for (const double bpm : { 60.0, 150.0 })
                {
                    const auto out = warped (*s, WarpMode::Texture, bpm, 0, ms, random);
                    const int n = out->buffer.getNumSamples();
                    const double db = 20.0 * std::log10 (out->buffer.getRMSLevel (0, n / 8, n * 3 / 4) / s->buffer.getRMSLevel (0, 0, 96000) + 1.0e-9);
                    if (std::abs (db) > 1.0) std::printf ("    %s, %.0f ms, %.0f%%, at %.0f: %+.2f dB\n", s == &noise ? "noise" : "a chord", ms, random * 100, bpm, db);
                    worst = std::max (worst, std::abs (db));
                }
    std::printf ("    at most %.2f dB from as loud\n", worst);
    CHECK (worst < 1.0);

    const auto usual = warped (chord, WarpMode::Texture, 90);
    CHECK (same (usual->buffer, warped (chord, WarpMode::Texture, 90)->buffer));
    CHECK (! same (usual->buffer, warped (chord, WarpMode::Texture, 90, 0, 80, 0.8)->buffer));
    CHECK (! same (usual->buffer, warped (chord, WarpMode::Texture, 90, 0, 200, 0.25)->buffer));
    // Transposed: on the new pitch, and gone from the old.
    const auto a = sound (96000, [] (int, int i) { return (float) (0.4 * std::sin (2.0 * kf::pi<double> * 1000.0 * i / rate)); });
    const auto up = warped (a, WarpMode::Texture, 90, 7, 200, 0);
    CHECK (amount (up->buffer, 1000.0 * std::pow (2.0, 7.0 / 12.0)) > 0.1);
    CHECK (amount (up->buffer, 1000.0) < 0.01);
}

TEST ("warping (0219): the Warp menu has all seven ways, the clip's own ticked; Texture… sets its grains in one undo step, and only a clip on Texture has it")
{
    testing::TheLook theLook;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Loop");
    testing::Held<kf::ui::View> host;
    host.setSize (1000, 700);
    ui::setHostView (&host.view, nullptr);
    Id id = 0;
    c.apply ("A Clip", [&] (Project& p)
    {
        Clip clip;
        id = clip.id = p.newId();
        clip.kind = Clip::Kind::Audio;
        clip.length = PPQ * 8;
        clip.audio.sourceLength = 4;
        p.track (t)->clips().push_back (clip);
    });
    const auto item = [&] (const char* starts)
    {
        const auto m = warpMenu (c, id);
        for (auto& i : m.items()) if (i.text.startsWith (starts)) return i;
        return kf::ui::Menu::Item();
    };
    for (const auto& [name, mode, label] : std::vector<std::tuple<const char*, WarpMode, const char*>> { { "Repitch", WarpMode::Repitch, "repitch" }, { "Beats", WarpMode::Beats, "beats" }, { "Granular", WarpMode::Granular, "granular" },
             { "Spectral", WarpMode::Spectral, "spectral" }, { "Voice", WarpMode::Voice, "voice" }, { "Texture:", WarpMode::Texture, "texture" }, { "Off", WarpMode::Off, "" } })
    {
        const auto i = item (name);
        CHECK (i.action != nullptr);
        if (i.action) i.action();
        CHECK (c.project.clip (id)->audio.warp == mode);
        CHECK (item (name).ticked);
        CHECK_EQ (String (warpLabel (mode)), String (label));
        CHECK_EQ (item ("Texture\xe2\x80\xa6").enabled, mode == WarpMode::Texture);
    }
    c.apply ("Warp", [&] (Project& p) { p.clip (id)->audio.warp = WarpMode::Texture; });
    askTexture (c, id);
    auto* asked = uikf::askedOnScreen();
    CHECK (asked != nullptr);
    if (asked == nullptr) return;
    std::vector<theme::Slider*> sliders;
    const std::function<void (kf::ui::View&)> look = [&] (kf::ui::View& v)
    {
        if (auto* s = dynamic_cast<theme::Slider*> (&v)) sliders.push_back (s);
        for (auto* child : v.children()) look (*child);
    };
    look (*asked);
    CHECK_EQ (sliders.size(), (size_t) 2);
    if (sliders.size() != 2) return;
    CHECK_EQ (sliders[0]->getValue(), 80.0);
    CHECK_EQ (sliders[1]->getValue(), 25.0);
    sliders[0]->setValue (200.0, kf::ui::Slider::Notify::sync);
    sliders[1]->setValue (60.0, kf::ui::Slider::Notify::sync);
    if (auto* window = kf::ui::Window::modal())
        testing::keptUi::show ("texture-question", kf::draw::Image::drawn (asked->getWidth(), asked->getHeight(), 2.0f, [&] (kf::draw::Canvas& g) { window->paint (g, asked->localBounds()); }));
    asked->answer (1);
    kf::messages::runDispatchLoopUntil (50);
    CHECK_EQ (c.project.clip (id)->audio.grainMs, 200.0);
    CHECK_EQ (c.project.clip (id)->audio.grainRandom, 0.6);
    c.undo();
    CHECK_EQ (c.project.clip (id)->audio.grainMs, 80.0);
    ui::setHostView (nullptr, nullptr);
}
