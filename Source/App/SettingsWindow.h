/*
    SettingsWindow - a window for settings (0002 amended: the studio, the
    keys, the Plug-in Manager, Library Folders, the Articulation Manager),
    holding a view of Kalibre's own (kf::ui, 0197).

    Since layer 7 of stage 5b (0197) it's a window of Kalibre's own: the Mac's
    NSWindow (kf::ui::MacWindow), Win32's (kf::ui::WindowsWindow) or X11's
    (kf::ui::LinuxWindow), no JUCE between the view and the screen. With
    KALIBRE_JUCE_WINDOWS=on it's JUCE's DocumentWindow as before, the view
    carried by a JuceView. Either way: its native title bar and close button,
    resized no smaller than it was made to allow, closed (hidden) with the
    close button, Command-W (Ctrl+W) or Esc, the theme's ground behind the view.
*/

#pragma once

#include "Ui.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace kf::ui { class Window; }

namespace kal
{

// What kind of window: resizable, with a close button, kept in front of
// the others (JUCE's setAlwaysOnTop: a plug-in's picture being taken).
struct WindowKind { bool resizable = true, closable = true, inFront = false; };

class SettingsWindow
{
public:
    using Kind = WindowKind;
    SettingsWindow (const juce::String& title, std::unique_ptr<kf::ui::View> content, int width, int height,
                    int minWidth = 360, int minHeight = 300, Kind kind = {});
    virtual ~SettingsWindow();
    SettingsWindow (const SettingsWindow&) = delete;
    SettingsWindow& operator= (const SettingsWindow&) = delete;

    // As JUCE's DocumentWindow's, which these windows were.
    void setVisible (bool);
    bool isVisible() const;
    void toFront (bool takeKeys);
    juce::String getName() const { return name; }
    int getWidth() const;
    int getHeight() const;
    void setSize (int width, int height);
    juce::Rectangle<int> getScreenBounds() const;   // its content, on the screen
    void centreAroundComponent (juce::Component*, int width, int height);
    void centreAround (juce::Rectangle<int> screenArea, int width, int height);   // the main window's, Kalibre's own or JUCE's
    void centreWithSize (int width, int height);   // as JUCE's: in the middle of its screen, that size
    void setTopLeftPosition (juce::Point<int>);   // its content's, on the screen

    // Esc closes it unless told it's the content's (the Battle Pass's game);
    // Command-W always does.
    void setClosedByEscape (bool);
    const Kind& kind() const { return madeAs; }
    // What its close button, Command-W (and Esc) do; none: it's hidden.
    void setOnClose (std::function<void()>);

    // The colours or the text size changed (0132): drawn again, laid out again.
    void themeChanged();

    kf::ui::View& content() { return *view; }
    // What it shows, as a picture this many pixels a point (the guide's, KalibreRender).
    juce::Image snapshot (float scale) const;

    // Kalibre's own window (0197 layer 7), unless KALIBRE_JUCE_WINDOWS=on.
    static bool juceWindows();
    kf::ui::Window* ownWindow() const;           // nullptr when it's JUCE's
    juce::Component* juceWindow() const;         // nullptr when it's Kalibre's own

    struct Shown;   // the window it's in: Kalibre's own or JUCE's

private:
    juce::String name;
    std::unique_ptr<kf::ui::View> view;   // the content, inside `ground`
    struct Ground;
    std::unique_ptr<Ground> ground;
    Kind madeAs;
    std::unique_ptr<Shown> shown;          // last: goes first
};

} // namespace kal
