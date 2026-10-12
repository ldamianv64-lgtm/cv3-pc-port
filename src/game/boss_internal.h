// The parts of the bosses (bosses.cpp) their scripts (boss_script.cpp) use.
#pragma once

#include <cstdint>

#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects::boss {

inline uint8_t& field(Machine& m, uint16_t base, uint8_t x) { return m.ram[base + x]; }
inline uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

// sub_8766_try_to_create_object: object `id` in a free slot 01-0C (sub_87C5:
// 01-12) at object x (sub_8779: a bit lower for some). Y: the new slot, or
// as it was if there was none.
struct Made {
    bool found;
    uint8_t y;
};
Made create_object(Machine& m, uint8_t x, uint8_t id, uint8_t y);

// sub_87F4: the boss beaten ($08: whether it stays): its death sound, then
// (ram_07F3 2) the orb (or the next boss), made with Y as given. C as the
// original's.
bool boss_death(Machine& m, uint8_t x, uint8_t stays, uint8_t y);

// sub_A13B_generate_random_number: the next ram_random; its low nibble.
uint8_t random(Machine& m);

// sub_0x03FF40: the direction (ram_0000_t07B, 00-1F) from object x to the
// point $04 / $05. X: the original's after it.
uint8_t direction(Machine& m, uint8_t& x);

// sub_864F: script s (bit 7 kept) from its start.
void set_script(Machine& m, uint8_t x, uint8_t s);
// sub_A4C3: the script, without bit 7.
inline uint8_t script_of(Machine& m, uint8_t x) { return field(m, ram_obj_ai_script, x) & 0x7F; }
// sub_8661_add_points_to_score: `thousands` (BCD) points. Y: the original's after.
void add_points(Machine& m, uint8_t x, uint8_t thousands);
// sub_8608: the player's side ($17: 1 left; but boss 01 far up or down
// keeps its own) and distance across ($00).
void player_side(Machine& m, uint8_t x);
// sub_8643: facing the player's side; its direction (tbl_864D).
uint8_t face_side(Machine& m, uint8_t x);
// sub_85EE: hidden while a screen away, else moving.
void hide_while_away(Machine& m, uint8_t x);
// sub_8231: a hit only clinks.
void clink(Machine& m, uint8_t x);
// sub_870B: one more object 11 (at most 2, ram_obj_config) at x. Y: it.
bool add_object_11(Machine& m, uint8_t x, uint8_t& y);
// sub_87C5: like create_object, in slots 01-12.
Made create_object_12(Machine& m, uint8_t x, uint8_t id, uint8_t y);
// sub_0x03EF7E_object_animation_handler: type and set, then a frame.
void animation(Machine& m, uint8_t x, uint8_t type, uint8_t set);
// A routine elsewhere called with X = x; X as it leaves it.
template <class F>
uint8_t call_x(Machine& m, uint8_t x, F f) {
    m.cpu.x = x;
    f(m);
    return m.cpu.x;
}

// The fight and intro handlers of bank $92 by address (boss_handlers.cpp):
// false if there is none in C++.
bool run_handler(Machine& m, uint8_t x, uint16_t at);

// sub_0x02597D: object x's speed $05 (tbl_99ED) the way of direction
// `way` (00-1F).
void speed_toward(Machine& m, uint8_t x, uint8_t way);

// sub_A500 / sub_AB98 (bank $92, for bank $86 too): boss 02's parts; the
// boss beaten (5000 points).
void make_parts_02(Machine& m, uint8_t x);
void beaten_04(Machine& m, uint8_t x);

// Bank $86's fight and intro handlers by address (boss_bank86.cpp), run
// with bank $86 mapped: false if there is none in C++.
bool run_handler_86(Machine& m, uint8_t x, uint16_t at);
// The doppelganger's (boss_bank98.cpp), with bank $98 mapped.
bool run_handler_98(Machine& m, uint8_t x, uint16_t at);

// The handlers in other banks (bank $86's, boss_extra.cpp's), with that
// bank mapped.
bool run_handler_far(Machine& m, uint8_t x, uint8_t bank, uint16_t at);

// The script step's command (tbl_8671) for boss x, with its parameters at
// ($02): false if it has none in C++.
bool run_command(Machine& m, uint8_t x, uint8_t command);

}  // namespace game::objects::boss
