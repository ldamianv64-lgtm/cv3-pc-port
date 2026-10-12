#pragma once
// Shared by the player files (player.cpp and player_*.cpp). See player.cpp.
#include <cstdint>

#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/objects.h"
#include "game/small_banks.h"
#include "game/rewrite.h"
#include "game/wide_gameplay.h"
#include "runtime/machine.h"
#include "names/val.h"

namespace game::player {

constexpr uint8_t kWeapon = con_obj_index_weapon;

inline uint8_t& state(Machine& m) { return m.ram[ram_plr_state]; }

// sub_0x03FCED: the kind of block at the player's position + (dx, dy);
// 0 is empty space (see collision.cpp).
inline uint8_t block_at(Machine& m, uint8_t dx, uint8_t dy) { return objects::block_at_player(m, dx, dy); }

inline bool solid_at(Machine& m, uint8_t dx, uint8_t dy) { return block_at(m, dx, dy) != 0; }

inline void forbid_pausing(Machine& m) { m.ram[ram_pause_ability_flag] = 1; }   // sub_E5CE
inline void allow_pausing(Machine& m) { m.ram[ram_pause_ability_flag] = 0; }    // sub_E5CA

// sub_8398_kill_player.
inline void kill_player(Machine& m) {
    if (m.ram[ram_00BF_death_script] != 0) return;
    m.ram[ram_hp_player] = 0;
    state(m) = con_plr_state_death;
    m.ram[ram_00BF_death_script] = 0x80;
}

// sub_8A02: puts the player's feet on the 16-pixel block grid.
inline void snap_to_block(Machine& m) {
    uint8_t& y = m.ram[ram_plr_pos_Y_lo];
    if (!(m.ram[ram_blk_scroll_type] & 0x80)) {
        y &= 0xF0;
        return;
    }
    uint8_t cam = m.ram[ram_cam_pos_lo];   // vertical blocks: on the world grid
    y = uint8_t(((y + cam) & 0xF0) - cam + 3);
}

// A pointer (.word) and a big-endian value (.dbyt) from the ROM.
inline uint16_t word_at(Machine& m, uint16_t addr) { return uint16_t(m.read(addr) | m.read(uint16_t(addr + 1)) << 8); }
inline uint16_t word_be(Machine& m, uint16_t addr) { return uint16_t(m.read(addr) << 8 | m.read(uint16_t(addr + 1))); }

// What check_floor found (sub_8421 / sub_841D).
enum class Floor { kNone, kStanding, kKilled };

// player_motion.cpp
Floor check_floor(Machine& m, uint8_t depth);
bool wall_at(Machine& m, uint8_t dx, uint8_t dy);
uint16_t speed_x(Machine& m);
uint16_t speed_y(Machine& m);
void air_motion(Machine& m);
void air_move(Machine& m);
void air_move_y(Machine& m);
void clear_speed_y(Machine& m);
void gravity(Machine& m);
void ground_effects(Machine& m);
void move_x(Machine& m);
void move_x_free(Machine& m);
void move_y(Machine& m);
void set_speed_x(Machine& m, uint16_t speed);
void set_object_speed_x(Machine& m, uint8_t x, uint16_t speed);
void set_speed_y(Machine& m, uint16_t speed);
void start_fall_arc(Machine& m, uint8_t x = 0);
void jump_arc(Machine& m, uint8_t x = 0);
void take_off(Machine& m, uint8_t x, uint8_t buttons);

bool at_drop(Machine& m);
bool ceiling_blocks_jump(Machine& m);
bool special_ground_walk(Machine& m, bool left);
bool spikes_overhead(Machine& m);
bool stairs_off_screen(Machine& m);
bool wall_ahead(Machine& m);
void rotation_motion(Machine& m);
void spike_death(Machine& m);
void splash(Machine& m);
void swing_motion(Machine& m);

// player_states.cpp
bool whip_on_ground_done(Machine& m);
void animate_and_move(Machine& m);
void land_animate_and_move(Machine& m);
void move(Machine& m);
void set_state_and_animation(Machine& m, uint8_t s);
void stand_up_unless_down(Machine& m);
void start_falling(Machine& m);
void start_whip(Machine& m, uint8_t s);
void state_28(Machine& m);
void state_death(Machine& m);
void state_duck(Machine& m);
void state_fall_to_death(Machine& m);
void state_idle(Machine& m);
void state_idle_on_stairs(Machine& m);
void state_init(Machine& m);
void state_jump(Machine& m);
void state_knockback(Machine& m);
void state_onto_stairs(Machine& m);
void state_stairs_next_block(Machine& m);
void state_step(Machine& m);
void state_subweapon_jump(Machine& m);
void state_subweapon_on_ground(Machine& m);
void state_subweapon_on_stairs(Machine& m);
void state_take_off(Machine& m);
void state_walk(Machine& m);
void state_walk_to_stairs(Machine& m);
void state_whip_duck(Machine& m);
void state_whip_jump(Machine& m);
void state_whip_on_ground(Machine& m);
void state_whip_on_stairs(Machine& m);
void subweapon_jump(Machine& m, void (*air)(Machine&));
void whip_jump(Machine& m, void (*air)(Machine&));

// stair_jumps.cpp (enhancement)
bool jump_off_stairs(Machine& m);
bool catch_stairs(Machine& m);
void stairs_animation(Machine& m);

// player_grant.cpp
void grant_start_falling(Machine& m);
void grant_duck(Machine& m);
void grant_jump(Machine& m);
void grant_on_ceiling(Machine& m);
void grant_on_wall(Machine& m);
void grant_state_34(Machine& m);
void grant_state_36(Machine& m);
void grant_state_38(Machine& m);
void grant_state_3A(Machine& m);
void grant_state_3C(Machine& m);
void grant_state_3E(Machine& m);
void grant_state_40(Machine& m);
void grant_state_42(Machine& m);
void grant_subweapon_jump(Machine& m);
void grant_subweapon_on_ceiling(Machine& m);
void grant_subweapon_on_wall(Machine& m);
void grant_take_off(Machine& m);
void grant_walk(Machine& m);
void grant_wall_dash(Machine& m);
void grant_whip_duck(Machine& m);
void grant_whip_jump(Machine& m);
void grant_whip_on_ground(Machine& m);
void set_animation_set(Machine& m, uint8_t set);

// player_alucard.cpp
void alucard_none(Machine&);
void bat_sprites(Machine& m);
void press_transform(Machine& m);
void alucard_shoot_ducking(Machine& m);
void alucard_to_bat(Machine& m);
void alucard_turning_to_bat(Machine& m);
void bat_bounce(Machine& m);
void bat_bounce_start(Machine& m);
void bat_carried(Machine& m);
void bat_carried_low(Machine& m);
void bat_flap(Machine& m);
void bat_fly(Machine& m);
void bat_to_alucard(Machine& m);
void bat_turning_back(Machine& m);

// player.cpp
void knock_back(Machine& m, bool on_stairs);

// player_weapons.cpp. The slot arguments are for the doppelganger, which
// runs these on its own slots (see player.h).
bool shoot_fireballs(Machine& m, uint8_t first = 0x14);
bool throw_animation(Machine& m, uint8_t x = 0);
bool throw_subweapon(Machine& m);
bool throw_into_slots(Machine& m, uint8_t& x, uint8_t subweapon, uint8_t extra);
bool whip_animation(Machine& m, uint8_t owner = 0, uint8_t slot = kWeapon);
void clear_weapon(Machine& m, uint8_t slot = kWeapon);
void clear_hit_flags(Machine& m, uint8_t slot);
void subweapons(Machine& m);
bool subweapon_frame(Machine& m, uint8_t i);
void doppelganger_subweapon(Machine& m, uint8_t i);
void whip_stand_up_frame(Machine& m);

// player_subweapons.cpp
bool run_subweapon(Machine& m, uint8_t i);

}  // namespace game::player
