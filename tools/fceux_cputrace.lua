-- FCEUX helper: log every instruction (PC A X Y P S) executed between two
-- PCs during one game frame, to diff against the port's --cpu-trace.
--
--   CV3_CPUTRACE="E24E:E25A:122:out.txt" fceux64.exe -playmovie m.fm2 \
--       -readonly 1 -lua fceux_cputrace.lua rom.nes

local NMI_ENTRY = 0xE053      -- vec_E053_NMI
local NMI_FLAG = 0x1B         -- ram_001B_nmi_flag

local from, to, frame, path = string.match(os.getenv("CV3_CPUTRACE") or "",
                                           "(%x+):(%x+):(%d+):(.+)")
from, to, frame = tonumber(from, 16), tonumber(to, 16), tonumber(frame)
local out = assert(io.open(path, "w"))
local game_frame = -1
local active, finished = false, false

-- One callback for all of ROM (FCEUX keeps one exec callback per address,
-- so the NMI counter lives in here too).
memory.registerexec(0x8000, 0x8000, function()
  if finished then return end
  local pc = memory.getregister("pc")
  if pc == NMI_ENTRY and memory.readbyte(NMI_FLAG) == 0 then game_frame = game_frame + 1 end
  if not active and pc == from and game_frame == frame then active = true end
  if not active then return end
  out:write(string.format("%04X A=%02X X=%02X Y=%02X P=%02X S=%02X\n", pc,
    memory.getregister("a"), memory.getregister("x"), memory.getregister("y"),
    memory.getregister("p"), memory.getregister("s")))
  if pc == to then
    active, finished = false, true
  end
end)

emu.speedmode("maximum")
while not finished and movie.mode() ~= "finished" do emu.frameadvance() end
out:close()
emu.exit()
