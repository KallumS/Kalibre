# The tree list (`kf::ui::TreeView`, `kf::ui::TreeViewItem`)

**In one sentence:** a list of rows in groups that open and close, each row
as high as it says, made only while it's in sight; the list of a plug-in's
controls is drawn with it.

**Status:** Kalibre's own, written for Kalibre (0201), behaving as JUCE's `TreeView` and `TreeViewItem` did, but for what Kalibre doesn't use (its first copy, 0199 layer 7, was ported from them).
**Code:** `Source/Framework/TreeView.h`, `TreeView.cpp` · **Tests:** `Tests/App/TestTreeView.cpp`, `Tests/App/TestGenericPanel.cpp` · **Decision:** 0199 (layer 7, piece 6, step 4b)

## What it does

A device with no window of its own (a plug-in without one, or any device
when asked) shows a list of its controls instead (`editors::GenericPanel`):
a row for each control, a plug-in's groups as headings that open and close.
That list was JUCE's `TreeView` inside Kalibre's panel; it's now Kalibre's
own, with Kalibre's own buttons, menus, sliders and labels in its rows.

The rules are JUCE's:

- Each item is a row, as high as it says (20 unless it says otherwise),
  indented by its depth (the look's indent, 20 in Kalibre's look).
- A group's rows show when it's open; every group's open at first when the
  tree's open by default. The root can be hidden, its rows shown at the top.
- A group's open button is a small triangle in the indent before it, down
  when open, pointing right when closed, a little stronger with the pointer
  over it.
- A row may have a view of its own (a slider and its words, a heading). The
  view is made only while the row is in sight, with two rows either side,
  and placed a moment after the tree changes or scrolls.
- A click in the indent before a group opens or closes it (a click further
  left does nothing); a click on a row chooses it; a double-click on a group
  opens or closes it.
- Keys: up and down move the choice (past a row that can't be chosen), Home
  and End go to the first and last, Page Up and Page Down by a screenful,
  left closes a group (or goes to its parent), right opens one (or goes
  in), Return opens or closes.

Not ported, as nothing in Kalibre uses them: more than one row chosen,
dragging rows out or dropping things on them, remembering which groups were
open, and lines joining the rows (Kalibre's look never drew them).

## How to use it

```cpp
struct Row : kf::ui::TreeViewItem
{
    bool mightContainSubItems() override { return false; }
    int getItemHeight() const override { return 40; }
    std::unique_ptr<kf::ui::View> createItemComponent() override { return std::make_unique<MyRowView>(); }
};
struct Group : kf::ui::TreeViewItem
{
    Group() { addSubItem (new Row); addSubItem (new Row); }   // owned by the group
    bool mightContainSubItems() override { return getNumSubItems() > 0; }
};

Group root;                       // not owned by the tree
kf::ui::TreeView tree;
tree.setDefaultOpenness (true);
tree.setRootItemVisible (false);
tree.setRootItem (&root);         // set it back to nullptr before `root` goes
```

## Threads

The message thread only, as every view.

## Each system

The same on all three.

## Switches and settings

None.

## When it goes wrong

| What you see | Why it happens | What to do |
| --- | --- | --- |
| A row's view isn't there right after the tree's made | Rows are made a moment later (JUCE's rule) | Let the message loop run once |
| Rows missing far down a long list | Only the rows in sight (and two either side) are made | That's by design; scroll, or make the tree taller |
| A click on a group's name doesn't open it | Only the indent before it, or a double-click, opens it (JUCE's rule) | Click the triangle |

## Parity with JUCE

**JUCE gone (0199 layer 7, piece 9, 20 December).** Every row below was checked with JUCE's side asked live, on each system CI builds, up to Build 915, the last with JUCE (Builds 910 to 915 also wrote JUCE's answers down on each system); "JUCE's way" says what JUCE did then. JUCE's answers are kept in `Tests/App/References/generic/`, `Tests/App/References/tree/` (a file per system where the systems' own answers differ), and the tests hold Kalibre's to them now.

| Feature | Checked by | JUCE's way | Kalibre's own |
| --- | --- | --- | --- |
| Rows made, placed, opened and closed by clicks (each edge of the open button), chosen by clicks and every key, scrolled, root and buttons hidden, another indent, items added and removed | "Kalibre's own tree is JUCE's TreeView…" (130 steps, each compared) | passes | passes |
| The list of a device's controls on it: the same rows and controls in the same places, each used, each change shown | "Kalibre's own list of a device's controls gives JUCE's…" and "…for every one of Kalibre's own devices" (34) | passes | passes |
| The open button's look | by eye (`KALIBRE_GENERIC_PICTURES=<folder>` keeps both lists as pictures) | JUCE's triangle | the same |
| The rows' words | by eye | JUCE's font | a little larger (step 5: text measured and drawn as JUCE does) |

## Measures

None: a list of a few hundred controls at most.

## History

- 18 December, piece 6, step 4b: ported from JUCE 9.0.5 for the list of a
  device's controls, with Kalibre's own controls in its rows; proved against
  JUCE's on the same steps. Each test was broken on purpose (two rows either
  side made one, a switch's edges swapped, the open button's left edge, Home
  going one row up) and seen to fail; the tree test's first steps were too
  gentle to catch the last two (the list was closed for most of them), so
  it opens every group before its clicks and keys.
