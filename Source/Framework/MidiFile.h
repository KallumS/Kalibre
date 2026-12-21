/*
    kf::midi::Sequence and kf::midi::MidiFile - MIDI messages in time order,
    and a Standard MIDI File (.mid) read and written, Kalibre's own (stage 6,
    decision 0199, layer 7, piece 5a). docs/framework/midi-file.md.

    Written for Kalibre (decision 0201), from the Standard MIDI File
    specification and what Kalibre has always done: an event added goes after
    any at the same time; a sequence's note-ons find their note-offs (one made
    where a note starts again before it ended); a file read with a RIFF
    wrapper or without, a track's running status, a SysEx's length, at one
    time note-offs before note-ons, every chunk accounted for or the file
    refused; written byte for byte as before (running status, a SysEx's
    length, an end of track added). A note-on whose note-off was deleted
    forgets it. Held to the answers kept from JUCE's on files it wrote and on
    random and broken bytes (Tests/App/TestOwnSoundTypes.cpp).

    No threads. Not for the audio thread: they allocate.
*/

#pragma once

#include "MidiMessage.h"
#include "Streams.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kf::midi
{

class Sequence
{
public:
    struct MidiEventHolder
    {
        explicit MidiEventHolder (const Message& m) : message (m) {}
        explicit MidiEventHolder (Message&& m) : message (std::move (m)) {}
        Message message;
        MidiEventHolder* noteOffObject = nullptr;   // the matching note-off, after updateMatchedPairs
    };

    Sequence() = default;
    Sequence (const Sequence&);
    Sequence& operator= (const Sequence&);
    Sequence (Sequence&& other) noexcept : list (std::move (other.list)) { other.list.clear(); }
    Sequence& operator= (Sequence&& other) noexcept { if (this != &other) { clear(); list.swap (other.list); } return *this; }
    ~Sequence() { clear(); }

    void clear();
    int getNumEvents() const noexcept { return (int) list.size(); }
    MidiEventHolder* getEventPointer (int index) const noexcept;   // nullptr outside
    // Iterated: each an event's holder.
    MidiEventHolder* const* begin() const noexcept { return list.data(); }
    MidiEventHolder* const* end() const noexcept { return begin() + list.size(); }

    double getTimeOfMatchingKeyUp (int index) const noexcept;
    int getIndexOfMatchingKeyUp (int index) const noexcept;
    int getIndexOf (const MidiEventHolder*) const noexcept;
    int getNextIndexAtTime (double timeStamp) const noexcept;
    double getStartTime() const noexcept;
    double getEndTime() const noexcept;
    double getEventTime (int index) const noexcept;

    MidiEventHolder* addEvent (const Message& newMessage, double timeAdjustment = 0);
    MidiEventHolder* addEvent (Message&& newMessage, double timeAdjustment = 0);
    void deleteEvent (int index, bool deleteMatchingNoteUp);
    void addSequence (const Sequence& other, double timeAdjustment);
    void addSequence (const Sequence& other, double timeAdjustment, double firstAllowableTime, double endOfAllowableDestTimes);
    void updateMatchedPairs() noexcept;
    void sort() noexcept;
    void addTimeToMessages (double deltaTime) noexcept;
    void extractMidiChannelMessages (int channelNumberToExtract, Sequence& destSequence, bool alsoIncludeMetaEvents) const;
    void extractSysExMessages (Sequence& destSequence) const;
    void deleteMidiChannelMessages (int channelNumberToRemove);
    void deleteSysExMessages();
    void swapWith (Sequence& other) noexcept { list.swap (other.list); }

private:
    std::vector<MidiEventHolder*> list;   // owned
    MidiEventHolder* addEvent (MidiEventHolder*, double timeAdjustment);
    void remove (int index);
};

class MidiFile
{
public:
    MidiFile() = default;   // time format: 25 fps SMPTE, 40 ticks a frame (0xe728)
    MidiFile (const MidiFile&);
    MidiFile& operator= (const MidiFile&);
    MidiFile (MidiFile&&) noexcept = default;
    MidiFile& operator= (MidiFile&&) noexcept = default;

    int getNumTracks() const noexcept { return (int) tracks.size(); }
    const Sequence* getTrack (int index) const noexcept;   // nullptr outside
    void addTrack (const Sequence& trackSequence);
    void clear() { tracks.clear(); }

    short getTimeFormat() const noexcept { return timeFormat; }
    void setTicksPerQuarterNote (int ticksPerQuarterNote) noexcept { timeFormat = (short) ticksPerQuarterNote; }
    void setSmpteTimeFormat (int framesPerSecond, int subframeResolution) noexcept
    {
        timeFormat = (short) (((-framesPerSecond) << 8) | subframeResolution);
    }

    void findAllTempoEvents (Sequence& results) const;
    void findAllTimeSigEvents (Sequence& results) const;
    void findAllKeySigEvents (Sequence& results) const;
    double getLastTimestamp() const;

    // A file's bytes (at most 200 MB of the stream): false if it isn't a MIDI file
    // or its chunks don't add up. fileType, if given, is set to 0, 1 or 2 when it's read.
    bool readFrom (InputStream& source, bool createMatchingNoteOffs = true, int* fileType = nullptr);
    bool readFrom (const void* data, std::size_t size, bool createMatchingNoteOffs = true, int* fileType = nullptr);
    bool writeTo (OutputStream& destination, int midiFileType = 1) const;
    void convertTimestampTicksToSeconds();

private:
    std::vector<std::unique_ptr<Sequence>> tracks;
    short timeFormat = (short) (unsigned short) 0xe728;
    void readNextTrack (const std::uint8_t* data, int size, bool createMatchingNoteOffs);
    bool writeTrack (OutputStream& mainOut, const Sequence& ms) const;
};

} // namespace kf::midi
