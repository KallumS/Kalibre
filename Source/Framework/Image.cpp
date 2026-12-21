// kf::draw::Image and its PNG files, read and written as libpng does for JUCE
// (Image.h, docs/framework/image.md; 0199 layer 7, piece 6, step 7).
#include "Image.h"
#include "BuiltFor.h"
#if KF_MAC
 #include "DrawMac.h"
#elif KF_WINDOWS
 #include "DrawWin.h"
#else
 #include "DrawLinux.h"
#endif
#include <cstddef>
#include <cmath>

#include "KfZlibSettings.h"
#include "zlib/zlib.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace kf::draw
{
uint32_t premultiplied (uint8_t a, uint8_t r, uint8_t g, uint8_t b) noexcept
{
    if (a == 0) return 0;
    if (a != 0xff)
    {
        r = (uint8_t) ((r * a + 0x7f) >> 8);
        g = (uint8_t) ((g * a + 0x7f) >> 8);
        b = (uint8_t) ((b * a + 0x7f) >> 8);
    }
    return ((uint32_t) a << 24) | ((uint32_t) r << 16) | ((uint32_t) g << 8) | b;
}

void unpremultiplied (uint32_t argb, uint8_t& a, uint8_t& r, uint8_t& g, uint8_t& b) noexcept
{
    a = (uint8_t) (argb >> 24);
    r = (uint8_t) (argb >> 16);
    g = (uint8_t) (argb >> 8);
    b = (uint8_t) argb;
    if (a == 0xff) return;
    if (a == 0) { r = g = b = 0; return; }
    r = (uint8_t) std::min (0xffu, (r * 0xffu) / a);
    g = (uint8_t) std::min (0xffu, (g * 0xffu) / a);
    b = (uint8_t) std::min (0xffu, (b * 0xffu) / a);
}

//==============================================================================
Image::Image (int width, int height, bool withAlpha) : picture (Picture::make (width, height)), alpha (withAlpha)
{
    if (! alpha) std::fill (picture->pixels.begin(), picture->pixels.end(), 0xff000000u);
}

Image::Image (std::shared_ptr<Picture> p, bool withAlpha) : picture (std::move (p)), alpha (withAlpha) {}

uint32_t Image::pixel (int x, int y) const noexcept
{
    if (picture == nullptr || x < 0 || y < 0 || x >= picture->width || y >= picture->height) return 0;
    return picture->pixels[(size_t) y * (size_t) picture->width + (size_t) x];
}

Picture& Image::edit()
{
    if (picture == nullptr) picture = Picture::make (0, 0);
    if (picture.use_count() > 1)
    {
        auto copy = Picture::make (picture->width, picture->height);
        copy->pixels = picture->pixels;
        picture = std::move (copy);
    }
    else
    {
        static std::atomic<uint64_t> changed { 1ull << 62 };   // a drawer's copy kept by number: a new one
        picture->id = ++changed;
    }
    return *picture;
}

Image Image::clipped (int x, int y, int w, int h) const
{
    if (! isValid()) return {};
    const int x0 = std::max (0, x), y0 = std::max (0, y);
    const int x1 = std::min (getWidth(), x + std::max (0, w)), y1 = std::min (getHeight(), y + std::max (0, h));
    if (x1 <= x0 || y1 <= y0) return {};
    Image out (x1 - x0, y1 - y0, alpha);
    auto& to = out.edit();
    for (int row = y0; row < y1; ++row)
        std::copy (picture->pixels.begin() + (std::ptrdiff_t) row * picture->width + x0,
                   picture->pixels.begin() + (std::ptrdiff_t) row * picture->width + x1,
                   to.pixels.begin() + (std::ptrdiff_t) (row - y0) * to.width);
    return out;
}

Image Image::rescaled (int w, int h) const
{
    if (! isValid() || w <= 0 || h <= 0) return {};
    if (w == getWidth() && h == getHeight()) return *this;
    const int sw = getWidth(), sh = getHeight();
    const auto& src = picture->pixels;
    // Each output pixel's span of source pixels along one side, with how much of each it covers.
    struct Span { int first = 0; std::vector<double> weights; };
    auto spans = [] (int from, int to)
    {
        std::vector<Span> out ((size_t) to);
        const double step = (double) from / (double) to;
        for (int i = 0; i < to; ++i)
        {
            auto& s = out[(size_t) i];
            if (step >= 1.0)
            {
                // Smaller: the source pixels it covers, each by the part it covers.
                const double a = i * step, b = a + step;
                s.first = (int) std::floor (a);
                for (int k = s.first; k < from && k < b; ++k)
                    s.weights.push_back (std::min (b, (double) k + 1) - std::max (a, (double) k));
            }
            else
            {
                // Bigger: between the two nearest source pixels' centres.
                const double c = (i + 0.5) * step - 0.5;
                const int k = (int) std::floor (c);
                const double t = c - k;
                s.first = std::clamp (k, 0, from - 1);
                if (k < 0) s.weights = { 1.0 };
                else if (k + 1 >= from) s.weights = { 1.0 };
                else s.weights = { 1.0 - t, t };
            }
            double sum = 0;
            for (auto v : s.weights) sum += v;
            for (auto& v : s.weights) v /= sum;
        }
        return out;
    };
    const auto xs = spans (sw, w), ys = spans (sh, h);
    // Across first, then down, in premultiplied channels (no colour bleeds from clear pixels).
    std::vector<double> across ((size_t) sh * (size_t) w * 4);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < w; ++x)
        {
            double c[4] = {};
            const auto& s = xs[(size_t) x];
            for (size_t k = 0; k < s.weights.size(); ++k)
            {
                const uint32_t p = src[(size_t) y * (size_t) sw + (size_t) (s.first + (int) k)];
                for (int ch = 0; ch < 4; ++ch) c[ch] += s.weights[k] * (double) ((p >> (24 - 8 * ch)) & 0xff);
            }
            for (int ch = 0; ch < 4; ++ch) across[((size_t) y * (size_t) w + (size_t) x) * 4 + (size_t) ch] = c[ch];
        }
    Image out (w, h, alpha);
    auto& to = out.edit();
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            double c[4] = {};
            const auto& s = ys[(size_t) y];
            for (size_t k = 0; k < s.weights.size(); ++k)
                for (int ch = 0; ch < 4; ++ch)
                    c[ch] += s.weights[k] * across[((size_t) (s.first + (int) k) * (size_t) w + (size_t) x) * 4 + (size_t) ch];
            uint32_t v[4];
            for (int ch = 0; ch < 4; ++ch) v[ch] = (uint32_t) std::clamp ((int) std::lround (c[ch]), 0, 255);
            if (! alpha) v[0] = 0xff;
            for (int ch = 1; ch < 4; ++ch) v[ch] = std::min (v[ch], v[0]);   // premultiplied: never more than its alpha
            to.pixels[(size_t) y * (size_t) w + (size_t) x] = (v[0] << 24) | (v[1] << 16) | (v[2] << 8) | v[3];
        }
    return out;
}

void Image::setPixel (int x, int y, uint32_t argb)
{
    if (picture == nullptr || x < 0 || y < 0 || x >= picture->width || y >= picture->height) return;
    edit().pixels[(size_t) y * (size_t) picture->width + (size_t) x] = alpha ? argb : (argb | 0xff000000u);
}

//==============================================================================
namespace
{
const uint8_t signature[8] = { 137, 'P', 'N', 'G', '\r', '\n', 26, '\n' };

uint32_t be32 (const uint8_t* p) { return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | p[3]; }

uint8_t paeth (int a, int b, int c)
{
    const int p = a + b - c, pa = std::abs (p - a), pb = std::abs (p - b), pc = std::abs (p - c);
    if (pa <= pb && pa <= pc) return (uint8_t) a;
    return (uint8_t) (pb <= pc ? b : c);
}

// One row's filter undone, in place (`prior` the row above, unfiltered; null for none).
bool unfilter (int type, uint8_t* row, const uint8_t* prior, size_t length, size_t bpp)
{
    for (size_t i = 0; i < length; ++i)
    {
        const int a = i >= bpp ? row[i - bpp] : 0, b = prior != nullptr ? prior[i] : 0, c = prior != nullptr && i >= bpp ? prior[i - bpp] : 0;
        switch (type)
        {
            case 0: break;
            case 1: row[i] = (uint8_t) (row[i] + a); break;
            case 2: row[i] = (uint8_t) (row[i] + b); break;
            case 3: row[i] = (uint8_t) (row[i] + ((a + b) >> 1)); break;
            case 4: row[i] = (uint8_t) (row[i] + paeth (a, b, c)); break;
            default: return false;
        }
    }
    return true;
}

struct Header
{
    uint32_t width = 0, height = 0;
    int depth = 0, colour = 0, interlace = 0;
    int channels() const { return colour == 0 ? 1 : colour == 2 ? 3 : colour == 3 ? 1 : colour == 4 ? 2 : 4; }
    bool valid() const
    {
        if (width == 0 || height == 0 || width > 0x7fffffff || height > 0x7fffffff || interlace > 1) return false;
        switch (colour)
        {
            case 0: return depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16;
            case 3: return depth == 1 || depth == 2 || depth == 4 || depth == 8;
            case 2: case 4: case 6: return depth == 8 || depth == 16;
            default: return false;
        }
    }
};

// A sample of `depth` bits at index `i` in a row.
uint32_t sample (const uint8_t* row, size_t i, int depth)
{
    if (depth == 8) return row[i];
    if (depth == 16) return ((uint32_t) row[2 * i] << 8) | row[2 * i + 1];
    const size_t bit = i * (size_t) depth;
    const int shift = 8 - depth - (int) (bit & 7);
    return (row[bit >> 3] >> shift) & ((1u << depth) - 1);
}

// To 8 bits as libpng does for JUCE: 16 to their top byte (png_set_strip_16), fewer scaled up (png_set_expand).
uint8_t to8 (uint32_t v, int depth)
{
    switch (depth)
    {
        case 16: return (uint8_t) (v >> 8);
        case 8: return (uint8_t) v;
        case 4: return (uint8_t) (v * 0x11);
        case 2: return (uint8_t) (v * 0x55);
        default: return (uint8_t) (v * 0xff);
    }
}
} // namespace

Image Image::readPng (const void* data, std::size_t size)
{
    const auto* in = static_cast<const uint8_t*> (data);
    if (in == nullptr || size < 8 || std::memcmp (in, signature, 8) != 0) return {};
    Header h;
    std::vector<uint8_t> palette;   // r, g, b
    std::vector<uint8_t> paletteAlpha;
    bool hasKey = false;
    uint32_t keyGrey = 0, keyR = 0, keyG = 0, keyB = 0;
    std::string idat;
    bool seenHeader = false, ended = false;
    for (size_t at = 8; at + 12 <= size && ! ended;)
    {
        const uint32_t length = be32 (in + at);
        if (length > size - at - 12) return {};
        const uint8_t* type = in + at + 4;
        const uint8_t* body = in + at + 8;
        const uint32_t crc = be32 (body + length);
        const bool critical = (type[0] & 0x20) == 0;
        if (critical && (uint32_t) z_crc32 (0, type, (uInt) (length + 4)) != crc) return {};   // libpng: a broken critical chunk is an error
        const std::string name ((const char*) type, 4);
        if (name == "IHDR")
        {
            if (length < 13) return {};
            h.width = be32 (body);
            h.height = be32 (body + 4);
            h.depth = body[8];
            h.colour = body[9];
            h.interlace = body[12];
            if (body[10] != 0 || body[11] != 0 || ! h.valid()) return {};
            seenHeader = true;
        }
        else if (! seenHeader) return {};
        else if (name == "PLTE") palette.assign (body, body + (length / 3) * 3);
        else if (name == "tRNS")
        {
            if (h.colour == 3) paletteAlpha.assign (body, body + length);
            else if (h.colour == 0 && length >= 2) { hasKey = true; keyGrey = ((uint32_t) body[0] << 8) | body[1]; }
            else if (h.colour == 2 && length >= 6)
            {
                hasKey = true;
                keyR = ((uint32_t) body[0] << 8) | body[1];
                keyG = ((uint32_t) body[2] << 8) | body[3];
                keyB = ((uint32_t) body[4] << 8) | body[5];
            }
        }
        else if (name == "IDAT") idat.append ((const char*) body, length);
        else if (name == "IEND") ended = true;
        at += 12 + (size_t) length;
    }
    if (! seenHeader || idat.empty() || (h.colour == 3 && palette.empty())) return {};

    const int channels = h.channels();
    const size_t bitsPerPixel = (size_t) channels * (size_t) h.depth;
    const size_t bpp = std::max<size_t> (1, bitsPerPixel / 8);
    // The passes (Adam7's seven, or the one), and how many bytes they all take.
    struct Pass { int x0, y0, dx, dy; };
    const Pass adam7[7] = { { 0, 0, 8, 8 }, { 4, 0, 8, 8 }, { 0, 4, 4, 8 }, { 2, 0, 4, 4 }, { 0, 2, 2, 4 }, { 1, 0, 2, 2 }, { 0, 1, 1, 2 } };
    const Pass whole[1] = { { 0, 0, 1, 1 } };
    const Pass* passes = h.interlace == 1 ? adam7 : whole;
    const int passCount = h.interlace == 1 ? 7 : 1;
    uint64_t expected = 0;
    for (int p = 0; p < passCount; ++p)
    {
        const uint64_t w = h.width > (uint32_t) passes[p].x0 ? (h.width - passes[p].x0 + passes[p].dx - 1) / passes[p].dx : 0;
        const uint64_t rows = h.height > (uint32_t) passes[p].y0 ? (h.height - passes[p].y0 + passes[p].dy - 1) / passes[p].dy : 0;
        if (w > 0 && rows > 0) expected += rows * (1 + (w * bitsPerPixel + 7) / 8);
    }
    if (expected > ((uint64_t) 1 << 31)) return {};
    std::string raw;
    {
        z_stream z {};
        if (inflateInit (&z) != Z_OK) return {};
        raw.resize ((size_t) expected);
        z.next_in = (Bytef*) idat.data();
        z.avail_in = (uInt) idat.size();
        z.next_out = (Bytef*) raw.data();
        z.avail_out = (uInt) raw.size();
        const int r = inflate (&z, Z_FINISH);
        const auto got = raw.size() - z.avail_out;
        inflateEnd (&z);
        if ((r != Z_STREAM_END && r != Z_BUF_ERROR && r != Z_OK) || got < expected) return {};   // libpng: too little data
    }

    const bool withAlpha = (h.colour & 4) != 0 || (h.colour == 3 ? ! paletteAlpha.empty() : hasKey);
    Image image (Picture::make ((int) h.width, (int) h.height), withAlpha);
    auto& pixels = image.picture->pixels;
    size_t at = 0;
    std::vector<uint8_t> prior;
    for (int p = 0; p < passCount; ++p)
    {
        const auto& pass = passes[p];
        const size_t w = h.width > (uint32_t) pass.x0 ? (h.width - pass.x0 + pass.dx - 1) / pass.dx : 0;
        const size_t rows = h.height > (uint32_t) pass.y0 ? (h.height - pass.y0 + pass.dy - 1) / pass.dy : 0;
        if (w == 0 || rows == 0) continue;
        const size_t length = (w * bitsPerPixel + 7) / 8;
        prior.assign (length, 0);
        for (size_t r = 0; r < rows; ++r)
        {
            auto* row = (uint8_t*) raw.data() + at;
            if (! unfilter (row[0], row + 1, r == 0 ? nullptr : prior.data(), length, bpp)) return {};
            const uint8_t* s = row + 1;
            const size_t y = (size_t) pass.y0 + r * (size_t) pass.dy;
            for (size_t i = 0; i < w; ++i)
            {
                uint8_t a = 0xff, red, green, blue;
                switch (h.colour)
                {
                    case 0:
                    {
                        const auto v = sample (s, i, h.depth);
                        red = green = blue = to8 (v, h.depth);
                        if (hasKey && v == keyGrey) a = 0;
                        break;
                    }
                    case 2:
                    {
                        const auto vr = sample (s, 3 * i, h.depth), vg = sample (s, 3 * i + 1, h.depth), vb = sample (s, 3 * i + 2, h.depth);
                        red = to8 (vr, h.depth); green = to8 (vg, h.depth); blue = to8 (vb, h.depth);
                        if (hasKey && vr == keyR && vg == keyG && vb == keyB) a = 0;
                        break;
                    }
                    case 3:
                    {
                        const auto index = sample (s, i, h.depth);
                        if ((size_t) index * 3 + 2 < palette.size()) { red = palette[index * 3]; green = palette[index * 3 + 1]; blue = palette[index * 3 + 2]; }
                        else red = green = blue = 0;   // as libpng's expansion leaves one past the palette
                        if (index < paletteAlpha.size()) a = paletteAlpha[index];
                        break;
                    }
                    case 4:
                        red = green = blue = to8 (sample (s, 2 * i, h.depth), h.depth);
                        a = to8 (sample (s, 2 * i + 1, h.depth), h.depth);
                        break;
                    default:
                        red = to8 (sample (s, 4 * i, h.depth), h.depth);
                        green = to8 (sample (s, 4 * i + 1, h.depth), h.depth);
                        blue = to8 (sample (s, 4 * i + 2, h.depth), h.depth);
                        a = to8 (sample (s, 4 * i + 3, h.depth), h.depth);
                        break;
                }
                const size_t x = (size_t) pass.x0 + i * (size_t) pass.dx;
                pixels[y * h.width + x] = withAlpha ? premultiplied (a, red, green, blue)
                                                    : (0xff000000u | ((uint32_t) red << 16) | ((uint32_t) green << 8) | blue);
            }
            std::memcpy (prior.data(), row + 1, length);
            at += 1 + length;
        }
    }
    return image;
}

Image Image::readPng (const File& f)
{
    std::string bytes;
    if (! f.loadFileAsData (bytes)) return {};
    return readPng (bytes.data(), bytes.size());
}

//==============================================================================
namespace
{
void put32 (std::string& out, uint32_t v)
{
    for (int i = 3; i >= 0; --i) out.push_back ((char) (v >> (8 * i)));
}

void chunk (std::string& out, const char* type, const std::string& body)
{
    put32 (out, (uint32_t) body.size());
    const size_t start = out.size();
    out.append (type, 4);
    out += body;
    put32 (out, (uint32_t) z_crc32 (0, (const Bytef*) out.data() + start, (uInt) (body.size() + 4)));
}
} // namespace

std::string Image::png() const
{
    if (! isValid()) return {};
    const int w = getWidth(), h = getHeight();
    const size_t bpp = alpha ? 4 : 3, length = (size_t) w * bpp;
    // Each row filtered as libpng chooses by default: the filter whose bytes, as signed, add up least.
    std::string rows;
    rows.reserve ((length + 1) * (size_t) h);
    std::vector<uint8_t> row (length), prior (length, 0), trial (length), best (length);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            uint8_t a, r, g, b;
            unpremultiplied (pixel (x, y), a, r, g, b);
            uint8_t* p = row.data() + (size_t) x * bpp;
            p[0] = r; p[1] = g; p[2] = b;
            if (alpha) p[3] = a;
        }
        int bestType = 0;
        uint64_t bestSum = ~0ull;
        for (int type = 0; type < 5; ++type)
        {
            uint64_t sum = 0;
            for (size_t i = 0; i < length; ++i)
            {
                const int a = i >= bpp ? row[i - bpp] : 0, b = y > 0 ? prior[i] : 0, c = y > 0 && i >= bpp ? prior[i - bpp] : 0;
                const int predicted = type == 0 ? 0 : type == 1 ? a : type == 2 ? b : type == 3 ? (a + b) >> 1 : paeth (a, b, c);
                trial[i] = (uint8_t) (row[i] - predicted);
                sum += (uint64_t) std::abs ((int) (int8_t) trial[i]);
            }
            if (sum < bestSum) { bestSum = sum; bestType = type; best = trial; }
        }
        rows.push_back ((char) bestType);
        rows.append ((const char*) best.data(), length);
        prior = row;
    }
    std::string squeezed;
    {
        z_stream z {};
        if (deflateInit (&z, Z_DEFAULT_COMPRESSION) != Z_OK) return {};
        squeezed.resize (deflateBound (&z, (uLong) rows.size()));
        z.next_in = (Bytef*) rows.data();
        z.avail_in = (uInt) rows.size();
        z.next_out = (Bytef*) squeezed.data();
        z.avail_out = (uInt) squeezed.size();
        const int r = deflate (&z, Z_FINISH);
        squeezed.resize (squeezed.size() - z.avail_out);
        deflateEnd (&z);
        if (r != Z_STREAM_END) return {};
    }
    std::string out ((const char*) signature, 8);
    std::string header;
    put32 (header, (uint32_t) w);
    put32 (header, (uint32_t) h);
    header += std::string ({ (char) 8, (char) (alpha ? 6 : 2), 0, 0, 0 });
    chunk (out, "IHDR", header);
    chunk (out, "IDAT", squeezed);
    chunk (out, "IEND", {});
    return out;
}

bool Image::writePng (const File& f) const
{
    const auto bytes = png();
    return ! bytes.empty() && f.replaceWithData (bytes.data(), bytes.size());
}
Image Image::drawn (int width, int height, float scale, const std::function<void (Canvas&)>& paint)
{
    const int pw = std::max (1, (int) std::lround ((float) std::max (1, width) * scale));
    const int ph = std::max (1, (int) std::lround ((float) std::max (1, height) * scale));
   #if KF_MAC
    auto pixels = macPicture (std::max (1, width), std::max (1, height), scale, paint);
   #elif KF_WINDOWS
    auto pixels = windowsPicture (std::max (1, width), std::max (1, height), scale, paint);
   #else
    auto pixels = linuxPicture (std::max (1, width), std::max (1, height), scale, paint);
   #endif
    auto made = Picture::make (pw, ph);
    if (pixels.size() == made->pixels.size()) made->pixels = std::move (pixels);
    return Image (std::move (made));
}

} // namespace kf::draw
