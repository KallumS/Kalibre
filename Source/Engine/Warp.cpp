#include "Locks.h"
#include "Resampler.h"
#include "Maths.h"
#include "Warp.h"
#include "AudioFiles.h"

#include "AudioTools.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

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
        case WarpMode::Spectral:
        {
            signalsmith::stretch::SignalsmithStretch<float> stretch;
            stretch.presetDefault (2, (float) rate);
            stretch.setTransposeSemitones ((float) a.transpose);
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
