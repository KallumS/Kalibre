// kf::json (decision 0194, layer 5): JUCE's JSON writer and parser, step for step, over
// Core's ordered JSON values. docs/framework/xml-json.md.
#include "Json.h"
#include "Tree.h"

#include <array>
#include <cmath>
#include <cstdio>

namespace kf::json
{

namespace
{
constexpr int indentSize = 2;
constexpr int maxNestingDepth = 256;
const char* const newLine = "\r\n";   // JUCE's newLine, on every system

void writeEscapedChar (std::string& out, unsigned short value)
{
    char s[8];
    std::snprintf (s, sizeof (s), "\\u%04x", (unsigned) value);
    out += s;
}

void writeString (std::string& out, const std::string& utf8, bool asciiOnly)
{
    const char* p = utf8.data();
    const char* const end = p + utf8.size();
    while (p < end)
    {
        const auto c = text::next (p, end);
        switch (c)
        {
            case 0: return;
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            case '\n': out += "\\n"; break;
            default:
                if ((uint32_t) c < 32)
                    writeEscapedChar (out, (unsigned short) c);
                else if (! asciiOnly || c < 128)
                    text::append (out, c);
                else if (c < 0x10000)
                {
                    if (c < 0xd800 || c > 0xdfff) writeEscapedChar (out, (unsigned short) c);
                }
                else
                {
                    const auto v = c - 0x10000;
                    writeEscapedChar (out, (unsigned short) (0xd800 + (v >> 10)));
                    writeEscapedChar (out, (unsigned short) (0xdc00 + (v & 0x3ff)));
                }
                break;
        }
    }
}

void writeValue (std::string& out, const Value& v, const Format& format);

void writeSeparator (std::string& out, const Format& format)
{
    out += ',';
    switch (format.spacing)
    {
        case Spacing::none: break;
        case Spacing::singleLine: out += ' '; break;
        case Spacing::multiLine: out += newLine; break;
    }
}

void writeArray (std::string& out, const Value& array, const Format& format)
{
    out += '[';
    if (! array.empty())
    {
        if (format.spacing == Spacing::multiLine) out += newLine;
        auto inner = format;
        inner.indent += indentSize;
        for (size_t i = 0; i < array.size(); ++i)
        {
            if (format.spacing == Spacing::multiLine) out.append ((size_t) (format.indent + indentSize), ' ');
            writeValue (out, array[i], inner);
            if (i < array.size() - 1) writeSeparator (out, format);
            else if (format.spacing == Spacing::multiLine) out += newLine;
        }
        if (format.spacing == Spacing::multiLine) out.append ((size_t) format.indent, ' ');
    }
    out += ']';
}

void writeObject (std::string& out, const Value& object, const Format& format)
{
    out += '{';
    if (format.spacing == Spacing::multiLine) out += newLine;
    auto inner = format;
    inner.indent += indentSize;
    size_t i = 0;
    const auto n = object.size();
    for (auto it = object.begin(); it != object.end(); ++it, ++i)
    {
        if (format.spacing == Spacing::multiLine) out.append ((size_t) (format.indent + indentSize), ' ');
        out += '"';
        writeString (out, it.key(), format.asciiOnly);
        out += "\":";
        if (format.spacing != Spacing::none) out += ' ';
        writeValue (out, it.value(), inner);
        if (i < n - 1) writeSeparator (out, format);
        else if (format.spacing == Spacing::multiLine) out += newLine;
    }
    if (format.spacing == Spacing::multiLine) out.append ((size_t) format.indent, ' ');
    out += '}';
}

void writeValue (std::string& out, const Value& v, const Format& format)
{
    switch (v.type())
    {
        case Value::value_t::string:
            out += '"';
            writeString (out, v.get_ref<const std::string&>(), format.asciiOnly);
            out += '"';
            break;
        case Value::value_t::null:
        case Value::value_t::discarded:
            out += "null";
            break;
        case Value::value_t::boolean:
            out += v.get<bool>() ? "true" : "false";
            break;
        case Value::value_t::number_float:
        {
            const auto d = v.get<double>();
            if (std::isfinite (d)) out += text::serialiseDouble (d, format.maxDecimalPlaces).toStdString();
            else out += "null";
            break;
        }
        case Value::value_t::number_integer:
            out += std::to_string (v.get<int64_t>());
            break;
        case Value::value_t::number_unsigned:
            out += std::to_string (v.get<uint64_t>());
            break;
        case Value::value_t::array:
            writeArray (out, v, format);
            break;
        case Value::value_t::object:
            writeObject (out, v, format);
            break;
        case Value::value_t::binary:
            break;   // JUCE's can't write a block either
    }
}

//==============================================================================
struct Parser
{
    const std::u32string& text;   // with a 0 at the end
    size_t at = 0;
    int nestingDepth = 0;

    struct Error { std::string message; size_t location; };

    [[noreturn]] void throwError (std::string message, size_t location) { throw Error { std::move (message), location }; }

    void skipWhitespace() { while (text[at] != 0 && text::isWhitespace (text[at])) ++at; }
    char32_t readChar()
    {
        const auto c = text[at];
        if (c != 0) ++at;   // (JUCE's moves past the end; reading there again gives 0 too)
        return c;
    }
    char32_t peekChar() const { return text[at]; }
    bool matchIf (char c)
    {
        if (peekChar() == (char32_t) c) { ++at; return true; }
        return false;
    }
    bool isEOF() const { return peekChar() == 0; }
    bool matchString (const char* t)
    {
        while (*t != 0)
            if (! matchIf (*t++)) return false;
        return true;
    }

    struct Nested
    {
        Parser& p;
        Nested (Parser& parser, size_t location) : p (parser)
        {
            if (maxNestingDepth <= p.nestingDepth) p.throwError ("Objects or arrays are nested too deeply", location);
            ++p.nestingDepth;
        }
        ~Nested() { --p.nestingDepth; }
    };

    Value parseObjectOrArray()
    {
        skipWhitespace();
        if (matchIf ('{')) return parseObject();
        if (matchIf ('[')) return parseArray();
        if (! isEOF()) throwError ("Expected '{' or '['", at);
        return {};
    }

    int parseHexDigit()
    {
        const auto c = readChar();
        const int d = (c >= '0' && c <= '9') ? (int) (c - '0') : (c >= 'a' && c <= 'f') ? (int) (c - 'a' + 10) : (c >= 'A' && c <= 'F') ? (int) (c - 'A' + 10) : -1;
        if (d < 0) throwError ("Invalid hex character", at - 1);
        return d;
    }

    uint16_t parseCodeUnit()
    {
        const int a = parseHexDigit() << 12;
        const int b = parseHexDigit() << 8;
        const int c = parseHexDigit() << 4;
        const int d = parseHexDigit();
        return (uint16_t) (a | b | c | d);
    }

    char32_t parseEscapeSequence()
    {
        const auto errorLocation = at - 2;
        const auto first = parseCodeUnit();
        if (first < 0xd800 || first > 0xdfff) return first;
        if (first > 0xdbff) throwError ("Invalid UTF-16 escape sequence", errorLocation);
        const auto lowLocation = at;
        if (readChar() != '\\' || readChar() != 'u') throwError ("Expected UTF-16 low surrogate", lowLocation);
        const auto low = parseCodeUnit();
        if (low < 0xdc00 || low > 0xdfff) throwError ("Expected UTF-16 low surrogate", lowLocation);
        return (char32_t) (0x10000 + ((first - 0xd800) << 10) + (low - 0xdc00));
    }

    std::string parseString (char32_t quoteChar)
    {
        std::string buffer;
        for (;;)
        {
            auto c = readChar();
            if (c == quoteChar) break;
            if (c == '\\')
            {
                c = readChar();
                switch (c)
                {
                    case 'a': c = '\a'; break;
                    case 'b': c = '\b'; break;
                    case 'f': c = '\f'; break;
                    case 'n': c = '\n'; break;
                    case 'r': c = '\r'; break;
                    case 't': c = '\t'; break;
                    case 'u': c = parseEscapeSequence(); break;
                    default: break;   // the character itself: \" \' \\ \/ and any other
                }
            }
            if (c == 0) throwError ("Unexpected EOF in string constant", at);
            text::append (buffer, c);
        }
        return buffer;
    }

    Value parseAny()
    {
        skipWhitespace();
        const auto originalLocation = at;
        switch (readChar())
        {
            case '{': return parseObject();
            case '[': return parseArray();
            case '"': return parseString ('"');
            case '\'': return parseString ('\'');
            case '-':
                skipWhitespace();
                return parseNumber (true);
            case '0': case '1': case '2': case '3': case '4':
            case '5': case '6': case '7': case '8': case '9':
                at = originalLocation;
                return parseNumber (false);
            case 't': if (matchString ("rue")) return true; break;
            case 'f': if (matchString ("alse")) return false; break;
            case 'n': if (matchString ("ull")) return nullptr; break;
            default: break;
        }
        throwError ("Syntax error", originalLocation);
    }

    // How far CharacterFunctions::readDoubleValue reads from here.
    size_t endOfDouble (size_t p) const
    {
        while (text[p] != 0 && text::isWhitespace (text[p])) ++p;
        const auto afterSpace = p;
        if (text[p] == '-' || text[p] == '+') ++p;
        const auto lower = [] (char32_t c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; };
        if (lower (text[p]) == 'n') return lower (text[p + 1]) == 'a' && lower (text[p + 2]) == 'n' ? p + 3 : afterSpace;
        if (lower (text[p]) == 'i') return lower (text[p + 1]) == 'n' && lower (text[p + 2]) == 'f' ? p + 3 : afterSpace;
        bool point = false, digits = false;
        for (;; ++p)
        {
            if (text[p] >= '0' && text[p] <= '9') digits = true;
            else if (! point && text[p] == '.') point = true;
            else break;
        }
        if (! digits) return afterSpace;
        if (text[p] == 'e' || text[p] == 'E')
        {
            auto e = p + 1;
            if (text[e] == '-' || text[e] == '+') ++e;
            const auto startOfDigits = e;
            while (text[e] >= '0' && text[e] <= '9') ++e;
            if (e != startOfDigits) p = e;
        }
        return p;
    }

    Value parseNumber (bool isNegative)
    {
        const auto originalPos = at;
        uint64_t intValue = (uint64_t) (int64_t) ((int64_t) readChar() - '0');
        for (;;)
        {
            const auto lastPos = at;
            const auto c = readChar();
            const auto digit = (int) c - '0';
            if (digit >= 0 && digit < 10)
            {
                intValue = intValue * 10 + (uint64_t) digit;
                continue;
            }
            if (c == 'e' || c == 'E' || c == '.')
            {
                const auto end = endOfDouble (originalPos);
                std::string s;
                for (auto k = originalPos; k < end; ++k) text::append (s, text[k]);
                at = end;
                const auto d = String (s).getDoubleValue();
                return isNegative ? -d : d;
            }
            if (text::isWhitespace (c) || c == ',' || c == '}' || c == ']' || c == 0)
            {
                at = lastPos;
                break;
            }
            throwError ("Syntax error in number", lastPos);
        }
        const auto corrected = isNegative ? (int64_t) (0 - intValue) : (int64_t) intValue;
        if (((int64_t) intValue >> 31) != 0) return corrected;   // JUCE's int64
        return (int64_t) (int) corrected;                          // JUCE's int
    }

    Value parseObject()
    {
        Value result = Value::object();
        const auto startOfObjectDecl = at;
        Nested nested (*this, startOfObjectDecl);
        for (;;)
        {
            skipWhitespace();
            auto errorLocation = at;
            const auto c = readChar();
            if (c == '}') break;
            if (c == 0) throwError ("Unexpected EOF in object declaration", startOfObjectDecl);
            if (c != '"') throwError ("Expected a property name in double-quotes", errorLocation);
            errorLocation = at;
            const auto name = parseString ('"');
            if (name.empty()) throwError ("Invalid property name", errorLocation);
            skipWhitespace();
            errorLocation = at;
            if (readChar() != ':') throwError ("Expected ':'", errorLocation);
            result[name] = parseAny();   // a repeated name keeps its place, as NamedValueSet::set
            skipWhitespace();
            if (matchIf (',')) continue;
            if (matchIf ('}')) break;
            throwError ("Expected ',' or '}'", at);
        }
        return result;
    }

    Value parseArray()
    {
        Value result = Value::array();
        const auto startOfArrayDecl = at;
        Nested nested (*this, startOfArrayDecl);
        for (;;)
        {
            skipWhitespace();
            if (matchIf (']')) break;
            if (isEOF()) throwError ("Unexpected EOF in array declaration", startOfArrayDecl);
            result.push_back (parseAny());
            skipWhitespace();
            if (matchIf (',')) continue;
            if (matchIf (']')) break;
            throwError ("Expected ',' or ']'", at);
        }
        return result;
    }

    std::string describe (const Error& e) const
    {
        int line = 1, column = 1;
        for (size_t i = 0; i < e.location && text[i] != 0; ++i)
        {
            ++column;
            if (text[i] == '\n') { column = 1; ++line; }
        }
        return std::to_string (line) + ":" + std::to_string (column) + ": error: " + e.message;
    }
};
} // namespace

String toString (const Value& v, const Format& format)
{
    std::string out;
    out.reserve (1024);
    writeValue (out, v, format);
    return String (std::move (out));
}

String toString (const Value& v, bool allOnOneLine, int maxDecimalPlaces)
{
    Format f;
    f.spacing = allOnOneLine ? Spacing::singleLine : Spacing::multiLine;
    f.maxDecimalPlaces = maxDecimalPlaces;
    return toString (v, f);
}

bool parse (const String& source, Value& result, String* error)
{
    auto chars = source.characters();
    chars.push_back (0);
    Parser parser { chars };
    try
    {
        result = parser.parseObjectOrArray();
    }
    catch (const Parser::Error& e)
    {
        if (error != nullptr) *error = String (parser.describe (e));
        return false;
    }
    if (error != nullptr) *error = String();
    return true;
}

Value parse (const String& text)
{
    Value result;
    if (parse (text, result)) return result;
    return {};
}

Value fromString (const String& source)
{
    auto chars = source.characters();
    chars.push_back (0);
    Parser parser { chars };
    try
    {
        return parser.parseAny();
    }
    catch (const Parser::Error&) {}
    return {};
}


//==============================================================================
namespace
{
// As JUCE's var held what its parser made.
var asVar (const Value& v)
{
    if (v.is_boolean()) return var (v.get<bool>());
    if (v.is_number_integer() || v.is_number_unsigned())
    {
        const auto n = v.is_number_unsigned() ? (std::int64_t) v.get<std::uint64_t>() : v.get<std::int64_t>();
        if (n >= -2147483647LL - 1 && n <= 2147483647LL) return var ((int) n);
        return var ((int64_t) n);
    }
    if (v.is_number_float()) return var (v.get<double>());
    if (v.is_string()) return var (String (v.get<std::string>()));
    if (v.is_array())
    {
        std::vector<var> items;
        for (auto& e : v) items.push_back (asVar (e));
        return var (std::move (items));
    }
    return {};
}
} // namespace

int toInt (const Value& v) { return v.is_object() ? 0 : (int) asVar (v); }
bool toBool (const Value& v) { return v.is_object() || (bool) asVar (v); }
double toDouble (const Value& v) { return v.is_object() ? 0.0 : (double) asVar (v); }
String toText (const Value& v) { return v.is_object() ? String() : asVar (v).toString(); }

bool has (const Value& object, const char* name) { return object.is_object() && object.contains (name); }

const Value& property (const Value& object, const char* name)
{
    static const Value none;
    if (! has (object, name)) return none;
    return object[name];
}

} // namespace kf::json
