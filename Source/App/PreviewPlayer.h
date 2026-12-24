/*
    PreviewPlayer - hearing a sample or a MIDI file from the browser before
    using it (decision 0094).

    The sound is made first, off the audio thread: a sample read and, with
    Sync on and its tempo known, stretched to the song's tempo (Signalsmith
    Stretch, as a warped clip is); a MIDI file played through Kalibre Synth,
    at the song's tempo with Sync on, otherwise at its own. The finished
    sound reaches the audio thread through a Swap, so the audio thread only
    copies. While the song plays, a synced preview starts on the next beat as
    it's heard, found on the audio thread as it starts (0228). Stopped, or
    changed for another, it fades out over 5 ms.

    It's its own audio callback beside the engine's, so it's heard whatever
    the song is doing, and never recorded or exported.
*/

#pragma once

#include "AudioBuffer.h"
#include "AudioDevice.h"
#include "Threads.h"
#include "Library.h"
#include "Swap.h"
#include "TempoMap.h"


namespace kal
{

class Engine;

class PreviewPlayer : public kf::audio::DeviceCallback
{
public:
    explicit PreviewPlayer (Engine&);
    ~PreviewPlayer() override;

    // Message thread.
    void play (const library::Item&, bool sync, double songBpm);
    // The sound playing made again (Sync switched while it plays, 0122): carrying on
    // from the same place in it, at once, not from its start or the next beat.
    void remake (const library::Item&, bool sync, double songBpm);
    void stop();
    bool isPlaying() const { return length.load() > 0 && position.load() < length.load(); }
    double progress() const;                  // 0-1 through what's playing, -1 when nothing is
    kf::String playingPath() const { return path; }
    int soundLength() const { return length.load(); }   // frames of what's playing (tests)

    // The sound a preview plays, at `rate` (tests, and the background job).
    static std::unique_ptr<kf::audio::Buffer<float>> render (const library::Item&, bool sync, double songBpm, double rate);
    static constexpr double longest = 60.0;   // seconds: a long file previews its start

    // Set by the window, before anything's played: how long until the next beat's heard, from the
    // block being played; 0 when the song isn't. Asked on the audio thread, as a synced sound starts.
    std::function<double()> nextBeat;

    void audioDeviceIOCallback (const float* const*, int, float* const*, int, int) override;
    void audioDeviceAboutToStart (kf::audio::Device*) override;
    void audioDeviceStopped() override {}

private:
    struct Sound
    {
        kf::audio::Buffer<float> buffer;
        bool onBeat = false;   // it waits for the next beat
        int id = 0;
        int startAt = -1;   // remade: where in it to carry on from
    };
    Engine& engine;
    Swap<Sound> swap;
    kf::ThreadPool pool { 1 };
    std::atomic<int> requested { 0 };
    int playingId = -1;                        // audio thread
    int pos = 0;                               // audio thread
    // What was playing fades out, and what's taken up in its middle fades in (audio thread).
    static constexpr int mostFade = 960;       // samples: 5 ms at 192 kHz
    std::array<std::array<float, mostFade>, 2> next {}, leaving {};   // what the sound goes on to; what's going, faded
    int nextCount = 0, leavingAt = 0, leavingCount = 0, comingIn = 0;
    std::atomic<int> position { 0 }, length { 0 };
    std::atomic<double> deviceRate { 48000 };
    kf::String path;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

} // namespace kal
