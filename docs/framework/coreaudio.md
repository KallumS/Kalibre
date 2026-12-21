# The Mac's sound cards (`kf::coreaudio`)

**In one sentence:** Kalibre talks to the Mac's audio interfaces itself,
through CoreAudio, instead of through JUCE.

**Status:** Kalibre's own, no JUCE (decision 0193, layer 6 of stage 2, first
part). The default since 0199 layer 2. The only one since 0199 layer 7, piece 5b: JUCE's and `KALIBRE_JUCE_DEVICES` are gone.
**Code:** `Source/Framework/CoreAudio.*`; given to Kalibre's own device manager ([device-manager.md](device-manager.md)) by
`Source/Engine/OwnAudioDevice.*` · **Tests:** `Tests/App/TestOwnDevices.cpp`
("devices (0193, layer 6)") · **Decision:** 0193

## What it does

Lists the Mac's audio devices the way JUCE does, so Settings shows the same
names, channels, sample rates and buffer sizes. Plays one device: CoreAudio
calls Kalibre on its own real-time thread for each block, and Kalibre's
engine fills the outputs and reads the inputs, one buffer per channel.

The device's audio workgroup (macOS 11 and later) is handed to the engine,
so the graph's worker threads join it and macOS treats them as real-time on
the performance cores (0078), as with JUCE's.

It's given to JUCE's `AudioDeviceManager` as one more kind of device,
"CoreAudio (Kalibre)", so the engine, Settings' audio page and Audio.xml work
unchanged.

## How to use it

```cpp
#include "CoreAudio.h"
namespace ca = kf::coreaudio;

for (auto& d : ca::devices()) { /* d.name, d.outs, d.rates … */ }
ca::bufferSizes (d);        // read from the device now, as JUCE does; d.bufferSizes is the scan's
ca::Stream s;
if (auto error = s.open (ca::defaultOutput(), 48000, 256); error.empty())
    s.start ([] (const float* const* ins, int numIns, float* const* outs, int numOuts, int n) { /* fill outs */ });
s.close();
```

`open` returns a sentence saying why it couldn't (the device is gone, the
rate isn't possible), or nothing. In the app it's the engine's only kind,
"CoreAudio (Kalibre)".

## Threads

Listing, `open`, `start`, `stop` and `close` are for the message thread.
The callback runs on CoreAudio's I/O thread: it copies the device's streams
(interleaved or not) to one buffer per channel and back, allocating and
locking nothing. `stop` returns once that thread has left the callback.

## Each system

Mac only. On Windows and Linux the file is empty and JUCE's devices are
used (WASAPI; ALSA, JACK, and PipeWire through them, are later parts of
layer 6).

## Switches and settings

On by default since 14 December (0199 layer 2): the engine adds and
chooses Kalibre's own CoreAudio when it starts its audio.
Since 0199 layer 7 (piece 5b) there's no way back to JUCE's: the switches
do nothing. An Audio.xml naming JUCE's "CoreAudio" finds the same device by
name.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| No sound, Settings shows the device | It didn't start (another app holds it in hog mode) | Settings' message says why; quit the other app |
| A device called `_KalibrePrivateAggregate_…` in Audio MIDI Setup | Kalibre crashed while an input and output on different devices were joined | It's private to Kalibre and cleared the next time Kalibre opens a joined pair; or delete it there |
| "The audio device … was unplugged." in the message line | The device went while playing | Kalibre moves to another device, as with JUCE's; plug it back and choose it in Settings |
| Kalibre opens at an odd buffer size (15) where JUCE opened at 16 | A buffer size list kept from the scan, caught while the device's range was changing (CI's virtual device, before 13 December) | The sizes are read from the device when asked now (`ca::bufferSizes`); "… a device's buffer sizes are read from it when asked" checks it |
| A short gap when another app changes the sample rate | Kalibre's own starts again at the new rate, as JUCE's does | Nothing to do |

A crash inside it shows `kf::coreaudio::Stream::Impl::play` under
CoreAudio's I/O thread.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. what JUCE said of this Mac's own devices (which can't be kept) was asked only while it was here; the rows' tests now check Kalibre's against the devices themselves, and what JUCE said of the tests' own devices is kept in `Tests/App/References/devices/` and `device/`.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| The same devices, channel names, rates, buffer sizes, default size | "devices … lists the Mac's devices as JUCE's does" | passes | passes |
| Buffer sizes read from the device when asked, not kept from the scan | "devices … a device's buffer sizes are read from it when asked" | passes | passes |
| Blocks of the size asked, on time | "devices … plays the Mac's chosen output" (188 of 256 at 48 kHz in a second) | passes | passes |
| The audio workgroup for the graph's workers | the same test | passes | passes |
| Latency reported (the playhead, recording) | the same test (1,364 samples both) | passes | passes |
| Chosen in Settings, kept in Audio.xml | "devices … the device manager plays through it" | passes | passes |
| An input on another device than the output, joined in a private aggregate device, taken away when closed | "devices … an output and an input on different devices" (listing and opening; latencies 1,800 in, 1,289 out both) | passes | passes |
| Devices plugged in or out: the list follows, Settings told | "devices … a device unplugged while playing" (a private stand-in device) | passes | passes |
| A device unplugged mid-play: quiet, the message, another device | the same test and "… moves to another device when its own is unplugged" | passes | passes |
| A rate changed by another app: started again at it | "… another app changing the device's sample rate" | passes | passes |
| Dropouts counted (`getXRunCount`) | from CoreAudio's overload notice; by hand | passes | passes |

## Measures

None yet: the KalibreBench device measures (more tracks before a dropout
at 64 samples) come once it can be chosen by default.

## History

- 16 December 2026: the only one (0199 layer 7, piece 5b): JUCE's device manager, its devices and the way back to them gone; given to Kalibre's own device manager.
- 14 December 2026: on by default on the Mac (0199 layer 2), JUCE's behind
  `KALIBRE_JUCE_DEVICES=on`; app test "stage 6 (0199, layer 2): on the Mac
  Kalibre's own sound and MIDI ports are used by default…", failing first.

- 12 December 2026: made (0193, layer 6, first part), tested on the
  musician's MacBook Air (speakers and microphone).
- 12 December 2026: an input on another device joined as JUCE joins it;
  devices followed in and out; a rate changed elsewhere followed. The
  MIDI ports are [coremidi.md](coremidi.md).
- 13 December 2026: buffer sizes read from the device when asked, as
  JUCE reads them: CI's Mac had caught its virtual device's range at 15
  to 15 during the scan, so Kalibre's opened at 15 and JUCE's at 16, and
  the latency test failed now and then by one sample.
