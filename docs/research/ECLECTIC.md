# ECLECTIC: ideas for Kalibre

ECLECTIC is Orchestral Tools' DAW for film, TV and game composers (macOS
and Windows, Flow and Pro editions). Its manual, the ECLECTIC Help Center,
is at <https://api.orchestral.tools/eclectic-helpdesk/#/>: 161 pages in 12
sections, all read on 9 December 2026. Its features page,
<https://www.orchestraltools.com/eclectic/full-fledged-daw/features>, adds
a few the manual says little about; they're here too.

This page is in our own words: what ECLECTIC does that Kalibre could take,
and how it would fit what Kalibre already has. The manual itself is
Orchestral Tools' and isn't copied here (this repository is public); every
page is linked at the end.

What sets ECLECTIC apart, by its own account: notes live on the track with
no MIDI clips; a piano sketch is split into voices and given to
instruments; the phrasing picks the articulation; a model quantises to the
rhythm meant; huge templates load once (or on a second computer) and every
cue plays through them; plug-ins can't crash the project; cloud "AI
performance" renders paid from a wallet.

## What's been built (9 December 2026)

In Kalibre's way, each with its decision record:

| Idea | Built as |
| --- | --- |
| 2. Half Time Record, 3. Quick Sample Record | Transport > Record at Half Speed, Quick Sample Record (0166) |
| 6. Chord functions on notes, 7. Note colours | View > Chord Tones on Notes, Note Colours (0157) |
| 8. Playable ranges | Track > Playable Range…, dimmed keys (0157) |
| 12. Dynamics drawn as markings | The CC1 lane's Show as Dynamics, into MusicXML (0159) |
| 13. Notation-clean MusicXML | A cleaned score on export (0160) |
| 14. See who plays a note, 24. Carry on in the same combination | Doublers outlined; Track > Carry On in the Same Combination (0157) |
| 15. Small note tools | Octave doubling, Remove Duplicate Notes, Rename the Chosen Tracks…, Duplicate Several Times… (0157) |
| 17. A library database | Remember This Library's Settings…, shared and imported (0164) |
| 18. Effects on the timeline | FX tracks: their clips put their effects on the whole mix while they last, with fades and crossfades (0172) |
| 27. Harmony track | Chords typed on the chord lane, revoiced (0158) |
| 29. Scale runs as one object | Edit > Runs (0161), and drawn with the piano roll's Run tool (0171) |
| 35. Track presets, 36. Tidy by name | Track presets; Tidy by Name (0162, 0163) |
| 38. AI agents rebuild a template | `build_template` and its tools (0168) |
| 40. Export queue | File > Export Queue…: stems that add up, seamless loops (0165) |
| 16. Automatic articulations (in part) | The piano roll's By Length: articulations picked by note length, legato for a line (0179) |
| 45. Templates that stay loaded (in part) | Loading and freezing as needed, Keep Loaded (0167, 0170) |

A UAT song made with them: `docs/uat/2026-12-09` (0169).

## The ideas, best fits first

Each: what it is in ECLECTIC, then what Kalibre has and what it would take.

### 1. Quick wins: small, and on things Kalibre has

1. **Quantise that never forgets.** Every note keeps where it was played
   as well as where the grid wants it, and an **Amount** (0 to 100%) sets
   how far it goes; Quantise +10% and -10%, and **Reset Quantise** back to
   the playing, at any time. A passage can have its own grid (eighth-note
   triplets in a part in sixteenths). *Kalibre quantises; this makes it
   reversible and partial, the note keeping its played time beside it.*
2. **Half Time Record.** The song plays at half speed while you record;
   the notes land at full speed, on the beat. For fast runs. *Small:
   recording already knows the song's position; scale it by two.*
3. **Quick Sample Record.** Play an instrument and get its sound as audio,
   not MIDI (keeps a patch's randomness; a sample for later). *Kalibre has
   Bounce in Place and the Summing track; this is "arm for audio from the
   instrument" while playing.*
4. **Command palette.** One key opens a box: type a few letters, run any
   command or Lua script; right-click to give it a key; **shorthands**
   (type `fp` for Follow Playhead). Its names are the ones Lua, OSC and AI
   agents use. *Kalibre has every command in its key list (0110) and Lua
   (0019); the palette is a window over them.*
5. **Undo History you can hover.** Rest the pointer on a step and the song
   shows itself as it was there; click to go. Steps that load or unload
   instruments are marked, and hovering stops before them. A lost
   selection is undoable too. *Kalibre has an undo history; add the
   preview.*
6. **Chord functions on notes.** A small badge on each note: R, 3, 5, 7,
   9... in the chord heard there. *Kalibre already knows chords (chord
   lane, Detect Chords, Select by degree, 0071, 0075).*
7. **Note colours by velocity or by pitch class.** Blue to red by
   velocity; every C one colour. *A drawing choice; colours from
   `Theme.h`.*
8. **Playable ranges.** The piano roll's keyboard dims the keys an
   instrument can't play; optionally a note drawn outside moves to the
   nearest it can. *A range per track, set by hand or known from the
   track's name (Flute, Violas); Orchestration Helper's knowledge of
   instruments could supply them.*
9. **Bypass high-latency plug-ins while playing in.** On the track you're
   playing live, plug-ins over a threshold (3 to 100 ms) are skipped.
   *Kalibre knows each plug-in's latency (PDC, 0016).*
10. **Auto colour by name.** Rules ("contains Viol" → this colour), the
    last added winning.
11. **Show only tracks playing here.** A filter for the track list: tracks
    with something at the playhead, or in the loop; live or as a snapshot.
12. **Dynamics drawn as markings.** A CC1 lane shown as pp to ff and
    hairpins instead of a curve, with a per-track curve for how values map
    to markings; MusicXML export writes them. *Kalibre's MusicXML says
    markings aren't carried (0057): this would carry them.*
13. **Notation-clean MusicXML.** A quantise pass as the MusicXML is
    written, so the score reads as meant while the song keeps its feel.
    *Kalibre's export writes triplets as 1/32s (0057); this fixes that.*
14. **See who plays a note.** Hover a note and every track playing the
    same note there lights up: in a layered orchestra, who's doubling it.
15. **Small note tools.** Double at the octave; remove duplicate notes;
    name a batch of tracks (Horn 1 to 4) and duplicate several at once.

### 2. Bigger, and a good fit

16. **Automatic articulations.** Play, and the phrasing picks the patch:
    short notes staccato, touching notes legato, held notes sustain. Each
    articulation in the map gets a **length range** and a legato flag; the
    keyswitch goes out just before the note when it changes. Spiccato only
    for repeated notes on one key; the sustain pedal counts. Your own
    choice on a note wins; **Generate Articulations** writes the picks down.
    *Kalibre has articulation maps, the Articulation Manager and Legato
    Creator; add length ranges to a map and a "pick by length" switch per
    track.*
17. **A library database.** Settings for each sample library, kept by
    its users: articulation maps complete enough for automatic
    articulations, and its (negative) track delay, applied when the
    instrument loads. *Kalibre has the Articulation Manager and track
    delay; a file of settings by plug-in and patch name, applied on load,
    and shared.*
18. **Effects on the timeline.** An effect lane under a track: a region
    with its own plug-in runs only there, fading in and out as wet/dry
    (five fade curves); outside, the track is dry. Type "rev" in the lane
    to add one. Two reverb regions can sound different. *Like a clip's
    offline effects (0026), but live and on the track.*
19. **Parallel effect chains with a blend.** A track holds several whole
    chains; dots to switch; drag between two to blend, automatable; a new
    chain starts silent; Cross-feed makes them feed each other. *Kalibre's
    X/Y Morph blends four plug-ins and the Container holds eight; this is
    the same on any track's whole chain, with one automatable Blend.*
20. **Rolling Sampler.** Always listening to the master: the last 60
    seconds, silence skipped, shown as a scrolling waveform; drag a part
    onto the arrangement or out to the Finder. *Kalibre's Capture Audio
    keeps an armed or monitored track's input (0017); this keeps what you
    heard, from anywhere.*
21. **Inline Sampler.** Any audio clip becomes playable: C3 as recorded,
    other keys tape-transposed; recorded as pitched audio clips, one track
    a voice. *Kalibre Sampler exists; this skips loading it.*
22. **Live orchestration ("Note Sampler").** Capture a bar of the whole
    orchestra, then hold new chords: every part follows the harmony,
    keeping its rhythm and line (modes: keep the contour, chord tones
    only, rhythm only). Record writes the notes to their tracks.
23. **Live divisi.** Choose tracks (Violins I, II, Violas, Celli) and
    play chords on one keyboard: each voice goes to its own track as you
    play, a rolled chord still landing right (it waits 50 ms); a
    **Write Through** track records the chords whole; after recording the
    take is split again more carefully. *Kalibre's Note Splitter (0083)
    splits live; this records onto each track and keeps the whole too.*
24. **Carry on in the same combination.** Choose a note and the tracks
    playing it become the ones you record on, so the next phrase is
    played by the same doubling.
25. **Sketch tracks.** A piano part drives the orchestra live: its voices
    (up to 16, found by itself) are given to instruments, and the
    orchestral notes stay linked until **Bake**. Slack sliders let the
    orchestra stray in time and velocity. *Kalibre's Explode Chords to
    Tracks and Note Splitter do this once or live; Sketch keeps it linked
    and editable from the piano part.*
26. **Voices and voicings.** Select a passage, numbered pills mark each
    voice; click to select one, drag a note into another voice. A
    **Voicing Editor**: root, order of the chord tones, invert up and
    down, shuffle, reduce or expand doublings, open or close. *Kalibre's
    Select menu has top and bottom notes and chord degrees (0075).*
27. **Harmony track.** A track of chord regions for the whole song,
    heard by itself but typed over where you know better ("Cm",
    "Bbsus4"); a typed chord is never overwritten. Select regions to
    invert, shuffle, open up, or smooth the voice leading across them.
    *Kalibre's chord lane shows detected chords; make it editable and let
    it revoice.*
28. **Musical colours.** Save a set of instruments that double a line (or
    a voicing, or a captured orchestration) in a palette; paint it onto
    notes with a rectangle; a "pipette" takes it from a note. Applying
    one makes the tracks it needs and loads their instruments. Ostinatos,
    gestures and whole bars can be kept too: a palette of your own style.
29. **Scale runs as one object.** Drag a diagonal line and it fills with
    the notes of the scale; double-click for its editor: scale (whole
    tone too), root, which keys, a velocity shape (Cresc., Dim., Swell).
    Glissandi as well, and runs that follow the harmony around them. Turn a recorded
    flourish into a run, or a run back into notes. *Uses Kalibre's scale
    (0015).*
30. **A CC1 curve written for chosen notes.** Select a phrase, get a
    musical modulation curve, per instrument by track name; a track can do
    it for every take, or add detail on top of what you played. *Kalibre's
    AutoCC writes curves as you play; this runs it after the fact over
    chosen notes.*
31. **Brass intonation.** A small pitch curve (at most 10 cents) on horn,
    trumpet, trombone and tuba tracks, like a player's tuning; an Amount
    slider. *Trombolese's model knows brass; a simpler random drift would
    do much of it.*
32. **Recording automation, gentler.** A plug-in or fader ride records only
    where you moved it, each new take blending into the old curve at both
    ends with a handle for the blend; a take waits for **Commit**. **Loop
    Automation**: in a loop, a touch sets one flat value across it, to find
    a level. A **transform frame** around chosen points: scale towards an
    edge, fade the first values in (a flat entry into a crescendo). The
    same for controller lanes: a recorded mod-wheel curve shown as its
    peaks and valleys, dragged with its detail kept; an overdub blended in
    at both ends.
33. **Modulators: Key Tracker, Note Envelope, Macro.** Where the key sits
    between two keys; an envelope started by notes (velocity-scaled); one
    MIDI controller driving several knobs. *Kalibre has LFO, ADSR, the
    envelope follower, wavetables, Random Shape (0148-0150).*
34. **Compact device cards.** A third-party plug-in's card shows knobs for
    the eight controls touched last; lock one to keep it. *Kalibre's lower
    zone shows plug-in windows (0056); this is a small form for many in a
    row.*
35. **Track presets.** Save a track, or a folder with its tracks, sends and
    their returns, routing, modulators; load into any song. Instrument
    presets change only the instrument.
36. **Tidy by name ("Auto Target").** Tracks put in order, into
    folders and routed to section buses by their names (every "Horn" to
    Brass), many at once.
37. **Export while you work.** An export runs in the background, at a
    lower priority, while you carry on in another song.
38. **AI agents rebuild a template.** Over MCP, an assistant recreates a
    template from a description of one in another DAW. *Kalibre's MCP
    (0099) would need a few more tools for it.*
39. **Performance Monitor.** Which tracks and plug-ins take most of each
    buffer, average and peak (coloured from 10% and 25%), dropouts with
    "the last one N s ago", a tile per core. *Kalibre shows CPU per track
    in the mixer (0038) and uses every core (0078).*
40. **Export queue and presets.** Several deliverables (stems, a reference
    MP3, a 5.1 mix) set up once, saved with the song, rendered with one
    click. **True stems**: each stem goes through the master's effects with
    their side-chains hearing the whole mix, so stems add up to the
    master. **Print sends into stems.** **Seamless loops** for games: the
    tail mixed into the start, loop points in the WAV.
41. **Cubase Logical Editor presets** brought in as Lua scripts. *Kalibre
    already brings in Cubase expression maps.*
42. **Setting profiles.** Named sets of editing preferences (Writing,
    Mixing) switched in one click. *Kalibre's Workspaces (0045) are the
    window's layout; this would add preferences.*

### 3. Big changes

43. **Plug-ins that can't crash Kalibre.** ECLECTIC runs every plug-in,
    built-ins too, in a separate sandbox process; a crash takes down only
    that, and the song, editors and undo stay. *Kalibre's FEATURES says
    "Not yet": scanning is safe (0047), playing isn't. ECLECTIC shows it
    can be done in a shipping DAW.*
44. **Rendering ahead.** Tracks you aren't playing are rendered a little
    ahead on other cores; the ones selected stay live. With **adaptive
    loading** (instruments load when a track becomes active, and memory
    is let go from those not in use) and **adaptive freezing** (tracks
    frozen by themselves when the load is high, still editable). Their
    claim: a 1,000-track template on a MacBook.
45. **Templates that stay loaded.** A template is a song other songs link
    to: its instruments load once, every cue plays through them, and
    choosing a track in a cue chooses it in the template. Songs in tabs
    sharing one audio engine; a song played inside another.
46. **Picture work.** Cuts and fades found in the movie and marked;
    EDL import; **sync anchors** pin a bar to a time so tempo changes
    before it don't move later hits; streamers and punches over the
    picture; each cue its own song, played inside a master reel, where
    cues are moved, their levels set, and a double-click opens one. The
    movie's frame colours shown along it. *Kalibre
    has video on the timeline (0046).*
47. **Multi-mic in one channel.** A sample library's mic positions as
    strips inside one track, each with effects, sends and depth; one fader
    per mic name across the song; mic stems on export.
48. **Open Cubase and Studio One projects** (.cpr, .song). *Kalibre opens
    DAWproject (0077); these are closed formats, so only part of each can
    be read.*
49. **Instruments and effects on a second computer**, their windows shown
    on the first. *ECLECTIC Server; a large piece of work.*

### 4. Not for Kalibre, or not as they are

- **No MIDI clips.** ECLECTIC's notes live on the track. Kalibre is built
  on clips (alias clips, the clip launcher, Join): keep them.
- **Cloud AI.** AI performance models (paid renders from a wallet), Neural
  Quantize (it also allows for libraries' slow attacks making players
  early), Simile and Inpaint (AI-written bars), AI Voicing, Infer
  Harmony online. ECLECTIC's features page says its CC1 model, voice
  separation and Neural Quantize run on the computer, and some of its AI
  is free for now. Offline cousins are possible: a quantise that hears
  straight against triplet beat by beat; "continue the bar before" from
  the family's Midi Suggester and Good Idea.
- **SINE, Kontakt browsing, ECLECTIC Server, ECLECTIC Link**: tied to
  Orchestral Tools' products or a second app.
- Already in Kalibre: articulation delays, track delay, retrospective
  MIDI, freeze, bounce in place, DAWproject, MusicXML, Mackie Control,
  OSC (Stream Deck through it), MCP for AI agents, Lua, themes, cue/monitoring chain (Kalibre's Cue
  track), surround, metering, 32-bit float.

## Every page of the manual

Read on 9 December 2026; titles as they were then.

### Getting Started (8)

- [Audio & MIDI Setup](https://api.orchestral.tools/eclectic-helpdesk/#/getting-started/audio-and-midi-setup)
- [Control Surfaces](https://api.orchestral.tools/eclectic-helpdesk/#/getting-started/control-surfaces)
- [Your First Project](https://api.orchestral.tools/eclectic-helpdesk/#/getting-started/first-project)
- [Flow, Pro & the Trial](https://api.orchestral.tools/eclectic-helpdesk/#/getting-started/free-and-pro)
- [Installation & Activation](https://api.orchestral.tools/eclectic-helpdesk/#/getting-started/installation-and-activation)
- [Interface Tour](https://api.orchestral.tools/eclectic-helpdesk/#/getting-started/interface-tour)
- [Plug-ins & Scanning](https://api.orchestral.tools/eclectic-helpdesk/#/getting-started/plugins-and-scanning)
- [Welcome to ECLECTIC](https://api.orchestral.tools/eclectic-helpdesk/#/getting-started/welcome)

### Instruments & Sounds (22)

- [AI Performance Models](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/ai-performance)
  - [Assigning Models](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/ai-performance/assigning-models)
  - [What Performance Models Are](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/ai-performance/performance-models)
  - [Rendering & Auto-Render](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/ai-performance/rendering-and-auto-render)
  - [Troubleshooting AI Renders](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/ai-performance/troubleshooting)
  - [Render Wallet & Costs](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/ai-performance/wallet-and-costs)
- [Import Many Instruments at Once](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/importing-multiple-instruments)
- [Kontakt Instruments & Snapshots](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/kontakt)
- [Multi Mics](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/multi-mics)
- [Orchestration Colours & the Palette Browser](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/orchestration-colours)
- [The Patch Browser](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/patch-browser)
- [Instrument Playable Ranges](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/playable-ranges)
- [Quick Access, Collections & Hidden Patches](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/quick-access-and-collections)
- [Sampler & Drum Rack](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/sampler-and-drum-rack)
- [SINE Player Instruments](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/sine-player)
- [Sounds Browser](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/sounds-browser)
- [Template Servers](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/template-servers)
  - [How Networked Templates Work](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/template-servers/networked-templates)
  - [Server Instruments & Remote Tracks](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/template-servers/server-instruments)
  - [Set Up ECLECTIC Server](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/template-servers/setting-up-eclectic-server)
- [Track & Instrument Presets](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/track-presets)
- [VST & Audio Unit Instruments](https://api.orchestral.tools/eclectic-helpdesk/#/instruments-and-sounds/vst-and-au-instruments)

### Tracks & Projects (12)

- [Arranging on the Timeline](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/arranging-on-the-timeline)
- [Track Colours & Visibility](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/colours-and-visibility)
- [Folders](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/folders)
- [Importing Files & Projects](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/importing)
- [Locators, Loop & Markers](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/locators-loop-and-markers)
- [Organizing Tracks](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/organizing-tracks)
- [Projects in Tabs](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/project-tabs)
- [Opening & Saving Projects](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/saving-projects)
- [Solo, Mute & Activation](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/solo-mute-and-activation)
- [Templates](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/templates)
- [Track Types & Adding Tracks](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/track-types)
- [Undo, Redo & Undo History](https://api.orchestral.tools/eclectic-helpdesk/#/tracks-and-projects/undo-and-recovery)

### Recording (7)

- [Count-In & Metronome](https://api.orchestral.tools/eclectic-helpdesk/#/recording/count-in-and-metronome)
- [Cycle, Retrospective & Punch Recording](https://api.orchestral.tools/eclectic-helpdesk/#/recording/cycle-retrospective-and-punch)
- [Half Time & Quick Sample Record](https://api.orchestral.tools/eclectic-helpdesk/#/recording/half-time-and-quick-sample-record)
- [Monitoring](https://api.orchestral.tools/eclectic-helpdesk/#/recording/monitoring)
- [Recording MIDI & Audio](https://api.orchestral.tools/eclectic-helpdesk/#/recording/recording-midi-and-audio)
- [Rolling, Inline & Note Sampler](https://api.orchestral.tools/eclectic-helpdesk/#/recording/rolling-and-inline-sampler)
- [Step Input & Musical Typing](https://api.orchestral.tools/eclectic-helpdesk/#/recording/step-input-and-musical-typing)

### MIDI Editing (32)

- [Articulations](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/articulations)
  - [Articulation Maps](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/articulations/articulation-maps)
  - [Articulation Symbols](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/articulations/articulation-symbols)
  - [Automatic Articulations](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/articulations/automatic-articulations)
  - [Articulation Map Editor](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/articulations/map-editor-and-triggers)
- [Expression](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/expression)
  - [Brass Micro Tuning](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/expression/brass-micro-tuning)
  - [CC1 Expression Curves](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/expression/cc1-expression-curves)
  - [Dynamics & Notation in the Editor](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/expression/dynamics-and-notation)
  - [Editable Scale Runs](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/expression/scale-runs)
- [Orchestration](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/orchestration)
  - [Harmony Track & Harmony View](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/orchestration/harmony)
  - [Live Divisi Across Tracks](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/orchestration/live-divisi)
  - [Musical Colours & Orchestrate](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/orchestration/musical-colors-and-orchestrate)
  - [Simile & Inpaint](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/orchestration/simile-and-inpaint)
  - [Sketch Tracks](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/orchestration/sketch-tracks)
  - [Voice Assignment & Voicings](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/orchestration/voice-assignment)
- [Piano Roll](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll)
  - [Controller Lanes & CC Editing](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/controller-lanes)
  - [Grid, Snap & Zoom](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/grid-snap-and-zoom)
  - [Process Notes with Scripts](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/offline-midi-processing)
  - [Opening the MIDI Editor](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/opening-the-midi-editor)
  - [Selecting, Moving & Resizing Notes](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/selecting-moving-and-resizing)
  - [MIDI Editor Tools](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/tools)
  - [Track Delays & Multi-Timbral Tracks](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/track-delays-and-multitimbral)
  - [Transpose, Duplicate & Clean Up](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/transpose-duplicate-and-cleanup)
  - [Velocity & Note Length](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/velocity-and-note-length)
  - [Views, Note Colors & Focus Mode](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/piano-roll/views-note-colors-and-focus-mode)
- [Timing & Quantize](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/timing)
  - [MIDI Files & Drag Export](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/timing/midi-files-and-drag-export)
  - [Neural Quantize](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/timing/neural-quantize)
  - [Quantize](https://api.orchestral.tools/eclectic-helpdesk/#/midi-editing/timing/quantize)

### Audio Editing (6)

- [Audio from Video](https://api.orchestral.tools/eclectic-helpdesk/#/audio-editing/audio-from-video)
- [Fades & Crossfades](https://api.orchestral.tools/eclectic-helpdesk/#/audio-editing/fades-and-crossfades)
- [Pitch & Time-Stretch](https://api.orchestral.tools/eclectic-helpdesk/#/audio-editing/pitch-and-time-stretch)
- [Region Gain](https://api.orchestral.tools/eclectic-helpdesk/#/audio-editing/region-gain)
- [Render in Place & Freeze](https://api.orchestral.tools/eclectic-helpdesk/#/audio-editing/render-in-place-and-freeze)
- [Trim, Split & Move Audio](https://api.orchestral.tools/eclectic-helpdesk/#/audio-editing/trim-split-and-move)

### Automation & Modulators (5)

- [Automation Lanes](https://api.orchestral.tools/eclectic-helpdesk/#/automation-and-modulators/automation-lanes)
- [Drawing & Editing Automation](https://api.orchestral.tools/eclectic-helpdesk/#/automation-and-modulators/drawing-and-editing-automation)
- [Parameter Modulators](https://api.orchestral.tools/eclectic-helpdesk/#/automation-and-modulators/parameter-modulators)
- [Recording Automation](https://api.orchestral.tools/eclectic-helpdesk/#/automation-and-modulators/recording-automation)
- [Timeline Effect Regions](https://api.orchestral.tools/eclectic-helpdesk/#/automation-and-modulators/timeline-effect-regions)

### Mixing & Effects (22)

- [Built-in Effects](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects)
  - [Compressor & Glue Compressor](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/compressors)
  - [EQ](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/eq)
  - [Formant Shifter](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/formant-shifter)
  - [Gate & Transient Shaper](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/gate-and-transient-shaper)
  - [Limiter, Clipper & Multiband Dynamics](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/limiter-clipper-and-multiband)
  - [Metering Suite](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/metering-suite)
  - [Chorus, Flanger, Phaser, Auto Filter & Auto Pan](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/modulation-effects)
  - [Ping Pong Delay](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/ping-pong-delay)
  - [Algorithmic & Convolution Reverb](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/reverbs)
  - [Stereo Tools & Utility](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/stereo-tools-and-utility)
  - [Tape, Amp & Distortion](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/tape-amp-and-distortion)
  - [Using the Built-in Effects](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/built-in-effects/using-built-in-effects)
- [Delay Compensation & Low-Latency Monitoring](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/delay-compensation-and-monitoring)
- [Hardware Inserts & External Instruments](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/hardware-inserts)
- [Inserts & Plug-in Editors](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/inserts-and-plugin-editors)
- [Parallel Effect Chains](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/parallel-effect-chains)
- [The Plug-in Sandbox](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/plugin-sandbox)
- [Sends, Buses & Routing](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/sends-buses-and-routing)
- [Surround & Spatial Mixing](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/surround-and-spatial-mixing)
- [The Mixer](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/the-mixer)
- [The Rack](https://api.orchestral.tools/eclectic-helpdesk/#/mixing-and-effects/the-rack)

### Score & Picture (13)

- [Cues in a Master Project](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/cues-in-a-master-project)
- [Importing Video](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/importing-video)
- [Markers & Marker Navigation](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/markers)
- [The Movie Window](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/movie-window)
- [MusicXML Import & Export](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/musicxml)
- [The Notation Panel](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/notation-panel)
- [Picture Cuts, Fades & EDL Import](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/picture-cuts)
- [Punches & Streamers](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/punches-and-streamers)
- [The Score View](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/score-view)
- [Sync Anchors & Hit Points](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/sync-anchors)
- [Tempo Maps & the Tempo Editor](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/tempo-map)
- [Time Signatures](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/time-signatures)
- [SMPTE Timecode & Frame Rates](https://api.orchestral.tools/eclectic-helpdesk/#/score-and-picture/timecode)

### Export (10)

- [The Export Dialog](https://api.orchestral.tools/eclectic-helpdesk/#/export/export-dialog)
- [Export Presets](https://api.orchestral.tools/eclectic-helpdesk/#/export/export-presets)
- [Batch Exports with the Export Queue](https://api.orchestral.tools/eclectic-helpdesk/#/export/export-queue)
- [File Names & Destination](https://api.orchestral.tools/eclectic-helpdesk/#/export/file-names)
- [Audio Formats & Quality](https://api.orchestral.tools/eclectic-helpdesk/#/export/formats-and-quality)
- [Export Ranges, Cues & Reverb Tails](https://api.orchestral.tools/eclectic-helpdesk/#/export/ranges-cues-and-tails)
- [Render Modes & Cancelling](https://api.orchestral.tools/eclectic-helpdesk/#/export/render-modes-and-cancelling)
- [Seamless Loops](https://api.orchestral.tools/eclectic-helpdesk/#/export/seamless-loops)
- [Full Mixes, Track Stems & Mic Stems](https://api.orchestral.tools/eclectic-helpdesk/#/export/stems-and-mic-stems)
- [Stereo, Quad & 5.1 Exports](https://api.orchestral.tools/eclectic-helpdesk/#/export/stereo-quad-and-surround)

### Control & Extend (11)

- [Command Palette](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/command-palette)
- [Cubase Logical Editor Presets](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/cubase-logical-editor)
- [Customising Key Commands](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/customising-key-commands)
- [ECLECTIC Link](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/eclectic-link)
- [HTTP & WebSocket API](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/http-and-websocket-api)
- [Key Commands](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/key-commands)
- [Lua Scripting & Debugger](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/lua-scripting)
- [Mackie Control Surfaces](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/mackie-control)
- [AI Assistants (MCP)](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/mcp-ai-assistants)
- [OSC Control](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/osc)
- [Stream Deck](https://api.orchestral.tools/eclectic-helpdesk/#/control-and-extend/stream-deck)

### Settings & Troubleshooting (13)

- [Activations, Servers & About](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/account-and-servers)
- [Audio, MIDI & Plug-in Settings](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/audio-midi-and-plugin-settings)
- [Sound, Device & Plug-in Problems](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/common-problems)
- [Timeline & Note Editor Settings](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/editor-settings)
- [General Settings](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/general-settings)
- [Inspector, Mixer & Engraving Settings](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/inspector-and-mixer-settings)
- [Performance](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/performance)
- [The Performance Monitor](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/performance-monitor)
- [Plug-in Sandbox & Crash Isolation](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/plugin-sandbox)
- [Setting Profiles](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/profiles)
- [Project, Server & Sign-In Problems](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/project-and-account-problems)
- [Settings Overview & Search](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/settings-reference)
- [Themes, Accessibility & Interface Size](https://api.orchestral.tools/eclectic-helpdesk/#/settings-and-troubleshooting/themes)

## How ECLECTIC keeps SINE and Kontakt patches (from a saved song, 10 December)

A `.kproj` the musician saved with a SINE track (String Quartet) and a Kontakt
track (Soniccouture Ondes Martenot), both picked in ECLECTIC's browser:

- **The file**: 8 bytes (`ef fe ee 0d`, then 12), then numbered blocks, each
  `uint32 number, uint32 packed size, uint32 size` and LZ4 block data (stored
  as is when the two sizes match). Unpacked, 39 blocks: track names, the
  makers (Orchestral Tools, Soniccouture), the plug-ins (`SINE Player/vst3`,
  `Kontakt 8/vst3`), and the plug-ins' states as they gave them (VST3, no
  JUCE wrapper).
- **SINE**: its state is the same JSON as in a Kalibre song, and ECLECTIC
  keeps beside it the track's articulations, id and name, read from it
  (`sustainsL__E__G` "Sustains + LEG", `staccato` "Staccato"…): SINE's own
  list becomes the track's articulations, as its help says.
- **Kontakt**: only Kontakt's own state (`hsin`, Native Instruments'
  container, 93 KB, the instrument packed inside). No path of ECLECTIC's
  own: how it hands Kontakt the .nki is done at load and not saved. An .nki
  is the same `hsin` container, so wrapping the file's contents in the state
  Kontakt reads seemed likeliest; open work on the container
  (monomadic/ni-file on GitHub) describes it. **Found on the Mac (10
  December)**: ECLECTIC's log shows it doesn't wrap. It opens Kontakt's
  window hidden, drops the .nki on it, waits for Kontakt's state to change,
  and keeps that state (`KontaktCache/*.kontaktblob`, by the file and its
  date) so the next load is the state alone. Both ways are in Kalibre as a
  test to compare (0182).
- **Kontakt's library list**: what came as `komplete.db3` was Kontakt's
  `Database` folder (factory effect presets, `Kontakt Factory Presets.kdb`,
  and tag names, `Default.kad`), not the list of libraries. The installed
  libraries are also named in each product's preferences
  (`/Library/Preferences/com.native-instruments.<Library>.plist`, with its
  folder), which Kalibre could read and then list the .nki and .nksn files
  inside.
