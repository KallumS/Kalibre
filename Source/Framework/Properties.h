/*
    kf::PropertiesFile - a settings file of names and values (decision 0199,
    layer 6, piece 6; written again for Kalibre, 0201).
    docs/framework/properties.md explains it.

    Kalibre's own settings (the lower zone's height, the browser, the theme,
    Text Size, the export ticks) are kept in one: Kalibre.settings in
    Kalibre's folder (the file's place is kf::folders::settingsFile). Every
    one saved before reads and writes the same, to the byte: <PROPERTIES>
    with a <VALUE name="…" val="…"/> each (a value that is itself XML kept as
    an element), in the order first set or read, a bool "1" or "0", a double
    as its serialiseDouble.

    A change is saved 3 seconds later (a timer), or with saveIfNeeded, and
    when it goes; a value set to what it was isn't a change; names are told
    apart by case; a file that won't read is treated as empty (and loadedOk
    says so); its folder is made as it's saved. A second file for every user
    of the computer isn't read (Kalibre never wrote one), nor binary formats.

    On the message thread (its save timer is a kf::Timer); its values may be
    read and set from any thread, under its lock. Held to the answers kept
    from JUCE's PropertiesFile (Tests/App/TestOwnLeftovers.cpp).
*/

#pragma once

#include "Files.h"
#include "Locks.h"
#include "Messages.h"
#include "Text.h"

#include <vector>

namespace kf
{
class PropertiesFile : public ChangeBroadcaster,
                       private Timer
{
public:
    struct Options
    {
        bool ignoreCaseOfKeyNames = false;
        bool doNotSave = false;
        // After a change: saved this long after (> 0), at once (0), or only when asked (< 0).
        int millisecondsBeforeSaving = 3000;
        Options() {}
    };

    explicit PropertiesFile (const File&, Options = {});
    ~PropertiesFile() override;   // saved, if it needs to be

    String getValue (const String& keyName, const String& defaultValue = {}) const;
    int getIntValue (const String& keyName, int defaultValue = 0) const;
    double getDoubleValue (const String& keyName, double defaultValue = 0.0) const;
    bool getBoolValue (const String& keyName, bool defaultValue = false) const;
    bool containsKey (const String& keyName) const;

    // Whole numbers plainly, a bool 1 or 0, a double as serialiseDouble writes it.
    void setValue (const String& keyName, const String& value);
    void setValue (const String& keyName, const char* value) { setValue (keyName, String (value)); }
    void setValue (const String& keyName, int value) { setValue (keyName, String (value)); }
    void setValue (const String& keyName, bool value) { setValue (keyName, String (value ? "1" : "0")); }
    void setValue (const String& keyName, double value);
    void removeValue (const String& keyName);
    void clear();

    // Every name and value, in the file's order.
    const std::vector<String>& getAllKeys() const noexcept { return keys; }
    const std::vector<String>& getAllValues() const noexcept { return values; }

    const File& getFile() const noexcept { return file; }
    bool isValidFile() const noexcept { return loadedOk; }   // false: it was there but couldn't be read
    bool reload();
    bool save();
    bool saveIfNeeded();
    bool needsToBeSaved() const;
    void setNeedsToBeSaved (bool);

    // The XML it writes (the tests).
    std::string asXml() const;

private:
    File file;
    Options options;
    CriticalSection lock;
    std::vector<String> keys, values;
    bool loadedOk = false, needsWriting = false;

    int indexOf (const String& keyName) const;
    void set (const String& keyName, const String& value);
    void propertyChanged();
    bool loadAsXml();
    void timerCallback() override;

    PropertiesFile (const PropertiesFile&) = delete;
    PropertiesFile& operator= (const PropertiesFile&) = delete;
};
} // namespace kf
