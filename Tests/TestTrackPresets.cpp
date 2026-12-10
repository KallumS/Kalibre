// Track presets, Tidy by Name, the library database, the export queue (decisions 0162-0165).
#include "Check.h"
#include "AudioTools.h"
#include "Edit.h"
#include "LibraryDb.h"
#include "ProjectFile.h"
#include "TrackPresets.h"

using namespace kal;

namespace
{
std::vector<std::string> names (const Project& p)
{
    std::vector<std::string> out;
    for (auto& t : p.tracks) out.push_back (t.name);
    return out;
}

Id device (Project& p, Id track, const std::string& name, DeviceRole role)
{
    PluginRef r; r.format = "VST3"; r.name = name; r.manufacturer = "Maker"; r.isInstrument = role == DeviceRole::Instrument;
    return edit::addDevice (p, track, r, role);
}
} // namespace

TEST ("track presets: a folder of tracks, their return and map, out and back in with new ids")
{
    Project p;
    const Id folder = edit::addTrack (p, TrackKind::Folder, "Strings");
    const Id vln = edit::addTrack (p, TrackKind::Track, "Violins", 0, folder);
    const Id vla = edit::addTrack (p, TrackKind::Track, "Violas", 0, folder);
    const Id hall = edit::addTrack (p, TrackKind::Return, "Hall");
    const Id other = edit::addTrack (p, TrackKind::Track, "Other");
    const Id inst = device (p, vln, "Violins Library", DeviceRole::Instrument);
    device (p, vla, "Violas Library", DeviceRole::Instrument);
    device (p, hall, "Reverb", DeviceRole::AudioFx);
    edit::addSend (p, vln, hall, -9.0);
    edit::addSend (p, vla, other, -3.0);        // to a track outside the preset: dropped
    p.track (vln)->delayMs = -120;
    p.track (vln)->rangeLow = 55; p.track (vln)->rangeHigh = 100;
    ArticulationMap m; m.id = p.newId(); m.name = "CSS"; m.articulations = { { "Legato" } };
    p.articulationMaps.push_back (m);
    p.track (vln)->articulationMap = m.id;
    Modulator mod; mod.id = p.newId(); mod.targets = { { inst, 3, 0.5, "Vibrato" } };
    p.track (vln)->modulators.push_back (mod);
    edit::addMidiClip (p, vln, 0, PPQ * 4);     // music isn't kept

    const auto preset = presets::extract (p, { folder });
    CHECK_EQ (preset.size(), (size_t) 4);       // the folder, its two tracks, the return
    CHECK (preset[0].isFolder() && preset[3].kind == TrackKind::Return);
    CHECK (preset[1].clips().empty());
    CHECK_EQ (preset[2].sends.size(), (size_t) 0);
    const auto maps = presets::mapsUsed (p, preset);
    CHECK_EQ (maps.size(), (size_t) 1);
    const auto text = file::saveTrackPreset (preset, maps);

    // Into a new song.
    Project q;
    const Id first = edit::addTrack (q, TrackKind::Track, "Piano");
    std::vector<Track> back;
    std::vector<ArticulationMap> backMaps;
    CHECK (file::loadTrackPreset (text, back, backMaps));
    const auto made = presets::insert (q, back, backMaps, first);
    CHECK_EQ (made.size(), (size_t) 4);
    CHECK ((names (q) == std::vector<std::string> { "Piano", "Strings", "Violins", "Violas", "Hall" }));
    const auto& v = q.tracks[2];
    CHECK_EQ (v.parent, q.tracks[1].id);
    CHECK_EQ (v.delayMs, -120.0);
    CHECK_EQ (v.rangeLow, 55);
    CHECK_EQ (v.sends.size(), (size_t) 1);
    CHECK_EQ (v.sends.front().target, q.tracks[4].id);
    CHECK_EQ (v.sends.front().gainDb, -9.0);
    CHECK (q.articulationMap (v.articulationMap) != nullptr && q.articulationMap (v.articulationMap)->name == "CSS");
    CHECK_EQ (v.modulators.size(), (size_t) 1);
    CHECK_EQ (v.modulators.front().targets.front().device, v.devices.front().id);   // followed to the new device
    // Ids never shared with the old song's, nor with each other.
    std::set<Id> ids;
    for (auto& t : q.tracks) { ids.insert (t.id); for (auto& d : t.devices) ids.insert (d.id); }
    CHECK_EQ (ids.size(), (size_t) 5 + 3);   // five tracks, three devices
    // Loaded again: the return and the map are the song's already; the tracks come again.
    const auto again = presets::insert (q, back, backMaps);
    CHECK_EQ (again.size(), (size_t) 3);
    CHECK_EQ (q.articulationMaps.size(), (size_t) 1);
    const auto& violins2 = q.tracks[q.tracks.size() - 2];
    CHECK_EQ (violins2.name, std::string ("Violins"));
    CHECK (violins2.sends.size() == 1 && violins2.sends.front().target == q.tracks[4].id);   // the song's Hall
}

TEST ("imported tracks join the song's folders of the same name, nested ones too, rather than a second Strings (0174)")
{
    // The song: Strings with Violins in it, and a Divisi folder inside that; then a Bass.
    Project p;
    const Id strings = edit::addTrack (p, TrackKind::Folder, "Strings");
    edit::addTrack (p, TrackKind::Track, "Violins", 0, strings);
    const Id divisi = edit::addTrack (p, TrackKind::Folder, "Divisi", 0, strings);
    edit::addTrack (p, TrackKind::Track, "Violins a2", 0, divisi);
    edit::addTrack (p, TrackKind::Track, "Bass");
    // An imported song's: STRINGS (any case) with Celli and its own Divisi, and Brass with a Horn.
    Project other;
    const Id s2 = edit::addTrack (other, TrackKind::Folder, "STRINGS");
    edit::addTrack (other, TrackKind::Track, "Celli", 0, s2);
    const Id d2 = edit::addTrack (other, TrackKind::Folder, "Divisi", 0, s2);
    edit::addTrack (other, TrackKind::Track, "Violas a2", 0, d2);
    const Id solo = edit::addTrack (other, TrackKind::Folder, "Solo", 0, s2);   // a folder the song hasn't: made inside Strings
    edit::addTrack (other, TrackKind::Track, "Solo Violin", 0, solo);
    const Id brass = edit::addTrack (other, TrackKind::Folder, "Brass");
    edit::addTrack (other, TrackKind::Track, "Horn", 0, brass);
    int merged = 0;
    const auto made = presets::insert (p, other.tracks, {}, 0, 0, false, true, &merged);
    CHECK_EQ (merged, 2);   // Strings and its Divisi
    CHECK ((names (p) == std::vector<std::string> { "Strings", "Violins", "Divisi", "Violins a2", "Violas a2", "Celli", "Solo", "Solo Violin", "Bass", "Brass", "Horn" }));
    auto parentOf = [&] (const std::string& n) { for (auto& t : p.tracks) if (t.name == n) return t.parent; return Id (~0u); };
    CHECK_EQ (parentOf ("Celli"), strings);
    CHECK_EQ (parentOf ("Violas a2"), divisi);
    CHECK_EQ (parentOf ("Solo"), strings);
    Id soloNow = 0;
    for (auto& t : p.tracks) if (t.name == "Solo") soloNow = t.id;
    CHECK_EQ (parentOf ("Solo Violin"), soloNow);
    CHECK_EQ (made.size(), size_t (6));   // Celli, Violas a2, Solo, Solo Violin, Brass, Horn: no second Strings or Divisi
    // A second song's Strings and Brass join the same folders again.
    Project third;
    const Id s3 = edit::addTrack (third, TrackKind::Folder, "Strings");
    edit::addTrack (third, TrackKind::Track, "Harp", 0, s3);
    const Id b3 = edit::addTrack (third, TrackKind::Folder, "Brass");
    edit::addTrack (third, TrackKind::Track, "Trumpet", 0, b3);
    presets::insert (p, third.tracks, {}, 0, 0, false, true);
    int folders = 0;
    for (auto& t : p.tracks) folders += t.isFolder() ? 1 : 0;
    CHECK_EQ (folders, 4);   // Strings, Divisi, Solo, Brass: one of each
    CHECK_EQ (parentOf ("Harp"), strings);
    CHECK_EQ (parentOf ("Trumpet"), parentOf ("Horn"));
    CHECK ((names (p) == std::vector<std::string> { "Strings", "Violins", "Divisi", "Violins a2", "Violas a2", "Celli", "Solo", "Solo Violin", "Harp", "Bass", "Brass", "Horn", "Trumpet" }));
    // A track preset (merging off) still brings its own folder.
    presets::insert (p, third.tracks, {});
    folders = 0;
    for (auto& t : p.tracks) folders += t.isFolder() ? 1 : 0;
    CHECK_EQ (folders, 6);
}

TEST ("tidy by name: score order, a folder for each family, unknowns left be")
{
    Project p;
    for (auto* n : { "Celli", "Click", "Trumpet 2", "Flute", "Violins 1", "Horn 1", "Trumpet 1", "Timpani", "Oboe", "Violas", "Harp" })
        edit::addTrack (p, TrackKind::Track, n);
    const Id brass = edit::addTrack (p, TrackKind::Folder, "Brass");   // used, not made again
    const int moved = presets::tidy (p);
    CHECK_EQ (moved, 10);
    CHECK ((names (p) == std::vector<std::string> {
        "Woodwinds", "Flute", "Oboe",
        "Brass", "Horn 1", "Trumpet 2", "Trumpet 1",
        "Percussion", "Timpani",
        "Keyboards & Harp", "Harp",
        "Strings", "Violins 1", "Violas", "Celli",
        "Click" }));
    CHECK_EQ (p.tracks[3].id, brass);
    CHECK_EQ (p.track (p.tracks[4].id)->parent, brass);
    CHECK_EQ (presets::tidy (p), 0);   // tidy already
    CHECK (presets::familyOf ("Bass Clarinet") == presets::Family::Woodwinds);
    CHECK (presets::familyOf ("Synth") == presets::Family::None);
}

TEST ("instrument families by name, from the Orchestration Helper's names: abbreviations, sections, the longest name winning (0176)")
{
    using presets::Family;
    struct Case { const char* name; Family f; };
    const Case cases[] {
        { "Violin", Family::Strings }, { "Violins II", Family::Strings }, { "Vln 1", Family::Strings }, { "Celli", Family::Strings },
        { "Cello", Family::Strings }, { "Viola", Family::Strings }, { "High Strings", Family::Strings }, { "Low Strings", Family::Strings },
        { "Basses", Family::Strings }, { "Double Bass", Family::Strings }, { "DB", Family::Strings }, { "Spiccato Strings", Family::Strings },
        { "Flute 1", Family::Woodwinds }, { "Cor Anglais", Family::Woodwinds }, { "English Horn", Family::Woodwinds },
        { "Bass Clarinet", Family::Woodwinds }, { "Bsn", Family::Woodwinds }, { "Tenor Sax", Family::Woodwinds }, { "Woodwinds", Family::Woodwinds },
        { "Horns a4", Family::Brass }, { "Tpt 2", Family::Brass }, { "Bass Trombone", Family::Brass }, { "Low Brass", Family::Brass },
        { "Contrabass Trombone", Family::Brass },
        { "Timps", Family::Percussion }, { "Snare Drum", Family::Percussion }, { "Bass Drum", Family::Percussion }, { "Tam-tam", Family::Percussion },
        { "Harp", Family::Keyboards }, { "Plucked Strings", Family::Keyboards }, { "Keyboards & Harp", Family::Keyboards },
        { "Choir", Family::Voices }, { "Sopranos", Family::Voices }, { "Alto", Family::Voices },
        { "Bass", Family::None }, { "Lead Synth", Family::None }, { "Kick", Family::None },
    };
    for (auto& k : cases)
    {
        const bool ok = presets::familyOf (k.name) == k.f;
        if (! ok) std::printf ("    %s: %s\n", k.name, presets::familyName (presets::familyOf (k.name)));
        CHECK (ok);
    }
}

TEST ("a folder named for a family gathers the tracks outside folders of that family, in score order (0176)")
{
    Project p;
    const Id strings = edit::addTrack (p, TrackKind::Folder, "Strings");
    edit::addTrack (p, TrackKind::Track, "Lead Synth");
    edit::addTrack (p, TrackKind::Track, "High Strings");
    edit::addTrack (p, TrackKind::Track, "Cello");
    edit::addTrack (p, TrackKind::Track, "Bass");
    edit::addTrack (p, TrackKind::Track, "Violin");
    edit::addTrack (p, TrackKind::Track, "Flute");
    const Id other = edit::addTrack (p, TrackKind::Folder, "Divisi");
    edit::addTrack (p, TrackKind::Track, "Viola", 0, other);   // in a folder already: left there
    edit::addTrack (p, TrackKind::Track, "Viola");
    const auto moved = presets::gather (p, strings);
    CHECK_EQ (moved.size(), size_t (4));
    CHECK ((names (p) == std::vector<std::string> { "Strings", "Violin", "Viola", "Cello", "High Strings", "Lead Synth", "Bass", "Flute", "Divisi", "Viola" }));
    for (auto id : moved) CHECK_EQ (p.track (id)->parent, strings);
    // Nothing more to gather; a folder whose name is no family gathers nothing.
    CHECK (presets::gather (p, strings).empty());
    const Id misc = edit::addTrack (p, TrackKind::Folder, "Ideas");
    CHECK (presets::gather (p, misc).empty());
    CHECK_EQ (presets::familyOfFolder (p, misc), presets::Family::None);
    CHECK_EQ (presets::familyOfFolder (p, strings), presets::Family::Strings);
}

TEST ("library database: matched by the most words, applied, remembered, merged, saved")
{
    librarydb::Database db;
    librarydb::Entry css;
    css.library = "CSS";
    css.delayMs = -60;
    ArticulationMap m; m.name = "CSS Map"; m.articulations = { { "Legato" }, { "Spiccato" } };
    css.map = m;
    librarydb::Entry cssVln = css;
    cssVln.library = "CSS Violins";
    cssVln.delayMs = -100;
    cssVln.rangeLow = 55; cssVln.rangeHigh = 100;
    librarydb::Entry other;
    other.library = "Spitfire";
    other.maker = "Spitfire Audio";
    other.delayMs = -40;
    db.entries = { css, cssVln, other };

    PluginRef kontakt; kontakt.name = "Kontakt 8"; kontakt.manufacturer = "Native Instruments";
    CHECK (librarydb::match (db, kontakt, "CSS Violins Legato") == &db.entries[1]);   // most words
    CHECK (librarydb::match (db, kontakt, "CSS Celli") == &db.entries[0]);
    CHECK (librarydb::match (db, kontakt, "Spitfire Horns") == nullptr);           // not that maker
    PluginRef bbc; bbc.name = "BBC Symphony Orchestra"; bbc.manufacturer = "Spitfire Audio";
    CHECK (librarydb::match (db, bbc, "Horns") == &db.entries[2]);

    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "CSS Violins");
    const auto said = librarydb::apply (p, t, db.entries[1]);
    CHECK_EQ (said, std::string ("its articulation map, CSS Map, a delay of -100 ms and its range"));
    CHECK_EQ (p.track (t)->delayMs, -100.0);
    CHECK_EQ (p.track (t)->rangeHigh, 100);
    CHECK_EQ (p.articulationMaps.size(), (size_t) 1);
    CHECK (librarydb::apply (p, t, db.entries[1]).empty());   // nothing new the second time

    // Remembered from a track, and saved, read, merged.
    p.track (t)->delayMs = -90;
    const auto e = librarydb::remember (p, t, "CSS Violins");
    CHECK_EQ (*e.delayMs, -90.0);
    librarydb::put (db, e);
    CHECK_EQ (db.entries.size(), (size_t) 3);
    CHECK_EQ (*db.entries[1].delayMs, -90.0);
    const auto loaded = librarydb::load (librarydb::save (db));
    CHECK (loaded == db);
    librarydb::Database mine;
    librarydb::Entry newer = other; newer.delayMs = -30;
    mine.entries = { newer };
    CHECK_EQ (librarydb::merge (mine, loaded), 3);
    CHECK_EQ (mine.entries.size(), (size_t) 3);
    CHECK (librarydb::load ("not json").entries.empty());
}

TEST ("seamless loops: the tail folded into the start; stems that add up")
{
    // A loop of 4 samples and 6 of tail: each tail sample lands where it would on the next times round.
    std::vector<float> a { 1, 2, 3, 4, 10, 20, 30, 40, 100, 200 };
    float* chans[] { a.data() };
    audiotools::foldTail (chans, 1, (int) a.size(), 4);
    CHECK ((std::vector<float> (a.begin(), a.begin() + 4) == std::vector<float> { 111, 222, 33, 44 }));
    std::vector<float> mix { 1.0f, 0.5f }, stem { 0.25f, 0.5f };
    float* m[] { mix.data() };
    const float* s[] { stem.data() };
    audiotools::subtract (m, s, 1, 2);
    CHECK ((mix == std::vector<float> { 0.75f, 0.0f }));
}

TEST ("export queue: kept with the song")
{
    Project p;
    ExportJob stems; stems.name = "Stems"; stems.what = ExportJob::What::AddingStems; stems.bitDepth = 32;
    ExportJob loop; loop.name = "Loop"; loop.what = ExportJob::What::Loop; loop.span = ExportJob::Span::Loop; loop.format = "flac";
    p.exportQueue = { stems, loop };
    const auto back = file::load (file::save (p));
    CHECK (back.has_value() && back->exportQueue == p.exportQueue);
}
