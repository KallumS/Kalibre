#include "Maths.h"
#include "AudioSetup.h"
#include "OwnMidi.h"
#include "BluetoothMidi.h"
#include "Pen.h"

#include <cwctype>
#include <cmath>
#include <tuple>

namespace kal
{
namespace
{
// What Kalibre asked of JUCE's chooser: no inputs at least, sixteen at most; two
// outputs at least, sixteen at most; channels in stereo pairs.
constexpr int minIns = 0, maxIns = 16, minOuts = 2, maxOuts = 16;
constexpr int noDevice = -1;
const char* noDeviceWords = "<< none >>";

// JUCE's getNameForChannelPair: "Out 1" and "Out 2" read "Out 1 + 2", split only at a space.
kf::String pairName (const kf::String& a, const kf::String& b)
{
    kf::String common;
    for (int j = 0; j < a.length(); ++j)
        if (a.substring (0, j).equalsIgnoreCase (b.substring (0, j)))
            common = a.substring (0, j);
    while (common.isNotEmpty() && ! std::iswspace ((wint_t) common.getLastCharacter()))
        common = common.dropLastCharacters (1);
    return a.trim() + " + " + b.substring (common.length()).trim();
}

// JUCE's flipBit: on, unless that leaves fewer than the least; off, letting another go
// first if it would make more than the most.
void flipBit (kf::audio::Channels& chans, int index, int least, int most)
{
    const auto active = chans.countNumberOfSetBits();
    if (chans[index])
    {
        if (active > least) chans.setBit (index, false);
    }
    else
    {
        if (active >= most)
        {
            int first = 0;
            while (first <= chans.getHighestBit() && ! chans[first]) ++first;
            chans.setBit (index > first ? first : chans.getHighestBit(), false);
        }
        chans.setBit (index, true);
    }
}

kf::String bufferSizeText (int size, double rate)
{
    return kf::String (size) + " samples (" + kf::String (size * 1000.0 / rate, 1) + " ms)";
}
} // namespace

//==============================================================================
AudioSetup::Ticks::Ticks (const kf::String& none, std::function<void (int)> flipped)
    : noneWords (none), onFlip (std::move (flipped))
{
    add (viewport);
    viewport.setVisible (true);
    viewport.setViewedComponent (&content);
    viewport.setScrollBarsShown (true, false);
}

void AudioSetup::Ticks::setItems (const std::vector<std::pair<kf::String, bool>>& items)
{
    while ((int) ticks.size() > (int) items.size())
    {
        content.remove (*ticks.back());
        ticks.pop_back();
    }
    for (size_t i = 0; i < items.size(); ++i)
    {
        if (i >= ticks.size())
        {
            ticks.push_back (std::make_unique<theme::TickBox> (items[i].first));
            content.add (*ticks.back());
            ticks.back()->setVisible (true);
            ticks.back()->onClick = [this, i] { if (onFlip) onFlip ((int) i); };
        }
        ticks[i]->setButtonText (items[i].first);
        ticks[i]->setToggleState (items[i].second, false);
    }
    viewport.setVisible (! ticks.empty());
    resized();
    repaint();
}

int AudioSetup::Ticks::bestHeight (int maxHeight) const
{
    // JUCE's: two rows at least, as many as fit, no more than there are; and its outline.
    constexpr int spacing = 2, outline = 1;
    maxHeight -= 2 * outline;
    const int fit = (maxHeight + spacing) / (rowHeight + spacing);
    const int rows = kf::limit (2, kf::largest (2, fit), (int) ticks.size());
    return rows * rowHeight + (rows - 1) * spacing + 2 * outline;
}

void AudioSetup::Ticks::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.setColour (theme::sunken);
    g.fillRect (uikf::area (*this));
    g.setColour (theme::rule);
    g.drawRect (uikf::area (*this));
    if (ticks.empty())
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::bodyPoints));
        g.drawFittedText (noneWords, uikf::area (*this).reduced (theme::px (5), 1), kf::draw::centredLeft, 2);
    }
}

void AudioSetup::Ticks::resized()
{
    constexpr int spacing = 2;
    viewport.setBounds (uikf::area (*this).reduced (1).toFloat());
    const int w = kf::largest (0, viewport.getWidth() - (ticks.size() * (size_t) (rowHeight + spacing) > (size_t) viewport.getHeight() ? theme::px (10) : 0));
    const int n = (int) ticks.size();
    content.setBounds (kf::draw::Rect { 0, 0, (float) w, (float) kf::largest (0, n * rowHeight + (n - 1) * spacing) });
    for (int i = 0; i < n; ++i)
        ticks[(size_t) i]->setBounds (0.0f, (float) (i * (rowHeight + spacing)), (float) w, (float) rowHeight);
}

//==============================================================================
void AudioSetup::Meter::paint (kf::draw::Canvas& canvas)
{
    // JUCE's drawLevelMeter: seven blocks, the level skewed so a quiet input still shows.
    Pen g (canvas);
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setColour (theme::ground);
    g.fillRoundedRectangle (0.0f, 0.0f, w, h, 3.0f);
    constexpr int blocks = 7;
    const float border = 2.0f, gap = 0.03f;
    const float shown = level > 0 ? (float) std::exp (std::log (level) / 3.0) : 0.0f;
    const int lit = kf::roundToInt ((float) blocks * shown);
    const float blockWidth = (w - 2 * border) / (float) blocks;
    for (int i = 0; i < blocks; ++i)
    {
        g.setColour (i >= lit ? theme::fade (theme::control, 0.5f) : i < blocks - 1 ? theme::control : theme::warn);
        g.fillRoundedRectangle (border + (float) i * blockWidth + gap * blockWidth, border,
                                (1.0f - 2 * gap) * blockWidth, h - 2 * border, 0.1f * blockWidth);
    }
}

//==============================================================================
AudioSetup::AudioSetup (kf::audio::DeviceManager& m, ownmidi::Inputs* midiInputs)
    : dm (m), midi (midiInputs),
      outChans ("(no audio output channels found)", [this] (int row) { flipChannel (false, row); }),
      inChans ("(no audio input channels found)", [this] (int row) { flipChannel (true, row); }),
      midiIns ("(No MIDI inputs available)", [this] (int row)
      {
          if (midi == nullptr) return;
          const auto ports = midi->ports();
          if (row < (int) ports.size()) midi->setOn (ports[(size_t) row].identifier, ! ports[(size_t) row].on);
          fillMidi();
      })
{
    describe (kf::ui::Role::none, "Audio");
    kind.setTitle ("Audio device type");
    output.setTitle ("Output");
    input.setTitle ("Input");
    rate.setTitle ("Sample rate");
    size.setTitle ("Audio buffer size");
    for (auto* v : std::initializer_list<kf::ui::View*> { &kind, &output, &input, &rate, &size, &test, &meter, &outChans, &inChans, &midiIns, &bluetooth })
        parts.add (*v);
    kind.setVisible (dm.getAvailableDeviceTypes().size() > 1);   // as JUCE's: only when there's a choice
    bluetooth.setVisible (kf::midi::bluetoothPairingAvailable());
    bluetooth.onClick = [] { kf::midi::openBluetoothPairing(); };
    const auto& types = dm.getAvailableDeviceTypes();
    for (size_t i = 0; i < types.size(); ++i) kind.addItem (types[i]->getTypeName(), (int) i + 1);
    kind.onChange = [this] { chooseKind(); };
    output.onChange = [this] { updateConfig (true, false, false, false); };
    input.onChange = [this] { updateConfig (false, true, false, false); };
    test.onClick = [this] { dm.playTestSound(); };
    if (auto* k = currentKind()) k->scanForDevices();
    inputLevel = dm.getInputLevelGetter();
    dm.addChangeListener (this);
    updateAll();
    startTimerHz (20);
}

AudioSetup::~AudioSetup()
{
    dm.removeChangeListener (this);
}

kf::audio::DeviceType* AudioSetup::currentKind() const
{
    for (auto& t : const_cast<kf::audio::DeviceManager&> (dm).getAvailableDeviceTypes())
        if (t->getTypeName() == dm.getCurrentAudioDeviceType()) return t.get();
    return dm.getCurrentDeviceTypeObject();
}

void AudioSetup::chooseKind()
{
    const auto& types = dm.getAvailableDeviceTypes();
    const int i = kind.getSelectedId() - 1;
    if (i < 0 || i >= (int) types.size()) return;
    // As JUCE's: the kind chosen first, then its devices looked for afresh (JUCE's new
    // settings panel scans as it's made), then everything shown again.
    dm.setCurrentAudioDeviceType (types[(size_t) i]->getTypeName(), true);
    if (auto* k = currentKind()) k->scanForDevices();
    updateAll();   // in case the kind hasn't changed
}

void AudioSetup::changeListenerCallback (kf::ChangeBroadcaster*) { updateAll(); }

void AudioSetup::timerCallback()
{
    if (! isShowing()) { meter.level = 0; return; }
    const auto now = (float) inputLevel->getCurrentLevel();
    if (std::abs (meter.level - now) > 0.005f)
    {
        meter.level = now;
        meter.repaint();
    }
}

void AudioSetup::fillDeviceBox (theme::ComboBox& box, bool inputs)
{
    box.clear (kf::ui::ComboBox::Notify::none);
    if (auto* k = currentKind())
    {
        const auto names = k->getDeviceNames (inputs);
        for (size_t i = 0; i < names.size(); ++i) box.addItem (names[i], (int) i + 1);
    }
    box.addItem (noDeviceWords, noDevice);
    box.setSelectedId (noDevice, kf::ui::ComboBox::Notify::none);
}

void AudioSetup::showDeviceName (theme::ComboBox& box, bool inputs)
{
    int index = -1;
    if (auto* k = currentKind())
    {
        const auto setup = dm.getAudioDeviceSetup();
        const auto names = k->getDeviceNames (inputs);
        const auto& name = inputs ? setup.inputDeviceName : setup.outputDeviceName;
        for (size_t i = 0; i < names.size(); ++i) if (names[i] == name) { index = (int) i; break; }
    }
    box.setSelectedId (index < 0 ? index : index + 1, kf::ui::ComboBox::Notify::none);
    if (! inputs) test.setEnabled (index >= 0);
}

void AudioSetup::fillRates()
{
    auto* d = dm.getCurrentAudioDevice();
    rate.onChange = nullptr;
    rate.clear (kf::ui::ComboBox::Notify::none);
    for (double r : d->getAvailableSampleRates())
        rate.addItem (kf::String (kf::roundToInt (r)) + " Hz", kf::roundToInt (r));
    rate.setText (kf::String (kf::roundToInt (d->getCurrentSampleRate())) + " Hz", kf::ui::ComboBox::Notify::none);
    rate.onChange = [this] { updateConfig (false, false, true, false); };
}

void AudioSetup::fillSizes()
{
    auto* d = dm.getCurrentAudioDevice();
    size.onChange = nullptr;
    size.clear (kf::ui::ComboBox::Notify::none);
    auto now = d->getCurrentSampleRate();
    if (now == 0.0) now = 48000.0;
    for (int s : d->getAvailableBufferSizes()) size.addItem (bufferSizeText (s, now), s);
    size.setText (bufferSizeText (d->getCurrentBufferSizeSamples(), now), kf::ui::ComboBox::Notify::none);
    size.onChange = [this] { updateConfig (false, false, false, true); };
}

void AudioSetup::fillMidi()
{
    std::vector<std::pair<kf::String, bool>> items;
    if (midi != nullptr)
        for (auto& p : midi->ports()) items.push_back ({ kf::String (p.name.toStdString()), p.on });
    midiIns.setItems (items);
}

void AudioSetup::updateAll()
{
    auto* k = currentKind();
    kind.setText (dm.getCurrentAudioDeviceType(), kf::ui::ComboBox::Notify::none);
    const bool separate = k == nullptr || k->hasSeparateInputsAndOutputs();
    fillDeviceBox (output, false);
    showDeviceName (output, false);
    input.setVisible (separate);
    meter.setVisible (separate);
    if (separate)
    {
        fillDeviceBox (input, true);
        showDeviceName (input, true);
    }

    auto* d = dm.getCurrentAudioDevice();
    hasDevice = d != nullptr;
    showOutChans = hasDevice && maxOuts > 0 && minOuts < (int) d->getOutputChannelNames().size();
    showInChans = hasDevice && maxIns > 0 && minIns < (int) d->getInputChannelNames().size();
    const auto setup = dm.getAudioDeviceSetup();
    const auto pairs = [] (const std::vector<kf::String>& names, const kf::audio::Channels& on)
    {
        std::vector<std::pair<kf::String, bool>> items;
        for (size_t i = 0; i < names.size(); i += 2)
            items.push_back ({ i + 1 >= names.size() ? names[i].trim() : pairName (names[i], names[i + 1]),
                               on[(int) i] || on[(int) i + 1] });
        return items;
    };
    if (showOutChans) outChans.setItems (pairs (d->getOutputChannelNames(), setup.outputChannels));
    if (showInChans) inChans.setItems (pairs (d->getInputChannelNames(), setup.inputChannels));
    outChans.setVisible (showOutChans);
    inChans.setVisible (showInChans);
    rate.setVisible (hasDevice);
    size.setVisible (hasDevice);
    if (hasDevice)
    {
        fillRates();
        fillSizes();
    }
    fillMidi();
    resized();
    repaint();
}

void AudioSetup::updateConfig (bool outputDevice, bool inputDevice, bool sampleRate, bool bufferSize)
{
    auto config = dm.getAudioDeviceSetup();
    kf::String error;
    if (outputDevice || inputDevice)
    {
        config.outputDeviceName = output.getSelectedId() < 0 ? kf::String() : output.getText();
        if (input.isVisible()) config.inputDeviceName = input.getSelectedId() < 0 ? kf::String() : input.getText();
        if (auto* k = currentKind(); k != nullptr && ! k->hasSeparateInputsAndOutputs())
            config.inputDeviceName = config.outputDeviceName;
        if (inputDevice) config.useDefaultInputChannels = true;
        else config.useDefaultOutputChannels = true;
        error = dm.setAudioDeviceSetup (config, true);
        showDeviceName (input, true);
        showDeviceName (output, false);
        resized();
    }
    else if (sampleRate)
    {
        if (rate.getSelectedId() > 0)
        {
            config.sampleRate = rate.getSelectedId();
            error = dm.setAudioDeviceSetup (config, true);
        }
    }
    else if (bufferSize)
    {
        if (size.getSelectedId() > 0)
        {
            config.bufferSize = size.getSelectedId();
            error = dm.setAudioDeviceSetup (config, true);
        }
    }
    if (error.isNotEmpty() && onError) onError ("The audio device couldn't be opened: " + error);
}

void AudioSetup::flipChannel (bool inputs, int row)
{
    auto config = dm.getAudioDeviceSetup();
    auto& original = inputs ? config.inputChannels : config.outputChannels;
    kf::audio::Channels bits;
    for (int i = 0; i < 256; i += 2) bits.setBit (i / 2, original[i] || original[i + 1]);
    if (inputs)
    {
        config.useDefaultInputChannels = false;
        flipBit (bits, row, minIns / 2, maxIns / 2);
    }
    else
    {
        config.useDefaultOutputChannels = false;
        flipBit (bits, row, minOuts / 2, maxOuts / 2);
    }
    for (int i = 0; i < 256; ++i) original.setBit (i, bits[i / 2]);
    dm.setAudioDeviceSetup (config, true);
}

std::vector<kf::String> AudioSetup::labelsShown() const
{
    std::vector<kf::String> v;
    for (auto& [text, r] : labels) v.push_back (text);
    return v;
}

std::vector<std::pair<kf::String, int>> AudioSetup::labelRows() const
{
    std::vector<std::pair<kf::String, int>> v;
    for (auto& [text, r] : labels) v.push_back ({ text, r.y });
    return v;
}

void AudioSetup::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
    g.setColour (theme::text);
    g.setFont (theme::font (theme::bodyPoints));
    for (auto& [text, r] : labels)
        g.drawFittedText (text, r, text == "Active MIDI inputs:" ? kf::draw::topRight : kf::draw::centredRight, 2);
}

void AudioSetup::resized()
{
    // JUCE's: the controls from a third of the way across, their words to the left of them.
    labels.clear();
    const int width = getWidth();
    const int h = theme::px (24), space = h / 4;
    const int left = kf::roundToInt ((float) width * 0.35f), controlWidth = kf::roundToInt ((float) width * 0.6f);
    int y = 15;
    auto row = [&] { kf::draw::IntRect r (left, y, controlWidth, h); y += h; return r; };
    auto label = [&] (const kf::String& text, kf::draw::IntRect r) { labels.push_back ({ text, { 0, r.y, kf::largest (0, left - theme::px (5)), r.h } }); };
    const auto separate = input.isVisible();

    if (kind.isVisible())
    {
        auto r = row();
        kind.setBounds (r);
        label ("Audio device type:", r);
        y += space * 3;
    }
    {
        auto r = row();
        const int testWidth = test.idealWidth (h);
        test.setBounds (r.removeFromRight (testWidth));
        r.removeFromRight (space);
        output.setBounds (r);
        label (separate ? "Output:" : "Device:", r);
        y += space;
        if (separate)
        {
            auto in = row();
            meter.setBounds (in.removeFromRight (testWidth).toFloat());
            in.removeFromRight (space);
            input.setBounds (in);
            label ("Input:", in);
            y += space;
        }
    }
    for (auto [shown, list, words] : { std::tuple { showOutChans, &outChans, "Active output channels:" }, { showInChans, &inChans, "Active input channels:" } })
    {
        if (! shown) continue;
        list->rowHeight = kf::smallest (22, h);
        const int listHeight = list->bestHeight (100);
        list->setBounds ((float) left, (float) y, (float) controlWidth, (float) listHeight);
        labels.push_back ({ words, { 0, y, kf::largest (0, left - theme::px (5)), h } });
        y += listHeight + space;
    }
    y += space * 2;
    if (hasDevice)
    {
        auto r = row();
        rate.setBounds (r);
        label ("Sample rate:", r);
        y += space;
        r = row();
        size.setBounds (r);
        label ("Audio buffer size:", r);
        y += space;
    }
    y += space;   // the settings' end, then the space after them
    y += space;
    midiIns.rowHeight = kf::smallest (22, h);
    const int midiHeight = midiIns.bestHeight (kf::smallest (h * 8, getHeight() - y - space - h));
    midiIns.setBounds ((float) left, (float) y, (float) controlWidth, (float) midiHeight);
    labels.push_back ({ "Active MIDI inputs:", { 0, y, kf::largest (0, left - theme::px (5)), midiHeight } });
    y += midiHeight + space;
    if (bluetooth.isVisible())
    {
        bluetooth.setBounds (kf::draw::IntRect (left, y, controlWidth, theme::px (24)).toFloat());
        y += theme::px (24) + space;
    }
    y += h;
    lowest = y;
}

} // namespace kal
