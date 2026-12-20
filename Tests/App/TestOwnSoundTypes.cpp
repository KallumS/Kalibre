// Stage 6 (0199), layer 7, piece 5a: JUCE's MIDI and sound types as Kalibre's own,
// each held to JUCE's here while JUCE is still there: every answer listed for the
// same inputs on both sides, and every line the same.
//
// Since piece 8 of layer 7 (20 December) each side is one piece of code on its own types,
// run on JUCE's only while JUCE is here (KALIBRE_TESTS_ASK_JUCE): JUCE's answers are kept
// in Tests/App/References/sound-types/, a file per system (they rest on the system's own
// maths: pow, log10), and Kalibre's held to them.

#include "Check.h"
#include "References.h"
#include "MidiFile.h"
#include "MidiMessage.h"
#include "AudioBuffer.h"
#include "Denormals.h"
#include "Envelope.h"
#include "Gain.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_audio_basics/juce_audio_basics.h>
#endif

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace
{
namespace refs = kal::testing::references;

#if KALIBRE_TESTS_ASK_JUCE
std::string text (const juce::String& s) { return s.toStdString(); }
inline juce::String textFor (const juce::MidiMessage*, const char* t) { return juce::String::fromUTF8 (t); }
#endif
inline kf::String textFor (const kf::midi::Message*, const char* t) { return kf::String (t); }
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

// Many answers as one line: a running fingerprint of their bits (FNV-1a, 64 bits).
struct Hash
{
    std::uint64_t h = 1469598103934665603ull;
    void add (const void* data, std::size_t n)
    {
        for (std::size_t i = 0; i < n; ++i) { h ^= ((const unsigned char*) data)[i]; h *= 1099511628211ull; }
    }
    template <typename T> void add (const T& v) { add (&v, sizeof (T)); }
    std::string hex() const { char b[24]; std::snprintf (b, sizeof b, "%016llx", (unsigned long long) h); return b; }
};

// Kept a file per system, Kalibre's held to it (JUCE's live where none is kept yet).
int apartOnThisSystem (const char* name, const std::vector<std::string>& ours, const std::vector<std::string>& juces)
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepOnThisSystem (name, juces);
   #endif
    const int apart = refs::differingOnThisSystem (name, ours, juces);
    std::printf ("    %s: %zu lines, %d apart from JUCE's\n", name, ours.size(), apart);
    return apart;
}

} // namespace

namespace
{
// Every maker with the same arguments, every answer and name, on one side's message.
template <typename M>
std::vector<std::string> messageLines()
{
    std::vector<std::string> out;
    auto add = [&] (const M& m) { out.push_back (describe (m)); };

    const int channels[] = { -1, 0, 1, 2, 9, 10, 16, 17, 40 };
    const int notes[] = { -1, 0, 1, 11, 59, 60, 61, 69, 127, 128, 200 };
    const float floats[] = { -0.5f, 0.0f, 0.5f / 127.0f, 1.5f / 127.0f, 2.5f / 127.0f, 0.1f, 0.25f, 0.5f, 63.5f / 127.0f, 0.75f, 0.999f, 1.0f, 1.2f, 3.0f };
    for (int c : channels)
    {
        for (int note : notes)
        {
            for (int v : { 0, 1, 64, 100, 127, 128, 255 })
            {
                add (M::noteOn (c, note, (std::uint8_t) v));
                add (M::noteOff (c, note, (std::uint8_t) v));
            }
            for (float f : floats)
            {
                add (M::noteOn (c, note, f));
                add (M::noteOff (c, note, f));
            }
            add (M::noteOff (c, note));
            add (M::aftertouchChange (c, note, note + 3));
            add (M::controllerEvent (c, note, 127 - note));
            add (M::programChange (c, note));
            add (M::channelPressureChange (c, note));
        }
        for (int p : { -1, 0, 1, 127, 128, 8192, 16383, 16384, 20000 })
            add (M::pitchWheel (c, p));
        for (int t : { 0, 0x40, 0x42, 0x43, 120, 121, 123 })
            for (int v : { 0, 63, 64, 127 })
                add (M::controllerEvent (c, t, v));
        add (M::allNotesOff (c));
        add (M::allSoundOff (c));
        add (M::allControllersOff (c));
        add (M::midiChannelMetaEvent (c));
    }
    for (int i = 0; i < 128; ++i)
        add (M::controllerEvent (1, i, i));
    for (float v : { -1.0f, 0.0f, 0.25f, 0.5f, 0.99997f, 1.0f, 2.0f })
        add (M::masterVolume (v));
    for (int us : { 0, 1, 500000, 600000, 0xffffff, 0x1000000 })
        add (M::tempoMetaEvent (us));
    for (int num : { 1, 3, 4, 7, 12 })
        for (int den : { 0, 1, 2, 3, 4, 8, 16, 32, 100 })
            add (M::timeSignatureMetaEvent (num, den));
    for (int k = -7; k <= 7; ++k)
    {
        add (M::keySignatureMetaEvent (k, false));
        add (M::keySignatureMetaEvent (k, true));
    }
    add (M::endOfTrack());
    add (M::midiStart());
    add (M::midiContinue());
    add (M::midiStop());
    add (M::midiClock());
    add (M());
    for (int b : { 0, 1, 127, 128, 16383, 16384, 99999 })
        add (M::songPositionPointer (b));
    for (int sq = 0; sq < 8; ++sq)
        for (int v : { 0, 5, 15 })
            add (M::quarterFrame (sq, v));
    for (int t = 0; t < 4; ++t)
        add (M::fullFrame (1, 2, 3, 4, (typename M::SmpteTimecodeType) t));
    add (M::fullFrame (40, 59, 59, 29, M::fps30));
    for (int c : { 1, 2, 3, 4, 5, 6, 7, 9 })
        add (M::midiMachineControlCommand ((typename M::MidiMachineControlCommand) c));
    add (M::midiMachineControlGoto (1, 2, 3, 4));
    add (M::midiMachineControlGoto (30, 59, 58, 24));
    {
        typename M::MidiMachineControlGoto g {}; g.deviceId = 5; g.hours = 25; g.subframes = 99;
        add (M::midiMachineControlGoto (g));
    }
    for (int size : { 1, 2, 7, 8, 9, 100 })
    {
        std::vector<std::uint8_t> payload;
        for (int i = 0; i < size; ++i) payload.push_back ((std::uint8_t) ((i * 37 + 5) & 0x7f));
        add (M::createSysExMessage (payload.data(), size));
    }
    std::string longText (200, 'a');
    std::string longerText (20000, 'b');
    for (const char* t : { "", "a", "Kalibre", "Grüße ♪", longText.c_str(), longerText.c_str() })
        for (int type : { 1, 3, 5, 15 })
            add (M::textMetaEvent (type, textFor ((const M*) nullptr, t)));

    // The changes: setChannel, setNoteNumber, setVelocity, multiplyVelocity, times.
    for (int c : { 1, 5, 16 })
    {
        for (const auto& m0 : { M::noteOn (3, 60, (std::uint8_t) 100), M::aftertouchChange (2, 61, 9), M::controllerEvent (2, 7, 9),
                                M::midiClock(), M::noteOff (9, 1, (std::uint8_t) 3) })
        {
            auto m = m0;
            m.setChannel (c);
            add (m);
            for (int note : { 0, 64, 127, 128, 300, -1 }) { m.setNoteNumber (note); add (m); }
            for (float f : floats) { auto m2 = m; m2.setVelocity (f); add (m2); }
            for (float f : { 0.0f, 0.5f, 0.99f, 1.0f, 1.5f, 2.0f, 100.0f, -1.0f }) { auto m2 = m; m2.multiplyVelocity (f); add (m2); }
            m.setTimeStamp (1.25);
            m.addToTimeStamp (-3.5);
            add (m);
            add (m.withTimeStamp (77.0));
            add (M (m, 9.0));
        }
    }

    // The names, notes and numbers.
    for (int note = -2; note < 131; ++note)
    {
        std::string a;
        for (bool sharps : { true, false })
            for (bool octave : { true, false })
                for (int middleC : { 3, 4, 5 })
                    a += text (M::getMidiNoteName (note, sharps, octave, middleC)) + "|";
        a += number (M::getMidiNoteInHertz (note)) + number (M::getMidiNoteInHertz (note, 432.0));
        if (note >= 0) a += M::isMidiNoteBlack (note) ? "b" : "w";
        a += word (M::getGMInstrumentName (note)) + word (M::getGMInstrumentBankName (note)) + word (M::getRhythmInstrumentName (note)) + word (M::getControllerName (note));
        out.push_back (a);
    }
    for (int i = -200; i <= 1400; ++i)
    {
        const float f = (float) i / 1000.0f;
        const float half = ((float) i + 0.5f) / 127.0f;
        out.push_back (std::to_string (M::floatValueToMidiByte (f)) + "," + std::to_string (M::floatValueToMidiByte (half)));
    }
    for (float range : { 1.0f, 2.0f, 12.0f, 48.0f })
        for (float bend = -range; bend <= range; bend += range / 64.0f)
            out.push_back (std::to_string (M::pitchbendToPitchwheelPos (bend, range)));
    for (int b = 0x80; b <= 0xff; ++b)
        if (b != 0xf0 && b != 0xf7)
            out.push_back (std::to_string (M::getMessageLengthFromFirstByte ((std::uint8_t) b)));

    // Random bytes: variable lengths, whole messages, and messages read from a stream.
    std::mt19937 rng (5);
    for (int round = 0; round < 3000; ++round)
    {
        std::uint8_t bytes[16];
        for (auto& b : bytes) b = (std::uint8_t) rng();
        const int max = (int) (rng() % 7);
        const auto v = M::readVariableLengthValue (bytes, max);
        out.push_back (std::to_string (v.value) + "/" + std::to_string (v.bytesUsed) + (v.isValid() ? "v" : "x"));

        // A whole message as its bytes: the status byte any, at least the length it takes.
        bytes[0] = (std::uint8_t) (0x80 + rng() % 128);
        int len = bytes[0] >= 0xf0 ? 3 + (int) (rng() % 13) : M::getMessageLengthFromFirstByte (bytes[0]);
        if (bytes[0] == 0xff) { bytes[1] = (std::uint8_t) (rng() % 0x80); bytes[2] = (std::uint8_t) (rng() % 16); len = std::max (len, 3); }
        if (bytes[0] == 0xf0) bytes[1] = (rng() % 3 == 0) ? 0x7f : bytes[1] & 0x7f;
        if (len < 3) for (int i = len; i < 16; ++i) bytes[i] = 0;
        add (M (bytes, std::max (len, 3), 0.5 * round));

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
        int used = -9;
        const M m (stream, avail, used, last, 2.0, embedded);
        out.push_back (std::to_string (used) + " " + (m.getRawDataSize() > 0 ? describe (m) : std::to_string (m.getRawDataSize())));
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own MIDI message makes the same bytes as JUCE's MidiMessage from every maker, and gives the same answers, words and names")
{
   #if KALIBRE_TESTS_ASK_JUCE
    const auto juces = messageLines<juce::MidiMessage>();
   #else
    const std::vector<std::string> juces;
   #endif
    CHECK_EQ (apartOnThisSystem ("sound-types/midi-messages", messageLines<kf::midi::Message>(), juces), 0);
}

namespace
{
// Through random notes, settings and rates: a line a round, the fingerprint of every sample's
// bits, every buffer's and whether it's still going.
template <typename Envelope, typename Buffer>
std::vector<std::string> envelopeLines (int& samples)
{
    std::vector<std::string> out;
    std::mt19937 rng (1201);
    auto time = [&] { const int r = (int) (rng() % 6); return r == 0 ? 0.0f : r == 1 ? -0.01f : (float) (rng() % 1000) / 997.0f; };
    for (int round = 0; round < 300; ++round)
    {
        Hash h;
        Envelope e;
        const double rate = (double) (8000 + rng() % 184000);
        e.setSampleRate (rate);
        for (int step = 0; step < 40; ++step)
        {
            switch (rng() % 8)
            {
                case 0: e.noteOn(); break;
                case 1: e.noteOff(); break;
                case 2:
                {
                    const float a = time(), d = time(), s = (float) (rng() % 1100) / 1000.0f, r = time();
                    e.setParameters ({ a, d, s, r });
                    break;
                }
                case 3: if (rng() % 10 == 0) e.reset(); break;
                case 4:
                {
                    Buffer b (2, 64);
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < 64; ++i)
                            b.setSample (c, i, (float) ((rng() % 2001) / 1000.0 - 1.0));
                    const int start = (int) (rng() % 32), n = (int) (rng() % 32);
                    e.applyEnvelopeToBuffer (b, start, n);
                    for (int c = 0; c < 2; ++c) h.add (b.getReadPointer (c), 64 * sizeof (float));
                    break;
                }
                default: break;
            }
            for (int i = (int) (rng() % 3000); i > 0; --i)
            {
                h.add (e.getNextSample());
                ++samples;
            }
            h.add (e.isActive());
        }
        out.push_back (h.hex());
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own envelope (ADSR) gives JUCE's samples bit for bit, through random notes, changes of setting and rate, and on a buffer")
{
    int samples = 0, juceSamples = 0;
   #if KALIBRE_TESTS_ASK_JUCE
    const auto juces = envelopeLines<juce::ADSR, juce::AudioBuffer<float>> (juceSamples);
   #else
    const std::vector<std::string> juces;
   #endif
    const auto ours = envelopeLines<kf::audio::ADSR, kf::audio::Buffer<float>> (samples);
    std::printf ("    envelope: %d samples\n", samples);
    CHECK (samples > 1000000);
    CHECK_EQ (apartOnThisSystem ("sound-types/envelope", ours, juces), 0);
}

namespace
{
struct OwnSums
{
    static float gainToDecibels (float g, float floor) { return kf::audio::gainToDecibels (g, floor); }
    static float gainToDecibels (float g) { return kf::audio::gainToDecibels (g); }
    static double gainToDecibels (double g, double floor) { return kf::audio::gainToDecibels (g, floor); }
    static float decibelsToGain (float db, float floor) { return kf::audio::decibelsToGain (db, floor); }
    template <typename T> static void add (T* to, const T* from, int n) { kf::audio::vec::add (to, from, n); }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceSums
{
    static float gainToDecibels (float g, float floor) { return juce::Decibels::gainToDecibels (g, floor); }
    static float gainToDecibels (float g) { return juce::Decibels::gainToDecibels (g); }
    static double gainToDecibels (double g, double floor) { return juce::Decibels::gainToDecibels (g, floor); }
    static float decibelsToGain (float db, float floor) { return juce::Decibels::decibelsToGain (db, floor); }
    template <typename T> static void add (T* to, const T* from, int n) { juce::FloatVectorOperations::add (to, from, n); }
};
#endif

// Decibels both ways, 200,000 made by chance (a line a thousand), then blocks added (a line each).
template <typename Sums>
std::vector<std::string> sumLines()
{
    std::vector<std::string> out;
    std::mt19937 rng (77);
    Hash h;
    for (int i = 0; i < 200000; ++i)
    {
        // Each drawn a step of its own (the order of a call's arguments is the compiler's).
        const double fraction = (double) (rng() % 100000) / 100000.0;
        const int exponent = (int) (rng() % 60) - 50;
        const float sign = rng() % 20 == 0 ? -1.0f : 1.0f;
        const float g = (float) std::ldexp (fraction, exponent) * sign;
        const float floor = -(float) (rng() % 200);
        h.add (Sums::gainToDecibels (g, floor));
        h.add (Sums::gainToDecibels (g));
        h.add (Sums::gainToDecibels ((double) g, (double) floor));
        const float db = (float) ((int) (rng() % 4000) - 3000) / 17.0f;
        h.add (Sums::decibelsToGain (db, floor));
        if (i % 1000 == 999) { out.push_back (h.hex()); h = {}; }
    }
    for (int round = 0; round < 500; ++round)
    {
        const int n = (int) (rng() % 300);
        std::vector<float> s (300), x (300);
        std::vector<double> sd (300), xd (300);
        for (int i = 0; i < 300; ++i)
        {
            s[(size_t) i] = (float) rng() / 1e9f - 2.0f;
            x[(size_t) i] = (float) rng() / 3e9f;
            sd[(size_t) i] = s[(size_t) i] * 1.000001;
            xd[(size_t) i] = x[(size_t) i] / 3.0;
        }
        const int off = (int) (rng() % 4);
        Sums::add (x.data() + off, s.data(), n - off > 0 ? n - off : 0);
        Sums::add (xd.data(), sd.data() + off, n - off > 0 ? n - off : 0);
        Hash b;
        b.add (x.data(), x.size() * sizeof (float));
        b.add (xd.data(), xd.size() * sizeof (double));
        out.push_back (b.hex());
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own decibels, block add and no-denormals switch answer as JUCE's Decibels, FloatVectorOperations::add and ScopedNoDenormals")
{
   #if KALIBRE_TESTS_ASK_JUCE
    const auto juces = sumLines<JuceSums>();
   #else
    const std::vector<std::string> juces;
   #endif
    CHECK_EQ (apartOnThisSystem ("sound-types/decibels-and-adds", sumLines<OwnSums>(), juces), 0);

    const auto before = kf::audio::getFpStatusRegister();
    std::intptr_t insideMine = 0;
    // Kept as they're made, inside each switch's reach (volatile): an optimised build may
    // otherwise do the sum where it likes.
    volatile float tinyMine = 0;
    volatile float small = 1.0e-38f, half = 0.001f;
    {
        const kf::audio::ScopedNoDenormals no;
        insideMine = kf::audio::getFpStatusRegister();
        tinyMine = small * half;
    }
    CHECK_EQ ((long long) kf::audio::getFpStatusRegister(), (long long) before);
    CHECK (insideMine != before);
    // The bits JUCE's switch turned on, kept per system (the register is the system's).
    std::vector<std::string> juceSwitch;
   #if KALIBRE_TESTS_ASK_JUCE
    std::intptr_t insideTheirs = 0;
    volatile float tinyTheirs = 0;
    {
        const juce::ScopedNoDenormals no;
        insideTheirs = kf::audio::getFpStatusRegister();   // JUCE keeps its reader private
        tinyTheirs = small * half;
    }
    CHECK_EQ ((long long) kf::audio::getFpStatusRegister(), (long long) before);
    // Flushed where JUCE's flushes: CI's Mac (Build 897) let the tiny number through with
    // JUCE's switch as with Kalibre's, the same register set by both (so not kept: the machine's).
    if (tinyTheirs == 0.0f) CHECK_EQ ((float) tinyMine, 0.0f);
    CHECK_EQ ((float) tinyTheirs, (float) tinyMine);
    std::printf ("    a tiny product inside the switch: JUCE's %g, Kalibre's %g\n", (double) tinyTheirs, (double) tinyMine);
    juceSwitch.push_back ("turned on " + std::to_string ((long long) (insideTheirs ^ before)));
   #endif
    const auto kept = refs::juceWordsOnThisSystem ("sound-types/no-denormals", juceSwitch);
    CHECK_EQ (std::vector<std::string> { "turned on " + std::to_string ((long long) (insideMine ^ before)) }, kept);
    std::printf ("    status register %lld, inside %lld; a tiny product %g\n", (long long) before, (long long) insideMine, (double) tinyMine);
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

// Random messages on random ticks.
template <typename M, typename Add>
void randomTrack (std::mt19937& rng, Add&& add)
{
    const int n = (int) (rng() % 60);
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) (rng() % 40) * (rng() % 3 == 0 ? 0.5 : 10.0);
        const int c = 1 + (int) (rng() % 3), note = 60 + (int) (rng() % 4);
        switch (rng() % 9)
        {
            case 0: case 1: case 2: { const int v = (int) (rng() % 128); add (M::noteOn (c, note, (std::uint8_t) v), t, true); break; }
            case 3: case 4: add (M::noteOff (c, note), t, false); break;
            case 5: { const int v = (int) (rng() % 128); add (M::controllerEvent (c, 7, v), t, false); break; }
            case 6: { const int us = 300000 + (int) (rng() % 400000); add (M::tempoMetaEvent (us), t, false); break; }
            case 7: { const std::uint8_t body[] = { 1, 2, 3, (std::uint8_t) (rng() % 128) }; add (M::createSysExMessage (body, 4), t, false); break; }
            default: add (M::timeSignatureMetaEvent (3, 8), t, false); break;
        }
    }
}

// 400 files made by chance on one side's types: each track and what the sequence's calls
// make of it, the file's bytes, and the file read back, cut short, changed, wrapped, rubbish.
template <typename M, typename Seq, typename File, typename Out, typename In>
std::vector<std::string> fileLines (int& filesWritten)
{
    std::vector<std::string> out;
    std::mt19937 rng (2026);
    for (int round = 0; round < 400; ++round)
    {
        File f;
        const int format = round % 5 == 0 ? -1 : (int) (24 + rng() % 1000);
        if (format < 0) f.setSmpteTimeFormat (25, 40);
        else f.setTicksPerQuarterNote (format);
        const int numTracks = 1 + (int) (rng() % 4);
        for (int t = 0; t < numTracks; ++t)
        {
            Seq s;
            randomTrack<M> (rng, [&] (const M& m, double time, bool adjust)
            {
                if (adjust) s.addEvent (m, time);
                else s.addEvent (m.withTimeStamp (time));
            });
            if (rng() % 2) s.updateMatchedPairs();
            out.push_back (listed (s));
            // The sequence's other calls.
            {
                Seq a (s), b;
                a.addSequence (s, 3.0);
                b.addSequence (s, -5.0, 10.0, 200.0);
                a.addTimeToMessages (1.5);
                a.updateMatchedPairs();
                if (a.getNumEvents() > 2) a.deleteEvent (1, true);
                Seq c;
                a.extractMidiChannelMessages (2, c, true);
                a.extractSysExMessages (c);
                b.deleteMidiChannelMessages (1);
                b.deleteSysExMessages();
                // Matched again after deleting, as JUCE asks: its note-on whose note-off was deleted
                // still points at the freed one (read back as garbage, or as a new event made at the
                // same address); Kalibre's lets go of it (MidiFile.h says so).
                a.updateMatchedPairs();
                b.updateMatchedPairs();
                out.push_back (listed (a) + listed (b) + listed (c));
                Seq d;
                d = a;
                out.push_back (listed (d));
            }
            f.addTrack (s);
        }
        Seq tempo;
        f.findAllTempoEvents (tempo);
        f.findAllTimeSigEvents (tempo);
        f.findAllKeySigEvents (tempo);
        out.push_back (listed (tempo));

        // Written: its bytes.
        const int type = (int) (rng() % 3);
        Out written;
        CHECK (f.writeTo (written, type));
        const std::string bytes ((const char*) written.getData(), written.getDataSize());
        out.push_back (bytes);
        ++filesWritten;

        // Read back, then broken: cut short, bytes changed, wrapped in RIFF, rubbish.
        std::vector<std::string> inputs { bytes };
        std::string cut = bytes.substr (0, rng() % (bytes.size() + 1));
        inputs.push_back (cut);
        std::string changed = bytes;
        for (int i = 0; i < 4 && ! changed.empty(); ++i)
        {
            const char v = (char) rng();   // an assignment's right side comes first (C++17)
            const auto at = rng() % changed.size();
            changed[at] = v;
        }
        inputs.push_back (changed);
        inputs.push_back (std::string ("RIFF\0\0\0\0RMIDdata") + bytes);   // only "RIFF": the text stops at its first zero, as it always has
        std::string rubbish (rng() % 64, '\0');
        for (auto& ch : rubbish) ch = (char) rng();
        inputs.push_back (std::string ("MThd") + rubbish);
        inputs.push_back ({});
        for (const auto& in : inputs)
            for (bool offs : { true, false })
            {
                File r;
                int readType = -1;
                In stream (in.data(), in.size(), false);
                const bool ok = r.readFrom (stream, offs, &readType);
                out.push_back (listedFile (r, ok, readType));
                if (ok)
                {
                    r.convertTimestampTicksToSeconds();
                    out.push_back (listedFile (r, ok, readType));
                }
            }
    }
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's own MIDI sequence and MIDI file keep, match, write and read as JUCE's MidiMessageSequence and MidiFile, byte for byte, broken files too")
{
    int filesWritten = 0, juceFiles = 0;
   #if KALIBRE_TESTS_ASK_JUCE
    const auto juces = fileLines<juce::MidiMessage, juce::MidiMessageSequence, juce::MidiFile, juce::MemoryOutputStream, juce::MemoryInputStream> (juceFiles);
   #else
    const std::vector<std::string> juces;
   #endif
    const auto ours = fileLines<kf::midi::Message, kf::midi::Sequence, kf::midi::MidiFile, kf::MemoryOutputStream, kf::MemoryInputStream> (filesWritten);
    CHECK_EQ (apartOnThisSystem ("sound-types/midi-files", ours, juces), 0);
    CHECK_EQ (filesWritten, 400);
}
