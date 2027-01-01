# 0251. A JSFX's keys arrive as REAPER gives them

Status: accepted (31 December), to try on the Mac.

## Context

The family's scripts are written for REAPER, and ask for keys as REAPER sends them. In Kalibre most of the Drawers' own keys did nothing: Tab, the arrows, ⌘Z, ⌘=. Found while building Audio Visualizer (0250), then made to fail in tests. There were four faults, two in ysfx (which plays the scripts) and two in Kalibre's own view of a script's drawing (`JsfxView`):

- **ysfx told ⌘, ⇧, ⌥ and ⌃ only with a mouse button down.** A script reads them from `mouse_cap`, so ⇧Tab was Tab and ⌘Z was Z.
- **ysfx packed the named keys' letters backwards.** `gfx_getchar()` never equalled `'left'`, `'rght'`, `'up'` or `'del'`. It also gave Ctrl with a letter as if Alt were held too (257 to 282, not 1 to 26), and ⌘ with a letter as the letter alone.
- **Tab, Return, Escape, Backspace and Delete never reached a script.** Kalibre's windows give them no character, and the view sent only characters. The same went for a letter with Ctrl on Windows.
- **The second ⌘Z running was lost.** The Mac doesn't say a key was let go while ⌘ is held, so the next press was taken for the first still down.

## Decision

- **REAPER's own rules, from its own code**: WDL's `eel_lice.h`, which ysfx carries. ⌘ (Ctrl on Windows and Linux) with a letter is 1 to 26, with ⌥ too 257 to 282, ⌥ alone 321 to 346. The Mac's ⌃ with a letter is 1 to 26 as well.
- **Modifiers with no button down go only to a script that has called `gfx_getchar`, while its window has the keys.** That's REAPER's rule too, so a script that never asks sees no change.
- **ysfx is corrected in `cmake/App.cmake`**, as its other corrections are, in two more places. The build stops if ysfx no longer has what's corrected, so an update can't lose them quietly. `Licences.txt` says so.
- **A frame has one set of modifiers.** `mouse_cap` is read once a frame, so keys pressed with different modifiers go in frames of their own. A quick ⌘Z keeps its ⌘ even if both keys are up before the frame is drawn.
- **A ⌘ key the script in use has for itself is the script's alone** (the musician's choice, 1 January: "Drawer only"). Kalibre had them all too, so ⌘Z in a Drawer undid its stroke and the song's last change, and ⌘D let go of its selection and duplicated the chosen clip. Each device's are listed in `commandKeysOf` (`JsfxDevice.cpp`): the four Drawers', Audio Gen's, Legato Creator's and AutoCC's, and Audio Visualizer's for when it's merged. A test reads the Drawers' and Audio Gen's from the scripts, so an updated script can't come apart from the list. Every other ⌘ key, and any with ⌥ or the Mac's ⌃, is Kalibre's as before.

## Consequences

- With a Drawer in use, ⌘Z is the Drawer's even when it has nothing left to undo. A click anywhere outside its drawing makes ⌘Z the song's again. A click on the arrangement or a track's header used to leave the keys with the device, which didn't matter while Kalibre had every ⌘ key too; now it takes them (`View::setClickOutsideTakesKeys`, only for these devices).
- Space and Esc still go to both, as they did: Space in a Drawer also plays or stops the song.
- The keys test's kept answers were ysfx's own view's, faults and all (F3, Ctrl+A and the left arrow). It now checks REAPER's numbers instead, and the three kept files are gone.
- Audio Visualizer takes the arrows in either order, so it works before and after this.
- Holding a key down still counts once in a script, where REAPER repeats it. `gfx_getchar('left')`, which asks whether a key is held, still answers 0 for named keys; none of the family's scripts ask.
