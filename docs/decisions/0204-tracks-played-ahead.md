# 0204. Tracks nobody's touching are played ahead of the block

Status: accepted (22 December). Follows [0202](0202-silent-plug-ins-rest.md) and
[0203](0203-the-engines-own-work.md), which cut the work there is; this
spreads what's left.

## Context

At 64 samples a block is over in 1.33 ms, and every plug-in of every track had
to be played in it. A mix of 36 tracks (113 of the musician's own plug-ins:
SINE Player, Kontakt, FabFilter, Baby Audio, Minimal Audio) took 66% of that
on average, and some blocks took longer than they last: clicks. The same song
at 512 samples took 40% and dropped nothing. But only what someone's playing
or turning has to answer in a millisecond; the rest of a song is known
beforehand.

## Decision

A track nobody's touching has its source and its plug-ins played a little
ahead, in pieces of 512 samples, by threads with time to spare, into a ring
2,048 samples long (43 ms at 48 kHz). The block takes its samples from there.
Faders, pans, sends, folders, returns and the master are always played in the
block, so those answer at once.

**Played in the block, as ever:** a track with something coming in (chosen to
play, armed, monitored); one whose plug-in has its window open, in the rack
or its own; one whose modulator follows a sound; one whose notes go to another
track; plug-ins apart (0192), ARA's, one recording its MIDI, a Hardware
Insert, a sidechained plug-in and what comes after it; folders', returns' and
the master's plug-ins. And everything, when: the block is over 256 samples
(there's time enough), Use Every Core is off, or it's an export.

**Never worse than before.** When a ring is empty the block plays the track
itself, exactly as it would have, and the threads get ahead of it again from
there: a block more, then two, four, a whole piece. When the song goes
elsewhere (a jump, a loop moved), what was made is dropped over 128 samples
and the block plays on from the new place. Stopping lets the ring play out.
A track that changes sides, or whose plug-ins change, has its ring played out
first, so the change isn't heard; its delay lines go with it.

**The threads.** As many as help with the block, real-time ones, but told they
have a piece's length to do each piece in: macOS runs whoever's due first, so
the block's own always go before them. They play whichever track is least
ahead.

**Out of the block's way** (the same day, later). Flat out, with no time
between blocks, these threads made a song of 128 tracks slower (16 to 17% where
it was 11%, its slowest blocks three times as long): the block waited for a
track they had just begun, and for the lock on their list. Now a track with
nothing in hand is begun only between blocks; the list has no lock for them;
and a block that comes to a track they're at plays the others first. With no
time between blocks nothing goes ahead, and it costs what it did without them
(11 to 12% either way).

**The same to the bit.** Within a piece, a track's source still goes a block at
a time (notes, clips, curves' cuts), as a note that falls exactly on a sample
goes to it or the one before by the rounding of the block's own start. A
track with modulators is played ahead a block at a time, as they step once a
block. Only a plug-in that itself sounds different at 512 samples than at 64
can differ, and then it sounds as it does at 512 (Kalibre Synth, whose filter
envelope runs on to the buffer's end after a note, is one: by 0.003 at most).

**What it costs.** What's changed on a track nobody's touching (a note moved, a
lane drawn, a plug-in turned by an agent or a controller without its window
open) is heard up to 43 ms later. The CPU reading counts these threads too.

## Numbers

The musician's Mac (M1, 4 threads), 64 samples, at a sound card's pace, playing:

| | Loading as needed | The block's load | Its slowest 1 in 100 | Late blocks | Played ahead |
| --- | --- | --- | --- | --- | --- |
| Mix of 36 tracks, before | on | 66% | 1.29 ms | 12 | |
| after | on | 13% | 0.30 ms | 0 | 33% |
| before | off | 66% | 1.29 ms | 10 | |
| after | off | 13% | 0.37 ms | 0 | 34% |
| Template, 282 tracks, 40 with notes, before | on | 31% | 0.64 ms | 0 | |
| after | on | 18% | 0.43 ms | 0 | 4% |
| before | off | 35% | 1.03 ms | 0 | |
| after | off | 10% | 0.22 ms | 0 | 7% |

(The mix: of 3,750 blocks. Its instruments all have notes, so loading as needed
changes nothing there.) Bigger pieces are cheaper too: the mix's 66% became
46% all told. Stopped, everything is played in the block as before, and costs
the same (13.4 to 13.6% against 13.7%, the template with everything loaded,
blocks back to back), once each track's buffers were kept close together: a
buffer 512 samples long for every part cost a third more, in memory alone.

`KALIBRE_AHEAD=off` in the environment plays everything in the block.

## Considered

- **Ahead for the whole song, faders too**: a fader would answer 43 ms late.
- **Bigger pieces or a longer ring**: 512 takes most of what there is to gain;
  longer, and changes are heard later.
- **Ahead while stopped too**: nothing's known then of when Play comes, and
  resting (0202) already leaves most of a stopped song's plug-ins out.

## How it's proved

`Tests/App/TestAhead.cpp`: a song of noise clips, notes, lanes on faders, pans,
sends and knobs, a modulator, plug-ins of different lateness and tempo changes,
played live with this on and off, blocks coming unevenly: the same to the last
bit, at 64 and 128 samples; through a loop, and one shorter than a piece;
through faders, pans and sends moved; a track chosen and let go of; a plug-in
put in and taken out. After a jump, and a stop and start, it's exact again
within a twentieth of a second. An export is the same to the bit and plays
nothing ahead.
