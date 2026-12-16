// Stage 6 (0199), layer 7, piece 5a: JUCE's MIDI and sound types as Kalibre's own,
// each held to JUCE's here while JUCE is still there: every answer listed for the
// same inputs on both sides, and every line the same.

#include "Check.h"
#include "MidiFile.h"
#include "MidiMessage.h"
#include "AudioBuffer.h"
#include "Denormals.h"
#include "Envelope.h"
#include "Gain.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace
{

std::string text (const juce::String& s) { return s.toStdString(); }
std::string text (const kf::String& s) { return s.toStdString(); }

std::string number (double v)
{
    char b[64];
    std::snprintf (b, sizeof (b), "%.17g", v);
    return b;
}

std::string bits (float v)
{
    std::uint32_t u;
    std::memcpy (&u, &v, 4);
    return std::to_string (u);
}

std::string word (const char* s) { return s == nullptr ? "(null)" : s; }

// Everything a message answers, read only where JUCE reads inside the message
// (past its end JUCE reads bytes it never set).
template <typename M>
std::string describe (const M& m)
{
    std::string s;
    const auto* d = m.getRawData();
    const int n = m.getRawDataSize();
    auto add = [&] (const char* name, const std::string& v) { s += name; s += '='; s += v; s += ' '; };
    auto yes = [] (bool b) { return std::string (b ? "1" : "0"); };

    std::string raw;
    for (int i = 0; i < n; ++i)
        raw += std::to_string ((int) d[i]) + ",";
    add ("bytes", raw);
    add ("size", std::to_string (n));
    add ("time", number (m.getTimeStamp()));
    if (n < 1)
        return s;

    add ("channel", std::to_string (m.getChannel()));
    for (int c = 1; c <= 16; ++c)
        if (m.isForChannel (c)) add ("for", std::to_string (c));
    add ("sysex", yes (m.isSysEx()));
    if (m.isSysEx()) add ("sysexSize", std::to_string (m.getSysExDataSize()));
    add ("onOrOff", yes (m.isNoteOnOrOff()));
    add ("aftertouch", yes (m.isAftertouch()));
    add ("pressure", yes (m.isChannelPressure()));
    add ("program", yes (m.isProgramChange()));
    add ("wheel", yes (m.isPitchWheel()));
    add ("controller", yes (m.isController()));
    add ("meta", yes (m.isMetaEvent()));
    add ("sense", yes (m.isActiveSense()));
    add ("start", yes (m.isMidiStart()));
    add ("continue", yes (m.isMidiContinue()));
    add ("stop", yes (m.isMidiStop()));
    add ("clock", yes (m.isMidiClock()));
    add ("spp", yes (m.isSongPositionPointer()));
    add ("quarter", yes (m.isQuarterFrame()));
    add ("metaType", std::to_string (m.getMetaEventType()));

    if (n >= 2)
    {
        add ("note", std::to_string (m.getNoteNumber()));
        add ("allSoundOff", yes (m.isAllSoundOff()));
        add ("allNotesOff", yes (m.isAllNotesOff()));
        add ("reset", yes (m.isResetAllControllers()));
        add ("trackName", yes (m.isTrackNameEvent()));
        add ("tempo", yes (m.isTempoMetaEvent()));
        add ("timeSig", yes (m.isTimeSignatureMetaEvent()));
        for (int t = 0; t < 128; t += 7)
            if (m.isControllerOfType (t)) add ("ofType", std::to_string (t));
        if (m.isProgramChange()) add ("programNumber", std::to_string (m.getProgramChangeNumber()));
        if (m.isChannelPressure()) add ("pressureValue", std::to_string (m.getChannelPressureValue()));
        if (m.isQuarterFrame()) add ("qf", std::to_string (m.getQuarterFrameSequenceNumber()) + "/" + std::to_string (m.getQuarterFrameValue()));
        if (m.isController()) add ("controllerNumber", std::to_string (m.getControllerNumber()));
    }
    if (n >= 3)
    {
        add ("on", yes (m.isNoteOn()));
        add ("on0", yes (m.isNoteOn (true)));
        add ("off", yes (m.isNoteOff()));
        add ("offStrict", yes (m.isNoteOff (false)));
        add ("velocity", std::to_string ((int) m.getVelocity()));
        add ("floatVelocity", bits (m.getFloatVelocity()));
        add ("sustain", yes (m.isSustainPedalOn()) + yes (m.isSustainPedalOff()));
        add ("sostenuto", yes (m.isSostenutoPedalOn()) + yes (m.isSostenutoPedalOff()));
        add ("soft", yes (m.isSoftPedalOn()) + yes (m.isSoftPedalOff()));
        add ("channelMeta", yes (m.isMidiChannelMetaEvent()));
        if (m.isPitchWheel()) add ("wheelValue", std::to_string (m.getPitchWheelValue()));
        if (m.isAftertouch()) add ("touch", std::to_string (m.getAfterTouchValue()));
        if (m.isController()) add ("controllerValue", std::to_string (m.getControllerValue()));
        if (m.isSongPositionPointer()) add ("beat", std::to_string (m.getSongPositionPointerMidiBeat()));
        if (m.isNoteOnOrOff() || m.isController() || m.isPitchWheel() || m.isAftertouch()
            || m.isChannelPressure() || m.isProgramChange() || ! m.isMetaEvent())
            add ("description", text (m.getDescription()));
    }
    if (n >= 4 && m.isMidiChannelMetaEvent()) add ("metaChannel", std::to_string (m.getMidiChannelMetaEventChannel()));
    if (n >= 4 && d[0] == 0xf0)
    {
        add ("mmc", yes (m.isMidiMachineControlMessage()));
        if (m.isMidiMachineControlMessage()) add ("mmcCommand", std::to_string ((int) m.getMidiMachineControlCommand()));
        add ("fullFrame", yes (m.isFullFrame()));
        if (m.isFullFrame())
        {
            int h = 0, mi = 0, se = 0, fr = 0;
            typename M::SmpteTimecodeType t {};
            m.getFullFrameParameters (h, mi, se, fr, t);
            add ("frame", std::to_string (h) + ":" + std::to_string (mi) + ":" + std::to_string (se) + ":" + std::to_string (fr) + "/" + std::to_string ((int) t));
        }
        int h = -1, mi = -1, se = -1, fr = -1;
        add ("goto", yes (m.isMidiMachineControlGoto (h, mi, se, fr)) + std::to_string (h) + ":" + std::to_string (mi) + ":" + std::to_string (se) + ":" + std::to_string (fr));
        if (const auto g = m.getMidiMachineControlGoto())
            add ("gotoAll", std::to_string (g->deviceId) + "," + std::to_string (g->hours) + "," + std::to_string (g->subframes));
    }
    if (m.isMetaEvent() && n >= 2)
    {
        add ("metaLength", std::to_string (m.getMetaEventLength()));
        add ("metaOffset", std::to_string ((int) (m.getMetaEventData() - d)));
        add ("trackMeta", yes (m.isTrackMetaEvent()));
        add ("endOfTrack", yes (m.isEndOfTrackMetaEvent()));
        add ("textMeta", yes (m.isTextMetaEvent()));
        add ("keySig", yes (m.isKeySignatureMetaEvent()));
        if (m.isTextMetaEvent()) add ("text", text (m.getTextFromTextMetaEvent()));
        const int length = m.getMetaEventLength();
        if (m.isTempoMetaEvent() && length >= 3)
        {
            add ("secondsPerQuarter", number (m.getTempoSecondsPerQuarterNote()));
            for (short f : { (short) 96, (short) 480, (short) -(24 << 8 | 4), (short) -(25 << 8 | 40), (short) -(29 << 8 | 80), (short) -(30 << 8 | 10), (short) -(7 << 8 | 3) })
                add ("tick", number (m.getTempoMetaEventTickLength (f)));
        }
        if (m.isTimeSignatureMetaEvent() && length >= 2 && m.getMetaEventData()[1] < 31)
        {
            int num = 0, den = 0;
            m.getTimeSignatureInfo (num, den);
            add ("sig", std::to_string (num) + "/" + std::to_string (den));
        }
        if (m.isKeySignatureMetaEvent() && length >= 2)
            add ("key", std::to_string (m.getKeySignatureNumberOfSharpsOrFlats()) + yes (m.isKeySignatureMajorKey()));
        add ("description", text (m.getDescription()));
    }
    if (n >= 2 && ! m.isTimeSignatureMetaEvent())
    {
        int num = 0, den = 0;
        m.getTimeSignatureInfo (num, den);
        add ("sigDefault", std::to_string (num) + "/" + std::to_string (den));
    }
    if (n >= 2 && ! m.isTempoMetaEvent())
        add ("tickDefault", number (m.getTempoMetaEventTickLength (96)));
    return s;
}

// Each maker with the same arguments, on both sides.
struct Lines
{
    std::vector<std::string> juce, own;
    void add (const juce::MidiMessage& j, const kf::midi::Message& k)
    {
        juce.push_back (describe (j));
        own.push_back (describe (k));
    }
    void add (const std::string& j, const std::string& k)
    {
        juce.push_back (j);
        own.push_back (k);
    }
    int differ (const char* what) const
    {
        int n = 0;
        for (size_t i = 0; i < juce.size(); ++i)
            if (juce[i] != own[i])
            {
                if (n < 8)
                {
                    // The first line that differs within the listing.
                    size_t a = 0, b = 0, line = 0;
                    for (;;)
                    {
                        const auto ea = juce[i].find ('\n', a), eb = own[i].find ('\n', b);
                        const auto la = juce[i].substr (a, ea == std::string::npos ? std::string::npos : ea - a);
                        const auto lb = own[i].substr (b, eb == std::string::npos ? std::string::npos : eb - b);
                        if (la != lb || ea == std::string::npos || eb == std::string::npos)
                        {
                            std::printf ("    differ (line %d):\n      JUCE's: %s\n      own:    %s\n", (int) line, la.c_str(), lb.c_str());
                            break;
                        }
                        a = ea + 1; b = eb + 1; ++line;
                    }
                }
                ++n;
            }
        std::printf ("    %s: %d lines, %d differ\n", what, (int) juce.size(), n);
        return n;
    }
};

} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own MIDI message makes the same bytes as JUCE's MidiMessage from every maker, and gives the same answers, words and names")
{
    using J = juce::MidiMessage;
    using K = kf::midi::Message;
    Lines lines;

    const int channels[] = { -1, 0, 1, 2, 9, 10, 16, 17, 40 };
    const int notes[] = { -1, 0, 1, 11, 59, 60, 61, 69, 127, 128, 200 };
    const float floats[] = { -0.5f, 0.0f, 0.5f / 127.0f, 1.5f / 127.0f, 2.5f / 127.0f, 0.1f, 0.25f, 0.5f, 63.5f / 127.0f, 0.75f, 0.999f, 1.0f, 1.2f, 3.0f };
    for (int c : channels)
    {
        for (int note : notes)
        {
            for (int v : { 0, 1, 64, 100, 127, 128, 255 })
            {
                lines.add (J::noteOn (c, note, (juce::uint8) v), K::noteOn (c, note, (std::uint8_t) v));
                lines.add (J::noteOff (c, note, (juce::uint8) v), K::noteOff (c, note, (std::uint8_t) v));
            }
            for (float f : floats)
            {
                lines.add (J::noteOn (c, note, f), K::noteOn (c, note, f));
                lines.add (J::noteOff (c, note, f), K::noteOff (c, note, f));
            }
            lines.add (J::noteOff (c, note), K::noteOff (c, note));
            lines.add (J::aftertouchChange (c, note, note + 3), K::aftertouchChange (c, note, note + 3));
            lines.add (J::controllerEvent (c, note, 127 - note), K::controllerEvent (c, note, 127 - note));
            lines.add (J::programChange (c, note), K::programChange (c, note));
            lines.add (J::channelPressureChange (c, note), K::channelPressureChange (c, note));
        }
        for (int p : { -1, 0, 1, 127, 128, 8192, 16383, 16384, 20000 })
            lines.add (J::pitchWheel (c, p), K::pitchWheel (c, p));
        for (int t : { 0, 0x40, 0x42, 0x43, 120, 121, 123 })
            for (int v : { 0, 63, 64, 127 })
                lines.add (J::controllerEvent (c, t, v), K::controllerEvent (c, t, v));
        lines.add (J::allNotesOff (c), K::allNotesOff (c));
        lines.add (J::allSoundOff (c), K::allSoundOff (c));
        lines.add (J::allControllersOff (c), K::allControllersOff (c));
        lines.add (J::midiChannelMetaEvent (c), K::midiChannelMetaEvent (c));
    }
    for (int i = 0; i < 128; ++i)
        lines.add (J::controllerEvent (1, i, i), K::controllerEvent (1, i, i));
    for (float v : { -1.0f, 0.0f, 0.25f, 0.5f, 0.99997f, 1.0f, 2.0f })
        lines.add (J::masterVolume (v), K::masterVolume (v));
    for (int us : { 0, 1, 500000, 600000, 0xffffff, 0x1000000 })
        lines.add (J::tempoMetaEvent (us), K::tempoMetaEvent (us));
    for (int num : { 1, 3, 4, 7, 12 })
        for (int den : { 0, 1, 2, 3, 4, 8, 16, 32, 100 })
            lines.add (J::timeSignatureMetaEvent (num, den), K::timeSignatureMetaEvent (num, den));
    for (int k = -7; k <= 7; ++k)
    {
        lines.add (J::keySignatureMetaEvent (k, false), K::keySignatureMetaEvent (k, false));
        lines.add (J::keySignatureMetaEvent (k, true), K::keySignatureMetaEvent (k, true));
    }
    lines.add (J::endOfTrack(), K::endOfTrack());
    lines.add (J::midiStart(), K::midiStart());
    lines.add (J::midiContinue(), K::midiContinue());
    lines.add (J::midiStop(), K::midiStop());
    lines.add (J::midiClock(), K::midiClock());
    lines.add (J(), K());
    for (int b : { 0, 1, 127, 128, 16383, 16384, 99999 })
        lines.add (J::songPositionPointer (b), K::songPositionPointer (b));
    for (int sq = 0; sq < 8; ++sq)
        for (int v : { 0, 5, 15 })
            lines.add (J::quarterFrame (sq, v), K::quarterFrame (sq, v));
    for (int t = 0; t < 4; ++t)
        lines.add (J::fullFrame (1, 2, 3, 4, (J::SmpteTimecodeType) t), K::fullFrame (1, 2, 3, 4, (K::SmpteTimecodeType) t));
    lines.add (J::fullFrame (40, 59, 59, 29, J::fps30), K::fullFrame (40, 59, 59, 29, K::fps30));
    for (int c : { 1, 2, 3, 4, 5, 6, 7, 9 })
        lines.add (J::midiMachineControlCommand ((J::MidiMachineControlCommand) c), K::midiMachineControlCommand ((K::MidiMachineControlCommand) c));
    lines.add (J::midiMachineControlGoto (1, 2, 3, 4), K::midiMachineControlGoto (1, 2, 3, 4));
    lines.add (J::midiMachineControlGoto (30, 59, 58, 24), K::midiMachineControlGoto (30, 59, 58, 24));
    {
        J::MidiMachineControlGoto jg {}; jg.deviceId = 5; jg.hours = 25; jg.subframes = 99;
        K::MidiMachineControlGoto kg {}; kg.deviceId = 5; kg.hours = 25; kg.subframes = 99;
        lines.add (J::midiMachineControlGoto (jg), K::midiMachineControlGoto (kg));
    }
    for (int size : { 1, 2, 7, 8, 9, 100 })
    {
        std::vector<std::uint8_t> payload;
        for (int i = 0; i < size; ++i) payload.push_back ((std::uint8_t) ((i * 37 + 5) & 0x7f));
        lines.add (J::createSysExMessage (payload.data(), size), K::createSysExMessage (payload.data(), size));
    }
    std::string longText (200, 'a');
    std::string longerText (20000, 'b');
    for (const char* t : { "", "a", "Kalibre", "Grüße ♪", longText.c_str(), longerText.c_str() })
        for (int type : { 1, 3, 5, 15 })
            lines.add (J::textMetaEvent (type, juce::String::fromUTF8 (t)), K::textMetaEvent (type, kf::String (t)));

    // The changes: setChannel, setNoteNumber, setVelocity, multiplyVelocity, times.
    for (int c : { 1, 5, 16 })
    {
        for (const auto& [j0, k0] : { std::pair { J::noteOn (3, 60, (juce::uint8) 100), K::noteOn (3, 60, (std::uint8_t) 100) },
                                      std::pair { J::aftertouchChange (2, 61, 9), K::aftertouchChange (2, 61, 9) },
                                      std::pair { J::controllerEvent (2, 7, 9), K::controllerEvent (2, 7, 9) },
                                      std::pair { J::midiClock(), K::midiClock() },
                                      std::pair { J::noteOff (9, 1, (juce::uint8) 3), K::noteOff (9, 1, (std::uint8_t) 3) } })
        {
            auto j = j0; auto k = k0;
            j.setChannel (c); k.setChannel (c);
            lines.add (j, k);
            for (int note : { 0, 64, 127, 128, 300, -1 }) { j.setNoteNumber (note); k.setNoteNumber (note); lines.add (j, k); }
            for (float f : floats) { auto j2 = j; auto k2 = k; j2.setVelocity (f); k2.setVelocity (f); lines.add (j2, k2); }
            for (float f : { 0.0f, 0.5f, 0.99f, 1.0f, 1.5f, 2.0f, 100.0f, -1.0f }) { auto j2 = j; auto k2 = k; j2.multiplyVelocity (f); k2.multiplyVelocity (f); lines.add (j2, k2); }
            j.setTimeStamp (1.25); k.setTimeStamp (1.25);
            j.addToTimeStamp (-3.5); k.addToTimeStamp (-3.5);
            lines.add (j, k);
            lines.add (j.withTimeStamp (77.0), k.withTimeStamp (77.0));
            lines.add (J (j, 9.0), K (k, 9.0));
        }
    }

    // The names, notes and numbers.
    for (int note = -2; note < 131; ++note)
    {
        std::string a, b;
        for (bool sharps : { true, false })
            for (bool octave : { true, false })
                for (int middleC : { 3, 4, 5 })
                {
                    a += text (J::getMidiNoteName (note, sharps, octave, middleC)) + "|";
                    b += text (K::getMidiNoteName (note, sharps, octave, middleC)) + "|";
                }
        a += number (J::getMidiNoteInHertz (note)) + number (J::getMidiNoteInHertz (note, 432.0));
        b += number (K::getMidiNoteInHertz (note)) + number (K::getMidiNoteInHertz (note, 432.0));
        if (note >= 0) { a += J::isMidiNoteBlack (note) ? "b" : "w"; b += K::isMidiNoteBlack (note) ? "b" : "w"; }
        a += word (J::getGMInstrumentName (note)) + word (J::getGMInstrumentBankName (note)) + word (J::getRhythmInstrumentName (note)) + word (J::getControllerName (note));
        b += word (K::getGMInstrumentName (note)) + word (K::getGMInstrumentBankName (note)) + word (K::getRhythmInstrumentName (note)) + word (K::getControllerName (note));
        lines.add (a, b);
    }
    for (int i = -200; i <= 1400; ++i)
    {
        const float f = (float) i / 1000.0f;
        const float half = ((float) i + 0.5f) / 127.0f;
        lines.add (std::to_string (J::floatValueToMidiByte (f)) + "," + std::to_string (J::floatValueToMidiByte (half)),
                   std::to_string (K::floatValueToMidiByte (f)) + "," + std::to_string (K::floatValueToMidiByte (half)));
    }
    for (float range : { 1.0f, 2.0f, 12.0f, 48.0f })
        for (float bend = -range; bend <= range; bend += range / 64.0f)
            lines.add (std::to_string (J::pitchbendToPitchwheelPos (bend, range)), std::to_string (K::pitchbendToPitchwheelPos (bend, range)));
    for (int b = 0x80; b <= 0xff; ++b)
        if (b != 0xf0 && b != 0xf7)
            lines.add (std::to_string (J::getMessageLengthFromFirstByte ((juce::uint8) b)), std::to_string (K::getMessageLengthFromFirstByte ((std::uint8_t) b)));

    // Random bytes: variable lengths, whole messages, and messages read from a stream.
    std::mt19937 rng (5);
    for (int round = 0; round < 3000; ++round)
    {
        std::uint8_t bytes[16];
        for (auto& b : bytes) b = (std::uint8_t) rng();
        const int max = (int) (rng() % 7);
        const auto jv = J::readVariableLengthValue (bytes, max);
        const auto kv = K::readVariableLengthValue (bytes, max);
        lines.add (std::to_string (jv.value) + "/" + std::to_string (jv.bytesUsed) + (jv.isValid() ? "v" : "x"),
                   std::to_string (kv.value) + "/" + std::to_string (kv.bytesUsed) + (kv.isValid() ? "v" : "x"));

        // A whole message as its bytes: the status byte any, at least the length it takes.
        bytes[0] = (std::uint8_t) (0x80 + rng() % 128);
        int len = bytes[0] >= 0xf0 ? 3 + (int) (rng() % 13) : J::getMessageLengthFromFirstByte (bytes[0]);
        if (bytes[0] == 0xff) { bytes[1] = (std::uint8_t) (rng() % 0x80); bytes[2] = (std::uint8_t) (rng() % 16); len = std::max (len, 3); }
        if (bytes[0] == 0xf0) bytes[1] = (rng() % 3 == 0) ? 0x7f : bytes[1] & 0x7f;
        if (len < 3) for (int i = len; i < 16; ++i) bytes[i] = 0;
        lines.add (J (bytes, std::max (len, 3), 0.5 * round), K (bytes, std::max (len, 3), 0.5 * round));

        // Read from a stream, as a MIDI file's track: running status, SysEx, meta.
        std::uint8_t stream[24];
        for (auto& b : stream) b = (std::uint8_t) (rng() % 3 == 0 ? rng() : rng() % 128);
        switch (rng() % 5)
        {
            case 0: stream[0] = 0xf0; break;
            case 1: stream[0] = 0xff; stream[2] = (std::uint8_t) (rng() % 20); break;
            case 2: stream[0] = (std::uint8_t) (rng() % 128); break;
            default: break;
        }
        const int avail = 1 + (int) (rng() % 24);
        const std::uint8_t last = (std::uint8_t) (rng() % 2 ? 0x90 + rng() % 0x70 : rng() % 0x80);
        const bool embedded = rng() % 2 == 0;
        int jUsed = -9, kUsed = -9;
        const J j (stream, avail, jUsed, last, 2.0, embedded);
        const K k (stream, avail, kUsed, last, 2.0, embedded);
        lines.add (std::to_string (jUsed) + " " + (j.getRawDataSize() > 0 ? describe (j) : std::to_string (j.getRawDataSize())),
                   std::to_string (kUsed) + " " + (k.getRawDataSize() > 0 ? describe (k) : std::to_string (k.getRawDataSize())));
    }

    CHECK_EQ (lines.differ ("MIDI message"), 0);
}

TEST ("stage 6 (0199, layer 7): Kalibre's own envelope (ADSR) gives JUCE's samples bit for bit, through random notes, changes of setting and rate, and on a buffer")
{
    std::mt19937 rng (1201);
    auto time = [&] { const int r = (int) (rng() % 6); return r == 0 ? 0.0f : r == 1 ? -0.01f : (float) (rng() % 1000) / 997.0f; };
    int differ = 0, samples = 0;
    for (int round = 0; round < 300; ++round)
    {
        juce::ADSR theirs;
        kf::audio::ADSR mine;
        const double rate = (double) (8000 + rng() % 184000);
        theirs.setSampleRate (rate);
        mine.setSampleRate (rate);
        for (int step = 0; step < 40; ++step)
        {
            switch (rng() % 8)
            {
                case 0: theirs.noteOn(); mine.noteOn(); break;
                case 1: theirs.noteOff(); mine.noteOff(); break;
                case 2:
                {
                    const float a = time(), d = time(), s = (float) (rng() % 1100) / 1000.0f, r = time();
                    theirs.setParameters ({ a, d, s, r });
                    mine.setParameters ({ a, d, s, r });
                    break;
                }
                case 3: if (rng() % 10 == 0) { theirs.reset(); mine.reset(); } break;
                case 4:
                {
                    juce::AudioBuffer<float> a (2, 64), b (2, 64);
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < 64; ++i)
                            a.setSample (c, i, (float) ((rng() % 2001) / 1000.0 - 1.0));
                    b.makeCopyOf (a);
                    const int start = (int) (rng() % 32), n = (int) (rng() % 32);
                    theirs.applyEnvelopeToBuffer (a, start, n);
                    mine.applyEnvelopeToBuffer (b, start, n);
                    for (int c = 0; c < 2; ++c)
                        if (std::memcmp (a.getReadPointer (c), b.getReadPointer (c), 64 * sizeof (float)) != 0) ++differ;
                    break;
                }
                default: break;
            }
            for (int i = (int) (rng() % 3000); i > 0; --i)
            {
                const float x = theirs.getNextSample(), y = mine.getNextSample();
                if (std::memcmp (&x, &y, sizeof (float)) != 0) ++differ;
                ++samples;
            }
            if (theirs.isActive() != mine.isActive()) ++differ;
        }
    }
    std::printf ("    envelope: %d samples, %d differ\n", samples, differ);
    CHECK (samples > 1000000);
    CHECK_EQ (differ, 0);
}

TEST ("stage 6 (0199, layer 7): Kalibre's own decibels, block add and no-denormals switch answer as JUCE's Decibels, FloatVectorOperations::add and ScopedNoDenormals")
{
    std::mt19937 rng (77);
    int differ = 0;
    for (int i = 0; i < 200000; ++i)
    {
        const float g = (float) std::ldexp ((double) (rng() % 100000) / 100000.0, (int) (rng() % 60) - 50) * (rng() % 20 == 0 ? -1.0f : 1.0f);
        const float floor = -(float) (rng() % 200);
        const float a = juce::Decibels::gainToDecibels (g, floor), b = kf::audio::gainToDecibels (g, floor);
        const float c = juce::Decibels::gainToDecibels (g), d = kf::audio::gainToDecibels (g);
        const double e = juce::Decibels::gainToDecibels ((double) g, (double) floor), f = kf::audio::gainToDecibels ((double) g, (double) floor);
        const float db = (float) ((int) (rng() % 4000) - 3000) / 17.0f;
        const float h = juce::Decibels::decibelsToGain (db, floor), k = kf::audio::decibelsToGain (db, floor);
        if (std::memcmp (&a, &b, 4) || std::memcmp (&c, &d, 4) || std::memcmp (&e, &f, 8) || std::memcmp (&h, &k, 4)) ++differ;
    }
    for (int round = 0; round < 500; ++round)
    {
        const int n = (int) (rng() % 300);
        std::vector<float> s (300), x (300), y (300);
        std::vector<double> sd (300), xd (300), yd (300);
        for (int i = 0; i < 300; ++i)
        {
            s[(size_t) i] = (float) rng() / 1e9f - 2.0f; x[(size_t) i] = y[(size_t) i] = (float) rng() / 3e9f;
            sd[(size_t) i] = s[(size_t) i] * 1.000001; xd[(size_t) i] = yd[(size_t) i] = x[(size_t) i] / 3.0;
        }
        const int off = (int) (rng() % 4);
        juce::FloatVectorOperations::add (x.data() + off, s.data(), n - off > 0 ? n - off : 0);
        kf::audio::vec::add (y.data() + off, s.data(), n - off > 0 ? n - off : 0);
        juce::FloatVectorOperations::add (xd.data(), sd.data() + off, n - off > 0 ? n - off : 0);
        kf::audio::vec::add (yd.data(), sd.data() + off, n - off > 0 ? n - off : 0);
        if (x != y || xd != yd) ++differ;
    }
    const auto before = kf::audio::getFpStatusRegister();
    std::intptr_t insideTheirs = 0, insideMine = 0;
    // Kept as they're made, inside each switch's reach (volatile): an optimised build may
    // otherwise do the sum where it likes.
    volatile float tinyTheirs = 0, tinyMine = 0;
    volatile float small = 1.0e-38f, half = 0.001f;
    {
        const juce::ScopedNoDenormals no;
        insideTheirs = kf::audio::getFpStatusRegister();   // JUCE keeps its reader private
        tinyTheirs = small * half;
    }
    CHECK_EQ ((long long) kf::audio::getFpStatusRegister(), (long long) before);
    {
        const kf::audio::ScopedNoDenormals no;
        insideMine = kf::audio::getFpStatusRegister();
        tinyMine = small * half;
    }
    CHECK_EQ ((long long) kf::audio::getFpStatusRegister(), (long long) before);
    CHECK_EQ ((long long) insideMine, (long long) insideTheirs);
    CHECK (insideMine != before);
    // Flushed where JUCE's flushes: CI's Mac (Build 897) let the tiny number through with
    // JUCE's switch as with Kalibre's, the same register set by both.
    if (tinyTheirs == 0.0f) CHECK_EQ ((float) tinyMine, 0.0f);
    CHECK_EQ ((float) tinyTheirs, (float) tinyMine);
    std::printf ("    a tiny product inside the switch: JUCE's %g, Kalibre's %g\n", (double) tinyTheirs, (double) tinyMine);
    std::printf ("    decibels and adds: %d differ; status register %lld, inside %lld\n", differ, (long long) before, (long long) insideMine);
    CHECK_EQ (differ, 0);
}

namespace
{
// A track's events as lines: each message described, with the index of its matched note-off.
template <typename Seq>
std::string listed (const Seq& s)
{
    std::string out;
    for (int i = 0; i < s.getNumEvents(); ++i)
    {
        // A note-off's time only where it's there: JUCE's reads a deleted one's freed memory.
        const int off = s.getIndexOfMatchingKeyUp (i);
        out += std::to_string (off) + " " + (off >= 0 ? number (s.getTimeOfMatchingKeyUp (i)) : std::string ("-")) + " "
             + describe (s.getEventPointer (i)->message) + "\n";
    }
    return out + number (s.getStartTime()) + "/" + number (s.getEndTime()) + "/" + std::to_string (s.getNextIndexAtTime (100.0));
}

template <typename File>
std::string listedFile (const File& f, bool ok, int type)
{
    std::string out = std::string (ok ? "read" : "refused") + " type " + std::to_string (type) + " format " + std::to_string (f.getTimeFormat())
                    + " tracks " + std::to_string (f.getNumTracks()) + " last " + number (f.getLastTimestamp()) + "\n";
    for (int t = 0; t < f.getNumTracks(); ++t)
        out += "track " + std::to_string (t) + "\n" + listed (*f.getTrack (t)) + "\n";
    return out;
}

// Random messages on random ticks, the same into both sides' sequences.
template <typename Make>
void randomTrack (std::mt19937& rng, Make&& add)
{
    const int n = (int) (rng() % 60);
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) (rng() % 40) * (rng() % 3 == 0 ? 0.5 : 10.0);
        const int c = 1 + (int) (rng() % 3), note = 60 + (int) (rng() % 4);
        switch (rng() % 9)
        {
            case 0: case 1: case 2: { const int v = (int) (rng() % 128); add (juce::MidiMessage::noteOn (c, note, (juce::uint8) v), kf::midi::Message::noteOn (c, note, (std::uint8_t) v), t, true); break; }
            case 3: case 4: add (juce::MidiMessage::noteOff (c, note), kf::midi::Message::noteOff (c, note), t, false); break;
            case 5: { const int v = (int) (rng() % 128); add (juce::MidiMessage::controllerEvent (c, 7, v), kf::midi::Message::controllerEvent (c, 7, v), t, false); break; }
            case 6: { const int us = 300000 + (int) (rng() % 400000); add (juce::MidiMessage::tempoMetaEvent (us), kf::midi::Message::tempoMetaEvent (us), t, false); break; }
            case 7: { const std::uint8_t body[] = { 1, 2, 3, (std::uint8_t) (rng() % 128) }; add (juce::MidiMessage::createSysExMessage (body, 4), kf::midi::Message::createSysExMessage (body, 4), t, false); break; }
            default: add (juce::MidiMessage::timeSignatureMetaEvent (3, 8), kf::midi::Message::timeSignatureMetaEvent (3, 8), t, false); break;
        }
    }
}
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own MIDI sequence and MIDI file keep, match, write and read as JUCE's MidiMessageSequence and MidiFile, byte for byte, broken files too")
{
    std::mt19937 rng (2026);
    Lines lines;
    int filesWritten = 0;
    for (int round = 0; round < 400; ++round)
    {
        juce::MidiFile jf;
        kf::midi::MidiFile kfile;
        const int format = round % 5 == 0 ? -1 : (int) (24 + rng() % 1000);
        if (format < 0) { jf.setSmpteTimeFormat (25, 40); kfile.setSmpteTimeFormat (25, 40); }
        else { jf.setTicksPerQuarterNote (format); kfile.setTicksPerQuarterNote (format); }
        const int numTracks = 1 + (int) (rng() % 4);
        for (int t = 0; t < numTracks; ++t)
        {
            juce::MidiMessageSequence js;
            kf::midi::Sequence ks;
            randomTrack (rng, [&] (const juce::MidiMessage& j, const kf::midi::Message& k, double time, bool adjust)
            {
                if (adjust) { js.addEvent (j, time); ks.addEvent (k, time); }
                else { js.addEvent (j.withTimeStamp (time)); ks.addEvent (k.withTimeStamp (time)); }
            });
            if (rng() % 2) { js.updateMatchedPairs(); ks.updateMatchedPairs(); }
            lines.add (listed (js), listed (ks));
            // The sequence's other calls.
            {
                juce::MidiMessageSequence ja (js), jb;
                kf::midi::Sequence ka (ks), kb;
                ja.addSequence (js, 3.0);
                ka.addSequence (ks, 3.0);
                jb.addSequence (js, -5.0, 10.0, 200.0);
                kb.addSequence (ks, -5.0, 10.0, 200.0);
                ja.addTimeToMessages (1.5);
                ka.addTimeToMessages (1.5);
                ja.updateMatchedPairs(); ka.updateMatchedPairs();
                if (ja.getNumEvents() > 2) { ja.deleteEvent (1, true); ka.deleteEvent (1, true); }
                juce::MidiMessageSequence jc; kf::midi::Sequence kc;
                ja.extractMidiChannelMessages (2, jc, true); ka.extractMidiChannelMessages (2, kc, true);
                ja.extractSysExMessages (jc); ka.extractSysExMessages (kc);
                jb.deleteMidiChannelMessages (1); kb.deleteMidiChannelMessages (1);
                jb.deleteSysExMessages(); kb.deleteSysExMessages();
                // Matched again after deleting, as JUCE asks: its note-on whose note-off was deleted
                // still points at the freed one (read back as garbage, or as a new event made at the
                // same address); Kalibre's lets go of it (MidiFile.h says so).
                ja.updateMatchedPairs(); ka.updateMatchedPairs();
                jb.updateMatchedPairs(); kb.updateMatchedPairs();
                lines.add (listed (ja) + listed (jb) + listed (jc), listed (ka) + listed (kb) + listed (kc));
                juce::MidiMessageSequence jd; kf::midi::Sequence kd;
                jd = ja; kd = ka;
                lines.add (listed (jd), listed (kd));
            }
            jf.addTrack (js);
            kfile.addTrack (ks);
        }
        juce::MidiMessageSequence jTempo; kf::midi::Sequence kTempo;
        jf.findAllTempoEvents (jTempo); kfile.findAllTempoEvents (kTempo);
        jf.findAllTimeSigEvents (jTempo); kfile.findAllTimeSigEvents (kTempo);
        jf.findAllKeySigEvents (jTempo); kfile.findAllKeySigEvents (kTempo);
        lines.add (listed (jTempo), listed (kTempo));

        // Written: the same bytes.
        const int type = (int) (rng() % 3);
        juce::MemoryOutputStream jOut;
        kf::MemoryOutputStream kOut;
        CHECK (jf.writeTo (jOut, type));
        CHECK (kfile.writeTo (kOut, type));
        const std::string jBytes ((const char*) jOut.getData(), jOut.getDataSize());
        lines.add (jBytes, kOut.bytes());
        ++filesWritten;

        // Read back by each, then broken: cut short, bytes changed, wrapped in RIFF, rubbish.
        std::vector<std::string> inputs { jBytes };
        std::string cut = jBytes.substr (0, rng() % (jBytes.size() + 1));
        inputs.push_back (cut);
        std::string changed = jBytes;
        for (int i = 0; i < 4 && ! changed.empty(); ++i) changed[rng() % changed.size()] = (char) rng();
        inputs.push_back (changed);
        inputs.push_back (std::string ("RIFF\0\0\0\0RMIDdata") + jBytes);
        std::string rubbish (rng() % 64, '\0');
        for (auto& ch : rubbish) ch = (char) rng();
        inputs.push_back (std::string ("MThd") + rubbish);
        inputs.push_back ({});
        for (const auto& in : inputs)
            for (bool offs : { true, false })
            {
                juce::MidiFile jr;
                kf::midi::MidiFile kr;
                int jType = -1, kType = -1;
                juce::MemoryInputStream jIn (in.data(), in.size(), false);
                kf::MemoryInputStream kIn (in.data(), in.size(), false);
                const bool jOk = jr.readFrom (jIn, offs, &jType);
                const bool kOk = kr.readFrom (kIn, offs, &kType);
                lines.add (listedFile (jr, jOk, jType), listedFile (kr, kOk, kType));
                if (jOk && kOk)
                {
                    jr.convertTimestampTicksToSeconds();
                    kr.convertTimestampTicksToSeconds();
                    lines.add (listedFile (jr, jOk, jType), listedFile (kr, kOk, kType));
                }
            }
    }
    CHECK_EQ (lines.differ ("MIDI files"), 0);
    CHECK_EQ (filesWritten, 400);
}
