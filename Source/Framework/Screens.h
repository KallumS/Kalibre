/*
    kf::ui's screens (0199 layer 7, piece 6, step 11): the computer's screens as
    JUCE's Desktop::getDisplays found them, the pointer's place on them and
    whether Kalibre is in front (JUCE's Process::isForegroundProcess), each
    system's own, held to JUCE's in Tests/App/TestOwnScreens.cpp.

    On the Mac, NSScreen's (the first the main one; its visible frame, below the
    menu bar and beside the Dock, its usable area; its notch's insets). On
    Windows, each monitor's area and work area in pixels, and its dots per inch
    over 96 its scale, turned into points as JUCE lays them side by side (the
    one at 0, 0 first, each touching it after). On Linux, X's XRandR outputs (the
    primary first), their scale Kalibre's own window's (GDK_SCALE, else the dots
    per inch over 96, rounded), the whole screen usable, as JUCE's.
    docs/framework/ui.md.
*/

#pragma once

#include "Draw.h"

#include <cmath>
#include <optional>
#include <vector>

namespace kf::ui
{
// One screen (JUCE's Displays::Display).
struct Screen
{
    draw::Rect area;         // the whole screen, in points (JUCE's logicalBounds)
    draw::Rect userArea;     // what windows may use: less the menu bar, Dock or taskbar (userBounds)
    draw::IntRect pixels;    // the whole screen in the system's pixels (physicalBounds)
    double scale = 1;        // pixels a point
    double dpi = 96;         // dots per inch
    bool main = false;       // the main screen (the first)
    struct Insets { int top = 0, left = 0, bottom = 0, right = 0; } safe;   // a notch's (safeAreaInsets)
    // The usable area in whole points, x, y, width and height each rounded as JUCE rounds them (its userArea).
    draw::IntRect usable() const
    {
        return { (int) std::nearbyint (userArea.x), (int) std::nearbyint (userArea.y), (int) std::nearbyint (userArea.w), (int) std::nearbyint (userArea.h) };
    }
};

// Every screen, the main one first, as the system says now.
std::vector<Screen> screens();

// Windows: asks, once, for sharp drawing on every screen (per-monitor DPI awareness,
// version 2, as JUCE asked), so Windows neither stretches Kalibre's windows nor says every
// screen is 96 dots an inch. screens() and the first window ask; elsewhere it does nothing.
void askForSharpScreens();
std::optional<Screen> mainScreen();
// The screen a point is on, or the one whose middle is nearest (JUCE's getDisplayForPoint).
std::optional<Screen> screenAt (draw::Point);
// The screen most of a rectangle is on (JUCE's getDisplayForRect).
std::optional<Screen> screenFor (draw::IntRect);
// A point in the system's pixels turned into points, by the screen it's on (physicalToLogical).
draw::Point pointsOf (draw::Point pixels, const std::vector<Screen>&);

// Where the pointer is on the screen now, in points (JUCE's Desktop::getMousePosition).
draw::Point pointerNow();
// Whether a mouse button is held now, asked of the system (JUCE's getCurrentModifiersRealtime).
bool buttonsHeldNow();
// Whether Kalibre is the program in front (JUCE's Process::isForegroundProcess): on Linux,
// whether one of its own windows was last told it has the keys, as JUCE's peers were.
bool inFront();
void noteActive (bool);   // a window of Kalibre's own given the keys, or not (Linux's)

// Laid out from what the system says, as JUCE's Displays do (tests): the screens in
// pixels with their scales turned into points (updateToLogical), and the lookups.
std::vector<Screen> inPoints (std::vector<Screen> inPixels);
std::optional<Screen> screenAt (draw::Point, const std::vector<Screen>&);
std::optional<Screen> screenFor (draw::IntRect, const std::vector<Screen>&);
} // namespace kf::ui
