/*
    kf::String - Kalibre's own text (decision 0194, layer 2 of stage 3).
    docs/framework/text.md explains it in full.

    UTF-8 in a std::string, as Core keeps its text, so the two meet without a
    conversion: a kf::String is a `const std::string&` wherever Core asks for
    one, and is made from a std::string by moving it in. The calls are the
    ones Kalibre used from JUCE's String, under the same names, with the same
    answers: counting, cutting, searching and comparing go by characters, not
    bytes; broken bytes read as U+FFFD, as JUCE reads them; case and spaces are
    the C library's (towupper, towlower, iswspace), as JUCE's are, so the
    answers match JUCE's on each system. Proved against JUCE's String on the
    same text (Tests/App/TestText.cpp), and on its own (Tests/Framework/TestText.cpp).

    No JUCE. Not for the audio thread: most calls make a new string.
*/

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace kf
{

class String
{
public:
    String() = default;
    String (const char* utf8) : text (utf8 != nullptr ? utf8 : "") {}
    String (const std::string& utf8) : text (utf8) {}
    String (std::string&& utf8) noexcept : text (std::move (utf8)) {}
    String (std::string_view utf8) : text (utf8) {}
    String (const char* utf8, std::size_t bytes) : text (utf8, bytes) {}

    // From another program's text that gives its UTF-8 as toStdString() (JUCE's
    // String, while Kalibre's views are still JUCE's: layer 6 of 0194), so a call
    // that takes Kalibre's text takes theirs too. Only this way: text going into
    // JUCE is converted where it goes.
    template <typename Other,
              typename = std::enable_if_t<! std::is_same_v<std::decay_t<Other>, String>>,
              typename = decltype (std::string (std::declval<const Other&>().toStdString()))>
    String (const Other& other) : text (other.toStdString()) {}

    // Numbers, written as JUCE writes them: whole numbers plainly; a double with
    // no places as a stream does ("%g", six figures), with places in fixed form
    // (or scientific, if asked).
    explicit String (int n);
    explicit String (unsigned int n);
    explicit String (long n);
    explicit String (unsigned long n);
    explicit String (long long n);
    explicit String (unsigned long long n);
    explicit String (float n) : String ((double) n) {}
    explicit String (double n);
    String (float n, int decimalPlaces, bool scientific = false) : String ((double) n, decimalPlaces, scientific) {}
    String (double n, int decimalPlaces, bool scientific = false);

    static String fromUTF8 (const char* utf8, int bytes = -1);
    // UTF-16 to its end (a 0) or `units` long, as JUCE reads it: a pair of surrogates one
    // character, a surrogate on its own kept as it is.
    static String fromUTF16 (const char16_t* utf16, int units = -1);
    static String charToString (char32_t c);
    static String repeatedString (const String& s, int times);
    static String toHexString (long long n);
    static String formatted (const char* format, ...);

    // The bytes, as they are.
    const std::string& toStdString() const noexcept { return text; }
    operator const std::string&() const noexcept { return text; }
    const char* toRawUTF8() const noexcept { return text.c_str(); }
    int getNumBytesAsUTF8() const noexcept { return (int) text.size(); }
    // As JUCE's: whole characters (a broken one as U+FFFD), to the first 0, while they
    // and a closing 0 fit in `maxBufferSizeBytes`, then the 0; the bytes written, the 0 among
    // them. With no buffer, the bytes it would need. Allocates nothing (a crash's details are kept this way).
    std::size_t copyToUTF8 (char* buffer, std::size_t maxBufferSizeBytes) const noexcept;
    // The same as UTF-16, as JUCE's copyToUTF16: a character past U+FFFF as two halves (4 bytes),
    // the closing 0 two bytes; the bytes written, or needed with no buffer (Windows' crash report, 0199 layer 6).
    std::size_t copyToUTF16 (char16_t* buffer, std::size_t maxBufferSizeBytes) const noexcept;

    bool isEmpty() const noexcept { return text.empty() || text[0] == 0; }
    bool isNotEmpty() const noexcept { return ! isEmpty(); }
    int length() const;                      // characters
    char32_t operator[] (int index) const;   // 0 past the end, as JUCE's
    char32_t getLastCharacter() const;
    int hashCode() const;
    long long hashCode64() const;

    // Comparing: by characters (code points), as JUCE's compare.
    int compare (const String& other) const;
    int compareIgnoreCase (const String& other) const;
    int compareNatural (const String& other, bool isCaseSensitive = false) const;
    bool equalsIgnoreCase (const String& other) const;

    // Searching, by characters. An empty one is found at 0 by indexOf, as JUCE's.
    bool contains (const String& other) const;
    bool containsIgnoreCase (const String& other) const;
    bool containsChar (char32_t c) const;
    bool containsAnyOf (const String& chars) const;
    bool containsOnly (const String& chars) const;
    bool containsNonWhitespaceChars() const;
    bool startsWith (const String& other) const;
    bool startsWithIgnoreCase (const String& other) const;
    bool startsWithChar (char32_t c) const;
    bool endsWith (const String& other) const;
    bool endsWithIgnoreCase (const String& other) const;
    bool endsWithChar (char32_t c) const;
    int indexOf (const String& other) const;
    int indexOf (int startIndex, const String& other) const;
    int indexOfIgnoreCase (const String& other) const;
    int indexOfIgnoreCase (int startIndex, const String& other) const;
    int indexOfChar (char32_t c) const;
    int indexOfChar (int startIndex, char32_t c) const;
    int lastIndexOf (const String& other) const;
    int lastIndexOfIgnoreCase (const String& other) const;
    int lastIndexOfChar (char32_t c) const;
    int indexOfAnyOf (const String& chars, int startIndex = 0, bool ignoreCase = false) const;
    int lastIndexOfAnyOf (const String& chars, bool ignoreCase = false) const;

    // Cutting, by characters, kept within the text as JUCE's are.
    String substring (int start) const;
    String substring (int start, int end) const;
    String dropLastCharacters (int count) const;
    String getLastCharacters (int count) const;
    String upToFirstOccurrenceOf (const String& sub, bool includeSub, bool ignoreCase) const;
    String fromFirstOccurrenceOf (const String& sub, bool includeSub, bool ignoreCase) const;
    String upToLastOccurrenceOf (const String& sub, bool includeSub, bool ignoreCase) const;
    String fromLastOccurrenceOf (const String& sub, bool includeSub, bool ignoreCase) const;
    String initialSectionContainingOnly (const String& chars) const;
    String initialSectionNotContaining (const String& chars) const;

    // Changing: each a new string.
    String trim() const;
    String trimStart() const;
    String trimEnd() const;
    String trimCharactersAtStart (const String& chars) const;
    String trimCharactersAtEnd (const String& chars) const;
    String toLowerCase() const;
    String toUpperCase() const;
    String replace (const String& what, const String& with, bool ignoreCase = false) const;
    String replaceFirstOccurrenceOf (const String& what, const String& with, bool ignoreCase = false) const;
    String replaceSection (int start, int count, const String& with) const;
    String replaceCharacter (char32_t what, char32_t with) const;
    String replaceCharacters (const String& what, const String& with) const;
    String removeCharacters (const String& chars) const;
    String retainCharacters (const String& chars) const;
    String quoted (char32_t quote = '"') const;
    String unquoted() const;
    bool isQuotedString() const;
    String paddedLeft (char32_t pad, int minimumLength) const;
    String paddedRight (char32_t pad, int minimumLength) const;

    // Reading numbers from the start, as JUCE's: spaces, a sign, digits; 0 if none.
    int getIntValue() const;
    long long getLargeIntValue() const;
    double getDoubleValue() const;
    float getFloatValue() const { return (float) getDoubleValue(); }
    int getTrailingIntValue() const;
    int getHexValue32() const;
    long long getHexValue64() const;

    // Room for this many bytes made at once, as JUCE's (kf's grows by doubling anyway).
    void preallocateBytes (size_t numBytes) { text.reserve (numBytes); }
    String& operator+= (const String& other);
    String& operator+= (const char* other);
    String& operator+= (char32_t c);
    String& operator+= (char c) { text += c; return *this; }
    String& operator+= (int n) { return *this += String (n); }
    String& operator+= (long long n) { return *this += String (n); }

    void clear() noexcept { text.clear(); }
    void swapWith (String& other) noexcept { text.swap (other.text); }

    // Every character as a code point, broken bytes as U+FFFD; and back.
    std::u32string characters() const;
    static String fromCharacters (const std::u32string& chars);

private:
    std::string text;
};

String operator+ (const String& a, const String& b);
String operator+ (const char* a, const String& b);
String operator+ (const String& a, const char* b);
String operator+ (String a, char32_t c);
// Another program's text (JUCE's, while the views are JUCE's) added to kf's,
// either side: kf's text, as the constructor takes it.
template <typename Other,
          typename = std::enable_if_t<! std::is_same_v<std::decay_t<Other>, String>>,
          typename = decltype (std::string (std::declval<const Other&>().toStdString()))>
String operator+ (const String& a, const Other& b) { return a + String (b); }
template <typename Other,
          typename = std::enable_if_t<! std::is_same_v<std::decay_t<Other>, String>>,
          typename = decltype (std::string (std::declval<const Other&>().toStdString()))>
String operator+ (const Other& a, const String& b) { return String (a) + b; }
String operator+ (String a, char c);

// The parts with a separator between, as JUCE's StringArray::joinIntoString.
String join (const std::vector<String>& parts, const String& separator);

// JUCE's StringArray calls, for a std::vector<String> (kf has no StringArray of its
// own: a vector does), each with JUCE's answers.
// Cut at any of breakCharacters, except inside a pair of any of quoteCharacters
// (kept in the parts); "" gives none, and a break at the end an empty last part.
std::vector<String> fromTokens (const String& text, const String& breakCharacters, const String& quoteCharacters);
// At spaces, tabs and line breaks; inside double quotes kept together if asked.
std::vector<String> fromTokens (const String& text, bool preserveQuotedStrings);
// One part a line: "\n", "\r\n" or "\r" ends one; "" gives none, a break at the end an empty last line.
std::vector<String> fromLines (const String& text);
// The first at or after `start` that's the same (ignoring case if asked), or -1.
int indexOf (const std::vector<String>& strings, const String& s, bool ignoreCase = false, int start = 0);
inline bool contains (const std::vector<String>& strings, const String& s, bool ignoreCase = false) { return indexOf (strings, s, ignoreCase) >= 0; }
// Added only if not there already; true if added.
bool addIfNotAlreadyThere (std::vector<String>& strings, const String& s, bool ignoreCase = false);
// The later of any two the same (ignoring case if asked) taken out; the first kept where it was.
void removeDuplicates (std::vector<String>& strings, bool ignoreCase);
// The empty ones taken out (and those of only spaces, if asked).
void removeEmptyStrings (std::vector<String>& strings, bool removeWhitespaceStrings = true);
// Every one the same (ignoring case if asked) taken out.
void removeString (std::vector<String>& strings, const String& s, bool ignoreCase = false);
// Sorted as JUCE's sort: by compare (or compareIgnoreCase), or by compareNatural.
void sort (std::vector<String>& strings, bool ignoreCase);
void sortNatural (std::vector<String>& strings);

// JUCE's <<: appends, each number as String (n) writes it, a character as itself.
inline String& operator<< (String& s, const String& t) { return s += t; }
inline String& operator<< (String& s, const char* t) { return s += t; }
inline String& operator<< (String& s, const std::string& t) { return s += String (t); }
inline String& operator<< (String& s, char c) { return s += c; }
inline String& operator<< (String& s, char32_t c) { return s += c; }
inline String& operator<< (String& s, unsigned char n) { return s += String ((int) n); }
inline String& operator<< (String& s, short n) { return s += String ((int) n); }
inline String& operator<< (String& s, int n) { return s += String (n); }
inline String& operator<< (String& s, unsigned int n) { return s += String (n); }
inline String& operator<< (String& s, long n) { return s += String (n); }
inline String& operator<< (String& s, unsigned long n) { return s += String (n); }
inline String& operator<< (String& s, long long n) { return s += String (n); }
inline String& operator<< (String& s, unsigned long long n) { return s += String (n); }
inline String& operator<< (String& s, float n) { return s += String (n); }
inline String& operator<< (String& s, double n) { return s += String (n); }
String& operator<< (String&, bool) = delete;
// Another program's text (JUCE's, while the views are JUCE's), as the constructor takes it.
template <typename Other,
          typename = std::enable_if_t<! std::is_same_v<std::decay_t<Other>, String>>,
          typename = decltype (std::string (std::declval<const Other&>().toStdString()))>
String& operator<< (String& s, const Other& t) { return s += String (t); }

bool operator== (const String& a, const String& b) noexcept;
bool operator== (const String& a, const char* b) noexcept;
inline bool operator!= (const String& a, const String& b) noexcept { return ! (a == b); }
inline bool operator!= (const String& a, const char* b) noexcept { return ! (a == b); }
bool operator< (const String& a, const String& b);
inline bool operator> (const String& a, const String& b) { return b < a; }
inline bool operator<= (const String& a, const String& b) { return ! (b < a); }
inline bool operator>= (const String& a, const String& b) { return ! (a < b); }

namespace text
{
    // One character as JUCE's rules see it: the C library's, per code point.
    bool isWhitespace (char32_t c);
    bool isDigit (char32_t c);
    bool isLetterOrDigit (char32_t c);
    char32_t toUpper (char32_t c);
    char32_t toLower (char32_t c);
    // UTF-8 read as JUCE reads it: a broken sequence is U+FFFD, and the next
    // character starts where JUCE's would.
    char32_t next (const char*& p, const char* end);
    void append (std::string& out, char32_t c);
    // A double as JUCE writes one in XML and JSON (its serialiseDouble): as few
    // figures as read back the same, "1.0" for a whole one, an exponent past a
    // million or below 0.00001; maxDecimalPlaces 0 or less for as many as needed.
    String serialiseDouble (double, int maxDecimalPlaces = 0);
}

} // namespace kf

template <>
struct std::hash<kf::String>
{
    std::size_t operator() (const kf::String& s) const noexcept { return std::hash<std::string>() (s.toStdString()); }
};
