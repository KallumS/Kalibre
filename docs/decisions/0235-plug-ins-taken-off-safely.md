# 0235. Plug-ins taken off their track safely

## Context

24 December: every plug-in on the musician's Mac was put on a track in 1.0.0,
looked at and taken off. Kalibre crashed four times. Two came from taking
plug-ins off:

- **Roland's XV-5080**, taken off by an AI agent while ZENOLOGY's "not
  authorised" message was open. A message like that runs a loop of its own
  inside whatever the plug-in was doing. A click can't get past it, but
  an agent's request, and Kalibre's clearing away of old plug-ins, could.
- **Melodya**, just after it was taken off. It takes up to a second to close
  its window, and a thread of its own goes on queuing jobs for that window
  meanwhile. They run once it's gone, and crash.

Repeating Melodya found another: opened again, it asked for a bigger window
from inside its last ask, bigger each time, until macOS stopped Kalibre.

## Decision

- **While a plug-in's message is open, no plug-in is deleted**
  (`kf::app::system::messageOpen`, `Engine::letGoOfOld`), and an agent asking
  for a change is told "A message is open in Kalibre. Close it, then try
  again." It can still look.
- **MusicDevelopments' windows (Melodya, MIDIMutator, RapidComposer) are never
  closed while Kalibre runs** (`KeptViews`): hidden, and the same one shown again
  when it's next wanted. Taken off its track, the plug-in is kept, silent, until
  Kalibre quits. It costs the memory it has.
- **An ask for another size from inside the last one is refused**
  (`Vst3Host.cpp`, `telling`).
- **A plug-in taken off is told its window's going while it's still in Kalibre's**,
  as 0186 says. The rack took its panel out of the window first.

## What was tried and left

Melodya's window hidden first and closed a moment later, taken out of the
window first, or its keys taken from it: it still crashed about one time in
fifty, as with nothing done.

## Not Kalibre's to mend

- **SGX-2** crashes as macOS loads it, once more than 200 others have been
  loaded in one sitting. It does so without Kalibre too.
- **ADSR Sample Manager** crashed about 40 seconds after it was taken off, in a
  background download of its own. In a helper of its own (0192), only the helper goes.
- MusicDevelopments' plug-ins inside a container (0126, 0127) are still
  closed as others are when their container is taken off.
