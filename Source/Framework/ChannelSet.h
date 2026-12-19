/*
    kf::audio::ChannelSet - which speakers a set of channels is for (0199 layer 7,
    piece 5c, step 5, part 4b), ported from JUCE's AudioChannelSet rule for rule
    (AGPLv3, as Kalibre): each speaker a numbered type, a set of them kept as bits,
    so a set's channels come in the types' order whatever order they were added
    in. The hosts tell plug-ins their layouts by it (VST3's arrangements, an Audio
    Unit's layout tags, a plug-in apart's set by its abbreviations), and each
    function's answers are checked against JUCE's own in the app's tests
    (Tests/App/TestChannelSet.cpp).
*/

#pragma once

#include "Text.h"

#include <cstdint>
#include <initializer_list>
#include <vector>

namespace kf::audio
{

class ChannelSet
{
public:
    // JUCE's numbers for each speaker, kept so a set reads the same either way.
    enum ChannelType
    {
        unknown = 0,
        left = 1, right = 2, centre = 3,
        LFE = 4, leftSurround = 5, rightSurround = 6, leftCentre = 7, rightCentre = 8,
        centreSurround = 9, surround = centreSurround,
        leftSurroundSide = 10, rightSurroundSide = 11,
        topMiddle = 12, topFrontLeft = 13, topFrontCentre = 14, topFrontRight = 15,
        topRearLeft = 16, topRearCentre = 17, topRearRight = 18,
        LFE2 = 19, leftSurroundRear = 20, rightSurroundRear = 21, wideLeft = 22, wideRight = 23,
        topSideLeft = 28, topSideRight = 29,
        ambisonicACN0 = 24, ambisonicACN1 = 25, ambisonicACN2 = 26, ambisonicACN3 = 27,
        ambisonicACN4 = 30,   // ACN4 to ACN35 run on from here (30 to 61)
        ambisonicACN35 = 61,
        ambisonicW = ambisonicACN0, ambisonicX = ambisonicACN3, ambisonicY = ambisonicACN1, ambisonicZ = ambisonicACN2,
        bottomFrontLeft = 62, bottomFrontCentre = 63, bottomFrontRight = 64,
        proximityLeft = 65, proximityRight = 66,
        bottomSideLeft = 67, bottomSideRight = 68,
        bottomRearLeft = 69, bottomRearCentre = 70, bottomRearRight = 71,
        ambisonicACN36 = 72,  // ACN36 to ACN63 run on from here (72 to 99)
        ambisonicACN63 = 99,
        discreteChannel0 = 128   // channels of no kind, numbered up from here
    };
    // The ambisonic channel numbered `acn` (0 to 63), as JUCE numbers it.
    static ChannelType ambisonicACN (int acn) noexcept;

    enum { maxChannelsOfNamedLayout = 64 };

    ChannelSet() = default;
    ChannelSet (std::initializer_list<ChannelType>);

    //==========================================================================
    // The sets JUCE names.
    static ChannelSet disabled() { return {}; }
    static ChannelSet mono();
    static ChannelSet stereo();
    static ChannelSet createLCR();
    static ChannelSet createLRS();
    static ChannelSet createLCRS();
    static ChannelSet create5point0();
    static ChannelSet create5point1();
    static ChannelSet create6point0();
    static ChannelSet create6point1();
    static ChannelSet create6point0Music();
    static ChannelSet create6point1Music();
    static ChannelSet create7point0();
    static ChannelSet create7point0SDDS();
    static ChannelSet create7point1();
    static ChannelSet create7point1SDDS();
    static ChannelSet create5point0point2();
    static ChannelSet create5point1point2();
    static ChannelSet create5point0point4();
    static ChannelSet create5point1point4();
    static ChannelSet create7point0point2();
    static ChannelSet create7point1point2();
    static ChannelSet create7point0point4();
    static ChannelSet create7point1point4();
    static ChannelSet create7point0point6();
    static ChannelSet create7point1point6();
    static ChannelSet create9point0point4();
    static ChannelSet create9point1point4();
    static ChannelSet create9point0point6();
    static ChannelSet create9point1point6();
    static ChannelSet create9point0point4ITU();
    static ChannelSet create9point1point4ITU();
    static ChannelSet create9point0point6ITU();
    static ChannelSet create9point1point6ITU();
    static ChannelSet quadraphonic();
    static ChannelSet pentagonal();
    static ChannelSet hexagonal();
    static ChannelSet octagonal();
    static ChannelSet ambisonic (int order = 1);
    int getAmbisonicOrder() const;
    static ChannelSet discreteChannels (int numChannels);
    // The usual set for a count (mono to 7.1), else that many channels of no kind.
    static ChannelSet canonicalChannelSet (int numChannels);
    // The same, but empty past 8.
    static ChannelSet namedChannelSet (int numChannels);
    // Every set of that many JUCE knows: no kind first, then the named, then ambisonic.
    static std::vector<ChannelSet> channelSetsWithNumberOfChannels (int numChannels);
    static ChannelSet channelSetWithChannels (const std::vector<ChannelType>&);
    static ChannelSet fromWaveChannelMask (std::int32_t dwChannelMask);
    std::int32_t getWaveChannelMask() const noexcept;
    static int getAmbisonicOrderForNumChannels (int numChannels, int maxOrderToCheck = 7);

    //==========================================================================
    static String getChannelTypeName (ChannelType);
    static String getAbbreviatedChannelTypeName (ChannelType);
    static ChannelType getChannelTypeFromAbbreviation (const String&);

    void addChannel (ChannelType);
    void removeChannel (ChannelType);
    int size() const noexcept;
    bool isDisabled() const noexcept { return size() == 0; }
    std::vector<ChannelType> getChannelTypes() const;
    ChannelType getTypeOfChannel (int channelIndex) const noexcept;   // its type, or -1 past the end (as JUCE's)
    int getChannelIndexForType (ChannelType) const noexcept;          // -1 if it hasn't one
    // Its speakers' abbreviations, in order, a space between ("L R C").
    String getSpeakerArrangementAsString() const;
    static ChannelSet fromAbbreviatedString (const String&);
    String getDescription() const;
    bool isDiscreteLayout() const noexcept;
    void intersect (const ChannelSet& other);

    bool operator== (const ChannelSet&) const noexcept;
    bool operator!= (const ChannelSet& o) const noexcept { return ! operator== (o); }
    bool operator< (const ChannelSet&) const noexcept;

private:
    std::vector<std::uint64_t> bits;   // bit n: speaker type n is in it

    bool has (int bit) const noexcept;
    void set (int bit, bool on);
    int nextBit (int from) const noexcept;   // the first set at or after `from`, or -1
    int highestBit() const noexcept;
    void trim();
};

} // namespace kf::audio
