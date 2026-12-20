// Answers kept as a test asks them (0199 layer 7, piece 8, step d): see Answers below.
#pragma once

#include "References.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#if KALIBRE_TESTS_ASK_JUCE
 #define JUCES(...) __VA_ARGS__
#else
 #define JUCES(...)
#endif

namespace kal::testing::references
{
// On the Mac, JUCE's sums and Kalibre's are the same to the last bit.
constexpr bool exact =
   #if KF_MAC
    true;
   #else
    false;
   #endif

inline std::string text (const kf::String& s) { return s.toStdString(); }
inline std::string number (double v) { char b[40]; std::snprintf (b, sizeof b, "%.9g", v); return b; }

// How far apart two runs of numbers are: the worst difference, and the loudest.
struct Apart
{
    double worst = 0, loudest = 0;
    size_t sizeA = 0, sizeB = 0;
    void add (double a, double b) { worst = std::max (worst, std::abs (a - b)); loudest = std::max ({ loudest, std::abs (a), std::abs (b) }); }
    template <typename A, typename B> void all (const A& a, const B& b)
    {
        sizeA += a.size(); sizeB += b.size();
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) add ((double) a[i], (double) b[i]);
    }
    // The same on the Mac; elsewhere within this part of the loudest.
    bool same (double part = 1.0e-3) const { return sizeA == sizeB && (exact ? worst == 0 : worst <= part * std::max (loudest, 1.0e-9)); }
};

// A run of numbers as kept: how many, the loudest, their root mean square, and
// sixteen of them evenly spread (the whole run's fingerprint kept apart).
struct Summary
{
    size_t n = 0;
    double loudest = 0, rms = 0;
    std::vector<double> points;

    template <typename A> static Summary of (const A& a)
    {
        Summary s;
        s.n = a.size();
        double sum = 0;
        for (size_t i = 0; i < a.size(); ++i) { s.loudest = std::max (s.loudest, std::abs ((double) a[i])); sum += (double) a[i] * (double) a[i]; }
        s.rms = a.empty() ? 0.0 : std::sqrt (sum / (double) a.size());
        const size_t k = std::min<size_t> (16, a.size());
        for (size_t i = 0; i < k; ++i) s.points.push_back ((double) a[k > 1 ? i * (a.size() - 1) / (k - 1) : 0]);
        return s;
    }
    std::string line() const
    {
        std::string l = "~ " + std::to_string (n) + " " + number (loudest) + " " + number (rms);
        for (auto p : points) l += " " + number (p);
        return l;
    }
    static bool read (const std::string& l, Summary& s)
    {
        if (l.rfind ("~ ", 0) != 0) return false;
        std::vector<double> v;
        const char* at = l.c_str() + 2;
        char* end = nullptr;
        for (double d = std::strtod (at, &end); end != at; d = std::strtod (at, &end)) { v.push_back (d); at = end; }
        if (v.size() < 3) return false;
        s.n = (size_t) v[0];
        s.loudest = v[1];
        s.rms = v[2];
        s.points.assign (v.begin() + 3, v.end());
        return true;
    }
    // Within `within` of each other, number for number.
    bool near (const Summary& o, double within) const
    {
        if (n != o.n || points.size() != o.points.size()) return false;
        if (std::abs (loudest - o.loudest) > within || std::abs (rms - o.rms) > within) return false;
        for (size_t i = 0; i < points.size(); ++i) if (std::abs (points[i] - o.points[i]) > within) return false;
        return true;
    }
};

inline std::string fingerprintOf (const void* data, size_t bytes)
{
    Fingerprinter f;
    f.add (data, bytes);
    return f.hex();
}
template <typename A> std::string fingerprintOfNumbers (const A& a)
{
    Fingerprinter f;
    for (size_t i = 0; i < a.size(); ++i) { const float v = (float) a[i]; f.add (&v, sizeof v); }
    return f.hex();
}

// JUCE's answers, as one test asks them: a line each, kept a file per system
// ("<name>-mac.txt" and the rest), and every run of numbers to the last bit, as
// fingerprints, a file for each kind of build ("<name>-mac-debug-exact.txt", "-release-"):
// an optimised build rounds a sine's last bit its own way (Build 908), JUCE's and
// Kalibre's alike; compared on the Mac, and everywhere for what's the same everywhere.
// While JUCE is here each answer is compared live too, and JUCE's are recorded
// (KALIBRE_RECORD_REFERENCES=1) or checked as kept. Written for Instant Virtual
// Instrument's tests, held to its JUCE-made original (0199 layer 7, piece 8, step d).
//
// The test's code runs as before, Kalibre's side and JUCE's side by side; JUCE's side is
// left out of the build once JUCE has gone (JUCES (...) holds what's JUCE's):
//     k.same (ours.size() JUCES(, theirs.size()));
class Answers
{
public:
    Answers (const kf::String& fileName, const char* whoseWord = "JUCE's") : name (fileName), whose (whoseWord)
    {
        if (! recording())
        {
            kept = linesOf (perSystem (name));
            keptExact = linesOf (exactName());
        }
        if (! recording() && kept.empty())
            std::printf ("  no answers of %s kept for this system (%s)%s\n", whose, perSystem (name).toRawUTF8(),
                         KALIBRE_TESTS_ASK_JUCE ? ": checked against live ones" : "");
       #if ! KALIBRE_TESTS_ASK_JUCE
        CHECK (! recording());   // answers are recorded only while JUCE is here
        CHECK (! kept.empty());
       #endif
    }
    Answers (const Answers&) = delete;

    // Words and whole numbers: the same.
    void same (const std::string& ours JUCES(, const std::string& theirs))
    {
        const auto at = entries.size();
        entries.push_back ({ false, {}, 0.0, keptForm (ours), {}, {} });
       #if KALIBRE_TESTS_ASK_JUCE
        CHECK_EQ (ours, theirs);
        if (ours != theirs && ++liveApart <= 8) std::printf ("    answer %d: Kalibre's %s, %s %s\n", (int) at, ours.substr (0, 200).c_str(), whose, theirs.substr (0, 200).c_str());
        said.push_back (keptForm (theirs));
       #endif
        (void) at;
    }
    // The same, where JUCE gives one (its answer empty: nothing to compare).
    void sameWhereTheirsIsGiven (const std::string& ours JUCES(, const std::string& theirs))
    {
        entries.push_back ({ false, {}, 0.0, keptForm (ours), {}, {}, {}, true });
       #if KALIBRE_TESTS_ASK_JUCE
        if (! theirs.empty()) CHECK_EQ (ours, theirs);
        said.push_back (keptForm (theirs));
       #endif
    }
    void same (bool ours JUCES(, bool theirs)) { same (std::string (ours ? "yes" : "no") JUCES(, std::string (theirs ? "yes" : "no"))); }
    void same (int ours JUCES(, int theirs)) { same (std::to_string (ours) JUCES(, std::to_string (theirs))); }
    void same (float ours JUCES(, float theirs)) { same (number (ours) JUCES(, number (theirs))); }
    void same (const char* ours JUCES(, const char* theirs)) { same (std::string (ours) JUCES(, std::string (theirs))); }

    // A run of numbers (sound, an analysis): on the Mac the same to the last bit, elsewhere
    // within `part` of the loudest of its kind (every run of that kind in the test).
    template <typename A JUCES(, typename B)>
    void numbers (const std::string& kind, const A& ours JUCES(, const B& theirs), double part)
    {
        entries.push_back ({ true, kind, part, {}, Summary::of (ours), fingerprintOfNumbers (ours) });
        exactOf.push_back (entries.size() - 1);
       #if KALIBRE_TESTS_ASK_JUCE
        auto& d = live[kind];
        d.part = part;
        d.apart.all (theirs, ours);
        said.push_back (Summary::of (theirs).line());
        saidExact.push_back (fingerprintOfNumbers (theirs));
       #endif
    }
    // Bytes the same on the Mac (a file written), their size everywhere.
    void bytes (const std::string& ours JUCES(, const std::string& theirs))
    {
        same (std::to_string (ours.size()) JUCES(, std::to_string (theirs.size())));
        entries.back().exactBytes = fingerprintOf (ours.data(), ours.size());
        exactOf.push_back (entries.size() - 1);
       #if KALIBRE_TESTS_ASK_JUCE
        if (exact) CHECK (ours == theirs);
        saidExact.push_back (fingerprintOf (theirs.data(), theirs.size()));
       #endif
    }

    ~Answers()
    {
       #if KALIBRE_TESTS_ASK_JUCE
        for (auto& [kind, d] : live)
        {
            if (! d.apart.same (d.part)) std::printf ("    %s: %.9g apart, the loudest %.9g\n", kind.c_str(), d.apart.worst, d.apart.loudest);
            CHECK (d.apart.same (d.part));
        }
        if (recording())
        {
            write (perSystem (name), said);
            if (! saidExact.empty()) write (exactName(), saidExact);
            return;
        }
        // JUCE still answers as kept (its numbers within their tolerance: kept by another
        // kind of build, they may round a last bit apart).
        if (! kept.empty()) CHECK_EQ (apartFromKept (said, true), 0);
        if (! keptExact.empty()) CHECK ((keptExact == saidExact));
       #endif
        if (kept.empty()) return;
        if (keptExact.empty() && ! exactOf.empty() && exact)
            std::printf ("  %s numbers not kept to the bit for this kind of build (%s): held close\n", whose, exactName().toRawUTF8());
        std::vector<std::string> ours;
        for (auto& e : entries) ours.push_back (e.isNumbers ? e.summary.line() : e.words);
        CHECK_EQ (apartFromKept (ours, false), 0);
        if (! keptExact.empty())
        {
            int apart = keptExact.size() == exactOf.size() ? 0 : 1;
            for (size_t i = 0; i < std::min (keptExact.size(), exactOf.size()); ++i)
            {
                const auto& e = entries[exactOf[i]];
                if (! (exact || (e.isNumbers && e.part == 0.0))) continue;   // off the Mac only what's the same everywhere
                const auto& mine = e.isNumbers ? e.fingerprint : e.exactBytes;
                if (mine != keptExact[i] && ++apart <= 5) std::printf ("    answer %d not %s to the bit (%s)\n", (int) exactOf[i], whose, e.kind.c_str());
            }
            CHECK_EQ (apart, 0);
        }
    }

private:
    struct Entry
    {
        bool isNumbers;
        std::string kind;
        double part;
        std::string words;
        Summary summary;
        std::string fingerprint, exactBytes;
        bool anyWhereNone = false;   // JUCE's empty: anything goes
    };
    struct Live { Apart apart; double part = 0; };

    kf::String name;
    const char* whose;
    std::vector<std::string> kept, keptExact, said, saidExact;
    std::vector<Entry> entries;
    std::vector<size_t> exactOf;   // the entries kept to the bit, in order
    std::map<std::string, Live> live;
    int liveApart = 0;

    kf::String exactName() const
    {
       #ifdef NDEBUG
        return name + "-" + systemName() + "-release-exact.txt";
       #else
        return name + "-" + systemName() + "-debug-exact.txt";
       #endif
    }
    static std::vector<std::string> linesOf (const kf::String& file)
    {
        std::vector<std::string> lines;
        const auto f = references::file (file);
        if (! f.existsAsFile()) return lines;
        for (auto& l : kf::fromLines (f.loadFileAsString())) lines.push_back (l.toStdString());
        if (! lines.empty() && lines.back().empty()) lines.pop_back();
        return lines;
    }
    static void write (const kf::String& file, const std::vector<std::string>& lines)
    {
        const auto f = references::file (file);
        CHECK (f.getParentDirectory().createDirectory());
        CHECK (f.replaceWithText (joined (lines), false, false, nullptr));
        std::printf ("  recorded %s\n", f.getFullPathName().toRawUTF8());
    }
    // Long answers (saved settings) and any with a line end kept as their fingerprint.
    static std::string keptForm (const std::string& s)
    {
        if (s.size() <= 160 && s.find ('\n') == std::string::npos && s.find ('\r') == std::string::npos && s.rfind ("~ ", 0) != 0 && s.rfind ("#", 0) != 0) return s;
        return "#" + fingerprint (s);
    }
    // How many lines differ from the kept ones: words exactly, runs of numbers within their
    // part of the loudest kept of their kind (JUCE's own: `theirs` when checking it).
    int apartFromKept (const std::vector<std::string>& lines, bool theirs) const
    {
        std::map<std::string, double> loudest;
        for (size_t i = 0; i < std::min (kept.size(), entries.size()); ++i)
            if (Summary s; entries[i].isNumbers && Summary::read (kept[i], s))
                loudest[entries[i].kind] = std::max (loudest[entries[i].kind], s.loudest);
        int apart = kept.size() == lines.size() ? 0 : 1;
        if (apart != 0) std::printf ("    %d answers kept, %d given\n", (int) kept.size(), (int) lines.size());
        for (size_t i = 0; i < std::min (kept.size(), lines.size()); ++i)
        {
            bool ok = kept[i] == lines[i] || (i < entries.size() && entries[i].anyWhereNone && kept[i].empty());
            if (! ok && i < entries.size() && entries[i].isNumbers)
            {
                Summary k, l;
                // within the part off the Mac; on the Mac a last bit's rounding (another kind of build)
                const double part = exact ? std::max (entries[i].part * 1.0e-3, 1.0e-6) : std::max (entries[i].part, 1.0e-6);
                ok = Summary::read (kept[i], k) && Summary::read (lines[i], l) && k.near (l, part * std::max (loudest[entries[i].kind], 1.0e-9));
            }
            if (! ok && ++apart <= 8)
                std::printf ("    answer %d: %s %s, %s kept %s\n", (int) i, theirs ? "live" : "Kalibre's", 
                             lines[i].substr (0, 200).c_str(), whose, kept[i].substr (0, 200).c_str());
        }
        return apart;
    }
};
} // namespace kal::testing::references
