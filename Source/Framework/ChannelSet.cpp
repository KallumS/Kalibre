// kf::audio::ChannelSet (see ChannelSet.h), written for Kalibre (decision 0201): the
// speakers, their names and abbreviations, the named layouts built from their beds and
// heights, and a set kept as bits.
#include "ChannelSet.h"

#include <algorithm>
#include <bit>
#include <string>

namespace kf::audio
{

using CS = ChannelSet;

//==============================================================================
// The speakers' words

namespace
{
struct Speaker
{
    int type;
    const char* name;
    const char* shortName;   // none for the first four ambisonic channels (their names are their letters)
};

// Every named speaker by its number: the bed and its heights (1 to 29), the floor (62 to 71).
constexpr Speaker speakerWords[] = {
    { CS::left, "Left", "L" }, { CS::right, "Right", "R" }, { CS::centre, "Centre", "C" }, { CS::LFE, "LFE", "Lfe" },
    { CS::leftSurround, "Left Surround", "Ls" }, { CS::rightSurround, "Right Surround", "Rs" },
    { CS::leftCentre, "Left Centre", "Lc" }, { CS::rightCentre, "Right Centre", "Rc" },
    { CS::centreSurround, "Centre Surround", "Cs" },
    { CS::leftSurroundSide, "Left Surround Side", "Lss" }, { CS::rightSurroundSide, "Right Surround Side", "Rss" },
    { CS::topMiddle, "Top Middle", "Tm" },
    { CS::topFrontLeft, "Top Front Left", "Tfl" }, { CS::topFrontCentre, "Top Front Centre", "Tfc" }, { CS::topFrontRight, "Top Front Right", "Tfr" },
    { CS::topRearLeft, "Top Rear Left", "Trl" }, { CS::topRearCentre, "Top Rear Centre", "Trc" }, { CS::topRearRight, "Top Rear Right", "Trr" },
    { CS::LFE2, "LFE 2", "Lfe2" },
    { CS::leftSurroundRear, "Left Surround Rear", "Lrs" }, { CS::rightSurroundRear, "Right Surround Rear", "Rrs" },
    { CS::wideLeft, "Wide Left", "Wl" }, { CS::wideRight, "Wide Right", "Wr" },
    { CS::ambisonicW, "Ambisonic W", nullptr }, { CS::ambisonicY, "Ambisonic Y", nullptr },
    { CS::ambisonicZ, "Ambisonic Z", nullptr }, { CS::ambisonicX, "Ambisonic X", nullptr },
    { CS::topSideLeft, "Top Side Left", "Tsl" }, { CS::topSideRight, "Top Side Right", "Tsr" },
    { CS::bottomFrontLeft, "Bottom Front Left", "Bfl" }, { CS::bottomFrontCentre, "Bottom Front Centre", "Bfc" },
    { CS::bottomFrontRight, "Bottom Front Right", "Bfr" },
    { CS::proximityLeft, "Proximity Left", "Pl" }, { CS::proximityRight, "Proximity Right", "Pr" },
    { CS::bottomSideLeft, "Bottom Side Left", "Bsl" }, { CS::bottomSideRight, "Bottom Side Right", "Bsr" },
    { CS::bottomRearLeft, "Bottom Rear Left", "Brl" }, { CS::bottomRearCentre, "Bottom Rear Centre", "Brc" },
    { CS::bottomRearRight, "Bottom Rear Right", "Brr" },
};

const Speaker* speakerOf (int type)
{
    const auto found = std::find_if (std::begin (speakerWords), std::end (speakerWords), [type] (const Speaker& s) { return s.type == type; });
    return found == std::end (speakerWords) ? nullptr : found;
}

// The ambisonic channel number a type is (ACN 0 to 63, in three runs of types), or -1.
int ambisonicNumberOf (int type)
{
    struct Run { int firstType, lastType, firstNumber; };
    constexpr Run runs[] = { { 24, 27, 0 }, { 30, 61, 4 }, { 72, 99, 36 } };
    for (const auto& r : runs)
        if (type >= r.firstType && type <= r.lastType) return r.firstNumber + (type - r.firstType);
    return -1;
}

std::string acnWord (int number) { return "ACN" + std::to_string (number); }

bool isSpace (char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// A whole number at the start of some words: spaces, a sign, then digits (0 if none).
int leadingNumber (const std::string& s)
{
    auto at = std::find_if_not (s.begin(), s.end(), isSpace);
    const bool minus = at != s.end() && *at == '-';
    if (at != s.end() && (*at == '-' || *at == '+')) ++at;
    long long n = 0;
    for (; at != s.end() && *at >= '0' && *at <= '9'; ++at) n = n * 10 + (*at - '0');
    return (int) (minus ? -n : n);
}

// The words between each space, tab or line end (a quoted stretch kept whole, quotes and
// all); two gaps together give an empty word between them.
std::vector<std::string> wordsOf (const std::string& text)
{
    std::vector<std::string> words;
    if (text.empty()) return words;
    std::string word;
    bool quoted = false;
    for (char c : text)
    {
        if (! quoted && isSpace (c))
        {
            words.push_back (std::move (word));
            word.clear();
            continue;
        }
        if (c == '"') quoted = ! quoted;
        word += c;
    }
    words.push_back (std::move (word));
    return words;
}
} // namespace

CS::ChannelType CS::ambisonicACN (int number) noexcept
{
    if (number < 4) return (ChannelType) (ambisonicACN0 + number);
    if (number < 36) return (ChannelType) (ambisonicACN4 + (number - 4));
    return (ChannelType) (ambisonicACN36 + (number - 36));
}

// "Discrete n" for channels of no kind, counted from 1; "Ambisonic n" past the lettered four.
String CS::getChannelTypeName (ChannelType type)
{
    if (type >= discreteChannel0) return String ("Discrete " + std::to_string (type - discreteChannel0 + 1));
    if (const auto* s = speakerOf (type)) return s->name;
    if (const int n = ambisonicNumberOf (type); n >= 4) return String ("Ambisonic " + std::to_string (n));
    return "Unknown";
}

// A number for channels of no kind, "ACNn" for every ambisonic one.
String CS::getAbbreviatedChannelTypeName (ChannelType type)
{
    if (type >= discreteChannel0) return String (std::to_string (type - discreteChannel0 + 1));
    if (const int n = ambisonicNumberOf (type); n >= 0) return String (acnWord (n));
    const auto* s = speakerOf (type);
    return s != nullptr && s->shortName != nullptr ? String (s->shortName) : String();
}

// Back from a short name: a number is a channel of no kind; the proximity pair isn't known
// this way; W, X, Y and Z and "ACNn" are ambisonic.
CS::ChannelType CS::getChannelTypeFromAbbreviation (const String& abbreviation)
{
    const auto& word = abbreviation.toStdString();
    if (! word.empty() && word[0] >= '0' && word[0] <= '9') return (ChannelType) ((int) discreteChannel0 + leadingNumber (word) - 1);
    for (const auto& s : speakerWords)
        if (s.shortName != nullptr && word == s.shortName && s.type != proximityLeft && s.type != proximityRight)
            return (ChannelType) s.type;
    constexpr std::pair<const char*, ChannelType> letters[] = { { "W", ambisonicW }, { "X", ambisonicX }, { "Y", ambisonicY }, { "Z", ambisonicZ } };
    for (const auto& [letter, type] : letters)
        if (word == letter) return type;
    for (int n = 0; n < 64; ++n)
        if (word == acnWord (n)) return ambisonicACN (n);
    return unknown;
}

String CS::getSpeakerArrangementAsString() const
{
    std::string said;
    for (auto type : getChannelTypes())
    {
        const auto word = getAbbreviatedChannelTypeName (type).toStdString();
        if (word.empty()) continue;
        said += said.empty() ? word : " " + word;
    }
    return said;
}

CS CS::fromAbbreviatedString (const String& text)
{
    ChannelSet made;
    for (const auto& word : wordsOf (text.toStdString()))
        if (const auto type = getChannelTypeFromAbbreviation (String (word)); type != unknown) made.addChannel (type);
    return made;
}

//==============================================================================
// The named layouts, from their beds and heights

namespace
{
CS plus (CS set, std::initializer_list<CS::ChannelType> more)
{
    for (auto type : more) set.addChannel (type);
    return set;
}

// The beds: front three, then the surrounds as each layout places them.
CS front() { return { CS::left, CS::right, CS::centre }; }
CS fiveBed() { return plus (front(), { CS::leftSurround, CS::rightSurround }); }
CS sevenBed() { return plus (front(), { CS::leftSurroundSide, CS::rightSurroundSide, CS::leftSurroundRear, CS::rightSurroundRear }); }
CS nineBed() { return plus (sevenBed(), { CS::wideLeft, CS::wideRight }); }
CS nineBedItu() { return plus (fiveBed(), { CS::leftCentre, CS::rightCentre, CS::leftSurroundSide, CS::rightSurroundSide }); }
CS withLfe (CS bed) { return plus (std::move (bed), { CS::LFE }); }

// The heights.
CS sideHeights (CS bed) { return plus (std::move (bed), { CS::topSideLeft, CS::topSideRight }); }
CS fourHeights (CS bed) { return plus (std::move (bed), { CS::topFrontLeft, CS::topFrontRight, CS::topRearLeft, CS::topRearRight }); }
CS sixHeights (CS bed) { return sideHeights (fourHeights (std::move (bed))); }
} // namespace

CS CS::mono() { return { centre }; }
CS CS::stereo() { return { left, right }; }
CS CS::createLCR() { return front(); }
CS CS::createLRS() { return { left, right, surround }; }
CS CS::createLCRS() { return plus (front(), { surround }); }
CS CS::quadraphonic() { return { left, right, leftSurround, rightSurround }; }
CS CS::pentagonal() { return plus (front(), { leftSurroundRear, rightSurroundRear }); }
CS CS::hexagonal() { return plus (pentagonal(), { centreSurround }); }
CS CS::octagonal() { return plus (fiveBed(), { centreSurround, wideLeft, wideRight }); }

CS CS::create5point0() { return fiveBed(); }
CS CS::create5point1() { return withLfe (fiveBed()); }
CS CS::create6point0() { return plus (fiveBed(), { centreSurround }); }
CS CS::create6point1() { return withLfe (create6point0()); }
CS CS::create6point0Music() { return { left, right, leftSurround, rightSurround, leftSurroundSide, rightSurroundSide }; }
CS CS::create6point1Music() { return withLfe (create6point0Music()); }
CS CS::create7point0() { return sevenBed(); }
CS CS::create7point1() { return withLfe (sevenBed()); }
CS CS::create7point0SDDS() { return plus (fiveBed(), { leftCentre, rightCentre }); }
CS CS::create7point1SDDS() { return withLfe (create7point0SDDS()); }

CS CS::create5point0point2() { return sideHeights (fiveBed()); }
CS CS::create5point1point2() { return sideHeights (withLfe (fiveBed())); }
CS CS::create5point0point4() { return fourHeights (fiveBed()); }
CS CS::create5point1point4() { return fourHeights (withLfe (fiveBed())); }
CS CS::create7point0point2() { return sideHeights (sevenBed()); }
CS CS::create7point1point2() { return sideHeights (withLfe (sevenBed())); }
CS CS::create7point0point4() { return fourHeights (sevenBed()); }
CS CS::create7point1point4() { return fourHeights (withLfe (sevenBed())); }
CS CS::create7point0point6() { return sixHeights (sevenBed()); }
CS CS::create7point1point6() { return sixHeights (withLfe (sevenBed())); }
CS CS::create9point0point4() { return fourHeights (nineBed()); }
CS CS::create9point1point4() { return fourHeights (withLfe (nineBed())); }
CS CS::create9point0point6() { return sixHeights (nineBed()); }
CS CS::create9point1point6() { return sixHeights (withLfe (nineBed())); }
CS CS::create9point0point4ITU() { return fourHeights (nineBedItu()); }
CS CS::create9point1point4ITU() { return fourHeights (withLfe (nineBedItu())); }
CS CS::create9point0point6ITU() { return sixHeights (nineBedItu()); }
CS CS::create9point1point6ITU() { return sixHeights (withLfe (nineBedItu())); }

namespace
{
// Every named layout, what it's called, and whether it's offered for its count of
// channels. Those offered come in this order among their count's.
struct Named
{
    CS (*make)();
    const char* description;
    bool offered;
};

constexpr Named namedLayouts[] = {
    { CS::disabled, "Disabled", false },
    { CS::mono, "Mono", true },
    { CS::stereo, "Stereo", true },
    { CS::createLCR, "LCR", true },
    { CS::createLRS, "LRS", true },
    { CS::quadraphonic, "Quadraphonic", true },
    { CS::createLCRS, "LCRS", true },
    { CS::create5point0, "5.0 Surround", true },
    { CS::pentagonal, "Pentagonal", true },
    { CS::create5point1, "5.1 Surround", true },
    { CS::create6point0, "6.0 Surround", true },
    { CS::create6point0Music, "6.0 (Music) Surround", true },
    { CS::hexagonal, "Hexagonal", true },
    { CS::create7point0, "7.0 Surround", true },
    { CS::create7point0SDDS, "7.0 Surround SDDS", true },
    { CS::create6point1, "6.1 Surround", true },
    { CS::create6point1Music, "6.1 (Music) Surround", true },
    { CS::create7point1, "7.1 Surround", true },
    { CS::create7point1SDDS, "7.1 Surround SDDS", true },
    { CS::octagonal, "Octagonal", true },
    { CS::create5point1point2, "5.1.2 Surround", true },
    { CS::create7point0point2, "7.0.2 Surround", true },
    { CS::create5point1point4, "5.1.4 Surround", true },
    { CS::create7point1point2, "7.1.2 Surround", true },
    { CS::create7point0point4, "7.0.4 Surround", true },
    { CS::create7point1point4, "7.1.4 Surround", true },
    { CS::create7point0point6, "7.0.6 Surround", true },
    { CS::create9point0point4, "9.0.4 Surround (Atmos)", true },
    { CS::create9point0point4ITU, "9.0.4 Surround (ITU)", true },
    { CS::create7point1point6, "7.1.6 Surround", true },
    { CS::create9point1point4, "9.1.4 Surround (Atmos)", true },
    { CS::create9point1point4ITU, "9.1.4 Surround (ITU)", true },
    { CS::create9point0point6, "9.0.6 Surround (Atmos)", true },
    { CS::create9point0point6ITU, "9.0.6 Surround (ITU)", true },
    { CS::create9point1point6, "9.1.6 Surround (Atmos)", true },
    { CS::create9point1point6ITU, "9.1.6 Surround (ITU)", true },
    { CS::create5point0point2, "5.0.2 Surround", false },
    { CS::create5point0point4, "5.0.4 Surround", false },
};

const char* ordinalSuffix (int n) { return n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th"; }
} // namespace

String CS::getDescription() const
{
    if (isDiscreteLayout()) return String ("Discrete #" + std::to_string (size()));
    for (const auto& named : namedLayouts)
        if (*this == named.make()) return named.description;
    if (const int order = getAmbisonicOrder(); order >= 0) return String (std::to_string (order) + ordinalSuffix (order) + " Order Ambisonics");
    return "Unknown";
}

// That many channels of no kind first, then the named layouts offered for the count, then
// the ambisonic order that has as many.
std::vector<CS> CS::channelSetsWithNumberOfChannels (int count)
{
    std::vector<CS> sets;
    if (count == 0) return sets;
    sets.push_back (discreteChannels (count));
    for (const auto& named : namedLayouts)
        if (named.offered)
            if (auto layout = named.make(); layout.size() == count) sets.push_back (std::move (layout));
    if (const int order = getAmbisonicOrderForNumChannels (count); order >= 0) sets.push_back (ambisonic (order));
    return sets;
}

// One to eight channels: mono, stereo, LCR, quadraphonic, 5.0, 5.1, 7.0, 7.1.
CS CS::namedChannelSet (int count)
{
    constexpr CS (*byCount[])() = { mono, stereo, createLCR, quadraphonic, create5point0, create5point1, create7point0, create7point1 };
    return count >= 1 && count <= 8 ? byCount[count - 1]() : ChannelSet();
}

CS CS::canonicalChannelSet (int count) { return count >= 1 && count <= 8 ? namedChannelSet (count) : discreteChannels (count); }

CS CS::discreteChannels (int count)
{
    ChannelSet made;
    for (int i = 0; i < count; ++i) made.set ((int) discreteChannel0 + i, true);
    return made;
}

// The order's (order + 1) squared channels, ACN 0 up (to 63 at most).
CS CS::ambisonic (int order)
{
    ChannelSet made;
    const int count = std::min ((order + 1) * (order + 1), 64);
    for (int n = 0; n < count; ++n) made.addChannel (ambisonicACN (n));
    return made;
}

int CS::getAmbisonicOrder() const
{
    const int order = getAmbisonicOrderForNumChannels (size());
    return order >= 0 && *this == ambisonic (order) ? order : -1;
}

int CS::getAmbisonicOrderForNumChannels (int count, int highestOrder)
{
    for (int order = 0; order <= highestOrder; ++order)
        if ((order + 1) * (order + 1) == count) return order;
    return -1;
}

CS CS::channelSetWithChannels (const std::vector<ChannelType>& types)
{
    ChannelSet made;
    for (auto type : types) made.addChannel (type);
    return made;
}

// A WAV file's mask: bit n is speaker type n + 1, for the first 18 (left to top rear right).
CS CS::fromWaveChannelMask (std::int32_t mask)
{
    ChannelSet made;
    if (const auto speakers = (std::uint32_t) ((mask & 0x3ffff) << 1); speakers != 0) made.bits.push_back (speakers);
    return made;
}

std::int32_t CS::getWaveChannelMask() const noexcept
{
    if (highestBit() > topRearRight) return -1;   // a speaker WAV has no bit for
    const std::uint64_t low = bits.empty() ? 0 : bits.front();
    return (std::int32_t) (low & 0x7fffffff) >> 1;
}

//==============================================================================
// The set as bits: bit n is speaker type n; no zero words kept at the top.

CS::ChannelSet (std::initializer_list<ChannelType> types)
{
    for (auto type : types) addChannel (type);
}

bool CS::has (int bit) const noexcept
{
    if (bit < 0 || (size_t) bit / 64 >= bits.size()) return false;
    return (bits[(size_t) bit / 64] >> (bit % 64) & 1) != 0;
}

void CS::set (int bit, bool on)
{
    if (bit < 0) return;
    const size_t word = (size_t) bit / 64;
    const std::uint64_t mask = std::uint64_t (1) << (bit % 64);
    if (word >= bits.size())
    {
        if (! on) return;
        bits.resize (word + 1, 0);
    }
    bits[word] = on ? bits[word] | mask : bits[word] & ~mask;
    trim();
}

void CS::trim()
{
    while (! bits.empty() && bits.back() == 0) bits.pop_back();
}

int CS::nextBit (int from) const noexcept
{
    from = std::max (from, 0);
    for (size_t word = (size_t) from / 64; word < bits.size(); ++word)
    {
        const std::uint64_t left = word == (size_t) from / 64 ? bits[word] & (~std::uint64_t (0) << (from % 64)) : bits[word];
        if (left != 0) return (int) (word * 64) + std::countr_zero (left);
    }
    return -1;
}

int CS::highestBit() const noexcept
{
    return bits.empty() ? -1 : (int) (bits.size() * 64) - 1 - std::countl_zero (bits.back());
}

void CS::addChannel (ChannelType type) { set ((int) type, true); }
void CS::removeChannel (ChannelType type) { set ((int) type, false); }

int CS::size() const noexcept
{
    int count = 0;
    for (auto word : bits) count += std::popcount (word);
    return count;
}

bool CS::isDiscreteLayout() const noexcept
{
    const int lowest = nextBit (0);
    return lowest < 0 || lowest >= (int) discreteChannel0;
}

std::vector<CS::ChannelType> CS::getChannelTypes() const
{
    std::vector<ChannelType> types;
    for (int bit = nextBit (0); bit >= 0; bit = nextBit (bit + 1)) types.push_back ((ChannelType) bit);
    return types;
}

// The index-th speaker's type, in the types' order (-1 past the end).
CS::ChannelType CS::getTypeOfChannel (int index) const noexcept
{
    int bit = nextBit (0);
    while (index-- > 0 && bit >= 0) bit = nextBit (bit + 1);
    return (ChannelType) bit;
}

int CS::getChannelIndexForType (ChannelType type) const noexcept
{
    if (! has ((int) type)) return -1;
    int index = 0;
    for (int bit = nextBit (0); bit < (int) type; bit = nextBit (bit + 1)) ++index;
    return index;
}

void CS::intersect (const ChannelSet& other)
{
    bits.resize (std::min (bits.size(), other.bits.size()));
    for (size_t i = 0; i < bits.size(); ++i) bits[i] &= other.bits[i];
    trim();
}

bool CS::operator== (const ChannelSet& other) const noexcept { return bits == other.bits; }

// Ordered by the number the bits make, read as one big number.
bool CS::operator< (const ChannelSet& other) const noexcept
{
    if (bits.size() != other.bits.size()) return bits.size() < other.bits.size();
    return std::lexicographical_compare (bits.rbegin(), bits.rend(), other.bits.rbegin(), other.bits.rend());
}

} // namespace kf::audio
