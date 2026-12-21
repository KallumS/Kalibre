/*
    kf's archives - zip files read and written, and zlib's compression (stage
    6, decision 0199, layer 6, piece 4; written again for Kalibre, 0201).
    docs/framework/zip.md explains them.

    Kalibre writes zips (Archive Project, a DAWproject) and reads them (a
    DAWproject, a zipped MusicXML score); and squeezes a Falcon patch's XML
    as Falcon does (zlib's own format). A zip Kalibre writes is the same to
    the byte as before: the same headers, flags, dates (the computer's own
    time, to two seconds, as zip keeps them) and entry order; each entry
    squeezed by zlib (1.4, Kalibre's own copy with zlib's "z_" names) at the
    same level, called the same way, fed the same 4 KB pieces. Read with the
    central directory found from the end (up to 1 MB back), names as UTF-8,
    a compressed entry inflated as it's read; an entry broken partway gives
    every byte inflated before the break.

    Held to the answers kept from JUCE's zips in Tests/App/TestOwnStreams.cpp.
    Not for the audio thread.
*/

#pragma once

#include "Clock.h"
#include "Files.h"
#include "Streams.h"
#include "Text.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kf
{

// Bytes squeezed by zlib, written in parts to another stream; finished by flush() or when
// it goes (it can't be written to after). Levels 0 to 9 (anything else is zlib's default, 6).
class GZIPCompressorOutputStream : public OutputStream
{
public:
    enum WindowBits { windowBitsRaw = -15, windowBitsGZIP = 15 + 16 };   // 0: zlib's own format
    GZIPCompressorOutputStream (OutputStream& destination, int compressionLevel = -1, int windowBits = 0);
    ~GZIPCompressorOutputStream() override;
    GZIPCompressorOutputStream (const GZIPCompressorOutputStream&) = delete;
    GZIPCompressorOutputStream& operator= (const GZIPCompressorOutputStream&) = delete;

    void flush() override;
    bool write (const void* data, std::size_t bytes) override;
    std::int64_t getPosition() override { return destination.getPosition(); }
    bool setPosition (std::int64_t) override { return false; }

private:
    struct Helper;
    OutputStream& destination;
    std::unique_ptr<Helper> helper;
};

// Bytes unsqueezed as they're read from another stream (kept by it if given as a unique_ptr).
class GZIPDecompressorInputStream : public InputStream
{
public:
    enum Format { zlibFormat = 0, deflateFormat, gzipFormat };
    GZIPDecompressorInputStream (InputStream& source, Format = zlibFormat, std::int64_t uncompressedLength = -1);
    GZIPDecompressorInputStream (std::unique_ptr<InputStream> source, Format = zlibFormat, std::int64_t uncompressedLength = -1);
    ~GZIPDecompressorInputStream() override;
    GZIPDecompressorInputStream (const GZIPDecompressorInputStream&) = delete;
    GZIPDecompressorInputStream& operator= (const GZIPDecompressorInputStream&) = delete;

    std::int64_t getTotalLength() override { return uncompressedLength; }
    bool isExhausted() override;
    int read (void* destination, int bytes) override;
    std::int64_t getPosition() override { return position; }
    bool setPosition (std::int64_t) override;   // back: read again from the start
    bool reachedEnd() const noexcept;           // the squeezed stream's own end read, whole

private:
    struct Helper;
    std::unique_ptr<InputStream> kept;
    InputStream& source;
    std::int64_t uncompressedLength;
    Format format;
    std::int64_t sourceStart, position = 0;
    bool atEnd = false;
    std::vector<unsigned char> buffer;
    std::unique_ptr<Helper> helper;
};

// zlib's whole: bytes squeezed (a GZIPCompressorOutputStream written to once), and
// unsqueezed (at most `most` bytes, if it's not -1). False if they weren't all there.
namespace zlib
{
std::string compressData (const void* data, std::size_t size, int compressionLevel = -1, int windowBits = 0);
bool decompressData (const void* data, std::size_t size, std::string& bytes,
                 GZIPDecompressorInputStream::Format = GZIPDecompressorInputStream::zlibFormat, std::int64_t most = -1);
}

//==============================================================================
class ZipFile
{
public:
    explicit ZipFile (const File&);            // read from the disk as it's needed
    explicit ZipFile (std::string bytes);      // a zip in memory
    ~ZipFile();
    ZipFile (const ZipFile&) = delete;
    ZipFile& operator= (const ZipFile&) = delete;

    struct ZipEntry
    {
        String filename;                       // as the zip has it, "/" between folders
        std::int64_t uncompressedSize = 0;
        Time fileTime;                         // the computer's own time, as zip keeps it
        std::uint32_t externalFileAttributes = 0;
        bool isSymbolicLink = false;
    };

    int getNumEntries() const noexcept { return (int) entries.size(); }
    const ZipEntry* getEntry (int index) const noexcept;
    const ZipEntry* getEntry (const String& fileName, bool ignoreCase = false) const noexcept;
    int getIndexOfFileName (const String& fileName, bool ignoreCase = false) const noexcept;
    void sortEntriesByFilename();

    // An entry's bytes, read in parts (nothing for an index or entry not in it). Each its
    // own stream: several may be read at once.
    std::unique_ptr<InputStream> createStreamForEntry (int index);
    std::unique_ptr<InputStream> createStreamForEntry (const ZipEntry&);

    // A zip written, entry by entry in the order added.
    class Builder
    {
    public:
        Builder();
        ~Builder();
        // A file on the disk, read when written (its own date); squeezed at a level from 1
        // to 9, or 0 to store it as it is. A link is kept as a link.
        void addFile (const File& file, int compressionLevel, const String& storedPathName = {});
        void addEntry (std::string bytes, int compressionLevel, const String& storedPathName, Time fileModificationTime);
        // Every entry, then the directory; false (part written) if a file couldn't be read.
        bool writeToStream (OutputStream& target, double* progress = nullptr) const;

    private:
        struct Item;
        std::vector<std::unique_ptr<Item>> items;
    };

private:
    struct Holder;
    struct EntryStream;
    std::vector<std::unique_ptr<Holder>> entries;
    File file;
    std::shared_ptr<const std::string> memory;
    std::unique_ptr<InputStream> openSource() const;
    void init();
};

} // namespace kf
