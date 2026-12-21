// kf::String: Kalibre's own text (decision 0194, layer 2 of stage 3). See Text.h and docs/framework/text.md.
#include <cstdint>
#include "Text.h"

#include <cmath>

#include <algorithm>
#include <clocale>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <limits>
#include <locale.h>
#if defined(__APPLE__)
#include <xlocale.h>
#endif

namespace kf
{

namespace text
{
bool isWhitespace (char32_t c) { return std::iswspace ((wint_t) c) != 0; }
bool isDigit (char32_t c) { return std::iswdigit ((wint_t) c) != 0; }
bool isLetterOrDigit (char32_t c) { return std::iswalnum ((wint_t) c) != 0; }
char32_t toUpper (char32_t c) { return (char32_t) std::towupper ((wint_t) c); }
char32_t toLower (char32_t c) { return (char32_t) std::towlower ((wint_t) c); }

char32_t next (const char*& p, const char* end)
{
    const auto byte = (unsigned char) *p;
    if (byte < 0x80) { ++p; return byte; }
    std::uint32_t n = byte, bit = 0x40, extra = 0;
    while ((n & bit) != 0 && bit > 0x8) { ++extra; bit >>= 1; }
    constexpr char32_t replacement = 0xfffd;
    if (extra == 0) { ++p; return replacement; }
    n &= 0x7fu >> extra;
    for (std::uint32_t i = 1; i <= extra; ++i)
    {
        const auto b = p + i < end ? (std::uint32_t) (unsigned char) p[i] : 0u;
        if ((b & 0xc0) != 0x80) { p += i; return replacement; }
        n = (n << 6) | (b & 0x3f);
    }
    constexpr std::uint32_t limits[] { 0x80, 0x800, 0x10000, 0x110000 };
    p += 1 + extra;
    return limits[extra - 1] <= n && n < limits[extra] ? (char32_t) n : replacement;
}

void append (std::string& out, char32_t c)
{
    if (c < 0x80) out += (char) c;
    else if (c < 0x800) { out += (char) (0xc0 | (c >> 6)); out += (char) (0x80 | (c & 0x3f)); }
    else if (c < 0x10000) { out += (char) (0xe0 | (c >> 12)); out += (char) (0x80 | ((c >> 6) & 0x3f)); out += (char) (0x80 | (c & 0x3f)); }
    else { out += (char) (0xf0 | (c >> 18)); out += (char) (0x80 | ((c >> 12) & 0x3f)); out += (char) (0x80 | ((c >> 6) & 0x3f)); out += (char) (0x80 | (c & 0x3f)); }
}
} // namespace text

namespace
{
using U = std::u32string;

// The text up to a 0 byte: a String ends there.
std::string_view bytesOf (const std::string& s)
{
    const auto z = s.find ('\0');
    return z == std::string::npos ? std::string_view (s) : std::string_view (s.data(), z);
}

bool asciiOnly (std::string_view v)
{
    for (auto c : v) if ((unsigned char) c >= 0x80) return false;
    return true;
}

char32_t up (char32_t c) { return text::toUpper (c); }

// The needle found at `at` in the haystack, character for character (or case ignored).
bool matchesAt (const U& hay, std::size_t at, const U& needle, bool ignoreCase)
{
    if (at + needle.size() > hay.size()) return false;
    for (std::size_t i = 0; i < needle.size(); ++i)
    {
        const auto a = hay[at + i], b = needle[i];
        if (a != b && (! ignoreCase || up (a) != up (b))) return false;
    }
    return true;
}

int find (const U& hay, const U& needle, std::size_t from, bool ignoreCase)
{
    if (needle.empty()) return (int) from;
    for (std::size_t i = from; i + needle.size() <= hay.size(); ++i)
        if (matchesAt (hay, i, needle, ignoreCase)) return (int) i;
    return -1;
}

int findLast (const U& hay, const U& needle, bool ignoreCase)
{
    if (needle.empty() || needle.size() > hay.size()) return -1;
    for (auto i = (int) (hay.size() - needle.size()); i >= 0; --i)
        if (matchesAt (hay, (std::size_t) i, needle, ignoreCase)) return i;
    return -1;
}

bool hasChar (const U& chars, char32_t c, bool ignoreCase = false)
{
    if (! ignoreCase) return chars.find (c) != U::npos;
    const auto lc = text::toLower (c);
    for (auto x : chars) if (text::toLower (x) == lc) return true;
    return false;
}

String make (const U& chars, std::size_t from = 0, std::size_t to = U::npos)
{
    std::string out;
    to = std::min (to, chars.size());
    out.reserve (to > from ? to - from : 0);
    for (auto i = from; i < to; ++i) text::append (out, chars[i]);
    return String (std::move (out));
}

int compareChars (const U& a, const U& b, bool ignoreCase)
{
    for (std::size_t i = 0;; ++i)
    {
        const char32_t c1 = i < a.size() ? a[i] : 0, c2 = i < b.size() ? b[i] : 0;
        if (c1 != c2)
        {
            const auto x = ignoreCase ? up (c1) : c1, y = ignoreCase ? up (c2) : c2;
            if (x != y) return x < y ? -1 : 1;   // only the difference's sign
        }
        if (c1 == 0) return 0;
    }
}

// A number read from text as Kalibre has always read it: spaces skipped, a sign, "nan" or
// "inf" (any case), then digits with one point and an exponent. At most 18 significant
// digits are kept (more before the point raise the exponent, more after it are dropped),
// and the C library reads what's kept, in the C locale, so a comma never counts as the
// point. Zeros before the first significant digit are skipped before the point only:
// after it they're kept, and counted.
double readDouble (const U& t)
{
    const auto at = [&t] (std::size_t k) -> char32_t { return k < t.size() ? t[k] : 0; };
    const auto digitAt = [&] (std::size_t k) { return at (k) >= '0' && at (k) <= '9'; };
    const auto lowerAt = [&] (std::size_t k) { const auto c = at (k); return c >= 'A' && c <= 'Z' ? c + 32 : c; };
    constexpr auto inf = std::numeric_limits<double>::infinity();

    std::size_t i = 0;
    while (i < t.size() && text::isWhitespace (t[i])) ++i;
    const bool negative = at (i) == '-';
    if (negative || at (i) == '+') ++i;
    if (lowerAt (i) == 'n') return lowerAt (i + 1) == 'a' && lowerAt (i + 2) == 'n' ? std::numeric_limits<double>::quiet_NaN() : 0.0;
    if (lowerAt (i) == 'i') return lowerAt (i + 1) == 'n' && lowerAt (i + 2) == 'f' ? (negative ? -inf : inf) : 0.0;

    std::string kept = negative ? "-" : "";   // what the C library is given
    int significant = 0, dropped = 0;         // digits kept; whole-number digits past the 18
    bool sawZero = false, sawPoint = false;
    for (;; ++i)
    {
        if (at (i) == '.' && ! sawPoint) { sawPoint = true; kept += '.'; continue; }
        if (! digitAt (i)) break;
        const char d = (char) at (i);
        if (significant == 18) { if (! sawPoint) ++dropped; continue; }
        if (! sawPoint && significant == 0 && d == '0') { sawZero = true; continue; }
        kept += d;
        ++significant;
    }
    if (significant == 0 && ! sawZero) return 0.0;   // no number at all

    // The exponent, always given as three digits: the one written, plus the digits dropped.
    const auto threeDigits = [] (int e) { return std::string { (char) ('0' + e / 100), (char) ('0' + e / 10 % 10), (char) ('0' + e % 10) }; };
    if (lowerAt (i) == 'e')
    {
        ++i;
        const bool down = at (i) == '-';
        if (down || at (i) == '+') ++i;
        // Gathered modulo 2^32, so even the longest gives the same with every compiler.
        std::uint32_t written = 0;
        for (; digitAt (i); ++i) written = written * 10u + (std::uint32_t) (at (i) - '0');
        const int e = (int) ((std::uint32_t) dropped + (down ? 0u - written : written));
        if (e < std::numeric_limits<double>::min_exponent10 - 1) return negative ? -0.0 : 0.0;   // too small to be anything
        if (e > std::numeric_limits<double>::max_exponent10 + 1) return negative ? -inf : inf;   // too large
        kept += e < 0 ? "e-" + threeDigits (-e) : "e" + threeDigits (e);
    }
    else if (dropped > 0)
        kept += "e" + threeDigits (dropped);
   #if defined(_WIN32)
    static _locale_t c = _create_locale (LC_ALL, "C");
    return _strtod_l (kept.c_str(), nullptr, c);
   #else
    static locale_t c = newlocale (LC_ALL_MASK, "C", nullptr);
    return strtod_l (kept.c_str(), nullptr, c);
   #endif
}

// snprintf in the C locale: a point, never a comma, whatever the Mac's or PC's language.
std::string printC (const char* format, double n, int places)
{
    char buffer[400];
   #if defined(_WIN32)
    static _locale_t c = _create_locale (LC_ALL, "C");
    const int len = places >= 0 ? _snprintf_l (buffer, sizeof buffer, format, c, places, n) : _snprintf_l (buffer, sizeof buffer, format, c, n);
   #else
    static locale_t c = newlocale (LC_ALL_MASK, "C", nullptr);
    const auto old = uselocale (c);
    const int len = places >= 0 ? std::snprintf (buffer, sizeof buffer, format, places, n) : std::snprintf (buffer, sizeof buffer, format, n);
    uselocale (old);
   #endif
    return std::string (buffer, (std::size_t) std::clamp (len, 0, (int) sizeof buffer - 1));
}
} // namespace

String::String (int n) : text (std::to_string (n)) {}
String::String (unsigned int n) : text (std::to_string (n)) {}
String::String (long n) : text (std::to_string (n)) {}
String::String (unsigned long n) : text (std::to_string (n)) {}
String::String (long long n) : text (std::to_string (n)) {}
String::String (unsigned long long n) : text (std::to_string (n)) {}

String::String (double n) : text (printC ("%g", n, -1)) {}

// A number written with places has 48 characters of room: what doesn't fit is left off (only
// a huge number with many places is that long), as songs and settings have always held them.
String::String (double n, int places, bool scientific)
    : text (places > 0 ? printC (scientific ? "%.*e" : "%.*f", n, places).substr (0, 48) : printC ("%g", n, -1)) {}

String String::fromUTF8 (const char* utf8, int bytes)
{
    if (utf8 == nullptr || bytes == 0) return {};
    return bytes < 0 ? String (utf8) : String (utf8, (std::size_t) bytes);
}

String String::charToString (char32_t c)
{
    std::string s;
    text::append (s, c);
    return String (std::move (s));
}

String String::repeatedString (const String& s, int times)
{
    std::string out;
    for (int i = 0; i < times; ++i) out += bytesOf (s.text);
    return String (std::move (out));
}

String String::fromUTF16 (const char16_t* p, int units)
{
    std::string out;
    if (p == nullptr) return {};
    auto put = [&out] (std::uint32_t c)
    {
        if (c < 0x80) out += (char) c;
        else if (c < 0x800) { out += (char) (0xc0 | (c >> 6)); out += (char) (0x80 | (c & 0x3f)); }
        else if (c < 0x10000) { out += (char) (0xe0 | (c >> 12)); out += (char) (0x80 | ((c >> 6) & 0x3f)); out += (char) (0x80 | (c & 0x3f)); }
        else { out += (char) (0xf0 | (c >> 18)); out += (char) (0x80 | ((c >> 12) & 0x3f)); out += (char) (0x80 | ((c >> 6) & 0x3f)); out += (char) (0x80 | (c & 0x3f)); }
    };
    for (int i = 0; units < 0 ? p[i] != 0 : i < units; ++i)
    {
        auto n = (std::uint32_t) (std::uint16_t) p[i];
        const bool more = units < 0 ? p[i + 1] != 0 : i + 1 < units;
        if (n >= 0xd800 && n <= 0xdfff && more && (std::uint32_t) (std::uint16_t) p[i + 1] >= 0xdc00)
            n = 0x10000 + (((n - 0xd800) << 10) | ((std::uint32_t) (std::uint16_t) p[++i] - 0xdc00));
        put (n);
    }
    return String (std::move (out));
}

String String::toHexString (long long n)
{
    auto v = (unsigned long long) n;
    std::string out;
    do { out.insert (out.begin(), "0123456789abcdef"[v & 15]); v >>= 4; } while (v != 0);
    return String (std::move (out));
}

String String::formatted (const char* format, ...)
{
    va_list args;
    va_start (args, format);
    va_list copy;
    va_copy (copy, args);
    const int n = std::vsnprintf (nullptr, 0, format, copy);
    va_end (copy);
    std::string out ((std::size_t) std::max (n, 0), '\0');
    if (n > 0) std::vsnprintf (out.data(), out.size() + 1, format, args);
    va_end (args);
    return String (std::move (out));
}

std::size_t String::copyToUTF8 (char* buffer, std::size_t maxBufferSizeBytes) const noexcept
{
    const auto v = bytesOf (text);
    const char* p = v.data(), *end = v.data() + v.size();
    auto bytesFor = [] (char32_t c) -> std::size_t { return c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4; };
    if (buffer == nullptr)
    {
        std::size_t n = 1;
        while (p < end) n += bytesFor (text::next (p, end));
        return n;
    }
    auto room = (std::ptrdiff_t) maxBufferSizeBytes - 1;
    std::size_t at = 0;
    while (p < end)
    {
        const char32_t c = text::next (p, end);
        const auto need = bytesFor (c);
        room -= (std::ptrdiff_t) need;
        if (room < 0) break;
        if (need == 1) buffer[at] = (char) c;
        else if (need == 2) { buffer[at] = (char) (0xc0 | (c >> 6)); buffer[at + 1] = (char) (0x80 | (c & 0x3f)); }
        else if (need == 3) { buffer[at] = (char) (0xe0 | (c >> 12)); buffer[at + 1] = (char) (0x80 | ((c >> 6) & 0x3f)); buffer[at + 2] = (char) (0x80 | (c & 0x3f)); }
        else { buffer[at] = (char) (0xf0 | (c >> 18)); buffer[at + 1] = (char) (0x80 | ((c >> 12) & 0x3f)); buffer[at + 2] = (char) (0x80 | ((c >> 6) & 0x3f)); buffer[at + 3] = (char) (0x80 | (c & 0x3f)); }
        at += need;
    }
    buffer[at] = 0;
    return at + 1;
}

std::size_t String::copyToUTF16 (char16_t* buffer, std::size_t maxBufferSizeBytes) const noexcept
{
    // UTF-16's room: a character past U+FFFF takes two halves, the closing 0 one unit.
    const auto v = bytesOf (text);
    const char* p = v.data(), *end = v.data() + v.size();
    auto bytesFor = [] (char32_t c) -> std::size_t { return c >= 0x10000 ? 4 : 2; };
    if (buffer == nullptr)
    {
        std::size_t n = 2;
        while (p < end) n += bytesFor (text::next (p, end));
        return n;
    }
    auto room = (std::ptrdiff_t) maxBufferSizeBytes - 2;
    std::size_t at = 0;
    while (p < end)
    {
        char32_t c = text::next (p, end);
        room -= (std::ptrdiff_t) bytesFor (c);
        if (room < 0) break;
        if (c >= 0x10000)
        {
            c -= 0x10000;
            buffer[at++] = (char16_t) (0xd800 + (c >> 10));
            buffer[at++] = (char16_t) (0xdc00 + (c & 0x3ff));
        }
        else
        {
            buffer[at++] = (char16_t) c;
        }
    }
    buffer[at] = 0;
    return (at + 1) * 2;
}

std::u32string String::characters() const
{
    const auto v = bytesOf (text);
    U out;
    out.reserve (v.size());
    for (const char* p = v.data(), *end = v.data() + v.size(); p < end;) out += text::next (p, end);
    return out;
}

String String::fromCharacters (const std::u32string& chars) { return make (chars); }

int String::length() const
{
    const auto v = bytesOf (text);
    if (asciiOnly (v)) return (int) v.size();
    int n = 0;
    for (const char* p = v.data(), *end = v.data() + v.size(); p < end; ++n) text::next (p, end);
    return n;
}

char32_t String::operator[] (int index) const
{
    const auto c = characters();
    return index >= 0 && (std::size_t) index < c.size() ? c[(std::size_t) index] : 0;
}

char32_t String::getLastCharacter() const
{
    const auto c = characters();
    return c.empty() ? 0 : c.back();
}

int String::hashCode() const
{
    std::uint32_t h = 0;
    for (auto c : characters()) h = 31u * h + (std::uint32_t) c;
    return (int) h;
}

long long String::hashCode64() const
{
    std::uint64_t h = 0;
    for (auto c : characters()) h = 101u * h + (std::uint64_t) c;
    return (long long) h;
}

namespace
{
// compareChars on the bytes themselves when both are plain ASCII, where each
// byte is its character: the same answer without making a copy of either
// (names in a map are compared this way thousands of times).
template <typename View>
int compareText (const View& a, const View& b, bool ignoreCase, const String& x, const String& y)
{
    if (! (asciiOnly (a) && asciiOnly (b))) return compareChars (x.characters(), y.characters(), ignoreCase);
    for (std::size_t i = 0;; ++i)
    {
        const char32_t c1 = i < a.size() ? (unsigned char) a[i] : 0, c2 = i < b.size() ? (unsigned char) b[i] : 0;
        if (c1 != c2)
        {
            const auto p = ignoreCase ? up (c1) : c1, q = ignoreCase ? up (c2) : c2;
            if (p != q) return p < q ? -1 : 1;
        }
        if (c1 == 0) return 0;
    }
}
} // namespace

int String::compare (const String& other) const { return compareText (bytesOf (text), bytesOf (other.text), false, *this, other); }
int String::compareIgnoreCase (const String& other) const { return compareText (bytesOf (text), bytesOf (other.text), true, *this, other); }
bool String::equalsIgnoreCase (const String& other) const { return text == other.text || compareIgnoreCase (other) == 0; }

int String::compareNatural (const String& other, bool isCaseSensitive) const
{
    const auto a = characters(), b = other.characters();
    std::size_t i = 0, j = 0;
    auto at = [] (const U& s, std::size_t k) -> char32_t { return k < s.size() ? s[k] : 0; };
    auto asciiDigit = [] (char32_t c) { return c >= '0' && c <= '9'; };
    auto right = [&] (std::size_t x, std::size_t y)   // lengths count, then the first difference
    {
        for (int bias = 0;; ++x, ++y)
        {
            const auto c1 = at (a, x), c2 = at (b, y);
            const bool d1 = text::isDigit (c1), d2 = text::isDigit (c2);
            if (! (d1 || d2)) return bias;
            if (! d1) return -1;
            if (! d2) return 1;
            if (c1 != c2 && bias == 0) bias = c1 < c2 ? -1 : 1;
        }
    };
    auto left = [&] (std::size_t x, std::size_t y)   // with leading zeros: digit by digit
    {
        for (;; ++x, ++y)
        {
            const auto c1 = at (a, x), c2 = at (b, y);
            const bool d1 = text::isDigit (c1), d2 = text::isDigit (c2);
            if (! (d1 || d2)) return 0;
            if (! d1) return -1;
            if (! d2) return 1;
            if (c1 < c2) return -1;
            if (c1 > c2) return 1;
        }
    };
    for (bool first = true;; first = false)
    {
        const bool s1 = text::isWhitespace (at (a, i)), s2 = text::isWhitespace (at (b, j));
        if (! first && (s1 ^ s2))
        {
            if (at (a, i) == 0) return -1;
            if (at (b, j) == 0) return 1;
            return s2 ? 1 : -1;
        }
        if (s1) while (text::isWhitespace (at (a, i))) ++i;
        if (s2) while (text::isWhitespace (at (b, j))) ++j;
        if (asciiDigit (at (a, i)) && asciiDigit (at (b, j)))
        {
            const int r = (at (a, i) == '0' || at (b, j) == '0') ? left (i, j) : right (i, j);
            if (r != 0) return r;
        }
        auto c1 = at (a, i++), c2 = at (b, j++);
        if (c1 != c2 && ! isCaseSensitive) { c1 = up (c1); c2 = up (c2); }
        if (c1 == c2) { if (c1 == 0) return 0; continue; }
        const bool an1 = text::isLetterOrDigit (c1), an2 = text::isLetterOrDigit (c2);
        if (an2 && ! an1) return -1;
        if (an1 && ! an2) return 1;
        return c1 < c2 ? -1 : 1;
    }
}

bool String::contains (const String& other) const { return indexOf (other) >= 0; }
bool String::containsIgnoreCase (const String& other) const { return indexOfIgnoreCase (other) >= 0; }
bool String::containsChar (char32_t c) const { return indexOfChar (c) >= 0; }

bool String::containsAnyOf (const String& chars) const
{
    const auto set = chars.characters();
    for (auto c : characters()) if (hasChar (set, c)) return true;
    return false;
}

bool String::containsOnly (const String& chars) const
{
    const auto set = chars.characters();
    for (auto c : characters()) if (! hasChar (set, c)) return false;
    return true;
}

bool String::containsNonWhitespaceChars() const
{
    for (auto c : characters()) if (! text::isWhitespace (c)) return true;
    return false;
}

bool String::startsWith (const String& other) const
{
    const auto o = bytesOf (other.text);
    if (asciiOnly (o)) return bytesOf (text).substr (0, o.size()) == o;
    return matchesAt (characters(), 0, other.characters(), false);
}

bool String::startsWithIgnoreCase (const String& other) const { return matchesAt (characters(), 0, other.characters(), true); }
bool String::startsWithChar (char32_t c) const { const auto s = characters(); return ! s.empty() && s[0] == c; }

bool String::endsWith (const String& other) const
{
    const auto a = characters(), b = other.characters();
    return b.size() <= a.size() && std::equal (b.rbegin(), b.rend(), a.rbegin());
}

bool String::endsWithIgnoreCase (const String& other) const
{
    const auto a = characters(), b = other.characters();
    if (b.size() > a.size()) return false;
    for (std::size_t k = 1; k <= b.size(); ++k)
        if (text::toLower (a[a.size() - k]) != text::toLower (b[b.size() - k])) return false;
    return true;
}

bool String::endsWithChar (char32_t c) const { const auto s = characters(); return ! s.empty() && s.back() == c; }

int String::indexOf (const String& other) const
{
    if (other.isEmpty()) return 0;
    const auto v = bytesOf (text), o = bytesOf (other.text);
    if (asciiOnly (v))
    {
        if (! asciiOnly (o)) return -1;
        const auto at = v.find (o);
        return at == std::string_view::npos ? -1 : (int) at;
    }
    return find (characters(), other.characters(), 0, false);
}

int String::indexOf (int start, const String& other) const
{
    if (other.isEmpty()) return -1;
    const auto s = characters();
    if (start < 0) start = 0;
    if ((std::size_t) start > s.size()) return -1;
    return find (s, other.characters(), (std::size_t) start, false);
}

int String::indexOfIgnoreCase (const String& other) const
{
    if (other.isEmpty()) return 0;
    return find (characters(), other.characters(), 0, true);
}

int String::indexOfIgnoreCase (int start, const String& other) const
{
    if (other.isEmpty()) return -1;
    const auto s = characters();
    if (start < 0) start = 0;
    if ((std::size_t) start > s.size()) return -1;
    return find (s, other.characters(), (std::size_t) start, true);
}

int String::indexOfChar (char32_t c) const { return indexOfChar (0, c); }

int String::indexOfChar (int start, char32_t c) const
{
    const auto s = characters();
    for (std::size_t i = (std::size_t) std::max (start, 0); i < s.size(); ++i)
        if (s[i] == c) return (int) i;
    return -1;
}

int String::lastIndexOf (const String& other) const { return findLast (characters(), other.characters(), false); }
int String::lastIndexOfIgnoreCase (const String& other) const { return findLast (characters(), other.characters(), true); }

int String::lastIndexOfChar (char32_t c) const
{
    const auto s = characters();
    for (auto i = (int) s.size() - 1; i >= 0; --i) if (s[(std::size_t) i] == c) return i;
    return -1;
}

int String::indexOfAnyOf (const String& chars, int start, bool ignoreCase) const
{
    const auto s = characters(), set = chars.characters();
    for (std::size_t i = (std::size_t) std::max (start, 0); i < s.size(); ++i)
        if (hasChar (set, s[i], ignoreCase)) return (int) i;
    return -1;
}

int String::lastIndexOfAnyOf (const String& chars, bool ignoreCase) const
{
    const auto s = characters(), set = chars.characters();
    for (auto i = (int) s.size() - 1; i >= 0; --i) if (hasChar (set, s[(std::size_t) i], ignoreCase)) return i;
    return -1;
}

String String::substring (int start) const
{
    if (start <= 0) return *this;
    const auto s = characters();
    return (std::size_t) start >= s.size() ? String() : make (s, (std::size_t) start);
}

String String::substring (int start, int end) const
{
    start = std::max (start, 0);
    if (end <= start) return {};
    const auto s = characters();
    if ((std::size_t) start >= s.size()) return {};
    return make (s, (std::size_t) start, (std::size_t) end);
}

String String::dropLastCharacters (int count) const
{
    const auto s = characters();
    return make (s, 0, (std::size_t) std::max (0, (int) s.size() - count));
}

String String::getLastCharacters (int count) const
{
    const auto s = characters();
    return make (s, (std::size_t) std::max (0, (int) s.size() - std::max (0, count)));
}

String String::upToFirstOccurrenceOf (const String& sub, bool includeSub, bool ignoreCase) const
{
    const int i = ignoreCase ? indexOfIgnoreCase (sub) : indexOf (sub);
    return i < 0 ? *this : substring (0, includeSub ? i + sub.length() : i);
}

String String::fromFirstOccurrenceOf (const String& sub, bool includeSub, bool ignoreCase) const
{
    const int i = ignoreCase ? indexOfIgnoreCase (sub) : indexOf (sub);
    return i < 0 ? String() : substring (includeSub ? i : i + sub.length());
}

String String::upToLastOccurrenceOf (const String& sub, bool includeSub, bool ignoreCase) const
{
    const int i = ignoreCase ? lastIndexOfIgnoreCase (sub) : lastIndexOf (sub);
    return i < 0 ? *this : substring (0, includeSub ? i + sub.length() : i);
}

String String::fromLastOccurrenceOf (const String& sub, bool includeSub, bool ignoreCase) const
{
    const int i = ignoreCase ? lastIndexOfIgnoreCase (sub) : lastIndexOf (sub);
    return i < 0 ? *this : substring (includeSub ? i : i + sub.length());
}

String String::initialSectionContainingOnly (const String& chars) const
{
    const auto s = characters(), set = chars.characters();
    std::size_t i = 0;
    while (i < s.size() && hasChar (set, s[i])) ++i;
    return i == s.size() ? *this : make (s, 0, i);
}

String String::initialSectionNotContaining (const String& chars) const
{
    const auto s = characters(), set = chars.characters();
    std::size_t i = 0;
    while (i < s.size() && ! hasChar (set, s[i])) ++i;
    return i == s.size() ? *this : make (s, 0, i);
}

String String::trim() const
{
    const auto s = characters();
    std::size_t b = 0, e = s.size();
    while (b < e && text::isWhitespace (s[b])) ++b;
    while (e > b && text::isWhitespace (s[e - 1])) --e;
    return b == 0 && e == s.size() ? *this : make (s, b, e);
}

String String::trimStart() const
{
    const auto s = characters();
    std::size_t b = 0;
    while (b < s.size() && text::isWhitespace (s[b])) ++b;
    return b == 0 ? *this : make (s, b);
}

String String::trimEnd() const
{
    const auto s = characters();
    std::size_t e = s.size();
    while (e > 0 && text::isWhitespace (s[e - 1])) --e;
    return e == s.size() ? *this : make (s, 0, e);
}

String String::trimCharactersAtStart (const String& chars) const
{
    const auto s = characters(), set = chars.characters();
    std::size_t b = 0;
    while (b < s.size() && hasChar (set, s[b])) ++b;
    return b == 0 ? *this : make (s, b);
}

String String::trimCharactersAtEnd (const String& chars) const
{
    const auto s = characters(), set = chars.characters();
    std::size_t e = s.size();
    while (e > 0 && hasChar (set, s[e - 1])) --e;
    return e == s.size() ? *this : make (s, 0, e);
}

String String::toLowerCase() const
{
    auto s = characters();
    for (auto& c : s) c = text::toLower (c);
    return make (s);
}

String String::toUpperCase() const
{
    auto s = characters();
    for (auto& c : s) c = text::toUpper (c);
    return make (s);
}

String String::replace (const String& what, const String& with, bool ignoreCase) const
{
    const auto w = what.characters(), n = with.characters();
    auto s = characters();
    // An empty `what` is found nowhere by indexOf (int, ...), so nothing changes.
    if (w.empty()) return make (s);
    U out;
    std::size_t i = 0;
    for (;;)
    {
        const int at = find (s, w, i, ignoreCase);
        if (at < 0) break;
        out.append (s, i, (std::size_t) at - i);
        out += n;
        i = (std::size_t) at + w.size();
    }
    out.append (s, i, U::npos);
    return make (out);
}

String String::replaceFirstOccurrenceOf (const String& what, const String& with, bool ignoreCase) const
{
    const int at = ignoreCase ? indexOfIgnoreCase (what) : indexOf (what);
    return at < 0 ? *this : replaceSection (at, what.length(), with);
}

String String::replaceSection (int start, int count, const String& with) const
{
    start = std::max (start, 0);
    count = std::max (count, 0);
    const auto s = characters();
    if ((std::size_t) start > s.size()) return *this + with;
    U out (s, 0, (std::size_t) start);
    out += with.characters();
    if ((std::size_t) (start + count) < s.size()) out.append (s, (std::size_t) (start + count), U::npos);
    return make (out);
}

String String::replaceCharacter (char32_t what, char32_t with) const
{
    auto s = characters();
    for (auto& c : s) if (c == what) c = with;
    return make (s);
}

String String::replaceCharacters (const String& what, const String& with) const
{
    auto s = characters();
    const auto w = what.characters(), n = with.characters();
    U out;
    for (auto c : s)
    {
        const auto k = w.find (c);
        if (k != U::npos) c = k < n.size() ? n[k] : 0;
        if (c == 0) break;   // the text ends where a character has none to take its place
        out += c;
    }
    return make (out);
}

String String::removeCharacters (const String& chars) const
{
    const auto set = chars.characters();
    U out;
    for (auto c : characters()) if (! hasChar (set, c)) out += c;
    return make (out);
}

String String::retainCharacters (const String& chars) const
{
    const auto set = chars.characters();
    U out;
    for (auto c : characters()) if (hasChar (set, c)) out += c;
    return make (out);
}

String String::quoted (char32_t quote) const
{
    if (isEmpty()) return charToString (quote) + charToString (quote);
    String t (*this);
    if (! t.startsWithChar (quote)) t = charToString (quote) + t;
    if (! t.endsWithChar (quote)) t += quote;
    return t;
}

String String::unquoted() const
{
    const auto s = characters();
    auto isQuote = [] (char32_t c) { return c == '"' || c == '\''; };
    if (s.empty() || ! isQuote (s[0])) return *this;
    return make (s, 1, s.size() - (isQuote (s.back()) ? 1 : 0));
}

bool String::isQuotedString() const
{
    for (auto c : characters())
        if (! text::isWhitespace (c)) return c == '"' || c == '\'';
    return false;
}

String String::paddedLeft (char32_t pad, int minimumLength) const
{
    const int extra = minimumLength - length();
    if (extra <= 0 || pad == 0) return *this;
    std::string out;
    for (int i = 0; i < extra; ++i) text::append (out, pad);
    out += bytesOf (text);
    return String (std::move (out));
}

String String::paddedRight (char32_t pad, int minimumLength) const
{
    const int extra = minimumLength - length();
    if (extra <= 0 || pad == 0) return *this;
    std::string out (bytesOf (text));
    for (int i = 0; i < extra; ++i) text::append (out, pad);
    return String (std::move (out));
}

// The C library's, on the bytes: spaces, a sign, digits.
int String::getIntValue() const { return std::atoi (text.c_str()); }

long long String::getLargeIntValue() const
{
   #if defined(_WIN32)
    return _atoi64 (text.c_str());
   #else
    return std::atoll (text.c_str());
   #endif
}

double String::getDoubleValue() const { return readDouble (characters()); }

int String::getTrailingIntValue() const
{
    const auto s = characters();
    int n = 0, mult = 1;
    for (auto i = (int) s.size() - 1; i >= 0; --i)
    {
        const auto c = s[(std::size_t) i];
        if (! (c >= '0' && c <= '9'))
        {
            if (c == '-') n = -n;
            break;
        }
        n += mult * (int) (c - '0');
        mult *= 10;
    }
    return n;
}

int String::getHexValue32() const
{
    std::uint32_t v = 0;
    for (auto c : characters())
    {
        int d = -1;
        if (c >= '0' && c <= '9') d = (int) (c - '0');
        else if (c >= 'a' && c <= 'f') d = (int) (c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (int) (c - 'A' + 10);
        if (d >= 0) v = (v << 4) | (std::uint32_t) d;
    }
    return (int) v;
}

// Every hex digit in it, the rest skipped, the last 16 kept.
long long String::getHexValue64() const
{
    std::uint64_t v = 0;
    for (auto c : characters())
    {
        int d = -1;
        if (c >= '0' && c <= '9') d = (int) (c - '0');
        else if (c >= 'a' && c <= 'f') d = (int) (c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (int) (c - 'A' + 10);
        if (d >= 0) v = (v << 4) | (std::uint64_t) d;
    }
    return (long long) v;
}

String& String::operator+= (char32_t c)
{
    text::append (text, c);
    return *this;
}

namespace
{
// Text ending in half a character is tidied (the half read as U+FFFD)
// before more is joined on, so the halves of two texts never join into a character
// neither had.
std::string joinable (std::string_view v)
{
    std::size_t k = v.size(), back = 0;
    while (k > 0 && back < 4 && ((unsigned char) v[k - 1] & 0xc0) == 0x80) { --k; ++back; }
    if (k == 0 || (unsigned char) v[k - 1] < 0xc0) return std::string (v);   // ASCII or nothing broken to see
    const auto lead = (unsigned char) v[k - 1];
    const std::size_t need = lead >= 0xf0 ? 3 : lead >= 0xe0 ? 2 : 1;
    if (back >= need) return std::string (v);
    std::string out (v.substr (0, k - 1));
    const char* p = v.data() + k - 1, *end = v.data() + v.size();
    while (p < end) text::append (out, text::next (p, end));
    return out;
}
}

String operator+ (const String& a, const String& b) { auto s = joinable (bytesOf (a.toStdString())); s += bytesOf (b.toStdString()); return String (std::move (s)); }
String operator+ (const char* a, const String& b) { auto s = joinable (a != nullptr ? a : ""); s += bytesOf (b.toStdString()); return String (std::move (s)); }
String operator+ (const String& a, const char* b) { auto s = joinable (bytesOf (a.toStdString())); s += (b != nullptr ? b : ""); return String (std::move (s)); }

String& String::operator+= (const String& other) { text = joinable (bytesOf (text)) + std::string (bytesOf (other.text)); return *this; }
String& String::operator+= (const char* other) { text = joinable (bytesOf (text)) + (other != nullptr ? other : ""); return *this; }
String operator+ (String a, char32_t c) { a += c; return a; }
String operator+ (String a, char c) { a += c; return a; }

// By characters: the same bytes are the same text, and so are two broken
// sequences that both read as U+FFFD.
namespace
{
bool sameText (std::string_view a, std::string_view b)
{
    if (a == b) return true;
    if (asciiOnly (a) && asciiOnly (b)) return false;
    const char* p = a.data(), *pe = a.data() + a.size(), *q = b.data(), *qe = b.data() + b.size();
    while (p < pe && q < qe) if (text::next (p, pe) != text::next (q, qe)) return false;
    return p == pe && q == qe;
}
}

String join (const std::vector<String>& parts, const String& separator)
{
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0) out += separator.toStdString();
        out += parts[i].toStdString();
    }
    return String (out);
}

namespace
{
// The first break character outside quotes (a quote closed only by the same character).
std::size_t endOfToken (const U& t, std::size_t i, const U& breaks, const U& quotes)
{
    char32_t quote = 0;
    for (; i < t.size(); ++i)
    {
        const char32_t c = t[i];
        if (quote == 0 && breaks.find (c) != U::npos) break;
        if (quotes.find (c) != U::npos)
        {
            if (quote == 0) quote = c;
            else if (quote == c) quote = 0;
        }
    }
    return i;
}
}

std::vector<String> fromTokens (const String& text, const String& breakCharacters, const String& quoteCharacters)
{
    std::vector<String> out;
    const auto t = text.characters(), breaks = breakCharacters.characters(), quotes = quoteCharacters.characters();
    if (t.empty()) return out;
    for (std::size_t i = 0;;)
    {
        const auto end = endOfToken (t, i, breaks, quotes);
        out.push_back (make (t, i, end));
        if (end >= t.size()) break;
        i = end + 1;
    }
    return out;
}

std::vector<String> fromTokens (const String& text, bool preserveQuotedStrings)
{
    return fromTokens (text, " \n\r\t", preserveQuotedStrings ? "\"" : "");
}

std::vector<String> fromLines (const String& text)
{
    std::vector<String> out;
    const auto t = text.characters();
    if (t.empty()) return out;
    for (std::size_t start = 0, i = 0;;)
    {
        if (i >= t.size()) { out.push_back (make (t, start, i)); break; }
        const char32_t c = t[i];
        if (c == '\n' || c == '\r')
        {
            out.push_back (make (t, start, i));
            i += (c == '\r' && i + 1 < t.size() && t[i + 1] == '\n') ? 2 : 1;
            start = i;
            continue;
        }
        ++i;
    }
    return out;
}

int indexOf (const std::vector<String>& strings, const String& s, bool ignoreCase, int start)
{
    for (auto i = (std::size_t) (start < 0 ? 0 : start); i < strings.size(); ++i)
        if (ignoreCase ? strings[i].equalsIgnoreCase (s) : s == strings[i])
            return (int) i;
    return -1;
}

bool addIfNotAlreadyThere (std::vector<String>& strings, const String& s, bool ignoreCase)
{
    if (contains (strings, s, ignoreCase)) return false;
    strings.push_back (s);
    return true;
}

void removeDuplicates (std::vector<String>& strings, bool ignoreCase)
{
    for (int i = 0; i < (int) strings.size() - 1; ++i)
    {
        const auto s = strings[(std::size_t) i];
        for (int next = i + 1;;)
        {
            next = indexOf (strings, s, ignoreCase, next);
            if (next < 0) break;
            strings.erase (strings.begin() + next);
        }
    }
}

void removeEmptyStrings (std::vector<String>& strings, bool removeWhitespaceStrings)
{
    for (auto i = strings.size(); i-- > 0;)
        if (removeWhitespaceStrings ? ! strings[i].containsNonWhitespaceChars() : strings[i].isEmpty())
            strings.erase (strings.begin() + (std::ptrdiff_t) i);
}

void removeString (std::vector<String>& strings, const String& s, bool ignoreCase)
{
    for (auto i = strings.size(); i-- > 0;)
        if (ignoreCase ? strings[i].equalsIgnoreCase (s) : s == strings[i])
            strings.erase (strings.begin() + (std::ptrdiff_t) i);
}

void sort (std::vector<String>& strings, bool ignoreCase)
{
    if (ignoreCase)
        std::sort (strings.begin(), strings.end(), [] (const String& a, const String& b) { return a.compareIgnoreCase (b) < 0; });
    else
        std::sort (strings.begin(), strings.end());
}

void sortNatural (std::vector<String>& strings)
{
    std::sort (strings.begin(), strings.end(), [] (const String& a, const String& b) { return a.compareNatural (b) < 0; });
}

bool operator== (const String& a, const String& b) noexcept { return sameText (bytesOf (a.toStdString()), bytesOf (b.toStdString())); }
bool operator== (const String& a, const char* b) noexcept { return sameText (bytesOf (a.toStdString()), std::string_view (b != nullptr ? b : "")); }
bool operator< (const String& a, const String& b) { return a.compare (b) < 0; }

//==============================================================================
namespace
{
// A number the C library wrote, shortened: the zeros that end its fraction go (one is kept
// just after the point), and so do its exponent's "+" and leading zeros, or the whole
// exponent when it's 0 ("1.500000e+00" is "1.5", "2.0e-05" is "2.0e-5"). The first
// character is never looked at, nor anything before the last point.
std::string shortened (const std::string& s)
{
    const std::size_t n = s.size();
    if (n < 2) return s;
    const auto point = s.find_last_of ('.');
    const bool hasPoint = point != std::string::npos && point > 0;
    const std::size_t from = hasPoint ? point + 1 : 1;

    std::size_t e = from;   // the exponent's letter, or the end
    while (e < n && s[e] != 'e' && s[e] != 'E') ++e;

    std::size_t zeros = e;   // where the zeros just before it start
    while (zeros > from && s[zeros - 1] == '0') --zeros;
    if (hasPoint && zeros == from && zeros < e) ++zeros;

    std::size_t cutFrom = n, cutTo = n;   // the part of the exponent that goes
    if (e < n)
    {
        std::size_t p = e + 1;
        if (p < n && s[p] == '-') ++p;
        cutFrom = p;
        if (p < n && s[p] == '+') ++p;
        while (p < n && s[p] == '0') ++p;
        cutTo = p;
        if (cutTo == n) cutFrom = e;   // nothing of it is left: the letter goes too
    }
    if ((zeros == e || ! hasPoint) && cutFrom == cutTo) return s;
    return s.substr (0, zeros) + s.substr (e, cutFrom - e) + s.substr (cutTo);
}
} // namespace

String text::serialiseDouble (double input, int maxDecimalPlaces)
{
    const auto absInput = std::abs (input);
    if (absInput >= 1.0e6 || absInput <= 1.0e-5)
        return String (shortened (String (input, maxDecimalPlaces > 0 ? maxDecimalPlaces : 15, true).toStdString()));
    const int intInput = (int) input;
    if ((double) intInput == input)
        return String (input, 1);
    // Places for 16 significant digits wherever the first one falls: 15 between 1 and
    // 10, one fewer for each power of ten above, one more for each below.
    int places = maxDecimalPlaces;
    if (places <= 0)
    {
        places = 20;
        for (const double decade : { 1.0e-4, 1.0e-3, 1.0e-2, 1.0e-1, 1.0, 1.0e1, 1.0e2, 1.0e3, 1.0e4, 1.0e5 })
            if (absInput >= decade) --places;
    }
    return String (shortened (String (input, places).toStdString()));
}

} // namespace kf
