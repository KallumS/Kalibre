# 0176. A folder named for a family gathers that family's tracks

## Context

Asked (9 December): when a folder has a standard name (Strings, Brass,
Woodwinds), its right-click menu should move every track outside any folder
of that instrument family into it: an empty Strings folder taking Violin,
Cello, Viola, High Strings and more. The musician pointed to their
Orchestration Helper for the instruments' names.

## Decision

- **Move the <Family> Tracks Here** on a folder's right-click menu (the
  track header's), shown when the folder's name is a family's, dimmed when
  there's nothing to move. Asked for there, so 0170's "leave the header's
  menu as it is" doesn't stand in its way.
- **Which tracks**: ordinary tracks (not folders, returns or other kinds)
  outside every folder whose name is of the folder's family. Tracks in
  another folder stay where they are.
- **Where**: at the end of the folder, in score order (`presets::scoreOrder`),
  section names ("High Strings") after the instruments; one undo step; the
  message line names them (`presets::gather`, `Controller::gatherIntoFolder`).
- **Names, by family** (`presets::familyOf`, used by Tidy by Name too): the
  score's instruments (0163) and the Orchestration Helper's aliases
  (`Engines/tools/orchestration-helper/orchestration_data.lua`): plurals,
  abbreviations (Vln, Vla, Vc, Db, Fl, Ob, Cl, Bsn, Hn, Tpt, Tbn, Timps),
  section names (Strings, High Strings, WWs, Low Brass, Choir), the Helper's
  plucked strings as Kalibre's Keyboards & Harp. A name's words are matched
  whole, and the longest match wins: English Horn is a woodwind, not a horn;
  Bass Trombone brass; Plucked Strings the harp's family. A bare "Bass" is no
  family (as often a bass guitar), nor "Kick" or "Lead Synth"; "Basses" and
  "Double Bass" are strings. The Helper's celesta (percussion) stays with
  Kalibre's Keyboards & Harp, as in Tidy by Name.
- A folder's family is read from its name the same way, so "High Strings"
  or "Strings 2" gather strings too.

## Consequences

Tested: the names (`TestTrackPresets.cpp`: 37 names, with abbreviations,
sections, the longest match, and the ones that aren't any family); gathering
(score order, tracks in other folders left, a second time nothing, a folder
named for nothing gathers nothing); the Controller (one undo step, its
label, the message, Undo). Tried in the app: an empty Strings folder took
Violins 1, Violas, Celli, Basses and High Strings and left Bass, Flute and
Lead Synth (`docs/guide/strings-tracks-moved.png`). Tidy by Name now knows
the same names: a track called "High Strings" goes into its Strings folder,
after the instruments.
