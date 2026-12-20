# The graphics card (`kf::gpu`)

**In one sentence:** when a view has a lot to draw, the graphics card draws
it, so a piano roll full of notes keeps moving instead of stalling.

**Status:** on by default (0196, layer 6): Metal on the Mac (layer 3),
Direct3D 11 on Windows (layer 4), OpenGL 3.3 on Linux (layer 5);
`KALIBRE_SOFTWARE_DRAWING=on` draws everything in software (the system's
own drawing, [draw.md](draw.md); JUCE's until 0199 layer 7), as before.
In Kalibre's own window (`kf::gpu::ViewDrawing`, 0199 layer 7, piece 8):
JUCE's carrier did this until piece 7 took it out of the app, and with it
the card (Builds 905 to 909 drew the heavy views in software only); it's
the window's now, on Kalibre's own canvas.
**Code:** `Source/Framework/Gpu.*`, `GpuView.*` (`ViewDrawing`), `GpuMetal.mm`, `GpuD3D11.cpp`, `GpuOpenGL.cpp`;
`Window::paintView` asks it for a view marked `View::setDrawnOnCard` (the tests'
JUCE carrier's `CardDrawing` shared its renderer until piece 8, step e) · **Tests:** `Tests/Framework/TestGpu.cpp`, `Tests/Framework/TestWindow.cpp`
("a view marked heavy is drawn on the graphics card in Kalibre's own window"),
`Tests/App/TestOwnDraw.cpp` · **Decision:** 0196

## What it does

The arrangement, the piano roll and the meters draw through `kf::draw`
([draw.md](draw.md)). Each frame goes where it's drawn the quicker,
measured as the view draws (`ViewDrawing`, layer 6; the window keeps one
under a view's children and one over them, `View::cardDrawing`):

- The software (the system's own canvas, as Kalibre's window draws) draws
  it as before, its calls counted (`CountedSoftware`) and the frame
  timed. Nothing is kept, so a light frame costs what it did without the
  card.
- A frame that takes the software longer than the card takes (and a
  quarter more) sends the next frames to the card. One that passes, part
  way, as many calls as the software draws in the card's time is finished
  by the card at once, drawn over what the software began, if it began by covering
  the whole view with an opaque colour (else the next frame is the card's).
  A view's first frame is always the software's all through: stopping it part way
  left JUCE's text drawing unready and the arrangement's later frames 0.6
  ms slower.
- On the card, a view stays while the software, from the view's own time a
  call, would be slower than the card (less a fifth: a frame near the line
  doesn't go back and forth).
- The card draws only the part of the view the window asks for (a strip by the
  playhead, say), in a picture that size (`kf::draw::Moved`), put back on
  whole pixels where it belongs.

On the card:

- a `kf::gpu::Batch` turns them into shapes, one small square each for the
  card, which works out how much of every pixel the shape covers (exactly
  for rectangles, as Core Graphics does; from the distance to the edge for
  rounded rectangles, ellipses and lines), into filled paths (counted with
  the stencil, so a shape that crosses itself fills as JUCE's does), and
  into pictures of text, drawn once by the system's own text drawing
  (`kf::gpu::textPixels`: Core Graphics, Direct2D, Cairo) and kept between
  frames;
- the renderer (Metal on the Mac, Direct3D 11 on Windows, OpenGL on
  Linux) draws the batch, four samples a pixel, and hands the picture back;
  the window puts it where the view is (`Canvas::drawPicture`, on whole
  pixels at the screen's scale). All three use the same shaders, written
  three times (Metal's language, HLSL, GLSL), and the same steps.

The card's own cost (a picture made, copied back and put on screen) is 3
to 4 ms a frame on a Retina screen, more than the software takes for a
light frame: that's why each frame is measured, not sent to the card
because there's one.

## How to use it

Nothing to do in a view beyond saying it's heavy: the window asks its
`ViewDrawing` first.

```cpp
roll.setDrawnOnCard (true);   // the window draws its paint() on the card when that's quicker

// For tests: into pixels, without a screen.
kf::gpu::Pixels out;
kf::gpu::ViewDrawing().render (width, height, 2.0f, [&] (kf::draw::Canvas& c) { Pen g (c); view.draw (g); }, out);
```

`kf::gpu::makeRenderer()` is nullptr where there's no card to draw with: the views draw as before. On a Windows computer without a graphics card
it is Windows' own software Direct3D (WARP), on Linux Mesa's software
OpenGL (llvmpipe): the tests draw with them, but `onCard()` is false and
the views draw in software, which is quicker there.

`kf::gpu::makeOpenGLRenderer()` is Linux's renderer; the Mac builds it too
(through CGL), so the core tests draw every shape with Metal and OpenGL
where Kalibre is made, and `KALIBRE_CARD_RENDERER=opengl` makes the app
(and its tests) draw the real views with it.

## Threads

The message thread. The renderer waits for the card to finish each frame.

## Each system

Mac: Metal, on the Apple silicon Macs Kalibre is for (the card's memory is
the computer's, so the picture comes back without a copy across).
Windows: Direct3D 11 (feature level 11.0, Windows 7 and later with its
update; every Windows 10 and 11). Its shaders are compiled when Kalibre
first draws on the card (`D3DCompile`, part of Windows). If the card is lost
(a driver update, the card reset), the next frame starts the renderer
again; that frame is drawn in software.
Linux: OpenGL 3.3 core, through EGL, both opened when the renderer starts
(`libEGL.so.1`; no OpenGL headers or library at build time). On a desktop
(X11 or Wayland) the desktop's display; without one (a terminal, CI) Mesa's
"surfaceless" display, the card through its render node or Mesa's software
OpenGL. The renderer's context is made current only while it draws, and
whatever was current is put back. OpenGL counts rows from the bottom: the
shaders turn the shapes' rows round and the picture is read back upside
down and turned. 3.3 has no "first instance", so the shapes' attributes
are pointed at each step's first shape.

## Switches and settings

- `KALIBRE_SOFTWARE_DRAWING=on`: every frame drawn in software, as before
  layer 6 (if something draws wrongly, try this, and say so).
- `KALIBRE_CARD_FROM=n`: by calls rather than time: a frame of n calls or
  more goes to the card (0: every frame), until one has fewer than half.
  `ViewDrawing::from` does the same for one view (the tests: `view.cardDrawing().from`).
- `KALIBRE_CARD_DRAWING=on`: what switched it on before layer 6; no longer
  needed.
- `KALIBRE_CARD_RENDERER=opengl`: OpenGL in place of the system's own
  (Metal on the Mac): Linux's renderer tried on the real views.
- `KALIBRE_EXPECT_CARD=on` (CI): the card tests fail where no renderer starts.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A view looks wrong, or flickers, with the card | A renderer's fault the tests don't cover | `KALIBRE_SOFTWARE_DRAWING=on` draws in software; then compare, and app test "draw (0196" |
| The window pauses for a moment as Kalibre opens | The card's renderer was made on the window's thread (its shaders compiled: 45 to 330 ms on the musician's Mac, more on CI's) | Made on a thread of its own since 13 December (`ViewDrawing::getReady`); the views draw in software until it's ready. App test "draw (0196, layer 6): the window isn't held while the graphics card gets ready..." |
| A view is slow on a computer whose card is slow | The card's time is measured: a view goes back to the software while it would be the quicker | Nothing; `KALIBRE_SOFTWARE_DRAWING=on` to rule it out |
| The arrangement, piano roll or meters slow with a lot in view, though the card is there | Kalibre's own window not asking the card (Builds 905 to 909: JUCE's carrier, which did, was gone) | Core test "window (0196 layer 6, 0199 layer 7 piece 8): a view marked heavy is drawn on the graphics card..." |
| A view looks slightly different with the card on | The card smooths edges from the distance to them; Core Graphics by area | App test "draw (0196, layer 3) ... within its edges' smoothing": up to 22 of 255 at an edge |
| A view is blank or old with the card on | The card couldn't draw (no Metal device, a command failed): `render` returned false | The view falls back to the software's drawing; check `KalibreTests "gpu (0196"` |
| The Mac: "kf: Metal's shaders didn't compile" on stderr, and nothing drawn by Metal | A line in the shaders' text (`shaders` in `GpuMetal.mm`) the card can't compile: Build 906's was an `#include <algorithm>` put there by hand, which a Mac with OpenGL hid | Core test "gpu (0196, layer 3): on the Mac the graphics card draws by Metal…"; `tools/std_includes.py` skips raw text |
| Windows: the views never draw on the card | No Direct3D 11 card (`makeRenderer` fell back to WARP, `onCard()` false), or 4x multisampling refused | Core test "gpu (0196" prints "drawn by ..." with the renderer's name |
| Windows: a frame drawn in software now and then | The card was lost (driver update, reset): the renderer starts again | Nothing: the next frame is the card's |
| Linux: the views never draw on the card | No `libEGL.so.1` or Mesa's EGL (`libegl1`, `libegl-mesa0`), no OpenGL 3.3 core, or the card is Mesa's software (`onCard()` false) | Core test "gpu (0196" prints "drawn by OpenGL (...)" with the card's name; an OpenGL shader that won't compile is written to stderr |
| Linux: a shape spills a pixel past where it's clipped | Mesa's software OpenGL applied the scissor to the pixel left of it (half its samples) | The shaders discard what's outside the step's clip (`clip` uniform); core test "gpu (0196, layer 3) ... inside its clip only" |
| Linux: a dialog or another OpenGL view draws wrongly after the card drew | The renderer left its context current | It puts back what was current after each frame; check `restore()` |
| The plug-in tests crash after a build change | `enable_language(OBJCXX)` in CMake changed how the test plug-ins built | Leave it out: `GpuMetal.mm` compiles as C++ by its extension |

## Parity

**JUCE gone (0199 layer 7, piece 9, 20 December).** "JUCE's" says what JUCE did then. JUCE's pictures are kept in `Tests/App/References/draw/` (a file per system), and the tests hold Kalibre's software drawing to them now, and the card to the software.

| Feature | Checked by | JUCE's | Kalibre's |
| --- | --- | --- | --- |
| Whole-pixel rectangles, half-covered pixels, see-through colours, clipping | core test "gpu (0196, layer 3): ... exactly", every renderer | as drawn | exactly the same values (Metal and OpenGL on the Mac) |
| Text pictures: where, which way up, see-through | core test "gpu (0196, layer 5): a text picture lands ...", every renderer | as made | pixel for pixel (Metal and OpenGL on the Mac) |
| A view's pictures (`drawPicture`): its own size, stretched, see-through | core test "draw (0197, layer 2): a picture is kept by a list, moved, and drawn by the graphics card...", every renderer | JUCE's `drawImage` | pixel for pixel at its own size; stretched, smoothed (made once on the processor and kept, as text is, so no renderer changed) |
| Rounded rectangles, ellipses, lines, filled paths (crossing ones too) | core test "gpu (0196, layer 3): rounded rectangles ..." | as drawn | covered where they should be, edges smoothed |
| The piano roll, the arrangement, the meters | app test "draw (0196, layer 3)": card against the software (Kalibre's own canvas, its words the system's, since piece 8; JUCE's software before) | the pictures | Metal on the Mac: 0.047%, 0% and 0.007% of pixels more than 8 of 255 apart; the most 36, 9 and 42 (against JUCE's: 0.07%, 0.001%, 0%; Direct3D 11 on CI's Windows: 0.066%, 0.001%, 0%) |
| The software's pictures of them against JUCE's | app test "draw (0196, layer 2): ... JUCE's kept ones": JUCE's pictures kept in `Tests/App/References/draw/` | the pictures | 0.018%, 0.032% and 0.16% of pixels more than 96 of 255 from JUCE's (words' edges); no more than 0.3% allowed (the piano roll's notes drawn hollow: 0.98%) |
| A heavy view in Kalibre's own window | core test "window (0196 layer 6, 0199 layer 7 piece 8): a view marked heavy ..."; app test "draw (0197, layer 2): a view inside another, marked heavy ..." | JUCE's carrier drew it on the card | the window does: one picture where the view is, at the screen's scale, the squares to the value |
| The same core tests on Windows and Linux | core tests "gpu (0196" on CI, `KALIBRE_EXPECT_CARD=on` | as drawn | Direct3D 11 on CI's Windows: pass. Mesa's software OpenGL (llvmpipe) on CI's Linux: a scissored shape spilt half a pixel left of the scissor; the OpenGL shaders now cut to the clip themselves |
| Their app tests with every frame on the card | the piano roll, arrangement, meters, tools, window and pictures tests with `KALIBRE_CARD_FROM=0` (layer 6: and by default) | pass | pass (bar "own hosting, VST3: apart, its own window", which fails on the Mac when run alone with or without the card, before layer 6 too, and passes in its group and on CI) |
| Speed on screen (5,000 tracks, a 100,000-note clip) | `KalibreBench --screen` | 1.5 / 229 / 4.7 ms a frame | layer 3: 2.2 / **27** / 4.9 ms; layer 6 (by time, nothing kept): 1.6 / **48** / 4.9 ms, the arrangement's median frame 1.40 ms as JUCE's 1.38 (see below) |
| A light frame costs what it did | app test "draw (0196, layer 6): a light frame is the software's ..."; the arrangement on screen | JUCE's | drawn by the software, counted only; the arrangement's median frame 1.32 to 1.40 ms, JUCE's own 1.38 to 1.40 |
| Only the part asked for | app test "draw (0196, layer 6): when the window asks for only part ..." | the software's pixels there | the same to the value, nothing outside it |
| A view turning heavy never waits for the software | app test "draw (0196, layer 6): a view that paints its whole background first ..." | (JUCE draws it all) | finished by the card part way; the canvas's state put back |

## History

- 13 December 2026: made (0196, layer 3): the batch, the Metal renderer,
  `CardDrawing`; heavy frames only.
- 13 December 2026: Direct3D 11 on Windows (layer 4), WARP for the tests
  where there's no card.
- 13 December 2026: OpenGL 3.3 on Linux (layer 5), through EGL, built on
  the Mac too for its tests.
- 13 December 2026: on by default (layer 6), each frame where it's quicker,
  measured; only the part asked for; nothing kept for a light frame.
- 13 December 2026: a view's own pictures (0197, layer 2): drawn as text
  is, its pixels one for one; a picture at another size or opacity made so
  once, smoothed, on the processor, and kept, only the part that can be seen.
- 19 December 2026: Build 906 found no Metal on CI's Mac: an `#include`
  put inside the shaders' text (0199 layer 7) stopped them compiling, and
  every Mac drew without Metal (this one by OpenGL, unnoticed); taken
  out, its error now said, and a test that the Mac draws by Metal.

## The piano roll's number

The benchmark's `screen.pianoRoll.draw` is all that's painted in one
screen refresh, averaged. Layer 3's 27 ms and layer 6's 48 ms are the
same work a heavy frame (the card's 48 to 51 ms for 175,000 shapes in
both, measured frame by frame); they differ in how many light refreshes
(the view's other parts) fall in the window. Against JUCE alone it's 220
ms, 2 frames a second: the card's is four to five times quicker either way.
- 13 December 2026: the renderer made on a thread of its own as the window
  opens (`CardDrawing::getReady`), not on the window's: making it held the
  window 45 to 330 ms, and on CI's Mac long enough that a test's click wasn't
  answered in time ("transport: Go to End..."). Until it's ready the views
  draw in software (`rendererIfReady`).
- 20 December 2026 (0199 layer 7, piece 8): the card's drawing moved into
  Kalibre's own window (`kf::gpu::ViewDrawing`, `Window::paintView`). JUCE's
  carrier had done it (`CardDrawing`), and piece 7 took the carrier out of
  the app: Builds 905 to 909 drew the arrangement, the piano roll and the
  meters in software only, found when TestOwnDraw came off JUCE. Its text
  pictures are the system's own drawing now (`textPixels`), and its tests
  hold the card to Kalibre's own software drawing, and that to JUCE's
  pictures, kept.
