/*
    kf::XmlElement and kf::parseXML - Kalibre's own XML (decision 0194, layer 5 of
    stage 3; written again for Kalibre, 0201). docs/framework/xml-json.md explains it.

    Kalibre keeps its settings, the plug-in list, a scan's results and each of
    its own devices' state as XML, and every file saved before must read and
    write the same, byte for byte: the same header, "\r\n" and two-space
    indents, attributes wrapped onto a new line past 60 characters, every
    character but plain ASCII written as "&#233;", the same numbers ("0.5",
    "1.0", "1.0e-6"). Read with tag names compared ignoring case, attributes'
    not; comments and processing instructions skipped; text between elements
    kept unless it's only spaces; "\r\n" in text read as "\n"; a closing
    tag's name not checked; an unknown entity read as its name.

    Not here: entities a document's DTD declares (no file Kalibre reads has any).

    A device's state is its XML in a small wrapper: xml::toBinary and
    xml::fromBinary read and write the same bytes as before.

    Held to the answers kept from JUCE's XML in an app test
    (Tests/App/TestOwnXml.cpp) and on its own (Tests/Framework/TestXml.cpp).
*/

#pragma once

#include "Files.h"
#include "Text.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace kf
{

// How an element is written out.
struct XmlTextFormat
{
    String dtd, customHeader, customEncoding;
    bool addDefaultHeader = true;
    int lineWrapLength = 60;
    const char* newLineChars = "\r\n";   // nullptr: all on one line

    XmlTextFormat singleLine() const;
    XmlTextFormat withoutHeader() const;
};

class XmlElement
{
public:
    explicit XmlElement (const String& tagName);
    XmlElement (const char* tagName) : XmlElement (String (tagName)) {}
    XmlElement (const XmlElement&);
    XmlElement& operator= (const XmlElement&);
    XmlElement (XmlElement&&) noexcept = default;
    XmlElement& operator= (XmlElement&&) noexcept = default;
    ~XmlElement();

    //==============================================================================
    using TextFormat = XmlTextFormat;

    String toString (const TextFormat& format = {}) const;
    void writeTo (std::string& bytes, const TextFormat& format = {}) const;
    // Whole or not at all: a hidden file swapped in, as File::replaceWithData.
    bool writeTo (const File& destination, const TextFormat& format = {}) const;

    //==============================================================================
    const String& getTagName() const noexcept { return tagName; }
    bool hasTagName (const String& possibleTagName) const;   // ignoring case
    void setTagName (const String&);
    String getNamespace() const;
    String getTagNameWithoutNamespace() const;
    bool hasTagNameIgnoringNamespace (const String&) const;

    //==============================================================================
    int getNumAttributes() const noexcept { return (int) attributes.size(); }
    const String& getAttributeName (int index) const noexcept;
    const String& getAttributeValue (int index) const noexcept;
    bool hasAttribute (const String& name) const noexcept;
    const String& getStringAttribute (const String& name) const noexcept;
    String getStringAttribute (const String& name, const String& defaultReturnValue) const;
    int getIntAttribute (const String& name, int defaultReturnValue = 0) const;
    double getDoubleAttribute (const String& name, double defaultReturnValue = 0.0) const;
    bool getBoolAttribute (const String& name, bool defaultReturnValue = false) const;
    bool compareAttribute (const String& name, const String& value, bool ignoreCase = false) const noexcept;

    void setAttribute (const String& name, const String& value);
    void setAttribute (const String& name, const char* value) { setAttribute (name, String (value)); }
    void setAttribute (const String& name, int value);
    void setAttribute (const String& name, double value);
    void removeAttribute (const String& name) noexcept;
    void removeAllAttributes() noexcept;

    //==============================================================================
    int getNumChildElements() const noexcept { return (int) children.size(); }
    XmlElement* getChildElement (int index) const noexcept;
    XmlElement* getChildByName (const String& tagName) const noexcept;
    XmlElement* getChildByAttribute (const String& name, const String& value) const noexcept;
    std::vector<XmlElement*> getChildIterator() const;
    std::vector<XmlElement*> getChildWithTagNameIterator (const String& tagName) const;

    // Takes ownership.
    void addChildElement (XmlElement*) noexcept;
    void insertChildElement (XmlElement*, int indexToInsertAt) noexcept;
    void prependChildElement (XmlElement*) noexcept;
    XmlElement* createNewChildElement (const String& tagName);
    bool replaceChildElement (XmlElement* current, XmlElement* newNode) noexcept;
    void removeChildElement (XmlElement* child, bool shouldDeleteTheChild) noexcept;
    void deleteAllChildElements() noexcept;
    void deleteAllChildElementsWithTagName (const String&) noexcept;
    bool containsChildElement (const XmlElement*) const noexcept;

    //==============================================================================
    bool isTextElement() const noexcept { return tagName.isEmpty(); }
    const String& getText() const noexcept;
    void setText (const String&);
    String getAllSubText() const;
    String getChildElementAllSubText (const String& childTagName, const String& defaultReturnValue) const;
    static XmlElement* createTextElement (const String&);
    void addTextElement (const String&);
    void deleteAllTextElements() noexcept;

    bool isEquivalentTo (const XmlElement* other, bool ignoreOrderOfAttributes) const noexcept;
    static bool isValidXmlName (const String&);

private:
    friend class XmlReader;
    friend class XmlWriter;
    struct Attribute { String name, value; };
    String tagName;
    std::vector<Attribute> attributes;
    std::vector<std::unique_ptr<XmlElement>> children;

    XmlElement() = default;   // a text element
    const Attribute* getAttribute (const String& name) const noexcept;
};

// nullptr if it isn't XML.
std::unique_ptr<XmlElement> parseXML (const String& text);
std::unique_ptr<XmlElement> parseXML (const File& file);
std::unique_ptr<XmlElement> parseXMLIfTagMatches (const String& text, const String& requiredTag);

namespace xml
{
    // A device's state: a magic number, the text's length, the XML on one line, a 0.
    std::string toBinary (const XmlElement&);
    std::unique_ptr<XmlElement> fromBinary (const void* data, size_t size);
}

} // namespace kf
