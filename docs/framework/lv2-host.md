# Kalibre's own LV2 hosting (`kal::lv2`)

**In one sentence:** finds, opens, plays and shows LV2 plug-ins
(Linux's open plug-in standard) with Kalibre's own code, exactly as JUCE's
LV2 hosting did.

**Status:** done (stage 6, 0199 layer 4). Finding them, how the list knows
them, opening and playing them, their windows: Kalibre's own on Linux, the
only one since 0199 layer 7 (JUCE's scan and hosting switches gone). Linux's window side tried by CI only.
**Code:** `Source/Engine/Lv2Host.*` (the scan, the API), `Lv2World.h` (the
one lilv world), `Lv2Instance.cpp` (opening, playing, the window),
`Lv2Ui.h`, `Lv2UiMac.mm`, `Lv2UiLinux.cpp` (each system's part of the
window) · **Tests:** `Tests/App/TestOwnLv2.cpp`,
with Kalibre Test Plugin built as an LV2 · **Decision:** 0199

## What it does

An LV2 plug-in comes as a bundle, a folder ending `.lv2` holding the
plug-in's library and its description in Turtle (`.ttl`) files; each
plug-in is known by a URI of its own. Kalibre reads them with lilv, LV2's
own library for it (ISC licensed; Kalibre's copy in `ThirdParty/lv2`, the
one JUCE carried, with Kalibre's own settings for it, `lv2_settings.h`; still
compiled by JUCE's LV2 hosting until that goes, 0199 layer 7).

As JUCE's, step for step:

- **Lilv's world:** made once; every bundle in the usual places loaded,
  then the LV2 standard's own descriptions (what each kind of plug-in is
  called, which kinds are kinds of which), written to a folder in the
  system's temporary files and loaded from there.
- **The usual places:** `LV2_PATH` (its `:`s read as `;`), then on Linux
  `~/.lv2`, `/usr/local/lib/lv2`, `/usr/lib/lv2` (the `lib64` folders on a
  64-bit system that has them), on the Mac `~/Library/Audio/Plug-Ins/LV2`,
  `~/.lv2`, `/Library/Audio/Plug-Ins/LV2`, `/usr/local/lib/lv2`,
  `/usr/lib/lv2`; each searched all the way down for the folders holding
  bundles.
- **Found:** each plug-in lilv knows, its bundle's folder (a bundle with
  two plug-ins is found twice; the list describes the bundle once each).
- **Described** (from its URI, or every plug-in in a bundle): its name (the
  longer name the same), maker, the bundle's file time, audio ports in and
  out, version (minor.micro), kind (its class's label, "Plugin" for a plain
  one), an instrument when it or a kind it's a kind of is a generator, its
  URI as its identifier, and the identifier's hash (JUCE's) as its number.
- **Still there:** its URI still known to lilv's world. Always rescanned.
- **One world to a plug-in manager**, as JUCE's format has its own: made
  with it (reading `LV2_PATH` then), kept by the plug-ins it opens (each
  holds it, freed last); the scan helper and a plug-in helper each make
  their own. A bundle another manager loaded isn't in its list.

Opened and played (`lv2::create`), as JUCE's `LV2AudioPluginInstance`:

- **Opened:** refused, in JUCE's words, for a URI not known, a feature it
  needs that isn't offered, or a port of a kind not known; its default
  state loaded only when it asks for it. JUCE's features offered, in its
  order (URID map and unmap, options with block sizes 0 to the block and
  sequences of 8192 bytes, the worker, state, data and instance access, the
  log in debug builds), URIs mapped in JUCE's order, so the same numbers.
- **Made again at each prepare**, its state carried over, as JUCE's.
- **Its buses** from its port groups (JUCE's `ParsedBuses`), each channel's
  port in the order of its kind; a direction with a channel left without a
  port gets none at all.
- **Played:** audio in place; the block's MIDI and the song's position
  (JUCE's `writeTimeInfoToPort`, field for field) into every input atom
  port; its MIDI out, the knobs it turned itself and "state changed" read
  back; its latency port read after each block; free-wheeling set from
  playing offline.
- **Its knobs:** control ports and patch properties, in JUCE's groups, with
  JUCE's words; the knob it turned itself told to Kalibre on the message
  thread (a 30 Hz timer, as the CLAP host), not the audio thread as JUCE.
- **Programs:** its presets, by name; JUCE's number for each isn't fixed
  (below), so Kalibre's are in URI order (lilv's own).
- **State:** lilv's, under the plug-in's URI and `/savedState`, the same
  bytes as JUCE's both ways (since serd 0.32, 21 December, the blank line
  serd 0.30 ended the text with is put back, `Lv2Instance.cpp`'s `toString`).
- **The worker:** one shared thread while LV2 plug-ins are open, each
  plug-in with its own lock-free queues (JUCE's takes a spin lock on the
  audio thread and could give one plug-in's answer to another).

Its window, as JUCE's `LV2AudioPluginInstance::createEditor`:

- **Chosen:** the plug-in's own window of the kind the system takes
  (CocoaUI on the Mac, X11UI on Linux), of two alike the one JUCE's sort
  leaves last; its description loaded, then the features it needs checked;
  its library opened with the plug-in.
- **Given** JUCE's 11 features in JUCE's order (resize, parent, idle,
  instance and data access, URID map and unmap, the port map, touch,
  options with its scale and rate, the log), the plug-in's URI and bundle.
- **Its size:** what it asks for (over 10 each way), else its view's own;
  resizable when it says `ui:resize` and not `ui:noUserResize`; resized by
  Kalibre, told it; resizing itself, not told back. Zoom goes to it as its
  scale, not drawn bigger.
- **Knobs both ways:** a knob turned in it reaches Kalibre's, with its
  gesture; a knob turned in Kalibre, and what the plug-in sends out, shows
  in it (every value at first and after a state or program, output ports
  every tick), at 60 Hz, one timer for each open window.
- **On Linux** made in a window of its own (XEmbed, JUCE's way) and put in
  Kalibre's view.
- **Made again** with the plug-in at each prepare.

Not as JUCE's: what the plug-in sends its window comes from the audio
thread through a lock-free queue of 128 KiB, one per plug-in, made when a
window first opens (JUCE's grows a vector under a spin lock on the audio
thread, one for every LV2 plug-in); each window's idle its own. Only its
first placing counts as its window changing (JUCE's also each later one
and each change of the screen's scale); the desktop's scale taken as 1;
XEmbed's keyboard focus not given (no plug-in's is yet).

JUCE's ways kept, to fix after JUCE: a bypass set before prepare is lost
(the plug-in is made again from its ports); a state or program doesn't
reach the patch-property knobs' values; what's set but not yet played isn't
saved; the resize-port index read as a place among the atom ports; the
bypass's words are the "enabled" port's; MIDI into every input atom port;
thread-safe restore never asked for rightly, so restores take the holder's
lock; work always to the worker thread, offline too; the window's
`ui:portNotification` asks ignored (everything sent); nothing given it
while its idle says no.

## How to use it

Through the plug-in manager, as any format: `lv2::findFiles`,
`lv2::describe`, `lv2::stillExists`; `lv2::create` opens one (a `DeviceInstance`), `lv2::isOwn` (of the device)
says whether Kalibre's hosting holds it,
`lv2::chosen`/`choose` which hosting opens them (a helper is told the
choice, `PluginApart`).

## Threads

The message thread (or the scan helper's, or a plug-in helper's): lilv's
world is one, not shared between threads. The audio thread plays, without
allocating or locking (the ports' buffers made at prepare); the worker's
thread does the work a plug-in asks for, its answers back to the audio
thread through lock-free queues.

## Each system

Built on the Mac and Linux; Kalibre lists LV2 plug-ins on Linux only (the
Mac builds JUCE's LV2 hosting too, for the tests, but doesn't list it:
`PluginManager::addFormats`). Not built on Windows.

## Switches and settings

None: `KALIBRE_JUCE_SCAN` and `KALIBRE_JUCE_HOSTING` are gone (0199 layer 7,
piece 5c).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| An LV2 plug-in missing from the list | Its bundle isn't in `LV2_PATH` or the usual folders | Check where it's installed; rescan in the Plug-in Manager |
| "attempt to map invalid URI" on the terminal | A bundle's path read as a URI | Shouldn't happen (only URIs are looked up, as JUCE's); report it |
| A song's LV2 plug-in on another program than it was saved with | Kept by its number: JUCE's numbers for presets change from one opening to the next (lilv's set is ordered by where in memory each lies); Kalibre's are fixed, in URI order | Choose it again by name; a fix after JUCE: keep programs by name |
| An LV2 plug-in with a bus that isn't mono or stereo set up oddly | Kalibre's holder knows channels by count, not by kind | Report it with the plug-in's name |
| An LV2 plug-in's window empty or wrong on Linux | Linux's window side is tried by CI only | Report it with the plug-in's name |
| A test's picture of a plug-in's window a hair too wide on the Mac | The Mac's opening animation, its last frame left on screen | The tests turn the animation off for their windows |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/lv2/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Finding them, in JUCE's order | "own LV2 (0199, layer 4): Kalibre Test Plugin is found and described…" (the Mac and Linux, against JUCE's) | passes | passes |
| Described from a bundle and from a URI, every field | the same test, the list's XML compared (failed with the version written "0-0" on purpose) | passes | passes |
| Opened, or refused in JUCE's words | "own LV2 (0199, layer 4): the test plug-in opens…" | passes | passes |
| Sound, notes, MIDI out, controllers, knobs moved | "…sound, notes, MIDI out…null against JUCE's" (95,744 samples, 0 differ; failed with MIDI a sample late) | passes | passes |
| Latency, sidechain, second output, bypass | "…latency, a sidechain, a second output and its bypass…" (0 differ each; failed with latency 1 too high, with the sidechain's sides swapped) | passes | passes |
| Knobs, words, groups, programs, buses | "…parameters, their words, groups, programs and buses…" (failed with the patch knobs reversed) | passes | passes |
| A knob the plug-in turns itself | "…a knob the plug-in turns itself…" | passes | passes |
| State either way | "…a state kept by either…opens in the other" (332 bytes, the same; failed under another URI) | passes | passes |
| By default, the switch, apart | "…opened by default with Kalibre's own hosting…apart" | passes | passes |
| The song's position into the plug-in | read against JUCE's, field for field (the test plug-in's JUCE wrapper never passes it on, so no test can) | passes | as JUCE's, untested |
| Program numbers | not comparable: JUCE's change between openings | varies | URI order |
| A world to each plug-in manager | "…each plug-in manager has its own LV2 world, as JUCE's…" (failed with one for the whole program: 0 found by JUCE's, 1 by Kalibre's) | passes | passes |
| Its window chosen, made, given the same | "…its window is chosen, made and opened…" (the same 11 features in order; pictures 0 pixels apart; failed with two features swapped, with the view a point off) | passes | passes |
| Resized both ways | "…its window resized by Kalibre, and resizing itself…" (failed never telling it its size) | passes | passes |
| A knob turned in its window | "…a knob turned in its window reaches Kalibre's parameter, with its gesture…" (failed without the gesture) | passes | passes |
| A knob turned in Kalibre shown in it | "…a knob turned in Kalibre, and what the plug-in sends, shows in its window…" (the same bytes; failed without the audio thread's messages) | passes | passes |
| Closed and opened again; made again at prepare | "…its window closed and opened again…" | passes | passes |
| The plug-in deleted with its window open | "…the plug-in deleted with its window open…" (Kalibre's only: JUCE's asserts) | asserts | passes |
| Linux's window | CI's Linux tests | passes | first tried there |
| The LV2 standard's own descriptions, built in (`Lv2Bundles.h`, from `ThirdParty/lv2` by `tools/lv2_bundles.py`, JUCE's script ported) | "own LV2 (0199, layer 7, piece 5c, step 9): the LV2 standard's descriptions Kalibre carries are JUCE's…" (74 files, 24 bundles, byte for byte; failed first on JUCE's tabs, four spaces each) | passes | passes |

## Measures

None yet.

## History

- 14 December 2026, stage 6 (0199 layer 4): the scan, in place of JUCE's,
  at the musician's asking ("include LV2 and LADSPA on Linux from stage 4
  too"); then opening and playing them, JUCE's `LV2AudioPluginInstance`
  step for step, by default; then its window, JUCE's `createEditor` step
  for step.
- 18 December 2026: the LV2 standard's own descriptions (its .ttl files,
  what plug-in kinds are called) built in from Kalibre's own copy of LV2,
  `Source/Engine/Lv2Bundles.h`, written by `tools/lv2_bundles.py` (JUCE's
  `generate_lv2_bundle_sources.py`, ported), in place of JUCE's
  `juce_LV2Resources.h` (0199 layer 7, piece 5c, step 9). The test held it
  to JUCE's and failed first on every file: JUCE's script made each tab
  four spaces, which Kalibre's now does too.
- 21 December 2026 (0201, step 10): finding and describing LV2 plug-ins
  (`Lv2Host.cpp`, `Lv2World.h`) written again in Kalibre's own words: the
  folders read by one helper, LV2_PATH at each ':' or ';'. The same folders
  in the same order; its tests pass unchanged.
- 21 December 2026 (0201, step 10): the plug-in opened and played
  (`Lv2Instance.cpp`) and its window's helpers (`Lv2Ui.h`, `Lv2UiMac.mm`,
  `Lv2UiLinux.cpp`): every part Kalibre's own name (`UriNumbers`,
  `PluginWork`, `ToWindow`, `ParameterSet`, `BusesRead`, `UiMade` and the
  rest) and every note in Kalibre's own words; the code, name for name,
  the same, step for step. Its tests pass unchanged.
