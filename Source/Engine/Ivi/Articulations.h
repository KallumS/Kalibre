// Kalibre's own copy of Instant Virtual Instrument's engine (stage 6, 0199
// layer 4): the original's Core/Articulations.h (KallumS/Instant-Virtual-Instrument),
// on Kalibre's own parts (IviKf.h). Change it as the original changes.
#pragma once

#include "IviKf.h"

namespace kal::ivi
{

/** Articulations generated automatically from the single source sample. */
enum class Articulation : int
{
    Sustain = 0,  // long note, looped sustain
    Legato,       // monophonic, notes glide into each other without re-attacking
    Staccato,     // short, detached
    Spiccato,     // very short, bouncy and bright
    Marcato,      // accented attack falling back to a held note
    Pizzicato,    // plucked: frozen spectrum, frequency-dependent decay
    Tremolo,      // rapid re-articulated amplitude/brightness modulation
    Swell,        // crescendo through the dynamic layers
    Fortepiano,   // loud attack dropping immediately to soft
    Count
};

constexpr int kNumArticulations = (int) Articulation::Count;

kf::String articulationName (Articulation a);
kf::String articulationShortName (Articulation a);
std::vector<kf::String> articulationNames();

/** One-shot articulations play to completion and ignore note-off. */
bool isOneShot (Articulation a) noexcept;

/** Long articulations can follow the mod wheel for dynamics. */
bool isLong (Articulation a) noexcept;

} // namespace kal::ivi
