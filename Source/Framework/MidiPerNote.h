/*
    kf::midi::PerNote - MIDI's way of moving one note at a time (MPE: a channel
    for each note, with its own pitch bend, pressure and controller 74) turned
    into notes with numbers of their own, for plug-ins that take expression a
    note at a time: CLAP's note expressions and VST3's (decision 0208;
    docs/framework/note-expression.md).

    Given each message in order, it gives back what a plug-in is told:
    - a note on, with a number no other note has had, then where that note's
      bend, pressure and slide stand if its channel has said (MPE says them just
      before the note, while the channel's last note may still be fading: they
      are the new note's, so they wait for it);
    - a bend, pressure or slide of the notes sounding on that channel;
    - a note off, with the number its note on had (-1: one it never saw).
    MPE's zone message (registered parameter 6, on channel 1) is taken and
    nothing given: a plug-in told a note at a time isn't in MPE. Serum 2 starts
    again on hearing it, cutting its notes, and then bends none of them.
    Anything else, and channel 1's own (the whole zone's in MPE), isn't its:
    `take` says false, and the message goes as it always has.

    No memory asked for and no locks: made for the audio thread.
*/

#pragma once

#include <cstddef>
#include <array>
#include <cstdint>

namespace kf::midi
{

class PerNote
{
public:
    static constexpr double bendRange = 48.0;   // semitones each way: MPE's for a note's own channel

    enum class What { noteOn, noteOff, bend, pressure, slide };
    struct Event
    {
        What what;
        std::int32_t note;   // its number
        int channel;         // 0 to 15
        int key;
        double value;        // on and off: velocity, 0 to 1; bend: semitones; pressure and slide: 0 to 1
    };

    // The message's part in notes' expression, given to `give (const Event&)`; false when it has none.
    template <typename Give>
    bool take (const std::uint8_t* d, int size, Give&& give)
    {
        if (size < 2) return false;
        const int status = d[0] & 0xf0, channel = d[0] & 0x0f;
        auto& ch = channels[(size_t) channel];
        if (status == 0x90 && size >= 3 && d[2] != 0)
        {
            const Sounding n { next, d[1] & 0x7f };
            next = next == 0x7fffffff ? 0 : next + 1;
            // More than it holds at once: the oldest is let go (its note off still ends it, by its key).
            if (ch.count == held) forget (ch, 0);
            ch.notes[(size_t) ch.count++] = n;
            give (Event { What::noteOn, n.note, channel, n.key, d[2] / 127.0 });
            if (ch.bendSaid) give (Event { What::bend, n.note, channel, n.key, ch.bend });
            if (ch.pressureSaid) give (Event { What::pressure, n.note, channel, n.key, ch.pressure });
            if (ch.slideSaid) give (Event { What::slide, n.note, channel, n.key, ch.slide });
            return true;
        }
        if ((status == 0x90 || status == 0x80) && size >= 3)
        {
            const int key = d[1] & 0x7f;
            std::int32_t note = -1;
            for (int i = 0; i < ch.count; ++i)
                if (ch.notes[(size_t) i].key == key) { note = ch.notes[(size_t) i].note; forget (ch, i); break; }
            give (Event { What::noteOff, note, channel, key, d[2] / 127.0 });
            return true;
        }
        if (channel == 0)   // the whole zone's
        {
            if (status != 0xb0 || size < 3) return false;
            const int controller = d[1] & 0x7f, value = d[2] & 0x7f;
            if (controller == 101) { parameterHigh = value; parameterLow = -1; return false; }
            if (controller == 100) parameterLow = value;
            const bool zone = parameterHigh == 0 && parameterLow == 6;
            return zone && (controller == 100 || controller == 6 || controller == 38);
        }
        if (status == 0xe0 && size >= 3)
        {
            ch.bend = ((d[1] & 0x7f) + ((d[2] & 0x7f) << 7) - 8192) / 8192.0 * bendRange;
            ch.bendSaid = true;
            tell (ch, channel, What::bend, ch.bend, give);
            return true;
        }
        if (status == 0xd0)
        {
            ch.pressure = (d[1] & 0x7f) / 127.0;
            ch.pressureSaid = true;
            tell (ch, channel, What::pressure, ch.pressure, give);
            return true;
        }
        if (status == 0xb0 && size >= 3 && d[1] == 74)
        {
            ch.slide = (d[2] & 0x7f) / 127.0;
            ch.slideSaid = true;
            tell (ch, channel, What::slide, ch.slide, give);
            return true;
        }
        return false;
    }

    // Nothing sounding, nothing said (the plug-in started again). Numbers go on.
    void clear() noexcept { for (auto& c : channels) c = {}; parameterHigh = parameterLow = -1; }

private:
    static constexpr int held = 32;   // on one channel
    struct Sounding { std::int32_t note = -1; int key = 0; };
    struct Channel
    {
        std::array<Sounding, held> notes {};
        int count = 0;
        double bend = 0, pressure = 0, slide = 0.5;
        bool bendSaid = false, pressureSaid = false, slideSaid = false;
    };
    std::array<Channel, 16> channels {};
    std::int32_t next = 0;
    int parameterHigh = -1, parameterLow = -1;   // the registered parameter channel 1 last chose

    static void forget (Channel& c, int at) noexcept
    {
        for (int i = at + 1; i < c.count; ++i) c.notes[(size_t) (i - 1)] = c.notes[(size_t) i];
        --c.count;
    }
    template <typename Give>
    static void tell (Channel& c, int channel, What what, double value, Give&& give)
    {
        for (int i = 0; i < c.count; ++i)
            give (Event { what, c.notes[(size_t) i].note, channel, c.notes[(size_t) i].key, value });
    }
};

} // namespace kf::midi
