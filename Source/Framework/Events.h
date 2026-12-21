/*
    kf::events - room for a block's MIDI, worked out before it plays (decision
    0193, layer 5 of stage 2). docs/framework/events.md explains it in full.

    The audio thread can't make room for more MIDI than it was given: growing
    a buffer there allocates, and an allocation can wait on a lock the window's
    thread holds, which is heard as a dropout. So each buffer is made big enough
    beforehand, on the message thread, from the song itself: the busiest
    stretch of each track's notes and controllers, as long as a block lasts.

    Pure: no JUCE, no threads. `densest` and `room` are called on the message
    thread when the song changes; nothing here runs on the audio thread.
*/

#pragma once

#include <cstddef>

namespace kf::events
{

// The most messages in any stretch `window` long (from a message's time up to,
// not including, that time plus `window`) of `times`, sorted, earliest first.
std::size_t densest (const double* times, std::size_t count, double window);

// What one message of `size` bytes takes in a block's MIDI buffer: its time
// (4 bytes), its length (2) and its bytes, as JUCE's MidiBuffer keeps them,
// which Kalibre's graph hands its nodes until Kalibre has its own (stage 3).
constexpr std::size_t bytesPerMessage (std::size_t size) { return 6 + size; }

// Bytes for a block's MIDI buffer that holds `messages` messages of up to
// `size` bytes: rounded up to a power of two (so a song growing a little
// doesn't remake the graph each time), and never below `least`.
std::size_t room (std::size_t messages, std::size_t size = 3, std::size_t least = 8192);

} // namespace kf::events
