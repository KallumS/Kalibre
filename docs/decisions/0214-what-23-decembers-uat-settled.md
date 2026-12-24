# 0214. What 23 December's UAT settled

Status: accepted (23 December), to try on the Mac.

## Context

The full UAT of Build 946 ([the report](../uat/2026-12-23/README.md)) found thirteen things and a handful of small
ones; the musician said to fix them all. Most had one right answer. These needed a choice.

## Decision

- **A knob turned on one of Kalibre's own or the family's devices is a step in Undo**, one for each hold of the
  knob, or each run of wheel notches less than 0.4 s apart. It's kept as the device's settings, as everything in Undo is, and
  going back gives them to the same device, still playing, its window left open. Other makers' plug-ins aren't in it: they
  have their own Undo, and writing out a big one's settings at each turn could take seconds. A knob whose
  moves are being written as automation isn't either: the lane's step is.
- **Touch returns to the lane at once** when it's let go, with a point where the hand left it and one just after at what
  the lane says there.
- **Every track as its own file plays only what's heard in that file**: a track silenced because another is soloed isn't
  played at all, but for a send before its fader, which is still heard. Every file is the same as it was.
- **"The Mix at -14 LUFS" is a file of its own**, beside the plain mix. When the peaks would pass -1 dBTP first, it stays under
  them, and says how loud it came to, rather than limiting the musician's mix.
- **Sends in the mixer** go beside the pan if there's one, else in rows of three or four; the fader always keeps its room, and what
  doesn't fit is "+2" and in the taller mixer.
- **Sideways is always moving about**, never turning a knob, wherever there's something to scroll sideways.
- **A new song and an opened one start at the start**: its first track, its first bar, the playhead and every loudness reading.
- **Send To acts on every chosen track**, as the rest of that menu does.
- **What Kalibre does by itself isn't a step in Undo**: unfreezing a track because it was chosen changes the steps there are.
- **The Mac's Open panel isn't told which kinds of file**: Kalibre's own rule, asked of each file, is the only one.
- **Buttons in a narrow browser are as wide as their words want**, and words are squeezed to three quarters before they're cut.
- **A clip that's Reversed is backwards in the sample editor**, with the sound under the pointer still the one that's chosen.
- **A short Clip Launcher gives its room to its rows**; its sentence of help is its tip there.

What rests among the family's devices is in [0202](0202-silent-plug-ins-rest.md).

## What it costs

Undo keeps a device's settings for each turn of a knob, as it did for each preset; a song's file isn't any bigger. A
DAWproject has no place for typed chords, so they're still left out, and the message says so.
