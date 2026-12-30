--[[
 * ReaScript Name: Starting Blocks Notation
 * Description:    A catalogue of the smallest useful pieces of music - chords,
 *                 arpeggios, runs, melodic steps and leaps - picked by key,
 *                 scale and scale degree, read as notation, and put into the
 *                 project as MIDI.
 *
 * About:          Pick a key. Pick a degree of it. Pick a block. Read it on the
 *                 staff. Then insert it at the edit cursor, write it out as a
 *                 .mid, or audition it.
 *
 *                 The window shows notation and nothing else - there is no
 *                 piano roll in it. What leaves for REAPER is still MIDI.
 *
 *                 Needs ReaImGui, from the ReaTeam Extensions repository.
 * Author:         Kallum Shah
 * Links:          https://github.com/KallumS/Starting-Blocks-Notation
 * Version:        1.7
 * Provides:
 *   sb_window.lua
 *   sb_engine.lua
 *   sb_midi.lua
 *   sb_place.lua
 *   sb_notate.lua
 *   sb_draw.lua
 *   sb_look.lua
 *   sb_glyphs.lua
 *   sb_glyphs-OFL.txt
--]]

local HERE = ({ reaper.get_action_context() })[2]:match("^(.*[/\\])")

-- The window is sb_window.lua's, and Starting Blocks' too: it is edited there
-- and copied in (0022). What is here is what makes this app this one: its name
-- and its page of music.

------------------------------------------------------------------------------
-- The page
------------------------------------------------------------------------------

local function preview(w)
  local ImGui, E, Place, st, ui = w.ImGui, w.E, w.Place, w.st, w.ui
  local shade, SELECTED = w.shade, w.SELECTED
  local Notate = dofile(HERE .. "sb_notate.lua")
  local Draw   = dofile(HERE .. "sb_draw.lua")
  Draw.setNotate(Notate)
  Draw.setGlyphs(dofile(HERE .. "sb_glyphs.lua"))

  -- The page is drawn rather than composed of widgets. The dark end of the same
  -- cool ramp is the paper; the music is set on it in a near-white ink.
  --
  -- **The notes are not in the accent here, and that is the one place this
  -- scheme parts company with the app it came from.** There, a note was a yellow
  -- bar in a roll and sharing the accent with a chosen button cost nothing. Here
  -- a note is a glyph with a stem, a hook and sometimes an accidental in front
  -- of it, and a page of yellow ones is not music anyone can read. So the ink is
  -- ink, and the accent is spent on the single thing that is switched on: the
  -- note the playhead is inside while an audition runs. Yellow still means "this
  -- one, now" - there is simply one of it on the page rather than forty.

  -- How big a staff space is, in pixels. Everything on the page is a fraction of
  -- this one number.
  local SPACE       = 10

  -- Two papers, because a page of music is the one thing in this window someone
  -- might reasonably want the other way round. Notation has been black on white
  -- for five hundred years, and a dark page is this app's house style rather
  -- than the natural state of the thing - so both are offered, and the choice is
  -- remembered.
  --
  -- The light paper is an off-white, not white: in a dark window a white page
  -- glares (Apple's Dark Mode page asks for white backgrounds to be softened).
  -- It is the dark page's music turned over - the same #E8EBEF - and the staff
  -- lines are the dark page's too, 3:1 or more on either paper, as anything that
  -- carries meaning should be.
  --
  -- Only the page turns over. The window keeps its own chrome either way: this
  -- is a sheet of paper laid on the desk, not a second theme for the app, and a
  -- light-grey control panel is not a thing anybody asked for.
  --
  -- The accent on white is the same yellow taken down by `shade` rather than a
  -- fourth colour, for the same reason the hover and held states are: a
  -- saturated yellow is invisible on white, and a new colour would be a change
  -- to a scheme that is settled.
  local PAGES = {
    dark  = { paper = 0x111419FF, music = 0xE8EBEFFF, staff = 0x6E7683FF },
    light = { paper = 0xE8EBEFFF, music = 0x14171CFF, staff = 0x6E7683FF },
  }
  PAGES.dark.accent  = SELECTED
  PAGES.light.accent = shade(SELECTED, -0.45)   -- #8C8500, 3.2:1 on the paper

  -- `sb_draw.lua` draws through a pen rather than through ImGui, so this is the
  -- only place in the notation that knows ReaImGui exists. The same four calls
  -- backed by an SVG writer are what `tools/preview_page.lua` renders with, so
  -- what that tool prints is this page and not a picture of it.
  local penFont

  -- Whether this ReaImGui can size text on demand. Asked once, through a pcall,
  -- because the answer is a missing key and the shim is entitled to raise on one
  -- rather than return nil - the same reason the README tells anyone on an older
  -- ReaImGui which line to edit.
  local hasTextEx
  local function sizedText()
    if hasTextEx == nil then
      local got, fn = pcall(function() return ImGui.DrawList_AddTextEx end)
      hasTextEx = got and type(fn) == "function"
    end
    return hasTextEx
  end

  local function penFor(dl)
    return {
      line = function(x1, y1, x2, y2, col, th)
        ImGui.DrawList_AddLine(dl, x1, y1, x2, y2, col, th or 1)
      end,
      -- Any simple polygon, concave or not: Bravura's outlines are not convex,
      -- and the concave fill is in every ReaImGui that speaks the 0.9 API.
      poly = function(pts, col)
        ImGui.DrawList_AddConcavePolyFilled(dl, reaper.new_array(pts), col)
      end,
      circle = function(x, y, r, col, filled)
        if filled then
          ImGui.DrawList_AddCircleFilled(dl, x, y, r, col)
        else
          ImGui.DrawList_AddCircle(dl, x, y, r, col, 0, math.max(1, r * 0.4))
        end
      end,
      text = function(x, y, col, str, size, center)
        str = tostring(str)
        -- A figure on a staff wants to be sized against the staff, not against
        -- the window's font. AddTextEx takes a size; where a build has no such
        -- call the plain one still puts the right character in the right place,
        -- so the page degrades to the wrong size rather than to nothing.
        local tw, th = ImGui.CalcTextSize(w.ctx, str)
        if penFont and sizedText() then
          local scale = size / math.max(th, 1)
          ImGui.DrawList_AddTextEx(dl, penFont, size,
            x - (center and tw * scale / 2 or 0), y - size / 2, col, str)
        else
          ImGui.DrawList_AddText(dl, x - (center and tw / 2 or 0), y - th / 2, col, str)
        end
      end,
    }
  end

  -- The page, laid out for the width it has been given and drawn at `SPACE`.
  -- The document is kept between frames: it is the same answer until the block
  -- or the width changes, and rebuilding it sixty times a second to draw the
  -- same thing would be work for nothing.
  local function notation(block, width)
    local dl   = ImGui.GetWindowDrawList(w.ctx)
    local x, y = ImGui.GetCursorScreenPos(w.ctx)

    if block and (not ui.doc or ui.docWidth ~= width) then
      ui.doc = Notate.layout(block, {
        barBeats = st.barBeats,
        tsNum    = ui.tsNum,
        tsDen    = ui.tsDen,
        ctx      = ui.key,
        grid     = Notate.gridFor(E, st),
        width    = width / SPACE,
      })
      ui.docWidth = width
    end

    local doc    = block and ui.doc or nil
    local height = doc and Draw.height(doc, SPACE) or (6 * SPACE)
    ImGui.InvisibleButton(w.ctx, "##page", width, height)
    local page = PAGES[ui.light and "light" or "dark"]
    ImGui.DrawList_AddRectFilled(dl, x, y, x + width, y + height, page.paper, 3)
    if not doc then return end

    -- While an audition runs, the note it is inside takes the accent. There is
    -- one of these on the page at a time, which is the whole reason a page of
    -- notation can afford to spend the accent on it.
    local at = ui.playhead and (ui.playhead * doc.totalTicks) or nil
    local function playing(el)
      return at and el.abs and at >= el.abs and at < el.abs + el.ticks
    end

    Draw.page(penFor(dl), doc, x + 1.4 * SPACE, y, SPACE,
              { ink = page.music, staff = page.staff,
                ground = page.paper, accent = page.accent },
              { highlight = Place.previewRunning() and playing or nil })
  end

  return {
    -- Black on white rather than white on black. A preference about paper, so
    -- it is on `ui`, and saved beside the block's settings.
    flags = { "light" },

    -- One font, attached once, so the figures on the staff can be sized against
    -- the staff rather than against whatever the window's own font happens to be.
    start = function()
      penFont = ImGui.CreateFont("sans-serif", 16)
      ImGui.Attach(w.ctx, penFont)
    end,

    -- The key the page is engraved in, and the page itself. Both are a pure
    -- function of the state, so both are worked out when it changes: how to
    -- spell the block and in what signature, and the last engraved page.
    rebuilt = function()
      ui.key = Notate.context(E, st)
      ui.doc = nil
    end,

    draw = function(block, width) notation(block, math.max(220, width)) end,

    -- The paper, on the line under the page it turns over. It takes the accent
    -- when it is on, like every other switched-on thing in the window.
    controls = function()
      w.flowNext("Light Page", 96)
      if w.pick("Light Page", ui.light, 96) then ui.light = not ui.light end
      w.tip("Dark music on a light page, the way it would be printed. Only the " ..
            "page changes — the window keeps its own colours.")
    end,
  }
end

dofile(HERE .. "sb_window.lua")({
  title   = "Starting Blocks Notation",
  section = "StartingBlocksNotation",
  preview = preview,
})
