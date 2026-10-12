-- FCEUX trace recorder for the Castlevania III port (M3).
--
-- The port runs one complete NMI (all game logic) per frame. On hardware,
-- slow logic is interrupted by the next NMI ("lag", ram_001B_nmi_flag != 0),
-- and the main loop stirs ram_random for however long the CPU is idle.
-- This script records, for every NMI that runs the game logic:
--
--   <hardware frame> <lag NMIs since previous> <pad 1> <pad 2> <ram_random at entry>
--       [<ram_se_prg_bsw_flag at each lag NMI> ...]
--
-- The lag path only runs the sound engine when ram_se_prg_bsw_flag is clear,
-- and the logic it interrupted may have had it set (sub_E25F_play_sound).
--
-- One line per game frame in <out>.txt, plus a line "reset" wherever the
-- reset handler runs (power-on and resets in the movie). Every SNAP_EVERY game frames it also
-- appends the 2KB of RAM at the end of the logic (record index as 4 bytes LE,
-- then 2048 bytes) to <out>.ram.
--
-- Usage (see tools/record_trace.sh):
--   CV3_TRACE_OUT=path/name fceux64.exe -playmovie m.fm2 -readonly 1 -lua fceux_trace.lua rom.nes

local out = os.getenv("CV3_TRACE_OUT") or "cv3_trace"
local snap_every = tonumber(os.getenv("CV3_SNAP_EVERY") or "60")
-- Optional range of game frames to snapshot every frame (for bisecting).
local snap_from = tonumber(os.getenv("CV3_SNAP_FROM") or "-1")
local snap_to = tonumber(os.getenv("CV3_SNAP_TO") or "-1")
-- Optional: stop recording after this many game frames.
local stop_after = tonumber(os.getenv("CV3_STOP_AFTER") or "-1")

local RESET_ENTRY = 0xE00B    -- vec_E00B_RESET
local NMI_ENTRY = 0xE053      -- vec_E053_NMI
local LOGIC_END = 0xE0B6      -- STA ram_001B_nmi_flag at the end of the full NMI path
local NMI_FLAG = 0x1B         -- ram_001B_nmi_flag
local RANDOM = 0x1F           -- ram_random
local SOUND_BUSY = 0x24       -- ram_se_prg_bsw_flag

local records = assert(io.open(out .. ".txt", "w"))
local snaps = assert(io.open(out .. ".ram", "wb"))

local lag_nmis = 0
local lag_sound_busy = ""
local game_frames = 0
local pending = nil

local function pad_bits(port)
  local p = joypad.get(port)
  local v = 0
  if p.A then v = v + 0x01 end
  if p.B then v = v + 0x02 end
  if p.select then v = v + 0x04 end
  if p.start then v = v + 0x08 end
  if p.up then v = v + 0x10 end
  if p.down then v = v + 0x20 end
  if p.left then v = v + 0x40 end
  if p.right then v = v + 0x80 end
  return v
end

local function u32(n)
  return string.char(n % 256, math.floor(n / 256) % 256,
                     math.floor(n / 65536) % 256, math.floor(n / 16777216) % 256)
end

-- Soft/hard resets in the movie: the port reruns its power-on sequence.
memory.registerexec(RESET_ENTRY, function()
  records:write("reset\n")
  pending = nil
  lag_nmis = 0
  lag_sound_busy = ""
end)

memory.registerexec(NMI_ENTRY, function()
  if memory.readbyte(NMI_FLAG) ~= 0 then
    lag_nmis = lag_nmis + 1
    lag_sound_busy = lag_sound_busy .. " " .. memory.readbyte(SOUND_BUSY)
    return
  end
  pending = string.format("%d %d %d %d %d%s\n", emu.framecount(), lag_nmis,
                          pad_bits(1), pad_bits(2), memory.readbyte(RANDOM), lag_sound_busy)
  lag_nmis = 0
  lag_sound_busy = ""
end)

memory.registerexec(LOGIC_END, function()
  if not pending then return end
  records:write(pending)
  pending = nil
  if game_frames % snap_every == 0 or (game_frames >= snap_from and game_frames <= snap_to) then
    -- Store nmi_flag as the port sees it after the NMI returns (cleared).
    local ram = memory.readbyterange(0, 0x800)
    ram = ram:sub(1, NMI_FLAG) .. "\0" .. ram:sub(NMI_FLAG + 2)
    snaps:write(u32(game_frames))
    snaps:write(ram)
  end
  game_frames = game_frames + 1
end)

emu.speedmode("maximum")
local started = false
while true do
  emu.frameadvance()
  local mode = movie.mode()
  if mode == "playback" then
    started = true
  elseif started then
    break
  end
  if stop_after >= 0 and game_frames > stop_after then break end
end

records:close()
snaps:close()
print(string.format("cv3 trace: %d game frames -> %s.txt", game_frames, out))
emu.exit()
