#include "Maths.h"
#include "TransientQuestion.h"
#include "OwnTypes.h"
#include "Uikf.h"

#include "AudioTools.h"
#include "Edit.h"
#include "Theme.h"
#include "Pen.h"

namespace kal
{
using namespace juce;

namespace
{
// Each source's every possible hit, found once; at any sensitivity, its hits are quick to count.
struct Looked
{
    Id clip = 0;
    std::vector<audiotools::HitCandidate> candidates;
    double rate = 0;
};

// Kalibre's own view (kf::ui, 0197, layer 2), its slider JUCE's inside it.
class SensitivityPanel : public kf::ui::View
{
public:
    SensitivityPanel (Controller& ctrl, std::vector<Looked> l) : c (ctrl), looked (std::move (l))
    {
        slider.setSliderStyle (theme::Slider::LinearHorizontal);
        slider.setTextBoxStyle (theme::Slider::NoTextBox, false, 0, 0);
        slider.setRange (0.0, 100.0, 1.0);
        slider.setValue (c.transientSensitivity * 100.0, kf::ui::Slider::Notify::none);
        slider.setDoubleClickReturnValue (true, 50.0);
        slider.setTitle ("Sensitivity");
        slider.setTooltip (theme::wrapTip ("Higher finds more hits, the quiet ones too; lower, only the strongest. Double-click for the middle."));
        slider.onValueChange = [this] { count(); };
        jucePart.add (slider);
        setSize (theme::px (420), theme::px (84));
        count();
    }

    double sensitivity() const { return slider.getValue() / 100.0; }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.setFont (theme::font());
        g.setColour (theme::text);
        auto r = uikf::area (*this);
        g.drawText ("Sensitivity  " + kf::String (kf::roundToInt (slider.getValue())) + "%", r.removeFromTop (theme::px (20)), kf::draw::centredLeft);
        r.removeFromTop (theme::px (24));   // the slider
        g.setFont (theme::font (theme::smallPoints));
        g.setColour (theme::textSecondary);
        auto ends = r.removeFromTop (theme::px (16));
        g.drawText ("Fewer hits", ends, kf::draw::centredLeft);
        g.drawText ("More hits", ends, kf::draw::centredRight);
        g.setFont (theme::font());
        g.setColour (theme::text);
        g.drawText (toJuce (said), r, kf::draw::centredLeft);
    }

    void resized() override
    {
        auto r = uikf::area (*this);
        r.removeFromTop (theme::px (20));
        slider.setBounds (r.removeFromTop (theme::px (24)));
    }

private:
    Controller& c;
    std::vector<Looked> looked;
    theme::Slider slider;
    kf::String said;
    uikf::Children jucePart { *this };   // last: lets go of the slider first

    // How many clips it makes at this sensitivity: the cuts the split itself would make.
    void count()
    {
        size_t clips = 0, hits = 0;
        for (auto& l : looked)
        {
            std::vector<double> seconds;
            for (int s : audiotools::hitsAt (l.candidates, sensitivity(), l.rate)) seconds.push_back (s / l.rate);
            hits += seconds.size();
            if (l.clip != 0) clips += edit::cutsAtSource (c.project, l.clip, seconds).size() + 1;
            else clips += (size_t) std::count_if (seconds.begin(), seconds.end(), [] (double s) { return s > 0.01; }) + 1;
        }
        said = clips <= looked.size() ? kf::String ("No hits found: nothing is split. Raise the sensitivity to find quieter ones.")
                                      : "Makes " + clipsForHits ((int) clips, (int) hits) + ".";
        describe (kf::ui::Role::none, {}, said);   // VoiceOver reads it too
        repaint();
    }
};
} // namespace

kf::String clipsForHits (int clips, int hits)
{
    if (clips == hits + 1)
        return kf::String (clips) + " clips: one for each of the " + kf::String (hits) + (hits == 1 ? " hit" : " hits")
             + ", and one for what comes before the first";
    if (clips == hits) return kf::String (clips) + " clips, one for each hit";
    return kf::String (clips) + " clips, at " + kf::String (hits) + (hits == 1 ? " hit" : " hits");
}

void askTransients (Controller& c, const kf::String& title, std::vector<TransientSource> sources, std::function<void (double)> go)
{
    std::vector<Looked> looked;
    for (auto& s : sources)
    {
        const auto file = s.clip != 0 ? [&] { const auto* cl = c.project.clip (s.clip); return cl ? c.fileOf (*cl, false) : kf::File(); }() : s.file;
        kf::audio::Buffer<float> buf;
        double rate = 0;
        if (! Controller::readAudio (file, buf, rate) || rate <= 0) continue;
        looked.push_back ({ s.clip, audiotools::hitCandidates (buf.getArrayOfReadPointers(), buf.getNumChannels(), buf.getNumSamples(), rate), rate });
    }
    if (looked.empty()) { c.say ("Kalibre can't read that audio to find its hits.", true); return; }
    auto panel = std::make_shared<SensitivityPanel> (c, std::move (looked));
    kf::ui::Question w (title, "How readily a hit is found: higher finds more, the quiet ones too.");
    w.addView (panel);
    w.addButton ("Split", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, panel, go] (int r, const kf::ui::Question&)
    {
        if (r != 1) return;
        const double s = panel->sensitivity();
        c.setTransientSensitivity (s);
        go (s);
    });
}

} // namespace kal
