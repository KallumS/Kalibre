# 0228. What the audio UAT's second part found, mended

Status: accepted (24 December).

## Context

[The audio UAT's second part](../uat/2026-12-23-audio/README.md#part-two-recording-surround-modulators-several-at-once-the-clip-launcher-and-the-preview)
measured what its first left out: recording, surround, modulators, Several at Once, the Clip Launcher and the browser's preview. It found thirteen
things (23 to 35). The musician chose all thirteen, each from a test that failed first.

## Decision

**Recording (23).** What's played along to the song goes where the song was heard, not where it had got to. The way out is counted (the plug-ins' delay and the
card's) and the way in (the card's again, and a buffer), as they are when the take begins. MIDI played along the same, but not the notes an arpeggiator
or another MIDI effect makes, which are in time already. A Summing track hears the song inside Kalibre, so nothing but the plug-ins' delay is taken off there.

**Surround.**

- **A track alone is rendered in stereo** (24), to freeze it, bounce it or make a stem's part of it, and placed among the speakers once, by its fader. Bounce in Place keeps Front to Back.
- **An MP3 of a surround mix is folded down to stereo** (25), as broadcasters do (ITU-R BS.775): the centre and each surround 3 dB down on its side, the LFE left out. The message says so. Its loudness and peaks are measured on
  what's in the file.
- **Loudness hears every speaker** (26), in exports and on the master (ITU-R BS.1770): the front three count once, those at the sides 1.41 times, those behind once, the LFE not at all. A stereo song's figures are the same to the bit.
- **A stereo sound keeps its two sides** (27). What's the same on both is a point, as it was. Otherwise its left and its right are each placed, as far apart as the front speakers, either side of where the track is, its left always on the listener's
  left. Which it is, is heard: it opens out the moment its sides differ, and is a point again only after a second of being the same. With Mono on it's always a point.
- **Fully left and ahead is the left speaker** (35), and fully left and behind the left surround, alone; the controls' corners were 45 degrees off, between two speakers.
- Plug-ins on the master and on folders still work on the front two (0040). The guide says so.

**The Clip Launcher** reads its clips as Kalibre Sampler does (28, `kf::dsp::LiveReader`), at any tempo but their own; at their own it's still the clip itself. When the song starts, what's on is there at once (29); switched on
or off as it plays, it fades, and when the song stops it fades from where it was.

**Modulators** are worked out where every piece of the block starts, sixteen samples at most, not once a block and glided to (30). One in time with the song is read from its place in the song, plug-ins' delay counted; an envelope begins on its note's own
sample. Nothing glides from wherever the knob was left, and Sample and Hold's values are chance but the same each time a cycle's played, so two exports are the same (31). A change made as it plays (its amount turned) still goes there smoothly.

**Several at Once** says which files clip and by how much, that an MP3 was folded down, and when the files aren't at the song's rate (32).

**The browser's preview** finds the beat as it starts, on the audio thread, and counts the plug-ins' delay, so it's on the beat that's heard (33). What's stopped or changed for another fades over 5 ms (34).

## Found on the way, mended too

- **An envelope was let go by joined-up notes**: a note starting where the last one ended (in the same buffer) had its envelope released at once.
- Placing a surround track asked for memory on the audio thread, every block. It doesn't now.
- An FX track in a surround song played through one speaker's worth of its sound.
- The Clip Launcher jumped to its clips' start as it faded when the song stopped.

## Consequences

- Songs with modulators sound a little different: a buffer earlier than they did, where they were drawn.
- Sample and Hold plays other values than it did, and prints the ones it plays.
- Surround songs with stereo sounds in them are wider, and one with a sound at a corner has it in one speaker.
- An envelope on an effect after a plug-in with delay still starts when the note's played, not when the note's sound gets there.
- Tested: `Tests/App/TestAudioUatTwo.cpp`, `Tests/TestCapture.cpp`, `Tests/TestSurround.cpp`, `Tests/TestModulation.cpp`.
