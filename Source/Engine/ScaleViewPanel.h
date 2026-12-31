/*
    ScaleView's window, Kalibre's own (0199, layer 4): the original's
    PluginEditor (KallumS/ScaleView) written again as a view of Kalibre's own.
    Twelve circles, five on top for an octave's black keys and seven below for
    the white, the scale's notes lit; the key's name under them, or the chord
    being played. A click opens the scale list, a right-click the options; S
    or Return and O do the same from the keys. A screen reader hears it as a
    picture with a caption: the key, and what's being played.

    It keeps its shape, twice as wide as tall, centred in whatever it's given.
    Its colours are ScaleView's own, as the original's are, not the theme's.
*/

#pragma once

#include "Lively.h"
#include "ScaleViewDevice.h"
#include "Ui.h"

#include <array>

namespace kal
{

class ScaleViewPanel : public kf::ui::View
{
public:
    explicit ScaleViewPanel (ScaleViewDevice&);

    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void mouseUp (const kf::ui::Mouse&) override;
    bool keyPressed (const kf::ui::Key&) override;

    // Which menu a key opens: S or Return the scale list, O the options; none
    // with Command, Ctrl or Alt held.
    enum class KeyMenu { none, scales, options };
    static KeyMenu menuForKey (const kf::ui::Key&);

    // Nothing under this many points; a circle too small to hold a name at that size shows none.
    static constexpr float minimumTextSize = 10.0f;
    static constexpr float minimumNameRadius = 9.0f;

    void showScaleMenu();
    void showOptionsMenu();
    // What's sounding, or the selection, changed since it last looked: drawn again. A
    // note's ring comes and goes at once; the chord's name waits for the notes to settle
    // (Core/HeldNotes.h, 0249).
    void look();
    void look (double nowMs);   // at a time of its own, for the tests to keep

private:
    void ringNotes();
    void nameChord();   // from the notes that have settled
    struct Layout { float originX, step, radius, topY, bottomY, labelY, labelHeight, boxWidth; };
    Layout layout() const;
    void drawCircle (kf::draw::Canvas&, float x, float y, float radius, int pitchClass,
                     const scaleview::Key&, kf::draw::Colour highlight) const;

    ScaleViewDevice& device;
    ScaleViewDevice::HeldMask lastHeld { 0, 0 };
    scaleview::ChordSettle settle;
    int lastChanges = 0;
    std::array<bool, 12> heldClasses {};
    std::string chordLabel;   // empty when nothing is held
    theme::Passing passing { *this };   // from one scale to the next (0207)
};

} // namespace kal
