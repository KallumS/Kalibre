# UAT, 24 December 2026: chord and key detection against Cubase, Studio Pro and Bitwig

Asked: how well does Kalibre find chords and scales beside Bitwig, Studio Pro and Cubase, from MIDI and from audio, and with Starting Blocks' MIDI too.

**The programs**: Kalibre's own code of 24 December (0232), Cubase Pro 15, Fender Studio Pro 8.2.2, Bitwig Studio 6. One song (a DAWproject from the same clips) was opened in each. Cubase was asked with bass notes, tensions and arpeggios on.

## In short

- **Kalibre finds the most**: ahead from audio, in arrangements and for keys, and level with the others on plain held chords.
- **On rare chords (Starting Blocks') the three are level**: Cubase 67 of 78, Kalibre 64, Studio Pro 62.
- **Bitwig has no chord or key detection**: it finds tempo alone, and its key is set by hand.
- **One fault found in Kalibre, mended**: it couldn't read many of the chord names it writes itself, below.

**How far to trust Kalibre's lead**: its finding was improved this same day. Its settings were chosen on 150 practice songs of their own (87 % exactly right), never on these clips, but both were made by the same hand (Claude's), and there are few clips. Real songs are the better judge.

## Chords

Each chord marked by its root and notes, however the name is written. **Right**: root and notes. **Same notes**: another root (C6 for Am7). **Near**: the root and its major or minor, with a note more or less. Then wrong, or nothing found.

| | Kalibre | Cubase | Studio Pro |
| --- | --- | --- | --- |
| **MIDI, held chords** (72) | 62 right, 9 same, 1 near | 55 right, 11 same, 1 near, 5 wrong | 58 right, 14 same |
| **MIDI, an arrangement** (80) | **66 right**, 10 near, 4 wrong | 32 right, 22 near, 26 wrong | 14 right, 9 near, 57 wrong |
| **MIDI, Starting Blocks' chords** (78) | 64 right, 4 same, 6 near, 4 wrong | **67 right**, 1 same, 10 wrong | 62 right, 14 same, 1 wrong, 1 none |
| **MIDI, Starting Blocks in key** (168) | 168 right | 168 right | 168 right |
| **Audio, held chords** (72) | **62 right**, 9 same, 1 wrong | 24 right, 4 same, 28 near, 16 wrong | 28 right, 7 same, 26 near, 11 wrong |
| **Audio, an arrangement** (80) | **74 right**, 4 near, 2 wrong | 55 right, 17 near, 8 wrong | 56 right, 18 near, 6 wrong |

- **Why arrangements split them**: Studio Pro names whatever sounds at each moment, so a bass line and passing notes make a new chord each time; it does much better from audio. Cubase does some of the same. Kalibre looks for the chord that explains a whole stretch.
- **From audio** the others keep to plain chords and lose the sevenths and ninths.

## Keys

24 clips, one in each major and minor key. "Right" is the key itself; "relative" the right notes with the wrong home (F major for D minor).

| | Kalibre | Cubase | Studio Pro |
| --- | --- | --- | --- |
| **From MIDI** | **23 right** | 8 right, 6 relative, 10 other | 9 right, 15 relative |
| **From audio** | **23 right** | 11 right, 6 relative, 7 other | none: it only reads a key stored in the file |

- Cubase writes a scale for each stretch, several to a clip, so the first is marked. Its audio clips were 8 % shorter, as it opened the song at 44.1 kHz; that's too little to change a key.
- **Starting Blocks' scales**: the first eight (major, minor, harmonic minor, Dorian, Phrygian, Lydian, Mixolydian, major pentatonic) were asked of all three. Kalibre has the right home note in 8, Cubase 2, Studio Pro 2. Of all fourteen, Kalibre has 12; the whole tone and one diminished scale, which have no one home, it doesn't. It names each as major or minor, not by its mode.

## Where Starting Blocks and the programs disagree

Starting Blocks isn't always right, so these are for the ear. Kalibre shares its note names with ScaleView, so its agreeing with Starting Blocks proves little.

**Cubase and Studio Pro both back Starting Blocks against Kalibre** (most likely Kalibre's to improve):

| Chord | Notes from the root | Kalibre says |
| --- | --- | --- |
| 20 D#dimMaj7 | 0 3 6 11 | Daddb9/D# |
| 30 C#maj13 | 0 2 4 5 7 9 11 | C#6/9add11: the major seventh missed |
| 31 G#m13 | 0 2 3 5 7 9 10 | C#6/9add11, the chord before it, carried on |
| 48 Gsus2 | 0 2 7 | Dsus4/G: the same three notes |
| 57 A#add13 | 0 4 7 9 | A#: the sixth missed |
| 76 B It+6 | 0 4 10 | B7: the same, its fifth taken as meant |

**Cubase and Studio Pro both disagree with Starting Blocks** (its name is the doubtful one):

| Starting Blocks | Notes from the root | Cubase | Studio Pro | Kalibre |
| --- | --- | --- | --- | --- |
| 6 C#5 | 0 7 | G# major | nothing | C#5 |
| 49 Dsus4 | 0 5 7 | Gsus2 | Gsus2 | Dsus4 |
| 52 Bmaj7sus4 | 0 5 7 11 | F#7 | F#7, the B added | Bmaj7sus4 |
| 60 G Q4/3 (stacked fourths) | 0 5 10 | on C | Csus4 | G7sus4 |
| 71 C Vienna | 0 1 6 | on A# | on F# | C#maj7sus4/C |

The two agree with each other on two of these: **chord 49, Dsus4, which both call Gsus2**, and 52's home, F#. The rest are shapes with no settled name.

## What was mended

- **Kalibre couldn't read 2,865 of the 4,422 different chord names it can write**, plain ones among them: CminAdd9, Fmin6/9, AminMaj7, A9(11). Changing such a chord, playing it or fitting notes to it did nothing. Every one is read now, and so are other programs' ways of writing them (0233).
- **C11 is read without its third**, as Kalibre writes it and as it's usually played; Cmaj13 without its eleventh; C(#11) as a plain chord with a sharp eleventh, no seventh added.

The clips, each program's answers and the programs that mark them are in `../Chord tests` (`tools/run_all.py show`).
