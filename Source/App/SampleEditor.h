/*
    SampleEditor - an audio clip's file, in the lower zone's Editor (decision 0036).

    The whole file is drawn, the part the clip plays lit, the hits marked.
    Drag across it to choose a range; with nothing chosen, an edit acts on
    the part the clip plays. Edits write a new file and point the clip at it,
    so the original is never changed and Undo goes back.

    Spectrum shows the file as a spectrogram instead: time across, pitch up,
    loudness as brightness.
*/

#pragma once

#include "AudioBuffer.h"
#include "Messages.h"
#include "Controller.h"
#include "Lively.h"
#include "Theme.h"
#include "Uikf.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); its buttons JUCE's until layer 4.
class SampleEditor : public kf::ui::View, private kf::ChangeListener
{
public:
    explicit SampleEditor (Controller&);
    ~SampleEditor() override;

    void paint (kf::draw::Canvas&) override;
    void paintOver (kf::draw::Canvas&) override;
    void resized() override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;

    bool spectral = false;
    void load();   // read the chosen clip's file again
    std::pair<int, int> chosen() const { return { selStart, selEnd }; }   // the range dragged across, in samples (-1: none; tests)

private:
    Controller& c;
    theme::HouseButton waveButton { "Waveform", "The file as a waveform.", true };
    theme::HouseButton spectrumButton { "Spectrum", "The file as a spectrogram: pitch up, loudness as brightness.", true };
    theme::Tabs views { *this, { &waveButton, &spectrumButton } };
    theme::HouseButton normalise { "Normalise", "Raise or lower the clip's gain so its loudest peak is at -0.3 dB. The file isn't changed." };
    theme::HouseButton gainButton { ui::u8 ("Gain\xe2\x80\xa6"), "Make the chosen range louder or quieter." };
    theme::HouseButton silenceButton { "Silence", "Make the chosen range silent." };
    theme::HouseButton reverseButton { "Reverse", "Play the chosen range backwards." };
    theme::HouseButton fadeInButton { "Fade In", "Fade the chosen range in." };
    theme::HouseButton fadeOutButton { "Fade Out", "Fade the chosen range out." };
    theme::HouseButton invertButton { "Invert", "Turn the chosen range's waveform upside down (polarity)." };
    theme::HouseButton dcButton { "Remove DC", "Centre the chosen range's waveform on zero." };
    theme::HouseButton stripButton { "Strip Silence", "Cut the clip into one clip for each stretch with sound in it." };
    theme::HouseButton quantiseButton { "Quantise Audio", "Move every hit onto the grid with warp markers." };
    theme::HouseButton zeroButton { "Zero Crossings", "Snap the range's ends, clip edges and cuts to where the waveform crosses zero, so there's no click. (Edit > Snap to Zero Crossings)", true };

    Id loadedClip = 0;
    std::string loadedFile;
    double loadedSensitivity = -1;   // the hits marked were found at this (0130)
    kf::audio::Buffer<float> audio;
    double rate = 48000;
    std::vector<float> peaks;      // two a pixel column, at the last width
    int peaksWidth = 0;
    std::vector<int> hits;         // samples
    kf::draw::PictureRef spectrogram;
    std::vector<float> levels;     // the spectrogram's, in dB, as the file is
    int levelsAcross = 0;
    double spectrogramGain = 0;    // the gain it was drawn at
    bool spectrogramBack = false;
    int selStart = -1, selEnd = -1, dragFrom = -1;

    kf::draw::IntRect waveArea() const;
    int sampleAt (float x) const;
    float xOf (int sample) const;
    bool backwards() const;   // the clip is Reversed: shown as it plays
    kf::draw::Rect across (int from, int to) const;   // these samples, from the top to the bottom
    void makePeaks();
    kf::draw::Colour waveColour() const;   // its track's, as in the arrangement, clear of what's behind it (0212)
    void makeSpectrogram();
    void paintSpectrogram();       // from its levels, at the clip's gain
    double gainDb() const;         // the clip's: what's drawn is as loud as it plays (0212)
    // The chosen range, or the part the clip plays.
    std::pair<int, int> range() const;
    void run (const kf::String& label, std::function<void (kf::audio::Buffer<float>&, int, int)>);
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    uikf::Children jucePart { *this };
};

} // namespace kal
