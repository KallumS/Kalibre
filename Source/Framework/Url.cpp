// kf::URL, read and written as JUCE's (juce_URL.cpp): docs/framework/url.md.
#include "Url.h"

#include "Programs.h"

#include <cstring>
#include <limits>

namespace kf
{
namespace
{
// On the bytes: what's looked for is ASCII, and a broken byte is kept as JUCE's String keeps it.
using Bytes = std::string;
constexpr auto none = std::string::npos;

std::size_t endOfScheme (const Bytes& url)
{
    const char* p = url.data();
    const char* const e = p + url.size();
    for (;;)
    {
        if (p == e) break;
        const char* at = p;
        const auto c = text::next (p, e);
        if (! (text::isLetterOrDigit (c) || c == U'+' || c == U'-' || c == U'.')) { p = at; break; }
    }
    const auto i = (std::size_t) (p - url.data());
    return url.compare (i, 3, "://") == 0 ? i + 1 : 0;
}

std::size_t startOfNetLocation (const Bytes& url)
{
    auto start = endOfScheme (url);
    while (start < url.size() && url[start] == '/') ++start;
    return start;
}

std::size_t startOfPath (const Bytes& url)
{
    const auto slash = url.find ('/', startOfNetLocation (url));
    return slash == none ? 0 : slash + 1;
}

int hexValue (unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// As JUCE's String::fromUTF8 (bytes, size): to the first 0.
String upToZero (std::string bytes)
{
    const auto zero = bytes.find ('\0');
    if (zero != std::string::npos) bytes.resize (zero);
    return String (std::move (bytes));
}

Bytes cut (const Bytes& s, std::size_t from, std::size_t to = none)
{
    if (from >= s.size()) return {};
    return s.substr (from, to == none ? none : (to > from ? to - from : 0));
}
} // namespace

URL::URL (const String& u)
{
    // JUCE's init: the anchor, then the parameters, each unescaped.
    Bytes s = upToZero (u.toStdString()).toStdString();
    auto i = s.find ('#');
    if (i != none)
    {
        anchor = removeEscapeChars (cut (s, i + 1));
        s.resize (i);
    }
    i = s.find ('?');
    if (i != none)
    {
        do
        {
            const auto nextAmp = s.find ('&', i + 1);
            const auto equalsPos = s.find ('=', i + 1);
            if (nextAmp == none)
            {
                names.push_back (removeEscapeChars (equalsPos == none ? cut (s, i + 1) : cut (s, i + 1, equalsPos)));
                values.push_back (equalsPos == none ? String() : removeEscapeChars (cut (s, equalsPos + 1)));
            }
            else if (nextAmp > 0 && (equalsPos == none || equalsPos < nextAmp))
            {
                names.push_back (removeEscapeChars (equalsPos == none ? cut (s, i + 1, nextAmp) : cut (s, i + 1, equalsPos)));
                values.push_back (equalsPos == none ? String() : removeEscapeChars (cut (s, equalsPos + 1, nextAmp)));
            }
            i = nextAmp;
        }
        while (i != none);
        s.resize (s.find ('?'));
    }
    url = String (std::move (s));
}

String URL::getAnchorString() const
{
    return anchor.isNotEmpty() ? "#" + addEscapeChars (anchor, true) : String();
}

String URL::getQueryString() const
{
    String result;
    if (! names.empty())
    {
        String p;
        for (size_t i = 0; i < names.size(); ++i)
        {
            if (i > 0) p << '&';
            p << addEscapeChars (names[i], true);
            if (values[i].isNotEmpty()) p << '=' << addEscapeChars (values[i], true);
        }
        result += "?" + p;
    }
    if (anchor.isNotEmpty()) result += getAnchorString();
    return result;
}

String URL::toString (bool includeGetParameters) const
{
    return includeGetParameters ? url + getQueryString() : url;
}

String URL::getScheme() const
{
    const auto& s = url.toStdString();
    const auto e = endOfScheme (s);
    return String (e == 0 ? Bytes() : s.substr (0, e - 1));
}

String URL::getDomain() const
{
    const auto& s = url.toStdString();
    const auto start = startOfNetLocation (s);
    const auto end1 = s.find ('/', start), end2 = s.find (':', start);
    const auto end = (end1 == none || end2 == none) ? (end1 == none ? end2 : end1) : (end1 < end2 ? end1 : end2);
    return String (cut (s, start, end));
}

int URL::getPort() const
{
    const auto& s = url.toStdString();
    const auto colon = s.find (':', startOfNetLocation (s));
    return colon != none && colon > 0 ? String (cut (s, colon + 1)).getIntValue() : 0;
}

String URL::getSubPath (bool includeGetParameters) const
{
    const auto& s = url.toStdString();
    const auto start = startOfPath (s);
    String sub (start == 0 ? Bytes() : cut (s, start));
    if (includeGetParameters) sub += getQueryString();
    return sub;
}

bool URL::launchInDefaultBrowser() const
{
    auto u = toString (true);
    if (u.containsChar (U'@') && ! u.containsChar (U':')) u = "mailto:" + u;
    return openDocument (u);
}

String URL::removeEscapeChars (const String& s)
{
    const auto result = s.containsChar (U'+') ? s.replaceCharacter (U'+', U' ') : s;   // as JUCE's: untouched without one
    if (! result.containsChar (U'%')) return result;
    // On the bytes, put together again after, so characters of several bytes come through.
    std::string utf8 (result.toRawUTF8(), (size_t) result.getNumBytesAsUTF8());
    for (size_t i = 0; i < utf8.size(); ++i)
    {
        if (utf8[i] != '%') continue;
        const int a = i + 1 < utf8.size() ? hexValue ((unsigned char) utf8[i + 1]) : -1;
        const int b = i + 2 < utf8.size() ? hexValue ((unsigned char) utf8[i + 2]) : -1;
        if (a >= 0 && b >= 0)
        {
            utf8[i] = (char) ((a << 4) + b);
            utf8.erase (i + 1, 2);
        }
    }
    return upToZero (std::move (utf8));
}

String URL::addEscapeChars (const String& s, bool isParameter, bool roundBracketsAreLegal)
{
    std::string legal (isParameter ? "_-.~" : ",$_-.*!'");
    if (roundBracketsAreLegal) legal += "()";
    static const char* const digits = "0123456789ABCDEF";
    std::string out;
    for (const char c : s.toStdString())
    {
        if (c == 0) break;
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                     || legal.find (c) != std::string::npos;
        if (ok) out += c;
        else
        {
            out += '%';
            out += digits[((unsigned char) c) >> 4];
            out += digits[c & 15];
        }
    }
    return upToZero (std::move (out));
}

} // namespace kf
