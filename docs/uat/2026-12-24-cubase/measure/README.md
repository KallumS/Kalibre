# How the comparison was made

Working scripts, kept so it can be done again; they expect the songs in `~/Documents/Kalibre Share/Cubase tests`, and
the audio UAT's tools (`build/scripts/23-december`, on the musician's Mac only).

- `songs.py` makes the songs; `TestDawCompare.cpp` (its top says how to run it) opens, sets, saves and exports them in Kalibre; `export.py` runs that.
- `mend.py` writes the DAWproject Cubase can read: class IDs, `.vstpreset`, all the decimals.
- `all.sh SONG [WHERE]` collects Cubase's exports and compares: `formats.py`, `tracks.py`, `after.py` (after the first second); also `null.py`, `when.py`, `where.py`, `pan.py`, `midi.py`.
- `carry.py`, `carry2.py`: "4 Carry", part by part. `TestDawCompare.cpp`'s job has `dawprojectCubase` for Cubase's file and `dawproject` for the other programs' (0227). `forms.py`, `times.py`, `times2.py`: DAWprojects written other ways, to see which Cubase takes.
- `nine.py` exports "8 All nine" and "8 Both" straight from Kalibre; `nineread.py` compares song 8 part by part, `two.py` any two mixes a second at a time. `format.py FILE…` checks a DAWproject against the format's rules.

## Cubase 15, what to know

- Of a DAWproject it reads no loops, no master, no warp points but a file's two ends, and plug-ins on a group but not on a folder. A folder's channel is "master", a group's "submix" with no track.
- To export a whole song: ⌘A, then P sets the range to it.
- File > Import > DAWproject asks for a new project, then **the project's folder, then the file**. The other way round gives "Missing Files".
- A new project takes the last one's sample rate: set that first, or the clips are the wrong length.
- Project Setup > Stereo Pan Law: 0 dB. Preferences > MIDI > Length Adjustment: 0 ticks for the comparison (**the musician's is -2: put it back**).
- High-Quality Mode in the MP3 export holds it at 44.1 kHz.
- Cubase can't be scripted: it's worked by hand through the screen.
