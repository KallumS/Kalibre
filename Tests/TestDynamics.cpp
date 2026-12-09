// A CC1 line read as dynamics, and MusicXML written clean, with them (decisions 0159, 0160).
#include "Check.h"
#include "Dynamics.h"
#include "Edit.h"
#include "MusicXml.h"
#include "Xml.h"

#include <cmath>
#include <map>

using namespace kal;
using namespace kal::dynamics;

TEST ("dynamics: the bands, pp to ff")
{
    CHECK_EQ (markFor (0), std::string ("pp"));
    CHECK_EQ (markFor (30), std::string ("p"));
    CHECK_EQ (markFor (50), std::string ("mp"));
    CHECK_EQ (markFor (70), std::string ("mf"));
    CHECK_EQ (markFor (100), std::string ("f"));
    CHECK_EQ (markFor (127), std::string ("ff"));
}

TEST ("dynamics: a swell up and back, with a wobble left out")
{
    // p, up to f by beat 4, a wobble of 5 there, back down to p by beat 8.
    std::vector<std::pair<Tick, int>> line;
    for (int i = 0; i <= 8; ++i) line.push_back ({ i * PPQ / 2, 30 + i * 9 });          // 30 .. 102
    line.push_back ({ PPQ * 4 + 10, 97 });
    line.push_back ({ PPQ * 4 + 20, 102 });
    for (int i = 1; i <= 8; ++i) line.push_back ({ PPQ * 4 + i * PPQ / 2, 102 - i * 9 }); // back to 30
    const auto r = read (line);
    CHECK_EQ (r.marks.size(), (size_t) 3);
    if (r.marks.size() == 3)
    {
        CHECK ((r.marks[0] == Marking { 0, "p", 30 }));
        CHECK_EQ (r.marks[1].mark, std::string ("f"));
        CHECK_EQ (r.marks[1].tick, Tick (PPQ * 4));
        CHECK_EQ (r.marks[2].mark, std::string ("p"));
        CHECK_EQ (r.marks[2].tick, Tick (PPQ * 8));
    }
    CHECK ((r.hairpins == std::vector<Hairpin> { { 0, PPQ * 4, true }, { PPQ * 4, PPQ * 8, false } }));
    // A flat line: one marking, no hairpins.
    const auto flat = read ({ { 0, 80 }, { PPQ, 82 }, { PPQ * 2, 79 } });
    CHECK_EQ (flat.marks.size(), (size_t) 1);
    CHECK (flat.hairpins.empty());
    CHECK (read ({}).marks.empty());
}

TEST ("dynamics: a track's line as it plays, loops unrolled")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Violins");
    const Id c = edit::addMidiClip (p, t, PPQ * 4, PPQ * 8);
    p.clip (c)->loopLength = PPQ * 4;
    p.clip (c)->midi.events = { { 0, EventType::Controller, 0, 1, 20 }, { PPQ, EventType::Controller, 0, 11, 90 }, { PPQ * 2, EventType::Controller, 0, 1, 110 } };
    const auto line = lineOf (*p.track (t));
    CHECK ((line == std::vector<std::pair<Tick, int>> { { PPQ * 4, 20 }, { PPQ * 6, 110 }, { PPQ * 8, 20 }, { PPQ * 10, 110 } }));
    CHECK_EQ (lineOf (*p.clip (c), 11).size(), (size_t) 1);
}

namespace
{
void note (Project& p, Id clip, Tick start, Tick length, int pitch)
{
    Note n; n.start = start; n.length = length; n.pitch = pitch;
    edit::addNote (p, clip, n);
}

// Every voice of every bar adds up to the bar's length.
int wrongBars (const std::string& text)
{
    auto doc = xml::parse (text);
    if (! doc.root) return 1000;
    int div = 8, beats = 4, type = 4, wrong = 0;
    for (const auto* part : doc.root->all ("part"))
        for (const auto* m : part->all ("measure"))
        {
            if (const auto* a = m->child ("attributes"))
            {
                div = (int) a->childNumber ("divisions", div);
                if (const auto* t = a->child ("time")) { beats = (int) t->childNumber ("beats", 4); type = (int) t->childNumber ("beat-type", 4); }
            }
            const int length = beats * div * 4 / type;
            int pos = 0;
            std::map<std::string, int> filled;
            for (const auto& e : m->children)
            {
                if ((e.name == "note" && ! e.has ("chord")) || e.name == "forward") { pos += (int) e.childNumber ("duration", 0); filled[e.childText ("voice")] = std::max (filled[e.childText ("voice")], pos); }
                if (e.name == "backup") pos -= (int) e.childNumber ("duration", 0);
            }
            for (auto& [v, f] : filled) if (f != length) ++wrong;
        }
    return wrong;
}

size_t count (const std::string& text, const std::string& what)
{
    size_t n = 0;
    for (auto at = text.find (what); at != std::string::npos; at = text.find (what, at + 1)) ++n;
    return n;
}
} // namespace

TEST ("musicxml: played-in triplets and sixteenths written as what they are")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Flute");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 8);
    // Beat 1: three eighth-note triplets, played a little off.
    note (p, c, 6, PPQ / 3 - 10, 72);
    note (p, c, PPQ / 3 + 12, PPQ / 3 - 5, 74);
    note (p, c, 2 * PPQ / 3 - 9, PPQ / 3 + 3, 76);
    // Beat 2: four sixteenths, a little off.
    for (int i = 0; i < 4; ++i) note (p, c, PPQ + i * PPQ / 4 + (i % 2 ? 7 : -5), PPQ / 4, 77);
    // Beats 3-4: a half note.
    note (p, c, PPQ * 2 + 4, PPQ * 2 - 8, 79);

    const auto text = musicxml::write (p, { t });
    CHECK_EQ (wrongBars (text), 0);
    CHECK_EQ (count (text, "<time-modification>"), (size_t) 3);
    CHECK_EQ (count (text, "<tuplet type=\"start\""), (size_t) 1);
    CHECK_EQ (count (text, "<tuplet type=\"stop\""), (size_t) 1);
    CHECK_EQ (count (text, "<type>16th</type>"), (size_t) 4);
    CHECK_EQ (count (text, "<type>half</type>"), (size_t) 1);
    // Read back: on the grid it meant.
    const auto back = musicxml::read (text);
    CHECK (back.ok);
    std::vector<Tick> starts;
    for (auto& n : back.parts[0].notes) starts.push_back (n.start);
    std::sort (starts.begin(), starts.end());
    CHECK ((starts == std::vector<Tick> { 0, PPQ / 3, 2 * PPQ / 3, PPQ, PPQ + PPQ / 4, PPQ + PPQ / 2, PPQ + 3 * PPQ / 4, PPQ * 2 }));

    // Unclean, as before: squared to 1/32s, no triplets.
    musicxml::WriteOptions raw;
    raw.clean = false;
    const auto rawText = musicxml::write (p, { t }, raw);
    CHECK_EQ (count (rawText, "<time-modification>"), (size_t) 0);
    CHECK_EQ (wrongBars (rawText), 0);
}

TEST ("musicxml: the CC1 line written as dynamics and hairpins")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Horn");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 8);
    note (p, c, 0, PPQ * 8, 60);
    for (int i = 0; i <= 8; ++i) p.clip (c)->midi.events.push_back ({ i * PPQ / 2, EventType::Controller, 0, 1, 30 + i * 9 });
    for (int i = 1; i <= 8; ++i) p.clip (c)->midi.events.push_back ({ PPQ * 4 + i * PPQ / 2, EventType::Controller, 0, 1, 102 - i * 9 });
    const auto text = musicxml::write (p, { t });
    CHECK_EQ (wrongBars (text), 0);
    CHECK_EQ (count (text, "<p/>"), (size_t) 2);
    CHECK_EQ (count (text, "<f/>"), (size_t) 1);
    CHECK_EQ (count (text, "<wedge type=\"crescendo\""), (size_t) 1);
    CHECK_EQ (count (text, "<wedge type=\"diminuendo\""), (size_t) 1);
    CHECK_EQ (count (text, "<wedge type=\"stop\""), (size_t) 2);
    musicxml::WriteOptions none;
    none.dynamics = false;
    CHECK_EQ (count (musicxml::write (p, { t }, none), "<wedge"), (size_t) 0);
}
