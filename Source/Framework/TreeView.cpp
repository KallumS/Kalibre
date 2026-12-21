// TreeView: rows in groups that open and close, on Kalibre's own views (TreeView.h says
// what it does and what it leaves out).

#include "TreeView.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <set>

namespace kf::ui
{
namespace
{
// How deep a row is: its groups above it (less one with the root hidden).
int depthOf (const TreeViewItem* item)
{
    if (item == nullptr || item->getOwnerView() == nullptr) return 0;
    auto depth = item->getOwnerView()->isRootItemVisible() ? 0 : -1;
    for (auto* parent = item->getParentItem(); parent != nullptr; parent = parent->getParentItem()) ++depth;
    return depth;
}

// A click told by a row, moved into the rows' own place.
Mouse movedBy (Mouse m, draw::Point by)
{
    m.position = { m.position.x + by.x, m.position.y + by.y };
    m.downPosition = { m.downPosition.x + by.x, m.downPosition.y + by.y };
    return m;
}
} // namespace

// ---- a row on screen: what it draws, and its own view if it has one ----

class TreeView::RowView final : public View
{
public:
    RowView (TreeViewItem& shown, Rows& c)
        : item (shown), content (c), ownView (item.createItemComponent())
    {
        if (ownView != nullptr)
        {
            ownView->setVisible (true);
            add (*ownView);
        }
        else
            describe (Role::treeItem, item.getAccessibilityName());
    }
    ~RowView() override
    {
        if (ownView != nullptr) remove (*ownView);
    }

    void paint (draw::Canvas& c) override { item.draw (c, getWidth(), overButton); }
    void resized() override
    {
        if (ownView != nullptr)
        {
            auto itemPosition = item.getItemPosition (false);
            ownView->setBounds (draw::Rect { (float) itemPosition.x, 0.0f, (float) itemPosition.w, (float) getHeight() });
        }
    }
    void setOverButton (bool isOver)
    {
        overButton = isOver;
        repaint();
    }
    TreeViewItem& itemShown() const noexcept { return item; }

    // The row's own clicks (not its view's) go on to the rows, in their place.
    void mouseDown (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    void mouseDoubleClick (const Mouse&) override;
    void mouseMove (const Mouse&) override;
    void mouseExit (const Mouse&) override;

private:
    TreeViewItem& item;
    Rows& content;
    std::unique_ptr<View> ownView;
    bool overButton = false;

    draw::Point offset() const { return { bounds().x, bounds().y }; }
};

// ---- the rows: a view for each row in sight (two more either side), placed a moment
// after they change; the clicks on them; the open button lit under the pointer ----

class TreeView::Rows final : public View, private AsyncUpdater
{
public:
    explicit Rows (TreeView& tree) : owner (tree) { setInterceptsMouseClicks (true, true); }
    ~Rows() override
    {
        cancelPendingUpdate();
        for (auto& c : rowViews) remove (*c);
    }

    void resized() override { triggerAsyncUpdate(); }

    void mouseDown (const Mouse& e) override { pressed (e); }
    void mouseUp (const Mouse& e) override { released (e); }
    void mouseDoubleClick (const Mouse& e) override { doubleClicked (e); }
    void mouseMove (const Mouse& e) override { lightButtonUnder (e); }
    void mouseExit (const Mouse& e) override { lightButtonUnder (e); }

    // The row view under a point (in whole points).
    RowView* rowAt (draw::Point p) const
    {
        for (auto& c : rowViews)
        {
            const auto b = c->bounds();
            const int px = (int) std::floor (p.x), py = (int) std::floor (p.y);
            if (px >= (int) b.x && py >= (int) b.y && px < (int) b.x + (int) b.w && py < (int) b.y + (int) b.h) return c.get();
        }
        return nullptr;
    }
    RowView* rowFor (const TreeViewItem* item) const
    {
        for (auto& c : rowViews)
            if (&c->itemShown() == item) return c.get();
        return nullptr;
    }
    void itemBeingDeleted (const TreeViewItem* item)
    {
        for (auto i = rowViews.begin(); i != rowViews.end(); ++i)
        {
            if (&(*i)->itemShown() != item) continue;
            if (buttonLit == i->get()) buttonLit = nullptr;
            remove (**i);
            rowViews.erase (i);
            return;
        }
    }

    // A view for each row in sight, made if it has none; the rest let go; each placed.
    void placeRows()
    {
        std::set<RowView*> kept;
        for (auto* treeItem : rowsInSight())
        {
            if (auto* itemComp = rowFor (treeItem))
                kept.insert (itemComp);
            else
            {
                auto newComp = std::make_unique<RowView> (*treeItem, *this);
                add (*newComp);
                kept.insert (newComp.get());
                rowViews.push_back (std::move (newComp));
            }
        }
        for (auto i = rowViews.begin(); i != rowViews.end();)
        {
            if (*i == nullptr || kept.count (i->get()) == 0)
            {
                if (*i != nullptr)
                {
                    if (buttonLit == i->get()) buttonLit = nullptr;
                    remove (**i);
                }
                i = rowViews.erase (i);
            }
            else
                ++i;
        }
        for (auto& comp : rowViews)
        {
            auto& treeItem = comp->itemShown();
            comp->setBounds (draw::Rect { 0.0f, (float) treeItem.y, (float) getWidth(), (float) treeItem.itemHeight });
        }
    }

    // A press: in a group's indent (just before its row, with the buttons shown), opened or
    // closed; further left, nothing; on the row (or anywhere, with no buttons), it's chosen,
    // and told of the click if it's on the row itself.
    void pressed (const Mouse& e)
    {
        lightButtonUnder (e);
        if (! isEnabled()) return;
        if (auto* itemComponent = rowAt (e.position))
        {
            auto& item = itemComponent->itemShown();
            auto pos = item.getItemPosition (false);
            const int x = (int) std::floor (e.position.x);
            if (x < pos.x && owner.openCloseButtonsVisible)
            {
                if (x >= pos.x - owner.getIndentSize()) item.setOpen (! item.isOpen());
            }
            else
            {
                // Only one chosen at a time (Kalibre's trees don't choose more).
                item.setSelected (true, true);
                if (x >= pos.x)
                {
                    auto m = e;
                    m.position = { e.position.x - (float) pos.x, e.position.y - (float) pos.y };
                    item.itemClicked (m);
                }
            }
        }
    }
    void released (const Mouse& e) { lightButtonUnder (e); }
    // Two clicks (or four, not three) on a row: told to it.
    void doubleClicked (const Mouse& e)
    {
        if (isEnabled() && e.clicks != 3)
        {
            if (auto* itemComponent = rowAt (e.position))
            {
                auto& item = itemComponent->itemShown();
                auto pos = item.getItemPosition (false);
                if ((int) std::floor (e.position.x) >= pos.x || ! owner.openCloseButtonsVisible)
                {
                    auto m = e;
                    m.position = { e.position.x - (float) pos.x, e.position.y - (float) pos.y };
                    item.itemDoubleClicked (m);
                }
            }
        }
    }
    // The open button lit while the pointer's over a group's indent.
    void lightButtonUnder (const Mouse& e)
    {
        if (! owner.openCloseButtonsVisible) return;
        RowView* newItem = nullptr;
        if (auto* itemComponent = rowAt (e.position))
        {
            auto& item = itemComponent->itemShown();
            if (item.mightContainSubItems())
            {
                const auto xPos = item.getItemPosition (false).x;
                const int x = (int) std::floor (e.position.x);
                if (xPos - owner.getIndentSize() <= x && x < xPos) newItem = itemComponent;
            }
        }
        if (buttonLit != newItem)
        {
            if (buttonLit != nullptr) buttonLit->setOverButton (false);
            if (newItem != nullptr) newItem->setOverButton (true);
            buttonLit = newItem;
        }
    }

private:
    TreeView& owner;
    std::vector<std::unique_ptr<RowView>> rowViews;
    RowView* buttonLit = nullptr;

    void handleAsyncUpdate() override { owner.updateVisibleItems(); }

    // Each row shown, top to bottom: an item, then (if it's open) its rows.
    template <typename Fn>
    static void eachShown (TreeViewItem* item, bool includeItem, Fn&& callback)
    {
        if (includeItem) callback (item);
        if (item->isOpen())
            for (auto i = 0; i < item->getNumSubItems(); ++i) eachShown (item->getSubItem (i), true, callback);
    }
    std::vector<TreeViewItem*> shownRows() const
    {
        std::vector<TreeViewItem*> allItems;
        eachShown (owner.rootItem, owner.rootItemVisible, [&] (auto* item) { allItems.push_back (item); });
        return allItems;
    }
    // The rows in sight, and two either side (found by halving, as they're in order).
    std::vector<TreeViewItem*> rowsInSight() const
    {
        if (owner.rootItem == nullptr) return {};
        const auto visibleTop = -(int) bounds().y;
        const auto visibleBottom = visibleTop + (parent() != nullptr ? parent()->getHeight() : 0);
        auto allItems = shownRows();
        const auto lower = std::lower_bound (allItems.begin(), allItems.end(), visibleTop,
                                             [] (TreeViewItem* item, const auto y) { return item->y + item->getItemHeight() < y; });
        const auto upper = std::upper_bound (allItems.begin(), allItems.end(), visibleBottom,
                                             [] (const auto y, TreeViewItem* item) { return y < item->y; });
        const std::ptrdiff_t padding = 2;
        const auto aboveDropped = std::max (padding, std::distance (allItems.begin(), lower)) - padding;
        const auto belowDropped = std::max (padding, std::distance (upper, allItems.end())) - padding;
        allItems.erase (allItems.begin(), std::next (allItems.begin(), aboveDropped));
        allItems.erase (std::prev (allItems.end(), belowDropped), allItems.end());
        return allItems;
    }
};

void TreeView::RowView::mouseDown (const Mouse& e) { content.pressed (movedBy (e, offset())); }
void TreeView::RowView::mouseUp (const Mouse& e) { content.released (movedBy (e, offset())); }
void TreeView::RowView::mouseDoubleClick (const Mouse& e) { content.doubleClicked (movedBy (e, offset())); }
void TreeView::RowView::mouseMove (const Mouse& e) { content.lightButtonUnder (movedBy (e, offset())); }
void TreeView::RowView::mouseExit (const Mouse& e) { content.lightButtonUnder (movedBy (e, offset())); }

// ---- the scroll view: the rows placed again (now or a moment later), and their views
// with them as it scrolls ----

class TreeView::Scroller final : public Viewport, private AsyncUpdater
{
public:
    explicit Scroller (TreeView& treeView) : owner (treeView), content (owner)
    {
        setViewedComponent (&content);
        onVisibleAreaChanged = [this] (draw::Rect newVisibleArea)
        {
            const auto sideways = (int) newVisibleArea.x != lastX;
            lastX = (int) newVisibleArea.x;
            placeRows (sideways);
            triggerAsyncUpdate();
        };
    }
    ~Scroller() override
    {
        cancelPendingUpdate();
        setViewedComponent (nullptr);
    }

    bool keyPressed (const Key& key) override
    {
        if (owner.keyPressed (key)) return true;
        return Viewport::keyPressed (key);
    }
    Rows& rows() noexcept { return content; }

    void placeAgain (bool async, std::optional<draw::IntPoint> viewportPosition)
    {
        due = true;
        scrollAfter = viewportPosition;
        if (async) triggerAsyncUpdate();
        else handleAsyncUpdate();
    }

private:
    // Each row's place from the root down (the root's height above the top when it's
    // hidden), the rows as wide as the widest and 50 more; then where to scroll, if asked.
    void handleAsyncUpdate() override
    {
        if (std::exchange (due, false))
        {
            if (auto* root = owner.rootItem)
            {
                const auto startY = owner.rootItemVisible ? 0 : -root->itemHeight;
                root->placeFrom (startY);
                content.setSize (std::max (getMaximumVisibleWidth(), root->totalWidth + 50), root->totalHeight + startY);
            }
            else
                content.setSize (0, 0);

            placeRows (false);
            if (const auto viewportPosition = std::exchange (scrollAfter, {}))
                setViewPosition (viewportPosition->x, viewportPosition->y);
        }
    }
    void placeRows (bool triggerResize)
    {
        if (triggerResize) content.resized();
        else content.placeRows();
        repaint();
    }

    TreeView& owner;
    Rows content;
    int lastX = -1;
    bool due = false;
    std::optional<draw::IntPoint> scrollAfter;
};

// ---- the tree ----

TreeView::TreeView (const String& name)
{
    viewport = std::make_unique<Scroller> (*this);
    add (*viewport);
    setWantsKeyboardFocus (true);
    describe (Role::tree, name);
}

TreeView::~TreeView()
{
    if (rootItem != nullptr) rootItem->setTree (nullptr);
    remove (*viewport);
}

Viewport* TreeView::getViewport() const noexcept { return viewport.get(); }

void TreeView::setRootItem (TreeViewItem* newRootItem)
{
    if (rootItem == newRootItem) return;
    if (newRootItem != nullptr && newRootItem->ownerView != nullptr)   // in one tree at once
        newRootItem->ownerView->setRootItem (nullptr);
    if (rootItem != nullptr) rootItem->setTree (nullptr);
    rootItem = newRootItem;
    if (newRootItem != nullptr) newRootItem->setTree (this);
    reopenRoot();
    viewport->placeAgain (false, {});
}

void TreeView::deleteRootItem()
{
    const std::unique_ptr<TreeViewItem> deleter (rootItem);
    setRootItem (nullptr);
}

// The root opened again (closed first, so it's told), when its rows are to show: open by
// default, or the root hidden.
void TreeView::reopenRoot()
{
    if (rootItem == nullptr || ! (defaultOpenness || ! rootItemVisible)) return;
    rootItem->setOpen (false);
    rootItem->setOpen (true);
}

void TreeView::setRootItemVisible (bool shouldBeVisible)
{
    rootItemVisible = shouldBeVisible;
    reopenRoot();
    updateVisibleItems();
}

void TreeView::setIndentSize (int newIndentSize)
{
    if (indentSize != newIndentSize)
    {
        indentSize = newIndentSize;
        resized();
    }
}

int TreeView::getIndentSize() const
{
    if (indentSize >= 0) return indentSize;
    auto* l = lookFor (*this);
    return l != nullptr ? l->treeIndent() : 20;
}

void TreeView::setDefaultOpenness (bool isOpenByDefault)
{
    if (defaultOpenness != isOpenByDefault)
    {
        defaultOpenness = isOpenByDefault;
        updateVisibleItems();
    }
}

void TreeView::setOpenCloseButtonsVisible (bool shouldBeVisible)
{
    if (openCloseButtonsVisible != shouldBeVisible)
    {
        openCloseButtonsVisible = shouldBeVisible;
        updateVisibleItems();
    }
}

Look::TreeColours TreeView::colours() const
{
    auto* l = lookFor (*this);
    return l != nullptr ? l->treeColours() : Look::TreeColours {};
}

bool TreeView::areLinesDrawn() const
{
    auto* l = lookFor (*this);
    return l != nullptr && l->treeLinesDrawn();
}

void TreeView::clearSelectedItems()
{
    if (rootItem != nullptr) rootItem->unchooseAll (nullptr);
}

int TreeView::getNumSelectedItems (int maximumDepthToSearchTo) const noexcept
{
    return rootItem != nullptr ? rootItem->chosenCount (maximumDepthToSearchTo) : 0;
}

TreeViewItem* TreeView::getSelectedItem (int index) const noexcept
{
    return rootItem != nullptr ? rootItem->chosenAt (index) : nullptr;
}

int TreeView::getNumRowsInTree() const
{
    return rootItem != nullptr ? (rootItem->getNumRows() - (rootItemVisible ? 0 : 1)) : 0;
}

TreeViewItem* TreeView::getItemOnRow (int index) const
{
    if (! rootItemVisible) ++index;
    if (rootItem != nullptr && index >= 0) return rootItem->getItemOnRow (index);
    return nullptr;
}

TreeViewItem* TreeView::getItemAt (int y) const noexcept
{
    auto& content = viewport->rows();
    // From the tree's own place to the content's (scrolled).
    const auto inContent = draw::Point { 0.0f - content.bounds().x - viewport->bounds().x, (float) y - content.bounds().y - viewport->bounds().y };
    if (auto* itemComponent = content.rowAt (inContent)) return &itemComponent->itemShown();
    return nullptr;
}

View* TreeView::getItemComponent (const TreeViewItem* item) const
{
    return viewport->rows().rowFor (item);
}

void TreeView::paint (draw::Canvas& c)
{
    c.setColour (colours().background);
    c.fillAll();
}

void TreeView::resized()
{
    viewport->setBounds (localBounds());
    updateVisibleItems();
}

void TreeView::updateVisibleItems()
{
    viewport->placeAgain (true, {});
}

void TreeView::itemBeingDeleted (const TreeViewItem* item)
{
    viewport->rows().itemBeingDeleted (item);
}

// The choice moved by delta rows (kept inside the tree), on past rows that can't be chosen
// the same way, to the end; the one chosen scrolled into sight.
void TreeView::moveSelectedRow (int delta)
{
    const auto rows = getNumRowsInTree();
    if (rows <= 0) return;
    const auto inside = [rows] (int r) { return std::clamp (r, 0, rows - 1); };
    auto* chosen = getSelectedItem (0);
    int row = inside ((chosen != nullptr ? chosen->getRowNumberInTree() : 0) + delta);
    auto* item = getItemOnRow (row);
    while (item != nullptr && ! item->canBeSelected())
    {
        const int next = inside (row + (delta < 0 ? -1 : 1));
        if (next == row) return;
        row = next;
        item = getItemOnRow (row);
    }
    if (item == nullptr) return;
    item->setSelected (true, true);
    scrollToKeepItemVisible (item);
}

// Scrolled just far enough to show it (or the closed group it's in).
void TreeView::scrollToKeepItemVisible (const TreeViewItem* item)
{
    if (item == nullptr || item->ownerView != this) return;
    updateVisibleItems();
    item = item->shownAs();
    auto y = item->y;
    auto viewTop = viewport->getViewPositionY();
    if (y < viewTop)
        viewport->setViewPosition (viewport->getViewPositionX(), y);
    else if (y + item->itemHeight > viewTop + viewport->getViewHeight())
        viewport->setViewPosition (viewport->getViewPositionX(), (y + item->itemHeight) - viewport->getViewHeight());
}

// Return: the chosen group opened or closed (a row that isn't a group leaves the key).
bool TreeView::toggleChosen()
{
    auto* chosen = getSelectedItem (0);
    if (chosen == nullptr || ! chosen->mightContainSubItems()) return false;
    chosen->setOpen (! chosen->isOpen());
    return true;
}

// Left: the chosen group closed; if it's closed already (or a row), its group chosen
// (not a hidden root).
void TreeView::outOfChosen()
{
    auto* chosen = getSelectedItem (0);
    if (chosen == nullptr) return;
    if (chosen->isOpen()) { chosen->setOpen (false); return; }
    auto* group = chosen->parentItem;
    if (! rootItemVisible && group == rootItem) group = nullptr;
    if (group == nullptr) return;
    group->setSelected (true, true);
    scrollToKeepItemVisible (group);
}

// Right: the chosen group opened; if it's open already (or a row), the next row chosen.
void TreeView::intoChosen()
{
    auto* chosen = getSelectedItem (0);
    if (chosen == nullptr) return;
    if (chosen->isOpen() || ! chosen->mightContainSubItems()) moveSelectedRow (1);
    else chosen->setOpen (true);
}

// Page Up and Down: a row at a time until the choice is a page (the tree's height less a
// row's) away, or it stops moving.
void TreeView::movePages (int numPages)
{
    auto* chosen = getSelectedItem (0);
    if (chosen == nullptr) return;
    const auto pos = chosen->getItemPosition (false);
    const auto targetY = pos.y + numPages * (getHeight() - pos.h);
    auto row = chosen->getRowNumberInTree();
    for (;;)
    {
        moveSelectedRow (numPages);
        chosen = getSelectedItem (0);
        if (chosen == nullptr) return;
        const auto y = chosen->getItemPosition (false).y;
        if ((numPages < 0 && y <= targetY) || (numPages > 0 && y >= targetY)) return;
        const auto now = chosen->getRowNumberInTree();
        if (now == row) return;
        row = now;
    }
}

// The keys, alone: Up and Down a row, Home and End to the ends, Page Up and Down,
// Return to open or close, Left out, Right in.
bool TreeView::keyPressed (const Key& key)
{
    if (rootItem == nullptr) return false;
    constexpr int farthest = 0x3fffffff;
    struct Move { int code; std::function<bool()> does; };
    const Move moves[] = {
        { Key::up,       [this] { moveSelectedRow (-1); return true; } },
        { Key::down,     [this] { moveSelectedRow (1); return true; } },
        { Key::home,     [this] { moveSelectedRow (-farthest); return true; } },
        { Key::end,      [this] { moveSelectedRow (farthest); return true; } },
        { Key::pageUp,   [this] { movePages (-1); return true; } },
        { Key::pageDown, [this] { movePages (1); return true; } },
        { Key::enter,    [this] { return toggleChosen(); } },
        { Key::left,     [this] { outOfChosen(); return true; } },
        { Key::right,    [this] { intoChosen(); return true; } },
    };
    for (const auto& m : moves)
        if (key == Key (m.code)) return m.does();
    return false;
}

// ---- an item ----
TreeViewItem::~TreeViewItem()
{
    if (ownerView != nullptr) ownerView->itemBeingDeleted (this);
}

TreeViewItem* TreeViewItem::getSubItem (int index) const noexcept
{
    return index >= 0 && index < (int) subItems.size() ? subItems[(size_t) index].get() : nullptr;
}

void TreeViewItem::addSubItem (TreeViewItem* newItem, int insertPosition)
{
    if (newItem == nullptr) return;
    newItem->parentItem = nullptr;
    newItem->setTree (ownerView);
    newItem->y = 0;
    newItem->itemHeight = newItem->getItemHeight();
    newItem->totalHeight = 0;
    newItem->itemWidth = newItem->getItemWidth();
    newItem->totalWidth = 0;
    newItem->parentItem = this;
    const auto at = insertPosition < 0 || insertPosition > (int) subItems.size() ? subItems.end() : subItems.begin() + insertPosition;
    subItems.insert (at, std::unique_ptr<TreeViewItem> (newItem));
    if (ownerView != nullptr) treeHasChanged();
    if (newItem->isOpen()) newItem->itemOpennessChanged (true);
}

void TreeViewItem::removeSubItem (int index, bool deleteItem)
{
    if (index < 0 || index >= (int) subItems.size()) return;
    auto& child = subItems[(size_t) index];
    child->parentItem = nullptr;
    if (! deleteItem) (void) child.release();
    subItems.erase (subItems.begin() + index);
    if (ownerView != nullptr) treeHasChanged();
}

void TreeViewItem::clearSubItems()
{
    if (subItems.empty()) return;
    while (! subItems.empty())   // the last first
    {
        subItems.back()->parentItem = nullptr;
        subItems.pop_back();
    }
    if (ownerView != nullptr) treeHasChanged();
}

void TreeViewItem::setOpenness (Openness newOpenness)
{
    auto wasOpen = isOpen();
    openness = newOpenness;
    auto isNowOpen = isOpen();
    if (isNowOpen != wasOpen)
    {
        treeHasChanged();
        itemOpennessChanged (isNowOpen);
    }
}

bool TreeViewItem::isOpen() const noexcept
{
    if (openness == Openness::opennessDefault) return ownerView != nullptr && ownerView->defaultOpenness;
    return openness == Openness::opennessOpen;
}

void TreeViewItem::setOpen (bool shouldBeOpen)
{
    if (isOpen() != shouldBeOpen) setOpenness (shouldBeOpen ? Openness::opennessOpen : Openness::opennessClosed);
}

// Chosen (if it can be) or not, the rest let go first if asked; told only if it changed.
void TreeViewItem::setSelected (bool shouldBeSelected, bool deselectOtherItemsFirst, bool notify)
{
    if (shouldBeSelected && ! canBeSelected()) return;
    if (deselectOtherItemsFirst) topItem()->unchooseAll (this);
    if (shouldBeSelected != selected)
    {
        selected = shouldBeSelected;
        if (ownerView != nullptr) ownerView->repaint();
        if (notify) itemSelectionChanged (shouldBeSelected);
    }
}

void TreeViewItem::itemDoubleClicked (const Mouse&)
{
    if (mightContainSubItems()) setOpen (! isOpen());
}

draw::IntRect TreeViewItem::getItemPosition (bool relativeToTreeViewTopLeft) const noexcept
{
    auto indentX = getIndentX();
    auto width = itemWidth;
    if (ownerView != nullptr && width < 0) width = ownerView->viewport->getViewWidth() - indentX;
    draw::IntRect r { indentX, y, std::max (0, width), totalHeight };
    if (relativeToTreeViewTopLeft && ownerView != nullptr)
    {
        r.x -= ownerView->viewport->getViewPositionX();
        r.y -= ownerView->viewport->getViewPositionY();
    }
    return r;
}

void TreeViewItem::treeHasChanged() const noexcept
{
    if (ownerView != nullptr) ownerView->updateVisibleItems();
}

void TreeViewItem::repaintItem() const
{
    if (ownerView != nullptr && areAllParentsOpen())
        if (auto* component = ownerView->getItemComponent (this)) component->repaint();
}

bool TreeViewItem::areAllParentsOpen() const noexcept
{
    return parentItem == nullptr || (parentItem->isOpen() && parentItem->areAllParentsOpen());
}

// Its place, and (if it's open) its rows' below it: how tall and wide it is with them.
void TreeViewItem::placeFrom (int newY)
{
    y = newY;
    itemHeight = getItemHeight();
    totalHeight = itemHeight;
    itemWidth = getItemWidth();
    totalWidth = std::max (itemWidth, 0) + getIndentX();
    if (isOpen())
    {
        newY += totalHeight;
        for (auto& i : subItems)
        {
            i->placeFrom (newY);
            newY += i->totalHeight;
            totalHeight += i->totalHeight;
            totalWidth = std::max (totalWidth, i->totalWidth);
        }
    }
}

// What shows it: itself, or the highest closed group it's in.
const TreeViewItem* TreeViewItem::shownAs() const noexcept
{
    auto* result = this;
    auto* item = this;
    while (item->parentItem != nullptr)
    {
        item = item->parentItem;
        if (! item->isOpen()) result = item;
    }
    return result;
}

void TreeViewItem::setTree (TreeView* newOwner) noexcept
{
    ownerView = newOwner;
    for (auto& i : subItems) i->setTree (newOwner);
}

int TreeViewItem::getIndentX() const noexcept
{
    if (ownerView == nullptr) return 0;
    int x = ownerView->rootItemVisible ? 1 : 0;
    if (! ownerView->openCloseButtonsVisible) --x;
    for (auto* p = parentItem; p != nullptr; p = p->parentItem) ++x;
    return x * ownerView->getIndentSize();
}

bool TreeViewItem::isLastOfSiblings() const noexcept
{
    return parentItem == nullptr || parentItem->subItems.back().get() == this;
}

TreeViewItem* TreeViewItem::topItem() noexcept
{
    return parentItem == nullptr ? this : parentItem->topItem();
}

int TreeViewItem::getNumRows() const noexcept
{
    int num = 1;
    if (isOpen())
        for (auto& i : subItems) num += i->getNumRows();
    return num;
}

TreeViewItem* TreeViewItem::getItemOnRow (int index) noexcept
{
    if (index == 0) return this;
    if (index > 0 && isOpen())
    {
        --index;
        for (auto& i : subItems)
        {
            if (index == 0) return i.get();
            auto numRows = i->getNumRows();
            if (numRows > index) return i->getItemOnRow (index);
            index -= numRows;
        }
    }
    return nullptr;
}

// Its row: its group's, and one more for each row shown above it in the group (its
// group's if that's closed).
int TreeViewItem::getRowNumberInTree() const noexcept
{
    if (parentItem != nullptr && ownerView != nullptr)
    {
        if (! parentItem->isOpen()) return parentItem->getRowNumberInTree();
        auto n = 1 + parentItem->getRowNumberInTree();
        int ourIndex = -1;
        for (size_t i = 0; i < parentItem->subItems.size(); ++i)
            if (parentItem->subItems[i].get() == this) ourIndex = (int) i;
        while (--ourIndex >= 0) n += parentItem->subItems[(size_t) ourIndex]->getNumRows();
        if (parentItem->parentItem == nullptr && ! ownerView->rootItemVisible) --n;
        return n;
    }
    return 0;
}

void TreeViewItem::unchooseAll (TreeViewItem* keep)
{
    if (this != keep) setSelected (false, false);
    for (auto& i : subItems) i->unchooseAll (keep);
}

int TreeViewItem::chosenCount (int depth) const noexcept
{
    int total = isSelected() ? 1 : 0;
    if (depth != 0)
        for (auto& i : subItems) total += i->chosenCount (depth - 1);
    return total;
}

TreeViewItem* TreeViewItem::chosenAt (int index) noexcept
{
    if (isSelected())
    {
        if (index == 0) return this;
        --index;
    }
    if (index >= 0)
    {
        for (auto& i : subItems)
        {
            if (auto* found = i->chosenAt (index)) return found;
            index -= i->chosenCount (-1);
        }
    }
    return nullptr;
}

// A group's open button, plainly: a triangle, down when open, right when closed, fitted to the area less 2 each side and a quarter above and below, in the
// ground's contrasting colour, faint, less so with the pointer over it.
void Look::drawTreeOpenButtonPlain (draw::Canvas& c, draw::Rect area, draw::Colour background, bool open, bool over)
{
    const draw::Rect fit { area.x + 2.0f, area.y + area.h / 4.0f, area.w - 4.0f, area.h - area.h / 2.0f };
    const auto scale = std::min (fit.w, fit.h);   // the triangle's 1 by 1, kept square, centred
    const auto x = fit.x + (fit.w - scale) * 0.5f, y = fit.y + (fit.h - scale) * 0.5f;
    draw::Path p;
    p.addTriangle (x, y, x + scale, y + (open ? 0.0f : 0.5f * scale), x + (open ? 0.5f * scale : 0.0f), y + scale);
    c.setColour (background.contrasting().withAlpha (over ? 0.5f : 0.3f));
    c.fillPath (p);
}

void TreeViewItem::paintOpenCloseButton (draw::Canvas& c, draw::Rect area, draw::Colour background, bool isMouseOver)
{
    if (auto* l = ownerView != nullptr ? lookFor (*ownerView) : look()) l->drawTreeOpenButton (c, area, background, isOpen(), isMouseOver);
    else Look::drawTreeOpenButtonPlain (c, area, background, isOpen(), isMouseOver);
}

// A row: its ground (lit when chosen, else alternating), its own drawing, clipped to it;
// then in its indent the lines joining it to its group (when the look draws them) and,
// for a group, its open button (on white where the tree's ground is clear).
void TreeViewItem::draw (draw::Canvas& c, int width, bool isMouseOverButton)
{
    if (ownerView == nullptr) return;
    const auto colours = ownerView->colours();
    const auto indent = getIndentX();
    const auto itemW = itemWidth < 0 ? width - indent : itemWidth;
    {
        c.save();
        c.clipTo (draw::Rect { (float) indent, 0.0f, (float) itemW, (float) itemHeight });
        if (itemW > 0 && itemHeight > 0)
        {
            if (isSelected())
                c.setColour (colours.selected);
            else
                c.setColour ((getRowNumberInTree() % 2 == 0) ? colours.odd : colours.even);
            c.fillRect (draw::Rect { (float) indent, 0.0f, (float) itemW, (float) itemHeight });
            draw::Moved moved (c, (float) -indent, 0.0f);
            paintItem (moved, itemWidth < 0 ? width - indent : itemWidth, itemHeight);
        }
        c.restore();
    }

    const auto halfH = (float) itemHeight * 0.5f;
    const auto indentWidth = ownerView->getIndentSize();
    const auto depth = depthOf (this);
    if (depth >= 0 && ownerView->openCloseButtonsVisible)
    {
        auto x = ((float) depth + 0.5f) * (float) indentWidth;
        const auto linesDrawn = ownerView->areLinesDrawn();
        const auto parentLinesDrawn = parentItem != nullptr && linesDrawn;
        c.setColour (colours.lines);
        if (parentLinesDrawn)
            c.drawLine ({ x, 0.0f }, { x, isLastOfSiblings() ? halfH : (float) itemHeight }, 1.0f);
        if (parentLinesDrawn || (parentItem == nullptr && linesDrawn))
            c.drawLine ({ x, halfH }, { x + (float) indentWidth * 0.5f, halfH }, 1.0f);
        {
            auto* p = parentItem;
            auto d = depth;
            while (p != nullptr && --d >= 0)
            {
                x -= (float) indentWidth;
                if (linesDrawn && ! p->isLastOfSiblings())
                    c.drawLine ({ x, 0.0f }, { x, (float) itemHeight }, 1.0f);
                p = p->parentItem;
            }
        }
        if (mightContainSubItems())
        {
            const auto background = colours.background;
            paintOpenCloseButton (c, draw::Rect { (float) (depth * indentWidth), 0.0f, (float) indentWidth, (float) itemHeight },
                                  background.alpha() == 0 ? draw::Colour (0xffffffffu) : background, isMouseOverButton);
        }
    }
}

} // namespace kf::ui
