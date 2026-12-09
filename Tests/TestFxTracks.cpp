// FX tracks (decision 0172): how much of the effect is heard, clip by clip, through fades and crossfades.
#include "Check.h"

#include "Edit.h"
#include "FxTracks.h"
#include "Playback.h"

#include <cmath>

using namespace kal;

TEST ("fx tracks: a clip's effect is all there inside it, none outside, and fades in and out as a quarter sine")
{
    Project p;   // 120 BPM: a beat is half a second
    const Id fx = edit::addTrack (p, TrackKind::Fx, "FX");
    CHECK (p.track (fx) && p.track (fx)->isFx() && p.track (fx)->holdsClips() && ! p.track (fx)->records());
    const Id clip = edit::addMidiClip (p, fx, PPQ * 2, PPQ * 4);   // 1 s to 3 s
    p.clip (clip)->audio.fadeIn = 0.5;
    p.clip (clip)->audio.fadeOut = 0.25;
    const auto spans = fxtracks::spansOf (p, *p.track (fx));
    CHECK_EQ (spans.size(), size_t (1));
    CHECK ((spans.front() == fxtracks::Span { 1.0, 3.0, 0.5, 0.25 }));
    CHECK_EQ (fxtracks::amountAt (spans, 0.5), 0.0);
    CHECK_EQ (fxtracks::amountAt (spans, 1.0), 0.0);                                   // the fade starts from nothing
    CHECK (std::abs (fxtracks::amountAt (spans, 1.25) - std::sin (3.14159265 / 4)) < 1e-9);   // half way in
    CHECK_EQ (fxtracks::amountAt (spans, 2.0), 1.0);
    CHECK (std::abs (fxtracks::amountAt (spans, 2.875) - std::sin (3.14159265 / 4)) < 1e-9);  // half way out
    CHECK_EQ (fxtracks::amountAt (spans, 3.0), 0.0);
    CHECK_EQ (fxtracks::amountAt (spans, 4.0), 0.0);
    // A muted clip is no span; an ordinary track has none.
    p.clip (clip)->muted = true;
    CHECK (fxtracks::spansOf (p, *p.track (fx)).empty());
    const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
    edit::addMidiClip (p, t, 0, PPQ * 4);
    CHECK (fxtracks::spansOf (p, *p.track (t)).empty());
    CHECK ((fxtracks::chain (p) == std::vector<Id> { fx }));
}

TEST ("fx tracks: clips that overlap crossfade, the effect on throughout; it never goes past all of it")
{
    Project p;
    const Id fx = edit::addTrack (p, TrackKind::Fx, "FX");
    const Id a = edit::addMidiClip (p, fx, 0, PPQ * 4);        // 0 to 2 s, fading out over its last half second
    const Id b = edit::addMidiClip (p, fx, PPQ * 3, PPQ * 4);  // 1.5 to 3.5 s, fading in over its first
    p.clip (a)->audio.fadeOut = 0.5;
    p.clip (b)->audio.fadeIn = 0.5;
    const auto spans = fxtracks::spansOf (p, *p.track (fx));
    for (double s = 0.01; s < 3.49; s += 0.01) CHECK (fxtracks::amountAt (spans, s) > 0.999);
    // Two clips wholly over each other: still all of it, not twice.
    edit::addMidiClip (p, fx, 0, PPQ * 4);
    CHECK_EQ (fxtracks::amountAt (fxtracks::spansOf (p, *p.track (fx)), 1.0), 1.0);
}

TEST ("fx tracks: their clips play nothing, take audio effects only, and are saved as fx tracks")
{
    Project p;
    const Id fx = edit::addTrack (p, TrackKind::Fx, "FX");
    const Id clip = edit::addMidiClip (p, fx, 0, PPQ * 4);
    edit::addNote (p, clip, { 0, 0, PPQ, 60 });
    CHECK (playback::compile (p, *p.track (fx)).midi.empty());
    PluginRef synth; synth.format = "Kalibre"; synth.identifier = "synth"; synth.isInstrument = true;
    CHECK_EQ (edit::addDevice (p, fx, synth, DeviceRole::Instrument), Id (0));
    PluginRef gain; gain.format = "Kalibre"; gain.identifier = "gain";
    CHECK (edit::addDevice (p, fx, gain, DeviceRole::AudioFx) != 0);
}

namespace
{
AutomationLane laneOf (const Track& t)
{
    return t.automation.empty() ? AutomationLane() : t.automation.front();
}
std::vector<Tick> ticksOf (const AutomationLane& l)
{
    std::vector<Tick> out;
    for (auto& p : l.points) out.push_back (p.tick);
    return out;
}
} // namespace

TEST ("fx tracks: each clip keeps the automation drawn in it, and takes it where it goes; what's outside clips stays")
{
    Project p;
    const Id fx = edit::addTrack (p, TrackKind::Fx, "FX");
    PluginRef gain; gain.format = "Kalibre"; gain.identifier = "gain";
    const Id dev = edit::addDevice (p, fx, gain, DeviceRole::AudioFx);
    const Id a = edit::addMidiClip (p, fx, PPQ * 4, PPQ * 4);   // beats 4 to 8
    const Id b = edit::addMidiClip (p, fx, PPQ * 12, PPQ * 4);  // beats 12 to 16
    // A lane on the effect's first knob: points in each clip, and one outside both.
    AutomationLane lane;
    lane.id = p.newId();
    lane.target.kind = AutoTarget::Kind::DeviceParam;
    lane.target.device = dev;
    lane.target.param = 0;
    lane.points = { { PPQ * 1, 0.5 }, { PPQ * 5, 0.1 }, { PPQ * 6, 0.9 }, { PPQ * 13, 0.3 } };
    Project before = p;
    p.track (fx)->automation.push_back (lane);
    fxtracks::carryAutomation (before, p);
    // Each clip keeps its own, from its start.
    CHECK_EQ (p.clip (a)->automation.size(), size_t (1));
    CHECK ((ticksOf (p.clip (a)->automation.front()) == std::vector<Tick> { PPQ, PPQ * 2 }));
    CHECK ((ticksOf (p.clip (b)->automation.front()) == std::vector<Tick> { PPQ }));

    // The first clip moved eight beats later, over empty time: its two points go with it; the
    // second clip's and the one outside stay.
    before = p;
    p.clip (a)->start = PPQ * 20;
    fxtracks::carryAutomation (before, p);
    CHECK ((ticksOf (laneOf (*p.track (fx))) == std::vector<Tick> { PPQ * 1, PPQ * 13, PPQ * 21, PPQ * 22 }));
    const auto after = laneOf (*p.track (fx));   // kept: CHECK_EQ holds a reference into it
    CHECK_EQ (after.points[2].value, 0.1);

    // A copy of the second clip (a new clip, its automation with it) at beat 28.
    before = p;
    Clip copy = *p.clip (b);
    copy.id = p.newId();
    copy.start = PPQ * 28;
    p.track (fx)->clips().push_back (copy);
    fxtracks::carryAutomation (before, p);
    CHECK ((ticksOf (laneOf (*p.track (fx))) == std::vector<Tick> { PPQ * 1, PPQ * 13, PPQ * 21, PPQ * 22, PPQ * 29 }));

    // Trimmed shorter from the left (its content where it was): the points stay in time.
    before = p;
    p.clip (b)->start += PPQ * 2;
    p.clip (b)->offset += PPQ * 2;
    p.clip (b)->length -= PPQ * 2;
    fxtracks::carryAutomation (before, p);
    CHECK ((ticksOf (laneOf (*p.track (fx))) == std::vector<Tick> { PPQ * 1, PPQ * 13, PPQ * 21, PPQ * 22, PPQ * 29 }));
    CHECK (p.clip (b)->automation.empty());   // its point at 13 is outside it now

    // The copy deleted: its point goes; the moved clip's stay.
    before = p;
    auto& clips = p.track (fx)->clips();
    clips.erase (std::remove_if (clips.begin(), clips.end(), [&] (const Clip& c) { return c.id == copy.id; }), clips.end());
    fxtracks::carryAutomation (before, p);
    CHECK ((ticksOf (laneOf (*p.track (fx))) == std::vector<Tick> { PPQ * 1, PPQ * 13, PPQ * 21, PPQ * 22 }));
}
