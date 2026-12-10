// Small note tools, chord tones, ranges and who doubles a note (decision 0157).
#include "Check.h"
#include "Edit.h"
#include "NoteTools.h"
#include "Chords.h"

using namespace kal;
using namespace kal::notetools;

namespace
{
Id addNoteAt (Project& p, Id clip, Tick start, Tick length, int pitch, int velocity = 100)
{
    Note n; n.start = start; n.length = length; n.pitch = pitch; n.velocity = velocity;
    return edit::addNote (p, clip, n);
}

std::multiset<int> pitchesOf (const Project& p, Id clip)
{
    std::multiset<int> out;
    for (auto& n : p.clip (clip)->midi.notes) out.insert (n.pitch);
    return out;
}
} // namespace

TEST ("note tools: double at the octave, up and down, never twice nor off the keyboard")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Flute");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 4);
    const Id a = addNoteAt (p, c, 0, PPQ, 60);
    const Id b = addNoteAt (p, c, PPQ, PPQ, 120);
    const Id already = addNoteAt (p, c, PPQ * 2, PPQ, 64);
    addNoteAt (p, c, PPQ * 2, PPQ, 76);   // 64's octave is there already
    auto made = doubleAtOctave (p, c, { a, b, already }, 1);
    CHECK_EQ (made.size(), (size_t) 1);   // 120 + 12 is off the keyboard; 76 was there
    CHECK (pitchesOf (p, c) == std::multiset<int> ({ 60, 72, 120, 64, 76 }));
    made = doubleAtOctave (p, c, { a }, -1);
    CHECK_EQ (made.size(), (size_t) 1);
    CHECK (pitchesOf (p, c).count (48) == 1);
    // The copy keeps the note's length and velocity.
    for (auto& n : p.clip (c)->midi.notes) if (n.pitch == 72) { CHECK_EQ (n.length, PPQ); CHECK_EQ (n.start, Tick (0)); }
}

TEST ("note tools: duplicates become one note, the longest at the loudest")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Piano");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 4);
    addNoteAt (p, c, 0, PPQ, 60, 80);
    addNoteAt (p, c, 10, PPQ * 2, 60, 110);   // played in twice, a hair apart
    addNoteAt (p, c, 0, PPQ, 64, 90);         // another pitch: kept
    addNoteAt (p, c, PPQ * 2, PPQ, 60, 70);   // later: its own note
    CHECK_EQ (removeDuplicates (p, c), 1);
    const auto& ns = p.clip (c)->midi.notes;
    CHECK_EQ (ns.size(), (size_t) 3);
    for (auto& n : ns)
        if (n.pitch == 60 && n.start == 0) { CHECK_EQ (n.length, Tick (10 + PPQ * 2)); CHECK_EQ (n.velocity, 110); }
    CHECK_EQ (removeDuplicates (p, c), 0);
}

TEST ("note tools: numbered names count on")
{
    CHECK (numberedNames ("Horn", 4) == std::vector<std::string> ({ "Horn 1", "Horn 2", "Horn 3", "Horn 4" }));
    CHECK (numberedNames ("Violin 2", 2) == std::vector<std::string> ({ "Violin 2", "Violin 3" }));
    CHECK (numberedNames ("Bass ", 1) == std::vector<std::string> ({ "Bass" }));
    CHECK (numberedNames ("Trumpet", 0).empty());
}

TEST ("note tools: what each note is in its chord")
{
    CHECK_EQ (chordTone (60, 0, { 60, 64, 67 }), std::string ("R"));
    CHECK_EQ (chordTone (63, 0, { 60, 63, 67 }), std::string ("b3"));
    CHECK_EQ (chordTone (70, 0, { 60, 64, 67, 70 }), std::string ("b7"));
    CHECK_EQ (chordTone (74, 0, { 60, 64, 67, 74 }), std::string ("9"));
    CHECK_EQ (chordTone (69, 0, { 60, 64, 67, 69 }), std::string ("6"));
    CHECK_EQ (chordTone (69, 0, { 60, 63, 66, 69 }), std::string ("bb7"));
    CHECK_EQ (chordTone (66, 0, { 60, 64, 67, 70, 66 }), std::string ("#11"));

    // A clip of chords, read with the other tracks: the bass's G makes C E a C/G.
    Project p;
    const Id piano = edit::addTrack (p, TrackKind::Track, "Piano");
    const Id c = edit::addMidiClip (p, piano, 0, PPQ * 8);
    const Id e = addNoteAt (p, c, 0, PPQ * 4, 64);
    const Id g = addNoteAt (p, c, 0, PPQ * 4, 67);
    const Id root = addNoteAt (p, c, 0, PPQ * 4, 60);
    const Id d = addNoteAt (p, c, PPQ * 4, PPQ * 4, 62);   // alone, but a typed chord says what it is
    auto tones = chordTones (p, c);
    CHECK_EQ (tones[root], std::string ("R"));
    CHECK_EQ (tones[e], std::string ("3"));
    CHECK_EQ (tones[g], std::string ("5"));
    CHECK (tones.count (d) == 0);
    chords::type (p, PPQ * 4, PPQ * 8, "Bb6");
    tones = chordTones (p, c);
    CHECK_EQ (tones[d], std::string ("3"));
}

TEST ("note tools: instruments' ranges by their names")
{
    CHECK ((rangeFor ("Flute 1") == PlayRange { 60, 96 }));
    CHECK ((rangeFor ("Violins II") == PlayRange { 55, 103 }));
    CHECK ((rangeFor ("Celli") == PlayRange { 36, 81 }));
    CHECK ((rangeFor ("Bass Clarinet") == PlayRange { 34, 77 }));
    CHECK ((rangeFor ("Bcl") == PlayRange { 34, 77 }));
    CHECK ((rangeFor ("English Horn") == PlayRange { 52, 84 }));
    CHECK ((rangeFor ("Horns a4") == PlayRange { 34, 77 }));
    CHECK ((rangeFor ("Tbn 2") == PlayRange { 40, 72 }));
    CHECK ((rangeFor ("Contrabassoon") == PlayRange { 22, 53 }));
    CHECK (! rangeFor ("Synth Pad").known());
    CHECK (! rangeFor ("Bass").known());
    CHECK (rangeFor ("Synth Pad").contains (0));
    Track t;
    t.name = "Viola";
    CHECK ((rangeOf (t) == PlayRange { 48, 91 }));
    t.rangeLow = 50; t.rangeHigh = 80;
    CHECK ((rangeOf (t) == PlayRange { 50, 80 }));
    CHECK_EQ (instrumentIn ("2 Fl"), std::string ("flute"));
}

TEST ("note tools: who doubles a note, exactly or in octaves")
{
    Project p;
    const Id fl = edit::addTrack (p, TrackKind::Track, "Flute");
    const Id ob = edit::addTrack (p, TrackKind::Track, "Oboe");
    const Id vc = edit::addTrack (p, TrackKind::Track, "Cello");
    const Id dr = edit::addTrack (p, TrackKind::Track, "Drums");
    const Id cl = edit::addTrack (p, TrackKind::Track, "Clarinet");
    addNoteAt (p, edit::addMidiClip (p, fl, 0, PPQ * 4), 0, PPQ * 2, 72);
    addNoteAt (p, edit::addMidiClip (p, ob, PPQ, PPQ * 4), 0, PPQ * 2, 72);    // from beat 2: overlaps the flute
    addNoteAt (p, edit::addMidiClip (p, vc, 0, PPQ * 4), 0, PPQ * 4, 48);      // two octaves down
    addNoteAt (p, edit::addMidiClip (p, dr, 0, PPQ * 4), 0, PPQ, 72);          // drums aren't doubling
    addNoteAt (p, edit::addMidiClip (p, cl, PPQ * 2, PPQ * 4), 0, PPQ, 72);    // after the flute's note ends
    const auto d = doublers (p, 72, 0, PPQ * 2, fl);
    CHECK (d == std::vector<Doubler> ({ { ob, true }, { vc, false } }));
    // Song notes: a looped clip unrolled.
    Project q;
    const Id t = edit::addTrack (q, TrackKind::Track, "Piano");
    const Id c = edit::addMidiClip (q, t, PPQ * 4, PPQ * 8);
    q.clip (c)->loopLength = PPQ * 4;
    addNoteAt (q, c, 0, PPQ, 60);
    const auto ns = songNotes (*q.track (t));
    CHECK_EQ (ns.size(), (size_t) 2);
    CHECK_EQ (ns[1].note.start, Tick (PPQ * 8));
    CHECK_EQ (ns[1].clip, c);
}

TEST ("give to: chosen notes copied to other tracks at the same place, into their clips or new ones; moved when asked (0178)")
{
    Project p;
    const Id piano = edit::addTrack (p, TrackKind::Track, "Piano");
    const Id vln = edit::addTrack (p, TrackKind::Track, "Violin 1");
    const Id fl = edit::addTrack (p, TrackKind::Track, "Flute");
    const Id sketch = edit::addMidiClip (p, piano, PPQ * 4, PPQ * 8);     // bars 2 and 3
    const Id top = edit::addNote (p, sketch, { 0, PPQ * 4, PPQ, 76 });     // its top line, in its own ticks: beat 4 of the clip
    const Id mid = edit::addNote (p, sketch, { 0, PPQ * 4, PPQ, 72 });
    edit::addNote (p, sketch, { 0, PPQ * 4, PPQ, 60 });
    // The violin has a clip over bar 2 already; the flute has none.
    const Id vlnClip = edit::addMidiClip (p, vln, PPQ * 4, PPQ * 8);
    const auto given = notetools::giveTo (p, sketch, { top, mid }, { vln, fl }, false);
    CHECK_EQ (given, 4);   // two notes to each
    // Into the violin's own clip, at the same place in the song (beat 8: bar 3).
    CHECK_EQ (p.clip (vlnClip)->midi.notes.size(), size_t (2));
    for (auto& n : p.clip (vlnClip)->midi.notes) CHECK_EQ (n.start, PPQ * 4);
    // The flute's in a new clip, from its bar.
    const auto& flClips = p.track (fl)->clips();
    CHECK_EQ (flClips.size(), size_t (1));
    if (! flClips.empty())
    {
        CHECK_EQ (flClips[0].start, PPQ * 8);
        CHECK_EQ (flClips[0].midi.notes.size(), size_t (2));
        CHECK_EQ (flClips[0].start + flClips[0].midi.notes.front().start - flClips[0].offset, PPQ * 8);
    }
    CHECK_EQ (p.clip (sketch)->midi.notes.size(), size_t (3));   // copied: the sketch keeps them
    // Moved: the sketch's middle C given to the flute and taken out.
    Id low = 0;
    for (auto& n : p.clip (sketch)->midi.notes) if (n.pitch == 60) low = n.id;
    CHECK_EQ (notetools::giveTo (p, sketch, { low }, { fl }, true), 1);
    CHECK_EQ (p.clip (sketch)->midi.notes.size(), size_t (2));
    CHECK_EQ (p.track (fl)->clips().size(), size_t (1));            // into the clip made before
    CHECK_EQ (p.track (fl)->clips().front().midi.notes.size(), size_t (3));
    // Its own track, a folder, or nothing chosen: nothing given.
    const Id folder = edit::addTrack (p, TrackKind::Folder, "Strings");
    CHECK_EQ (notetools::giveTo (p, sketch, { top }, { piano, folder }, false), 0);
    CHECK_EQ (notetools::giveTo (p, sketch, {}, { vln }, false), 0);
}
