// JUCE's answers kept as files (0199 layer 7, piece 5c, step 4, part 4): what JUCE
// played and said, recorded on the Mac before JUCE goes, for the tests to compare
// Kalibre's own with after. They live in Tests/App/References/. On Kalibre's own
// files since piece 8, which records the rest of the parity tests' answers here.
//
// KALIBRE_RECORD_REFERENCES=1 writes them (into the source folder, to commit). Otherwise,
// while JUCE's graph is still there, a test checks JUCE's live answer is the one kept: on
// the Mac the same to the last bit, as it was recorded there (elsewhere a difference is
// said, not failed: Kalibre answers as the Mac's JUCE on every system).

#pragma once

#include "Check.h"
#include "BuiltFor.h"

#include "Files.h"
#include "Screens.h"
#include "Text.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#if KF_MAC
 #include <sys/sysctl.h>
#endif

// While JUCE was still fetched, a test asked it live and checked the kept answers were still
// its answers (until JUCE went, 0199 layer 7, piece 9); that side went with JUCE's fetch (0199 layer 7, piece 9).

namespace kal::testing::references
{
inline kf::File folder() { return kf::File (KALIBRE_SOURCE_DIR).getChildFile ("Tests/App/References"); }
inline bool recording() { const char* v = std::getenv ("KALIBRE_RECORD_REFERENCES"); return v != nullptr && *v != 0 && *v != '0'; }
inline const char* systemName();

// A Release build's own answers, where JUCE's were that build's own: an optimised build
// rounds its own way, so Build 910 found JUCE's pictures and sums apart between Linux's
// Debug and Release builds, and between CI's Mac (Release, macOS 15) and this Mac (Debug,
// macOS 27). Kept as "<name>-<system>-release…" beside "<name>-<system>…", and read in a
// Release build where there's one (not while recording: what's recorded is sorted after).
inline kf::File fileOfTheBuild (const kf::String& name)
{
    // A shared answer one system gives apart is kept beside it as "<x>-<system>": Windows'
    // network and shape cases (Build 915), its own copy found first.
    if (! recording() && name.lastIndexOf (kf::String ("-") + systemName()) < 0 && name.lastIndexOf (".") > 0)
    {
        const int dot = name.lastIndexOf (".");
        const auto own = folder().getChildFile (name.substring (0, dot) + "-" + systemName() + name.substring (dot));
        if (own.existsAsFile()) return own;
    }
   #ifdef NDEBUG
    const kf::String marker = kf::String ("-") + systemName();
    const int at = name.lastIndexOf (marker);
    if (! recording() && at >= 0 && ! name.contains ("-release") && ! name.contains ("-debug"))
    {
        const auto release = folder().getChildFile (name.substring (0, at + marker.length()) + "-release" + name.substring (at + marker.length()));
        if (release.existsAsFile()) return release;
    }
   #endif
    return folder().getChildFile (name);
}

// A macOS's own answers (0226): Apple's compiler, decoders and Audio Units change with it,
// and with them the last bits, so an optimised build's are kept for each macOS they
// changed on, "<name>-mac-release-26…" beside "<name>-mac-release…" (macOS 15's).
inline kf::String namedForMacOS (const kf::String& kept, int major)
{
    const kf::String marker ("-mac-release");
    const int at = kept.lastIndexOf (marker);
    if (at < 0 || major <= 0) return kept;
    return kept.substring (0, at + marker.length()) + "-" + kf::String (major) + kept.substring (at + marker.length());
}
// The Mac's own kept name as an optimised build's: a macOS may change what was the same in both.
inline kf::String asOptimised (const kf::String& kept)
{
    const kf::String mac ("-mac");
    const int at = kept.lastIndexOf (mac);
    if (at < 0 || kept.contains ("-release") || kept.contains ("-debug")) return kept;
    return kept.substring (0, at + mac.length()) + "-release" + kept.substring (at + mac.length());
}
inline int macOSMajor()
{
   #if KF_MAC
    char text[32] {};
    size_t size = sizeof (text) - 1;
    if (sysctlbyname ("kern.osproductversion", text, &size, nullptr, 0) == 0) return std::atoi (text);
   #endif
    return 0;
}
inline kf::File file (const kf::String& name)
{
    const auto f = fileOfTheBuild (name);
    if (recording()) return f;
    static const int major = macOSMajor();
   #ifdef NDEBUG
    const auto own = f.getSiblingFile (namedForMacOS (asOptimised (f.getFileName()), major));
   #else
    const auto own = f.getSiblingFile (namedForMacOS (f.getFileName(), major));
   #endif
    return own.existsAsFile() ? own : f;
}

// This run's own answers, as they'd be kept, into the folder KALIBRE_WRITE_ANSWERS names,
// under the names the tests ask for; and beside them the sound itself behind every
// fingerprint, one after another (raw.bin, and raw.txt saying what each is), so that two
// macOS's answers can be taken from each other (tools/mac_answers.py; 0226).
inline const char* answersFolder()
{
    const char* f = std::getenv ("KALIBRE_WRITE_ANSWERS");
    return f != nullptr && *f != 0 ? f : nullptr;
}
inline void writeAnswers (const kf::String& name, const std::string& lines)
{
    if (answersFolder() == nullptr) return;
    const auto to = kf::File (kf::String (answersFolder())).getChildFile (name);
    CHECK (to.getParentDirectory().createDirectory());
    CHECK (to.replaceWithText (kf::String (lines), false, false, nullptr));
}
// Whose the next sounds are (a file's name, a case's number): one macOS may refuse a file
// another opens, and the rest must still be set beside their own.
inline std::string& rawLabel() { static std::string l = "-"; return l; }
// `kind`: "floats", or "bytes" (a file written). `channels` one after another.
inline void writeRaw (const char* kind, const void* data, size_t bytes, int channels = 1)
{
    if (answersFolder() == nullptr) return;
    static std::FILE* raw = std::fopen ((std::string (answersFolder()) + "/raw.bin").c_str(), "wb");
    static std::FILE* index = std::fopen ((std::string (answersFolder()) + "/raw.txt").c_str(), "wb");
    CHECK (raw != nullptr && index != nullptr);
    if (raw == nullptr || index == nullptr) return;
    CHECK (std::fwrite (data, 1, bytes, raw) == bytes);
    std::fprintf (index, "%s\t%zu\t%d\t%s\n", kind, bytes, channels, rawLabel().c_str());
    std::fflush (raw);
    std::fflush (index);
}

// A file JUCE made (a render): copied in when recording.
inline void keepFile (const kf::String& name, const kf::File& made)
{
    if (! recording()) return;
    file (name).getParentDirectory().createDirectory();
    CHECK (made.copyFileTo (file (name)));
    std::printf ("  recorded %s\n", file (name).getFullPathName().toRawUTF8());
}

// Words JUCE gave (a log): written when recording; otherwise checked against what's kept.
inline void keepText (const kf::String& name, const kf::String& juceSaid)
{
    if (recording())
    {
        file (name).getParentDirectory().createDirectory();
        CHECK (file (name).replaceWithText (juceSaid, false, false, nullptr));   // its own line ends
        std::printf ("  recorded %s\n", file (name).getFullPathName().toRawUTF8());
        return;
    }
    if (! file (name).existsAsFile()) return;
   #if KF_MAC
    CHECK (file (name).loadFileAsString() == juceSaid);
   #else
    // Recorded on the Mac. JUCE on Windows and Linux answers a few things its own way (on
    // Windows its characters are unsigned: docs/framework/xml-json.md); Kalibre answers as
    // the Mac's JUCE on every system, so here a difference is said, not failed.
    if (file (name).loadFileAsString() != juceSaid)
        std::printf ("  JUCE on this system differs from the Mac's answers kept in %s (Kalibre's are checked against the Mac's)\n", name.toRawUTF8());
   #endif
}
// What was kept, once JUCE's graph is gone: it must be there (recorded before it went).
inline kf::String kept (const kf::String& name)
{
    CHECK (file (name).existsAsFile());
    return file (name).loadFileAsString();
}

// Answers too many to keep whole (thousands of cases made by chance, piece 8): each
// case's answers as one line, kept as a fingerprint of it (FNV-1a, 64 bits, in hex).
inline std::string fingerprint (const std::string& line)
{
    std::uint64_t h = 14695981039346656037ull;
    for (unsigned char ch : line) { h ^= ch; h *= 1099511628211ull; }
    static const char* digits = "0123456789abcdef";
    std::string out (16, '0');
    for (int i = 15; i >= 0; --i) { out[(size_t) i] = digits[h & 15]; h >>= 4; }
    return out;
}
// The same fingerprint built a piece at a time, for what's too big to gather into one
// string first (every sample a reader read): fingerprint (a + b) is add (a), add (b).
struct Fingerprinter
{
    std::uint64_t h = 14695981039346656037ull;
    void add (const void* data, size_t n)
    {
        for (size_t i = 0; i < n; ++i) { h ^= static_cast<const unsigned char*> (data)[i]; h *= 1099511628211ull; }
    }
    void add (const std::string& s) { add (s.data(), s.size()); }
    std::string hex() const
    {
        static const char* digits = "0123456789abcdef";
        std::string out (16, '0');
        auto v = h;
        for (int i = 15; i >= 0; --i) { out[(size_t) i] = digits[v & 15]; v >>= 4; }
        return out;
    }
};

inline kf::String fingerprints (const std::vector<std::string>& lines)
{
    std::string s;
    for (auto& l : lines) s += fingerprint (l) + "\n";
    return kf::String (s);
}

// JUCE's answers, a line a case: recorded as fingerprints, or checked against the kept ones
// (keepText's way) while JUCE is there to ask.
inline void keepLines (const kf::String& name, const std::vector<std::string>& juceSaid)
{
    keepText (name, fingerprints (juceSaid));
}

// A short log kept whole, a line each (the words themselves: a difference shows).
inline kf::String joined (const std::vector<std::string>& lines)
{
    std::string s;
    for (auto& l : lines) s += l + "\n";
    return kf::String (s);
}

// How many of Kalibre's lines differ from JUCE's kept whole, each shown.
inline int differingWords (const kf::String& name, const std::vector<std::string>& ours)
{
    auto kept = kf::fromLines (references::kept (name));
    if (! kept.empty() && kept.back().isEmpty()) kept.pop_back();
    int apart = 0;
    for (size_t i = 0; i < std::max (ours.size(), kept.size()); ++i)
    {
        const auto a = i < kept.size() ? kept[i].toStdString() : std::string ("(none)");
        const auto b = i < ours.size() ? ours[i] : std::string ("(none)");
        if (a != b) { ++apart; std::printf ("    %zu: JUCE \"%s\", Kalibre's \"%s\"\n", i, a.c_str(), b.c_str()); }
    }
    return apart;
}

// How many of Kalibre's cases differ from JUCE's kept ones (a case missing counts); the
// first few named by their number.
inline int differingLines (const kf::String& name, const std::vector<std::string>& ours, bool quiet = false)
{
    const auto kept = kf::fromLines (references::kept (name));
    int apart = 0;
    const size_t n = std::max (ours.size(), kept.size() > 0 && kept.back().isEmpty() ? kept.size() - 1 : kept.size());
    for (size_t i = 0; i < n; ++i)
        if (i >= ours.size() || i >= kept.size() || kept[i].toStdString() != fingerprint (ours[i]))
            if (++apart <= 5 && ! quiet)
                std::printf ("  case %d differs from JUCE's: %s\n", (int) i, i < ours.size() ? ours[i].substr (0, 300).c_str() : "(none)");
    return apart;
}

// The numbers of the cases that differ from JUCE's kept ones, up to the shorter's end.
inline std::vector<size_t> casesApart (const kf::String& name, const std::vector<std::string>& ours)
{
    const auto kept = kf::fromLines (references::kept (name));
    std::vector<size_t> apart;
    for (size_t i = 0; i < std::min (ours.size(), kept.size()); ++i)
        if (kept[i].toStdString() != fingerprint (ours[i])) apart.push_back (i);
    return apart;
}

// Answers that rest on the system's own maths library (sines, cosines, roots: each system's
// rounds its last bit its own way) are kept a file per system, "<part>/<name>-mac.txt" and
// the rest. Where this system's isn't recorded yet, Kalibre's are checked against JUCE's live
// answers, as before piece 8. (Windows' and Linux's are to be recorded by a CI run before
// JUCE's fetch goes: 0199 layer 7, piece 9.)
inline const char* systemName()
{
   #if KF_MAC
    return "mac";
   #elif KF_WINDOWS
    return "windows";
   #else
    return "linux";
   #endif
}
inline kf::String perSystem (const kf::String& name) { return name + "-" + systemName() + ".txt"; }

// Answers that rest on the screen's own sharpness (a plug-in's window drawn at two pixels a
// point on a Retina screen, at one on CI's Mac's) kept apart for each: "<name>-2x" where
// the main screen has two pixels a point or more.
inline kf::String onThisScreen (const kf::String& name)
{
    const auto screen = kf::ui::mainScreen();
    return screen.has_value() && screen->scale >= 1.5 ? name + "-2x" : name;
}

// This machine's answers where they differ from every set kept (0201, Build 926: Windows'
// Opus on an Intel processor, where CI's AMD ones gave the kept set), written as the second
// set's file would be into the folder KALIBRE_DIFFERING_ANSWERS names, which CI uploads, so
// a set CI's other machines give can be looked at and kept beside the first.
inline void saveDiffering (const kf::String& keptName, const std::vector<std::string>& ours)
{
    const char* folder = std::getenv ("KALIBRE_DIFFERING_ANSWERS");
    if (folder == nullptr || *folder == 0) return;
    const auto to = kf::File (kf::String (folder)).getChildFile (keptName);
    to.getParentDirectory().createDirectory();
    std::string lines;
    for (auto& line : ours) lines += fingerprint (line) + "\n";
    if (to.replaceWithText (kf::String (lines), false, false, nullptr))
        std::printf ("  this machine's answers saved as %s\n", to.getFullPathName().toRawUTF8());
}

// How many of Kalibre's cases differ from JUCE's for this system: its kept file if there is
// one, else JUCE's live lines (empty once JUCE has gone: then every case counts).
inline int differingOnThisSystem (const kf::String& name, const std::vector<std::string>& ours, const std::vector<std::string>& juceLive)
{
    writeAnswers (perSystem (name), fingerprints (ours).toStdString());
    if (recording() || file (perSystem (name)).existsAsFile())
    {
        // Where CI's machines of one system gave two sets (Linux's Opus: Build 916 got one,
        // 917 the other; Windows' Opus on Intel and AMD, Build 929): the second kept beside
        // as "<name>-<system>-other", either held to.
        const auto other = name + "-" + systemName() + "-other.txt";
        if (! recording() && file (other).existsAsFile() && differingLines (other, ours, true) == 0)
        {
            std::printf ("  the same as JUCE's other kept answers (%s)\n", other.toRawUTF8());
            return 0;
        }
        const int apart = differingLines (perSystem (name), ours);
        if (apart > 0) saveDiffering (other, ours);
        return apart;
    }
    std::printf ("  no answers of JUCE's kept for this system (%s): checked against JUCE's live\n", perSystem (name).toRawUTF8());
    int apart = 0;
    for (size_t i = 0; i < std::max (ours.size(), juceLive.size()); ++i)
        if (i >= ours.size() || i >= juceLive.size() || ours[i] != juceLive[i])
            if (++apart <= 5)
                std::printf ("  case %d differs from JUCE's: %s\n", (int) i, i < ours.size() ? ours[i].substr (0, 300).c_str() : "(none)");
    return apart;
}
inline void keepOnThisSystem (const kf::String& name, const std::vector<std::string>& juceSaid)
{
    if (recording() || file (perSystem (name)).existsAsFile()) keepLines (perSystem (name), juceSaid);
}

// JUCE's answers kept whole, a line each, a file per system (where they rest on the
// system's fonts): recorded or checked as keepText does while JUCE is here; this system's
// kept lines if there are some, else JUCE's live ones (none once JUCE has gone).
inline std::vector<std::string> juceWordsOnThisSystem (const kf::String& name, const std::vector<std::string>& juceLive)
{
    if (! file (perSystem (name)).existsAsFile())
    {
        std::printf ("  no answers of JUCE's kept for this system (%s): JUCE's live ones\n", perSystem (name).toRawUTF8());
        return juceLive;
    }
    std::vector<std::string> lines;
    for (auto& l : kf::fromLines (file (perSystem (name)).loadFileAsString())) lines.push_back (l.toStdString());
    if (! lines.empty() && lines.back().empty()) lines.pop_back();
    return lines;
}

// Numbers that rest on how the program was built are kept whole and compared within a
// tolerance: an optimised build joins a sine and a cosine of one angle into one call
// (Apple's __sincosf_stret), which rounds a last bit its own way, so CI's Release Mac and
// this Mac's Debug build answer a few points of an arc a bit apart, JUCE's and Kalibre's
// alike (Build 908). Words must be the same; numbers, hex or not, within a millionth of
// themselves and a ten-thousandth.
inline bool nearlyTheSame (const std::string& a, const std::string& b)
{
    if (a == b) return true;
    auto words = [] (const std::string& t)
    {
        std::vector<std::string> w;
        std::string cur;
        for (char c : t)
        {
            if (c == ' ' || c == ',' || c == '|' || c == ';') { if (! cur.empty()) w.push_back (cur); cur.clear(); w.push_back (std::string (1, c)); }
            else cur += c;
        }
        if (! cur.empty()) w.push_back (cur);
        return w;
    };
    const auto x = words (a), y = words (b);
    if (x.size() != y.size()) return false;
    for (size_t i = 0; i < x.size(); ++i)
    {
        if (x[i] == y[i]) continue;
        char* endX = nullptr;
        char* endY = nullptr;
        const double u = std::strtod (x[i].c_str(), &endX), v = std::strtod (y[i].c_str(), &endY);
        if (endX == x[i].c_str() || *endX != 0 || endY == y[i].c_str() || *endY != 0) return false;
        if (! (std::abs (u - v) <= 1.0e-4 + 1.0e-6 * std::max (std::abs (u), std::abs (v)))) return false;
    }
    return true;
}

// Kept whole, a file per system, compared as nearlyTheSame: while JUCE is here its live
// lines are recorded, or checked against what was kept (within the same tolerance).
inline void keepNearOnThisSystem (const kf::String& name, const std::vector<std::string>& juceSaid)
{
    const auto f = file (perSystem (name));
    if (recording())
    {
        CHECK (f.getParentDirectory().createDirectory());
        CHECK (f.replaceWithText (joined (juceSaid), false, false, nullptr));
        std::printf ("  recorded %s\n", f.getFullPathName().toRawUTF8());
        return;
    }
    if (! f.existsAsFile()) return;
    auto kept = kf::fromLines (f.loadFileAsString());
    if (! kept.empty() && kept.back().isEmpty()) kept.pop_back();
    int apart = kept.size() == juceSaid.size() ? 0 : 1;
    for (size_t i = 0; i < std::min (kept.size(), juceSaid.size()); ++i)
        if (! nearlyTheSame (kept[i].toStdString(), juceSaid[i]) && ++apart <= 5)
            std::printf ("  JUCE's case %d is not as kept: %s\n", (int) i, juceSaid[i].substr (0, 300).c_str());
    CHECK_EQ (apart, 0);
}

// How many of Kalibre's lines aren't nearlyTheSame as JUCE's: this system's kept ones if
// there are some, else JUCE's live ones (none once JUCE has gone: then every case counts).
inline int differingNearOnThisSystem (const kf::String& name, const std::vector<std::string>& ours, const std::vector<std::string>& juceLive)
{
    const auto f = file (perSystem (name));
    std::vector<std::string> theirs;
    if (f.existsAsFile())
    {
        for (auto& l : kf::fromLines (f.loadFileAsString())) theirs.push_back (l.toStdString());
        if (! theirs.empty() && theirs.back().empty()) theirs.pop_back();
    }
    else
    {
        std::printf ("  no answers of JUCE's kept for this system (%s): checked against JUCE's live\n", perSystem (name).toRawUTF8());
        theirs = juceLive;
    }
    int apart = 0;
    for (size_t i = 0; i < std::max (ours.size(), theirs.size()); ++i)
        if (i >= ours.size() || i >= theirs.size() || ! nearlyTheSame (theirs[i], ours[i]))
            if (++apart <= 5)
                std::printf ("  case %d differs from JUCE's: %s\n", (int) i, i < ours.size() ? ours[i].substr (0, 300).c_str() : "(none)");
    return apart;
}

// Text as characters: a piece that isn't whole UTF-8 written as U+FFFD, a mark for each
// longest broken piece, as JUCE's String writes it. Kalibre's keeps the bytes it was given;
// the test was always of the lists, not of broken bytes (before, Kalibre's answers were
// made JUCE's text before they were compared).
inline std::string asCharacters (const std::string& s)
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

} // namespace kal::testing::references
