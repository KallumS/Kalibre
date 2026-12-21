// kf's byte streams (decision 0199, layer 6, piece 4; written again for Kalibre, 0201):
// numbers, words and bytes read and written in parts, in memory and in files, by the
// rules in Streams.h and docs/framework/streams.md.
#include "Streams.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <limits>

#if defined (_WIN32)
 #include <io.h>
#else
 #include <unistd.h>
#endif

namespace kf
{
namespace
{
//==============================================================================
// Whole numbers as bytes, either end first.

template <int Bytes>
std::uint64_t numberFrom (const unsigned char* b, bool bigEndian)
{
    std::uint64_t v = 0;
    for (int i = 0; i < Bytes; ++i) v = v << 8 | b[bigEndian ? i : Bytes - 1 - i];
    return v;
}

template <int Bytes>
void bytesOf (std::uint64_t v, unsigned char* b, bool bigEndian)
{
    for (int i = 0; i < Bytes; ++i) b[bigEndian ? Bytes - 1 - i : i] = (unsigned char) (v >> (8 * i));
}

// A number of so many bytes, or 0 if they aren't all there (what was there is used up).
template <int Bytes>
std::uint64_t readNumber (InputStream& in, bool bigEndian)
{
    unsigned char b[Bytes];
    return in.read (b, Bytes) == Bytes ? numberFrom<Bytes> (b, bigEndian) : 0;
}

template <int Bytes>
bool writeNumber (OutputStream& out, std::uint64_t v, bool bigEndian)
{
    unsigned char b[Bytes];
    bytesOf<Bytes> (v, b, bigEndian);
    return out.write (b, Bytes);
}

template <typename To, typename From>
To sameBits (From from)
{
    static_assert (sizeof (To) == sizeof (From));
    To to;
    std::memcpy (&to, &from, sizeof (to));
    return to;
}

//==============================================================================
// Files, on each system's own calls.

Result lastError()
{
    const int e = errno;
    return Result::fail (e != 0 ? String (std::strerror (e)) : String ("Unknown Error"));
}

// For reading; for writing over a file that's there, or a new one.
std::FILE* openFile (const File& f, const char* mode)
{
   #if defined (_WIN32)
    std::wstring wide;
    for (const char* m = mode; *m != 0; ++m) wide += (wchar_t) *m;
    return _wfopen (f.toPath().c_str(), wide.c_str());
   #else
    return std::fopen (f.getFullPathName().toRawUTF8(), mode);
   #endif
}

bool seek (std::FILE* h, std::int64_t to, int from)
{
   #if defined (_WIN32)
    return _fseeki64 (h, to, from) == 0;
   #else
    return fseeko (h, (off_t) to, from) == 0;
   #endif
}

std::int64_t whereIn (std::FILE* h)
{
   #if defined (_WIN32)
    return _ftelli64 (h);
   #else
    return (std::int64_t) ftello (h);
   #endif
}

// Moved to `to`, which must be at or after the start; the position -1 if it can't be.
bool moveTo (std::FILE* h, std::int64_t& position, std::int64_t to)
{
    if (to == position) return true;
    position = to >= 0 && seek (h, to, SEEK_SET) ? to : -1;
    return position == to;
}
} // namespace

//==============================================================================
// Reading

std::int64_t InputStream::getNumBytesRemaining()
{
    const auto length = getTotalLength();
    return length < 0 ? length : length - getPosition();
}

// Read and dropped, until it ends (or a read gives nothing, as a file positioned where it
// can't be read does).
void InputStream::skipNextBytes (std::int64_t count)
{
    char dropped[16384];
    while (count > 0 && ! isExhausted())
    {
        const int got = read (dropped, (int) std::min<std::int64_t> (count, (std::int64_t) sizeof (dropped)));
        if (got <= 0) return;
        count -= got;
    }
}

char InputStream::readByte()
{
    char c = 0;
    read (&c, 1);
    return c;
}

bool InputStream::readBool() { return readByte() != 0; }
short InputStream::readShort() { return (short) readNumber<2> (*this, false); }
short InputStream::readShortBigEndian() { return (short) readNumber<2> (*this, true); }
int InputStream::readInt() { return (int) readNumber<4> (*this, false); }
int InputStream::readIntBigEndian() { return (int) readNumber<4> (*this, true); }
std::int64_t InputStream::readInt64() { return (std::int64_t) readNumber<8> (*this, false); }
std::int64_t InputStream::readInt64BigEndian() { return (std::int64_t) readNumber<8> (*this, true); }
float InputStream::readFloat() { return sameBits<float> ((std::uint32_t) readInt()); }
double InputStream::readDouble() { return sameBits<double> ((std::uint64_t) readInt64()); }

// A byte saying how many follow (up to 4, the top bit for minus), then the number's bytes,
// low first. 0 if it's more than 4 or they aren't all there.
int InputStream::readCompressedInt()
{
    const auto head = (unsigned char) readByte();
    const int count = head & 0x7f;
    if (head == 0 || count > 4) return 0;
    unsigned char b[4] = {};
    if (read (b, count) != count) return 0;
    const auto magnitude = (std::uint32_t) numberFrom<4> (b, false);
    return (int) ((head & 0x80) != 0 ? 0u - magnitude : magnitude);
}

String InputStream::readString()
{
    std::string utf8;
    for (char c = readByte(); c != 0; c = readByte()) utf8 += c;
    return String (std::move (utf8));
}

std::size_t InputStream::readIntoString (std::string& bytes, std::int64_t most)
{
    MemoryOutputStream into (bytes, true);
    return (std::size_t) into.writeFromInputStream (*this, most);
}

String InputStream::readEntireStreamAsString()
{
    MemoryOutputStream into;
    into.writeFromInputStream (*this, -1);
    return into.toString();
}

//==============================================================================
// Writing

bool OutputStream::writeByte (char c) { return write (&c, 1); }
bool OutputStream::writeBool (bool b) { return writeByte (b ? 1 : 0); }
bool OutputStream::writeShort (short v) { return writeNumber<2> (*this, (std::uint16_t) v, false); }
bool OutputStream::writeShortBigEndian (short v) { return writeNumber<2> (*this, (std::uint16_t) v, true); }
bool OutputStream::writeInt (int v) { return writeNumber<4> (*this, (std::uint32_t) v, false); }
bool OutputStream::writeIntBigEndian (int v) { return writeNumber<4> (*this, (std::uint32_t) v, true); }
bool OutputStream::writeInt64 (std::int64_t v) { return writeNumber<8> (*this, (std::uint64_t) v, false); }
bool OutputStream::writeInt64BigEndian (std::int64_t v) { return writeNumber<8> (*this, (std::uint64_t) v, true); }
bool OutputStream::writeFloat (float f) { return writeInt ((int) sameBits<std::uint32_t> (f)); }
bool OutputStream::writeDouble (double d) { return writeInt64 ((std::int64_t) sameBits<std::uint64_t> (d)); }

// As few bytes as the number needs (none for 0), after the byte saying how many.
bool OutputStream::writeCompressedInt (int value)
{
    auto magnitude = value < 0 ? 0u - (unsigned int) value : (unsigned int) value;
    unsigned char b[5];
    int count = 0;
    for (; magnitude != 0; magnitude >>= 8) b[++count] = (unsigned char) magnitude;
    b[0] = (unsigned char) (count | (value < 0 ? 0x80 : 0));
    return write (b, (std::size_t) count + 1);
}

bool OutputStream::writeString (const String& words)
{
    const char* const utf8 = words.toRawUTF8();
    return write (utf8, std::strlen (utf8) + 1);   // with its zero
}

bool OutputStream::writeText (const String& words)
{
    const char* const utf8 = words.toRawUTF8();
    return write (utf8, std::strlen (utf8));
}

// Until the source gives nothing more (or `most` are written); each part written whatever
// writing it says.
std::int64_t OutputStream::writeFromInputStream (InputStream& source, std::int64_t most)
{
    auto left = most < 0 ? std::numeric_limits<std::int64_t>::max() : most;
    std::int64_t copied = 0;
    char part[8192];
    while (left > 0)
    {
        const int got = source.read (part, (int) std::min<std::int64_t> (left, (std::int64_t) sizeof (part)));
        if (got <= 0) break;
        write (part, (std::size_t) got);
        left -= got;
        copied += got;
    }
    return copied;
}

//==============================================================================
// In memory

MemoryInputStream::MemoryInputStream (const void* bytes, std::size_t count, bool copy)
    : data (static_cast<const char*> (bytes)), size (count)
{
    if (copy && count > 0)
    {
        kept.assign (data, count);
        data = kept.data();
    }
}

MemoryInputStream::MemoryInputStream (std::string bytes) : kept (std::move (bytes)), data (kept.data()), size (kept.size()) {}

MemoryInputStream::MemoryInputStream (const std::string& bytes, bool copy) : MemoryInputStream (bytes.data(), bytes.size(), copy) {}

int MemoryInputStream::read (void* destination, int bytes)
{
    if (bytes <= 0 || position >= size) return 0;
    const auto count = std::min ((std::size_t) bytes, size - position);
    std::memcpy (destination, data + position, count);
    position += count;
    return (int) count;
}

bool MemoryInputStream::setPosition (std::int64_t to)
{
    position = (std::size_t) std::clamp<std::int64_t> (to, 0, (std::int64_t) size);
    return true;
}

void MemoryInputStream::skipNextBytes (std::int64_t count)
{
    if (count > 0) setPosition (getPosition() + count);
}

MemoryOutputStream::MemoryOutputStream (std::string& destination, bool appendToExistingContent) : target (&destination)
{
    if (appendToExistingContent) position = destination.size();
    else destination.clear();
}

// Over what's there from the position, growing it as needed.
bool MemoryOutputStream::write (const void* bytes, std::size_t count)
{
    if (count == 0) return true;
    const auto end = position + count;
    if (end > target->size()) target->resize (end);
    std::memcpy (target->data() + position, bytes, count);
    position = end;
    return true;
}

// Within what's written; a negative position is the end.
bool MemoryOutputStream::setPosition (std::int64_t to)
{
    const auto written = (std::int64_t) target->size();
    if (to > written) return false;
    position = (std::size_t) (to < 0 ? written : to);
    return true;
}

// No more than a source that knows its length says is left; room made first, though not
// for more than 64 MB on its word (a broken zip's isn't trusted).
std::int64_t MemoryOutputStream::writeFromInputStream (InputStream& source, std::int64_t most)
{
    const auto left = source.getTotalLength() - source.getPosition();
    if (left > 0 && (most < 0 || left < most)) most = left;
    if (most > 0) target->reserve (position + (std::size_t) std::min<std::int64_t> (most, 64 << 20));
    return OutputStream::writeFromInputStream (source, most);
}

void MemoryOutputStream::reset() noexcept
{
    target->clear();
    position = 0;
}

String MemoryOutputStream::toString() const { return textFromBytes (*target); }

//==============================================================================
// Files

FileInputStream::FileInputStream (const File& f) : file (f)
{
    errno = 0;
    if (! file.getFullPathName().isEmpty()) handle = openFile (file, "rb");
    if (handle == nullptr) status = lastError();
}

FileInputStream::~FileInputStream()
{
    if (handle != nullptr) std::fclose (handle);
}

int FileInputStream::read (void* destination, int bytes)
{
    if (handle == nullptr || bytes <= 0) return 0;
    const auto got = std::fread (destination, 1, (std::size_t) bytes, handle);
    if (got < (std::size_t) bytes && std::ferror (handle))
    {
        status = lastError();
        std::clearerr (handle);
    }
    position += (std::int64_t) got;
    return (int) got;
}

bool FileInputStream::setPosition (std::int64_t to) { return handle != nullptr && moveTo (handle, position, to); }

// Opened to write on from its end if it's there.
FileOutputStream::FileOutputStream (const File& f) : file (f)
{
    errno = 0;
    if (file.getFullPathName().isEmpty())
    {
        status = Result::fail ("No file");
        return;
    }
    const bool there = file.exists();
    handle = openFile (file, there ? "r+b" : "wb");
    if (handle == nullptr)
    {
        status = lastError();
        return;
    }
    if (there && (! seek (handle, 0, SEEK_END) || (position = whereIn (handle)) < 0))
    {
        status = lastError();
        std::fclose (handle);
        handle = nullptr;
        position = 0;
    }
}

FileOutputStream::~FileOutputStream()
{
    if (handle != nullptr) std::fclose (handle);
}

// Out of the C library's buffer and onto the disk itself.
void FileOutputStream::flush()
{
    if (handle == nullptr) return;
    if (std::fflush (handle) != 0)
    {
        status = lastError();
        return;
    }
   #if defined (_WIN32)
    const bool onDisk = _commit (_fileno (handle)) == 0;
   #else
    const bool onDisk = fsync (fileno (handle)) != -1;
   #endif
    if (! onDisk) status = lastError();
}

bool FileOutputStream::write (const void* bytes, std::size_t count)
{
    if (handle == nullptr) return false;
    if (count == 0) return true;
    const auto written = std::fwrite (bytes, 1, count, handle);
    position += (std::int64_t) written;
    if (written == count) return true;
    status = lastError();
    return false;
}

bool FileOutputStream::setPosition (std::int64_t to)
{
    if (handle == nullptr) return false;
    if (to == position) return true;
    std::fflush (handle);
    return moveTo (handle, position, to);
}

Result FileOutputStream::truncate()
{
    if (handle == nullptr) return status;
    if (std::fflush (handle) != 0) return lastError();
   #if defined (_WIN32)
    const bool cut = _chsize_s (_fileno (handle), position) == 0;
   #else
    const bool cut = ftruncate (fileno (handle), (off_t) position) != -1;
   #endif
    return cut ? Result::ok() : lastError();
}

} // namespace kf
