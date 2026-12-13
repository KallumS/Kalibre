/*
    VideoView - the song's video, in the lower zone's Video tab (decision 0046).

    File > Import Video puts a film on the timeline (and its sound on a track
    of its own). The picture follows the playhead: it plays when the song
    plays, jumps when it locates, and shows the frame at the cursor when
    stopped. Its own sound is silent; the track plays it, so it can be mixed.

    The picture is drawn by the system: the Mac's AVFoundation, Windows'
    DirectShow (decision 0129); elsewhere the tab says so.
*/

#pragma once

#include "Controller.h"
#include "Messages.h"
#include "Theme.h"
#include "UiJuce.h"

#if JUCE_MAC || JUCE_WINDOWS
 #define KALIBRE_VIDEO 1
 #include <juce_video/juce_video.h>
#else
 #define KALIBRE_VIDEO 0
#endif

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); the film itself JUCE's VideoComponent for now.
class VideoView : public kf::ui::View, private kf::Timer
{
public:
    explicit VideoView (Controller&);
    ~VideoView() override;
    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void visibilityChanged() override;

private:
    Controller& c;
    std::string loaded;
   #if KALIBRE_VIDEO
    std::unique_ptr<juce::VideoComponent> video;
   #endif
    uikf::JuceChildren jucePart { *this };
    void timerCallback() override;
    void load();
};

} // namespace kal
