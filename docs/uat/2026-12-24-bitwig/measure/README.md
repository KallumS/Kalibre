# How the comparison was made

Working scripts, kept so it can be done again; they expect the songs in `~/Documents/Kalibre Share/Bitwig tests`, and the audio UAT's tools (`build/scripts/23-december`, on the musician's Mac only).
Kalibre's side is made with [Cubase's](../../2026-12-24-cubase/measure/README.md) `songs.py` and `TestDawCompare.cpp`.

- `bitwig.py` makes the songs' exports and DAWprojects in Kalibre; `unique.py` gives each preset a name of its own.
- `bwsort.sh` puts Bitwig's exports, "<song> <dp or hand> <a, b or c> Master", in their folders. `bw.py SONG [dp|hand]` compares the mix, the tracks and every format.
- `bwdph.py x`: Bitwig's mix by DAWproject against its own by hand. `bwwhere.py A B`: where two files differ. `bwhen.py`: which notes and clips are a sample late. `bflac.py`: Bitwig's FLACs. `bwpan.py 48`: the pan song.
- `bwnine.py`, `bwnine2.py`: song 8, part by part. `bwbeats.py` writes it all in beats; `bwmarks.py` tries tempo lines, markers and time signatures written other ways. `midisplit.py`: a MIDI file for each track.
- After the mends (0227): `four.py SONG…` exports both DAWprojects and Kalibre's mix; `bwfour.py SONG X.wav K.wav` compares song 8 or 9 part by part, and its hits through the tempo changes one by one. `bwinto.py` and `bwfade.py` (`make`, then `read`) write a clip's place in its file, and its fades, every way the format allows, to see which Bitwig takes.

## Bitwig 6, what to know

- It unpacks a DAWproject's presets into `~/Library/Application Support/Bitwig/Bitwig Studio/plugin-states`, and never replaces one. Take out the `id…` files before trying a file of Kalibre's again.
- **Settings > Audio > Sample rate** is the export's rate ("Automatic" follows the Mac's speakers). It asks to restart its engine each time. The musician's is Automatic: put it back.
- A sound dropped from the browser is stretched to the project ("Sync to Project") unless the browser's button by the waveform says "Original speed [Raw]". Put that back too.
- A MIDI file dropped on a track brings an Organ with it: delete it.
- ⌘-click a volume or a send to type it. Backspace belongs to the browser when it was clicked last, and it offers to delete the file: use Delete with the thing chosen.
- It reads tempo and time signature changes as beats, an outer clip's `playStart` as seconds at the song's first tempo (an inner clip's is right), and a fade's length the same way, whatever unit the file gives.
- File > Export Audio: the end time is kept per project; choose Project Master, or it makes a file per track.
