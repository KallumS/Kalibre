// kf's byte streams and archives against JUCE's (decision 0199, layer 6, piece 4): memory and
// file streams written and read by chance, number for number and byte for byte; zlib's
// squeezing at every level and format, both ways; zips written from the same entries (the
// same bytes) and read (the same names, sizes, dates and contents); zips of no one's making,
// spoilt or cut short, read the same; and kf::Time made from a date, as JUCE's. In a scratch
// folder only (0191): never the musician's own files.
//
// Since piece 8 of layer 7, one scene asks either side and JUCE's answers are kept
// (Tests/App/References/streams/), a fingerprint a case, as docs/framework/README.md's
// "Proving parity" 6 says. Where JUCE's answer was a start of Kalibre's (a spoilt stream,
// which JUCE may stop reading a piece sooner), JUCE's length and the fingerprint of its
// bytes are kept whole, and Kalibre's first bytes of that length must have it. A zip keeps
// its dates as the computer's own time, so the zips' and the dates' tests run in one time
// zone of their own (London's rules), and their answers are kept a file per system.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Clock.h"
#include "Files.h"
#include "References.h"
#include "Streams.h"
#include "Zip.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_core/juce_core.h>
#endif

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <vector>

#if ! KF_WINDOWS
 #include <sys/time.h>
#endif

namespace
{
namespace refs = kal::testing::references;

int failures = 0;
// What differs in Kalibre's own checks, said, and kept in the scratch folder's "streams
// differ.txt" too.
void same (bool ok, const char* what, const std::string& detail = {})
{
    if (ok) return;
    if (++failures > 25) return;
    const auto line = std::string ("  differs: ") + what + " " + detail.substr (0, 400) + "\n";
    std::printf ("%s", line.c_str());
    const auto log = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("streams differ.txt");
    std::string had;
    log.loadFileAsData (had);
    had += line;
    log.replaceWithData (had.data(), had.size());
}

std::string hex (std::uint64_t v)
{
    char b[24];
    std::snprintf (b, sizeof (b), "%llx", (unsigned long long) v);
    return b;
}
std::string bitsOf (float v) { std::uint32_t b; std::memcpy (&b, &v, 4); return hex (b); }
std::string bitsOf (double v) { std::uint64_t b; std::memcpy (&b, &v, 8); return hex (b); }
// Bytes in a line: their size and fingerprint.
std::string printOf (const std::string& b) { return std::to_string (b.size()) + ":" + refs::fingerprint (b); }

// Each draw a statement of its own: C++ leaves the order of a call's arguments, and of
// + | and the like's two sides, to the compiler, and Windows' and Linux's draw them the other
// way round from the Mac's (Build 908).
std::uint64_t twoDraws (std::mt19937& rng)
{
    const auto high = (std::uint64_t) rng() << 32;
    return high | rng();
}

std::string randomBytes (std::mt19937& rng, size_t n, int kind)
{
    std::string s (n, '\0');
    static const char* const words[] = { "Kalibre ", "track ", "<clip start=\"960\"/>\n", "caf\xc3\xa9 ", "\xf0\x9f\x8e\xb9", "0.5 ", "\r\n" };
    if (kind == 0) for (auto& c : s) c = (char) (rng() & 0xff);                 // noise: doesn't squeeze
    else if (kind == 1) for (auto& c : s) c = (char) ("ab\0\xff"[rng() % 4]);   // few letters
    else
    {
        s.clear();
        while (s.size() < n) s += words[rng() % std::size (words)];             // like a song's XML
        s.resize (n);
    }
    return s;
}

// Text in pieces: plain, accents composed and not, emoji, CJK, a zero, broken bytes.
const char* const pieces[] = { "a", "Z", " ", "Kalibre", "/", "\\", ".", "..", "caf\xc3\xa9", "cafe\xcc\x81", "\xc3\x9f", "\xf0\x9f\x8e\xb9",
                               "\xe4\xb8\xad\xe6\x96\x87", "\xc2\xa0", "Song (2)", "x.wav", "\t", "\n", "\xff", "\xc3", "\xef\xbb" };

constexpr size_t brokenPieces = 3;   // the last three: not UTF-8 on their own

std::string randomText (std::mt19937& rng, int most = 6, bool broken = true)
{
    std::string s;
    const auto count = std::size (pieces) - (broken ? 0 : brokenPieces);
    for (int n = (int) (rng() % (unsigned) (most + 1)); --n >= 0;) s += pieces[rng() % count];
    return s;
}

kf::File scratch (const std::string& name)
{
    auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests").getChildFile (kf::String (name));
    f.deleteRecursively();
    f.createDirectory();
    return f;
}

// One time zone for the tests whose answers rest on the computer's own time (a zip's
// dates): London's rules, summer time and all, whatever this computer's (CI's are UTC).
// Windows' C library reads only "GMT0BST" of it, with its own rule for the summer: its
// answers are its own file.
struct OneZone
{
    std::string before;
    bool had = false;
    OneZone()
    {
        if (const char* z = std::getenv ("TZ")) { before = z; had = true; }
        set ("GMT0BST,M3.5.0/1,M10.5.0");
    }
    ~OneZone()
    {
        if (had) set (before.c_str());
        else
        {
           #if KF_WINDOWS
            _putenv_s ("TZ", "");
            _tzset();
           #else
            unsetenv ("TZ");
            tzset();
           #endif
        }
    }
    static void set (const char* z)
    {
       #if KF_WINDOWS
        _putenv_s ("TZ", z);
        _tzset();
       #else
        setenv ("TZ", z, 1);
        tzset();
       #endif
    }
};

//==============================================================================
// Each side's types and calls, so one scene asks either.
struct Kalibre
{
    static constexpr bool own = true;
    using String = kf::String;
    using File = kf::File;
    using Out = kf::OutputStream;
    using In = kf::InputStream;
    using Block = std::string;
    using MemOut = kf::MemoryOutputStream;
    using MemIn = kf::MemoryInputStream;
    using FileOut = kf::FileOutputStream;
    using FileIn = kf::FileInputStream;
    using Squeezer = kf::GZIPCompressorOutputStream;
    using Zip = kf::ZipFile;
    using Builder = kf::ZipFile::Builder;
    static constexpr const char* name = "kf";
    static String str (const std::string& s) { return kf::String (s); }
    // To a zero, as JUCE's text holds it (a spoilt zip's name can have one: Kalibre's keeps
    // what comes after; the test always compared them as JUCE's text).
    static std::string utf8 (const String& s) { auto t = s.toStdString(); return refs::asCharacters (t.substr (0, t.find ('\0'))); }
    static std::string bytes (const Block& b) { return b; }
    static void append (Block& b, const std::string& s) { b += s; }
    static File file (const kf::File& f) { return f; }
    static void writeText (Out& o, const std::string& t) { o.writeText (kf::String (t)); }
    static std::string readInto (In& in, std::int64_t most)
    {
        std::string out = "x";
        in.readIntoString (out, most);
        return out;
    }
    static std::string load (const File& f) { std::string b; f.loadFileAsData (b); return b; }
    static void save (const File& f, const std::string& b) { f.replaceWithData (b.data(), b.size()); }
    static bool truncated (FileOut& o) { return o.truncate().wasOk(); }
    static std::string asText (MemOut& o, const std::string&) { return utf8 (o.toString()); }
    static std::string asTextAgain (MemOut&, const std::string& b) { return utf8 (kf::textFromBytes (b)); }
    // zlib
    static std::unique_ptr<In> unsqueezer (const std::string& b, int format, std::int64_t size, std::unique_ptr<MemIn>& source)
    {
        source = std::make_unique<MemIn> (b, false);
        return std::make_unique<kf::GZIPDecompressorInputStream> (*source, (kf::GZIPDecompressorInputStream::Format) format, size);
    }
    static std::string compressWhole (const std::string& b, int level) { return kf::zlib::compressData (b.data(), b.size(), level); }
    static std::string unsqueezeAtMost (const std::string& b, int format, std::int64_t most)
    {
        std::string out;
        kf::zlib::decompressData (b.data(), b.size(), out, (kf::GZIPDecompressorInputStream::Format) format, most);
        return out;
    }
    // zips
    static void addEntry (Builder& z, const std::string& b, int level, const std::string& n, std::int64_t ms)
    {
        z.addEntry (b, level, kf::String (n), kf::Time (ms));
    }
    static void addFile (Builder& z, const File& f, int level, const std::string& path) { z.addFile (f, level, kf::String (path)); }
    static bool write (const Builder& z, Out& o, double& progress) { return z.writeToStream (o, &progress); }
    static std::unique_ptr<In> entry (Zip& z, int i) { return z.createStreamForEntry (i); }
    static void setDate (const File& f, std::int64_t ms) { f.setLastModificationTime (ms); }
    static std::int64_t ms (int y, int mo, int d, int h, int mi, int s, int msec, bool local) { return kf::Time (y, mo, d, h, mi, s, msec, local).toMilliseconds(); }
    static std::string upper (const std::string& s) { return kf::String (s).toUpperCase().toStdString(); }
};

#if KALIBRE_TESTS_ASK_JUCE
struct Juce
{
    static constexpr bool own = false;
    using String = juce::String;
    using File = juce::File;
    using Out = juce::OutputStream;
    using In = juce::InputStream;
    using Block = juce::MemoryBlock;
    using MemOut = juce::MemoryOutputStream;
    using MemIn = juce::MemoryInputStream;
    using FileOut = juce::FileOutputStream;
    using FileIn = juce::FileInputStream;
    using Squeezer = juce::GZIPCompressorOutputStream;
    using Zip = juce::ZipFile;
    using Builder = juce::ZipFile::Builder;
    static constexpr const char* name = "juce";
    static String str (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
    static std::string utf8 (const String& s) { return refs::asCharacters (s.toStdString()); }
    static std::string bytes (const Block& b) { return std::string ((const char*) b.getData(), b.getSize()); }
    static void append (Block& b, const std::string& s) { b.append (s.data(), s.size()); }
    static File file (const kf::File& f) { return juce::File (juce::String::fromUTF8 (f.getFullPathName().toRawUTF8())); }
    static void writeText (Out& o, const std::string& t) { o << str (t); }
    static std::string readInto (In& in, std::int64_t most)
    {
        juce::MemoryBlock rest;
        rest.append ("x", 1);
        in.readIntoMemoryBlock (rest, (juce::pointer_sized_int) most);
        return bytes (rest);
    }
    static std::string load (const File& f) { juce::MemoryBlock b; f.loadFileAsData (b); return bytes (b); }
    static void save (const File& f, const std::string& b) { f.replaceWithData (b.data(), b.size()); }
    static bool truncated (FileOut& o) { return o.truncate().wasOk(); }
    static std::string asText (MemOut& o, const std::string&) { return utf8 (o.toString()); }
    static std::string asTextAgain (MemOut& o, const std::string&) { return utf8 (o.toString()); }
    static std::unique_ptr<In> unsqueezer (const std::string& b, int format, std::int64_t size, std::unique_ptr<MemIn>& source)
    {
        source = std::make_unique<MemIn> (b.data(), b.size(), false);
        return std::make_unique<juce::GZIPDecompressorInputStream> (source.get(), false, (juce::GZIPDecompressorInputStream::Format) format, size);
    }
    static std::string compressWhole (const std::string& b, int level)
    {
        juce::MemoryOutputStream whole;
        {
            juce::GZIPCompressorOutputStream z (whole, level);
            z.write (b.data(), b.size());
        }
        return std::string ((const char*) whole.getData(), whole.getDataSize());
    }
    static std::string unsqueezeAtMost (const std::string& b, int format, std::int64_t most)
    {
        juce::MemoryInputStream in (b.data(), b.size(), false);
        juce::GZIPDecompressorInputStream z (&in, false, (juce::GZIPDecompressorInputStream::Format) format);
        juce::MemoryBlock out;
        z.readIntoMemoryBlock (out, (juce::pointer_sized_int) most);
        return bytes (out);
    }
    static void addEntry (Builder& z, const std::string& b, int level, const std::string& n, std::int64_t ms)
    {
        z.addEntry (new juce::MemoryInputStream (b.data(), b.size(), true), level, str (n), juce::Time (ms));
    }
    static void addFile (Builder& z, const File& f, int level, const std::string& path) { z.addFile (f, level, str (path)); }
    static bool write (const Builder& z, Out& o, double& progress) { return z.writeToStream (o, &progress); }
    static std::unique_ptr<In> entry (Zip& z, int i) { return std::unique_ptr<In> (z.createStreamForEntry (i)); }
    static void setDate (const File& f, std::int64_t ms) { f.setLastModificationTime (juce::Time (ms)); }
    static std::int64_t ms (int y, int mo, int d, int h, int mi, int s, int msec, bool local) { return juce::Time (y, mo, d, h, mi, s, msec, local).toMilliseconds(); }
    static std::string upper (const std::string& s) { return str (s).toUpperCase().toStdString(); }
};
#endif

// One write of each kind, the same to either.
template <typename S>
void writeRandom (std::mt19937& rng, typename S::Out& o)
{
    switch (rng() % 14)
    {
        case 0: o.writeByte ((char) rng()); break;
        case 1: o.writeBool (rng() % 2); break;
        case 2: o.writeShort ((short) rng()); break;
        case 3: o.writeInt ((int) rng()); break;
        case 4: o.writeInt64 ((int64_t) twoDraws (rng)); break;
        case 5:
        {
            const float special[] = { 0.0f, -0.0f, 1.5f, INFINITY, -INFINITY, NAN, 1e-40f };
            const float v = rng() % 3 == 0 ? special[rng() % 7] : (float) ((double) (int) rng() / 1000.0);
            o.writeFloat (v);
            break;
        }
        case 6: { uint64_t bits = twoDraws (rng); double v; std::memcpy (&v, &bits, 8); o.writeDouble (v); break; }
        case 7:
        {
            const int sizes[] = { 0, 1, -1, 255, 256, -256, 65535, 1 << 24, INT32_MAX, INT32_MIN + 1, (int) rng() };
            o.writeCompressedInt (sizes[rng() % std::size (sizes)]);
            break;
        }
        case 8: case 9: o.writeString (S::str (randomText (rng, 6, false))); break;
        case 10: S::writeText (o, randomText (rng, 6, false)); break;
        case 11: { const auto n = rng() % 40; const auto b = randomBytes (rng, n, (int) (rng() % 3)); o.write (b.data(), b.size()); break; }
        case 12: o.writeShortBigEndian ((short) rng()); break;
        default: o.writeIntBigEndian ((int) rng()); break;
    }
}

// One read of each kind, its answer and where the stream is after, added to the line.
// (A file isn't put before its start: JUCE's then skips for ever, reading nothing.)
template <typename S>
void readRandom (std::mt19937& rng, typename S::In& in, std::string& line, bool beforeStart = true)
{
    switch (rng() % 14)
    {
        case 0: line += std::to_string ((int) in.readByte()); break;
        case 1: line += in.readBool() ? "t" : "f"; break;
        case 2: line += std::to_string (in.readShort()); break;
        case 3: line += std::to_string (in.readInt()); break;
        case 4: line += std::to_string (in.readInt64()); break;
        case 5: line += bitsOf (in.readFloat()); break;
        case 6: line += bitsOf (in.readDouble()); break;
        case 7: line += std::to_string (in.readCompressedInt()); break;
        case 8: line += "s:" + S::utf8 (in.readString()); break;
        case 9:
        {
            const int n = (int) (rng() % 50);
            std::string b ((size_t) n, '\0');
            const int got = in.read (b.data(), n);
            line += "r" + std::to_string (got) + ":" + b.substr (0, (size_t) std::max (0, got));
            break;
        }
        case 10: { const auto p = (int64_t) (rng() % 300) - (beforeStart ? 20 : 0); line += in.setPosition (p) ? "p" : "P"; break; }
        case 11: { const auto n = (int64_t) (rng() % 30) - 5; in.skipNextBytes (n); line += "k"; break; }
        case 12: line += std::to_string (in.readShortBigEndian()); break;
        default: line += std::to_string (in.readIntBigEndian()); break;
    }
    line += "@" + std::to_string (in.getPosition()) + (in.isExhausted() ? "e" : "") + "~" + std::to_string (in.getNumBytesRemaining()) + " ";
}

// The streams' first test: 2,000 sequences written and read, a line each; then 3,000 texts.
template <typename S>
std::vector<std::string> memoryStreams()
{
    std::vector<std::string> lines;
    std::mt19937 rng (199);
    for (int round = 0; round < 2000; ++round)
    {
        std::string line;
        // Written: into its own, or after what a block already has.
        typename S::Block block;
        const bool appendTo = round % 3 == 0;
        if (appendTo) S::append (block, randomBytes (rng, rng() % 20, 0));
        {
            typename S::MemOut o (block, appendTo);
            for (int n = (int) (rng() % 40); --n >= 0;)
            {
                if (rng() % 12 == 0)
                {
                    const auto p = (int64_t) (rng() % 200) - 10;   // back over what's written, or past its end
                    line += o.setPosition (p) ? "P" : "p";
                }
                else writeRandom<S> (rng, o);
                line += std::to_string (o.getPosition()) + ",";
            }
        }
        const auto written = S::bytes (block);
        line += " written " + printOf (written) + " | ";
        // Read back by chance.
        typename S::MemIn in (block, false);
        for (int n = (int) (rng() % 40); --n >= 0;) readRandom<S> (rng, in, line);
        // The rest, whole: into memory (no more than is left, as JUCE's), and as text.
        const auto most = rng() % 2 ? (int64_t) -1 : (int64_t) (rng() % 30);
        line += " rest " + printOf (S::readInto (in, most));
        in.setPosition (0);
        line += " whole " + S::utf8 (in.readEntireStreamAsString());
        lines.push_back (line);
    }
    // Text from bytes, as JUCE reads a stream's: marks, UTF-16 both ways, broken UTF-8, a zero.
    for (int round = 0; round < 3000; ++round)
    {
        std::string b = randomText (rng, 8);
        const char* marks[] = { "", "", "\xef\xbb\xbf", "\xff\xfe", "\xfe\xff" };
        const std::string mark = marks[rng() % 5];
        b = mark + b + (rng() % 4 == 0 ? std::string ("\0tail", 5) : std::string());
        typename S::Block block;
        typename S::MemOut o (block, false);
        o.write (b.data(), b.size());
        lines.push_back ("text " + S::asText (o, b) + " | " + S::asTextAgain (o, b));
    }
    return lines;
}

// The file streams' test: 300 files written twice and read by chance, a line each; then
// where neither can open.
template <typename S>
std::vector<std::string> fileStreams (const kf::File& dir)
{
    std::vector<std::string> lines;
    std::mt19937 rng (4);
    for (int round = 0; round < 300; ++round)
    {
        std::string line;
        const auto f = S::file (dir.getChildFile (kf::String (std::string (S::name) + " " + std::to_string (round) + ".bin")));
        // Some already there: written on from their end.
        if (round % 2 == 0) S::save (f, randomBytes (rng, rng() % 9000, (int) (rng() % 3)));
        for (int opening = 0; opening < 2; ++opening)
        {
            typename S::FileOut o (f);
            line += std::string (o.openedOk() ? "open" : "shut") + "@" + std::to_string (o.getPosition()) + " ";
            for (int n = (int) (rng() % 30); --n >= 0;)
            {
                const auto r = rng() % 20;
                if (r == 0)
                {
                    const auto p = (int64_t) (rng() % 20000);   // back, or past the end (a gap of zeros)
                    line += o.setPosition (p) ? "P" : "p";
                }
                else if (r == 1) o.flush();
                else if (r == 2) line += S::truncated (o) ? "T" : "t";
                else if (r == 3) { const auto b = randomBytes (rng, rng() % 50000, 0); o.write (b.data(), b.size()); }
                else writeRandom<S> (rng, o);
                line += std::to_string (o.getPosition()) + ",";
            }
        }
        const auto bytes = S::load (f);
        line += " file " + printOf (bytes) + " | ";
        // Read back by chance.
        typename S::FileIn in (f);
        line += std::string (in.openedOk() ? "open " : "shut ") + std::to_string (in.getTotalLength()) + " ";
        for (int n = (int) (rng() % 60); --n >= 0;)
        {
            if (rng() % 10 == 0)
            {
                const auto p = (int64_t) (rng() % (bytes.size() + 50));   // past the end is allowed: reads give nothing
                line += in.setPosition (p) ? "P" : "p";
            }
            else readRandom<S> (rng, in, line, false);
        }
        in.setPosition (0);
        line += " text " + printOf (S::utf8 (in.readEntireStreamAsString()));
        lines.push_back (line);
    }
    // Where neither can: a folder, a file in a folder that isn't there, nothing at all.
    for (auto where : { dir, dir.getChildFile ("not here/file.bin") })
    {
        const auto f = S::file (where);
        typename S::FileOut o (f);
        char c = 0;
        typename S::FileIn in (S::file (where.getChildFile ("none")));
        lines.push_back (std::string ("can't ") + (o.openedOk() ? "open" : "shut") + " " + (in.openedOk() ? "open" : "shut") + " "
                         + std::to_string (in.read (&c, 1)));
        if constexpr (S::own) same (! o.write ("x", 1), "write to what isn't open");
    }
    return lines;
}

// Where JUCE's bytes may be a start of Kalibre's (a spoilt stream, read a piece sooner):
// JUCE's length and fingerprint; Kalibre's first bytes of that length, given JUCE's.
std::string startOf (const std::string& b, const std::string* juceSaid)
{
    if (juceSaid == nullptr) return printOf (b);
    const auto colon = juceSaid->find (':');
    const auto n = (size_t) std::strtoull (juceSaid->c_str(), nullptr, 10);
    if (colon == std::string::npos || n > b.size()) return "shorter than JUCE's: " + printOf (b);
    return printOf (b.substr (0, n));
}
const std::string* at (const std::vector<std::string>* juces, size_t i) { return juces != nullptr && i < juces->size() ? &(*juces)[i] : nullptr; }

struct Answers { std::vector<std::string> lines, starts; };

template <typename S>
Answers squeezing (const std::vector<std::string>* juceStarts)
{
    Answers a;
    std::mt19937 rng (1980);
    for (int round = 0; round < 400; ++round)
    {
        const size_t sizes[] = { 0, 1, 2, 100, 4096, 32768, 32769, 100000, 500000 };
        const auto size = round == 7 ? (size_t) 8 << 20 : sizes[rng() % std::size (sizes)];   // one huge: 8 MB
        auto original = randomBytes (rng, size, (int) (rng() % 3));
        const int level = (int) (rng() % 13) - 2;   // -2 to 10: outside 0 to 9 is zlib's default
        const int windows[] = { 0, kf::GZIPCompressorOutputStream::windowBitsRaw, kf::GZIPCompressorOutputStream::windowBitsGZIP, 9, 12 };
        const int window = windows[rng() % std::size (windows)];
        std::string line = "level " + std::to_string (level) + " window " + std::to_string (window);
        // Written in pieces by chance.
        typename S::Block squeezedBlock;
        {
            typename S::MemOut o (squeezedBlock, false);
            typename S::Squeezer z (o, level, window);
            for (size_t at = 0; at < original.size();)
            {
                const auto n = std::min (original.size() - at, (size_t) (1 + rng() % 70000));
                z.write (original.data() + at, n);
                at += n;
            }
        }
        const auto squeezed = S::bytes (squeezedBlock);
        line += " squeezed " + printOf (squeezed);
        // Written whole, as Kalibre squeezes a Falcon patch.
        if (window == 0) line += " whole " + printOf (S::compressWhole (original, level));
        const auto format = window == kf::GZIPCompressorOutputStream::windowBitsRaw ? 1 : window == kf::GZIPCompressorOutputStream::windowBitsGZIP ? 2 : 0;
        if (window == 9 || window == 12) { a.lines.push_back (line); continue; }   // smaller windows: zlib's own business
        {
            // Unsqueezed, read in pieces by chance.
            std::unique_ptr<typename S::MemIn> source;
            auto z = S::unsqueezer (squeezed, format, (int64_t) original.size(), source);
            std::string got;
            char piece[5000];
            for (;;)
            {
                const int n = z->read (piece, 1 + (int) (rng() % sizeof (piece)));
                if (n <= 0) break;
                got.append (piece, (size_t) n);
            }
            line += std::string (" unsqueezed ") + (got == original ? "same" : printOf (got)) + (z->isExhausted() ? " e" : "") + "@" + std::to_string (z->getPosition());
            if constexpr (S::own)
            {
                auto* k = static_cast<kf::GZIPDecompressorInputStream*> (z.get());
                same (got == original, "kf unsqueezes its own");
                same (k->isExhausted() && k->reachedEnd() && k->getPosition() == (int64_t) original.size(), "kf at the end");
                std::string whole;
                same (kf::zlib::decompressData (squeezed.data(), squeezed.size(), whole, (kf::GZIPDecompressorInputStream::Format) format) && whole == original,
                      "zlib::decompressData");
            }
            // Read back to a place, as JUCE's setPosition does it (from the start again).
            if (original.size() > 10)
            {
                const auto p = (int64_t) (rng() % original.size());
                z->setPosition (p);
                line += " back@" + std::to_string (z->getPosition()) + ":" + std::to_string ((int) z->readByte());
            }
        }
        // As Kalibre reads a Falcon patch: at most so many bytes.
        if (format == 0 && ! original.empty())
        {
            const auto most = (int64_t) (rng() % (original.size() + 10));
            line += " most " + printOf (S::unsqueezeAtMost (squeezed, 0, most));
        }
        // Spoilt: a byte changed, or cut short. Both give the bytes before the fault; JUCE's may
        // stop a piece sooner (it lost the last piece read), never later, never different.
        if (! squeezed.empty())
        {
            auto spoilt = squeezed;
            if (rng() % 2) spoilt[rng() % spoilt.size()] ^= (char) (1 + rng() % 255);
            else spoilt.resize (rng() % spoilt.size());
            a.starts.push_back (startOf (S::unsqueezeAtMost (spoilt, format, -1), at (juceStarts, a.starts.size())));
        }
        a.lines.push_back (line);
    }
    // Not squeezed at all: noise to both.
    for (int round = 0; round < 300; ++round)
    {
        const auto size = rng() % 3000;
        const auto noise = randomBytes (rng, size, (int) (rng() % 3));
        const int format = (int) (rng() % 3);
        a.starts.push_back (startOf (S::unsqueezeAtMost (noise, format, -1), at (juceStarts, a.starts.size())));
    }
    return a;
}

// What a random zip has: names (odd ones too), sizes, levels, dates.
struct Made { std::string name, bytes; int level; int64_t ms; bool file; };

std::vector<Made> randomEntries (std::mt19937& rng, bool withFiles)
{
    std::vector<Made> out;
    const int n = (int) (rng() % 9);
    for (int i = 0; i < n; ++i)
    {
        Made m;
        do
        {
            m.name = randomText (rng, 5, false);
            if (rng() % 2) m.name += "/" + randomText (rng, 3, false);
            m.name += rng() % 2 ? ".kalibre" : ".wav";
        }
        while (m.name.find ('\0') != std::string::npos || m.name.empty());
        if (rng() % 15 == 0) m.name = std::string (300, 'n');
        const size_t sizes[] = { 0, 1, 7, 4095, 4096, 4097, 20000, 70000, 300000 };
        const auto size = sizes[rng() % std::size (sizes)];
        m.bytes = randomBytes (rng, size, (int) (rng() % 3));
        const int levels[] = { 0, 0, 1, 5, 6, 9, 9, -1, 12 };
        m.level = levels[rng() % std::size (levels)];
        // From 1980 to 2107 (a zip's dates), the computer's own time, odd seconds too.
        int when[7];
        const unsigned spans[] = { 127, 12, 28, 24, 60, 60, 1000 };
        for (int k = 0; k < 7; ++k) when[k] = (int) (rng() % spans[k]);
        m.ms = kf::Time (1980 + when[0], when[1], 1 + when[2], when[3], when[4], when[5], when[6]).toMilliseconds();
        m.file = withFiles && rng() % 3 == 0;
        out.push_back (std::move (m));
    }
    return out;
}

// A zip's entries, in one text.
template <typename S>
std::string describe (typename S::Zip& z)
{
    std::string out;
    for (int i = 0; i < z.getNumEntries(); ++i)
    {
        auto* e = z.getEntry (i);
        out += S::utf8 (e->filename) + " " + std::to_string (e->uncompressedSize) + " " + std::to_string (e->fileTime.toMilliseconds())
             + " " + std::to_string (e->externalFileAttributes) + (e->isSymbolicLink ? " link" : "") + ";";
    }
    return out;
}

template <typename S>
std::string contents (typename S::Zip& z, int i)
{
    auto in = S::entry (z, i);
    if (in == nullptr) return "(none)";
    return S::readInto (*in, -1).substr (1);
}

template <typename S>
std::vector<std::string> zipsWritten (const kf::File& top)
{
    std::vector<std::string> lines;
    const auto dir = top.getChildFile (S::name);
    dir.createDirectory();
    std::mt19937 rng (2107);
#if ! KF_WINDOWS
    // A link, kept as a link, as JUCE's Builder keeps one.
    dir.getChildFile ("target.wav").replaceWithText ("sound");
    std::error_code ignored;
    std::filesystem::create_symlink ("target.wav", dir.getChildFile ("link.wav").getFullPathName().toStdString(), ignored);
    // Both of one date, not the moment they were made: the answers are kept.
    dir.getChildFile ("target.wav").setLastModificationTime (1577880000000);   // 1 January 2020, noon
    {
        const struct timeval when[2] = { { 1577880000, 0 }, { 1577880000, 0 } };
        lutimes (dir.getChildFile ("link.wav").getFullPathName().toRawUTF8(), when);
    }
#endif
    for (int round = 0; round < 120; ++round)
    {
        typename S::Builder b;
        auto made = randomEntries (rng, true);
        for (size_t i = 0; i < made.size(); ++i)
        {
            auto& m = made[i];
            if (m.file)
            {
                // A file on the disk, with its own date; sometimes stored under its own name.
                const auto f = dir.getChildFile (kf::String ("file " + std::to_string (round) + "-" + std::to_string (i) + ".bin"));
                f.replaceWithData (m.bytes.data(), m.bytes.size());
                S::setDate (S::file (f), m.ms);
                S::addFile (b, S::file (f), m.level, rng() % 4 == 0 ? std::string() : m.name);
            }
            else S::addEntry (b, m.bytes, m.level, m.name, m.ms);
        }
#if ! KF_WINDOWS
        if (round % 10 == 3) S::addFile (b, S::file (dir.getChildFile ("link.wav")), 9, "Audio/link.wav");
#endif
        // Into memory, the zip starting later in the stream now and then.
        typename S::Block block;
        double progress = 0;
        bool ok = false;
        {
            typename S::MemOut o (block, false);
            if (round % 5 == 0) o.writeInt (12345);
            ok = S::write (b, o, progress);
        }
        // Once the stream has gone: JUCE's keeps room to spare in the block until then.
        lines.push_back (std::string (ok ? "written " : "not written ") + std::to_string (progress) + " " + printOf (S::bytes (block)));
        if (round % 5 == 0) continue;   // not a zip from its start

        // Opened from the disk.
        const auto f = dir.getChildFile ("written.zip");
        f.deleteFile();
        const auto bytes = S::bytes (block);
        f.replaceWithData (bytes.data(), bytes.size());
        typename S::Zip z (S::file (f));
        std::string line = describe<S> (z);
        if constexpr (S::own)
        {
            kf::ZipFile fromMemory (bytes);
            same (describe<S> (fromMemory) == line, "from memory");
            for (int i = 0; i < z.getNumEntries(); ++i) same (contents<S> (fromMemory, i) == contents<S> (z, i), "contents from memory");
        }
        for (int i = 0; i < z.getNumEntries(); ++i)
        {
            const auto c = contents<S> (z, i);
            line += " | " + printOf (c);
            if (i < (int) made.size() && ! made[(size_t) i].file) line += c == made[(size_t) i].bytes ? " as made" : " not as made";
            // By name, and its words.
            const auto name = z.getEntry (i)->filename;
            line += " " + std::to_string (z.getIndexOfFileName (name)) + " " + std::to_string (z.getIndexOfFileName (S::str (S::upper (name.toStdString())), true));
            auto s = S::entry (z, i);
            line += " " + std::to_string (s->getTotalLength()) + " " + printOf (S::utf8 (s->readEntireStreamAsString()));
        }
        line += std::string (" past ") + (S::entry (z, z.getNumEntries()) == nullptr && z.getEntry (-1) == nullptr ? "none" : "some");
        z.sortEntriesByFilename();
        line += " sorted " + describe<S> (z);
        lines.push_back (line);
    }
    // An entry's date, as zip keeps it: to two seconds.
    {
        typename S::Builder b;
        S::addEntry (b, "x", 0, "a", S::ms (2026, 11, 15, 15, 5, 7, 0, true));
        typename S::Block block;
        double progress = 0;
        {
            typename S::MemOut o (block, false);
            S::write (b, o, progress);
        }
        kf::ZipFile z (S::bytes (block));
        if constexpr (S::own) same (z.getNumEntries() == 1 && z.getEntry (0)->fileTime == kf::Time (2026, 11, 15, 15, 5, 6), "a date to two seconds");
        lines.push_back ("date " + std::to_string (z.getNumEntries()) + " " + std::to_string (z.getNumEntries() == 1 ? z.getEntry (0)->fileTime.toMilliseconds() : 0));
    }
    return lines;
}

template <typename S>
Answers zipsSpoilt (const kf::File& top, const std::vector<std::string>* juceStarts)
{
    Answers a;
    const auto dir = top.getChildFile (S::name);
    dir.createDirectory();
    std::mt19937 rng (77);
    for (int round = 0; round < 1500; ++round)
    {
        typename S::Builder b;
        for (auto& m : randomEntries (rng, false)) S::addEntry (b, m.bytes, m.level, m.name, m.ms);
        typename S::Block block;
        double progress = 0;
        {
            typename S::MemOut o (block, false);
            S::write (b, o, progress);
        }
        auto zip = S::bytes (block);
        // Spoilt by chance: a comment after its end, bytes before it, bytes changed, cut
        // short, the directory's start one header late (zips some programs write), or noise.
        switch (rng() % 7)
        {
            case 0: zip += randomBytes (rng, rng() % 3000, 0); break;
            case 1: zip = randomBytes (rng, rng() % 100, 0) + zip; break;
            case 2: for (int n = 1 + (int) (rng() % 4); --n >= 0 && ! zip.empty();) { const auto at = rng() % zip.size(); zip[at] ^= (char) (1 + rng() % 255); } break;
            case 3: zip.resize (zip.empty() ? 0 : rng() % zip.size()); break;
            case 4:
                if (zip.size() >= 22) { auto* p = (unsigned char*) zip.data() + zip.size() - 6; const uint32_t v = (uint32_t) (p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24)) + 4;
                                        p[0] = (unsigned char) v; p[1] = (unsigned char) (v >> 8); p[2] = (unsigned char) (v >> 16); p[3] = (unsigned char) (v >> 24); }
                break;
            case 5: { const auto size = rng() % 2000; zip = randomBytes (rng, size, (int) (rng() % 3)); break; }
            default: break;
        }
        const auto f = dir.getChildFile ("spoilt.zip");
        f.replaceWithData (zip.data(), zip.size());
        typename S::Zip z (S::file (f));
        a.lines.push_back (describe<S> (z));
        for (int i = 0; i < z.getNumEntries(); ++i)
        {
            // Into memory, as Kalibre reads a DAWproject's XML; and into a file, as its audio.
            a.starts.push_back (startOf (contents<S> (z, i), at (juceStarts, a.starts.size())));
            if (round % 5 == 0)
            {
                const auto into = dir.getChildFile ("into.bin");
                into.deleteFile();
                {
                    auto in = S::entry (z, i);
                    typename S::FileOut out (S::file (into));
                    if (in != nullptr) out.writeFromInputStream (*in, -1);
                }
                a.starts.push_back (startOf (S::load (S::file (into)), at (juceStarts, a.starts.size())));
            }
        }
    }
    // One that isn't there.
    typename S::Zip none (S::file (dir.getChildFile ("none.zip")));
    a.lines.push_back ("none " + std::to_string (none.getNumEntries()) + (S::entry (none, 0) == nullptr ? " no entry" : " an entry"));
    return a;
}

template <typename S>
std::vector<std::string> times()
{
    std::vector<std::string> lines;
    std::mt19937 rng (31);
    for (int round = 0; round < 20000; ++round)
    {
        const bool odd = round % 50 == 0;   // out of range: mktime puts it right (JUCE's asserts, then does the same)
        const int year = 1971 + (int) (rng() % 160), month = odd ? (int) (rng() % 30) - 8 : (int) (rng() % 12);
        const int day = odd ? (int) (rng() % 40) : 1 + (int) (rng() % 28), hours = odd ? (int) (rng() % 30) : (int) (rng() % 24);
        const int minutes = (int) (rng() % 60), seconds = (int) (rng() % 60), ms = (int) (rng() % 1000);
        const bool local = rng() % 4 != 0;
        if (local && odd) continue;   // JUCE's asserts on these (its message, 1,000 times); the UTC ones check the sums
        lines.push_back (std::to_string (S::ms (year, month, day, hours, minutes, seconds, ms, local)));
    }
    return lines;
}

int apart (const char* what, int differ, size_t of)
{
    std::printf ("    %s: %d of %d apart from JUCE's\n", what, differ, (int) of);
    return differ;
}

// How many of Kalibre's starts differ from JUCE's (kept whole, a line each), the first shown.
int wordsApart (const std::vector<std::string>& juces, const std::vector<std::string>& ours)
{
    int n = 0;
    for (size_t i = 0; i < std::max (ours.size(), juces.size()); ++i)
        if (i >= ours.size() || i >= juces.size() || ours[i] != juces[i])
            if (++n <= 5)
                std::printf ("    %d: JUCE's %s, Kalibre's %s\n", (int) i, i < juces.size() ? juces[i].c_str() : "(none)", i < ours.size() ? ours[i].c_str() : "(none)");
    return n;
}

std::vector<std::string> keptWords (const kf::String& name)
{
    std::vector<std::string> out;
    for (auto& l : kf::fromLines (refs::kept (name))) out.push_back (l.toStdString());
    if (! out.empty() && out.back().empty()) out.pop_back();
    return out;
}
} // namespace

//==============================================================================
TEST ("stage 6 (0199, layer 6): kf's memory streams write and read numbers, words and bytes as JUCE's, on 2,000 sequences made by chance")
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("streams/memory.txt", memoryStreams<Juce>());
   #endif
    const auto ours = memoryStreams<Kalibre>();
    std::printf ("    2,000 written and read; 3,000 texts\n");
    CHECK_EQ (apart ("cases", refs::differingLines ("streams/memory.txt", ours), ours.size()), 0);
}

TEST ("stage 6 (0199, layer 6): kf's file streams write, carry on from the end, seek, cut short and read files as JUCE's")
{
    failures = 0;
    const auto dir = scratch ("Streams");
    // A file per system: the files' sizes and places rest on each system's own (Build 909).
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = fileStreams<Juce> (dir);
    refs::keepOnThisSystem ("streams/files", juces);
   #endif
    const auto ours = fileStreams<Kalibre> (dir);
    std::printf ("    300 files written twice, read by chance\n");
    dir.deleteRecursively();
    CHECK_EQ (apart ("cases", refs::differingOnThisSystem ("streams/files", ours, juces), ours.size()), 0);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): zlib's squeezing gives JUCE's bytes at every level and in every format, and each unsqueezes the other's: random, empty and huge")
{
    failures = 0;
    // A file per system: zlib writes the system's own number into a gzip header (the Mac's
    // 19, Linux's 3), so JUCE's own bytes differ by system (Build 909).
    std::vector<std::string> juceLines;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        const auto juces = squeezing<Juce> (nullptr);
        juceLines = juces.lines;
        refs::keepOnThisSystem ("streams/zlib", juces.lines);
        refs::keepText ("streams/zlib-starts.txt", refs::joined (juces.starts));
    }
   #endif
    const auto juceStarts = keptWords ("streams/zlib-starts.txt");
    const auto ours = squeezing<Kalibre> (&juceStarts);
    std::printf ("    400 squeezed and unsqueezed, %d spoilt and 300 of noise\n", (int) ours.starts.size() - 300);
    CHECK_EQ (apart ("cases", refs::differingOnThisSystem ("streams/zlib", ours.lines, juceLines), ours.lines.size()), 0);
    CHECK_EQ (apart ("spoilt and noise, JUCE's a start of Kalibre's", wordsApart (juceStarts, ours.starts), ours.starts.size()), 0);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): a zip Kalibre writes is JUCE's to the byte, and each opens the other's: the same entries, contents, dates and odd names")
{
    failures = 0;
    const OneZone zone;
    const auto dir = scratch ("Zips");
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = zipsWritten<Juce> (dir);
    refs::keepOnThisSystem ("streams/zips", juces);
   #endif
    const auto ours = zipsWritten<Kalibre> (dir);
    std::printf ("    120 zips written and read\n");
    dir.deleteRecursively();
    CHECK_EQ (apart ("cases", refs::differingOnThisSystem ("streams/zips", ours, juces), ours.size()), 0);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): zips of no one's making, spoilt and cut short, are read as JUCE reads them")
{
    failures = 0;
    const OneZone zone;
    const auto dir = scratch ("Spoilt zips");
    std::vector<std::string> juces, juceStarts;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        auto j = zipsSpoilt<Juce> (dir, nullptr);
        juces = j.lines;
        refs::keepOnThisSystem ("streams/spoilt-zips", juces);
        juceStarts = refs::juceWordsOnThisSystem ("streams/spoilt-zips-starts", j.starts);
    }
   #else
    juceStarts = refs::juceWordsOnThisSystem ("streams/spoilt-zips-starts", {});
   #endif
    const auto ours = zipsSpoilt<Kalibre> (dir, &juceStarts);
    std::printf ("    1,500 spoilt zips, %d of their entries read\n", (int) ours.starts.size());
    dir.deleteRecursively();
    CHECK_EQ (apart ("zips", refs::differingOnThisSystem ("streams/spoilt-zips", ours.lines, juces), ours.lines.size()), 0);
    CHECK_EQ (apart ("entries, JUCE's a start of Kalibre's", wordsApart (juceStarts, ours.starts), ours.starts.size()), 0);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): kf::Time made from a date and time is JUCE's, on 20,000 made by chance (days and hours out of range put right)")
{
    const OneZone zone;
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    juces = times<Juce>();
    refs::keepOnThisSystem ("streams/times", juces);
   #endif
    const auto ours = times<Kalibre>();
    CHECK_EQ (apart ("dates", refs::differingOnThisSystem ("streams/times", ours, juces), ours.size()), 0);
}
