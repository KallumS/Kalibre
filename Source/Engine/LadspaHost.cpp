#include "LadspaHost.h"
#include "LadspaAbi.h"
#include "Plugin.h"
#include "Files.h"
#include "Maths.h"
#include "System.h"
#include "Clock.h"
#include "Programs.h"
#include <cstring>

#include <atomic>
#include <cmath>
#include <map>
#include <memory>

#if ! defined (_WIN32)
 #include <unistd.h>
 #include <climits>
#endif

namespace kal::ladspa
{
namespace
{

std::atomic<int>& ownChosen() { static std::atomic<int> c { -1 }; return c; }

//==============================================================================
// A library of plug-ins, kept open while any of them is, and found again by its path.
struct Library
{
    kf::File file;
    LADSPA_Descriptor_Function descriptorAt = nullptr;
    kf::DynamicLibrary loaded;   // closed with it
};

std::shared_ptr<Library> openLibrary (const kf::File& file)
{
    static std::map<kf::String, std::weak_ptr<Library>> opened;
    if (auto m = opened[file.getFullPathName()].lock()) return m;
    auto m = std::make_shared<Library>();
    m->file = file;
   #if ! defined (_WIN32)
    if (m->loaded.open (file.getFullPathName()))   // RTLD_LOCAL | RTLD_NOW
        m->descriptorAt = reinterpret_cast<LADSPA_Descriptor_Function> (m->loaded.getFunction ("ladspa_descriptor"));
   #endif
    if (m->descriptorAt == nullptr) return nullptr;
    opened[file.getFullPathName()] = m;
    return m;
}

class Ladspa;

//==============================================================================
// A control port as a parameter: its value from 0 to 1 (`normal`) and the number the
// plug-in reads (`forPlugin`), worked out from the port's hints.
class ControlPort final : public kf::plugins::PluginParameter
{
public:
    struct Value { float forPlugin = 0, normal = 0; };

    ControlPort (Ladspa& parent, int port, const kf::String& name, bool automatable);

    float getValue() const override;
    void setValue (float newValue) override;
    float getDefaultValue() const override { return startsAt; }
    kf::String getCurrentValueAsText() const override;
    kf::String getName (int) const override { return wholeName; }   // whole, however long

    void reset()
    {
        value = startingValue();
        startsAt = value.normal;
    }

    const int port;
    Value value;

private:
    Ladspa& instance;
    const kf::String wholeName;
    float startsAt = 0.0f;

    Value startingValue() const;
    float forPluginFrom (const LADSPA_PortRangeHint& hint, float newValue) const;

    static float between (float low, float high, float alpha, bool useLog) noexcept
    {
        if (useLog && low > 0 && high > 0)
            return std::exp (std::log (low) * (1.0f - alpha) + std::log (high) * alpha);
        return low + (high - low) * alpha;
    }
    static float wholeIfAsked (int desc, float v) { return (desc & LADSPA_HINT_INTEGER) != 0 ? (float) (int) v : v; }
    static kf::audio::ParameterAttributes attributes (bool automatable)
    {
        kf::audio::ParameterAttributes a;
        a.automatable = automatable;
        return a;
    }
};

//==============================================================================
class Ladspa final : public kf::plugins::Plugin
{
public:
    Ladspa (std::shared_ptr<Library> m, int index) : library (std::move (m))
    {
        fileName = library->file.getFileNameWithoutExtension();
        if (library->descriptorAt != nullptr) descriptor = library->descriptorAt ((unsigned long) index);
        if (descriptor == nullptr) return;
        // Started before it's told a rate: 44.1 kHz, whatever the song's.
        const auto sampleRate = getSampleRate() > 0 ? getSampleRate() : 44100.0;
        running = descriptor->instantiate (descriptor, (unsigned long) sampleRate);
    }

    ~Ladspa() override
    {
        if (running != nullptr && descriptor != nullptr && descriptor->cleanup != nullptr) descriptor->cleanup (running);
    }

    bool isValid() const { return running != nullptr; }

    void setUp (double rate, int block)
    {
        setChannels ((int) audioIns.size(), (int) audioOuts.size(), rate, block);
        if (isSetUp || descriptor == nullptr || running == nullptr) return;
        isSetUp = true;
        audioIns.clear();
        audioOuts.clear();
        kf::plugins::ParameterGroup tree;
        for (unsigned long i = 0; i < descriptor->PortCount; ++i)
        {
            const auto portDesc = descriptor->PortDescriptors[i];
            if ((portDesc & LADSPA_PORT_CONTROL) != 0)
                tree.add (std::make_unique<ControlPort> (*this, (int) i, kf::String (descriptor->PortNames[i]).trim(),
                                                             (portDesc & LADSPA_PORT_INPUT) != 0));
            if ((portDesc & LADSPA_PORT_AUDIO) != 0)
            {
                if ((portDesc & LADSPA_PORT_INPUT) != 0) audioIns.push_back ((int) i);
                if ((portDesc & LADSPA_PORT_OUTPUT) != 0) audioOuts.push_back ((int) i);
            }
        }
        setParameterTree (std::move (tree));
        for (auto* p : getParameters())
            if (auto* lp = dynamic_cast<ControlPort*> (p))
                descriptor->connect_port (running, (unsigned long) lp->port, &lp->value.forPlugin);
        setChannels ((int) audioIns.size(), (int) audioOuts.size(), rate, block);
        setCurrentProgram (0);
        setLatencySamples (0);
        // Started and stopped once here: some plug-ins crash later without it.
        if (descriptor->activate != nullptr) descriptor->activate (running);
        if (descriptor->deactivate != nullptr) descriptor->deactivate (running);
    }

    kf::plugins::Description describePlugin() const override
    {
        kf::plugins::Description d;
        d.name = getName();
        d.fileOrIdentifier = library->file.getFullPathName();
        d.uniqueId = d.deprecatedUid = uid();
        d.lastFileModTime = library->file.getLastModificationTime();
        d.lastInfoUpdateTime = kf::Time::now().toMilliseconds();
        d.pluginFormatName = "LADSPA";
        d.category = "Effect";
        d.manufacturerName = descriptor != nullptr && descriptor->Maker != nullptr ? kf::String (descriptor->Maker) : kf::String();
        d.version = LADSPA_VERSION;
        d.numInputChannels = channelsOn (true);
        d.numOutputChannels = channelsOn (false);
        d.isInstrument = false;
        return d;
    }

    kf::String getName() const override
    {
        if (descriptor != nullptr && descriptor->Label != nullptr) return descriptor->Label;
        return fileName;
    }
    int uid() const
    {
        if (descriptor != nullptr && descriptor->UniqueID != 0) return (int) descriptor->UniqueID;
        return library->file.hashCode();
    }

    // Its two sets of channels: stereo, and off, until it says how many it has.
    Layout layout() const override
    {
        Layout l;
        l.inputName = "Input";
        l.outputName = "Output";
        l.inputs = audioIns.empty() ? 2 : (int) audioIns.size();
        l.outputs = audioOuts.empty() ? 2 : (int) audioOuts.size();
        l.inputOnAtFirst = ! audioIns.empty();
        l.outputOnAtFirst = ! audioOuts.empty();
        return l;
    }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    void prepareToPlay (double rate, int block) override
    {
        setLatencySamples (0);
        setUp (rate, block);
        if (! isSetUp) return;
        addedInto.setSize (std::max (1, (int) audioOuts.size()), block);
        // The first parameter moved away and back, which makes some plug-ins take the rate.
        if (! getParameters().empty())
        {
            auto* first = getParameters()[0];
            const auto old = first->getValue();
            first->setValue (old < 0.5f ? 1.0f : 0.0f);
            first->setValue (old);
        }
        if (descriptor->activate != nullptr) descriptor->activate (running);
    }

    void releaseResources() override
    {
        if (running != nullptr && descriptor->deactivate != nullptr) descriptor->deactivate (running);
        addedInto.setSize (1, 1);
    }

    void processBlock (kf::audio::Buffer<float>& buffer, kf::midi::Buffer&) override
    {
        const auto numSamples = buffer.getNumSamples();
        const auto channels = buffer.getNumChannels();
        if (isSetUp && descriptor != nullptr && running != nullptr)
        {
            // Each port to the buffer's channel of its place (none past its last).
            const auto connect = [&] (const std::vector<int>& ports)
            {
                for (size_t i = 0; i < ports.size(); ++i)
                    descriptor->connect_port (running, (unsigned long) ports[i],
                                              (int) i < channels ? buffer.getWritePointer ((int) i) : nullptr);
            };
            connect (audioIns);
            if (descriptor->run != nullptr)
            {
                // Played in place.
                connect (audioOuts);
                descriptor->run (running, (unsigned long) numSamples);
                return;
            }
            if (descriptor->run_adding != nullptr)
            {
                // Added into silence apart, then copied over. Its room made in
                // prepareToPlay, so nothing is asked for here.
                addedInto.setSize ((int) audioOuts.size(), numSamples, false, false, true);
                addedInto.clear();
                for (size_t i = 0; i < audioOuts.size(); ++i)
                    descriptor->connect_port (running, (unsigned long) audioOuts[i], addedInto.getWritePointer ((int) i));
                descriptor->run_adding (running, (unsigned long) numSamples);
                for (int i = 0; i < (int) audioOuts.size() && i < channels; ++i)
                    buffer.copyFrom (i, 0, addedInto, i, 0, numSamples);
                return;
            }
        }
        // Not playing: the channels it would write past its inputs silent.
        for (int i = channelsOn (true), e = channelsOn (false); i < e && i < buffer.getNumChannels(); ++i)
            buffer.clear (i, 0, numSamples);
    }

    int getNumPrograms() const override { return 0; }
    int getCurrentProgram() const override { return 0; }
    void setCurrentProgram (int) override
    {
        for (auto* p : getParameters())
            if (auto* lp = dynamic_cast<ControlPort*> (p)) lp->reset();
    }
    kf::String getProgramName (int) const override { return {}; }

    // Each parameter's value from 0 to 1, a float each, in the machine's byte order.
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
        // One float a parameter, as far as the bytes go.
        const auto& ps = getParameters();
        for (size_t i = 0; i < ps.size() && (i + 1) * sizeof (float) <= size; ++i)
        {
            float v;
            std::memcpy (&v, data + i * sizeof (float), sizeof (float));
            ps[i]->setValue (v);
        }
    }

    std::shared_ptr<Library> library;
    const LADSPA_Descriptor* descriptor = nullptr;

private:
    LADSPA_Handle running = nullptr;
    kf::String fileName;
    bool isSetUp = false;
    kf::audio::Buffer<float> addedInto { 1, 1 };
    std::vector<int> audioIns, audioOuts;

    int channelsOn (bool input) const
    {
        int n = 0;
        for (auto c : input ? inputBuses() : outputBuses()) n += c;
        return n;
    }

    // The plug-in's channels told from inside it: its holder sets its main sets
    // to these, the others off; with none, its own sets are.
    void setChannels (int ins, int outs, double rate, int block)
    {
        setRateAndBlockSize (rate, block);
        if (channelsAsked) { channelsAsked (ins, outs, rate, block); return; }
        setBuses ({ ins }, { outs });
    }
};

ControlPort::ControlPort (Ladspa& parent, int p, const kf::String& n, bool automatable)
    : PluginParameter (kf::String (p), 0, n, attributes (automatable)), port (p), instance (parent), wholeName (n)
{
    reset();
}

float ControlPort::getValue() const { return instance.descriptor != nullptr ? value.normal : 0.0f; }

void ControlPort::setValue (float newValue)
{
    if (auto* d = instance.descriptor)
        if (! kf::approximatelyEqual (value.normal, newValue))
            value = Value { forPluginFrom (d->PortRangeHints[port], newValue), newValue };
}

kf::String ControlPort::getCurrentValueAsText() const
{
    if (auto* d = instance.descriptor)
    {
        if ((d->PortRangeHints[port].HintDescriptor & LADSPA_HINT_INTEGER) != 0) return kf::String ((int) value.forPlugin);
        return kf::String (value.forPlugin, 4);
    }
    return {};
}

ControlPort::Value ControlPort::startingValue() const
{
    using namespace hint;
    if (auto* d = instance.descriptor)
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
                if (isDefault (desc, LADSPA_HINT_DEFAULT_LOW)) return { between (lower, upper, 0.25f, useLog), 0.25f };
                if (isDefault (desc, LADSPA_HINT_DEFAULT_MIDDLE)) return { between (lower, upper, 0.50f, useLog), 0.50f };
                if (isDefault (desc, LADSPA_HINT_DEFAULT_HIGH)) return { between (lower, upper, 0.75f, useLog), 0.75f };
            }
        }
    }
    return {};
}

float ControlPort::forPluginFrom (const LADSPA_PortRangeHint& h, float newValue) const
{
    const auto desc = h.HintDescriptor;
    if ((desc & LADSPA_HINT_TOGGLED) != 0) return newValue < 0.5f ? 0.0f : 1.0f;
    const auto scale = (desc & LADSPA_HINT_SAMPLE_RATE) != 0 ? (float) instance.getSampleRate() : 1.0f;
    const auto lower = h.LowerBound * scale;
    const auto upper = h.UpperBound * scale;
    const bool below = (desc & LADSPA_HINT_BOUNDED_BELOW) != 0, above = (desc & LADSPA_HINT_BOUNDED_ABOVE) != 0;
    if (below && above) return wholeIfAsked (desc, between (lower, upper, newValue, (desc & LADSPA_HINT_LOGARITHMIC) != 0));
    if (below) return wholeIfAsked (desc, newValue);
    if (above) return wholeIfAsked (desc, newValue * upper);
    return 0.0f;
}

//==============================================================================
// Opened from inside the library's folder (and back after); the plug-in
// its description's number names in it.
std::unique_ptr<Ladspa> load (const kf::plugins::Description& desc, double rate, int block)
{
    std::unique_ptr<Ladspa> result;
    if (! mightBe (desc.fileOrIdentifier)) return result;
    const kf::File file (desc.fileOrIdentifier);
   #if ! defined (_WIN32)
    char before[PATH_MAX] {};
    const bool had = getcwd (before, sizeof (before)) != nullptr;
    [[maybe_unused]] const int moved = chdir (file.getParentDirectory().getFullPathName().toRawUTF8());
   #endif
    if (auto library = openLibrary (file))
    {
        result = std::make_unique<Ladspa> (library, desc.uniqueId != 0 ? desc.uniqueId : desc.deprecatedUid);
        if (result->descriptor != nullptr && result->isValid()) result->setUp (rate, block);
        else result.reset();
    }
   #if ! defined (_WIN32)
    if (had && chdir (before) != 0) {}
   #endif
    return result;
}

kf::File pathOf (kf::String path)
{
    path = path.trim().unquoted();
    if (path.startsWith ("~"))
        path = kf::File::getSpecialLocation (kf::File::userHomeDirectory).getFullPathName() + path.substring (1);
    return kf::File (path);
}

void gather (std::vector<kf::String>& out, const kf::File& folder)
{
    for (auto& f : folder.findChildFiles (kf::File::findFilesAndDirectories, false))
    {
        if (mightBe (f.getFullPathName())) out.push_back (f.getFullPathName());
        else if (f.isDirectory()) gather (out, f);
    }
}
} // namespace

//==============================================================================
bool chosen()
{
    // Kalibre's own, unless a test says otherwise.
    if (const auto c = ownChosen().load(); c >= 0) return c == 1;
    return true;
}
void choose (std::optional<bool> own) { ownChosen() = own.has_value() ? (*own ? 1 : 0) : -1; }

std::unique_ptr<DeviceInstance> create (const kf::plugins::Description& desc, double sampleRate, int blockSize,
                                                   kf::String& error)
{
    auto instance = load (desc, sampleRate, blockSize);
    if (instance == nullptr)
    {
        error = "Unable to load LADSPA plug-in file";
        return nullptr;
    }
    auto* made = instance.get();
    auto held = std::make_unique<DeviceInstance> (std::move (instance));
    held->setRateAndBufferSizeDetails (sampleRate, blockSize);
    made->setRateAndBlockSize (sampleRate, blockSize);
    return held;
}

bool isOwn (DeviceInstance& d) { return kfOf<Ladspa> (&d) != nullptr; }

bool mightBe (const kf::String& file)
{
    const auto f = kf::File::createFileWithoutCheckingPath (file);
    return f.existsAsFile() && f.hasFileExtension (".so");
}

std::vector<kf::plugins::Description> describe (const kf::String& file)
{
    std::vector<kf::plugins::Description> results;
    if (! mightBe (file)) return results;
    kf::plugins::Description asked;
    asked.fileOrIdentifier = file;
    auto instance = load (asked, 44100.0, 512);
    if (instance == nullptr || ! instance->isValid()) return results;
    instance->setUp (44100.0, 512);
    auto d = instance->describePlugin();
    if (instance->library->descriptorAt == nullptr) return results;
    for (int uid = 0;; ++uid)
    {
        auto* p = instance->library->descriptorAt ((unsigned long) uid);
        if (p == nullptr) break;
        d.uniqueId = d.deprecatedUid = uid;
        d.name = p->Name != nullptr ? kf::String (p->Name) : kf::String ("Unknown");
        bool known = false;
        for (auto& r : results) known = known || r.isDuplicateOf (d);
        if (! known) results.push_back (d);
    }
    return results;
}

bool needsRescanning (const kf::plugins::Description& d)
{
    return kf::File (d.fileOrIdentifier).getLastModificationTime() != d.lastFileModTime;
}

bool stillExists (const kf::plugins::Description& d) { return kf::File::createFileWithoutCheckingPath (d.fileOrIdentifier).exists(); }

std::vector<kf::String> findFiles()
{
    // The folders in LADSPA_PATH (split at each ':' or ';', trimmed, the empty left out),
    // then the usual ones not already among them.
    std::vector<kf::String> folders;
    kf::String part;
    const auto endPart = [&]
    {
        if (const auto t = part.trim(); t.isNotEmpty()) folders.push_back (t.unquoted());
        part = {};
    };
    for (auto c : kf::system::environment ("LADSPA_PATH").characters())
    {
        if (c == ':' || c == ';') endPart();
        else part += c;
    }
    endPart();
    for (const char* usual : { "~/.ladspa", "/usr/local/lib/ladspa", "/usr/lib/ladspa" })
    {
        bool there = false;
        for (auto& f : folders) there = there || pathOf (f) == pathOf (usual);
        if (! there) folders.push_back (usual);
    }
    std::vector<kf::String> out;
    for (auto& folder : folders) gather (out, pathOf (folder));
    return out;
}
} // namespace kal::ladspa
