#include "TrackNames.h"

#include <algorithm>
#include <iterator>

namespace kal::tracknames
{

namespace
{
const char* const firsts[] {
    "Amber", "Ancient", "Autumn", "Bitter", "Blue", "Bold", "Brass", "Bright", "Broken", "Calm", "Candid",
    "Cobalt", "Copper", "Coral", "Cosmic", "Crimson", "Crystal", "Curious", "Dancing", "Daring", "Deep",
    "Distant", "Dusty", "Early", "Eager", "Electric", "Emerald", "Endless", "Fading", "Faithful", "Fearless",
    "Floating", "Frozen", "Gentle", "Gilded", "Glass", "Golden", "Hidden", "Hollow", "Humble", "Indigo",
    "Iron", "Ivory", "Jade", "Lazy", "Little", "Lonely", "Lucky", "Lunar", "Magnetic", "Marble", "Mellow",
    "Midnight", "Misty", "Neon", "Northern", "Olive", "Open", "Paper", "Patient", "Pearl", "Quick", "Quiet",
    "Restless", "Rolling", "Royal", "Rusty", "Sacred", "Scarlet", "Secret", "Silent", "Silver", "Sleepy",
    "Slow", "Soft", "Solar", "Southern", "Spinning", "Stolen", "Sudden", "Sunlit", "Swift", "Tender", "Tidal",
    "Tiny", "Velvet", "Violet", "Wandering", "Warm", "Western", "Wild", "Winter", "Wooden",
};
const char* const seconds[] {
    "Anchor", "Arrow", "Aurora", "Beacon", "Bloom", "Breeze", "Bridge", "Canyon", "Carousel", "Cascade",
    "Castle", "Cedar", "Circuit", "Cloud", "Comet", "Compass", "Coast", "Cove", "Creek", "Current", "Dawn",
    "Delta", "Desert", "Dune", "Echo", "Ember", "Engine", "Falcon", "Feather", "Fern", "Field", "Firefly",
    "Flame", "Forest", "Fountain", "Fox", "Galaxy", "Garden", "Glacier", "Grove", "Harbour", "Harvest",
    "Haven", "Hill", "Horizon", "Island", "Journey", "Kite", "Lagoon", "Lantern", "Letter", "Lighthouse",
    "Lion", "Maple", "Meadow", "Meteor", "Mirror", "Mountain", "Nebula", "Ocean", "Orbit", "Orchard", "Otter",
    "Palace", "Parade", "Pebble", "Pilot", "Pine", "Planet", "Prairie", "Prism", "Rain", "Raven", "Ribbon",
    "Ridge", "River", "Rocket", "Sail", "Shadow", "Shore", "Signal", "Sky", "Sparrow", "Spring", "Station",
    "Storm", "Stream", "Summit", "Sunrise", "Swan", "Temple", "Thunder", "Tide", "Tiger", "Tower", "Trail",
    "Valley", "Voyage", "Wave", "Willow", "Window", "Wolf",
};
} // namespace

std::string twoWords (const Project& p, unsigned int seed)
{
    const auto taken = [&p] (const std::string& name)
    {
        return std::any_of (p.tracks.begin(), p.tracks.end(), [&name] (const Track& t) { return t.name == name; });
    };
    constexpr unsigned int a = (unsigned int) std::size (firsts), b = (unsigned int) std::size (seconds), all = a * b;
    seed = seed * 2654435761u;
    seed ^= seed >> 15;
    // Another and another until one's free: a stride with no factor in common with how many there
    // are, so each is tried once.
    for (unsigned int i = 0; i < all; ++i)
    {
        const unsigned int at = (seed % all + i * 5081u % all) % all;   // 5081: a prime
        const auto name = std::string (firsts[at / b]) + " " + seconds[at % b];
        if (! taken (name)) return name;
    }
    return std::string (firsts[seed % a]) + " " + seconds[seed % b] + " " + std::to_string (p.tracks.size() + 1);
}

} // namespace kal::tracknames
