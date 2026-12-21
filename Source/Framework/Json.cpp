// kf::json (decision 0194, layer 5; written again for Kalibre, 0201): JSON written and
// read over Core's ordered JSON values, by the rules in Json.h and
// docs/framework/xml-json.md, so every file saved before reads and writes the same.
#include "Json.h"
#include "Tree.h"

#include <cmath>
#include <cstdio>

namespace kf::json
{

//==============================================================================
// Writing

namespace
{
struct Writer
{
    std::string& out;
    Format format;

    static constexpr int step = 2;   // each level's indent

    bool multiLine() const { return format.spacing == Spacing::multiLine; }
    void spaces (int count) { out.append ((size_t) count, ' '); }
    void lineEnd() { out += "\r\n"; }   // on every system

    void unicodeEscape (unsigned codeUnit)
    {
        char escaped[8];
        std::snprintf (escaped, sizeof (escaped), "\\u%04x", codeUnit);
        out += escaped;
    }

    // Quotes, backslashes and the usual controls by their letters, other controls as
    // \u00xx, the text stopping at a 0. Only ASCII if asked: the rest as UTF-16 escapes,
    // a lone surrogate left out.
    void words (const std::string& utf8)
    {
        const char* at = utf8.data();
        const char* const end = at + utf8.size();
        while (at < end)
        {
            const auto c = text::next (at, end);
            switch (c)
            {
                case 0:    return;
                case '"':  out += "\\\""; continue;
                case '\\': out += "\\\\"; continue;
                case '\b': out += "\\b"; continue;
                case '\f': out += "\\f"; continue;
                case '\t': out += "\\t"; continue;
                case '\r': out += "\\r"; continue;
                case '\n': out += "\\n"; continue;
                default:   break;
            }
            if ((uint32_t) c < 32) unicodeEscape ((unsigned) c);
            else if (! format.asciiOnly || c < 128) text::append (out, c);
            else if (c >= 0x10000)
            {
                const auto above = (unsigned) c - 0x10000;
                unicodeEscape (0xd800 + (above >> 10));
                unicodeEscape (0xdc00 + (above & 0x3ff));
            }
            else if (c < 0xd800 || c > 0xdfff) unicodeEscape ((unsigned) c);
        }
    }

    void quoted (const std::string& utf8)
    {
        out += '"';
        words (utf8);
        out += '"';
    }

    // Between two items: a comma, then nothing, a space or a line end.
    void between()
    {
        out += ',';
        if (format.spacing == Spacing::singleLine) out += ' ';
        else if (multiLine()) lineEnd();
    }

    // A list's or an object's items, each on its own line (when multi-line) one step in.
    template <typename EachItem>
    void items (size_t count, EachItem&& item)
    {
        Writer inner { out, format };
        inner.format.indent += step;
        for (size_t i = 0; i < count; ++i)
        {
            if (multiLine()) spaces (inner.format.indent);
            item (inner, i);
            if (i + 1 < count) between();
            else if (multiLine()) lineEnd();
        }
        if (multiLine()) spaces (format.indent);
    }

    void list (const Value& v)
    {
        out += '[';
        if (! v.empty())   // an empty list is "[]" in every spacing
        {
            if (multiLine()) lineEnd();
            items (v.size(), [&v] (Writer& inner, size_t i) { inner.value (v[i]); });
        }
        out += ']';
    }

    void object (const Value& v)
    {
        out += '{';
        if (multiLine()) lineEnd();   // an empty object too
        auto member = v.begin();
        items (v.size(), [&member, this] (Writer& inner, size_t)
        {
            inner.quoted (member.key());
            out += format.spacing == Spacing::none ? ":" : ": ";
            inner.value (member.value());
            ++member;
        });
        out += '}';
    }

    void value (const Value& v)
    {
        using K = Value::value_t;
        switch (v.type())
        {
            case K::string:          quoted (v.get_ref<const std::string&>()); return;
            case K::boolean:         out += v.get<bool>() ? "true" : "false"; return;
            case K::number_integer:  out += std::to_string (v.get<int64_t>()); return;
            case K::number_unsigned: out += std::to_string (v.get<uint64_t>()); return;
            case K::array:           list (v); return;
            case K::object:          object (v); return;
            case K::number_float:
                if (const auto d = v.get<double>(); std::isfinite (d))
                {
                    out += text::serialiseDouble (d, format.maxDecimalPlaces).toStdString();
                    return;
                }
                break;   // not a number: null
            case K::binary:          return;   // a block of bytes has no JSON
            case K::null:
            case K::discarded:       break;
        }
        out += "null";
    }
};
} // namespace

String toString (const Value& v, const Format& format)
{
    std::string out;
    out.reserve (1024);
    Writer { out, format }.value (v);
    return String (std::move (out));
}

String toString (const Value& v, bool allOnOneLine, int maxDecimalPlaces)
{
    Format format;
    format.spacing = allOnOneLine ? Spacing::singleLine : Spacing::multiLine;
    format.maxDecimalPlaces = maxDecimalPlaces;
    return toString (v, format);
}

//==============================================================================
// Reading

namespace
{
struct Failed
{
    std::string why;
    size_t where;
};

struct Reader
{
    const std::u32string& text;   // ends with a 0, which reading never passes
    size_t at = 0;
    int depth = 0;

    static constexpr int deepest = 256;

    [[noreturn]] static void fail (std::string why, size_t where) { throw Failed { std::move (why), where }; }

    char32_t peek() const { return text[at]; }
    bool atEnd() const { return peek() == 0; }
    char32_t take()
    {
        const auto c = text[at];
        if (c != 0) ++at;
        return c;
    }
    bool takeIf (char32_t c)
    {
        if (peek() != c) return false;
        ++at;
        return true;
    }
    bool takeWord (const char* rest)
    {
        for (; *rest != 0; ++rest)
            if (! takeIf ((char32_t) *rest)) return false;
        return true;
    }
    void skipSpaces()
    {
        while (! atEnd() && text::isWhitespace (peek())) ++at;
    }

    // One more level of lists and objects, refused past the deepest.
    struct Level
    {
        Reader& r;
        Level (Reader& reader, size_t where) : r (reader)
        {
            if (r.depth >= deepest) fail ("Objects or arrays are nested too deeply", where);
            ++r.depth;
        }
        ~Level() { --r.depth; }
    };

    // The whole text: a list or an object, or nothing at all (null).
    Value top()
    {
        skipSpaces();
        if (takeIf ('{')) return object();
        if (takeIf ('[')) return list();
        if (! atEnd()) fail ("Expected '{' or '['", at);
        return {};
    }

    Value any()
    {
        skipSpaces();
        const auto start = at;
        const auto c = take();
        if (c == '{') return object();
        if (c == '[') return list();
        if (c == '"' || c == '\'') return words (c);
        if (c == '-')
        {
            skipSpaces();   // "- 5" is -5
            return number (true);
        }
        if (c >= '0' && c <= '9')
        {
            at = start;
            return number (false);
        }
        if (c == 't' && takeWord ("rue")) return true;
        if (c == 'f' && takeWord ("alse")) return false;
        if (c == 'n' && takeWord ("ull")) return nullptr;
        fail ("Syntax error", start);
    }

    int hexDigit()
    {
        const auto c = take();
        if (c >= '0' && c <= '9') return (int) (c - '0');
        if (c >= 'a' && c <= 'f') return (int) (c - 'a') + 10;
        if (c >= 'A' && c <= 'F') return (int) (c - 'A') + 10;
        fail ("Invalid hex character", at - 1);
    }

    unsigned codeUnit()
    {
        unsigned unit = 0;
        for (int i = 0; i < 4; ++i) unit = unit << 4 | (unsigned) hexDigit();
        return unit;
    }

    // After "\u": a character, or a high surrogate and its low one ("\ud83c\udfb5").
    char32_t unicodeEscape()
    {
        const auto escapeStart = at - 2;
        const auto high = codeUnit();
        if (high < 0xd800 || high > 0xdfff) return (char32_t) high;
        if (high > 0xdbff) fail ("Invalid UTF-16 escape sequence", escapeStart);
        const auto lowStart = at;
        if (take() != '\\' || take() != 'u') fail ("Expected UTF-16 low surrogate", lowStart);
        const auto low = codeUnit();
        if (low < 0xdc00 || low > 0xdfff) fail ("Expected UTF-16 low surrogate", lowStart);
        return (char32_t) (0x10000 + ((high - 0xd800) << 10) + (low - 0xdc00));
    }

    // To the closing quote. A backslash before a letter of \a \b \f \n \r \t or \u gives
    // that character; before any other, the character itself. A 0 (the end, or \u0000)
    // is an error.
    std::string words (char32_t closing)
    {
        std::string read;
        for (auto c = take(); c != closing; c = take())
        {
            if (c == '\\')
            {
                c = take();
                switch (c)
                {
                    case 'a': c = '\a'; break;
                    case 'b': c = '\b'; break;
                    case 'f': c = '\f'; break;
                    case 'n': c = '\n'; break;
                    case 'r': c = '\r'; break;
                    case 't': c = '\t'; break;
                    case 'u': c = unicodeEscape(); break;
                    default: break;
                }
            }
            if (c == 0) fail ("Unexpected EOF in string constant", at);
            text::append (read, c);
        }
        return read;
    }

    // Where a decimal starting at `from` ends: spaces, a sign, "nan" or "inf", or digits
    // with one point, then an exponent if it has digits; `from`'s spaces skipped if none.
    size_t decimalEnd (size_t from) const
    {
        auto p = from;
        while (text[p] != 0 && text::isWhitespace (text[p])) ++p;
        const auto afterSpaces = p;
        if (text[p] == '-' || text[p] == '+') ++p;
        const auto lower = [this] (size_t i) { const auto c = text[i]; return c >= 'A' && c <= 'Z' ? c + 32 : c; };
        if (lower (p) == 'n') return lower (p + 1) == 'a' && lower (p + 2) == 'n' ? p + 3 : afterSpaces;
        if (lower (p) == 'i') return lower (p + 1) == 'n' && lower (p + 2) == 'f' ? p + 3 : afterSpaces;
        bool sawPoint = false, sawDigit = false;
        for (;; ++p)
        {
            if (text[p] >= '0' && text[p] <= '9') sawDigit = true;
            else if (text[p] == '.' && ! sawPoint) sawPoint = true;
            else break;
        }
        if (! sawDigit) return afterSpaces;
        if (text[p] == 'e' || text[p] == 'E')
        {
            auto e = p + 1;
            if (text[e] == '-' || text[e] == '+') ++e;
            const auto digitsFrom = e;
            while (text[e] >= '0' && text[e] <= '9') ++e;
            if (e > digitsFrom) p = e;
        }
        return p;
    }

    // A whole number, or a decimal once a point or an exponent shows. The first character
    // is taken as a digit whatever it is (as after a lone '-').
    Value number (bool negative)
    {
        const auto start = at;
        auto whole = (uint64_t) ((int64_t) take() - '0');
        for (;;)
        {
            const auto before = at;
            const auto c = take();
            if (c >= '0' && c <= '9')
            {
                whole = whole * 10 + (uint64_t) (c - '0');
                continue;
            }
            if (c == '.' || c == 'e' || c == 'E')
            {
                const auto end = decimalEnd (start);
                std::string digits;
                for (auto i = start; i < end; ++i) text::append (digits, text[i]);
                at = end;
                const auto d = String (digits).getDoubleValue();
                return negative ? -d : d;
            }
            if (c == 0 || c == ',' || c == '}' || c == ']' || text::isWhitespace (c))
            {
                at = before;
                return negative ? (int64_t) (0 - whole) : (int64_t) whole;
            }
            fail ("Syntax error in number", before);
        }
    }

    // After '{': "name": value pairs. A name given again keeps its first place, its last value.
    Value object()
    {
        Value read = Value::object();
        const auto start = at;
        Level level (*this, start);
        for (;;)
        {
            skipSpaces();
            auto where = at;
            const auto c = take();
            if (c == '}') return read;
            if (c == 0) fail ("Unexpected EOF in object declaration", start);
            if (c != '"') fail ("Expected a property name in double-quotes", where);
            where = at;
            const auto name = words ('"');
            if (name.empty()) fail ("Invalid property name", where);
            skipSpaces();
            where = at;
            if (take() != ':') fail ("Expected ':'", where);
            auto v = any();
            read[name] = std::move (v);
            skipSpaces();
            if (takeIf (',')) continue;
            if (takeIf ('}')) return read;
            fail ("Expected ',' or '}'", at);
        }
    }

    // After '[': values, a comma after the last allowed.
    Value list()
    {
        Value read = Value::array();
        const auto start = at;
        Level level (*this, start);
        for (;;)
        {
            skipSpaces();
            if (takeIf (']')) return read;
            if (atEnd()) fail ("Unexpected EOF in array declaration", start);
            read.push_back (any());
            skipSpaces();
            if (takeIf (',')) continue;
            if (takeIf (']')) return read;
            fail ("Expected ',' or ']'", at);
        }
    }

    // "line:column: error: why", both counted from 1.
    std::string said (const Failed& f) const
    {
        int line = 1, column = 1;
        for (size_t i = 0; i < f.where && text[i] != 0; ++i)
        {
            ++column;
            if (text[i] == '\n')
            {
                ++line;
                column = 1;
            }
        }
        return std::to_string (line) + ":" + std::to_string (column) + ": error: " + f.why;
    }
};

std::u32string endingInZero (const String& source)
{
    auto chars = source.characters();
    chars.push_back (0);
    return chars;
}
} // namespace

bool parse (const String& source, Value& result, String* error)
{
    const auto chars = endingInZero (source);
    Reader reader { chars };
    try
    {
        result = reader.top();
    }
    catch (const Failed& f)
    {
        if (error != nullptr) *error = String (reader.said (f));
        return false;
    }
    if (error != nullptr) *error = String();
    return true;
}

Value parse (const String& source)
{
    Value result;
    return parse (source, result) ? result : Value();
}

Value fromString (const String& source)
{
    const auto chars = endingInZero (source);
    Reader reader { chars };
    try
    {
        return reader.any();
    }
    catch (const Failed&)
    {
        return {};
    }
}

//==============================================================================
// Reading values as the old files meant them

namespace
{
// A value as a var: a whole number in 32 bits an int, a bigger one an int64; lists kept;
// an object (handled by each caller) and null as nothing.
var asVar (const Value& v)
{
    if (v.is_boolean()) return var (v.get<bool>());
    if (v.is_number_unsigned()) return asVar (Value ((int64_t) v.get<uint64_t>()));
    if (v.is_number_integer())
    {
        const auto n = v.get<int64_t>();
        return n >= INT32_MIN && n <= INT32_MAX ? var ((int) n) : var ((int64_t) n);
    }
    if (v.is_number_float()) return var (v.get<double>());
    if (v.is_string()) return var (String (v.get<std::string>()));
    if (v.is_array())
    {
        std::vector<var> items;
        items.reserve (v.size());
        for (const auto& item : v) items.push_back (asVar (item));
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
    return has (object, name) ? object[name] : none;
}

} // namespace kf::json
