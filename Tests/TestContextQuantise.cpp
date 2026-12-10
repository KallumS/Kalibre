// Context Quantise (decision 0180): each beat to the grid its notes fit, straight, triplet or dotted.
#include "Check.h"

#include "ContextQuantise.h"
#include "Edit.h"

using namespace kal;

namespace
{
std::vector<Tick> starts (const Project& p, Id clip)
{
    std::vector<Tick> out;
    for (auto& n : p.clip (clip)->midi.notes) out.push_back (n.start);
    return out;
}
} // namespace

TEST ("context quantise: four on the floor stays on the beat, a triplet fill stays triplets, sixteenths stay sixteenths")
{
    TempoMap tempo;
    const Tick v = PPQ / 4;   // 1/16
    // Bar 1: four on the floor, played a little loose.
    std::vector<Tick> onsets { 0 + 15, PPQ - 12, PPQ * 2 + 8, PPQ * 3 - 10 };
    // Bar 2, beat 1: triplet eighths (320 apart), loose; beat 2: sixteenths, loose.
    const Tick bar2 = PPQ * 4;
    for (Tick t : { bar2 + 0 + 12, bar2 + 320 - 14, bar2 + 640 + 10 }) onsets.push_back (t);
    for (Tick t : { bar2 + PPQ + 9, bar2 + PPQ + 240 - 11, bar2 + PPQ + 480 + 13, bar2 + PPQ + 720 - 8 }) onsets.push_back (t);
    std::vector<contextq::Beat> beats;
    const auto out = contextq::targets (tempo, onsets, v, &beats);
    CHECK ((out == std::vector<Tick> { 0, PPQ, PPQ * 2, PPQ * 3,
                                       bar2, bar2 + 320, bar2 + 640,
                                       bar2 + PPQ, bar2 + PPQ + 240, bar2 + PPQ + 480, bar2 + PPQ + 720 }));
    // Plain quantise to 1/16 would have broken the triplet: 306 goes to 240.
    CHECK ((bar2 + 320 - 14 + v / 2) / v * v != bar2 + 320);
    int triplets = 0, straight = 0;
    for (auto& b : beats) { triplets += b.feel == contextq::Feel::Triplet ? 1 : 0; straight += b.feel == contextq::Feel::Straight ? 1 : 0; }
    CHECK_EQ (triplets, 1);
    CHECK (straight >= 5);
}

TEST ("context quantise: a dotted rhythm keeps its dots; loose straight playing isn't made triplets")
{
    TempoMap tempo;
    // Dotted eighths (720 apart) with 1/8 chosen: plain quantise would move 720 to 480 or 960.
    const Tick v = PPQ / 2;
    std::vector<Tick> dotted { 0 + 10, 720 - 15, 1440 + 12, 2160 - 9, 2880 + 6 };
    std::vector<contextq::Beat> beats;
    const auto out = contextq::targets (tempo, dotted, v, &beats);
    CHECK ((out == std::vector<Tick> { 0, 720, 1440, 2160, 2880 }));
    bool anyDotted = false;
    for (auto& b : beats) anyDotted |= b.feel == contextq::Feel::Dotted;
    CHECK (anyDotted);
    // Sixteenths played loosely (up to a sixth of a sixteenth off): still sixteenths.
    const Tick s = PPQ / 4;
    std::vector<Tick> loose;
    const int wobble[] { 30, -35, 25, -40, 38, -20, 33, -28 };
    for (int i = 0; i < 16; ++i) loose.push_back (std::max<Tick> (0, i * s + wobble[i % 8]));
    beats.clear();
    const auto straightOut = contextq::targets (tempo, loose, s, &beats);
    for (int i = 0; i < 16; ++i) CHECK_EQ (straightOut[(size_t) i], i * s);
    for (auto& b : beats) CHECK (b.feel == contextq::Feel::Straight);
}

TEST ("context quantise: a MIDI clip's notes moved, lengths kept, as plain quantise moves them; the chosen ones only")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Drums");
    const Id clip = edit::addMidiClip (p, t, 0, PPQ * 8);
    std::vector<Id> ids;
    for (Tick at : { Tick (15), 320 - 14 + PPQ, 640 + 10 + PPQ }) ids.push_back (edit::addNote (p, clip, { 0, at, 100, 36 }));
    const auto counts = contextq::quantiseNotes (p, clip, {}, PPQ / 4);
    CHECK ((starts (p, clip) == std::vector<Tick> { 0, PPQ + 320, PPQ + 640 }));
    for (auto& n : p.clip (clip)->midi.notes) CHECK_EQ (n.length, 100);
    CHECK_EQ (counts.triplet, 1);
}
