#include "Locks.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Gain.h"
#include "Maths.h"
#include "StereoSplitProcessor.h"
#include "Dsp.h"

#include "Theme.h"
#include "Uikf.h"
#include "Messages.h"
#include "Pen.h"


namespace kal
{
using namespace juce;

PluginRef stereoSplitRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "stereo-split";
    r.name = "Stereo Split";
    return r;
}

// The short-time Fourier transform of Left, Middle, Right: the input in a ring of
// one window; every hop (a quarter window) the window's spectrum, each frequency
// shared out between the three parts by its place, and each part's back into its
// own ring, overlapped and added. Hann windows in and out, a quarter apart, add
// up to 1.5 everywhere: a sample comes out exactly one window later.
struct StereoSplitProcessor::Stft
{
    kf::dsp::FFT fft { fftOrder };
    std::array<float, fftSize> window {};
    kf::audio::Buffer<float> in { 2, fftSize };
    std::array<kf::audio::Buffer<float>, 3> out;   // Left, Middle, Right
    std::array<std::vector<float>, 2> spectrum;
    std::vector<float> work;
    std::array<std::array<float, fftSize / 2 + 1>, 3> mask {};
    int at = 0, count = 0;

    Stft()
    {
        for (int i = 0; i < fftSize; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos (kf::twoPi<float> * (float) i / (float) fftSize);
        for (auto& o : out) o.setSize (2, fftSize);
        for (auto& s : spectrum) s.assign (fftSize * 2, 0.0f);
        work.assign (fftSize * 2, 0.0f);
        clear();
    }
    void clear()
    {
        in.clear();
        for (auto& o : out) o.clear();
        at = count = 0;
    }
};

namespace
{
kf::String hzText (float f) { return f >= 1000.0f ? ui::number (f / 1000.0f, f >= 10000.0f ? 0 : 1) + " kHz" : kf::String (kf::roundToInt (f)) + " Hz"; }
} // namespace

DevicePanel* makeStereoSplitEditor (DeviceInstance&, StereoSplitProcessor&);   // below

StereoSplitProcessor::StereoSplitProcessor (PluginManager& pm)
    : SplitProcessor (pm, "Stereo Split", "stereo-split"), stft (std::make_unique<Stft>())
{
    // Its panel, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<StereoSplitProcessor> ([] (DeviceInstance& held, StereoSplitProcessor& p) { return makeStereoSplitEditor (held, p); }), true);
    (void) panel;
    auto m = std::make_unique<kf::audio::ParameterChoice> ("mode", 1, "Split", std::vector<kf::String> { "Left, Middle, Right", "Middle and Sides" }, 0);
    modeParam = m.get();
    addParameter (std::move (m));
    const char* ids[] { "leftEdge", "rightEdge" };
    const char* names[] { "Left Edge", "Right Edge" };
    for (int k = 0; k < 2; ++k)
    {
        auto e = std::make_unique<kf::audio::ParameterFloat> (ids[k], 1, names[k], kf::audio::Range<float> (-1.0f, 1.0f), k == 0 ? -0.3f : 0.3f,
                                                              kf::audio::ParameterAttributes {}, [] (float v, int) { return own (panText (v)); });
        edgeParam[(size_t) k] = e.get();
        addParameter (std::move (e));
    }
    addPartParameters (left, "left_", "Left");
    addPartParameters (middle, "middle_", "Middle");
    addPartParameters (right, "right_", "Right");
    addPartParameters (sides, "sides_", "Sides");
    shownLevel.fill (-96.0f);
    modeParam->addListener (this);
}

StereoSplitProcessor::~StereoSplitProcessor()
{
    modeParam->removeListener (this);
    cancelPendingUpdate();
}

kf::String StereoSplitProcessor::panText (float p)
{
    if (std::abs (p) < 0.005f) return "Centre";
    return kf::String (kf::roundToInt (std::abs (p) * 100.0f)) + (p < 0 ? "% L" : "% R");
}

float StereoSplitProcessor::pointHz (int i) { return 30.0f * std::pow (16000.0f / 30.0f, (float) i / (float) (points - 1)); }

//==============================================================================
SplitProcessor::InUse StereoSplitProcessor::partsInUse() const
{
    InUse u;
    if (mode() == Mode::middleSides) { u.at[0] = middle; u.at[1] = sides; u.count = 2; }
    else { u.at[0] = left; u.at[1] = middle; u.at[2] = right; u.count = 3; }
    return u;
}

kf::String StereoSplitProcessor::partName (int p) const
{
    const char* names[] { "Left", "Middle", "Right", "Sides" };
    return names[kf::limit (0, 3, p)];
}

kf::String StereoSplitProcessor::partDetail (int p) const
{
    if (mode() == Mode::middleSides) return p == sides ? "What differs between the sides" : "What both sides share";
    if (p == left) return "Left of " + panText (edge (0));
    if (p == right) return "Right of " + panText (edge (1));
    return panText (edge (0)) + ui::u8 (" \xe2\x80\x93 ") + panText (edge (1));
}

float StereoSplitProcessor::edge (int k) const
{
    // In order and apart, whatever automation asks.
    const float e0 = kf::limit (-1.0f, 1.0f - softness, edgeParam[0]->get());
    if (k == 0) return e0;
    return kf::limit (e0 + softness, 1.0f, edgeParam[1]->get());
}

void StereoSplitProcessor::setEdge (int k, float wanted)
{
    if (k < 0 || k > 1) return;
    const float lo = k == 0 ? -1.0f : edge (0) + softness;
    const float hi = k == 0 ? edge (1) - softness : 1.0f;
    auto* p = edgeParam[(size_t) k];
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (kf::limit (lo, kf::largest (lo, hi), wanted)));
    p->endChangeGesture();
    changed();
}

void StereoSplitProcessor::setMode (Mode m)
{
    modeParam->beginChangeGesture();
    modeParam->setValueNotifyingHost (modeParam->convertTo0to1 ((float) (int) m));
    modeParam->endChangeGesture();
    cancelPendingUpdate();
    modeChanged();
}

void StereoSplitProcessor::parameterValueChanged (int, float) { triggerAsyncUpdate(); }   // perhaps on the audio thread
void StereoSplitProcessor::handleAsyncUpdate() { modeChanged(); }
void StereoSplitProcessor::stateLoaded() { cancelPendingUpdate(); modeChanged(); }

void StereoSplitProcessor::modeChanged()
{
    const int wanted = modeParam->getIndex();
    if (wanted == modeInPlay.load()) return;
    {
        const kf::ScopedLock sl (lock);
        modeInPlay = wanted;
        stft->clear();
    }
    // The parts no longer shown keep their plug-ins (back when shown again), and their windows close.
    const auto inUse = partsInUse();
    for (int p = 0; p < maxParts; ++p)
        if (std::find (inUse.begin(), inUse.end(), p) == inUse.end())
            for (int i = 0; i < perPart; ++i) closeWindow (p, i);
    updateLatency();
    changed();
}

//==============================================================================
void StereoSplitProcessor::prepareSplit (double, int) { stft->clear(); }
void StereoSplitProcessor::resetSplit() { stft->clear(); }

void StereoSplitProcessor::listen (const kf::audio::Buffer<float>& buffer, int n)
{
    int at = ringAt.load (std::memory_order_relaxed);
    const bool stereo = buffer.getNumChannels() > 1;
    for (int i = 0; i < n; ++i)
    {
        ringL[(size_t) at] = buffer.getSample (0, i);
        ringR[(size_t) at] = buffer.getSample (stereo ? 1 : 0, i);
        at = (at + 1) & (fftSize - 1);
    }
    ringAt.store (at, std::memory_order_release);
}

void StereoSplitProcessor::split (const kf::audio::Buffer<float>& input, int n)
{
    if (mode() == Mode::middleSides)
    {
        // What both share, in both; what differs, on the left, and its opposite on the right.
        auto& m = partsArray[middle].buffer;
        auto& s = partsArray[sides].buffer;
        auto* l = input.getReadPointer (0);
        auto* r = input.getReadPointer (1);
        for (int i = 0; i < n; ++i)
        {
            const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]);
            m.setSample (0, i, mid);
            m.setSample (1, i, mid);
            s.setSample (0, i, side);
            s.setSample (1, i, -side);
        }
        return;
    }
    auto& st = *stft;
    for (int i = 0; i < n; ++i)
    {
        for (int ch = 0; ch < 2; ++ch) st.in.setSample (ch, st.at, input.getSample (ch, i));
        for (int k = 0; k < 3; ++k)
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* o = st.out[(size_t) k].getWritePointer (ch);
                partsArray[(size_t) k].buffer.setSample (ch, i, o[st.at]);
                o[st.at] = 0;
            }
        st.at = (st.at + 1) % fftSize;
        if (++st.count == hop) { st.count = 0; frame(); }
    }
}

void StereoSplitProcessor::frame()
{
    auto& st = *stft;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto& s = st.spectrum[(size_t) ch];
        auto* in = st.in.getReadPointer (ch);
        for (int i = 0; i < fftSize; ++i) s[(size_t) i] = in[(st.at + i) % fftSize] * st.window[(size_t) i];
        std::fill (s.begin() + fftSize, s.end(), 0.0f);
        st.fft.performRealOnlyForwardTransform (s.data());
    }
    // Each frequency's place, by how loud it is on each side (-1 left, 1 right), and
    // its share in each part: edges softened over `softness`.
    const float e0 = edge (0), e1 = edge (1), w = softness;
    const auto& L = st.spectrum[0];
    const auto& R = st.spectrum[1];
    for (int j = 0; j <= fftSize / 2; ++j)
    {
        const float ml = std::hypot (L[(size_t) (2 * j)], L[(size_t) (2 * j + 1)]);
        const float mr = std::hypot (R[(size_t) (2 * j)], R[(size_t) (2 * j + 1)]);
        const float p = ml + mr > 1.0e-20f ? (mr - ml) / (ml + mr) : 0.0f;
        const float toLeft = kf::limit (0.0f, 1.0f, (e0 + 0.5f * w - p) / w);
        const float toRight = kf::limit (0.0f, 1.0f, (p - (e1 - 0.5f * w)) / w);
        st.mask[0][(size_t) j] = toLeft;
        st.mask[2][(size_t) j] = toRight;
        st.mask[1][(size_t) j] = 1.0f - toLeft - toRight;
    }
    // Each part back, windowed again, added in.
    const float scale = 1.0f / 1.5f;
    for (int k = 0; k < 3; ++k)
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto& s = st.spectrum[(size_t) ch];
            const auto& m = st.mask[(size_t) k];
            for (int j = 0; j < fftSize; ++j)
            {
                const float g = m[(size_t) (j <= fftSize / 2 ? j : fftSize - j)];
                st.work[(size_t) (2 * j)] = s[(size_t) (2 * j)] * g;
                st.work[(size_t) (2 * j + 1)] = s[(size_t) (2 * j + 1)] * g;
            }
            st.fft.performRealOnlyInverseTransform (st.work.data());
            auto* o = st.out[(size_t) k].getWritePointer (ch);
            for (int i = 0; i < fftSize; ++i) o[(st.at + i) % fftSize] += st.work[(size_t) i] * st.window[(size_t) i] * scale;
        }
}

//==============================================================================
void StereoSplitProcessor::picture (Picture& out)
{
    std::vector<float> l (fftSize * 2, 0.0f), r (fftSize * 2, 0.0f);
    const int at = ringAt.load (std::memory_order_acquire);
    for (int i = 0; i < fftSize; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (kf::twoPi<float> * (float) i / (float) fftSize);
        l[(size_t) i] = ringL[(size_t) ((at + i) & (fftSize - 1))] * w;
        r[(size_t) i] = ringR[(size_t) ((at + i) & (fftSize - 1))] * w;
    }
    for (int s = 0; s < scopeSamples; ++s)
    {
        const int k = (at - scopeSamples + s + fftSize) & (fftSize - 1);
        out.samples[(size_t) (2 * s)] = ringL[(size_t) k];
        out.samples[(size_t) (2 * s + 1)] = ringR[(size_t) k];
    }
    kf::dsp::FFT fft (fftOrder);
    fft.performFrequencyOnlyForwardTransform (l.data());
    fft.performFrequencyOnlyForwardTransform (r.data());
    for (int p = 0; p < points; ++p)
    {
        const double bin = pointHz (p) / rate * fftSize;
        const int b0 = kf::limit (1, fftSize / 2 - 1, (int) bin), b1 = kf::limit (b0, fftSize / 2 - 1, (int) (bin * 1.07) + 1);
        float sumL = 0, sumR = 0, most = 0;
        for (int k = b0; k <= b1; ++k)
        {
            sumL += l[(size_t) k];
            sumR += r[(size_t) k];
            most = kf::largest (most, l[(size_t) k], r[(size_t) k]);
        }
        const float db = kf::audio::gainToDecibels (most / (fftSize * 0.25f), -96.0f);
        // Falls slowly, rises at once, so it reads calmly.
        shownLevel[(size_t) p] = db > shownLevel[(size_t) p] ? db : shownLevel[(size_t) p] - 1.5f;
        out.level[(size_t) p] = shownLevel[(size_t) p];
        out.pan[(size_t) p] = sumL + sumR > 1.0e-9f ? (sumR - sumL) / (sumL + sumR) : 0.0f;
    }
}

//==============================================================================
namespace
{
// Low to high, through the track colours (content, not words).
kf::draw::Colour frequencyColour (float t)
{
    static const kf::draw::Colour stops[] { kf::draw::Colour (0xffE07A86), kf::draw::Colour (0xffE89A6B), kf::draw::Colour (0xffE3C26F), kf::draw::Colour (0xff9DCB7A),
                                  kf::draw::Colour (0xff7FC8B6), kf::draw::Colour (0xff6FA8DC), kf::draw::Colour (0xffB892D9) };
    const float x = kf::limit (0.0f, 1.0f, t) * 6.0f;
    const int i = kf::smallest (5, (int) x);
    return stops[i].interpolatedWith (stops[i + 1], x - (float) i);
}

// The vectorscope: the middle straight up, left and right on the diagonals, louder
// further out; each frequency a dot at its place; the parts shaded behind, and
// (Left, Middle, Right) their edges to drag, never past one another.
class Scope : public kf::ui::View, private kf::Timer
{
public:
    explicit Scope (StereoSplitProcessor& p) : proc (p) { picture.level.fill (-96.0f); startTimerHz (30); }

    static constexpr float floorDb = -60.0f;
    float radius() const { return kf::largest (20.0f, kf::smallest ((float) getWidth() * 0.5f - 22.0f, (float) getHeight() - 52.0f)); }
    kf::draw::Point centre() const { return { (float) getWidth() * 0.5f, (float) getHeight() - 26.0f }; }
    kf::draw::Point at (float angle, float r) const { return centre() + kf::draw::Point (r * std::sin (angle), -r * std::cos (angle)); }
    static float angleOf (float pan) { return std::atan (kf::limit (-1.0f, 1.0f, pan)); }   // a sound's place: as on the scope
    float out (float db) const { return radius() * kf::limit (0.0f, 1.0f, (db - floorDb) / -floorDb); }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        const auto bounds = uikf::area (*this).toFloat();
        g.setColour (theme::roll);
        g.fillRoundedRectangle (bounds, theme::cornerRadius);
        const float R = radius();
        const auto c = centre();
        const auto disc = kf::draw::Rect (2 * R, 2 * R).withCentre (c);
        const bool lmr = proc.mode() == StereoSplitProcessor::Mode::leftMiddleRight;
        const float half = kf::halfPi<float>;
        g.setFont (theme::font (theme::smallPoints));

        // The parts.
        auto wedge = [&] (float from, float to, kf::draw::Colour colour)
        {
            kf::draw::Shape p;   // a pie's slice, as JUCE's addPieSegment
            p.addPieSegment (disc, from, to, 0.0f);
            g.setColour (colour);
            g.fillPath (p);
        };
        auto label = [&] (const kf::String& text, float angle, float r)
        {
            g.setColour (theme::textSecondary);
            g.drawText (text, kf::draw::Rect (80, 14).withCentre (at (angle, r)), kf::draw::centred, false);
        };
        if (lmr)
        {
            const float a0 = angleOf (proc.edge (0)), a1 = angleOf (proc.edge (1));
            wedge (-half, a0, theme::lane);
            wedge (a0, a1, theme::sunken);
            wedge (a1, half, theme::lane);
            label ("Left", 0.5f * (-half + a0), R * 0.55f);
            label ("Middle", 0.5f * (a0 + a1), R * 0.55f);
            label ("Right", 0.5f * (a1 + half), R * 0.55f);
        }
        else
        {
            wedge (-half, half, theme::lane);
            label ("Middle", 0.0f, R * 0.55f);
            label ("Sides", -half * 0.86f, R * 0.8f);
            label ("Sides", half * 0.86f, R * 0.8f);
        }
        // Rings every 12 dB, and the middle, left and right.
        g.setColour (theme::rule);
        for (float db = -48.0f; db <= 0.0f; db += 12.0f)
        {
            kf::draw::Shape arc;
            arc.addCentredArc (c.x, c.y, out (db), out (db), -half, half, true);
            g.strokePath (arc, kf::draw::Stroke (1.0f));
        }
        g.drawLine (c.x - R, c.y, c.x + R, c.y, 1.0f);
        for (float a : { -half * 0.5f, 0.0f, half * 0.5f }) { const auto e = at (a, R); g.drawLine (c.x, c.y, e.x, e.y, 1.0f); }
        g.setColour (theme::textSecondary);
        g.drawText ("L", kf::draw::Rect (14, 14).withCentre (at (-half * 0.5f, R + 9)), kf::draw::centred, false);
        g.drawText ("M", kf::draw::Rect (14, 14).withCentre (at (0.0f, R + 9)), kf::draw::centred, false);
        g.drawText ("R", kf::draw::Rect (14, 14).withCentre (at (half * 0.5f, R + 9)), kf::draw::centred, false);

        // The samples: a sound panned to one side on its diagonal, the opposite of each other out at the sides.
        g.setColour (theme::scrollGrab);
        for (int s = 0; s < StereoSplitProcessor::scopeSamples; ++s)
        {
            const float l = picture.samples[(size_t) (2 * s)], r = picture.samples[(size_t) (2 * s + 1)];
            const float size = std::sqrt (l * l + r * r);
            if (size < 0.001f) continue;
            float x = (r - l), y = (l + r);
            if (y < 0) { x = -x; y = -y; }   // the lower half folded up
            const auto p = at (std::atan2 (x, y), out (kf::audio::gainToDecibels (size)));
            g.fillRect (p.x - 0.75f, p.y - 0.75f, 1.5f, 1.5f);
        }
        // Each frequency at its place.
        for (int i = 0; i < StereoSplitProcessor::points; ++i)
        {
            const float db = picture.level[(size_t) i];
            if (db <= floorDb) continue;
            const auto p = at (angleOf (picture.pan[(size_t) i]), out (db));
            g.setColour (frequencyColour ((float) i / (StereoSplitProcessor::points - 1)));
            g.fillEllipse (kf::draw::Rect (5.0f, 5.0f).withCentre (p));
        }
        // The edges, to drag.
        if (lmr)
            for (int k = 0; k < 2; ++k)
            {
                const float a = angleOf (proc.edge (k));
                const bool hot = k == dragging || k == hovering;
                g.setColour (hot ? theme::accent : theme::control);
                const auto e = at (a, R);
                g.drawLine (c.x, c.y, e.x, e.y, 2.0f);
                g.fillEllipse (kf::draw::Rect (12.0f, 12.0f).withCentre (at (a, R * 0.8f)));
                g.setColour (theme::text);
                const auto tp = at (a, R * 0.8f) + kf::draw::Point (k == 0 ? -46.0f : 46.0f, -12.0f);
                g.drawText (StereoSplitProcessor::panText (proc.edge (k)), kf::draw::Rect (70, 14).withCentre (tp), kf::draw::centred, false);
            }
        // What the dots are.
        auto key = bounds.reduced (10, 4).removeFromBottom (14);
        g.setColour (theme::textSecondary);
        g.drawText ("Low", key.removeFromLeft (28), kf::draw::centredLeft, false);
        for (int i = 0; i < 7; ++i)
        {
            g.setColour (frequencyColour ((float) i / 6.0f));
            g.fillEllipse (key.removeFromLeft (10).withSizeKeepingCentre (6, 6));
        }
        g.setColour (theme::textSecondary);
        key.removeFromLeft (4);
        g.drawText ("High", key.removeFromLeft (32), kf::draw::centredLeft, false);
        g.drawText ("Louder further out", key, kf::draw::centredRight, false);
    }

    int edgeNear (kf::draw::Point m) const
    {
        if (proc.mode() != StereoSplitProcessor::Mode::leftMiddleRight) return -1;
        const auto c = centre();
        const float d = m.getDistanceFrom (c);
        if (d < radius() * 0.12f || d > radius() * 1.08f) return -1;
        const float a = std::atan2 (m.x - c.x, c.y - m.y);
        int best = -1;
        float near = 0.09f;
        for (int k = 0; k < 2; ++k)
            if (const float diff = std::abs (a - angleOf (proc.edge (k))); diff < near) { near = diff; best = k; }
        return best;
    }

    void mouseMove (const kf::ui::Mouse& m) override
    {
        const uikf::Event e (m);
        const int near = edgeNear (e.position);
        if (near != hovering) { hovering = near; repaint(); }
        setMouseCursor (near >= 0 ? kf::ui::Cursor::Kind::draggingHand : kf::ui::Cursor::Kind::normal);
    }
    void mouseExit (const kf::ui::Mouse&) override { hovering = -1; repaint(); }
    void mouseDown (const kf::ui::Mouse& m) override { const uikf::Event e (m); dragging = edgeNear (e.position); }
    void mouseDrag (const kf::ui::Mouse& m) override
    {
        const uikf::Event e (m);
        if (dragging < 0) return;
        const auto c = centre();
        const float a = kf::limit (-kf::halfPi<float> * 0.5f, kf::halfPi<float> * 0.5f, std::atan2 (e.position.x - c.x, c.y - e.position.y));
        proc.setEdge (dragging, std::tan (a));   // kept apart from the other
        repaint();
    }
    void mouseUp (const kf::ui::Mouse&) override { dragging = -1; repaint(); }

    StereoSplitProcessor& proc;
    StereoSplitProcessor::Picture picture;
    int dragging = -1, hovering = -1;

private:
    void timerCallback() override
    {
        proc.picture (picture);
        repaint();
    }
};

class StereoSplitEditor : public DevicePanel
{
public:
    // `held` is the Stereo Split as the engine holds it (its DeviceInstance), `p` the Stereo Split itself.
    StereoSplitEditor (DeviceInstance& held, StereoSplitProcessor& p) : DevicePanel (held), proc (p), owner (held), scope (p)
    {
        lmr.onClick = [this] { proc.setMode (StereoSplitProcessor::Mode::leftMiddleRight); };
        ms.onClick = [this] { proc.setMode (StereoSplitProcessor::Mode::middleSides); };
        addAndMakeVisible (lmr);
        addAndMakeVisible (ms);
        addAndMakeVisible (scope);
        proc.onChanged = [this, alive = std::weak_ptr<bool> (alive)] { if (! alive.expired()) rebuild(); };
        setResizable (true, false);
        setSize (900, 330);
        rebuild();
    }
    ~StereoSplitEditor() override { proc.onChanged = nullptr; }

    void rebuild()
    {
        columns.clear();
        for (int part : proc.partsInUse()) addAndMakeVisible (*columns.add (makePartColumn (owner, proc, part).release()));
        lmr.setToggleState (proc.mode() == StereoSplitProcessor::Mode::leftMiddleRight, dontSendNotification);
        ms.setToggleState (proc.mode() == StereoSplitProcessor::Mode::middleSides, dontSendNotification);
        resized();
        repaint();
    }

    void paint (kf::draw::Canvas& c) override { c.setColour (theme::sunken); c.fillAll(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (theme::px (24));
        for (auto* b : { &lmr, &ms }) { b->setBounds (top.removeFromLeft (b->idealWidth (theme::smallControl))); top.removeFromLeft (6); }
        r.removeFromTop (6);
        scope.setBounds (r.removeFromLeft (kf::smallest (380, r.getWidth() / 2)).toFloat());
        r.removeFromLeft (6);
        const int n = columns.size();
        const int w = n > 0 ? (r.getWidth() - 6 * (n - 1)) / n : 0;
        for (auto* c : columns) { c->setBounds (r.removeFromLeft (w).toFloat()); r.removeFromLeft (6); }
    }

    StereoSplitProcessor& proc;
    DeviceInstance& owner;
    theme::HouseButton lmr { "Left, Middle, Right", "Split by where each frequency sits: left of the left edge, between the edges, right of the right edge." };
    theme::HouseButton ms { "Middle and Sides", "Split into what both sides share and what differs between them." };
    Scope scope;   // Kalibre's own view (0197)
    OwnedArray<kf::ui::View> columns;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
} // namespace

DevicePanel* makeStereoSplitEditor (DeviceInstance& held, StereoSplitProcessor& p) { return new StereoSplitEditor (held, p); }

} // namespace kal
