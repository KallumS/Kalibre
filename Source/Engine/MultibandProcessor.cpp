#include "Maths.h"
#include "OwnedArray.h"
#include "Pen.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Gain.h"
#include "MultibandProcessor.h"
#include "Dsp.h"

#include "Editors.h"
#include "PluginManager.h"
#include "Theme.h"
#include "Uikf.h"
#include "Messages.h"


namespace kal
{
using namespace juce;

// Linkwitz-Riley (24 dB an octave) crossovers, as multiband processors split: at each
// crossover the rest splits into below and above; each band below is turned by an
// all-pass at every crossover above its own, so the bands add back up to the input's
// level at every frequency (only the phase turns, near the crossovers).
struct MultibandProcessor::Dsp
{
    std::array<kf::dsp::LinkwitzRiley<float>, maxBands - 1> splits;
    std::array<std::array<kf::dsp::LinkwitzRiley<float>, maxBands - 1>, maxBands> align;   // [band][crossover above it]
    kf::dsp::FFT fft { fftOrder };
};

PluginRef multibandRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "multiband";
    r.name = "Multiband";
    return r;
}

namespace
{
kf::String hz (float f) { return f >= 1000.0f ? ui::number (f / 1000.0f, f >= 10000.0f ? 0 : 1) + " kHz" : kf::String (kf::roundToInt (f)) + " Hz"; }

kf::audio::Range<float> crossoverRange()
{
    kf::audio::Range<float> r (MultibandProcessor::lowest, MultibandProcessor::highest);
    r.setSkewForCentre (735.0f);   // the knob's middle is the spectrum's middle, in octaves
    return r;
}

} // namespace

DevicePanel* makeMultibandEditor (DeviceInstance&, MultibandProcessor&);   // below

MultibandProcessor::MultibandProcessor (PluginManager& pm)
    : SplitProcessor (pm, "Multiband", "multiband"), dspState (std::make_unique<Dsp>())
{
    // Its panel, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<MultibandProcessor> ([] (DeviceInstance& held, MultibandProcessor& p) { return makeMultibandEditor (held, p); }), true);
    (void) panel;
    auto count = std::make_unique<kf::audio::ParameterChoice> ("bands", 1, "Bands", std::vector<kf::String> { "2", "3", "4" }, 1);
    bandCount = count.get();
    addParameter (std::move (count));
    const float defaults[] { 150.0f, 1500.0f, 6000.0f };
    for (int k = 0; k < maxBands - 1; ++k)
    {
        auto x = std::make_unique<kf::audio::ParameterFloat> (own ("x" + kf::String (k + 1)), 1, own ("Crossover " + kf::String (k + 1)), crossoverRange(), defaults[k],
                                                              kf::audio::ParameterAttributes {}, [] (float v, int) { return own (hz (v)); });
        crossover[(size_t) k] = x.get();
        addParameter (std::move (x));
    }
    for (int b = 0; b < maxBands; ++b) addPartParameters (b, "b" + kf::String (b + 1) + "_", "Band " + kf::String (b + 1));
    shown.fill (-96.0f);   // the picture starts from silence
    for (auto& f : dspState->splits) f.setType (kf::dsp::LinkwitzRiley<float>::Type::lowpass);
    for (auto& row : dspState->align) for (auto& f : row) f.setType (kf::dsp::LinkwitzRiley<float>::Type::allpass);
}

MultibandProcessor::~MultibandProcessor() = default;

SplitProcessor::InUse MultibandProcessor::partsInUse() const
{
    InUse u;
    for (int b = 0; b < bands(); ++b) u.at[(size_t) u.count++] = b;
    return u;
}

kf::String MultibandProcessor::partDetail (int b) const { return hz (bandLow (b)) + ui::u8 (" \xe2\x80\x93 ") + hz (bandHigh (b)); }

kf::String MultibandProcessor::bandName (int b, int count)
{
    if (count == 2) return b == 0 ? "Low" : "High";
    if (count == 3) return b == 0 ? "Low" : b == 1 ? "Mid" : "High";
    const char* four[] { "Low", "Low Mid", "High Mid", "High" };
    return four[kf::limit (0, 3, b)];
}

//==============================================================================
float MultibandProcessor::crossoverHz (int k) const
{
    // In order and apart, whatever automation asks: each at least minRatio above the one below.
    float f = lowest;
    for (int i = 0; i <= k; ++i)
    {
        const float lo = i == 0 ? lowest : f * minRatio;
        const float hi = highest / std::pow (minRatio, (float) (bands() - 2 - i));
        f = kf::limit (lo, kf::largest (lo, hi), crossover[(size_t) i]->get());
    }
    return f;
}

void MultibandProcessor::setCrossover (int k, float wanted)
{
    if (k < 0 || k >= bands() - 1) return;
    const float lo = k == 0 ? lowest : crossoverHz (k - 1) * minRatio;
    const float hi = k == bands() - 2 ? highest : crossoverHz (k + 1) / minRatio;
    auto* p = crossover[(size_t) k];
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (kf::limit (lo, kf::largest (lo, hi), wanted)));
    p->endChangeGesture();
    changed();
}

void MultibandProcessor::setBands (int count)
{
    count = kf::limit (2, maxBands, count);
    // The bands no longer shown keep their plug-ins (back when shown again), and their windows close.
    for (int b = count; b < maxBands; ++b) for (int s = 0; s < perBand; ++s) closeWindow (b, s);
    bandCount->beginChangeGesture();
    bandCount->setValueNotifyingHost (bandCount->convertTo0to1 ((float) (count - 2)));
    bandCount->endChangeGesture();
    updateLatency();
    changed();
}

//==============================================================================
void MultibandProcessor::prepareSplit (double sr, int bs)
{
    rest.setSize (2, bs);
    for (auto& f : dspState->splits) { f.prepare (sr, 2); f.reset(); }
    for (auto& row : dspState->align) for (auto& f : row) { f.prepare (sr, 2); f.reset(); }
}

void MultibandProcessor::resetSplit()
{
    for (auto& f : dspState->splits) f.reset();
    for (auto& row : dspState->align) for (auto& f : row) f.reset();
}

void MultibandProcessor::listen (const kf::audio::Buffer<float>& buffer, int n)
{
    // The picture's ring: the input, both sides as one.
    int at = ringAt.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) at] = buffer.getNumChannels() > 1 ? 0.5f * (buffer.getSample (0, i) + buffer.getSample (1, i)) : buffer.getSample (0, i);
        at = (at + 1) & (fftSize - 1);
    }
    ringAt.store (at, std::memory_order_release);
}

void MultibandProcessor::split (const kf::audio::Buffer<float>& buffer, int n)
{
    // Below and above at each crossover in turn; each band below turned by the
    // crossovers above its own, so they meet in phase again.
    const int count = bands();
    for (int ch = 0; ch < 2; ++ch) rest.copyFrom (ch, 0, buffer, ch, 0, n);
    for (int b = 0; b < count; ++b)
    {
        auto& band = partsArray[(size_t) b];
        if (b == count - 1)
        {
            for (int ch = 0; ch < 2; ++ch) band.buffer.copyFrom (ch, 0, rest, ch, 0, n);
            break;
        }
        auto& f = dspState->splits[(size_t) b];
        f.setCutoffFrequency (kf::smallest (crossoverHz (b), (float) rate * 0.45f));
        for (int k = b + 1; k < count - 1; ++k)
            dspState->align[(size_t) b][(size_t) k].setCutoffFrequency (kf::smallest (crossoverHz (k), (float) rate * 0.45f));
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* r = rest.getWritePointer (ch);
            auto* out = band.buffer.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                float low = 0, high = 0;
                f.processSample (ch, r[i], low, high);
                for (int k = b + 1; k < count - 1; ++k) low = dspState->align[(size_t) b][(size_t) k].processSample (ch, low);
                out[i] = low;
                r[i] = high;
            }
        }
    }
}

//==============================================================================
void MultibandProcessor::spectrum (std::array<float, points>& out)
{
    std::array<float, fftSize * 2> data {};
    const int at = ringAt.load (std::memory_order_acquire);
    for (int i = 0; i < fftSize; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (kf::twoPi<float> * (float) i / (float) (fftSize - 1));
        data[(size_t) i] = ring[(size_t) ((at + i) & (fftSize - 1))] * w;
    }
    dspState->fft.performFrequencyOnlyForwardTransform (data.data());
    for (int p = 0; p < points; ++p)
    {
        const double f = 20.0 * std::pow (1000.0, (double) p / (points - 1));   // 20 Hz to 20 kHz
        const double bin = f / rate * fftSize;
        const int b0 = kf::limit (1, fftSize / 2 - 1, (int) bin), b1 = kf::limit (b0, fftSize / 2 - 1, (int) (bin * 1.06) + 1);
        float m = 0;
        for (int k = b0; k <= b1; ++k) m = kf::largest (m, data[(size_t) k]);
        const float db = kf::audio::gainToDecibels (m / (fftSize * 0.25f), -96.0f);
        // Falls slowly, rises at once, so it reads calmly.
        shown[(size_t) p] = db > shown[(size_t) p] ? db : shown[(size_t) p] - 1.5f;
        out[(size_t) p] = shown[(size_t) p];
    }
}

//==============================================================================
namespace
{
// The spectrum, its bands, and the crossovers to drag (never past one another).
class SpectrumView : public kf::ui::View, private kf::Timer
{
public:
    explicit SpectrumView (MultibandProcessor& p) : proc (p) { levels.fill (-96.0f); startTimerHz (30); }

    float xOf (float f) const { return (float) getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
    float hzAt (float x) const { return 20.0f * std::pow (1000.0f, kf::limit (0.0f, 1.0f, x / (float) kf::largest (1, getWidth()))); }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        const auto r = uikf::area (*this).toFloat();
        g.setColour (theme::roll);
        g.fillRoundedRectangle (r, theme::cornerRadius);
        const int count = proc.bands();
        for (int b = 0; b < count; ++b)
        {
            const float x0 = xOf (proc.bandLow (b)), x1 = xOf (proc.bandHigh (b));
            g.setColour (b % 2 == 0 ? theme::lane : theme::sunken);
            g.fillRect (kf::draw::Rect (x0, r.getY() + 1, x1 - x0, r.getHeight() - 2));
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            g.drawText (MultibandProcessor::bandName (b, count), kf::draw::Rect (x0 + 6, r.getY() + 4, x1 - x0 - 12, 14), kf::draw::centredLeft, true);
        }
        // The input's spectrum.
        kf::draw::Path curve;
        for (int i = 0; i < MultibandProcessor::points; ++i)
        {
            const float x = (float) i / (MultibandProcessor::points - 1) * r.getWidth();
            const float y = kf::map (kf::limit (-84.0f, 0.0f, levels[(size_t) i]), -84.0f, 0.0f, r.getBottom() - 2, r.getY() + 20);
            if (i == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
        }
        g.setColour (theme::edge);
        g.strokePath (curve, kf::draw::Stroke (1.2f));
        // The crossovers: a line, a handle, the frequency.
        for (int k = 0; k < count - 1; ++k)
        {
            const float x = xOf (proc.crossoverHz (k));
            const bool hot = k == dragging || k == hovering;
            g.setColour (hot ? theme::accent : theme::control);
            g.fillRect (x - 1.0f, r.getY(), 2.0f, r.getHeight());
            g.fillRoundedRectangle (kf::draw::Rect (12.0f, 22.0f).withCentre ({ x, r.getCentreY() }), 4.0f);
            g.setColour (theme::text);
            g.setFont (theme::font (theme::smallPoints));
            g.drawText (hz (proc.crossoverHz (k)), kf::draw::Rect (x + 6, r.getBottom() - 18, 70, 14), kf::draw::centredLeft, false);
        }
    }

    int crossoverNear (float x) const
    {
        int best = -1;
        float dist = 10.0f;
        for (int k = 0; k < proc.bands() - 1; ++k)
            if (const float d = std::abs (xOf (proc.crossoverHz (k)) - x); d < dist) { dist = d; best = k; }
        return best;
    }

    void mouseMove (const kf::ui::Mouse& m) override
    {
        const uikf::Event e (m);
        const int near = crossoverNear (e.position.x);
        if (near != hovering) { hovering = near; repaint(); }
        setMouseCursor (near >= 0 ? kf::ui::Cursor::Kind::leftRightResize : kf::ui::Cursor::Kind::normal);
    }
    void mouseExit (const kf::ui::Mouse&) override { hovering = -1; repaint(); }
    void mouseDown (const kf::ui::Mouse& m) override { const uikf::Event e (m); dragging = crossoverNear (e.position.x); }
    void mouseDrag (const kf::ui::Mouse& m) override
    {
        const uikf::Event e (m);
        if (dragging < 0) return;
        proc.setCrossover (dragging, hzAt (e.position.x));   // kept between its neighbours
        repaint();
    }
    void mouseUp (const kf::ui::Mouse&) override { dragging = -1; repaint(); }

    MultibandProcessor& proc;
    std::array<float, MultibandProcessor::points> levels {};
    int dragging = -1, hovering = -1;

private:
    void timerCallback() override
    {
        proc.spectrum (levels);
        repaint();
    }
};

class MultibandEditor : public DevicePanel
{
public:
    // `held` is the Multiband as the engine holds it (its DeviceInstance), `p` the Multiband itself.
    MultibandEditor (DeviceInstance& held, MultibandProcessor& p) : DevicePanel (held), proc (p), owner (held), view (p)
    {
        for (int n = 2; n <= MultibandProcessor::maxBands; ++n)
        {
            auto* b = counts.add (new theme::HouseButton (String (n) + " Bands", "Split the sound into " + String (n) + " bands."));
            b->onClick = [this, n] { proc.setBands (n); };
            addAndMakeVisible (*b);
        }
        addAndMakeVisible (view);
        proc.onChanged = [this, alive = std::weak_ptr<bool> (alive)] { if (! alive.expired()) rebuild(); };
        setResizable (true, false);
        setSize (900, 330);
        rebuild();
    }
    ~MultibandEditor() override { proc.onChanged = nullptr; }

    void rebuild()
    {
        columns.clear();
        for (int b = 0; b < proc.bands(); ++b) addAndMakeVisible (*columns.add (makePartColumn (owner, proc, b).release()));
        for (int i = 0; i < counts.size(); ++i) counts[i]->setToggleState (i + 2 == proc.bands(), false);
        resized();
        repaint();
    }

    void paint (kf::draw::Canvas& c) override { c.setColour (theme::sunken); c.fillAll(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (theme::px (24));
        for (auto* b : counts) { b->setBounds (top.removeFromLeft (b->idealWidth (theme::smallControl))); top.removeFromLeft (6); }
        r.removeFromTop (6);
        view.setBounds (r.removeFromTop (kf::largest (70, r.getHeight() / 4)).toFloat());
        r.removeFromTop (6);
        const int n = columns.size();
        const int w = n > 0 ? (r.getWidth() - 6 * (n - 1)) / n : 0;
        for (auto* c : columns) { c->setBounds (r.removeFromLeft (w).toFloat()); r.removeFromLeft (6); }
    }

    MultibandProcessor& proc;
    DeviceInstance& owner;
    SpectrumView view;   // Kalibre's own view (0197)
    kf::OwnedArray<theme::HouseButton> counts;
    kf::OwnedArray<kf::ui::View> columns;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
} // namespace

DevicePanel* makeMultibandEditor (DeviceInstance& held, MultibandProcessor& p) { return new MultibandEditor (held, p); }

} // namespace kal
