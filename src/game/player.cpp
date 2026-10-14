// The player, rewritten from bank_9C.asm. This file has the frame, the
// level timer, damage and the state tables; player_motion.cpp moving, the
// floor, gravity and what carries the player; player_states.cpp the states
// all characters share; player_grant.cpp and player_alucard.cpp their own;
// player_weapons.cpp the whip and throwing, player_subweapons.cpp the
// subweapons in flight (shared declarations: player_internal.h).
//
// The player is object slot 0 (ram_plr_* = ram_obj_* + 0). Each frame
// (player_frame) runs the level timer and the stopwatch, the subweapons,
// what touched the player (contact), the character's state
// (ram_plr_state, con_plr_state_*), and then falling out of the screen,
// water, and a few area effects.
//
// The four characters (ram_plr_id: Trevor, Sypha, Grant, Alucard) each have
// a table of states (see Dispatch); most states are shared. The weapon
// slot (con_obj_index_weapon) doubles as scratch for several states: its
// ram_05C1/05D8/05EF entries count frames. All of bank $9C's player code
// is here. The doppelganger (bank $98) runs several of the routines on its
// own slots: see doppelganger_routine.
//
// Where the original ends a routine early by popping its caller's return
// address ("PLA PLA"), the C++ returns a flag instead (check_floor,
// contact).
#include "game/player.h"

#include <stdexcept>

#include "game/player_internal.h"

namespace game {

namespace player {

// --- The level timer (BCD, 3 digits in ram_blk_timer_x00 / _0xx) -----------------

// sub_0x0389B3_decrease_blk_timer / sub_89CF_decrease_timer.
void decrease_blk_timer(Machine& m) {
    uint8_t ones = m.ram[ram_blk_timer_0xx] & 0x0F, tens = m.ram[ram_blk_timer_0xx] & 0xF0;
    uint8_t hundreds = m.ram[ram_blk_timer_x00] & 0x0F, thousands = m.ram[ram_blk_timer_x00] & 0xF0;
    if (ones-- == 0) {   // borrow: 9 in BCD
        ones = uint8_t(ones - 6);
        if (tens < 0x10) {
            tens = uint8_t(tens - 0x10 - 0x60);
            if (hundreds-- == 0) {
                hundreds = uint8_t(hundreds - 6);
                thousands = uint8_t(thousands - 0x10);
            }
        } else {
            tens -= 0x10;
        }
    }
    m.ram[ram_blk_timer_0xx] = uint8_t((ones & 0x0F) | tens);
    m.ram[ram_blk_timer_x00] = uint8_t((hundreds & 0x0F) | thousands);
}

// sub_8996_check_and_decrease_blk_timer: time up kills the player.
void tick_blk_timer(Machine& m) {
    if ((m.ram[ram_blk_timer_0xx] | m.ram[ram_blk_timer_x00]) == 0) {
        kill_player(m);
        clear_weapon(m);
        return;
    }
    decrease_blk_timer(m);
}

// --- Damage -------------------------------------------------------------------------------
// The collisions with objects leave what touched the player in
// ram_0081_damage_type: the damage in the high nibble (F: instant death)
// and a kind of contact in the low one (see ram_008B), or $0D/$0E for
// the two scene triggers.

// sub_8263_deal_damage_to_player: the damage (tbl_830C_damage, by the
// character's scale in tbl_82E4_damage) off the health. True if dead.
bool deal_damage(Machine& m) {
    uint8_t level = m.ram[ram_0081_damage_type] >> 4;
    if (level == 0x0F) {
        m.ram[ram_hp_player] = 0;
        return true;
    }
    uint16_t scale = m.read(uint16_t(lbl::tbl_82E4_damage + m.ram[ram_plr_id] * 2)) |
                     m.read(uint16_t(lbl::tbl_82E4_damage + m.ram[ram_plr_id] * 2 + 1)) << 8;
    uint8_t damage = m.read(uint16_t(lbl::tbl_830C_damage + m.read(uint16_t(scale + level))));
    uint8_t& hp = m.ram[ram_hp_player];
    hp = hp >= damage ? uint8_t(hp - damage) : 0;
    return hp == 0;
}

// bra_81D1 / loc_820B_player_dies_from_damage: knockback (state 26; the
// state hit in is kept in the weapon slot). On stairs the player only
// flinches; elsewhere he is thrown back (away from the side ram_0090
// says the hit came from) and dies on landing if his health is gone.
void knock_back(Machine& m, bool on_stairs) {
    play_sound(m, m.read(uint16_t(lbl::tbl_8294_dmc_player_is_hit + m.ram[ram_plr_id])));
    clear_weapon(m);
    m.ram[ram_plr_spr_A] = 0;
    m.ram[ram_05C1_wpn + kWeapon] = state(m);
    m.ram[ram_05D8_wpn + kWeapon] = 0x20;
    m.ram[ram_05EF_wpn + kWeapon] = on_stairs;
    m.ram[ram_invinc_timer] = 0x78;
    state(m) = con_plr_state_knockback;
    if (on_stairs) return;
    m.ram[ram_plr_anim_id] = 0x10;
    set_speed_y(m, 0xFE00);
    bool from_right = m.ram[ram_0090] != 0;
    m.ram[ram_plr_facing] = from_right;
    set_speed_x(m, from_right ? 0x0100 : 0xFF00);
}

// bra_81A2: a hit, unless invincible. tbl_8298_deal_or_skip_damage lists
// per character the states where it is different: 1 on stairs, 0 no
// damage at all.
void hit(Machine& m) {
    if ((m.ram[ram_invinc_timer] | m.ram[ram_00AD_timer]) != 0) return;
    uint16_t list = m.read(uint16_t(lbl::tbl_8298_deal_or_skip_damage + m.ram[ram_plr_id] * 2)) |
                    m.read(uint16_t(lbl::tbl_8298_deal_or_skip_damage + m.ram[ram_plr_id] * 2 + 1)) << 8;
    for (uint8_t i = 0;; i += 2) {
        uint8_t s = m.read(uint16_t(list + i));
        if (s & 0x80) {   // bra_8208_FF
            deal_damage(m);
            knock_back(m, false);
            return;
        }
        if (s != state(m)) continue;
        if (m.read(uint16_t(list + i + 1)) == 0) return;
        knock_back(m, !deal_damage(m));
        return;
    }
}

// sub_80B9: in the final Clock Tower block (0E-01-01), the far left end at
// the height of the exit is the $0E trigger.
void clock_tower_exit(Machine& m) {
    if ((m.ram[ram_cam_pos_lo] | m.ram[ram_cam_pos_hi]) != 0 || m.ram[ram_plr_pos_X_lo] >= 0x40) return;
    uint8_t d = uint8_t(m.ram[ram_plr_pos_Y_lo] - 0x70);
    if (m.ram[ram_plr_pos_Y_lo] < 0x70) d ^= 0xFF;
    if (d < 8) m.ram[ram_0081_damage_type] = 0x0E;
}

// sub_80D9: before the state: blinking while invincible, the ducking
// hitbox, then what touched the player. True if the player's frame ends
// here (the original pops its caller's return address).
bool contact(Machine& m) {
    if (m.ram[ram_blk_id_hi] == 0x0E && m.ram[ram_blk_id_lo] == 1 && m.ram[ram_blk_id_fr] == 1) clock_tower_exit(m);
    bool ducking = state(m) == con_plr_state_duck || state(m) == con_plr_state_normal_atk_duck;
    m.ram[ram_copy_plr_id] = uint8_t(m.ram[ram_plr_id] + (ducking ? 4 : 0));
    if (m.ram[ram_00AF] != 0) m.ram[ram_00AF]--;
    if (m.ram[ram_00BF_death_script] != 0) return false;
    uint8_t flags = con_obj_flag_00;
    if (m.ram[ram_invinc_timer] != 0) {   // blinks: hidden on even frames
        m.ram[ram_invinc_timer]--;
        if (!(m.ram[ram_frm_cnt] & 1)) flags = con_obj_flag_not_visible;
    }
    m.ram[ram_plr_flags] = flags;
    if (m.ram[ram_00B7_flag] != 0) {   // bra_8139: level script state 19 takes over
        m.ram[ram_00B7_flag] = 0;
        m.ram[ram_009F_copy_002A_script] = m.ram[ram_002A_script];
        m.ram[ram_002A_script] = con_002A_19;
        state(m) |= con_plr_state_80;
        m.ram[ram_screen_timer_lo] = 0x2C;
        return true;
    }
    uint8_t type = m.ram[ram_0081_damage_type];
    if (type == 0x0D) {   // bra_818F: the cutscene pose (state 28) for 60 frames
        clear_weapon(m);
        m.ram[ram_05C1_wpn + kWeapon] = 0x3C;
        state(m) = con_plr_state_28;
        m.ram[ram_05D8_wpn + kWeapon] = 0;
    } else if (type == 0x0E) {   // bra_8154: on the floor (in the Clock Tower, or at the block's start): level script state 18
        if (!solid_at(m, 0x00, 0x10)) return false;
        if (m.ram[ram_blk_id_hi] != 1 && m.ram[ram_cam_pos_lo] != 0) return false;
        if (state(m) != con_plr_state_idle_on_ground && state(m) != con_plr_state_move_on_ground) return false;
        snap_to_block(m);
        if (m.ram[ram_plr_id] == 2) m.ram[ram_plr_pos_Y_lo] += 4;
        m.ram[ram_002A_script] = con_002A_18;
        m.ram[ram_006B_subscript] = 0;
    } else if (type & 0xF0) {
        hit(m);
    }
    return false;
}

// --- After the state ------------------------------------------------------------------------

// loc_8CF9: off the bottom of the screen: falling to death (state 2C).
void start_fall_to_death(Machine& m) {
    clear_weapon(m);
    if (m.ram[ram_plr_spd_Y_lo] & 0x80) set_speed_y(m, 0);
    m.ram[ram_00BF_death_script] = 0x80;
    state(m) = con_plr_state_2C;
}

// sub_8BC0: falling out of the screen, and water. Water is below a height
// per area (tbl_8C56 for areas $5x and $7x) or, in area $60, at the two
// ends of the block below Y $C0. It kills with a splash (sub_8C58);
// the bat only splashes, every 4th frame.
void out_of_bounds(Machine& m) {
    if (m.ram[ram_00BF_death_script] != 0 || m.ram[ram_002A_script] == con_002A_10) return;
    uint8_t area = m.ram[ram_007D];
    uint8_t y = m.ram[ram_plr_pos_Y_lo];
    bool water = false;
    if ((area & 0xF0) == 0x50 || (area & 0xF0) == 0x70) {
        if (m.read(uint16_t(lbl::tbl_8C56_plr_pos_Y_lo + (area & 0x0F))) >= y) return;
        water = true;
    } else if ((area & 0xF0) == 0x60 && (area & 0x0F) == 0) {
        if (y < 0xC0) return;
        uint16_t world_x = uint16_t(m.ram[ram_plr_pos_X_lo] + (m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]));
        water = world_x < 0x0120 || world_x >= 0x02C0;
    }
    if (water) {   // bra_8C09
        if (m.ram[ram_copy_plr_id] != 8) {
            splash(m);
            start_fall_to_death(m);
            return;
        }
        if ((m.ram[ram_frm_cnt] & 3) == 0) {
            splash(m);
            return;
        }
    }
    // bra_8BDB: off the bottom; in levels scrolling down automatically,
    // the top of the screen kills too.
    if (y >= 0xE0) {
        start_fall_to_death(m);
    } else if (m.ram[ram_blk_scroll_type] == 0x83 && y < 0x18) {
        kill_player(m);
    }
}

// loc_8D13: in areas $30 and $31 a sound every 16 frames, louder within
// 128 pixels of a spot (tbl_8E76), and on an object's conveyor (ram_008B
// 8, 9) object $1A shows an effect at the player's head (positions per
// animation in tbl_8DE3); area $41 has its own sound.
void area_effects(Machine& m) {
    auto clear_effect = [&] { m.ram[ram_obj_anim_id + con_obj_index_1A] = 0; };
    if (m.ram[ram_002A_script] == con_002A_1B) {
        clear_effect();
        return;
    }
    uint8_t area = m.ram[ram_007D];
    if (area == 0x41) {
        if ((m.ram[ram_frm_cnt] & 0x0F) == 0) play_sound(m, con_sfx_20);
        return;
    }
    if (area != 0x30 && area != 0x31) return;
    if ((m.ram[ram_frm_cnt] & 0x0F) == 0) {
        // (sic) one pixel off: the carry from the area comparison is added in
        uint16_t world_x = uint16_t(m.ram[ram_plr_pos_X_lo] + (m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]) + 1);
        uint16_t spot = uint16_t(m.read(uint16_t(lbl::tbl_8E76 + (area & 0x0F) * 2)) << 8 |
                                 m.read(uint16_t(lbl::tbl_8E76 + (area & 0x0F) * 2 + 1)));
        uint16_t d = uint16_t(spot - world_x);
        play_sound(m, (d < 0x80 || d >= 0xFF80) ? con_sfx_25 : con_sfx_20);
    }
    uint8_t contact = m.ram[ram_008B];
    if ((m.ram[ram_00BF_death_script] & 0x80) || (contact != 8 && contact != 9)) {
        clear_effect();
        return;
    }
    uint16_t list = m.read(uint16_t(lbl::tbl_8DE3 + m.ram[ram_plr_id] * 2)) |
                    m.read(uint16_t(lbl::tbl_8DE3 + m.ram[ram_plr_id] * 2 + 1)) << 8;
    for (uint8_t i = 0;; i += 3) {
        uint8_t animation = m.read(uint16_t(list + i));
        if (animation == 0xFF) return;
        if (animation != m.ram[ram_plr_anim_id]) continue;
        uint8_t dx = m.read(uint16_t(list + i + 1));
        uint8_t x = m.ram[ram_plr_facing] ? uint8_t(m.ram[ram_plr_pos_X_lo] + dx) : uint8_t(m.ram[ram_plr_pos_X_lo] - dx);
        m.ram[ram_obj_pos_X_lo + con_obj_index_1A] = x;
        uint8_t y = uint8_t(m.ram[ram_plr_pos_Y_lo] + m.read(uint16_t(list + i + 2)));
        if (y < 0x38) {
            clear_effect();
            return;
        }
        m.ram[ram_obj_pos_Y_lo + con_obj_index_1A] = y;
        m.ram[ram_obj_anim_id + con_obj_index_1A] = 0x62;
        m.ram[ram_obj_spr_A + con_obj_index_1A] = 0;
        m.ram[ram_obj_flags + con_obj_index_1A] = con_obj_flag_00;
        return;
    }
}

// --- Dispatch -----------------------------------------------------------------------------
// The characters' state tables (sub_937B_Trevor_state_handler and the
// others, by ram_plr_state). Trevor and Sypha share all their states (her
// subweapon entries jump to the same code); Grant and Alucard replace some
// and add their own from state 30.

using State = void (*)(Machine&);

constexpr State kTrevorStates[] = {
    state_init,                  // 00
    state_idle,                  // 02 idle on the ground
    state_walk,                  // 04
    state_take_off,              // 06
    state_jump,                  // 08
    state_duck,                  // 0A
    state_jump,                  // 0C fall
    state_walk_to_stairs,        // 0E
    state_onto_stairs,           // 10
    state_idle_on_stairs,        // 12
    state_step,                  // 14 moving on stairs
    state_stairs_next_block,     // 16
    state_whip_on_ground,        // 18
    state_whip_jump,             // 1A
    state_whip_duck,             // 1C
    state_whip_on_stairs,        // 1E
    state_subweapon_on_ground,   // 20
    state_subweapon_jump,        // 22
    state_subweapon_on_stairs,   // 24
    state_knockback,             // 26
    state_28,                    // 28
    state_28,                    // 2A
    state_fall_to_death,         // 2C
    state_death,                 // 2E
};

constexpr State kGrantStates[] = {
    state_init,                   // 00
    state_idle,                   // 02
    grant_walk,                   // 04
    grant_take_off,               // 06
    grant_jump,                   // 08
    grant_duck,                   // 0A
    grant_jump,                   // 0C fall
    state_walk_to_stairs,         // 0E
    state_onto_stairs,            // 10
    state_idle_on_stairs,         // 12
    state_step,                   // 14
    state_stairs_next_block,      // 16
    grant_whip_on_ground,         // 18
    grant_whip_jump,              // 1A
    grant_whip_duck,              // 1C
    state_whip_on_stairs,         // 1E
    state_subweapon_on_ground,    // 20
    grant_subweapon_jump,         // 22
    state_subweapon_on_stairs,    // 24
    state_knockback,              // 26
    state_28,                     // 28
    state_28,                     // 2A
    state_fall_to_death,          // 2C
    state_death,                  // 2E
    grant_on_wall,                // 30
    grant_on_ceiling,             // 32
    grant_state_34,               // 34 ceiling -> wall
    grant_state_36,               // 36
    grant_state_38,               // 38 wall -> ceiling
    grant_state_3A,               // 3A
    grant_state_3C,               // 3C wall -> floor
    grant_state_3E,               // 3E
    grant_state_40,               // 40 floor -> wall
    grant_state_42,               // 42
    grant_wall_dash,              // 44
    grant_subweapon_on_wall,      // 46
    grant_subweapon_on_ceiling,   // 48
};

constexpr State kAlucardStates[] = {
    state_init,                  // 00
    state_idle,                  // 02
    state_walk,                  // 04
    state_take_off,              // 06
    state_jump,                  // 08
    state_duck,                  // 0A
    state_jump,                  // 0C fall
    state_walk_to_stairs,        // 0E
    state_onto_stairs,           // 10
    state_idle_on_stairs,        // 12
    state_step,                  // 14
    state_stairs_next_block,     // 16
    alucard_none,                // 18 (no whip)
    alucard_none,                // 1A
    alucard_shoot_ducking,       // 1C
    alucard_none,                // 1E
    state_subweapon_on_ground,   // 20
    state_subweapon_jump,        // 22
    state_subweapon_on_stairs,   // 24
    state_knockback,             // 26
    state_28,                    // 28
    state_28,                    // 2A
    state_fall_to_death,         // 2C
    state_death,                 // 2E
    alucard_to_bat,              // 30
    alucard_turning_to_bat,      // 32
    bat_fly,                     // 34
    bat_bounce_start,            // 36
    bat_bounce,                  // 38
    bat_flap,                    // 3A
    bat_to_alucard,              // 3C
    bat_turning_back,            // 3E
    bat_carried,                 // 40
    bat_carried_low,             // 42
};

template <size_t N>
void run_state(Machine& m, const State (&states)[N]) {
    uint8_t s = state(m);
    if ((s & 1) || s / 2 >= N) throw std::runtime_error("player: no handler for ram_plr_state");
    states[s / 2](m);
}

}  // namespace player

void player_frame(Machine& m) {
    using namespace player;
    // (stair jumps) Out of the air again (not taking off, jumping or
    // falling): Down catches stairs again, and a new jump is a new one.
    if (state(m) != con_plr_state_jump && state(m) != con_plr_state_fall && state(m) != con_plr_state_06)
        m.stairs_let_go = m.stairs_in_air = m.stairs_jumped_off = false;
    // Hurry-up beep under 20 seconds, the level timer once a second.
    if (m.ram[ram_blk_timer_x00] == 0 && m.ram[ram_blk_timer_0xx] < 0x20 && (m.ram[ram_frm_cnt] & 0x3F) == 0)
        play_sound(m, con_sfx_low_time);
    if ((m.ram[ram_frm_cnt] & 0x3F) == 0) tick_blk_timer(m);
    // The stopwatch freezes enemies (and the music) for ram_stopwatch_timer frames.
    if (m.ram[ram_stopwatch_flag]) {
        if (--m.ram[ram_stopwatch_timer] == 0) {
            m.ram[ram_stopwatch_flag] = 0;
            m.ram[ram_06C9_se_flag] = 0;
        }
        if ((m.ram[ram_stopwatch_timer] & 0x3F) == 0) play_sound(m, con_sfx_stopwatch_tick);
    }
    subweapons(m);
    if (state(m) & con_plr_state_80) return;
    if (contact(m)) return;
    m.ram[ram_00CF] = m.ram[ram_008B];
    m.ram[ram_008B] = m.ram[ram_0081_damage_type] & 0x0F;
    m.ram[ram_0081_damage_type] = 0;
    if (m.ram[ram_blk_scroll_type] & 0x80) {   // vertical blocks
        uint8_t cam = m.ram[ram_cam_pos_lo];
        m.ram[ram_00D0_pos_X_lo] =
            (m.ram[ram_blk_scroll_type] & 0x01) ? uint8_t(((0x30 + cam) & 0xF0) - cam + 3) : 0;
    }
    m.ram[ram_camera_movement_direction] = 2;   // not moving
    switch (m.ram[ram_plr_id]) {
    case 0:   // Trevor
    case 1:   // Sypha
        run_state(m, kTrevorStates);
        break;
    case 2:
        run_state(m, kGrantStates);
        break;
    default:
        bat_sprites(m);
        press_transform(m);
        run_state(m, kAlucardStates);
        break;
    }
    if (state(m) & con_plr_state_80) return;
    out_of_bounds(m);
    area_effects(m);
}

}  // namespace game
