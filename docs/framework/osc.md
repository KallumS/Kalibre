# Open Sound Control (`kf::osc`)

**In one sentence:** what a control surface app (TouchOSC, Lemur, Open
Stage Control, a script) says to Kalibre over the network, and what Kalibre
says back to it, read and written as JUCE's OSC did, byte for byte.

**Status:** Kalibre's own, no JUCE (0199, layer 6, its fifth piece); proved
against JUCE's `juce_osc` byte for byte and rule for rule; the control
surfaces' OSC (`Surfaces`) uses it in place of JUCE's.
**Code:** `Source/Framework/Osc.h`, `Osc.cpp` · **Tests:** the four
"stage 6 (0199, layer 6): …OSC…" tests (`Tests/App/TestOwnNetwork.cpp`),
"surfaces: OSC moves the transport and the tracks" · **Decision:** 0199

## What it does

OSC is how an app on a phone, a tablet or another computer moves Kalibre's
transport and faders (Settings > Control Surfaces, decision 0129): each
datagram holds a message, an address such as `/kalibre/track/2/volume` and
its values, or a bundle, a time and messages or bundles. Kalibre answers on
the reply port so the app's faders follow.

- `kf::osc::Message`, `Bundle`, `Argument`: OSC 1.0's types as JUCE's has
  them: 32-bit whole numbers (`i`), floats (`f`), text (`s`), blobs of bytes
  (`b`) and colours (`r`); nothing else.
- `kf::osc::Address` and `AddressPattern`: what may be in one, and the
  matching (`?`, `*`, `[a-z]`, `[!abc]`, `{one,two}`), JUCE's quirks and all.
- `kf::osc::write` and `kf::osc::read`: a message or a bundle as bytes and
  back, JUCE's `OSCOutputStream` and `OSCInputStream`.
- `kf::osc::Sender` and `kf::osc::Receiver`: sending to a host and port, and
  listening on a port, on Kalibre's own datagrams (`kf::DatagramSocket`,
  [sockets.md](sockets.md)).

It replaced `juce_osc` (25 uses, all in `Surfaces`).

## How to use it

```cpp
kf::osc::Receiver in;
in.onMessage = [] (const kf::osc::Message& m) { /* on the message thread */ };
if (! in.connect (9000)) { /* the port is someone else's */ }

kf::osc::Sender out;
out.connect ("192.168.1.20", 9001);
out.send (kf::osc::Message (kf::osc::AddressPattern ("/kalibre/tempo"), kf::osc::Argument (120.0f)));

const auto bytes = kf::osc::write (message);             // "" if its address isn't one
const auto back = kf::osc::read (bytes.data(), bytes.size());   // nothing if it isn't right
```

- `Receiver`: `onMessage` and `onBundle` on the message thread (JUCE's
  `MessageLoopCallback`), `onMessageNow` and `onBundleNow` on the receiver's
  own thread (`RealtimeCallback`), `addListener (address, call, onMessageThread)`
  for one address, `onFormatError` for a packet that isn't right.
- `Address` and `AddressPattern` say `isValid()` where JUCE's threw.
- `Message::getArgument`, `Argument::isFloat32`, `getFloat32`… as JUCE's
  names; asking a float for its text gives an empty one, not a crash.

## Threads

The receiver reads on its own thread ("Kalibre OSC"); `onMessage` and
`onBundle` are posted to the message thread and skipped if the receiver has
gone by then. `Sender` may be called from any one thread at a time. Not for
the audio thread: messages hold text and grow.

## Each system

The same on all three: bytes are big-endian by hand, the socket is
[sockets.md](sockets.md)'s.

## Switches and settings

None: Kalibre's own is the only one; JUCE's is gone from Kalibre's code.
The ports are the musician's (Settings > Control Surfaces).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| "OSC couldn't listen on port …" in the message line | Another program has the port | Choose another port in Settings > Control Surfaces |
| The app's faders don't follow | The reply host or port is wrong, or a firewall drops it | Check the reply host and port; OSC is datagrams, nothing says it arrived |
| A message is ignored | Its address isn't one Kalibre knows, it came in a bundle (Kalibre acts on single messages only, as before), or the packet isn't right | `onFormatError` sees spoilt packets; the address list is in USER-GUIDE.md |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/network/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Messages and bundles written: the same bytes, 3,000 made by chance (every type, empty and long text and blobs, bundles in bundles, time tags) | "stage 6 (0199, layer 6): kf's OSC messages and bundles are JUCE's to the byte, and each reads the other's, on 3,000 made by chance (time tags too)" | passes | passes |
| Each reads what the other wrote, as made | the same test | passes | passes (JUCE's can't read an empty blob at a packet's very end; neither can Kalibre's, as JUCE's) |
| Spoilt packets: cut short, bytes changed, sizes wrong, unknown types, broken text, bundles 64 and 65 deep | "stage 6 (0199, layer 6): spoilt OSC packets are read as JUCE reads them: …" | passes | passes (the same answer every time) |
| Addresses and patterns made and matched, 60,000 by chance, the quirks too | "stage 6 (0199, layer 6): OSC addresses and patterns are made and matched as JUCE's: …" | passes | passes |
| Sending to JUCE's receiver and hearing JUCE's sender, on the message thread and at once | "stage 6 (0199, layer 6): kf's OSC sender and receiver talk to JUCE's on this computer, …" | passes | passes |
| The transport and tracks moved by OSC | "surfaces: OSC moves the transport and the tracks" | passes | passes |

Not copied from JUCE's: a read error (-1) taken for a huge packet by JUCE's
receiver; Kalibre's reads only what came.

Since piece 8 of layer 7 (20 December), JUCE's answers are kept
(`Tests/App/References/network/`): the cases are made in Kalibre's types,
JUCE's copies made of them while JUCE is here; for each, JUCE's bytes and
what JUCE's own receiver made of Kalibre's (`osc-written.txt`), JUCE's
reading of each spoilt packet (`osc-spoilt.txt`), of each pattern and
address (`osc-patterns.txt`) and of each time tag (`time-tags.txt`), a
line a case as its fingerprint. Kalibre's sender and receiver talk to
each other as well as to JUCE's, so they're still checked once JUCE is
gone.

## Measures

None: a message is a few bytes, read in microseconds.

## History

- 15 December 2026, Build 0 (local): written and proved against JUCE's on
  this Mac (0199, layer 6, piece 5); `Surfaces` moved onto it.
- 21 December 2026 (0201): `Osc.cpp` written again for Kalibre, not after
  JUCE's code; the same bytes and matches (3,000 packets, the spoilt ones and
  60,000 patterns as before; the surfaces' tests pass unchanged).
