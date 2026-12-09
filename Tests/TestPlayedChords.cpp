// Revoicing by playing (decision 0177): each chord played replaces the next of the clips'.
#include "Check.h"

#include "Chords.h"
#include "Edit.h"
#include "PlayedChords.h"

#include <set>

using namespace kal;

namespace
{
std::vector<int> pitchesAt (const Project& p, Id clip, Tick start)
{
    std::vector<int> out;
    for (auto& n : p.clip (clip)->midi.notes) if (n.start == start) out.push_back (n.pitch);
    std::sort (out.begin(), out.end());
    return out;
}
} // namespace

TEST ("played chords: the slots are where the clip's chords start; a melody's single notes aren't chords")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Pad");
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 16);
    for (int bar = 0; bar < 4; ++bar)
        for (int pitch : { 60, 64, 67 }) edit::addNote (p, clip, { 0, (Tick) bar * PPQ * 4, PPQ * 4, pitch });
    edit::addNote (p, clip, { 0, PPQ * 2, PPQ / 2, 79 });   // a melody note between: no slot
    const auto list = playchords::slots (p, { clip }, 0, PPQ * 16);
    CHECK_EQ (list.size(), size_t (4));
    if (list.size() < 4) return;
    CHECK ((list[1] == playchords::Slot { PPQ * 4, PPQ * 8 }));
    CHECK_EQ (playchords::slotAt (list, PPQ * 5), 1);
    CHECK_EQ (playchords::slotAt (list, PPQ * 20), -1);
}

TEST ("played chords: a chord played revoices the slot's chords to it, an inversion keeping its bass, and is written on the harmony lane")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Pad");
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 8);
    for (int bar = 0; bar < 2; ++bar)
        for (int pitch : { 48, 60, 64, 67 }) edit::addNote (p, clip, { 0, (Tick) bar * PPQ * 4, PPQ * 4, pitch });
    const auto list = playchords::slots (p, { clip }, 0, PPQ * 8);
    // A minor played over the first bar: every note to A, C or E, near where it was.
    auto r = playchords::apply (p, { clip }, list[0], { 57, 60, 64 });
    CHECK_EQ (r.midiChords, 1);
    CHECK_EQ (chords::parse (r.name).root, 9);   // A minor, as the harmony lane spells it
    std::set<int> classes;
    for (int n : pitchesAt (p, clip, 0)) classes.insert (n % 12);
    CHECK ((classes == std::set<int> { 9, 0, 4 }));
    for (int n : pitchesAt (p, clip, 0)) CHECK (n >= 45 && n <= 69);
    CHECK ((pitchesAt (p, clip, PPQ * 4) == std::vector<int> { 48, 60, 64, 67 }));   // the next bar as it was
    const auto* typed = chords::at (p, 0);
    CHECK (typed != nullptr && typed->name == r.name);
    // F over A (an inversion) for the second bar: A at the bottom.
    r = playchords::apply (p, { clip }, list[1], { 57, 60, 65 });
    CHECK_EQ (pitchesAt (p, clip, PPQ * 4).front() % 12, 9);
    std::set<int> second;
    for (int n : pitchesAt (p, clip, PPQ * 4)) second.insert (n % 12);
    CHECK ((second == std::set<int> { 5, 9, 0 }));
}

TEST ("played chords: an audio clip's piece under the slot is transposed by how far the root moved, the rest left as it was")
{
    Project p;
    p.scale.root = 0;   // C
    const Id t = edit::addTrack (p, TrackKind::Track, "Guitar");
    Clip a;
    a.kind = Clip::Kind::Audio;
    a.start = 0;
    a.length = PPQ * 16;
    a.audio.file = "/nowhere/guitar.wav";
    a.audio.sourceLength = 8.0;
    const Id clip = edit::addClip (p, t, a);
    chords::type (p, 0, PPQ * 16, "C");   // what it plays, as typed on the harmony lane
    const auto list = playchords::slots (p, { clip }, 0, PPQ * 16);
    CHECK_EQ (list.size(), size_t (1));
    // Bars 2 and 3 as their own slot: an F played over them.
    const playchords::Slot middle { PPQ * 4, PPQ * 12 };
    const auto r = playchords::apply (p, { clip }, middle, { 53, 57, 60 });
    CHECK_EQ (r.semitones, 5);
    CHECK_EQ (r.audioPieces, 1);
    const auto& clips = p.track (t)->clips();
    CHECK_EQ (clips.size(), size_t (3));
    for (auto& c : clips)
    {
        if (c.start == PPQ * 4) { CHECK_EQ (c.audio.transpose, 5.0); CHECK (c.audio.warp == WarpMode::Spectral); CHECK_EQ (c.end(), PPQ * 12); }
        else CHECK_EQ (c.audio.transpose, 0.0);
    }
    // G played over it again: from the F typed there now, two up: +7 in all, the nearer way: -5.
    Id piece = 0;
    for (auto& c : p.track (t)->clips()) if (c.start == PPQ * 4) piece = c.id;
    const auto again = playchords::apply (p, { piece }, middle, { 55, 59, 62 });
    CHECK_EQ (again.semitones, 2);
    CHECK_EQ (p.clip (piece)->audio.transpose, -5.0);
    // A single note is a root for audio, not a chord for MIDI.
    const auto one = playchords::apply (p, { piece }, middle, { 50 });
    CHECK_EQ (one.midiChords, 0);
    CHECK_EQ (one.audioPieces, 1);
}
