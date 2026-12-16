/*
    AudioSetup - the browser's Audio tab: which sound card, its inputs and
    outputs, its sample rate and buffer size, and the MIDI inputs listened to
    (0199, layer 7, piece 5b). Kalibre's own view, in place of JUCE's
    AudioDeviceSelectorComponent, laid out and behaving as that did in
    Kalibre: the kind of device when there's more than one, Output with Test
    and Input with its meter, the channels in stereo pairs (two outputs at
    least, sixteen at most), Sample Rate and Audio Buffer Size, and the MIDI
    inputs. Its choices are made through Kalibre's own device manager
    (kf::audio::DeviceManager), which keeps them in Audio.xml.
    docs/framework/device-manager.md.
*/

#pragma once

#include "Maths.h"
#include "DeviceManager.h"
#include "Theme.h"
#include "UiJuce.h"

#include <functional>
#include <memory>
#include <vector>

namespace kal
{
namespace ownmidi { class Inputs; }

class AudioSetup : public kf::ui::View, private kf::ChangeListener, private kf::Timer
{
public:
    AudioSetup (kf::audio::DeviceManager&, ownmidi::Inputs*);
    ~AudioSetup() override;

    void paint (kf::draw::Canvas&) override;
    void resized() override;
    int preferredHeight() const { return lowest; }
    std::function<void (const kf::String&)> onError;   // a device that won't open: said in the message line

    // The input's level, seven blocks as JUCE's SimpleDeviceManagerInputLevelMeter.
    struct Meter : kf::ui::View
    {
        float level = 0;
        void paint (kf::draw::Canvas&) override;
    };

    // A list of ticks in a frame, scrolled when longer than it has room for (JUCE's ToggleButtonList).
    class Ticks : public kf::ui::View
    {
    public:
        Ticks (const kf::String& none, std::function<void (int)> flipped);
        void setItems (const std::vector<std::pair<kf::String, bool>>&);
        int bestHeight (int maxHeight) const;
        int size() const { return (int) ticks.size(); }
        theme::TickBox* tick (int i) { return i >= 0 && i < size() ? ticks[(size_t) i].get() : nullptr; }
        void paint (kf::draw::Canvas&) override;
        void resized() override;
        int rowHeight = 22;
        kf::String noneText() const { return ticks.empty() ? noneWords : kf::String(); }

    private:
        kf::String noneWords;
        std::function<void (int)> onFlip;
        theme::Viewport viewport;
        kf::ui::View content;
        std::vector<std::unique_ptr<theme::TickBox>> ticks;
    };

    // Tests: what's on it.
    theme::ComboBox& kindBox() { return kind; }
    theme::ComboBox& outputBox() { return output; }
    theme::ComboBox& inputBox() { return input; }
    theme::ComboBox& rateBox() { return rate; }
    theme::ComboBox& sizeBox() { return size; }
    Ticks& outputChannels() { return outChans; }
    Ticks& inputChannels() { return inChans; }
    Ticks& midiInputs() { return midiIns; }
    Meter& levelMeter() { return meter; }
    theme::HouseButton& testButton() { return test; }
    theme::HouseButton& bluetoothButton() { return bluetooth; }
    std::vector<kf::String> labelsShown() const;
    std::vector<std::pair<kf::String, int>> labelRows() const;   // each label's words and the top of the row it names

private:
    kf::audio::DeviceManager& dm;
    ownmidi::Inputs* midi;
    theme::ComboBox kind, output, input, rate, size;
    theme::HouseButton test { "Test", "Plays a test tone." };
    theme::HouseButton bluetooth { "Bluetooth MIDI", "Pairs a Bluetooth MIDI device, in the Mac's own window." };   // the Mac's only, as JUCE's
    Meter meter;
    Ticks outChans, inChans, midiIns;
    std::shared_ptr<kf::audio::DeviceManager::LevelMeter> inputLevel;
    std::vector<std::pair<kf::String, kf::draw::IntRect>> labels;
    int lowest = 0;
    bool showOutChans = false, showInChans = false, hasDevice = false;

    void updateAll();
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void timerCallback() override;
    void chooseKind();
    void updateConfig (bool outputDevice, bool inputDevice, bool sampleRate, bool bufferSize);
    void flipChannel (bool inputs, int row);
    void fillDeviceBox (theme::ComboBox&, bool inputs);
    void showDeviceName (theme::ComboBox&, bool inputs);
    void fillRates();
    void fillSizes();
    void fillMidi();
    kf::audio::DeviceType* currentKind() const;

    uikf::JuceChildren parts { *this };
};

} // namespace kal
