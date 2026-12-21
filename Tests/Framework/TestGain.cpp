// kf::audio's gain helpers (stage 6, 0199 layer 3): decibels to a level, a level
// smoothed. Their sums against JUCE's are in the app tests (TestJuceGone.cpp).

#include "Check.h"
#include "Gain.h"

using namespace kf::audio;

TEST ("gain (0199, layer 3): decibels to a level, silence at or below the floor; a level smoothed in a straight line over its ramp, the same target again changing nothing")
{
    CHECK_EQ (decibelsToGain (0.0f), 1.0f);
    CHECK (std::abs (decibelsToGain (-6.0f) - 0.501187f) < 1e-6f);
    CHECK_EQ (decibelsToGain (-100.0f), 0.0f);
    CHECK_EQ (decibelsToGain (-120.0f), 0.0f);
    CHECK (decibelsToGain (-120.0f, -150.0f) > 0.0f);

    Smoothed<float> s (1.0f);
    s.reset (1000.0, 0.004);   // 4 samples
    CHECK_EQ (s.getNextValue(), 1.0f);
    s.setTargetValue (0.0f);
    CHECK (s.isSmoothing());
    CHECK_EQ (s.getNextValue(), 0.75f);
    CHECK_EQ (s.getNextValue(), 0.5f);
    CHECK_EQ (s.getNextValue(), 0.25f);
    CHECK_EQ (s.getNextValue(), 0.0f);    // its last step lands on the target exactly
    CHECK (! s.isSmoothing());
    CHECK_EQ (s.getNextValue(), 0.0f);
    s.setTargetValue (1.0f);
    s.getNextValue();
    s.setTargetValue (1.0f);               // the same: the ramp carries on
    CHECK_EQ (s.getNextValue(), 0.5f);
    s.setCurrentAndTargetValue (0.3f);
    CHECK (! s.isSmoothing());
    CHECK_EQ (s.getNextValue(), 0.3f);
    Smoothed<double> none;                 // no ramp: straight there
    none.setTargetValue (2.0);
    CHECK_EQ (none.getNextValue(), 2.0);
}
