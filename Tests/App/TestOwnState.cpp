// Every built-in device's saved state, as JUCE wrote it (decision 0194, layer 6 of stage 3):
// written before the devices moved onto kf::XmlElement, kf::ValueTree and kf::base64, and kept
// to prove the move changed no byte. For each device, with its settings moved by chance and a
// plug-in inside where it takes one: its state is exactly what JUCE's own XmlElement, ValueTree
// and MemoryBlock write for what's in it, each value of the kind and in the form JUCE gave it;
// and a fresh device given that state saves the same bytes again.
// Read and written again by Kalibre's own XML, tree, base 64 and JSON, each proved to write
// JUCE's bytes (TestOwnXml's kept answers), and while JUCE is here by JUCE's too (0199 layer 7,
// piece 8, step d: the tests drive the device itself).
#include "Messages.h"
#include "Check.h"
#include "MadeDevice.h"
#include "References.h"
#include "ContainerProcessor.h"
#include "BuiltinInstruments.h"
#include "Controller.h"
#include "Engine.h"
#include "DrumMachine.h"
#include "DrumPadsDevice.h"
#include "HardwareInsert.h"
#include "JsfxDevice.h"
#include "LuaTool/LuaTool.h"
#include "MorphProcessor.h"
#include "MultibandProcessor.h"
#include "PluginManager.h"
#include "SplitProcessor.h"
#include "StereoSplitProcessor.h"
#include "XmlElement.h"
#include "Tree.h"
#include "Base64.h"
#include "Json.h"
#include "Files.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_audio_processors/juce_audio_processors.h>
#endif

#include <cmath>
#include <random>
#include <string>

using namespace kal;
using kf::String;

namespace
{
using Bytes = std::vector<std::uint8_t>;
std::string bytesOf (const Bytes& m) { return std::string (m.begin(), m.end()); }

Bytes stateOf (DeviceInstance& p) { return p.getStateInformation(); }

void moveSettings (DeviceInstance& p, std::mt19937& rng)
{
    for (auto* param : p.getParameters())
        if (rng() % 2 == 0) param->setValueNotifyingHost ((float) (rng() % 1001) / 1000.0f);
}

// A parameter's value as JUCE's setAttribute (double) writes it (Kalibre's own writes JUCE's).
String juceNumber (float v)
{
    kf::XmlElement e ("x");
    e.setAttribute ("v", (double) v);
    return e.getStringAttribute ("v");
}

// Its XML, read and written again: the same bytes, so JUCE's form; each parameter
// there as JUCE writes its value; the plug-ins inside in JUCE's MemoryBlock text.
void checkXmlState (DeviceInstance& p, const Bytes& state, const char* name)
{
    auto xml = kf::xml::fromBinary (state.data(), state.size());
    CHECK (xml != nullptr);
    if (xml == nullptr) { std::printf ("    %s: not JUCE's XML\n", name); return; }
    CHECK (kf::xml::toBinary (*xml) == bytesOf (state));
   #if KALIBRE_TESTS_ASK_JUCE
    {
        auto theirs = juce::AudioProcessor::getXmlFromBinary (state.data(), (int) state.size());
        CHECK (theirs != nullptr);
        juce::MemoryBlock again;
        if (theirs != nullptr) juce::AudioProcessor::copyXmlToBinary (*theirs, again);
        CHECK (std::string (static_cast<const char*> (again.getData()), again.getSize()) == bytesOf (state));
    }
   #endif
    for (auto* param : p.getParameters())
        if (const auto& id = param->getParameterID(); id.isNotEmpty() && xml->hasAttribute (id))
        {
            const bool same = xml->getStringAttribute (id) == juceNumber (param->getValue());
            CHECK (same);
            if (! same) std::printf ("    %s: %s is %s, JUCE writes %s\n", name, id.toRawUTF8(),
                                     xml->getStringAttribute (id).toRawUTF8(), juceNumber (param->getValue()).toRawUTF8());
        }
    for (auto* e : xml->getChildIterator())
        if (e->hasAttribute ("state"))
        {
            std::string inner;
            CHECK (kf::base64::blockFromText (e->getStringAttribute ("state"), inner));
            CHECK_EQ (kf::base64::blockToText (inner), e->getStringAttribute ("state"));
        }
}

bool closeText (const String& a, const String& b)
{
    if (a == b) return true;
    const auto da = a.getDoubleValue(), db = b.getDoubleValue();
    return a.containsOnly ("0123456789.-e") && b.containsOnly ("0123456789.-e") && std::abs (da - db) <= 1.0e-6;
}

bool closeXml (const kf::XmlElement& a, const kf::XmlElement& b);

// A plug-in's state inside, in JUCE's block text: opened and compared the same way.
bool closeInner (const String& a, const String& b)
{
    std::string ma, mb;
    if (! kf::base64::blockFromText (a, ma) || ! kf::base64::blockFromText (b, mb)) return false;
    auto xa = kf::xml::fromBinary (ma.data(), ma.size());
    auto xb = kf::xml::fromBinary (mb.data(), mb.size());
    return xa != nullptr && xb != nullptr && closeXml (*xa, *xb);
}

bool closeXml (const kf::XmlElement& a, const kf::XmlElement& b)
{
    if (a.getTagName() != b.getTagName() || a.getNumAttributes() != b.getNumAttributes() || a.getNumChildElements() != b.getNumChildElements()) return false;
    for (int i = 0; i < a.getNumAttributes(); ++i)
        if (a.getAttributeName (i) != b.getAttributeName (i)
            || ! (closeText (a.getAttributeValue (i), b.getAttributeValue (i))
                  || (a.getAttributeName (i) == "state" && closeInner (a.getAttributeValue (i), b.getAttributeValue (i)))))
            return false;
    for (int i = 0; i < a.getNumChildElements(); ++i)
        if (! closeXml (*a.getChildElement (i), *b.getChildElement (i))) return false;
    return true;
}

bool closeTree (const kf::ValueTree& a, const kf::ValueTree& b)
{
    if (! (a.getType() == b.getType()) || a.getNumProperties() != b.getNumProperties() || a.getNumChildren() != b.getNumChildren()) return false;
    for (int i = 0; i < a.getNumProperties(); ++i)
    {
        // A JSFX's own data is its script's to change when it's loaded (Instrument Creator and
        // Audio Gen note that they were); it's there in both.
        if (a.hasType ("jsfx") && a.getPropertyName (i) == "data") { if (! b.hasProperty ("data")) return false; continue; }
        const auto& va = a.getProperty (a.getPropertyName (i));
        const auto& vb = b.getProperty (a.getPropertyName (i));
        if (va.isDouble() && vb.isDouble() ? std::abs ((double) va - (double) vb) > 1.0e-6 : ! va.equalsWithSameType (vb)) return false;
    }
    for (int i = 0; i < a.getNumChildren(); ++i)
        if (! closeTree (a.getChild (i), b.getChild (i))) return false;
    return true;
}

// A fresh one given the state saves it again: the same, but for a parameter's last bit
// (JUCE's parameters turn a value into their range and back, so "0.46841082" can come back
// "0.46841079"; so they did before kf).
template <typename Make>
void checkRoundTrip (Make make, const Bytes& state, const char* name)
{
    auto fresh = make();
    CHECK (fresh != nullptr);
    if (fresh == nullptr) return;
    fresh->setStateInformation (state.data(), (int) state.size());
    const auto again = stateOf (*fresh);
    if (bytesOf (again) == bytesOf (state)) return;
    bool close = false;
    auto a = kf::xml::fromBinary (state.data(), state.size());
    auto b = kf::xml::fromBinary (again.data(), again.size());
    if (a != nullptr && b != nullptr) close = closeXml (*a, *b);
    else
    {
        const auto ta = kf::ValueTree::readFromData (state.data(), state.size()), tb = kf::ValueTree::readFromData (again.data(), again.size());
        close = ta.isValid() && tb.isValid() && closeTree (ta, tb);
    }
    CHECK (close);
    if (! close) std::printf ("    %s: saved again, it differs\n", name);
}
} // namespace

TEST ("state (0194, layer 6): the built-in instruments, Hardware Insert, Container, Multiband, Stereo Split and XY Morph save JUCE's XML, byte for byte, and load it back")
{
    PluginManager plugins;
    std::mt19937 rng (606);
    int checked = 0;
    for (int round = 0; round < 3; ++round)
    {
        for (const auto& ref : { synthRef(), samplerRef(), tromboleseRef() })
        {
            testing::Made inst = makeInstrument (ref);
            moveSettings (*inst, rng);
            const auto state = stateOf (*inst);
            checkXmlState (*inst, state, ref.name.c_str());
            checkRoundTrip ([&] { return testing::Made (makeInstrument (ref)); }, state, ref.name.c_str());
            ++checked;
        }
        auto make = [&] (const PluginRef& r) { return testing::Made (makeBuiltIn (r, plugins)); };
        for (const auto& ref : { hardwareInsertRef(), containerRef(), multibandRef(), stereoSplitRef(), morphRef() })
        {
            auto dev = make (ref);
            CHECK (dev != nullptr);
            if (dev == nullptr) continue;
            moveSettings (*dev, rng);
            // A plug-in inside, with its own settings moved, where the device takes one.
            kf::String error;
            auto inside = synthRef();
            bool loaded = false;
            if (auto* c = kfOf<ContainerProcessor> (dev.get())) loaded = c->loadPlugin (1, inside, error);
            if (auto* s = kfOf<SplitProcessor> (dev.get())) loaded = s->loadPlugin (1, 0, inside, error);
            if (auto* m = kfOf<MorphProcessor> (dev.get())) loaded = m->loadPlugin (2, inside, error);
            if (round == 0 && ref.identifier != "hardware-insert" && ! loaded) std::printf ("    %s: the synth wasn't taken in (%s)\n", ref.name.c_str(), error.toRawUTF8());
            const auto state = stateOf (*dev);
            checkXmlState (*dev, state, ref.name.c_str());
            checkRoundTrip ([&] { return make (ref); }, state, ref.name.c_str());
            ++checked;
        }
    }
    std::printf ("    %d states checked\n", checked);
}

TEST ("state (0194, layer 6): the drum machine and drum pads keep the plug-ins inside in JUCE's MemoryBlock text, and load it back")
{
    PluginManager plugins;
    std::mt19937 rng (707);
    for (const auto& ref : { drumsRef(), drumPadsRef() })
    {
        testing::Made dev = makeBuiltIn (ref, plugins);
        CHECK (dev != nullptr);
        if (dev == nullptr) continue;
        moveSettings (*dev, rng);
        if (auto* d = kfOf<DrumMachine> (dev.get())) { auto k = d->kit(); k.pads[0].plugin = synthRef(); d->setKit (k); }
        if (auto* d = kfOf<DrumPadsProcessor> (dev.get())) { auto k = d->kit(); k.pads[0].plugin = synthRef(); d->setKit (k); }
        const auto state = stateOf (*dev);
        const auto text = bytesOf (state);
        // Each "pluginState" is JUCE's text for a block: read and written again by JUCE, the same.
        int blocks = 0;
        for (auto at = text.find ("\"pluginState\""); at != std::string::npos; at = text.find ("\"pluginState\"", at + 1))
        {
            const auto start = text.find ('"', text.find (':', at) + 1) + 1;
            const auto value = text.substr (start, text.find ('"', start) - start);
            if (value.empty()) continue;
            std::string m;
            CHECK (kf::base64::blockFromText (String (value.c_str()), m));
            CHECK_EQ (kf::base64::blockToText (m).toStdString(), value);
            ++blocks;
        }
        std::printf ("    %s: %d plug-ins' states inside\n", ref.name.c_str(), blocks);
        CHECK (blocks >= 1);
        // Loaded into a fresh one, the pad's synth comes back with it.
        testing::Made fresh = makeBuiltIn (ref, plugins);
        fresh->setStateInformation (state.data(), (int) state.size());
        if (auto* d = kfOf<DrumMachine> (fresh.get())) CHECK (d->padPlugin (0) != nullptr);
        if (auto* d = kfOf<DrumPadsProcessor> (fresh.get())) CHECK (d->kit().pads[0].hasPlugin());
    }
}

TEST ("state (0194, layer 6): every JSFX device and every Lua and Gfx tool saves JUCE's ValueTree, byte for byte, each value its kind, and loads it back")
{
    std::mt19937 rng (808);
    int checked = 0;
    auto checkTree = [&] (const Bytes& state, const String& type, const char* name)
    {
        const auto tree = kf::ValueTree::readFromData (state.data(), state.size());
        CHECK (tree.hasType (type));
        if (! tree.hasType (type)) { std::printf ("    %s: not a \"%s\" tree\n", name, type.toRawUTF8()); return tree; }
        bool same = tree.toBytes() == bytesOf (state);
       #if KALIBRE_TESTS_ASK_JUCE
        {
            const auto theirs = juce::ValueTree::readFromData (state.data(), state.size());
            juce::MemoryOutputStream again;
            theirs.writeToStream (again);
            same = same && std::string (static_cast<const char*> (again.getData()), again.getDataSize()) == bytesOf (state);
        }
       #endif
        CHECK (same);
        if (! same) std::printf ("    %s: JUCE writes its tree differently\n", name);
        return tree;
    };
    for (const auto& spec : jsfxDevices())
    {
        testing::Made inst = makeJsfx (jsfxRef (spec));
        if (inst == nullptr || jsfxLoadError (*inst).isNotEmpty()) continue;
        inst->prepareToPlay (48000, 512);
        moveSettings (*inst, rng);
        kf::audio::Buffer<float> b (2, 512);
        kf::midi::Buffer m;
        b.clear();
        inst->processBlock (b, m);
        const auto state = stateOf (*inst);
        const auto tree = checkTree (state, "jsfx", spec.name);
        CHECK (tree.getProperty ("version").isInt() && tree.getProperty ("editorWidth").isInt() && tree.getProperty ("slidersShown").isInt());
        const auto sliders = tree.getChildWithName ("sliders");
        for (int i = 0; i < sliders.getNumProperties(); ++i) CHECK (sliders.getProperty (sliders.getPropertyName (i)).isDouble());
        if (tree.hasProperty ("data"))
        {
            CHECK (tree.getProperty ("data").isString());
            std::string blob;
            CHECK (kf::base64::fromBase64 (tree.getProperty ("data").toString(), blob));
            CHECK_EQ (kf::base64::toBase64 (blob.data(), blob.size()), tree.getProperty ("data").toString());
        }
        checkRoundTrip ([&] { return testing::Made (makeJsfx (jsfxRef (spec))); }, state, spec.name);
        ++checked;
    }
    for (const auto& spec : luaTools())
    {
        testing::Made inst = makeLuaTool (luaToolRef (spec));
        if (inst == nullptr || luaToolError (*inst).isNotEmpty()) continue;
        const auto state = stateOf (*inst);
        const auto tree = checkTree (state, "KalibreTool", spec.id);
        CHECK (tree.getProperty ("tool").isString() && tree.getProperty ("editorWidth").isInt() && tree.getProperty ("editorHeight").isInt());
        for (auto item : tree.getChildWithName ("ext"))
            CHECK (item.hasType ("item") && item.getProperty ("key").isString() && item.getProperty ("value").isString());
        // A tool starts again on loading, so its settings may move on: loaded, it's the same tree.
        testing::Made fresh = makeLuaTool (luaToolRef (spec));
        fresh->setStateInformation (state.data(), (int) state.size());
        kf::messages::runDispatchLoopUntil (50);
        const auto freshState = stateOf (*fresh);
        const auto back = kf::ValueTree::readFromData (freshState.data(), freshState.size());
        CHECK (back.hasType ("KalibreTool") && back.getProperty ("tool").equalsWithSameType (tree.getProperty ("tool")));
        ++checked;
    }
    std::printf ("    %d devices' states checked\n", checked);
}

TEST ("presets (0194, layer 6): a preset saved is the JSON JUCE wrote, byte for byte, and loads back, even named with accents")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    kf::plugins::Description d;
    CHECK (PluginManager::descriptionFor (synthRef(), d));
    const Id t = c.addPluginOnNewTrack (d, "Synth");
    Id device = 0;
    for (auto& tr : c.project.tracks)
        if (tr.id == t && ! tr.devices.empty()) device = tr.devices.front().id;
    CHECK (device != 0);
    if (device == 0) return;
    if (auto* inst = engine.deviceInstance (device)) inst->getParameters()[3]->setValueNotifyingHost (0.25f);
    const String name = String::fromUTF8 ("Bright P\xc3\xa2te: \xe2\x80\x9c" "A/B\xe2\x80\x9d");
    CHECK (c.savePreset (device, name));
    const auto files = c.presetsFor (synthRef());
    kf::File saved;
    for (auto& f : files) if (f.getFileNameWithoutExtension() == kf::File::createLegalFileName (name)) saved = f;
    CHECK (saved.existsAsFile());
    // What JUCE's JSON wrote for the same preset (Kalibre's own writes JUCE's).
    kf::json::Value o = kf::json::Value::object();
    o["kalibrePreset"] = 1;
    o["plugin"] = synthRef().name;
    o["format"] = synthRef().format;
    o["state"] = engine.stateOf (device);
    std::string bytes;
    saved.loadFileAsData (bytes);
    CHECK (bytes == kf::json::toString (o).toStdString());
   #if KALIBRE_TESTS_ASK_JUCE
    {
        juce::DynamicObject::Ptr j = new juce::DynamicObject();
        j->setProperty ("kalibrePreset", 1);
        j->setProperty ("plugin", juce::String (synthRef().name));
        j->setProperty ("format", juce::String (synthRef().format));
        j->setProperty ("state", juce::String (engine.stateOf (device)));
        CHECK (bytes == juce::JSON::toString (juce::var (j.get())).toStdString());
    }
   #endif
    // And it loads: the control moved since comes back.
    if (auto* inst = engine.deviceInstance (device)) inst->getParameters()[3]->setValueNotifyingHost (0.75f);
    CHECK (c.loadPreset (device, saved));
    if (auto* inst = engine.deviceInstance (device)) CHECK (std::abs (inst->getParameters()[3]->getValue() - 0.25f) < 1.0e-6f);
    saved.deleteFile();
}
