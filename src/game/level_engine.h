#pragma once
// The fixed bank's level engine (level_engine.cpp) and block data lookups
// (block_data.cpp).
#include <cstdint>

#include "runtime/machine.h"

namespace game {

// loc_C90F: maps the room data bank of tbl_C94B_prg_bank entry y (by
// stage; sub_C900_select_prg_bank_for_blk_1 with the stage).
void map_bank(Machine& m, uint8_t y);
// sub_C905_select_proper_prg_bank_for_blk: the room's data bank.
void select_room_bank(Machine& m);

// Entering a room part.
void load_room(Machine& m);         // sub_D067: its data (scrolling type, map, metatiles...)
void place_camera(Machine& m);      // sub_D0F8: the camera's start
void horizontal_room(Machine& m);   // sub_CFF9: a horizontal room's start (the HUD split)
void vertical_room(Machine& m);     // sub_CF8C: a vertical room's start (split, bands)
void rising_line_room(Machine& m);  // sub_D5B9: a horizontal room with the rising line
void rising_line_split(Machine& m); // sub_D5C3: the rising line's split (IRQ handler 17)
// sub_D3FB: through a room's exit: the next part, a staircase's, or the next room.
void next_part(Machine& m);
// ofs_001_D392_09 (gameplay state 09): the room's fixed screen.
void fixed_screen(Machine& m);

// Drawing a room's screen ahead of play, a column (horizontal rooms) or a
// band (vertical rooms) per call. Each returns true once ram_0064_timer
// calls are done (and leaves C so).
void first_section(Machine& m);                       // sub_CD64: and set_draw_count
void set_draw_count(Machine& m);                      // sub_CD76_set_timer: 10 sections
void draw_from_behind(Machine& m, uint8_t sections);  // sub_CD83 (12) / sub_CD7B (16)
bool draw_whole_column(Machine& m);                   // sub_CDC8
bool draw_column_by_0075(Machine& m);                 // ofs_CDB8: in the nametable by ram_0075
bool draw_half_column(Machine& m);                    // sub_CD8C: on the camera's side
bool draw_band(Machine& m);                           // sub_CC47

// block_data.cpp: lookups in the room data banks (each maps its data bank,
// then a fixed one or the caller's); the results in scratch RAM ($10-$16).
void attribute_at_point_vertical(Machine& m);                  // sub_E935: at screen point ($15, $14), vertical rooms
void attribute_under_player(Machine& m, uint8_t data_bank);    // sub_E9B3
void attribute_under_object(Machine& m, uint8_t x);            // sub_E9D6: under object x; bank $84 after
void object_attribute(Machine& m, uint8_t x);                  // sub_EA89: object x's metatile's; bank $84 after
void quarter_tiles_of_listed(Machine& m, uint8_t k);           // sub_EAAF: of metatile k of bank $8C's list
void quarter_tiles_at_object(Machine& m, uint8_t x);           // sub_EABE: of object x's metatile
// The cutscenes' map lookups (bank $82 after each).
void cutscene_map_pointer(Machine& m);                  // sub_EB5D
void cutscene_tile_blocks(Machine& m, uint8_t stage);   // sub_EB66
void cutscene_attributes(Machine& m, uint8_t stage);    // sub_EB76
void cutscene_map_byte(Machine& m, uint8_t index);      // sub_EB86
void cutscene_attribute(Machine& m);            // sub_EB90
void cutscene_map_byte_at(Machine& m);          // sub_EB9C

// A frame's scrolling: the camera, and the tiles coming into view.
void horizontal_scrolling(Machine& m);   // sub_D175
void vertical_scrolling(Machine& m);     // sub_CB0B

}  // namespace game
