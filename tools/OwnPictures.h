// The tools' pictures drawn as Kalibre's own windows draw (0199 layer 7, piece 8,
// step e): a view held in a window of Kalibre's own, never on the screen, drawn
// by the system's own canvas into a picture and written as a PNG. In place of
// JUCE's createComponentSnapshot and PNGImageFormat.
#pragma once

#include "Draw.h"
#include "Files.h"
#include "Image.h"
#include "Maths.h"
#include "Messages.h"
#include "Ui.h"
#include "Window.h"

#include <cstdio>
#include <optional>

namespace kal::render
{
// What `v` shows (only `part` of it, in its own places, if given), at `scale`
// pixels a point. A view not in a window is put in one of its own for it, its
// size as it is.
inline kf::draw::Image pictureOf (kf::ui::View& v, float scale, std::optional<kf::draw::IntRect> part = {})
{
    std::optional<kf::ui::Window> own;
    auto* w = kf::ui::Window::holding (v);
    if (w == nullptr)
    {
        own.emplace (v);
        own->setSize ((float) v.getWidth(), (float) v.getHeight());
        w = &*own;
    }
    auto a = w->areaOf (v);
    if (part)
        a = kf::draw::Rect (a.x + (float) part->x, a.y + (float) part->y, (float) part->w, (float) part->h)
                .getIntersection (a);
    const int pw = kf::largest (1, kf::roundToInt (a.w)), ph = kf::largest (1, kf::roundToInt (a.h));
    return kf::draw::Image::drawn (pw, ph, scale, [&] (kf::draw::Canvas& c)
    {
        kf::draw::Moved moved (c, a.x, a.y);
        w->paint (moved, a);
    });
}

// The picture written as `file` (a PNG), and said.
inline bool writePng (const kf::draw::Image& image, const kf::File& file)
{
    const auto png = image.png();
    file.deleteFile();
    const bool ok = ! png.empty() && file.replaceWithData (png.data(), png.size());
    std::printf (ok ? "wrote %s\n" : "couldn't write %s\n", file.getFullPathName().toRawUTF8());
    return ok;
}

// The two at once, after the loop has had `settleMs` to draw what's waiting.
inline bool shoot (kf::ui::View& v, float scale, const kf::File& file, int settleMs = 50)
{
    kf::messages::runDispatchLoopUntil (settleMs);
    return writePng (pictureOf (v, scale), file);
}
} // namespace kal::render
