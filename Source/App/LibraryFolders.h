/*
    LibraryFolders - Kalibre > Library Folders...: the folders the browser's
    Sounds tab looks in (decision 0094). A settings window of its own, as the
    Plug-in Manager is (0002 amended): add a folder, take one out, look
    through them again.
*/

#pragma once

#include "Declared.h"
#include "SettingsWindow.h"
#include "LibraryView.h"
#include "Uikf.h"

namespace kal
{

// A panel that says what it shows (kf::ui::Declared, 0209).
class LibraryFoldersView : public kf::ui::Declared, private theme::ListBoxModel, private kf::Timer
{
public:
    explicit LibraryFoldersView (LibraryView&);
    ~LibraryFoldersView() override;
    void paint (kf::draw::Canvas&) override;
    void refresh();
    void remove (int row);   // tests

private:
    LibraryView& library;
    theme::ListBox list;
    kf::ui::Part shows() override;
    kf::draw::IntRect room() const override;
    int getNumRows() override;
    std::uint64_t rowKey (int) override;
    void paintListBoxItem (int, Pen&, int, int, bool) override;
    void selectedRowsChanged (int) override { update(); }
    void timerCallback() override { if (isShowing()) update(); }
};

class LibraryFoldersWindow : public SettingsWindow
{
public:
    explicit LibraryFoldersWindow (LibraryView&);
    LibraryFoldersView& view() { return *folders; }

private:
    LibraryFoldersView* folders = nullptr;
};

} // namespace kal
