#include "Clock.h"
#include "Pen.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Maths.h"
#include "DeviceRack.h"
#include "PluginViewEditor.h"
#include "Uikf.h"
#include "AudioFiles.h"
#include "OwnTypes.h"
#include "PluginMenu.h"
#include "DrumMachine.h"
#include "DrumPadsDevice.h"
#include "NoteSplitterEditor.h"

#include "Modulation.h"
#include "BuiltinInstruments.h"
#include "HardwareInsert.h"
#include "MorphProcessor.h"
#include "ContainerProcessor.h"
#include "MultibandProcessor.h"
#include "StereoSplitProcessor.h"
#include "Editors.h"
#include "PluginApart.h"
#include "JsfxDevice.h"
#include "LuaTool/LuaTool.h"
#include "SwipeWatch.h"
#include "Window.h"
#include "PluginWindow.h"
#include "PluginPictures.h"

namespace kal
{

//==============================================================================
// The camera button (0138): a picture of the plug-in's window for the browser.
class CameraButton : public theme::HouseButton
{
public:
    CameraButton() : HouseButton ({}, "Take a picture of the plug-in's window, for the browser: it's shown at its own size for a moment, "
                                      "and the picture goes under its name in the Plug-ins tab.") {}
    void paint (kf::draw::Canvas& canvas) override
    {
        HouseButton::paint (canvas);
        Pen g (canvas);
        // A camera: a body, its top bump and a lens.
        const auto b = getLocalBounds().toFloat();
        const float s = kf::smallest (b.getWidth(), b.getHeight()) * 0.56f;
        const auto body = kf::draw::Rect (s, s * 0.68f).withCentre (b.getCentre().translated (0.0f, s * 0.06f));
        g.setColour (isEnabled() ? theme::ink : theme::edge);
        kf::draw::Shape p;   // curved corners, as JUCE's addRoundedRectangle
        p.addRoundedRectangle (body, s * 0.12f);
        p.addRectangle (kf::draw::Rect (s * 0.34f, s * 0.14f).withCentre ({ body.getCentreX(), body.getY() - s * 0.05f }));
        g.fillPath (p);
        g.setColour (theme::control);
        const float r = s * 0.2f;
        g.fillEllipse (body.getCentreX() - r, body.getCentreY() - r, r * 2.0f, r * 2.0f);
        g.setColour (isEnabled() ? theme::ink : theme::edge);
        g.fillEllipse (body.getCentreX() - r * 0.5f, body.getCentreY() - r * 0.5f, r, r);
    }
};

//==============================================================================
// Window Off (0142): an eye, struck through while the plug-in's window is off.
class EyeButton : public theme::HouseButton
{
public:
    EyeButton() : HouseButton ({}, {}, true) {}
    void paint (kf::draw::Canvas& canvas) override
    {
        HouseButton::paint (canvas);
        Pen g (canvas);
        const auto b = getLocalBounds().toFloat();
        const float s = kf::smallest (b.getWidth(), b.getHeight()) * 0.62f;
        const auto c = b.getCentre();
        // Drawn in what the button's words are drawn in: ink on its fill, on or off.
        g.setColour (isEnabled() ? theme::ink : theme::edge);
        kf::draw::Shape eye;
        eye.startNewSubPath (c.x - s * 0.5f, c.y);
        eye.quadraticTo (c.x, c.y - s * 0.42f, c.x + s * 0.5f, c.y);
        eye.quadraticTo (c.x, c.y + s * 0.42f, c.x - s * 0.5f, c.y);
        eye.closeSubPath();
        g.strokePath (eye, kf::draw::Stroke (1.4f));
        g.fillEllipse (c.x - s * 0.14f, c.y - s * 0.14f, s * 0.28f, s * 0.28f);
        if (getToggleState()) g.drawLine (c.x - s * 0.45f, c.y + s * 0.38f, c.x + s * 0.45f, c.y - s * 0.38f, 1.6f);
    }
};

//==============================================================================
// Kalibre's own view (0197 layer 2): its buttons its own children; the device's
// window (a view of Kalibre's own since 0199 layer 7, piece 6) in its clip, a view
// that cuts it, shrunk by a transform; a plug-in's own window in it is cut and
// shrunk by Kalibre's window (kf::ui::Hosted::cutTo), as JUCE's PluginClip did (0058).
class RackPanel : public kf::ui::View, public kf::ui::DropTarget, private kf::ui::View::Watcher
{
public:
    RackPanel (Controller& ctrl, Id dev, DeviceRack& r) : c (ctrl), id (dev), rack (r)
    {
        for (auto* b : { &power, &bypass, &random, &menu, &ab, &presets, &window, &match }) jucePart.add (*b);
        jucePart.add (camera, false);
        camera.setTitle ("Take a Picture");
        camera.onClick = [this] { rack.photograph (id); };
        jucePart.add (windowOff, false);
        windowOff.setTitle ("Window Off");
        windowOff.onClick = [this]
        {
            const auto* d = device();
            if (! d) return;
            const bool off = ! d->windowOff;
            if (off && rack.isFloating (id)) rack.dock (id);
            c.apply (off ? "Plug-in Window Off" : "Plug-in Window On", [this, off] (Project& p) { if (auto* x = p.device (id)) x->windowOff = off; });
            if (off) c.say (kf::String (d->plugin.name) + "'s window is off: its memory is let go of, and it keeps playing. Click the eye to see it again.");
        };
        ab.onClick = [this]
        {
            if (kf::ui::modifiersNow().isPopupMenu()) return;
            c.switchAB (id);
        };
        presets.onClick = [this] { presetMenu(); };
        power.setTitle ("Plug-in On");
        bypass.setTitle ("Bypass");
        random.setTitle ("Random Settings");
        random.onClick = [this] { c.randomSettings (id); };
        menu.setTitle ("Plug-in Menu");
        window.setTitle ("Its Own Window");
        match.setTitle ("Match Loudness");
        power.onClick = [this] { c.setDeviceActive (id, ! device()->active); };
        bypass.onClick = [this] { c.apply ("Bypass", [this] (Project& p) { if (auto* d = p.device (id)) d->bypassed = ! d->bypassed; }); };
        match.onClick = [this] { c.apply ("Match Loudness", [this] (Project& p) { if (auto* d = p.device (id)) d->matchLoudness = ! d->matchLoudness; }); };
        window.onClick = [this] { if (rack.isFloating (id)) rack.dock (id); else rack.float_ (id); };
        menu.onClick = [this] { showMenu(); };
        clip.setVisible (false);
        clip.setInterceptsMouseClicks (false, true);
        kf::ui::View::add (clip);
        update();
    }

    ~RackPanel() override { dropEditor(); }

    // Put in a window (or taken out): its plug-in's window opens now if it waited.
    void parentHierarchyChanged() override { if (! editor) update(); }

    // Where it is, as JUCE's rectangles, for the layout code that works in them.
    int getX() const { return (int) bounds().x; }
    int getY() const { return (int) bounds().y; }
    kf::draw::IntRect getBounds() const { return uikf::boundsOf (*this); }
    kf::draw::IntRect getLocalBounds() const { return uikf::area (*this); }
    void setBounds (int x, int y, int w, int h) { kf::ui::View::setBounds ((float) x, (float) y, (float) w, (float) h); }

    // Something dragged over the device's window (a sound from the browser onto Kalibre
    // Sampler, or a Drums pad): handed to the window, at its own point (0116). On the Mac
    // the window is in a native view of its own (0058) that Kalibre's drags never reach.
    // The point in the window's own units (where the clip shows it, placed and scaled).
    kf::ui::DropTarget* editorTarget() const { return editor ? dynamic_cast<kf::ui::DropTarget*> (editor.get()) : nullptr; }
    kf::ui::DragItem forEditor (const kf::ui::DragItem& d) const
    {
        const auto inClip = kf::draw::Point (d.at.x - clip.bounds().x, d.at.y - clip.bounds().y);
        const auto p = editor->getTransform().undo (inClip);
        const kf::draw::IntPoint at (kf::roundToInt (p.x), kf::roundToInt (p.y));   // as JUCE's drop was, in whole points
        auto item = d;
        item.at = { (float) at.x, (float) at.y };
        return item;
    }
    bool interestedInDrag (const kf::ui::DragItem& d) override
    {
        auto* t = editorTarget();
        return t != nullptr && t->interestedInDrag (forEditor (d));
    }
    void dragEnter (const kf::ui::DragItem& d) override { if (auto* t = editorTarget()) t->dragEnter (forEditor (d)); }
    void dragMove (const kf::ui::DragItem& d) override { if (auto* t = editorTarget()) t->dragMove (forEditor (d)); }
    void dragExit (const kf::ui::DragItem& d) override { if (auto* t = editorTarget()) t->dragExit (forEditor (d)); }
    void dropped (const kf::ui::DragItem& d) override { if (auto* t = editorTarget()) t->dropped (forEditor (d)); }

    Device* device() { return c.project.device (id); }

    bool inAWindow() const
    {
        return kf::ui::Window::holding (*this) != nullptr;
    }

    void dropEditor()
    {
        if (editor)
        {
            editor->removeWatcher (this);
            editor->closing();   // the plug-in told while its window's still in the rack (0186)
        }
        if (editor) clip.remove (*editor);
        editor.reset();
        editorFor = nullptr;
        natural = {};
        ownSize = false;
        fittedBox = {};
        askedScale = 1.0f;
    }

    void update()
    {
        auto* d = device();
        if (! d) return;
        power.setToggleState (d->active, false);
        bypass.setToggleState (d->bypassed, false);
        {
            // Pitch tools and utilities have no Random (0104): all their controls are volume or pitch.
            const auto why = c.whyNoRandom (id);
            // A device with no controls at all (the Clip Launcher, 0152) has nothing to set by chance either.
            auto* inst = c.engine.deviceInstance (id);
            const bool noControls = inst != nullptr && inst->getParameters().empty();
            random.setEnabled (d->active && inst != nullptr && why.isEmpty() && ! noControls);
            const kf::String tip = noControls ? "No Random here: " + kf::String (d->plugin.name) + " has no controls to set by chance."
                             : why.isEmpty() ? "Set its controls by chance, for a new sound. Volume, tuning and pitch are left as they are. "
                                               "One undo step; click again for another."
                                             : "No Random here: " + kf::String (d->plugin.name) + " is " + why + ", whose controls are all volume, tuning or pitch.";
            if (random.getTooltip() != theme::wrapTip (tip)) random.setTip (tip);
            random.setTitle ("Random Settings");
        }
        match.setToggleState (d->matchLoudness, false);
        // Effects only; the Container has its own, for everything in it.
        const bool matchShown = match.isVisible();
        match.setVisible (d->role == DeviceRole::AudioFx && d->plugin.identifier != "container");
        if (match.isVisible() != matchShown) resized();
        // Plug-ins only: Kalibre's own devices aren't in the browser's list (0138).
        const bool cameraShown = camera.isVisible();
        camera.setVisible (d->plugin.format != "Kalibre");
        camera.setEnabled (d->active && c.engine.deviceInstance (id) != nullptr);
        if (camera.isVisible() != cameraShown) resized();
        // Window Off (0142): plug-ins only, as the camera.
        const bool eyeShown = windowOff.isVisible();
        windowOff.setVisible (d->plugin.format != "Kalibre");
        windowOff.setToggleState (d->windowOff, false);
        const kf::String eyeTip = d->windowOff ? "Its window is off, to save memory and the processor's time: it still plays. Click to show it again."
                                           : "Turn its window off, to save memory and the processor's time: it still plays, with its settings. Click again to see it.";
        if (windowOff.getTooltip() != theme::wrapTip (eyeTip)) windowOff.setTip (eyeTip);
        if (windowOff.isVisible() != eyeShown) resized();
        ab.setButtonText (d->onB ? "Set B" : "Set A");
        ab.setTitle (d->onB ? "Settings B" : "Settings A");
        const bool floating = rack.isFloating (id);
        window.setToggleState (floating, false);
        window.setTip (floating ? "Put its window back here, in the rack." : "Move its window out of the rack, into a window of its own.");
        auto* inst = c.engine.deviceInstance (id);
        window.setEnabled (! d->windowOff);
        // Moved out to its own window, not loaded, or its window off (0142): nothing here.
        if (! d->active || ! inst || floating || (d->windowOff && d->plugin.format != "Kalibre")) { if (editor) { dropEditor(); rack.relayout(); } return; }
        // Not opened until the panel is in the window: on the Mac a plug-in given a
        // view with no window to measure set it to an impossible size, and AppKit
        // stopped Kalibre (HeartCore, a new panel opening its plug-in in its constructor).
        // In a window (Kalibre's own, or JUCE's carrying it), or at least in the rack's (told
        // by parentHierarchyChanged when that changes).
        if (! inAWindow() && (DeviceRack::pluginsNeedAWindow || parent() == nullptr)) return;
        if (! editor || editorFor != inst)
        {
            dropEditor();
            editorFor = inst;
            editor.reset (editors::open (*inst));
            if (auto* own = dynamic_cast<PluginViewEditor*> (editor.get())) own->pluginView().shownToFit = true;
            clip.add (*editor);   // shrunk and cut by the clip, a plug-in's own window too (0199 layer 7, piece 6)
            natural = editor->getBounds().withZeroOrigin();   // the device's window says; some (Kontakt 8) only once it's in this one (UAT 22 December)
            fittedBox = {};
            editor->addWatcher (this);
            rack.relayout();
        }
    }

    void tickMatch()
    {
        auto* d = device();
        if (! d || ! d->matchLoudness) return;
        const float db = c.engine.matchingDb (id);
        match.setTip ("Match Loudness: keeping what comes out as loud as what goes in (short-term, LUFS-S): "
                      + kf::String (db >= 0 ? "+" : "") + kf::String (db, 1) + " dB now.");
    }

    // The width this panel takes at a height: the plug-in as shown, fitted.
    // The buttons along the top, and the device's name beside them: a panel
    // is at least that wide (the UAT: X/Y Morph's name was "...", one switched
    // off had none, 0133).
    int headerNeeds()
    {
        int w = theme::px (12) + presets.idealWidth (theme::smallControl) + 3 + ab.idealWidth (theme::smallControl) + 6
              + (match.isVisible() ? match.idealWidth (theme::smallControl) + 3 : 0)
              + (camera.isVisible() ? theme::px (30) + 3 : 0)
              + (windowOff.isVisible() ? theme::px (30) + 3 : 0)
              + theme::px (30) * 3 + 3 * 4 + random.idealWidth (theme::smallControl) + theme::px (26);
        const auto* d = device();
        if (d) w += theme::px (14) + kf::roundToInt (kf::draw::textWidth (kf::String (d->plugin.name), theme::drawFont (theme::bodyPoints, true))) + 2;
        return w;
    }

    int widthFor (int height)
    {
        const int least = kf::largest (theme::px (330), headerNeeds());
        // In a window of its own: as wide as it was, so the buttons along the top stay
        // where they were and the window button is still under the pointer to bring it
        // back (the UAT: the second click landed on Random, 3 December).
        if (floatingWidth > 0 && rack.isFloating (id)) return kf::largest (least, floatingWidth);
        if (! editor || natural.isEmpty()) return least;
        return kf::largest (least, fitInto (boxFor (height)).shownWidth() + 4);
    }

    // The room a plug-in has in a panel this tall: the zone's height under the
    // header, and the rack's width, so a single wide one fits too.
    kf::draw::IntRect boxFor (int height) const
    {
        return { 0, 0, kf::largest (1, rack.fitWidth() - 4), kf::largest (1, height - theme::px (30) - 4) };
    }

    // A plug-in's window fitted into a box, its shape kept (decision 0058): one
    // that can be resized is asked to take the box's size, drawn by itself, so
    // it stays sharp; whatever's still too big, or can't be resized, is shown
    // smaller, the same both ways. Never stretched, and never shown bigger
    // than it is (a picture made bigger blurs).
    struct Fit
    {
        kf::draw::IntRect editor;   // the size the plug-in's window is, in its own units
        float scale = 1.0f;      // and how much it's shown at
        int shownWidth() const { return kf::roundToInt ((float) editor.getWidth() * scale); }
        int shownHeight() const { return kf::roundToInt ((float) editor.getHeight() * scale); }
    };

    // Asked to be smaller, some keep their width and go only shorter: HALion 7, HALion Sonic and
    // Groove Agent SE had their tops and bottoms cut off (every plug-in opened, UAT 22 December).
    static bool cutsShort (kf::draw::IntRect asked, kf::draw::IntRect took)
    {
        return (double) took.getWidth() * asked.getHeight() > 1.1 * (double) took.getHeight() * asked.getWidth();
    }
    // And some say they take any size and show only a corner of themselves in it. Nothing they
    // say tells them from one that draws itself smaller, so they're known by name.
    static bool cropsWhenSmall (const Device* d)
    {
        if (d == nullptr) return false;
        for (const char* n : { "TBTECH Cenozoix Compressor", "TBTECH Trinity Shaper", "DS Thorn", "DS Tantra 2", "HALion 7",
                               "HALion Sonic", "Groove Agent SE", "VocAlign 6 Standard VST" })
            if (d->plugin.name == n) return true;
        return false;
    }

    Fit fitInto (kf::draw::IntRect box)
    {
        if (! editor || natural.isEmpty() || box.isEmpty()) return {};
        if (box == fittedBox) return fitted;
        auto size = natural;
        laying = true;
        // Kalibre's own lay themselves out at any shape: as wide as they are (no wider than
        // the rack beside its + Add), as tall as they are or as the panel is, so a short
        // zone doesn't shrink their words to nothing (found in the UAT; 0058 amended).
        // Others keep their shape.
        const auto* d = device();
        const bool ours = d != nullptr && d->plugin.format == "Kalibre";
        if (editor->isResizable() && ! ownSize)
        {
            const float s = kf::smallest ((float) box.getWidth() / (float) natural.getWidth(), (float) box.getHeight() / (float) natural.getHeight());
            kf::draw::IntRect want (0, 0, kf::largest (1, kf::roundToInt ((float) natural.getWidth() * s)), kf::largest (1, kf::roundToInt ((float) natural.getHeight() * s)));
            if (ours) want = { 0, 0, kf::smallest (natural.getWidth(), box.getWidth() - rack.sideWidth()), kf::smallest (box.getHeight(), natural.getHeight()) };
            // The family's ReaImGui tools scroll what they show: the panel's whole
            // height, and their usual width (the UAT: Good Idea a 400 x 300 box,
            // New Idea and Insert out of reach, 0133).
            if (ours && d->plugin.identifier.rfind ("tool:", 0) == 0)
                want = { 0, 0, kf::smallest (kf::largest (natural.getWidth(), 860), box.getWidth() - rack.sideWidth()), box.getHeight() };
            const auto asked = want;
            editors::checkSize (*editor, want);
            // One that only goes shorter, or cuts off what it shows, is shown whole, smaller.
            if (! ours && (cutsShort (asked, want) || cropsWhenSmall (d))) want = natural;
            editor->setBounds (want);
            size = editor->getBounds().withZeroOrigin();   // what it took: some keep to sizes of their own
        }
        else if (editor->getBounds().withZeroOrigin() != natural)
        {
            editor->setBounds (natural);
            // One that can't be resized and says another size: that's its size (UAT 22 December).
            if (! editor->isResizable() && ! editor->getBounds().isEmpty()) size = natural = editor->getBounds().withZeroOrigin();
        }
       #if KF_WINDOWS
        // Windows can't shrink another program's window as the Mac does (0129): a VST3 that
        // can draw itself smaller is asked to, as Windows hosts do; one that can't is clipped.
        if (! ours && isVst3())
        {
            const float s = kf::smallest (1.0f, (float) box.getWidth() / (float) natural.getWidth(), (float) box.getHeight() / (float) natural.getHeight());
            if (std::abs (s - askedScale) > 0.01f)
            {
                askedScale = s;
                editor->setScaleFactor (s);
            }
            size = editor->getBounds().withZeroOrigin();
        }
       #endif
        laying = false;
        editor->setTopLeftPosition (0, 0);
        if (size.isEmpty()) size = natural;
        fitted = { size, kf::smallest (1.0f, (float) box.getWidth() / (float) size.getWidth(), (float) box.getHeight() / (float) size.getHeight()) };
       #if KF_LINUX
        // On Linux a plug-in's own window is an X window, which nothing can scale (0139):
        // shown at its size, the part that fits (its window cuts it to the panel, an X shape).
        // Asking a VST3 to draw smaller, as on Windows, sent one shrinking towards nothing.
        if (! ours) fitted.scale = 1.0f;
       #endif
        fittedBox = box;
        return fitted;
    }

    // Where the plug-in's window is drawn: centred in the panel, and only the
    // part inside the rack's view. The clip cuts it there, a plug-in's own
    // window too (its window cuts and shrinks that, kf::ui::Hosted::cutTo); a
    // plug-in apart's helper is told the same (0192, layer 3).
    void placeEditor()
    {
        if (! editor || natural.isEmpty()) { clip.setVisible (false); return; }
        const kf::draw::IntPoint at (body.getX() + (body.getWidth() - fitted.shownWidth()) / 2,
                             body.getY() + (body.getHeight() - fitted.shownHeight()) / 2);
        const auto shown = body.getIntersection (rack.shownArea (*this));
        clip.setVisible (! shown.isEmpty());
        uikf::place (clip, shown);
        const auto off = at - shown.getPosition();
        editor->setTransform (kf::draw::Transform::scaled (fitted.scale).translated ((float) off.x, (float) off.y));
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        auto* d = device();
        g.setColour (theme::sunken);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        auto header = getLocalBounds().removeFromTop (theme::px (30)).reduced (theme::px (8), 0);
        header.setRight (presets.getX() - theme::px (6));
        g.setColour (d && d->active ? theme::text : theme::textSecondary);
        g.setFont (theme::font (theme::bodyPoints, true));
        if (d)
        {
            const char* roles[] { "MIDI effect", "Instrument", "Effect" };
            g.drawFittedText (kf::String (d->plugin.name), header.removeFromTop (header.getHeight() * 3 / 5), kf::draw::bottomLeft, 1);
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            kf::String sub = kf::String (roles[(int) d->role]) + " " + ui::u8 ("\xc2\xb7") + " " + kf::String (d->plugin.format);
            if (editor && fitted.scale < 0.995f) sub << " " << ui::u8 ("\xc2\xb7") << " " << kf::roundToInt (fitted.scale * 100.0f) << "% to fit";
            // Too small to use (a JSFX drawn at its own size, 0133): where to see it whole.
            if (editor && fitted.scale < 0.6f) sub << " " << ui::u8 ("\xc2\xb7") << " " << ui::u8 ("\xe2\xa7\x89") << " shows it bigger";
            if (const auto* from = c.project.track (d->sidechainFrom)) sub << " " << ui::u8 ("\xc2\xb7") << " sidechain: " << kf::String (from->name);
            g.drawFittedText (sub, header, kf::draw::topLeft, 1);
            const auto body = getLocalBounds().withTrimmedTop (theme::px (30)).reduced (12);
            if (! d->active)
            {
                g.setColour (theme::textSecondary);
                g.setFont (theme::font());
                g.drawFittedText ("Off: unloaded, settings kept. Switch it on to load it again.", body, kf::draw::centred, 4);
            }
            else if (! c.engine.deviceInstance (id))
            {
                g.setColour (theme::warnText);
                g.setFont (theme::font());
                g.drawFittedText ("This plug-in isn't installed, or didn't load. Its settings are kept.", body, kf::draw::centred, 4);
            }
            else if (d->windowOff && d->plugin.format != "Kalibre")
            {
                g.setColour (theme::textSecondary);
                g.setFont (theme::font());
                g.drawFittedText ("Window off, to save memory: it still plays. Click the eye above to see it.", body, kf::draw::centred, 4);
            }
            else if (rack.isFloating (id))
            {
                g.setColour (theme::textSecondary);
                g.setFont (theme::font());
                g.drawFittedText ("In a window of its own. Close that window, or click the window button above, to bring it back.", body, kf::draw::centred, 4);
            }
        }
    }

    void resized() override
    {
        auto header = getLocalBounds().removeFromTop (theme::px (30)).reduced (theme::px (6), theme::px (4));
        menu.setBounds (header.removeFromRight (theme::px (26)));
        header.removeFromRight (3);
        bypass.setBounds (header.removeFromRight (theme::px (30)));
        header.removeFromRight (3);
        random.setBounds (header.removeFromRight (random.idealWidth (theme::smallControl)));
        header.removeFromRight (3);
        power.setBounds (header.removeFromRight (theme::px (30)));
        header.removeFromRight (3);
        window.setBounds (header.removeFromRight (theme::px (30)));
        if (camera.isVisible()) { header.removeFromRight (3); camera.setBounds (header.removeFromRight (theme::px (30))); }
        if (windowOff.isVisible()) { header.removeFromRight (3); windowOff.setBounds (header.removeFromRight (theme::px (30))); }
        header.removeFromRight (6);
        if (match.isVisible()) { match.setBounds (header.removeFromRight (match.idealWidth (theme::smallControl))); header.removeFromRight (3); }
        ab.setBounds (header.removeFromRight (ab.idealWidth (theme::smallControl)));
        header.removeFromRight (3);
        presets.setBounds (header.removeFromRight (presets.idealWidth (theme::smallControl)));

        body = getLocalBounds().withTrimmedTop (theme::px (30)).reduced (2);
        if (! editor || natural.isEmpty()) { clip.setVisible (false); return; }
        fitInto (boxFor (getHeight()));
        placeEditor();
        repaint();
        // A plug-in that took another size than expected needs another width.
        if (widthFor (getHeight()) != getWidth()) rack.relayout();
    }

    // Presets (decision 0039): saved ones, then the plug-in's own programs.
    void presetMenu()
    {
        auto* d = device();
        if (! d) return;
        auto* inst = c.engine.deviceInstance (id);
        kf::ui::Menu m;
        m.addItem (ui::u8 ("Save Preset\xe2\x80\xa6"), inst != nullptr, false, [this]
        {
            kf::ui::Question w ("Save a Preset", "A name for the plug-in's settings as they are now.");
            w.addText ("name", "My Preset");
            w.addButton ("Save", 1, kf::ui::Question::Key::returnKey);
            w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
            uikf::ask (w, [this] (int ok, const kf::ui::Question& asked)
            {
                if (ok == 1 && asked.text ("name").trim().isNotEmpty()) c.savePreset (id, asked.text ("name").trim());
            });
        });
        m.addSeparator();
        const auto files = c.presetsFor (d->plugin);
        if (files.empty()) m.addSectionHeader ("No Saved Presets Yet");
        else m.addSectionHeader ("Saved Presets");
        for (auto& f : files)
            m.addItem (f.getFileNameWithoutExtension(), inst != nullptr, false, [this, f] { c.loadPreset (id, f); });
        if (inst && inst->getNumPrograms() > 1)
        {
            kf::ui::Menu programs;
            for (int i = 0; i < inst->getNumPrograms() && i < 512; ++i)
            {
                const auto name = inst->getProgramName (i);
                programs.addItem (name.isEmpty() ? "Program " + kf::String (i + 1) : name, true, inst->getCurrentProgram() == i, [this, i] { c.loadProgram (id, i); });
            }
            m.addSubMenu (d->plugin.format == "Kalibre" ? "Factory Presets" : "The Plug-in's Own", programs);
        }
        m.addSeparator();
        m.addItem (d->onB ? "Copy B to A" : "Copy A to B", inst != nullptr, false, [this] { c.copyToOther (id); });
        uikf::show (m, &presets);
    }

    void showMenu()
    {
        auto* d = device();
        if (! d) return;
        Track* owner = nullptr;
        c.project.device (id, &owner);
        kf::ui::Menu m;
        const int index = owner ? (int) (std::find_if (owner->devices.begin(), owner->devices.end(), [this] (const Device& x) { return x.id == id; }) - owner->devices.begin()) : 0;
        m.addItem ("Move Left", index > 0, false, [this, index] { c.apply ("Move Plug-in", [this, index] (Project& p) { edit::moveDevice (p, id, index - 1); }); });
        m.addItem ("Move Right", owner && index + 1 < (int) owner->devices.size(), false, [this, index] { c.apply ("Move Plug-in", [this, index] (Project& p) { edit::moveDevice (p, id, index + 1); }); });
        m.addSeparator();
        // Sidechain (decision 0031): only for plug-ins with a second input.
        if (c.engine.sidechainChannels (id) > 0 && owner)
        {
            kf::ui::Menu sc;
            sc.addItem ("None", true, d->sidechainFrom == 0, [this] { c.apply ("Sidechain", [this] (Project& p) { if (auto* x = p.device (id)) x->sidechainFrom = 0; }); });
            for (auto& t : c.project.tracks)
                if (t.id != owner->id)
                    sc.addItem (kf::String (t.name), edit::canRoute (c.project, t.id, owner->id), d->sidechainFrom == t.id, [this, tid = t.id]
                    {
                        c.apply ("Sidechain", [this, tid] (Project& p) { if (auto* x = p.device (id)) x->sidechainFrom = tid; });
                    });
            m.addSubMenu ("Sidechain From", sc);
            m.addSeparator();
        }
        // An instrument's further outputs, as tracks of their own (decision 0040).
        if (d->role == DeviceRole::Instrument && owner)
            if (auto* inst = c.engine.deviceInstance (id); inst && inst->getTotalNumOutputChannels() > 2)
            {
                const int pairs = inst->getTotalNumOutputChannels() / 2;
                int made = 0;
                for (auto& t : c.project.tracks) if (t.sourceDevice == id) ++made;
                m.addItem ("Its Other Outputs as Tracks (" + kf::String (pairs - 1) + ")", made == 0, false, [this, pairs, ownerId = owner->id]
                {
                    const kf::String name (device()->plugin.name);
                    c.apply ("Instrument Outputs", [this, pairs, ownerId, name] (Project& p)
                    {
                        Id after = ownerId;
                        const auto* o = p.track (ownerId);
                        const Id parent = o ? o->parent : 0;
                        for (int k = 1; k < pairs; ++k)
                        {
                            const Id t = edit::addTrack (p, TrackKind::Track, (name + " " + kf::String (k * 2 + 1) + "-" + kf::String (k * 2 + 2)).toStdString(), after, parent);
                            if (auto* tr = p.track (t)) { tr->sourceDevice = id; tr->sourcePair = k; if (o) tr->colour = o->colour; }
                            after = t;
                        }
                    });
                    c.say ("Each of the instrument's outputs now has a track: mix and process them separately.", false, true);
                });
                m.addSeparator();
            }
        // Midular and MIDI Production Center take a phrase from a MIDI clip (decision 0093).
        if (d->plugin.identifier == "jsfx:midular" || d->plugin.identifier == "jsfx:midi-production-center")
        {
            m.addItem ("Load the Chosen MIDI Clip", [this] { c.loadChosenClipsInto (id); });
            m.addSeparator();
        }
        m.addItem ("Automate the Last Touched Control", c.lastTouched.device == id, false, [this] { c.automateLastTouched(); });
        kf::ui::Menu mods;
        const char* kinds[] { "LFO", "ADSR", "ADR", "Envelope Follower", "Wavetable" };
        for (int k = 0; k < 5; ++k) mods.addItem (kinds[k], c.lastTouched.device == id, false, [this, k] { c.modulateLastTouched ((ModKind) k); });
        m.addSubMenu ("Modulate the Last Touched Control", mods);
        m.addSeparator();
        m.addItem (d->active ? "Deactivate (Unload)" : "Activate", [this] { c.setDeviceActive (id, ! device()->active); });
        // A Clip Launcher track's launcher is the track itself: it stays (0152).
        const bool fixed = owner && edit::isFixed (*owner, *d);
        m.addItem ("Remove", ! fixed, false, [this] { c.apply ("Remove Plug-in", [this] (Project& p) { edit::removeDevice (p, id); }); });
        uikf::show (m, &menu);
    }

    Controller& c;
    Id id;
    int floatingWidth = 0;   // its width when its device went into a window of its own (kept meanwhile)
    theme::HouseButton power { ui::u8 ("\xe2\x8f\xbb"), "Switch the plug-in off (unloaded, settings kept) or on." };
    theme::HouseButton bypass { "B", "Bypass: let the sound through untouched, still loaded." };
    theme::HouseButton random { "Random", "Set its controls by chance, for a new sound. Volume, tuning and pitch are left as they are. "
                                          "One undo step; click again for another." };
    theme::HouseButton menu { ui::u8 ("\xe2\x80\xa6"), "Move, remove, automate or modulate." };
    theme::HouseButton ab { "Set A", "Compare two settings: click to switch between A and B. Copy one to the other in Presets." };
    theme::HouseButton presets { "Presets", "Save the settings as a preset, or load one." };
    theme::HouseButton window { ui::u8 ("\xe2\xa7\x89"), "Move its window out of the rack, into a window of its own.", true };
    CameraButton camera;
    EyeButton windowOff;
    theme::HouseButton match { "Match", "Match Loudness: keep what comes out as loud as what goes in, by short-term loudness (LUFS-S, K-weighted).", true };
    uikf::Children jucePart { *this };
    DeviceRack& rack;
    kf::ui::View clip;   // the part of the panel the device's window shows in; the window in it, shrunk
    editors::Owned editor;
    DeviceInstance* editorFor = nullptr;   // the device whose window it shows
    kf::draw::IntRect natural;   // the size the plug-in's window asks for
    kf::draw::IntRect body;      // where it's shown, under the header
    kf::draw::IntRect fittedBox;
    Fit fitted;
    bool ownSize = false;     // it chose a size itself: kept, only shown smaller
    float askedScale = 1.0f;  // on Windows, how much smaller a VST3 was asked to draw itself (0129)
    bool isVst3() const
    {
        return editor && editorFor != nullptr && editorFor->getPluginDescription().pluginFormatName == "VST3";
    }
    bool laying = false;

    // The plug-in resized its own window (a bigger view, a panel opened, its
    // corner dragged): that's its size now, shown smaller if it must be.
    void viewMovedOrResized (kf::ui::View& v, bool, bool wasResized) override
    {
        if (laying || ! wasResized || &v != editor.get()) return;
        natural = editor->getBounds().withZeroOrigin();
        // Asked to draw itself smaller (Windows): its own size is this at full size.
        if (askedScale < 0.999f)
            natural = natural.withSize (kf::roundToInt ((float) natural.getWidth() / askedScale), kf::roundToInt ((float) natural.getHeight() / askedScale));
        ownSize = true;
        fittedBox = {};
        rack.relayout();
    }
};

//==============================================================================
// A modulator's shape, drawn; a wavetable's is drawn on with the mouse (0149).
class ShapeView : public kf::ui::View   // Kalibre's own view (0197)
{
public:
    std::function<void (Pen&, kf::draw::Rect)> draw;
    // Each point the mouse reaches: across the cycle (0-1), up and down (-1..1);
    // `down` on the press, `straight` with Shift held (a line from the press).
    std::function<bool (double across, double value, bool down, bool straight)> drawAt;
    std::function<void()> finished;

    void paint (kf::draw::Canvas& canvas) override { Pen g (canvas); if (draw) draw (g, uikf::area (*this).toFloat()); }
    void mouseDown (const kf::ui::Mouse& e) override { pressed = send (e, true); }
    void mouseDrag (const kf::ui::Mouse& e) override { if (pressed) send (e, false); }
    void mouseUp (const kf::ui::Mouse&) override { if (pressed && finished) finished(); pressed = false; }

    // Where the line sits in the picture: its middle, 0.42 of the height either way.
    static float yFor (kf::draw::Rect r, double v) { return r.getCentreY() - (float) v * r.getHeight() * 0.42f; }

private:
    bool pressed = false;
    bool send (const kf::ui::Mouse& e, bool down)
    {
        const auto r = uikf::area (*this).toFloat();
        if (! drawAt || r.isEmpty()) return false;
        const double across = kf::limit (0.0, 1.0, (double) (e.x() - r.getX()) / r.getWidth());
        const double value = kf::limit (-1.0, 1.0, (double) (r.getCentreY() - e.y()) / (r.getHeight() * 0.42));
        return drawAt (across, value, down, e.mods.isShiftDown());
    }
};

//==============================================================================
class ModulatorPanel : public kf::ui::View   // Kalibre's own view (0197); its knobs and buttons JUCE's until layer 4
{
public:
    ModulatorPanel (Controller& ctrl, Id track, Id mod) : c (ctrl), trackId (track), id (mod)
    {
        auto knob = [this] (theme::Slider& s, const kf::String& name, double lo, double hi, double step)
        {
            s.setSliderStyle (theme::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (theme::Slider::TextBoxBelow, false, theme::px (48), theme::px (14));
            s.setRange (lo, hi, step);
            s.setTitle (name);
            s.setTooltip (name);
            s.onDragStart = [this] { before = c.project; };
            s.onValueChange = [this] { push(); };
            s.onDragEnd = [this] { if (! (before == c.project)) c.history.push (before, "Modulator"); };
            jucePart.add (s);
        };
        knob (a, "Rate or attack", 0.0, 1.0, 0.001);
        knob (b, "Decay or release", 0.0, 1.0, 0.001);
        knob (s3, "Sustain or gain", 0.0, 1.0, 0.001);
        knob (amount, "Amount", -1.0, 1.0, 0.01);
        for (auto* b : { &kind, &power, &targetsButton, &print, &shape, &remove }) jucePart.add (*b);
        add (shapeView);
        shapeView.describe (kf::ui::Role::none, "Shape Picture");
        shapeView.draw = [this] (Pen& g, kf::draw::Rect r) { drawShape (g, r); };
        shapeView.drawAt = [this] (double across, double value, bool down, bool straight) { return drawAt (across, value, down, straight); };
        shapeView.finished = [this]
        {
            if (! (before == c.project)) c.history.push (before, "Draw the Shape");
            c.refresh();
        };
        kind.setTitle ("Kind");
        kind.onClick = [this] { kindMenu(); };
        power.setTitle ("Modulator On");
        power.onClick = [this] { if (auto* m = this->mod()) c.setModulatorOn (trackId, id, ! m->on); };
        targetsButton.setTitle ("Targets");
        targetsButton.onClick = [this] { targetsMenu(); };
        print.setTitle ("Print to Automation");
        print.onClick = [this] { c.printModulator (trackId, id); };
        remove.setTitle ("Remove");
        remove.onClick = [this]
        {
            c.apply ("Remove Modulator", [this] (Project& p)
            {
                if (auto* t = p.track (trackId))
                    t->modulators.erase (std::remove_if (t->modulators.begin(), t->modulators.end(), [this] (const Modulator& m) { return m.id == id; }), t->modulators.end());
            });
        };
        shape.onClick = [this] { shapeMenu(); };
        pull();
    }

    Modulator* mod()
    {
        if (auto* t = c.project.track (trackId))
            for (auto& m : t->modulators) if (m.id == id) return &m;
        return nullptr;
    }

    void pull()
    {
        auto* m = mod();
        if (! m) return;
        switch (m->kind)
        {
            case ModKind::Lfo:
            case ModKind::Wavetable:
                a.setValue (m->sync ? kf::map (std::log2 (m->syncBeats), -3.0, 4.0, 0.0, 1.0) : kf::map (std::log2 (m->rateHz), -4.0, 5.0, 0.0, 1.0), kf::ui::Slider::Notify::none);
                b.setValue (m->phase, kf::ui::Slider::Notify::none);
                s3.setValue (m->bipolar ? 1.0 : 0.0, kf::ui::Slider::Notify::none);
                break;
            case ModKind::Adsr:
            case ModKind::Adr:
                a.setValue (std::sqrt (m->attack / 2.0), kf::ui::Slider::Notify::none);
                b.setValue (std::sqrt (m->decay / 4.0), kf::ui::Slider::Notify::none);
                s3.setValue (m->sustain, kf::ui::Slider::Notify::none);
                break;
            case ModKind::EnvelopeFollower:
                a.setValue (std::sqrt (m->followAttack / 0.5), kf::ui::Slider::Notify::none);
                b.setValue (std::sqrt (m->followRelease / 2.0), kf::ui::Slider::Notify::none);
                s3.setValue (m->followGain / 4.0, kf::ui::Slider::Notify::none);
                break;
        }
        if (! m->targets.empty()) amount.setValue (m->targets.front().amount, kf::ui::Slider::Notify::none);
        kind.setButtonText (kf::String (m->name) + ui::u8 (" \xe2\x96\xbe"));
        power.setToggleState (m->on, false);
        targetsButton.setButtonText (targetsText (*m));
        print.setEnabled (modulation::printable (m->kind));
        static const char* shapes[] { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random" };
        shape.setButtonText (m->kind == ModKind::Lfo ? kf::String (shapes[(int) m->shape])
                           : m->kind == ModKind::Wavetable ? kf::String ("Table") : kf::String ("Source"));
        shape.setVisible (m->kind == ModKind::Lfo || m->kind == ModKind::Wavetable || m->kind == ModKind::EnvelopeFollower);
        // Each knob named for what it is on this kind, over it (the UAT: four
        // numbers, their names only in tooltips, 0133).
        const bool cycle = m->kind == ModKind::Lfo || m->kind == ModKind::Wavetable;
        const bool follow = m->kind == ModKind::EnvelopeFollower;
        const kf::String names[] { cycle ? "Rate" : "Attack", cycle ? "Phase" : follow ? "Release" : "Decay",
                               cycle ? "Both Ways" : follow ? "Gain" : "Sustain", "Amount" };
        theme::Slider* knobs[] { &a, &b, &s3, &amount };
        for (int i = 0; i < 4; ++i) { knobs[i]->setTitle (names[i]); knobs[i]->setTooltip (names[i]); }
        const bool drawn = m->kind == ModKind::Wavetable;
        shapeView.setMouseCursor (drawn ? kf::ui::Cursor::Kind::crosshair : kf::ui::Cursor::Kind::normal);
        shapeView.setTooltip (drawn ? "Drag across the shape to draw it. Shift-drag for a straight line." : kf::String());
        // The shape is drawn from the modulator: drawn again when it changes.
        repaint();
        shapeView.repaint();
    }

    void push()
    {
        auto* m = mod();
        if (! m) return;
        switch (m->kind)
        {
            case ModKind::Lfo:
            case ModKind::Wavetable:
                if (m->sync) m->syncBeats = std::pow (2.0, std::round (kf::map (a.getValue(), -3.0, 4.0)));
                else m->rateHz = std::pow (2.0, kf::map (a.getValue(), -4.0, 5.0));
                m->phase = b.getValue();
                m->bipolar = s3.getValue() > 0.5;
                break;
            case ModKind::Adsr:
            case ModKind::Adr:
                m->attack = kf::largest (0.001, a.getValue() * a.getValue() * 2.0);
                m->decay = kf::largest (0.001, b.getValue() * b.getValue() * 4.0);
                m->sustain = s3.getValue();
                break;
            case ModKind::EnvelopeFollower:
                m->followAttack = kf::largest (0.001, a.getValue() * a.getValue() * 0.5);
                m->followRelease = kf::largest (0.001, b.getValue() * b.getValue() * 2.0);
                m->followGain = s3.getValue() * 4.0;
                break;
        }
        for (auto& t : m->targets) t.amount = amount.getValue();
        c.refresh();
        repaint();
        shapeView.repaint();
    }

    // What it moves, each named with its plug-in: "Synth: Cutoff, Synth: Resonance".
    kf::String targetsText (const Modulator& m) const
    {
        if (m.targets.empty()) return "Choose What It Moves";
        kf::String out;
        for (auto& t : m.targets)
        {
            const auto* d = c.project.device (t.device);
            out << (out.isEmpty() ? ui::u8 ("\xe2\x86\x92 ") : kf::String (", "))
                << (d ? kf::String (d->plugin.name) + ": " : kf::String()) << kf::String (t.paramName);
        }
        return out;
    }

    // LFO, envelopes, follower, wavetable: its kind changed, its targets kept (0148).
    void kindMenu()
    {
        auto* m = mod();
        if (! m) return;
        kf::ui::Menu menu;
        for (int k = 0; k < 5; ++k)
            menu.addItem (Controller::modulatorKindName ((ModKind) k), true, (int) m->kind == k,
                          [this, k] { c.setModulatorKind (trackId, id, (ModKind) k); });
        menu.addItem ("Random Shape", [this] { c.randomShape (trackId, id); shapeView.repaint(); });
        menu.addSeparator();
        menu.addItem ("On", true, m->on, [this, on = m->on] { c.setModulatorOn (trackId, id, ! on); });
        menu.addItem ("Print to Automation", modulation::printable (m->kind), false, [this] { c.printModulator (trackId, id); });
        menu.addItem ("Remove", [this] { remove.triggerClick(); });
        uikf::show (menu, &kind);
    }

    // What it moves: the last touched control, any control of the track's plug-ins, and those to let go of.
    void targetsMenu()
    {
        auto* m = mod();
        if (! m) return;
        kf::ui::Menu menu;
        const auto lt = c.lastTouched;
        const bool canTouch = lt.valid() && lt.isPlugin() && c.engine.deviceInstance (lt.device) != nullptr;
        menu.addItem ("Add the Last Touched Control" + (canTouch ? " (" + lt.name + ")" : kf::String()), canTouch, false,
                      [this, lt] { c.addModulatorTarget (trackId, id, lt.device, lt.param, lt.name); });
        if (auto* t = c.project.track (trackId))
        {
            bool any = false;
            for (auto& d : t->devices)
            {
                auto* inst = c.engine.deviceInstance (d.id);
                if (! inst) continue;
                kf::ui::Menu params;
                const auto& ps = inst->getParameters();
                for (int i = 0; i < (int) ps.size(); ++i)
                {
                    const kf::String name = ps[(size_t) i]->getName (64);
                    if (name.isEmpty()) continue;
                    bool already = false;
                    for (auto& x : m->targets) already = already || (x.device == d.id && x.param == i);
                    params.addItem (name, ! already, already, [this, dev = d.id, i, name] { c.addModulatorTarget (trackId, id, dev, i, name); });
                }
                if (params.getNumItems() == 0) continue;
                if (! any) menu.addSectionHeader ("Add a Control");
                any = true;
                menu.addSubMenu (kf::String (d.plugin.name), params);
            }
            if (! any) menu.addItem ("No plug-ins on this track yet", false, false, nullptr);
        }
        if (! m->targets.empty())
        {
            menu.addSectionHeader ("Stop Moving");
            for (size_t i = 0; i < m->targets.size(); ++i)
            {
                const auto* d = c.project.device (m->targets[i].device);
                menu.addItem ((d ? kf::String (d->plugin.name) + ": " : kf::String()) + kf::String (m->targets[i].paramName),
                              [this, i] { c.removeModulatorTarget (trackId, id, i); });
            }
        }
        uikf::show (menu, &targetsButton);
    }

    void shapeMenu()
    {
        auto* m = mod();
        if (! m) return;
        kf::ui::Menu menu;
        if (m->kind == ModKind::Lfo)
        {
            const char* shapes[] { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random (Sample and Hold)" };
            for (int i = 0; i < 6; ++i)
                menu.addItem (shapes[i], true, (int) m->shape == i, [this, i] { c.apply ("LFO Shape", [this, i] (Project&) { if (auto* x = mod()) x->shape = (LfoShape) i; }); pull(); });
            menu.addItem ("Sync to the Tempo", true, m->sync, [this] { c.apply ("LFO Sync", [this] (Project&) { if (auto* x = mod()) x->sync = ! x->sync; }); pull(); });
        }
        if (m->kind == ModKind::Wavetable)
        {
            menu.addItem (ui::u8 ("Load a Sample as the Shape\xe2\x80\xa6"), [this]
            {
                chooser.open ({ kf::ui::FilePanel::Kind::open, "Choose a sample", {}, "*.wav;*.aif;*.aiff;*.flac;*.mp3" }, [this] (const kf::ui::FilePanel::Chosen& fc)
                {
                    const auto f = fc.getResult();
                    if (! f.existsAsFile()) return;
                    auto r = audiofile::open (f);
                    if (! r) return;
                    kf::audio::Buffer<float> buf (1, (int) kf::smallest<std::int64_t> (r->lengthInSamples, (std::int64_t) r->sampleRate * 30));
                    audiofile::read (*r, buf, 0, buf.getNumSamples(), 0, true, false);
                    auto table = modulation::tableFromSamples (buf.getReadPointer (0), buf.getNumSamples());
                    c.apply ("Wavetable from Sample", [this, table, f] (Project&) { if (auto* x = mod()) { x->table = table; x->tableFile = f.getFullPathName().toStdString(); } });
                });
            });
            menu.addItem ("Sync to the Tempo", true, m->sync, [this] { c.apply ("Sync", [this] (Project&) { if (auto* x = mod()) x->sync = ! x->sync; }); pull(); });
            menu.addSeparator();
            menu.addItem ("New Random Shape", [this] { c.randomShape (trackId, id); shapeView.repaint(); });
            menu.addItem ("Smooth the Shape", [this] { c.apply ("Smooth the Shape", [this] (Project&) { if (auto* x = mod()) { x->table = modulation::smoothed (modulation::drawable (x->table)); x->tableFile.clear(); } }); shapeView.repaint(); });
            menu.addItem ("Start Again from a Sine", [this]
            {
                c.apply ("Start Again from a Sine", [this] (Project&)
                {
                    if (auto* x = mod())
                    {
                        x->table.assign (256, 0.0f);
                        for (size_t i = 0; i < x->table.size(); ++i) x->table[i] = (float) std::sin (i / 256.0 * kf::twoPi<double>);
                        x->tableFile.clear();
                    }
                });
                shapeView.repaint();
            });
            menu.addItem ("Flat Line", [this] { c.apply ("Flat Line", [this] (Project&) { if (auto* x = mod()) { x->table.assign (256, 0.0f); x->tableFile.clear(); } }); shapeView.repaint(); });
        }
        if (m->kind == ModKind::EnvelopeFollower)
        {
            menu.addItem ("This Track", true, m->sourceTrack == 0, [this] { c.apply ("Follow", [this] (Project&) { if (auto* x = mod()) x->sourceTrack = 0; }); });
            for (auto& t : c.project.tracks)
                if (t.id != trackId)
                    menu.addItem (kf::String (t.name), true, m->sourceTrack == t.id, [this, tid = t.id] { c.apply ("Follow", [this, tid] (Project&) { if (auto* x = mod()) x->sourceTrack = tid; }); });
        }
        uikf::show (menu, &shape);
    }

    // A wavetable's shape drawn with the mouse (0149): each drag one undo step.
    bool drawAt (double across, double value, bool down, bool straight)
    {
        auto* m = mod();
        if (! m || m->kind != ModKind::Wavetable) return false;
        // Where the picture's left edge is in the cycle: it's drawn from the phase.
        const double phase = across + m->phase;
        if (down)
        {
            before = c.project;
            m->table = modulation::drawable (m->table);
            m->tableFile.clear();   // drawn on: no longer the sample's
            pressedTable = m->table;
            pressPhase = lastPhase = phase;
            pressValue = lastValue = value;
        }
        if (straight)
        {
            m->table = pressedTable;
            modulation::drawLine (m->table, pressPhase, pressValue, phase, value);
        }
        else
            modulation::drawLine (m->table, lastPhase, lastValue, phase, value);
        lastPhase = phase;
        lastValue = value;
        c.refresh();
        shapeView.repaint();
        return true;
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.setColour (theme::raised);
        g.fillRoundedRectangle (uikf::area (*this).toFloat(), 6.0f);
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        for (auto* k : { &a, &b, &s3, &amount })
            g.drawText (k->getTitle(), k->getX(), k->getY() - theme::px (14), k->getWidth(), theme::px (14), kf::draw::centred, false);
    }

    // Its shape, drawn under the kind and the targets (0148); a wavetable's
    // at every point of its table, so what's drawn is what's seen (0149).
    void drawShape (Pen& g, kf::draw::Rect pic)
    {
        auto* m = mod();
        if (! m) return;
        g.setColour (theme::sunken);
        g.fillRoundedRectangle (pic, 3.0f);
        kf::draw::Shape p;
        const int steps = m->kind == ModKind::Wavetable ? kf::largest (64, (int) pic.getWidth()) : 64;
        for (int i = 0; i <= steps; ++i)
        {
            const double ph = i / (double) steps;
            double v = 0;
            if (m->kind == ModKind::Lfo) v = modulation::lfoShape (m->shape, ph + m->phase, std::sin (ph * 40.0));
            else if (m->kind == ModKind::Wavetable) v = modulation::tableAt (m->table, ph + m->phase);
            else if (m->kind == ModKind::Adsr || m->kind == ModKind::Adr)
            {
                const double t = ph * 2.0, at = kf::largest (0.01, m->attack), dt = kf::largest (0.01, m->decay);
                const double sus = m->kind == ModKind::Adsr ? m->sustain : 0.0;
                v = t < at ? t / at : t < at + dt ? 1.0 - (1.0 - sus) * (t - at) / dt : (m->kind == ModKind::Adsr && t < 1.5 ? sus : kf::largest (0.0, sus - (t - 1.5) * 2.0));
                v = v * 2.0 - 1.0;
            }
            else v = std::sin (ph * 12.0) * std::exp (-ph * 2.0);
            const float x = pic.getX() + pic.getWidth() * (float) ph;
            const float y = ShapeView::yFor (pic, v);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        // Off (or printed): its shape greyed, as it isn't heard.
        g.setColour (m->on ? theme::control : theme::textSecondary);
        g.strokePath (p, kf::draw::Stroke (1.5f));
    }

    void resized() override
    {
        auto r = uikf::area (*this).reduced (6, 4);
        auto top = r.removeFromTop (theme::px (22));
        remove.setBounds (top.removeFromRight (theme::px (24)).reduced (1));
        power.setBounds (top.removeFromRight (theme::px (24)).reduced (1));
        kind.setBounds (top.reduced (0, 1));
        targetsButton.setBounds (r.removeFromTop (theme::px (22)).reduced (0, 1));
        r.removeFromTop (2);
        // The knobs two by two take what they need at the bottom; the shape has
        // the rest, big enough to draw on (0149).
        const int fixed = theme::px (22) + 2 + theme::px (4);
        const int rowH = kf::largest (theme::px (50), kf::smallest (theme::px (14) + theme::px (100), (r.getHeight() - fixed - theme::px (30)) / 2));
        uikf::place (shapeView, r.removeFromTop (kf::limit (theme::px (30), theme::px (140), r.getHeight() - fixed - 2 * rowH)));
        r.removeFromTop (2);
        auto row = r.removeFromTop (theme::px (22)).reduced (0, 1);
        if (shape.isVisible())
        {
            shape.setBounds (row.removeFromLeft (row.getWidth() / 2 - 2));
            row.removeFromLeft (4);
        }
        print.setBounds (row);
        // The four knobs two by two, each under its name (the musician, 0148):
        // bigger than four in a row, and using the rack's height.
        r.removeFromTop (theme::px (4));
        theme::Slider* knobs[] { &a, &b, &s3, &amount };
        for (int row = 0; row < 2; ++row)
        {
            auto line = r.removeFromTop (rowH);
            line.removeFromTop (theme::px (14));   // the names
            const int w = line.getWidth() / 2;
            knobs[row * 2]->setBounds (line.removeFromLeft (w));
            knobs[row * 2 + 1]->setBounds (line);
        }
    }

    Controller& c;
    Id trackId, id;
    theme::Slider a, b, s3, amount;
    theme::HouseButton kind { "LFO", "Its kind: LFO, envelope, follower or wavetable. Also On, Print and Remove." };
    theme::HouseButton power { ui::u8 ("\xe2\x8f\xbb"), "Switch the modulator off (its targets left where they sit) or on." };
    theme::HouseButton targetsButton { "Choose What It Moves", "What it moves: the last touched control, or any control of this track's plug-ins. Click to add or take away." };
    theme::HouseButton print { "Print", "Write its movement into automation lanes over the chosen clip, and switch it off." };
    ShapeView shapeView;
    std::vector<float> pressedTable;   // the table as the drag began, for Shift's straight line
    double pressPhase = 0, pressValue = 0, lastPhase = 0, lastValue = 0;
    theme::HouseButton shape { "Shape", "Its shape, or what it follows." };
    theme::HouseButton remove { ui::u8 ("\xc3\x97"), "Remove this modulator." };
    uikf::FilePanels chooser;
    Project before;
    uikf::Children jucePart { *this };
};

//==============================================================================
DeviceRack::DeviceRack (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Devices");
    viewport.setVisible (true);
    kf::ui::View::add (viewport);
    viewport.setViewedComponent (&strip);
    viewport.setScrollBarsShown (false, true);
    viewport.onVisibleAreaChanged = [this] (kf::draw::Rect) { placeEditors(); };
    // Two fingers sideways move the rack, over the plug-ins' windows too.
    swipes = watchSidewaysSwipes (viewport, [this] (float dx)
    {
        if (strip.getWidth() <= viewport.getViewWidth()) return false;
        viewport.setViewPosition (kf::limit (0, strip.getWidth() - viewport.getViewWidth(), viewport.getViewPositionX() - kf::roundToInt (dx)), 0);
        return true;
    });
    addButton.setVisible (true);
    strip.add (addButton);
    addButton.onClick = [this] { addMenu (c, c.focusTrack, &addButton); };
    // Devices by chance (0102).
    random.setVisible (true);
    strip.add (random);
    // A click: the track's devices replaced by chance; Shift-click: added to them (0119).
    random.onClick = [this]
    {
        c.randomDevices (c.focusTrack, (unsigned) kf::Random::system().nextInt (1 << 30) + 1u, ! kf::ui::modifiersNow().isShiftDown());
    };
    MorphProcessor::choosePlugin = [this] (std::function<void (const PluginRef&)> chosen)
    {
        // A corner plays an instrument or an effect: both, each under its heading (0131).
        uikf::show (pluginmenu::forSlot (c.engine.plugins(), { DeviceRole::Instrument, DeviceRole::AudioFx },
                             [chosen] (const PluginRef& r, DeviceRole) { chosen (r); }));
    };
    // The Multiband's bands and Stereo Split's parts take audio effects too (0126, 0127): the same menu.
    SplitProcessor::choosePlugin = [this] (std::function<void (const PluginRef&)> chosen)
    {
        if (ContainerProcessor::choosePlugin) ContainerProcessor::choosePlugin (std::move (chosen));
    };
    // The Container takes audio effects (decision 0055).
    ContainerProcessor::choosePlugin = [this] (std::function<void (const PluginRef&)> chosen)
    {
        uikf::show (pluginmenu::forSlot (c.engine.plugins(), { DeviceRole::AudioFx },
                             [chosen] (const PluginRef& r, DeviceRole) { chosen (r); }));
    };
    DeviceInstance::setPanel<NoteSplitterProcessor> ([this] (DeviceInstance& held, NoteSplitterProcessor& p) -> DevicePanel* { return new NoteSplitterEditor (held, p, c); });
    c.addChangeListener (this);
    rebuild();
    startTimerHz (2);
}

void DeviceRack::timerCallback()
{
    for (auto* p : panels) p->tickMatch();
}

void DeviceRack::float_ (Id device)
{
    auto* inst = c.engine.deviceInstance (device);
    const auto* d = c.project.device (device);
    if (! inst || ! d || windows.count (device)) return;
    // Its editor leaves the rack first: a plug-in has one editor at a time. Its panel
    // keeps its width meanwhile.
    for (auto* p : panels) if (p->id == device) { p->floatingWidth = p->getWidth(); p->dropEditor(); }
    auto* e = editors::open (*inst);
    Track* owner = nullptr;
    c.project.device (device, &owner);
    const kf::String title = kf::String (d->plugin.name) + (owner ? ui::u8 (" \xe2\x80\x94 ") + kf::String (owner->name) : kf::String());
    // A plug-in's window in a window of its own (0056; Kalibre's own, 0197 layer 7). Closing it puts it back in the rack.
    auto w = std::make_unique<PluginWindow> (kf::String (title.toStdString()), e, [this, device] { dock (device); });
    w->centreWithSize (w->getWidth(), w->getHeight());
    w->setVisible (true);
    w->toFront (true);
    windows[device] = std::move (w);
    windowFor[device] = inst;
    for (auto* p : panels) if (p->id == device) { p->update(); p->repaint(); }
    layoutStrip();
}

void DeviceRack::dock (Id device)
{
    if (auto it = windows.find (device); it != windows.end()) { PluginWindow::retire (std::move (it->second)); windows.erase (it); }
    windowFor.erase (device);
    for (auto* p : panels) if (p->id == device) { p->floatingWidth = 0; p->update(); p->repaint(); }
    layoutStrip();
}

// A picture of a plug-in's window for the browser (0138): shown at its own size in a
// window of its own for a moment (as the window button does), taken, and put back.
void DeviceRack::photograph (Id device)
{
    auto* inst = c.engine.deviceInstance (device);
    if (! inst || ! c.project.device (device)) return;
    const auto desc = inst->getPluginDescription();   // as the plug-in says
    const bool wasOut = isFloating (device);
    if (! wasOut) float_ (device);
    auto it = windows.find (device);
    if (it == windows.end()) return;
    it->second->toFront (false);
    kf::Timer::callAfterDelay (wasOut ? 300 : pictures::Taker::settleMs, [safe = this, alive = std::weak_ptr<bool> (alive), device, wasOut, desc]
    {
        if (alive.expired()) return;
        auto found = safe->windows.find (device);
        if (found == safe->windows.end()) return;
        auto* content = found->second->panel();
        // A plug-in apart: its helper's picture, as Kalibre can't read another program's window (0192).
        auto* apart = dynamic_cast<PluginApartEditor*> (content);
        const auto img = apart != nullptr ? apart->picture() : content != nullptr ? pictures::grab (*content) : kf::draw::Image();
        const bool ok = img.isValid() && ! pictures::looksBlank (img) && pictures::keep (img, desc);
        if (! wasOut) safe->dock (device);
        if (ok) safe->c.say ("Took a picture of " + desc.name + ". It's in the browser's Plug-ins tab, under its name.");
        else safe->c.say ("Couldn't take a picture of " + desc.name + ": its window showed nothing Kalibre could read.", true);
        if (safe->onPhotographed) safe->onPhotographed (ok);
    });
}

// A window whose plug-in was removed, switched off or replaced closes with it.
void DeviceRack::closeStaleWindows()
{
    for (auto it = windows.begin(); it != windows.end();)
    {
        const auto* d = c.project.device (it->first);
        if (d && d->active && c.engine.deviceInstance (it->first) == windowFor[it->first]) { ++it; continue; }
        windowFor.erase (it->first);
        PluginWindow::retire (std::move (it->second));
        it = windows.erase (it);
    }
}

DeviceRack::~DeviceRack()
{
    stopTimer();
    swipes.reset();
    windows.clear();   // their editors go before the plug-ins
    MorphProcessor::choosePlugin = nullptr;
    ContainerProcessor::choosePlugin = nullptr;
    SplitProcessor::choosePlugin = nullptr;
    DeviceInstance::setPanel<NoteSplitterProcessor> (nullptr);
    c.removeChangeListener (this);
    panels.clear();
}

void DeviceRack::addMenu (Controller& c, Id track, const kf::ui::View* target)
{
    // A Clip Launcher track takes audio effects only: the launcher is its instrument (0152).
    const auto* onTrack = c.project.track (track);
    const bool launcherTrack = onTrack && onTrack->isLauncher();
    kf::ui::Menu midi, instruments, effects, kalibre;
    const auto types = c.engine.plugins().known().getTypes();
    std::map<kf::String, kf::ui::Menu> byMaker[3];
    for (auto& d : types)
    {
        const auto role = c.engine.plugins().roleOf (d);
        const auto maker = d.manufacturerName.isEmpty() ? kf::String ("Other") : d.manufacturerName;
        byMaker[(int) role][maker].addItem (d.name + "  (" + d.pluginFormatName + ")", [&c, track, d] { c.addPlugin (track, d); });
        // An instrument that sends MIDI (Riffer, Scaler) is a MIDI effect too: listed there as well (0069).
        if (role == DeviceRole::Instrument && c.engine.plugins().sendsMidi (d))
            byMaker[0][maker].addItem (d.name + "  (" + d.pluginFormatName + ")",
                                       [&c, track, d] { c.addPlugin (track, d, DeviceRole::MidiFx); });
    }
    for (auto& [maker, menu] : byMaker[0]) midi.addSubMenu (maker, menu);
    for (auto& [maker, menu] : byMaker[1]) instruments.addSubMenu (maker, menu);
    for (auto& [maker, menu] : byMaker[2]) effects.addSubMenu (maker, menu);
    // Kalibre's own, in the same three parts (0131).
    kf::ui::Menu ownMidi, ownInstruments, ownEffects;
    for (auto& d : pluginmenu::ownDevices())
        (d.role == DeviceRole::MidiFx ? ownMidi : d.role == DeviceRole::Instrument ? ownInstruments : ownEffects)
            .addItem (d.name, [&c, track, ref = d.ref, role = d.role] { c.addBuiltIn (track, ref, role); });
    for (auto [part, items] : { std::pair { DeviceRole::MidiFx, &ownMidi }, { DeviceRole::Instrument, &ownInstruments }, { DeviceRole::AudioFx, &ownEffects } })
    {
        if (launcherTrack && part != DeviceRole::AudioFx) continue;
        kalibre.addSectionHeader (pluginmenu::heading (part));
        for (auto& i : items->items()) kalibre.addItem (i);
    }
    // Modulators (0148): added to the track with nothing to move yet; their Targets choose.
    kalibre.addSectionHeader ("Modulators");
    for (int k = 0; k < 5; ++k)
        kalibre.addItem (Controller::modulatorKindName ((ModKind) k), [&c, track, k] { c.addModulator (track, (ModKind) k); });
    // A new shape by chance each time it's chosen (0150).
    kalibre.addItem ("Random Shape", [&c, track] { c.addRandomModulator (track); });
    kf::ui::Menu m;
    m.addSubMenu ("MIDI Effects", midi, midi.getNumItems() > 0 && ! launcherTrack);
    m.addSubMenu ("Instruments", instruments, instruments.getNumItems() > 0 && ! launcherTrack);
    m.addSubMenu ("Audio Effects", effects, effects.getNumItems() > 0);
    m.addSubMenu ("Kalibre", kalibre);
    if (types.empty())
    {
        m.addSeparator();
        m.addItem (ui::u8 ("No plug-ins found yet. Plug-in Manager\xe2\x80\xa6"), [&c] { c.showPluginManager(); });
    }
    uikf::show (m, target);
}

void DeviceRack::changeListenerCallback (kf::ChangeBroadcaster*)
{
    // Rebuilt only when the devices or modulators changed; otherwise updated in place.
    kf::String shape;
    if (auto* t = c.focus())
    {
        shape << (std::int64_t) t->id << ":";
        for (auto& d : t->devices) shape << (std::int64_t) d.id << (d.active ? "a" : "o") << (c.engine.deviceInstance (d.id) ? "i" : "-") << ",";
        shape << "|";
        for (auto& m : t->modulators) shape << (std::int64_t) m.id << (m.on ? "+" : "-") << (int) m.kind << "/" << (int) m.targets.size() << ",";
    }
    closeStaleWindows();
    if (shape != shownShape) rebuild();
    else for (auto* p : panels) { p->update(); p->repaint(); }
}

void DeviceRack::rebuild()
{
    const auto* t = c.focus();
    kf::String shape;
    // Panels whose plug-in is still here are kept, with their windows: making a
    // plug-in's window again each time another is added left some blank.
    std::map<Id, std::unique_ptr<RackPanel>> keep;
    std::map<Id, float> wereAt;
    for (auto* p : panels) wereAt[p->id] = (float) p->getX();
    for (auto* m : modulators) wereAt[m->id] = m->bounds().x;
    if (! panels.isEmpty() || ! modulators.isEmpty()) wereAt[0] = (float) addButton.getX();
    while (! panels.isEmpty())
    {
        std::unique_ptr<RackPanel> p (panels.removeAndReturn (panels.size() - 1));
        strip.remove (*p);   // put back below if kept
        keep[p->id] = std::move (p);
    }
    modulators.clear();
    // A device new on the track shown (just added, or pasted): scrolled into view below.
    const bool sameTrack = t != nullptr && shownTrack == t->id;
    Id fresh = 0;
    if (t)
    {
        shape << (std::int64_t) t->id << ":";
        for (auto& d : t->devices)
        {
            RackPanel* p = nullptr;
            if (auto it = keep.find (d.id); it != keep.end()) { p = it->second.release(); keep.erase (it); }
            else
            {
                p = new RackPanel (c, d.id, *this);
                if (sameTrack) fresh = d.id;
            }
            panels.add (p);
            strip.add (*p);
            p->update();
            shape << (std::int64_t) d.id << (d.active ? "a" : "o") << (c.engine.deviceInstance (d.id) ? "i" : "-") << ",";
        }
        shape << "|";
        for (auto& m : t->modulators)
        {
            auto* p = modulators.add (new ModulatorPanel (c, t->id, m.id));
            strip.add (*p);
            shape << (std::int64_t) m.id << (m.on ? "+" : "-") << (int) m.kind << "/" << (int) m.targets.size() << ",";
        }
    }
    shownShape = shape;
    shownTrack = t ? t->id : 0;
    // Its window may take its size a moment later, so it's kept in view for a little while.
    if (fresh != 0) { reveal = fresh; revealUntil = kf::time::msCounter() + 1500; }
    // Another device than before on the same track, or one fewer: they slide.
    std::set<Id> now, before;
    for (auto* p : panels) now.insert (p->id);
    for (auto* m : modulators) now.insert (m->id);
    for (auto& [id, x] : wereAt) if (id != 0) before.insert (id);
    if (! sameTrack) { slide.jump (1.0f); slidFrom.clear(); arriving.clear(); }
    else if (now != before)
    {
        slidFrom = std::move (wereAt);
        arriving.clear();
        for (auto id : now) if (! before.count (id)) arriving.insert (id);
        slide.jump (0.0f);
        slide.to (1.0f, theme::style::slide);
    }
    layoutStrip();
    repaint();
}

void DeviceRack::layoutStrip()
{
    const int h = kf::largest (theme::px (120), viewport.getHeight() - viewport.getScrollBarThickness());
    int x = modulators.size() * (theme::px (220) + theme::px (8));
    // Where each belongs; the strip's width and what's scrolled into view go by that.
    std::map<Id, kf::draw::IntRect> places;
    for (auto* p : panels)
    {
        places[p->id] = { x, 0, p->widthFor (h), h };
        x = places[p->id].getRight() + theme::px (8);
    }
    const int scrolled = viewport.getViewPositionX();
    strip.setSize (kf::largest (x + sideWidth(), viewport.getWidth()), h);
    if (const auto it = places.find (reveal); it != places.end()) revealNew (it->second);
    // Where each is on its way there, from where it was seen, though the rack has scrolled since.
    const float t = slide.now();
    if (const int by = viewport.getViewPositionX() - scrolled; by != 0 && t < 1.0f)
        for (auto& [id, from] : slidFrom) from += (float) by / (1.0f - t);
    const auto sliding = [&] (Id id, int to)
    {
        const auto from = slidFrom.find (id);
        return t < 1.0f && from != slidFrom.end() ? kf::roundToInt (from->second + ((float) to - from->second) * t) : to;
    };
    for (int i = 0; i < modulators.size(); ++i)
        modulators[i]->setBounds (sliding (modulators[i]->id, i * (theme::px (220) + theme::px (8))), 0, theme::px (220), h);
    for (auto* p : panels)
    {
        const auto to = places[p->id];
        p->setBounds (sliding (p->id, to.getX()), 0, to.getWidth(), h);
    }
    x = sliding (0, x);
    addButton.setBounds (x, theme::px (4), addButton.idealWidth(), theme::px (28));
    random.setBounds (x, addButton.getBottom() + theme::px (6), kf::largest (addButton.idealWidth(), random.idealWidth()), theme::px (28));
    random.setVisible (c.focusTrack != c.project.master.id);   // not offered on the master (0102)
    placeEditors();
}

// A device just added is shown whole (the UAT, 3 December: Waveshape Drawer and
// EQ Drawer arrived off the right of the rack); one wider than the rack, from its left.
void DeviceRack::revealNew (kf::draw::IntRect r)
{
    if (kf::time::msCounter() > revealUntil) { reveal = 0; return; }
    const int viewW = viewport.getViewWidth(), left = viewport.getViewPositionX();
    if (r.getX() >= left && r.getRight() <= left + viewW) return;
    const int to = r.getWidth() > viewW ? r.getX() : r.getRight() - viewW;
    viewport.setViewPosition (kf::limit (0, kf::largest (0, strip.getWidth() - viewW), to), 0);
}

kf::draw::IntRect DeviceRack::panelArea (Id device) const
{
    for (auto* p : panels)
        if (p->id == device)
            return p->getBounds().translated (viewport.getX() - viewport.getViewPositionX(), viewport.getY());
    for (auto* m : modulators)
        if (m->id == device)
            return m->bounds().getSmallestIntegerContainer().translated (viewport.getX() - viewport.getViewPositionX(), viewport.getY());
    return {};
}

kf::draw::IntRect DeviceRack::pluginArea (Id device) const
{
    for (auto* p : panels)
        if (p->id == device && p->editor)
            return { p->getX() + p->body.getX() + (p->body.getWidth() - p->fitted.shownWidth()) / 2 - viewport.getViewPositionX() + viewport.getX(),
                     p->getY() + p->body.getY() + (p->body.getHeight() - p->fitted.shownHeight()) / 2 + viewport.getY(),
                     p->fitted.shownWidth(), p->fitted.shownHeight() };
    return {};
}

bool DeviceRack::nameFits (Id device) const
{
    for (auto* p : panels)
        if (p->id == device)
            if (const auto* d = c.project.device (device))
                return kf::draw::textWidth (kf::String (d->plugin.name), theme::drawFont (theme::bodyPoints, true))
                       <= (float) (p->presets.getX() - theme::px (14));
    return false;
}

bool DeviceRack::onScreen (Id device) const
{
    for (auto* p : panels)
        if (p->id == device)
        {
            // Its clip is hidden when it's scrolled out of the rack's view (placeEditor).
            if (p->editor == nullptr || ! p->editor->isShowing()) return false;
            auto* w = kf::ui::Window::holding (*p->editor);
            return w != nullptr && ! w->shownOf (*p->editor).part.empty();
        }
    return false;
}

kf::ui::View* DeviceRack::panelOf (Id device) const
{
    for (auto* p : panels) if (p->id == device) return p;
    return nullptr;
}

DevicePanel* DeviceRack::editorOf (Id device) const
{
    for (auto* p : panels) if (p->id == device) return p->editor.get();
    return nullptr;
}

void DeviceRack::placeEditors()
{
    for (auto* p : panels) p->placeEditor();
}

void DeviceRack::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
    if (! c.focus())
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font());
        g.drawFittedText ("Choose a track to see its plug-ins.", uikf::area (*this), kf::draw::centred, 2);
    }
}

//==============================================================================
bool DeviceRack::interestedInDrag (const kf::ui::DragItem& d)
{
    return d.description.startsWith ("plugin:");
}

int DeviceRack::dropIndex (int x) const
{
    int index = 0;
    // A panel's centre, in the rack's coordinates: where the strip is scrolled to in the viewport.
    for (auto* p : panels)
        if (viewport.getX() - viewport.getViewPositionX() + p->getBounds().getCentreX() < x) ++index;
    return index;
}

void DeviceRack::dropped (const kf::ui::DragItem& d)
{
    dropping = false;
    repaint();
    const int index = d.description.fromFirstOccurrenceOf ("plugin:", false, false).getIntValue();
    const auto types = c.engine.plugins().known().getTypes();
    if (index < 0 || index >= types.size()) return;
    Id track = c.focus() ? c.focusTrack : 0;
    if (track == 0) track = c.addTrack (TrackKind::Track, types[index].name);
    c.addPlugin (track, types[index], {}, dropIndex ((int) d.at.x));
}

void DeviceRack::paintOver (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    // Kalibre's part of a device just added fades in (its plug-in's own window can't be).
    if (slide.isMoving())
        for (auto id : arriving)
        {
            g.setColour (theme::ground.withAlpha (1.0f - slide.now()));
            g.fillRect (panelArea (id).getIntersection (viewport.getBounds()));
        }
    // While a plug-in is dragged over: the rack outlined, where it will go.
    if (! dropping) return;
    g.setColour (theme::control);
    g.drawRoundedRectangle (uikf::area (*this).toFloat().reduced (2.0f), 5.0f, 2.0f);
}

void DeviceRack::resized()
{
    viewport.setBounds (uikf::area (*this).reduced (theme::px (8), theme::px (6)));
    layoutStrip();
}

} // namespace kal
