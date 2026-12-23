#include "WarpMenu.h"
#include "Maths.h"
#include "OwnTypes.h"
#include "Uikf.h"

#include "Pen.h"
#include "Theme.h"
#include "Warp.h"

namespace kal
{

namespace
{
struct Way { WarpMode mode; const char* name; const char* label; };
constexpr Way ways[] {
    { WarpMode::Off, "Off: Its Own Speed", "" },
    { WarpMode::Repitch, "Repitch: Like Tape", "repitch" },
    { WarpMode::Beats, "Beats: Drums and Loops", "beats" },
    { WarpMode::Granular, "Granular: Drums and Textures", "granular" },
    { WarpMode::Texture, "Texture: Pads and Sound Design", "texture" },
    { WarpMode::Spectral, "Spectral: Tonal and Mixes", "spectral" },
    { WarpMode::Voice, "Voice: Singers and Solo Instruments", "voice" },
};

class TexturePanel : public kf::ui::View
{
public:
    explicit TexturePanel (const AudioData& a)
    {
        const auto set = [this] (theme::Slider& s, const char* title, const char* tip, double from, double to, double step, double value, double usual)
        {
            s.setSliderStyle (theme::Slider::LinearHorizontal);
            s.setTextBoxStyle (theme::Slider::NoTextBox, false, 0, 0);
            s.setRange (from, to, step);
            s.setValue (value, kf::ui::Slider::Notify::none);
            s.setDoubleClickReturnValue (true, usual);
            s.setTitle (title);
            s.setTooltip (theme::wrapTip (tip));
            s.onValueChange = [this] { repaint(); };
            parts.add (s);
        };
        const AudioData usual;
        set (size, "Grain Size", "How long each piece of the sound is. Short is grainy, long is smooth. Double-click for the usual.", 10.0, 500.0, 1.0, a.grainMs, usual.grainMs);
        set (random, "Randomness", "How far each grain is from its place in the sound, by chance. Double-click for the usual.", 0.0, 100.0, 1.0, a.grainRandom * 100.0, usual.grainRandom * 100.0);
        setSize (theme::px (420), theme::px (100));
    }

    double grainMs() const { return size.getValue(); }
    double grainRandom() const { return random.getValue() / 100.0; }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.setFont (theme::font());
        g.setColour (theme::text);
        auto r = uikf::area (*this);
        g.drawText ("Grain Size  " + kf::String (kf::roundToInt (size.getValue())) + " ms", r.removeFromTop (theme::px (20)), kf::draw::centredLeft);
        r.removeFromTop (theme::px (30));
        g.drawText ("Randomness  " + kf::String (kf::roundToInt (random.getValue())) + "%", r.removeFromTop (theme::px (20)), kf::draw::centredLeft);
    }

    void resized() override
    {
        auto r = uikf::area (*this);
        for (auto* s : { &size, &random })
        {
            r.removeFromTop (theme::px (20));
            s->setBounds (r.removeFromTop (theme::px (24)));
            r.removeFromTop (theme::px (6));
        }
    }

private:
    theme::Slider size, random;
    uikf::Children parts { *this };   // last: lets go of the sliders first
};
} // namespace

const char* warpLabel (WarpMode mode)
{
    for (auto& w : ways) if (w.mode == mode) return w.label;
    return "";
}

void askTexture (Controller& c, Id id)
{
    const auto* clip = c.project.clip (id);
    if (clip == nullptr) return;
    auto panel = std::make_shared<TexturePanel> (clip->audio);
    kf::ui::Question w ("Texture", "The sound is made again from short grains of itself.");
    w.addView (panel);
    w.addButton ("Set", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, id, panel] (int ok, const kf::ui::Question&)
    {
        if (ok != 1) return;
        c.apply ("Texture", [id, ms = panel->grainMs(), random = panel->grainRandom()] (Project& p)
        {
            if (auto* cl = p.clip (id)) { cl->audio.grainMs = ms; cl->audio.grainRandom = random; }
        });
    });
}

kf::ui::Menu warpMenu (Controller& c, Id id)
{
    kf::ui::Menu warp;
    const auto* clip = c.project.clip (id);
    if (clip == nullptr) return warp;
    for (auto& w : ways)
        warp.addItem (w.name, true, clip->audio.warp == w.mode, [&c, id, mode = w.mode]
        {
            c.apply ("Warp", [id, mode] (Project& p)
            {
                auto* cl = p.clip (id);
                if (! cl) return;
                cl->audio.warp = mode;
                // Warping with no tempo known: assume it was played at the project's.
                if (mode != WarpMode::Off && cl->audio.sourceBpm <= 0 && cl->audio.markers.size() < 2)
                    cl->audio.sourceBpm = p.tempo.bpmAt (cl->start);
            });
            // Off plays the file as it is, its transposing with it; it isn't forgotten (0221).
            if (const auto* cl = c.project.clip (id); mode == WarpMode::Off && cl != nullptr && std::abs (cl->audio.transpose) > 1.0e-6)
                c.say ("Warp is off: the clip plays as it was recorded. Its transposing ("
                       + kf::String (cl->audio.transpose > 0 ? "+" : "") + ui::number (cl->audio.transpose, cl->audio.transpose == std::round (cl->audio.transpose) ? 0 : 2)
                       + " semitones) is kept, and heard again when it's warped.", false, true);
        });
    warp.addSeparator();
    warp.addItem (ui::u8 ("Texture\xe2\x80\xa6"), clip->audio.warp == WarpMode::Texture, false, [&c, id] { askTexture (c, id); });
    warp.addItem (ui::u8 ("The File's Tempo\xe2\x80\xa6"), [&c, id]
    {
        kf::ui::Question w ("The File's Tempo", "BPM the audio was played at. It's stretched to the project's tempo.");
        w.addText ("bpm", own (kf::String (c.project.clip (id)->audio.sourceBpm, 2)));
        w.addButton ("Set", 1, kf::ui::Question::Key::returnKey);
        w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        uikf::ask (w, [&c, id] (int ok, const kf::ui::Question& asked)
        {
            if (ok != 1) return;
            const double bpm = asked.text ("bpm").getDoubleValue();
            if (bpm < 20 || bpm > 400) return;
            c.apply ("File Tempo", [id, bpm] (Project& p)
            {
                auto* cl = p.clip (id);
                if (! cl) return;
                cl->audio.sourceBpm = bpm;
                if (cl->audio.warp == WarpMode::Off) cl->audio.warp = WarpMode::Spectral;
                cl->length = (Tick) std::llround (cl->audio.sourceLength * bpm / 60.0 * PPQ) - cl->offset;
            });
        });
    });
    warp.addItem ("Add a Warp Marker at the Cursor", clip->start <= c.cursor && clip->end() > c.cursor, false, [&c, id]
    {
        c.apply ("Warp Marker", [&c, id] (Project& p)
        {
            auto* cl = p.clip (id);
            if (! cl) return;
            const Tick rel = c.cursor - (cl->start - cl->offset);
            const double src = AudioCache::sourceSecondsAt (cl->audio, rel);
            cl->audio.markers.push_back ({ src < 0 ? cl->audio.sourceStart + p.tempo.secondsAt (c.cursor) - p.tempo.secondsAt (cl->start - cl->offset) : src, rel });
            if (cl->audio.warp == WarpMode::Off) cl->audio.warp = WarpMode::Spectral;
        });
    });
    return warp;
}

} // namespace kal
