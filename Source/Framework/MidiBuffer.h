/*
    kf::midi::Buffer - a block's MIDI, Kalibre's own (stage 6, decision 0199,
    layer 3). docs/framework/midi-buffer.md explains it in full.

    JUCE's MidiBuffer, rule for rule and byte for byte: each message kept as
    its time (a sample in the block, 4 bytes), its length (2) and its bytes,
    in order of time, one added at a time already there going after those;
    a message's length read from its first byte as JUCE reads it (a running
    status byte alone is passed over, a SysEx runs to its F7, an FF by the
    variable length in the byte after it). The same layout
    `kf::events::bytesPerMessage` counts, so the room worked out for JUCE's
    is right for this one.

    Pure: no JUCE, no threads. Adding allocates only past the room made with
    ensureSize (on the message thread, before it plays), as JUCE's.
*/

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace kf::midi
{

// A short message's length from its status byte (0x80 to 0xFF, not F0 or F7): JUCE's table.
int lengthFromFirstByte (std::uint8_t firstByte) noexcept;

// A MIDI file's variable-length number (up to 4 bytes): its value and the bytes it took;
// { 0, 0 } if it's malformed. JUCE's readVariableLengthValue.
struct VariableLength { int value = 0, bytesUsed = 0; };
VariableLength readVariableLength (const std::uint8_t* data, int maxBytes) noexcept;

// How many of `maxBytes` make the message starting at `data` (0: not a message's start).
int eventLength (const std::uint8_t* data, int maxBytes) noexcept;

// One message in a buffer, as JUCE's MidiMessageMetadata: its bytes stay the buffer's.
struct Event
{
    const std::uint8_t* data = nullptr;
    int numBytes = 0;
    int samplePosition = 0;
};

class Buffer
{
public:
    class Iterator
    {
    public:
        explicit Iterator (const std::uint8_t* at) noexcept : d (at) {}
        Event operator*() const noexcept;
        Iterator& operator++() noexcept;
        bool operator== (const Iterator& o) const noexcept { return d == o.d; }
        bool operator!= (const Iterator& o) const noexcept { return d != o.d; }
    private:
        const std::uint8_t* d;
    };

    Buffer() = default;

    // Every message gone; the room stays (JUCE's clearQuick).
    void clear() noexcept { data.clear(); }
    // The messages from startSample, numSamples long, gone.
    void clear (int startSample, int numSamples);
    // A message of up to maxBytes (its own length read from its first byte), at a sample:
    // after any already at that sample. False only if it's 65,536 bytes or more.
    bool addEvent (const void* bytes, int maxBytes, int sampleNumber);
    // A whole message (kf::midi::Message, or anything with its bytes), as JUCE's
    // addEvent (const MidiMessage&, int): its own bytes, however many.
    template <typename MessageType>
    bool addEvent (const MessageType& m, int sampleNumber) { return addEvent (m.getRawData(), m.getRawDataSize(), sampleNumber); }
    // Another's messages from startSample, numSamples long (negative: to its end), moved by delta.
    void addEvents (const Buffer& other, int startSample, int numSamples, int sampleDeltaToAdd);
    // Room for this many bytes (kf::events::room), made now, not while it plays.
    void ensureSize (std::size_t minimumNumBytes) { data.reserve (minimumNumBytes); }
    void swapWith (Buffer& other) noexcept { data.swap (other.data); }

    bool isEmpty() const noexcept { return data.empty(); }
    int getNumEvents() const noexcept;
    int getFirstEventTime() const noexcept;   // 0 if empty
    int getLastEventTime() const noexcept;    // 0 if empty

    Iterator begin() const noexcept { return Iterator (data.data()); }
    Iterator end() const noexcept { return Iterator (data.data() + data.size()); }
    Iterator cbegin() const noexcept { return begin(); }
    Iterator cend() const noexcept { return end(); }
    // The first message at or after a sample.
    Iterator findNextSamplePosition (int samplePosition) const noexcept;

    // The bytes as kept: the same as JUCE's MidiBuffer::data for the same messages.
    const std::vector<std::uint8_t>& bytes() const noexcept { return data; }
    // Another buffer's bytes as kept (JUCE's, handing a block to a processor of Kalibre's own):
    // no allocation while they fit its room.
    void setBytes (const std::uint8_t* bytes, std::size_t size) { data.assign (bytes, bytes + size); }
    std::size_t room() const noexcept { return data.capacity(); }

private:
    std::vector<std::uint8_t> data;
};

} // namespace kf::midi
