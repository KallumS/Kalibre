# 0225. A DAWproject other programs can read

Status: accepted (24 December), tried in Cubase 15. Since 0227 this is the file **A DAWproject for Cubase…** makes; the one for other programs differs in rule 4 and isn't spelled out.

## Context

The DAWproject Kalibre wrote was right by the format's schema and opened empty in Cubase 15: nine faults
([the report](../uat/2026-12-24-cubase/README.md)). The musician chose to have all nine mended, each from a test that
fails first, and tried in Cubase again. That second look found that Cubase reads less of the format than it allows, so being right by the schema isn't enough.

## Decision

**The file is written for what other programs really read; Kalibre keeps a copy of its own beside it** (`kalibre/project.xml` in the zip, only when the two differ), so nothing's lost when Kalibre opens it again.

The nine:

1. A track holds "audio" or "notes", and both only when it does (then that's said, as Cubase leaves such a track out).
2. A plug-in goes by its VST3 class id or CLAP id, a VST3's settings as a `.vstpreset`, its automated knobs by its own numbers.
3. A clip that starts part of the way into its file is a clip inside a clip.
4. A song with more than one tempo has every time in seconds. Markers, tempo changes and time signatures always do.
5. Numbers have all their decimals: every note's strength arrives as it was.
6. A step's end is a point of its own, whatever a program makes of "hold".
7. A line in dB has a point every half dB; a bent one as many as it needs.
8. The master is a channel, not a track.
9. What can't be carried is said in the message line: Polarity, Mono, transposing, pitch bend, modulators, sidechains and the like. Reversed clips, clip gain
   and Polarity on a clip go as changed audio files, and Track Delay moves the clips.

What the second look added, "spelled out" (`Options::spelledOut`, on for the app's export):

- **A loop is a clip each time round**: Cubase reads no loops.
- **A warped clip has its whole file's warp**, and is **cut at each bend**: Cubase takes the clip inside for the whole file, and only the two ends of its warp.
  Bends that move nothing by half a millisecond aren't cut.
- **A master with anything on it is a folder, "Master", every track is in**: Cubase leaves out the real master's fader, plug-ins and automation, even written its own way. One with nothing on it stays as it is.
- **Folders' (and that Master's) plug-ins are on a group of their own**, "Master Plug-ins", which plays into the folder. Cubase takes a folder's fader and volume line from the folder,
  and plug-ins only from a group. Knob automation on those plug-ins can't go, and that's said.

Kalibre also reads such files: Cubase's folders were taken for the master; now they're folders. Its group tracks, which have no track, are said to be left out.

## Consequences

- Straight from Kalibre's file, Cubase's export takes away from Kalibre's to silence: -107 dB at worst after the first two seconds in the song with instruments, effects and sends; about -140 to -150 dB for plain,
  quieter, trimmed, reversed, early, late and looped clips and for looped notes. Warped clips are in time, but each program stretches its own way.
- In other programs, loops and bent warps are several clips, and a song with a working master has one more folder round it. It sounds right everywhere, which matters more.
- With Cubase's own Length Adjustment (Preferences > MIDI) at -2 ticks, as the musician has it, its notes end a hair sooner than Kalibre's.
- Tried in Bitwig Studio 6 the same day ([the report](../uat/2026-12-24-bitwig/README.md)): the same songs sound the same there. Four things didn't: presets called `id14` and so on in every song, which Bitwig
  keeps in one folder and never replaces, so a second song got the first's; tempo changes and time signatures in seconds (rule 4), which Bitwig reads as beats; and a gradual tempo change. Mended in [0227](0227-a-dawproject-for-cubase-and-one-for-others.md), with a file for Cubase and one for the others.
- Not tried: Studio One.
- Tested: `Tests/TestDawProject.cpp` ("dawproject for others (0225)", which reads the file as strictly as Cubase does), `Tests/App/TestTrackKinds.cpp`. The rules of the format are checked by
  `docs/uat/2026-12-24-cubase/measure/format.py`.

## Amended, 24 December (1.0.0): the versions left out are said

A DAWproject has no place for versions. Only what's playing goes: the song
version that's lit (0103) and each track's playing version. The message after
an export now names the rest ("Not carried: song version 1; track versions that
aren't playing (Drums)"). Exporting them too, as muted tracks or a second file,
was offered and not asked for.
