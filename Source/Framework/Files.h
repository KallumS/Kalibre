/*
    kf::File - Kalibre's own files and folders (decision 0194, layer 3 of stage 3;
    written again for Kalibre, 0201). docs/framework/files.md explains it in full.

    A File is a whole path: absolute, with the system's separators, no "." or
    "..", nothing after its last name. Made from text, "~" is the home folder
    and a relative path is taken from the working folder. Two are the same
    path if their letters are, case ignored on the Mac and Windows (not on
    Linux). The calls keep the names and answers Kalibre has always used, so
    paths, songs and settings read as before.

    Writing a file whole (replaceWithText, replaceWithData) writes a hidden
    file beside it first and swaps it in, so a crash never leaves half a song,
    and a write that fails leaves the old file as it was. Text goes out as
    UTF-8 with "\r\n" line ends unless asked otherwise, and comes in with a
    UTF-16 or UTF-8 mark understood (bytes that aren't UTF-8 are read as
    Windows' code page 1252).

    The Trash and the Finder (File Explorer, the file manager) are each
    system's own: NSFileManager and NSWorkspace on the Mac, the shell on
    Windows, GIO and xdg-open on Linux.

    Proved against the kept answers in a scratch folder
    (Tests/App/TestOwnFiles.cpp), and on its own (Tests/Framework/TestFiles.cpp).
    Never the musician's own files: Kalibre's own are found through kf::folders.

    Not for the audio thread: every call may touch the disk or make a string.
*/

#pragma once

#include "Text.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace kf
{

// Done, or why not (the system's own words).
class Result
{
public:
    static Result ok() { return {}; }
    static Result fail (const String& why) { Result r; r.message = why.isEmpty() ? String ("Unknown Error") : why; r.failedFlag = true; return r; }
    bool wasOk() const noexcept { return ! failedFlag; }
    bool failed() const noexcept { return failedFlag; }
    const String& getErrorMessage() const noexcept { return message; }
    explicit operator bool() const noexcept { return ! failedFlag; }
    bool operator!() const noexcept { return failedFlag; }

private:
    String message;
    bool failedFlag = false;
};

struct FoundFile;

class File
{
public:
    File() = default;
    // A whole path, made by the rules above. Not checked against the disk.
    File (const String& absolutePath);
    File (const char* absolutePath) : File (String (absolutePath)) {}
    // From any other kind of file that gives its path as getFullPathName(). An empty
    // one is an empty kf::File.
    template <typename Other,
              typename = std::enable_if_t<! std::is_same_v<std::decay_t<Other>, File>>,
              typename = decltype (std::string (std::declval<const Other&>().getFullPathName().toStdString()))>
    File (const Other& other)
    {
        const auto path = other.getFullPathName().toStdString();
        if (! path.empty()) *this = File (String (path));
    }
    File& operator= (const String& absolutePath) { return *this = File (absolutePath); }
    File& operator= (const char* absolutePath) { return *this = File (String (absolutePath)); }
    // The text as it is, not tidied.
    static File createFileWithoutCheckingPath (const String& path);

    // The path, and its parts.
    const String& getFullPathName() const noexcept { return fullPath; }
    String getFileName() const;
    String getFileNameWithoutExtension() const;
    String getFileExtension() const;               // with its dot: ".wav"; empty if none
    bool hasFileExtension (const String& extensions) const;   // ".wav", "wav" or "wav;aif"; case ignored
    File withFileExtension (const String& extension) const;
    File getParentDirectory() const;
    File getChildFile (const String& relativePath) const;
    File getSiblingFile (const String& name) const;
    bool isAChildOf (const File& folder) const;    // anywhere inside it
    bool isRoot() const;
    String getRelativePathFrom (const File& folder) const;
    std::filesystem::path toPath() const;          // for the standard library's streams

    static bool isAbsolutePath (const String& path);
    static String createLegalFileName (const String& name);
    static String addTrailingSeparator (const String& path);
    static char32_t getSeparatorChar() noexcept;
    static String getSeparatorString();
    static bool areFileNamesCaseSensitive() noexcept;

    bool operator== (const File& other) const;
    bool operator!= (const File& other) const { return ! (*this == other); }
    bool operator< (const File& other) const;
    bool operator> (const File& other) const { return other < *this; }
    int hashCode() const { return fullPath.hashCode(); }
    long long hashCode64() const { return fullPath.hashCode64(); }

    // What's on the disk.
    bool exists() const;
    bool existsAsFile() const;
    bool isDirectory() const;
    bool isHidden() const;
    bool isSymbolicLink() const;
    // What a link points to: on the Mac and Linux the link's own words, taken from its
    // folder; on Windows the system's final path to it. Not a link: itself. (A Windows
    // .lnk shortcut isn't read: 0199 layer 6.)
    File getLinkedTarget() const;
    std::int64_t getSize() const;                  // bytes; 0 if it isn't there
    // Milliseconds since 1970: 0 if it isn't there. Whole seconds on Linux.
    std::int64_t getLastModificationTime() const;
    bool setLastModificationTime (std::int64_t millisecondsSince1970) const;

    // Making, moving, deleting.
    Result create() const;                         // an empty file, and its folders
    Result createDirectory() const;                // and its parents
    bool deleteFile() const;                       // a file, or an empty folder; true if it wasn't there
    bool deleteRecursively (bool followSymlinks = false) const;
    bool moveFileTo (const File& target) const;    // what was there is replaced
    bool copyFileTo (const File& target) const;
    bool moveToTrash() const;
    void revealToUser() const;                     // in the Finder, File Explorer or the file manager
    File getNonexistentChildFile (const String& prefix, const String& suffix, bool putNumbersInBrackets = true) const;
    File getNonexistentSibling (bool putNumbersInBrackets = true) const;

    // Reading and writing.
    String loadFileAsString() const;
    bool loadFileAsData (std::string& bytes) const;   // added to what's there; false if not all read
    void readLines (std::vector<String>& lines) const;
    bool replaceWithText (const String& text, bool asUnicode = false, bool writeUnicodeHeaderBytes = false,
                          const char* lineEndings = "\r\n") const;
    bool replaceWithData (const void* data, std::size_t bytes) const;   // none: the file is deleted
    bool appendText (const String& text, bool asUnicode = false, bool writeUnicodeHeaderBytes = false,
                     const char* lineEndings = "\r\n") const;
    bool appendData (const void* data, std::size_t bytes) const;
    // This file put where `target` is, in its place (how a hidden file is swapped in).
    bool replaceFileIn (const File& target) const;
    // A file that takes long to make, made whole before it takes another's place (0246): a hidden
    // name beside this one that isn't in use, with its extension; and that file, once written,
    // swapped in for `target`, on the disk itself first. If it can't be, false: the target's as
    // it was, and the hidden file's gone.
    File hiddenSibling() const;
    bool swapInto (const File& target) const;

    // A folder's contents, in the order the system gives them.
    enum TypesOfFileToFind { findDirectories = 1, findFiles = 2, findFilesAndDirectories = 3, ignoreHiddenFiles = 4 };
    std::vector<File> findChildFiles (int whatToLookFor, bool searchRecursively, const String& wildcard = "*") const;
    int getNumberOfChildFiles (int whatToLookFor, const String& wildcard = "*") const;

    // A folder walked (0199 layer 6, the library scan): each one found, with what the
    // system's listing says of it, a folder before what's in it, until `each` returns
    // false. FollowSymlinks::noCycles: every folder gone into is remembered by the path
    // it was reached by, and a link to a folder is gone into only if what it points to
    // isn't one of those. ::no never goes into a link; ::yes always does, but never into
    // a folder it's already inside. The plain findChildFiles above is ::yes, collected.
    enum class FollowSymlinks { no, noCycles, yes };
    using Found = FoundFile;   // below
    void findChildFiles (int whatToLookFor, bool searchRecursively, const String& wildcard, FollowSymlinks,
                         const std::function<bool (const Found&)>& each) const;

    // The system's places.
    enum SpecialLocationType
    {
        userHomeDirectory, userDocumentsDirectory, userDesktopDirectory, userMusicDirectory,
        userMoviesDirectory, userPicturesDirectory, userApplicationDataDirectory,
        commonApplicationDataDirectory, commonDocumentsDirectory, tempDirectory,
        currentExecutableFile, currentApplicationFile, globalApplicationsDirectory, windowsLocalAppData,
        windowsProgramFilesCommon   // "C:\\Program Files\\Common Files" (VST3s' place); nothing elsewhere
    };
    static File getSpecialLocation (SpecialLocationType type);
    static File getCurrentWorkingDirectory();
    // The disk's roots: "/" on the Mac and Linux, each
    // drive ("C:\\", "D:\\"...) on Windows, sorted with case ignored (0199, layer 6).
    static std::vector<File> findFileSystemRoots();
    static File createTempFile (const String& fileNameEnding);
    // A size in words: "1 byte", "512 bytes", "1.5 KB", "2.0 MB", "3.1 GB".
    static String descriptionOfSizeInBytes (std::int64_t bytes);

private:
    String fullPath;
    static String parseAbsolutePath (const String& path);
    String getPathUpToLastSlash() const;
    bool isNonEmptyDirectory() const;
    bool hasWriteAccess() const;
    bool copyInternal (const File& target) const;
    bool moveInternal (const File& target) const;
    bool replaceInternal (const File& target) const;
    bool writeText (const String& text, bool asUnicode, bool writeUnicodeHeaderBytes, const char* lineEndings) const;
};

// One found by File::findChildFiles's walk.
struct FoundFile
{
    File file;
    bool isDirectory = false, isHidden = false;
    std::int64_t size = 0;
    // Milliseconds since 1970, as the listing gives it: whole seconds on the Mac and
    // Linux (unlike getLastModificationTime), to the millisecond on Windows.
    std::int64_t modified = 0;
};

// Wildcards: "*" any run of characters, "?" any one; nothing else is special.
bool matchesWildcard (const String& text, const String& wildcard, bool ignoreCase);

} // namespace kf
