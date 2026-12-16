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
    if (ownFilm) remove (*ownFilm);
   #if KALIBRE_JUCE_VIDEO
    if (video) jucePart.remove (*video);
   #endif
}

void VideoView::visibilityChanged()
{
    if (isVisible()) { load(); startTimerHz (30); }
    else
    {
        stopTimer();
        if (ownFilm) ownFilm->stop();
       #if KALIBRE_JUCE_VIDEO
        if (video) video->stop();
       #endif
    }
}

void VideoView::load()
{
    if (c.project.video.file == loaded) return;
    loaded = c.project.video.file;
   #if KALIBRE_VIDEO && ! KALIBRE_JUCE_VIDEO
    if (ownFilm) remove (*ownFilm);
    ownFilm.reset();
    if (loaded.empty()) { repaint(); return; }
    ownFilm = std::make_unique<kf::ui::Video>();
    add (*ownFilm);
    const auto r = ownFilm->load (own (c.resolve (loaded)));
    if (r.failed())
    {
        c.say ("The video couldn't be opened. " + r.getErrorMessage(), true);
        remove (*ownFilm);
        ownFilm.reset();
    }
    else ownFilm->setVolume (0.0f);   // its sound is on a track of its own
    resized();
   #elif KALIBRE_JUCE_VIDEO
    if (video) jucePart.remove (*video);
    video.reset();
    if (loaded.empty()) { repaint(); return; }
    video = std::make_unique<VideoComponent> (false);
    jucePart.add (*video);
    const auto r = video->load (toJuce (c.resolve (loaded)));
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
    // Where the picture should be: the song's time less where the film starts;
    // playing with the song inside it, still at the cursor outside it or when
    // stopped (0046). Kalibre's own film, or JUCE's: the same calls.
    struct Film
    {
        kf::ui::Video* ownFilm = nullptr;
       #if KALIBRE_JUCE_VIDEO
        juce::VideoComponent* juce = nullptr;
        bool open() const { return juce != nullptr && juce->isVideoOpen(); }
        bool playing() const { return juce->isPlaying(); }
        void play() { juce->play(); }
        void stop() { juce->stop(); }
        double position() const { return juce->getPlayPosition(); }
        void seek (double s) { juce->setPlayPosition (s); }
        double length() const { return juce->getVideoDuration(); }
       #else
        bool open() const { return ownFilm != nullptr && ownFilm->isOpen(); }
        bool playing() const { return ownFilm->isPlaying(); }
        void play() { ownFilm->play(); }
        void stop() { ownFilm->stop(); }
        double position() const { return ownFilm->getPosition(); }
        void seek (double s) { ownFilm->setPosition (s); }
        double length() const { return ownFilm->getDuration(); }
       #endif
    } film;
    film.ownFilm = ownFilm.get();
   #if KALIBRE_JUCE_VIDEO
    film.juce = video.get();
   #endif
    if (! film.open()) return;
    const double offset = c.project.tempo.secondsAt (c.project.video.start);
    const double at = (c.engine.isPlaying() ? c.engine.heardPosition() : c.project.tempo.secondsAt (c.cursor)) - offset;
    const bool inside = at >= 0 && at < film.length();
    if (c.engine.isPlaying() && inside)
    {
        if (! film.playing()) { film.seek (at); film.play(); }
        else if (std::abs (film.position() - at) > 0.08) film.seek (at);
    }
    else
    {
        if (film.playing()) film.stop();
        const double still = kf::limit (0.0, film.length(), at);
        if (std::abs (film.position() - still) > 0.02) film.seek (still);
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
    // The film's own shape, as big as fits.
    auto fit = [this] (int w, int h)
    {
        auto r = uikf::area (*this).reduced (6);
        if (w > 0 && h > 0)
        {
            const float k = kf::smallest ((float) r.getWidth() / (float) w, (float) r.getHeight() / (float) h);
            r = r.withSizeKeepingCentre (kf::roundToInt ((float) w * k), kf::roundToInt ((float) h * k));
        }
        return r;
    };
    if (ownFilm)
    {
        const auto size = ownFilm->getNativeSize();
        ownFilm->setBounds (fit (size.width, size.height).toFloat());
    }
   #if KALIBRE_JUCE_VIDEO
    if (video)
    {
        const auto size = video->getVideoNativeSize();
        video->setBounds (uikf::toJuce (fit (size.getWidth(), size.getHeight())));   // JUCE's video
    }
   #endif
}

} // namespace kal
