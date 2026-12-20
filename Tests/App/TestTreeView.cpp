// Kalibre's own tree (kf::ui::TreeView, 0199 layer 7, piece 6, step 4b) against JUCE's
// TreeView, whose rules it ports: the same items in each, the same steps taken on each
// (clicks on a group's open button and on its rows, double-clicks, every key it takes,
// scrolled, opened by default or not, its root hidden, its open buttons hidden, another
// indent, an item added and one removed), and after each the same rows made and placed,
// the same one chosen, the same groups open, the same row numbers and places.

#include "Check.h"
#include "KeptUi.h"   // JUCE's answers kept (0199 layer 7, piece 8, step c)
#include "Messages.h"
#include "TheLook.h"
#include "TreeView.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace
{
void pump (int ms) { kf::messages::runDispatchLoopUntil (ms); }

// What the items are: a name, a height, whether it's a group, whether it can be chosen.
struct Shape
{
    std::string name;
    int height = 20;
    bool group = false, choosable = true;
    std::vector<Shape> inside;
};

const Shape shape {
    "root", 20, true, true, {
        { "a", 20, true, true, { { "a1" }, { "a2", 30 }, { "a3", 20, true, true, { { "a3x" }, { "a3y" } } } } },
        { "b", 24 },
        { "c", 20, false, false },
        { "d", 20, true, true, { { "d1" }, { "d2" }, { "d3" }, { "d4" }, { "d5" } } },
        { "e", 30, true, true, {} },
        { "f" },
        { "g", 20, true, true, { { "g1" }, { "g2", 40 } } },
        { "h" },
    }
};

#if KALIBRE_TESTS_ASK_JUCE
struct JuceItem final : juce::TreeViewItem
{
    explicit JuceItem (const Shape& s) : shape (s) { for (auto& i : s.inside) addSubItem (new JuceItem (i)); }
    bool mightContainSubItems() override { return shape.group; }
    int getItemHeight() const override { return shape.height; }
    bool canBeSelected() const override { return shape.choosable; }
    juce::String getUniqueName() const override { return shape.name; }
    Shape shape;
};
#endif

struct OwnItem final : kf::ui::TreeViewItem
{
    explicit OwnItem (const Shape& s) : shape (s) { for (auto& i : s.inside) addSubItem (new OwnItem (i)); }
    bool mightContainSubItems() override { return shape.group; }
    int getItemHeight() const override { return shape.height; }
    bool canBeSelected() const override { return shape.choosable; }
    Shape shape;
};

std::string rect (int x, int y, int w, int h)
{
    return std::to_string (x) + "," + std::to_string (y) + " " + std::to_string (w) + "x" + std::to_string (h);
}

// Each side's steps and what's seen after each.
struct Side
{
    std::function<void()> pumpUntilStill;
    std::vector<std::string> log;
};

template <typename Tree, typename Item>
void every (Tree& tree, std::function<void (Item&)> f)
{
    std::function<void (Item&)> walk = [&] (Item& i)
    {
        f (i);
        for (int k = 0; k < i.getNumSubItems(); ++k) walk (*static_cast<Item*> (i.getSubItem (k)));
    };
    if (auto* r = tree.getRootItem()) walk (*static_cast<Item*> (r));
}

#if KALIBRE_TESTS_ASK_JUCE
std::string seenJuce (juce::TreeView& tree)
{
    std::string out;
    auto* content = tree.getViewport()->getViewedComponent();
    out += "content " + rect (content->getX(), content->getY(), content->getWidth(), content->getHeight());
    out += " view " + std::to_string (tree.getViewport()->getViewPositionX()) + "," + std::to_string (tree.getViewport()->getViewPositionY());
    out += " rows " + std::to_string (tree.getNumRowsInTree());
    out += " chosen " + std::to_string (tree.getNumSelectedItems()) + (tree.getSelectedItem (0) != nullptr ? " " + tree.getSelectedItem (0)->getUniqueName().toStdString() : std::string());
    every<juce::TreeView, juce::TreeViewItem> (tree, [&] (juce::TreeViewItem& i)
    {
        auto& item = static_cast<JuceItem&> (i);
        const auto p = item.getItemPosition (false), q = item.getItemPosition (true);
        out += "\n  " + item.shape.name + (item.isOpen() ? " open" : "") + (item.isSelected() ? " chosen" : "") + " row " + std::to_string (item.getRowNumberInTree())
             + " at " + rect (p.getX(), p.getY(), p.getWidth(), p.getHeight()) + " seen " + rect (q.getX(), q.getY(), q.getWidth(), q.getHeight());
        if (auto* c = tree.getItemComponent (&item)) out += " made " + rect (c->getX(), c->getY(), c->getWidth(), c->getHeight());
    });
    return out;
}
#endif

std::string seenOwn (kf::ui::TreeView& tree)
{
    std::string out;
    auto* content = tree.getViewport()->getViewedComponent();
    out += "content " + rect ((int) content->bounds().x, (int) content->bounds().y, content->getWidth(), content->getHeight());
    out += " view " + std::to_string (tree.getViewport()->getViewPositionX()) + "," + std::to_string (tree.getViewport()->getViewPositionY());
    out += " rows " + std::to_string (tree.getNumRowsInTree());
    out += " chosen " + std::to_string (tree.getNumSelectedItems()) + (tree.getSelectedItem (0) != nullptr ? " " + static_cast<OwnItem*> (tree.getSelectedItem (0))->shape.name : std::string());
    every<kf::ui::TreeView, kf::ui::TreeViewItem> (tree, [&] (kf::ui::TreeViewItem& i)
    {
        auto& item = static_cast<OwnItem&> (i);
        const auto p = item.getItemPosition (false), q = item.getItemPosition (true);
        out += "\n  " + item.shape.name + (item.isOpen() ? " open" : "") + (item.isSelected() ? " chosen" : "") + " row " + std::to_string (item.getRowNumberInTree())
             + " at " + rect (p.x, p.y, p.w, p.h) + " seen " + rect (q.x, q.y, q.w, q.h);
        if (auto* c = tree.getItemComponent (&item)) out += " made " + rect ((int) c->bounds().x, (int) c->bounds().y, c->getWidth(), c->getHeight());
    });
    return out;
}

// The steps, as either side takes them.
enum class Step { openAll, click, doubleClick, key, scroll, openByDefault, hideRoot, hideButtons, indent, narrower, add, removeOne };
struct Do
{
    Step step;
    int a = 0, b = 0;
    std::string what;
};

const std::vector<Do>& steps()
{
    static const std::vector<Do> all = [] {
        std::vector<Do> s;
        // Clicks across the rows: in the indent (open buttons, and left of them), and on the rows.
        // (each edge of an open button: the indent's 20, a row one level in starting at 40)
        for (int y : { 10, 30, 50, 75, 95 })
            for (int x : { 0, 3, 15, 19, 20, 21, 30, 39, 40, 50 })
                s.push_back ({ Step::click, x, y, "click " + std::to_string (x) + "," + std::to_string (y) });
        // Every group opened, then clicks on the rows deeper in.
        s.push_back ({ Step::openAll, 0, 0, "every group opened" });
        for (int y : { 50, 75, 95, 110 })
            for (int x : { 39, 40, 45, 59, 60, 61, 80 })
                s.push_back ({ Step::click, x, y, "click " + std::to_string (x) + "," + std::to_string (y) });
        s.push_back ({ Step::openAll, 0, 0, "every group opened" });
        s.push_back ({ Step::doubleClick, 60, 10, "double-click 60,10" });
        s.push_back ({ Step::doubleClick, 60, 30, "double-click 60,30" });
        s.push_back ({ Step::doubleClick, 10, 30, "double-click 10,30" });
        s.push_back ({ Step::openAll, 0, 0, "every group opened" });
        const std::vector<std::pair<int, std::string>> keys {
            { 0, "down" }, { 0, "down" }, { 2, "right" }, { 2, "right" }, { 0, "down" }, { 3, "left" }, { 3, "left" }, { 3, "left" },
            { 1, "up" }, { 4, "home" }, { 5, "end" }, { 6, "page up" }, { 7, "page down" }, { 6, "page up" }, { 8, "return" }, { 8, "return" },
            { 0, "down" }, { 0, "down" }, { 0, "down" }, { 2, "right" }, { 8, "return" }, { 1, "up" }, { 1, "up" }, { 9, "x" },
            { 5, "end" }, { 4, "home" }, { 7, "page down" }, { 7, "page down" }, { 4, "home" },
        };
        for (auto& [k, name] : keys) s.push_back ({ Step::key, k, 0, "key " + name });
        s.push_back ({ Step::scroll, 0, 60, "scrolled to 60" });
        for (int x : { 15, 35 }) s.push_back ({ Step::click, x, 70, "click " + std::to_string (x) + ",70 (scrolled)" });
        s.push_back ({ Step::scroll, 0, 0, "scrolled to the top" });
        s.push_back ({ Step::openByDefault, 1, 0, "open by default" });
        s.push_back ({ Step::hideRoot, 1, 0, "root hidden" });
        s.push_back ({ Step::click, 5, 10, "click 5,10" });
        s.push_back ({ Step::hideButtons, 1, 0, "open buttons hidden" });
        s.push_back ({ Step::click, 5, 30, "click 5,30" });
        s.push_back ({ Step::hideButtons, 0, 0, "open buttons shown" });
        s.push_back ({ Step::indent, 33, 0, "indent 33" });
        s.push_back ({ Step::narrower, 140, 90, "made 140 by 90" });
        s.push_back ({ Step::key, 7, 0, "key page down" });
        s.push_back ({ Step::add, 0, 0, "an item added to the root" });
        s.push_back ({ Step::removeOne, 0, 0, "the first item removed" });
        s.push_back ({ Step::openByDefault, 0, 0, "closed by default" });
        return s;
    }();
    return all;
}

#if KALIBRE_TESTS_ASK_JUCE
std::vector<std::string> runJuce()
{
    std::vector<std::string> log;
    juce::TreeView tree;
    tree.setSize (200, 120);
    auto root = std::make_unique<JuceItem> (shape);
    tree.setRootItem (root.get());
    pump (50);
    log.push_back ("made: " + seenJuce (tree));
    auto* content = tree.getViewport()->getViewedComponent();
    auto source = juce::Desktop::getInstance().getMainMouseSource();
    auto event = [&] (int x, int y, int clicks)
    {
        const juce::Point<float> at ((float) x, (float) y);
        return juce::MouseEvent (source, at, {}, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                 content, content, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), clicks, false);
    };
    const int keyCodes[] { juce::KeyPress::downKey, juce::KeyPress::upKey, juce::KeyPress::rightKey, juce::KeyPress::leftKey, juce::KeyPress::homeKey,
                           juce::KeyPress::endKey, juce::KeyPress::pageUpKey, juce::KeyPress::pageDownKey, juce::KeyPress::returnKey, 'X' };
    for (auto& s : steps())
    {
        std::string told;
        switch (s.step)
        {
            case Step::openAll: every<juce::TreeView, juce::TreeViewItem> (tree, [] (juce::TreeViewItem& i) { if (i.mightContainSubItems()) i.setOpen (true); }); break;
            case Step::click:
            {
                // In the content's own place (scrolled): where the tree's point is.
                const auto at = content->getLocalPoint (&tree, juce::Point<int> (s.a, s.b));
                static_cast<juce::Component*> (content)->mouseDown (event (at.x, at.y, 1));
                static_cast<juce::Component*> (content)->mouseUp (event (at.x, at.y, 1));
                break;
            }
            case Step::doubleClick:
            {
                const auto at = content->getLocalPoint (&tree, juce::Point<int> (s.a, s.b));
                static_cast<juce::Component*> (content)->mouseDoubleClick (event (at.x, at.y, 2));
                break;
            }
            case Step::key:
            {
                const auto took = tree.keyPressed (juce::KeyPress (keyCodes[s.a]));
                told = took ? " (taken)" : " (not taken)";
                break;
            }
            case Step::scroll: tree.getViewport()->setViewPosition (s.a, s.b); break;
            case Step::openByDefault: tree.setDefaultOpenness (s.a != 0); break;
            case Step::hideRoot: tree.setRootItemVisible (s.a == 0); break;
            case Step::hideButtons: tree.setOpenCloseButtonsVisible (s.a == 0); break;
            case Step::indent: tree.setIndentSize (s.a); break;
            case Step::narrower: tree.setSize (s.a, s.b); break;
            case Step::add: root->addSubItem (new JuceItem ({ "new", 26, true, true, { { "new1" } } }), 2); break;
            case Step::removeOne: root->removeSubItem (0); break;
        }
        pump (40);
        log.push_back (s.what + told + ": " + seenJuce (tree));
    }
    tree.setRootItem (nullptr);
    return log;
}
#endif

std::vector<std::string> runOwn()
{
    std::vector<std::string> log;
    kf::ui::TreeView tree;
    tree.setSize (200, 120);
    auto root = std::make_unique<OwnItem> (shape);
    tree.setRootItem (root.get());
    pump (50);
    log.push_back ("made: " + seenOwn (tree));
    auto* content = tree.getViewport()->getViewedComponent();
    // A point in the tree, in the content's own place (the viewport's at 0,0 in the tree).
    auto inContent = [&] (int x, int y) { return kf::draw::Point { (float) x - content->bounds().x, (float) y - content->bounds().y }; };
    auto mouse = [&] (kf::draw::Point at, int clicks)
    {
        kf::ui::Mouse m;
        m.position = at;
        m.downPosition = at;
        m.clicks = clicks;
        return m;
    };
    const int keyCodes[] { kf::ui::Key::down, kf::ui::Key::up, kf::ui::Key::right, kf::ui::Key::left, kf::ui::Key::home,
                           kf::ui::Key::end, kf::ui::Key::pageUp, kf::ui::Key::pageDown, kf::ui::Key::enter, 'X' };
    for (auto& s : steps())
    {
        std::string told;
        switch (s.step)
        {
            case Step::openAll: every<kf::ui::TreeView, kf::ui::TreeViewItem> (tree, [] (kf::ui::TreeViewItem& i) { if (i.mightContainSubItems()) i.setOpen (true); }); break;
            case Step::click:
                content->mouseDown (mouse (inContent (s.a, s.b), 1));
                content->mouseUp (mouse (inContent (s.a, s.b), 1));
                break;
            case Step::doubleClick: content->mouseDoubleClick (mouse (inContent (s.a, s.b), 2)); break;
            case Step::key:
            {
                const auto took = tree.keyPressed (kf::ui::Key (keyCodes[s.a]));
                told = took ? " (taken)" : " (not taken)";
                break;
            }
            case Step::scroll: tree.getViewport()->setViewPosition (s.a, s.b); break;
            case Step::openByDefault: tree.setDefaultOpenness (s.a != 0); break;
            case Step::hideRoot: tree.setRootItemVisible (s.a == 0); break;
            case Step::hideButtons: tree.setOpenCloseButtonsVisible (s.a == 0); break;
            case Step::indent: tree.setIndentSize (s.a); break;
            case Step::narrower: tree.setSize (s.a, s.b); break;
            case Step::add: root->addSubItem (new OwnItem ({ "new", 26, true, true, { { "new1" } } }), 2); break;
            case Step::removeOne: root->removeSubItem (0); break;
        }
        pump (40);
        log.push_back (s.what + told + ": " + seenOwn (tree));
    }
    tree.setRootItem (nullptr);
    return log;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6): Kalibre's own tree is JUCE's TreeView: its rows made and placed, opened and closed by clicks, chosen by clicks and keys, scrolled, its root and open buttons hidden, another indent, items added and removed")
{
    kal::testing::TheLook look;
    // Each step's lines (what's seen after it: the content, the view, and each item).
    auto lines = [] (const std::vector<std::string>& log)
    {
        std::vector<std::string> out;
        for (auto& entry : log)
            for (size_t from = 0;;)
            {
                const auto to = entry.find ('\n', from);
                out.push_back (entry.substr (from, to - from));
                if (to == std::string::npos) break;
                from = to + 1;
            }
        return out;
    };
    std::vector<std::string> theirs;
   #if KALIBRE_TESTS_ASK_JUCE
    theirs = lines (runJuce());
   #endif
    const auto mine = lines (runOwn());
    std::printf ("  %d lines\n", (int) mine.size());
    CHECK_EQ (kal::testing::keptUi::linesApart ("tree/steps", mine, theirs), 0);
}
