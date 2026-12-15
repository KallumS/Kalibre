// kf's byte streams (decision 0199, layer 6, piece 4): JUCE's InputStream and OutputStream,
// their memory and file kinds, step for step. docs/framework/streams.md.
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
template <typename T> T fromLittle (const unsigned char* b, int n)
{
    std::uint64_t v = 0;
    for (int i = n; --i >= 0;) v = (v << 8) | b[i];
    return (T) v;
}

template <typename T> T fromBig (const unsigned char* b, int n)
{
    std::uint64_t v = 0;
    for (int i = 0; i < n; ++i) v = (v << 8) | b[i];
    return (T) v;
}

void toLittle (unsigned char* b, std::uint64_t v, int n) { for (int i = 0; i < n; ++i) b[i] = (unsigned char) (v >> (8 * i)); }
void toBig (unsigned char* b, std::uint64_t v, int n) { for (int i = 0; i < n; ++i) b[n - 1 - i] = (unsigned char) (v >> (8 * i)); }

Result errnoResult()
{
    const int e = errno;
    return Result::fail (e != 0 ? String (std::strerror (e)) : String ("Unknown Error"));
}

std::FILE* openFile (const File& f, bool forWriting, bool exists)
{
   #if defined (_WIN32)
    return _wfopen (f.toPath().c_str(), forWriting ? (exists ? L"r+b" : L"wb") : L"rb");
   #else
    return std::fopen (f.getFullPathName().toRawUTF8(), forWriting ? (exists ? "r+b" : "wb") : "rb");
   #endif
}

bool seekTo (std::FILE* h, std::int64_t pos, int whence)
{
   #if defined (_WIN32)
    return _fseeki64 (h, pos, whence) == 0;
   #else
    return fseeko (h, (off_t) pos, whence) == 0;
   #endif
}

std::int64_t tell (std::FILE* h)
{
   #if defined (_WIN32)
    return _ftelli64 (h);
   #else
    return (std::int64_t) ftello (h);
   #endif
}
} // namespace

//==============================================================================
std::int64_t InputStream::getNumBytesRemaining()
{
    auto len = getTotalLength();
    if (len >= 0) len -= getPosition();
    return len;
}

void InputStream::skipNextBytes (std::int64_t n)
{
    if (n <= 0) return;
    char buffer[16384];
    while (n > 0 && ! isExhausted())
    {
        const int got = read (buffer, (int) std::min<std::int64_t> (n, (std::int64_t) sizeof (buffer)));
        if (got <= 0) break;   // JUCE's went round for ever here (a file read from a place it couldn't reach)
        n -= got;
    }
}

char InputStream::readByte()
{
    char c = 0;
    read (&c, 1);
    return c;
}

bool InputStream::readBool() { return readByte() != 0; }

short InputStream::readShort()
{
    unsigned char b[2];
    return read (b, 2) == 2 ? fromLittle<short> (b, 2) : (short) 0;
}

short InputStream::readShortBigEndian()
{
    unsigned char b[2];
    return read (b, 2) == 2 ? fromBig<short> (b, 2) : (short) 0;
}

int InputStream::readInt()
{
    unsigned char b[4];
    return read (b, 4) == 4 ? (int) fromLittle<std::uint32_t> (b, 4) : 0;
}

int InputStream::readIntBigEndian()
{
    unsigned char b[4];
    return read (b, 4) == 4 ? (int) fromBig<std::uint32_t> (b, 4) : 0;
}

std::int64_t InputStream::readInt64()
{
    unsigned char b[8];
    return read (b, 8) == 8 ? (std::int64_t) fromLittle<std::uint64_t> (b, 8) : 0;
}

std::int64_t InputStream::readInt64BigEndian()
{
    unsigned char b[8];
    return read (b, 8) == 8 ? (std::int64_t) fromBig<std::uint64_t> (b, 8) : 0;
}

float InputStream::readFloat()
{
    const auto bits = (std::uint32_t) readInt();
    float f;
    std::memcpy (&f, &bits, sizeof (f));
    return f;
}

double InputStream::readDouble()
{
    const auto bits = (std::uint64_t) readInt64();
    double d;
    std::memcpy (&d, &bits, sizeof (d));
    return d;
}

int InputStream::readCompressedInt()
{
    const auto sizeByte = (unsigned char) readByte();
    if (sizeByte == 0) return 0;
    const int numBytes = sizeByte & 0x7f;
    if (numBytes > 4) return 0;
    unsigned char b[4] = {};
    if (read (b, numBytes) != numBytes) return 0;
    const auto num = (int) fromLittle<std::uint32_t> (b, 4);
    return (sizeByte >> 7) ? -num : num;
}

String InputStream::readString()
{
    std::string bytes;
    for (;;)
    {
        const char c = readByte();
        if (c == 0) return String (std::move (bytes));
        bytes += c;
    }
}

std::size_t InputStream::readIntoString (std::string& bytes, std::int64_t most)
{
    MemoryOutputStream out (bytes, true);
    return (std::size_t) out.writeFromInputStream (*this, most);
}

String InputStream::readEntireStreamAsString()
{
    MemoryOutputStream out;
    out.writeFromInputStream (*this, -1);
    return out.toString();
}

//==============================================================================
bool OutputStream::writeByte (char c) { return write (&c, 1); }
bool OutputStream::writeBool (bool b) { return writeByte (b ? (char) 1 : (char) 0); }

bool OutputStream::writeShort (short v)
{
    unsigned char b[2];
    toLittle (b, (std::uint16_t) v, 2);
    return write (b, 2);
}

bool OutputStream::writeShortBigEndian (short v)
{
    unsigned char b[2];
    toBig (b, (std::uint16_t) v, 2);
    return write (b, 2);
}

bool OutputStream::writeInt (int v)
{
    unsigned char b[4];
    toLittle (b, (std::uint32_t) v, 4);
    return write (b, 4);
}

bool OutputStream::writeIntBigEndian (int v)
{
    unsigned char b[4];
    toBig (b, (std::uint32_t) v, 4);
    return write (b, 4);
}

bool OutputStream::writeInt64 (std::int64_t v)
{
    unsigned char b[8];
    toLittle (b, (std::uint64_t) v, 8);
    return write (b, 8);
}

bool OutputStream::writeInt64BigEndian (std::int64_t v)
{
    unsigned char b[8];
    toBig (b, (std::uint64_t) v, 8);
    return write (b, 8);
}

bool OutputStream::writeFloat (float f)
{
    std::uint32_t bits;
    std::memcpy (&bits, &f, sizeof (f));
    return writeInt ((int) bits);
}

bool OutputStream::writeDouble (double d)
{
    std::uint64_t bits;
    std::memcpy (&bits, &d, sizeof (d));
    return writeInt64 ((std::int64_t) bits);
}

bool OutputStream::writeCompressedInt (int value)
{
    auto un = value < 0 ? (unsigned int) -value : (unsigned int) value;
    unsigned char data[5];
    int num = 0;
    while (un > 0)
    {
        data[++num] = (unsigned char) un;
        un >>= 8;
    }
    data[0] = (unsigned char) num;
    if (value < 0) data[0] |= 0x80;
    return write (data, (std::size_t) num + 1);
}

bool OutputStream::writeString (const String& text)
{
    const char* utf8 = text.toRawUTF8();
    return write (utf8, std::strlen (utf8) + 1);   // its zero too
}

bool OutputStream::writeText (const String& text)
{
    const char* utf8 = text.toRawUTF8();
    return write (utf8, std::strlen (utf8));
}

std::int64_t OutputStream::writeFromInputStream (InputStream& source, std::int64_t most)
{
    if (most < 0) most = std::numeric_limits<std::int64_t>::max();
    std::int64_t written = 0;
    while (most > 0)
    {
        char buffer[8192];
        const int got = source.read (buffer, (int) std::min<std::int64_t> (most, (std::int64_t) sizeof (buffer)));
        if (got <= 0) break;
        write (buffer, (std::size_t) got);   // as JUCE's: what write says isn't asked
        most -= got;
        written += got;
    }
    return written;
}

//==============================================================================
MemoryInputStream::MemoryInputStream (const void* d, std::size_t s, bool copy) : size (s)
{
    if (copy && s > 0)
    {
        kept.assign (static_cast<const char*> (d), s);
        data = kept.data();
    }
    else data = static_cast<const char*> (d);
}

MemoryInputStream::MemoryInputStream (std::string bytes) : kept (std::move (bytes))
{
    data = kept.data();
    size = kept.size();
}

MemoryInputStream::MemoryInputStream (const std::string& bytes, bool copy) : MemoryInputStream (bytes.data(), bytes.size(), copy) {}

int MemoryInputStream::read (void* destination, int bytes)
{
    if (bytes <= 0 || position >= size) return 0;
    const auto num = std::min ((std::size_t) bytes, size - position);
    std::memcpy (destination, data + position, num);
    position += num;
    return (int) num;
}

bool MemoryInputStream::setPosition (std::int64_t pos)
{
    position = (std::size_t) std::clamp<std::int64_t> (pos, 0, (std::int64_t) size);
    return true;
}

void MemoryInputStream::skipNextBytes (std::int64_t n)
{
    if (n > 0) setPosition (getPosition() + n);
}

//==============================================================================
MemoryOutputStream::MemoryOutputStream (std::string& destination, bool append) : target (&destination)
{
    if (append) position = destination.size();
    else destination.clear();
}

bool MemoryOutputStream::write (const void* data, std::size_t bytes)
{
    if (bytes == 0) return true;
    auto& t = *target;
    const auto end = position + bytes;
    if (end > t.size()) t.resize (end);
    std::memcpy (t.data() + position, data, bytes);
    position = end;
    return true;
}

bool MemoryOutputStream::setPosition (std::int64_t pos)
{
    const auto size = (std::int64_t) target->size();
    if (pos > size) return false;            // not past the end
    position = pos < 0 ? (std::size_t) size : (std::size_t) pos;   // JUCE's: a negative one is the end
    return true;
}

std::int64_t MemoryOutputStream::writeFromInputStream (InputStream& source, std::int64_t most)
{
    // As JUCE's: no more than the source says it has left, when it says.
    const auto available = source.getTotalLength() - source.getPosition();
    if (available > 0 && (most < 0 || available < most)) most = available;
    if (most > 0) target->reserve (position + (std::size_t) std::min<std::int64_t> (most, 64 << 20));   // what a broken zip says isn't trusted
    return OutputStream::writeFromInputStream (source, most);
}

void MemoryOutputStream::reset() noexcept
{
    target->clear();
    position = 0;
}

String MemoryOutputStream::toString() const { return textFromBytes (*target); }

//==============================================================================
FileInputStream::FileInputStream (const File& f) : file (f)
{
    errno = 0;
    handle = file.getFullPathName().isEmpty() ? nullptr : openFile (file, false, true);
    if (handle == nullptr) status = errnoResult();
}

FileInputStream::~FileInputStream()
{
    if (handle != nullptr) std::fclose (handle);
}

int FileInputStream::read (void* destination, int bytes)
{
    if (handle == nullptr || bytes <= 0) return 0;
    const auto got = std::fread (destination, 1, (std::size_t) bytes, handle);
    if (got < (std::size_t) bytes && std::ferror (handle)) { status = errnoResult(); std::clearerr (handle); }
    position += (std::int64_t) got;
    return (int) got;
}

bool FileInputStream::setPosition (std::int64_t pos)
{
    if (handle == nullptr) return false;
    if (pos == position) return true;
    // As JUCE's: a place that can't be reached (before the start) leaves the position -1,
    // the file where it was.
    position = pos >= 0 && seekTo (handle, pos, SEEK_SET) ? pos : -1;
    return position == pos;
}

//==============================================================================
FileOutputStream::FileOutputStream (const File& f) : file (f)
{
    errno = 0;
    if (file.getFullPathName().isEmpty()) { status = Result::fail ("No file"); return; }
    const bool there = file.exists();
    handle = openFile (file, true, there);
    if (handle == nullptr) { status = errnoResult(); return; }
    if (there)
    {
        if (! seekTo (handle, 0, SEEK_END) || (position = tell (handle)) < 0)
        {
            status = errnoResult();
            std::fclose (handle);
            handle = nullptr;
            position = 0;
        }
    }
}

FileOutputStream::~FileOutputStream()
{
    if (handle != nullptr) std::fclose (handle);
}

void FileOutputStream::flush()
{
    if (handle == nullptr) return;
    if (std::fflush (handle) != 0) { status = errnoResult(); return; }
   #if defined (_WIN32)
    if (_commit (_fileno (handle)) != 0) status = errnoResult();
   #else
    if (fsync (fileno (handle)) == -1) status = errnoResult();
   #endif
}

bool FileOutputStream::write (const void* data, std::size_t bytes)
{
    if (handle == nullptr) return false;
    if (bytes == 0) return true;
    const auto put = std::fwrite (data, 1, bytes, handle);
    position += (std::int64_t) put;
    if (put != bytes) { status = errnoResult(); return false; }
    return true;
}

bool FileOutputStream::setPosition (std::int64_t pos)
{
    if (handle == nullptr) return false;
    if (pos == position) return true;
    std::fflush (handle);
    position = pos >= 0 && seekTo (handle, pos, SEEK_SET) ? pos : -1;   // as JUCE's, as reading's
    return position == pos;
}

Result FileOutputStream::truncate()
{
    if (handle == nullptr) return status;
    if (std::fflush (handle) != 0) return errnoResult();
   #if defined (_WIN32)
    if (_chsize_s (_fileno (handle), position) != 0) return errnoResult();
   #else
    if (ftruncate (fileno (handle), (off_t) position) == -1) return errnoResult();
   #endif
    return Result::ok();
}

} // namespace kf
