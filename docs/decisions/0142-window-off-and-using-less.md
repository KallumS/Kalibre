# 0142. Window Off, and using less of the processor and memory

## Context

Asked (28 November): a button on a plug-in's header, near the camera and
bypass, that turns its window off to save memory, off by default. And:
Softube Model 77 and Soundtoys Crystallizer on one track came to 33% of the
processor; could Kalibre work at a low buffer size using as little of the
processor and memory as it can, without breaking anything?

What was found:

- **Helpers spun.** With Use Every Core (0078), every block woke a helper on
  each performance core, and each spun, at full speed, until the whole block
  was done, whether or not there was anything for it. Two plug-ins one after
  the other on one track gave the helpers nothing, and they spun through
  them: a test of such a chain used 3.9 times its own time in processor time
  on four cores. On a fanless MacBook Air every core busy all the time makes
  it slow itself down to stay cool, and the plug-ins run slower.
- **No denormal protection.** Nothing in Kalibre's audio path set the
  processor to treat very small numbers (a reverb's or delay's tail dying
  away) as zero, and computed as they are they're many times slower. JUCE's
  player doesn't set it; Kalibre's helpers didn't either.
- **Undo copied every plug-in's settings.** An undo step is the whole song,
  every plug-in's saved state in it (a sampler's can be megabytes): 500 steps
  of a song with a few big plug-ins could come to gigabytes, and every edit
  copied them all again.
- The plug-in pictures the browser kept (0138) could reach 120 MB.

## Decision

- **Window Off** (an eye, on every plug-in's header beside the camera):
  `Device::windowOff`, kept with the song, off by default (every plug-in shows
  its window, as before). On, the panel lets go of the plug-in's window, which
  frees what the window holds; the plug-in plays on; the panel says so, and ⧉
  is greyed. Turning it on or off is an undo step. The camera still works: the
  window is made for the picture and let go of again.
- **Helpers sleep** (`ParallelGraph`): a helper with nothing ready spins for
  50 microseconds, then sleeps until a node is ready or the block is done
  (`Plan::park`, woken by `push` and by the block's last node). It says it's
  asleep before it looks one last time, so a node pushed meanwhile always
  wakes it. The audio thread never sleeps. Tested: the chain now uses 1.5
  times its time (3.9 before), and four tracks of heavy plug-ins are still
  three times faster on every core than on one.
- **Very small numbers flushed to zero** (`ScopedNoDenormals`) on the audio
  device's thread, on every helper for its whole life, in the graph wherever
  it's played (a render's thread too), and in offline effects.
- **Plug-in states shared** (`Core/SharedText.h`): a device's state, B
  settings and ARA state are kept in a `SharedText`, which copies share; a
  new state replaces it for that copy alone. A song and its 500 undo steps
  hold each state once, and an edit copies pointers, not megabytes. In the
  file it's the same text as before. Tested: 300 edits of a song with a 4 MB
  state hold it once; saved and opened unchanged.
- **The browser's pictures**: at most 40 held, each no bigger than 600 by 280
  (about 25 MB at most).

## Consequences

- Most of a heavy plug-in's cost is its own: Kalibre can't make Model 77
  cheaper, only stop adding to it. With Window Off, it doesn't draw either.
- A helper woken from sleep starts a few microseconds later than a spinning
  one would have: where tracks do run side by side, the first work after a
  long chain may begin a little later. The speed-up test says it's still
  three times faster.
- Asked after (28 November): is a plug-in's window drawn when it's scrolled
  out of the rack's view? No, already: the panel hides its window's clip once
  none of it is in view (0058), which hides the native view on the Mac
  (NSViewComponent), the child window on Windows and the embedded window on
  Linux, and nothing hidden is drawn; nor while the rack itself is hidden.
  On the Mac the plug-in's own view sits inside the hidden clipping view:
  not drawn, though the plug-in isn't told. 1.5.3 hid the plug-in's own view
  too; the musician found (29 November) that a plug-in hidden and shown again
  as it was first placed ignored the clip's scale, drawn full size and cut
  off (Model 77 at 65%). 1.5.4 undoes it: the plug-in's view is never hidden
  by Kalibre, only what holds it. The test asks whether the plug-in's view
  can be drawn (`PluginClip::contentOnScreen`: on the Mac, nothing above it
  hidden). Its window is still
  made, so it still takes memory: Window Off lets go of that. A test says so
  (five plug-ins in a window, scrolled end to end, and the rack hidden); its
  first run on the Mac found the difference.
- Not tried on the musician's Mac yet: the 33% is to be measured again there.
