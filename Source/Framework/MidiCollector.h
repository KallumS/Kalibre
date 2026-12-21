/*
    kf::midi::Collector - MIDI arriving live (a keyboard, an audition) gathered
    for the next block the sound card plays, each message placed in it by when
    it came (stage 6, decision 0199, layer 3; written again for Kalibre, 0201).
    A message's place is the samples between the last block and its coming.
    When more time has passed than the block lasts, the messages are spread
    over the block in order (from no more than 32 blocks back); when less,
    they go towards its end. Anything more than a second older than the
    newest is let go. Held to the places JUCE's MidiMessageCollector gave, to
    the sample (Tests/App/TestJuceGone.cpp).

    It takes no lock: `add` may be called on any threads at once
    (each MIDI port's, the message thread's) and `take` on the audio thread,
    and neither allocates. Up to `slots` messages wait at once, each up to
    `maxBytes` long; more, or a longer one, are left out and counted
    (`dropped`). `reset`, while no block is being taken (the sound card
    starting), lets every waiting message go.

    The clock is milliseconds, the steady clock's unless a test gives one.
*/

#pragma once

#include "MidiBuffer.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace kf::midi
{

class Collector
{
public:
    using Clock = double (*)();   // milliseconds
    static constexpr int slots = 4096;
    static constexpr int maxBytes = 48;

    static double steadyMs()
    {
        using namespace std::chrono;
        return duration<double, std::milli> (steady_clock::now().time_since_epoch()).count();
    }

    explicit Collector (Clock c = &steadyMs) : clock (c), ring (slots), waiting (slots)
    {
        for (int i = 0; i < slots; ++i) ring[(size_t) i].sequence.store ((std::uint64_t) i, std::memory_order_relaxed);
    }

    // Before the first block, and whenever the sound card starts.
    void reset (double sampleRate)
    {
        rate = sampleRate;
        Slot* s;
        while ((s = front()) != nullptr) pop (*s);
        lastBlock.store (clock(), std::memory_order_relaxed);
    }

    // Any thread: a message that's come now.
    bool add (const std::uint8_t* bytes, int numBytes) { return addAt (bytes, numBytes, clock()); }

    // Any thread: a message that came at `ms` on this collector's clock.
    bool addAt (const std::uint8_t* bytes, int numBytes, double ms)
    {
        if (numBytes <= 0 || numBytes > maxBytes) { dropped.fetch_add (1, std::memory_order_relaxed); return false; }
        std::uint64_t at = writeAt.load (std::memory_order_relaxed);
        for (;;)
        {
            auto& s = ring[(size_t) (at % slots)];
            const auto seq = s.sequence.load (std::memory_order_acquire);
            const auto diff = (std::int64_t) seq - (std::int64_t) at;
            if (diff == 0)
            {
                if (writeAt.compare_exchange_weak (at, at + 1, std::memory_order_relaxed))
                {
                    s.ms = ms;
                    s.numBytes = numBytes;
                    std::memcpy (s.bytes.data(), bytes, (size_t) numBytes);
                    s.sequence.store (at + 1, std::memory_order_release);
                    return true;
                }
            }
            else if (diff < 0) { dropped.fetch_add (1, std::memory_order_relaxed); return false; }   // full
            else at = writeAt.load (std::memory_order_relaxed);
        }
    }

    // Audio thread: every message waiting, placed in a block of numSamples. dest's room was
    // made beforehand; what doesn't fit in `room` bytes (when given) is left out and counted.
    void take (Buffer& dest, int numSamples, int room = 0)
    {
        const double now = clock();
        const double previous = lastBlock.load (std::memory_order_relaxed);
        lastBlock.store (now, std::memory_order_relaxed);

        const int count = gather (previous);
        if (count == 0 || numSamples <= 0) return;

        // How many samples have passed since the last block (rounded halves to even).
        int span = std::max (1, (int) std::nearbyint ((now - previous) * 0.001 * rate));
        int from = firstKept (count);
        int lateBy = 0;        // samples of the span left out at its start
        int squeeze = 0;       // 0: not squeezed; else the block's length over the span's, in 1024ths
        if (span > numSamples)
        {
            const int longest = numSamples * 32;
            if (span > longest)
            {
                lateBy = span - longest;
                span = longest;
                while (from < count && waiting[(size_t) from].position < lateBy) ++from;
            }
            squeeze = (numSamples << 10) / span;
        }

        for (int i = from; i < count; ++i)
        {
            const Waiting& w = waiting[(size_t) i];
            const int place = squeeze != 0 ? ((w.position - lateBy) * squeeze) >> 10   // spread over the block
                                           : w.position + (numSamples - span);           // towards its end
            if (room > 0 && (int) dest.bytes().size() + 6 + w.numBytes > room)
            {
                dropped.fetch_add (1, std::memory_order_relaxed);
                continue;
            }
            dest.addEvent (w.bytes.data(), w.numBytes, std::clamp (place, 0, numSamples - 1));
        }
    }

    std::atomic<int> dropped { 0 };

private:
    struct Slot
    {
        std::atomic<std::uint64_t> sequence { 0 };
        double ms = 0;
        int numBytes = 0;
        std::array<std::uint8_t, maxBytes> bytes {};
    };
    struct Waiting { int position = 0; int numBytes = 0; std::array<std::uint8_t, maxBytes> bytes {}; };

    // Every waiting message moved out of the ring, each with its place: the samples between
    // the last block and its coming. In time order; those at one place in the order they came.
    int gather (double previous)
    {
        int count = 0;
        for (Slot* s = front(); s != nullptr; s = front())
        {
            Waiting& w = waiting[(size_t) count++];
            // Its time in seconds worked out first, on its own: in one expression the compiler
            // may fuse the multiply and the subtraction, and land a sample apart.
            const double seconds = s->ms * 0.001;
            w.position = (int) ((seconds - 0.001 * previous) * rate);
            w.numBytes = s->numBytes;
            std::memcpy (w.bytes.data(), s->bytes.data(), (size_t) s->numBytes);
            pop (*s);
        }
        std::stable_sort (waiting.begin(), waiting.begin() + count,
                          [] (const Waiting& x, const Waiting& y) { return x.position < y.position; });
        return count;
    }

    // The first that isn't more than a second older than the newest.
    int firstKept (int count) const
    {
        const int newest = waiting[(size_t) count - 1].position;
        if (newest <= rate) return 0;
        int i = 0;
        while (i < count && waiting[(size_t) i].position < newest - (int) rate) ++i;
        return i;
    }

    // One reader (the audio thread, or reset while it isn't playing).
    Slot* front()
    {
        auto& s = ring[(size_t) (readAt % slots)];
        return s.sequence.load (std::memory_order_acquire) == readAt + 1 ? &s : nullptr;
    }
    void pop (Slot& s)
    {
        s.sequence.store (readAt + slots, std::memory_order_release);
        ++readAt;
    }

    Clock clock;
    std::vector<Slot> ring;
    std::vector<Waiting> waiting;
    std::atomic<std::uint64_t> writeAt { 0 };
    std::uint64_t readAt = 0;
    std::atomic<double> lastBlock { 0 };
    double rate = 44100;
};

} // namespace kf::midi
