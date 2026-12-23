/*
    Mixer - every track's channel strip, in the lower zone: volume, pan,
    mute, solo, mono, its meter, its sends, where its sound goes. Folders and
    returns are strips like any other, then the master, then the Cue track
    (decision 0051). Each track's 1 to 4 buttons choose its version (decision
    0050); Shift-click strips to choose several and switch them together.
*/

#pragma once

#include "Messages.h"
#include "OwnedArray.h"
#include <map>
#include <set>

#include "Controller.h"
#include "Lively.h"
#include "Theme.h"
#include "Uikf.h"

namespace kal
{

class ChannelStrip;

// The master's loudness (decision 0033): momentary, short-term, integrated,
// range, true peak and correlation, with the history of the short-term reading.
// Kalibre's own views (kf::ui, 0197, layer 2), the mixer and its strips; their
// controls, and the scrolling strip of tracks, JUCE's until layer 4.
class LoudnessPanel : public kf::ui::View
{
public:
    explicit LoudnessPanel (Controller&);
    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void tick();
    double truePeakShown() const { return tp; }   // tests

private:
    Controller& c;
    theme::HouseButton reset { "Reset", "Start measuring the integrated loudness and range again." };
    std::vector<float> history;   // short-term, once a tick
    double m = -100, s = -100, i = -100, lra = 0, tp = -100, corr = 0;
    int songSeen = 0;
    uikf::Children jucePart { *this };
};

class Mixer : public kf::ui::View, private kf::ChangeListener, private kf::Timer
{
public:
    explicit Mixer (Controller&);
    ~Mixer() override;
    void paint (kf::draw::Canvas&) override;
    void paintOver (kf::draw::Canvas&) override;
    void resized() override;
    // Where a track's strip can be seen in the mixer: clipped to the scrolling
    // part when it's in it (tests: the master's is always all there, the UAT).
    kf::draw::IntRect stripShown (Id) const;
    Id stripIdOf (const kf::ui::View&) const;   // the track whose strip this is, or 0 (tests)

private:
    Controller& c;
    kf::ui::View strip;          // the tracks' strips, side by side
    theme::Viewport viewport;    // Kalibre's own (0197 layer 4): scrolls them
    using Strip = ChannelStrip;
    kf::OwnedArray<Strip> strips;
    LoudnessPanel loudness;
    kf::String shape;
    int songSeen = 0;
    // Thousands of tracks (0175): strips are kept by track and made only for new ones;
    // only those in sight are updated and metered, the rest when scrolled to.
    std::set<Id> stale;                        // out of sight when the song changed
    bool inSight (const Strip&) const;
    void rebuild();
    // A strip added makes room and fades in, and those after one taken away close up (0207).
    std::map<Id, float> slidFrom;
    std::set<Id> arriving;
    kf::ui::Motion slide { *this, 1.0f, [this] { placeStrips(); repaint(); } };
    void placeStrips();
    void choose (Id, kf::ui::Modifiers);
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void timerCallback() override;
    uikf::Children jucePart { *this };
};

} // namespace kal
