// kf::File (decision 0194, layer 3 of stage 3; written again for Kalibre, 0201): paths,
// what's on the disk, making, moving and deleting, reading and writing, and the system's
// places, by the rules in Files.h and docs/framework/files.md.

#include "Files.h"
#include "Streams.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <random>
#include <set>
#include <thread>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <shellapi.h>
 #include <shlobj.h>
#else
 #include <dirent.h>
 #include <dlfcn.h>
 #include <fcntl.h>
 #include <fnmatch.h>
 #include <pwd.h>
 #include <sys/stat.h>
 #include <sys/time.h>
 #include <unistd.h>
#endif

#if defined (__APPLE__)
 #include <CoreFoundation/CoreFoundation.h>
 #include <copyfile.h>
 #include <objc/message.h>
 #include <objc/runtime.h>
extern "C" id NSHomeDirectory (void);   // Foundation's, a C function (its NSString is a CFString)
#endif

namespace kf
{
namespace
{
//==============================================================================
// Each system's ways

#if defined (_WIN32)
constexpr char32_t separator = U'\\';
constexpr const char* separatorText = "\\";
#else
constexpr char32_t separator = U'/';
constexpr const char* separatorText = "/";
#endif

// Names told apart by case on Linux only.
#if defined (__linux__)
constexpr bool caseSensitive = true;
#else
constexpr bool caseSensitive = false;
#endif

int compareNames (const String& a, const String& b) { return caseSensitive ? a.compare (b) : a.compareIgnoreCase (b); }

bool sameLetter (char32_t a, char32_t b) { return a == b || (! caseSensitive && text::toLower (a) == text::toLower (b)); }

#if defined (_WIN32)
std::wstring wide (const String& s)
{
    const auto& utf8 = s.toStdString();
    if (utf8.empty()) return {};
    const int length = MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), nullptr, 0);
    std::wstring w ((size_t) length, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, utf8.data(), (int) utf8.size(), w.data(), length);
    if (const auto zero = w.find (L'\0'); zero != std::wstring::npos) w.resize (zero);
    return w;
}

String fromWide (const wchar_t* w)
{
    if (w == nullptr || *w == 0) return {};
    const int units = (int) wcslen (w);
    const int length = WideCharToMultiByte (CP_UTF8, 0, w, units, nullptr, 0, nullptr, nullptr);
    std::string utf8 ((size_t) length, '\0');
    WideCharToMultiByte (CP_UTF8, 0, w, units, utf8.data(), length, nullptr, nullptr);
    return String (std::move (utf8));
}

DWORD attributesOf (const String& path) { return path.isEmpty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW (wide (path).c_str()); }

Result lastError()
{
    wchar_t words[256] = {};
    FormatMessageW (FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, GetLastError(),
                    MAKELANGID (LANG_NEUTRAL, SUBLANG_DEFAULT), words, 255, nullptr);
    return Result::fail (fromWide (words));
}

// 100 ns steps since 1601, as milliseconds since 1970.
std::int64_t msSince1970 (const FILETIME& t)
{
    ULARGE_INTEGER steps;
    steps.LowPart = t.dwLowDateTime;
    steps.HighPart = t.dwHighDateTime;
    return (std::int64_t) ((steps.QuadPart - 116444736000000000ULL) / 10000);
}

HANDLE openForWriting (const String& path)
{
    return CreateFileW (wide (path).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}
#else
bool statOf (const String& path, struct stat& info) { return path.isNotEmpty() && stat (path.toRawUTF8(), &info) == 0; }

Result lastError() { return Result::fail (String (std::strerror (errno))); }

// Open to read and write, made (rw-r--r--) if it isn't there.
int openOrMake (const String& path)
{
    const int fd = open (path.toRawUTF8(), O_RDWR);
    return fd >= 0 ? fd : open (path.toRawUTF8(), O_RDWR | O_CREAT, 0644);
}
#endif

#if defined (__APPLE__)
CFURLRef urlFor (const String& path, bool directory)
{
    const auto& utf8 = path.toStdString();
    return CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) utf8.c_str(), (CFIndex) utf8.size(), directory);
}

String fromCF (CFStringRef s)
{
    if (s == nullptr) return {};
    const auto most = CFStringGetMaximumSizeForEncoding (CFStringGetLength (s), kCFStringEncodingUTF8) + 1;
    std::string utf8 ((size_t) most, '\0');
    if (! CFStringGetCString (s, utf8.data(), most, kCFStringEncodingUTF8)) return {};
    utf8.resize (std::strlen (utf8.c_str()));
    return String (std::move (utf8));
}

// A name as the Mac's own calls give it: accents composed (NFC), whatever the disk keeps.
String composed (const char* name)
{
    CFStringRef s = CFStringCreateWithCString (nullptr, name, kCFStringEncodingUTF8);
    if (s == nullptr) return String (name);
    CFMutableStringRef m = CFStringCreateMutableCopy (nullptr, 0, s);
    CFRelease (s);
    CFStringNormalize (m, kCFStringNormalizationFormC);
    auto words = fromCF (m);
    CFRelease (m);
    return words;
}

bool hiddenOnMac (const String& path)
{
    CFURLRef url = urlFor (path, false);
    if (url == nullptr) return false;
    CFTypeRef value = nullptr;
    bool hidden = false;
    if (CFURLCopyResourcePropertyForKey (url, kCFURLIsHiddenKey, &value, nullptr) && value != nullptr)
    {
        hidden = CFBooleanGetValue ((CFBooleanRef) value);
        CFRelease (value);
    }
    CFRelease (url);
    return hidden;
}

// Foundation's and AppKit's calls, through the Objective-C runtime (this file is C++).
id objcClass (const char* name) { return (id) objc_getClass (name); }

template <typename R, typename... A>
R send (id to, const char* selector, A... args)
{
    return ((R (*) (id, SEL, A...)) objc_msgSend) (to, sel_registerName (selector), args...);
}
#endif

// The file this code is in: the program, or the plug-in or library it was built into.
String executablePath()
{
   #if defined (_WIN32)
    HMODULE module = nullptr;
    GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                        (LPCWSTR) (void*) &executablePath, &module);
    wchar_t path[MAX_PATH + 256] = {};
    GetModuleFileNameW (module, path, (DWORD) (MAX_PATH + 256));
    return fromWide (path);
   #else
    Dl_info info {};
    if (dladdr ((void*) &executablePath, &info) == 0 || info.dli_fname == nullptr) return {};
    return File::getCurrentWorkingDirectory().getChildFile (String (info.dli_fname)).getFullPathName();
   #endif
}

#if defined (__linux__)
// A place from ~/.config/user-dirs.dirs (XDG_MUSIC_DIR="$HOME/Music"), if it's a folder.
File xdgPlace (const char* key, const char* otherwise)
{
    std::vector<String> lines;
    File ("~/.config/user-dirs.dirs").readLines (lines);
    for (const auto& l : lines)
    {
        const auto line = l.trimStart();
        if (! line.startsWith (key)) continue;
        const File place (line.replace ("$HOME", File ("~").getFullPathName()).fromFirstOccurrenceOf ("=", false, false).trim().unquoted());
        if (place.isDirectory()) return place;
    }
    return File (otherwise);
}
#endif

//==============================================================================
// Paths as text

String ofChars (const std::u32string& c) { return String::fromCharacters (c); }

// The pieces between any of `breaks` (empty ones too); a break inside quotes doesn't
// break. The text stops at a zero.
std::vector<String> split (const String& text, const String& breaks, const String& quotes)
{
    std::vector<String> pieces;
    if (text.isEmpty()) return pieces;
    const auto t = text.characters(), b = breaks.characters(), q = quotes.characters();
    const auto isIn = [] (const std::u32string& set, char32_t c) { return set.find (c) != std::u32string::npos; };
    for (size_t start = 0;;)
    {
        size_t i = start;
        char32_t inQuote = 0;
        for (; i < t.size() && t[i] != 0; ++i)
        {
            const auto c = t[i];
            if (inQuote == 0 && isIn (b, c)) break;
            if (isIn (q, c)) inQuote = inQuote == 0 ? c : inQuote == c ? 0 : inQuote;
        }
        pieces.push_back (ofChars (t.substr (start, i - start)));
        if (i >= t.size() || t[i] == 0) return pieces;
        start = i + 1;
    }
}

// Each ".." taken out with the part before it, and each "."; a ".." right after another
// ".." stays, and one at the start takes the root with it.
String withoutDots (const String& path)
{
    if (! path.contains (String (".") + separatorText)) return path;
    auto parts = split (path, separatorText, "");
    bool changed = false;
    for (int i = 1; i < (int) parts.size(); ++i)
    {
        if (parts[(size_t) i] == ".." && parts[(size_t) i - 1] != "..")
        {
            parts.erase (parts.begin() + (i - 1), parts.begin() + (i + 1));
            i = std::max (0, i - 2);
            changed = true;
        }
        else if (parts[(size_t) i] == ".")
        {
            parts.erase (parts.begin() + i);
            --i;
            changed = true;
        }
    }
    return changed ? join (parts, separatorText) : path;
}

// Separators that come together made one, but a network path's two at the start.
String singleSeparators (const String& path)
{
    const String one (separatorText), two = one + one;
    const bool network = path.startsWith (two) && ! path.fromFirstOccurrenceOf (two, false, false).startsWith (one);
    auto rest = network ? path.fromFirstOccurrenceOf (two, false, false) : path;
    while (rest.contains (two)) rest = rest.replace (two, one);
    return network ? two + rest : rest;
}

// '*' any run of characters, '?' any one; both texts stop at a zero.
bool wildcardFrom (const std::u32string& w, size_t wi, const std::u32string& t, size_t ti, bool ignoreCase)
{
    for (;;)
    {
        const char32_t wc = wi < w.size() ? w[wi++] : 0;
        if (wc == U'*')
        {
            if (wi >= w.size()) return true;
            for (; ti < t.size(); ++ti)
                if (wildcardFrom (w, wi, t, ti, ignoreCase)) return true;
            return false;
        }
        const char32_t tc = ti < t.size() ? t[ti++] : 0;
        const bool same = wc == tc || (wc == U'?' && tc != 0) || (ignoreCase && text::toLower (wc) == text::toLower (tc));
        if (! same) return false;
        if (wc == 0) return true;
    }
}

bool wildcardMatches (const String& name, const String& wildcard, bool ignoreCase)
{
    const auto toZero = [] (std::u32string s)
    {
        if (const auto zero = s.find (U'\0'); zero != std::u32string::npos) s.resize (zero);
        return s;
    };
    return wildcardFrom (toZero (wildcard.characters()), 0, toZero (name.characters()), 0, ignoreCase);
}

// ";" or "," between wildcards (not inside quotes), each trimmed, empty ones dropped.
std::vector<String> wildcardsIn (const String& wildcard)
{
    std::vector<String> each;
    for (const auto& w : split (wildcard, ";,", "\"'"))
        if (auto trimmed = w.trim(); trimmed.isNotEmpty()) each.push_back (trimmed);
    return each;
}

std::string realPathOf (const File& f, bool& found)
{
    std::error_code ec;
    const auto real = std::filesystem::weakly_canonical (f.toPath(), ec).u8string();
    found = ! ec;
    return std::string (real.begin(), real.end());
}

//==============================================================================
// Text and bytes

// Whether bytes are UTF-8 (to a zero, or their end): no overlong forms, no surrogates,
// nothing past U+10FFFF.
bool isUtf8 (const unsigned char* p, size_t n)
{
    for (size_t i = 0; i < n; ++i)
    {
        const auto lead = p[i];
        if (lead == 0) return true;
        if (lead < 0x80) continue;
        const int more = lead < 0xc0 ? 0 : lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : lead <= 0xf4 ? 3 : 0;
        if (more == 0) return false;
        std::uint32_t whole = lead;   // the bytes side by side, compared as one number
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

// Text as a file's bytes: UTF-8, or UTF-16 little-endian (its mark first if asked); line
// ends made "\r\n" or "\n" when asked for one of those, otherwise left. Text that holds
// bytes that aren't UTF-8 goes out with each made U+FFFD.
std::string textAsBytes (const String& text, bool asUnicode, bool withMark, const char* lineEnd)
{
    const bool toUnix = lineEnd != nullptr && std::strcmp (lineEnd, "\n") == 0;
    const bool toWindows = lineEnd != nullptr && std::strcmp (lineEnd, "\r\n") == 0;
    std::string bytes;
    if (asUnicode)
    {
        if (withMark) bytes += "\xff\xfe";
        const auto unit = [&bytes] (std::uint32_t u)
        {
            bytes += (char) (u & 0xff);
            bytes += (char) (u >> 8 & 0xff);
        };
        bool afterReturn = false;
        for (const auto c : text.characters())
        {
            if (c == 0) break;
            if (toWindows)
            {
                if (c == U'\n' && ! afterReturn) unit ('\r');
                afterReturn = c == U'\r';
            }
            else if (toUnix && c == U'\r') continue;
            if (c < 0x10000) unit (c);
            else
            {
                unit (0xd800 + ((c - 0x10000) >> 10));
                unit (0xdc00 + ((c - 0x10000) & 0x3ff));
            }
        }
        return bytes;
    }
    std::string mended;
    const auto& raw = text.toStdString();
    if (! isUtf8 (reinterpret_cast<const unsigned char*> (raw.data()), raw.size()))
        for (const auto c : text.characters())
        {
            if (c == 0) break;
            text::append (mended, c);
        }
    const char* from = mended.empty() ? text.toRawUTF8() : mended.c_str();
    if (toUnix)
    {
        for (; *from != 0; ++from)
            if (*from != '\r') bytes += *from;
    }
    else if (toWindows)
    {
        // Each "\n" made "\r\n", one that's already "\r\n" left.
        for (const char* p = from; *p != 0; ++p)
        {
            if (*p == '\n' && (p == from || p[-1] != '\r')) bytes += '\r';
            bytes += *p;
        }
    }
    else bytes = from;
    return bytes;
}

// A byte of Windows' code page 1252 as its character (BEL where it has none).
char32_t ofCp1252 (unsigned char c)
{
    static constexpr std::uint16_t above7f[32] = {
        0x20ac, 0x0007, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x0007, 0x017d, 0x0007,
        0x0007, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x0007, 0x017e, 0x0178 };
    return c >= 0x80 && c < 0xa0 ? above7f[c - 0x80] : c;
}

// A file's bytes as text: UTF-16 after its mark (either order), UTF-8 (after its mark if
// it has one), or else code page 1252; each to a zero.
String bytesAsText (const std::string& data)
{
    const auto* d = reinterpret_cast<const unsigned char*> (data.data());
    auto size = data.size();
    if (size == 0) return {};
    if (size == 1) return String::charToString (d[0]);
    const bool bigEndian = d[0] == 0xfe && d[1] == 0xff;
    if (bigEndian || (d[0] == 0xff && d[1] == 0xfe))
    {
        const size_t units = size / 2 - 1;
        const auto unit = [&] (size_t i) -> std::uint32_t
        {
            const auto* u = d + 2 + i * 2;
            return bigEndian ? (std::uint32_t) (u[0] << 8 | u[1]) : (std::uint32_t) (u[0] | u[1] << 8);
        };
        std::u32string chars;
        for (size_t i = 0; i < units;)
        {
            const auto first = unit (i), second = i + 1 < units ? unit (i + 1) : 0;
            if (first >= 0xd800 && first <= 0xdfff && second >= 0xdc00)   // (the second's top isn't checked)
            {
                chars += (char32_t) (0x10000 + ((first - 0xd800) << 10 | (second - 0xdc00)));
                i += 2;
                continue;
            }
            if (first == 0) break;
            chars += (char32_t) first;
            ++i;
        }
        return String::fromCharacters (chars);
    }
    if (size >= 3 && d[0] == 0xef && d[1] == 0xbb && d[2] == 0xbf)
    {
        d += 3;
        size -= 3;
    }
    const auto* const end = std::find (d, d + size, (unsigned char) 0);
    if (isUtf8 (d, size)) return String (std::string (reinterpret_cast<const char*> (d), (size_t) (end - d)));
    std::u32string chars;
    for (auto* p = d; p < end; ++p) chars += ofCp1252 (*p);
    return String::fromCharacters (chars);
}

//==============================================================================
// Folders' contents

// One name in a folder, with what the system's listing says of it.
struct Listed
{
    String name;
    bool directory = false, hidden = false;
    std::int64_t size = 0, modified = 0;
};

// A folder's names matching the system's own wildcard (case of ASCII letters ignored), in
// the system's order: "." and ".." among them.
std::vector<Listed> listFolder (const String& folder, const String& systemWildcard)
{
    std::vector<Listed> names;
   #if defined (_WIN32)
    if (folder.isEmpty()) return names;
    WIN32_FIND_DATAW found {};
    HANDLE h = FindFirstFileW (wide (File::addTrailingSeparator (folder) + systemWildcard).c_str(), &found);
    if (h == INVALID_HANDLE_VALUE) return names;
    do
        names.push_back ({ fromWide (found.cFileName), (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
                           (found.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0,
                           (std::int64_t) found.nFileSizeLow + ((std::int64_t) found.nFileSizeHigh << 32), msSince1970 (found.ftLastWriteTime) });
    while (FindNextFileW (h, &found));
    FindClose (h);
   #else
    DIR* dir = opendir (folder.toRawUTF8());
    if (dir == nullptr) return names;
    const auto inside = File::addTrailingSeparator (folder);
    while (const auto* entry = readdir (dir))
    {
       #if defined (__APPLE__)
        const auto name = composed (entry->d_name);
       #else
        const String name (entry->d_name);
       #endif
        if (fnmatch (systemWildcard.toRawUTF8(), name.toRawUTF8(), FNM_CASEFOLD) != 0) continue;   // byte by byte
        struct stat info {};
        const bool known = statOf (inside + name, info);
        Listed l { name, known && (info.st_mode & S_IFDIR) != 0, false,
                   known ? (std::int64_t) info.st_size : 0, known ? (std::int64_t) info.st_mtime * 1000 : 0 };   // whole seconds
       #if defined (__APPLE__)
        l.hidden = hiddenOnMac (inside + name);
       #else
        l.hidden = name.startsWithChar (U'.');
       #endif
        names.push_back (std::move (l));
    }
    closedir (dir);
   #endif
    return names;
}

// A folder walked: each one found (a folder before what's in it) given to `each`, until
// it says stop. Not recursive and one wildcard: the system's own match; otherwise every
// name, matched to the wildcards ignoring case where names do. A link to a folder is gone
// into by `follow`'s rule (Files.h).
struct Walk
{
    int what;
    bool recursive;
    String wildcard;
    std::vector<String> wildcards;
    File::FollowSymlinks follow;
    const std::function<bool (const File::Found&)>& each;
    std::set<File> goneInto;            // noCycles: by the path each was reached by
    std::vector<std::string> inside;    // yes: the real paths of the folders it's inside

    bool wanted (const Listed& l, bool systemMatched) const
    {
        if ((what & (l.directory ? File::findDirectories : File::findFiles)) == 0) return false;
        if (! systemMatched && std::none_of (wildcards.begin(), wildcards.end(), [&] (const String& w) { return wildcardMatches (l.name, w, ! caseSensitive); }))
            return false;
        return (what & File::ignoreHiddenFiles) == 0 || ! l.hidden;
    }

    // Whether to go into it (and, for ::yes, remembered as being inside it).
    bool goInto (const File& folder)
    {
        switch (follow)
        {
            case File::FollowSymlinks::no:
                return ! folder.isSymbolicLink();
            case File::FollowSymlinks::noCycles:
            {
                const bool into = ! folder.isSymbolicLink() || goneInto.count (folder.getLinkedTarget()) == 0;
                if (into) goneInto.insert (folder);
                return into;
            }
            case File::FollowSymlinks::yes:
            default:
            {
                bool found = false;
                const auto real = realPathOf (folder, found);
                const bool into = ! found || std::find (inside.begin(), inside.end(), real) == inside.end();
                if (into) inside.push_back (real);
                return into;
            }
        }
    }

    bool in (const File& folder)
    {
        const bool systemMatch = ! recursive && wildcards.size() <= 1;
        for (const auto& l : listFolder (folder.getFullPathName(), systemMatch ? wildcard : String ("*")))
        {
            if (l.name.containsOnly (".")) continue;
            const auto found = File::createFileWithoutCheckingPath (File::addTrailingSeparator (folder.getFullPathName()) + l.name);
            const bool into = l.directory && recursive && ((what & File::ignoreHiddenFiles) == 0 || ! l.hidden) && goInto (found);
            if (wanted (l, systemMatch) && ! each ({ found, l.directory, l.hidden, l.size, l.modified })) return false;
            if (! into) continue;
            const bool more = in (found);
            if (follow == File::FollowSymlinks::yes) inside.pop_back();
            if (! more) return false;
        }
        return true;
    }
};
} // namespace

//==============================================================================
bool matchesWildcard (const String& text, const String& wildcard, bool ignoreCase)
{
    return wildcardMatches (text, wildcard, ignoreCase);
}

//==============================================================================
// Paths

File::File (const String& path) : fullPath (parseAbsolutePath (path)) {}

File File::createFileWithoutCheckingPath (const String& path)
{
    File f;
    f.fullPath = path;
    return f;
}

char32_t File::getSeparatorChar() noexcept { return separator; }
String File::getSeparatorString() { return separatorText; }
bool File::areFileNamesCaseSensitive() noexcept { return caseSensitive; }

String File::addTrailingSeparator (const String& path) { return path.endsWithChar (separator) ? path : path + separator; }

String File::parseAbsolutePath (const String& given)
{
    if (given.isEmpty()) return {};
   #if defined (_WIN32)
    auto path = singleSeparators (withoutDots (given.replaceCharacter (U'/', U'\\')));
    if (path.startsWithChar (separator))
    {
        if (path[1] != separator)   // "\\folder": on the working folder's drive
            path = getCurrentWorkingDirectory().getFullPathName().substring (0, 2) + path;
    }
    else if (! path.containsChar (U':'))
        return getCurrentWorkingDirectory().getChildFile (path).getFullPathName();
   #else
    auto path = singleSeparators (withoutDots (given));
    if (path.startsWithChar (U'~'))
    {
        if (path[1] == separator || path[1] == 0)
            path = getSpecialLocation (userHomeDirectory).getFullPathName() + path.substring (1);
        else if (const auto* account = getpwnam (path.substring (1).upToFirstOccurrenceOf ("/", false, false).toRawUTF8()))
            path = addTrailingSeparator (String (account->pw_dir)) + path.fromFirstOccurrenceOf ("/", false, false);   // "~name/..."
    }
    else if (! path.startsWithChar (separator))
        return getCurrentWorkingDirectory().getChildFile (path).getFullPathName();
   #endif
    while (path.endsWithChar (separator) && path != String (separatorText))
        path = path.dropLastCharacters (1);
    return path;
}

bool File::isAbsolutePath (const String& path)
{
    const auto first = path[0];
   #if defined (_WIN32)
    return first == separator || first == U'/' || (first != 0 && path[1] == U':');
   #else
    return first == separator || first == U'~';
   #endif
}

File File::getChildFile (const String& relative) const
{
   #if defined (_WIN32)
    if (relative.containsChar (U'/')) return getChildFile (relative.replaceCharacter (U'/', U'\\'));
    // One separator first: a place on this file's drive, or its network share.
    if (relative[0] == separator && relative[1] != separator)
    {
        String root;
        if (fullPath[1] == U':') root = fullPath.substring (0, 2);
        else if (fullPath.startsWith ("\\\\"))
        {
            const auto afterServer = fullPath.indexOfChar (2, separator);
            const auto afterShare = afterServer < 0 ? -1 : fullPath.indexOfChar (afterServer + 1, separator);
            root = afterShare < 0 ? fullPath : fullPath.substring (0, afterShare);
        }
        if (root.isNotEmpty()) return File (root + relative);
    }
   #endif
    if (isAbsolutePath (relative)) return File (relative);

    // Each "./" passed over, and each "../" a folder up, from the start.
    auto path = fullPath;
    const auto r = relative.characters();
    const auto at = [&r] (size_t k) -> char32_t { return k < r.size() ? r[k] : 0; };
    const auto pastSeparators = [&] (size_t k) { while (at (k) == separator) ++k; return k; };
    size_t i = 0;
    for (;;)
    {
        if (at (i) != U'.') break;
        if (at (i + 1) == separator || at (i + 1) == 0)
        {
            i = pastSeparators (i + 1);
            continue;
        }
        if (at (i + 1) == U'.' && (at (i + 2) == separator || at (i + 2) == 0))
        {
            if (const auto slash = path.lastIndexOfChar (separator); slash >= 0) path = path.substring (0, slash);
            i = pastSeparators (i + 2);
            continue;
        }
        break;
    }
    std::u32string rest;
    for (; i < r.size() && r[i] != 0; ++i) rest += r[i];
    return File (addTrailingSeparator (path) + ofChars (rest));
}

File File::getSiblingFile (const String& name) const { return getParentDirectory().getChildFile (name); }

String File::getPathUpToLastSlash() const
{
    const auto slash = fullPath.lastIndexOfChar (separator);
    return slash > 0 ? fullPath.substring (0, slash) : slash == 0 ? String (separatorText) : fullPath;
}

File File::getParentDirectory() const { return createFileWithoutCheckingPath (getPathUpToLastSlash()); }

String File::getFileName() const { return fullPath.substring (fullPath.lastIndexOfChar (separator) + 1); }

String File::getFileNameWithoutExtension() const
{
    const auto nameStart = fullPath.lastIndexOfChar (separator) + 1;
    const auto dot = fullPath.lastIndexOfChar (U'.');
    return dot > nameStart ? fullPath.substring (nameStart, dot) : fullPath.substring (nameStart);
}

String File::getFileExtension() const
{
    const auto dot = fullPath.lastIndexOfChar (U'.');
    return dot > fullPath.lastIndexOfChar (separator) ? fullPath.substring (dot) : String();
}

bool File::hasFileExtension (const String& extensions) const
{
    if (extensions.isEmpty()) return fullPath.lastIndexOfChar (U'.') <= fullPath.lastIndexOfChar (separator);
    if (const auto semicolon = extensions.indexOfChar (U';'); semicolon >= 0)
        return hasFileExtension (extensions.substring (0, semicolon).trimEnd())
            || hasFileExtension (extensions.substring (semicolon + 1).trimStart());
    if (! fullPath.endsWithIgnoreCase (extensions)) return false;
    if (extensions[0] == U'.') return true;
    const auto dotAt = fullPath.length() - extensions.length() - 1;
    return dotAt >= 0 && fullPath[dotAt] == U'.';
}

File File::withFileExtension (const String& extension) const
{
    if (fullPath.isEmpty()) return {};
    auto name = getFileName();
    if (const auto dot = name.lastIndexOfChar (U'.'); dot >= 0) name = name.substring (0, dot);
    if (extension.isNotEmpty() && extension[0] != U'.') name += ".";
    return getSiblingFile (name + extension);
}

bool File::isAChildOf (const File& folder) const
{
    if (folder.fullPath.isEmpty()) return false;
    const auto above = getPathUpToLastSlash();
    if (compareNames (folder.fullPath, above) == 0) return true;
    return folder.fullPath.length() < above.length() && getParentDirectory().isAChildOf (folder);
}

bool File::isRoot() const { return fullPath.isNotEmpty() && *this == getParentDirectory(); }

bool File::operator== (const File& other) const { return compareNames (fullPath, other.fullPath) == 0; }
bool File::operator< (const File& other) const { return compareNames (fullPath, other.fullPath) < 0; }

String File::getRelativePathFrom (const File& folder) const
{
    if (folder == *this) return ".";
    auto ours = fullPath;
    while (ours.endsWithChar (separator)) ours = ours.dropLastCharacters (1);
    const auto from = addTrailingSeparator (folder.existsAsFile() ? folder.getParentDirectory().getFullPathName() : folder.fullPath);
    const auto a = ours.characters(), b = from.characters();
    // How far the two agree, to the separator after the last part they share.
    size_t shared = 0;
    for (size_t i = 0;; ++i)
    {
        const char32_t ca = i < a.size() ? a[i] : 0, cb = i < b.size() ? b[i] : 0;
        if (ca == 0 || ! sameLetter (ca, cb)) break;
        if (ca == separator) shared = i + 1;
    }
    if (shared == 0 || (shared == 1 && ours[1] == separator)) return fullPath;   // nothing shared but the root
    int ups = 0;
    for (size_t i = shared; i < b.size() && b[i] != 0; ++i)
        if (b[i] == separator) ++ups;
    const auto tail = ofChars (a.substr (std::min (shared, a.size())));
    return ups == 0 ? tail : String::repeatedString (String ("..") + separatorText, ups) + tail;
}

std::filesystem::path File::toPath() const
{
    const auto& utf8 = fullPath.toStdString();
    return std::filesystem::path (std::u8string (utf8.begin(), utf8.end()));
}

String File::createLegalFileName (const String& original)
{
    constexpr int longest = 128;
    auto name = original.removeCharacters ("\"#@,;:<>*^|?\\/");
    const auto length = name.length();
    if (length <= longest) return name;
    // Cut to fit, keeping an extension of up to 11 characters.
    const auto dot = name.lastIndexOfChar (U'.');
    return dot > std::max (0, length - 12) ? name.substring (0, longest - (length - dot)) + name.substring (dot)
                                           : name.substring (0, longest);
}

//==============================================================================
// What's on the disk

bool File::exists() const
{
   #if defined (_WIN32)
    return attributesOf (fullPath) != INVALID_FILE_ATTRIBUTES;
   #else
    return fullPath.isNotEmpty() && access (fullPath.toRawUTF8(), F_OK) == 0;
   #endif
}

bool File::existsAsFile() const
{
   #if defined (_WIN32)
    return fullPath.isNotEmpty() && (attributesOf (fullPath) & FILE_ATTRIBUTE_DIRECTORY) == 0;
   #else
    return exists() && ! isDirectory();
   #endif
}

bool File::isDirectory() const
{
   #if defined (_WIN32)
    const auto a = attributesOf (fullPath);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
   #else
    struct stat info {};
    return statOf (fullPath, info) && (info.st_mode & S_IFDIR) != 0;
   #endif
}

bool File::isHidden() const
{
   #if defined (_WIN32)
    return (attributesOf (fullPath) & FILE_ATTRIBUTE_HIDDEN) != 0;
   #elif defined (__APPLE__)
    return hiddenOnMac (fullPath);
   #else
    return getFileName().startsWithChar (U'.');
   #endif
}

bool File::isSymbolicLink() const
{
   #if defined (_WIN32)
    const auto a = attributesOf (fullPath);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
   #else
    struct stat info {};
    return fullPath.isNotEmpty() && lstat (fullPath.toRawUTF8(), &info) == 0 && S_ISLNK (info.st_mode);
   #endif
}

std::int64_t File::getSize() const
{
   #if defined (_WIN32)
    WIN32_FILE_ATTRIBUTE_DATA a {};
    if (! GetFileAttributesExW (wide (fullPath).c_str(), GetFileExInfoStandard, &a)) return 0;
    return (std::int64_t) a.nFileSizeHigh << 32 | a.nFileSizeLow;
   #else
    struct stat info {};
    return statOf (fullPath, info) ? (std::int64_t) info.st_size : 0;
   #endif
}

std::int64_t File::getLastModificationTime() const
{
   #if defined (_WIN32)
    WIN32_FILE_ATTRIBUTE_DATA a {};
    return GetFileAttributesExW (wide (fullPath).c_str(), GetFileExInfoStandard, &a) ? msSince1970 (a.ftLastWriteTime) : 0;
   #else
    struct stat info {};
    if (! statOf (fullPath, info)) return 0;
   #if defined (__APPLE__)
    return (std::int64_t) info.st_mtimespec.tv_sec * 1000 + info.st_mtimespec.tv_nsec / 1000000;
   #else
    return (std::int64_t) info.st_mtim.tv_sec * 1000 + info.st_mtim.tv_nsec / 1000000;
   #endif
   #endif
}

bool File::setLastModificationTime (std::int64_t ms) const
{
   #if defined (_WIN32)
    const HANDLE h = openForWriting (fullPath);
    if (h == INVALID_HANDLE_VALUE) return false;
    const auto steps = (std::uint64_t) (ms * 10000 + 116444736000000000LL);
    FILETIME modified {};
    modified.dwLowDateTime = (DWORD) steps;
    modified.dwHighDateTime = (DWORD) (steps >> 32);
    const bool done = SetFileTime (h, nullptr, nullptr, ms != 0 ? &modified : nullptr) != 0;
    CloseHandle (h);
    return done;
   #else
    struct stat info {};
    if (ms == 0 || ! statOf (fullPath, info)) return false;
   #if defined (__APPLE__)
    struct timeval times[2];   // last read (kept), last changed
    times[0].tv_sec = info.st_atimespec.tv_sec;
    times[0].tv_usec = (suseconds_t) (info.st_atimespec.tv_nsec / 1000);
    times[1].tv_sec = (time_t) (ms / 1000);
    times[1].tv_usec = (suseconds_t) (ms % 1000 * 1000);
    return utimes (fullPath.toRawUTF8(), times) == 0;
   #else
    struct timespec times[2];   // last read (kept), last changed
    times[0] = info.st_atim;
    times[1].tv_sec = (time_t) (ms / 1000);
    times[1].tv_nsec = (long) (ms % 1000 * 1000000);
    return utimensat (AT_FDCWD, fullPath.toRawUTF8(), times, 0) == 0;
   #endif
   #endif
}

// Whether it can be written: itself if it's there, otherwise its folder.
bool File::hasWriteAccess() const
{
    if (exists())
    {
       #if defined (_WIN32)
        const auto a = attributesOf (fullPath);
        return a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY) != 0 || (a & FILE_ATTRIBUTE_READONLY) == 0;
       #elif defined (__linux__)
        return geteuid() == 0 || access (fullPath.toRawUTF8(), W_OK) == 0;
       #else
        return access (fullPath.toRawUTF8(), W_OK) == 0;
       #endif
    }
    return ! isDirectory() && fullPath.containsChar (separator) && getParentDirectory().hasWriteAccess();
}

bool File::isNonEmptyDirectory() const
{
    if (! isDirectory()) return false;
    const auto names = listFolder (fullPath, "*");
    return std::any_of (names.begin(), names.end(), [] (const Listed& l) { return ! l.name.containsOnly ("."); });
}

//==============================================================================
// Making, moving, deleting

Result File::create() const
{
    if (exists()) return Result::ok();
    const auto folder = getParentDirectory();
    if (folder == *this) return Result::fail ("Cannot create parent directory");
    if (auto made = folder.createDirectory(); made.failed()) return made;
   #if defined (_WIN32)
    const HANDLE h = openForWriting (fullPath);
    if (h == INVALID_HANDLE_VALUE) return lastError();
    CloseHandle (h);
   #else
    const int fd = openOrMake (fullPath);
    if (fd < 0) return lastError();
    close (fd);
   #endif
    return Result::ok();
}

Result File::createDirectory() const
{
    if (isDirectory()) return Result::ok();
    const auto folder = getParentDirectory();
    if (folder == *this) return Result::fail ("Cannot create parent directory");
    if (auto made = folder.createDirectory(); made.failed()) return made;
    const auto path = fullPath.trimCharactersAtEnd (separatorText);
   #if defined (_WIN32)
    return CreateDirectoryW (wide (path).c_str(), nullptr) ? Result::ok() : lastError();
   #else
    return mkdir (path.toRawUTF8(), 0777) == 0 ? Result::ok() : lastError();
   #endif
}

bool File::deleteFile() const
{
   #if defined (_WIN32)
    if (! exists()) return true;
    const auto path = wide (fullPath);
    return (isDirectory() ? RemoveDirectoryW (path.c_str()) : DeleteFileW (path.c_str())) != 0;
   #else
    if (! isSymbolicLink())   // a link is taken away itself, even one to nothing
    {
        if (! exists()) return true;
        if (isDirectory()) return rmdir (fullPath.toRawUTF8()) == 0;
    }
    return remove (fullPath.toRawUTF8()) == 0;
   #endif
}

bool File::deleteRecursively (bool followSymlinks) const
{
    bool allGone = true;
    if (isDirectory() && (followSymlinks || ! isSymbolicLink()))
        for (const auto& inside : findChildFiles (findFilesAndDirectories, false))
            allGone = inside.deleteRecursively (followSymlinks) && allGone;
    return deleteFile() && allGone;
}

bool File::copyInternal (const File& to) const
{
   #if defined (_WIN32)
    return CopyFileW (wide (fullPath).c_str(), wide (to.fullPath).c_str(), false) != 0;
   #elif defined (__APPLE__)
    // The whole of it, folders too, never onto something already there (copyfile would
    // copy into a folder).
    if (! exists() || to.exists() || to.isSymbolicLink()) return false;
    return copyfile (fullPath.toRawUTF8(), to.fullPath.toRawUTF8(), nullptr,
                     COPYFILE_ALL | (isDirectory() ? COPYFILE_RECURSIVE : 0)) == 0;
   #else
    const int in = open (fullPath.toRawUTF8(), O_RDONLY);
    if (in < 0) return false;
    bool copied = false;
    if (to.deleteFile())
    {
        if (const int out = open (to.fullPath.toRawUTF8(), O_RDWR | O_CREAT, 0644); out >= 0)
        {
            std::int64_t total = 0;
            char part[65536];
            copied = true;
            for (;;)
            {
                const auto n = read (in, part, sizeof (part));
                if (n == 0) break;
                if (n < 0 || write (out, part, (size_t) n) != n)
                {
                    copied = false;
                    break;
                }
                total += n;
            }
            close (out);
            copied = copied && total == getSize();
            if (! copied) to.deleteFile();
        }
    }
    close (in);
    return copied;
   #endif
}

bool File::moveInternal (const File& to) const
{
   #if defined (_WIN32)
    return MoveFileW (wide (fullPath).c_str(), wide (to.fullPath).c_str()) != 0;
   #else
    if (rename (fullPath.toRawUTF8(), to.fullPath.toRawUTF8()) == 0) return true;
    // Another disk: copied, then this one deleted (not a folder with things in it).
    if (isNonEmptyDirectory() || ! hasWriteAccess() || ! copyInternal (to)) return false;
    if (deleteFile()) return true;
    to.deleteFile();
    return false;
   #endif
}

bool File::replaceInternal (const File& to) const
{
   #if defined (_WIN32)
    return ReplaceFileW (wide (to.fullPath).c_str(), wide (fullPath).c_str(), nullptr,
                         REPLACEFILE_IGNORE_MERGE_ERRORS | 4 /* REPLACEFILE_IGNORE_ACL_ERRORS */, nullptr, nullptr) != 0;
   #else
    return moveInternal (to);
   #endif
}

bool File::replaceFileIn (const File& target) const
{
    if (target.fullPath == fullPath) return true;
    if (! target.exists()) return moveFileTo (target);
    if (! replaceInternal (target)) return false;
    deleteFile();
    return true;
}

bool File::moveFileTo (const File& to) const
{
    if (to.fullPath == fullPath) return true;
    if (! exists()) return false;
    const bool onlyCaseChanges = ! caseSensitive && *this == to;   // then what's there is this one
    if (! onlyCaseChanges && ! to.deleteFile()) return false;
    return moveInternal (to);
}

bool File::copyFileTo (const File& to) const
{
    return *this == to || (exists() && to.deleteFile() && copyInternal (to));
}

bool File::moveToTrash() const
{
    if (! exists()) return true;
   #if defined (_WIN32)
    auto path = wide (fullPath);
    path.push_back (L'\0');   // the list ends with two
    SHFILEOPSTRUCTW op {};
    op.wFunc = FO_DELETE;
    op.pFrom = path.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOERRORUI | FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOCONFIRMMKDIR | FOF_RENAMEONCOLLISION;
    return SHFileOperationW (&op) == 0;
   #elif defined (__APPLE__)
    CFURLRef url = urlFor (fullPath, isDirectory());
    if (url == nullptr) return false;
    id error = nullptr;
    const bool done = send<BOOL> (send<id> (objcClass ("NSFileManager"), "defaultManager"),
                                  "trashItemAtURL:resultingItemURL:error:", (id) url, (id*) nullptr, &error);
    CFRelease (url);
    return done;
   #else
    // GIO's: the desktop's own trash, with what it needs to put it back.
    static void* const gio = []
    {
        void* lib = dlopen ("libgio-2.0.so.0", RTLD_NOW);
        return lib != nullptr ? lib : dlopen ("libgio-2.0.so", RTLD_NOW);
    }();
    if (gio == nullptr) return false;
    static const auto fileFor = (void* (*) (const char*)) dlsym (gio, "g_file_new_for_path");
    static const auto release = (void (*) (void*)) dlsym (gio, "g_object_unref");
    static const auto trash = (int (*) (void*, void*, void*)) dlsym (gio, "g_file_trash");
    if (fileFor == nullptr || release == nullptr || trash == nullptr) return false;
    void* file = fileFor (fullPath.toRawUTF8());
    const bool done = trash (file, nullptr, nullptr) != 0;
    release (file);
    return done;
   #endif
}

void File::revealToUser() const
{
   #if defined (_WIN32)
    if (auto* item = ILCreateFromPathW (wide (fullPath).c_str()))
    {
        SHOpenFolderAndSelectItems (item, 0, nullptr, 0);
        ILFree (item);
    }
   #elif defined (__APPLE__)
    if (! exists())
    {
        if (getParentDirectory().exists()) getParentDirectory().revealToUser();
        return;
    }
    CFStringRef path = CFStringCreateWithCString (nullptr, fullPath.toRawUTF8(), kCFStringEncodingUTF8);
    if (path == nullptr) return;
    if (id workspace = send<id> (objcClass ("NSWorkspace"), "sharedWorkspace"))
        send<BOOL> (workspace, "selectFile:inFileViewerRootedAtPath:", (id) path, (id) CFSTR (""));
    CFRelease (path);
   #else
    // The folder (a file's own folder) opened by the first of these that's there.
    const auto folder = isDirectory() ? *this : getParentDirectory();
    if (! folder.isDirectory()) return;
    const auto quoted = folder.fullPath.trim().quoted();
    String command;
    for (const auto* opener : { "xdg-open", "/etc/alternatives/x-www-browser", "firefox", "mozilla",
                                "google-chrome", "chromium-browser", "opera", "konqueror" })
        command += (command.isEmpty() ? String() : String (" || ")) + opener + " " + quoted;
    if (fork() == 0)
    {
        setsid();
        const char* const argv[] = { "/bin/sh", "-c", command.toRawUTF8(), nullptr };
        execv (argv[0], (char**) argv);
        _exit (0);
    }
   #endif
}

File File::getNonexistentChildFile (const String& suggestedPrefix, const String& suffix, bool brackets) const
{
    auto f = getChildFile (suggestedPrefix + suffix);
    if (! f.exists()) return f;
    // "Song (2)" counts on from its number, in brackets whatever was asked.
    int number = 1;
    auto prefix = suggestedPrefix;
    if (prefix.trim().endsWithChar (U')'))
    {
        brackets = true;
        const auto open = prefix.lastIndexOfChar (U'('), close = prefix.lastIndexOfChar (U')');
        if (open > 0 && close > open && prefix.substring (open + 1, close).containsOnly ("0123456789"))
        {
            number = prefix.substring (open + 1, close).getIntValue();
            prefix = prefix.substring (0, open);
        }
    }
    const auto last = prefix.getLastCharacter();
    const String between = brackets ? "(" : (last >= U'0' && last <= U'9') ? "_" : "";
    const String after = brackets ? ")" : "";
    do f = getChildFile (prefix + between + String (++number) + after + suffix);
    while (f.exists());
    return f;
}

File File::getNonexistentSibling (bool brackets) const
{
    if (! exists()) return *this;
    return getParentDirectory().getNonexistentChildFile (getFileNameWithoutExtension(), getFileExtension(), brackets);
}

//==============================================================================
// Reading and writing

bool File::loadFileAsData (std::string& bytes) const
{
    if (! existsAsFile()) return false;
   #if defined (_WIN32)
    std::FILE* in = _wfopen (wide (fullPath).c_str(), L"rb");
   #else
    std::FILE* in = std::fopen (fullPath.toRawUTF8(), "rb");
   #endif
    if (in == nullptr) return false;
    std::int64_t total = 0;
    char part[65536];
    while (const auto n = std::fread (part, 1, sizeof (part), in))
    {
        bytes.append (part, n);
        total += (std::int64_t) n;
    }
    std::fclose (in);
    return total == getSize();
}

String File::loadFileAsString() const
{
    if (! existsAsFile()) return {};
    std::string bytes;
    loadFileAsData (bytes);
    return bytesAsText (bytes);
}

void File::readLines (std::vector<String>& lines) const
{
    // A line ends at "\n", "\r\n" or "\r"; what's after the last is a line too.
    const auto t = loadFileAsString().characters();
    if (t.empty() || t[0] == 0) return;
    for (size_t start = 0, i = 0;; ++i)
    {
        const char32_t c = i < t.size() ? t[i] : 0;
        if (c != 0 && c != U'\n' && c != U'\r') continue;
        lines.push_back (ofChars (t.substr (start, i - start)));
        if (c == 0) return;
        if (c == U'\r' && i + 1 < t.size() && t[i + 1] == U'\n') ++i;
        start = i + 1;
    }
}

bool File::appendData (const void* data, std::size_t bytes) const
{
    if (bytes == 0) return true;
   #if defined (_WIN32)
    const HANDLE h = openForWriting (fullPath);
    if (h == INVALID_HANDLE_VALUE) return false;
    SetFilePointer (h, 0, nullptr, FILE_END);
    DWORD written = 0;
    const bool done = WriteFile (h, data, (DWORD) bytes, &written, nullptr) && written == bytes;
    CloseHandle (h);
    return done;
   #else
    const int fd = openOrMake (fullPath);
    if (fd < 0) return false;
    lseek (fd, 0, SEEK_END);
    for (const auto* p = static_cast<const char*> (data); bytes > 0;)
    {
        const auto n = write (fd, p, bytes);
        if (n <= 0)
        {
            close (fd);
            return false;
        }
        p += n;
        bytes -= (size_t) n;
    }
    return close (fd) == 0;
   #endif
}

bool File::writeText (const String& text, bool asUnicode, bool withMark, const char* lineEnd) const
{
    const auto bytes = textAsBytes (text, asUnicode, withMark, lineEnd);
    if (! bytes.empty()) return appendData (bytes.data(), bytes.size());
    // Nothing to write: the file made all the same if it isn't there (not its folder);
    // a folder can't be written.
    if (isDirectory()) return false;
    if (exists()) return true;
   #if defined (_WIN32)
    const HANDLE h = openForWriting (fullPath);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle (h);
    return true;
   #else
    const int fd = open (fullPath.toRawUTF8(), O_RDWR | O_CREAT, 0644);
    return fd >= 0 && close (fd) == 0;
   #endif
}

bool File::appendText (const String& text, bool asUnicode, bool withMark, const char* lineEnd) const
{
    return writeText (text, asUnicode, withMark, lineEnd);
}

namespace
{
// A hidden file beside the one to be written, named after it, never one that's there.
File hiddenBeside (const File& target)
{
    static std::atomic<unsigned> counter { (unsigned) std::random_device{}() };
    const auto n = counter.fetch_add (0x9e3779b9u) ^ (unsigned) std::chrono::steady_clock::now().time_since_epoch().count();
    return target.getParentDirectory().getNonexistentChildFile ("." + target.getFileNameWithoutExtension() + "_temp" + String::toHexString ((long long) n),
                                                                target.getFileExtension(), false);
}

// What's been written to the file, out of the system's memory and onto the disk. False only
// if the disk refused it; a place that can't be asked (some network folders) is taken as is.
bool onDisk (const File& f)
{
   #if defined (_WIN32)
    const HANDLE h = openForWriting (f.getFullPathName());
    if (h == INVALID_HANDLE_VALUE) return true;
    const bool done = FlushFileBuffers (h) != 0;
    const auto why = done ? 0 : GetLastError();
    CloseHandle (h);
    return done || (why != ERROR_DISK_FULL && why != ERROR_HANDLE_DISK_FULL && why != ERROR_WRITE_FAULT && why != ERROR_IO_DEVICE);
   #else
    const int fd = open (f.getFullPathName().toRawUTF8(), O_RDONLY);
    if (fd < 0) return true;
    const bool done = fsync (fd) == 0;
    const int why = done ? 0 : errno;
    close (fd);
    return done || (why != EIO && why != ENOSPC && why != EDQUOT);
   #endif
}

// The written one put in the target's place: tried five times, a tenth of a second apart
// (another program may hold the target for a moment, on Windows); gone after, whatever
// happened.
bool swapIn (const File& written, const File& target)
{
    // Its bytes on the disk itself first: otherwise a power cut just after could leave the
    // new name on a file with nothing in it, and the old one gone (0220).
    if (written.exists() && onDisk (written))
        for (int tries = 0; tries < 5; ++tries)
        {
            if (written.replaceFileIn (target)) return true;
            std::this_thread::sleep_for (std::chrono::milliseconds (100));
        }
    written.deleteFile();
    return false;
}
} // namespace

File File::hiddenSibling() const { return hiddenBeside (*this); }
bool File::swapInto (const File& target) const { return swapIn (*this, target); }

bool File::replaceWithText (const String& text, bool asUnicode, bool withMark, const char* lineEnd) const
{
    const auto beside = hiddenBeside (*this);
    if (! beside.writeText (text, asUnicode, withMark, lineEnd))   // the old file left as it was
    {
        beside.deleteFile();
        return false;
    }
    return swapIn (beside, *this);
}

bool File::replaceWithData (const void* data, std::size_t bytes) const
{
    if (bytes == 0) return deleteFile();
    const auto beside = hiddenBeside (*this);
    if (! beside.appendData (data, bytes))
    {
        beside.deleteFile();
        return false;
    }
    return swapIn (beside, *this);
}

//==============================================================================
// A folder's contents

std::vector<File> File::findChildFiles (int what, bool recursive, const String& wildcard) const
{
    // The walk that follows links, never into a folder it's already inside.
    std::vector<File> found;
    findChildFiles (what, recursive, wildcard, FollowSymlinks::yes,
                    [&found] (const Found& f) { found.push_back (f.file); return true; });
    return found;
}

int File::getNumberOfChildFiles (int what, const String& wildcard) const
{
    return (int) findChildFiles (what, false, wildcard).size();
}

void File::findChildFiles (int what, bool recursive, const String& wildcard, FollowSymlinks follow,
                           const std::function<bool (const Found&)>& each) const
{
    Walk walk { what, recursive, wildcard, wildcardsIn (wildcard), follow, each, {}, {} };
    if (follow == FollowSymlinks::noCycles) walk.goneInto.insert (*this);
    if (follow == FollowSymlinks::yes && recursive)
    {
        bool known = false;
        const auto real = realPathOf (*this, known);
        if (known) walk.inside.push_back (real);
    }
    walk.in (*this);
}

File File::getLinkedTarget() const
{
   #if defined (_WIN32)
    // The system's final path to it, its "\\?\" taken off: a whole path, or itself.
    String path;
    const HANDLE h = CreateFileW (wide ("\\\\?\\" + fullPath).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h != INVALID_HANDLE_VALUE)
    {
        if (const auto length = GetFinalPathNameByHandleW (h, nullptr, 0, 0); length != 0)
        {
            std::vector<wchar_t> units (length + 2, 0);
            if (GetFinalPathNameByHandleW (h, units.data(), length, 0) > 0) path = fromWide (units.data());
        }
        CloseHandle (h);
    }
    if (path.startsWith ("\\\\?\\")) path = path.substring (4);
    return path.isNotEmpty() && isAbsolutePath (path) ? File (path) : *this;
   #else
    if (! isSymbolicLink()) return *this;
    // The link's own words, taken from the link's folder.
    std::vector<char> words (8194);
    const auto n = readlink (fullPath.toRawUTF8(), words.data(), words.size() - 2);
    return getSiblingFile (String (std::string (words.data(), (size_t) std::max<ssize_t> (0, n))));
   #endif
}

//==============================================================================
// The system's places

std::vector<File> File::findFileSystemRoots()
{
   #if defined (_WIN32)
    wchar_t drives[2048] = {};   // "C:\\", "D:\\"..., each ended by a zero, two at the end
    GetLogicalDriveStringsW (2048, drives);
    std::vector<String> names;
    for (const wchar_t* d = drives; *d != 0; d += wcslen (d) + 1)
        names.push_back (fromWide (d));
    sort (names, true);
    std::vector<File> roots;
    for (const auto& name : names) roots.push_back (File (name));
    return roots;
   #else
    return { File ("/") };
   #endif
}

File File::getCurrentWorkingDirectory()
{
   #if defined (_WIN32)
    wchar_t path[MAX_PATH + 256] = {};
    GetCurrentDirectoryW ((DWORD) (MAX_PATH + 256), path);
    return File (fromWide (path));
   #else
    std::vector<char> path (1024);
    while (getcwd (path.data(), path.size() - 1) == nullptr)
    {
        if (errno != ERANGE) return {};
        path.resize (path.size() * 2);
    }
    return File (String (path.data()));
   #endif
}

File File::getSpecialLocation (SpecialLocationType type)
{
   #if defined (_WIN32)
    int folder = 0;   // the shell's number for it
    switch (type)
    {
        case userHomeDirectory:              folder = CSIDL_PROFILE; break;
        case userDocumentsDirectory:         folder = CSIDL_PERSONAL; break;
        case userDesktopDirectory:           folder = CSIDL_DESKTOP; break;
        case userApplicationDataDirectory:   folder = CSIDL_APPDATA; break;
        case commonApplicationDataDirectory: folder = CSIDL_COMMON_APPDATA; break;
        case commonDocumentsDirectory:       folder = CSIDL_COMMON_DOCUMENTS; break;
        case globalApplicationsDirectory:    folder = CSIDL_PROGRAM_FILES; break;
        case windowsLocalAppData:            folder = CSIDL_LOCAL_APPDATA; break;
        case windowsProgramFilesCommon:      folder = CSIDL_PROGRAM_FILES_COMMON; break;
        case userMusicDirectory:             folder = 0x0d; break;   // CSIDL_MYMUSIC
        case userMoviesDirectory:            folder = 0x0e; break;   // CSIDL_MYVIDEO
        case userPicturesDirectory:          folder = 0x27; break;   // CSIDL_MYPICTURES
        case tempDirectory:
        {
            wchar_t path[2048] = {};
            GetTempPathW (2048, path);
            return File (fromWide (path));
        }
        case currentExecutableFile:
        case currentApplicationFile:         return File (executablePath());
    }
    wchar_t path[MAX_PATH + 256] = {};
    return SHGetSpecialFolderPathW (nullptr, path, folder, FALSE) ? File (fromWide (path)) : File();
   #elif defined (__APPLE__)
    switch (type)
    {
        case userHomeDirectory:              return File (fromCF ((CFStringRef) NSHomeDirectory()));   // the account's, not $HOME
        case userDocumentsDirectory:         return File ("~/Documents");
        case userDesktopDirectory:           return File ("~/Desktop");
        case userMusicDirectory:             return File ("~/Music");
        case userMoviesDirectory:            return File ("~/Movies");
        case userPicturesDirectory:          return File ("~/Pictures");
        case userApplicationDataDirectory:   return File ("~/Library");
        case commonApplicationDataDirectory: return File ("/Library");
        case commonDocumentsDirectory:       return File ("/Users/Shared");
        case globalApplicationsDirectory:    return File ("/Applications");
        case windowsLocalAppData:
        case windowsProgramFilesCommon:      return {};
        case tempDirectory:
        {
            // A folder of the program's own in the system's temporary one, made if need be.
            const char* system = std::getenv ("TMPDIR");
            const auto own = File (String (system != nullptr ? system : "~/Library/Caches"))
                                 .getChildFile (File (executablePath()).getFileNameWithoutExtension());
            own.createDirectory();
            return own;
        }
        case currentExecutableFile:          return File (executablePath());
        case currentApplicationFile:
        {
            // The .app the program is inside, if it is.
            const File program (executablePath());
            const auto folder = program.getParentDirectory();
            return folder.getFullPathName().endsWithIgnoreCase ("Contents/MacOS") ? folder.getParentDirectory().getParentDirectory() : program;
        }
    }
    return {};
   #else
    switch (type)
    {
        case userHomeDirectory:
        {
            if (const char* home = std::getenv ("HOME")) return File (String (home));
            if (const auto* account = getpwuid (getuid())) return File (String (account->pw_dir));
            return {};
        }
        case userDocumentsDirectory:         return xdgPlace ("XDG_DOCUMENTS_DIR", "~/Documents");
        case userMusicDirectory:             return xdgPlace ("XDG_MUSIC_DIR", "~/Music");
        case userMoviesDirectory:            return xdgPlace ("XDG_VIDEOS_DIR", "~/Videos");
        case userPicturesDirectory:          return xdgPlace ("XDG_PICTURES_DIR", "~/Pictures");
        case userDesktopDirectory:           return xdgPlace ("XDG_DESKTOP_DIR", "~/Desktop");
        case userApplicationDataDirectory:   return xdgPlace ("XDG_CONFIG_HOME", "~/.config");
        case commonDocumentsDirectory:
        case commonApplicationDataDirectory: return File ("/opt");
        case globalApplicationsDirectory:    return File ("/usr");
        case windowsLocalAppData:
        case windowsProgramFilesCommon:      return {};
        case tempDirectory:
        {
            const char* system = std::getenv ("TMPDIR");
            return File (system != nullptr ? String (system) : String ("/tmp"));
        }
        case currentExecutableFile:
        case currentApplicationFile:
        {
            // Through a link to the program, to the program itself.
            const File program (executablePath());
            if (! program.isSymbolicLink()) return program;
            std::error_code ec;
            const auto target = std::filesystem::read_symlink (program.toPath(), ec).u8string();
            return ec ? program : program.getSiblingFile (String (std::string (target.begin(), target.end())));
        }
    }
    return {};
   #endif
}

File File::createTempFile (const String& ending)
{
    static std::mt19937 random { std::random_device{}() };
    for (;;)
    {
        const auto f = getSpecialLocation (tempDirectory).getChildFile ("temp_" + String::toHexString ((long long) (std::uint32_t) random()))
                           .withFileExtension (ending);
        if (! f.exists()) return f;
    }
}

String File::descriptionOfSizeInBytes (std::int64_t bytes)
{
    if (bytes == 1) return "1 byte";
    if (bytes < 1024) return String (std::to_string (bytes)) + " bytes";
    constexpr double kb = 1024.0, mb = kb * 1024.0, gb = mb * 1024.0;
    if (bytes < 1024 * 1024) return String ((double) bytes / kb, 1) + " KB";
    if (bytes < (std::int64_t) 1024 * 1024 * 1024) return String ((double) bytes / mb, 1) + " MB";
    return String ((double) bytes / gb, 1) + " GB";
}

// A file's bytes read as its text is (Streams.h).
String textFromBytes (const std::string& bytes) { return bytesAsText (bytes); }

} // namespace kf
