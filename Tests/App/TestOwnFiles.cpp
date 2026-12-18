// kf::File against JUCE's File (decision 0194, layer 3 of stage 3): every call Kalibre uses,
// on the same paths and the same folders, the same answers. Paths made by chance, a folder
// tree made by chance (accents composed and not, hidden names, letter case, sizes), its
// listings by every kind of search, text and bytes written and read back, files moved,
// copied and deleted in twin trees, and the system's places. In a scratch folder only
// (0191): never the musician's own files.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Files.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <random>

namespace
{
int failures = 0;
void same (bool ok, const char* what, const juce::String& a, const juce::String& b = {})
{
    if (ok) return;
    if (++failures <= 25)
        std::printf ("  differs: %s on \"%s\" \"%s\"\n", what, a.replace ("\n", "\\n").toRawUTF8(), b.replace ("\n", "\\n").toRawUTF8());
}

juce::String u (const char* utf8) { return juce::String::fromUTF8 (utf8); }
juce::String asJuce (const kf::String& k) { return juce::String (k.toStdString()); }
kf::String asKf (const juce::String& j) { return kf::String (j.toStdString()); }
kf::File asKf (const juce::File& j) { return kf::File::createFileWithoutCheckingPath (asKf (j.getFullPathName())); }
juce::String path (const kf::File& k) { return asJuce (k.getFullPathName()); }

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

juce::String randomAbsolute (std::mt19937& rng)
{
#if KF_WINDOWS
    juce::String p = rng() % 2 ? "C:\\" : "C:/";
#else
    juce::String p = rng() % 5 == 0 ? "~/" : "/";
#endif
    int depth = 0;
    const int n = (int) (rng() % 6);
    for (int i = 0; i < n; ++i)
    {
        const auto r = rng() % 10;
        if (r == 0 && depth >= 2) { p << ".."; --depth; }
        else if (r == 1) p << ".";
        else { p << u (names[rng() % std::size (names)]); ++depth; }
        p << (rng() % 6 == 0 ? juce::String (sep) + sep : juce::String (sep));
    }
    if (rng() % 3 == 0) p = p.dropLastCharacters (1);
    return p;
}

juce::String randomRelative (std::mt19937& rng)
{
    juce::String p;
    const int n = 1 + (int) (rng() % 4);
    for (int i = 0; i < n; ++i)
    {
        const auto r = rng() % 8;
        p << (r == 0 ? juce::String ("..") : r == 1 ? juce::String (".") : u (names[rng() % std::size (names)]));
        if (i + 1 < n) p << (rng() % 5 == 0 ? "/" : sep);
    }
    return p;
}

const char* const extensions[] = { "wav", ".wav", "WAV", "", ".", "kalibre", "wav;kalibre", "txt ; wav", ".gz", "libre" };

std::vector<juce::String> sorted (const juce::Array<juce::File>& files)
{
    std::vector<juce::String> out;
    for (auto& f : files) out.push_back (f.getFullPathName());
    std::sort (out.begin(), out.end());
    return out;
}

std::vector<juce::String> sorted (const std::vector<kf::File>& files)
{
    std::vector<juce::String> out;
    for (auto& f : files) out.push_back (path (f));
    std::sort (out.begin(), out.end());
    return out;
}

juce::File scratch (const char* name)
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("KalibreTests").getChildFile (name);
    f.deleteRecursively();
    f.createDirectory();
    return f;
}

// Everything in a tree, and what's in each file, as one text to compare.
juce::String describe (const juce::File& root)
{
    juce::StringArray lines;
    for (auto& f : root.findChildFiles (juce::File::findFilesAndDirectories, true))
    {
        juce::MemoryBlock b;
        if (f.existsAsFile()) f.loadFileAsData (b);
        lines.add (f.getRelativePathFrom (root) + (f.isDirectory() ? "/" : " " + juce::String::toHexString (b.getData(), (int) b.getSize(), 0)));
    }
    lines.sort (false);
    return lines.joinIntoString ("\n");
}
} // namespace

TEST ("files (0194, layer 3): kf::File makes, cuts and compares paths as JUCE's File does, on 20,000 made by chance")
{
    failures = 0;
    std::mt19937 rng (3194);
    for (int i = 0; i < 20000; ++i)
    {
        const auto text = randomAbsolute (rng);
        const juce::File j (text);
        const kf::File k (asKf (text));
        same (path (k) == j.getFullPathName(), "File (path)", text, j.getFullPathName());
        same (asJuce (k.getFileName()) == j.getFileName(), "getFileName", text);
        same (asJuce (k.getFileNameWithoutExtension()) == j.getFileNameWithoutExtension(), "getFileNameWithoutExtension", text);
        same (asJuce (k.getFileExtension()) == j.getFileExtension(), "getFileExtension", text);
        same (path (k.getParentDirectory()) == j.getParentDirectory().getFullPathName(), "getParentDirectory", text);
        same (k.isRoot() == j.isRoot(), "isRoot", text);
        same (k.hashCode() == j.hashCode() && k.hashCode64() == j.hashCode64(), "hashCode", text);
        const auto rel = randomRelative (rng);
        same (path (k.getChildFile (asKf (rel))) == j.getChildFile (rel).getFullPathName(), "getChildFile", text, rel);
        same (path (k.getSiblingFile (asKf (rel))) == j.getSiblingFile (rel).getFullPathName(), "getSiblingFile", text, rel);
        const juce::String ext = extensions[rng() % std::size (extensions)];
        same (k.hasFileExtension (asKf (ext)) == j.hasFileExtension (ext), "hasFileExtension", text, ext);
        same (path (k.withFileExtension (asKf (ext))) == j.withFileExtension (ext).getFullPathName(), "withFileExtension", text, ext);
        const auto otherText = rng() % 3 == 0 ? text.upToLastOccurrenceOf (sep, false, false) : randomAbsolute (rng);
        const juce::File jo (otherText);
        const kf::File ko (asKf (otherText));
        same ((k == ko) == (j == jo) && (k < ko) == (j < jo), "== and <", text, otherText);
        same (k.isAChildOf (ko) == j.isAChildOf (jo), "isAChildOf", text, otherText);
        same (asJuce (k.getRelativePathFrom (ko)) == j.getRelativePathFrom (jo), "getRelativePathFrom", text, otherText);
        same (kf::File::isAbsolutePath (asKf (rel)) == juce::File::isAbsolutePath (rel), "isAbsolutePath", rel);
        const auto legal = text + u (names[rng() % std::size (names)]) + "?*:\"<>|#@,;^";
        same (asJuce (kf::File::createLegalFileName (asKf (legal))) == juce::File::createLegalFileName (legal), "createLegalFileName", legal);
    }
    std::printf ("  20,000 paths: %d differences\n", failures);
    CHECK_EQ (failures, 0);
}

TEST ("files (0194, layer 3): a folder tree made by chance is seen, listed and searched as JUCE sees it")
{
    failures = 0;
    std::mt19937 rng (194);
    const auto root = scratch ("own-files-tree");
    // The tree, made with JUCE's: folders three deep, files of sizes, hidden ones.
    std::vector<juce::File> folders { root };
    for (int i = 0; i < 160; ++i)
    {
        const auto parent = folders[rng() % folders.size()];
        juce::String name = u (names[rng() % std::size (names)]);
        if (rng() % 7 == 0) name = "." + name;
        if (rng() % 4 == 0 && parent.getRelativePathFrom (root).length() < 30)
        {
            const auto dir = parent.getChildFile (name);
            if (dir.createDirectory().wasOk() && dir.isDirectory()) folders.push_back (dir);
        }
        else parent.getChildFile (name).replaceWithText (juce::String::repeatedString ("x", (int) (rng() % 50)), false, false, nullptr);
    }
    const auto all = root.findChildFiles (juce::File::findFilesAndDirectories, true);
    std::printf ("  a tree of %d files and folders\n", all.size());
    for (auto& j : all)
    {
        const auto k = asKf (j);
        const auto p = j.getFullPathName();
        same (k.exists() == j.exists() && k.existsAsFile() == j.existsAsFile() && k.isDirectory() == j.isDirectory(), "exists", p);
        same (k.isHidden() == j.isHidden(), "isHidden", p);
        same (k.isSymbolicLink() == j.isSymbolicLink(), "isSymbolicLink", p);
        same (k.getSize() == j.getSize(), "getSize", p);
        same (k.getLastModificationTime() == j.getLastModificationTime().toMilliseconds(), "getLastModificationTime", p);
    }
    const char* const wildcards[] = { "*", "*.wav", "*.WAV", "a*", "*.wav;*.txt", "?", "*e\xcc\x81*", "*\xc3\xa9*", "", "*.*", "*,notes.txt" };
    const int kinds[] = { 1, 2, 3, 1 | 4, 2 | 4, 3 | 4 };
    int searches = 0;
    for (auto& dir : folders)
        for (auto what : kinds)
            for (bool recursive : { false, true })
                for (auto* w : wildcards)
                {
                    const auto jl = sorted (dir.findChildFiles (what, recursive, u (w)));
                    const auto kl = sorted (asKf (dir).findChildFiles (what, recursive, asKf (u (w))));
                    ++searches;
                    same (jl == kl, "findChildFiles", dir.getFullPathName(), juce::String (what) + (recursive ? " deep " : " ") + u (w));
                }
    for (auto& dir : folders)
        for (int n = 0; n < 4; ++n)
        {
            const juce::String prefix = u (names[rng() % std::size (names)]);
            const juce::String suffix = rng() % 2 ? ".wav" : "";
            const bool brackets = rng() % 2;
            same (path (asKf (dir).getNonexistentChildFile (asKf (prefix), asKf (suffix), brackets))
                      == dir.getNonexistentChildFile (prefix, suffix, brackets).getFullPathName(), "getNonexistentChildFile", dir.getFullPathName(), prefix);
        }
    for (auto& j : all)
        same (path (asKf (j).getNonexistentSibling()) == j.getNonexistentSibling().getFullPathName(), "getNonexistentSibling", j.getFullPathName());
    std::printf ("  %d searches: %d differences\n", searches, failures);
    CHECK_EQ (failures, 0);
    root.deleteRecursively();
}

TEST ("files (0194, layer 3): text and bytes written and read back as JUCE's, byte for byte")
{
    failures = 0;
    std::mt19937 rng (1940);
    const auto dir = scratch ("own-files-text");
    const char* const pieces[] = { "a", "Z", " ", "\n", "\r", "\r\n", "\n\r", "\xc3\xa9", "e\xcc\x81", "\xf0\x9f\x8e\xb9", "\xe2\x82\xac",
                                   "\xff", "\xe2\x82", "\x80", "\xef\xbb\xbf", "\t", "\"", "{\"x\": 1}" };
    const char* const lineEndings[] = { "\r\n", "\n", nullptr };
    for (int i = 0; i < 3000; ++i)
    {
        std::string bytes;
        const int n = (int) (rng() % 12);
        for (int p = 0; p < n; ++p) bytes += pieces[rng() % std::size (pieces)];
        const kf::String kt (bytes);
        const juce::String jt (bytes);   // as JUCE holds it (broken bytes made U+FFFD)
        const auto lf = lineEndings[rng() % std::size (lineEndings)];
        const bool unicode = rng() % 5 == 0, header = rng() % 2;
        const auto jf = dir.getChildFile ("juce.txt"), kfFile = dir.getChildFile ("kf.txt");
        const bool jok = jf.replaceWithText (jt, unicode, header, lf);
        const bool kok = asKf (kfFile).replaceWithText (kt, unicode, header, lf);
        juce::MemoryBlock jb, kb;
        jf.loadFileAsData (jb);
        kfFile.loadFileAsData (kb);
        same (jok == kok && jb == kb, "replaceWithText", jt, juce::String (lf == nullptr ? "none" : lf) + (unicode ? " UTF-16" : ""));
        // Appended, as JUCE appends.
        jf.appendText (jt, false, false, lf);
        asKf (kfFile).appendText (kt, false, false, lf);
        jb.reset(); kb.reset();
        jf.loadFileAsData (jb);
        kfFile.loadFileAsData (kb);
        same (jb == kb, "appendText", jt);
        // The same bytes read back, as text and as lines.
        const auto raw = dir.getChildFile ("raw.txt");
        raw.replaceWithData (bytes.data(), bytes.size());
        same (asJuce (asKf (raw).loadFileAsString()) == raw.loadFileAsString(), "loadFileAsString", juce::String::toHexString (bytes.data(), (int) bytes.size()));
        juce::StringArray jl;
        std::vector<kf::String> kl;
        raw.readLines (jl);
        asKf (raw).readLines (kl);
        bool lines = (int) kl.size() == jl.size();
        for (int l = 0; lines && l < jl.size(); ++l) lines = asJuce (kl[(size_t) l]) == jl[l];
        same (lines, "readLines", juce::String::toHexString (bytes.data(), (int) bytes.size()));
        std::string kd;
        juce::MemoryBlock jd;
        const bool kRead = asKf (raw).loadFileAsData (kd), jRead = raw.loadFileAsData (jd);
        same (kRead == jRead && kd == std::string ((const char*) jd.getData(), jd.getSize()), "loadFileAsData", juce::String::toHexString (bytes.data(), (int) bytes.size()));
    }
    // Nothing left beside them: each temporary file swapped in.
    same (dir.findChildFiles (juce::File::findFiles, false, "*_temp*").isEmpty(), "temporary files left", dir.getFullPathName());
    std::printf ("  3,000 texts: %d differences\n", failures);
    CHECK_EQ (failures, 0);
    dir.deleteRecursively();
}

TEST ("files (0194, layer 3): twin trees changed by chance, one by JUCE's calls, one by Kalibre's, end the same")
{
    failures = 0;
    std::mt19937 rng (31);
    const auto base = scratch ("own-files-twins");
    const auto jr = base.getChildFile ("juce"), kr = base.getChildFile ("kf");
    jr.createDirectory();
    kr.createDirectory();
    auto pick = [&] { juce::String p = u (names[rng() % 6]); if (rng() % 2) p << sep << u (names[rng() % 6]); return p; };
    int steps = 0;
    for (int i = 0; i < 1500; ++i, ++steps)
    {
        const auto a = pick(), b = pick();
        const auto ja = jr.getChildFile (a), jb = jr.getChildFile (b);
        const auto ka = asKf (kr.getChildFile (a)), kb = asKf (kr.getChildFile (b));
        const juce::String text = juce::String::repeatedString ("y", (int) (rng() % 20));
        bool jok = false, kok = false;
        const char* what = "";
        switch (rng() % 9)
        {
            case 0: what = "create"; jok = ja.create().wasOk(); kok = ka.create().wasOk(); break;
            case 1: what = "createDirectory"; jok = ja.createDirectory().wasOk(); kok = ka.createDirectory().wasOk(); break;
            case 2: what = "deleteFile"; jok = ja.deleteFile(); kok = ka.deleteFile(); break;
            case 3: what = "deleteRecursively"; jok = ja.deleteRecursively(); kok = ka.deleteRecursively(); break;
            case 4: what = "moveFileTo"; jok = ja.moveFileTo (jb); kok = ka.moveFileTo (kb); break;
            case 5:   // never a folder into itself (JUCE's, on the Mac, copies it in again and again)
                if (jb.isAChildOf (ja) || jb == ja) continue;
                what = "copyFileTo"; jok = ja.copyFileTo (jb); kok = ka.copyFileTo (kb); break;
            case 6: what = "replaceWithText"; jok = ja.replaceWithText (text); kok = ka.replaceWithText (asKf (text)); break;
            case 7: what = "appendText"; jok = ja.appendText (text); kok = ka.appendText (asKf (text)); break;
            default: what = "replaceWithData"; jok = ja.replaceWithData (text.toRawUTF8(), (size_t) text.getNumBytesAsUTF8());
                                              kok = ka.replaceWithData (text.toRawUTF8(), (size_t) text.getNumBytesAsUTF8()); break;
        }
        same (jok == kok, what, a, b);
        if (jok != kok && failures == 1)
            std::printf ("  first at step %d: JUCE %d, Kalibre %d\n  JUCE's tree:\n%s\n  Kalibre's:\n%s\n", i, (int) jok, (int) kok, describe (jr).toRawUTF8(), describe (kr).toRawUTF8());
        if (i % 50 == 49) same (describe (jr) == describe (kr), "the trees", what, juce::String (i));
    }
    same (describe (jr) == describe (kr), "the trees at the end", jr.getFullPathName());
    std::printf ("  %d changes: %d differences\n", steps, failures);
    CHECK_EQ (failures, 0);
    base.deleteRecursively();
}

TEST ("files (0194, layer 3): the system's places are where JUCE says")
{
    failures = 0;
    const std::pair<juce::File::SpecialLocationType, kf::File::SpecialLocationType> places[] = {
        { juce::File::userHomeDirectory, kf::File::userHomeDirectory },
        { juce::File::userDocumentsDirectory, kf::File::userDocumentsDirectory },
        { juce::File::userDesktopDirectory, kf::File::userDesktopDirectory },
        { juce::File::userMusicDirectory, kf::File::userMusicDirectory },
        { juce::File::userMoviesDirectory, kf::File::userMoviesDirectory },
        { juce::File::userPicturesDirectory, kf::File::userPicturesDirectory },
        { juce::File::userApplicationDataDirectory, kf::File::userApplicationDataDirectory },
        { juce::File::commonApplicationDataDirectory, kf::File::commonApplicationDataDirectory },
        { juce::File::commonDocumentsDirectory, kf::File::commonDocumentsDirectory },
        { juce::File::tempDirectory, kf::File::tempDirectory },
        { juce::File::currentExecutableFile, kf::File::currentExecutableFile },
        { juce::File::currentApplicationFile, kf::File::currentApplicationFile },
        { juce::File::globalApplicationsDirectory, kf::File::globalApplicationsDirectory },
       #if KF_WINDOWS
        { juce::File::windowsLocalAppData, kf::File::windowsLocalAppData },
        { juce::File::windowsProgramFilesCommon, kf::File::windowsProgramFilesCommon },   // where VST3s go (0199 layer 7)
       #endif
    };
    for (auto [j, k] : places)
    {
        const auto jp = juce::File::getSpecialLocation (j).getFullPathName(), kp = path (kf::File::getSpecialLocation (k));
        std::printf ("  %d: %s\n", (int) j, jp.toRawUTF8());
        same (jp == kp, "getSpecialLocation", jp, kp);
    }
    same (juce::File::getCurrentWorkingDirectory().getFullPathName() == path (kf::File::getCurrentWorkingDirectory()), "getCurrentWorkingDirectory", juce::File::getCurrentWorkingDirectory().getFullPathName());
    CHECK_EQ (failures, 0);
}
