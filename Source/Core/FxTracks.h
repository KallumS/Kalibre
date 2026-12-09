/*
    FxTracks - FX tracks (decision 0172): a track whose clips switch its
    effects on over the master for as long as each clip lasts.

    Every FX track sits on the master bus, before the master's own effects,
    in the song's order: the master's sound goes in, and comes out as
    itself where the track has no clip, through the track's effects where it
    has one, and crossfaded between the two over a clip's fades. Clips that
    overlap on one track add up (to all of the effect at most), so one fading
    out as the next fades in keeps the effect on throughout. The track's
    fader sets how loud the effects are; muting it switches them off.

    A clip's fades are its own fade in and fade out (seconds, as an audio
    clip's), shaped as an audio clip's are drawn: a quarter of a sine. A clip
    without fades eases in and out over 3 ms, so its edges don't click.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <vector>

namespace kal::fxtracks
{

// One clip's stretch of the song, in seconds.
struct Span
{
    double start = 0, end = 0, fadeIn = 0, fadeOut = 0;
    bool operator== (const Span&) const = default;
};

// The FX track's clips that are on (not muted), in seconds, in order.
std::vector<Span> spansOf (const Project&, const Track&);

// How much of the effect is heard at `seconds`, 0 (none: the master as it
// was) to 1 (all of it). Audio thread safe: no allocation.
double amountAt (const std::vector<Span>&, double seconds);

// The FX tracks, in the song's order: the order the master's sound goes through them.
std::vector<Id> chain (const Project&);

} // namespace kal::fxtracks
