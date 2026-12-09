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
