#pragma once
// The routines every object uses: the collision map lookup (collision.cpp),
// the animation handlers (animation.cpp), moving, contact and hits, the AI
// scripts and the objects' frame.
#include <cstdint>

#include "runtime/machine.h"

namespace game::objects {

// The kind of block (0 is empty space) at the player's position + (dx, dy)
// (sub_0x03FCED), at object i's + (dx, dy) (sub_0x03FC2E, "check for
// reaching position"), or at a point of the screen (sub_0x03FC26).
uint8_t block_at_player(Machine& m, uint8_t dx, uint8_t dy);
uint8_t block_at_object(Machine& m, uint8_t i, uint8_t dx, uint8_t dy);
uint8_t block_at_screen(Machine& m, uint8_t x, uint8_t y);

// sub_0x03EF6C_prepare_animation: object i's type and animation set, from
// the start; sub_0x03EF70 the set alone.
void prepare_animation(Machine& m, uint8_t i, uint8_t type, uint8_t set);
void set_animation_set(Machine& m, uint8_t i, uint8_t set);

// sub_0x03EF85_object_animation_handler: the next frame of object i's
// animation when its timer runs out.
void animate(Machine& m, uint8_t i);
// sub_0x03EF8B: object i's next animation frame now.
void next_sprite(Machine& m, uint8_t i);

// sub_8001_move_object_XY_axis: object i moved by its speed (X: also
// sub_8037 alone), across screens by con_obj_flag_01 (object_motion.cpp).
void move_object(Machine& m, uint8_t i);
void move_object_x(Machine& m, uint8_t i);

// sub_0x02F20B: object x against the player (touching, platforms) and the
// player's weapons (combat.cpp).
void contact_and_hits(Machine& m, uint8_t x);
// sub_B584: object x's state cleared at a kill's end (combat.cpp).
void clear_killed(Machine& m, uint8_t x);

// sub_0x02FD09_ai_script_handler: a step of object x's AI script
// (ai_script.cpp).
void run_ai_script(Machine& m, uint8_t x);

// sub_0x0284FA_spawners_handler: the enemy spawners' steps (spawners.cpp).
void run_spawners(Machine& m);

// Loading a block's spawners and candles as the camera moves
// (spawner_loading.cpp): across at the start (sub_0x028057) and while
// scrolling (sub_0x02809A); up and down likewise (sub_0x028208 /
// sub_0x028272). sub_0x0284AE: items gone when the players swap.
void load_spawners_across(Machine& m);
void load_spawners_scrolling(Machine& m);
void load_spawners_vertical(Machine& m);
void load_spawners_vertical_scrolling(Machine& m);
void clear_items(Machine& m);

// sub_0x00801C (bank $84): the level objects $79-$8F (level_objects.cpp).
void run_level_objects(Machine& m);

// Loading the level objects as the camera moves (level_loader.cpp):
// across at the start (loc_0x009D40) and while scrolling (sub_0x009FBA);
// up and down likewise (sub_0x009D27 / sub_0x009EE6).
void load_level_objects_across(Machine& m);
void load_level_objects_scrolling(Machine& m);
void load_level_objects_vertical(Machine& m);
void load_level_objects_vertical_scrolling(Machine& m);

// sub_0x024011 (bank $92): boss object x's frame (bosses.cpp). The parts
// shared with banks $86 / $98: clearing an object (sub_873A, its data only
// sub_8745) and damage from a hit (sub_88E0 the boss, sub_8905 a part).
void run_boss(Machine& m, uint8_t x);
void boss_clear_object(Machine& m, uint8_t x);
void boss_clear_data(Machine& m, uint8_t x);
void boss_damage(Machine& m, uint8_t x, uint8_t offset);
void boss_damage_part(Machine& m, uint8_t x, uint8_t offset);

// sub_0x00AFAD: the hidden blocks in slots $1A / $1B (hidden_blocks.cpp).
void run_hidden_blocks(Machine& m);

// loc_8070 (bank $84): a step of level object x's script (level_scripts.cpp).
void run_level_script(Machine& m, uint8_t x);

// sub_FDE3: the objects' frame (object_frame.cpp).
void object_frame(Machine& m);
// ofs_0x032FEA (bank $98): level object $8A, a boss room's platform x
// (boss_platforms.cpp).
void boss_platform(Machine& m, uint8_t x);

}  // namespace game::objects
