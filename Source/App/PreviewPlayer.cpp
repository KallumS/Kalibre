#include "Maths.h"
#include "Resampler.h"
#include "MidiFile.h"
#include "AudioBuffer.h"
#include "DeviceInstance.h"
#include "MidiMessage.h"
#include "PreviewPlayer.h"
#include "AudioFiles.h"
#include "OwnTypes.h"

#include "BuiltinInstruments.h"
#include "Engine.h"
#include "Warp.h"

namespace kal
{

PreviewPlayer::PreviewPlayer (Engine& e) : engine (e)
{
    engine.devices().addAudioCallback (this);
}

PreviewPlayer::~PreviewPlayer()
{
    *alive = false;
    engine.devices().removeAudioCallback (this);
    pool.removeAllJobs (true, 4000);
}

double PreviewPlayer::progress() const
{
    const int n = length.load();
    return n > 0 && position.load() < n ? kf::limit (0.0, 1.0, (double) position.load() / n) : -1.0;
}

std::unique_ptr<kf::audio::Buffer<float>> PreviewPlayer::render (const library::Item& item, bool sync, double songBpm, double rate)
{
    auto out = std::make_unique<kf::audio::Buffer<float>>();
    const kf::File file (item.path);
    if (item.kind == library::Kind::Midi)
    {
        kf::FileInputStream in (file);
        kf::midi::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in)) return nullptr;
        const double tpq = mf.getTimeFormat() > 0 ? mf.getTimeFormat() : 960.0;
        // At the song's tempo with Sync on; otherwise at the file's own (or 120).
        const double bpm = sync && songBpm > 0 ? songBpm : item.bpm > 0 ? item.bpm : 120.0;
        const double perTick = 60.0 / bpm / tpq * rate;   // frames
        kf::midi::Sequence all;
        for (int t = 0; t < mf.getNumTracks(); ++t) all.addSequence (*mf.getTrack (t), 0);
        all.sort();
        double lastFrame = 0;
        for (auto* ev : all) if (ev->message.isNoteOnOrOff()) lastFrame = kf::largest (lastFrame, ev->message.getTimeStamp() * perTick);
        const int frames = (int) kf::smallest (longest * rate, lastFrame + rate);   // a second to ring out
        if (frames <= 0) return nullptr;
        DeviceInstance synth (std::make_unique<KalibreSynth>());   // as the engine holds it
        const int block = 512;
        synth.setPlayConfigDetails (0, 2, rate, block);
        synth.prepareToPlay (rate, block);
        out->setSize (2, frames);
        out->clear();
        kf::audio::Buffer<float> chunk (2, block);
        int next = 0;
        for (int done = 0; done < frames; done += block)
        {
            const int n = kf::smallest (block, frames - done);
            kf::midi::Buffer midi;
            for (; next < all.getNumEvents(); ++next)
            {
                const auto& m = all.getEventPointer (next)->message;
                const int frame = (int) std::llround (m.getTimeStamp() * perTick);
                if (frame >= done + n) break;
                if (m.isNoteOnOrOff() || m.isController() || m.isPitchWheel())
                    midi.addEvent (m.getRawData(), m.getRawDataSize(), kf::limit (0, n - 1, frame - done));
            }
            if (done + n >= frames) midi.addEvent (kf::midi::Message::allNotesOff (1), 0);
            kf::audio::Buffer<float> view (chunk.getArrayOfWritePointers(), 2, n);
            view.clear();
            synth.processBlock (view, midi);
            for (int c = 0; c < 2; ++c) out->copyFrom (c, done, view, c, 0, n);
        }
        return out;
    }

    auto r = audiofile::open (file);
    if (! r || r->sampleRate <= 0) return nullptr;
    const int fileFrames = (int) kf::smallest<std::int64_t> (r->lengthInSamples, (std::int64_t) (longest * r->sampleRate));
    if (fileFrames <= 0) return nullptr;
    kf::audio::Buffer<float> raw (2, fileFrames);
    audiofile::read (*r, raw, 0, fileFrames, 0, true, r->numChannels > 1);
    if (r->numChannels == 1) raw.copyFrom (1, 0, raw, 0, 0, fileFrames);

    // To the device's rate.
    CachedAudio source;
    source.sampleRate = rate;
    const kf::dsp::Resampler convert (r->sampleRate, rate);
    const int frames = kf::largest (1, (int) convert.outputFor (fileFrames));
    source.buffer.setSize (2, frames);
    for (int c = 0; c < 2; ++c) convert.process (raw.getReadPointer (c), fileFrames, source.buffer.getWritePointer (c), frames);

    // Stretched to the song's tempo, as a warped clip is, when Sync is on and its tempo is known.
    const double seconds = frames / rate;
    if (sync && item.tempoTrusted() && songBpm > 0 && std::abs (songBpm / item.bpm - 1.0) > 0.002)
    {
        TempoMap tempo;
        tempo.setTempoAt (0, songBpm);
        Clip clip;
        clip.kind = Clip::Kind::Audio;
        clip.start = 0;
        clip.length = kf::largest<Tick> (1, (Tick) std::llround (seconds * item.bpm / 60.0 * PPQ));
        clip.audio.file = item.path;
        clip.audio.sourceLength = seconds;
        clip.audio.fileSampleRate = rate;
        clip.audio.sourceBpm = item.bpm;
        clip.audio.warp = WarpMode::Spectral;
        if (auto stretched = AudioCache::render (source, clip, tempo, rate))
        {
            *out = std::move (stretched->buffer);
            return out;
        }
    }
    *out = std::move (source.buffer);
    return out;
}

void PreviewPlayer::play (const library::Item& item, bool sync, double songBpm)
{
    const int id = ++requested;
    path = kf::String (item.path);
    const double rate = deviceRate.load();
    auto alivePtr = alive;
    pool.removeAllJobs (false, 0);
    pool.addJob ([this, item, sync, songBpm, rate, id, alivePtr]
    {
        auto buffer = render (item, sync, songBpm, rate);
        kf::messages::post ([this, buffer = std::shared_ptr<kf::audio::Buffer<float>> (std::move (buffer)), id, sync, alivePtr]
        {
            if (! *alivePtr || id != requested.load()) return;   // gone, or another was asked for since
            auto s = std::make_unique<Sound>();
            s->id = id;
            if (buffer) s->buffer = std::move (*buffer);
            s->onBeat = sync;
            length = s->buffer.getNumSamples();
            position = 0;
            swap.post (std::move (s));
        });
    });
}

void PreviewPlayer::remake (const library::Item& item, bool sync, double songBpm)
{
    const int id = ++requested;
    const double rate = deviceRate.load();
    auto alivePtr = alive;
    pool.removeAllJobs (false, 0);
    pool.addJob ([this, item, sync, songBpm, rate, id, alivePtr]
    {
        auto buffer = render (item, sync, songBpm, rate);
        kf::messages::post ([this, buffer = std::shared_ptr<kf::audio::Buffer<float>> (std::move (buffer)), id, alivePtr]
        {
            if (! *alivePtr || id != requested.load()) return;
            // How far through it is now, while the new one was being made.
            const double through = progress();
            if (through < 0) return;   // it ended meanwhile: nothing to carry on
            auto s = std::make_unique<Sound>();
            s->id = id;
            if (buffer) s->buffer = std::move (*buffer);
            s->startAt = (int) std::llround (through * s->buffer.getNumSamples());
            length = s->buffer.getNumSamples();
            position = s->startAt;
            swap.post (std::move (s));
        });
    });
}

void PreviewPlayer::stop()
{
    const int id = ++requested;
    path = {};
    auto s = std::make_unique<Sound>();
    s->id = id;
    length = 0;
    position = 0;
    swap.post (std::move (s));
}

void PreviewPlayer::audioDeviceAboutToStart (kf::audio::Device* d)
{
    if (d) deviceRate = d->getCurrentSampleRate();
}

void PreviewPlayer::audioDeviceIOCallback (const float* const*, int, float* const* outs, int numOuts, int n)
{
    for (int c = 0; c < numOuts; ++c) if (outs[c]) kf::audio::vec::clear (outs[c], n);
    auto* s = swap.take();
    if (! s) return;
    const int total = s->buffer.getNumSamples();
    const float gain = 0.8f;
    const int fade = kf::limit (1, mostFade, (int) (deviceRate.load() * 0.005));
    if (s->id != playingId)
    {
        playingId = s->id;
        // What was playing goes on under it, faded out: cut in one sample, it clicked (0228).
        for (int k = 0; k < fade; ++k)
            for (size_t c = 0; c < 2; ++c)
                leaving[c][(size_t) k] = (leavingAt + k < leavingCount ? leaving[c][(size_t) (leavingAt + k)] : 0.0f)
                                       + (k < nextCount ? next[c][(size_t) k] * (1.0f - (float) (k + 1) / (float) fade) : 0.0f);
        leavingAt = 0;
        leavingCount = fade;
        nextCount = 0;
        comingIn = s->startAt > 0 ? fade : 0;
        pos = s->startAt >= 0 ? s->startAt : s->onBeat && nextBeat ? -(int) std::llround (nextBeat() * deviceRate.load()) : 0;
    }
    for (int i = 0; i < n && leavingAt < leavingCount; ++i, ++leavingAt)
        for (int c = 0; c < numOuts && c < 2; ++c)
            if (outs[c]) outs[c][i] = leaving[(size_t) c][(size_t) leavingAt];
    if (pos >= total) { nextCount = 0; return; }
    const auto in = [&] { return gain * (1.0f - (float) comingIn / (float) fade); };
    for (int i = 0; i < n; ++i, ++pos)
    {
        if (pos < 0 || pos >= total) continue;
        for (int c = 0; c < numOuts && c < 2; ++c)
            if (outs[c]) outs[c][i] += s->buffer.getSample (c, pos) * in();
        if (comingIn > 0) --comingIn;
    }
    // Kept, as the sound itself may be gone when the next block starts.
    nextCount = pos >= 0 ? kf::limit (0, fade, total - pos) : 0;
    for (int k = 0; k < nextCount; ++k)
        for (size_t c = 0; c < 2; ++c) next[c][(size_t) k] = s->buffer.getSample ((int) c, pos + k) * in();
    position = kf::largest (0, pos);
}

} // namespace kal
