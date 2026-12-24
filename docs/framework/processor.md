# Something that plays sound (`kf::audio::Processor`)

**In one sentence:** what every device in Kalibre answers to play its part
of the music (its channels, getting ready, playing a block, how late it is),
Kalibre's own instead of JUCE's `AudioProcessor`.

**Status:** Kalibre's own, no JUCE (stage 6, decision 0199, layer 3). In use:
every track's fader, every send's level, the metronome, an FX track's gate
and blend, a switched-off plug-in's stand-in delay and the tests' simple
devices, the Note Splitter, every JSFX device, Kalibre Drums, Drum Pads, the Clip Launcher, Kalibre
Synth, Kalibre Sampler, Trombolese, the Multiband, the Stereo Split, the Container, XY Morph, the Hardware Insert, the family's ReaImGui and gfx tools and every track's source are Kalibre's own processors, as is every plug-in Kalibre
hosts, apart or not, each held by `kal::DeviceInstance`, Kalibre's own device
type; since 0199 layer 7 (piece 5c, part 4) the graph holds those devices
itself, and since step 5's part 4d (17 December) the app has no JUCE view of
one at all: `kal::OwnProcessor` is the tests' own (`Tests/App/OwnProcessor.h`),
until piece 8 moves them onto the device.
**Code:** `Source/Framework/Processor.h`, `Source/Engine/DeviceInstance.h`; the tests' JUCE view `Tests/App/OwnProcessor.h` ·
**Tests:** `Tests/App/TestJuceGone.cpp` ("stage 6 (0199, layer 3)"), and
every sound test of the devices moved ("fx tracks: ", 0086's, the
cancellation tests) · **Decision:** 0199

## What it does

Every track, effect and instrument in Kalibre is a processor: it's told the
sample rate and the longest block before playing, then handed each block of
sound and MIDI to play in place. Until now each was a JUCE `AudioProcessor`.
`kf::audio::Processor` is Kalibre's own, on Kalibre's own buffers
(`kf::audio::Buffer`, `kf::midi::Buffer`), by JUCE's names, so a device moves
over by changing what it's made from and its buffers' types, its sound code
unchanged.

Before 0199 layer 7 (piece 5c, part 4), while the graph was JUCE's, the
engine held each moved device in `kal::OwnProcessor`, a JUCE processor that
plays it (still lent for windows and ARA): Kalibre's buffer points at JUCE's very
samples (nothing copied), the MIDI goes over as the same bytes, JUCE's
"cleared" mark is carried in and back, and the device's latency is told to
JUCE's graph whenever it changes. `kal::kfOf<T>` finds the device a JUCE
processor holds.

Around the processor, the app keeps what JUCE's plug-in instance gave it in
`kal::DeviceInstance` (`Source/Engine/DeviceInstance.h`, 0199 layer 7, piece
5c): its description, its sets of channels on and off (JUCE's buses, by JUCE's
rules: turning one on finds JUCE's "next best" layout), latency, bypass,
programs, state, play head, offline, suspension and its callback lock, and its
listeners (JUCE's `AudioProcessorListener` calls, by their names). By JUCE's
names, so callers change type more than words. Since part 3 (17 December)
it's what every maker gives (`PluginManager::create`, every format's
`create`, `makeBuiltIn` and the rest) and what owns the device. Nothing in
the app sees it through JUCE any more (part 4d): its window is its own
(`DevicePanel`, or `editors::GenericPanel`, a list of its controls), a
plug-in apart's helper plays it, and ARA
starts from it. The tests' `testing::Made` (`Tests/App/MadeDevice.h`) still
drives one through JUCE's view (`OwnProcessor`, borrowing it), which lets go
of it first as it goes (`OwnProcessor::letGo`: its stand-ins, while the
parameters are there) and stays while the device is deleted. The engine
listens to the device itself (`Engine` is a `DeviceInstance::Listener`), not
to the face. The Container, X/Y Morph, the splits,
the drum machines and Offline Effects hold devices and call them directly
(on Kalibre's own buffers where theirs are).

Its sets of channels are set by whoever plays it (`setBuses`, before
`prepareToPlay`); when they change it's told (`busesChanged`, JUCE's
`processorLayoutsChanged`), so a plug-in played elsewhere can pass them on
(the stand-in of a plug-in apart).

## How to use it

```cpp
class HeldDelay : public kf::audio::Processor
{
public:
    explicit HeldDelay (int samples) : length (samples) { setLatencySamples (length); }
    kf::String getName() const override { return "Switched-off Plug-in's Delay"; }
    Layout layout() const override { return { 2, 2 }; }   // channels in, out
    void prepareToPlay (double rate, int block) override { /* make room */ }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override { /* play */ }
};

// In the engine, until the graph is Kalibre's own:
graph.addNode (std::make_unique<kal::OwnProcessor> (std::make_unique<HeldDelay> (300)), {}, Kind::none);
if (auto* d = kal::kfOf<HeldDelay> (node->getProcessor())) { /* it's ours */ }
```

## Resting

A plug-in with nothing to play is left out of blocks (0202, `Source/Engine/Resting.h`,
asked by `TimedPlugin`). A processor takes part through four calls: `mayRest()`
(false unless it says so: only Kalibre's VST3, Audio Unit and CLAP hosting and a plug-in
apart do), `getTailLengthSeconds()`, `tailNeverEnds()` (given half a minute of exact
silence) and `saysItSleeps()` (a CLAP's own word). Whatever changes it from
outside must call `wake()`, which counts, so the audio thread sees it at the next block:
setting a parameter, settings or a program does.

## Threads

`processBlock` on the audio thread: it mustn't allocate, lock or wait.
`OwnProcessor` makes its room in `prepareToPlay` (its buffer's pointers, 64 KB
for MIDI) so handing a block over asks for no memory. The rest on the
message thread; `latencyChanged` is called where the latency is set.

## Each system

The same on the Mac, Windows and Linux.

## Switches and settings

`KALIBRE_RESTING=off` in the environment plays every plug-in in every block, as before 0202.

None: the devices moved are Kalibre's own on every system, played by
Kalibre's own graph (its switch back to JUCE's gone, 0199 layer 7, piece 5c).

## When it goes wrong

A plug-in silent when it should sound, or late to: try `KALIBRE_RESTING=off`. If that mends
it, something reaches it without `wake()` being called, or its tail is longer than it says and
has more than ten seconds of exact silence in it.

| What you see | Why it happens | What to do |
| --- | --- | --- |
| An FX track's effect heard where it shouldn't be, or not faded | The gate or blend handed different samples | The "fx tracks: " tests and "stage 6 (0199, layer 3): a processor of Kalibre's own, held for JUCE's graph…" |
| Tracks out of line after switching a plug-in off | The stand-in delay's latency not told to the graph | 0086's test, "a switched-off (unloaded) plug-in still delays…" |
| Silence after a device that did nothing, or noise where there was silence | The cleared mark not carried back | The holder test checks both ways |

It writes nothing to the log.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/juce-gone/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The very samples and MIDI bytes handed over and back, the cleared mark carried, latency told, state kept | app test "stage 6 (0199, layer 3): a processor of Kalibre's own, held for JUCE's graph…" | passes | passes |
| A device's sets of channels: as made, turned on and off ("next best" layouts), set, asked, the main sets from inside it, under eight kinds of rule | "stage 6 (0199, layer 7): Kalibre's own device type keeps a device's sets of channels by JUCE's rules…" | the yardstick | 2,316 answers, none differ |
| Listeners: a parameter's change and gestures after its own listeners, latency, settings, programs, parameters' names | "…tells its listeners what JUCE's tells…" | the yardstick | the same calls in the same order |
| Played, bypassed (the outputs past the main input's channels silent), suspended (silent); description, programs, state | "…plays as JUCE's processor does…" | the yardstick | the same samples and answers |
| An FX track's gate and blend play as before | "fx tracks: " (3), the cancellation tests | passes | passes |
| A switched-off plug-in's delay keeps tracks in line | "a switched-off (unloaded) plug-in still delays…" (0086) | passes | passes |
| Kalibre Synth, Kalibre Sampler and Trombolese seen from outside as before: every knob's id, name, unit, steps and words, the presets, the settings saved, byte for byte | "stage 6 (0199, layer 3): Kalibre Synth, Kalibre Sampler and Trombolese…" (a fingerprint of each, recorded from JUCE's) | passes | passes |
| Further sets of channels (an instrument's second output, a sidechain input), off until the engine turns them on, and which layouts a device takes; the tests' multi-output and sidechain devices on them, the arpeggiator with no channels as before | "stage 6 (0199, layer 3): the tests' multi-output, sidechain and arpeggiator devices…", "sidechain" (5), "routing: ", "engine: a freeze and a bounce hear the sidechain…" (2), "plug-ins apart: Kalibre's test devices null…" (CI) | passes | passes |
| Every track's source (its clips' notes and sound, automation, modulators, recording) Kalibre's own, playing as before with nothing asked of memory mid-block: the holder takes the graph's MIDI room (8 KB at least, more when the song needs it) | "stage 6 (0199, layer 3): each track's source…" (a burst of 10,000 controller moves, all played), "audio thread (0193" (3), "tracks: " (7), "engine: " (11), "automation" (7), "modulat" (9), "count-in" (2), 46 recording tests, "neutral: " (15) | passes | passes |
| The family's ReaImGui and gfx tools (Starting Blocks, Good Idea, …) seen from outside as before (description, MIDI, settings saved), playing and drawing as before | "stage 6 (0199, layer 3): the family's ReaImGui and gfx tools…" (fingerprint recorded from JUCE's), "lua tools: " (2), "ReaImGui tools: " (2), "battle pass" (7), "family devices: Good Idea…", "state (0194, layer 6)" | passes | passes |
| The Hardware Insert seen from outside as before, its panel opening, and still played on its own (it shares the interface's channels, 0078) | "stage 6 (0199, layer 3): the Hardware Insert…" (fingerprint recorded from JUCE's), "routing: an instrument's second output…", "state (0194, layer 6)" | passes | passes |
| XY Morph seen from outside as before (X and Y, their words, settings saved), and playing as before | "stage 6 (0199, layer 3): XY Morph…" (fingerprint recorded from JUCE's), "x/y morph" (2), "engine: the X/Y morph…", "engine: a deactivated plug-in…" | passes | passes |
| The Container seen from outside as before (its 65 knobs' words, settings saved), and sounding as before | "stage 6 (0199, layer 3): the Container…" (fingerprint recorded from JUCE's), "container" (8) | passes | passes |
| The Multiband and Stereo Split seen from outside as before (knobs' words, settings saved), and sounding as before | "stage 6 (0199, layer 3): the Multiband and Stereo Split…" (fingerprints recorded from JUCE's), "multiband", "stereo split" (their cancellation tests) | passes | passes |
| The fader, sends and metronome sound as before: levels, pan, mute and send lanes sample by sample, surround, meters, loudness, clicks | "neutral: ", "sample accurate: ", "mute", "surround", "loudness", "metronome", "count-in", every send test, the whole safe list | passes | passes |

## Measures

None yet: KalibreBench's graph measures once more devices have moved.

## History

- 22 December 2026 (0202): resting (`mayRest`, `tailNeverEnds`, `saysItSleeps`, `wake`).

- 17 December 2026: JUCE's view of a device out of the app (0199 layer 7,
  piece 5c, step 5, part 4d): `DeviceInstance::juceFace` gone, `OwnProcessor`
  moved to `Tests/App/` (the tests' `Made` holds one with its device), the
  hosts' `isOwn` and ARA asked of the device, and a device with no window
  given `editors::GenericPanel` (JUCE's `GenericAudioProcessorEditor`
  ported onto its parameters, `Source/Engine/GenericPanel.cpp`). Test
  first: "stage 6 (0199, layer 7, piece 5c): Kalibre's own list of a
  device's controls gives JUCE's…" and "…for every one of Kalibre's own
  devices".
- 17 December 2026: bypass (`processBlockBypassed`, which says whether it
  did it) and offline rendering (`setNonRealtime`, `isNonRealtime`) moved
  up from `kf::plugins::Plugin` to every processor, for the graph's
  plug-in wrapper (`TimedPlugin`), itself one now (0199 layer 7, piece 5c,
  part 4). `kal::kfOf<T> (DeviceInstance*)` finds a device's processor of a
  kind.
- 14 December 2026: for hosted plug-ins (`kf::plugins::Plugin`, 0199 layer
  4): the main sets' names and whether they're on at first in `Layout`;
  `canApplyBuses` (a plug-in tries a layout on itself, as JUCE's
  `canApplyBusesLayout`); `Changed::parameterInfo` and `parameterNames`
  (its programs, or only its parameters' names, changed); the bar's start,
  the bar's number and the system clock in `Position`; parameters cleared
  and given again. `OwnProcessor` holds a plug-in's groups, bypass,
  offline rendering and description, its parameters as JUCE's hosted ones.
- 14 December 2026: made (stage 6, 0199 layer 3), with `kal::OwnProcessor`;
  the FX track's gate and blend and the switched-off plug-in's delay moved
  to it. Test first: "stage 6 (0199, layer 3): an FX track's gate and blend
  and a switched-off plug-in's delay are processors of Kalibre's own…".
- 14 December 2026: further sets of channels (`Layout::moreInputs`,
  `moreOutputs`, `supportsBuses`, `inputBuses()`, `busChannel()`), shown
  to JUCE by `OwnProcessor`; the tests' multi-output and sidechain
  devices moved. The arpeggiator, moved earlier with a stereo pair it
  never had, has none again. Test first: "stage 6 (0199, layer 3): the
  tests' multi-output, sidechain and arpeggiator devices…".
- 14 December 2026: every track's source moved. `OwnProcessor` now takes
  the graph's MIDI room (`makeMidiRoom`, from 8 KB, the graph's least)
  in place of a fixed 64 KB, so thousands of tracks don't each hold 64 KB;
  `midiFits` has a twin for Kalibre's own MIDI buffer. KalibreBench
  (Debug, 128 tracks): no slower. Test first: "stage 6 (0199, layer 3):
  each track's source is a processor of Kalibre's own…".
- 14 December 2026: the family's ReaImGui and gfx tools moved, held by
  `OwnProcessor` in place of `HostedProcessor`, which keeps only the two
  JUCE plug-ins built from the family's own source (ScaleView, Instant
  Virtual Instrument). Test first: "stage 6 (0199, layer 3): the family's
  ReaImGui and gfx tools…".
- 14 December 2026: the Hardware Insert moved; the engine's question
  "does this play on its own?" is `mustRunAlone` (Engine.h), so a test
  can ask it, and it finds the insert held. Test first: "stage 6 (0199,
  layer 3): the Hardware Insert is a processor of Kalibre's own…".
- 14 December 2026: the tests' arpeggiator (a MIDI effect) and sloppy
  library moved; the multi-output and sidechain test devices wait for
  layouts of more than one set of channels. Test first: "stage 6 (0199,
  layer 3): the tests' arpeggiator and sloppy library…".
- 14 December 2026: XY Morph moved; X and Y are parameters of Kalibre's
  own of their own kind (`MorphParameter`, 0 to 1 said as a percentage),
  and the notes played to it go on to its corners' plug-ins as JUCE's.
  Test first: "stage 6 (0199, layer 3): XY Morph is a processor of
  Kalibre's own…".
- 14 December 2026: the Container moved, as the splitters were. Test
  first: "stage 6 (0199, layer 3): the Container is a processor of
  Kalibre's own…".
- 14 December 2026: the Multiband and Stereo Split moved (their parts'
  plug-ins are JUCE's still, played through a JUCE buffer over the very
  samples); their part columns' buttons and knob turn the stand-ins. Test
  first: "stage 6 (0199, layer 3): the Multiband and Stereo Split are
  processors of Kalibre's own…". KalibreRender found the devices moved
  today the old way (and so found none): fixed, to `kfOf`.
- 14 December 2026: presets (`getNumPrograms`, `getCurrentProgram`,
  `setCurrentProgram`, `getProgramName`), given on by `OwnProcessor`, and
  `OwnProcessor::heldOf` (the stand-in JUCE sees for a parameter, for panels
  whose knobs are JUCE's still); Kalibre Synth, Kalibre Sampler and
  Trombolese moved. Test first: "stage 6 (0199, layer 3): Kalibre Synth,
  Kalibre Sampler and Trombolese are processors of Kalibre's own…".
- 14 December 2026: the Clip Launcher moved. Test first: "stage 6 (0199,
  layer 3): the Clip Launcher is a processor of Kalibre's own…".
- 14 December 2026: Drum Pads moved, its panel registered by itself as
  Kalibre Drums' is. Test first: "stage 6 (0199, layer 3): Drum Pads is a
  processor of Kalibre's own…".
- 14 December 2026: `reset`, and `stateChanged` says which change
  (`Changed::settings`, its own: the engine saves the song; `Changed::all`).
  Kalibre Drums moved (its pads' plug-ins JUCE's still, layer 4). Test
  first: "stage 6 (0199, layer 3): Kalibre Drums is a processor of
  Kalibre's own…". A panel registered from its own file wasn't linked in
  when nothing else used that file: the drum machine registers it itself.
  The pattern dragged from its window names the drums themselves
  (`Controller::dropDrumPattern` takes Kalibre's own processor), and
  `Controller::deviceOf` finds a device of Kalibre's own.
- 14 December 2026: `stateChanged` (`tellStateChanged`: its settings changed
  at once, told to JUCE as a program change) and `Description::descriptiveName`.
  Every JSFX device (the family's, 15) moved: its sliders parameters of
  Kalibre's own (`SliderParameter`, a `kf::audio::Parameter` with ysfx's
  curves and words), its panel given by kind, its state bytes Kalibre's.
  Test first: "stage 6 (0199, layer 3): every JSFX device is a processor
  of Kalibre's own…".
- 14 December 2026: the play head (`kf::audio::PlayHead`, `Position`: playing,
  recording, looping, tempo, beat, time, metre, loop; JUCE's read only when
  a device asks), `isMidiEffect`, `describe` (maker, identifier, category,
  instrument) and panels the app gives each kind (`OwnProcessor::setPanel<T>`).
  The Note Splitter and its outputs moved; test first "stage 6 (0199,
  layer 3): the Note Splitter is a processor of Kalibre's own…". Its first
  run found a crash: JUCE deleted the stand-ins after the parameters they
  stood for; `~OwnProcessor` now clears them first.
- 14 December 2026: `OwnProcessor` is a JUCE plug-in instance (a device of
  the "Kalibre" format, its description its name and format), so the
  plug-in manager can make devices of Kalibre's own: the tests' gain,
  latency, busy, parameter gain and crash devices moved first. Test first:
  "stage 6 (0199, layer 3): the built-in test devices … are processors of
  Kalibre's own…".
- 14 December 2026: parameters (`addParameter`, `getParameters`,
  parameter.md), shown to JUCE by `OwnProcessor` as stand-ins
  (`kal::HeldParameter`, `kal::kfParameterOf`), every change and gesture
  passed both ways once.
- 14 December 2026: the fader, the sends' level and the metronome moved
  to it, on Kalibre's own decibels and smoothing (`Gain.h`, gain.md).
  Test first: "stage 6 (0199, layer 3): a track's fader, a send's level
  and the metronome are processors of Kalibre's own…".
- 16 December 2026: `busesChanged`, called by `setBuses` when the sets
  change (0199 layer 7, piece 5c), for the stand-in of a plug-in apart.
- 17 December 2026: windows from the device: `DeviceInstance::hasEditor()`
  (the plug-in's own window, or the panel the app gave its kind,
  `OwnProcessor::hasPanel`) and `getActiveEditor()` (its face's, if made);
  `editors::open (DeviceInstance&)` opens it on the face. The rack, the
  plug-in windows and every device holding others use these, and
  `activeEditorOf` is gone. Panels tie their controls to the device's own
  parameters (`kf::audio::ParameterAttachment`); `heldOf` is left only for
  what JUCE's graph needs.
- 17 December 2026 (step 5, part 2): a device's window is Kalibre's own,
  `kal::DevicePanel` (`Source/Engine/DevicePanel.h`), ported from JUCE's
  `AudioProcessorEditor` rule for rule (resizable by its limits, kept to
  them from the side dragged, its corner, the host's scale, its window's
  peer told; still a JUCE component inside until piece 6). Panels are
  given by kind on the device (`DeviceInstance::setPanel<T>`, `hasPanel`),
  not on `OwnProcessor`, whose `createEditor` now gives none; the device
  makes its panel (`createEditorAndMakeActive`, one active at a time, as
  JUCE's processor) and the panel tells it when it goes (`panelGone`). A
  hosted plug-in's view is a `PluginViewEditor`, a `DevicePanel`; a device
  with none is given `editors::GenericPanel`. Tests first: "stage 6 (0199,
  layer 7, piece 5c): Kalibre's own device panel resizes as JUCE's editor
  does…" and "…a device has one active panel at a time…".
- 17 December 2026: what moves controls (automation's curves in
  `TimedPlugin`, `TrackSource`'s lanes and modulators, MIDI learn, the
  agents' and ReaScript's parameter calls, Random Settings, Load Again) holds
  the device's own `kf::audio::Parameter`s (`Engine::parameterOf`): JUCE's
  stand-ins only ever passed `getValue`/`setValue` straight to them, so the
  same calls. `PluginManager::controlsOf` reads a `DeviceInstance` (every
  control's JUCE category was the generic one: Kalibre's have none).
- 17 December 2026: `DeviceInstance` owns the device; `juceFace()` and an
  `OwnProcessor` that borrows one (`OwnProcessor::Borrowed`). Every maker
  gives a `DeviceInstance`. The tests drive one through `testing::Made`
  (`Tests/App/MadeDevice.h`, its face) and ask JUCE's hosting themselves
  (`PluginManager::juceAskedFor`, and `testing::juceIfAsked` since step 7;
  never in Kalibre),
  JUCE's answer kept even when it's none. Two LV2 tests caught the first
  try: the face went before the plug-in, which closes its window through
  it ("own LV2 (0199, layer 4): the plug-in deleted with its window
  open…"), and a test asking for JUCE's LV2 on the Mac was given Kalibre's
  ("…opened with Kalibre's own hosting…"); both fixed as above.
- 16 December 2026: `kal::DeviceInstance` (0199 layer 7, piece 5c, step 4's
  first part), held by `OwnProcessor`. Proved against JUCE's processor:
  "stage 6 (0199, layer 7): Kalibre's own device type keeps a device's sets
  of channels by JUCE's rules…" (2,316 answers under eight kinds of rule,
  none differ; with the "next best" search broken it fails at once), "…tells
  its listeners what JUCE's tells…" and "…plays as JUCE's processor does…".
- 21 December 2026 (0201, step 10): the device's panel and the list of its
  controls written again, from what they must do: the panel's corner and
  limits in plain functions (a dragged side is one that moved while the one
  across from it stayed); the list's rows one control kind each, following
  their parameter by one timer, each set in one gesture. Their tests pass
  unchanged.
- 21 December 2026 (0201, step 10): a device's sets of channels written
  again: the nearest layout it can play found by tries in a stated order,
  each kept by one small check; its notes in its own words. All 2,316 kept
  answers the same.
- 23 December 2026 (0202): a silence is a sound standing still below -300 dB, not only zero; what rests hands on the value it stood at.
