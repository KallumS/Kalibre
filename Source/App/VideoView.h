/*
    VideoView - the song's video, in the lower zone's Video tab (decision 0046).

    File > Import Video puts a film on the timeline (and its sound on a track
    of its own). The picture follows the playhead: it plays when the song
    plays, jumps when it locates, and shows the frame at the cursor when
    stopped. Its own sound is silent; the track plays it, so it can be mixed.

    The picture is drawn by the system: on the Mac AVFoundation's, through
    Kalibre's own kf::ui::Video (0199 layer 6, no JUCE); on Windows
    DirectShow's, through JUCE's video component still (decision 0129);
    elsewhere the tab says so.
*/

#pragma once
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include "Controller.h"
#include "Messages.h"
#include "Theme.h"
#include "UiJuce.h"

#include "Video.h"

#if KF_MAC
 #define KALIBRE_VIDEO 1
 #define KALIBRE_JUCE_VIDEO 0   // Kalibre's own (kf::ui::Video, 0199 layer 6)
#elif KF_WINDOWS
 #define KALIBRE_VIDEO 1
 #define KALIBRE_JUCE_VIDEO 1   // JUCE's video component, for now
 #include <juce_video/juce_video.h>
#else
 #define KALIBRE_VIDEO 0
 #define KALIBRE_JUCE_VIDEO 0
#endif

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); the film Kalibre's own on the Mac, JUCE's video component on Windows.
class VideoView : public kf::ui::View, private kf::Timer
{
public:
    explicit VideoView (Controller&);
    ~VideoView() override;
    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void visibilityChanged() override;

    // The film shown (the tests): Kalibre's own on the Mac, null elsewhere.
    kf::ui::Video* film() const { return ownFilm.get(); }

private:
    Controller& c;
    std::string loaded;
    std::unique_ptr<kf::ui::Video> ownFilm;
   #if KALIBRE_JUCE_VIDEO
    std::unique_ptr<juce::VideoComponent> video;
   #endif
    uikf::JuceChildren jucePart { *this };
    void timerCallback() override;
    void load();
};

} // namespace kal
