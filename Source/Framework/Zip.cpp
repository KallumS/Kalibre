// kf's archives (decision 0199, layer 6, piece 4; written again for Kalibre, 0201): zlib's
// streams and zip files read and written, on Kalibre's own copy of zlib, by the rules in
// Zip.h and docs/framework/zip.md.
#include "Zip.h"

#include "KfZlibSettings.h"
#include "zlib/zlib.h"

#include <algorithm>
#include <cstring>
#include <filesystem>

namespace kf
{

//==============================================================================
// Squeezing: zlib's deflate, its output written on in 32 KB parts.

struct GZIPCompressorOutputStream::Helper
{
    Helper (int compressionLevel, int windowBits)
        : level (compressionLevel >= 0 && compressionLevel <= 9 ? compressionLevel : Z_DEFAULT_COMPRESSION)
    {
        std::memset (&z, 0, sizeof (z));
        valid = deflateInit2 (&z, level, Z_DEFLATED, windowBits == 0 ? MAX_WBITS : windowBits, 8, Z_DEFAULT_STRATEGY) == Z_OK;
    }

    ~Helper()
    {
        if (valid) deflateEnd (&z);
    }

    bool squeeze (const unsigned char* bytes, std::size_t count, OutputStream& out)
    {
        while (count > 0)
            if (! step (bytes, count, out, Z_NO_FLUSH)) return false;
        return true;
    }

    void finish (OutputStream& out)
    {
        const unsigned char* none = nullptr;
        std::size_t count = 0;
        while (! finished)
            if (! step (none, count, out, Z_FINISH) && ! valid) return;
    }

    // One call of zlib's over what's left of the input, its output written on. The very
    // first call sets the level again (changing nothing) where the rest deflate: so the
    // bytes are the same as Kalibre's zips always had.
    bool step (const unsigned char*& bytes, std::size_t& count, OutputStream& out, int flush)
    {
        if (! valid) return false;
        z.next_in = bytes;
        z.avail_in = (uInt) count;
        z.next_out = part;
        z.avail_out = (uInt) sizeof (part);
        const int said = firstCall ? deflateParams (&z, level, Z_DEFAULT_STRATEGY) : deflate (&z, flush);
        firstCall = false;
        if (said == Z_STREAM_END) finished = true;
        else if (said != Z_OK) return false;
        bytes += count - z.avail_in;
        count = z.avail_in;
        const auto made = sizeof (part) - z.avail_out;
        return made == 0 || out.write (part, made);
    }

    z_stream z;
    const int level;
    bool valid = false, firstCall = true, finished = false;
    Bytef part[32768];
};

GZIPCompressorOutputStream::GZIPCompressorOutputStream (OutputStream& d, int compressionLevel, int windowBits)
    : destination (d), helper (std::make_unique<Helper> (compressionLevel, windowBits))
{
}

GZIPCompressorOutputStream::~GZIPCompressorOutputStream() { flush(); }

void GZIPCompressorOutputStream::flush()
{
    helper->finish (destination);
    destination.flush();
}

bool GZIPCompressorOutputStream::write (const void* bytes, std::size_t count)
{
    return ! helper->finished && helper->squeeze (static_cast<const unsigned char*> (bytes), count, destination);
}

//==============================================================================
// Unsqueezing: zlib's inflate over the source's bytes, 32 KB read at a time.

namespace
{
constexpr int sourcePart = 32768;
}

struct GZIPDecompressorInputStream::Helper
{
    explicit Helper (Format format)
    {
        std::memset (&z, 0, sizeof (z));
        const int bits = format == deflateFormat ? -MAX_WBITS : format == gzipFormat ? (MAX_WBITS | 16) : MAX_WBITS;
        valid = inflateInit2 (&z, bits) == Z_OK;
        finished = broken = ! valid;
    }

    ~Helper()
    {
        if (valid) inflateEnd (&z);
    }

    bool wantsInput() const noexcept { return left == 0; }

    void give (unsigned char* bytes, std::size_t count) noexcept
    {
        input = bytes;
        left = count;
    }

    // As much as one inflate gives into `into`: how many bytes. On a fault, what came out
    // before it is kept.
    int step (unsigned char* into, unsigned int room)
    {
        if (! valid || input == nullptr || finished) return 0;
        z.next_in = input;
        z.avail_in = (uInt) left;
        z.next_out = into;
        z.avail_out = room;
        const int said = inflate (&z, Z_PARTIAL_FLUSH);
        const int made = (int) (room - z.avail_out);
        const auto usedUp = [this] { input += left - z.avail_in; left = z.avail_in; };
        switch (said)
        {
            case Z_STREAM_END: finished = true; usedUp(); return made;
            case Z_OK:         usedUp(); return made;
            case Z_NEED_DICT:  wantsDictionary = true; usedUp(); return 0;
            case Z_DATA_ERROR:
            case Z_MEM_ERROR:  broken = true; return made;
            default:           return 0;
        }
    }

    z_stream z;
    unsigned char* input = nullptr;
    std::size_t left = 0;
    bool valid = false, finished = true, broken = true, wantsDictionary = false;
};

GZIPDecompressorInputStream::GZIPDecompressorInputStream (InputStream& s, Format f, std::int64_t length)
    : source (s), uncompressedLength (length), format (f), sourceStart (s.getPosition()),
      buffer ((std::size_t) sourcePart), helper (std::make_unique<Helper> (f))
{
}

GZIPDecompressorInputStream::GZIPDecompressorInputStream (std::unique_ptr<InputStream> s, Format f, std::int64_t length)
    : kept (std::move (s)), source (*kept), uncompressedLength (length), format (f), sourceStart (kept->getPosition()),
      buffer ((std::size_t) sourcePart), helper (std::make_unique<Helper> (f))
{
}

GZIPDecompressorInputStream::~GZIPDecompressorInputStream() = default;

bool GZIPDecompressorInputStream::reachedEnd() const noexcept { return helper->finished && ! helper->broken; }

bool GZIPDecompressorInputStream::isExhausted() { return helper->broken || helper->finished || atEnd; }

int GZIPDecompressorInputStream::read (void* destination, int wanted)
{
    if (wanted <= 0 || atEnd) return 0;
    auto* into = static_cast<unsigned char*> (destination);
    int given = 0;
    while (! helper->broken)
    {
        const int made = helper->step (into, (unsigned int) (wanted - given));
        position += made;
        given += made;
        into += made;
        if (given >= wanted) return given;
        if (made > 0) continue;
        if (helper->finished || helper->wantsDictionary)
        {
            atEnd = true;
            return given;
        }
        if (! helper->wantsInput()) continue;
        const int got = source.read (buffer.data(), sourcePart);
        if (got <= 0)
        {
            atEnd = true;
            return given;
        }
        helper->give (buffer.data(), (std::size_t) got);
    }
    return given;
}

// Back means from the start again; on is read and dropped.
bool GZIPDecompressorInputStream::setPosition (std::int64_t to)
{
    if (to < position)
    {
        helper = std::make_unique<Helper> (format);
        source.setPosition (sourceStart);
        position = 0;
        atEnd = false;
    }
    skipNextBytes (to - position);
    return true;
}

//==============================================================================

std::string zlib::compressData (const void* data, std::size_t size, int compressionLevel, int windowBits)
{
    std::string squeezed;
    {
        MemoryOutputStream into (squeezed, false);
        GZIPCompressorOutputStream (into, compressionLevel, windowBits).write (data, size);
    }
    return squeezed;
}

bool zlib::decompressData (const void* data, std::size_t size, std::string& bytes, GZIPDecompressorInputStream::Format format, std::int64_t most)
{
    MemoryInputStream from (data, size, false);
    GZIPDecompressorInputStream unsqueezed (from, format);
    const auto got = (std::int64_t) unsqueezed.readIntoString (bytes, most);
    return unsqueezed.reachedEnd() || (most >= 0 && got == most);
}

//==============================================================================
// Reading a zip

namespace
{
constexpr std::uint32_t localHeaderMark = 0x04034b50, directoryMark = 0x02014b50, endMark = 0x06054b50;

std::uint16_t word16 (const char* p)
{
    const auto* b = reinterpret_cast<const unsigned char*> (p);
    return (std::uint16_t) (b[0] | b[1] << 8);
}

std::uint32_t word32 (const char* p)
{
    const auto* b = reinterpret_cast<const unsigned char*> (p);
    return (std::uint32_t) b[0] | (std::uint32_t) b[1] << 8 | (std::uint32_t) b[2] << 16 | (std::uint32_t) b[3] << 24;
}

// The end record looked for back from the end, 22 bytes at a time (each piece with the
// first 4 of the one after, for a mark across them), up to 1 MB back. Where the directory
// starts (4 earlier if it says 4 too far, as some zips do) and how many entries; 0 if none.
std::int64_t directoryStart (InputStream& in, int& entryCount)
{
    auto at = in.getTotalLength();
    const auto lowest = std::max<std::int64_t> (0, at - 1048576);
    char piece[32] = {};
    while (at > lowest)
    {
        at = std::max<std::int64_t> (0, at - 22);
        in.setPosition (at);
        std::memcpy (piece + 22, piece, 4);
        if (in.read (piece, 22) != 22) return 0;
        for (int i = 0; i < 22; ++i)
        {
            if (word32 (piece + i) != endMark) continue;
            in.setPosition (at + i);
            in.read (piece, 22);
            entryCount = word16 (piece + 10);
            auto start = (std::int64_t) word32 (piece + 16);
            if (start >= 4)
            {
                in.setPosition (start);
                if ((std::uint32_t) in.readInt() != directoryMark)
                {
                    in.setPosition (start - 4);
                    if ((std::uint32_t) in.readInt() == directoryMark) start -= 4;
                }
            }
            return start;
        }
    }
    return 0;
}

// Zip's date and time (two seconds a step), as the computer's own time.
Time fromDos (std::uint16_t time, std::uint16_t date)
{
    return Time (1980 + (date >> 9), ((date >> 5) & 15) - 1, date & 31, time >> 11, (time >> 5) & 63, (time & 31) * 2);
}
} // namespace

// An entry as the directory has it.
struct ZipFile::Holder
{
    Holder (const char* record, int nameLength)
    {
        compressed = word16 (record + 10) != 0;
        entry.fileTime = fromDos (word16 (record + 12), word16 (record + 14));
        compressedSize = word32 (record + 20);
        entry.uncompressedSize = word32 (record + 24);
        entry.externalFileAttributes = word32 (record + 38);
        entry.isSymbolicLink = (entry.externalFileAttributes >> 28 & 0xf) == 0xa;
        streamOffset = word32 (record + 42);
        entry.filename = String::fromUTF8 (record + 46, nameLength);
    }

    ZipEntry entry;
    std::int64_t streamOffset = 0, compressedSize = 0;
    bool compressed = false;
};

// One entry's bytes as stored, past its local header, from its own reader of the zip.
struct ZipFile::EntryStream final : public InputStream
{
    EntryStream (std::unique_ptr<InputStream> zip, const Holder& h) : source (std::move (zip)), holder (h)
    {
        char header[30];
        if (source != nullptr && source->setPosition (h.streamOffset) && source->read (header, 30) == 30 && word32 (header) == localHeaderMark)
            headerSize = 30 + word16 (header + 26) + word16 (header + 28);
    }

    std::int64_t getTotalLength() override { return holder.compressedSize; }
    bool isExhausted() override { return headerSize <= 0 || position >= holder.compressedSize; }
    std::int64_t getPosition() override { return position; }

    bool setPosition (std::int64_t to) override
    {
        position = std::clamp<std::int64_t> (to, 0, holder.compressedSize);
        return true;
    }

    int read (void* into, int wanted) override
    {
        if (headerSize <= 0 || source == nullptr) return 0;
        const auto count = (int) std::min<std::int64_t> (wanted, holder.compressedSize - position);
        if (count <= 0) return 0;
        source->setPosition (holder.streamOffset + headerSize + position);
        const int got = source->read (into, count);
        position += got;
        return got;
    }

    std::unique_ptr<InputStream> source;
    const Holder holder;
    std::int64_t position = 0;
    int headerSize = 0;
};

ZipFile::ZipFile (const File& f) : file (f) { init(); }
ZipFile::ZipFile (std::string bytes) : memory (std::make_shared<const std::string> (std::move (bytes))) { init(); }
ZipFile::~ZipFile() = default;

std::unique_ptr<InputStream> ZipFile::openSource() const
{
    if (memory != nullptr) return std::make_unique<MemoryInputStream> (memory->data(), memory->size(), false);
    auto read = std::make_unique<FileInputStream> (file);
    return read->failedToOpen() ? nullptr : std::move (read);
}

// The directory read whole, each entry's record in turn, stopping at one that runs past it.
void ZipFile::init()
{
    const auto in = openSource();
    if (in == nullptr) return;
    int count = 0;
    const auto start = directoryStart (*in, count);
    const auto total = in->getTotalLength();
    if (start < 0 || start >= total) return;
    const auto length = (std::size_t) (total - start);
    std::string directory;
    in->setPosition (start);
    if (in->readIntoString (directory, (std::int64_t) length) != length) return;
    std::size_t at = 0;
    for (int i = 0; i < count && at + 46 <= length; ++i)
    {
        const char* const record = directory.data() + at;
        const std::size_t nameLength = word16 (record + 28);
        if (at + 46 + nameLength > length) return;
        entries.push_back (std::make_unique<Holder> (record, (int) nameLength));
        at += 46 + nameLength + word16 (record + 30) + word16 (record + 32);
    }
}

const ZipFile::ZipEntry* ZipFile::getEntry (int index) const noexcept
{
    return index >= 0 && index < getNumEntries() ? &entries[(std::size_t) index]->entry : nullptr;
}

int ZipFile::getIndexOfFileName (const String& name, bool ignoreCase) const noexcept
{
    const auto found = std::find_if (entries.begin(), entries.end(), [&] (const auto& h)
    {
        return ignoreCase ? h->entry.filename.equalsIgnoreCase (name) : h->entry.filename == name;
    });
    return found == entries.end() ? -1 : (int) (found - entries.begin());
}

const ZipFile::ZipEntry* ZipFile::getEntry (const String& name, bool ignoreCase) const noexcept
{
    return getEntry (getIndexOfFileName (name, ignoreCase));
}

void ZipFile::sortEntriesByFilename()
{
    std::sort (entries.begin(), entries.end(), [] (const auto& a, const auto& b) { return a->entry.filename < b->entry.filename; });
}

std::unique_ptr<InputStream> ZipFile::createStreamForEntry (int index)
{
    if (getEntry (index) == nullptr) return nullptr;
    const auto& holder = *entries[(std::size_t) index];
    auto stored = std::make_unique<EntryStream> (openSource(), holder);
    if (! holder.compressed) return stored;
    return std::make_unique<GZIPDecompressorInputStream> (std::move (stored), GZIPDecompressorInputStream::deflateFormat,
                                                          holder.entry.uncompressedSize);
}

std::unique_ptr<InputStream> ZipFile::createStreamForEntry (const ZipEntry& e)
{
    const auto found = std::find_if (entries.begin(), entries.end(), [&e] (const auto& h) { return &h->entry == &e; });
    return found == entries.end() ? nullptr : createStreamForEntry ((int) (found - entries.begin()));
}

//==============================================================================
// Writing a zip: each entry's local header and bytes, then the directory, then its end.

struct ZipFile::Builder::Item
{
    Item (const File& f, std::string b, bool fromBytes, int compression, const String& path, Time t)
        : file (f), bytes (std::move (b)), isBytes (fromBytes), storedPathname (path), fileTime (t), compressionLevel (compression),
          symbolicLink (! fromBytes && f.exists() && f.isSymbolicLink())
    {
    }

    bool squeezed() const { return ! symbolicLink && compressionLevel > 0; }

    // A link is stored as where it points ('/' between folders); its size counted in
    // characters and its checksum over that many bytes, as Kalibre's zips always had.
    void storeLink (OutputStream& into)
    {
        std::error_code ignored;
        const auto target = std::filesystem::read_symlink (file.toPath(), ignored).u8string();
        const auto where = String (std::string (target.begin(), target.end())).replaceCharacter (File::getSeparatorChar(), U'/');
        uncompressedSize = where.length();
        checksum = z_crc32 (0, (const Bytef*) where.toRawUTF8(), (uInt) uncompressedSize);
        into.writeText (where);
    }

    // The bytes or the file, 4 KB at a time (so zlib sees the same pieces), with their checksum.
    bool copySource (OutputStream& into)
    {
        std::unique_ptr<InputStream> from;
        if (isBytes) from = std::make_unique<MemoryInputStream> (bytes, false);
        else
        {
            auto read = std::make_unique<FileInputStream> (file);
            if (read->failedToOpen()) return false;
            from = std::move (read);
        }
        checksum = 0;
        uncompressedSize = 0;
        unsigned char part[4096];
        while (! from->isExhausted())
        {
            const int got = from->read (part, (int) sizeof (part));
            if (got < 0) return false;
            if (got == 0) break;   // a file that went short
            checksum = z_crc32 (checksum, part, (uInt) got);
            into.write (part, (std::size_t) got);
            uncompressedSize += got;
        }
        return true;
    }

    bool writeData (OutputStream& target, std::int64_t zipStart)
    {
        std::string stored;
        {
            MemoryOutputStream into (stored, false);
            if (symbolicLink) storeLink (into);
            else if (squeezed())
            {
                GZIPCompressorOutputStream squeezer (into, compressionLevel, GZIPCompressorOutputStream::windowBitsRaw);
                if (! copySource (squeezer)) return false;
            }
            else if (! copySource (into)) return false;
        }
        compressedSize = (std::int64_t) stored.size();
        headerStart = target.getPosition() - zipStart;
        target.writeInt ((int) localHeaderMark);
        writeCommonPart (target);
        target.writeText (storedPathname);
        target.writeBytes (stored);
        return true;
    }

    void writeDirectoryRecord (OutputStream& target) const
    {
        target.writeInt ((int) directoryMark);
        target.writeShort (symbolicLink ? 0x0314 : 0x0014);   // made by (Unix for a link), version 2.0
        writeCommonPart (target);
        target.writeShort (0);   // comment length
        target.writeShort (0);   // disk number
        target.writeShort (0);   // internal attributes
        target.writeInt ((int) (symbolicLink ? 0xa1ed0000u : 0u));   // a link, rwxr-xr-x
        target.writeInt ((int) (std::uint32_t) headerStart);
        target.writeText (storedPathname);
    }

    // What the local header and the directory record share.
    void writeCommonPart (OutputStream& target) const
    {
        const auto time = fileTime.getSeconds() / 2 + (fileTime.getMinutes() << 5) + (fileTime.getHours() << 11);
        const auto date = fileTime.getDayOfMonth() + ((fileTime.getMonth() + 1) << 5) + ((fileTime.getYear() - 1980) << 9);
        target.writeShort (10);                          // version needed: 1.0
        target.writeShort ((short) (1 << 11));           // names in UTF-8
        target.writeShort ((short) (squeezed() ? 8 : 0)); // deflated, or stored
        target.writeShort ((short) time);
        target.writeShort ((short) date);
        target.writeInt ((int) checksum);
        target.writeInt ((int) (std::uint32_t) compressedSize);
        target.writeInt ((int) (std::uint32_t) uncompressedSize);
        target.writeShort ((short) std::strlen (storedPathname.toRawUTF8()));
        target.writeShort (0);                           // no extra field
    }

    const File file;
    const std::string bytes;
    const bool isBytes;
    const String storedPathname;
    const Time fileTime;
    const int compressionLevel;
    const bool symbolicLink;
    std::int64_t compressedSize = 0, uncompressedSize = 0, headerStart = 0;
    unsigned long checksum = 0;
};

ZipFile::Builder::Builder() = default;
ZipFile::Builder::~Builder() = default;

void ZipFile::Builder::addFile (const File& f, int compression, const String& path)
{
    items.push_back (std::make_unique<Item> (f, std::string(), false, compression, path.isEmpty() ? f.getFileName() : path,
                                             Time (f.getLastModificationTime())));
}

void ZipFile::Builder::addEntry (std::string bytes, int compression, const String& path, Time time)
{
    items.push_back (std::make_unique<Item> (File(), std::move (bytes), true, compression, path, time));
}

bool ZipFile::Builder::writeToStream (OutputStream& target, double* progress) const
{
    const auto zipStart = target.getPosition();
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        if (progress != nullptr) *progress = ((double) i + 0.5) / (double) items.size();
        if (! items[i]->writeData (target, zipStart)) return false;
    }
    const auto directoryAt = target.getPosition();
    for (const auto& item : items) item->writeDirectoryRecord (target);
    const auto directoryLength = target.getPosition() - directoryAt;
    target.writeInt ((int) endMark);
    target.writeShort (0);   // this disk
    target.writeShort (0);   // the directory's disk
    target.writeShort ((short) items.size());   // entries on this disk
    target.writeShort ((short) items.size());   // entries in all
    target.writeInt ((int) directoryLength);
    target.writeInt ((int) (directoryAt - zipStart));
    target.writeShort (0);   // no comment
    if (progress != nullptr) *progress = 1.0;
    return true;
}

} // namespace kf
