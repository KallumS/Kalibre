/*
    kf::draw on Linux's own drawing - see DrawLinux.h. JUCE's rules kept, as
    the Mac's own drawing keeps them (DrawMac.mm): drawRect's border inside the
    box; a rounded rectangle's, an ellipse's and a line's outline centred on
    it; paths filled non-zero; drawText one line, "..." when asked;
    drawFittedText as GlyphArrangement::addFittedText chooses (kf::draw::fitText:
    one line if it fits, else squeezed to no narrower than minScale, else over
    more lines at the box's width in a smaller font, else squeezed as little as
    fits and cut with "..."). Words unhinted and
    smoothed in grey, as JUCE's FreeType outlines were.
*/

#include "DrawLinux.h"

#include <memory>

#include <cairo.h>
#include <pango/pangocairo.h>
#if KF_HAS_HARFBUZZ && PANGO_VERSION_CHECK (1, 48, 0)
 #include <fontconfig/fontconfig.h>
 #include <hb-ot.h>
 #include <hb.h>
 #include <pango/pangofc-font.h>
 #define KF_EXACT_WIDTHS 1
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace kf::draw
{
namespace
{
cairo_t* ctx (void* c) { return (cairo_t*) c; }

// JUCE's sans-serif on Linux: the first of these the machine has
// (LinuxFontFileIterator's choice), found by name, not by fontconfig's likeness.
const std::string& sansSerif()
{
    static const std::string chosen = []
    {
        PangoFontFamily** families = nullptr;
        int count = 0;
        pango_font_map_list_families (pango_cairo_font_map_get_default(), &families, &count);
        std::string found = "Sans";
        for (const char* wanted : { "Verdana", "Bitstream Vera Sans", "Luxi Sans", "Liberation Sans", "DejaVu Sans" })
        {
            bool has = false;
            for (int i = 0; i < count && ! has; ++i) has = g_ascii_strcasecmp (pango_font_family_get_name (families[i]), wanted) == 0;
            if (has) { found = wanted; break; }
        }
        g_free (families);
        return found;
    }();
    return chosen;
}

PangoFontDescription* describe (Font f)
{
    auto* d = pango_font_description_new();
    pango_font_description_set_family (d, f.face.isEmpty() ? sansSerif().c_str() : f.face.toRawUTF8());
    pango_font_description_set_weight (d, f.bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
    pango_font_description_set_style (d, f.italic ? PANGO_STYLE_OBLIQUE : PANGO_STYLE_NORMAL);
    pango_font_description_set_absolute_size (d, (double) f.height * PANGO_SCALE);
    return d;
}

// Unhinted, smoothed in grey, positions not snapped: as JUCE drew FreeType's outlines.
void plainWords (PangoContext* c)
{
    cairo_font_options_t* o = cairo_font_options_create();
    cairo_font_options_set_antialias (o, CAIRO_ANTIALIAS_GRAY);
    cairo_font_options_set_hint_style (o, CAIRO_HINT_STYLE_NONE);
    cairo_font_options_set_hint_metrics (o, CAIRO_HINT_METRICS_OFF);
    pango_cairo_context_set_font_options (c, o);
    cairo_font_options_destroy (o);
    // Pango 1.44 on rounds each glyph's place to a whole pixel unless told not to: a line
    // measured up to 12 pixels from JUCE's (Build 902), which never rounded.
    pango_context_set_round_glyph_positions (c, FALSE);
}

PangoContext* measuring()
{
    static PangoContext* c = []
    {
        auto* made = pango_font_map_create_context (pango_cairo_font_map_get_default());
        plainWords (made);
        return made;
    }();
    return c;
}

struct Metrics { float ascent = 0, descent = 0; };

Metrics metricsOf (Font f)
{
    static std::map<std::tuple<float, bool, bool, std::string>, Metrics> known;
    const auto key = std::make_tuple (f.height, f.bold, f.italic, f.face.toStdString());
    if (auto it = known.find (key); it != known.end()) return it->second;
    auto* d = describe (f);
    auto* m = pango_context_get_metrics (measuring(), d, nullptr);
    Metrics out { (float) pango_font_metrics_get_ascent (m) / PANGO_SCALE, (float) pango_font_metrics_get_descent (m) / PANGO_SCALE };
    pango_font_metrics_unref (m);
    pango_font_description_free (d);
    known[key] = out;
    return out;
}

// A Pango layout, let go of when done.
struct Layout
{
    PangoLayout* l = nullptr;
    Layout (PangoContext* c, const std::string& text, Font f)
    {
        l = pango_layout_new (c);
        auto* d = describe (f);
        pango_layout_set_font_description (l, d);
        pango_font_description_free (d);
        pango_layout_set_text (l, text.data(), (int) text.size());
    }
    Layout (const Layout&) = delete;
    Layout& operator= (const Layout&) = delete;
    ~Layout() { if (l != nullptr) g_object_unref (l); }

    float width() const
    {
        PangoRectangle logical;
        pango_layout_get_extents (l, nullptr, &logical);
        return (float) logical.width / PANGO_SCALE;
    }
    int lines() const { return pango_layout_get_line_count (l); }
    PangoLayoutLine* line (int i) const { return pango_layout_get_line_readonly (l, i); }
    // One line's width (Pango's logical extent; an ellipsised line's as cut).
    float lineWidth (int i) const
    {
        PangoRectangle logical;
        pango_layout_line_get_extents (line (i), nullptr, &logical);
        return (float) logical.width / PANGO_SCALE;
    }
    std::string lineText (int i) const
    {
        auto* ln = line (i);
        return std::string (pango_layout_get_text (l) + ln->start_index, (size_t) ln->length);
    }
};

// A single line's width and carets as JUCE's shaper found them. Pango keeps each glyph's
// advance in 1/1024ths of a pixel (up to 0.02 pixels apart from JUCE's on a line, and a
// width rounded up to the next whole one twice in 703, Build 903); JUCE asks HarfBuzz at
// 1/65536ths of a point. So each of Pango's runs is shaped again by HarfBuzz itself, in the
// font file Pango chose for it, made as JUCE makes its font (the face at its own scale, a
// sub-font at the size times 65536, JUCE's getFontAtPointSizeAndScale). HarfBuzz's own objects
// only: none of Pango's is handed to it (JUCE still carries its own copy of HarfBuzz).
// Nothing where a run is right to left, or its font emboldened or not a file: Pango's then.
struct Exact { float width = 0; std::vector<float> carets; };

#if KF_EXACT_WIDTHS
hb_face_t* faceFor (PangoFont* font)
{
    if (font == nullptr || ! PANGO_IS_FC_FONT (font)) return nullptr;
    FcPattern* p = pango_fc_font_get_pattern (PANGO_FC_FONT (font));
    FcChar8* file = nullptr;
    int index = 0;
    FcBool bold = FcFalse;
    if (p == nullptr || FcPatternGetString (p, FC_FILE, 0, &file) != FcResultMatch || file == nullptr) return nullptr;
    FcPatternGetInteger (p, FC_INDEX, 0, &index);
    if (FcPatternGetBool (p, FC_EMBOLDEN, 0, &bold) == FcResultMatch && bold) return nullptr;
    if ((index >> 16) != 0) return nullptr;   // a variable font's named instance: Pango's
    static std::mutex lock;
    static std::map<std::pair<std::string, int>, hb_face_t*> faces;
    const std::lock_guard<std::mutex> g (lock);
    const auto key = std::make_pair (std::string ((const char*) file), index);
    if (auto it = faces.find (key); it != faces.end()) return it->second;
    hb_blob_t* blob = hb_blob_create_from_file ((const char*) file);
    hb_face_t* face = hb_blob_get_length (blob) > 0 ? hb_face_create (blob, (unsigned) index) : nullptr;
    hb_blob_destroy (blob);
    faces[key] = face;
    return face;
}

std::optional<Exact> exactly (const Layout& l, const std::string& u, float points)
{
    if (l.lines() != 1) return std::nullopt;
    struct Cluster { size_t start; float x, end; };
    std::vector<Cluster> clusters;
    float x = 0;
    for (GSList* r = l.line (0)->runs; r != nullptr; r = r->next)
    {
        const auto* run = (const PangoGlyphItem*) r->data;
        const PangoItem* item = run->item;
        if ((item->analysis.level & 1) != 0) return std::nullopt;
        hb_face_t* face = faceFor (item->analysis.font);
        if (face == nullptr) return std::nullopt;
        hb_font_t* base = hb_font_create (face);
        hb_font_t* font = hb_font_create_sub_font (base);
        hb_font_destroy (base);
        hb_font_set_ptem (font, points);
        const auto scale = (hb_position_t) (points * (float) (1 << 16));
        hb_font_set_scale (font, scale, scale);
        hb_buffer_t* b = hb_buffer_create();
        hb_buffer_add_utf8 (b, u.data(), (int) u.size(), (unsigned) item->offset, item->length);
        hb_buffer_guess_segment_properties (b);
        hb_buffer_set_direction (b, HB_DIRECTION_LTR);
        hb_shape (font, b, nullptr, 0);
        unsigned n = 0;
        const hb_glyph_info_t* info = hb_buffer_get_glyph_infos (b, &n);
        const hb_glyph_position_t* pos = hb_buffer_get_glyph_positions (b, nullptr);
        for (unsigned i = 0; i < n; ++i)
        {
            if (clusters.empty() || clusters.back().start != info[i].cluster) clusters.push_back ({ info[i].cluster, x, x });
            x += (float) pos[i].x_advance / (float) (1 << 16);
            clusters.back().end = x;
        }
        hb_buffer_destroy (b);
        hb_font_destroy (font);
    }
    Exact e;
    e.width = x;
    // Each character's caret: its cluster's start, or a share of a ligature's width.
    std::vector<size_t> starts;
    for (size_t i = 0; i < u.size();)
    {
        starts.push_back (i);
        const auto c = (unsigned char) u[i];
        i += c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
    }
    size_t k = 0;
    for (size_t s = 0; s < starts.size(); ++s)
    {
        while (k + 1 < clusters.size() && clusters[k + 1].start <= starts[s]) ++k;
        if (clusters.empty()) { e.carets.push_back (0); continue; }
        const auto& c = clusters[k];
        const size_t next = k + 1 < clusters.size() ? clusters[k + 1].start : u.size();
        int inCluster = 0, before = 0;
        for (auto t : starts)
            if (t >= c.start && t < next) { ++inCluster; if (t < starts[s]) ++before; }
        e.carets.push_back (c.x + (c.end - c.x) * (float) before / (float) std::max (1, inCluster));
    }
    e.carets.push_back (e.width);
    return e;
}
#else
std::optional<Exact> exactly (const Layout&, const std::string&, float) { return std::nullopt; }
#endif

PangoContext* drawingContext (cairo_t* cr)
{
    auto* c = pango_cairo_create_context (cr);
    plainWords (c);
    return c;
}

std::string trimmed (const std::string& t)
{
    const auto a = t.find_first_not_of (" \t\r\n");
    if (a == std::string::npos) return {};
    const auto b = t.find_last_not_of (" \t\r\n");
    return t.substr (a, b - a + 1);
}

void roundedPath (cairo_t* cr, Rect r, float c)
{
    c = std::max (0.0f, std::min (c, std::min (r.w, r.h) * 0.5f));
    if (c <= 0) { cairo_rectangle (cr, r.x, r.y, r.w, r.h); return; }
    const double pi = 3.14159265358979323846;
    cairo_new_sub_path (cr);
    cairo_arc (cr, r.right() - c, r.y + c, c, -pi / 2, 0);
    cairo_arc (cr, r.right() - c, r.bottom() - c, c, 0, pi / 2);
    cairo_arc (cr, r.x + c, r.bottom() - c, c, pi / 2, pi);
    cairo_arc (cr, r.x + c, r.y + c, c, pi, 3 * pi / 2);
    cairo_close_path (cr);
}

void ellipsePath (cairo_t* cr, Rect r)
{
    cairo_save (cr);
    cairo_translate (cr, r.x + r.w / 2, r.y + r.h / 2);
    cairo_scale (cr, std::max (r.w / 2, 0.0001f), std::max (r.h / 2, 0.0001f));
    cairo_new_path (cr);
    cairo_arc (cr, 0, 0, 1, 0, 2 * 3.14159265358979323846);
    cairo_restore (cr);
}

void addPath (cairo_t* cr, const Path& p)
{
    cairo_new_path (cr);
    for (auto& piece : p.pieces)
    {
        if (piece.points.empty()) continue;
        cairo_move_to (cr, piece.points[0].x, piece.points[0].y);
        for (size_t i = 1; i < piece.points.size(); ++i) cairo_line_to (cr, piece.points[i].x, piece.points[i].y);
        if (piece.closed) cairo_close_path (cr);
    }
}

// One line to draw: a layout's line, squeezed by `scale` across.
struct Drawn
{
    const Layout* layout;
    int index;
    float scale = 1.0f;
};

// Lines placed in a box as JUCE's ShapedText places them: the block of lines
// by the vertical flags, each line by the horizontal ones.
void drawLines (cairo_t* cr, const std::vector<Drawn>& lines, Metrics m, Rect box, int justify)
{
    const float lineHeight = m.ascent + m.descent;
    const float total = lineHeight * (float) lines.size();
    float y = box.y;
    if (justify & Justify::bottom) y = box.bottom() - total;
    else if (! (justify & Justify::top)) y = box.y + (box.h - total) * 0.5f;
    for (auto& d : lines)
    {
        const float w = d.layout->lineWidth (d.index) * d.scale;
        float x = box.x;
        if (justify & Justify::right) x = box.right() - w;
        else if (justify & Justify::centredX) x = box.x + (box.w - w) * 0.5f;
        cairo_save (cr);
        cairo_translate (cr, x, y + m.ascent);
        cairo_scale (cr, d.scale, 1.0);
        cairo_move_to (cr, 0, 0);
        pango_cairo_show_layout_line (cr, d.layout->line (d.index));
        cairo_restore (cr);
        y += lineHeight;
    }
}

// Words broken into lines no wider than `width`.
void wrapAt (const Layout& l, float width)
{
    pango_layout_set_width (l.l, (int) (std::max (1.0f, width) * PANGO_SCALE));
    pango_layout_set_wrap (l.l, PANGO_WRAP_WORD_CHAR);
}

void ellipsiseAt (const Layout& l, float width)
{
    pango_layout_set_single_paragraph_mode (l.l, TRUE);
    pango_layout_set_width (l.l, (int) (std::max (1.0f, width) * PANGO_SCALE));
    pango_layout_set_ellipsize (l.l, PANGO_ELLIPSIZE_END);
}

} // namespace

struct CairoCanvas::State
{
    Colour colour { 0xff000000u };
    Font font;
};

CairoCanvas::CairoCanvas (void* c) : cr (c)
{
    states.push_back (std::make_unique<State>());
    setColour (Colour (0xff000000u));
}

CairoCanvas::~CairoCanvas() = default;

CairoCanvas::State& CairoCanvas::now() { return *states.back(); }

void CairoCanvas::setColour (Colour c)
{
    now().colour = c;
    cairo_set_source_rgba (ctx (cr), c.red() / 255.0, c.green() / 255.0, c.blue() / 255.0, c.alpha() / 255.0);
}

void CairoCanvas::setFont (Font f) { now().font = f; }

void CairoCanvas::fillAll() { cairo_paint (ctx (cr)); }

void CairoCanvas::fillRect (Rect r)
{
    cairo_new_path (ctx (cr));
    cairo_rectangle (ctx (cr), r.x, r.y, r.w, r.h);
    cairo_fill (ctx (cr));
}

void CairoCanvas::drawRect (Rect r, float t)
{
    // JUCE's: inside the box, the sides between the top and bottom.
    fillRect ({ r.x, r.y, r.w, t });
    fillRect ({ r.x, r.bottom() - t, r.w, t });
    fillRect ({ r.x, r.y + t, t, r.h - 2 * t });
    fillRect ({ r.right() - t, r.y + t, t, r.h - 2 * t });
}

void CairoCanvas::fillRoundedRect (Rect r, float corner)
{
    cairo_new_path (ctx (cr));
    roundedPath (ctx (cr), r, corner);
    cairo_fill (ctx (cr));
}

void CairoCanvas::drawRoundedRect (Rect r, float corner, float t)
{
    cairo_new_path (ctx (cr));
    roundedPath (ctx (cr), r, corner);
    cairo_set_line_width (ctx (cr), t);
    cairo_set_line_join (ctx (cr), CAIRO_LINE_JOIN_MITER);
    cairo_stroke (ctx (cr));
}

void CairoCanvas::fillEllipse (Rect r)
{
    ellipsePath (ctx (cr), r);
    cairo_fill (ctx (cr));
}

void CairoCanvas::drawEllipse (Rect r, float t)
{
    ellipsePath (ctx (cr), r);
    cairo_set_line_width (ctx (cr), t);
    cairo_stroke (ctx (cr));
}

void CairoCanvas::drawLine (Point a, Point b, float t)
{
    cairo_new_path (ctx (cr));
    cairo_move_to (ctx (cr), a.x, a.y);
    cairo_line_to (ctx (cr), b.x, b.y);
    cairo_set_line_width (ctx (cr), t);
    cairo_set_line_cap (ctx (cr), CAIRO_LINE_CAP_BUTT);
    cairo_stroke (ctx (cr));
}

void CairoCanvas::fillPath (const Path& p)
{
    addPath (ctx (cr), p);
    cairo_set_fill_rule (ctx (cr), CAIRO_FILL_RULE_WINDING);   // non-zero, as JUCE's
    cairo_fill (ctx (cr));
}

void CairoCanvas::strokePath (const Path& p, Stroke s)
{
    addPath (ctx (cr), p);
    cairo_set_line_width (ctx (cr), s.thickness);
    cairo_set_line_join (ctx (cr), s.joint == Stroke::Joint::Curved ? CAIRO_LINE_JOIN_ROUND
                                   : s.joint == Stroke::Joint::Beveled ? CAIRO_LINE_JOIN_BEVEL : CAIRO_LINE_JOIN_MITER);
    cairo_set_line_cap (ctx (cr), s.end == Stroke::End::Rounded ? CAIRO_LINE_CAP_ROUND
                                  : s.end == Stroke::End::Square ? CAIRO_LINE_CAP_SQUARE : CAIRO_LINE_CAP_BUTT);
    cairo_stroke (ctx (cr));
}

void CairoCanvas::drawText (const String& given, Rect r, int justify, bool ellipsis)
{
    if (given.isEmpty()) return;
    const auto t = asShaped (given);
    auto* pc = drawingContext (ctx (cr));
    Layout l (pc, t.toStdString(), now().font);
    pango_layout_set_single_paragraph_mode (l.l, TRUE);
    if (ellipsis && l.width() > r.w) ellipsiseAt (l, r.w);
    if (! (justify & (Justify::top | Justify::bottom | Justify::centredY))) justify |= Justify::centredY;
    cairo_save (ctx (cr));
    cairo_new_path (ctx (cr));
    cairo_rectangle (ctx (cr), r.x, r.y, r.w, r.h);   // JUCE's drawText keeps to its box
    cairo_clip (ctx (cr));
    drawLines (ctx (cr), { { &l, 0, 1.0f } }, metricsOf (now().font), r, justify);
    cairo_restore (ctx (cr));
    g_object_unref (pc);
}

void CairoCanvas::drawFittedText (const String& text, Rect r, int justify, int maxLines, float minScale)
{
    if (text.isEmpty() || r.w <= 0 || r.h <= 0) return;
    if (! (justify & (Justify::top | Justify::bottom))) justify = (justify & (Justify::left | Justify::right | Justify::centredX)) | Justify::centredY;
    if (minScale <= 0) minScale = 0.7f;   // JUCE's Font::getDefaultMinimumHorizontalScaleFactor
    const auto raw = text.toStdString();
    auto f = now().font;
    auto* pc = drawingContext (ctx (cr));
    auto finish = [&] (const Layout& l, Font used, float scale, int count)
    {
        std::vector<Drawn> lines;
        for (int i = 0; i < std::min (count, l.lines()); ++i) lines.push_back ({ &l, i, scale });
        drawLines (ctx (cr), lines, metricsOf (used), r, justify);
    };

    if (raw.find_first_of ("\r\n") != std::string::npos)
    {
        Layout l (pc, raw, f);
        wrapAt (l, r.w);
        finish (l, f, 1.0f, l.lines());
        g_object_unref (pc);
        return;
    }
    const auto words = trimmed (raw);
    // The words at a height, broken at the box's width (as wide again as `scale` squeezes
    // them) into at most `most` lines, what's past the last on a line of its own (as JUCE's
    // ShapedText holds them).
    struct Laid
    {
        std::unique_ptr<Layout> wrapped, last;
        int kept = 0;   // the wrapped lines drawn before `last` (all of them, if no `last`)
        Font font;
    };
    auto layOut = [&] (float height, float scale, int most, bool lastApart)
    {
        Laid out;
        out.font = f;
        out.font.height = height;
        out.wrapped = std::make_unique<Layout> (pc, words, out.font);
        wrapAt (*out.wrapped, r.w / scale);
        out.kept = out.wrapped->lines();
        if (out.kept > most || lastApart)
        {
            const int before = std::max (0, std::min (out.kept, most) - 1);
            std::string kept;
            for (int i = 0; i < before; ++i) kept += out.wrapped->lineText (i);
            out.kept = before;
            out.last = std::make_unique<Layout> (pc, words.substr (std::min (kept.size(), words.size())), out.font);
            pango_layout_set_single_paragraph_mode (out.last->l, TRUE);
        }
        return out;
    };
    // A line's width without the spaces at its end (JUCE's required width).
    auto needs = [&] (const Layout& l, int i, Font used)
    {
        const auto t = l.lineText (i);
        size_t n = t.size();
        while (n > 0 && (t[n - 1] == ' ' || t[n - 1] == '\t')) --n;
        if (n == t.size()) return l.lineWidth (i);
        Layout m (pc, t.substr (0, n), used);
        pango_layout_set_single_paragraph_mode (m.l, TRUE);
        return m.lineWidth (0);
    };
    // Chosen as JUCE chooses (kf::draw::fitText), measured by Pango.
    const auto choice = fitText (String (words), r.w, r.h, maxLines, minScale, f.height, [&] (float height, float scale, int most)
    {
        const auto laid = layOut (height, scale, most, false);
        std::vector<float> w;
        for (int i = 0; i < laid.kept; ++i) w.push_back (needs (*laid.wrapped, i, laid.font) * scale);
        if (laid.last != nullptr) w.push_back (needs (*laid.last, 0, laid.font) * scale);
        return w;
    });
    const auto laid = layOut (choice.height, choice.scale, choice.lines, choice.ellipsis);
    if (choice.ellipsis && laid.last != nullptr && laid.last->lineWidth (0) * choice.scale > r.w)
        ellipsiseAt (*laid.last, r.w / choice.scale);
    std::vector<Drawn> lines;
    for (int i = 0; i < laid.kept; ++i) lines.push_back ({ laid.wrapped.get(), i, choice.scale });
    if (laid.last != nullptr) lines.push_back ({ laid.last.get(), 0, choice.scale });
    drawLines (ctx (cr), lines, metricsOf (laid.font), r, justify);
    g_object_unref (pc);
}

void CairoCanvas::save()
{
    states.push_back (std::make_unique<State> (now()));
    cairo_save (ctx (cr));
}

void CairoCanvas::restore()
{
    if (states.size() <= 1) return;
    states.pop_back();
    cairo_restore (ctx (cr));
}

void CairoCanvas::clipTo (Rect r)
{
    // Whole pixels, as JUCE's reduceClipRegion of a whole rectangle.
    const float x = std::round (r.x), y = std::round (r.y);
    cairo_new_path (ctx (cr));
    cairo_rectangle (ctx (cr), x, y, std::round (r.right()) - x, std::round (r.bottom()) - y);
    cairo_clip (ctx (cr));
}

float CairoCanvas::textWidth (const String& given, Font f)
{
    const auto t = asShaped (given);
    const auto u = t.toStdString();
    Layout l (measuring(), u, f);
    pango_layout_set_single_paragraph_mode (l.l, TRUE);
    if (auto e = exactly (l, u, f.height)) return std::ceil (e->width);
    return std::ceil (l.width());   // JUCE's getStringWidthInt rounds up
}

void CairoCanvas::drawPicture (const PictureRef& p, Rect to, float opacity)
{
    if (p == nullptr || p->empty()) return;
    // Cairo's ARGB32 is the picture's own: premultiplied 0xAARRGGBB words.
    auto* s = cairo_image_surface_create_for_data ((unsigned char*) const_cast<uint32_t*> (p->pixels.data()), CAIRO_FORMAT_ARGB32,
                                                   p->width, p->height, p->width * 4);
    cairo_save (ctx (cr));
    // Kept to its place, its edges' own pixels out to them, as on the Mac and Windows: without, a small
    // picture stretched wide fades out over its last half pixel and as far again beyond (a note's
    // shading spilled onto the grid beside it; Build 949).
    cairo_new_path (ctx (cr));
    cairo_rectangle (ctx (cr), to.x, to.y, to.w, to.h);
    cairo_clip (ctx (cr));
    cairo_translate (ctx (cr), to.x, to.y);
    cairo_scale (ctx (cr), to.w / (float) p->width, to.h / (float) p->height);
    cairo_set_source_surface (ctx (cr), s, 0, 0);
    cairo_pattern_set_extend (cairo_get_source (ctx (cr)), CAIRO_EXTEND_PAD);
    cairo_pattern_set_filter (cairo_get_source (ctx (cr)), CAIRO_FILTER_GOOD);
    cairo_paint_with_alpha (ctx (cr), opacity);
    cairo_restore (ctx (cr));
    cairo_surface_destroy (s);
    setColour (now().colour);   // the picture was the source
}

// ---- measuring ----

namespace
{
struct PangoMeasurer : Measurer
{
    LineLayout layOut (const String& given, Font f) override
    {
        const auto text = asShaped (given);
        LineLayout out;
        const auto m = metricsOf (f);
        out.ascent = m.ascent;
        out.descent = m.descent;
        const auto& u = text.toStdString();
        Layout l (measuring(), u, f);
        pango_layout_set_single_paragraph_mode (l.l, TRUE);
        if (auto e = exactly (l, u, f.height))
        {
            out.width = e->width;
            out.carets = std::move (e->carets);
            return out;
        }
        out.width = l.width();
        // Each character's left edge: where the caret stands before it.
        for (size_t i = 0; i < u.size();)
        {
            const auto c = (unsigned char) u[i];
            const int bytes = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
            PangoRectangle strong;
            pango_layout_get_cursor_pos (l.l, (int) i, &strong, nullptr);
            out.carets.push_back ((float) strong.x / PANGO_SCALE);
            i += (size_t) bytes;
        }
        out.carets.push_back (out.width);
        return out;
    }
};
} // namespace

Measurer& linuxMeasurer()
{
    static PangoMeasurer m;
    return m;
}

Measurer& systemMeasurer() { return linuxMeasurer(); }

std::vector<uint32_t> linuxPicture (int width, int height, float scale, const std::function<void (Canvas&)>& paint)
{
    const int pw = (int) std::lround (width * scale), ph = (int) std::lround (height * scale);
    std::vector<uint32_t> pixels ((size_t) pw * (size_t) ph, 0);
    auto* surface = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, pw, ph);
    auto* cr = cairo_create (surface);
    cairo_scale (cr, scale, scale);   // points, y down
    {
        CairoCanvas canvas (cr);
        paint (canvas);
    }
    cairo_destroy (cr);
    cairo_surface_flush (surface);
    const auto* data = cairo_image_surface_get_data (surface);
    const int stride = cairo_image_surface_get_stride (surface);
    for (int y = 0; y < ph; ++y) std::memcpy (pixels.data() + (size_t) y * (size_t) pw, data + (size_t) y * (size_t) stride, (size_t) pw * 4);
    cairo_surface_destroy (surface);
    return pixels;
}

} // namespace kf::draw
