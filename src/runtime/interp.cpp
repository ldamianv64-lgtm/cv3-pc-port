#include "runtime/interp.h"

#include <cstdio>
#include <stdexcept>

#include "runtime/cpu_tables.h"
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
    Cpu& c = m.cpu;
    const uint16_t op_pc = c.pc;
    const uint8_t op = m.read(c.pc++);
    if (kCycles[op] == 0) {
        c.pc = op_pc;
        throw cpu_error(m, "unofficial opcode");
    }
    c.cycles += kCycles[op];

    auto nz = [&](uint8_t v) { c.z = v == 0; c.n = v & 0x80; return v; };
    auto fetch = [&]() { return m.read(c.pc++); };
    auto fetch16 = [&]() { uint16_t v = m.read16(c.pc); c.pc += 2; return v; };
    auto zp_ptr = [&](uint8_t p) { return uint16_t(m.read(p) | m.read(uint8_t(p + 1)) << 8); };
    // Indexed modes add a cycle on page cross, for read instructions only.
    auto indexed = [&](uint16_t base, uint8_t idx, bool penalty) {
        uint16_t a = base + idx;
        if (penalty && (a & 0xFF00) != (base & 0xFF00)) c.cycles++;
        return a;
    };

    // Effective address for the instruction's addressing mode. `penalty`
    // marks read instructions that pay the page-cross cycle.
    auto ea = [&](bool penalty) -> uint16_t {
        switch (op & 0x1F) {
        case 0x01: case 0x03: return zp_ptr(uint8_t(fetch() + c.x));                 // (zp,X)
        case 0x11: case 0x13: return indexed(zp_ptr(fetch()), c.y, penalty);        // (zp),Y
        case 0x04: case 0x05: case 0x06: case 0x07: return fetch();                 // zp
        case 0x14: case 0x15: return uint8_t(fetch() + c.x);                        // zp,X
        case 0x16: case 0x17:                                                       // zp,X / zp,Y
            return uint8_t(fetch() + ((op == 0x96 || op == 0xB6) ? c.y : c.x));
        case 0x0C: case 0x0D: case 0x0E: case 0x0F: return fetch16();               // abs
        case 0x19: case 0x1B: return indexed(fetch16(), c.y, penalty);              // abs,Y
        case 0x1C: case 0x1D: return indexed(fetch16(), c.x, penalty);              // abs,X
        case 0x1E: case 0x1F:                                                       // abs,X / abs,Y
            return indexed(fetch16(), op == 0xBE ? c.y : c.x, penalty);
        default: return c.pc++;                                                     // #imm
        }
    };

    auto adc = [&](uint8_t v) {
        unsigned sum = c.a + v + (c.c ? 1 : 0);
        c.v = (~(c.a ^ v) & (c.a ^ sum) & 0x80) != 0;
        c.c = sum > 0xFF;
        c.a = nz(uint8_t(sum));
    };
    auto compare = [&](uint8_t reg, uint8_t v) {
        c.c = reg >= v;
        nz(uint8_t(reg - v));
    };
    auto branch = [&](bool cond) {
        int8_t off = int8_t(fetch());
        if (!cond) return;
        uint16_t target = c.pc + off;
        c.cycles += ((target & 0xFF00) != (c.pc & 0xFF00)) ? 2 : 1;
        c.pc = target;
    };
    // Read-modify-write on memory or, for the accumulator forms, on A.
    auto rmw = [&](auto fn) {
        if ((op & 0x0F) == 0x0A) {
            c.a = fn(c.a);
        } else {
            uint16_t a = ea(false);
            m.write(a, fn(m.read(a)));
        }
    };
    auto asl = [&](uint8_t v) { c.c = v & 0x80; return nz(uint8_t(v << 1)); };
    auto lsr = [&](uint8_t v) { c.c = v & 1; return nz(uint8_t(v >> 1)); };
    auto rol = [&](uint8_t v) { bool o = c.c; c.c = v & 0x80; return nz(uint8_t(v << 1 | o)); };
    auto ror = [&](uint8_t v) { bool o = c.c; c.c = v & 1; return nz(uint8_t(v >> 1 | o << 7)); };

    switch (op) {
    // Loads and stores
    case 0xA9: case 0xA5: case 0xB5: case 0xAD: case 0xBD: case 0xB9: case 0xA1: case 0xB1:
        c.a = nz(m.read(ea(true))); break;
    case 0xA2: case 0xA6: case 0xB6: case 0xAE: case 0xBE:
        c.x = nz(m.read(ea(true))); break;
    case 0xA0: case 0xA4: case 0xB4: case 0xAC: case 0xBC:
        c.y = nz(m.read(ea(true))); break;
    case 0x85: case 0x95: case 0x8D: case 0x9D: case 0x99: case 0x81: case 0x91:
        m.write(ea(false), c.a); break;
    case 0x86: case 0x96: case 0x8E: m.write(ea(false), c.x); break;
    case 0x84: case 0x94: case 0x8C: m.write(ea(false), c.y); break;

    // Arithmetic and logic
    case 0x69: case 0x65: case 0x75: case 0x6D: case 0x7D: case 0x79: case 0x61: case 0x71:
        adc(m.read(ea(true))); break;
    case 0xE9: case 0xE5: case 0xF5: case 0xED: case 0xFD: case 0xF9: case 0xE1: case 0xF1:
        adc(uint8_t(~m.read(ea(true)))); break;
    case 0x29: case 0x25: case 0x35: case 0x2D: case 0x3D: case 0x39: case 0x21: case 0x31:
        c.a = nz(c.a & m.read(ea(true))); break;
    case 0x09: case 0x05: case 0x15: case 0x0D: case 0x1D: case 0x19: case 0x01: case 0x11:
        c.a = nz(c.a | m.read(ea(true))); break;
    case 0x49: case 0x45: case 0x55: case 0x4D: case 0x5D: case 0x59: case 0x41: case 0x51:
        c.a = nz(c.a ^ m.read(ea(true))); break;
    case 0xC9: case 0xC5: case 0xD5: case 0xCD: case 0xDD: case 0xD9: case 0xC1: case 0xD1:
        compare(c.a, m.read(ea(true))); break;
    case 0xE0: case 0xE4: case 0xEC: compare(c.x, m.read(ea(true))); break;
    case 0xC0: case 0xC4: case 0xCC: compare(c.y, m.read(ea(true))); break;
    case 0x24: case 0x2C: {
        uint8_t v = m.read(ea(false));
        c.z = (c.a & v) == 0;
        c.n = v & 0x80;
        c.v = v & 0x40;
        break;
    }

    // Read-modify-write
    case 0x0A: case 0x06: case 0x16: case 0x0E: case 0x1E: rmw(asl); break;
    case 0x4A: case 0x46: case 0x56: case 0x4E: case 0x5E: rmw(lsr); break;
    case 0x2A: case 0x26: case 0x36: case 0x2E: case 0x3E: rmw(rol); break;
    case 0x6A: case 0x66: case 0x76: case 0x6E: case 0x7E: rmw(ror); break;
    case 0xE6: case 0xF6: case 0xEE: case 0xFE: rmw([&](uint8_t v) { return nz(uint8_t(v + 1)); }); break;
    case 0xC6: case 0xD6: case 0xCE: case 0xDE: rmw([&](uint8_t v) { return nz(uint8_t(v - 1)); }); break;

    // Registers
    case 0xE8: c.x = nz(c.x + 1); break;
    case 0xC8: c.y = nz(c.y + 1); break;
    case 0xCA: c.x = nz(c.x - 1); break;
    case 0x88: c.y = nz(c.y - 1); break;
    case 0xAA: c.x = nz(c.a); break;
    case 0xA8: c.y = nz(c.a); break;
    case 0x8A: c.a = nz(c.x); break;
    case 0x98: c.a = nz(c.y); break;
    case 0xBA: c.x = nz(c.s); break;
    case 0x9A: c.s = c.x; break;

    // Stack
    case 0x48: m.push(c.a); break;
    case 0x68: c.a = nz(m.pop()); break;
    case 0x08: m.push(c.get_p(true)); break;
    case 0x28: c.set_p(m.pop()); break;

    // Flags
    case 0x18: c.c = false; break;
    case 0x38: c.c = true; break;
    case 0x58: c.i = false; break;
    case 0x78: c.i = true; break;
    case 0xB8: c.v = false; break;
    case 0xD8: c.d = false; break;
    case 0xF8: c.d = true; break;
    case 0xEA: break;

    // Branches
    case 0x10: branch(!c.n); break;
    case 0x30: branch(c.n); break;
    case 0x50: branch(!c.v); break;
    case 0x70: branch(c.v); break;
    case 0x90: branch(!c.c); break;
    case 0xB0: branch(c.c); break;
    case 0xD0: branch(!c.z); break;
    case 0xF0: branch(c.z); break;

    // Jumps and subroutines
    case 0x4C: c.pc = fetch16(); break;
    case 0x6C: {
        uint16_t p = fetch16();
        // 6502 bug: the pointer's high byte does not carry into the next page.
        c.pc = m.read(p) | m.read((p & 0xFF00) | uint8_t(p + 1)) << 8;
        break;
    }
    case 0x20: {
        uint16_t target = fetch16();
        uint16_t ret = c.pc - 1;
        m.push(ret >> 8);
        m.push(ret & 0xFF);
        c.pc = target;
        break;
    }
    case 0x60: {
        uint16_t lo = m.pop();
        c.pc = uint16_t((lo | m.pop() << 8) + 1);
        break;
    }
    case 0x40: {
        c.set_p(m.pop());
        uint16_t lo = m.pop();
        c.pc = lo | m.pop() << 8;
        break;
    }
    case 0x00: {
        uint16_t ret = c.pc + 1;
        m.push(ret >> 8);
        m.push(ret & 0xFF);
        m.push(c.get_p(true));
        c.i = true;
        c.pc = m.read16(kIrqVector);
        break;
    }
    default:
        c.pc = op_pc;
        throw cpu_error(m, "unhandled opcode");
    }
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
