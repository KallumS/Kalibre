// kf::midi::Buffer (docs/framework/midi-buffer.md), written for Kalibre (decision 0201)
// from the layout MidiBuffer.h describes and the MIDI standard's message lengths.
#include "MidiBuffer.h"

#include <algorithm>
#include <cstring>

namespace kf::midi
{
namespace
{
// Each message as kept: its sample (4 bytes), how many bytes it has (2), then those bytes.
constexpr std::size_t timeBytes = sizeof (std::int32_t);
constexpr std::size_t lengthBytes = sizeof (std::uint16_t);
constexpr std::size_t headBytes = timeBytes + lengthBytes;
constexpr int longest = 0xffff;

struct Kept
{
    const std::uint8_t* at;

    int time() const noexcept           { std::int32_t t; std::memcpy (&t, at, timeBytes); return t; }
    int length() const noexcept         { std::uint16_t n; std::memcpy (&n, at + timeBytes, lengthBytes); return n; }
    const std::uint8_t* next() const noexcept { return at + headBytes + (std::size_t) length(); }
};

// Past every message at or before `sample`: where one at sample + 1 or later starts, and
// where one added at `sample` goes (after those already there).
const std::uint8_t* pastTime (const std::uint8_t* from, const std::uint8_t* end, int sample) noexcept
{
    while (from < end && Kept { from }.time() <= sample) from = Kept { from }.next();
    return from;
}
} // namespace

// The standard's lengths: notes, aftertouch and controllers 3, programs and channel
// pressure 2, pitch bend 3; of the system messages, song position 3, the time code's
// quarter frame and song select 2, the rest 1. A data byte is read as the status byte
// it would be with its top bit set.
int lengthFromFirstByte (std::uint8_t firstByte) noexcept
{
    const int status = firstByte | 0x80;
    switch (status & 0xf0)
    {
        case 0xc0: case 0xd0: return 2;
        case 0xf0:
            if (status == 0xf2) return 3;
            if (status == 0xf1 || status == 0xf3) return 2;
            return 1;
        default: return 3;
    }
}

VariableLength readVariableLength (const std::uint8_t* data, int maxBytes) noexcept
{
    std::uint32_t value = 0;
    for (int n = 0; n < std::min (maxBytes, 4); ++n)
    {
        value = (value << 7) + (data[n] & 0x7fu);
        if ((data[n] & 0x80u) == 0) return { static_cast<int> (value), n + 1 };   // the last byte
    }
    return {};   // ran out, or longer than four bytes
}

int eventLength (const std::uint8_t* data, int maxBytes) noexcept
{
    const std::uint8_t first = data[0];
    if (first == 0xf0 || first == 0xf7)   // SysEx: to its F7, or as much as there is
    {
        int n = 1;
        while (n < maxBytes && data[n++] != 0xf7) {}
        return n;
    }
    if (first == 0xff)   // a file's meta event: its type, a variable-length size, then that many bytes
    {
        if (maxBytes == 1) return 1;
        const auto size = readVariableLength (data + 1, maxBytes - 1);
        return std::min (maxBytes, 2 + size.bytesUsed + size.value);
    }
    if (first & 0x80) return std::min (maxBytes, lengthFromFirstByte (first));
    return 0;   // a data byte: running status, not a message's start
}

Event Buffer::Iterator::operator*() const noexcept
{
    const Kept k { d };
    return { d + headBytes, k.length(), k.time() };
}

Buffer::Iterator& Buffer::Iterator::operator++() noexcept
{
    d = Kept { d }.next();
    return *this;
}

void Buffer::clear (int startSample, int numSamples)
{
    const auto* first = data.data();
    const auto* end = first + data.size();
    const auto* from = pastTime (first, end, startSample - 1);
    const auto* to = pastTime (from, end, startSample + numSamples - 1);
    data.erase (data.begin() + (from - first), data.begin() + (to - first));
}

bool Buffer::addEvent (const void* bytes, int maxBytes, int sampleNumber)
{
    const auto* message = static_cast<const std::uint8_t*> (bytes);
    const int length = eventLength (message, maxBytes);
    if (length <= 0) return true;        // nothing to keep
    if (length > longest) return false;  // more than its length can say

    const auto at = static_cast<std::size_t> (pastTime (data.data(), data.data() + data.size(), sampleNumber) - data.data());
    data.insert (data.begin() + (std::ptrdiff_t) at, headBytes + (std::size_t) length, std::uint8_t (0));
    auto* place = data.data() + at;
    const std::int32_t time = sampleNumber;
    const auto size = static_cast<std::uint16_t> (length);
    std::memcpy (place, &time, timeBytes);
    std::memcpy (place + timeBytes, &size, lengthBytes);
    std::memcpy (place + headBytes, message, (std::size_t) length);
    return true;
}

void Buffer::addEvents (const Buffer& other, int startSample, int numSamples, int sampleDeltaToAdd)
{
    const bool toTheEnd = numSamples < 0;
    for (auto i = other.findNextSamplePosition (startSample); i != other.cend(); ++i)
    {
        const Event e = *i;
        if (! toTheEnd && e.samplePosition >= startSample + numSamples) return;
        addEvent (e.data, e.numBytes, e.samplePosition + sampleDeltaToAdd);
    }
}

int Buffer::getNumEvents() const noexcept
{
    int count = 0;
    for (auto i = begin(); i != end(); ++i) ++count;
    return count;
}

int Buffer::getFirstEventTime() const noexcept
{
    return data.empty() ? 0 : Kept { data.data() }.time();
}

int Buffer::getLastEventTime() const noexcept
{
    int last = 0;
    for (const Event e : *this) last = e.samplePosition;
    return last;
}

Buffer::Iterator Buffer::findNextSamplePosition (int samplePosition) const noexcept
{
    auto i = begin();
    while (i != end() && (*i).samplePosition < samplePosition) ++i;
    return i;
}

} // namespace kf::midi
