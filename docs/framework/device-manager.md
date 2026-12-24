# Device manager (`kf::audio::DeviceManager`)

**In one sentence:** chooses which sound card Kalibre plays through, at what
sample rate and buffer size, remembers the choice in Audio.xml, and hands
each block of sound to whoever is listening.

**Status:** Kalibre's own, the only one (0199, layer 7, piece 5b): proved
against JUCE's `AudioDeviceManager`, and the engine, the Audio tab and the
sound previews play through it; JUCE's device manager and its way back
(`KALIBRE_JUCE_DEVICES`) are gone.
**Code:** `Source/Framework/AudioDevice.h`, `Source/Framework/DeviceManager.h/.cpp`,
`Source/Framework/BluetoothMidi.h` (and `BluetoothMidiMac.mm`); the Audio tab
that shows it, `Source/App/AudioSetup.h/.cpp` ·
**Tests:** `Tests/App/TestOwnDeviceManager.cpp` (and the card tests, `TestOwnDevices*.cpp`, which
drive Kalibre's own cards as themselves and write either side as lines,
`Tests/App/DeviceLines.h`) · **Decision:** 0199

## What it does

Kalibre's own sound-card code (`kf::coreaudio` on the Mac, `kf::alsa` and
`kf::jack` on Linux, `kf::wasapi` on Windows) knows how to talk to one card.
Something has to decide *which* card: the one saved last time, or, the first
time, the system's default output with an input that can run at the same
sample rate; then the rate and buffer size nearest to what was asked that
the card really has; which channels are on; what to do when the card is
unplugged (fall back to the default); and what to write in Audio.xml so the
same card comes back next time. That is the device manager.

Until now that was JUCE's `AudioDeviceManager`, with Kalibre's own cards
handed to it as extra kinds of device. This is the same thing in Kalibre's
own code, following JUCE's rules call for call, so nothing the musician
sees changes: the same card is chosen, at the same rate, and an Audio.xml
written by either is read by the other.

`AudioDevice.h` is the shape every card is given (the calls of JUCE's
`AudioIODeviceType`, `AudioIODevice` and `AudioIODeviceCallback`, under the
same names), with `Channels` (which channels are on, JUCE's `BigInteger` as
the devices used it, written "1011" as Audio.xml has it) and `LoadMeasurer`
(how much of each block's time the sound took: the CPU meter).

The Audio tab (`kal::AudioSetup`) is Kalibre's own view of it, in place of
JUCE's `AudioDeviceSelectorComponent`, laid out and behaving as that did in
Kalibre: the kind of device when there's more than one, Output with Test
(a second of 440 Hz, faded in and out as JUCE's) and Input with its level
meter (seven blocks), the channels in stereo pairs, Sample Rate and Audio
Buffer Size, Active MIDI Inputs, and on the Mac the Bluetooth MIDI button
(the Mac's own pairing window, `kf::midi::openBluetoothPairing`). JUCE's
MIDI Output box is left out: nothing in Kalibre ever played to the output
chosen there (each track and the sync settings name their own).

The engine writes the manager's state to Audio.xml whenever it changes, so
the card chosen comes back at the next start. Until now nothing did: JUCE's
manager only gives the state, and Kalibre never wrote it, so the choice was
forgotten at every launch.

## How to use it

```cpp
kf::audio::DeviceManager dm;
dm.addAudioDeviceType (std::move (coreAudioKind));      // Kalibre's own kinds, first
auto saved = kf::parseXML (audioXmlFile);              // may be null
auto error = dm.initialise (2, 2, saved.get(), true);   // 2 ins, 2 outs, the default on failure
dm.addAudioCallback (&engine);                          // called for each block
dm.playTestSound();                                     // the Audio tab's Test
auto meter = dm.getInputLevelGetter();                  // measured while held
float level = (float) meter->getCurrentLevel();

auto setup = dm.getAudioDeviceSetup();                  // change the rate
setup.sampleRate = 96000;
error = dm.setAudioDeviceSetup (setup, true);           // "true": remember it in Audio.xml
if (auto x = dm.createStateXml()) x->writeTo (audioXmlFile);
```

- `initialise` returns the error, or empty: "No such device: …" when the
  saved card isn't there (and then the default is opened, if asked), or the
  card's own words when it won't open.
- `setAudioDeviceSetup` keeps the rate and buffer size to the nearest the
  card has; a new rate that changes the sizes on offer opens it again at the
  nearest size then. Asking for no card at all closes it.
- `setCurrentAudioDeviceType` switches kind (ALSA to JACK, say): the card is
  closed, then, as JUCE does, 1.5 seconds' wait for the system, then the
  kind's last setup (or its defaults).
- Several callbacks are summed: the first writes the outputs, each other
  into a buffer of its own that is added. A block longer than the card said
  it would give is cut into pieces no longer than that. `addAudioCallback (cb,
  true)` puts one before the rest: Kalibre's engine is, so a sound heard in the
  browser asks it where the song is in the same block (0228).
- `getCpuUsage()` is the load, smoothed; `getXRunCount()` the card's
  dropouts plus blocks that took longer than their time.
- MIDI isn't here: Kalibre listens to every MIDI input itself
  (`Source/Engine/OwnMidi.h`); the Audio tab's ticks switch one off until
  Kalibre is quit (`ownmidi::Inputs::setOn`). MIDI lines a saved Audio.xml has (JUCE's
  `MIDIINPUT`, `defaultMidiOutput`) are kept and written back.
- A card's error (`audioDeviceError`) is not passed to the callbacks: JUCE's
  never reached them either (a piece in front of its manager drops it). A
  card that goes away says so by stopping, and its kind by listing its
  cards again, which reopens the default.

## Threads

Everything but the callbacks is for the message thread. The cards call
their callback on their own real-time thread; the manager then takes its
callback lock (a `std::recursive_mutex`, as JUCE's `CriticalSection`) to
call each listener, so adding or removing a listener waits for a block to
finish. The block itself allocates nothing, unless a card gives a longer
block than it said, when the summing buffer grows once. The load measure
only tries its lock on the audio thread: it never waits.

## Each system

The same everywhere: what differs is the kinds given to it (Mac: CoreAudio;
Linux: ALSA and JACK; Windows: Windows Audio's three ways). JUCE makes its
own kinds when none are given; Kalibre always gives its own, so this makes
none.

## Switches and settings

None of its own. Audio.xml, in Kalibre's support folder (`kf::folders`), is
JUCE's DEVICESETUP: `deviceType`, `audioOutputDeviceName`,
`audioInputDeviceName` (or `audioDeviceName` for both), `audioDeviceRate`,
`audioDeviceBufferSize`, and `audioDeviceInChans`/`audioDeviceOutChans` only
when channels were chosen by hand.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| Kalibre opens the system's default card, not the one chosen last time | Audio.xml names a card that isn't plugged in, or no Audio.xml was written | Look in Audio.xml in the support folder; plug the card in, or choose it again |
| The rate or buffer size isn't what was typed | The card hasn't that one; the nearest it has is used, as JUCE does | The Audio tab lists what the card offers |
| Sound stops when switching between ALSA and JACK, for a second and a half | The wait JUCE gives the system's devices to settle | Nothing: it's on purpose |
| The comparison test differs | Kalibre's manager made a different choice from JUCE's on the same made-up cards | The test prints the first line that differs in each step, JUCE's and the own; the step's name says what was being done |
| The Audio tab's comparison differs | The own chooser shows, places or changes something otherwise than JUCE's on the same made-up cards | It prints every line each shows, step by step, and both sides' lines where they differ, then the calls the cards were given |
| The card chosen isn't there at the next start | Audio.xml wasn't written: the support folder can't be written, or the choice was the system's default (nothing chosen by hand is written, as JUCE's) | Look for Audio.xml in the support folder; choose the card again on the Audio tab |
| The comparison says "apart from JUCE's" | Since 20 December JUCE's answers are kept (`Tests/App/References/devices/`: the manager's and the Audio tab's a file per system, the manager's numbers within a millionth, the channel bits whole); Kalibre's differ from them | The test prints the kept line and Kalibre's: the difference is Kalibre's (JUCE is gone, so its answers can't be recorded again) |
| Bluetooth MIDI does nothing | Not on the Mac: there's no pairing window on Windows or Linux, as with JUCE (the button isn't shown there) | Pair the device in the system's own settings |

## History

- 16 December 2026: made, with the card shape, channel bits and load
  measure, from JUCE's `AudioDeviceManager`, `AudioIODevice*`, `BigInteger`
  and `AudioProcessLoadMeasurer`; proved on made-up cards in 33 steps and
  five fresh starts, every line the same, and shown to catch a wrong
  nearest rate, a wrong default pair, an uncut long block and a channel
  line missing from Audio.xml.
- 16 December 2026, later: the engine, the previews and the Audio tab moved
  onto it, JUCE's manager gone; the Test sound and level meters as JUCE's
  (five more steps, the same, and a missing fade-in caught); Audio.xml
  written when the choice changes (a test that failed first: nothing was
  written before); the Audio tab Kalibre's own, compared with JUCE's
  chooser on made-up cards in 15 steps, every line the same (it found the
  order JUCE looks for cards in after a kind is chosen), and shown to catch
  a wrong gap and a wrong channel rule; the Mac's Bluetooth MIDI button.
- 20 December 2026 (0199 layer 7, piece 8): JUCE's answers kept, the
  manager's and the Audio tab's a file per system; the Audio tab's MIDI
  list kept by its place alone, what's below it placed from its bottom (its
  height is the machine's MIDI ports); proved by four breaks.
- 21 December 2026 (0201): `DeviceManager.cpp` written again for Kalibre, not after JUCE's code, and the comments of `AudioDevice.h` and `DeviceManager.h` with it: choosing a card in steps of its own (`openCard`, `chooseChannels`, `startCard`), each asking the card the same things in the same order as before; the feed between card and manager `Feed`. The four tests with made-up cards pass unchanged.
