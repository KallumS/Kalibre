# How the comparison was made

Working scripts, kept so it can be done again; they expect the songs in `~/Documents/Kalibre Share/Studio Pro tests` and the audio UAT's tools (`build/scripts/23-december`, on the musician's Mac only).

- `studio.py` makes the songs' DAWprojects and Kalibre's exports; `st.py SONG` compares a song's exports, format by format.
- `spectrum.cpp` averages a file in third-octave bands; `allspectra.py` runs it for Cubase and Bitwig, `stspectra.py` for Studio Pro.
- `../../2026-12-24-cubase/measure/TestDawCompare.cpp` opens songs and DAWprojects in Kalibre and exports them (its top says how).

## Fender Studio Pro 8, what to know

- `open -b com.fender.studioapp FILE` opens a song. A DAWproject or a MIDI file always opens at 44.1 kHz: Session > Session Setup sets the rate first.
- The export's length is the loop's: type its right end (9.1.1.0 for eight bars).
- Export Mixdown is ⌘E, stems ⇧⌘E. Shift-click a format's tick box off and on to see its settings.
- File > Convert To > DAWproject writes one.
- By hand: open the `.mid` as a song ("No" to General MIDI); F3 is the mixer; the button at its lower left lists the instruments, "+" adds one; a preset file loads from the plug-in's preset menu. "Add FX Channel" is in Sends "+"; right-click a send to type its level.
- With the instrument list hidden, typing goes to the shortcuts. A track made stereo can move its fader: check them last.
- Its first start offers 21 GB of sounds: not needed for this.
