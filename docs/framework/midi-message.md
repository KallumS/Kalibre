# A MIDI message (`kf::midi::Message`)

**In one sentence:** one MIDI message (a note, a controller, a clock, a
SysEx, a tempo in a file) and its time, by Kalibre's own code instead of
JUCE's.

**Status:** Kalibre's own, no JUCE (stage 6, decision 0199, layer 7, piece
5a); proved the same as JUCE's `MidiMessage`, byte for byte and answer for
answer. Used for note names and pitches, MIDI files, Kalibre's own VST3 and
CLAP hosting, the built-in instruments, the drum devices and Morph; the
MIDI inputs and the parts still on JUCE's `MidiBuffer` move with them
(pieces 5b and 5c).
**Code:** `Source/Framework/MidiMessage.*` · **Tests:**
`Tests/Framework/TestMidiMessage.cpp` ("midi message (0199, layer 7)");
`Tests/App/TestOwnSoundTypes.cpp` ("stage 6 (0199, layer 7): Kalibre's own
MIDI message…") · **Decision:** 0199

## What it does

Every note Kalibre plays, every controller a surface sends, every clock it
sends to another machine, is a few bytes: `90 3C 64` is a note on, middle
C, velocity 100. This part makes those bytes and answers questions about
them: is it a note on? which channel? which note's name? It's JUCE's
`MidiMessage` with the same names, so code moved onto it reads the same.

It makes the same bytes as JUCE's from every maker (a channel kept to 1 to
16, a velocity to 0 to 127, a velocity given as 0 to 1 rounded as JUCE
rounds it), answers every question the same, reads a message from a
stream as JUCE does (running status, a SysEx with or without its length,
a meta event in a file), and gives the same words: its description
("Note on C3 Velocity 100 Channel 1"), note names, General MIDI
instrument and controller names.

A message of 8 bytes or fewer is kept inside it, as JUCE's; only a longer
one (a SysEx, a meta event) takes memory of its own.

## How to use it

```cpp
#include "MidiMessage.h"

auto on = kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100);   // 90 3C 64
on.isNoteOn();                       // true
on.getNoteNumber();                  // 60
kf::midi::Message::getMidiNoteName (60, true, true, 3);   // "C3"
kf::midi::Message read (bytes, size, time);                // from bytes (a buffer's)
buffer.addEvent (on.getRawData(), on.getRawDataSize(), sample);
```

A message made from too few bytes keeps what there is; a question about a
byte past its end reads 0.

## Threads

Any thread. Making a message of 8 bytes or fewer, and every question,
neither allocates nor locks, so the audio thread may use them; a longer
one allocates (as JUCE's).

## Each system

The same on all three.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A note or controller is wrong after moving code onto it | A maker given a different type (a velocity as a float or as a byte gives different rounding, as in JUCE) | Pass the same type JUCE's call was given; the comparison test lists every maker |
| A short message's third byte reads 0 where JUCE gave something | JUCE reads past a short message's end (a byte it leaves unset); Kalibre's keeps those bytes at 0 | Nothing: the answer past the end is undefined in JUCE |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/sound-types/`, `Tests/App/References/text/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Every maker's bytes, every question's answer, its words | `stage 6 (0199, layer 7): Kalibre's own MIDI message makes the same bytes…` (17,177 lines: every status byte, random bytes, every maker) | passes | passes, 0 differ |
| Channels, velocities, meta events, SysEx, reading a stream | `midi message (0199, layer 7): …` (4 core tests) | passes | passes |

The comparison first found JUCE's `MidiMachineControlGoto` fields read as
0 when the message isn't one (Kalibre's left them unset): fixed.

Since piece 8 of layer 7 (20 December), the test is one piece of code
run on either side's message, JUCE's only while JUCE is here; JUCE's
answers are kept a line each as fingerprints, a file per system
(`Tests/App/References/sound-types/midi-messages-mac.txt`: a note's pitch
rests on the system's `pow`).

## Measures

None yet: it's as small and quick as JUCE's (inside, no allocation).

## History

- 16 December 2026: written and proved against JUCE's; the code above
  moved onto it (0199, layer 7, piece 5a).
- 20 December 2026 (0199 layer 7, piece 8): JUCE's answers kept, a file per system.
- 21 December 2026 (0201): written again for Kalibre, from the MIDI 1.0
  standard and what each call gives, not after JUCE's code; the same
  bytes, answers and words (its tests and the engine's, drums', MIDI file,
  piano roll and surfaces' pass unchanged).
