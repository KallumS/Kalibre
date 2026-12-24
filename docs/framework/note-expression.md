# Expression, note by note (`kf::midi::PerNote`)

**In one sentence:** one note of a chord can bend, swell or brighten by itself
in any CLAP or VST3 that can do it, not only in those that know MPE.

**Status:** Kalibre's own (0208). JUCE had nothing like it.
**Code:** `Source/Framework/MidiPerNote.h`; used in `Source/Engine/ClapFormat.cpp`
and `Source/Engine/Vst3Host.cpp`; `Processor::setPerNote` · **Tests:**
`Tests/Framework/TestMidiPerNote.cpp`, `Tests/App/TestPerNote.cpp` ·
**Decision:** 0208 (MPE itself: 0042)

## What it does

An MPE track sends each note on a channel of its own, so that the channel's bend
is that note's. `PerNote` reads that and gives each note a number, and each bend,
pressure and slide as said of that number. The hosts write those as the
standard's own events. What a channel said just before a note belongs to the
note that starts next on it.

## How to use it

```cpp
kf::midi::PerNote perNote;                       // the audio thread's
if (perNote.take (bytes, size, [] (const kf::midi::PerNote::Event& e)
    {
        // e.what: noteOn, noteOff, bend (semitones), pressure, slide (0 to 1)
        // e.note: its number; e.channel, e.key, e.value
    }))
    continue;                                    // taken: don't send it as MIDI too
perNote.clear();                                 // nothing sounding, nothing said
```

MPE's zone message (registered parameter 6 on the first channel) is taken and
nothing given: Serum 2 starts again on hearing it.

`take` returns false for anything that isn't a note or a note's own move: the
first channel's bend and pressure (the whole instrument's), programs, other
controllers. Send those as you would have.

`device->setPerNote (true)` is how the engine tells a plug-in its track is MPE,
heard from the next block.

## Threads

`take` and `clear`: the audio thread; neither allocates, locks nor waits.
`setPerNote`: any.

## Each system

The same.

## Switches and settings

The track's I/O button, MIDI Channel, **MPE (a Channel for Each Note)**. Off,
none of this runs.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Every note bends together | The track isn't set to MPE, or the plug-in takes neither MPE nor its own note expression | Set MPE; look for an MPE switch in the plug-in |
| Notes bend far too little (a third of a semitone for seven) | A plug-in that's given MPE, with MPE off inside it (u-he's come so) | Switch MPE on in the plug-in |
| Bends go too far or not far enough in a plug-in that gets MPE | Its bend range isn't 48 semitones | Set the plug-in's MPE bend range to 48 |
| A held note after 32 on one channel stops moving | Only the newest 32 on a channel are followed | None needed: MPE puts one or two on each |

## Parity with JUCE

None: it had no such part.

## Measures

None of its own. Off, one test of a flag each block.

## History

- 22 December: made (0208).
