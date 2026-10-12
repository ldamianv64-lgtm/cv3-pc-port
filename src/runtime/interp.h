#pragma once
#include <functional>

#include "runtime/machine.h"

// Plain 6502 interpreter (official opcodes only) running the original ROM.
// Used to bring up the hardware layer, and later as the reference side of
// lockstep verification against the recompiled code.
class Interpreter : public CodeRunner {
public:
    void power_on(Machine& m) override;
    void interrupt(Machine& m, uint16_t vector) override;
    void idle(Machine& m, int64_t cycles) override;

    void step(Machine& m);   // executes one instruction

    // Debug hook, called before every instruction (m.cpu.pc is about to run).
    std::function<void(Machine&)> on_step;

    // Runs code at `addr` as a subroutine: until an RTS/RTI pops the stack
    // above its level at entry. Fallback for recompiled code.
    void run_subroutine(Machine& m, uint16_t addr);

    // Frames that elapsed while the reset handler waited for vblank.
    int power_on_frames() const override { return power_on_frames_; }

private:
    int power_on_frames_ = 0;
};
