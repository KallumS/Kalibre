# Pictures and PNG files (`kf::draw::Image`)

**In one sentence:** a picture's pixels, shared until changed, and PNG files
read and written by Kalibre itself, in place of JUCE's `Image` and
`PNGImageFormat`.

**Status:** begun (0199 layer 7, piece 6, step 7): the type, its PNG
reading and writing, made smaller or bigger and a part cut out, each proved
against JUCE's; the plug-in pictures (taken, kept, read for the browser, a
plug-in apart's helper's) are on it, and the Lua tools' font atlas. What's
left is drawn by JUCE's `Graphics` and moves with it: the settings windows'
snapshot and the toolbox's cursors (step 8), gfx's and JSFX's pictures
(step 9). **Code:** `Source/Framework/Image.h`, `Image.cpp` · **Tests:** the
three "stage 6 (0199, layer 7, piece 6): pictures: …" app tests
(`Tests/App/TestOwnImage.cpp`).

## What it is

An `Image` is a handle to a `kf::draw::Picture` (premultiplied 0xAARRGGBB,
row by row from the top, as `Canvas::drawPicture` takes): copies share the
pixels until one is changed (`setPixel`, `edit`), which copies them first,
as JUCE's `Image` does. `hasAlpha` is JUCE's ARGB against RGB: an RGB image
is opaque and written without transparency.

PNG is read and written on the zlib Kalibre carries (`ThirdParty/zlib`), the
same code on all three systems, as libpng reads and writes it for JUCE
(JUCE's reader and writer on Windows and Linux):

- every kind: grey, palette, RGB, with alpha or a transparent colour (tRNS),
  1 to 16 bits, interlaced (Adam7);
- 16-bit samples to their top byte (`png_set_strip_16`), fewer bits scaled
  up (`png_set_expand`);
- with alpha (an alpha channel, or tRNS) it's ARGB, premultiplied with
  JUCE's rounding (`PixelARGB::premultiply`); without, RGB;
- written as 8-bit RGB or RGBA, unpremultiplied with JUCE's rounding, each
  row filtered as libpng chooses by default;
- a broken file (a critical chunk's checksum, too little data, not a PNG)
  gives no picture, as libpng gives JUCE none.

Why not each system's own reader (ImageIO, WIC, Cairo), as 0199 first
planned: they colour-manage and premultiply with their own rounding, so no
two would read a file the same; one reader on zlib reads it as JUCE's
libpng does, everywhere, and is checked to the pixel here.

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/pictures/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| A PNG JUCE writes (colours with every alpha, opaque, clear) read | "…pictures: a PNG JUCE writes is read as JUCE reads it…" | libpng (Windows, Linux); Core Image on the Mac | the same to the pixel where JUCE uses libpng; within one on the Mac, whose reader rounds some premultiplied pixels the other way and makes every picture ARGB |
| What Kalibre writes, from the same pixels JUCE writes | the same test | — | JUCE reads it to the pixel as its own file; Kalibre too |
| Every kind of PNG (41: grey 1 to 16 bits, palettes with and without alpha, RGB and RGBA 8 and 16, transparent colours, interlaced) | "…pictures: every kind of PNG read as JUCE reads it…" (made byte by byte by the test) | as above | as above |
| A broken PNG | the same test (cut short, a checksum wrong, not a PNG) | none | none |
| Made smaller or bigger (`rescaled`): the plug-in pictures kept at the browser's size | "…pictures: made smaller or bigger as JUCE's rescaled at high quality…" | `Image::rescaled`, high resampling quality (Apple's on the Mac, JUCE's own elsewhere) | an average of what each pixel covers (smaller), a blend of the nearest two each way (bigger), in premultiplied channels: on the Mac within 4 shades on average; exact against sums worked by hand; a flat colour stays itself. Not to the pixel: the look needn't match JUCE's |
| A part cut out (`clipped`): Windows' window grab | the same test | `getClippedImage` | the same, to the pixel, cut to the picture |
| Drawn off the screen (`Image::drawn`): the settings windows' snapshot, the toolbox's pointers | "the settings windows are Kalibre's own…" and "…the toolbox's pointers are drawn by the system's own canvas…" | JUCE's `Graphics` on an `Image` | the same picture but the letters' and shapes' edges, smoothed the system's way as on screen (the settings windows: 0.9 to 2.6% of pixels on the Mac; the pointers: none) |
| Shared until changed | "…pictures: an Image shares its pixels until one is changed, as JUCE's" | — | passes |

Proved by breaking Kalibre's side: 16-bit samples to their low byte (9
failures), the writer's unpremultiplying rounded (2), and the rescale's
weights (each pixel counted whole, the blend turned round: 2).

Since piece 8 of layer 7 (20 December), JUCE's answers are kept in
`Tests/App/References/pictures/`, a file per system (the Mac's JUCE reads PNGs
through Core Image, the others' through libpng): the PNG files JUCE wrote
(`0-juce-wrote-mac.png` and the rest), the pixels JUCE read from them and
from every kind of PNG the test makes, JUCE's verdict on Kalibre's own files
(kept by each file's fingerprint, so a change to how Kalibre writes one
fails until JUCE's verdict on the new file is kept), the picture JUCE drew
and its rescales (as their premultiplied pixels squeezed by zlib,
`.pixels`: a PNG keeps colours unpremultiplied, so a pixel partly seen
through came back up to two shades off), the parts cut out, and each
theme's device colours. The pictures to write are made with Kalibre's premultiplying,
checked against JUCE's while it's here.

## Who uses it

- The plug-in pictures (`Source/App/PluginPictures*`): each system's grab
  (the Mac's window server, Windows' `PrintWindow` and the screen, X11)
  makes one; kept as PNG beside, then moved over; read for the browser,
  which draws its pixels as they are; a plug-in apart's helper sends its
  picture as PNG bytes. A view Kalibre draws itself, where the screen
  can't be read, is drawn off the screen by the system's own canvas
  (`Image::drawn`: `macPicture`, `windowsPicture`, `linuxPicture`), not JUCE's.
- The settings windows' snapshot (`SettingsWindow::snapshot`, the user
  guide's pictures from KalibreRender, written by `writePng`) and the
  toolbox's pointers (`toolicons::cursor`), drawn by `Image::drawn`
  (0199 layer 7, piece 6, step 8).
- `DrawJuce.h`'s `kfImageOf` and `juceImageOf`: both ways, for what's
  still JUCE's (a part JUCE carries, the tests, `Tests/App/PicturesJuce.h`).

## History

- 19 December 2026 (0199 layer 7, piece 6, step 8): `Image::drawn`; the
  settings windows' snapshot and the toolbox's pointers on it.

- 18 December 2026 (0199 layer 7, piece 6, step 7): the type and its PNG,
  proved against JUCE's.
- 19 December 2026: `rescaled` and `clipped`; the plug-in pictures moved
  onto it.
