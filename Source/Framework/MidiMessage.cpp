/*
    kf::midi::Message (docs/framework/midi-message.md), written for Kalibre
    (decision 0201) from the MIDI 1.0 standard and what MidiMessage.h says each
    call gives; held to the answers kept in Tests/App/References/sound-types
    (Tests/App/TestOwnSoundTypes.cpp) and Tests/Framework/TestMidiMessage.cpp.
*/

#include "MidiMessage.h"

#include "Maths.h"
#include "MidiBuffer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <new>
#include <utility>
#include <vector>

namespace kf::midi
{
namespace
{
// The status bytes' kinds (their top four bits).
enum Kind : std::uint8_t
{
    noteOffKind = 0x80, noteOnKind = 0x90, polyPressureKind = 0xa0, controllerKind = 0xb0,
    programKind = 0xc0, channelPressureKind = 0xd0, pitchBendKind = 0xe0, systemKind = 0xf0
};

constexpr std::uint8_t sysExStart = 0xf0, sysExEnd = 0xf7, metaStart = 0xff;

// A channel message's first byte, its channel (1 to 16) kept in range.
std::uint8_t statusFor (Kind kind, int channel) noexcept
{
    return static_cast<std::uint8_t> (kind | (kf::limit (1, 16, channel) - 1));
}

std::uint8_t to7Bits (int value) noexcept { return static_cast<std::uint8_t> (value & 0x7f); }
std::uint8_t clampedVelocity (int value) noexcept { return static_cast<std::uint8_t> (kf::limit (0, 127, value)); }

// A meta event's size as a MIDI file writes it: seven bits a byte, the first ones marked.
void appendVariableLength (std::vector<std::uint8_t>& out, std::size_t value)
{
    std::uint8_t groups[5];
    int n = 0;
    do { groups[n++] = static_cast<std::uint8_t> (value & 0x7f); value >>= 7; } while (value != 0);
    while (n > 1) out.push_back (static_cast<std::uint8_t> (groups[--n] | 0x80));
    out.push_back (groups[0]);
}
} // namespace

//==============================================================================
std::uint8_t Message::floatValueToMidiByte (float value) noexcept
{
    return clampedVelocity (kf::roundToInt (value * 127.0f));
}

// Up to a full bend upwards: 8192 to 16383; down to a full bend downwards: 8192 to 0.
std::uint16_t Message::pitchbendToPitchwheelPos (float semitones, float range) noexcept
{
    const float position = semitones > 0.0f ? 8192.0f + (16383.0f - 8192.0f) * semitones / range
                                            : (8192.0f - 0.0f) * (semitones + range) / range;
    return static_cast<std::uint16_t> (position);
}

Message::VariableLengthValue Message::readVariableLengthValue (const std::uint8_t* bytes, int maxBytesToUse) noexcept
{
    const auto v = readVariableLength (bytes, maxBytesToUse);
    if (v.bytesUsed <= 0) return {};
    return { v.value, v.bytesUsed };
}

int Message::getMessageLengthFromFirstByte (std::uint8_t firstByte) noexcept
{
    return lengthFromFirstByte (firstByte);
}

//==============================================================================
// Room for `bytes`: inside the message up to inlineBytes (the rest of it kept at 0), on the heap past it.
std::uint8_t* Message::allocate (int bytes)
{
    release();
    std::memset (inlined, 0, sizeof inlined);
    if (bytes <= inlineBytes)
    {
        size = bytes;
        return inlined;
    }
    heap = static_cast<std::uint8_t*> (std::malloc (static_cast<std::size_t> (bytes)));
    if (heap == nullptr) throw std::bad_alloc();
    size = bytes;
    return heap;
}

void Message::release() noexcept
{
    if (onHeap()) std::free (heap);
    heap = nullptr;
    size = 0;
}

void Message::assign (const std::uint8_t* bytes, int numBytes)
{
    auto* to = allocate (numBytes);
    if (numBytes > 0) std::memcpy (to, bytes, static_cast<std::size_t> (numBytes));
}

Message::Message() noexcept : size (2)
{
    inlined[0] = sysExStart;   // an empty SysEx
    inlined[1] = sysExEnd;
}

Message::Message (const void* bytes, int numBytes, double t) : timeStamp (t)
{
    assign (static_cast<const std::uint8_t*> (bytes), numBytes);
}

Message::Message (int byte1, double t) noexcept : timeStamp (t), size (1)
{
    inlined[0] = static_cast<std::uint8_t> (byte1);
}

Message::Message (int byte1, int byte2, double t) noexcept : timeStamp (t), size (2)
{
    inlined[0] = static_cast<std::uint8_t> (byte1);
    inlined[1] = static_cast<std::uint8_t> (byte2);
}

Message::Message (int byte1, int byte2, int byte3, double t) noexcept : timeStamp (t), size (3)
{
    inlined[0] = static_cast<std::uint8_t> (byte1);
    inlined[1] = static_cast<std::uint8_t> (byte2);
    inlined[2] = static_cast<std::uint8_t> (byte3);
}

Message::Message (const Message& other) : timeStamp (other.timeStamp) { assign (other.data(), other.size); }
Message::Message (const Message& other, double t) : timeStamp (t)      { assign (other.data(), other.size); }

Message::Message (Message&& other) noexcept : heap (other.heap), timeStamp (other.timeStamp), size (other.size)
{
    std::memcpy (inlined, other.inlined, sizeof inlined);
    other.heap = nullptr;
    other.size = 0;
}

Message& Message::operator= (const Message& other)
{
    if (&other == this) return *this;
    // Copied out first: if there's no room for it, this one stays as it was.
    const std::vector<std::uint8_t> bytes (other.data(), other.data() + other.size);
    assign (bytes.data(), static_cast<int> (bytes.size()));
    timeStamp = other.timeStamp;
    return *this;
}

Message& Message::operator= (Message&& other) noexcept
{
    if (&other == this) return *this;
    release();
    std::memcpy (inlined, other.inlined, sizeof inlined);
    heap = std::exchange (other.heap, nullptr);
    size = std::exchange (other.size, 0);
    timeStamp = other.timeStamp;
    return *this;
}

Message::~Message() noexcept { release(); }

// The next message of a stream (a MIDI file's track). A data byte first means the last
// status goes on (running status), so that byte isn't counted in what it took.
Message::Message (const void* stream, int available, int& numBytesUsed, std::uint8_t lastStatusByte,
                  double t, bool sysexHasEmbeddedLength)
    : timeStamp (t)
{
    const auto* in = static_cast<const std::uint8_t*> (stream);
    std::uint8_t status = in[0];
    if (status & 0x80)
    {
        numBytesUsed = 0;
        ++in;
        --available;
    }
    else
    {
        status = lastStatusByte;
        numBytesUsed = -1;
    }
    if (! (status & 0x80)) { size = 0; return; }   // no status to go on with

    if (status == sysExStart)
    {
        // A file's SysEx may give its length first (a variable-length number): those bytes,
        // up to the first without its top bit, are passed over. Then data bytes to the F7
        // (kept), or to the next status byte, or to the end.
        const auto* end = in + available;
        const auto* at = in;
        bool lengthRead = ! sysexHasEmbeddedLength;
        int lengthBytes = 0;
        for (; at < end; ++at)
        {
            if (*at == sysExEnd) { ++at; break; }
            if (*at & 0x80)
            {
                if (lengthRead) break;
                ++lengthBytes;
            }
            else if (! lengthRead)
            {
                lengthRead = true;
                ++lengthBytes;
            }
        }
        const auto* body = in + lengthBytes;
        const int total = 1 + static_cast<int> (at - body);
        auto* to = allocate (total);
        to[0] = status;
        std::memcpy (to + 1, body, static_cast<std::size_t> (total - 1));
        numBytesUsed += lengthBytes + total;
        return;
    }

    if (status == metaStart)
    {
        // FF, its type, a variable-length size, then that many bytes (as many as there are).
        const auto length = readVariableLengthValue (in + 1, available - 1);
        const int total = std::min (available + 1, 2 + length.bytesUsed + length.value);
        auto* to = allocate (total);
        to[0] = status;
        std::memcpy (to + 1, in, static_cast<std::size_t> (total) - 1);
        numBytesUsed += total;
        return;
    }

    // A short message: its length from its status; data bytes it lacks are 0.
    size = getMessageLengthFromFirstByte (status);
    inlined[0] = status;
    for (int i = 1; i < size; ++i) inlined[i] = i <= available ? in[i - 1] : 0;
    numBytesUsed += std::min (size, available + 1);
}

//==============================================================================
namespace
{
String hexBytes (const std::uint8_t* bytes, int count)
{
    constexpr const char* digits = "0123456789abcdef";
    std::string out;
    for (int i = 0; i < count; ++i)
    {
        if (i != 0) out += ' ';
        out += digits[bytes[i] >> 4];
        out += digits[bytes[i] & 0xf];
    }
    return String (std::move (out));
}
} // namespace

String Message::getDescription() const
{
    const String onChannel = " Channel " + String (getChannel());
    const auto noteName = [this] { return getMidiNoteName (getNoteNumber(), true, true, 3); };

    if (isNoteOn())          return "Note on " + noteName() + " Velocity " + String ((int) getVelocity()) + onChannel;
    if (isNoteOff())         return "Note off " + noteName() + " Velocity " + String ((int) getVelocity()) + onChannel;
    if (isProgramChange())   return "Program change " + String (getProgramChangeNumber()) + onChannel;
    if (isPitchWheel())      return "Pitch wheel " + String (getPitchWheelValue()) + onChannel;
    if (isAftertouch())      return "Aftertouch " + noteName() + ": " + String (getAfterTouchValue()) + onChannel;
    if (isChannelPressure()) return "Channel pressure " + String (getChannelPressureValue()) + onChannel;
    if (isAllNotesOff())     return "All notes off" + onChannel;
    if (isAllSoundOff())     return "All sound off" + onChannel;
    if (isMetaEvent())       return "Meta event";
    if (isController())
    {
        const char* name = getControllerName (getControllerNumber());
        const String which = name != nullptr ? String (name) : String (getControllerNumber());
        return "Controller " + which + ": " + String (getControllerValue()) + onChannel;
    }
    return hexBytes (data(), size);
}

Message Message::withTimeStamp (double newTimestamp) const { return { *this, newTimestamp }; }

//==============================================================================
// Channel messages. A message's bytes past its own are 0, so asking any message for its
// second or third byte is safe.

int Message::getChannel() const noexcept
{
    const auto s = data()[0];
    return (s & 0xf0) == systemKind ? 0 : (s & 0x0f) + 1;
}

bool Message::isForChannel (int channel) const noexcept
{
    const auto s = data()[0];
    return (s & 0xf0) != systemKind && (s & 0x0f) == channel - 1;
}

void Message::setChannel (int channel) noexcept
{
    auto& s = data()[0];
    if ((s & 0xf0) != systemKind) s = static_cast<std::uint8_t> ((s & 0xf0) | (channel - 1));
}

namespace
{
bool kindIs (const std::uint8_t* d, Kind kind) noexcept { return (d[0] & 0xf0) == kind; }
}

bool Message::isNoteOn (bool alsoVelocity0) const noexcept
{
    return kindIs (data(), noteOnKind) && (alsoVelocity0 || data()[2] != 0);
}

bool Message::isNoteOff (bool alsoNoteOnVelocity0) const noexcept
{
    if (kindIs (data(), noteOffKind)) return true;
    return alsoNoteOnVelocity0 && kindIs (data(), noteOnKind) && data()[2] == 0;
}

bool Message::isNoteOnOrOff() const noexcept { return kindIs (data(), noteOnKind) || kindIs (data(), noteOffKind); }
int Message::getNoteNumber() const noexcept  { return data()[1]; }

void Message::setNoteNumber (int note) noexcept
{
    if (isNoteOnOrOff() || isAftertouch()) data()[1] = to7Bits (note);
}

std::uint8_t Message::getVelocity() const noexcept { return isNoteOnOrOff() ? data()[2] : std::uint8_t (0); }
float Message::getFloatVelocity() const noexcept    { return getVelocity() * (1.0f / 127.0f); }

void Message::setVelocity (float velocity) noexcept
{
    if (isNoteOnOrOff()) data()[2] = floatValueToMidiByte (velocity);
}

void Message::multiplyVelocity (float by) noexcept
{
    if (isNoteOnOrOff()) data()[2] = clampedVelocity (kf::roundToInt (by * data()[2]));
}

Message Message::noteOn (int channel, int note, std::uint8_t velocity) noexcept
{
    return Message (statusFor (noteOnKind, channel), to7Bits (note), clampedVelocity (velocity));
}
Message Message::noteOn (int channel, int note, float velocity) noexcept { return noteOn (channel, note, floatValueToMidiByte (velocity)); }
Message Message::noteOff (int channel, int note, std::uint8_t velocity) noexcept
{
    return Message (statusFor (noteOffKind, channel), to7Bits (note), clampedVelocity (velocity));
}
Message Message::noteOff (int channel, int note, float velocity) noexcept { return noteOff (channel, note, floatValueToMidiByte (velocity)); }
Message Message::noteOff (int channel, int note) noexcept { return noteOff (channel, note, std::uint8_t (0)); }

bool Message::isAftertouch() const noexcept     { return kindIs (data(), polyPressureKind); }
int Message::getAfterTouchValue() const noexcept { return data()[2]; }
Message Message::aftertouchChange (int channel, int note, int amount) noexcept
{
    return Message (statusFor (polyPressureKind, channel), to7Bits (note), to7Bits (amount));
}

bool Message::isChannelPressure() const noexcept      { return kindIs (data(), channelPressureKind); }
int Message::getChannelPressureValue() const noexcept { return data()[1]; }
Message Message::channelPressureChange (int channel, int pressure) noexcept
{
    return Message (statusFor (channelPressureKind, channel), to7Bits (pressure));
}

bool Message::isProgramChange() const noexcept      { return kindIs (data(), programKind); }
int Message::getProgramChangeNumber() const noexcept { return data()[1]; }
Message Message::programChange (int channel, int program) noexcept
{
    return Message (statusFor (programKind, channel), to7Bits (program));
}

// The bend's 14 bits, the low seven first.
bool Message::isPitchWheel() const noexcept      { return kindIs (data(), pitchBendKind); }
int Message::getPitchWheelValue() const noexcept { return data()[1] | (data()[2] << 7); }
Message Message::pitchWheel (int channel, int position) noexcept
{
    return Message (statusFor (pitchBendKind, channel), to7Bits (position), to7Bits (position >> 7));
}

bool Message::isController() const noexcept { return kindIs (data(), controllerKind); }
bool Message::isControllerOfType (int number) const noexcept { return isController() && data()[1] == number; }
int Message::getControllerNumber() const noexcept { return data()[1]; }
int Message::getControllerValue() const noexcept  { return data()[2]; }
Message Message::controllerEvent (int channel, int number, int value) noexcept
{
    return Message (statusFor (controllerKind, channel), to7Bits (number), to7Bits (value));
}

// The pedals: on from 64 up.
bool Message::isSustainPedalOn() const noexcept    { return isControllerOfType (64) && data()[2] >= 64; }
bool Message::isSustainPedalOff() const noexcept   { return isControllerOfType (64) && data()[2] < 64; }
bool Message::isSostenutoPedalOn() const noexcept  { return isControllerOfType (66) && data()[2] >= 64; }
bool Message::isSostenutoPedalOff() const noexcept { return isControllerOfType (66) && data()[2] < 64; }
bool Message::isSoftPedalOn() const noexcept       { return isControllerOfType (67) && data()[2] >= 64; }
bool Message::isSoftPedalOff() const noexcept      { return isControllerOfType (67) && data()[2] < 64; }

// The channel mode messages are controllers 120 (all sound off), 121 (reset) and 123 (all notes off).
bool Message::isAllSoundOff() const noexcept         { return isControllerOfType (120); }
bool Message::isResetAllControllers() const noexcept { return isControllerOfType (121); }
bool Message::isAllNotesOff() const noexcept         { return isControllerOfType (123); }
Message Message::allSoundOff (int channel) noexcept       { return controllerEvent (channel, 120, 0); }
Message Message::allControllersOff (int channel) noexcept { return controllerEvent (channel, 121, 0); }
Message Message::allNotesOff (int channel) noexcept       { return controllerEvent (channel, 123, 0); }

// The universal real-time SysEx for master volume: 14 bits, the low seven first.
Message Message::masterVolume (float volume)
{
    const int v = kf::limit (0, 0x3fff, kf::roundToInt (volume * 0x4000));
    return { 0xf0, 0x7f, 0x7f, 0x04, 0x01, v & 0x7f, v >> 7, 0xf7 };
}

//==============================================================================
// SysEx: F0, its data, F7.

bool Message::isSysEx() const noexcept { return data()[0] == sysExStart; }
const std::uint8_t* Message::getSysExData() const noexcept { return isSysEx() ? data() + 1 : nullptr; }
int Message::getSysExDataSize() const noexcept { return isSysEx() ? size - 2 : 0; }

Message Message::createSysExMessage (const void* bytes, int count)
{
    std::vector<std::uint8_t> m;
    m.reserve (static_cast<std::size_t> (count) + 2);
    m.push_back (sysExStart);
    m.insert (m.end(), static_cast<const std::uint8_t*> (bytes), static_cast<const std::uint8_t*> (bytes) + count);
    m.push_back (sysExEnd);
    return Message (m.data(), static_cast<int> (m.size()));
}

//==============================================================================
// A MIDI file's meta events: FF, a type, a variable-length size, then its bytes.

bool Message::isMetaEvent() const noexcept { return data()[0] == metaStart; }
int Message::getMetaEventType() const noexcept { return size >= 2 && isMetaEvent() ? data()[1] : -1; }

int Message::getMetaEventLength() const noexcept
{
    if (! isMetaEvent()) return 0;
    const auto length = readVariableLengthValue (data() + 2, size - 2);
    return kf::largest (0, kf::smallest (length.value, size - 2 - length.bytesUsed));   // no more than there is
}

const std::uint8_t* Message::getMetaEventData() const noexcept
{
    return data() + 2 + readVariableLengthValue (data() + 2, size - 2).bytesUsed;
}

bool Message::isTrackMetaEvent() const noexcept      { return getMetaEventType() == 0x00; }
bool Message::isEndOfTrackMetaEvent() const noexcept { return getMetaEventType() == 0x2f; }
bool Message::isTextMetaEvent() const noexcept       { const int t = getMetaEventType(); return t >= 1 && t <= 15; }
bool Message::isTrackNameEvent() const noexcept      { return isMetaEvent() && data()[1] == 0x03; }
bool Message::isTempoMetaEvent() const noexcept      { return isMetaEvent() && data()[1] == 0x51; }
bool Message::isTimeSignatureMetaEvent() const noexcept { return isMetaEvent() && data()[1] == 0x58; }
bool Message::isKeySignatureMetaEvent() const noexcept  { return getMetaEventType() == 0x59; }
bool Message::isMidiChannelMetaEvent() const noexcept   { return isMetaEvent() && data()[1] == 0x20 && data()[2] == 1; }

// Its text as UTF-8, up to a nul if there is one.
String Message::getTextFromTextMetaEvent() const
{
    const auto* text = reinterpret_cast<const char*> (getMetaEventData());
    const int length = getMetaEventLength();
    const auto* nul = static_cast<const char*> (std::memchr (text, 0, static_cast<std::size_t> (kf::largest (length, 0))));
    return String::fromUTF8 (text, nul != nullptr ? static_cast<int> (nul - text) : length);
}

Message Message::textMetaEvent (int type, const String& text)
{
    const std::string& utf8 = text.toStdString();
    std::vector<std::uint8_t> m { metaStart, static_cast<std::uint8_t> (type) };
    appendVariableLength (m, utf8.size());
    m.insert (m.end(), utf8.begin(), utf8.end());
    return Message (m.data(), static_cast<int> (m.size()));
}

int Message::getMidiChannelMetaEventChannel() const noexcept { return data()[3] + 1; }
Message Message::midiChannelMetaEvent (int channel) noexcept { return { 0xff, 0x20, 0x01, kf::limit (0, 0xff, channel - 1) }; }

// Microseconds a quarter note, in three bytes.
double Message::getTempoSecondsPerQuarterNote() const noexcept
{
    if (! isTempoMetaEvent()) return 0.0;
    const auto* d = getMetaEventData();
    const unsigned int micro = (unsigned int) d[0] << 16 | (unsigned int) d[1] << 8 | d[2];
    return micro / 1000000.0;
}

Message Message::tempoMetaEvent (int micro) noexcept
{
    return { 0xff, 0x51, 0x03, (std::uint8_t) (micro >> 16), (std::uint8_t) (micro >> 8), (std::uint8_t) micro };
}

// A tick's length in seconds: by the tempo (or 120 BPM without one) for ticks a quarter note;
// for a time code format (negative: frames a second in the high byte, ticks a frame in the
// low), by the frame rate, 29 meaning 30 drop-frame and anything unknown 30.
double Message::getTempoMetaEventTickLength (short timeFormat) const noexcept
{
    if (timeFormat > 0)
        return (isTempoMetaEvent() ? getTempoSecondsPerQuarterNote() : 0.5) / timeFormat;

    double framesASecond = 30.0;
    switch ((-timeFormat) >> 8)
    {
        case 24: framesASecond = 24.0; break;
        case 25: framesASecond = 25.0; break;
        case 29: framesASecond = 30.0 * 1000.0 / 1001.0; break;
        default: break;
    }
    return (1.0 / framesASecond) / (timeFormat & 0xff);
}

// Its numerator, and its denominator as a power of two; 4/4 for any other message.
void Message::getTimeSignatureInfo (int& numerator, int& denominator) const noexcept
{
    numerator = denominator = 4;
    if (! isTimeSignatureMetaEvent()) return;
    const auto* d = getMetaEventData();
    numerator = d[0];
    denominator = 1 << d[1];
}

// The denominator's power of two rounded up; 24 clocks a click, eight 32nds a quarter... as
// written: 1 and 96.
Message Message::timeSignatureMetaEvent (int numerator, int denominator)
{
    int power = 0;
    while ((1 << power) < denominator) ++power;
    return { 0xff, 0x58, 0x04, numerator, power, 1, 96 };
}

// Sharps (positive) or flats (negative), then 0 for major, 1 for minor.
int Message::getKeySignatureNumberOfSharpsOrFlats() const noexcept { return static_cast<std::int8_t> (getMetaEventData()[0]); }
bool Message::isKeySignatureMajorKey() const noexcept { return getMetaEventData()[1] == 0; }
Message Message::keySignatureMetaEvent (int sharpsOrFlats, bool minor) { return { 0xff, 0x59, 0x02, sharpsOrFlats, minor ? 1 : 0 }; }

Message Message::endOfTrack() noexcept { return { 0xff, 0x2f, 0x00 }; }

//==============================================================================
// System common and real-time messages.

bool Message::isActiveSense() const noexcept  { return data()[0] == 0xfe; }
bool Message::isMidiStart() const noexcept    { return data()[0] == 0xfa; }
bool Message::isMidiContinue() const noexcept { return data()[0] == 0xfb; }
bool Message::isMidiStop() const noexcept     { return data()[0] == 0xfc; }
bool Message::isMidiClock() const noexcept    { return data()[0] == 0xf8; }
Message Message::midiStart() noexcept    { return Message (0xfa); }
Message Message::midiContinue() noexcept { return Message (0xfb); }
Message Message::midiStop() noexcept     { return Message (0xfc); }
Message Message::midiClock() noexcept    { return Message (0xf8); }

// In sixteenth notes, 14 bits, the low seven first.
bool Message::isSongPositionPointer() const noexcept { return data()[0] == 0xf2; }
int Message::getSongPositionPointerMidiBeat() const noexcept { return data()[1] | (data()[2] << 7); }
Message Message::songPositionPointer (int beats) noexcept { return { 0xf2, beats & 0x7f, (beats >> 7) & 0x7f }; }

// Which piece of the time code (high four bits) and its value (low four).
bool Message::isQuarterFrame() const noexcept { return data()[0] == 0xf1; }
int Message::getQuarterFrameSequenceNumber() const noexcept { return data()[1] >> 4; }
int Message::getQuarterFrameValue() const noexcept { return data()[1] & 0x0f; }
Message Message::quarterFrame (int sequence, int value) noexcept { return Message (0xf1, (sequence << 4) | value); }

// The universal real-time SysEx for a full time code frame: F0 7F id 01 01 (rate and
// hours) minutes seconds frames F7.
bool Message::isFullFrame() const noexcept
{
    const auto* d = data();
    return d[0] == 0xf0 && d[1] == 0x7f && size >= 10 && d[3] == 0x01 && d[4] == 0x01;
}

void Message::getFullFrameParameters (int& hours, int& minutes, int& seconds, int& frames, SmpteTimecodeType& type) const noexcept
{
    const auto* d = data();
    type = static_cast<SmpteTimecodeType> (d[5] >> 5);
    hours = d[5] & 0x1f;
    minutes = d[6];
    seconds = d[7];
    frames = d[8];
}

Message Message::fullFrame (int hours, int minutes, int seconds, int frames, SmpteTimecodeType type)
{
    return { 0xf0, 0x7f, 0x7f, 0x01, 0x01, (hours & 0x1f) | (type << 5), minutes, seconds, frames, 0xf7 };
}

// MIDI Machine Control: F0 7F id 06 command ... F7.
bool Message::isMidiMachineControlMessage() const noexcept
{
    const auto* d = data();
    return d[0] == 0xf0 && d[1] == 0x7f && d[3] == 0x06 && size > 5;
}

Message::MidiMachineControlCommand Message::getMidiMachineControlCommand() const noexcept
{
    return static_cast<MidiMachineControlCommand> (data()[4]);
}

Message Message::midiMachineControlCommand (MidiMachineControlCommand command) { return { 0xf0, 0x7f, 0, 6, command, 0xf7 }; }

// Its locate command: F0 7F id 06 44 06 01 hours minutes seconds frames subframes F7.
std::optional<Message::MidiMachineControlGoto> Message::getMidiMachineControlGoto() const noexcept
{
    const auto* d = data();
    const bool isGoto = size >= 12 && d[0] == 0xf0 && d[1] == 0x7f && d[3] == 0x06
                     && d[4] == 0x44 && d[5] == 0x06 && d[6] == 0x01;
    if (! isGoto) return std::nullopt;
    MidiMachineControlGoto g;
    g.deviceId = d[2];
    g.hours = static_cast<std::uint8_t> (d[7] % 24);
    g.minutes = d[8];
    g.seconds = d[9];
    g.frames = d[10];
    g.subframes = d[11];
    return g;
}

bool Message::isMidiMachineControlGoto (int& hours, int& minutes, int& seconds, int& frames) const noexcept
{
    const auto g = getMidiMachineControlGoto();
    if (! g) return false;
    hours = g->hours;
    minutes = g->minutes;
    seconds = g->seconds;
    frames = g->frames;
    return true;
}

Message Message::midiMachineControlGoto (MidiMachineControlGoto g)
{
    return { 0xf0, 0x7f, g.deviceId, 6, 0x44, 6, 1, g.hours, g.minutes, g.seconds, g.frames, g.subframes, 0xf7 };
}

Message Message::midiMachineControlGoto (int hours, int minutes, int seconds, int frames)
{
    MidiMachineControlGoto g;
    g.hours = (std::uint8_t) hours;
    g.minutes = (std::uint8_t) minutes;
    g.seconds = (std::uint8_t) seconds;
    g.frames = (std::uint8_t) frames;
    return midiMachineControlGoto (g);
}

//==============================================================================
// Notes and names.

String Message::getMidiNoteName (int note, bool sharps, bool withOctave, int octaveOfMiddleC)
{
    if (note < 0 || note > 127) return {};
    static const char* const withSharps[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* const withFlats[]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    String name ((sharps ? withSharps : withFlats)[note % 12]);
    if (withOctave) name << (note / 12 + octaveOfMiddleC - 5);   // middle C is note 60
    return name;
}

double Message::getMidiNoteInHertz (int note, double frequencyOfA) noexcept
{
    return frequencyOfA * std::pow (2.0, (note - 69) / 12.0);   // A above middle C is note 69
}

bool Message::isMidiNoteBlack (int note) noexcept
{
    switch (note % 12)
    {
        case 1: case 3: case 6: case 8: case 10: return true;
        default: return false;
    }
}

// The General MIDI level 1 sound set, by program (0 to 127).
const char* Message::getGMInstrumentName (int program)
{
    static const char* const sounds[128] =
    {
        // Piano
        "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honky-tonk Piano",
        "Electric Piano 1", "Electric Piano 2", "Harpsichord", "Clavinet",
        // Chromatic percussion
        "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone", "Tubular Bells", "Dulcimer",
        // Organ
        "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ", "Reed Organ", "Accordion", "Harmonica", "Tango Accordion",
        // Guitar
        "Acoustic Guitar (nylon)", "Acoustic Guitar (steel)", "Electric Guitar (jazz)", "Electric Guitar (clean)",
        "Electric Guitar (mute)", "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics",
        // Bass
        "Acoustic Bass", "Electric Bass (finger)", "Electric Bass (pick)", "Fretless Bass",
        "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2",
        // Strings
        "Violin", "Viola", "Cello", "Contrabass", "Tremolo Strings", "Pizzicato Strings", "Orchestral Harp", "Timpani",
        // Ensemble
        "String Ensemble 1", "String Ensemble 2", "SynthStrings 1", "SynthStrings 2",
        "Choir Aahs", "Voice Oohs", "Synth Voice", "Orchestra Hit",
        // Brass
        "Trumpet", "Trombone", "Tuba", "Muted Trumpet", "French Horn", "Brass Section", "SynthBrass 1", "SynthBrass 2",
        // Reed
        "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn", "Bassoon", "Clarinet",
        // Pipe
        "Piccolo", "Flute", "Recorder", "Pan Flute", "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina",
        // Synth lead
        "Lead 1 (square)", "Lead 2 (sawtooth)", "Lead 3 (calliope)", "Lead 4 (chiff)",
        "Lead 5 (charang)", "Lead 6 (voice)", "Lead 7 (fifths)", "Lead 8 (bass+lead)",
        // Synth pad
        "Pad 1 (new age)", "Pad 2 (warm)", "Pad 3 (polysynth)", "Pad 4 (choir)",
        "Pad 5 (bowed)", "Pad 6 (metallic)", "Pad 7 (halo)", "Pad 8 (sweep)",
        // Synth effects
        "FX 1 (rain)", "FX 2 (soundtrack)", "FX 3 (crystal)", "FX 4 (atmosphere)",
        "FX 5 (brightness)", "FX 6 (goblins)", "FX 7 (echoes)", "FX 8 (sci-fi)",
        // Ethnic
        "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bag pipe", "Fiddle", "Shanai",
        // Percussive
        "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal",
        // Sound effects
        "Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone Ring", "Helicopter", "Applause", "Gunshot"
    };
    return program >= 0 && program < 128 ? sounds[program] : nullptr;
}

// The sound set's sixteen families, eight programs each.
const char* Message::getGMInstrumentBankName (int family)
{
    static const char* const families[16] =
    {
        "Piano", "Chromatic Percussion", "Organ", "Guitar", "Bass", "Strings", "Ensemble", "Brass",
        "Reed", "Pipe", "Synth Lead", "Synth Pad", "Synth Effects", "Ethnic", "Percussive", "Sound Effects"
    };
    return family >= 0 && family < 16 ? families[family] : nullptr;
}

// General MIDI's percussion on channel 10, notes 35 to 81.
const char* Message::getRhythmInstrumentName (int note)
{
    static const char* const drums[47] =
    {
        "Acoustic Bass Drum", "Bass Drum 1", "Side Stick", "Acoustic Snare", "Hand Clap", "Electric Snare",
        "Low Floor Tom", "Closed Hi-Hat", "High Floor Tom", "Pedal Hi-Hat", "Low Tom", "Open Hi-Hat",
        "Low-Mid Tom", "Hi-Mid Tom", "Crash Cymbal 1", "High Tom", "Ride Cymbal 1", "Chinese Cymbal",
        "Ride Bell", "Tambourine", "Splash Cymbal", "Cowbell", "Crash Cymbal 2", "Vibraslap",
        "Ride Cymbal 2", "Hi Bongo", "Low Bongo", "Mute Hi Conga", "Open Hi Conga", "Low Conga",
        "High Timbale", "Low Timbale", "High Agogo", "Low Agogo", "Cabasa", "Maracas",
        "Short Whistle", "Long Whistle", "Short Guiro", "Long Guiro", "Claves", "Hi Wood Block",
        "Low Wood Block", "Mute Cuica", "Open Cuica", "Mute Triangle", "Open Triangle"
    };
    return note >= 35 && note <= 81 ? drums[note - 35] : nullptr;
}

// The controllers' names, as Kalibre has always shown them (nothing for those undefined).
const char* Message::getControllerName (int number)
{
    struct Named { int number; const char* name; };
    static const Named names[] =
    {
        { 0, "Bank Select" }, { 1, "Modulation Wheel (coarse)" }, { 2, "Breath controller (coarse)" },
        { 4, "Foot Pedal (coarse)" }, { 5, "Portamento Time (coarse)" }, { 6, "Data Entry (coarse)" },
        { 7, "Volume (coarse)" }, { 8, "Balance (coarse)" }, { 10, "Pan position (coarse)" },
        { 11, "Expression (coarse)" }, { 12, "Effect Control 1 (coarse)" }, { 13, "Effect Control 2 (coarse)" },
        { 16, "General Purpose Slider 1" }, { 17, "General Purpose Slider 2" },
        { 18, "General Purpose Slider 3" }, { 19, "General Purpose Slider 4" },
        { 32, "Bank Select (fine)" }, { 33, "Modulation Wheel (fine)" }, { 34, "Breath controller (fine)" },
        { 36, "Foot Pedal (fine)" }, { 37, "Portamento Time (fine)" }, { 38, "Data Entry (fine)" },
        { 39, "Volume (fine)" }, { 40, "Balance (fine)" }, { 42, "Pan position (fine)" },
        { 43, "Expression (fine)" }, { 44, "Effect Control 1 (fine)" }, { 45, "Effect Control 2 (fine)" },
        { 64, "Hold Pedal (on/off)" }, { 65, "Portamento (on/off)" }, { 66, "Sustenuto Pedal (on/off)" },
        { 67, "Soft Pedal (on/off)" }, { 68, "Legato Pedal (on/off)" }, { 69, "Hold 2 Pedal (on/off)" },
        { 70, "Sound Variation" }, { 71, "Sound Timbre" }, { 72, "Sound Release Time" },
        { 73, "Sound Attack Time" }, { 74, "Sound Brightness" }, { 75, "Sound Control 6" },
        { 76, "Sound Control 7" }, { 77, "Sound Control 8" }, { 78, "Sound Control 9" },
        { 79, "Sound Control 10" },
        { 80, "General Purpose Button 1 (on/off)" }, { 81, "General Purpose Button 2 (on/off)" },
        { 82, "General Purpose Button 3 (on/off)" }, { 83, "General Purpose Button 4 (on/off)" },
        { 91, "Reverb Level" }, { 92, "Tremolo Level" }, { 93, "Chorus Level" }, { 94, "Celeste Level" },
        { 95, "Phaser Level" }, { 96, "Data Button increment" }, { 97, "Data Button decrement" },
        { 98, "Non-registered Parameter (fine)" }, { 99, "Non-registered Parameter (coarse)" },
        { 100, "Registered Parameter (fine)" }, { 101, "Registered Parameter (coarse)" },
        { 120, "All Sound Off" }, { 121, "All Controllers Off" }, { 122, "Local Keyboard (on/off)" },
        { 123, "All Notes Off" }, { 124, "Omni Mode Off" }, { 125, "Omni Mode On" },
        { 126, "Mono Operation" }, { 127, "Poly Operation" }
    };
    for (const auto& n : names)
        if (n.number == number) return n.name;
    return nullptr;
}

} // namespace kf::midi
