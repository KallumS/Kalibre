#include <algorithm>
#include "PatchSources.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnTypes.h"
#include "Base64.h"
#include "Url.h"
#include "Zip.h"
#include <map>
#include <set>
#include "Controller.h"
#include "KontaktLoad.h"
#include "Articulations.h"
#include "Players.h"

#if KF_MAC
 #include <sqlite3.h>
 #define KALIBRE_SQLITE 1
#elif KF_WINDOWS
 #include <winsqlite/winsqlite3.h>
 #define KALIBRE_SQLITE 1
#else
 #define KALIBRE_SQLITE 0
#endif


namespace kal::patchsources
{
using patches::Patch;
using patches::Player;

namespace
{
// Added unless it's there already (JUCE's Array::addIfNotAlreadyThere).
void addOnce (std::vector<kf::File>& list, const kf::File& f)
{
    if (std::find (list.begin(), list.end(), f) == list.end()) list.push_back (f);
}

const kf::String ellipsis = kf::String::fromUTF8 ("\xe2\x80\xa6");
const kf::String chevron = kf::String::fromUTF8 (" \xe2\x80\xba ");

// Where players keep their own files: Application Support on the Mac (JUCE's folder for
// this is ~/Library there), AppData\Roaming on Windows.
kf::File appData()
{
    const auto base = kf::File::getSpecialLocation (kf::File::userApplicationDataDirectory);
   #if KF_MAC
    return base.getChildFile ("Application Support");
   #else
    return base;
   #endif
}

#if KF_WINDOWS
// Kontakt keeps its database with Windows' per-computer application data (AppData\Local).
kf::File localAppData() { return kf::File::getSpecialLocation (kf::File::windowsLocalAppData); }
#endif

#if KALIBRE_SQLITE
// A database read as it is, never written: "immutable" also leaves its journal alone.
struct Database
{
    sqlite3* db = nullptr;
    explicit Database (const kf::File& f)
    {
        const auto uri = "file:" + kf::URL::addEscapeChars (f.getFullPathName().replaceCharacter ('\\', '/'), false, false) + "?immutable=1";
        if (sqlite3_open_v2 (uri.toRawUTF8(), &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI, nullptr) != SQLITE_OK)
        {
            sqlite3_close (db);
            db = nullptr;
        }
    }
    ~Database() { if (db) sqlite3_close (db); }

    // Each row's columns as text; false when the query couldn't be run.
    bool rows (const char* sql, const std::function<void (const std::vector<std::string>&)>& each, kf::String& error) const
    {
        if (! db) { error = "couldn't be opened"; return false; }
        sqlite3_stmt* st = nullptr;
        if (sqlite3_prepare_v2 (db, sql, -1, &st, nullptr) != SQLITE_OK)
        {
            error = kf::String::fromUTF8 (sqlite3_errmsg (db));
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
        if (rc != SQLITE_DONE) { error = kf::String::fromUTF8 (sqlite3_errmsg (db)); return false; }
        return true;
    }
};
#endif

kf::String readSine (std::vector<Patch>& out)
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
    kf::String error;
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
    return "SINE Player: " + kf::String ((int) (out.size() - before)) + " instruments.";
#else
    return "SINE Player: not read on this system.";
#endif
}

kf::String readKontakt (std::vector<Patch>& out)
{
    const auto file = kontaktDatabase();
    if (! file.existsAsFile()) return "Kontakt: not installed.";
#if KALIBRE_SQLITE
    // The maker as Kontakt's list names it (its "vendor", from the libraries' own details) when
    // the list has one; asked for without it when it hasn't (0185).
    auto sqlWith = [] (bool vendor)
    {
        return kf::String ("SELECT s.name, s.file_name, COALESCE(c.alias, ''), COALESCE(b.entry1, ''), COALESCE(b.entry2, ''), COALESCE(b.entry3, '')")
             + (vendor ? ", COALESCE(s.vendor, '') " : " ")
             + "FROM k_sound_info s "
               "JOIN k_content_path c ON c.id = s.content_path_id "
               "LEFT JOIN k_bank_chain b ON b.id = s.bank_chain_id "
               "WHERE s.file_ext = 'nki' AND s.hidden_for = 0 ORDER BY s.name COLLATE NOCASE";
    };
    Database db (file);
    kf::String error;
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
    return "Kontakt: " + kf::String ((int) (out.size() - before)) + " instruments (.nki).";
#else
    return "Kontakt: not read on this system.";
#endif
}

// Engine's libraries: from its own list, contents.json, where it has one (0187); on a computer
// where it hasn't (untried on Windows), each "<Name> Library" folder holding an "instruments"
// folder and its "<Name>.content", looked for two folders down on each drive and in Music,
// Documents and Desktop: never through the whole home folder (Pictures holds the Photos
// library, and macOS asks about it).
std::vector<kf::File> engineLibraries()
{
    std::vector<kf::File> found;
    const auto list = engineList();
    if (list.existsAsFile())
    {
        for (auto& where : patches::engineLibraries (list.loadFileAsString().toStdString()))
            addOnce (found, kf::File (kf::String::fromUTF8 (where.c_str())));
        return found;
    }
#if KF_MAC
    return found;   // Engine isn't installed
#else
    std::vector<kf::File> roots;
    for (auto& r : kf::File::findFileSystemRoots()) roots.push_back (r);
    const auto home = kf::File::getSpecialLocation (kf::File::userHomeDirectory);
    for (auto* sub : { "Music", "Documents", "Desktop" }) roots.push_back (home.getChildFile (sub));

    auto consider = [&found] (const kf::File& dir)
    {
        if (dir.getFileName().endsWith (" Library") && dir.getChildFile ("instruments").isDirectory()
            && ! dir.findChildFiles (kf::File::findFiles, false, "*.content").empty() && std::find (found.begin(), found.end(), dir) == found.end())
            found.push_back (dir);
    };
    for (auto& root : roots)
    {
        if (! root.isDirectory()) continue;
        for (auto& a : root.findChildFiles (kf::File::findDirectories, false))
        {
            consider (a);
            if (a.getFileName().startsWithChar ('.') || a.getFileName() == "Library") continue;
            for (auto& b : a.findChildFiles (kf::File::findDirectories, false)) consider (b);
        }
    }
    return found;
#endif
}

kf::String readEngine (std::vector<Patch>& out)
{
    const auto libraries = engineLibraries();
    size_t before = out.size();
    int read = 0;
    for (auto& lib : libraries)
    {
        const auto instruments = lib.getChildFile ("instruments");
        if (! instruments.isDirectory()) continue;   // on a drive not connected, or moved
        ++read;
        const auto name = lib.getFileName().endsWith (" Library") ? lib.getFileName().dropLastCharacters (kf::String (" Library").length())
                                                                  : lib.getFileName();
        auto files = instruments.findChildFiles (kf::File::findFiles, true, "*.epi");
        std::sort (files.begin(), files.end());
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
    if (libraries.empty()) return engineList().existsAsFile() ? "Engine Player: no libraries in its list." : "Engine Player: not installed.";
    kf::String said = "Engine Player: " + kf::String ((int) (out.size() - before)) + " instruments in " + kf::String (read)
                + (read == 1 ? " library." : " libraries.");
    if (read < libraries.size())
        said += " " + kf::String (libraries.size() - read) + (libraries.size() - read == 1 ? " library in its list wasn't found. Check that its drive is connected."
                                                                                       : " libraries in its list aren't there (on a drive not connected?).");
    return said;
}

// UVI's soundbanks: in UVI Portal's install folder (its settings' InstallFolder, the only
// value read there), and any "UVI" folder at the top of a drive or in Music.
kf::String readUvi (std::vector<Patch>& out)
{
    std::vector<kf::File> folders;
    if (auto xml = kf::parseXML (appData().getChildFile ("UVI Portal/UVI Portal.settings")))
        for (auto* v : xml->getChildWithTagNameIterator ("VALUE"))
            if (v->getStringAttribute ("name") == "InstallFolder") addOnce (folders, kf::File (v->getStringAttribute ("val")));
   #if KF_MAC
    for (auto& v : kf::File ("/Volumes").findChildFiles (kf::File::findDirectories, false))
        if (! v.getFileName().startsWith ("com.apple")) addOnce (folders, v.getChildFile ("UVI"));
   #else
    for (auto& r : kf::File::findFileSystemRoots()) addOnce (folders, r.getChildFile ("UVI"));
   #endif
    addOnce (folders, kf::File::getSpecialLocation (kf::File::userMusicDirectory).getChildFile ("UVI"));

    size_t before = out.size();
    std::set<kf::String> seen;
    for (auto& folder : folders)
    {
        if (! folder.isDirectory()) continue;
        auto files = folder.findChildFiles (kf::File::findFiles, false, "*.ufs");
        std::sort (files.begin(), files.end());
        for (auto& f : files)
        {
            if (! patches::uviPlayable (f.getFileName().toStdString()) || seen.count (f.getFileName()) > 0) continue;
            seen.insert (f.getFileName());   // one of each, wherever else a copy is
            Patch p;
            p.player = Player::Uvi;
            p.name = f.getFileNameWithoutExtension().toStdString();
            p.library = "Soundbank";
            p.file = f.getFullPathName().toStdString();
            out.push_back (std::move (p));
        }
    }
    if (out.size() == before) return "UVI: no soundbanks found.";
    return "UVI: " + kf::String ((int) (out.size() - before)) + " soundbanks.";
}

// Falcon's XML out of its state, or empty.
kf::String uviXmlOf (const std::string& component)
{
    unsigned size = 0;
    const auto z = patches::uviCompressed (component, size);
    if (z.empty() || size == 0 || size > (64u << 20)) return {};
    std::string xml;
    kf::zlib::decompressData (z.data(), z.size(), xml, kf::GZIPDecompressorInputStream::zlibFormat, (std::int64_t) size);
    return kf::String::fromUTF8 (xml.data(), (int) xml.size());
}

std::string zlib (const std::string& text)
{
    return kf::zlib::compressData (text.data(), text.size(), 9);   // zlib's own format, as Falcon writes
}

//==============================================================================
std::string readBytes (const kf::File& f)
{
    std::string bytes;
    if (! f.loadFileAsData (bytes)) return {};
    return bytes;
}

kf::String base64 (const std::string& bytes)
{
    return kf::base64::blockToText (bytes);
}

// The player to add: by name, the VST3 first (the states written here are VST3's), the
// newest Kontakt.
std::optional<kf::plugins::Description> playerPlugin (Controller& c, Player who)
{
    std::optional<kf::plugins::Description> best;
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
            if (kf::String (d.plugin.name).containsIgnoreCase ("Engine") && d.plugin.format == "VST3")
            {
                const auto own = players::vst3Component (players::fromJuceBase64 (c.engine.stateOf (d.id)));
                if (! patches::enginePatchPath (own).empty()) return own;
            }
    return {};
}

// The orchestral DAW's own SINE state for an instrument, when it's kept one (its SineCache).
kf::File savedSineState (const std::string& id)
{
    const auto dir = appData().getChildFile ("Eclectic/SineCache");
    if (! dir.isDirectory()) return {};
    for (auto& f : dir.findChildFiles (kf::File::findFiles, false, "*_" + kf::String (id) + "_p0.sineblob")) return f;
    return {};
}

// After a patch is put in its player: its state read back until the player shows it took it.
class Check : private kf::Timer
{
public:
    Check (Controller& c_, Patch p_, Id track_, Id device_, std::string path_, kf::String map_)
        : c (c_), patch (std::move (p_)), track (track_), device (device_), path (std::move (path_)), map (std::move (map_)) { startTimer (500); }

private:
    Controller& c;
    Patch patch;
    Id track, device;
    std::string path;   // Engine's patch path
    kf::String map;         // its linked articulation map, in words, for the message
    int tries = 0;

    kf::String andMap() const { return map.isNotEmpty() ? "; its articulation map, " + map : kf::String(); }
    bool triedSaved = false;

    void finish();

    void timerCallback() override
    {
        if (! c.engine.deviceInstance (device)) return finish();
        const auto own = players::vst3Component (players::fromJuceBase64 (c.engine.stateOf (device)));
        if (patch.player == Player::Sine)
        {
            for (auto& in : players::sineInstruments (own))
                if (in.id == patch.sineId && ! in.articulations.empty())
                {
                    c.say ("SINE Player loaded " + kf::String (patch.name) + " (" + kf::String ((int) in.articulations.size()) + " articulations"
                           + (triedSaved ? ", from a saved state found on this computer" : "") + ")" + andMap() + ".");
                    c.followSine (true, track);   // the track's articulation map (0182)
                    return finish();
                }
        }
        else if (patch.player == Player::Engine && patches::enginePatchPath (own) == path && ++tries >= 2)
        {
            c.say ("Engine Player loaded " + kf::String (patch.name) + andMap() + ".");
            return finish();
        }
        else if (patch.player == Player::Uvi)
        {
            // Loaded: the program's path as written, and its layers read from the soundbank.
            const auto xml = uviXmlOf (own);
            if (xml.contains ("ProgramPath=\"" + kf::String (patches::uviPresetPath (patch.name)).replace ("&", "&amp;") + "\"")
                && xml.contains ("<Layer ") && ++tries >= 2)
            {
                c.say ("Falcon loaded " + kf::String (patch.name) + andMap() + ".");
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
                if (auto* inst = c.engine.deviceInstance (device)) inst->setStateInformation (state.data(), (int) state.size());
                return;
            }
        if (patch.player == Player::Uvi)
        {
            // No preset of the soundbank's own name: Falcon's browser is opened at its presets.
            c.say ("Falcon has " + kf::String (patch.name).quoted() + " ready, but no preset of that name. "
                   "Choose a preset in Falcon's browser.", true);
            return finish();
        }
        c.say (kf::String (patches::playerName (patch.player)) + " didn't show " + kf::String (patch.name).quoted()
               + " within ten seconds. Open the plug-in to check the patch.", true);
        finish();
    }
};

std::vector<std::unique_ptr<Check>> checks;

void Check::finish()
{
    stopTimer();
    kf::messages::post ([this]
    {
        checks.erase (std::remove_if (checks.begin(), checks.end(), [this] (auto& p) { return p.get() == this; }), checks.end());
    });
}
} // namespace

//==============================================================================
kf::File sineDatabase()
{
    return appData().getChildFile ("Orchestral Tools/SINE Player/SINELibrary.db");
}

kf::File engineList()
{
#if KF_MAC
    const auto prefs = kf::File::getSpecialLocation (kf::File::userApplicationDataDirectory).getChildFile ("Preferences");
#else
    const auto prefs = appData();   // untried: where Engine keeps it on Windows is a guess
#endif
    return prefs.getChildFile ("Engine Audio/Engine Player/contents.json");
}

kf::File kontaktDatabase()
{
#if KF_WINDOWS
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
kf::File artConductorFolder()
{
    std::vector<kf::File> found;
    for (auto where : { kf::File::userHomeDirectory, kf::File::userDocumentsDirectory, kf::File::userMusicDirectory })
    {
        const auto base = kf::File::getSpecialLocation (where);
        for (auto* sub : { "Downloads", "" })
        {
            const auto dir = kf::String (sub).isEmpty() ? base : base.getChildFile (sub);
            if (dir.isDirectory())
                for (auto& f : dir.findChildFiles (kf::File::findDirectories, false, "*Art Conductor*")) addOnce (found, f);
        }
    }
    std::stable_sort (found.begin(), found.end(), [] (const kf::File& a, const kf::File& b)
                      { return a.getFileName().containsIgnoreCase ("Cubase") && ! b.getFileName().containsIgnoreCase ("Cubase"); });
    for (auto& f : found)
        if (! f.findChildFiles (kf::File::findFiles, true, "*.expressionmap").empty())
            return f;
    return {};
}

Found scan (const std::vector<std::string>& mapFolders)
{
    Found f;
    f.said.push_back (readSine (f.patches));
    f.said.push_back (readKontakt (f.patches));
    f.said.push_back (readEngine (f.patches));
    f.said.push_back (readUvi (f.patches));
    patches::sort (f.patches);
    for (auto& p : f.patches) p.developer = patches::developerOf (p);   // who made each (0185)

    // The maps: their files' names and folders only; a map is read when it's used.
    std::vector<kf::String> folders;
    for (auto& m : mapFolders) folders.push_back (kf::String (m));
    if (folders.empty())
        if (const auto found = artConductorFolder(); found.isDirectory())
        {
            folders.push_back (found.getFullPathName());
            f.mapsFolderFound = found.getFullPathName();
        }
    std::vector<patchmaps::MapFile> files;
    for (auto& folder : folders)
    {
        const kf::File root (folder);
        if (! root.isDirectory()) continue;
        for (const auto& file : root.findChildFiles (kf::File::findFiles, true, "*.expressionmap"))
        {
            files.push_back ({ file.getFullPathName().toStdString(), file.getFileNameWithoutExtension().toStdString(),
                               file.getParentDirectory().getRelativePathFrom (root).replaceCharacter ('\\', '/').toStdString() });
        }
    }
    if (! folders.empty())
        f.said.push_back ("Articulation maps: " + kf::String ((int) files.size()) + " in " + kf::String ((int) folders.size())
                    + (folders.size() == 1 ? " folder." : " folders."));
    f.maps = patchmaps::index (std::move (files));
    return f;
}

kf::File linksFile (const Controller& c)
{
    return c.engine.plugins().listFile().getParentDirectory().getChildFile ("Patch Maps.json");
}

patchmaps::Links loadLinks (const Controller& c)
{
    return patchmaps::load (linksFile (c).loadFileAsString().toStdString());
}

void saveLinks (const Controller& c, const patchmaps::Links& links)
{
    own (linksFile (c)).replaceWithText (kf::String (patchmaps::save (links)));
}

kf::File keptFile (const Controller& c)
{
    return c.engine.plugins().listFile().getParentDirectory().getChildFile ("Patches.json");
}

std::optional<Found> loadKept (const Controller& c, const std::vector<std::string>& mapFolders)
{
    const auto kept = patchmaps::loadKept (keptFile (c).loadFileAsString().toStdString());
    if (! kept || kept->mapFolders != mapFolders) return std::nullopt;   // the maps folders changed since: read again
    Found f;
    f.patches = kept->patches;
    for (auto& line : kept->said) f.said.push_back (kf::String (line));
    f.maps = patchmaps::index (kept->maps);
    return f;
}

std::shared_ptr<const patches::InstrumentNames> instruments (const Controller& c, Player player)
{
    // Read once (some 9 MB on the musician's Mac), and again when it's changed.
    static std::map<Player, std::shared_ptr<const patches::InstrumentNames>> last;
    static kf::String lastFrom;
    const auto file = keptFile (c);
    const auto from = file.existsAsFile() ? file.getFullPathName() + " " + kf::String ((std::int64_t) file.getLastModificationTime()) : kf::String();
    if (const auto it = last.find (player); it != last.end() && from.isNotEmpty() && from == lastFrom) return it->second;
    last.clear();
    std::vector<Patch> all;
    if (auto kept = patchmaps::loadKept (keptFile (c).loadFileAsString().toStdString())) all = std::move (kept->patches);
    for (const auto one : { Player::Kontakt, Player::Sine })
    {
        std::vector<Patch> its;
        for (auto& p : all) if (p.player == one) its.push_back (p);
        if (its.empty() && one == player) { if (one == Player::Kontakt) readKontakt (its); else readSine (its); }
        else if (its.empty()) continue;   // read from the player's own list if it's asked for
        last[one] = std::make_shared<const patches::InstrumentNames> (std::move (its), one);
    }
    lastFrom = from;
    return last[player];
}

std::function<bool (const std::string&)> sineSamplesThere = [] (const std::string& id)
{
    bool listed = false, there = false;
#if KALIBRE_SQLITE
    const auto file = sineDatabase();
    if (! file.existsAsFile() || id.empty() || id.find_first_not_of ("0123456789") != std::string::npos) return true;
    Database db (file);
    kf::String error;
    // The file is named inside its samples' own (".otmeta/….otmf"), so the one round it is looked for.
    db.rows (kf::String ("SELECT m.filePath FROM t_micPosition m JOIN t_instrument i ON i.instrument_key = m.micposition_instrument "
                         "WHERE m.filePath <> '' AND i.instrument_id = '" + id + "'").toRawUTF8(),
             [&] (const std::vector<std::string>& r)
             {
                 listed = true;
                 there = there || kf::File (kf::String::fromUTF8 (r[0].c_str())).getParentDirectory().exists();
             }, error);
#else
    (void) id;
#endif
    return there || ! listed;
};

bool isEmptySine (const Device& d)
{
    if (d.role != DeviceRole::Instrument || d.plugin.format == "AudioUnit" || ! kf::String (d.plugin.name).startsWithIgnoreCase ("SINE Player")) return false;
    std::string bytes;
    return d.state.empty() || (kf::base64::blockFromText (kf::String (d.state.str()), bytes) && players::sineEmpty (bytes));
}

SineByName sineByName (const Controller& c, const Project& p, const std::vector<Id>& devices)
{
    SineByName out;
    std::shared_ptr<const patches::InstrumentNames> list;
    for (auto& track : p.tracks)
        for (auto& d : track.devices)
        {
            if (std::find (devices.begin(), devices.end(), d.id) == devices.end() || ! isEmptySine (d)) continue;
            if (list == nullptr) list = instruments (c, Player::Sine);
            if (list == nullptr) return out;
            std::vector<std::string> folders;
            for (const auto* f = p.track (track.parent); f != nullptr && folders.size() < 64; f = p.track (f->parent)) folders.push_back (f->name);
            const auto found = list->named (track.name, folders);
            if (found.empty()) out.notFound.push_back (kf::String (track.name));
            else if (found.size() > 1) out.several.push_back (kf::String (track.name));
            else if (! sineSamplesThere (found.front().sineId))
            {
                // Hollow if given now, and still so once its samples are there: left for then.
                if (const kf::String library (found.front().library); std::find (out.away.begin(), out.away.end(), library) == out.away.end()) out.away.push_back (library);
            }
            else out.states.emplace_back (d.id, base64 (players::wrapVst3Component (patches::sineState (found.front().sineId, found.front().name))).toStdString());
        }
    return out;
}

void SineByName::give (Project& p) const
{
    for (auto& [device, state] : states)
        if (auto* d = p.device (device)) { d->state = state; ++d->stateVersion; }
}

kf::String SineByName::said() const
{
    kf::String msg;
    if (! states.empty()) msg << "SINE Player given " << (int) states.size() << (states.size() == 1 ? " instrument" : " instruments") << ", found by the tracks' names.";
    const auto add = [&msg] (const char* what, const std::vector<kf::String>& names)
    {
        if (names.empty()) return;
        std::vector<kf::String> shown (names.begin(), names.begin() + (std::ptrdiff_t) std::min<size_t> (3, names.size()));
        if (names.size() > 3) shown.push_back (kf::String ((int) names.size() - 3) + " more");
        msg << (msg.isEmpty() ? "" : " ") << what << kf::join (shown, ", ") << ".";
    };
    add ("SINE instruments not in the Patches tab, so left empty: ", notFound);
    add ("SINE libraries whose samples aren't found (download them in SINE, or connect their drive), so left empty: ", away);
    add ("In more than one SINE library, so left empty (choose it in the Patches tab): ", several);
    return msg;
}

void keep (const Controller& c, const Found& f, const std::vector<std::string>& mapFolders)
{
    patchmaps::Kept k;
    k.patches = f.patches;
    k.maps = f.maps.maps;
    for (auto& line : f.said) k.said.push_back (line.toStdString());
    k.mapFolders = mapFolders;
    own (keptFile (c)).replaceWithText (kf::String (patchmaps::saveKept (k)));
}

std::optional<ArticulationMap> readMap (const kf::File& file)
{
    if (! file.existsAsFile()) return std::nullopt;
    auto read = articulations::import (file.loadFileAsString().toStdString(), file.getFileName().toStdString());
    if (read.maps.empty()) return std::nullopt;
    return read.maps.front();
}

void addOnNewTrack (Controller& c, const Patch& patch)
{
    const auto plugin = playerPlugin (c, patch.player);
    const kf::String player = patches::playerName (patch.player);
    if (! plugin) return c.say (player + " isn't installed or hasn't been scanned.", true);
    const bool vst3 = plugin->pluginFormatName == "VST3";
    const kf::File file (kf::String (patch.file));

    std::string state, enginePath;
    switch (patch.player)
    {
        case Player::Sine:
            if (! vst3) return c.say ("SINE Player's VST3 isn't installed or hasn't been scanned.", true);
            state = base64 (players::wrapVst3Component (patches::sineState (patch.sineId, patch.name))).toStdString();
            break;
        case Player::Engine:
        {
            if (! vst3) return c.say ("Engine Player's VST3 isn't installed or hasn't been scanned.", true);
            const auto epi = readBytes (file);
            const auto library = patches::engineLibraryId (epi);
            if (library.empty()) return c.say (file.getFileName() + " isn't a supported Engine instrument.", true);
            // Its path as Engine names it: the library's id, then where it is in the library.
            auto lib = file.getParentDirectory();
            while (lib.getFileName() != "instruments" && lib.getParentDirectory() != lib) lib = lib.getParentDirectory();
            enginePath = library + "/instruments/" + file.getRelativePathFrom (lib).replaceCharacter ('\\', '/').toStdString();
            state = base64 (players::wrapVst3Component (patches::engineState (epi, enginePath, engineSettingsFrom (c)))).toStdString();
            break;
        }
        case Player::Uvi:
        {
            if (! vst3) return c.say ("Falcon's VST3 isn't installed or hasn't been scanned.", true);
            if (! file.existsAsFile()) return c.say (file.getFileName() + " wasn't found.", true);
            const auto xml = patches::uviXml (patch.name, patch.file);
            state = base64 (players::wrapVst3Component (patches::uviState (xml, zlib (xml)))).toStdString();
            break;
        }
        case Player::Kontakt:
        {
            if (! file.existsAsFile()) return c.say (file.getFileName() + " wasn't found.", true);
            if (kontakt::busy()) return c.say ("An .nki is still loading.", true);
            // Loaded before (by the drop): its kept state, at once.
            const auto kept = kontakt::keptStateFor (c.engine.plugins().listFile().getParentDirectory().getChildFile ("Kontakt States"),
                                                     file, plugin->pluginFormatName);
            if (kept.existsAsFile()) state = base64 (readBytes (kept)).toStdString();
            break;
        }
    }

    // Its articulation map, when it's linked to one (0184): on the track in the same undo step.
    std::function<void (Project&, Id)> also;
    kf::String mapSaid;
    const auto links = loadLinks (c);
    if (auto it = links.maps.find (patchmaps::keyOf (patch)); it != links.maps.end())
    {
        const kf::File mapFile (kf::String (it->second));
        if (const auto map = readMap (mapFile))
        {
            mapSaid = kf::String (map->name);
            also = [map = *map] (Project& p, Id t) { patchmaps::putOn (p, t, map); };
        }
        else c.say ("The articulation map linked to " + kf::String (patch.name) + " (" + mapFile.getFileName() + ") couldn't be read.", true);
    }

    const auto track = c.addPluginOnNewTrack (*plugin, kf::String (patch.name), state, also);
    if (track != 0 && mapSaid.isNotEmpty())
        if (const auto* t = c.project.track (track))
            if (const auto* m = c.project.articulationMap (t->articulationMap))
                mapSaid = kf::String (m->name) + (t->articulateByLength ? ", By Length on" : "");
    const auto device = instrumentOn (c, track);
    if (track == 0 || device == 0 || ! c.engine.deviceInstance (device)) return;
    if (patch.player == Player::Kontakt)
    {
        if (state.empty()) kontakt::load (c, track, file, kontakt::Way::Drop);
        else c.say ("Kontakt loaded " + kf::String (patch.name) + " (as it was loaded before)"
                    + (mapSaid.isNotEmpty() ? "; its articulation map, " + mapSaid : kf::String()) + ".");
        return;
    }
    c.say ("Loading " + kf::String (patch.name) + " into " + player + ellipsis, false, false, false);
    checks.push_back (std::make_unique<Check> (c, patch, track, device, enginePath, mapSaid));
}

} // namespace kal::patchsources
