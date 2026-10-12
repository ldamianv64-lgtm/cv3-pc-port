-- FCEUX helper: dump RAM when a given PC executes during a given game frame,
-- to compare with the port's --dump-ram (same file format: 2048 raw bytes).
--
--   CV3_DUMP="E24E:122:out1.bin,E25A:122:out2.bin" fceux64.exe -playmovie m.fm2 \
--       -readonly 1 -lua fceux_dump.lua rom.nes
--
-- Game frames count NMIs that ran the game logic since power-on, starting
-- at 0, matching the port's --trace replay. The emulator exits after the
-- last dump.

local NMI_ENTRY = 0xE053      -- vec_E053_NMI
local NMI_FLAG = 0x1B         -- ram_001B_nmi_flag

-- FCEUX keeps one exec callback per address, so group dumps by PC.
local by_pc = {}
local remaining = 0
for pc, frame, path in string.gmatch(os.getenv("CV3_DUMP") or "", "(%x+):(%d+):([^,]+)") do
  pc = tonumber(pc, 16)
  by_pc[pc] = by_pc[pc] or {}
  table.insert(by_pc[pc], {frame = tonumber(frame), path = path, done = false})
  remaining = remaining + 1
end

local game_frame = -1

local function dump_at(pc)
  for _, d in ipairs(by_pc[pc] or {}) do
    if not d.done and game_frame == d.frame then
      local f = assert(io.open(d.path, "wb"))
      f:write(memory.readbyterange(0, 0x800))
      f:close()
      d.done = true
      remaining = remaining - 1
    end
  end
end

memory.registerexec(NMI_ENTRY, function()
  if memory.readbyte(NMI_FLAG) == 0 then game_frame = game_frame + 1 end
  dump_at(NMI_ENTRY)
end)
for pc, _ in pairs(by_pc) do
  if pc ~= NMI_ENTRY then
    memory.registerexec(pc, function() dump_at(pc) end)
  end
end

emu.speedmode("maximum")
while remaining > 0 and movie.mode() ~= "finished" do emu.frameadvance() end
emu.exit()
