// Layer 6, piece 7 (decision 0199): what the engine needed from kf::String and kf::File
// to leave JUCE's text and files, each proved against JUCE's on input made by chance.
// Since piece 8 of layer 7, JUCE's answers to the text tests' 60,000 cases are kept
// (Tests/App/References/text-files/, a fingerprint a case, as docs/framework/README.md's
// "Proving parity" 6 says); the disk's roots and the walks are this computer's own, so they
// ask JUCE while it's here, and after, check Kalibre's answers against the disk itself.
#include "Check.h"
#include "Files.h"
#include "References.h"
#include "Text.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_core/juce_core.h>
#endif

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace
{
namespace refs = kal::testing::references;

const char* const pieces[] = {
    "a", "b", "B", "z", "Z", "e", "E", "0", "1", "9", " ", "\t", "\n", "\r", "\r\n", ",", ";", "|", ":", "\"", "'",
    "\xc3\xa9", "\xc3\x89", "\xce\xa3", "\xcf\x83", "\xe2\x82\xac", "\xf0\x9f\x8e\xb9", "\xc2\xa0", "\xff", "\xe2\x82",
    "Track ", "track ", "10", "2", "02", "Strings", "STRINGS",
};

std::string randomText (std::mt19937& rng, int most)
{
    std::string s;
    const int n = (int) (rng() % (unsigned) (most + 1));
    for (int i = 0; i < n; ++i) s += pieces[rng() % std::size (pieces)];
    return s;
}

// Each side's calls, so one scene asks either.
struct KfText
{
    using List = std::vector<kf::String>;
    static std::string str (const kf::String& s) { return s.toStdString(); }
    static List fromTokens (const std::string& a, const char* br, const char* qu) { return kf::fromTokens (a, br, qu); }
    static List fromTokens (const std::string& a, bool keepQuoted) { return kf::fromTokens (a, keepQuoted); }
    static List fromLines (const std::string& a) { return kf::fromLines (a); }
    static void add (List& l, const std::string& s) { l.emplace_back (s); }
    static size_t size (const List& l) { return l.size(); }
    static std::string at (const List& l, size_t i) { return l[i].toStdString(); }
    static int indexOf (const List& l, const std::string& s, bool ic, int start) { return kf::indexOf (l, s, ic, start); }
    static bool contains (const List& l, const std::string& s, bool ic) { return kf::contains (l, s, ic); }
    static bool addIfNotAlreadyThere (List& l, const std::string& s, bool ic) { return kf::addIfNotAlreadyThere (l, s, ic); }
    static void removeDuplicates (List& l, bool ic) { kf::removeDuplicates (l, ic); }
    static void removeEmptyStrings (List& l, bool ic) { kf::removeEmptyStrings (l, ic); }
    static void removeString (List& l, const std::string& s, bool ic) { kf::removeString (l, s, ic); }
    static void sort (List& l, bool ic) { kf::sort (l, ic); }
    static void sortNatural (List& l) { kf::sortNatural (l); }
    static std::string join (const List& l, const std::string& s) { return kf::join (l, s).toStdString(); }
    static size_t utf8 (const std::string& a, char* b, size_t n) { return kf::String (a).copyToUTF8 (b, n); }
    static size_t utf16 (const std::string& a, char16_t* b, size_t n) { return kf::String (a).copyToUTF16 (b, n); }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceText
{
    using List = juce::StringArray;
    static std::string str (const juce::String& s) { return s.toStdString(); }
    static List fromTokens (const std::string& a, const char* br, const char* qu) { return juce::StringArray::fromTokens (juce::String (a), br, qu); }
    static List fromTokens (const std::string& a, bool keepQuoted) { return juce::StringArray::fromTokens (juce::String (a), keepQuoted); }
    static List fromLines (const std::string& a) { return juce::StringArray::fromLines (juce::String (a)); }
    static void add (List& l, const std::string& s) { l.add (juce::String (s)); }
    static size_t size (const List& l) { return (size_t) l.size(); }
    static std::string at (const List& l, size_t i) { return l[(int) i].toStdString(); }
    static int indexOf (const List& l, const std::string& s, bool ic, int start) { return l.indexOf (juce::String (s), ic, start); }
    static bool contains (const List& l, const std::string& s, bool ic) { return l.contains (juce::String (s), ic); }
    static bool addIfNotAlreadyThere (List& l, const std::string& s, bool ic) { return l.addIfNotAlreadyThere (juce::String (s), ic); }
    static void removeDuplicates (List& l, bool ic) { l.removeDuplicates (ic); }
    static void removeEmptyStrings (List& l, bool ic) { l.removeEmptyStrings (ic); }
    static void removeString (List& l, const std::string& s, bool ic) { l.removeString (juce::String (s), ic); }
    static void sort (List& l, bool ic) { l.sort (ic); }
    static void sortNatural (List& l) { l.sortNatural(); }
    static std::string join (const List& l, const std::string& s) { return l.joinIntoString (juce::String (s)).toStdString(); }
    static size_t utf8 (const std::string& a, char* b, size_t n) { return juce::String::fromUTF8 (a.data(), (int) a.size()).copyToUTF8 (b, n); }
    static size_t utf16 (const std::string& a, char16_t* b, size_t n)
    {
        static_assert (sizeof (juce::CharPointer_UTF16::CharType) == sizeof (char16_t));
        return juce::String::fromUTF8 (a.data(), (int) a.size()).copyToUTF16 (reinterpret_cast<juce::CharPointer_UTF16::CharType*> (b), n);
    }
};
#endif

// Text as characters: a piece that isn't whole UTF-8 written as U+FFFD, a mark for each
// longest broken piece, as JUCE's String writes it. Kalibre's keeps the bytes it was given;
// the test was always of the lists, not of broken bytes (before, Kalibre's answers were
// made JUCE's text before they were compared).
std::string asCharacters (const std::string& s)
{
    std::string out;
    const auto* p = reinterpret_cast<const unsigned char*> (s.data());
    const size_t n = s.size();
    for (size_t i = 0; i < n;)
    {
        const unsigned c = p[i];
        size_t len = c < 0x80 ? 1 : (c >= 0xc2 && c <= 0xdf) ? 2 : (c >= 0xe0 && c <= 0xef) ? 3 : (c >= 0xf0 && c <= 0xf4) ? 4 : 0;
        size_t good = len == 0 ? 0 : 1;
        for (size_t k = 1; k < len && i + k < n; ++k)
        {
            const unsigned d = p[i + k];
            const unsigned lo = (k == 1 && c == 0xe0) ? 0xa0 : (k == 1 && c == 0xf0) ? 0x90 : 0x80;
            const unsigned hi = (k == 1 && c == 0xed) ? 0x9f : (k == 1 && c == 0xf4) ? 0x8f : 0xbf;
            if (d < lo || d > hi) break;
            ++good;
        }
        if (len != 0 && good == len) { out.append (s, i, len); i += len; }
        else { out += "\xef\xbf\xbd"; i += std::max<size_t> (good, 1); }
    }
    return out;
}

template <typename X>
std::string written (const typename X::List& l)
{
    std::string s = std::to_string (X::size (l)) + ":";
    for (size_t i = 0; i < X::size (l); ++i) s += asCharacters (X::at (l, i)) + "\x1f";
    return s;
}

// A case a line: every answer the round gave, and the list after.
template <typename X>
std::vector<std::string> lists()
{
    std::vector<std::string> out;
    std::mt19937 rng (1997);
    const char* const breaks[] = { ",", ";", " ", ":", "|", " \t", ",;", "\xc3\xa9", "" };
    const char* const quotes[] = { "", "\"", "\"'" };
    for (int round = 0; round < 20000; ++round)
    {
        const std::string a = randomText (rng, 10);
        const auto br = breaks[rng() % std::size (breaks)], qu = quotes[rng() % std::size (quotes)];
        std::string line = written<X> (X::fromTokens (a, br, qu)) + "\x1e";
        const bool keepQuoted = rng() % 2 == 0;
        line += written<X> (X::fromTokens (a, keepQuoted)) + "\x1e" + written<X> (X::fromLines (a)) + "\x1e";

        typename X::List l;
        const int n = (int) (rng() % 7);
        for (int i = 0; i < n; ++i)
            X::add (l, rng() % 3 == 0 && X::size (l) > 0 ? X::at (l, rng() % X::size (l)) : randomText (rng, 3));
        const std::string s = rng() % 2 == 0 && X::size (l) > 0 ? X::at (l, rng() % X::size (l)) : randomText (rng, 2);
        const bool ic = rng() % 2 == 0;
        const int start = (int) (rng() % 5) - 1;
        line += std::to_string (X::indexOf (l, s, ic, start)) + (X::contains (l, s, ic) ? " in" : " out") + "\x1e";
        switch (rng() % 7)
        {
            case 0: line += X::addIfNotAlreadyThere (l, s, ic) ? "added" : "there"; break;
            case 1: X::removeDuplicates (l, ic); break;
            case 2: X::removeEmptyStrings (l, ic); break;
            case 3: X::removeString (l, s, ic); break;
            case 4: X::sort (l, ic); break;
            case 5: X::sortNatural (l); break;
            default: line += asCharacters (X::join (l, s)); break;
        }
        out.push_back (line + "\x1e" + written<X> (l));
    }
    return out;
}

// Copied into a buffer of a size made by chance: the count, and the whole buffer after.
template <typename X, typename Char>
std::vector<std::string> copies (unsigned seed, int slack)
{
    std::vector<std::string> out;
    std::mt19937 rng (seed);
    for (int round = 0; round < 20000; ++round)
    {
        std::string a = randomText (rng, 12);
        if (rng() % 8 == 0) a.insert ((size_t) (rng() % (a.size() + 1)), 1, '\0');
        Char b[512 / sizeof (Char)];
        auto copy = [&] (Char* to, size_t n) { if constexpr (sizeof (Char) == 1) return X::utf8 (a, to, n); else return X::utf16 (a, to, n); };
        const auto need = copy (nullptr, 0);
        const auto size = (std::size_t) (rng() % (need + (size_t) slack));
        std::memset (b, 0x55, sizeof b);
        const auto copied = copy (b, size);
        out.push_back (std::to_string (need) + " " + std::to_string (copied) + " " + std::string (reinterpret_cast<const char*> (b), sizeof b));
    }
    return out;
}

int checkKept (const char* file, const std::vector<std::string>& ours)
{
    const int differ = refs::differingLines (file, ours);
    std::printf ("  %d of %d cases apart from JUCE's\n", differ, (int) ours.size());
    return differ;
}
}

TEST ("stage 6 (0199, layer 6): a list of text is cut, searched, cleaned and sorted as JUCE's StringArray does, on 20,000 made by chance")
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("text-files/lists.txt", lists<JuceText>());
   #endif
    CHECK_EQ (checkKept ("text-files/lists.txt", lists<KfText>()), 0);
}

TEST ("stage 6 (0199, layer 6): text is copied into a buffer of a given size as JUCE's String::copyToUTF8 copies it, on 20,000 made by chance")
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("text-files/utf8.txt", copies<JuceText, char> (2026, 3));
   #endif
    CHECK_EQ (checkKept ("text-files/utf8.txt", copies<KfText, char> (2026, 3)), 0);
}

TEST ("stage 6 (0199, layer 6): text is copied into a buffer of a given size as JUCE's String::copyToUTF16 copies it, on 20,000 made by chance")
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("text-files/utf16.txt", copies<JuceText, char16_t> (2027, 5));
   #endif
    CHECK_EQ (checkKept ("text-files/utf16.txt", copies<KfText, char16_t> (2027, 5)), 0);
}

TEST ("stage 6 (0199, layer 6): the disk's roots are JUCE's findFileSystemRoots, in its order (the patch search's drives on Windows)")
{
    const auto own = kf::File::findFileSystemRoots();
    CHECK (! own.empty());
    // This computer's own: each a folder that's there, none twice.
    std::set<std::string> seen;
    for (auto& r : own)
    {
        CHECK (r.isDirectory());
        CHECK (seen.insert (r.getFullPathName().toStdString()).second);
    }
   #if ! KF_WINDOWS
    if (! own.empty()) CHECK_EQ (own.front().getFullPathName(), kf::String ("/"));
   #endif
   #if KALIBRE_TESTS_ASK_JUCE
    juce::Array<juce::File> juces;
    juce::File::findFileSystemRoots (juces);
    CHECK_EQ ((int) own.size(), juces.size());
    for (int i = 0; i < juce::jmin ((int) own.size(), juces.size()); ++i)
        CHECK_EQ (own[(size_t) i].getFullPathName().toStdString(), juces[i].getFullPathName().toStdString());
   #endif
}

namespace
{
std::filesystem::path fsPath (const kf::String& s)
{
    const auto u = s.toStdString();
    return std::filesystem::path (std::u8string (u.begin(), u.end()));
}

std::string lineOf (const std::string& path, bool dir, bool hidden, std::int64_t size, std::int64_t modified)
{
    return path + (dir ? " dir" : " file") + (hidden ? " hidden " : " shown ") + std::to_string (size) + " " + std::to_string (modified);
}
} // namespace

TEST ("stage 6 (0199, layer 6): a folder is walked as JUCE's RangedDirectoryIterator walks it, in its order, links and loops of links among them, on 40 trees made by chance (the library scan)")
{
    std::mt19937 rng (2028);
    const auto root = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Walks");
    const auto rootPath = root.getFullPathName().toStdString();
    const char* const names[] = { "a", "B", "Strings", "\xc3\xa9t\xc3\xa9", ".hidden", "Loops", "kick.wav", "Kick.WAV", "song.mid", "notes.txt", "x y" };
    const char* const wildcards[] = { "*", "*.wav;*.mid;*.midi", "?ick.*" };
    const int kinds[] = { 2, 3, 7 };
    int differences = 0, linksMade = 0, walks = 0, found = 0, targets = 0, skipped = 0, wrong = 0;
    auto differ = [&differences] (const std::string& what)
    {
        if (++differences <= 20) std::printf ("  differs: %s\n", what.c_str());
    };
    auto isWrong = [&wrong] (const std::string& what)
    {
        if (++wrong <= 20) std::printf ("  not as the disk has it: %s\n", what.c_str());
    };
    for (int tree = 0; tree < 40; ++tree)
    {
        root.deleteRecursively (false);
        root.createDirectory();
        std::vector<kf::File> folders { root }, all;
        const int n = 4 + (int) (rng() % 24);
        for (int i = 0; i < n; ++i)
        {
            const auto parent = folders[rng() % folders.size()];
            const auto f = parent.getChildFile (kf::String (names[rng() % std::size (names)]) + (rng() % 3 == 0 ? kf::String (std::to_string (i)) : kf::String()));
            if (f.exists() || f.isSymbolicLink()) continue;
            switch (rng() % 6)
            {
                case 0: case 1: f.createDirectory(); folders.push_back (f); break;
                case 2: case 3:
                    f.replaceWithText (kf::String::repeatedString ("x", (int) (rng() % 300)));
                    f.setLastModificationTime (1600000000000LL + (std::int64_t) (rng() % 100000000));
                    break;
                default:
                {
                    // A link: to a folder (an ancestor or not), a file, another link or nowhere,
                    // its text a whole path or one from its own folder.
                    const auto target = rng() % 3 != 0 ? folders[rng() % folders.size()] : all.empty() ? root : all[rng() % all.size()];
                    auto text = rng() % 2 == 0 ? target.getFullPathName() : target.getRelativePathFrom (parent);
                    if (rng() % 8 == 0) text = kf::String ("nowhere" + std::to_string (i));
                    std::error_code e;
                    if (target.isDirectory()) std::filesystem::create_directory_symlink (fsPath (text), fsPath (f.getFullPathName()), e);
                    else std::filesystem::create_symlink (fsPath (text), fsPath (f.getFullPathName()), e);
                    if (! e) ++linksMade;
                    break;
                }
            }
            all.push_back (f);
        }
       #if KALIBRE_TESTS_ASK_JUCE
        for (auto& f : all)
        {
            ++targets;
            const auto j = juce::File (f.getFullPathName().toStdString()).getLinkedTarget().getFullPathName().toStdString();
            const auto k = f.getLinkedTarget().getFullPathName().toStdString();
            if (j != k) differ ("the target of " + f.getFullPathName().toStdString() + ": " + j + " against " + k);
        }
       #endif
        constexpr size_t most = 400;   // a link to a link is followed deeper and deeper (JUCE's rule looks one link deep)
        // Where links lead back up, following them never ends. A walk that reports every folder
        // it goes into ("*", folders too) is stopped at the most; one that reports fewer can
        // wander for ever finding nothing (CI's Linux, where Kick.WAV and kick.wav are two files,
        // made such a tree). So on a tree whose whole walk reaches the most, only those are compared.
        size_t whole = 0;
        root.findChildFiles (kf::File::findFilesAndDirectories, true, "*", kf::File::FollowSymlinks::noCycles,
                             [&] (const kf::File::Found&) { return ++whole < most; });
        const bool endless = whole >= most;
        for (auto* w : wildcards)
            for (bool recursive : { true, false })
                for (int what : kinds)
                    for (auto follow : { kf::File::FollowSymlinks::no, kf::File::FollowSymlinks::noCycles })
                    {
                        if (endless && recursive && follow == kf::File::FollowSymlinks::noCycles
                            && ! (std::string (w) == "*" && (what & kf::File::findDirectories) != 0)) { ++skipped; continue; }
                        ++walks;
                        std::vector<std::string> kl;
                        std::set<std::string> paths;
                        root.findChildFiles (what, recursive, kf::String (w), follow, [&] (const kf::File::Found& e)
                        {
                            const auto path = e.file.getFullPathName().toStdString();
                            kl.push_back (lineOf (path, e.isDirectory, e.isHidden, e.size, e.modified));
                            // Kalibre's answers against the disk itself: in the tree, each once
                            // where no link is followed, a file's size its size, hidden as named.
                            if (path.rfind (rootPath, 0) != 0) isWrong (path + " is outside the tree");
                            if (follow == kf::File::FollowSymlinks::no && ! paths.insert (path).second) isWrong (path + " found twice");
                            std::error_code ec;
                            const auto st = std::filesystem::status (fsPath (e.file.getFullPathName()), ec);
                            if (! ec && std::filesystem::is_regular_file (st) && ! e.isDirectory
                                && (std::int64_t) std::filesystem::file_size (fsPath (e.file.getFullPathName()), ec) != e.size) isWrong (path + "'s size");
                           #if ! KF_WINDOWS
                            if (e.isHidden != e.file.getFileName().startsWithChar ('.')) isWrong (path + " hidden or not");
                           #endif
                            return kl.size() < most;
                        });
                        found += (int) kl.size();
                        // Nothing followed, not in folders, everything: each that's in the root is found.
                        if (follow == kf::File::FollowSymlinks::no && ! recursive && what == kf::File::findFilesAndDirectories && std::string (w) == "*")
                            for (const auto& entry : std::filesystem::directory_iterator (fsPath (root.getFullPathName())))
                            {
                                const auto u = entry.path().u8string();
                                const std::string path (u.begin(), u.end());
                                if (! entry.is_symlink() && paths.count (path) == 0) isWrong (path + " not found");
                            }
                       #if KALIBRE_TESTS_ASK_JUCE
                        std::vector<std::string> jl;
                        const auto jf = follow == kf::File::FollowSymlinks::no ? juce::File::FollowSymlinks::no : juce::File::FollowSymlinks::noCycles;
                        for (const auto& e : juce::RangedDirectoryIterator (juce::File (rootPath), recursive, w, what, jf))
                        {
                            jl.push_back (lineOf (e.getFile().getFullPathName().toStdString(), e.isDirectory(), e.isHidden(), e.getFileSize(), e.getModificationTime().toMilliseconds()));
                            if (jl.size() >= most) break;
                        }
                        if (jl != kl)
                        {
                            size_t at = 0;
                            while (at < jl.size() && at < kl.size() && jl[at] == kl[at]) ++at;
                            differ ("tree " + std::to_string (tree) + ", " + w + (recursive ? " in folders" : "") + " kind " + std::to_string (what)
                                    + (follow == kf::File::FollowSymlinks::no ? " no links" : " no cycles") + ": " + std::to_string (jl.size()) + " against "
                                    + std::to_string (kl.size()) + "; at " + std::to_string (at) + " "
                                    + (at < jl.size() ? jl[at] : std::string ("(end)")) + " | " + (at < kl.size() ? kl[at] : std::string ("(end)")));
                        }
                       #endif
                    }
    }
    root.deleteRecursively (false);
    std::printf ("  %d walks (%d found), %d not walked (links without end), %d targets, %d links made, %d differences, %d not as the disk has it\n",
                 walks, found, skipped, targets, linksMade, differences, wrong);
   #if ! KF_WINDOWS
    CHECK (linksMade > 0);   // Windows may refuse to make links
   #endif
    CHECK_EQ (differences, 0);
    CHECK_EQ (wrong, 0);
}
