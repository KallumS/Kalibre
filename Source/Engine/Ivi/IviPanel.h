/*
    Instant Virtual Instrument's window, Kalibre's own copy (stage 6, decision
    0199, layer 4): the original's Plugin/PluginEditor, Views and Theme
    (KallumS/Instant-Virtual-Instrument), on Kalibre's own views and
    controls. The same layout for any width, the same colours (its own look,
    kf::ui::View::setLook), the same words, tips and keys; Text Size zooms
    everything, as the original's did. Its menus are the Mac's own, as
    Kalibre's other menus.

    Its keyboard plays from the computer's letter keys while they're held
    (A W S E D F T G Y H U J K O L P ; from C5).

    Change it as the original changes; Tests/App/TestIvi.cpp checks it.
*/
#pragma once

#include "IviProcessor.h"
#include "Controls.h"
#include "Draw.h"
#include "Menu.h"
#include "Messages.h"
#include "Theme.h"
#include "Ui.h"

#include <bitset>
#include <functional>
#include <memory>
#include <vector>

namespace kal { class DeviceInstance; class DevicePanel; }

namespace kal::ivi
{
namespace theme
{
    using kf::draw::Colour;
    // The original's Theme.h, by its names: each is Kalibre's own colour of that part, read as
    // it's drawn, so the window follows the theme chosen (0205). In Kalibre's first theme
    // they're the original's, every one.
    inline const Colour& accent       = kal::theme::accent;
    inline const Colour& control      = kal::theme::control;
    inline const Colour& ground       = kal::theme::ground;
    inline const Colour& ink          = kal::theme::ink;
    inline const Colour& roll         = kal::theme::roll;
    inline const Colour& sunken       = kal::theme::sunken;
    inline const Colour& rollLine     = kal::theme::lane;
    inline const Colour& frameHover   = kal::theme::frameHover;
    inline const Colour& popup        = kal::theme::raised;
    inline const Colour& rule         = kal::theme::rule;
    inline const Colour& thumb        = kal::theme::scrollGrab;
    inline const Colour& edge         = kal::theme::edge;
    inline const Colour& controlHeld  = kal::theme::controlHeld;
    inline const Colour& textDim      = kal::theme::textSecondary;
    inline const Colour& label        = kal::theme::textOnRaised;
    inline const Colour& controlHover = kal::theme::controlHover;
    inline const Colour& text         = kal::theme::text;
    inline const Colour& focus        = kal::theme::focusRing;
    inline const Colour& warn         = kal::theme::warn;
    inline const Colour& warnText     = kal::theme::warnText;

    constexpr float textPt = 13.0f;   // the font's whole height, not its points
    constexpr int controlHeight = 28;
    constexpr int gap = 12;
    constexpr int tooltipLine = 64;

    kf::draw::Font font();                // 13 points high, as the original's
    float textWidth (const kf::String&);
    int buttonWidth (const kf::String&);
    kf::String lines (const kf::String&, int max = tooltipLine);
    Colour interpolated (Colour, Colour other, float proportionOfOther);   // a part of the way to the other
    Colour shade (Colour, float amount);
    Colour withAlpha (Colour, float);
}

// Every call drawn larger by a scale (Text Size), as the original's content was: a view
// draws in its own unscaled points.
class Scaled : public kf::draw::Canvas
{
public:
    Scaled (kf::draw::Canvas& to, float s) : target (to), scale (s) {}
    void setColour (kf::draw::Colour c) override { target.setColour (c); }
    void setFont (kf::draw::Font f) override { f.height *= scale; target.setFont (f); }
    void fillAll() override { target.fillAll(); }
    void fillRect (kf::draw::Rect r) override { target.fillRect (m (r)); }
    void drawRect (kf::draw::Rect r, float t) override { target.drawRect (m (r), t * scale); }
    void fillRoundedRect (kf::draw::Rect r, float c) override { target.fillRoundedRect (m (r), c * scale); }
    void drawRoundedRect (kf::draw::Rect r, float c, float t) override { target.drawRoundedRect (m (r), c * scale, t * scale); }
    void fillEllipse (kf::draw::Rect r) override { target.fillEllipse (m (r)); }
    void drawEllipse (kf::draw::Rect r, float t) override { target.drawEllipse (m (r), t * scale); }
    void drawLine (kf::draw::Point a, kf::draw::Point b, float t) override { target.drawLine (m (a), m (b), t * scale); }
    void fillPath (const kf::draw::Path& p) override { target.fillPath (m (p)); }
    void strokePath (const kf::draw::Path& p, kf::draw::Stroke s) override { s.thickness *= scale; target.strokePath (m (p), s); }
    void drawText (const kf::String& t, kf::draw::Rect r, int j, bool e) override { target.drawText (t, m (r), j, e); }
    void drawFittedText (const kf::String& t, kf::draw::Rect r, int j, int l, float s) override { target.drawFittedText (t, m (r), j, l, s); }
    void save() override { target.save(); }
    void restore() override { target.restore(); }
    void clipTo (kf::draw::Rect r) override { target.clipTo (m (r)); }
    float textWidth (const kf::String& t, kf::draw::Font f) override { f.height *= scale; return target.textWidth (t, f) / scale; }
    void drawPicture (const kf::draw::PictureRef& p, kf::draw::Rect r, float o) override { target.drawPicture (p, m (r), o); }

private:
    kf::draw::Canvas& target;
    float scale;
    kf::draw::Path scaled;
    kf::draw::Rect m (kf::draw::Rect r) const { return { r.x * scale, r.y * scale, r.w * scale, r.h * scale }; }
    kf::draw::Point m (kf::draw::Point p) const { return { p.x * scale, p.y * scale }; }
    const kf::draw::Path& m (const kf::draw::Path&);
};

// The original's look-and-feel, for the controls in its window, at its Text Size.
class IviLook : public kf::ui::Look
{
public:
    float scale = 1.0f;

    void drawButton (kf::draw::Canvas&, const kf::ui::Button&, bool over, bool down) override;
    float buttonWidth (const kf::ui::Button&, float height) override;
    void drawTickBox (kf::draw::Canvas&, const kf::ui::TickBox&, bool over, bool down) override;
    void drawLinearSlider (kf::draw::Canvas&, const kf::ui::Slider&, kf::draw::Rect, float) override {}
    void drawRotarySlider (kf::draw::Canvas&, const kf::ui::Slider&, kf::draw::Rect, float pos, float start, float end) override;
    void drawSliderValue (kf::draw::Canvas&, const kf::ui::Slider&, kf::draw::Rect, const kf::String&) override;
    kf::ui::TextEditStyle sliderTyping (const kf::ui::Slider&) override;
    void drawComboBox (kf::draw::Canvas&, const kf::ui::ComboBox&, bool down) override;
    kf::draw::Rect comboBoxTextArea (const kf::ui::ComboBox&) override;
    void drawComboBoxText (kf::draw::Canvas&, const kf::ui::ComboBox&, kf::draw::Rect, const kf::String&, bool nothingChosen) override;
    void drawLabel (kf::draw::Canvas&, const kf::ui::Label&) override {}
    void drawScrollbar (kf::draw::Canvas&, const kf::ui::ScrollBar&, kf::draw::Rect, bool vertical, int thumbStart, int thumbSize, bool over, bool down) override;
    int defaultScrollbarWidth() override { return 8; }   // LookAndFeel_V4's
};

namespace ui
{
// A name at the left and a detail at the right, on two lines when they don't fit.
struct TextRow
{
    kf::String left, right;
    kf::draw::Rect leftBox, rightBox;
    int rows = 1;
    float place (kf::draw::Rect area);
    void draw (kf::draw::Canvas&, kf::draw::Colour leftColour, kf::draw::Colour rightColour) const;
    static constexpr float lineHeight = 24.0f;
};

// A view of the window's, drawn and clicked in its own unscaled points.
class Part : public kf::ui::View
{
public:
    explicit Part (const float& s) : scale (s) {}
    void paint (kf::draw::Canvas& c) override { Scaled g (c, scale); paintScaled (g); }
    virtual void paintScaled (kf::draw::Canvas&) = 0;
    float width() const { return bounds().w / scale; }    // not getWidth(): whole pixels, zoomed, would lose a point
    float height() const { return bounds().h / scale; }
    kf::draw::Rect area() const { return { 0, 0, width(), height() }; }
    kf::draw::Point unscaled (kf::draw::Point p) const { return { p.x / scale, p.y / scale }; }
    const float& scale;
};

// The sample: its waveform, the attack and the loop the analysis found, and a playhead.
class WaveformView : public Part
{
public:
    WaveformView (IviDevice& p, const float& s) : Part (s), processor (p) {}
    void paintScaled (kf::draw::Canvas&) override;
    void resized() override;
    std::vector<kf::draw::Rect> textBoxes() const { return { header.leftBox, header.rightBox }; }
    void refresh();
    void tick();
private:
    IviDevice& processor;
    std::shared_ptr<const SpectralModel> shown;
    std::vector<std::pair<float, float>> peaks;
    float lastPlayhead = -2.0f;
    TextRow header;
};

// The spectral model: the partials, the body curve and the noise.
class SpectrumView : public Part
{
public:
    SpectrumView (IviDevice& p, const float& s) : Part (s), processor (p) {}
    void paintScaled (kf::draw::Canvas&) override;
    void resized() override;
    std::vector<kf::draw::Rect> textBoxes() const { return { header.leftBox, header.rightBox }; }
private:
    IviDevice& processor;
    TextRow header;
};

// The library: every key by layer by round robin, and the keyswitches.
class ZoneMapView : public Part, private kf::Timer
{
public:
    ZoneMapView (IviDevice&, const float& s);
    void paintScaled (kf::draw::Canvas&) override;
    void resized() override;
    std::vector<kf::draw::Rect> textBoxes() const { return { header.leftBox, header.rightBox, legend.leftBox, legend.rightBox }; }
    int heightFor (int width) const;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseMove (const kf::ui::Mouse&) override;
    bool keyPressed (const kf::ui::Key&) override;
    void focusGained() override { repaint(); }
    void focusLost() override { repaint(); }
    static constexpr int labelWidth = 44;

    struct Hit { int key = -1; int layer = -1; };
    Hit hitAt (kf::draw::Point unscaledPoint) const;
    kf::String describeHit (Hit) const;
private:
    kf::draw::Rect gridArea() const;
    void press (Hit);
    void releaseAudition();
    void timerCallback() override { releaseAudition(); }
    void updateText();
    IviDevice& processor;
    int auditioning = -1;
    Hit cursor { 60, 2 };
    TextRow header, legend;
};

// The keyboard, as the original sets it: keys
// sound in the yellow, keyswitches carry a notch, keys outside the map are dim.
class KeyboardView : public Part
{
public:
    KeyboardView (IviDevice&, KeyboardState&, const float& s);
    void paintScaled (kf::draw::Canvas&) override;
    void setKeyWidth (float w) { keyWidth = w; repaint(); }
    float getKeyWidth() const { return keyWidth; }
    kf::draw::Rect rectangleForKey (int note) const;
    struct NoteAndVelocity { int note = -1; float velocity = 0; };
    NoteAndVelocity noteAt (kf::draw::Point unscaledPoint) const;
    void mouseMove (const kf::ui::Mouse& m) override { followPointer (m.position, false); }
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseEnter (const kf::ui::Mouse& m) override { followPointer (m.position, false); }
    void mouseExit (const kf::ui::Mouse& m) override { followPointer (m.position, false); }
    void focusGained() override { repaint(); }
    void focusLost() override { letGoAll(); repaint(); }
    // The typing keys: pressed is taken, held plays.
    bool keyPressed (const kf::ui::Key&) override;
    bool keyStateChanged (bool isKeyDown) override;
    static constexpr int rangeStart = 21, rangeEnd = 108;
private:
    struct Range { float start = 0, end = 0; bool contains (float x) const { return x >= start && x < end; } };
    Range span (int note, float width) const;
    Range spanShown (int note) const;
    void followPointer (kf::draw::Point viewPoint, bool down);
    void pressAt (kf::draw::Point viewPoint);
    void letGoAll();
    void drawWhiteNote (kf::draw::Canvas&, int note, kf::draw::Rect, bool down, bool over);
    void drawBlackNote (kf::draw::Canvas&, int note, kf::draw::Rect, bool down, bool over);
    bool isKeyswitch (int) const;
    bool isCurrentKeyswitch (int) const;
    bool isMapped (int) const;
    IviDevice& processor;
    KeyboardState& state;
    float keyWidth = 16.0f;
    static constexpr float blackLength = 0.7f, blackWidth = 0.7f;
    int noteOver = -1, noteHeld = -1;
    std::vector<kf::ui::Key> typingKeys;   // "awsedftgyhujkolp;", note 0 up
    std::bitset<128> keysHeld;
    int typingOctave = 6;
    float velocity = 1.0f;
};

kf::draw::Colour layerColour (int layer, int numLayers);
} // namespace ui

// Everything in the window, laid out for a width in unscaled points.
class IviContent : public kf::ui::View
{
public:
    IviContent (IviDevice&, const float& scale);
    ~IviContent() override;

    // Positions everything for this width; returns the height it needs.
    int layout (int width);
    void paint (kf::draw::Canvas&) override;
    void refreshFromProcessor();
    void tick();

    // A titled panel holding a row of named controls.
    struct Group : public ui::Part
    {
        Group (kf::String t, const float& s) : Part (s), title (std::move (t)) {}
        void paintScaled (kf::draw::Canvas&) override;
        void layoutCells();
        void add (kf::ui::View& c, const kf::String& name, int width);
        int naturalWidth() const;
        int heightFor (int width) const;
        static constexpr int labelHeight = 34, knobHeight = 70, rowHeight = labelHeight + 4 + knobHeight;
        kf::String title;
        struct Cell { kf::ui::View* comp; kf::String name; int width; kf::draw::Rect labelBox; };
        std::vector<Cell> cells;
    };

    // Reachable by the panel and the tests.
    kf::ui::Button loadButton, demoButton, exportButton, undoButton, dismissButton, newTakesButton;
    kf::ui::ComboBox textSize;
    std::vector<std::unique_ptr<kf::ui::Button>> articulationButtons;
    ui::WaveformView waveform;
    ui::SpectrumView spectrum;
    ui::ZoneMapView zoneMap;
    ui::KeyboardView keyboard;
    Group mapping, timbre, dynamics, shape, output;
    std::function<void()> onExport, onLoad, onTextSize;
    kf::draw::Rect textSizeLabelBox, messageArea;   // unscaled
    const IviDevice::Message& shown() const { return shownMessage; }

    static constexpr int minimumWidth = 560;
    static constexpr int preferredWidth = 1320;

    // A control by its name over it (the tests).
    kf::ui::View* controlNamed (const kf::String&) const;

private:
    kf::ui::Slider& knob (Group&, const char* id, const kf::String& name, const kf::String& tip);
    kf::ui::ComboBox& combo (Group&, const char* id, const kf::String& name, const kf::String& tip, const std::vector<kf::String>& items = {});
    kf::ui::TickBox& toggle (Group&, const char* id, const kf::String& name, const kf::String& tip);
    void updateArticulationButtons();
    void place (kf::ui::View&, float x, float y, float w, float h);

    IviDevice& processor;
    const float& scale;
    IviDevice::Message shownMessage;
    int shownArticulation = -1, shownKeyswitchBase = -2;
    bool wasExporting = false;
    std::vector<std::unique_ptr<kf::ui::View>> owned;
    struct Tie;
    std::vector<std::unique_ptr<Tie>> ties;
    struct KnobCell { kf::ui::Slider* slider; int width; };
    std::vector<KnobCell> knobs;
};

// The window: the content, zoomed for Text Size and scrolled when smaller.
class IviPanel : public kf::ui::View,
                 public kf::ui::FileDropTarget,
                 private kf::ChangeListener,
                 private kf::Timer
{
public:
    explicit IviPanel (IviDevice&);
    ~IviPanel() override;

    void paint (kf::draw::Canvas&) override;
    void resized() override;
    bool keyPressed (const kf::ui::Key&) override;
    bool interestedInFiles (const std::vector<kf::String>&) override;
    void filesDropped (const std::vector<kf::String>&, kf::draw::Point) override;

    // Text Size: 100, 125, 150 or 200 (%), remembered between sessions.
    void setTextSize (int percent);
    int getTextSize() const noexcept { return textSizePercent; }
    static const std::vector<int>& textSizes();
    // Where it's remembered (Kalibre's own folder, set by the app; the tests' own).
    static std::function<int()> recallTextSize;
    static std::function<void (int)> rememberTextSize;

    // The size it would like, and the smallest (the window's limits).
    kf::draw::Point preferredSize();
    int minimumWidth() const;
    std::function<void (int, int)> onPreferredSizeChanged;   // the window takes it

    IviContent& getContent() noexcept { return content; }
    kf::ui::Viewport& getViewport() noexcept { return viewport; }
    // What the panel asks for (the tests answer them).
    std::function<void()> chooseSample, showExportMenu;

    void layoutContent();
    void timerCallback() override;

private:
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void defaultChooseSample();
    void defaultShowExportMenu();

    IviDevice& processor;
    float scale = 1.0f;
    IviLook look;
    kf::ui::Viewport viewport;
    kf::ui::View holder;
    IviContent content;
    int textSizePercent = 100;
    struct Panels;
    std::unique_ptr<Panels> panels;
};

// Its window in Kalibre: a device's panel round it, as the original's: resizable, never narrower than the content's
// least at its Text Size, at first the size it would like (within the screen).
DevicePanel* makeIviEditor (DeviceInstance& held, IviDevice&);

} // namespace kal::ivi
