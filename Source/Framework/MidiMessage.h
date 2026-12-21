/*
    kf::midi::Message - one MIDI message and its time, Kalibre's own (stage 6,
    decision 0199, layer 7, piece 5a). docs/framework/midi-message.md explains
    it in full.

    Written for Kalibre (decision 0201), from the MIDI 1.0 standard and what
    Kalibre has always given: the same bytes from every maker (a channel kept
    to 1..16, a velocity to 0..127, a float velocity rounded to the nearest
    step), the same answers from every question, a message read from a stream
    (running status, SysEx with or without its length, meta events), and the
    same words (getDescription, note names, the General MIDI and controller
    names). Its calls keep the names Kalibre's code has always used. Held to
    the answers kept from JUCE's on every status byte and random bytes
    (Tests/App/TestOwnSoundTypes.cpp) and on its own (Tests/Framework/TestMidiMessage.cpp).

    Asking a short message for a byte past its end (data[2] of a one-byte
    message) reads 0: the bytes past the end are kept at 0.

    No threads. A message of 8 bytes or fewer is kept inside it; only a longer
    one (a SysEx, a meta event) allocates.
*/

#pragma once

#include "Text.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace kf::midi
{

class Message
{
public:
    // An empty SysEx (F0 F7).
    Message() noexcept;
    Message (int byte1, double timeStamp = 0) noexcept;
    Message (int byte1, int byte2, double timeStamp = 0) noexcept;
    Message (int byte1, int byte2, int byte3, double timeStamp = 0) noexcept;
    // Four bytes or more.
    template <typename... Data>
    Message (int byte1, int byte2, int byte3, int byte4, Data... otherBytes)
    {
        const std::uint8_t d[] = { (std::uint8_t) byte1, (std::uint8_t) byte2, (std::uint8_t) byte3,
                                   (std::uint8_t) byte4, static_cast<std::uint8_t> (otherBytes)... };
        assign (d, (int) sizeof (d));
    }
    Message (const void* data, int numBytes, double timeStamp = 0);
    // The next message in a stream (a MIDI file's track): numBytesUsed says how much it took.
    Message (const void* data, int maxBytesToUse, int& numBytesUsed, std::uint8_t lastStatusByte,
             double timeStamp = 0, bool sysexHasEmbeddedLength = true);

    Message (const Message&);
    Message (const Message&, double newTimeStamp);
    Message (Message&&) noexcept;
    Message& operator= (const Message&);
    Message& operator= (Message&&) noexcept;
    ~Message() noexcept;

    const std::uint8_t* getRawData() const noexcept { return data(); }
    int getRawDataSize() const noexcept { return size; }

    String getDescription() const;

    double getTimeStamp() const noexcept { return timeStamp; }
    void setTimeStamp (double t) noexcept { timeStamp = t; }
    void addToTimeStamp (double delta) noexcept { timeStamp += delta; }
    Message withTimeStamp (double newTimestamp) const;

    int getChannel() const noexcept;
    bool isForChannel (int channel) const noexcept;
    void setChannel (int channel) noexcept;

    bool isSysEx() const noexcept;
    const std::uint8_t* getSysExData() const noexcept;
    int getSysExDataSize() const noexcept;

    bool isNoteOn (bool returnTrueForVelocity0 = false) const noexcept;
    static Message noteOn (int channel, int noteNumber, float velocity) noexcept;
    static Message noteOn (int channel, int noteNumber, std::uint8_t velocity) noexcept;
    bool isNoteOff (bool returnTrueForNoteOnVelocity0 = true) const noexcept;
    static Message noteOff (int channel, int noteNumber, float velocity) noexcept;
    static Message noteOff (int channel, int noteNumber, std::uint8_t velocity) noexcept;
    static Message noteOff (int channel, int noteNumber) noexcept;
    bool isNoteOnOrOff() const noexcept;
    int getNoteNumber() const noexcept;
    void setNoteNumber (int newNoteNumber) noexcept;
    std::uint8_t getVelocity() const noexcept;
    float getFloatVelocity() const noexcept;
    void setVelocity (float newVelocity) noexcept;
    void multiplyVelocity (float scaleFactor) noexcept;

    bool isSustainPedalOn() const noexcept;
    bool isSustainPedalOff() const noexcept;
    bool isSostenutoPedalOn() const noexcept;
    bool isSostenutoPedalOff() const noexcept;
    bool isSoftPedalOn() const noexcept;
    bool isSoftPedalOff() const noexcept;

    bool isProgramChange() const noexcept;
    int getProgramChangeNumber() const noexcept;
    static Message programChange (int channel, int programNumber) noexcept;

    bool isPitchWheel() const noexcept;
    int getPitchWheelValue() const noexcept;
    static Message pitchWheel (int channel, int position) noexcept;

    bool isAftertouch() const noexcept;
    int getAfterTouchValue() const noexcept;
    static Message aftertouchChange (int channel, int noteNumber, int aftertouchAmount) noexcept;

    bool isChannelPressure() const noexcept;
    int getChannelPressureValue() const noexcept;
    static Message channelPressureChange (int channel, int pressure) noexcept;

    bool isController() const noexcept;
    int getControllerNumber() const noexcept;
    int getControllerValue() const noexcept;
    bool isControllerOfType (int controllerType) const noexcept;
    static Message controllerEvent (int channel, int controllerType, int value) noexcept;

    bool isAllNotesOff() const noexcept;
    bool isAllSoundOff() const noexcept;
    bool isResetAllControllers() const noexcept;
    static Message allNotesOff (int channel) noexcept;
    static Message allSoundOff (int channel) noexcept;
    static Message allControllersOff (int channel) noexcept;

    bool isMetaEvent() const noexcept;
    int getMetaEventType() const noexcept;
    const std::uint8_t* getMetaEventData() const noexcept;
    int getMetaEventLength() const noexcept;
    bool isTrackMetaEvent() const noexcept;
    bool isEndOfTrackMetaEvent() const noexcept;
    static Message endOfTrack() noexcept;
    bool isTrackNameEvent() const noexcept;
    bool isTextMetaEvent() const noexcept;
    String getTextFromTextMetaEvent() const;
    static Message textMetaEvent (int type, const String& text);
    bool isTempoMetaEvent() const noexcept;
    double getTempoMetaEventTickLength (short timeFormat) const noexcept;
    double getTempoSecondsPerQuarterNote() const noexcept;
    static Message tempoMetaEvent (int microsecondsPerQuarterNote) noexcept;
    bool isTimeSignatureMetaEvent() const noexcept;
    void getTimeSignatureInfo (int& numerator, int& denominator) const noexcept;
    static Message timeSignatureMetaEvent (int numerator, int denominator);
    bool isKeySignatureMetaEvent() const noexcept;
    int getKeySignatureNumberOfSharpsOrFlats() const noexcept;
    bool isKeySignatureMajorKey() const noexcept;
    static Message keySignatureMetaEvent (int numberOfSharpsOrFlats, bool isMinorKey);
    bool isMidiChannelMetaEvent() const noexcept;
    int getMidiChannelMetaEventChannel() const noexcept;
    static Message midiChannelMetaEvent (int channel) noexcept;

    bool isActiveSense() const noexcept;
    bool isMidiStart() const noexcept;
    static Message midiStart() noexcept;
    bool isMidiContinue() const noexcept;
    static Message midiContinue() noexcept;
    bool isMidiStop() const noexcept;
    static Message midiStop() noexcept;
    bool isMidiClock() const noexcept;
    static Message midiClock() noexcept;
    bool isSongPositionPointer() const noexcept;
    int getSongPositionPointerMidiBeat() const noexcept;
    static Message songPositionPointer (int positionInMidiBeats) noexcept;

    bool isQuarterFrame() const noexcept;
    int getQuarterFrameSequenceNumber() const noexcept;
    int getQuarterFrameValue() const noexcept;
    static Message quarterFrame (int sequenceNumber, int value) noexcept;

    enum SmpteTimecodeType { fps24 = 0, fps25 = 1, fps30drop = 2, fps30 = 3 };
    bool isFullFrame() const noexcept;
    void getFullFrameParameters (int& hours, int& minutes, int& seconds, int& frames,
                                 SmpteTimecodeType& timecodeType) const noexcept;
    static Message fullFrame (int hours, int minutes, int seconds, int frames, SmpteTimecodeType timecodeType);

    enum MidiMachineControlCommand
    {
        mmc_stop = 1, mmc_play = 2, mmc_deferredplay = 3, mmc_fastforward = 4,
        mmc_rewind = 5, mmc_recordStart = 6, mmc_recordStop = 7, mmc_pause = 9
    };
    bool isMidiMachineControlMessage() const noexcept;
    MidiMachineControlCommand getMidiMachineControlCommand() const noexcept;
    static Message midiMachineControlCommand (MidiMachineControlCommand command);

    struct MidiMachineControlGoto
    {
        std::uint8_t deviceId = 0, hours = 0, minutes = 0, seconds = 0, frames = 0, subframes = 0;
    };
    bool isMidiMachineControlGoto (int& hours, int& minutes, int& seconds, int& frames) const noexcept;
    std::optional<MidiMachineControlGoto> getMidiMachineControlGoto() const noexcept;
    static Message midiMachineControlGoto (int hours, int minutes, int seconds, int frames);
    static Message midiMachineControlGoto (MidiMachineControlGoto);

    static Message masterVolume (float volume);
    static Message createSysExMessage (const void* sysexData, int dataSize);

    struct VariableLengthValue
    {
        VariableLengthValue() = default;
        VariableLengthValue (int v, int bytes) : value (v), bytesUsed (bytes) {}
        bool isValid() const noexcept { return bytesUsed > 0; }
        int value = 0, bytesUsed = 0;
    };
    static VariableLengthValue readVariableLengthValue (const std::uint8_t* data, int maxBytesToUse) noexcept;
    static int getMessageLengthFromFirstByte (std::uint8_t firstByte) noexcept;

    static String getMidiNoteName (int noteNumber, bool useSharps, bool includeOctaveNumber, int octaveNumForMiddleC);
    static double getMidiNoteInHertz (int noteNumber, double frequencyOfA = 440.0) noexcept;
    static bool isMidiNoteBlack (int noteNumber) noexcept;
    static const char* getGMInstrumentName (int midiInstrumentNumber);
    static const char* getGMInstrumentBankName (int midiBankNumber);
    static const char* getRhythmInstrumentName (int midiNoteNumber);
    static const char* getControllerName (int controllerNumber);
    static std::uint8_t floatValueToMidiByte (float valueBetween0and1) noexcept;
    static std::uint16_t pitchbendToPitchwheelPos (float pitchbendInSemitones, float pitchbendRangeInSemitones) noexcept;

private:
    static constexpr int inlineBytes = 8;
    std::uint8_t inlined[inlineBytes] {};
    std::uint8_t* heap = nullptr;
    double timeStamp = 0;
    int size = 0;

    bool onHeap() const noexcept { return size > inlineBytes; }
    std::uint8_t* data() const noexcept { return onHeap() ? heap : const_cast<std::uint8_t*> (inlined); }
    std::uint8_t* allocate (int bytes);   // sets size
    void assign (const std::uint8_t* bytes, int numBytes);
    void release() noexcept;
};

} // namespace kf::midi
