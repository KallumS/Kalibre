#include "Motion.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX
#include "Clock.h"
#include "Ui.h"

#include <algorithm>
#include <cmath>

#if KF_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

namespace kf::ui
{

namespace
{
bool wanted = true;
std::function<double()> clock;
double timeNow() { return clock ? clock() : kf::time::msCounterHiRes(); }
}

float eased (Timing::Curve curve, double t)
{
    t = std::clamp (t, 0.0, 1.0);
    if (curve == Timing::Curve::settle) { const double left = 1.0 - t; return (float) (1.0 - left * left * left); }
    if (curve == Timing::Curve::both) return (float) (t * t * (3.0 - 2.0 * t));
    return (float) t;
}

#if ! KF_MAC   // the Mac's: ScreensMac.mm
bool systemReducesMotion()
{
   #if KF_WINDOWS
    BOOL moving = TRUE;
    return SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &moving, 0) != 0 && ! moving;
   #else
    return false;   // no one setting that every desktop keeps
   #endif
}
#endif

bool motionOn() { return wanted && ! systemReducesMotion(); }
void setMotionOn (bool on) { wanted = on; }
void setMotionClock (std::function<double()> c) { clock = std::move (c); }

Motion::Motion (View& v, float start, std::function<void()> f)
    : view (v), onStep (std::move (f)), value (start), from (start), goal (start)
{
}

Motion::~Motion() { stop(); }

void Motion::to (float target, Timing t)
{
    if (target == goal) return;   // there, or on its way
    if (t.ms <= 0 || ! view.isShowing() || ! motionOn()) { jump (target); return; }
    goal = target;
    from = value;
    timing = t;
    began = -1;
    if (moving) return;
    moving = true;
    view.moves (*this, true);
}

void Motion::jump (float target)
{
    const bool changed = value != target;
    stop();
    value = from = goal = target;
    if (! changed) return;
    if (onStep) onStep(); else view.repaint();
}

void Motion::step()
{
    if (! moving) return;
    const double t = timeNow();
    if (began < 0) began = t;   // timed from its first frame, so a slow start isn't skipped over
    const double along = (t - began) / timing.ms;
    if (along >= 1.0) { value = goal; stop(); }
    else value = from + (goal - from) * eased (timing.curve, along);
    // Last: it may take this away.
    if (onStep) onStep(); else view.repaint();
}

void Motion::stop()
{
    if (! moving) return;
    moving = false;
    view.moves (*this, false);
}

} // namespace kf::ui
