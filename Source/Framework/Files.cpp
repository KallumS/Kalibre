// kf::File (decision 0194, layer 3 of stage 3): docs/framework/files.md.
// Each call follows JUCE's own (juce_File.cpp and each system's native file);
// where it differs, it says so.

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
 #include <utime.h>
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
#if defined (_WIN32)
constexpr char32_t separator = U'\\';
constexpr const char* separatorText = "\\";
#else
constexpr char32_t separator = U'/';
constexpr const char* separatorText = "/";
#endif

#if defined (__linux__)
constexpr bool caseSensitive = true;
#else
constexpr bool caseSensitive = false;
#endif

int compareFilenames (const String& a, const String& b)
{
    return caseSensitive ? a.compare (b) : a.compareIgnoreCase (b);
}

String fromChars (const std::u32string& c) { return String::fromCharacters (c); }

// StringArray::addTokens: every piece between break characters, empty ones too;
// break characters inside quotes don't break.
std::vector<String> tokens (const String& text, const String& breaks, const String& quotes)
{
    std::vector<String> out;
    if (text.isEmpty()) return out;
    const auto t = text.characters(), b = breaks.characters(), q = quotes.characters();
    size_t start = 0;
    for (;;)
    {
        size_t i = start;
        char32_t quote = 0;
        while (i < t.size() && t[i] != 0)
        {
            const auto c = t[i];
            if (quote == 0 && b.find (c) != std::u32string::npos) break;
            ++i;
            if (q.find (c) != std::u32string::npos) quote = quote == 0 ? c : (quote == c ? 0 : quote);
        }
        out.push_back (fromChars (t.substr (start, i - start)));
        if (i >= t.size() || t[i] == 0) break;
        start = i + 1;
    }
    return out;
}

// Each "/../" and "/./" taken out, as JUCE's removeEllipsis (even its quirks: a ".." at
// the start of an absolute path takes the root with it).
String removeEllipsis (const String& path)
{
   #if defined (_WIN32)
    if (! path.contains (".\\")) return path;
   #else
    if (! path.contains ("./")) return path;
   #endif
    auto toks = tokens (path, separatorText, "");
    bool changed = false;
    for (int i = 1; i < (int) toks.size(); ++i)
    {
        const auto& t = toks[(size_t) i];
        if (t == ".." && toks[(size_t) i - 1] != "..")
        {
            changed = true;
            toks.erase (toks.begin() + (i - 1), toks.begin() + (i + 1));
            i = std::max (0, i - 2);
        }
        else if (t == ".")
        {
            changed = true;
            toks.erase (toks.begin() + i);
            --i;
        }
    }
    return changed ? join (toks, separatorText) : path;
}

String normaliseSeparators (const String& path)
{
    const String sep (separatorText), twice = sep + sep;
    auto p = path;
    const bool unc = p.startsWith (twice) && ! p.fromFirstOccurrenceOf (twice, false, false).startsWith (sep);
    if (unc) p = p.fromFirstOccurrenceOf (twice, false, false);
    while (p.contains (twice)) p = p.replace (twice, sep);
    return unc ? twice + p : p;
}

enum class Fold { none, full };

bool characterMatches (char32_t wc, char32_t tc, Fold fold)
{
    if (wc == tc || (wc == U'?' && tc != 0)) return true;
    return fold == Fold::full && text::toLower (wc) == text::toLower (tc);
}

bool matchesFrom (const std::u32string& w, size_t wi, const std::u32string& t, size_t ti, Fold fold)
{
    for (;;)
    {
        const char32_t wc = wi < w.size() ? w[wi++] : 0;
        if (wc == U'*')
        {
            if (wi >= w.size()) return true;
            for (; ti < t.size(); ++ti)
                if (matchesFrom (w, wi, t, ti, fold)) return true;
            return false;
        }
        const char32_t tc = ti < t.size() ? t[ti++] : 0;
        if (! characterMatches (wc, tc, fold)) return false;
        if (wc == 0) return true;
    }
}

bool wildcardMatches (const String& name, const String& wildcard, Fold fold)
{
    auto cut = [] (std::u32string s) { if (auto z = s.find (U'\0'); z != std::u32string::npos) s.resize (z); return s; };
    return matchesFrom (cut (wildcard.characters()), 0, cut (name.characters()), 0, fold);
}

#if defined (_WIN32)
std::wstring wide (const String& s)
{
    const auto& u = s.toStdString();
    if (u.empty()) return {};
    const int n = MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), n);
    if (auto z = w.find (L'\0'); z != std::wstring::npos) w.resize (z);
    return w;
}

String fromWide (const wchar_t* w)
{
    if (w == nullptr || *w == 0) return {};
    const int len = (int) wcslen (w);
    const int n = WideCharToMultiByte (CP_UTF8, 0, w, len, nullptr, 0, nullptr, nullptr);
    std::string u ((size_t) n, '\0');
    WideCharToMultiByte (CP_UTF8, 0, w, len, u.data(), n, nullptr, nullptr);
    return String (std::move (u));
}

DWORD attributesOf (const String& path)
{
    return path.isEmpty() ? INVALID_FILE_ATTRIBUTES : GetFileAttributesW (wide (path).c_str());
}

Result lastError()
{
    wchar_t buffer[256] = {};
    FormatMessageW (FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, GetLastError(),
                    MAKELANGID (LANG_NEUTRAL, SUBLANG_DEFAULT), buffer, 255, nullptr);
    return Result::fail (fromWide (buffer));
}

std::int64_t fileTimeToMs (const FILETIME& ft)
{
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return (std::int64_t) ((u.QuadPart - 116444736000000000ULL) / 10000);
}
#else
bool statOf (const String& path, struct stat& info)
{
    return path.isNotEmpty() && stat (path.toRawUTF8(), &info) == 0;
}

Result lastError() { return Result::fail (String (std::strerror (errno))); }
#endif

#if defined (__APPLE__)
CFURLRef urlFor (const String& path, bool directory)
{
    const auto& u = path.toStdString();
    return CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) u.c_str(), (CFIndex) u.size(), directory);
}

String fromCF (CFStringRef s)
{
    if (s == nullptr) return {};
    const auto len = CFStringGetLength (s);
    const auto most = CFStringGetMaximumSizeForEncoding (len, kCFStringEncodingUTF8) + 1;
    std::string out ((size_t) most, '\0');
    if (! CFStringGetCString (s, out.data(), most, kCFStringEncodingUTF8)) return {};
    out.resize (std::strlen (out.c_str()));
    return String (std::move (out));
}

// As JUCE reads names on the Mac: accents composed (NFC), whatever the disk keeps.
String precomposed (const char* name)
{
    CFStringRef s = CFStringCreateWithCString (nullptr, name, kCFStringEncodingUTF8);
    if (s == nullptr) return String (name);
    CFMutableStringRef m = CFStringCreateMutableCopy (nullptr, 0, s);
    CFRelease (s);
    CFStringNormalize (m, kCFStringNormalizationFormC);
    auto out = fromCF (m);
    CFRelease (m);
    return out;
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

// Foundation's and AppKit's own calls, through the Objective-C runtime (this file is
// C++): NSFileManager's trash and NSWorkspace's Reveal, as JUCE's.
id objcClass (const char* name) { return (id) objc_getClass (name); }
template <typename R, typename... A>
R send (id to, const char* selector, A... args)
{
    return ((R (*) (id, SEL, A...)) objc_msgSend) (to, sel_registerName (selector), args...);
}
#endif

String executablePath()
{
   #if defined (_WIN32)
    HMODULE module = nullptr;
    GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                        (LPCWSTR) (void*) &executablePath, &module);
    wchar_t dest[MAX_PATH + 256] = {};
    GetModuleFileNameW (module, dest, (DWORD) (MAX_PATH + 256));
    return fromWide (dest);
   #else
    // As JUCE's: the file this code is in, by dladdr.
    Dl_info info {};
    if (dladdr ((void*) &executablePath, &info) == 0 || info.dli_fname == nullptr) return {};
    return File::getCurrentWorkingDirectory().getChildFile (String (info.dli_fname)).getFullPathName();
   #endif
}

#if defined (__linux__)
File resolveXdg (const char* type, const char* fallback)
{
    std::vector<String> lines;
    File ("~/.config/user-dirs.dirs").readLines (lines);
    for (const auto& l : lines)
    {
        const auto line = l.trimStart();
        if (line.startsWith (type))
        {
            const File f (line.replace ("$HOME", File ("~").getFullPathName()).fromFirstOccurrenceOf ("=", false, false).trim().unquoted());
            if (f.isDirectory()) return f;
        }
    }
    return File (fallback);
}
#endif

bool validUtf8 (const unsigned char* p, size_t n)   // CharPointer_UTF8::isValidString
{
    for (size_t i = 0; i < n; ++i)
    {
        const auto first = p[i];
        if (first == 0) return true;
        if (first < 0x80) continue;
        const int extra = first < 0xc0 ? 0 : first < 0xe0 ? 1 : first < 0xf0 ? 2 : first <= 0xf4 ? 3 : 0;
        if (extra == 0) return false;
        std::uint32_t bytes = first;
        for (int k = 0; k < extra; ++k)
        {
            if (++i >= n) return false;
            if ((p[i] & 0xc0) != 0x80) return false;
            bytes = (bytes << 8) | p[i];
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

// Text into bytes, as JUCE's OutputStream::writeText.
std::string bytesForText (const String& text, bool asUnicode, bool header, const char* lf)
{
    const bool toUnix = lf != nullptr && lf[0] == '\n' && lf[1] == 0;
    const bool toWindows = lf != nullptr && lf[0] == '\r' && lf[1] == '\n' && lf[2] == 0;
    std::string out;
    if (asUnicode)
    {
        if (header) out += "\xff\xfe";
        auto put = [&] (std::uint16_t u) { out += (char) (u & 0xff); out += (char) (u >> 8); };
        bool lastWasReturn = false;
        for (auto c : text.characters())
        {
            if (c == 0) break;
            if (toWindows)
            {
                if (c == U'\n' && ! lastWasReturn) put ((std::uint16_t) '\r');
                lastWasReturn = c == U'\r';
            }
            else if (toUnix && c == U'\r') continue;
            if (c >= 0x10000)
            {
                const auto v = c - 0x10000;
                put ((std::uint16_t) (0xd800 + (v >> 10)));
                put ((std::uint16_t) (0xdc00 + (v & 0x3ff)));
            }
            else put ((std::uint16_t) c);
        }
        return out;
    }
    // JUCE's String holds broken bytes as U+FFFD (made so as it's made); kf::String keeps
    // the bytes, so such text is written as JUCE's would be.
    std::string held;
    const auto& raw = text.toStdString();
    if (! validUtf8 ((const unsigned char*) raw.data(), raw.size()))
        for (auto c : text.characters()) { if (c == 0) break; text::append (held, c); }
    const char* src = held.empty() ? text.toRawUTF8() : held.c_str();
    if (toWindows)
    {
        for (auto t = src;;)
        {
            if (*t == '\n')
            {
                out.append (src, (size_t) (t - src));
                out += "\r\n";
                src = t + 1;
            }
            else if (*t == '\r')
            {
                if (t[1] == '\n') ++t;
            }
            else if (*t == 0)
            {
                out.append (src, (size_t) (t - src));
                break;
            }
            ++t;
        }
    }
    else if (toUnix)
    {
        for (; *src != 0; ++src)
            if (*src != '\r') out += *src;
    }
    else out = src;
    return out;
}

// Bytes into text, as JUCE's String::createStringFromData.
char32_t fromCp1252 (unsigned char c)
{
    if (c < 0x80 || c >= 0xa0) return c;
    static const std::uint16_t lookup[] = { 0x20AC, 0x0007, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                            0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x0007, 0x017D, 0x0007,
                                            0x0007, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                            0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x0007, 0x017E, 0x0178 };
    return lookup[c - 0x80];
}

String bytesAsText (const std::string& data)
{
    const auto* d = (const unsigned char*) data.data();
    size_t size = data.size();
    if (size == 0) return {};
    if (size == 1) return String::charToString (d[0]);
    const bool big = d[0] == 0xfe && d[1] == 0xff, little = d[0] == 0xff && d[1] == 0xfe;
    if (big || little)
    {
        const size_t units = size / 2 - 1;
        auto unit = [&] (size_t i) -> std::uint16_t
        {
            const auto* u = d + 2 + i * 2;
            return big ? (std::uint16_t) ((u[0] << 8) | u[1]) : (std::uint16_t) (u[0] | (u[1] << 8));
        };
        std::u32string chars;
        for (size_t i = 0; i < units;)
        {
            const auto a = unit (i), b = i + 1 < units ? unit (i + 1) : (std::uint16_t) 0;
            if (a >= 0xd800 && a <= 0xdfff && b >= 0xdc00)   // CharPointer_UTF16's rule (no top to the second)
            {
                chars += (char32_t) (0x10000 + (((a - 0xd800) << 10) | (b - 0xdc00)));
                i += 2;
            }
            else
            {
                if (a == 0) break;
                chars += (char32_t) a;
                ++i;
            }
        }
        return String::fromCharacters (chars);
    }
    if (size >= 3 && d[0] == 0xef && d[1] == 0xbb && d[2] == 0xbf) { d += 3; size -= 3; }
    if (validUtf8 (d, size))
    {
        const auto end = std::find (d, d + size, (unsigned char) 0);
        return String (std::string ((const char*) d, (size_t) (end - d)));
    }
    std::u32string chars;
    for (size_t i = 0; i < size && d[i] != 0; ++i) chars += fromCp1252 (d[i]);
    return String::fromCharacters (chars);
}

// One folder's names, with what JUCE's native listing tells of each.
struct Entry { String name; bool directory = false, hidden = false; std::int64_t size = 0, modified = 0; };

std::vector<Entry> listFolder (const String& folder, const String& nativeWildcard)
{
    std::vector<Entry> out;
   #if defined (_WIN32)
    if (folder.isEmpty()) return out;
    WIN32_FIND_DATAW fd {};
    HANDLE h = FindFirstFileW (wide (File::addTrailingSeparator (folder) + nativeWildcard).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do
        out.push_back ({ fromWide (fd.cFileName), (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
                         (fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) != 0,
                         (std::int64_t) fd.nFileSizeLow + ((std::int64_t) fd.nFileSizeHigh << 32), fileTimeToMs (fd.ftLastWriteTime) });
    while (FindNextFileW (h, &fd));
    FindClose (h);
   #else
    DIR* dir = opendir (folder.toRawUTF8());
    if (dir == nullptr) return out;
    const auto parent = File::addTrailingSeparator (folder);
    while (auto* de = readdir (dir))
    {
       #if defined (__APPLE__)
        const auto name = precomposed (de->d_name);
       #else
        const String name (de->d_name);
       #endif
        // The C library's own match, as JUCE's native listing: byte by byte ("?" is one
        // byte), ASCII letters' case ignored.
        if (fnmatch (nativeWildcard.toRawUTF8(), name.toRawUTF8(), FNM_CASEFOLD) != 0) continue;
        struct stat info {};
        const bool statOk = statOf (parent + name, info);
        // Size and date as JUCE's listing reads them: the date to the whole second.
        Entry e { name, statOk && (info.st_mode & S_IFDIR) != 0, false,
                  statOk ? (std::int64_t) info.st_size : 0, statOk ? (std::int64_t) info.st_mtime * 1000 : 0 };
       #if defined (__APPLE__)
        e.hidden = hiddenOnMac (parent + name);
       #else
        e.hidden = name.startsWithChar (U'.');
       #endif
        out.push_back (std::move (e));
    }
    closedir (dir);
   #endif
    return out;
}

void findIn (const File& folder, int what, bool recursive, const String& wildcard, const std::vector<String>& wildcards,
             std::vector<File>& results, std::vector<std::string>& above)
{
    // As JUCE's DirectoryIterator: one wildcard, not recursive, is the system's own match;
    // otherwise every name is listed and matched to the wildcards by JUCE's rule.
    const bool native = ! recursive && wildcards.size() <= 1;
    for (const auto& e : listFolder (folder.getFullPathName(), native ? wildcard : String ("*")))
    {
        if (e.name.containsOnly (".")) continue;
        const auto full = File::createFileWithoutCheckingPath (File::addTrailingSeparator (folder.getFullPathName()) + e.name);
        bool matches = (what & (e.directory ? File::findDirectories : File::findFiles)) != 0;
        if (matches && ! native)
        {
            matches = false;
            for (const auto& w : wildcards)
                matches = matches || wildcardMatches (e.name, w, caseSensitive ? Fold::none : Fold::full);
        }
        if (matches && (what & File::ignoreHiddenFiles) != 0) matches = ! e.hidden;
        if (matches) results.push_back (full);
        if (e.directory && recursive && ((what & File::ignoreHiddenFiles) == 0 || ! e.hidden))
        {
            // Into links too, as JUCE's; but never round a loop of them, into a folder it's
            // already inside (JUCE's would, until the path grew too long).
            std::error_code ec;
            const auto real8 = std::filesystem::weakly_canonical (full.toPath(), ec).u8string();
            const std::string real (real8.begin(), real8.end());
            if (ec || std::find (above.begin(), above.end(), real) == above.end())
            {
                above.push_back (real);
                findIn (full, what, recursive, wildcard, wildcards, results, above);
                above.pop_back();
            }
        }
    }
}
// As JUCE's DirectoryIterator, which RangedDirectoryIterator walks: a folder is told of
// before what's in it; a link to a folder is gone into by `follow`'s rule. Returns false
// once `each` has said stop.
bool walkIn (const File& folder, int what, bool recursive, const String& wildcard, const std::vector<String>& wildcards,
             File::FollowSymlinks follow, std::set<File>& known, std::vector<std::string>& above,
             const std::function<bool (const File::Found&)>& each)
{
    const bool native = ! recursive && wildcards.size() <= 1;
    for (const auto& e : listFolder (folder.getFullPathName(), native ? wildcard : String ("*")))
    {
        if (e.name.containsOnly (".")) continue;
        const auto full = File::createFileWithoutCheckingPath (File::addTrailingSeparator (folder.getFullPathName()) + e.name);
        bool into = false;
        if (e.directory && recursive && ((what & File::ignoreHiddenFiles) == 0 || ! e.hidden))
        {
            if (follow == File::FollowSymlinks::noCycles)
            {
                // JUCE's: a link only if what it points to hasn't been gone into; the folder,
                // by the path it's reached by, remembered as soon as it's to be gone into.
                into = ! full.isSymbolicLink() || known.count (full.getLinkedTarget()) == 0;
                if (into) known.insert (full);
            }
            else if (follow == File::FollowSymlinks::no)
            {
                into = ! full.isSymbolicLink();
            }
            else
            {
                std::error_code ec;
                const auto real8 = std::filesystem::weakly_canonical (full.toPath(), ec).u8string();
                const std::string real (real8.begin(), real8.end());
                into = ec || std::find (above.begin(), above.end(), real) == above.end();
                if (into) above.push_back (real);
            }
        }
        bool matches = (what & (e.directory ? File::findDirectories : File::findFiles)) != 0;
        if (matches && ! native)
        {
            matches = false;
            for (const auto& w : wildcards)
                matches = matches || wildcardMatches (e.name, w, caseSensitive ? Fold::none : Fold::full);
        }
        if (matches && (what & File::ignoreHiddenFiles) != 0) matches = ! e.hidden;
        if (matches && ! each ({ full, e.directory, e.hidden, e.size, e.modified })) return false;
        if (into)
        {
            const bool more = walkIn (full, what, recursive, wildcard, wildcards, follow, known, above, each);
            if (follow == File::FollowSymlinks::yes) above.pop_back();
            if (! more) return false;
        }
    }
    return true;
}
} // namespace

//==============================================================================
bool matchesWildcard (const String& text, const String& wildcard, bool ignoreCase)
{
    return wildcardMatches (text, wildcard, ignoreCase ? Fold::full : Fold::none);
}

//==============================================================================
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

String File::addTrailingSeparator (const String& path)
{
    return path.endsWithChar (separator) ? path : path + separator;
}

String File::parseAbsolutePath (const String& p)
{
    if (p.isEmpty()) return {};
   #if defined (_WIN32)
    auto path = normaliseSeparators (removeEllipsis (p.replaceCharacter (U'/', U'\\')));
    if (path.startsWithChar (separator))
    {
        if (path[1] != separator)
            path = getCurrentWorkingDirectory().getFullPathName().substring (0, 2) + path;
    }
    else if (! path.containsChar (U':'))
        return getCurrentWorkingDirectory().getChildFile (path).getFullPathName();
   #else
    auto path = normaliseSeparators (removeEllipsis (p));
    if (path.startsWithChar (U'~'))
    {
        if (path[1] == separator || path[1] == 0)
            path = getSpecialLocation (userHomeDirectory).getFullPathName() + path.substring (1);
        else
        {
            const auto user = path.substring (1).upToFirstOccurrenceOf ("/", false, false);
            if (auto* pw = getpwnam (user.toRawUTF8()))
                path = addTrailingSeparator (String (pw->pw_dir)) + path.fromFirstOccurrenceOf ("/", false, false);
        }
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
    auto rel = relative;
   #if defined (_WIN32)
    if (rel.containsChar (U'/')) return getChildFile (rel.replaceCharacter (U'/', U'\\'));
    // A path with one separator first names a place on this file's drive or share.
    if (rel[0] == separator && rel[1] != separator)
    {
        String root;
        if (fullPath[1] == U':') root = fullPath.substring (0, 2);
        else if (fullPath.startsWith ("\\\\"))
        {
            const auto serverEnd = fullPath.indexOfChar (2, separator);
            const auto shareEnd = serverEnd < 0 ? -1 : fullPath.indexOfChar (serverEnd + 1, separator);
            root = shareEnd < 0 ? fullPath : fullPath.substring (0, shareEnd);
        }
        if (root.isNotEmpty()) return File (root + rel);
    }
   #endif
    if (isAbsolutePath (rel)) return File (rel);

    auto path = fullPath;
    const auto r = rel.characters();
    size_t i = 0;
    auto at = [&] (size_t k) -> char32_t { return k < r.size() ? r[k] : 0; };
    while (at (i) == U'.')
    {
        const size_t last = i;
        const auto second = at (++i);
        if (second == U'.')
        {
            const auto third = at (++i);
            if (third == separator || third == 0)
            {
                const auto slash = path.lastIndexOfChar (separator);
                if (slash >= 0) path = path.substring (0, slash);
                while (at (i) == separator) ++i;
            }
            else { i = last; break; }
        }
        else if (second == separator || second == 0)
        {
            while (at (i) == separator) ++i;
        }
        else { i = last; break; }
    }
    path = addTrailingSeparator (path);
    std::u32string rest;
    for (; i < r.size() && r[i] != 0; ++i) rest += r[i];
    return File (path + fromChars (rest));
}

File File::getSiblingFile (const String& name) const { return getParentDirectory().getChildFile (name); }

String File::getPathUpToLastSlash() const
{
    const auto slash = fullPath.lastIndexOfChar (separator);
    if (slash > 0) return fullPath.substring (0, slash);
    if (slash == 0) return separatorText;
    return fullPath;
}

File File::getParentDirectory() const { return createFileWithoutCheckingPath (getPathUpToLastSlash()); }

String File::getFileName() const { return fullPath.substring (fullPath.lastIndexOfChar (separator) + 1); }

String File::getFileNameWithoutExtension() const
{
    const auto slash = fullPath.lastIndexOfChar (separator) + 1;
    const auto dot = fullPath.lastIndexOfChar (U'.');
    return dot > slash ? fullPath.substring (slash, dot) : fullPath.substring (slash);
}

String File::getFileExtension() const
{
    const auto dot = fullPath.lastIndexOfChar (U'.');
    return dot > fullPath.lastIndexOfChar (separator) ? fullPath.substring (dot) : String();
}

bool File::hasFileExtension (const String& possible) const
{
    if (possible.isEmpty()) return fullPath.lastIndexOfChar (U'.') <= fullPath.lastIndexOfChar (separator);
    const auto semicolon = possible.indexOfChar (U';');
    if (semicolon >= 0)
        return hasFileExtension (possible.substring (0, semicolon).trimEnd())
            || hasFileExtension (possible.substring (semicolon + 1).trimStart());
    if (fullPath.endsWithIgnoreCase (possible))
    {
        if (possible[0] == U'.') return true;
        const auto dotPos = fullPath.length() - possible.length() - 1;
        if (dotPos >= 0) return fullPath[dotPos] == U'.';
    }
    return false;
}

File File::withFileExtension (const String& extension) const
{
    if (fullPath.isEmpty()) return {};
    auto part = getFileName();
    const auto dot = part.lastIndexOfChar (U'.');
    if (dot >= 0) part = part.substring (0, dot);
    if (extension.isNotEmpty() && extension[0] != U'.') part += ".";
    return getSiblingFile (part + extension);
}

bool File::isAChildOf (const File& parent) const
{
    if (parent.fullPath.isEmpty()) return false;
    const auto ours = getPathUpToLastSlash();
    if (compareFilenames (parent.fullPath, ours) == 0) return true;
    if (parent.fullPath.length() >= ours.length()) return false;
    return getParentDirectory().isAChildOf (parent);
}

bool File::isRoot() const { return fullPath.isNotEmpty() && *this == getParentDirectory(); }

bool File::operator== (const File& o) const { return compareFilenames (fullPath, o.fullPath) == 0; }
bool File::operator< (const File& o) const { return compareFilenames (fullPath, o.fullPath) < 0; }

String File::getRelativePathFrom (const File& dir) const
{
    if (dir == *this) return ".";
    auto thisPath = fullPath;
    while (thisPath.endsWithChar (separator)) thisPath = thisPath.dropLastCharacters (1);
    const auto dirPath = addTrailingSeparator (dir.existsAsFile() ? dir.getParentDirectory().getFullPathName() : dir.fullPath);
    const auto a = thisPath.characters(), b = dirPath.characters();
    size_t common = 0, afterA = 0, afterB = 0;
    for (size_t i = 0;; )
    {
        const char32_t c1 = i < a.size() ? a[i] : 0, c2 = i < b.size() ? b[i] : 0;
        const bool same = caseSensitive ? c1 == c2 : (c1 == c2 || text::toLower (c1) == text::toLower (c2));
        if (! same || c1 == 0) break;
        ++i;
        if (c1 == separator) { afterA = i; afterB = i; common = i; }
    }
    if (common == 0 || (common == 1 && thisPath[1] == separator)) return fullPath;
    int ups = 0;
    for (size_t i = afterB; i < b.size() && b[i] != 0; ++i) if (b[i] == separator) ++ups;
    const auto tail = fromChars (a.substr (std::min (afterA, a.size())));
    if (ups == 0) return tail;
   #if defined (_WIN32)
    return String::repeatedString ("..\\", ups) + tail;
   #else
    return String::repeatedString ("../", ups) + tail;
   #endif
}

std::filesystem::path File::toPath() const
{
    const auto& u = fullPath.toStdString();
    return std::filesystem::path (std::u8string (u.begin(), u.end()));
}

String File::createLegalFileName (const String& original)
{
    auto s = original.removeCharacters ("\"#@,;:<>*^|?\\/");
    const int most = 128;
    const auto len = s.length();
    if (len > most)
    {
        const auto dot = s.lastIndexOfChar (U'.');
        if (dot > std::max (0, len - 12)) s = s.substring (0, most - (len - dot)) + s.substring (dot);
        else s = s.substring (0, most);
    }
    return s;
}

//==============================================================================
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
    if (GetFileAttributesExW (wide (fullPath).c_str(), GetFileExInfoStandard, &a))
        return (((std::int64_t) a.nFileSizeHigh) << 32) | a.nFileSizeLow;
    return 0;
   #else
    struct stat info {};
    return statOf (fullPath, info) ? (std::int64_t) info.st_size : 0;
   #endif
}

std::int64_t File::getLastModificationTime() const
{
   #if defined (_WIN32)
    WIN32_FILE_ATTRIBUTE_DATA a {};
    return GetFileAttributesExW (wide (fullPath).c_str(), GetFileExInfoStandard, &a) ? fileTimeToMs (a.ftLastWriteTime) : 0;
   #else
    struct stat info {};
    if (! statOf (fullPath, info)) return 0;
   #if defined (__APPLE__)
    return (std::int64_t) info.st_mtimespec.tv_sec * 1000 + info.st_mtimespec.tv_nsec / 1000000;
   #else
    return (std::int64_t) info.st_mtime * 1000;
   #endif
   #endif
}

bool File::setLastModificationTime (std::int64_t ms) const
{
   #if defined (_WIN32)
    HANDLE h = CreateFileW (wide (fullPath).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    FILETIME m {};
    const auto t = (std::uint64_t) (ms * 10000 + 116444736000000000LL);
    m.dwLowDateTime = (DWORD) t;
    m.dwHighDateTime = (DWORD) (t >> 32);
    const bool ok = SetFileTime (h, nullptr, nullptr, ms != 0 ? &m : nullptr) != 0;
    CloseHandle (h);
    return ok;
   #else
    struct stat info {};
    if (ms == 0 || ! statOf (fullPath, info)) return false;
   #if defined (__APPLE__)
    struct timeval times[2];
    times[0].tv_sec = info.st_atimespec.tv_sec;
    times[0].tv_usec = (suseconds_t) (info.st_atimespec.tv_nsec / 1000);
    times[1].tv_sec = (time_t) (ms / 1000);
    times[1].tv_usec = (suseconds_t) ((ms % 1000) * 1000);
    return utimes (fullPath.toRawUTF8(), times) == 0;
   #else
    struct utimbuf times;
    times.actime = info.st_atime;
    times.modtime = (time_t) (ms / 1000);
    return utime (fullPath.toRawUTF8(), &times) == 0;
   #endif
   #endif
}

bool File::hasWriteAccess() const
{
   #if defined (_WIN32)
    if (exists())
    {
        const auto a = attributesOf (fullPath);
        return a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_DIRECTORY) != 0 || (a & FILE_ATTRIBUTE_READONLY) == 0;
    }
   #else
    if (exists())
       #if defined (__linux__)
        return geteuid() == 0 || access (fullPath.toRawUTF8(), W_OK) == 0;
       #else
        return access (fullPath.toRawUTF8(), W_OK) == 0;
       #endif
   #endif
    if (! isDirectory() && fullPath.containsChar (separator)) return getParentDirectory().hasWriteAccess();
    return false;
}

bool File::isNonEmptyDirectory() const
{
    if (! isDirectory()) return false;
    for (const auto& e : listFolder (fullPath, "*"))
        if (! e.name.containsOnly (".")) return true;
    return false;
}

//==============================================================================
Result File::create() const
{
    if (exists()) return Result::ok();
    const auto parent = getParentDirectory();
    if (parent == *this) return Result::fail ("Cannot create parent directory");
    auto r = parent.createDirectory();
    if (r.failed()) return r;
   #if defined (_WIN32)
    HANDLE h = CreateFileW (wide (fullPath).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return lastError();
    CloseHandle (h);
   #else
    int fd = open (fullPath.toRawUTF8(), O_RDWR);
    if (fd < 0) fd = open (fullPath.toRawUTF8(), O_RDWR | O_CREAT, 0644);
    if (fd < 0) return lastError();
    close (fd);
   #endif
    return Result::ok();
}

Result File::createDirectory() const
{
    if (isDirectory()) return Result::ok();
    const auto parent = getParentDirectory();
    if (parent == *this) return Result::fail ("Cannot create parent directory");
    auto r = parent.createDirectory();
    if (r.failed()) return r;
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
    return isDirectory() ? RemoveDirectoryW (wide (fullPath).c_str()) != 0 : DeleteFileW (wide (fullPath).c_str()) != 0;
   #else
    if (! isSymbolicLink())
    {
        if (! exists()) return true;
        if (isDirectory()) return rmdir (fullPath.toRawUTF8()) == 0;
    }
    return remove (fullPath.toRawUTF8()) == 0;
   #endif
}

bool File::deleteRecursively (bool followSymlinks) const
{
    bool worked = true;
    if (isDirectory() && (followSymlinks || ! isSymbolicLink()))
        for (const auto& f : findChildFiles (findFilesAndDirectories, false))
            worked = f.deleteRecursively (followSymlinks) && worked;
    return deleteFile() && worked;
}

bool File::copyInternal (const File& dest) const
{
   #if defined (_WIN32)
    return CopyFileW (wide (fullPath).c_str(), wide (dest.fullPath).c_str(), false) != 0;
   #elif defined (__APPLE__)
    // As NSFileManager's copyItemAtPath, which JUCE's used: the whole of it, folders too,
    // and never onto something already there (copyfile would copy into a folder).
    if (! exists() || dest.exists() || dest.isSymbolicLink()) return false;
    return copyfile (fullPath.toRawUTF8(), dest.fullPath.toRawUTF8(), nullptr,
                     COPYFILE_ALL | (isDirectory() ? COPYFILE_RECURSIVE : 0)) == 0;
   #else
    const int in = open (fullPath.toRawUTF8(), O_RDONLY);
    if (in < 0) return false;
    bool ok = false;
    if (dest.deleteFile())
    {
        int out = open (dest.fullPath.toRawUTF8(), O_RDWR | O_CREAT, 0644);
        if (out >= 0)
        {
            std::int64_t written = 0;
            char buffer[65536];
            ok = true;
            for (;;)
            {
                const auto n = read (in, buffer, sizeof (buffer));
                if (n < 0) { ok = false; break; }
                if (n == 0) break;
                if (write (out, buffer, (size_t) n) != n) { ok = false; break; }
                written += n;
            }
            close (out);
            ok = ok && written == getSize();
            if (! ok) dest.deleteFile();
        }
    }
    close (in);
    return ok;
   #endif
}

bool File::moveInternal (const File& dest) const
{
   #if defined (_WIN32)
    return MoveFileW (wide (fullPath).c_str(), wide (dest.fullPath).c_str()) != 0;
   #else
    if (rename (fullPath.toRawUTF8(), dest.fullPath.toRawUTF8()) == 0) return true;
    if (isNonEmptyDirectory()) return false;
    if (hasWriteAccess() && copyInternal (dest))
    {
        if (deleteFile()) return true;
        dest.deleteFile();
    }
    return false;
   #endif
}

bool File::replaceInternal (const File& dest) const
{
   #if defined (_WIN32)
    return ReplaceFileW (wide (dest.fullPath).c_str(), wide (fullPath).c_str(), nullptr,
                         REPLACEFILE_IGNORE_MERGE_ERRORS | 4 /* REPLACEFILE_IGNORE_ACL_ERRORS */, nullptr, nullptr) != 0;
   #else
    return moveInternal (dest);
   #endif
}

bool File::replaceFileIn (const File& dest) const
{
    if (dest.fullPath == fullPath) return true;
    if (! dest.exists()) return moveFileTo (dest);
    if (! replaceInternal (dest)) return false;
    deleteFile();
    return true;
}

bool File::moveFileTo (const File& dest) const
{
    if (dest.fullPath == fullPath) return true;
    if (! exists()) return false;
    if (caseSensitive || *this != dest)   // only a change of case keeps what's there
        if (! dest.deleteFile()) return false;
    return moveInternal (dest);
}

bool File::copyFileTo (const File& dest) const
{
    return *this == dest || (exists() && dest.deleteFile() && copyInternal (dest));
}

bool File::moveToTrash() const
{
    if (! exists()) return true;
   #if defined (_WIN32)
    auto path = wide (fullPath);
    path.push_back (L'\0');   // ended twice
    SHFILEOPSTRUCTW op {};
    op.wFunc = FO_DELETE;
    op.pFrom = path.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOERRORUI | FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOCONFIRMMKDIR | FOF_RENAMEONCOLLISION;
    return SHFileOperationW (&op) == 0;
   #elif defined (__APPLE__)
    CFURLRef url = urlFor (fullPath, isDirectory());
    if (url == nullptr) return false;
    id fm = send<id> (objcClass ("NSFileManager"), "defaultManager");
    id error = nullptr;
    const bool ok = send<BOOL> (fm, "trashItemAtURL:resultingItemURL:error:", (id) url, (id*) nullptr, &error);
    CFRelease (url);
    return ok;
   #else
    // GIO's trash, as JUCE's: the desktop's own, with what it needs to put it back.
    static void* gio = []
    {
        void* lib = dlopen ("libgio-2.0.so.0", RTLD_NOW);
        return lib != nullptr ? lib : dlopen ("libgio-2.0.so", RTLD_NOW);
    }();
    if (gio == nullptr) return false;
    using NewForPath = void* (*) (const char*);
    using Unref = void (*) (void*);
    using Trash = int (*) (void*, void*, void*);
    static const auto newForPath = (NewForPath) dlsym (gio, "g_file_new_for_path");
    static const auto unref = (Unref) dlsym (gio, "g_object_unref");
    static const auto trash = (Trash) dlsym (gio, "g_file_trash");
    if (newForPath == nullptr || unref == nullptr || trash == nullptr) return false;
    void* file = newForPath (fullPath.toRawUTF8());
    const bool ok = trash (file, nullptr, nullptr) != 0;
    unref (file);
    return ok;
   #endif
}

void File::revealToUser() const
{
   #if defined (_WIN32)
    if (auto* list = ILCreateFromPathW (wide (fullPath).c_str()))
    {
        SHOpenFolderAndSelectItems (list, 0, nullptr, 0);
        ILFree (list);
    }
   #elif defined (__APPLE__)
    if (exists())
    {
        CFStringRef path = CFStringCreateWithCString (nullptr, fullPath.toRawUTF8(), kCFStringEncodingUTF8);
        CFStringRef none = CFSTR ("");
        id ws = send<id> (objcClass ("NSWorkspace"), "sharedWorkspace");
        if (ws != nullptr && path != nullptr) send<BOOL> (ws, "selectFile:inFileViewerRootedAtPath:", (id) path, (id) none);
        if (path != nullptr) CFRelease (path);
    }
    else if (getParentDirectory().exists())
        getParentDirectory().revealToUser();
   #else
    // As JUCE's: the folder opened in the file manager (xdg-open), the file's own folder
    // for a file.
    const auto folder = isDirectory() ? *this : getParentDirectory();
    if (! folder.isDirectory()) return;
    const auto quoted = folder.fullPath.trim().quoted();
    String command;
    for (auto* opener : { "xdg-open", "/etc/alternatives/x-www-browser", "firefox", "mozilla",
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
    do
    {
        auto name = prefix;
        if (brackets) name += "(" + String (++number) + ")";
        else
        {
            const auto last = prefix.getLastCharacter();
            if (last >= U'0' && last <= U'9') name += "_";   // JUCE's isDigit
            name += String (++number);
        }
        f = getChildFile (name + suffix);
    } while (f.exists());
    return f;
}

File File::getNonexistentSibling (bool brackets) const
{
    if (! exists()) return *this;
    return getParentDirectory().getNonexistentChildFile (getFileNameWithoutExtension(), getFileExtension(), brackets);
}

//==============================================================================
bool File::loadFileAsData (std::string& bytes) const
{
    if (! existsAsFile()) return false;
    std::FILE* in = nullptr;
   #if defined (_WIN32)
    in = _wfopen (wide (fullPath).c_str(), L"rb");
   #else
    in = std::fopen (fullPath.toRawUTF8(), "rb");
   #endif
    if (in == nullptr) return false;
    std::int64_t read = 0;
    char buffer[65536];
    for (;;)
    {
        const auto n = std::fread (buffer, 1, sizeof (buffer), in);
        if (n == 0) break;
        bytes.append (buffer, n);
        read += (std::int64_t) n;
    }
    std::fclose (in);
    return read == getSize();
}

String File::loadFileAsString() const
{
    std::string bytes;
    if (! existsAsFile()) return {};
    loadFileAsData (bytes);
    return bytesAsText (bytes);
}

void File::readLines (std::vector<String>& lines) const
{
    // StringArray::addLines: a line at each "\n", "\r\n" or "\r", and the rest after the last.
    const auto t = loadFileAsString().characters();
    if (t.empty() || t[0] == 0) return;
    size_t start = 0, i = 0;
    for (;;)
    {
        const char32_t c = i < t.size() ? t[i] : 0;
        const size_t end = i;
        ++i;
        if (c == 0 || c == U'\n' || c == U'\r')
        {
            if (c == U'\r' && i < t.size() && t[i] == U'\n') ++i;
            lines.push_back (fromChars (t.substr (start, end - start)));
            if (c == 0) break;
            start = i;
        }
    }
}

bool File::appendData (const void* data, std::size_t bytes) const
{
    if (bytes == 0) return true;
   #if defined (_WIN32)
    HANDLE h = CreateFileW (wide (fullPath).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    SetFilePointer (h, 0, nullptr, FILE_END);
    DWORD written = 0;
    const bool ok = WriteFile (h, data, (DWORD) bytes, &written, nullptr) && written == bytes;
    CloseHandle (h);
    return ok;
   #else
    int fd = open (fullPath.toRawUTF8(), O_RDWR);
    if (fd < 0) fd = open (fullPath.toRawUTF8(), O_RDWR | O_CREAT, 0644);
    if (fd < 0) return false;
    lseek (fd, 0, SEEK_END);
    const auto* p = static_cast<const char*> (data);
    size_t left = bytes;
    while (left > 0)
    {
        const auto n = write (fd, p, left);
        if (n <= 0) { close (fd); return false; }
        p += n;
        left -= (size_t) n;
    }
    return close (fd) == 0;
   #endif
}

bool File::writeText (const String& text, bool asUnicode, bool header, const char* lf) const
{
    const auto bytes = bytesForText (text, asUnicode, header, lf);
    if (bytes.empty())
    {
        // JUCE's opens the file all the same: made if it wasn't there (but not its folder);
        // a folder can't be opened.
        if (isDirectory()) return false;
        if (exists()) return true;
       #if defined (_WIN32)
        HANDLE h = CreateFileW (wide (fullPath).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        CloseHandle (h);
        return true;
       #else
        const int fd = open (fullPath.toRawUTF8(), O_RDWR | O_CREAT, 0644);
        return fd >= 0 && close (fd) == 0;
       #endif
    }
    return appendData (bytes.data(), bytes.size());
}

bool File::appendText (const String& text, bool asUnicode, bool header, const char* lf) const
{
    return writeText (text, asUnicode, header, lf);
}

namespace
{
// JUCE's TemporaryFile, useHiddenFile: beside the target, its name hidden.
File temporaryBeside (const File& target)
{
    static std::atomic<unsigned> counter { (unsigned) std::random_device{}() };
    const auto n = counter.fetch_add (0x9e3779b9u) ^ (unsigned) std::chrono::steady_clock::now().time_since_epoch().count();
    return target.getParentDirectory().getNonexistentChildFile ("." + target.getFileNameWithoutExtension() + "_temp" + String::toHexString ((long long) n),
                                                                target.getFileExtension(), false);
}

// As TemporaryFile::overwriteTargetFileWithTemporary: tried five times, a tenth of a
// second apart (another program may have the target open for a moment, on Windows);
// the temporary one gone after, whatever happened.
bool overwrite (const File& temp, const File& target)
{
    bool done = false;
    if (temp.exists())
        for (int i = 5; --i >= 0;)
        {
            if (temp.replaceFileIn (target)) { done = true; break; }
            std::this_thread::sleep_for (std::chrono::milliseconds (100));
        }
    if (! done) temp.deleteFile();
    return done;
}
} // namespace

bool File::replaceWithText (const String& text, bool asUnicode, bool header, const char* lf) const
{
    const auto temp = temporaryBeside (*this);
    // Written whole first; a write that fails leaves the old file as it was (JUCE's
    // swapped in whatever had been written).
    if (! temp.writeText (text, asUnicode, header, lf)) { temp.deleteFile(); return false; }
    return overwrite (temp, *this);
}

bool File::replaceWithData (const void* data, std::size_t bytes) const
{
    if (bytes == 0) return deleteFile();
    const auto temp = temporaryBeside (*this);
    if (! temp.appendData (data, bytes)) { temp.deleteFile(); return false; }
    return overwrite (temp, *this);
}

//==============================================================================
std::vector<File> File::findChildFiles (int what, bool recursive, const String& wildcard) const
{
    std::vector<File> results;
    // DirectoryIterator::parseWildcards: split at ";" and ",", quotes kept together, trimmed.
    std::vector<String> wildcards;
    for (auto& w : tokens (wildcard, ";,", "\"'"))
        if (auto t = w.trim(); t.isNotEmpty()) wildcards.push_back (t);
    std::vector<std::string> above;
    if (recursive)
    {
        std::error_code ec;
        const auto real = std::filesystem::weakly_canonical (toPath(), ec).u8string();
        if (! ec) above.push_back (std::string (real.begin(), real.end()));
    }
    findIn (*this, what, recursive, wildcard, wildcards, results, above);
    return results;
}

int File::getNumberOfChildFiles (int what, const String& wildcard) const
{
    return (int) findChildFiles (what, false, wildcard).size();
}

void File::findChildFiles (int what, bool recursive, const String& wildcard, FollowSymlinks follow,
                           const std::function<bool (const Found&)>& each) const
{
    std::vector<String> wildcards;
    for (auto& w : tokens (wildcard, ";,", "\"'"))
        if (auto t = w.trim(); t.isNotEmpty()) wildcards.push_back (t);
    std::set<File> known;
    if (follow == FollowSymlinks::noCycles) known.insert (*this);
    std::vector<std::string> above;
    if (follow == FollowSymlinks::yes && recursive)
    {
        std::error_code ec;
        const auto real = std::filesystem::weakly_canonical (toPath(), ec).u8string();
        if (! ec) above.push_back (std::string (real.begin(), real.end()));
    }
    walkIn (*this, what, recursive, wildcard, wildcards, follow, known, above, each);
}

File File::getLinkedTarget() const
{
   #if defined (_WIN32)
    // JUCE's: the system's final path to it, its "\\?\" taken off; a whole path, or itself.
    String path;
    HANDLE h = CreateFileW (wide ("\\\\?\\" + fullPath).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h != INVALID_HANDLE_VALUE)
    {
        if (const auto need = GetFinalPathNameByHandleW (h, nullptr, 0, 0); need != 0)
        {
            std::vector<wchar_t> buffer (need + 2, 0);
            if (GetFinalPathNameByHandleW (h, buffer.data(), need, 0) > 0) path = fromWide (buffer.data());
        }
        CloseHandle (h);
    }
    if (path.startsWith ("\\\\?\\")) path = path.substring (4);
    if (path.isNotEmpty() && isAbsolutePath (path)) return File (path);
    return *this;
   #else
    if (! isSymbolicLink()) return *this;
    // JUCE's: the link's own text (readlink), taken from the link's folder.
    std::vector<char> buffer (8194);
    const auto n = readlink (fullPath.toRawUTF8(), buffer.data(), buffer.size() - 2);
    return getSiblingFile (String (std::string (buffer.data(), (size_t) std::max<ssize_t> (0, n))));
   #endif
}

//==============================================================================
std::vector<File> File::findFileSystemRoots()
{
   #if defined (_WIN32)
    // JUCE's: each drive Windows lists ("C:\\"), sorted with case ignored.
    wchar_t buffer[2048] = {};
    GetLogicalDriveStringsW (2048, buffer);
    std::vector<String> roots;
    for (const wchar_t* n = buffer; *n != 0; n += wcslen (n) + 1)
        roots.push_back (fromWide (n));
    sort (roots, true);
    std::vector<File> out;
    for (auto& r : roots) out.push_back (File (r));
    return out;
   #else
    return { File ("/") };
   #endif
}

//==============================================================================
File File::getCurrentWorkingDirectory()
{
   #if defined (_WIN32)
    wchar_t dest[MAX_PATH + 256] = {};
    GetCurrentDirectoryW ((DWORD) (MAX_PATH + 256), dest);
    return File (fromWide (dest));
   #else
    std::vector<char> buffer (1024);
    while (getcwd (buffer.data(), buffer.size() - 1) == nullptr)
    {
        if (errno != ERANGE) return {};
        buffer.resize (buffer.size() * 2);
    }
    return File (String (buffer.data()));
   #endif
}

File File::getSpecialLocation (SpecialLocationType type)
{
   #if defined (_WIN32)
    int csidl = 0;
    switch (type)
    {
        case userHomeDirectory:              csidl = CSIDL_PROFILE; break;
        case userDocumentsDirectory:         csidl = CSIDL_PERSONAL; break;
        case userDesktopDirectory:           csidl = CSIDL_DESKTOP; break;
        case userApplicationDataDirectory:   csidl = CSIDL_APPDATA; break;
        case commonApplicationDataDirectory: csidl = CSIDL_COMMON_APPDATA; break;
        case commonDocumentsDirectory:       csidl = CSIDL_COMMON_DOCUMENTS; break;
        case globalApplicationsDirectory:    csidl = CSIDL_PROGRAM_FILES; break;
        case windowsLocalAppData:            csidl = CSIDL_LOCAL_APPDATA; break;
        case windowsProgramFilesCommon:      csidl = CSIDL_PROGRAM_FILES_COMMON; break;
        case userMusicDirectory:             csidl = 0x0d; break;
        case userMoviesDirectory:            csidl = 0x0e; break;
        case userPicturesDirectory:          csidl = 0x27; break;
        case tempDirectory:
        {
            wchar_t dest[2048] = {};
            GetTempPathW (2048, dest);
            return File (fromWide (dest));
        }
        case currentExecutableFile:
        case currentApplicationFile:         return File (executablePath());
    }
    wchar_t path[MAX_PATH + 256] = {};
    return SHGetSpecialFolderPathW (nullptr, path, csidl, FALSE) ? File (fromWide (path)) : File();
   #elif defined (__APPLE__)
    switch (type)
    {
        case userHomeDirectory:
        {
            // NSHomeDirectory, as JUCE's: the account's own home, not $HOME.
            return File (fromCF ((CFStringRef) NSHomeDirectory()));
        }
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
            const char* tmp = std::getenv ("TMPDIR");
            const auto outer = File (String (tmp != nullptr ? tmp : "~/Library/Caches"));
            const auto inner = outer.getChildFile (File (executablePath()).getFileNameWithoutExtension());
            inner.createDirectory();
            return File (inner.getFullPathName());
        }
        case currentExecutableFile:          return File (executablePath());
        case currentApplicationFile:
        {
            const File exe (executablePath());
            const auto parent = exe.getParentDirectory();
            return parent.getFullPathName().endsWithIgnoreCase ("Contents/MacOS") ? parent.getParentDirectory().getParentDirectory() : exe;
        }
    }
    return {};
   #else
    switch (type)
    {
        case userHomeDirectory:
        {
            if (const char* home = std::getenv ("HOME")) return File (String (home));
            if (auto* pw = getpwuid (getuid())) return File (String (pw->pw_dir));
            return {};
        }
        case userDocumentsDirectory:         return resolveXdg ("XDG_DOCUMENTS_DIR", "~/Documents");
        case userMusicDirectory:             return resolveXdg ("XDG_MUSIC_DIR", "~/Music");
        case userMoviesDirectory:            return resolveXdg ("XDG_VIDEOS_DIR", "~/Videos");
        case userPicturesDirectory:          return resolveXdg ("XDG_PICTURES_DIR", "~/Pictures");
        case userDesktopDirectory:           return resolveXdg ("XDG_DESKTOP_DIR", "~/Desktop");
        case userApplicationDataDirectory:   return resolveXdg ("XDG_CONFIG_HOME", "~/.config");
        case commonDocumentsDirectory:
        case commonApplicationDataDirectory: return File ("/opt");
        case globalApplicationsDirectory:    return File ("/usr");
        case windowsLocalAppData:
        case windowsProgramFilesCommon:      return {};
        case tempDirectory:
        {
            if (const char* tmp = std::getenv ("TMPDIR")) return File (String (tmp));
            return File ("/tmp");
        }
        case currentExecutableFile:
        case currentApplicationFile:
        {
            const File f (executablePath());
            if (! f.isSymbolicLink()) return f;
            std::error_code ec;
            const auto target = std::filesystem::read_symlink (f.toPath(), ec).u8string();
            return ec ? f : f.getSiblingFile (String (std::string (target.begin(), target.end())));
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

// JUCE's way of reading a file's text, for bytes from anywhere (Streams.h).
String textFromBytes (const std::string& bytes) { return bytesAsText (bytes); }

String File::descriptionOfSizeInBytes (std::int64_t bytes)
{
    const char* suffix;
    double divisor = 0;
    if (bytes == 1)                                  suffix = " byte";
    else if (bytes < 1024)                           suffix = " bytes";
    else if (bytes < 1024 * 1024)                    { suffix = " KB"; divisor = 1024.0; }
    else if (bytes < (std::int64_t) 1024 * 1024 * 1024) { suffix = " MB"; divisor = 1024.0 * 1024.0; }
    else                                             { suffix = " GB"; divisor = 1024.0 * 1024.0 * 1024.0; }
    return (divisor > 0 ? String ((double) bytes / divisor, 1) : String (std::to_string (bytes))) + suffix;
}

} // namespace kf
