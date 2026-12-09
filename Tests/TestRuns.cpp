// Scale runs, arpeggios and glissandi as one thing each (decision 0161).
#include "Check.h"
#include "Chords.h"
#include "Edit.h"
#include "ProjectFile.h"
#include "Runs.h"

using namespace kal;

namespace
{
std::vector<int> pitches (const Clip& c, Id run)
{
    std::vector<int> out;
    for (auto& n : c.midi.notes) if (n.run == run) out.push_back (n.pitch);
    return out;
}
} // namespace

TEST ("runs: up the song's scale, evenly, getting louder")
{
    Project p;   // C major
    const Id t = edit::addTrack (p, TrackKind::Track, "Flute");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 4);
    Run r;
    r.start = 0; r.length = PPQ; r.from = 60; r.to = 72; r.velocityFrom = 60; r.velocityTo = 120;
    const Id id = runs::add (p, c, r);
    CHECK (id != 0);
    const auto& clip = *p.clip (c);
    CHECK ((pitches (clip, id) == std::vector<int> { 60, 62, 64, 65, 67, 69, 71, 72 }));
    CHECK_EQ (clip.midi.notes.front().length, Tick (PPQ / 8));
    CHECK_EQ (clip.midi.notes.back().start, Tick (PPQ * 7 / 8));
    CHECK_EQ (clip.midi.notes.front().velocity, 60);
    CHECK_EQ (clip.midi.notes.back().velocity, 120);
    // Down, whole tone: changing the run makes its notes again.
    auto changed = *runs::find (clip, id);
    changed.from = 72; changed.to = 60; changed.scale = RunScale::WholeTone;
    runs::change (p, c, changed);
    CHECK ((pitches (*p.clip (c), id) == std::vector<int> { 72, 70, 68, 66, 64, 62, 60 }));
    // Chromatic and the glissando: every key; a glissando's notes run into each other.
    changed.scale = RunScale::Glissando;
    runs::change (p, c, changed);
    CHECK_EQ (pitches (*p.clip (c), id).size(), (size_t) 13);
    const auto& g = p.clip (c)->midi.notes;
    CHECK (g[0].end() > g[1].start);
    // The run saved and read back, its notes still its own.
    const auto loaded = file::load (file::save (p));
    CHECK (loaded.has_value() && loaded->clip (c)->midi.runs == p.clip (c)->midi.runs);
    CHECK (loaded.has_value() && pitches (*loaded->clip (c), id).size() == 13);
    // Made ordinary notes: the notes stay, the run goes.
    runs::toNotes (p, c, id);
    CHECK (p.clip (c)->midi.runs.empty());
    CHECK_EQ (p.clip (c)->midi.notes.size(), (size_t) 13);
    CHECK (pitches (*p.clip (c), id).empty());
}

TEST ("runs: pentatonic, and the ends played even outside the scale")
{
    Project p;   // C major: C D E G A
    const Id t = edit::addTrack (p, TrackKind::Track, "Piano");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 4);
    Run r;
    r.length = PPQ * 2; r.from = 61; r.to = 72; r.scale = RunScale::Pentatonic;
    const Id id = runs::add (p, c, r);
    CHECK ((pitches (*p.clip (c), id) == std::vector<int> { 61, 62, 64, 67, 69, 72 }));
    runs::remove (p, c, id);
    CHECK (p.clip (c)->midi.notes.empty());
}

TEST ("runs: following the chords where each note falls")
{
    Project p;   // C major
    const Id t = edit::addTrack (p, TrackKind::Track, "Violins");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 8);
    chords::type (p, 0, PPQ * 4, "C");
    chords::type (p, PPQ * 4, PPQ * 8, "E7");     // G# in it, not in C major
    Run r;
    r.start = 0; r.length = PPQ * 8; r.from = 48; r.to = 84; r.scale = RunScale::Arpeggio;
    const Id id = runs::add (p, c, r);
    const auto ps = pitches (*p.clip (c), id);
    // Three octaves up, in the chords' notes: C E G under C, then E7's (E G# B D) after.
    CHECK_EQ (ps.front(), 48);
    CHECK_EQ (ps.back(), 84);
    bool sawGSharp = false;
    for (size_t i = 0; i < ps.size(); ++i)
    {
        const auto& n = p.clip (c)->midi.notes[i];
        const int pc = n.pitch % 12;
        if (n.start < PPQ * 4) CHECK (pc == 0 || pc == 4 || pc == 7);
        else if (i + 1 < ps.size()) CHECK (pc == 4 || pc == 8 || pc == 11 || pc == 2);   // the last is where it was asked to end
        sawGSharp = sawGSharp || pc == 8;
        if (i > 0) CHECK (ps[i] > ps[i - 1]);
    }
    CHECK (sawGSharp);
    // The scale fitted to the chord: G# in, G and A (a semitone from it) out, under E7.
    auto fitted = *runs::find (*p.clip (c), id);
    fitted.scale = RunScale::Harmony;
    runs::change (p, c, fitted);
    for (auto& n : p.clip (c)->midi.notes)
        if (n.start >= PPQ * 4) CHECK (n.pitch % 12 != 7 && n.pitch % 12 != 9);
}

TEST ("runs: chosen notes turned into a run, in the scale they fit")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Harp");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 4);
    std::set<Id> ids;
    int i = 0;
    for (int pitch : { 72, 70, 68, 66 })
    {
        Note n; n.start = (Tick) i++ * PPQ / 8; n.length = PPQ / 8; n.pitch = pitch; n.velocity = 90 + i;
        ids.insert (edit::addNote (p, c, n));
    }
    const auto r = runs::fromNotes (p, *p.clip (c), ids);
    CHECK (r.has_value());
    if (! r) return;
    CHECK_EQ (r->from, 72);
    CHECK_EQ (r->to, 66);
    CHECK_EQ (r->length, Tick (PPQ / 2));
    CHECK (r->scale == RunScale::WholeTone);
    CHECK (! runs::fromNotes (p, *p.clip (c), { *ids.begin() }).has_value());
}
