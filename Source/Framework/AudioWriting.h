/*
    kf::audio::ThreadedWriter - a writer fed from the audio thread (decision
    0195, layer 6): what JUCE's AudioFormatWriter::ThreadedWriter does for
    recordings. The audio thread copies its samples into a ring of its own
    and goes on, never waiting, locking or allocating; a thread of the
    writer's own writes them to the file a quarter of the ring at a time, as
    JUCE's does. When the ring is full, write() says so (false) and the
    samples aren't kept, as with JUCE's. Destroyed, it writes what's left
    and the file is finished. The manual: docs/framework/audio-files.md.
*/
#pragma once

#include "AudioFormats.h"
#include "Threads.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace kf::audio
{
class ThreadedWriter final : private Thread
{
public:
    // The ring holds numSamplesBuffered frames (one fewer can wait at once,
    // as JUCE's AbstractFifo). Starts its thread.
    ThreadedWriter (std::unique_ptr<Writer>, int numSamplesBuffered);
    ~ThreadedWriter() override;

    // From the audio thread: as many channels as the file has.
    bool write (const float* const* data, int numSamples) noexcept;

    // From the audio thread, for a take: as write(), but what the ring has no room for
    // is made up as silence of the same length, so what follows stays where it belongs.
    void record (const float* const* data, int numSamples) noexcept;

    // What couldn't be written: frames there was no room for, and whether the file itself
    // wouldn't take any more (the disk full, or gone). From any thread.
    long long lost() const noexcept { return lostFrames.load(); }
    bool failed() const noexcept { return broken.load(); }

    // Once the audio thread has let go: writes what's left and finishes the file.
    // False if any of it wouldn't go. Called when destroyed too.
    bool finish();

    // Frames written to the file so far (for tests).
    long long written() const noexcept { return writtenSoFar.load(); }

private:
    void run() override;
    int writePending();   // 0 if it wrote something, as JUCE's useTimeSlice

    std::unique_ptr<Writer> writer;
    std::vector<std::vector<float>> ring;
    const int size;
    std::atomic<int> readAt { 0 }, writeAt { 0 };
    std::atomic<bool> running { true };
    std::atomic<long long> writtenSoFar { 0 };
    std::atomic<long long> lostFrames { 0 };
    std::atomic<bool> broken { false };

    // Silence to write in place of what there was no room for: before the frame that is
    // the `at`th put in the ring. The audio thread adds, the writer's thread takes.
    struct Gap { long long at = 0, length = 0; };
    std::array<Gap, 256> gaps;
    std::atomic<unsigned> gapsAdded { 0 }, gapsTaken { 0 };
    std::atomic<long long> owed { 0 };   // lost, and not in a gap yet
    long long put = 0, taken = 0;        // frames through the ring: each its own thread's
    bool roomFor (int numSamples) const noexcept;
    void toFile (const float* const* channels, int numSamples);
    void silence (long long frames);
};
} // namespace kf::audio
