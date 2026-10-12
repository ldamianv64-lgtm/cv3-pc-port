#pragma once
// Game routines in the banks that are mostly data or the sound engine:
// bank $88 (bank88.cpp), banks $8A-$90 (small_banks.cpp), bank $98
// (sound_test.cpp). Each expects its bank mapped.
#include "runtime/machine.h"

namespace game {

// bank88.cpp
bool try_to_swap(Machine& m);            // sub_B1B4: true if the character swap starts
bool special_object(Machine& m);         // sub_B8EB: true if one of objects 1-$0C is $6C or has flag 02
void swapped_state(Machine& m);          // sub_0x01320B: the new character's state after a swap
void timer_and_spawn(Machine& m);        // sub_0x013358: the timer and the player's start, the part kept
void part_timer_and_spawn(Machine& m);   // sub_0x013364: the part's timer and the player's start
uint8_t height_class(Machine& m, uint8_t x);   // sub_B86D: object x's height class (tbl_B889)
// Kills of object x (m.cpu.x): its drop (sub_0x0135C7), the flames
// (sub_0x01369E), its points (sub_0x013721; X back at ram_006C after);
// and the flags of its AI step against its script's last (sub_0x01361C).
void weapon_drop(Machine& m);
void kill_enemy(Machine& m);
void points_for_kill(Machine& m);
void ai_step_compare(Machine& m);
void boss_death_object(Machine& m);   // sub_0x013AA6: boss x's death (script $65)
// sub_0x0139BC: the weapon hit box against object x ($02/$03 the
// distances to compare); false if no weapon hits.
bool hit_box(Machine& m);

// small_banks.cpp
void break_apart(Machine& m);      // sub_0x017BD1 (bank $8A): object x breaks into rubble
void scene_palettes(Machine& m);   // sub_0x017EC6 (bank $8A; A = which): a scene's palettes
void object_look(Machine& m);      // sub_0x023E31 (bank $90): object x's look from tbl_BE49
bool next_piece(Machine& m);       // sub_0x01BE31 (bank $8C): object x's next piece; true if it did
void direction_toward(Machine& m);   // sub_0x01BE9E (bank $8C): object x's direction to ($04, $05) in $00
void stairs_pointer(Machine& m);   // sub_B53F (bank $8E): the part's stairs list
// sub_B5F2 / sub_B5F6 (bank $8E): the foot of stairs going down (down 1)
// or up (0) near the player; true if found (details in $0A-$0D).
bool find_stairs(Machine& m, uint8_t down);
// sub_B4AE (bank $8E; X = the side): the room's door at the screen's edge;
// true at a door (walking into it starts gameplay state 08).
bool find_door(Machine& m);

// sound_test.cpp
void sound_test(Machine& m);     // main script 0F (bank $98): the hidden sound test
void wave_offsets(Machine& m);   // sub_A3FE (bank $98): the wave split's offsets grow
void six_objects(Machine& m);    // sub_B2E5 (bank $98): six objects $8B in a ring

// crumbling_blocks.cpp (bank $9A)
void crumbling_block(Machine& m);   // sub_B7BF (Y = the block's collision byte): it cracks
void object_block_address(Machine& m);   // sub_B782: the nametable address of object x's block
void attribute_address(Machine& m);      // sub_B9E4: the block's attribute byte address ($14/$15)
void gear_row(Machine& m);          // sub_BDBC: a row of the gears' tiles
void gear_blank_row(Machine& m);    // sub_BDEF: a blank row instead
// spawner_helpers.cpp (bank $94; defeated_bit bank $82)
void boss_colors(Machine& m);    // sub_0x028F8D: the room's sprite colors, a boss's over them
void defeated_bit(Machine& m);   // sub_0x007D22: object x's bit in ram_00F0-00F7
void clear_enemy_slots(Machine& m);    // sub_83BC_clear_objects_data_01_0C
// sub_8F16 / sub_8F73: boss X's sprite banks / colors, if it has its own
// (the original goes on with the X they leave); sub_0x028F39 both.
void own_boss_banks(Machine& m);
void own_boss_look(Machine& m);
void boss_banks_and_look(Machine& m);

}  // namespace game
