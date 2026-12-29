#include "Locks.h"
#include "Resampler.h"
#include "Maths.h"
#include "Warp.h"
#include "AudioFiles.h"

#include "AudioTools.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>

namespace kal
{

AudioCache::AudioCache() = default;

AudioCache::~AudioCache()
{
    pool.removeAllJobs (true, 10000);
}

void AudioCache::setSampleRate (double r)
{
    if (std::abs (r - rate) < 0.5) return;
    rate = r;
    clear();
}

void AudioCache::clear()
{
    const kf::ScopedLock sl (lock);
    ready.clear();
}

void AudioCache::forgetUnused()
{
    const kf::ScopedLock sl (lock);
    for (auto it = ready.begin(); it != ready.end();)
        it = asked.count (it->first) ? std::next (it) : ready.erase (it);
    asked.clear();
}

size_t AudioCache::bytesHeld() const
{
    const kf::ScopedLock sl (lock);
    size_t total = 0;
    for (auto& [key, audio] : ready)
        if (audio) total += (size_t) audio->buffer.getNumChannels() * (size_t) audio->buffer.getNumSamples() * sizeof (float);
    return total;
}

bool AudioCache::describe (const kf::File& f, double& seconds, double& sampleRate, int& channels)
{
    auto r = audiofile::open (f);
    if (! r || r->sampleRate <= 0) return false;
    seconds = (double) r->lengthInSamples / r->sampleRate;
    sampleRate = r->sampleRate;
    channels = (int) r->numChannels;
    return true;
}

std::shared_ptr<const CachedAudio> AudioCache::load (const kf::File& f)
{
    auto r = audiofile::open (f);
    if (! r || r->sampleRate <= 0) return nullptr;
    // Whole, however long (it stopped at half an hour until 0218), but for what a buffer can count:
    // over 12 hours at 48 kHz.
    constexpr double most = 2.0e9;
    const auto frames = (int) kf::smallest<std::int64_t> (r->lengthInSamples, (std::int64_t) (most * kf::smallest (1.0, r->sampleRate / rate)));
    kf::audio::Buffer<float> raw (2, frames);
    audiofile::read (*r, raw, 0, frames, 0, true, r->numChannels > 1);
    if (r->numChannels == 1) raw.copyFrom (1, 0, raw, 0, 0, frames);

    auto out = std::make_shared<CachedAudio>();
    out->sampleRate = rate;
    if (std::abs (r->sampleRate - rate) < 0.5)
        out->buffer = std::move (raw);
    else
    {
        const kf::dsp::Resampler convert (r->sampleRate, rate);
        const int outFrames = (int) convert.outputFor (frames);
        out->buffer.setSize (2, outFrames);
        convert.process (raw.getReadPointer (0), frames, out->buffer.getWritePointer (0), outFrames);
        if (r->numChannels == 1) out->buffer.copyFrom (1, 0, out->buffer, 0, 0, outFrames);
        else convert.process (raw.getReadPointer (1), frames, out->buffer.getWritePointer (1), outFrames);
    }
    return out;
}

std::shared_ptr<const CachedAudio> AudioCache::file (const kf::File& f)
{
    const auto key = "file:" + f.getFullPathName() + "@" + kf::String (rate);
    {
        const kf::ScopedLock sl (lock);
        asked.insert (key);
        if (auto it = ready.find (key); it != ready.end()) return it->second;
    }
    auto loaded = load (f);
    const kf::ScopedLock sl (lock);
    if (loaded) ready[key] = loaded;
    return loaded;
}

//==============================================================================
double AudioCache::sourceSecondsAt (const AudioData& a, Tick t)
{
    return audiotools::sourceSecondsAt (a, t);
}

std::optional<double> AudioCache::unstretchedStart (const Clip& clip, const TempoMap& tempo, double rate)
{
    const auto& a = clip.audio;
    const Tick contentStart = clip.start - clip.offset;
    const Tick contentLength = clip.loopLength > 0 ? clip.loopLength : clip.offset + clip.length;
    const double t0 = tempo.secondsAt (contentStart);
    // How far the file is ahead of the song, at a moment of the clip's content.
    auto lead = [&] (Tick t)
    {
        const double s = sourceSecondsAt (a, t);
        const double song = tempo.secondsAt (contentStart + t) - t0;
        return (s < 0 ? a.sourceStart + song : s) - song;
    };
    // Where either can bend: the ends, the markers, the tempo's changes; and halfway between.
    std::vector<Tick> at { 0, contentLength };
    for (auto& m : a.markers) if (m.tick > 0 && m.tick < contentLength) at.push_back (m.tick);
    for (auto& tp : tempo.tempos()) if (tp.tick > contentStart && tp.tick < contentStart + contentLength) at.push_back (tp.tick - contentStart);
    std::sort (at.begin(), at.end());
    at.erase (std::unique (at.begin(), at.end()), at.end());
    const size_t ends = at.size();
    for (size_t i = 0; i + 1 < ends; ++i) at.push_back ((at[i] + at[i + 1]) / 2);
    const double first = lead (0);
    for (Tick t : at)
        if (std::abs (lead (t) - first) * rate > 0.01) return std::nullopt;
    return first;
}

namespace
{
// A hit's own start. The hit finder looks at 5 ms at a time and can take the ringing of the
// sound before for it, 5 ms early: this is where it first stands above that ringing.
int startOfHit (const kf::audio::Buffer<float>& b, int found, double rate)
{
    const int look = (int) (0.010 * rate), end = kf::smallest (b.getNumSamples(), found + look);
    const auto loudness = [&b] (int i) { return kf::largest (std::abs (b.getSample (0, i)), std::abs (b.getSample (1, i))); };
    float ringing = 0, top = 0;
    for (int i = kf::largest (0, found - look); i < found; ++i) ringing = kf::largest (ringing, loudness (i));
    for (int i = found; i < end; ++i) top = kf::largest (top, loudness (i));
    const float above = kf::largest (top * 0.1f, ringing * 1.2f);
    for (int i = found; i < end; ++i) if (loudness (i) >= above) return i;
    return found;
}

// Beats (0219): the sound cut at its hits, each played at its own time and never stretched.
// `place` is where in the file (its frames) each frame of the song is.
void playBeats (const kf::audio::Buffer<float>& source, kf::audio::Buffer<float>& out, double rate, double pitch, const std::function<double (double)>& place)
{
    const int frames = out.getNumSamples(), srcFrames = source.getNumSamples();
    // Before a hit, the one before gives way to it over this long: at the hit itself it's the only one.
    const int lead = kf::largest (8, (int) (0.003 * rate));
    struct Piece { int from, at; };   // the hit in the file, and in the song
    std::vector<Piece> pieces { { (int) std::llround (place (0)), 0 } };
    int nextHit = std::numeric_limits<int>::max();   // the first past the clip's end: its start isn't heard either

    // Always from the whole file, so a clip cut in two finds the hits it did.
    int done = 0;   // every frame before it plays something before the next hit
    const int early = (int) (0.001 * rate);   // cut this long before each, so all of its start is there
    for (const int found : audiotools::transients (source.getArrayOfReadPointers(), 2, srcFrames, rate))
    {
        const int hit = startOfHit (source, found, rate);
        if (hit - pieces.front().from < 2 * lead) continue;
        int before = done, after = done;
        while (after < frames && place (after) < hit) { before = after; after += 256; }
        after = kf::smallest (after, frames);
        if (after >= frames && place (frames) < hit) { nextHit = hit - early; break; }
        while (after - before > 1)
        {
            const int middle = before + (after - before) / 2;
            (place (middle) < hit ? before : after) = middle;
        }
        done = before;
        const int at = hit - place (before) < place (after) - hit ? before : after;
        const int cut = at - (int) std::llround (early / pitch);
        if (cut - pieces.back().at >= 2 * lead) pieces.push_back ({ hit - early, cut });
    }

    kf::dsp::VarispeedReader reader;
    const float* const from[] { source.getReadPointer (0), source.getReadPointer (1) };
    for (size_t k = 0; k < pieces.size(); ++k)
    {
        const auto& p = pieces[k];
        const bool last = k + 1 == pieces.size();
        const int next = last ? frames : pieces[k + 1].at;              // the next hit, in the song
        const int nextFrom = last ? nextHit : pieces[k + 1].from;       // and in the file
        const int gives = last ? frames : next - lead;                  // where it begins to give way
        // Where its own sound runs out, just before the next hit's begins in the file. Played slower (or
        // higher), that's before the next hit is due: it fades there, and there's a gap.
        const double runsOut = nextFrom == std::numeric_limits<int>::max() ? frames + lead : p.at + (nextFrom - lead - p.from) / pitch;
        const bool gap = runsOut < gives - lead / 2;
        const int end = gap ? kf::smallest (frames, (int) runsOut) : next;
        const int fade = gap ? kf::limit (lead, (int) (0.03 * rate), (end - p.at) / 3) : lead;
        for (int o = kf::largest (0, k == 0 ? 0 : p.at - lead); o < end; ++o)
        {
            float gain = 1.0f;
            if (o < p.at) gain = 0.5f - 0.5f * std::cos (kf::pi<float> * (float) (o - (p.at - lead)) / (float) lead);
            else if (gap && o >= end - fade) gain = 0.5f + 0.5f * std::cos (kf::pi<float> * (float) (o - (end - fade)) / (float) fade);
            else if (! gap && ! last && o >= gives) gain = 0.5f + 0.5f * std::cos (kf::pi<float> * (float) (o - gives) / (float) lead);
            float both[2];
            reader.read (from, 2, srcFrames, p.from + (o - p.at) * pitch, pitch, both);   // untransposed, the file's own samples
            for (int c = 0; c < 2; ++c)
                if (gain == 1.0f && o >= p.at) out.setSample (c, o, both[c]);
                else out.addSample (c, o, gain * both[c]);
        }
    }
}

// Chance, but the same chance each time: the nth of them, -1 to 1.
double chance (std::uint64_t n)
{
    n = (n + 1) * 0x9e3779b97f4a7c15ull;
    n = (n ^ (n >> 30)) * 0xbf58476d1ce4e5b9ull;
    n = (n ^ (n >> 27)) * 0x94d049bb133111ebull;
    return (double) ((n ^ (n >> 31)) >> 11) / (double) (1ull << 52) - 1.0;
}

// Texture (0219): grains of the length asked for, two at once, each up to `random` of its
// length from its place. Grains that don't line up add up quieter than ones that do, by how much
// depends on the sound: so each moment is brought to the level its grains have in the file.
void playTexture (const kf::audio::Buffer<float>& source, kf::audio::Buffer<float>& out, double rate, double pitch, double grainMs, double random, const std::function<double (double)>& place)
{
    const int frames = out.getNumSamples(), srcFrames = source.getNumSamples();
    const int hop = kf::largest (16, (int) (kf::limit (5.0, 2000.0, grainMs) * 0.001 * rate / 2.0)), grain = hop * 2;
    // In place, one grain gives way to the next as their waves add up; scattered, as their powers do.
    const double shape = 1.0 - 0.5 * kf::limit (0.0, 1.0, random * 10.0);
    std::vector<float> window ((size_t) grain);
    double squares = 0;
    for (int i = 0; i < grain; ++i)
    {
        window[(size_t) i] = (float) std::pow (0.5 - 0.5 * std::cos (kf::twoPi<double> * i / grain), shape);
        squares += (double) window[(size_t) i] * window[(size_t) i];
    }
    const int count = (frames + grain) / hop + 4;   // the kth starts at (k - 1) hops
    std::vector<double> wanted ((size_t) count), had ((size_t) count);
    kf::dsp::VarispeedReader reader;
    const float* const from[] { source.getReadPointer (0), source.getReadPointer (1) };
    for (int k = 0; k < count; ++k)
    {
        const int start = (k - 1) * hop;
        const double middle = place (kf::limit (0, frames - 1, start + grain / 2)) + chance ((std::uint64_t) k) * kf::limit (0.0, 1.0, random) * grain;
        const double first = std::round (middle - grain / 2 * pitch);   // on a sample: untransposed, a grain is the file's own
        for (int i = 0; i < grain; ++i)
        {
            float both[2];
            reader.read (from, 2, srcFrames, first + i * pitch, pitch, both);
            for (int c = 0; c < 2; ++c)
            {
                const float v = window[(size_t) i] * both[c];
                wanted[(size_t) k] += (double) v * v;
                if (start + i >= 0 && start + i < frames) out.addSample (c, start + i, v);
            }
        }
    }
    for (int k = 0; k < count; ++k)
        for (int i = 0, o = (k - 1) * hop; i < grain; ++i, ++o)
            if (o >= 0 && o < frames)
                for (int c = 0; c < 2; ++c) had[(size_t) k] += std::pow ((double) window[(size_t) i] * out.getSample (c, o), 2.0);
    // Over a few grains, and a tenth of a second at least, so it's the level that's followed and not the wave.
    const int about = kf::largest (4, (int) (0.05 * rate / hop));
    std::vector<double> sumWanted ((size_t) count + 1), sumHad ((size_t) count + 1), gain ((size_t) count);
    for (int k = 0; k < count; ++k)
    {
        sumWanted[(size_t) k + 1] = sumWanted[(size_t) k] + wanted[(size_t) k];
        sumHad[(size_t) k + 1] = sumHad[(size_t) k] + had[(size_t) k];
    }
    for (int k = 0; k < count; ++k)
    {
        const auto a = (size_t) kf::largest (0, k - about), b = (size_t) kf::smallest (count, k + about + 1);
        const double w = sumWanted[b] - sumWanted[a], h = sumHad[b] - sumHad[a];
        gain[(size_t) k] = h > squares * 1.0e-12 ? kf::limit (0.5, 2.0, std::sqrt (w / h)) : 1.0;
    }
    for (int o = 0; o < frames; ++o)
    {
        const double at = (double) (o - grain / 2) / hop + 1.0;   // between the middles of two grains
        const int k = kf::limit (0, count - 2, (int) at);
        const auto g = (float) (gain[(size_t) k] + (gain[(size_t) k + 1] - gain[(size_t) k]) * kf::limit (0.0, 1.0, at - k));
        for (int c = 0; c < 2; ++c) out.setSample (c, o, out.getSample (c, o) * g);
    }
}

// Granular: 50 ms grains, each giving way to the next over half of it. Where a hit is, both play
// it at its own time, so it's one hit; between them, a grain starts a little (12 ms at most) from
// its place, where its wave goes on from the last one's: laid down just where they fell, a held note
// came out a semitone and more from its pitch, or 3 dB quieter (UAT 23 December).
void playGranular (const kf::audio::Buffer<float>& source, kf::audio::Buffer<float>& out, double rate, double pitch, const std::function<double (double)>& place)
{
    const int frames = out.getNumSamples(), srcFrames = source.getNumSamples();
    const int hop = kf::largest (32, (int) (0.025 * rate)), grain = hop * 2;
    const int reach = (int) (0.012 * rate), along = kf::largest (16, (int) (hop * pitch));   // how far a grain moves, and how much of it is compared
    std::vector<int> hits;
    for (const int found : audiotools::transients (source.getArrayOfReadPointers(), 2, srcFrames, rate)) hits.push_back (startOfHit (source, found, rate));

    // How alike the sound from `b` is to the sound from `a`, 1 at most; every `step`th sample looked at.
    const float* const from[] { source.getReadPointer (0), source.getReadPointer (1) };
    const auto alike = [&] (std::int64_t a, std::int64_t b, int step)
    {
        double xy = 0, xx = 1.0e-12, yy = 1.0e-12;
        const auto first = kf::largest<std::int64_t> (0, kf::largest (-a, -b)), last = kf::smallest<std::int64_t> (along, kf::smallest (srcFrames - a, srcFrames - b));
        for (int c = 0; c < 2; ++c)
            for (auto i = first; i < last; i += step)
            {
                const double x = from[c][a + i], y = from[c][b + i];
                xy += x * y; xx += x * x; yy += y * y;
            }
        return xy / std::sqrt (xx * yy);
    };

    kf::dsp::VarispeedReader reader;
    double last = 0;                      // where the grain before this one starts, in the file
    std::vector<float> before ((size_t) hop * 2), now ((size_t) hop * 2);   // the second half of that one, and the first of this
    size_t nextHit = 0;
    for (int start = -hop; start < frames; start += hop)
    {
        const double middle = place (start + hop), due = middle - hop * pitch;
        double begins = due;
        // The hit nearest its middle, of those it covers.
        while (nextHit < hits.size() && hits[nextHit] < due) ++nextHit;
        double anchored = -1, nearest = 1.0e18;
        for (size_t k = nextHit; k < hits.size() && hits[k] < due + grain * pitch; ++k)
            if (const double off = std::abs (hits[k] - middle); off < nearest) { nearest = off; anchored = hits[k]; }
        const double goesOn = last + hop * pitch;
        const auto a = (std::int64_t) std::llround (goesOn);
        double match = 1.0;
        if (anchored >= 0)
        {
            // Where the hit is due in the song: near the middle, the song's as good as straight.
            const double speed = (place (start + grain) - place (start)) / grain;
            const double at = speed > 1.0e-6 ? start + hop + (anchored - middle) / speed : start + hop;
            begins = anchored - (at - start) * pitch;
            if (start > -hop) match = alike (a, (std::int64_t) std::llround (begins), 1);
        }
        else if (start > -hop)
        {
            const auto b = (std::int64_t) std::llround (due);
            int best = 0;
            double most = -2;
            for (int off = -reach; off <= reach; off += 2)
                if (const double is = alike (a, b + off, 3) - 0.05 * std::abs (off) / reach; is > most) { most = is; best = off; }
            most = -2;
            for (int off = best - 2, to = best + 2; off <= to; ++off)
                if (const double is = alike (a, b + off, 1); is > most) { most = is; best = off; }
            // Between two samples, where a curve through the three beside it is highest.
            const double l = alike (a, b + best - 1, 1), r = alike (a, b + best + 1, 1), curve = l - 2.0 * most + r;
            const double part = curve < -1.0e-15 ? kf::limit (-1.0, 1.0, 0.5 * (l - r) / curve) : 0.0;
            begins = (double) (b + best) + part + (goesOn - (double) a);
            match = most;
        }
        match = kf::limit (0.0, 1.0, match);
        for (int i = 0; i < hop; ++i)
        {
            float both[2];
            reader.read (from, 2, srcFrames, begins + i * pitch, pitch, both);
            for (int c = 0; c < 2; ++c) now[(size_t) (i * 2 + c)] = both[c];
        }
        for (int i = 0; i < hop; ++i)
        {
            const int o = start + i;
            if (o < 0 || o >= frames) continue;
            // Two alike add up to one; two that aren't add up quieter, so they're brought up by as much.
            const double in = 0.5 - 0.5 * std::cos (kf::pi<double> * i / hop), away = 1.0 - in;
            const double level = 1.0 / std::sqrt (in * in + away * away + 2.0 * match * in * away);
            for (int c = 0; c < 2; ++c) out.setSample (c, o, (float) (level * (in * now[(size_t) (i * 2 + c)] + away * before[(size_t) (i * 2 + c)])));
        }
        for (int i = 0; i < hop; ++i)
        {
            float both[2];
            reader.read (from, 2, srcFrames, begins + (hop + i) * pitch, pitch, both);
            for (int c = 0; c < 2; ++c) before[(size_t) (i * 2 + c)] = both[c];
        }
        last = begins;
    }
}

// Spectral and Voice. Transposed, the sound's stretched by that much too and then read back at that
// speed: moved by the stretcher itself, a held note came out up to a quarter of a semitone off (0221).
struct Stretching
{
    static constexpr double chunkSeconds = 0.03;   // stretched by its own ratio, so tempo ramps and warp markers are followed as they go
    static int chunkFor (double rate) { return kf::largest (256, (int) (rate * chunkSeconds)); }

    // `out` filled from its start, read past its end as far as it looks ahead; `place`: where in the file each frame of it is.
    static void stretch (const kf::audio::Buffer<float>& source, kf::audio::Buffer<float>& out, double rate, double semitones, bool voice, const std::function<double (double)>& place)
    {
        const int frames = out.getNumSamples(), srcFrames = source.getNumSamples(), chunk = chunkFor (rate);
        // Its chance (used past double length) from a number of its own, so what's exported is what
        // was heard; until 0219 it came from the clock, and no two renders were the same.
        signalsmith::stretch::SignalsmithStretch<float> s (1L);
        s.presetDefault (2, (float) rate);
        // Voice (0219): the formants, a mouth's own shape, moved the other way here, so they end where they were.
        const bool mouth = voice && std::abs (semitones) > 1.0e-9;
        if (mouth) s.setFormantSemitones ((float) -semitones, false);
        std::vector<std::vector<float>> in (2), made (2, std::vector<float> ((size_t) chunk));
        const int latencyIn = s.inputLatency(), latencyOut = s.outputLatency();
        auto sourceAt = [&] (int c, int p) { return p >= 0 && p < srcFrames ? source.getSample (c, p) : 0.0f; };
        // The note it's singing, which tells the voice's harmonics from its mouth's shape. Left to guess,
        // the stretcher took none at all for one in tune with its own formants, and lost the voice.
        double note = 150.0;
        std::vector<float> heard (4096);
        const auto listen = [&] (int at)
        {
            if (! mouth) return;
            for (int i = 0; i < (int) heard.size(); ++i) heard[(size_t) i] = 0.5f * (sourceAt (0, at - 2048 + i) + sourceAt (1, at - 2048 + i));
            if (const double hz = audiotools::pitchOf (heard.data(), (int) heard.size(), rate); hz > 50.0 && hz < 1200.0) note = hz;
            s.setFormantBase ((float) (note / rate));
        };
        // Signalsmith's way to start a sound ("Seeking and starting" in its README): its
        // processing time is inputLatency samples before the first input it's given, so it's
        // given the clip's first inputLatency samples, and from then on its input runs that far
        // ahead of where it's playing. (Until 21 December the samples before the clip were
        // given: every sound came inputLatency samples late, 60 ms at 48 kHz, stretched.)
        double readPos = place (0);   // where it's playing, in the source
        listen ((int) readPos + latencyIn / 2);
        for (int c = 0; c < 2; ++c)
        {
            in[(size_t) c].resize ((size_t) latencyIn);
            for (int i = 0; i < latencyIn; ++i) in[(size_t) c][(size_t) i] = sourceAt (c, (int) readPos + i);
        }
        const double speed = (place (chunk) - readPos) / (double) chunk;
        s.seek (in, latencyIn, speed > 0 ? speed : 1.0);
        int written = -latencyOut;
        for (int o = 0; written < frames; o += chunk, written += chunk)
        {
            const double next = place (o + chunk);
            const int inCount = kf::largest (1, (int) std::llround (next - readPos));
            for (int c = 0; c < 2; ++c)
            {
                in[(size_t) c].resize ((size_t) inCount);
                for (int i = 0; i < inCount; ++i) in[(size_t) c][(size_t) i] = sourceAt (c, (int) readPos + latencyIn + i);
            }
            readPos += inCount;
            listen ((int) readPos + latencyIn / 2);
            s.process (in, inCount, made, chunk);
            for (int i = 0; i < chunk; ++i)
                if (const int dest = written + i; dest >= 0 && dest < frames)
                    for (int c = 0; c < 2; ++c) out.setSample (c, dest, made[(size_t) c][(size_t) i]);
        }
    }

    // Each moment as loud as the file is there, over a twentieth of a second: keeping the
    // mouth's shape changes how loud the harmonics add up to.
    static void asLoud (const kf::audio::Buffer<float>& source, kf::audio::Buffer<float>& out, double rate, const std::function<double (double)>& place)
    {
        const int frames = out.getNumSamples(), hop = kf::largest (16, (int) (rate / 100.0)), count = frames / hop + 2;
        const auto powers = [] (const kf::audio::Buffer<float>& b)
        {
            std::vector<double> sum ((size_t) b.getNumSamples() + 1);
            for (int i = 0; i < b.getNumSamples(); ++i)
                sum[(size_t) i + 1] = sum[(size_t) i] + (double) b.getSample (0, i) * b.getSample (0, i) + (double) b.getSample (1, i) * b.getSample (1, i);
            return sum;
        };
        const auto in = powers (source), had = powers (out);
        const auto mean = [reach = (int) (rate / 20.0)] (const std::vector<double>& sum, double at)
        {
            const auto n = (std::int64_t) sum.size() - 1, m = (std::int64_t) std::llround (at);
            const auto a = kf::limit<std::int64_t> (0, n, m - reach), b = kf::limit<std::int64_t> (0, n, m + reach);
            return b > a ? (sum[(size_t) b] - sum[(size_t) a]) / (double) (b - a) : 0.0;
        };
        std::vector<double> gain ((size_t) count);
        for (int k = 0; k < count; ++k)
        {
            const double w = mean (in, place (k * hop)), h = mean (had, k * hop);
            gain[(size_t) k] = h > 1.0e-12 ? kf::limit (0.5, 3.0, std::sqrt (w / h)) : 1.0;
        }
        for (int o = 0; o < frames; ++o)
        {
            const auto k = (size_t) (o / hop);
            const auto g = (float) (gain[k] + (gain[k + 1] - gain[k]) * (double) (o % hop) / hop);
            for (int c = 0; c < 2; ++c) out.setSample (c, o, out.getSample (c, o) * g);
        }
    }

    static void play (const kf::audio::Buffer<float>& source, kf::audio::Buffer<float>& out, double rate, double semitones, bool voice, const std::function<double (double)>& place)
    {
        if (std::abs (semitones) < 1.0e-9) { stretch (source, out, rate, 0, voice, place); return; }
        const double pitch = std::pow (2.0, semitones / 12.0);
        const int frames = out.getNumSamples();
        kf::audio::Buffer<float> longer (2, (int) std::ceil (frames * pitch) + 256);
        stretch (source, longer, rate, semitones, voice, [&] (double at) { return place (at / pitch); });
        kf::dsp::VarispeedReader reader;
        const float* const from[] { longer.getReadPointer (0), longer.getReadPointer (1) };
        for (int o = 0; o < frames; ++o)
        {
            float both[2];
            reader.read (from, 2, longer.getNumSamples(), o * pitch, pitch, both);
            for (int c = 0; c < 2; ++c) out.setSample (c, o, both[c]);
        }
        if (voice) asLoud (source, out, rate, place);
    }
};

// How much past a clip's end each way of warping looks, in seconds: that much more is made and
// cut off, so where the clip ends doesn't change what comes before (a clip cut in two is as it was).
double looksPast (const AudioData& a)
{
    switch (a.warp)
    {
        case WarpMode::Off: case WarpMode::Repitch: return 0.0;
        case WarpMode::Granular: return 0.06;
        case WarpMode::Beats: return 0.1;
        case WarpMode::Texture: { const double grain = kf::limit (5.0, 2000.0, a.grainMs) * 0.001; return 0.1 + grain * 5.0; }
        case WarpMode::Voice: case WarpMode::Spectral: return 0.2;
    }
    return 0.0;
}
} // namespace

std::shared_ptr<CachedAudio> AudioCache::render (const CachedAudio& src, const Clip& clip, const TempoMap& tempo, double rate)
{
    auto out = std::make_shared<CachedAudio>();
    out->sampleRate = rate;
    const auto& a = clip.audio;
    const Tick contentStart = clip.start - clip.offset;
    const Tick contentLength = clip.loopLength > 0 ? clip.loopLength : clip.offset + clip.length;
    const double t0 = tempo.secondsAt (contentStart);
    const double seconds = tempo.secondsAt (contentStart + contentLength) - t0;
    const int frames = kf::largest (1, (int) std::ceil (seconds * rate));
    const int made = frames + (int) std::ceil (looksPast (a) * rate);
    out->buffer.setSize (2, made);
    out->buffer.clear();
    const auto keepWhatsAsked = [&] { if (made > frames) out->buffer.setSize (2, frames, true, false, true); };

    kf::audio::Buffer<float> source (src.buffer);
    if (a.reversed) source.reverse (0, source.getNumSamples());
    const int srcFrames = source.getNumSamples();

    // Where in the file each output frame reads from, in the file's frames.
    auto sourceFrameAt = [&] (double frame) -> double
    {
        const double ticks = tempo.ticksAt (t0 + frame / rate) - (double) contentStart;
        const double s = audiotools::sourceSecondsBetween (a, ticks);
        return (s < 0 ? a.sourceStart + frame / rate : s) * rate;
    };

    // At its own tempo the clip plays unstretched in every warp mode (the audio
    // engine's document): the file's own samples, copied, never through a
    // stretcher, so a clip whose tempo is the song's is neutral, and is again
    // whenever the tempo comes back to it.
    if (std::abs (a.transpose) < 1e-9)
        if (const auto start = unstretchedStart (clip, tempo, rate))
        {
            const auto first = (long long) std::llround (*start * rate);
            for (int c = 0; c < 2; ++c)
            {
                const auto* s = source.getReadPointer (c);
                auto* o = out->buffer.getWritePointer (c);
                for (int i = 0; i < frames; ++i)
                {
                    const long long p = first + i;
                    if (p >= 0 && p < srcFrames) o[i] = s[p];
                }
            }
            keepWhatsAsked();
            return out;
        }

    switch (a.warp)
    {
        case WarpMode::Off:
        case WarpMode::Repitch:
        {
            kf::dsp::VarispeedReader reader;
            const float* const from[] { source.getReadPointer (0), source.getReadPointer (1) };
            auto* const l = out->buffer.getWritePointer (0);
            auto* const right = out->buffer.getWritePointer (1);
            const auto placeAt = [&] (int i) { return a.warp == WarpMode::Off ? a.sourceStart * rate + i : sourceFrameAt (i); };
            double pos = placeAt (0);
            for (int i = 0; i < frames; ++i)
            {
                const double next = placeAt (i + 1);
                float both[2];
                reader.read (from, 2, srcFrames, pos, next - pos, both);
                l[i] = both[0];
                right[i] = both[1];
                pos = next;
            }
            break;
        }
        case WarpMode::Granular:
            playGranular (source, out->buffer, rate, std::pow (2.0, a.transpose / 12.0), sourceFrameAt);
            break;
        case WarpMode::Beats:
            playBeats (source, out->buffer, rate, std::pow (2.0, a.transpose / 12.0), sourceFrameAt);
            break;
        case WarpMode::Texture:
            playTexture (source, out->buffer, rate, std::pow (2.0, a.transpose / 12.0), a.grainMs, a.grainRandom, sourceFrameAt);
            break;
        case WarpMode::Voice:
        case WarpMode::Spectral:
            Stretching::play (source, out->buffer, rate, a.transpose, a.warp == WarpMode::Voice, sourceFrameAt);
            break;
    }
    keepWhatsAsked();
    return out;
}

namespace
{
kf::File fileOfClip (const AudioData& a, const kf::File& folder)
{
    const auto& name = a.renderedFile.empty() ? a.file : a.renderedFile;
    return kf::File::isAbsolutePath (name) ? kf::File (name) : folder.getChildFile (name);
}
bool isWarped (const AudioData& a) { return a.warp != WarpMode::Off || a.reversed || std::abs (a.transpose) > 1e-6; }
} // namespace

kf::String AudioCache::keyFor (const Clip& clip, const TempoMap& tempo, const kf::File& f) const
{
    const auto& a = clip.audio;
    if (! isWarped (a)) return "file:" + f.getFullPathName() + "@" + kf::String (rate);
    // Everything the render depends on.
    kf::String k;
    k << "warp:" << f.getFullPathName() << "@" << rate << ":" << (int) a.warp << ":" << a.sourceStart << ":"
      << a.sourceBpm << ":" << a.transpose << ":" << (int) a.reversed << ":" << clip.start << ":" << clip.offset
      << ":" << clip.length << ":" << clip.loopLength;
    if (a.warp == WarpMode::Texture) k << ":" << a.grainMs << ":" << a.grainRandom;
    for (auto& m : a.markers) k << ":" << m.sourceSeconds << "/" << m.tick;
    for (auto& tp : tempo.tempos()) k << "|" << tp.tick << "/" << tp.bpm << "/" << (int) tp.rampToNext;
    return k;
}

AudioCache::Is AudioCache::stateOf (const Clip& clip, const TempoMap& tempo, const kf::File& folder) const
{
    const auto key = keyFor (clip, tempo, fileOfClip (clip.audio, folder));
    const kf::ScopedLock sl (lock);
    return ready.count (key) ? Is::ready : working.count (key) ? Is::loading : failed.count (key) ? Is::failed : Is::unasked;
}

std::shared_ptr<const CachedAudio> AudioCache::forClip (const Clip& clip, const TempoMap& tempo, const kf::File& folder)
{
    const kf::File f = fileOfClip (clip.audio, folder);
    const bool warped = isWarped (clip.audio);
    const auto key = keyFor (clip, tempo, f);
    {
        const kf::ScopedLock sl (lock);
        asked.insert (key);
        asked.insert ("file:" + f.getFullPathName() + "@" + kf::String (rate));   // what it's made from, drawn in the arrangement
        if (auto it = ready.find (key); it != ready.end()) return it->second;
        if (working[key]) return nullptr;
        working[key] = true;
        failed.erase (key);
    }
    const auto r = rate;
    pool.addJob ([this, key, f, clip, tempo, warped, r]
    {
        auto plain = file (f);
        std::shared_ptr<const CachedAudio> result = plain;
        if (plain && warped) result = render (*plain, clip, tempo, r);
        {
            const kf::ScopedLock sl (lock);
            if (result) ready[key] = result;
            else failed.insert (key);
            working.erase (key);
        }
        triggerAsyncUpdate();
    });
    return nullptr;
}

void AudioCache::handleAsyncUpdate()
{
    if (onReady) onReady();
}

} // namespace kal
