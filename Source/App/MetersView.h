/*
    MetersView - the analysers, in the lower zone's Meters tab (decision 0044).

      - Spectrum: the master's frequencies, 20 Hz to 20 kHz on a log scale,
        with the peak held a moment.
      - Oscilloscope: the master's waveform, steadied on a rising zero.
      - Phase scope: left against right (mid up, side across) with the
        correlation under it: a mono sound is a vertical line, out-of-phase
        sound spreads sideways.
      - Tuner: the chosen track's note and how many cents off it is: play
        into an armed track to tune a guitar.
*/

#pragma once

#include "DrawJuce.h"
#include "Controller.h"
#include "Messages.h"
#include "Theme.h"
#include "Ui.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2): on screen in a uikf::JuceView
// (LowerZone's Carried<MetersView>), on the graphics card when it's quicker.
class MetersView : public kf::ui::View, private kf::Timer
{
public:
    explicit MetersView (Controller&);
    void paint (kf::draw::Canvas&) override;
    // What paint draws, onto any canvas (kf::draw, 0196).
    void draw (Pen&);
    void visibilityChanged() override { if (isVisible()) startTimerHz (30); else stopTimer(); }

private:
    Controller& c;
    std::vector<float> spectrum, held;   // dB per display column
    std::vector<float> scopeL, scopeR, phaseL, phaseR;
    double tunerHz = 0;
    int tunerNote = -1;
    double tunerCents = 0;
    double correlation = 0;

    void timerCallback() override;
    void drawSpectrum (Pen&, juce::Rectangle<float>);
    void drawScope (Pen&, juce::Rectangle<float>);
    void drawPhase (Pen&, juce::Rectangle<float>);
    void drawTuner (Pen&, juce::Rectangle<float>);
    void panel (Pen&, juce::Rectangle<float>, const juce::String& title);
};

} // namespace kal
