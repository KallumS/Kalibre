#include "Maths.h"
#include "OwnedArray.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Gain.h"
#include "HardwareInsert.h"
#include "Uikf.h"
#include "Messages.h"
#include "Base64.h"
#include "OwnTypes.h"
#include "XmlElement.h"

#include "Theme.h"
#include "Pen.h"

namespace kal
{

HardwareBus& HardwareBus::get()
{
    static HardwareBus bus;
    return bus;
}

PluginRef hardwareInsertRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "hardware-insert";
    r.name = "Hardware Insert";
    r.manufacturer = "Kalibre";
    return r;
}

static std::vector<kf::String> pairNames()
{
    std::vector<kf::String> s;
    for (int i = 0; i < 16; ++i) s.push_back (kf::String (i * 2 + 1) + "-" + kf::String (i * 2 + 2));
    return s;
}

DevicePanel* makeInsertEditor (DeviceInstance&, HardwareInsert&);   // below

HardwareInsert::HardwareInsert()
{
    // Its panel, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<HardwareInsert> ([] (DeviceInstance& held, HardwareInsert& p) { return makeInsertEditor (held, p); }), true);
    (void) panel;
    auto add = [this] (auto p) { params.push_back (p.get()); addParameter (std::move (p)); };
    using namespace kf::audio;
    add (std::make_unique<ParameterChoice> ("send", 1, "Send to Outputs", pairNames(), 2));
    add (std::make_unique<ParameterChoice> ("return", 1, "Return from Inputs", pairNames(), 2));
    add (std::make_unique<ParameterInt> ("latency", 1, "Round Trip (samples)", 0, 48000, 0));
    add (std::make_unique<ParameterFloat> ("gain", 1, "Return Gain", kf::audio::Range<float> (-24.0f, 24.0f), 0.0f, ParameterAttributes { " dB" },
                                          [] (float v, int) { const kf::String said (v, 1); return said == "-0.0" ? kf::String ("0.0") : said; }));
}

kf::audio::Processor::Description HardwareInsert::describe() const
{
    Description d;
    d.manufacturer = "Kalibre";
    d.identifier = "hardware-insert";
    return d;
}

int HardwareInsert::pair (int which) const
{
    return kf::roundToInt (params[(size_t) which]->convertFrom0to1 (params[(size_t) which]->getValue()));
}

void HardwareInsert::applyLatency()
{
    const int samples = kf::roundToInt (params[Latency]->convertFrom0to1 (params[Latency]->getValue()));
    if (samples != getLatencySamples()) setLatencySamples (samples);
}

void HardwareInsert::prepareToPlay (double r, int)
{
    rate = r;
    applyLatency();
}

void HardwareInsert::ping()
{
    pingResult = -2;
    pingState = 1;
}

void HardwareInsert::processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    midi.clear();
    auto& hw = HardwareBus::get();
    const int n = audio.getNumSamples();
    const int outCh = pair (SendPair) * 2, inCh = pair (ReturnPair) * 2;
    if (! hw.live || hw.samples != n || outCh + 1 >= hw.numOutputs || inCh + 1 >= hw.numInputs || hw.inputs == nullptr)
    {
        sampleClock += n;
        return;   // no interface (exporting, or the channels aren't there): the sound passes through
    }
    // Ping: one click out, then listen for a second for it to come back.
    if (pingState.load() == 1)
    {
        audio.clear();
        audio.setSample (0, 0, 0.9f);
        audio.setSample (1, 0, 0.9f);
        pingSent = sampleClock;
        pingState = 2;
    }
    else if (pingState.load() == 2) audio.clear();
    for (int c = 0; c < 2; ++c) hw.sends.addFrom (outCh + c, 0, audio.getReadPointer (c), n);
    const float g = kf::audio::decibelsToGain (params[InputGain]->convertFrom0to1 (params[InputGain]->getValue()));
    for (int c = 0; c < 2; ++c)
    {
        const float* in = hw.inputs[inCh + c];
        auto* out = audio.getWritePointer (c);
        for (int i = 0; i < n; ++i) out[i] = in ? in[i] * g : 0.0f;
    }
    if (pingState.load() == 2)
    {
        for (int i = 0; i < n; ++i)
            if (std::abs (hw.inputs[inCh] ? hw.inputs[inCh][i] : 0.0f) > 0.1f)
            {
                const int found = (int) (sampleClock + i - pingSent);
                pingResult = found;
                pingState = 0;
                kf::messages::post ([this, found]
                {
                    params[Latency]->setValueNotifyingHost (params[Latency]->convertTo0to1 ((float) found));
                    applyLatency();
                });
                break;
            }
        if (pingState.load() == 2 && sampleClock - pingSent > (std::int64_t) rate) { pingResult = -1; pingState = 0; }
        audio.clear();
    }
    sampleClock += n;
}

std::vector<std::uint8_t> HardwareInsert::getState() const
{
    kf::XmlElement x ("HardwareInsert");
    for (auto* p : params) x.setAttribute (own (p->getParameterID()), p->getValue());
    const auto bytes = kf::xml::toBinary (x);
    return { bytes.begin(), bytes.end() };
}

void HardwareInsert::setState (const std::uint8_t* d, std::size_t size)
{
    if (auto x = kf::xml::fromBinary (d, size))
        for (auto* p : params)
            if (x->hasAttribute (own (p->getParameterID()))) p->setValueNotifyingHost ((float) x->getDoubleAttribute (own (p->getParameterID())));
    applyLatency();
}

//==============================================================================
namespace
{
class InsertEditor : public DevicePanel, private kf::Timer
{
public:
    // `held` is the insert as the engine holds it (its DeviceInstance), `p` the insert itself.
    InsertEditor (DeviceInstance& held, HardwareInsert& p) : DevicePanel (held), proc (p)
    {
        for (int i : { (int) HardwareInsert::SendPair, (int) HardwareInsert::ReturnPair })
        {
            auto* b = choosers.add (new theme::HouseButton ({}, i == 0 ? "The interface's outputs the sound goes out of." : "The inputs it comes back in on."));
            b->onClick = [this, i, b]
            {
                kf::ui::Menu m;
                for (int k = 0; k < 16; ++k)
                    m.addItem (kf::String (k * 2 + 1) + "-" + kf::String (k * 2 + 2), true, proc.pair (i) == k, [this, i, k]
                    {
                        proc.param (i)->setValueNotifyingHost (proc.param (i)->convertTo0to1 ((float) k));
                        refresh();
                    });
                uikf::show (m, b);
            };
            addAndMakeVisible (*b);
        }
        addAndMakeVisible (pingButton);
        pingButton.onClick = [this] { proc.ping(); startTimerHz (10); refresh(); };
        gain.setSliderStyle (theme::Slider::RotaryHorizontalVerticalDrag);
        gain.setTextBoxStyle (theme::Slider::TextBoxBelow, false, 64, 14);
        gainAttachment = std::make_unique<uikf::SliderAttachment> (*proc.param (HardwareInsert::InputGain), gain);
        addAndMakeVisible (gain);
        setResizable (true, false);
        setResizeLimits (260, 160, 2000, 1200);
        setSize (420, 220);
        refresh();
    }

    void timerCallback() override { refresh(); if (! proc.pinging()) stopTimer(); }

    void refresh()
    {
        choosers[0]->setButtonText ("Out " + kf::String (proc.pair (0) * 2 + 1) + "-" + kf::String (proc.pair (0) * 2 + 2));
        choosers[1]->setButtonText ("In " + kf::String (proc.pair (1) * 2 + 1) + "-" + kf::String (proc.pair (1) * 2 + 2));
        resized();   // as wide as their names
        repaint();
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.fillAll (theme::sunken);
        g.setColour (theme::text);
        g.setFont (theme::font());
        const int lat = proc.getLatencySamples();
        kf::String status = proc.pinging() ? kf::String ("Listening for the click") + ui::u8 ("\xe2\x80\xa6")
                      : proc.pingResult.load() == -1 ? kf::String ("No click came back. Check the cables and the channels.")
                      : "Round trip: " + kf::String (lat) + " samples (" + kf::String (lat * 1000.0 / kf::largest (1.0, proc.sampleRate()), 1) + " ms)";
        g.drawFittedText (status, getLocalBounds().reduced (12).removeFromBottom (40), kf::draw::centredLeft, 2);
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawFittedText ("Out to the hardware, back in; Ping measures the delay so everything stays in time.",
                          getLocalBounds().reduced (12).removeFromTop (34), kf::draw::topLeft, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12).withTrimmedTop (38);
        auto row = r.removeFromTop (theme::px (26));
        for (auto* b : choosers) { b->setBounds (row.removeFromLeft (b->idealWidth (theme::smallControl) + 20)); row.removeFromLeft (8); }
        pingButton.setBounds (row.removeFromLeft (pingButton.idealWidth (theme::smallControl)));
        gain.setBounds (r.removeFromLeft (90).withTrimmedBottom (40));
    }

private:
    HardwareInsert& proc;
    kf::OwnedArray<theme::HouseButton> choosers;
    theme::HouseButton pingButton { "Ping", "Send a click through the hardware and measure how long it takes to come back." };
    theme::Slider gain;
    std::unique_ptr<uikf::SliderAttachment> gainAttachment;
};
} // namespace

DevicePanel* makeInsertEditor (DeviceInstance& held, HardwareInsert& p) { return new InsertEditor (held, p); }

} // namespace kal
