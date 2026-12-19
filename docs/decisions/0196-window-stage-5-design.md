# 0196. The window (stage 5): the heavy views drawn by the graphics card first, measured on screen

## Context

Stage 5 of Kalibre's own framework (`docs/research/OWN-FRAMEWORK.md`), the
largest: JUCE's drawing, windows and controls are about 260,000 lines, and
the riskiest (text input in every language, screen readers, high-DPI
screens, menus and file panels that look native). The plan splits it:
5a, the heavy views drawn on the graphics card inside today's windows,
where the speed is; 5b, the rest, only once 5a is done and its gain clear.

Every view draws today through JUCE's `Graphics`, in software (Core
Graphics on the Mac). The benchmark's window numbers (0191) are JUCE's
software drawing into a picture: 20 ms for each of the arrangement of the
5,000-track song, its 100,000-note clip in the piano roll, and the mixer.
They don't say what the musician sees on screen, so stage 5 starts by
measuring that. The heavy views use few of `Graphics`' calls (counted on
13 December): colours, rectangles (plain and rounded, filled and
outlined), ellipses, paths (filled and stroked), lines, text in a box,
clipping and saved states. Arrangement 213 calls, piano roll 106,
meters 48.

## Decision

5a in six layers, in order, each built, tested and documented before the
next, as in stages 1 to 4:

1. **Measured on screen.** The real window, on the real screen, through
   JUCE's drawing as today: the time each frame takes to draw and how many
   frames a second reach the screen, while the 5,000-track arrangement
   scrolls, the 100,000-note piano roll scrolls, and the mixer's meters
   move at 128 tracks. Added to KalibreBench (`screen.*`) and to the app
   tests where a screen is there.
2. **`kf::draw`: one way to draw** (`Source/Framework/Draw.*`): a canvas
   with the calls the heavy views use, and a list it records them into.
   The arrangement, the piano roll, the meters and the waveforms draw
   through it; played back through JUCE's `Graphics` it gives the same
   pictures as today, byte for byte (KalibreRender's pictures compared).
3. **The Mac's graphics card** (`kf::gpu`, Metal): the recorded list drawn
   by Metal into a layer of the view's own, inside today's window:
   rectangles and rounded rectangles as instances of one shape, paths cut
   into triangles, text from a cache of glyphs drawn once by Core Text.
   Proved against layer 2's software pictures (every pixel within the
   edges' smoothing) and measured on screen against layer 1.
4. **Windows**: the same on Direct3D 11.
5. **Linux**: the same on OpenGL 3.3 (Vulkan is far more code for these
   shapes, and OpenGL is what every Linux desktop draws with); proved on
   CI's Linux under its software OpenGL.
6. **Switched over**: the graphics card by default once its parity list is
   green on all three, software kept behind `KALIBRE_SOFTWARE_DRAWING=on`
   for a few builds.

What isn't changed in 5a: what the views draw, their mouse rules (0009),
their colours from `Theme.h` (0132); only how the pixels are made.
5b (Kalibre's own windows, controls, text and menus on AppKit, Win32 and
X11/Wayland, with accessibility from the start) gets its own record once
5a's numbers are in, as the plan says.

## Consequences

- The heavy views' drawing leaves the main thread's software rasteriser:
  scrolling a 5,000-track song should keep up with the screen. Measured,
  not assumed: a layer that's slower isn't switched on.
- A second way of drawing is code to keep: layer 2's list keeps the views
  written once, whichever draws them.
- Text drawn from a glyph cache can differ from Core Text's own in the
  last fraction of a pixel; the parity list says how much is allowed.

## Progress

- Layer 1 (13 December): `KalibreBench --screen` and `screen.*` in every
  run. On the musician's Mac (Release, 60 Hz): the arrangement of 5,000
  tracks 1.5 ms a frame (56 frames a second), the mixer 4.7 ms (60), the
  piano roll with a 100,000-note clip **448 ms (1.4 a second)**: it draws
  every note, on screen or not. The software drawing keeps up wherever it
  draws only what's seen; layer 2's list lets a test count what's drawn.
- Layer 2 (13 December): `kf::draw` (`Canvas`, `List`), `JuceCanvas` and
  `Pen` (Source/App/DrawJuce.*); the arrangement, the piano roll and the
  meters draw through it. KalibreRender's 105 pictures are the same byte
  for byte (bar the 10 that move by themselves), and a test plays a kept
  list back to JUCE's own picture. Counting the calls found the views
  drew every note of a clip, seen or not: a test (20,000 notes, 47 seen)
  failed, and now passes. On screen the piano roll went from 448 to 229 ms
  a frame; the rest is real: zoomed out, all 100,000 notes are on screen,
  about 70 to a column of pixels, and Core Graphics makes a colour for
  each (ColorSync's profile looked up every time). That's layer 3's work.
  Also found: KalibreRender wrote the musician's real settings and an
  autosave when run on the Mac; its folders are now a scratch folder's.
- Layer 3 (13 December): `kf::gpu` (`Batch`, the Metal renderer) and
  `CardDrawing`; behind `KALIBRE_CARD_DRAWING=on`. Within the edges'
  smoothing of JUCE's pictures (at most 22 of 255; 0.07% of the piano
  roll's pixels more than 8 apart). Measured on screen, every frame on the
  card cost a fixed 3 to 4 ms (the picture made, copied back, put on
  screen), more than the software's 1.5 ms arrangement: so a frame's calls
  are kept first and only frames of 4,000 calls or more go to the card.
  Then: arrangement 2.2 ms, mixer 4.9 ms (as before, within the noise),
  the 100,000-note piano roll 27 ms, 30 frames a second (229 ms, 2 before).
  The picture is copied back rather than shown by Metal itself, so the
  views' children (the track headers) and everything over them stay as
  they are; a layer of Metal's own in the window is 5b's.
- Layer 4 (13 December): Direct3D 11 on Windows (`GpuD3D11.cpp`), the
  same shaders in HLSL and the same steps; Windows' software Direct3D
  (WARP) where there's no card, for the tests, with `onCard()` false so
  the app draws with JUCE there. On CI's Windows the core tests pass and
  the views are within the edges' smoothing of JUCE's: 0.066%, 0.001% and
  0% of pixels more than 8 of 255 apart, the most 15, 22 and 3, as the
  Mac's.
- Layer 5 (13 December): OpenGL 3.3 on Linux (`GpuOpenGL.cpp`), through
  EGL opened when needed (the desktop's display, or Mesa's surfaceless one
  without a desktop), no OpenGL headers or link. The Mac builds it too,
  through CGL, so its tests draw with Metal and OpenGL, and
  `KALIBRE_CARD_RENDERER=opengl` draws the real views with it: the same
  numbers as Metal's. A new test, text pictures land the right way up.
  CI's Linux (Mesa's software OpenGL) let a scissored shape into the pixel
  left of the scissor; the shaders cut to the clip themselves. CI sets
  `KALIBRE_EXPECT_CARD=on`, so a renderer that doesn't start fails.
- Layer 6 (13 December): switched over. The card is on by default on all
  three; `KALIBRE_SOFTWARE_DRAWING=on` draws with JUCE alone. Measuring
  the switch found layer 3's way, every frame's calls kept first, cost a
  light frame 0.7 ms (the arrangement 2.2 ms against JUCE's 1.5), against
  this decision's "a layer that's slower isn't switched on". So nothing is
  kept now: JUCE draws a frame, counted and timed (`kf::draw::Counted`,
  `CountedJuce`), and a frame the software takes longer over than the card
  sends the next to the card, which keeps them while the software, from
  the view's own time a call, would be slower. A frame turning heavy part
  way is finished by the card over what JUCE began (if it began by
  covering the view), so it never waits for the software; a view's first
  frame is JUCE's all through (stopping it left JUCE's text drawing
  unready and every later frame 0.6 ms slower: a clock read in the loop
  was suspected first, and wasn't it). The card draws only the part of a
  view JUCE asks for (`kf::draw::Moved`). The card is made ready once the
  window is up. On the Mac: the arrangement's median frame 1.32 to 1.40
  ms (JUCE's 1.38 to 1.40), the 100,000-note piano roll 48 to 51 ms a heavy
  frame (JUCE's 220), the mixer as before; the views' tests pass with the
  card by default and with every frame on it. 5a is done; 5b (Kalibre's
  own windows, controls, text and menus) next, with a record of its own.
