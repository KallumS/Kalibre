# The graphics card (`kf::gpu`)

**In one sentence:** when a view has a lot to draw, the graphics card draws
it, so a piano roll full of notes keeps moving instead of stalling.

**Status:** Metal on the Mac (0196, layer 3), Direct3D 11 on Windows
(layer 4), OpenGL 3.3 on Linux (layer 5); off unless `KALIBRE_CARD_DRAWING=on`.
**Code:** `Source/Framework/Gpu.*`, `GpuMetal.mm`, `GpuD3D11.cpp`, `GpuOpenGL.cpp`,
`Source/App/DrawJuce.*` (`CardDrawing`) · **Tests:** `Tests/Framework/TestGpu.cpp`,
`Tests/App/TestOwnDraw.cpp` · **Decision:** 0196

## What it does

The arrangement, the piano roll and the meters draw through `kf::draw`
([draw.md](draw.md)). With the card on, each frame's calls are kept first;
when there are many (4,000 or more, `cardFrom`), they go to the card:

- a `kf::gpu::Batch` turns them into shapes, one small square each for the
  card, which works out how much of every pixel the shape covers (exactly
  for rectangles, as Core Graphics does; from the distance to the edge for
  rounded rectangles, ellipses and lines), into filled paths (counted with
  the stencil, so a shape that crosses itself fills as JUCE's does), and
  into pictures of text, drawn once by the Mac's own text drawing and kept
  between frames;
- the renderer (Metal on the Mac, Direct3D 11 on Windows, OpenGL on
  Linux) draws the batch, four samples a pixel, and hands the picture back;
  JUCE puts it where the view is. All three use the same shaders, written
  three times (Metal's language, HLSL, GLSL), and the same steps.

Fewer calls are drawn by JUCE as before: the card's own cost (a picture
made, copied back and put on screen) is 3 to 4 ms a frame on a Retina
screen, more than the software takes for a light frame.

## How to use it

Nothing to do in a view beyond `draw (Pen&)`: the view's `paint` asks its
`CardDrawing` first.

```cpp
void PianoRoll::paint (juce::Graphics& graphics)
{
    if (card.paint (graphics, *this, [this] (Pen& g) { draw (g); })) return;
    // ... JUCE's drawing as before
}

// For tests: into pixels, without a screen.
kf::gpu::Pixels out;
CardDrawing().render (width, height, 2.0f, false, [&] (Pen& g) { view.draw (g); }, out);
```

`kf::gpu::makeRenderer()` is nullptr where there's no card to draw with: the views draw as before. On a Windows computer without a graphics card
it is Windows' own software Direct3D (WARP), on Linux Mesa's software
OpenGL (llvmpipe): the tests draw with them, but `onCard()` is false and
the views draw with JUCE, which is quicker there.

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
again; that frame is drawn by JUCE.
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

- `KALIBRE_CARD_DRAWING=on`: the heavy views draw on the card when a frame
  is heavy. Off by default until layer 6.
- `KALIBRE_CARD_FROM=n`: how many calls a frame needs to go to the card
  (4,000; 0: every frame).
- `KALIBRE_CARD_RENDERER=opengl`: OpenGL in place of the system's own
  (Metal on the Mac): Linux's renderer tried on the real views.
- `KALIBRE_EXPECT_CARD=on` (CI): the card tests fail where no renderer starts.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A view looks slightly different with the card on | The card smooths edges from the distance to them; Core Graphics by area | App test "draw (0196, layer 3) ... within its edges' smoothing": up to 22 of 255 at an edge |
| A view is blank or old with the card on | The card couldn't draw (no Metal device, a command failed): `render` returned false | The view falls back to JUCE's drawing; check `KalibreTests "gpu (0196"` |
| Windows: the views never draw on the card | No Direct3D 11 card (`makeRenderer` fell back to WARP, `onCard()` false), or 4x multisampling refused | Core test "gpu (0196" prints "drawn by ..." with the renderer's name |
| Windows: a frame drawn by JUCE now and then | The card was lost (driver update, reset): the renderer starts again | Nothing: the next frame is the card's |
| Linux: the views never draw on the card | No `libEGL.so.1` or Mesa's EGL (`libegl1`, `libegl-mesa0`), no OpenGL 3.3 core, or the card is Mesa's software (`onCard()` false) | Core test "gpu (0196" prints "drawn by OpenGL (...)" with the card's name; an OpenGL shader that won't compile is written to stderr |
| Linux: a shape spills a pixel past where it's clipped | Mesa's software OpenGL applied the scissor to the pixel left of it (half its samples) | The shaders discard what's outside the step's clip (`clip` uniform); core test "gpu (0196, layer 3) ... inside its clip only" |
| Linux: a dialog or another OpenGL view draws wrongly after the card drew | The renderer left its context current | It puts back what was current after each frame; check `restore()` |
| The plug-in tests crash after a build change | `enable_language(OBJCXX)` in CMake changed how the test plug-ins built | Leave it out: `GpuMetal.mm` compiles as C++ by its extension |

## Parity

| Feature | Checked by | JUCE's | Kalibre's |
| --- | --- | --- | --- |
| Whole-pixel rectangles, half-covered pixels, see-through colours, clipping | core test "gpu (0196, layer 3): ... exactly", every renderer | as drawn | exactly the same values (Metal and OpenGL on the Mac) |
| Text pictures: where, which way up, see-through | core test "gpu (0196, layer 5): a text picture lands ...", every renderer | as made | pixel for pixel (Metal and OpenGL on the Mac) |
| Rounded rectangles, ellipses, lines, filled paths (crossing ones too) | core test "gpu (0196, layer 3): rounded rectangles ..." | as drawn | covered where they should be, edges smoothed |
| The piano roll, the arrangement, the meters | app test "draw (0196, layer 3)": card against JUCE's software | the pictures | Metal, and OpenGL on the Mac: 0.07%, 0.001% and 0% of pixels more than 8 of 255 apart; the most 16, 22 and 2. Direct3D 11 on CI's Windows: 0.066%, 0.001%, 0%; the most 15, 22, 3 |
| The same core tests on Windows and Linux | core tests "gpu (0196" on CI, `KALIBRE_EXPECT_CARD=on` | as drawn | Direct3D 11 on CI's Windows: pass. Mesa's software OpenGL (llvmpipe) on CI's Linux: a scissored shape spilt half a pixel left of the scissor; the OpenGL shaders now cut to the clip themselves |
| Their app tests with every frame on the card | the piano roll, arrangement, meters, tools, window and pictures tests with `KALIBRE_CARD_DRAWING=on KALIBRE_CARD_FROM=0` | pass | pass |
| Speed on screen (5,000 tracks, a 100,000-note clip) | `KalibreBench --screen` | 1.5 / 229 / 4.7 ms a frame | 2.2 / **27** / 4.9 ms |

## History

- 13 December 2026: made (0196, layer 3): the batch, the Metal renderer,
  `CardDrawing`; heavy frames only.
- 13 December 2026: Direct3D 11 on Windows (layer 4), WARP for the tests
  where there's no card.
- 13 December 2026: OpenGL 3.3 on Linux (layer 5), through EGL, built on
  the Mac too for its tests.
