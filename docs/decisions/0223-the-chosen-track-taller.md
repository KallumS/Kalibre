# 0223. The chosen track, taller

Status: accepted (23 December), to try on the Mac.

## Context

The musician asked for an option in the View menu for the chosen track to be double the standard height; choosing another makes that one taller and puts the first back. Off by default.

## Decision

**View > Taller Chosen Track**, off until turned on, and kept. The chosen track is drawn 128 points high (a folder 80), twice what a new one is, or its own height if that's more. It's only how it's drawn: the song's
own heights aren't changed, and there's nothing to undo.

- It grows, and the one before shrinks, together (0207's timing).
- **It stays under the pointer**: the rows above it shrinking would move it, so the arrangement scrolls by as much. One that would run off the bottom comes up until it's seen whole.
- Nothing moves while the mouse is held down, so a click or a drag lands where it was aimed; it grows on letting go.
