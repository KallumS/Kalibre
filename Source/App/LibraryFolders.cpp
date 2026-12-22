#include "LibraryFolders.h"
#include "OwnTypes.h"
#include "Parts.h"
#include "Pen.h"

namespace kal
{

LibraryFoldersView::LibraryFoldersView (LibraryView& v) : library (v)
{
    describe (kf::ui::Role::none, "Library Folders");
    list.setModel (this);
    list.setCorner (theme::style::cornerPanel);
    list.setTitle ("Folders");
    update();
    startTimer (250);
}

LibraryFoldersView::~LibraryFoldersView() { list.setModel (nullptr); }

void LibraryFoldersView::refresh()
{
    list.rowsChanged();
    list.repaint();
    update();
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
}

kf::draw::IntRect LibraryFoldersView::room() const { return kf::draw::IntRect (0, 0, getWidth(), getHeight()).reduced (theme::px (16)); }

kf::ui::Part LibraryFoldersView::shows()
{
    using namespace parts;
    list.setRowHeight (theme::px (30));   // as the text size is now
    Words what;
    what.text = "Kalibre looks through these folders, and every folder inside them, for samples and MIDI files to list in the browser's "
                "Sounds tab. Nothing else on this " + kf::String (ui::words().computer) + " is looked through.";
    what.ink = Words::Ink::main;
    what.points = theme::bodyPoints;
    what.justify = kf::draw::topLeft;
    what.lines = 3;
    const auto& sc = library.scanner();
    Words state;
    state.text = sc.scanning() ? (sc.filesToRead() > 0 ? "Reading new sounds: " + kf::String (sc.filesRead()) + " of " + kf::String (sc.filesToRead())
                                                       : "Checking " + kf::String (sc.filesFound()) + " sounds for changes")
                               : kf::String ((int) sc.index().items.size()) + " sounds found";
    state.cut = true;
    const int full = theme::controlHeight;
    return column ({ words (std::move (what)).high (theme::px (48)),
                     held (list).rest(),
                     gap (theme::px (10)),
                     row ({ button ({ kf::String::fromUTF8 ("Add Folder\xe2\x80\xa6"), "Choose another folder to look in for sounds.",
                                      [this] { library.chooseFolders ([this] { refresh(); }); }, true, false, full }).ownWidth(),
                            gap (theme::px (8)),
                            button ({ "Remove", "Stop looking in the chosen folder. Its files aren't touched.",
                                      [this] { remove (list.getSelectedRow()); }, list.getSelectedRow() >= 0, false, full }).ownWidth(),
                            gap (theme::px (8)),
                            button ({ "Look Again", "Look through every folder again for sounds added or changed since.",
                                      [this] { library.rescan(); }, true, false, full }).ownWidth(),
                            gap (theme::px (12)),
                            words (std::move (state)).rest() }).high (theme::px (28)) });
}

LibraryFoldersWindow::LibraryFoldersWindow (LibraryView& v)
    : SettingsWindow ("Library Folders", std::make_unique<LibraryFoldersView> (v), 640, 380, 480, 300)
{
    folders = &dynamic_cast<LibraryFoldersView&> (content());
}

} // namespace kal
