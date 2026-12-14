// Kalibre's own LV2 hosting (stage 6, decision 0199 layer 4;
// docs/framework/lv2-host.md), held against JUCE's: Kalibre Test Plugin, built
// as an LV2 here and never installed, found and described both ways. JUCE's
// LV2 hosting is built on the Mac too, for these tests only.
#include "Check.h"
#include "Lv2Host.h"
#include "OwnPlugins.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdlib>

#if defined (KALIBRE_TEST_LV2) && JUCE_PLUGINHOST_LV2
using namespace kal;

namespace
{
// LV2_PATH as a test wants it while `run` runs; put back after.
template <typename Fn>
auto withLv2Path (const std::string& path, Fn&& run)
{
    const char* before = std::getenv ("LV2_PATH");
    const std::string kept = before != nullptr ? before : "";
    ::setenv ("LV2_PATH", path.c_str(), 1);
    auto result = run();
    if (before != nullptr) ::setenv ("LV2_PATH", kept.c_str(), 1); else ::unsetenv ("LV2_PATH");
    return result;
}

juce::String xmlOf (juce::PluginDescription d)
{
    d.lastInfoUpdateTime = {};
    return d.createXml()->toString();
}

const kf::String bundle = kf::File (KALIBRE_TEST_LV2).getFullPathName();
const std::string folder = kf::File (KALIBRE_TEST_LV2).getParentDirectory().getFullPathName().toStdString();
} // namespace

TEST ("own LV2 (0199, layer 4): Kalibre Test Plugin is found and described as JUCE's LV2 scan finds and describes it")
{
    // Found: its bundle, once for each plug-in in it, among every one in the usual places.
    const auto mine = withLv2Path (folder, [] { return lv2::findFiles(); });
    CHECK (std::find (mine.begin(), mine.end(), bundle) != mine.end());
    const auto theirs = withLv2Path (folder, []
    {
        juce::LV2PluginFormat format;
        return format.searchPathsForPlugins (format.getDefaultLocationsToSearch(), true, false);
    });
    std::vector<kf::String> theirsOwn;
    for (auto& f : theirs) theirsOwn.push_back (kf::String (f.toStdString()));
    CHECK_EQ (mine, theirsOwn);
    std::printf ("  %d found both ways\n", (int) mine.size());

    CHECK (lv2::mightBe (bundle));
    CHECK (lv2::mightBe ("urn:kalibre:testplugin"));
    CHECK (lv2::mightBe ("https://example.com/plugin"));
    CHECK (! lv2::mightBe ("/usr/lib/thing.so"));

    // Described from its bundle and from its URI, every field as JUCE's.
    for (const kf::String id : { bundle, kf::String ("urn:kalibre:testplugin") })
    {
        const auto own = withLv2Path (folder, [&] { return lv2::describe (id); });
        juce::OwnedArray<juce::PluginDescription> found;
        withLv2Path (folder, [&]
        {
            juce::LV2PluginFormat format;
            format.findAllTypesForFile (found, juce::String (id.toStdString()));
            return 0;
        });
        CHECK_EQ ((int) own.size(), found.size());
        CHECK_EQ ((int) own.size(), 1);
        for (int i = 0; i < juce::jmin ((int) own.size(), found.size()); ++i)
        {
            CHECK_EQ (xmlOf (toJuce (own[(size_t) i])), xmlOf (*found[i]));
            std::printf ("  %s\n", xmlOf (*found[i]).toRawUTF8());
        }
        if (! own.empty())
        {
            CHECK_EQ (own[0].fileOrIdentifier, kf::String ("urn:kalibre:testplugin"));
            CHECK_EQ (own[0].name, kf::String ("Kalibre Test Plugin"));
            CHECK_EQ (own[0].manufacturerName, kf::String ("Kalibre"));
            CHECK (lv2::stillExists (own[0]));
            CHECK (lv2::needsRescanning (own[0]));
        }
    }
    kf::plugins::Description gone;
    gone.fileOrIdentifier = "urn:kalibre:nothing-here";
    CHECK (! lv2::stillExists (gone));
    CHECK (lv2::describe ("urn:kalibre:nothing-here").empty());
}
#endif
