#pragma once
// The ending (credits.cpp, bank $94): main scripts 0C and 0D.
#include "runtime/machine.h"

namespace game {

void ending(Machine& m);    // main script 0C: the castle falls, the farewell, the epilogue
void credits(Machine& m);   // main script 0D: the credits, then the second quest

}  // namespace game
