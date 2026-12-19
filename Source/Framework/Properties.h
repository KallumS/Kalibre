/*
    kf::PropertiesFile - a settings file of names and values, in place of
    JUCE's PropertiesFile and application properties (decision 0199, layer 6,
    piece 6). docs/framework/properties.md explains it.

    Kalibre's own settings (the lower zone's height, the browser, the theme,
    Text Size, the export ticks) are kept in one: Kalibre.settings in
    Kalibre's folder (the file's place is kf::folders::settingsFile). It is
    JUCE's file, to the byte: the same XML (<PROPERTIES> with a <VALUE
    name="…" val="…"/> each, a value that is itself XML kept as an element),
    the same order (as first set, or as read), numbers written as JUCE's
    variant writes them (a bool "1" or "0", a double as its serialiseDouble),
    and read back as JUCE's String reads them. So a file JUCE's wrote is read
    as JUCE read it, and one written here reads in JUCE's the same.

    As JUCE's: a change is saved 3 seconds later (a timer), or with
    saveIfNeeded, and when it goes; a value set to what it was isn't a
    change; names are told apart by case; a file that won't read is
    treated as empty (and loadedOk says so); its folder is made as it's saved.

    Not as JUCE's: JUCE's application properties also read a second file, for
    every user of the computer (/Library/Application Support/Kalibre/… on
    the Mac), as a fallback; Kalibre never wrote one, so it isn't read. JUCE's
    binary formats (never chosen by Kalibre) aren't read or written.

    On the message thread (its save timer is a kf::Timer); its values may be
    read and set from any thread, under its lock. No JUCE.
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

    // As JUCE's var writes each: whole numbers plainly, a bool 1 or 0, a double as JUCE's.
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

    // The XML it writes, as JUCE's PropertiesFile writes it (the tests).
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
