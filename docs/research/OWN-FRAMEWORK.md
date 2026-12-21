# Kalibre's own framework: a plan for moving off JUCE

Asked on 11 December 2026: which framework Kalibre depends on, and a plan
for moving from JUCE, and any other library, to Kalibre's own versions that
do the same things and do them as well as they can be done. This is the
plan. Each stage gets a decision record when it starts: stage 0 is 0191.
The framework's own manual, a page for every part and where to look when
something breaks, is [`docs/framework/`](../framework/README.md).

JUCE has been gone since 20 December (stage 6, 0199): the build no longer
downloads it and no code uses it. What Kalibre depended on, below, is as
measured on 11 December, before stage 0.

## What Kalibre depends on today

Measured on the 11 December `main`:

- **Kalibre's own code**: about 80,000 lines (Core 23,000, Engine 22,000,
  App 34,000, Script 500), and 26,000 lines of tests.
- **JUCE 9.0.5**: the 16 modules Kalibre uses come to about 700,000 lines,
  not counting the libraries JUCE carries inside it (FLAC, Ogg Vorbis, zlib,
  PNG, JPEG, HarfBuzz, the VST3 and LV2 SDKs). 174 of the 178 files in
  `Source/App` and `Source/Engine` use it.

JUCE isn't one thing. Kalibre uses it for ten separate jobs:

| Job | JUCE module | How much Kalibre leans on it |
| --- | --- | --- |
| Text, files, threads, timers, JSON, XML | `juce_core`, `juce_events`, `juce_data_structures` | Everywhere: `juce::String` 2,188 times, `File` 645, `MemoryBlock` 81, `Timer` 54, `MessageManager` 50 |
| Windows, drawing, text, menus, controls, accessibility | `juce_graphics`, `juce_gui_basics`, `juce_gui_extra` | Every view: `PopupMenu` 209, `Graphics` 204, `Component` 147, `FileChooser` 81, `Slider` 75 |
| Hosting VST3 and AU (LV2 and LADSPA on Linux) | `juce_audio_processors(_headless)` | `AudioPluginInstance` 128, `AudioProcessorEditor` 110; scanning, states, windows |
| ARA (Melodyne and the like) | `juce_audio_processors` | 105 uses |
| The audio graph | `juce_audio_processors` | Holds the nodes and works out delays; Kalibre already plays it itself (0078) |
| Audio and MIDI in and out | `juce_audio_devices` | CoreAudio, WASAPI and ASIO, ALSA and JACK; CoreMIDI and the others |
| Audio files | `juce_audio_formats` | WAV, AIFF, FLAC, Ogg, MP3 reading, Windows Media |
| Sound buffers and MIDI messages | `juce_audio_basics` | `AudioBuffer` 192, `MidiBuffer` 85, `MidiMessage` 80 |
| DSP, OSC, video | `juce_dsp`, `juce_osc`, `juce_video` | A few devices; control surfaces; the Video tab (0046) |
| The app around it all | `juce_gui_basics` | Start-up, the menu bar, the message loop |

And the other libraries, fetched by CMake or carried in `ThirdParty/`:

| Library | What it does in Kalibre | Licence | Recommendation |
| --- | --- | --- | --- |
| VST3 SDK 3.8 (`ThirdParty/vst3sdk`, from the copy JUCE carried) | The VST3 standard | MIT | **Keep**: it's the standard plug-ins are written to. Hosted with Kalibre's own code since 0199 |
| CLAP SDK 1.2.9 | The CLAP standard (Kalibre already hosts it itself, 0021) | MIT | **Keep**: a standard, headers only |
| ARA SDK 2.3.0 | The ARA standard | Apache-2.0 | **Keep**: a standard. Hosted with Kalibre's own code since 0199 |
| Audio Units (Apple's) | The AU standard | Apple's | **Keep**: part of macOS |
| Ableton Link 4.1.1 | Tempo shared with other apps on the network | GPL-2.0 or later | **Keep**: it must match Ableton's own exactly to be any use |
| Signalsmith Stretch 1.4.0 | Time-stretch and pitch-shift (warping) | MIT | **Keep**: among the best there is, and 1.4.0 is its newest (21 December: one commit since, its helper library's version). Kalibre's use of it mended that day: sounds had come about 60 ms late (`Warp.cpp`, Signalsmith's own way of starting a sound) |
| ysfx | Runs the JSFX devices (0066) | Apache-2.0 | **Keep**: a replacement means writing a JSFX compiler, for nothing the musician would notice |
| Dear ImGui 1.91.9b | The Lua tools' windows (0068), as REAPER's tools expect | MIT | **Keep**: the tools are written to its API |
| Lua 5.4 | Scripts and tools (0019) | MIT | **Keep** |
| nlohmann/json | JSON in Core | MIT | **Keep** (the musician, 21 December): replacing it would be a stage of its own (30 files, the song file written through it) for a few seconds of build time |
| shine | MP3 export | LGPL (used as GPL, section 3) | **Replaced** (20 December, 0200): Kalibre's own encoder, written again after shine's (`kf::audio::Mp3Encoder`), writes its bytes exactly; shine is no longer downloaded, its authors credited in Licences.txt |
| Instant Virtual Instrument, ScaleView | Devices from the family (0067, 0093) | GPL-3.0 | Kalibre's own family's code already |

So "independence" really means: **JUCE replaced by a Kalibre framework**,
with the plug-in standards and a few best-in-class specialists kept. The
standards can't be replaced (plug-ins speak them), and the specialists are
smaller than the gains from replacing them.

## What's Kalibre's own already

- **Core** (`Source/Core`): the music itself, with no JUCE at all (0001).
- **CLAP hosting** (0021), straight on CLAP's C API.
- **Playing the graph on every core** (0078), its workers in the audio
  device's workgroup: JUCE's graph only holds the nodes now.
- **The plug-in scanner in a helper process** (0047), crash reports (0073),
  the Kontakt drop (0182, 0190), file panels on the Mac, plug-in pictures.

## What "as well as it can be done" should mean

Before anything is replaced, Kalibre measures what JUCE does now, so a
replacement is proved better and not just different. Each stage below
names its measure. The ones that matter most to the musician:

- **Nothing a plug-in does takes Kalibre down.** Today a plug-in's crash is
  Kalibre's crash: Build 489's SINE crash, Build 473's and 471's Kontakt
  crashes were all inside the plug-in.
- **Audio**: time per block at 64 samples with the UAT songs; how many
  tracks play before a dropout; the latency Kalibre adds; nothing allocated
  or locked on the audio thread (already a rule).
- **Changes while playing**: how long adding a plug-in or a track holds up
  the sound (JUCE's graph rebuilds everything).
- **The window**: frames per second scrolling the arrangement with 5,000
  tracks (0175) and the piano roll with 100,000 notes; time to open a song.
- **Sound unchanged**: the cancellation tests (`TestNeutral.cpp`) pass
  with the new parts, bit for bit where they should.

## What the musician wants it best at (11 December)

*"Optimised for large projects containing hundreds of tracks and for
projects with heavy automation and modulation. The UI should feel as snappy
and responsive as possible, with rock solid stability."* And: *"every feature currently in Kalibre runs at
least the same or better than in JUCE."* These five decide between two ways
of doing anything in the stages below, and each has its measures in
KalibreBench ([`docs/framework/benchmark.md`](../framework/benchmark.md)):

- **Nothing lost, nothing worse.** No stage takes away a feature, changes
  a sound, or makes anything slower or heavier. Each part ran beside
  JUCE's behind a switch, and CI ran the tests and the benchmark both ways,
  until JUCE went (0199); since then the tests hold Kalibre to JUCE's
  answers kept as files. Each part's page keeps a list of every feature it
  touches and how each is checked (`docs/framework/README.md`, "Proving
  parity"). Kalibre's own became the default only when every row passed.

- **Hundreds of tracks.** Work grows with what changed, not with the song:
  an edit to one track brings only that track's part of the engine up to
  date (today each change goes through the whole song, `Engine::sync`;
  `change.addTrack` measures it), and
  the audio thread never walks tracks that aren't sounding.
- **Heavy automation and modulation.** Every lane and modulator worked out
  once per block per control, from where the last block left off; smooth
  between points; no allocation. The
  first measures show it costs more per track than the synth itself
  (`automated.*` against `audio.*`), so stage 2 starts there.
- **A snappy window.** Every gesture answered within a frame
  (`response.edit`); only what changed drawn again; the heavy views on the
  graphics card (stage 5a, moved earlier if the numbers say so); and nothing
  in the window ever waits for the audio thread or a plug-in.
- **Rock-solid stability.** Stage 1 first, so no plug-in takes Kalibre down;
  every part with tests that fail first, a page saying what goes wrong and
  how to tell, and crash reports naming the part.

## How: one part at a time, every build still a Kalibre to use

1. **A Kalibre framework layer** (`Source/Framework`, namespace `kf`): the
   few interfaces Kalibre needs, not JUCE's whole surface. Each first done
   *by calling JUCE*, so nothing changes; then done by Kalibre's own code,
   behind a switch, both kept until the new one passes every test and
   measure on all three systems; then JUCE's left out.
2. **No stage is a rewrite of the app.** The views, the engine and the
   controller move to `kf` interfaces a part at a time.
3. **CI proves each step**: the app tests and renders already run on the
   Mac, Windows and Linux. Each stage adds its measures to CI, so a slower
   or different result fails the build.
4. **The musician keeps getting builds** from every stage, and tries each
   replacement by hand with the "To try on the Mac" lists, as now.

## The stages

In order of what the musician gains for the work, smallest risk first.
Sizes are rough: S is a session or two, M a few, L many, XL a long project
on its own.

### Stage 0. Measure (S): started 11 December (0191)

KalibreBench, beside KalibreRender: the measures above on songs it makes
itself (up to 256 tracks playing, 128 with heavy automation and modulators,
a 5,000-track song with a 100,000-note clip), written to a file CI keeps for
every build. With it, the framework's first part, `kf::folders`, so the
benchmark and the app tests can run on the musician's Mac without touching
their files, and the framework's manual, `docs/framework/`. Still to do: the
UAT songs measured too (they need plug-ins CI doesn't have), and a check on
CI that fails a build that's much slower, once there are enough runs to know
how much the numbers wander.

### Stage 1. Plug-ins in their own process (L): the biggest gain. Started 11 December (0192)

Designed in decision 0192, in seven layers, followed in
[`docs/framework/plugins-apart.md`](../framework/plugins-apart.md) with its
parity list. Layer 1, the channel between Kalibre and a helper, is done:
a block's round trip is 29 us typically and 114 us at worst on the
musician's M1, with real-time threads. Layer 2, the helper and the
stand-in, is done: Kalibre Synth, a whole automated song and five test
devices null exactly against JUCE's way. Layer 3, its window, is done:
the helper's window kept over Kalibre's place for it. Layer 4, crashes, is
done: the message line names the plug-in that stopped and why, Load Again
brings it back as it was, and its helper writes a report naming it.
Layer 5, speed: the graph lends a helper's wait to other work, an
automated block goes in one call, helpers join the Mac's audio workgroup;
one helper each (the musician's choice). Layer 6: Kalibre's own VST3 and AU
hosting (behind `KALIBRE_OWN_HOSTING` at first; the only hosting since
0199, layer 7, piece 5c). Layer 7 (12 December): ARA apart,
its session in the helper. Most rows of the parity list now have a test
both ways (not yet: typed keys passed back, state versions and presets
apart, CLAP), and CI runs every app test again with plug-ins apart and
Kalibre's own hosting. Still open: CLAP and AU
apart with a plug-in the build makes; Linux's pictures of a window in a
helper; and speed at small blocks (64 synths at 64 samples: 8% in Kalibre,
77% apart; the floor for a helper each is about 14%,
[plugins-apart.md](../framework/plugins-apart.md), Speed).

Each plug-in (or each player, as the musician chooses) runs in a helper
process, as the scanner already does (0047); sound and MIDI pass through
shared memory, without locks, inside the same block. A crashing plug-in
then only stops its own sound: the message line says so, and Kalibre offers
to load it again with its last state. Its window still sits in Kalibre's
(on the Mac, a remote view; on Windows, a reparented window).

Done with Kalibre's own VST3, AU and ARA hosting written straight on the
standards, as CLAP already is (0021): states, parameters, windows, scanning
and the editor's lifetime (0056, 0110, 0186), which have caused most crashes
so far, become Kalibre's own code to fix. Measure: no Kalibre crash from any
plug-in in a test of deliberately crashing ones (the scanner's tests already
have them); the time per block no more than a few percent higher. Plug-ins
that must share a process (ARA, multi-output players feeding others) can be
grouped into one helper.

### Stage 2. The engine's own (L): built 12 December (0193)

Designed in decision 0193, in six layers, followed in
[`docs/framework/graph.md`](../framework/graph.md). Layer 1, the graph's
shape (order, delays, what's heard), is Kalibre's own and in use. Layer 2
built behind `KALIBRE_OWN_GRAPH`: Kalibre holds, prepares and plays the
graph's parts, and a change while playing isn't heard. Layer 3 done: a
change remakes only what it touched (a note moved in a 2,000-track song,
25 ms to 5 ms). Layer 4 done: automation costs a third
of what it did, and modulators glide. Layer 5 done: each block's MIDI room
made beforehand from the song (`kf::events`), so a dense burst no longer
makes the audio thread ask for memory (a test counts every allocation there:
none); the nodes still take JUCE's buffer types until stage 3. Layer 6
built, behind `KALIBRE_OWN_DEVICES`: on the Mac, Kalibre's own
CoreAudio (`kf::coreaudio`: the same devices, sizes, latency and workgroup
as JUCE's, an input on another device joined, devices followed in and out)
and CoreMIDI (`kf::coremidi`); on Linux, ALSA and JACK (`kf::alsa`,
`kf::jack`) and ALSA's MIDI (`kf::alsamidi`); on Windows, WASAPI's three
ways (`kf::wasapi`, tested on CI through a virtual sound card) and WinMM's
MIDI (`kf::winmidi`). Each became the default as its parity list went
green (0199), and JUCE's way went with JUCE (0199, layer 7).

- **The graph**: Kalibre's own nodes, connections and delay compensation,
  built off the audio thread and swapped in whole (`Swap`), so adding a
  plug-in or track while playing never holds up the sound; the playing on
  every core (0078) carried over. A change rebuilds only the tracks it
  touched, so a 500-track song changes as fast as a 5-track one.
- **Automation and modulation**: each lane read from where the last block
  left off, each modulator worked out once a block, the values smoothed
  sample by sample into the plug-in's parameters, nothing allocated.
- **Buffers and MIDI**: `kf` buffers and events, 64-bit sums where signals
  meet (0081) built in.
- **Audio and MIDI devices**: CoreAudio, its audio workgroup carried over
  (the graph's workers already join it, through JUCE, so macOS runs them as
  real-time on the performance cores); WASAPI exclusive mode and ASIO; ALSA,
  JACK and PipeWire; CoreMIDI, Windows MIDI Services, ALSA MIDI.

Measure: the cancellation tests bit for bit; more tracks before a dropout
than JUCE's, at 64 samples; a rebuild never heard.

### Stage 3. The foundation types (M, mostly mechanical)

Begun 12 December, once stage 2 was green on every system: the design is
0194 (six layers, measured first; `tools/juce_uses.py` counts what's left:
4,950 uses of JUCE's foundation types to begin with). Layers 2 to 5,
`kf::String`, `kf::File`, threads, timers and messages, and XML, JSON and
device state, are built and proved against JUCE's. Layer 6 moved the
code onto them, every built-in device's state first; what was left went
in stage 6 (0199).

`kf::String` (UTF-8, as Core's `std::string` is), files and folders,
threads, timers and the message loop, JSON and XML. Core's own types meet
the App's without conversions. Done file by file, a folder per pull request.
Measure: build time, and the app tests.

### Stage 4. Audio files (M): done 13 December (0195)

WAV, AIFF and Broadcast WAV of Kalibre's own (simple formats, and the ones
most used); FLAC, Ogg and MP3 reading through small, permissively licensed
decoders or Kalibre's own; MP3 writing in place of shine if wanted (done
20 December, 0200: Kalibre's own, shine's bytes exactly).
Reading straight from memory-mapped files for the sampler and the
arrangement's waveforms. Measure: every file in the test set read the same,
sample for sample; waveform drawing and song loading faster.

Designed in decision 0195 (12 December): six layers, measured first on a
test set the tests write with JUCE's own writers, then WAV and AIFF of
Kalibre's own, read from memory, FLAC and Ogg through the BSD decoders
already in JUCE's source, the systems' own decoders for MP3 and M4A
(minimp3 on Linux, if the musician agrees to the download), and switched
over once every parity list is green.

### Stage 5. The window (XL): last, and in two parts

Begun 13 December (0196): measured on screen first.

The largest job by far (JUCE's drawing, windows and controls are about
260,000 lines), with the most risk: text input in every language,
VoiceOver and the other screen readers, high-DPI screens, menus and file
panels that look native.

- **5a. The heavy views drawn on the graphics card**: the arrangement, the
  piano roll, the mixer's meters and the waveforms drawn with Metal on the
  Mac (Direct3D on Windows, Vulkan on Linux) inside today's windows. This is
  where speed matters, and it's the half worth doing even if 5b never is.
  Measure: frames per second at 5,000 tracks.
- **5b. The rest**: Kalibre's own windows, controls, text and menus, built
  on each system's own (AppKit, Win32, X11 and Wayland), with accessibility
  from the start. Only when 5a is done and the gain is clear.

5a was done on 13 December (0196, layers 1 to 6: the card on by default on
all three systems). 5b was begun the same day (0197): seven layers, the
first counting what's left (2,024 uses of JUCE's window side in 115 files)
and measuring JUCE's (`ui.*`, and what a screen reader finds).

### Stage 6. JUCE gone (L, not S): begun 14 December, done 20 December (0199)

Measured on 14 December (`tools/juce_uses.py --everything`): 12,096 uses
of JUCE in 277 of Kalibre's files, most of Kalibre's own parts still built
beside JUCE's rather than in its place. Decision 0199 takes it in seven
layers: measured; Kalibre's own on by default as each parity list goes
green; sound and MIDI types; plug-ins without JUCE; the window's
leftovers; the foundation's leftovers; the app around it, and JUCE's fetch
taken out.

Done on 20 December (0199, layer 7, piece 9): JUCE's fetch removed, no
code of Kalibre's uses JUCE (`tools/juce_uses.py --everything` at 0), and
the tests hold Kalibre to JUCE's answers kept as files
(`Tests/App/References/`). Builds 916 and 917, the first CI runs without
it, found what 0199's Progress lists. JUCE itself is no longer part of
Kalibre. The parts of Kalibre's framework first written after JUCE's code
were written again for Kalibre (0201, 21 December), and Kalibre is under
the GNU GPL v3, as all the family's devices are, with JUCE thanked
(`Resources/licences/README.txt`). (A closed build would still need the
libraries' own licences checked: the MP3 encoder follows shine's LGPL code,
Link is GPL, and so are the family's devices.)

## After JUCE: what comes next (the musician's order, 21 December)

One at a time, each finished before the next. Kalibre stays in C++: moving
to another language was talked over and set aside.

1. **The UAT finished** (Build 934 or later, row for row with 16
   December's), and what the musician picks from it mended.
2. **Hundreds of tracks at a low buffer** (added the same night, before
   styling: it changes the deepest part of the engine). In this order:
   - *Speed tests with real plug-ins*, at 64 samples and hundreds of
     tracks, beside KalibreBench's own songs (all Kalibre Synth), kept to
     compare every step with. Built round what the musician uses most:
     SINE Player and Kontakt as the instruments, and a mix of FabFilter's,
     Baby Audio's and Minimal Audio's effects on tracks, folders and the
     master (the musician's choice, 21 December, in place of Softube's,
     which aren't on this Mac). 64 samples, unless they name another; their
     usual buffer size: asked, not said yet.
   - *Silent tracks rest*: a plug-in with nothing to play, its tail over,
     isn't run until something comes to it (a quick search found nothing
     that does this today: check first).
   - *Working ahead*: tracks not played live or recorded are worked out a
     little early, in bigger blocks, and only the live ones at the
     device's buffer. To settle in its decision record: fader and knob
     moves, edits and jumps while playing, sidechains and sends between
     the two kinds, plug-ins' own latency, MIDI out, meters.
   - *Cheaper automation*: about twice a plain song's work still
     (31% against 15.5%, 128 tracks at 128 samples, 12 December).
   Each proved by cancellation: the same sound as before.
3. **Styling and animations, together, on one panel first.** Styling: the
   colours already come from one place (`Theme.h`, 0132); spacing, corners,
   shadows and text sizes to come from there too. Animations: one shared
   way to fade, slide and time things, on the frames a window can already
   ask for (`framesWanted`). The musician sees the one panel before any
   other is changed.
4. **Per-note expression in CLAP and VST3**: each format's own way to bend
   or shape one note of a chord, and modulating voices apart where a format
   has it. First, what the hosts and the piano roll's MPE (`Core/Mpe`) do
   today, checked properly: a quick search found neither format's own in
   the hosts.
5. **The declarative way of making views**: a view says what it shows, the
   framework brings the screen up to date. On top of `kf::ui`, a panel at a
   time (a settings window first, then the browser, the mixer, the device
   panels), each drawn as it was before it's changed. The arrangement and
   the piano roll are likely to stay drawn directly, for speed: to measure
   and put to the musician when it comes to them. A WebView in its place
   was talked over and turned down (21 December).

Not now (the musician, 21 December): a Run Apart choice for each plug-in in
the Plug-in Manager (0192; plug-ins still run in Kalibre by default).

Each gets its decision record and its page here when it's begun; the aims
above still hold (nothing lost, a window that answers within a frame).

## What it costs, and the risks

- **Time**: stages 1 and 2 are where the musician gains most (no crashes
  from plug-ins, more tracks, changes never heard), and they're the smaller
  part of the whole. Stage 5b alone is larger than everything before it.
- **New bugs where JUCE had none**: JUCE has years of fixes for odd
  plug-ins, odd audio devices and odd screens. The switch and the side-by-
  side measures were there so Kalibre could go back to JUCE's way for a part
  until its own was right. Since JUCE went (0199), the tests hold Kalibre
  to JUCE's answers kept as files instead.
- **Three systems**: every part is done for the Mac, Windows and Linux.
  Linux and Windows are tried on CI only unless the musician has them.
- **Kalibre Player** (KallumS/Kalibre-Music-Player) is made from Kalibre: each
  stage carries over to it.

## The first steps

1. Stage 0: the benchmark tool and its numbers for Build 489.
2. Stage 1's design as a decision record: one helper per plug-in or per
   group, how sound and MIDI pass, how windows are shown, and what happens
   when a helper dies. Then CLAP first (Kalibre hosts it itself already),
   then VST3, AU and ARA.
3. `Source/Framework` started with the interfaces stage 1 needs.
