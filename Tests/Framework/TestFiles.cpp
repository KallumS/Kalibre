// kf::File (decision 0194, layer 3 of stage 3): Kalibre's own files, on their own, in a
// scratch folder under the system's temporary one. Against JUCE's File on the same
// folders: Tests/App/TestOwnFiles.cpp.
#include "Check.h"
#include "Files.h"

#include <algorithm>
#include <cstdlib>
#include <string>

using kf::File;
using kf::String;

namespace
{
std::string s (const String& t) { return t.toStdString(); }

File scratch (const char* name)
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile (name);
    f.deleteRecursively();
    CHECK (f.createDirectory().wasOk());
    return f;
}

std::string bytesOf (const File& f)
{
    std::string b;
    f.loadFileAsData (b);
    return b;
}

std::vector<std::string> names (std::vector<File> files)
{
    std::vector<std::string> out;
    for (auto& f : files) out.push_back (s (f.getFileName()));
    std::sort (out.begin(), out.end());
    return out;
}
} // namespace

TEST ("files: a path is made as JUCE makes it: absolute, tidied, no separator at the end")
{
#if ! defined (_WIN32)
    CHECK_EQ (s (File ("/a/b/../c/./d/").getFullPathName()), std::string ("/a/c/d"));
    CHECK_EQ (s (File ("/a//b///c").getFullPathName()), std::string ("/a/b/c"));
    CHECK_EQ (s (File ("/").getFullPathName()), std::string ("/"));
    CHECK_EQ (s (File ("~/Music").getFullPathName()), s (File::getSpecialLocation (File::userHomeDirectory).getFullPathName()) + "/Music");
    CHECK_EQ (s (File ("/a/b").getChildFile ("../c//d/").getFullPathName()), std::string ("/a/c/d"));
    CHECK_EQ (s (File ("/a/b").getChildFile ("./x").getFullPathName()), std::string ("/a/b/x"));
    CHECK_EQ (s (File ("/a/b").getChildFile ("/elsewhere").getFullPathName()), std::string ("/elsewhere"));
    CHECK_EQ (s (File ("/a").getParentDirectory().getFullPathName()), std::string ("/"));
    CHECK (File ("/").isRoot());
    CHECK (File ("/a/b/c.wav").isAChildOf (File ("/a")));
    CHECK (! File ("/ab/c").isAChildOf (File ("/a")));
    CHECK_EQ (s (File ("/a/b/c.wav").getRelativePathFrom (File ("/a/x/y"))), std::string ("../../b/c.wav"));
    CHECK_EQ (s (File ("/a/b/c.wav").getRelativePathFrom (File ("/a"))), std::string ("b/c.wav"));
#else
    CHECK_EQ (s (File ("C:\\a\\b\\..\\c\\").getFullPathName()), std::string ("C:\\a\\c"));
    CHECK_EQ (s (File ("C:/a/b").getFullPathName()), std::string ("C:\\a\\b"));
    CHECK_EQ (s (File ("C:\\a\\b").getChildFile ("../c/d").getFullPathName()), std::string ("C:\\a\\c\\d"));
    CHECK_EQ (s (File ("C:\\a\\b").getChildFile ("\\x").getFullPathName()), std::string ("C:\\x"));
#endif
}

TEST ("files: names, extensions and comparing, as JUCE's")
{
    const File f = File::getSpecialLocation (File::tempDirectory).getChildFile ("Song.Final.kalibre");
    CHECK_EQ (s (f.getFileName()), std::string ("Song.Final.kalibre"));
    CHECK_EQ (s (f.getFileNameWithoutExtension()), std::string ("Song.Final"));
    CHECK_EQ (s (f.getFileExtension()), std::string (".kalibre"));
    CHECK (f.hasFileExtension ("kalibre"));
    CHECK (f.hasFileExtension (".KALIBRE"));
    CHECK (f.hasFileExtension ("wav;kalibre"));
    CHECK (! f.hasFileExtension ("libre"));
    CHECK_EQ (s (f.withFileExtension ("json").getFileName()), std::string ("Song.Final.json"));
    CHECK_EQ (s (f.withFileExtension ("").getFileName()), std::string ("Song.Final"));
    CHECK_EQ (s (File::createLegalFileName ("A/B: C?*")), std::string ("AB C"));
    const auto upper = f.getSiblingFile ("SONG.FINAL.KALIBRE");
    CHECK_EQ (f == upper, ! File::areFileNamesCaseSensitive());   // the Mac and Windows ignore case, as JUCE's
    CHECK (kf::matchesWildcard ("Kalibre Crash 1.txt", "Kalibre Crash *.txt", false));
    CHECK (kf::matchesWildcard ("a.WAV", "*.wav", true));
    CHECK (! kf::matchesWildcard ("a.WAV", "*.wav", false));
    CHECK (kf::matchesWildcard ("ab", "a?", false) && ! kf::matchesWildcard ("a", "a?", false));
}

TEST ("files: text written whole as JUCE writes it, \"\\r\\n\" for a line break unless asked, and read back")
{
    const auto dir = scratch ("files-text");
    const auto f = dir.getChildFile ("Notes.txt");
    CHECK (f.replaceWithText ("one\ntwo\r\nthree\n"));
    CHECK_EQ (bytesOf (f), std::string ("one\r\ntwo\r\nthree\r\n"));
    CHECK (f.replaceWithText ("one\r\ntwo\n", false, false, "\n"));
    CHECK_EQ (bytesOf (f), std::string ("one\ntwo\n"));
    CHECK (f.replaceWithText ("caf\xc3\xa9 \xf0\x9f\x8e\xb9", false, false, nullptr));
    CHECK_EQ (s (f.loadFileAsString()), std::string ("caf\xc3\xa9 \xf0\x9f\x8e\xb9"));
    CHECK (f.replaceWithText ("a\nb", true, true, "\r\n"));   // UTF-16, its mark first
    CHECK_EQ (bytesOf (f), std::string ("\xff\xfe" "a\0\r\0\n\0b\0", 10));
    CHECK_EQ (s (f.loadFileAsString()), std::string ("a\r\nb"));
    // Nothing left beside it: the temporary file it was written to was swapped in.
    CHECK_EQ (dir.findChildFiles (File::findFilesAndDirectories, false).size(), (size_t) 1);
    // Empty text: an empty file; no data: no file, as JUCE's.
    CHECK (f.replaceWithText (""));
    CHECK (f.existsAsFile() && f.getSize() == 0);
    CHECK (f.replaceWithData ("", 0));
    CHECK (! f.exists());
    CHECK (f.appendText ("x\n", false, false, "\n") && f.appendText ("y", false, false, "\n"));
    std::vector<String> lines;
    f.readLines (lines);
    CHECK_EQ (lines.size(), (size_t) 2);
    CHECK (lines.size() == 2 && lines[0] == "x" && lines[1] == "y");
    dir.deleteRecursively();
}

TEST ("files: bytes that aren't UTF-8 are read as JUCE reads them: the Windows code page; a mark understood; a NUL ends it")
{
    const auto dir = scratch ("files-read");
    const auto f = dir.getChildFile ("old.txt");
    CHECK (f.replaceWithData ("caf\xe9 \x80", 6));                       // cp1252: é and €
    CHECK_EQ (s (f.loadFileAsString()), std::string ("caf\xc3\xa9 \xe2\x82\xac"));
    CHECK (f.replaceWithData ("\xef\xbb\xbfok", 5));                     // UTF-8's mark
    CHECK_EQ (s (f.loadFileAsString()), std::string ("ok"));
    CHECK (f.replaceWithData ("\xfe\xff\0h\0i", 6));                     // UTF-16, big-endian
    CHECK_EQ (s (f.loadFileAsString()), std::string ("hi"));
    CHECK (f.replaceWithData ("ab\0cd", 5));
    CHECK_EQ (s (f.loadFileAsString()), std::string ("ab"));
    dir.deleteRecursively();
}

TEST ("files: folders made, listed, searched, moved, copied and deleted")
{
    const auto dir = scratch ("files-folders");
    CHECK (dir.getChildFile ("a/b/c").createDirectory().wasOk());
    CHECK (dir.getChildFile ("a/b/c").isDirectory());
    CHECK (dir.getChildFile ("a/one.wav").create().wasOk());
    CHECK (dir.getChildFile ("a/b/two.WAV").replaceWithText ("12345", false, false, nullptr));
    CHECK (dir.getChildFile ("a/.hidden.wav").create().wasOk());
    CHECK (dir.getChildFile ("a/notes.txt").create().wasOk());
    CHECK_EQ (dir.getChildFile ("a/b/two.WAV").getSize(), (std::int64_t) 5);

    const auto a = dir.getChildFile ("a");
    CHECK_EQ (names (a.findChildFiles (File::findFiles, false, "*.wav")), (std::vector<std::string> { ".hidden.wav", "one.wav" }));
#if defined (_WIN32)   // a dot first doesn't hide a file on Windows (its attribute does), as JUCE's
    CHECK_EQ (names (a.findChildFiles (File::findFiles | File::ignoreHiddenFiles, false, "*.wav")), (std::vector<std::string> { ".hidden.wav", "one.wav" }));
#else
    CHECK_EQ (names (a.findChildFiles (File::findFiles | File::ignoreHiddenFiles, false, "*.wav")), (std::vector<std::string> { "one.wav" }));
#endif
    CHECK_EQ (names (a.findChildFiles (File::findDirectories, false)), (std::vector<std::string> { "b" }));
    CHECK_EQ (names (a.findChildFiles (File::findFiles, false, "*.txt;*.wav")), (std::vector<std::string> { ".hidden.wav", "notes.txt", "one.wav" }));
    // Recursive, the name matched by JUCE's own rule: case ignored but on Linux.
    const auto deep = names (a.findChildFiles (File::findFiles, true, "*.wav"));
    if (File::areFileNamesCaseSensitive()) CHECK_EQ (deep, (std::vector<std::string> { ".hidden.wav", "one.wav" }));
    else CHECK_EQ (deep, (std::vector<std::string> { ".hidden.wav", "one.wav", "two.WAV" }));

    // A name taken: the next free one, as JUCE's.
    CHECK_EQ (s (a.getNonexistentChildFile ("one", ".wav").getFileName()), std::string ("one(2).wav"));
    CHECK_EQ (s (a.getNonexistentChildFile ("one", ".wav", false).getFileName()), std::string ("one2.wav"));
    CHECK_EQ (s (a.getChildFile ("one.wav").getNonexistentSibling().getFileName()), std::string ("one(2).wav"));

    const auto moved = dir.getChildFile ("moved.txt");
    CHECK (a.getChildFile ("notes.txt").moveFileTo (moved));
    CHECK (moved.existsAsFile() && ! a.getChildFile ("notes.txt").exists());
    const auto copy = dir.getChildFile ("copy.wav");
    CHECK (a.getChildFile ("b/two.WAV").copyFileTo (copy));
    CHECK_EQ (copy.getSize(), (std::int64_t) 5);

    CHECK (copy.setLastModificationTime (1'700'000'000'000));
    CHECK_EQ (copy.getLastModificationTime(), (std::int64_t) 1'700'000'000'000);

    CHECK (! a.deleteFile());          // not empty
    CHECK (a.deleteRecursively());
    CHECK (! a.exists());
    CHECK (dir.getChildFile ("not there").deleteFile());   // nothing there: done
    CHECK (dir.deleteRecursively());
}

TEST ("files: the system's places, as JUCE gives them")
{
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    CHECK (home.isDirectory());
    CHECK (File::getSpecialLocation (File::tempDirectory).isDirectory());
    CHECK (File::getSpecialLocation (File::currentExecutableFile).existsAsFile());
    CHECK (File::getCurrentWorkingDirectory().isDirectory());
#if defined (__APPLE__)
    CHECK (File::getSpecialLocation (File::userMusicDirectory) == home.getChildFile ("Music"));
    CHECK (File::getSpecialLocation (File::userApplicationDataDirectory) == home.getChildFile ("Library"));
#endif
    const auto t = File::createTempFile (".wav");
    CHECK (! t.exists() && t.hasFileExtension ("wav") && t.getFileName().startsWith ("temp_"));
}

TEST ("files: Move to Trash takes it away (on CI only: here it would be the musician's own Trash)")
{
    const char* ci = std::getenv ("CI");
    if (ci == nullptr || std::string (ci) != "true") return;
    const auto dir = scratch ("files-trash");
    const auto f = dir.getChildFile ("Kalibre trash test.txt");
    CHECK (f.replaceWithText ("x"));
    const bool trashed = f.moveToTrash();
    std::printf ("  moved to the Trash: %s\n", trashed ? "yes" : "no (none here)");
    if (trashed) CHECK (! f.exists());
    CHECK (dir.getChildFile ("not there").moveToTrash());   // nothing there: done
    dir.deleteRecursively();
}

namespace
{
// Another program's file type, as JUCE's File is to kf: its path from getFullPathName().
struct TheirPath { std::string s; std::string toStdString() const { return s; } };
struct TheirFile
{
    TheirPath p;
    TheirPath getFullPathName() const { return p; }
};
kf::String nameOf (const kf::File& f) { return f.getFileName(); }
}

TEST ("files: another program's file (JUCE's, until the views move) is taken where kf's is asked for, the same path")
{
   #if defined (_WIN32)
    const TheirFile theirs { { "C:\\Music\\Song.kalibre" } };
   #else
    const TheirFile theirs { { "/Music/Song.kalibre" } };
   #endif
    CHECK (nameOf (theirs) == "Song.kalibre");
    const kf::File ours = theirs;
    CHECK (ours.getFullPathName() == kf::String (theirs.p.s));
    CHECK (kf::File (TheirFile {}) == kf::File());
}
