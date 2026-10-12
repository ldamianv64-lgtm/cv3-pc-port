#pragma once
// The top-level game state machine (ram_main_script) and the fixed-bank
// helpers its states use, rewritten from bank_FF.asm $E37B-$E5A0.
#include <cstdint>

#include "runtime/machine.h"

namespace game {

// sub_E37B_main_script_handler: runs the current state's handler (once per
// frame, from the NMI).
void main_script_handler(Machine& m);

// loc_E574_prepare_script / loc_E56D_prepare_next_script: switch to a state,
// starting at its subscript 0.
void prepare_script(Machine& m, uint8_t state);
void prepare_next_script(Machine& m);

// The screen timer (ram_screen_timer_lo/hi), counted down by the states.
void set_screen_timer(Machine& m, uint16_t frames);   // loc_0x03E59E
bool decrease_screen_timer(Machine& m);              // sub_E579: false once it is 0

// sub_E824 / sub_E828_clear_memory: zero the game's RAM from $26 / $50 on.
void clear_memory(Machine& m, uint8_t from);
// sub_E862_clear_00F0_00F7: the bits of the bosses beaten, the spawners and
// level objects taken, and the hidden blocks broken (ram_00F0-00F7).
void clear_taken_marks(Machine& m);

}  // namespace game
