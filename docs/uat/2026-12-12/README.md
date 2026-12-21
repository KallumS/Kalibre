# UAT, 12 December 2026: a simple song with every plug-in apart (stage 1)

Asked: run a UAT of a simple song in a build of the completed stage 1
(plug-ins apart, decision 0192, layers 1 to 7). Kalibre was a Release build
of the working branch (commit 09909eb, with the audit's fixes). It ran on
the musician's Mac with its own scratch folders (`KALIBRE_FOLDERS`, so the
musician's settings, songs and plug-in list weren't touched; a copy of the
plug-in list was read into it) and `KALIBRE_PLUGINS_APART=all`. The song
was built by an AI agent through MCP, as the musician would ask one to.
The pictures were taken as it went, and the exports were measured.

The song: A minor, 100 BPM, 8 bars looped, Am F C G twice.
[The mix as exported, every plug-in apart](uat-song-apart.mp3): −14.1 LUFS,
peaks −0.2 dBFS.

| Track | What's on it | Where it played |
| --- | --- | --- |
| **Drums** | XO (XLN, VST3): kick, snare, eighth-note hats | its own helper |
| **Bass** | Kalibre Synth: the roots in eighths | in Kalibre (Kalibre's own devices stay in) |
| **Piano** | Pianoteq 9 (VST3): the chords, pushed | its own helper |
| **Lead** | Serum 2 (VST3): the tune, a note each half bar | its own helper |
| **Pad** | Apple's DLSMusicDevice (AU), then AUDelay and AUReverb2 (AU) | three helpers, one each |

## What was seen

- **Each plug-in in a helper of its own.** Six helpers ran beside Kalibre
  (XO, Pianoteq, Serum, the DLS synth, AUDelay, AUReverb2), and each track
  made sound. Exported, every track had what it should (XO −21 dB RMS,
  Pianoteq −22.5, Serum −25.3, the pad through its delay and reverb −47).
- **The same sound as in Kalibre.** The same song with every plug-in in
  Kalibre (as before stage 1), exported the same way, cancelled against
  apart to within 2 steps of 24 bits (the export's dither) for Drums (XO),
  Bass and Pad (the DLS synth through two AU effects). Serum's tune
  didn't cancel: Serum starts its oscillators at a random point each time
  it plays. Its loudness and peak were the same to 0.1 dB.
- **Pianoteq brought down Kalibre when it was in Kalibre, but not apart.**
  With plug-ins in Kalibre, Pianoteq 9.2.1 stopped Kalibre twice out of
  twice, as the next track was added. It wrote "fatal error … Internal
  Error [ui_manager_windows_ptq.cc:302]", then aborted. Kalibre's crash
  report names Pianoteq in every line of the stack. Apart, the same song
  with the same Pianoteq played, exported and was taken apart again twice
  with nothing wrong (that error was never written). So the comparison
  above is without the piano: in Kalibre it was the DLS synth.
- **Its picture from its helper.** Kalibre's camera button took XO's
  picture through its helper ([03](03-xo-picture-from-its-helper.png)).
- **CPU.** Kalibre's own process, playing: 47% apart (its helpers had
  2-24% each), 192% with the plug-ins in it. Stopped: 27% apart, 122% in
  it. Kalibre's CPU meter read 28% playing apart. Measured with `top`, one
  run each, so a rough guide; not yet looked into.

## Pictures

| | |
| --- | --- |
| [01](01-the-song-playing-apart.png) | The song playing, every plug-in apart; the Pad track's AUDelay and AUReverb2 in the rack |
| [02](02-xo-apart-its-device.png) | XO on the Drums track, apart (its window is the helper's, kept over this place, so a picture of Kalibre's window alone shows the place empty) |
| [03](03-xo-picture-from-its-helper.png) | XO's picture, taken by Kalibre's camera button through its helper |

## Found, and what's next

- Pianoteq 9.2.1 aborts in Kalibre's process as a track is added after it
  (its window code). Apart it's safe. Whether Kalibre does something to
  Pianoteq's window that Pianoteq doesn't expect (made and let go of
  quickly, or while Kalibre's window is on another Space) is worth a
  look on the musician's Mac: to try by hand.
- Kalibre Drums starts with an empty kit, so a track given it plays
  nothing until a kit is chosen. That's as it's meant to be (0105), but an
  agent making a song can't tell; XO was used instead.
- Not done here: Melodyne (ARA) apart, Kontakt's .nki drop and SINE by
  hand. These stay in the session's "To try on the Mac" list.
