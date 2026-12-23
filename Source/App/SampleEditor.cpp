#include "Maths.h"
#include "Gain.h"
#include "SampleEditor.h"
#include "Uikf.h"
#include "OwnTypes.h"

#include "AudioTools.h"
#include "Pen.h"

namespace kal
{

SampleEditor::SampleEditor (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Sample Editor");
    for (auto* b : { &waveButton, &spectrumButton })
    {
        b->setRadioGroupId (7);
        b->setClickingTogglesState (true);
    }
    waveButton.setToggleState (true, false);
    waveButton.onClick = [this] { spectral = false; views.settle (&waveButton); repaint(); };
    spectrumButton.onClick = [this] { spectral = true; if (spectrogram == nullptr) makeSpectrogram(); views.settle (&spectrumButton); repaint(); };
    for (auto* b : { &waveButton, &spectrumButton, &normalise, &gainButton, &silenceButton, &reverseButton, &fadeInButton,
                     &fadeOutButton, &invertButton, &dcButton, &stripButton, &quantiseButton, &zeroButton })
        jucePart.add (*b);
    zeroButton.setClickingTogglesState (false);
    zeroButton.onClick = [this] { c.zeroCrossings = ! c.zeroCrossings; c.viewChanged(); };
    zeroButton.setToggleState (c.zeroCrossings, false);

    normalise.onClick = [this] { c.normaliseClip (c.selectedClip); };
    stripButton.onClick = [this] { c.stripSilence (c.selectedClip); };
    quantiseButton.onClick = [this] { c.quantiseAudio (c.selectedClip); };
    silenceButton.onClick = [this] { run ("Silence", [] (kf::audio::Buffer<float>& b, int s, int e) { audiotools::silence (b.getArrayOfWritePointers(), b.getNumChannels(), s, e); }); };
    reverseButton.onClick = [this] { run ("Reverse Range", [] (kf::audio::Buffer<float>& b, int s, int e) { audiotools::reverse (b.getArrayOfWritePointers(), b.getNumChannels(), s, e); }); };
    fadeInButton.onClick = [this] { run ("Fade In", [] (kf::audio::Buffer<float>& b, int s, int e) { audiotools::fade (b.getArrayOfWritePointers(), b.getNumChannels(), s, e, true); }); };
    fadeOutButton.onClick = [this] { run ("Fade Out", [] (kf::audio::Buffer<float>& b, int s, int e) { audiotools::fade (b.getArrayOfWritePointers(), b.getNumChannels(), s, e, false); }); };
    invertButton.onClick = [this] { run ("Invert", [] (kf::audio::Buffer<float>& b, int s, int e) { audiotools::invert (b.getArrayOfWritePointers(), b.getNumChannels(), s, e); }); };
    dcButton.onClick = [this] { run ("Remove DC", [] (kf::audio::Buffer<float>& b, int s, int e) { audiotools::removeDc (b.getArrayOfWritePointers(), b.getNumChannels(), s, e); }); };
    gainButton.onClick = [this]
    {
        kf::ui::Menu m;
        for (double db : { -12.0, -6.0, -3.0, -1.0, 1.0, 3.0, 6.0, 12.0 })
            m.addItem ((db > 0 ? "+" : "") + ui::number (db, 0) + " dB", [this, db]
            {
                const float g = kf::audio::decibelsToGain ((float) db);
                run ("Gain", [g] (kf::audio::Buffer<float>& b, int s, int e) { audiotools::gain (b.getArrayOfWritePointers(), b.getNumChannels(), s, e, g); });
            });
        m.addSeparator();
        m.addItem ("Normalise the Range to -0.3 dB", [this]
        {
            run ("Normalise Range", [] (kf::audio::Buffer<float>& b, int s, int e)
            {
                const float pk = audiotools::peak (b.getArrayOfReadPointers(), b.getNumChannels(), s, e);
                if (pk > 0) audiotools::gain (b.getArrayOfWritePointers(), b.getNumChannels(), s, e,
                                              kf::audio::decibelsToGain ((float) audiotools::normaliseGainDb (pk)));
            });
        });
        uikf::show (m, &gainButton);
    };
    c.addChangeListener (this);
}

SampleEditor::~SampleEditor() { c.removeChangeListener (this); }

void SampleEditor::changeListenerCallback (kf::ChangeBroadcaster*)
{
    zeroButton.setToggleState (c.zeroCrossings, false);
    if (isVisible()) load();
}

void SampleEditor::load()
{
    const auto* cl = c.clip();
    if (! cl || cl->isMidi())
    {
        loadedClip = 0;
        audio.setSize (0, 0);
        repaint();
        return;
    }
    const auto f = c.fileOf (*cl, false);
    const auto path = f.getFullPathName().toStdString();
    if (cl->id == loadedClip && path == loadedFile && loadedSensitivity == c.transientSensitivity)
    {
        if (spectral && spectrogram == nullptr) makeSpectrogram();
        else if (spectrogram != nullptr && (spectrogramGain != gainDb() || spectrogramBack != backwards())) paintSpectrogram();
        repaint();
        return;
    }
    loadedSensitivity = c.transientSensitivity;
    if (cl->id != loadedClip) selStart = selEnd = -1;
    loadedClip = cl->id;
    loadedFile = path;
    if (! Controller::readAudio (f, audio, rate)) audio.setSize (0, 0);
    hits.clear();
    for (int s : audiotools::transients (audio.getArrayOfReadPointers(), audio.getNumChannels(), audio.getNumSamples(), rate, c.transientSensitivity))
        hits.push_back (s);
    peaksWidth = 0;
    spectrogram = {};
    if (spectral) makeSpectrogram();
    repaint();
}

kf::draw::IntRect SampleEditor::waveArea() const
{
    return uikf::area (*this).withTrimmedTop (theme::px (36)).reduced (theme::px (8), theme::px (4));
}

int SampleEditor::sampleAt (float x) const
{
    const auto a = waveArea();
    const int n = audio.getNumSamples();
    const int at = kf::limit (0, n, (int) ((x - (float) a.getX()) / (float) kf::largest (1, a.getWidth()) * (float) n));
    return backwards() ? n - at : at;
}

float SampleEditor::xOf (int sample) const
{
    const auto a = waveArea();
    const int n = audio.getNumSamples();
    return (float) a.getX() + (float) (backwards() ? n - sample : sample) / (float) kf::largest (1, n) * (float) a.getWidth();
}

bool SampleEditor::backwards() const
{
    const auto* cl = c.project.clip (loadedClip);
    return cl != nullptr && cl->audio.reversed;
}

kf::draw::Rect SampleEditor::across (int from, int to) const
{
    const auto area = waveArea();
    const float a = xOf (from), b = xOf (to);
    return { kf::smallest (a, b), (float) area.getY(), std::abs (b - a), (float) area.getHeight() };
}

void SampleEditor::makePeaks()
{
    const int w = waveArea().getWidth();
    peaksWidth = w;
    peaks.assign ((size_t) kf::largest (0, w) * 2, 0.0f);
    const int n = audio.getNumSamples();
    if (n == 0 || w <= 0) return;
    for (int x = 0; x < w; ++x)
    {
        const int a = (int) ((std::int64_t) x * n / w), b = kf::largest (a + 1, (int) ((std::int64_t) (x + 1) * n / w));
        float lo = 0, hi = 0;
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            auto r = audio.findMinMax (ch, a, kf::smallest (b, n) - a);
            lo = kf::smallest (lo, r.getStart());
            hi = kf::largest (hi, r.getEnd());
        }
        peaks[(size_t) x * 2] = lo;
        peaks[(size_t) x * 2 + 1] = hi;
    }
}

static constexpr int spectrogramRows = 256;

void SampleEditor::makeSpectrogram()
{
    const int n = audio.getNumSamples();
    if (n < 2048) { spectrogram = {}; return; }
    const int size = 2048;
    const int columns = kf::limit (64, 1600, n / 512);
    levelsAcross = columns;
    levels.assign ((size_t) columns * (size_t) spectrogramRows, -200.0f);
    const int rows = spectrogramRows;
    std::vector<float> mono ((size_t) size);
    // Rows on a log scale of frequency, 30 Hz to the top.
    const double top = rate / 2, bottom = 30.0;
    for (int x = 0; x < columns; ++x)
    {
        const int start = kf::limit (0, n - size, (int) ((std::int64_t) x * (n - size) / kf::largest (1, columns - 1)));
        for (int i = 0; i < size; ++i)
        {
            float v = 0;
            for (int ch = 0; ch < audio.getNumChannels(); ++ch) v += audio.getSample (ch, start + i);
            mono[(size_t) i] = v / (float) audio.getNumChannels();
        }
        const auto db = audiotools::spectrumDb (mono.data(), size);
        for (int y = 0; y < rows; ++y)
        {
            const double hz = bottom * std::pow (top / bottom, (double) (rows - 1 - y) / (rows - 1));
            const int bin = kf::limit (0, (int) db.size() - 1, (int) (hz / rate * size));
            levels[(size_t) y * (size_t) columns + (size_t) x] = db[(size_t) bin];
        }
    }
    paintSpectrogram();
}

void SampleEditor::paintSpectrogram()
{
    spectrogramGain = gainDb();
    spectrogramBack = backwards();
    auto picture = kf::draw::Picture::make (levelsAcross, spectrogramRows);
    for (size_t i = 0; i < levels.size(); ++i)
    {
        const float level = kf::limit (0.0f, 1.0f, (levels[i] + (float) spectrogramGain + 96.0f) / 96.0f);
        // From the ground to the controls' grey: brightness is loudness (never the accent).
        const auto across = i % (size_t) levelsAcross, to = spectrogramBack ? i - across + (size_t) levelsAcross - 1 - across : i;
        picture->pixels[to] = theme::roll.interpolatedWith (theme::playhead, level * level).withAlpha ((std::uint8_t) 255).getARGB();
    }
    spectrogram = std::move (picture);
}

kf::draw::Colour SampleEditor::waveColour() const
{
    const Track* owner = nullptr;
    const auto* cl = c.project.clip (loadedClip, &owner);
    if (cl == nullptr || owner == nullptr) return theme::control;
    return theme::clearOf (theme::trackColour (cl->colour ? cl->colour : owner->colour), theme::lane);
}

double SampleEditor::gainDb() const
{
    const auto* cl = c.project.clip (loadedClip);
    return cl != nullptr ? cl->audio.gainDb : 0.0;
}

std::pair<int, int> SampleEditor::range() const
{
    if (selStart >= 0 && selEnd > selStart) return { selStart, selEnd };
    if (const auto* cl = c.project.clip (loadedClip))
    {
        const int a = (int) (cl->audio.sourceStart * rate);
        const int b = cl->audio.sourceLength > 0 ? (int) ((cl->audio.sourceStart + cl->audio.sourceLength) * rate) : audio.getNumSamples();
        return { kf::limit (0, audio.getNumSamples(), a), kf::limit (0, audio.getNumSamples(), b) };
    }
    return { 0, audio.getNumSamples() };
}

void SampleEditor::run (const kf::String& label, std::function<void (kf::audio::Buffer<float>&, int, int)> op)
{
    const auto [a, b] = range();
    c.editAudio (c.selectedClip, label, a, b, std::move (op));
}

void SampleEditor::paintOver (kf::draw::Canvas& canvas) { Pen g (canvas); views.paintPill (g); }

void SampleEditor::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::sunken);
    views.paintGround (g, true);
    const auto area = waveArea();
    g.setColour (theme::roll);
    g.fillRect (area);
    if (audio.getNumSamples() == 0)
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font());
        g.drawFittedText ("The clip's audio file couldn't be read.", area, kf::draw::centred, 2);
        return;
    }
    // The part the clip plays.
    if (const auto* cl = c.project.clip (loadedClip))
    {
        const int a = (int) (cl->audio.sourceStart * rate);
        const int b = cl->audio.sourceLength > 0 ? (int) ((cl->audio.sourceStart + cl->audio.sourceLength) * rate) : audio.getNumSamples();
        g.setColour (theme::lane);
        g.fillRect (across (a, b));
    }
    if (spectral && spectrogram != nullptr)
        g.drawPicture (spectrogram, area.toFloat());
    else
    {
        if (peaksWidth != area.getWidth()) makePeaks();
        const float mid = (float) area.getCentreY(), half = (float) area.getHeight() * 0.48f;
        // As tall as the clip's gain makes it, as in the arrangement (0212).
        const float gain = (float) std::pow (10.0, gainDb() / 20.0);
        g.setColour (waveColour());
        float tallest = 0;
        const bool back = backwards();   // a Reversed clip's, as it's heard (UAT 23 December)
        for (int x = 0; x < peaksWidth; ++x)
        {
            const auto at = (size_t) (back ? peaksWidth - 1 - x : x) * 2;
            const float lo = kf::largest (-1.0f, peaks[at] * gain), hi = kf::smallest (1.0f, peaks[at + 1] * gain);
            g.drawVerticalLine (area.getX() + x, mid - hi * half, mid - lo * half + 1.0f);
            tallest = kf::largest (tallest, kf::largest (hi, -lo));
        }
        // Shaded a little to its foot, as a clip is: the ground's own colour, so only the waveform shows it.
        if (tallest > 0.01f) g.drawPicture (theme::waveShade (theme::lane), { (float) area.getX(), mid - tallest * half, (float) area.getWidth(), 2.0f * tallest * half + 1.0f });
        g.setColour (theme::rule);
        g.drawHorizontalLine ((int) mid, (float) area.getX(), (float) area.getRight());
    }
    // The hits: thin marks at the top edge.
    g.setColour (theme::edge);
    for (int h : hits) g.fillRect (kf::draw::Rect (xOf (h), (float) area.getY(), 1.0f, (float) theme::px (8)));
    // The chosen range, in the accent's outline.
    if (selStart >= 0 && selEnd > selStart)
    {
        auto r = across (selStart, selEnd);
        r.setWidth (kf::largest (1.0f, r.getWidth()));
        g.setColour (theme::accent.withAlpha (0.18f));
        g.fillRect (r);
        g.setColour (theme::accent);
        g.drawRect (r, 1.0f);
    }
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    const auto [a, b] = range();
    const kf::String what = selStart >= 0 && selEnd > selStart ? "Chosen: " : "The clip's part: ";
    g.drawText (what + kf::String ((b - a) / rate, 3) + " s  " + ui::u8 ("\xc2\xb7") + "  " + kf::String ((int) hits.size()) + " hits  "
                    + ui::u8 ("\xc2\xb7") + "  " + kf::String (rate / 1000.0, 1) + " kHz, " + kf::String (audio.getNumChannels()) + " ch",
                area.reduced (6, 4), kf::draw::bottomLeft, false);
}

void SampleEditor::resized()
{
    auto bar = uikf::area (*this).removeFromTop (theme::px (36)).reduced (theme::px (8), theme::px (4));
    views.start();
    views.row ({ &waveButton, &spectrumButton }, bar.removeFromLeft (theme::Tabs::width ({ &waveButton, &spectrumButton })));
    views.settle (spectral ? &spectrumButton : &waveButton);
    bar.removeFromLeft (theme::px (12));
    for (auto* b : { &normalise, &gainButton, &silenceButton, &reverseButton, &fadeInButton,
                     &fadeOutButton, &invertButton, &dcButton, &stripButton, &quantiseButton, &zeroButton })
    {
        const int w = b->idealWidth (theme::smallControl);
        b->setVisible (bar.getWidth() >= w);
        b->setBounds (bar.removeFromLeft (w));
        bar.removeFromLeft (theme::px (b == &normalise || b == &dcButton || b == &quantiseButton ? 12 : 4));
    }
    peaksWidth = 0;
}

void SampleEditor::mouseDown (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    if (! waveArea().contains (e.getPosition())) return;
    dragFrom = sampleAt ((float) e.x);
    selStart = selEnd = -1;
    repaint();
}

void SampleEditor::mouseDrag (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    if (dragFrom < 0) return;
    // The range's ends on zero crossings, when that's on (decision 0054).
    auto onZero = [this] (int at)
    {
        if (! c.zeroCrossings) return at;
        return audiotools::nearestZeroCrossing (audio.getArrayOfReadPointers(), audio.getNumChannels(), audio.getNumSamples(),
                                                at, (int) (rate * 0.01));
    };
    const int s = onZero (sampleAt ((float) e.x)), from = onZero (dragFrom);
    selStart = kf::smallest (from, s);
    selEnd = kf::largest (from, s);
    repaint();
}

void SampleEditor::mouseUp (const kf::ui::Mouse&) { dragFrom = -1; }

} // namespace kal
