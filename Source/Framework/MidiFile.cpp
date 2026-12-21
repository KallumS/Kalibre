/*
    kf::midi::Sequence and MidiFile (docs/framework/midi-file.md), written for
    Kalibre (decision 0201) from the Standard MIDI File specification and what
    MidiFile.h says each call does; held to the answers kept in
    Tests/App/References/sound-types (Tests/App/TestOwnSoundTypes.cpp).
*/

#include "MidiFile.h"

#include "Maths.h"

#include <algorithm>
#include <optional>

namespace kf::midi
{

//==============================================================================
// Sequence

Sequence::Sequence (const Sequence& other)
{
    list.reserve (other.list.size());
    for (const auto* e : other.list) list.push_back (new MidiEventHolder (e->message));
    // The same pairs, by position.
    for (int i = 0; i < (int) list.size(); ++i)
        if (const int off = other.getIndexOfMatchingKeyUp (i); off >= 0)
            list[(size_t) i]->noteOffObject = list[(size_t) off];
}

Sequence& Sequence::operator= (const Sequence& other)
{
    Sequence copy (other);
    swapWith (copy);
    return *this;
}

void Sequence::clear()
{
    for (auto* e : list) delete e;
    list.clear();
}

// Deleted, and forgotten by any note-on that pointed at it.
void Sequence::remove (int index)
{
    MidiEventHolder* const gone = list[(size_t) index];
    for (auto* e : list)
        if (e->noteOffObject == gone) e->noteOffObject = nullptr;
    list.erase (list.begin() + index);
    delete gone;
}

Sequence::MidiEventHolder* Sequence::getEventPointer (int index) const noexcept
{
    return index >= 0 && index < getNumEvents() ? list[(size_t) index] : nullptr;
}

double Sequence::getTimeOfMatchingKeyUp (int index) const noexcept
{
    const auto* e = getEventPointer (index);
    return e != nullptr && e->noteOffObject != nullptr ? e->noteOffObject->message.getTimeStamp() : 0.0;
}

// Its note-off's place, looked for from the note-on on.
int Sequence::getIndexOfMatchingKeyUp (int index) const noexcept
{
    const auto* e = getEventPointer (index);
    if (e == nullptr || e->noteOffObject == nullptr) return -1;
    const auto found = std::find (list.begin() + index, list.end(), e->noteOffObject);
    return found == list.end() ? -1 : (int) (found - list.begin());
}

int Sequence::getIndexOf (const MidiEventHolder* event) const noexcept
{
    const auto found = std::find (list.begin(), list.end(), event);
    return found == list.end() ? -1 : (int) (found - list.begin());
}

int Sequence::getNextIndexAtTime (double t) const noexcept
{
    const auto found = std::find_if (list.begin(), list.end(), [t] (const MidiEventHolder* e) { return e->message.getTimeStamp() >= t; });
    return (int) (found - list.begin());
}

double Sequence::getEventTime (int index) const noexcept
{
    const auto* e = getEventPointer (index);
    return e != nullptr ? e->message.getTimeStamp() : 0.0;
}

double Sequence::getStartTime() const noexcept { return getEventTime (0); }
double Sequence::getEndTime() const noexcept   { return getEventTime (getNumEvents() - 1); }

// After every event at its time or earlier.
Sequence::MidiEventHolder* Sequence::addEvent (MidiEventHolder* added, double timeAdjustment)
{
    added->message.addToTimeStamp (timeAdjustment);
    const double t = added->message.getTimeStamp();
    auto place = list.end();
    while (place != list.begin() && (*(place - 1))->message.getTimeStamp() > t) --place;
    list.insert (place, added);
    return added;
}

Sequence::MidiEventHolder* Sequence::addEvent (const Message& m, double timeAdjustment) { return addEvent (new MidiEventHolder (m), timeAdjustment); }
Sequence::MidiEventHolder* Sequence::addEvent (Message&& m, double timeAdjustment)      { return addEvent (new MidiEventHolder (std::move (m)), timeAdjustment); }

void Sequence::deleteEvent (int index, bool deleteMatchingNoteUp)
{
    if (getEventPointer (index) == nullptr) return;
    if (deleteMatchingNoteUp) deleteEvent (getIndexOfMatchingKeyUp (index), false);
    remove (index);
}

void Sequence::addSequence (const Sequence& other, double timeAdjustment)
{
    for (const auto* e : other.list)
    {
        auto* copy = new MidiEventHolder (e->message);
        copy->message.addToTimeStamp (timeAdjustment);
        list.push_back (copy);
    }
    sort();
}

// Those that land from firstAllowableTime up to (not at) endOfAllowableDestTimes.
void Sequence::addSequence (const Sequence& other, double timeAdjustment, double firstAllowableTime, double endOfAllowableDestTimes)
{
    for (const auto* e : other.list)
    {
        const double t = e->message.getTimeStamp() + timeAdjustment;
        if (t < firstAllowableTime || t >= endOfAllowableDestTimes) continue;
        auto* copy = new MidiEventHolder (e->message);
        copy->message.setTimeStamp (t);
        list.push_back (copy);
    }
    sort();
}

void Sequence::sort() noexcept
{
    std::stable_sort (list.begin(), list.end(), [] (const MidiEventHolder* a, const MidiEventHolder* b)
                      { return a->message.getTimeStamp() < b->message.getTimeStamp(); });
}

// Each note-on's note-off: the first later event of its note and channel that ends a note.
// Where the note starts again first, a note-off is made there, at that moment, for it.
void Sequence::updateMatchedPairs() noexcept
{
    for (size_t i = 0; i < list.size(); ++i)
    {
        auto* on = list[i];
        if (! on->message.isNoteOn()) continue;
        on->noteOffObject = nullptr;
        const int note = on->message.getNoteNumber(), channel = on->message.getChannel();

        for (size_t j = i + 1; j < list.size(); ++j)
        {
            const Message& later = list[j]->message;
            if (later.getNoteNumber() != note || later.getChannel() != channel) continue;
            if (later.isNoteOff())
            {
                on->noteOffObject = list[j];
                break;
            }
            if (later.isNoteOn())
            {
                auto* made = new MidiEventHolder (Message::noteOff (channel, note));
                made->message.setTimeStamp (later.getTimeStamp());
                list.insert (list.begin() + (std::ptrdiff_t) j, made);
                on->noteOffObject = made;
                break;
            }
        }
    }
}

void Sequence::addTimeToMessages (double delta) noexcept
{
    if (kf::approximatelyEqual (delta, 0.0)) return;
    for (auto* e : list) e->message.addToTimeStamp (delta);
}

void Sequence::extractMidiChannelMessages (int channel, Sequence& into, bool alsoIncludeMetaEvents) const
{
    for (const auto* e : list)
        if (e->message.isForChannel (channel) || (alsoIncludeMetaEvents && e->message.isMetaEvent()))
            into.addEvent (e->message);
}

void Sequence::extractSysExMessages (Sequence& into) const
{
    for (const auto* e : list)
        if (e->message.isSysEx()) into.addEvent (e->message);
}

void Sequence::deleteMidiChannelMessages (int channel)
{
    for (int i = getNumEvents() - 1; i >= 0; --i)
        if (list[(size_t) i]->message.isForChannel (channel)) remove (i);
}

void Sequence::deleteSysExMessages()
{
    for (int i = getNumEvents() - 1; i >= 0; --i)
        if (list[(size_t) i]->message.isSysEx()) remove (i);
}

//==============================================================================
// Reading and writing a file

namespace
{
constexpr std::uint32_t tag (const char (&name)[5])
{
    return (std::uint32_t) (std::uint8_t) name[0] << 24 | (std::uint32_t) (std::uint8_t) name[1] << 16
         | (std::uint32_t) (std::uint8_t) name[2] << 8 | (std::uint32_t) (std::uint8_t) name[3];
}

// Big-endian numbers off the front of what's left of the file.
struct Reader
{
    const std::uint8_t* at;
    std::size_t left;

    std::optional<std::uint32_t> u32()
    {
        if (left < 4) return std::nullopt;
        const std::uint32_t v = (std::uint32_t) at[0] << 24 | (std::uint32_t) at[1] << 16 | (std::uint32_t) at[2] << 8 | at[3];
        at += 4;
        left -= 4;
        return v;
    }
    std::optional<std::uint16_t> u16()
    {
        if (left < 2) return std::nullopt;
        const auto v = (std::uint16_t) (at[0] << 8 | at[1]);
        at += 2;
        left -= 2;
        return v;
    }
};

// Seven bits a byte, the first byte the highest, each but the last marked with its top bit.
void writeVariableLength (OutputStream& out, std::uint32_t value)
{
    std::uint8_t groups[5];
    int n = 0;
    do { groups[n++] = (std::uint8_t) (value & 0x7f); value >>= 7; } while (value != 0);
    while (--n > 0) out.writeByte ((char) (groups[n] | 0x80));
    out.writeByte ((char) groups[0]);
}

struct Header
{
    short fileType = 0, tracks = 0, timeFormat = 0;
};

// "MThd" (or a RIFF file with it in its first eight words after "RIFF"), its length (no
// more than is left), the file type (0, 1 or 2; type 0 with one track), the tracks, the time format.
std::optional<Header> readHeader (Reader& r)
{
    auto word = r.u32();
    if (! word) return std::nullopt;
    if (*word == tag ("RIFF"))
    {
        for (int n = 0; n < 8 && word != tag ("MThd"); ++n)
            if (! (word = r.u32())) return std::nullopt;
    }
    if (*word != tag ("MThd")) return std::nullopt;

    const auto length = r.u32();
    if (! length || *length > r.left) return std::nullopt;
    const auto type = r.u16();
    if (! type || *type > 2) return std::nullopt;
    const auto tracks = r.u16();
    if (! tracks || (*type == 0 && *tracks != 1)) return std::nullopt;
    const auto format = r.u16();
    if (! format) return std::nullopt;
    return Header { (short) *type, (short) *tracks, (short) *format };
}

// One track's events, each at its time in ticks, running status carried on.
Sequence eventsOf (const std::uint8_t* at, int left)
{
    Sequence events;
    double ticks = 0;
    std::uint8_t runningStatus = 0;
    while (left > 0)
    {
        const auto delta = Message::readVariableLengthValue (at, left);
        if (! delta.isValid()) break;
        at += delta.bytesUsed;
        left -= delta.bytesUsed;
        ticks += delta.value;
        if (left <= 0) break;

        int used = 0;
        const Message m (at, left, used, runningStatus, ticks);
        if (used <= 0) break;
        at += used;
        left -= used;
        events.addEvent (m);
        if ((m.getRawData()[0] & 0xf0) != 0xf0) runningStatus = m.getRawData()[0];
    }
    return events;
}

// Among events at one moment: while a note-on has a note-off of its note and channel later
// in the group, it changes places with the last such one, so notes end before they start
// again. It stops at the first note-on with no such note-off.
void noteOffsFirst (std::vector<Sequence::MidiEventHolder*>::iterator from, std::vector<Sequence::MidiEventHolder*>::iterator to)
{
    while (from != to)
    {
        auto on = std::find_if (from, to, [] (const auto* e) { return e->message.isNoteOn(); });
        if (on == to) return;
        const int channel = (*on)->message.getChannel(), note = (*on)->message.getNoteNumber();
        auto off = to;
        for (auto i = to; i != on + 1;)
        {
            --i;
            const Message& m = (*i)->message;
            if (m.getChannel() == channel && m.getNoteNumber() == note && m.isNoteOff()) { off = i; break; }
        }
        if (off == to) return;
        std::iter_swap (on, off);
        from = on + 1;
    }
}

// A time in ticks as seconds: by the frame rate for a time code format; otherwise through
// the tempo changes before it (120 BPM until the first).
double secondsAt (double ticks, const Sequence& tempoChanges, int timeFormat)
{
    if (timeFormat < 0) return ticks / (-(timeFormat >> 8) * (timeFormat & 0xff));

    const double tick = 1.0 / (timeFormat & 0x7fff);
    double secondsATick = 0.5 * tick, seconds = 0, from = 0;
    const int count = tempoChanges.getNumEvents();
    for (int i = 0; i < count; ++i)
    {
        const Message& m = tempoChanges.getEventPointer (i)->message;
        const double t = m.getTimeStamp();
        if (t >= ticks) break;
        seconds += (t - from) * secondsATick;
        from = t;
        if (m.isTempoMetaEvent()) secondsATick = tick * m.getTempoSecondsPerQuarterNote();
        // Every change at that moment, the last tempo winning.
        while (i + 1 < count && kf::approximatelyEqual (tempoChanges.getEventPointer (i + 1)->message.getTimeStamp(), t))
        {
            const Message& same = tempoChanges.getEventPointer (++i)->message;
            if (same.isTempoMetaEvent()) secondsATick = tick * same.getTempoSecondsPerQuarterNote();
        }
    }
    return seconds + (ticks - from) * secondsATick;
}
} // namespace

MidiFile::MidiFile (const MidiFile& other) : timeFormat (other.timeFormat)
{
    for (const auto& t : other.tracks) tracks.push_back (std::make_unique<Sequence> (*t));
}

MidiFile& MidiFile::operator= (const MidiFile& other)
{
    if (&other == this) return *this;
    std::vector<std::unique_ptr<Sequence>> copies;
    for (const auto& t : other.tracks) copies.push_back (std::make_unique<Sequence> (*t));
    tracks.swap (copies);
    timeFormat = other.timeFormat;
    return *this;
}

const Sequence* MidiFile::getTrack (int index) const noexcept
{
    return index >= 0 && index < getNumTracks() ? tracks[(size_t) index].get() : nullptr;
}

void MidiFile::addTrack (const Sequence& track) { tracks.push_back (std::make_unique<Sequence> (track)); }

namespace
{
template <typename Tracks, typename Test>
void collect (const Tracks& tracks, Sequence& into, Test test)
{
    for (const auto& track : tracks)
        for (const auto* e : *track)
            if (test (e->message)) into.addEvent (e->message);
}
} // namespace

void MidiFile::findAllTempoEvents (Sequence& into) const   { collect (tracks, into, [] (const Message& m) { return m.isTempoMetaEvent(); }); }
void MidiFile::findAllTimeSigEvents (Sequence& into) const { collect (tracks, into, [] (const Message& m) { return m.isTimeSignatureMetaEvent(); }); }
void MidiFile::findAllKeySigEvents (Sequence& into) const  { collect (tracks, into, [] (const Message& m) { return m.isKeySignatureMetaEvent(); }); }

double MidiFile::getLastTimestamp() const
{
    double last = 0.0;
    for (const auto& t : tracks) last = std::max (last, t->getEndTime());
    return last;
}

bool MidiFile::readFrom (InputStream& source, bool createMatchingNoteOffs, int* fileType)
{
    clear();
    constexpr std::int64_t largest = 200 * 1024 * 1024;   // no MIDI file is bigger
    std::string bytes;
    if (source.readIntoString (bytes, largest) == 0) return false;
    return readFrom (bytes.data(), bytes.size(), createMatchingNoteOffs, fileType);
}

// Its header, then as many chunks as it says it has tracks ("MTrk" read, any other passed
// over), each wholly there; and nothing after them.
bool MidiFile::readFrom (const void* bytes, std::size_t size, bool createMatchingNoteOffs, int* fileType)
{
    clear();
    if (size == 0) return false;
    Reader r { static_cast<const std::uint8_t*> (bytes), size };
    const auto header = readHeader (r);
    if (! header) return false;
    timeFormat = header->timeFormat;

    for (int n = 0; n < header->tracks; ++n)
    {
        const auto kind = r.u32();
        const auto length = kind ? r.u32() : std::nullopt;
        if (! length || *length > r.left) return false;
        if (*kind == tag ("MTrk")) readNextTrack (r.at, (int) *length, createMatchingNoteOffs);
        r.at += *length;
        r.left -= *length;
    }
    if (r.left != 0) return false;
    if (fileType != nullptr) *fileType = header->fileType;
    return true;
}

void MidiFile::readNextTrack (const std::uint8_t* data, int size, bool createMatchingNoteOffs)
{
    Sequence events = eventsOf (data, size);
    events.sort();

    std::vector<Sequence::MidiEventHolder*> order (events.begin(), events.end());
    for (auto group = order.begin(); group != order.end();)
    {
        const double t = (*group)->message.getTimeStamp();
        const auto next = std::find_if (group, order.end(), [t] (const auto* e) { return e->message.getTimeStamp() != t; });
        noteOffsFirst (group, next);
        group = next;
    }

    Sequence track;
    for (const auto* e : order) track.addEvent (e->message);   // already in time order
    if (createMatchingNoteOffs) track.updateMatchedPairs();
    addTrack (track);
}

void MidiFile::convertTimestampTicksToSeconds()
{
    Sequence changes;
    findAllTempoEvents (changes);
    findAllTimeSigEvents (changes);
    if (timeFormat == 0) return;
    for (auto& track : tracks)
        for (auto* e : *track)
            e->message.setTimeStamp (secondsAt (e->message.getTimeStamp(), changes, timeFormat));
}

bool MidiFile::writeTo (OutputStream& out, int midiFileType) const
{
    const bool header = out.writeIntBigEndian ((int) tag ("MThd")) && out.writeIntBigEndian (6)
                     && out.writeShortBigEndian ((short) midiFileType) && out.writeShortBigEndian ((short) tracks.size())
                     && out.writeShortBigEndian (timeFormat);
    if (! header) return false;
    for (const auto& t : tracks)
        if (! writeTrack (out, *t)) return false;
    out.flush();
    return true;
}

// Each event: the ticks since the one before (never fewer than none), then its bytes, the
// status left out where it's the one before's (running status, channel messages only), a
// SysEx with its length after the F0. An end of track added if it has none.
bool MidiFile::writeTrack (OutputStream& file, const Sequence& events) const
{
    MemoryOutputStream out;
    int previousTick = 0;
    std::uint8_t previousStatus = 0;
    bool ended = false;

    for (int i = 0; i < events.getNumEvents(); ++i)
    {
        const Message& m = events.getEventPointer (i)->message;
        ended = ended || m.isEndOfTrackMetaEvent();

        const int tick = kf::roundToInt (m.getTimeStamp());
        writeVariableLength (out, (std::uint32_t) std::max (0, tick - previousTick));
        previousTick = tick;

        const std::uint8_t* bytes = m.getRawData();
        int count = m.getRawDataSize();
        const std::uint8_t status = bytes[0];
        const bool runningOn = i > 0 && status == previousStatus && (status & 0xf0) != 0xf0 && count > 1;
        if (runningOn || status == 0xf0)
        {
            if (status == 0xf0 && ! runningOn) out.writeByte ((char) status);
            ++bytes;
            --count;
            if (status == 0xf0) writeVariableLength (out, (std::uint32_t) count);
        }
        out.write (bytes, (std::size_t) count);
        previousStatus = status;
    }

    if (! ended)
    {
        out.writeByte (0);
        const Message end = Message::endOfTrack();
        out.write (end.getRawData(), (std::size_t) end.getRawDataSize());
    }

    if (! file.writeIntBigEndian ((int) tag ("MTrk")) || ! file.writeIntBigEndian ((int) out.getDataSize())) return false;
    file.write (out.getData(), out.getDataSize());
    return true;
}

} // namespace kf::midi
