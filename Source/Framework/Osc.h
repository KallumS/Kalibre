/*
    kf::osc - Open Sound Control, in place of juce_osc (stage 6, decision
    0199, layer 6, piece 5). docs/framework/osc.md explains it.

    What a control surface app (TouchOSC, Lemur, Open Stage Control, a
    script) says to Kalibre and hears back, as datagrams (kf::DatagramSocket):
    a message is an address ("/kalibre/track/2/volume") and arguments, a
    bundle a time and messages or bundles. OSC 1.0's types as JUCE's has
    them: 32-bit whole numbers ('i'), floats ('f'), text ('s'), blobs of bytes
    ('b') and colours ('r'); nothing else.

    Written and read as JUCE's OSCOutputStream and OSCInputStream do, byte for
    byte and rule for rule: big-endian numbers, text with its zero and padded
    to four bytes, a blob's size first, a bundle's elements each with its
    size; a packet that isn't right (cut short, a missing zero, a type JUCE
    doesn't know, an address that isn't one, bundles more than 64 deep, an
    element's size wrong) read as nothing, where JUCE's receiver gave it to
    its format error handler. Addresses and patterns as JUCE's make and
    match them: printable ASCII, the characters each may not hold, a
    trailing '/' dropped; '?', '*', "[a-z]", "[!abc]" and "{one,two}" matched
    part by part, quirks and all (docs/framework/osc.md).

    Proved against JUCE's in Tests/App/TestOwnNetwork.cpp. No JUCE. Not for
    the audio thread: messages hold text and grow.
*/

#pragma once

#include "Clock.h"
#include "Sockets.h"
#include "Text.h"
#include "Threads.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kf::osc
{

using Type = char;
namespace types
{
    constexpr Type int32 = 'i', float32 = 'f', string = 's', blob = 'b', colour = 'r';
    constexpr bool isSupported (Type t) { return t == int32 || t == float32 || t == string || t == blob || t == colour; }
}

// A colour as OSC carries it: red in the top byte, alpha in the bottom (JUCE's OSCColour).
struct Colour
{
    std::uint8_t red = 0, green = 0, blue = 0, alpha = 0;
    std::uint32_t toInt32() const noexcept;
    static Colour fromInt32 (std::uint32_t) noexcept;
    bool operator== (const Colour& o) const noexcept { return toInt32() == o.toInt32(); }
};

// When a bundle is meant for: NTP's seconds since 1900 and a fraction, 1 for "now".
class TimeTag
{
public:
    TimeTag() noexcept = default;
    explicit TimeTag (std::uint64_t rawTimeTag) noexcept : raw (rawTimeTag) {}
    explicit TimeTag (const Time&) noexcept;
    Time toTime() const noexcept;
    std::uint64_t getRawTimeTag() const noexcept { return raw; }
    bool isImmediately() const noexcept { return raw == 1; }
    bool operator== (const TimeTag& o) const noexcept { return raw == o.raw; }
    static const TimeTag immediately;
private:
    std::uint64_t raw = 1;
};

using Blob = std::vector<std::uint8_t>;

class Argument
{
public:
    Argument (std::int32_t v) : type (types::int32), intValue (v) {}
    Argument (float v) : type (types::float32), floatValue (v) {}
    Argument (const String& s) : type (types::string), stringValue (s) {}
    Argument (const char* s) : Argument (String (s)) {}
    Argument (Blob b) : type (types::blob), blob (std::move (b)) {}
    Argument (Colour c) : type (types::colour), intValue ((std::int32_t) c.toInt32()) {}

    Type getType() const noexcept { return type; }
    bool isInt32() const noexcept { return type == types::int32; }
    bool isFloat32() const noexcept { return type == types::float32; }
    bool isString() const noexcept { return type == types::string; }
    bool isBlob() const noexcept { return type == types::blob; }
    bool isColour() const noexcept { return type == types::colour; }

    // Of another type: 0, nothing (as JUCE's, which also asserts).
    std::int32_t getInt32() const noexcept { return isInt32() ? intValue : 0; }
    float getFloat32() const noexcept { return isFloat32() ? floatValue : 0.0f; }
    String getString() const { return isString() ? stringValue : String(); }
    const Blob& getBlob() const noexcept { return blob; }
    Colour getColour() const noexcept { return isColour() ? Colour::fromInt32 ((std::uint32_t) intValue) : Colour {}; }

private:
    Type type;
    std::int32_t intValue = 0;
    float floatValue = 0.0f;
    String stringValue;
    Blob blob;
};

// An address a message may be sent to ("/kalibre/play"), as a listener names one.
class Address
{
public:
    Address (const String&);
    Address (const char* s) : Address (String (s)) {}
    bool isValid() const noexcept { return valid; }     // JUCE's would have thrown
    String toString() const { return asString; }         // a trailing '/' dropped
    bool operator== (const Address& o) const { return asString == o.asString; }
    bool operator!= (const Address& o) const { return ! (*this == o); }
private:
    std::vector<String> symbols;
    String asString;
    bool valid = false;
    friend class AddressPattern;
};

// A message's address, which may hold wildcards: ? * [] {}.
class AddressPattern
{
public:
    AddressPattern (const String&);
    AddressPattern (const char* s) : AddressPattern (String (s)) {}
    bool isValid() const noexcept { return valid; }
    bool matches (const Address&) const;
    bool containsWildcards() const noexcept { return wildcards; }
    String toString() const { return asString; }
    bool operator== (const AddressPattern& o) const { return asString == o.asString; }
    bool operator!= (const AddressPattern& o) const { return ! (*this == o); }
private:
    std::vector<String> symbols;
    String asString;
    bool valid = false, wildcards = false;
};

class Message
{
public:
    explicit Message (AddressPattern ap) : pattern (std::move (ap)) {}
    template <typename First, typename... Rest>
    Message (AddressPattern ap, First&& first, Rest&&... rest) : pattern (std::move (ap))
    {
        add (std::forward<First> (first), std::forward<Rest> (rest)...);
    }

    void setAddressPattern (AddressPattern ap) { pattern = std::move (ap); }
    const AddressPattern& getAddressPattern() const noexcept { return pattern; }

    int size() const noexcept { return (int) arguments.size(); }
    bool isEmpty() const noexcept { return arguments.empty(); }
    const Argument& operator[] (int i) const { return arguments[(size_t) i]; }
    std::vector<Argument>::const_iterator begin() const noexcept { return arguments.begin(); }
    std::vector<Argument>::const_iterator end() const noexcept { return arguments.end(); }
    void clear() { arguments.clear(); }

    void addInt32 (std::int32_t v) { arguments.emplace_back (v); }
    void addFloat32 (float v) { arguments.emplace_back (v); }
    void addString (const String& v) { arguments.emplace_back (v); }
    void addBlob (Blob v) { arguments.emplace_back (std::move (v)); }
    void addColour (Colour v) { arguments.emplace_back (v); }
    void addArgument (Argument a) { arguments.push_back (std::move (a)); }

private:
    AddressPattern pattern;
    std::vector<Argument> arguments;
    template <typename A, typename... Rest>
    void add (A&& a, Rest&&... rest)
    {
        arguments.emplace_back (std::forward<A> (a));
        if constexpr (sizeof... (rest) > 0) add (std::forward<Rest> (rest)...);
    }
};

class Bundle
{
public:
    // A message or a bundle.
    class Element
    {
    public:
        Element (Message m) : message (std::make_shared<Message> (std::move (m))) {}
        Element (Bundle b) : bundle (std::make_shared<Bundle> (std::move (b))) {}
        bool isMessage() const noexcept { return message != nullptr; }
        bool isBundle() const noexcept { return bundle != nullptr; }
        const Message& getMessage() const { return *message; }
        const Bundle& getBundle() const { return *bundle; }
    private:
        std::shared_ptr<const Message> message;
        std::shared_ptr<const Bundle> bundle;
    };

    Bundle() = default;
    explicit Bundle (TimeTag t) : timeTag (t) {}
    TimeTag getTimeTag() const noexcept { return timeTag; }
    void setTimeTag (TimeTag t) noexcept { timeTag = t; }
    int size() const noexcept { return (int) elements.size(); }
    bool isEmpty() const noexcept { return elements.empty(); }
    const Element& operator[] (int i) const { return elements[(size_t) i]; }
    std::vector<Element>::const_iterator begin() const noexcept { return elements.begin(); }
    std::vector<Element>::const_iterator end() const noexcept { return elements.end(); }
    void addElement (Element e) { elements.push_back (std::move (e)); }

private:
    TimeTag timeTag;
    std::vector<Element> elements;
};

//==============================================================================
// The bytes of a packet, as JUCE's OSCOutputStream writes them; "" if the address isn't one.
std::string write (const Message&);
std::string write (const Bundle&);
// A packet read as JUCE's receiver reads one; nothing where JUCE's had a format error.
std::optional<Bundle::Element> read (const void* data, std::size_t size);

//==============================================================================
// Sends packets from a datagram socket of its own (any free port), as JUCE's OSCSender.
class Sender
{
public:
    Sender() = default;
    ~Sender() { disconnect(); }
    bool connect (const String& targetHostName, int targetPortNumber);
    bool connectToSocket (DatagramSocket&, const String& targetHostName, int targetPortNumber);
    bool disconnect();
    bool send (const Message&);
    bool send (const Bundle&);
    bool sendToIPAddress (const String& host, int port, const Message&);
    bool sendToIPAddress (const String& host, int port, const Bundle&);
private:
    std::unique_ptr<DatagramSocket> owned;
    DatagramSocket* socket = nullptr;
    String targetHost;
    int targetPort = 0;
    bool sendPacket (const std::string&, const String& host, int port);
};

// Listens on a port, as JUCE's OSCReceiver: its own thread reads each packet; what's read
// is given at once on that thread (the ...Now calls, JUCE's RealtimeCallback) and then on
// the message thread (JUCE's MessageLoopCallback). Set the calls before connecting.
class Receiver
{
public:
    explicit Receiver (const String& threadName = "Kalibre OSC");
    ~Receiver();

    bool connect (int portNumber);
    bool connectToSocket (DatagramSocket&);
    bool disconnect();

    std::function<void (const Message&)> onMessage, onMessageNow;
    std::function<void (const Bundle&)> onBundle, onBundleNow;
    // A message whose pattern matches this address (each match, as JUCE's ListenerWithOSCAddress).
    void addListener (const Address&, std::function<void (const Message&)>, bool onMessageThread = true);
    // A packet that isn't OSC, on the receiver's thread.
    std::function<void (const char* data, int size)> onFormatError;

    // A packet as if it had come (the receiver's thread's work): the tests.
    void handleBuffer (const char* data, std::size_t size);

private:
    struct Reader;
    std::unique_ptr<Reader> reader;
    std::unique_ptr<DatagramSocket> owned;
    DatagramSocket* socket = nullptr;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    struct Addressed { Address address; std::function<void (const Message&)> call; bool onMessageThread; };
    std::vector<Addressed> addressed;
    String name;
    void startReading();
};

} // namespace kf::osc
