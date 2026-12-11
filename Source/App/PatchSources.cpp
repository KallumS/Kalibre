#include "PatchSources.h"
#include "Controller.h"
#include "KontaktLoad.h"
#include "Articulations.h"
#include "Players.h"

#if JUCE_MAC
 #include <sqlite3.h>
 #define KALIBRE_SQLITE 1
#elif JUCE_WINDOWS
 #include <winsqlite/winsqlite3.h>
 #define KALIBRE_SQLITE 1
#else
 #define KALIBRE_SQLITE 0
#endif

using namespace juce;

namespace kal::patchsources
{
using patches::Patch;
using patches::Player;

namespace
{
const String ellipsis = String::fromUTF8 ("\xe2\x80\xa6");
const String chevron = String::fromUTF8 (" \xe2\x80\xba ");

// Where players keep their own files: Application Support on the Mac (JUCE's folder for
// this is ~/Library there), AppData\Roaming on Windows.
File appData()
{
    const auto base = File::getSpecialLocation (File::userApplicationDataDirectory);
   #if JUCE_MAC
    return base.getChildFile ("Application Support");
   #else
    return base;
   #endif
}

#if JUCE_WINDOWS
// Kontakt keeps its database with Windows' per-computer application data (AppData\Local).
File localAppData() { return File::getSpecialLocation (File::windowsLocalAppData); }
#endif

#if KALIBRE_SQLITE
// A database read as it is, never written: "immutable" also leaves its journal alone.
struct Database
{
    sqlite3* db = nullptr;
    explicit Database (const File& f)
    {
        const auto uri = "file:" + URL::addEscapeChars (f.getFullPathName().replaceCharacter ('\\', '/'), false, false) + "?immutable=1";
        if (sqlite3_open_v2 (uri.toRawUTF8(), &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr) != SQLITE_OK)
        {
            sqlite3_close (db);
            db = nullptr;
        }
    }
    ~Database() { if (db) sqlite3_close (db); }

    // Each row's columns as text; false when the query couldn't be run.
    bool rows (const char* sql, const std::function<void (const std::vector<std::string>&)>& each, String& error) const
    {
        if (! db) { error = "couldn't be opened"; return false; }
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2 (db, sql, -1, &st, nullptr) != SQLITE_OK)
        {
            error = String::fromUTF8 (sqlite3_errmsg (db));
            return false;
        }
        const int n = sqlite3_column_count (st);
        std::vector<std::string> row ((size_t) n);
        int rc;
        while ((rc = sqlite3_step (st)) == SQLITE_ROW)
        {
            for (int i = 0; i < n; ++i)
            {
                const auto* t = sqlite3_column_text (st, i);
                row[(size_t) i] = t ? (const char*) t : "";
            }
            each (row);
        }
        sqlite3_finalize (st);
        if (rc != SQLITE_DONE) { error = String::fromUTF8 (sqlite3_errmsg (db)); return false; }
        return true;
    }
};
#endif

String readSine (std::vector<Patch>& out)
{
    const auto file = sineDatabase();
    if (! file.existsAsFile()) return "SINE Player: not installed.";
#if KALIBRE_SQLITE
    // Installed: a microphone position with its files (every one on the Mac seen was).
    const char* sql = "SELECT i.instrument_id, i.title, COALESCE(c.title, '') "
                      "FROM t_instrument i "
                      "LEFT JOIN t_collection c ON c.collection_key = i.instrument_collection "
                      "WHERE EXISTS (SELECT 1 FROM t_micPosition m WHERE m.micposition_instrument = i.instrument_key "
                      "AND m.filePath IS NOT NULL AND m.filePath <> '') "
                      "ORDER BY c.title, i.sortIdx, i.title";
    Database db (file);
    String error;
    size_t before = out.size();
    if (! db.rows (sql, [&] (const std::vector<std::string>& r)
        {
            Patch p;
            p.player = Player::Sine;
            p.sineId = r[0];
            p.name = r[1];
            p.library = r[2];   // the collection: "Berlin Symphonic Strings"
            out.push_back (std::move (p));
        }, error))
        return "SINE Player: its list couldn't be read (" + error + ").";
    return "SINE Player: " + String ((int) (out.size() - before)) + " instruments.";
#else
    return "SINE Player: not read on this system.";
#endif
}

String readKontakt (std::vector<Patch>& out)
{
    const auto file = kontaktDatabase();
    if (! file.existsAsFile()) return "Kontakt: not installed.";
#if KALIBRE_SQLITE
    // The maker as Kontakt's list names it (its "vendor", from the libraries' own details) when
    // the list has one; asked for without it when it hasn't (0185).
    auto sqlWith = [] (bool vendor)
    {
        return String ("SELECT s.name, s.file_name, COALESCE(c.alias, ''), COALESCE(b.entry1, ''), COALESCE(b.entry2, ''), COALESCE(b.entry3, '')")
             + (vendor ? ", COALESCE(s.vendor, '') " : " ")
             + "FROM k_sound_info s "
               "JOIN k_content_path c ON c.id = s.content_path_id "
               "LEFT JOIN k_bank_chain b ON b.id = s.bank_chain_id "
               "WHERE s.file_ext = 'nki' AND s.hidden_for = 0 ORDER BY s.name COLLATE NOCASE";
    };
    Database db (file);
    String error;
    size_t before = out.size();
    auto each = [&] (const std::vector<std::string>& r)
    {
        Patch p;
        p.player = Player::Kontakt;
        p.name = r[0];
        p.file = r[1];
        p.library = ! r[2].empty() ? r[2] : r[3];
        // The bank chain under the library's own name (entry1, usually the library again).
        std::string group;
        for (size_t i = 3; i < 6; ++i)
            if (! r[i].empty() && r[i] != p.library && r[i] != "Factory")
                group += (group.empty() ? "" : chevron.toStdString()) + r[i];
        p.group = group;
        if (r.size() > 6) p.developer = r[6];
        out.push_back (std::move (p));
    };
    if (! db.rows (sqlWith (true).toRawUTF8(), each, error))
    {
        out.resize (before);
        error.clear();
        if (! db.rows (sqlWith (false).toRawUTF8(), each, error))
            return "Kontakt: its list couldn't be read (" + error + ").";
    }
    return "Kontakt: " + String ((int) (out.size() - before)) + " instruments (.nki).";
#else
    return "Kontakt: not read on this system.";
#endif
}

// Engine's libraries: from its own list, contents.json, where it has one (0187); on a computer
// where it hasn't (untried on Windows), each "<Name> Library" folder holding an "instruments"
// folder and its "<Name>.content", looked for two folders down on each drive and in Music,
// Documents and Desktop: never through the whole home folder (Pictures holds the Photos
// library, and macOS asks about it).
Array<File> engineLibraries()
{
    Array<File> found;
    const auto list = engineList();
    if (list.existsAsFile())
    {
        for (auto& where : patches::engineLibraries (list.loadFileAsString().toStdString()))
            found.addIfNotAlreadyThere (File (String::fromUTF8 (where.c_str())));
        return found;
    }
#if JUCE_MAC
    return found;   // Engine isn't installed
#else
    Array<File> roots;
    File::findFileSystemRoots (roots);
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    for (auto* sub : { "Music", "Documents", "Desktop" }) roots.add (home.getChildFile (sub));

    auto consider = [&found] (const File& dir)
    {
        if (dir.getFileName().endsWith (" Library") && dir.getChildFile ("instruments").isDirectory()
            && ! dir.findChildFiles (File::findFiles, false, "*.content").isEmpty() && ! found.contains (dir))
            found.add (dir);
    };
    for (auto& root : roots)
    {
        if (! root.isDirectory()) continue;
        for (auto& a : root.findChildFiles (File::findDirectories, false))
        {
            consider (a);
            if (a.getFileName().startsWithChar ('.') || a.getFileName() == "Library") continue;
            for (auto& b : a.findChildFiles (File::findDirectories, false)) consider (b);
        }
    }
    return found;
#endif
}

String readEngine (std::vector<Patch>& out)
{
    const auto libraries = engineLibraries();
    size_t before = out.size();
    int read = 0;
    for (auto& lib : libraries)
    {
        const auto instruments = lib.getChildFile ("instruments");
        if (! instruments.isDirectory()) continue;   // on a drive not connected, or moved
        ++read;
        const auto name = lib.getFileName().endsWith (" Library") ? lib.getFileName().dropLastCharacters (String (" Library").length())
                                                                  : lib.getFileName();
        auto files = instruments.findChildFiles (File::findFiles, true, "*.epi");
        files.sort();
        for (auto& f : files)
        {
            Patch p;
            p.player = Player::Engine;
            p.name = f.getFileNameWithoutExtension().toStdString();
            p.library = name.toStdString();
            if (f.getParentDirectory() != instruments)
                p.group = f.getParentDirectory().getRelativePathFrom (instruments).replace ("/", chevron).replace ("\\", chevron).toStdString();
            p.file = f.getFullPathName().toStdString();
            out.push_back (std::move (p));
        }
    }
    if (libraries.isEmpty()) return engineList().existsAsFile() ? "Engine Player: no libraries in its list." : "Engine Player: not installed.";
    String said = "Engine Player: " + String ((int) (out.size() - before)) + " instruments in " + String (read)
                + (read == 1 ? " library." : " libraries.");
    if (read < libraries.size())
        said += " " + String (libraries.size() - read) + (libraries.size() - read == 1 ? " library in its list isn't there (on a drive not connected?)."
                                                                                       : " libraries in its list aren't there (on a drive not connected?).");
    return said;
}

// UVI's soundbanks: in UVI Portal's install folder (its settings' InstallFolder, the only
// value read there), and any "UVI" folder at the top of a drive or in Music.
String readUvi (std::vector<Patch>& out)
{
    Array<File> folders;
    if (auto xml = parseXML (appData().getChildFile ("UVI Portal/UVI Portal.settings")))
        for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
            if (v->getStringAttribute ("name") == "InstallFolder") folders.addIfNotAlreadyThere (File (v->getStringAttribute ("val")));
   #if JUCE_MAC
    for (auto& v : File ("/Volumes").findChildFiles (File::findDirectories, false))
        if (! v.getFileName().startsWith ("com.apple")) folders.addIfNotAlreadyThere (v.getChildFile ("UVI"));
   #else
    Array<File> roots;
    File::findFileSystemRoots (roots);
    for (auto& r : roots) folders.addIfNotAlreadyThere (r.getChildFile ("UVI"));
   #endif
    folders.addIfNotAlreadyThere (File::getSpecialLocation (File::userMusicDirectory).getChildFile ("UVI"));

    size_t before = out.size();
    StringArray seen;
    for (auto& folder : folders)
    {
        if (! folder.isDirectory()) continue;
        auto files = folder.findChildFiles (File::findFiles, false, "*.ufs");
        files.sort();
        for (auto& f : files)
        {
            if (! patches::uviPlayable (f.getFileName().toStdString()) || seen.contains (f.getFileName())) continue;
            seen.add (f.getFileName());   // one of each, wherever else a copy is
            Patch p;
            p.player = Player::Uvi;
            p.name = f.getFileNameWithoutExtension().toStdString();
            p.library = "Soundbank";
            p.file = f.getFullPathName().toStdString();
            out.push_back (std::move (p));
        }
    }
    if (out.size() == before) return "UVI: no soundbanks found.";
    return "UVI: " + String ((int) (out.size() - before)) + " soundbanks.";
}

// Falcon's XML out of its state, or empty.
String uviXmlOf (const std::string& component)
{
    unsigned size = 0;
    const auto z = patches::uviCompressed (component, size);
    if (z.empty() || size == 0 || size > (64u << 20)) return {};
    MemoryInputStream in (z.data(), z.size(), false);
    GZIPDecompressorInputStream unzip (&in, false, GZIPDecompressorInputStream::zlibFormat);
    MemoryBlock m;
    unzip.readIntoMemoryBlock (m, (ssize_t) size);
    return String::fromUTF8 ((const char*) m.getData(), (int) m.getSize());
}

std::string zlib (const std::string& text)
{
    MemoryOutputStream out;
    {
        GZIPCompressorOutputStream z (out, 9);   // zlib's own format, as Falcon writes
        z.write (text.data(), text.size());
    }
    return std::string ((const char*) out.getData(), out.getDataSize());
}

//==============================================================================
std::string readBytes (const File& f)
{
    MemoryBlock m;
    if (! f.loadFileAsData (m)) return {};
    return std::string ((const char*) m.getData(), m.getSize());
}

String base64 (const std::string& bytes)
{
    return MemoryBlock (bytes.data(), bytes.size()).toBase64Encoding();
}

// The player to add: by name, the VST3 first (the states written here are VST3's), the
// newest Kontakt.
std::optional<PluginDescription> playerPlugin (Controller& c, Player who)
{
    std::optional<PluginDescription> best;
    int bestScore = -1;
    for (auto& d : c.engine.plugins().known().getTypes())
    {
        const bool is = who == Player::Sine ? d.name.containsIgnoreCase ("SINE Player")
                      : who == Player::Engine ? (d.name.containsIgnoreCase ("Engine Player") || d.name.equalsIgnoreCase ("Engine 2"))
                      : who == Player::Uvi ? d.name.equalsIgnoreCase ("Falcon")
                      : d.name.containsIgnoreCase ("Kontakt") && d.isInstrument;
        if (! is) continue;
        int score = d.pluginFormatName == "VST3" ? 1000 : 0;
        if (who == Player::Kontakt) score += d.name.retainCharacters ("0123456789").getIntValue();
        if (score > bestScore) { bestScore = score; best = d; }
    }
    return best;
}

Id instrumentOn (Controller& c, Id track)
{
    if (const auto* t = c.project.track (track))
        for (auto& d : t->devices)
            if (d.role == DeviceRole::Instrument) return d.id;
    return 0;
}

// Another Engine state in the song, for the player's own settings (each key's, its own).
std::string engineSettingsFrom (Controller& c)
{
    for (auto& t : c.project.tracks)
        for (auto& d : t.devices)
            if (String (d.plugin.name).containsIgnoreCase ("Engine") && d.plugin.format == "VST3")
            {
                const auto own = players::vst3Component (players::fromJuceBase64 (c.engine.stateOf (d.id)));
                if (! patches::enginePatchPath (own).empty()) return own;
            }
    return {};
}

// The orchestral DAW's own SINE state for an instrument, when it's kept one (its SineCache).
File savedSineState (const std::string& id)
{
    const auto dir = appData().getChildFile ("Eclectic/SineCache");
    if (! dir.isDirectory()) return {};
    for (auto& f : dir.findChildFiles (File::findFiles, false, "*_" + String (id) + "_p0.sineblob")) return f;
    return {};
}

// After a patch is put in its player: its state read back until the player shows it took it.
class Check : private Timer
{
public:
    Check (Controller& c_, Patch p_, Id track_, Id device_, std::string path_, String map_)
        : c (c_), patch (std::move (p_)), track (track_), device (device_), path (std::move (path_)), map (std::move (map_)) { startTimer (500); }

private:
    Controller& c;
    Patch patch;
    Id track, device;
    std::string path;   // Engine's patch path
    String map;         // its linked articulation map, in words, for the message
    int tries = 0;

    String andMap() const { return map.isNotEmpty() ? "; its articulation map, " + map : String(); }
    bool triedSaved = false;

    void finish();

    void timerCallback() override
    {
        if (! c.engine.instance (device)) return finish();
        const auto own = players::vst3Component (players::fromJuceBase64 (c.engine.stateOf (device)));
        if (patch.player == Player::Sine)
        {
            for (auto& in : players::sineInstruments (own))
                if (in.id == patch.sineId && ! in.articulations.empty())
                {
                    c.say ("SINE Player loaded " + String (patch.name) + " (" + String ((int) in.articulations.size()) + " articulations"
                           + (triedSaved ? ", from a saved state found on this computer" : "") + ")" + andMap() + ".");
                    c.followSine (true, track);   // the track's articulation map (0182)
                    return finish();
                }
        }
        else if (patch.player == Player::Engine && patches::enginePatchPath (own) == path && ++tries >= 2)
        {
            c.say ("Engine Player loaded " + String (patch.name) + andMap() + ".");
            return finish();
        }
        else if (patch.player == Player::Uvi)
        {
            // Loaded: the program's path as written, and its layers read from the soundbank.
            const auto xml = uviXmlOf (own);
            if (xml.contains ("ProgramPath=\"" + String (patches::uviPresetPath (patch.name)).replace ("&", "&amp;") + "\"")
                && xml.contains ("<Layer ") && ++tries >= 2)
            {
                c.say ("Falcon loaded " + String (patch.name) + andMap() + ".");
                return finish();
            }
        }
        if (++tries < 20) return;   // ten seconds

        // SINE didn't show it: the orchestral DAW's own saved state for it, when there is one.
        if (patch.player == Player::Sine && ! triedSaved)
            if (const auto blob = savedSineState (patch.sineId); blob.existsAsFile())
            {
                triedSaved = true;
                tries = 0;
                const auto state = players::wrapVst3Component (readBytes (blob));
                if (auto* inst = c.engine.instance (device)) inst->setStateInformation (state.data(), (int) state.size());
                return;
            }
        if (patch.player == Player::Uvi)
        {
            // No preset of the soundbank's own name: Falcon's browser is opened at its presets.
            c.say ("Falcon has " + String (patch.name).quoted() + " ready but no preset of that name in it. Open Falcon: "
                   "its browser shows the soundbank's presets; double-click one.", true);
            return finish();
        }
        c.say (String (patches::playerName (patch.player)) + " didn't show " + String (patch.name).quoted()
               + " within ten seconds. Open it to look; choose the patch there if it isn't loaded.", true);
        finish();
    }
};

std::vector<std::unique_ptr<Check>> checks;

void Check::finish()
{
    stopTimer();
    MessageManager::callAsync ([this]
    {
        checks.erase (std::remove_if (checks.begin(), checks.end(), [this] (auto& p) { return p.get() == this; }), checks.end());
    });
}
} // namespace

//==============================================================================
File sineDatabase()
{
    return appData().getChildFile ("Orchestral Tools/SINE Player/SINELibrary.db");
}

File engineList()
{
#if JUCE_MAC
    const auto prefs = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Preferences");
#else
    const auto prefs = appData();   // untried: where Engine keeps it on Windows is a guess
#endif
    return prefs.getChildFile ("Engine Audio/Engine Player/contents.json");
}

File kontaktDatabase()
{
#if JUCE_WINDOWS
    const auto ni = localAppData().getChildFile ("Native Instruments");
#else
    const auto ni = appData().getChildFile ("Native Instruments");
#endif
    for (auto* version : { "Kontakt 9", "Kontakt 8", "Kontakt 7" })
        if (auto f = ni.getChildFile (version).getChildFile ("komplete.db3"); f.existsAsFile()) return f;
    return ni.getChildFile ("Kontakt 8/komplete.db3");
}

// A folder of Art Conductor's Cubase maps, as it unpacks ("Art Conductor Cubase"), in the usual
// places: one with "Cubase" in its name first (Art Conductor's other folders hold Kontakt
// snapshots and presets), and only one holding expression maps.
File artConductorFolder()
{
    Array<File> found;
    for (auto where : { File::userHomeDirectory, File::userDocumentsDirectory, File::userMusicDirectory })
    {
        const auto base = File::getSpecialLocation (where);
        for (auto* sub : { "Downloads", "" })
        {
            const auto dir = String (sub).isEmpty() ? base : base.getChildFile (sub);
            if (dir.isDirectory())
                for (auto& f : dir.findChildFiles (File::findDirectories, false, "*Art Conductor*")) found.addIfNotAlreadyThere (f);
        }
    }
    std::stable_sort (found.begin(), found.end(), [] (const File& a, const File& b)
                      { return a.getFileName().containsIgnoreCase ("Cubase") && ! b.getFileName().containsIgnoreCase ("Cubase"); });
    for (auto& f : found)
        for (const auto& entry : RangedDirectoryIterator (f, true, "*.expressionmap", File::findFiles))
        {
            ignoreUnused (entry);
            return f;
        }
    return {};
}

Found scan (const std::vector<std::string>& mapFolders)
{
    Found f;
    f.said.add (readSine (f.patches));
    f.said.add (readKontakt (f.patches));
    f.said.add (readEngine (f.patches));
    f.said.add (readUvi (f.patches));
    patches::sort (f.patches);
    for (auto& p : f.patches) p.developer = patches::developerOf (p);   // who made each (0185)

    // The maps: their files' names and folders only; a map is read when it's used.
    std::vector<String> folders;
    for (auto& m : mapFolders) folders.push_back (String (m));
    if (folders.empty())
        if (const auto found = artConductorFolder(); found.isDirectory())
        {
            folders.push_back (found.getFullPathName());
            f.mapsFolderFound = found.getFullPathName();
        }
    std::vector<patchmaps::MapFile> files;
    for (auto& folder : folders)
    {
        const File root (folder);
        if (! root.isDirectory()) continue;
        for (const auto& entry : RangedDirectoryIterator (root, true, "*.expressionmap", File::findFiles))
        {
            const auto& file = entry.getFile();
            files.push_back ({ file.getFullPathName().toStdString(), file.getFileNameWithoutExtension().toStdString(),
                               file.getParentDirectory().getRelativePathFrom (root).replaceCharacter ('\\', '/').toStdString() });
        }
    }
    if (! folders.empty())
        f.said.add ("Articulation maps: " + String ((int) files.size()) + " in " + String ((int) folders.size())
                    + (folders.size() == 1 ? " folder." : " folders."));
    f.maps = patchmaps::index (std::move (files));
    return f;
}

File linksFile (const Controller& c)
{
    return c.engine.plugins().listFile().getParentDirectory().getChildFile ("Patch Maps.json");
}

patchmaps::Links loadLinks (const Controller& c)
{
    return patchmaps::load (linksFile (c).loadFileAsString().toStdString());
}

void saveLinks (const Controller& c, const patchmaps::Links& links)
{
    linksFile (c).replaceWithText (String::fromUTF8 (patchmaps::save (links).c_str()));
}

File keptFile (const Controller& c)
{
    return c.engine.plugins().listFile().getParentDirectory().getChildFile ("Patches.json");
}

std::optional<Found> loadKept (const Controller& c, const std::vector<std::string>& mapFolders)
{
    const auto kept = patchmaps::loadKept (keptFile (c).loadFileAsString().toStdString());
    if (! kept || kept->mapFolders != mapFolders) return std::nullopt;   // the maps folders changed since: read again
    Found f;
    f.patches = kept->patches;
    for (auto& line : kept->said) f.said.add (String::fromUTF8 (line.c_str()));
    f.maps = patchmaps::index (kept->maps);
    return f;
}

void keep (const Controller& c, const Found& f, const std::vector<std::string>& mapFolders)
{
    patchmaps::Kept k;
    k.patches = f.patches;
    k.maps = f.maps.maps;
    for (auto& line : f.said) k.said.push_back (line.toStdString());
    k.mapFolders = mapFolders;
    keptFile (c).replaceWithText (String::fromUTF8 (patchmaps::saveKept (k).c_str()));
}

std::optional<ArticulationMap> readMap (const File& file)
{
    if (! file.existsAsFile()) return std::nullopt;
    auto read = articulations::import (file.loadFileAsString().toStdString(), file.getFileName().toStdString());
    if (read.maps.empty()) return std::nullopt;
    return read.maps.front();
}

void addOnNewTrack (Controller& c, const Patch& patch)
{
    const auto plugin = playerPlugin (c, patch.player);
    const String player = patches::playerName (patch.player);
    if (! plugin) return c.say (player + " isn't among the plug-ins found. Scan for plug-ins in the Plug-ins tab.", true);
    const bool vst3 = plugin->pluginFormatName == "VST3";
    const File file (String (patch.file));

    std::string state, enginePath;
    switch (patch.player)
    {
        case Player::Sine:
            if (! vst3) return c.say ("Kalibre writes SINE Player's settings for its VST3, which isn't among the plug-ins found.", true);
            state = base64 (players::wrapVst3Component (patches::sineState (patch.sineId, patch.name))).toStdString();
            break;
        case Player::Engine:
        {
            if (! vst3) return c.say ("Kalibre writes Engine Player's settings for its VST3, which isn't among the plug-ins found.", true);
            const auto epi = readBytes (file);
            const auto library = patches::engineLibraryId (epi);
            if (library.empty()) return c.say (file.getFileName() + " isn't an Engine instrument Kalibre can read.", true);
            // Its path as Engine names it: the library's id, then where it is in the library.
            auto lib = file.getParentDirectory();
            while (lib.getFileName() != "instruments" && lib.getParentDirectory() != lib) lib = lib.getParentDirectory();
            enginePath = library + "/instruments/" + file.getRelativePathFrom (lib).replaceCharacter ('\\', '/').toStdString();
            state = base64 (players::wrapVst3Component (patches::engineState (epi, enginePath, engineSettingsFrom (c)))).toStdString();
            break;
        }
        case Player::Uvi:
        {
            if (! vst3) return c.say ("Kalibre writes Falcon's settings for its VST3, which isn't among the plug-ins found.", true);
            if (! file.existsAsFile()) return c.say (file.getFileName() + " isn't there any more.", true);
            const auto xml = patches::uviXml (patch.name, patch.file);
            state = base64 (players::wrapVst3Component (patches::uviState (xml, zlib (xml)))).toStdString();
            break;
        }
        case Player::Kontakt:
        {
            if (! file.existsAsFile()) return c.say (file.getFileName() + " isn't there any more.", true);
            if (kontakt::busy()) return c.say ("An .nki is still loading. Wait for it to finish.", true);
            // Loaded before (by the drop): its kept state, at once.
            const auto kept = kontakt::keptStateFor (c.engine.plugins().listFile().getParentDirectory().getChildFile ("Kontakt States"),
                                                     file, plugin->pluginFormatName);
            if (kept.existsAsFile()) state = base64 (readBytes (kept)).toStdString();
            break;
        }
    }

    // Its articulation map, when it's linked to one (0184): on the track in the same undo step.
    std::function<void (Project&, Id)> also;
    String mapSaid;
    const auto links = loadLinks (c);
    if (auto it = links.maps.find (patchmaps::keyOf (patch)); it != links.maps.end())
    {
        const File mapFile (String (it->second));
        if (const auto map = readMap (mapFile))
        {
            mapSaid = String (map->name);
            also = [map = *map] (Project& p, Id t) { patchmaps::putOn (p, t, map); };
        }
        else c.say ("The articulation map linked to " + String (patch.name) + " (" + mapFile.getFileName() + ") couldn't be read.", true);
    }

    const auto track = c.addPluginOnNewTrack (*plugin, String (patch.name), state, also);
    if (track != 0 && mapSaid.isNotEmpty())
        if (const auto* t = c.project.track (track))
            if (const auto* m = c.project.articulationMap (t->articulationMap))
                mapSaid = String (m->name) + (t->articulateByLength ? ", By Length on" : "");
    const auto device = instrumentOn (c, track);
    if (track == 0 || device == 0 || ! c.engine.instance (device)) return;
    if (patch.player == Player::Kontakt)
    {
        if (state.empty()) kontakt::load (c, track, file, kontakt::Way::Drop);
        else c.say ("Kontakt loaded " + String (patch.name) + " (as it was loaded before)"
                    + (mapSaid.isNotEmpty() ? "; its articulation map, " + mapSaid : String()) + ".");
        return;
    }
    c.say ("Loading " + String (patch.name) + " into " + player + ellipsis, false, false, false);
    checks.push_back (std::make_unique<Check> (c, patch, track, device, enginePath, mapSaid));
}

} // namespace kal::patchsources
