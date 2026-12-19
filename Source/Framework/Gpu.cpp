// kf::gpu (stage 5, decision 0196): docs/framework/gpu.md. The batch, the same
// on every system; each system's renderer is in its own file.

#include "Gpu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace kf::gpu
{
namespace
{
uint64_t nextPixelsId()
{
    static uint64_t made = 0;   // the message thread's, where batches are made
    return ++made;
}
}

std::string TextItem::key() const
{
    char head[256];
    std::snprintf (head, sizeof head, "%08x|%.3f|%d%d|%.3f|%.3f|%.4f|%.4f|%d|%d|%d|%d|%.3f|%.3f|", argb, font.height, font.bold ? 1 : 0,
                   font.italic ? 1 : 0,
                   boxWidth, boxHeight, offsetX, offsetY, justify, maxLines, fitted ? 1 : 0, ellipsis ? 1 : 0, minScale, scale);
    return std::string (head) + text.toStdString();
}

Batch::Batch (int w, int h, float s) : width (w), height (h), scale (s)
{
    clear();
}

void Batch::clear()
{
    shapes.clear();
    pathPoints.clear();
    steps.clear();
    pictures.clear();
    pictureIndex.clear();
    State first;
    first.clip[0] = 0; first.clip[1] = 0; first.clip[2] = width; first.clip[3] = height;
    state.assign (1, first);
    ++frame;
}

void Batch::forgetUnused (int frames)
{
    for (auto i = kept.begin(); i != kept.end();)
        i = frame - i->second.lastFrame > (uint32_t) frames ? kept.erase (i) : std::next (i);
}

void Batch::setColour (kf::draw::Colour c)
{
    // Premultiplied, as JUCE's drawing blends.
    const float a = (float) c.alpha() / 255.0f;
    auto& col = state.back().colour;
    col[0] = (float) c.red() / 255.0f * a;
    col[1] = (float) c.green() / 255.0f * a;
    col[2] = (float) c.blue() / 255.0f * a;
    col[3] = a;
}

void Batch::clipTo (kf::draw::Rect r)
{
    auto& clip = state.back().clip;
    clip[0] = std::max (clip[0], (int) std::floor (r.x * scale));
    clip[1] = std::max (clip[1], (int) std::floor (r.y * scale));
    clip[2] = std::min (clip[2], (int) std::ceil (r.right() * scale));
    clip[3] = std::min (clip[3], (int) std::ceil (r.bottom() * scale));
}

void Batch::addShape (Shape s)
{
    const auto& st = state.back();
    if (st.clip[2] <= st.clip[0] || st.clip[3] <= st.clip[1]) return;
    // Nothing of it where drawing may go: left out.
    if (s.quad[2] <= (float) st.clip[0] || s.quad[0] >= (float) st.clip[2] || s.quad[3] <= (float) st.clip[1] || s.quad[1] >= (float) st.clip[3]) return;
    if (s.kind != Shape::Picture)
        for (int i = 0; i < 4; ++i) s.colour[i] = st.colour[i];
    const uint32_t picture = s.kind == Shape::Picture ? s.picture + 1 : 0;
    const bool sameClip = ! steps.empty() && steps.back().kind == Step::Shapes
                          && steps.back().scissor[0] == st.clip[0] && steps.back().scissor[1] == st.clip[1]
                          && steps.back().scissor[2] == st.clip[2] - st.clip[0] && steps.back().scissor[3] == st.clip[3] - st.clip[1];
    if (! sameClip || steps.back().picture != picture)
    {
        Step step;
        step.kind = Step::Shapes;
        step.scissor[0] = st.clip[0];
        step.scissor[1] = st.clip[1];
        step.scissor[2] = st.clip[2] - st.clip[0];
        step.scissor[3] = st.clip[3] - st.clip[1];
        step.first = (uint32_t) shapes.size();
        step.picture = picture;
        steps.push_back (step);
    }
    shapes.push_back (s);
    ++steps.back().count;
}

namespace
{
Shape boxShape (Shape::Kind kind, kf::draw::Rect r, float scale, float corner = 0, float thickness = 0)
{
    Shape s {};
    s.kind = kind;
    s.shape[0] = r.x * scale;
    s.shape[1] = r.y * scale;
    s.shape[2] = r.right() * scale;
    s.shape[3] = r.bottom() * scale;
    const float grow = 1.0f + thickness * scale * 0.5f;
    s.quad[0] = std::floor (s.shape[0] - grow);
    s.quad[1] = std::floor (s.shape[1] - grow);
    s.quad[2] = std::ceil (s.shape[2] + grow);
    s.quad[3] = std::ceil (s.shape[3] + grow);
    s.corner = corner * scale;
    s.thickness = thickness * scale;
    return s;
}
}

void Batch::fillAll()
{
    const auto& c = state.back().clip;
    fillRect ({ (float) c[0] / scale, (float) c[1] / scale, (float) (c[2] - c[0]) / scale, (float) (c[3] - c[1]) / scale });
}

void Batch::fillRect (kf::draw::Rect r)
{
    if (r.empty()) return;
    addShape (boxShape (Shape::Rect, r, scale));
}

// JUCE's: four rectangles, the sides inside the top and bottom.
void Batch::drawRect (kf::draw::Rect r, float t)
{
    if (r.empty() || t <= 0) return;
    fillRect ({ r.x, r.y, r.w, t });
    fillRect ({ r.x, r.bottom() - t, r.w, t });
    fillRect ({ r.x, r.y + t, t, r.h - t * 2 });
    fillRect ({ r.right() - t, r.y + t, t, r.h - t * 2 });
}

void Batch::fillRoundedRect (kf::draw::Rect r, float corner)
{
    if (r.empty()) return;
    // JUCE's addRoundedRectangle: the corner no more than half the shorter side.
    corner = std::min ({ corner, r.w * 0.5f, r.h * 0.5f });
    addShape (boxShape (Shape::RoundedFill, r, scale, corner));
}

void Batch::drawRoundedRect (kf::draw::Rect r, float corner, float t)
{
    if (r.empty() || t <= 0) return;
    corner = std::min ({ corner, r.w * 0.5f, r.h * 0.5f });
    addShape (boxShape (Shape::RoundedStroke, r, scale, corner, t));
}

void Batch::fillEllipse (kf::draw::Rect r)
{
    if (r.empty()) return;
    addShape (boxShape (Shape::EllipseFill, r, scale));
}

void Batch::drawEllipse (kf::draw::Rect r, float t)
{
    if (r.empty() || t <= 0) return;
    addShape (boxShape (Shape::EllipseStroke, r, scale, 0, t));
}

void Batch::segment (kf::draw::Point a, kf::draw::Point b, float thickness, bool squareEnds)
{
    const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt (dx * dx + dy * dy);
    if (len <= 0 || thickness <= 0) return;
    if (squareEnds)
    {
        const float ux = dx / len * thickness * 0.5f, uy = dy / len * thickness * 0.5f;
        a = { a.x - ux, a.y - uy };
        b = { b.x + ux, b.y + uy };
    }
    Shape s {};
    s.kind = Shape::Segment;
    s.shape[0] = a.x * scale; s.shape[1] = a.y * scale;
    s.shape[2] = b.x * scale; s.shape[3] = b.y * scale;
    s.thickness = thickness * scale;
    const float grow = 1.0f + s.thickness * 0.5f;
    s.quad[0] = std::floor (std::min (s.shape[0], s.shape[2]) - grow);
    s.quad[1] = std::floor (std::min (s.shape[1], s.shape[3]) - grow);
    s.quad[2] = std::ceil (std::max (s.shape[0], s.shape[2]) + grow);
    s.quad[3] = std::ceil (std::max (s.shape[1], s.shape[3]) + grow);
    addShape (s);
}

// JUCE's drawLine: a rectangle along the line, its ends square across it.
void Batch::drawLine (kf::draw::Point a, kf::draw::Point b, float thickness)
{
    segment (a, b, thickness, false);
}

void Batch::strokePath (const kf::draw::Path& p, kf::draw::Stroke st)
{
    for (auto& piece : p.pieces)
    {
        const auto& pts = piece.points;
        const size_t n = pts.size();
        if (n < 2) continue;
        const size_t segments = piece.closed ? n : n - 1;
        for (size_t i = 0; i < segments; ++i)
            segment (pts[i], pts[(i + 1) % n], st.thickness, st.end == kf::draw::Stroke::End::Square && ! piece.closed && (i == 0 || i == segments - 1));
        // The joints, round: close to JUCE's mitre at the gentle angles these views draw.
        const float d = st.thickness;
        for (size_t i = piece.closed ? 0 : 1; i < (piece.closed ? n : n - 1); ++i)
            fillEllipse ({ pts[i].x - d * 0.5f, pts[i].y - d * 0.5f, d, d });
        if (st.end == kf::draw::Stroke::End::Rounded && ! piece.closed)
            for (auto& e : { pts.front(), pts.back() })
                fillEllipse ({ e.x - d * 0.5f, e.y - d * 0.5f, d, d });
    }
}

// The stencil counts each piece's turns round a pixel (JUCE fills non-zero),
// then the bounds are covered where the count isn't zero.
void Batch::fillPath (const kf::draw::Path& p)
{
    const auto& st = state.back();
    if (st.clip[2] <= st.clip[0] || st.clip[3] <= st.clip[1]) return;
    Step step;
    step.kind = Step::PathFill;
    step.scissor[0] = st.clip[0];
    step.scissor[1] = st.clip[1];
    step.scissor[2] = st.clip[2] - st.clip[0];
    step.scissor[3] = st.clip[3] - st.clip[1];
    step.first = (uint32_t) (pathPoints.size() / 2);
    for (auto& piece : p.pieces)
    {
        const auto& pts = piece.points;
        for (size_t i = 1; i + 1 < pts.size(); ++i)
            for (auto& q : { pts[0], pts[i], pts[i + 1] })
            {
                pathPoints.push_back (q.x * scale);
                pathPoints.push_back (q.y * scale);
            }
    }
    step.count = (uint32_t) (pathPoints.size() / 2) - step.first;
    if (step.count == 0) return;
    const auto b = p.bounds();
    step.cover[0] = std::floor (b.x * scale) - 1;
    step.cover[1] = std::floor (b.y * scale) - 1;
    step.cover[2] = std::ceil (b.right() * scale) + 1;
    step.cover[3] = std::ceil (b.bottom() * scale) + 1;
    for (int i = 0; i < 4; ++i) step.colour[i] = st.colour[i];
    steps.push_back (step);
}

void Batch::text (TextItem item, kf::draw::Rect box)
{
    if (! makeText || item.text.isEmpty() || box.empty()) return;
    const auto& st = state.back();
    item.font = st.font;
    // The colour as given (not premultiplied): the system draws the text in it.
    const float a = st.colour[3];
    auto channel = [&] (int i) { return a > 0 ? (uint32_t) std::lround (st.colour[i] / a * 255.0f) : 0u; };
    item.argb = ((uint32_t) std::lround (a * 255.0f) << 24) | (channel (0) << 16) | (channel (1) << 8) | channel (2);
    item.boxWidth = box.w;
    item.boxHeight = box.h;
    item.scale = scale;
    const float left = (box.x - textMargin) * scale, top = (box.y - textMargin) * scale;
    const float x0 = std::floor (left), y0 = std::floor (top);
    item.offsetX = std::round ((left - x0) * 64.0f) / 64.0f;
    item.offsetY = std::round ((top - y0) * 64.0f) / 64.0f;
    const auto key = item.key();
    auto it = kept.find (key);
    if (it == kept.end())
    {
        it = kept.emplace (key, Kept { makeText (item, textMargin), frame }).first;
        it->second.pixels.id = nextPixelsId();
    }
    it->second.lastFrame = frame;
    place (it->second.pixels, x0, y0);
}

void Batch::place (const Pixels& pixels, float x0, float y0)
{
    if (pixels.empty()) return;
    uint32_t index;
    if (auto found = pictureIndex.find (&pixels); found != pictureIndex.end()) index = found->second;
    else
    {
        index = (uint32_t) pictures.size();
        pictures.push_back (&pixels);
        pictureIndex[&pixels] = index;
    }
    Shape s {};
    s.kind = Shape::Picture;
    s.picture = index;
    s.quad[0] = s.shape[0] = x0;
    s.quad[1] = s.shape[1] = y0;
    s.quad[2] = s.shape[2] = x0 + (float) pixels.width;
    s.quad[3] = s.shape[3] = y0 + (float) pixels.height;
    s.colour[0] = s.colour[1] = s.colour[2] = s.colour[3] = 1.0f;
    addShape (s);
}

void Batch::drawPicture (const kf::draw::PictureRef& pic, kf::draw::Rect to, float opacity)
{
    if (pic == nullptr || pic->empty() || to.empty() || opacity <= 0) return;
    opacity = std::min (1.0f, opacity);
    // On whole pixels, as JUCE puts a stretched picture near enough.
    const float fx0 = to.x * scale, fy0 = to.y * scale, fx1 = to.right() * scale, fy1 = to.bottom() * scale;
    const int x0 = (int) std::lround (fx0), y0 = (int) std::lround (fy0);
    const int w = std::max (1, (int) std::lround (fx1) - x0), h = std::max (1, (int) std::lround (fy1) - y0);
    // Only the part drawing may reach is made (a picture can be far larger than the view).
    const auto& clip = state.back().clip;
    const int vx0 = std::max (x0, clip[0]), vy0 = std::max (y0, clip[1]);
    const int vx1 = std::min (x0 + w, clip[2]), vy1 = std::min (y0 + h, clip[3]);
    if (vx1 <= vx0 || vy1 <= vy0) return;
    char head[160];
    std::snprintf (head, sizeof head, "picture|%llu|%d|%d|%d|%d|%d|%d|%.4f", (unsigned long long) pic->id, w, h, vx0 - x0, vy0 - y0,
                   vx1 - vx0, vy1 - vy0, opacity);
    auto it = kept.find (head);
    if (it == kept.end())
    {
        Pixels made;
        made.width = vx1 - vx0;
        made.height = vy1 - vy0;
        made.data.resize ((size_t) made.width * (size_t) made.height);
        made.id = nextPixelsId();
        const bool same = w == pic->width && h == pic->height;
        const uint32_t o = (uint32_t) std::lround (opacity * 256.0f);
        auto fade = [o] (uint32_t p)
        {
            if (o >= 256) return p;
            const uint32_t rb = ((p & 0x00ff00ffu) * o >> 8) & 0x00ff00ffu, ag = (((p >> 8) & 0x00ff00ffu) * o) & 0xff00ff00u;
            return rb | ag;
        };
        for (int y = 0; y < made.height; ++y)
        {
            auto* out = made.data.data() + (size_t) y * (size_t) made.width;
            const int dy = vy0 - y0 + y;
            if (same)
            {
                const auto* in = pic->pixels.data() + (size_t) dy * (size_t) pic->width + (size_t) (vx0 - x0);
                for (int x = 0; x < made.width; ++x) out[x] = fade (in[x]);
                continue;
            }
            // Smoothed: each pixel from the four nearest, by how near (premultiplied, so edges don't darken).
            const float sy = std::clamp (((float) dy + 0.5f) * (float) pic->height / (float) h - 0.5f, 0.0f, (float) (pic->height - 1));
            const int ya = (int) sy, yb = std::min (ya + 1, pic->height - 1);
            const float ty = sy - (float) ya;
            const auto* rowA = pic->pixels.data() + (size_t) ya * (size_t) pic->width;
            const auto* rowB = pic->pixels.data() + (size_t) yb * (size_t) pic->width;
            for (int x = 0; x < made.width; ++x)
            {
                const int dx = vx0 - x0 + x;
                const float sx = std::clamp (((float) dx + 0.5f) * (float) pic->width / (float) w - 0.5f, 0.0f, (float) (pic->width - 1));
                const int xa = (int) sx, xb = std::min (xa + 1, pic->width - 1);
                const float tx = sx - (float) xa;
                uint32_t p = 0;
                for (int shift = 0; shift < 32; shift += 8)
                {
                    auto ch = [shift] (uint32_t v) { return (float) ((v >> shift) & 0xffu); };
                    const float top = ch (rowA[xa]) + (ch (rowA[xb]) - ch (rowA[xa])) * tx;
                    const float bottom = ch (rowB[xa]) + (ch (rowB[xb]) - ch (rowB[xa])) * tx;
                    p |= (uint32_t) std::lround (top + (bottom - top) * ty) << shift;
                }
                out[x] = fade (p);
            }
        }
        it = kept.emplace (head, Kept { std::move (made), frame }).first;
    }
    it->second.lastFrame = frame;
    place (it->second.pixels, (float) vx0, (float) vy0);
}

void Batch::drawText (const kf::String& t, kf::draw::Rect r, int justify, bool ellipsis)
{
    TextItem item;
    item.text = t;
    item.justify = justify;
    item.ellipsis = ellipsis;
    text (item, r);
}

void Batch::drawFittedText (const kf::String& t, kf::draw::Rect r, int justify, int maxLines, float minScale)
{
    TextItem item;
    item.text = t;
    item.justify = justify;
    item.fitted = true;
    item.maxLines = maxLines;
    item.minScale = minScale;
    text (item, r);
}

// makeRenderer: the Mac's in GpuMetal.mm (layer 3), Windows' in GpuD3D11.cpp (4),
// Linux's in GpuOpenGL.cpp (5).
#if defined (_WIN32)
std::unique_ptr<Renderer> makeOpenGLRenderer() { return nullptr; }
#endif
}
