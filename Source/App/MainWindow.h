/*
    MainWindow - Kalibre's one window (decision 0002): the main view in it.

    Since layer 7 of stage 5b (0197) it's a window of Kalibre's own: the Mac's
    NSWindow (kf::ui::MacWindow), Win32's (kf::ui::WindowsWindow) or X11's
    (kf::ui::LinuxWindow), MainView straight in it, no JUCE between the view
    and the screen. With KALIBRE_JUCE_WINDOWS=on it's JUCE's DocumentWindow as
    before, MainView carried by MainComponent. Either way: its native title
    bar with the song's name, every button, no smaller than 900 by 560, its
    close button quitting (asking to save first), the keys Kalibre's.
*/

#pragma once

#include "MainComponent.h"

#include <memory>

namespace kf::ui { class Window; }

namespace kal
{

class MainWindow
{
public:
    explicit MainWindow (Controller&, bool askFirstRun = true);
    ~MainWindow();
    MainWindow (const MainWindow&) = delete;
    MainWindow& operator= (const MainWindow&) = delete;

    MainView& view();

    // The Mac's menu bar: Kalibre's menus (MainView::menuFor), shown by the Mac
    // itself with KALIBRE_OWN_MENUS=on (0197, layer 3), otherwise by JUCE's.
    void useMenuBar();

    void setVisible (bool);
    bool isVisible() const;
    juce::String getName() const;   // its title: the song's name, and Edited
    // A key as the window takes it with nothing in it focused (after a dialog
    // closes): Kalibre's own keys, so a shortcut works without a click first.
    bool keyPressed (const kf::ui::Key&);

    kf::ui::Window* ownWindow() const;           // nullptr when it's JUCE's
    juce::Component* juceWindow() const;         // nullptr when it's Kalibre's own

    struct Shown;   // the window it's in: Kalibre's own or JUCE's

private:
    std::unique_ptr<Shown> shown;
    juce::PopupMenu extraAppMenu;
};

} // namespace kal
