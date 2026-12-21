/*
    kf's byte streams - bytes read and written in parts (stage 6, decision
    0199, layer 6, piece 4; written again for Kalibre, 0201).
    docs/framework/streams.md explains them.

    Most of Kalibre's bytes are whole: a std::string, kf::File's
    loadFileAsData and replaceWithData. These are for what's read or written
    a part at a time: the plug-ins-apart wire's messages, a zip being written
    or read, an MP3 written as it's encoded. Numbers and words go as they
    always have, so the bytes are the same either side: little-endian whole
    numbers, a float or double as its bits, a bool as one byte, text as its
    UTF-8 and a zero, "compressed" ints (a byte saying how many follow). A
    number that isn't all there reads as 0 (what was there is used up), text
    runs to a zero or the end.

    A file written goes on from its end (delete it first for a new one);
    flush() puts it on the disk itself (fsync, FlushFileBuffers). A file
    read may be positioned past its end, where reads give nothing.

    Held to the answers kept from JUCE's streams in Tests/App/TestOwnStreams.cpp.
    Not for the audio thread: memory streams grow, file streams touch the disk.
*/

#pragma once

#include "Files.h"
#include "Text.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace kf
{

class InputStream
{
public:
    virtual ~InputStream() = default;

    virtual std::int64_t getTotalLength() = 0;     // -1 if it isn't known
    virtual bool isExhausted() = 0;
    virtual int read (void* destination, int bytes) = 0;   // how many were read: 0 at the end
    virtual std::int64_t getPosition() = 0;
    virtual bool setPosition (std::int64_t) = 0;
    virtual void skipNextBytes (std::int64_t bytes);
    std::int64_t getNumBytesRemaining();             // -1 if the length isn't known

    // Little-endian unless it says, 0 if not all there.
    char readByte();
    bool readBool();
    short readShort();
    short readShortBigEndian();
    int readInt();
    int readIntBigEndian();
    std::int64_t readInt64();
    std::int64_t readInt64BigEndian();
    float readFloat();
    double readDouble();
    int readCompressedInt();
    String readString();                             // to a zero (or the end), as UTF-8

    // Bytes added to `bytes`: all that's left, or at most `most`; how many. No more than
    // the stream says it has left.
    std::size_t readIntoString (std::string& bytes, std::int64_t most = -1);
    // All that's left, as text (a UTF-16 or UTF-8 mark understood).
    String readEntireStreamAsString();
};

class OutputStream
{
public:
    virtual ~OutputStream() = default;

    virtual void flush() {}
    virtual bool setPosition (std::int64_t) = 0;
    virtual std::int64_t getPosition() = 0;
    virtual bool write (const void* data, std::size_t bytes) = 0;

    // Little-endian unless it says.
    bool writeByte (char);
    bool writeBool (bool);
    bool writeShort (short);
    bool writeShortBigEndian (short);
    bool writeInt (int);
    bool writeIntBigEndian (int);
    bool writeInt64 (std::int64_t);
    bool writeInt64BigEndian (std::int64_t);
    bool writeFloat (float);
    bool writeDouble (double);
    bool writeCompressedInt (int);
    bool writeString (const String&);                 // its UTF-8 to its first zero, then a zero
    bool writeText (const String&);                   // its UTF-8, no zero
    bool writeBytes (const std::string& bytes) { return write (bytes.data(), bytes.size()); }
    // From another stream: all of it (or at most `most`); how many.
    virtual std::int64_t writeFromInputStream (InputStream& source, std::int64_t most);
};

//==============================================================================
// Bytes in memory, read in parts. The bytes are kept by the stream unless `copy` is false,
// when they must outlive it.
class MemoryInputStream : public InputStream
{
public:
    MemoryInputStream (const void* data, std::size_t size, bool copy);
    explicit MemoryInputStream (std::string bytes);                       // kept
    MemoryInputStream (const std::string& bytes, bool copy);

    std::int64_t getTotalLength() override { return (std::int64_t) size; }
    bool isExhausted() override { return position >= size; }
    int read (void* destination, int bytes) override;
    std::int64_t getPosition() override { return (std::int64_t) position; }
    bool setPosition (std::int64_t) override;         // kept within the bytes
    void skipNextBytes (std::int64_t bytes) override;
    const void* getData() const noexcept { return data; }
    std::size_t getDataSize() const noexcept { return size; }

private:
    std::string kept;
    const char* data = nullptr;
    std::size_t size = 0, position = 0;
};

// Bytes written into memory: its own, or added to a string of the caller's.
class MemoryOutputStream : public OutputStream
{
public:
    MemoryOutputStream() = default;
    // Into `destination`: after what's there, or over it from the start.
    MemoryOutputStream (std::string& destination, bool appendToExistingContent);
    MemoryOutputStream (const MemoryOutputStream&) = delete;
    MemoryOutputStream& operator= (const MemoryOutputStream&) = delete;

    bool write (const void* data, std::size_t bytes) override;
    std::int64_t getPosition() override { return (std::int64_t) position; }
    bool setPosition (std::int64_t) override;          // within what's written
    std::int64_t writeFromInputStream (InputStream& source, std::int64_t most) override;
    void reset() noexcept;

    const std::string& bytes() const noexcept { return *target; }
    const char* getData() const noexcept { return target->data(); }
    std::size_t getDataSize() const noexcept { return target->size(); }
    String toString() const;                           // a mark understood
    String toUTF8() const { return String (*target); }

private:
    std::string own;
    std::string* target = &own;
    std::size_t position = 0;
};

//==============================================================================
// A file read in parts. Its position may be set past the end; reads there give nothing.
class FileInputStream : public InputStream
{
public:
    explicit FileInputStream (const File&);
    ~FileInputStream() override;
    FileInputStream (const FileInputStream&) = delete;
    FileInputStream& operator= (const FileInputStream&) = delete;

    bool openedOk() const noexcept { return handle != nullptr; }
    bool failedToOpen() const noexcept { return handle == nullptr; }
    const Result& getStatus() const noexcept { return status; }
    const File& getFile() const noexcept { return file; }

    std::int64_t getTotalLength() override { return file.getSize(); }
    bool isExhausted() override { return position >= getTotalLength(); }
    int read (void* destination, int bytes) override;
    std::int64_t getPosition() override { return position; }
    bool setPosition (std::int64_t) override;

private:
    File file;
    std::FILE* handle = nullptr;
    std::int64_t position = 0;
    Result status;
};

// A file written in parts: from its end if it's there (delete it first for a new one),
// made if it isn't (not its folder).
class FileOutputStream : public OutputStream
{
public:
    explicit FileOutputStream (const File&);
    ~FileOutputStream() override;
    FileOutputStream (const FileOutputStream&) = delete;
    FileOutputStream& operator= (const FileOutputStream&) = delete;

    bool openedOk() const noexcept { return handle != nullptr && status.wasOk(); }
    bool failedToOpen() const noexcept { return handle == nullptr; }
    const Result& getStatus() const noexcept { return status; }
    const File& getFile() const noexcept { return file; }

    void flush() override;                             // onto the disk itself
    bool write (const void* data, std::size_t bytes) override;
    std::int64_t getPosition() override { return position; }
    bool setPosition (std::int64_t) override;
    Result truncate();                                 // cut off at the position

private:
    File file;
    std::FILE* handle = nullptr;
    std::int64_t position = 0;
    Result status;
};

// Bytes as text the way a file's is read: a UTF-16 mark (either order) or UTF-8's
// understood, bytes that aren't UTF-8 read as Windows' code page (cp1252), to a zero.
String textFromBytes (const std::string& bytes);

} // namespace kf
