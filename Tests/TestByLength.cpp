// Articulations by note length (decision 0179).
#include "Check.h"

#include "ByLength.h"
#include "Edit.h"
#include "Playback.h"

using namespace kal;

namespace
{
ArticulationMap strings()
{
    ArticulationMap m;
    m.name = "BSS Violins";
    int key = 24;
    for (auto* n : { "Legato", "Sustain", "Spiccato", "Staccato", "Marcato", "Pizzicato", "Tremolo" })
    {
        Articulation a;
        a.name = n;
        a.keyswitch = key++;
        m.articulations.push_back (a);
    }
    return m;
}
} // namespace

TEST ("by length: articulations sorted by their names; pizzicato and tremolo never picked")
{
    using bylength::Kind;
    CHECK (bylength::kindOf ("Spiccato") == Kind::VeryShort);
    CHECK (bylength::kindOf ("Vln Staccatissimo") == Kind::VeryShort);
    CHECK (bylength::kindOf ("Stacc.") == Kind::Short);
    CHECK (bylength::kindOf ("Shorts") == Kind::Short);
    CHECK (bylength::kindOf ("Marcato") == Kind::Middle);
    CHECK (bylength::kindOf ("Tenuto") == Kind::Middle);
    CHECK (bylength::kindOf ("Sus") == Kind::Long);
    CHECK (bylength::kindOf ("Long CS") == Kind::Long);
    CHECK (bylength::kindOf ("Legato Slow") == Kind::Legato);
    CHECK (bylength::kindOf ("Pizzicato") == Kind::None);
    CHECK (bylength::kindOf ("Tremolo") == Kind::None);
    CHECK (bylength::kindOf ("Col Legno") == Kind::None);   // not a legato
    CHECK (bylength::kindOf ("Trills HT") == Kind::None);
    const auto map = strings();
    CHECK (bylength::usable (&map));
    ArticulationMap pizzOnly;
    Articulation pz; pz.name = "Pizzicato";
    pizzOnly.articulations = { pz };
    CHECK (! bylength::usable (&pizzOnly));
    CHECK (! bylength::usable (nullptr));
}

TEST ("by length: very short to spiccato, short to staccato, middling to marcato, long to sustain, touching to legato; the nearest when missing")
{
    const auto map = strings();
    CHECK_EQ (bylength::pick (map, 0.1, false), 2);    // Spiccato
    CHECK_EQ (bylength::pick (map, 0.25, false), 3);   // Staccato
    CHECK_EQ (bylength::pick (map, 0.5, false), 4);    // Marcato
    CHECK_EQ (bylength::pick (map, 2.0, false), 1);    // Sustain
    CHECK_EQ (bylength::pick (map, 2.0, true), 0);     // Legato
    // A map with only long and short: middling takes the short, very short too.
    ArticulationMap two;
    Articulation l; l.name = "Long";
    Articulation s; s.name = "Short";
    two.articulations = { l, s };
    CHECK_EQ (bylength::pick (two, 0.5, false), 1);
    CHECK_EQ (bylength::pick (two, 0.05, false), 1);
    CHECK_EQ (bylength::pick (two, 1.5, true), 0);     // no legato: the long
}

TEST ("by length: a track's notes play the articulation picked for their length, as keyswitches; a note's own wins; off, none")
{
    Project p;   // 120 BPM: a beat is half a second
    auto map = strings();
    map.id = p.newId();
    p.articulationMaps.push_back (map);
    const Id t = edit::addTrack (p, TrackKind::Track, "Violins 1");
    p.track (t)->articulationMap = map.id;
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 16);
    edit::addNote (p, clip, { 0, 0, PPQ / 4, 60 });              // 0.125 s: spiccato (key 26)
    edit::addNote (p, clip, { 0, PPQ * 2, PPQ * 4, 62 });        // 2 s, and the next starts before it ends: legato (24)
    edit::addNote (p, clip, { 0, PPQ * 5, PPQ * 4, 64 });        // 2 s, nothing after: sustain (25)
    Note own { 0, PPQ * 12, PPQ / 4, 65 };
    own.articulation = 4;                                        // marcato, chosen by hand (28)
    edit::addNote (p, clip, own);
    auto keyswitches = [&]
    {
        std::vector<int> out;
        for (auto& m : playback::compile (p, *p.track (t)).midi)
            if (m.bytes[0] == 0x90 && m.bytes[1] < 36) out.push_back (m.bytes[1]);
        return out;
    };
    CHECK (keyswitches() == std::vector<int> { 28 });            // off: only the note's own
    p.track (t)->articulateByLength = true;
    CHECK ((keyswitches() == std::vector<int> { 26, 24, 25, 28 }));
    const auto chosen = bylength::picks (p, *p.track (t), *p.clip (clip));
    CHECK_EQ (chosen.size(), size_t (3));                        // the hand-picked one isn't
}

TEST ("by length: chords running into the next chord play sustain, not legato: legato is for a single line")
{
    Project p;
    auto map = strings();
    map.id = p.newId();
    p.articulationMaps.push_back (map);
    const Id t = edit::addTrack (p, TrackKind::Track, "Violas");
    p.track (t)->articulationMap = map.id;
    p.track (t)->articulateByLength = true;
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 16);
    for (int k = 0; k < 2; ++k)
        for (int pitch : { 60, 64, 67 }) edit::addNote (p, clip, { 0, (Tick) k * PPQ * 4, PPQ * 4, pitch });
    for (auto& [id, index] : bylength::picks (p, *p.track (t), *p.clip (clip))) CHECK_EQ (index, 1);   // Sustain
}
