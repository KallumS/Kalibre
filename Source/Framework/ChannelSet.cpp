// kf::audio::ChannelSet: JUCE's AudioChannelSet, rule for rule (see ChannelSet.h).
#include "ChannelSet.h"

#include <algorithm>
#include <bit>
#include <string>

namespace kf::audio
{

namespace
{
using T = ChannelSet::ChannelType;

// The speakers by number, from 1 (left) to 99 (ACN63), with JUCE's names and abbreviations.
struct Named { int type; const char* name; const char* abbreviation; };

std::string ambisonicName (int acn) { return "Ambisonic " + std::to_string (acn); }
std::string acn (int n) { return "ACN" + std::to_string (n); }

// The ambisonic channel numbers the types hold: -1 for the rest.
int acnOf (int type)
{
    if (type >= 24 && type <= 27) return type - 24;
    if (type >= 30 && type <= 61) return type - 30 + 4;
    if (type >= 72 && type <= 99) return type - 72 + 36;
    return -1;
}

const Named speakers[] = {
    { 1, "Left", "L" }, { 2, "Right", "R" }, { 3, "Centre", "C" }, { 4, "LFE", "Lfe" },
    { 5, "Left Surround", "Ls" }, { 6, "Right Surround", "Rs" }, { 7, "Left Centre", "Lc" }, { 8, "Right Centre", "Rc" },
    { 9, "Centre Surround", "Cs" }, { 10, "Left Surround Side", "Lss" }, { 11, "Right Surround Side", "Rss" },
    { 12, "Top Middle", "Tm" }, { 13, "Top Front Left", "Tfl" }, { 14, "Top Front Centre", "Tfc" }, { 15, "Top Front Right", "Tfr" },
    { 16, "Top Rear Left", "Trl" }, { 17, "Top Rear Centre", "Trc" }, { 18, "Top Rear Right", "Trr" },
    { 19, "LFE 2", "Lfe2" }, { 20, "Left Surround Rear", "Lrs" }, { 21, "Right Surround Rear", "Rrs" },
    { 22, "Wide Left", "Wl" }, { 23, "Wide Right", "Wr" },
    // JUCE names the first four ambisonic channels by their letters (W Y Z X), the rest by number.
    { 24, "Ambisonic W", nullptr }, { 25, "Ambisonic Y", nullptr }, { 26, "Ambisonic Z", nullptr }, { 27, "Ambisonic X", nullptr },
    { 28, "Top Side Left", "Tsl" }, { 29, "Top Side Right", "Tsr" },
    { 62, "Bottom Front Left", "Bfl" }, { 63, "Bottom Front Centre", "Bfc" }, { 64, "Bottom Front Right", "Bfr" },
    { 65, "Proximity Left", "Pl" }, { 66, "Proximity Right", "Pr" },
    { 67, "Bottom Side Left", "Bsl" }, { 68, "Bottom Side Right", "Bsr" },
    { 69, "Bottom Rear Left", "Brl" }, { 70, "Bottom Rear Centre", "Brc" }, { 71, "Bottom Rear Right", "Brr" },
};

const Named* find (int type)
{
    for (auto& s : speakers) if (s.type == type) return &s;
    return nullptr;
}

// JUCE's String::getIntValue: optional spaces and sign, then digits.
int intValue (const std::string& s)
{
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
    bool negative = false;
    if (i < s.size() && (s[i] == '-' || s[i] == '+')) negative = s[i++] == '-';
    long long n = 0;
    for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) n = n * 10 + (s[i] - '0');
    return (int) (negative ? -n : n);
}

// JUCE's StringArray::fromTokens (text, true): split at spaces, tabs and line ends, but
// not inside double quotes, which stay in the token; every gap a token, empty or not.
std::vector<std::string> tokens (const std::string& text)
{
    std::vector<std::string> out;
    if (text.empty()) return out;
    size_t start = 0;
    for (;;)
    {
        size_t i = start;
        bool quoted = false;
        for (; i < text.size(); ++i)
        {
            const char c = text[i];
            if (c == '"') quoted = ! quoted;
            else if (! quoted && (c == ' ' || c == '\n' || c == '\r' || c == '\t')) break;
        }
        out.push_back (text.substr (start, i - start));
        if (i >= text.size()) break;
        start = i + 1;
    }
    return out;
}
} // namespace

ChannelSet::ChannelType ChannelSet::ambisonicACN (int n) noexcept
{
    if (n <= 3) return (ChannelType) (24 + n);
    if (n <= 35) return (ChannelType) (30 + n - 4);
    return (ChannelType) (72 + n - 36);
}

ChannelSet::ChannelSet (std::initializer_list<ChannelType> c)
{
    for (auto t : c) addChannel (t);
}

//==============================================================================
bool ChannelSet::has (int bit) const noexcept
{
    if (bit < 0) return false;
    const auto w = (size_t) bit / 64;
    return w < bits.size() && (bits[w] >> (bit % 64) & 1) != 0;
}

void ChannelSet::set (int bit, bool on)
{
    if (bit < 0) return;
    const auto w = (size_t) bit / 64;
    if (w >= bits.size())
    {
        if (! on) return;
        bits.resize (w + 1, 0);
    }
    if (on) bits[w] |= std::uint64_t (1) << (bit % 64);
    else bits[w] &= ~(std::uint64_t (1) << (bit % 64));
    trim();
}

void ChannelSet::trim()
{
    while (! bits.empty() && bits.back() == 0) bits.pop_back();
}

int ChannelSet::nextBit (int from) const noexcept
{
    if (from < 0) from = 0;
    for (auto w = (size_t) from / 64; w < bits.size(); ++w)
    {
        auto word = bits[w];
        if (w == (size_t) from / 64) word &= ~std::uint64_t (0) << (from % 64);
        if (word != 0) return (int) (w * 64) + std::countr_zero (word);
    }
    return -1;
}

int ChannelSet::highestBit() const noexcept
{
    if (bits.empty()) return -1;
    return (int) ((bits.size() - 1) * 64) + 63 - std::countl_zero (bits.back());
}

//==============================================================================
String ChannelSet::getChannelTypeName (ChannelType type)
{
    if (type >= discreteChannel0) return String ("Discrete " + std::to_string (type - discreteChannel0 + 1));
    if (auto* s = find (type)) return s->name;
    if (const int a = acnOf (type); a >= 4) return ambisonicName (a);
    return "Unknown";
}

String ChannelSet::getAbbreviatedChannelTypeName (ChannelType type)
{
    if (type >= discreteChannel0) return String (std::to_string (type - discreteChannel0 + 1));
    if (const int a = acnOf (type); a >= 0) return acn (a);
    if (auto* s = find (type)) return s->abbreviation != nullptr ? s->abbreviation : "";
    return {};
}

ChannelSet::ChannelType ChannelSet::getChannelTypeFromAbbreviation (const String& abbreviation)
{
    const auto& abbr = abbreviation.toStdString();
    if (! abbr.empty() && abbr[0] >= '0' && abbr[0] <= '9') return (ChannelType) ((int) discreteChannel0 + intValue (abbr) - 1);
    // JUCE knows every speaker by its abbreviation but the proximity pair (Pl, Pr).
    for (auto& s : speakers)
        if (s.abbreviation != nullptr && abbr == s.abbreviation && s.type != proximityLeft && s.type != proximityRight) return (ChannelType) s.type;
    if (abbr == "W") return ambisonicW;
    if (abbr == "X") return ambisonicX;
    if (abbr == "Y") return ambisonicY;
    if (abbr == "Z") return ambisonicZ;
    for (int n = 0; n <= 63; ++n) if (abbr == acn (n)) return ambisonicACN (n);
    return unknown;
}

String ChannelSet::getSpeakerArrangementAsString() const
{
    std::string out;
    for (auto t : getChannelTypes())
    {
        const auto name = getAbbreviatedChannelTypeName (t).toStdString();
        if (name.empty()) continue;
        if (! out.empty()) out += " ";
        out += name;
    }
    return out;
}

ChannelSet ChannelSet::fromAbbreviatedString (const String& text)
{
    ChannelSet set;
    for (auto& abbr : tokens (text.toStdString()))
        if (const auto t = getChannelTypeFromAbbreviation (String (abbr)); t != unknown) set.addChannel (t);
    return set;
}

String ChannelSet::getDescription() const
{
    if (isDiscreteLayout()) return String ("Discrete #" + std::to_string (size()));
    const std::pair<ChannelSet, const char*> named[] = {
        { disabled(), "Disabled" }, { mono(), "Mono" }, { stereo(), "Stereo" },
        { createLCR(), "LCR" }, { createLRS(), "LRS" }, { createLCRS(), "LCRS" },
        { create5point0(), "5.0 Surround" }, { create5point0point2(), "5.0.2 Surround" }, { create5point0point4(), "5.0.4 Surround" },
        { create5point1(), "5.1 Surround" }, { create5point1point2(), "5.1.2 Surround" }, { create5point1point4(), "5.1.4 Surround" },
        { create6point0(), "6.0 Surround" }, { create6point1(), "6.1 Surround" },
        { create6point0Music(), "6.0 (Music) Surround" }, { create6point1Music(), "6.1 (Music) Surround" },
        { create7point0(), "7.0 Surround" }, { create7point1(), "7.1 Surround" },
        { create7point0SDDS(), "7.0 Surround SDDS" }, { create7point1SDDS(), "7.1 Surround SDDS" },
        { create7point0point2(), "7.0.2 Surround" }, { create7point0point4(), "7.0.4 Surround" }, { create7point0point6(), "7.0.6 Surround" },
        { create7point1point2(), "7.1.2 Surround" }, { create7point1point4(), "7.1.4 Surround" }, { create7point1point6(), "7.1.6 Surround" },
        { create9point0point4(), "9.0.4 Surround (Atmos)" }, { create9point1point4(), "9.1.4 Surround (Atmos)" },
        { create9point0point6(), "9.0.6 Surround (Atmos)" }, { create9point1point6(), "9.1.6 Surround (Atmos)" },
        { create9point0point4ITU(), "9.0.4 Surround (ITU)" }, { create9point1point4ITU(), "9.1.4 Surround (ITU)" },
        { create9point0point6ITU(), "9.0.6 Surround (ITU)" }, { create9point1point6ITU(), "9.1.6 Surround (ITU)" },
        { quadraphonic(), "Quadraphonic" }, { pentagonal(), "Pentagonal" }, { hexagonal(), "Hexagonal" }, { octagonal(), "Octagonal" },
    };
    for (auto& [s, name] : named) if (*this == s) return name;
    if (const auto order = getAmbisonicOrder(); order >= 0)
    {
        const char* suffix = order == 1 ? "st" : order == 2 ? "nd" : order == 3 ? "rd" : "th";
        return String (std::to_string (order) + suffix + " Order Ambisonics");
    }
    return "Unknown";
}

bool ChannelSet::isDiscreteLayout() const noexcept
{
    for (auto t : getChannelTypes()) if (t < discreteChannel0) return false;
    return true;
}

void ChannelSet::intersect (const ChannelSet& other)
{
    bits.resize (std::min (bits.size(), other.bits.size()));
    for (size_t i = 0; i < bits.size(); ++i) bits[i] &= other.bits[i];
    trim();
}

int ChannelSet::size() const noexcept
{
    int n = 0;
    for (auto w : bits) n += std::popcount (w);
    return n;
}

ChannelSet::ChannelType ChannelSet::getTypeOfChannel (int index) const noexcept
{
    int bit = nextBit (0);
    for (int i = 0; i < index && bit >= 0; ++i) bit = nextBit (bit + 1);
    return (ChannelType) bit;
}

int ChannelSet::getChannelIndexForType (ChannelType type) const noexcept
{
    int index = 0;
    for (int bit = nextBit (0); bit >= 0; bit = nextBit (bit + 1), ++index)
        if (bit == (int) type) return index;
    return -1;
}

std::vector<ChannelSet::ChannelType> ChannelSet::getChannelTypes() const
{
    std::vector<ChannelType> out;
    for (int bit = nextBit (0); bit >= 0; bit = nextBit (bit + 1)) out.push_back ((ChannelType) bit);
    return out;
}

void ChannelSet::addChannel (ChannelType t) { set ((int) t, true); }
void ChannelSet::removeChannel (ChannelType t) { set ((int) t, false); }

bool ChannelSet::operator== (const ChannelSet& o) const noexcept { return bits == o.bits; }

// As JUCE's BigInteger compares: by the number the bits make.
bool ChannelSet::operator< (const ChannelSet& o) const noexcept
{
    if (bits.size() != o.bits.size()) return bits.size() < o.bits.size();
    for (size_t i = bits.size(); i-- > 0;)
        if (bits[i] != o.bits[i]) return bits[i] < o.bits[i];
    return false;
}

//==============================================================================
ChannelSet ChannelSet::mono() { return { centre }; }
ChannelSet ChannelSet::stereo() { return { left, right }; }
ChannelSet ChannelSet::createLCR() { return { left, right, centre }; }
ChannelSet ChannelSet::createLRS() { return { left, right, surround }; }
ChannelSet ChannelSet::createLCRS() { return { left, right, centre, surround }; }
ChannelSet ChannelSet::create5point0() { return { left, right, centre, leftSurround, rightSurround }; }
ChannelSet ChannelSet::create5point1() { return { left, right, centre, LFE, leftSurround, rightSurround }; }
ChannelSet ChannelSet::create6point0() { return { left, right, centre, leftSurround, rightSurround, centreSurround }; }
ChannelSet ChannelSet::create6point1() { return { left, right, centre, LFE, leftSurround, rightSurround, centreSurround }; }
ChannelSet ChannelSet::create6point0Music() { return { left, right, leftSurround, rightSurround, leftSurroundSide, rightSurroundSide }; }
ChannelSet ChannelSet::create6point1Music() { return { left, right, LFE, leftSurround, rightSurround, leftSurroundSide, rightSurroundSide }; }
ChannelSet ChannelSet::create7point0() { return { left, right, centre, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear }; }
ChannelSet ChannelSet::create7point0SDDS() { return { left, right, centre, leftSurround, rightSurround, leftCentre, rightCentre }; }
ChannelSet ChannelSet::create7point1() { return { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear }; }
ChannelSet ChannelSet::create7point1SDDS() { return { left, right, centre, LFE, leftSurround, rightSurround, leftCentre, rightCentre }; }
ChannelSet ChannelSet::quadraphonic() { return { left, right, leftSurround, rightSurround }; }
ChannelSet ChannelSet::pentagonal() { return { left, right, centre, leftSurroundRear, rightSurroundRear }; }
ChannelSet ChannelSet::hexagonal() { return { left, right, centre, centreSurround, leftSurroundRear, rightSurroundRear }; }
ChannelSet ChannelSet::octagonal() { return { left, right, centre, leftSurround, rightSurround, centreSurround, wideLeft, wideRight }; }
ChannelSet ChannelSet::create5point0point2() { return { left, right, centre, leftSurround, rightSurround, topSideLeft, topSideRight }; }
ChannelSet ChannelSet::create5point1point2() { return { left, right, centre, LFE, leftSurround, rightSurround, topSideLeft, topSideRight }; }
ChannelSet ChannelSet::create5point0point4() { return { left, right, centre, leftSurround, rightSurround, topFrontLeft, topFrontRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create5point1point4() { return { left, right, centre, LFE, leftSurround, rightSurround, topFrontLeft, topFrontRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create7point0point2() { return { left, right, centre, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topSideLeft, topSideRight }; }
ChannelSet ChannelSet::create7point1point2() { return { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topSideLeft, topSideRight }; }
ChannelSet ChannelSet::create7point0point4() { return { left, right, centre, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topFrontLeft, topFrontRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create7point1point4() { return { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topFrontLeft, topFrontRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create7point0point6() { return { left, right, centre, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topFrontLeft, topFrontRight, topSideLeft, topSideRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create7point1point6() { return { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, topFrontLeft, topFrontRight, topSideLeft, topSideRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create9point0point4() { return { left, right, centre, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, wideLeft, wideRight, topFrontLeft, topFrontRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create9point1point4() { return { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, wideLeft, wideRight, topFrontLeft, topFrontRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create9point0point6() { return { left, right, centre, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, wideLeft, wideRight, topFrontLeft, topFrontRight, topSideLeft, topSideRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create9point1point6() { return { left, right, centre, LFE, leftSurroundSide, rightSurroundSide, leftSurroundRear, rightSurroundRear, wideLeft, wideRight, topFrontLeft, topFrontRight, topSideLeft, topSideRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create9point0point4ITU() { return { left, right, centre, leftSurround, rightSurround, leftCentre, rightCentre, leftSurroundSide, rightSurroundSide, topFrontLeft, topFrontRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create9point1point4ITU() { return { left, right, centre, LFE, leftSurround, rightSurround, leftCentre, rightCentre, leftSurroundSide, rightSurroundSide, topFrontLeft, topFrontRight, topRearLeft, topRearRight }; }
ChannelSet ChannelSet::create9point0point6ITU() { return { left, right, centre, leftSurround, rightSurround, leftCentre, rightCentre, leftSurroundSide, rightSurroundSide, topFrontLeft, topFrontRight, topRearLeft, topRearRight, topSideLeft, topSideRight }; }
ChannelSet ChannelSet::create9point1point6ITU() { return { left, right, centre, LFE, leftSurround, rightSurround, leftCentre, rightCentre, leftSurroundSide, rightSurroundSide, topFrontLeft, topFrontRight, topRearLeft, topRearRight, topSideLeft, topSideRight }; }

ChannelSet ChannelSet::ambisonic (int order)
{
    ChannelSet s;
    const int count = (order + 1) * (order + 1);
    for (int n = 0; n < count && n <= 63; ++n) s.addChannel (ambisonicACN (n));
    return s;
}

int ChannelSet::getAmbisonicOrder() const
{
    const auto order = getAmbisonicOrderForNumChannels (size());
    return order >= 0 && *this == ambisonic (order) ? order : -1;
}

ChannelSet ChannelSet::discreteChannels (int numChannels)
{
    ChannelSet s;
    for (int i = 0; i < numChannels; ++i) s.set ((int) discreteChannel0 + i, true);
    return s;
}

ChannelSet ChannelSet::canonicalChannelSet (int numChannels)
{
    if (numChannels >= 1 && numChannels <= 8) return namedChannelSet (numChannels);
    return discreteChannels (numChannels);
}

ChannelSet ChannelSet::namedChannelSet (int numChannels)
{
    switch (numChannels)
    {
        case 1: return mono();
        case 2: return stereo();
        case 3: return createLCR();
        case 4: return quadraphonic();
        case 5: return create5point0();
        case 6: return create5point1();
        case 7: return create7point0();
        case 8: return create7point1();
        default: return {};
    }
}

std::vector<ChannelSet> ChannelSet::channelSetsWithNumberOfChannels (int n)
{
    std::vector<ChannelSet> out;
    if (n == 0) return out;
    out.push_back (discreteChannels (n));
    auto add = [&out] (std::initializer_list<ChannelSet> sets) { out.insert (out.end(), sets); };
    switch (n)
    {
        case 1: add ({ mono() }); break;
        case 2: add ({ stereo() }); break;
        case 3: add ({ createLCR(), createLRS() }); break;
        case 4: add ({ quadraphonic(), createLCRS() }); break;
        case 5: add ({ create5point0(), pentagonal() }); break;
        case 6: add ({ create5point1(), create6point0(), create6point0Music(), hexagonal() }); break;
        case 7: add ({ create7point0(), create7point0SDDS(), create6point1(), create6point1Music() }); break;
        case 8: add ({ create7point1(), create7point1SDDS(), octagonal(), create5point1point2() }); break;
        case 9: add ({ create7point0point2() }); break;
        case 10: add ({ create5point1point4(), create7point1point2() }); break;
        case 11: add ({ create7point0point4() }); break;
        case 12: add ({ create7point1point4() }); break;
        case 13: add ({ create7point0point6(), create9point0point4(), create9point0point4ITU() }); break;
        case 14: add ({ create7point1point6(), create9point1point4(), create9point1point4ITU() }); break;
        case 15: add ({ create9point0point6(), create9point0point6ITU() }); break;
        case 16: add ({ create9point1point6(), create9point1point6ITU() }); break;
        default: break;
    }
    if (const auto order = getAmbisonicOrderForNumChannels (n); order >= 0) out.push_back (ambisonic (order));
    return out;
}

ChannelSet ChannelSet::channelSetWithChannels (const std::vector<ChannelType>& types)
{
    ChannelSet s;
    for (auto t : types) s.addChannel (t);
    return s;
}

ChannelSet ChannelSet::fromWaveChannelMask (std::int32_t mask)
{
    ChannelSet s;
    const auto bitsOf = (std::uint32_t) ((mask & ((1 << 18) - 1)) << 1);
    if (bitsOf != 0) s.bits.push_back (bitsOf);
    return s;
}

std::int32_t ChannelSet::getWaveChannelMask() const noexcept
{
    if (highestBit() > topRearRight) return -1;
    return (std::int32_t) ((bits.empty() ? 0 : bits[0]) & 0x7fffffff) >> 1;
}

int ChannelSet::getAmbisonicOrderForNumChannels (int numChannels, int maxOrderToCheck)
{
    for (int i = 0; i <= maxOrderToCheck; ++i)
        if (numChannels == (i + 1) * (i + 1)) return i;
    return -1;
}

} // namespace kf::audio
