#pragma once
// The gameplay state's own state machine (ram_002A_script), rewritten from
// bank_FF.asm $F384-$FB68. See gameplay.cpp.
#include "runtime/machine.h"

namespace game {

// ofs_000_F384_04_gameplay: pause handling, then the current gameplay state.
void gameplay(Machine& m);

}  // namespace game
