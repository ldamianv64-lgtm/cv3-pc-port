// The AI script opcodes' shared parts (ai_*.cpp).
#pragma once

#include <cstdint>

#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/items.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "game/wide_gameplay.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects::ai {

// A step of a script: its arguments are arg(1) to arg(3).
struct Step {
    Machine& m;
    uint8_t x;
    uint16_t at;
    uint8_t arg(int k) const { return m.read(uint16_t(at + k)); }
};

using Op = void (*)(Step);

// Each file puts its opcodes into tbl_BD4F_ai_subscript_handlers' order.
void add_basics_ops(Op* table);
void add_ground_ops(Op* table);
void add_air_ops(Op* table);
void add_spawn_ops(Op* table);
void add_items_ops(Op* table);
void add_chain_ops(Op* table);

// ai_basics.cpp
uint8_t& field(Machine& m, uint16_t base, uint8_t x);
void next(Machine& m, uint8_t x);
void set_flags(Machine& m, uint8_t x, uint8_t f);
void clear_flags(Machine& m, uint8_t x, uint8_t f);
void delete_object(Machine& m, uint8_t x);
void face_player(Machine& m, uint8_t x);
// The player at or right of object x. (Widescreen gameplay: from its
// screen x, so the original's corrections for objects a screen away,
// across(), are not needed; see game/wide_gameplay.h.)
bool player_right_of(Machine& m, uint8_t x);
bool across(Machine& m, uint8_t x);
// Sprite bank $5122 (reg 2) or $5123 (3) as object x sees it: its home's
// for an enemy away from home (the enemy randomizer), else the room's.
uint8_t sprite_bank(Machine& m, uint8_t x, int reg);
void clear_speed(Machine& m, uint8_t x);
void invert_speed_x(Machine& m, uint8_t x);

// The speeds (16 bits: pixels and 1/256ths).
uint16_t speed_x(Machine& m, uint8_t x);
uint16_t speed_y(Machine& m, uint8_t x);
void set_speed_x(Machine& m, uint8_t x, uint16_t v);
void set_speed_y(Machine& m, uint8_t x, uint16_t v);
void set_speed_forward(Machine& m, uint8_t x, uint16_t v);
void add_speed_x(Machine& m, uint8_t x, uint8_t f);
void sub_speed_x(Machine& m, uint8_t x, uint8_t f);
void add_speed_y(Machine& m, uint8_t x, uint8_t fraction);
void sub_speed_y(Machine& m, uint8_t x, uint8_t f);
void invert_speed_y(Machine& m, uint8_t x);
void start_falling(Machine& m, uint8_t x);
uint16_t table_word(Machine& m, uint16_t at);
void op_next_stop(Step s);
void op_next_move(Step s);
void op_next_clear_08(Step s);
void op_next_hide(Step s);
void op_face_player_across_screens(Step s);
void op_wait_config(Step s);
void op_delete_off_screen(Step s);
void op_delete(Step s);
void animation(Machine& m, uint8_t x, uint8_t type, uint8_t set);
void op_picture(Step s);
uint8_t distance(uint8_t a, uint8_t b);
uint8_t distance_x(Machine& m, uint8_t x);
uint8_t distance_y(Machine& m, uint8_t x);

// ai_ground.cpp
uint8_t probe(Machine& m, uint8_t x, uint8_t which);
void snap_to_block(Machine& m, uint8_t x);
void op_bob_9D(Step s);
bool in_flooded_city(Machine& m);
bool sink_in_water(Step s);
void op_bob_for(Step s);

// ai_air.cpp
void water_splash(Machine& m, uint8_t x);
void op_speed_y(Step s);
void aim(Machine& m, uint8_t x, uint8_t dir);

// ai_spawn.cpp
void clear_object(Machine& m, uint8_t i);
void enemy_damage(Machine& m, uint8_t i);
uint8_t free_slot(Machine& m, uint8_t first, uint8_t last);
void fill_with_pieces(Machine& m, uint8_t x, uint8_t dy, uint8_t script);

}  // namespace game::objects::ai
