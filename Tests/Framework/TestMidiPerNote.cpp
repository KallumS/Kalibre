// kf::midi::PerNote (decision 0208): MIDI's channel for each note turned into notes with
// numbers of their own.
#include "Check.h"
#include "MidiPerNote.h"

#include <cmath>
#include <string>
#include <vector>

using kf::midi::PerNote;

namespace
{
struct Heard
{
    PerNote perNote;
    std::string said;
    bool send (int a, int b, int c = -1)
    {
        const std::uint8_t d[3] { (std::uint8_t) a, (std::uint8_t) b, (std::uint8_t) (c < 0 ? 0 : c) };
        return perNote.take (d, c < 0 ? 2 : 3, [this] (const PerNote::Event& e)
        {
            static const char* words[] = { "on", "off", "bend", "press", "slide" };
            char line[80];
            std::snprintf (line, sizeof line, "%s %d ch%d k%d %.2f|", words[(int) e.what], (int) e.note, e.channel, e.key, e.value);
            said += line;
        });
    }
    std::string take() { auto s = said; said.clear(); return s; }
};
}

TEST ("per note (0208): each note has a number of its own; what its channel said just before it is its, not the last note's; moves reach only the notes sounding there")
{
    Heard h;
    CHECK (h.send (0x91, 60, 127));
    CHECK_EQ (h.take(), std::string ("on 0 ch1 k60 1.00|"));
    CHECK (h.send (0xe1, 0, 96));   // half way up: 24 semitones
    CHECK_EQ (h.take(), std::string ("bend 0 ch1 k60 24.00|"));
    CHECK (h.send (0x92, 64, 127));
    CHECK (h.send (0xd2, 127));
    CHECK_EQ (h.take(), std::string ("on 1 ch2 k64 1.00|press 1 ch2 k64 1.00|"));   // the other channel's note only
    CHECK (h.send (0x81, 60, 0));
    CHECK_EQ (h.take(), std::string ("off 0 ch1 k60 0.00|"));
    // Said between two notes on a channel: kept for the next.
    CHECK (h.send (0xe1, 0, 64));
    CHECK (h.send (0xb1, 74, 127));
    CHECK_EQ (h.take(), std::string());
    CHECK (h.send (0x91, 72, 127));
    CHECK_EQ (h.take(), std::string ("on 2 ch1 k72 1.00|bend 2 ch1 k72 0.00|slide 2 ch1 k72 1.00|"));
}

TEST ("per note (0208): the zone's own channel, other controllers and programs aren't its; a note off it never saw the start of has no number; a note-on at velocity 0 is a note off")
{
    Heard h;
    CHECK (! h.send (0xe0, 0, 96));
    CHECK (! h.send (0xb1, 7, 100));
    CHECK (! h.send (0xb0, 74, 100));
    CHECK (! h.send (0xc1, 5));
    CHECK (! h.send (0xa1, 60, 5));
    CHECK (h.send (0x80, 60, 0));
    CHECK_EQ (h.take(), std::string ("off -1 ch0 k60 0.00|"));
    CHECK (h.send (0x90, 60, 127));   // channel 1's notes have numbers too
    CHECK (h.send (0x90, 60, 0));
    CHECK_EQ (h.take(), std::string ("on 0 ch0 k60 1.00|off 0 ch0 k60 0.00|"));
    // The same key twice: each off ends one, the first first. Forty at once on a channel: no harm done.
    CHECK (h.send (0x91, 60, 127));
    CHECK (h.send (0x91, 60, 127));
    CHECK (h.send (0x81, 60, 0));
    CHECK (h.send (0x81, 60, 0));
    CHECK_EQ (h.take(), std::string ("on 1 ch1 k60 1.00|on 2 ch1 k60 1.00|off 1 ch1 k60 0.00|off 2 ch1 k60 0.00|"));
    for (int k = 0; k < 40; ++k) h.send (0x93, k, 100);
    h.take();
    CHECK (h.send (0x83, 0, 0));
    CHECK_EQ (h.take(), std::string ("off -1 ch3 k0 0.00|"));   // the oldest let go: its key still ends it
    CHECK (h.send (0x83, 39, 0));
    CHECK_EQ (h.take(), std::string ("off 42 ch3 k39 0.00|"));
    // Started again: nothing sounding or said, but no number comes twice.
    h.perNote.clear();
    h.send (0xe3, 0, 96);
    CHECK_EQ (h.take(), std::string());
    h.perNote.clear();
    h.send (0x93, 60, 127);
    CHECK_EQ (h.take(), std::string ("on 43 ch3 k60 1.00|"));
}

TEST ("per note (0208): MPE's zone message isn't passed on (Serum 2 starts again on hearing it, cutting its notes, and bends none of them); any other registered parameter is")
{
    Heard h;
    CHECK (! h.send (0xb0, 101, 0));     // which: not known yet
    CHECK (h.send (0xb0, 100, 6));       // MPE's zone
    CHECK (h.send (0xb0, 6, 15));        // of 15 channels
    CHECK (h.send (0xb0, 38, 0));
    CHECK_EQ (h.take(), std::string());
    CHECK (! h.send (0xb0, 100, 0));     // the bend range
    CHECK (! h.send (0xb0, 6, 12));
    CHECK (! h.send (0xb0, 101, 1));     // 1, 6: not the zone's
    CHECK (! h.send (0xb0, 100, 6));
    CHECK (! h.send (0xb0, 6, 3));
    h.perNote.clear();
    CHECK (! h.send (0xb0, 6, 3));       // no parameter chosen
}
