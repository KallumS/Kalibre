/*
    kf::midi::Message - JUCE's MidiMessage's rules (juce_MidiMessage.cpp,
    JUCE 9.0.5), each kept as JUCE has it. docs/framework/midi-message.md.
*/

#include "MidiMessage.h"

#include "Maths.h"
#include "MidiBuffer.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

namespace kf::midi
{

namespace
{
    std::uint8_t initialByte (int type, int channel) noexcept
    {
        return (std::uint8_t) (type | kf::limit (0, 15, channel - 1));
    }

    std::uint8_t validVelocity (int v) noexcept
    {
        return (std::uint8_t) kf::limit (0, 127, v);
    }
}

//==============================================================================
std::uint8_t Message::floatValueToMidiByte (float v) noexcept
{
    return validVelocity (kf::roundToInt (v * 127.0f));
}

std::uint16_t Message::pitchbendToPitchwheelPos (float pitchbend, float range) noexcept
{
    // JUCE's jmap: start + (value - sourceStart) * (targetEnd - targetStart) / (sourceEnd - sourceStart).
    const auto map = [] (float v, float s0, float s1, float t0, float t1) { return t0 + (t1 - t0) * (v - s0) / (s1 - s0); };
    return static_cast<std::uint16_t> (pitchbend > 0.0f ? map (pitchbend, 0.0f, range, 8192.0f, 16383.0f)
                                                        : map (pitchbend, -range, 0.0f, 0.0f, 8192.0f));
}

Message::VariableLengthValue Message::readVariableLengthValue (const std::uint8_t* d, int maxBytesToUse) noexcept
{
    const auto v = readVariableLength (d, maxBytesToUse);
    return v.bytesUsed > 0 ? VariableLengthValue (v.value, v.bytesUsed) : VariableLengthValue();
}

int Message::getMessageLengthFromFirstByte (std::uint8_t firstByte) noexcept
{
    return lengthFromFirstByte (firstByte);
}

//==============================================================================
std::uint8_t* Message::allocate (int bytes)
{
    release();
    size = bytes;
    std::memset (inlined, 0, sizeof (inlined));

    if (bytes > inlineBytes)
    {
        heap = static_cast<std::uint8_t*> (std::malloc ((std::size_t) bytes));
        if (heap == nullptr)
        {
            size = 0;
            throw std::bad_alloc();
        }
        return heap;
    }

    return inlined;
}

void Message::release() noexcept
{
    if (onHeap())
        std::free (heap);
    heap = nullptr;
    size = 0;
}

void Message::assign (const std::uint8_t* bytes, int numBytes)
{
    std::memcpy (allocate (numBytes), bytes, (std::size_t) numBytes);
}

Message::Message() noexcept
{
    size = 2;
    inlined[0] = 0xf0;
    inlined[1] = 0xf7;
}

Message::Message (const void* d, int dataSize, double t) : timeStamp (t)
{
    assign (static_cast<const std::uint8_t*> (d), dataSize);
}

Message::Message (int byte1, double t) noexcept : timeStamp (t), size (1)
{
    inlined[0] = (std::uint8_t) byte1;
}

Message::Message (int byte1, int byte2, double t) noexcept : timeStamp (t), size (2)
{
    inlined[0] = (std::uint8_t) byte1;
    inlined[1] = (std::uint8_t) byte2;
}

Message::Message (int byte1, int byte2, int byte3, double t) noexcept : timeStamp (t), size (3)
{
    inlined[0] = (std::uint8_t) byte1;
    inlined[1] = (std::uint8_t) byte2;
    inlined[2] = (std::uint8_t) byte3;
}

Message::Message (const Message& other) : timeStamp (other.timeStamp)
{
    assign (other.data(), other.size);
}

Message::Message (const Message& other, double newTimeStamp) : timeStamp (newTimeStamp)
{
    assign (other.data(), other.size);
}

Message::Message (Message&& other) noexcept : heap (other.heap), timeStamp (other.timeStamp), size (other.size)
{
    std::memcpy (inlined, other.inlined, sizeof (inlined));
    other.heap = nullptr;
    other.size = 0;
}

Message& Message::operator= (const Message& other)
{
    if (this != &other)
    {
        // Made first, so a failed allocation leaves this one as it was (as JUCE's).
        std::vector<std::uint8_t> copy (other.data(), other.data() + other.size);
        assign (copy.data(), (int) copy.size());
        timeStamp = other.timeStamp;
    }
    return *this;
}

Message& Message::operator= (Message&& other) noexcept
{
    if (this != &other)
    {
        release();
        std::memcpy (inlined, other.inlined, sizeof (inlined));
        heap = other.heap;
        size = other.size;
        timeStamp = other.timeStamp;
        other.heap = nullptr;
        other.size = 0;
    }
    return *this;
}

Message::~Message() noexcept
{
    release();
}

Message::Message (const void* srcData, int sz, int& numBytesUsed, std::uint8_t lastStatusByte,
                  double t, bool sysexHasEmbeddedLength)
    : timeStamp (t)
{
    auto src = static_cast<const std::uint8_t*> (srcData);
    auto byte = (unsigned int) *src;

    if (byte < 0x80)
    {
        byte = (unsigned int) lastStatusByte;
        numBytesUsed = -1;
    }
    else
    {
        numBytesUsed = 0;
        --sz;
        ++src;
    }

    if (byte < 0x80)
    {
        size = 0;
        return;
    }

    if (byte == 0xf0)
    {
        auto d = src;
        bool haveReadAllLengthBytes = ! sysexHasEmbeddedLength;
        int numVariableLengthSysexBytes = 0;

        while (d < src + sz)
        {
            if (*d >= 0x80)
            {
                if (*d == 0xf7)
                {
                    ++d;
                    break;
                }

                if (haveReadAllLengthBytes)
                    break;

                ++numVariableLengthSysexBytes;
            }
            else if (! haveReadAllLengthBytes)
            {
                haveReadAllLengthBytes = true;
                ++numVariableLengthSysexBytes;
            }

            ++d;
        }

        src += numVariableLengthSysexBytes;
        const int total = 1 + (int) (d - src);
        auto dest = allocate (total);
        *dest = (std::uint8_t) byte;
        std::memcpy (dest + 1, src, (std::size_t) (total - 1));
        numBytesUsed += numVariableLengthSysexBytes + total;
    }
    else if (byte == 0xff)
    {
        const auto bytesLeft = readVariableLengthValue (src + 1, sz - 1);
        const int total = std::min (sz + 1, bytesLeft.bytesUsed + 2 + bytesLeft.value);
        auto dest = allocate (total);
        *dest = (std::uint8_t) byte;
        std::memcpy (dest + 1, src, (std::size_t) total - 1);
        numBytesUsed += total;
    }
    else
    {
        size = getMessageLengthFromFirstByte ((std::uint8_t) byte);
        inlined[0] = (std::uint8_t) byte;

        if (size > 1)
        {
            inlined[1] = sz > 0 ? src[0] : 0;
            if (size > 2)
                inlined[2] = sz > 1 ? src[1] : 0;
        }

        numBytesUsed += std::min (size, sz + 1);
    }
}

//==============================================================================
String Message::getDescription() const
{
    const auto channel = " Channel " + String (getChannel());

    if (isNoteOn())          return "Note on "  + getMidiNoteName (getNoteNumber(), true, true, 3) + " Velocity " + String ((int) getVelocity()) + channel;
    if (isNoteOff())         return "Note off " + getMidiNoteName (getNoteNumber(), true, true, 3) + " Velocity " + String ((int) getVelocity()) + channel;
    if (isProgramChange())   return "Program change " + String (getProgramChangeNumber()) + channel;
    if (isPitchWheel())      return "Pitch wheel " + String (getPitchWheelValue()) + channel;
    if (isAftertouch())      return "Aftertouch " + getMidiNoteName (getNoteNumber(), true, true, 3) + ": " + String (getAfterTouchValue()) + channel;
    if (isChannelPressure()) return "Channel pressure " + String (getChannelPressureValue()) + channel;
    if (isAllNotesOff())     return "All notes off" + channel;
    if (isAllSoundOff())     return "All sound off" + channel;
    if (isMetaEvent())       return "Meta event";

    if (isController())
    {
        String name (getControllerName (getControllerNumber()));
        if (name.isEmpty())
            name = String (getControllerNumber());
        return "Controller " + name + ": " + String (getControllerValue()) + channel;
    }

    // JUCE's String::toHexString (data, size): two lower-case digits a byte, a space between.
    static const char digits[] = "0123456789abcdef";
    std::string hex;
    for (int i = 0; i < size; ++i)
    {
        if (i > 0) hex += ' ';
        hex += digits[data()[i] >> 4];
        hex += digits[data()[i] & 15];
    }
    return String (std::move (hex));
}

Message Message::withTimeStamp (double newTimestamp) const
{
    return { *this, newTimestamp };
}

int Message::getChannel() const noexcept
{
    const auto d = data();
    return (d[0] & 0xf0) != 0xf0 ? (d[0] & 0xf) + 1 : 0;
}

bool Message::isForChannel (int channel) const noexcept
{
    const auto d = data();
    return ((d[0] & 0xf) == channel - 1) && ((d[0] & 0xf0) != 0xf0);
}

void Message::setChannel (int channel) noexcept
{
    const auto d = data();
    if ((d[0] & 0xf0) != (std::uint8_t) 0xf0)
        d[0] = (std::uint8_t) ((d[0] & (std::uint8_t) 0xf0) | (std::uint8_t) (channel - 1));
}

bool Message::isNoteOn (bool returnTrueForVelocity0) const noexcept
{
    const auto d = data();
    return ((d[0] & 0xf0) == 0x90) && (returnTrueForVelocity0 || d[2] != 0);
}

bool Message::isNoteOff (bool returnTrueForNoteOnVelocity0) const noexcept
{
    const auto d = data();
    return ((d[0] & 0xf0) == 0x80) || (returnTrueForNoteOnVelocity0 && (d[2] == 0) && ((d[0] & 0xf0) == 0x90));
}

bool Message::isNoteOnOrOff() const noexcept
{
    const auto d = data()[0] & 0xf0;
    return d == 0x90 || d == 0x80;
}

int Message::getNoteNumber() const noexcept { return data()[1]; }

void Message::setNoteNumber (int newNoteNumber) noexcept
{
    if (isNoteOnOrOff() || isAftertouch())
        data()[1] = (std::uint8_t) (newNoteNumber & 127);
}

std::uint8_t Message::getVelocity() const noexcept { return isNoteOnOrOff() ? data()[2] : 0; }
float Message::getFloatVelocity() const noexcept { return getVelocity() * (1.0f / 127.0f); }

void Message::setVelocity (float newVelocity) noexcept
{
    if (isNoteOnOrOff())
        data()[2] = floatValueToMidiByte (newVelocity);
}

void Message::multiplyVelocity (float scaleFactor) noexcept
{
    if (isNoteOnOrOff())
        data()[2] = validVelocity (kf::roundToInt (scaleFactor * data()[2]));
}

bool Message::isAftertouch() const noexcept { return (data()[0] & 0xf0) == 0xa0; }
int Message::getAfterTouchValue() const noexcept { return data()[2]; }

Message Message::aftertouchChange (int channel, int noteNum, int value) noexcept
{
    return Message (initialByte (0xa0, channel), noteNum & 0x7f, value & 0x7f);
}

bool Message::isChannelPressure() const noexcept { return (data()[0] & 0xf0) == 0xd0; }
int Message::getChannelPressureValue() const noexcept { return data()[1]; }

Message Message::channelPressureChange (int channel, int pressure) noexcept
{
    return Message (initialByte (0xd0, channel), pressure & 0x7f);
}

bool Message::isSustainPedalOn() const noexcept    { return isControllerOfType (0x40) && data()[2] >= 64; }
bool Message::isSustainPedalOff() const noexcept   { return isControllerOfType (0x40) && data()[2] <  64; }
bool Message::isSostenutoPedalOn() const noexcept  { return isControllerOfType (0x42) && data()[2] >= 64; }
bool Message::isSostenutoPedalOff() const noexcept { return isControllerOfType (0x42) && data()[2] <  64; }
bool Message::isSoftPedalOn() const noexcept       { return isControllerOfType (0x43) && data()[2] >= 64; }
bool Message::isSoftPedalOff() const noexcept      { return isControllerOfType (0x43) && data()[2] <  64; }

bool Message::isProgramChange() const noexcept { return (data()[0] & 0xf0) == 0xc0; }
int Message::getProgramChangeNumber() const noexcept { return data()[1]; }

Message Message::programChange (int channel, int programNumber) noexcept
{
    return Message (initialByte (0xc0, channel), programNumber & 0x7f);
}

bool Message::isPitchWheel() const noexcept { return (data()[0] & 0xf0) == 0xe0; }
int Message::getPitchWheelValue() const noexcept { return data()[1] | (data()[2] << 7); }

Message Message::pitchWheel (int channel, int position) noexcept
{
    return Message (initialByte (0xe0, channel), position & 127, (position >> 7) & 127);
}

bool Message::isController() const noexcept { return (data()[0] & 0xf0) == 0xb0; }

bool Message::isControllerOfType (int controllerType) const noexcept
{
    const auto d = data();
    return (d[0] & 0xf0) == 0xb0 && d[1] == controllerType;
}

int Message::getControllerNumber() const noexcept { return data()[1]; }
int Message::getControllerValue() const noexcept { return data()[2]; }

Message Message::controllerEvent (int channel, int controllerType, int value) noexcept
{
    return Message (initialByte (0xb0, channel), controllerType & 127, value & 127);
}

Message Message::noteOn (int channel, int noteNumber, std::uint8_t velocity) noexcept
{
    return Message (initialByte (0x90, channel), noteNumber & 127, validVelocity (velocity));
}

Message Message::noteOn (int channel, int noteNumber, float velocity) noexcept
{
    return noteOn (channel, noteNumber, floatValueToMidiByte (velocity));
}

Message Message::noteOff (int channel, int noteNumber, std::uint8_t velocity) noexcept
{
    return Message (initialByte (0x80, channel), noteNumber & 127, validVelocity (velocity));
}

Message Message::noteOff (int channel, int noteNumber, float velocity) noexcept
{
    return noteOff (channel, noteNumber, floatValueToMidiByte (velocity));
}

Message Message::noteOff (int channel, int noteNumber) noexcept
{
    return Message (initialByte (0x80, channel), noteNumber & 127, 0);
}

Message Message::allNotesOff (int channel) noexcept { return controllerEvent (channel, 123, 0); }
Message Message::allSoundOff (int channel) noexcept { return controllerEvent (channel, 120, 0); }
Message Message::allControllersOff (int channel) noexcept { return controllerEvent (channel, 121, 0); }

bool Message::isAllNotesOff() const noexcept
{
    const auto d = data();
    return (d[0] & 0xf0) == 0xb0 && d[1] == 123;
}

bool Message::isAllSoundOff() const noexcept
{
    const auto d = data();
    return d[1] == 120 && (d[0] & 0xf0) == 0xb0;
}

bool Message::isResetAllControllers() const noexcept
{
    const auto d = data();
    return (d[0] & 0xf0) == 0xb0 && d[1] == 121;
}

Message Message::masterVolume (float volume)
{
    const auto vol = kf::limit (0, 0x3fff, kf::roundToInt (volume * 0x4000));
    return { 0xf0, 0x7f, 0x7f, 0x04, 0x01, vol & 0x7f, vol >> 7, 0xf7 };
}

//==============================================================================
bool Message::isSysEx() const noexcept { return *data() == 0xf0; }

Message Message::createSysExMessage (const void* sysexData, int dataSize)
{
    std::vector<std::uint8_t> m ((std::size_t) dataSize + 2);
    m[0] = 0xf0;
    std::memcpy (m.data() + 1, sysexData, (std::size_t) dataSize);
    m[(std::size_t) dataSize + 1] = 0xf7;
    return Message (m.data(), dataSize + 2);
}

const std::uint8_t* Message::getSysExData() const noexcept { return isSysEx() ? data() + 1 : nullptr; }
int Message::getSysExDataSize() const noexcept { return isSysEx() ? size - 2 : 0; }

//==============================================================================
bool Message::isMetaEvent() const noexcept   { return *data() == 0xff; }
bool Message::isActiveSense() const noexcept { return *data() == 0xfe; }

int Message::getMetaEventType() const noexcept
{
    return (size < 2 || *data() != 0xff) ? -1 : data()[1];
}

int Message::getMetaEventLength() const noexcept
{
    if (*data() == 0xff)
    {
        const auto var = readVariableLengthValue (data() + 2, size - 2);
        return std::max (0, std::min (size - 2 - var.bytesUsed, var.value));
    }
    return 0;
}

const std::uint8_t* Message::getMetaEventData() const noexcept
{
    const auto d = data() + 2;
    return d + readVariableLengthValue (d, size - 2).bytesUsed;
}

bool Message::isTrackMetaEvent() const noexcept      { return getMetaEventType() == 0; }
bool Message::isEndOfTrackMetaEvent() const noexcept { return getMetaEventType() == 47; }

bool Message::isTextMetaEvent() const noexcept
{
    const auto t = getMetaEventType();
    return t > 0 && t < 16;
}

String Message::getTextFromTextMetaEvent() const
{
    const auto text = reinterpret_cast<const char*> (getMetaEventData());
    const auto length = getMetaEventLength();
    // JUCE's String from a UTF-8 range stops at a 0 byte, as its text ends there.
    int n = 0;
    while (n < length && text[n] != 0)
        ++n;
    return String::fromUTF8 (text, n);
}

Message Message::textMetaEvent (int type, const String& text)
{
    const auto& utf8 = text.toStdString();
    const std::size_t textSize = utf8.size();

    std::uint8_t header[8];
    std::size_t n = sizeof (header);

    header[--n] = (std::uint8_t) (textSize & 0x7f);
    for (std::size_t i = textSize; (i >>= 7) != 0;)
        header[--n] = (std::uint8_t) ((i & 0x7f) | 0x80);
    header[--n] = (std::uint8_t) type;
    header[--n] = 0xff;

    std::vector<std::uint8_t> all (header + n, header + sizeof (header));
    all.insert (all.end(), utf8.begin(), utf8.end());
    return Message (all.data(), (int) all.size());
}

bool Message::isTrackNameEvent() const noexcept       { const auto d = data(); return d[1] == 3    && *d == 0xff; }
bool Message::isTempoMetaEvent() const noexcept       { const auto d = data(); return d[1] == 81   && *d == 0xff; }
bool Message::isMidiChannelMetaEvent() const noexcept { const auto d = data(); return d[1] == 0x20 && *d == 0xff && d[2] == 1; }

int Message::getMidiChannelMetaEventChannel() const noexcept { return data()[3] + 1; }

double Message::getTempoSecondsPerQuarterNote() const noexcept
{
    if (! isTempoMetaEvent())
        return 0.0;

    const auto d = getMetaEventData();
    return (((unsigned int) d[0] << 16) | ((unsigned int) d[1] << 8) | d[2]) / 1000000.0;
}

double Message::getTempoMetaEventTickLength (short timeFormat) const noexcept
{
    if (timeFormat > 0)
    {
        if (! isTempoMetaEvent())
            return 0.5 / timeFormat;
        return getTempoSecondsPerQuarterNote() / timeFormat;
    }

    const int frameCode = (-timeFormat) >> 8;
    double framesPerSecond;

    switch (frameCode)
    {
        case 24: framesPerSecond = 24.0; break;
        case 25: framesPerSecond = 25.0; break;
        case 29: framesPerSecond = 30.0 * 1000.0 / 1001.0; break;
        case 30: framesPerSecond = 30.0; break;
        default: framesPerSecond = 30.0; break;
    }

    return (1.0 / framesPerSecond) / (timeFormat & 0xff);
}

Message Message::tempoMetaEvent (int microsecondsPerQuarterNote) noexcept
{
    return { 0xff, 81, 3,
             (std::uint8_t) (microsecondsPerQuarterNote >> 16),
             (std::uint8_t) (microsecondsPerQuarterNote >> 8),
             (std::uint8_t) microsecondsPerQuarterNote };
}

bool Message::isTimeSignatureMetaEvent() const noexcept
{
    const auto d = data();
    return d[1] == 0x58 && *d == (std::uint8_t) 0xff;
}

void Message::getTimeSignatureInfo (int& numerator, int& denominator) const noexcept
{
    if (isTimeSignatureMetaEvent())
    {
        const auto d = getMetaEventData();
        numerator = d[0];
        denominator = 1 << d[1];
    }
    else
    {
        numerator = 4;
        denominator = 4;
    }
}

Message Message::timeSignatureMetaEvent (int numerator, int denominator)
{
    int n = 1, powerOfTwo = 0;
    while (n < denominator)
    {
        n <<= 1;
        ++powerOfTwo;
    }
    return { 0xff, 0x58, 0x04, numerator, powerOfTwo, 1, 96 };
}

Message Message::midiChannelMetaEvent (int channel) noexcept
{
    return { 0xff, 0x20, 0x01, kf::limit (0, 0xff, channel - 1) };
}

bool Message::isKeySignatureMetaEvent() const noexcept { return getMetaEventType() == 0x59; }
int Message::getKeySignatureNumberOfSharpsOrFlats() const noexcept { return (int) (std::int8_t) getMetaEventData()[0]; }
bool Message::isKeySignatureMajorKey() const noexcept { return getMetaEventData()[1] == 0; }

Message Message::keySignatureMetaEvent (int numberOfSharpsOrFlats, bool isMinorKey)
{
    return { 0xff, 0x59, 0x02, numberOfSharpsOrFlats, isMinorKey ? 1 : 0 };
}

Message Message::endOfTrack() noexcept { return { 0xff, 0x2f, 0x00 }; }

//==============================================================================
bool Message::isSongPositionPointer() const noexcept { return *data() == 0xf2; }
int Message::getSongPositionPointerMidiBeat() const noexcept { return data()[1] | (data()[2] << 7); }

Message Message::songPositionPointer (int positionInMidiBeats) noexcept
{
    return { 0xf2, positionInMidiBeats & 127, (positionInMidiBeats >> 7) & 127 };
}

bool Message::isMidiStart() const noexcept    { return *data() == 0xfa; }
Message Message::midiStart() noexcept         { return Message (0xfa); }
bool Message::isMidiContinue() const noexcept { return *data() == 0xfb; }
Message Message::midiContinue() noexcept      { return Message (0xfb); }
bool Message::isMidiStop() const noexcept     { return *data() == 0xfc; }
Message Message::midiStop() noexcept          { return Message (0xfc); }
bool Message::isMidiClock() const noexcept    { return *data() == 0xf8; }
Message Message::midiClock() noexcept         { return Message (0xf8); }

bool Message::isQuarterFrame() const noexcept { return *data() == 0xf1; }
int Message::getQuarterFrameSequenceNumber() const noexcept { return ((int) data()[1]) >> 4; }
int Message::getQuarterFrameValue() const noexcept { return ((int) data()[1]) & 0x0f; }

Message Message::quarterFrame (int sequenceNumber, int value) noexcept
{
    return Message (0xf1, (sequenceNumber << 4) | value);
}

bool Message::isFullFrame() const noexcept
{
    const auto d = data();
    return d[0] == 0xf0 && d[1] == 0x7f && size >= 10 && d[3] == 0x01 && d[4] == 0x01;
}

void Message::getFullFrameParameters (int& hours, int& minutes, int& seconds, int& frames,
                                      SmpteTimecodeType& timecodeType) const noexcept
{
    const auto d = data();
    timecodeType = (SmpteTimecodeType) (d[5] >> 5);
    hours   = d[5] & 0x1f;
    minutes = d[6];
    seconds = d[7];
    frames  = d[8];
}

Message Message::fullFrame (int hours, int minutes, int seconds, int frames, SmpteTimecodeType timecodeType)
{
    return { 0xf0, 0x7f, 0x7f, 0x01, 0x01, (hours & 0x01f) | (timecodeType << 5), minutes, seconds, frames, 0xf7 };
}

bool Message::isMidiMachineControlMessage() const noexcept
{
    const auto d = data();
    return d[0] == 0xf0 && d[1] == 0x7f && d[3] == 0x06 && size > 5;
}

Message::MidiMachineControlCommand Message::getMidiMachineControlCommand() const noexcept
{
    return (MidiMachineControlCommand) data()[4];
}

Message Message::midiMachineControlCommand (MidiMachineControlCommand command)
{
    return { 0xf0, 0x7f, 0, 6, command, 0xf7 };
}

bool Message::isMidiMachineControlGoto (int& hours, int& minutes, int& seconds, int& frames) const noexcept
{
    const auto opt = getMidiMachineControlGoto();
    if (! opt.has_value())
        return false;

    hours = opt->hours;
    minutes = opt->minutes;
    seconds = opt->seconds;
    frames = opt->frames;
    return true;
}

std::optional<Message::MidiMachineControlGoto> Message::getMidiMachineControlGoto() const noexcept
{
    const auto d = data();

    if (size >= 12 && d[0] == 0xf0 && d[1] == 0x7f && d[3] == 0x06 && d[4] == 0x44 && d[5] == 0x06 && d[6] == 0x01)
    {
        MidiMachineControlGoto g;
        g.deviceId = d[2];
        g.hours = (std::uint8_t) (d[7] % 24);
        g.minutes = d[8];
        g.seconds = d[9];
        g.frames = d[10];
        g.subframes = d[11];
        return g;
    }

    return {};
}

Message Message::midiMachineControlGoto (int hours, int minutes, int seconds, int frames)
{
    MidiMachineControlGoto x {};
    x.hours = (std::uint8_t) hours;
    x.minutes = (std::uint8_t) minutes;
    x.seconds = (std::uint8_t) seconds;
    x.frames = (std::uint8_t) frames;
    return midiMachineControlGoto (x);
}

Message Message::midiMachineControlGoto (MidiMachineControlGoto x)
{
    return { 0xf0, 0x7f, x.deviceId, 6, 0x44, 6, 1, x.hours, x.minutes, x.seconds, x.frames, x.subframes, 0xf7 };
}

//==============================================================================
String Message::getMidiNoteName (int note, bool useSharps, bool includeOctaveNumber, int octaveNumForMiddleC)
{
    static const char* const sharpNoteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* const flatNoteNames[]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };

    if (note < 0 || note >= 128)
        return {};

    String s (useSharps ? sharpNoteNames[note % 12] : flatNoteNames[note % 12]);
    if (includeOctaveNumber)
        s << (note / 12 + (octaveNumForMiddleC - 5));
    return s;
}

double Message::getMidiNoteInHertz (int noteNumber, double frequencyOfA) noexcept
{
    return frequencyOfA * std::pow (2.0, (noteNumber - 69) / 12.0);
}

bool Message::isMidiNoteBlack (int noteNumber) noexcept
{
    return ((1 << (noteNumber % 12)) & 0x054a) != 0;
}

const char* Message::getGMInstrumentName (int n)
{
    static const char* names[] =
    {
        "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honky-tonk Piano",
        "Electric Piano 1", "Electric Piano 2", "Harpsichord", "Clavinet",
        "Celesta", "Glockenspiel", "Music Box", "Vibraphone",
        "Marimba", "Xylophone", "Tubular Bells", "Dulcimer",
        "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ",
        "Reed Organ", "Accordion", "Harmonica", "Tango Accordion",
        "Acoustic Guitar (nylon)", "Acoustic Guitar (steel)", "Electric Guitar (jazz)", "Electric Guitar (clean)",
        "Electric Guitar (mute)", "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics",
        "Acoustic Bass", "Electric Bass (finger)", "Electric Bass (pick)", "Fretless Bass",
        "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2",
        "Violin", "Viola", "Cello", "Contrabass",
        "Tremolo Strings", "Pizzicato Strings", "Orchestral Harp", "Timpani",
        "String Ensemble 1", "String Ensemble 2", "SynthStrings 1", "SynthStrings 2",
        "Choir Aahs", "Voice Oohs", "Synth Voice", "Orchestra Hit",
        "Trumpet", "Trombone", "Tuba", "Muted Trumpet",
        "French Horn", "Brass Section", "SynthBrass 1", "SynthBrass 2",
        "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax",
        "Oboe", "English Horn", "Bassoon", "Clarinet",
        "Piccolo", "Flute", "Recorder", "Pan Flute",
        "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina",
        "Lead 1 (square)", "Lead 2 (sawtooth)", "Lead 3 (calliope)", "Lead 4 (chiff)",
        "Lead 5 (charang)", "Lead 6 (voice)", "Lead 7 (fifths)", "Lead 8 (bass+lead)",
        "Pad 1 (new age)", "Pad 2 (warm)", "Pad 3 (polysynth)", "Pad 4 (choir)",
        "Pad 5 (bowed)", "Pad 6 (metallic)", "Pad 7 (halo)", "Pad 8 (sweep)",
        "FX 1 (rain)", "FX 2 (soundtrack)", "FX 3 (crystal)", "FX 4 (atmosphere)",
        "FX 5 (brightness)", "FX 6 (goblins)", "FX 7 (echoes)", "FX 8 (sci-fi)",
        "Sitar", "Banjo", "Shamisen", "Koto",
        "Kalimba", "Bag pipe", "Fiddle", "Shanai",
        "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock",
        "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal",
        "Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet",
        "Telephone Ring", "Helicopter", "Applause", "Gunshot"
    };
    return n >= 0 && n < (int) (sizeof (names) / sizeof (names[0])) ? names[n] : nullptr;
}

const char* Message::getGMInstrumentBankName (int n)
{
    static const char* names[] =
    {
        "Piano", "Chromatic Percussion", "Organ", "Guitar",
        "Bass", "Strings", "Ensemble", "Brass",
        "Reed", "Pipe", "Synth Lead", "Synth Pad",
        "Synth Effects", "Ethnic", "Percussive", "Sound Effects"
    };
    return n >= 0 && n < (int) (sizeof (names) / sizeof (names[0])) ? names[n] : nullptr;
}

const char* Message::getRhythmInstrumentName (int n)
{
    static const char* names[] =
    {
        "Acoustic Bass Drum", "Bass Drum 1", "Side Stick", "Acoustic Snare",
        "Hand Clap", "Electric Snare", "Low Floor Tom", "Closed Hi-Hat",
        "High Floor Tom", "Pedal Hi-Hat", "Low Tom", "Open Hi-Hat",
        "Low-Mid Tom", "Hi-Mid Tom", "Crash Cymbal 1", "High Tom",
        "Ride Cymbal 1", "Chinese Cymbal", "Ride Bell", "Tambourine",
        "Splash Cymbal", "Cowbell", "Crash Cymbal 2", "Vibraslap",
        "Ride Cymbal 2", "Hi Bongo", "Low Bongo", "Mute Hi Conga",
        "Open Hi Conga", "Low Conga", "High Timbale", "Low Timbale",
        "High Agogo", "Low Agogo", "Cabasa", "Maracas",
        "Short Whistle", "Long Whistle", "Short Guiro", "Long Guiro",
        "Claves", "Hi Wood Block", "Low Wood Block", "Mute Cuica",
        "Open Cuica", "Mute Triangle", "Open Triangle"
    };
    return (n >= 35 && n <= 81) ? names[n - 35] : nullptr;
}

const char* Message::getControllerName (int n)
{
    static const char* names[] =
    {
        "Bank Select", "Modulation Wheel (coarse)", "Breath controller (coarse)",
        nullptr,
        "Foot Pedal (coarse)", "Portamento Time (coarse)", "Data Entry (coarse)",
        "Volume (coarse)", "Balance (coarse)",
        nullptr,
        "Pan position (coarse)", "Expression (coarse)", "Effect Control 1 (coarse)",
        "Effect Control 2 (coarse)",
        nullptr, nullptr,
        "General Purpose Slider 1", "General Purpose Slider 2",
        "General Purpose Slider 3", "General Purpose Slider 4",
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        "Bank Select (fine)", "Modulation Wheel (fine)", "Breath controller (fine)",
        nullptr,
        "Foot Pedal (fine)", "Portamento Time (fine)", "Data Entry (fine)", "Volume (fine)",
        "Balance (fine)", nullptr, "Pan position (fine)", "Expression (fine)",
        "Effect Control 1 (fine)", "Effect Control 2 (fine)",
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        "Hold Pedal (on/off)", "Portamento (on/off)", "Sustenuto Pedal (on/off)", "Soft Pedal (on/off)",
        "Legato Pedal (on/off)", "Hold 2 Pedal (on/off)", "Sound Variation", "Sound Timbre",
        "Sound Release Time", "Sound Attack Time", "Sound Brightness", "Sound Control 6",
        "Sound Control 7", "Sound Control 8", "Sound Control 9", "Sound Control 10",
        "General Purpose Button 1 (on/off)", "General Purpose Button 2 (on/off)",
        "General Purpose Button 3 (on/off)", "General Purpose Button 4 (on/off)",
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        "Reverb Level", "Tremolo Level", "Chorus Level", "Celeste Level",
        "Phaser Level", "Data Button increment", "Data Button decrement", "Non-registered Parameter (fine)",
        "Non-registered Parameter (coarse)", "Registered Parameter (fine)", "Registered Parameter (coarse)",
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
        "All Sound Off", "All Controllers Off", "Local Keyboard (on/off)", "All Notes Off",
        "Omni Mode Off", "Omni Mode On", "Mono Operation", "Poly Operation"
    };
    return n >= 0 && n < (int) (sizeof (names) / sizeof (names[0])) ? names[n] : nullptr;
}

} // namespace kf::midi
