#include "AudioWriting.h"

#include <algorithm>
#include <cstring>

namespace kf::audio
{
ThreadedWriter::ThreadedWriter (std::unique_ptr<Writer> w, int numSamplesBuffered)
    : Thread ("Kalibre writing"), writer (std::move (w)), size (std::max (2, numSamplesBuffered))
{
    ring.assign ((size_t) (writer != nullptr ? writer->getNumChannels() : 0), std::vector<float> ((size_t) size));
    startThread (Priority::normal);
}

ThreadedWriter::~ThreadedWriter() { finish(); }

bool ThreadedWriter::finish()
{
    if (writer != nullptr)
    {
        running = false;
        stopThread (-1);
        while (writePending() == 0) {}
        silence (owed.exchange (0));
        if (! writer->finish()) broken = true;
        writer.reset();
    }
    return ! broken.load();
}

bool ThreadedWriter::roomFor (int numSamples) const noexcept
{
    // One frame's place is always left empty, as JUCE's AbstractFifo.
    const int w = writeAt.load (std::memory_order_relaxed), r = readAt.load (std::memory_order_acquire);
    return (r <= w ? size - (w - r) : r - w) - 1 >= numSamples;
}

bool ThreadedWriter::write (const float* const* data, int numSamples) noexcept
{
    if (numSamples <= 0 || ! running.load (std::memory_order_relaxed)) return true;
    // AbstractFifo::prepareToWrite: room for all of it, in up to two pieces.
    if (! roomFor (numSamples)) return false;
    const int w = writeAt.load (std::memory_order_relaxed);
    const int first = std::min (numSamples, size - w);
    for (size_t c = 0; c < ring.size(); ++c)
    {
        std::memcpy (ring[c].data() + w, data[c], sizeof (float) * (size_t) first);
        if (numSamples > first) std::memcpy (ring[c].data(), data[c] + first, sizeof (float) * (size_t) (numSamples - first));
    }
    put += numSamples;
    writeAt.store ((w + numSamples) % size, std::memory_order_release);
    return true;
}

void ThreadedWriter::record (const float* const* data, int numSamples) noexcept
{
    if (numSamples <= 0 || ! running.load (std::memory_order_relaxed)) return;
    const auto missing = owed.load (std::memory_order_relaxed);
    const auto added = gapsAdded.load (std::memory_order_relaxed);
    if (! roomFor (numSamples) || (missing > 0 && added - gapsTaken.load (std::memory_order_acquire) >= gaps.size()))
    {
        owed.store (missing + numSamples, std::memory_order_relaxed);
        lostFrames.fetch_add (numSamples, std::memory_order_relaxed);
        return;
    }
    if (missing > 0)
    {
        // Told before the sound that follows it is, so the writer's thread can't miss it.
        gaps[added % gaps.size()] = { put, missing };
        gapsAdded.store (added + 1, std::memory_order_release);
        owed.store (0, std::memory_order_relaxed);
    }
    write (data, numSamples);
}

// Once the file has refused some, no more is tried: a take ends where the disk did,
// rather than going on with a hole in it.
void ThreadedWriter::toFile (const float* const* channels, int numSamples)
{
    if (broken.load (std::memory_order_relaxed)) return;
    if (writer->write (channels, (int) ring.size(), numSamples)) writtenSoFar += numSamples;
    else broken = true;
}

void ThreadedWriter::silence (long long frames)
{
    if (frames <= 0) return;
    const std::vector<float> none ((size_t) std::min<long long> (frames, 4096), 0.0f);
    const std::vector<const float*> chans (ring.size(), none.data());
    for (; frames > 0 && ! broken.load(); frames -= (long long) none.size())
        toFile (chans.data(), (int) std::min<long long> (frames, (long long) none.size()));
}

int ThreadedWriter::writePending()
{
    if (writer == nullptr) return 10;
    // Up to a quarter of the ring at a time, so the writer thread's turns stay short.
    const int r = readAt.load (std::memory_order_relaxed), w = writeAt.load (std::memory_order_acquire);
    int ready = std::min (w >= r ? w - r : size - (r - w), size / 4);
    // As far as the next gap, which is written when it's reached.
    if (const auto next = gapsTaken.load (std::memory_order_relaxed); next != gapsAdded.load (std::memory_order_acquire))
    {
        const auto gap = gaps[next % gaps.size()];
        if (gap.at == taken)
        {
            silence (gap.length);
            gapsTaken.store (next + 1, std::memory_order_release);
            return 0;
        }
        ready = (int) std::min<long long> (ready, gap.at - taken);
    }
    if (ready <= 0) return 10;
    const int first = std::min (ready, size - r);
    std::vector<const float*> chans (ring.size());
    for (size_t c = 0; c < ring.size(); ++c) chans[c] = ring[c].data() + r;
    toFile (chans.data(), first);
    if (ready > first)
    {
        for (size_t c = 0; c < ring.size(); ++c) chans[c] = ring[c].data();
        toFile (chans.data(), ready - first);
    }
    taken += ready;
    readAt.store ((r + ready) % size, std::memory_order_release);
    return 0;
}

void ThreadedWriter::run()
{
    while (! threadShouldExit())
        if (writePending() != 0)
            wait (5);   // not woken by the audio thread, which mustn't lock: it looks again soon
}
} // namespace kf::audio
