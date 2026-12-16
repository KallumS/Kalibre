// Layer 6, piece 7 (decision 0199): what the engine needed from kf::String and kf::File
// to leave JUCE's text and files, each proved against JUCE's on input made by chance.
#include "Check.h"
#include "Files.h"
#include "Text.h"

#include <juce_core/juce_core.h>

#include <cstring>
#include <random>

namespace
{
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

int failures = 0;
void same (bool ok, const char* what, const std::string& a)
{
    if (ok) return;
    if (++failures <= 20)
        std::printf ("  differs: %s on \"%s\"\n", what, juce::String (a).replace ("\n", "\\n").replace ("\r", "\\r").toRawUTF8());
}

bool sameList (const std::vector<kf::String>& k, const juce::StringArray& j)
{
    if ((int) k.size() != j.size()) return false;
    for (int i = 0; i < j.size(); ++i)
        if (juce::String (k[(size_t) i].toStdString()) != j[i]) return false;
    return true;
}

// The same list, in kf's and in JUCE's.
std::vector<kf::String> listOf (std::mt19937& rng, juce::StringArray& j)
{
    std::vector<kf::String> k;
    const int n = (int) (rng() % 7);
    for (int i = 0; i < n; ++i)
    {
        const auto s = rng() % 3 == 0 && ! k.empty() ? k[rng() % k.size()].toStdString() : randomText (rng, 3);
        k.emplace_back (s);
        j.add (juce::String (s));
    }
    return k;
}
}

TEST ("stage 6 (0199, layer 6): a list of text is cut, searched, cleaned and sorted as JUCE's StringArray does, on 20,000 made by chance")
{
    failures = 0;
    std::mt19937 rng (1997);
    const char* const breaks[] = { ",", ";", " ", ":", "|", " \t", ",;", "\xc3\xa9", "" };
    const char* const quotes[] = { "", "\"", "\"'" };
    for (int round = 0; round < 20000; ++round)
    {
        const std::string a = randomText (rng, 10);
        const auto br = breaks[rng() % std::size (breaks)], qu = quotes[rng() % std::size (quotes)];
        same (sameList (kf::fromTokens (a, br, qu), juce::StringArray::fromTokens (juce::String (a), br, qu)), "fromTokens", a);
        const bool keepQuoted = rng() % 2 == 0;
        same (sameList (kf::fromTokens (a, keepQuoted), juce::StringArray::fromTokens (juce::String (a), keepQuoted)), "fromTokens (spaces)", a);
        same (sameList (kf::fromLines (a), juce::StringArray::fromLines (juce::String (a))), "fromLines", a);

        juce::StringArray j;
        auto k = listOf (rng, j);
        const std::string s = rng() % 2 == 0 && ! k.empty() ? k[rng() % k.size()].toStdString() : randomText (rng, 2);
        const bool ic = rng() % 2 == 0;
        const int start = (int) (rng() % 5) - 1;
        same (kf::indexOf (k, s, ic, start) == j.indexOf (juce::String (s), ic, start), "indexOf", s);
        same (kf::contains (k, s, ic) == j.contains (juce::String (s), ic), "contains", s);
        switch (rng() % 7)
        {
            case 0: same (kf::addIfNotAlreadyThere (k, s, ic) == j.addIfNotAlreadyThere (juce::String (s), ic), "addIfNotAlreadyThere", s); break;
            case 1: kf::removeDuplicates (k, ic); j.removeDuplicates (ic); break;
            case 2: kf::removeEmptyStrings (k, ic); j.removeEmptyStrings (ic); break;
            case 3: kf::removeString (k, s, ic); j.removeString (juce::String (s), ic); break;
            case 4: kf::sort (k, ic); j.sort (ic); break;
            case 5: kf::sortNatural (k); j.sortNatural(); break;
            default: same (juce::String (kf::join (k, s).toStdString()) == j.joinIntoString (juce::String (s)), "join", s); break;
        }
        same (sameList (k, j), "the list after", a);
    }
    std::printf ("  %d differences in 20,000 rounds\n", failures);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): text is copied into a buffer of a given size as JUCE's String::copyToUTF8 copies it, on 20,000 made by chance")
{
    failures = 0;
    std::mt19937 rng (2026);
    for (int round = 0; round < 20000; ++round)
    {
        std::string a = randomText (rng, 12);
        if (rng() % 8 == 0) a.insert ((size_t) (rng() % (a.size() + 1)), 1, '\0');
        const kf::String k (a);
        const auto j = juce::String::fromUTF8 (a.data(), (int) a.size());
        const auto need = j.copyToUTF8 (nullptr, 0);
        same (k.copyToUTF8 (nullptr, 0) == need, "bytes needed", a);
        const auto size = (std::size_t) (rng() % (need + 3));
        char kb[512], jb[512];
        std::memset (kb, 0x55, sizeof kb);
        std::memset (jb, 0x55, sizeof jb);
        const auto kn = k.copyToUTF8 (kb, size);
        const auto jn = j.copyToUTF8 (jb, size);
        same (kn == jn && std::memcmp (kb, jb, sizeof kb) == 0, "copied", a);
    }
    std::printf ("  %d differences in 20,000 rounds\n", failures);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): text is copied into a buffer of a given size as JUCE's String::copyToUTF16 copies it, on 20,000 made by chance")
{
    failures = 0;
    std::mt19937 rng (2027);
    for (int round = 0; round < 20000; ++round)
    {
        std::string a = randomText (rng, 12);
        if (rng() % 8 == 0) a.insert ((size_t) (rng() % (a.size() + 1)), 1, '\0');
        const kf::String k (a);
        const auto j = juce::String::fromUTF8 (a.data(), (int) a.size());
        const auto need = j.copyToUTF16 (nullptr, 0);
        same (k.copyToUTF16 (nullptr, 0) == need, "bytes needed", a);
        const auto size = (std::size_t) (rng() % (need + 5));
        char16_t kb[256];
        juce::CharPointer_UTF16::CharType jb[256];
        static_assert (sizeof kb == sizeof jb);
        std::memset (kb, 0x55, sizeof kb);
        std::memset (jb, 0x55, sizeof jb);
        const auto kn = k.copyToUTF16 (kb, size);
        const auto jn = j.copyToUTF16 (jb, size);
        same (kn == jn && std::memcmp (kb, jb, sizeof kb) == 0, "copied", a);
    }
    std::printf ("  %d differences in 20,000 rounds\n", failures);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): the disk's roots are JUCE's findFileSystemRoots, in its order (the patch search's drives on Windows)")
{
    juce::Array<juce::File> juces;
    juce::File::findFileSystemRoots (juces);
    const auto own = kf::File::findFileSystemRoots();
    CHECK_EQ ((int) own.size(), juces.size());
    for (int i = 0; i < juce::jmin ((int) own.size(), juces.size()); ++i)
        CHECK_EQ (juce::String (own[(size_t) i].getFullPathName().toStdString()), juces[i].getFullPathName());
    CHECK (! own.empty());
}

TEST ("stage 6 (0199, layer 6): a folder is walked as JUCE's RangedDirectoryIterator walks it, in its order, links and loops of links among them, on 40 trees made by chance (the library scan)")
{
    std::mt19937 rng (2028);
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Walks");
    const char* const names[] = { "a", "B", "Strings", "\xc3\xa9t\xc3\xa9", ".hidden", "Loops", "kick.wav", "Kick.WAV", "song.mid", "notes.txt", "x y" };
    const char* const wildcards[] = { "*", "*.wav;*.mid;*.midi", "?ick.*" };
    const int kinds[] = { 2, 3, 7 };
    int differences = 0, linksMade = 0, walks = 0, found = 0, targets = 0, skipped = 0;
    auto differ = [&differences] (const juce::String& what)
    {
        if (++differences <= 20) std::printf ("  differs: %s\n", what.toRawUTF8());
    };
    for (int tree = 0; tree < 40; ++tree)
    {
        root.deleteRecursively (false);
        root.createDirectory();
        std::vector<juce::File> folders { root }, all;
        const int n = 4 + (int) (rng() % 24);
        for (int i = 0; i < n; ++i)
        {
            const auto parent = folders[rng() % folders.size()];
            const auto f = parent.getChildFile (juce::String::fromUTF8 (names[rng() % std::size (names)]) + (rng() % 3 == 0 ? juce::String (i) : juce::String()));
            if (f.exists() || f.isSymbolicLink()) continue;
            switch (rng() % 6)
            {
                case 0: case 1: f.createDirectory(); folders.push_back (f); break;
                case 2: case 3:
                    f.replaceWithText (juce::String::repeatedString ("x", (int) (rng() % 300)));
                    f.setLastModificationTime (juce::Time ((juce::int64) 1600000000000LL + (juce::int64) (rng() % 100000000)));
                    break;
                default:
                {
                    // A link: to a folder (an ancestor or not), a file, another link or nowhere,
                    // its text a whole path or one from its own folder.
                    const auto target = rng() % 3 != 0 ? folders[rng() % folders.size()] : all.empty() ? root : all[rng() % all.size()];
                    auto text = rng() % 2 == 0 ? target.getFullPathName() : target.getRelativePathFrom (parent);
                    if (rng() % 8 == 0) text = "nowhere" + juce::String (i);
                    if (juce::File::createSymbolicLink (f, text, false)) ++linksMade;
                    break;
                }
            }
            all.push_back (f);
        }
        for (auto& f : all)
        {
            ++targets;
            const auto j = f.getLinkedTarget().getFullPathName();
            const auto k = juce::String (kf::File (f).getLinkedTarget().getFullPathName().toStdString());
            if (j != k) differ ("the target of " + f.getFullPathName() + ": " + j + " against " + k);
        }
        constexpr size_t most = 400;   // a link to a link is followed deeper and deeper (JUCE's rule looks one link deep)
        // Where links lead back up, following them never ends. A walk that reports every folder
        // it goes into ("*", folders too) is stopped at the most; one that reports fewer can
        // wander for ever finding nothing (CI's Linux, where Kick.WAV and kick.wav are two files,
        // made such a tree). So on a tree whose whole walk reaches the most, only those are compared.
        size_t whole = 0;
        for (const auto& e : juce::RangedDirectoryIterator (root, true, "*", juce::File::findFilesAndDirectories, juce::File::FollowSymlinks::noCycles))
        {
            juce::ignoreUnused (e);
            if (++whole >= most) break;
        }
        const bool endless = whole >= most;
        for (auto* w : wildcards)
            for (bool recursive : { true, false })
                for (int what : kinds)
                    for (auto follow : { juce::File::FollowSymlinks::no, juce::File::FollowSymlinks::noCycles })
                    {
                        if (endless && recursive && follow == juce::File::FollowSymlinks::noCycles
                            && ! (juce::String (w) == "*" && (what & juce::File::findDirectories) != 0)) { ++skipped; continue; }
                        ++walks;
                        std::vector<juce::String> jl, kl;
                        auto line = [] (const juce::String& path, bool dir, bool hidden, juce::int64 size, juce::int64 modified)
                        {
                            return path + (dir ? " dir" : " file") + (hidden ? " hidden " : " shown ") + juce::String (size) + " " + juce::String (modified);
                        };
                        for (const auto& e : juce::RangedDirectoryIterator (root, recursive, w, what, follow))
                        {
                            jl.push_back (line (e.getFile().getFullPathName(), e.isDirectory(), e.isHidden(), e.getFileSize(), e.getModificationTime().toMilliseconds()));
                            if (jl.size() >= most) break;
                        }
                        kf::File (root).findChildFiles (what, recursive, kf::String (w),
                                                        follow == juce::File::FollowSymlinks::no ? kf::File::FollowSymlinks::no : kf::File::FollowSymlinks::noCycles,
                                                        [&] (const kf::File::Found& e)
                                                        {
                                                            kl.push_back (line (juce::String (e.file.getFullPathName().toStdString()), e.isDirectory, e.isHidden, e.size, e.modified));
                                                            return kl.size() < most;
                                                        });
                        found += (int) jl.size();
                        if (jl != kl)
                        {
                            size_t at = 0;
                            while (at < jl.size() && at < kl.size() && jl[at] == kl[at]) ++at;
                            differ ("tree " + juce::String (tree) + ", " + w + (recursive ? " in folders" : "") + " kind " + juce::String (what)
                                    + (follow == juce::File::FollowSymlinks::no ? " no links" : " no cycles") + ": " + juce::String ((int) jl.size()) + " against "
                                    + juce::String ((int) kl.size()) + "; at " + juce::String ((int) at) + " "
                                    + (at < jl.size() ? jl[at] : juce::String ("(end)")) + " | " + (at < kl.size() ? kl[at] : juce::String ("(end)")));
                        }
                    }
    }
    root.deleteRecursively (false);
    std::printf ("  %d walks (%d found), %d not walked (links without end), %d targets, %d links made, %d differences\n", walks, found, skipped, targets, linksMade, differences);
    CHECK (linksMade > 0 || juce::SystemStats::getOperatingSystemType() == juce::SystemStats::Windows);   // Windows may refuse to make links
    CHECK_EQ (differences, 0);
}
