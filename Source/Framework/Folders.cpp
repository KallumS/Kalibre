// kf::folders: see Folders.h and docs/framework/folders.md (decision 0191).
#include "Folders.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include <cstdlib>

namespace kf::folders
{
juce::File movedTo()
{
    const char* v = std::getenv (environmentName);
    if (v == nullptr || *v == 0) return {};
    return juce::File (juce::String::fromUTF8 (v));
}

juce::File support()
{
    if (const auto root = movedTo(); root != juce::File()) return root.getChildFile ("Support");
    // JUCE's folder for this is ~/Library on the Mac, AppData\Roaming on Windows,
    // ~/.config on Linux (or where ~/.config/user-dirs.dirs puts XDG_CONFIG_HOME).
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
          #if KF_MAC
               .getChildFile ("Application Support")
          #endif
               .getChildFile ("Kalibre");
}

juce::File settingsFile()
{
    // As JUCE's PropertiesFile::Options::getDefaultFile with Kalibre's options (folder
    // "Kalibre", or the moved folder's whole path, which JUCE took as it is).
   #if KF_LINUX || KF_BSD
    if (movedTo() == juce::File()) return juce::File ("~").getChildFile ("Kalibre").getChildFile ("Kalibre.settings");
   #endif
    return support().getChildFile ("Kalibre.settings");
}

juce::File music()
{
    if (const auto root = movedTo(); root != juce::File()) return root.getChildFile ("Music");
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Kalibre");
}

void useInstead (const juce::File& root)
{
    const auto path = root == juce::File() ? juce::String() : root.getFullPathName();
   #if KF_WINDOWS
    _putenv_s (environmentName, path.toRawUTF8());
   #else
    if (path.isEmpty()) unsetenv (environmentName);
    else setenv (environmentName, path.toRawUTF8(), 1);
   #endif
}
} // namespace kf::folders
