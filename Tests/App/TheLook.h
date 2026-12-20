// Kalibre — Tests/App/TheLook.h
// The theme's look for a test's views (0199 layer 7, piece 8, step c): Kalibre's own,
// theme::LookAndFeel, and while JUCE is here, JUCE's too, set as JUCE's default for
// JUCE's side (theme::JuceLook is both). Once JUCE's fetch goes, Kalibre's own alone.
#pragma once

#include "References.h"
#include "Theme.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "JuceLook.h"
#endif

namespace kal::testing
{
struct TheLook
{
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook look;
    TheLook() { juce::LookAndFeel::setDefaultLookAndFeel (&look); }
    ~TheLook() { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); }
   #else
    theme::LookAndFeel look;
    TheLook() = default;
   #endif
    TheLook (const TheLook&) = delete;
    TheLook& operator= (const TheLook&) = delete;
};
} // namespace kal::testing
