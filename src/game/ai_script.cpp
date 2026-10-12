// The enemies' AI scripts (bank_96.asm, sub_0x02FD09_ai_script_handler).
//
// Objects $40-$78 and $90 up follow a script (ram_obj_ai_script, from
// tbl_BEA1_ai_scripts_data): steps of 4 bytes, an opcode (con_ai_subscr_*)
// and three arguments. ram_obj_ai_subscript is the current step; each frame
// its opcode runs once, and moves on to the next step when its condition is
// met (most opcodes wait, move, or test something). The opcodes are in
// ai_basics, ai_ground, ai_air, ai_spawn, ai_items and ai_chain.cpp, with
// their shared helpers in ai_internal.h. An opcode switched off (CV3_AI_OFF)
// or out of range runs the original's handler, which gets what the
// original's dispatch leaves it: the step's address in ram_0002, A and Y.

#include "game/ai_internal.h"

namespace game::objects {

namespace {

// tbl_BD4F_ai_subscript_handlers, by opcode.
constexpr int kOpcodes = 0xA9;
const ai::Op* opcodes() {
    static ai::Op table[kOpcodes] = {};
    static bool ready = false;
    if (!ready) {
        ai::add_basics_ops(table);
        ai::add_ground_ops(table);
        ai::add_air_ops(table);
        ai::add_spawn_ops(table);
        ai::add_items_ops(table);
        ai::add_chain_ops(table);
        ready = true;
    }
    return table;
}

}  // namespace

// sub_0x02FD09_ai_script_handler: object X's step. The stopwatch stops most
// scripted objects (sub_0x03E7C6 decides); script $27 waits in level
// script state 1B (sub_8131).
void run_ai_script(Machine& m, uint8_t x) {
    m.cpu.x = x;
    if (m.ram[ram_stopwatch_flag] != 0) {
        far_call(m, 0x88, ai_step_compare);   // sub_E7B6
        if (m.cpu.c) return;
        m.cpu.x = x;
    }
    uint8_t script = m.ram[ram_obj_ai_script + x];
    if (script == 0) return;
    if (script == 0x27) {
        freeze_in_state_1b(m);
        if (m.cpu.z) return;
    }
    uint16_t start = uint16_t(m.read(uint16_t(lbl::tbl_BEA1_ai_scripts_data + uint8_t(script * 2))) |
                              m.read(uint16_t(lbl::tbl_BEA1_ai_scripts_data + uint8_t(script * 2) + 1)) << 8);
    uint8_t offset = uint8_t(m.ram[ram_obj_ai_subscript + x] * 4);   // (8 bits: ASL ASL)
    uint16_t at = uint16_t(start + offset);
    m.ram[ram_0002_t007_data] = uint8_t(at);
    m.ram[ram_0002_t007_data + 1] = uint8_t(at >> 8);
    uint8_t opcode = m.read(at);
    uint16_t entry = uint16_t(lbl::tbl_BD4F_ai_subscript_handlers + opcode * 2);
    uint16_t handler = uint16_t(m.read(entry) | m.read(uint16_t(entry + 1)) << 8);
    m.ram[ram_0000_t004_data] = uint8_t(handler);
    m.ram[ram_0000_t004_data + 1] = uint8_t(handler >> 8);
    if (opcode < kOpcodes && opcodes()[opcode]) {
        opcodes()[opcode](ai::Step{m, x, at});
        return;
    }
    no_handler("run_ai_script", handler);
}

}  // namespace game::objects
