// Predictive MIDI: how the notes put in so far might go on (decision 0224).
#include "Check.h"
#include "Edit.h"
#include "Harmony.h"
#include "Ideas.h"
#include "Predict.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <set>

using namespace kal;

namespace
{
struct Song
{
    Project p;
    Id track = 0, clip = 0;
    explicit Song (const char* name = "Keys", Tick length = PPQ * 16)
    {
        p.tracks.clear();
        track = edit::addTrack (p, TrackKind::Track, name);
        clip = edit::addMidiClip (p, track, 0, length);
        p.clip (clip)->length = length;
    }
    void put (int pitch, Tick start, Tick length, int velocity = 100)
    {
        Note n;
        n.pitch = pitch; n.start = start; n.length = length; n.velocity = velocity;
        edit::addNote (p, clip, n);
    }
    std::vector<Note> rest (int seed) const { return predict::rest (p, clip, seed); }
};
std::vector<int> shape (const std::vector<Note>& notes)
{
    std::vector<int> s;
    for (auto& n : notes) { s.push_back ((int) n.start); s.push_back (n.pitch); }
    return s;
}
} // namespace

TEST ("predict: a tune goes on from its last note to the clip's end, in its key and near where it was, and the next number is another")
{
    Song s;   // four bars of C major
    const int pitches[] { 64, 67, 65, 64 };
    for (int i = 0; i < 4; ++i) s.put (pitches[i], i * PPQ / 2, PPQ / 2, 90);
    std::set<std::vector<int>> ways;
    for (int seed = 1; seed <= 30; ++seed)
    {
        const auto notes = s.rest (seed);
        CHECK (notes.size() >= 4);
        Tick reached = 0;
        for (auto& n : notes)
        {
            CHECK (n.start >= PPQ * 2);
            CHECK (n.end() <= PPQ * 16);
            CHECK (harmony::inScale (s.p.scale, n.pitch));
            CHECK (n.pitch >= 48 && n.pitch <= 84);
            CHECK (n.velocity >= 1 && n.velocity <= 127);
            CHECK_EQ (n.id, (Id) 0);
            reached = std::max (reached, n.end());
        }
        CHECK (reached > PPQ * 12);   // into the last bar
        CHECK (harmony::isRoot (s.p.scale, notes.back().pitch));
        for (size_t i = 0; i + 1 < notes.size(); ++i) CHECK (notes[i].end() <= notes[i + 1].start);   // one at a time, as it was put in
        ways.insert (shape (notes));
        CHECK (shape (s.rest (seed)) == shape (notes));
    }
    CHECK (ways.size() >= 25);
}

TEST ("predict: the rhythm put in is kept: eighths go on as eighths, a dotted one as it was")
{
    Song s;
    s.put (60, 0, PPQ * 3 / 4);
    s.put (62, PPQ * 3 / 4, PPQ / 4);
    s.put (64, PPQ, PPQ * 3 / 4);
    s.put (65, PPQ * 7 / 4, PPQ / 4);
    const auto notes = s.rest (1);
    CHECK (notes.size() >= 24);
    for (auto& n : notes) CHECK (n.start % PPQ == 0 || n.start % PPQ == PPQ * 3 / 4);
}

TEST ("predict: chords go on as chords, moved along the scale")
{
    Song s;
    for (const int pitch : { 57, 60, 64 }) s.put (pitch, 0, PPQ * 4);
    for (const int pitch : { 53, 57, 60 }) s.put (pitch, PPQ * 4, PPQ * 4);
    for (const int seed : { 1, 2, 4, 5 })
    {
        const auto notes = s.rest (seed);
        std::map<Tick, int> at;
        for (auto& n : notes) { ++at[n.start]; CHECK (harmony::inScale (s.p.scale, n.pitch)); }
        CHECK_EQ (at[PPQ * 8], 3);
        CHECK_EQ (at[PPQ * 12], 3);
    }
}

TEST ("predict: notes out of the song's key go on in the key they're in")
{
    Song s;   // the song's in C major; these are E major
    const int pitches[] { 64, 68, 71, 75, 73, 71, 69, 66 };
    for (int i = 0; i < 8; ++i) s.put (pitches[i], i * PPQ / 2, PPQ / 2);
    int sharp = 0, all = 0;
    for (int seed = 1; seed <= 12; ++seed) for (auto& n : s.rest (seed)) { ++all; const int pc = n.pitch % 12; sharp += pc == 4 || pc == 6 || pc == 8 || pc == 9 || pc == 11 || pc == 1 || pc == 3 ? 1 : 0; }
    CHECK (sharp * 10 >= all * 9);
}

TEST ("predict: drums go on as they began, and from another number as a groove with more drums in it")
{
    Song s ("Drums");
    for (int beat = 0; beat < 4; ++beat) s.put (beat % 2 == 0 ? 36 : 38, beat * PPQ, PPQ / 4);
    const auto same = s.rest (1);
    CHECK_EQ (same.size(), (size_t) 12);
    for (auto& n : same) CHECK_EQ (n.pitch, (n.start / PPQ) % 2 == 0 ? 36 : 38);
    CHECK (s.rest (2).size() > same.size());
    CHECK (shape (s.rest (3)) != shape (s.rest (2)));
}

TEST ("predict: one note is enough; none, a full clip, an audio clip or a clip that isn't there give nothing; four bars at most, and a loop's own length")
{
    Song none;
    CHECK (none.rest (1).empty());
    CHECK (predict::rest (none.p, 987654, 1).empty());
    Song one;
    one.put (60, 0, PPQ);
    CHECK (one.rest (1).size() >= 3);
    Song full ("Keys", PPQ * 4);
    full.put (60, 0, PPQ * 4);
    CHECK (full.rest (1).empty());
    Song longer ("Keys", PPQ * 64);
    longer.put (60, 0, PPQ);
    for (auto& n : longer.rest (1)) CHECK (n.end() <= PPQ * 16);
    longer.p.clip (longer.clip)->loopLength = PPQ * 8;
    CHECK (! longer.rest (1).empty());
    for (auto& n : longer.rest (1)) CHECK (n.end() <= PPQ * 8);
}

TEST ("predict: in time in three-four, in a clip that starts mid-song and off its bar line, and quick enough to do as notes are put in")
{
    Project p;
    p.tracks.clear();
    p.tempo.setMeters ({ { 0, 3, 4 } });
    const Id t = edit::addTrack (p, TrackKind::Track, "Waltz");
    const Id c = edit::addMidiClip (p, t, PPQ * 3 * 5 + PPQ, PPQ * 11);
    p.clip (c)->length = PPQ * 11;
    for (int i = 0; i < 3; ++i) { Note n; n.pitch = 60 + i * 2; n.start = PPQ * i; n.length = PPQ; edit::addNote (p, c, n); }
    const auto began = std::chrono::steady_clock::now();
    for (int seed = 1; seed <= 20; ++seed)
    {
        const auto notes = predict::rest (p, c, seed);
        CHECK (! notes.empty());
        for (auto& n : notes) CHECK (n.start >= PPQ * 3 && n.end() <= PPQ * 11);
    }
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - began).count() / 20.0;
    std::printf ("    %.1f ms each\n", ms);
    CHECK (ms < 100.0);
}
