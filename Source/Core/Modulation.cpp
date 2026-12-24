#include "Modulation.h"
#include "Edit.h"
#include "Playback.h"

#include <algorithm>

namespace kal::modulation
{

namespace
{
constexpr double twoPi = 6.283185307179586;
double wrap (double x) { return x - std::floor (x); }
} // namespace

double lfoShape (LfoShape shape, double phase, double held)
{
    phase = wrap (phase);
    switch (shape)
    {
        case LfoShape::Sine:          return std::sin (twoPi * phase);
        case LfoShape::Triangle:      return phase < 0.25 ? phase * 4.0 : (phase < 0.75 ? 2.0 - phase * 4.0 : phase * 4.0 - 4.0);
        case LfoShape::SawUp:         return phase * 2.0 - 1.0;
        case LfoShape::SawDown:       return 1.0 - phase * 2.0;
        case LfoShape::Square:        return phase < 0.5 ? 1.0 : -1.0;
        case LfoShape::SampleAndHold: return held;
    }
    return 0;
}

double tableAt (const std::vector<float>& table, double phase)
{
    if (table.empty()) return 0;
    const double x = wrap (phase) * static_cast<double> (table.size());
    const size_t i = static_cast<size_t> (x) % table.size();
    const size_t j = (i + 1) % table.size();
    const double f = x - std::floor (x);
    return table[i] + (table[j] - table[i]) * f;
}

std::vector<float> tableFromSamples (const float* samples, int frames, int size)
{
    std::vector<float> out (static_cast<size_t> (std::max (2, size)), 0.0f);
    if (! samples || frames <= 0) return out;
    // Each point is the average of its stretch of samples' level, signed by
    // their mean, so a drum loop becomes its rhythm and a pad its swell.
    float peak = 0;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const auto a = static_cast<int> (static_cast<double> (i) / out.size() * frames);
        const auto b = std::max (a + 1, static_cast<int> (static_cast<double> (i + 1) / out.size() * frames));
        double sum = 0, abs = 0;
        for (int k = a; k < b && k < frames; ++k) { sum += samples[k]; abs += std::abs (samples[k]); }
        const double n = std::max (1, b - a);
        const double level = abs / n;
        out[i] = static_cast<float> (sum >= 0 ? level : -level);
        peak = std::max (peak, std::abs (out[i]));
    }
    if (peak > 0) for (auto& v : out) v /= peak;
    return out;
}

//==============================================================================
// Drawing (decision 0149)

void drawLine (std::vector<float>& table, double phaseA, double valueA, double phaseB, double valueB)
{
    if (table.empty()) return;
    if (phaseB < phaseA) { std::swap (phaseA, phaseB); std::swap (valueA, valueB); }
    const double n = static_cast<double> (table.size());
    // Every point the stroke spans, both ends' neighbours included, so the
    // shape read between points is the line too.
    const auto first = static_cast<long> (std::floor (phaseA * n + 1e-9));
    const auto last = static_cast<long> (std::ceil (phaseB * n - 1e-9));
    for (long i = first; i <= last; ++i)
    {
        const double at = static_cast<double> (i) / n;
        const double f = phaseB > phaseA ? std::clamp ((at - phaseA) / (phaseB - phaseA), 0.0, 1.0) : 1.0;
        const double v = std::clamp (valueA + (valueB - valueA) * f, -1.0, 1.0);
        const long size = static_cast<long> (table.size());
        table[static_cast<size_t> (((i % size) + size) % size)] = static_cast<float> (v);
    }
}

std::vector<float> smoothed (const std::vector<float>& in)
{
    const size_t n = in.size();
    if (n < 3) return in;
    std::vector<float> out (n);
    for (size_t i = 0; i < n; ++i)
    {
        const float a = in[(i + n - 2) % n], b = in[(i + n - 1) % n], c = in[i], d = in[(i + 1) % n], e = in[(i + 2) % n];
        out[i] = (a + 4.0f * b + 6.0f * c + 4.0f * d + e) / 16.0f;
    }
    return out;
}

std::vector<float> drawable (const std::vector<float>& in)
{
    constexpr size_t fine = 256;
    if (in.size() >= fine) return in;
    std::vector<float> out (fine, 0.0f);
    if (in.empty()) return out;
    for (size_t i = 0; i < fine; ++i) out[i] = static_cast<float> (tableAt (in, static_cast<double> (i) / fine));
    return out;
}

std::vector<float> randomShape (std::uint32_t roll, int size)
{
    const size_t n = static_cast<size_t> (std::max (8, size));
    std::vector<float> out (n, 0.0f);
    // Kalibre's own dice (xorshift), the same on every computer.
    std::uint32_t state = roll * 2654435761u + 0x9e3779b9u;
    if (state == 0) state = 1;
    auto next = [&state]
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<double> (state) / 4294967295.0;
    };
    for (int i = 0; i < 4; ++i) next();
    auto ramps = [&] (std::vector<float>& t)
    {
        // Points around the cycle, joined by straight lines; some held flat.
        const int points = 3 + static_cast<int> (next() * 5);
        std::vector<std::pair<double, double>> at;
        for (int i = 0; i < points; ++i) at.push_back ({ (i + next() * 0.8) / points, next() * 2.0 - 1.0 });
        for (int i = 0; i < points; ++i)
        {
            auto [p0, v0] = at[static_cast<size_t> (i)];
            auto [p1, v1] = at[static_cast<size_t> ((i + 1) % points)];
            if (i + 1 == points) p1 += 1.0;
            if (next() < 0.3) v1 = v0;   // a hold
            drawLine (t, p0, v0, p1, v1);
        }
    };
    const double kind = next();
    if (kind < 0.35)
    {
        // A smooth wave: a few harmonics, each its own size and place.
        double amp[4], ph[4];
        for (int h = 0; h < 4; ++h) { amp[h] = next() / (1.0 + h * 0.7); ph[h] = next(); }
        for (size_t i = 0; i < n; ++i)
        {
            double v = 0;
            for (int h = 0; h < 4; ++h) v += amp[h] * std::sin (twoPi * ((h + 1) * static_cast<double> (i) / n + ph[h]));
            out[i] = static_cast<float> (v);
        }
    }
    else if (kind < 0.55)
    {
        // Steps: 4, 8 or 16 levels, each held.
        const int steps = 4 << static_cast<int> (next() * 3);
        std::vector<float> levels;
        for (int i = 0; i < steps; ++i) levels.push_back (static_cast<float> (next() * 2.0 - 1.0));
        for (size_t i = 0; i < n; ++i) out[i] = levels[i * static_cast<size_t> (steps) / n];
    }
    else if (kind < 0.85)
        ramps (out);
    else
    {
        // Ramps, smoothed, with a few steps cut in.
        ramps (out);
        out = smoothed (smoothed (out));
        const int cuts = 1 + static_cast<int> (next() * 3);
        for (int k = 0; k < cuts; ++k)
        {
            const double from = next();
            const double v = next() * 2.0 - 1.0;
            drawLine (out, from, v, from + 0.05 + next() * 0.1, v);
        }
    }
    float peak = 0;
    for (auto v : out) peak = std::max (peak, std::abs (v));
    if (peak < 1e-6f) { out[0] = 1.0f; peak = 1.0f; }
    for (auto& v : out) v = std::clamp (v / peak, -1.0f, 1.0f);
    return out;
}

//==============================================================================
void Runner::prepare (double sr)
{
    sampleRate = sr > 0 ? sr : 48000;
    reset();
}

void Runner::reset()
{
    phase = 0;
    stage = Stage::Idle;
    env = 0;
    follow = 0;
    pendingOn = 0;
    held = 0;
    pendingOff = false;
    current = 0;
}

namespace
{
// Sample and Hold's value in a cycle, -1 to 1: chance, but the same each time that cycle's played
// (splitmix64 of the modulator and the cycle).
double chanceIn (Id modulator, double cycle)
{
    auto x = static_cast<std::uint64_t> (modulator) * 0x9e3779b97f4a7c15ull + static_cast<std::uint64_t> (static_cast<std::int64_t> (cycle));
    for (int i = 0; i < 2; ++i)
    {
        x += 0x9e3779b97f4a7c15ull;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
        x ^= x >> 31;
    }
    return static_cast<double> (x >> 11) / 9007199254740992.0 * 2.0 - 1.0;
}

// An LFO's or a wavetable's, `cycles` round.
double cyclic (const Modulator& m, double cycles)
{
    const double held = m.kind == ModKind::Lfo && m.shape == LfoShape::SampleAndHold ? chanceIn (m.id, std::floor (cycles)) : 0.0;
    const double v = m.kind == ModKind::Lfo ? lfoShape (m.shape, cycles, held) : tableAt (m.table, cycles);
    return m.bipolar ? v : v * 0.5 + 0.5;
}
} // namespace

double valueAt (const Modulator& m, double ppq) { return cyclic (m, ppq / std::max (1e-6, m.syncBeats) + m.phase); }

double Runner::runEnvelope (const Modulator& m, double seconds, bool hasSustain)
{
    if (pendingOn > 0)
    {
        pendingOn = 0;
        stage = Stage::Attack;     // retriggered from where it is, so it never clicks
    }
    if (pendingOff)
    {
        pendingOff = false;
        if (hasSustain && stage != Stage::Idle) stage = Stage::Release;
    }
    const double sustain = hasSustain ? std::clamp (m.sustain, 0.0, 1.0) : 0.0;
    double left = seconds;
    int guard = 0;
    while (left > 0 && guard++ < 8)
    {
        switch (stage)
        {
            case Stage::Idle: env = 0; left = 0; break;
            case Stage::Attack:
            {
                const double rate = 1.0 / std::max (1e-4, m.attack);
                const double need = (1.0 - env) / rate;
                if (need > left) { env += rate * left; left = 0; }
                else { env = 1.0; left -= need; stage = Stage::Decay; }
                break;
            }
            case Stage::Decay:
            {
                const double rate = 1.0 / std::max (1e-4, m.decay);
                const double need = (env - sustain) / rate;
                if (need > left) { env -= rate * left; left = 0; }
                else { env = sustain; left -= need; stage = hasSustain ? Stage::Sustain : Stage::Idle; }
                break;
            }
            case Stage::Sustain: env = sustain; left = 0; break;
            case Stage::Release:
            {
                const double rate = 1.0 / std::max (1e-4, m.release);
                const double need = env / rate;
                if (need > left) { env -= rate * left; left = 0; }
                else { env = 0; left = 0; stage = Stage::Idle; }
                break;
            }
        }
    }
    return env;
}

double Runner::advance (const Modulator& m, const Clock& clock, double inputLevel)
{
    const double seconds = clock.samples / clock.sampleRate;
    switch (m.kind)
    {
        case ModKind::Lfo:
        case ModKind::Wavetable:
        {
            // Locked to the bar: the same place in the song gives the same value. When the song
            // stops, it goes on from there.
            if (m.sync && clock.playing) phase = clock.ppq / std::max (1e-6, m.syncBeats);
            else phase += (m.sync ? clock.bpm / 60.0 / std::max (1e-6, m.syncBeats) : m.rateHz) * seconds;
            current = cyclic (m, phase + m.phase);
            break;
        }
        case ModKind::Adsr: current = runEnvelope (m, seconds, true); break;
        case ModKind::Adr:  current = runEnvelope (m, seconds, false); break;
        case ModKind::EnvelopeFollower:
        {
            const double target = std::clamp (inputLevel * m.followGain, 0.0, 1.0);
            const double time = target > follow ? m.followAttack : m.followRelease;
            const double coeff = 1.0 - std::exp (-seconds / std::max (1e-4, time));
            follow += (target - follow) * coeff;
            current = follow;
            break;
        }
    }
    return current;
}

//==============================================================================
// Printing (decision 0148)

std::vector<Point> played (const Modulator& m, const TempoMap& tempo, Tick from, Tick to,
                           const std::vector<std::pair<double, bool>>& notes, double stepSeconds)
{
    std::vector<Point> out;
    if (to <= from) return out;
    constexpr double rate = 48000;
    const int samples = std::max (1, static_cast<int> (std::lround (std::max (0.0005, stepSeconds) * rate)));
    const double dt = samples / rate;
    const double start = tempo.secondsAt (from), end = tempo.secondsAt (to);
    const bool envelope = m.kind == ModKind::Adsr || m.kind == ModKind::Adr;
    // An envelope begun before the span is heard into it: started a few seconds early.
    const double first = envelope ? std::max (0.0, start - 8.0) : start;
    Runner r;
    r.prepare (rate);
    size_t next = 0;
    for (long i = 0;; ++i)
    {
        const double s = first + static_cast<double> (i) * dt;
        if (s >= end - 1e-9) break;
        double v;
        if (envelope)
        {
            v = r.value();   // where it is at s; the notes in the next few ms start it moving
            while (next < notes.size() && notes[next].first < s + dt)
            {
                if (notes[next].second) r.noteOn(); else r.noteOff();
                ++next;
            }
            r.advance (m, { rate, samples, true, tempo.ticksAt (s) / PPQ, tempo.bpmAt (tempo.tickAt (s)) }, 0);
        }
        else
            v = r.advance (m, { rate, samples, true, tempo.ticksAt (s) / PPQ, tempo.bpmAt (tempo.tickAt (s)) }, 0);
        if (s < start - 1e-9) continue;
        const Tick t = std::clamp (tempo.tickAt (s), from, to - 1);
        if (! out.empty() && out.back().tick >= t) continue;   // at a slow tempo, two steps in one tick
        out.push_back ({ t, v });
    }
    return out;
}

std::vector<Point> simplified (const std::vector<Point>& in, double tolerance)
{
    if (in.size() <= 2) return in;
    std::vector<char> keep (in.size(), 0);
    keep.front() = keep.back() = 1;
    std::vector<std::pair<size_t, size_t>> stack { { 0, in.size() - 1 } };
    while (! stack.empty())
    {
        const auto [a, b] = stack.back();
        stack.pop_back();
        if (b <= a + 1) continue;
        const double span = static_cast<double> (in[b].tick - in[a].tick);
        double worst = -1;
        size_t at = a;
        for (size_t i = a + 1; i < b; ++i)
        {
            const double f = span > 0 ? static_cast<double> (in[i].tick - in[a].tick) / span : 0.0;
            const double d = std::abs (in[i].value - (in[a].value + (in[b].value - in[a].value) * f));
            if (d > worst) { worst = d; at = i; }
        }
        if (worst > tolerance)
        {
            keep[at] = 1;
            stack.push_back ({ a, at });
            stack.push_back ({ at, b });
        }
    }
    std::vector<Point> out;
    for (size_t i = 0; i < in.size(); ++i) if (keep[i]) out.push_back (in[i]);
    return out;
}

int print (Project& p, Id trackId, Id modId, Tick from, Tick to, const std::vector<double>& bases)
{
    auto* t = p.track (trackId);
    if (! t || to <= from) return 0;
    auto found = std::find_if (t->modulators.begin(), t->modulators.end(), [modId] (const Modulator& x) { return x.id == modId; });
    if (found == t->modulators.end() || ! printable (found->kind) || found->targets.empty()) return 0;
    const Modulator m = *found;

    // What starts its envelopes: the notes the track plays, as the engine hears them.
    std::vector<std::pair<double, bool>> notes;
    if (m.kind == ModKind::Adsr || m.kind == ModKind::Adr)
    {
        auto compiled = playback::compile (p, *t);
        std::stable_sort (compiled.midi.begin(), compiled.midi.end(), [] (const playback::MidiMessage& a, const playback::MidiMessage& b)
                          { return a.seconds != b.seconds ? a.seconds < b.seconds : a.order < b.order; });
        for (const auto& msg : compiled.midi)
        {
            const int status = msg.bytes[0] & 0xf0;
            if (status == 0x90 && msg.bytes[2] > 0) notes.push_back ({ msg.seconds, true });
            else if (status == 0x80 || status == 0x90) notes.push_back ({ msg.seconds, false });
        }
    }
    const auto line = simplified (played (m, p.tempo, from, to, notes));

    int written = 0;
    for (size_t i = 0; i < m.targets.size(); ++i)
    {
        const auto& target = m.targets[i];
        AutoTarget at;
        at.kind = AutoTarget::Kind::DeviceParam;
        at.device = target.device;
        at.param = target.param;
        at.paramName = target.paramName;
        const double base = i < bases.size() ? bases[i] : 0.5;
        auto& lane = edit::laneFor (*t, at, base);
        if (lane.id == 0) lane.id = p.newId();
        lane.shown = true;
        const AutomationLane old = lane;
        const Tick lead = std::max<Tick> (0, from - 1);
        auto& pts = lane.points;
        pts.erase (std::remove_if (pts.begin(), pts.end(), [&] (const AutoPoint& x) { return x.tick >= lead && x.tick <= to; }), pts.end());
        if (from > 0) pts.push_back ({ lead, edit::valueAt (old, lead, base), 0, false });
        for (const auto& x : line)
            pts.push_back ({ x.tick, applied (edit::valueAt (old, x.tick, base), x.value, target.amount), 0, false });
        pts.push_back ({ to, edit::valueAt (old, to, base), 0, false });
        std::stable_sort (pts.begin(), pts.end(), [] (const AutoPoint& a, const AutoPoint& b) { return a.tick < b.tick; });
        ++written;
    }
    for (auto& x : t->modulators) if (x.id == modId) x.on = false;
    return written;
}

} // namespace kal::modulation
