#pragma once
// Sprite engine (bank_9A.asm $8001-$823D), rewritten in C++. See sprites.cpp.
#include "runtime/machine.h"

namespace game::sprites {

// sub_0x034011_sprite_engine: builds the OAM buffer from the objects.
// Expects bank $9A (the sprite data) at $8000.
void draw(Machine& m);

}  // namespace game::sprites
