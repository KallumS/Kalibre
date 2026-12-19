/*
    TreeView - a list of rows in groups that open and close (0199 layer 7, piece 6,
    step 4b).

    Ported from JUCE 9.0.5's TreeView and TreeViewItem (juce_TreeView.cpp,
    AGPLv3), rule for rule: each item is a row, as high as it says, indented by
    its depth; a group's rows are shown when it's open (all of them at first, if
    the tree's open by default); its open button is a triangle in the indent
    before it, the look's; a row may be a view of its own, made only while it's
    in sight (with two rows either side), placed a moment after the tree's
    changed or scrolled; a click on the indent opens or closes, one on the row
    chooses it; the arrow keys, Home, End, Page Up and Page Down move the choice,
    left and right close and open, and Return opens or closes. Not ported, as
    Kalibre doesn't use them: more than one row chosen, dragging rows, and
    keeping which are open.

    Kalibre's list of a device's controls (editors::GenericPanel) is drawn
    with it, as JUCE's GenericAudioProcessorEditor was with JUCE's; a test holds
    the two to each other (Tests/App/TestGenericPanel.cpp), and this one to
    JUCE's on the same steps (Tests/App/TestTreeView.cpp).
*/

#pragma once

#include "Controls.h"
#include "Draw.h"
#include "Messages.h"
#include "Ui.h"

#include <memory>
#include <vector>

namespace kf::ui
{

class TreeView;

class TreeViewItem
{
public:
    TreeViewItem() = default;
    virtual ~TreeViewItem();

    // Its rows, owned.
    int getNumSubItems() const noexcept { return (int) subItems.size(); }
    TreeViewItem* getSubItem (int index) const noexcept;
    void addSubItem (TreeViewItem*, int insertPosition = -1);
    void removeSubItem (int index, bool deleteItem = true);
    void clearSubItems();
    TreeViewItem* getParentItem() const noexcept { return parentItem; }
    TreeView* getOwnerView() const noexcept { return ownerView; }

    enum class Openness { opennessDefault, opennessClosed, opennessOpen };
    Openness getOpenness() const noexcept { return openness; }
    void setOpenness (Openness);
    bool isOpen() const noexcept;
    void setOpen (bool);

    bool isSelected() const noexcept { return selected; }
    void setSelected (bool shouldBeSelected, bool deselectOtherItemsFirst, bool notify = true);

    // Its place in the tree's content (or, relative, in the tree as it's scrolled):
    // indented by its depth, as wide as it says (or the rest of the tree's), as
    // high as it and its open rows.
    draw::IntRect getItemPosition (bool relativeToTreeViewTopLeft) const noexcept;
    int getIndentX() const noexcept;
    int getRowNumberInTree() const noexcept;
    int getNumRows() const noexcept;
    TreeViewItem* getItemOnRow (int index) noexcept;
    bool isLastOfSiblings() const noexcept;
    bool areAllParentsOpen() const noexcept;
    void treeHasChanged() const noexcept;
    void repaintItem() const;

    // What it is: say so.
    virtual bool mightContainSubItems() = 0;
    virtual int getItemHeight() const { return 20; }
    virtual int getItemWidth() const { return -1; }
    virtual bool canBeSelected() const { return true; }
    // Its row's own view (nullptr: none), made when it comes into sight.
    virtual std::unique_ptr<View> createItemComponent() { return nullptr; }
    virtual void paintItem (draw::Canvas&, int /*width*/, int /*height*/) {}
    virtual void paintOpenCloseButton (draw::Canvas&, draw::Rect area, draw::Colour background, bool isMouseOver);
    virtual void itemOpennessChanged (bool /*isNowOpen*/) {}
    virtual void itemClicked (const Mouse&) {}
    virtual void itemDoubleClicked (const Mouse&);
    virtual void itemSelectionChanged (bool /*isNowSelected*/) {}
    virtual String getAccessibilityName() { return {}; }

    // Drawn by the tree: its row's ground, its own drawing, and its open button.
    void draw (draw::Canvas&, int width, bool isMouseOverButton);

private:
    friend class TreeView;
    TreeView* ownerView = nullptr;
    TreeViewItem* parentItem = nullptr;
    std::vector<std::unique_ptr<TreeViewItem>> subItems;
    int y = 0, itemHeight = 0, totalHeight = 0, itemWidth = 0, totalWidth = 0;
    Openness openness = Openness::opennessDefault;
    bool selected = false;

    void setOwnerView (TreeView*) noexcept;
    void updatePositions (int newY);
    const TreeViewItem* getDeepestOpenParentItem() const noexcept;
    TreeViewItem* getTopLevelItem() noexcept;
    void deselectAllRecursively (TreeViewItem* itemToIgnore);
    int countSelectedItemsRecursively (int depth) const noexcept;
    TreeViewItem* getSelectedItemWithIndex (int index) noexcept;
};

class TreeView : public View, private AsyncUpdater
{
public:
    explicit TreeView (const String& name = {});
    ~TreeView() override;

    // The root item (not owned), its rows shown below it.
    void setRootItem (TreeViewItem*);
    TreeViewItem* getRootItem() const noexcept { return rootItem; }
    void deleteRootItem();
    void setRootItemVisible (bool);
    bool isRootItemVisible() const noexcept { return rootItemVisible; }
    void setDefaultOpenness (bool isOpenByDefault);
    bool areItemsOpenByDefault() const noexcept { return defaultOpenness; }
    void setOpenCloseButtonsVisible (bool);
    bool areOpenCloseButtonsVisible() const noexcept { return openCloseButtonsVisible; }
    void setIndentSize (int);   // -1: the look's
    int getIndentSize() const;

    Viewport* getViewport() const noexcept;
    int getNumRowsInTree() const;
    TreeViewItem* getItemOnRow (int index) const;
    TreeViewItem* getItemAt (int yInTree) const noexcept;
    int getNumSelectedItems (int maximumDepthToSearchTo = -1) const noexcept;
    TreeViewItem* getSelectedItem (int index) const noexcept;
    void clearSelectedItems();
    void scrollToKeepItemVisible (const TreeViewItem*);
    void moveSelectedRow (int delta);
    // The view made for an item's row, while it's in sight.
    View* getItemComponent (const TreeViewItem*) const;

    // Its colours and lines (the look's).
    Look::TreeColours colours() const;
    bool areLinesDrawn() const;

    // The rows' places worked out again, now or a moment later (JUCE's updateVisibleItems).
    void updateVisibleItems();

    void paint (draw::Canvas&) override;
    void resized() override;
    void enablementChanged() override { repaint(); }
    bool keyPressed (const Key&) override;
    void themeChanged() override { updateVisibleItems(); repaint(); }

private:
    friend class TreeViewItem;
    class ItemComponent;
    class ContentComponent;
    class TreeViewport;

    std::unique_ptr<TreeViewport> viewport;
    TreeViewItem* rootItem = nullptr;
    int indentSize = -1;
    bool defaultOpenness = false, rootItemVisible = true, openCloseButtonsVisible = true;

    void handleAsyncUpdate() override {}
    bool toggleOpenSelectedItem();
    void moveOutOfSelectedItem();
    void moveIntoSelectedItem();
    void moveByPages (int numPages);
    void itemBeingDeleted (const TreeViewItem*);
    void itemsChanged() noexcept;
};

} // namespace kf::ui
