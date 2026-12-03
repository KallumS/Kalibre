# UAT, 3 December 2026: the Drawers and the Clip Launcher track

Asked: make a mock song in the latest Kalibre using all of the Drawer
devices and the new Clip Launcher track. Kalibre (a Debug build of this
branch) ran on a virtual screen with JACK's dummy sound card, driven by
mouse and keys (`xdotool`), pictures taken as it went; levels were measured
from its own exports. What was fixed: [decision 0155](../../decisions/0155-what-the-drawers-uat-found.md).

The song, *Drawers and Launcher*: C minor, 100 BPM, 8 bars looped.
[The mix as exported](uat-song-mix.mp3): −14.4 LUFS, peaks −2.7 dBFS,
nothing clipped (after mixing; see 10).

| Track | What's on it |
| --- | --- |
| **Bass** | Kalibre Synth playing a C1 bass line (bars 1–8), then **Waveshape Drawer** (Tube, from its library). Fader −6 dB. |
| **Clip Launcher** (a Clip Launcher track) | The launcher: Drums (1 bar), Pad (2 bars) and Shaker (2 beats) dragged from the Sounds tab, and the lead **rendered into slot A4** by dragging its clip down from the arrangement; all four on. Then **EQ Drawer** (Smile, from its library). Fader −6 dB; Drums −6 dB and Shaker −12 dB with each clip's Volume. |
| **Drawn Lead** | **Audio Drawer** (Soft Saw from its library, painted with the Brush; Volume −14 dB) playing a four-bar melody, then **Filter Drawer** (a band drawn with the Pencil). Muted: the lead plays from the launcher's slot A4, rendered through both. |
| **Master** | −3 dB. |

## Pictures

| | |
| --- | --- |
| [01](01-clip-launcher-track-added.png) | Track > Add Clip Launcher Track |
| [02](02-samples-dragged-from-the-sounds-tab.png) | Drums, Pad and Shaker dragged from the Sounds tab, each length read from its name |
| [03](03-audio-drawer-soft-saw-brushed.png) | Audio Drawer: Soft Saw, painted with the Brush |
| [04](04-filter-drawer-drawn-on-the-lead.png) | Filter Drawer drawn on the lead |
| [05](05-waveshape-drawer-tube-on-the-bass.png) | Waveshape Drawer's Tube on the bass |
| [06](06-eq-drawer-smile-on-the-launcher.png) | EQ Drawer's Smile on the launcher: 3 bands, "within 0.0 dB of your drawing" |
| [07](07-lead-dragged-onto-the-launcher.png) | The lead's clip dragged down out of the arrangement onto slot A4 |
| [08](08-lead-rendered-into-slot-a4.png) | Rendered: "Lead … 4 bars" in A4; the clip still in the song |
| [09](09-playing-launcher-clips-looping.png) | Playing at bar 3: each clip's line shows where in its loop the song is |

## What was used

Track > Add Clip Launcher Track; the Sounds tab (folder, tempo from names,
drag onto a slot); a clip dragged from the arrangement onto a slot (twice:
the second replaced the first); a clip, a column's number, a row's letter,
Option-click a number (only that column plays), right-click a clip >
Volume; Audio Drawer (library, Brush, Volume, its own window ⧉, Undo of
Random); Filter Drawer (Pencil); Waveshape Drawer (library); EQ Drawer
(Pencil, Fit Again, library); Show Sliders; + Add; the piano roll; mute, M;
Ctrl+D (Duplicate); the loop; Play on JACK; Export the Mix (WAV, MP3, a
file per track); Save. An AI agent (MCP) for the notes, adding two of the
Drawers, setting the loop, faders and Audio Drawer's volume, bypassing for
measuring, and exporting.

## Every finding

**Fixed** (decision 0155), each with a test that failed first:

| # | Found | Done |
| --- | --- | --- |
| 3 | Audio Drawer's ⧉ (its own window): its panel in the rack narrowed, every button along its top moved left, and clicking ⧉ again to bring it back pressed **Random** instead ("Audio Drawer: 3 controls set by chance"; Undo put them back). | A panel keeps its width while its device is in a window of its own, so ⧉ stays under the pointer. |
| 6 | A device added (Waveshape Drawer, EQ Drawer) arrived off the right of the rack, out of sight; the rack had to be scrolled to find it. | The rack scrolls a new device into view (from its left when it's wider than the rack). |

**Not Kalibre's**, fixed in the devices' own repositories and brought into Kalibre the same day:

| # | Found | Why |
| --- | --- | --- |
| 7 | EQ Drawer, fitted to a "smile" drawn quickly with the Pencil, kept 3 bands and switched off five it had tried; its status line said "Within 2.3 dB of your drawing". It looked like Kalibre losing bands. | The same drawing, taken from the song and fitted by REAPER's own EEL2 outside Kalibre, gives the same 3 bands. The quick stroke left a jagged wall below 30 Hz; the fit spends its bands there and stops once another doesn't help enough, leaving the dip and the lift above 200 Hz unfitted. A finding for EQ Drawer, not Kalibre. A test now draws in EQ Drawer's window inside Kalibre and checks that every band the fit makes reaches its sliders (8 of 8). **EQ Drawer 1.0.1**: a band that hardly helps is taken back at once and the next goes elsewhere; this drawing now gets 7 bands, within 0.7 dB (its decision 0011; the drawing is kept in its tests). 1.0.2, whose cost for tall, narrow bells now works, makes its lowest bells broader: within 0.9 dB. |
| 10 | The first mix was far too loud: the export's peaks were stuck at 0 dBFS in every bar. | Audio Drawer plays a drawn cycle at full height at Volume 0 dB (one note alone is about −5 dBFS RMS), and the band drawn in Filter Drawer peaks about +10 dB: the lead reached +9.9 dBFS. The render kept that faithfully (it's 32-bit float); the 24-bit export clipped it. Mixed as a musician would: Audio Drawer −14 dB, the lead rendered again, clip volumes, faders, master −3 dB. A question for Audio Drawer: should it start quieter? The musician said −10 dB: **Audio Drawer 1.0.2** starts there (a Kalibre test checks it). |

**Seen, small, left as they are** (say if any should change):

| # | Found |
| --- | --- |
| 1 | At the lower zone's starting height the launcher's 8 rows are thin (about 12 points), too short to read a clip's name; dragging the zone taller fixed it. |
| 2 | On this test screen (Linux with no window manager) Audio Drawer's own window opened without a title bar over Kalibre's top bar, and later sat almost wholly off the bottom right of the screen. Without a window manager this can't be judged: worth a look on the Mac. |
| 4 | A click shorter than one frame of a JSFX's window (about 1/30 s) is missed: its script only sees the mouse button when it draws. `xdotool`'s instant clicks were; a finger's click lasts longer. REAPER reads the mouse the same way. |
| 5 | A sideways scroll over the rack didn't move it here; its scroll bar did. `xdotool`'s sideways wheel may not be what a trackpad sends: try on the Mac. |
| 8 | Dragging a clip from another track onto the launcher works when the launcher was showing before the press (pressing a clip shows its own track's devices; leaving the arrangement brings back what was showing). Starting with another track's devices showing, the launcher isn't there to drop on. |
| 9 | Rendering a clip from a muted track works, and dropping onto a full slot replaces its clip; both as wanted. |
| 11 | "Kalibre quit unexpectedly last time" at the first start: I had stopped the previous run; as it should be. |

## Where it stands

All four Drawers and the Clip Launcher track made a song together:
drawing, fitting, rendering into the launcher, looping in time, exporting.
To try on the Mac: the Drawers' windows by hand (2, 4), a trackpad over the
rack (5), and the two fixes (3, 6).
