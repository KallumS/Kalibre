// Linux's watch of sideways swipes (SwipeWatch.h): none needed, the area's own
// mouseWheel sees them; and X's errors kept from ending Kalibre (0139).
#include "SwipeWatch.h"

#include <X11/Xlib.h>

#include <cstdio>

namespace kal
{
namespace
{
int quietly (Display*, XErrorEvent* e)
{
    char what[128] {};
    if (e != nullptr) std::snprintf (what, sizeof (what), "X error %d (request %d) passed over\n", (int) e->error_code, (int) e->request_code);
    std::fputs (what, stderr);
    return 0;
}
} // namespace

void keepXErrorsQuiet() { XSetErrorHandler (quietly); }

std::shared_ptr<void> watchNativeSwipes (std::function<std::optional<SwipeArea>()>, std::function<bool (float)>) { return {}; }
} // namespace kal
