/*
    kf::URL - a web address read into its parts and written back, escaped and
    unescaped, and opened in the browser, in place of JUCE's URL as far as
    Kalibre used it (stage 6, decision 0199, layer 6, piece 5): the MCP
    server's check that a request comes from this computer (its Origin's
    domain), Help's "Kalibre on GitHub", a Final Cut XML's file:// paths and
    the library database's file: address. docs/framework/url.md explains it.

    Read and written as JUCE's: an anchor after '#' and parameters after '?'
    taken off and unescaped, written again escaped; the scheme as far as
    "://", the domain to the first '/' or ':' after it, the port after ':'.
    Escaping is JUCE's byte by byte (letters and digits as they are, and
    ",$_-.*!'" or, for a parameter, "_-.~"; round brackets if asked; every
    other byte %XX), unescaping its too ('+' a space, %XX a byte, the text cut
    at a 0 as JUCE's String is).

    Nothing is downloaded: Kalibre doesn't. No JUCE.
*/

#pragma once

#include "Text.h"

#include <vector>

namespace kf
{

class URL
{
public:
    URL() = default;
    explicit URL (const String& url);

    // The address with (or without) its parameters and anchor, escaped again.
    String toString (bool includeGetParameters) const;
    bool isEmpty() const noexcept { return url.isEmpty(); }

    String getScheme() const;      // "https"
    String getDomain() const;      // "github.com", without the port
    int getPort() const;           // 0 if none is given
    String getSubPath (bool includeGetParameters = false) const;
    String getQueryString() const; // "?a=1&b#anchor"
    String getAnchorString() const;
    const std::vector<String>& getParameterNames() const noexcept { return names; }
    const std::vector<String>& getParameterValues() const noexcept { return values; }

    // In the system's browser (an address with an '@' and no ':', a new email).
    bool launchInDefaultBrowser() const;

    static String addEscapeChars (const String& stringToAddEscapeCharsTo, bool isParameter, bool roundBracketsAreLegal = true);
    static String removeEscapeChars (const String& stringToRemoveEscapeCharsFrom);

private:
    String url, anchor;
    std::vector<String> names, values;
};

} // namespace kf
