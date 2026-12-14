#include "LadspaHost.h"
#include "LadspaAbi.h"
#include "OwnProcessor.h"
#include "Plugin.h"
#include "Files.h"
#include "Maths.h"
#include "System.h"
#include "Clock.h"
#include <cstring>

#include <atomic>
#include <cmath>
#include <map>
#include <memory>

#if ! defined (_WIN32)
 #include <dlfcn.h>
 #include <unistd.h>
 #include <climits>
#endif

namespace kal::ladspa
{
namespace
{
using kf::String;
using kf::File;

std::atomic<int>& choice() { static std::atomic<int> c { -1 }; return c; }

//==============================================================================
// One library, open while any of its plug-ins is (JUCE's LADSPAModuleHandle).
struct Module
{
    File file;
    LADSPA_Descriptor_Function moduleMain = nullptr;
    void* library = nullptr;

    ~Module()
    {
       #if ! defined (_WIN32)
        if (library != nullptr) dlclose (library);
       #endif
    }
};

std::shared_ptr<Module> findOrCreateModule (const File& file)
{
    static std::map<String, std::weak_ptr<Module>> open;
    if (auto m = open[file.getFullPathName()].lock()) return m;
    auto m = std::make_shared<Module>();
    m->file = file;
   #if ! defined (_WIN32)
    m->library = dlopen (file.getFullPathName().toRawUTF8(), RTLD_LOCAL | RTLD_NOW);   // as JUCE's DynamicLibrary
    if (m->library != nullptr)
        m->moduleMain = reinterpret_cast<LADSPA_Descriptor_Function> (dlsym (m->library, "ladspa_descriptor"));
   #endif
    if (m->moduleMain == nullptr) return nullptr;
    open[file.getFullPathName()] = m;
    return m;
}

class LadspaInstance;

//==============================================================================
// A control port, as JUCE's LADSPAParameter: its value in 0..1 ("unscaled") and the
// number the plug-in reads ("scaled"), worked out from the port's hints.
class LadspaParameter final : public kf::plugins::PluginParameter
{
public:
    struct Value { float scaled = 0, unscaled = 0; };

    LadspaParameter (LadspaInstance& parent, int port, const String& name, bool automatable);

    float getValue() const override;
    void setValue (float newValue) override;
    float getDefaultValue() const override { return defaultValue; }
    String getCurrentValueAsText() const override;
    String getName (int) const override { return wholeName; }   // JUCE's gives it whole

    void reset()
    {
        value = defaultParamValue();
        defaultValue = value.unscaled;
    }

    const int port;
    Value value;

private:
    LadspaInstance& instance;
    const String wholeName;
    float defaultValue = 0.0f;

    Value defaultParamValue() const;
    float newScaled (const LADSPA_PortRangeHint& hint, float newValue) const;

    static float scaledValue (float low, float high, float alpha, bool useLog) noexcept
    {
        if (useLog && low > 0 && high > 0)
            return std::exp (std::log (low) * (1.0f - alpha) + std::log (high) * alpha);
        return low + (high - low) * alpha;
    }
    static float toIntIfNecessary (int desc, float v) { return (desc & LADSPA_HINT_INTEGER) != 0 ? (float) (int) v : v; }
    static kf::audio::ParameterAttributes attributesFor (bool automatable)
    {
        kf::audio::ParameterAttributes a;
        a.automatable = automatable;
        return a;
    }
};

//==============================================================================
class LadspaInstance final : public kf::plugins::Plugin
{
public:
    LadspaInstance (std::shared_ptr<Module> m, int index) : module (std::move (m))
    {
        name = module->file.getFileNameWithoutExtension();
        if (module->moduleMain != nullptr) plugin = module->moduleMain ((unsigned long) index);
        if (plugin == nullptr) return;
        // JUCE's asks its own rate here, before it has one: 44.1 kHz, whatever the song's.
        const auto sampleRate = getSampleRate() > 0 ? getSampleRate() : 44100.0;
        handle = plugin->instantiate (plugin, (unsigned long) sampleRate);
    }

    ~LadspaInstance() override
    {
        if (handle != nullptr && plugin != nullptr && plugin->cleanup != nullptr) plugin->cleanup (handle);
    }

    bool isValid() const { return handle != nullptr; }

    void initialise (double rate, int block)
    {
        askChannels ((int) inputs.size(), (int) outputs.size(), rate, block);
        if (initialised || plugin == nullptr || handle == nullptr) return;
        initialised = true;
        inputs.clear();
        outputs.clear();
        kf::plugins::ParameterGroup tree;
        for (unsigned long i = 0; i < plugin->PortCount; ++i)
        {
            const auto portDesc = plugin->PortDescriptors[i];
            if ((portDesc & LADSPA_PORT_CONTROL) != 0)
                tree.add (std::make_unique<LadspaParameter> (*this, (int) i, String (plugin->PortNames[i]).trim(),
                                                             (portDesc & LADSPA_PORT_INPUT) != 0));
            if ((portDesc & LADSPA_PORT_AUDIO) != 0)
            {
                if ((portDesc & LADSPA_PORT_INPUT) != 0) inputs.push_back ((int) i);
                if ((portDesc & LADSPA_PORT_OUTPUT) != 0) outputs.push_back ((int) i);
            }
        }
        setParameterTree (std::move (tree));
        for (auto* p : getParameters())
            if (auto* lp = dynamic_cast<LadspaParameter*> (p))
                plugin->connect_port (handle, (unsigned long) lp->port, &lp->value.scaled);
        askChannels ((int) inputs.size(), (int) outputs.size(), rate, block);
        setCurrentProgram (0);
        setLatencySamples (0);
        // Some plug-ins crash if this doesn't happen (JUCE's words).
        if (plugin->activate != nullptr) plugin->activate (handle);
        if (plugin->deactivate != nullptr) plugin->deactivate (handle);
    }

    kf::plugins::Description describePlugin() const override
    {
        kf::plugins::Description d;
        d.name = getName();
        d.fileOrIdentifier = module->file.getFullPathName();
        d.uniqueId = d.deprecatedUid = uid();
        d.lastFileModTime = module->file.getLastModificationTime();
        d.lastInfoUpdateTime = kf::Time::now().toMilliseconds();
        d.pluginFormatName = "LADSPA";
        d.category = "Effect";
        d.manufacturerName = plugin != nullptr && plugin->Maker != nullptr ? String (plugin->Maker) : String();
        d.version = LADSPA_VERSION;
        d.numInputChannels = totalChannels (true);
        d.numOutputChannels = totalChannels (false);
        d.isInstrument = false;
        return d;
    }

    String getName() const override
    {
        if (plugin != nullptr && plugin->Label != nullptr) return plugin->Label;
        return name;
    }
    int uid() const
    {
        if (plugin != nullptr && plugin->UniqueID != 0) return (int) plugin->UniqueID;
        return module->file.hashCode();
    }

    // Its two sets, as JUCE's plug-ins are made: stereo, off until it says how many it has.
    Layout layout() const override
    {
        Layout l;
        l.inputName = "Input";
        l.outputName = "Output";
        l.inputs = inputs.empty() ? 2 : (int) inputs.size();
        l.outputs = outputs.empty() ? 2 : (int) outputs.size();
        l.inputOnAtFirst = ! inputs.empty();
        l.outputOnAtFirst = ! outputs.empty();
        return l;
    }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    void prepareToPlay (double rate, int block) override
    {
        setLatencySamples (0);
        initialise (rate, block);
        if (! initialised) return;
        tempBuffer.setSize (std::max (1, (int) outputs.size()), block);
        // JUCE's "dodgy hack to force some plugins to initialise the sample rate".
        if (! getParameters().empty())
        {
            auto* first = getParameters()[0];
            const auto old = first->getValue();
            first->setValue (old < 0.5f ? 1.0f : 0.0f);
            first->setValue (old);
        }
        if (plugin->activate != nullptr) plugin->activate (handle);
    }

    void releaseResources() override
    {
        if (handle != nullptr && plugin->deactivate != nullptr) plugin->deactivate (handle);
        tempBuffer.setSize (1, 1);
    }

    void processBlock (kf::audio::Buffer<float>& buffer, kf::midi::Buffer&) override
    {
        const auto numSamples = buffer.getNumSamples();
        if (initialised && plugin != nullptr && handle != nullptr)
        {
            for (size_t i = 0; i < inputs.size(); ++i)
                plugin->connect_port (handle, (unsigned long) inputs[i],
                                      (int) i < buffer.getNumChannels() ? buffer.getWritePointer ((int) i) : nullptr);
            if (plugin->run != nullptr)
            {
                for (size_t i = 0; i < outputs.size(); ++i)
                    plugin->connect_port (handle, (unsigned long) outputs[i],
                                          (int) i < buffer.getNumChannels() ? buffer.getWritePointer ((int) i) : nullptr);
                plugin->run (handle, (unsigned long) numSamples);
                return;
            }
            if (plugin->run_adding != nullptr)
            {
                // Its room made in prepareToPlay: the same samples as JUCE's, nothing asked for here.
                tempBuffer.setSize ((int) outputs.size(), numSamples, false, false, true);
                tempBuffer.clear();
                for (size_t i = 0; i < outputs.size(); ++i)
                    plugin->connect_port (handle, (unsigned long) outputs[i], tempBuffer.getWritePointer ((int) i));
                plugin->run_adding (handle, (unsigned long) numSamples);
                for (size_t i = 0; i < outputs.size(); ++i)
                    if ((int) i < buffer.getNumChannels())
                        buffer.copyFrom ((int) i, 0, tempBuffer, (int) i, 0, numSamples);
                return;
            }
        }
        for (int i = totalChannels (true), e = totalChannels (false); i < e && i < buffer.getNumChannels(); ++i)
            buffer.clear (i, 0, numSamples);
    }

    int getNumPrograms() const override { return 0; }
    int getCurrentProgram() const override { return 0; }
    void setCurrentProgram (int) override
    {
        for (auto* p : getParameters())
            if (auto* lp = dynamic_cast<LadspaParameter*> (p)) lp->reset();
    }
    String getProgramName (int) const override { return {}; }

    // Each parameter's 0..1, as floats in the machine's order (JUCE's).
    std::vector<std::uint8_t> getState() const override
    {
        const auto& ps = getParameters();
        std::vector<std::uint8_t> out (ps.size() * sizeof (float), 0);
        for (size_t i = 0; i < ps.size(); ++i)
        {
            const float v = ps[i]->getValue();
            std::memcpy (out.data() + i * sizeof (float), &v, sizeof (float));
        }
        return out;
    }
    void setState (const std::uint8_t* data, std::size_t size) override
    {
        // JUCE's reads one float a parameter whatever the size; this stops at the end.
        const auto& ps = getParameters();
        for (size_t i = 0; i < ps.size() && (i + 1) * sizeof (float) <= size; ++i)
        {
            float v;
            std::memcpy (&v, data + i * sizeof (float), sizeof (float));
            ps[i]->setValue (v);
        }
    }

    std::shared_ptr<Module> module;
    const LADSPA_Descriptor* plugin = nullptr;

private:
    LADSPA_Handle handle = nullptr;
    String name;
    bool initialised = false;
    kf::audio::Buffer<float> tempBuffer { 1, 1 };
    std::vector<int> inputs, outputs;

    int totalChannels (bool input) const
    {
        int n = 0;
        for (auto c : input ? inputBuses() : outputBuses()) n += c;
        return n;
    }

    // JUCE's setPlayConfigDetails from inside the plug-in: its holder sets its main sets
    // to these, the others off; with none, its own sets are.
    void askChannels (int ins, int outs, double rate, int block)
    {
        setRateAndBlockSize (rate, block);
        if (channelsAsked) { channelsAsked (ins, outs, rate, block); return; }
        setBuses ({ ins }, { outs });
    }
};

LadspaParameter::LadspaParameter (LadspaInstance& parent, int p, const String& n, bool automatable)
    : PluginParameter (String (p), 0, n, attributesFor (automatable)), port (p), instance (parent), wholeName (n)
{
    reset();
}

float LadspaParameter::getValue() const { return instance.plugin != nullptr ? value.unscaled : 0.0f; }

void LadspaParameter::setValue (float newValue)
{
    if (auto* d = instance.plugin)
        if (! kf::approximatelyEqual (value.unscaled, newValue))
            value = Value { newScaled (d->PortRangeHints[port], newValue), newValue };
}

String LadspaParameter::getCurrentValueAsText() const
{
    if (auto* d = instance.plugin)
    {
        if ((d->PortRangeHints[port].HintDescriptor & LADSPA_HINT_INTEGER) != 0) return String ((int) value.scaled);
        return String (value.scaled, 4);
    }
    return {};
}

LadspaParameter::Value LadspaParameter::defaultParamValue() const
{
    using namespace hint;
    if (auto* d = instance.plugin)
    {
        const auto& h = d->PortRangeHints[port];
        const auto desc = h.HintDescriptor;
        if (hasDefault (desc))
        {
            if (isDefault (desc, LADSPA_HINT_DEFAULT_0)) return {};
            if (isDefault (desc, LADSPA_HINT_DEFAULT_1)) return { 1.0f, 1.0f };
            if (isDefault (desc, LADSPA_HINT_DEFAULT_100)) return { 100.0f, 0.5f };
            if (isDefault (desc, LADSPA_HINT_DEFAULT_440)) return { 440.0f, 0.5f };
            const auto scale = (desc & LADSPA_HINT_SAMPLE_RATE) != 0 ? (float) instance.getSampleRate() : 1.0f;
            const auto lower = h.LowerBound * scale;
            const auto upper = h.UpperBound * scale;
            const bool below = (desc & LADSPA_HINT_BOUNDED_BELOW) != 0, above = (desc & LADSPA_HINT_BOUNDED_ABOVE) != 0;
            if (below && isDefault (desc, LADSPA_HINT_DEFAULT_MINIMUM)) return { lower, 0.0f };
            if (above && isDefault (desc, LADSPA_HINT_DEFAULT_MAXIMUM)) return { upper, 1.0f };
            if (below)
            {
                const bool useLog = (desc & LADSPA_HINT_LOGARITHMIC) != 0;
                if (isDefault (desc, LADSPA_HINT_DEFAULT_LOW)) return { scaledValue (lower, upper, 0.25f, useLog), 0.25f };
                if (isDefault (desc, LADSPA_HINT_DEFAULT_MIDDLE)) return { scaledValue (lower, upper, 0.50f, useLog), 0.50f };
                if (isDefault (desc, LADSPA_HINT_DEFAULT_HIGH)) return { scaledValue (lower, upper, 0.75f, useLog), 0.75f };
            }
        }
    }
    return {};
}

float LadspaParameter::newScaled (const LADSPA_PortRangeHint& h, float newValue) const
{
    const auto desc = h.HintDescriptor;
    if ((desc & LADSPA_HINT_TOGGLED) != 0) return newValue < 0.5f ? 0.0f : 1.0f;
    const auto scale = (desc & LADSPA_HINT_SAMPLE_RATE) != 0 ? (float) instance.getSampleRate() : 1.0f;
    const auto lower = h.LowerBound * scale;
    const auto upper = h.UpperBound * scale;
    const bool below = (desc & LADSPA_HINT_BOUNDED_BELOW) != 0, above = (desc & LADSPA_HINT_BOUNDED_ABOVE) != 0;
    if (below && above) return toIntIfNecessary (desc, scaledValue (lower, upper, newValue, (desc & LADSPA_HINT_LOGARITHMIC) != 0));
    if (below) return toIntIfNecessary (desc, newValue);
    if (above) return toIntIfNecessary (desc, newValue * upper);
    return 0.0f;
}

//==============================================================================
// JUCE's createPluginInstance: in the library's folder while it opens; the plug-in
// its description's number names in it.
std::unique_ptr<LadspaInstance> open (const kf::plugins::Description& desc, double rate, int block)
{
    std::unique_ptr<LadspaInstance> result;
    if (! mightBe (desc.fileOrIdentifier)) return result;
    const File file (desc.fileOrIdentifier);
   #if ! defined (_WIN32)
    char before[PATH_MAX] {};
    const bool had = getcwd (before, sizeof (before)) != nullptr;
    [[maybe_unused]] const int moved = chdir (file.getParentDirectory().getFullPathName().toRawUTF8());
   #endif
    if (auto module = findOrCreateModule (file))
    {
        result = std::make_unique<LadspaInstance> (module, desc.uniqueId != 0 ? desc.uniqueId : desc.deprecatedUid);
        if (result->plugin != nullptr && result->isValid()) result->initialise (rate, block);
        else result.reset();
    }
   #if ! defined (_WIN32)
    if (had && chdir (before) != 0) {}
   #endif
    return result;
}

kf::File expanded (String path)
{
    path = path.trim().unquoted();
    if (path.startsWith ("~"))
        path = File::getSpecialLocation (File::userHomeDirectory).getFullPathName() + path.substring (1);
    return File (path);
}

void search (std::vector<String>& out, const File& folder)
{
    for (auto& f : folder.findChildFiles (File::findFilesAndDirectories, false))
    {
        if (mightBe (f.getFullPathName())) out.push_back (f.getFullPathName());
        else if (f.isDirectory()) search (out, f);
    }
}
} // namespace

//==============================================================================
bool chosen()
{
    if (const auto c = choice().load(); c >= 0) return c == 1;
    const auto v = kf::system::environment ("KALIBRE_JUCE_HOSTING").trim();
    return ! (v.equalsIgnoreCase ("on") || v == "1" || v.containsIgnoreCase ("ladspa"));
}
void choose (std::optional<bool> own) { choice() = own.has_value() ? (*own ? 1 : 0) : -1; }

std::unique_ptr<juce::AudioPluginInstance> create (const kf::plugins::Description& desc, double sampleRate, int blockSize,
                                                   kf::String& error)
{
    auto instance = open (desc, sampleRate, blockSize);
    if (instance == nullptr)
    {
        error = "Unable to load LADSPA plug-in file";
        return nullptr;
    }
    auto* made = instance.get();
    auto held = std::make_unique<OwnProcessor> (std::move (instance));
    held->setRateAndBufferSizeDetails (sampleRate, blockSize);
    made->setRateAndBlockSize (sampleRate, blockSize);
    return held;
}

bool isOwn (const juce::AudioPluginInstance& p) { return kfOf<LadspaInstance> (const_cast<juce::AudioPluginInstance*> (&p)) != nullptr; }

bool mightBe (const kf::String& file)
{
    const auto f = File::createFileWithoutCheckingPath (file);
    return f.existsAsFile() && f.hasFileExtension (".so");
}

std::vector<kf::plugins::Description> describe (const kf::String& file)
{
    std::vector<kf::plugins::Description> results;
    if (! mightBe (file)) return results;
    kf::plugins::Description asked;
    asked.fileOrIdentifier = file;
    auto instance = open (asked, 44100.0, 512);
    if (instance == nullptr || ! instance->isValid()) return results;
    instance->initialise (44100.0, 512);
    auto d = instance->describePlugin();
    if (instance->module->moduleMain == nullptr) return results;
    for (int uid = 0;; ++uid)
    {
        auto* p = instance->module->moduleMain ((unsigned long) uid);
        if (p == nullptr) break;
        d.uniqueId = d.deprecatedUid = uid;
        d.name = p->Name != nullptr ? String (p->Name) : String ("Unknown");
        bool known = false;
        for (auto& r : results) known = known || r.isDuplicateOf (d);
        if (! known) results.push_back (d);
    }
    return results;
}

bool needsRescanning (const kf::plugins::Description& d)
{
    return File (d.fileOrIdentifier).getLastModificationTime() != d.lastFileModTime;
}

bool stillExists (const kf::plugins::Description& d) { return File::createFileWithoutCheckingPath (d.fileOrIdentifier).exists(); }

std::vector<kf::String> findFiles()
{
    // JUCE's: LADSPA_PATH (its ':'s read as ';'), then the usual folders not already there.
    std::vector<String> folders;
    // Read as JUCE's FileSearchPath reads it: split at each ';', trimmed, the empty left out.
    String part;
    auto take = [&] { if (part.trim().isNotEmpty()) folders.push_back (part.trim().unquoted()); part = {}; };
    for (auto c : kf::system::environment ("LADSPA_PATH").replace (":", ";").characters())
    {
        if (c == ';') take();
        else part += c;
    }
    take();
    for (const char* usual : { "~/.ladspa", "/usr/local/lib/ladspa", "/usr/lib/ladspa" })
    {
        bool there = false;
        for (auto& f : folders) there = there || expanded (f) == expanded (usual);
        if (! there) folders.push_back (usual);
    }
    std::vector<String> out;
    for (auto& folder : folders) search (out, expanded (folder));
    return out;
}
} // namespace kal::ladspa
