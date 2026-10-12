#pragma once
#include <cstdint>

// Castlevania III RAM addresses the frame driver and verification need
// (names from bank_ram.inc).
constexpr uint16_t kRamNmiFlag = 0x1B;   // ram_001B_nmi_flag: set while game logic runs
constexpr uint16_t kRamRandom = 0x1F;    // ram_random: stirred by the main loop
constexpr uint16_t kRamSoundBusy = 0x24; // ram_se_prg_bsw_flag: lag NMIs skip the sound engine if set
// Page 1 holds sound-engine variables up to ram_se_prg_bank ($0195); the
// 6502 stack grows down from $01FF into the space above them.
constexpr uint16_t kRamStackLimit = 0x196;

// Sound engine RAM (the *_se variables). A lag NMI runs the sound engine in
// the middle of the logic it interrupts; a sound the logic starts after that
// point is picked up one tick later on hardware than in the frame model.
struct RamRange {
    uint16_t first, last;
};
constexpr RamRange kRamSoundEngine[] = {
    // ram_0023_prg_bank: sub_E25F_play_sound saves the caller's PRG bank here.
    // Some IRQ handlers play sounds, so it depends on what the IRQ interrupted.
    {0x023, 0x023},
    {0x024, 0x024},   // ram_se_prg_bsw_flag
    {0x0E0, 0x0EF},   // ram_00E0_se_temp .. ram_00EF_se
    {0x100, 0x195},   // ram_0100_se .. ram_se_prg_bank
    {0x3C0, 0x3E3},   // ram_03C0_se .. ram_03E1_se
    {0x6A0, 0x6C9},   // ram_06A0_se .. ram_06C9_se
};

// ram_0192_se: priority of the DMC sample playing. The sound engine clears it
// when $4015 reports the sample finished, so it depends on exactly when that
// read happens relative to the sample's start: code with different CPU
// timing (hand-written C++) can see a sample end one frame earlier or later.
constexpr uint16_t kRamDmcPriority = 0x192;

// The OAM buffer (ram_oam, copied to the PPU by DMA every NMI). The sprite
// engine rebuilds it each frame from object positions, and some scanline IRQ
// handlers move objects mid-frame (ofs_irq_handler_A274_09 -> sub_A307 sets
// ram_plr_pos_X_lo). On hardware that IRQ lands inside the logic, before the
// sprite engine runs; in the frame model it runs after.
constexpr RamRange kRamOamBuffer = {0x200, 0x2FF};

// RAM the scanline IRQ handlers (bank $82) write. On hardware they run in
// the middle of the game logic, so these hold timing-dependent values at the
// end of a frame's logic. Machine::irq_written adds any others seen at run time.
constexpr uint16_t kRamIrqOwned[] = {
    0x44, 0x45,              // ram_0044_t001_irq_handler_jmp
    0x4A, 0x4B, 0x4C, 0x4D,  // ram_chr_bank_5124_5128 .. ram_chr_bank_5127_512B
    0x6D,                    // ram_irq_handler
};

// Scratch RAM: bytes no frame of the original game reads before writing
// them itself, so their values at a frame's end matter to nothing that
// follows. Measured by running the original code over the four recorded
// playthroughs (cv3 --interp --trace T --ram-liveness FILE), plus six bytes
// the original reads first only to shift their old bits out or to return
// a stale register its callers ignore (/usr/bin/bash0-/usr/bin/bash3 the joypad bits, /usr/bin/bashE, 1).
// Verification ignores them, so the C++ may keep temporaries in locals.
constexpr RamRange kRamScratch[] = {
    {0x000, 0x017}, {0x01D, 0x01D}, {0x022, 0x023}, {0x026, 0x029}, {0x02F, 0x02F}, {0x043, 0x045},
    {0x04F, 0x04F}, {0x061, 0x063}, {0x06C, 0x06D}, {0x06F, 0x070}, {0x073, 0x073}, {0x076, 0x076},
    {0x07A, 0x07A}, {0x083, 0x083}, {0x089, 0x08A}, {0x092, 0x092}, {0x097, 0x097}, {0x09E, 0x09E},
    {0x0A0, 0x0A0}, {0x0A2, 0x0A2}, {0x0A5, 0x0A5}, {0x0B1, 0x0B1}, {0x0CF, 0x0CF}, {0x0D5, 0x0D6},
    {0x0D8, 0x0EC}, {0x0EF, 0x0EF}, {0x0F7, 0x0F9}, {0x104, 0x104}, {0x112, 0x112}, {0x119, 0x119},
    {0x120, 0x120}, {0x127, 0x127}, {0x12E, 0x12E}, {0x135, 0x135}, {0x13C, 0x13C}, {0x13F, 0x140},
    {0x142, 0x143}, {0x145, 0x147}, {0x149, 0x14A}, {0x14C, 0x14C}, {0x14F, 0x14F}, {0x151, 0x151},
    {0x153, 0x153}, {0x156, 0x158}, {0x15A, 0x15A}, {0x15E, 0x15F}, {0x161, 0x161}, {0x164, 0x164},
    {0x166, 0x166}, {0x16B, 0x16B}, {0x16D, 0x16D}, {0x172, 0x172}, {0x177, 0x177}, {0x17A, 0x17C},
    {0x18B, 0x18C}, {0x18F, 0x191}, {0x199, 0x199}, {0x19C, 0x1FF}, {0x3C2, 0x3C2}, {0x3C5, 0x3CB},
    {0x3CE, 0x3CE}, {0x3D1, 0x3D1}, {0x3D4, 0x3D4}, {0x3D7, 0x3D7}, {0x3DA, 0x3DA}, {0x3DD, 0x3DD},
    {0x3E0, 0x3E0}, {0x3E3, 0x3FF}, {0x4D7, 0x4D7}, {0x4EE, 0x4EE}, {0x533, 0x533}, {0x54A, 0x54A},
    {0x576, 0x577}, {0x644, 0x645}, {0x68A, 0x68D}, {0x6A2, 0x6A2}, {0x6A5, 0x6A5}, {0x6A8, 0x6A8},
    {0x6AB, 0x6AB}, {0x6AE, 0x6AE}, {0x6B1, 0x6B1}, {0x6B4, 0x6B4}, {0x6BD, 0x6BE}, {0x6C7, 0x6C7},
    {0x6CA, 0x6DF}, {0x7F4, 0x7F5}, {0x7F7, 0x7F7},
};

inline bool ram_is_scratch(uint16_t a) {
    for (const RamRange& r : kRamScratch)
        if (a >= r.first && a <= r.last) return true;
    return false;
}
