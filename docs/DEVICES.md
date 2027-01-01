# Kalibre's Own Devices

Every device under **+ Add > Kalibre**, in detail: what it is, where it goes
in a track, every control, and how what it makes gets into your song.

Most of these come from the family's own projects (KallumS on GitHub), built
into Kalibre unchanged: the same code, the same sound, the same window, its
colours turned into the theme you've chosen in View > Theme Manager… (0198). Where
a device was made for REAPER, this manual says what's different in Kalibre.
Each section ends with what has been tried and what hasn't.

> **Where a device goes.** Kalibre plays a track's devices in this order: MIDI
> effects, then the instrument, then audio effects. A MIDI effect (Midi
> Evolver, Midular, Good Idea, ScaleView…) changes or makes notes for the
> instrument after it, so the track needs an instrument too.

**Contents**

| Instruments | Audio effects | MIDI effects | Ideas and reference |
| --- | --- | --- | --- |
| [Kalibre Synth](#kalibre-synth) | [Reverberator](#reverberator) | [Midi Evolver](#midi-evolver) | [Good Idea](#good-idea) |
| [Kalibre Sampler](#kalibre-sampler) | [Transient Shuffler](#transient-shuffler) | [Midular](#midular) | [Starting Blocks](#starting-blocks) |
| [Trombolese](#trombolese) | [Container](#container) | [MIDI Production Center](#midi-production-center) | [Starting Blocks Notation](#starting-blocks-notation) |
| [Reese Basser](#reese-basser) | [Hardware Insert](#hardware-insert) | [AutoCC](#autocc) | [Midi Catalogue](#midi-catalogue) |
| [Instrument Creator](#instrument-creator) | [X/Y Morph (effect)](#xy-morph) | [Note Splitter](#note-splitter) | [Orchestration Helper](#orchestration-helper) |
| [Instant Virtual Instrument](#instant-virtual-instrument) | [Multiband](#multiband) | [ScaleView](#scaleview) | |
| [Clip Launcher](#clip-launcher) | [Legato Creator](#legato-creator) | [Legato Creator MIDI](#legato-creator) | |
| [Audio Drawer](#audio-drawer) | [Filter Drawer](#filter-drawer) | | |
| | [EQ Drawer](#eq-drawer) | | |
| | [Notepad](#notepad) | | |
| | [Waveshape Drawer](#waveshape-drawer) | | |
| | [Audio Visualizer](#audio-visualizer) | | |
| [X/Y Morph (instrument)](#xy-morph) | [Stereo Split](#stereo-split) | | |

**Modulators** (LFO, ADSR and ADR envelopes, Envelope Follower, Drawn
Wavetable, Random Shape) are under **+ Add > Kalibre > Modulators** too: they
make no sound, and move other devices' controls; Print writes their movement
into automation. They're Kalibre's own (no family project), in the
[User Guide, Section 12](USER-GUIDE.md#modulators) (0012, 0148, 0149, 0150).

**Every device** has the rack's own buttons (⏻ off, B bypass, Set A/B,
Presets, ⧉ its own window, … its menu: [User Guide, Section 8](USER-GUIDE.md#8-plug-ins-and-devices)),
and **every one of its controls is a parameter**: it can be automated,
modulated, MIDI-learned, and becomes the last touched control when you move
it. Its settings are saved with the song.

---

## Instruments

### Kalibre Synth

A plain, dependable subtractive synth: two oscillators and noise through a
resonant low-pass filter. Up to 16 notes at once.

| Section | Control | Does |
| --- | --- | --- |
| Oscillators | **Wave 1**, **Wave 2** | Saw, Square, Triangle or Sine. |
| | **Osc 2 Pitch** | Oscillator 2 up or down, -24 to +24 semitones. |
| | **Osc 2 Fine** | ±50 cents (7 to start, for a little width). |
| | **Osc Mix** | Between oscillator 1 and 2. |
| | **Noise** | White noise mixed in. |
| Filter | **Cutoff** | 30 Hz to 18 kHz. |
| | **Resonance** | The peak at the cutoff. |
| | **Env Amount** | How far the filter envelope moves the cutoff (negative closes it). |
| | **Key Track** | Higher notes open the filter more. |
| Filter Envelope | **Attack, Decay, Sustain, Release** | The cutoff's movement for each note. |
| Amp Envelope | **Attack, Decay, Sustain, Release** | The volume of each note. |
| Output | **Glide** | Notes slide into each other. |
| | **Volume** | -48 to +6 dB. |

The mod wheel adds vibrato; the sustain pedal holds notes. **Presets > Factory Presets**: Init, Warm Bass,
Sub Bass, Acid Bass, Soft Pad, Bright Lead, Pluck, Brass, Keys, Strings,
Noise Sweep (0109).

### Kalibre Drums

Kalibre's own drum machine (0105): a kit of pads, each a **sample** or a
**plug-in** (a drum synth), each played by its note (General MIDI's drums to
start), and a step pattern that plays with the song or drags out to the
timeline as a clip the drum grid opens.

| Control | Does |
| --- | --- |
| **Play Pattern** | Plays the steps while the song plays, from the song's start, round the loop. |
| **Steps ▾** | 8 to 64 steps; each an eighth, sixteenth, sixteenth triplet or thirty-second. |
| **Swing** | Every second step later, up to three quarters of a step. |
| **Random Beat** | A Good Idea groove on the pads. |
| **Random Samples** | A one-shot of its kind for each pad from the Sounds folders. |
| **Clear**, **+ Pad** | Every hit out; another pad (16 at most). |
| **Drag to Timeline** | The pattern as a clip where it's let go. |
| A pad's name | Click to hear it; right-click for its note, sound, plug-in note, choke group, name, or to take it out. |
| **M**, the knobs | Mute; volume (-36 to +12 dB) and pan. |

A pad's sample is read into memory when chosen (30 seconds at most) and
played as a one-shot; a pad's plug-in is sent its plug-in note (C3 unless
chosen) on each hit and the note-off after the step. Pads in a choke group
stop each other.

### Drum Pads

Kalibre's own pad sampler (0128): **128 pads, one for each MIDI note**, each a
**sample** or a **plug-in** (a drum synth), sixteen shown at a time. No steps
inside: clips' notes and keyboards play it, each note its own pad.

| Control | Does |
| --- | --- |
| **The sixteen pads** | Four rows of four, the lowest note at the bottom left. Click one to hear it and choose it; right-click for its menu; drop a sound (Sounds tab or Finder) or a plug-in (browser) on it. **M** mutes it, **S** solos it. |
| **The map**, left | All 128, a row of four a line, the highest at the top: a sound lit, soloed in yellow, muted dimmer, the sixteen shown framed. Click or drag to show others; or scroll over the pads. |
| **Random Samples** | A drum of its kind for each of the sixteen shown, from the Sounds folders. |
| **Unsolo All** | Every pad heard again. |
| The chosen pad | Its name and note; **Choose a Sample…**, **Plug-in ▾** (your plug-ins, then Kalibre's own instruments), **Clear**, **Rename…**; **Volume** (-36 to +12 dB) and **Pan**; **M**, **S**; **Choke Group ▾** (None, 1 to 8); **Sends ▾**, the note its plug-in is sent. Its plug-in's window beside these. |

A pad's sample is read into memory when chosen (30 seconds at most) and
played as a one-shot, as loud as the hit; hit again, it starts again. Pads
in a choke group stop each other, fading out in 2 ms (the hats, 42, 44 and
46, are group 1 to start). With any pad soloed, only soloed pads are heard.
A pad is named for its note's General MIDI drum until renamed; middle C is
C3, as your keyboard names it.

### Clip Launcher

Kalibre's own (0152), no family project, and not under + Add: it's the
instrument of a **Clip Launcher track** (Track > Add Clip Launcher Track),
fixed there, with audio effects after it. A grid of clips, eight columns
by eight rows, that loop **in time with
the song while it plays**. Each is a sound file: a sample dropped in, or a
clip dragged down from the arrangement, a MIDI clip rendered to audio
through its track's plug-ins first (an audio clip as it plays, without
them). The clip's own button, its column's number and its row's letter
choose which play; Option-click a number or letter to play only that one
(Alt+click on Windows and Linux).

| Control | Does |
| --- | --- |
| **A clip** | Click: on (yellow) or off. Right-click: **Choose a Sound…**, **Length** (1 beat to 16 bars), **Volume** (+6 to -18 dB), Show in Finder, **Remove**. Click an empty slot to choose a sound. |
| **1, 2, 3…** (columns), **A, B, C…** (rows) | All the line's clips on, or all off when they all are; outlined when some are. Option-click: only that line. Right-click: All On, All Off, Only This. |

A clip is read whole into memory (three minutes at most) and stretched like
tape to its length in the song's beats, locked to the song from bar 1, so a
clip switched on mid-song comes in where it would have been; a change fades
over 5 ms. Its length: a sample's from the tempo in its name ("120bpm"),
else the tempo heard in its hits, else the song's, a whole number of beats;
a clip from the arrangement, its own. The clips are added at 64 bits. It
plays only while the song plays; it has no controls to automate or set by
chance. An export has the clips that are on, as they play; they don't make
the song longer (the export ends after the arrangement's last clip, or at
the loop range's end).

Tried: in tests (in time at 120 and 60 BPM, two passes on, round the loop
range, silent stopped and switched off, saved, a sample's tempo from its
name, a MIDI clip rendered as long as the clip, the window's buttons, a
clip dragged out of the arrangement) and in the app on Linux, a MIDI clip
dragged from the arrangement onto a slot. Not yet on the Mac.

### Kalibre Sampler

One sample, played three ways: **Keys**, **Slices** and **Granular**, the
buttons along its top, each showing only its own knobs (0095, 0117). Click
the waveform to hear the sample from there; a new click stops the last.
**Drop an audio file onto its panel** to load it, click **Load Sample…**, or **Random Sample** for any
sound from the Sounds folders. However it's loaded, its Root Note is set to
the note the scan heard in it (0108, 0109). Up to 32 notes at once.

- **Keys**: across the keyboard from the Root Note, higher keys higher and
  faster, as a tape.
- **Slices**: cut at its hits (drum hits, plucked notes), found when it's
  loaded; the Root Note plays the first slice, each key up the next. A slice
  stops at the next hit, with a 3 ms fade. The waveform shows where each
  starts, with its key.
- **Granular**: read as many short, overlapping grains. The reading point
  moves at **Speed** while every grain plays at the key's pitch, so speed and
  pitch are apart: half speed is twice as long at the same pitch; Speed 0
  holds one moment still for as long as the key is held.

| Section | Control | Does |
| --- | --- | --- |
| Pitch | **Root Note** | The key the sample plays at its own pitch (60 is middle C). |
| | **Tune** | ±24 semitones, in hundredths. |
| Sample | **Start**, **End** | Which part of the file plays. |
| | **Loop**, **Loop Start** | Loops from Loop Start to End while the key is held. |
| Filter | **Cutoff**, **Resonance** | A low-pass filter. |
| | **Velocity** | How much harder playing is louder. |
| Envelope | **Attack, Decay, Sustain, Release** | |
| | **Volume** | |
| Play | **Mode** | Keys, Slices or Granular. |
| | **Speed** | 0 to 4 times. Keys and Slices: as tape (faster is higher). Granular: how fast the reading point moves, the pitch untouched. |
| | **Slice Sensitivity** | Slices: higher finds quieter hits, so more slices. |
| Grains | **Grain Size** | 10 ms to 0.5 s each. |
| | **Density** | Grains a second, 2 to 100. |
| | **Spray** | How far each grain starts from the reading point, at random: the same chance each time the song plays from the start, so an export comes out the same every time (0097). |
| | **Position** | Where in the sample (between Start and End) the reading starts. |

The sustain pedal holds notes, in every mode.

In Kalibre: Kalibre's own (decision 0039, 0095); no family README.

![Kalibre Synth and Kalibre Sampler side by side](guide/synth-sampler.png)
![Kalibre Sampler in Slices: a drum loop cut at its hits, a key each](guide/sampler-slices.png)

*Tried: both play a track's notes in the tests.*

### Trombolese

A physical model of an instrument that doesn't exist: a trombone crossed with
an oboe. Its body (the bore) can change shape **while it plays**, from a
cylinder to a cone, which changes not only its tone but which notes it can
sound: a cylinder rings on the odd harmonics (1, 3, 5, 7: clarinet-like,
hollow), a cone on all of them (1, 2, 3, 4: oboe- and sax-like, full).
Nothing made of brass can do that. Kalibre's Trombolese is a port of the
Trombolese project's Python model, checked against it sample for sample.

It plays **one note at a time**. A note played while another is held
**slides** to it, as a trombone's slide does. Notes 34 to 84 (B♭1 to C6) are
in tune to within 32 cents; notes the bore can't sound play an octave up.

| Control | Does |
| --- | --- |
| **Bore (Cylinder to Cone)** | The body's shape. 0: a cylinder, odd harmonics, darker and hollow. 1: a cone, every harmonic, fuller and brighter. The pitch stays put as it moves. The **mod wheel** adds to it, so you can sweep it as you play. |
| **Reed (Lips to Double Reed)** | What sets the air moving: 0, a brass player's lips; 1, an oboe's double reed. |
| **Breath** | How hard it's blown, 2500 to 6000 Pa. More is louder and brassier. |
| **Attack**, **Release** | How quickly a note speaks and stops. |
| **Slide Time** | How long the slide takes from one note to the next. |
| **Volume** | |

**Pitch bend** moves the slide two semitones either way.

*Tried: its notes, its slides and that it stays finite, in the tests. Its
sound hasn't been heard on your Mac yet.*

Its notes are kept about as loud as each other: a ceiling holds its peaks,
so a slide between notes of very different strength can't jump out (0109).

### Reese Basser

An instrument that only makes **Reese basses**: two or more slightly detuned,
harmonically rich oscillators whose phases drift in and out, so the sound
throbs. It's one note at a time (the last note held wins; let go and the one
before returns). Its own window has three pages, chosen with the tabs under
its title: **Synth**, **Modulation** and **FX + Mangle**.

**The beat.** The throb is the main control. **Detune mode**:

| Mode | What Detune means | Use it for |
| --- | --- | --- |
| **Cents** | Classic detune: higher notes throb faster. | The traditional sound. |
| **Hz** | The two oscillators an exact number of Hz apart: every note throbs at the same rate. | Even movement across a bassline. |
| **Sync** | The throb is a note value (1/4, 1/8T, 2 bars…), locked to the song. | Throb that grooves with the drums. |

The **Beat** meter shows the throb's rate, and **Beat Phase** can move
anything in time with it.

**Engines** (eight ways to make a Reese, each with three controls A, B, C;
choosing one sets them to good starting values, and double-clicking A, B or C
resets it):

| Engine | Method | A / B / C |
| --- | --- | --- |
| **Dual Saw (Classic)** | Two detuned oscillators, the jungle/drum-and-bass standard. | Wave 2 / Pitch 2 / Balance |
| **Supersaw Unison** | 3 to 16 stacked saws. | Voices / Curve / Side mix |
| **PWM** | Pulse width swept at the beat rate. | PWM depth / Width / Osc 2 |
| **Phase Distortion (CZ)** | Casio CZ-style, where the original 1988 bass came from. | DCW / Wave / Line 1′ |
| **FM Cross-Mod** | Detuned carriers modulated by a sine. | Index / Ratio / Feedback |
| **Hard Sync** | Two detuned master/slave pairs: aggressive, vocal. | Sync ratio / Slave wave / Master mix |
| **Phaser (Filter Reese)** | One saw through a phaser swept at the beat rate. | Depth / Feedback / Stages |
| **Cross-Fold** | A sine through a wavefolder moved by its detuned twin. | Fold / X-mod / Symmetry |

Shared: **Unison** (1-8 copies) and **Uni Det**, **Stereo**, **Drift** (slow
analogue wander), **Level**, **Octave**, **Osc Phase** (Free, Reset, Random).

**The sound's path**: engine (oversampled 1x, 2x or 4x) → noise → filter
(LP 24 ladder, LP 12, band-pass, high-pass, notch; Drive, Key, Env) →
distortion (Tape, Tube, Hard Clip, Wavefold, Rectify, Pedal OD; before or
after the filter) → **Mangle** (Formant vowels, Ring Mod, Freq Shift, Crush) →
**Movement** (tempo-synced Notch Sweep, Phaser or Flanger) → **Squash**
(three-band compression) → chorus, **Width**, **Mono <** (everything below it
in mono, 120 Hz to start) → a clean **Sub** oscillator underneath (with **Low
Cut** on the Reese above it) → output.

**Modulation page**: amp and mod envelopes, two LFOs (7 shapes, free or
synced), and a 6-slot matrix from LFO 1 and 2, the envelopes, velocity, mod
wheel, aftertouch, key, note random or Beat Phase, to 24 destinations.

**Playing**: **Legato** (envelopes don't restart on overlapping notes) or
**Retrig**; **Glide**; pitch bend range; velocity sensitivity; sustain pedal.

**Presets**: 20 in the box at the top (◀ ▶ step through them): Init, Saunderson
'88 (CZ), Terrorist Jungle, Mutant Techstep, Neuro Double Notch, Liquid
Roller, Garage PWM, FM Growl, Sync Scream, Filter-Method Reese, Cross-Fold
Mod, Yoi Talker, Tempo-Locked Throb, Barberpole Shift, Bitcrushed Sampler,
Burial Rumble, Wide Unison Wall, Hoover Reese, Ring-Mod Metal, Talking
Flanger. **Mutate** randomises a section (or everything) within musical
ranges; **Nudge** makes small changes.

**In its window**: drag a knob up or down, Shift-drag for fine, double-click
to reset, scroll to step. Tab moves between controls, arrows turn them,
Delete resets. **Options**: Interface Size, Fit Interface to Window, Reduce
Motion.

**Recipes**: *classic*: Dual Saw, 20-50 cents, LP 24 at 200-700 Hz, glide
~100 ms, legato. *Mono-safe rumble*: Sub at -1 octave, Low Cut 100-150 Hz,
Mono < 120 Hz, then add Width freely. *Neuro*: Supersaw or Sync → distortion
→ Notch Sweep → Squash, automate Move Freq.

### Audio Drawer

**Draw a sound** (KallumS/Audio-Drawer): a waveform painted, erased,
smudged, stretched, flipped, copied and pasted with tools like Photoshop's,
then played from the keys. Start from a blank canvas, from the library's 16
shapes and 10 sounds (calculated, not recorded), or from your own audio:
drop a file on its window (from the Finder or the Sounds tab), or capture
what plays through the track. Every change is heard at once, even while a
note is held. An instrument (Add > Kalibre > Instruments).

Two ways to play it: **Cycle**, one turn of an oscillator, repeated at each
note's pitch, so a drawn shape becomes an instrument, in tune at any length
and clean up to the top of the keyboard; **Sample**, played once at its own
speed on its root note, higher above it, lower below (**Loop Sample** plays
it round while the key is held). Eight notes at once, with the sustain
pedal (each MIDI channel its own).

**The tools**, with Photoshop's keys: Move (V), Select (M; drag its edges
to stretch it in time or make it louder), Pencil (N), Brush (B), Line (U),
Eraser (E), Smooth (R), Sharpen and Smudge (Shift-R), Louder (O), Quieter
(Shift-O), Clone (S; Option-click where to copy from), Hand (H), Zoom (Z).
`[` and `]` change the brush's size, 1 to 0 its strength.

**The menus**: **Edit** (Undo and Redo, every stroke a step; Cut, Copy,
Paste, Paste Into, Duplicate, Clear to Silence, Delete Time, Crop, Fill,
Select All), **Transform** (Reverse, Upside Down, Stretch, Squeeze, Louder,
Quieter, Full Height, Shift Phase, Mirror, Center), **Filter** (Smooth,
Sharpen, Add Noise, Saturate, Pinch, Clip, Fold, Rectify, Posterize,
Mosaic, Ripple, Fades, Make Seamless), **File** (New Cycle, New Sample,
Capture from Track…, Insert in Project, Keep Wave in Library), **View**.

Above its window: **Volume**, **Attack**, **Release** and **Loop Sample**.

> **In Kalibre:** **Insert in Project** puts the sound on a new track at the
> cursor, as Kalibre's other devices' Print does (in REAPER it goes on the
> same track). Its library's **Mine** and the sound are kept with the song.
> **Capture from Track** records what reaches it while the song plays. 1.0
> didn't load (a number written as `1e30`, which EEL2 doesn't read); 1.0.1,
> fixed in its repository first, does. 1.0.2 starts at Volume −10 dB, not
> 0 dB: a drawn wave is full height, and at 0 dB one note was too loud in a
> mix (the UAT of 3 December).

![Audio Drawer in the rack: its settings above, the tools, a sine on the canvas and the library](guide/audio-drawer.png)

*Tried in tests: it loads, and an A plays the library's sine at 440 Hz.
Its drawing tools are untried in Kalibre by hand.*

### Audio Gen

**A drum machine made of maths** (KallumS/Audio-Gen): sixteen sounds, each
an equation (a few sines that rise, ring and fall in pitch, and a band of
noise), on a pattern of 16 or 32 steps. No recordings are kept, only the
numbers. An instrument (Add > Kalibre > Instruments).

**Generate** (G) makes a loop from a number ("Loop 2718, in F minor"); the
same number always gives the same loop. Each lane has its place in the
kit: kick, snare, closed and open hi-hat, clap, rim, three toms, cymbal,
shaker, cowbell, bass, pluck or keys, bell or pad, zap. Every sound is
calculated from how such a sound is made (a drum skin's modes, a church
bell's partials, a plucked string's harmonics), and every pitched one is a
note of the loop's key. **Makes** chooses what Generate puts in a lane,
**Keep** leaves a lane as it is, **Vary** (V) nudges the chosen sound.

**The equation** of the chosen sound is written out a line to a part, each
said in words; click a line for sliders. **Add Sine**, **Add FM** (bells,
electric pianos) and **Add Filter** (a sweeping low-pass: an acid bass).
Each lane has its **volume**, **pan** and **width**; **Swing** plays every
second sixteenth late; **Notes** sets each step's note for a pitched lane.

**Listening**: drop a WAV, AIFF, FLAC, MP3 or OGG on its window (from the
Finder or the Sounds tab), or **File > Capture from Track…** and play the
song. It finds the hits, the tempo and swing, groups the hits that sound
alike (up to sixteen sounds), writes each as an equation, puts each hit on
its step with its note and pan, and says how close it came ("their
equations match the original 92%"). **Play Original** compares. Up to 87
seconds at 48 kHz.

**Playing it**: **Play Sound** (Space), **Play Loop** (L); click a step to
put a hit on it (Shift-click: a soft one), **M** mutes a lane. Above its
window: **Volume** (−10 dB to start), **Release**, **Loop with Project**
(the loop plays in time with the song while it plays) and **MIDI Plays**:
**Pads** (notes 36 to 51 play the sixteen sounds) or **Chosen Sound** (every
note plays the chosen sound at its pitch).

> **In Kalibre:** **Insert Loop** and **Insert Sound** put the loop (stereo,
> made seamless) or the sound on a new track at the cursor, as Kalibre's
> other prints do (in REAPER they go on the same track). The song keeps the
> sixteen equations, the pattern, notes, mixer and swing, not the audio it
> listened to. 1.1 didn't load (its window's `do_action` called itself,
> which EEL2 can't do); 1.1.1, fixed in its repository first, does.

![Audio Gen in the rack: its settings above, sixteen lanes of steps, and the kick's wave and equation](guide/audio-gen.png)

*Tried in tests: it loads, its pads play, Loop with Project plays in time
with the song, a song keeps a generated loop, and a dropped loop of kicks at
120 BPM is heard at 120 BPM, one on each beat. Untried in Kalibre by hand.*

### Instrument Creator

Build instruments that don't exist from parts, and play them: a glass
trumpet, a violin of ice, a marimba of marble, a jelly gong. Every
instrument is described the way real ones are:

> **energy source → exciter → vibrating element → coupler → resonator → radiator**,
> plus four controls: frequency control, tuning, damping and modulation.

The window draws your instrument whole. **Click a part** (or its label) to
see every choice for it, drawn on your instrument; click one to use it (the
panel stays open so you can play and compare); **Done** closes it. Scroll
over a part to step through choices. Hover over anything for what it does.

| Part | Choices |
| --- | --- |
| **Energy source** | Breath, Bow, Finger, Plectrum, Hammer, Electricity. Steady ones sustain; single pushes swell and fade into sustaining exciters. |
| **Exciter** | Reed, Lips, Hammer, Bow, Plectrum, Mallet. |
| **Vibrating element** | String, Membrane, Bar, Plate, Reed (a tine), Air Column. |
| **Resonator** | Bore, Soundbox, Pipe, Cavity, Body. |
| **Coupler** | Bridge, Soundpost, Mouthpiece, Windway (a flute's air jet). |
| **Radiator** | Bell, Soundboard, Drumhead, Cone (a loudspeaker). |
| **Frequency control** | Fret, Tone Hole, Valve, Slide (glides; pitch bend 7 semitones), Key. |
| **Tuning** | Peg (drifts), Tuning Pin (stretched octaves), Machine Head (exact), Slide (settles into tune). |
| **Damping** | Damper, Mute, Palm, Felt, Hand. |
| **Modulation** | Keywork, Pedals, Valves, Levers, Electronics: what the mod wheel does. |

**Materials** (31, for the element and for the resonator, coupler and
radiator, which share one): metals (Steel, Brass, Bronze, Aluminium, Gold,
Tin, Car Panel, Chain Link, Handpan Steel, Foil), glass and stone (Glass,
Crystal, Ice, Marble, Clay), woods (Wood, Spruce, Rosewood, Bamboo),
plastics (Plastic, PVC, Nylon, Carbon Fibre, Cling Film), soft and natural
(Bone, Gut, Leather, Rubber, Paper, Cardboard, Jelly). Some misbehave when
played hard, as the real things do: tin and chain link rattle, a car panel
clanks, cling film buzzes, foil crackles.

| Control | Does |
| --- | --- |
| **Force / Pressure** | How hard it's blown, bowed or struck. |
| **Size** | The resonator, coupler and radiator: bigger is lower and boomier. |
| **Brightness**, **Decay** | How long the highs, and everything, ring. |
| **Excite Position** | Near the end (thin) or the middle (round). |
| **Resonator Amount** | How much body against the bare element. |
| **Age / Rust** | From new to found in a skip: duller, uneven, out of tune, rattly, leaky. The drawing rusts too. |
| **More**: Play Mode, Glide Time, Fine Tune, Output | Poly, or Mono (legato, so frets, holes, valves and slides act as on the real thing). |

**Presets** (19): Bamboo Saxophone, Ice Violin, Marble Marimba, Glass
Trumpet, Crystal Music Box, Rubber Tuba, Electric Bone Harp, Clay Drum, Jelly
Gong, Steel Flute, Bowed Ice Bar, Golden Piano, Paper Accordion, Carbon
Trombone, Buzzing Glockenspiel, Bronze Bell Plate, Plastic Recorder, Cling
Film Kazoo, Tin Roof Banjo. **Surprise Me** picks every part at random;
**Play C4** plays a note. To keep a part when you press Surprise Me, click it,
then **Lock**: the part and its material stay, and its label shows a padlock
(the resonator, coupler and radiator share one material, so a lock on any of
them keeps it). **Options > Unlock Every Part** lets them all go. Presets
replace every part, locked or not.

MIDI: velocity, pitch bend, mod wheel, breath (CC2), expression (CC11),
aftertouch, sustain (CC64) and soft pedal (CC67). Up to 8 notes.

### Instant Virtual Instrument

**One sample in, a whole instrument out.** Give it a single recorded note (a
cello, a flute, a voice, a synth) and it becomes a playable sampled
instrument: every key in the range you choose, dynamic layers from pp to ff,
round robins so repeated notes differ, and nine articulations, all made from
that one note.

1. **Load Sample…** (or drop a file on its window): one note, ideally 1 to 5
   seconds. **Load Demo Sound** tries it with a built-in tone.
2. It finds the note; if it's the wrong octave, set **Root note**.
3. **Source dynamic**: how loud your recording was played.
4. **Lowest key**, **Highest key**, **Dynamic layers** (1-8), **Round
   robins** (1-8), then play.

| Control | Does |
| --- | --- |
| **Formant** | How much of the body stays put as the pitch moves (75% natural; 0% the sped-up-tape sound). |
| **Layer blend** | Moves smoothly between neighbouring layers. Velocity chooses the layer, or the mod wheel for long notes. |
| **Variation** | How loose the round robins are. **New Takes** plays a fresh set. |

**Articulations**, on keyswitches or its buttons:

| Key | Articulation |
| --- | --- |
| C1 | Sustain |
| C♯1 | Legato |
| D1 | Staccato |
| D♯1 | Spiccato |
| E1 | Marcato |
| F1 | Pizzicato |
| F♯1 | Tremolo |
| G1 | Swell |
| G♯1 | Fortepiano |

The library grid lights up as you play; click a cell to hear it. **Export
SFZ…** writes the whole library out for any SFZ sampler, held notes looped, in
a new folder each time; Legato is live only, as samples can't glide. The sample is kept in
the song. Made for pitched sounds; far from the original note it sounds more
synthetic.

In Kalibre it's Kalibre's own copy of the original (since stage 6, 0199):
the same sound, settings and window. **Text size** (100% to 200%, or
Cmd+= and Cmd+–) is kept in Kalibre's own folder. Resize its window by its
edges. Its on-screen keyboard plays with the mouse, and from the computer's
keys while the keyboard has the focus (Tab to it), as the original's: A W S E D F T G
Y H U J K O L P ; from C5 up, each note held while its key is.

![Instant Virtual Instrument in the rack](guide/ivi.png)

### X/Y Morph

Four corners, **A**, **B**, **C** and **D**, each a plug-in or a sample, mixed
by where the dot sits on the pad. Add it as an instrument (sample or
instrument corners) or as an effect. Click **A…** to **D…** under the pad to
choose each corner. A plug-in's window opens in a window of its own when it's
loaded, and again whenever its letter is clicked (the letter is lit while it's
open); right-click a letter to change or clear the corner. It's never shown
inside the X/Y Morph's own panel (0114). Sample corners play the track's
notes, pitched from middle C. Plug-in corners all run, lined up with the slowest. **X** and **Y**
are parameters: automate them or give them a modulator for movement.

---

## Audio Effects

### Reverberator

A reverb that sends your sound **through odd materials** instead of a room,
the way a plate reverb sends it through steel. Click a material's tile.

| # | Material | What you hear |
| --- | --- | --- |
| 1 | Chain Link Fence | Metallic twang, laser-ish "pew", jangling |
| 2 | Ice Sheet | Falling "pew pew" echoes |
| 3 | Tension Wire | Long droning sci-fi "blaster" chirps |
| 4 | Gong | A huge, dark, shimmering wash |
| 5 | PVC Pipe | Hollow, tubey flutter |
| 6 | Glass | Bright, glassy, long ring |
| 7 | Marble | Short stony "clink", pitched |
| 8 | Car Body Panel | Clanky metallic "bonk" |
| 9 | Leather | Dead, thumpy drum-skin thud |
| 10 | Wine Bottle | Hooty boom at ~110 Hz plus a glass clink |
| 11 | Piano String | A shimmering halo of strings ringing along |
| 12 | Guitar String | Six open strings humming along |
| 13 | Violin String | Nasal, woody sympathetic ring |
| 14 | Steel Handpan | Sweet, tuned, bell-like bloom in D minor |
| 15 | Toilet Roll Tube | Honky, boxy, talking through a tube |
| 16 | Aluminium Foil | Sizzly, crinkly, papery splash |
| 17 | Cling Film | Soft, rubbery, kazoo-like buzz |
| 18 | Corrugated Tin Roof | Rumbling, rattly, tinny |
| 19 | Metal Barrel | Boomy inside-an-oil-drum resonance |
| 20 | Bone | Dry, woody knock with a hollow core |

| Control | Does |
| --- | --- |
| **Mix** | Dry against wet; both full at 50%. |
| **Size** | Bigger is lower and rings longer. |
| **Decay** | Longer or shorter ring, the object unchanged. |
| **Brightness** | Highs ring longer (+) or die faster (−). |
| **Tuning** | Transposes the object, in semitones: for the strings, handpan and bottle. |
| **Pre-Delay** | A gap before the reverb. |
| **Drive** | How hard the material is hit. Above about 30% the fence and roof rattle, foil crackles, cling film buzzes, the gong and barrel shimmer. |
| **Width**, **Low Cut**, **High Cut**, **Output** | On the reverb. |

Changing Material, Size or Tuning rebuilds the object, so the tail starts
again; the other controls glide. All 20 are level-matched. **What's ringing** shows the material's
resonances, glowing as they sound.

![Reese Basser and Reverberator in the rack](guide/jsfx.png)

### Filter Drawer

**Draw a filter** (KallumS/Filter-Drawer): a curve of how loud each
frequency comes through, from 20 Hz on the left to 20 kHz on the right (an
octave the same width all the way), +24 dB at the top to −60 at the bottom,
0 dB in the middle leaving it as it was. Whatever you draw is what you hear,
as you draw it. Behind it the **spectrum**: what comes in as a grey
mountain, what goes out as a line; the status line names the note under the
pointer ("440 Hz (A4), −6.0 dB"). An audio effect (Add > Kalibre > Audio
Effects).

The **tools** are Photoshop's, with its keys: Move (V), Select (M; drag its right edge to spread or squeeze, its top edge to make it deeper or shallower), Pencil (N), Brush (B), Line (U), Eraser (E), Smooth (R), Smudge (Shift-R), and Photoshop's Dodge and Burn as Boost (O) and Cut (Shift-O). `[` and `]` change the brush's size, the number keys its strength; **Space** switches between the effect and the plain sound. Every stroke is one step of its own **Undo**.

**The menus**: File (Reset to Flat, Keep Curve in Library), Edit (Copy,
Paste into the selection, Flatten), Transform (Upside Down, Reverse, Up and
Down an Octave, Deeper, Shallower, Up and Down 3 dB, Center on 0 dB), Shape
(Smooth, Roughen, Steps as a graphic EQ, Ripple, Only Cuts, Only Boosts),
View. The library's curves: Flat, Low Cut, High Cut, Band Pass, Notch, Bass
Boost, Air, Tilt, Smile, Telephone, Next Door, three vowels, and your own
(**Mine**).

| Control | Does |
| --- | --- |
| **Amount** | How much of the curve: 100% as drawn, 50% half as deep, 200% twice, 0% none. |
| **Shift** | Moves the whole curve up or down in pitch, up to four octaves: automate it to sweep what you drew (a vowel becomes a talking wah). |
| **Mix** | The filtered sound against the plain sound. |
| **Output** | The level coming out. |
| **Natural / Linear** | Natural, like an analogue filter, the least delay (11 ms); Linear keeps every frequency's timing (96 ms at Normal, 181 at High, 352 at Highest), with a little pre-echo before sharp sounds. Changing to or from Linear, or its Quality, while playing makes a short silence. |
| **Quality** | Normal, High, Highest: a longer filter for finer detail in the bass. More work for the computer. |
| **Bypass** | The plain sound, to compare. |

> **In Kalibre:** its window has its own controls for its sliders, so
> REAPER's slider panel starts folded away above it: **Show Sliders (7)**
> opens it (each slider can be automated, MIDI-learned or modulated from
> either), and the song remembers which. Where its window says "REAPER makes
> up for" its delay, Kalibre does.

![Filter Drawer in the rack, flat, its sliders folded away](guide/filter-drawer.png)

*Tried in tests: flat, it leaves a sound exactly as it was, 512 samples
later, as it says. Its drawing is untried in Kalibre by hand.*

### EQ Drawer

**Draw an EQ** (KallumS/EQ-Drawer): pencil in the curve you want and, when
you let go, it finds the bands that make it (bells, shelves and cuts, as an
engineer would set them), then you can move any band by hand or automate
it. A hump gives one bell; a smile a low shelf, a dip and a high shelf; a
wall down to the floor at 60 Hz one steep low cut. The yellow line is what
you hear, a thin grey line what you drew where the bands can't follow; the
status line says how close ("Within 0.3 dB of your drawing on average"). An
audio effect.

Up to **twelve bands**, each a Bell, Low Shelf, High Shelf, Low Cut or High
Cut (12, 24 or 48 dB an octave), each with its type, frequency, gain and
width as sliders. **Bands** (8 to start) sets how many the fit may use.
With the **Bands** tool (A): drag a band's dot to move it, scroll over it to
widen it, double-click a dot to remove it or the canvas to add one; the
chosen band's settings show on the left.

The **tools** are Photoshop's, with its keys: Move (V), Select (M; drag its right edge to spread or squeeze, its top edge to make it deeper or shallower), Pencil (N), Brush (B), Line (U), Eraser (E), Smooth (R), Smudge (Shift-R), and Photoshop's Dodge and Burn as Boost (O) and Cut (Shift-O). `[` and `]` change the brush's size, the number keys its strength; **Space** switches between the effect and the plain sound. Every stroke is one step of its own **Undo**. Its menus add **Bands**: Fit Again (⌘F), Fewer Bands, More Bands,
Remove Band, Remove All Bands.

| Control | Does |
| --- | --- |
| **Amount** | How much of the boosts and cuts (the low and high cuts stay). |
| **Output** | The level coming out. |
| **Natural / Linear** | Natural: no delay, each band's shape kept true up to the top of the range (no oversampling). Linear: every frequency's timing kept, about 0.4 s of delay. |
| **Bypass** | The plain sound, exactly. |

With no bands, what comes out is exactly what went in; every change glides
over 10 ms, so drawing and automation never click.

> **In Kalibre:** its window has its own controls for its sliders, so
> REAPER's slider panel starts folded away above it: **Show Sliders (52)**
> opens it (each slider can be automated, MIDI-learned or modulated from
> either), and the song remembers which. Where its window says "REAPER makes
> up for" its delay, Kalibre does. Open, its 52 sliders (four a band)
> show eight at a time and scroll. 1.0.1 fits quick, rough drawings
> better: a band that hardly helps is taken back and the next goes
> elsewhere, so a jagged edge no longer uses up the bands (the UAT of 3
> December: a quickly drawn smile went from 3 bands, 2.3 dB away, to 7,
> 0.7 dB away). 1.0.2 makes a tall, narrow bell earn its place, as it was
> always meant to: where a broader one does nearly as well, the fit
> chooses it.

![EQ Drawer in the rack, flat, its sliders folded away](guide/eq-drawer.png)

*Tried in tests: flat, it leaves a sound exactly as it was, with no delay.
Its drawing and fitting are untried in Kalibre by hand.*

### Waveshape Drawer

**Draw a distortion** (KallumS/Waveshape-Drawer): a curve of what each level
coming in comes out as. Across is the level coming in (the bottom of the
wave at the left, silence in the middle, the top at the right), up is the
level going out; the diagonal is **Clean**. Flatter at the ends squashes
loud parts (saturation, clipping), folding back folds them (a wavefolder),
lifting the left half turns the bottom of the wave up (an octave up).
Behind it the levels coming in, and under it the **harmonics** a full-level
sine comes out with ("37% distortion: mostly odd harmonics"). An audio
effect.

The **tools** are Photoshop's, with its keys: Move (V), Select (M; drag its right edge to spread or squeeze, its top edge to make it deeper or shallower), Pencil (N), Brush (B), Line (U), Eraser (E), Smooth (R), Smudge (Shift-R), and Photoshop's Dodge and Burn as Louder (O) and Quieter (Shift-O). `[` and `]` change the brush's size, the number keys its strength; **Space** switches between the effect and the plain sound. Every stroke is one step of its own **Undo**. **Mirror** (on at first) copies what you
draw on one half to the other, upside down, for odd harmonics only (tape,
most saturation); off, each half its own way, for a tube's or a diode's
even ones.

**The library**: Clean, Soft Clip, Hard Clip, Tape, Tube, Fuzz, Wavefolder,
Octave Up, Half Wave, Bit Crush, Second Harmonic, Third Harmonic, Crossover,
Expander, Diode, Square, and your own.

| Control | Does |
| --- | --- |
| **Drive** | The level into the curve, −12 to +36 dB: further along it, more distortion. |
| **Bias** | Moves the level up or down, ±50%: even a symmetrical curve then adds octaves, as a tube. |
| **Mix** | The bent sound against the plain sound, in time. |
| **Output** | The level coming out. |
| **Oversampling** | Off, 2×, 4× (at first) or 8×: keeps the harmonics distortion makes above hearing from folding back as harsh tones. 1.4 ms of delay at 2×, 1.6 ms at 4× or 8×. |
| **Soft Clip Output** | Rounds off loud peaks toward full level (off at first). With Oversampling on, a loud and very high note can still go up to about 0.6 dB over it. |
| **Bypass** | The plain sound, to compare. |

> **In Kalibre:** its window has its own controls for its sliders, so
> REAPER's slider panel starts folded away above it: **Show Sliders (7)**
> opens it (each slider can be automated, MIDI-learned or modulated from
> either), and the song remembers which. Where its window says "REAPER makes
> up for" its delay, Kalibre does.

![Waveshape Drawer in the rack, Clean, its sliders folded away](guide/waveshape-drawer.png)

*Tried in tests: Clean, it leaves a sound as it was to −44 dB (its
oversampling filters' own small difference), 75 samples later, as it says.
Its drawing is untried in Kalibre by hand.*

### Audio Visualizer

**Twenty-five pictures that move with the music** (KallumS/Audio-Visualizer),
each drawn by code as the song plays. An audio effect that leaves the sound
alone, with no delay. Put it on a track, or on the master for the whole song.

| Kind | Visualizers |
| --- | --- |
| **Waves** | Oscilloscope, Twin Waves, Stereo Scope, Wave Ring, Ridgelines |
| **Spectrum** | Bars, Radial Bars, Waterfall, Mountains, Note Wheel |
| **Motion** | Fireworks, Fountain, Starfield, Rain, Constellation |
| **Shapes** | Tunnel, Kaleidoscope, Crystal, Spirograph, Flower |
| **Scenes** | City, Night Drive, Ocean, Lightning, Aurora |

| Control | Does |
| --- | --- |
| **Previous**, **Next**, **Surprise Me** | Another one; the arrow keys too. |
| **Full Picture** | Fills its window (F, or double-click the picture). |
| **Auto Level** | Quiet and loud music move the picture equally (on at first). |
| **Sensitivity**, **Smoothness**, **Motion** | How strongly it answers, how closely it follows, how fast it moves by itself. |
| **Color** | The theme's, Sunset, Ocean or Rainbow. |
| **Change Every** | Another one every 4, 8, 16 or 32 bars while the song plays. |

**View** has Reduce Motion and Text Size. No picture flashes the whole window.

> **In Kalibre:** its sliders start folded away, as the Drawers' do: **Show
> Sliders** opens them, to automate which picture shows and how it moves. It
> takes Kalibre's theme.

![Audio Visualizer in the rack](guide/audio-visualizer.png)

*Tried in tests: the sound comes out as it went in, the picture moves with it
and settles in silence. Not yet tried by hand on the Mac.*

### Legato Creator

**Legato for a sample library that hasn't got it**, made from the library's
own sound (KallumS/Legato-Creator). Without legato every note of a line
starts afresh, with its own bow scratch or tongued start, the old note
ringing on under it. Legato Creator joins them as a legato patch does: the
old note glides into the new one, the new note's attack is hidden, the
loudness carries across, and the old note stops ringing. The glide is the
end of the old note, cut into single cycles of its own waveform and laid
down at the new pitch, so it keeps the instrument's own colour.

It's two devices, one either side of the instrument:

```
[MIDI] → [Legato Creator MIDI] → [your instrument] → [Legato Creator] → out
```

**Legato Creator MIDI** goes before the instrument (Add > Kalibre > MIDI
Effects): it changes nothing, and hands your notes to **Legato Creator**,
after the instrument (Add > Kalibre > Audio Effects), which does the work.
They find each other by track: nothing to set. Its window says where the
notes are coming from (or, in red, that none are, and what to do), what it
has done ("Joined 12 notes. Left 3 alone: 2 in chords, 1 leap over 12
semitones"), and the last six seconds as grey bars, each join a yellow
line.

A note is joined when it makes a line: one note held (or just let go,
within *Gap allowed*), a different note, no more than *Largest leap* away.
**Chords, notes struck together, repeated notes, wider leaps and notes
after a rest are left exactly as the instrument plays them.** Fast runs
work.

| Setting | Does |
| --- | --- |
| **Transition time** | How long a change of note takes, 20 to 250 ms. 90 ms is a natural finger change on strings; shorter for runs and woodwinds. |
| **Style** | **Legato**: the pitch changes in the middle, like a finger or a slur. **Slide**: the whole way, two and a half times as long, an audible portamento. **By Velocity**: soft notes (under 64) slide, harder ones are quicker the harder you play. |
| **Attack hide** | How long the new note's own attack is covered, 30 to 300 ms. 100 ms suits most strings. |
| **Loudness dip** | How much quieter the middle of a change is, 0 to 6 dB. |
| **Old note cut** | How far the old note's ringing under the new one is taken down, 0 to 40 dB. |
| **Largest leap** | The widest interval joined, 1 to 24 semitones. |
| **Gap allowed** | How long after a note ends a new one still counts as joined, 0 to 250 ms. |

It looks 250 ms ahead, so its glide can start before the new note and land
on it. Kalibre plays the track that much earlier to make up for it, so it's
in time on playback and in exports; **played live through it you'll hear
it 250 ms late**: record first, or switch it off while you play. One line
per track (put divisi on tracks of their own); pitched, sustained
instruments only; it can't add the noise of a real slur, only the old
note's sound moved.

> **In Kalibre:** its settings are above its window, as REAPER shows them
> (Kalibre's other JSFX draw their own); each can be automated, MIDI-learned
> or modulated. The halves find each other through Kalibre telling each JSFX
> which track it's on, as REAPER's `get_host_placement` does, so a Legato
> Creator on the violins and another on the cellos each hear only their own
> track. Its window's "which REAPER makes up for on playback" is Kalibre,
> here.

![Legato Creator MIDI and Legato Creator in the rack (in a song your instrument goes between them)](guide/legato-creator.png)

*Tried in tests: a line on one track joined, nothing heard on another
track's pair. Not yet heard with a real library.*

### Transient Shuffler

Gives one sample the **attack of another**: A's body with B's attack, or the
other way round.

**Giving it samples:** drag a sound from the browser's **Sounds** tab (or a
file from the Finder) onto its window: let go over **row A** or **row B**
for that row, or anywhere else for the first empty one. Two files from the
Finder at once fill A and B. WAV, AIFF, FLAC, MP3 and Ogg, up to 16 seconds.

**Print** puts the result in the song: a new audio track under the device's
own, named for them both ("Hits Transient Shuffler"), the result as a clip
at the cursor, saved as 32-bit float WAV in the song's Audio folder. One
undo step.

| Control | Does |
| --- | --- |
| **Result** | *A with B's attack* or *B with A's attack* (keys 1 and 2). |
| **Attack length** | How much of the start comes from the attack sample. |
| **Find attack** | Measures where the attack ends and splices there (on to start with). Dragging the splice line turns it off. |
| **Crossfade** | How long the attack blends into the body. |
| **Attack trim** | The borrowed attack up or down. |
| **Attack blend** | How much of the attack is borrowed: 100% all of it, lower keeps more of the sample's own, 0% the sample as it was. |
| **Offset** | The attack up to 10 ms later or earlier against the body, on top of what Align phase did. |
| **Flip** | The attack upside down from how Align phase left it: keep whichever sounds fuller. |
| **Snap to zero crossings** | Moves the splice up to 5 ms so it can't click. |
| **Match level** | The borrowed attack's peak matched to the one it replaces. |
| **Align phase** | Shifts the body up to 2.5 ms so the splice adds up. |
| **Hit threshold** | How near its peak a sample must get for its hit to count. |
| **View** | *Attack* zooms in on the splice; *Whole*. |
| **Output** | The level of what plays. |

Play it with the Play buttons, by clicking a waveform, or with MIDI notes
(velocity sets the level). **Attack** and **Body** play one part of the
result alone, and its peak is shown beside **Result**. Keys in its window: Space plays the result, A and
B play the samples, Esc stops.

**What differs in Kalibre:** nothing in its code: it's version 1.4, a plain
copy. Its Theme and Fades aren't in its Options menu, as Kalibre's own are
used (0210).

*Tried: drag from the Sounds tab and Print, in the tests. 1.4's new controls
haven't been heard in Kalibre yet. Not yet on your Mac, nor dropping from the Finder there.*

### Container

Up to eight plug-ins in a row, each on a **band** of frequencies, the **mid**
or the **sides**, with **On**, **S** (solo), **Volume** and **Pan**, and
**Match Loudness**. See the [User Guide](USER-GUIDE.md#the-container).

### Multiband

The spectrum in **2, 3 or 4 bands** (the buttons along its top), with up to
**four plug-ins on each band**, one after another (0126).

- **The picture** shows the sound coming in, and the bands. **Drag a
  crossover** (the handles between bands) to grow one band and shrink the
  next; they never pass one another (a third of an octave apart at least).
- **Each band**: its name and range, **On** (its plug-ins, or passed by),
  **S** (solo), its **volume** (double-click for 0 dB), and its plug-ins:
  **Add Plug-in…**; click a plug-in to open its window (a window of its own);
  right-click for Show Its Window, Replace…, Remove.
- Split as multiband processors split (Linkwitz-Riley, 24 dB an octave): the
  bands add back up to every frequency as loud as it was. With nothing in it,
  the sound isn't split at all and passes untouched. A band's plug-ins' delay
  holds the other bands back to meet it.

![The Multiband: four bands, plug-ins on two](guide/multiband.png)

### Stereo Split

The sound split by **where it sits between the speakers**, with up to **four
plug-ins on each part**, one after another (0127). Two splits, the buttons
along its top:

- **Left, Middle, Right**: each frequency goes to the part it sits in, by how
  loud it is on each side: left of the **left edge**, between the edges, or
  right of the **right edge**. **Drag an edge** (its handle on the picture) to
  move it; they never pass one another, and each is soft, so a sound moving
  across it fades from one part to the next. In this split the device delays
  the sound by 2048 samples (about 43 ms at 48 kHz), always, and Kalibre
  lines everything else up with it.
- **Middle and Sides**: what both sides share, and what differs between them.
  No delay. Middle's plug-ins are the same ones in both splits.

- **The picture** is a vectorscope: the middle straight up, left and right on
  the diagonals, louder further out. The grey dots are the sound itself;
  sound out of phase spreads out to the sides. The coloured dots are its
  frequencies, from low (rose) to high (violet), each where it sits. The
  parts are shaded behind.
- **Each part**: its name and range, **On** (its plug-ins, or passed by),
  **S** (solo), its **volume** (double-click for 0 dB), and its plug-ins:
  **Add Plug-in…**; click a plug-in to open its window (a window of its own);
  right-click for Show Its Window, Replace…, Remove.
- With nothing in it the sound passes untouched. A part's plug-ins' delay
  holds the other parts back to meet it.

![Stereo Split: Left, Middle, Right, with plug-ins on two parts](guide/stereo-split.png)

![Stereo Split: Middle and Sides](guide/stereo-split-sides.png)

### Hardware Insert

Outboard gear in the chain: the sound goes out of two of your interface's
outputs and comes back from two inputs.

| Control | Does |
| --- | --- |
| **Send to Outputs** | Which outputs. |
| **Return from Inputs** | Which inputs. |
| **Round Trip (samples)** | The gear's delay, measured with **Ping**, so delay compensation lines everything up. |
| **Return Gain** | |

Exports can't use hardware: in an export, the insert passes the sound
through.

### Notepad

A page to type notes into: lyrics, what's left to do, how a sound was made.
They're **saved with the project** and there when you open it again. The sound
passes through untouched (0216).

- **Click the page and type.** Return starts a new line, long lines wrap, and
  the page scrolls when it's full. The usual keys work: choose, cut, copy,
  paste, and undo and redo of the typing.
- While you're typing, every key is the page's (Space is a space, not Play).
  **Escape**, or a click elsewhere, gives the keys back to Kalibre.
- **⧉** opens it in a window of its own; drag its corner for more room.
- The notes go with a copy of the track, a preset and a track preset too.

![Notepad in the rack](guide/notepad.png)

---

## MIDI Effects

### Midi Evolver

**Turns a held chord into music that moves.** Hold some keys and the chord
grows: a bass comes in, then a pad whose inner voices drift, then repeated
notes, a looping arpeggio and high sparkling notes, one after another, for as
long as you hold. Let go and it stops; hold again and it's a new variation.
It plays whatever instrument comes after it.

Put it **before** an instrument, and arm the track (or switch its monitoring
on) so your keys reach it. Hold a chord: **Motion** shows the last two bars
(notes sounding now in yellow), and **Energy** where you are on the curve.

| Control | Does |
| --- | --- |
| **Shape** | *Build* grows then keeps evolving; *Swell* grows and falls back, again and again; *Fade* starts full and thins; *Wander* rises and falls unpredictably. |
| **Pace** | How many bars the evolution takes. |
| **Change** | How much the patterns change as they go round. |
| **Start**, **Peak** | How much is going on at once, and how far it grows. |
| **Feel** | How far timing and loudness wander. |
| **Variation** | *New Each Time*, or *Locked* to play one again (its number is shown). |

**The layers**, each on or off with its own **Channel**, **Octave** and
**Level** (so the bass can go to the cellos and the arpeggio to a harp):
**Bass**, **Pad**, **Pulse**, **Arpeggio** (5 to 7 notes against a bar of 4,
so it drifts), **Sparkle**. Every note is one you hold, or a colour tone a
whole tone above one that never clashes.

**MIDI**: *Keys From* (a channel), *Held Keys* (Muted, or Played too),
*Sustain Pedal* (Holds Keys or Ignored), *Dynamics* (also send the energy as
CC1, CC11 or both, for libraries that swell with the mod wheel), *Panic*.

> **In Kalibre:** to keep what it plays, **right-click the track's arm button**
> (arm for MIDI) and record: what Midi Evolver plays is recorded as a MIDI
> clip. Its own **Drag Out…** and **Insert** buttons need a REAPER helper
> script and don't work in Kalibre, so **Insert On** and **Place Take**, which
> say where Insert puts a take, do nothing here.

### Midular

A **MIDI sampler**: it treats a MIDI phrase the way a sampler treats audio.
Load a phrase, map it across the keyboard, and shape it with a filter, an
envelope, warping and looping, all on notes. It plays the instrument after it.

**Loading a phrase:** choose a MIDI clip in the arrangement, then the device's
**…** menu > **Load the Chosen MIDI Clip** (Midular's own importer runs
unchanged). Several clips become one phrase; markers inside come along. The
phrase is saved in the song (*In Project*). Click the phrase name in its
header to pick a saved phrase file instead (a demo phrase is there).

| Mode | Behaviour |
| --- | --- |
| **Classic** | Each held key plays the phrase, looping while held; keys transpose. |
| **One-Shot** | One trigger plays it through; Retrigger is Restart, Ignore or Legato. |
| **Slice** | The phrase chopped, a slice a key from *Map Root* up. Cuts by Divisions, Beats, Onsets (with Sensitivity), Pitch Changes or Manual Markers (Command-click its roll to add, right-click to remove). |
| **Granular** | Up to 256 grains reading small windows of the phrase: Grains, Size, Spread (Even, Random, Cloud), Motion, Spray, Direction, Pitch Spread, Density. |

**Note filter** (removes notes, not frequencies): low-pass, high-pass,
band-pass, notch; Cutoff is a note; Slope, Width, Resonance, Key Tracking,
Threshold. **Amp envelope**: ADSR on velocity, with Curve and Amount.
**Warping**: Free, Sync to the song, or Fixed Length; Speed; Start Mode;
Trigger Quantize. **Looping**: Region and Loop start and length, Forward,
Reverse or Ping-Pong, Loop Count, Reverse.

Its tabs: Play, Warp and Loop, Amp and Filter, Slice and Granular. Knobs:
drag, ⌘ for fine, double-click to reset. Enable **MIDI Thru** to pass the
triggering notes on too. The sustain pedal holds its voices and isn't passed
on.

*Untried on your Mac yet.*

### MIDI Production Center

An **MPC-style 16-pad sampler** whose samples are MIDI. Load a phrase, chop
it, put the slices on pads and play them, with effects that work on the notes.

1. **Get a phrase in**: choose a MIDI clip, then its own **Load Item** button
   (or the device's **…** menu > **Load the Chosen MIDI Clip**). Or put MIDI
   on its own track, click **Sample**, play the song and stop: everything that
   arrived is recorded.
2. **Chop it**: *Transient* (with Sensitivity), *Grid*, *Equal* or *Markers*
   (double-click to add, drag to move, right-click to delete).
3. **Transfer to Pads**: fills the bank you're looking at, in order. The
   button lights red when the chops have changed since.
4. **Play the pads**: click them (higher up the pad is louder), play them from
   a keyboard, or write notes: bank A is notes 36-51, then B, C and D upwards.
5. **Shape it** on the PAD and FX pages.

**PAD page**: Slice, Trigger Note (Learn), Play Mode (One Shot, Gate, Loop
Hold, Loop Toggle), Poly, Choke Group, Transpose, Tape Speed, Stretch, Fit To,
Reverse, Send to FX, Level, Velocity Sensitivity, Output Channel. Right-click
a pad to copy, paste, reset, play the whole phrase or empty it. Drag a slice
onto a pad.

**FX page**, in order: **Filter** (removes notes above or below), **EQ**
(velocity by register), **Compressor** (on velocity, pitch or timing),
**Delay** (repeats, in time, each optionally transposed), **Stutter**
(beat-repeat), **Pitch Correction** (to a key and scale).

**Setup page**: Time Mode, Swing, Pitch Axis (Absolute, or Relative to each
pad's range), Thru Other Notes, output channel, level.

**No sound?** Its three lights: **Audio** (running), **In** (MIDI arriving),
**Out** (notes sent). An empty pad shows "-": click Transfer to Pads. An
instrument must come after it on the same track.

*Untried on your Mac yet. Kalibre has MIDI Production Center 1.4. Its 1.5 adds
Export, which makes a MIDI clip of what you just played: Kalibre can't do that
yet.*

### AutoCC

**Plays your CC curves for you**, so both hands stay on the keys. Hold a key
and AutoCC draws the arc a player would: a rise, a sustain while you hold,
and a fall when you let go, on up to seven CC lanes at once, into the
instrument after it (an orchestral library, usually). Its numbers are fitted
to Lorne Balfe's own mock-ups.

Put it **before** the instrument, and arm the track (or switch its
monitoring on) so your keys reach it.

```
[MIDI keyboard] → [AutoCC] → [Kontakt / Spitfire / VSL / …]
```

**The lanes**: four fixed, always the same numbers: **CC1** (dynamics,
the mod wheel), **CC11** (expression), **CC7** (volume, held at 94) and
**CC21** (vibrato or aux, held at 92); and three of your own (lanes 5 to 7),
any CC number, blank until you draw them. A lane's box turns it off: its
floor is sent once, then the CC is yours to write by hand.

**Presets**: **Default**, **Strings** (85 to 116 over 2.2 s, keeps
swelling), **Brass** (starts at 102, blooms almost at once, eases back),
**Woodwinds** (46 to 63 within a second). They rewrite only the four fixed
lanes. Touching anything makes it **Custom**.

**A lane's fields**: Floor, Peak, Sustain, Velocity (how much velocity
scales the peak), Rise, Settle, Fall (in ms), Rise Shape and Fall Shape.
Drag a field up or down (⌘ for fine). **Draw** inside the Rise or Fall band
of the envelope to shape it by hand; **Reset Curves** undoes the drawing,
**Copy Shape to All** puts this lane's shape on every lane. Its own **Undo**
and **Redo** (32 steps) cover its window.

**Global**: **Mode** (*Gated* follows the key; *One-Shot* plays the whole
arc however briefly you touch the key, held for **Hold**; *ADR* with no
sustain), **Trigger** (*Legato*: a note within 0.4 s of the last carries the
line on; *Retrigger*: every note starts again, from where it is), **Depth**,
**Time**, **Dynamic** (where CC1 and CC11 start; automate it to shape a
phrase), **MIDI In**, **CC Out**, **Pedal** (the sustain pedal holds the
arc), **MIDI Thru** (leave on: it passes your notes to the instrument),
**Rate**, **Engine**. **Panic / Reset** sends every lane back to its floor.

> **In Kalibre:** arm the track for MIDI (right-click its arm button) and
> record: the notes and AutoCC's curves are recorded into the clip together.
> To hear that clip without AutoCC adding the curves again, switch AutoCC
> off (⏻); or arm for MIDI Input (Shift-right-click), which records only your
> keys and lets AutoCC play them each time. Presets are kept with the song
> (save the device's own with **Presets** in the rack); REAPER's preset menu
> isn't there. The piano roll's **Auto** button is AutoCC too, drawing the
> lanes into a clip already written.

![AutoCC in the rack before Kalibre Synth, a key held: CC1 at 107 on its way up](guide/autocc.png)

*Untried on your Mac yet, and with a real library.*

### Note Splitter

A chord's notes, top to bottom, each to another track. See the
[User Guide](USER-GUIDE.md#the-note-splitter).

### ScaleView

Shows the **scale** as twelve circles (five above for the black keys, seven
below for the white) with its notes lit, spelt for the key (C♯ major reads
C♯ D♯ E♯ F♯ G♯ A♯ B♯). Notes you play are ringed, and the label names the
**chord you're holding**: `Cmin7`, `Bsus2`, `C/E`, inversions as slash chords,
extensions and alterations named (`C13b9`, `C7b5#9`). It sees every note on
its track, clips included. The sound is unchanged.

It follows what's **sounding**: notes the sustain pedal holds stay ringed and
named until it lifts. The name waits a moment for your fingers to land, so a
chord isn't misnamed on the way; the rings appear at once.

| Click | Does |
| --- | --- |
| Click | The scale list: a root under a scale type (16 scales, 18 spelt roots). |
| Right-click | Choose a Random Scale, note names on or off, Simplify Note Names (plain sharps), the highlight colour. |

Put it before the instrument, where the notes are. **In Kalibre**, a new
ScaleView starts on the song's scale (the top bar's **Scale**); after that it
keeps its own. Its menus are the Mac's own, as Kalibre's other menus, rather than
ScaleView's dark ones; on Windows its words are in Kalibre's font, not Segoe
UI (Kalibre's own copy since stage 6, which builds without JUCE).

---

## Ideas and Reference

These four, and Orchestration Helper, are the family's REAPER scripts, run
unchanged in Kalibre with its own way of putting their music into the song:

| Their button | In Kalibre |
| --- | --- |
| **Insert at Cursor** | The block goes on **the device's own track, at the playhead**, as a MIDI clip; one undo step. |
| **Insert on New Tracks** | A new track per part or instrument, named for it, under the device's track. |
| **Audition** | Plays through the device's MIDI out, so the **instrument after it** sounds it. |
| **Play with the Song** (Good Idea: *Play with REAPER*) | Plays the block over and over while the song plays, lined up with its bars. |
| **Export MIDI File** | A `.mid` file in **Music/(the tool's name)**. |

There's no dragging out: the clip is put in place directly. A few words in
their windows are still REAPER's.

### Good Idea

**Ideas for starting a track.** Press **New Idea** and get a short motif, a
phrase, 8 to 16 bars of melody, chords and bass in your key, or a drum groove
with fills. Nothing is a stored clip: every idea is calculated from the rules
of rhythm, harmony, melody and form, and every idea has a **number**: the same
number with the same settings is always the same idea, so you can write it
down, or change the key and keep the tune.

**Four kinds**: **Motif** (1-4 bar hook), **Phrase** (1-4 bars: Melody,
Chords or Both), **Measure** (8, 12 or 16 bars in a form: Period, Sentence,
Song AABA, Loop, hybrids, Ternary, Extended), **Drums** (1-16 bars of groove
with fills, General MIDI on channel 10).

**The settings** (each a row of buttons; **Any** rolls it afresh each idea;
every step but the first is folded, click its name to open it):

1. **Idea**: kind, bars, content.
2. **Key**: key note and scale (16 scales); **Borrowed** and **Applied**
   chords (Off, Rare, Common).
3. **Feel**: pace (Calm, Flowing, Busy), groove (Straight, Syncopated,
   Tresillo, Habanera, Clave, 3+3+3+3+2+2), figures (Plain, Dotted, Triplets,
   Mixed), push and pull (chords early or laid back), **Swing** (0-100%,
   kept).
4. **Melody**: contour (Arch, Rise, Fall, Wave, Valley), register,
   **Tension** (suspensions, appoggiaturas), **Second voice** (thirds or
   sixths under the tune).
5. **Chords**: colour (Triads, Sevenths, Mixed), flavours (sus, add, 6ths…),
   chord pace (0.5 to 4 a bar), style (Block, Pulse, Broken, Pedal, Offbeat,
   Fill), voicing (Close, Open, Drop 2/3/2&4, Shell, Rootless, Power, Drop 4),
   inversions.
6. **Arrangement** (Measure): bass (Held, Pulse, Moving), key change (None,
   Step Up, Half Step Up, Truck Driver).
7. **Drums**: beat (Backbeat, Half-Time, Four on the Floor, Breakbeat,
   Reggaeton), fills, cymbal (Hats or Ride), ghost notes.

**Using it**: **New Idea**; **<** and **>** step through ideas made; type an
**Idea number** to go to one; **Keep** turns every Any into what this idea
rolled, so the next idea changes only the music; **Play New Ideas** auditions
each as it's made; click the roll to play from there. Chord marks: **^**
pushed, **_** pulled, **>** applied, **\*** borrowed (a line says from where).
**Velocity**: Shaped, Flat or Accents. **Layout** (a Measure): Tracks or One
Item.

In Kalibre, **Insert at Cursor** puts the idea on the device's track at the
playhead (a Measure laid out on Tracks: a track per part); drums keep channel
10. The drum grid's **Random** button uses Good Idea's engine too.

### Starting Blocks

A catalogue of the **smallest useful pieces of music**: chords, arpeggios,
runs, melodic steps, leaps and held notes, picked by key, scale and degree.

1. **Key**, **Scale**, then the **Scale Degree** (Roman numerals, cased for
   the chord the scale builds there: vii°, III).
2. **Chord**, **Arpeggio**, **Run** or **Melody**: only that block's options
   are shown. Arpeggios use the chord set in the Chord tab.
3. Lengths: chords in bars (a quarter to eight); arpeggios and runs in bars
   or **repeats**. A chord can be **chopped** (1/64 to 1/1). Every block can
   be straight, triplet or dotted. A melody can **sustain** one note.
4. An arpeggio's or a run's **Random** order stays as it is, whatever else you
   change, until you click **Shuffle** beside it. It's saved with the song.

78 named chords (with the Tristan chord voiced as in the prelude). Every
note leaves at velocity 100.

![Starting Blocks in the rack](guide/starting-blocks.png)

### Starting Blocks Notation

Starting Blocks with the piano roll replaced by **notation**: the same blocks,
read on a staff. The key signature is chosen to leave the fewest accidentals;
a block above middle C is on a treble staff, below on a bass staff, across it
on both. **Light Page** turns the paper white. While a block auditions, the
note sounding is lit.

![Starting Blocks Notation in the rack](guide/starting-blocks-notation.png)

### Midi Catalogue

A catalogue of **phrases** (rhythms, melodies and harmony) written for your
scale, your chords and the instrument you're writing for. Nothing is random:
every entry is calculated and checked as a player or harmony teacher would:
in the instrument's range, playable at your tempo, on the chords, voice-led
without parallel fifths. What fails is left out, and it says why.

The window is four steps:

1. **Scale**.
2. **Chords**: up to eight, as buttons (I, V7, vi, IVmaj7). Click one to
   change it (its root and 87 chords in families: Diatonic, Triads, 6ths &
   7ths, Extended, Altered, Sus & Add, Quartal, Named). **+**, **−**, and
   **Start Again From** a common progression.
3. **Instrument**: Strings, Woodwind, Brass, Percussion, Keys and Harp, or
   **Sections** (Strings, Woodwinds, Brass, Four Horns: the harmony spread a
   voice a part, inserted as a track per instrument). Register: low, middle,
   high.
4. **Catalogue**: **Rhythm** (Ostinato, Pulse, Syncopation, Gallop, Tresillo,
   Hemiola, Polyrhythm, Arpeggio, Repeated Note, Alberti, Broken Chord),
   **Melody** (Ascending, Descending, Arch, Wave, Sequence, Call and
   Response, Repetition, Development), **Harmony** (Triadic, Quartal,
   Cluster, Pedal, Arpeggiated, Contrary Motion). **Density**: sparse, medium,
   busy.

**Shape It**: Transform (inversion, retrograde, both, half or double speed),
Repeats (1, 2, 4), Velocity (flat 100, or Accents at 115). The tempo and time
signature are read from your song.

![Midi Catalogue in the rack](guide/midi-catalogue.png)

### Orchestration Helper

An **orchestration encyclopaedia** beside the track: 123 entries and 1,520
cited items. Type an instrument (`trombone`, `cor anglais`), a section
(`string section`), a composer (`Bernard Herrmann`, `Bach`) or a mood
(`mysterious`, `luminous`) and get the doublings, pairings and combinations
the standard literature agrees on, each with its source.

- Searching knows aliases (`tbn`, `kettledrums`, `french horn`), reads the
  text when no name matches and says where it found the match, and forgives
  spelling.
- **Comparing two instruments**: type `flute vs oboe` or
  `compare oboe with clarinet`, or click **Compare With…** on an instrument's page, for
  every cited item that names the two together.
- **Favourites**: ⌘D (Ctrl+D on Windows and Linux), or the button on the page,
  adds the page or takes it off. They're listed on the Index with **Recent**,
  the last eight pages you stayed on. Both are the same in every song. A window
  already open shows a favourite added in another one once it's closed and
  opened again, and the other's recent pages once its song is opened again.
- A citation marked **Pending** is from a source not yet read in full.
- The **Index** opens twelve families: Strings, Woodwind, Brass, Percussion,
  Plucked, Voices, Combining, Craft, Character, Reference, Composers, Film
  Composers.
- **Composers**: 36 concert and 13 film composers, each answering "what did
  they put together for this sound?"; instrument pages list the composers
  noted for them.
- Buttons along the top: **Back**, **Options** (Text Size, Theme, Fades),
  **Help**, **Index**, **Sources**. Click any name or *See also* link to go there.
- Keys: ↑ / ↓ move through the matches, Return opens one, Esc clears the
  search, ⌥← goes back, F1 is Help; scroll, Page Up and Page Down.

![Orchestration Helper, after searching for trombone](guide/orchestration-helper.png)

All the sound passes through it untouched.

---

## Not working in Kalibre yet

| Device | What | Instead |
| --- | --- | --- |
| Midi Evolver | **Drag Out…**, **Insert** (and its **Insert On** and **Place Take**) | Arm the track for MIDI (right-click its arm button) and record. |
| Good Idea, Starting Blocks, Midi Catalogue | Dragging a block out; **Choose Folder…** | Insert at Cursor; exports go to Music/(the tool's name). |

*Where these devices come from: Good Idea, Midi Evolver, Transient Shuffler,
Reese Basser, Reverberator, Instrument Creator, Midular, MIDI Production
Center, AutoCC, Starting Blocks, Starting Blocks Notation, Midi Catalogue,
Orchestration Helper, Instant Virtual Instrument, ScaleView and Trombolese,
each in its own repository under KallumS on GitHub, with the full story of
how it works. [UPDATING-ENGINES.md](UPDATING-ENGINES.md) brings them up to
date.*
