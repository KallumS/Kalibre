/*
    Motion - a number that moves to where it's told over a moment, and the view
    it's for drawn again as it goes (0207): a button's colour, a panel sliding in.

    On the frames of the window that shows the view (Window::eachFrame), so
    nothing runs while nothing moves. A view that isn't on screen, or a system
    that's asked for less motion, has no moments: the number's there at once.
    The message thread's. docs/framework/motion.md.
*/

#pragma once

#include <functional>

namespace kf::ui
{

class View;

// How long, and how it goes: settling (quick at first, then easing in to where it's going),
// both (easing out of one place and in to the other), or even.
struct Timing
{
    enum class Curve { settle, both, even };
    double ms = 120;
    Curve curve = Curve::settle;
};
// How far along something is, 0 to 1, `t` of the way through its time (0 to 1).
float eased (Timing::Curve, double t);

class Motion
{
public:
    // The view is drawn again at each step, or `onStep` called in its place.
    explicit Motion (View& view, float start = 0.0f, std::function<void()> onStep = {});
    ~Motion();
    Motion (const Motion&) = delete;
    Motion& operator= (const Motion&) = delete;

    // On to `target` from wherever it is now. Told the same again, it carries on as it was.
    void to (float target, Timing = {});
    void jump (float);   // there at once
    float now() const { return value; }
    float target() const { return goal; }
    bool isMoving() const { return moving; }

    // One frame, by the view's window (or a test).
    void step();

private:
    void stop();
    View& view;
    std::function<void()> onStep;
    float value, from, goal;
    double began = -1;   // when the first frame of it was drawn
    Timing timing;
    bool moving = false;
};

// Whether things move at all: the system's own setting (the Mac's Reduce Motion, Windows' animation
// effects), and the app's.
bool motionOn();
void setMotionOn (bool);                          // the app's say (on until told)
void setMotionClock (std::function<double()>);    // milliseconds, for the tests; none: the real one
bool systemReducesMotion();                       // asked of the system now

} // namespace kf::ui
