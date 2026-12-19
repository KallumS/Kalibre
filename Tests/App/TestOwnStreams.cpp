// kf's byte streams and archives against JUCE's (decision 0199, layer 6, piece 4): memory and
// file streams written and read by chance, number for number and byte for byte; zlib's
// squeezing at every level and format, both ways; zips written by both from the same entries
// (the same bytes), each read by the other (the same names, sizes, dates and contents), and
// zips of no one's making, spoilt or cut short, read the same; and kf::Time made from a date,
// as JUCE's. In a scratch folder only (0191): never the musician's own files.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Clock.h"
#include "Streams.h"
#include "Zip.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstring>
#include <random>

namespace
{
int failures = 0;
// What differs, said, and kept in the scratch folder's "streams differ.txt" too.
void same (bool ok, const char* what, const std::string& detail = {})
{
    if (ok) return;
    if (++failures > 25) return;
    const auto line = std::string ("  differs: ") + what + " " + detail.substr (0, 400) + "\n";
    std::printf ("%s", line.c_str());
    juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("streams differ.txt")
        .appendText (juce::String::fromUTF8 (line.data(), (int) line.size()), false, false, "\n");
}

std::string bytesOf (const juce::MemoryBlock& m) { return std::string ((const char*) m.getData(), m.getSize()); }
std::string bytesOf (const juce::MemoryOutputStream& m) { return std::string ((const char*) m.getData(), m.getDataSize()); }
// As JUCE's streams make text from bytes (no assertion for broken ones).
juce::String asJuce (const kf::String& s) { const char* p = s.toRawUTF8(); return juce::String (juce::CharPointer_UTF8 (p), juce::CharPointer_UTF8 (p + s.getNumBytesAsUTF8())); }
kf::File asKf (const juce::File& f) { return kf::File (f.getFullPathName().toStdString()); }

// Where the two first differ, for the message.
std::string whereDiffer (const std::string& a, const std::string& b)
{
    size_t i = 0;
    while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
    return "(sizes " + std::to_string (a.size()) + " and " + std::to_string (b.size()) + ", first differ at " + std::to_string (i) + ")";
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

juce::File scratch (const char* name)
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("KalibreTests").getChildFile (name);
    f.deleteRecursively();
    f.createDirectory();
    return f;
}

bool sameNumber (double a, double b) { return std::memcmp (&a, &b, sizeof (a)) == 0; }
bool sameNumber (float a, float b) { return std::memcmp (&a, &b, sizeof (a)) == 0; }

// One write of each kind, the same to both.
void writeRandom (std::mt19937& rng, juce::OutputStream& j, kf::OutputStream& k)
{
    switch (rng() % 14)
    {
        case 0: { const auto v = (char) rng(); j.writeByte (v); k.writeByte (v); break; }
        case 1: { const bool v = rng() % 2; j.writeBool (v); k.writeBool (v); break; }
        case 2: { const auto v = (short) rng(); j.writeShort (v); k.writeShort (v); break; }
        case 3: { const auto v = (int) rng(); j.writeInt (v); k.writeInt (v); break; }
        case 4: { const auto v = (int64_t) (((uint64_t) rng() << 32) | rng()); j.writeInt64 (v); k.writeInt64 (v); break; }
        case 5:
        {
            const float special[] = { 0.0f, -0.0f, 1.5f, INFINITY, -INFINITY, NAN, 1e-40f };
            const float v = rng() % 3 == 0 ? special[rng() % 7] : (float) ((double) (int) rng() / 1000.0);
            j.writeFloat (v); k.writeFloat (v); break;
        }
        case 6: { uint64_t bits = ((uint64_t) rng() << 32) | rng(); double v; std::memcpy (&v, &bits, 8); j.writeDouble (v); k.writeDouble (v); break; }
        case 7:
        {
            const int sizes[] = { 0, 1, -1, 255, 256, -256, 65535, 1 << 24, INT32_MAX, INT32_MIN + 1, (int) rng() };
            const int v = sizes[rng() % std::size (sizes)];
            j.writeCompressedInt (v); k.writeCompressedInt (v); break;
        }
        case 8: case 9: { const auto t = randomText (rng, 6, false); j.writeString (juce::String::fromUTF8 (t.data(), (int) t.size())); k.writeString (kf::String (t)); break; }
        case 10: { const auto t = randomText (rng, 6, false); j << juce::String::fromUTF8 (t.data(), (int) t.size()); k.writeText (kf::String (t)); break; }
        case 11: { const auto b = randomBytes (rng, rng() % 40, (int) (rng() % 3)); j.write (b.data(), b.size()); k.write (b.data(), b.size()); break; }
        case 12: { const auto v = (short) rng(); j.writeShortBigEndian (v); k.writeShortBigEndian (v); break; }
        default: { const auto v = (int) rng(); j.writeIntBigEndian (v); k.writeIntBigEndian (v); break; }
    }
}

// One read of each kind from both, the same answer.
// (A file isn't put before its start: JUCE's then skips for ever, reading nothing.)
void readRandom (std::mt19937& rng, juce::InputStream& j, kf::InputStream& k, bool beforeStart = true)
{
    switch (rng() % 14)
    {
        case 0: same (j.readByte() == k.readByte(), "readByte"); break;
        case 1: same (j.readBool() == k.readBool(), "readBool"); break;
        case 2: same (j.readShort() == k.readShort(), "readShort"); break;
        case 3: same (j.readInt() == k.readInt(), "readInt"); break;
        case 4: same (j.readInt64() == k.readInt64(), "readInt64"); break;
        case 5: same (sameNumber (j.readFloat(), k.readFloat()), "readFloat"); break;
        case 6: same (sameNumber (j.readDouble(), k.readDouble()), "readDouble"); break;
        case 7: same (j.readCompressedInt() == k.readCompressedInt(), "readCompressedInt"); break;
        case 8: { const auto a = j.readString(), b = asJuce (k.readString()); same (a == b, "readString", a.toStdString() + " | " + b.toStdString()); break; }
        case 9:
        {
            const int n = (int) (rng() % 50);
            std::string a ((size_t) n, '\0'), b ((size_t) n, '\0');
            const int ra = j.read (a.data(), n), rb = k.read (b.data(), n);
            same (ra == rb && a.substr (0, (size_t) std::max (0, ra)) == b.substr (0, (size_t) std::max (0, rb)), "read");
            break;
        }
        case 10: { const auto p = (int64_t) (rng() % 300) - (beforeStart ? 20 : 0); same (j.setPosition (p) == k.setPosition (p), "setPosition"); break; }
        case 11: { const auto n = (int64_t) (rng() % 30) - 5; j.skipNextBytes (n); k.skipNextBytes (n); break; }
        case 12: same (j.readShortBigEndian() == k.readShortBigEndian(), "readShortBigEndian"); break;
        default: same (j.readIntBigEndian() == k.readIntBigEndian(), "readIntBigEndian"); break;
    }
    same (j.getPosition() == k.getPosition(), "position");
    same (j.isExhausted() == k.isExhausted(), "isExhausted");
    same (j.getNumBytesRemaining() == k.getNumBytesRemaining(), "getNumBytesRemaining");
}

// A zip's entries as JUCE reads them, and as kf reads them, in one text each.
std::string describe (juce::ZipFile& z)
{
    std::string out;
    for (int i = 0; i < z.getNumEntries(); ++i)
    {
        auto* e = z.getEntry (i);
        out += e->filename.toStdString() + " " + std::to_string (e->uncompressedSize) + " " + std::to_string (e->fileTime.toMilliseconds())
             + " " + std::to_string (e->externalFileAttributes) + (e->isSymbolicLink ? " link" : "") + "\n";
    }
    return out;
}

std::string describe (kf::ZipFile& z)
{
    std::string out;
    for (int i = 0; i < z.getNumEntries(); ++i)
    {
        auto* e = z.getEntry (i);
        out += asJuce (e->filename).toStdString() + " " + std::to_string (e->uncompressedSize) + " " + std::to_string (e->fileTime.toMilliseconds())
             + " " + std::to_string (e->externalFileAttributes) + (e->isSymbolicLink ? " link" : "") + "\n";
    }
    return out;
}

std::string contents (juce::ZipFile& z, int i)
{
    std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (i));
    if (in == nullptr) return "(none)";
    juce::MemoryBlock m;
    in->readIntoMemoryBlock (m);
    return bytesOf (m);
}

std::string contents (kf::ZipFile& z, int i)
{
    auto in = z.createStreamForEntry (i);
    if (in == nullptr) return "(none)";
    std::string b;
    in->readIntoString (b);
    return b;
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
        do m.name = randomText (rng, 5, false) + (rng() % 2 ? "/" + randomText (rng, 3, false) : std::string()) + (rng() % 2 ? ".kalibre" : ".wav");
        while (m.name.find ('\0') != std::string::npos || m.name.empty());
        if (rng() % 15 == 0) m.name = std::string (300, 'n');
        const size_t sizes[] = { 0, 1, 7, 4095, 4096, 4097, 20000, 70000, 300000 };
        m.bytes = randomBytes (rng, sizes[rng() % std::size (sizes)], (int) (rng() % 3));
        const int levels[] = { 0, 0, 1, 5, 6, 9, 9, -1, 12 };
        m.level = levels[rng() % std::size (levels)];
        // From 1980 to 2107 (a zip's dates), the computer's own time, odd seconds too.
        m.ms = juce::Time (1980 + (int) (rng() % 127), (int) (rng() % 12), 1 + (int) (rng() % 28), (int) (rng() % 24),
                           (int) (rng() % 60), (int) (rng() % 60), (int) (rng() % 1000)).toMilliseconds();
        m.file = withFiles && rng() % 3 == 0;
        out.push_back (std::move (m));
    }
    return out;
}
} // namespace

//==============================================================================
TEST ("stage 6 (0199, layer 6): kf's memory streams write and read numbers, words and bytes as JUCE's, on 2,000 sequences made by chance")
{
    failures = 0;
    std::mt19937 rng (199);
    for (int round = 0; round < 2000; ++round)
    {
        // Written: into each one's own, or after what a block already has.
        juce::MemoryBlock jb;
        std::string kb;
        const bool appendTo = round % 3 == 0;
        if (appendTo) { const auto start = randomBytes (rng, rng() % 20, 0); jb.append (start.data(), start.size()); kb = start; }
        {
            juce::MemoryOutputStream j (jb, appendTo);
            kf::MemoryOutputStream k (kb, appendTo);
            for (int n = (int) (rng() % 40); --n >= 0;)
            {
                if (rng() % 12 == 0)
                {
                    const auto p = (int64_t) (rng() % 200) - 10;   // back over what's written, or past its end
                    same (j.setPosition (p) == k.setPosition (p), "out setPosition");
                }
                else writeRandom (rng, j, k);
                same (j.getPosition() == k.getPosition(), "out position");
            }
        }
        same (bytesOf (jb) == kb, "written bytes", whereDiffer (bytesOf (jb), kb));

        // Read back by chance, both from the same bytes.
        juce::MemoryInputStream j (jb, false);
        kf::MemoryInputStream k (kb, false);
        for (int n = (int) (rng() % 40); --n >= 0;) readRandom (rng, j, k);

        // The rest, whole: into memory (no more than is left, as JUCE's), and as text.
        const auto most = rng() % 2 ? (int64_t) -1 : (int64_t) (rng() % 30);
        juce::MemoryBlock rest;
        std::string kRest = "x";
        rest.append ("x", 1);
        j.readIntoMemoryBlock (rest, (juce::pointer_sized_int) most);
        k.readIntoString (kRest, most);
        same (bytesOf (rest) == kRest, "readIntoMemoryBlock");
        j.setPosition (0);
        k.setPosition (0);
        same (j.readEntireStreamAsString() == asJuce (k.readEntireStreamAsString()), "readEntireStreamAsString");
    }
    // Text from bytes, as JUCE reads a stream's: marks, UTF-16 both ways, broken UTF-8, a zero.
    for (int round = 0; round < 3000; ++round)
    {
        std::string b = randomText (rng, 8);
        const char* marks[] = { "", "", "\xef\xbb\xbf", "\xff\xfe", "\xfe\xff" };
        b = marks[rng() % 5] + b + (rng() % 4 == 0 ? std::string ("\0tail", 5) : std::string());
        juce::MemoryOutputStream j;
        j.write (b.data(), b.size());
        std::string kb;
        kf::MemoryOutputStream k (kb, false);
        k.write (b.data(), b.size());
        same (j.toString() == asJuce (k.toString()), "toString", b);
        same (j.toString() == asJuce (kf::textFromBytes (b)), "textFromBytes", b);
    }
    std::printf ("    2,000 written and read; 3,000 texts\n");
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): kf's file streams write, carry on from the end, seek, cut short and read files as JUCE's")
{
    failures = 0;
    const auto dir = scratch ("Streams");
    std::mt19937 rng (4);
    for (int round = 0; round < 300; ++round)
    {
        const auto jf = dir.getChildFile ("juce " + juce::String (round) + ".bin"), kfile = dir.getChildFile ("kf " + juce::String (round) + ".bin");
        // Some already there: written on from their end.
        if (round % 2 == 0)
        {
            const auto start = randomBytes (rng, rng() % 9000, (int) (rng() % 3));
            jf.replaceWithData (start.data(), start.size());
            kfile.replaceWithData (start.data(), start.size());
        }
        for (int opening = 0; opening < 2; ++opening)
        {
            juce::FileOutputStream j (jf);
            kf::FileOutputStream k (asKf (kfile));
            same (j.openedOk() == k.openedOk(), "openedOk");
            same (j.getPosition() == k.getPosition(), "position at opening");
            for (int n = (int) (rng() % 30); --n >= 0;)
            {
                const auto r = rng() % 20;
                if (r == 0)
                {
                    const auto p = (int64_t) (rng() % 20000);   // back, or past the end (a gap of zeros)
                    same (j.setPosition (p) == k.setPosition (p), "file setPosition");
                }
                else if (r == 1) { j.flush(); k.flush(); }
                else if (r == 2) same (j.truncate().wasOk() == k.truncate().wasOk(), "truncate");
                else if (r == 3) { const auto b = randomBytes (rng, rng() % 50000, 0); j.write (b.data(), b.size()); k.write (b.data(), b.size()); }
                else writeRandom (rng, j, k);
                same (j.getPosition() == k.getPosition(), "file position");
            }
        }
        juce::MemoryBlock jb;
        std::string kb;
        jf.loadFileAsData (jb);
        asKf (kfile).loadFileAsData (kb);
        same (bytesOf (jb) == kb, "file bytes", whereDiffer (bytesOf (jb), kb));

        // Read back by chance, each its own copy.
        juce::FileInputStream ji (jf);
        kf::FileInputStream ki (asKf (kfile));
        same (ji.openedOk() == ki.openedOk(), "in openedOk");
        same (ji.getTotalLength() == ki.getTotalLength(), "getTotalLength");
        for (int n = (int) (rng() % 60); --n >= 0;)
        {
            if (rng() % 10 == 0)
            {
                const auto p = (int64_t) (rng() % (kb.size() + 50));   // past the end is allowed: reads give nothing
                same (ji.setPosition (p) == ki.setPosition (p), "in setPosition");
            }
            else readRandom (rng, ji, ki, false);
        }
        ji.setPosition (0);
        ki.setPosition (0);
        same (ji.readEntireStreamAsString() == asJuce (ki.readEntireStreamAsString()), "file as text");
    }
    // Where neither can: a folder, a file in a folder that isn't there, nothing at all.
    for (auto f : { dir, dir.getChildFile ("not here/file.bin") })
    {
        juce::FileOutputStream j (f);
        kf::FileOutputStream k (asKf (f));
        same (j.openedOk() == k.openedOk() && ! k.openedOk(), "can't open", f.getFullPathName().toStdString());
        same (! k.write ("x", 1), "write to what isn't open");
        juce::FileInputStream ji (f.getChildFile ("none"));
        kf::FileInputStream ki (asKf (f.getChildFile ("none")));
        char c = 0;
        same (ji.openedOk() == ki.openedOk() && ki.read (&c, 1) == 0, "can't read");
    }
    std::printf ("    300 files written twice, read by chance\n");
    dir.deleteRecursively();
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): zlib's squeezing gives JUCE's bytes at every level and in every format, and each unsqueezes the other's: random, empty and huge")
{
    failures = 0;
    std::mt19937 rng (1980);
    int rounds = 0;
    for (int round = 0; round < 400; ++round, ++rounds)
    {
        const size_t sizes[] = { 0, 1, 2, 100, 4096, 32768, 32769, 100000, 500000 };
        auto original = randomBytes (rng, round == 7 ? (size_t) 8 << 20 : sizes[rng() % std::size (sizes)], (int) (rng() % 3));   // one huge: 8 MB
        const int level = (int) (rng() % 13) - 2;   // -2 to 10: outside 0 to 9 is zlib's default
        const int windows[] = { 0, juce::GZIPCompressorOutputStream::windowBitsRaw, juce::GZIPCompressorOutputStream::windowBitsGZIP, 9, 12 };
        const int window = windows[rng() % std::size (windows)];
        if (round == 7) std::printf ("    8 MB at level %d\n", level);
        // Written in the same pieces to each.
        juce::MemoryOutputStream jOut;
        std::string kOut;
        {
            kf::MemoryOutputStream ko (kOut, false);
            juce::GZIPCompressorOutputStream j (jOut, level, window);
            kf::GZIPCompressorOutputStream k (ko, level, window);
            for (size_t at = 0; at < original.size();)
            {
                const auto n = std::min (original.size() - at, (size_t) (1 + rng() % 70000));
                j.write (original.data() + at, n);
                k.write (original.data() + at, n);
                at += n;
            }
        }
        same (bytesOf (jOut) == kOut, "squeezed", "level " + std::to_string (level) + " window " + std::to_string (window) + " " + whereDiffer (bytesOf (jOut), kOut));
        if (window == 0)
        {
            // Written whole, as Kalibre squeezes a Falcon patch.
            juce::MemoryOutputStream whole;
            {
                juce::GZIPCompressorOutputStream z (whole, level);
                z.write (original.data(), original.size());
            }
            same (kf::zlib::compressData (original.data(), original.size(), level) == bytesOf (whole), "zlib::compressData");
        }

        // Unsqueezed: each the other's, read in pieces by chance.
        const auto format = window == juce::GZIPCompressorOutputStream::windowBitsRaw ? 1 : window == juce::GZIPCompressorOutputStream::windowBitsGZIP ? 2 : 0;
        if (window == 9 || window == 12) continue;   // smaller windows: zlib's own business, read back with 15 by both
        {
            juce::MemoryInputStream jin (kOut.data(), kOut.size(), false);
            juce::GZIPDecompressorInputStream j (&jin, false, (juce::GZIPDecompressorInputStream::Format) format);
            juce::MemoryBlock jb;
            j.readIntoMemoryBlock (jb);
            same (bytesOf (jb) == original, "JUCE unsqueezes kf's", whereDiffer (bytesOf (jb), original));
        }
        {
            kf::MemoryInputStream kin (bytesOf (jOut));   // kept: the bytes are a copy
            kf::GZIPDecompressorInputStream k (kin, (kf::GZIPDecompressorInputStream::Format) format, (int64_t) original.size());
            std::string got;
            char piece[5000];
            for (;;)
            {
                const int n = k.read (piece, 1 + (int) (rng() % sizeof (piece)));
                if (n <= 0) break;
                got.append (piece, (size_t) n);
            }
            same (got == original, "kf unsqueezes JUCE's", whereDiffer (got, original));
            same (k.isExhausted() && k.reachedEnd() && k.getPosition() == (int64_t) original.size(), "kf at the end");
            std::string whole;
            same (kf::zlib::decompressData (jOut.getData(), jOut.getDataSize(), whole, (kf::GZIPDecompressorInputStream::Format) format) && whole == original,
                  "zlib::decompressData");
            // Read back to a place, as JUCE's setPosition does it (from the start again).
            if (original.size() > 10)
            {
                const auto p = (int64_t) (rng() % original.size());
                k.setPosition (p);
                same (k.getPosition() == p && (char) k.readByte() == original[(size_t) p], "setPosition back");
            }
        }
        // As Kalibre reads a Falcon patch: at most so many bytes.
        if (format == 0 && ! original.empty())
        {
            const auto most = (int64_t) (rng() % (original.size() + 10));
            juce::MemoryInputStream jin (jOut.getData(), jOut.getDataSize(), false);
            juce::GZIPDecompressorInputStream j (&jin, false, juce::GZIPDecompressorInputStream::zlibFormat);
            juce::MemoryBlock jb;
            j.readIntoMemoryBlock (jb, (juce::pointer_sized_int) most);
            std::string kb;
            kf::zlib::decompressData (jOut.getData(), jOut.getDataSize(), kb, kf::GZIPDecompressorInputStream::zlibFormat, most);
            same (bytesOf (jb) == kb, "at most", whereDiffer (bytesOf (jb), kb));
        }
        // Spoilt: a byte changed, or cut short. Both give the bytes before the fault; JUCE's may
        // stop a piece sooner (it lost the last piece read), never later, never different.
        if (! kOut.empty())
        {
            auto spoilt = kOut;
            if (rng() % 2) spoilt[rng() % spoilt.size()] ^= (char) (1 + rng() % 255);
            else spoilt.resize (rng() % spoilt.size());
            juce::MemoryInputStream jin (spoilt.data(), spoilt.size(), false);
            juce::GZIPDecompressorInputStream j (&jin, false, (juce::GZIPDecompressorInputStream::Format) format);
            juce::MemoryBlock jb;
            j.readIntoMemoryBlock (jb);
            std::string kb;
            kf::zlib::decompressData (spoilt.data(), spoilt.size(), kb, (kf::GZIPDecompressorInputStream::Format) format);
            same (kb.compare (0, jb.getSize(), bytesOf (jb)) == 0 && kb.size() >= jb.getSize(), "spoilt: JUCE's a start of kf's", whereDiffer (bytesOf (jb), kb));
        }
    }
    // Not squeezed at all: noise to both.
    for (int round = 0; round < 300; ++round)
    {
        const auto noise = randomBytes (rng, rng() % 3000, (int) (rng() % 3));
        const int format = (int) (rng() % 3);
        juce::MemoryInputStream jin (noise.data(), noise.size(), false);
        juce::GZIPDecompressorInputStream j (&jin, false, (juce::GZIPDecompressorInputStream::Format) format);
        juce::MemoryBlock jb;
        j.readIntoMemoryBlock (jb);
        std::string kb;
        kf::zlib::decompressData (noise.data(), noise.size(), kb, (kf::GZIPDecompressorInputStream::Format) format);
        same (kb.compare (0, jb.getSize(), bytesOf (jb)) == 0 && kb.size() >= jb.getSize(), "noise");
    }
    std::printf ("    %d squeezed both ways, 300 of noise\n", rounds);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): a zip Kalibre writes is JUCE's to the byte, and each opens the other's: the same entries, contents, dates and odd names")
{
    failures = 0;
    const auto dir = scratch ("Zips");
    std::mt19937 rng (2107);
#if ! KF_WINDOWS
    // A link, kept as a link, as JUCE's Builder keeps one.
    dir.getChildFile ("target.wav").replaceWithText ("sound");
    juce::File::createSymbolicLink (dir.getChildFile ("link.wav"), "target.wav", true);
#endif
    int entriesSeen = 0;
    for (int round = 0; round < 120; ++round)
    {
        juce::ZipFile::Builder jb;
        kf::ZipFile::Builder kb;
        auto made = randomEntries (rng, true);
        for (size_t i = 0; i < made.size(); ++i)
        {
            auto& m = made[i];
            if (m.file)
            {
                // A file on the disk, with its own date; sometimes stored under its own name.
                const auto f = dir.getChildFile ("file " + juce::String (round) + "-" + juce::String ((int) i) + ".bin");
                f.replaceWithData (m.bytes.data(), m.bytes.size());
                f.setLastModificationTime (juce::Time (m.ms));
                const auto path = rng() % 4 == 0 ? juce::String() : juce::String::fromUTF8 (m.name.data(), (int) m.name.size());
                jb.addFile (f, m.level, path);
                kb.addFile (asKf (f), m.level, kf::String (path.toStdString()));
            }
            else
            {
                jb.addEntry (new juce::MemoryInputStream (m.bytes.data(), m.bytes.size(), true), m.level,
                             juce::String::fromUTF8 (m.name.data(), (int) m.name.size()), juce::Time (m.ms));
                kb.addEntry (m.bytes, m.level, kf::String (m.name), kf::Time (m.ms));
            }
        }
#if ! KF_WINDOWS
        if (round % 10 == 3)
        {
            jb.addFile (dir.getChildFile ("link.wav"), 9, "Audio/link.wav");
            kb.addFile (asKf (dir.getChildFile ("link.wav")), 9, "Audio/link.wav");
        }
#endif
        // Into memory, and into a file that already has something (written on from its end).
        juce::MemoryOutputStream jOut;
        std::string kBytes;
        kf::MemoryOutputStream kOut (kBytes, false);
        if (round % 5 == 0) { jOut.writeInt (12345); kOut.writeInt (12345); }   // the zip starts later in the stream
        double jp = 0, kp = 0;
        same (jb.writeToStream (jOut, &jp) == kb.writeToStream (kOut, &kp) && jp == kp, "written");
        same (bytesOf (jOut) == kBytes, "zip bytes", whereDiffer (bytesOf (jOut), kBytes));
        if (round % 5 == 0) continue;   // not a zip from its start

        // Each opens the other's: from memory and from the disk.
        const auto kFile = dir.getChildFile ("kf.zip");
        kFile.deleteFile();
        {
            kf::FileOutputStream out (asKf (kFile));
            kb.writeToStream (out);
        }
        juce::ZipFile jz (kFile);
        kf::ZipFile kz (bytesOf (jOut));
        kf::ZipFile kzFile (asKf (kFile));
        same (describe (jz) == describe (kz), "entries", describe (jz) + "\n--\n" + describe (kz));
        same (describe (kzFile) == describe (kz), "from the disk");
        entriesSeen += kz.getNumEntries();
        for (int i = 0; i < kz.getNumEntries(); ++i)
        {
            const auto a = contents (jz, i), b = contents (kz, i), c = contents (kzFile, i);
            same (a == b && b == c, "contents", whereDiffer (a, b));
            if (i < (int) made.size() && ! made[(size_t) i].file) same (b == made[(size_t) i].bytes, "as made");
            // By name, and its words as JUCE reads them.
            const auto name = asJuce (kz.getEntry (i)->filename);
            same (jz.getIndexOfFileName (name) == kz.getIndexOfFileName (kf::String (name.toStdString())), "by name");
            same (jz.getIndexOfFileName (name.toUpperCase(), true) == kz.getIndexOfFileName (kf::String (name.toUpperCase().toStdString()), true),
                  "by name, case ignored");
            std::unique_ptr<juce::InputStream> js (jz.createStreamForEntry (i));
            auto ks = kz.createStreamForEntry (i);
            same (js->getTotalLength() == ks->getTotalLength() && js->readEntireStreamAsString() == asJuce (ks->readEntireStreamAsString()), "as text");
        }
        same (kz.createStreamForEntry (kz.getNumEntries()) == nullptr && kz.getEntry (-1) == nullptr, "past the end");
        jz.sortEntriesByFilename();
        kz.sortEntriesByFilename();
        same (describe (jz) == describe (kz), "sorted");
    }
    // An entry's date, as zip keeps it: to two seconds, read back the same by both.
    {
        juce::ZipFile::Builder jb;
        jb.addEntry (new juce::MemoryInputStream ("x", 1, true), 0, "a", juce::Time (2026, 11, 15, 15, 5, 7));
        juce::MemoryOutputStream o;
        jb.writeToStream (o, nullptr);
        kf::ZipFile kz (bytesOf (o));
        same (kz.getNumEntries() == 1 && kz.getEntry (0)->fileTime == kf::Time (2026, 11, 15, 15, 5, 6), "a date to two seconds");
    }
    std::printf ("    120 zips, %d entries, written and read both ways\n", entriesSeen);
    dir.deleteRecursively();
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): zips of no one's making, spoilt and cut short, are read as JUCE reads them")
{
    failures = 0;
    const auto dir = scratch ("Spoilt zips");
    std::mt19937 rng (77);
    int rounds = 0;
    for (int round = 0; round < 1500; ++round, ++rounds)
    {
        juce::ZipFile::Builder jb;
        for (auto& m : randomEntries (rng, false))
            jb.addEntry (new juce::MemoryInputStream (m.bytes.data(), m.bytes.size(), true), m.level,
                         juce::String::fromUTF8 (m.name.data(), (int) m.name.size()), juce::Time (m.ms));
        juce::MemoryOutputStream o;
        jb.writeToStream (o, nullptr);
        auto zip = bytesOf (o);
        // Spoilt by chance: a comment after its end, bytes before it, bytes changed, cut
        // short, the directory's start one header late (zips some programs write), or noise.
        switch (rng() % 7)
        {
            case 0: zip += randomBytes (rng, rng() % 3000, 0); break;
            case 1: zip = randomBytes (rng, rng() % 100, 0) + zip; break;
            case 2: for (int n = 1 + (int) (rng() % 4); --n >= 0 && ! zip.empty();) zip[rng() % zip.size()] ^= (char) (1 + rng() % 255); break;
            case 3: zip.resize (zip.empty() ? 0 : rng() % zip.size()); break;
            case 4:
                if (zip.size() >= 22) { auto* p = (unsigned char*) zip.data() + zip.size() - 6; const uint32_t v = (uint32_t) (p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24)) + 4;
                                        p[0] = (unsigned char) v; p[1] = (unsigned char) (v >> 8); p[2] = (unsigned char) (v >> 16); p[3] = (unsigned char) (v >> 24); }
                break;
            case 5: zip = randomBytes (rng, rng() % 2000, (int) (rng() % 3)); break;
            default: break;
        }
        const auto f = dir.getChildFile ("spoilt.zip");
        f.replaceWithData (zip.data(), zip.size());
        juce::ZipFile jz (f);
        kf::ZipFile kz (asKf (f));
        same (describe (jz) == describe (kz), "entries", describe (jz) + "\n--\n" + describe (kz));
        for (int i = 0; i < jz.getNumEntries() && i < kz.getNumEntries(); ++i)
        {
            // Into memory, as Kalibre reads a DAWproject's XML; and into a file, as its audio.
            const auto a = contents (jz, i), b = contents (kz, i);
            same (b.compare (0, a.size(), a) == 0 && b.size() >= a.size(), "contents: JUCE's a start of kf's", whereDiffer (a, b));
            if (round % 5 == 0)
            {
                const auto jf = dir.getChildFile ("j.bin"), kf2 = dir.getChildFile ("k.bin");
                jf.deleteFile();
                kf2.deleteFile();
                {
                    std::unique_ptr<juce::InputStream> in (jz.createStreamForEntry (i));
                    juce::FileOutputStream out (jf);
                    if (in != nullptr) out.writeFromInputStream (*in, -1);
                }
                {
                    auto in = kz.createStreamForEntry (i);
                    kf::FileOutputStream out (asKf (kf2));
                    if (in != nullptr) out.writeFromInputStream (*in, -1);
                }
                std::string ja, ka;
                asKf (jf).loadFileAsData (ja);
                asKf (kf2).loadFileAsData (ka);
                same (ka.compare (0, ja.size(), ja) == 0 && ka.size() >= ja.size(), "into a file: JUCE's a start of kf's", whereDiffer (ja, ka));
            }
        }
    }
    // One that isn't there.
    juce::ZipFile jz (dir.getChildFile ("none.zip"));
    kf::ZipFile kz (asKf (dir.getChildFile ("none.zip")));
    same (jz.getNumEntries() == 0 && kz.getNumEntries() == 0 && kz.createStreamForEntry (0) == nullptr, "none");
    std::printf ("    %d spoilt zips\n", rounds);
    dir.deleteRecursively();
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): kf::Time made from a date and time is JUCE's, on 20,000 made by chance (days and hours out of range put right)")
{
    failures = 0;
    std::mt19937 rng (31);
    for (int round = 0; round < 20000; ++round)
    {
        const bool odd = round % 50 == 0;   // out of range: mktime puts it right (JUCE's asserts, then does the same)
        const int year = 1971 + (int) (rng() % 160), month = odd ? (int) (rng() % 30) - 8 : (int) (rng() % 12);
        const int day = odd ? (int) (rng() % 40) : 1 + (int) (rng() % 28), hours = odd ? (int) (rng() % 30) : (int) (rng() % 24);
        const int minutes = (int) (rng() % 60), seconds = (int) (rng() % 60), ms = (int) (rng() % 1000);
        const bool local = rng() % 4 != 0;
        if (local && odd) continue;   // JUCE's asserts on these (its message, 1,000 times); the UTC ones check the sums
        const juce::Time j (year, month, day, hours, minutes, seconds, ms, local);
        const kf::Time k (year, month, day, hours, minutes, seconds, ms, local);
        same (j.toMilliseconds() == k.toMilliseconds(), "Time", std::to_string (year) + "-" + std::to_string (month) + "-" + std::to_string (day));
    }
    CHECK_EQ (failures, 0);
}
