// kf::draw::Image's PNG, against JUCE's PNGImageFormat (0199 layer 7, piece 6, step 7):
// what JUCE writes read the same; what Kalibre writes read by JUCE as its own is; and every
// kind of PNG (grey, palette, RGB, alpha, 1 to 16 bits, a transparent colour, interlaced),
// made here byte by byte, read as JUCE reads it.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Image.h"
#include "References.h"
#include "Zip.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_graphics/juce_graphics.h>
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace refs = kal::testing::references;

// JUCE's answers are kept in Tests/App/References/pictures/ (0199 layer 7, piece 8): the
// files JUCE wrote, and the pixels JUCE read, a file per system (the Mac's JUCE reads PNGs
// through Core Image, the others' through libpng), asked live only while JUCE is here.
namespace
{
// How many pixels differ, and by how much at most (in any channel).
struct Difference { int pixels = 0, most = 0; };
Difference compare (const kf::draw::Image& a, const kf::draw::Image& b)
{
    Difference d;
    if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return { -1, 255 };
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
        {
            const uint32_t p = a.pixel (x, y), q = b.pixel (x, y);
            if (p == q) continue;
            ++d.pixels;
            for (int s = 0; s < 32; s += 8) d.most = std::max (d.most, std::abs ((int) ((p >> s) & 255) - (int) ((q >> s) & 255)));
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

// A picture as lines, to keep: its size and whether it has alpha, then a line of pixels
// (premultiplied 0xAARRGGBB) a row; "none" for no picture.
void addLines (std::vector<std::string>& out, const kf::draw::Image& img)
{
    if (! img.isValid()) { out.push_back ("none"); return; }
    out.push_back (std::to_string (img.getWidth()) + " " + std::to_string (img.getHeight()) + (img.hasAlpha() ? " alpha" : " opaque"));
    for (int y = 0; y < img.getHeight(); ++y)
    {
        std::string row;
        char hex[12];
        for (int x = 0; x < img.getWidth(); ++x) { std::snprintf (hex, sizeof (hex), "%08x", (unsigned) img.pixel (x, y)); row += hex; }
        out.push_back (row);
    }
}

// The picture at `at` in kept lines, and `at` moved past it.
kf::draw::Image pictureAt (const std::vector<std::string>& lines, size_t& at)
{
    if (at >= lines.size()) return {};
    const auto head = lines[at++];
    int w = 0, h = 0;
    char kind[16] = {};
    if (head == "none" || std::sscanf (head.c_str(), "%d %d %15s", &w, &h, kind) != 3) return {};
    kf::draw::Image img (w, h, std::string (kind) == "alpha");
    for (int y = 0; y < h && at < lines.size(); ++y, ++at)
        for (int x = 0; x < w && (size_t) (x * 8 + 8) <= lines[at].size(); ++x)
            img.setPixel (x, y, (uint32_t) std::stoul (lines[at].substr ((size_t) x * 8, 8), nullptr, 16));
    return img;
}

// Bytes JUCE wrote, kept as a file of their own, a file per system ("<name>-mac.png"):
// written when recording, checked against JUCE's live bytes while JUCE is here (a
// difference said, not failed, where this system's aren't kept: they're the Mac's then);
// the kept ones once JUCE has gone.
std::string keptBytes (const kf::String& name, const std::string& juceLive)
{
    const auto file = refs::file (name + "-" + refs::systemName() + ".png");
   #if KALIBRE_TESTS_ASK_JUCE
    if (refs::recording())
    {
        file.getParentDirectory().createDirectory();
        CHECK (file.replaceWithData (juceLive.data(), juceLive.size()));
        std::printf ("  recorded %s\n", file.getFullPathName().toRawUTF8());
        return juceLive;
    }
    std::string kept;
    if (file.existsAsFile() && file.loadFileAsData (kept)) CHECK (kept == juceLive);
    else std::printf ("  no file of JUCE's kept for this system (%s): JUCE's live one\n", file.getFullPathName().toRawUTF8());
    return juceLive;
   #else
    (void) juceLive;
    std::string kept;
    CHECK (file.loadFileAsData (kept));
    return kept;
   #endif
}

// Pictures to write: colours and every alpha, an opaque one of odd size, a clear one. Made
// with kf's premultiplying, which is JUCE's Colour's (checked against JUCE's while it's here).
struct Picture
{
    const char* name;
    int width, height;
    bool alpha;
    std::function<std::array<uint8_t, 4> (int x, int y)> argb;   // unpremultiplied
};

std::vector<Picture> pictures()
{
    return {
        { "colours, every alpha", 97, 61, true, [] (int x, int y) { return std::array<uint8_t, 4> { (uint8_t) ((x * 61 + y * 7) & 255), (uint8_t) (x * 37 + y), (uint8_t) (y * 11 + x * 3), (uint8_t) (x ^ y) }; } },
        { "opaque", 33, 17, false, [] (int x, int y) { return std::array<uint8_t, 4> { 255, (uint8_t) (x * 7), (uint8_t) (y * 15), (uint8_t) (x * y) }; } },
        { "clear", 5, 3, true, nullptr },
    };
}

kf::draw::Image made (const Picture& p)
{
    kf::draw::Image img (p.width, p.height, p.alpha);
    if (p.argb)
        for (int y = 0; y < p.height; ++y)
            for (int x = 0; x < p.width; ++x)
            {
                const auto c = p.argb (x, y);
                img.setPixel (x, y, kf::draw::premultiplied (c[0], c[1], c[2], c[3]));
            }
    return img;
}

#if KALIBRE_TESTS_ASK_JUCE
// A JUCE image's pixel, premultiplied 0xAARRGGBB, as kf keeps it.
uint32_t juceArgb (const juce::Image& img, int x, int y)
{
    if (! img.hasAlphaChannel()) return img.getPixelAt (x, y).getARGB() | 0xff000000u;
    const juce::Image::BitmapData d (img, juce::Image::BitmapData::readOnly);
    return ((const juce::PixelARGB*) d.getPixelPointer (x, y))->getNativeARGB();
}

// JUCE's picture as kf's: the same pixels, alpha or not as JUCE has it.
kf::draw::Image ofJuce (const juce::Image& img)
{
    if (! img.isValid()) return {};
    kf::draw::Image out (img.getWidth(), img.getHeight(), img.hasAlphaChannel());
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x) out.setPixel (x, y, juceArgb (img, x, y));
    return out;
}

juce::Image juceRead (const std::string& bytes) { return juce::ImageFileFormat::loadFrom (bytes.data(), bytes.size()); }

std::string juceWrite (const juce::Image& img)
{
    juce::MemoryOutputStream out;
    juce::PNGImageFormat().writeImageToStream (img, out);
    return std::string ((const char*) out.getData(), out.getDataSize());
}

juce::Image juceMade (const Picture& p)
{
    juce::Image img (p.alpha ? juce::Image::ARGB : juce::Image::RGB, p.width, p.height, true, juce::SoftwareImageType());
    if (p.argb)
        for (int y = 0; y < p.height; ++y)
            for (int x = 0; x < p.width; ++x)
            {
                const auto c = p.argb (x, y);
                img.setPixelAt (x, y, p.alpha ? juce::Colour (c[1], c[2], c[3], c[0]) : juce::Colour (c[1], c[2], c[3]));
            }
    return img;
}
#endif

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
    const auto all = pictures();
    std::vector<std::string> verdicts, juceVerdicts;
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& p = all[i];
        const auto mine = made (p);
        const auto written = mine.png();
        CHECK (! written.empty());
        const auto name = kf::String ("pictures/") + kf::String ((int) i);
        // JUCE's file of the picture, JUCE's reading of it, and of Kalibre's file.
        std::string juceFile;
        std::vector<std::string> juceReads;
       #if KALIBRE_TESTS_ASK_JUCE
        {
            const auto img = juceMade (p);
            CHECK_EQ (compare (mine, ofJuce (img)).pixels, 0);   // the same pixels made by each
            juceFile = juceWrite (img);
            const auto read = juceRead (juceFile);
            addLines (juceReads, ofJuce (read));
            const auto byJuce = juceRead (written);
            const auto apart = compare (ofJuce (byJuce), ofJuce (read)).pixels;
            juceVerdicts.push_back (std::string (p.name) + ": Kalibre's file " + refs::fingerprint (written) + ", JUCE reads "
                                    + (apart == 0 ? std::string ("it as its own") : std::to_string (apart) + " pixels otherwise")
                                    + (byJuce.hasAlphaChannel() == read.hasAlphaChannel() ? "" : ", its alpha otherwise"));
        }
       #endif
        const auto theirs = keptBytes (name + "-juce-wrote", juceFile);
        const auto kept = refs::juceWordsOnThisSystem (name + "-juce-read", juceReads);
        size_t at = 0;
        const auto read = pictureAt (kept, at);
        CHECK (read.isValid());
        const auto mineOfTheirs = kf::draw::Image::readPng (theirs.data(), theirs.size());
        CHECK (mineOfTheirs.isValid());
        CHECK_EQ (mineOfTheirs.hasAlpha(), p.alpha);
        const auto d = compare (mineOfTheirs, read);
        std::printf ("  %s, JUCE's file: %d pixels differ (by %d at most)\n", p.name, d.pixels, d.most);
        checkSame (d);
        // The same pixels written by Kalibre: JUCE reads Kalibre's file as its own, and
        // Kalibre reads its own file as it reads JUCE's, to the pixel.
        verdicts.push_back (std::string (p.name) + ": Kalibre's file " + refs::fingerprint (written) + ", JUCE reads it as its own");
        std::printf ("  %s, Kalibre's file: %zu bytes, JUCE's %zu\n", p.name, written.size(), theirs.size());
        const auto mineOfMine = kf::draw::Image::readPng (written.data(), written.size());
        checkSame (compare (mineOfMine, read));
        CHECK_EQ (compare (mineOfTheirs, mineOfMine).pixels, 0);
    }
    // (Kalibre's file as JUCE read it: kept by its fingerprint, so a change to how Kalibre
    // writes one fails here until JUCE's verdict on the new file is kept.)
    CHECK_EQ (verdicts, refs::juceWordsOnThisSystem ("pictures/juce-reads-kalibres", juceVerdicts));
}

TEST ("stage 6 (0199, layer 7, piece 6): pictures: every kind of PNG read as JUCE reads it; a broken one read by neither")
{
    // Every kind, then broken ones: cut short, not a PNG, a checksum wrong.
    std::vector<std::string> files;
    for (const auto& m : kinds()) files.push_back (pngOf (m));
    const auto good = files[0];
    files.push_back (good.substr (0, good.size() / 2));
    files.push_back ("not a picture at all");
    files.push_back ([g = good] () mutable { g[20] ^= 0x40; return g; }());
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    for (const auto& f : files) addLines (juces, ofJuce (juceRead (f)));
   #endif
    const auto kept = refs::juceWordsOnThisSystem ("pictures/kinds-juce-read", juces);
    const auto all = kinds();
    size_t at = 0;
    int kindsRead = 0;
    for (size_t i = 0; i < files.size(); ++i)
    {
        const auto mine = kf::draw::Image::readPng (files[i].data(), files[i].size());
        const auto theirs = pictureAt (kept, at);
        if (i >= all.size())   // broken: read by neither
        {
            CHECK (! mine.isValid());
            CHECK (! theirs.isValid());
            continue;
        }
        const auto& m = all[i];
        CHECK (theirs.isValid());
        CHECK (mine.isValid());
        if (! mine.isValid() || ! theirs.isValid()) continue;
       #if ! KF_MAC
        CHECK_EQ (mine.hasAlpha(), theirs.hasAlpha());   // (the Mac's reader makes every one ARGB)
       #endif
        const auto d = compare (mine, theirs);
        if (d.pixels != 0)
            std::printf ("  %s, %d bits%s: %d pixels differ (by %d at most; the first: %08x and JUCE's %08x)\n", m.name, m.depth, m.interlace ? ", interlaced" : "", d.pixels, d.most,
                         mine.pixel (1, 0), theirs.pixel (1, 0));
        checkSame (d);
        ++kindsRead;
    }
    CHECK_EQ (at, kept.size());
    std::printf ("  %d kinds read\n", kindsRead);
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

namespace
{
// On average how many shades apart two pictures are, and the most (in any channel).
struct Shades { double mean = 255; int most = 255; };
Shades shadesApart (const kf::draw::Image& a, const kf::draw::Image& b)
{
    if (! a.isValid() || a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return {};
    double sum = 0;
    int most = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
        {
            const auto p = a.pixel (x, y), q = b.pixel (x, y);
            for (int ch = 0; ch < 4; ++ch)
            {
                const int d = std::abs ((int) ((p >> (8 * ch)) & 0xff) - (int) ((q >> (8 * ch)) & 0xff));
                sum += d;
                most = std::max (most, d);
            }
        }
    return { sum / (4.0 * a.getWidth() * a.getHeight()), most };
}

// A picture's pixels as kept: its width, height and whether it has alpha, then each
// premultiplied 0xAARRGGBB pixel, squeezed by zlib. Not a PNG, which keeps colours
// unpremultiplied: a pixel partly seen through comes back a shade or two off.
std::string pixelFile (const kf::draw::Image& img)
{
    std::string raw;
    auto add = [&raw] (uint32_t v) { for (int i = 0; i < 4; ++i) raw += (char) ((v >> (8 * i)) & 0xff); };
    add ((uint32_t) img.getWidth());
    add ((uint32_t) img.getHeight());
    add (img.hasAlpha() ? 1u : 0u);
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x) add (img.pixel (x, y));
    return kf::zlib::compressData (raw.data(), raw.size(), 9);
}
kf::draw::Image fromPixelFile (const std::string& squeezed)
{
    std::string raw;
    if (! kf::zlib::decompressData (squeezed.data(), squeezed.size(), raw) || raw.size() < 12) return {};
    auto at = [&raw] (size_t i)
    {
        uint32_t v = 0;
        for (int k = 0; k < 4; ++k) v |= (uint32_t) (unsigned char) raw[i + (size_t) k] << (8 * k);
        return v;
    };
    const int w = (int) at (0), h = (int) at (4);
    if (raw.size() != 12 + 4 * (size_t) w * (size_t) h) return {};
    kf::draw::Image img (w, h, at (8) != 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) img.setPixel (x, y, at (12 + 4 * ((size_t) y * (size_t) w + (size_t) x)));
    return img;
}

// A picture JUCE drew or rescaled, kept as its pixels (pixelFile), a file per system
// ("<name>-mac.pixels"). While JUCE is here, its live one is checked against the kept one,
// within half a shade on average (CI's optimised Mac build draws a curve's edge a little
// apart from a Debug one's); the kept one is the answer where there is one, else the live one.
kf::draw::Image keptPicture (const kf::String& name, const kf::draw::Image& juceLive)
{
    const auto file = refs::file (name + "-" + refs::systemName() + ".pixels");
   #if KALIBRE_TESTS_ASK_JUCE
    if (refs::recording())
    {
        file.getParentDirectory().createDirectory();
        const auto bytes = pixelFile (juceLive);
        CHECK (file.replaceWithData (bytes.data(), bytes.size()));
        CHECK_EQ (shadesApart (fromPixelFile (bytes), juceLive).most, 0);   // read back as written
        std::printf ("  recorded %s (%zu bytes)\n", file.getFullPathName().toRawUTF8(), bytes.size());
        return juceLive;
    }
    if (! file.existsAsFile())
    {
        std::printf ("  no picture of JUCE's kept for this system (%s): JUCE's live one\n", file.getFullPathName().toRawUTF8());
        return juceLive;
    }
    std::string bytes;
    CHECK (file.loadFileAsData (bytes));
    const auto kept = fromPixelFile (bytes);
    CHECK (kept.isValid());
    const auto apart = shadesApart (kept, juceLive);
    if (apart.most > 0) std::printf ("  JUCE's live picture is %.3f shades from the one kept in %s on average (at most %d)\n", apart.mean, file.getFileName().toRawUTF8(), apart.most);
    CHECK (apart.mean < 0.5);
    return kept;
   #else
    (void) juceLive;
    std::string bytes;
    CHECK (file.loadFileAsData (bytes));
    const auto kept = fromPixelFile (bytes);
    CHECK (kept.isValid());
    return kept;
   #endif
}

#if KALIBRE_TESTS_ASK_JUCE
// Kalibre's picture as JUCE's, of JUCE's own kind on this system (the Mac's draws and
// rescales through Core Graphics).
juce::Image toJuce (const kf::draw::Image& img)
{
    juce::Image out (juce::Image::ARGB, img.getWidth(), img.getHeight(), true);
    const juce::Image::BitmapData d (out, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
        {
            const uint32_t argb = img.pixel (x, y);
            std::memcpy (d.getPixelPointer (x, y), &argb, sizeof (argb));
        }
    return out;
}
#endif

std::string fingerprintOf (const kf::draw::Image& img)
{
    std::vector<std::string> lines;
    addLines (lines, img);
    return refs::fingerprint (refs::joined (lines).toStdString());
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6): pictures: made smaller or bigger as JUCE's rescaled at high quality, within a few shades; a flat colour stays itself; a part cut out as JUCE's getClippedImage")
{
    // A picture with sharp edges, gradients and clear parts, drawn by JUCE: a plug-in's
    // window, more or less. Kept, so both sides start from the same pixels.
    kf::draw::Image drawn;
   #if KALIBRE_TESTS_ASK_JUCE
    {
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
        drawn = ofJuce (theirs);
    }
   #endif
    const auto mine = keptPicture ("pictures/rescale-source", drawn);
    CHECK_EQ (mine.getWidth(), 300);
    CHECK_EQ (mine.getHeight(), 180);

    for (auto [w, h] : { std::pair { 150, 90 }, { 100, 60 }, { 223, 97 }, { 37, 211 }, { 600, 360 }, { 300, 180 } })
    {
        const auto a = mine.rescaled (w, h);
        kf::draw::Image live;
       #if KALIBRE_TESTS_ASK_JUCE
        live = ofJuce (toJuce (mine).rescaled (w, h, juce::Graphics::highResamplingQuality));
       #endif
        const auto b = keptPicture (kf::String ("pictures/rescaled-") + kf::String (w) + "x" + kf::String (h), live);
        CHECK_EQ (a.getWidth(), w);
        CHECK_EQ (a.getHeight(), h);
        CHECK (a.hasAlpha());
        const auto apart = shadesApart (a, b);
        std::printf ("  %dx%d: on average %.2f shades from JUCE's (at most %d)\n", w, h, apart.mean, apart.most);
        CHECK (apart.mean < 8.0);   // JUCE rescales its own way on each system (the Mac through Apple's)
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
    std::vector<std::string> ours, juces;
    for (auto [x, y, w, h] : { std::array { 10, 20, 50, 40 }, { -5, -5, 30, 30 }, { 280, 170, 50, 50 }, { 0, 0, 300, 180 } })
    {
        const auto at = std::to_string (x) + " " + std::to_string (y) + " " + std::to_string (w) + " " + std::to_string (h) + ": ";
        const auto a = mine.clipped (x, y, w, h);
        ours.push_back (at + std::to_string (a.getWidth()) + "x" + std::to_string (a.getHeight()) + " " + fingerprintOf (a));
       #if KALIBRE_TESTS_ASK_JUCE
        const auto b = ofJuce (toJuce (mine).getClippedImage ({ x, y, w, h }));
        juces.push_back (at + std::to_string (b.getWidth()) + "x" + std::to_string (b.getHeight()) + " " + fingerprintOf (b));
       #endif
    }
    CHECK_EQ (ours, refs::juceWordsOnThisSystem ("pictures/clipped", juces));
    CHECK (! mine.clipped (400, 400, 10, 10).isValid());
}

#include "Theme.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "JuceLook.h"
#endif
#include <random>

using namespace kal;

TEST ("stage 6 (0199, layer 7, piece 6, step 9): a picture of Kalibre's own turned to the theme's device colours is JUCE's picture turned, pixel for pixel, in every theme")
{
    std::mt19937 dice (909);
    const int w = 97, h = 61;
    kf::draw::Image mine (w, h);
   #if KALIBRE_TESTS_ASK_JUCE
    juce::Image theirs (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
   #endif
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            // Opaque mostly, as a device draws; some see-through, some clear; a few colours again and again.
            const uint8_t a = dice() % 4 == 0 ? (uint8_t) (dice() % 256) : 255;
            const uint32_t c = dice() % 3 == 0 ? 0xff336699u : (uint32_t) dice();
            mine.setPixel (x, y, kf::draw::premultiplied (a, (uint8_t) (c >> 16), (uint8_t) (c >> 8), (uint8_t) c));
           #if KALIBRE_TESTS_ASK_JUCE
            theirs.setPixelAt (x, y, juce::Colour ((uint8_t) (c >> 16), (uint8_t) (c >> 8), (uint8_t) c, a));
           #endif
        }
    // A line a theme: the picture turned, by its fingerprint; the first the picture itself.
    std::vector<std::string> ours { "made " + fingerprintOf (mine) }, juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces.push_back ("made " + fingerprintOf (ofJuce (theirs)));
   #endif
    const int before = theme::currentPalette();
    const auto first = mine.pixel (0, 0);
    int themes = 0;
    for (int palette = 0; palette < (int) theme::palettes().size(); ++palette, ++themes)
    {
        theme::usePalette (palette);
        auto a = mine;
        theme::deviceColours (a);
        ours.push_back ("theme " + std::to_string (palette) + " " + fingerprintOf (a));
       #if KALIBRE_TESTS_ASK_JUCE
        auto b = theirs.createCopy();
        theme::deviceColours (b);
        juces.push_back ("theme " + std::to_string (palette) + " " + fingerprintOf (ofJuce (b)));
       #endif
    }
    theme::usePalette (before);
    CHECK_EQ (mine.pixel (0, 0), first);   // its copies were turned, not it
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepOnThisSystem ("pictures/device-colours", juces);
   #endif
    const int apart = refs::differingOnThisSystem ("pictures/device-colours", ours, juces);
    std::printf ("  %d themes, %d pictures apart\n", themes, apart);
    CHECK (themes > 1);
    CHECK_EQ (apart, 0);
}
