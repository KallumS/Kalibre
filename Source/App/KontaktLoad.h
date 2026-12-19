/*
    KontaktLoad - an .nki loaded into a track's Kontakt without the musician
    opening Kontakt (decision 0182, a test to try on the Mac).

    Two ways, to compare:

    - Drop, as the orchestral DAW does (its log, 10 December): Kontakt's window is
      opened where it can't be seen (or used where it's open already), the
      .nki is handed to its view as a dropped file, and Kontakt's state is
      watched until it moves off where it was and settles. That state is kept
      (Application Support/Kalibre/Kontakt States, by the file and its date),
      so the same .nki loads at once next time, by the state alone.
    - Wrap: the .nki's own bytes handed to Kontakt as its state (both are
      Native Instruments' "hsin" container), to see whether Kontakt takes it.

    Compare tries Wrap, puts Kontakt back as it was, then Drop, and says what
    each did in the message line. The drop is the Mac's (KontaktDropMac.mm);
    on Windows and Linux only Wrap and the kept states work for now.
*/

#pragma once

#include "Model.h"
#include "Files.h"
#include "Draw.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace kal
{
class Controller;
}

namespace kal { class DevicePanel; }

namespace kal::kontakt
{

enum class Way { Drop, Wrap, Compare };

// The track's Kontakt, if its instrument is one (0 when not).
Id kontaktOn (const Controller&, Id track);

// Loads `nki` into the track's Kontakt the chosen way, then says what happened. One at a time.
void load (Controller&, Id track, const kf::File& nki, Way);
bool busy();

// The state kept for an .nki loaded by a drop before, in `folder`: its file, whether there is one or not.
kf::File keptStateFor (const kf::File& folder, const kf::File& nki, const kf::String& pluginFormat);

// A file handed to a plug-in's window as if dropped on it, at `where` (0-1 across and down).
// Says what it did in `said`. False where nothing in the window takes files (and off the Mac).
bool dropFile (DevicePanel&, const kf::File&, kf::draw::Point where, kf::String& said);

} // namespace kal::kontakt
