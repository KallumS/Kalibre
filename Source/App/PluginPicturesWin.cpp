// Windows' reading of the screen for a plug-in's picture (decision 0138): the
// window asked to draw itself, child windows and DirectX included
// (PrintWindow, PW_RENDERFULLCONTENT), or the screen where it's shown.

#include "Maths.h"
#include "PluginPictures.h"

#include <windows.h>

#include <vector>

#ifndef PW_RENDERFULLCONTENT
 #define PW_RENDERFULLCONTENT 0x00000002
#endif

namespace kal::pictures
{
namespace
{
// A bitmap's pixels as an opaque kf::draw::Image: Windows keeps them blue, green, red.
kf::draw::Image fromBitmap (HDC dc, HBITMAP bmp, int w, int h)
{
    BITMAPINFO bi {};
    bi.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;   // top row first
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    std::vector<std::uint8_t> bits ((size_t) w * (size_t) h * 4);
    if (GetDIBits (dc, bmp, 0, (UINT) h, bits.data(), &bi, DIB_RGB_COLORS) == 0) return {};
    kf::draw::Image out (w, h, false);
    auto& px = out.edit();
    for (size_t i = 0; i < px.pixels.size(); ++i)
    {
        const auto* p = bits.data() + i * 4;
        px.pixels[i] = 0xff000000u | ((uint32_t) p[2] << 16) | ((uint32_t) p[1] << 8) | (uint32_t) p[0];
    }
    return out;
}

kf::draw::Image capture (HWND hwnd, juce::Rectangle<int> area, bool fromScreen)
{
    HDC windowDc = GetDC (fromScreen ? nullptr : hwnd);
    if (windowDc == nullptr) return {};
    RECT client {};
    GetClientRect (hwnd, &client);
    const int cw = client.right - client.left, ch = client.bottom - client.top;
    HDC mem = CreateCompatibleDC (windowDc);
    HBITMAP bmp = CreateCompatibleBitmap (windowDc, cw, ch);
    auto old = SelectObject (mem, bmp);
    bool ok = false;
    if (fromScreen)
    {
        POINT origin { 0, 0 };
        ClientToScreen (hwnd, &origin);
        ok = BitBlt (mem, 0, 0, cw, ch, windowDc, origin.x, origin.y, SRCCOPY) != 0;
    }
    else ok = PrintWindow (hwnd, mem, PW_CLIENTONLY | PW_RENDERFULLCONTENT) != 0;
    SelectObject (mem, old);
    kf::draw::Image whole = ok ? fromBitmap (mem, bmp, cw, ch) : kf::draw::Image();
    DeleteObject (bmp);
    DeleteDC (mem);
    ReleaseDC (fromScreen ? nullptr : hwnd, windowDc);
    if (whole.isNull()) return {};
    return whole.clipped (area.getX(), area.getY(), area.getWidth(), area.getHeight());
}
} // namespace

kf::draw::Image grabNativeIn (void* window, kf::draw::IntRect a, int windowWidth)
{
    auto hwnd = (HWND) window;
    if (hwnd == nullptr) return {};
    RECT client {};
    GetClientRect (hwnd, &client);
    // Where it is in the window, in the window's own pixels.
    const double ratio = windowWidth > 0 ? (double) (client.right - client.left) / (double) windowWidth : 1.0;
    const juce::Rectangle<int> area (kf::roundToInt (a.x * ratio), kf::roundToInt (a.y * ratio), kf::roundToInt (a.w * ratio), kf::roundToInt (a.h * ratio));
    auto img = capture (hwnd, area, false);
    if (img.isNull() || looksBlank (img)) img = capture (hwnd, area, true);   // the window is in front of everything
    return img;
}

kf::draw::Image grabNative (juce::Component& c)
{
    auto* peer = c.getPeer();
    if (peer == nullptr || ! c.isShowing()) return {};
    auto& top = peer->getComponent();
    const auto r = top.getLocalArea (&c, c.getLocalBounds());
    return grabNativeIn (peer->getNativeHandle(), { r.getX(), r.getY(), r.getWidth(), r.getHeight() }, top.getWidth());
}

kf::draw::Image grabNativeView (void* handle)
{
    auto hwnd = (HWND) handle;
    if (hwnd == nullptr || ! IsWindowVisible (hwnd)) return {};
    RECT client {};
    GetClientRect (hwnd, &client);
    const juce::Rectangle<int> area (0, 0, client.right - client.left, client.bottom - client.top);
    auto img = capture (hwnd, area, false);
    if (img.isNull() || looksBlank (img)) img = capture (hwnd, area, true);   // the window is in front of everything
    return img;
}

} // namespace kal::pictures
