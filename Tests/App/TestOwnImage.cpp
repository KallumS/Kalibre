// kf::draw::Image's PNG, against JUCE's PNGImageFormat (0199 layer 7, piece 6, step 7):
// what JUCE writes read the same; what Kalibre writes read by JUCE as its own is; and every
// kind of PNG (grey, palette, RGB, alpha, 1 to 16 bits, a transparent colour, interlaced),
// made here byte by byte, read as JUCE reads it.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Image.h"
#include "Zip.h"

#include <juce_graphics/juce_graphics.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace
{
// A JUCE image's pixel, premultiplied 0xAARRGGBB, as kf keeps it.
uint32_t juceArgb (const juce::Image& img, int x, int y)
{
    if (! img.hasAlphaChannel()) return img.getPixelAt (x, y).getARGB() | 0xff000000u;
    const juce::Image::BitmapData d (img, juce::Image::BitmapData::readOnly);
    return ((const juce::PixelARGB*) d.getPixelPointer (x, y))->getNativeARGB();
}

// How many pixels differ, and by how much at most (in any channel).
struct Difference { int pixels = 0, most = 0; };
Difference compare (const kf::draw::Image& mine, const juce::Image& theirs)
{
    Difference d;
    if (mine.getWidth() != theirs.getWidth() || mine.getHeight() != theirs.getHeight()) return { -1, 255 };
    for (int y = 0; y < mine.getHeight(); ++y)
        for (int x = 0; x < mine.getWidth(); ++x)
        {
            const uint32_t a = mine.pixel (x, y), b = juceArgb (theirs, x, y);
            if (a == b) continue;
            ++d.pixels;
            for (int s = 0; s < 32; s += 8) d.most = std::max (d.most, std::abs ((int) ((a >> s) & 255) - (int) ((b >> s) & 255)));
        }
    return d;
}

// The same: to the pixel where JUCE reads PNGs with libpng (Windows, Linux); on the Mac
// JUCE reads them through the Mac's own (Core Image, JUCE_USE_COREIMAGE_LOADER), which
// rounds some premultiplied pixels the other way: within one there.
void checkSame (const Difference& d)
{
   #if KF_MAC
    CHECK (d.pixels >= 0 && d.most <= 1);
   #else
    CHECK_EQ (d.pixels, 0);
   #endif
}

Difference compare (const juce::Image& a, const juce::Image& b)
{
    Difference d;
    if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return { -1, 255 };
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (juceArgb (a, x, y) != juceArgb (b, x, y)) ++d.pixels;
    return d;
}

juce::Image juceRead (const std::string& bytes) { return juce::ImageFileFormat::loadFrom (bytes.data(), bytes.size()); }

std::string juceWrite (const juce::Image& img)
{
    juce::MemoryOutputStream out;
    juce::PNGImageFormat().writeImageToStream (img, out);
    return std::string ((const char*) out.getData(), out.getDataSize());
}

// Pictures JUCE makes: colours and every alpha, and an opaque one of odd size.
std::vector<std::pair<const char*, juce::Image>> juceMade()
{
    std::vector<std::pair<const char*, juce::Image>> all;
    juce::Image argb (juce::Image::ARGB, 97, 61, true, juce::SoftwareImageType());
    for (int y = 0; y < argb.getHeight(); ++y)
        for (int x = 0; x < argb.getWidth(); ++x)
            argb.setPixelAt (x, y, juce::Colour ((juce::uint8) (x * 37 + y), (juce::uint8) (y * 11 + x * 3), (juce::uint8) (x ^ y), (juce::uint8) ((x * 61 + y * 7) & 255)));
    all.push_back ({ "colours, every alpha", argb });
    juce::Image rgb (juce::Image::RGB, 33, 17, true, juce::SoftwareImageType());
    for (int y = 0; y < rgb.getHeight(); ++y)
        for (int x = 0; x < rgb.getWidth(); ++x)
            rgb.setPixelAt (x, y, juce::Colour ((juce::uint8) (x * 7), (juce::uint8) (y * 15), (juce::uint8) (x * y)));
    all.push_back ({ "opaque", rgb });
    juce::Image clear (juce::Image::ARGB, 5, 3, true, juce::SoftwareImageType());
    all.push_back ({ "clear", clear });
    return all;
}

// A PNG made byte by byte: rows as given (each already packed), unfiltered, interlaced or not.
struct Made
{
    const char* name;
    int width, height, depth, colour;
    bool interlace;
    std::vector<uint8_t> palette, transparency;
    std::function<uint32_t (int x, int y, int channel)> value;   // a sample, `depth` bits
};

void put32 (std::string& s, uint32_t v) { for (int i = 3; i >= 0; --i) s.push_back ((char) (v >> (8 * i))); }

uint32_t crc32Of (const std::string& s)   // PNG's checksum, worked out here
{
    uint32_t c = 0xffffffffu;
    for (unsigned char byte : s)
    {
        c ^= byte;
        for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return c ^ 0xffffffffu;
}

void chunk (std::string& out, const char* type, const std::string& body)
{
    put32 (out, (uint32_t) body.size());
    std::string typed (type, 4);
    typed += body;
    out += typed;
    put32 (out, crc32Of (typed));
}

std::string pngOf (const Made& m)
{
    const int channels = m.colour == 0 ? 1 : m.colour == 2 ? 3 : m.colour == 3 ? 1 : m.colour == 4 ? 2 : 4;
    std::string raw;
    auto rowsOf = [&] (int x0, int y0, int dx, int dy)
    {
        for (int y = y0; y < m.height; y += dy)
        {
            std::vector<uint8_t> row;
            int bits = 0;
            uint8_t acc = 0;
            int count = 0;
            for (int x = x0; x < m.width; x += dx, ++count)
                for (int c = 0; c < channels; ++c)
                {
                    const uint32_t v = m.value (x, y, c);
                    if (m.depth == 16) { row.push_back ((uint8_t) (v >> 8)); row.push_back ((uint8_t) v); }
                    else if (m.depth == 8) row.push_back ((uint8_t) v);
                    else
                    {
                        acc = (uint8_t) (acc | (v << (8 - m.depth - bits)));
                        bits += m.depth;
                        if (bits == 8) { row.push_back (acc); acc = 0; bits = 0; }
                    }
                }
            if (count == 0) return;
            if (bits > 0) row.push_back (acc);
            raw.push_back (0);
            raw.append ((const char*) row.data(), row.size());
        }
    };
    if (m.interlace)
        for (auto [x0, y0, dx, dy] : { std::array<int, 4> { 0, 0, 8, 8 }, { 4, 0, 8, 8 }, { 0, 4, 4, 8 }, { 2, 0, 4, 4 }, { 0, 2, 2, 4 }, { 1, 0, 2, 2 }, { 0, 1, 1, 2 } })
            rowsOf (x0, y0, dx, dy);
    else rowsOf (0, 0, 1, 1);
    std::string out ("\x89PNG\r\n\x1a\n", 8), header;
    put32 (header, (uint32_t) m.width);
    put32 (header, (uint32_t) m.height);
    header += std::string ({ (char) m.depth, (char) m.colour, 0, 0, (char) (m.interlace ? 1 : 0) });
    chunk (out, "IHDR", header);
    if (! m.palette.empty()) chunk (out, "PLTE", std::string (m.palette.begin(), m.palette.end()));
    if (! m.transparency.empty()) chunk (out, "tRNS", std::string (m.transparency.begin(), m.transparency.end()));
    chunk (out, "IDAT", kf::zlib::compressData (raw.data(), raw.size()));
    chunk (out, "IEND", {});
    return out;
}

std::vector<Made> kinds()
{
    std::vector<Made> all;
    auto wave = [] (int bits) { return [bits] (int x, int y, int c) { return (uint32_t) ((x * 5 + y * 3 + c * 7) % (1 << bits)); }; };
    for (int depth : { 1, 2, 4, 8, 16 })
        for (bool interlaced : { false, true })
            all.push_back ({ "grey", 13, 11, depth, 0, interlaced, {}, {}, wave (depth) });
    all.push_back ({ "grey, a transparent grey", 9, 7, 8, 0, false, {}, { 0, 5 }, wave (8) });
    all.push_back ({ "grey 16, a transparent grey", 9, 7, 16, 0, false, {}, { 0, 10 }, wave (16) });
    for (int depth : { 8, 16 })
        for (bool interlaced : { false, true })
        {
            all.push_back ({ "grey and alpha", 11, 9, depth, 4, interlaced, {}, {}, wave (depth) });
            all.push_back ({ "RGB", 11, 9, depth, 2, interlaced, {}, {}, wave (depth) });
            all.push_back ({ "RGBA", 11, 9, depth, 6, interlaced, {}, {}, wave (depth) });
        }
    all.push_back ({ "RGB, a transparent colour", 9, 7, 8, 2, false, {}, { 0, 5, 0, 12, 0, 19 }, wave (8) });
    std::vector<uint8_t> palette;
    for (int i = 0; i < 256; ++i) { palette.push_back ((uint8_t) (i * 3)); palette.push_back ((uint8_t) (255 - i)); palette.push_back ((uint8_t) (i * 7)); }
    std::vector<uint8_t> alphas;
    for (int i = 0; i < 40; ++i) alphas.push_back ((uint8_t) (i * 6));
    for (int depth : { 1, 2, 4, 8 })
        for (bool interlaced : { false, true })
        {
            // As many colours as the depth allows, and no more transparencies than colours (PNG's rules).
            const size_t colours = (size_t) 1 << depth;
            const std::vector<uint8_t> own (palette.begin(), palette.begin() + (std::ptrdiff_t) (3 * colours));
            const std::vector<uint8_t> clear (alphas.begin(), alphas.begin() + (std::ptrdiff_t) std::min (alphas.size(), colours));
            all.push_back ({ "palette", 13, 11, depth, 3, interlaced, own, {}, wave (depth) });
            all.push_back ({ "palette with alpha", 13, 11, depth, 3, interlaced, own, clear, wave (depth) });
        }
    return all;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6): pictures: a PNG JUCE writes is read as JUCE reads it, and one Kalibre writes JUCE reads as its own")
{
    for (auto& [name, img] : juceMade())
    {
        const auto theirs = juceWrite (img);
        const auto mine = kf::draw::Image::readPng (theirs.data(), theirs.size());
        CHECK (mine.isValid());
        CHECK_EQ (mine.hasAlpha(), img.hasAlphaChannel());
        const auto read = juceRead (theirs);
        const auto d = compare (mine, read);
        std::printf ("  %s, JUCE's file: %d pixels differ (by %d at most)\n", name, d.pixels, d.most);
        checkSame (d);
        // The same pixels written by each: read by JUCE, and by Kalibre, each file the same, to the pixel.
        kf::draw::Image same (img.getWidth(), img.getHeight(), img.hasAlphaChannel());
        for (int y = 0; y < img.getHeight(); ++y)
            for (int x = 0; x < img.getWidth(); ++x) same.setPixel (x, y, juceArgb (img, x, y));
        const auto written = same.png();
        CHECK (! written.empty());
        const auto byJuce = juceRead (written);
        CHECK (byJuce.isValid());
        CHECK_EQ (byJuce.hasAlphaChannel(), read.hasAlphaChannel());
        const auto juceReads = compare (byJuce, read);
        const auto mineReads = compare (kf::draw::Image::readPng (written.data(), written.size()), juceRead (written));
        std::printf ("  %s, Kalibre's file (%zu bytes, JUCE's %zu): JUCE reads %d pixels otherwise than its own\n", name, written.size(), theirs.size(), juceReads.pixels);
        CHECK_EQ (juceReads.pixels, 0);
        checkSame (mineReads);
        const auto mineOfTheirs = kf::draw::Image::readPng (theirs.data(), theirs.size()), mineOfMine = kf::draw::Image::readPng (written.data(), written.size());
        int differ = 0;
        for (int y = 0; y < img.getHeight(); ++y)
            for (int x = 0; x < img.getWidth(); ++x) differ += mineOfTheirs.pixel (x, y) != mineOfMine.pixel (x, y) ? 1 : 0;
        CHECK_EQ (differ, 0);
    }
}

TEST ("stage 6 (0199, layer 7, piece 6): pictures: every kind of PNG read as JUCE reads it; a broken one read by neither")
{
    int kindsRead = 0;
    for (const auto& m : kinds())
    {
        const auto bytes = pngOf (m);
        const auto mine = kf::draw::Image::readPng (bytes.data(), bytes.size());
        const auto theirs = juceRead (bytes);
        CHECK (theirs.isValid());
        CHECK (mine.isValid());
        if (! mine.isValid() || ! theirs.isValid()) continue;
       #if ! KF_MAC
        CHECK_EQ (mine.hasAlpha(), theirs.hasAlphaChannel());   // (the Mac's reader makes every one ARGB)
       #endif
        const auto d = compare (mine, theirs);
        if (d.pixels != 0)
            std::printf ("  %s, %d bits%s: %d pixels differ (by %d at most; the first: %08x and JUCE's %08x)\n", m.name, m.depth, m.interlace ? ", interlaced" : "", d.pixels, d.most,
                         mine.pixel (1, 0), juceArgb (theirs, 1, 0));
        checkSame (d);
        ++kindsRead;
    }
    std::printf ("  %d kinds read\n", kindsRead);
    // Broken: cut short, a checksum wrong, not a PNG.
    auto good = pngOf (kinds()[0]);
    for (const auto& broken : { good.substr (0, good.size() / 2), std::string ("not a picture at all"),
                                [g = good] () mutable { g[20] ^= 0x40; return g; }() })
    {
        CHECK (! kf::draw::Image::readPng (broken.data(), broken.size()).isValid());
        CHECK (! juceRead (broken).isValid());
    }
}

TEST ("stage 6 (0199, layer 7, piece 6): pictures: an Image shares its pixels until one is changed, as JUCE's")
{
    kf::draw::Image a (4, 3);
    CHECK (a.isValid());
    CHECK_EQ (a.pixel (1, 1), 0u);
    auto b = a;
    CHECK (b == a);
    b.setPixel (1, 1, 0xff102030u);
    CHECK (! (b == a));
    CHECK_EQ (a.pixel (1, 1), 0u);
    CHECK_EQ (b.pixel (1, 1), 0xff102030u);
    kf::draw::Image opaque (2, 2, false);
    CHECK_EQ (opaque.pixel (0, 0), 0xff000000u);
    CHECK (! kf::draw::Image().isValid());
    CHECK (kf::draw::Image().png().empty());
}

TEST ("stage 6 (0199, layer 7, piece 6): pictures: made smaller or bigger as JUCE's rescaled at high quality, within a few shades; a flat colour stays itself; a part cut out as JUCE's getClippedImage")
{
    // A picture with sharp edges, gradients and clear parts: a plug-in's window, more or less.
    juce::Image theirs (juce::Image::ARGB, 300, 180, true);
    {
        juce::Graphics g (theirs);
        g.setGradientFill (juce::ColourGradient (juce::Colours::darkblue, 0, 0, juce::Colours::orange, 300, 180, false));
        g.fillRect (0, 0, 300, 150);
        g.setColour (juce::Colours::white);
        g.drawRect (20, 20, 100, 60, 3);
        g.setColour (juce::Colours::red.withAlpha (0.5f));
        g.fillEllipse (150.0f, 40.0f, 90.0f, 90.0f);
        for (int x = 0; x < 300; x += 6) { g.setColour (juce::Colours::black); g.fillRect (x, 150, 3, 30); }
    }
    kf::draw::Image mine (300, 180, true);
    for (int y = 0; y < 180; ++y)
        for (int x = 0; x < 300; ++x) mine.setPixel (x, y, juceArgb (theirs, x, y));

    for (auto [w, h] : { std::pair { 150, 90 }, { 100, 60 }, { 223, 97 }, { 37, 211 }, { 600, 360 }, { 300, 180 } })
    {
        const auto a = mine.rescaled (w, h);
        const auto b = theirs.rescaled (w, h, juce::Graphics::highResamplingQuality);
        CHECK_EQ (a.getWidth(), w);
        CHECK_EQ (a.getHeight(), h);
        CHECK (a.hasAlpha());
        double sum = 0;
        int most = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const auto p = a.pixel (x, y), q = juceArgb (b, x, y);
                for (int ch = 0; ch < 4; ++ch)
                {
                    const int d = std::abs ((int) ((p >> (8 * ch)) & 0xff) - (int) ((q >> (8 * ch)) & 0xff));
                    sum += d;
                    most = std::max (most, d);
                }
            }
        const double mean = sum / (4.0 * w * h);
        std::printf ("  %dx%d: on average %.2f shades from JUCE's (at most %d)\n", w, h, mean, most);
        CHECK (mean < 8.0);   // JUCE rescales its own way on each system (the Mac through Apple's)
        if (w == 300) CHECK (a == mine);   // the same size: the same picture
    }
    // A flat colour stays that colour, every size.
    kf::draw::Image flat (40, 30, false);
    for (int y = 0; y < 30; ++y)
        for (int x = 0; x < 40; ++x) flat.setPixel (x, y, 0xff336699u);
    for (auto [w, h] : { std::pair { 17, 11 }, { 80, 60 }, { 3, 2 }, { 1, 1 } })
    {
        const auto r = flat.rescaled (w, h);
        CHECK (! r.hasAlpha());
        int off = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) off += r.pixel (x, y) != 0xff336699u ? 1 : 0;
        CHECK_EQ (off, 0);
    }
    // Exactly, by hand: smaller, each pixel the average of what it covers, by how much;
    // bigger, blended between the two nearest pixels' centres.
    auto row = [] (std::vector<uint32_t> greys)
    {
        kf::draw::Image r ((int) greys.size(), 1, false);
        for (size_t i = 0; i < greys.size(); ++i) r.setPixel ((int) i, 0, 0xff000000u | greys[i] * 0x010101u);
        return r;
    };
    auto greys = [] (const kf::draw::Image& r)
    {
        std::vector<uint32_t> out;
        for (int x = 0; x < r.getWidth(); ++x) out.push_back (r.pixel (x, 0) & 0xff);
        return out;
    };
    CHECK ((greys (row ({ 0, 0, 255 }).rescaled (2, 1)) == std::vector<uint32_t> { 0, 170 }));        // 1.5 pixels each: (0.5 x 0 + 255) / 1.5
    CHECK ((greys (row ({ 0, 100, 200, 40 }).rescaled (2, 1)) == std::vector<uint32_t> { 50, 120 }));
    CHECK ((greys (row ({ 0, 255 }).rescaled (4, 1)) == std::vector<uint32_t> { 0, 64, 191, 255 }));   // a quarter and three quarters of the way
    CHECK ((greys (row ({ 10, 20, 30, 40, 50, 60 }).rescaled (1, 1)) == std::vector<uint32_t> { 35 }));
    // Clear pixels don't darken their neighbours (premultiplied): half clear white, half opaque white, is white at half.
    kf::draw::Image halfClear (2, 1, true);
    halfClear.setPixel (1, 0, 0xffffffffu);
    CHECK_EQ (halfClear.rescaled (1, 1).pixel (0, 0), 0x80808080u);

    CHECK (! mine.rescaled (0, 10).isValid());
    CHECK (! kf::draw::Image().rescaled (10, 10).isValid());

    // A part cut out: JUCE's, cut to the picture.
    for (auto [x, y, w, h] : { std::array { 10, 20, 50, 40 }, { -5, -5, 30, 30 }, { 280, 170, 50, 50 }, { 0, 0, 300, 180 } })
    {
        const auto a = mine.clipped (x, y, w, h);
        const auto b = theirs.getClippedImage ({ x, y, w, h });
        CHECK_EQ (a.getWidth(), b.getWidth());
        CHECK_EQ (a.getHeight(), b.getHeight());
        CHECK_EQ (compare (a, b).pixels, 0);
    }
    CHECK (! mine.clipped (400, 400, 10, 10).isValid());
}

#include "Theme.h"
#include "JuceLook.h"
#include <random>

using namespace kal;

TEST ("stage 6 (0199, layer 7, piece 6, step 9): a picture of Kalibre's own turned to the theme's device colours is JUCE's picture turned, pixel for pixel, in every theme")
{
    std::mt19937 dice (909);
    const int w = 97, h = 61;
    juce::Image theirs (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
    kf::draw::Image mine (w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            // Opaque mostly, as a device draws; some see-through, some clear; a few colours again and again.
            const uint8_t a = dice() % 4 == 0 ? (uint8_t) (dice() % 256) : 255;
            const uint32_t c = dice() % 3 == 0 ? 0xff336699u : (uint32_t) dice();
            const auto px = kf::draw::premultiplied (a, (uint8_t) (c >> 16), (uint8_t) (c >> 8), (uint8_t) c);
            mine.setPixel (x, y, px);
            theirs.setPixelAt (x, y, juce::Colour ((uint8_t) (c >> 16), (uint8_t) (c >> 8), (uint8_t) c, a));
        }
    int inputsApart = 0;
    {
        const juce::Image::BitmapData bits (theirs, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (mine.pixel (x, y) != reinterpret_cast<const juce::PixelARGB*> (bits.getPixelPointer (x, y))->getNativeARGB())
                { if (inputsApart++ < 3) std::printf ("  in %08x %08x\n", mine.pixel (x, y), reinterpret_cast<const juce::PixelARGB*> (bits.getPixelPointer (x, y))->getNativeARGB()); }
    }
    CHECK_EQ (inputsApart, 0);
    const int before = theme::currentPalette();
    const auto first = mine.pixel (0, 0);
    int apart = 0, themes = 0;
    for (int palette = 0; palette < (int) theme::palettes().size(); ++palette, ++themes)
    {
        theme::usePalette (palette);
        auto a = mine;
        auto b = theirs.createCopy();
        theme::deviceColours (a);
        theme::deviceColours (b);
        const juce::Image::BitmapData bits (b, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const auto t = reinterpret_cast<const juce::PixelARGB*> (bits.getPixelPointer (x, y))->getNativeARGB();
                if (a.pixel (x, y) != t && apart++ < 4) std::printf ("  out %08x %08x (from %08x)\n", a.pixel (x, y), t, mine.pixel (x, y));
            }
    }
    theme::usePalette (before);
    CHECK_EQ (mine.pixel (0, 0), first);   // its copies were turned, not it
    std::printf ("  %d themes, %d pixels apart\n", themes, apart);
    CHECK (themes > 1);
    CHECK_EQ (apart, 0);
}
