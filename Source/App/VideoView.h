/*
    VideoView - the song's video, in the lower zone's Video tab (decision 0046).

    File > Import Video puts a film on the timeline (and its sound on a track
    of its own). The picture follows the playhead: it plays when the song
    plays, jumps when it locates, and shows the frame at the cursor when
    stopped. Its own sound is silent; the track plays it, so it can be mixed.

    The picture is drawn by the system, through Kalibre's own kf::ui::Video
    (no JUCE): on the Mac AVFoundation's (0199 layer 6), on Windows Media
    Foundation's (layer 7, piece 6, in place of JUCE's DirectShow, 0129);
    elsewhere the tab says so.
*/

#pragma once
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include "Controller.h"
#include "Messages.h"
#include "Theme.h"
#include "UiJuce.h"

#include "Video.h"

#if KF_MAC || KF_WINDOWS
 #define KALIBRE_VIDEO 1   // Kalibre's own (kf::ui::Video: the Mac's since 0199 layer 6, Windows' since layer 7)
#else
 #define KALIBRE_VIDEO 0
#endif

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2), its film Kalibre's own (kf::ui::Video).
class VideoView : public kf::ui::View, private kf::Timer
{
public:
    explicit VideoView (Controller&);
    ~VideoView() override;
    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void visibilityChanged() override;

    // The film shown (the tests): null where there's none (Linux).
    kf::ui::Video* film() const { return ownFilm.get(); }

private:
    Controller& c;
    std::string loaded;
    std::unique_ptr<kf::ui::Video> ownFilm;
    void timerCallback() override;
    void load();
};

} // namespace kal
