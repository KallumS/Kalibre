#include "Check.h"
#include "Edit.h"
#include "ProjectTools.h"

using namespace kal;

static Project withAudio()
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Vox");
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.name = "Take";
    c.start = PPQ * 4;           // 2 s at 120
    c.length = PPQ * 4;          // 2 s
    c.audio.file = "/old/place/Vocal.wav";
    c.audio.sourceStart = 1.0;
    edit::addClip (p, t, c);
    c.audio.file = "/old/place/Gtr.wav";
    c.start = PPQ * 12;
    edit::addClip (p, t, c);
    p.track (t)->frozenFile = "/old/place/Vocal.wav";   // the same file twice is listed once
    return p;
}

TEST ("project tools: files are listed once each, and moved together")
{
    auto p = withAudio();
    const auto files = projecttools::referencedFiles (p);
    CHECK_EQ (files.size(), (size_t) 2);
    projecttools::replaceFiles (p, { { "/old/place/Vocal.wav", "Audio/Vocal.wav" } });
    CHECK_EQ (p.tracks[0].clips()[0].audio.file, std::string ("Audio/Vocal.wav"));
    CHECK_EQ (p.tracks[0].frozenFile, std::string ("Audio/Vocal.wav"));
    CHECK_EQ (p.tracks[0].clips()[1].audio.file, std::string ("/old/place/Gtr.wav"));
}

TEST ("project tools: missing files are found again by name")
{
    const auto found = projecttools::relink ({ "/gone/Vocal.wav", "/gone/Bass.wav" },
                                             { "/new/drive/vocal.WAV", "/new/drive/Keys.wav" }).sure;
    CHECK_EQ (found.size(), (size_t) 1);
    CHECK_EQ (found.at ("/gone/Vocal.wav"), std::string ("/new/drive/vocal.WAV"));
}

TEST ("project tools: a template keeps the tracks and plug-ins, not the music")
{
    auto p = withAudio();
    PluginRef r;
    r.name = "Comp";
    edit::addDevice (p, p.tracks[0].id, r, DeviceRole::AudioFx);
    p.markers.push_back ({ 1, 0, "Intro" });
    const auto t = projecttools::asTemplate (p, false);
    CHECK_EQ (t.tracks.size(), (size_t) 1);
    CHECK_EQ (t.tracks[0].devices.size(), (size_t) 1);
    CHECK (t.tracks[0].clips().empty());
    CHECK (t.markers.empty());
    CHECK (projecttools::referencedFiles (t).empty());
}

TEST ("project tools: an ID3 tag carries the song's details")
{
    Metadata m;
    m.title = "Song";
    m.artist = "Me";
    m.year = 2026;
    const auto tag = projecttools::id3v2 (m);
    CHECK (tag.size() > 10);
    CHECK_EQ (tag[0], (unsigned char) 'I');
    CHECK_EQ (tag[3], (unsigned char) 3);
    const std::string body (tag.begin() + 10, tag.end());
    CHECK (body.find ("TIT2") != std::string::npos && body.find ("Song") != std::string::npos);
    const size_t size = (size_t) (tag[6] << 21 | tag[7] << 14 | tag[8] << 7 | tag[9]);
    CHECK_EQ (size, tag.size() - 10);
    CHECK (projecttools::id3v2 ({}).empty());
}

TEST ("project tools: Final Cut XML places each audio clip in frames")
{
    auto p = withAudio();
    const auto xml = projecttools::fcpXml (p, [] (const std::string&) { return 10.0; }, 25);
    CHECK (xml.find ("<xmeml version=\"5\">") != std::string::npos);
    CHECK (xml.find ("<start>50</start>") != std::string::npos);   // 2 s
    CHECK (xml.find ("<end>100</end>") != std::string::npos);
    CHECK (xml.find ("<in>25</in>") != std::string::npos);         // 1 s into the file
    CHECK (xml.find ("file:///old/place/Vocal.wav") != std::string::npos);
    // A Windows path as a file URL (0129).
    projecttools::replaceFiles (p, { { "/old/place/Vocal.wav", "C:\\Media\\My Vocal.wav" } });
    const auto win = projecttools::fcpXml (p, [] (const std::string&) { return 10.0; }, 25);
    CHECK (win.find ("file:///C:/Media/My%20Vocal.wav") != std::string::npos);
}

TEST ("project tools (0247): the song's other version's files are the song's too, and a template without the music has no other version")
{
    Project p;
    const auto clipFrom = [] (const char* file) { Clip c; c.kind = Clip::Kind::Audio; c.length = PPQ; c.audio.file = file; return c; };
    const Id t = edit::addTrack (p, TrackKind::Track, "Vox");
    edit::addClip (p, t, clipFrom ("/old/First.wav"));
    CHECK (edit::newSongVersion (p));   // version 2 plays now; 1 waits
    p.track (t)->clips()[0].audio.file = "/old/Second.wav";
    const auto files = projecttools::referencedFiles (p);
    CHECK_EQ (files.size(), size_t (2));
    CHECK (std::find (files.begin(), files.end(), "/old/First.wav") != files.end());
    projecttools::replaceFiles (p, { { "/old/First.wav", "Audio/First.wav" }, { "/old/Second.wav", "Audio/Second.wav" } });
    CHECK_EQ (p.track (t)->clips()[0].audio.file, std::string ("Audio/Second.wav"));
    Project other = p;
    CHECK (edit::selectSongVersion (other, 0));
    CHECK_EQ (other.track (t)->clips()[0].audio.file, std::string ("Audio/First.wav"));
    // One left as it was doesn't change with the copy.
    Project copy = p;
    projecttools::replaceFiles (copy, { { "Audio/First.wav", "Elsewhere/First.wav" } });
    CHECK_EQ (projecttools::referencedFiles (copy).size(), size_t (2));
    CHECK (edit::selectSongVersion (p, 0));
    CHECK_EQ (p.track (t)->clips()[0].audio.file, std::string ("Audio/First.wav"));

    CHECK_EQ (projecttools::asTemplate (copy, true).songVersions(), 2);
    CHECK_EQ (projecttools::asTemplate (copy, false).songVersions(), 1);
    CHECK_EQ (projecttools::asTemplate (copy, false).songVersion, 0);
}

TEST ("project tools (0248): of several files of one name, the one in the same folders is it; a copy is as good; and nothing's guessed, whatever order they come in")
{
    using projecttools::relink;
    const std::vector<std::string> missing { "/old/Monday/Take 1.wav", "/old/Tuesday/Take 1.wav" };
    std::vector<std::string> there { "/new/Tuesday/Take 1.wav", "/new/Monday/Take 1.wav" };
    const auto one = relink (missing, there), other = relink ({ missing[1], missing[0] }, { there[1], there[0] });
    CHECK_EQ (one.sure.size(), size_t (2));
    CHECK (one.sure == other.sure);
    CHECK_EQ (one.sure.at (missing[0]), there[1]);
    // No folder of theirs among them: asked, the same list whichever way round.
    there = { "/new/B/Take 1.wav", "/new/A/Take 1.wav" };
    const auto unsure = relink (missing, there), again = relink (missing, { there[1], there[0] });
    CHECK (unsure.sure.empty());
    CHECK_EQ (unsure.unsure.size(), size_t (2));
    CHECK (unsure.unsure[0].candidates == again.unsure[0].candidates);
    CHECK_EQ (unsure.unsure[0].candidates.front(), std::string ("/new/A/Take 1.wav"));
    // Copies of one another: either will do, for one missing file.
    CHECK_EQ (relink ({ missing[0] }, there, {}, [] (const std::string&, const std::string&) { return true; }).sure.size(), size_t (1));
    // One that's too short isn't it, but may be chosen.
    const auto shorter = relink ({ missing[0] }, { "/new/A/Take 1.wav" }, [] (const std::string&, const std::string&) { return false; });
    CHECK (shorter.sure.empty());
    CHECK_EQ (shorter.unsure.size(), size_t (1));
    // One file and two that are missing: only the one whose folder it's in.
    const auto shared = relink (missing, { "/new/Monday/Take 1.wav" });
    CHECK_EQ (shared.sure.size(), size_t (1));
    CHECK_EQ (shared.sure.count (missing[0]), size_t (1));
    CHECK_EQ (projecttools::named ({ "a", "b", "c", "d", "e" }), std::string ("a, b, c and 2 more"));
}
