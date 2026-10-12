#pragma once
#include <array>
#include <bitset>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

// FCEUX trace of a movie (tools/fceux_trace.lua): one record per NMI that ran
// the game logic on hardware, plus periodic RAM snapshots taken at the end
// of that logic.
struct Trace {
    struct Record {
        bool reset = false;      // the reset handler ran here (no other fields)
        uint32_t hw_frame = 0;   // FCEUX frame number
        uint8_t lag_nmis = 0;    // lag NMIs since the previous game frame
        uint8_t pad[2] = {};
        uint8_t random = 0;      // ram_random at NMI entry
        // ram_se_prg_bsw_flag at each lag NMI (the logic they interrupted
        // may have been inside sub_E25F_play_sound).
        std::vector<uint8_t> lag_sound_busy;
    };
    std::vector<Record> records;
    // Game-frame index (resets not counted) -> RAM after that frame's logic.
    std::map<uint32_t, std::array<uint8_t, 0x800>> snapshots;

    // Loads <prefix>.txt and, if present, <prefix>.ram.
    std::string load(const std::string& prefix);
};

// Name of a RAM address from bank_ram.inc, e.g. "ram_obj_id+$05".
std::string ram_name(uint16_t addr);

// Differences between hardware RAM and the port's RAM, one line each with
// the address name; empty if identical. Ignored: stack bytes below `sp`
// (dead space left by interrupts that nest differently on hardware) and
// addresses in `skip` (written by IRQ handlers, see Machine::irq_written).
std::string compare_ram(const uint8_t* hardware, const uint8_t* port, uint8_t sp,
                        const std::bitset<0x800>& skip);
