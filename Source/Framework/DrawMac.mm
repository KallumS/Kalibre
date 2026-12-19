/*
    kf::draw on the Mac's own drawing - see DrawMac.h. JUCE's rules kept:
    drawRect's border inside the box; a rounded rectangle's, an ellipse's and
    a line's outline centred on it; paths filled non-zero; drawText one line,
    "..." when asked; drawFittedText by GlyphArrangement::addFittedText's
    steps (one line if it fits, else squeezed to no narrower than minScale,
    else over more lines in a smaller font, else squeezed and cut with "...").
*/

#include "DrawMac.h"

#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace kf::draw
{
namespace
{
CGContextRef ctx (void* c) { return (CGContextRef) c; }

CGRect cg (Rect r) { return CGRectMake (r.x, r.y, r.w, r.h); }

CFStringRef cfString (const String& s);

// JUCE's sans-serif on the Mac, at the point height asked (or the typeface named).
CTFontRef makeFont (Font f, float horizontalScale = 1.0f)
{
    CGAffineTransform m = CGAffineTransformMakeScale (horizontalScale, 1.0f);
    if (f.italic) m = CGAffineTransformConcat (CGAffineTransformMake (1, 0, 0.2f, 1, 0, 0), m);   // JUCE's italic: slanted
    if (f.face.isNotEmpty())
    {
        // A typeface asked by name, its bold one when bold (as JUCE's Font asks CoreText).
        CFStringRef family = cfString (f.face);
        CTFontRef plain = CTFontCreateWithName (family, f.height, &m);
        CFRelease (family);
        if (! f.bold || plain == nullptr) return plain;
        CTFontRef bold = CTFontCreateCopyWithSymbolicTraits (plain, f.height, &m, kCTFontBoldTrait, kCTFontBoldTrait);
        if (bold == nullptr) return plain;
        CFRelease (plain);
        return bold;
    }
    CFStringRef name = f.bold ? CFSTR ("LucidaGrande-Bold") : CFSTR ("LucidaGrande");
    return CTFontCreateWithName (name, f.height, &m);
}

CFStringRef cfString (const String& s)
{
    const auto& u = s.toStdString();
    return CFStringCreateWithBytes (nullptr, (const UInt8*) u.data(), (CFIndex) u.size(), kCFStringEncodingUTF8, false);
}

// One line of text in a font, its colour the context's own fill.
CTLineRef makeLine (CFStringRef text, CTFontRef font)
{
    const void* keys[] = { kCTFontAttributeName, kCTForegroundColorFromContextAttributeName };
    const void* values[] = { font, kCFBooleanTrue };
    CFDictionaryRef attrs = CFDictionaryCreate (nullptr, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef a = CFAttributedStringCreate (nullptr, text, attrs);
    CTLineRef line = CTLineCreateWithAttributedString (a);
    CFRelease (a);
    CFRelease (attrs);
    return line;
}

float lineWidth (CTLineRef line, bool withTrailingSpace)
{
    const double w = CTLineGetTypographicBounds (line, nullptr, nullptr, nullptr);
    return (float) (withTrailingSpace ? w : w - CTLineGetTrailingWhitespaceWidth (line));
}

String trimmed (const String& s)
{
    auto t = s.toStdString();
    const auto a = t.find_first_not_of (" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = t.find_last_not_of (" \t\r\n");
    return String (t.substr (a, b - a + 1));
}

void addPath (CGMutablePathRef out, const Path& p)
{
    for (auto& piece : p.pieces)
    {
        if (piece.points.empty()) continue;
        CGPathMoveToPoint (out, nullptr, piece.points[0].x, piece.points[0].y);
        for (size_t i = 1; i < piece.points.size(); ++i) CGPathAddLineToPoint (out, nullptr, piece.points[i].x, piece.points[i].y);
        if (piece.closed) CGPathCloseSubpath (out);
    }
}
} // namespace

struct MacCanvas::State
{
    Colour colour { 0xff000000u };
    Font font;
};

MacCanvas::MacCanvas (void* c) : context (c)
{
    states.push_back (std::make_unique<State>());
    CGContextSetTextMatrix (ctx (context), CGAffineTransformMakeScale (1, -1));   // y down
    CGContextSetShouldSmoothFonts (ctx (context), false);
    setColour (Colour (0xff000000u));
}

MacCanvas::~MacCanvas() = default;

MacCanvas::State& MacCanvas::now() { return *states.back(); }

void MacCanvas::setColour (Colour c)
{
    now().colour = c;
    const auto a = ((c.argb >> 24) & 0xff) / 255.0, r = ((c.argb >> 16) & 0xff) / 255.0,
               g = ((c.argb >> 8) & 0xff) / 255.0, b = (c.argb & 0xff) / 255.0;
    // In sRGB, as JUCE's CoreGraphicsContext sets them: the display's own space would shift every colour.
    static CGColorSpaceRef srgb = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
    const CGFloat parts[] = { r, g, b, a };
    CGContextSetFillColorSpace (ctx (context), srgb);
    CGContextSetStrokeColorSpace (ctx (context), srgb);
    CGContextSetFillColor (ctx (context), parts);
    CGContextSetStrokeColor (ctx (context), parts);
}

void MacCanvas::setFont (Font f) { now().font = f; }

void MacCanvas::fillAll() { CGContextFillRect (ctx (context), CGContextGetClipBoundingBox (ctx (context))); }

void MacCanvas::fillRect (Rect r) { CGContextFillRect (ctx (context), cg (r)); }

void MacCanvas::drawRect (Rect r, float t)
{
    // JUCE's: inside the box, the sides between the top and bottom.
    const CGRect sides[] = { CGRectMake (r.x, r.y, r.w, t), CGRectMake (r.x, r.bottom() - t, r.w, t),
                             CGRectMake (r.x, r.y + t, t, r.h - 2 * t), CGRectMake (r.right() - t, r.y + t, t, r.h - 2 * t) };
    CGContextFillRects (ctx (context), sides, 4);
}

void MacCanvas::fillRoundedRect (Rect r, float corner)
{
    corner = std::max (0.0f, std::min (corner, std::min (r.w, r.h) * 0.5f));
    CGPathRef p = CGPathCreateWithRoundedRect (cg (r), corner, corner, nullptr);
    CGContextAddPath (ctx (context), p);
    CGContextFillPath (ctx (context));
    CGPathRelease (p);
}

void MacCanvas::drawRoundedRect (Rect r, float corner, float t)
{
    corner = std::max (0.0f, std::min (corner, std::min (r.w, r.h) * 0.5f));
    CGPathRef p = CGPathCreateWithRoundedRect (cg (r), corner, corner, nullptr);
    CGContextSetLineWidth (ctx (context), t);
    CGContextSetLineJoin (ctx (context), kCGLineJoinMiter);
    CGContextAddPath (ctx (context), p);
    CGContextStrokePath (ctx (context));
    CGPathRelease (p);
}

void MacCanvas::fillEllipse (Rect r) { CGContextFillEllipseInRect (ctx (context), cg (r)); }

void MacCanvas::drawEllipse (Rect r, float t)
{
    CGContextSetLineWidth (ctx (context), t);
    CGContextStrokeEllipseInRect (ctx (context), cg (r));
}

void MacCanvas::drawLine (Point a, Point b, float t)
{
    CGContextSetLineWidth (ctx (context), t);
    CGContextSetLineCap (ctx (context), kCGLineCapButt);
    CGContextBeginPath (ctx (context));
    CGContextMoveToPoint (ctx (context), a.x, a.y);
    CGContextAddLineToPoint (ctx (context), b.x, b.y);
    CGContextStrokePath (ctx (context));
}

void MacCanvas::fillPath (const Path& p)
{
    CGMutablePathRef path = CGPathCreateMutable();
    addPath (path, p);
    CGContextAddPath (ctx (context), path);
    CGContextFillPath (ctx (context));   // non-zero, as JUCE's
    CGPathRelease (path);
}

void MacCanvas::strokePath (const Path& p, Stroke s)
{
    CGMutablePathRef path = CGPathCreateMutable();
    addPath (path, p);
    CGContextSetLineWidth (ctx (context), s.thickness);
    CGContextSetLineJoin (ctx (context), s.joint == Stroke::Joint::Curved ? kCGLineJoinRound
                                         : s.joint == Stroke::Joint::Beveled ? kCGLineJoinBevel : kCGLineJoinMiter);
    CGContextSetLineCap (ctx (context), s.end == Stroke::End::Rounded ? kCGLineCapRound
                                        : s.end == Stroke::End::Square ? kCGLineCapSquare : kCGLineCapButt);
    CGContextAddPath (ctx (context), path);
    CGContextStrokePath (ctx (context));
    CGPathRelease (path);
}

namespace
{
// Lines placed in a box as JUCE's ShapedText places them: the block of lines
// by the vertical flags, each line by the horizontal ones.
void drawLines (CGContextRef c, const std::vector<CTLineRef>& lines, CTFontRef font, Rect box, int justify)
{
    const float ascent = (float) CTFontGetAscent (font), descent = (float) CTFontGetDescent (font);
    const float lineHeight = ascent + descent;
    const float total = lineHeight * (float) lines.size();
    float y = box.y;
    if (justify & Justify::bottom) y = box.bottom() - total;
    else if (! (justify & Justify::top)) y = box.y + (box.h - total) * 0.5f;
    for (auto* line : lines)
    {
        const float w = lineWidth (line, false);
        float x = box.x;
        if (justify & Justify::right) x = box.right() - w;
        else if (justify & Justify::centredX) x = box.x + (box.w - w) * 0.5f;
        CGContextSetTextPosition (c, x, y + ascent);
        CTLineDraw (line, c);
        y += lineHeight;
    }
}

CTLineRef ellipsised (CTLineRef line, CTFontRef font, float width)
{
    CFStringRef dots = CFSTR ("…");
    CTLineRef token = makeLine (dots, font);
    CTLineRef cut = CTLineCreateTruncatedLine (line, width, kCTLineTruncationEnd, token);
    CFRelease (token);
    return cut;
}

// Words broken into lines no wider than `width` (Core Text's breaks).
std::vector<CTLineRef> wrapped (CFStringRef text, CTFontRef font, float width)
{
    const void* keys[] = { kCTFontAttributeName, kCTForegroundColorFromContextAttributeName };
    const void* values[] = { font, kCFBooleanTrue };
    CFDictionaryRef attrs = CFDictionaryCreate (nullptr, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef a = CFAttributedStringCreate (nullptr, text, attrs);
    CTTypesetterRef ts = CTTypesetterCreateWithAttributedString (a);
    std::vector<CTLineRef> out;
    const CFIndex length = CFStringGetLength (text);
    for (CFIndex start = 0; start < length;)
    {
        CFIndex n = CTTypesetterSuggestLineBreak (ts, start, std::max (1.0f, width));
        if (n <= 0) n = 1;
        out.push_back (CTTypesetterCreateLine (ts, CFRangeMake (start, n)));
        start += n;
    }
    CFRelease (ts);
    CFRelease (a);
    CFRelease (attrs);
    return out;
}

void release (std::vector<CTLineRef>& lines) { for (auto* l : lines) CFRelease (l); lines.clear(); }
} // namespace

void MacCanvas::drawText (const String& given, Rect r, int justify, bool ellipsis)
{
    if (given.isEmpty()) return;
    const auto t = asShaped (given);
    CTFontRef font = makeFont (now().font);
    CFStringRef s = cfString (t);
    CTLineRef line = makeLine (s, font);
    if (ellipsis && lineWidth (line, false) > r.w)
    {
        CTLineRef cut = ellipsised (line, font, r.w);
        if (cut != nullptr) { CFRelease (line); line = cut; }
    }
    if (! (justify & (Justify::top | Justify::bottom | Justify::centredY))) justify |= Justify::centredY;
    std::vector<CTLineRef> lines { line };
    CGContextSaveGState (ctx (context));
    CGContextClipToRect (ctx (context), cg (r));   // JUCE's drawText keeps to its box
    drawLines (ctx (context), lines, font, r, justify);
    CGContextRestoreGState (ctx (context));
    release (lines);
    CFRelease (s);
    CFRelease (font);
}

void MacCanvas::drawFittedText (const String& text, Rect r, int justify, int maxLines, float minScale)
{
    if (text.isEmpty() || r.w <= 0 || r.h <= 0) return;
    if (! (justify & (Justify::top | Justify::bottom))) justify = (justify & (Justify::left | Justify::right | Justify::centredX)) | Justify::centredY;
    if (minScale <= 0) minScale = 0.7f;   // JUCE's Font::getDefaultMinimumHorizontalScaleFactor
    const auto& raw = text.toStdString();
    auto f = now().font;
    std::vector<CTLineRef> lines;
    CTFontRef font = nullptr;
    auto done = [&]
    {
        drawLines (ctx (context), lines, font, r, justify);
        release (lines);
        CFRelease (font);
    };

    if (raw.find_first_of ("\r\n") != std::string::npos)
    {
        font = makeFont (f);
        CFStringRef s = cfString (text);
        lines = wrapped (s, font, r.w);
        CFRelease (s);
        done();
        return;
    }
    const auto words = trimmed (text);
    CFStringRef s = cfString (words);
    // One line, if it fits; else squeezed, no narrower than minScale.
    font = makeFont (f);
    CTLineRef one = makeLine (s, font);
    const float need = lineWidth (one, false);
    if (need <= r.w) { lines.push_back (one); CFRelease (s); done(); return; }
    CFRelease (one);
    if (need * minScale < r.w)
    {
        CFRelease (font);
        font = makeFont (f, r.w / (need + 0.01f));
        lines.push_back (makeLine (s, font));
        CFRelease (s);
        done();
        return;
    }
    const auto length = (int) CFStringGetLength (s);
    if (length <= 12 && words.toStdString().find_first_of (" -\t") == std::string::npos) maxLines = 1;
    maxLines = std::min (maxLines, length);
    if (maxLines <= 1)
    {
        CFRelease (font);
        font = makeFont (f, minScale);
        CTLineRef squeezed = makeLine (s, font);
        CTLineRef cut = ellipsised (squeezed, font, r.w);
        if (cut != nullptr) { CFRelease (squeezed); squeezed = cut; }
        lines.push_back (squeezed);
        CFRelease (s);
        done();
        return;
    }
    // More lines, the font smaller to fit them (no smaller than 8), until it all fits.
    float height = f.height;
    for (int n = 2; n <= maxLines; ++n)
    {
        const float lineHeight = r.h / (float) n;
        CFRelease (font);
        font = makeFont (f);
        const float unit = (float) (CTFontGetAscent (font) + CTFontGetDescent (font)) / f.height;
        if (lineHeight < height * unit) height = std::max (8.0f, lineHeight / unit);
        CFRelease (font);
        auto smaller = f;
        smaller.height = height;
        font = makeFont (smaller);
        release (lines);
        lines = wrapped (s, font, r.w / minScale);
        if ((int) lines.size() <= n)
        {
            // Squeezed to fit, each line as much as it needs.
            float widest = 0;
            for (auto* l : lines) widest = std::max (widest, lineWidth (l, false));
            if (widest > r.w)
            {
                CFRelease (font);
                font = makeFont (smaller, r.w / (widest + 0.01f));
                release (lines);
                lines = wrapped (s, font, r.w + 0.5f);
            }
            if ((int) lines.size() <= n) break;
        }
        if (n == maxLines)
        {
            // Too much: the last line cut with "...".
            while ((int) lines.size() > n) { CFRelease (lines.back()); lines.pop_back(); }
            CTLineRef cut = ellipsised (lines.back(), font, r.w);
            if (cut != nullptr) { CFRelease (lines.back()); lines.back() = cut; }
        }
    }
    CFRelease (s);
    done();
}

void MacCanvas::save()
{
    states.push_back (std::make_unique<State> (now()));
    CGContextSaveGState (ctx (context));
}

void MacCanvas::restore()
{
    if (states.size() <= 1) return;
    states.pop_back();
    CGContextRestoreGState (ctx (context));
}

void MacCanvas::clipTo (Rect r)
{
    // Whole pixels, as JUCE's reduceClipRegion of a whole rectangle.
    const float x = std::round (r.x), y = std::round (r.y);
    CGContextClipToRect (ctx (context), CGRectMake (x, y, std::round (r.right()) - x, std::round (r.bottom()) - y));
}

float MacCanvas::textWidth (const String& given, Font f)
{
    const auto t = asShaped (given);
    CTFontRef font = makeFont (f);
    CFStringRef s = cfString (t);
    CTLineRef line = makeLine (s, font);
    const float w = lineWidth (line, true);
    CFRelease (line);
    CFRelease (s);
    CFRelease (font);
    return std::ceil (w);   // JUCE's getStringWidthInt rounds up
}

void MacCanvas::drawPicture (const PictureRef& p, Rect to, float opacity)
{
    if (p == nullptr || p->empty()) return;
    CGColorSpaceRef space = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
    CGDataProviderRef data = CGDataProviderCreateWithData (nullptr, p->pixels.data(), p->pixels.size() * 4, nullptr);
    CGImageRef image = CGImageCreate ((size_t) p->width, (size_t) p->height, 8, 32, (size_t) p->width * 4, space,
                                      kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little, data, nullptr, true,
                                      kCGRenderingIntentDefault);
    CGContextSaveGState (ctx (context));
    CGContextSetAlpha (ctx (context), opacity);
    CGContextSetInterpolationQuality (ctx (context), kCGInterpolationHigh);
    // The picture's rows from the top, in a place whose y goes down.
    CGContextTranslateCTM (ctx (context), to.x, to.y + to.h);
    CGContextScaleCTM (ctx (context), 1, -1);
    CGContextDrawImage (ctx (context), CGRectMake (0, 0, to.w, to.h), image);
    CGContextRestoreGState (ctx (context));
    CGImageRelease (image);
    CGDataProviderRelease (data);
    CGColorSpaceRelease (space);
}

// ---- measuring ----

namespace
{
struct CoreTextMeasurer : Measurer
{
    LineLayout layOut (const String& given, Font f) override
    {
        const auto text = asShaped (given);
        LineLayout out;
        CTFontRef font = makeFont (f);
        out.ascent = (float) CTFontGetAscent (font);
        out.descent = (float) CTFontGetDescent (font);
        CFStringRef s = cfString (text);
        CTLineRef line = makeLine (s, font);
        out.width = lineWidth (line, true);
        // Each character's left edge: its first UTF-16 unit's place on the line.
        const auto& u = text.toStdString();
        CFIndex utf16 = 0;
        for (size_t i = 0; i < u.size();)
        {
            const auto c = (unsigned char) u[i];
            const int bytes = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
            out.carets.push_back ((float) CTLineGetOffsetForStringIndex (line, utf16, nullptr));
            utf16 += bytes == 4 ? 2 : 1;
            i += (size_t) bytes;
        }
        out.carets.push_back (out.width);
        CFRelease (line);
        CFRelease (s);
        CFRelease (font);
        return out;
    }
};
} // namespace

Measurer& macMeasurer()
{
    static CoreTextMeasurer m;
    return m;
}

Measurer& systemMeasurer() { return macMeasurer(); }

std::vector<uint32_t> macPicture (int width, int height, float scale, const std::function<void (Canvas&)>& paint)
{
    const int pw = (int) std::lround (width * scale), ph = (int) std::lround (height * scale);
    std::vector<uint32_t> pixels ((size_t) pw * (size_t) ph, 0);
    CGColorSpaceRef space = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate (pixels.data(), (size_t) pw, (size_t) ph, 8, (size_t) pw * 4, space,
                                            kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease (space);
    if (c == nullptr) return pixels;
    CGContextTranslateCTM (c, 0, ph);
    CGContextScaleCTM (c, scale, -scale);   // points, y down
    {
        MacCanvas canvas (c);
        paint (canvas);
    }
    CGContextRelease (c);
    return pixels;
}

} // namespace kf::draw
