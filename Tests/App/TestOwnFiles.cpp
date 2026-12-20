// kf::File against JUCE's File (decision 0194, layer 3 of stage 3): every call Kalibre uses,
// on the same paths and the same folders, the same answers. Paths made by chance, a folder
// tree made by chance (accents composed and not, hidden names, letter case, sizes), its
// listings by every kind of search, text and bytes written and read back, files moved,
// copied and deleted in twin trees, and the system's places. In a scratch folder only
// (0191): never the musician's own files.
//
// Since piece 8 of layer 7, one scene asks either side and JUCE's answers are kept
// (Tests/App/References/files/, a fingerprint a case, as docs/framework/README.md's
// "Proving parity" 6 says), a file per system where the answers are the system's (paths,
// letter case in names, hidden files: all but the text written). Places are relative to
// the scratch folder, and a path from the home folder ("~/") is asked from a made-up home
// of the same shape, so the answers are any computer's; that "~/" is the home folder is
// checked on Kalibre's own. What's this computer's own (the files' dates, the system's
// places) asks JUCE while it's here and, on every system, checks Kalibre's against the
// disk and the system themselves.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Clock.h"
#include "Files.h"
#include "References.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_core/juce_core.h>
#endif

#include <algorithm>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#if ! KF_WINDOWS
 #include <sys/stat.h>
#endif

namespace
{
namespace refs = kal::testing::references;

int failures = 0;
void same (bool ok, const char* what, const std::string& a, const std::string& b = {})
{
    if (ok) return;
    if (++failures <= 25) std::printf ("  differs: %s on \"%s\" \"%s\"\n", what, a.c_str(), b.c_str());
}

#if KF_WINDOWS
const char* const sep = "\\";
#else
const char* const sep = "/";
#endif

// Names: accents composed and not, case, dots, spaces, hidden, numbers in brackets.
const char* const names[] = {
    "a", "B", "Ab", "x.wav", "X.WAV", "Song.Final.kalibre", "caf\xc3\xa9", "cafe\xcc\x81", "\xc3\x9f",
    "(2)", "Take (3)", "1", "tar.gz", " ", "Kalibre Crash 1.txt", "notes.txt", "\xf0\x9f\x8e\xb9.wav", "e",
};

std::string randomAbsolute (std::mt19937& rng)
{
#if KF_WINDOWS
    std::string p = rng() % 2 ? "C:\\" : "C:/";
#else
    std::string p = rng() % 5 == 0 ? "~/" : "/";
#endif
    int depth = 0;
    const int n = (int) (rng() % 6);
    for (int i = 0; i < n; ++i)
    {
        const auto r = rng() % 10;
        if (r == 0 && depth >= 2) { p += ".."; --depth; }
        else if (r == 1) p += ".";
        else { p += names[rng() % std::size (names)]; ++depth; }
        p += rng() % 6 == 0 ? std::string (sep) + sep : std::string (sep);
    }
    if (rng() % 3 == 0) p.pop_back();   // a separator or a letter of "~/": ASCII
    return p;
}

std::string randomRelative (std::mt19937& rng)
{
    std::string p;
    const int n = 1 + (int) (rng() % 4);
    for (int i = 0; i < n; ++i)
    {
        const auto r = rng() % 8;
        p += r == 0 ? std::string ("..") : r == 1 ? std::string (".") : std::string (names[rng() % std::size (names)]);
        if (i + 1 < n) p += rng() % 5 == 0 ? "/" : sep;
    }
    return p;
}

const char* const extensions[] = { "wav", ".wav", "WAV", "", ".", "kalibre", "wav;kalibre", "txt ; wav", ".gz", "libre" };

// A made-up home, of the same shape as a real one, for paths from "~/": any computer's answers.
const char* const madeUpHome = "/Users/someone";
std::string fromHome (const std::string& text) { return text.rfind ("~", 0) == 0 ? madeUpHome + text.substr (1) : text; }

kf::File scratch (const char* name)
{
    auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests").getChildFile (name);
    f.deleteRecursively();
    f.createDirectory();
    return f;
}

//==============================================================================
// Each side's calls, so one scene asks either.
struct Kalibre
{
    static constexpr bool own = true;
    using File = kf::File;
    using String = kf::String;
    static String str (const std::string& s) { return kf::String (s); }
    static std::string text (const String& s) { return refs::asCharacters (s.toStdString()); }
    static File file (const kf::File& f) { return f; }
    static File at (const std::string& path) { return kf::File (kf::String (path)); }
    static std::string path (const File& f) { return text (f.getFullPathName()); }
    static std::vector<File> find (const File& f, int what, bool deep, const std::string& w) { return f.findChildFiles (what, deep, kf::String (w)); }
    static std::string load (const File& f) { std::string b; f.loadFileAsData (b); return b; }
    static bool loaded (const File& f, std::string& b) { return f.loadFileAsData (b); }
    static std::vector<std::string> lines (const File& f)
    {
        std::vector<kf::String> l;
        f.readLines (l);
        std::vector<std::string> out;
        for (auto& s : l) out.push_back (text (s));
        return out;
    }
    static bool replaceWithText (const File& f, const std::string& t, bool unicode, bool header, const char* lf)
    {
        return f.replaceWithText (kf::String (t), unicode, header, lf);
    }
    static bool appendText (const File& f, const std::string& t, bool unicode, bool header, const char* lf)
    {
        return f.appendText (kf::String (t), unicode, header, lf);
    }
    static bool created (const File& f) { return f.create().wasOk(); }
    static bool createdFolder (const File& f) { return f.createDirectory().wasOk(); }
};

#if KALIBRE_TESTS_ASK_JUCE
struct Juce
{
    static constexpr bool own = false;
    using File = juce::File;
    using String = juce::String;
    static String str (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
    static std::string text (const String& s) { return refs::asCharacters (s.toStdString()); }
    static File file (const kf::File& f) { return juce::File (str (f.getFullPathName().toStdString())); }
    static File at (const std::string& path) { return juce::File (str (path)); }
    static std::string path (const File& f) { return text (f.getFullPathName()); }
    static std::vector<File> find (const File& f, int what, bool deep, const std::string& w)
    {
        std::vector<File> out;
        for (auto& c : f.findChildFiles (what, deep, str (w))) out.push_back (c);
        return out;
    }
    static std::string load (const File& f) { juce::MemoryBlock b; f.loadFileAsData (b); return std::string ((const char*) b.getData(), b.getSize()); }
    static bool loaded (const File& f, std::string& b)
    {
        juce::MemoryBlock m;
        const bool ok = f.loadFileAsData (m);
        b = std::string ((const char*) m.getData(), m.getSize());
        return ok;
    }
    static std::vector<std::string> lines (const File& f)
    {
        juce::StringArray l;
        f.readLines (l);
        std::vector<std::string> out;
        for (auto& s : l) out.push_back (text (s));
        return out;
    }
    static bool replaceWithText (const File& f, const std::string& t, bool unicode, bool header, const char* lf)
    {
        return f.replaceWithText (juce::String (t), unicode, header, lf);   // as JUCE holds it (broken bytes made U+FFFD)
    }
    static bool appendText (const File& f, const std::string& t, bool unicode, bool header, const char* lf)
    {
        return f.appendText (juce::String (t), unicode, header, lf);
    }
    static bool created (const File& f) { return f.create().wasOk(); }
    static bool createdFolder (const File& f) { return f.createDirectory().wasOk(); }
};
#endif

// The paths' test: 20,000 cases, a line each.
template <typename S>
std::vector<std::string> paths()
{
    std::vector<std::string> lines;
    std::mt19937 rng (3194);
    for (int i = 0; i < 20000; ++i)
    {
        const auto text = randomAbsolute (rng);
        const auto f = S::at (fromHome (text));
        if constexpr (S::own)
            if (text.rfind ("~", 0) == 0)   // the home folder's own, as JUCE's: "~/" is the home folder
                same (kf::File (kf::String (text)).getFullPathName()
                          == kf::File (kf::File::getSpecialLocation (kf::File::userHomeDirectory).getFullPathName() + kf::String (text.substr (1))).getFullPathName(),
                      "~ the home folder", text);
        std::string line = S::path (f) + "|" + S::text (f.getFileName()) + "|" + S::text (f.getFileNameWithoutExtension()) + "|" + S::text (f.getFileExtension())
                         + "|" + S::path (f.getParentDirectory()) + "|" + (f.isRoot() ? "root" : "") + "|" + std::to_string (f.hashCode()) + ","
                         + std::to_string (f.hashCode64());
        const auto rel = randomRelative (rng);
        line += "|" + S::path (f.getChildFile (S::str (rel))) + "|" + S::path (f.getSiblingFile (S::str (rel)));
        const std::string ext = extensions[rng() % std::size (extensions)];
        line += std::string ("|") + (f.hasFileExtension (S::str (ext)) ? "has" : "") + "|" + S::path (f.withFileExtension (S::str (ext)));
        std::string otherText;
        if (rng() % 3 == 0)
        {
            const auto cut = text.rfind (sep);
            otherText = cut == std::string::npos ? text : text.substr (0, cut);
        }
        else otherText = randomAbsolute (rng);
        const auto o = S::at (fromHome (otherText));
        line += std::string ("|") + (f == o ? "=" : "") + (f < o ? "<" : "") + (f.isAChildOf (o) ? "child" : "") + "|" + S::text (f.getRelativePathFrom (o));
        line += std::string ("|") + (S::File::isAbsolutePath (S::str (rel)) ? "absolute" : "");
        const auto legal = text + names[rng() % std::size (names)] + "?*:\"<>|#@,;^";
        line += "|" + S::text (S::File::createLegalFileName (S::str (legal)));
        lines.push_back (line);
    }
    return lines;
}

// The tree's: every file and folder seen, every search, the names not yet taken. Places in
// the scratch folder (`root`), relative to it.
template <typename S>
std::vector<std::string> trees (const kf::File& root, const std::vector<kf::File>& made, std::mt19937 rng)
{
    std::vector<std::string> lines;
    const auto top = S::file (root);
    auto relative = [&] (const typename S::File& f) { return S::text (f.getRelativePathFrom (top)); };
    auto listed = [&] (const std::vector<typename S::File>& found)
    {
        std::vector<std::string> r;
        for (auto& f : found) r.push_back (relative (f));
        std::sort (r.begin(), r.end());
        std::string s;
        for (auto& x : r) s += x + ";";
        return s;
    };
    auto all = S::find (top, 3, true, "*");
    std::sort (all.begin(), all.end(), [&] (auto& a, auto& b) { return relative (a) < relative (b); });
    for (auto& f : all)
        lines.push_back (relative (f) + " " + (f.exists() ? "e" : "") + (f.existsAsFile() ? "f" : "") + (f.isDirectory() ? "d" : "")
                         + (f.isHidden() ? "h" : "") + (f.isSymbolicLink() ? "l" : "") + " " + std::to_string (f.getSize()));
    const char* const wildcards[] = { "*", "*.wav", "*.WAV", "a*", "*.wav;*.txt", "?", "*e\xcc\x81*", "*\xc3\xa9*", "", "*.*", "*,notes.txt" };
    const int kinds[] = { 1, 2, 3, 1 | 4, 2 | 4, 3 | 4 };
    for (auto& folder : made)
    {
        const auto dir = S::file (folder);
        for (auto what : kinds)
            for (bool recursive : { false, true })
            {
                std::string line = relative (dir) + " " + std::to_string (what) + (recursive ? " deep:" : ":");
                for (auto* w : wildcards) line += " " + listed (S::find (dir, what, recursive, w));
                lines.push_back (line);
            }
    }
    for (auto& folder : made)
    {
        const auto dir = S::file (folder);
        std::string line = relative (dir) + " free:";
        for (int n = 0; n < 4; ++n)
        {
            const std::string prefix = names[rng() % std::size (names)];
            const std::string suffix = rng() % 2 ? ".wav" : "";
            const bool brackets = rng() % 2;
            line += " " + relative (dir.getNonexistentChildFile (S::str (prefix), S::str (suffix), brackets));
        }
        lines.push_back (line);
    }
    for (auto& f : all) lines.push_back (relative (f) + " sibling " + relative (f.getNonexistentSibling()));
    return lines;
}

// The text's: 3,000 written, added to and read back, a line each.
template <typename S>
std::vector<std::string> texts (const kf::File& dir)
{
    std::vector<std::string> lines;
    std::mt19937 rng (1940);
    const char* const pieces[] = { "a", "Z", " ", "\n", "\r", "\r\n", "\n\r", "\xc3\xa9", "e\xcc\x81", "\xf0\x9f\x8e\xb9", "\xe2\x82\xac",
                                   "\xff", "\xe2\x82", "\x80", "\xef\xbb\xbf", "\t", "\"", "{\"x\": 1}" };
    const char* const lineEndings[] = { "\r\n", "\n", nullptr };
    const auto f = S::file (dir.getChildFile ("written.txt")), raw = S::file (dir.getChildFile ("raw.txt"));
    for (int i = 0; i < 3000; ++i)
    {
        std::string bytes;
        const int n = (int) (rng() % 12);
        for (int p = 0; p < n; ++p) bytes += pieces[rng() % std::size (pieces)];
        const auto lf = lineEndings[rng() % std::size (lineEndings)];
        const bool unicode = rng() % 5 == 0, header = rng() % 2;
        std::string line = S::replaceWithText (f, bytes, unicode, header, lf) ? "ok " : "not ";
        line += refs::fingerprint (S::load (f));
        // Appended, as JUCE appends.
        S::appendText (f, bytes, false, false, lf);
        line += " " + refs::fingerprint (S::load (f));
        // The same bytes read back, as text and as lines.
        raw.replaceWithData (bytes.data(), bytes.size());
        line += " " + S::text (raw.loadFileAsString()) + "|";
        for (auto& l : S::lines (raw)) line += l + "\x1f";
        std::string b;
        line += S::loaded (raw, b) ? " read " : " unread ";
        line += refs::fingerprint (b);
        lines.push_back (line);
    }
    // Nothing left beside them: each temporary file swapped in.
    lines.push_back ("left " + std::to_string (S::find (S::file (dir), 2, false, "*_temp*").size()));
    return lines;
}

// Everything in a tree, and what's in each file, as one text.
template <typename S>
std::string describe (const typename S::File& root)
{
    std::vector<std::string> lines;
    for (auto& f : S::find (root, 3, true, "*"))
    {
        std::string line = S::text (f.getRelativePathFrom (root));
        if (f.isDirectory()) line += "/";
        else if (f.existsAsFile()) line += " " + refs::fingerprint (S::load (f));
        lines.push_back (line);
    }
    std::sort (lines.begin(), lines.end());
    std::string s;
    for (auto& l : lines) s += l + "\n";
    return s;
}

// The twin trees': 1,500 changes, each one's answer, and the tree every 50.
template <typename S>
std::vector<std::string> changes (const kf::File& base)
{
    std::vector<std::string> lines;
    std::mt19937 rng (31);
    const auto top = S::file (base.getChildFile (Kalibre::own == S::own ? "kf" : "juce"));
    top.createDirectory();
    auto pick = [&] { std::string p = names[rng() % 6]; if (rng() % 2) { p += sep; p += names[rng() % 6]; } return p; };
    for (int i = 0; i < 1500; ++i)
    {
        const auto a = pick(), b = pick();
        const auto fa = top.getChildFile (S::str (a)), fb = top.getChildFile (S::str (b));
        const std::string text ((size_t) (rng() % 20), 'y');
        bool ok = false;
        const char* what = "";
        switch (rng() % 9)
        {
            case 0: what = "create"; ok = S::created (fa); break;
            case 1: what = "createDirectory"; ok = S::createdFolder (fa); break;
            case 2: what = "deleteFile"; ok = fa.deleteFile(); break;
            case 3: what = "deleteRecursively"; ok = fa.deleteRecursively(); break;
            case 4: what = "moveFileTo"; ok = fa.moveFileTo (fb); break;
            case 5:   // never a folder into itself (JUCE's, on the Mac, copies it in again and again)
                if (fb.isAChildOf (fa) || fb == fa) continue;
                what = "copyFileTo"; ok = fa.copyFileTo (fb); break;
            case 6: what = "replaceWithText"; ok = fa.replaceWithText (S::str (text)); break;
            case 7: what = "appendText"; ok = fa.appendText (S::str (text)); break;
            default: what = "replaceWithData"; ok = fa.replaceWithData (text.data(), text.size()); break;
        }
        std::string line = std::to_string (i) + " " + what + " " + a + " " + b + (ok ? " ok" : " not");
        if (i % 50 == 49) line += " tree " + refs::fingerprint (describe<S> (top));
        lines.push_back (line);
    }
    lines.push_back ("at the end " + refs::fingerprint (describe<S> (top)));
    return lines;
}

int apart (const char* what, int differ, size_t of)
{
    std::printf ("  %s: %d of %d apart from JUCE's\n", what, differ, (int) of);
    return differ;
}
} // namespace

TEST ("files (0194, layer 3): kf::File makes, cuts and compares paths as JUCE's File does, on 20,000 made by chance")
{
    failures = 0;
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = paths<Juce>();
    refs::keepOnThisSystem ("files/paths", juces);
   #endif
    const auto ours = paths<Kalibre>();
    CHECK_EQ (apart ("paths", refs::differingOnThisSystem ("files/paths", ours, juces), ours.size()), 0);
    CHECK_EQ (failures, 0);
}

TEST ("files (0194, layer 3): a folder tree made by chance is seen, listed and searched as JUCE sees it")
{
    failures = 0;
    std::mt19937 rng (194);
    const auto root = scratch ("own-files-tree");
    // The tree, made with Kalibre's calls: folders three deep, files of sizes, hidden ones.
    std::vector<kf::File> folders { root };
    for (int i = 0; i < 160; ++i)
    {
        const auto parent = folders[rng() % folders.size()];
        std::string name = names[rng() % std::size (names)];
        if (rng() % 7 == 0) name = "." + name;
        if (rng() % 4 == 0 && parent.getRelativePathFrom (root).length() < 30)
        {
            const auto dir = parent.getChildFile (kf::String (name));
            if (dir.createDirectory().wasOk() && dir.isDirectory()) folders.push_back (dir);
        }
        else parent.getChildFile (kf::String (name)).replaceWithText (kf::String (std::string ((size_t) (rng() % 50), 'x')), false, false, nullptr);
    }
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = trees<Juce> (root, folders, rng);
    refs::keepOnThisSystem ("files/tree", juces);
   #endif
    const auto ours = trees<Kalibre> (root, folders, rng);
    // When each was made: this computer's own, as the disk says, and as JUCE says while it's here.
    const auto all = root.findChildFiles (kf::File::findFilesAndDirectories, true);
    std::printf ("  a tree of %d files and folders\n", (int) all.size());
    const auto now = kf::time::nowMs();
    for (auto& f : all)
    {
        const auto ms = f.getLastModificationTime();
        same (ms > now - 600000 && ms <= now + 1000, "getLastModificationTime: just now", f.getFullPathName().toStdString());
       #if ! KF_WINDOWS
        struct stat st {};
        if (stat (f.getFullPathName().toRawUTF8(), &st) == 0)
        {
           #if KF_MAC
            const auto disk = (std::int64_t) st.st_mtimespec.tv_sec * 1000 + st.st_mtimespec.tv_nsec / 1000000;
           #else
            // To the second on Linux, as JUCE reads it there (Build 909).
            const auto disk = (std::int64_t) st.st_mtim.tv_sec * 1000;
           #endif
            same (ms == disk, "getLastModificationTime: the disk's", f.getFullPathName().toStdString(), std::to_string (disk));
        }
       #endif
       #if KALIBRE_TESTS_ASK_JUCE
        same (ms == juce::File (juce::String::fromUTF8 (f.getFullPathName().toRawUTF8())).getLastModificationTime().toMilliseconds(),
              "getLastModificationTime: JUCE's", f.getFullPathName().toStdString());
       #endif
    }
    CHECK_EQ (apart ("files, searches and free names", refs::differingOnThisSystem ("files/tree", ours, juces), ours.size()), 0);
    CHECK_EQ (failures, 0);
    root.deleteRecursively();
}

TEST ("files (0194, layer 3): text and bytes written and read back as JUCE's, byte for byte")
{
    failures = 0;
    const auto dir = scratch ("own-files-text");
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("files/texts.txt", texts<Juce> (dir));
   #endif
    const auto ours = texts<Kalibre> (dir);
    std::printf ("  3,000 texts\n");
    CHECK_EQ (apart ("texts", refs::differingLines ("files/texts.txt", ours), ours.size()), 0);
    dir.deleteRecursively();
}

TEST ("files (0194, layer 3): twin trees changed by chance, one by JUCE's calls, one by Kalibre's, end the same")
{
    const auto base = scratch ("own-files-twins");
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = changes<Juce> (base);
    refs::keepOnThisSystem ("files/changes", juces);
   #endif
    const auto ours = changes<Kalibre> (base);
    std::printf ("  1,500 changes\n");
    CHECK_EQ (apart ("changes", refs::differingOnThisSystem ("files/changes", ours, juces), ours.size()), 0);
    base.deleteRecursively();
}

TEST ("files (0194, layer 3): the system's places are where JUCE says")
{
    failures = 0;
    struct Place { kf::File::SpecialLocationType own; int juce; bool mustBeThere, aFile; };
    const Place places[] = {
        { kf::File::userHomeDirectory, 0, true, false },
        { kf::File::userDocumentsDirectory, 1, false, false },
        { kf::File::userDesktopDirectory, 2, false, false },
        { kf::File::userMusicDirectory, 3, false, false },
        { kf::File::userMoviesDirectory, 4, false, false },
        { kf::File::userPicturesDirectory, 5, false, false },
        { kf::File::userApplicationDataDirectory, 6, false, false },
        { kf::File::commonApplicationDataDirectory, 7, false, false },
        { kf::File::commonDocumentsDirectory, 8, false, false },
        { kf::File::tempDirectory, 9, true, false },
        { kf::File::currentExecutableFile, 10, true, true },
        { kf::File::currentApplicationFile, 11, true, false },
        { kf::File::globalApplicationsDirectory, 12, false, false },
       #if KF_WINDOWS
        { kf::File::windowsLocalAppData, 13, true, false },
        { kf::File::windowsProgramFilesCommon, 14, true, false },   // where VST3s go (0199 layer 7)
       #endif
    };
   #if KALIBRE_TESTS_ASK_JUCE
    const juce::File::SpecialLocationType juces[] = {
        juce::File::userHomeDirectory, juce::File::userDocumentsDirectory, juce::File::userDesktopDirectory, juce::File::userMusicDirectory,
        juce::File::userMoviesDirectory, juce::File::userPicturesDirectory, juce::File::userApplicationDataDirectory,
        juce::File::commonApplicationDataDirectory, juce::File::commonDocumentsDirectory, juce::File::tempDirectory,
        juce::File::currentExecutableFile, juce::File::currentApplicationFile, juce::File::globalApplicationsDirectory,
       #if KF_WINDOWS
        juce::File::windowsLocalAppData, juce::File::windowsProgramFilesCommon,
       #endif
    };
   #endif
    for (auto& p : places)
    {
        const auto own = kf::File::getSpecialLocation (p.own);
        const auto kp = own.getFullPathName().toStdString();
        std::printf ("  %d: %s\n", p.juce, kp.c_str());
        // This computer's own: a whole path, there where it must be.
        same (kf::File::isAbsolutePath (own.getFullPathName()), "getSpecialLocation: a whole path", kp);
        if (p.mustBeThere) same (p.aFile ? own.existsAsFile() : own.exists(), "getSpecialLocation: there", kp);
       #if KALIBRE_TESTS_ASK_JUCE
        const auto jp = juce::File::getSpecialLocation (juces[p.juce]).getFullPathName().toStdString();
        same (jp == kp, "getSpecialLocation: JUCE's", jp, kp);
       #endif
    }
    const auto here = kf::File::getCurrentWorkingDirectory();
    same (here.isDirectory(), "getCurrentWorkingDirectory: a folder", here.getFullPathName().toStdString());
   #if KALIBRE_TESTS_ASK_JUCE
    same (juce::File::getCurrentWorkingDirectory().getFullPathName().toStdString() == here.getFullPathName().toStdString(), "getCurrentWorkingDirectory: JUCE's",
          juce::File::getCurrentWorkingDirectory().getFullPathName().toStdString());
   #endif
    CHECK_EQ (failures, 0);
}
