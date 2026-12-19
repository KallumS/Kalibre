/*
    kf::midi::Sequence and MidiFile - JUCE's MidiMessageSequence and MidiFile
    (juce_MidiMessageSequence.cpp, juce_MidiFile.cpp, JUCE 9.0.5), each rule
    kept as JUCE has it. docs/framework/midi-file.md.
*/

#include "MidiFile.h"

#include "Maths.h"

#include <algorithm>
#include <iterator>
#include <optional>

namespace kf::midi
{

//==============================================================================
Sequence::Sequence (const Sequence& other)
{
    list.reserve (other.list.size());
    for (auto* e : other.list)
        list.push_back (new MidiEventHolder (e->message));

    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto noteOffIndex = other.getIndexOfMatchingKeyUp (i);
        if (noteOffIndex >= 0)
            list[(size_t) i]->noteOffObject = list[(size_t) noteOffIndex];
    }
}

Sequence& Sequence::operator= (const Sequence& other)
{
    Sequence copy (other);
    swapWith (copy);
    return *this;
}

void Sequence::clear()
{
    for (auto* e : list)
        delete e;
    list.clear();
}

void Sequence::remove (int index)
{
    // JUCE leaves a note-on pointing at a deleted note-off (its time then read from freed
    // memory); Kalibre's forgets it, so the note-on has no note-off, as one never matched.
    auto* gone = list[(size_t) index];
    for (auto* e : list)
        if (e->noteOffObject == gone)
            e->noteOffObject = nullptr;
    delete gone;
    list.erase (list.begin() + index);
}

Sequence::MidiEventHolder* Sequence::getEventPointer (int index) const noexcept
{
    return index >= 0 && index < (int) list.size() ? list[(size_t) index] : nullptr;
}

double Sequence::getTimeOfMatchingKeyUp (int index) const noexcept
{
    if (auto* meh = getEventPointer (index))
        if (auto* noteOff = meh->noteOffObject)
            return noteOff->message.getTimeStamp();
    return 0;
}

int Sequence::getIndexOfMatchingKeyUp (int index) const noexcept
{
    if (auto* meh = getEventPointer (index))
        if (auto* noteOff = meh->noteOffObject)
            for (int i = index; i < (int) list.size(); ++i)
                if (list[(size_t) i] == noteOff)
                    return i;
    return -1;
}

int Sequence::getIndexOf (const MidiEventHolder* event) const noexcept
{
    const auto it = std::find (list.begin(), list.end(), event);
    return it == list.end() ? -1 : (int) (it - list.begin());
}

int Sequence::getNextIndexAtTime (double timeStamp) const noexcept
{
    int i = 0;
    for (; i < (int) list.size(); ++i)
        if (list[(size_t) i]->message.getTimeStamp() >= timeStamp)
            break;
    return i;
}

double Sequence::getStartTime() const noexcept { return getEventTime (0); }
double Sequence::getEndTime() const noexcept { return getEventTime ((int) list.size() - 1); }

double Sequence::getEventTime (int index) const noexcept
{
    if (auto* meh = getEventPointer (index))
        return meh->message.getTimeStamp();
    return 0;
}

Sequence::MidiEventHolder* Sequence::addEvent (MidiEventHolder* newEvent, double timeAdjustment)
{
    newEvent->message.addToTimeStamp (timeAdjustment);
    const auto time = newEvent->message.getTimeStamp();
    int i = (int) list.size();

    while (--i >= 0)
        if (list[(size_t) i]->message.getTimeStamp() <= time)
            break;

    list.insert (list.begin() + (i + 1), newEvent);
    return newEvent;
}

Sequence::MidiEventHolder* Sequence::addEvent (const Message& newMessage, double timeAdjustment)
{
    return addEvent (new MidiEventHolder (newMessage), timeAdjustment);
}

Sequence::MidiEventHolder* Sequence::addEvent (Message&& newMessage, double timeAdjustment)
{
    return addEvent (new MidiEventHolder (std::move (newMessage)), timeAdjustment);
}

void Sequence::deleteEvent (int index, bool deleteMatchingNoteUp)
{
    if (index >= 0 && index < (int) list.size())
    {
        if (deleteMatchingNoteUp)
            deleteEvent (getIndexOfMatchingKeyUp (index), false);
        remove (index);
    }
}

void Sequence::addSequence (const Sequence& other, double timeAdjustment)
{
    for (auto* m : other)
    {
        auto* newOne = new MidiEventHolder (m->message);
        newOne->message.addToTimeStamp (timeAdjustment);
        list.push_back (newOne);
    }
    sort();
}

void Sequence::addSequence (const Sequence& other, double timeAdjustment, double firstAllowableTime, double endOfAllowableDestTimes)
{
    for (auto* m : other)
    {
        const auto t = m->message.getTimeStamp() + timeAdjustment;
        if (t >= firstAllowableTime && t < endOfAllowableDestTimes)
        {
            auto* newOne = new MidiEventHolder (m->message);
            newOne->message.setTimeStamp (t);
            list.push_back (newOne);
        }
    }
    sort();
}

void Sequence::sort() noexcept
{
    std::stable_sort (list.begin(), list.end(), [] (const MidiEventHolder* a, const MidiEventHolder* b)
    {
        return a->message.getTimeStamp() < b->message.getTimeStamp();
    });
}

void Sequence::updateMatchedPairs() noexcept
{
    for (int i = 0; i < (int) list.size(); ++i)
    {
        auto* meh = list[(size_t) i];
        auto& m1 = meh->message;

        if (m1.isNoteOn())
        {
            meh->noteOffObject = nullptr;
            const auto note = m1.getNoteNumber();
            const auto chan = m1.getChannel();
            const auto len = (int) list.size();

            for (int j = i + 1; j < len; ++j)
            {
                auto* meh2 = list[(size_t) j];
                auto& m = meh2->message;

                if (m.getNoteNumber() == note && m.getChannel() == chan)
                {
                    if (m.isNoteOff())
                    {
                        meh->noteOffObject = meh2;
                        break;
                    }

                    if (m.isNoteOn())
                    {
                        auto* newEvent = new MidiEventHolder (Message::noteOff (chan, note));
                        list.insert (list.begin() + j, newEvent);
                        newEvent->message.setTimeStamp (m.getTimeStamp());
                        meh->noteOffObject = newEvent;
                        break;
                    }
                }
            }
        }
    }
}

void Sequence::addTimeToMessages (double delta) noexcept
{
    if (! kf::approximatelyEqual (delta, 0.0))
        for (auto* m : list)
            m->message.addToTimeStamp (delta);
}

void Sequence::extractMidiChannelMessages (int channel, Sequence& dest, bool alsoIncludeMetaEvents) const
{
    for (auto* meh : list)
        if (meh->message.isForChannel (channel) || (alsoIncludeMetaEvents && meh->message.isMetaEvent()))
            dest.addEvent (meh->message);
}

void Sequence::extractSysExMessages (Sequence& dest) const
{
    for (auto* meh : list)
        if (meh->message.isSysEx())
            dest.addEvent (meh->message);
}

void Sequence::deleteMidiChannelMessages (int channel)
{
    for (int i = (int) list.size(); --i >= 0;)
        if (list[(size_t) i]->message.isForChannel (channel))
            remove (i);
}

void Sequence::deleteSysExMessages()
{
    for (int i = (int) list.size(); --i >= 0;)
        if (list[(size_t) i]->message.isSysEx())
            remove (i);
}

//==============================================================================
namespace
{
    constexpr std::uint32_t bigEndian (const char* four)
    {
        return ((std::uint32_t) (std::uint8_t) four[0] << 24) | ((std::uint32_t) (std::uint8_t) four[1] << 16)
             | ((std::uint32_t) (std::uint8_t) four[2] << 8) | (std::uint32_t) (std::uint8_t) four[3];
    }

    void writeVariableLengthInt (OutputStream& out, std::uint32_t v)
    {
        auto buffer = v & 0x7f;
        while ((v >>= 7) != 0)
        {
            buffer <<= 8;
            buffer |= ((v & 0x7f) | 0x80);
        }
        for (;;)
        {
            out.writeByte ((char) buffer);
            if (buffer & 0x80)
                buffer >>= 8;
            else
                break;
        }
    }

    std::optional<std::uint32_t> read32 (const std::uint8_t*& data, std::size_t& remaining)
    {
        if (remaining < 4)
            return {};
        const auto v = bigEndian (reinterpret_cast<const char*> (data));
        data += 4;
        remaining -= 4;
        return v;
    }

    std::optional<std::uint16_t> read16 (const std::uint8_t*& data, std::size_t& remaining)
    {
        if (remaining < 2)
            return {};
        const auto v = (std::uint16_t) ((data[0] << 8) | data[1]);
        data += 2;
        remaining -= 2;
        return v;
    }

    struct HeaderDetails
    {
        std::size_t bytesRead = 0;
        short timeFormat = 0, fileType = 0, numberOfTracks = 0;
    };

    std::optional<HeaderDetails> parseMidiHeader (const std::uint8_t* const initialData, const std::size_t maxSize)
    {
        auto* data = initialData;
        auto remaining = maxSize;
        auto ch = read32 (data, remaining);
        if (! ch)
            return {};

        if (*ch != bigEndian ("MThd"))
        {
            bool ok = false;
            if (*ch == bigEndian ("RIFF"))
            {
                for (int i = 0; i < 8; ++i)
                {
                    ch = read32 (data, remaining);
                    if (! ch)
                        return {};
                    if (*ch == bigEndian ("MThd"))
                    {
                        ok = true;
                        break;
                    }
                }
            }
            if (! ok)
                return {};
        }

        const auto bytesRemaining = read32 (data, remaining);
        if (! bytesRemaining || *bytesRemaining > remaining)
            return {};
        const auto fileType = read16 (data, remaining);
        if (! fileType || 2 < *fileType)
            return {};
        const auto numTracks = read16 (data, remaining);
        if (! numTracks || (*fileType == 0 && *numTracks != 1))
            return {};
        const auto timeFormat = read16 (data, remaining);
        if (! timeFormat)
            return {};

        HeaderDetails result;
        result.fileType = (short) *fileType;
        result.timeFormat = (short) *timeFormat;
        result.numberOfTracks = (short) *numTracks;
        result.bytesRead = maxSize - remaining;
        return result;
    }

    double convertTicksToSeconds (double time, const Sequence& tempoEvents, int timeFormat)
    {
        if (timeFormat < 0)
            return time / (-(timeFormat >> 8) * (timeFormat & 0xff));

        double lastTime = 0, correctedTime = 0;
        const auto tickLen = 1.0 / (timeFormat & 0x7fff);
        auto secsPerTick = 0.5 * tickLen;
        const auto numEvents = tempoEvents.getNumEvents();

        for (int i = 0; i < numEvents; ++i)
        {
            auto& m = tempoEvents.getEventPointer (i)->message;
            const auto eventTime = m.getTimeStamp();
            if (eventTime >= time)
                break;

            correctedTime += (eventTime - lastTime) * secsPerTick;
            lastTime = eventTime;

            if (m.isTempoMetaEvent())
                secsPerTick = tickLen * m.getTempoSecondsPerQuarterNote();

            while (i + 1 < numEvents)
            {
                auto& m2 = tempoEvents.getEventPointer (i + 1)->message;
                if (! kf::approximatelyEqual (m2.getTimeStamp(), eventTime))
                    break;
                if (m2.isTempoMetaEvent())
                    secsPerTick = tickLen * m2.getTempoSecondsPerQuarterNote();
                ++i;
            }
        }

        return correctedTime + (time - lastTime) * secsPerTick;
    }

    template <typename Tracks>
    void findAllMatchingEvents (const Tracks& tracks, Sequence& results, bool (Message::*method)() const noexcept)
    {
        for (auto& track : tracks)
            for (int j = 0; j < track->getNumEvents(); ++j)
            {
                auto& m = track->getEventPointer (j)->message;
                if ((m.*method)())
                    results.addEvent (m);
            }
    }

    Sequence readTrack (const std::uint8_t* data, int size)
    {
        double time = 0;
        std::uint8_t lastStatusByte = 0;
        Sequence result;

        while (size > 0)
        {
            const auto delay = Message::readVariableLengthValue (data, size);
            if (! delay.isValid())
                break;

            data += delay.bytesUsed;
            size -= delay.bytesUsed;
            time += delay.value;

            if (size <= 0)
                break;

            int messSize = 0;
            const Message mm (data, size, messSize, lastStatusByte, time);
            if (messSize <= 0)
                break;

            size -= messSize;
            data += messSize;
            result.addEvent (mm);

            const auto firstByte = *(mm.getRawData());
            if ((firstByte & 0xf0) != 0xf0)
                lastStatusByte = firstByte;
        }

        return result;
    }

    template <typename It>
    void reorderNoteOnsAfterNoteOffs (const It begin, const It end)
    {
        for (auto it = begin; it != end;)
        {
            const auto firstNoteOn = std::find_if (it, end, [] (const auto& x) { return x->message.isNoteOn(); });
            if (firstNoteOn == end)
                return;

            const auto channel = (*firstNoteOn)->message.getChannel();
            const auto noteNumber = (*firstNoteOn)->message.getNoteNumber();
            const auto rEnd = std::make_reverse_iterator (firstNoteOn);
            const auto lastNoteOff = std::find_if (std::make_reverse_iterator (end), rEnd, [&] (const auto& x)
            {
                return x->message.getChannel() == channel && x->message.getNoteNumber() == noteNumber && x->message.isNoteOff();
            });

            if (lastNoteOff == rEnd)
                return;

            std::iter_swap (firstNoteOn, std::prev (lastNoteOff.base()));
            it = std::next (firstNoteOn);
        }
    }
}

//==============================================================================
MidiFile::MidiFile (const MidiFile& other) : timeFormat (other.timeFormat)
{
    for (auto& t : other.tracks)
        tracks.push_back (std::make_unique<Sequence> (*t));
}

MidiFile& MidiFile::operator= (const MidiFile& other)
{
    if (this != &other)
    {
        tracks.clear();
        for (auto& t : other.tracks)
            tracks.push_back (std::make_unique<Sequence> (*t));
        timeFormat = other.timeFormat;
    }
    return *this;
}

const Sequence* MidiFile::getTrack (int index) const noexcept
{
    return index >= 0 && index < (int) tracks.size() ? tracks[(size_t) index].get() : nullptr;
}

void MidiFile::addTrack (const Sequence& trackSequence)
{
    tracks.push_back (std::make_unique<Sequence> (trackSequence));
}

void MidiFile::findAllTempoEvents (Sequence& results) const   { findAllMatchingEvents (tracks, results, &Message::isTempoMetaEvent); }
void MidiFile::findAllTimeSigEvents (Sequence& results) const { findAllMatchingEvents (tracks, results, &Message::isTimeSignatureMetaEvent); }
void MidiFile::findAllKeySigEvents (Sequence& results) const  { findAllMatchingEvents (tracks, results, &Message::isKeySignatureMetaEvent); }

double MidiFile::getLastTimestamp() const
{
    double t = 0.0;
    for (auto& ms : tracks)
        t = std::max (t, ms->getEndTime());
    return t;
}

bool MidiFile::readFrom (InputStream& source, bool createMatchingNoteOffs, int* fileType)
{
    clear();
    std::string bytes;
    const std::int64_t maxSensibleMidiFileSize = 200 * 1024 * 1024;
    if (source.readIntoString (bytes, maxSensibleMidiFileSize) == 0)
        return false;
    return readFrom (bytes.data(), bytes.size(), createMatchingNoteOffs, fileType);
}

bool MidiFile::readFrom (const void* bytes, std::size_t size, bool createMatchingNoteOffs, int* fileType)
{
    clear();
    if (size == 0)
        return false;

    auto d = static_cast<const std::uint8_t*> (bytes);
    const auto header = parseMidiHeader (d, size);
    if (! header)
        return false;

    timeFormat = header->timeFormat;
    d += header->bytesRead;
    size -= header->bytesRead;

    for (int track = 0; track < header->numberOfTracks; ++track)
    {
        const auto chunkType = read32 (d, size);
        if (! chunkType)
            return false;
        const auto chunkSize = read32 (d, size);
        if (! chunkSize)
            return false;
        if (size < *chunkSize)
            return false;

        if (*chunkType == bigEndian ("MTrk"))
            readNextTrack (d, (int) *chunkSize, createMatchingNoteOffs);

        size -= *chunkSize;
        d += *chunkSize;
    }

    const auto successful = size == 0;
    if (successful && fileType != nullptr)
        *fileType = header->fileType;
    return successful;
}

void MidiFile::readNextTrack (const std::uint8_t* data, int size, bool createMatchingNoteOffs)
{
    auto sequence = readTrack (data, size);
    sequence.sort();

    // At one time, note-offs before note-ons (JUCE's reorderNoteOnsAfterNoteOffs), on the
    // sequence's own holders.
    std::vector<Sequence::MidiEventHolder*> order (sequence.begin(), sequence.end());
    for (auto it = order.begin(); it != order.end();)
    {
        const auto stamp = (*it)->message.getTimeStamp();
        const auto nextTime = std::find_if (it, order.end(), [stamp] (const auto& x) { return x->message.getTimeStamp() != stamp; });
        reorderNoteOnsAfterNoteOffs (it, nextTime);
        it = nextTime;
    }

    Sequence reordered;
    for (auto* e : order)
        reordered.addEvent (e->message);   // in time order already: each goes last
    if (createMatchingNoteOffs)
        reordered.updateMatchedPairs();
    addTrack (reordered);
}

void MidiFile::convertTimestampTicksToSeconds()
{
    Sequence tempoEvents;
    findAllTempoEvents (tempoEvents);
    findAllTimeSigEvents (tempoEvents);

    if (timeFormat != 0)
        for (auto& ms : tracks)
            for (int j = ms->getNumEvents(); --j >= 0;)
            {
                auto& m = ms->getEventPointer (j)->message;
                m.setTimeStamp (convertTicksToSeconds (m.getTimeStamp(), tempoEvents, timeFormat));
            }
}

bool MidiFile::writeTo (OutputStream& out, int midiFileType) const
{
    if (! out.writeIntBigEndian ((int) bigEndian ("MThd"))) return false;
    if (! out.writeIntBigEndian (6))                        return false;
    if (! out.writeShortBigEndian ((short) midiFileType))   return false;
    if (! out.writeShortBigEndian ((short) tracks.size()))  return false;
    if (! out.writeShortBigEndian (timeFormat))             return false;

    for (auto& ms : tracks)
        if (! writeTrack (out, *ms))
            return false;

    out.flush();
    return true;
}

bool MidiFile::writeTrack (OutputStream& mainOut, const Sequence& ms) const
{
    MemoryOutputStream out;
    int lastTick = 0;
    std::uint8_t lastStatusByte = 0;
    bool endOfTrackEventWritten = false;

    for (int i = 0; i < ms.getNumEvents(); ++i)
    {
        auto& mm = ms.getEventPointer (i)->message;

        if (mm.isEndOfTrackMetaEvent())
            endOfTrackEventWritten = true;

        const auto tick = kf::roundToInt (mm.getTimeStamp());
        const auto delta = std::max (0, tick - lastTick);
        writeVariableLengthInt (out, (std::uint32_t) delta);
        lastTick = tick;

        auto* data = mm.getRawData();
        auto dataSize = mm.getRawDataSize();
        const auto statusByte = data[0];

        if (statusByte == lastStatusByte && (statusByte & 0xf0) != 0xf0 && dataSize > 1 && i > 0)
        {
            ++data;
            --dataSize;
        }
        else if (statusByte == 0xf0)
        {
            out.writeByte ((char) statusByte);
            ++data;
            --dataSize;
            writeVariableLengthInt (out, (std::uint32_t) dataSize);
        }

        out.write (data, (std::size_t) dataSize);
        lastStatusByte = statusByte;
    }

    if (! endOfTrackEventWritten)
    {
        out.writeByte (0);
        const auto m = Message::endOfTrack();
        out.write (m.getRawData(), (std::size_t) m.getRawDataSize());
    }

    if (! mainOut.writeIntBigEndian ((int) bigEndian ("MTrk"))) return false;
    if (! mainOut.writeIntBigEndian ((int) out.getDataSize()))  return false;
    mainOut.write (out.getData(), out.getDataSize());   // as JUCE's <<: its answer not asked
    return true;
}

} // namespace kf::midi
