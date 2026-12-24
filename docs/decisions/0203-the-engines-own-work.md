# 0203. The engine's own work, for hundreds of tracks

Status: accepted (22 December). Goes with [0202](0202-silent-plug-ins-rest.md),
which rests the plug-ins.

## Context

With every plug-in in the musician's template resting (0202), 282 tracks at
64 samples still took a fifth to a third of the time there is, stopped, with
nothing sounding. Timed part by part, it was Kalibre's own: 283 faders (580
microseconds of the cores' time a block), 283 track sources (230 stopped, 510
playing), and adding 283 silent tracks into the master.

## Decision

Six changes, none of which may alter a sample:

1. **Silence isn't added up.** After a part plays, the graph notes which of its
   channels are only silence. Those are left out of every sum they'd go into,
   and a delay line holding and given nothing but silence isn't run.
2. **A track stays on one core.** A part that makes the next one ready is
   followed by it on the same thread; only where paths split does a part go
   through the queue all the threads share. A helper hands its track to the
   audio thread when that has nothing to do: that thread waits awake (it must
   never be late), so a helper working alone kept two cores busy, which 0142
   had ended.
3. **What's done is told once a track**, not once a part: the count is one
   number all threads write to.
4. **A fader standing still** takes one gain for the block, several samples at
   a time. Its gain, its pan's two and the meter's share are worked out again
   only when what they come from changes. A volume lane asks for a gain only
   where its level changes.
5. **A track's source** asks where the song is, in ticks, only when it has a
   lane, and copies what comes in only when it's recorded or kept.
6. **What's used every block sits together in memory**, the big lists (half a
   megabyte a track, for recorded MIDI) after it.

## Numbers

The musician's Mac (M1, 4 threads), their template with loading as needed on
and 40 tracks given notes, 64 samples, `KALIBRE_BENCH_PACE=off` (blocks back
to back), share of real time. Before 1, 3 and 6, with 2, 4 and 5: 11.0%
stopped, 14.1% playing. After all six: 9.5% and 12.8%.

At a sound card's pace the same went from 24 to 27% stopped and 36% playing
(before all six) to about 18% and 30%. The Mac runs its cores slower the less
there is to do, which is why a light song seems to cost more at a card's
pace than back to back: the back-to-back number is the one to compare.

## How it's proved

- "fader (0203)": 6,000 blocks of sound, silence, moves and rests beside the
  sample-by-sample fader kept in the test: the same to the bit, meters too.
- "own graph (0203): silent parts…": bursts through delays, any block size
  and changes to the graph, against the sum worked out by hand.
- "own graph (0203): a track's parts…": counts what goes through the queue.
- The cancellation tests and the kept answers of JUCE's graph, unchanged.
