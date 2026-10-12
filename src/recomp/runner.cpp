#include "recomp/runner.h"

#include "game/rewrite.h"
#include "recomp/rt.h"

RecompRunner::RecompRunner(bool rewrites, const std::vector<uint16_t>& skip) {
    rc::FunctionTable& table = rc::functions();
    if (rewrites) rewrites_installed_ = game::install_rewrites(table, skip);
}

void RecompRunner::interrupt(Machine& m, uint16_t vector) {
    Cpu& c = m.cpu;
    m.push(c.pc >> 8);
    m.push(c.pc & 0xFF);
    m.push(c.get_p(false));
    c.i = true;
    c.cycles += 7;
    rc::call(m, m.read16(vector));   // the handler's RTI restores P and PC
}
