#pragma once
// Bank $80 (bank_80.asm), rewritten in C++:
//   hud.cpp           the status bar, palettes, fades, points, hearts and
//                     lives, the PPU data lists (tbl_98E4), the debug menu
//                     and the game's (re)start bookkeeping;
//   stage_events.cpp  leaving a stage on foot, swapping characters, the
//                     rooms with raster effects;
//   map_screens.cpp   the map between stages and the path choice;
//   crumbling.cpp     rooms that fall apart (shaking, rising line, vanishing blocks).
// Each runs with bank $80 mapped, as the original does.
#include <cstdint>

#include "runtime/machine.h"

namespace game {

// sub_ECE9_write_data_to_ppu_buffer: list `id` of tbl_98E4 into the PPU
// buffer (ids $80 and up write zeros instead). Maps bank $80 meanwhile.
// With data_bank (sub_0x03ECEC_write_data_to_ppu_buffer), the list's
// bytes are in that bank; write_ppu_rows (loc_0x03ED06) puts its rows at
// ram_0790/0791, two rows apart, instead of the list's own addresses.
void write_ppu_data(Machine& m, uint8_t id);
void write_ppu_data(Machine& m, uint8_t id, uint8_t data_bank);
void write_ppu_rows(Machine& m, uint8_t id, uint8_t data_bank);
// sub_0x03FBB4_increase_brightness / sub_0x03FBBF_decrease_brightness: a
// step of a fade of the palettes just written from ram_0015 on
// (ram_00B4 $FF once done).
void brightness_step(Machine& m, bool brighter);

void update_palettes(Machine& m);               // sub_852C: the room's background and sprite colors
void update_sprite_colors(Machine& m);          // sub_859E: just the sprites'
void write_partner_sprite_palette(Machine& m);  // sub_85BB
void player_chr_banks(Machine& m);              // sub_8001
void print_hp(Machine& m);                      // sub_8CA6: the player's and the boss's bars
void print_partner_portrait(Machine& m);        // sub_8E4B
void display_subweapon(Machine& m);             // sub_8E61: the subweapon and multiplier icons
void default_hp_and_hearts(Machine& m);         // sub_90C0
void set_boss_hp(Machine& m);                   // sub_90C8
void hud_frame(Machine& m);                     // sub_8F0B: one HUD item a frame, flashes
void prepare_hud_info(Machine& m);              // sub_8D66: the whole HUD, once the frame's drawing started
void print_blk_number(Machine& m);              // sub_8D96: the stage's number and the room's letter
void stage_chr_banks(Machine& m);               // sub_8013: the room's background and sprite CHR banks
void animation_tile_lists(Machine& m);          // sub_83EE: the room's animated background banks
void clear_stopwatch(Machine& m);               // sub_90D6_clear_stopwatch_data
void clear_some_stuff(Machine& m);              // sub_9107
void add_score(Machine& m);                     // sub_8BE3: $01-$03 (BCD) to the score, extra lives
void add_life(Machine& m);                      // sub_8C1A_add_1_life (up to 99)
void add_hearts(Machine& m, uint8_t n);         // sub_8C59 (n BCD; up to 99)
void decrease_hearts(Machine& m, uint8_t cost); // sub_8C2F (cost less than 10)
void room_sprite_colors(Machine& m);            // sub_8574: the partner's palette, 3 room colors
void hud_chr_banks(Machine& m);                 // sub_90CD_set_chr_banks: the HUD's background banks
// sub_8B74 (list 0, darker) / sub_8B70 (list 2, brighter): every 6 frames
// a step of the fade (ram_00B4 $FF once done).
void fade_step(Machine& m, uint8_t list);
void enter_stage_state(Machine& m);             // sub_90E2: a stage's state on entering it
void enter_room_state(Machine& m);              // sub_9117: a room's state, its level data cleared
void restart_room(Machine& m);                  // sub_91D5: back to the room's start after a death
void clear_for_continue(Machine& m);            // sub_918B: memory cleared for a continue
void new_game_state(Machine& m);                // loc_907F: lives, health, hearts, a special name's gifts
void new_game_at_checkpoint(Machine& m);        // sub_8F80: from checkpoint ram_002E
void set_checkpoint(Machine& m);                // sub_8FB0: the checkpoint to continue from
void title_cursor(Machine& m);                  // sub_8B55: the title menu's cursor
void game_over_cursor(Machine& m);              // sub_8B29: the game over menu's cursor
void debug_menu(Machine& m);                    // main script 07 (unused)
void flicker_wait(Machine& m);                  // gameplay state 19: flickering, then the saved state
// sub_8FFE / sub_9005: ram_name is a special name (its code in Y: 1 ten
// lives, 2 the 2nd quest, 3-5 a partner); with_lives also checks the first.
bool special_name(Machine& m, bool with_lives);

// stage_events.cpp
bool room_effect(Machine& m);        // sub_9702: the room's raster effect in ram_007D (true), or none
bool on_effect_stairs(Machine& m);   // sub_96D0: climbing stairs at the effect's spot
void effect_irq(Machine& m);         // sub_97E1: the effect's IRQ handler (24 or 13)
void effect_irq_02(Machine& m);      // sub_9802: IRQ handler 02, the wave's offsets cleared
// Gameplay states: 1E the map for the room's exit, 18 leaving a stage on
// foot, 0B / 0C the character swap (horizontal / vertical rooms).
void choose_map(Machine& m);
void exit_on_foot(Machine& m);
void swap_players_h(Machine& m);
void swap_players_v(Machine& m);

// crumbling.cpp
void rising_line(Machine& m);         // sub_B583: the rising line catches the character
bool crumble_metatiles(Machine& m);   // sub_B63E: a metatile row; true once all are done
void vanish_end(Machine& m);          // sub_BA46 (gameplay state 1B's end)
void shaking_room(Machine& m);        // gameplay state 1D
void vanishing_blocks(Machine& m);    // gameplay state 1A

// map_screens.cpp
void map_screen(Machine& m);    // gameplay state 17: the map between stages
void path_choice(Machine& m);   // main script 08: the choice of path after some stages

}  // namespace game
