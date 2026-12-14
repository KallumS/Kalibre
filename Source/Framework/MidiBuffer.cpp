// kf::midi::Buffer (decision 0199, layer 3): JUCE's MidiBuffer, rule for rule.
#include "MidiBuffer.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace kf::midi
{
namespace
{
constexpr std::size_t header = sizeof (std::int32_t) + sizeof (std::uint16_t);

int timeOf (const std::uint8_t* d) noexcept
{
    std::int32_t t;
    std::memcpy (&t, d, sizeof t);
    return t;
}

int sizeOf (const std::uint8_t* d) noexcept
{
    std::uint16_t n;
    std::memcpy (&n, d + sizeof (std::int32_t), sizeof n);
    return n;
}

std::size_t totalOf (const std::uint8_t* d) noexcept { return header + (std::size_t) sizeOf (d); }

// The first message after a sample (the place for one at it: after those already there).
const std::uint8_t* after (const std::uint8_t* d, const std::uint8_t* end, int samplePosition) noexcept
{
    while (d < end && timeOf (d) <= samplePosition)
        d += totalOf (d);
    return d;
}
} // namespace

int lengthFromFirstByte (std::uint8_t firstByte) noexcept
{
    static const std::uint8_t lengths[] =
    {
        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
        2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
        2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
        1, 2, 3, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
    };
    return lengths[firstByte & 0x7f];
}

VariableLength readVariableLength (const std::uint8_t* data, int maxBytes) noexcept
{
    std::uint32_t v = 0;
    const int limit = std::min (maxBytes, 4);
    for (int used = 0; used < limit; ++used)
    {
        const auto i = data[used];
        v = (v << 7) + (i & 0x7f);
        if (! (i & 0x80)) return { (int) v, used + 1 };
    }
    return {};
}

int eventLength (const std::uint8_t* data, int maxBytes) noexcept
{
    const unsigned int byte = *data;
    if (byte == 0xf0 || byte == 0xf7)
    {
        int i = 1;
        while (i < maxBytes)
            if (data[i++] == 0xf7) break;
        return i;
    }
    if (byte == 0xff)
    {
        if (maxBytes == 1) return 1;
        const auto var = readVariableLength (data + 1, maxBytes - 1);
        return std::min (maxBytes, var.value + 2 + var.bytesUsed);
    }
    if (byte >= 0x80) return std::min (maxBytes, lengthFromFirstByte ((std::uint8_t) byte));
    return 0;
}

Event Buffer::Iterator::operator*() const noexcept
{
    return { d + header, sizeOf (d), timeOf (d) };
}

Buffer::Iterator& Buffer::Iterator::operator++() noexcept
{
    d += totalOf (d);
    return *this;
}

void Buffer::clear (int startSample, int numSamples)
{
    const auto* b = data.data();
    const auto* e = b + data.size();
    const auto* from = after (b, e, startSample - 1);
    const auto* to = after (from, e, startSample + numSamples - 1);
    data.erase (data.begin() + (from - b), data.begin() + (to - b));
}

bool Buffer::addEvent (const void* bytes, int maxBytes, int sampleNumber)
{
    const auto* in = static_cast<const std::uint8_t*> (bytes);
    const int numBytes = eventLength (in, maxBytes);
    if (numBytes <= 0) return true;
    if (numBytes > std::numeric_limits<std::uint16_t>::max()) return false;
    const auto offset = after (data.data(), data.data() + data.size(), sampleNumber) - data.data();
    const auto size = header + (std::size_t) numBytes;
    data.insert (data.begin() + offset, size, 0);
    auto* d = data.data() + offset;
    const std::int32_t t = sampleNumber;
    const auto n = (std::uint16_t) numBytes;
    std::memcpy (d, &t, sizeof t);
    std::memcpy (d + sizeof t, &n, sizeof n);
    std::memcpy (d + header, in, (std::size_t) numBytes);
    return true;
}

void Buffer::addEvents (const Buffer& other, int startSample, int numSamples, int sampleDeltaToAdd)
{
    for (auto i = other.findNextSamplePosition (startSample); i != other.cend(); ++i)
    {
        const auto e = *i;
        if (e.samplePosition >= startSample + numSamples && numSamples >= 0) break;
        addEvent (e.data, e.numBytes, e.samplePosition + sampleDeltaToAdd);
    }
}

int Buffer::getNumEvents() const noexcept
{
    int n = 0;
    for (auto i = begin(); i != end(); ++i) ++n;
    return n;
}

int Buffer::getFirstEventTime() const noexcept
{
    return data.empty() ? 0 : timeOf (data.data());
}

int Buffer::getLastEventTime() const noexcept
{
    if (data.empty()) return 0;
    const auto* e = data.data() + data.size();
    for (const auto* d = data.data();;)
    {
        const auto* next = d + totalOf (d);
        if (next >= e) return timeOf (d);
        d = next;
    }
}

Buffer::Iterator Buffer::findNextSamplePosition (int samplePosition) const noexcept
{
    auto i = begin();
    while (i != end() && (*i).samplePosition < samplePosition) ++i;
    return i;
}

} // namespace kf::midi
