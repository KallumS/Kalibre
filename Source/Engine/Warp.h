/*
    Warp - audio files in memory, and audio warped to the project's tempo
    (decision 0022).

    An audio clip is read whole into memory at the project's sample rate the
    first time it is needed, on a background thread (the clip is silent until
    it is ready). A warped clip is rendered the same way into its own buffer,
    laid out in the project's seconds, so the audio thread only ever copies.

    How a moment in the file maps to the timeline:
      - With warp markers (two or more), straight lines between them.
      - Otherwise from the file's own tempo (sourceBpm), so a 120 BPM loop
        stays in time when the project is at 96 or speeding up.
      - With neither, it plays at its own speed.

    The ways to stretch:
      - Repitch: read faster or slower, like tape. Pitch follows tempo.
      - Granular: overlapping 50 ms grains, each read from where the
        timeline says; good for drums and textures, keeps transients sharp.
      - Spectral: Signalsmith Stretch, a phase vocoder; best for tonal
        material and mixes, and for transposing without changing length.
      - Voice (0219): Spectral, with the formants left where they are when
        it's transposed, so a singer is still that singer.
      - Beats (0219): cut at its hits, each moved to its time and none
        stretched. Slower, a hit's end fades into the gap before the next.
      - Texture (0219): grains of a chosen length, scattered by a chosen
        amount of chance, the same chance every time.
*/

#pragma once

#include "AudioBuffer.h"
#include "Messages.h"
#include "Threads.h"
#include "Locks.h"
#include "Model.h"
#include "Files.h"


#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace kal
{

struct AudioData;

struct CachedAudio
{
    kf::audio::Buffer<float> buffer;   // stereo, at the project's rate
    double sampleRate = 48000;
};

class AudioCache : private kf::AsyncUpdater
{
public:
    AudioCache();
    ~AudioCache() override;

    void setSampleRate (double);

    // The audio for a clip as the engine plays it: warped if it is warped.
    // Nothing until it is ready; `onReady` is called (message thread) when
    // anything finishes, so the engine can pick it up.
    std::shared_ptr<const CachedAudio> forClip (const Clip&, const TempoMap&, const kf::File& projectFolder);

    // Whether it's there, on its way, or couldn't be had (gone, or not a sound), asking for nothing:
    // so an export can wait for the one and not the other (0246). `forClip` tries a failed one again.
    enum class Is { unasked, loading, ready, failed };
    Is stateOf (const Clip&, const TempoMap&, const kf::File& projectFolder) const;

    // The file as it is, at the project's rate (for drawing and for offline effects).
    std::shared_ptr<const CachedAudio> file (const kf::File&);

    std::function<void()> onReady;
    void clear();
    // Letting go (decision 0103): the files and warped audio nothing has asked for
    // since the last time, forgotten. The engine calls it after each sync, so audio
    // only the other song version plays (or an old warp of a clip) doesn't stay in memory.
    void forgetUnused();
    size_t bytesHeld() const;   // what's in memory, in bytes (tests)

    // Reading audio info without loading it.
    static bool describe (const kf::File&, double& seconds, double& sampleRate, int& channels);

    // Exposed for tests: render a warp synchronously.
    static std::shared_ptr<CachedAudio> render (const CachedAudio& source, const Clip&, const TempoMap&, double rate);
    static double sourceSecondsAt (const AudioData&, Tick contentTick);
    // Where in the file the clip's content starts, if it plays the file at its own
    // speed throughout (its tempo the song's): then it is copied, never stretched.
    static std::optional<double> unstretchedStart (const Clip&, const TempoMap&, double rate);

private:
    double rate = 48000;
    kf::ThreadPool pool { 2 };
    mutable kf::CriticalSection lock;
    std::map<kf::String, std::shared_ptr<const CachedAudio>> ready;
    std::map<kf::String, bool> working;
    std::set<kf::String> failed;   // tried, and nothing came of it
    kf::String keyFor (const Clip&, const TempoMap&, const kf::File& file) const;
    std::set<kf::String> asked;   // since the last forgetUnused

    std::shared_ptr<const CachedAudio> load (const kf::File&);
    void handleAsyncUpdate() override;
};

} // namespace kal
