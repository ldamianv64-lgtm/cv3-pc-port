#include "runtime/interp.h"

#include <cstdio>
#include <stdexcept>

#include "runtime/cpu6502.h"
#include "runtime/frame.h"

namespace {

// Upper bound on instructions for one interrupt handler; catches busy-waits
// that can never finish under the frame model.
constexpr long kRunawayLimit = 5'000'000;

std::runtime_error cpu_error(const Machine& m, const char* what) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s at PC=$%04X ($8000 bank reg $%02X)", what, m.cpu.pc,
                  m.mapper.prg_reg(2));
    return std::runtime_error(buf);
}

}  // namespace

void Interpreter::step(Machine& m) {
    if (on_step) on_step(m);
    if (!cpu6502_step(m)) throw cpu_error(m, "unofficial opcode");
}

void Interpreter::power_on(Machine& m) {
    m.reset();
    m.cpu.pc = m.read16(kResetVector);
    // The reset handler polls $2002 for vblank twice; let frames pass on the
    // cycle counter so the flag comes up as it would on hardware.
    power_on_frames_ = 0;
    uint64_t next_vblank = kCyclesPerFrame;
    for (long n = 0; m.cpu.pc != kMainLoopAddr; n++) {
        if (n > kRunawayLimit) throw cpu_error(m, "reset handler never reached the main loop");
        step(m);
        if (m.cpu.cycles >= next_vblank) {
            m.ppu.begin_vblank();
            next_vblank += kCyclesPerFrame;
            power_on_frames_++;
        }
    }
}

void Interpreter::interrupt(Machine& m, uint16_t vector) {
    Cpu& c = m.cpu;
    const uint8_t sp = c.s;
    m.push(c.pc >> 8);
    m.push(c.pc & 0xFF);
    m.push(c.get_p(false));
    c.i = true;
    c.pc = m.read16(vector);
    c.cycles += 7;
    for (long n = 0;; n++) {
        if (n > kRunawayLimit) throw cpu_error(m, "interrupt handler did not return");
        bool returning = m.read(c.pc) == 0x40 && c.s == uint8_t(sp - 3);
        step(m);
        if (returning) return;
    }
}

void Interpreter::run_subroutine(Machine& m, uint16_t addr) {
    Cpu& c = m.cpu;
    c.pc = addr;
    const uint8_t s_entry = c.s;
    for (long n = 0;; n++) {
        if (n > kRunawayLimit) throw cpu_error(m, "subroutine did not return");
        uint8_t op = m.read(c.pc);
        step(m);
        // Popping a return address is not enough (jump tables do that and
        // keep going); the frame ends when an RTS/RTI leaves it.
        if ((op == 0x60 || op == 0x40) && int8_t(c.s - s_entry) > 0) return;
    }
}

void Interpreter::idle(Machine& m, int64_t cycles) {
    const uint64_t end = m.cpu.cycles + cycles;
    while (m.cpu.cycles < end) step(m);
}
