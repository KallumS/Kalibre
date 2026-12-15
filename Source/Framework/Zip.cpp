// kf's archives (decision 0199, layer 6, piece 4): JUCE's ZipFile, its Builder and its GZIP
// streams, step for step, on Kalibre's own copy of zlib. docs/framework/zip.md.
#include "Zip.h"

#include "KfZlibSettings.h"
#include "juce_core/zip/zlib/zlib.h"

#include <algorithm>
#include <cstring>
#include <filesystem>

namespace kf
{

//==============================================================================
struct GZIPCompressorOutputStream::Helper
{
    Helper (int compressionLevel, int windowBits)
        : level ((compressionLevel < 0 || compressionLevel > 9) ? -1 : compressionLevel)
    {
        std::memset (&stream, 0, sizeof (stream));
        valid = deflateInit2 (&stream, level, Z_DEFLATED, windowBits != 0 ? windowBits : MAX_WBITS, 8, 0) == Z_OK;
    }

    ~Helper()
    {
        if (valid) deflateEnd (&stream);
    }

    bool write (const unsigned char* data, std::size_t size, OutputStream& out)
    {
        while (size > 0)
            if (! nextBlock (data, size, out, Z_NO_FLUSH)) return false;
        return true;
    }

    void finish (OutputStream& out)
    {
        const unsigned char* data = nullptr;
        std::size_t size = 0;
        while (! finished)
            if (! nextBlock (data, size, out, Z_FINISH) && ! valid) break;   // JUCE's would go round for ever
    }

    // As JUCE's: the first call sets the level again (which does nothing new), then zlib
    // takes the bytes in the pieces they're written in.
    bool nextBlock (const unsigned char*& data, std::size_t& size, OutputStream& out, int flush)
    {
        if (! valid) return false;
        stream.next_in = data;
        stream.next_out = buffer;
        stream.avail_in = (uInt) size;
        stream.avail_out = (uInt) sizeof (buffer);
        const int result = first ? deflateParams (&stream, level, 0) : deflate (&stream, flush);
        first = false;
        if (result == Z_STREAM_END) finished = true;
        else if (result != Z_OK) return false;
        data += size - stream.avail_in;
        size = stream.avail_in;
        const auto done = (std::ptrdiff_t) sizeof (buffer) - (std::ptrdiff_t) stream.avail_out;
        return done <= 0 || out.write (buffer, (std::size_t) done);
    }

    z_stream stream;
    const int level;
    bool first = true, valid = false, finished = false;
    Bytef buffer[32768];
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

bool GZIPCompressorOutputStream::write (const void* data, std::size_t bytes)
{
    if (helper->finished) return false;   // flushed: no more (JUCE's asserted)
    return helper->write (static_cast<const unsigned char*> (data), bytes, destination);
}

//==============================================================================
struct GZIPDecompressorInputStream::Helper
{
    explicit Helper (Format f)
    {
        std::memset (&stream, 0, sizeof (stream));
        valid = inflateInit2 (&stream, bitsFor (f)) == Z_OK;
        finished = error = ! valid;
    }

    ~Helper()
    {
        if (valid) inflateEnd (&stream);
    }

    static int bitsFor (Format f)
    {
        switch (f)
        {
            case deflateFormat: return -MAX_WBITS;
            case gzipFormat:    return MAX_WBITS | 16;
            case zlibFormat:
            default:            return MAX_WBITS;
        }
    }

    bool needsInput() const noexcept { return size == 0; }
    void setInput (unsigned char* d, std::size_t s) noexcept { data = d; size = s; }

    int nextBlock (unsigned char* dest, unsigned int destSize)
    {
        if (! valid || data == nullptr || finished) return 0;
        stream.next_in = data;
        stream.next_out = dest;
        stream.avail_in = (uInt) size;
        stream.avail_out = destSize;
        switch (inflate (&stream, Z_PARTIAL_FLUSH))
        {
            case Z_STREAM_END:
                finished = true;
                [[fallthrough]];
            case Z_OK:
                data += size - stream.avail_in;
                size = stream.avail_in;
                return (int) (destSize - stream.avail_out);
            case Z_NEED_DICT:
                needsDictionary = true;
                data += size - stream.avail_in;
                size = stream.avail_in;
                return 0;
            case Z_DATA_ERROR:
            case Z_MEM_ERROR:
                error = true;
                // What came out before the fault is kept (JUCE's lost it).
                return (int) (destSize - stream.avail_out);
            default:
                return 0;
        }
    }

    z_stream stream;
    unsigned char* data = nullptr;
    std::size_t size = 0;
    bool finished = true, needsDictionary = false, error = true, valid = false;
};

namespace { constexpr int decompressBufferSize = 32768; }

GZIPDecompressorInputStream::GZIPDecompressorInputStream (InputStream& s, Format f, std::int64_t length)
    : source (s), uncompressedLength (length), format (f), sourceStart (s.getPosition()),
      buffer ((std::size_t) decompressBufferSize), helper (std::make_unique<Helper> (f))
{
}

GZIPDecompressorInputStream::GZIPDecompressorInputStream (std::unique_ptr<InputStream> s, Format f, std::int64_t length)
    : kept (std::move (s)), source (*kept), uncompressedLength (length), format (f), sourceStart (kept->getPosition()),
      buffer ((std::size_t) decompressBufferSize), helper (std::make_unique<Helper> (f))
{
}

GZIPDecompressorInputStream::~GZIPDecompressorInputStream() = default;

bool GZIPDecompressorInputStream::reachedEnd() const noexcept { return helper->finished && ! helper->error; }

bool GZIPDecompressorInputStream::isExhausted() { return helper->error || helper->finished || atEnd; }

int GZIPDecompressorInputStream::read (void* destination, int howMany)
{
    if (howMany <= 0 || atEnd) return 0;
    int numRead = 0;
    auto* d = static_cast<unsigned char*> (destination);
    while (! helper->error)
    {
        const int n = helper->nextBlock (d, (unsigned int) howMany);
        position += n;
        if (n == 0)
        {
            if (helper->finished || helper->needsDictionary) { atEnd = true; return numRead; }
            if (helper->needsInput())
            {
                const int got = source.read (buffer.data(), decompressBufferSize);
                if (got > 0) helper->setInput (buffer.data(), (std::size_t) got);
                else { atEnd = true; return numRead; }
            }
        }
        else
        {
            numRead += n;
            howMany -= n;
            d += n;
            if (howMany <= 0) return numRead;
        }
    }
    return numRead;
}

bool GZIPDecompressorInputStream::setPosition (std::int64_t pos)
{
    if (pos < position)
    {
        atEnd = false;
        position = 0;
        helper = std::make_unique<Helper> (format);
        source.setPosition (sourceStart);
    }
    skipNextBytes (pos - position);
    return true;
}

//==============================================================================
std::string zlib::compressData (const void* data, std::size_t size, int level, int windowBits)
{
    std::string out;
    {
        MemoryOutputStream o (out, false);
        GZIPCompressorOutputStream z (o, level, windowBits);
        z.write (data, size);
    }
    return out;
}

bool zlib::decompressData (const void* data, std::size_t size, std::string& bytes, GZIPDecompressorInputStream::Format f, std::int64_t most)
{
    MemoryInputStream in (data, size, false);
    GZIPDecompressorInputStream z (in, f);
    const auto got = z.readIntoString (bytes, most);
    return z.reachedEnd() || (most >= 0 && (std::int64_t) got == most);
}

//==============================================================================
namespace
{
std::uint16_t le16 (const void* p) { auto* b = static_cast<const unsigned char*> (p); return (std::uint16_t) (b[0] | (b[1] << 8)); }
std::uint32_t le32 (const void* p)
{
    auto* b = static_cast<const unsigned char*> (p);
    return (std::uint32_t) b[0] | ((std::uint32_t) b[1] << 8) | ((std::uint32_t) b[2] << 16) | ((std::uint32_t) b[3] << 24);
}

// As JUCE's: back from the end, 22 bytes at a time, up to a megabyte, for the end
// record; where the directory starts (with JUCE's fix for zips that point past its
// header), or 0.
std::int64_t findCentralDirectory (InputStream& in, int& numEntries)
{
    const auto total = in.getTotalLength();
    auto pos = total;
    const auto lowest = std::max<std::int64_t> (0, pos - 1048576);
    char buffer[32] = {};
    while (pos > lowest)
    {
        pos = std::max<std::int64_t> (0, pos - 22);
        in.setPosition (pos);
        std::memcpy (buffer + 22, buffer, 4);
        if (in.read (buffer, 22) != 22) return 0;
        for (int i = 0; i < 22; ++i)
        {
            if (le32 (buffer + i) == 0x06054b50)
            {
                in.setPosition (pos + i);
                in.read (buffer, 22);
                numEntries = le16 (buffer + 10);
                auto offset = (std::int64_t) le32 (buffer + 16);
                if (offset >= 4)
                {
                    in.setPosition (offset);
                    if (in.readInt() != 0x02014b50)
                    {
                        in.setPosition (offset - 4);
                        if (in.readInt() == 0x02014b50) offset -= 4;
                    }
                }
                return offset;
            }
        }
    }
    return 0;
}

Time dosTime (std::uint32_t time, std::uint32_t date)
{
    return Time ((int) (1980 + (date >> 9)), (int) (((date >> 5) & 15) - 1), (int) (date & 31),
                 (int) time >> 11, (int) ((time >> 5) & 63), (int) ((time & 31) * 2));
}
} // namespace

struct ZipFile::Holder
{
    Holder (const char* buffer, int nameLength)
    {
        compressed = le16 (buffer + 10) != 0;
        entry.fileTime = dosTime (le16 (buffer + 12), le16 (buffer + 14));
        compressedSize = (std::int64_t) le32 (buffer + 20);
        entry.uncompressedSize = (std::int64_t) le32 (buffer + 24);
        streamOffset = (std::int64_t) le32 (buffer + 42);
        entry.externalFileAttributes = le32 (buffer + 38);
        entry.isSymbolicLink = ((entry.externalFileAttributes >> 28) & 0xf) == 0xA;
        entry.filename = String::fromUTF8 (buffer + 46, nameLength);
    }

    ZipEntry entry;
    std::int64_t streamOffset = 0, compressedSize = 0;
    bool compressed = false;
};

// One entry's stored bytes, from its own reader of the zip.
struct ZipFile::EntryStream final : public InputStream
{
    EntryStream (std::unique_ptr<InputStream> in, const Holder& h) : source (std::move (in)), holder (h)
    {
        char header[30];
        if (source != nullptr && source->setPosition (h.streamOffset) && source->read (header, 30) == 30
            && le32 (header) == 0x04034b50)
            headerSize = 30 + le16 (header + 26) + le16 (header + 28);
    }

    std::int64_t getTotalLength() override { return holder.compressedSize; }
    bool isExhausted() override { return headerSize <= 0 || position >= holder.compressedSize; }
    std::int64_t getPosition() override { return position; }
    bool setPosition (std::int64_t p) override { position = std::clamp<std::int64_t> (p, 0, holder.compressedSize); return true; }

    int read (void* dest, int howMany) override
    {
        if (headerSize <= 0 || source == nullptr) return 0;
        howMany = (int) std::min<std::int64_t> (howMany, holder.compressedSize - position);
        if (howMany <= 0) return 0;
        source->setPosition (position + holder.streamOffset + headerSize);
        const int n = source->read (dest, howMany);
        position += n;
        return n;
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
    auto in = std::make_unique<FileInputStream> (file);
    if (in->failedToOpen()) return nullptr;
    return in;
}

void ZipFile::init()
{
    auto in = openSource();
    if (in == nullptr) return;
    int numEntries = 0;
    const auto start = findCentralDirectory (*in, numEntries);
    const auto total = in->getTotalLength();
    if (start < 0 || start >= total) return;
    const auto size = (std::size_t) (total - start);
    in->setPosition (start);
    std::string header;
    if (in->readIntoString (header, (std::int64_t) size) != size) return;
    std::size_t pos = 0;
    for (int i = 0; i < numEntries; ++i)
    {
        if (pos + 46 > size) break;
        const char* buffer = header.data() + pos;
        const auto nameLength = le16 (buffer + 28);
        if (pos + 46 + nameLength > size) break;
        entries.push_back (std::make_unique<Holder> (buffer, nameLength));
        pos += 46u + nameLength + le16 (buffer + 30) + le16 (buffer + 32);
    }
}

const ZipFile::ZipEntry* ZipFile::getEntry (int index) const noexcept
{
    return index >= 0 && index < (int) entries.size() ? &entries[(std::size_t) index]->entry : nullptr;
}

int ZipFile::getIndexOfFileName (const String& name, bool ignoreCase) const noexcept
{
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& n = entries[(std::size_t) i]->entry.filename;
        if (ignoreCase ? n.equalsIgnoreCase (name) : n == name) return i;
    }
    return -1;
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
    if (index < 0 || index >= (int) entries.size()) return nullptr;
    const auto& h = *entries[(std::size_t) index];
    auto stored = std::make_unique<EntryStream> (openSource(), h);
    if (! h.compressed) return stored;
    return std::make_unique<GZIPDecompressorInputStream> (std::move (stored), GZIPDecompressorInputStream::deflateFormat,
                                                          h.entry.uncompressedSize);
}

std::unique_ptr<InputStream> ZipFile::createStreamForEntry (const ZipEntry& e)
{
    for (int i = 0; i < (int) entries.size(); ++i)
        if (&entries[(std::size_t) i]->entry == &e) return createStreamForEntry (i);
    return nullptr;
}

//==============================================================================
struct ZipFile::Builder::Item
{
    Item (const File& f, std::string b, bool fromBytes, int compression, const String& path, Time t)
        : file (f), bytes (std::move (b)), isBytes (fromBytes), storedPathname (path), fileTime (t), compressionLevel (compression)
    {
        symbolicLink = ! isBytes && file.exists() && file.isSymbolicLink();
    }

    bool writeData (OutputStream& target, std::int64_t overallStart)
    {
        std::string compressedData;
        {
            MemoryOutputStream compressed (compressedData, false);
            if (symbolicLink)
            {
                std::error_code ec;
                const auto linked = std::filesystem::read_symlink (file.toPath(), ec);
                const auto u8 = linked.u8string();
                auto relative = String (std::string (u8.begin(), u8.end())).replaceCharacter (File::getSeparatorChar(), U'/');
                uncompressedSize = relative.length();   // characters, as JUCE's
                checksum = z_crc32 (0, (const Bytef*) relative.toRawUTF8(), (uInt) uncompressedSize);
                compressed.writeText (relative);
            }
            else if (compressionLevel > 0)
            {
                GZIPCompressorOutputStream compressor (compressed, compressionLevel, GZIPCompressorOutputStream::windowBitsRaw);
                if (! writeSource (compressor)) return false;
            }
            else if (! writeSource (compressed)) return false;
        }
        compressedSize = (std::int64_t) compressedData.size();
        headerStart = target.getPosition() - overallStart;
        target.writeInt (0x04034b50);
        writeFlagsAndSizes (target);
        target.writeText (storedPathname);
        target.writeBytes (compressedData);
        return true;
    }

    bool writeDirectoryEntry (OutputStream& target) const
    {
        target.writeInt (0x02014b50);
        target.writeShort (symbolicLink ? 0x0314 : 0x0014);
        writeFlagsAndSizes (target);
        target.writeShort (0);   // comment length
        target.writeShort (0);   // start disk
        target.writeShort (0);   // internal attributes
        target.writeInt ((int) (symbolicLink ? 0xA1ED0000u : 0u));
        target.writeInt ((int) (std::uint32_t) headerStart);
        target.writeText (storedPathname);
        return true;
    }

    bool writeSource (OutputStream& target)
    {
        std::unique_ptr<InputStream> stream;
        if (isBytes) stream = std::make_unique<MemoryInputStream> (bytes, false);
        else
        {
            auto f = std::make_unique<FileInputStream> (file);
            if (f->failedToOpen()) return false;
            stream = std::move (f);
        }
        checksum = 0;
        uncompressedSize = 0;
        std::vector<unsigned char> buffer (4096);
        while (! stream->isExhausted())
        {
            const int got = stream->read (buffer.data(), (int) buffer.size());
            if (got < 0) return false;
            if (got == 0) break;   // a file that went short (JUCE's would go round for ever)
            checksum = z_crc32 (checksum, buffer.data(), (uInt) got);
            target.write (buffer.data(), (std::size_t) got);
            uncompressedSize += got;
        }
        return true;
    }

    void writeFlagsAndSizes (OutputStream& target) const
    {
        target.writeShort (10);                    // version needed
        target.writeShort ((short) (1 << 11));     // names in UTF-8
        target.writeShort ((! symbolicLink && compressionLevel > 0) ? (short) 8 : (short) 0);
        target.writeShort ((short) ((fileTime.getSeconds() / 2) + (fileTime.getMinutes() << 5) + (fileTime.getHours() << 11)));
        target.writeShort ((short) (fileTime.getDayOfMonth() + ((fileTime.getMonth() + 1) << 5) + ((fileTime.getYear() - 1980) << 9)));
        target.writeInt ((int) checksum);
        target.writeInt ((int) (std::uint32_t) compressedSize);
        target.writeInt ((int) (std::uint32_t) uncompressedSize);
        target.writeShort ((short) std::strlen (storedPathname.toRawUTF8()));
        target.writeShort (0);                     // extra field length
    }

    const File file;
    const std::string bytes;
    const bool isBytes;
    const String storedPathname;
    const Time fileTime;
    std::int64_t compressedSize = 0, uncompressedSize = 0, headerStart = 0;
    const int compressionLevel;
    unsigned long checksum = 0;
    bool symbolicLink = false;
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
    const auto fileStart = target.getPosition();
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        if (progress != nullptr) *progress = ((double) i + 0.5) / (double) items.size();
        if (! items[i]->writeData (target, fileStart)) return false;
    }
    const auto directoryStart = target.getPosition();
    for (auto& item : items)
        if (! item->writeDirectoryEntry (target)) return false;
    const auto directoryEnd = target.getPosition();
    target.writeInt (0x06054b50);
    target.writeShort (0);
    target.writeShort (0);
    target.writeShort ((short) items.size());
    target.writeShort ((short) items.size());
    target.writeInt ((int) (directoryEnd - directoryStart));
    target.writeInt ((int) (directoryStart - fileStart));
    target.writeShort (0);
    if (progress != nullptr) *progress = 1.0;
    return true;
}

} // namespace kf
