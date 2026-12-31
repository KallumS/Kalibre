// AutoCC in Kalibre (decision 0060): the CC lanes AutoCC would play for a
// clip's notes, and the instrument names that let the Auto button work.
// The numbers are AutoCC's own (its README, measured on its engine).
#include "Check.h"
#include "AutoCc.h"
#include "Controllers.h"
#include "Edit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace kal;

namespace
{
// A clip at bar 1, 120 bpm (a quarter note is half a second).
struct Song
{
    Project p;
    Id track = 0, clip = 0;
    Song()
    {
        p.tempo.setTempos ({ { 0, 120.0, false } });
        track = edit::addTrack (p, TrackKind::Track, "Violins 1");
        clip = edit::addMidiClip (p, track, 0, PPQ * 32);
    }
    Clip& c() { return *p.clip (clip); }
    void note (double fromSeconds, double seconds, int velocity = 127)
    {
        Note n;
        n.start = (Tick) std::llround (fromSeconds * 2.0 * PPQ);
        n.length = (Tick) std::llround (seconds * 2.0 * PPQ);
        n.pitch = 67;
        n.velocity = velocity;
        edit::addNote (p, clip, n);
    }
};

std::vector<MidiEvent> lane (const std::vector<MidiEvent>& evs, int cc)
{
    std::vector<MidiEvent> out;
    for (auto& e : evs) if (e.type == EventType::Controller && e.number == cc) out.push_back (e);
    return out;
}

int highest (const std::vector<MidiEvent>& evs) { int v = -1; for (auto& e : evs) v = std::max (v, e.value); return v; }
int lowestAfter (const std::vector<MidiEvent>& evs, Tick from, Tick to)
{
    int v = 999;
    for (auto& e : evs) if (e.tick > from && e.tick < to) v = std::min (v, e.value);
    return v;
}
} // namespace

TEST ("autocc: the instrument in a track's name, as AutoCC's families")
{
    using autocc::Family;
    CHECK (autocc::familyFor ("Violins 1") == Family::Strings);
    CHECK (autocc::familyFor ("Vln II") == Family::Strings);
    CHECK (autocc::familyFor ("Celli") == Family::Strings);
    CHECK (autocc::familyFor ("Double Basses") == Family::Strings);
    CHECK (autocc::familyFor ("Horns a4") == Family::Brass);
    CHECK (autocc::familyFor ("Bass Trombone") == Family::Brass);
    CHECK (autocc::familyFor ("Tpt 1") == Family::Brass);
    CHECK (autocc::familyFor ("English Horn") == Family::Woodwinds);   // a woodwind, though it says horn
    CHECK (autocc::familyFor ("Bass Clarinet") == Family::Woodwinds);
    CHECK (autocc::familyFor ("Flute") == Family::Woodwinds);
    CHECK (autocc::familyFor ("Full Orchestra") == Family::Ensemble);
    CHECK (autocc::familyFor ("Synth Bass") == Family::None);
    CHECK (autocc::familyFor ("Piano") == Family::None);
    CHECK (autocc::familyFor ("Track 1") == Family::None);

    // A track named for nothing, with an instrument that is: found there.
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Track 1");
    PluginRef r;
    r.name = "BBC SO Violas";
    r.format = "VST3";
    r.identifier = "x";
    edit::addDevice (p, t, r, DeviceRole::Instrument);
    const auto found = autocc::familyFor (*p.track (t));
    CHECK (found.family == Family::Strings);
    CHECK_EQ (found.from, std::string ("BBC SO Violas"));
}

TEST ("autocc: every instrument of each section, in the ways track names write them")
{
    using autocc::Family;
    const char* strings[] { "Violin 1", "Violins 1", "Vlns one", "Vln. I", "VlnII", "1st Violins", "Violins1", "V1", "V2", "Vn 2",
                            "Viola", "Violas", "Vla", "Vlas", "Va", "Cello", "Cellos", "Celli", "Vc", "Vcs", "Vlc", "Violoncello",
                            "Double Bass", "Double Basses", "Contrabass", "Basses", "CB", "String Bass", "Strings", "Str", "Stgs",
                            "Violini I", "Viole", "Violoncelli", "Contrabbassi", "Violons", "Violoncelles", "Contrebasses",
                            "Violinen", "Geigen", "Bratschen", "Kontrab\xc3\xa4sse", "Fiddle", "Erhu", "Viola da Gamba", "Octobass",
                            "V i o l i n s  1", "Spitfire Symphonic Strings" };
    const char* brass[] { "Horn", "Horns", "French Horn", "Horn in F", "Hn 1", "Hns", "Fhn", "Horns a4", "Corni", "H\xc3\xb6rner",
                          "Trumpet", "Trumpets 1-2", "Tpt", "Tpts", "Trp", "Piccolo Trumpet", "Trombe", "Trompeten", "Trombone",
                          "Trombones", "Tbn", "Trb", "Bones", "Bass Trombone", "Tromboni", "Posaunen", "Tuba", "Tubas",
                          "Cimbasso", "Euphonium", "Flugelhorn", "Fl\xc3\xbcgelhorn", "Cornet", "Bugle", "Mellophone",
                          "Sousaphone", "Wagner Tuba", "Alto Horn", "Sackbut", "Brass", "Low Brass" };
    const char* winds[] { "Flute", "Flutes 1-3", "Fl 1", "Fls", "Alto Flute", "Bass Flute", "Piccolo", "Picc", "Ottavino", "Oboe",
                          "Oboes", "Ob", "Oboe d\'Amore", "English Horn", "Cor Anglais", "Corno Inglese", "Englischhorn", "Clarinet",
                          "Clarinets in Bb", "Cl", "Clar", "Bass Clarinet", "Basset Horn", "Bassoon", "Bassoons", "Bsn",
                          "Contrabassoon", "Contrafagotto", "Fagotti", "Fl\xc3\xb6ten", "Fl\xc3\xbbte", "Hautbois", "Klarinetten",
                          "Saxophone", "Alto Sax", "Baritone Sax", "Recorder", "Tin Whistle", "Low Whistle", "Pan Flute",
                          "Shakuhachi", "Bansuri", "Dizi", "Duduk", "Ocarina", "Bagpipes", "Woodwinds", "Winds", "WW" };
    for (auto* n : strings) { CHECK (autocc::familyFor (n) == Family::Strings); if (autocc::familyFor (n) != Family::Strings) std::printf ("    not strings: %s\n", n); }
    for (auto* n : brass) { CHECK (autocc::familyFor (n) == Family::Brass); if (autocc::familyFor (n) != Family::Brass) std::printf ("    not brass: %s\n", n); }
    for (auto* n : winds) { CHECK (autocc::familyFor (n) == Family::Woodwinds); if (autocc::familyFor (n) != Family::Woodwinds) std::printf ("    not woodwinds: %s\n", n); }
    // Every name Orchestration Helper (KallumS/Orchestration-Helper) gives these instruments.
    const char* ohStrings[] { "violin i", "violins ii", "first violins", "second violins", "vn", "vns", "fiddle", "vln", "alto violin",
                              "'cellos", "violoncellos", "double-bass", "doublebass", "d. basses", "db", "string bass",
                              "string quartet", "string orchestra", "bowed strings", "stringed instruments", "string group" };
    const char* ohWinds[] { "concert flute", "transverse flute", "piccolos", "piccolo flute", "altoflute", "flute in g", "alto fl",
                            "englishhorn", "eng horn", "eh", "alto oboe", "b flat clarinet", "a clarinet", "e flat clarinet",
                            "eb clarinet", "small clarinet", "piccolo clarinet", "d clarinet", "sopranino clarinet", "bassclarinet",
                            "bass cl", "bcl", "pedal clarinet", "fagotto", "fagott", "fag", "bn", "c-fag", "cbn", "double-bassoon",
                            "wood-wind", "wood wind", "wws", "woodwind section" };
    const char* ohBrass[] { "french horns", "waldhorn", "corno", "f horn", "cor", "tromba", "clarino", "alto trumpet", "small trumpet",
                            "bass trumpet", "cornetts", "corneta", "cornet a pistons", "posaune", "sackbut", "tenor trombone",
                            "wagner tubas", "tuben", "ophicleide", "brasswind", "brass-wind", "brass group", "horns and trumpets" };
    for (auto* n : ohStrings) { CHECK (autocc::familyFor (n) == Family::Strings); if (autocc::familyFor (n) != Family::Strings) std::printf ("    not strings: %s\n", n); }
    for (auto* n : ohWinds) { CHECK (autocc::familyFor (n) == Family::Woodwinds); if (autocc::familyFor (n) != Family::Woodwinds) std::printf ("    not woodwinds: %s\n", n); }
    for (auto* n : ohBrass) { CHECK (autocc::familyFor (n) == Family::Brass); if (autocc::familyFor (n) != Family::Brass) std::printf ("    not brass: %s\n", n); }
    // AutoCC has nothing for percussion, harp, piano or voices: those stay off, though they share words.
    for (auto* n : { "Choir Basses", "Chorus Altos", "Orchestra Bells", "Bass Drum", "Gran Cassa", "Timpani", "Tubular Bells", "Harps",
                     "Celesta", "Harpsichord", "Mezzo-Soprano", "Tenor Voice", "Glockenspiel" })
    {
        CHECK (autocc::familyFor (n) == Family::None);
        if (autocc::familyFor (n) != Family::None) std::printf ("    should be none: %s\n", n);
    }
    for (auto* n : { "Full Orchestra", "Tutti", "Orchestral Hits" }) CHECK (autocc::familyFor (n) == Family::Ensemble);
    for (auto* n : { "Synth Bass", "Bass", "Electric Bass", "Piano", "Harp", "Choir", "Pad", "Drums", "Track 1", "Vocals 1", "Lead Synth", "Wind", "Vox V2", "Altos" })
    {
        CHECK (autocc::familyFor (n) == Family::None);
        if (autocc::familyFor (n) != Family::None) std::printf ("    should be none: %s\n", n);
    }
}

TEST ("autocc: a held string note swells from 85 to 116 on CC1, holds, and falls back; CC7 and CC21 are held levels")
{
    Song s;
    s.note (1.0, 4.0);
    const auto evs = autocc::render (s.c(), s.p.tempo, autocc::Family::Strings);
    const auto cc1 = lane (evs, 1), cc11 = lane (evs, 11), cc7 = lane (evs, 7), cc21 = lane (evs, 21);
    CHECK (! cc1.empty() && cc1.front().value == 85 && cc1.front().tick == 0);   // the resting level, from the start
    CHECK_EQ (highest (cc1), 116);
    CHECK_EQ (highest (cc11), 118);
    // Swelled by 2.2 s after the note began; still there just before it ends.
    const Tick at3_3s = (Tick) (3.3 * 2 * PPQ), at4_9s = (Tick) (4.9 * 2 * PPQ);
    CHECK (lowestAfter (cc1, at3_3s, at4_9s) >= 115);
    // Back at the floor a second after the key comes up.
    CHECK_EQ (cc1.back().value, 85);
    CHECK (cc1.back().tick <= (Tick) (6.05 * 2 * PPQ));
    CHECK_EQ (cc7.size(), size_t (1));
    CHECK_EQ (cc7.front().value, 94);
    CHECK_EQ (cc21.size(), size_t (1));
    CHECK_EQ (cc21.front().value, 92);
}

TEST ("autocc: a key touched for 200 ms takes Strings CC1 only to 91 (AutoCC's README)")
{
    Song s;
    s.note (1.0, 0.2, 100);
    const auto cc1 = lane (autocc::render (s.c(), s.p.tempo, autocc::Family::Strings), 1);
    CHECK_EQ (highest (cc1), 91);
}

TEST ("autocc: a note soon after the last carries the line on; after a long break it swells again")
{
    Song s;
    s.note (0.5, 3.0);
    s.note (3.7, 2.0);    // 0.2 s after: no new swell, the lane holds where it fell to
    const auto cc1 = lane (autocc::render (s.c(), s.p.tempo, autocc::Family::Strings), 1);
    CHECK (lowestAfter (cc1, (Tick) (3.5 * 2 * PPQ), (Tick) (5.6 * 2 * PPQ)) >= 105);

    Song t;
    t.note (0.5, 3.0);
    t.note (6.0, 2.0);    // 2.5 s after: fallen to the floor, then a fresh swell
    const auto again = lane (autocc::render (t.c(), t.p.tempo, autocc::Family::Strings), 1);
    CHECK_EQ (lowestAfter (again, (Tick) (3.5 * 2 * PPQ), (Tick) (6.01 * 2 * PPQ)), 85);
}

// The sustain pedal and several channels, as AutoCC 1.7 plays them (0060).
namespace
{
void pedalAt (Song& s, double seconds, int value, int channel = 0)
{
    MidiEvent e;
    e.type = EventType::Controller;
    e.number = 64;
    e.value = value;
    e.channel = channel;
    e.tick = (Tick) std::llround (seconds * 2.0 * PPQ);
    s.c().midi.events.push_back (e);
}
Tick tickOf (double seconds) { return (Tick) std::llround (seconds * 2.0 * PPQ); }
bool same (const std::vector<MidiEvent>& a, const std::vector<MidiEvent>& b)
{
    return std::equal (a.begin(), a.end(), b.begin(), b.end(), [] (const MidiEvent& x, const MidiEvent& y)
    { return x.tick == y.tick && x.number == y.number && x.value == y.value && x.channel == y.channel; });
}
int valueAt (const std::vector<MidiEvent>& evs, Tick at)
{
    int v = -1;
    for (auto& e : evs) if (e.tick <= at) v = e.value;
    return v;
}
} // namespace

TEST ("autocc: a pedal that isn't holding anything changes nothing: not the fall, and not whether the next note swells")
{
    // Low values all through the fall, as a half-pedal or a pedal at rest sends them.
    Song plain, s;
    for (auto* x : { &plain, &s }) x->note (0.5, 3.0);
    for (int i = 0; i < 20; ++i) pedalAt (s, 3.55 + i * 0.1, i % 2 ? 0 : 20);
    CHECK (same (autocc::render (s.c(), s.p.tempo, autocc::Family::Strings), autocc::render (plain.c(), plain.p.tempo, autocc::Family::Strings)));

    // A note 0.7 s after the key came up swells again, though a pedal-up came 0.2 s before it.
    Song a, b;
    for (auto* x : { &a, &b }) { x->note (0.5, 3.0); x->note (4.2, 3.0); }
    pedalAt (b, 4.0, 0);
    const auto want = autocc::render (a.c(), a.p.tempo, autocc::Family::Strings);
    CHECK_EQ (valueAt (lane (want, 1), tickOf (7.0)), 116);
    CHECK (same (autocc::render (b.c(), b.p.tempo, autocc::Family::Strings), want));
}

TEST ("autocc: the pedal still holds the arc, and lifting it lets go once")
{
    Song s;
    s.note (0.5, 3.0);
    pedalAt (s, 1.0, 127);
    pedalAt (s, 5.0, 40);
    pedalAt (s, 5.3, 20);   // on its way up: the fall isn't begun again
    pedalAt (s, 5.6, 0);
    const auto cc1 = lane (autocc::render (s.c(), s.p.tempo, autocc::Family::Strings), 1);
    CHECK_EQ (valueAt (cc1, tickOf (4.95)), 116);
    CHECK_EQ (cc1.back().value, 85);
    CHECK (cc1.back().tick <= tickOf (6.05));
}

TEST ("autocc: another channel's pedal doesn't let go of a held line")
{
    Song s;
    s.note (0.5, 3.0);
    pedalAt (s, 1.0, 127, 0);
    pedalAt (s, 4.0, 0, 1);
    const auto cc1 = lane (autocc::render (s.c(), s.p.tempo, autocc::Family::Strings), 1);
    CHECK_EQ (valueAt (cc1, tickOf (8.0)), 116);
}

TEST ("autocc: a key held on two channels is two keys, and a second note-off for one already up isn't a key-up")
{
    Song s;
    s.note (0.5, 4.5);
    Note other = s.c().midi.notes.front();
    other.channel = 1;
    other.length = tickOf (2.0);
    s.c().midi.notes.push_back (other);
    const auto two = autocc::render (s.c(), s.p.tempo, autocc::Family::Strings);
    int last = -1;
    for (auto& e : two) if (e.number == 1 && e.tick <= tickOf (4.9)) last = e.value;
    CHECK_EQ (last, 116);

    // One pitch written twice over: the first note-off ends it, the second changes nothing.
    Song once, twice;
    once.note (0.5, 3.0);
    twice.note (0.5, 3.0);
    Note n = twice.c().midi.notes.front();
    n.length = tickOf (3.5);
    twice.c().midi.notes.push_back (n);
    CHECK (same (autocc::render (twice.c(), twice.p.tempo, autocc::Family::Strings), autocc::render (once.c(), once.p.tempo, autocc::Family::Strings)));
}

TEST ("autocc: a channel's first note brings it every lane's value, the held levels too")
{
    Song s;
    s.note (0.5, 1.0);
    s.note (3.0, 1.0);
    for (auto& n : s.c().midi.notes) n.channel = n.start < tickOf (2.0) ? 0 : 3;
    std::vector<int> got;
    for (auto& e : autocc::render (s.c(), s.p.tempo, autocc::Family::Strings))
        if (e.channel == 3 && e.tick <= tickOf (3.0)) got.push_back (e.number * 1000 + e.value);
    CHECK (got == std::vector<int> ({ 1085, 11094, 7094, 21092 }));
}

TEST ("autocc: brass starts high and blooms; woodwinds start low")
{
    Song s;
    s.note (0.5, 3.0);
    const auto brass = lane (autocc::render (s.c(), s.p.tempo, autocc::Family::Brass), 1);
    CHECK_EQ (brass.front().value, 102);
    CHECK_EQ (highest (brass), 109);
    const auto winds = lane (autocc::render (s.c(), s.p.tempo, autocc::Family::Woodwinds), 1);
    CHECK_EQ (winds.front().value, 46);
    CHECK_EQ (highest (winds), 63);
}

TEST ("autocc: Auto fills the clip's lanes, replacing what those lanes had and nothing else, and shows them")
{
    Song s;
    s.note (0.5, 2.0);
    MidiEvent old;
    old.type = EventType::Controller;
    old.number = 1;
    old.value = 5;
    old.tick = PPQ;
    MidiEvent pan = old;
    pan.number = 10;
    s.c().midi.events = { old, pan };
    s.p.track (s.track)->ccLanes = { 64 };
    const auto written = autocc::fill (s.p, s.clip, autocc::Family::Strings);
    CHECK (written == std::vector<int> ({ 1, 11, 7, 21 }));
    const auto& evs = s.c().midi.events;
    CHECK (std::none_of (evs.begin(), evs.end(), [] (const MidiEvent& e) { return e.number == 1 && e.value == 5; }));
    CHECK (std::any_of (evs.begin(), evs.end(), [] (const MidiEvent& e) { return e.number == 10; }));   // pan kept
    CHECK (std::is_sorted (evs.begin(), evs.end(), [] (const MidiEvent& a, const MidiEvent& b) { return a.tick < b.tick; }));
    const auto& lanes = s.p.track (s.track)->ccLanes;
    for (int cc : { 64, 1, 11, 7, 21 }) CHECK (std::find (lanes.begin(), lanes.end(), cc) != lanes.end());
}

TEST ("controllers: the standard names")
{
    CHECK_EQ (controllers::name (1), std::string ("Modulation"));
    CHECK_EQ (controllers::name (11), std::string ("Expression"));
    CHECK_EQ (controllers::name (64), std::string ("Sustain Pedal"));
    CHECK_EQ (controllers::name (74), std::string ("Brightness (Cutoff)"));
    CHECK_EQ (controllers::name (3), std::string ("Undefined"));
    CHECK_EQ (controllers::label (7), std::string ("CC 7 Volume"));
    // A new track shows the two every orchestral library reads.
    Track t;
    CHECK (t.ccLanes == std::vector<int> ({ 1, 11 }));
}
