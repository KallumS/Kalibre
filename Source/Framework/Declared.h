/*
    Declared - a view that says what it holds, in full, each time it's asked, and
    is brought up to date from that: a control is made when it's first said, kept
    while it still is, taken away once it isn't, and only what changed is set,
    moved or drawn again (0209).

        kf::ui::Part shows() override
        {
            return column ({ tick ("Send Clock", s.sendClock, [this] (bool on) { ... }).high (24),
                             when (s.sendClock, choice (ports, port, ...).high (24)) });
        }

    The message thread's. docs/framework/declared.md.
*/

#pragma once

#include "Image.h"
#include "Messages.h"
#include "Ui.h"

#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <typeinfo>
#include <vector>

namespace kf::ui
{

class Declared;
class Part;

// How big a part is, one way: so many points, as big as it says it needs itself (its
// own), or a share of what's left; the last two no bigger than `atMost`.
struct Size
{
    enum class How { unsaid, points, own, rest };
    How how = How::unsaid;
    int points = 0, atMost = std::numeric_limits<int>::max();
};

// What one kind of control is told, its `Told` a plain struct with
//   using Made = the view it makes;
//   static std::unique_ptr<Made> make();
//   static void join (Made&, Link<Told>);             its callbacks, joined up once
//   static void bring (Made&, const Told& now, const Told* before);   set what differs
//   static int width (Made&, const Told& now, int height);        its own width
struct Heard { virtual ~Heard() = default; bool letGo = false; };   // a control taken away calls nothing more

template <typename Told>
class Link
{
public:
    struct Slot : Heard { Told now; };
    Link (Declared& d, std::shared_ptr<Slot> s);
    // Calls what the panel last said to call, then brings the panel up to date. Safe if the
    // panel, or the control, goes away because of it.
    template <typename... Args, typename... Given>
    void tell (std::function<void (Args...)> Told::* handler, Given&&... given) const;
    const Told& now() const { return slot->now; }

private:
    Declared* owner;
    std::weak_ptr<int> alive;
    std::shared_ptr<Slot> slot;
};

// One thing in a panel, and how big: a control, a view the panel keeps itself, a gap, or
// others in a column or a row. Said again each time; it costs only what it says.
class Part
{
public:
    Part() = default;   // nothing: left out

    Part&& high (int points) &&  { tall = { Size::How::points, points }; return std::move (*this); }
    Part&& high (Size s) &&      { tall = s; return std::move (*this); }
    Part&& wide (int points) &&  { broad = { Size::How::points, points }; return std::move (*this); }
    Part&& wide (Size s) &&      { broad = s; return std::move (*this); }
    // As wide as its words need, or what's left beside the others.
    Part&& ownWidth (int atMost = std::numeric_limits<int>::max()) && { broad = { Size::How::own, 0, atMost }; return std::move (*this); }
    Part&& rest (int atMost = std::numeric_limits<int>::max()) &&     { left = true; leftAtMost = atMost; return std::move (*this); }
    // Each of these in a row a share of what's left, by how wide its own words are.
    Part&& shared() &&           { left = byOwn = true; return std::move (*this); }
    // This much smaller than its place on each side.
    Part&& inset (int x, int y) && { insetX = x; insetY = y; return std::move (*this); }
    // Which one it is, whatever's said round it (one per panel): needed where the ones of its
    // kind before it come and go, or it would be taken for one of them.
    Part&& named (std::string n) && { key = std::move (n); return std::move (*this); }

    bool isNothing() const { return what == What::nothing; }

    // For the kinds of control (Told, above).
    struct Said
    {
        struct Kept { std::unique_ptr<View> view; std::shared_ptr<Heard> slot; };
        virtual ~Said() = default;
        virtual const std::type_info& kind() const = 0;
        virtual Kept make (Declared&) const = 0;
        virtual void bring (Kept&) const = 0;
        virtual int width (View&, int height) const = 0;
    };
    template <typename Told> static Part of (Told t);

private:
    friend class Declared;
    friend Part column (std::vector<Part>);
    friend Part row (std::vector<Part>);
    friend Part over (std::vector<Part>);
    friend Part gap (int);
    friend Part held (View&);
    enum class What { nothing, control, held, gap, column, row, over };
    bool isBox() const { return what == What::column || what == What::row || what == What::over; }
    What what = What::nothing;
    std::shared_ptr<const Said> said;
    View* theirs = nullptr;
    std::vector<Part> parts;
    std::string key;
    Size tall, broad;
    bool left = false, byOwn = false;
    int leftAtMost = std::numeric_limits<int>::max(), insetX = 0, insetY = 0;
};

Part column (std::vector<Part>);   // one under another
Part row (std::vector<Part>);      // side by side
Part over (std::vector<Part>);     // each in the same place, the last in front
Part gap (int points);             // along the way it's in
// A view the panel keeps itself (a list, something drawn): placed and shown while it's said,
// hidden when it isn't, and still the panel's.
Part held (View&);
inline Part when (bool so, Part p) { return so ? std::move (p) : Part(); }

class Declared : public View, private AsyncUpdater
{
public:
    Declared();
    ~Declared() override;

    // Asks what it shows and brings itself up to date: at once, and once more if it's asked
    // again while it does. Called after every handler; call it when what it shows changed
    // some other way, and once at the end of the panel's constructor.
    void update();
    void resized() override { if (begun) update(); }
    void themeChanged() override { if (begun) update(); }

    // The height its parts ask for (those with a share of what's left count nothing), as
    // last brought up to date.
    int heightAsked() const { return asked; }
    // And the width, the same way.
    int widthAsked() const { return askedWide; }
    // The control said by this name, or nullptr.
    View* find (const std::string& name) const;
    template <typename V> V* findAs (const std::string& name) const { return dynamic_cast<V*> (find (name)); }

protected:
    virtual Part shows() = 0;
    // The room it's laid out in: all of it, unless told.
    virtual draw::IntRect room() const { return { 0, 0, getWidth(), getHeight() }; }

private:
    template <typename> friend class Link;
    struct Child
    {
        const std::type_info* kind = nullptr;   // none: held
        Part::Said::Kept kept;
        View* view = nullptr;
        bool seen = false;
    };
    void bringUp();
    void letGo (Child&);
    bool has (const View*) const;
    void bring (Part&, const std::string& path, int number, View*& before);
    void lay (Part&, draw::IntRect);
    int size (Part&, bool down, int across, int room);
    void handleAsyncUpdate() override { gone.clear(); }
    std::map<std::string, Child> kids;
    std::map<const Part*, View*> viewOf;   // while it's being brought up to date
    std::vector<Part::Said::Kept> gone;    // let go of a message later: one may be what was clicked
    std::shared_ptr<int> alive = std::make_shared<int> (0);
    int askedWide = 0, asked = 0;
    bool begun = false, busy = false, again = false;
};

//==============================================================================
template <typename Told>
Link<Told>::Link (Declared& d, std::shared_ptr<Slot> s) : owner (&d), alive (d.alive), slot (std::move (s)) {}

template <typename Told>
template <typename... Args, typename... Given>
void Link<Told>::tell (std::function<void (Args...)> Told::* handler, Given&&... given) const
{
    if (slot->letGo) return;
    // Copies: what's called may change what's said, or take the control away.
    const auto call = slot->now.*handler;
    const auto there = alive;
    auto* panel = owner;
    if (call) call (std::forward<Given> (given)...);
    if (! there.expired()) panel->update();
}

template <typename Told>
Part Part::of (Told t)
{
    struct SaidThis : Said
    {
        explicit SaidThis (Told n) : now (std::move (n)) {}
        using Slot = typename Link<Told>::Slot;
        const std::type_info& kind() const override { return typeid (Told); }
        Kept make (Declared& d) const override
        {
            auto slot = std::make_shared<Slot>();
            slot->now = now;
            auto v = Told::make();
            Told::join (*v, Link<Told> (d, slot));
            Told::bring (*v, now, nullptr);
            return { std::move (v), slot };
        }
        void bring (Kept& k) const override
        {
            auto& slot = static_cast<Slot&> (*k.slot);
            const Told before = std::move (slot.now);
            slot.now = now;
            Told::bring (static_cast<typename Told::Made&> (*k.view), now, &before);
        }
        int width (View& v, int height) const override { return Told::width (static_cast<typename Told::Made&> (v), now, height); }
        Told now;
    };
    Part p;
    p.what = What::control;
    p.said = std::make_shared<const SaidThis> (std::move (t));
    return p;
}

} // namespace kf::ui
