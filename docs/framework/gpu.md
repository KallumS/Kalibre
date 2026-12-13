# The graphics card (`kf::gpu`)

**In one sentence:** when a view has a lot to draw, the graphics card draws
it, so a piano roll full of notes keeps moving instead of stalling.

**Status:** half-way: Metal on the Mac (0196, layer 3), off unless
`KALIBRE_CARD_DRAWING=on`; Windows and Linux draw as before (layers 4 and 5).
**Code:** `Source/Framework/Gpu.*`, `Source/Framework/GpuMetal.mm`,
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
- the Metal renderer draws the batch, four samples a pixel, and hands the
  picture back; JUCE puts it where the view is.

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

`kf::gpu::makeRenderer()` is nullptr where there's no card to draw with
(and on Windows and Linux until layers 4 and 5): the views draw as before.

## Threads

The message thread. The renderer waits for the card to finish each frame.

## Each system

Mac: Metal, on the Apple silicon Macs Kalibre is for (the card's memory is
the computer's, so the picture comes back without a copy across).
Windows and Linux: not yet.

## Switches and settings

- `KALIBRE_CARD_DRAWING=on`: the heavy views draw on the card when a frame
  is heavy. Off by default until layer 6.
- `KALIBRE_CARD_FROM=n`: how many calls a frame needs to go to the card
  (4,000; 0: every frame).

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A view looks slightly different with the card on | The card smooths edges from the distance to them; Core Graphics by area | App test "draw (0196, layer 3) ... within its edges' smoothing": up to 22 of 255 at an edge |
| A view is blank or old with the card on | The card couldn't draw (no Metal device, a command failed): `render` returned false | The view falls back to JUCE's drawing; check `KalibreTests "gpu (0196"` |
| The plug-in tests crash after a build change | `enable_language(OBJCXX)` in CMake changed how the test plug-ins built | Leave it out: `GpuMetal.mm` compiles as C++ by its extension |

## Parity

| Feature | Checked by | JUCE's | Kalibre's |
| --- | --- | --- | --- |
| Whole-pixel rectangles, half-covered pixels, see-through colours, clipping | core test "gpu (0196, layer 3): ... exactly" | as drawn | exactly the same values |
| Rounded rectangles, ellipses, lines, filled paths (crossing ones too) | core test "gpu (0196, layer 3): rounded rectangles ..." | as drawn | covered where they should be, edges smoothed |
| The piano roll, the arrangement, the meters | app test "draw (0196, layer 3)": card against JUCE's software | the pictures | 0.07%, 0.001% and 0% of pixels more than 8 of 255 apart; the most 16, 22 and 2 |
| Their app tests with every frame on the card | the piano roll, arrangement, meters, tools, window and pictures tests with `KALIBRE_CARD_DRAWING=on KALIBRE_CARD_FROM=0` | pass | pass |
| Speed on screen (5,000 tracks, a 100,000-note clip) | `KalibreBench --screen` | 1.5 / 229 / 4.7 ms a frame | 2.2 / **27** / 4.9 ms |

## History

- 13 December 2026: made (0196, layer 3): the batch, the Metal renderer,
  `CardDrawing`; heavy frames only.
