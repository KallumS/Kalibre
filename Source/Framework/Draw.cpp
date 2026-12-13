// kf::draw (stage 5, layer 2, decision 0196): docs/framework/draw.md.

#include "Draw.h"

#include <algorithm>
#include <atomic>
#include <limits>

namespace kf::draw
{
Rect Path::bounds() const
{
    float x0 = std::numeric_limits<float>::max(), y0 = x0, x1 = -x0, y1 = -x0;
    for (auto& piece : pieces)
        for (auto& p : piece.points)
        {
            x0 = std::min (x0, p.x); y0 = std::min (y0, p.y);
            x1 = std::max (x1, p.x); y1 = std::max (y1, p.y);
        }
    if (x0 > x1) return {};
    return { x0, y0, x1 - x0, y1 - y0 };
}

std::shared_ptr<Picture> Picture::make (int width, int height)
{
    static std::atomic<uint64_t> next { 0 };
    auto p = std::make_shared<Picture>();
    p->width = std::max (0, width);
    p->height = std::max (0, height);
    p->pixels.assign ((size_t) p->width * (size_t) p->height, 0u);
    p->id = ++next;
    return p;
}

namespace
{
struct PlainMeasurer : Measurer
{
    LineLayout layOut (const String& t, Font f) override
    {
        LineLayout l;
        const int n = t.length();
        for (int i = 0; i <= n; ++i) l.carets.push_back ((float) i * f.height * 0.6f);
        l.width = l.carets.back();
        l.ascent = f.height * 0.8f;
        l.descent = f.height * 0.2f;
        return l;
    }
};
Measurer* appMeasurer = nullptr;
}

void setMeasurer (Measurer* m) { appMeasurer = m; }

Measurer& measurer()
{
    static PlainMeasurer plain;
    return appMeasurer != nullptr ? *appMeasurer : plain;
}

float List::textWidth (const String& t, Font f)
{
    return measurer != nullptr ? measurer->textWidth (t, f) : 0.0f;
}

void List::playTo (Canvas& to) const { playTo (to, 1.0f); }

void List::playTo (Canvas& to, float opacity) const
{
    for (auto& c : calls)
    {
        const Rect r { c.f[0], c.f[1], c.f[2], c.f[3] };
        switch (c.op)
        {
            case Op::Colour:
            {
                auto colour = c.colour;
                if (opacity < 1.0f)
                    colour = (colour & 0x00ffffffu) | ((uint32_t) std::lround ((float) (colour >> 24) * opacity) << 24);
                to.setColour (Colour (colour));
                break;
            }
            case Op::Font: to.setFont ({ c.f[0], (c.a & 1) != 0, (c.a & 2) != 0 }); break;
            case Op::FillAll: to.fillAll(); break;
            case Op::FillRect: to.fillRect (r); break;
            case Op::DrawRect: to.drawRect (r, c.f[4]); break;
            case Op::FillRounded: to.fillRoundedRect (r, c.f[4]); break;
            case Op::DrawRounded: to.drawRoundedRect (r, c.f[4], c.f[5]); break;
            case Op::Ellipse: to.fillEllipse (r); break;
            case Op::DrawEllipse: to.drawEllipse (r, c.f[4]); break;
            case Op::Line: to.drawLine ({ c.f[0], c.f[1] }, { c.f[2], c.f[3] }, c.f[4]); break;
            case Op::FillPath: to.fillPath (paths[(size_t) c.a].path); break;
            case Op::StrokePath: to.strokePath (paths[(size_t) c.a].path, paths[(size_t) c.a].stroke); break;
            case Op::Text:
            {
                auto& t = texts[(size_t) c.a];
                to.drawText (t.text, r, t.justify, t.extra != 0);
                break;
            }
            case Op::FittedText:
            {
                auto& t = texts[(size_t) c.a];
                to.drawFittedText (t.text, r, t.justify, t.extra, t.minScale);
                break;
            }
            case Op::Save: to.save(); break;
            case Op::Restore: to.restore(); break;
            case Op::Clip: to.clipTo (r); break;
            case Op::Picture: to.drawPicture (pictures[(size_t) c.a], r, c.f[4] * opacity); break;
        }
    }
}
}
