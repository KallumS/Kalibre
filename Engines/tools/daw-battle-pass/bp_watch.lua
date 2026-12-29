-- Kalibre's version (decision 0112 in Kalibre): the battle pass's own file,
-- with what the musician sees said in Kalibre's words (song, clip, section,
-- cursor, plug-in, Kalibre) and REAPER's own features taken out. The rules
-- are unchanged. tools/update_engines.py says when the original changes.
--[[ DAW Battle Pass - watching REAPER, and putting rewards into it.

     Everything here talks to REAPER, and nothing here touches ImGui, so
     tests/test_watch.lua can run it against a mocked reaper. The mock is
     written from the API documentation's signatures, not from this file.

     Three jobs:

       - Is anyone there? `signals` reads the mouse, the project's change
         count, the transport and the edit cursor, and says whether anything
         happened. With the js_ReaScriptAPI extension it also checks that
         REAPER is the app in front, and reads the keyboard; without it, it
         still works, a little more trusting.
       - What changed? `scan` compares the project with what it saw last time
         and reports new tracks, items, plugins, MIDI notes, recorded takes and
         markers. Things are known by their GUIDs, and an item's notes by
         their hash, so undo and redo, or switching project tabs, never
         count the same thing twice.
       - Rewards into the project: an idea's MIDI at the edit cursor, an
         arrangement as regions, a seed's tempo.

     A REAPER extension the user may not have (js_ReaScriptAPI, SWS) is only
     ever reached through `ext`, which asks rather than assumes.
]]

local W = {}

W.OK, W.NOTHING, W.NO_TRACK = 0, 1, 2

local SEP = package.config:sub(1, 1)

-- An extension's function, or nil if it is not installed. Looked up with
-- rawget-style care: reaper is a plain table in REAPER, and the test mock
-- answers nil for these names only.
local function ext(name) return reaper[name] end
W.ext = ext

function W.init(G) W.G = G; return W end

------------------------------------------------------------------------------
-- Files
------------------------------------------------------------------------------

function W.dataDir() return reaper.GetResourcePath() .. SEP .. "Data" .. SEP .. "DAW Battle Pass" end
function W.savePath() return W.dataDir() .. SEP .. "progress.lua" end
function W.pluginListPath() return W.dataDir() .. SEP .. "My Plugins.txt" end

local function readFile(path)
  local f = io.open(path, "rb")
  if not f then return nil end
  local s = f:read("a")
  f:close()
  return s
end
W.readFile = readFile

-- Writes a file and reads it back: true only when every byte is there. A full
-- disk lets a file open, and says so (or doesn't) only when written or closed.
local function writeChecked(path, data)
  local f, err = io.open(path, "wb")
  if not f then return false, err end
  local wrote, werr = f:write(data)
  local closed, cerr = f:close()
  if not wrote or not closed then return false, werr or cerr end
  if readFile(path) ~= data then return false, "the file did not read back as written" end
  return true
end

-- Puts one file in another's place. Windows won't rename over a file that is
-- there, so there it goes first.
local function swap(from, to)
  local ok, err = os.rename(from, to)
  if ok then return true end
  os.remove(to)
  ok, err = os.rename(from, to)
  return ok and true or false, err
end

-- Copies beside the save, newest first: the save before this one, the one
-- this session began with, and the one the session before began with (0020).
local BACKUPS = { ".bak", ".bak2", ".bak3" }
W.BACKUPS = BACKUPS

-- Written beside the old file, read back, and only then swapped in, so a
-- crash or a full disk never costs progress. The old save becomes .bak only
-- if it is good: a damaged one never pushes out a good backup. Returns false
-- and why when it could not be written; the old save is then still there.
function W.writeAtomic(path, data)
  reaper.RecursiveCreateDirectory(W.dataDir(), 0)
  local tmp = path .. ".tmp"
  local ok, err = writeChecked(tmp, data)
  if ok and not W.G.deserialize(data) then ok, err = false, "the progress could not be read back" end
  if not ok then os.remove(tmp); return false, err end
  local old = readFile(path)
  if old and (old == W.lastGood or W.G.deserialize(old)) then
    ok, err = swap(path, path .. BACKUPS[1])
    if not ok then os.remove(tmp); return false, err end
  end
  ok, err = swap(tmp, path)
  if not ok then return false, err end
  W.lastGood = data
  return true
end

-- A good save, kept as this session's start; the last session's moves along.
local function keepSession(path, good)
  if readFile(path .. BACKUPS[2]) == good then return end
  local tmp = path .. BACKUPS[2] .. ".tmp"
  if not writeChecked(tmp, good) then os.remove(tmp); return end
  if readFile(path .. BACKUPS[2]) then swap(path .. BACKUPS[2], path .. BACKUPS[3]) end
  swap(tmp, path .. BACKUPS[2])
end

-- The saved state, the newest good backup if the save is damaged or gone, or
-- nil. A damaged file is copied aside, so nothing is ever lost silently.
function W.loadState(G)
  local path = W.savePath()
  local main = readFile(path)
  local st = G.deserialize(main)
  if st then
    W.lastGood = main
    keepSession(path, main)
    return st, "loaded"
  end
  if main and main ~= "" then
    writeChecked(path .. ".damaged-" .. os.time(), main)
  end
  for _, b in ipairs(BACKUPS) do
    st = G.deserialize(readFile(path .. b))
    if st then return st, "backup" end
  end
  return nil, main and "damaged" or "new"
end

------------------------------------------------------------------------------
-- Plugins
------------------------------------------------------------------------------

local PLUGIN_FILE_HELP = [[
# DAW Battle Pass - your plug-ins
#
# Quests can ask you to use particular plug-ins. By default the battle pass
# picks them from every plug-in Kalibre knows about. To choose for yourself,
# write one plug-in name per line below (just the name, e.g. Serum or
# Pro-Q 3) and save this file. Lines starting with # are ignored.
# Leave it with no names to go back to using everything installed.

]]

function W.ensurePluginFile()
  local path = W.pluginListPath()
  if not reaper.file_exists(path) then
    reaper.RecursiveCreateDirectory(W.dataDir(), 0)
    local f = io.open(path, "wb")
    if f then f:write(PLUGIN_FILE_HELP); f:close() end
  end
  return path
end

-- The user's own list: one name a line, # for comments.
function W.parsePluginList(text)
  local G = W.G
  local out, seen = {}, {}
  for line in (text or ""):gmatch("[^\r\n]+") do
    line = line:gsub("^%s+", ""):gsub("%s+$", "")
    if line ~= "" and line:sub(1, 1) ~= "#" then
      local norm, display, instrument = G.normFx(line)
      if norm ~= "" and not seen[norm] then
        seen[norm] = true
        out[#out + 1] = { norm = norm, display = display, instrument = instrument }
      end
    end
  end
  return out
end

-- Everything REAPER has scanned, bar JSFX and video processors (hundreds of
-- utilities nobody wants a quest about), each name once however many formats
-- it comes in.
function W.installedPlugins()
  local G = W.G
  local out, seen = {}, {}
  if not reaper.EnumInstalledFX then return out end
  local i = 0
  while i < 20000 do
    local ok, name = reaper.EnumInstalledFX(i)
    if not ok then break end
    local prefix = name:match("^(%u+%d?i?):")
    if prefix and prefix ~= "JS" and not name:find("^Video processor") then
      local norm, display, instrument = G.normFx(name)
      if norm ~= "" and not seen[norm] then
        seen[norm] = true
        out[#out + 1] = { norm = norm, display = display, instrument = instrument }
      end
    end
    i = i + 1
  end
  return out
end

-- The user's list when it has any names in it, everything installed when not.
function W.plugins()
  local own = W.parsePluginList(readFile(W.pluginListPath()))
  if #own > 0 then return own, "your list" end
  return W.installedPlugins(), "everything installed"
end

------------------------------------------------------------------------------
-- Is anyone there?
------------------------------------------------------------------------------

function W.new()
  return { proj = nil, file = nil, scc = nil, play = nil, mx = nil, my = nil, cursor = nil,
           tracks = {}, fx = {}, items = {}, notes = 0, noteItems = {}, markers = 0,
           nextScan = 0, scannedScc = nil, recUntil = 0, keysAt = 0 }
end

-- With js_ReaScriptAPI: is the window in front REAPER's (its main window, or
-- anything it owns - FX windows, the MIDI editor, this script's own window)?
-- Without it, nil: we cannot tell, so the mouse is trusted.
function W.reaperInFront()
  local fg, parent = ext("JS_Window_GetForeground"), ext("JS_Window_GetParent")
  if not fg or not parent then return nil end
  local main = reaper.GetMainHwnd()
  local w = fg()
  for _ = 1, 12 do
    if not w then break end
    if w == main then return true end
    w = parent(w)
  end
  local title = fg() and ext("JS_Window_GetTitle") and ext("JS_Window_GetTitle")(fg()) or ""
  if title:find("REAPER") or title:find("Battle Pass") then return true end
  return false
end

-- { input, playing, recording, project } for the game's clock.
-- `own` is true when the mouse is busy in the battle pass's own window.
function W.signals(w, tp, own)
  local input = own and true or false
  local proj = reaper.EnumProjects(-1)
  local scc = reaper.GetProjectStateChangeCount(proj)
  if w.scc and scc ~= w.scc then input = true end
  w.scc = scc

  local play = reaper.GetPlayState()
  if w.play and play ~= w.play then input = true end
  w.play = play
  local recording = play & 4 == 4
  if recording then w.recUntil = tp + 3 end

  local cursor = reaper.GetCursorPosition()
  if w.cursor and cursor ~= w.cursor then input = true end
  w.cursor = cursor

  local front = W.reaperInFront()
  local mx, my = reaper.GetMousePosition()
  if w.mx and (mx ~= w.mx or my ~= w.my) and front ~= false then input = true end
  w.mx, w.my = mx, my

  local keys = ext("JS_VKeys_GetState")
  if keys and front ~= false and tp >= w.keysAt then
    w.keysAt = tp + 0.25
    local state = keys(tp - 1)
    if type(state) == "string" and state:find("\1") then input = true end
  end

  return { input = input, playing = play & 1 == 1, recording = recording, project = W.projectName(proj) }
end

function W.projectName(proj)
  local name = reaper.GetProjectName(proj, "")
  if not name or name == "" then return "(unsaved song)" end
  return (name:gsub("%.[Rr][Pp][Pp]$", ""))
end

------------------------------------------------------------------------------
-- What changed?
------------------------------------------------------------------------------

local function fxName(track, i)
  local _, orig = reaper.TrackFX_GetNamedConfigParm(track, i, "fx_name")
  if orig and orig ~= "" then return orig end
  local _, name = reaper.TrackFX_GetFXName(track, i, "")
  return name or ""
end

-- Everything in the project now: track GUIDs, FX GUIDs (with names), item
-- GUIDs, the MIDI note count (in all, and item by item with a hash of the
-- notes) and the marker count.
local function survey(proj)
  local now = { tracks = {}, fx = {}, items = {}, notes = 0, noteItems = {}, markers = 0 }
  local function trackFx(tr)
    for i = 0, reaper.TrackFX_GetCount(tr) - 1 do
      local g = reaper.TrackFX_GetFXGUID(tr, i)
      if g then now.fx[g] = { track = tr, index = i } end
    end
  end
  trackFx(reaper.GetMasterTrack(proj))
  for t = 0, reaper.CountTracks(proj) - 1 do
    local tr = reaper.GetTrack(proj, t)
    now.tracks[reaper.GetTrackGUID(tr)] = true
    trackFx(tr)
  end
  for i = 0, reaper.CountMediaItems(proj) - 1 do
    local item = reaper.GetMediaItem(proj, i)
    local _, g = reaper.GetSetMediaItemInfo_String(item, "GUID", "", false)
    now.items[g] = true
    local take = reaper.GetActiveTake(item)
    if take and reaper.TakeIsMIDI(take) then
      local _, notes = reaper.MIDI_CountEvts(take)
      local hashed, hash = reaper.MIDI_GetHash(take, true)
      now.notes = now.notes + (notes or 0)
      now.noteItems[g] = { n = notes or 0, hash = hashed and hash or nil }
    end
  end
  local _, m, r = reaper.CountProjectMarkers(proj)
  now.markers = (m or 0) + (r or 0)
  return now
end

-- Notes written since the last look. Going back to notes an item has had
-- before - undo, redo - writes nothing, and splitting or gluing items only
-- moves notes about, so it is never more than the whole project gained.
local function notesWritten(w, now)
  local wrote = 0
  for g, it in pairs(now.noteItems) do
    local was = w.noteItems[g]
    if not was then was = { n = 0, seen = {} }; w.noteItems[g] = was end
    if not (it.hash and was.seen[it.hash]) then wrote = wrote + math.max(0, it.n - was.n) end
    if it.hash then was.seen[it.hash] = true end
    was.n = it.n
  end
  -- Kalibre's: a clip that's gone holds no notes. Kalibre gives the next clip
  -- made after an undo the same id, where REAPER's GUIDs are never used twice.
  for g, was in pairs(w.noteItems) do
    if not now.noteItems[g] then was.n = 0 end
  end
  return math.min(wrote, now.notes - w.notes)
end

-- The project as it is, remembered without counting anything: on the first
-- look, and whenever another project is in front - another tab, or another
-- file opened in the same one.
local function baseline(w, proj, file, now)
  w.proj, w.file = proj, file
  notesWritten(w, now)
  w.tracks, w.items = now.tracks, now.items
  w.fx = {}
  for g in pairs(now.fx) do w.fx[g] = true end
  w.notes, w.markers = now.notes, now.markers
end

-- Events since the last look, as { kind, n, info }. Looks when the project
-- has changed (the change count moved), at most twice a second, and every
-- five seconds regardless.
function W.scan(w, tp, force)
  local proj, file = reaper.EnumProjects(-1)
  file = file or ""
  local same = proj == w.proj and file == w.file
  local scc = reaper.GetProjectStateChangeCount(proj)
  if not force and same and tp < w.nextScan and scc == w.scannedScc then return {} end
  if not force and same and scc ~= w.scannedScc and tp < (w.lastScan or 0) + 0.5 then return {} end
  w.lastScan, w.nextScan = tp, tp + 5
  local changed = w.scannedScc ~= nil and scc ~= w.scannedScc
  w.scannedScc = scc
  local now = survey(proj)
  if not same then baseline(w, proj, file, now); return {} end

  local events = {}
  if changed then events[#events + 1] = { "edit", 1 } end
  local n = 0
  for g in pairs(now.tracks) do if not w.tracks[g] then n = n + 1; w.tracks[g] = true end end
  if n > 0 then events[#events + 1] = { "track", n } end
  n = 0
  for g in pairs(now.items) do if not w.items[g] then n = n + 1; w.items[g] = true end end
  if n > 0 then
    events[#events + 1] = { "item", n }
    if tp <= w.recUntil then events[#events + 1] = { "take", n } end
  end
  for g, where in pairs(now.fx) do
    if not w.fx[g] then
      w.fx[g] = true
      events[#events + 1] = { "fx", 1, { name = fxName(where.track, where.index),
                                               track = reaper.GetTrackGUID(where.track) } }
    end
  end
  local wrote = notesWritten(w, now)
  if wrote > 0 then events[#events + 1] = { "notes", wrote } end
  w.notes = now.notes
  if now.markers > w.markers then events[#events + 1] = { "marker", now.markers - w.markers } end
  w.markers = now.markers
  return events
end

------------------------------------------------------------------------------
-- Rewards into the project
------------------------------------------------------------------------------

-- The selected track, the last touched, or a new one at the end named for
-- the idea - a reward should always land somewhere.
function W.targetTrack(name)
  local tr = reaper.GetSelectedTrack(0, 0) or reaper.GetLastTouchedTrack()
  if tr then return tr, false end
  local idx = reaper.CountTracks(0)
  reaper.InsertTrackAtIndex(idx, true)
  tr = reaper.GetTrack(0, idx)
  reaper.GetSetMediaTrackInfo_String(tr, "P_NAME", name, true)
  return tr, true
end

-- A block ({ name, beats, notes = { start, len, pitch, vel } }, all in
-- quarter notes) as one MIDI item at the edit cursor, as one undo step.
function W.insert(block)
  if not block or not block.notes or #block.notes == 0 then return W.NOTHING end
  local time = reaper.GetCursorPosition()
  local startQN = reaper.TimeMap2_timeToQN(0, time)
  reaper.Undo_BeginBlock()
  reaper.PreventUIRefresh(1)
  local track, made = W.targetTrack(block.name:match("^([^:]+)") or "Battle Pass")
  local endTime = reaper.TimeMap2_QNToTime(0, startQN + block.beats)
  local item = reaper.CreateNewMIDIItemInProj(track, time, endTime, false)
  local ok = item ~= nil
  if item then
    local take = reaper.GetActiveTake(item)
    for _, nt in ipairs(block.notes) do
      local sp = reaper.MIDI_GetPPQPosFromProjQN(take, startQN + nt.start)
      local ep = reaper.MIDI_GetPPQPosFromProjQN(take, startQN + nt.start + nt.len)
      reaper.MIDI_InsertNote(take, false, false, sp, ep, 0, nt.pitch, nt.vel or 100, true)
    end
    reaper.MIDI_Sort(take)
    reaper.GetSetMediaItemTakeInfo_String(take, "P_NAME", block.name, true)
  end
  reaper.PreventUIRefresh(-1)
  if made then reaper.TrackList_AdjustWindows(false) end
  reaper.UpdateArrange()
  reaper.Undo_EndBlock("Battle Pass: " .. block.name, -1)
  return ok and W.OK or W.NO_TRACK, made
end

-- An arrangement as regions from the edit cursor, a bar being the project's
-- bar there.
function W.addRegions(sections)
  if not sections or #sections == 0 then return W.NOTHING end
  local time = reaper.GetCursorPosition()
  local num, den = reaper.TimeMap_GetTimeSigAtTime(0, time)
  if not num or num <= 0 or not den or den <= 0 then num, den = 4, 4 end
  local barQN = num * 4 / den
  local qn = reaper.TimeMap2_timeToQN(0, time)
  reaper.Undo_BeginBlock()
  for i, s in ipairs(sections) do
    local a = reaper.TimeMap2_QNToTime(0, qn)
    qn = qn + s[2] * barQN
    local b = reaper.TimeMap2_QNToTime(0, qn)
    local shade = (i % 2 == 0) and reaper.ColorToNative(88, 95, 107) or reaper.ColorToNative(58, 64, 74)
    reaper.AddProjectMarker2(0, true, a, b, s[1], -1, shade | 0x1000000)
  end
  reaper.UpdateArrange()
  reaper.Undo_EndBlock("Battle Pass: Arrangement Sections", -1)
  return W.OK
end

function W.setTempo(bpm)
  if not bpm or bpm <= 0 then return W.NOTHING end
  reaper.SetCurrentBPM(0, bpm, true)
  return W.OK
end

------------------------------------------------------------------------------
-- Starting with REAPER
--
-- REAPER runs Scripts/__startup.lua when it starts. Turning this on adds one
-- line there that runs the battle pass; turning it off takes that line out
-- and leaves everything else in the file alone.
------------------------------------------------------------------------------

local MARK = "-- DAW Battle Pass: start with REAPER"

function W.startupPath() return reaper.GetResourcePath() .. SEP .. "Scripts" .. SEP .. "__startup.lua" end

function W.autostartOn()
  local s = readFile(W.startupPath())
  return s ~= nil and s:find(MARK, 1, true) ~= nil
end

function W.setAutostart(on, scriptPath)
  local path = W.startupPath()
  local s = readFile(path) or ""
  local lines = {}
  for line in (s .. "\n"):gmatch("(.-)\r?\n") do
    if not line:find(MARK, 1, true) then lines[#lines + 1] = line end
  end
  while #lines > 0 and lines[#lines] == "" do lines[#lines] = nil end
  if on then
    local id = reaper.AddRemoveReaScript(true, 0, scriptPath, true)
    if not id or id == 0 then return false end
    local named = reaper.ReverseNamedCommandLookup(id)
    if not named or named == "" then return false end
    lines[#lines + 1] = 'reaper.Main_OnCommand(reaper.NamedCommandLookup("_' .. named .. '"), 0) ' .. MARK
  end
  reaper.RecursiveCreateDirectory(reaper.GetResourcePath() .. SEP .. "Scripts", 0)
  local f = io.open(path, "wb")
  if not f then return false end
  f:write(table.concat(lines, "\n") .. (#lines > 0 and "\n" or ""))
  f:close()
  return true
end

-- Opens a file in its usual app, if SWS is there to do it.
function W.open(path)
  local shell = ext("CF_ShellExecute")
  if shell then shell(path); return true end
  return false
end

return W
