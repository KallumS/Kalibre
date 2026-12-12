/*
    kf::var and kf::ValueTree - Kalibre's own (decision 0194, layer 5 of stage 3).
    docs/framework/xml-json.md explains them.

    Three of Kalibre's devices (the JSFX player, the Lua tools and the Gfx
    tools) keep their state in a song as a JUCE ValueTree's bytes. These read
    those bytes and write them again exactly as JUCE did: each tree's type and
    properties in order, every value with its size and kind, the numbers little
    end first. A var converts as JUCE's does ("0.5" from a double, "1" from
    true, a string's number read as String reads one).

    Unlike JUCE's, a kf::ValueTree is a value: copying one copies the tree,
    and there are no listeners or undo. The devices only build a tree to save
    it and read one back.

    No JUCE. Proved against JUCE's in Tests/App/TestOwnXml.cpp.
*/

#pragma once

#include "Text.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace kf
{

class var
{
public:
    struct Undefined {};
    struct Binary { std::string bytes; };   // JUCE's MemoryBlock

    var() = default;   // void
    var (int v) : value (v) {}
    var (int64_t v) : value (v) {}
    var (bool v) : value (v) {}
    var (double v) : value (v) {}
    var (float v) : value ((double) v) {}
    var (const String& v) : value (v) {}
    var (const char* v) : value (String (v)) {}
    var (Binary v) : value (std::move (v)) {}
    var (std::vector<var> v) : value (std::move (v)) {}
    static var undefined() { var v; v.value = Undefined {}; return v; }

    bool isVoid() const noexcept { return value.index() == 0; }
    bool isUndefined() const noexcept { return std::holds_alternative<Undefined> (value); }
    bool isInt() const noexcept { return std::holds_alternative<int> (value); }
    bool isInt64() const noexcept { return std::holds_alternative<int64_t> (value); }
    bool isBool() const noexcept { return std::holds_alternative<bool> (value); }
    bool isDouble() const noexcept { return std::holds_alternative<double> (value); }
    bool isString() const noexcept { return std::holds_alternative<String> (value); }
    bool isBinaryData() const noexcept { return std::holds_alternative<Binary> (value); }
    bool isArray() const noexcept { return std::holds_alternative<std::vector<var>> (value); }

    operator int() const;
    operator int64_t() const;
    operator bool() const;
    operator double() const;
    operator float() const { return (float) (double) *this; }
    operator String() const { return toString(); }
    String toString() const;

    const std::vector<var>* getArray() const noexcept { return std::get_if<std::vector<var>> (&value); }
    const Binary* getBinaryData() const noexcept { return std::get_if<Binary> (&value); }

    // JUCE's equals (loose, across kinds) and equalsWithSameType (the same kind, then equals).
    bool equals (const var&) const;
    bool equalsWithSameType (const var&) const;

    void writeToStream (std::string& out) const;
    static var readFromStream (const unsigned char*& p, const unsigned char* end);

private:
    std::variant<std::monostate, int, int64_t, bool, double, String, Binary, std::vector<var>, Undefined> value;
};

class ValueTree
{
public:
    ValueTree() = default;   // invalid
    explicit ValueTree (const String& type);
    ValueTree (const char* type) : ValueTree (String (type)) {}

    bool isValid() const noexcept { return valid; }
    const String& getType() const noexcept { return type; }
    bool hasType (const String& t) const { return valid && type.toStdString() == t.toStdString(); }

    int getNumProperties() const noexcept { return (int) properties.size(); }
    String getPropertyName (int index) const;
    bool hasProperty (const String& name) const;
    const var& getProperty (const String& name) const;   // void if it isn't there
    var getProperty (const String& name, const var& defaultReturnValue) const;
    const var* getPropertyPointer (const String& name) const;
    ValueTree& setProperty (const String& name, const var& value, std::nullptr_t = nullptr);
    void removeProperty (const String& name, std::nullptr_t = nullptr);
    void removeAllProperties (std::nullptr_t = nullptr) { properties.clear(); }

    int getNumChildren() const noexcept { return (int) children.size(); }
    ValueTree getChild (int index) const;
    ValueTree getChildWithName (const String& type) const;   // invalid if none
    // At index (or the end, for -1 or past it), as JUCE's.
    void addChild (const ValueTree& child, int index, std::nullptr_t = nullptr);
    void appendChild (const ValueTree& child, std::nullptr_t = nullptr) { addChild (child, -1); }
    void removeChild (int index, std::nullptr_t = nullptr);
    void removeAllChildren (std::nullptr_t = nullptr) { children.clear(); }
    std::vector<ValueTree>::const_iterator begin() const noexcept { return children.begin(); }
    std::vector<ValueTree>::const_iterator end() const noexcept { return children.end(); }

    bool isEquivalentTo (const ValueTree&) const;

    void writeToStream (std::string& out) const;
    std::string toBytes() const { std::string out; writeToStream (out); return out; }
    static ValueTree readFromData (const void* data, std::size_t numBytes);

private:
    struct Property { String name; var value; };
    String type;
    bool valid = false;
    std::vector<Property> properties;
    std::vector<ValueTree> children;

    static ValueTree read (const unsigned char*& p, const unsigned char* end, int depth, bool& tooDeep);
};

} // namespace kf
