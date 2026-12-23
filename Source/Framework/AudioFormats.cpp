/*
    kf::audio - Kalibre's own WAV and AIFF reader and writer (decision 0195, layers 2
    and 3; written again for Kalibre, 0201).

    A file reads as it always has in Kalibre: where a damaged chunk stops the reading,
    what was read before it is kept, or the tags gathered are dropped, as the kept
    answers in Tests/App/References say. The comments say why where it isn't plain.
    docs/framework/audio-files.md.
*/

#include "AudioFormats.h"
#include "AudioSource.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <vector>

#include "XmlElement.h"

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

namespace kf::audio
{
//==============================================================================
// Text in a file's tags

String textUpToZero (const char* data, size_t size)
{
    return String (std::string (data, (size_t) (std::find (data, data + size, '\0') - data)));
}

namespace
{
// A character as UTF-8: four bytes for anything past U+FFFF, even past Unicode's end.
void putUtf8 (std::string& s, uint32_t c)
{
    if (c < 0x80)
    {
        s += (char) c;
        return;
    }
    const int more = c < 0x800 ? 1 : c < 0x10000 ? 2 : 3;
    static constexpr unsigned char lead[] = { 0, 0xc0, 0xe0, 0xf0 };
    s += (char) (lead[more] | (c >> (6 * more)));
    for (int k = more - 1; k >= 0; --k) s += (char) (0x80 | ((c >> (6 * k)) & 0x3f));
}

} // namespace

// Whether bytes are UTF-8 (AudioSource.h).
bool isUtf8 (const unsigned char* p, int size)
{
    const auto n = (size_t) std::max (0, size);
    for (size_t i = 0; i < n; ++i)
    {
        const auto lead = p[i];
        if (lead == 0) return true;
        if (lead < 0x80) continue;
        const int more = lead < 0xc0 ? 0 : lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : lead <= 0xf4 ? 3 : 0;
        if (more == 0) return false;
        uint32_t whole = lead;   // the bytes side by side, compared as one number
        for (int k = 0; k < more; ++k)
        {
            if (++i >= n || (p[i] & 0xc0) != 0x80) return false;
            whole = whole << 8 | p[i];
        }
        const bool fine = more == 1 ? whole >= 0xc280
                        : more == 2 ? whole >= 0xe0a080 && (whole < 0xeda080 || whole > 0xedbfbf)
                                    : whole >= 0xf0908080 && whole <= 0xf48fbfbf;
        if (! fine) return false;
    }
    return true;
}

namespace
{
// A byte of Windows' code page 1252 as its character (BEL where it has none).
uint32_t ofCp1252 (unsigned char c)
{
    static constexpr uint16_t above7f[32] = {
        0x20ac, 0x0007, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x0007, 0x017d, 0x0007,
        0x0007, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x0007, 0x017e, 0x0178 };
    return c >= 0x80 && c < 0xa0 ? above7f[c - 0x80] : c;
}
} // namespace

// A tag's bytes as text: one byte as its character; UTF-16 after its mark (either order;
// a surrogate pair only when a high one is followed by a low one, a lone one kept as it
// is); UTF-8 (after its mark if it has one); or else code page 1252. Each to a zero.
String textFromData (const char* rawData, int size)
{
    const auto* d = reinterpret_cast<const unsigned char*> (rawData);
    if (size <= 0 || d == nullptr) return {};
    std::string text;
    if (size == 1)
    {
        if (d[0] != 0) putUtf8 (text, d[0]);
        return String (std::move (text));
    }
    const bool bigEndian = d[0] == 0xfe && d[1] == 0xff;
    if (bigEndian || (d[0] == 0xff && d[1] == 0xfe))
    {
        const int units = size / 2 - 1;
        const auto unit = [&] (int i) -> uint32_t
        {
            const auto* u = d + 2 + i * 2;
            return bigEndian ? (uint32_t) (u[0] << 8 | u[1]) : (uint32_t) (u[1] << 8 | u[0]);
        };
        for (int i = 0; i < units;)
        {
            const auto first = unit (i);
            const auto second = i + 1 < units ? unit (i + 1) : 0u;
            const bool pair = first >= 0xd800 && first <= 0xdbff && second >= 0xdc00 && second <= 0xdfff;
            const auto c = pair ? 0x10000 + ((first - 0xd800) << 10 | (second - 0xdc00)) : first;
            if (c == 0) break;
            putUtf8 (text, c);
            i += pair ? 2 : 1;
        }
        return String (std::move (text));
    }
    if (size >= 3 && d[0] == 0xef && d[1] == 0xbb && d[2] == 0xbf)
    {
        d += 3;
        size -= 3;
    }
    if (isUtf8 (d, size)) return textUpToZero (reinterpret_cast<const char*> (d), (size_t) size);
    for (int i = 0; i < size && d[i] != 0; ++i) putUtf8 (text, ofCp1252 (d[i]));
    return String (std::move (text));
}

String valueOf (const Metadata& m, const String& name, const String& fallback)
{
    const auto found = m.find (name);
    return found != m.end() ? found->second : fallback;
}

//==============================================================================
// Where the bytes come from (Reader::Source, AudioSource.h): a file, whose place may be
// set past its end (reading there gives nothing); memory, whose place is kept inside it;
// or the file mapped into memory.

namespace
{
struct MemorySource final : Reader::Source
{
    explicit MemorySource (std::string b) : bytes (std::move (b))
    {
        total = (long long) bytes.size();
        clamps = true;
    }

    int readAt (long long at, void* into, int n) override
    {
        std::memcpy (into, bytes.data() + at, (size_t) n);
        return n;
    }

    std::string bytes;
};

struct FileSource final : Reader::Source
{
    explicit FileSource (std::FILE* f) : file (f)
    {
        std::fseek (file, 0, SEEK_END);
       #ifdef _WIN32
        total = (long long) _ftelli64 (file);
       #else
        total = (long long) ftello (file);
       #endif
        std::fseek (file, 0, SEEK_SET);
    }

    ~FileSource() override { std::fclose (file); }

    int readAt (long long at, void* into, int n) override
    {
        if (at != filePlace)
        {
           #ifdef _WIN32
            if (_fseeki64 (file, at, SEEK_SET) != 0) return 0;
           #else
            if (fseeko (file, (off_t) at, SEEK_SET) != 0) return 0;
           #endif
            filePlace = at;
        }
        const auto got = (int) std::fread (into, 1, (size_t) n, file);
        filePlace += got;
        return got;
    }

    std::FILE* file;
    long long filePlace = 0;   // where the C library's place in the file is
};

std::unique_ptr<Reader::Source> openFile (const File& f)
{
   #ifdef _WIN32
    auto* file = _wfopen (f.toPath().c_str(), L"rb");
   #else
    auto* file = std::fopen (f.toPath().c_str(), "rb");
   #endif
    if (file == nullptr) return nullptr;
    return std::make_unique<FileSource> (file);
}

// Read-only: the system loads the pages that are read, and nothing is copied first.
struct MappedSource final : Reader::Source
{
    ~MappedSource() override
    {
       #ifdef _WIN32
        if (view != nullptr) UnmapViewOfFile (view);
        if (mapping != nullptr) CloseHandle (mapping);
        if (handle != INVALID_HANDLE_VALUE) CloseHandle (handle);
       #else
        if (view != nullptr) munmap (const_cast<unsigned char*> (view), (size_t) total);
       #endif
    }

    // Null for a file that isn't there, can't be mapped, or is empty.
    static std::unique_ptr<MappedSource> map (const File& f)
    {
        auto s = std::make_unique<MappedSource>();
       #ifdef _WIN32
        s->handle = CreateFileW (f.toPath().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (s->handle == INVALID_HANDLE_VALUE) return nullptr;
        LARGE_INTEGER size {};
        if (! GetFileSizeEx (s->handle, &size) || size.QuadPart <= 0) return nullptr;
        s->total = (long long) size.QuadPart;
        s->mapping = CreateFileMappingW (s->handle, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (s->mapping == nullptr) return nullptr;
        s->view = static_cast<const unsigned char*> (MapViewOfFile (s->mapping, FILE_MAP_READ, 0, 0, 0));
        if (s->view == nullptr) return nullptr;
       #else
        const int fd = ::open (f.toPath().c_str(), O_RDONLY);
        if (fd < 0) return nullptr;
        struct stat info {};
        const bool sized = fstat (fd, &info) == 0 && info.st_size > 0;
        void* v = sized ? mmap (nullptr, (size_t) info.st_size, PROT_READ, MAP_PRIVATE, fd, 0) : MAP_FAILED;
        ::close (fd);   // the map keeps the file open
        if (v == MAP_FAILED) return nullptr;
        s->total = (long long) info.st_size;
        s->view = static_cast<const unsigned char*> (v);
       #endif
        return s;
    }

    int readAt (long long at, void* into, int n) override
    {
        std::memcpy (into, view + at, (size_t) n);
        return n;
    }

    const unsigned char* mapped() const override { return view; }

    const unsigned char* view = nullptr;
   #ifdef _WIN32
    HANDLE handle = INVALID_HANDLE_VALUE, mapping = nullptr;
   #endif
};

//==============================================================================
// Bytes and chunks

// A chunk's four letters as the little-endian number they read as.
constexpr int chunk (const char* name)
{
    return (int) ((uint32_t) (unsigned char) name[0] | (uint32_t) (unsigned char) name[1] << 8
                  | (uint32_t) (unsigned char) name[2] << 16 | (uint32_t) (unsigned char) name[3] << 24);
}

constexpr uint32_t maxMetadataChunkSize = 16 * 1024 * 1024;   // longer tag chunks are passed over

uint16_t le16 (const unsigned char* p) { return (uint16_t) (p[0] | p[1] << 8); }
uint32_t le32 (const unsigned char* p) { return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; }
uint16_t be16 (const unsigned char* p) { return (uint16_t) (p[0] << 8 | p[1]); }

String num (long long n) { return String (n); }

// A chunk read into zeroes, the block at least `least` bytes long (and one more than the
// chunk), so a short chunk reads as zeroes where its fields would be.
std::string zeroedChunk (Reader::Source& in, uint32_t length, size_t least)
{
    std::string block (std::max<size_t> ((size_t) length + 1, least), '\0');
    in.read (block.data(), (int) length);
    return block;
}

// RIFF INFO's tag names (each four letters), as the RIFF and EXIF lists give them.
const char* const riffInfoTypes[] =
{
    "IARL", "IART", "IBSU", "ICNM", "CMNT", "COMM", "ICMT", "ICMS", "ICOP", "ICDS", "ICNT", "ICRP",
    "ICRD", "IDIT", "ICAS", "IDIM", "DIRC", "IDST", "IDPI", "IEDT", "IAS8", "CODE", "TCDO", "IENG",
    "IAS5", "IAS1", "IAS4", "GENR", "IKEY", "LANG", "TLEN", "ILGT", "LOCA", "ILIU", "ILGU", "IMED",
    "IMBI", "IMBU", "IMIT", "IMIU", "IMUS", "IAS9", "PRT2", "TORG", "PRT1", "IPRO", "IPRD", "IPDS",
    "ISDT", "RATE", "AGES", "IRTD", "IRIP", "ISGN", "IAS2", "IAS7", "ISHP", "IAS6", "ISFT", "DISP",
    "ISRC", "ISRF", "ISTR", "STAR", "TCOD", "STAT", "ISBJ", "TAPE", "ITCH", "IAS3", "ISMP", "INAM",
    "IPRT", "TRCK", "TURL", "VMAJ", "VMIN", "TVER", "IWMU", "IWRI", "YEAR"
};

// The Audio Standards Working Group's tag names, as kept in an iXML chunk ("composor" as
// it's spelt there).
const std::set<std::string>& aswgKeys()
{
    static const std::set<std::string> keys
    {
        "contentType", "project", "originator", "originatorStudio", "notes", "session", "state", "editor",
        "mixer", "fxChainName", "channelConfig", "ambisonicFormat", "ambisonicChnOrder", "ambisonicNorm",
        "micType", "micConfig", "micDistance", "recordingLoc", "isDesigned", "recEngineer", "recStudio",
        "impulseLocation", "category", "subCategory", "catId", "userCategory", "userData", "vendorCategory",
        "fxName", "library", "creatorId", "sourceId", "rmsPower", "loudness", "loudnessRange", "maxPeak",
        "specDensity", "zeroCrossRate", "papr", "text", "efforts", "effortType", "projection", "language",
        "timingRestriction", "characterName", "characterGender", "characterAge", "characterRole",
        "actorName", "actorGender", "director", "direction", "fxUsed", "usageRights", "isUnion", "accent",
        "emotion", "composor", "artist", "songTitle", "genre", "subGenre", "producer", "musicSup",
        "instrument", "musicPublisher", "rightsOwner", "isSource", "isLoop", "intensity", "isFinal",
        "orderRef", "isOst", "isCinematic", "isLicensed", "isDiegetic", "musicVersion", "isrcId", "tempo",
        "timeSig", "inKey", "billingCode"
    };
    return keys;
}

// A chunk's four letters read as a number, matching a name with its small letters raised.
bool sameTypeIgnoringCase (int type, const char* name)
{
    for (int i = 0; i < 4; ++i)
    {
        const auto c = (unsigned char) (type >> (i * 8) & 0xff);
        if ((unsigned char) name[i] != (c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c)) return false;
    }
    return true;
}

//==============================================================================
// A WAV's tag chunks, each into the metadata under its names

// Broadcast WAV's: fixed fields, then the coding history to the chunk's end (in a chunk
// shorter than its fields, to the zeroes after it).
void readBext (Metadata& m, const std::string& b, int chunkSize)
{
    const auto* p = reinterpret_cast<const unsigned char*> (b.data());
    struct Field { const char* name; size_t at, length; };
    for (const auto& f : { Field { "bwav description", 0, 256 }, Field { "bwav originator", 256, 32 },
                           Field { "bwav originator ref", 288, 32 }, Field { "bwav origination date", 320, 10 },
                           Field { "bwav origination time", 330, 8 } })
        m[f.name] = textUpToZero (b.data() + f.at, f.length);
    m["bwav time reference"] = num (((long long) le32 (p + 342) << 32) + (long long) le32 (p + 338));
    const auto historyLength = std::max (0, chunkSize - 602);
    m["bwav coding history"] = textUpToZero (b.data() + 602, historyLength > 0 ? (size_t) historyLength : b.size() - 602);
}

// The sampler chunk: nine numbers, then each loop that fits in the chunk.
void readSmpl (Metadata& m, const std::string& b, int chunkSize)
{
    const auto* p = reinterpret_cast<const unsigned char*> (b.data());
    const char* const fields[] = { "Manufacturer", "Product", "SamplePeriod", "MidiUnityNote", "MidiPitchFraction",
                                   "SmpteFormat", "SmpteOffset", "NumSampleLoops", "SamplerData" };
    for (int i = 0; i < 9; ++i) m[fields[i]] = num (le32 (p + i * 4));
    const char* const loopFields[] = { "Identifier", "Type", "Start", "End", "Fraction", "PlayCount" };
    const auto loops = (int) le32 (p + 28);
    for (int i = 0; i < loops && 36 + 24 * (long long) (i + 1) <= chunkSize; ++i)
        for (int k = 0; k < 6; ++k)
            m["Loop" + String (i) + loopFields[k]] = num (le32 (p + 36 + i * 24 + k * 4));
}

// Cue points: how many, then each that fits.
void readCue (Metadata& m, const std::string& b, int chunkSize)
{
    const auto* p = reinterpret_cast<const unsigned char*> (b.data());
    const auto cues = le32 (p);
    m["NumCuePoints"] = num (cues);
    const char* const fields[] = { "Identifier", "Order", "ChunkID", "ChunkStart", "BlockStart", "Offset" };
    for (int i = 0; i < (int) cues && 4 + 24 * (long long) (i + 1) <= chunkSize; ++i)
        for (int k = 0; k < 6; ++k)
            m["Cue" + String (i) + fields[k]] = num (le32 (p + 4 + i * 24 + k * 4));
}

// RIFF INFO: each tag's type and length, then its text. A type not in the list isn't
// passed over: the next type is read from inside it.
void readListInfo (Metadata& m, Reader::Source& in, long long chunkEnd)
{
    while (in.position < chunkEnd)
    {
        const auto type = in.readIntLE();
        auto length = chunkEnd - in.position;
        if (length <= 0) continue;
        length = std::min (length, (long long) in.readIntLE());
        if (length <= 0) return;
        const auto* const* known = std::find_if (std::begin (riffInfoTypes), std::end (riffInfoTypes),
                                                 [type] (const char* name) { return sameTypeIgnoringCase (type, name); });
        if (known == std::end (riffInfoTypes)) continue;
        const auto bytes = in.readBlock (length);
        if (length & 1) in.skip (1);
        m[*known] = textFromData (bytes.data(), (int) bytes.size());
    }
}

// iXML: its version, and the ASWG tags by their own names.
void readIxml (Metadata& m, const String& text)
{
    const auto xml = parseXML (text);
    if (xml == nullptr || ! xml->hasTagName ("BWFXML")) return;
    if (const auto* version = xml->getChildByName ("IXML_VERSION")) m["IXML_VERSION"] = version->getAllSubText();
    if (const auto* aswg = xml->getChildByName ("ASWG"))
        for (const auto* tag : aswg->getChildIterator())
            if (aswgKeys().count (tag->getTagName().toStdString()) > 0) m[tag->getTagName()] = tag->getAllSubText();
}

// The EBU's axml: an ISRC kept under both its names.
void readAxml (Metadata& m, const String& text)
{
    const auto xml = parseXML (text);
    if (xml == nullptr || ! xml->hasTagName ("ebucore:ebuCoreMain")) return;
    const XmlElement* at = xml.get();
    for (const char* name : { "ebucore:coreMetadata", "ebucore:identifier", "dc:identifier" })
        if (at != nullptr) at = at->getChildByName (name);
    if (at == nullptr) return;
    const auto isrc = at->getAllSubText().fromFirstOccurrenceOf ("ISRC:", false, true);
    if (isrc.isNotEmpty()) m["ISRC"] = m["international standard recording code"] = isrc;
}

// ACID's loop chunk: its flags, root note (if set), beats, metre and tempo.
void readAcid (Metadata& m, Reader::Source& in, uint32_t length)
{
    unsigned char a[24] {};
    in.read (a, (int) std::min<uint32_t> (24, length));
    const auto flags = le32 (a);
    const auto flag = [flags] (uint32_t bit) { return (flags & bit) != 0 ? "1" : "0"; };
    m["acid one shot"] = flag (0x01);
    m["acid root set"] = flag (0x02);
    m["acid stretch"] = flag (0x04);
    m["acid disk based"] = flag (0x08);
    m["acidizer flag"] = flag (0x10);
    if ((flags & 0x02) != 0) m["acid root note"] = num (le16 (a + 4));
    m["acid beats"] = num (le32 (a + 12));
    m["acid denominator"] = num (le16 (a + 16));
    m["acid numerator"] = num (le16 (a + 18));
    float tempo;
    std::memcpy (&tempo, a + 20, 4);
    m["acid tempo"] = String (tempo);
}
} // namespace

//==============================================================================

//==============================================================================
// Reading a WAV's or AIFF's header

namespace
{
enum Kinds { wavKind = 1, aiffKind = 2 };

// What a header says: the sound's shape, where it starts, and the file's tags.
struct Layout
{
    double sampleRate = 0;
    unsigned int numChannels = 0, bitsPerSample = 0;
    long long lengthInSamples = 0, dataStart = 0;
    int bytesPerFrame = 0;   // 0: a kind of sound Kalibre doesn't read
    bool floating = false, littleEndian = true;
    Metadata metadata;

    bool readable() const
    {
        const bool depth = bitsPerSample == 8 || bitsPerSample == 16 || bitsPerSample == 24 || bitsPerSample == 32;
        return sampleRate > 0 && numChannels > 0 && depth && bytesPerFrame == (int) (numChannels * bitsPerSample / 8);
    }
};

// A WAV's tags as they're read, with its labels, notes and regions counted.
struct WavTags
{
    Metadata m;
    int labels = 0, notes = 0, regions = 0;

    Metadata finished()
    {
        if (labels > 0) m["NumCueLabels"] = String (labels);
        if (notes > 0) m["NumCueNotes"] = String (notes);
        if (regions > 0) m["NumCueRegions"] = String (regions);
        if (! m.empty()) m["MetaDataSource"] = "WAV";
        return std::move (m);
    }
};

// The fmt chunk: PCM (1), floats (3), or the extensible kind (0xfffe) holding PCM,
// floats or ambisonic PCM; any other kind is left with no bytes a frame, unreadable.
// False for Ogg Vorbis inside a WAV, which is refused with its tags.
bool readFormat (Reader::Source& s, Layout& w, Metadata& m, uint32_t length)
{
    const auto format = (unsigned short) s.readShortLE();
    w.numChannels = (uint16_t) s.readShortLE();
    const auto rate = (uint32_t) s.readIntLE();
    w.sampleRate = rate;
    const auto bytesPerSecond = (uint32_t) s.readIntLE();
    s.skip (2);   // the bytes a frame, worked out instead
    w.bitsPerSample = (uint16_t) s.readShortLE();
    if (w.bitsPerSample > 64 && rate > 0)
    {
        // A depth that makes no sense: the depth from the bytes a second instead.
        w.bytesPerFrame = (int) (bytesPerSecond / rate);
        if (w.numChannels > 0) w.bitsPerSample = 8 * (unsigned int) w.bytesPerFrame / w.numChannels;
    }
    else
    {
        w.bytesPerFrame = (int) (w.numChannels * w.bitsPerSample / 8);
    }

    switch (format)
    {
        case 1: return true;
        case 3: w.floating = true; return true;
        case 0x674f: case 0x6750: case 0x6751: case 0x676f: case 0x6770: case 0x6771:
            w.sampleRate = 0;
            return false;
        case 0xfffe: break;
        default: w.bytesPerFrame = 0; return true;
    }

    if (length < 40)
    {
        w.bytesPerFrame = 0;
        return true;
    }
    s.skip (4);   // the extra part's size and the valid bits
    m["ChannelMask"] = String (s.readIntLE());
    const auto first = (uint32_t) s.readIntLE();
    const auto second = (uint16_t) s.readShortLE();
    const auto third = (uint16_t) s.readShortLE();
    unsigned char rest[8] {};
    s.read (rest, 8);
    // The sub-format's GUID: PCM's or float's (0000000n-0000-0010-8000-00aa00389b71),
    // or ambisonic PCM's (00000001-0721-11d3-8644-c8c1ca000000).
    static constexpr unsigned char usual[8] = { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 };
    static constexpr unsigned char ambisonic[8] = { 0x86, 0x44, 0xc8, 0xc1, 0xca, 0x00, 0x00, 0x00 };
    const bool isUsual = second == 0 && third == 0x10 && std::memcmp (rest, usual, 8) == 0;
    if (isUsual && first == 3) w.floating = true;
    else if (! (isUsual && first == 1)
             && ! (first == 1 && second == 0x0721 && third == 0x11d3 && std::memcmp (rest, ambisonic, 8) == 0))
        w.bytesPerFrame = 0;
    return true;
}

// A LIST adtl chunk: labels, notes and regions for the cue points, numbered as they come.
void readAdtl (Reader::Source& s, long long chunkEnd, WavTags& t)
{
    while (s.position < chunkEnd && ! s.exhausted())
    {
        const auto type = s.readIntLE();
        const auto length = (uint32_t) s.readIntLE();
        if (chunkEnd - s.position < (long long) length) break;
        const auto end = s.position + (length + (length & 1));
        const bool label = type == chunk ("labl");
        if ((label || type == chunk ("note")) && length >= 4)
        {
            const auto prefix = label ? "CueLabel" + String (t.labels++) : "CueNote" + String (t.notes++);
            t.m[prefix + "Identifier"] = num ((uint32_t) s.readIntLE());
            const auto text = s.readBlock ((int) (length - 4));
            t.m[prefix + "Text"] = textUpToZero (text.data(), text.size());
        }
        else if (type == chunk ("ltxt") && length >= 20)
        {
            const auto prefix = "CueRegion" + String (t.regions++);
            for (const char* field : { "Identifier", "SampleLength", "Purpose" })
                t.m[prefix + field] = num ((uint32_t) s.readIntLE());
            for (const char* field : { "Country", "Language", "Dialect", "CodePage" })
                t.m[prefix + field] = num ((uint16_t) s.readShortLE());
            const auto text = s.readBlock ((int) (length - 20));
            t.m[prefix + "Text"] = textUpToZero (text.data(), text.size());
        }
        s.setPosition (end);
    }
}

// One of a WAV's tag chunks. False for a chunk it doesn't know that ends where it is,
// which stops the reading.
bool readWavTag (Reader::Source& s, int type, uint32_t length, long long chunkEnd, WavTags& t)
{
    auto& m = t.m;
    const auto asText = [&]
    {
        const auto b = s.readBlock (length);
        return textUpToZero (b.data(), b.size());
    };
    if (type == chunk ("bext")) readBext (m, zeroedChunk (s, length, 603), (int) length);
    else if (type == chunk ("smpl")) readSmpl (m, zeroedChunk (s, length, 60), (int) length);
    else if (type == chunk ("inst") || type == chunk ("INST"))
    {
        const auto b = zeroedChunk (s, length, 7);
        const char* const fields[] = { "MidiUnityNote", "Detune", "Gain", "LowNote", "HighNote", "LowVelocity", "HighVelocity" };
        for (size_t i = 0; i < 7; ++i) m[fields[i]] = String ((int) (signed char) b[i]);
    }
    else if (type == chunk ("cue ")) readCue (m, zeroedChunk (s, length, 28), (int) length);
    else if (type == chunk ("axml")) readAxml (m, asText());
    else if (type == chunk ("iXML")) readIxml (m, asText());
    else if (type == chunk ("LIST"))
    {
        const auto list = s.readIntLE();
        if (list == chunk ("info") || list == chunk ("INFO")) readListInfo (m, s, chunkEnd);
        else if (list == chunk ("adtl")) readAdtl (s, chunkEnd, t);
    }
    else if (type == chunk ("acid")) readAcid (m, s, length);
    else if (type == chunk ("Trkn")) m["tracktion loop info"] = asText();
    else return chunkEnd > s.position;
    return true;
}

// A WAV's chunks, RIFF or RF64 (whose ds64 chunk holds the 64-bit lengths). False when
// the tags read are to be dropped: a file that's neither, a ds64 too short for its
// lengths, a chunk longer than what's left, Ogg Vorbis inside.
bool readWavChunks (Reader::Source& s, Layout& w, WavTags& t)
{
    s.setPosition (0);
    const auto riff = s.readIntLE();
    const bool rf64 = riff == chunk ("RF64");
    uint64_t end = 0;   // an RF64's from its ds64 chunk; without one, nothing is read
    if (rf64) s.skip (4);
    else if (riff == chunk ("RIFF"))
    {
        const auto length = (uint64_t) (uint32_t) s.readIntLE();
        end = length + (uint64_t) s.position;
    }
    else return false;

    const auto riffStart = s.position;
    if (s.readIntLE() != chunk ("WAVE")) return true;

    long long dataLength = 0;
    if (rf64 && s.readIntLE() == chunk ("ds64"))
    {
        const auto length = (uint32_t) s.readIntLE();
        if (length < 28) return false;
        const auto after = s.position + length + (length & 1);
        end = (uint64_t) s.readInt64LE() + (uint64_t) riffStart;
        dataLength = s.readInt64LE();
        s.setPosition (after);
    }

    while ((uint64_t) s.position < end && ! s.exhausted())
    {
        const auto type = s.readIntLE();
        const auto length = (uint32_t) s.readIntLE();
        const auto left = s.remaining();
        auto chunkEnd = s.position + length + (length & 1);
        if (left >= 0)
        {
            if ((long long) length > left) return false;
            chunkEnd = std::min (chunkEnd, s.position + left);
        }

        if (type == chunk ("fmt "))
        {
            if (! readFormat (s, w, t.m, length)) return false;
        }
        else if (type == chunk ("data"))
        {
            if (! rf64) dataLength = length;
            else if (dataLength > 0) chunkEnd = s.position + dataLength + (dataLength & 1);
            w.dataStart = s.position;
            w.lengthInSamples = w.bytesPerFrame > 0 ? dataLength / w.bytesPerFrame : 0;
        }
        else if (length <= maxMetadataChunkSize && ! readWavTag (s, type, length, chunkEnd, t))
        {
            break;
        }
        s.setPosition (chunkEnd);
    }
    return true;
}

Layout readWav (Reader::Source& s)
{
    Layout w;
    WavTags tags;
    if (readWavChunks (s, w, tags)) w.metadata = tags.finished();
    return w;
}

// An AIFF's COMM chunk: channels, length, depth and rate (an 80-bit float, read for
// whole rates from 2 Hz to 2^30), and an AIFC's compression: none, little-endian
// ("sowt") or floats; any other is refused. False stops the reading.
bool readCommon (Reader::Source& s, Layout& a, uint32_t length)
{
    a.numChannels = (uint16_t) s.readShortBE();
    a.lengthInSamples = s.readIntBE();
    a.bitsPerSample = (uint16_t) s.readShortBE();
    a.bytesPerFrame = (int) ((a.numChannels * a.bitsPerSample) >> 3);
    unsigned char rate[10] {};
    s.read (rate, 10);
    if (rate[0] != 0x40 || rate[1] > 0x1c) return false;
    const auto mantissa = (uint32_t) rate[2] << 24 | (uint32_t) rate[3] << 16 | (uint32_t) rate[4] << 8 | rate[5];
    a.sampleRate = mantissa >> (30 - rate[1]);
    a.littleEndian = false;
    if (length <= 18) return true;
    const auto compression = s.readIntLE();
    if (compression == chunk ("sowt")) a.littleEndian = true;
    else if (compression == chunk ("fl32") || compression == chunk ("FL32")) a.floating = true;
    else if (compression != chunk ("NONE") && compression != chunk ("twos"))
    {
        a.sampleRate = 0;
        return false;
    }
    return true;
}

// Apple Loops' categories: tags of 50 bytes (a genre's 118), each a capital and two
// small letters at least, walked as Apple lays them out, gaps of zeroes stepped over.
String appleTags (const std::string& b)
{
    static const char* const genres[] = { "Rock/Blues", "Electronic/Dance", "Jazz", "Urban", "World/Ethnic",
                                          "Cinematic/New Age", "Orchestral", "Country/Folk", "Experimental", "Other Genre" };
    const char* at = b.data();
    const char* const end = at + b.size();
    const auto isTag = [end] (const char* t)
    {
        return t < end && end - t >= 3 && t[0] >= 'A' && t[0] <= 'Z' && t[1] >= 'a' && t[1] <= 'z' && t[2] >= 'a' && t[2] <= 'z';
    };
    std::vector<String> found;
    while (at < end)
    {
        bool genre = false;
        if (isTag (at))
        {
            const auto tag = textUpToZero (at, (size_t) (end - at));
            genre = std::any_of (std::begin (genres), std::end (genres), [&tag] (const char* g) { return tag == g; });
            found.push_back (tag);
        }
        const auto step = genre ? 118 : 50;
        if (end - at <= step) break;
        at += step;
        if (at[0] == 0)
            for (const auto gap : { 50, 118, 168 })
                if (end - at > gap && isTag (at + gap))
                {
                    at += gap;
                    break;
                }
    }
    return join (found, ";");
}

// One of an AIFF's tag chunks, the first of each name kept. False for one it doesn't know.
bool readAiffTag (Reader::Source& s, int type, uint32_t length, Metadata& m)
{
    if (type == chunk ("MARK"))
    {
        const auto cues = (uint16_t) s.readShortBE();
        m.emplace ("NumCuePoints", num (cues));
        m.emplace ("NumCueLabels", num (cues));
        for (uint16_t i = 0; i < cues; ++i)
        {
            const auto id = (uint16_t) s.readShortBE();
            const auto offset = (uint32_t) s.readIntBE();
            const auto textLength = (uint8_t) s.readByte();
            const auto text = s.readBlock (textLength);
            if ((textLength & 1) == 0) s.readByte();   // a counted text, padded to even with its count
            const auto cue = "Cue" + String ((int) i), label = "CueLabel" + String ((int) i);
            m.emplace (cue + "Identifier", num (id));
            m.emplace (cue + "Offset", num (offset));
            m.emplace (label + "Identifier", num (id));
            m.emplace (label + "Text", textUpToZero (text.data(), text.size()));
        }
    }
    else if (type == chunk ("COMT"))
    {
        const auto notes = (uint16_t) s.readShortBE();
        m.emplace ("NumCueNotes", num (notes));
        for (uint16_t i = 0; i < notes; ++i)
        {
            const auto time = (uint32_t) s.readIntBE();
            const auto id = (uint16_t) s.readShortBE();
            const auto textLength = (uint16_t) s.readShortBE();
            const auto text = s.readBlock (textLength + (textLength & 1));
            const auto note = "CueNote" + String ((int) i);
            m.emplace (note + "TimeStamp", num (time));
            m.emplace (note + "Identifier", num (id));
            m.emplace (note + "Text", textUpToZero (text.data(), text.size()));
        }
    }
    else if (type == chunk ("INST"))
    {
        const auto b = zeroedChunk (s, length, 20);
        const auto* p = reinterpret_cast<const unsigned char*> (b.data());
        const char* const bytes[] = { "MidiUnityNote", "Detune", "LowNote", "HighNote", "LowVelocity", "HighVelocity" };
        for (int i = 0; i < 6; ++i) m.emplace (bytes[i], String ((int) (signed char) p[i]));
        m.emplace ("Gain", String ((int) (int16_t) be16 (p + 6)));
        m.emplace ("NumSampleLoops", "2");
        const char* const loops[] = { "Loop0Type", "Loop0StartIdentifier", "Loop0EndIdentifier",
                                      "Loop1Type", "Loop1StartIdentifier", "Loop1EndIdentifier" };
        for (int i = 0; i < 6; ++i) m.emplace (loops[i], num (be16 (p + 8 + i * 2)));
    }
    else if (type == chunk ("basc"))
    {
        // Apple Loops' basics (what follows the numbers isn't read).
        s.skip (4);   // flags
        const auto beats = (uint32_t) s.readIntBE();
        const auto root = (uint16_t) s.readShortBE();
        const auto key = (uint16_t) s.readShortBE();
        const auto numerator = (uint16_t) s.readShortBE();
        const auto denominator = (uint16_t) s.readShortBE();
        const auto oneShot = (uint16_t) s.readShortBE();
        m.emplace ("apple one shot", oneShot == 2 ? "1" : "0");
        m.emplace ("apple root set", root != 0 ? "1" : "0");
        if (root != 0) m.emplace ("apple root note", num (root));
        m.emplace ("apple beats", num (beats));
        m.emplace ("apple denominator", num (denominator));
        m.emplace ("apple numerator", num (numerator));
        const char* const keys[] = { nullptr, "minor", "major", "neither", "both" };
        if (key >= 1 && key <= 4) m.emplace ("apple key", keys[key]);
    }
    else if (type == chunk ("cate"))
    {
        String tags;
        if (length >= 4)
        {
            s.skip (4);
            tags = appleTags (s.readBlock ((long long) length - 4));
        }
        m.emplace ("apple tag", tags);
    }
    else return false;
    return true;
}

// An AIFF's or AIFC's chunks; whether the sound chunk was found.
bool readAiffChunks (Reader::Source& s, Layout& a)
{
    if (s.readIntLE() != chunk ("FORM")) return false;
    const auto formLength = s.readIntBE();
    const auto end = s.position + formLength;
    const auto form = s.readIntLE();
    if (form != chunk ("AIFF") && form != chunk ("AIFC")) return false;

    bool version = false, sound = false, common = false;
    while (s.position < end)
    {
        const auto type = s.readIntLE();
        const auto length = (uint32_t) s.readIntBE();
        const auto left = s.remaining();
        if (left >= 0 && (long long) length > left) break;
        const auto chunkEnd = s.position + length;

        if (type == chunk ("FVER"))
        {
            version = true;
            const auto v = s.readIntBE();
            if (v != 0 && v != (int) 0xa2805140) break;   // AIFC's first version, or none
        }
        else if (type == chunk ("COMM"))
        {
            common = true;
            if (! readCommon (s, a, length)) break;
        }
        else if (type == chunk ("SSND"))
        {
            sound = true;
            const auto offset = s.readIntBE();
            a.dataStart = s.position + 4 + offset;   // after the block size
            a.lengthInSamples = a.bytesPerFrame > 0 ? std::min (a.lengthInSamples, (long long) length / (long long) a.bytesPerFrame) : 0;
        }
        else if (length <= maxMetadataChunkSize && ! readAiffTag (s, type, length, a.metadata)
                 && ((version && sound && common) || chunkEnd < s.position || s.exhausted()))
        {
            break;
        }
        s.setPosition (chunkEnd + (chunkEnd & 1));
    }
    return sound;
}

Layout readAiff (Reader::Source& s)
{
    Layout a;
    a.littleEndian = false;
    s.setPosition (0);
    const bool sound = readAiffChunks (s, a);
    if (! a.metadata.empty()) a.metadata.emplace ("MetaDataSource", "AIFF");
    // A damaged file whose sound chunk never came: it opens, and reads as silence.
    if (! sound) a.dataStart = s.total;
    return a;
}

struct ForeignCodec final : Reader::Codec
{
    explicit ForeignCodec (std::unique_ptr<Reader::Decoder> d) : decoder (std::move (d)) {}

    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        return decoder->readSamples (dest, numDest, startOffset, startSample, numSamples);
    }

    std::unique_ptr<Reader::Decoder> decoder;
};

std::unique_ptr<Reader::Source> memorySource (std::string b) { return std::make_unique<MemorySource> (std::move (b)); }
} // namespace

//==============================================================================
// Opening

Reader::Reader() = default;
Reader::~Reader() = default;

std::unique_ptr<Reader> Reader::open (const File& f)
{
    if (auto r = make (openFile (f), wavKind | aiffKind)) return r;
    if (auto r = makeFlac (openFile (f))) return r;
    return makeOgg (openFile (f));
}

std::unique_ptr<Reader> Reader::fromBytes (std::string b)
{
    if (auto r = make (memorySource (b), wavKind | aiffKind)) return r;
    if (auto r = makeFlac (memorySource (b))) return r;
    return makeOgg (memorySource (std::move (b)));
}

std::unique_ptr<Reader> Reader::openWav (const File& f)          { return make (openFile (f), wavKind); }
std::unique_ptr<Reader> Reader::openAiff (const File& f)         { return make (openFile (f), aiffKind); }
std::unique_ptr<Reader> Reader::wavFromBytes (std::string b)     { return make (memorySource (std::move (b)), wavKind); }
std::unique_ptr<Reader> Reader::aiffFromBytes (std::string b)    { return make (memorySource (std::move (b)), aiffKind); }
std::unique_ptr<Reader> Reader::openFlac (const File& f)         { return makeFlac (openFile (f)); }
std::unique_ptr<Reader> Reader::openOgg (const File& f)          { return makeOgg (openFile (f)); }
std::unique_ptr<Reader> Reader::flacFromBytes (std::string b)    { return makeFlac (memorySource (std::move (b))); }
std::unique_ptr<Reader> Reader::oggFromBytes (std::string b)     { return makeOgg (memorySource (std::move (b))); }
std::unique_ptr<Reader> Reader::openOpus (const File& f)         { return makeOpus (openFile (f)); }
std::unique_ptr<Reader> Reader::opusFromBytes (std::string b)    { return makeOpus (memorySource (std::move (b))); }
std::unique_ptr<Reader> Reader::openMp3 (const File& f)          { return makeMp3 (openFile (f)); }
std::unique_ptr<Reader> Reader::mp3FromBytes (std::string b)     { return makeMp3 (memorySource (std::move (b))); }
std::unique_ptr<Reader> Reader::openSystem (const File& f)       { return makeSystem (openFile (f)); }
std::unique_ptr<Reader> Reader::systemFromBytes (std::string b)  { return makeSystem (memorySource (std::move (b))); }

#if ! KF_AUDIO_CODECS
// The core build has no codecs: no FLAC, Ogg, Opus or MP3.
std::unique_ptr<Writer::Encoder> Writer::makeFlacEncoder (Sink&, const WriterOptions&) { return nullptr; }
std::unique_ptr<Writer::Encoder> Writer::makeOggVorbisEncoder (Sink&, const WriterOptions&) { return nullptr; }
std::unique_ptr<Writer::Encoder> Writer::makeOpusEncoder (Sink&, const WriterOptions&) { return nullptr; }
std::unique_ptr<Reader> Reader::makeFlac (std::unique_ptr<Source>) { return nullptr; }
std::unique_ptr<Reader> Reader::makeOgg (std::unique_ptr<Source>) { return nullptr; }
std::unique_ptr<Reader> Reader::makeOpus (std::unique_ptr<Source>) { return nullptr; }
std::unique_ptr<Reader> Reader::makeMp3 (std::unique_ptr<Source>) { return nullptr; }
bool Reader::hasCodecs() noexcept { return false; }
#endif

std::unique_ptr<Reader> Reader::fromDecoder (std::unique_ptr<Decoder> d, Header h)
{
    if (d == nullptr) return nullptr;
    std::unique_ptr<Reader> r (new Reader());
    r->formatName = std::move (h.formatName);
    r->sampleRate = h.sampleRate;
    r->numChannels = h.numChannels;
    r->bitsPerSample = h.bitsPerSample;
    r->lengthInSamples = h.lengthInSamples;
    r->usesFloatingPointData = h.usesFloatingPointData;
    r->metadata = std::move (h.metadata);
    r->codec = std::make_unique<ForeignCodec> (std::move (d));
    return r;
}

std::unique_ptr<Reader> Reader::openMapped (const File& f)
{
    auto mapped = MappedSource::map (f);
    return mapped != nullptr ? make (std::move (mapped), wavKind | aiffKind) : nullptr;
}

bool Reader::isMapped() const noexcept { return mappedBytes != nullptr; }

std::unique_ptr<Reader> Reader::openAny (const File& f)
{
    // Each kind whose extensions the file has, in order, until one reads it.
    const auto named = [&f] (std::initializer_list<const char*> extensions)
    {
        return std::any_of (extensions.begin(), extensions.end(), [&f] (const char* e) { return f.hasFileExtension (e); });
    };
    const auto bySystem = [&]() -> std::unique_ptr<Reader>
    {
        const auto& system = systemExtensions();
        const bool offered = std::any_of (system.begin(), system.end(), [&f] (const String& e) { return f.hasFileExtension (e); });
        return offered ? openSystem (f) : nullptr;
    };
    const auto wavOrAiff = [&f] (int kind) -> std::unique_ptr<Reader>
    {
        if (auto mapped = MappedSource::map (f)) return make (std::move (mapped), kind);
        return make (openFile (f), kind);
    };

    // A WAV, AIFF, FLAC or Ogg file named .mp3 (renamed by hand, or by a download) is
    // read as what its first bytes say: the MP3 reader finds false frames in such bytes
    // and plays noise (0195, layer 6).
    if (named ({ ".mp3" }))
    {
        unsigned char head[4] {};
        if (auto in = openFile (f); in != nullptr && in->total >= 12 && in->readAt (0, head, 4) == 4)
        {
            const auto starts = [&head] (const char* magic) { return std::memcmp (head, magic, 4) == 0; };
            std::unique_ptr<Reader> r;
            if (starts ("RIFF") || starts ("RF64")) r = wavOrAiff (wavKind);
            else if (starts ("FORM")) r = wavOrAiff (aiffKind);
            else if (starts ("fLaC")) r = openFlac (f);
            else if (starts ("OggS") && (r = openOgg (f)) == nullptr) r = openOpus (f);
            if (r != nullptr) return r;
        }
    }

    std::unique_ptr<Reader> r;
    const auto tried = [&r] (std::unique_ptr<Reader> got) { r = std::move (got); return r != nullptr; };
    if (named ({ ".wav", ".bwf" }) && tried (wavOrAiff (wavKind))) return r;
    if (named ({ ".aiff", ".aif" }) && tried (wavOrAiff (aiffKind))) return r;
    if (named ({ ".flac" }) && tried (openFlac (f))) return r;
    if (named ({ ".ogg" }) && tried (openOgg (f))) return r;
    if (named ({ ".opus" }) && tried (openOpus (f))) return r;
   #if defined (__APPLE__)
    // The Mac's own decoder before Kalibre's MP3 reader; elsewhere after it.
    if (tried (bySystem())) return r;
    if (named ({ ".mp3" }) && tried (openMp3 (f))) return r;
   #else
    if (named ({ ".mp3" }) && tried (openMp3 (f))) return r;
    if (tried (bySystem())) return r;
   #endif
    return nullptr;
}

std::vector<String> Reader::allExtensions()
{
    std::vector<String> all { ".wav", ".bwf", ".aiff", ".aif", ".flac", ".ogg", ".opus" };
    const auto& system = systemExtensions();
   #if defined (__APPLE__)
    all.insert (all.end(), system.begin(), system.end());
    all.push_back (".mp3");
   #else
    all.push_back (".mp3");
    all.insert (all.end(), system.begin(), system.end());
   #endif
    return all;
}

std::unique_ptr<Reader> Reader::make (std::unique_ptr<Source> in, int kinds)
{
    if (in == nullptr) return nullptr;
    auto r = makeFrom (std::move (in), kinds);
    if (r != nullptr && r->source->mapped() != nullptr)
    {
        r->mappedBytes = r->source->mapped();   // asked once, not on every read
        r->mappedSize = r->source->total;
    }
    return r;
}

std::unique_ptr<Reader> Reader::makeFrom (std::unique_ptr<Source> in, int kinds)
{
    for (const int kind : { wavKind, aiffKind })
    {
        if ((kinds & kind) == 0) continue;
        auto layout = kind == wavKind ? readWav (*in) : readAiff (*in);
        if (! layout.readable()) continue;
        std::unique_ptr<Reader> r (new Reader());
        r->formatName = kind == wavKind ? "WAV file" : "AIFF file";
        r->isAiff = kind == aiffKind;
        r->sampleRate = layout.sampleRate;
        r->numChannels = layout.numChannels;
        r->bitsPerSample = layout.bitsPerSample;
        r->lengthInSamples = layout.lengthInSamples;
        r->usesFloatingPointData = layout.floating;
        r->metadata = std::move (layout.metadata);
        r->dataStart = layout.dataStart;
        r->bytesPerFrame = layout.bytesPerFrame;
        r->littleEndian = layout.littleEndian;
        r->source = std::move (in);
        return r;
    }
    return nullptr;
}

//==============================================================================
// Reading samples

namespace
{
constexpr float wholeToFloat = 1.0f / 2147483648.0f;   // a 32-bit whole number's full scale, 2^31

// Channels asked for that the file hasn't: silence, or with copies a copy of the last
// channel read (the last non-null one from numSource - 1 down to 1, else the first).
template <typename Sample>
void fillLeftovers (Sample* const* dest, int numSource, int numDest, size_t numSamples, bool copies)
{
    if (numSource >= numDest) return;
    Sample* last = nullptr;
    if (copies)
    {
        last = dest[0];
        for (int i = numSource; --i > 0;)
            if (dest[i] != nullptr)
            {
                last = dest[i];
                break;
            }
        if (last == nullptr) return;
    }
    for (int i = numSource; i < numDest; ++i)
    {
        if (dest[i] == nullptr) continue;
        if (copies) std::memcpy (dest[i], last, sizeof (Sample) * numSamples);
        else std::fill (dest[i], dest[i] + numSamples, Sample {});
    }
}

int sourceChannels (unsigned int n) { return (int) std::min<unsigned int> (n, (unsigned int) std::numeric_limits<int>::max()); }

// The lowest and highest of a run of samples: the first starts the range, then each in
// turn (so a NaN lands as it would in order), the highest never below the lowest.
struct Range
{
    float lo = 0, hi = 0;
    void take (float v) { lo = std::min (lo, v); hi = std::max (hi, v); }
    Reader::Levels levels() const { return { lo, std::max (lo, hi) }; }
};

void combine (Reader::Levels& into, const Reader::Levels& block, bool first)
{
    into = first ? block : Reader::Levels { std::min (into.lowest, block.lowest), std::max (into.highest, block.highest) };
}

float floatFromBits (uint32_t bits)
{
    float f;
    std::memcpy (&f, &bits, 4);
    return f;
}
} // namespace

const unsigned char* Reader::framesAt (long long sample, int frames, std::vector<unsigned char>& into)
{
    const long long at = dataStart + sample * bytesPerFrame;
    const long long size = (long long) frames * bytesPerFrame;
    if (mappedBytes != nullptr && at >= 0 && at + size <= mappedSize) return mappedBytes + at;
    into.resize ((size_t) size);
    source->setPosition (at);
    const int got = std::max (0, source->read (into.data(), (int) size));
    std::fill (into.begin() + std::min<long long> (got, size), into.end(), (unsigned char) 0);
    return into.data();
}

void Reader::readMaxLevels (long long start, long long numSamples, Levels* results, int channels)
{
    for (int i = 0; i < channels; ++i) results[i] = {};
    if (numSamples <= 0 || channels <= 0) return;
    constexpr int blockFrames = 4096;

    if (channels > (int) numChannels || codec != nullptr)
    {
        // More channels than the file has, or a decoder's: read as floats, a block at a time.
        std::vector<float> floats ((size_t) channels * blockFrames);
        std::vector<float*> dest ((size_t) channels);
        for (int c = 0; c < channels; ++c) dest[(size_t) c] = floats.data() + (size_t) c * blockFrames;
        for (bool first = true; numSamples > 0; first = false)
        {
            const int n = (int) std::min<long long> (numSamples, blockFrames);
            if (! read (dest.data(), channels, start, n)) break;
            for (int c = 0; c < channels; ++c)
            {
                const float* d = dest[(size_t) c];
                Range range { d[0], d[0] };
                for (int i = 1; i < n; ++i) range.take (d[i]);
                combine (results[c], range.levels(), first);
            }
            numSamples -= n;
            start += n;
        }
        return;
    }

    if (usesFloatingPointData)
    {
        // Floats from the bytes, a block at a time, each block in order: the silence
        // before the file, the file's samples, the silence after (one 0 for each, as
        // more change nothing).
        const int bytesPerSample = (int) bitsPerSample / 8;
        withDecoder ([&] (auto decode)
        {
            for (bool first = true; numSamples > 0; first = false)
            {
                const int n = (int) std::min<long long> (numSamples, blockFrames);
                const long long end = start + n;
                const long long from = std::clamp (start, 0LL, lengthInSamples), to = std::clamp (end, 0LL, lengthInSamples);
                const unsigned char* bytes = to > from ? framesAt (from, (int) (to - from), scratch) : nullptr;
                for (int c = 0; c < channels; ++c)
                {
                    const auto sampleAt = [&] (long long at)
                    {
                        return floatFromBits ((uint32_t) decode (bytes + (at - from) * bytesPerFrame + c * bytesPerSample));
                    };
                    const float firstValue = start < from || to <= start ? 0.0f : sampleAt (start);
                    Range range { firstValue, firstValue };
                    if (start + 1 < from) range.take (0.0f);
                    for (long long at = std::max (from, start + 1); at < to; ++at) range.take (sampleAt (at));
                    if (std::max (to, start + 1) < end) range.take (0.0f);
                    combine (results[c], range.levels(), first);
                }
                numSamples -= n;
                start = end;
            }
        });
        return;
    }

    // Whole numbers: the lowest and highest found as they are, then made floats. Any of
    // the stretch outside the file is silence, a 0. Room on the stack for the usual few
    // channels, so a waveform's many calls allocate nothing.
    const long long from = std::max (0LL, start), to = std::min (lengthInSamples, start + numSamples);
    const bool silenceToo = from > start || to < start + numSamples;
    constexpr int onStack = 16;
    int32_t loRoom[onStack], hiRoom[onStack];
    std::vector<int32_t> loMore, hiMore;
    if (channels > onStack)
    {
        loMore.resize ((size_t) channels);
        hiMore.resize ((size_t) channels);
    }
    int32_t* lo = channels > onStack ? loMore.data() : loRoom;
    int32_t* hi = channels > onStack ? hiMore.data() : hiRoom;
    std::fill (lo, lo + channels, silenceToo ? 0 : std::numeric_limits<int32_t>::max());
    std::fill (hi, hi + channels, silenceToo ? 0 : std::numeric_limits<int32_t>::min());
    const int bytesPerSample = (int) bitsPerSample / 8;
    withDecoder ([&] (auto decode)
    {
        for (long long at = from; at < to;)
        {
            const int frames = (int) std::min<long long> (to - at, isMapped() ? 65536 : blockFrames);
            const unsigned char* bytes = framesAt (at, frames, scratch);
            for (int c = 0; c < channels; ++c)
            {
                const unsigned char* p = bytes + c * bytesPerSample;
                int32_t l = lo[c], h = hi[c];
                for (int i = 0; i < frames; ++i, p += bytesPerFrame)
                {
                    const int32_t v = decode (p);
                    l = std::min (l, v);
                    h = std::max (h, v);
                }
                lo[c] = l;
                hi[c] = h;
            }
            at += frames;
        }
    });
    constexpr float fullScale = (float) std::numeric_limits<int>::max();   // 2^31 as a float
    for (int c = 0; c < channels; ++c)
    {
        const float l = (float) lo[c] / fullScale, h = (float) hi[c] / fullScale;
        results[c] = { l, std::max (l, h) };
    }
}

bool Reader::readDecoded (float* const* dest, int numDestChannels, long long startSample, int numSamples, bool fillLeftover)
{
    // The decoder writes whole numbers (or a float's bits) into the destination itself;
    // they're made floats in place after.
    const auto ints = reinterpret_cast<int* const*> (dest);
    const auto total = (size_t) std::max (0, numSamples);
    int offset = 0;
    if (startSample < 0)
    {
        const auto silence = (int) std::min (-startSample, (long long) numSamples);
        for (int i = 0; i < numDestChannels; ++i)
            if (ints[i] != nullptr) std::fill (ints[i], ints[i] + silence, 0);
        offset = silence;
        numSamples -= silence;
        startSample = 0;
    }

    if (numSamples > 0)
    {
        const int numSource = sourceChannels (numChannels);
        if (! codec->readSamples (ints, std::min (numSource, numDestChannels), offset, startSample, numSamples)) return false;
        fillLeftovers (ints, numSource, numDestChannels, total, fillLeftover);
    }

    if (! usesFloatingPointData)
        for (int i = 0; i < numDestChannels; ++i)
            if (auto* d = dest[i])
                for (size_t k = 0; k < total; ++k)
                {
                    int v;   // the same memory, read as a whole number and written as a float
                    std::memcpy (&v, d + k, 4);
                    d[k] = (float) v * wholeToFloat;
                }
    return true;
}

bool Reader::read (float* const* dest, int numDestChannels, long long startSample, int numSamples, bool fillLeftover)
{
    if (numDestChannels <= 0) return false;
    if (codec != nullptr) return readDecoded (dest, numDestChannels, startSample, numSamples, fillLeftover);
    const auto total = numSamples;
    int offset = 0;
    if (startSample < 0)
    {
        const auto silence = (int) std::min (-startSample, (long long) numSamples);
        for (int i = 0; i < numDestChannels; ++i)
            if (dest[i] != nullptr) std::fill (dest[i], dest[i] + silence, 0.0f);
        offset = silence;
        numSamples -= silence;
        startSample = 0;
    }
    if (numSamples <= 0) return true;

    const int numSource = sourceChannels (numChannels);
    const int numRead = std::min (numSource, numDestChannels);

    // Past the end: silence.
    int toRead = numSamples;
    if (lengthInSamples - startSample < toRead)
    {
        for (int i = 0; i < numRead; ++i)
            if (dest[i] != nullptr) std::fill (dest[i] + offset, dest[i] + offset + numSamples, 0.0f);
        toRead = (int) (lengthInSamples - startSample);
    }

    const int bytesPerSample = (int) bitsPerSample / 8;
    while (toRead > 0)
    {
        // A mapped file in one go; otherwise a block at a time.
        const int frames = isMapped() ? toRead : std::min (4096, toRead);
        const unsigned char* bytes = framesAt (startSample, frames, scratch);
        withDecoder ([&] (auto decode)
        {
            for (int c = 0; c < numRead; ++c)
            {
                float* out = dest[c];
                if (out == nullptr) continue;
                out += offset;
                const unsigned char* p = bytes + c * bytesPerSample;
                if (usesFloatingPointData)
                    for (int i = 0; i < frames; ++i, p += bytesPerFrame)
                    {
                        const auto bits = (uint32_t) decode (p);   // the bits as they are, a NaN's too
                        std::memcpy (out + i, &bits, 4);
                    }
                else
                    for (int i = 0; i < frames; ++i, p += bytesPerFrame)
                        out[i] = (float) decode (p) * wholeToFloat;
            }
        });
        offset += frames;
        startSample += frames;
        toRead -= frames;
    }

    fillLeftovers (dest, numSource, numDestChannels, (size_t) total, fillLeftover);
    return true;
}

//==============================================================================
// Where a writer's bytes go (Writer::Sink, AudioSource.h)

namespace
{
struct MemorySink final : Writer::Sink
{
    explicit MemorySink (std::string& b) : bytes (b) { bytes.clear(); }

    bool writeAt (long long at, const void* data, size_t n) override
    {
        if (bytes.size() < (size_t) at + n) bytes.resize ((size_t) at + n);
        std::memcpy (bytes.data() + at, data, n);
        return true;
    }

    std::string& bytes;
};

struct FileSink final : Writer::Sink
{
    explicit FileSink (std::FILE* f) : file (f) {}
    ~FileSink() override { std::fclose (file); }

    bool writeAt (long long at, const void* data, size_t n) override
    {
        if (at != filePlace)
        {
           #ifdef _WIN32
            if (_fseeki64 (file, at, SEEK_SET) != 0) return false;
           #else
            if (fseeko (file, (off_t) at, SEEK_SET) != 0) return false;
           #endif
            filePlace = at;
        }
        const auto written = std::fwrite (data, 1, n, file);
        filePlace += (long long) written;
        return written == n;
    }

    bool flush() override { return std::fflush (file) == 0; }

    std::FILE* file;
    long long filePlace = 0;
};

// A new file in place of what was there.
std::unique_ptr<Writer::Sink> createFile (const File& f)
{
   #ifdef _WIN32
    auto* file = _wfopen (f.toPath().c_str(), L"w+b");
   #else
    auto* file = std::fopen (f.toPath().c_str(), "w+b");
   #endif
    if (file == nullptr) return nullptr;
    return std::make_unique<FileSink> (file);
}

std::unique_ptr<Writer::Sink> memorySink (std::string& bytes) { return std::make_unique<MemorySink> (bytes); }

//==============================================================================
// The tag chunks a writer puts in, each built from the metadata; empty for one not wanted

// A chunk's bytes, built one number after another.
struct Bytes
{
    std::string b;
    void intLE (int v)   { for (int i = 0; i < 32; i += 8) b += (char) ((uint32_t) v >> i); }
    void intBE (int v)   { for (int i = 24; i >= 0; i -= 8) b += (char) ((uint32_t) v >> i); }
    void shortLE (int v) { b += (char) v; b += (char) (v >> 8); }
    void shortBE (int v) { b += (char) (v >> 8); b += (char) v; }
    void text (const std::string& t, size_t n) { b.append (t.c_str(), n); }
    void padToEven()     { if ((b.size() & 1) != 0) b += '\0'; }
};

size_t roundUp4 (size_t n) { return (n + 3) & ~(size_t) 3; }
bool has (const Metadata& m, const char* key) { return m.find (key) != m.end(); }
int intOf (const Metadata& m, const String& key, const char* fallback) { return valueOf (m, key, fallback).getIntValue(); }
size_t lengthToZero (const std::string& s) { return std::strlen (s.c_str()); }

// Text into a fixed field: whole UTF-8 characters while they and a closing zero fit in
// `room` bytes, then the zero.
void putText (std::string& block, size_t at, const String& text, size_t room)
{
    const auto& t = text.toStdString();
    size_t used = 0;
    for (size_t i = 0; i < t.size() && t[i] != 0;)
    {
        const auto lead = (unsigned char) t[i];
        const size_t length = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
        if (used + length > room - 1) break;
        for (size_t k = 0; k < length && i + k < t.size(); ++k) block[at + used + k] = t[i + k];
        used += length;
        i += length;
    }
    if (at + used < block.size()) block[at + used] = 0;
}

void putLE32 (std::string& b, size_t at, uint32_t v) { for (size_t i = 0; i < 4; ++i) b[at + i] = (char) (v >> (i * 8)); }
void putLE16 (std::string& b, size_t at, uint16_t v) { b[at] = (char) v; b[at + 1] = (char) (v >> 8); }
void putBE16 (std::string& b, size_t at, uint16_t v) { b[at] = (char) (v >> 8); b[at + 1] = (char) v; }

// Broadcast WAV's fields, the coding history after them; only when the description,
// originator, date, time, history or time reference has something (the originator's
// reference alone doesn't make one).
std::string bextFrom (const Metadata& m)
{
    const auto history = valueOf (m, "bwav coding history");
    std::string b (roundUp4 (603 + (size_t) history.getNumBytesAsUTF8()), '\0');
    putText (b, 0, valueOf (m, "bwav description"), 257);
    putText (b, 256, valueOf (m, "bwav originator"), 33);
    putText (b, 288, valueOf (m, "bwav originator ref"), 33);
    putText (b, 320, valueOf (m, "bwav origination date"), 11);
    putText (b, 330, valueOf (m, "bwav origination time"), 9);
    const auto time = valueOf (m, "bwav time reference").getLargeIntValue();
    putLE32 (b, 338, (uint32_t) (time & 0xffffffff));
    putLE32 (b, 342, (uint32_t) (time >> 32));
    putText (b, 602, history, 0x7fffffff);
    const bool any = b[0] != 0 || b[256] != 0 || b[320] != 0 || b[330] != 0 || b[602] != 0 || time != 0;
    return any ? b : std::string();
}

// The EBU's axml holding the ISRC (its namespace's address begins with a space, as files
// written before have it), then as many zeroes again: room to grow.
std::string axmlFrom (const Metadata& m)
{
    const auto isrc = valueOf (m, "international standard recording code", valueOf (m, "ISRC"));
    if (isrc.isEmpty()) return {};
    std::string x = "<ebucore:ebuCoreMain xmlns:dc=\" http://purl.org/dc/elements/1.1/\" "
                    "xmlns:ebucore=\"urn:ebu:metadata-schema:ebuCore_2012\">"
                    "<ebucore:coreMetadata>"
                    "<ebucore:identifier typeLabel=\"GUID\" "
                    "typeDefinition=\"Globally Unique Identifier\" "
                    "formatLabel=\"ISRC\" "
                    "formatDefinition=\"International Standard Recording Code\" "
                    "formatLink=\"http://www.ebu.ch/metadata/cs/ebu_IdentifierTypeCodeCS.xml#3.7\">"
                    "<dc:identifier>ISRC:" + isrc.toStdString() + "</dc:identifier>"
                    "</ebucore:identifier>"
                    "</ebucore:coreMetadata>"
                    "</ebucore:ebuCoreMain>";
    x.append (x.size(), '\0');
    return x;
}

// iXML: the ASWG tags in their names' order inside BWFXML, its IXML_VERSION 3.01 unless
// given, then as many zeroes again (0199 layer 7, piece 8, step d).
std::string ixmlFrom (const Metadata& m)
{
    std::unique_ptr<XmlElement> aswg;
    for (const auto& [key, value] : m)
    {
        if (aswgKeys().count (key.toStdString()) == 0) continue;
        if (aswg == nullptr) aswg = std::make_unique<XmlElement> ("ASWG");
        auto* tag = new XmlElement (key);
        tag->addTextElement (value);
        aswg->addChildElement (tag);
    }
    if (aswg == nullptr) return {};
    XmlElement xml ("BWFXML");
    auto* version = new XmlElement ("IXML_VERSION");
    version->addTextElement (valueOf (m, "IXML_VERSION", "3.01"));
    xml.addChildElement (version);
    xml.addChildElement (aswg.release());
    std::string x;
    xml.writeTo (x);
    x.append (x.size(), '\0');
    return x;
}

// The sampler chunk, always written once there are tags: up to 64 loops.
std::string smplFrom (const Metadata& m)
{
    const auto loops = std::min (64, intOf (m, "NumSampleLoops", "0"));
    std::string b (roundUp4 (60 + (size_t) std::max (0, loops - 1) * 24), '\0');
    const char* const fields[] = { "Manufacturer", "Product", "SamplePeriod", "MidiUnityNote", "MidiPitchFraction", "SmpteFormat", "SmpteOffset" };
    const char* const fallbacks[] = { "0", "0", "0", "60", "0", "0", "0" };
    for (size_t i = 0; i < 7; ++i) putLE32 (b, i * 4, (uint32_t) intOf (m, fields[i], fallbacks[i]));
    putLE32 (b, 28, (uint32_t) loops);
    putLE32 (b, 32, (uint32_t) intOf (m, "SamplerData", "0"));
    const char* const loopFields[] = { "Identifier", "Type", "Start", "End", "Fraction", "PlayCount" };
    for (int i = 0; i < loops; ++i)
        for (size_t k = 0; k < 6; ++k)
            putLE32 (b, 36 + (size_t) i * 24 + k * 4, (uint32_t) intOf (m, "Loop" + String (i) + loopFields[k], "0"));
    return b;
}

// The instrument chunk, when a key range is given: seven bytes and a zero.
std::string instFrom (const Metadata& m)
{
    if (! has (m, "LowNote") || ! has (m, "HighNote")) return {};
    std::string b (8, '\0');
    const char* const fields[] = { "MidiUnityNote", "Detune", "Gain", "LowNote", "HighNote", "LowVelocity", "HighVelocity" };
    const char* const fallbacks[] = { "60", "0", "0", "0", "127", "1", "127" };
    for (size_t i = 0; i < 7; ++i) b[i] = (char) (signed char) intOf (m, fields[i], fallbacks[i]);
    return b;
}

// Cue points; one without an order comes after the highest so far.
std::string cueFrom (const Metadata& m)
{
    const int cues = intOf (m, "NumCuePoints", "0");
    if (cues <= 0) return {};
    std::string b (roundUp4 (28 + (size_t) (cues - 1) * 24), '\0');
    putLE32 (b, 0, (uint32_t) cues);
    int nextOrder = 0;
    for (int i = 0; i < cues; ++i)
    {
        const auto prefix = "Cue" + String (i);
        const auto at = 4 + (size_t) i * 24;
        const auto order = valueOf (m, prefix + "Order", String (nextOrder)).getIntValue();
        nextOrder = std::max (nextOrder, order) + 1;
        putLE32 (b, at, (uint32_t) intOf (m, prefix + "Identifier", "0"));
        putLE32 (b, at + 4, (uint32_t) order);
        putLE32 (b, at + 8, (uint32_t) intOf (m, prefix + "ChunkID", "1635017060"));   // "data"
        putLE32 (b, at + 12, (uint32_t) intOf (m, prefix + "ChunkStart", "0"));
        putLE32 (b, at + 16, (uint32_t) intOf (m, prefix + "BlockStart", "0"));
        putLE32 (b, at + 20, (uint32_t) intOf (m, prefix + "Offset", "0"));
    }
    return b;
}

// LIST adtl: the labels, then the notes, then the regions; a text not given is its own name.
std::string adtlFrom (const Metadata& m)
{
    const int labels = intOf (m, "NumCueLabels", "0"), notes = intOf (m, "NumCueNotes", "0"), regions = intOf (m, "NumCueRegions", "0");
    if (labels + notes + regions <= 0) return {};
    Bytes out;
    out.intLE (chunk ("adtl"));
    const auto textOf = [&m] (const String& prefix) { return valueOf (m, prefix + "Text", prefix).toStdString(); };
    const auto labelOrNote = [&] (const String& prefix, const char* type)
    {
        const auto text = textOf (prefix);
        const int length = (int) lengthToZero (text) + 1;
        out.intLE (chunk (type));
        out.intLE (4 + length + (length & 1));
        out.intLE (intOf (m, prefix + "Identifier", "0"));
        out.text (text, (size_t) length);
        out.padToEven();
    };
    for (int i = 0; i < labels; ++i) labelOrNote ("CueLabel" + String (i), "labl");
    for (int i = 0; i < notes; ++i) labelOrNote ("CueNote" + String (i), "note");
    for (int i = 0; i < regions; ++i)
    {
        const auto prefix = "CueRegion" + String (i);
        const auto text = textOf (prefix);
        const int length = (int) lengthToZero (text) + 1;
        out.intLE (chunk ("ltxt"));
        out.intLE (length + 20 + (length & 1));
        for (const char* field : { "Identifier", "SampleLength", "Purpose" }) out.intLE (intOf (m, prefix + field, "0"));
        for (const char* field : { "Country", "Language", "Dialect", "CodePage" }) out.shortLE (intOf (m, prefix + field, "0"));
        out.text (text, (size_t) length);
        out.padToEven();
    }
    return out.b;
}

// LIST INFO: each RIFF INFO tag given, in the list's order.
std::string infoFrom (const Metadata& m)
{
    Bytes out;
    out.intLE (chunk ("INFO"));
    bool any = false;
    for (const char* type : riffInfoTypes)
    {
        const auto value = valueOf (m, type);
        if (value.isEmpty()) continue;
        const auto& text = value.toStdString();
        const int length = (int) lengthToZero (text) + 1;
        out.intLE (chunk (type));
        out.intLE (length + (length & 1));
        out.text (text, (size_t) length);
        out.padToEven();
        any = true;
    }
    return any ? out.b : std::string();
}

// ACID's chunk, when a flag, root note, beat count or metre is given (a tempo alone isn't enough).
std::string acidFrom (const Metadata& m)
{
    const auto number = [&m] (const char* name) { return valueOf (m, name).getIntValue(); };
    const auto flag = [&number] (const char* name, uint32_t bit) { return number (name) != 0 ? bit : 0u; };
    const uint32_t flags = flag ("acid one shot", 0x01) | flag ("acid root set", 0x02) | flag ("acid stretch", 0x04)
                         | flag ("acid disk based", 0x08) | flag ("acidizer flag", 0x10);
    const auto root = number ("acid root set") != 0 ? (uint16_t) number ("acid root note") : (uint16_t) 0;
    const auto beats = (uint32_t) number ("acid beats");
    const auto denominator = (uint16_t) number ("acid denominator");
    const auto numerator = (uint16_t) number ("acid numerator");
    const float tempo = has (m, "acid tempo") ? valueOf (m, "acid tempo").getFloatValue() : 0.0f;
    if (flags == 0 && root == 0 && beats == 0 && denominator == 0 && numerator == 0) return {};
    std::string b (24, '\0');
    putLE32 (b, 0, flags);
    putLE16 (b, 4, root);
    putLE32 (b, 12, beats);
    putLE16 (b, 16, denominator);
    putLE16 (b, 18, numerator);
    uint32_t tempoBits;
    std::memcpy (&tempoBits, &tempo, 4);
    putLE32 (b, 20, tempoBits);
    return b;
}

// Tracktion's loop info: its text, a zero, padded to even.
std::string trknFrom (const Metadata& m)
{
    const auto info = valueOf (m, "tracktion loop info");
    if (info.isEmpty()) return {};
    std::string b (info.toStdString().c_str());
    b += '\0';
    if ((b.size() & 1) != 0) b += '\0';
    return b;
}

// An AIFF's markers, each with its label's text (found by identifier). Zero is a WAV
// cue's identifier but not an AIFF's: if any cue has it, every identifier is one more.
std::string markFrom (const Metadata& m)
{
    const int cues = intOf (m, "NumCuePoints", "0");
    if (cues <= 0) return {};
    const int labels = intOf (m, "NumCueLabels", "0");
    const bool zeroIds = std::any_of (m.begin(), m.end(), [] (const auto& tag)
    {
        const auto& [key, value] = tag;
        return key.startsWith ("Cue") && ! key.startsWith ("CueNote") && key.contains ("Identifier") && value.getIntValue() == 0;
    });
    const int idShift = zeroIds ? 1 : 0;
    Bytes out;
    out.shortBE (cues);
    for (int i = 0; i < cues; ++i)
    {
        const auto prefix = "Cue" + String (i);
        const int id = idShift + intOf (m, prefix + "Identifier", "1");
        auto label = "CueLabel" + String (i);
        for (int l = 0; l < labels; ++l)
        {
            const auto labelPrefix = "CueLabel" + String (l);
            if (idShift + intOf (m, labelPrefix + "Identifier", "1") == id)
            {
                label = valueOf (m, labelPrefix + "Text", label);
                break;
            }
        }
        out.shortBE (id);
        out.intBE (intOf (m, prefix + "Offset", "0"));
        const auto& text = label.toStdString();
        const auto length = std::min<size_t> (254, lengthToZero (text));
        out.b += (char) (length + 1);   // counted, with its zero
        out.text (text, length);
        out.b += '\0';
        out.padToEven();
    }
    return out.b;
}

// An AIFF's comments: the cue notes.
std::string comtFrom (const Metadata& m)
{
    const int notes = intOf (m, "NumCueNotes", "0");
    if (notes <= 0) return {};
    Bytes out;
    out.shortBE (notes);
    for (int i = 0; i < notes; ++i)
    {
        const auto prefix = "CueNote" + String (i);
        out.intBE (intOf (m, prefix + "TimeStamp", "0"));
        out.shortBE (intOf (m, prefix + "Identifier", "0"));
        const auto text = valueOf (m, prefix + "Text").toStdString();
        const auto length = std::min<size_t> (lengthToZero (text), 65534);
        out.shortBE ((int) length + 1);
        out.text (text, length);
        out.b += '\0';
        out.padToEven();
    }
    return out.b;
}

// An AIFF's instrument, when a unity note is given: six bytes, the gain, two loops.
std::string aiffInstFrom (const Metadata& m)
{
    if (! has (m, "MidiUnityNote")) return {};
    std::string b (20, '\0');
    const char* const bytes[] = { "MidiUnityNote", "Detune", "LowNote", "HighNote", "LowVelocity", "HighVelocity" };
    const char* const fallbacks[] = { "60", "0", "0", "127", "1", "127" };
    for (size_t i = 0; i < 6; ++i) b[i] = (char) (signed char) intOf (m, bytes[i], fallbacks[i]);
    const char* const words[] = { "Gain", "Loop0Type", "Loop0StartIdentifier", "Loop0EndIdentifier",
                                  "Loop1Type", "Loop1StartIdentifier", "Loop1EndIdentifier" };
    for (size_t i = 0; i < 7; ++i) putBE16 (b, 6 + i * 2, (uint16_t) intOf (m, words[i], "0"));
    return b;
}

// The speakers of each channel count's usual layout: none for mono, stereo and more than
// eight; otherwise L R C, quad, 5.0, 5.1, 7.0 SDDS, 7.1 SDDS.
int wavChannelMask (int channels)
{
    switch (channels)
    {
        case 3: return 0x07;
        case 4: return 0x33;
        case 5: return 0x37;
        case 6: return 0x3f;
        case 7: return 0xf7;
        case 8: return 0xff;
        default: return 0;
    }
}

// A sample rate as an AIFF's 80-bit float: 2^30 and over as 2^30, 1 and under as 0.5
// (a rate in between is cut to a whole number first).
std::array<unsigned char, 10> extendedRate (double rate)
{
    std::array<unsigned char, 10> r {};
    if (rate <= 1)
    {
        r[0] = 0x3f;
        r[1] = 0xff;
        r[2] = 0x80;
        return r;
    }
    r[0] = 0x40;
    if (rate >= (double) 0x40000000)
    {
        r[1] = 0x1d;
        return r;
    }
    const auto whole = (uint32_t) (int) rate;
    const int lead = std::countl_zero (whole);
    const uint32_t mantissa = whole << lead;
    r[1] = (unsigned char) (30 - lead);
    for (size_t i = 0; i < 4; ++i) r[2 + i] = (unsigned char) (mantissa >> (24 - 8 * i));
    return r;
}
} // namespace

//==============================================================================
// The writer

Writer::Writer() = default;

Writer::~Writer()
{
    finish();   // then the sink closes the file
}

bool Writer::finish()
{
    if (! finished)
    {
        finished = true;
        if (encoder != nullptr)
        {
            failed = ! encoder->flush() || failed;
            encoder.reset();   // finishes its file
        }
        else if (sink != nullptr)
        {
            if (isAiff && (bytesWritten & 1) != 0) sink->writeByte (0);
            writeHeader();
        }
        if (sink != nullptr) failed = ! sink->flush() || sink->refused || failed;
    }
    return ! failed;
}

std::unique_ptr<Writer> Writer::wav (const File& f, const WriterOptions& o)                    { return make (createFile (f), o, false); }
std::unique_ptr<Writer> Writer::aiff (const File& f, const WriterOptions& o)                   { return make (createFile (f), o, true); }
std::unique_ptr<Writer> Writer::wavInMemory (std::string& bytes, const WriterOptions& o)       { return make (memorySink (bytes), o, false); }
std::unique_ptr<Writer> Writer::aiffInMemory (std::string& bytes, const WriterOptions& o)      { return make (memorySink (bytes), o, true); }
std::unique_ptr<Writer> Writer::flac (const File& f, const WriterOptions& o)                   { return makeFlac (createFile (f), o); }
std::unique_ptr<Writer> Writer::flacInMemory (std::string& bytes, const WriterOptions& o)      { return makeFlac (memorySink (bytes), o); }
std::unique_ptr<Writer> Writer::oggVorbis (const File& f, const WriterOptions& o)              { return makeEncoded (createFile (f), o, false); }
std::unique_ptr<Writer> Writer::oggVorbisInMemory (std::string& bytes, const WriterOptions& o) { return makeEncoded (memorySink (bytes), o, false); }
std::unique_ptr<Writer> Writer::opus (const File& f, const WriterOptions& o)                   { return makeEncoded (createFile (f), o, true); }
std::unique_ptr<Writer> Writer::opusInMemory (std::string& bytes, const WriterOptions& o)      { return makeEncoded (memorySink (bytes), o, true); }

std::unique_ptr<Writer> Writer::makeFlac (std::unique_ptr<Sink> sink, const WriterOptions& o)
{
    // 16 or 24 bits, and an encoder that starts. The encoder is made first, so a writer
    // refused leaves nothing in the sink (a Writer let go without one would write a WAV
    // header as it closed).
    if (sink == nullptr || (o.bitsPerSample != 16 && o.bitsPerSample != 24)) return nullptr;
    auto encoder = makeFlacEncoder (*sink, o);
    if (encoder == nullptr) return nullptr;
    std::unique_ptr<Writer> w (new Writer());
    w->sink = std::move (sink);
    w->encoder = std::move (encoder);
    w->numChannels = (unsigned int) std::max (0, o.numChannels);
    w->bitsPerSample = (unsigned int) o.bitsPerSample;
    w->sampleRate = o.sampleRate;
    return w;
}

std::unique_ptr<Writer> Writer::makeEncoded (std::unique_ptr<Sink> sink, const WriterOptions& o, bool asOpus)
{
    // Whatever the encoder takes; whole numbers in. The encoder first, as makeFlac's.
    if (sink == nullptr) return nullptr;
    auto encoder = asOpus ? makeOpusEncoder (*sink, o) : makeOggVorbisEncoder (*sink, o);
    if (encoder == nullptr) return nullptr;
    std::unique_ptr<Writer> w (new Writer());
    w->sink = std::move (sink);
    w->encoder = std::move (encoder);
    w->numChannels = (unsigned int) std::max (0, o.numChannels);
    w->bitsPerSample = (unsigned int) std::max (0, o.bitsPerSample);
    w->sampleRate = o.sampleRate;
    return w;
}

std::unique_ptr<Writer> Writer::fromEncoder (std::unique_ptr<Encoder> e, int channels, int bits, double rate, bool floatingPoint)
{
    if (e == nullptr) return nullptr;
    std::unique_ptr<Writer> w (new Writer());
    w->encoder = std::move (e);
    w->numChannels = (unsigned int) std::max (0, channels);
    w->bitsPerSample = (unsigned int) bits;
    w->sampleRate = rate;
    w->floating = floatingPoint;
    return w;
}

namespace
{
// A chunk of an AIFF, whole: its name, its length, and what's in it, padded to an even length.
std::string aiffChunk (const char* name, const std::string& in)
{
    std::string c (name, 4);
    for (const int shift : { 24, 16, 8, 0 }) c += (char) ((in.size() >> shift) & 0xff);
    c += in;
    if ((in.size() & 1) != 0) c += '\0';
    return c;
}
} // namespace

std::unique_ptr<Writer> Writer::make (std::unique_ptr<Sink> sink, const WriterOptions& o, bool aiff)
{
    // Refused: no sink; a depth not written (AIFF has no 32-bit); no channels, or more
    // than a header holds; a WAV's frame or second too many bytes for its header.
    if (sink == nullptr) return nullptr;
    const int bits = o.bitsPerSample;
    if (bits != 8 && bits != 16 && bits != 24 && (bits != 32 || aiff)) return nullptr;
    if (o.numChannels <= 0 || o.numChannels > 65535) return nullptr;
    const auto bytesPerFrame = (long long) o.numChannels * bits / 8;
    if (! aiff && (bytesPerFrame > 65535 || (double) bytesPerFrame * o.sampleRate > 4294967295.0)) return nullptr;

    std::unique_ptr<Writer> w (new Writer());
    w->sink = std::move (sink);
    w->isAiff = aiff;
    w->numChannels = (unsigned int) o.numChannels;
    w->bitsPerSample = (unsigned int) bits;
    w->sampleRate = o.sampleRate;
    w->floating = ! aiff && bits == 32 && o.sampleFormat != WriterOptions::SampleFormat::integral;
    if (! aiff) w->channelMask = wavChannelMask (o.numChannels);

    if (const auto& m = o.metadata; ! m.empty())
    {
        if (aiff)
        {
            w->mark = markFrom (m);
            w->comt = comtFrom (m);
            w->inst = aiffInstFrom (m);
            for (const char* name : { "NAME", "AUTH", "ANNO" })
                if (const auto text = valueOf (m, name); text.isNotEmpty()) w->words += aiffChunk (name, text.toStdString());
        }
        else
        {
            w->bext = bextFrom (m);
            w->ixml = ixmlFrom (m);
            w->axml = axmlFrom (m);
            w->smpl = smplFrom (m);
            w->inst = instFrom (m);
            w->cue = cueFrom (m);
            w->list = adtlFrom (m);
            w->listInfo = infoFrom (m);
            w->acid = acidFrom (m);
            w->trkn = trknFrom (m);
        }
    }
    if (aiff && ! o.id3.empty()) w->words += aiffChunk ("ID3 ", std::string (o.id3.begin(), o.id3.end()));
    w->writeHeader();
    return w;
}

void Writer::writeHeader()
{
    if (isAiff) writeAiffHeader();
    else writeWavHeader();
}

void Writer::writeAiffHeader()
{
    auto& out = *sink;
    out.position = 0;
    const auto sized = [] (const std::string& c) { return c.empty() ? 0 : (int) c.size() + 8; };
    const int headerLength = 54 + sized (mark) + sized (comt) + sized (inst) + (int) words.size();
    int audioBytes = (int) (lengthInSamples * ((bitsPerSample * numChannels) / 8));
    audioBytes += audioBytes & 1;

    out.intLE (chunk ("FORM"));
    out.intBE (headerLength + audioBytes - 8);
    out.intLE (chunk ("AIFF"));
    out.intLE (chunk ("COMM"));
    out.intBE (18);
    out.shortBE ((int) numChannels);
    out.intBE ((int) lengthInSamples);
    out.shortBE ((int) bitsPerSample);
    const auto rate = extendedRate (sampleRate);
    out.write (rate.data(), rate.size());

    for (const auto& [name, c] : { std::pair { "MARK", &mark }, std::pair { "COMT", &comt }, std::pair { "INST", &inst } })
    {
        if (c->empty()) continue;
        out.intLE (chunk (name));
        out.intBE ((int) c->size());
        out.write (*c);
    }
    out.write (words);
    out.intLE (chunk ("SSND"));
    out.intBE (audioBytes + 8);
    out.intLE (0);   // offset
    out.intLE (0);   // block size
}

void Writer::writeWavHeader()
{
    auto& out = *sink;
    if ((bytesWritten & 1) != 0) out.writeByte (0);   // the sound padded to an even length
    out.position = 0;

    const auto bytesPerFrame = (unsigned long long) (numChannels * bitsPerSample / 8);
    const auto audioBytes = bytesPerFrame * lengthInSamples;
    const bool rf64 = bytesWritten >= 0x100000000ULL;
    const bool extensible = rf64 || channelMask != 0;
    const auto sized = [] (const std::string& c) { return c.empty() ? (size_t) 0 : 8 + c.size(); };

    auto riffLength = (long long) (4 + 8 + 40 + 8 + audioBytes + (audioBytes & 1)
                                   + sized (bext) + sized (ixml) + sized (axml) + sized (smpl) + sized (inst)
                                   + sized (cue) + sized (list) + sized (listInfo) + sized (acid) + sized (trkn) + (8 + 28));
    riffLength += riffLength & 1;

    out.intLE (chunk (rf64 ? "RF64" : "RIFF"));
    out.intLE (rf64 ? -1 : (int) riffLength);
    out.intLE (chunk ("WAVE"));
    if (rf64)
    {
        out.intLE (chunk ("ds64"));
        out.intLE (28);
        out.int64LE (riffLength);
        out.int64LE ((long long) audioBytes);
        out.writeZeros (12);
    }
    else
    {
        // Room for the ds64 chunk (and the extensible format's extra), so the header is
        // the same size whichever it turns out to need.
        const int junk = 28 + (extensible ? 0 : 24);
        out.intLE (chunk ("JUNK"));
        out.intLE (junk);
        out.writeZeros ((size_t) junk);
    }

    out.intLE (chunk ("fmt "));
    out.intLE (extensible ? 40 : 16);
    out.shortLE (extensible ? 0xfffe : floating ? 3 : 1);
    out.shortLE ((int) numChannels);
    out.intLE ((int) sampleRate);
    out.intLE ((int) (uint32_t) ((double) bytesPerFrame * sampleRate));
    out.shortLE ((int) bytesPerFrame);
    out.shortLE ((int) bitsPerSample);
    if (extensible)
    {
        static constexpr unsigned char guidEnd[8] = { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 };
        out.shortLE (22);
        out.shortLE ((int) bitsPerSample);
        out.intLE (channelMask);
        out.intLE (floating ? 3 : 1);
        out.shortLE (0);
        out.shortLE (0x10);
        out.write (guidEnd, 8);
    }

    const auto put = [&out] (const std::string& c, const char* name, int length)
    {
        if (c.empty()) return;
        out.intLE (chunk (name));
        out.intLE (length != 0 ? length : (int) c.size());
        out.write (c);
    };
    put (bext, "bext", 0);
    put (ixml, "iXML", 0);
    put (axml, "axml", 0);
    put (smpl, "smpl", 0);
    put (inst, "inst", 7);   // seven bytes said, eight written
    put (cue, "cue ", 0);
    put (list, "LIST", 0);
    put (listInfo, "LIST", 0);
    put (acid, "acid", 0);
    put (trkn, "Trkn", 0);

    out.intLE (chunk ("data"));
    out.intLE (rf64 ? -1 : (int) (lengthInSamples * bytesPerFrame));
}

bool Writer::flush()
{
    if (finished) return ! failed;
    if (encoder != nullptr) return encoder->flush();
    const auto end = sink->position;
    writeHeader();
    sink->position = end;
    return sink->flush() && ! failed;
}

bool Writer::writeInts (const int* const* data, int numSamples)
{
    if (failed || finished) return false;
    if (encoder != nullptr)
    {
        if (numSamples <= 0) return true;
        if (! encoder->writeInts (data, numSamples)) return false;
        lengthInSamples += (unsigned long long) numSamples;
        return true;
    }

    // Each sample's top bytes, most significant first in an AIFF, last in a WAV; an
    // 8-bit WAV's unsigned. A null channel, and every one after it, is silence.
    const auto bytesPerSample = (size_t) bitsPerSample / 8;
    const auto bytes = numChannels * (size_t) numSamples * bitsPerSample / 8;
    const auto frameBytes = numChannels * bytesPerSample;
    block.resize (bytes);
    const int* const* from = data;
    for (unsigned int c = 0; c < numChannels; ++c)
    {
        const int* s = *from;
        if (s != nullptr) ++from;
        unsigned char* d = block.data() + c * bytesPerSample;
        for (int i = 0; i < numSamples; ++i, d += frameBytes)
        {
            const auto u = (uint32_t) (s != nullptr ? s[i] : 0);
            for (size_t k = 0; k < bytesPerSample; ++k)
                d[isAiff ? k : bytesPerSample - 1 - k] = (unsigned char) (u >> (24 - 8 * k));
            if (bytesPerSample == 1 && ! isAiff) d[0] ^= 0x80;
        }
    }

    // An AIFF's lengths are 32-bit: it stops short of 4 GB.
    if ((isAiff && bytesWritten + bytes >= 0xfff00000ULL) || ! sink->write (block.data(), bytes))
    {
        writeHeader();
        failed = true;
        return false;
    }
    bytesWritten += bytes;
    lengthInSamples += (unsigned long long) numSamples;
    return true;
}

bool Writer::write (const float* const* channels, int numSourceChannels, int numSamples)
{
    if (numSamples <= 0) return true;
    if (numSourceChannels <= 0 || finished) return false;
    if (encoder != nullptr && encoder->takesFloats())
    {
        if (! encoder->writeFloats (channels, numSourceChannels, numSamples)) return false;
        lengthInSamples += (unsigned long long) numSamples;
        return true;
    }

    std::vector<const int*> ints ((size_t) numSourceChannels + 1, nullptr);   // null-ended
    if (floating)
    {
        // A float file takes the floats' own bits.
        for (int c = 0; c < numSourceChannels; ++c) ints[(size_t) c] = reinterpret_cast<const int*> (channels[c]);
        return writeInts (ints.data(), numSamples);
    }

    // Clipped to full scale and rounded to the nearest, in blocks of about 4096 samples.
    const int perBlock = std::max (4096, numSourceChannels) / numSourceChannels;
    scratch.resize ((size_t) perBlock * (size_t) numSourceChannels);
    for (int start = 0; numSamples > 0;)
    {
        const int n = std::min (numSamples, perBlock);
        for (int c = 0; c < numSourceChannels; ++c)
        {
            int* d = scratch.data() + (size_t) c * (size_t) perBlock;
            ints[(size_t) c] = d;
            const float* s = channels[c] + start;
            for (int i = 0; i < n; ++i)
            {
                const double x = s[i];
                d[i] = x <= -1.0 ? std::numeric_limits<int>::min()
                     : x >= 1.0  ? std::numeric_limits<int>::max()
                                 : (int) std::nearbyint (std::numeric_limits<int>::max() * x);
            }
        }
        if (! writeInts (ints.data(), n)) return false;
        start += n;
        numSamples -= n;
    }
    return true;
}
} // namespace kf::audio
