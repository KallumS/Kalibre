// kf::midi::Buffer (decision 0199, layer 3): it behaves as JUCE's MidiBuffer did. Its byte-for-byte
// match with JUCE's own is proved in the app's tests (Tests/App/TestJuceGone.cpp).
#include "Check.h"
#include "MidiBuffer.h"
#include "MidiMessage.h"

#include <string>
#include <vector>

using namespace kf::midi;

namespace
{
std::string said (const Buffer& b)
{
    std::string out;
    for (auto i = b.begin(); i != b.end(); ++i)
    {
        const auto e = *i;
        if (! out.empty()) out += " ";
        out += std::to_string (e.samplePosition) + ":";
        for (int k = 0; k < e.numBytes; ++k)
        {
            static const char* hex = "0123456789abcdef";
            out += hex[e.data[k] >> 4];
            out += hex[e.data[k] & 15];
        }
    }
    return out;
}

void add (Buffer& b, std::vector<std::uint8_t> bytes, int at) { b.addEvent (bytes.data(), (int) bytes.size(), at); }
} // namespace

TEST ("midi buffer (0199, layer 3): messages kept in order of time, one at a time already there after those; each as long as its first byte says")
{
    Buffer b;
    CHECK (b.isEmpty());
    add (b, { 0x90, 60, 100 }, 10);
    add (b, { 0x80, 60, 0 }, 5);
    add (b, { 0xc0, 7, 99, 99 }, 10);   // a program change is 2 bytes: the rest left out
    add (b, { 0xb0, 1, 64 }, 10);
    add (b, { 0x40, 1 }, 3);            // a running status byte alone: not a message, passed over
    add (b, { 0xf8 }, 0);               // clock: 1 byte
    CHECK_EQ (said (b), std::string ("0:f8 5:803c00 10:903c64 10:c007 10:b00140"));
    CHECK_EQ (b.getNumEvents(), 5);
    CHECK_EQ (b.getFirstEventTime(), 0);
    CHECK_EQ (b.getLastEventTime(), 10);
    // As kept: time (4 bytes), length (2), the bytes.
    CHECK_EQ (b.bytes().size(), (size_t) (6 + 1 + 6 + 3 + 6 + 3 + 6 + 2 + 6 + 3));
    CHECK_EQ ((int) b.bytes()[4], 1);
    CHECK_EQ ((int) b.bytes()[6], 0xf8);
}

TEST ("midi buffer (0199, layer 3): a SysEx runs to its F7, an FF by the length after it, as JUCE reads it; one of 65,536 bytes or more isn't taken")
{
    Buffer b;
    add (b, { 0xf0, 1, 2, 3, 0xf7, 0x90, 1, 1 }, 0);
    add (b, { 0xff, 2, 0x61, 0x62, 0x63, 0x64 }, 1);   // FF as JUCE reads it: the next byte a length, then that many and one more
    add (b, { 0xf0, 1, 2 }, 2);                          // a SysEx with no end: all of it
    CHECK_EQ (said (b), std::string ("0:f0010203f7 1:ff02616263 2:f00102"));
    std::vector<std::uint8_t> huge (70000, 1);
    huge.front() = 0xf0;
    CHECK (! b.addEvent (huge.data(), (int) huge.size(), 3));
    CHECK_EQ (b.getNumEvents(), 3);
    CHECK_EQ (readVariableLength (std::vector<std::uint8_t> { 0x81, 0x00 }.data(), 2).value, 128);
    CHECK_EQ (readVariableLength (std::vector<std::uint8_t> { 0xff, 0xff, 0xff, 0xff, 0x7f }.data(), 5).bytesUsed, 0);   // too long
}

TEST ("midi buffer (0199, layer 3): a stretch cleared, another's messages added from a stretch and moved, the first at a sample found")
{
    Buffer b;
    for (int t : { 0, 4, 8, 8, 12, 16 }) add (b, { 0x90, (std::uint8_t) t, 1 }, t);
    b.clear (4, 8);   // 4 up to, not including, 12
    CHECK_EQ (said (b), std::string ("0:900001 12:900c01 16:901001"));
    Buffer other;
    other.addEvents (b, 1, 15, 100);   // from 1, 15 long: 12 only (16 is past it)
    CHECK_EQ (said (other), std::string ("112:900c01"));
    other.addEvents (b, 0, -1, 0);   // all of it
    CHECK_EQ (said (other), std::string ("0:900001 12:900c01 16:901001 112:900c01"));
    CHECK_EQ ((*other.findNextSamplePosition (13)).samplePosition, 16);
    CHECK (other.findNextSamplePosition (200) == other.end());
    // Cleared, its room stays: nothing to ask for on the audio thread.
    other.ensureSize (8192);
    const auto room = other.room();
    other.clear();
    CHECK (other.isEmpty());
    CHECK_EQ (other.room(), room);
    CHECK_EQ (other.getFirstEventTime(), 0);
    CHECK_EQ (other.getLastEventTime(), 0);
}

TEST ("midi buffer (0199 layer 7, piece 5c): a whole message added as JUCE's addEvent (const MidiMessage&, int) adds it: the same bytes as added by hand, a SysEx all of it")
{
    Buffer whole, byHand;
    const auto on = Message::noteOn (1, 60, (std::uint8_t) 100);
    const auto off = Message::noteOff (2, 61);
    const std::uint8_t sysex[] { 0xf0, 0x7e, 0x01, 0x02, 0xf7 };
    const auto ex = Message (sysex, (int) sizeof (sysex));
    CHECK (whole.addEvent (on, 3));
    CHECK (whole.addEvent (off, 3));
    CHECK (whole.addEvent (ex, 9));
    byHand.addEvent (on.getRawData(), on.getRawDataSize(), 3);
    byHand.addEvent (off.getRawData(), off.getRawDataSize(), 3);
    byHand.addEvent (sysex, (int) sizeof (sysex), 9);
    CHECK_EQ (said (whole), said (byHand));
    CHECK_EQ (whole.getNumEvents(), 3);
}
