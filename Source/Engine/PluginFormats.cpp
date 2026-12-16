#include "PluginFormats.h"

#include "BuiltFor.h"
#include "AuHost.h"
#include "ClapFormat.h"
#include "LadspaHost.h"
#include "Lv2Host.h"
#include "OwnPlugins.h"
#include "Vst3Host.h"

namespace kal
{

// As JUCE's AudioPluginFormat::getNameOfPluginFromIdentifier for a file: what it's called.
kf::String PluginFormat::nameOf (const kf::String& id)
{
    return kf::File::isAbsolutePath (id) ? kf::File (id).getFileNameWithoutExtension() : id;
}

namespace
{
#if KF_MAC
struct AudioUnits final : PluginFormat
{
    kf::String getName() const override { return "AudioUnit"; }
    std::vector<kf::String> findAll() override { return au::findIdentifiers (false); }
    std::vector<kf::plugins::Description> describe (const kf::String& id) override { return au::describe (id); }
    bool needsRescanning (const kf::plugins::Description& d) override { return au::needsRescanning (d); }
    bool stillExists (const kf::plugins::Description& d) override { return au::stillExists (d); }
    kf::String nameOf (const kf::String& id) override { return au::nameOf (id); }
    std::unique_ptr<juce::AudioPluginInstance> create (const kf::plugins::Description& d, double rate, int block, kf::String& error) override
    {
        juce::String why;
        auto made = au::create (toJuce (d), rate, block, why);
        error = own (why);
        return made;
    }
};
#endif

struct Vst3 final : PluginFormat
{
    kf::String getName() const override { return "VST3"; }
    std::vector<kf::String> findAll() override { return vst3::findFiles(); }
    std::vector<kf::plugins::Description> describe (const kf::String& id) override { return vst3::describe (id); }
    bool needsRescanning (const kf::plugins::Description& d) override { return vst3::needsRescanning (d); }
    bool stillExists (const kf::plugins::Description& d) override { return vst3::stillExists (d); }
    std::unique_ptr<juce::AudioPluginInstance> create (const kf::plugins::Description& d, double rate, int block, kf::String& error) override
    {
        juce::String why;
        auto made = vst3::create (toJuce (d), rate, block, why);
        error = own (why);
        return made;
    }
};

#if KF_LINUX
struct Ladspa final : PluginFormat
{
    kf::String getName() const override { return "LADSPA"; }
    std::vector<kf::String> findAll() override { return ladspa::findFiles(); }
    std::vector<kf::plugins::Description> describe (const kf::String& id) override { return ladspa::describe (id); }
    bool needsRescanning (const kf::plugins::Description& d) override { return ladspa::needsRescanning (d); }
    bool stillExists (const kf::plugins::Description& d) override { return ladspa::stillExists (d); }
    kf::String nameOf (const kf::String& id) override { return id; }   // as the manager named them
    std::unique_ptr<juce::AudioPluginInstance> create (const kf::plugins::Description& d, double rate, int block, kf::String& error) override
    {
        return ladspa::create (d, rate, block, error);
    }
};

struct Lv2 final : PluginFormat
{
    explicit Lv2 (std::shared_ptr<lv2::World>& w) : world (w) {}
    std::shared_ptr<lv2::World>& world;
    kf::String getName() const override { return "LV2"; }
    std::vector<kf::String> findAll() override { return world != nullptr ? lv2::findFiles (*world) : std::vector<kf::String> {}; }
    std::vector<kf::plugins::Description> describe (const kf::String& id) override
    {
        return world != nullptr ? lv2::describe (*world, id) : std::vector<kf::plugins::Description> {};
    }
    bool needsRescanning (const kf::plugins::Description& d) override { return lv2::needsRescanning (d); }
    bool stillExists (const kf::plugins::Description& d) override { return world != nullptr && lv2::stillExists (*world, d); }
    kf::String nameOf (const kf::String& id) override { return id; }
    std::unique_ptr<juce::AudioPluginInstance> create (const kf::plugins::Description& d, double rate, int block, kf::String& error) override
    {
        if (world == nullptr) world = lv2::newWorld();
        return lv2::create (world, d, rate, block, error);
    }
};
#endif

struct Clap final : PluginFormat
{
    kf::String getName() const override { return "CLAP"; }
    std::vector<kf::String> findAll() override { return clap::findFiles(); }
    std::vector<kf::plugins::Description> describe (const kf::String& id) override { return clap::describe (id); }
    bool stillExists (const kf::plugins::Description& d) override { return clap::stillExists (d); }
    std::unique_ptr<juce::AudioPluginInstance> create (const kf::plugins::Description& d, double rate, int block, kf::String& error) override
    {
        return clap::create (d, rate, block, error);
    }
};
} // namespace

PluginFormats makePluginFormats (std::shared_ptr<lv2::World>& lv2World)
{
    PluginFormats formats;
   #if KF_MAC
    formats.push_back (std::make_unique<AudioUnits>());
   #endif
    formats.push_back (std::make_unique<Vst3>());
   #if KF_LINUX
    formats.push_back (std::make_unique<Ladspa>());
    formats.push_back (std::make_unique<Lv2> (lv2World));
   #else
    (void) lv2World;
   #endif
    formats.push_back (std::make_unique<Clap>());
    return formats;
}

PluginFormat* findFormat (const PluginFormats& formats, const kf::String& name)
{
    for (auto& f : formats)
        if (f->getName() == name) return f.get();
    return nullptr;
}

} // namespace kal
