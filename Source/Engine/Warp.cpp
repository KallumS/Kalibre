#include "Locks.h"
#include "Resampler.h"
#include "Maths.h"
#include "Warp.h"
#include "AudioFiles.h"

#include "AudioTools.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <cmath>
#include <cstdint>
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
void playBeats (const kf::audio::Buffer<float>& source, kf::audio::Buffer<float>& out, double rate, double pitch, const std::function<double (int)>& place)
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
void playTexture (const kf::audio::Buffer<float>& source, kf::audio::Buffer<float>& out, double rate, double pitch, double grainMs, double random, const std::function<double (int)>& place)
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
    out->buffer.setSize (2, frames);
    out->buffer.clear();

    kf::audio::Buffer<float> source (src.buffer);
    if (a.reversed) source.reverse (0, source.getNumSamples());
    const int srcFrames = source.getNumSamples();

    // Where in the file each output frame reads from, in the file's frames.
    auto sourceFrameAt = [&] (int frame) -> double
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
        {
            // 50 ms Hann grains every 25 ms: the windows sum to one.
            const int grain = kf::largest (64, (int) (0.05 * rate));
            const int hop = grain / 2;
            const double pitch = std::pow (2.0, a.transpose / 12.0);
            std::vector<float> window ((size_t) grain);
            for (int i = 0; i < grain; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (kf::twoPi<float> * (float) i / (float) grain);
            for (int start = -hop; start < frames; start += hop)
            {
                const int centre = kf::limit (0, frames - 1, start + grain / 2);
                const double from = sourceFrameAt (centre) - grain / 2 * pitch;
                for (int i = 0; i < grain; ++i)
                {
                    const int o = start + i;
                    if (o < 0 || o >= frames) continue;
                    const double pos = from + i * pitch;
                    const int p = (int) pos;
                    if (p < 0 || p + 1 >= srcFrames) continue;
                    const float f = (float) (pos - p);
                    for (int c = 0; c < 2; ++c)
                    {
                        const auto* s = source.getReadPointer (c);
                        out->buffer.addSample (c, o, window[(size_t) i] * (s[p] + (s[p + 1] - s[p]) * f));
                    }
                }
            }
            break;
        }
        case WarpMode::Beats:
            playBeats (source, out->buffer, rate, std::pow (2.0, a.transpose / 12.0), sourceFrameAt);
            break;
        case WarpMode::Texture:
            playTexture (source, out->buffer, rate, std::pow (2.0, a.transpose / 12.0), a.grainMs, a.grainRandom, sourceFrameAt);
            break;
        case WarpMode::Voice:
        case WarpMode::Spectral:
        {
            // Its chance (used past double length) from a number of its own, so what's exported is what
            // was heard; until 0219 it came from the clock, and no two renders were the same.
            signalsmith::stretch::SignalsmithStretch<float> stretch (1L);
            stretch.presetDefault (2, (float) rate);
            stretch.setTransposeSemitones ((float) a.transpose);
            // Voice (0219): the formants, a mouth's own shape, stay where they are as the note moves.
            if (a.warp == WarpMode::Voice) stretch.setFormantFactor (1.0f, true);
            // Chunks of a sixteenth note, each stretched by its own ratio, so
            // tempo ramps and warp markers are followed as they go.
            const int chunk = kf::largest (256, (int) (rate * 0.03));
            std::vector<std::vector<float>> in (2), outBuf (2, std::vector<float> ((size_t) chunk));
            const int latencyIn = stretch.inputLatency(), latencyOut = stretch.outputLatency();
            // Signalsmith's way to start a sound ("Seeking and starting" in its README): its
            // processing time is inputLatency samples before the first input it's given, so it's
            // given the clip's first inputLatency samples, and from then on its input runs that far
            // ahead of where it's playing. (Until 21 December the samples before the clip were
            // given: every sound came inputLatency samples late, 60 ms at 48 kHz, stretched.)
            double readPos = sourceFrameAt (0);   // where it's playing, in the source
            auto sourceAt = [&] (int c, int p) { return p >= 0 && p < srcFrames ? source.getSample (c, p) : 0.0f; };
            {
                std::vector<std::vector<float>> pre (2, std::vector<float> ((size_t) latencyIn, 0.0f));
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < latencyIn; ++i) pre[(size_t) c][(size_t) i] = sourceAt (c, (int) readPos + i);
                const double rate = (sourceFrameAt (kf::smallest (frames - 1, chunk)) - readPos) / (double) chunk;
                stretch.seek (pre, latencyIn, rate > 0 ? rate : 1.0);
            }
            int written = -latencyOut;
            for (int o = 0; o < frames + latencyOut; o += chunk)
            {
                const double next = sourceFrameAt (kf::smallest (frames - 1, o + chunk));
                const int inCount = kf::largest (1, (int) std::llround (next - readPos));
                for (int c = 0; c < 2; ++c)
                {
                    in[(size_t) c].resize ((size_t) inCount);
                    for (int i = 0; i < inCount; ++i) in[(size_t) c][(size_t) i] = sourceAt (c, (int) readPos + latencyIn + i);
                }
                readPos += inCount;
                stretch.process (in, inCount, outBuf, chunk);
                for (int i = 0; i < chunk; ++i)
                {
                    const int dest = written + i;
                    if (dest < 0 || dest >= frames) continue;
                    for (int c = 0; c < 2; ++c) out->buffer.setSample (c, dest, outBuf[(size_t) c][(size_t) i]);
                }
                written += chunk;
            }
            break;
        }
    }
    return out;
}

std::shared_ptr<const CachedAudio> AudioCache::forClip (const Clip& clip, const TempoMap& tempo, const kf::File& folder)
{
    const auto& a = clip.audio;
    kf::File f = kf::File::isAbsolutePath (a.renderedFile.empty() ? a.file : a.renderedFile)
                 ? kf::File (a.renderedFile.empty() ? a.file : a.renderedFile)
                 : folder.getChildFile (a.renderedFile.empty() ? a.file : a.renderedFile);
    const bool warped = a.warp != WarpMode::Off || a.reversed || std::abs (a.transpose) > 1e-6;

    kf::String key = "file:" + f.getFullPathName() + "@" + kf::String (rate);
    if (warped)
    {
        // Everything the render depends on.
        kf::String k;
        k << "warp:" << f.getFullPathName() << "@" << rate << ":" << (int) a.warp << ":" << a.sourceStart << ":"
          << a.sourceBpm << ":" << a.transpose << ":" << (int) a.reversed << ":" << clip.start << ":" << clip.offset
          << ":" << clip.length << ":" << clip.loopLength;
        if (a.warp == WarpMode::Texture) k << ":" << a.grainMs << ":" << a.grainRandom;
        for (auto& m : a.markers) k << ":" << m.sourceSeconds << "/" << m.tick;
        for (auto& tp : tempo.tempos()) k << "|" << tp.tick << "/" << tp.bpm << "/" << (int) tp.rampToNext;
        key = k;
    }
    {
        const kf::ScopedLock sl (lock);
        asked.insert (key);
        asked.insert ("file:" + f.getFullPathName() + "@" + kf::String (rate));   // what it's made from, drawn in the arrangement
        if (auto it = ready.find (key); it != ready.end()) return it->second;
        if (working[key]) return nullptr;
        working[key] = true;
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
