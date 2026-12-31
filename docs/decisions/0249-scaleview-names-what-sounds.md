# 0249. ScaleView names what's sounding, once it settles

Status: accepted (29 December), to try on the Mac.

## Context

The musician had ScaleView reviewed and chose to have its bugs fixed, the sustain pedal followed and names steadied, here and in every repository with
its code. The naming was changed in ScaleView Pro first, as its rules say, then brought here.

## Decision

- **A chord reads the same way in every key** (ScaleView Pro's 0015). A draw that nothing settles goes to the first root counting up from the key's own, not from C: E G♭ B♭ C in D♭ major was `C7b5/E`, and is `Gb7b5/E`, as the same chord is in C.
- **A short scale's third and fifth are its own** (Pro's 0016), found by letter, not by place in the list. B D G G in C major pentatonic was `G/B`, and is `G`.
- **The sustain pedal counts.** Notes let go while it's down stay ringed and named until it lifts. Each channel has its own keys and pedal, and all notes off clears its own channel.
- **The song stopping lifts the pedals** ScaleView holds. A clip cut short may never send its pedal-up, and every note after would have stayed.
- **A name waits until the notes have been still for 50 ms**, or 150 ms from their first change, so a run is still named. Rings don't wait.
- The tracking is the original's own file, `Source/Core/HeldNotes.h`, kept the same as `ScaleModel.h` is.

## Consequences

- The chord lane, chord finding and the scripts' chord names use the same reader, so the first two change there too: only for rare chords, and doubled roots in the pentatonic, blues and half-whole scales. Nothing changes in C major.
- The kept answers in `Tests/App/References/family/scaleview-says-*.txt` were the original's from before. Their "held" lines are now its new answers; the rest are as they were.
