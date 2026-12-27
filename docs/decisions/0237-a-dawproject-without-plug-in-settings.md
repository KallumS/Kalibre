# 0237. A DAWproject without its plug-ins' settings says so

## Context

The musician, testing 1.0.0 (26 December): tracks brought in from DAWprojects
had SINE Player and Kontakt without their instruments. Their files, made by
another program (Eclectic), were looked at beside a copy of the song they
were brought into, and the plug-ins tried in a program of their own:

- **Most were saved without any settings.** 2,796 of the song's 2,875 Kontakt
  tracks, and 46 of its 937 SINE tracks, have no settings in the file: no
  `<State>`. Nothing can be brought in for them.
- **Those with settings come in whole.** 889 SINE tracks held exactly what the
  file has. Two of them, given to SINE as Kalibre gives them, loaded their
  instruments; one Kontakt with settings played.
- They'd come in turned off (0188), so none of them had loaded anything yet.

Kalibre said nothing about any of it.

Asked next about other players, 91 DAWprojects from Cubase were brought in the
same way: all 3,085 plug-ins had their settings, and each came in with exactly
what the file has. Given them, Engine Player and Kontakt loaded and played.
Falcon kept its settings but was silent: the one folder it's told to look for its
libraries in isn't on that Mac, and it opened none of them (its own cause not
proven; its licence check then stopped the trying). UVI Workstation and
Opus weren't installed.

## Decision

The message after opening or importing a DAWproject **says how many plug-ins have
no settings in the file, and which**, those there are most of first: "2796
plug-ins have no settings in the file and open empty: Kontakt 8." (as many as
three names). Ones whose settings are there but can't be read are still said
as not carried.

## Consequences

- To get the missing instruments, the other program has to write them: the
  song exported from it again with its instruments loaded, if that's why
  they were left out (not known).
- Tested (`TestTrackKinds.cpp`): two samplers without settings and a synth
  with them, opened as a song and brought in as tracks.
