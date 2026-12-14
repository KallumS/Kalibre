// Stage 6, JUCE gone (decision 0199): Kalibre's own parts by default, JUCE's
// way behind a switch until each is deleted.
#include "Check.h"
#include "OwnAudioDevice.h"
#include "OwnMidi.h"

#include <cstdlib>
#include <string>

namespace
{
// Sets a switch for the test, and puts back what was there.
struct Switch
{
    Switch (const char* n, const char* value) : name (n)
    {
        if (const char* v = std::getenv (name)) { had = true; was = v; }
        set (value);
    }
    ~Switch() { set (had ? was.c_str() : nullptr); }
    void set (const char* value)
    {
       #if JUCE_WINDOWS
        _putenv_s (name, value != nullptr ? value : "");
       #else
        if (value != nullptr) ::setenv (name, value, 1);
        else ::unsetenv (name);
       #endif
    }
    const char* name;
    bool had = false;
    std::string was;
};
} // namespace

TEST ("stage 6 (0199, layer 2): on the Mac Kalibre's own sound and MIDI ports are used by default; KALIBRE_JUCE_DEVICES=on, or KALIBRE_OWN_DEVICES=off, brings JUCE's back")
{
    Switch own ("KALIBRE_OWN_DEVICES", nullptr), juce ("KALIBRE_JUCE_DEVICES", nullptr);
   #if JUCE_MAC
    CHECK (kal::owndevices::wanted());
    CHECK (kal::ownmidi::wanted());
    juce.set ("on");
    CHECK (! kal::owndevices::wanted());
    CHECK (! kal::ownmidi::wanted());
    juce.set (nullptr);
    own.set ("off");
    CHECK (! kal::owndevices::wanted());
    own.set ("on");
    CHECK (kal::owndevices::wanted());
   #else
    // Windows' and Linux's wait for their rows by hand (a real card, a device unplugged): asked for.
    CHECK (! kal::owndevices::wanted());
    own.set ("on");
    CHECK (kal::owndevices::wanted());
   #endif
}
