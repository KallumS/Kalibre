#include "Lively.h"
#include "Maths.h"

#include "Pen.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kal::theme
{

Tabs::Tabs (kf::ui::View& p, std::vector<HouseButton*> all) : panel (p), tabs (std::move (all)), slide (p, 1.0f)
{
    for (auto* b : tabs) b->flat = true;
}

void Tabs::add (HouseButton& b) { b.flat = true; tabs.push_back (&b); }

int Tabs::width (const HouseButton& b) { return kf::draw::textWidthInt (b.getButtonText(), font (bodyPoints)) + 2 * px (6); }
int Tabs::width (const std::vector<HouseButton*>& bs) { int w = 0; for (auto* b : bs) w += width (*b); return w; }

void Tabs::row (const std::vector<HouseButton*>& bs, kf::draw::IntRect strip)
{
    grounds.push_back (strip.toFloat());
    const int spare = strip.getWidth() - width (bs), n = (int) bs.size();
    for (int i = 0; i < n; ++i)
        bs[(size_t) i]->setBounds (i + 1 == n ? strip : strip.removeFromLeft (width (*bs[(size_t) i]) + spare * (i + 1) / n - spare * i / n));
}

void Tabs::settle (HouseButton* on)
{
    const auto place = on != nullptr ? on->bounds() : kf::draw::Rect();
    if (on != nullptr && shown != nullptr && on != shown)
    {
        from = now();
        to = place;
        shown = on;
        slide.jump (0.0f);
        slide.to (1.0f, style::slide);
        return;
    }
    shown = on;
    to = place;   // still on its way: to where the tab is now
    if (! slide.isMoving()) from = to;
}

kf::draw::Rect Tabs::now() const
{
    const float t = slide.now();
    const auto between = [t] (float a, float b) { return a + (b - a) * t; };
    return { between (from.x, to.x), between (from.y, to.y), between (from.w, to.w), between (from.h, to.h) };
}

float Tabs::side (const HouseButton* a, const HouseButton* b) const
{
    return std::find (tabs.begin(), tabs.end(), b) < std::find (tabs.begin(), tabs.end(), a) ? -1.0f : 1.0f;
}

void Tabs::paintGround (Pen& g, bool onSunken) const
{
    if (panel.isLively()) for (auto& r : grounds) drawTabGround (g, r, cornerRadius, onSunken);
}

void Tabs::paintPill (Pen& g) const
{
    if (shown == nullptr || ! panel.isLively()) return;
    std::vector<const kf::ui::Button*> seen;
    for (auto* b : tabs) if (b->isVisible()) seen.push_back (b);
    drawTabPill (g, now().reduced (2.0f), seen, cornerRadius - 1.0f);
}

Page::Page (kf::ui::View& p, std::function<void (float)> f)
    : panel (p), placed (std::move (f)), come (p, 1.0f, [this]
      {
          if (placed) placed (std::round ((1.0f - come.now()) * side * style::arriveFrom * 2.0f) * 0.5f);
          panel.repaint();
      })
{
}

void Page::arrive (float fromSide)
{
    side = fromSide;
    come.jump (0.0f);
    come.to (1.0f, style::arrive);
}

void Page::paintVeil (Pen& g, kf::draw::IntRect area) const
{
    if (come.now() >= 1.0f) return;
    g.setColour (ground.withAlpha (1.0f - come.now()));
    g.fillRect (area);
}

void Passing::take()
{
    taken = false;
    if (! view.isLively() || ! view.isShowing() || ! kf::ui::motionOn()) { drop(); return; }
    const auto b = view.bounds();
    const int w = kf::roundToInt (b.w), h = kf::roundToInt (b.h);
    if (w <= 0 || h <= 0) return;
    was = kf::draw::Image::drawn (w, h, kf::largest (1.0f, view.pixelScale()), [this] (kf::draw::Canvas& g)
    {
        if (behind != nullptr) { g.setColour (*behind); g.fillAll(); }
        view.paint (g);
    });
    taken = true;
}

void Passing::go()
{
    if (! taken) return;
    taken = false;
    left.jump (1.0f);
    left.to (0.0f, style::pass);
    view.repaint();
}

void Passing::drop()
{
    taken = false;
    if (left.now() > 0.0f) { left.jump (0.0f); view.repaint(); }
    was = {};
}

void Passing::paint (kf::draw::Canvas& g)
{
    if (left.now() <= 0.0f || ! was.isValid()) return;
    const auto b = view.bounds();
    g.drawPicture (was.shared(), { 0, 0, (float) kf::roundToInt (b.w), (float) kf::roundToInt (b.h) }, left.now());
}

void Passing::pressed (kf::draw::Point p)
{
    from = p;
    dragging = false;
    take();
}

void Passing::dragged (kf::draw::Point p)
{
    if (dragging || std::hypot (p.x - from.x, p.y - from.y) < 3.0f) return;
    dragging = true;
    drop();
}

void Passing::released()
{
    if (! dragging) take();
    dragging = false;
}

float Cells::value (int which) const
{
    if (const auto at = here.find (which); at != here.end()) return at->second;
    const auto at = gone.find (which);
    return at == gone.end() ? 0.0f : at->second;
}

void Playing::at (const TempoMap& tempo, double tick, bool playing)
{
    if (! playing)
    {
        if (std::exchange (on, false)) left.to (0.0f, { 200 });
        return;
    }
    const double seconds = tempo.secondsAt ((Tick) tick);
    // Begun, or gone somewhere else (a loop, a click on the ruler): a frame is never a second.
    if (! on || tick < now || seconds - tempo.secondsAt ((Tick) now) > 1.0) since = tick;
    on = true;
    left.jump (1.0f);
    now = tick;
    fade = kf::ui::motionOn() ? tick - tempo.ticksAt (seconds - 0.25) : 0.0;
}

float Playing::lit (Tick start, Tick end) const
{
    if (left.now() <= 0.0f || (double) start > now || (double) end <= since) return 0.0f;
    if ((double) end > now) return left.now();
    return fade <= 0.0 ? 0.0f : left.now() * (float) kf::largest (0.0, 1.0 - (now - (double) end) / fade);
}

} // namespace kal::theme
