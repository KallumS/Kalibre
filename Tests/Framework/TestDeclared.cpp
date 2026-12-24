// kf::ui::Declared (0209): a panel says what it holds, and is brought up to date
// from that: made, kept, moved, taken away, and nothing touched that hasn't changed.

#include "Check.h"
#include "Declared.h"

#include <chrono>

using namespace kf;
using namespace kf::ui;

namespace
{
// A control that counts what's done to it.
struct Counted : View
{
    Counted() { ++alive; ++made; }
    ~Counted() override { --alive; }
    int sets = 0, value = 0;
    std::function<void (int)> onChange;
    void use (int v) { value = v; if (onChange) onChange (v); }
    static inline int alive = 0, made = 0;
};
struct Knob
{
    int value = 0;
    std::function<void (int)> onChange;
    std::function<void()> onDone;
    using Made = Counted;
    static std::unique_ptr<Made> make() { return std::make_unique<Made>(); }
    static void join (Made& v, Link<Knob> link) { v.onChange = [link] (int n) { link.tell (&Knob::onChange, n); }; }
    static void bring (Made& v, const Knob& now, const Knob* before)
    {
        if (before == nullptr || before->value != now.value) ++v.sets;
        v.value = now.value;
    }
    static int width (Made&, const Knob& now, int height) { return height + now.value; }
};
struct Other : Knob
{
    static void join (Made&, Link<Other>) {}
    static void bring (Made&, const Other&, const Other*) {}
    static int width (Made&, const Other&, int) { return 5; }
};
Part knob (int v, std::function<void (int)> f = {}) { return Part::of (Knob { v, std::move (f), {} }); }

struct Panel : Declared
{
    std::function<Part()> says;
    int asked = 0;
    Part shows() override { ++asked; return says(); }
    std::string where (const std::string& name) const
    {
        auto* v = find (name);
        if (v == nullptr) return "none";
        const auto b = v->bounds();
        return std::to_string ((int) b.x) + "," + std::to_string ((int) b.y) + " " + std::to_string ((int) b.w) + "x" + std::to_string ((int) b.h);
    }
};
}

TEST ("declared (0209): what's said is laid out in columns and rows: so many points, its own width, what's left, gaps, a little smaller on each side")
{
    Panel p;
    View list;
    p.setBounds (0, 0, 200, 300);
    p.says = [&]
    {
        return column ({ knob (0).named ("top").high (20).inset (0, 2),
                         gap (10),
                         row ({ knob (0).named ("label").wide (70), knob (0).named ("rest").rest().inset (3, 2) }).high (24),
                         row ({ knob (6).named ("own").ownWidth(), gap (4), knob (100).named ("squeezed").ownWidth (50), Part(), knob (0).named ("most").rest (60) }).high (24),
                         held (list).named ("list").rest(),
                         knob (0).named ("narrow").high (28).wide (40) });
    };
    p.update();
    CHECK_EQ (p.where ("top"), std::string ("0,2 200x16"));
    CHECK_EQ (p.where ("label"), std::string ("0,30 70x24"));
    CHECK_EQ (p.where ("rest"), std::string ("73,32 124x20"));
    CHECK_EQ (p.where ("own"), std::string ("0,54 30x24"));
    CHECK_EQ (p.where ("squeezed"), std::string ("34,54 50x24"));
    CHECK_EQ (p.where ("most"), std::string ("84,54 60x24"));
    CHECK_EQ (p.where ("list"), std::string ("0,78 200x194"));
    CHECK_EQ (p.where ("narrow"), std::string ("0,272 40x28"));
    CHECK_EQ (p.heightAsked(), 20 + 10 + 24 + 24 + 28);
    // Another size: laid out again, nothing made again.
    const int made = Counted::made;
    p.setBounds (0, 0, 100, 200);
    CHECK_EQ (p.where ("list"), std::string ("0,78 100x94"));
    CHECK_EQ (Counted::made, made);
    // Too small: nothing's less than nothing.
    p.setBounds (0, 0, 30, 40);
    for (auto* v : p.children()) CHECK ((v->bounds().w >= 0 && v->bounds().h >= 0));
    p.says = [] { return Part(); };
    p.update();
    CHECK (p.children().size() == 1 && ! list.isVisible());   // its own stays, hidden
    // Shared out by what each wants (10, 20 and 30 of 124); and one over another.
    p.setBounds (0, 0, 130, 100);
    p.says = []
    {
        return over ({ knob (0).named ("under"),
                       column ({ row ({ knob (0).named ("a").shared(), gap (3), knob (10).named ("b").shared(), gap (3), knob (20).named ("c").shared() }).high (10) }).inset (0, 5) });
    };
    p.update();
    CHECK_EQ (p.where ("under"), std::string ("0,0 130x100"));
    CHECK_EQ (p.where ("a"), std::string ("0,5 20x10"));
    CHECK_EQ (p.where ("b"), std::string ("23,5 41x10"));
    CHECK_EQ (p.where ("c"), std::string ("67,5 63x10"));
}

TEST ("declared (0209): a control is kept while it's said, set only when what's said of it changed, made and taken away as it comes and goes, and in order")
{
    messages::becomeMessageThread();
    const int before = Counted::alive;
    {
        Panel p;
        p.setBounds (0, 0, 100, 100);
        int value = 1;
        bool extra = false;
        p.says = [&] { return column ({ knob (value).high (10), when (extra, knob (7).named ("extra").high (10)), knob (3).named ("last").high (10) }); };
        p.update();
        auto* first = dynamic_cast<Counted*> (p.children()[0]);
        auto* last = p.findAs<Counted> ("last");
        CHECK ((first != nullptr && last != nullptr && p.children().size() == 2));
        CHECK (first->sets == 1);
        p.update();
        CHECK (first->sets == 1 && last->sets == 1);   // the same said: nothing set
        value = 2;
        p.update();
        CHECK (first->sets == 2 && first->value == 2 && last->sets == 1);
        extra = true;
        p.update();
        CHECK (p.children().size() == 3 && p.children()[0] == first && p.children()[2] == last);   // between them, for Tab
        CHECK_EQ (p.where ("last"), std::string ("0,20 100x10"));
        extra = false;
        p.update();
        CHECK (p.children().size() == 2 && p.find ("extra") == nullptr);
        CHECK_EQ (p.where ("last"), std::string ("0,10 100x10"));
        // Another order: moved, not made again.
        p.says = [&] { return column ({ knob (3).named ("last").high (10), knob (9).named ("new").high (10) }); };
        p.update();
        CHECK (p.children()[0] == last && p.children().size() == 2);
        p.says = [&] { return column ({ knob (9).named ("new").high (10), knob (3).named ("last").high (10) }); };
        p.update();
        CHECK (p.children()[1] == last);
        // The same name for another kind: another control.
        p.says = [&] { return column ({ Part::of (Other {}).named ("last").high (10) }); };
        p.update();
        CHECK (p.children().size() == 1 && p.children()[0] != last);
        messages::runDispatchLoopUntil (30);
        CHECK_EQ (Counted::alive - before, 1);   // those let go of are gone
    }
    CHECK_EQ (Counted::alive, before);
}

TEST ("declared (0209): using a control calls what was last said and brings the panel up to date; one that takes itself, or the panel, away is safe")
{
    messages::becomeMessageThread();
    auto p = std::make_unique<Panel>();
    p->setBounds (0, 0, 100, 100);
    int value = 1, step = 1;
    // What's called keeps the value of `step` it was said with: the newest is what's called.
    p->says = [&]
    {
        const int by = step;
        return column ({ when (value < 10, knob (value, [&value, by] (int) { value += by; }).named ("it").high (10)) });
    };
    p->update();
    auto* it = p->findAs<Counted> ("it");
    it->use (0);
    CHECK (value == 2 && it->value == 2);   // up to date without being asked
    step = 100;
    p->update();
    it->use (0);
    CHECK (value == 102);
    CHECK (p->find ("it") == nullptr && it->parent() == nullptr);
    CHECK_EQ (it->value, 0);          // still there to finish its own click in
    it->use (0);
    CHECK_EQ (value, 102);            // and calls nothing more
    messages::runDispatchLoopUntil (30);
    // The panel itself.
    p->says = [&] { return knob (1, [&] (int) { p.reset(); }).named ("it"); };
    p->update();
    p->findAs<Counted> ("it")->onChange = [f = p->findAs<Counted> ("it")->onChange] (int n) { const auto call = f; call (n); };
    const auto use = p->findAs<Counted> ("it")->onChange;
    use (0);
    CHECK (p == nullptr);
}

TEST ("declared (0209): asked to update while it does, it does so once more, not for ever; a view of the panel's own is shown while it's said and hidden after")
{
    Panel p;
    View mine;
    p.setBounds (0, 0, 100, 100);
    bool shown = true;
    p.says = [&] { p.update(); return column ({ when (shown, held (mine).high (10)), knob (1).high (10) }); };
    p.update();
    CHECK (p.asked >= 2 && p.asked < 10);
    CHECK (mine.parent() == &p && mine.isVisible());
    shown = false;
    p.update();
    CHECK (mine.parent() == &p && ! mine.isVisible());
    // Gone altogether, the panel's told nothing and minds nothing.
    p.says = [] { return knob (1).high (10); };
    {
        View brief;
        p.says = [&] { return held (brief); };
        p.update();
        CHECK (brief.isVisible());
        p.says = [] { return knob (1).high (10); };
    }
    p.update();
    p.update();
    CHECK (p.children().size() == 2);
}

TEST ("declared (0209): how long a panel of two hundred controls takes, nothing changed")
{
    Panel p;
    p.setBounds (0, 0, 400, 5000);
    p.says = []
    {
        std::vector<Part> all;
        for (int i = 0; i < 100; ++i) all.push_back (row ({ knob (i).wide (70), knob (i).rest() }).high (24));
        return column (std::move (all));
    };
    p.update();
    const auto from = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) p.update();
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - from).count() / 20;
    std::printf ("    %.2f ms\n", ms);
    CHECK (ms < 16);   // a frame, in a debug build on a busy machine
}
