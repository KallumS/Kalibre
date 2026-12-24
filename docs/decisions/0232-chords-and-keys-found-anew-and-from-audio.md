# 0232. Chords and keys found anew, and from audio

Status: accepted (24 December). In place of how 0015 cut the chord lane and found the key. ScaleView's names and scales are unchanged.

## Context

The musician asked how well Kalibre finds chords and scales, for it to be better, and for it to work on audio. Songs whose chords are known were made for it, as MIDI and as WAV: 72 block chords, an 80-bar band, 24 clips for their keys, and Starting
Blocks' own chords and scales. Kalibre read an arrangement badly: a tune's passing notes over broken chords made chords of their own. Audio it couldn't read at all.

## Decision

**One finder for both** (`ChordFinder`, Core). It's given how much of each note sounds in each beat, and the bass's; whether that's from MIDI or a recording makes no difference.

- **The whole song is cut at once**, a chord to each stretch, in the way that explains best what's heard. A chord's own notes are likely, others a little, its root likely in the bass. A change costs something, least on the bar.
- **A tune on top tells little; a broken chord's short notes tell more.**
- **The bass**: one that keeps to a note names the slash; a walking one, the note it starts on. C E G A over C is C6, over A it's Amin7.
- **The key** is told by the chords as well as the notes. A tune by itself is told by its home notes and the one it ends on. A scale that's plainly a mode is called so.
- Names are ScaleView's, as before, from the chord found.

**Audio is listened to** (`NoteHearing`, Core): the spectrum along the keyboard in the recording's own tuning, less what's spread evenly (drums), explained as notes with harmonics, so a note's own overtones aren't taken for a chord. It's done in the
background (`Listening`), once a file, and kept while Kalibre's open. **Detect Chords** and **Find the Scale** work on audio clips, MIDI clips or both together; moved, trimmed, looped and warped clips are read where they play.

**The same finder in the family's other tools** (the musician: any change here is to go to every repository that relies on ScaleView Pro). Midi Suggester (its 0010), Midi Variator (0016), Noterator and Miderator (0059) have it, each scored to match.
It's changed here first, scored, then copied. ScaleView, Starting Blocks and Good Idea only name chords, by ScaleView's names, which haven't changed.

## Measured

Chords whose name is exactly right, or and wrong (what's left is right but for a colour: a seventh or ninth more or less). The settings were chosen on practice songs, never on these.

| | Before | Now, MIDI | Now, audio |
|---|---|---|---|
| Block chords (72): wrong | 9 | 0 | 1 |
| Band (80 bars): exactly right | 35 | 66 | 74 of 80 |
| Band: wrong | 22 | 4 | 2 |
| Keys (24 clips): right | 20 | 23 | |
| 150 practice songs: exactly right | 56 % | 87 % | |
| Starting Blocks' progressions (168): right | | 168 | |

## Consequences

- Audio's chords are named by triads and sevenths; ninths and more are often missed there.
- Drums alone have no chord. Heavy distortion, and voices without a fixed pitch, are guesses.
- 200 bars of 8 parts are read in 0.02 s; audio takes about a second and a half for each minute, in the background.

## Alternatives

- **A trained network.** Rejected: a big download, a library, and other people's recordings behind it.
- **The old weights tuned.** Rejected: beat by beat, a passing note can't be told from a change of chord, whatever they are.
