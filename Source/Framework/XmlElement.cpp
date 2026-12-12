// kf::XmlElement and parseXML (decision 0194, layer 5): JUCE's XmlElement's writing and
// XmlDocument's reading, kept step for step. docs/framework/xml-json.md.
#include "XmlElement.h"

#include <algorithm>
#include <cstring>

namespace kf
{

namespace
{
const String& emptyString()
{
    static const String empty;
    return empty;
}

const String& textAttributeName()
{
    static const String name ("text");
    return name;
}

bool isValidXmlNameStartCharacter (char32_t c) noexcept
{
    return c == ':' || c == '_'
        || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
        || (c >= 0xc0 && c <= 0xd6) || (c >= 0xd8 && c <= 0xf6) || (c >= 0xf8 && c <= 0x2ff)
        || (c >= 0x370 && c <= 0x37d) || (c >= 0x37f && c <= 0x1fff) || (c >= 0x200c && c <= 0x200d)
        || (c >= 0x2070 && c <= 0x218f) || (c >= 0x2c00 && c <= 0x2fef) || (c >= 0x3001 && c <= 0xd7ff)
        || (c >= 0xf900 && c <= 0xfdcf) || (c >= 0xfdf0 && c <= 0xfffd) || (c >= 0x10000 && c <= 0xeffff);
}

bool isValidXmlNameBodyCharacter (char32_t c) noexcept
{
    return isValidXmlNameStartCharacter (c) || c == '-' || c == '.' || c == 0xb7
        || (c >= '0' && c <= '9') || (c >= 0x300 && c <= 0x036f) || (c >= 0x203f && c <= 0x2040);
}

// The characters JUCE writes as they are; every other one is an entity.
bool isLegal (char32_t c) noexcept
{
    if (c >= 128) return false;
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
        || std::strchr (" .,;:-()_+=?!$#@[]/|*%~{}'\\", (int) c) != nullptr;
}

void escapeIllegalXmlChars (std::string& out, const String& text, bool changeNewLines)
{
    for (char32_t c : text.characters())
    {
        if (c == 0) break;
        if (isLegal (c)) { out += (char) c; continue; }
        switch (c)
        {
            case '&': out += "&amp;"; break;
            case '"': out += "&quot;"; break;
            case '>': out += "&gt;"; break;
            case '<': out += "&lt;"; break;
            case '\n':
            case '\r':
                if (! changeNewLines) { out += (char) c; break; }
                [[fallthrough]];
            default:
                out += "&#" + std::to_string ((int) c) + ";";
                break;
        }
    }
}
} // namespace

//==============================================================================
XmlElement::XmlElement (const String& tag) : tagName (tag) {}

XmlElement::XmlElement (const XmlElement& other) : tagName (other.tagName), attributes (other.attributes)
{
    for (auto& c : other.children) children.push_back (std::make_unique<XmlElement> (*c));
}

XmlElement& XmlElement::operator= (const XmlElement& other)
{
    if (this != &other)
    {
        XmlElement copy (other);
        *this = std::move (copy);
    }
    return *this;
}

XmlElement::~XmlElement() = default;

XmlTextFormat XmlTextFormat::singleLine() const
{
    auto f = *this;
    f.newLineChars = nullptr;
    return f;
}

XmlTextFormat XmlTextFormat::withoutHeader() const
{
    auto f = *this;
    f.addDefaultHeader = false;
    return f;
}

void XmlElement::writeElementAsText (std::string& out, const char* newLine, size_t indent, int lineWrapLength) const
{
    if (isTextElement())
    {
        escapeIllegalXmlChars (out, getText(), false);
        return;
    }
    out += '<';
    out += tagName.toStdString();
    int lineLen = 0;
    for (auto& a : attributes)
    {
        if (lineLen > lineWrapLength && newLine != nullptr)
        {
            out += newLine;
            out.append (indent, ' ');
            out.append ((size_t) tagName.length() + 1, ' ');
            lineLen = 0;
        }
        const auto startPos = out.size();
        out += ' ';
        out += a.name.toStdString();
        out += "=\"";
        escapeIllegalXmlChars (out, a.value, true);
        out += '"';
        lineLen += (int) (out.size() - startPos);
    }
    if (! children.empty())
    {
        out += '>';
        bool lastWasTextNode = false;
        for (auto& child : children)
        {
            if (child->isTextElement())
            {
                escapeIllegalXmlChars (out, child->getText(), false);
                lastWasTextNode = true;
            }
            else
            {
                if (newLine != nullptr && ! lastWasTextNode)
                {
                    out += newLine;
                    out.append (indent + 2, ' ');
                }
                child->writeElementAsText (out, newLine, indent + 2, lineWrapLength);
                lastWasTextNode = false;
            }
        }
        if (newLine != nullptr && ! lastWasTextNode)
        {
            out += newLine;
            out.append (indent, ' ');
        }
        out += "</";
        out += tagName.toStdString();
        out += '>';
    }
    else
    {
        out += "/>";
    }
}

void XmlElement::writeTo (std::string& out, const TextFormat& options) const
{
    const char* nl = options.newLineChars;
    if (options.customHeader.isNotEmpty())
    {
        out += options.customHeader.toStdString();
        if (nl == nullptr) out += ' ';
        else { out += nl; out += nl; }
    }
    else if (options.addDefaultHeader)
    {
        out += "<?xml version=\"1.0\" encoding=\"";
        out += options.customEncoding.isNotEmpty() ? options.customEncoding.toStdString() : std::string ("UTF-8");
        out += "\"?>";
        if (nl == nullptr) out += ' ';
        else { out += nl; out += nl; }
    }
    if (options.dtd.isNotEmpty())
    {
        out += options.dtd.toStdString();
        if (nl == nullptr) out += ' ';
        else out += nl;
    }
    writeElementAsText (out, nl, 0, options.lineWrapLength);
    if (nl != nullptr) out += nl;
}

String XmlElement::toString (const TextFormat& options) const
{
    std::string out;
    out.reserve (2048);
    writeTo (out, options);
    return String (std::move (out));
}

bool XmlElement::writeTo (const File& destination, const TextFormat& options) const
{
    std::string out;
    writeTo (out, options);
    return destination.replaceWithData (out.data(), out.size());
}

//==============================================================================
bool XmlElement::hasTagName (const String& possible) const { return tagName.equalsIgnoreCase (possible); }
void XmlElement::setTagName (const String& t) { tagName = t; }
String XmlElement::getNamespace() const { return tagName.upToFirstOccurrenceOf (":", false, false); }
String XmlElement::getTagNameWithoutNamespace() const { return tagName.fromLastOccurrenceOf (":", false, false); }
bool XmlElement::hasTagNameIgnoringNamespace (const String& t) const { return hasTagName (t) || getTagNameWithoutNamespace() == t; }

const String& XmlElement::getAttributeName (int index) const noexcept
{
    return index >= 0 && index < (int) attributes.size() ? attributes[(size_t) index].name : emptyString();
}

const String& XmlElement::getAttributeValue (int index) const noexcept
{
    return index >= 0 && index < (int) attributes.size() ? attributes[(size_t) index].value : emptyString();
}

const XmlElement::Attribute* XmlElement::getAttribute (const String& name) const noexcept
{
    for (auto& a : attributes)
        if (a.name.toStdString() == name.toStdString())   // exactly, as JUCE's Identifier
            return &a;
    return nullptr;
}

bool XmlElement::hasAttribute (const String& name) const noexcept { return getAttribute (name) != nullptr; }

const String& XmlElement::getStringAttribute (const String& name) const noexcept
{
    if (auto* a = getAttribute (name)) return a->value;
    return emptyString();
}

String XmlElement::getStringAttribute (const String& name, const String& def) const
{
    if (auto* a = getAttribute (name)) return a->value;
    return def;
}

int XmlElement::getIntAttribute (const String& name, int def) const
{
    if (auto* a = getAttribute (name)) return a->value.getIntValue();
    return def;
}

double XmlElement::getDoubleAttribute (const String& name, double def) const
{
    if (auto* a = getAttribute (name)) return a->value.getDoubleValue();
    return def;
}

bool XmlElement::getBoolAttribute (const String& name, bool def) const
{
    if (auto* a = getAttribute (name))
    {
        char32_t first = 0;
        for (char32_t c : a->value.characters())
            if (! text::isWhitespace (c)) { first = c; break; }
        return first == '1' || first == 't' || first == 'y' || first == 'T' || first == 'Y';
    }
    return def;
}

bool XmlElement::compareAttribute (const String& name, const String& value, bool ignoreCase) const noexcept
{
    if (auto* a = getAttribute (name))
        return ignoreCase ? a->value.equalsIgnoreCase (value) : a->value == value;
    return false;
}

void XmlElement::setAttribute (const String& name, const String& value)
{
    for (auto& a : attributes)
        if (a.name.toStdString() == name.toStdString()) { a.value = value; return; }
    attributes.push_back ({ name, value });
}

void XmlElement::setAttribute (const String& name, int value) { setAttribute (name, String (value)); }
void XmlElement::setAttribute (const String& name, double value) { setAttribute (name, text::serialiseDouble (value)); }

void XmlElement::removeAttribute (const String& name) noexcept
{
    for (auto it = attributes.begin(); it != attributes.end(); ++it)
        if (it->name.toStdString() == name.toStdString()) { attributes.erase (it); return; }
}

void XmlElement::removeAllAttributes() noexcept { attributes.clear(); }

//==============================================================================
XmlElement* XmlElement::getChildElement (int index) const noexcept
{
    return index >= 0 && index < (int) children.size() ? children[(size_t) index].get() : nullptr;
}

XmlElement* XmlElement::getChildByName (const String& name) const noexcept
{
    for (auto& c : children)
        if (c->hasTagName (name)) return c.get();
    return nullptr;
}

XmlElement* XmlElement::getChildByAttribute (const String& name, const String& value) const noexcept
{
    for (auto& c : children)
        if (c->compareAttribute (name, value)) return c.get();
    return nullptr;
}

std::vector<XmlElement*> XmlElement::getChildIterator() const
{
    std::vector<XmlElement*> out;
    for (auto& c : children) out.push_back (c.get());
    return out;
}

std::vector<XmlElement*> XmlElement::getChildWithTagNameIterator (const String& name) const
{
    std::vector<XmlElement*> out;
    for (auto& c : children)
        if (c->hasTagName (name)) out.push_back (c.get());
    return out;
}

void XmlElement::addChildElement (XmlElement* e) noexcept
{
    if (e != nullptr) children.emplace_back (e);
}

void XmlElement::insertChildElement (XmlElement* e, int index) noexcept
{
    if (e == nullptr) return;
    // As JUCE's linked list: past the end (or negative) goes at the end.
    if (index < 0 || index > (int) children.size()) index = (int) children.size();
    children.emplace (children.begin() + index, e);
}

void XmlElement::prependChildElement (XmlElement* e) noexcept
{
    if (e != nullptr) children.emplace (children.begin(), e);
}

XmlElement* XmlElement::createNewChildElement (const String& name)
{
    auto* e = new XmlElement (name);
    addChildElement (e);
    return e;
}

bool XmlElement::replaceChildElement (XmlElement* current, XmlElement* newNode) noexcept
{
    if (newNode == nullptr) return false;
    for (auto& c : children)
        if (c.get() == current)
        {
            if (current != newNode) c.reset (newNode);
            return true;
        }
    return false;
}

void XmlElement::removeChildElement (XmlElement* child, bool shouldDelete) noexcept
{
    for (auto it = children.begin(); it != children.end(); ++it)
        if (it->get() == child)
        {
            if (! shouldDelete) it->release();
            children.erase (it);
            return;
        }
}

void XmlElement::deleteAllChildElements() noexcept { children.clear(); }

void XmlElement::deleteAllChildElementsWithTagName (const String& name) noexcept
{
    children.erase (std::remove_if (children.begin(), children.end(), [&] (auto& c) { return c->hasTagName (name); }), children.end());
}

bool XmlElement::containsChildElement (const XmlElement* e) const noexcept
{
    return std::any_of (children.begin(), children.end(), [e] (auto& c) { return c.get() == e; });
}

const String& XmlElement::getText() const noexcept { return getStringAttribute (textAttributeName()); }

void XmlElement::setText (const String& t)
{
    if (isTextElement()) setAttribute (textAttributeName(), t);
}

String XmlElement::getAllSubText() const
{
    if (isTextElement()) return getText();
    if (children.size() == 1) return children.front()->getAllSubText();
    std::string out;
    for (auto& c : children) out += c->getAllSubText().toStdString();
    return String (std::move (out));
}

String XmlElement::getChildElementAllSubText (const String& name, const String& def) const
{
    if (auto* c = getChildByName (name)) return c->getAllSubText();
    return def;
}

XmlElement* XmlElement::createTextElement (const String& t)
{
    auto* e = new XmlElement();
    e->setAttribute (textAttributeName(), t);
    return e;
}

void XmlElement::addTextElement (const String& t) { addChildElement (createTextElement (t)); }

void XmlElement::deleteAllTextElements() noexcept
{
    children.erase (std::remove_if (children.begin(), children.end(), [] (auto& c) { return c->isTextElement(); }), children.end());
}

bool XmlElement::isEquivalentTo (const XmlElement* other, bool ignoreOrderOfAttributes) const noexcept
{
    if (this == other) return true;
    if (other == nullptr || tagName.toStdString() != other->tagName.toStdString()) return false;
    if (ignoreOrderOfAttributes)
    {
        for (auto& a : attributes)
            if (! other->compareAttribute (a.name, a.value)) return false;
        if (attributes.size() != other->attributes.size()) return false;
    }
    else
    {
        if (attributes.size() != other->attributes.size()) return false;
        for (size_t i = 0; i < attributes.size(); ++i)
            if (attributes[i].name.toStdString() != other->attributes[i].name.toStdString()
                || ! (attributes[i].value == other->attributes[i].value))
                return false;
    }
    if (children.size() != other->children.size()) return false;
    for (size_t i = 0; i < children.size(); ++i)
        if (! children[i]->isEquivalentTo (other->children[i].get(), ignoreOrderOfAttributes)) return false;
    return true;
}

bool XmlElement::isValidXmlName (const String& name)
{
    const auto chars = name.characters();
    if (chars.empty() || ! isValidXmlNameStartCharacter (chars[0])) return false;
    for (size_t i = 1; i < chars.size(); ++i)
        if (! isValidXmlNameBodyCharacter (chars[i])) return false;
    return true;
}

//==============================================================================
// JUCE's XmlDocument, step for step, over the text's characters (a 0 at the end).
class XmlReader
{
public:
    std::unique_ptr<XmlElement> parse (std::u32string text, bool onlyReadOuterDocumentElement)
    {
        buffer = std::move (text);
        buffer.push_back (0);
        input = buffer.data();
        errorOccurred = false;
        outOfData = false;
        depth = 0;
        if (buffer.size() == 1 || buffer[0] == 0) { lastError = "not enough input"; return nullptr; }
        if (! parseHeader()) { lastError = "malformed header"; return nullptr; }
        if (! parseDTD()) { lastError = "malformed DTD"; return nullptr; }
        lastError.clear();
        std::unique_ptr<XmlElement> result (readNextElement (! onlyReadOuterDocumentElement));
        if (! errorOccurred) return result;
        return nullptr;
    }

private:
    std::u32string buffer;
    std::vector<std::unique_ptr<std::u32string>> expansions;   // an entity's text, read as markup
    const char32_t* input = nullptr;
    bool outOfData = false, errorOccurred = false;
    int depth = 0;
    std::string lastError;

    static constexpr int maxElementNestingDepth = 256;

    static bool isIdentifierChar (char32_t c) noexcept
    {
        static const uint32_t legalChars[] = { 0, 0x7ff6000, 0x87fffffe, 0x7fffffe, 0 };
        if (c < 5 * 32) return (legalChars[c >> 5] & (uint32_t) (1u << (c & 31))) != 0;
        return text::isLetterOrDigit (c) || c == '_' || c == '-' || c == ':' || c == '.';
    }

    static const char32_t* findEndOfToken (const char32_t* p) noexcept
    {
        while (isIdentifierChar (*p)) ++p;
        return p;
    }

    static long indexOf (const char32_t* p, const char* what) noexcept
    {
        const size_t n = std::strlen (what);
        for (long i = 0; p[i] != 0; ++i)
        {
            size_t k = 0;
            while (k < n && p[i + (long) k] == (char32_t) (unsigned char) what[k]) ++k;
            if (k == n) return i;
        }
        return -1;
    }

    static long indexOfChar (const char32_t* p, char32_t c) noexcept
    {
        for (long i = 0; p[i] != 0; ++i)
            if (p[i] == c) return i;
        return -1;
    }

    static const char32_t* endOf (const char32_t* p) noexcept
    {
        while (*p != 0) ++p;
        return p;
    }

    static bool startsWith (const char32_t* p, const char* what) noexcept
    {
        for (; *what != 0; ++what, ++p)
            if (*p != (char32_t) (unsigned char) *what) return false;
        return true;
    }

    // CharacterFunctions::compareIgnoreCaseUpTo against an ASCII word.
    static bool startsWithIgnoreCase (const char32_t* p, const char* what) noexcept
    {
        for (; *what != 0; ++what, ++p)
        {
            const char32_t a = *p, b = (char32_t) (unsigned char) *what;
            if (a != b && text::toUpper (a) != text::toUpper (b)) return false;
            if (a == 0) return true;
        }
        return true;
    }

    static void appendRange (std::string& out, const char32_t* start, const char32_t* end)
    {
        for (auto* p = start; p < end; ++p) text::append (out, *p);
    }

    static String stringOf (const char32_t* start, const char32_t* end)
    {
        std::string s;
        appendRange (s, start, end);
        return String (std::move (s));
    }

    void setLastError (const char* desc, bool carryOn)
    {
        if (errorOccurred) return;
        lastError = desc;
        errorOccurred = ! carryOn;
    }

    char32_t readNextChar() noexcept
    {
        const auto c = *input++;
        if (c == 0)
        {
            outOfData = true;
            --input;
        }
        return c;
    }

    struct Skipped { const char32_t* next; bool exhausted; };

    static Skipped skipIgnoredElement (const char32_t* p)
    {
        if (p[1] == '!' && p[2] == '-' && p[3] == '-')
        {
            p += 4;
            const auto close = indexOf (p, "-->");
            if (close < 0) return { endOf (p), true };
            return { p + close + 3, false };
        }
        if (p[1] == '?')
        {
            p += 2;
            const auto close = indexOf (p, "?>");
            if (close < 0) return { endOf (p), true };
            return { p + close + 2, false };
        }
        return { p, false };
    }

    void skipNextWhiteSpace()
    {
        for (;;)
        {
            while (*input != 0 && text::isWhitespace (*input)) ++input;
            if (*input == 0)
            {
                outOfData = true;
                break;
            }
            if (*input == '<')
            {
                const auto prev = input;
                const auto r = skipIgnoredElement (input);
                input = r.next;
                outOfData = r.exhausted;
                if (outOfData || input == prev) break;
                continue;
            }
            break;
        }
    }

    bool parseHeader()
    {
        skipNextWhiteSpace();
        if (startsWith (input, "<?xml"))
        {
            const auto end = indexOf (input, "?>");
            if (end < 0) return false;
            input += end + 2;
            skipNextWhiteSpace();
        }
        return true;
    }

    bool parseDTD()
    {
        if (startsWith (input, "<!DOCTYPE"))
        {
            input += 9;
            for (int n = 1; n > 0;)
            {
                const auto c = readNextChar();
                if (outOfData) return false;
                if (c == '<') ++n;
                else if (c == '>') --n;
            }
        }
        return true;
    }

    std::string expandExternalEntity (const std::u32string& entity)
    {
        if (errorOccurred) return {};
        // No DTD's entities: as JUCE's when the document declares none.
        setLastError ("unknown entity", true);
        std::string s;
        for (auto c : entity) text::append (s, c);
        return s;
    }

    // Returns the entity's name, when it's one of the document's.
    std::u32string readEntity (std::string& result)
    {
        ++input;
        if (startsWithIgnoreCase (input, "amp;")) { input += 4; result += '&'; }
        else if (startsWithIgnoreCase (input, "quot;")) { input += 5; result += '"'; }
        else if (startsWithIgnoreCase (input, "apos;")) { input += 5; result += '\''; }
        else if (startsWithIgnoreCase (input, "lt;")) { input += 3; result += '<'; }
        else if (startsWithIgnoreCase (input, "gt;")) { input += 3; result += '>'; }
        else if (*input == '#')
        {
            int64_t charCode = 0;
            ++input;
            if (*input == 'x' || *input == 'X')
            {
                ++input;
                int numChars = 0;
                while (input[0] != ';')
                {
                    const auto c = input[0];
                    const int hexValue = (c >= '0' && c <= '9') ? (int) (c - '0')
                                       : (c >= 'a' && c <= 'f') ? (int) (c - 'a' + 10)
                                       : (c >= 'A' && c <= 'F') ? (int) (c - 'A' + 10) : -1;
                    if (hexValue < 0 || ++numChars > 8)
                    {
                        setLastError ("illegal escape sequence", true);
                        break;
                    }
                    charCode = (charCode << 4) | hexValue;
                    ++input;
                }
                if (*input != 0) ++input;   // (JUCE's steps past the end here; Kalibre's stays)
            }
            else if (input[0] >= '0' && input[0] <= '9')
            {
                int numChars = 0;
                for (;;)
                {
                    const auto firstChar = input[0];
                    if (firstChar == 0)
                    {
                        setLastError ("unexpected end of input", true);
                        return {};
                    }
                    if (firstChar == ';') break;
                    if (++numChars > 12)
                    {
                        setLastError ("illegal escape sequence", true);
                        break;
                    }
                    charCode = charCode * 10 + ((int) firstChar - '0');
                    ++input;
                }
                ++input;
            }
            else
            {
                setLastError ("illegal escape sequence", true);
                result += '&';
                return {};
            }
            // As JUCE's: the number as a character, as wide as JUCE's (32 bits); a 0 adds nothing.
            const auto c = (char32_t) (uint32_t) charCode;
            if (c != 0) text::append (result, c);
        }
        else
        {
            const auto nameStart = input;
            const auto closingSemiColon = indexOfChar (input, ';');
            if (closingSemiColon < 0)
            {
                outOfData = true;
                result += '&';
            }
            else
            {
                input += closingSemiColon + 1;
                const std::u32string name (nameStart, (size_t) closingSemiColon);
                result += expandExternalEntity (name);
                return name;
            }
        }
        return {};
    }

    void readQuotedString (String& value)
    {
        std::string result;
        const auto quote = readNextChar();
        while (! outOfData)
        {
            const auto c = readNextChar();
            if (c == quote) break;
            --input;
            if (c == '&')
            {
                readEntity (result);
            }
            else
            {
                const auto start = input;
                for (;;)
                {
                    const auto character = *input;
                    if (character == quote)
                    {
                        appendRange (result, start, input);
                        ++input;
                        value = String (std::move (result));
                        return;
                    }
                    if (character == '&')
                    {
                        appendRange (result, start, input);
                        break;
                    }
                    if (character == 0)
                    {
                        setLastError ("unmatched quotes", false);
                        outOfData = true;
                        break;
                    }
                    ++input;
                }
            }
        }
        value = String (std::move (result));
    }

    XmlElement* readNextElement (bool alsoParseSubElements)
    {
        XmlElement* node = nullptr;
        skipNextWhiteSpace();
        if (outOfData) return nullptr;
        if (*input == '<')
        {
            ++input;
            auto endOfToken = findEndOfToken (input);
            if (endOfToken == input)
            {
                skipNextWhiteSpace();
                endOfToken = findEndOfToken (input);
                if (endOfToken == input)
                {
                    setLastError ("tag name missing", false);
                    return node;
                }
            }
            node = new XmlElement (stringOf (input, endOfToken));
            input = endOfToken;
            for (;;)
            {
                skipNextWhiteSpace();
                const auto c = *input;
                if (c == '/' && input[1] == '>')
                {
                    input += 2;
                    break;
                }
                if (c == '>')
                {
                    ++input;
                    if (alsoParseSubElements)
                    {
                        if (maxElementNestingDepth <= depth)
                        {
                            setLastError ("elements nested too deeply", false);
                            outOfData = true;
                            return node;
                        }
                        ++depth;
                        readChildElements (*node);
                        --depth;
                    }
                    break;
                }
                if (isIdentifierChar (c))
                {
                    const auto attNameEnd = findEndOfToken (input);
                    if (attNameEnd != input)
                    {
                        const auto attNameStart = input;
                        input = attNameEnd;
                        skipNextWhiteSpace();
                        if (readNextChar() == '=')
                        {
                            skipNextWhiteSpace();
                            const auto nextChar = *input;
                            if (nextChar == '"' || nextChar == '\'')
                            {
                                XmlElement::Attribute a { stringOf (attNameStart, attNameEnd), {} };
                                readQuotedString (a.value);
                                node->attributes.push_back (std::move (a));   // appended, as JUCE's: twice if it's there twice
                                continue;
                            }
                        }
                        else
                        {
                            setLastError ("expected '=' after attribute", false);
                            return node;
                        }
                    }
                }
                else
                {
                    if (! outOfData) setLastError ("illegal character found", false);
                }
                break;
            }
        }
        return node;
    }

    void readChildElements (XmlElement& parent)
    {
        for (;;)
        {
            const auto preWhitespaceInput = input;
            skipNextWhiteSpace();
            if (outOfData)
            {
                setLastError ("unmatched tags", false);
                break;
            }
            if (*input == '<')
            {
                const auto c1 = input[1];
                if (c1 == '/')
                {
                    // As JUCE's: the closing tag's name isn't checked.
                    const auto closeTag = indexOfChar (input, '>');
                    if (closeTag >= 0) input += closeTag + 1;
                    break;
                }
                if (c1 == '!' && startsWith (input + 2, "[CDATA["))
                {
                    input += 9;
                    const auto inputStart = input;
                    for (;;)
                    {
                        const auto c0 = *input;
                        if (c0 == 0)
                        {
                            setLastError ("unterminated CDATA section", false);
                            outOfData = true;
                            break;
                        }
                        if (c0 == ']' && input[1] == ']' && input[2] == '>')
                        {
                            parent.addChildElement (XmlElement::createTextElement (stringOf (inputStart, input)));
                            input += 3;
                            break;
                        }
                        ++input;
                    }
                }
                else
                {
                    if (auto* n = readNextElement (true)) parent.addChildElement (n);
                    else break;
                }
            }
            else   // text
            {
                input = preWhitespaceInput;   // with the spaces before it
                std::string content;
                bool contentShouldBeUsed = false;   // JUCE's ignoreEmptyTextElements
                for (;;)
                {
                    const auto c = *input;
                    if (c == '<')
                    {
                        const auto prev = input;
                        const auto r = skipIgnoredElement (input);
                        input = r.next;
                        outOfData = r.exhausted;
                        if (outOfData)
                        {
                            setLastError ("unexpected end of stream", false);
                            return;
                        }
                        if (prev == input) break;
                        continue;
                    }
                    if (c == 0)
                    {
                        setLastError ("unmatched tags", false);
                        outOfData = true;
                        return;
                    }
                    if (c == '&')
                    {
                        std::string entity;
                        readEntity (entity);
                        if (entity.size() > 1 && entity[0] == '<')
                        {
                            // An entity whose text is markup is read as elements.
                            const auto oldInput = input;
                            const auto oldOutOfData = outOfData;
                            expansions.push_back (std::make_unique<std::u32string> (String (entity).characters()));
                            expansions.back()->push_back (0);
                            input = expansions.back()->data();
                            outOfData = false;
                            while (auto* n = readNextElement (true)) parent.addChildElement (n);
                            input = oldInput;
                            outOfData = oldOutOfData;
                        }
                        else
                        {
                            content += entity;
                            for (char32_t e : String (entity).characters())
                                if (! text::isWhitespace (e)) { contentShouldBeUsed = true; break; }
                        }
                    }
                    else
                    {
                        for (;; ++input)
                        {
                            auto nextChar = *input;
                            if (nextChar == '\r')
                            {
                                nextChar = '\n';
                                if (input[1] == '\n') continue;
                            }
                            if (nextChar == '<' || nextChar == '&') break;
                            if (nextChar == 0)
                            {
                                setLastError ("unmatched tags", false);
                                outOfData = true;
                                return;
                            }
                            text::append (content, nextChar);
                            contentShouldBeUsed = contentShouldBeUsed || ! text::isWhitespace (nextChar);
                        }
                    }
                }
                if (contentShouldBeUsed)
                    parent.addChildElement (XmlElement::createTextElement (String (std::move (content))));
            }
        }
    }
};

std::unique_ptr<XmlElement> parseXML (const String& text)
{
    return XmlReader().parse (text.characters(), false);
}

std::unique_ptr<XmlElement> parseXMLIfTagMatches (const String& text, const String& requiredTag)
{
    if (auto outer = XmlReader().parse (text.characters(), true))
        if (outer->hasTagName (requiredTag))
            return parseXML (text);
    return nullptr;
}

std::unique_ptr<XmlElement> parseXML (const File& file)
{
    std::string bytes;
    if (! file.loadFileAsData (bytes) || bytes.size() <= 2) return nullptr;
    const auto b = [&] (size_t i) { return (unsigned char) bytes[i]; };
    // UTF-16 (a mark first) read as text; otherwise the bytes, past a UTF-8 mark.
    if ((b (0) == 0xfe && b (1) == 0xff) || (b (0) == 0xff && b (1) == 0xfe))
        return parseXML (file.loadFileAsString());
    if (bytes.size() >= 3 && b (0) == 0xef && b (1) == 0xbb && b (2) == 0xbf) bytes.erase (0, 3);
    return parseXML (String (std::move (bytes)));
}

namespace xml
{
constexpr uint32_t magicXmlNumber = 0x21324356;

std::string toBinary (const XmlElement& e)
{
    std::string out (8, '\0');
    const auto put = [&] (size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) out[at + (size_t) i] = (char) ((v >> (8 * i)) & 0xff); };
    put (0, magicXmlNumber);
    e.writeTo (out, XmlElement::TextFormat().singleLine());
    out += '\0';
    put (4, (uint32_t) (out.size() - 9));
    return out;
}

std::unique_ptr<XmlElement> fromBinary (const void* data, size_t size)
{
    if (data == nullptr || size <= 8) return nullptr;
    const auto* p = static_cast<const unsigned char*> (data);
    const auto get = [&] (size_t at) { return (uint32_t) p[at] | ((uint32_t) p[at + 1] << 8) | ((uint32_t) p[at + 2] << 16) | ((uint32_t) p[at + 3] << 24); };
    if (get (0) != magicXmlNumber) return nullptr;
    const auto stringLength = (int) get (4);
    if (stringLength <= 0) return nullptr;
    const auto n = std::min ((size_t) stringLength, size - 8);
    return parseXML (String (std::string (reinterpret_cast<const char*> (p + 8), n)));
}
} // namespace xml

} // namespace kf
