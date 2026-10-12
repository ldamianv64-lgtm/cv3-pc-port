#pragma once
#include <bitset>
#include <string>

class Machine;

struct CompareOptions {
    // Exact: everything, including CPU registers and the cycle count (pure
    // recompiled code must match the interpreter instruction for instruction).
    // Relaxed (hand-rewritten code is active): no cycles or end-of-frame
    // registers, no dead stack space, no scratch RAM (kRamScratch in runtime/game.h), and
    // nothing in `ignore_ram`.
    bool relaxed = false;
    std::bitset<0x800> ignore_ram;
};

// Compares everything the game can observe or produce: CPU state, RAM,
// nametable RAM, ExRAM, OAM, palette and the rendered frame. Returns an empty
// string if identical, else a description of the first differences.
std::string compare_machines(const Machine& reference, const Machine& m, const CompareOptions& options);
