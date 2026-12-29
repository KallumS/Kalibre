/*
    The Controller's file commands (decision 0041): relinking, Collect and
    Save, archiving, templates, Final Cut XML and batch exports. The work on
    the project itself is Core/ProjectTools; this moves the files.
*/

#include "Maths.h"
#include "PatchSources.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Base64.h"
#include "Streams.h"
#include "Url.h"
#include "Zip.h"
#include "Controller.h"
#include "OwnTypes.h"
#include "Articulations.h"
#include "DawProject.h"
#include "TrackPresets.h"
#include "AudioFiles.h"
#include "ClapFormat.h"
#include "Vst3Host.h"
#include "DeviceInstance.h"
#include "MusicXml.h"
#include "Theme.h"

#include "Edit.h"
#include "ProjectFile.h"
#include "ProjectTools.h"

namespace kal
{

kf::File Controller::resolve (const std::string& path) const
{
    return kf::File::isAbsolutePath (path) ? kf::File (path) : own (projectFolder()).getChildFile (kf::String (path));
}

std::vector<std::string> Controller::missingFiles() const
{
    std::vector<std::string> out;
    for (auto& f : projecttools::referencedFiles (project))
        if (! resolve (f).existsAsFile()) out.push_back (f);
    return out;
}

namespace
{
// Whether a file holds as much as the song's clips play of the one that's missing. One that isn't read as sound (a film) may.
bool longEnough (const kf::File& f, const std::map<std::string, double>& needed, const std::string& missing)
{
    const auto n = needed.find (missing);
    double seconds = 0, rate = 0;
    int channels = 0;
    return n == needed.end() || ! AudioCache::describe (f, seconds, rate, channels) || seconds + 0.05 >= n->second;
}

// Two files that hold the same, byte for byte.
bool sameInside (const kf::File& a, const kf::File& b)
{
    if (a.getSize() != b.getSize()) return false;
    kf::FileInputStream x (a), y (b);
    if (! x.openedOk() || ! y.openedOk()) return false;
    std::vector<char> one (1 << 20), other (1 << 20);
    for (;;)
    {
        const int n = x.read (one.data(), (int) one.size());
        if (n != y.read (other.data(), (int) other.size())) return false;
        if (n <= 0) return true;
        if (! std::equal (one.begin(), one.begin() + n, other.begin())) return false;
    }
}
} // namespace

// A song's folder moved, or copied to another computer: its audio is in the song's own folder still,
// but not where it was (0247). Looked for under the same end of its path, "Audio/Take 1.wav".
void Controller::findBesideSong()
{
    const auto folder = projectFolder();
    const auto missing = missingFiles();
    if (missing.empty()) return;
    // One file is only ever one of them (0248): the one whose own folder's name matches, or the only
    // one of that name, if it's long enough and nothing else in the song plays it.
    std::set<kf::String> used;
    for (auto& path : projecttools::referencedFiles (project)) if (const auto f = resolve (path); f.existsAsFile()) used.insert (f.getFullPathName());
    const auto needed = projecttools::secondsNeeded (project);
    struct Claim { std::string path; int level; };
    std::map<std::string, std::vector<Claim>> claims;
    for (auto& path : missing)
    {
        if (! kf::File::isAbsolutePath (path)) continue;
        const kf::File was (path);
        int level = 0;
        for (const auto& name : { was.getParentDirectory().getFileName() + "/" + was.getFileName(), "Audio/" + was.getFileName(), was.getFileName() })
        {
            const auto f = folder.getChildFile (name);
            if (f.existsAsFile() && (level == 0 || (used.count (f.getFullPathName()) == 0 && longEnough (f, needed, path)))) { claims[name.toStdString()].push_back ({ path, kf::smallest (level, 1) }); break; }
            ++level;
        }
    }
    std::map<std::string, std::string> found;
    for (auto& [name, by] : claims)
    {
        const int best = std::min_element (by.begin(), by.end(), [] (const Claim& a, const Claim& b) { return a.level < b.level; })->level;
        if (std::count_if (by.begin(), by.end(), [best] (const Claim& x) { return x.level == best; }) != 1) continue;
        for (auto& x : by) if (x.level == best) found[x.path] = name;
    }
    if (! found.empty()) projecttools::replaceFiles (project, found);
}

int Controller::relinkFrom (const kf::File& folder)
{
    const auto missing = missingFiles();
    if (missing.empty()) { say ("No files are missing."); return 0; }
    std::vector<std::string> candidates;
    for (const auto& e : folder.findChildFiles (kf::File::findFiles, true))
    {
        if (e.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;m4a;caf;mov;mp4"))
            candidates.push_back (e.getFullPathName().toStdString());
        if (candidates.size() > 50000) break;
    }
    const auto needed = projecttools::secondsNeeded (project);
    const auto relinked = projecttools::relink (missing, candidates,
        [&needed] (const std::string& m, const std::string& candidate) { return longEnough (kf::File (candidate), needed, m); },
        [] (const std::string& a, const std::string& b) { return sameInside (kf::File (a), kf::File (b)); });
    const auto& found = relinked.sure;
    unsureFiles = relinked.unsure;
    if (! found.empty()) apply ("Relink Files", [found] (Project& p) { projecttools::replaceFiles (p, found); });
    const int unsure = (int) unsureFiles.size(), still = (int) (missing.size() - found.size()) - unsure;
    say ("Found " + kf::String ((int) found.size()) + " of " + kf::String ((int) missing.size()) + " missing files."
         + (unsure > 0 ? " " + kf::String (unsure) + (unsure == 1 ? " has a possible match" : " have possible matches") + " to choose from." : kf::String())
         + (still > 0 ? " " + kf::String (still) + " still missing: try another folder." : kf::String()), still + unsure > 0);
    return (int) found.size();
}

void Controller::relinkTo (const std::map<std::string, std::string>& chosen)
{
    if (chosen.empty()) return;
    apply ("Relink Files", [&chosen] (Project& p) { projecttools::replaceFiles (p, chosen); });
    const int still = (int) missingFiles().size();
    say ("Relinked " + kf::String ((int) chosen.size()) + (chosen.size() == 1 ? " file." : " files.") + (still > 0 ? " " + kf::String (still) + " still missing." : kf::String()), still > 0);
}

bool Controller::collectAndSave()
{
    if (! hasPlace()) { say ("Save the project first."); return false; }
    const auto folder = projectFolder();
    const auto audio = folder.getChildFile ("Audio");
    audio.createDirectory();
    std::map<std::string, std::string> moved;
    int copied = 0, missing = 0;
    for (auto& f : projecttools::referencedFiles (project))
    {
        const auto src = resolve (f);
        if (! src.existsAsFile()) { ++missing; continue; }   // in the song's own folder or not (0248)
        if (src.isAChildOf (folder))   // with the project already: from its folder on, so that can move (0247)
        {
            if (const auto from = src.getRelativePathFrom (folder).replace ("\\", "/").toStdString(); from != f) moved[f] = from;
            continue;
        }
        auto dest = audio.getChildFile (src.getFileName());
        // One of that name there: the same sound, or another that happens to be as long (0247).
        if (dest.existsAsFile() && ! sameInside (src, dest)) dest = audio.getNonexistentChildFile (src.getFileNameWithoutExtension(), src.getFileExtension());
        if (! dest.existsAsFile() && ! src.copyFileTo (dest)) { say ("Couldn't copy " + src.getFileName() + ".", true); return false; }
        moved[f] = ("Audio/" + dest.getFileName()).toStdString();
        ++copied;
    }
    if (! moved.empty()) apply ("Collect Files", [moved] (Project& p) { projecttools::replaceFiles (p, moved); });
    if (! save())
    {
        // What save() said, and what was done before it (0248).
        if (copied > 0) say (message + " " + kf::String (copied) + (copied == 1 ? " file was" : " files were") + " copied into its Audio folder.", true);
        return false;
    }
    say ("Collected " + kf::String (copied) + (copied == 1 ? " file" : " files") + " into the project's Audio folder and saved."
         + (missing > 0 ? " " + kf::String (missing) + " could not be found." : kf::String()), missing > 0);
    return true;
}

bool Controller::archive (const kf::File& zip, bool withoutMissing)
{
    std::vector<kf::String> missing;
    for (auto& f : missingFiles()) missing.push_back (kf::String (projecttools::fileNameOf (f)));
    if (! missing.empty() && ! withoutMissing)
    {
        say ("The archive wasn't made. Missing audio: " + kf::String (projecttools::named (missing)) + ". File > Relink Missing Files finds it in a folder.", true);
        return false;
    }
    storeDeviceStates();
    Project copy = project;
    std::map<std::string, std::string> inside;
    std::vector<std::pair<kf::File, kf::String>> files;
    std::set<kf::String> used;
    for (auto& f : projecttools::referencedFiles (project))
    {
        const auto src = resolve (f);
        if (! src.existsAsFile()) continue;
        kf::String name = src.getFileName();
        for (int n = 2; used.count (name.toLowerCase()); ++n) name = own (src.getFileNameWithoutExtension()) + " " + kf::String (n) + own (src.getFileExtension());
        used.insert (name.toLowerCase());
        inside[f] = ("Audio/" + name).toStdString();
        files.push_back ({ src, name });
    }
    projecttools::replaceFiles (copy, inside);
    const kf::String song = hasPlace() ? file.getFileNameWithoutExtension() : kf::String ("Untitled");
    kf::ZipFile::Builder builder;
    copy.workSeconds = workClock.active;
    builder.addEntry (file::save (copy), 9, song + "/" + song + ".kalibre", kf::Time::now());
    for (auto& [src, name] : files) builder.addFile (src, 0, song + "/Audio/" + name);   // audio is stored, not squeezed
    // A .zip counts its bytes in 32 bits and its files in 16: past that it couldn't be opened (0248).
    std::int64_t bytes = 0;
    for (auto& [src, name] : files) bytes += src.getSize() + 1024;
    if (bytes > 0xF0000000LL || files.size() > 65000) { say ("The archive wasn't made: the project's files are over 4 GB, the most a .zip holds. Collect All Files and Save puts them in its folder.", true); return false; }
    // Written beside it and checked, then put in place of the one before (0248).
    const auto part = zip.hiddenSibling();
    const auto written = [&]
    {
        {
            kf::FileOutputStream out (part);
            if (! out.openedOk() || ! builder.writeToStream (out, nullptr)) return false;
            out.flush();
            if (! out.getStatus().wasOk()) return false;
        }
        return kf::ZipFile (part).getNumEntries() == (int) files.size() + 1;
    };
    if (! written() || ! part.swapInto (zip))
    {
        part.deleteFile();
        say ("The archive couldn't be written. Check the available disk space and the folder's permissions.", true);
        return false;
    }
    say ("Archived the project and " + kf::String ((int) files.size()) + (files.size() == 1 ? " file" : " files") + " into " + zip.getFileName() + "."
         + (missing.empty() ? kf::String() : " Left out, missing: " + kf::String (projecttools::named (missing)) + "."), ! missing.empty());
    return true;
}

kf::File Controller::templatesFolder() const
{
    auto f = scriptsFolder().getParentDirectory().getChildFile ("Templates");
    f.createDirectory();
    return f;
}

std::vector<kf::File> Controller::templates() const
{
    const auto found = templatesFolder().findChildFiles (kf::File::findFiles, false, "*.kalibre");
    std::vector<kf::File> out (found.begin(), found.end());
    std::sort (out.begin(), out.end(), [] (const kf::File& a, const kf::File& b)
    {
        return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0;
    });
    return out;
}

kf::File Controller::templateFile (const kf::String& name) const { return own (templatesFolder()).getChildFile (kf::File::createLegalFileName (name) + ".kalibre"); }

bool Controller::saveTemplate (const kf::String& name, bool keepMusic)
{
    storeDeviceStates();
    auto t = projecttools::asTemplate (project, keepMusic);
    // It's kept away from the song: what's beside the song is found by its whole path (0247).
    std::map<std::string, std::string> whole;
    for (auto& path : projecttools::referencedFiles (t))
        if (! kf::File::isAbsolutePath (path)) whole[path] = resolve (path).getFullPathName().toStdString();
    projecttools::replaceFiles (t, whole);
    const auto f = templateFile (name);
    if (! f.replaceWithText (kf::String (file::save (t)))) { say ("The template couldn't be saved.", true); return false; }
    say ("Saved the template " + name.quoted() + ".");
    return true;
}

bool Controller::newFromTemplate (const kf::File& f)
{
    std::string error;
    auto loaded = file::load (f.loadFileAsString().toStdString(), &error);
    if (! loaded) { say (kf::String (error), true); return false; }
    if (edit::overTrackLimit (*loaded)) { refuseTooManyTracks(); return false; }   // 0088
    engine.stop();
    engine.newSong();
    project = std::move (*loaded);
    project.workSeconds = 0;   // a new song from a template starts its own time
    beginWorkClock();
    refileEffects (project, engine.plugins());
    history.clear();
    file = kf::File();
    dirty = false;
    focusTrack = project.tracks.empty() ? 0 : project.tracks.front().id;
    selectedTracks.clear();
    if (focusTrack) selectedTracks.push_back (focusTrack);
    selectedClip = 0;
    selectedNotes.clear();
    cursor = 0;
    anotherSong();
    syncEngine();
    say ("New project from the template " + f.getFileNameWithoutExtension().quoted() + ".");
    return true;
}

bool Controller::exportXml (const kf::File& f)
{
    auto seconds = [this] (const std::string& path)
    {
        double s = 0, sr = 0;
        int ch = 0;
        return AudioCache::describe (resolve (path), s, sr, ch) ? s : 0.0;
    };
    // Paths in the XML are absolute: the other program doesn't know the project's folder.
    Project copy = project;
    std::map<std::string, std::string> absolute;
    for (auto& p : projecttools::referencedFiles (project)) absolute[p] = resolve (p).getFullPathName().toStdString();
    projecttools::replaceFiles (copy, absolute);
    if (! f.replaceWithText (kf::String (projecttools::fcpXml (copy, seconds, 25)))) { say ("The XML couldn't be written.", true); return false; }
    say ("Exported the audio clips as Final Cut XML: " + f.getFileName() + ". MIDI clips aren't included.");
    return true;
}

bool Controller::importXml (const kf::File& f)
{
    auto xml = kf::parseXML (f);
    if (! xml || ! xml->hasTagName ("xmeml")) { say ("The file isn't a Final Cut XML.", true); return false; }
    auto* sequence = xml->getChildByName ("sequence");
    if (! sequence) sequence = xml->getChildByName ("project") ? xml->getChildByName ("project")->getChildByName ("children")->getChildByName ("sequence") : nullptr;
    if (! sequence) { say ("The XML has no sequence.", true); return false; }
    const double fps = kf::largest (1.0, sequence->getChildByName ("rate") ? sequence->getChildByName ("rate")->getChildElementAllSubText ("timebase", "25").getDoubleValue() : 25.0);
    auto* audio = sequence->getChildByName ("media") ? sequence->getChildByName ("media")->getChildByName ("audio") : nullptr;
    if (! audio) { say ("The XML has no audio.", true); return false; }
    std::map<kf::String, kf::String> filePaths;
    int clips = 0;
    const bool imported = apply ("Import XML", [&] (Project& p)
    {
        int index = 0;
        for (auto* track : audio->getChildWithTagNameIterator ("track"))
        {
            const Id t = edit::addTrack (p, TrackKind::Track, "XML " + std::to_string (++index));
            for (auto* item : track->getChildWithTagNameIterator ("clipitem"))
            {
                auto* fileEl = item->getChildByName ("file");
                if (! fileEl) continue;
                const auto id = fileEl->getStringAttribute ("id");
                if (auto* url = fileEl->getChildByName ("pathurl"))
                {
                    auto path = kf::URL::removeEscapeChars (kf::String (url->getAllSubText().trim().fromFirstOccurrenceOf ("file://", false, true)));
                    if (path.startsWith ("localhost")) path = path.fromFirstOccurrenceOf ("localhost", false, false);
                    // file:///C:/Media/a.wav is C:\Media\a.wav on Windows (0129).
                    if (path.length() > 2 && path[0] == '/' && path[2] == ':') path = path.substring (1);
                   #if KF_WINDOWS
                    path = path.replaceCharacter ('/', '\\');
                   #endif
                    filePaths[id] = path;
                }
                const auto path = filePaths[id];
                if (path.isEmpty()) continue;
                const double start = item->getChildElementAllSubText ("start", "0").getDoubleValue() / fps;
                const double end = item->getChildElementAllSubText ("end", "0").getDoubleValue() / fps;
                const double in = item->getChildElementAllSubText ("in", "0").getDoubleValue() / fps;
                if (end <= start || start < 0) continue;
                Clip c;
                c.kind = Clip::Kind::Audio;
                c.name = item->getChildElementAllSubText ("name", {}).toStdString();
                c.start = p.tempo.tickAt (start);
                c.length = kf::largest<Tick> (1, p.tempo.tickAt (end) - c.start);
                c.audio.file = path.toStdString();
                c.audio.sourceStart = in;
                c.audio.sourceLength = end - start;
                double seconds = 0, sr = 0;
                int ch = 0;
                if (AudioCache::describe (kf::File (kf::String (path)), seconds, sr, ch)) { c.audio.fileSampleRate = sr; c.audio.fileChannels = ch; }
                edit::addClip (p, t, c);
                ++clips;
            }
        }
    });
    if (! imported) return false;
    say ("Imported " + kf::String (clips) + " clips from " + f.getFileName() + ".", false, true);
    return clips > 0;
}

bool Controller::exportBatch (const kf::File& folder, const Batch& b)
{
    folder.createDirectory();
    const kf::String song = hasPlace() ? file.getFileNameWithoutExtension() : kf::String ("Mix");
    Engine::RenderOptions o;
    o.start = project.loop.on ? project.tempo.secondsAt (project.loop.start) : 0.0;
    o.end = project.loop.on ? project.tempo.secondsAt (project.loop.end) : project.tempo.secondsAt (project.songEnd());
    o.tail = 0;
    o.ringOut = b.ringOut;
    o.secondPass = b.secondPass;
    bool ok = true;
    int made = 0;
    // What each has to say, said at the end with the rest: all that was, was how many (0228).
    kf::String clipping, folded, rates;
    double overDb = 0;
    int clip = 0;
    std::vector<kf::String> failed;
    kf::String stemsSaid;
    const auto exportOne = [&] (const kf::File& f, bool everyTrack)
    {
        if (! exportAudio (f, o, everyTrack)) { ok = false; failed.push_back (f.getFileName() + ": " + message); return; }
        ++made;
        stemsSaid += exportSaid.stems;
        if (exportSaid.overDb > 0)
        {
            clipping += (clip++ == 0 ? "" : " and ") + f.getFileName();
            overDb = kf::largest (overDb, exportSaid.overDb);
        }
        folded = folded.isEmpty() ? exportSaid.folded : folded;
        if (! rates.contains (exportSaid.rate)) rates += exportSaid.rate;
    };
    if (b.mixWav) { o.format = "wav"; exportOne (folder.getChildFile (song + ".wav"), false); }
    if (b.mixMp3) { o.format = "mp3"; exportOne (folder.getChildFile (song + ".mp3"), false); }
    // The mix at a loudness is a file of its own, the plain ones left as they are (UAT 23 December).
    kf::String loud;
    if (b.loudness < 0)
    {
        o.format = "wav";
        o.loudnessTarget = b.loudness;
        exportOne (folder.getChildFile (song + " (" + kf::String (kf::roundToInt (b.loudness)) + " LUFS).wav"), false);
        o.loudnessTarget = 0;
        loud = engine.lastExportLoudness < b.loudness - 0.2
                 ? " The one at " + kf::String (kf::roundToInt (b.loudness)) + " LUFS came to " + ui::number (engine.lastExportLoudness, 1) + ": any louder, its peaks would go over " + ui::number (o.truePeakCeiling, 0) + " dBTP."
                 : " The mix for streaming is at " + ui::number (engine.lastExportLoudness, 1) + " LUFS.";
    }
    if (b.stems)
    {
        auto stemsFolder = folder.getChildFile ("Tracks");
        stemsFolder.createDirectory();
        o.format = "wav";
        exportOne (stemsFolder.getChildFile (song + ".wav"), true);
    }
    if (b.midi)
    {
        if (exportMidi (folder.getChildFile (song + ".mid"))) ++made;
        else { ok = false; failed.push_back (song + ".mid: " + message); }
    }
    // Each that wasn't made, not only what the last one said (0248).
    if (! ok) say ("Exported " + kf::String (made) + " of " + kf::String (made + (int) failed.size()) + " into " + folder.getFullPathName() + ". " + kf::join (failed, " ") + stemsSaid, true);
    if (ok) say ("Exported " + kf::String (made) + (made == 1 ? " thing" : " things") + " into " + folder.getFullPathName() + "." + loud
                 + (clip == 0 ? kf::String() : " " + clipping + (clip > 1 ? " clip: their" : " clips: its") + " loudest moment is "
                        + ui::number (overDb, 1) + " dB over full scale. Turn the master down.") + stemsSaid + folded + rates, clip > 0);
    return ok;
}

bool Controller::importVideo (const kf::File& f, Tick at)
{
    if (! f.existsAsFile()) return false;
    const auto path = f.getFullPathName().toStdString();
    apply ("Import Video", [path, at] (Project& p) { p.video.file = path; p.video.start = at; });
    // Its sound, on a track of its own, if the Mac can read it.
    const Id t = addTrack (TrackKind::Track, f.getFileNameWithoutExtension() + " Sound");
    const bool sound = importFile (f, t, at);
    if (! sound) apply ("Remove Empty Track", [t] (Project& p) { edit::removeTrack (p, t); });
    zoneTab = ZoneTab::Video;
    say ("Video added at the cursor, in the Video tab." + kf::String (sound ? " Its sound is on a new track." : " Its sound couldn't be read. Import the sound separately as WAV."), ! sound);
    return true;
}

//==============================================================================
// MusicXML (decision 0057).
bool Controller::exportMusicXml (const kf::File& f, bool everyTrack)
{
    // The chosen tracks that have MIDI, or every track that has.
    auto hasMidi = [] (const Track& t) { for (auto& cl : t.clips()) if (cl.isMidi()) return true; return false; };
    std::vector<Id> ids;
    for (auto& t : project.tracks)
        if (hasMidi (t) && ! everyTrack && std::find (selectedTracks.begin(), selectedTracks.end(), t.id) != selectedTracks.end()) ids.push_back (t.id);
    if (ids.size() < 2)
    {
        ids.clear();
        for (auto& t : project.tracks) if (hasMidi (t)) ids.push_back (t.id);
    }
    if (ids.empty()) { say ("No MIDI clips to export as notation.", true); return false; }
    musicxml::WriteOptions options;
    options.clean = cleanMusicXml;   // decision 0160
    if (! f.replaceWithText (kf::String::fromUTF8 (musicxml::write (project, ids, options).c_str())))
    {
        say ("The MusicXML file couldn't be written.", true);
        return false;
    }
    say ("Exported " + kf::String ((int) ids.size()) + (ids.size() == 1 ? " track" : " tracks") + " as MusicXML: " + f.getFileName()
         + (cleanMusicXml ? kf::String (". The timing is cleaned up for the page: straight or triplets, beat by beat, with the CC1 line's dynamics.")
                          : kf::String (". Notes are squared to 1/32s for the page.")));
    return true;
}

bool Controller::importMusicXml (const kf::File& f)
{
    kf::String text;
    if (f.hasFileExtension ("mxl"))
    {
        // Zipped: the score is the file META-INF/container.xml names, or the first one outside META-INF.
        kf::ZipFile zip (f);
        kf::String inner;
        if (auto* c = zip.getEntry ("META-INF/container.xml"))
            if (auto in = zip.createStreamForEntry (*c))
                if (auto xml = parseXML (in->readEntireStreamAsString()))
                    if (auto* rootfiles = xml->getChildByName ("rootfiles"))
                        if (auto* rf = rootfiles->getChildByName ("rootfile")) inner = rf->getStringAttribute ("full-path");
        for (int i = 0; inner.isEmpty() && i < zip.getNumEntries(); ++i)
        {
            const auto name = zip.getEntry (i)->filename;
            if (! name.startsWith ("META-INF") && (name.endsWithIgnoreCase (".xml") || name.endsWithIgnoreCase (".musicxml"))) inner = name;
        }
        if (auto* e = zip.getEntry (inner))
            if (auto in = zip.createStreamForEntry (*e)) text = in->readEntireStreamAsString();
        if (text.isEmpty()) { say ("No score found in " + f.getFileName() + ".", true); return false; }
    }
    else text = f.loadFileAsString();

    const auto score = musicxml::read (text.toStdString());
    if (! score.ok) { say (kf::String (score.error), true); return false; }

    // Into an empty song, the score's tempo, time signatures and key come too;
    // into one with music in it, the parts go in at the bar the cursor is in.
    bool empty = true;
    for (auto& t : project.tracks) if (! t.clips().empty()) empty = false;
    const Tick at = empty ? 0 : project.tempo.barStart (project.tempo.barAt (cursor));
    std::vector<Id> made;
    const bool done = apply ("Import MusicXML", [&] (Project& p)
    {
        if (empty)
        {
            if (! score.tempos.empty()) p.tempo.setTempos (score.tempos);
            if (! score.meters.empty()) p.tempo.setMeters (score.meters);
            if (score.key) p.scale = *score.key;
            if (! score.title.empty() && p.metadata.title.empty()) p.metadata.title = score.title;
        }
        Id after = focusTrack;
        for (auto& part : score.parts)
        {
            const Id t = edit::addTrack (p, TrackKind::Track, part.name, after);
            after = t;
            if (auto* tr = p.track (t); tr && edit::newTrackColour() == nullptr) tr->colour = theme::trackColours()[(int) (made.size() + p.tracks.size()) % theme::trackColours().size()].getARGB();
            const Id clip = edit::addMidiClip (p, t, at, std::max<Tick> (score.length, PPQ * 4));
            if (auto* cl = p.clip (clip)) { cl->name = part.name; for (auto n : part.notes) edit::addNote (p, clip, n); }
            made.push_back (t);
        }
    });
    if (! done) return false;
    if (! made.empty()) selectTracks (made);
    say ("Imported " + kf::String ((int) made.size()) + (made.size() == 1 ? " part" : " parts") + " from " + f.getFileName()
         + ", each on a track of its own. Add an instrument to hear them" + (empty ? kf::String (". The score's tempo, time signatures and key came too.") : kf::String (".")), false, true);
    return true;
}

//==============================================================================
// Articulation maps (decision 0072).
kf::File Controller::articulationLibraryFile() const
{
    const auto folder = articulationFolder != kf::File() ? articulationFolder : engine.plugins().listFile().getParentDirectory();
    return folder.getChildFile ("Articulation Maps.json");
}

std::vector<ArticulationMap> Controller::articulationLibrary() const
{
    // Read again only when the file changed: with a folder of maps imported it can hold thousands (0185).
    const auto f = articulationLibraryFile();
    auto& k = libraryCache;
    if (k.file == f && k.size == f.getSize() && k.modified == f.getLastModificationTime()) return k.maps;
    k.maps = articulations::loadLibrary (f.loadFileAsString().toStdString());
    k.file = f;
    k.size = f.getSize();
    k.modified = f.getLastModificationTime();
    return k.maps;
}

void Controller::saveArticulationLibrary (const std::vector<ArticulationMap>& maps)
{
    const auto f = articulationLibraryFile();
    f.getParentDirectory().createDirectory();
    const auto part = f.getSiblingFile (f.getFileName() + ".part");
    if (part.replaceWithText (kf::String (articulations::saveLibrary (maps))) && part.moveFileTo (f))
    {
        libraryCache = { f, f.getLastModificationTime(), f.getSize(), maps };
        return;
    }
    libraryCache.size = -1;
    say ("The articulation maps couldn't be saved to " + own (f.getFullPathName()) + ".", true);
}

namespace
{
// Every map file in a folder and its folders (0185), in order.
std::vector<kf::File> mapFilesIn (const kf::File& folder)
{
    std::vector<kf::File> found;
    for (const auto& f : folder.findChildFiles (kf::File::findFiles, true))
        if (articulations::isMapFile (f.getFileName().toStdString()) && ! f.isHidden())
            found.push_back (f);
    std::sort (found.begin(), found.end());
    return found;
}

} // namespace

int Controller::countArticulationFiles (const std::vector<kf::File>& chosen)
{
    int n = 0;
    for (auto& f : chosen) n += f.isDirectory() ? (int) mapFilesIn (f).size() : 1;
    return n;
}

Controller::ReadMaps Controller::readArticulationFiles (const std::vector<kf::File>& chosen)
{
    ReadMaps r;
    auto readOne = [&r] (const kf::File& f, const kf::String& folder, bool inFolder)
    {
        const auto got = articulations::import (f.loadFileAsString().toStdString(), f.getFileName().toStdString());
        if (! got.error.empty() || got.maps.empty())
        {
            // In a folder, a .plist that isn't an articulation set is only something else kept there.
            if (inFolder) ++r.notMaps;
            else r.problems.push_back (f.getFileName() + ": " + (got.error.empty() ? kf::String ("no maps in it") : kf::String (got.error)));
            return;
        }
        for (auto m : got.maps)
        {
            if (m.name.empty()) m.name = f.getFileNameWithoutExtension().toStdString();
            m.id = 0;
            m.folder = folder.toStdString();
            r.maps.push_back (std::move (m));
        }
    };
    for (const kf::File f : chosen)
    {
        r.from.push_back (f.getFileName());
        if (! f.isDirectory()) { readOne (f, {}, false); continue; }
        // Where each was, from the folder chosen down: "Art Conductor/Spitfire/Albion ONE".
        const auto above = f.getParentDirectory();
        for (auto& file : mapFilesIn (f))
            readOne (file, file.getParentDirectory().getRelativePathFrom (above).replaceCharacter ('\\', '/'), true);
    }
    return r;
}

int Controller::addToArticulationLibrary (const ReadMaps& r)
{
    auto library = articulationLibrary();
    const int read = (int) r.maps.size();
    articulations::merge (library, r.maps);
    if (read > 0) saveArticulationLibrary (library);
    std::vector<kf::String> names;
    for (auto& m : r.maps)
    {
        if (names.size() == 6) { names.push_back (kf::String (read - 6) + " more"); break; }
        names.push_back (kf::String (m.name) + " (" + kf::String ((int) m.articulations.size()) + ")");
    }
    kf::String skipped;
    if (r.notMaps > 0) skipped = " " + kf::String (r.notMaps) + (r.notMaps == 1 ? " file there wasn't a map." : " files there weren't maps.");
    if (read > 0)
    {
        bool folders = false;
        for (auto& m : r.maps) folders |= ! m.folder.empty();
        const kf::String what = folders ? "Imported " + kf::String (read) + (read == 1 ? " map" : " maps") + " from " + kf::join (r.from, ", ")
                                          + ", each kept in its folder: " + kf::join (names, ", ")
                                    : "Imported " + kf::join (names, ", ");
        say (what + ". Choose one for a track from the piano roll's Velocity menu"
             + (r.problems.empty() ? kf::String (".") : ". Not read: " + kf::join (r.problems, "; ")) + skipped, ! r.problems.empty());
    }
    else if (! r.problems.empty())
        say ("Nothing was imported. " + kf::join (r.problems, "; "), true);
    else
        say ("No articulation maps were found in " + kf::join (r.from, ", ") + " (Cubase expression maps, Logic articulation sets or Reaticulate banks)." + skipped, true);
    return read;
}

int Controller::importArticulationMaps (const std::vector<kf::File>& files)
{
    return addToArticulationLibrary (readArticulationFiles (files));
}

void Controller::useArticulationMap (Id track, const ArticulationMap& map)
{
    apply ("Articulation Map", [&] (Project& p)
    {
        auto* t = p.track (track);
        if (! t) return;
        Id id = 0;
        for (auto& m : p.articulationMaps)
            if (m.name == map.name && m.articulations == map.articulations) id = m.id;
        if (id == 0)
        {
            auto copy = map;
            copy.id = id = p.newId();
            p.articulationMaps.push_back (copy);
        }
        t->articulationMap = id;
    });
}

bool Controller::setArticulationDelay (const std::string& name, const std::set<int>& which, double ms, const std::string* folder)
{
    ms = kf::limit (-1000.0, 1000.0, ms);
    bool found = false;
    auto library = articulationLibrary();
    bool inLibrary = false;
    for (auto& m : library)
        if (m.name == name && (folder == nullptr || m.folder == *folder))
            for (int i : which)
                if (i >= 0 && i < (int) m.articulations.size()) { m.articulations[(size_t) i].delayMs = ms; inLibrary = true; }
    if (inLibrary) { saveArticulationLibrary (library); found = true; }
    bool inSong = false;
    for (auto& m : project.articulationMaps) inSong |= m.name == name;
    if (inSong)
    {
        apply ("Articulation Delay", [&] (Project& p)
        {
            for (auto& m : p.articulationMaps)
                if (m.name == name)
                    for (int i : which)
                        if (i >= 0 && i < (int) m.articulations.size()) m.articulations[(size_t) i].delayMs = ms;
        });
        found = true;
    }
    if (found)
        say (kf::String (which.size() == 1 ? "The articulation" : "The articulations") + " of " + kf::String (name).quoted() + " now play "
             + (ms == 0 ? kf::String ("on time") : ui::number (std::abs (ms), 0) + (ms < 0 ? " ms early" : " ms late")) + ".", false, inSong);
    else sendChangeMessage();
    return found;
}

//==============================================================================
// DAWproject (decision 0077).
namespace
{
// A sound file as a DAWproject carries it: backwards, louder or upside down (0225).
bool writeChanged (const kf::File& from, const kf::File& to, const dawproject::Written::Changed& how)
{
    auto reader = audiofile::open (from);
    if (! reader || reader->lengthInSamples > std::numeric_limits<int>::max() - 8) return false;
    const int frames = (int) reader->lengthInSamples;
    kf::audio::Buffer<float> b ((int) reader->numChannels, frames);
    if (! audiofile::read (*reader, b, 0, frames, 0, true, true)) return false;
    if (how.reversed) b.reverse (0, frames);
    if (how.gain != 1.0)
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            auto* s = b.getWritePointer (c);
            for (int i = 0; i < frames; ++i) s[i] = (float) (s[i] * how.gain);
        }
    to.deleteFile();
    auto writer = audiofile::floatWav (to, reader->sampleRate, b.getNumChannels());
    return writer && audiofile::writeWhole (*writer, b, 0, frames);
}
} // namespace

bool Controller::exportDawProject (const kf::File& f, dawproject::Program program)
{
    storeDeviceStates();
    auto found = [this] (const std::string& audio)
    {
        Clip probe;
        probe.kind = Clip::Kind::Audio;
        probe.audio.file = audio;
        return fileOf (probe, false);
    };
    // What the core can't know: how long a file is, and a plug-in as other programs know it (0225).
    dawproject::Options options;
    // Cubase alone needs loops, bent warps and the master spelled out: the rest get them as they are (0227).
    const bool cubase = program == dawproject::Program::cubase;
    options.program = program;
    options.spelledOut = cubase;
    std::map<std::string, double> lengths;
    options.fileSeconds = [&] (const std::string& audio)
    {
        const auto [it, fresh] = lengths.try_emplace (audio, 0.0);
        if (fresh)
            if (const auto reader = audiofile::open (found (audio)); reader && reader->sampleRate > 0) it->second = (double) reader->lengthInSamples / reader->sampleRate;
        return it->second;
    };
    std::map<std::pair<kf::String, int>, kf::String> ids;
    options.plugin = [&] (const Device& d)
    {
        dawproject::PluginForOthers o;
        const bool vst3 = d.plugin.format == "VST3", clap = d.plugin.format == "CLAP";
        kf::plugins::Description desc;
        if (! (vst3 || clap) || ! PluginManager::descriptionFor (d.plugin, desc)) return o;
        const auto [it, fresh] = ids.try_emplace ({ desc.fileOrIdentifier, desc.uniqueId });
        // One that crashed, or is turned off by hand, isn't loaded to be asked.
        if (fresh && ! engine.plugins().isBlocked (desc.fileOrIdentifier)) it->second = vst3 ? vst3::classId (desc) : clap::idOf (desc);
        o.id = it->second.toStdString();
        if (auto* playing = engine.deviceInstance (d.id))
        {
            int index = 0;
            for (auto* knob : playing->getParameters())
            {
                if (auto* its = dynamic_cast<kf::plugins::PluginParameter*> (knob); its && its->getParameterID().isNotEmpty()) o.parameters[index] = its->getParameterID().toStdString();
                ++index;
            }
        }
        if (std::string state; vst3 && kf::base64::blockFromText (kf::String (d.state.str()), state))
        {
            o.extension = "vstpreset";
            o.preset = vst3::presetFromState (state, it->second);
        }
        return o;
    };
    const auto w = dawproject::write (project, KALIBRE_VERSION, options);
    kf::ZipFile::Builder zip;
    auto text = [&zip] (const std::string& s, const kf::String& path) { zip.addEntry (s, 9, path, kf::Time::now()); };
    text (w.projectXml, "project.xml");
    text (w.metadataXml, "metadata.xml");
    int missing = 0;
    // Made for this, gone once the zip's written.
    struct Made { std::vector<kf::File> files; ~Made() { for (auto& x : files) x.deleteFile(); } } made;
    for (auto& [path, file] : w.audio)
    {
        auto src = found (file);
        if (const auto how = w.changed.find (path); how != w.changed.end() && src.existsAsFile())
        {
            made.files.push_back (f.getSiblingFile (f.getFileName() + "." + kf::String ((int) made.files.size()) + ".part.wav"));
            if (! writeChanged (src, made.files.back(), how->second)) { say ("The DAWproject couldn't be written to " + f.getFullPathName() + ".", true); return false; }
            src = made.files.back();
        }
        if (src.existsAsFile()) zip.addFile (src, 0, kf::String (path));
        else ++missing;
    }
    if (! w.kalibreXml.empty()) text (w.kalibreXml, dawproject::kalibreXmlPath);
    for (auto& [path, bytes] : w.files) zip.addEntry (bytes, 9, kf::String (path), kf::Time::now());
    if (! w.kalibreAutomation.empty())
    {
        zip.addEntry (w.kalibreAutomation, 9, dawproject::kalibreAutomationPath, kf::Time::now());
    }
    for (auto& [path, state] : w.states)
    {
        std::string bytes;
        if (kf::base64::blockFromText (kf::String (state), bytes)) zip.addEntry (std::move (bytes), 9, kf::String (path), kf::Time::now());
    }
    const auto part = f.getSiblingFile (f.getFileName() + ".part");
    part.deleteFile();
    {
        kf::FileOutputStream out (part);
        if (! out.openedOk() || ! zip.writeToStream (out, nullptr))
        {
            say ("The DAWproject couldn't be written to " + f.getFullPathName() + ".", true);
            return false;
        }
    }
    if (! part.moveFileTo (f)) { say ("The DAWproject couldn't be written to " + f.getFullPathName() + ".", true); return false; }
    kf::String msg = "Exported " + f.getFileName() + (cubase ? ", for Cubase" : "") + ": the tracks, mix, tempo, markers, sections (as markers), clips, audio, plug-ins, automation and warping.";
    if (! project.chords.empty()) msg << " Typed chords aren't included.";
    if (! w.leftOut.empty()) msg << " Not carried: " << kf::join (std::vector<kf::String> (w.leftOut.begin(), w.leftOut.end()), "; ") << ".";
    if (missing > 0) msg << " " << missing << " missing audio files were left out.";
    // It has no place for the rate, and some programs open it at 44.1 kHz whatever the song's is (0229).
    msg << " In the other program, set the sample rate to " << ui::kiloHertz (project.sampleRate > 0 ? project.sampleRate : engine.sampleRate()) << ".";
    say (msg, missing > 0);
    return true;
}

// A DAWproject read, its audio out of the zip beside it and its plug-ins matched to
// this computer's: for Open a DAWproject… and Import DAWproject Tracks… (0174).
std::optional<Project> Controller::readDawProject (const kf::File& f, int& unmatched, std::vector<std::string>& leftOut, std::map<std::string, int>& withoutSettings)
{
    kf::ZipFile zip (f);
    auto entryText = [&zip] (const kf::String& name) -> std::string
    {
        if (auto* e = zip.getEntry (name))
            if (auto in = zip.createStreamForEntry (*e))
            {
                std::string bytes;
                in->readIntoString (bytes);
                return kf::textFromBytes (bytes).toStdString();   // whatever it's written in: bytes that aren't UTF-8 couldn't be saved again (0220)
            }
        return {};
    };
    // Kalibre's own copy, where the song isn't quite the one other programs get (0225).
    const auto own = entryText (dawproject::kalibreXmlPath);
    const auto xml = own.empty() ? entryText ("project.xml") : own;
    if (xml.empty()) { say (f.getFileName() + " isn't a DAWproject: it has no project.xml.", true); return std::nullopt; }
    auto r = dawproject::read (xml, entryText ("metadata.xml"), entryText (dawproject::kalibreAutomationPath));
    if (! r.ok) { say (kf::String (r.error), true); return std::nullopt; }
    auto& p = r.project;

    // The audio, out of the zip beside it.
    const auto audioFolder = f.getSiblingFile (f.getFileNameWithoutExtension() + " Audio");
    std::map<std::string, std::string> extracted;
    auto fixAudio = [&] (Clip& c)
    {
        if (c.isMidi() || c.audio.file.empty()) return;
        if (auto it = extracted.find (c.audio.file); it != extracted.end()) { c.audio.file = it->second; return; }
        if (auto* e = zip.getEntry (kf::String (c.audio.file)))
        {
            audioFolder.createDirectory();
            auto dest = audioFolder.getChildFile (kf::File::createLegalFileName (kf::String (c.audio.file).fromLastOccurrenceOf ("/", false, false)));
            if (auto in = zip.createStreamForEntry (*e))
            {
                dest.deleteFile();
                kf::FileOutputStream out (dest);
                if (out.openedOk()) out.writeFromInputStream (*in, -1);
            }
            // Kept as 32-bit float WAV, as all Kalibre's audio (decision 0079).
            if (! audiofile::isFloatWav (dest))
            {
                const auto wav = dest.getSiblingFile (dest.getFileNameWithoutExtension() + ".wav").getNonexistentSibling (false);
                const auto converted = dest.hasFileExtension ("wav") ? dest.getSiblingFile (dest.getFileNameWithoutExtension() + " float.wav") : wav;
                if (audiofile::convertToFloatWav (dest, converted)) { dest.deleteFile(); dest = converted; }
            }
            extracted[c.audio.file] = dest.getFullPathName().toStdString();
            c.audio.file = dest.getFullPathName().toStdString();
        }
    };
    // Plug-ins by name, as this Mac has them; Kalibre's own states from the file.
    const auto known = engine.plugins().known().getTypes();
    unmatched = 0;
    std::vector<Id> bare;   // with no settings in the file
    auto fixDevices = [&] (Track& t)
    {
        for (auto& d : t.devices)
        {
            auto readState = [&] (const std::string& path, bool preset = false)
            {
                if (auto* e = zip.getEntry (kf::String (path)))
                    if (auto in = zip.createStreamForEntry (*e))
                    {
                        std::string bytes;
                        in->readIntoString (bytes);
                        if (preset) bytes = vst3::stateFromPreset (bytes);
                        if (! preset || ! bytes.empty()) d.state = kf::base64::blockToText (bytes).toStdString();
                        return ! bytes.empty();
                    }
                return false;
            };
            // Another program's settings for a VST3 (0225); Kalibre's own copy, when it's there, over them.
            if (auto it = r.presets.find (d.id); it != r.presets.end())
                if (! readState (it->second, true) && zip.getEntry (kf::String (r.kalibreStates[d.id])) == nullptr) r.leftOut.push_back ("the settings of " + d.plugin.name);
            if (auto it = r.states.find (d.id); it != r.states.end()) readState (it->second);
            if (auto it = r.kalibreStates.find (d.id); it != r.kalibreStates.end()) readState (it->second);
            if (d.plugin.format == "Kalibre") continue;
            // Saved without them by the program that made it (0237); ones there but not readable are said above.
            if (d.state.empty() && ! r.presets.contains (d.id)) bare.push_back (d.id);
            const kf::plugins::Description* best = nullptr;
            const kf::String name (d.plugin.name), format (d.plugin.format);
            for (auto& desc : known)
            {
                if (! desc.name.equalsIgnoreCase (name)) continue;
                if (desc.pluginFormatName == format) { best = &desc; break; }
                if (! best) best = &desc;
            }
            // Named by the other program (Studio Pro's second is "SINE Player 2"): by its own id, else without the number (0241).
            if (const int uid = best != nullptr ? 0 : format == "VST3" ? vst3::uidOf (kf::String (d.plugin.identifier))
                                                    : format == "CLAP" && ! d.plugin.identifier.empty() ? clap::idNumber (d.plugin.identifier.c_str()) : 0; uid != 0)
                for (auto& desc : known) if (best == nullptr && desc.uniqueId == uid && desc.pluginFormatName == format) best = &desc;
            if (const auto number = name.fromLastOccurrenceOf (" ", false, false); best == nullptr && number.isNotEmpty() && number.containsOnly ("0123456789"))
                for (auto& desc : known)
                    if (best == nullptr && desc.pluginFormatName == format && desc.name.equalsIgnoreCase (name.upToLastOccurrenceOf (" ", false, false).trim())) best = &desc;
            if (best) d.plugin = PluginManager::refFor (*best);
            else ++unmatched;
        }
    };
    for (auto& t : p.tracks)
    {
        for (auto& c : t.clips()) fixAudio (c);
        fixDevices (t);
    }
    fixDevices (p.master);
    // SINE Players named after their tracks' instruments get them (0241); the rest open empty.
    const auto sines = patchsources::sineByName (*this, p, bare);
    sines.give (p);
    for (auto id : bare)
        if (const auto* d = p.device (id); d != nullptr && d->state.empty()) ++withoutSettings[d->plugin.name];
    leftOut = r.leftOut;
    for (auto& library : sines.away) leftOut.push_back ("SINE's " + library.toStdString() + " (its samples aren't found)");
    return std::move (p);
}

kf::String Controller::saidWithoutSettings (const std::map<std::string, int>& each)
{
    if (each.empty()) return {};
    int n = 0;
    std::vector<std::pair<int, std::string>> most;
    for (auto& [name, count] : each) { n += count; most.emplace_back (-count, name); }
    std::sort (most.begin(), most.end());   // those there are most of first
    std::vector<kf::String> names;
    for (size_t i = 0; i < most.size() && i < 3; ++i) names.push_back (kf::String (most[i].second));
    if (most.size() > 3) names.push_back (kf::String ((int) most.size() - 3) + " more");
    return " " + kf::String (n) + (n == 1 ? " plug-in has" : " plug-ins have") + " no settings in the file and " + (n == 1 ? "opens" : "open") + " empty: " + kf::join (names, ", ") + ".";
}

bool Controller::importDawProject (const kf::File& f)
{
    int unmatched = 0;
    std::vector<std::string> leftOut;
    std::map<std::string, int> withoutSettings;
    auto read = readDawProject (f, unmatched, leftOut, withoutSettings);
    if (! read) return false;
    auto& p = *read;
    if (edit::overTrackLimit (p)) { refuseTooManyTracks(); return false; }   // 0088

    engine.stop();
    engine.newSong();
    project = std::move (p);
    beginWorkClock();
    refileEffects (project, engine.plugins());
    history.clear();
    file = kf::File();
    dirty = true;
    focusTrack = project.tracks.empty() ? 0 : project.tracks.front().id;
    selectedTracks.clear();
    if (focusTrack) selectedTracks.push_back (focusTrack);
    selectedClip = 0;
    selectedClips.clear();
    selectedNotes.clear();
    cursor = 0;
    anotherSong();
    syncEngine();
    kf::String msg = "Opened " + f.getFileName() + " as a new song (save it to keep it).";
    if (unmatched > 0) msg << " " << unmatched << (unmatched == 1 ? " plug-in isn't" : " plug-ins aren't") << " on this " << ui::words().computer << ".";
    msg << saidWithoutSettings (withoutSettings);
    if (! leftOut.empty())
    {
        std::vector<kf::String> left (leftOut.begin(), leftOut.end());
        msg << " Not carried: " << kf::join (left, "; ") << ".";
    }
    say (msg, unmatched > 0);
    sendChangeMessage();
    return true;
}

// Import DAWproject Tracks… (0174): its tracks, folders and returns, with their clips,
// plug-ins, sends and automation, added after this song's tracks, one undo step. The
// song's own tempo, key and master stay; clips land on the same bars and beats.
// Several files at once, one after another, in one undo step; their plug-ins turned
// off when asked, their settings kept; nothing chosen, so they load only as needed (0188).
bool Controller::importDawProjectTracks (const kf::File& f, bool turnedOff)
{
    return importDawProjectTracks (std::vector<kf::File> { f }, turnedOff);
}

bool Controller::importDawProjectTracks (const std::vector<kf::File>& files, bool turnedOff)
{
    struct Read { kf::File file; Project from; std::vector<Track> tracks; };
    std::vector<Read> reads;
    int unmatched = 0;
    std::set<std::string> leftOut;
    std::vector<kf::String> empty;
    std::map<std::string, int> withoutSettings;
    for (auto& f : files)
    {
        int missing = 0;
        std::vector<std::string> left;
        auto read = readDawProject (f, missing, left, withoutSettings);
        if (! read) continue;   // it said why
        std::vector<Track> tracks;
        for (auto& t : read->tracks) if (t.kind != TrackKind::Master && t.kind != TrackKind::Cue) tracks.push_back (t);
        if (tracks.empty()) { empty.push_back (f.getFileName()); continue; }
        if (turnedOff)
            for (auto& t : tracks)
                for (auto& d : t.devices) d.active = false;   // the state read from the file stays
        unmatched += missing;
        leftOut.insert (left.begin(), left.end());
        reads.push_back ({ f, std::move (*read), std::move (tracks) });
    }
    if (reads.empty())
    {
        if (! empty.empty()) say (kf::join (empty, ", ") + (empty.size() == 1 ? " has" : " have") + " no tracks to import.", true);
        return false;
    }
    std::vector<Id> made;
    int joinedFolders = 0;
    if (! apply ("Import DAWproject Tracks", [&] (Project& p)
    {
        for (auto& r : reads)
        {
            // Alias clips (0037) linked among themselves, never to this song's or another file's; takes numbered afresh.
            std::map<Id, Id> links;
            for (auto& t : r.tracks)
                for (auto& v : t.versions)
                {
                    for (auto& c : v.clips) if (c.link != 0) { if (! links.count (c.link)) links[c.link] = p.newId(); c.link = links[c.link]; }
                    for (auto& take : v.takes) { const Id old = take.id; take.id = p.newId(); for (auto& seg : v.comp) if (seg.take == old) seg.take = take.id;
                                                 for (auto& c : take.clips) c.id = p.newId(); }
                }
            int joined = 0;
            const auto added = presets::insert (p, r.tracks, r.from.articulationMaps, 0, 0, false, true, &joined);
            made.insert (made.end(), added.begin(), added.end());
            joinedFolders += joined;
        }
    })) return false;
    if (made.empty()) return false;
    // Nothing chosen: with Load Instruments Only When Needed, tracks with nothing to play wait
    // unloaded. Chosen, every one would load at once (a template too big for a laptop, 0188).
    kf::String msg = "Added " + kf::String ((int) made.size()) + (made.size() == 1 ? " track" : " tracks") + " from "
               + (reads.size() == 1 ? reads.front().file.getFileName() : kf::String ((int) reads.size()) + " DAWprojects")
               + ", on the same bars and beats, after this song's.";
    if (turnedOff) msg << " Their plug-ins are off, their settings kept: choose tracks and Track > Activate Plug-ins to hear them.";
    else if (adaptiveLoading) msg << " Their instruments load as each track is chosen or given clips.";
    if (joinedFolders > 0)
        msg << " " << joinedFolders << (joinedFolders == 1 ? " folder was" : " folders were") << " already here by name: their tracks went into this song's.";
    const double ours = project.tempo.bpmAt (0);
    for (auto& r : reads)
        if (const double theirs = r.from.tempo.bpmAt (0); std::abs (theirs - ours) > 0.01)
        {
            msg << " " << (reads.size() == 1 ? kf::String ("Its") : r.file.getFileNameWithoutExtension() + "'s") << " tempo was " << ui::number (theirs, 2)
                << " BPM; this song's (" << ui::number (ours, 2) << ") is kept, so audio that isn't warped may not line up.";
            break;
        }
    if (unmatched > 0) msg << " " << unmatched << (unmatched == 1 ? " plug-in isn't" : " plug-ins aren't") << " on this " << ui::words().computer << ".";
    if (! empty.empty()) msg << " " << kf::join (empty, ", ") << (empty.size() == 1 ? " has" : " have") << " no tracks.";
    msg << saidWithoutSettings (withoutSettings);
    if (! leftOut.empty())
    {
        std::vector<kf::String> left (leftOut.begin(), leftOut.end());
        msg << " Not carried: " << kf::join (left, "; ") << ".";
    }
    say (msg, unmatched > 0, true);
    sendChangeMessage();
    return true;
}

} // namespace kal
