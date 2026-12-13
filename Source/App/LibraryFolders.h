/*
    LibraryFolders - Kalibre > Library Folders...: the folders the browser's
    Sounds tab looks in (decision 0094). A settings window of its own, as the
    Plug-in Manager is (0002 amended): add a folder, take one out, look
    through them again.
*/

#pragma once

#include "LibraryView.h"
#include "UiJuce.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); its list and buttons JUCE's until layer 4.
class LibraryFoldersView : public kf::ui::View, private juce::ListBoxModel, private kf::Timer
{
public:
    explicit LibraryFoldersView (LibraryView&);
    ~LibraryFoldersView() override;
    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void refresh();
    void remove (int row);   // tests

private:
    LibraryView& library;
    juce::ListBox list;
    theme::HouseButton add { juce::String::fromUTF8 ("Add Folder\xe2\x80\xa6"), "Choose another folder to look in for sounds." };
    theme::HouseButton removeButton { "Remove", "Stop looking in the chosen folder. Its files aren't touched." };
    theme::HouseButton again { "Look Again", "Look through every folder again for sounds added or changed since." };
    uikf::JuceChildren jucePart { *this };

    int getNumRows() override;
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void selectedRowsChanged (int) override { removeButton.setEnabled (list.getSelectedRow() >= 0); }
    void timerCallback() override { repaint(); }
};

class LibraryFoldersWindow : public juce::DocumentWindow
{
public:
    explicit LibraryFoldersWindow (LibraryView&);
    LibraryFoldersView& view() { return *folders; }
    void closeButtonPressed() override { setVisible (false); }
    bool keyPressed (const juce::KeyPress&) override;

private:
    LibraryFoldersView* folders = nullptr;
};

} // namespace kal
