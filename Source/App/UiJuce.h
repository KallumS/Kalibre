// kf::ui carried by JUCE (stage 5b, layer 2, decision 0197): JUCE's keys and
// mouse turned into Kalibre's, and JuceView, the JUCE Component that puts a
// kf::ui::View on screen while the windows are JUCE's (layer 6 replaces it).
// docs/framework/ui.md.

#pragma once

#include "DrawJuce.h"
#include "Ui.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace kal::uikf
{
kf::ui::Key toKf (const juce::KeyPress&);
juce::KeyPress toJuce (const kf::ui::Key&);
inline kf::ui::Modifiers toKf (juce::ModifierKeys m) { return kf::ui::Modifiers (m.getRawFlags()); }
inline juce::ModifierKeys toJuce (kf::ui::Modifiers m) { return juce::ModifierKeys (m.flags); }
kf::ui::Mouse toKf (const juce::MouseEvent&);
kf::ui::Wheel toKf (const juce::MouseWheelDetails&);
juce::AccessibilityRole toJuce (kf::ui::Role);
inline kf::draw::Rect toKf (juce::Rectangle<int> r) { return { (float) r.getX(), (float) r.getY(), (float) r.getWidth(), (float) r.getHeight() }; }
inline juce::Rectangle<int> toJuce (kf::draw::Rect r)
{
    return juce::Rectangle<float> (r.x, r.y, r.w, r.h).getSmallestIntegerContainer();
}

// A JUCE Component inside a Kalibre view, until it's Kalibre's own (its
// buttons and lists, layer 4): placed, shown and hidden as a view is.
// `Foreign rest { restButton }; add (rest);`
class Foreign : public kf::ui::View
{
public:
    explicit Foreign (juce::Component& c) : component (c) {}
    juce::Component& component;
};

// Where a view is, as JUCE's Rectangle (its own place, from 0, 0), for a view's
// layout code that still works in JUCE's rectangles.
inline juce::Rectangle<int> area (const kf::ui::View& v) { return { 0, 0, v.getWidth(), v.getHeight() }; }

// A kf::ui::View on screen in a JUCE Component, and its children each in one of
// their own, made as they're added. The view isn't owned; it outlives this.
class JuceView : public juce::Component, private kf::ui::Peer
{
public:
    explicit JuceView (kf::ui::View&);
    ~JuceView() override;
    kf::ui::View& view;
    // The child carrying a child view (nullptr if it isn't one of this one's).
    JuceView* carrierOf (const kf::ui::View&) const;
    // On the graphics card when it's quicker (0196), for heavy views.
    void drawOnCard (bool on) { onCard = on; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void moved() override;
    void visibilityChanged() override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent& e) override { view.mouseMove (toKf (e)); }
    void mouseEnter (const juce::MouseEvent& e) override { view.mouseEnter (toKf (e)); }
    void mouseExit (const juce::MouseEvent& e) override { view.mouseExit (toKf (e)); }
    void mouseDown (const juce::MouseEvent& e) override { view.mouseDown (toKf (e)); }
    void mouseDrag (const juce::MouseEvent& e) override { view.mouseDrag (toKf (e)); }
    void mouseUp (const juce::MouseEvent& e) override { view.mouseUp (toKf (e)); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { view.mouseDoubleClick (toKf (e)); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress& k) override { return view.keyPressed (toKf (k)); }
    void focusGained (FocusChangeType) override { view.keysGained(); }
    void focusLost (FocusChangeType) override { view.keysLost(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    std::vector<std::unique_ptr<JuceView>> kids;
    struct ForeignPeer;
    std::vector<std::unique_ptr<ForeignPeer>> foreign;
    bool placing = false;   // JUCE moved it: not told back
    bool onCard = false;
    CardDrawing card;

    void placed() override;
    void shown() override;
    void redraw (kf::draw::Rect) override;
    void childAdded (kf::ui::View&, int index) override;
    void childRemoved (kf::ui::View&) override;
    void giveKeys() override { grabKeyboardFocus(); }
    bool holdsKeys() const override { return hasKeyboardFocus (false); }
    void described() override;
    void flagsChanged() override;
};
// A view and its carrier in one, for a JUCE parent that holds its children by
// value while the views move across a file at a time: `Carried<MetersView>
// meters { c };` is a Component, and meters.get() the view.
template <typename V>
struct Holding
{
    template <typename... Args> explicit Holding (Args&&... args) : held (std::forward<Args> (args)...) {}
    V held;
};

template <typename V>
class Carried : private Holding<V>, public JuceView
{
public:
    template <typename... Args>
    explicit Carried (Args&&... args) : Holding<V> (std::forward<Args> (args)...), JuceView (Holding<V>::held) {}
    V& get() { return Holding<V>::held; }
    V* operator->() { return &get(); }
};
} // namespace kal::uikf
