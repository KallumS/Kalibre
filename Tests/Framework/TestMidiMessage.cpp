// kf::midi::Message (decision 0199, layer 7, piece 5a): it behaves as JUCE's MidiMessage did.
// Its byte-for-byte match with JUCE's own, on every maker and question, is proved in the
// app's tests (Tests/App/TestOwnSoundTypes.cpp).
#include "Check.h"
#include "MidiMessage.h"

#include <string>
#include <vector>

using kf::midi::Message;

namespace
{
std::string hex (const Message& m)
{
    return m.getDescription().toStdString();
}
}

TEST ("midi message (0199, layer 7): makers keep the channel to 1..16 and the velocity to 0..127, a float velocity rounded halves to even")
{
    CHECK_EQ (hex (Message::noteOn (0, 60, (std::uint8_t) 200)), std::string ("Note on C3 Velocity 127 Channel 1"));
    CHECK_EQ (hex (Message::noteOn (40, 61, 0.5f)), std::string ("Note on C#3 Velocity 64 Channel 16"));
    CHECK_EQ ((int) Message::floatValueToMidiByte (0.5f / 127.0f), 0);    // 0.5: to even
    CHECK_EQ ((int) Message::floatValueToMidiByte (1.5f / 127.0f), 2);
    CHECK_EQ (hex (Message::controllerEvent (2, 7, 100)), std::string ("Controller Volume (coarse): 100 Channel 2"));
    CHECK_EQ (hex (Message::controllerEvent (2, 3, 1)), std::string ("Controller 3: 1 Channel 2"));
    CHECK_EQ (hex (Message::midiClock()), std::string ("f8"));
    CHECK_EQ (Message::pitchWheel (1, 9000).getPitchWheelValue(), 9000);
}

TEST ("midi message (0199, layer 7): a note on at velocity 0 is a note off unless asked; set and multiply keep 0..127")
{
    auto m = Message::noteOn (1, 60, (std::uint8_t) 0);
    CHECK (! m.isNoteOn());
    CHECK (m.isNoteOn (true));
    CHECK (m.isNoteOff());
    CHECK (! m.isNoteOff (false));
    m.setVelocity (0.8f);
    CHECK_EQ ((int) m.getVelocity(), 102);
    m.multiplyVelocity (2.0f);
    CHECK_EQ ((int) m.getVelocity(), 127);
    m.setChannel (5);
    CHECK_EQ (m.getChannel(), 5);
    auto clock = Message::midiClock();
    clock.setChannel (5);
    CHECK_EQ ((int) clock.getRawData()[0], 0xf8);   // a system message has no channel
}

TEST ("midi message (0199, layer 7): meta events, SysEx and text kept as JUCE keeps them; longer than 8 bytes on the heap, copied and moved whole")
{
    const auto tempo = Message::tempoMetaEvent (500000);
    CHECK (tempo.isTempoMetaEvent());
    CHECK_EQ (tempo.getTempoSecondsPerQuarterNote(), 0.5);
    int num = 0, den = 0;
    Message::timeSignatureMetaEvent (6, 8).getTimeSignatureInfo (num, den);
    CHECK_EQ (num, 6);
    CHECK_EQ (den, 8);
    const std::string words (300, 'x');
    const auto text = Message::textMetaEvent (3, kf::String (words));
    CHECK (text.isTrackNameEvent());
    CHECK_EQ (text.getMetaEventLength(), 300);
    CHECK_EQ (text.getTextFromTextMetaEvent().toStdString(), words);
    Message copy (text);
    Message moved (std::move (copy));
    CHECK_EQ (moved.getTextFromTextMetaEvent().toStdString(), words);
    copy = moved;
    CHECK_EQ (copy.getRawDataSize(), text.getRawDataSize());
    const std::uint8_t body[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    const auto sysex = Message::createSysExMessage (body, 9);
    CHECK_EQ (sysex.getSysExDataSize(), 9);
    CHECK_EQ ((int) sysex.getRawData()[10], 0xf7);
    copy = sysex;
    CHECK_EQ ((int) copy.getSysExData()[8], 9);
}

TEST ("midi message (0199, layer 7): read from a stream with running status, a SysEx's length and a meta event")
{
    const std::uint8_t running[] = { 60, 100, 0x90 };
    int used = 0;
    const Message a (running, 3, used, 0x91, 0.0);
    CHECK_EQ (used, 2);
    CHECK (a.isNoteOn());
    CHECK_EQ (a.getChannel(), 2);
    const std::uint8_t sysex[] = { 0xf0, 0x03, 0x41, 0x42, 0xf7, 0x99 };
    const Message b (sysex, 6, used, 0, 0.0, true);
    CHECK_EQ (used, 5);
    CHECK_EQ (b.getRawDataSize(), 4);   // F0 41 42 F7, the length byte left out
    const std::uint8_t meta[] = { 0xff, 0x51, 0x03, 0x07, 0xa1, 0x20 };
    const Message c (meta, 6, used, 0, 0.0);
    CHECK_EQ (used, 6);
    CHECK (c.isTempoMetaEvent());
    const std::uint8_t none[] = { 5 };
    const Message d (none, 1, used, 0, 0.0);
    CHECK_EQ (d.getRawDataSize(), 0);
}
