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
};
} // namespace kf::audio
