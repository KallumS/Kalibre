#include "Lv2Host.h"
#include "Lv2World.h"
#include "Files.h"
#include "System.h"
#include "Clock.h"

extern "C"
{
#include "lv2/core/lv2.h"
#include "serd/serd/serd.h"
}
// The LV2 standard's own descriptions of itself (its .ttl files, as JUCE's hosting
// carries them): what plug-in kinds are called, which are kinds of which.
#include <juce_audio_processors_headless/format_types/juce_LV2Resources.h>

#include <climits>
#include <cstdlib>
#include <functional>
#include <memory>
#include <set>

namespace kal::lv2
{
namespace
{
using kf::String;
using kf::File;

String toString (const LilvNode* n) { return n != nullptr ? String (lilv_node_as_string (n)) : String(); }

struct Node
{
    LilvNode* node = nullptr;
    explicit Node (LilvNode* n) : node (n) {}
    Node (const Node&) = delete;
    ~Node() { if (node != nullptr) lilv_node_free (node); }
    const LilvNode* get() const { return node; }
};

// A file's path from a file: URI, as lilv reads it (JUCE's bundlePathFromUri).
File fileOfUri (const char* uri)
{
    char* path = lilv_file_uri_parse (uri, nullptr);
    File f (path != nullptr ? String (path) : String());
    lilv_free (path);
    return f;
}

kf::File expanded (String path)
{
    path = path.trim().unquoted();
    if (path.startsWith ("~"))
        path = File::getSpecialLocation (File::userHomeDirectory).getFullPathName() + path.substring (1);
    return File (path);
}

// JUCE's FileSearchPath: split at each ';', trimmed, the empty left out.
std::vector<String> pathsIn (const String& list)
{
    std::vector<String> out;
    String part;
    auto take = [&] { if (part.trim().isNotEmpty()) out.push_back (part.trim().unquoted()); part = {}; };
    for (auto c : list.characters())
    {
        if (c == ';') take();
        else part += c;
    }
    take();
    return out;
}

// LV2_PATH, then each system's usual folders not already there (JUCE's getDefaultLocationsToSearch).
std::vector<String> defaultLocations()
{
    auto all = pathsIn (kf::system::environment ("LV2_PATH").replace (":", ";"));
   #if JUCE_MAC
    const String usual = "~/Library/Audio/Plug-Ins/LV2;~/.lv2;/Library/Audio/Plug-Ins/LV2;/usr/local/lib/lv2;/usr/lib/lv2;";
   #else
    String usual = "~/.lv2;/usr/local/lib/lv2;/usr/lib/lv2";
    if (sizeof (void*) == 8 && (File ("/usr/lib64/lv2").exists() || File ("/usr/local/lib64/lv2").exists()))
        usual = "~/.lv2;/usr/local/lib64/lv2;/usr/lib64/lv2";
   #endif
    for (auto& p : pathsIn (usual))
    {
        bool there = false;
        for (auto& q : all) there = there || expanded (q) == expanded (p);
        if (! there) all.push_back (p);
    }
    return all;
}

bool hasUriScheme (const String& s)
{
    // A Windows drive letter and its colon is a scheme to serd too (JUCE's words).
    return ! File::isAbsolutePath (s) && serd_uri_string_has_scheme (reinterpret_cast<const uint8_t*> (s.toRawUTF8()));
}

//==============================================================================
// Lilv's world of everything LV2 it has read (JUCE's LV2PluginFormat's Pimpl): made
// once, every plug-in in the usual places loaded, then the standard's own descriptions.
class World
{
public:
    World() : world (lilv_world_new())
    {
        loadAllFromPaths (defaultLocations());
        folder = File::getSpecialLocation (File::tempDirectory)
                     .getChildFile ("kalibre_lv2_" + String ((int) kf::Time::now().toMilliseconds() & 0x7fffffff)
                                    + "_" + String ((int) std::rand()));
        if (folder.createDirectory().wasOk())
            for (const auto& bundle : juce::lv2::Bundle::getAllBundles())
            {
                const auto path = folder.getChildFile (String (bundle.name) + ".lv2");
                if (! path.createDirectory().wasOk()) continue;
                for (const auto& resource : bundle.contents)
                    path.getChildFile (resource.name).replaceWithText (resource.contents);
                Node uri (lilv_new_file_uri (world, nullptr, File::addTrailingSeparator (path.getFullPathName()).toRawUTF8()));
                lilv_world_load_bundle (world, uri.get());
            }
    }
    ~World()
    {
        folder.deleteRecursively();
        lilv_world_free (world);
    }

    // The folders holding bundles, found all the way down, given to lilv to load.
    void loadAllFromPaths (const std::vector<String>& paths)
    {
        std::set<String> found;   // sorted, as JUCE's std::set of Strings
        std::function<void (const File&)> search = [&] (const File& dir)
        {
            for (auto& f : dir.findChildFiles (File::findFilesAndDirectories, false))
            {
                if (mightBe (f.getFullPathName())) found.insert (f.getParentDirectory().getFullPathName());
                else if (f.isDirectory()) search (f);
            }
        };
        for (auto& p : paths) search (expanded (p));
        String joined;
        for (auto it = found.begin(); it != found.end(); ++it)
        {
            if (it != found.begin()) joined += LILV_PATH_SEP;
            joined += *it;
        }
        Node path (lilv_new_string (world, joined.toRawUTF8()));
        lilv_world_set_option (world, LILV_OPTION_LV2_PATH, path.get());
        lilv_world_load_all (world);
    }

    LilvWorld* get() const { return world; }
    const LilvPlugins* plugins() const { return lilv_world_get_all_plugins (world); }

    const LilvPlugin* byUri (const String& s) const
    {
        // A bundle's path made a URI makes sord complain on stderr (JUCE's words): only real URIs.
        if (! hasUriScheme (s)) return nullptr;
        Node uri (lilv_new_uri (world, s.toRawUTF8()));
        return uri.get() != nullptr ? lilv_plugins_get_by_uri (plugins(), uri.get()) : nullptr;
    }

    void loadBundle (const File& bundle)
    {
        Node uri (lilv_new_file_uri (world, nullptr, File::addTrailingSeparator (bundle.getFullPathName()).toRawUTF8()));
        lilv_world_load_bundle (world, uri.get());
    }

    std::vector<const LilvPlugin*> byBundle (const File& bundle) const
    {
        std::vector<const LilvPlugin*> out;
        LILV_FOREACH (plugins, i, plugins())
        {
            const auto* p = lilv_plugins_get (plugins(), i);
            if (fileOfUri (lilv_node_as_uri (lilv_plugin_get_bundle_uri (p))) == bundle) out.push_back (p);
        }
        return out;
    }

    kf::plugins::Description describe (const LilvPlugin* plugin) const
    {
        kf::plugins::Description d;
        if (plugin == nullptr) return d;
        const auto bundleFile = fileOfUri (lilv_node_as_uri (lilv_plugin_get_bundle_uri (plugin)));
        Node audio (lilv_new_uri (world, LV2_CORE__AudioPort)), in (lilv_new_uri (world, LV2_CORE__InputPort)),
             out (lilv_new_uri (world, LV2_CORE__OutputPort));
        LilvNode* name = lilv_plugin_get_name (plugin);
        d.name = d.descriptiveName = toString (name);
        lilv_node_free (name);
        d.lastFileModTime = bundleFile.getLastModificationTime();
        d.lastInfoUpdateTime = kf::Time::now().toMilliseconds();
        LilvNode* author = lilv_plugin_get_author_name (plugin);
        d.manufacturerName = toString (author);
        lilv_node_free (author);
        d.pluginFormatName = "LV2";
        d.numInputChannels = (int) lilv_plugin_get_num_ports_of_class (plugin, audio.get(), in.get(), nullptr);
        d.numOutputChannels = (int) lilv_plugin_get_num_ports_of_class (plugin, audio.get(), out.get(), nullptr);

        auto firstValue = [&] (const char* property)
        {
            Node predicate (lilv_new_uri (world, property));
            LilvNodes* values = lilv_plugin_get_value (plugin, predicate.get());
            String v;
            LILV_FOREACH (nodes, i, values) { v = toString (lilv_nodes_get (values, i)); break; }
            lilv_nodes_free (values);
            return v;
        };
        String version;
        for (auto& part : { firstValue (LV2_CORE__minorVersion), firstValue (LV2_CORE__microVersion) })
            if (part.isNotEmpty()) version += (version.isEmpty() ? "" : ".") + part;
        d.version = version;

        // An instrument when it or a kind it's a kind of is a generator (JUCE's test).
        const auto* kind = lilv_plugin_get_class (plugin);
        bool generator = false;
        Node generatorUri (lilv_new_uri (world, LV2_CORE__GeneratorPlugin));
        for (const auto* c = kind; c != nullptr;)
        {
            if (lilv_node_equals (lilv_plugin_class_get_uri (c), generatorUri.get())) generator = true;
            const auto* parent = lilv_plugin_class_get_parent_uri (c);
            c = parent != nullptr ? lilv_plugin_classes_get_by_uri (lilv_world_get_plugin_classes (world), parent) : nullptr;
        }
        d.category = kind != nullptr ? toString (lilv_plugin_class_get_label (kind)) : String();
        d.isInstrument = generator;
        // Its URI is the world's only one, so a hash of it is too (JUCE's words).
        d.fileOrIdentifier = toString (lilv_plugin_get_uri (plugin));
        d.uniqueId = d.deprecatedUid = (int) ((std::uint32_t) d.fileOrIdentifier.hashCode() % (std::uint32_t) INT_MAX);
        return d;
    }

private:
    LilvWorld* world = nullptr;
    File folder;
};

World& theWorld()
{
    static World w;
    return w;
}
} // namespace

bool mightBe (const kf::String& id) { return hasUriScheme (id) || id.endsWith (".lv2"); }

std::vector<kf::String> findFiles()
{
    auto& w = theWorld();
    w.loadAllFromPaths (defaultLocations());
    std::vector<kf::String> out;
    LILV_FOREACH (plugins, i, w.plugins())
        out.push_back (fileOfUri (lilv_node_as_uri (lilv_plugin_get_bundle_uri (lilv_plugins_get (w.plugins(), i)))).getFullPathName());
    return out;
}

std::vector<kf::plugins::Description> describe (const kf::String& id)
{
    auto& w = theWorld();
    std::vector<const LilvPlugin*> plugins;
    if (auto* p = w.byUri (id)) plugins.push_back (p);
    if (File::isAbsolutePath (id))
    {
        const File bundle { id };
        w.loadBundle (bundle);
        for (auto* p : w.byBundle (bundle)) plugins.push_back (p);
    }
    std::vector<kf::plugins::Description> out;
    for (auto* p : plugins)
        if (auto d = w.describe (p); d.fileOrIdentifier.isNotEmpty()) out.push_back (d);
    return out;
}

bool needsRescanning (const kf::plugins::Description&) { return true; }

// The same world for the plug-ins it opens (Lv2Instance.cpp).
LilvWorld* world::get() { return theWorld().get(); }
const LilvPlugin* world::byUri (const kf::String& uri) { return theWorld().byUri (uri); }
kf::plugins::Description world::describe (const LilvPlugin* p) { return theWorld().describe (p); }

bool stillExists (const kf::plugins::Description& d) { return theWorld().byUri (d.fileOrIdentifier) != nullptr; }
} // namespace kal::lv2
