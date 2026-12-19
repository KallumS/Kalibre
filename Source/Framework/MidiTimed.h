/*
    kf::miditimed - holds MIDI messages until their time, then sends them, on a
    thread of its own (decision 0193, layer 6). For Linux's and Windows' own
    MIDI outputs, which, unlike CoreMIDI, don't hold a message until a time
    themselves; JUCE's MidiOutput keeps a background thread for the same.

    `push` is for one thread at a time (the audio thread, sending a block):
    it neither allocates nor locks. Up to `slots` short messages wait at once
    (a message longer than a slot, a system exclusive, is sent when pushed);
    if they're all full, the message is sent at once rather than lost.
    No JUCE.
*/

#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <thread>
#include <vector>

namespace kf::miditimed
{

class Sender
{
public:
    using SendNow = std::function<void (const std::uint8_t*, int)>;
    using Now = double (*)();   // seconds, on the clock the times are given in

    Sender (SendNow s, Now n) : sendNow (std::move (s)), now (n), queue (slots)
    {
        thread = std::thread ([this] { run(); });
    }

    ~Sender()
    {
        stopping = true;
        if (thread.joinable()) thread.join();
    }

    // At `seconds` (0: now, on the caller's thread; a time already past: as soon as
    // the sending thread looks, a quarter of a millisecond at most).
    void push (const std::uint8_t* bytes, int size, double seconds)
    {
        const auto w = writeAt.load (std::memory_order_relaxed);
        if (seconds <= 0 || size > (int) slotBytes || w - readAt.load (std::memory_order_acquire) >= slots)
        {
            sendNow (bytes, size);
            return;
        }
        auto& s = queue[w % slots];
        std::memcpy (s.bytes.data(), bytes, (size_t) size);
        s.size = size;
        s.seconds = seconds;
        writeAt.store (w + 1, std::memory_order_release);
    }

private:
    static constexpr std::size_t slots = 4096, slotBytes = 16;
    struct Slot { std::array<std::uint8_t, slotBytes> bytes {}; int size = 0; double seconds = 0; };

    void run()
    {
        while (! stopping.load())
        {
            auto r = readAt.load (std::memory_order_relaxed);
            // In the order given: a block's messages come in time order.
            while (r != writeAt.load (std::memory_order_acquire) && queue[r % slots].seconds <= now())
            {
                sendNow (queue[r % slots].bytes.data(), queue[r % slots].size);
                readAt.store (++r, std::memory_order_release);
            }
            std::this_thread::sleep_for (std::chrono::microseconds (250));
        }
    }

    SendNow sendNow;
    Now now;
    std::vector<Slot> queue;
    std::atomic<std::uint64_t> writeAt { 0 }, readAt { 0 };
    std::atomic<bool> stopping { false };
    std::thread thread;
};

// Splits bytes holding whole messages one after another (no running status):
// a system exclusive runs to its F7; others are as long as their first byte says
// (as JUCE's MidiMessage::getMessageLengthFromFirstByte).
inline int lengthOf (const std::uint8_t* b, int size)
{
    if (size <= 0) return 0;
    if (b[0] == 0xf0)
    {
        for (int i = 1; i < size; ++i) if (b[i] == 0xf7) return i + 1;
        return size;
    }
    if (b[0] < 0x80) return 1;   // not a status byte: skipped, one at a time
    static constexpr std::uint8_t lengths[] { 3, 3, 3, 3, 2, 2, 3 };
    const int n = b[0] < 0xf0 ? lengths[(b[0] >> 4) - 8] : b[0] == 0xf1 || b[0] == 0xf3 ? 2 : b[0] == 0xf2 ? 3 : 1;
    return n < size ? n : size;
}

} // namespace kf::miditimed
