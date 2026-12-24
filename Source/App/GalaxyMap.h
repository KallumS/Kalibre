/*
    GalaxyMap - what a browser tab holds, as a map to move around (0213): the
    Map button in Plug-ins, Presets, Patches and Sounds.

    Everything's in one place on a flat map: things that belong together in a
    round cluster (a maker's plug-ins, a library's patches, a folder's
    sounds), and those clusters in a galaxy (instruments, a player, a folder).
    From far off each thing's a star; nearer, its name, and its picture or its
    waveform. Drag or scroll to move, pinch to zoom, click to choose (a sound
    plays), double-click for what a double-click in the list does.

    The map knows nothing of plug-ins or patches: the browser says what's in
    it and what a click does (`Subject`). Where things go is Galaxy.h's.
*/

#pragma once

#include "Declared.h"
#include "Galaxy.h"
#include "Lively.h"
#include "SettingsWindow.h"
#include "Theme.h"
#include "Uikf.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kal
{

class GalaxyMap : public kf::ui::View, private kf::Timer
{
public:
    struct Thing
    {
        std::string key;               // which it is, whatever else changes
        kf::String name, under;        // under its name, smaller; may be empty
        kf::String galaxy, cluster;    // the two it's in; the same words are the same one
        bool favourite = false;
        bool operator== (const Thing&) const = default;
    };
    enum class Drawn { nothing, done, later, rough };   // rough: drawn, and better once it's read
    struct Subject
    {
        kf::String title, one, many;   // "Map of Plug-ins", "plug-in", "plug-ins"
        kf::String none;               // what's said when there's nothing
        kf::String doubleClick;        // what one does: "to add it to the chosen track"
        bool tall = false;             // room for a picture over each name
        float pictureHigh = 0;         // of a cell 176 wide, when tall
        std::function<std::vector<Thing>()> things;
        std::function<void (const std::string& key)> choose, open, menu;   // a click, a double-click, a right-click
        // Draws what goes over a name, if there's anything. `now`: it may be read from the
        // disk this time (for a moment at each frame); not, and it says `later`.
        std::function<Drawn (Pen&, const std::string& key, kf::draw::Rect, float opacity, bool now)> picture;
        std::function<float (const std::string& key)> playing;             // 0 to 1 through it, or less than 0
        std::function<void()> shut;                                        // the pictures can go
    };

    explicit GalaxyMap (Subject);
    ~GalaxyMap() override;

    void refresh();                      // what's in the tab changed: asked again
    void look (const kf::String&);       // these words' things stand out, the others dim
    int found() const { return matches; }
    int timesAsked() const { return asked; }   // for everything in it (tests)
    int size() const { return (int) things.size(); }
    void nextFound();                    // chosen and flown to, one after another
    void fit();                          // all of it in view
    void zoomBy (float factor);          // about the middle
    bool openChosen();                   // as a double-click does
    const Subject& subject() const { return about; }
    const std::string& chosenKey() const { return chosen; }
    std::function<void()> onChange;      // how many are found, or there are

    // Where things are now, in the view (also for tests).
    std::optional<kf::draw::Rect> cellOf (const std::string& key) const;
    std::optional<kf::draw::Point> starOf (const std::string& key) const;   // where its star's drawn, trailing included
    float zoom() const { return seen.zoom; }
    bool namesShown() const { return nearness() > 0.0f; }   // near enough to read
    void settle();                       // a flight's end, now
    bool trailing() const { return trail.x != 0.0f || trail.y != 0.0f || speed.x != 0.0f || speed.y != 0.0f; }

    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void visibilityChanged() override;
    void themeChanged() override { glows.clear(); repaint(); }
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseDoubleClick (const kf::ui::Mouse&) override;
    void mouseMove (const kf::ui::Mouse&) override;
    void mouseExit (const kf::ui::Mouse&) override;
    void mouseWheel (const kf::ui::Mouse&, const kf::ui::Wheel&) override;
    void mouseMagnify (const kf::ui::Mouse&, float) override;
    bool keyPressed (const kf::ui::Key&) override;
    std::optional<kf::String> spokenValue() const override;

private:
    struct Eye { double x = 0, y = 0; float zoom = 1; };   // the map's point in the middle, and points to its unit
    struct Star { int thing = 0; galaxy::Point at; bool lit = true; };
    struct Cluster { kf::String name; int galaxy = 0; std::vector<int> stars; galaxy::Disc disc; };
    struct Home { kf::String name; int count = 0; galaxy::Disc disc; };

    Subject about;
    std::vector<Thing> things;
    std::vector<Star> stars;             // one to a thing, in the same order
    std::vector<Cluster> clusters;
    std::vector<Home> homes;
    std::map<std::string, int> byKey;
    galaxy::Cells cells;
    kf::draw::Rect extent;               // round every cluster, in the map's units

    Eye seen, from, to;
    kf::ui::Motion flight;
    // Panned, the map goes with the hand, and what's on it trails a little, each thing by its own
    // depth, then swings to rest (0215): how far behind, in points on the view, and how fast.
    kf::draw::Point trail, speed;
    kf::ui::Motion swing;                // its clock: a minute, begun again for as long as it takes
    float swungAt = 0;
    bool placed = false, moved = false;  // seen once; and by hand since
    kf::String sought;
    int matches = 0, favourites = 0, asked = 0;
    std::string chosen, over;
    std::string downOn;                  // the one under a press, so a click's on what was seen there
    std::string pressed;                 // the one a click chose, so a double-click's second opens only that
    std::optional<Eye> grabbed;          // a drag's start
    std::map<std::uint32_t, kf::draw::PictureRef> glows;
    bool waiting = false;                // a picture's still to be read

    void arrange();
    void match();
    bool matching (const Thing&) const;
    Eye fitted() const;
    Eye limited (Eye) const;
    void show (Eye);
    void pan (Eye);                      // by hand: shown there, what's on it trailing
    void swings();
    kf::draw::Point behind (kf::draw::Point, float depth) const;   // 0: goes with the map; 1: left where it was
    float depthOf (int thing) const;
    kf::draw::Rect cellNow (int thing) const;                      // as it's drawn, trailing
    void flyTo (Eye);
    void flyTo (int thing);
    void flyTo (const galaxy::Disc&);
    void zoomAt (kf::draw::Point, float factor);
    float nearness() const;              // 0: stars; 1: names
    kf::draw::Point onView (galaxy::Point) const;
    kf::draw::Rect cell (int thing) const;
    kf::draw::Point starPoint (int thing) const;   // scattered from its place while it's far off
    int at (kf::draw::Point) const;      // the thing there, or -1
    int clusterAt (kf::draw::Point) const;
    void chooseThing (int);
    void step (int dx, int dy);          // the arrows
    kf::draw::Colour colourOf (int galaxy) const;
    const kf::draw::PictureRef& glow (kf::draw::Colour);
    void paintStars (Pen&, const Cluster&, float opacity, int every, int everyMarked);
    void paintNames (Pen&, const Cluster&, float opacity, std::uint32_t until);
    void paintLabels (Pen&);
    void timerCallback() override;       // a sound playing, and pictures still to read
};

// The map with its search box and buttons, as a window shows it.
class GalaxyMapPanel : public kf::ui::Declared
{
public:
    GalaxyMapPanel (GalaxyMap::Subject, const kf::String& words);
    GalaxyMap& map() { return shown; }
    void look (const kf::String&);
    void paint (kf::draw::Canvas&) override;

private:
    GalaxyMap shown;
    kf::String sought;
    kf::ui::Part shows() override;
    kf::draw::IntRect room() const override;
};

class GalaxyMapWindow : public SettingsWindow
{
public:
    GalaxyMapWindow (GalaxyMap::Subject, const kf::String& words);
    ~GalaxyMapWindow() override = default;
    GalaxyMapPanel& panel() { return *held; }
    GalaxyMap& map() { return held->map(); }

private:
    GalaxyMapPanel* held = nullptr;
};

} // namespace kal
