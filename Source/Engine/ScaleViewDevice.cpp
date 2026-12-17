// ScaleView as a built-in device (decision 0093): Kalibre's own copy (0199,
// layer 4), its processor as the original's PluginProcessor.cpp does it, held
// for JUCE's graph by OwnProcessor, its window a view of Kalibre's own
// (ScaleViewPanel). It passes sound and MIDI through and shows the scale,
// naming the chord being played.
#include "ScaleViewDevice.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "OwnProcessor.h"
#include "ScaleViewPanel.h"
#include "UiJuce.h"
#include "XmlElement.h"

#include <cctype>

namespace kal
{
std::unique_ptr<DeviceInstance> makeScaleView()
{
    return std::make_unique<DeviceInstance> (std::make_unique<ScaleViewDevice>());
}

void startScaleViewOn (DeviceInstance& p, int root, int scale)
{
    if (auto* view = dynamic_cast<ScaleViewDevice*> (&p.get()))
        if (view->getRootIndex() < 0) view->setScale (root, scale);
}

PluginRef scaleViewRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "scaleview";
    r.name = "ScaleView";
    r.manufacturer = "Kalibre";
    return r;
}

namespace
{
// Its window, until the graph is Kalibre's own: JUCE's editor round ScaleView's
// view, as the original's was: its size kept, twice as wide as tall, 200 by 100
// to 1600 by 800, a corner to resize it by.
class ScaleViewEditor : public DevicePanel
{
public:
    ScaleViewEditor (DeviceInstance& held, ScaleViewDevice& d) : DevicePanel (held), panel (d)
    {
        addAndMakeVisible (panel);
        setResizable (true, true);
        if (auto* c = getConstrainer())
        {
            c->setFixedAspectRatio (2.0);
            c->setSizeLimits (200, 100, 1600, 800);
        }
        const auto [w, h] = d.getEditorSize();
        setSize (w, h);
    }
    void resized() override { panel.setBounds (getLocalBounds()); }

private:
    uikf::Carried<ScaleViewPanel> panel;
};
} // namespace
} // namespace kal

namespace kal
{
namespace
{
// Settings are kept by name, not by number, so a table reordered can't point a
// saved choice at another entry. An unknown name is -1.
template <typename Table>
int indexNamed (const kf::String& name, const Table& table)
{
    for (size_t i = 0; i < table.size(); ++i)
        if (name == kf::String (table[i].name)) return (int) i;
    return -1;
}

// A yes or no as the original's ValueTree reads it back (JUCE's var from text): any
// number but 0, or "true" or "yes" in any case and spacing; missing, as given.
bool yesOrNo (const kf::XmlElement& e, const char* name, bool otherwise)
{
    if (! e.hasAttribute (name)) return otherwise;
    const auto& text = e.getStringAttribute (name);
    if (text.getIntValue() != 0) return true;
    std::string t = text.toStdString();
    const auto first = t.find_first_not_of (" \t\r\n"), last = t.find_last_not_of (" \t\r\n");
    t = first == std::string::npos ? std::string() : t.substr (first, last - first + 1);
    for (auto& c : t) c = (char) std::tolower ((unsigned char) c);
    return t == "true" || t == "yes";
}
} // namespace

ScaleViewDevice::ScaleViewDevice() : random (std::random_device{}())
{
    // Its window, by kind (OwnProcessor asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<ScaleViewDevice> ([] (DeviceInstance& held, ScaleViewDevice& d) -> DevicePanel* { return new ScaleViewEditor (held, d); }), true);
    (void) panel;
}

kf::audio::Processor::Description ScaleViewDevice::describe() const
{
    Description d;
    d.manufacturer = "Kalibre";
    d.identifier = "scaleview";
    d.descriptiveName = "ScaleView";
    return d;
}

void ScaleViewDevice::processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer& midi)
{
    // The sound and the MIDI are left as they came: it reads, it doesn't take.
    trackHeldNotes (midi);
}

void ScaleViewDevice::setNoteHeld (int note, bool held) noexcept
{
    if (note < 0 || note > 127) return;
    auto& half = note < 64 ? heldLow : heldHigh;
    const auto bit = std::uint64_t (1) << (note % 64);
    if (held) half.fetch_or (bit, std::memory_order_relaxed);
    else half.fetch_and (~bit, std::memory_order_relaxed);
}

void ScaleViewDevice::clearHeldNotes() noexcept
{
    heldLow.store (0, std::memory_order_relaxed);
    heldHigh.store (0, std::memory_order_relaxed);
}

void ScaleViewDevice::trackHeldNotes (const kf::midi::Buffer& midi) noexcept
{
    for (const auto m : midi)
    {
        if (m.numBytes < 1) continue;
        const int status = m.data[0] & 0xf0;
        const int d1 = m.numBytes > 1 ? m.data[1] : 0, d2 = m.numBytes > 2 ? m.data[2] : 0;
        // As JUCE's MidiMessage reads them: a note on at velocity 0 is a note off.
        if (status == 0x90 && d2 > 0) setNoteHeld (d1, true);
        else if (status == 0x80 || status == 0x90) setNoteHeld (d1, false);
        else if (status == 0xb0 && (d1 == 123 || d1 == 120)) clearHeldNotes();   // all notes off, all sound off
    }
}

std::vector<int> ScaleViewDevice::getHeldNotes() const
{
    const auto [low, high] = getHeldMask();
    std::vector<int> notes;
    for (int n = 0; n < 64; ++n) if (low & (std::uint64_t (1) << n)) notes.push_back (n);
    for (int n = 0; n < 64; ++n) if (high & (std::uint64_t (1) << n)) notes.push_back (n + 64);
    return notes;
}

scaleview::Key ScaleViewDevice::getKey() const
{
    // Everything that shows a name comes through here, so the option is applied once.
    const auto key = scaleview::buildKey (rootIndex, scaleIndex);
    return simpleNames ? scaleview::simplified (key) : key;
}

void ScaleViewDevice::setScale (int root, int scale)
{
    rootIndex = root;
    scaleIndex = scale;
    changed();
}

void ScaleViewDevice::setRandomScale()
{
    int root = 0, scale = 0;
    do
    {
        root = (int) (random() % scaleview::roots.size());
        scale = (int) (random() % scaleview::scales.size());
    }
    while (root == rootIndex && scale == scaleIndex);
    setScale (root, scale);
}

void ScaleViewDevice::setHighlightIndex (int index)
{
    highlightIndex = std::clamp (index, 0, (int) scaleview::highlights.size() - 1);
    changed();
}

void ScaleViewDevice::setShowNoteNames (bool show) { showNoteNames = show; changed(); }
void ScaleViewDevice::setSimpleNames (bool simple) { simpleNames = simple; changed(); }

std::vector<std::uint8_t> ScaleViewDevice::getState() const
{
    // The original's ValueTree as XML: the same attributes, in the same order, a
    // yes or no written 1 or 0.
    kf::XmlElement state ("ScaleViewState");
    state.setAttribute ("root", rootIndex >= 0 ? kf::String (scaleview::roots[(size_t) rootIndex].name) : kf::String());
    state.setAttribute ("scale", scaleIndex >= 0 ? kf::String (scaleview::scales[(size_t) scaleIndex].name) : kf::String());
    state.setAttribute ("highlight", kf::String (scaleview::highlights[(size_t) highlightIndex].name));
    state.setAttribute ("simpleNames", simpleNames ? 1 : 0);
    state.setAttribute ("showNoteNames", showNoteNames ? 1 : 0);
    state.setAttribute ("editorWidth", editorWidth);
    state.setAttribute ("editorHeight", editorHeight);
    const auto bytes = kf::xml::toBinary (state);
    return { bytes.begin(), bytes.end() };
}

void ScaleViewDevice::setState (const std::uint8_t* data, std::size_t size)
{
    auto state = kf::xml::fromBinary (data, size);
    if (state == nullptr || state->getTagName() != kf::String ("ScaleViewState")) return;
    rootIndex = indexNamed (state->getStringAttribute ("root"), scaleview::roots);
    scaleIndex = indexNamed (state->getStringAttribute ("scale"), scaleview::scales);
    highlightIndex = std::max (0, indexNamed (state->getStringAttribute ("highlight"), scaleview::highlights));
    simpleNames = yesOrNo (*state, "simpleNames", false);
    showNoteNames = yesOrNo (*state, "showNoteNames", true);
    editorWidth = state->getIntAttribute ("editorWidth", 400);
    editorHeight = state->getIntAttribute ("editorHeight", 200);
    // A root without a scale, or the other way round, would light nothing.
    if (rootIndex < 0 || scaleIndex < 0) rootIndex = scaleIndex = -1;
    changed();
}
} // namespace kal
