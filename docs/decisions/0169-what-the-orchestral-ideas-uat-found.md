# 0169. What the orchestral DAW ideas' UAT found

## Context

9 December: a mock song, *Harmony Lane*, made in the real app with the
ideas from the orchestral DAW (0157-0168): `docs/uat/2026-12-09`.

## Decision

Each fixed with a test that failed first:

- **Editing choices read back.** `Controller`'s constructor read
  Editing.json through `JSON::parse (…).getDynamicObject()`, a pointer
  into a temporary gone before its values were read: note colours, chord
  tones, CC1 as dynamics, clean MusicXML, loading and freezing as needed,
  and the older transient sensitivity (0130) and activity log (0135) came
  back as their defaults. The parsed file is kept while it's read.
- **The export queue keeps warnings**: an export that warned (a mix that
  clips) is named in the queue's last message, which is a warning then.
- **The queue's notation is every track with notes**, not the tracks
  chosen at the time (`exportMusicXml (file, everyTrack)`).
- **Stems That Add Up leave out silence**: a track whose file is under
  −120 dBFS (nothing to play; a return heard through what sends to it, an
  idle reverb leaving 1e-16) isn't written.
- **Duplicate Several Times numbers the original**: Horn becomes Horn 1
  beside Horn 2; a name already numbered stays.
- **A library's name is first the instrument's** (Remember This Library's
  Settings…), the track's when it has none.
- **A track waiting unloaded says "Unloaded until chosen"** under its name
  (`Controller::trackFootnote`).
- **Revoicing leaves single notes alone** (0158): a chord is two pitches
  at least, so a melody under the range isn't moved.
- Taking an export out of the queue says so, with Undo.

## Consequences

Left as they are, for the musician to say: the queue's buttons move as its
list widens; the piano roll doesn't scroll to notes moved or added out of
view; a chromatic note spelt from the song's scale (A7's C♯ as D♭ in D
minor); the header's menu lacks the new track items. The musician's
answers: 0170 (the buttons stay put, the piano roll follows, the header's
menu stays as it is).
