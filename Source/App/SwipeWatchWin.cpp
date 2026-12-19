// Windows' watch of sideways swipes (SwipeWatch.h): none needed, the area's own
// mouseWheel sees them, a plug-in's window's too (it passes the wheel on).
#include "SwipeWatch.h"

namespace kal
{
std::shared_ptr<void> watchNativeSwipes (std::function<std::optional<SwipeArea>()>, std::function<bool (float)>) { return {}; }
} // namespace kal
