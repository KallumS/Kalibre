// Random names for new tracks (decision 0222).
#include "Check.h"
#include "Edit.h"
#include "TrackNames.h"

#include <algorithm>
#include <set>

using namespace kal;

TEST ("track names: two words, a new one for a new number, never one the song has")
{
    Project p;
    std::set<std::string> names;
    for (unsigned int i = 0; i < 500; ++i)
    {
        const auto name = tracknames::twoWords (p, 7);   // the same number: only the song tells them apart
        CHECK_EQ (std::count (name.begin(), name.end(), ' '), (std::ptrdiff_t) 1);
        CHECK (names.insert (name).second);
        edit::addTrack (p, TrackKind::Track, name);
    }
    std::set<std::string> others;
    for (unsigned int i = 0; i < 200; ++i) others.insert (tracknames::twoWords (Project(), i));
    CHECK (others.size() > 180);
    CHECK_EQ (tracknames::twoWords (Project(), 42), tracknames::twoWords (Project(), 42));
}
