// kf::events: see Events.h and docs/framework/events.md.
#include "Events.h"

namespace kf::events
{

std::size_t densest (const double* times, std::size_t count, double window)
{
    // Two fingers along the list: `from` the stretch's first message, `to` one past its last.
    std::size_t most = 0, to = 0;
    for (std::size_t from = 0; from < count; ++from)
    {
        if (to < from) to = from;
        while (to < count && times[to] < times[from] + window) ++to;
        if (to - from > most) most = to - from;
    }
    return most;
}

std::size_t room (std::size_t messages, std::size_t size, std::size_t least)
{
    const std::size_t wanted = messages * bytesPerMessage (size);
    std::size_t r = least > 0 ? least : 1;
    while (r < wanted) r *= 2;
    return r;
}

} // namespace kf::events
