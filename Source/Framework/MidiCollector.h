/*
    kf::midi::Collector - MIDI arriving live (a keyboard, an audition) gathered
    for the next block the sound card plays, each message placed in it by when
    it came (stage 6, decision 0199, layer 3). JUCE's MidiMessageCollector's
    sums, to the sample: a message's place is how long after the last block it
    came; a block's messages from longer ago than the block lasts are squeezed
    into it in order, from no more than 32 blocks back; from less, put towards
    its end; anything a second older than the newest is let go.

    Unlike JUCE's it takes no lock: `add` may be called on any threads at once
    (each MIDI port's, the message thread's) and `take` on the audio thread,
    and neither allocates. Up to `slots` messages wait at once, each up to
    `maxBytes` long; more, or a longer one, are left out and counted
    (`dropped`). `reset`, while no block is being taken (the sound card
    starting), lets every waiting message go.

    The clock is milliseconds, the steady clock's unless a test gives one.
    No JUCE.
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

    // Before the first block, and whenever the sound card starts (JUCE's reset).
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

    // Audio thread: every message waiting, placed in a block of numSamples (JUCE's
    // removeNextBlockOfMessages). dest's room was made beforehand; what doesn't fit
    // in `room` bytes (when given) is left out and counted.
    void take (Buffer& dest, int numSamples, int room = 0)
    {
        const double now = clock();
        const double before = lastBlock.load (std::memory_order_relaxed);
        const double elapsed = now - before;
        lastBlock.store (now, std::memory_order_relaxed);

        // Each one's place as JUCE's works it out when it's added: after the last block.
        int count = 0;
        Slot* s;
        while ((s = front()) != nullptr)
        {
            auto& w = waiting[(size_t) count++];
            // The time in seconds first, on its own, as JUCE's message carries it: in one
            // expression the compiler may fuse the multiply and subtract, a sample apart.
            const double stamp = s->ms * 0.001;
            w.position = (int) ((stamp - 0.001 * before) * rate);
            w.numBytes = s->numBytes;
            std::memcpy (w.bytes.data(), s->bytes.data(), (size_t) s->numBytes);
            pop (*s);
        }
        if (count == 0 || numSamples <= 0) return;
        // In time order, those that came together in the order they came (JUCE's MidiBuffer).
        std::stable_sort (waiting.begin(), waiting.begin() + count, [] (const Waiting& a, const Waiting& b) { return a.position < b.position; });
        // Nothing a second older than the newest (JUCE's: as each is added).
        int first = 0;
        const int newest = waiting[(size_t) count - 1].position;
        if (newest > rate)
            while (first < count && waiting[(size_t) first].position < newest - (int) rate) ++first;

        int numSourceSamples = std::max (1, (int) std::nearbyint (elapsed * 0.001 * rate));   // JUCE's roundToInt: halves to even
        int startSample = 0;
        auto put = [&] (const Waiting& w, int pos)
        {
            if (room > 0 && (int) dest.bytes().size() + 6 + w.numBytes > room) { dropped.fetch_add (1, std::memory_order_relaxed); return; }
            dest.addEvent (w.bytes.data(), w.numBytes, std::clamp (pos, 0, numSamples - 1));
        };
        if (numSourceSamples > numSamples)
        {
            // Longer than the block: squeezed into it.
            const int maxBlockLengthToUse = numSamples << 5;
            if (numSourceSamples > maxBlockLengthToUse)
            {
                startSample = numSourceSamples - maxBlockLengthToUse;
                numSourceSamples = maxBlockLengthToUse;
                while (first < count && waiting[(size_t) first].position < startSample) ++first;
            }
            const int scale = (numSamples << 10) / numSourceSamples;
            for (int i = first; i < count; ++i)
                put (waiting[(size_t) i], ((waiting[(size_t) i].position - startSample) * scale) >> 10);
        }
        else
        {
            // Shorter: towards the block's end.
            startSample = numSamples - numSourceSamples;
            for (int i = first; i < count; ++i) put (waiting[(size_t) i], waiting[(size_t) i].position + startSample);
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
