/*
    MainWindow - Kalibre's one window (decision 0002): the main view in it.

    Since layer 7 of stage 5b (0197) it's a window of Kalibre's own: the Mac's
    NSWindow (kf::ui::MacWindow), Win32's (kf::ui::WindowsWindow) or X11's
    (kf::ui::LinuxWindow), MainView straight in it, no JUCE between the view
    and the screen (JUCE's DocumentWindow, the way back with
    KALIBRE_JUCE_WINDOWS=on, went in 0199's layer 7, piece 6). Its native title
    bar with the song's name, every button, no smaller than 900 by 560, its
    close button quitting (asking to save first), the keys Kalibre's.
*/

#pragma once

#include "MainView.h"

#include <memory>

namespace kf::ui { class Window; }

namespace kal
{
namespace theme { class LookAndFeel; }

class MainWindow
{
public:
    explicit MainWindow (Controller&, bool askFirstRun = true);
    ~MainWindow();
    MainWindow (const MainWindow&) = delete;
    MainWindow& operator= (const MainWindow&) = delete;

    MainView& view();

    // The Mac's menu bar: Kalibre's menus (MainView::menuFor), shown by the Mac
    // itself (0197 layer 3; JUCE's way back gone in 0199's layer 7).
    void useMenuBar();

    void setVisible (bool);
    bool isVisible() const;
    kf::String getName() const;   // its title: the song's name, and Edited
    // A key as the window takes it with nothing in it focused (after a dialog
    // closes): Kalibre's own keys, so a shortcut works without a click first.
    bool keyPressed (const kf::ui::Key&);

    kf::ui::Window* ownWindow() const;           // Kalibre's own window it's in

    struct Shown;   // the window it's in

private:
    // Kalibre's own look (theme::LookAndFeel), made before anything is drawn in it, unless
    // one is there already (the tests' and tools' own). The window brings it, so Kalibre
    // can't open without it (Builds 905 to 933 did: the UAT of 21 December).
    std::unique_ptr<theme::LookAndFeel> look;
    std::unique_ptr<Shown> shown;
};

} // namespace kal
