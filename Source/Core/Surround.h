/*
    Surround - where a track sits among the speakers (decision 0040).

    The mix can be stereo, quad, 5.1 or 7.1 (channels in the order WAV files
    and Core Audio use: L R C LFE, then the surrounds). A track is placed by
    its pan (left to right) and its front-back position; it's played by the
    two speakers either side of that direction, at constant power. Fully left and
    ahead is the left speaker, fully left and behind the left surround. A
    stereo sound's two sides are placed either side of that, as far apart as
    the front speakers, its left always on the left (0228). The LFE channel
    only gets what's sent to it.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <array>

namespace kal::surround
{

int channels (SurroundFormat);
const char* name (SurroundFormat);

// Gains for each output channel (unused ones 0) for a source at pan
// (-1 left .. 1 right) and frontBack (-1 behind .. 1 in front).
std::array<float, 8> gains (SurroundFormat, double pan, double frontBack);

// A stereo sound's left and right there, each at full power (not for a stereo mix).
struct Sides { std::array<float, 8> left {}, right {}; };
Sides sides (SurroundFormat, double pan, double frontBack);

// How much each channel counts towards loudness (ITU-R BS.1770): the front three once, those at
// the sides 1.41 times, those behind once, the LFE not at all.
std::array<double, 8> loudnessWeights (SurroundFormat);

// Every channel into two, as broadcasters fold it down (ITU-R BS.775): the centre and each
// surround 3 dB down on its side (the centre on both), the LFE left out.
struct Fold { std::array<double, 8> left {}, right {}; };
Fold foldDown (SurroundFormat);

} // namespace kal::surround
