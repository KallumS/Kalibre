// What the app asks of the system (0199 layer 7, piece 6, step 11): the keys held
// now as the window that told of them last says; and the system's clipboard,
// Kalibre's own (kf::ui::systemClipboard), held to JUCE's SystemClipboard: on the Mac and Windows what
// one copies the other reads, each way, the same words; on Linux both answer
// another program's asking the same, and read another's the same (X11's
// selections: a program reading its own copy reads what it keeps, so the two
// are tried from a program of the test's own, on its own connection). On the
// Mac what was on the pasteboard is put back afterwards.
#include "Check.h"
#include "KeptUi.h"   // JUCE's answers kept (0199 layer 7, piece 8, step c)
#include "TheLook.h"
#include "Ui.h"
#include "Window.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "OwnTypesJuce.h"
 #include "OwnTypes.h"
 #include "UiJuce.h"
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#include <functional>
#include <string>
#include <vector>

using namespace kal;

#if KF_MAC
namespace kal::tests { std::function<void()> keepMacPasteboard(); }
#endif

namespace
{
std::vector<kf::String> clipsToTry()
{
    std::vector<kf::String> c = { "", "Track 12", "  spaces round  ", "Ångström — ½ ♯ é ü ß", "日本語のトラック", "🎹 Piano (Grand) 🎻",
                                  "two\nlines", "two\r\nlines", "Tab\there", "ends with a new line\n", "C4 D#4 F♯5" };
    kf::String longOne;
    for (int i = 0; i < 4000; ++i) longOne += "note " + kf::String (i) + (i % 10 == 9 ? "\n" : " ");
    c.push_back (longOne);
    return c;
}

// The words whole, on one line: its breaks, returns and tabs written as \n, \r and \t.
std::string escaped (const std::string& t)
{
    std::string out;
    for (char ch : t)
        out += ch == '\n' ? std::string ("\\n") : ch == '\r' ? std::string ("\\r") : ch == '\t' ? std::string ("\\t") : ch == '\\' ? std::string ("\\\\") : std::string (1, ch);
    return out;
}

std::string shown (const kf::String& s)
{
    auto t = s.toStdString();
    return t.size() > 60 ? t.substr (0, 60) + "… (" + std::to_string (t.size()) + " bytes)" : t;
}

// Puts back what was on the clipboard (the Mac's every item; elsewhere its words).
struct KeptClipboard
{
#if KF_MAC
    std::function<void()> back = tests::keepMacPasteboard();
    ~KeptClipboard() { back(); }
#else
    kf::String words = kf::ui::systemClipboard().text();
    ~KeptClipboard() { kf::ui::systemClipboard().copyText (words); }
#endif
};
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6, step 11): with the app set up, the keys held now are what Kalibre's own window was told last, not JUCE's (Shift-click on Random Song)")
{
    testing::TheLook look;   // as the app sets it up
    kf::ui::View root;
    root.setBounds ({ 0, 0, 100, 100 });
    kf::ui::Window w (root);
    w.setSize (100, 100);
    w.mouseDown ({ 10, 10 }, kf::ui::Modifiers (kf::ui::Modifiers::shift | kf::ui::Modifiers::leftButton), 1.0);
    CHECK (kf::ui::modifiersNow().isShiftDown());
    CHECK (kf::ui::modifiersNow().isLeftButtonDown());
    w.mouseUp ({ 10, 10 }, kf::ui::Modifiers (kf::ui::Modifiers::shift | kf::ui::Modifiers::leftButton), 1.1);
    CHECK (kf::ui::modifiersNow().isShiftDown());
    CHECK (! kf::ui::modifiersNow().isAnyButtonDown());
    w.key (kf::ui::Key ('A', kf::ui::Modifiers (kf::ui::Modifiers::alt), 'a'));
    CHECK (kf::ui::modifiersNow().isAltDown());
    CHECK (! kf::ui::modifiersNow().isShiftDown());
   #if KALIBRE_TESTS_ASK_JUCE
    // A view JUCE carries: JUCE's word for it, as before (JUCE's carrier, until step e).
    kf::ui::View carried;
    carried.setBounds ({ 0, 0, 50, 50 });
    uikf::JuceView carrier (carried);
    carrier.mouseDown (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), {}, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                         juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &carrier, &carrier,
                                         juce::Time::getCurrentTime(), {}, juce::Time::getCurrentTime(), 1, false));
    CHECK_EQ (kf::ui::modifiersNow().flags, juce::ModifierKeys::currentModifiers.getRawFlags());
   #endif
    w.mouseDown ({ 10, 10 }, kf::ui::Modifiers (kf::ui::Modifiers::ctrl | kf::ui::Modifiers::leftButton), 1.2);
    CHECK (kf::ui::modifiersNow().isCtrlDown());   // Kalibre's own again
    w.mouseUp ({ 10, 10 }, kf::ui::Modifiers (kf::ui::Modifiers::ctrl | kf::ui::Modifiers::leftButton), 1.3);
    kf::ui::noteModifiers ({});
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): the app's clipboard is the system's, Kalibre's own (kf::ui::systemClipboard), not JUCE's SystemClipboard")
{
    testing::TheLook look;   // as the app sets it up
    CHECK (&kf::ui::clipboard() == &kf::ui::systemClipboard());
}

#if KF_MAC || KF_WINDOWS
TEST ("stage 6 (0199, layer 7, piece 6, step 11): what Kalibre's own system clipboard copies JUCE's SystemClipboard reads, and the other way, the same words as JUCE's with itself")
{
    KeptClipboard kept;
    auto& own = kf::ui::systemClipboard();
    // What each reads of its own copy, kept; while JUCE is here, what each reads of the
    // other's, which must be what JUCE read of its own.
    std::vector<std::string> ownLines, juceLines;
    int apart = 0;
    for (const auto& s : clipsToTry())
    {
       #if KALIBRE_TESTS_ASK_JUCE
        juce::SystemClipboard::copyTextToClipboard (toJuce (s));
        const auto juceWithJuce = kal::own (juce::SystemClipboard::getTextFromClipboard());
        const auto ownFromJuce = own.text();
        own.copyText (s);
        const auto juceFromOwn = kal::own (juce::SystemClipboard::getTextFromClipboard());
        juceLines.push_back (escaped (juceWithJuce.toStdString()));
        if (ownFromJuce != juceWithJuce || juceFromOwn != juceWithJuce)
        {
            ++apart;
            std::printf ("    \"%s\": JUCE with JUCE \"%s\", Kalibre's from JUCE's \"%s\", JUCE's from Kalibre's \"%s\"\n",
                         shown (s).c_str(), shown (juceWithJuce).c_str(), shown (ownFromJuce).c_str(), shown (juceFromOwn).c_str());
        }
       #else
        own.copyText (s);
       #endif
        ownLines.push_back (escaped (own.text().toStdString()));
    }
    std::printf ("    %d words copied and read each way, %d apart\n", (int) clipsToTry().size(), apart);
    CHECK_EQ (apart, 0);
    CHECK_EQ (testing::keptUi::linesApart ("system/clipboard", ownLines, juceLines), 0);
}
#endif

#if KF_LINUX && KF_HAS_OWN_WINDOW_LINUX
#include "Messages.h"

#include <atomic>
#include <chrono>
#include <thread>

// X11's own names last.
#include <X11/Xatom.h>
#include <X11/Xlib.h>

namespace
{
// Another program, on its own connection: asks for a selection and says what came.
struct Asker
{
    Display* d = XOpenDisplay (nullptr);
    ::Window w = d != nullptr ? XCreateSimpleWindow (d, DefaultRootWindow (d), 0, 0, 1, 1, 0, 0, 0) : 0;
    ~Asker() { if (d != nullptr) { XDestroyWindow (d, w); XCloseDisplay (d); } }
    Atom atom (const char* n) const { return XInternAtom (d, n, False); }
    std::string nameOf (Atom a) const
    {
        if (a == None) return "None";
        char* n = XGetAtomName (d, a);
        std::string s = n != nullptr ? n : "?";
        if (n != nullptr) XFree (n);
        return s;
    }

    // The message thread is run while it waits: Kalibre's and JUCE's answers come from it.
    std::string ask (Atom selection, Atom target)
    {
        const Atom into = atom ("TEST_CLIPBOARD");
        XConvertSelection (d, selection, target, into, w, CurrentTime);
        XFlush (d);
        for (int i = 0; i < 300; ++i)
        {
            XEvent e;
            if (XCheckTypedWindowEvent (d, w, SelectionNotify, &e))
            {
                if (e.xselection.property == None) return "refused (target " + nameOf (e.xselection.target) + ")";
                Atom type = None;
                int format = 0;
                unsigned long count = 0, left = 0;
                unsigned char* data = nullptr;
                XGetWindowProperty (d, w, into, 0, 1000000, True, AnyPropertyType, &type, &format, &count, &left, &data);
                std::string out = "target " + nameOf (e.xselection.target) + ", " + nameOf (type) + " " + std::to_string (format) + ": ";
                if (data != nullptr && format == 8) out += std::string ((const char*) data, count);
                else if (data != nullptr && format == 32)
                    for (unsigned long k = 0; k < count; ++k) out += nameOf ((Atom) ((const long*) data)[k]) + " ";
                if (data != nullptr) XFree (data);
                return out;
            }
            kf::messages::runDispatchLoopUntil (10);
        }
        return "no answer";
    }
};

// Another program that copied words: owns CLIPBOARD and answers on its own thread, as
// a program would (UTF8_STRING, STRING in Latin-1, TARGETS).
struct Owner
{
    Display* d = XOpenDisplay (nullptr);
    ::Window w = 0;
    std::string utf8;
    std::atomic<bool> stop { false };
    std::thread serving;

    explicit Owner (const kf::String& words) : utf8 (words.toStdString())
    {
        if (d == nullptr) return;
        w = XCreateSimpleWindow (d, DefaultRootWindow (d), 0, 0, 1, 1, 0, 0, 0);
        XSetSelectionOwner (d, XInternAtom (d, "CLIPBOARD", False), w, CurrentTime);
        XSync (d, False);
        const Atom utf8Atom = XInternAtom (d, "UTF8_STRING", False), targets = XInternAtom (d, "TARGETS", False);
        std::string latin1;
        std::u16string u (words.copyToUTF16 (nullptr, 0) / 2, u'\0');
        words.copyToUTF16 (u.data(), u.size() * 2);
        for (auto ch : u) if (ch != 0) latin1 += ch <= 0xff ? (char) ch : '?';
        serving = std::thread ([this, utf8Atom, targets, latin1]
        {
            while (! stop)
            {
                while (XPending (d) > 0)
                {
                    XEvent e;
                    XNextEvent (d, &e);
                    if (e.type != SelectionRequest) continue;
                    const auto& r = e.xselectionrequest;
                    XSelectionEvent reply {};
                    reply.type = SelectionNotify;
                    reply.display = d;
                    reply.requestor = r.requestor;
                    reply.selection = r.selection;
                    reply.target = r.target;
                    reply.time = r.time;
                    reply.property = r.property;
                    if (r.target == utf8Atom || r.target == XA_STRING)
                    {
                        const auto& b = r.target == utf8Atom ? utf8 : latin1;
                        XChangeProperty (d, r.requestor, r.property, r.target, 8, PropModeReplace, (const unsigned char*) b.data(), (int) b.size());
                    }
                    else if (r.target == targets)
                    {
                        const long can[] = { (long) utf8Atom, (long) XA_STRING };
                        XChangeProperty (d, r.requestor, r.property, XA_ATOM, 32, PropModeReplace, (const unsigned char*) can, 2);
                    }
                    else reply.property = None;
                    XSendEvent (d, r.requestor, False, NoEventMask, (XEvent*) &reply);
                    XFlush (d);
                }
                std::this_thread::sleep_for (std::chrono::milliseconds (2));
            }
        });
    }
    ~Owner()
    {
        stop = true;
        if (serving.joinable()) serving.join();
        if (d != nullptr) { XDestroyWindow (d, w); XCloseDisplay (d); }
    }
};

std::string latin1Of (const kf::String& s)
{
    std::u16string u (s.copyToUTF16 (nullptr, 0) / 2, u'\0');
    s.copyToUTF16 (u.data(), u.size() * 2);
    std::string out;
    for (auto ch : u) if (ch != 0) out += ch <= 0xff ? (char) ch : '?';
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6, step 11): on Linux Kalibre's own system clipboard answers another program as JUCE's SystemClipboard did, CLIPBOARD and PRIMARY, UTF-8 and TARGETS; STRING in Latin-1, where JUCE's sent UTF-8")
{
    Asker other;
    if (other.d == nullptr)
    {
        std::printf ("    no X server (DISPLAY unset): not tried\n");
        return;
    }
    const Atom clipboard = other.atom ("CLIPBOARD"), utf8 = other.atom ("UTF8_STRING"), targets = other.atom ("TARGETS");
    auto& own = kf::ui::systemClipboard();
    // How each answers another program's asking, each words: CLIPBOARD and PRIMARY in
    // UTF-8, TARGETS, a picture (refused); JUCE's kept. STRING is Latin-1 in Kalibre's,
    // where JUCE's sent UTF-8: Kalibre's checked against the words themselves.
    std::vector<std::string> ownLines, juceLines;
    for (const auto& s : clipsToTry())
    {
        auto answers = [&]
        {
            return std::vector<std::string> { other.ask (clipboard, utf8), other.ask (XA_PRIMARY, utf8), other.ask (clipboard, targets),
                                              other.ask (clipboard, other.atom ("image/png")) };
        };
       #if KALIBRE_TESTS_ASK_JUCE
        juce::SystemClipboard::copyTextToClipboard (toJuce (s));
        // JUCE's copy only queues its claim on the clipboard: it reaches the X server when
        // JUCE's connection is next flushed. Asked before that, the owner before answered,
        // Kalibre's, with the words copied before (Build 907, this test's first run on
        // Linux). Sent now, as JUCE's loop would before anything else could ask: JUCE's own
        // reading asks the server who owns the clipboard, which sends what was queued first
        // (and answers from JUCE's own words, once it's JUCE's). Its window system's own
        // header is JUCE's to include, not a test's.
        (void) juce::SystemClipboard::getTextFromClipboard();
        const auto byJuce = answers();
        CHECK_EQ (byJuce[0], "target UTF8_STRING, UTF8_STRING 8: " + s.toStdString());
        for (auto& a : byJuce) juceLines.push_back (escaped (a));
       #endif
        own.copyText (s);
        for (auto& a : answers()) ownLines.push_back (escaped (a));
        CHECK_EQ (other.ask (clipboard, XA_STRING), "target STRING, STRING 8: " + latin1Of (s));
    }
    std::printf ("    %d words copied, each asked for 5 ways\n", (int) clipsToTry().size());
    CHECK_EQ (testing::keptUi::linesApart ("system/clipboard-asked", ownLines, juceLines), 0);
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): on Linux Kalibre's own system clipboard reads another program's copy as JUCE's SystemClipboard read it")
{
    {
        Asker probe;
        if (probe.d == nullptr)
        {
            std::printf ("    no X server (DISPLAY unset): not tried\n");
            return;
        }
        // PRIMARY (the words last chosen) held by no one: the test before left it Kalibre's,
        // which reads its own words, while JUCE's asking Kalibre's window, in this program,
        // was never answered (it waits without reading Kalibre's messages). Copying "" left
        // CLIPBOARD empty, and each fell back to PRIMARY (Build 907, the first run on Linux).
        XSetSelectionOwner (probe.d, XA_PRIMARY, None, CurrentTime);
        XSync (probe.d, False);
    }
    auto& own = kf::ui::systemClipboard();
    int apart = 0;
    for (const auto& s : clipsToTry())
    {
        Owner other (s);
        // JUCE's read the words themselves; Kalibre's must too.
       #if KALIBRE_TESTS_ASK_JUCE
        CHECK_EQ (kal::own (juce::SystemClipboard::getTextFromClipboard()).toStdString(), s.toStdString());
       #endif
        const auto kalibre = own.text();
        if (kalibre != s)
        {
            ++apart;
            std::printf ("    \"%s\": Kalibre's \"%s\"\n", shown (s).c_str(), shown (kalibre).c_str());
        }
    }
    std::printf ("    %d words another program copied: %d read apart\n", (int) clipsToTry().size(), apart);
    CHECK_EQ (apart, 0);
}
#endif
