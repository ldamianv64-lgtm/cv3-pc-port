#pragma once
// The current horizontal room decoded straight from its map in the ROM, the
// way the level engine draws it (level_engine.cpp), for widescreen: the
// game itself only keeps a little more than the screen (the nametables, and
// the collision map's ring of 384 pixels).
//
// The map is 6 rows of 8 metatiles a screen ($30 bytes, past the room's
// length byte), row 0 at tile row 4 with only its lower half shown; a
// metatile is 4 x 4 tiles at tiles + id * 16, with one attribute byte
// (attributes + id).
#include <cstdint>

#include "runtime/machine.h"

namespace game {

struct RoomMap {
    bool valid = false;   // a horizontally scrolling room in gameplay
    uint8_t bank = 0;     // the room data's PRG bank ($5115 value)
    int end = 0;          // world x where the room ends
    uint16_t map = 0, tiles = 0, attributes = 0;

    static RoomMap current(const Machine& m);

    // The tile at world x and tile row (4-27 of the nametable), and its
    // palette; false outside the room.
    bool tile_at(const Machine& m, int world, int tile_row, uint8_t& tile, unsigned& palette) const;
    // The collision kind (collision.cpp) of the block at world x, map row
    // 0-11 (16 lines each, from line 32), as sub_D3B9_convert_byte makes
    // it from the block's top-left tile with the room's thresholds
    // (ram_0770 / ram_0778); 0 outside the room.
    uint8_t kind_at(const Machine& m, int world, int row) const;

private:
    uint8_t byte(const Machine& m, uint16_t addr) const;
    uint8_t metatile(const Machine& m, int world, int row) const;
};

// The collision kind (collision.cpp) at screen (sx, sy), as the game's
// lookups find it but without their scratch bytes: in horizontal rooms the
// collision map's ring, past it (sx beyond the screen's sides) the room's
// map in the ROM; 0 off the map.
uint8_t collision_kind(Machine& m, int sx, int sy);

}  // namespace game
