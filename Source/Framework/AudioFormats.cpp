/*
    kf::audio - Kalibre's own WAV and AIFF reader (decision 0195, layer 2).

    Each step follows JUCE 9.0.5's WavAudioFormatReader and
    AiffAudioFormatReader (juce_WavAudioFormat.cpp, juce_AiffAudioFormat.cpp),
    so a file reads the same here as there: where JUCE stops at a damaged
    chunk, keeps what it had, or drops the metadata it had gathered, so does
    this. The comments say where JUCE's own behaviour is the reason.
*/

#include "AudioFormats.h"
#include "AudioSource.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cmath>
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
// Text from a file's bytes, as JUCE makes it.

String textUpToZero (const char* data, size_t size)
{
    size_t n = 0;
    while (n < size && data[n] != 0) ++n;
    return String (std::string (data, n));
}

namespace
{
void appendUtf8 (std::string& s, uint32_t c)
{
    // As JUCE's CharPointer_UTF8::write, which writes four bytes for anything
    // past 0xffff, even past Unicode's end.
    if (c < 0x80) s += (char) c;
    else if (c < 0x800) { s += (char) (0xc0 | (c >> 6)); s += (char) (0x80 | (c & 0x3f)); }
    else if (c < 0x10000) { s += (char) (0xe0 | (c >> 12)); s += (char) (0x80 | ((c >> 6) & 0x3f)); s += (char) (0x80 | (c & 0x3f)); }
    else { s += (char) (0xf0 | (c >> 18)); s += (char) (0x80 | ((c >> 12) & 0x3f)); s += (char) (0x80 | ((c >> 6) & 0x3f)); s += (char) (0x80 | (c & 0x3f)); }
}

// JUCE's CharPointer_UTF8::isValidString.
bool isValidUtf8 (const unsigned char* p, int maxBytes)
{
    const auto max = (size_t) std::max (0, maxBytes);
    for (size_t i = 0; i < max; ++i)
    {
        const auto first = p[i];
        if (first == 0) return true;
        if (first < 0x80) continue;
        const int extra = first < 0xc0 ? 0 : first < 0xe0 ? 1 : first < 0xf0 ? 2 : first <= 0xf4 ? 3 : 0;
        if (extra == 0) return false;
        uint32_t bytes = first;
        for (int k = 0; k < extra; ++k)
        {
            if (++i >= max) return false;
            const auto trailing = p[i];
            if ((trailing & 0xc0) != 0x80) return false;
            bytes = (bytes << 8) | trailing;
        }
        if (bytes < 0xc280) return false;
        if (bytes <= 0xdfbf) continue;
        if (bytes < 0xe0a080) return false;
        if (bytes < 0xeda080) continue;
        if (bytes <= 0xedbfbf) return false;
        if (bytes <= 0xefbfbf) continue;
        if (bytes < 0xf0908080) return false;
        if (bytes <= 0xf48fbfbf) continue;
        return false;
    }
    return true;
}

uint32_t fromWindows1252 (unsigned char c)
{
    if (c < 0x80 || c >= 0xa0) return c;
    static const uint16_t lookup[] = { 0x20AC, 0x0007, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                       0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x0007, 0x017D, 0x0007,
                                       0x0007, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                       0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x0007, 0x017E, 0x0178 };
    return lookup[c - 0x80];
}
} // namespace

String textFromData (const char* rawData, int size)
{
    // JUCE's String::createStringFromData.
    const auto* data = reinterpret_cast<const unsigned char*> (rawData);
    if (size <= 0 || data == nullptr) return {};

    std::string out;
    if (size == 1)
    {
        if (data[0] != 0) appendUtf8 (out, data[0]);
        return String (std::move (out));
    }

    const bool bigEndian = data[0] == 0xfe && data[1] == 0xff;
    const bool littleEndian = data[0] == 0xff && data[1] == 0xfe;
    if (bigEndian || littleEndian)
    {
        const int numUnits = size / 2 - 1;
        auto unit = [&] (int i) -> uint32_t
        {
            const auto* u = data + 2 + i * 2;
            return bigEndian ? (uint32_t) ((u[0] << 8) | u[1]) : (uint32_t) ((u[1] << 8) | u[0]);
        };
        for (int i = 0; i < numUnits;)
        {
            const auto n = unit (i);
            const auto next = i + 1 == numUnits ? 0u : unit (i + 1);
            auto c = n;
            int step = 1;
            // A pair only when a high surrogate is followed by a low one, as
            // JUCE 9's CharPointer_UTF16; a lone one is written as it is.
            if (n >= 0xd800 && n <= 0xdbff && next >= 0xdc00 && next <= 0xdfff)
            {
                c = 0x10000 + (((n - 0xd800) << 10) | (next - 0xdc00));
                step = 2;
            }
            if (c == 0) break;   // JUCE's text ends at a zero
            appendUtf8 (out, c);
            i += step;
        }
        return String (std::move (out));
    }

    if (size >= 3 && data[0] == 0xef && data[1] == 0xbb && data[2] == 0xbf)
    {
        data += 3;
        size -= 3;
    }

    if (isValidUtf8 (data, size))
        return textUpToZero (reinterpret_cast<const char*> (data), (size_t) size);

    for (int i = 0; i < size && data[i] != 0; ++i)
        appendUtf8 (out, fromWindows1252 (data[i]));
    return String (std::move (out));
}

String valueOf (const Metadata& m, const String& name, const String& fallback)
{
    const auto it = m.find (name);
    return it != m.end() ? it->second : fallback;
}

//==============================================================================
// Where the bytes come from. A file's position may be set past its end, as
// JUCE's FileInputStream allows (reads there give nothing); memory's is kept
// within, as JUCE's MemoryInputStream does.

// struct Reader::Source: AudioSource.h, shared with the FLAC and Ogg readers.

namespace
{
struct MemorySource final : Reader::Source
{
    explicit MemorySource (std::string b) : bytes (std::move (b)) { total = (long long) bytes.size(); clamps = true; }

    int readAt (long long at, void* dest, int n) override
    {
        std::memcpy (dest, bytes.data() + at, (size_t) n);
        return n;
    }

    std::string bytes;
};

struct FileSource final : Reader::Source
{
    explicit FileSource (std::FILE* f) : file (f)
    {
        std::fseek (file, 0, SEEK_END);
        total = (long long) tell();
        std::fseek (file, 0, SEEK_SET);
    }

    ~FileSource() override { std::fclose (file); }

    long long tell()
    {
       #ifdef _WIN32
        return _ftelli64 (file);
       #else
        return (long long) ftello (file);
       #endif
    }

    int readAt (long long at, void* dest, int n) override
    {
        if (at != filePosition)
        {
           #ifdef _WIN32
            if (_fseeki64 (file, at, SEEK_SET) != 0) return 0;
           #else
            if (fseeko (file, (off_t) at, SEEK_SET) != 0) return 0;
           #endif
            filePosition = at;
        }
        const auto got = (int) std::fread (dest, 1, (size_t) n, file);
        filePosition += got;
        return got;
    }

    std::FILE* file;
    long long filePosition = 0;
};

std::unique_ptr<Reader::Source> openFile (const File& f)
{
   #ifdef _WIN32
    auto* handle = _wfopen (f.toPath().c_str(), L"rb");
   #else
    auto* handle = std::fopen (f.toPath().c_str(), "rb");
   #endif
    if (handle == nullptr) return nullptr;
    return std::make_unique<FileSource> (handle);
}

// The file mapped into memory, read-only: the operating system loads the
// pages read, and nothing is copied into Kalibre's own memory first.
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
        struct stat st {};
        if (fstat (fd, &st) != 0 || st.st_size <= 0) { ::close (fd); return nullptr; }
        s->total = (long long) st.st_size;
        void* v = mmap (nullptr, (size_t) st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        ::close (fd);   // the map keeps the file
        if (v == MAP_FAILED) return nullptr;
        s->view = static_cast<const unsigned char*> (v);
       #endif
        return s;
    }

    int readAt (long long at, void* dest, int n) override
    {
        std::memcpy (dest, view + at, (size_t) n);
        return n;
    }

    const unsigned char* mapped() const override { return view; }

    const unsigned char* view = nullptr;
   #ifdef _WIN32
    HANDLE handle = INVALID_HANDLE_VALUE, mapping = nullptr;
   #endif
};

constexpr int chunk (const char* n)
{
    return (int) ((uint32_t) (unsigned char) n[0] | ((uint32_t) (unsigned char) n[1] << 8)
                  | ((uint32_t) (unsigned char) n[2] << 16) | ((uint32_t) (unsigned char) n[3] << 24));
}

constexpr uint32_t maxMetadataChunkSize = 16 * 1024 * 1024;

uint16_t le16 (const unsigned char* p) { return (uint16_t) (p[0] | (p[1] << 8)); }
uint32_t le32 (const unsigned char* p) { return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24); }
uint16_t be16 (const unsigned char* p) { return (uint16_t) ((p[0] << 8) | p[1]); }

String num (long long n) { return String (n); }

// A chunk read into a zeroed block at least as large as JUCE's struct for it
// (HeapBlock::calloc of max (length + 1, sizeof)).
std::string zeroedChunk (Reader::Source& in, uint32_t length, size_t structSize)
{
    std::string block (std::max<size_t> ((size_t) length + 1, structSize), '\0');
    in.read (block.data(), (int) length);
    return block;
}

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

bool matchesIgnoringCase (int value, const char* name)
{
    for (int i = 0; i < 4; ++i)
    {
        auto c = (unsigned char) ((value >> (i * 8)) & 0xff);
        if (c >= 'a' && c <= 'z') c = (unsigned char) (c - 'a' + 'A');
        if ((unsigned char) name[i] != c) return false;
    }
    return true;
}

//==============================================================================
// WAV's metadata chunks, as JUCE's WavFileHelpers read them.

void readBext (Metadata& m, const std::string& b, int totalSize)
{
    auto* p = reinterpret_cast<const unsigned char*> (b.data());
    m["bwav description"]      = textUpToZero (b.data(), 256);
    m["bwav originator"]       = textUpToZero (b.data() + 256, 32);
    m["bwav originator ref"]   = textUpToZero (b.data() + 288, 32);
    m["bwav origination date"] = textUpToZero (b.data() + 320, 10);
    m["bwav origination time"] = textUpToZero (b.data() + 330, 8);
    const auto time = ((long long) le32 (p + 342) << 32) + (long long) le32 (p + 338);
    m["bwav time reference"] = num (time);
    // The coding history runs to the chunk's end, or (when the chunk is
    // shorter than JUCE's struct) is read up to the zeroes after it.
    const auto historyBytes = std::max (0, totalSize - 602);
    m["bwav coding history"] = textUpToZero (b.data() + 602, historyBytes > 0 ? (size_t) historyBytes : b.size() - 602);
}

void readSmpl (Metadata& m, const std::string& b, int totalSize)
{
    auto* p = reinterpret_cast<const unsigned char*> (b.data());
    const char* names[] = { "Manufacturer", "Product", "SamplePeriod", "MidiUnityNote", "MidiPitchFraction",
                            "SmpteFormat", "SmpteOffset", "NumSampleLoops", "SamplerData" };
    for (int i = 0; i < 9; ++i) m[names[i]] = num (le32 (p + i * 4));

    const auto numLoops = (int) le32 (p + 28);
    const char* loopNames[] = { "Identifier", "Type", "Start", "End", "Fraction", "PlayCount" };
    for (int i = 0; i < numLoops; ++i)
    {
        if (36 + 24 * (long long) (i + 1) > totalSize) break;
        // Past JUCE's one-loop struct the loops are read from the block,
        // which holds the whole chunk.
        for (int k = 0; k < 6; ++k)
            m[String ("Loop") + String (i) + loopNames[k]] = num (le32 (p + 36 + i * 24 + k * 4));
    }
}

void readCue (Metadata& m, const std::string& b, int totalSize)
{
    auto* p = reinterpret_cast<const unsigned char*> (b.data());
    const auto numCues = le32 (p);
    m["NumCuePoints"] = num (numCues);
    const char* names[] = { "Identifier", "Order", "ChunkID", "ChunkStart", "BlockStart", "Offset" };
    for (int i = 0; i < (int) numCues; ++i)
    {
        if (4 + 24 * (long long) (i + 1) > totalSize) break;
        for (int k = 0; k < 6; ++k)
            m[String ("Cue") + String (i) + names[k]] = num (le32 (p + 4 + i * 24 + k * 4));
    }
}

void readListInfo (Metadata& m, Reader::Source& in, long long chunkEnd)
{
    while (in.position < chunkEnd)
    {
        const auto infoType = in.readIntLE();
        auto infoLength = chunkEnd - in.position;

        if (infoLength > 0)
        {
            infoLength = std::min (infoLength, (long long) in.readIntLE());
            if (infoLength <= 0) return;

            for (auto* type : riffInfoTypes)
            {
                if (matchesIgnoringCase (infoType, type))
                {
                    const auto bytes = in.readBlock (infoLength);
                    if (infoLength & 1) in.skip (1);
                    m[type] = textFromData (bytes.data(), (int) bytes.size());
                    break;
                }
            }
            // A type JUCE doesn't know isn't skipped: the next one is read
            // from inside it, as JUCE does.
        }
    }
}

void readIxml (Metadata& m, const String& source)
{
    if (auto xml = parseXML (source))
    {
        if (xml->hasTagName ("BWFXML"))
        {
            if (const auto* entry = xml->getChildByName ("IXML_VERSION"))
                m["IXML_VERSION"] = entry->getAllSubText();

            if (const auto* aswg = xml->getChildByName ("ASWG"))
                for (const auto* entry : aswg->getChildIterator())
                {
                    const auto tag = entry->getTagName();
                    if (aswgKeys().count (tag.toStdString()) > 0) m[tag] = entry->getAllSubText();
                }
        }
    }
}

void readAxml (Metadata& m, const String& source)
{
    if (auto xml = parseXML (source))
        if (xml->hasTagName ("ebucore:ebuCoreMain"))
            if (auto* core = xml->getChildByName ("ebucore:coreMetadata"))
                if (auto* id = core->getChildByName ("ebucore:identifier"))
                    if (auto* dc = id->getChildByName ("dc:identifier"))
                    {
                        const auto isrc = dc->getAllSubText().fromFirstOccurrenceOf ("ISRC:", false, true);
                        if (isrc.isNotEmpty())
                            m["ISRC"] = m["international standard recording code"] = isrc;
                    }
}

void readAcid (Metadata& m, Reader::Source& in, uint32_t length)
{
    unsigned char a[24] {};
    in.read (a, (int) std::min<uint32_t> (24, length));
    const auto flags = le32 (a);
    m["acid one shot"]   = (flags & 0x01) ? "1" : "0";
    m["acid root set"]   = (flags & 0x02) ? "1" : "0";
    m["acid stretch"]    = (flags & 0x04) ? "1" : "0";
    m["acid disk based"] = (flags & 0x08) ? "1" : "0";
    m["acidizer flag"]   = (flags & 0x10) ? "1" : "0";
    if (flags & 0x02) m["acid root note"] = num (le16 (a + 4));
    m["acid beats"]       = num (le32 (a + 12));
    m["acid denominator"] = num (le16 (a + 16));
    m["acid numerator"]   = num (le16 (a + 18));
    float tempo;
    std::memcpy (&tempo, a + 20, 4);
    m["acid tempo"] = String (tempo);
}
} // namespace

//==============================================================================

Reader::Reader() = default;
Reader::~Reader() = default;

namespace
{
enum Kinds { wavKind = 1, aiffKind = 2 };
}

std::unique_ptr<Reader> Reader::open (const File& f)
{
    if (auto r = make (openFile (f), wavKind | aiffKind)) return r;
    if (auto r = makeFlac (openFile (f))) return r;
    return makeOgg (openFile (f));
}

std::unique_ptr<Reader> Reader::openFlac (const File& f)      { return makeFlac (openFile (f)); }
std::unique_ptr<Reader> Reader::openOgg (const File& f)       { return makeOgg (openFile (f)); }
std::unique_ptr<Reader> Reader::flacFromBytes (std::string b) { return makeFlac (std::make_unique<MemorySource> (std::move (b))); }
std::unique_ptr<Reader> Reader::oggFromBytes (std::string b)  { return makeOgg (std::make_unique<MemorySource> (std::move (b))); }
std::unique_ptr<Reader> Reader::openOpus (const File& f)       { return makeOpus (openFile (f)); }
std::unique_ptr<Reader> Reader::opusFromBytes (std::string b)  { return makeOpus (std::make_unique<MemorySource> (std::move (b))); }
std::unique_ptr<Reader> Reader::openMp3 (const File& f)        { return makeMp3 (openFile (f)); }
std::unique_ptr<Reader> Reader::mp3FromBytes (std::string b)   { return makeMp3 (std::make_unique<MemorySource> (std::move (b))); }
std::unique_ptr<Reader> Reader::openSystem (const File& f)     { return makeSystem (openFile (f)); }
std::unique_ptr<Reader> Reader::systemFromBytes (std::string b) { return makeSystem (std::make_unique<MemorySource> (std::move (b))); }

#if ! KF_AUDIO_CODECS
// A build without the codecs' sources (the core build): no FLAC, Ogg, Opus or MP3.
std::unique_ptr<Writer::Encoder> Writer::makeFlacEncoder (Sink&, const WriterOptions&) { return nullptr; }
std::unique_ptr<Writer::Encoder> Writer::makeOggVorbisEncoder (Sink&, const WriterOptions&) { return nullptr; }
std::unique_ptr<Writer::Encoder> Writer::makeOpusEncoder (Sink&, const WriterOptions&) { return nullptr; }
std::unique_ptr<Reader> Reader::makeOpus (std::unique_ptr<Source>) { return nullptr; }
std::unique_ptr<Reader> Reader::makeFlac (std::unique_ptr<Source>) { return nullptr; }
std::unique_ptr<Reader> Reader::makeOgg (std::unique_ptr<Source>)  { return nullptr; }
std::unique_ptr<Reader> Reader::makeMp3 (std::unique_ptr<Source>)  { return nullptr; }
bool Reader::hasCodecs() noexcept { return false; }
#endif
std::unique_ptr<Reader> Reader::openWav (const File& f)       { return make (openFile (f), wavKind); }
std::unique_ptr<Reader> Reader::openAiff (const File& f)      { return make (openFile (f), aiffKind); }
namespace
{
struct ForeignCodec final : Reader::Codec
{
    explicit ForeignCodec (std::unique_ptr<Reader::Decoder> d) : decoder (std::move (d)) {}
    bool readSamples (int* const* dest, int numDest, int startOffset, long long startSample, int numSamples) override
    {
        return decoder->readSamples (dest, numDest, startOffset, startSample, numSamples);
    }
    std::unique_ptr<Reader::Decoder> decoder;
};
}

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

std::unique_ptr<Reader> Reader::openAny (const File& f)
{
    // AudioFormatManager::createReaderFor (File): every registered format
    // whose extensions the file has (AudioFormat::canHandleFile), in order,
    // until one opens it.
    auto has = [&f] (std::initializer_list<const char*> extensions)
    {
        for (auto* e : extensions)
            if (f.hasFileExtension (e)) return true;
        return false;
    };
    auto system = [&]() -> std::unique_ptr<Reader>
    {
        for (const auto& e : systemExtensions())
            if (f.hasFileExtension (e)) return openSystem (f);
        return nullptr;
    };
    auto wavOrAiff = [&f] (int kind) -> std::unique_ptr<Reader>
    {
        if (auto mapped = MappedSource::map (f))
            return make (std::move (mapped), kind);
        return make (openFile (f), kind);
    };

    // A WAV, AIFF, FLAC or Ogg file named .mp3 (renamed by hand, or by a
    // download): read as what its first bytes say it is. JUCE's MP3 reader
    // finds false frames in such bytes and plays noise (0195, layer 6).
    if (has ({ ".mp3" }))
    {
        unsigned char head[4] {};
        if (auto in = openFile (f); in != nullptr && in->total >= 12 && in->readAt (0, head, 4) == 4)
        {
            const auto is = [&head] (const char* m) { return std::memcmp (head, m, 4) == 0; };
            if (is ("RIFF") || is ("RF64")) { if (auto r = wavOrAiff (wavKind)) return r; }
            else if (is ("FORM"))           { if (auto r = wavOrAiff (aiffKind)) return r; }
            else if (is ("fLaC"))           { if (auto r = openFlac (f)) return r; }
            else if (is ("OggS"))           { if (auto r = openOgg (f)) return r; if (auto r = openOpus (f)) return r; }
        }
    }
    if (has ({ ".wav", ".bwf" }))   if (auto r = wavOrAiff (wavKind)) return r;
    if (has ({ ".aiff", ".aif" }))  if (auto r = wavOrAiff (aiffKind)) return r;
    if (has ({ ".flac" }))          if (auto r = openFlac (f)) return r;
    if (has ({ ".ogg" }))           if (auto r = openOgg (f)) return r;
    if (has ({ ".opus" }))          if (auto r = openOpus (f)) return r;
   #if defined (__APPLE__)
    if (auto r = system()) return r;
    if (has ({ ".mp3" }))           if (auto r = openMp3 (f)) return r;
   #else
    if (has ({ ".mp3" }))           if (auto r = openMp3 (f)) return r;
    if (auto r = system()) return r;
   #endif
    return nullptr;
}

std::vector<String> Reader::allExtensions()
{
    std::vector<String> out;
    for (auto* e : { ".wav", ".bwf", ".aiff", ".aif", ".flac", ".ogg", ".opus" })
        out.push_back (e);
   #if defined (__APPLE__)
    for (const auto& e : systemExtensions()) out.push_back (e);
    out.push_back (".mp3");
   #else
    out.push_back (".mp3");
    for (const auto& e : systemExtensions()) out.push_back (e);
   #endif
    return out;
}

std::unique_ptr<Reader> Reader::openMapped (const File& f)
{
    auto mapped = MappedSource::map (f);
    if (mapped == nullptr) return nullptr;
    return make (std::move (mapped), wavKind | aiffKind);
}

bool Reader::isMapped() const noexcept { return mappedBytes != nullptr; }

std::unique_ptr<Reader> Reader::fromBytes (std::string b)
{
    if (auto r = make (std::make_unique<MemorySource> (b), wavKind | aiffKind)) return r;
    if (auto r = makeFlac (std::make_unique<MemorySource> (b))) return r;
    return makeOgg (std::make_unique<MemorySource> (std::move (b)));
}
std::unique_ptr<Reader> Reader::wavFromBytes (std::string b)  { return make (std::make_unique<MemorySource> (std::move (b)), wavKind); }
std::unique_ptr<Reader> Reader::aiffFromBytes (std::string b) { return make (std::make_unique<MemorySource> (std::move (b)), aiffKind); }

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

    auto valid = [] (const Reader& r)
    {
        const bool bits = r.bitsPerSample == 8 || r.bitsPerSample == 16 || r.bitsPerSample == 24 || r.bitsPerSample == 32;
        return r.sampleRate > 0 && r.numChannels > 0 && bits
            && r.bytesPerFrame == (int) (r.numChannels * r.bitsPerSample / 8);
    };

    //==========================================================================
    if (kinds & wavKind)
    {
        std::unique_ptr<Reader> r (new Reader());
        r->formatName = "WAV file";
        auto& s = *in;
        s.setPosition (0);
        Metadata dict;
        int cueNoteIndex = 0, cueLabelIndex = 0, cueRegionIndex = 0;
        long long dataLength = 0;
        uint64_t end = 0;
        bool isRF64 = false;
        bool keepMetadata = true;   // JUCE returns early from a damaged file, dropping what it had

        [&]
        {
            const auto firstChunk = s.readIntLE();
            if (firstChunk == chunk ("RF64")) { s.skip (4); isRF64 = true; }
            else if (firstChunk == chunk ("RIFF"))
            {
                const auto len = (uint64_t) (uint32_t) s.readIntLE();
                end = len + (uint64_t) s.position;
            }
            else { keepMetadata = false; return; }

            const auto startOfRiff = s.position;
            if (s.readIntLE() != chunk ("WAVE")) return;

            if (isRF64 && s.readIntLE() == chunk ("ds64"))
            {
                const auto length = (uint32_t) s.readIntLE();
                if (length < 28) { keepMetadata = false; return; }
                const auto chunkEnd = s.position + length + (length & 1);
                const auto len = (uint64_t) s.readInt64LE();
                end = len + (uint64_t) startOfRiff;
                dataLength = s.readInt64LE();
                s.setPosition (chunkEnd);
            }

            while ((uint64_t) s.position < end && ! s.exhausted())
            {
                const auto chunkType = s.readIntLE();
                const auto length = (uint32_t) s.readIntLE();
                const auto available = s.remaining();
                auto chunkEnd = s.position + length + (length & 1);

                if (available >= 0)
                {
                    if ((long long) length > available) { keepMetadata = false; return; }
                    chunkEnd = std::min (chunkEnd, s.position + available);
                }

                if (chunkType == chunk ("fmt "))
                {
                    const auto format = (unsigned short) s.readShortLE();
                    r->numChannels = (uint16_t) s.readShortLE();
                    const auto intRate = (uint32_t) s.readIntLE();
                    r->sampleRate = intRate;
                    const auto bytesPerSec = (uint32_t) s.readIntLE();
                    s.skip (2);
                    r->bitsPerSample = (uint16_t) s.readShortLE();

                    if (r->bitsPerSample > 64 && intRate > 0)
                    {
                        r->bytesPerFrame = (int) (bytesPerSec / intRate);
                        if (r->numChannels > 0) r->bitsPerSample = 8 * (unsigned int) r->bytesPerFrame / r->numChannels;
                    }
                    else
                    {
                        r->bytesPerFrame = (int) (r->numChannels * r->bitsPerSample / 8);
                    }

                    if (format == 3) r->usesFloatingPointData = true;
                    else if (format == 0xfffe)
                    {
                        if (length < 40) r->bytesPerFrame = 0;
                        else
                        {
                            s.skip (4);
                            const auto mask = s.readIntLE();
                            dict["ChannelMask"] = String (mask);
                            const auto d1 = (uint32_t) s.readIntLE();
                            const auto d2 = (uint16_t) s.readShortLE();
                            const auto d3 = (uint16_t) s.readShortLE();
                            unsigned char d4[8] {};
                            s.read (d4, 8);
                            static const unsigned char tail[8] = { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 };
                            static const unsigned char ambiTail[8] = { 0x86, 0x44, 0xC8, 0xC1, 0xCA, 0x00, 0x00, 0x00 };
                            const bool standard = d2 == 0 && d3 == 0x10 && std::memcmp (d4, tail, 8) == 0;
                            const bool isFloat = standard && d1 == 3;
                            const bool isPcm = standard && d1 == 1;
                            const bool isAmbisonic = d1 == 1 && d2 == 0x0721 && d3 == 0x11d3 && std::memcmp (d4, ambiTail, 8) == 0;
                            if (isFloat) r->usesFloatingPointData = true;
                            else if (! isPcm && ! isAmbisonic) r->bytesPerFrame = 0;
                        }
                    }
                    else if (format == 0x674f || format == 0x6750 || format == 0x6751
                             || format == 0x676f || format == 0x6770 || format == 0x6771)
                    {
                        // Ogg Vorbis inside a WAV: JUCE hands it to its Ogg
                        // reader; Kalibre's comes in layer 4, so it's refused.
                        r->sampleRate = 0;
                        keepMetadata = false;
                        return;
                    }
                    else if (format != 1) r->bytesPerFrame = 0;
                }
                else if (chunkType == chunk ("data"))
                {
                    if (isRF64)
                    {
                        if (dataLength > 0) chunkEnd = s.position + dataLength + (dataLength & 1);
                    }
                    else dataLength = length;

                    r->dataStart = s.position;
                    r->lengthInSamples = r->bytesPerFrame > 0 ? dataLength / r->bytesPerFrame : 0;
                }
                else if (length <= maxMetadataChunkSize)
                {
                    if (chunkType == chunk ("bext"))
                        readBext (dict, zeroedChunk (s, length, 603), (int) length);
                    else if (chunkType == chunk ("smpl"))
                        readSmpl (dict, zeroedChunk (s, length, 60), (int) length);
                    else if (chunkType == chunk ("inst") || chunkType == chunk ("INST"))
                    {
                        const auto b = zeroedChunk (s, length, 7);
                        const char* names[] = { "MidiUnityNote", "Detune", "Gain", "LowNote", "HighNote", "LowVelocity", "HighVelocity" };
                        for (int i = 0; i < 7; ++i) dict[names[i]] = String ((int) (signed char) b[(size_t) i]);
                    }
                    else if (chunkType == chunk ("cue "))
                        readCue (dict, zeroedChunk (s, length, 28), (int) length);
                    else if (chunkType == chunk ("axml"))
                    {
                        const auto b = s.readBlock (length);
                        readAxml (dict, textUpToZero (b.data(), b.size()));
                    }
                    else if (chunkType == chunk ("iXML"))
                    {
                        const auto b = s.readBlock (length);
                        readIxml (dict, textUpToZero (b.data(), b.size()));
                    }
                    else if (chunkType == chunk ("LIST"))
                    {
                        const auto sub = s.readIntLE();
                        if (sub == chunk ("info") || sub == chunk ("INFO"))
                            readListInfo (dict, s, chunkEnd);
                        else if (sub == chunk ("adtl"))
                        {
                            while (s.position < chunkEnd && ! s.exhausted())
                            {
                                const auto type = s.readIntLE();
                                const auto adtlLength = (uint32_t) s.readIntLE();
                                if (chunkEnd - s.position < (long long) adtlLength) break;
                                const auto adtlEnd = s.position + (adtlLength + (adtlLength & 1));

                                if ((type == chunk ("labl") || type == chunk ("note")) && 4 <= adtlLength)
                                {
                                    const auto prefix = type == chunk ("labl") ? "CueLabel" + String (cueLabelIndex++)
                                                                               : "CueNote" + String (cueNoteIndex++);
                                    const auto identifier = (uint32_t) s.readIntLE();
                                    const auto text = s.readBlock ((int) (adtlLength - 4));
                                    dict[prefix + "Identifier"] = num (identifier);
                                    dict[prefix + "Text"] = textUpToZero (text.data(), text.size());
                                }
                                else if (type == chunk ("ltxt") && 20 <= adtlLength)
                                {
                                    const auto prefix = "CueRegion" + String (cueRegionIndex++);
                                    const auto identifier = (uint32_t) s.readIntLE();
                                    const auto sampleLength = (uint32_t) s.readIntLE();
                                    const auto purpose = (uint32_t) s.readIntLE();
                                    const auto country = (uint16_t) s.readShortLE();
                                    const auto language = (uint16_t) s.readShortLE();
                                    const auto dialect = (uint16_t) s.readShortLE();
                                    const auto codePage = (uint16_t) s.readShortLE();
                                    const auto text = s.readBlock ((int) (adtlLength - 20));
                                    dict[prefix + "Identifier"]   = num (identifier);
                                    dict[prefix + "SampleLength"] = num (sampleLength);
                                    dict[prefix + "Purpose"]      = num (purpose);
                                    dict[prefix + "Country"]      = num (country);
                                    dict[prefix + "Language"]     = num (language);
                                    dict[prefix + "Dialect"]      = num (dialect);
                                    dict[prefix + "CodePage"]     = num (codePage);
                                    dict[prefix + "Text"]         = textUpToZero (text.data(), text.size());
                                }
                                s.setPosition (adtlEnd);
                            }
                        }
                    }
                    else if (chunkType == chunk ("acid"))
                        readAcid (dict, s, length);
                    else if (chunkType == chunk ("Trkn"))
                    {
                        const auto b = s.readBlock (length);
                        dict["tracktion loop info"] = textUpToZero (b.data(), b.size());
                    }
                    else if (chunkEnd <= s.position)
                        break;
                }

                s.setPosition (chunkEnd);
            }
        }();

        if (keepMetadata)
        {
            if (cueLabelIndex > 0)  dict["NumCueLabels"]  = String (cueLabelIndex);
            if (cueNoteIndex > 0)   dict["NumCueNotes"]   = String (cueNoteIndex);
            if (cueRegionIndex > 0) dict["NumCueRegions"] = String (cueRegionIndex);
            if (! dict.empty())     dict["MetaDataSource"] = "WAV";
            r->metadata = std::move (dict);
        }

        if (valid (*r))
        {
            r->source = std::move (in);
            r->littleEndian = true;
            return r;
        }
    }

    //==========================================================================
    if (kinds & aiffKind)
    {
        std::unique_ptr<Reader> r (new Reader());
        r->formatName = "AIFF file";
        r->isAiff = true;
        r->littleEndian = false;
        auto& s = *in;
        s.setPosition (0);
        Metadata m;   // emplace: the first of a name stays, as JUCE's std::map does
        bool foundSound = false;

        if (s.readIntLE() == chunk ("FORM"))
        {
            const auto len = s.readIntBE();
            const auto end = s.position + len;
            const auto next = s.readIntLE();

            if (next == chunk ("AIFF") || next == chunk ("AIFC"))
            {
                bool gotVer = false, gotData = false, gotType = false;

                while (s.position < end)
                {
                    const auto type = s.readIntLE();
                    const auto length = (uint32_t) s.readIntBE();
                    const auto available = s.remaining();
                    if (available >= 0 && (long long) length > available) break;
                    const auto chunkEnd = s.position + length;

                    if (type == chunk ("FVER"))
                    {
                        gotVer = true;
                        const auto ver = s.readIntBE();
                        if (ver != 0 && ver != (int) 0xa2805140) break;
                    }
                    else if (type == chunk ("COMM"))
                    {
                        gotType = true;
                        r->numChannels = (uint16_t) s.readShortBE();
                        r->lengthInSamples = s.readIntBE();
                        r->bitsPerSample = (uint16_t) s.readShortBE();
                        r->bytesPerFrame = (int) ((r->numChannels * r->bitsPerSample) >> 3);

                        unsigned char rate[10] {};
                        s.read (rate, 10);
                        const int byte0 = rate[0];
                        if ((byte0 & 0x80) != 0 || byte0 <= 0x3F || byte0 > 0x40 || (byte0 == 0x40 && rate[1] > 0x1C))
                            break;

                        auto sampRate = ((uint32_t) rate[2] << 24) | ((uint32_t) rate[3] << 16) | ((uint32_t) rate[4] << 8) | rate[5];
                        sampRate >>= (16414 - be16 (rate));
                        r->sampleRate = (int) sampRate;

                        if (length <= 18) r->littleEndian = false;
                        else
                        {
                            const auto comp = s.readIntLE();
                            if (comp == chunk ("NONE") || comp == chunk ("twos")) r->littleEndian = false;
                            else if (comp == chunk ("sowt")) r->littleEndian = true;
                            else if (comp == chunk ("fl32") || comp == chunk ("FL32")) { r->littleEndian = false; r->usesFloatingPointData = true; }
                            else { r->sampleRate = 0; break; }
                        }
                    }
                    else if (type == chunk ("SSND"))
                    {
                        gotData = foundSound = true;
                        const auto offset = s.readIntBE();
                        r->dataStart = s.position + 4 + offset;
                        r->lengthInSamples = r->bytesPerFrame > 0 ? std::min (r->lengthInSamples, (long long) length / (long long) r->bytesPerFrame) : 0;
                    }
                    else if (length <= maxMetadataChunkSize)
                    {
                        if (type == chunk ("MARK"))
                        {
                            const auto numCues = (uint16_t) s.readShortBE();
                            m.emplace ("NumCuePoints", num (numCues));
                            m.emplace ("NumCueLabels", num (numCues));
                            for (uint16_t i = 0; i < numCues; ++i)
                            {
                                const auto identifier = (uint16_t) s.readShortBE();
                                const auto offset = (uint32_t) s.readIntBE();
                                const auto stringLength = (uint8_t) s.readByte();
                                const auto text = s.readBlock (stringLength);
                                if ((stringLength & 1) == 0) s.readByte();
                                const auto cue = "Cue" + String ((int) i);
                                m.emplace (cue + "Identifier", num (identifier));
                                m.emplace (cue + "Offset", num (offset));
                                const auto label = "CueLabel" + String ((int) i);
                                m.emplace (label + "Identifier", num (identifier));
                                m.emplace (label + "Text", textUpToZero (text.data(), text.size()));
                            }
                        }
                        else if (type == chunk ("COMT"))
                        {
                            const auto numNotes = (uint16_t) s.readShortBE();
                            m.emplace ("NumCueNotes", num (numNotes));
                            for (uint16_t i = 0; i < numNotes; ++i)
                            {
                                const auto timestamp = (uint32_t) s.readIntBE();
                                const auto identifier = (uint16_t) s.readShortBE();
                                const auto stringLength = (uint16_t) s.readShortBE();
                                const auto text = s.readBlock (stringLength + (stringLength & 1));
                                const auto prefix = "CueNote" + String ((int) i);
                                m.emplace (prefix + "TimeStamp", num (timestamp));
                                m.emplace (prefix + "Identifier", num (identifier));
                                m.emplace (prefix + "Text", textUpToZero (text.data(), text.size()));
                            }
                        }
                        else if (type == chunk ("INST"))
                        {
                            const auto b = zeroedChunk (s, length, 20);
                            auto* p = reinterpret_cast<const unsigned char*> (b.data());
                            m.emplace ("MidiUnityNote", String ((int) (signed char) p[0]));
                            m.emplace ("Detune",        String ((int) (signed char) p[1]));
                            m.emplace ("LowNote",       String ((int) (signed char) p[2]));
                            m.emplace ("HighNote",      String ((int) (signed char) p[3]));
                            m.emplace ("LowVelocity",   String ((int) (signed char) p[4]));
                            m.emplace ("HighVelocity",  String ((int) (signed char) p[5]));
                            m.emplace ("Gain",          String ((int) (int16_t) be16 (p + 6)));
                            m.emplace ("NumSampleLoops", "2");
                            m.emplace ("Loop0Type",            num (be16 (p + 8)));
                            m.emplace ("Loop0StartIdentifier", num (be16 (p + 10)));
                            m.emplace ("Loop0EndIdentifier",   num (be16 (p + 12)));
                            m.emplace ("Loop1Type",            num (be16 (p + 14)));
                            m.emplace ("Loop1StartIdentifier", num (be16 (p + 16)));
                            m.emplace ("Loop1EndIdentifier",   num (be16 (p + 18)));
                        }
                        else if (type == chunk ("basc"))
                        {
                            const auto flags = (uint32_t) s.readIntBE();
                            (void) flags;
                            const auto numBeats = (uint32_t) s.readIntBE();
                            const auto rootNote = (uint16_t) s.readShortBE();
                            const auto key = (uint16_t) s.readShortBE();
                            const auto timeSigNum = (uint16_t) s.readShortBE();
                            const auto timeSigDen = (uint16_t) s.readShortBE();
                            const auto oneShot = (uint16_t) s.readShortBE();
                            unsigned char unknown[66];
                            s.read (unknown, 66);
                            m.emplace ("apple one shot", oneShot == 2 ? "1" : "0");
                            m.emplace ("apple root set", rootNote != 0 ? "1" : "0");
                            if (rootNote != 0) m.emplace ("apple root note", num (rootNote));
                            m.emplace ("apple beats", num (numBeats));
                            m.emplace ("apple denominator", num (timeSigDen));
                            m.emplace ("apple numerator", num (timeSigNum));
                            const char* keys[] = { nullptr, "minor", "major", "neither", "both" };
                            if (key >= 1 && key <= 4) m.emplace ("apple key", keys[key]);
                        }
                        else if (type == chunk ("cate"))
                        {
                            String tags;
                            if (length >= 4)
                            {
                                s.skip (4);
                                const auto b = s.readBlock ((long long) length - 4);
                                const char* d = b.data();
                                const char* dataEnd = d + b.size();
                                auto isTag = [dataEnd] (const char* t)
                                {
                                    return t < dataEnd && 3 <= dataEnd - t
                                        && t[0] >= 'A' && t[0] <= 'Z' && t[1] >= 'a' && t[1] <= 'z' && t[2] >= 'a' && t[2] <= 'z';
                                };
                                static const char* genres[] = { "Rock/Blues", "Electronic/Dance", "Jazz", "Urban", "World/Ethnic",
                                                                "Cinematic/New Age", "Orchestral", "Country/Folk", "Experimental", "Other Genre" };
                                std::vector<String> found;
                                while (d < dataEnd)
                                {
                                    bool isGenre = false;
                                    if (isTag (d))
                                    {
                                        const auto tag = textUpToZero (d, (size_t) (dataEnd - d));
                                        isGenre = std::any_of (std::begin (genres), std::end (genres), [&] (const char* g) { return tag == g; });
                                        found.push_back (tag);
                                    }
                                    // Moved as JUCE moves, by a step that can pass the end.
                                    const auto step = isGenre ? 118 : 50;
                                    if (dataEnd - d <= step) break;
                                    d += step;
                                    if (d[0] == 0)
                                        for (const auto offset : { 50, 118, 168 })
                                            if (dataEnd - d > offset && isTag (d + offset)) { d += offset; break; }
                                }
                                tags = join (found, ";");
                            }
                            m.emplace ("apple tag", tags);
                        }
                        else if ((gotVer && gotData && gotType) || chunkEnd < s.position || s.exhausted())
                            break;
                    }

                    s.setPosition (chunkEnd + (chunkEnd & 1));
                }
            }
        }

        if (! m.empty()) m.emplace ("MetaDataSource", "AIFF");
        r->metadata = std::move (m);

        // A damaged file whose sound chunk was never reached: JUCE's reader
        // opens it all the same but never sets where its sound starts, so it
        // reads from whatever was in that memory (the file's own header, on
        // the Mac; the last file's start, on Linux). Kalibre's reads silence.
        if (! foundSound)
            r->dataStart = s.total;

        if (valid (*r))
        {
            r->source = std::move (in);
            return r;
        }
    }

    return nullptr;
}

//==============================================================================

const unsigned char* Reader::framesAt (long long sample, int frames, std::vector<unsigned char>& into)
{
    const long long at = dataStart + sample * bytesPerFrame;
    const long long want = (long long) frames * bytesPerFrame;
    if (mappedBytes != nullptr && at >= 0 && at + want <= mappedSize)
        return mappedBytes + at;

    into.resize ((size_t) want);
    source->setPosition (at);
    const int got = std::max (0, source->read (into.data(), (int) want));
    if (got < want) std::fill (into.begin() + got, into.end(), (unsigned char) 0);
    return into.data();
}

void Reader::readMaxLevels (long long start, long long numSamples, Levels* results, int channels)
{
    for (int i = 0; i < channels; ++i) results[i] = {};
    if (numSamples <= 0 || channels <= 0) return;

    if (channels > (int) numChannels || codec != nullptr)
    {
        // More channels than the file has, or a compressed file: through
        // read(), as JUCE's AudioFormatReader::readMaxLevels does.
        std::vector<float> floats ((size_t) channels * 4096);
        std::vector<float*> dest ((size_t) channels);
        for (int c = 0; c < channels; ++c) dest[(size_t) c] = floats.data() + (size_t) c * 4096;
        bool first = true;
        while (numSamples > 0)
        {
            const int n = (int) std::min<long long> (numSamples, 4096);
            if (! read (dest.data(), channels, start, n)) break;
            for (int c = 0; c < channels; ++c)
            {
                const float* d = dest[(size_t) c];
                float lo = d[0], hi = d[0];
                for (int i = 1; i < n; ++i) { lo = std::min (lo, d[i]); hi = std::max (hi, d[i]); }
                hi = std::max (lo, hi);
                auto& r = results[c];
                if (first) r = { lo, hi };
                else r = { std::min (r.lowest, lo), std::max (r.highest, hi) };
            }
            first = false;
            numSamples -= n;
            start += n;
        }
        return;
    }

    if (usesFloatingPointData)
    {
        // Floats straight from the bytes, in JUCE's blocks of up to 4096 and
        // its order (each block's first sample starts its range, silence
        // outside the file is 0), so even NaN lands where JUCE's would.
        const int blockSize = (int) std::min<long long> (numSamples, 4096);
        const int bytesPerSample = (int) bitsPerSample / 8;
        bool first = true;
        withDecoder ([&] (auto decode)
        {
            while (numSamples > 0)
            {
                const int n = (int) std::min<long long> (numSamples, blockSize);
                const long long from = std::clamp (start, 0LL, (long long) lengthInSamples);
                const long long to = std::clamp (start + n, 0LL, (long long) lengthInSamples);
                const unsigned char* bytes = to > from ? framesAt (from, (int) (to - from), scratch) : nullptr;
                for (int c = 0; c < channels; ++c)
                {
                    // The block in order: silence before the file, the file's
                    // samples, silence after it. min and max with 0 again
                    // change nothing, so each silence counts once.
                    auto floatAt = [&] (long long at)
                    {
                        const auto bits = (uint32_t) decode (bytes + (at - from) * bytesPerFrame + c * bytesPerSample);
                        float f;
                        std::memcpy (&f, &bits, 4);
                        return f;
                    };
                    const long long end = start + n;
                    float lo = start < from || to <= start ? 0.0f : floatAt (start), hi = lo;
                    auto take = [&lo, &hi] (float v) { lo = std::min (lo, v); hi = std::max (hi, v); };
                    if (start + 1 < from) take (0.0f);
                    const unsigned char* p = bytes != nullptr ? bytes + c * bytesPerSample : nullptr;
                    for (long long at = std::max (from, start + 1); at < to; ++at)
                    {
                        const auto bits = (uint32_t) decode (p + (at - from) * bytesPerFrame);
                        float v;
                        std::memcpy (&v, &bits, 4);
                        take (v);
                    }
                    if (std::max (to, start + 1) < end) take (0.0f);
                    hi = std::max (lo, hi);
                    auto& r = results[c];
                    if (first) r = { lo, hi };
                    else r = { std::min (r.lowest, lo), std::max (r.highest, hi) };
                }
                first = false;
                numSamples -= n;
                start += n;
            }
        });
        return;
    }

    // Whole numbers: the lowest and highest straight from the bytes, then
    // made floats as JUCE makes them (int / INT_MAX as a float, 2^31). Any
    // of the stretch before the start or past the end is silence, a 0.
    const long long from = std::max (0LL, start), to = std::min ((long long) lengthInSamples, start + numSamples);
    const bool silenceToo = from > start || to < start + numSamples;
    // Room on the stack for the usual few channels, so a waveform's hundreds
    // of calls allocate nothing.
    int32_t loRoom[16], hiRoom[16];
    std::vector<int32_t> loMore, hiMore;
    if (channels > 16) { loMore.resize ((size_t) channels); hiMore.resize ((size_t) channels); }
    int32_t* lo = channels > 16 ? loMore.data() : loRoom;
    int32_t* hi = channels > 16 ? hiMore.data() : hiRoom;
    std::fill (lo, lo + channels, silenceToo ? 0 : std::numeric_limits<int32_t>::max());
    std::fill (hi, hi + channels, silenceToo ? 0 : std::numeric_limits<int32_t>::min());
    const int bytesPerSample = (int) bitsPerSample / 8;
    withDecoder ([&] (auto decode)
    {
        for (long long at = from; at < to;)
        {
            const int frames = (int) std::min<long long> (to - at, isMapped() ? 65536 : 4096);
            const unsigned char* bytes = framesAt (at, frames, scratch);
            for (int c = 0; c < channels; ++c)
            {
                const unsigned char* p = bytes + c * bytesPerSample;
                int32_t l = lo[(size_t) c], h = hi[(size_t) c];
                for (int i = 0; i < frames; ++i, p += bytesPerFrame)
                {
                    const int32_t v = decode (p);
                    l = std::min (l, v);
                    h = std::max (h, v);
                }
                lo[(size_t) c] = l;
                hi[(size_t) c] = h;
            }
            at += frames;
        }
    });
    constexpr float maxInt = (float) std::numeric_limits<int>::max();
    for (int c = 0; c < channels; ++c)
    {
        const float l = (float) lo[(size_t) c] / maxInt, h = (float) hi[(size_t) c] / maxInt;
        results[c] = { l, std::max (l, h) };
    }
}

bool Reader::readDecoded (float* const* dest, int numDestChannels, long long startSample, int numSamples, bool fillLeftover)
{
    // JUCE's AudioFormatReader::read: whole numbers (or a float's bits) into
    // the destination itself, then made floats in place.
    auto ints = reinterpret_cast<int* const*> (dest);
    const auto originalNum = (size_t) std::max (0, numSamples);
    int offset = 0;

    if (startSample < 0)
    {
        const auto silence = (int) std::min (-startSample, (long long) numSamples);
        for (int i = numDestChannels; --i >= 0;)
            if (ints[i] != nullptr) std::fill (ints[i], ints[i] + silence, 0);
        offset += silence;
        numSamples -= silence;
        startSample = 0;
    }

    if (numSamples > 0)
    {
        const int numSource = (int) std::min<unsigned int> (numChannels, (unsigned int) std::numeric_limits<int>::max());
        if (! codec->readSamples (ints, std::min (numSource, numDestChannels), offset, startSample, numSamples))
            return false;

        if (numSource < numDestChannels)
        {
            if (fillLeftover)
            {
                int* lastFull = ints[0];
                for (int i = numSource; --i > 0;)
                    if (ints[i] != nullptr) { lastFull = ints[i]; break; }
                if (lastFull != nullptr)
                    for (int i = numSource; i < numDestChannels; ++i)
                        if (ints[i] != nullptr) std::memcpy (ints[i], lastFull, sizeof (int) * originalNum);
            }
            else
            {
                for (int i = numSource; i < numDestChannels; ++i)
                    if (ints[i] != nullptr) std::fill (ints[i], ints[i] + originalNum, 0);
            }
        }
    }

    if (! usesFloatingPointData)
    {
        constexpr float scale = 1.0f / (float) 0x7fffffff;
        for (int i = 0; i < numDestChannels; ++i)
            if (auto* d = dest[i])
                for (size_t k = 0; k < originalNum; ++k)
                {
                    int v;   // the same memory as a whole number, then as a float
                    std::memcpy (&v, d + k, 4);
                    d[k] = (float) v * scale;
                }
    }
    return true;
}

bool Reader::read (float* const* dest, int numDestChannels, long long startSample, int numSamples, bool fillLeftover)
{
    if (numDestChannels <= 0) return false;
    if (codec != nullptr) return readDecoded (dest, numDestChannels, startSample, numSamples, fillLeftover);
    const auto originalNum = numSamples;
    int offset = 0;

    if (startSample < 0)
    {
        const auto silence = (int) std::min (-startSample, (long long) numSamples);
        for (int i = 0; i < numDestChannels; ++i)
            if (dest[i] != nullptr) std::fill (dest[i], dest[i] + silence, 0.0f);
        offset += silence;
        numSamples -= silence;
        startSample = 0;
    }

    if (numSamples <= 0) return true;

    const int numSource = (int) std::min<unsigned int> (numChannels, (unsigned int) std::numeric_limits<int>::max());
    const int numRead = std::min (numSource, numDestChannels);

    // Past the end: silence, as JUCE's clearSamplesBeyondAvailableLength.
    int toRead = numSamples;
    if (lengthInSamples - startSample < toRead)
    {
        for (int i = 0; i < numRead; ++i)
            if (dest[i] != nullptr) std::fill (dest[i] + offset, dest[i] + offset + numSamples, 0.0f);
        toRead = (int) (lengthInSamples - startSample);
    }

    if (toRead > 0)
    {
        constexpr int blockFrames = 4096;
        const int bytesPerSample = (int) bitsPerSample / 8;
        constexpr float scale = 1.0f / 2147483648.0f;   // JUCE's 1.0f / (float) 0x7fffffff, which rounds to 2^31

        while (toRead > 0)
        {
            const int frames = isMapped() ? toRead : std::min (blockFrames, toRead);
            const unsigned char* frameBytes = framesAt (startSample, frames, scratch);

            withDecoder ([&] (auto decode)
            {
                for (int ch = 0; ch < numRead; ++ch)
                {
                    float* out = dest[ch];
                    if (out == nullptr) continue;
                    out += offset;
                    const unsigned char* p = frameBytes + ch * bytesPerSample;

                    if (usesFloatingPointData)
                        for (int i = 0; i < frames; ++i, p += bytesPerFrame)
                        {
                            const auto bits = (uint32_t) decode (p);
                            std::memcpy (out + i, &bits, 4);
                        }
                    else
                        for (int i = 0; i < frames; ++i, p += bytesPerFrame)
                            out[i] = (float) decode (p) * scale;
                }
            });

            offset += frames;
            startSample += frames;
            toRead -= frames;
        }
    }

    if (numSource < numDestChannels)
    {
        if (fillLeftover)
        {
            float* last = dest[0];
            for (int i = numSource; --i > 0;)
                if (dest[i] != nullptr) { last = dest[i]; break; }
            if (last != nullptr)
                for (int i = numSource; i < numDestChannels; ++i)
                    if (dest[i] != nullptr) std::memcpy (dest[i], last, sizeof (float) * (size_t) originalNum);
        }
        else
        {
            for (int i = numSource; i < numDestChannels; ++i)
                if (dest[i] != nullptr) std::fill (dest[i], dest[i] + originalNum, 0.0f);
        }
    }

    return true;
}
//==============================================================================
// The writer, as JUCE's WavAudioFormatWriter and AiffAudioFormatWriter.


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
        if (at != filePosition)
        {
           #ifdef _WIN32
            if (_fseeki64 (file, at, SEEK_SET) != 0) return false;
           #else
            if (fseeko (file, (off_t) at, SEEK_SET) != 0) return false;
           #endif
            filePosition = at;
        }
        const auto done = std::fwrite (data, 1, n, file);
        filePosition += (long long) done;
        return done == n;
    }
    std::FILE* file;
    long long filePosition = 0;
};

std::unique_ptr<Writer::Sink> createFile (const File& f)
{
   #ifdef _WIN32
    auto* handle = _wfopen (f.toPath().c_str(), L"w+b");
   #else
    auto* handle = std::fopen (f.toPath().c_str(), "w+b");
   #endif
    if (handle == nullptr) return nullptr;
    return std::make_unique<FileSink> (handle);
}

// A little-endian (or big-endian) writer of a chunk's bytes, as JUCE's
// MemoryOutputStream is used to build them.
struct Bytes
{
    std::string b;
    void intLE (int v)   { for (int i = 0; i < 4; ++i) b += (char) ((uint32_t) v >> (i * 8)); }
    void intBE (int v)   { for (int i = 3; i >= 0; --i) b += (char) ((uint32_t) v >> (i * 8)); }
    void shortLE (int v) { b += (char) v; b += (char) (v >> 8); }
    void shortBE (int v) { b += (char) (v >> 8); b += (char) v; }
    void padToEven()     { if (b.size() & 1) b += '\0'; }
};

size_t roundUp4 (size_t n) { return (n + 3) & ~(size_t) 3; }

bool has (const Metadata& m, const char* key) { return m.find (key) != m.end(); }
int intOf (const Metadata& m, const String& key, const char* fallback) { return valueOf (m, key, fallback).getIntValue(); }

// JUCE's String::copyToUTF8: whole characters while they and a closing zero
// fit in the room given, then the zero.
void copyLimited (std::string& block, size_t at, const String& text, size_t room)
{
    const auto& t = text.toStdString();
    size_t used = 0, i = 0;
    const size_t limit = room - 1;
    while (i < t.size() && t[i] != 0)
    {
        const auto lead = (unsigned char) t[i];
        const size_t len = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
        if (used + len > limit) break;
        for (size_t k = 0; k < len && i + k < t.size(); ++k) block[at + used + k] = t[i + k];
        used += len;
        i += len;
    }
    if (at + used < block.size()) block[at + used] = 0;
}

void putLE32 (std::string& b, size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) b[at + (size_t) i] = (char) (v >> (i * 8)); }
void putLE16 (std::string& b, size_t at, uint16_t v) { b[at] = (char) v; b[at + 1] = (char) (v >> 8); }
void putBE16 (std::string& b, size_t at, uint16_t v) { b[at] = (char) (v >> 8); b[at + 1] = (char) v; }

std::string bextFrom (const Metadata& m)
{
    const auto history = valueOf (m, "bwav coding history");
    std::string b (roundUp4 (603 + (size_t) history.getNumBytesAsUTF8()), '\0');
    copyLimited (b, 0,   valueOf (m, "bwav description"), 257);
    copyLimited (b, 256, valueOf (m, "bwav originator"), 33);
    copyLimited (b, 288, valueOf (m, "bwav originator ref"), 33);
    copyLimited (b, 320, valueOf (m, "bwav origination date"), 11);
    copyLimited (b, 330, valueOf (m, "bwav origination time"), 9);
    const auto time = valueOf (m, "bwav time reference").getLargeIntValue();
    putLE32 (b, 338, (uint32_t) (time & 0xffffffff));
    putLE32 (b, 342, (uint32_t) (time >> 32));
    copyLimited (b, 602, history, 0x7fffffff);
    if (b[0] != 0 || b[256] != 0 || b[320] != 0 || b[330] != 0 || b[602] != 0 || time != 0) return b;
    return {};
}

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
    x.append (x.size(), '\0');   // as JUCE: even, ended, and room to grow
    return x;
}

// JUCE's IXMLChunk::createFrom: the ASWG tags (by their own names, as the reader keeps
// them) in a BWFXML document, its IXML_VERSION "3.01" unless given, written as JUCE's
// XmlElement writes, then as many zeros again (room to grow). One thing apart: JUCE puts
// the tags in its hash map's order, which differs from system to system; Kalibre's are
// in their names' order (0199 layer 7, piece 8, step d).
std::string ixmlFrom (const Metadata& m)
{
    std::unique_ptr<XmlElement> aswg;
    for (const auto& [key, value] : m)
        if (aswgKeys().count (key.toStdString()) > 0)
        {
            if (aswg == nullptr) aswg = std::make_unique<XmlElement> ("ASWG");
            auto* e = new XmlElement (key);
            e->addTextElement (value);
            aswg->addChildElement (e);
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

std::string smplFrom (const Metadata& m)
{
    const auto numLoops = std::min (64, intOf (m, "NumSampleLoops", "0"));
    std::string b (roundUp4 (60 + (size_t) std::max (0, numLoops - 1) * 24), '\0');
    const char* names[] = { "Manufacturer", "Product", "SamplePeriod", "MidiUnityNote", "MidiPitchFraction", "SmpteFormat", "SmpteOffset" };
    const char* defaults[] = { "0", "0", "0", "60", "0", "0", "0" };
    for (int i = 0; i < 7; ++i) putLE32 (b, (size_t) i * 4, (uint32_t) intOf (m, names[i], defaults[i]));
    putLE32 (b, 28, (uint32_t) numLoops);
    putLE32 (b, 32, (uint32_t) intOf (m, "SamplerData", "0"));
    const char* loopNames[] = { "Identifier", "Type", "Start", "End", "Fraction", "PlayCount" };
    for (int i = 0; i < numLoops; ++i)
        for (int k = 0; k < 6; ++k)
            putLE32 (b, 36 + (size_t) i * 24 + (size_t) k * 4, (uint32_t) intOf (m, "Loop" + String (i) + loopNames[k], "0"));
    return b;
}

std::string instFrom (const Metadata& m)
{
    if (! has (m, "LowNote") || ! has (m, "HighNote")) return {};
    std::string b (8, '\0');
    const char* names[] = { "MidiUnityNote", "Detune", "Gain", "LowNote", "HighNote", "LowVelocity", "HighVelocity" };
    const char* defaults[] = { "60", "0", "0", "0", "127", "1", "127" };
    for (int i = 0; i < 7; ++i) b[(size_t) i] = (char) (signed char) intOf (m, names[i], defaults[i]);
    return b;
}

std::string cueFrom (const Metadata& m)
{
    const int numCues = intOf (m, "NumCuePoints", "0");
    if (numCues <= 0) return {};
    std::string b (roundUp4 (28 + (size_t) (numCues - 1) * 24), '\0');
    putLE32 (b, 0, (uint32_t) numCues);
    int nextOrder = 0;
    for (int i = 0; i < numCues; ++i)
    {
        const auto prefix = "Cue" + String (i);
        const auto at = 4 + (size_t) i * 24;
        const auto order = valueOf (m, prefix + "Order", String (nextOrder)).getIntValue();
        nextOrder = std::max (nextOrder, order) + 1;
        putLE32 (b, at,      (uint32_t) intOf (m, prefix + "Identifier", "0"));
        putLE32 (b, at + 4,  (uint32_t) order);
        putLE32 (b, at + 8,  (uint32_t) intOf (m, prefix + "ChunkID", "1635017060"));   // "data", as JUCE's default
        putLE32 (b, at + 12, (uint32_t) intOf (m, prefix + "ChunkStart", "0"));
        putLE32 (b, at + 16, (uint32_t) intOf (m, prefix + "BlockStart", "0"));
        putLE32 (b, at + 20, (uint32_t) intOf (m, prefix + "Offset", "0"));
    }
    return b;
}

std::string adtlFrom (const Metadata& m)
{
    const int labels = intOf (m, "NumCueLabels", "0"), notes = intOf (m, "NumCueNotes", "0"), regions = intOf (m, "NumCueRegions", "0");
    if (labels + notes + regions <= 0) return {};
    Bytes out;
    out.intLE (chunk ("adtl"));
    auto labelOrNote = [&] (const String& prefix, int type)
    {
        const auto text = valueOf (m, prefix + "Text", prefix).toStdString();
        const int length = (int) std::strlen (text.c_str()) + 1;
        out.intLE (type);
        out.intLE (4 + length + (length & 1));
        out.intLE (intOf (m, prefix + "Identifier", "0"));
        out.b.append (text.c_str(), (size_t) length);
        out.padToEven();
    };
    for (int i = 0; i < labels; ++i) labelOrNote ("CueLabel" + String (i), chunk ("labl"));
    for (int i = 0; i < notes; ++i) labelOrNote ("CueNote" + String (i), chunk ("note"));
    for (int i = 0; i < regions; ++i)
    {
        const auto prefix = "CueRegion" + String (i);
        const auto text = valueOf (m, prefix + "Text", prefix).toStdString();
        const int length = (int) std::strlen (text.c_str()) + 1;
        out.intLE (chunk ("ltxt"));
        out.intLE (length + 20 + (length & 1));
        out.intLE (intOf (m, prefix + "Identifier", "0"));
        out.intLE (intOf (m, prefix + "SampleLength", "0"));
        out.intLE (intOf (m, prefix + "Purpose", "0"));
        out.shortLE (intOf (m, prefix + "Country", "0"));
        out.shortLE (intOf (m, prefix + "Language", "0"));
        out.shortLE (intOf (m, prefix + "Dialect", "0"));
        out.shortLE (intOf (m, prefix + "CodePage", "0"));
        out.b.append (text.c_str(), (size_t) length);
        out.padToEven();
    }
    return out.b;
}

std::string infoFrom (const Metadata& m)
{
    Bytes out;
    out.intLE (chunk ("INFO"));
    bool any = false;
    for (auto* type : riffInfoTypes)
    {
        const auto value = valueOf (m, type);
        if (value.isEmpty()) continue;
        const auto& text = value.toStdString();
        const int length = (int) std::strlen (text.c_str()) + 1;
        out.intLE (chunk (type));
        out.intLE (length + (length & 1));
        out.b.append (text.c_str(), (size_t) length);
        out.padToEven();
        any = true;
    }
    return any ? out.b : std::string();
}

std::string acidFrom (const Metadata& m)
{
    auto flag = [&m] (const char* name, uint32_t bit) { return valueOf (m, name).getIntValue() != 0 ? bit : 0u; };
    const uint32_t flags = flag ("acid one shot", 0x01) | flag ("acid root set", 0x02) | flag ("acid stretch", 0x04)
                         | flag ("acid disk based", 0x08) | flag ("acidizer flag", 0x10);
    const uint16_t rootNote = valueOf (m, "acid root set").getIntValue() != 0 ? (uint16_t) valueOf (m, "acid root note").getIntValue() : 0;
    const auto beats = (uint32_t) valueOf (m, "acid beats").getIntValue();
    const auto denominator = (uint16_t) valueOf (m, "acid denominator").getIntValue();
    const auto numerator = (uint16_t) valueOf (m, "acid numerator").getIntValue();
    float tempo = 0;
    if (has (m, "acid tempo")) tempo = valueOf (m, "acid tempo").getFloatValue();
    if (flags == 0 && rootNote == 0 && beats == 0 && denominator == 0 && numerator == 0) return {};
    std::string b (24, '\0');
    putLE32 (b, 0, flags);
    putLE16 (b, 4, rootNote);
    putLE32 (b, 12, beats);
    putLE16 (b, 16, denominator);
    putLE16 (b, 18, numerator);
    uint32_t bits;
    std::memcpy (&bits, &tempo, 4);
    putLE32 (b, 20, bits);
    return b;
}

std::string trknFrom (const Metadata& m)
{
    const auto s = valueOf (m, "tracktion loop info");
    if (s.isEmpty()) return {};
    std::string b (s.toStdString().c_str());
    b += '\0';
    if (b.size() & 1) b += '\0';
    return b;
}

// AIFF's markers, comments and instrument (JUCE's MarkChunk, COMTChunk, InstChunk).
std::string markFrom (const Metadata& m)
{
    const int numCues = intOf (m, "NumCuePoints", "0");
    if (numCues <= 0) return {};
    Bytes out;
    out.shortBE (numCues);
    const int numLabels = intOf (m, "NumCueLabels", "0");
    bool zeroIds = false;   // zero is a WAV cue's identifier, not an AIFF's
    for (auto& [key, value] : m)
        if (! key.startsWith ("CueNote") && key.startsWith ("Cue") && key.contains ("Identifier") && value.getIntValue() == 0)
            zeroIds = true;
    const int idOffset = zeroIds ? 1 : 0;
    for (int i = 0; i < numCues; ++i)
    {
        const auto prefix = "Cue" + String (i);
        const int identifier = idOffset + intOf (m, prefix + "Identifier", "1");
        const int offset = intOf (m, prefix + "Offset", "0");
        auto label = "CueLabel" + String (i);
        for (int l = 0; l < numLabels; ++l)
        {
            const auto labelPrefix = "CueLabel" + String (l);
            if (idOffset + intOf (m, labelPrefix + "Identifier", "1") == identifier)
            {
                label = valueOf (m, labelPrefix + "Text", label);
                break;
            }
        }
        out.shortBE (identifier);
        out.intBE (offset);
        const auto& text = label.toStdString();
        const auto length = std::min<size_t> (254, std::strlen (text.c_str()));
        out.b += (char) (length + 1);
        out.b.append (text.c_str(), length);
        out.b += '\0';
        out.padToEven();
    }
    return out.b;
}

std::string comtFrom (const Metadata& m)
{
    const int numNotes = intOf (m, "NumCueNotes", "0");
    if (numNotes <= 0) return {};
    Bytes out;
    out.shortBE (numNotes);
    for (int i = 0; i < numNotes; ++i)
    {
        const auto prefix = "CueNote" + String (i);
        out.intBE (intOf (m, prefix + "TimeStamp", "0"));
        out.shortBE (intOf (m, prefix + "Identifier", "0"));
        const std::string text = valueOf (m, prefix + "Text").toStdString();
        const auto length = std::min<size_t> (std::strlen (text.c_str()), 65534);
        out.shortBE ((int) length + 1);
        out.b.append (text.c_str(), length);
        out.b += '\0';
        out.padToEven();
    }
    return out.b;
}

std::string aiffInstFrom (const Metadata& m)
{
    if (! has (m, "MidiUnityNote")) return {};
    std::string b (20, '\0');
    b[0] = (char) (signed char) intOf (m, "MidiUnityNote", "60");
    b[1] = (char) (signed char) intOf (m, "Detune", "0");
    b[2] = (char) (signed char) intOf (m, "LowNote", "0");
    b[3] = (char) (signed char) intOf (m, "HighNote", "127");
    b[4] = (char) (signed char) intOf (m, "LowVelocity", "1");
    b[5] = (char) (signed char) intOf (m, "HighVelocity", "127");
    putBE16 (b, 6,  (uint16_t) intOf (m, "Gain", "0"));
    putBE16 (b, 8,  (uint16_t) intOf (m, "Loop0Type", "0"));
    putBE16 (b, 10, (uint16_t) intOf (m, "Loop0StartIdentifier", "0"));
    putBE16 (b, 12, (uint16_t) intOf (m, "Loop0EndIdentifier", "0"));
    putBE16 (b, 14, (uint16_t) intOf (m, "Loop1Type", "0"));
    putBE16 (b, 16, (uint16_t) intOf (m, "Loop1StartIdentifier", "0"));
    putBE16 (b, 18, (uint16_t) intOf (m, "Loop1EndIdentifier", "0"));
    return b;
}

// WAV's speaker mask for JUCE's default layout of each channel count: none
// for mono, stereo and more than eight (discrete); otherwise LCR, quad, 5.0,
// 5.1, 7.0 SDDS, 7.1 SDDS.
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
} // namespace

Writer::Writer() = default;

Writer::~Writer()
{
    if (encoder != nullptr)
    {
        encoder.reset();   // finishes the file, then the sink closes it
        return;
    }
    if (sink != nullptr)
    {
        if (isAiff && (bytesWritten & 1) != 0) sink->writeByte (0);
        writeHeader();
    }
}

std::unique_ptr<Writer> Writer::wav (const File& f, const WriterOptions& o)                { return make (createFile (f), o, false); }
std::unique_ptr<Writer> Writer::aiff (const File& f, const WriterOptions& o)               { return make (createFile (f), o, true); }
std::unique_ptr<Writer> Writer::wavInMemory (std::string& bytes, const WriterOptions& o)  { return make (std::make_unique<MemorySink> (bytes), o, false); }
std::unique_ptr<Writer> Writer::aiffInMemory (std::string& bytes, const WriterOptions& o) { return make (std::make_unique<MemorySink> (bytes), o, true); }

std::unique_ptr<Writer> Writer::flac (const File& f, const WriterOptions& o)               { return makeFlac (createFile (f), o); }
std::unique_ptr<Writer> Writer::flacInMemory (std::string& bytes, const WriterOptions& o)  { return makeFlac (std::make_unique<MemorySink> (bytes), o); }

std::unique_ptr<Writer> Writer::makeFlac (std::unique_ptr<Sink> sink, const WriterOptions& o)
{
    // FlacAudioFormat::createWriterFor: 16 or 24 bits, and an encoder that starts.
    if (sink == nullptr || ! (o.bitsPerSample == 16 || o.bitsPerSample == 24)) return nullptr;
    // The encoder first: a writer refused leaves nothing in the sink (a Writer let go
    // without one would write a WAV header as it closed).
    auto encoder = makeFlacEncoder (*sink, o);
    if (encoder == nullptr) return nullptr;
    std::unique_ptr<Writer> w (new Writer());
    w->sink = std::move (sink);
    w->numChannels = (unsigned int) std::max (0, o.numChannels);
    w->bitsPerSample = (unsigned int) o.bitsPerSample;
    w->sampleRate = o.sampleRate;
    w->encoder = std::move (encoder);
    return w;
}

std::unique_ptr<Writer> Writer::oggVorbis (const File& f, const WriterOptions& o)              { return makeEncoded (createFile (f), o, false); }
std::unique_ptr<Writer> Writer::oggVorbisInMemory (std::string& bytes, const WriterOptions& o) { return makeEncoded (std::make_unique<MemorySink> (bytes), o, false); }
std::unique_ptr<Writer> Writer::opus (const File& f, const WriterOptions& o)                   { return makeEncoded (createFile (f), o, true); }
std::unique_ptr<Writer> Writer::opusInMemory (std::string& bytes, const WriterOptions& o)      { return makeEncoded (std::make_unique<MemorySink> (bytes), o, true); }

std::unique_ptr<Writer> Writer::makeEncoded (std::unique_ptr<Sink> sink, const WriterOptions& o, bool asOpus)
{
    // OggVorbisAudioFormat's and OpusAudioFormat's createWriterFor: whatever the encoder
    // takes. Whole numbers in, as JUCE's AudioFormatWriter gives them.
    if (sink == nullptr) return nullptr;
    auto encoder = asOpus ? makeOpusEncoder (*sink, o) : makeOggVorbisEncoder (*sink, o);   // first, as makeFlac's
    if (encoder == nullptr) return nullptr;
    std::unique_ptr<Writer> w (new Writer());
    w->sink = std::move (sink);
    w->numChannels = (unsigned int) std::max (0, o.numChannels);
    w->bitsPerSample = (unsigned int) std::max (0, o.bitsPerSample);
    w->sampleRate = o.sampleRate;
    w->encoder = std::move (encoder);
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

std::unique_ptr<Writer> Writer::make (std::unique_ptr<Sink> sink, const WriterOptions& o, bool aiff)
{
    if (sink == nullptr) return nullptr;
    const int bits = o.bitsPerSample;
    if (! (bits == 8 || bits == 16 || bits == 24 || (bits == 32 && ! aiff))) return nullptr;
    if (o.numChannels <= 0 || o.numChannels > 65535) return nullptr;
    if (! aiff)
    {
        const auto bytesPerFrame = (long long) o.numChannels * bits / 8;
        if (bytesPerFrame > 65535 || (double) bytesPerFrame * o.sampleRate > 4294967295.0) return nullptr;
    }

    std::unique_ptr<Writer> w (new Writer());
    w->sink = std::move (sink);
    w->isAiff = aiff;
    w->numChannels = (unsigned int) o.numChannels;
    w->bitsPerSample = (unsigned int) bits;
    w->sampleRate = o.sampleRate;
    w->floating = ! aiff && bits == 32 && o.sampleFormat != WriterOptions::SampleFormat::integral;
    const auto& m = o.metadata;

    if (aiff)
    {
        if (! m.empty())
        {
            w->mark = markFrom (m);
            w->comt = comtFrom (m);
            w->inst = aiffInstFrom (m);
        }
    }
    else
    {
        w->channelMask = wavChannelMask (o.numChannels);
        if (! m.empty())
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

    w->writeHeader();
    return w;
}

void Writer::writeHeader()
{
    auto& out = *sink;

    if (isAiff)
    {
        out.position = 0;
        auto chunkBytes = [] (const std::string& c) { return c.empty() ? 0 : (int) c.size() + 8; };
        const int headerLen = 54 + chunkBytes (mark) + chunkBytes (comt) + chunkBytes (inst);
        int audioBytes = (int) (lengthInSamples * ((bitsPerSample * numChannels) / 8));
        audioBytes += (audioBytes & 1);

        out.intLE (chunk ("FORM"));
        out.intBE (headerLen + audioBytes - 8);
        out.intLE (chunk ("AIFF"));
        out.intLE (chunk ("COMM"));
        out.intBE (18);
        out.shortBE ((int) numChannels);
        out.intBE ((int) lengthInSamples);
        out.shortBE ((int) bitsPerSample);

        unsigned char rate[10] {};
        if (sampleRate <= 1) { rate[0] = 0x3f; rate[1] = 0xff; rate[2] = 0x80; }
        else
        {
            uint32_t mask = 0x40000000;
            rate[0] = 0x40;
            if (sampleRate >= (double) mask) rate[1] = 0x1d;
            else
            {
                auto n = (uint32_t) (int) sampleRate;
                int i;
                for (i = 0; i <= 32; ++i)
                {
                    if ((n & mask) != 0) break;
                    mask >>= 1;
                }
                n = i + 1 >= 32 ? 0 : n << (i + 1);
                rate[1] = (unsigned char) (29 - i);
                rate[2] = (unsigned char) (n >> 24);
                rate[3] = (unsigned char) (n >> 16);
                rate[4] = (unsigned char) (n >> 8);
                rate[5] = (unsigned char) n;
            }
        }
        out.write (rate, 10);

        auto chunkOut = [&out] (const char* name, const std::string& c)
        {
            if (c.empty()) return;
            out.intLE (chunk (name));
            out.intBE ((int) c.size());
            out.write (c);
        };
        chunkOut ("MARK", mark);
        chunkOut ("COMT", comt);
        chunkOut ("INST", inst);
        out.intLE (chunk ("SSND"));
        out.intBE (audioBytes + 8);
        out.intLE (0);
        out.intLE (0);
        return;
    }

    if ((bytesWritten & 1) != 0) out.writeByte (0);   // pad to an even length
    out.position = 0;

    const auto bytesPerFrame = (unsigned long long) (numChannels * bitsPerSample / 8);
    const auto audioDataSize = bytesPerFrame * lengthInSamples;
    const bool isRF64 = bytesWritten >= 0x100000000ULL;
    const bool isWaveFmtEx = isRF64 || channelMask != 0;
    auto chunkBytes = [] (const std::string& c) { return c.empty() ? (size_t) 0 : 8 + c.size(); };

    auto riffChunkSize = (long long) (4 + 8 + 40 + 8 + audioDataSize + (audioDataSize & 1)
                                      + chunkBytes (bext) + chunkBytes (ixml) + chunkBytes (axml) + chunkBytes (smpl)
                                      + chunkBytes (inst) + chunkBytes (cue) + chunkBytes (list) + chunkBytes (listInfo)
                                      + chunkBytes (acid) + chunkBytes (trkn) + (8 + 28));
    riffChunkSize += (riffChunkSize & 1);

    out.intLE (chunk (isRF64 ? "RF64" : "RIFF"));
    out.intLE (isRF64 ? -1 : (int) riffChunkSize);
    out.intLE (chunk ("WAVE"));

    if (! isRF64)
    {
        // JUCE's padding, so the header is the same size whether it ends RIFF or RF64.
        out.intLE (chunk ("JUNK"));
        out.intLE (28 + (isWaveFmtEx ? 0 : 24));
        out.writeZeros ((size_t) (28 + (isWaveFmtEx ? 0 : 24)));
    }
    else
    {
        out.intLE (chunk ("ds64"));
        out.intLE (28);
        out.int64LE (riffChunkSize);
        out.int64LE ((long long) audioDataSize);
        out.writeZeros (12);
    }

    if (isWaveFmtEx)
    {
        out.intLE (chunk ("fmt "));
        out.intLE (40);
        out.shortLE (0xfffe);
    }
    else
    {
        out.intLE (chunk ("fmt "));
        out.intLE (16);
        out.shortLE (floating ? 3 : 1);
    }

    out.shortLE ((int) numChannels);
    out.intLE ((int) sampleRate);
    out.intLE ((int) (uint32_t) ((double) bytesPerFrame * sampleRate));
    out.shortLE ((int) bytesPerFrame);
    out.shortLE ((int) bitsPerSample);

    if (isWaveFmtEx)
    {
        static const unsigned char tail[8] = { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 };
        out.shortLE (22);
        out.shortLE ((int) bitsPerSample);
        out.intLE (channelMask);
        out.intLE (floating ? 3 : 1);
        out.shortLE (0);
        out.shortLE (0x10);
        out.write (tail, 8);
    }

    auto chunkOut = [&out] (const std::string& c, const char* name, int size = 0)
    {
        if (c.empty()) return;
        out.intLE (chunk (name));
        out.intLE (size != 0 ? size : (int) c.size());
        out.write (c);
    };
    chunkOut (bext, "bext");
    chunkOut (ixml, "iXML");
    chunkOut (axml, "axml");
    chunkOut (smpl, "smpl");
    chunkOut (inst, "inst", 7);   // JUCE says seven bytes and writes eight
    chunkOut (cue, "cue ");
    chunkOut (list, "LIST");
    chunkOut (listInfo, "LIST");
    chunkOut (acid, "acid");
    chunkOut (trkn, "Trkn");

    out.intLE (chunk ("data"));
    out.intLE (isRF64 ? -1 : (int) (lengthInSamples * bytesPerFrame));
}

bool Writer::flush()
{
    if (encoder != nullptr) return encoder->flush();
    const auto end = sink->position;
    writeHeader();
    sink->position = end;
    return true;
}

bool Writer::writeInts (const int* const* data, int numSamples)
{
    if (failed) return false;
    if (encoder != nullptr)
    {
        if (numSamples <= 0) return true;
        if (! encoder->writeInts (data, numSamples)) return false;
        lengthInSamples += (unsigned long long) numSamples;
        return true;
    }
    const auto bytesPerSample = (size_t) bitsPerSample / 8;
    const auto bytes = numChannels * (size_t) numSamples * bitsPerSample / 8;
    block.resize (bytes);

    // As JUCE's WriteHelper: a null channel, and every one after it, is silence.
    const int* const* source = data;
    for (unsigned int ch = 0; ch < numChannels; ++ch)
    {
        unsigned char* d = block.data() + ch * bytesPerSample;
        const int* s = *source;
        if (s != nullptr) ++source;
        for (int i = 0; i < numSamples; ++i, d += numChannels * bytesPerSample)
        {
            const int32_t v = s != nullptr ? s[i] : 0;
            const auto u = (uint32_t) v;
            switch (bitsPerSample)
            {
                case 8:  d[0] = isAiff ? (unsigned char) (v >> 24) : (unsigned char) (128 + (v >> 24)); break;
                case 16: if (isAiff) { d[0] = (unsigned char) (u >> 24); d[1] = (unsigned char) (u >> 16); }
                         else        { d[0] = (unsigned char) (u >> 16); d[1] = (unsigned char) (u >> 24); }
                         break;
                case 24: if (isAiff) { d[0] = (unsigned char) (u >> 24); d[1] = (unsigned char) (u >> 16); d[2] = (unsigned char) (u >> 8); }
                         else        { d[0] = (unsigned char) (u >> 8);  d[1] = (unsigned char) (u >> 16); d[2] = (unsigned char) (u >> 24); }
                         break;
                default: if (isAiff) { d[0] = (unsigned char) (u >> 24); d[1] = (unsigned char) (u >> 16); d[2] = (unsigned char) (u >> 8); d[3] = (unsigned char) u; }
                         else        { d[0] = (unsigned char) u; d[1] = (unsigned char) (u >> 8); d[2] = (unsigned char) (u >> 16); d[3] = (unsigned char) (u >> 24); }
                         break;
            }
        }
    }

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
    if (numSourceChannels <= 0) return false;

    if (encoder != nullptr && encoder->takesFloats())
    {
        if (! encoder->writeFloats (channels, numSourceChannels, numSamples)) return false;
        lengthInSamples += (unsigned long long) numSamples;
        return true;
    }

    std::vector<const int*> chans ((size_t) numSourceChannels + 1, nullptr);

    if (floating)
    {
        // The floats' own bits, as JUCE passes them through its int path.
        for (int i = 0; i < numSourceChannels; ++i) chans[(size_t) i] = reinterpret_cast<const int*> (channels[i]);
        return writeInts (chans.data(), numSamples);
    }

    const int maxSamples = std::max (4096, numSourceChannels) / numSourceChannels;
    scratch.resize ((size_t) maxSamples * (size_t) numSourceChannels);
    int start = 0;
    while (numSamples > 0)
    {
        const int n = std::min (numSamples, maxSamples);
        for (int c = 0; c < numSourceChannels; ++c)
        {
            int* d = scratch.data() + (size_t) c * (size_t) maxSamples;
            chans[(size_t) c] = d;
            const float* s = channels[c] + start;
            for (int i = 0; i < n; ++i)
            {
                const double x = s[i];
                d[i] = x <= -1.0 ? std::numeric_limits<int>::min()
                     : x >= 1.0  ? std::numeric_limits<int>::max()
                                 : (int) std::nearbyint (std::numeric_limits<int>::max() * x);   // JUCE's roundToInt
            }
        }
        if (! writeInts (chans.data(), n)) return false;
        start += n;
        numSamples -= n;
    }
    return true;
}
} // namespace kf::audio
