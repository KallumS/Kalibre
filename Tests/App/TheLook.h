// Kalibre — Tests/App/TheLook.h
// The theme's look for a test's views (0199 layer 7, piece 8, step c): Kalibre's own,
// theme::LookAndFeel, and while JUCE is here, JUCE's too, set as JUCE's default for
// JUCE's side (theme::JuceLook is both). Once JUCE's fetch goes, Kalibre's own alone.
#pragma once

#include "References.h"
#include "Theme.h"

namespace kal::testing
{
struct TheLook
{
    theme::LookAndFeel look;
    TheLook() = default;
    TheLook (const TheLook&) = delete;
    TheLook& operator= (const TheLook&) = delete;
};
} // namespace kal::testing
