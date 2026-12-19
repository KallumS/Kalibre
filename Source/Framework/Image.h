/*
    kf::draw::Image - a picture's pixels, and PNG files read and written (decision
    0199, layer 7, piece 6, step 7), in place of JUCE's Image and PNGImageFormat.
    docs/framework/image.md explains it.

    An Image shares its pixels (a kf::draw::Picture: premultiplied 0xAARRGGBB,
    row by row from the top), as JUCE's Image is a handle to its own: copies
    see one picture until one of them is changed (then it's copied first).
    `hasAlpha` is JUCE's ARGB against RGB: an RGB one is opaque, and is written
    without transparency.

    PNG is read and written by Kalibre itself, on the zlib it carries
    (ThirdParty/zlib), as JUCE's own reader and writer (libpng's) do it on
    Windows and Linux: every kind of PNG (grey, palette, RGB, with or without
    alpha, 1 to 16 bits, interlaced), 16 bits to their top 8, a transparent
    colour (tRNS) made clear, premultiplied with JUCE's rounding; written as
    8-bit RGB or RGBA, unpremultiplied with JUCE's rounding. A broken file
    (its checksums, its data) gives no picture, as libpng gives JUCE none.

    No JUCE. Any thread (an Image isn't shared between threads while one changes it).
*/
#pragma once

#include "Draw.h"
#include "Files.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace kf::draw
{
class Image
{
public:
    Image() = default;
    // Width by height: transparent black (with alpha), or opaque black (without).
    Image (int width, int height, bool withAlpha = true);
    explicit Image (std::shared_ptr<Picture>, bool withAlpha = true);

    bool isValid() const noexcept { return picture != nullptr && ! picture->empty(); }
    bool isNull() const noexcept { return ! isValid(); }
    int getWidth() const noexcept { return picture != nullptr ? picture->width : 0; }
    int getHeight() const noexcept { return picture != nullptr ? picture->height : 0; }
    bool hasAlpha() const noexcept { return alpha; }

    // A pixel, premultiplied 0xAARRGGBB (0 outside it).
    uint32_t pixel (int x, int y) const noexcept;
    // Set (premultiplied); copies the pixels first if another Image shares them.
    void setPixel (int x, int y, uint32_t argb);

    // The pixels to draw (Canvas::drawPicture) or read.
    PictureRef shared() const { return picture; }
    const Picture* get() const noexcept { return picture.get(); }
    // To change them all: copied first if another Image shares them.
    Picture& edit();

    bool operator== (const Image& other) const noexcept { return picture == other.picture; }

    // A new picture, width by height: smaller, each pixel the average of the pixels it
    // covers (by how much of each it covers); bigger, blended between the nearest four.
    // In place of JUCE's Image::rescaled at high quality: within a shade or two of it,
    // not to the pixel (decision 0199, layer 7, piece 6). The same if already that size.
    Image rescaled (int width, int height) const;
    // The part in `area` (cut to the picture), as a new picture; invalid if none is in it.
    Image clipped (int x, int y, int width, int height) const;

    // PNG: from a file or its bytes (an invalid Image if it isn't one Kalibre can read),
    // and to one (false if it couldn't be written).
    static Image readPng (const File&);
    // Drawn off the screen by the system's own canvas (Core Graphics, Direct2D, Cairo, as
    // Kalibre's windows draw): width by height points at `scale` pixels a point (0199
    // layer 7, piece 6, step 8: the settings windows' snapshot, the toolbox's cursors).
    static Image drawn (int width, int height, float scale, const std::function<void (Canvas&)>& paint);
    static Image readPng (const void* bytes, std::size_t size);
    std::string png() const;   // empty for an invalid Image
    bool writePng (const File&) const;

private:
    std::shared_ptr<Picture> picture;
    bool alpha = true;
};

// JUCE's rounding (PixelARGB::premultiply and unpremultiply), for one pixel.
uint32_t premultiplied (uint8_t a, uint8_t r, uint8_t g, uint8_t b) noexcept;
void unpremultiplied (uint32_t argb, uint8_t& a, uint8_t& r, uint8_t& g, uint8_t& b) noexcept;
} // namespace kf::draw
