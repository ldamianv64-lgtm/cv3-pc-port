#include "verify/lockstep.h"

#include <cstdio>

#include "runtime/game.h"
#include "runtime/machine.h"
#include "verify/trace.h"

namespace {

void diff_bytes(std::string& out, const char* what, const uint8_t* a, const uint8_t* b, int n,
                const std::bitset<0x800>* skip = nullptr) {
    int shown = 0, total = 0;
    for (int i = 0; i < n; i++) {
        if (a[i] == b[i] || (skip && (*skip)[i])) continue;
        if (shown < 12) {
            char buf[96];
            if (skip) {   // RAM: show the name too
                std::snprintf(buf, sizeof(buf), "  %s[$%04X] %-32s %02X vs %02X\n", what, i,
                              ram_name(uint16_t(i)).c_str(), a[i], b[i]);
            } else {
                std::snprintf(buf, sizeof(buf), "  %s[$%04X]: %02X vs %02X\n", what, i, a[i], b[i]);
            }
            out += buf;
            shown++;
        }
        total++;
    }
    if (total > shown) out += "  ... " + std::to_string(total - shown) + " more in " + what + "\n";
}

}  // namespace

std::string compare_machines(const Machine& a, const Machine& b, const CompareOptions& o) {
    std::string out;
    const Cpu &ca = a.cpu, &cb = b.cpu;
    bool cpu_differs = o.relaxed ? ca.s != cb.s
                                 : (ca.a != cb.a || ca.x != cb.x || ca.y != cb.y || ca.s != cb.s ||
                                    ca.pc != cb.pc || ca.get_p(false) != cb.get_p(false) ||
                                    ca.cycles != cb.cycles);
    if (cpu_differs) {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "  cpu: A=%02X X=%02X Y=%02X S=%02X P=%02X PC=%04X cyc=%llu\n"
                      "   vs  A=%02X X=%02X Y=%02X S=%02X P=%02X PC=%04X cyc=%llu\n",
                      unsigned(ca.a), unsigned(ca.x), unsigned(ca.y), ca.s, ca.get_p(false), ca.pc, (unsigned long long)ca.cycles,
                      unsigned(cb.a), unsigned(cb.x), unsigned(cb.y), cb.s, cb.get_p(false), cb.pc, (unsigned long long)cb.cycles);
        out += buf;
    }

    std::bitset<0x800> skip = o.ignore_ram;
    if (o.relaxed) {
        for (unsigned i = 0; i < 0x800; i++)
            if (ram_is_scratch(uint16_t(i))) skip.set(i);
        // Free stack space: rewritten code uses the 6502 stack differently.
        for (unsigned i = kRamStackLimit; i <= 0x100u + ca.s; i++) skip.set(i);
    }
    diff_bytes(out, "ram", a.ram, b.ram, sizeof(a.ram), &skip);
    diff_bytes(out, "ciram", a.mapper.ciram, b.mapper.ciram, sizeof(a.mapper.ciram));
    diff_bytes(out, "exram", a.mapper.exram, b.mapper.exram, sizeof(a.mapper.exram));
    diff_bytes(out, "oam", a.ppu.oam, b.ppu.oam, sizeof(a.ppu.oam));
    diff_bytes(out, "palette", a.ppu.palette, b.ppu.palette, sizeof(a.ppu.palette));
    diff_bytes(out, "frame", a.ppu.frame, b.ppu.frame, sizeof(a.ppu.frame));
    return out;
}
