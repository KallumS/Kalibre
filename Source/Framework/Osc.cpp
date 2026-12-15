// kf::osc: OSC written and read as juce_osc does (its OSCOutputStream, OSCInputStream,
// OSCAddress's tokeniser and pattern matcher, OSCSender, OSCReceiver): docs/framework/osc.md.
#include "Osc.h"

#include "Maths.h"
#include "Messages.h"

#include <cstring>
#include <limits>

namespace kf::osc
{

//==============================================================================
std::uint32_t Colour::toInt32() const noexcept
{
    return (std::uint32_t) alpha | ((std::uint32_t) blue << 8) | ((std::uint32_t) green << 16) | ((std::uint32_t) red << 24);
}

Colour Colour::fromInt32 (std::uint32_t c) noexcept
{
    return { (std::uint8_t) (c >> 24), (std::uint8_t) (c >> 16), (std::uint8_t) (c >> 8), (std::uint8_t) c };
}

const TimeTag TimeTag::immediately;

namespace
{
const std::uint64_t millisecondsBetweenEpochs = 2208988800000ULL;   // 1900 to 1970
}

TimeTag::TimeTag (const Time& time) noexcept
{
    const auto milliseconds = (std::uint64_t) time.toMilliseconds() + millisecondsBetweenEpochs;
    const std::uint64_t seconds = milliseconds / 1000;
    const auto fraction = (std::uint32_t) (4294967.296 * (double) (milliseconds % 1000));
    raw = (seconds << 32) + fraction;
}

Time TimeTag::toTime() const noexcept
{
    const std::uint64_t seconds = raw >> 32;
    const auto fraction = (std::uint32_t) (raw & 0xffffffffULL);
    const auto fractionInMillis = (double) fraction / 4294967.296;
    return Time ((std::int64_t) (seconds * 1000) + (std::int64_t) kf::roundToInt (fractionInMillis) - (std::int64_t) millisecondsBetweenEpochs);
}

//==============================================================================
namespace
{
bool printableAscii (char32_t c) { return c >= U' ' && c <= U'~'; }

// JUCE's OSCAddressTokeniser: the parts between '/', empty ones dropped; each of
// printable ASCII without the characters this kind may not hold.
bool tokenise (const String& address, const char* disallowed, std::vector<String>& symbols)
{
    if (address.isEmpty() || ! address.startsWithChar (U'/')) return false;
    const auto& bytes = address.toStdString();
    std::size_t start = 0;
    for (;;)
    {
        const auto slash = bytes.find ('/', start);
        const auto token = bytes.substr (start, slash == std::string::npos ? std::string::npos : slash - start);
        if (! token.empty() && token[0] != 0) symbols.push_back (String (token));
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    for (auto& token : symbols)
        for (const auto c : token.characters())
            if (! printableAscii (c) || std::strchr (disallowed, (int) c) != nullptr) return false;
    return true;
}

// JUCE's OSCPatternMatcherImpl, call for call, on bytes (a part is printable ASCII).
struct Matcher
{
    using P = const char*;

    static bool match (P pattern, P patternEnd, P target, P targetEnd)
    {
        if (pattern == patternEnd) return target == targetEnd;
        const char c = *pattern++;
        switch (c)
        {
            case '?': return matchAnyChar (pattern, patternEnd, target, targetEnd);
            case '*': return matchAnyOrNoChars (pattern, patternEnd, target, targetEnd);
            case '{': return matchInsideStringSet (pattern, patternEnd, target, targetEnd);
            case '[': return matchInsideCharSet (pattern, patternEnd, target, targetEnd);
            default:  return matchChar (c, pattern, patternEnd, target, targetEnd);
        }
    }

    static bool matchChar (char c, P pattern, P patternEnd, P target, P targetEnd)
    {
        if (target == targetEnd || c != *target++) return false;
        return match (pattern, patternEnd, target, targetEnd);
    }

    static bool matchAnyChar (P pattern, P patternEnd, P target, P targetEnd)
    {
        if (target == targetEnd) return false;
        return match (pattern, patternEnd, ++target, targetEnd);
    }

    static bool matchAnyOrNoChars (P pattern, P patternEnd, P target, P targetEnd)
    {
        if (target == targetEnd) return pattern == patternEnd;   // JUCE's: "*" then more, at the end, fails
        if (match (pattern, patternEnd, target, targetEnd)) return true;
        return matchAnyOrNoChars (pattern, patternEnd, ++target, targetEnd);
    }

    static bool matchInsideStringSet (P pattern, P patternEnd, P target, P targetEnd)
    {
        if (pattern == patternEnd) return false;
        std::vector<std::string> set;
        std::string current;
        while (pattern != patternEnd)
        {
            const char c = *pattern++;
            if (c == '}')
            {
                set.push_back (current);
                return matchStringSet (set, pattern, patternEnd, target, targetEnd);
            }
            if (c == ',') { set.push_back (current); current.clear(); continue; }
            current += c;
        }
        return false;
    }

    static bool matchStringSet (const std::vector<std::string>& set, P pattern, P patternEnd, P target, P targetEnd)
    {
        if (set.empty()) return match (pattern, patternEnd, target, targetEnd);
        for (auto& s : set)
            if ((std::size_t) (targetEnd - target) >= s.size() && std::memcmp (s.data(), target, s.size()) == 0)
                if (match (pattern, patternEnd, target + s.size(), targetEnd)) return true;
        return false;
    }

    static bool matchInsideCharSet (P pattern, P patternEnd, P target, P targetEnd)
    {
        if (pattern == patternEnd) return false;
        std::vector<char32_t> set;
        bool negated = false;
        while (pattern != patternEnd)
        {
            const char c = *pattern++;
            switch (c)
            {
                case ']': return matchCharSet (set, negated, pattern, patternEnd, target, targetEnd);
                case '-':
                    if (! addCharRangeToSet (set, pattern, patternEnd, target, targetEnd)) return false;
                    break;
                case '!':
                    if (set.empty() && ! negated) { negated = true; break; }
                    set.push_back ((char32_t) (unsigned char) c);   // '!' later on is itself
                    break;
                default:
                    set.push_back ((char32_t) (unsigned char) c);
                    break;
            }
        }
        return false;
    }

    static bool matchCharSet (const std::vector<char32_t>& set, bool negated, P pattern, P patternEnd, P target, P targetEnd)
    {
        if (set.empty()) return match (pattern, patternEnd, target, targetEnd);
        if (target == targetEnd) return false;
        const auto t = (char32_t) (unsigned char) *target;
        if (negated)
        {
            for (auto c : set) if (t == c) return false;
            return match (pattern, patternEnd, target + 1, targetEnd);
        }
        for (auto c : set)
            if (t == c && match (pattern, patternEnd, target + 1, targetEnd)) return true;
        return false;
    }

    // The range's end is looked at, not taken: the caller adds it again (JUCE's passes the
    // pattern by value). At the part's end JUCE reads its terminating zero: 0 here too.
    static bool addCharRangeToSet (std::vector<char32_t>& set, P pattern, P patternEnd, P target, P targetEnd)
    {
        if (target == targetEnd) return false;
        auto rangeStart = set.empty() ? (char32_t) 0 : set.back();
        const auto rangeEnd = pattern == patternEnd ? (char32_t) 0 : (char32_t) (unsigned char) *pattern;
        if (rangeEnd == U']') { set.push_back (U'-'); return true; }   // '-' at the end is itself
        if (rangeEnd == U',' || rangeEnd == U'{' || rangeEnd == U'}' || set.empty()) return false;
        while (rangeEnd > rangeStart) set.push_back (++rangeStart);
        return true;
    }
};

bool matchPart (const String& pattern, const String& target)
{
    const auto& p = pattern.toStdString();
    const auto& t = target.toStdString();
    return Matcher::match (p.data(), p.data() + std::strlen (p.c_str()), t.data(), t.data() + std::strlen (t.c_str()));
}
} // namespace

Address::Address (const String& address)
    : asString (address.trimCharactersAtEnd ("/"))
{
    valid = tokenise (address, " #*,?/[]{}", symbols);
}

AddressPattern::AddressPattern (const String& address)
    : asString (address.trimCharactersAtEnd ("/"))
{
    valid = tokenise (address, " #/", symbols);
    wildcards = asString.containsAnyOf ("*?{}[]");
}

bool AddressPattern::matches (const Address& address) const
{
    if (! containsWildcards()) return asString == address.asString;
    if (symbols.size() != address.symbols.size()) return false;
    for (size_t i = 0; i < symbols.size(); ++i)
        if (! matchPart (symbols[i], address.symbols[i])) return false;
    return true;
}

//==============================================================================
namespace
{
// JUCE's OSCOutputStream, on a std::string.
struct Writer
{
    std::string out;

    void int32 (std::int32_t v)
    {
        const auto u = (std::uint32_t) v;
        const char b[4] = { (char) (u >> 24), (char) (u >> 16), (char) (u >> 8), (char) u };
        out.append (b, 4);
    }
    void uint64 (std::uint64_t v) { int32 ((std::int32_t) (std::uint32_t) (v >> 32)); int32 ((std::int32_t) (std::uint32_t) v); }
    void float32 (float v) { std::uint32_t u; std::memcpy (&u, &v, 4); int32 ((std::int32_t) u); }
    void zeros (std::size_t n) { out.append (n, '\0'); }

    // Text to its first zero (as a JUCE String holds it), its zero, then padding.
    void string (const String& value)
    {
        const char* s = value.toRawUTF8();
        const auto n = std::strlen (s);
        out.append (s, n + 1);
        zeros (~n & 3);
    }
    void blob (const Blob& b)
    {
        int32 ((std::int32_t) b.size());
        out.append ((const char*) b.data(), b.size());
        zeros (~(b.size() - 1) & 3);
    }
    void typeTags (const Message& m)
    {
        out += ',';
        for (auto& a : m) out += a.getType();
        out += '\0';
        zeros (~((std::size_t) m.size() + 1) & 3);
    }
    void argument (const Argument& a)
    {
        switch (a.getType())
        {
            case types::int32:   int32 (a.getInt32()); break;
            case types::float32: float32 (a.getFloat32()); break;
            case types::string:  string (a.getString()); break;
            case types::blob:    blob (a.getBlob()); break;
            case types::colour:  int32 ((std::int32_t) a.getColour().toInt32()); break;
            default: break;
        }
    }
    bool message (const Message& m)
    {
        if (! m.getAddressPattern().isValid()) return false;
        string (m.getAddressPattern().toString());
        typeTags (m);
        for (auto& a : m) argument (a);
        return true;
    }
    bool bundle (const Bundle& b)
    {
        string ("#bundle");
        uint64 (b.getTimeTag().getRawTimeTag());
        for (auto& e : b)
        {
            const auto start = out.size();
            int32 (0);   // its size, once it's known
            if (! (e.isBundle() ? bundle (e.getBundle()) : message (e.getMessage()))) return false;
            const auto size = (std::uint32_t) (out.size() - (start + 4));
            out[start] = (char) (size >> 24); out[start + 1] = (char) (size >> 16);
            out[start + 2] = (char) (size >> 8); out[start + 3] = (char) size;
        }
        return true;
    }
};

struct FormatError {};

// JUCE's OSCInputStream, rule for rule (its MemoryInputStream's reads too).
struct Reader
{
    const char* data;
    std::int64_t size, pos = 0;
    int depth = 0;

    std::int64_t remaining() const { return size - pos; }
    bool exhausted() const { return pos >= size; }
    void need (std::int64_t bytes) const { if (remaining() < bytes) throw FormatError(); }
    char byte() { return pos < size ? data[pos++] : (char) 0; }
    std::uint32_t big32()
    {
        if (remaining() < 4) { pos = size; return 0; }
        const auto* b = (const unsigned char*) data + pos;
        pos += 4;
        return ((std::uint32_t) b[0] << 24) | ((std::uint32_t) b[1] << 16) | ((std::uint32_t) b[2] << 8) | b[3];
    }

    std::int32_t int32() { need (4); return (std::int32_t) big32(); }
    std::uint64_t uint64() { need (8); const std::uint64_t hi = big32(); return (hi << 32) | big32(); }
    float float32() { need (4); const auto u = big32(); float f; std::memcpy (&f, &u, 4); return f; }
    void padding (std::size_t bytesRead)
    {
        for (std::size_t n = ~(bytesRead - 1) & 3; n > 0; --n)
            if (exhausted() || byte() != 0) throw FormatError();
    }
    String string()
    {
        need (4);
        const auto begin = pos;
        std::string bytes;
        for (;;)
        {
            if (exhausted()) break;
            const char c = data[pos++];
            if (c == 0) break;
            bytes += c;
        }
        if (data[pos - 1] != 0) throw FormatError();   // no zero before the end
        padding ((std::size_t) (pos - begin));
        return String (std::move (bytes));
    }
    Blob blob()
    {
        need (4);
        const auto n = (std::int32_t) big32();
        need ((std::int32_t) ((std::uint32_t) n + 3u) % 4);   // JUCE's check, as it is (wrapping as JUCE's int does)
        const auto take = n < 0 ? remaining() : std::min<std::int64_t> (n, remaining());
        Blob b ((const std::uint8_t*) data + pos, (const std::uint8_t*) data + pos + take);
        pos += take;
        padding ((std::size_t) take);
        return b;
    }
    std::vector<Type> typeTags()
    {
        need (4);
        if (byte() != ',') throw FormatError();
        std::vector<Type> list;
        for (;;)
        {
            if (exhausted()) throw FormatError();
            const Type t = byte();
            if (t == 0) break;
            if (! types::isSupported (t)) throw FormatError();
            list.push_back (t);
        }
        padding (list.size() + 2);
        return list;
    }
    Argument argument (Type t)
    {
        switch (t)
        {
            case types::int32:   return Argument (int32());
            case types::float32: return Argument (float32());
            case types::string:  return Argument (string());
            case types::blob:    return Argument (blob());
            case types::colour:  need (4); return Argument (Colour::fromInt32 (big32()));
            default:             throw FormatError();
        }
    }
    Message message()
    {
        AddressPattern ap (string());
        if (! ap.isValid()) throw FormatError();
        const auto list = typeTags();
        Message m (std::move (ap));
        for (auto t : list) m.addArgument (argument (t));
        return m;
    }
    Bundle bundle (std::size_t maxBytesToRead = std::numeric_limits<std::size_t>::max())
    {
        if (depth >= 64) throw FormatError();   // nested too deep
        ++depth;
        struct Restore { int& d; ~Restore() { --d; } } restore { depth };
        need (16);
        if (string() != "#bundle") throw FormatError();
        need (8);
        Bundle b { TimeTag { uint64() } };
        std::size_t bytesRead = 16;
        auto at = pos;
        while (! exhausted() && bytesRead < maxBytesToRead)
        {
            b.addElement (element());
            bytesRead += (std::size_t) (pos - at);
            at = pos;
        }
        return b;
    }
    Bundle::Element element()
    {
        need (4);
        const auto elementSize = (std::size_t) int32();
        if (elementSize < 4) throw FormatError();
        return elementOfSize (elementSize);
    }
    Bundle::Element elementOfSize (std::size_t elementSize)
    {
        need ((std::int64_t) elementSize);
        const char first = pos < size ? data[pos] : (char) 0;   // JUCE's would read past the end here
        const auto begin = (std::size_t) pos;
        if (first == '/')
        {
            auto m = message();
            if ((std::size_t) pos - begin != elementSize) throw FormatError();
            return Bundle::Element (std::move (m));
        }
        if (first == '#')
        {
            auto b = bundle (elementSize - 4);
            if ((std::size_t) pos - begin != elementSize) throw FormatError();
            return Bundle::Element (std::move (b));
        }
        throw FormatError();
    }
};
} // namespace

std::string write (const Message& m)
{
    Writer w;
    return w.message (m) ? w.out : std::string();
}

std::string write (const Bundle& b)
{
    Writer w;
    return w.bundle (b) ? w.out : std::string();
}

std::optional<Bundle::Element> read (const void* data, std::size_t size)
{
    if (data == nullptr || size == 0) return std::nullopt;
    Reader r { static_cast<const char*> (data), (std::int64_t) size };
    try
    {
        return r.elementOfSize (size);
    }
    catch (const FormatError&)
    {
        return std::nullopt;
    }
}

//==============================================================================
bool Sender::connect (const String& host, int port)
{
    disconnect();
    owned = std::make_unique<DatagramSocket> (true);
    targetHost = host;
    targetPort = port;
    if (owned->bindToPort (0)) { socket = owned.get(); return true; }   // any free port
    owned.reset();
    return false;
}

bool Sender::connectToSocket (DatagramSocket& s, const String& host, int port)
{
    disconnect();
    socket = &s;
    targetHost = host;
    targetPort = port;
    return true;
}

bool Sender::disconnect()
{
    socket = nullptr;
    owned.reset();
    return true;
}

bool Sender::sendPacket (const std::string& packet, const String& host, int port)
{
    if (socket == nullptr || packet.empty()) return false;
    return socket->write (host, port, packet.data(), (int) packet.size()) == (int) packet.size();
}

bool Sender::send (const Message& m) { return sendPacket (write (m), targetHost, targetPort); }
bool Sender::send (const Bundle& b) { return sendPacket (write (b), targetHost, targetPort); }
bool Sender::sendToIPAddress (const String& host, int port, const Message& m) { return sendPacket (write (m), host, port); }
bool Sender::sendToIPAddress (const String& host, int port, const Bundle& b) { return sendPacket (write (b), host, port); }

//==============================================================================
struct Receiver::Reader : public Thread
{
    Reader (Receiver& r, const String& name) : Thread (name), owner (r) {}
    ~Reader() override { stopThread (10000); }
    Receiver& owner;
    void run() override
    {
        std::vector<char> buffer (65535);
        while (! threadShouldExit())
        {
            auto* s = owner.socket;
            if (s == nullptr) return;
            const int ready = s->waitUntilReady (true, 100);
            if (ready < 0 || threadShouldExit()) return;
            if (ready == 0) continue;
            const int n = s->read (buffer.data(), (int) buffer.size(), false);
            if (n >= 4) owner.handleBuffer (buffer.data(), (std::size_t) n);   // JUCE's took -1 for a huge packet
        }
    }
};

Receiver::Receiver (const String& threadName) : name (threadName) {}

Receiver::~Receiver()
{
    disconnect();
    *alive = false;
}

void Receiver::startReading()
{
    reader = std::make_unique<Reader> (*this, name);
    reader->startThread();
}

bool Receiver::connect (int portNumber)
{
    disconnect();
    owned = std::make_unique<DatagramSocket> (false);
    socket = owned.get();
    if (! owned->bindToPort (portNumber)) return false;   // as JUCE's: kept, but not read
    startReading();
    return true;
}

bool Receiver::connectToSocket (DatagramSocket& s)
{
    disconnect();
    socket = &s;
    startReading();
    return true;
}

bool Receiver::disconnect()
{
    if (socket != nullptr)
    {
        if (reader) reader->signalThreadShouldExit();
        if (owned) owned->shutdown();
        if (reader) reader->waitForThreadToExit (10000);
        reader.reset();
        socket = nullptr;
        owned.reset();
    }
    return true;
}

void Receiver::addListener (const Address& address, std::function<void (const Message&)> call, bool onMessageThread)
{
    addressed.push_back ({ address, std::move (call), onMessageThread });
}

void Receiver::handleBuffer (const char* data, std::size_t size)
{
    auto content = read (data, size);
    if (! content)
    {
        if (onFormatError) onFormatError (data, (int) size);
        return;
    }
    // At once, on this thread, first; then the message thread's.
    if (content->isMessage() && onMessageNow) onMessageNow (content->getMessage());
    if (content->isBundle() && onBundleNow) onBundleNow (content->getBundle());
    if (content->isMessage())
        for (auto& a : addressed)
            if (! a.onMessageThread && a.call && content->getMessage().getAddressPattern().matches (a.address)) a.call (content->getMessage());

    bool later = onMessage || onBundle;
    for (auto& a : addressed) later = later || a.onMessageThread;
    if (! later) return;
    std::weak_ptr<bool> stillHere = alive;
    messages::post ([this, stillHere, element = *content]
    {
        const auto here = stillHere.lock();
        if (! here || ! *here) return;
        if (element.isMessage() && onMessage) onMessage (element.getMessage());
        if (element.isBundle() && onBundle) onBundle (element.getBundle());
        if (element.isMessage())
            for (auto& a : addressed)
                if (a.onMessageThread && a.call && element.getMessage().getAddressPattern().matches (a.address)) a.call (element.getMessage());
    });
}

} // namespace kf::osc
