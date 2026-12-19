// kf::plugins::Plugin (Plugin.h): a hosted plug-in's parameter's words, as JUCE's.
#include "Plugin.h"

namespace kf::plugins
{
String PluginParameter::getText (float value, int maximumLength) const
{
    if (isBoolean()) return value < 0.5f ? "Off" : "On";
    return String (value).substring (0, maximumLength);
}

float PluginParameter::getValueForText (const String& text) const
{
    const auto number = text.retainCharacters ("-0123456789.").getFloatValue();
    if (isBoolean())
    {
        for (auto* on : { "on", "yes", "true" }) if (text.equalsIgnoreCase (on)) return 1.0f;
        for (auto* off : { "off", "no", "false" }) if (text.equalsIgnoreCase (off)) return 0.0f;
        return number < 0.5f ? 0.0f : 1.0f;
    }
    return number;
}
} // namespace kf::plugins
