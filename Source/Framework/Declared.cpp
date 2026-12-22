#include "Declared.h"

#include <algorithm>
#include <cassert>

namespace kf::ui
{

Part column (std::vector<Part> parts) { Part p; p.what = Part::What::column; p.parts = std::move (parts); return p; }
Part row (std::vector<Part> parts)    { Part p; p.what = Part::What::row; p.parts = std::move (parts); return p; }
Part over (std::vector<Part> parts)   { Part p; p.what = Part::What::over; p.parts = std::move (parts); return p; }
Part gap (int points)
{
    Part p;
    p.what = Part::What::gap;
    p.tall = p.broad = { Size::How::points, points };
    return p;
}
Part held (View& v) { Part p; p.what = Part::What::held; p.theirs = &v; return p; }

Declared::Declared() = default;
Declared::~Declared()
{
    cancelPendingUpdate();
    alive.reset();
}

View* Declared::find (const std::string& name) const
{
    const auto it = kids.find (name);
    return it != kids.end() ? it->second.view : nullptr;
}

void Declared::update()
{
    begun = true;
    if (busy) { again = true; return; }
    busy = true;
    // Asked again by what it set (a list telling of its rows): once more, not for ever.
    for (int i = 0; i < 4; ++i)
    {
        again = false;
        bringUp();
        if (! again) break;
    }
    busy = false;
}

void Declared::bringUp()
{
    auto all = shows();
    for (auto& [name, k] : kids) k.seen = false;
    viewOf.clear();
    View* before = nullptr;
    bring (all, {}, 0, before);
    for (auto it = kids.begin(); it != kids.end();)
    {
        auto& k = it->second;
        if (k.seen) { ++it; continue; }
        // One of the panel's own stays in it, hidden (unless the panel's let it go itself).
        if (k.kind == nullptr && has (k.view)) { k.view->setVisible (false); ++it; continue; }
        if (k.kind != nullptr) letGo (k);
        it = kids.erase (it);
    }
    asked = size (all, true, room().getWidth(), 0);
    askedWide = size (all, false, room().getHeight(), 0);
    lay (all, room());
    viewOf.clear();
}

bool Declared::has (const View* v) const { const auto& now = children(); return std::find (now.begin(), now.end(), v) != now.end(); }

// Out of the panel now; a control of its own gone a message later, as it may be what's calling.
void Declared::letGo (Child& k)
{
    remove (*k.view);
    k.kept.slot->letGo = true;
    gone.push_back (std::move (k.kept));
    triggerAsyncUpdate();
}

// Each control found by its name, or by its place among its parent's; made if it's new,
// told what's said, and put in front of the one before it, so Tab goes through them in order.
void Declared::bring (Part& p, const std::string& path, int number, View*& before)
{
    using What = Part::What;
    if (p.isBox())
    {
        const auto here = p.key.empty() ? path + "/" + std::to_string (number) : p.key;
        std::map<std::string, int> count;
        for (auto& c : p.parts)
        {
            if (c.isNothing() || c.what == What::gap) continue;
            const auto kind = c.said != nullptr ? std::string (c.said->kind().name()) : c.what == What::held ? "held" : "box";
            bring (c, here + "/" + kind, count[kind]++, before);
        }
        return;
    }
    if (p.what != What::control && p.what != What::held) return;
    // One of the panel's own is always the same one, wherever it's said.
    auto name = ! p.key.empty() ? p.key : p.theirs != nullptr ? "held " + std::to_string ((std::uintptr_t) p.theirs) : path + "/" + std::to_string (number);
    auto* k = &kids[name];
    assert (! k->seen);   // two said by one name
    while (k->seen) { name += "'"; k = &kids[name]; }
    k->seen = true;
    const auto* kind = p.said != nullptr ? &p.said->kind() : nullptr;
    const bool same = k->view != nullptr && (kind == nullptr ? k->kind == nullptr && k->view == p.theirs
                                                             : k->kind != nullptr && *k->kind == *kind);
    if (! same)
    {
        if (k->kind != nullptr) letGo (*k);
        else if (k->view != nullptr && has (k->view)) k->view->setVisible (false);
        k->kind = kind;
        k->kept = kind != nullptr ? p.said->make (*this) : Part::Said::Kept();
        k->view = kind != nullptr ? k->kept.view.get() : p.theirs;
    }
    else if (kind != nullptr) p.said->bring (k->kept);
    auto* v = k->view;
    viewOf[&p] = v;
    const auto& now = children();
    const auto at = [&] (const View* w) { return (int) (std::find (now.begin(), now.end(), w) - now.begin()); };
    // The first goes where the panel's controls begin: after any children it adds itself.
    int after = 0;
    if (before != nullptr) after = at (before) + 1;
    else
        for (after = (int) now.size(); auto& [n, other] : kids)
            if (other.view != nullptr && has (other.view)) after = std::min (after, at (other.view));
    if (v->parent() != this) { v->setVisible (true); add (*v, after); }
    else if (before != nullptr && at (v) < after)
    {
        remove (*v);
        add (*v, at (before) + 1);
    }
    v->setVisible (true);
    before = v;
}

// How big it is, down or across, given the other way's room and what's left this way.
int Declared::size (Part& p, bool down, int across, int left)
{
    using How = Size::How;
    const auto& s = down ? p.tall : p.broad;
    if (s.how == How::points) return s.points;
    if (s.how == How::own && ! down && p.said != nullptr)
        return std::min (s.atMost, p.said->width (*viewOf[&p], across - 2 * p.insetY) + 2 * p.insetX);
    if (s.how == How::rest) return std::min (s.atMost, left);
    // Unsaid: what's in it, one after another or the biggest.
    if (! p.isBox()) return 0;
    const bool along = down == (p.what == Part::What::column);
    int all = 0;
    for (auto& c : p.parts)
    {
        if (c.isNothing() || c.left) continue;
        if (c.what == Part::What::gap && ! along) continue;
        const int n = size (c, down, across, left);
        all = along ? all + n : std::max (all, n);
    }
    return all + 2 * (down ? p.insetY : p.insetX);
}

void Declared::lay (Part& p, draw::IntRect r)
{
    using What = Part::What;
    r = r.reduced (p.insetX, p.insetY);
    if (p.what == What::control || p.what == What::held)
    {
        if (auto it = viewOf.find (&p); it != viewOf.end()) it->second->setBounds (r.toFloat());
        return;
    }
    if (! p.isBox()) return;
    if (p.what == What::over)
    {
        for (auto& c : p.parts) lay (c, r);
        return;
    }
    const bool down = p.what == What::column;
    const int across = down ? r.getWidth() : r.getHeight();
    int left = down ? r.getHeight() : r.getWidth(), sharers = 0;
    for (auto& c : p.parts)
    {
        if (c.isNothing()) continue;
        if (c.left) ++sharers; else left -= size (c, down, across, std::max (0, left));
    }
    left = std::max (0, left);
    // Shared by their own widths: what each wants, and all of them.
    const auto own = [&] (Part& c) { return c.said != nullptr ? c.said->width (*viewOf[&c], across - 2 * c.insetY) + 2 * c.insetX : 0; };
    int wanted = 0;
    const int room = left;
    for (auto& c : p.parts) if (c.byOwn && ! down) wanted += own (c);
    for (auto& c : p.parts)
    {
        if (c.isNothing()) continue;
        int n = 0;
        if (c.left)
        {
            const int share = c.byOwn && ! down && sharers > 1 ? std::min (left, own (c) * room / std::max (1, wanted)) : left / sharers;
            --sharers;
            left -= share;
            n = std::min (share, c.leftAtMost);
        }
        else n = size (c, down, across, down ? r.getHeight() : r.getWidth());
        auto place = down ? r.removeFromTop (n) : r.removeFromLeft (n);
        // Across, all the room unless it's said.
        const auto& other = down ? c.broad : c.tall;
        if (other.how != Size::How::unsaid)
        {
            const int m = std::min (across, size (c, ! down, down ? place.getHeight() : place.getWidth(), across));
            place = down ? place.withWidth (m) : place.withHeight (m);
        }
        lay (c, place);
    }
}

} // namespace kf::ui
