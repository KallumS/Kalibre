// kf::XmlElement and parseXML (decision 0194, layer 5; written again for Kalibre, 0201):
// an element tree, written and read by the rules in XmlElement.h and
// docs/framework/xml-json.md, so every file saved before reads and writes the same.
#include "XmlElement.h"

#include <algorithm>
#include <cstring>

namespace kf
{

namespace
{
const String& nothing()
{
    static const String empty;
    return empty;
}

// A text element keeps its text as this attribute.
const String& textName()
{
    static const String name ("text");
    return name;
}

// Attribute names are compared exactly, byte for byte.
bool sameName (const String& a, const String& b) { return a.toStdString() == b.toStdString(); }

bool inRanges (char32_t c, std::initializer_list<std::pair<char32_t, char32_t>> ranges) noexcept
{
    return std::any_of (ranges.begin(), ranges.end(), [c] (const auto& r) { return c >= r.first && c <= r.second; });
}

// XML 1.0's NameStartChar and NameChar.
bool startsAName (char32_t c) noexcept
{
    return c == ':' || c == '_'
        || inRanges (c, { { 'a', 'z' }, { 'A', 'Z' }, { 0xc0, 0xd6 }, { 0xd8, 0xf6 }, { 0xf8, 0x2ff }, { 0x370, 0x37d },
                          { 0x37f, 0x1fff }, { 0x200c, 0x200d }, { 0x2070, 0x218f }, { 0x2c00, 0x2fef },
                          { 0x3001, 0xd7ff }, { 0xf900, 0xfdcf }, { 0xfdf0, 0xfffd }, { 0x10000, 0xeffff } });
}

bool continuesAName (char32_t c) noexcept
{
    return startsAName (c) || c == '-' || c == '.' || c == 0xb7 || inRanges (c, { { '0', '9' }, { 0x300, 0x36f }, { 0x203f, 0x2040 } });
}
} // namespace

//==============================================================================
// Writing

// Only letters, digits, the space and a few signs go out as they are; the five XML
// signs as their entities; everything else as its number ("&#233;"). Line ends stay
// as they are in text, as numbers in an attribute's value.
class XmlWriter
{
public:
    XmlWriter (std::string& o, const char* nl, int wrap) : out (o), newLine (nl), wrapAfter (wrap) {}

    void element (const XmlElement& e, size_t indent)
    {
        if (e.isTextElement())
        {
            escaped (e.getText(), false);
            return;
        }
        out += '<';
        out += e.tagName.toStdString();
        attributes (e, indent);
        if (e.children.empty())
        {
            out += "/>";
            return;
        }
        out += '>';
        // Each element on a line of its own, one step in, unless text came just before it.
        bool afterText = false;
        for (const auto& child : e.children)
        {
            if (child->isTextElement())
            {
                escaped (child->getText(), false);
                afterText = true;
                continue;
            }
            if (! afterText) lineAt (indent + 2);
            element (*child, indent + 2);
            afterText = false;
        }
        if (! afterText) lineAt (indent);
        out += "</";
        out += e.tagName.toStdString();
        out += '>';
    }

private:
    std::string& out;
    const char* newLine;   // nullptr: all on one line
    int wrapAfter;

    void lineAt (size_t indent)
    {
        if (newLine == nullptr) return;
        out += newLine;
        out.append (indent, ' ');
    }

    // Each ` name="value"`; once a line's attributes pass the wrap length, the next starts
    // a new line under the first.
    void attributes (const XmlElement& e, size_t indent)
    {
        int lineLength = 0;
        for (const auto& a : e.attributes)
        {
            if (lineLength > wrapAfter && newLine != nullptr)
            {
                lineAt (indent + (size_t) e.tagName.length() + 1);
                lineLength = 0;
            }
            const auto before = out.size();
            out += ' ';
            out += a.name.toStdString();
            out += "=\"";
            escaped (a.value, true);
            out += '"';
            lineLength += (int) (out.size() - before);
        }
    }

    static bool asItIs (char32_t c) noexcept
    {
        return c < 128
            && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                || std::strchr (" .,;:-()_+=?!$#@[]/|*%~{}'\\", (int) c) != nullptr);
    }

    void escaped (const String& words, bool lineEndsAsNumbers)
    {
        for (const char32_t c : words.characters())
        {
            if (c == 0) return;
            if (asItIs (c))
                out += (char) c;
            else if (c == '&') out += "&amp;";
            else if (c == '"') out += "&quot;";
            else if (c == '>') out += "&gt;";
            else if (c == '<') out += "&lt;";
            else if ((c == '\n' || c == '\r') && ! lineEndsAsNumbers) out += (char) c;
            else out += "&#" + std::to_string ((int) c) + ";";
        }
    }
};

XmlTextFormat XmlTextFormat::singleLine() const
{
    auto format = *this;
    format.newLineChars = nullptr;
    return format;
}

XmlTextFormat XmlTextFormat::withoutHeader() const
{
    auto format = *this;
    format.addDefaultHeader = false;
    return format;
}

// The header (its own, or <?xml ...?>) and a blank line, the DTD on its line, the
// element and a line end; on one line, a space after each instead.
void XmlElement::writeTo (std::string& out, const TextFormat& format) const
{
    const char* const newLine = format.newLineChars;
    const auto endOf = [&] (int lines)
    {
        if (newLine == nullptr) out += ' ';
        else
            for (int i = 0; i < lines; ++i) out += newLine;
    };
    if (format.customHeader.isNotEmpty())
    {
        out += format.customHeader.toStdString();
        endOf (2);
    }
    else if (format.addDefaultHeader)
    {
        const auto encoding = format.customEncoding.isNotEmpty() ? format.customEncoding.toStdString() : std::string ("UTF-8");
        out += "<?xml version=\"1.0\" encoding=\"" + encoding + "\"?>";
        endOf (2);
    }
    if (format.dtd.isNotEmpty())
    {
        out += format.dtd.toStdString();
        endOf (1);
    }
    XmlWriter (out, newLine, format.lineWrapLength).element (*this, 0);
    if (newLine != nullptr) out += newLine;
}

String XmlElement::toString (const TextFormat& format) const
{
    std::string out;
    out.reserve (2048);
    writeTo (out, format);
    return String (std::move (out));
}

bool XmlElement::writeTo (const File& destination, const TextFormat& format) const
{
    std::string out;
    writeTo (out, format);
    return destination.replaceWithData (out.data(), out.size());
}

//==============================================================================
// The element

XmlElement::XmlElement (const String& tag) : tagName (tag) {}

XmlElement::XmlElement (const XmlElement& other) : tagName (other.tagName), attributes (other.attributes)
{
    children.reserve (other.children.size());
    for (const auto& child : other.children) children.push_back (std::make_unique<XmlElement> (*child));
}

XmlElement& XmlElement::operator= (const XmlElement& other)
{
    if (this != &other) *this = XmlElement (other);
    return *this;
}

XmlElement::~XmlElement() = default;

bool XmlElement::hasTagName (const String& possible) const { return tagName.equalsIgnoreCase (possible); }
void XmlElement::setTagName (const String& tag) { tagName = tag; }
String XmlElement::getNamespace() const { return tagName.upToFirstOccurrenceOf (":", false, false); }
String XmlElement::getTagNameWithoutNamespace() const { return tagName.fromLastOccurrenceOf (":", false, false); }
bool XmlElement::hasTagNameIgnoringNamespace (const String& tag) const { return hasTagName (tag) || getTagNameWithoutNamespace() == tag; }

//==============================================================================
// Attributes

const XmlElement::Attribute* XmlElement::getAttribute (const String& name) const noexcept
{
    const auto found = std::find_if (attributes.begin(), attributes.end(), [&name] (const Attribute& a) { return sameName (a.name, name); });
    return found == attributes.end() ? nullptr : &*found;
}

const String& XmlElement::getAttributeName (int index) const noexcept
{
    return index >= 0 && index < getNumAttributes() ? attributes[(size_t) index].name : nothing();
}

const String& XmlElement::getAttributeValue (int index) const noexcept
{
    return index >= 0 && index < getNumAttributes() ? attributes[(size_t) index].value : nothing();
}

bool XmlElement::hasAttribute (const String& name) const noexcept { return getAttribute (name) != nullptr; }

const String& XmlElement::getStringAttribute (const String& name) const noexcept
{
    const auto* a = getAttribute (name);
    return a != nullptr ? a->value : nothing();
}

String XmlElement::getStringAttribute (const String& name, const String& otherwise) const
{
    const auto* a = getAttribute (name);
    return a != nullptr ? a->value : otherwise;
}

int XmlElement::getIntAttribute (const String& name, int otherwise) const
{
    const auto* a = getAttribute (name);
    return a != nullptr ? a->value.getIntValue() : otherwise;
}

double XmlElement::getDoubleAttribute (const String& name, double otherwise) const
{
    const auto* a = getAttribute (name);
    return a != nullptr ? a->value.getDoubleValue() : otherwise;
}

// True when its first character but spaces is 1, t, y, T or Y.
bool XmlElement::getBoolAttribute (const String& name, bool otherwise) const
{
    const auto* a = getAttribute (name);
    if (a == nullptr) return otherwise;
    const auto chars = a->value.characters();
    const auto first = std::find_if_not (chars.begin(), chars.end(), text::isWhitespace);
    if (first == chars.end()) return false;
    const auto c = *first;
    return c == '1' || c == 't' || c == 'y' || c == 'T' || c == 'Y';
}

bool XmlElement::compareAttribute (const String& name, const String& value, bool ignoreCase) const noexcept
{
    const auto* a = getAttribute (name);
    if (a == nullptr) return false;
    return ignoreCase ? a->value.equalsIgnoreCase (value) : a->value == value;
}

void XmlElement::setAttribute (const String& name, const String& value)
{
    if (auto* a = const_cast<Attribute*> (getAttribute (name))) a->value = value;
    else attributes.push_back ({ name, value });
}

void XmlElement::setAttribute (const String& name, int value) { setAttribute (name, String (value)); }
void XmlElement::setAttribute (const String& name, double value) { setAttribute (name, text::serialiseDouble (value)); }

void XmlElement::removeAttribute (const String& name) noexcept
{
    if (const auto* a = getAttribute (name)) attributes.erase (attributes.begin() + (a - attributes.data()));
}

void XmlElement::removeAllAttributes() noexcept { attributes.clear(); }

//==============================================================================
// Children

XmlElement* XmlElement::getChildElement (int index) const noexcept
{
    return index >= 0 && index < getNumChildElements() ? children[(size_t) index].get() : nullptr;
}

XmlElement* XmlElement::getChildByName (const String& name) const noexcept
{
    for (const auto& child : children)
        if (child->hasTagName (name)) return child.get();
    return nullptr;
}

XmlElement* XmlElement::getChildByAttribute (const String& name, const String& value) const noexcept
{
    for (const auto& child : children)
        if (child->compareAttribute (name, value)) return child.get();
    return nullptr;
}

std::vector<XmlElement*> XmlElement::getChildIterator() const
{
    std::vector<XmlElement*> all;
    all.reserve (children.size());
    for (const auto& child : children) all.push_back (child.get());
    return all;
}

std::vector<XmlElement*> XmlElement::getChildWithTagNameIterator (const String& name) const
{
    std::vector<XmlElement*> named;
    for (const auto& child : children)
        if (child->hasTagName (name)) named.push_back (child.get());
    return named;
}

void XmlElement::addChildElement (XmlElement* e) noexcept { insertChildElement (e, -1); }
void XmlElement::prependChildElement (XmlElement* e) noexcept { insertChildElement (e, 0); }

// At the index; past the end or below 0, at the end.
void XmlElement::insertChildElement (XmlElement* e, int index) noexcept
{
    if (e == nullptr) return;
    const auto at = index >= 0 && index <= getNumChildElements() ? children.begin() + index : children.end();
    children.emplace (at, e);
}

XmlElement* XmlElement::createNewChildElement (const String& name)
{
    auto* e = new XmlElement (name);
    addChildElement (e);
    return e;
}

namespace
{
template <typename Children>
auto findChild (Children& children, const XmlElement* child)
{
    return std::find_if (children.begin(), children.end(), [child] (const auto& c) { return c.get() == child; });
}
} // namespace

// The new one in the old one's place, the old one deleted.
bool XmlElement::replaceChildElement (XmlElement* current, XmlElement* newNode) noexcept
{
    if (newNode == nullptr) return false;
    const auto found = findChild (children, current);
    if (found == children.end()) return false;
    if (current != newNode) found->reset (newNode);
    return true;
}

void XmlElement::removeChildElement (XmlElement* child, bool shouldDeleteTheChild) noexcept
{
    const auto found = findChild (children, child);
    if (found == children.end()) return;
    if (! shouldDeleteTheChild) (void) found->release();
    children.erase (found);
}

void XmlElement::deleteAllChildElements() noexcept { children.clear(); }

void XmlElement::deleteAllChildElementsWithTagName (const String& name) noexcept
{
    std::erase_if (children, [&name] (const auto& c) { return c->hasTagName (name); });
}

bool XmlElement::containsChildElement (const XmlElement* e) const noexcept { return findChild (children, e) != children.end(); }

//==============================================================================
// Text

const String& XmlElement::getText() const noexcept { return getStringAttribute (textName()); }

void XmlElement::setText (const String& words)
{
    if (isTextElement()) setAttribute (textName(), words);
}

// A text element's text, or every text inside, in order.
String XmlElement::getAllSubText() const
{
    if (isTextElement()) return getText();
    std::string all;
    for (const auto& child : children) all += child->getAllSubText().toStdString();
    return String (std::move (all));
}

String XmlElement::getChildElementAllSubText (const String& name, const String& otherwise) const
{
    const auto* child = getChildByName (name);
    return child != nullptr ? child->getAllSubText() : otherwise;
}

XmlElement* XmlElement::createTextElement (const String& words)
{
    auto* e = new XmlElement();
    e->setAttribute (textName(), words);
    return e;
}

void XmlElement::addTextElement (const String& words) { addChildElement (createTextElement (words)); }

void XmlElement::deleteAllTextElements() noexcept
{
    std::erase_if (children, [] (const auto& c) { return c->isTextElement(); });
}

// The same tag (exactly), attributes (in order, or as many and each found) and children.
bool XmlElement::isEquivalentTo (const XmlElement* other, bool ignoreOrderOfAttributes) const noexcept
{
    if (this == other) return true;
    if (other == nullptr || ! sameName (tagName, other->tagName)) return false;
    if (attributes.size() != other->attributes.size()) return false;
    for (size_t i = 0; i < attributes.size(); ++i)
    {
        const auto& a = attributes[i];
        const bool matches = ignoreOrderOfAttributes ? other->compareAttribute (a.name, a.value)
                                                     : sameName (a.name, other->attributes[i].name) && a.value == other->attributes[i].value;
        if (! matches) return false;
    }
    if (children.size() != other->children.size()) return false;
    for (size_t i = 0; i < children.size(); ++i)
        if (! children[i]->isEquivalentTo (other->children[i].get(), ignoreOrderOfAttributes)) return false;
    return true;
}

bool XmlElement::isValidXmlName (const String& name)
{
    const auto chars = name.characters();
    return ! chars.empty() && startsAName (chars.front()) && std::all_of (chars.begin() + 1, chars.end(), continuesAName);
}

//==============================================================================
// Reading
//
// Over the text's characters with a 0 at the end, which reading stops at. An error
// that spoils the document ("failed") gives no element at all; small ones (an entity
// it doesn't know, a bad character number) are read past.

class XmlReader
{
public:
    std::unique_ptr<XmlElement> read (std::u32string text, bool withChildren)
    {
        chars = std::move (text);
        chars.push_back (0);
        at = chars.data();
        if (chars.front() == 0) return nullptr;
        skipSpacesAndComments();   // <?xml ...?> among them
        if (! skipDoctype()) return nullptr;
        std::unique_ptr<XmlElement> element (nextElement (withChildren));
        return failed ? nullptr : std::move (element);
    }

private:
    std::u32string chars;
    const char32_t* at = nullptr;
    bool outOfText = false;   // the end was reached, or a comment or entity didn't end
    bool failed = false;
    int depth = 0;

    static constexpr int deepest = 256;

    void fail() { failed = true; }

    //==========================================================================
    static bool isNameChar (char32_t c) noexcept
    {
        if (c < 128) return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ':' || c == '.';
        return c >= 160 && text::isLetterOrDigit (c);
    }

    static const char32_t* endOfName (const char32_t* p) noexcept
    {
        while (isNameChar (*p)) ++p;
        return p;
    }

    // Where `word` (ASCII) is first found from p, or nullptr.
    static const char32_t* find (const char32_t* p, const char* word) noexcept
    {
        for (; *p != 0; ++p)
            if (startsWith (p, word)) return p;
        return nullptr;
    }

    static const char32_t* find (const char32_t* p, char32_t c) noexcept
    {
        for (; *p != 0; ++p)
            if (*p == c) return p;
        return nullptr;
    }

    static const char32_t* endOfText (const char32_t* p) noexcept
    {
        while (*p != 0) ++p;
        return p;
    }

    static bool startsWith (const char32_t* p, const char* word) noexcept
    {
        for (; *word != 0; ++word, ++p)
            if (*p != (char32_t) (unsigned char) *word) return false;
        return true;
    }

    static bool startsWithIgnoringCase (const char32_t* p, const char* word) noexcept
    {
        for (; *word != 0; ++word, ++p)
        {
            const auto w = (char32_t) (unsigned char) *word;
            if (*p != w && text::toUpper (*p) != text::toUpper (w)) return false;
        }
        return true;
    }

    static String wordsBetween (const char32_t* from, const char32_t* to)
    {
        std::string utf8;
        for (auto p = from; p < to; ++p) text::append (utf8, *p);
        return String (std::move (utf8));
    }

    char32_t take() noexcept
    {
        const auto c = *at;
        if (c == 0) outOfText = true;
        else ++at;
        return c;
    }

    //==========================================================================
    // A comment or a <? ?> at p: where it ends, and whether the text ended first.
    struct Skip { const char32_t* to; bool ranOut; };

    static Skip pastIgnored (const char32_t* p)
    {
        const auto pastClose = [] (const char32_t* from, const char* close, size_t length) -> Skip
        {
            if (const auto* found = find (from, close)) return { found + length, false };
            return { endOfText (from), true };
        };
        if (p[1] == '!' && p[2] == '-' && p[3] == '-') return pastClose (p + 4, "-->", 3);
        if (p[1] == '?') return pastClose (p + 2, "?>", 2);
        return { p, false };
    }

    // Past a comment or <? ?> here, if there's one: whether it moved, and the text is left.
    bool skippedIgnored()
    {
        const auto before = at;
        const auto skip = pastIgnored (at);
        at = skip.to;
        outOfText = skip.ranOut;
        return ! outOfText && at != before;
    }

    void skipSpacesAndComments()
    {
        for (;;)
        {
            while (*at != 0 && text::isWhitespace (*at)) ++at;
            if (*at == 0)
            {
                outOfText = true;
                return;
            }
            if (*at != '<' || ! skippedIgnored()) return;
        }
    }

    // A <!DOCTYPE ...> skipped whole, its own <...> inside counted; false if it doesn't end.
    bool skipDoctype()
    {
        if (! startsWith (at, "<!DOCTYPE")) return true;
        at += 9;
        for (int open = 1; open > 0;)
        {
            const auto c = take();
            if (outOfText) return false;
            open += c == '<' ? 1 : c == '>' ? -1 : 0;
        }
        return true;
    }

    //==========================================================================
    // At '&': the five named, a number ("&#233;", "&#xe9;"), or any other name read as
    // its name (no DTD's entities: no file Kalibre reads has them).
    void entity (std::string& into)
    {
        ++at;
        constexpr std::pair<const char*, char> named[] = { { "amp;", '&' }, { "quot;", '"' }, { "apos;", '\'' }, { "lt;", '<' }, { "gt;", '>' } };
        for (const auto& [word, c] : named)
            if (startsWithIgnoringCase (at, word))
            {
                at += std::strlen (word);
                into += c;
                return;
            }
        if (*at == '#')
        {
            ++at;
            characterNumber (into);
            return;
        }
        const auto* const semicolon = find (at, U';');
        if (semicolon == nullptr)
        {
            outOfText = true;
            into += '&';
            return;
        }
        const auto* const name = at;
        at = semicolon + 1;
        if (! failed) into += wordsBetween (name, semicolon).toStdString();
    }

    static int hexValue (char32_t c) noexcept
    {
        if (c >= '0' && c <= '9') return (int) (c - '0');
        if (c >= 'a' && c <= 'f') return (int) (c - 'a') + 10;
        if (c >= 'A' && c <= 'F') return (int) (c - 'A') + 10;
        return -1;
    }

    // After "&#". Hex up to 8 digits; decimal up to 12 characters (each taken as a digit,
    // whatever it is); the character after them skipped (the ';', or the one that stopped
    // them). A 0 adds nothing.
    void characterNumber (std::string& into)
    {
        int64_t code = 0;
        if (*at == 'x' || *at == 'X')
        {
            ++at;
            for (int count = 0; *at != ';'; ++at)
            {
                const int digit = hexValue (*at);
                if (digit < 0 || ++count > 8) break;
                code = code << 4 | digit;
            }
            if (*at != 0) ++at;
        }
        else if (*at >= '0' && *at <= '9')
        {
            for (int count = 0; *at != ';'; ++at)
            {
                if (*at == 0) return;   // the text ended: nothing added
                if (++count > 12) break;
                code = code * 10 + ((int) *at - '0');
            }
            ++at;
        }
        else
        {
            into += '&';
            return;
        }
        if (const auto c = (char32_t) (uint32_t) code; c != 0) text::append (into, c);
    }

    //==========================================================================
    // At a quote: the value to the same quote, entities read.
    String quoted()
    {
        std::string value;
        const auto quote = take();
        while (! outOfText)
        {
            const auto c = take();
            if (c == quote) break;
            --at;   // (after the end, back onto the last character)
            if (c == '&')
            {
                entity (value);
                continue;
            }
            const auto* const start = at;
            for (;; ++at)
            {
                if (*at == quote)
                {
                    value += wordsBetween (start, at).toStdString();
                    ++at;
                    return String (std::move (value));
                }
                if (*at == '&')
                {
                    value += wordsBetween (start, at).toStdString();
                    break;
                }
                if (*at == 0)
                {
                    fail();   // the quotes don't match
                    outOfText = true;
                    break;
                }
            }
        }
        return String (std::move (value));
    }

    //==========================================================================
    // An element at '<': its tag, its attributes, and (if asked) what's inside. Nothing
    // if there's no '<' here; what was read so far if it goes wrong.
    XmlElement* nextElement (bool withChildren)
    {
        skipSpacesAndComments();
        if (outOfText || *at != '<') return nullptr;
        ++at;
        if (endOfName (at) == at) skipSpacesAndComments();   // "< tag>" allowed
        const auto* const nameEnd = endOfName (at);
        if (nameEnd == at)
        {
            fail();   // no tag name
            return nullptr;
        }
        auto* element = new XmlElement (wordsBetween (at, nameEnd));
        at = nameEnd;
        for (;;)
        {
            skipSpacesAndComments();
            if (at[0] == '/' && at[1] == '>')
            {
                at += 2;
                return element;
            }
            if (*at == '>')
            {
                ++at;
                if (withChildren)
                {
                    if (depth >= deepest)
                    {
                        fail();
                        outOfText = true;
                        return element;
                    }
                    ++depth;
                    readChildren (*element);
                    --depth;
                }
                return element;
            }
            if (! isNameChar (*at))
            {
                if (! outOfText) fail();   // a character that can't be here
                return element;
            }
            const auto* const name = at;
            at = endOfName (at);
            const auto* const nameStop = at;
            skipSpacesAndComments();
            if (take() != '=')
            {
                fail();   // no '=' after the attribute's name
                return element;
            }
            skipSpacesAndComments();
            if (*at != '"' && *at != '\'') return element;   // no value: the element ends here
            XmlElement::Attribute attribute { wordsBetween (name, nameStop), {} };
            attribute.value = quoted();
            element->attributes.push_back (std::move (attribute));   // a name given twice is kept twice
        }
    }

    // Inside an element, to its closing tag (whose name isn't checked).
    void readChildren (XmlElement& parent)
    {
        for (;;)
        {
            const auto* const beforeSpaces = at;
            skipSpacesAndComments();
            if (outOfText)
            {
                fail();   // no closing tag
                return;
            }
            if (*at != '<')
            {
                at = beforeSpaces;   // the text with the spaces before it
                if (! readText (parent)) return;
                continue;
            }
            if (at[1] == '/')
            {
                if (const auto* close = find (at, U'>')) at = close + 1;
                return;
            }
            if (at[1] == '!' && startsWith (at + 2, "[CDATA["))
            {
                readCData (parent);
                continue;
            }
            auto* child = nextElement (true);
            if (child == nullptr) return;
            parent.addChildElement (child);
        }
    }

    void readCData (XmlElement& parent)
    {
        at += 9;
        const auto* const start = at;
        for (; *at != 0; ++at)
            if (at[0] == ']' && at[1] == ']' && at[2] == '>')
            {
                parent.addChildElement (XmlElement::createTextElement (wordsBetween (start, at)));
                at += 3;
                return;
            }
        fail();   // the CDATA doesn't end
        outOfText = true;
    }

    // Text to the next element, comments left out, entities read, "\r\n" and "\r" as
    // "\n"; kept unless it's only spaces. False if the text ended.
    bool readText (XmlElement& parent)
    {
        std::string words;
        bool worthKeeping = false;
        const auto keep = [&] (char32_t c)
        {
            text::append (words, c);
            worthKeeping = worthKeeping || ! text::isWhitespace (c);
        };
        for (;;)
        {
            if (*at == '<')
            {
                const auto* const before = at;
                const auto skip = pastIgnored (at);
                at = skip.to;
                outOfText = skip.ranOut;
                if (outOfText)
                {
                    fail();
                    return false;
                }
                if (at == before) break;
                continue;
            }
            if (*at == 0)
            {
                fail();
                outOfText = true;
                return false;
            }
            if (*at == '&')
            {
                std::string read;
                entity (read);
                if (read.size() > 1 && read[0] == '<')
                {
                    elementsIn (read, parent);
                    continue;
                }
                words += read;   // as its bytes
                const auto chars = String (read).characters();
                worthKeeping = worthKeeping || ! std::all_of (chars.begin(), chars.end(), text::isWhitespace);
                continue;
            }
            for (;; ++at)
            {
                auto c = *at;
                if (c == '\r')
                {
                    if (at[1] == '\n') continue;
                    c = '\n';
                }
                if (c == '<' || c == '&') break;
                if (c == 0)
                {
                    fail();
                    outOfText = true;
                    return false;
                }
                keep (c);
            }
        }
        if (worthKeeping) parent.addChildElement (XmlElement::createTextElement (String (std::move (words))));
        return true;
    }

    // An entity whose text is markup, read as elements.
    void elementsIn (const std::string& markup, XmlElement& parent)
    {
        auto inner = String (markup).characters();
        inner.push_back (0);
        const auto* const resumeAt = at;
        const bool wasOutOfText = outOfText;
        at = inner.data();
        outOfText = false;
        while (auto* child = nextElement (true)) parent.addChildElement (child);
        at = resumeAt;
        outOfText = wasOutOfText;
    }
};

std::unique_ptr<XmlElement> parseXML (const String& text) { return XmlReader().read (text.characters(), true); }

std::unique_ptr<XmlElement> parseXMLIfTagMatches (const String& text, const String& requiredTag)
{
    const auto outer = XmlReader().read (text.characters(), false);
    return outer != nullptr && outer->hasTagName (requiredTag) ? parseXML (text) : nullptr;
}

// UTF-16 (with its mark) read as text; otherwise the bytes as UTF-8, past a mark if there is one.
std::unique_ptr<XmlElement> parseXML (const File& file)
{
    std::string bytes;
    if (! file.loadFileAsData (bytes) || bytes.size() <= 2) return nullptr;
    const auto starts = [&bytes] (std::initializer_list<unsigned char> mark)
    {
        return bytes.size() >= mark.size() && std::equal (mark.begin(), mark.end(), bytes.begin(), [] (unsigned char m, char b) { return m == (unsigned char) b; });
    };
    if (starts ({ 0xfe, 0xff }) || starts ({ 0xff, 0xfe })) return parseXML (file.loadFileAsString());
    if (starts ({ 0xef, 0xbb, 0xbf })) bytes.erase (0, 3);
    return parseXML (String (std::move (bytes)));
}

//==============================================================================
// A device's state: 0x21324356 and the text's length, each 4 bytes low first, then the
// XML on one line and a 0.

namespace xml
{
namespace
{
constexpr uint32_t stateMark = 0x21324356;

void putWord (std::string& bytes, size_t at, uint32_t v)
{
    for (size_t i = 0; i < 4; ++i) bytes[at + i] = (char) (v >> (8 * i) & 0xff);
}

uint32_t wordAt (const unsigned char* p) { return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; }
} // namespace

std::string toBinary (const XmlElement& e)
{
    std::string bytes (8, '\0');
    e.writeTo (bytes, XmlElement::TextFormat().singleLine());
    bytes += '\0';
    putWord (bytes, 0, stateMark);
    putWord (bytes, 4, (uint32_t) (bytes.size() - 9));
    return bytes;
}

std::unique_ptr<XmlElement> fromBinary (const void* data, size_t size)
{
    if (data == nullptr || size <= 8) return nullptr;
    const auto* bytes = static_cast<const unsigned char*> (data);
    if (wordAt (bytes) != stateMark) return nullptr;
    const auto length = (int) wordAt (bytes + 4);
    if (length <= 0) return nullptr;
    return parseXML (String (std::string (reinterpret_cast<const char*> (bytes + 8), std::min ((size_t) length, size - 8))));
}
} // namespace xml

} // namespace kf
