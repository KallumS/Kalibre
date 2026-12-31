// ScaleView's window, Kalibre's own (0199, layer 4): as the original's
// PluginEditor.cpp draws and answers, on Kalibre's own view.
#include "ScaleViewPanel.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Clock.h"
#include "Menu.h"
#include "Theme.h"
#include "Uikf.h"

#include <algorithm>
#include <cmath>

namespace kal
{
using kf::draw::Colour;
using kf::draw::Rect;

namespace
{
constexpr float iconAspect = 2.0f;   // its shape, kept, centred in whatever it's given

// Kalibre's own colours, read as they're drawn, so it follows the theme chosen (0205). In
// Kalibre's first theme they're the original's.
const Colour& background = theme::ground;
const Colour& unlit = theme::rule;
const Colour& edge = theme::scrollGrab;       // an unlit circle's rim
const Colour& label = theme::textOnRaised;
const Colour& nameUnlit = theme::text;        // on an unlit circle
const Colour& nameLit = theme::ink;           // on a lit one
const Colour& chord = theme::playhead;        // stronger than a scale's name
// The ring round a played note: the accent, but where that's too close to a light ground to see.
Colour held() { return theme::contrast (theme::accent, theme::ground) >= 3.0 ? theme::accent : theme::text; }

Colour highlightColour (int index)
{
    const auto& h = scaleview::highlights[(size_t) std::clamp (index, 0, (int) scaleview::highlights.size() - 1)];
    return Colour (0xff000000u | ((uint32_t) h.red << 16) | ((uint32_t) h.green << 8) | (uint32_t) h.blue);
}

// The original's face: Windows' own interface face, Segoe UI, on Windows (on
// every Windows Kalibre runs on, as on every one since Vista); JUCE's default
// sans-serif on the Mac and Linux (its ScaleViewEditor::systemFaces).
kf::String face()
{
   #if KF_WINDOWS
    return "Segoe UI";
   #else
    return {};
   #endif
}

// The original sizes its words as JUCE's fonts are sized, by their whole
// height (ascent and descent); Kalibre's by points. The one from the other,
// as the drawing's own measurer has it, in the original's face.
kf::draw::Font fontOfHeight (float height)
{
    static constexpr float probe = 100.0f;
    kf::draw::Font f;
    f.height = probe;
    f.face = face();
    const float whole = kf::draw::measurer().layOut ({}, f).height();   // the font's own, no text's
    f.height = whole > 0 ? height * probe / whole : height;
    return f;
}

kf::String said (const std::string& s) { return kf::String (s.c_str()); }

// The original's menu numbers, so an item answers what it did: a scale's is
// scaleBase + its number * 100 + its root's.
enum { clearScaleId = 1, randomScaleId, showNoteNamesId, simpleNamesId, highlightBase = 100, scaleBase = 1000 };
} // namespace

ScaleViewPanel::ScaleViewPanel (ScaleViewDevice& d) : device (d)
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    // The audio thread can't tell the window anything safely, so it looks, each frame.
    onEachFrame ([this] { look(); });
    lastHeld = device.getHeldMask();
    lastChanges = device.changes();
    settle.settleAt (lastHeld);   // notes already sounding are named at once
    ringNotes();
    nameChord();
}

void ScaleViewPanel::look() { look (kf::time::msCounterHiRes()); }

void ScaleViewPanel::look (double nowMs)
{
    const auto mask = device.getHeldMask();
    const int changes = device.changes();
    const bool notesChanged = mask != lastHeld, keyChanged = changes != lastChanges;
    lastHeld = mask;
    lastChanges = changes;
    if (notesChanged) ringNotes();
    const bool settledNow = settle.look (mask, nowMs);
    if (settledNow || keyChanged) nameChord();
    if (notesChanged || settledNow || keyChanged) repaint();
}

void ScaleViewPanel::ringNotes()
{
    heldClasses = {};
    for (const int n : ScaleViewDevice::notesIn (lastHeld)) heldClasses[(size_t) (n % 12)] = true;
}

void ScaleViewPanel::nameChord()
{
    const auto notes = ScaleViewDevice::notesIn (settle.settled());
    const auto key = device.getKey();
    chordLabel = scaleview::chordName (notes, key);
    // Heard as a picture with a caption: the key, and what's being played.
    auto title = "ScaleView: " + key.label;
    if (! chordLabel.empty()) title += ", playing " + chordLabel;
    if (said (title) != heardTitle()) describe (kf::ui::Role::image, said (title));
}

ScaleViewPanel::Layout ScaleViewPanel::layout() const
{
    const auto width = bounds().w, height = bounds().h;
    const auto boxWidth = std::min (width, height * iconAspect);
    const auto boxHeight = std::min (height, width / iconAspect);
    const auto originX = (width - boxWidth) * 0.5f;
    const auto originY = (height - boxHeight) * 0.5f;
    const auto step = boxWidth / 7.0f;   // one white key's room
    const auto labelHeight = boxHeight * 0.20f;
    const auto radius = std::min (step * 0.40f, (boxHeight - labelHeight) * 0.20f);
    return { originX, step, radius,
             originY + (boxHeight - labelHeight) * 0.33f,
             originY + (boxHeight - labelHeight) * 0.76f,
             originY + boxHeight - labelHeight,
             labelHeight, boxWidth };
}

void ScaleViewPanel::drawCircle (kf::draw::Canvas& g, float x, float y, float radius, int pitchClass,
                                 const scaleview::Key& key, Colour highlight) const
{
    const bool lit = key.lit[(size_t) pitchClass];
    auto inner = radius;
    if (! lit)
    {
        // A rim, so a dark circle on the dark ground still shows where the note sits.
        g.setColour (edge);
        g.fillEllipse ({ x - radius, y - radius, radius * 2.0f, radius * 2.0f });
        inner = radius - std::max (1.0f, radius / 12.0f);
    }
    g.setColour (lit ? highlight : unlit);
    g.fillEllipse ({ x - inner, y - inner, inner * 2.0f, inner * 2.0f });

    if (heldClasses[(size_t) pitchClass])
    {
        // Outside the circle, so it stands against the ground: always the same colour.
        g.setColour (held());
        g.drawEllipse ({ x - radius - 2.0f, y - radius - 2.0f, (radius + 2.0f) * 2.0f, (radius + 2.0f) * 2.0f }, 1.5f);
    }

    if (! device.getShowNoteNames() || radius < minimumNameRadius) return;
    const auto& name = key.names[(size_t) pitchClass];
    // "Bbb" fits the same circle as "B".
    const float fit = name.length() >= 3 ? 0.62f : (name.length() == 2 ? 0.80f : 0.95f);
    g.setFont (fontOfHeight (std::max (minimumTextSize, radius * fit)));
    g.setColour (lit ? nameLit : nameUnlit);
    g.drawText (said (name), { x - radius, y - radius, radius * 2.0f, radius * 2.0f }, kf::draw::centred, false);
}

void ScaleViewPanel::paint (kf::draw::Canvas& g)
{
    g.setColour (background);
    g.fillAll();
    const auto l = layout();
    const auto key = device.getKey();
    const auto highlight = highlightColour (device.getHighlightIndex());

    // Above, the five black keys, over the gaps between the white ones; below, the seven white.
    for (size_t i = 0; i < scaleview::blackPitches.size(); ++i)
        drawCircle (g, l.originX + (float) scaleview::blackSlots[i] * l.step, l.topY, l.radius, scaleview::blackPitches[i], key, highlight);
    for (size_t i = 0; i < scaleview::whitePitches.size(); ++i)
        drawCircle (g, l.originX + ((float) i + 0.5f) * l.step, l.bottomY, l.radius, scaleview::whitePitches[i], key, highlight);

    if (l.labelHeight > 6.0f)
    {
        const bool showingChord = ! chordLabel.empty();
        g.setFont (fontOfHeight (std::max (minimumTextSize, l.labelHeight * 0.62f)));
        g.setColour (showingChord ? chord : label);
        g.drawText (said (showingChord ? chordLabel : key.label), { l.originX, l.labelY, l.boxWidth, l.labelHeight }, kf::draw::centred, false);
    }
    passing.paint (g);
}

void ScaleViewPanel::resized()
{
    device.setEditorSize ((int) bounds().w, (int) bounds().h);
}

void ScaleViewPanel::mouseUp (const kf::ui::Mouse& m)
{
    if (m.isPopupMenu()) showOptionsMenu();
    else showScaleMenu();
}

ScaleViewPanel::KeyMenu ScaleViewPanel::menuForKey (const kf::ui::Key& key)
{
    const auto mods = key.modifiers();
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()) return KeyMenu::none;
    // A letter's code is its capital; the character may be missing.
    const char32_t typed = key.character() != 0 ? key.character() : (char32_t) key.code();
    const char32_t c = (typed >= U'A' && typed <= U'Z') ? typed + 32 : typed;
    if (c == U's' || key.code() == kf::ui::Key::enter) return KeyMenu::scales;
    if (c == U'o') return KeyMenu::options;
    return KeyMenu::none;
}

bool ScaleViewPanel::keyPressed (const kf::ui::Key& key)
{
    switch (menuForKey (key))
    {
        case KeyMenu::scales: showScaleMenu(); return true;
        case KeyMenu::options: showOptionsMenu(); return true;
        case KeyMenu::none: break;
    }
    return false;   // for Kalibre's keys
}

void ScaleViewPanel::showScaleMenu()
{
    kf::ui::Menu menu;
    menu.addItem (kf::ui::Menu::Item ("Clear Scale").setID (clearScaleId).setTicked (device.getScaleIndex() < 0).setAction ([this] { passing.take(); device.clearScale(); look(); passing.go(); }));
    menu.addSeparator();
    for (size_t s = 0; s < scaleview::scales.size(); ++s)
    {
        kf::ui::Menu roots;
        for (size_t r = 0; r < scaleview::roots.size(); ++r)
        {
            const bool ticked = (int) r == device.getRootIndex() && (int) s == device.getScaleIndex();
            roots.addItem (kf::ui::Menu::Item (kf::String (scaleview::roots[r].name) + " " + scaleview::scales[s].name)
                               .setID (scaleBase + (int) s * 100 + (int) r).setTicked (ticked)
                               .setAction ([this, r, s] { passing.take(); device.setScale ((int) r, (int) s); look(); passing.go(); }));
        }
        menu.addSubMenu (scaleview::scales[s].name, roots);
    }
    uikf::show (menu, this);   // beside it, as the original's (the Mac's own menu by default)
}

void ScaleViewPanel::showOptionsMenu()
{
    kf::ui::Menu menu;
    menu.addItem (kf::ui::Menu::Item ("Choose a Random Scale").setID (randomScaleId).setAction ([this] { passing.take(); device.setRandomScale(); look(); passing.go(); }));
    menu.addSeparator();
    menu.addItem (kf::ui::Menu::Item ("Show Note Names").setID (showNoteNamesId).setTicked (device.getShowNoteNames())
                      .setAction ([this] { passing.take(); device.setShowNoteNames (! device.getShowNoteNames()); look(); passing.go(); }));
    menu.addItem (kf::ui::Menu::Item ("Simplify Note Names").setID (simpleNamesId).setTicked (device.getSimpleNames())
                      .setAction ([this] { passing.take(); device.setSimpleNames (! device.getSimpleNames()); look(); passing.go(); }));
    kf::ui::Menu colours;
    for (size_t i = 0; i < scaleview::highlights.size(); ++i)
        colours.addItem (kf::ui::Menu::Item (scaleview::highlights[i].name).setID (highlightBase + (int) i)
                             .setTicked ((int) i == device.getHighlightIndex())
                             .setAction ([this, i] { passing.take(); device.setHighlightIndex ((int) i); look(); passing.go(); }));
    menu.addSubMenu ("Highlight Colour", colours);
    uikf::show (menu, this);   // beside it, as the original's (the Mac's own menu by default)
}

} // namespace kal
