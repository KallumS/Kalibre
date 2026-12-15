#include "Maths.h"
#include "VideoView.h"
#include "DrawJuce.h"
#include "OwnTypes.h"

namespace kal
{
using namespace juce;

VideoView::VideoView (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Video");
    setVisible (false);   // as a JUCE Component begins: the lower zone shows it
}

VideoView::~VideoView()
{
    stopTimer();
   #if KALIBRE_VIDEO
    if (video) jucePart.remove (*video);
   #endif
}

void VideoView::visibilityChanged()
{
    if (isVisible()) { load(); startTimerHz (30); }
    else
    {
        stopTimer();
       #if KALIBRE_VIDEO
        if (video) video->stop();
       #endif
    }
}

void VideoView::load()
{
    if (c.project.video.file == loaded) return;
    loaded = c.project.video.file;
   #if KALIBRE_VIDEO
    if (video) jucePart.remove (*video);
    video.reset();
    if (loaded.empty()) { repaint(); return; }
    video = std::make_unique<VideoComponent> (false);
    jucePart.add (*video);
    const auto r = video->load (c.resolve (loaded));
    if (r.failed())
    {
        c.say ("The video couldn't be opened. " + r.getErrorMessage(), true);
        jucePart.remove (*video);
        video.reset();
    }
    else video->setAudioVolume (0.0f);   // its sound is on a track of its own
    resized();
   #endif
    repaint();
}

void VideoView::timerCallback()
{
    load();
   #if KALIBRE_VIDEO
    if (! video || ! video->isVideoOpen()) return;
    // Where the picture should be: the song's time less where the film starts.
    const double offset = c.project.tempo.secondsAt (c.project.video.start);
    const double at = (c.engine.isPlaying() ? c.engine.heardPosition() : c.project.tempo.secondsAt (c.cursor)) - offset;
    const bool inside = at >= 0 && at < video->getVideoDuration();
    if (c.engine.isPlaying() && inside)
    {
        if (! video->isPlaying()) { video->setPlayPosition (at); video->play(); }
        else if (std::abs (video->getPlayPosition() - at) > 0.08) video->setPlayPosition (at);
    }
    else
    {
        if (video->isPlaying()) video->stop();
        const double still = kf::limit (0.0, video->getVideoDuration(), at);
        if (std::abs (video->getPlayPosition() - still) > 0.02) video->setPlayPosition (still);
    }
   #endif
}

void VideoView::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::roll);
    kf::String note;
    if (c.project.video.file.empty()) note = "No video yet: File > Import Video.";
   #if ! KALIBRE_VIDEO
    else note = "The video's picture is shown on the Mac and Windows; here only its sound plays.";
   #endif
    if (note.isNotEmpty())
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font());
        g.drawFittedText (toJuce (note), uikf::area (*this).reduced (20), kf::draw::centred, 2);
    }
}

void VideoView::resized()
{
   #if KALIBRE_VIDEO
    if (video)
    {
        // The film's own shape, as big as fits.
        auto r = uikf::area (*this).reduced (6);
        const auto size = video->getVideoNativeSize();
        if (! size.isEmpty())
        {
            const float k = kf::smallest ((float) r.getWidth() / (float) size.getWidth(), (float) r.getHeight() / (float) size.getHeight());
            r = r.withSizeKeepingCentre (kf::roundToInt ((float) size.getWidth() * k), kf::roundToInt ((float) size.getHeight() * k));
        }
        video->setBounds (uikf::toJuce (r));   // JUCE's video
    }
   #endif
}

} // namespace kal
