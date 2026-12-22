#include "LibraryFolders.h"
#include "OwnTypes.h"
#include "Pen.h"

namespace kal
{

LibraryFoldersView::LibraryFoldersView (LibraryView& v) : library (v)
{
    describe (kf::ui::Role::none, "Library Folders");
    list.setModel (this);
    list.setRowHeight (theme::px (30));
    list.setCorner (theme::style::cornerPanel);
    list.setTitle ("Folders");
    jucePart.add (list);
    for (auto* b : { &add, &removeButton, &again }) jucePart.add (*b);
    add.onClick = [this] { library.chooseFolders ([this] { refresh(); }); };
    removeButton.onClick = [this] { remove (list.getSelectedRow()); };
    again.onClick = [this] { library.rescan(); };
    removeButton.setEnabled (false);
    startTimer (250);
}

LibraryFoldersView::~LibraryFoldersView() { list.setModel (nullptr); }

void LibraryFoldersView::refresh()
{
    list.rowsChanged();
    removeButton.setEnabled (list.getSelectedRow() >= 0);
    repaint();
}

void LibraryFoldersView::remove (int row)
{
    auto& s = library.settings();
    if (row < 0 || row >= (int) s.folders.size()) return;
    const auto gone = s.folders[(size_t) row];
    s.folders.erase (s.folders.begin() + row);
    s.open.erase (gone);
    library.settingsChanged();
    list.deselectAllRows();
    refresh();
}

int LibraryFoldersView::getNumRows() { return (int) library.settings().folders.size(); }
std::uint64_t LibraryFoldersView::rowKey (int row) { return theme::keyFor (library.settings().folders[(size_t) row]); }

void LibraryFoldersView::paintListBoxItem (int row, Pen& g, int w, int h, bool selected)
{
    const auto& folders = library.settings().folders;
    if (row < 0 || row >= (int) folders.size()) return;
    theme::drawRowWash (g, w, h, list.overness (row), list.chosenness (row));
    (void) selected;
    const kf::File f (folders[(size_t) row]);
    g.setColour (f.isDirectory() ? theme::text : theme::textSecondary);
    g.setFont (theme::font());
    g.drawText (f.getFullPathName() + (f.isDirectory() ? kf::String() : kf::String ("  (not found)")), 10, 0, w - 20, h, kf::draw::centredLeft, true);
}

void LibraryFoldersView::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
    g.setColour (theme::text);
    g.setFont (theme::font());
    auto r = uikf::area (*this).reduced (theme::px (16));
    g.drawFittedText ("Kalibre looks through these folders, and every folder inside them, for samples and MIDI files to list in the browser's "
                      "Sounds tab. Nothing else on this " + kf::String (ui::words().computer) + " is looked through.",
                      r.removeFromTop (theme::px (40)), kf::draw::topLeft, 3);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    const auto& sc = library.scanner();
    const kf::String state = sc.scanning() ? (sc.filesToRead() > 0 ? "Reading new sounds: " + kf::String (sc.filesRead()) + " of " + kf::String (sc.filesToRead())
                                                               : "Checking " + kf::String (sc.filesFound()) + " sounds for changes")
                                       : kf::String ((int) sc.index().items.size()) + " sounds found";
    g.drawText (state, again.getRight() + theme::px (12), again.getY(), getWidth() - again.getRight() - theme::px (28), again.getHeight(), kf::draw::centredLeft, true);
}

void LibraryFoldersView::resized()
{
    if (list.getRowHeight() != theme::px (30)) list.setRowHeight (theme::px (30));   // as the text size is now
    auto r = uikf::area (*this).reduced (theme::px (16));
    r.removeFromTop (theme::px (48));
    auto buttons = r.removeFromBottom (theme::px (28));
    r.removeFromBottom (theme::px (10));
    list.setBounds (r);
    for (auto* b : { &add, &removeButton, &again })
    {
        b->setBounds (buttons.removeFromLeft (b->idealWidth()));
        buttons.removeFromLeft (theme::px (8));
    }
}

LibraryFoldersWindow::LibraryFoldersWindow (LibraryView& v)
    : SettingsWindow ("Library Folders", std::make_unique<LibraryFoldersView> (v), 640, 380, 480, 300)
{
    folders = &dynamic_cast<LibraryFoldersView&> (content());
}

} // namespace kal
