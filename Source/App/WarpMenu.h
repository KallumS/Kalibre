/*
    WarpMenu - an audio clip's Warp menu (0022, 0219): how it follows the
    song's tempo, the file's own tempo, a marker at the cursor, and Texture's
    grains, asked for with two sliders inside the main window (0002).
*/

#pragma once

#include "Controller.h"
#include "Menu.h"

namespace kal
{

const char* warpLabel (WarpMode);   // written on the clip after its name: "beats"

kf::ui::Menu warpMenu (Controller&, Id clip);

// Texture's Grain Size and Randomness: one undo step, once Set is clicked.
void askTexture (Controller&, Id clip);

} // namespace kal
