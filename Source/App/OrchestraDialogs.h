/*
    OrchestraDialogs - the questions the new commands ask (decisions 0157-0167):
    names for several tracks, how many copies, an instrument's range, a run, a
    chord typed on the harmony lane, the export queue, a library's settings,
    a track preset's name. Each is a question asked with ui::present, near the
    top of the window (0110); what's answered goes to the Controller as one
    undo step.
*/

#pragma once

#include "Controller.h"
#include "Menu.h"
#include "Question.h"

namespace kal::uikf { class FilePanels; }

namespace kal::orchestra
{

void renameTracks (Controller&);
void duplicateSeveralTimes (Controller&);
void playableRange (Controller&);
// A new run at the cursor in the chosen clip, or the chosen run changed.
void runDialog (Controller&, bool editChosen);
// A chord typed over [start, end); `now` what's there.
void typeChord (Controller&, Tick start, Tick end, const kf::String& now);
// Revoicing what's under [from, to), as a menu: Invert Up, Down, Open, Close, Fit, Voice Leading.
kf::ui::Menu revoiceMenu (Controller&, Tick from, Tick to, bool typed);
// The export queue: what's in it, to add to, take from, or do.
void exportQueue (Controller&, uikf::FilePanels&);
// Its window, not yet shown: the same size and the same buttons in the same
// places however long the queue or its names (the UAT: a blind click landed on
// Take the Last One Out once the list had widened it). Delete its custom
// components with it.
kf::ui::Question exportQueueWindow (const Controller&);
// What there is to say of its exports once they're done, all of it (0221, 0229).
kf::ui::Question exportNotesWindow (const std::vector<kf::String>& notes);
void rememberLibrary (Controller&);
void importLibrary (Controller&, uikf::FilePanels&);
void shareLibrary (Controller&, uikf::FilePanels&);
void saveTrackPreset (Controller&, Id clicked = 0);   // clicked: the track right-clicked
// Give To (0178): the chosen notes to the tracks ticked, copied or moved.
void giveNotes (Controller&);
// The Track Presets menu: save, each preset to load, the folder.
kf::ui::Menu trackPresetsMenu (Controller&);

} // namespace kal::orchestra
