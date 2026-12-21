// kf::osc (decision 0199, layer 6, piece 5; written again for Kalibre, 0201): OSC packets
// written and read, addresses and patterns made and matched, and a sender and receiver on
// datagram sockets, by the rules in Osc.h and docs/framework/osc.md.
#include "Osc.h"

#include "Maths.h"
#include "Messages.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace kf::osc
{

//==============================================================================
// Colours and times

std::uint32_t Colour::toInt32() const noexcept
{
    return (std::uint32_t) red << 24 | (std::uint32_t) green << 16 | (std::uint32_t) blue << 8 | (std::uint32_t) alpha;
}

Colour Colour::fromInt32 (std::uint32_t c) noexcept
{
    return { (std::uint8_t) (c >> 24), (std::uint8_t) (c >> 16), (std::uint8_t) (c >> 8), (std::uint8_t) c };
}

const TimeTag TimeTag::immediately;

namespace
{
constexpr std::uint64_t ntpEpochBeforeUnix = 2208988800000ULL;   // 1 January 1900 to 1970, in ms
constexpr double fractionPerMillisecond = 4294967.296;           // 2^32 / 1000
}

// To the millisecond: seconds since 1900 in the top half, the fraction of one below.
TimeTag::TimeTag (const Time& time) noexcept
{
    const auto ms = (std::uint64_t) time.toMilliseconds() + ntpEpochBeforeUnix;
    raw = (ms / 1000 << 32) + (std::uint32_t) (fractionPerMillisecond * (double) (ms % 1000));
}

Time TimeTag::toTime() const noexcept
{
    const auto seconds = raw >> 32;
    const auto fraction = (std::uint32_t) (raw & 0xffffffffULL);
    const auto ms = (std::int64_t) (seconds * 1000) + (std::int64_t) kf::roundToInt ((double) fraction / fractionPerMillisecond);
    return Time (ms - (std::int64_t) ntpEpochBeforeUnix);
}

//==============================================================================
// Addresses and patterns

namespace
{
// The parts between '/' (empty ones dropped); false unless it starts with '/' and each
// part is printable ASCII without the characters this kind may not hold.
bool splitIntoParts (const String& address, const char* notAllowed, std::vector<String>& parts)
{
    if (address.isEmpty() || ! address.startsWithChar (U'/')) return false;
    const auto& bytes = address.toStdString();
    for (std::size_t from = 0;;)
    {
        const auto slash = bytes.find ('/', from);
        const auto part = bytes.substr (from, slash == std::string::npos ? std::string::npos : slash - from);
        if (! part.empty() && part[0] != 0) parts.push_back (String (part));
        if (slash == std::string::npos) break;
        from = slash + 1;
    }
    const auto allowed = [notAllowed] (char32_t c) { return c >= U' ' && c <= U'~' && std::strchr (notAllowed, (int) c) == nullptr; };
    return std::all_of (parts.begin(), parts.end(), [&] (const String& part)
    {
        const auto chars = part.characters();
        return std::all_of (chars.begin(), chars.end(), allowed);
    });
}

// One part of a pattern against one part of an address. '?' any character; '*' any run
// (but at the address's end only if nothing follows it); "{a,bc}" one of the words;
// "[abc]", "[a-c]" and "[!abc]" one character in (or not in) the set. The sets' odd cases
// are kept (docs/framework/osc.md): a '-' looks at the character after it without taking
// it, so that's added again, and fails at the address's end; "[!]" and "[]" match nothing,
// taking no character.
class Glob
{
public:
    Glob (const char* patternEnd, const char* addressEnd) : pe (patternEnd), ae (addressEnd) {}

    bool matches (const char* p, const char* a) const
    {
        if (p == pe) return a == ae;
        switch (const char c = *p++)
        {
            case '?': return a != ae && matches (p, a + 1);
            case '*': return anyRun (p, a);
            case '{': return oneOfWords (p, a);
            case '[': return oneOfSet (p, a);
            default:  return a != ae && *a == c && matches (p, a + 1);
        }
    }

private:
    const char* const pe;
    const char* const ae;

    bool anyRun (const char* p, const char* a) const
    {
        for (;; ++a)
        {
            if (a == ae) return p == pe;
            if (matches (p, a)) return true;
        }
    }

    bool oneOfWords (const char* p, const char* a) const
    {
        std::vector<std::string> words (1);
        for (; p != pe; ++p)
        {
            if (*p == ',') words.emplace_back();
            else if (*p == '}')
            {
                const auto left = (std::size_t) (ae - a);
                return std::any_of (words.begin(), words.end(), [&] (const std::string& w)
                {
                    return left >= w.size() && std::memcmp (w.data(), a, w.size()) == 0 && matches (p + 1, a + w.size());
                });
            }
            else words.back() += *p;
        }
        return false;   // no '}'
    }

    bool oneOfSet (const char* p, const char* a) const
    {
        std::vector<char32_t> set;
        bool not_ = false;
        while (p != pe)
        {
            const char c = *p++;
            if (c == ']') return inSet (set, not_, p, a);
            if (c == '-')
            {
                if (! range (set, p, a)) return false;
            }
            else if (c == '!' && set.empty() && ! not_) not_ = true;
            else set.push_back ((char32_t) (unsigned char) c);
        }
        return false;   // no ']'
    }

    bool inSet (const std::vector<char32_t>& set, bool not_, const char* p, const char* a) const
    {
        if (set.empty()) return matches (p, a);
        if (a == ae) return false;
        const bool found = std::find (set.begin(), set.end(), (char32_t) (unsigned char) *a) != set.end();
        return found != not_ && matches (p, a + 1);
    }

    // After a '-': from the set's last character to the next one (looked at, not taken;
    // 0 at the pattern's end). A '-' just before ']' is itself.
    bool range (std::vector<char32_t>& set, const char* p, const char* a) const
    {
        if (a == ae) return false;
        const char32_t to = p == pe ? 0 : (char32_t) (unsigned char) *p;
        if (to == U']')
        {
            set.push_back (U'-');
            return true;
        }
        if (set.empty() || to == U',' || to == U'{' || to == U'}') return false;
        for (auto c = set.back(); c < to;) set.push_back (++c);
        return true;
    }
};

bool partMatches (const String& pattern, const String& address)
{
    const char* const p = pattern.toRawUTF8();
    const char* const a = address.toRawUTF8();
    const char* const pe = p + std::strlen (p);
    const char* const ae = a + std::strlen (a);
    return Glob (pe, ae).matches (p, a);
}
} // namespace

Address::Address (const String& address) : asString (address.trimCharactersAtEnd ("/"))
{
    valid = splitIntoParts (address, " #*,?/[]{}", symbols);
}

AddressPattern::AddressPattern (const String& address) : asString (address.trimCharactersAtEnd ("/"))
{
    valid = splitIntoParts (address, " #/", symbols);
    wildcards = asString.containsAnyOf ("*?{}[]");
}

// Without wildcards, the same words; with them, as many parts, each matching.
bool AddressPattern::matches (const Address& address) const
{
    if (! wildcards) return asString == address.asString;
    if (symbols.size() != address.symbols.size()) return false;
    for (size_t i = 0; i < symbols.size(); ++i)
        if (! partMatches (symbols[i], address.symbols[i])) return false;
    return true;
}

//==============================================================================
// Writing a packet

namespace
{
// Zeros after `count` bytes to make a multiple of four.
std::size_t padFor (std::size_t count) { return (4 - count % 4) % 4; }

struct PacketWriter
{
    std::string out;

    void int32 (std::uint32_t v)
    {
        for (int shift = 24; shift >= 0; shift -= 8) out += (char) (v >> shift);
    }

    void words (const String& text)   // to its first zero, then its zero, padded
    {
        const char* const utf8 = text.toRawUTF8();
        const auto length = std::strlen (utf8) + 1;
        out.append (utf8, length);
        out.append (padFor (length), '\0');
    }

    void blob (const Blob& b)
    {
        int32 ((std::uint32_t) b.size());
        out.append (reinterpret_cast<const char*> (b.data()), b.size());
        out.append (padFor (b.size()), '\0');
    }

    void argument (const Argument& a)
    {
        switch (a.getType())
        {
            case types::int32:   int32 ((std::uint32_t) a.getInt32()); break;
            case types::float32: { float f = a.getFloat32(); std::uint32_t bits; std::memcpy (&bits, &f, 4); int32 (bits); break; }
            case types::string:  words (a.getString()); break;
            case types::blob:    blob (a.getBlob()); break;
            case types::colour:  int32 (a.getColour().toInt32()); break;
            default:             break;
        }
    }

    // Its address, ",ift…" (its types), then each argument.
    bool message (const Message& m)
    {
        if (! m.getAddressPattern().isValid()) return false;
        words (m.getAddressPattern().toString());
        std::string tags (",");
        for (const auto& a : m) tags += a.getType();
        out.append (tags.c_str(), tags.size() + 1);
        out.append (padFor (tags.size() + 1), '\0');
        for (const auto& a : m) argument (a);
        return true;
    }

    // "#bundle", its time, then each element after its size.
    bool bundle (const Bundle& b)
    {
        words ("#bundle");
        const auto time = b.getTimeTag().getRawTimeTag();
        int32 ((std::uint32_t) (time >> 32));
        int32 ((std::uint32_t) time);
        for (const auto& e : b)
        {
            const auto sizeAt = out.size();
            int32 (0);
            if (! (e.isBundle() ? bundle (e.getBundle()) : message (e.getMessage()))) return false;
            const auto size = (std::uint32_t) (out.size() - sizeAt - 4);
            for (int i = 0; i < 4; ++i) out[sizeAt + (size_t) i] = (char) (size >> (24 - 8 * i));
        }
        return true;
    }
};
} // namespace

std::string write (const Message& m)
{
    PacketWriter w;
    return w.message (m) ? std::move (w.out) : std::string();
}

std::string write (const Bundle& b)
{
    PacketWriter w;
    return w.bundle (b) ? std::move (w.out) : std::string();
}

//==============================================================================
// Reading a packet. Anything not right throws NotOsc: the packet is nothing.

namespace
{
struct NotOsc {};

struct PacketReader
{
    const char* bytes;
    std::int64_t size, at = 0;
    int depth = 0;

    static constexpr int deepest = 64;

    std::int64_t left() const { return size - at; }
    bool done() const { return at >= size; }
    void needs (std::int64_t count) const
    {
        if (left() < count) throw NotOsc();
    }
    char next() { return done() ? (char) 0 : bytes[at++]; }

    std::uint32_t word()   // big-endian; the caller has made sure of four bytes
    {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v = v << 8 | (unsigned char) bytes[at++];
        return v;
    }

    // Zeros to a multiple of four after `count` bytes.
    void padding (std::size_t count)
    {
        for (auto n = padFor (count); n > 0; --n)
            if (done() || next() != 0) throw NotOsc();
    }

    String words()
    {
        needs (4);
        const auto start = at;
        std::string utf8;
        for (char c; ! done() && (c = bytes[at++]) != 0;) utf8 += c;
        if (bytes[at - 1] != 0) throw NotOsc();   // the packet ended before its zero
        padding ((std::size_t) (at - start));
        return String (std::move (utf8));
    }

    // Its size, then as much of it as there is (all that's left for a size below 0).
    Blob blob()
    {
        needs (4);
        const auto stated = (std::int32_t) word();
        needs ((std::int32_t) ((std::uint32_t) stated + 3u) % 4);   // (as it always was: never more than 3)
        const auto count = stated < 0 ? left() : std::min<std::int64_t> (stated, left());
        Blob b (reinterpret_cast<const std::uint8_t*> (bytes + at), reinterpret_cast<const std::uint8_t*> (bytes + at + count));
        at += count;
        padding ((std::size_t) count);
        return b;
    }

    std::vector<Type> typeTags()
    {
        needs (4);
        if (next() != ',') throw NotOsc();
        std::vector<Type> tags;
        for (;;)
        {
            if (done()) throw NotOsc();
            const Type t = next();
            if (t == 0) break;
            if (! types::isSupported (t)) throw NotOsc();
            tags.push_back (t);
        }
        padding (tags.size() + 2);
        return tags;
    }

    Argument argument (Type t)
    {
        needs (4);   // each kind needs at least a word
        switch (t)
        {
            case types::int32:   return Argument ((std::int32_t) word());
            case types::float32: { const auto bits = word(); float f; std::memcpy (&f, &bits, 4); return Argument (f); }
            case types::string:  return Argument (words());
            case types::blob:    return Argument (blob());
            case types::colour:  return Argument (Colour::fromInt32 (word()));
            default:             throw NotOsc();
        }
    }

    Message message()
    {
        AddressPattern pattern (words());
        if (! pattern.isValid()) throw NotOsc();
        const auto tags = typeTags();
        Message m (std::move (pattern));
        for (const auto t : tags) m.addArgument (argument (t));
        return m;
    }

    // Elements until the packet ends or `most` bytes are read; no more than 64 deep.
    Bundle bundle (std::size_t most = std::numeric_limits<std::size_t>::max())
    {
        if (depth >= deepest) throw NotOsc();
        struct Level
        {
            int& d;
            explicit Level (int& depthNow) : d (++depthNow) {}
            ~Level() { --d; }
        } level { depth };
        needs (16);
        if (words() != "#bundle") throw NotOsc();
        needs (8);
        const std::uint64_t high = word();
        Bundle b (TimeTag (high << 32 | word()));
        std::size_t read = 16;
        while (! done() && read < most)
        {
            const auto before = at;
            b.addElement (element());
            read += (std::size_t) (at - before);
        }
        return b;
    }

    Bundle::Element element()
    {
        needs (4);
        const auto stated = (std::size_t) (std::int32_t) word();
        if (stated < 4) throw NotOsc();
        return elementOf (stated);
    }

    // A message or a bundle, which must be exactly this long.
    Bundle::Element elementOf (std::size_t length)
    {
        needs ((std::int64_t) length);
        const auto start = (std::size_t) at;
        const char first = done() ? (char) 0 : bytes[at];
        const auto exactly = [&] (auto made)
        {
            if ((std::size_t) at - start != length) throw NotOsc();
            return Bundle::Element (std::move (made));
        };
        if (first == '/') return exactly (message());
        if (first == '#') return exactly (bundle (length - 4));
        throw NotOsc();
    }
};
} // namespace

std::optional<Bundle::Element> read (const void* data, std::size_t size)
{
    if (data == nullptr || size == 0) return std::nullopt;
    PacketReader reader { static_cast<const char*> (data), (std::int64_t) size };
    try
    {
        return reader.elementOf (size);
    }
    catch (const NotOsc&)
    {
        return std::nullopt;
    }
}

//==============================================================================
// Sender

// From a socket of its own on any free port, broadcasting allowed.
bool Sender::connect (const String& host, int port)
{
    disconnect();
    owned = std::make_unique<DatagramSocket> (true);
    targetHost = host;
    targetPort = port;
    if (! owned->bindToPort (0))
    {
        owned.reset();
        return false;
    }
    socket = owned.get();
    return true;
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

// Whole, or false.
bool Sender::sendPacket (const std::string& packet, const String& host, int port)
{
    return socket != nullptr && ! packet.empty() && socket->write (host, port, packet.data(), (int) packet.size()) == (int) packet.size();
}

bool Sender::send (const Message& m) { return sendPacket (write (m), targetHost, targetPort); }
bool Sender::send (const Bundle& b) { return sendPacket (write (b), targetHost, targetPort); }
bool Sender::sendToIPAddress (const String& host, int port, const Message& m) { return sendPacket (write (m), host, port); }
bool Sender::sendToIPAddress (const String& host, int port, const Bundle& b) { return sendPacket (write (b), host, port); }

//==============================================================================
// Receiver

// Its own thread: each packet of four bytes or more (to 64 KB), looked for every 100 ms.
struct Receiver::Reader : public Thread
{
    Reader (Receiver& r, const String& threadName) : Thread (threadName), receiver (r) {}
    ~Reader() override { stopThread (10000); }

    void run() override
    {
        std::vector<char> packet (65535);
        while (! threadShouldExit())
        {
            auto* const s = receiver.socket;
            if (s == nullptr) return;
            const int ready = s->waitUntilReady (true, 100);
            if (ready < 0 || threadShouldExit()) return;
            if (ready == 0) continue;
            const int got = s->read (packet.data(), (int) packet.size(), false);
            if (got >= 4) receiver.handleBuffer (packet.data(), (std::size_t) got);
        }
    }

    Receiver& receiver;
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

// A port that can't be had keeps its socket, unread.
bool Receiver::connect (int portNumber)
{
    disconnect();
    owned = std::make_unique<DatagramSocket> (false);
    socket = owned.get();
    if (! owned->bindToPort (portNumber)) return false;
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

// The thread told to stop, its socket shut to wake it, then waited for.
bool Receiver::disconnect()
{
    if (socket == nullptr) return true;
    if (reader != nullptr) reader->signalThreadShouldExit();
    if (owned != nullptr) owned->shutdown();
    if (reader != nullptr) reader->waitForThreadToExit (10000);
    reader.reset();
    socket = nullptr;
    owned.reset();
    return true;
}

void Receiver::addListener (const Address& address, std::function<void (const Message&)> call, bool onMessageThread)
{
    addressed.push_back ({ address, std::move (call), onMessageThread });
}

// Given at once on this thread first, then posted to the message thread (only if someone
// there listens, and only while the receiver is still here).
void Receiver::handleBuffer (const char* data, std::size_t size)
{
    const auto content = read (data, size);
    if (! content)
    {
        if (onFormatError) onFormatError (data, (int) size);
        return;
    }
    const auto tell = [this] (const Bundle::Element& e, bool messageThread)
    {
        const auto& atOnce = messageThread ? onMessage : onMessageNow;
        const auto& bundleAtOnce = messageThread ? onBundle : onBundleNow;
        if (e.isMessage() && atOnce) atOnce (e.getMessage());
        if (e.isBundle() && bundleAtOnce) bundleAtOnce (e.getBundle());
        if (! e.isMessage()) return;
        for (const auto& a : addressed)
            if (a.onMessageThread == messageThread && a.call && e.getMessage().getAddressPattern().matches (a.address)) a.call (e.getMessage());
    };
    tell (*content, false);

    const bool someoneLater = onMessage || onBundle
                           || std::any_of (addressed.begin(), addressed.end(), [] (const Addressed& a) { return a.onMessageThread; });
    if (! someoneLater) return;
    messages::post ([tell, stillHere = std::weak_ptr<bool> (alive), element = *content]
    {
        if (const auto here = stillHere.lock(); here != nullptr && *here) tell (element, true);
    });
}

} // namespace kf::osc
