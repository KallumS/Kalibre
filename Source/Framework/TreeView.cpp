// TreeView: JUCE 9.0.5's TreeView (juce_TreeView.cpp, AGPLv3) ported onto Kalibre's
// own views, rule for rule, but for what Kalibre doesn't use (TreeView.h says which).

#include "TreeView.h"

#include <algorithm>
#include <optional>
#include <set>

namespace kf::ui
{
namespace
{
int getItemDepth (const TreeViewItem* item)
{
    if (item == nullptr || item->getOwnerView() == nullptr) return 0;
    auto depth = item->getOwnerView()->isRootItemVisible() ? 0 : -1;
    for (auto* parent = item->getParentItem(); parent != nullptr; parent = parent->getParentItem()) ++depth;
    return depth;
}

Mouse movedBy (Mouse m, draw::Point by)
{
    m.position = { m.position.x + by.x, m.position.y + by.y };
    m.downPosition = { m.downPosition.x + by.x, m.downPosition.y + by.y };
    return m;
}
} // namespace

//==============================================================================
class TreeView::ItemComponent final : public View
{
public:
    ItemComponent (TreeViewItem& itemToRepresent, ContentComponent& c)
        : item (itemToRepresent), content (c), customComponent (item.createItemComponent())
    {
        if (customComponent != nullptr)
        {
            customComponent->setVisible (true);
            add (*customComponent);
        }
        else
            describe (Role::treeItem, item.getAccessibilityName());
    }
    ~ItemComponent() override
    {
        if (customComponent != nullptr) remove (*customComponent);
    }

    void paint (draw::Canvas& c) override { item.draw (c, getWidth(), mouseIsOverButton); }
    void resized() override
    {
        if (customComponent != nullptr)
        {
            auto itemPosition = item.getItemPosition (false);
            customComponent->setBounds (draw::Rect { (float) itemPosition.x, 0.0f, (float) itemPosition.w, (float) getHeight() });
        }
    }
    void setMouseIsOverButton (bool isOver)
    {
        mouseIsOverButton = isOver;
        repaint();
    }
    TreeViewItem& getRepresentedItem() const noexcept { return item; }

    // The tree hears the row's own clicks (not its view's), as JUCE's listens to it.
    void mouseDown (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    void mouseDoubleClick (const Mouse&) override;
    void mouseMove (const Mouse&) override;
    void mouseExit (const Mouse&) override;

private:
    TreeViewItem& item;
    ContentComponent& content;
    std::unique_ptr<View> customComponent;
    bool mouseIsOverButton = false;

    draw::Point offset() const { return { bounds().x, bounds().y }; }
};

//==============================================================================
class TreeView::ContentComponent final : public View, private AsyncUpdater
{
public:
    explicit ContentComponent (TreeView& tree) : owner (tree) { setInterceptsMouseClicks (true, true); }
    ~ContentComponent() override
    {
        cancelPendingUpdate();
        for (auto& c : itemComponents) remove (*c);
    }

    void resized() override { triggerAsyncUpdate(); }

    void mouseDown (const Mouse& e) override { mouseDownInternal (e); }
    void mouseUp (const Mouse& e) override { mouseUpInternal (e); }
    void mouseDoubleClick (const Mouse& e) override { mouseDoubleClickInternal (e); }
    void mouseMove (const Mouse& e) override { updateItemUnderMouse (e); }
    void mouseExit (const Mouse& e) override { updateItemUnderMouse (e); }

    ItemComponent* getItemComponentAt (draw::Point p) const
    {
        for (auto& c : itemComponents)
        {
            const auto b = c->bounds();
            const int px = (int) std::floor (p.x), py = (int) std::floor (p.y);
            if (px >= (int) b.x && py >= (int) b.y && px < (int) b.x + (int) b.w && py < (int) b.y + (int) b.h) return c.get();
        }
        return nullptr;
    }
    ItemComponent* getComponentForItem (const TreeViewItem* item) const
    {
        for (auto& c : itemComponents)
            if (&c->getRepresentedItem() == item) return c.get();
        return nullptr;
    }
    void itemBeingDeleted (const TreeViewItem* item)
    {
        for (auto i = itemComponents.begin(); i != itemComponents.end(); ++i)
        {
            if (&(*i)->getRepresentedItem() != item) continue;
            if (itemUnderMouse == i->get()) itemUnderMouse = nullptr;
            remove (**i);
            itemComponents.erase (i);
            return;
        }
    }

    void updateComponents()
    {
        std::set<ItemComponent*> componentsToKeep;
        for (auto* treeItem : getAllVisibleItems())
        {
            if (auto* itemComp = getComponentForItem (treeItem))
                componentsToKeep.insert (itemComp);
            else
            {
                auto newComp = std::make_unique<ItemComponent> (*treeItem, *this);
                add (*newComp);
                componentsToKeep.insert (newComp.get());
                itemComponents.push_back (std::move (newComp));
            }
        }
        for (auto i = itemComponents.begin(); i != itemComponents.end();)
        {
            if (*i == nullptr || componentsToKeep.count (i->get()) == 0)
            {
                if (*i != nullptr)
                {
                    if (itemUnderMouse == i->get()) itemUnderMouse = nullptr;
                    remove (**i);
                }
                i = itemComponents.erase (i);
            }
            else
                ++i;
        }
        for (auto& comp : itemComponents)
        {
            auto& treeItem = comp->getRepresentedItem();
            comp->setBounds (draw::Rect { 0.0f, (float) treeItem.y, (float) getWidth(), (float) treeItem.itemHeight });
        }
    }

    void mouseDownInternal (const Mouse& e)
    {
        updateItemUnderMouse (e);
        needSelectionOnMouseUp = false;
        if (! isEnabled()) return;
        if (auto* itemComponent = getItemComponentAt (e.position))
        {
            auto& item = itemComponent->getRepresentedItem();
            auto pos = item.getItemPosition (false);
            const int x = (int) std::floor (e.position.x);
            // (if the open/close buttons are hidden, clicks to the left of the item select it)
            if (x < pos.x && owner.openCloseButtonsVisible)
            {
                // (clicks to the left of an open/close button are ignored)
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
    void mouseUpInternal (const Mouse& e) { updateItemUnderMouse (e); }
    void mouseDoubleClickInternal (const Mouse& e)
    {
        if (isEnabled() && e.clicks != 3)   // ignore triple clicks
        {
            if (auto* itemComponent = getItemComponentAt (e.position))
            {
                auto& item = itemComponent->getRepresentedItem();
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
    void updateItemUnderMouse (const Mouse& e)
    {
        if (! owner.openCloseButtonsVisible) return;
        ItemComponent* newItem = nullptr;
        if (auto* itemComponent = getItemComponentAt (e.position))
        {
            auto& item = itemComponent->getRepresentedItem();
            if (item.mightContainSubItems())
            {
                const auto xPos = item.getItemPosition (false).x;
                const int x = (int) std::floor (e.position.x);
                if (xPos - owner.getIndentSize() <= x && x < xPos) newItem = itemComponent;
            }
        }
        if (itemUnderMouse != newItem)
        {
            if (itemUnderMouse != nullptr) itemUnderMouse->setMouseIsOverButton (false);
            if (newItem != nullptr) newItem->setMouseIsOverButton (true);
            itemUnderMouse = newItem;
        }
    }

private:
    TreeView& owner;
    std::vector<std::unique_ptr<ItemComponent>> itemComponents;
    ItemComponent* itemUnderMouse = nullptr;
    bool needSelectionOnMouseUp = false;

    void handleAsyncUpdate() override { owner.updateVisibleItems(); }

    template <typename Fn>
    static void forEachDepthFirst (TreeViewItem* item, bool includeItem, Fn&& callback)
    {
        if (includeItem) callback (item);
        if (item->isOpen())
            for (auto i = 0; i < item->getNumSubItems(); ++i) forEachDepthFirst (item->getSubItem (i), true, callback);
    }
    std::vector<TreeViewItem*> collectAllItems() const
    {
        std::vector<TreeViewItem*> allItems;
        forEachDepthFirst (owner.rootItem, owner.rootItemVisible, [&] (auto* item) { allItems.push_back (item); });
        return allItems;
    }
    // The rows in sight, and two either side.
    std::vector<TreeViewItem*> getAllVisibleItems() const
    {
        if (owner.rootItem == nullptr) return {};
        const auto visibleTop = -(int) bounds().y;
        const auto visibleBottom = visibleTop + (parent() != nullptr ? parent()->getHeight() : 0);
        auto allItems = collectAllItems();
        const auto lower = std::lower_bound (allItems.begin(), allItems.end(), visibleTop,
                                             [] (TreeViewItem* item, const auto y) { return item->y + item->getItemHeight() < y; });
        const auto upper = std::upper_bound (allItems.begin(), allItems.end(), visibleBottom,
                                             [] (const auto y, TreeViewItem* item) { return y < item->y; });
        const std::ptrdiff_t padding = 2;
        const auto frontToErase = std::max (padding, std::distance (allItems.begin(), lower)) - padding;
        const auto backToErase = std::max (padding, std::distance (upper, allItems.end())) - padding;
        allItems.erase (allItems.begin(), std::next (allItems.begin(), frontToErase));
        allItems.erase (std::prev (allItems.end(), backToErase), allItems.end());
        return allItems;
    }
};

void TreeView::ItemComponent::mouseDown (const Mouse& e) { content.mouseDownInternal (movedBy (e, offset())); }
void TreeView::ItemComponent::mouseUp (const Mouse& e) { content.mouseUpInternal (movedBy (e, offset())); }
void TreeView::ItemComponent::mouseDoubleClick (const Mouse& e) { content.mouseDoubleClickInternal (movedBy (e, offset())); }
void TreeView::ItemComponent::mouseMove (const Mouse& e) { content.updateItemUnderMouse (movedBy (e, offset())); }
void TreeView::ItemComponent::mouseExit (const Mouse& e) { content.updateItemUnderMouse (movedBy (e, offset())); }

//==============================================================================
class TreeView::TreeViewport final : public Viewport, private AsyncUpdater
{
public:
    explicit TreeViewport (TreeView& treeView) : owner (treeView), content (owner)
    {
        setViewedComponent (&content);
        onVisibleAreaChanged = [this] (draw::Rect newVisibleArea)
        {
            const auto hasScrolledSideways = (int) newVisibleArea.x != lastX;
            lastX = (int) newVisibleArea.x;
            updateComponents (hasScrolledSideways);
            triggerAsyncUpdate();
        };
    }
    ~TreeViewport() override
    {
        cancelPendingUpdate();
        setViewedComponent (nullptr);
    }

    bool keyPressed (const Key& key) override
    {
        if (owner.keyPressed (key)) return true;
        return Viewport::keyPressed (key);
    }
    ContentComponent& getContentComp() noexcept { return content; }

    void recalculatePositions (bool async, std::optional<draw::IntPoint> viewportPosition)
    {
        needsRecalculating = true;
        viewportAfterRecalculation = viewportPosition;
        if (async) triggerAsyncUpdate();
        else handleAsyncUpdate();
    }

private:
    void handleAsyncUpdate() override
    {
        if (std::exchange (needsRecalculating, false))
        {
            if (auto* root = owner.rootItem)
            {
                const auto startY = owner.rootItemVisible ? 0 : -root->itemHeight;
                root->updatePositions (startY);
                content.setSize (std::max (getMaximumVisibleWidth(), root->totalWidth + 50), root->totalHeight + startY);
            }
            else
                content.setSize (0, 0);

            updateComponents (false);
            if (const auto viewportPosition = std::exchange (viewportAfterRecalculation, {}))
                setViewPosition (viewportPosition->x, viewportPosition->y);
        }
    }
    void updateComponents (bool triggerResize)
    {
        if (triggerResize) content.resized();
        else content.updateComponents();
        repaint();
    }

    TreeView& owner;
    ContentComponent content;
    int lastX = -1;
    bool needsRecalculating = false;
    std::optional<draw::IntPoint> viewportAfterRecalculation;
};

//==============================================================================
TreeView::TreeView (const String& name)
{
    viewport = std::make_unique<TreeViewport> (*this);
    add (*viewport);
    setWantsKeyboardFocus (true);
    describe (Role::tree, name);
}

TreeView::~TreeView()
{
    if (rootItem != nullptr) rootItem->setOwnerView (nullptr);
    remove (*viewport);
}

Viewport* TreeView::getViewport() const noexcept { return viewport.get(); }

void TreeView::setRootItem (TreeViewItem* newRootItem)
{
    if (rootItem == newRootItem) return;
    if (newRootItem != nullptr && newRootItem->ownerView != nullptr)   // in one tree at once
        newRootItem->ownerView->setRootItem (nullptr);
    if (rootItem != nullptr) rootItem->setOwnerView (nullptr);
    rootItem = newRootItem;
    if (newRootItem != nullptr) newRootItem->setOwnerView (this);
    if (rootItem != nullptr && (defaultOpenness || ! rootItemVisible))
    {
        rootItem->setOpen (false);   // a re-open, forced
        rootItem->setOpen (true);
    }
    viewport->recalculatePositions (false, {});
}

void TreeView::deleteRootItem()
{
    const std::unique_ptr<TreeViewItem> deleter (rootItem);
    setRootItem (nullptr);
}

void TreeView::setRootItemVisible (bool shouldBeVisible)
{
    rootItemVisible = shouldBeVisible;
    if (rootItem != nullptr && (defaultOpenness || ! rootItemVisible))
    {
        rootItem->setOpen (false);
        rootItem->setOpen (true);
    }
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
    if (rootItem != nullptr) rootItem->deselectAllRecursively (nullptr);
}

int TreeView::getNumSelectedItems (int maximumDepthToSearchTo) const noexcept
{
    return rootItem != nullptr ? rootItem->countSelectedItemsRecursively (maximumDepthToSearchTo) : 0;
}

TreeViewItem* TreeView::getSelectedItem (int index) const noexcept
{
    return rootItem != nullptr ? rootItem->getSelectedItemWithIndex (index) : nullptr;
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
    auto& content = viewport->getContentComp();
    // From the tree's own place to the content's (scrolled).
    const auto inContent = draw::Point { 0.0f - content.bounds().x - viewport->bounds().x, (float) y - content.bounds().y - viewport->bounds().y };
    if (auto* itemComponent = content.getItemComponentAt (inContent)) return &itemComponent->getRepresentedItem();
    return nullptr;
}

View* TreeView::getItemComponent (const TreeViewItem* item) const
{
    return viewport->getContentComp().getComponentForItem (item);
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
    viewport->recalculatePositions (true, {});
}

void TreeView::itemBeingDeleted (const TreeViewItem* item)
{
    viewport->getContentComp().itemBeingDeleted (item);
}

void TreeView::moveSelectedRow (int delta)
{
    auto numRowsInTree = getNumRowsInTree();
    if (numRowsInTree <= 0) return;
    int rowSelected = 0;
    if (auto* firstSelected = getSelectedItem (0)) rowSelected = firstSelected->getRowNumberInTree();
    rowSelected = std::clamp (rowSelected + delta, 0, numRowsInTree - 1);
    for (;;)
    {
        if (auto* item = getItemOnRow (rowSelected))
        {
            if (! item->canBeSelected())
            {
                // that row can't be chosen: the next tried
                auto nextRowToTry = std::clamp (rowSelected + (delta < 0 ? -1 : 1), 0, numRowsInTree - 1);
                if (rowSelected != nextRowToTry)
                {
                    rowSelected = nextRowToTry;
                    continue;
                }
                break;
            }
            item->setSelected (true, true);
            scrollToKeepItemVisible (item);
        }
        break;
    }
}

void TreeView::scrollToKeepItemVisible (const TreeViewItem* item)
{
    if (item == nullptr || item->ownerView != this) return;
    updateVisibleItems();
    item = item->getDeepestOpenParentItem();
    auto y = item->y;
    auto viewTop = viewport->getViewPositionY();
    if (y < viewTop)
        viewport->setViewPosition (viewport->getViewPositionX(), y);
    else if (y + item->itemHeight > viewTop + viewport->getViewHeight())
        viewport->setViewPosition (viewport->getViewPositionX(), (y + item->itemHeight) - viewport->getViewHeight());
}

bool TreeView::toggleOpenSelectedItem()
{
    if (auto* firstSelected = getSelectedItem (0))
    {
        if (firstSelected->mightContainSubItems())
        {
            firstSelected->setOpen (! firstSelected->isOpen());
            return true;
        }
    }
    return false;
}

void TreeView::moveOutOfSelectedItem()
{
    if (auto* firstSelected = getSelectedItem (0))
    {
        if (firstSelected->isOpen())
            firstSelected->setOpen (false);
        else
        {
            auto* parentOf = firstSelected->parentItem;
            if ((! rootItemVisible) && parentOf == rootItem) parentOf = nullptr;
            if (parentOf != nullptr)
            {
                parentOf->setSelected (true, true);
                scrollToKeepItemVisible (parentOf);
            }
        }
    }
}

void TreeView::moveIntoSelectedItem()
{
    if (auto* firstSelected = getSelectedItem (0))
    {
        if (firstSelected->isOpen() || ! firstSelected->mightContainSubItems())
            moveSelectedRow (1);
        else
            firstSelected->setOpen (true);
    }
}

void TreeView::moveByPages (int numPages)
{
    if (auto* currentItem = getSelectedItem (0))
    {
        auto pos = currentItem->getItemPosition (false);
        auto targetY = pos.y + numPages * (getHeight() - pos.h);
        auto currentRow = currentItem->getRowNumberInTree();
        for (;;)
        {
            moveSelectedRow (numPages);
            currentItem = getSelectedItem (0);
            if (currentItem == nullptr) break;
            auto y = currentItem->getItemPosition (false).y;
            if ((numPages < 0 && y <= targetY) || (numPages > 0 && y >= targetY)) break;
            auto newRow = currentItem->getRowNumberInTree();
            if (newRow == currentRow) break;
            currentRow = newRow;
        }
    }
}

bool TreeView::keyPressed (const Key& key)
{
    if (rootItem != nullptr)
    {
        if (key == Key (Key::up))       { moveSelectedRow (-1); return true; }
        if (key == Key (Key::down))     { moveSelectedRow (1); return true; }
        if (key == Key (Key::home))     { moveSelectedRow (-0x3fffffff); return true; }
        if (key == Key (Key::end))      { moveSelectedRow (0x3fffffff); return true; }
        if (key == Key (Key::pageUp))   { moveByPages (-1); return true; }
        if (key == Key (Key::pageDown)) { moveByPages (1); return true; }
        if (key == Key (Key::enter))    { return toggleOpenSelectedItem(); }
        if (key == Key (Key::left))     { moveOutOfSelectedItem(); return true; }
        if (key == Key (Key::right))    { moveIntoSelectedItem(); return true; }
    }
    return false;
}

//==============================================================================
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
    newItem->setOwnerView (ownerView);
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
    while (! subItems.empty())   // as JUCE's OwnedArray: the last first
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

void TreeViewItem::setSelected (bool shouldBeSelected, bool deselectOtherItemsFirst, bool notify)
{
    if (shouldBeSelected && ! canBeSelected()) return;
    if (deselectOtherItemsFirst) getTopLevelItem()->deselectAllRecursively (this);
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

void TreeViewItem::updatePositions (int newY)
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
            i->updatePositions (newY);
            newY += i->totalHeight;
            totalHeight += i->totalHeight;
            totalWidth = std::max (totalWidth, i->totalWidth);
        }
    }
}

const TreeViewItem* TreeViewItem::getDeepestOpenParentItem() const noexcept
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

void TreeViewItem::setOwnerView (TreeView* newOwner) noexcept
{
    ownerView = newOwner;
    for (auto& i : subItems) i->setOwnerView (newOwner);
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

TreeViewItem* TreeViewItem::getTopLevelItem() noexcept
{
    return parentItem == nullptr ? this : parentItem->getTopLevelItem();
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

void TreeViewItem::deselectAllRecursively (TreeViewItem* itemToIgnore)
{
    if (this != itemToIgnore) setSelected (false, false);
    for (auto& i : subItems) i->deselectAllRecursively (itemToIgnore);
}

int TreeViewItem::countSelectedItemsRecursively (int depth) const noexcept
{
    int total = isSelected() ? 1 : 0;
    if (depth != 0)
        for (auto& i : subItems) total += i->countSelectedItemsRecursively (depth - 1);
    return total;
}

TreeViewItem* TreeViewItem::getSelectedItemWithIndex (int index) noexcept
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
            if (auto* found = i->getSelectedItemWithIndex (index)) return found;
            index -= i->countSelectedItemsRecursively (-1);
        }
    }
    return nullptr;
}

// LookAndFeel_V3's drawTreeviewPlusMinusBox: a triangle, down when open, right when
// closed, fitted to the area less 2 each side and a quarter above and below, in the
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
    const auto depth = getItemDepth (this);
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
