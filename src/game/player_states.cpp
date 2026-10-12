// player_states.cpp: the states all characters share (from bank_9C.asm).
#include <stdexcept>

#include "game/player_internal.h"

namespace game::player {

// --- States shared by all characters --------------------------------------------------

// 00: ofs_Trevor_state_8AC5_00: the character's object type, then idle.
void state_init(Machine& m) {
    m.ram[ram_plr_type] = m.read(uint16_t(lbl::tbl_8ADA + m.ram[ram_plr_id]));
    m.ram[ram_plr_anim_id] = 2;
    state(m) += 2;   // -> con_plr_state_idle_on_ground
}

// 2E: ofs_Trevor_state_8ADE_2E_death, run by ram_00BF_death_script.
void death_fall_animation(Machine& m) {   // sub_8B1A: two frames, the body sinks a little
    if (--m.ram[ram_plr_anim_timer] != 0) return;
    uint8_t step = m.ram[ram_plr_anim_cnt];
    uint8_t i = uint8_t(step << 1);
    m.ram[ram_plr_anim_id] = m.read(uint16_t(lbl::tbl_8B4B + i));
    m.ram[ram_plr_anim_timer] = m.read(uint16_t(lbl::tbl_8B4B + 1 + i));
    uint8_t j = uint8_t((m.ram[ram_plr_id] << 1) + step);
    m.ram[ram_plr_pos_Y_lo] += m.read(uint16_t(lbl::tbl_8B4F_pos_Y + j));
    m.ram[ram_plr_anim_cnt]++;
}

// loc_8BA7: after the death music's delay, the death script takes over.
void death_wait(Machine& m) {
    if (--m.ram[ram_05C1_wpn + kWeapon] != 0) return;
    m.ram[ram_main_script] = con_0018_death;
    m.ram[ram_0019_subscript] = 0;
    state(m) |= con_plr_state_80;
    allow_pausing(m);
}

void state_death(Machine& m) {
    switch (m.ram[ram_00BF_death_script] & 0x7F) {
    case 0:   // ofs_004_8AEB_00
        m.ram[ram_plr_anim_cnt] = 0;
        m.ram[ram_wpn_anim_id + kWeapon] = 0;
        m.ram[ram_invinc_timer] = 0;
        m.ram[ram_plr_flags] = con_obj_flag_00;
        m.ram[ram_plr_anim_timer] = 1;
        m.ram[ram_00BF_death_script]++;
        return;
    case 1:   // ofs_004_8AFF_01
        death_fall_animation(m);
        if (m.ram[ram_plr_anim_timer] != 0xFF) return;
        play_sound(m, con_music_death);
        forbid_pausing(m);
        m.ram[ram_05C1_wpn + kWeapon] = 0x64;
        m.ram[ram_00BF_death_script]++;
        return;
    case 2:   // ofs_004_8B48_02
        death_wait(m);
        return;
    default:
        throw std::runtime_error("player death: ram_00BF_death_script past the table");
    }
}

// 2C: ofs_Trevor_state_8B57_2C: falling to death (off the bottom of the screen).
void state_fall_to_death(Machine& m) {
    switch (m.ram[ram_00BF_death_script] & 0x7F) {
    case 0:
        if (m.ram[ram_plr_pos_Y_lo] >= 0xE0) {   // out of sight
            m.ram[ram_00BF_death_script]++;
            return;
        }
        if (m.ram[ram_plr_spd_Y_lo] < 5) set_speed_y(m, uint16_t(speed_y(m) + 0x0040));   // up to 5 pixels per frame
        move_y(m);
        return;
    case 1:
        m.ram[ram_plr_anim_id] = 0;
        m.ram[ram_05C1_wpn + kWeapon] = 0x80;
        play_sound(m, con_music_death);
        forbid_pausing(m);
        m.ram[ram_00BF_death_script]++;
        return;
    default:
        death_wait(m);
        return;
    }
}

// 26: ofs_Trevor_state_831C_26_knockback.
void state_knockback(Machine& m) {
    bool slide = false;   // bra_834D: thrown back
    if (m.ram[ram_plr_id] == 3 && m.ram[ram_hp_player] != 0) {
        // Alucard hit in one of the tbl_A6A2_plr_state states turns back from a bat.
        for (uint8_t y = 0;; y++) {
            uint8_t s = m.read(uint16_t(lbl::tbl_A6A2_plr_state + y));
            if (s & 0x80) break;
            if (s == m.ram[ram_05C1_wpn + kWeapon]) {
                state(m) = con_plr_state_3C;
                return;
            }
        }
    }
    if (m.ram[ram_plr_id] == 3 && m.ram[ram_hp_player] == 0) slide = true;
    else if (m.ram[ram_05EF_wpn + kWeapon] == 0) slide = true;
    if (!slide) {   // a hit on the stairs: hold, then back to the state saved in ram_05C1
        if (--m.ram[ram_05D8_wpn + kWeapon] != 0) return;
        state(m) = m.ram[ram_05C1_wpn + kWeapon];
        return;
    }
    uint8_t dx = (m.ram[ram_plr_spd_X_lo] & 0x80) ? 0xF8 : 0x08;   // ahead of the motion
    m.ram[ram_0008_t03C_pos_X_lo] = dx;
    if (solid_at(m, dx, 0xF0) || solid_at(m, m.ram[ram_0008_t03C_pos_X_lo], 0x00))
        air_move_y(m);   // against a wall
    else
        air_move(m);
    if (state(m) != con_plr_state_idle_on_ground) return;   // landed
    m.ram[ram_00B9_disable_movement_timer] = 0;
    if (m.ram[ram_plr_id] == 2 && m.ram[ram_008B] != 1) m.ram[ram_plr_pos_Y_lo] += 4;   // Grant
    if (m.ram[ram_hp_player] == 0) kill_player(m);
}

// 28, 2A: ofs_Trevor_state_93B1_28 (cutscene poses; unused by most).
void state_28(Machine& m) {
    m.ram[ram_plr_anim_id] = 2;
    if (--m.ram[ram_05C1_wpn + kWeapon] == 0) {
        m.ram[ram_plr_spr_A] = 0;
        state(m) = con_plr_state_idle_on_ground;
        return;
    }
    m.ram[ram_plr_spr_A] = 2;
    if (m.ram[ram_05D8_wpn + kWeapon] == 0) {
        if (check_floor(m, 0x10) != Floor::kNone) return;
        m.ram[ram_05D8_wpn + kWeapon] = 1;
        m.ram[ram_05D8_plr] = 0x0C;
        m.ram[ram_05C1_plr] = 1;
        return;
    }
    gravity(m);
    if (m.ram[ram_05C1_plr] == 0) return;
    if (!solid_at(m, 0xFB, 0x10) && !solid_at(m, 0x05, 0x10)) return;
    snap_to_block(m);
    m.ram[ram_05D8_wpn + kWeapon] = 0;
}

// --- On the ground: standing, walking, taking off -------------------------------------

// loc_0x03EF5A: the player's animation set, from its second sprite.
void set_animation(Machine& m, uint8_t set) {
    m.ram[ram_05AA_plr] = set;
    m.ram[ram_plr_anim_cnt] = 2;
    m.ram[ram_plr_anim_timer] = 1;
}

// sub_94AA_set_player_state: a new state with its animation from the start.
void set_state_and_animation(Machine& m, uint8_t s) {
    state(m) = s;
    m.ram[ram_plr_anim_cnt] = 0;
    m.ram[ram_plr_anim_timer] = 1;
}

// sub_940A_set_state_and_play_whip_sound: one of the whip states.
void start_whip(Machine& m, uint8_t s) {
    state(m) = s;
    play_sound(m, con_dmc_whip);
    m.ram[ram_0565_wpn + kWeapon] = 0;
}

// The end of a frame on the ground: loc_9683 lands (no vertical speed),
// loc_9686 animates, bra_9689 moves by the speed.
void move(Machine& m) {
    move_x(m);
    move_y(m);
}
void animate_and_move(Machine& m) {
    objects::animate(m, 0);
    move(m);
}
void land_animate_and_move(Machine& m) {
    clear_speed_y(m);
    animate_and_move(m);
}

// sub_973A / loc_973A: nothing underfoot: fall.
void start_falling(Machine& m) {
    if (m.ram[ram_00CF] == 1 || m.ram[ram_00CF] == 6) m.ram[ram_00AF] = 8;
    state(m) = con_plr_state_fall;
    start_fall_arc(m);
}

// loc_9594_pressed_A: jump, unless sub_950B finds a ceiling too low.
void press_jump(Machine& m) {
    if (ceiling_blocks_jump(m)) return;
    state(m) = con_plr_state_06;
}

// B pressed (bra_9571, bra_968F, ofs_Trevor_state_9770_08_jump): the
// subweapon with Up held, if sub_B9F5 can throw one; otherwise the whip.
// Alucard has no whip: B alone shoots if sub_BA69 lets him. The results:
// 0 no attack, 1 whip, 2 subweapon.
int press_attack(Machine& m, uint8_t whip_state, uint8_t subweapon_state) {
    if ((m.ram[ram_btn_hold] & con_btn_Up) && throw_subweapon(m)) {
        set_state_and_animation(m, subweapon_state);
        return 2;
    }
    if (m.ram[ram_plr_id] != 3) {
        start_whip(m, whip_state);
        return 1;
    }
    if (!shoot_fireballs(m)) return 0;
    set_state_and_animation(m, subweapon_state);
    return 2;
}

// loc_9602_set_facing_right, loc_9606_set_facing_left: start walking.
void start_walking(Machine& m, uint8_t facing) {
    m.ram[ram_plr_facing] = facing;
    set_speed_x(m, 0);
    state(m) = con_plr_state_move_on_ground;
    set_animation(m, 0);
}

// bra_95AA_pressed_down, bra_95B8_pressed_up: the stairs check
// (sub_0x03E6E4 / sub_0x03E6EF) found stairs and left them in ram_000A-000D:
// walk to the first step.
void walk_to_stairs(Machine& m, bool up) {
    m.ram[ram_05C1_plr] = up;
    uint8_t facing = up ? 0 : 1, flip = 0;
    if (m.ram[ram_000A_t01F] & 0x80) {
        facing ^= 1;
        flip = 1;
    }
    m.ram[ram_05EF_plr] = flip;
    m.ram[ram_plr_facing] = facing;
    m.ram[ram_061D_plr] = m.ram[ram_000B_t006];
    m.ram[ram_plr_config] = m.ram[ram_000B_t006] >> 7;
    set_speed_x(m, m.ram[ram_000D_t003_where_are_stairs] ? 0xFF00 : 0x0100);
    state(m) = con_plr_state_move_towards_stairs;
    set_animation(m, 0);
}

// 02: ofs_Trevor_state_9538_02_idle_on_ground.
void state_idle(Machine& m) {
    Floor floor = check_floor(m, 0x10);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        start_falling(m);
        return;
    }
    if (m.ram[ram_00B9_disable_movement_timer] != 0) {
        if (--m.ram[ram_00B9_disable_movement_timer] != 0) return;
        m.ram[ram_plr_anim_id] = 2;
    }
    if (m.ram[ram_btn_press] & con_btn_A) {
        press_jump(m);
        return;
    }
    if ((m.ram[ram_btn_press] & con_btn_B) &&
        press_attack(m, con_plr_state_normal_atk_on_ground, con_plr_state_subw_atk_on_ground))
        return;
    uint8_t hold = m.ram[ram_btn_hold];
    if (hold & con_btn_Right) {
        start_walking(m, 0);
    } else if (hold & con_btn_Left) {
        start_walking(m, 1);
    } else if (hold & con_btn_Down) {
        if (far_call(m, 0x8E, [](Machine& mm) { return find_stairs(mm, 0x01); })) {   // sub_E6D4
            walk_to_stairs(m, false);
        } else {   // bra_959F
            state(m) = con_plr_state_duck;
            m.ram[ram_plr_anim_id] = 0x0E;
        }
    } else if ((hold & con_btn_Up) && far_call(m, 0x8E, [](Machine& mm) { return find_stairs(mm, 0x00); })) {   // sub_E6DF
        walk_to_stairs(m, true);
    } else {   // bra_9569: standing still
        m.ram[ram_plr_anim_id] = 2;
        ground_effects(m);
    }
}

// bra_96BA_pressed_Right, loc_96F6_pressed_Left: one pixel per frame,
// stopped by a wall ahead. On some kinds of ground sub_8E85 / sub_8F01
// (carry set) move the player themselves, and the speed is left alone.
void walk(Machine& m, uint8_t facing) {
    m.ram[ram_plr_facing] = facing;
    bool special_ground = special_ground_walk(m, facing != 0);
    uint8_t dx = facing ? 0xF8 : 0x08;
    if (solid_at(m, dx, 0x00) || solid_at(m, dx, 0xF0)) {
        set_speed_x(m, 0);   // bra_96F1
    } else if (special_ground) {
        animate_and_move(m);
        return;
    } else {
        set_speed_x(m, facing ? 0xFF00 : 0x0100);
    }
    land_animate_and_move(m);
}

// 04: ofs_Trevor_state_9660_04_move_on_ground.
void state_walk(Machine& m) {
    Floor floor = check_floor(m, 0x10);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {   // loc_9734
        start_falling(m);
        animate_and_move(m);
        return;
    }
    if (m.ram[ram_btn_press] & con_btn_A) {
        press_jump(m);
        return;
    }
    if (m.ram[ram_btn_press] & con_btn_B) {
        switch (press_attack(m, con_plr_state_normal_atk_on_ground, con_plr_state_subw_atk_on_ground)) {
        case 1:
            land_animate_and_move(m);
            return;
        case 2:   // bra_969A
            clear_speed_y(m);
            move(m);
            return;
        }
    }
    uint8_t hold = m.ram[ram_btn_hold];
    if (hold & con_btn_Right) {
        walk(m, 0);
    } else if (hold & con_btn_Left) {
        walk(m, 1);
    } else {
        state(m) = con_plr_state_idle_on_ground;
        land_animate_and_move(m);
    }
}

// 06: ofs_Trevor_state_961D_06: take off; the jump's direction is fixed
// now (ofs_036_0x039638_00 for the player).
void state_take_off(Machine& m) {
    state(m) = con_plr_state_jump;
    take_off(m, 0, m.ram[ram_btn_hold]);
}

// 08, 0C: ofs_Trevor_state_9770_08_jump (and falling): attacks, then the
// motion through the air.
void state_jump(Machine& m) {
    if (m.ram[ram_btn_press] & con_btn_B)
        press_attack(m, con_plr_state_normal_atk_jump, con_plr_state_subw_atk_jump);
    air_motion(m);
}

// sub_9936: ducking lasts while Down is held.
void stand_up_unless_down(Machine& m) {
    if (!(m.ram[ram_btn_hold] & con_btn_Down)) state(m) = con_plr_state_idle_on_ground;
}

// 0A: ofs_Trevor_state_9919_0A_duck.
void state_duck(Machine& m) {
    Floor floor = check_floor(m, 0x10);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        start_falling(m);
        return;
    }
    ground_effects(m);
    if (m.ram[ram_btn_press] & con_btn_B) {
        if (m.ram[ram_plr_id] != 3)
            start_whip(m, con_plr_state_normal_atk_duck);
        else if (shoot_fireballs(m))   // bra_990C: Alucard shoots
            set_state_and_animation(m, con_plr_state_normal_atk_duck);
    }
    stand_up_unless_down(m);
}

// --- Stairs -------------------------------------------------------------------------------
// The stairs' direction is ram_05EF_plr: 0 for stairs going up to the
// right, 1 for up to the left. A step is 16 frames of half a pixel per frame
// on both axes (ram_061D_plr counts them down).

// sub_99F7 / sub_9A16: in vertical levels the screen scrolls when the
// player climbs near its bottom or top edge; there a step waits until it
// has (except in auto-scrolling levels and at the level's end).
bool step_down_waits(Machine& m) {
    if (m.ram[ram_plr_pos_Y_lo] < 0xD7 || !(m.ram[ram_blk_scroll_type] & 0x80)) return false;
    if (m.ram[ram_cam_pos_hi] == m.ram[ram_0071_blk_config_cam_pos_hi] && m.ram[ram_cam_pos_lo] == 0x30)
        return false;
    return m.ram[ram_blk_scroll_type] < 0x82;
}

bool step_up_waits(Machine& m) {
    if (m.ram[ram_plr_pos_Y_lo] >= 0x37 || !(m.ram[ram_blk_scroll_type] & 0x80)) return false;
    if ((m.ram[ram_cam_pos_hi] | m.ram[ram_cam_pos_lo]) == 0) return false;
    return m.ram[ram_blk_scroll_type] < 0x82;
}

// loc_9BAF: one step in the facing direction (the speeds in tbl_9BDC_speed).
void start_step(Machine& m, bool up) {
    m.ram[ram_plr_anim_cnt] = up ? 2 : 0;
    set_speed_x(m, m.ram[ram_plr_facing] ? 0xFF80 : 0x0080);
    uint16_t speed_y = up ? 0xFF80 : 0x0080;
    m.ram[ram_plr_spd_Y_lo] = uint8_t(speed_y >> 8);
    m.ram[ram_plr_spd_Y_fr] = uint8_t(speed_y);
    m.ram[ram_plr_anim_timer] = 1;
    m.ram[ram_061D_plr] = m.read(lbl::tbl_9BDB_0F);
    state(m) = con_plr_state_move_on_stairs;
}

// loc_9B8E / loc_9B9A: a step up or down, facing the way it goes.
void step(Machine& m, bool up) {
    m.ram[ram_plr_facing] = up ? m.ram[ram_05EF_plr] : m.ram[ram_05EF_plr] ^ 1;
    start_step(m, up);
}

// 0E: ofs_Trevor_state_9953_0E_move_towards_stairs: walk to the first step
// (walk_to_stairs set the speed and the frame count).
void state_walk_to_stairs(Machine& m) {
    if (m.ram[ram_061D_plr] == 0) {
        state(m) = con_plr_state_attach_to_stairs;
        return;
    }
    m.ram[ram_061D_plr]--;
    objects::animate(m, 0);
    move_x(m);
}

// 10: ofs_Trevor_state_9967_10_climb_on_stairs: the first step.
void state_onto_stairs(Machine& m) { step(m, m.ram[ram_05C1_plr] != 0); }

// 12: ofs_Trevor_state_998E_12_idle_on_stairs. B is checked held, not
// pressed, unlike on the ground.
void state_idle_on_stairs(Machine& m) {
    if (m.tweaks.stair_jumps && jump_off_stairs(m)) return;
    uint8_t hold = m.ram[ram_btn_hold];
    if (hold & con_btn_B) {   // bra_9972
        if ((hold & con_btn_Up) && throw_subweapon(m)) {
            set_state_and_animation(m, con_plr_state_subw_atk_on_stairs);
            return;
        }
        if (m.ram[ram_plr_id] != 3) {
            start_whip(m, con_plr_state_normal_atk_on_stairs);
            return;
        }
    }
    bool down_right = m.ram[ram_05EF_plr] != 0;   // the stairs go down to the right
    if (hold & con_btn_Right) {
        m.ram[ram_plr_facing] = 0;
        bool up = !down_right;
        if (!(up ? step_up_waits(m) : step_down_waits(m))) start_step(m, up);
    } else if (hold & con_btn_Left) {
        m.ram[ram_plr_facing] = 1;
        bool up = down_right;
        if (!(up ? step_up_waits(m) : step_down_waits(m))) start_step(m, up);
    } else if (hold & con_btn_Down) {
        if (!step_down_waits(m)) step(m, false);
    } else if (hold & con_btn_Up) {
        if (!step_up_waits(m)) step(m, true);
    }
}

// The end of a step (bra_9B1B_horisontal): still on the stairs, or did
// the step reach the floor at either end? Probes below the feet ahead
// (+-2 pixels): going down, a solid block 18 and 26 pixels down; going up,
// solid 18 but not 10 pixels down.
bool stairs_end(Machine& m) {
    if (!(m.ram[ram_plr_spd_Y_lo] & 0x80)) {   // going down
        if (solid_at(m, 0x02, 0x12)) return solid_at(m, 0x02, 0x1A);
        return solid_at(m, 0xFE, 0x12) && solid_at(m, 0xFE, 0x1A);
    }
    if (!solid_at(m, 0x02, 0x12)) {
        if (!solid_at(m, 0xFE, 0x12)) return false;
        if (!solid_at(m, 0xFE, 0x0A)) return true;
    }
    return !solid_at(m, 0x02, 0x0A);   // bra_9B7F
}

// sub_0x039AC0: the next frame of the climbing animation (tbl_9BEC; Grant's
// in tbl_9BF4).
void stairs_animation(Machine& m) {
    uint16_t table = m.ram[ram_plr_id] == 2 ? lbl::tbl_9BF4 : lbl::tbl_9BEC;
    uint8_t i = uint8_t(m.ram[ram_plr_anim_cnt] << 1);
    m.ram[ram_plr_anim_id] = m.read(uint16_t(table + i));
    m.ram[ram_plr_anim_timer] = m.read(uint16_t(table + i + 1));
    m.ram[ram_plr_anim_cnt]++;
}

// 14: ofs_Trevor_state_9A93_14_move_on_stairs.
void state_step(Machine& m) {
    if (stairs_off_screen(m)) return;   // climbed off the screen: next block
    if (m.tweaks.stair_jumps && jump_off_stairs(m)) return;
    move_x_free(m);   // (sub_8740: without sub_873A's one-way objects)
    move_y(m);
    if (m.ram[ram_061D_plr] != 0) {
        m.ram[ram_061D_plr]--;
        if (m.ram[ram_plr_anim_timer] != 0)
            m.ram[ram_plr_anim_timer]--;
        else
            stairs_animation(m);
        return;
    }
    // bra_9AF0: the step is done; back on whole pixels (in vertical levels
    // on the world's 8-pixel grid, 3 pixels down; Grant's feet 4 lower).
    m.ram[ram_plr_pos_X_fr] = 0;
    m.ram[ram_plr_pos_Y_fr] = 0;
    if (m.ram[ram_blk_scroll_type] & 0x80) {
        bool grant = m.ram[ram_plr_id] == 2;
        uint8_t cam = m.ram[ram_cam_pos_lo];
        uint8_t y = uint8_t(m.ram[ram_plr_pos_Y_lo] - (grant ? 4 : 0));
        m.ram[ram_plr_pos_Y_lo] = uint8_t(((y + 3 + cam) & 0xF8) - cam + (grant ? 7 : 3));
    }
    if (!stairs_end(m)) {
        state(m) = con_plr_state_idle_on_stairs;   // bra_9B88
        return;
    }
    snap_to_block(m);   // bra_9B46: off the stairs
    if (m.ram[ram_plr_id] == 2) m.ram[ram_plr_pos_Y_lo] += 4;
    state(m) = con_plr_state_idle_on_ground;
    m.ram[ram_plr_anim_id] = 2;
}

// 16: ofs_Trevor_state_9942_16: on the stairs into the next block (sub_9A2D
// switched blocks): the climb goes on (sub_0x03FB99 clears the flags of the
// player and objects 18 and 19 first).
void state_stairs_next_block(Machine& m) {
    m.ram[ram_plr_flags] = con_obj_flag_00;
    m.ram[ram_obj_flags + con_obj_index_18] = con_obj_flag_00;
    m.ram[ram_obj_flags + con_obj_index_19] = con_obj_flag_00;
    step(m, m.ram[ram_plr_spd_Y_lo] & 0x80);
}

// --- Attacks (the whip and subweapons) ------------------------------------------------
// The attack animations run in 6502 helpers that set the carry when they end:
// sub_BC89 (whip) and sub_BAF2 (subweapon).

// sub_9428: whip attack on the ground ends -> idle. True if it ended.
bool whip_on_ground_done(Machine& m) {
    if (!whip_animation(m)) return false;
    state(m) = con_plr_state_idle_on_ground;
    m.ram[ram_plr_anim_id] = 2;
    return true;
}

// loc_941D: the attack was cancelled (sub_8421 said so): no whip, fall.
void attack_cancelled(Machine& m) {
    m.ram[ram_wpn_anim_id + kWeapon] = 0;
    start_falling(m);
}

// 18: ofs_Trevor_state_9418_18_normal_attack_on_ground (Trevor, Sypha).
void state_whip_on_ground(Machine& m) {
    Floor floor = check_floor(m, 0x10);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        attack_cancelled(m);
        return;
    }
    ground_effects(m);
    whip_on_ground_done(m);
}

// 1A: ofs_Trevor_state_943A_1A_normal_attack_jump: landing continues the
// attack on the ground. `air` moves through the air (Grant has his own).
void whip_jump(Machine& m, void (*air)(Machine&)) {
    air(m);
    if (state(m) == con_plr_state_knockback) return;
    if (state(m) == con_plr_state_idle_on_ground) {
        m.ram[ram_00B9_disable_movement_timer] = 0;
        state(m) = con_plr_state_normal_atk_on_ground;
        whip_on_ground_done(m);
        return;
    }
    if (!whip_animation(m)) return;
    state(m) = con_plr_state_jump;
    m.ram[ram_plr_anim_id] = 2;
}
void state_whip_jump(Machine& m) { whip_jump(m, air_motion); }

// 1C: ofs_Trevor_state_9465_1C_normal_attack_duck.
void state_whip_duck(Machine& m) {
    Floor floor = check_floor(m, 0x10);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        attack_cancelled(m);
        return;
    }
    ground_effects(m);
    stand_up_unless_down(m);
    if (state(m) == con_plr_state_idle_on_ground) {   // stood up
        state(m) = con_plr_state_normal_atk_on_ground;
        whip_on_ground_done(m);
        if (state(m) == con_plr_state_normal_atk_on_ground) whip_stand_up_frame(m);
        return;
    }
    if (!whip_animation(m)) return;
    state(m) = con_plr_state_duck;
    m.ram[ram_plr_anim_id] = 0x0E;
}

// 1E: ofs_Trevor_state_949E_1E_normal_attack_on_stairs.
void state_whip_on_stairs(Machine& m) {
    if (!whip_animation(m)) return;
    state(m) = con_plr_state_idle_on_stairs;
}

// loc_94C3: subweapon throw on the ground ends -> idle.
void subweapon_on_ground_done(Machine& m) {
    if (!throw_animation(m)) return;
    state(m) = con_plr_state_idle_on_ground;
    m.ram[ram_plr_anim_id] = 2;
}

// 20: ofs_Trevor_state_94B8_20_subweapon_attack_on_ground.
void state_subweapon_on_ground(Machine& m) {
    Floor floor = check_floor(m, 0x10);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        start_falling(m);
        return;
    }
    ground_effects(m);
    subweapon_on_ground_done(m);
}

// 22: ofs_Trevor_state_94D4_22_subweapon_attack_jump.
void subweapon_jump(Machine& m, void (*air)(Machine&)) {
    air(m);
    if (state(m) == con_plr_state_knockback) return;
    if (state(m) == con_plr_state_idle_on_ground) {
        m.ram[ram_00B9_disable_movement_timer] = 0;
        state(m) = con_plr_state_subw_atk_on_ground;
        subweapon_on_ground_done(m);
        return;
    }
    if (!throw_animation(m)) return;
    state(m) = con_plr_state_jump;
    m.ram[ram_plr_anim_id] = 2;
}
void state_subweapon_jump(Machine& m) { subweapon_jump(m, air_motion); }

// 24: ofs_Trevor_state_94FF_24_subweapon_attack_on_stairs.
void state_subweapon_on_stairs(Machine& m) {
    if (!throw_animation(m)) return;
    state(m) = con_plr_state_idle_on_stairs;
}

}  // namespace game::player
