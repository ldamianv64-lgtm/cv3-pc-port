#pragma once
// How the hand-written game enters: the original's NMI and IRQ handlers
// ($E053, $E11A) are registered at their addresses and replace the
// recompiled ones in the dispatch table. Everything else is plain C++
// called from them. (The reset handler and the main loop stay in the
// interpreter: see recomp/runner.h.) tools/recomp/recomp.py reads the
// REWRITE_RAW lines too.
//
//   REWRITE_RAW(bank, addr, fn)  fn(Machine&) replaces the routine at addr
//                                and does its own exit (RTI).
#include <cstdint>
#include <string>
#include <vector>

#include "names/labels.h"   // ROM code and data addresses by their disassembly names
#include "names/ram.h"      // RAM addresses by their disassembly names
#include "recomp/rt.h"

namespace game {

struct Rewrite {
    uint8_t bank;
    uint16_t addr;
    const char* name;
    rc::Fn fn;
};

bool register_rewrite(uint8_t bank, uint16_t addr, const char* name, rc::Fn fn);
const std::vector<Rewrite>& rewrites();

// Puts the rewrites into the dispatch table, except those at addresses in
// `skip` (for bisecting). Returns how many were installed.
int install_rewrites(rc::FunctionTable& table, const std::vector<uint16_t>& skip);

// A handler table's entry with no C++ handler (never in the original):
// throws, naming the dispatch and the handler's address.
[[noreturn]] void no_handler(const char* where, uint16_t addr);

// Rough CPU time of the original code, so frame timing and audio stay
// close to the original. Not compared by verification.
inline void spend(Machine& m, int cycles) { m.cpu.cycles += cycles; }

}  // namespace game

#define GAME_CAT2(a, b) a##b
#define GAME_CAT(a, b) GAME_CAT2(a, b)
#define REWRITE_RAW(bank, addr, fn) \
    static const bool GAME_CAT(rewrite_registered_, __LINE__) = ::game::register_rewrite(bank, addr, #fn, fn)
