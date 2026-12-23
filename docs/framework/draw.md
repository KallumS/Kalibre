# Drawing (`kf::draw`)

**In one sentence:** the arrangement, the piano roll and the meters draw
through one canvas of Kalibre's own, so what draws their pixels (the
system's own drawing or the graphics card) can change without them
changing.

**Status:** Kalibre's own, no JUCE (JUCE gone since 0199 layer 7, piece 9):
every view draws through `kf::draw`; each system's own drawing makes the
pixels (`MacCanvas`, `D2DCanvas`, `CairoCanvas`), or the graphics card when
it's the quicker, on all three systems ([gpu.md](gpu.md), layers 3 to 6).
JUCE's `Graphics` made them until 0199 layer 7. `Counted` passes calls on and
counts them; `Moved` passes them on moved, for a picture of part of a view;
`Transformed` passes them on through a `Transform` (scaled and moved, as
JUCE's `Graphics::addTransform`), for a view drawn shrunk.
**Code:** `Source/Framework/Draw.*`, `Shape.*`, `DrawMac.*`, `DrawWin.*`, `DrawLinux.*` · **Tests:**
`Tests/App/TestOwnDraw.cpp` · **Decision:** 0196

## What it does

The views that draw the most, the arrangement (with its ruler, lanes, clips
and their notes and waveforms), the piano roll (with its velocity, controller
and articulation lanes) and the Meters tab, used to draw straight onto JUCE's
`Graphics`. They now draw onto a `kf::draw::Canvas`: the dozen calls they
use (a colour, a font, rectangles plain and rounded, ellipses, lines, shapes
of lines, text in a box, and where drawing may go). A `kf::draw::List`
keeps the calls in order to be drawn again. At first (0196) `JuceCanvas`
drew them with JUCE's `Graphics`, giving the same pixels as before, byte
for byte (checked against all of KalibreRender's pictures, and by a test);
since 0199 layer 7 each system's own canvas does (below).

Because the calls can be kept and counted, the views now draw only what
can be seen: a clip of 20,000 notes drew all 20,000 in the piano roll and
the arrangement, and now draws the 47 on screen.

Since 15 December (0199, layer 5) Kalibre's own views hold kf's own
geometry and colours, not JUCE's: `Point`, `IntPoint`, `Rect`, `IntRect`
and `Line` (made from `PointOf<T>`, `RectOf<T>`, `LineOf<T>`, with JUCE's
method names and JUCE's sums, so a view's code reads as before),
`Colour` with JUCE's makers and changes (RGBA, HSV, HSL, brighter, darker,
blends, overlay, contrasting), and `Path` and `Stroke` for straight-line
shapes. `theme::Colour` is `kf::draw::Colour`. Where a view met JUCE
(a JUCE editor's `Graphics`, a `LookAndFeel`, a JUCE window) it converted
there: `juceColour` and `ownColour` (`DrawJuce.h`), `uikf::toJuce` and
`uikf::toKf` (`UiJuce.h`), until 0199 layer 7, piece 9 deleted the tests'
JUCE half.

Since 19 December (0199 layer 7, piece 6, step 11) curves are Kalibre's
too: `kf::draw::Shape` (`Shape.h`) is JUCE's `Path` with the calls the
views use (moves, lines, quadratic and cubic curves, rectangles, rounded
rectangles, triangles, ellipses, arcs, pie segments, arrows, stars), its
bounds and its fit into a box (`transformToFit`, `scaleToFit`), moved by
`kf::draw::Affine` (JUCE's `AffineTransform`, its sums in floats).
`Shape::lines()` makes it the lines the canvas draws, as JUCE's own
drawing did: a shape of lines kept as it is, one with a curve cut into
lines as JUCE's `PathFlatteningIterator` cuts it. `kf::draw::Placement` is
JUCE's `RectanglePlacement`. `asShaped` gives a line as JUCE's shaper took it (a tab or a line break a
no-break space), which each system's measuring and drawing use: the Mac
had laid a tab out to its tab stops, up to 21 pixels wider. `heightOf` and
`ascentOf` give a font's height
and ascent as JUCE's `Font::getHeight` and `getAscent` did (the other way
from `ofHeight`). `kal::Pen` (`Pen.h`) takes only Kalibre's types now: its
colours, fonts, rectangles and shapes. `theme::font` is Kalibre's font; the
JUCE half of the theme's look (the tests' JUCE controls) made JUCE's from it
until piece 9.

The track headers, the mixer's strips, the devices and every other control
draw on the same canvas, in Kalibre's own windows ([ui.md](ui.md), stage 5b
and 0199 layer 7).

## How to use it

A view's `paint` is handed its window's canvas; it makes a `Pen` and calls
the view's own `draw (Pen&)`. A `Pen` has the calls of JUCE's `Graphics` the
views use, on Kalibre's types, so a view's drawing code reads as it did:

```cpp
void PianoRoll::paint (kf::draw::Canvas& canvas)
{
    Pen pen (canvas);
    draw (pen);
}

// Kept, counted, drawn again:
kf::draw::List list;
Pen pen (list);
roll.draw (pen);
list.playTo (someOtherCanvas);
```

A `Pen` draws a `Path` of lines or a `Shape` (curves made into lines as
JUCE's own drawing made them):

```cpp
kf::draw::Shape star;
star.addStar (r.getCentre(), 5, size * 0.45f, size, 0);
g.fillPath (star);
kf::draw::Shape icon = iconFor (tool);
icon.applyTransform (kf::draw::Affine::scale (r.w / 24, r.h / 24).translated (r.x, r.y));
g.strokePath (icon, kf::draw::Stroke (1.7f));
```

A picture (a spectrogram, an icon, a film's frame) is a `kf::draw::Picture`:
its pixels made once, premultiplied `0xAARRGGBB`, with a number of its own.
Keep the `PictureRef` while it's the same picture; new pixels are a new one.
`drawPicture (picture, rect, opacity)` stretches it to the rectangle,
smoothed, and never past it (on Linux it did until 23 December 2026: Cairo fades a stretched picture's edge out over half of one of its own pixels each way). A `kf::draw::Image` ([image.md](image.md)) shares its pixels as
one (`Image::shared()`); the card keeps its own copy of each by its number
(`docs/framework/gpu.md`). (`pictureOf (juce::Image)` made one from JUCE's
image until JUCE went.)

```cpp
auto picture = kf::draw::Picture::make (columns, rows);
picture->pixels[y * columns + x] = 0xff202830;   // opaque: premultiplied is the same
spectrogram = std::move (picture);               // a PictureRef, kept
g.drawPicture (spectrogram, area.toFloat());      // Pen: stretched to the area
```

A line of words laid out (0197 layer 5, for a text box's caret):
`kf::draw::measurer().layOut (words, font)` gives each character's left edge
(`LineLayout::carets`, one more than the characters: the last is the line's
end), the line's width and its ascent and descent. The app sets the
system's own (`kf::draw::systemMeasurer()`: Core Text, DirectWrite or
Pango, what its windows draw with; JUCE's shaper, `kal::juceMeasurer()`,
until 0199 layer 7, piece 6, step 8), so letters joined, kerned or written
right to left are where they're drawn; without it (the core tests) each
character is 0.6 of the font's height. `kf::draw::textWidth (words, font)`
is a line's width as JUCE's `GlyphArrangement::getStringWidth` gives it,
`textWidthInt` rounded up as its `getStringWidthInt`. A font is sized in
points; `kf::draw::ofHeight (15.0f)` is one sized JUCE's other way, by its
whole height (ascent and descent together, JUCE's `Font (15.0f)`), its
points worked out from the typeface's own ascent and descent as JUCE's
`getHeightToPointsFactor` does.

On the Mac, `kf::draw::MacCanvas` (`DrawMac.*`, 0197 layer 6) draws with
the Mac's own Core Graphics and Core Text, as JUCE's own drawing did there
(its colours in sRGB, its words in Lucida Grande, `drawFittedText` as
JUCE's chose: one line, squeezed, more lines at the box's width in a
smaller font, then squeezed as little as fits and cut with "..."). How
fitted words are laid out is chosen once, for every system, by
`kf::draw::fitText` (`Draw.h`), JUCE's `createFittedText` step for step,
asking the system's own shaping for each try's line widths; each system's
canvas only lays out and draws what it chose. `kf::draw::macMeasurer()` lays a line out with Core Text, and
`kf::draw::macPicture` draws into pixels (a test's picture). It's what a
window of Kalibre's own draws with on the Mac.

On Windows, `kf::draw::D2DCanvas` (`DrawWin.*`) draws the same calls with
Windows' own Direct2D, its words with DirectWrite in Verdana (JUCE's
sans-serif there), smoothed in grey, by the same steps;
`kf::draw::windowsMeasurer()` and `kf::draw::windowsPicture` are its
measurer and pixels. On Linux, `kf::draw::CairoCanvas` (`DrawLinux.*`)
draws with Cairo and its words with Pango, as GTK programs do, in the first
of JUCE's choices the machine has (Verdana, Bitstream Vera Sans, Luxi Sans,
Liberation Sans, DejaVu Sans), unhinted, smoothed in grey;
`kf::draw::linuxMeasurer()` and `kf::draw::linuxPicture`. Each is what a
window of Kalibre's own draws with on that system.

## Threads

The message thread, as JUCE's drawing. A `List` may be handed to another
thread once it's made; it doesn't share anything.

## Each system

The same on all three. Text is measured by each system's own
(`systemMeasurer`, held to JUCE's `GlyphArrangement`). A window of
Kalibre's own draws with the
system's own drawing: Core Graphics and Core Text on the Mac, Direct2D and
DirectWrite on Windows, Cairo and Pango on Linux (built where their headers
are: `libcairo2-dev libpango1.0-dev`, `KF_HAS_OWN_WINDOW_LINUX`).

## Switches and settings

None of its own. The graphics card's is in [gpu.md](gpu.md). (Until 0199
layer 7, `JuceCanvas` was the software drawer.)

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A view looks different from before stage 5 | A `Pen` call doesn't pass on what JUCE's did (an overload, a font, a saved state) | Run the app test "draw (0196, layer 2): ... give JUCE's own pictures"; compare KalibreRender's pictures with an older build's, byte for byte |
| A note at a view's edge is missing | The view leaves out what can't be seen, with two points to spare: something drawn wider than its note | `TestOwnDraw.cpp`; widen the margin in `PianoRoll::draw` or `Arrange::drawClip` |
| The piano roll is slow with a whole huge clip in view | Every note is on screen (zoomed out); the software drawing does each one | `KalibreBench --screen`; the graphics card (layer 3 on) is the fix |

## Parity

**JUCE gone (0199 layer 7, piece 9, 20 December).** "JUCE's" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/draw/`, `shapes/`, `juce-gone/` and `fonts/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's | Kalibre's |
| --- | --- | --- | --- |
| The piano roll, the arrangement and the meters, drawn through a kept list | app test "draw (0196, layer 2): ... JUCE's own pictures, byte for byte" | the pictures | the same, byte for byte |
| Kalibre's own rectangles and points: every call the views use | app test "stage 6 (0199, layer 5): Kalibre's own rectangles and points give JUCE's answers…" (200,000 rectangles, 100,000 points, at random) | JUCE's `Rectangle`, `Point` | the same, every one |
| Kalibre's own colours: makers, changes, blends, multiplied alpha | app test "stage 6 (0199, layer 5): Kalibre's own colours give JUCE's to the bit…" (200,000 at random) | JUCE's `Colour` | the same, bit for bit |
| Kalibre's own straight-line shapes | app test "stage 6 (0199, layer 5): Kalibre's own path of lines is JUCE's…" (20,000 at random) | JUCE's `Path` | the same points, in the same order |
| The views on kf's types: KalibreRender's 105 pictures at scale 1 and 2 | compared pixel by pixel with renders before the move, drawn by JUCE and by the card | the pictures | the same (those that move by themselves aside: the battle pass, the top bar's meters, the clock, a playing step) |
| Every one of KalibreRender's 105 pictures | compared byte for byte with the build before | the pictures | the same (the 10 that move by themselves, the battle pass and a playing step, aside) |
| Only what's seen is drawn | app test "draw (0196, layer 2): ... only the notes that can be seen" | 20,000 notes drawn | 47 |
| The heavy views' app tests (tools, window, pictures, piano roll, arrangement, meters) | their tests | pass | pass |
| A line laid out: where each character's caret goes | app test "ui (0197, layer 5): Kalibre's own text box..." (the caret's rectangle, JUCE's `TextEditor`'s, every step) | `ShapedText` | the same shaper, the same places |
| The system's own drawing: Kalibre's controls in the theme (buttons, a toggle, a fader, a knob, a label, a text box, a combo box) | app test "draw (0197, layer 6): the system's own drawing draws Kalibre's controls..." (on each system) | JUCE's image | on the Mac 0.05% of pixels far apart (the words' edges a touch lighter: the musician's word, they needn't match); Windows and Linux held to under 1% by CI |
| The system's own measurer: widths, every caret, ascent and descent | app test "stage 6 (0199, layer 7, piece 6, step 8): each system's own measurer lays a line out as JUCE's shaper does…" (16 lines in 22 fonts) | JUCE's shaper | on the Mac within 0.001 of a pixel; bold italic in a typeface with none (Lucida Grande) kept bold, where JUCE falls back to the plain face; Windows and Linux held to 0.01 by CI |
| A line's width, and rounded up | app test "…a line's width by Kalibre's own measuring is JUCE's GlyphArrangement::getStringWidth…" (with both measurers) | `getStringWidth`, `getStringWidthInt` | within 0.001; every whole width the same |
| Fitted words: one line, squeezed, wrapped over more lines in a smaller font, cut | app test "ui (0197, layer 4): Kalibre's own label draws its words as JUCE's did…" (four labels, from a short name to a JSFX's load error over three lines) | JUCE's `Label` (`createFittedText`) | the same lines; fewer than 1 in 100 pixels far apart. Before `fitText` (20 December), a long message was squeezed onto two lines where JUCE wrapped it over three |
| A font by JUCE's height | app test "Kalibre's drawn Open and Save panel…" (its label's width) | `Font (15.0f)` | the same points, from the typeface |
| Curves and shapes: every call the views use, cut into lines, their bounds and fit | app test "stage 6 (0199, layer 7, piece 6, step 11): Kalibre's own shapes are JUCE's paths…" (20,000 made by chance, moved too) | JUCE's `Path`, `PathFlatteningIterator`, `getTransformToScaleToFit` | the same lines, point for point; the same bounds and transforms |
| The menus' tick; a rectangle placed in another | app test "…the menus' tick is LookAndFeel_V4's, and a rectangle placed…" (20,000 placements) | `getTickShape`, `RectanglePlacement` | the same |
| A tab, a return or a line feed in a line | app test "stage 6 (0199, layer 7, piece 6, step 8): each system's own measurer…" (its words now with a tab) | shaped as a no-break space | the same (`asShaped`); it failed first on the Mac, 21 pixels apart |
| A font's height and ascent | app test "…a font's height and ascent by Kalibre's own measuring are JUCE's Font::getHeight and getAscent…" (both measurers) | `getHeight`, `getAscent` | within 0.0001 on the Mac |
| A picture stretched to a rectangle | core test "draw (0197, layer 2): a picture is kept by a list, moved, and drawn by the graphics card..."; app test "draw (0197, layer 2): the sample editor..." | `drawImage`, stretched | the card's, its spectrum within 2 of 255 of JUCE's |

The shapes' and placements' tests keep JUCE's answers (0199 layer 7,
piece 8), in `Tests/App/References/shapes/`: one scene for either side
(`KfShapes`, `JuceShapes`). The shapes' are kept a file per system
(`shapes-mac.txt`), as arcs and ellipses rest on the system's own sines
and cosines. The
rectangles', points', colours' and paths of lines' tests keep JUCE's
answers too, a file per system (`Tests/App/References/juce-gone/rectangles-mac.txt`,
`colours-mac.txt`, `paths-mac.txt`: angles, distances and hues rest on the
system's maths), made by `Tests/App/Chance.h`'s numbers, the same everywhere.

## History

- 20 December 2026 (Build 908): an arc's points rest on how Kalibre was
  built: an optimised build on the Mac joins the sine and cosine of one
  angle into one call (Apple's `__sincosf_stret`), a last bit apart from
  the two alone, JUCE's `Path` and `Shape` alike. Their parity test keeps
  JUCE's shapes in short (each piece's points counted and summed, bounds
  and fit), compared within a millionth, and to the bit while JUCE is
  here.
- 20 December 2026 (Build 907): a line with a character from another font
  (an emoji, Japanese, ✓) is as tall as JUCE's TextLayout makes it on no
  system for sure: JUCE sizes the other font to its own height, Kalibre's
  are in points. The theme's tips with one keep JUCE's lines, their sizes
  let be, as the menus' are.

- 19 December 2026 (step 11): `asShaped`: tabs and line breaks in a line
  measured and drawn as JUCE shaped them, on all three systems.
- 19 December 2026 (step 11): `Shape`, `Affine`, `Placement` (`Shape.h`),
  `heightOf` and `ascentOf`; `Pen` (`Pen.h`) on Kalibre's types alone, its
  JUCE half gone (`pathOf` and `strokeOf` stay in `DrawJuce.h` for the
  tests); the views' curves and `theme::font` Kalibre's.

- 19 December 2026 (Build 903): Linux's measuring by HarfBuzz itself at
  JUCE's step, in the font Pango chose (`exactly`); Windows' words drawn
  unsnapped and without gamma or contrast (`plainRendering`).

- 19 December 2026 (Build 902): Pango's letters not rounded to whole
  pixels (`pango_context_set_round_glyph_positions` off, as JUCE never
  rounded); on Windows the typeface's own italic, a line's ascent and
  descent from every font drawn in it (a fallback's among them), and a
  fallback font without Windows' bold simulation (`PlainFallback` in
  DrawWin.cpp), as JUCE through HarfBuzz.

- 19 December 2026 (0199 layer 7, piece 6, step 8): `systemMeasurer`, the
  app's measurer now; `textWidth`, `textWidthInt`, `ofHeight`; the app's
  16 measurings on JUCE's `GlyphArrangement` moved onto them.

- 18 December 2026 (0199 layer 7, piece 6, step 5a): `Transform` and
  `Transformed`, for a view's transform ([ui.md](ui.md)): every call
  through it, lines, corners and the font's height scaled; a cut through
  it is the whole pixels around it, as JUCE's `clipToRectangle` through a
  transform that doesn't turn (its `Rectangle<int>::transformedBy`), never
  shaded.

- 15 December 2026: geometry, colours, shapes and strokes of kf's own in
  Kalibre's views (0199, layer 5), JUCE's sums kept; `withMultipliedAlpha`
  now rounds as JUCE's does (the old one was a step off at a few half
  values, none of them in use).

- 13 December 2026: Windows' and Linux's own drawing (0197, layer 6):
  `D2DCanvas` (Direct2D, DirectWrite) and `CairoCanvas` (Cairo, Pango),
  each with its measurer and pictures; the controls' test on all three.

- 13 December 2026: made (0196, layer 2); the arrangement, the piano roll
  and the meters draw through it; only the notes that can be seen are drawn.
- 13 December 2026: `Font::italic` (0197, layer 2: the CC lanes' marks),
  kept in a `List` and in the card's text cache.
- 13 December 2026: pictures, `Picture` and `drawPicture` (0197, layer 2:
  the sample editor's spectrum; the icons and waveforms to come).
- 13 December 2026: `List::playTo (Canvas&, float opacity)` (0197, layer
  6): a dragged thing's picture, see-through.
- 13 December 2026: `MacCanvas`, `macMeasurer`, `macPicture` (0197,
  layer 6): the Mac's own drawing, for Kalibre's own windows.
- 13 December 2026: `Measurer` and `LineLayout` (0197, layer 5: a text
  box's caret and the words chosen), JUCE's shaper behind them.
- 21 December 2026 (0201): `Shape` written again for Kalibre, not after JUCE's code: a curve cut into lines by halving it in a function that calls itself (`Flattener`), in place of a stack of pieces, giving the same lines in the same order from the same sums; the shapes' building and fitting in clearer steps. 20,000 shapes and 20,000 placements made by chance match the kept answers.
- 21 December 2026 (0201): `Draw.cpp`'s colours and word fitting written again for Kalibre, and `Draw.h`'s notes without JUCE: the six hue sectors a table of which channel takes which value (`sectors`), the blends' two-channels-at-once step a function (`stepTowards`), `fitText` in its three plain stages (one line, more lines, squeezed); every sum in the same form, so every colour and fitting is as it was. The colour, label, theme and picture tests pass unchanged.
- 23 December 2026: Linux's `drawPicture` kept to its rectangle, its edges' pixels out to them (Build 949 found a note's shading on the grid beside it; app test "clips (0212): a small picture stretched wide…").
