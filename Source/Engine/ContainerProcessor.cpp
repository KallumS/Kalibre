#include "Locks.h"
#include "OwnedArray.h"
#include "Pen.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Gain.h"
#include "Maths.h"
#include "ContainerProcessor.h"
#include "Dsp.h"
#include "Base64.h"
#include "OwnTypes.h"
#include "XmlElement.h"

#include "Editors.h"
#include "PanLaw.h"
#include "PluginManager.h"
#include "Theme.h"
#include "Uikf.h"
#include "Messages.h"


namespace kal
{

// A three-way Linkwitz-Riley split, as multiband processors do it: below
// the band, the band, above it. The three add up to the input's level at
// every frequency (only the phase turns, near the edges).
struct ContainerProcessor::Slot::Filters
{
    kf::dsp::LinkwitzRiley<float> atLow, atHigh, alignLow;   // splits at each edge; the low part turned as the high split turns the rest
};

std::function<void (std::function<void (const PluginRef&)>)> ContainerProcessor::choosePlugin;

PluginRef containerRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "container";
    r.name = "Container";
    return r;
}

namespace
{
// Loudness no sound has is a plug-in in it breaking (0239): not to be matched.
bool heardSound (double lufs) { return std::isfinite (lufs) && lufs < 60.0; }

kf::String hz (float f) { return f >= 1000.0f ? ui::number (f / 1000.0f, f >= 10000.0f ? 0 : 1) + " kHz" : kf::String (kf::roundToInt (f)) + " Hz"; }

kf::audio::Range<float> hzRange()
{
    kf::audio::Range<float> r (20.0f, 20000.0f);
    r.setSkewForCentre (632.0f);   // the middle of the knob is the middle of the spectrum, in octaves
    return r;
}
} // namespace

DevicePanel* makeContainerEditor (DeviceInstance&, ContainerProcessor&);   // below

ContainerProcessor::ContainerProcessor (PluginManager& pm)
    : plugins (pm)
{
    // Its panel, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<ContainerProcessor> ([] (DeviceInstance& held, ContainerProcessor& p) { return makeContainerEditor (held, p); }), true);
    (void) panel;
    using namespace kf::audio;
    auto match = std::make_unique<ParameterBool> ("match", 1, "Match Loudness", false);
    matchLoudness = match.get();
    addParameter (std::move (match));
    for (int i = 0; i < slotCount; ++i)
    {
        auto& s = slots[(size_t) i];
        const kf::String n (i + 1), id ("s" + n + "_");
        auto hzText = [] (float v, int) { return own (hz (v)); };
        ParameterAttributes db;
        db.label = "dB";
        auto on = std::make_unique<ParameterBool> (own (id + "on"), 1, own (n + " On"), true);
        auto solo = std::make_unique<ParameterBool> (own (id + "solo"), 1, own (n + " Solo"), false);
        auto width = std::make_unique<ParameterChoice> (own (id + "width"), 1, own (n + " Stereo, Mid or Side"),
                                                        std::vector<kf::String> { "Stereo", "Mid", "Side" }, 0);
        auto low = std::make_unique<ParameterFloat> (own (id + "low"), 1, own (n + " Band Low"), hzRange(), 20.0f, ParameterAttributes {}, hzText);
        auto high = std::make_unique<ParameterFloat> (own (id + "high"), 1, own (n + " Band High"), hzRange(), 20000.0f, ParameterAttributes {}, hzText);
        auto gain = std::make_unique<ParameterFloat> (own (id + "gain"), 1, own (n + " Volume"), kf::audio::Range<float> (-60.0f, 12.0f, 0.1f, 2.5f), 0.0f, db);
        auto pan = std::make_unique<ParameterFloat> (own (id + "pan"), 1, own (n + " Pan"), kf::audio::Range<float> (-1.0f, 1.0f, 0.01f), 0.0f, ParameterAttributes {},
                                                     // Its words as JUCE wrote them, "-0.00" in the middle on the Mac: the kept answers have it so.
                                                     [] (float v, int length) { const kf::String said (v, 2); return length > 0 ? said.substring (0, length) : said; });
        s.on = on.get(); s.solo = solo.get(); s.width = width.get(); s.low = low.get(); s.high = high.get(); s.gainDb = gain.get(); s.pan = pan.get();
        addParameter (std::move (on));
        addParameter (std::move (solo));
        addParameter (std::move (width));
        addParameter (std::move (low));
        addParameter (std::move (high));
        addParameter (std::move (gain));
        addParameter (std::move (pan));
    }
    // Mono (0118) last, after every parameter there was before it.
    for (int i = 0; i < slotCount; ++i)
    {
        const kf::String n (i + 1);
        auto mono = std::make_unique<kf::audio::ParameterBool> (own ("s" + n + "_mono"), 1, own (n + " Mono"), false);
        slots[(size_t) i].mono = mono.get();
        addParameter (std::move (mono));
    }
}

ContainerProcessor::~ContainerProcessor()
{
    for (auto& s : slots)
        if (s.plugin)
            editors::close (s.plugin->getActiveEditor());
}

kf::audio::Processor::Description ContainerProcessor::describe() const
{
    Description d;
    d.manufacturer = "Kalibre";
    d.identifier = "container";
    d.category = "Effect";
    return d;
}

double ContainerProcessor::getTailLengthSeconds() const
{
    double tail = 0;
    for (auto& s : slots) if (s.plugin) tail = kf::largest (tail, s.plugin->getTailLengthSeconds());
    return tail;
}

int ContainerProcessor::firstEmpty() const
{
    for (int i = 0; i < slotCount; ++i) if (! slots[(size_t) i].used()) return i;
    return slotCount;
}

//==============================================================================
void ContainerProcessor::prepareSlot (Slot& s)
{
    s.latency = s.plugin ? s.plugin->getLatencySamples() : 0;
    s.held.setSize (2, s.latency + 1);
    s.held.clear();
    s.heldAt = 0;
    if (! s.filters) s.filters = std::make_shared<Slot::Filters>();
    for (auto* f : { &s.filters->atLow, &s.filters->atHigh, &s.filters->alignLow }) f->prepare (rate, 2);
    s.filters->alignLow.setType (kf::dsp::LinkwitzRiley<float>::Type::allpass);
}

void ContainerProcessor::updateLatency()
{
    int total = 0;
    for (auto& s : slots) if (s.plugin) total += s.plugin->getLatencySamples();
    if (total != getLatencySamples()) setLatencySamples (total);
}

bool ContainerProcessor::loadPlugin (int i, const PluginRef& ref, kf::String& error)
{
    if (i < 0 || i >= slotCount) return false;
    auto instance = plugins.create (ref, rate, block, error);
    if (! instance) return false;
    instance->setPlayConfigDetails (2, 2, rate, block);
    instance->prepareToPlay (rate, block);
    {
        const kf::ScopedLock sl (slotLock);
        auto& s = slots[(size_t) i];
        if (s.plugin) editors::close (s.plugin->getActiveEditor());
        s.ref = ref;
        s.plugin = std::move (instance);
        prepareSlot (s);
    }
    updateLatency();
    if (onSlotsChanged) onSlotsChanged();
    return true;
}

void ContainerProcessor::clearSlot (int i)
{
    if (i < 0 || i >= slotCount) return;
    {
        const kf::ScopedLock sl (slotLock);
        auto& s = slots[(size_t) i];
        if (s.plugin) editors::close (s.plugin->getActiveEditor());
        s.plugin.reset();
        s.ref = {};
        prepareSlot (s);
    }
    // The places after it move up, so the used ones stay together.
    for (int k = i; k + 1 < slotCount; ++k) moveSlot (k + 1, k);
    using Ranged = kf::audio::RangedParameter;
    for (auto* p : { (Ranged*) slots.back().on, (Ranged*) slots.back().solo, (Ranged*) slots.back().width,
                     (Ranged*) slots.back().low, (Ranged*) slots.back().high, (Ranged*) slots.back().gainDb,
                     (Ranged*) slots.back().pan, (Ranged*) slots.back().mono })
        p->setValueNotifyingHost (p->getDefaultValue());
    updateLatency();
    if (onSlotsChanged) onSlotsChanged();
}

void ContainerProcessor::moveSlot (int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= slotCount || to >= slotCount) return;
    const kf::ScopedLock sl (slotLock);
    auto& a = slots[(size_t) from];
    auto& b = slots[(size_t) to];
    std::swap (a.ref, b.ref);
    std::swap (a.plugin, b.plugin);
    // The settings go with the plug-in; the parameters stay where they are.
    for (auto [pa, pb] : { std::pair<kf::audio::RangedParameter*, kf::audio::RangedParameter*> { a.on, b.on }, { a.solo, b.solo }, { a.width, b.width },
                           { a.low, b.low }, { a.high, b.high }, { a.gainDb, b.gainDb }, { a.pan, b.pan }, { a.mono, b.mono } })
    {
        const float va = pa->getValue(), vb = pb->getValue();
        pa->setValueNotifyingHost (vb);
        pb->setValueNotifyingHost (va);
    }
    prepareSlot (a);
    prepareSlot (b);
    if (onSlotsChanged) onSlotsChanged();
}

void ContainerProcessor::prepareToPlay (double sr, int bs)
{
    rate = sr;
    block = bs;
    toPlugin.setSize (2, bs);
    passing.setSize (2, bs);
    input.setSize (2, bs);
    inMeter.prepare (sr);
    outMeter.prepare (sr);
    const kf::ScopedLock sl (slotLock);
    for (auto& s : slots)
    {
        if (s.plugin)
        {
            s.plugin->setPlayConfigDetails (2, 2, sr, bs);
            s.plugin->prepareToPlay (sr, bs);
        }
        prepareSlot (s);
    }
    updateLatency();
}

void ContainerProcessor::releaseResources()
{
    for (auto& s : slots) if (s.plugin) s.plugin->releaseResources();
}

// What its plug-ins and its own filters hold let go, or one that broke stays so (0239).
void ContainerProcessor::reset()
{
    const kf::ScopedLock sl (slotLock);
    for (auto& s : slots)
    {
        if (s.plugin) s.plugin->reset();
        prepareSlot (s);
    }
    // Match Loudness carries on as it was, unless what it heard wasn't sound.
    if (heardSound (inMeter.shortTerm()) && heardSound (outMeter.shortTerm())) return;
    inMeter.reset();
    outMeter.reset();
}

//==============================================================================
void ContainerProcessor::processSlot (Slot& s, kf::audio::Buffer<float>& x, int n, bool active)
{
    auto* l = x.getWritePointer (0);
    auto* r = x.getWritePointer (1);
    const int size = s.held.getNumSamples();
    auto hold = [&s, size] (int ch, float v)
    {
        s.held.setSample (ch, s.heldAt, v);
        return s.held.getSample (ch, (s.heldAt - s.latency + size) % size);
    };

    if (! active)
    {
        // Off: the sound passes, held back as long as the plug-in would hold it.
        for (int i = 0; i < n; ++i)
        {
            l[i] = hold (0, l[i]);
            r[i] = hold (1, r[i]);
            s.heldAt = (s.heldAt + 1) % size;
        }
        return;
    }

    const bool lowEdge = s.hasLowEdge(), highEdge = s.hasHighEdge();
    auto& atLow = s.filters->atLow;
    auto& atHigh = s.filters->atHigh;
    auto& alignLow = s.filters->alignLow;
    if (lowEdge) atLow.setCutoffFrequency (kf::smallest (s.low->get(), (float) rate * 0.45f));
    if (highEdge) { atHigh.setCutoffFrequency (kf::smallest (s.high->get(), (float) rate * 0.45f)); alignLow.setCutoffFrequency (atHigh.getCutoffFrequency()); }
    const auto width = (Width) s.width->getIndex();
    const bool mono = s.mono->get();

    // What the plug-in hears, and what passes by.
    auto* pl = toPlugin.getWritePointer (0);
    auto* pr = toPlugin.getWritePointer (1);
    auto* dl = passing.getWritePointer (0);
    auto* dr = passing.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        // The band, and the rest: below it (turned to line up) and above it.
        float al = l[i], ar = r[i], rl = 0, rr = 0;
        float in[2] { l[i], r[i] }, band[2], rest[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            float x = in[ch], below = 0, above = 0;
            if (lowEdge) atLow.processSample (ch, x, below, x);
            if (highEdge)
            {
                float upper = 0;
                atHigh.processSample (ch, x, x, upper);
                above = upper;
                if (lowEdge) below = alignLow.processSample (ch, below);
            }
            band[ch] = x;
            rest[ch] = below + above;
        }
        al = band[0]; ar = band[1]; rl = rest[0]; rr = rest[1];
        const float mid = 0.5f * (al + ar), side = 0.5f * (al - ar);
        // Mono: both sides as one to the plug-in, nothing passing by but what's outside the band.
        if (mono) { pl[i] = mid; pr[i] = mid; dl[i] = rl; dr[i] = rr; continue; }
        switch (width)
        {
            case Width::Stereo: pl[i] = al;   pr[i] = ar;   dl[i] = rl;        dr[i] = rr;        break;
            case Width::Mid:    pl[i] = mid;  pr[i] = mid;  dl[i] = rl + side; dr[i] = rr - side; break;
            case Width::Side:   pl[i] = side; pr[i] = side; dl[i] = rl + mid;  dr[i] = rr + mid;  break;
        }
    }

    noMidi.clear();
    kf::audio::Buffer<float> view (toPlugin.getArrayOfWritePointers(), 2, n);
    s.plugin->processBlock (view, noMidi);

    // What the plug-in changed, at its volume and pan, joins what passed by.
    const float g = kf::audio::decibelsToGain (s.gainDb->get(), -60.0f);
    const float pan = s.pan->get();
    const auto [panL, panR] = panGains (pan);
    const float gl = g * panL, gr = g * panR;
    for (int i = 0; i < n; ++i)
    {
        float yl = pl[i], yr = pr[i];
        if (mono) { const float m = 0.5f * (yl + yr); yl = m; yr = m; }
        else if (width == Width::Mid)  { const float m = 0.5f * (yl + yr); yl = m; yr = m; }
        if (width == Width::Side) { const float sd = 0.5f * (yl + yr); yl = sd; yr = -sd; }
        // Where the plug-in's sound meets what passed it by: added at 64 bits (0081).
        l[i] = (float) ((double) hold (0, dl[i]) + (double) gl * (double) yl);
        r[i] = (float) ((double) hold (1, dr[i]) + (double) gr * (double) yr);
        s.heldAt = (s.heldAt + 1) % size;
    }
}

void ContainerProcessor::processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    auto& buffer = audio;   // the plug-ins in it are Kalibre's own devices (0199 layer 7, piece 5c)
    midi.clear();
    const int n = buffer.getNumSamples();
    const kf::ScopedTryLock tl (slotLock);
    if (! tl.isLocked() || n > toPlugin.getNumSamples() || buffer.getNumChannels() < 2) return;   // passes through

    for (int ch = 0; ch < 2; ++ch) input.copyFrom (ch, 0, buffer, ch, 0, n);
    bool anySolo = false;
    for (auto& s : slots) anySolo = anySolo || (s.plugin && s.solo->get());
    for (auto& s : slots)
        if (s.plugin)
            processSlot (s, buffer, n, s.on->get() && (! anySolo || s.solo->get()));

    // Match Loudness: what goes out, turned to the short-term loudness of what came in.
    inMeter.process (input.getReadPointer (0), input.getReadPointer (1), n);
    outMeter.process (buffer.getReadPointer (0), buffer.getReadPointer (1), n);
    const double in = inMeter.shortTerm(), out = outMeter.shortTerm();
    const bool on = matchLoudness->get();
    float target = compensationDb;
    if (! on) target = 0;
    else if (in > -70 && out > -70 && heardSound (in) && heardSound (out)) target = (float) kf::limit (-24.0, 24.0, in - out);
    // Moved there over about a second, so it never pumps.
    const float before = compensationDb;
    compensationDb += (target - compensationDb) * (1.0f - std::exp (-(float) n / (float) rate));
    appliedGainDb = compensationDb;
    if (std::abs (before) > 0.001f || std::abs (compensationDb) > 0.001f)
        buffer.applyGainRamp (0, n, kf::audio::decibelsToGain (before), kf::audio::decibelsToGain (compensationDb));
}

//==============================================================================
std::vector<std::uint8_t> ContainerProcessor::getState() const
{
    kf::XmlElement xml ("Container");
    for (auto* p : getParameters())
        xml.setAttribute (p->getParameterID(), (double) p->getValue());
    for (int i = 0; i < slotCount; ++i)
    {
        const auto& s = slots[(size_t) i];
        if (! s.used()) continue;
        auto* e = xml.createNewChildElement ("Slot");
        e->setAttribute ("index", i);
        e->setAttribute ("ref", kf::String (s.ref.description));
        e->setAttribute ("format", kf::String (s.ref.format));
        e->setAttribute ("identifier", kf::String (s.ref.identifier));
        e->setAttribute ("name", kf::String (s.ref.name));
        e->setAttribute ("uid", s.ref.uid);
        if (s.plugin)
        {
            const auto state = s.plugin->getStateInformation();
            e->setAttribute ("state", kf::base64::blockToText (state.data(), state.size()));
        }
    }
    const auto bytes = kf::xml::toBinary (xml);
    return { bytes.begin(), bytes.end() };
}

void ContainerProcessor::setState (const std::uint8_t* data, std::size_t size)
{
    auto xml = kf::xml::fromBinary (data, size);
    if (! xml || ! xml->hasTagName ("Container")) return;
    for (auto* e : xml->getChildWithTagNameIterator ("Slot"))
    {
        const int i = kf::limit (0, slotCount - 1, e->getIntAttribute ("index"));
        PluginRef r;
        r.description = e->getStringAttribute ("ref").toStdString();
        r.format = e->getStringAttribute ("format").toStdString();
        r.identifier = e->getStringAttribute ("identifier").toStdString();
        r.name = e->getStringAttribute ("name").toStdString();
        r.uid = e->getIntAttribute ("uid");
        kf::String error;
        // The same plug-in is kept, and left alone if it's set the same (a knob's undo).
        const auto& has = slots[(size_t) i];
        const bool same = has.plugin != nullptr && has.ref.format == r.format && has.ref.identifier == r.identifier && has.ref.uid == r.uid;
        if (same && editors::setAlready (*has.plugin, e->getStringAttribute ("state"))) continue;
        if (same || loadPlugin (i, r, error))
        {
            std::string state;
            kf::base64::blockFromText (e->getStringAttribute ("state"), state);
            if (! state.empty()) slots[(size_t) i].plugin->setStateInformation (state.data(), (int) state.size());
        }
        else
        {
            // A plug-in that's missing keeps its place: the sound passes it by.
            const kf::ScopedLock sl (slotLock);
            slots[(size_t) i].ref = r;
        }
    }
    for (auto* p : getParameters())
        if (xml->hasAttribute (p->getParameterID()))
            p->setValueNotifyingHost ((float) xml->getDoubleAttribute (p->getParameterID()));
    updateLatency();
    if (onSlotsChanged) onSlotsChanged();
}

//==============================================================================
namespace
{
// One plug-in's row: its name (click to see its window), On, Solo, Stereo/Mid/Side,
// the band's two edges, its volume and pan, and a menu.
// Kalibre's own view (kf::ui, 0197, layer 2), its buttons and knobs JUCE's inside it.
class SlotRow : public kf::ui::View
{
public:
    // `held` is the Container as JUCE holds it: the row's buttons and knobs turn its stand-ins.
    SlotRow (DeviceInstance& held, ContainerProcessor& p, int index, std::function<void (int)> show) : proc (p), i (index), showWindow (std::move (show))
    {
        auto& s = proc.slot (i);
        name.onClick = [this] { if (proc.slot (i).used()) showWindow (i); else choose(); };
        jucePart.add (name);
        if (! s.used()) return;
        for (auto* b : { &on, &solo }) { b->setClickingTogglesState (true); jucePart.add (*b); }
        attachments.add (new uikf::ButtonAttachment (*s.on, on));
        attachments.add (new uikf::ButtonAttachment (*s.solo, solo));
        width.onClick = [this]
        {
            kf::ui::Menu m;
            const auto* w = proc.slot (i).width;
            const char* tips[] { "Stereo: all of it", "Mid: only the middle (what both sides share)", "Side: only the sides (where they differ)" };
            const bool isMono = proc.slot (i).mono->get();
            for (int k = 0; k < 3; ++k)
                m.addItem (tips[k], true, ! isMono && w->getIndex() == k, [this, k]
                {
                    auto& s = proc.slot (i);
                    s.mono->setValueNotifyingHost (0.0f);
                    s.width->setValueNotifyingHost (s.width->convertTo0to1 ((float) k));
                    update();
                });
            m.addItem ("Mono: both sides as one, and one sent back", true, isMono, [this]
            {
                proc.slot (i).mono->setValueNotifyingHost (1.0f);
                update();
            });
            uikf::show (m, &width);
        };
        jucePart.add (width);
        for (auto* k : { &low, &high, &gain, &pan })
        {
            k->setSliderStyle (theme::Slider::RotaryHorizontalVerticalDrag);
            k->setTextBoxStyle (theme::Slider::NoTextBox, false, 0, 0);
            k->onValueChange = [this] { update(); };
            jucePart.add (*k);
        }
        low.setTitle ("Band Low");
        high.setTitle ("Band High");
        gain.setTitle ("Volume");
        pan.setTitle ("Pan");
        sliderAttachments.add (new uikf::SliderAttachment (*s.low, low));
        sliderAttachments.add (new uikf::SliderAttachment (*s.high, high));
        sliderAttachments.add (new uikf::SliderAttachment (*s.gainDb, gain));
        sliderAttachments.add (new uikf::SliderAttachment (*s.pan, pan));
        low.setDoubleClickReturnValue (true, 20.0);
        high.setDoubleClickReturnValue (true, 20000.0);
        gain.setDoubleClickReturnValue (true, 0.0);
        pan.setDoubleClickReturnValue (true, 0.0);
        menu.onClick = [this] { rowMenu(); };
        jucePart.add (menu);
        update();
    }

    void choose()
    {
        if (! ContainerProcessor::choosePlugin) return;
        ContainerProcessor::choosePlugin ([sp = this, alive = alive] (const PluginRef& r)
        {
            if (! *alive) return;
            kf::String error;
            auto& proc = sp->proc;
            const int at = sp->i;
            auto show = sp->showWindow;
            // Added: it's the one shown, and the container takes its size (0118).
            if (proc.loadPlugin (at, r, error) && show) show (at);
        });
    }

    void rowMenu()
    {
        kf::ui::Menu m;
        m.addItem ("Show Its Window", proc.slot (i).plugin != nullptr, false, [this] { showWindow (i); });
        m.addItem (ui::u8 ("Replace\xe2\x80\xa6"), [this] { choose(); });
        m.addSeparator();
        m.addItem ("Move Up", i > 0, false, [this] { proc.moveSlot (i, i - 1); });
        m.addItem ("Move Down", i + 1 < proc.firstEmpty(), false, [this] { proc.moveSlot (i, i + 1); });
        m.addSeparator();
        m.addItem ("Remove", [this] { proc.clearSlot (i); });
        uikf::show (m, &menu);
    }

    void update()
    {
        auto& s = proc.slot (i);
        if (! s.used()) return;
        width.setButtonText (s.mono->get() ? kf::String ("Mono") : s.width->getCurrentChoiceName());
        band = s.hasLowEdge() || s.hasHighEdge() ? hz (s.low->get()) + ui::u8 (" \xe2\x80\x93 ") + hz (s.high->get()) : kf::String ("All");
        low.setTooltip ("The band's low edge: " + hz (s.low->get()) + (s.hasLowEdge() ? kf::String() : kf::String (" (none)")) + ". Double-click for none.");
        high.setTooltip ("The band's high edge: " + hz (s.high->get()) + (s.hasHighEdge() ? kf::String() : kf::String (" (none)")) + ". Double-click for none.");
        gain.setTooltip ("Volume: " + kf::String (s.gainDb->get(), 1) + " dB. Double-click for 0 dB.");
        pan.setTooltip ("Pan. Double-click for the centre.");
        repaint();
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.setColour (theme::rule);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        if (! proc.slot (i).used()) return;
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (band, bandArea, kf::draw::centredLeft, true);
        if (proc.slot (i).plugin == nullptr)
        {
            g.setColour (theme::warnText);
            g.drawText ("Missing: passes the sound by", name.getBounds().translated (0, 0), kf::draw::centredRight, true);
        }
    }

    void resized() override
    {
        auto r = uikf::area (*this).reduced (2, 3);
        const int k = r.getHeight(), gap = theme::px (14);
        menu.setBounds (r.removeFromRight (theme::px (26)));
        r.removeFromRight (gap);
        pan.setBounds (r.removeFromRight (k));
        r.removeFromRight (gap);
        gain.setBounds (r.removeFromRight (k));
        r.removeFromRight (gap);
        bandArea = r.removeFromRight (theme::px (110));
        r.removeFromRight (theme::px (20));
        high.setBounds (r.removeFromRight (k));
        r.removeFromRight (gap);
        low.setBounds (r.removeFromRight (k));
        r.removeFromRight (6);
        width.setBounds (r.removeFromRight (theme::px (56)));
        r.removeFromRight (4);
        solo.setBounds (r.removeFromRight (theme::px (24)));
        r.removeFromRight (2);
        on.setBounds (r.removeFromRight (theme::px (34)));
        r.removeFromRight (6);
        name.setBounds (r);
    }

    ContainerProcessor& proc;
    int i;
    std::function<void (int)> showWindow;
    theme::HouseButton name { proc.slot (i).used() ? kf::String (proc.slot (i).ref.name) : ui::u8 ("Add Plug-in\xe2\x80\xa6"),
                              proc.slot (i).used() ? "Click to see its window here." : "Put an audio effect in the container." };
    theme::HouseButton on { "On", "Switch it on or off: off, the sound passes it by." , true };
    theme::HouseButton solo { "S", "Solo: with any soloed, only those play.", true };
    theme::HouseButton width { "Stereo", "What it hears and changes: all of it, only the middle, only the sides, or both sides as one (Mono)." };
    theme::HouseButton menu { ui::u8 ("\xe2\x8b\xaf"), "Show its window, replace, move or remove it." };
    theme::Slider low, high, gain, pan;
    kf::draw::IntRect bandArea;
    kf::String band;
    kf::OwnedArray<uikf::ButtonAttachment> attachments;
    kf::OwnedArray<uikf::SliderAttachment> sliderAttachments;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // a plug-in chosen reaches only a row still here
    ~SlotRow() override { *alive = false; }
    uikf::Children jucePart { *this };   // last: lets go of its JUCE controls first
};

class ContainerEditor : public DevicePanel, private kf::Timer, private kf::ui::View::Watcher
{
public:
    // `held` is the Container as the engine holds it (its DeviceInstance), `p` the Container itself.
    ContainerEditor (DeviceInstance& held, ContainerProcessor& p) : DevicePanel (held), proc (p), owner (held)
    {
        match.setClickingTogglesState (true);
        matchAttachment = std::make_unique<uikf::ButtonAttachment> (*proc.matchLoudness, match);
        addAndMakeVisible (match);
        proc.onSlotsChanged = [this, alive = std::weak_ptr<bool> (alive)] { if (! alive.expired()) rebuild(); };
        setResizable (true, false);
        setSize (1000, 300);
        rebuild();
        startTimerHz (4);
    }

    ~ContainerEditor() override
    {
        proc.onSlotsChanged = nullptr;
        letGoOfInner();
    }

    // The plug-in shown closed: told while it's still in its window (0186), then let go of.
    void letGoOfInner()
    {
        if (inner == nullptr) return;
        inner->removeWatcher (this);
        auto* going = std::exchange (inner, nullptr);
        editors::close (going);
    }

    // As big as the list beside the plug-in shown, at that plug-in's size (0118): asked
    // again whenever another is shown, one is added, or the plug-in resizes itself, so the
    // rack fits the whole of it, never a plug-in cut off or squeezed into the old size.
    void fitToInner()
    {
        if (fitting) return;
        const kf::ScopedValueSetter<bool> busy (fitting, true);
        const int listW = theme::px (620) + 16;
        const int listH = 16 + theme::px (24) + 4 + theme::px (16) + rows.size() * theme::px (30);
        int w = listW, h = kf::largest (300, listH);
        if (inner) { w += 8 + inner->getWidth(); h = kf::largest (h, inner->getHeight() + 16); }
        else w = kf::largest (w, 1000);
        if (w != getWidth() || h != getHeight()) setSize (w, h);
        else resized();
    }
    bool fitting = false;

    void viewMovedOrResized (kf::ui::View& v, bool, bool wasResized) override
    {
        if (wasResized && &v == inner && ! placing) fitToInner();
    }
    bool placing = false;

    void rebuild()
    {
        rows.clear();
        const int used = proc.firstEmpty();
        for (int i = 0; i < kf::smallest (ContainerProcessor::slotCount, used + 1); ++i)
            addAndMakeVisible (*rows.add (new SlotRow (owner, proc, i, [this] (int k) { show (k); })));
        if (shown >= used || ! proc.slot (shown).plugin) shown = -1;
        if (shown < 0) for (int i = 0; i < used; ++i) if (proc.slot (i).plugin) { shown = i; break; }
        show (shown);
    }

    void show (int i)
    {
        letGoOfInner();
        shown = i;
        if (i >= 0)
            if (auto* plug = proc.slot (i).plugin.get())
            {
                inner = editors::openOwn (*plug);
                if (inner) { addAndMakeVisible (*inner); inner->addWatcher (this); }
            }
        for (auto* r : rows) r->name.setToggleState (r->i == shown && inner != nullptr, false);
        fitToInner();
        repaint();
    }

    void timerCallback() override
    {
        const float g = proc.appliedGainDb.load();
        const kf::String now = proc.matchLoudness->get() ? "Matching: " + kf::String (g >= 0 ? "+" : "") + kf::String (g, 1) + " dB" : kf::String();
        if (now != reading) { reading = now; repaint(); }
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.fillAll (theme::sunken);
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (reading.isNotEmpty() ? reading : kf::String ("Plug-ins one after another; each on its band, the mid or the sides."),
                    readingArea, kf::draw::centredLeft, true);
        // Each column's name, centred over the first row's control.
        if (! rows.isEmpty() && rows[0]->proc.slot (0).used())
        {
            g.setFont (theme::font (theme::smallPoints, true));
            const auto* row = rows[0];
            const int rowX = uikf::boundsOf (*row).getX();
            auto put = [&] (const char* text, kf::draw::IntRect under, int j = kf::draw::centredBottom)
            {
                const auto b = under.translated (rowX, 0);   // the row's own rectangle, into the panel's
                g.drawText (text, kf::draw::IntRect (b.getCentreX() - 30, headArea.getY(), 60, headArea.getHeight()), j, false);
            };
            put ("Low", row->low.getBounds());
            put ("High", row->high.getBounds());
            g.drawText ("Band", row->bandArea.translated (rowX, 0).withY (headArea.getY()).withHeight (headArea.getHeight()), kf::draw::bottomLeft, false);
            put ("Volume", row->gain.getBounds());
            put ("Pan", row->pan.getBounds());
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto list = r.removeFromLeft (kf::smallest (r.getWidth(), theme::px (620)));
        auto top = list.removeFromTop (theme::px (24));
        match.setBounds (top.removeFromLeft (match.idealWidth (theme::smallControl)));
        top.removeFromLeft (8);
        readingArea = top;
        list.removeFromTop (4);
        headArea = list.removeFromTop (theme::px (16));
        for (auto* row : rows) row->setBounds (list.removeFromTop (theme::px (30)).toFloat());
        if (inner)
        {
            const kf::ScopedValueSetter<bool> busy (placing, true);
            r.removeFromLeft (8);
            if (inner->isResizable()) inner->setBounds (r.withSize (inner->getWidth(), inner->getHeight()).constrainedWithin (r).withPosition (r.getTopLeft()));
            else inner->setTopLeftPosition (r.getX(), r.getY());
        }
    }

    ContainerProcessor& proc;
    DeviceInstance& owner;
    theme::HouseButton match { "Match Loudness", "Keep what comes out as loud as what goes in: short-term loudness (LUFS-S), K-weighted.", true };
    std::unique_ptr<uikf::ButtonAttachment> matchAttachment;
    kf::OwnedArray<SlotRow> rows;   // Kalibre's own views (0197)
    DevicePanel* inner = nullptr;   // a child: the plug-in shown
    int shown = -1;
    kf::String reading;
    kf::draw::IntRect readingArea, headArea;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
} // namespace

DevicePanel* makeContainerEditor (DeviceInstance& held, ContainerProcessor& p) { return new ContainerEditor (held, p); }

} // namespace kal
