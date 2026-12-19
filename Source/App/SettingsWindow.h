/*
    SettingsWindow - a window for settings (0002 amended: the studio, the
    keys, the Plug-in Manager, Library Folders, the Articulation Manager),
    holding a view of Kalibre's own (kf::ui, 0197).

    Since layer 7 of stage 5b (0197) it's a window of Kalibre's own: the Mac's
    NSWindow (kf::ui::MacWindow), Win32's (kf::ui::WindowsWindow) or X11's
    (kf::ui::LinuxWindow), no JUCE between the view and the screen; JUCE's
    DocumentWindow, the way back (KALIBRE_JUCE_WINDOWS=on), went in 0199's
    layer 7 (piece 6). Its native title bar and close button,
    resized no smaller than it was made to allow, closed (hidden) with the
    close button, Command-W (Ctrl+W) or Esc, the theme's ground behind the view.
*/

#pragma once

#include "Ui.h"
#include "Image.h"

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
    SettingsWindow (const kf::String& title, std::unique_ptr<kf::ui::View> content, int width, int height,
                    int minWidth = 360, int minHeight = 300, Kind kind = {});
    virtual ~SettingsWindow();
    SettingsWindow (const SettingsWindow&) = delete;
    SettingsWindow& operator= (const SettingsWindow&) = delete;

    // As JUCE's DocumentWindow's, which these windows were.
    void setVisible (bool);
    bool isVisible() const;
    void toFront (bool takeKeys);
    kf::String getName() const { return name; }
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
    kf::draw::Image snapshot (float scale) const;
    // What it shows, drawn onto any canvas (the snapshot's; a test's JUCE one, to compare).
    void paintTo (kf::draw::Canvas&) const;

    kf::ui::Window* ownWindow() const;           // Kalibre's own (0197 layer 7); nullptr only in a test's other window

    // The window it's in: Kalibre's own, or a test's (JUCE's DocumentWindow, to
    // compare with until 0199's piece 8, Tests/App/JuceWindows.h).
    struct Shown
    {
        virtual ~Shown() = default;
        virtual void setVisible (bool) = 0;
        virtual bool isVisible() const = 0;
        virtual void toFront (bool takeKeys) = 0;
        virtual juce::Rectangle<int> screenBounds() const = 0;
        virtual void setScreenBounds (juce::Rectangle<int>) = 0;
        virtual kf::ui::Window* own() { return nullptr; }
        virtual juce::Image picture (float) const { return {}; }   // a test's other window's
        bool escapeCloses = true;
        bool closable = true;   // none: no close button, and Command-W and Esc don't close it
        std::function<void()> closeAsked;   // none: hidden
        void close() { if (closeAsked) closeAsked(); else setVisible (false); }
        // Command-W (Ctrl+W elsewhere) or Esc: the window's closed (Esc only when it isn't left to the content).
        static bool closes (const kf::ui::Key&, bool escapeToo);
    };
    // The test program's other window (JUCE's), made in place of Kalibre's own while
    // it's set; never set in Kalibre: title, the view, size, smallest size, kind.
    using OtherWindow = std::function<std::unique_ptr<Shown> (const kf::String&, kf::ui::View&, int, int, int, int, Kind)>;
    static OtherWindow& otherWindowForTests();

private:
    kf::String name;
    std::unique_ptr<kf::ui::View> view;   // the content, inside `ground`
    struct Ground;
    std::unique_ptr<Ground> ground;
    Kind madeAs;
    std::unique_ptr<Shown> shown;          // last: goes first
};

} // namespace kal
