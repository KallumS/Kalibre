# Every installed plug-in, opened one at a time (22 December 2026)

Asked for by the musician: open each installed plug-in, instruments and
effects, one at a time; look at the scaling of each; and see that none
crashes when it's taken out.

**How.** `tools/each_plugin.py` opens each of the 415 plug-ins in Kalibre's
own list, each in a run of Kalibre of its own, with sound playing: in the
rack, the rack made taller, in a window of its own, that window made bigger,
back in the rack, then taken out. At each step it takes a picture, checks
the size, and compares the rack's picture with its own window's. The 100
with anything to say were opened again after the fixes: **none crashed or
hung, and all were taken out cleanly.** `spiff.vst3` is turned off in the
list, so it wasn't tried. Sounds weren't judged, only the windows and whether
Kalibre stays open.

## Found and mended

| Plug-in | What was wrong | Now |
| --- | --- | --- |
| HALion 7, HALion Sonic, Groove Agent SE | cut off below in the rack: each asked to be only as tall as the screen had room for | whole, smaller |
| DS Thorn, DS Tantra 2, Riffer, and Unfiltered Audio's Bass Mint, Byome, LION, lo-fi-af, Needlepoint, Silo, Tails and Triad | moved down or cut in the rack | whole |
| TBTECH Trinity Shaper | only its corner shown in the rack | whole, smaller |
| ShaperBox 3, MidiShaper | tiny in a corner until the rack was made taller | fill their place from the first |
| Melodya, MIDIMutator | shrank to nothing in the rack, then crashed Kalibre | can be read, and move to a window and back |
| IHNY-2 | crashed Kalibre as soon as sound began | plays |
| Instrument X ARA, Synthesizer V Studio 2 ARA | crashed Kalibre when taken out | taken out cleanly |
| AUAudioFilePlayer | an Audio Unit's window closed and opened again at once came back as the Mac's plain panel | its own window |

## Left as they are

- **Reason Rack Plugin** and its Effect show only their top left corner in the
  rack: they draw at full size whatever they're told. Right in a window of
  their own.
- **RapidComposer 6**, Melodya and MIDIMutator change their own size and lay
  themselves out again as they do, so the rack doesn't show quite what
  their own windows do. All can be used.
- smartComp 3 crashed once, the first time, as it was put in a window of
  its own; it hasn't since (once more tried).
- **MIDIMutator** crashes about one time in ten as its window is moved out of
  the rack (4 of 39 tries).
  The fault is its own: it puts a change of its window's size off till later
  (`UIWindowVisage::ResizeTo`), and doesn't look whether that window has
  closed by then. Kalibre gives it the same calls in the same order when it
  crashes and when it doesn't, the last change of size 0.9 s before the window
  closes. It also takes a second to close, waiting for a thread it's holding up.
- AUMatrixMixer, AUMultiSplitter and AUScheduledSoundPlayer have no window
  but the Mac's one-line panel: there's nothing to show.

## Not signed in on this Mac

These 23 ask to be signed in to, and say their sound is distorted now and
then until they are: BOSS Effects Pedals, CR-78, D-50, JC-120, JD-800,
JUNO-60, JUNO-60 CHORUS, JUNO-106, JUPITER-4, JUPITER-8, JV-1080, JX-3P,
PROMARS, RE-201, SH-2, SH-101, SYSTEM-100, TB-303, TR-606, TR-808, TR-909,
XV-5080 and ZENOLOGY. Their windows are right.

Melodya and MIDIMutator ask for a licence key or their demo; Baby
Audio's Smooth Operator asks for its licence.
