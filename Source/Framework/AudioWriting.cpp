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

ThreadedWriter::~ThreadedWriter()
{
    running = false;
    stopThread (-1);
    while (writePending() == 0) {}
    writer.reset();
}

bool ThreadedWriter::write (const float* const* data, int numSamples) noexcept
{
    if (numSamples <= 0 || ! running.load (std::memory_order_relaxed)) return true;
    // AbstractFifo::prepareToWrite: room for all of it, in up to two pieces.
    const int w = writeAt.load (std::memory_order_relaxed), r = readAt.load (std::memory_order_acquire);
    const int free = (r <= w ? size - (w - r) : r - w) - 1;
    if (free < numSamples) return false;
    const int first = std::min (numSamples, size - w);
    for (size_t c = 0; c < ring.size(); ++c)
    {
        std::memcpy (ring[c].data() + w, data[c], sizeof (float) * (size_t) first);
        if (numSamples > first) std::memcpy (ring[c].data(), data[c] + first, sizeof (float) * (size_t) (numSamples - first));
    }
    writeAt.store ((w + numSamples) % size, std::memory_order_release);
    return true;
}

int ThreadedWriter::writePending()
{
    if (writer == nullptr) return 10;
    // Up to a quarter of the ring at a time, so the writer thread's turns stay short.
    const int r = readAt.load (std::memory_order_relaxed), w = writeAt.load (std::memory_order_acquire);
    const int ready = std::min (w >= r ? w - r : size - (r - w), size / 4);
    if (ready <= 0) return 10;
    const int first = std::min (ready, size - r);
    std::vector<const float*> chans (ring.size());
    for (size_t c = 0; c < ring.size(); ++c) chans[c] = ring[c].data() + r;
    writer->write (chans.data(), (int) chans.size(), first);
    if (ready > first)
    {
        for (size_t c = 0; c < ring.size(); ++c) chans[c] = ring[c].data();
        writer->write (chans.data(), (int) chans.size(), ready - first);
    }
    writtenSoFar += ready;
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
