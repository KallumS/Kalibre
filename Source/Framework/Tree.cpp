// kf::var and kf::ValueTree (decision 0194, layer 5): JUCE's binary ValueTree, byte for byte.
// docs/framework/xml-json.md.
#include "Tree.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace kf
{

namespace
{
enum Marker : unsigned char
{
    markerInt = 1, markerBoolTrue = 2, markerBoolFalse = 3, markerDouble = 4,
    markerString = 5, markerInt64 = 6, markerArray = 7, markerBinary = 8, markerUndefined = 9
};

constexpr int maxNestingDepth = 256;   // ValueTreeStreamLimits and VariantStreamLimits

// OutputStream's little-endian numbers and compressed ints.
void writeLE (std::string& out, uint64_t v, int bytes)
{
    for (int i = 0; i < bytes; ++i) out += (char) ((v >> (8 * i)) & 0xff);
}

void writeCompressedInt (std::string& out, int value)
{
    auto un = value < 0 ? (unsigned int) -value : (unsigned int) value;
    unsigned char data[5];
    int num = 0;
    while (un > 0)
    {
        data[++num] = (unsigned char) un;
        un >>= 8;
    }
    data[0] = (unsigned char) num;
    if (value < 0) data[0] |= 0x80;
    out.append (reinterpret_cast<const char*> (data), (size_t) num + 1);
}

void writeString (std::string& out, const String& s)
{
    const auto& b = s.toStdString();
    out.append (b.data(), ::strnlen (b.data(), b.size()));   // up to a 0, as JUCE's strings end there
    out += '\0';
}

// InputStream's readers over memory: past the end reads as 0s, as JUCE's.
struct Reader
{
    const unsigned char*& p;
    const unsigned char* end;

    size_t read (void* dest, size_t n)
    {
        const auto num = std::min (n, (size_t) (end - p));
        std::memcpy (dest, p, num);
        p += num;
        return num;
    }
    char readByte() { char c = 0; read (&c, 1); return c; }
    int readInt()
    {
        unsigned char b[4];
        if (read (b, 4) != 4) return 0;
        return (int) ((uint32_t) b[0] | ((uint32_t) b[1] << 8) | ((uint32_t) b[2] << 16) | ((uint32_t) b[3] << 24));
    }
    int64_t readInt64()
    {
        unsigned char b[8];
        if (read (b, 8) != 8) return 0;
        uint64_t v = 0;
        for (int i = 7; i >= 0; --i) v = (v << 8) | b[i];
        return (int64_t) v;
    }
    int readCompressedInt()
    {
        const auto sizeByte = (unsigned char) readByte();
        if (sizeByte == 0) return 0;
        const int numBytes = sizeByte & 0x7f;
        if (numBytes > 4) return 0;
        unsigned char b[4] = {};
        if ((int) read (b, (size_t) numBytes) != numBytes) return 0;
        const auto num = (int) ((uint32_t) b[0] | ((uint32_t) b[1] << 8) | ((uint32_t) b[2] << 16) | ((uint32_t) b[3] << 24));
        return (sizeByte >> 7) ? -num : num;
    }
    String readString()
    {
        std::string s;
        for (;;)
        {
            const auto c = readByte();
            if (c == 0) return String (std::move (s));
            s += c;
        }
    }
    std::string readBytes (int n)
    {
        if (n <= 0) return {};
        std::string s ((size_t) n, '\0');
        s.resize (read (s.data(), (size_t) n));
        return s;
    }
    void skip (int n) { if (n > 0) p += std::min ((size_t) n, (size_t) (end - p)); }
};

String upToNul (std::string s)
{
    s.resize (::strnlen (s.data(), s.size()));
    return String (std::move (s));
}

var readVar (Reader& in, int arrayDepth)
{
    const int numBytes = in.readCompressedInt();
    if (numBytes > 0)
    {
        switch ((unsigned char) in.readByte())
        {
            case markerInt: return var (in.readInt());
            case markerInt64: return var (in.readInt64());
            case markerBoolTrue: return var (true);
            case markerBoolFalse: return var (false);
            case markerDouble:
            {
                const auto bits = in.readInt64();
                double d;
                std::memcpy (&d, &bits, 8);
                return var (d);
            }
            case markerString: return var (upToNul (in.readBytes (numBytes - 1)));
            case markerBinary: return var (var::Binary { in.readBytes (numBytes - 1) });
            case markerArray:
            {
                if (maxNestingDepth <= arrayDepth)
                {
                    in.skip (numBytes - 1);
                    break;
                }
                std::vector<var> items;
                for (int i = in.readCompressedInt(); --i >= 0;)
                    items.push_back (readVar (in, arrayDepth + 1));
                return var (std::move (items));
            }
            default:
                in.skip (numBytes - 1);
                break;
        }
    }
    return {};
}
} // namespace

//==============================================================================
var::operator int() const
{
    if (auto* v = std::get_if<int> (&value)) return *v;
    if (auto* v = std::get_if<int64_t> (&value)) return (int) *v;
    if (auto* v = std::get_if<bool> (&value)) return *v ? 1 : 0;
    if (auto* v = std::get_if<double> (&value)) return (int) *v;
    if (auto* v = std::get_if<String> (&value)) return v->getIntValue();
    return 0;
}

var::operator int64_t() const
{
    if (auto* v = std::get_if<int> (&value)) return *v;
    if (auto* v = std::get_if<int64_t> (&value)) return *v;
    if (auto* v = std::get_if<bool> (&value)) return *v ? 1 : 0;
    if (auto* v = std::get_if<double> (&value)) return (int64_t) *v;
    if (auto* v = std::get_if<String> (&value)) return (int64_t) v->getLargeIntValue();
    return 0;
}

var::operator double() const
{
    if (auto* v = std::get_if<int> (&value)) return (double) *v;
    if (auto* v = std::get_if<int64_t> (&value)) return (double) *v;
    if (auto* v = std::get_if<bool> (&value)) return *v ? 1.0 : 0.0;
    if (auto* v = std::get_if<double> (&value)) return *v;
    if (auto* v = std::get_if<String> (&value)) return v->getDoubleValue();
    return 0.0;
}

var::operator bool() const
{
    if (auto* v = std::get_if<int> (&value)) return *v != 0;
    if (auto* v = std::get_if<int64_t> (&value)) return *v != 0;
    if (auto* v = std::get_if<bool> (&value)) return *v;
    if (auto* v = std::get_if<double> (&value)) return *v != 0.0;
    if (auto* v = std::get_if<String> (&value))
        return v->getIntValue() != 0 || v->trim().equalsIgnoreCase ("true") || v->trim().equalsIgnoreCase ("yes");
    return isArray();   // as JUCE's: an array is an object there, so true; a block and nothing are false
}

String var::toString() const
{
    if (auto* v = std::get_if<int> (&value)) return String (*v);
    if (auto* v = std::get_if<int64_t> (&value)) return String ((long long) *v);
    if (auto* v = std::get_if<bool> (&value)) return String (*v ? "1" : "0");
    if (auto* v = std::get_if<double> (&value)) return text::serialiseDouble (*v);
    if (auto* v = std::get_if<String> (&value)) return *v;
    if (isUndefined()) return String ("undefined");
    if (isArray()) return String ("[Array]");
    return {};   // void; binary (JUCE's gives its own base-64 form, which nothing in Kalibre reads)
}

// JUCE's var::equals: loose, across kinds (1 and 1.0 and "1" are equal; doubles within epsilon).
bool var::equals (const var& other) const
{
    const auto otherIsDouble = other.isDouble(), otherIsInt64 = other.isInt64(), otherIsString = other.isString();
    if (isVoid() || isUndefined()) return other.isVoid() || other.isUndefined();
    if (auto* v = std::get_if<int> (&value))
    {
        if (otherIsDouble || otherIsInt64 || otherIsString) return other.equals (*this);
        return (int) other == *v;
    }
    if (auto* v = std::get_if<int64_t> (&value))
    {
        if (otherIsDouble || otherIsString) return other.equals (*this);
        return (int64_t) other == *v;
    }
    if (auto* v = std::get_if<double> (&value)) return std::abs ((double) other - *v) < std::numeric_limits<double>::epsilon();
    if (auto* v = std::get_if<bool> (&value)) return (bool) other == *v;
    if (auto* v = std::get_if<String> (&value)) return other.toString().toStdString() == v->toStdString();
    if (auto* a = getArray())
    {
        auto* b = other.getArray();
        if (b == nullptr || a->size() != b->size()) return false;
        for (size_t i = 0; i < a->size(); ++i)
            if (! (*a)[i].equals ((*b)[i])) return false;
        return true;
    }
    if (auto* a = getBinaryData())
    {
        auto* b = other.getBinaryData();
        return b != nullptr && a->bytes == b->bytes;
    }
    return false;
}

bool var::equalsWithSameType (const var& other) const
{
    return value.index() == other.value.index() && equals (other);
}

void var::writeToStream (std::string& out) const
{
    if (auto* v = std::get_if<int> (&value))
    {
        writeCompressedInt (out, 5);
        out += (char) markerInt;
        writeLE (out, (uint32_t) *v, 4);
    }
    else if (auto* v64 = std::get_if<int64_t> (&value))
    {
        writeCompressedInt (out, 9);
        out += (char) markerInt64;
        writeLE (out, (uint64_t) *v64, 8);
    }
    else if (auto* b = std::get_if<bool> (&value))
    {
        writeCompressedInt (out, 1);
        out += (char) (*b ? markerBoolTrue : markerBoolFalse);
    }
    else if (auto* d = std::get_if<double> (&value))
    {
        uint64_t bits;
        std::memcpy (&bits, d, 8);
        writeCompressedInt (out, 9);
        out += (char) markerDouble;
        writeLE (out, bits, 8);
    }
    else if (auto* s = std::get_if<String> (&value))
    {
        const auto& t = s->toStdString();
        const auto len = ::strnlen (t.data(), t.size()) + 1;
        writeCompressedInt (out, (int) (len + 1));
        out += (char) markerString;
        out.append (t.data(), len - 1);
        out += '\0';
    }
    else if (auto* a = getArray())
    {
        std::string buffer;
        writeCompressedInt (buffer, (int) a->size());
        for (auto& item : *a) item.writeToStream (buffer);
        writeCompressedInt (out, 1 + (int) buffer.size());
        out += (char) markerArray;
        out += buffer;
    }
    else if (auto* bin = getBinaryData())
    {
        writeCompressedInt (out, 1 + (int) bin->bytes.size());
        out += (char) markerBinary;
        out += bin->bytes;
    }
    else if (isUndefined())
    {
        writeCompressedInt (out, 1);
        out += (char) markerUndefined;
    }
    else
    {
        writeCompressedInt (out, 0);
    }
}

var var::readFromStream (const unsigned char*& p, const unsigned char* end)
{
    Reader in { p, end };
    return readVar (in, 0);
}

//==============================================================================
ValueTree::ValueTree (const String& t) : type (t), valid (true) {}

String ValueTree::getPropertyName (int index) const
{
    return index >= 0 && index < (int) properties.size() ? properties[(size_t) index].name : String();
}

const var* ValueTree::getPropertyPointer (const String& name) const
{
    for (auto& p : properties)
        if (p.name.toStdString() == name.toStdString()) return &p.value;
    return nullptr;
}

bool ValueTree::hasProperty (const String& name) const { return getPropertyPointer (name) != nullptr; }

const var& ValueTree::getProperty (const String& name) const
{
    static const var none;
    if (auto* v = getPropertyPointer (name)) return *v;
    return none;
}

var ValueTree::getProperty (const String& name, const var& def) const
{
    if (auto* v = getPropertyPointer (name)) return *v;
    return def;
}

ValueTree& ValueTree::setProperty (const String& name, const var& value, std::nullptr_t)
{
    if (! valid) return *this;   // as JUCE's: an invalid tree keeps nothing
    for (auto& p : properties)
        if (p.name.toStdString() == name.toStdString())
        {
            // As NamedValueSet::set: one that counts as the same is left as it was (-0.0 stays, not 0.0).
            if (! p.value.equalsWithSameType (value)) p.value = value;
            return *this;
        }
    properties.push_back ({ name, value });
    return *this;
}

void ValueTree::removeProperty (const String& name, std::nullptr_t)
{
    for (auto it = properties.begin(); it != properties.end(); ++it)
        if (it->name.toStdString() == name.toStdString())
        {
            properties.erase (it);
            return;
        }
}

ValueTree ValueTree::getChild (int index) const
{
    return index >= 0 && index < (int) children.size() ? children[(size_t) index] : ValueTree();
}

ValueTree ValueTree::getChildWithName (const String& t) const
{
    for (auto& c : children)
        if (c.hasType (t)) return c;
    return {};
}

void ValueTree::addChild (const ValueTree& child, int index, std::nullptr_t)
{
    if (! valid || ! child.valid) return;
    if (index < 0 || index > (int) children.size()) index = (int) children.size();
    children.insert (children.begin() + index, child);
}

void ValueTree::removeChild (int index, std::nullptr_t)
{
    if (index >= 0 && index < (int) children.size()) children.erase (children.begin() + index);
}

bool ValueTree::isEquivalentTo (const ValueTree& other) const
{
    if (valid != other.valid) return false;
    if (! valid) return true;
    if (type.toStdString() != other.type.toStdString() || properties.size() != other.properties.size() || children.size() != other.children.size())
        return false;
    for (auto& p : properties)   // in any order, as JUCE's
    {
        auto* v = other.getPropertyPointer (p.name);
        if (v == nullptr || ! p.value.equalsWithSameType (*v)) return false;
    }
    for (size_t i = 0; i < children.size(); ++i)
        if (! children[i].isEquivalentTo (other.children[i])) return false;
    return true;
}

void ValueTree::writeToStream (std::string& out) const
{
    if (! valid)
    {
        writeString (out, {});
        writeCompressedInt (out, 0);
        writeCompressedInt (out, 0);
        return;
    }
    writeString (out, type);
    writeCompressedInt (out, (int) properties.size());
    for (auto& p : properties)
    {
        writeString (out, p.name);
        p.value.writeToStream (out);
    }
    writeCompressedInt (out, (int) children.size());
    for (auto& c : children) c.writeToStream (out);
}

ValueTree ValueTree::read (const unsigned char*& p, const unsigned char* end, int depth, bool& tooDeep)
{
    if (maxNestingDepth <= depth)
    {
        tooDeep = true;
        return {};
    }
    Reader in { p, end };
    const auto t = in.readString();
    if (t.isEmpty()) return {};
    ValueTree tree (t);
    const auto numProps = in.readCompressedInt();
    if (numProps < 0) return tree;
    for (int i = 0; i < numProps; ++i)
    {
        const auto name = in.readString();
        if (name.isEmpty()) return tree;
        // As NamedValueSet::set: a name read twice keeps its first place, the later value.
        tree.setProperty (name, readVar (in, 0));
    }
    const auto numChildren = in.readCompressedInt();
    for (int i = 0; i < numChildren; ++i)
    {
        auto child = read (p, end, depth + 1, tooDeep);
        if (! child.valid) return tree;
        tree.children.push_back (std::move (child));
    }
    return tree;
}

ValueTree ValueTree::readFromData (const void* data, std::size_t numBytes)
{
    if (data == nullptr) return {};
    auto* p = static_cast<const unsigned char*> (data);
    bool tooDeep = false;
    auto root = read (p, p + numBytes, 0, tooDeep);
    return tooDeep ? ValueTree() : root;
}

} // namespace kf
