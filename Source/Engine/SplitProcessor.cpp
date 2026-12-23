#include "Locks.h"
#include "OwnedArray.h"
#include "Pen.h"
#include "Window.h"
#include "Gain.h"
#include "AudioBuffer.h"
#include "Maths.h"
#include "SplitProcessor.h"
#include "PluginWindow.h"
#include "Messages.h"
#include "Base64.h"
#include "OwnTypes.h"
#include "XmlElement.h"

#include "Editors.h"
#include "PluginManager.h"
#include "Theme.h"
#include "Uikf.h"

namespace kal
{

std::function<void (std::function<void (const PluginRef&)>)> SplitProcessor::choosePlugin;

// A part's plug-in in a window of its own: "Multiband  Low: Pro-C 2" (a PluginWindow, 0197 layer 7).

SplitProcessor::SplitProcessor (PluginManager& pm, const kf::String& name, const kf::String& id)
    : plugins (pm), deviceName (name), identifier (id)
{
}

SplitProcessor::~SplitProcessor()
{
    *alive = false;
    for (auto& w : windows) w.reset();   // the plug-ins' windows go before them
    for (auto& p : partsArray)
        for (auto& s : p.slots)
            if (s.plugin) editors::close (s.plugin->getActiveEditor());
}

void SplitProcessor::addPartParameters (int index, const kf::String& id, const kf::String& name)
{
    auto& p = partsArray[(size_t) index];
    kf::audio::ParameterAttributes db;
    db.label = "dB";
    auto on = std::make_unique<kf::audio::ParameterBool> (own (id + "on"), 1, own (name + " On"), true);
    auto solo = std::make_unique<kf::audio::ParameterBool> (own (id + "solo"), 1, own (name + " Solo"), false);
    auto gain = std::make_unique<kf::audio::ParameterFloat> (own (id + "gain"), 1, own (name + " Volume"), kf::audio::Range<float> (-60.0f, 12.0f, 0.1f, 2.5f), 0.0f, db);
    p.on = on.get();
    p.solo = solo.get();
    p.gainDb = gain.get();
    addParameter (std::move (on));
    addParameter (std::move (solo));
    addParameter (std::move (gain));
}

kf::audio::Processor::Description SplitProcessor::describe() const
{
    Description d;
    d.manufacturer = "Kalibre";
    d.identifier = own (identifier);
    d.category = "Effect";
    return d;
}

void SplitProcessor::changed() { if (onChanged) onChanged(); }

//==============================================================================
void SplitProcessor::prepareSlot (Slot& s)
{
    if (! s.plugin) return;
    s.plugin->setPlayConfigDetails (2, 2, rate, block);
    s.plugin->prepareToPlay (rate, block);
}

void SplitProcessor::updateLatency()
{
    int most = 0;
    for (auto& p : partsArray)
    {
        p.latency = 0;
        for (auto& s : p.slots) if (s.plugin) p.latency += s.plugin->getLatencySamples();
    }
    for (int i : partsInUse()) most = kf::largest (most, partsArray[(size_t) i].latency);
    const int total = splitLatency() + most;
    {
        const kf::ScopedLock sl (lock);
        for (auto& p : partsArray)
        {
            p.held.setSize (2, kf::largest (1, most + block + 1));
            p.held.clear();
            p.heldAt = 0;
        }
        dry.setSize (2, total + block + 1);
        dry.clear();
        dryAt = 0;
    }
    if (total != getLatencySamples()) setLatencySamples (total);
}

bool SplitProcessor::loadPlugin (int p, int i, const PluginRef& ref, kf::String& error)
{
    if (p < 0 || p >= maxParts || i < 0 || i >= perPart) return false;
    auto instance = plugins.create (ref, rate, block, error);
    if (! instance) return false;
    instance->setPlayConfigDetails (2, 2, rate, block);
    instance->prepareToPlay (rate, block);
    closeWindow (p, i);
    {
        const kf::ScopedLock sl (lock);
        auto& s = partsArray[(size_t) p].slots[(size_t) i];
        if (s.plugin) editors::close (s.plugin->getActiveEditor());
        s.ref = ref;
        s.plugin = std::move (instance);
    }
    updateLatency();
    changed();
    return true;
}

void SplitProcessor::clearSlot (int p, int i)
{
    if (p < 0 || p >= maxParts || i < 0 || i >= perPart) return;
    closeWindow (p, i);
    std::unique_ptr<DeviceInstance> gone;
    {
        const kf::ScopedLock sl (lock);
        auto& slots = partsArray[(size_t) p].slots;
        if (slots[(size_t) i].plugin) editors::close (slots[(size_t) i].plugin->getActiveEditor());
        gone = std::move (slots[(size_t) i].plugin);
        slots[(size_t) i] = Slot();
        // The ones after it move up, so the used ones stay together.
        for (int k = i; k + 1 < perPart; ++k) std::swap (slots[(size_t) k], slots[(size_t) k + 1]);
    }
    // Windows follow their plug-ins up a place.
    for (int k = i; k + 1 < perPart; ++k) std::swap (windows[(size_t) (p * perPart + k)], windows[(size_t) (p * perPart + k + 1)]);
    gone.reset();
    updateLatency();
    changed();
}

void SplitProcessor::showWindow (int p, int i)
{
    if (p < 0 || p >= maxParts || i < 0 || i >= perPart) return;
    auto* plug = partsArray[(size_t) p].slots[(size_t) i].plugin.get();
    if (plug == nullptr) return;
    auto& w = windows[(size_t) (p * perPart + i)];
    if (! w)
    {
        std::weak_ptr<bool> token = alive;
        auto* editor = editors::open (*plug);
        auto made = std::make_unique<PluginWindow> (deviceName + "  " + partName (p) + ": " + kf::String (partsArray[(size_t) p].slots[(size_t) i].ref.name),
                                                  editor, [this, token, p, i] { if (! token.expired()) closeWindow (p, i); });
        if (auto* top = kf::ui::Window::activeWindow())   // Kalibre's own (JUCE's saw none of them)
        {
            const auto middle = top->screenArea().toNearestInt().getCentre();
            // From its plug-in's own size: the window can take it a moment later (Build 905:
            // on CI's Mac it was 784 by 510 here, the plug-in's 900 by 260 soon after).
            const int width = editor != nullptr ? editor->getWidth() : made->getWidth(), height = editor != nullptr ? editor->getHeight() : made->getHeight();
            made->setTopLeftPosition ({ middle.x + 40 * (p * perPart + i) - width / 2, middle.y + 30 * p - height / 2 });
        }
        else made->centreWithSize (made->getWidth(), made->getHeight());
        w = std::move (made);
    }
    w->setVisible (true);
    w->toFront (true);
    changed();
}

void SplitProcessor::closeWindow (int p, int i)
{
    if (p < 0 || p >= maxParts || i < 0 || i >= perPart) return;
    auto& w = windows[(size_t) (p * perPart + i)];
    if (! w) return;
    // Its plug-in's window goes now; the window itself a little later (0115).
    if (auto* pw = w.get()) { pw->onClosed = nullptr; pw->empty(); pw->setVisible (false); }
    editors::retireOwn (std::move (w));
    changed();
}

void SplitProcessor::closeWindows()
{
    for (int p = 0; p < maxParts; ++p) for (int i = 0; i < perPart; ++i) closeWindow (p, i);
}

//==============================================================================
void SplitProcessor::prepareToPlay (double sr, int bs)
{
    rate = sr;
    block = bs;
    {
        const kf::ScopedLock sl (lock);
        prepareSplit (sr, bs);
        for (auto& p : partsArray)
        {
            p.buffer.setSize (2, bs);
            for (auto& s : p.slots) prepareSlot (s);
        }
    }
    updateLatency();
}

void SplitProcessor::releaseResources()
{
    for (auto& p : partsArray) for (auto& s : p.slots) if (s.plugin) s.plugin->releaseResources();
}

void SplitProcessor::reset()
{
    const kf::ScopedLock sl (lock);
    resetSplit();
    dry.clear();
    dryAt = 0;
    for (auto& p : partsArray)
    {
        p.held.clear();
        p.heldAt = 0;
        for (auto& s : p.slots) if (s.plugin) s.plugin->reset();
    }
}

double SplitProcessor::getTailLengthSeconds() const
{
    double tail = 0;
    for (auto& p : partsArray) for (auto& s : p.slots) if (s.plugin) tail = kf::largest (tail, s.plugin->getTailLengthSeconds());
    return tail;
}

void SplitProcessor::processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    auto& buffer = audio;
    midi.clear();
    const int n = buffer.getNumSamples();
    listen (buffer, n);
    const kf::ScopedTryLock tl (lock);
    if (! tl.isLocked() || buffer.getNumChannels() < 2 || n > partsArray[0].buffer.getNumSamples()) return;   // passes through
    const auto inUse = partsInUse();
    bool anySolo = false, anything = false;
    for (int i : inUse)
    {
        const auto& p = partsArray[(size_t) i];
        anySolo = anySolo || p.solo->get();
        anything = anything || p.hasPlugins() || ! p.on->get() || std::abs (p.gainDb->get()) > 0.0001f;
    }
    const int latency = getLatencySamples();
    const bool needed = anything || anySolo;
    // Nothing to do and no delay of the split's own: not split, untouched.
    if (! needed && latency == 0) return;

    // The input held back by the device's delay: what comes out when nothing's done.
    const int drySize = dry.getNumSamples();
    if (drySize <= latency) return;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = dry.getWritePointer (ch);
        auto* in = buffer.getReadPointer (ch);
        int at = dryAt;
        for (int i = 0; i < n; ++i) { d[at] = in[i]; at = (at + 1) % drySize; }
    }

    split (buffer, n);

    if (! needed)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* d = dry.getReadPointer (ch);
            auto* out = buffer.getWritePointer (ch);
            int at = dryAt;
            for (int i = 0; i < n; ++i) { out[i] = d[(at - latency + drySize) % drySize]; at = (at + 1) % drySize; }
        }
        dryAt = (dryAt + n) % drySize;
        return;
    }
    dryAt = (dryAt + n) % drySize;

    // Each part through its plug-ins (On), held back to the slowest part, at its volume; summed at 64 bits (0081).
    const int most = kf::largest (0, latency - splitLatency());
    for (int ch = 0; ch < 2; ++ch) kf::audio::vec::clear (buffer.getWritePointer (ch), n);
    for (int index : inUse)
    {
        auto& p = partsArray[(size_t) index];
        const bool on = p.on->get();
        if (on)
            for (auto& s : p.slots)
                if (s.plugin)
                {
                    kf::audio::Buffer<float> view (p.buffer.getArrayOfWritePointers(), 2, n);
                    kf::midi::Buffer none;   // audio effects: none goes in (as JUCE's empty one)
                    s.plugin->processBlock (view, none);
                }
        const float g = (anySolo && ! p.solo->get()) ? 0.0f : kf::audio::decibelsToGain (p.gainDb->get(), -60.0f);
        const int size = p.held.getNumSamples();
        const int hold = kf::limit (0, size - 1, most - (on ? p.latency : 0));
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* in = p.buffer.getReadPointer (ch);
            auto* ring = p.held.getWritePointer (ch);
            auto* out = buffer.getWritePointer (ch);
            int at = p.heldAt;
            for (int i = 0; i < n; ++i)
            {
                ring[at] = in[i];
                const int from = (at - hold + size) % size;
                out[i] = (float) ((double) out[i] + (double) g * (double) ring[from]);
                at = (at + 1) % size;
            }
        }
        p.heldAt = (p.heldAt + n) % size;
    }
}

//==============================================================================
std::vector<std::uint8_t> SplitProcessor::getState() const
{
    kf::XmlElement xml (own (deviceName.removeCharacters (" ")));
    for (auto* p : getParameters())
        xml.setAttribute (p->getParameterID(), (double) p->getValue());
    for (int b = 0; b < maxParts; ++b)
        for (int i = 0; i < perPart; ++i)
        {
            const auto& s = partsArray[(size_t) b].slots[(size_t) i];
            if (! s.used()) continue;
            auto* e = xml.createNewChildElement ("Slot");
            e->setAttribute ("band", b);   // the part (the Multiband's name for it, kept)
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

void SplitProcessor::setState (const std::uint8_t* data, std::size_t size)
{
    auto xml = kf::xml::fromBinary (data, size);
    if (! xml || ! xml->hasTagName (own (deviceName.removeCharacters (" ")))) return;
    for (auto* p : getParameters())
        if (xml->hasAttribute (p->getParameterID()))
            p->setValueNotifyingHost ((float) xml->getDoubleAttribute (p->getParameterID()));
    for (auto* e : xml->getChildWithTagNameIterator ("Slot"))
    {
        const int b = kf::limit (0, maxParts - 1, e->getIntAttribute ("band"));
        const int i = kf::limit (0, perPart - 1, e->getIntAttribute ("index"));
        PluginRef r;
        r.description = e->getStringAttribute ("ref").toStdString();
        r.format = e->getStringAttribute ("format").toStdString();
        r.identifier = e->getStringAttribute ("identifier").toStdString();
        r.name = e->getStringAttribute ("name").toStdString();
        r.uid = e->getIntAttribute ("uid");
        kf::String error;
        // The same plug-in is kept, and left alone if it's set the same (a knob's undo).
        const auto& has = partsArray[(size_t) b].slots[(size_t) i];
        const bool same = has.plugin != nullptr && has.ref.format == r.format && has.ref.identifier == r.identifier && has.ref.uid == r.uid;
        if (same && editors::setAlready (*has.plugin, e->getStringAttribute ("state"))) continue;
        if (same || loadPlugin (b, i, r, error))
        {
            std::string state;
            kf::base64::blockFromText (e->getStringAttribute ("state"), state);
            if (! state.empty()) partsArray[(size_t) b].slots[(size_t) i].plugin->setStateInformation (state.data(), (int) state.size());
        }
        else
        {
            // A plug-in that's missing keeps its place: the part passes it by.
            const kf::ScopedLock sl (lock);
            partsArray[(size_t) b].slots[(size_t) i].ref = r;
        }
    }
    stateLoaded();
    updateLatency();
    changed();
}

//==============================================================================
namespace
{
// One part's column: its name and range, On, Solo, its volume, and its plug-ins.
// Kalibre's own view (kf::ui, 0197, layer 2), its buttons and knob JUCE's inside it.
class PartColumn : public kf::ui::View
{
public:
    PartColumn (DeviceInstance& held, SplitProcessor& p, int index) : proc (p), b (index)
    {
        const auto& part = proc.part (b);
        for (auto* x : { &on, &solo }) { x->setClickingTogglesState (true); jucePart.add (*x); }
        attachments.add (new uikf::ButtonAttachment (*part.on, on));
        attachments.add (new uikf::ButtonAttachment (*part.solo, solo));
        gain.setSliderStyle (theme::Slider::RotaryHorizontalVerticalDrag);
        gain.setTextBoxStyle (theme::Slider::NoTextBox, false, 0, 0);
        gain.setTitle (proc.partName (b) + " Volume");
        gain.setDoubleClickReturnValue (true, 0.0);
        gainAttachment = std::make_unique<uikf::SliderAttachment> (*part.gainDb, gain);
        gain.onValueChange = [this] { gain.setTooltip ("Volume: " + kf::String (proc.part (b).gainDb->get(), 1) + " dB. Double-click for 0 dB."); };
        gain.onValueChange();
        jucePart.add (gain);
        const int used = part.used();
        for (int i = 0; i < kf::smallest (SplitProcessor::perPart, used + 1); ++i)
        {
            const bool filled = part.slots[(size_t) i].used();
            auto* button = slots.add (new theme::HouseButton (filled ? kf::String (part.slots[(size_t) i].ref.name) : ui::u8 ("Add Plug-in\xe2\x80\xa6"),
                                                              filled ? "Click to open its window; right-click to replace or remove it."
                                                                     : "Put an audio effect on " + proc.partName (b) + "."));
            button->setToggleState (filled && proc.windowOpen (b, i), false);
            button->onClick = [this, i, filled]
            {
                if (! filled) { choose (i); return; }
                if (kf::ui::modifiersNow().isPopupMenu()) { slotMenu (i); return; }
                proc.showWindow (b, i);
            };
            jucePart.add (*button);
        }
    }

    void choose (int i)
    {
        if (! SplitProcessor::choosePlugin) return;
        auto& p = proc;
        const int part = b;
        SplitProcessor::choosePlugin ([&p, part, i] (const PluginRef& r)
        {
            kf::String error;
            if (p.loadPlugin (part, i, r, error)) p.showWindow (part, i);   // added: its window opens
        });
    }

    void slotMenu (int i)
    {
        kf::ui::Menu m;
        m.addItem ("Show Its Window", proc.part (b).slots[(size_t) i].plugin != nullptr, false, [this, i] { proc.showWindow (b, i); });
        m.addItem (ui::u8 ("Replace\xe2\x80\xa6"), [this, i] { choose (i); });
        m.addSeparator();
        m.addItem ("Remove", [this, i] { proc.clearSlot (b, i); });
        uikf::show (m, slots[i]);
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.setColour (theme::lane);
        g.fillRoundedRectangle (uikf::area (*this).toFloat(), theme::cornerRadius);
        g.setColour (theme::text);
        g.setFont (theme::font (theme::bodyPoints, true));
        auto r = uikf::area (*this).reduced (8, 6);
        g.drawText (proc.partName (b), r.removeFromTop (18), kf::draw::centredLeft, false);
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (proc.partDetail (b), r.removeFromTop (14), kf::draw::centredLeft, true);
    }

    void resized() override
    {
        auto r = uikf::area (*this).reduced (8, 6);
        r.removeFromTop (36);
        auto row = r.removeFromTop (theme::px (24));
        on.setBounds (row.removeFromLeft (theme::px (36)));
        row.removeFromLeft (4);
        solo.setBounds (row.removeFromLeft (theme::px (24)));
        row.removeFromLeft (6);
        gain.setBounds (row.removeFromLeft (row.getHeight()));
        r.removeFromTop (6);
        for (auto* s : slots) { s->setBounds (r.removeFromTop (theme::px (24))); r.removeFromTop (4); }
    }

    SplitProcessor& proc;
    int b;
    theme::HouseButton on { "On", "Its plug-ins on, or passed by.", true };
    theme::HouseButton solo { "S", "Solo: with any part soloed, only those are heard.", true };
    theme::Slider gain;
    std::unique_ptr<uikf::SliderAttachment> gainAttachment;
    kf::OwnedArray<uikf::ButtonAttachment> attachments;
    kf::OwnedArray<theme::HouseButton> slots;
    uikf::Children jucePart { *this };   // last: lets go of its JUCE controls first
};
} // namespace

std::unique_ptr<kf::ui::View> makePartColumn (DeviceInstance& held, SplitProcessor& p, int part) { return std::make_unique<PartColumn> (held, p, part); }

} // namespace kal
