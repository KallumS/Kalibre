# 0239. A loud burst never leaves its plug-in

## Context

Trying SINE Player by itself (0237), its second block was now and then numbers
no sound could be: between 183,586 and 10 to the 33rd times full scale, on
eight of its 32 channels, then silence. It's most likely memory it hadn't set.
A sound card plays any of them as loud as it can go, and an effect after it can ring on
from one for minutes. Kalibre silenced what isn't a number (0220), but these are numbers.

The musician asked for a guard (27 December).

## Decision

- **A plug-in's block with any sample 60 dB or more over full scale (1,000
  times it) is made silence**, the whole block, on every channel, as one that isn't a number is (0220).
  It's looked at as it leaves the plug-in, so nothing after it hears it: not the effects, the
  faders, the meters, the card or an export.
- The device is reset and the message line says so: "SINE Player on Harp
  produced a dangerously loud burst, which was silenced, and was restarted."
  If it does it again within ten seconds, it says it was silenced, with Load Again.
- **Not a limiter.** Sound that's only too hot goes through as it is: gains one after another
  reach 40 dB over and are brought back down later, which must stay exact (0081). There's no setting for it.
- **Container and X/Y Morph pass a reset on** to the plug-ins in them. Neither did, so one that broke inside them,
  either way, stayed silent for good. Container's Match Loudness doesn't follow what isn't sound, or it would turn the rest down for a few seconds after a burst.

## Consequences

- Tried with SINE Player itself on the musician's Mac (27 December): with memory filled with huge numbers and let go before
  it started, 3 starts in 15 sent the burst, in the second block each time. Each was silenced, and nothing of it came out.
  Restarted while playing, it kept its instrument and played on.
- One look at each sample does for both checks (`kf::audio::vec::allWithin`), so it costs what the old one did.
- A burst under 60 dB over still gets through. None was seen: the smallest was 105 dB over.
- A sound file's own absurd numbers aren't stopped at the file, only by the first device after it, which is then the one named.
