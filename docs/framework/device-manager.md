# Device manager (`kf::audio::DeviceManager`)

**In one sentence:** chooses which sound card Kalibre plays through, at what
sample rate and buffer size, remembers the choice in Audio.xml, and hands
each block of sound to whoever is listening.

**Status:** Kalibre's own, being brought in (0199, layer 7, piece 5b): made
and proved against JUCE's `AudioDeviceManager`; the engine still uses JUCE's
until the next step of the piece moves it over.
**Code:** `Source/Framework/AudioDevice.h`, `Source/Framework/DeviceManager.h/.cpp` ·
**Tests:** `Tests/App/TestOwnDeviceManager.cpp` · **Decision:** 0199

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

## How to use it

```cpp
kf::audio::DeviceManager dm;
dm.addAudioDeviceType (std::move (coreAudioKind));      // Kalibre's own kinds, first
auto saved = kf::parseXML (audioXmlFile);              // may be null
auto error = dm.initialise (2, 2, saved.get(), true);   // 2 ins, 2 outs, the default on failure
dm.addAudioCallback (&engine);                          // called for each block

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
  it would give is cut into pieces no longer than that.
- `getCpuUsage()` is the load, smoothed; `getXRunCount()` the card's
  dropouts plus blocks that took longer than their time.
- MIDI isn't here: Kalibre listens to every MIDI input itself
  (`Source/Engine/OwnMidi.h`). MIDI lines a saved Audio.xml has (JUCE's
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

## History

- 16 December 2026: made, with the card shape, channel bits and load
  measure, from JUCE's `AudioDeviceManager`, `AudioIODevice*`, `BigInteger`
  and `AudioProcessLoadMeasurer`; proved on made-up cards in 33 steps and
  five fresh starts, every line the same, and shown to catch a wrong
  nearest rate, a wrong default pair, an uncut long block and a channel
  line missing from Audio.xml.
