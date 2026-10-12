#pragma once
// (enhancement) Widescreen gameplay: with widescreen on, the game plays on
// the wider screen too (Tweaks::wide_margin pixels each side, in
// horizontally scrolling rooms).
//
// Objects and spawners already have a ninth bit of X: con_obj_flag_01 (and
// ram_07E0_spawner_cfg) marks them "a screen over", which the original
// uses for the things just past the screen's sides, hidden. Read as a
// signed screen x (X below $80 a screen to the right, else to the left),
// those within the margins are in view: they show, act and spawn as on the
// screen, and go only once past the margins. The collision map lookups
// beyond the screen decode the room's map from the ROM (game/room_map.h),
// as the game's own map only reaches a column past the screen's sides.
#include <cstdint>

#include "runtime/machine.h"

namespace game::wide {

// The margins' width now; 0 when off, outside gameplay or in a vertically
// scrolling room.
int margin(const Machine& m);

// A screen x from X and the "a screen over" bit: 0-255 on the screen,
// negative to the left, 256 and up to the right.
inline int screen_x(uint8_t x, bool over) { return !over ? x : x < 0x80 ? x + 256 : x - 256; }
int object_x(const Machine& m, uint8_t slot);   // object slot's screen x

// Within the margins (or on the screen).
inline bool in_view(int margin, int sx) { return sx >= -margin && sx < 256 + margin; }

// Object slot a screen over but in view.
bool object_in_margin(const Machine& m, uint8_t slot);

// Object slot placed at screen x (X and the "a screen over" bit).
void set_object_x(Machine& m, uint8_t slot, int sx);
// The bit kept as slot's X moved from `before` (by less than 128 pixels).
void follow_x(Machine& m, uint8_t slot, uint8_t before);
// Object slot made by `parent` (whose screen x was parent_x) on the screen
// that puts it nearer the parent.
void adopt_screen(Machine& m, uint8_t slot, int parent_x);

// Whether the game's collision map (its ring of 12 columns of 32 pixels)
// holds world x: the columns between the level engine's sections on
// either side (ram_blk_section).
bool ring_holds(const Machine& m, int world);
// The collision kind at world x, map row: the game's map where it holds
// it (blocks broken, crumbling), else decoded from the ROM.
uint8_t kind_beyond(const Machine& m, int world, uint8_t row);

}  // namespace game::wide
