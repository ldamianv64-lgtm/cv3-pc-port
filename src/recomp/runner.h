#pragma once
#include <vector>

#include "runtime/interp.h"
#include "runtime/machine.h"

// Runs the game from statically recompiled code (gen/*.cpp), with the
// hand-rewritten C++ from src/game/ in place of the routines it replaces.
//
// Interrupt handlers (NMI and IRQ, which contain all game logic) run as
// C++. The one-time reset handler and the 6-instruction main loop
// (loc_E047_loop) stay in the interpreter: the reset code polls $2002 across
// frames and the main loop must be stoppable mid-iteration on a cycle budget,
// which are both properties of the frame driver rather than the game.
class RecompRunner : public CodeRunner {
public:
    // `rewrites`: install src/game/ rewrites, except those at `skip` addresses.
    RecompRunner(bool rewrites, const std::vector<uint16_t>& skip);
    void power_on(Machine& m) override { interp_.power_on(m); }
    void interrupt(Machine& m, uint16_t vector) override;
    void idle(Machine& m, int64_t cycles) override { interp_.idle(m, cycles); }
    int power_on_frames() const override { return interp_.power_on_frames(); }

    int rewrites_installed() const { return rewrites_installed_; }

private:
    Interpreter interp_;
    int rewrites_installed_ = 0;
};
