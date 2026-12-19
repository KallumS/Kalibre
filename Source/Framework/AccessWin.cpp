// Windows' screen readers and a window of Kalibre's own: UI Automation's
// providers, answering as JUCE's did (AccessWin.h says how).

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef _WIN32_WINNT
 #define _WIN32_WINNT 0x0A00
#endif

#include "AccessWin.h"
#include "Heard.h"
#include "WindowWin.h"

#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <uiautomation.h>

#include <algorithm>
#include <atomic>
#include <cwctype>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#pragma comment (lib, "uiautomationcore.lib")
#pragma comment (lib, "oleaut32.lib")

namespace kf::ui
{
namespace
{
namespace h = heard;

std::wstring wide (const String& s)
{
    const auto& u = s.toStdString();
    if (u.empty()) return {};
    const int n = MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), n);
    return w;
}

String narrow (const wchar_t* w)
{
    if (w == nullptr) return {};
    const int len = (int) wcslen (w);
    const int n = WideCharToMultiByte (CP_UTF8, 0, w, len, nullptr, 0, nullptr, nullptr);
    std::string u ((size_t) n, '\0');
    WideCharToMultiByte (CP_UTF8, 0, w, len, u.data(), n, nullptr, nullptr);
    return String (std::move (u));
}

void setString (VARIANT* v, const String& s) { v->vt = VT_BSTR; v->bstrVal = SysAllocString (wide (s).c_str()); }
void setBool (VARIANT* v, bool b) { v->vt = VT_BOOL; v->boolVal = b ? VARIANT_TRUE : VARIANT_FALSE; }
void setInt (VARIANT* v, int i) { v->vt = VT_I4; v->lVal = i; }

// IUnknown for one or more interfaces: counted, gone at nought.
template <class First, class... Rest>
struct Com : First, Rest...
{
    std::atomic<ULONG> refs { 1 };
    virtual ~Com() = default;
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        const ULONG n = --refs;
        if (n == 0) delete this;
        return n;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** out) override
    {
        if (out == nullptr) return E_POINTER;
        *out = nullptr;
        if (id == __uuidof (IUnknown)) *out = static_cast<IUnknown*> (static_cast<First*> (this));
        else if (id == __uuidof (First)) *out = static_cast<First*> (this);
        else (void) ((id == __uuidof (Rest) ? (*out = static_cast<Rest*> (this), true) : false) || ...);
        if (*out == nullptr) *out = also (id);
        if (*out == nullptr) return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    virtual void* also (REFIID) { return nullptr; }   // an interface the others inherit
};

// The control type JUCE gave each role (roleToControlTypeId).
int controlTypeOf (const View& v)
{
    switch (h::roleOf (v))
    {
        case Role::window: case Role::dialog: case Role::menu: return UIA_WindowControlTypeId;
        case Role::label: case Role::text: return UIA_TextControlTypeId;
        case Role::button: return UIA_ButtonControlTypeId;
        case Role::toggle: return UIA_CheckBoxControlTypeId;
        case Role::radio: return UIA_RadioButtonControlTypeId;
        case Role::comboBox: return UIA_ComboBoxControlTypeId;
        case Role::image: return UIA_ImageControlTypeId;
        case Role::slider: return UIA_SliderControlTypeId;
        case Role::textBox: return UIA_EditControlTypeId;
        case Role::menuItem: return UIA_MenuItemControlTypeId;
        case Role::table: return UIA_TableControlTypeId;
        case Role::list: return UIA_ListControlTypeId;
        case Role::listItem: return UIA_ListItemControlTypeId;
        case Role::tree: return UIA_TreeControlTypeId;
        case Role::treeItem: return UIA_TreeItemControlTypeId;
        case Role::group: return UIA_GroupControlTypeId;
        case Role::scrollBar: return UIA_ScrollBarControlTypeId;
        case Role::none: break;
    }
    return UIA_CustomControlTypeId;
}

// The value JUCE's carrier gave a view (interfacesFor): none for a text box
// (it has words instead), a list or a row; else its spoken words, its number,
// or a tick's "On" or "Off".
enum class ValueKind { none, words, number, tick };
ValueKind valueKindOf (const View& v)
{
    if (h::textOf (v) != nullptr || v.listRowCount() >= 0 || v.chosenState() >= 0) return ValueKind::none;
    if (v.spokenValue()) return ValueKind::words;
    if (v.number()) return ValueKind::number;
    if (v.tickState() >= 0) return ValueKind::tick;
    return ValueKind::none;
}

String valueOf (const View& v)
{
    switch (valueKindOf (v))
    {
        case ValueKind::words: return v.spokenValue().value_or (String());
        case ValueKind::number: return v.number()->text;
        case ValueKind::tick: return v.tickState() > 0 ? "On" : "Off";
        case ValueKind::none: break;
    }
    return {};
}

bool showsMenu (const View& v) { return v.role() == Role::comboBox; }
} // namespace

class WinElement;

struct WindowsAccess::Impl
{
    WindowsWindow& owner;
    struct WinRoot* root = nullptr;
    std::map<const View*, WinElement*> elements;
    int nextId = 1;

    explicit Impl (WindowsWindow& w) : owner (w) {}
    HWND hwnd() const { return (HWND) owner.hwnd(); }
    Window& window() const { return owner.window(); }
    WinElement* elementFor (View& v);

    // A place in the window (points) on the screen (pixels).
    RECT onScreen (draw::Rect r) const
    {
        const float s = owner.scale();
        POINT a { (LONG) std::lround (r.x * s), (LONG) std::lround (r.y * s) };
        if (hwnd() != nullptr) ClientToScreen (hwnd(), &a);
        return { a.x, a.y, a.x + (LONG) std::lround (r.w * s), a.y + (LONG) std::lround (r.h * s) };
    }
    // A screen's pixel in the window, in points.
    draw::Point inWindow (double x, double y) const
    {
        POINT p { (LONG) std::lround (x), (LONG) std::lround (y) };
        if (hwnd() != nullptr) ScreenToClient (hwnd(), &p);
        const float s = owner.scale();
        return { (float) p.x / s, (float) p.y / s };
    }
    View* heardAt (draw::Point p) const
    {
        for (auto* v = window().viewAt (p); v != nullptr; v = v->parent())
            if (Window::isHeard (*v)) return v;
        return nullptr;
    }
    View* heardFocus() const
    {
        for (auto* v = window().focused(); v != nullptr; v = v->parent())
            if (Window::isHeard (*v)) return v;
        return nullptr;
    }
};

// ---- a view ----

class WinElement : public Com<IRawElementProviderSimple, IRawElementProviderFragment>
{
public:
    View* view = nullptr;
    WindowsAccess::Impl* access = nullptr;
    int id = 0;

    bool valid() const { return view != nullptr && access != nullptr; }

    // JUCE's isVisibleWithinParent: a chosen row always; else inside its parent and the window.
    bool seen() const
    {
        if (view->chosenState() >= 0) return true;
        if (! view->isVisible()) return false;
        for (auto* v = view; v->parent() != nullptr; v = v->parent())
        {
            const auto b = v->boundsInParent(), p = v->parent()->localBounds();   // through its transform, as JUCE's getBoundsInParent
            if (b.right() <= p.x || b.x >= p.right() || b.bottom() <= p.y || b.y >= p.bottom() || b.w <= 0 || b.h <= 0) return false;
        }
        const auto a = access->window().areaOf (*view);
        return a.right() > 0 && a.bottom() > 0 && a.x < access->window().width() && a.y < access->window().height();
    }

    HRESULT STDMETHODCALLTYPE get_ProviderOptions (ProviderOptions* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = (ProviderOptions) (ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider (PATTERNID pattern, IUnknown** out) override;
    HRESULT STDMETHODCALLTYPE GetPropertyValue (PROPERTYID property, VARIANT* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        VariantInit (out);
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        auto& v = *view;
        switch (property)
        {
            case UIA_ControlTypePropertyId: setInt (out, controlTypeOf (v)); break;
            case UIA_FrameworkIdPropertyId: setString (out, "Kalibre"); break;
            case UIA_FullDescriptionPropertyId: setString (out, v.description()); break;
            case UIA_HelpTextPropertyId: setString (out, v.heardHelp()); break;
            case UIA_IsContentElementPropertyId: setBool (out, seen()); break;
            case UIA_IsControlElementPropertyId: setBool (out, true); break;
            case UIA_IsDialogPropertyId: setBool (out, v.role() == Role::dialog); break;
            case UIA_IsEnabledPropertyId: setBool (out, v.isEnabled()); break;
            case UIA_IsKeyboardFocusablePropertyId: setBool (out, true); break;   // every handler, as JUCE's
            case UIA_HasKeyboardFocusPropertyId: setBool (out, access->window().focused() == &v); break;
            case UIA_IsOffscreenPropertyId: setBool (out, ! seen()); break;
            case UIA_IsPasswordPropertyId: if (auto* t = h::textOf (v)) setBool (out, t->hidesText()); break;
            case UIA_IsPeripheralPropertyId: setBool (out, v.role() == Role::menu); break;
            case UIA_NamePropertyId: setString (out, v.heardTitle()); break;
            case UIA_ProcessIdPropertyId: setInt (out, (int) GetCurrentProcessId()); break;
            default: break;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider (IRawElementProviderSimple** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        return valid() ? S_OK : (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    }

    HRESULT STDMETHODCALLTYPE Navigate (NavigateDirection direction, IRawElementProviderFragment** out) override;
    HRESULT STDMETHODCALLTYPE GetRuntimeId (SAFEARRAY** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        *out = SafeArrayCreateVector (VT_I4, 0, 2);
        if (*out == nullptr) return E_OUTOFMEMORY;
        int ids[2] { UiaAppendRuntimeId, id };
        for (LONG i = 0; i < 2; ++i) SafeArrayPutElement (*out, &i, &ids[i]);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle (UiaRect* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = {};
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        const auto r = access->onScreen (access->window().areaOf (*view));
        *out = { (double) r.left, (double) r.top, (double) (r.right - r.left), (double) (r.bottom - r.top) };
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots (SAFEARRAY** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        view->focusAction();
        if (valid()) view->grabKeyboardFocus();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot (IRawElementProviderFragmentRoot** out) override;
};

// ---- the window: the root ----

struct WinRoot : Com<IRawElementProviderSimple, IRawElementProviderFragment, IRawElementProviderFragmentRoot>
{
    WindowsAccess::Impl* access = nullptr;

    std::vector<View*> heard() const { return access != nullptr ? access->window().heardInOrder() : std::vector<View*> {}; }

    HRESULT STDMETHODCALLTYPE get_ProviderOptions (ProviderOptions* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = (ProviderOptions) (ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider (PATTERNID, IUnknown** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue (PROPERTYID property, VARIANT* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        VariantInit (out);
        if (access == nullptr) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        switch (property)
        {
            case UIA_ControlTypePropertyId: setInt (out, UIA_WindowControlTypeId); break;
            case UIA_FrameworkIdPropertyId: setString (out, "Kalibre"); break;
            case UIA_IsControlElementPropertyId: case UIA_IsContentElementPropertyId: setBool (out, true); break;
            case UIA_IsKeyboardFocusablePropertyId: setBool (out, true); break;
            case UIA_NamePropertyId:
                if (const auto& t = access->window().content().heardTitle(); ! t.isEmpty()) setString (out, t);
                break;   // else the window's own title, from the HWND's provider
            case UIA_ProcessIdPropertyId: setInt (out, (int) GetCurrentProcessId()); break;
            case UIA_NativeWindowHandlePropertyId: setInt (out, (int) (intptr_t) access->hwnd()); break;
            default: break;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider (IRawElementProviderSimple** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (access == nullptr) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        return access->hwnd() != nullptr ? UiaHostProviderFromHwnd (access->hwnd(), out) : S_OK;
    }

    HRESULT STDMETHODCALLTYPE Navigate (NavigateDirection direction, IRawElementProviderFragment** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (access == nullptr) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        if (direction != NavigateDirection_FirstChild && direction != NavigateDirection_LastChild) return S_OK;
        const auto all = heard();
        if (all.empty()) return S_OK;
        auto* e = access->elementFor (direction == NavigateDirection_FirstChild ? *all.front() : *all.back());
        return e->QueryInterface (__uuidof (IRawElementProviderFragment), (void**) out);
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId (SAFEARRAY** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;   // the HWND's
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle (UiaRect* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = {};
        if (access == nullptr) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        const auto r = access->onScreen ({ 0, 0, access->window().width(), access->window().height() });
        *out = { (double) r.left, (double) r.top, (double) (r.right - r.left), (double) (r.bottom - r.top) };
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots (SAFEARRAY** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetFocus() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot (IRawElementProviderFragmentRoot** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        return QueryInterface (__uuidof (IRawElementProviderFragmentRoot), (void**) out);
    }

    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint (double x, double y, IRawElementProviderFragment** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (access == nullptr) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        if (auto* v = access->heardAt (access->inWindow (x, y)))
            return access->elementFor (*v)->QueryInterface (__uuidof (IRawElementProviderFragment), (void**) out);
        return QueryInterface (__uuidof (IRawElementProviderFragment), (void**) out);
    }
    HRESULT STDMETHODCALLTYPE GetFocus (IRawElementProviderFragment** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (access == nullptr) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        if (auto* v = access->heardFocus())
            return access->elementFor (*v)->QueryInterface (__uuidof (IRawElementProviderFragment), (void**) out);
        return S_OK;
    }
};

WinElement* WindowsAccess::Impl::elementFor (View& v)
{
    auto& e = elements[&v];
    if (e == nullptr)
    {
        e = new WinElement();
        e->view = &v;
        e->access = this;
        e->id = nextId++;
    }
    return e;
}

HRESULT STDMETHODCALLTYPE WinElement::Navigate (NavigateDirection direction, IRawElementProviderFragment** out)
{
    if (out == nullptr) return E_INVALIDARG;
    *out = nullptr;
    if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    if (direction == NavigateDirection_Parent)
        return access->root->QueryInterface (__uuidof (IRawElementProviderFragment), (void**) out);
    if (direction != NavigateDirection_NextSibling && direction != NavigateDirection_PreviousSibling) return S_OK;   // one list: no children
    const auto all = access->root->heard();
    const auto at = std::find (all.begin(), all.end(), view);
    if (at == all.end()) return S_OK;
    View* next = nullptr;
    if (direction == NavigateDirection_NextSibling && at + 1 != all.end()) next = *(at + 1);
    if (direction == NavigateDirection_PreviousSibling && at != all.begin()) next = *(at - 1);
    if (next == nullptr) return S_OK;
    return access->elementFor (*next)->QueryInterface (__uuidof (IRawElementProviderFragment), (void**) out);
}

HRESULT STDMETHODCALLTYPE WinElement::get_FragmentRoot (IRawElementProviderFragmentRoot** out)
{
    if (out == nullptr) return E_INVALIDARG;
    *out = nullptr;
    if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    return access->root->QueryInterface (__uuidof (IRawElementProviderFragmentRoot), (void**) out);
}

namespace
{
// What changed, told to UI Automation (only while a screen reader listens, as JUCE).
void raise (IRawElementProviderSimple* p, EVENTID event)
{
    if (UiaClientsAreListening()) UiaRaiseAutomationEvent (p, event);
}
void raiseProperty (IRawElementProviderSimple* p, PROPERTYID property, VARIANT now)
{
    if (! UiaClientsAreListening()) { VariantClear (&now); return; }
    VARIANT was;
    VariantInit (&was);
    UiaRaiseAutomationPropertyChangedEvent (p, property, was, now);
    VariantClear (&now);
}

// A pattern of a view's: the view's element kept while it lives.
template <class I>
struct Pattern : Com<I>
{
    WinElement* e;
    explicit Pattern (WinElement* el) : e (el) { e->AddRef(); }
    ~Pattern() override { e->Release(); }
    bool valid() const { return e->valid(); }
    View& v() const { return *e->view; }
};

struct InvokeP : Pattern<IInvokeProvider>
{
    using Pattern::Pattern;
    HRESULT STDMETHODCALLTYPE Invoke() override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        if (! h::pressable (v())) return (HRESULT) UIA_E_NOTSUPPORTED;
        v().activate();
        if (valid()) raise (e, UIA_Invoke_InvokedEventId);
        return S_OK;
    }
};

struct ToggleP : Pattern<IToggleProvider>
{
    using Pattern::Pattern;
    HRESULT STDMETHODCALLTYPE Toggle() override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        // JUCE's: its toggle, else its press.
        const bool done = (h::togglable (v()) && v().toggle()) || (h::pressable (v()) && v().activate());
        if (! done) return (HRESULT) UIA_E_NOTSUPPORTED;
        if (valid())
        {
            VARIANT now;
            setInt (&now, v().tickState() > 0 ? ToggleState_On : ToggleState_Off);
            raiseProperty (e, UIA_ToggleToggleStatePropertyId, now);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ToggleState (ToggleState* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        *out = v().tickState() > 0 ? ToggleState_On : ToggleState_Off;
        return S_OK;
    }
};

struct ValueP : Pattern<IValueProvider>
{
    using Pattern::Pattern;
    HRESULT STDMETHODCALLTYPE SetValue (LPCWSTR words) override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        if (valueKindOf (v()) != ValueKind::number) return (HRESULT) UIA_E_NOTSUPPORTED;   // the others are read-only
        v().setNumberText (narrow (words));
        if (valid())
        {
            VARIANT now;
            setString (&now, valueOf (v()));
            raiseProperty (e, UIA_ValueValuePropertyId, now);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Value (BSTR* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        *out = SysAllocString (wide (valueOf (v())).c_str());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly (BOOL* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        *out = valueKindOf (v()) != ValueKind::number;
        return S_OK;
    }
};

struct RangeValueP : Pattern<IRangeValueProvider>
{
    using Pattern::Pattern;
    template <class F>
    HRESULT with (double* out, F f)
    {
        if (out == nullptr) return E_INVALIDARG;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        const auto n = v().number();
        if (! n) return (HRESULT) UIA_E_NOTSUPPORTED;
        *out = f (*n);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetValue (double x) override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        const auto n = v().number();
        if (! n) return (HRESULT) UIA_E_NOTSUPPORTED;
        if (x < n->minimum || x > n->maximum) return E_INVALIDARG;
        v().setNumber (x);
        if (valid())
        {
            VARIANT now;
            now.vt = VT_R8;
            now.dblVal = v().number().value_or (View::Number {}).value;
            raiseProperty (e, UIA_RangeValueValuePropertyId, now);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_Value (double* out) override { return with (out, [] (const View::Number& n) { return n.value; }); }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly (BOOL* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = FALSE;
        return valid() ? S_OK : (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE get_Maximum (double* out) override { return with (out, [] (const View::Number& n) { return n.maximum; }); }
    HRESULT STDMETHODCALLTYPE get_Minimum (double* out) override { return with (out, [] (const View::Number& n) { return n.minimum; }); }
    HRESULT STDMETHODCALLTYPE get_LargeChange (double* out) override { return get_SmallChange (out); }   // as JUCE's
    HRESULT STDMETHODCALLTYPE get_SmallChange (double* out) override { return with (out, [] (const View::Number& n) { return n.step; }); }
};

struct SelectionItemP : Pattern<ISelectionItemProvider>
{
    using Pattern::Pattern;
    bool radio() const { return v().role() == Role::radio; }
    HRESULT STDMETHODCALLTYPE AddToSelection() override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        if (radio())
        {
            v().activate();
            if (valid()) raise (e, UIA_SelectionItem_ElementSelectedEventId);
            return S_OK;
        }
        if (h::togglable (v())) v().toggle();   // JUCE's: its toggle, then its press
        if (valid() && h::pressable (v())) v().activate();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Select() override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        AddToSelection();
        if (valid() && ! radio())
            for (auto* other : e->access->root->heard())
                if (other != e->view && other->chosenState() > 0) other->toggle();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        if (! radio() && v().chosenState() > 0) v().toggle();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_IsSelected (BOOL* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        *out = radio() ? v().tickState() > 0 : v().chosenState() > 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SelectionContainer (IRawElementProviderSimple** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        // JUCE's: the row's parent, the window (its rows find no list above them).
        if (! radio()) return e->access->root->QueryInterface (__uuidof (IRawElementProviderSimple), (void**) out);
        return S_OK;
    }
};

struct ExpandCollapseP : Pattern<IExpandCollapseProvider>
{
    using Pattern::Pattern;
    HRESULT showMenu()
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        if (! v().activate()) return (HRESULT) UIA_E_NOTSUPPORTED;
        if (valid()) raise (e, v().expandedState() > 0 ? UIA_MenuOpenedEventId : UIA_MenuClosedEventId);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Expand() override { return showMenu(); }
    HRESULT STDMETHODCALLTYPE Collapse() override { return showMenu(); }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState (ExpandCollapseState* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        *out = v().expandedState() > 0 ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
        return S_OK;
    }
};

// ---- a text box's words: JUCE's UIATextProvider and its ranges ----

struct TextP;

struct TextRange : Com<ITextRangeProvider>
{
    TextP* owner;
    int start, end;
    TextRange (TextP* o, int s, int e);
    ~TextRange() override;
    bool valid() const;
    TextInput* in() const;
    std::u32string words() const { return h::charactersOf (in()->textIn ({ 0, in()->characterCount() })); }

    static h::Boundary boundaryOf (TextUnit u)
    {
        switch (u)
        {
            case TextUnit_Character: return h::Boundary::character;
            case TextUnit_Format: case TextUnit_Word: return h::Boundary::word;
            case TextUnit_Line: return h::Boundary::line;
            default: return h::Boundary::document;
        }
    }
    void setEnd (TextPatternRangeEndpoint which, int at)
    {
        if (which == TextPatternRangeEndpoint_Start) { if (end < at) end = at; start = at; }
        else { if (start > at) start = at; end = at; }
    }

    HRESULT STDMETHODCALLTYPE Clone (ITextRangeProvider** out) override;
    HRESULT STDMETHODCALLTYPE Compare (ITextRangeProvider* other, BOOL* out) override
    {
        if (out == nullptr || other == nullptr) return E_INVALIDARG;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        auto* o = static_cast<TextRange*> (other);
        *out = o->start == start && o->end == end;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CompareEndpoints (TextPatternRangeEndpoint which, ITextRangeProvider* other, TextPatternRangeEndpoint otherWhich, int* out) override
    {
        if (out == nullptr || other == nullptr) return E_INVALIDARG;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        auto* o = static_cast<TextRange*> (other);
        *out = (which == TextPatternRangeEndpoint_Start ? start : end) - (otherWhich == TextPatternRangeEndpoint_Start ? o->start : o->end);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ExpandToEnclosingUnit (TextUnit unit) override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        const auto t = words();
        const auto b = boundaryOf (unit);
        const int s = h::textBoundary (t, start, b, false, true, false);
        const int e = h::textBoundary (t, s, b, true, false, true);
        start = s;
        end = e;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE FindAttribute (TEXTATTRIBUTEID, VARIANT, BOOL, ITextRangeProvider** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        return valid() ? S_OK : (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE FindText (BSTR text, BOOL backward, BOOL ignoreCase, ITextRangeProvider** out) override;
    HRESULT STDMETHODCALLTYPE GetAttributeValue (TEXTATTRIBUTEID attribute, VARIANT* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        VariantInit (out);
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        if (attribute == UIA_IsReadOnlyAttributeId) setBool (out, in()->readOnly());
        else if (attribute == UIA_CaretPositionAttributeId)
        {
            const int caret = in()->caretIndex();
            setInt (out, caret == 0 ? CaretPosition_BeginningOfLine : caret == in()->characterCount() ? CaretPosition_EndOfLine : CaretPosition_Unknown);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetBoundingRectangles (SAFEARRAY** out) override;
    HRESULT STDMETHODCALLTYPE GetEnclosingElement (IRawElementProviderSimple** out) override;
    HRESULT STDMETHODCALLTYPE GetText (int maxLength, BSTR* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        auto t = in()->hidesText() ? h::charactersOf (String (std::string ((size_t) in()->characterCount(), '*'))) : words();
        const int s = std::clamp (start, 0, (int) t.size()), e = std::clamp (end, s, (int) t.size());
        t = t.substr ((size_t) s, (size_t) (e - s));
        if (maxLength >= 0 && (int) t.size() > maxLength) t.resize ((size_t) maxLength);
        *out = SysAllocString (wide (h::wordsOf (t)).c_str());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Move (TextUnit unit, int count, int* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        const auto t = words();
        const auto b = boundaryOf (unit);
        int moved = 0, at = h::textBoundary (t, start, b, false, true, false);
        for (; moved < std::abs (count); ++moved)
        {
            const int next = h::textBoundary (t, at, b, count > 0, false, count > 0);
            if (next == at) break;
            at = next;
        }
        *out = moved;
        ExpandToEnclosingUnit (unit);   // as JUCE's: from where it began
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE MoveEndpointByUnit (TextPatternRangeEndpoint which, TextUnit unit, int count, int* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = 0;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        const auto t = words();
        if (count == 0 || t.empty()) return S_OK;
        const auto b = boundaryOf (unit);
        int at = which == TextPatternRangeEndpoint_Start ? start : end, moved = 0;
        for (; moved < std::abs (count); ++moved)
        {
            const int next = h::textBoundary (t, at, b, count > 0, false, count > 0);
            if (next == at) break;
            at = next;
        }
        *out = moved;
        setEnd (which, at);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE MoveEndpointByRange (TextPatternRangeEndpoint which, ITextRangeProvider* other, TextPatternRangeEndpoint otherWhich) override
    {
        if (other == nullptr) return E_INVALIDARG;
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        auto* o = static_cast<TextRange*> (other);
        setEnd (which, otherWhich == TextPatternRangeEndpoint_Start ? o->start : o->end);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Select() override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        in()->chooseText ({});
        in()->chooseText ({ start, end });
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE AddToSelection() override { return Select(); }
    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override
    {
        if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        in()->chooseText ({});
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ScrollIntoView (BOOL) override { return valid() ? (HRESULT) UIA_E_NOTSUPPORTED : (HRESULT) UIA_E_ELEMENTNOTAVAILABLE; }
    HRESULT STDMETHODCALLTYPE GetChildren (SAFEARRAY** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = SafeArrayCreateVector (VT_UNKNOWN, 0, 0);
        return S_OK;
    }
};

struct TextP : Pattern<ITextProvider2>
{
    using Pattern::Pattern;
    void* also (REFIID id) override { return id == __uuidof (ITextProvider) ? static_cast<ITextProvider*> (this) : nullptr; }
    TextInput* in() const { return h::textOf (v()); }
    bool usable() const { return valid() && in() != nullptr; }

    HRESULT one (SAFEARRAY** out, int s, int e)
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (! usable()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        *out = SafeArrayCreateVector (VT_UNKNOWN, 0, 1);
        if (*out == nullptr) return E_OUTOFMEMORY;
        auto* r = new TextRange (this, s, e);
        LONG i = 0;
        SafeArrayPutElement (*out, &i, static_cast<IUnknown*> (r));
        r->Release();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSelection (SAFEARRAY** out) override
    {
        if (! usable()) return out == nullptr ? E_INVALIDARG : (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        const auto r = in()->chosenText();
        const int caret = in()->caretIndex();
        return r.isEmpty() ? one (out, caret, caret) : one (out, r.start, r.end);
    }
    HRESULT STDMETHODCALLTYPE GetVisibleRanges (SAFEARRAY** out) override
    {
        if (! usable()) return out == nullptr ? E_INVALIDARG : (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        return one (out, 0, in()->characterCount());
    }
    HRESULT STDMETHODCALLTYPE RangeFromChild (IRawElementProviderSimple*, ITextRangeProvider** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RangeFromPoint (UiaPoint p, ITextRangeProvider** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (! usable()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        const auto inWindow = e->access->inWindow (p.x, p.y);
        const auto area = e->access->window().areaOf (v());
        const int at = in()->indexAt ({ inWindow.x - area.x, inWindow.y - area.y });
        if (at > 0) *out = new TextRange (this, at, at);   // as JUCE's
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_DocumentRange (ITextRangeProvider** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (! usable()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        *out = new TextRange (this, 0, in()->characterCount());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_SupportedTextSelection (SupportedTextSelection* out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = SupportedTextSelection_Single;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE RangeFromAnnotation (IRawElementProviderSimple*, ITextRangeProvider** out) override
    {
        if (out == nullptr) return E_INVALIDARG;
        *out = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCaretRange (BOOL* active, ITextRangeProvider** out) override
    {
        if (out == nullptr || active == nullptr) return E_INVALIDARG;
        *out = nullptr;
        if (! usable()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
        *active = e->access->window().focused() == &v();
        const int caret = in()->caretIndex();
        *out = new TextRange (this, caret, caret);
        return S_OK;
    }
};

TextRange::TextRange (TextP* o, int s, int e) : owner (o), start (s), end (e) { owner->AddRef(); }
TextRange::~TextRange() { owner->Release(); }
bool TextRange::valid() const { return owner->usable(); }
TextInput* TextRange::in() const { return owner->in(); }

HRESULT STDMETHODCALLTYPE TextRange::Clone (ITextRangeProvider** out)
{
    if (out == nullptr) return E_INVALIDARG;
    *out = nullptr;
    if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    *out = new TextRange (owner, start, end);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextRange::FindText (BSTR text, BOOL backward, BOOL ignoreCase, ITextRangeProvider** out)
{
    if (out == nullptr) return E_INVALIDARG;
    *out = nullptr;
    if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    auto all = words();
    const int s = std::clamp (start, 0, (int) all.size()), e = std::clamp (end, s, (int) all.size());
    auto here = all.substr ((size_t) s, (size_t) (e - s));
    auto wanted = h::charactersOf (narrow (text));
    if (ignoreCase)
    {
        const auto lower = [] (std::u32string& t) { for (auto& c : t) c = (char32_t) towlower ((wint_t) c); };
        lower (here);
        lower (wanted);
    }
    // As JUCE's: the place found within the range, counted from the words' start.
    const auto at = backward ? here.rfind (wanted) : here.find (wanted);
    if (at != std::u32string::npos) *out = new TextRange (owner, (int) at, (int) at + (int) wanted.size());
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextRange::GetBoundingRectangles (SAFEARRAY** out)
{
    if (out == nullptr) return E_INVALIDARG;
    *out = nullptr;
    if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    auto& access = *owner->e->access;
    const auto area = access.window().areaOf (owner->v());
    const auto rects = in()->textAreas ({ start, end });
    *out = SafeArrayCreateVector (VT_R8, 0, 4 * (ULONG) rects.size());
    if (*out == nullptr) return E_OUTOFMEMORY;
    if (! rects.empty())
    {
        double* d = nullptr;
        if (FAILED (SafeArrayAccessData (*out, (void**) &d))) return E_FAIL;
        for (size_t i = 0; i < rects.size(); ++i)
        {
            const auto r = access.onScreen ({ rects[i].x + area.x, rects[i].y + area.y, rects[i].w, rects[i].h });
            d[i * 4] = r.left;
            d[i * 4 + 1] = r.top;
            d[i * 4 + 2] = r.right - r.left;
            d[i * 4 + 3] = r.bottom - r.top;
        }
        SafeArrayUnaccessData (*out);
    }
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextRange::GetEnclosingElement (IRawElementProviderSimple** out)
{
    if (out == nullptr) return E_INVALIDARG;
    *out = nullptr;
    if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    return owner->e->QueryInterface (__uuidof (IRawElementProviderSimple), (void**) out);
}
} // namespace

// The patterns JUCE's carrier gave a view (AccessibilityNativeHandle::GetPatternProvider).
HRESULT STDMETHODCALLTYPE WinElement::GetPatternProvider (PATTERNID pattern, IUnknown** out)
{
    if (out == nullptr) return E_INVALIDARG;
    *out = nullptr;
    if (! valid()) return (HRESULT) UIA_E_ELEMENTNOTAVAILABLE;
    const auto& v = *view;
    IUnknown* p = nullptr;
    switch (pattern)
    {
        case UIA_TextPatternId: case UIA_TextPattern2Id:
            if (h::textOf (v) != nullptr) p = static_cast<ITextProvider2*> (new TextP (this));
            break;
        case UIA_ValuePatternId:
            if (valueKindOf (v) != ValueKind::none) p = new ValueP (this);
            break;
        case UIA_RangeValuePatternId:
            if (valueKindOf (v) == ValueKind::number && h::ranged (v)) p = new RangeValueP (this);
            break;
        case UIA_TogglePatternId:
            if (h::checkable (v) && (h::togglable (v) || h::pressable (v))) p = new ToggleP (this);
            break;
        case UIA_SelectionItemPatternId:
            if (v.chosenState() >= 0 || v.role() == Role::radio) p = new SelectionItemP (this);
            break;
        case UIA_InvokePatternId:
            if (h::pressable (v)) p = new InvokeP (this);
            break;
        case UIA_ExpandCollapsePatternId:
            if (showsMenu (v) && v.expandedState() >= 0) p = new ExpandCollapseP (this);
            break;
        default: break;
    }
    *out = p;
    return S_OK;
}

// ---- WindowsAccess ----

WindowsAccess::WindowsAccess (WindowsWindow& w) : impl (std::make_unique<Impl> (w))
{
    impl->root = new WinRoot();
    impl->root->access = impl.get();
}

WindowsAccess::~WindowsAccess()
{
    for (auto& [view, e] : impl->elements)
    {
        e->view = nullptr;
        e->access = nullptr;
        UiaDisconnectProvider (e);
        e->Release();
    }
    impl->elements.clear();
    impl->root->access = nullptr;
    UiaDisconnectProvider (impl->root);
    impl->root->Release();
}

bool WindowsAccess::answer (uintptr_t wParam, intptr_t lParam, intptr_t& result)
{
    if ((long) lParam != (long) UiaRootObjectId || impl->hwnd() == nullptr) return false;
    result = (intptr_t) UiaReturnRawElementProvider (impl->hwnd(), (WPARAM) wParam, (LPARAM) lParam, impl->root);
    return true;
}

void* WindowsAccess::root() { return static_cast<IRawElementProviderFragmentRoot*> (impl->root); }

void* WindowsAccess::elementFor (View& v) { return static_cast<IRawElementProviderFragment*> (impl->elementFor (v)); }

void WindowsAccess::gone (View& v)
{
    const auto it = impl->elements.find (&v);
    if (it == impl->elements.end()) return;
    auto* e = it->second;
    impl->elements.erase (it);
    e->view = nullptr;
    e->access = nullptr;
    UiaDisconnectProvider (e);
    e->Release();
    raise (impl->root, UIA_LayoutInvalidatedEventId);   // as JUCE's elementDestroyed
}

// What changed, told as JUCE's notifyAccessibilityEvent told it on Windows.
void WindowsAccess::heard (View& v, WindowSystem::Heard what)
{
    if (! UiaClientsAreListening()) return;
    using H = WindowSystem::Heard;
    auto* e = impl->elementFor (v);
    switch (what)
    {
        case H::described:
        {
            VARIANT now;
            setString (&now, v.heardTitle());
            raiseProperty (e, UIA_NamePropertyId, now);
            break;
        }
        case H::value:
        {
            if (h::checkable (v))
            {
                VARIANT now;
                setInt (&now, v.tickState() > 0 ? ToggleState_On : ToggleState_Off);
                raiseProperty (e, UIA_ToggleToggleStatePropertyId, now);
            }
            if (valueKindOf (v) != ValueKind::none)
            {
                VARIANT now;
                if (v.role() == Role::slider)
                {
                    now.vt = VT_R8;
                    now.dblVal = v.number().value_or (View::Number {}).value;
                    raiseProperty (e, UIA_RangeValueValuePropertyId, now);
                }
                else
                {
                    setString (&now, valueOf (v));
                    raiseProperty (e, UIA_ValueValuePropertyId, now);
                }
            }
            break;
        }
        case H::text: raise (e, UIA_Text_TextChangedEventId); break;
        case H::textChosen: raise (e, UIA_Text_TextSelectionChangedEventId); break;
        case H::rowsChosen: raise (e, UIA_SelectionItem_ElementSelectedEventId); break;
        case H::structure: case H::shown: raise (impl->root, UIA_LayoutInvalidatedEventId); break;
        case H::focus: raise (e, UIA_AutomationFocusChangedEventId); break;
    }
}
} // namespace kf::ui
