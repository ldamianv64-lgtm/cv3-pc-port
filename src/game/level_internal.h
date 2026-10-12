// The level objects' shared helpers (level_scripts.cpp, level_objects.cpp).
#pragma once

#include <cstdint>

#include "runtime/machine.h"

namespace game::objects::level {

uint8_t& field(Machine& m, uint16_t base, uint8_t x);
void next(Machine& m, uint8_t x);
uint8_t random(Machine& m);
void clear_object(Machine& m, uint8_t i);
void delete_object(Machine& m, uint8_t i);
uint8_t spawn_at(Machine& m, uint8_t x, uint8_t id);

// level_tiles.cpp: changing the level's blocks.
void object_block_address(Machine& m, uint8_t x);
void write_block_tiles(Machine& m, uint8_t x);
void op_change_block(Machine& m, uint8_t x, uint8_t kind, uint8_t tiles, uint8_t change);
void op_crumble_block(Machine& m, uint8_t x);
void draw_block_rows(Machine& m, uint8_t x);
void draw_block_whole(Machine& m, uint8_t x);

// level_loader.cpp: the floating and drifting platforms.
void obj_86(Machine& m, uint8_t x);
void obj_87(Machine& m, uint8_t x);
void obj_88(Machine& m, uint8_t x);

}  // namespace game::objects::level
