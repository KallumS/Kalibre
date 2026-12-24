# 0224. Predictive MIDI

Status: accepted (23 December), to try on the Mac.

## Context

The musician asked for the rest of a sequence to be suggested, as darker notes, while notes are put into the piano roll, from Good Idea's engine: Tab keeps it, Option-Tab makes another. Off by default, in the Track menu.

## Decision

**Track > Predictive MIDI**, off until turned on, and kept. Once a note's been put into a clip (drawn, stepped in, by a tool), how it might go on is shown after the last one, darker, to the clip's end or four bars on.

- **Tab** puts it in the clip, its notes chosen, in one undo step. Another is suggested if there's room.
- **⌥ Option-Tab** has another idea. **On Windows Alt+Tab belongs to Windows** and never reaches a program, so **Shift+Tab** does it too, everywhere.
- **Esc** lets it go until the next note. The mouse passes through it: the piano roll's rules (0009) aren't touched.
- It isn't in the song: not heard, saved or exported until Tab. A clip opened to look at suggests nothing.
- With nothing suggested, Tab goes to the next control, as before.

**What's suggested** (`Source/Core/Predict.cpp`). Good Idea's motif gives the tune (0062); what's there gives the rest: its rhythm and lengths, repeated by the beat, bar or two or four bars it fills; its chords, kept as chords and moved along
the scale; its register, loudness and articulation. One in three ideas has Good Idea's own rhythm. In the song's key, or, when fewer than four in five of the notes are in it, the key they're in. A tune ends on the root.
On a drum track, the first idea is the beat gone on with, others have more of the kit in, or are one of Good Idea's grooves.

The same notes and the same idea's number always give the same answer; it takes about 3 ms.
