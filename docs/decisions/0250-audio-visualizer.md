# 0250. Audio Visualizer

Status: accepted (31 December), to try on the Mac.

## Context

The musician asked for a Kalibre device with twenty-five visualizers drawn by code that move with the track's music, then the same for REAPER and Live.

## Decision

- **It is a JSFX of its own**, KallumS/Audio-Visualizer, run as the family's others are (0066). REAPER runs the same file and the Live kit translates it. A native device would have meant three sets of twenty-five pictures.
- **Its own controls**, so REAPER's sliders start folded away (0154). Themes are Kalibre's (0210).
- **It rests in silence** (0202): the sound passes through, so there is nothing to miss.
- **It slows down rather than hold the window up**: sixty frames a second, or thirty when a frame takes over 9 ms.

## Consequences

- It draws on the processor, on the message thread, like every script. At 1040 by 640 on a sharp screen a frame takes 5 to 20 ms in a release build, on an M1 busy with other work. A very large window costs more.
- ysfx tells a script a modifier is down only while a mouse button is, so ⇧Tab and ⌘+ don't reach it. That is so for every script in Kalibre. Its menus do the same.
- Its list of controls is kept in `Tests/App/References/generic/`, as every device's is.
