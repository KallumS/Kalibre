// kf's network and other programs against JUCE's (decision 0199, layer 6, piece 5): OSC
// messages and bundles made by chance written to the byte as JUCE's OSCOutputStream writes
// them and each read by the other (JUCE's through its own receiver), spoilt packets read as
// JUCE reads them, address patterns matched as JUCE's; sockets, TCP and UDP, talking to
// JUCE's both ways on this computer (127.0.0.1 only, ports the system gives, never Kalibre's
// own), refused, closed and timed out as JUCE's; programs run, read, killed and their exit
// codes as JUCE's ChildProcess; system libraries opened as JUCE's DynamicLibrary; addresses
// read, escaped and unescaped as JUCE's URL; JSON read as JUCE's var reads it.
//
// JUCE's answers are kept (0199 layer 7, piece 8: Tests/App/References/network/), and
// Kalibre's are checked against them on every system, JUCE asked too while it's here. The
// OSC cases are made in Kalibre's types (JUCE's copies made of them, to be asked); the
// sockets' and programs' conversations, JUCE's with itself, a file per system (they rest on
// the system's own sockets and shell), and Kalibre talks to itself as well as to JUCE.
#include "Check.h"
#include "Messages.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Files.h"
#include "Json.h"
#include "Maths.h"
#include "Osc.h"
#include "Programs.h"
#include "References.h"
#include "Sockets.h"
#include "Url.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_core/juce_core.h>
 #include <juce_events/juce_events.h>
 #include <juce_osc/juce_osc.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <random>
#include <thread>

#if KF_WINDOWS
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif

namespace
{
namespace refs = kal::testing::references;

int failures = 0;
void same (bool ok, const char* what, const std::string& detail = {})
{
    if (ok) return;
    if (++failures > 25) return;
    const auto line = std::string ("  differs: ") + what + " " + detail.substr (0, 400) + "\n";
    std::printf ("%s", line.c_str());
    // Kept in the scratch folder's "network differ.txt" too.
    const auto folder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests");
    folder.createDirectory();
    folder.getChildFile ("network differ.txt").appendText (kf::String (line), false, false, "\n");
}

// Kalibre's lines against JUCE's kept ones, a few shown.
int apart (const char* name, const std::vector<std::string>& ours)
{
    const int n = refs::differingLines (name, ours);
    std::printf ("  %s: %d of %d apart from JUCE's\n", name, n, (int) ours.size());
    return n;
}

// The same for words kept whole (a conversation), this system's.
int apartFromWords (const std::vector<std::string>& theirs, const std::vector<std::string>& ours, const char* what)
{
    int n = theirs.size() == ours.size() ? 0 : 1;
    if (n != 0) std::printf ("  %s: %d lines, JUCE's %d\n", what, (int) ours.size(), (int) theirs.size());
    for (size_t i = 0; i < ours.size() && i < theirs.size(); ++i)
        if (ours[i] != theirs[i] && ++n <= 6) std::printf ("  %s, %d: Kalibre's \"%s\", JUCE's \"%s\"\n", what, (int) i, ours[i].c_str(), theirs[i].c_str());
    return n;
}

std::string hex (const std::string& b)
{
    static const char* d = "0123456789abcdef";
    std::string out;
    for (unsigned char c : b) { out += d[c >> 4]; out += d[c & 15]; }
    return out;
}
std::string hexOf (std::uint64_t v) { char b[32]; std::snprintf (b, sizeof b, "%llx", (unsigned long long) v); return b; }
std::string exactly (double v) { if (v != v) return "nan"; char b[48]; std::snprintf (b, sizeof b, "%a", v); return b; }

#if KALIBRE_TESTS_ASK_JUCE
juce::String asJuce (const std::string& s) { const char* p = s.data(); return juce::String (juce::CharPointer_UTF8 (p), juce::CharPointer_UTF8 (p + s.size())); }
#endif

//==============================================================================
// OSC made by chance, in Kalibre's types. Each draw is a step of its own: C++ leaves the
// order of a call's arguments, and of + and |'s two sides, to the compiler (Build 908).
struct Rng
{
    std::mt19937 r;
    explicit Rng (unsigned seed) : r (seed) {}
    int upTo (int n) { return (int) (r() % (unsigned) n); }
    bool chance (int inN) { return upTo (inN) == 0; }
    std::uint64_t sixtyFour() { const auto high = (std::uint64_t) r() << 32; return high | r(); }
};

std::string randomText (Rng& g, int most, bool broken)
{
    static const char* const bits[] = { "a", "Kal", " ", "/", "#", "caf\xc3\xa9", "\xf0\x9f\x8e\xb9", "0", "{x}", "\t" };
    std::string s;
    const int n = g.upTo (most + 1);
    for (int i = 0; i < n; ++i)
    {
        if (broken && g.chance (6)) s += (char) (0x80 + g.upTo (0x80));
        else s += bits[g.upTo ((int) std::size (bits))];
    }
    return s;
}

std::string randomAddress (Rng& g)
{
    static const char chars[] = "abcxyz019-_.!~*?[]{},";
    std::string s;
    const int parts = 1 + g.upTo (4);
    for (int p = 0; p < parts; ++p)
    {
        s += '/';
        const int n = 1 + g.upTo (6);
        for (int i = 0; i < n; ++i) s += chars[g.upTo ((int) sizeof (chars) - 1)];
    }
    if (g.chance (8)) s += '/';
    return s;
}

void addArgument (Rng& g, kf::osc::Message& k)
{
    switch (g.upTo (5))
    {
        case 0: k.addInt32 ((std::int32_t) g.r()); break;
        case 1:
        {
            std::uint32_t bits = g.r();
            if (g.chance (3)) { const float f = (float) (g.upTo (20000) - 10000) / 7.0f; std::memcpy (&bits, &f, 4); }
            float f; std::memcpy (&f, &bits, 4);
            if (f != f) { bits = 0x7fc00000u; std::memcpy (&f, &bits, 4); }   // one quiet NaN
            k.addFloat32 (f);
            break;
        }
        case 2: k.addString (kf::String (randomText (g, 12, false))); break;
        case 3:
        {
            const int n = g.upTo (40);
            kf::osc::Blob b;
            for (int i = 0; i < n; ++i) b.push_back ((std::uint8_t) g.r());
            k.addBlob (b);
            break;
        }
        default: k.addColour (kf::osc::Colour::fromInt32 ((std::uint32_t) g.r())); break;
    }
}

// A valid pattern (JUCE's constructor throws on any other; Kalibre's says so, as JUCE's
// does: the patterns' test).
std::string validAddress (Rng& g)
{
    for (;;)
    {
        const auto a = randomAddress (g);
        if (kf::osc::AddressPattern (kf::String (a)).isValid()) return a;
    }
}

kf::osc::Message randomMessage (Rng& g)
{
    kf::osc::Message m ((kf::osc::AddressPattern (kf::String (validAddress (g)))));
    const int n = g.upTo (6);
    for (int i = 0; i < n; ++i) addArgument (g, m);
    return m;
}

kf::osc::Bundle randomBundle (Rng& g, int depth)
{
    const auto tt = g.chance (3) ? (std::uint64_t) 1 : g.sixtyFour();
    kf::osc::Bundle b ((kf::osc::TimeTag (tt)));
    const int n = g.upTo (4);
    for (int i = 0; i < n; ++i)
    {
        if (depth < 3 && g.chance (3)) b.addElement (randomBundle (g, depth + 1));
        else b.addElement (randomMessage (g));
    }
    return b;
}

// What a message or bundle holds, in words.
std::string describe (const kf::osc::Message& m)
{
    std::string s = "M " + m.getAddressPattern().toString().toStdString() + " [";
    for (auto& a : m)
    {
        s += a.getType();
        s += ':';
        if (a.isInt32()) s += std::to_string (a.getInt32());
        else if (a.isFloat32()) { std::uint32_t u; const float f = a.getFloat32(); std::memcpy (&u, &f, 4); s += hexOf (u); }
        else if (a.isString()) s += hex (a.getString().toStdString());
        else if (a.isBlob()) s += hex (std::string ((const char*) a.getBlob().data(), a.getBlob().size()));
        else if (a.isColour()) s += hexOf (a.getColour().toInt32());
        s += ',';
    }
    return s + "]";
}
std::string describe (const kf::osc::Bundle& b)
{
    std::string s = "B " + hexOf (b.getTimeTag().getRawTimeTag()) + " {";
    for (auto& e : b) s += (e.isBundle() ? describe (e.getBundle()) : describe (e.getMessage())) + ";";
    return s + "}";
}
std::string describe (const std::optional<kf::osc::Bundle::Element>& e)
{
    if (! e) return "format error";
    return e->isBundle() ? describe (e->getBundle()) : describe (e->getMessage());
}

#if KALIBRE_TESTS_ASK_JUCE
std::string describe (const juce::OSCMessage& m)
{
    std::string s = "M " + m.getAddressPattern().toString().toStdString() + " [";
    for (auto& a : m)
    {
        s += a.getType();
        s += ':';
        if (a.isInt32()) s += std::to_string (a.getInt32());
        else if (a.isFloat32()) { std::uint32_t u; const float f = a.getFloat32(); std::memcpy (&u, &f, 4); s += hexOf (u); }
        else if (a.isString()) s += hex (a.getString().toStdString());
        else if (a.isBlob()) s += hex (std::string ((const char*) a.getBlob().getData(), a.getBlob().getSize()));
        else if (a.isColour()) s += hexOf (a.getColour().toInt32());
        s += ',';
    }
    return s + "]";
}
std::string describe (const juce::OSCBundle& b)
{
    std::string s = "B " + hexOf (b.getTimeTag().getRawTimeTag()) + " {";
    for (auto& e : b) s += (e.isBundle() ? describe (e.getBundle()) : describe (e.getMessage())) + ";";
    return s + "}";
}

// JUCE's copy of one of Kalibre's, made by JUCE's own calls.
juce::OSCMessage juceOf (const kf::osc::Message& m)
{
    juce::OSCMessage j ((juce::OSCAddressPattern (asJuce (m.getAddressPattern().toString().toStdString()))));
    for (auto& a : m)
    {
        if (a.isInt32()) j.addInt32 (a.getInt32());
        else if (a.isFloat32()) j.addFloat32 (a.getFloat32());
        else if (a.isString()) j.addString (asJuce (a.getString().toStdString()));
        else if (a.isBlob()) { juce::MemoryBlock b (a.getBlob().data(), a.getBlob().size()); j.addBlob (b); }
        else if (a.isColour()) j.addColour (juce::OSCColour::fromInt32 (a.getColour().toInt32()));
    }
    return j;
}
juce::OSCBundle juceOf (const kf::osc::Bundle& b)
{
    juce::OSCBundle j ((juce::OSCTimeTag (b.getTimeTag().getRawTimeTag())));
    for (auto& e : b)
    {
        if (e.isBundle()) j.addElement (juceOf (e.getBundle()));
        else j.addElement (juceOf (e.getMessage()));
    }
    return j;
}

//==============================================================================
// JUCE's own writer and reader, through its own sender and receiver on this computer.
struct JuceWire : private juce::OSCReceiver::Listener<juce::OSCReceiver::RealtimeCallback>
{
    juce::DatagramSocket catcher { false };      // where JUCE's sender's packets are caught
    juce::DatagramSocket receiving { false };    // what JUCE's receiver reads
    juce::OSCSender sender;
    juce::OSCReceiver receiver;
    int catcherPort = 0, receivingPort = 0;
    std::mutex lock;
    std::condition_variable cv;
    std::deque<std::string> heard;

    JuceWire()
    {
        catcher.bindToPort (0, "127.0.0.1");
        catcherPort = catcher.getBoundPort();
        receiving.bindToPort (0, "127.0.0.1");
        receivingPort = receiving.getBoundPort();
        sender.connect ("127.0.0.1", catcherPort);
        receiver.addListener (this);
        receiver.registerFormatErrorHandler ([this] (const char*, int) { push ("format error"); });
        receiver.connectToSocket (receiving);
    }
    ~JuceWire() override { receiver.disconnect(); }

    void push (std::string s)
    {
        { const std::lock_guard<std::mutex> l (lock); heard.push_back (std::move (s)); }
        cv.notify_all();
    }
    void oscMessageReceived (const juce::OSCMessage& m) override { push (describe (m)); }
    void oscBundleReceived (const juce::OSCBundle& b) override { push (describe (b)); }

    std::string caught()
    {
        if (catcher.waitUntilReady (true, 3000) != 1) return "(nothing came)";
        std::string b (70000, '\0');
        const int n = catcher.read (b.data(), (int) b.size(), false);
        b.resize ((size_t) std::max (0, n));
        return b;
    }
    template <typename T> std::string bytesOf (const T& t) { sender.send (t); return caught(); }

    // What JUCE's receiver made of these bytes, sent to it by kf's socket.
    std::string readByJuce (kf::DatagramSocket& from, const std::string& bytes)
    {
        from.write ("127.0.0.1", receivingPort, bytes.data(), (int) bytes.size());
        std::unique_lock<std::mutex> l (lock);
        if (! cv.wait_for (l, std::chrono::seconds (3), [this] { return ! heard.empty(); })) return "(nothing heard)";
        auto s = heard.front();
        heard.pop_front();
        return s;
    }
};
#endif
} // namespace

TEST ("stage 6 (0199, layer 6): kf's OSC messages and bundles are JUCE's to the byte, and each reads the other's, on 3,000 made by chance (time tags too)")
{
    failures = 0;
   #if KALIBRE_TESTS_ASK_JUCE
    JuceWire juce;
    kf::DatagramSocket out (false);
    std::vector<std::string> juces;
   #endif
    std::vector<std::string> ours;
    Rng g (199);
    int compared = 0, unreadable = 0;
    for (int round = 0; round < 3000; ++round)
    {
        std::string kfBytes, original;
       #if KALIBRE_TESTS_ASK_JUCE
        std::string juceBytes;
       #endif
        if (g.chance (3))
        {
            const auto b = randomBundle (g, 0);
            original = describe (b);
            kfBytes = kf::osc::write (b);
           #if KALIBRE_TESTS_ASK_JUCE
            const auto j = juceOf (b);
            same (describe (j) == original, "a bundle built alike", original);
            juceBytes = juce.bytesOf (j);
           #endif
        }
        else
        {
            const auto m = randomMessage (g);
            original = describe (m);
            kfBytes = kf::osc::write (m);
           #if KALIBRE_TESTS_ASK_JUCE
            const auto j = juceOf (m);
            same (describe (j) == original, "a message built alike", original);
            juceBytes = juce.bytesOf (j);
           #endif
        }
        // Kalibre's bytes, and what reading them gives; JUCE's bytes, and what JUCE's own
        // receiver made of Kalibre's. JUCE's can't read an empty blob at the very end of a
        // packet (it asks for 3 bytes more): Kalibre's reads it as JUCE's does, an error.
        const auto ownRead = describe (kf::osc::read (kfBytes.data(), kfBytes.size()));
        ours.push_back (hex (kfBytes) + " " + ownRead);
       #if KALIBRE_TESTS_ASK_JUCE
        const auto juceRead = juce.readByJuce (out, kfBytes);
        juces.push_back (hex (juceBytes) + " " + juceRead);
        same (describe (kf::osc::read (juceBytes.data(), juceBytes.size())) == juceRead, "kf reading JUCE's", original + " JUCE: " + juceRead);
       #endif
        if (ownRead == original) ++compared;
        else
        {
            ++unreadable;
            same (ownRead == "format error" && original.find ("b:,]") != std::string::npos, "not read as made", original);
        }
    }
    // Time tags from dates and back, as JUCE's.
    std::vector<std::string> ourTags;
   #if KALIBRE_TESTS_ASK_JUCE
    std::vector<std::string> juceTags;
   #endif
    for (int i = 0; i < 20000; ++i)
    {
        const auto ms = (std::int64_t) (g.r() % 8000000000000ULL) - 2000000000000LL;
        const auto raw = g.sixtyFour();
        ourTags.push_back (hexOf (kf::osc::TimeTag (kf::Time (ms)).getRawTimeTag()) + " " + std::to_string (kf::osc::TimeTag (raw).toTime().toMilliseconds()));
       #if KALIBRE_TESTS_ASK_JUCE
        juceTags.push_back (hexOf (juce::OSCTimeTag (juce::Time (ms)).getRawTimeTag()) + " " + std::to_string (juce::OSCTimeTag (raw).toTime().toMilliseconds()));
       #endif
    }
    CHECK (kf::osc::TimeTag().isImmediately());
    CHECK_EQ (kf::osc::TimeTag::immediately.getRawTimeTag(), (std::uint64_t) 1);
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK_EQ (kf::osc::TimeTag::immediately.getRawTimeTag(), juce::OSCTimeTag::immediately.getRawTimeTag());
    refs::keepLines ("network/osc-written.txt", juces);
    refs::keepLines ("network/time-tags.txt", juceTags);
   #endif
    CHECK_EQ (apart ("network/osc-written.txt", ours), 0);
    CHECK_EQ (apart ("network/time-tags.txt", ourTags), 0);
    std::printf ("  %d read back as made, %d not (an empty blob at the end, not by JUCE either)\n", compared, unreadable);
    CHECK_EQ (compared + unreadable, 3000);
    CHECK (compared > 2500);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): spoilt OSC packets are read as JUCE reads them: cut short, bytes changed, sizes wrong, unknown types, broken text, bundles 64 and 65 deep")
{
    failures = 0;
   #if KALIBRE_TESTS_ASK_JUCE
    JuceWire juce;
    kf::DatagramSocket out (false);
    std::vector<std::string> juces;
   #endif
    std::vector<std::string> ours;
    Rng g (2026);
    int errors = 0, read = 0;
    auto compare = [&] (const std::string& bytes)
    {
        if (bytes.size() < 4) return;   // JUCE's receiver passes these by
        const auto mine = describe (kf::osc::read (bytes.data(), bytes.size()));
        ours.push_back (mine);
       #if KALIBRE_TESTS_ASK_JUCE
        juces.push_back (juce.readByJuce (out, bytes));
       #endif
        (mine == "format error" ? errors : read)++;
    };
    for (int round = 0; round < 2500; ++round)
    {
        std::string bytes;
        if (g.chance (2)) bytes = kf::osc::write (randomBundle (g, 0));
        else bytes = kf::osc::write (randomMessage (g));
        switch (g.upTo (7))
        {
            case 0: bytes.resize ((size_t) g.upTo ((int) bytes.size() + 1)); break;                       // cut short
            case 1:                                                                                       // bytes changed
                for (int i = 0; i < 1 + g.upTo (3); ++i)
                {
                    const auto at = (size_t) g.upTo ((int) bytes.size());
                    bytes[at] = (char) g.r();
                }
                break;
            case 2:                                                                                       // too long
            {
                const auto n = (size_t) (1 + g.upTo (7));
                bytes += std::string (n, (char) g.upTo (2));
                break;
            }
            case 3:   // a size or count changed: a 32-bit word made big, small or negative
            {
                const auto at = (size_t) (g.upTo ((int) bytes.size() / 4 + 1) * 4);
                if (at + 4 <= bytes.size())
                {
                    const std::uint32_t v = g.chance (2) ? (std::uint32_t) g.r() : (std::uint32_t) (g.upTo (24) - 8);
                    for (int i = 0; i < 4; ++i) bytes[at + (size_t) i] = (char) (v >> (24 - 8 * i));
                }
                break;
            }
            case 4:   // a type tag changed to one JUCE doesn't know (or does)
            {
                const auto comma = bytes.find (',');
                if (comma != std::string::npos && comma + 1 < bytes.size()) bytes[comma + 1] = "ifsbrdhTFNIc"[g.upTo (12)];
                break;
            }
            case 5:   // broken text in the address or a string
                for (auto& c : bytes) if (c >= 'a' && c <= 'z' && g.chance (4)) c = (char) (0x80 + g.upTo (0x80));
                break;
            default:  // noise
                bytes = std::string ((size_t) (4 + g.upTo (60)), '\0');
                for (auto& c : bytes) c = g.chance (3) ? "/#,ifsbr"[g.upTo (8)] : (char) g.r();
                break;
        }
        compare (bytes);
    }
    // Bundles inside bundles: 64 deep is read, 65 isn't (JUCE's limit).
    for (const int depth : { 1, 63, 64, 65, 80 })
    {
        kf::osc::Bundle b;
        b.addElement (kf::osc::Message ("/deep", (std::int32_t) depth));
        for (int i = 1; i < depth; ++i) { kf::osc::Bundle outer; outer.addElement (b); b = outer; }
        compare (kf::osc::write (b));
        same (kf::osc::read (kf::osc::write (b).data(), kf::osc::write (b).size()).has_value() == (depth <= 64), "nesting", std::to_string (depth));
    }
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("network/osc-spoilt.txt", juces);
   #endif
    CHECK_EQ (apart ("network/osc-spoilt.txt", ours), 0);
    std::printf ("  %d spoilt packets read as errors, %d read anyway, both as JUCE's\n", errors, read);
    CHECK (errors > 500);
    CHECK (read > 100);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): OSC addresses and patterns are made and matched as JUCE's: wildcards, sets, ranges, lists and their quirks, on 60,000 made by chance")
{
    failures = 0;
    Rng g (65);
    static const char patternChars[] = "ab?*[]{},-!c/";
    static const char addressChars[] = "abc-!/";
    auto randomFrom = [&g] (const char* chars, int count, int most)
    {
        std::string s = "/";
        const int n = g.upTo (most);
        for (int i = 0; i < n; ++i) s += chars[g.upTo (count)];
        if (g.chance (40)) s = s.substr (1);              // no slash at the start
        if (g.chance (40)) s += g.chance (2) ? " " : "\xc3\xa9";
        if (g.chance (60)) s += (char) (0x80 + g.upTo (0x40));
        return s;
    };
    std::vector<std::string> ours;
   #if KALIBRE_TESTS_ASK_JUCE
    std::vector<std::string> juces;
   #endif
    int matched = 0;
    for (int i = 0; i < 60000; ++i)
    {
        const auto a = randomFrom (addressChars, (int) sizeof (addressChars) - 1, 8);
        auto p = randomFrom (patternChars, (int) sizeof (patternChars) - 1, 12);
        if (g.chance (2))
        {
            // From the address, some of it made wild: likelier to match.
            p.clear();
            for (const char c : a)
            {
                if (c == '/' || ! g.chance (3)) { p += c; continue; }
                switch (g.upTo (6))
                {
                    case 0: p += '?'; break;
                    case 1: p += "*"; p += c; break;
                    case 2: p += std::string ("[") + (g.chance (2) ? "a-c" : "!b") + c + "]"; break;
                    case 3: p += std::string ("{x,") + c + "}"; break;
                    case 4: p += "*"; break;
                    default: p += std::string ("[") + c + "-]"; break;
                }
            }
        }
        // Each side's answers: made or not, its words, wildcards, a match.
        {
            const kf::osc::AddressPattern kp ((kf::String (p)));
            const kf::osc::Address ka ((kf::String (a)));
            std::string line = std::to_string (kp.isValid()) + std::to_string (ka.isValid());
            if (kp.isValid()) line += " " + kp.toString().toStdString() + " " + std::to_string (kp.containsWildcards());
            if (ka.isValid()) line += " " + ka.toString().toStdString();
            if (kp.isValid() && ka.isValid()) { line += " " + std::to_string (kp.matches (ka)); matched += kp.matches (ka) ? 1 : 0; }
            ours.push_back (line);
        }
       #if KALIBRE_TESTS_ASK_JUCE
        {
            std::unique_ptr<juce::OSCAddressPattern> jp;
            std::unique_ptr<juce::OSCAddress> ja;
            try { jp = std::make_unique<juce::OSCAddressPattern> (asJuce (p)); } catch (const juce::OSCFormatError&) {}
            try { ja = std::make_unique<juce::OSCAddress> (asJuce (a)); } catch (const juce::OSCFormatError&) {}
            std::string line = std::to_string (jp != nullptr) + std::to_string (ja != nullptr);
            if (jp) line += " " + jp->toString().toStdString() + " " + std::to_string (jp->containsWildcards());
            if (ja) line += " " + ja->toString().toStdString();
            if (jp && ja) line += " " + std::to_string (jp->matches (*ja));
            juces.push_back (line);
        }
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("network/osc-patterns.txt", juces);
   #endif
    CHECK_EQ (apart ("network/osc-patterns.txt", ours), 0);
    // A few by hand, as JUCE's own tests have them.
    CHECK (kf::osc::AddressPattern ("/*/*put/fader[0-9]").matches ("/main/input/fader7"));
    CHECK (kf::osc::AddressPattern ("/{foo,bar}/x").matches ("/bar/x"));
    CHECK (! kf::osc::AddressPattern ("/[!a-c]").matches ("/b"));
    std::printf ("  %d matched\n", matched);
    CHECK (matched > 2000);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): kf's OSC sender and receiver talk to JUCE's on this computer, messages and bundles, on the message thread and at once")
{
    failures = 0;
    Rng g (7);
    std::vector<std::string> sent;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        // kf's sender to JUCE's receiver, on the message thread.
        struct Heard : juce::OSCReceiver::Listener<juce::OSCReceiver::MessageLoopCallback>
        {
            std::vector<std::string> said;
            void oscMessageReceived (const juce::OSCMessage& m) override { said.push_back (describe (m)); }
            void oscBundleReceived (const juce::OSCBundle& b) override { said.push_back (describe (b)); }
        } heard;
        juce::DatagramSocket juceIn (false);
        juceIn.bindToPort (0, "127.0.0.1");
        juce::OSCReceiver juceReceiver;
        juceReceiver.addListener (&heard);
        CHECK (juceReceiver.connectToSocket (juceIn));
        kf::osc::Sender kfSender;
        CHECK (kfSender.connect ("127.0.0.1", juceIn.getBoundPort()));
        for (int i = 0; i < 40; ++i)
        {
            if (i % 4 == 3) { const auto b = randomBundle (g, 0); sent.push_back (describe (b)); CHECK (kfSender.send (b)); }
            else { const auto m = randomMessage (g); sent.push_back (describe (m)); CHECK (kfSender.send (m)); }
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
        for (int i = 0; i < 200 && heard.said.size() < sent.size(); ++i) kf::messages::runDispatchLoopUntil (10);
        same (heard.said == sent, "JUCE hearing kf's sender", std::to_string (heard.said.size()));
        juceReceiver.disconnect();
    }
   #endif
    // To Kalibre's receiver, at once on its thread, then on the message thread: from JUCE's
    // sender while JUCE is here, and from Kalibre's own.
    auto toKalibre = [&g, &sent] (const char* from, std::function<bool (int port)> connect,
                                  std::function<bool (const kf::osc::Message&)> sendMessage, std::function<bool (const kf::osc::Bundle&)> sendBundle)
    {
        kf::osc::Receiver kfReceiver;
        std::vector<std::string> now, later, addressed;
        std::mutex nowLock;
        kfReceiver.onMessageNow = [&] (const kf::osc::Message& m) { const std::lock_guard<std::mutex> l (nowLock); now.push_back (describe (m)); };
        kfReceiver.onBundleNow = [&] (const kf::osc::Bundle& b) { const std::lock_guard<std::mutex> l (nowLock); now.push_back (describe (b)); };
        kfReceiver.onMessage = [&] (const kf::osc::Message& m) { CHECK (kf::messages::isThisTheMessageThread()); later.push_back (describe (m)); };
        kfReceiver.onBundle = [&] (const kf::osc::Bundle& b) { later.push_back (describe (b)); };
        kfReceiver.addListener ("/kalibre/play", [&] (const kf::osc::Message& m) { addressed.push_back (describe (m)); });
        kf::DatagramSocket kfIn (false);
        CHECK (kfIn.bindToPort (0, "127.0.0.1"));
        CHECK (kfReceiver.connectToSocket (kfIn));
        CHECK (connect (kfIn.getBoundPort()));
        sent.clear();
        for (int i = 0; i < 40; ++i)
        {
            if (i % 4 == 3) { const auto b = randomBundle (g, 0); sent.push_back (describe (b)); CHECK (sendBundle (b)); }
            else { const auto m = randomMessage (g); sent.push_back (describe (m)); CHECK (sendMessage (m)); }
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
        for (const char* address : { "/kalibre/p*", "/kalibre/stop" })
        {
            const kf::osc::Message m (address, 1.0f);
            CHECK (sendMessage (m));
            sent.push_back (describe (m));
        }
        for (int i = 0; i < 200 && later.size() < sent.size(); ++i) kf::messages::runDispatchLoopUntil (10);
        {
            const std::lock_guard<std::mutex> l (nowLock);
            same (now == sent, (std::string ("Kalibre's receiver at once, from ") + from).c_str(), std::to_string (now.size()));
        }
        same (later == sent, (std::string ("Kalibre's receiver on the message thread, from ") + from).c_str(), std::to_string (later.size()));
        same (addressed.size() == 1, "a listener for one address, matched by a pattern", std::to_string (addressed.size()));
        CHECK (kfReceiver.disconnect());
    };
   #if KALIBRE_TESTS_ASK_JUCE
    {
        juce::OSCSender juceSender;
        toKalibre ("JUCE's sender", [&] (int port) { return juceSender.connect ("127.0.0.1", port); },
                   [&] (const kf::osc::Message& m) { return juceSender.send (juceOf (m)); },
                   [&] (const kf::osc::Bundle& b) { return juceSender.send (juceOf (b)); });
    }
   #endif
    {
        kf::osc::Sender kfSender;
        toKalibre ("Kalibre's sender", [&] (int port) { return kfSender.connect ("127.0.0.1", port); },
                   [&] (const kf::osc::Message& m) { return kfSender.send (m); },
                   [&] (const kf::osc::Bundle& b) { return kfSender.send (b); });
    }
    // Its own port, refused when taken (as JUCE's: kept, not read).
    kf::osc::Receiver second;
    kf::DatagramSocket probe (false);
    probe.bindToPort (0, "127.0.0.1");
    const int freePort = probe.getBoundPort();
    probe.shutdown();
    CHECK (second.connect (freePort));
    CHECK (second.disconnect());
    CHECK_EQ (failures, 0);
}

//==============================================================================
namespace
{
#if KALIBRE_TESTS_ASK_JUCE
std::unique_ptr<juce::StreamingSocket> acceptOn (juce::StreamingSocket& l) { return std::unique_ptr<juce::StreamingSocket> (l.waitForNextConnection()); }
std::string words (const juce::String& s) { return s.toStdString(); }
#endif
std::unique_ptr<kf::StreamingSocket> acceptOn (kf::StreamingSocket& l) { return l.waitForNextConnection(); }
std::string words (const kf::String& s) { return s.toStdString(); }

int freeTcpPort()
{
    kf::StreamingSocket probe;
    for (int p = 41000 + kf::Random::system().nextInt (8000); p < 65000; ++p)
        if (probe.createListener (p, "127.0.0.1")) { probe.close(); return p; }
    return 0;
}

// How many lines of a log say this.
int saying (const std::vector<std::string>& log, const std::string& line) { return (int) std::count (log.begin(), log.end(), line); }

std::string randomBytes (std::mt19937& r, size_t n) { std::string s (n, '\0'); for (auto& c : s) c = (char) r(); return s; }

// One conversation, a listener of one kind and a client of another; what each call answered.
template <typename Listener, typename Client>
std::vector<std::string> conversation (unsigned seed)
{
    std::vector<std::string> log;
    auto say = [&log] (const std::string& what, long long v) { log.push_back (what + "=" + std::to_string (v)); };
    std::mt19937 r (seed);
    const int port = freeTcpPort();
    Listener listener;
    say ("listen", listener.createListener (port, "127.0.0.1"));
    say ("listener bound to its port", listener.getBoundPort() == port);
    log.push_back ("listener host=" + words (listener.getHostName()));
    decltype (acceptOn (listener)) server;
    std::thread accepting ([&] { server = acceptOn (listener); });
    Client client;
    say ("connect", client.connect ("127.0.0.1", port, 2000));
    accepting.join();
    say ("accepted", server != nullptr);
    if (! server) return log;
    say ("client connected", client.isConnected());
    log.push_back ("client host=" + words (client.getHostName()) + " port " + std::to_string (client.getPort() == port));
    log.push_back ("server host=" + words (server->getHostName()) + " port " + std::to_string (server->getPort() == port));
    say ("nothing yet: ready", server->waitUntilReady (true, 50));
    char buf[70000];
    say ("nothing yet: read", server->read (buf, 10, false));
    say ("ready to write", client.waitUntilReady (false, 500));
    for (int round = 0; round < 20; ++round)
    {
        const auto there = randomBytes (r, 1 + r() % 60000);
        size_t done = 0;
        std::thread writing ([&] { while (done < there.size()) { const int n = client.write (there.data() + done, (int) (there.size() - done)); if (n <= 0) break; done += (size_t) n; } });
        const int got = server->read (buf, (int) there.size(), true);
        writing.join();
        say ("a block read whole", got == (int) there.size() && std::memcmp (buf, there.data(), there.size()) == 0);
        const auto back = randomBytes (r, 1 + r() % 3000);
        say ("written back", server->write (back.data(), (int) back.size()));
        std::string in;
        while (in.size() < back.size() && client.waitUntilReady (true, 2000) == 1)
        {
            const int n = client.read (buf, (int) sizeof (buf), false);
            if (n <= 0) break;
            in.append (buf, (size_t) n);
        }
        say ("read back as it came", in == back);
    }
    // A wait that times out takes its time.
    const auto t0 = std::chrono::steady_clock::now();
    say ("timed out", server->waitUntilReady (true, 200));
    say ("waited the time", std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds (150));
    // The client goes: the server reads its end.
    client.close();
    say ("closed client connected", client.isConnected());
    say ("closed client read", client.read (buf, 10, false));
    say ("closed client write", client.write (buf, 10));
    say ("closed client ready", client.waitUntilReady (true, 10));
    log.push_back ("closed client host=" + words (client.getHostName()) + " port " + std::to_string (client.getPort()));
    say ("server ready at the end", server->waitUntilReady (true, 1000));
    say ("server reads the end", server->read (buf, 10, false));
    say ("server waits for the end", server->read (buf, 10, true));
    server->close();
    // A listener closed while it waits wakes with nothing.
    decltype (acceptOn (listener)) none;
    std::atomic<bool> woke { false };
    std::thread waiting ([&] { none = acceptOn (listener); woke = true; });
    std::this_thread::sleep_for (std::chrono::milliseconds (100));
    listener.close();
    waiting.join();
    say ("closed listener woke with nothing", woke && none == nullptr);
    // Nobody listening: refused, at once.
    Client late;
    const auto t1 = std::chrono::steady_clock::now();
    say ("refused", late.connect ("127.0.0.1", port, 1500));
    say ("refused quickly", std::chrono::steady_clock::now() - t1 < std::chrono::milliseconds (1000));
    // A listener on a port another has, and "localhost" found too.
    Listener first, second;
    say ("first listener", first.createListener (port, "127.0.0.1"));
    say ("second on the same port", second.createListener (port, "127.0.0.1"));
    second.close();
    decltype (acceptOn (first)) other;
    std::thread acceptingAgain ([&] { other = acceptOn (first); });
    Client byName;
    say ("connect by localhost", byName.connect ("localhost", port, 2000));
    if (! byName.isConnected()) { Client poke; poke.connect ("127.0.0.1", port, 2000); }
    acceptingAgain.join();
    say ("accepted by name", other != nullptr);
    say ("unconnected bound", Client().getBoundPort());
    return log;
}

// A conversation went as it should (JUCE's own, and Kalibre's), so the others are held to something.
void sensible (const std::vector<std::string>& log)
{
    CHECK_EQ (saying (log, "accepted=1"), 1);
    CHECK_EQ (saying (log, "a block read whole=1"), 20);
    CHECK_EQ (saying (log, "read back as it came=1"), 20);
    CHECK_EQ (saying (log, "nothing yet: ready=0"), 1);
    CHECK_EQ (saying (log, "timed out=0"), 1);
    CHECK_EQ (saying (log, "server waits for the end=-1"), 1);
    CHECK_EQ (saying (log, "closed listener woke with nothing=1"), 1);
    CHECK_EQ (saying (log, "refused=0"), 1);
    CHECK_EQ (saying (log, "accepted by name=1"), 1);
}
} // namespace

TEST ("stage 6 (0199, layer 6): kf's TCP sockets talk to JUCE's on this computer both ways: listening, connecting, reading and writing, closed, refused and timed out as JUCE's")
{
    failures = 0;
    std::vector<std::string> juceLive;
   #if KALIBRE_TESTS_ASK_JUCE
    juceLive = conversation<juce::StreamingSocket, juce::StreamingSocket> (1);
    sensible (juceLive);
   #endif
    // JUCE's own, kept for this system (its sockets are the system's).
    const auto theirs = refs::juceWordsOnThisSystem ("network/tcp", juceLive);
    const auto own = conversation<kf::StreamingSocket, kf::StreamingSocket> (1);
    sensible (own);
    CHECK_EQ (apartFromWords (theirs, own, "Kalibre's with Kalibre's"), 0);
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK_EQ (apartFromWords (theirs, conversation<kf::StreamingSocket, juce::StreamingSocket> (1), "Kalibre's listening, JUCE's connecting"), 0);
    CHECK_EQ (apartFromWords (theirs, conversation<juce::StreamingSocket, kf::StreamingSocket> (1), "JUCE's listening, Kalibre's connecting"), 0);
   #endif
    // Past JUCE's: writing to a peer that has gone answers -1, and Kalibre goes on (JUCE's
    // would raise SIGPIPE on Linux, which ends the program).
    kf::StreamingSocket listener, client;
    const int port = freeTcpPort();
    CHECK (listener.createListener (port, "127.0.0.1"));
    std::unique_ptr<kf::StreamingSocket> server;
    std::thread accepting ([&] { server = listener.waitForNextConnection(); });
    CHECK (client.connect ("127.0.0.1", port, 2000));
    accepting.join();
    CHECK (server != nullptr);
    client.close();
    int last = 0;
    for (int i = 0; i < 200 && last >= 0; ++i) { char b[1000] {}; last = server->write (b, sizeof b); std::this_thread::sleep_for (std::chrono::milliseconds (1)); }
    CHECK_EQ (last, -1);
    CHECK_EQ (failures, 0);
}

namespace
{
template <typename Socket> struct TextOf;
template <> struct TextOf<kf::DatagramSocket> { using T = kf::String; };
#if KALIBRE_TESTS_ASK_JUCE
template <> struct TextOf<juce::DatagramSocket> { using T = juce::String; };
#endif

template <typename A, typename B>
std::vector<std::string> datagrams (unsigned seed)
{
    std::vector<std::string> log;
    auto say = [&log] (const std::string& what, long long v) { log.push_back (what + "=" + std::to_string (v)); };
    std::mt19937 r (seed);
    A a (false);
    B b (false);
    char buf[70000];
    say ("unbound port", a.getBoundPort());
    say ("unbound read", a.read (buf, 10, false));
    say ("bind", b.bindToPort (0, "127.0.0.1"));
    const int port = b.getBoundPort();
    say ("bound", port > 0);
    say ("a's bind", a.bindToPort (0, "127.0.0.1"));
    const int aPort = a.getBoundPort();
    say ("nothing yet: ready", b.waitUntilReady (true, 0));
    say ("nothing yet: read", b.read (buf, 10, false));
    for (int round = 0; round < 300; ++round)
    {
        const bool toB = round % 2 == 0;
        const auto data = randomBytes (r, 1 + r() % 8000);
        say ("sent", toB ? a.write ("127.0.0.1", port, data.data(), (int) data.size()) : b.write ("127.0.0.1", aPort, data.data(), (int) data.size()));
        std::string ip;
        int fromPort = 0;
        int n = -2;
        if (toB)
        {
            say ("ready", b.waitUntilReady (true, 2000));
            typename TextOf<B>::T s;
            n = b.read (buf, (int) sizeof (buf), false, s, fromPort);
            ip = s.toStdString();
        }
        else
        {
            say ("ready", a.waitUntilReady (true, 2000));
            typename TextOf<A>::T s;
            n = a.read (buf, (int) sizeof (buf), false, s, fromPort);
            ip = s.toStdString();
        }
        say ("a datagram whole", n == (int) data.size() && std::memcmp (buf, data.data(), data.size()) == 0);
        log.push_back ("from " + ip + " " + std::to_string (fromPort == (toB ? aPort : port)));
    }
    // A part of one, then nothing left of it.
    a.write ("127.0.0.1", port, "0123456789", 10);
    b.waitUntilReady (true, 2000);
    say ("part of one", b.read (buf, 4, false));
    say ("the rest gone", b.waitUntilReady (true, 50));
    // To an address that can't be looked up (a port that isn't one, on this computer: no name
    // is looked up, so nothing leaves it).
    say ("no such port", a.write ("127.0.0.1", -1, "x", 1));
    // Shut while another thread waits: the wait ends with -1.
    int waited = 5;
    std::thread waiting ([&] { waited = b.waitUntilReady (true, 400); });
    std::this_thread::sleep_for (std::chrono::milliseconds (100));
    b.shutdown();
    waiting.join();
    say ("waiting when shut", waited);
    say ("shut: read", b.read (buf, 10, false));
    say ("shut: write", b.write ("127.0.0.1", aPort, "x", 1));
    say ("shut: port", b.getBoundPort());
    say ("shut: ready", b.waitUntilReady (true, 10));
    return log;
}

void sensibleDatagrams (const std::vector<std::string>& log)
{
    CHECK_EQ (saying (log, "a datagram whole=1"), 300);
    CHECK_EQ (saying (log, "from 127.0.0.1 1"), 300);
    CHECK_EQ (saying (log, "waiting when shut=-1"), 1);
    CHECK_EQ (saying (log, "unbound read=-1"), 1);
}
} // namespace

TEST ("stage 6 (0199, layer 6): kf's datagram sockets talk to JUCE's on this computer both ways: whole datagrams, who sent them, nothing yet, shut while waiting")
{
    failures = 0;
    std::vector<std::string> juceLive;
   #if KALIBRE_TESTS_ASK_JUCE
    juceLive = datagrams<juce::DatagramSocket, juce::DatagramSocket> (5);
    sensibleDatagrams (juceLive);
   #endif
    const auto theirs = refs::juceWordsOnThisSystem ("network/udp", juceLive);
    const auto own = datagrams<kf::DatagramSocket, kf::DatagramSocket> (5);
    sensibleDatagrams (own);
    CHECK_EQ (apartFromWords (theirs, own, "Kalibre's with Kalibre's"), 0);
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK_EQ (apartFromWords (theirs, datagrams<kf::DatagramSocket, juce::DatagramSocket> (5), "Kalibre's to JUCE's"), 0);
    CHECK_EQ (apartFromWords (theirs, datagrams<juce::DatagramSocket, kf::DatagramSocket> (5), "JUCE's to Kalibre's"), 0);
   #endif
    CHECK_EQ (failures, 0);
}

//==============================================================================
namespace
{
template <typename P, typename Strings>
std::vector<std::string> programs()
{
    std::vector<std::string> log;
    auto say = [&log] (const std::string& what, long long v) { log.push_back (what + "=" + std::to_string (v)); };
    // On one line each, to be kept a line each: a line's end said as \n.
    auto words = [] (const auto& s)
    {
        std::string out;
        for (char c : s.toStdString()) out += c == '\n' ? std::string ("\\n") : c == '\r' ? std::string ("\\r") : std::string (1, c);
        return out;
    };
    auto list = [] (std::initializer_list<const char*> a) { Strings s; for (auto* x : a) s.add (x); return s; };
   #if KF_WINDOWS
    const char* const lines[] = { "cmd.exe /c echo hello   world", "cmd.exe /c echo \"a b\"  c", " cmd.exe /c echo leading",
                                  "no-such-program-for-kalibre-tests.exe", "cmd.exe /c exit 3" };
    const auto both = list ({ "cmd.exe", "/c", "echo out& echo err 1>&2& exit 3" });
    const auto big = list ({ "cmd.exe", "/c", "for /l %i in (1,1,3000) do @echo line %i" });
    const auto parts = list ({ "cmd.exe", "/c", "echo 0123456789abcdefghij" });
    const auto slow = list ({ "ping", "-n", "30", "127.0.0.1" });
    const auto later = list ({ "cmd.exe", "/c", "ping -n 2 127.0.0.1 >nul & exit 4" });
   #else
    const char* const lines[] = { "echo hello   world", "echo \"a b\"  c", " echo leading", "no-such-program-for-kalibre-tests", "sh -c 'exit 3'" };
    const auto both = list ({ "/bin/sh", "-c", "echo out; echo err 1>&2; exit 3" });
    const auto big = list ({ "/bin/sh", "-c", "head -c 100000 /dev/zero | tr '\\000' k" });
    const auto parts = list ({ "printf", "0123456789abcdefghij" });
    const auto slow = list ({ "sleep", "30" });
    const auto later = list ({ "/bin/sh", "-c", "sleep 0.3; exit 4" });
   #endif
    for (auto* line : lines)
    {
        P p;
        say (std::string ("start ") + line, p.start (line));
        log.push_back ("said " + words (p.readAllProcessOutput()));
        say ("finished", p.waitForProcessToFinish (10000));
        say ("exit code", (long long) p.getExitCode());
    }
    for (const int flags : { 3, 1, 2, 0 })
    {
        P p;
        say ("start with streams " + std::to_string (flags), p.start (both, flags));
        log.push_back ("said " + words (p.readAllProcessOutput()));
        say ("finished", p.waitForProcessToFinish (10000));
        say ("exit code", (long long) p.getExitCode());
        say ("running after", p.isRunning());
    }
    {
        P p;
        say ("start big", p.start (big));
        const auto out = p.readAllProcessOutput().toStdString();
        say ("big's size", (long long) out.size());
        log.push_back ("big's end " + words (kf::String (out.substr (out.size() > 20 ? out.size() - 20 : 0))));
        p.waitForProcessToFinish (10000);
        say ("exit code", (long long) p.getExitCode());
    }
    {
        P p;
        say ("start parts", p.start (parts));
        char b[8] {};
        for (int i = 0; i < 4; ++i) { const int n = p.readProcessOutput (b, 7); log.push_back ("part " + words (kf::String (std::string (b, (size_t) std::max (0, n))))); }
        p.waitForProcessToFinish (10000);
    }
    {
        P p;
        say ("start slow", p.start (slow, 0));
        say ("running", p.isRunning());
        say ("exit code while running", (long long) p.getExitCode());
        say ("not finished yet", p.waitForProcessToFinish (100));
        say ("killed", p.kill());
        say ("finished once killed", p.waitForProcessToFinish (10000));
        say ("exit code killed", (long long) p.getExitCode());
        say ("running killed", p.isRunning());
    }
    {
        P p;
        say ("start later", p.start (later, 0));
        say ("exit code before its end", (long long) p.getExitCode());
        say ("finished later", p.waitForProcessToFinish (10000));
        say ("exit code at its end", (long long) p.getExitCode());
    }
   #if KF_WINDOWS
    // Not on Windows: JUCE's start of an empty command hands Windows its read-only empty text
    // to write into, and the program ends (CreateProcessW, Build 885). Kalibre's is checked
    // alone below.
    if constexpr (false)
   #endif
    {
        P p;
        say ("start nothing", p.start (Strings()));
        say ("nothing running", p.isRunning());
        say ("nothing killed", p.kill());
        say ("nothing's exit code", (long long) p.getExitCode());
        char b[4];
        say ("nothing read", p.readProcessOutput (b, 4));
    }
    return log;
}

struct KfStrings
{
    std::vector<kf::String> s;
    void add (const char* x) { s.push_back (kf::String (x)); }
    operator const std::vector<kf::String>&() const { return s; }
};

void sensiblePrograms (const std::vector<std::string>& log)
{
   #if ! KF_WINDOWS
    CHECK_EQ (saying (log, "said hello world\\n"), 1);
    CHECK_EQ (saying (log, "said out\\nerr\\n"), 1);
    CHECK_EQ (saying (log, "big's size=100000"), 1);
    CHECK_EQ (saying (log, "exit code at its end=4"), 1);
   #endif
    CHECK_EQ (saying (log, "killed=1"), 1);
}
} // namespace

TEST ("stage 6 (0199, layer 6): kf's ChildProcess runs programs as JUCE's: what they say, their errors, exit codes, killed, read in parts, the words of a command")
{
    failures = 0;
    std::vector<std::string> juceLive;
   #if KALIBRE_TESTS_ASK_JUCE
    juceLive = programs<juce::ChildProcess, juce::StringArray>();
    sensiblePrograms (juceLive);
   #endif
    // JUCE's own, kept for this system (its programs and shell are the system's).
    const auto theirs = refs::juceWordsOnThisSystem ("network/programs", juceLive);
    const auto mine = programs<kf::ChildProcess, KfStrings>();
    sensiblePrograms (mine);
   #if KF_WINDOWS
    {
        // Kalibre's start of an empty command: refused, nothing running (JUCE's crashes here).
        kf::ChildProcess p;
        CHECK (! p.start (std::vector<kf::String>()));
        CHECK (! p.isRunning());
    }
   #endif
    CHECK_EQ (apartFromWords (theirs, mine, "programs"), 0);
    // A command's words, as JUCE's StringArray::fromTokens (command, true).
    Rng g (3);
    std::vector<std::string> ours;
   #if KALIBRE_TESTS_ASK_JUCE
    std::vector<std::string> juces;
   #endif
    for (int i = 0; i < 20000; ++i)
    {
        std::string s;
        for (int n = g.upTo (14); n > 0; --n) s += " \t\"ab\n\r'\xc3\xa9"[g.upTo (10)];
        std::string k;
        for (auto& w : kf::ChildProcess::tokens (kf::String (s))) k += w.toStdString() + '\x1f';
        ours.push_back (k);
       #if KALIBRE_TESTS_ASK_JUCE
        std::string j;
        for (auto& w : juce::StringArray::fromTokens (asJuce (s), true)) j += w.toStdString() + '\x1f';
        juces.push_back (j);
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("network/command-words.txt", juces);
   #endif
    CHECK_EQ (apart ("network/command-words.txt", ours), 0);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): kf's DynamicLibrary opens a system library, finds its calls and closes it as JUCE's")
{
   #if KF_WINDOWS
    const char* lib = "kernel32.dll";
    const char* call = "GetTickCount";
   #elif KF_MAC
    const char* lib = "/usr/lib/libSystem.B.dylib";
    const char* call = "getpid";
   #else
    const char* lib = "libc.so.6";
    const char* call = "getpid";
   #endif
    kf::DynamicLibrary mine;
    CHECK (mine.open (lib));
    CHECK (mine.getFunction (call) != nullptr);
    // The system's own answers: the same library, counted twice, and the same call in it.
   #if KF_WINDOWS
    HMODULE system = LoadLibraryA (lib);
    CHECK (system != nullptr);
    CHECK ((void*) mine.getNativeHandle() == (void*) system);
    CHECK ((void*) mine.getFunction (call) == (void*) GetProcAddress (system, call));
    FreeLibrary (system);
   #else
    void* system = dlopen (lib, RTLD_LOCAL | RTLD_NOW);
    CHECK (system != nullptr);
    CHECK (mine.getNativeHandle() == system);
    CHECK (mine.getFunction (call) == dlsym (system, call));
    dlclose (system);
   #endif
    CHECK (mine.getFunction ("no_such_call_for_kalibre") == nullptr);
   #if KALIBRE_TESTS_ASK_JUCE
    {
        juce::DynamicLibrary theirs;
        CHECK (theirs.open (lib));
        CHECK (mine.getFunction (call) == theirs.getFunction (call));
        CHECK (theirs.getFunction ("no_such_call_for_kalibre") == nullptr);
        CHECK (mine.getNativeHandle() == theirs.getNativeHandle());
        CHECK (! theirs.open ("/no/such/library/for-kalibre"));
    }
   #endif
    mine.close();
    CHECK (mine.getFunction (call) == nullptr);
    CHECK (mine.getNativeHandle() == nullptr);
    CHECK (! mine.open ("/no/such/library/for-kalibre"));
   #if ! KF_WINDOWS
    // An empty name: the program itself.
    CHECK (mine.open ({}));
    CHECK (mine.getFunction ("malloc") != nullptr);
    CHECK (mine.getFunction ("malloc") == dlsym (RTLD_DEFAULT, "malloc"));
    #if KALIBRE_TESTS_ASK_JUCE
    {
        juce::DynamicLibrary theirs;
        CHECK (theirs.open ({}));
        CHECK (mine.getFunction ("malloc") == theirs.getFunction ("malloc"));
    }
    #endif
   #endif
    // Moved, the library goes with it.
    kf::DynamicLibrary moved (std::move (mine));
    CHECK (mine.getNativeHandle() == nullptr);
}

TEST ("stage 6 (0199, layer 6): kf::URL reads, writes, escapes and unescapes addresses as JUCE's URL, on 30,000 made by chance; what Linux runs to open one")
{
    failures = 0;
    Rng g (1);
    int leftOut = 0;
    auto wholeUtf8 = [] (const std::string& b)
    {
        for (size_t i = 0; i < b.size();)
        {
            const auto c = (unsigned char) b[i];
            const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
            if (n == 0 || i + n > b.size()) return false;
            for (size_t k = 1; k < n; ++k) if (((unsigned char) b[i + k] >> 6) != 2) return false;
            i += n;
        }
        return true;
    };
    // Text as Kalibre gives it (headers, paths): whole UTF-8. Broken bytes are text's matter, and
    // JUCE's escaping reads past the end of such text (url.md).
    static const char* const bits[] = { "https", "file", "http", "://", "/", ":", "8080", "?", "&", "=", "#", "%", "%2", "%41", "%zz", "%00", "+",
                                        "@", "a", "Kal", " ", ".", "-", "~", "(", ")", "'", "*", ",", "$", "caf\xc3\xa9", "localhost", "127.0.0.1", "[::1]" };
    std::vector<std::string> ours;
   #if KALIBRE_TESTS_ASK_JUCE
    std::vector<std::string> juces;
   #endif
    const char sep = '\x1f';
    for (int i = 0; i < 30000; ++i)
    {
        std::string s;
        for (int n = g.upTo (14); n > 0; --n) s += bits[g.upTo ((int) std::size (bits))];
        const kf::URL k ((kf::String (s)));
        // A %XX that unescapes to a broken byte, written again: JUCE's reads past its text's end
        // (url.md). Left out of what's compared; everything else is.
        bool whole = wholeUtf8 (kf::URL::removeEscapeChars (kf::String (s)).toStdString());
        if (s.find ('#') != std::string::npos) whole = whole && wholeUtf8 (kf::URL::removeEscapeChars (kf::String (s.substr (s.find ('#') + 1))).toStdString());
        for (auto& n : k.getParameterNames()) whole = whole && wholeUtf8 (n.toStdString());
        for (auto& v : k.getParameterValues()) whole = whole && wholeUtf8 (v.toStdString());
        if (! whole) { ++leftOut; continue; }
        {
            std::string line = k.toString (true).toStdString() + sep + k.toString (false).toStdString() + sep + k.getDomain().toStdString() + sep
                             + k.getScheme().toStdString() + sep + std::to_string (k.getPort()) + sep + k.getSubPath (true).toStdString() + sep;
            for (size_t p = 0; p < k.getParameterNames().size(); ++p) line += k.getParameterNames()[p].toStdString() + "=" + k.getParameterValues()[p].toStdString() + sep;
            for (const bool parameter : { false, true })
                for (const bool brackets : { false, true })
                    line += kf::URL::addEscapeChars (kf::String (s), parameter, brackets).toStdString() + sep;
            line += kf::URL::removeEscapeChars (kf::String (s)).toStdString();
            ours.push_back (line);
        }
       #if KALIBRE_TESTS_ASK_JUCE
        {
            const juce::URL j (asJuce (s));
            std::string line = j.toString (true).toStdString() + sep + j.toString (false).toStdString() + sep + j.getDomain().toStdString() + sep
                             + j.getScheme().toStdString() + sep + std::to_string (j.getPort()) + sep + j.getSubPath (true).toStdString() + sep;
            for (int p = 0; p < j.getParameterNames().size(); ++p) line += j.getParameterNames()[p].toStdString() + "=" + j.getParameterValues()[p].toStdString() + sep;
            for (const bool parameter : { false, true })
                for (const bool brackets : { false, true })
                    line += juce::URL::addEscapeChars (asJuce (s), parameter, brackets).toStdString() + sep;
            line += juce::URL::removeEscapeChars (asJuce (s)).toStdString();
            juces.push_back (line);
        }
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("network/urls.txt", juces);
   #endif
    CHECK_EQ (apart ("network/urls.txt", ours), 0);
    std::printf ("  %d of 30,000 left out (a broken byte unescaped)\n", leftOut);
    CHECK (leftOut < 6000);
    // Linux's way of opening one (JUCE's juce_Files_linux.cpp): xdg-open, then the browsers JUCE tried.
    const auto web = kf::linuxOpenCommand ("https://github.com/KallumS/Kalibre", {}).toStdString();
    CHECK (web.rfind ("xdg-open \"https://github.com/KallumS/Kalibre\" || /etc/alternatives/x-www-browser ", 0) == 0);
    CHECK (web.find ("|| konqueror \"https://github.com/KallumS/Kalibre\"") != std::string::npos);
   #if ! KF_WINDOWS
    // A program is run as it is (JUCE's, for a file that can be run): on Windows there's no
    // /bin/sh to be one, so it's opened as a document (Build 886).
    const auto program = kf::linuxOpenCommand ("/bin/sh", "-c true").toStdString();
    CHECK_EQ (program, std::string ("/bin/sh -c true"));
   #endif
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): JSON is read as JUCE's var reads it: whole numbers, decimals, words, true and false, lists and objects as numbers, switches and words, on 20,000 made by chance")
{
    failures = 0;
    Rng g (11);
    static const char* const values[] = { "0", "1", "-7", "3.9", "-0.5", "1e3", "2147483647", "2147483648", "-2147483649", "9007199254740993",
                                          "true", "false", "null", "\"\"", "\"12abc\"", "\"true\"", "\"yes\"", "\" Yes \"", "\"no\"", "\"0.7\"", "\"-3\"",
                                          "[]", "[1,2]", "{}", "{\"a\":1}", "\"caf\\u00e9\"" };
    static const char* const names[] = { "a", "b", "zoom", "browser", "a" };
    std::vector<std::string> ours;
   #if KALIBRE_TESTS_ASK_JUCE
    std::vector<std::string> juces;
   #endif
    for (int i = 0; i < 20000; ++i)
    {
        std::string text = "{";
        for (int n = g.upTo (5); n > 0; --n)
        {
            const char* name = names[g.upTo (5)];
            const char* value = values[g.upTo ((int) std::size (values))];
            text += std::string (text.size() > 1 ? "," : "") + "\"" + name + "\":" + value;
        }
        text += "}";
        // Each name as a whole number, a switch, a number and words, and whether it's there.
        {
            const auto k = kf::json::parse (kf::String (text));
            std::string line = std::to_string (k.is_object());
            for (auto* name : { "a", "b", "zoom", "browser", "missing" })
            {
                const auto fallback = kf::json::Value (5);
                const auto& use = kf::json::has (k, name) ? kf::json::property (k, name) : fallback;
                line += " " + std::to_string (kf::json::toInt (use)) + " " + std::to_string (kf::json::toBool (use)) + " " + exactly (kf::json::toDouble (use))
                      + " " + std::to_string (kf::json::has (k, name));
                // Not a list's or object's words (JUCE's var counts a list as an object).
                if (! use.is_object() && ! use.is_array()) line += " " + kf::json::toText (use).toStdString();
            }
            ours.push_back (line);
        }
       #if KALIBRE_TESTS_ASK_JUCE
        {
            const auto j = juce::JSON::parse (asJuce (text));
            std::string line = std::to_string (j.isObject());
            for (auto* name : { "a", "b", "zoom", "browser", "missing" })
            {
                const auto jv = j.getProperty (name, 5);
                line += " " + std::to_string ((int) jv) + " " + std::to_string ((bool) jv) + " " + exactly ((double) jv)
                      + " " + std::to_string (j.getDynamicObject() != nullptr && j.getDynamicObject()->hasProperty (name));
                if (! jv.isObject()) line += " " + jv.toString().toStdString();
            }
            juces.push_back (line);
        }
       #endif
    }
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("network/json.txt", juces);
   #endif
    CHECK_EQ (apart ("network/json.txt", ours), 0);
    CHECK_EQ (failures, 0);
}
