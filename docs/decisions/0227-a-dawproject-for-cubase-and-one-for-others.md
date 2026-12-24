# 0227. A DAWproject for Cubase, and one for other programs

Status: accepted (24 December), tried in Bitwig Studio 6 and Cubase 15.

## Context

The DAWproject 0225 made for Cubase had four faults in Bitwig ([the report](../uat/2026-12-24-bitwig/README.md)): a second song could open with the first one's plug-in settings, and tempo changes,
gradual tempo changes and time signature changes landed in the wrong place. Cubase needs times in seconds once the tempo changes, and Bitwig reads tempo and time signature changes as beats whatever the file says, so one file can't serve both.
The musician chose: mend all four, with a choice in Export, tried in both.

## Decision

**File > Export… has two buttons**: **A DAWproject…**, for Bitwig, Studio One and others, and **A DAWproject for Cubase…** (`dawproject::Program`). The second is 0225's file, spelled out and in seconds. The first is
the plainer one: loops stay loops, the master stays the master, a warp keeps its bends.

In the one for other programs:

- **Tempo, time signature changes and markers are in beats.** A tempo step is two points at one moment, and every point is a slope, as Bitwig goes straight from each to the next.
- **A clip's place in its file, once the tempo changes, is on a clip inside it, in seconds.** Bitwig takes the outer clip's for seconds and makes beats of them at the song's first tempo, so anything after a tempo change began in the wrong place.
- **Plain audio has a warp marker at each tempo change**, so it keeps its own speed through one.

In both:

- **Every plug-in's settings have a name of their own**, made from the song, the device and the settings themselves (shaped as a UUID, the same each time the same song is exported). Bitwig keeps every song's in one folder and never replaces one.
- Kalibre's own copy keeps the loop of plain audio that doesn't start at its file's beginning; it was lost before (found on the way).

## Consequences

- Song 9 ("Four mends": song 8 with time signature changes, markers, a loop 80 ms late and notes 35 ms late through a tempo step and a slide), taken from Kalibre's own mix. In Bitwig: all 35 hits through the tempo changes within one
  or two samples. In Cubase: all 35 on the very sample, and plain clips, loops and notes to -140 dB or better at worst. Time signatures and markers are at their places in both.
- Two songs opened one after the other in Bitwig have each their own plug-in settings.
- **One thing can't be mended from here**: Bitwig takes a fade's length at the song's first tempo, whatever the file says. After a tempo change a fade there is longer or shorter than it should be (0.4 s comes in as 0.26 s at 150 bpm in a song that starts at 100).
- A program we haven't tried (Studio One) gets the format as Bitwig reads it, as Bitwig's makers wrote the format.
- Tested: `Tests/TestDawProject.cpp`, "(0227)", which reads the file as Bitwig was seen to; `Tests/App/TestTrackKinds.cpp`; `Tests/App/TestWindow.cpp` (the button).
