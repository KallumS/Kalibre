// Chords typed by name on the harmony lane, and voicing the notes under them (decision 0158).
#include "Check.h"
#include "Chords.h"
#include "Harmony.h"
#include "Edit.h"
#include "ProjectFile.h"
#include "ScaleModel.h"

using namespace kal;
using namespace kal::chords;

namespace
{
std::vector<int> pcs (const std::string& name) { return pitchClasses (parse (name)); }

std::vector<int> sorted (std::vector<int> v) { std::sort (v.begin(), v.end()); return v; }
} // namespace

TEST ("chords: names read as their notes")
{
    CHECK (pcs ("C") == std::vector<int> ({ 0, 4, 7 }));
    CHECK (pcs ("Cm") == std::vector<int> ({ 0, 3, 7 }));
    CHECK (pcs ("Cm7") == std::vector<int> ({ 0, 3, 7, 10 }));
    CHECK (pcs ("Cmaj7") == std::vector<int> ({ 0, 4, 7, 11 }));
    CHECK (pcs ("CM7") == std::vector<int> ({ 0, 4, 7, 11 }));
    CHECK (pcs ("C7") == std::vector<int> ({ 0, 4, 7, 10 }));
    CHECK (pcs ("Cdim") == std::vector<int> ({ 0, 3, 6 }));
    CHECK (pcs ("Cdim7") == std::vector<int> ({ 0, 3, 6, 9 }));
    CHECK (pcs ("Cm7b5") == std::vector<int> ({ 0, 3, 6, 10 }));
    CHECK (pcs ("C\xc3\xb8") == std::vector<int> ({ 0, 3, 6, 10 }));
    CHECK (pcs ("Caug") == std::vector<int> ({ 0, 4, 8 }));
    CHECK (pcs ("Csus4") == std::vector<int> ({ 0, 5, 7 }));
    CHECK (pcs ("Csus2") == std::vector<int> ({ 0, 2, 7 }));
    CHECK (pcs ("C5") == std::vector<int> ({ 0, 7 }));
    CHECK (pcs ("C6") == std::vector<int> ({ 0, 4, 7, 9 }));
    CHECK (pcs ("C9") == std::vector<int> ({ 0, 4, 7, 10, 2 }));
    CHECK (pcs ("Cmaj9") == std::vector<int> ({ 0, 4, 7, 11, 2 }));
    CHECK (pcs ("C7b9") == std::vector<int> ({ 0, 4, 7, 10, 1 }));
    CHECK (pcs ("C7#11") == std::vector<int> ({ 0, 4, 7, 10, 6 }));
    CHECK (pcs ("Cadd9") == std::vector<int> ({ 0, 4, 7, 2 }));
    CHECK (pcs ("F#dim") == std::vector<int> ({ 6, 9, 0 }));
    CHECK (pcs ("Bbsus4") == std::vector<int> ({ 10, 3, 5 }));
    CHECK (pcs ("E\xe2\x99\xad") == std::vector<int> ({ 3, 7, 10 }));   // E♭
    const auto slash = parse ("C/E");
    CHECK (slash.valid());
    CHECK_EQ (slash.bass, 4);
    CHECK (pcs ("C/Bb") == std::vector<int> ({ 0, 4, 7, 10 }));
    CHECK (! parse ("Hello").valid());
    CHECK (! parse ("").valid());
    CHECK (! parse ("Cxyz").valid());
    CHECK (! parse ("C/H").valid());
}

TEST ("chords: voicings turned, opened, closed and fitted")
{
    CHECK (voice (parse ("Am"), 60, 0) == std::vector<int> ({ 57, 60, 64 }));
    CHECK (voice (parse ("C/E"), 60, 0) == std::vector<int> ({ 52, 60, 64, 67 }));
    CHECK (voice (parse ("C"), 60, 4) == std::vector<int> ({ 60, 64, 67, 72 }));
    CHECK (invertUp ({ 60, 64, 67 }) == std::vector<int> ({ 64, 67, 72 }));
    CHECK (invertDown ({ 60, 64, 67 }) == std::vector<int> ({ 55, 60, 64 }));
    CHECK (open ({ 60, 64, 67, 71 }) == std::vector<int> ({ 55, 60, 64, 71 }));   // drop 2
    CHECK (open ({ 60, 64, 67 }) == std::vector<int> ({ 60, 67, 76 }));
    CHECK (close ({ 48, 64, 79 }) == std::vector<int> ({ 48, 52, 55 }));
    // C E G fitted to Am: the G goes to A, every tone of Am is there.
    CHECK (fitTo ({ 60, 64, 67 }, parse ("Am")) == std::vector<int> ({ 60, 64, 69 }));
    // Four notes onto G7: every tone of it.
    const auto g7 = fitTo ({ 48, 60, 64, 67 }, parse ("G7"));
    std::set<int> classes;
    for (int x : g7) classes.insert (x % 12);
    CHECK (classes == std::set<int> ({ 7, 11, 2, 5 }));
    // A slash chord's bass is at the bottom.
    CHECK_EQ (fitTo ({ 48, 55, 64 }, parse ("C/E")).front() % 12, 4);
    // Voice leading: C (48 52 55) to F (41 45 48 in root position) moves least as 48 53 57.
    CHECK (leadFrom ({ 48, 52, 55 }, { 41, 45, 48 }) == std::vector<int> ({ 48, 53, 57 }));
    CHECK (sorted (leadFrom ({ 60, 64, 67 }, { 55, 59, 62 })) == std::vector<int> ({ 59, 62, 67 }));
}

TEST ("chords: typed over the lane, cut, moved and saved")
{
    Project p;
    const Id a = type (p, 0, PPQ * 8, "C");
    CHECK (a != 0);
    // A chord typed in the middle splits the one under it.
    const Id b = type (p, PPQ * 2, PPQ * 4, "Am");
    CHECK_EQ (p.chords.size(), (size_t) 3);
    CHECK_EQ (p.chords[0].name, std::string ("C"));
    CHECK_EQ (p.chords[0].end, Tick (PPQ * 2));
    CHECK_EQ (p.chords[1].id, b);
    CHECK_EQ (p.chords[2].start, Tick (PPQ * 4));
    CHECK (p.chords[2].id != a);
    CHECK_EQ (at (p, PPQ * 3)->name, std::string ("Am"));
    // The line between Am and the C after it, moved; never closer than a 1/16.
    moveChange (p, b, PPQ * 5);
    CHECK_EQ (p.chords[1].end, Tick (PPQ * 5));
    CHECK_EQ (p.chords[2].start, Tick (PPQ * 5));
    moveChange (p, b, 0);
    CHECK_EQ (p.chords[1].end, Tick (PPQ * 2 + PPQ / 4));
    // An empty name (or "auto") hands the stretch back to what Kalibre hears.
    CHECK_EQ (type (p, PPQ * 2, PPQ * 3, "auto"), Id (0));
    CHECK (at (p, PPQ * 2) == nullptr);
    const auto loaded = file::load (file::save (p));
    CHECK (loaded.has_value() && loaded->chords == p.chords);
    remove (p, b);
    CHECK (at (p, PPQ * 2 + PPQ / 2 + PPQ / 4) == nullptr);
}

TEST ("chords: the notes under chords revoiced, one undo step each")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Piano");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 8);
    for (int pitch : { 60, 64, 67 }) { Note n; n.start = 0; n.length = PPQ * 4; n.pitch = pitch; edit::addNote (p, c, n); }
    for (int pitch : { 53, 57, 60 }) { Note n; n.start = PPQ * 4; n.length = PPQ * 4; n.pitch = pitch; edit::addNote (p, c, n); }
    auto pitchesAt = [&] (Tick at)
    {
        std::vector<int> out;
        for (auto& n : p.clip (c)->midi.notes) if (n.start == at) out.push_back (n.pitch);
        return sorted (out);
    };
    CHECK_EQ (revoice (p, { c }, 0, PPQ * 4, Revoice::InvertUp), 1);
    CHECK (pitchesAt (0) == std::vector<int> ({ 64, 67, 72 }));
    CHECK (pitchesAt (PPQ * 4) == std::vector<int> ({ 53, 57, 60 }));   // outside the range
    // Fit to the typed chord.
    type (p, PPQ * 4, PPQ * 8, "Dm");
    CHECK_EQ (revoice (p, { c }, 0, PPQ * 8, Revoice::FitToChord), 1);   // the first has no typed chord
    CHECK (pitchesAt (PPQ * 4) == std::vector<int> ({ 53, 57, 62 }));
    // Voice leading: the second chord (D F A) moves to sit by the first (E G C): F A D above.
    CHECK_EQ (revoice (p, { c }, 0, PPQ * 8, Revoice::VoiceLeading), 1);
    CHECK (pitchesAt (PPQ * 4) == std::vector<int> ({ 65, 69, 74 }));
}

TEST ("chords: revoicing leaves single notes alone: a melody isn't a chord (the UAT)")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Violins");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 8);
    int i = 0;
    for (int pitch : { 69, 62, 77 }) { Note n; n.start = (Tick) i++ * PPQ; n.length = PPQ / 2; n.pitch = pitch; edit::addNote (p, c, n); }   // a leap down, then up
    for (auto how : { Revoice::InvertUp, Revoice::Open, Revoice::Close, Revoice::VoiceLeading })
        CHECK_EQ (revoice (p, { c }, 0, PPQ * 8, how), 0);
    std::vector<int> ps;
    for (auto& n : p.clip (c)->midi.notes) ps.push_back (n.pitch);
    CHECK ((ps == std::vector<int> { 69, 62, 77 }));
}

// ScaleView Pro's decisions 0015 and 0016 (0249).
TEST ("chords: a draw follows the key, and a short scale's third and fifth are its own (0249)")
{
    const auto named = [] (std::vector<int> held, const char* root, const char* scale)
    {
        kal::ScaleChoice c;
        for (size_t i = 0; i < scaleview::roots.size(); ++i) if (std::string (scaleview::roots[i].name) == root) c.root = (int) i;
        for (size_t i = 0; i < scaleview::scales.size(); ++i) if (std::string (scaleview::scales[i].name) == scale) c.scale = (int) i;
        return kal::harmony::chordName (held, c);
    };
    // The same chord and key, a semitone apart: it was C7b5/E in Db.
    CHECK_EQ (named ({ 51, 53, 57, 59 }, "C", "Major"), std::string ("F7b5/D#"));
    CHECK_EQ (named ({ 52, 54, 58, 60 }, "Db", "Major"), std::string ("Gb7b5/E"));
    // A doubled 1st, 3rd or 5th is the chord's root position (ScaleView's 0003): by letter, not by place in the list.
    CHECK_EQ (named ({ 59, 62, 67, 79 }, "C", "Major Pentatonic"), std::string ("G"));
    CHECK_EQ (named ({ 60, 64, 69, 81 }, "C", "Major Pentatonic"), std::string ("Amin/C"));
    CHECK_EQ (named ({ 55, 58, 63, 75 }, "C", "Minor Pentatonic"), std::string ("Eb"));
    CHECK_EQ (named ({ 55, 59, 64, 76 }, "C", "Major Blues"), std::string ("Emin"));
    CHECK_EQ (named ({ 57, 60, 65, 77 }, "C", "Minor Blues"), std::string ("F/A"));
}

// What Kalibre writes over a chord it finds, it can read: a detected chord is played, changed and fitted to by its name.
TEST ("chords: every name Kalibre gives a chord reads back as its notes")
{
    int tried = 0, wrong = 0;
    for (int root : { 0, 6, 10 })
        for (int set = 1; set < 2048; ++set)
        {
            std::vector<int> held { 48 + root };
            for (int i = 0; i < 11; ++i) if (set >> i & 1) held.push_back (49 + root + i);
            if (held.size() < 3 || held.size() > 7) continue;
            const auto name = kal::harmony::chordName (held, {});
            if (name.empty() || name.find (' ') != std::string::npos) continue;   // notes listed: no chord
            ++tried;
            const auto read = parse (name);
            const auto got = pitchClasses (read);
            bool same = read.valid();
            // An 11 or a 13 with its ninth altered (C13b9) means that ninth, whether or not a plain one was held as well.
            const bool ninthAltered = (name.find ("11") != std::string::npos || name.find ("13") != std::string::npos)
                                      && (name.find ("b9") != std::string::npos || name.find ("#9") != std::string::npos);
            for (int h : held)
                same = same && (std::find (got.begin(), got.end(), h % 12) != got.end() || (ninthAltered && (h - read.root + 120) % 12 == 2));
            // More than was held only where the name says it without its being heard: the fifth, or a degree under a 9, 11 or 13.
            for (int g : got)
                if (std::none_of (held.begin(), held.end(), [&] (int h) { return h % 12 == g; }))
                {
                    const int above = (g - read.root + 12) % 12;
                    same = same && (above == 7 || ((above == 2 || above == 5) && name.find ('1') != std::string::npos));
                }
            if (! same && ++wrong <= 25)
            {
                std::printf ("    %s:", name.c_str());
                for (int h : held) std::printf (" %d", (h % 12 - root + 12) % 12);
                std::printf (" read as");
                for (int g : got) std::printf (" %d", (g - root + 12) % 12);
                std::printf ("\n");
            }
        }
    std::printf ("    %d names, %d not read back\n", tried, wrong);
    CHECK (tried > 3000);
    CHECK_EQ (wrong, 0);
}

TEST ("chords: names other programs write")
{
    CHECK (pcs ("Cm6/9") == std::vector<int> ({ 0, 3, 7, 9, 2 }));
    CHECK (pcs ("C6/9") == std::vector<int> ({ 0, 4, 7, 9, 2 }));
    CHECK (pcs ("C6/9/E") == pcs ("C6/9"));
    CHECK_EQ (parse ("C6/9/E").bass, 4);
    CHECK (pcs ("CmMaj7") == std::vector<int> ({ 0, 3, 7, 11 }));
    CHECK (pcs ("C7(13)") == std::vector<int> ({ 0, 4, 7, 10, 9 }));
    CHECK (pcs ("C13") == std::vector<int> ({ 0, 4, 7, 10, 2, 9 }));
    CHECK (pcs ("Cmaj13") == std::vector<int> ({ 0, 4, 7, 11, 2, 9 }));
    CHECK (pcs ("C11") == std::vector<int> ({ 0, 7, 10, 2, 5 }));
    CHECK (pcs ("Cm11") == std::vector<int> ({ 0, 3, 7, 10, 2, 5 }));
    CHECK (pcs ("Cdim9") == std::vector<int> ({ 0, 3, 6, 9, 2 }));
    CHECK (pcs ("C(#11)") == std::vector<int> ({ 0, 4, 7, 6 }));
    CHECK (pcs ("C7#5b9") == std::vector<int> ({ 0, 4, 8, 10, 1 }));
    CHECK (pcs ("C7sus4") == std::vector<int> ({ 0, 5, 7, 10 }));
    CHECK (! parse ("C79").valid());
    CHECK (! parse ("Cadd").valid());
    CHECK (! parse ("C6/").valid());
}
