#include "ProjectTools.h"
#include "ProjectFile.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
#include <cstdio>
#include <memory>

namespace kal::projecttools
{

namespace
{
template <typename F> void forEachFile (Project& p, F f)
{
    auto clipFiles = [&] (Clip& c)
    {
        if (c.isMidi()) return;
        f (c.audio.file);
        f (c.audio.renderedFile);
    };
    for (auto& t : p.tracks)
    {
        for (auto& v : t.versions)
        {
            for (auto& c : v.clips) clipFiles (c);
            for (auto& tk : v.takes) for (auto& c : tk.clips) clipFiles (c);
        }
        f (t.frozenFile);
        for (auto& m : t.modulators) f (m.tableFile);
    }
    f (p.master.frozenFile);
    f (p.video.file);
}

std::string lower (std::string s)
{
    std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char ch) { return (char) std::tolower (ch); });
    return s;
}

std::string escape (const std::string& s)
{
    std::string out;
    for (char ch : s)
        switch (ch)
        {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += ch;
        }
    return out;
}

std::string pathUrl (const std::string& path)
{
    std::string out = "file://";
    if (path.empty() || (path[0] != '/' && path[0] != '\\')) out += "/";   // C:\\... is file:///C:/...
    for (unsigned char ch : path)
    {
        if (ch == '\\') { out += '/'; continue; }
        if (std::isalnum (ch) || ch == '/' || ch == ':' || ch == '-' || ch == '_' || ch == '.' || ch == '~') out += (char) ch;
        else { char buf[4]; std::snprintf (buf, sizeof buf, "%%%02X", ch); out += buf; }
    }
    return out;
}
} // namespace

namespace
{
using Files = std::vector<std::string>;

void listFiles (const Project& project, Files& out)
{
    std::set<std::string> seen (out.begin(), out.end());
    forEachFile (const_cast<Project&> (project), [&] (std::string& f)
    {
        if (! f.empty() && seen.insert (f).second) out.push_back (f);
    });
}

// The song's other version waits as text (0103), and its files are the song's too (0247). Every
// undo step shares that text, and a menu asks each time it opens, so the last answer's kept.
const Files& filesOfOther (const StoredSong& stored)
{
    thread_local std::shared_ptr<const std::string> asked;
    thread_local Files files;
    if (stored.json != asked)
    {
        files.clear();
        if (stored.json) if (const auto other = file::load (*stored.json)) listFiles (*other, files);
        asked = stored.json;
    }
    return files;
}

StoredSong replacedIn (const StoredSong& stored, const std::map<std::string, std::string>& map)
{
    const auto& files = filesOfOther (stored);
    if (std::none_of (files.begin(), files.end(), [&map] (const std::string& f) { return map.count (f) > 0; })) return stored;
    thread_local StoredSong before, after;
    thread_local std::map<std::string, std::string> with;
    if (before.json == stored.json && with == map) return after;   // the same steps' again
    auto other = file::load (*stored.json);
    if (! other) return stored;
    replaceFiles (*other, map);
    before = stored;
    with = map;
    after = { std::make_shared<const std::string> (file::save (*other)) };
    return after;
}
} // namespace

std::vector<std::string> referencedFiles (const Project& project)
{
    Files out;
    listFiles (project, out);
    if (! project.otherVersion.empty())
        for (auto& f : filesOfOther (project.otherVersion))
            if (std::find (out.begin(), out.end(), f) == out.end()) out.push_back (f);
    return out;
}

void replaceFiles (Project& p, const std::map<std::string, std::string>& map)
{
    forEachFile (p, [&] (std::string& f)
    {
        if (auto it = map.find (f); it != map.end()) f = it->second;
    });
    if (! p.otherVersion.empty()) p.otherVersion = replacedIn (p.otherVersion, map);
}

std::string fileNameOf (const std::string& path)
{
    const auto slash = path.find_last_of ("/\\");
    return slash == std::string::npos ? path : path.substr (slash + 1);
}

std::string named (const std::vector<std::string>& names)
{
    constexpr size_t most = 3;
    std::string out;
    for (size_t i = 0; i < std::min (most, names.size()); ++i) out += (i == 0 ? "" : ", ") + names[i];
    if (names.size() > most) out += " and " + std::to_string (names.size() - most) + " more";
    return out;
}

std::map<std::string, double> secondsNeeded (const Project& p)
{
    std::map<std::string, double> out;
    const auto clip = [&out] (const Clip& c)
    {
        if (c.isMidi() || c.audio.file.empty()) return;
        auto& most = out[c.audio.file];
        most = std::max (most, c.audio.sourceStart + c.audio.sourceLength);
    };
    for (auto& t : p.tracks)
        for (auto& v : t.versions)
        {
            for (auto& c : v.clips) clip (c);
            for (auto& tk : v.takes) for (auto& c : tk.clips) clip (c);
        }
    if (! p.otherVersion.empty())
        if (const auto other = file::load (*p.otherVersion.json))
            for (auto& [path, seconds] : secondsNeeded (*other)) out[path] = std::max (out[path], seconds);
    return out;
}

namespace
{
// How many folders, from the file up, two paths have the same.
int foldersAlike (const std::string& a, const std::string& b)
{
    const auto parts = [] (const std::string& path)
    {
        std::vector<std::string> out (1);
        for (char ch : lower (path)) if (ch == '/' || ch == '\\') out.emplace_back(); else out.back() += ch;
        return out;
    };
    const auto x = parts (a), y = parts (b);
    int n = 0;
    while (n + 1 < (int) std::min (x.size(), y.size()) && ! x[x.size() - 2 - (size_t) n].empty() && x[x.size() - 2 - (size_t) n] == y[y.size() - 2 - (size_t) n]) ++n;
    return n;
}
} // namespace

Relinked relink (std::vector<std::string> missing, std::vector<std::string> candidates,
                 const std::function<bool (const std::string&, const std::string&)>& couldBe,
                 const std::function<bool (const std::string&, const std::string&)>& same)
{
    const auto tidy = [] (std::vector<std::string>& list) { std::sort (list.begin(), list.end()); list.erase (std::unique (list.begin(), list.end()), list.end()); };
    tidy (missing);
    tidy (candidates);
    std::map<std::string, std::vector<std::string>> byName;
    for (auto& c : candidates) byName[lower (fileNameOf (c))].push_back (c);

    Relinked out;
    std::map<std::string, std::vector<std::string>> all;                      // each missing file's, the likeliest first
    std::map<std::string, std::vector<std::string>> taken;                    // a candidate, and who it's the one for
    for (auto& m : missing)
    {
        const auto it = byName.find (lower (fileNameOf (m)));
        if (it == byName.end()) continue;
        auto list = it->second;
        const auto fits = [&] (const std::string& c) { return ! couldBe || couldBe (m, c); };
        std::map<std::string, bool> fit;
        for (auto& c : list) fit[c] = fits (c);
        std::stable_sort (list.begin(), list.end(), [&] (const std::string& a, const std::string& b)
        {
            return fit[a] != fit[b] ? fit[a] : foldersAlike (m, a) > foldersAlike (m, b);
        });
        all[m] = list;
        list.erase (std::remove_if (list.begin(), list.end(), [&] (const std::string& c) { return ! fit[c]; }), list.end());
        if (list.empty()) continue;
        // Sure when the others are copies of it, or in folders less like the missing one's.
        const auto& best = list.front();
        const int alike = foldersAlike (m, best);
        if (std::all_of (list.begin() + 1, list.end(), [&] (const std::string& c) { return foldersAlike (m, c) < alike || (same && same (best, c)); }))
            taken[best].push_back (m);
    }
    for (auto& [c, by] : taken)
    {
        // One file for two missing ones: whose folders match it best, if only one's do.
        const auto best = *std::max_element (by.begin(), by.end(), [&c = c] (const std::string& a, const std::string& b) { return foldersAlike (a, c) < foldersAlike (b, c); });
        const int alike = foldersAlike (best, c);
        if (std::count_if (by.begin(), by.end(), [&c = c, alike] (const std::string& m) { return foldersAlike (m, c) == alike; }) == 1) out.sure[best] = c;
    }
    for (auto& [m, list] : all) if (out.sure.count (m) == 0) out.unsure.push_back ({ m, list });
    return out;
}

Project asTemplate (const Project& source, bool keepMusic)
{
    Project p = source;
    p.name = "Untitled";
    if (keepMusic) return p;
    p.otherVersion = {};   // its music, all of it (0247)
    p.songVersion = 0;
    for (auto& t : p.tracks)
    {
        TrackVersion v;
        v.id = t.versions.empty() ? 0 : t.version().id;
        v.name = "Version 1";
        t.versions = { v };
        t.activeVersion = 0;
        t.automation.clear();
        t.frozen = false;
        t.frozenFile.clear();
        t.armed = false;
    }
    p.master.automation.clear();
    p.markers.clear();
    p.sections.clear();
    p.video = {};
    p.metadata = {};
    p.loop.on = p.punch.on = false;
    return p;
}

//==============================================================================
std::vector<unsigned char> id3v2 (const Metadata& m)
{
    std::vector<unsigned char> frames;
    auto frame = [&frames] (const char* id, const std::string& text)
    {
        if (text.empty()) return;
        const std::size_t size = text.size() + 1;   // the encoding byte, then ISO-8859-1/UTF-8 text
        for (int i = 0; i < 4; ++i) frames.push_back ((unsigned char) id[i]);
        for (int shift : { 24, 16, 8, 0 }) frames.push_back ((unsigned char) ((size >> shift) & 0xFF));
        frames.push_back (0); frames.push_back (0);          // flags
        frames.push_back (3);                                // UTF-8 (read by everything that reads v2.3 in practice)
        frames.insert (frames.end(), text.begin(), text.end());
    };
    frame ("TIT2", m.title);
    frame ("TPE1", m.artist);
    frame ("TALB", m.album);
    frame ("TYER", m.year > 0 ? std::to_string (m.year) : std::string());
    frame ("TCON", m.genre);
    frame ("TRCK", m.trackNumber > 0 ? std::to_string (m.trackNumber) : std::string());
    frame ("TSRC", m.isrc);
    if (! m.comment.empty())
    {
        // COMM: encoding, language, an empty description, then the text.
        const std::string body = std::string ("eng") + '\0' + m.comment;
        const std::size_t size = body.size() + 1;
        for (char ch : std::string ("COMM")) frames.push_back ((unsigned char) ch);
        for (int shift : { 24, 16, 8, 0 }) frames.push_back ((unsigned char) ((size >> shift) & 0xFF));
        frames.push_back (0); frames.push_back (0);
        frames.push_back (3);
        frames.insert (frames.end(), body.begin(), body.end());
    }
    if (frames.empty()) return {};
    std::vector<unsigned char> tag { 'I', 'D', '3', 3, 0, 0 };
    const std::size_t size = frames.size();
    // The header's size is "syncsafe": seven bits a byte.
    for (int shift : { 21, 14, 7, 0 }) tag.push_back ((unsigned char) ((size >> shift) & 0x7F));
    tag.insert (tag.end(), frames.begin(), frames.end());
    return tag;
}

//==============================================================================
std::string fcpXml (const Project& p, std::function<double (const std::string&)> fileSeconds, int fps)
{
    auto frames = [fps] (double seconds) { return (long long) std::llround (seconds * fps); };
    const std::string rate = "<rate><timebase>" + std::to_string (fps) + "</timebase><ntsc>FALSE</ntsc></rate>";
    std::ostringstream x;
    x << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE xmeml>\n<xmeml version=\"5\">\n";
    x << " <sequence id=\"sequence-1\">\n  <name>" << escape (p.metadata.title.empty() ? p.name : p.metadata.title) << "</name>\n";
    x << "  <duration>" << frames (p.tempo.secondsAt (p.endTick())) << "</duration>\n  " << rate << "\n";
    x << "  <media>\n   <audio>\n    <format><samplecharacteristics><depth>24</depth><samplerate>" << (long) p.sampleRate
      << "</samplerate></samplecharacteristics></format>\n";
    std::map<std::string, int> fileIds;
    int clipId = 0;
    for (auto& t : p.tracks)
    {
        if (! t.holdsClips()) continue;
        bool any = false;
        for (auto& c : t.clips()) if (! c.isMidi() && ! c.muted) any = true;
        if (! any) continue;
        x << "    <track>\n";
        for (auto& c : t.clips())
        {
            if (c.isMidi() || c.muted) continue;
            const auto& file = c.audio.renderedFile.empty() ? c.audio.file : c.audio.renderedFile;
            const double start = p.tempo.secondsAt (c.start), end = p.tempo.secondsAt (c.end());
            const double in = c.audio.sourceStart + (p.tempo.secondsAt (c.start) - p.tempo.secondsAt (c.start - c.offset));
            const double length = fileSeconds ? fileSeconds (file) : 0.0;
            x << "     <clipitem id=\"clipitem-" << ++clipId << "\">\n";
            x << "      <name>" << escape (c.name.empty() ? t.name : c.name) << "</name>\n";
            x << "      <enabled>TRUE</enabled>\n      <duration>" << frames (length) << "</duration>\n      " << rate << "\n";
            x << "      <start>" << frames (start) << "</start>\n      <end>" << frames (end) << "</end>\n";
            x << "      <in>" << frames (in) << "</in>\n      <out>" << frames (in + (end - start)) << "</out>\n";
            const bool known = fileIds.count (file) > 0;
            if (! known) fileIds[file] = (int) fileIds.size() + 1;
            x << "      <file id=\"file-" << fileIds[file] << "\"";
            if (known) x << "/>\n";
            else
            {
                x << ">\n       <name>" << escape (fileNameOf (file)) << "</name>\n       <pathurl>" << escape (pathUrl (file)) << "</pathurl>\n";
                x << "       " << rate << "\n       <duration>" << frames (length) << "</duration>\n";
                x << "       <media><audio><samplecharacteristics><depth>24</depth><samplerate>" << (long) c.audio.fileSampleRate
                  << "</samplerate></samplecharacteristics><channelcount>" << c.audio.fileChannels << "</channelcount></audio></media>\n";
                x << "      </file>\n";
            }
            x << "      <sourcetrack><mediatype>audio</mediatype><trackindex>1</trackindex></sourcetrack>\n";
            x << "     </clipitem>\n";
        }
        x << "    </track>\n";
    }
    x << "   </audio>\n  </media>\n </sequence>\n</xmeml>\n";
    return x.str();
}

} // namespace kal::projecttools
