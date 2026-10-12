#pragma once
// --spawn-log FILE (a tool for the enemy randomizer): a line per enemy
// spawned and per object that appears, with where it is and the art
// (sprite CHR banks, sprite palette) the room has loaded for it.
#include <cstdio>
#include <utility>
#include <vector>

#include "runtime/machine.h"

namespace game::spawn_log {

extern std::FILE* file;   // null: off
extern long frame;        // the session's frame (set by the platform)
// (Tests) when `collect`: this frame's spawns, (slot, spawner type).
extern bool collect;
extern std::vector<std::pair<uint8_t, uint8_t>> frame_spawns;

// Spawner `spawner` put an enemy in object slot `slot` (spawners.cpp).
// With "floor N": how far below the object's Y the first block it could
// stand on is (-1: none within 64 lines).
void spawned(Machine& m, uint8_t slot, uint8_t spawner);
// After the objects' frame: the objects that appeared in it, and (every
// 30 frames) the bosses on show with their art.
void appeared(const Machine& m);
// Object `child` made by object `parent` in its frame.
void made(const Machine& m, uint8_t child, uint8_t parent);

}  // namespace game::spawn_log
