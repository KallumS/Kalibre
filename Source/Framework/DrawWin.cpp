/*
    kf::draw on Windows' own drawing - see DrawWin.h. JUCE's rules kept, as
    the Mac's own drawing keeps them (DrawMac.mm): drawRect's border inside the
    box; a rounded rectangle's, an ellipse's and a line's outline centred on
    it; paths filled non-zero; drawText one line, "..." when asked;
    drawFittedText by GlyphArrangement::addFittedText's steps (one line if it
    fits, else squeezed to no narrower than minScale, else over more lines in
    a smaller font, else squeezed and cut with "..."). Words in Verdana,
    smoothed in grey.
*/

#include "DrawWin.h"

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <dwrite_2.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cwctype>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#pragma comment (lib, "d2d1.lib")
#pragma comment (lib, "dwrite.lib")
#pragma comment (lib, "windowscodecs.lib")
#pragma comment (lib, "ole32.lib")

using Microsoft::WRL::ComPtr;

namespace kf::draw
{
void* direct2D()
{
    static ID2D1Factory* f = []
    {
        ID2D1Factory* made = nullptr;
        D2D1CreateFactory (D2D1_FACTORY_TYPE_SINGLE_THREADED, &made);
        return made;
    }();
    return f;
}

void* directWrite()
{
    static IDWriteFactory* f = []
    {
        IDWriteFactory* made = nullptr;
        DWriteCreateFactory (DWRITE_FACTORY_TYPE_SHARED, __uuidof (IDWriteFactory), reinterpret_cast<IUnknown**> (&made));
        return made;
    }();
    return f;
}

namespace
{
ID2D1Factory* d2d() { return (ID2D1Factory*) direct2D(); }
IDWriteFactory* dw() { return (IDWriteFactory*) directWrite(); }

std::wstring wide (const std::string& u)
{
    if (u.empty()) return {};
    const int n = MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), n);
    return w;
}

// JUCE's sans-serif on Windows.
constexpr const wchar_t* sansSerif = L"Verdana";

// The same font from its own file, without Windows' bold or slant made up for it.
ComPtr<IDWriteFont> withoutSimulations (IDWriteFont* font)
{
    ComPtr<IDWriteFontFace> face;
    if (FAILED (font->CreateFontFace (&face)) || face == nullptr) return {};
    UINT32 n = 0;
    face->GetFiles (&n, nullptr);
    std::vector<IDWriteFontFile*> files (n, nullptr);
    if (n == 0 || FAILED (face->GetFiles (&n, files.data()))) return {};
    ComPtr<IDWriteFontFace> plain;
    dw()->CreateFontFace (face->GetType(), n, files.data(), face->GetIndex(), DWRITE_FONT_SIMULATIONS_NONE, &plain);
    for (auto* file : files) if (file != nullptr) file->Release();
    ComPtr<IDWriteFontCollection> fonts;
    ComPtr<IDWriteFont> out;
    if (plain != nullptr && SUCCEEDED (dw()->GetSystemFontCollection (&fonts, FALSE)))
        fonts->GetFontFromFontFace (plain.Get(), &out);
    if (out == nullptr || out->GetSimulations() != DWRITE_FONT_SIMULATIONS_NONE) return {};
    return out;
}

std::wstring familyNameOf (IDWriteFont* font)
{
    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteLocalizedStrings> names;
    if (FAILED (font->GetFontFamily (&family)) || FAILED (family->GetFamilyNames (&names)) || names == nullptr) return {};
    UINT32 index = 0, length = 0;
    BOOL exists = FALSE;
    names->FindLocaleName (L"en-us", &index, &exists);
    if (! exists) index = 0;
    names->GetStringLength (index, &length);
    std::wstring name ((size_t) length + 1, L'\0');
    names->GetString (index, name.data(), length + 1);
    name.resize (length);
    return name;
}

// Windows' own fallback (a character the typeface lacks, as the note sign in Verdana,
// from Segoe UI Symbol), the font it falls back to drawn from its own file, as JUCE draws one through
// HarfBuzz: in bold, a fallback with no bold of its own isn't thickened and widened by
// Windows (JUCE's createSystemFallback; Build 902 measured bold lines 0.02 of the height
// wider than JUCE's). The typeface asked for keeps Windows' bold and slant where it has none.
class PlainFallback final : public IDWriteFontFallback
{
public:
    explicit PlainFallback (ComPtr<IDWriteFontFallback> s) : system (std::move (s)) {}

    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        if (id == __uuidof (IUnknown) || id == __uuidof (IDWriteFontFallback)) { *out = this; AddRef(); return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }   // kept for the program's life

    HRESULT STDMETHODCALLTYPE MapCharacters (IDWriteTextAnalysisSource* source, UINT32 position, UINT32 length,
                                             IDWriteFontCollection* base, const wchar_t* family, DWRITE_FONT_WEIGHT weight,
                                             DWRITE_FONT_STYLE style, DWRITE_FONT_STRETCH stretch,
                                             UINT32* mappedLength, IDWriteFont** mappedFont, FLOAT* scale) override
    {
        const auto r = system->MapCharacters (source, position, length, base, family, weight, style, stretch, mappedLength, mappedFont, scale);
        if (FAILED (r) || mappedFont == nullptr || *mappedFont == nullptr || (*mappedFont)->GetSimulations() == DWRITE_FONT_SIMULATIONS_NONE)
            return r;
        if (family != nullptr && sameName (familyNameOf (*mappedFont), family)) return r;
        if (auto plain = withoutSimulations (*mappedFont))
        {
            (*mappedFont)->Release();
            *mappedFont = plain.Detach();
        }
        return r;
    }

private:
    static bool sameName (const std::wstring& a, const wchar_t* b)
    {
        const std::wstring other (b);
        return a.size() == other.size() && std::equal (a.begin(), a.end(), other.begin(), [] (wchar_t x, wchar_t y) { return std::towlower (x) == std::towlower (y); });
    }
    ComPtr<IDWriteFontFallback> system;
    std::atomic<ULONG> refs { 1 };
};

IDWriteFontFallback* plainFallback()
{
    static PlainFallback* f = [] () -> PlainFallback*
    {
        ComPtr<IDWriteFactory2> factory;
        ComPtr<IDWriteFontFallback> system;
        if (FAILED (dw()->QueryInterface (__uuidof (IDWriteFactory2), reinterpret_cast<void**> (factory.GetAddressOf()))) || FAILED (factory->GetSystemFontFallback (&system)) || system == nullptr)
            return nullptr;
        return new PlainFallback (system);
    }();
    return f;
}

// Words drawn as JUCE drew them, its glyphs' outlines filled: not snapped to the pixel grid
// (DirectWrite's default does at small sizes, and its contrast darkens them: a Lua tool's
// words 16% more ink and up to 0.8 pixels across from JUCE's, Build 903), no gamma, grey.
// As Linux's plainWords. Null where Windows is older than 8.1 (its defaults then).
IDWriteRenderingParams* plainRendering()
{
    static IDWriteRenderingParams* params = [] () -> IDWriteRenderingParams*
    {
        ComPtr<IDWriteFactory2> factory;
        if (FAILED (dw()->QueryInterface (__uuidof (IDWriteFactory2), reinterpret_cast<void**> (factory.GetAddressOf()))))
            return nullptr;
        IDWriteRenderingParams2* made = nullptr;
        if (FAILED (factory->CreateCustomRenderingParams (1.0f, 0.0f, 0.0f, 0.0f, DWRITE_PIXEL_GEOMETRY_FLAT, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,
                                                          DWRITE_GRID_FIT_MODE_DISABLED, &made)))
            return nullptr;
        return made;
    }();
    return params;
}

// The tallest above and below the line of the fonts a line is drawn in (a fallback's
// among them), as JUCE's line metrics take them.
class FontsUsed final : public IDWriteTextRenderer
{
public:
    float ascent = 0, descent = 0;

    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        if (id == __uuidof (IUnknown) || id == __uuidof (IDWritePixelSnapping) || id == __uuidof (IDWriteTextRenderer)) { *out = this; return S_OK; }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }    // on the stack
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled (void*, BOOL* no) override { *no = TRUE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform (void*, DWRITE_MATRIX* m) override { *m = { 1, 0, 0, 1, 0, 0 }; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip (void*, FLOAT* p) override { *p = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun (void*, FLOAT, FLOAT, DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* run,
                                            const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override
    {
        if (run != nullptr && run->fontFace != nullptr)
        {
            DWRITE_FONT_METRICS m {};
            run->fontFace->GetMetrics (&m);
            const float unit = run->fontEmSize / (float) std::max<UINT16> (1, m.designUnitsPerEm);
            ascent = std::max (ascent, (float) m.ascent * unit);
            descent = std::max (descent, (float) m.descent * unit);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline (void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough (void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject (void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) override { return S_OK; }
};

ComPtr<IDWriteTextFormat> formatOf (Font f)
{
    static std::map<std::tuple<float, bool, bool, std::string>, ComPtr<IDWriteTextFormat>> made;
    const auto key = std::make_tuple (f.height, f.bold, f.italic, f.face.toStdString());
    if (auto it = made.find (key); it != made.end()) return it->second;
    ComPtr<IDWriteTextFormat> format;
    const auto family = f.face.isEmpty() ? std::wstring (sansSerif) : wide (f.face.toStdString());
    dw()->CreateTextFormat (family.c_str(), nullptr, f.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                            f.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                            f.height, L"en-us", &format);
    if (format != nullptr)
    {
        format->SetWordWrapping (DWRITE_WORD_WRAPPING_NO_WRAP);
        format->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        format->SetTextAlignment (DWRITE_TEXT_ALIGNMENT_LEADING);
        ComPtr<IDWriteTextFormat1> withFallback;
        if (auto* fallback = plainFallback(); fallback != nullptr && SUCCEEDED (format.As (&withFallback)))
            withFallback->SetFontFallback (fallback);
    }
    made[key] = format;
    return format;
}

struct Metrics { float ascent = 0, descent = 0; };

Metrics metricsOf (Font f)
{
    static std::map<std::tuple<float, bool, bool, std::string>, Metrics> known;
    const auto key = std::make_tuple (f.height, f.bold, f.italic, f.face.toStdString());
    if (auto it = known.find (key); it != known.end()) return it->second;
    Metrics out { f.height * 0.8f, f.height * 0.2f };
    ComPtr<IDWriteFontCollection> fonts;
    if (SUCCEEDED (dw()->GetSystemFontCollection (&fonts, FALSE)))
    {
        UINT32 index = 0;
        BOOL exists = FALSE;
        const auto familyName = f.face.isEmpty() ? std::wstring (sansSerif) : wide (f.face.toStdString());
        fonts->FindFamilyName (familyName.c_str(), &index, &exists);
        ComPtr<IDWriteFontFamily> family;
        ComPtr<IDWriteFont> font;
        if (exists && SUCCEEDED (fonts->GetFontFamily (index, &family))
            && SUCCEEDED (family->GetFirstMatchingFont (f.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                                       f.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL, &font)))
        {
            DWRITE_FONT_METRICS m {};
            font->GetMetrics (&m);
            const float unit = f.height / (float) std::max<UINT16> (1, m.designUnitsPerEm);
            out = { m.ascent * unit, m.descent * unit };
        }
    }
    known[key] = out;
    return out;
}

// One line of words laid out by DirectWrite.
struct TextLine
{
    std::wstring text;
    ComPtr<IDWriteTextLayout> layout;
    float baseline = 0;   // from the layout's top

    TextLine (std::wstring t, Font f, float maxWidth = 100000.0f, bool ellipsis = false) : text (std::move (t))
    {
        auto format = formatOf (f);
        if (format == nullptr) return;
        dw()->CreateTextLayout (text.data(), (UINT32) text.size(), format.Get(), std::max (1.0f, maxWidth), 100000.0f, &layout);
        if (layout == nullptr) return;
        if (ellipsis)
        {
            ComPtr<IDWriteInlineObject> sign;
            dw()->CreateEllipsisTrimmingSign (format.Get(), &sign);
            DWRITE_TRIMMING trim { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
            layout->SetTrimming (&trim, sign.Get());
        }
        DWRITE_LINE_METRICS lm[1] {};
        UINT32 count = 0;
        layout->GetLineMetrics (lm, 1, &count);
        baseline = lm[0].baseline;
    }
    // Its width, trailing spaces left out (as the Mac's lineWidth (line, false)), or with them.
    float width (bool withTrailingSpace = false) const
    {
        if (layout == nullptr) return 0;
        DWRITE_TEXT_METRICS m {};
        layout->GetMetrics (&m);
        return withTrailingSpace ? m.widthIncludingTrailingWhitespace : m.width;
    }
};

// Words broken into lines no wider than `width`, as DirectWrite breaks them.
std::vector<std::wstring> wrap (const std::wstring& text, Font f, float width)
{
    std::vector<std::wstring> out;
    auto format = formatOf (f);
    ComPtr<IDWriteTextLayout> l;
    if (format == nullptr || FAILED (dw()->CreateTextLayout (text.data(), (UINT32) text.size(), format.Get(), std::max (1.0f, width), 100000.0f, &l))) return out;
    l->SetWordWrapping (DWRITE_WORD_WRAPPING_WRAP);
    UINT32 count = 0;
    l->GetLineMetrics (nullptr, 0, &count);
    std::vector<DWRITE_LINE_METRICS> lines (count);
    l->GetLineMetrics (lines.data(), count, &count);
    size_t at = 0;
    for (auto& m : lines)
    {
        auto piece = text.substr (at, m.length);
        at += m.length;
        while (! piece.empty() && (piece.back() == L'\n' || piece.back() == L'\r')) piece.pop_back();
        out.push_back (piece);
    }
    return out;
}

std::string trimmed (const std::string& t)
{
    const auto a = t.find_first_not_of (" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = t.find_last_not_of (" \t\r\n");
    return t.substr (a, b - a + 1);
}

D2D1_RECT_F rf (Rect r) { return D2D1::RectF (r.x, r.y, r.right(), r.bottom()); }

ComPtr<ID2D1PathGeometry> geometryOf (const Path& p, bool filled)
{
    ComPtr<ID2D1PathGeometry> g;
    if (FAILED (d2d()->CreatePathGeometry (&g))) return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED (g->Open (&sink))) return nullptr;
    sink->SetFillMode (D2D1_FILL_MODE_WINDING);   // non-zero, as JUCE's
    for (auto& piece : p.pieces)
    {
        if (piece.points.empty()) continue;
        sink->BeginFigure (D2D1::Point2F (piece.points[0].x, piece.points[0].y), filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
        for (size_t i = 1; i < piece.points.size(); ++i) sink->AddLine (D2D1::Point2F (piece.points[i].x, piece.points[i].y));
        // A filled shape is closed whatever it says, as JUCE fills it.
        sink->EndFigure (piece.closed || filled ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    }
    sink->Close();
    return g;
}
} // namespace

struct D2DCanvas::Native
{
    ID2D1RenderTarget* rt = nullptr;
    ComPtr<ID2D1SolidColorBrush> brush;
    struct State
    {
        Colour colour { 0xff000000u };
        Font font;
        D2D1_MATRIX_3X2_F transform {};
        int clips = 0;   // clips pushed, to pop on restore
    };
    std::vector<State> states;
    State& now() { return states.back(); }

    // One line drawn with its left at x and its baseline at y, squeezed by `scale` across.
    void drawLine (const TextLine& l, float x, float baselineY, float scale)
    {
        if (l.layout == nullptr) return;
        D2D1_MATRIX_3X2_F was;
        rt->GetTransform (&was);
        rt->SetTransform (D2D1::Matrix3x2F::Scale (scale, 1.0f) * D2D1::Matrix3x2F::Translation (x, baselineY) * *D2D1::Matrix3x2F::ReinterpretBaseType (&was));
        rt->DrawTextLayout (D2D1::Point2F (0, -l.baseline), l.layout.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
        rt->SetTransform (was);
    }

    // Lines placed in a box as JUCE's ShapedText places them: the block of
    // lines by the vertical flags, each line by the horizontal ones.
    void drawLines (const std::vector<std::pair<const TextLine*, float>>& lines, Metrics m, Rect box, int justify)
    {
        const float lineHeight = m.ascent + m.descent;
        const float total = lineHeight * (float) lines.size();
        float y = box.y;
        if (justify & Justify::bottom) y = box.bottom() - total;
        else if (! (justify & Justify::top)) y = box.y + (box.h - total) * 0.5f;
        for (auto& [line, scale] : lines)
        {
            const float w = line->width() * scale;
            float x = box.x;
            if (justify & Justify::right) x = box.right() - w;
            else if (justify & Justify::centredX) x = box.x + (box.w - w) * 0.5f;
            drawLine (*line, x, y + m.ascent, scale);
            y += lineHeight;
        }
    }
};

D2DCanvas::D2DCanvas (void* renderTarget) : native (std::make_unique<Native>())
{
    native->rt = (ID2D1RenderTarget*) renderTarget;
    native->rt->CreateSolidColorBrush (D2D1::ColorF (0, 0, 0, 1), &native->brush);
    native->rt->SetTextAntialiasMode (D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    if (auto* plain = plainRendering()) native->rt->SetTextRenderingParams (plain);
    native->rt->SetAntialiasMode (D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    native->states.push_back ({});
    native->rt->GetTransform (&native->now().transform);
}

D2DCanvas::~D2DCanvas()
{
    while (native->states.size() > 1) restore();
    for (int i = 0; i < native->now().clips; ++i) native->rt->PopAxisAlignedClip();
}

void D2DCanvas::setColour (Colour c)
{
    native->now().colour = c;
    if (native->brush != nullptr) native->brush->SetColor (D2D1::ColorF (c.red() / 255.0f, c.green() / 255.0f, c.blue() / 255.0f, c.alpha() / 255.0f));
}

void D2DCanvas::setFont (Font f) { native->now().font = f; }

void D2DCanvas::fillAll()
{
    // The whole of what's showing: the target's size, back through the transform.
    const auto size = native->rt->GetSize();
    D2D1_MATRIX_3X2_F t;
    native->rt->GetTransform (&t);
    D2D1::Matrix3x2F inverse = *D2D1::Matrix3x2F::ReinterpretBaseType (&t);
    if (inverse.Invert())
    {
        const auto a = inverse.TransformPoint (D2D1::Point2F (0, 0)), b = inverse.TransformPoint (D2D1::Point2F (size.width, size.height));
        native->rt->FillRectangle (D2D1::RectF (std::min (a.x, b.x), std::min (a.y, b.y), std::max (a.x, b.x), std::max (a.y, b.y)), native->brush.Get());
    }
}

void D2DCanvas::fillRect (Rect r) { native->rt->FillRectangle (rf (r), native->brush.Get()); }

void D2DCanvas::drawRect (Rect r, float t)
{
    // JUCE's: inside the box, the sides between the top and bottom.
    fillRect ({ r.x, r.y, r.w, t });
    fillRect ({ r.x, r.bottom() - t, r.w, t });
    fillRect ({ r.x, r.y + t, t, r.h - 2 * t });
    fillRect ({ r.right() - t, r.y + t, t, r.h - 2 * t });
}

void D2DCanvas::fillRoundedRect (Rect r, float c)
{
    c = std::max (0.0f, std::min (c, std::min (r.w, r.h) * 0.5f));
    native->rt->FillRoundedRectangle (D2D1::RoundedRect (rf (r), c, c), native->brush.Get());
}

void D2DCanvas::drawRoundedRect (Rect r, float c, float t)
{
    c = std::max (0.0f, std::min (c, std::min (r.w, r.h) * 0.5f));
    native->rt->DrawRoundedRectangle (D2D1::RoundedRect (rf (r), c, c), native->brush.Get(), t);
}

void D2DCanvas::fillEllipse (Rect r)
{
    native->rt->FillEllipse (D2D1::Ellipse (D2D1::Point2F (r.x + r.w / 2, r.y + r.h / 2), r.w / 2, r.h / 2), native->brush.Get());
}

void D2DCanvas::drawEllipse (Rect r, float t)
{
    native->rt->DrawEllipse (D2D1::Ellipse (D2D1::Point2F (r.x + r.w / 2, r.y + r.h / 2), r.w / 2, r.h / 2), native->brush.Get(), t);
}

void D2DCanvas::drawLine (Point a, Point b, float t)
{
    native->rt->DrawLine (D2D1::Point2F (a.x, a.y), D2D1::Point2F (b.x, b.y), native->brush.Get(), t);   // flat ends, as JUCE's
}

void D2DCanvas::fillPath (const Path& p)
{
    if (auto g = geometryOf (p, true)) native->rt->FillGeometry (g.Get(), native->brush.Get());
}

void D2DCanvas::strokePath (const Path& p, Stroke s)
{
    auto g = geometryOf (p, false);
    if (g == nullptr) return;
    const auto cap = s.end == Stroke::End::Rounded ? D2D1_CAP_STYLE_ROUND : s.end == Stroke::End::Square ? D2D1_CAP_STYLE_SQUARE : D2D1_CAP_STYLE_FLAT;
    const auto join = s.joint == Stroke::Joint::Curved ? D2D1_LINE_JOIN_ROUND : s.joint == Stroke::Joint::Beveled ? D2D1_LINE_JOIN_BEVEL : D2D1_LINE_JOIN_MITER_OR_BEVEL;
    ComPtr<ID2D1StrokeStyle> style;
    d2d()->CreateStrokeStyle (D2D1::StrokeStyleProperties (cap, cap, cap, join, 10.0f), nullptr, 0, &style);
    native->rt->DrawGeometry (g.Get(), native->brush.Get(), s.thickness, style.Get());
}

void D2DCanvas::drawText (const String& given, Rect r, int justify, bool ellipsis)
{
    if (given.isEmpty()) return;
    const auto t = asShaped (given);
    const auto f = native->now().font;
    const auto words = wide (t.toStdString());
    TextLine whole (words, f);
    const bool cut = ellipsis && whole.width() > r.w;
    TextLine line (words, f, cut ? r.w : 100000.0f, cut);
    if (! (justify & (Justify::top | Justify::bottom | Justify::centredY))) justify |= Justify::centredY;
    native->rt->PushAxisAlignedClip (rf (r), D2D1_ANTIALIAS_MODE_ALIASED);   // JUCE's drawText keeps to its box
    native->drawLines ({ { &line, 1.0f } }, metricsOf (f), r, justify);
    native->rt->PopAxisAlignedClip();
}

void D2DCanvas::drawFittedText (const String& text, Rect r, int justify, int maxLines, float minScale)
{
    if (text.isEmpty() || r.w <= 0 || r.h <= 0) return;
    if (! (justify & (Justify::top | Justify::bottom))) justify = (justify & (Justify::left | Justify::right | Justify::centredX)) | Justify::centredY;
    if (minScale <= 0) minScale = 0.7f;   // JUCE's Font::getDefaultMinimumHorizontalScaleFactor
    const auto raw = text.toStdString();
    auto f = native->now().font;
    auto drawAll = [&] (const std::vector<std::wstring>& pieces, Font used, float scale)
    {
        std::vector<TextLine> lines;
        lines.reserve (pieces.size());
        for (auto& p : pieces) lines.emplace_back (p, used);
        std::vector<std::pair<const TextLine*, float>> drawn;
        for (auto& l : lines) drawn.push_back ({ &l, scale });
        native->drawLines (drawn, metricsOf (used), r, justify);
    };

    if (raw.find_first_of ("\r\n") != std::string::npos)
    {
        drawAll (wrap (wide (raw), f, r.w), f, 1.0f);
        return;
    }
    const auto words = wide (trimmed (raw));
    // One line, if it fits; else squeezed, no narrower than minScale.
    const float need = TextLine (words, f).width();
    if (need <= r.w) { drawAll ({ words }, f, 1.0f); return; }
    if (need * minScale < r.w) { drawAll ({ words }, f, r.w / (need + 0.01f)); return; }
    const int length = (int) words.size();
    if (length <= 12 && words.find_first_of (L" -\t") == std::wstring::npos) maxLines = 1;
    maxLines = std::min (maxLines, length);
    if (maxLines <= 1)
    {
        TextLine cut (words, f, r.w / minScale, true);
        native->drawLines ({ { &cut, minScale } }, metricsOf (f), r, justify);
        return;
    }
    // More lines, the font smaller to fit them (no smaller than 8), until it all fits.
    float height = f.height;
    for (int n = 2; n <= maxLines; ++n)
    {
        const float lineHeight = r.h / (float) n;
        const auto m = metricsOf (f);
        const float unit = (m.ascent + m.descent) / f.height;
        if (lineHeight < height * unit) height = std::max (8.0f, lineHeight / unit);
        auto smaller = f;
        smaller.height = height;
        const auto pieces = wrap (words, smaller, r.w / minScale);
        if ((int) pieces.size() <= n)
        {
            float widest = 0;
            for (auto& p : pieces) widest = std::max (widest, TextLine (p, smaller).width());
            if (widest <= r.w) { drawAll (pieces, smaller, 1.0f); return; }
            const float scale = r.w / (widest + 0.01f);
            const auto fitted = wrap (words, smaller, (r.w + 0.5f) / scale);
            if ((int) fitted.size() <= n) { drawAll (fitted, smaller, scale); return; }
        }
        if (n == maxLines)
        {
            // Too much: the last line cut with "...".
            std::vector<TextLine> lines;
            size_t used = 0;
            for (int i = 0; i < n - 1 && i < (int) pieces.size(); ++i)
            {
                lines.emplace_back (pieces[(size_t) i], smaller);
                used += pieces[(size_t) i].size();
            }
            auto rest = used < words.size() ? words.substr (used) : std::wstring();
            while (! rest.empty() && rest.front() == L' ') rest.erase (0, 1);
            lines.emplace_back (rest, smaller, r.w, true);
            std::vector<std::pair<const TextLine*, float>> drawn;
            for (auto& l : lines) drawn.push_back ({ &l, 1.0f });
            native->drawLines (drawn, metricsOf (smaller), r, justify);
            return;
        }
    }
}

void D2DCanvas::save()
{
    auto s = native->now();
    native->rt->GetTransform (&s.transform);
    s.clips = 0;
    native->states.push_back (s);
}

void D2DCanvas::restore()
{
    if (native->states.size() <= 1) return;
    for (int i = 0; i < native->now().clips; ++i) native->rt->PopAxisAlignedClip();
    native->states.pop_back();
    native->rt->SetTransform (native->now().transform);
    setColour (native->now().colour);
}

void D2DCanvas::clipTo (Rect r)
{
    // Whole pixels, as JUCE's reduceClipRegion of a whole rectangle.
    const float x = std::round (r.x), y = std::round (r.y);
    native->rt->PushAxisAlignedClip (D2D1::RectF (x, y, std::round (r.right()), std::round (r.bottom())), D2D1_ANTIALIAS_MODE_ALIASED);
    ++native->now().clips;
}

float D2DCanvas::textWidth (const String& given, Font f)
{
    const auto t = asShaped (given);
    return std::ceil (TextLine (wide (t.toStdString()), f).width (true));   // JUCE's getStringWidthInt rounds up
}

void D2DCanvas::drawPicture (const PictureRef& p, Rect to, float opacity)
{
    if (p == nullptr || p->empty()) return;
    // The picture's premultiplied 0xAARRGGBB words are Direct2D's BGRA bytes.
    ComPtr<ID2D1Bitmap> bitmap;
    const auto props = D2D1::BitmapProperties (D2D1::PixelFormat (DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED (native->rt->CreateBitmap (D2D1::SizeU ((UINT32) p->width, (UINT32) p->height), p->pixels.data(), (UINT32) p->width * 4, props, &bitmap))) return;
    native->rt->DrawBitmap (bitmap.Get(), rf (to), opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}

// ---- measuring ----

namespace
{
struct DirectWriteMeasurer : Measurer
{
    LineLayout layOut (const String& given, Font f) override
    {
        const auto text = asShaped (given);
        LineLayout out;
        const auto m = metricsOf (f);
        out.ascent = m.ascent;
        out.descent = m.descent;
        const auto& u = text.toStdString();
        TextLine l (wide (u), f);
        out.width = l.width (true);
        if (l.layout != nullptr)
        {
            FontsUsed used;
            l.layout->Draw (nullptr, &used, 0, 0);
            out.ascent = std::max (out.ascent, used.ascent);
            out.descent = std::max (out.descent, used.descent);
        }
        // Each character's left edge: where the caret stands before it.
        UINT32 at = 0;   // in UTF-16
        for (size_t i = 0; i < u.size();)
        {
            const auto c = (unsigned char) u[i];
            const int bytes = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
            float x = 0, y = 0;
            DWRITE_HIT_TEST_METRICS hit {};
            if (l.layout != nullptr) l.layout->HitTestTextPosition (at, FALSE, &x, &y, &hit);
            out.carets.push_back (x);
            at += bytes == 4 ? 2u : 1u;
            i += (size_t) bytes;
        }
        out.carets.push_back (out.width);
        return out;
    }
};

IWICImagingFactory* wic()
{
    static IWICImagingFactory* f = []
    {
        CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED);   // the message thread's, as JUCE's; already so is fine
        IWICImagingFactory* made = nullptr;
        CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS (&made));
        return made;
    }();
    return f;
}
} // namespace

Measurer& windowsMeasurer()
{
    static DirectWriteMeasurer m;
    return m;
}

Measurer& systemMeasurer() { return windowsMeasurer(); }

std::vector<uint32_t> windowsPicture (int width, int height, float scale, const std::function<void (Canvas&)>& paint)
{
    const int pw = (int) std::lround (width * scale), ph = (int) std::lround (height * scale);
    std::vector<uint32_t> pixels ((size_t) pw * (size_t) ph, 0);
    if (wic() == nullptr || d2d() == nullptr || pw <= 0 || ph <= 0) return pixels;
    ComPtr<IWICBitmap> bitmap;
    if (FAILED (wic()->CreateBitmap ((UINT) pw, (UINT) ph, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand, &bitmap))) return pixels;
    ComPtr<ID2D1RenderTarget> rt;
    const auto props = D2D1::RenderTargetProperties (D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                                     D2D1::PixelFormat (DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);
    if (FAILED (d2d()->CreateWicBitmapRenderTarget (bitmap.Get(), props, &rt))) return pixels;
    rt->BeginDraw();
    rt->Clear (D2D1::ColorF (0, 0, 0, 0));
    rt->SetTransform (D2D1::Matrix3x2F::Scale (scale, scale));   // points, y down
    {
        D2DCanvas canvas (rt.Get());
        paint (canvas);
    }
    rt->EndDraw();
    bitmap->CopyPixels (nullptr, (UINT) pw * 4, (UINT) (pixels.size() * 4), (BYTE*) pixels.data());
    return pixels;
}

} // namespace kf::draw
