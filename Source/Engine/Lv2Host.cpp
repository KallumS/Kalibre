#include "Lv2Host.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Lv2World.h"
#include "Files.h"
#include "System.h"
#include "Clock.h"

extern "C"
{
#include "lv2/core/lv2.h"
#include "serd/serd/serd.h"
}
// The LV2 standard's own descriptions of itself (its .ttl files, built in): what
// plug-in kinds are called, and which are kinds of which.
#include "Lv2Bundles.h"

#include <climits>
#include <cstdlib>
#include <functional>
#include <memory>
#include <set>

namespace kal::lv2
{
namespace
{

kf::String textOf (const LilvNode* n) { return n != nullptr ? kf::String (lilv_node_as_string (n)) : kf::String(); }

// A node lilv made, freed when this goes.
class Held
{
public:
    explicit Held (LilvNode* n) : made (n) {}
    Held (const Held&) = delete;
    ~Held() { if (made != nullptr) lilv_node_free (made); }
    const LilvNode* get() const { return made; }

private:
    LilvNode* made = nullptr;
};

// The file a file: URI names, as lilv reads it.
kf::File fileAt (const char* uri)
{
    char* path = lilv_file_uri_parse (uri, nullptr);
    kf::File f (path != nullptr ? kf::String (path) : kf::String());
    lilv_free (path);
    return f;
}

kf::File pathOf (kf::String path)
{
    path = path.trim().unquoted();
    if (path.startsWith ("~"))
        path = kf::File::getSpecialLocation (kf::File::userHomeDirectory).getFullPathName() + path.substring (1);
    return kf::File (path);
}

// The folders in a list: split at each ';' (and, if asked, each ':'), trimmed, the
// empty left out.
std::vector<kf::String> foldersIn (const kf::String& list, bool colonsToo)
{
    std::vector<kf::String> out;
    kf::String part;
    const auto endPart = [&]
    {
        if (const auto t = part.trim(); t.isNotEmpty()) out.push_back (t.unquoted());
        part = {};
    };
    for (auto c : list.characters())
    {
        if (c == ';' || (colonsToo && c == ':')) endPart();
        else part += c;
    }
    endPart();
    return out;
}

// LV2_PATH's folders, then each system's usual ones not already among them.
std::vector<kf::String> foldersToSearch()
{
    auto all = foldersIn (kf::system::environment ("LV2_PATH"), true);
   #if KF_MAC
    const kf::String usual = "~/Library/Audio/Plug-Ins/LV2;~/.lv2;/Library/Audio/Plug-Ins/LV2;/usr/local/lib/lv2;/usr/lib/lv2;";
   #else
    // 64-bit Linux may keep them in lib64 instead.
    const bool lib64 = sizeof (void*) == 8 && (kf::File ("/usr/lib64/lv2").exists() || kf::File ("/usr/local/lib64/lv2").exists());
    const kf::String usual = lib64 ? "~/.lv2;/usr/local/lib64/lv2;/usr/lib64/lv2" : "~/.lv2;/usr/local/lib/lv2;/usr/lib/lv2";
   #endif
    for (auto& p : foldersIn (usual, false))
    {
        bool there = false;
        for (auto& q : all) there = there || pathOf (q) == pathOf (p);
        if (! there) all.push_back (p);
    }
    return all;
}

bool isUri (const kf::String& s)
{
    // An absolute path isn't, though to serd a Windows drive letter and its colon look like a scheme.
    return ! kf::File::isAbsolutePath (s) && serd_uri_string_has_scheme (reinterpret_cast<const uint8_t*> (s.toRawUTF8()));
}

} // namespace

//==============================================================================
// Every plug-in in the usual places loaded as the world is made, then the standard's own
// descriptions, written to a folder of their own (gone with the world) and loaded.
World::World() : world (lilv_world_new())
{
    loadAllFromPaths (foldersToSearch());
    standards = kf::File::getSpecialLocation (kf::File::tempDirectory)
                 .getChildFile ("kalibre_lv2_" + kf::String ((int) kf::Time::now().toMilliseconds() & 0x7fffffff)
                                + "_" + kf::String ((int) std::rand()));
    if (standards.createDirectory().wasOk())
        for (const auto& bundle : lv2bundles::all())
        {
            const auto path = standards.getChildFile (kf::String (bundle.name) + ".lv2");
            if (! path.createDirectory().wasOk()) continue;
            for (const auto& resource : bundle.contents)
                path.getChildFile (resource.name).replaceWithText (resource.contents);
            Held uri (lilv_new_file_uri (world, nullptr, kf::File::addTrailingSeparator (path.getFullPathName()).toRawUTF8()));
            lilv_world_load_bundle (world, uri.get());
        }
}

World::~World()
{
    standards.deleteRecursively();
    lilv_world_free (world);
}

void World::loadAllFromPaths (const std::vector<kf::String>& paths)
{
    std::set<kf::String> found;   // each folder once, in order
    std::function<void (const kf::File&)> gather = [&] (const kf::File& dir)
    {
        for (auto& f : dir.findChildFiles (kf::File::findFilesAndDirectories, false))
        {
            if (mightBe (f.getFullPathName())) found.insert (f.getParentDirectory().getFullPathName());
            else if (f.isDirectory()) gather (f);
        }
    };
    for (auto& p : paths) gather (pathOf (p));
    kf::String joined;
    for (auto it = found.begin(); it != found.end(); ++it)
    {
        if (it != found.begin()) joined += LILV_PATH_SEP;
        joined += *it;
    }
    Held path (lilv_new_string (world, joined.toRawUTF8()));
    lilv_world_set_option (world, LILV_OPTION_LV2_PATH, path.get());
    lilv_world_load_all (world);
}

const LilvPlugin* World::byUri (const kf::String& s) const
{
    // Only a real URI: a bundle's path made one would have sord complain on stderr.
    if (! isUri (s)) return nullptr;
    Held uri (lilv_new_uri (world, s.toRawUTF8()));
    return uri.get() != nullptr ? lilv_plugins_get_by_uri (plugins(), uri.get()) : nullptr;
}

void World::loadBundle (const kf::File& bundle)
{
    Held uri (lilv_new_file_uri (world, nullptr, kf::File::addTrailingSeparator (bundle.getFullPathName()).toRawUTF8()));
    lilv_world_load_bundle (world, uri.get());
}

std::vector<const LilvPlugin*> World::byBundle (const kf::File& bundle) const
{
    std::vector<const LilvPlugin*> out;
    LILV_FOREACH (plugins, i, plugins())
    {
        const auto* p = lilv_plugins_get (plugins(), i);
        if (fileAt (lilv_node_as_uri (lilv_plugin_get_bundle_uri (p))) == bundle) out.push_back (p);
    }
    return out;
}

kf::plugins::Description World::describe (const LilvPlugin* plugin) const
{
    kf::plugins::Description d;
    if (plugin == nullptr) return d;
    const auto bundleFile = fileAt (lilv_node_as_uri (lilv_plugin_get_bundle_uri (plugin)));
    Held audio (lilv_new_uri (world, LV2_CORE__AudioPort)), in (lilv_new_uri (world, LV2_CORE__InputPort)),
         out (lilv_new_uri (world, LV2_CORE__OutputPort));
    LilvNode* name = lilv_plugin_get_name (plugin);
    d.name = d.descriptiveName = textOf (name);
    lilv_node_free (name);
    d.lastFileModTime = bundleFile.getLastModificationTime();
    d.lastInfoUpdateTime = kf::Time::now().toMilliseconds();
    LilvNode* author = lilv_plugin_get_author_name (plugin);
    d.manufacturerName = textOf (author);
    lilv_node_free (author);
    d.pluginFormatName = "LV2";
    d.numInputChannels = (int) lilv_plugin_get_num_ports_of_class (plugin, audio.get(), in.get(), nullptr);
    d.numOutputChannels = (int) lilv_plugin_get_num_ports_of_class (plugin, audio.get(), out.get(), nullptr);

    auto firstValue = [&] (const char* property)
    {
        Held predicate (lilv_new_uri (world, property));
        LilvNodes* values = lilv_plugin_get_value (plugin, predicate.get());
        kf::String v;
        LILV_FOREACH (nodes, i, values) { v = textOf (lilv_nodes_get (values, i)); break; }
        lilv_nodes_free (values);
        return v;
    };
    kf::String version;
    for (auto& part : { firstValue (LV2_CORE__minorVersion), firstValue (LV2_CORE__microVersion) })
        if (part.isNotEmpty()) version += (version.isEmpty() ? "" : ".") + part;
    d.version = version;

    // An instrument when its kind, or a kind that's a kind of, is a generator.
    const auto* kind = lilv_plugin_get_class (plugin);
    bool generator = false;
    Held generatorUri (lilv_new_uri (world, LV2_CORE__GeneratorPlugin));
    for (const auto* c = kind; c != nullptr;)
    {
        if (lilv_node_equals (lilv_plugin_class_get_uri (c), generatorUri.get())) generator = true;
        const auto* parent = lilv_plugin_class_get_parent_uri (c);
        c = parent != nullptr ? lilv_plugin_classes_get_by_uri (lilv_world_get_plugin_classes (world), parent) : nullptr;
    }
    d.category = kind != nullptr ? textOf (lilv_plugin_class_get_label (kind)) : kf::String();
    d.isInstrument = generator;
    // Its URI is the only one of its name, so its number is a hash of it.
    d.fileOrIdentifier = textOf (lilv_plugin_get_uri (plugin));
    d.uniqueId = d.deprecatedUid = (int) ((std::uint32_t) d.fileOrIdentifier.hashCode() % (std::uint32_t) INT_MAX);
    return d;
}

std::shared_ptr<World> newWorld() { return std::make_shared<World>(); }

bool mightBe (const kf::String& id) { return isUri (id) || id.endsWith (".lv2"); }

std::vector<kf::String> findFiles (World& w)
{
    w.loadAllFromPaths (foldersToSearch());
    std::vector<kf::String> out;
    LILV_FOREACH (plugins, i, w.plugins())
        out.push_back (fileAt (lilv_node_as_uri (lilv_plugin_get_bundle_uri (lilv_plugins_get (w.plugins(), i)))).getFullPathName());
    return out;
}

std::vector<kf::plugins::Description> describe (World& w, const kf::String& id)
{
    std::vector<const LilvPlugin*> plugins;
    if (auto* p = w.byUri (id)) plugins.push_back (p);
    if (kf::File::isAbsolutePath (id))
    {
        const kf::File bundle { id };
        w.loadBundle (bundle);
        for (auto* p : w.byBundle (bundle)) plugins.push_back (p);
    }
    std::vector<kf::plugins::Description> out;
    for (auto* p : plugins)
        if (auto d = w.describe (p); d.fileOrIdentifier.isNotEmpty()) out.push_back (d);
    return out;
}

bool needsRescanning (const kf::plugins::Description&) { return true; }

bool stillExists (World& w, const kf::plugins::Description& d) { return w.byUri (d.fileOrIdentifier) != nullptr; }
} // namespace kal::lv2
