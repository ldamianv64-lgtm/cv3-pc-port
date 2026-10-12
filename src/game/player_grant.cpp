// player_grant.cpp: Grant's states (from bank_9C.asm).
#include "game/player_internal.h"

namespace game::player {

// --- Grant -------------------------------------------------------------------------------
// Grant climbs walls and ceilings. He steers in the air, his jump follows
// its own table (tbl_9E58) twice as fast once A is let go, and he checks the
// floor 12 pixels down instead of 16 (sub_841D). On a wall or ceiling
// ram_05C1_plr is the side the wall is on (1: left) and ram_05D8_plr the
// wall's X; the climbing sequences around corners (tbl_A574) are placed
// relative to that X and ram_00D3_pos_Y_lo.

// sub_A0A0: from the top of the jump table down, drifting forward.
void grant_start_fall_arc(Machine& m) {
    m.ram[ram_05C1_plr] = 1;
    m.ram[ram_05D8_plr] = 0x38;
    m.ram[ram_05EF_plr] = 0;
    m.ram[ram_plr_config] = 0;
    m.ram[ram_009D_flag] = 0;
    m.ram[ram_00B9_disable_movement_timer] = 0;
    m.ram[ram_061D_plr] = 1;
    set_speed_x(m, m.ram[ram_plr_facing] ? 0xFFE0 : 0x0020);
}

// loc_A08D: Grant starts falling.
void grant_start_falling(Machine& m) {
    state(m) = con_plr_state_fall;
    if (m.ram[ram_00CF] == 1 || m.ram[ram_00CF] == 6) m.ram[ram_00AF] = 0x10;
    grant_start_fall_arc(m);
}

// bra_9C90: the attack was cancelled: no whip, fall.
void grant_attack_cancelled(Machine& m) {
    m.ram[ram_wpn_anim_id + kWeapon] = 0;
    grant_start_falling(m);
}

// loc_A112: like jump_arc, but the index into tbl_9E58 moves by
// ram_061D_plr per frame (plus a fraction, ram_plr_config into
// ram_05EF_plr, always 0 in practice), and stops at its end.
void grant_jump_arc(Machine& m) {
    m.ram[ram_plr_spd_Y_fr] = 0;
    m.ram[ram_plr_pos_Y_fr] = 0;
    uint8_t i = m.ram[ram_05D8_plr];
    uint8_t speed = m.read(uint16_t(lbl::tbl_9E58 + i));
    if (m.ram[ram_05C1_plr] == 0) {
        if (speed == 0x81) {   // the top
            m.ram[ram_plr_spd_Y_lo] = 0;
            m.ram[ram_05C1_plr] = 1;
            m.ram[ram_05D8_plr]--;
            m.ram[ram_05EF_plr] = 0;
            return;
        }
        m.ram[ram_plr_spd_Y_lo] = speed;
        unsigned fraction = m.ram[ram_05EF_plr] + m.ram[ram_plr_config];
        m.ram[ram_05EF_plr] = uint8_t(fraction);
        uint8_t next = uint8_t(m.ram[ram_05D8_plr] + m.ram[ram_061D_plr] + (fraction >> 8));
        m.ram[ram_05D8_plr] = next >= 0x39 ? 0x39 : next;
        return;
    }
    if (speed == 0x80) {
        speed = m.read(uint16_t(lbl::tbl_9E58 + 1 + i));
    } else {
        int fraction = m.ram[ram_05EF_plr] - m.ram[ram_plr_config];
        m.ram[ram_05EF_plr] = uint8_t(fraction);
        uint8_t next = uint8_t(m.ram[ram_05D8_plr] - m.ram[ram_061D_plr] - (fraction < 0));
        m.ram[ram_05D8_plr] = (next & 0x80) ? 0 : next;
    }
    m.ram[ram_plr_spd_Y_lo] = uint8_t(-speed);
}

// sub_A0D1: Grant's vertical speed for this frame. Letting go of A on the
// way up (ram_009D_flag) or falling doubles the pace through the table.
void grant_gravity(Machine& m) {
    if (state(m) == con_plr_state_jump && m.ram[ram_00B9_disable_movement_timer] != 0 &&
        --m.ram[ram_00B9_disable_movement_timer] == 0)
        m.ram[ram_plr_anim_id] = 0x16;   // the crouch before the jump is over
    bool fast = true;
    if (m.ram[ram_05C1_plr] == 0) {
        if (m.ram[ram_009D_flag] != 0 || (m.ram[ram_btn_hold] & con_btn_A))
            fast = false;
        else
            m.ram[ram_009D_flag]++;
    }
    if (fast) {
        m.ram[ram_061D_plr] = 2;
        m.ram[ram_plr_config] = 0;
    }
    if (m.ram[ram_plr_pos_Y_lo] < 8 && m.ram[ram_05C1_plr] == 0) grant_start_fall_arc(m);
    grant_jump_arc(m);
}

// sub_9E42: X on the 8-pixel grid (the world's, in horizontal levels).
uint8_t grant_align_x(Machine& m, uint8_t x) {
    if (m.ram[ram_blk_scroll_type] & 0x80) return x & 0xF8;
    uint8_t cam = m.ram[ram_cam_pos_lo];
    return uint8_t(((x + cam) & 0xF8) - cam);
}

// loc_9E0B, loc_9E1B, sub_9E07, sub_9E17: hold on to the wall on the left
// or right (state 30), with the animation given (0x36 coming from a
// ceiling, 0x18 otherwise).
void grab_wall(Machine& m, bool wall_left, uint8_t animation) {
    m.ram[ram_plr_anim_id] = animation;
    m.ram[ram_plr_pos_X_lo] = grant_align_x(m, uint8_t(m.ram[ram_plr_pos_X_lo] + (wall_left ? 7 : 0)));
    m.ram[ram_05C1_plr] = wall_left;
    m.ram[ram_05D8_plr] = 0;
    m.ram[ram_plr_anim_cnt] = 0;
    state(m) = con_plr_state_30;
}

// sub_0x03EF67_prepare_player_animation: animation set A from its start.
void set_animation_set(Machine& m, uint8_t set) { objects::set_animation_set(m, 0, set); }

// loc_9F0B: hang from the ceiling (state 32).
void grab_ceiling(Machine& m) {
    m.ram[ram_plr_pos_Y_lo]++;
    snap_to_block(m);
    m.ram[ram_plr_pos_Y_lo] += 5;
    set_animation_set(m, 2);
    state(m) = con_plr_state_32;
}

// loc_A1EC: one of the climbing sequences (sub_A4CC) from its start.
void start_sequence(Machine& m, uint8_t s) {
    state(m) = s;
    m.ram[ram_plr_anim_cnt] = 0;
    m.ram[ram_plr_anim_timer] = 1;
}

// sub_A4CC: the climbing sequence at tbl_A574 + entry (rows of animation,
// X from the wall, Y from ram_00D3, frames, facing; $FF ends it). True at
// the end.
bool climb_sequence(Machine& m, uint8_t entry) {
    if (--m.ram[ram_plr_anim_timer] != 0) return false;
    uint16_t rows = m.read(uint16_t(lbl::tbl_A574 + entry)) | m.read(uint16_t(lbl::tbl_A574 + entry + 1)) << 8;
    auto row = [&](uint8_t i) { return m.read(uint16_t(rows + i)); };
    uint8_t i = uint8_t(m.ram[ram_plr_anim_cnt] * 5);
    if (row(i) == 0xFF) return true;
    m.ram[ram_plr_anim_id] = row(i);
    uint8_t wall_x = m.ram[ram_05D8_plr];
    m.ram[ram_plr_pos_X_lo] = m.ram[ram_05C1_plr] ? uint8_t(wall_x - row(i + 1)) : uint8_t(wall_x + row(i + 1));
    m.ram[ram_plr_pos_Y_lo] = uint8_t(row(i + 2) + m.ram[ram_00D3_pos_Y_lo]);
    m.ram[ram_plr_anim_timer] = row(i + 3);
    m.ram[ram_plr_facing] = row(i + 4) ^ m.ram[ram_05C1_plr];
    m.ram[ram_plr_anim_cnt]++;
    return false;
}

// sub_A527 / sub_A54A: the wall's X for a sequence, from the player's X
// plus `left_offset` (wall on the left) or 1.
void set_wall_x(Machine& m, uint8_t left_offset) {
    uint8_t dx = m.ram[ram_05C1_plr] ? left_offset : 1;
    m.ram[ram_05D8_plr] = grant_align_x(m, uint8_t(m.ram[ram_plr_pos_X_lo] + dx));
}

// sub_A53B / sub_A535: the sequence's Y: on the block grid, a pixel down.
void set_sequence_y(Machine& m) {
    m.ram[ram_plr_pos_Y_lo]++;
    snap_to_block(m);
    m.ram[ram_00D3_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];
}

// 06: ofs_Grant_state_9E92_06: take off (after 4 frames crouching).
void grant_take_off(Machine& m) {
    m.ram[ram_plr_anim_id] = 0x0E;
    m.ram[ram_00B9_disable_movement_timer] = 4;
    m.ram[ram_05C1_plr] = 0;
    m.ram[ram_05D8_plr] = 0x1E;
    m.ram[ram_05EF_plr] = 0;
    m.ram[ram_plr_config] = 0;
    set_speed_x(m, 0);
    m.ram[ram_009D_flag] = 0;
    m.ram[ram_061D_plr] = 1;
    state(m) = con_plr_state_jump;
}

// bra_A03E: feet on a block (4 pixels lower than the others').
void grant_land(Machine& m) {
    if (m.ram[ram_05D8_plr] == 0) {   // from the end of the arc: crouch 12 frames
        play_sound(m, con_sfx_land);
        m.ram[ram_00B9_disable_movement_timer] = 0x0C;
        m.ram[ram_plr_anim_id] = 0x0E;
    }
    snap_to_block(m);
    m.ram[ram_plr_pos_Y_lo] += 4;
}

// sub_9F5A: a frame in the air: steering, grabbing walls and ceilings,
// gravity and landing.
void grant_air(Machine& m) {
    if (spikes_overhead(m)) return;   // spikes overhead
    uint8_t hold = m.ram[ram_btn_hold];
    if (hold & con_btn_Right) {
        m.ram[ram_plr_facing] = 0;
        set_speed_x(m, 0x0100);
        if (wall_at(m, 0x08, 0x00) && !wall_at(m, 0x00, 0x00)) {   // sub_9F2B
            grab_wall(m, false, 0x18);
            return;
        }
    } else if (hold & con_btn_Left) {
        m.ram[ram_plr_facing] = 1;
        set_speed_x(m, 0xFF00);
        if (wall_at(m, 0xF8, 0x00) && !wall_at(m, 0xFF, 0x00)) {   // sub_9F2F
            grab_wall(m, true, 0x18);
            return;
        }
    }
    if ((hold & con_btn_Up) && wall_at(m, 0x00, 0xF8) && !wall_at(m, 0x00, 0x00)) {
        grab_ceiling(m);
        return;
    }
    uint8_t dx = (m.ram[ram_plr_spd_X_lo] & 0x80) ? 0xF8 : 0x08;
    if (solid_at(m, dx, 0x0C) || solid_at(m, dx, 0x00) || solid_at(m, dx, 0xF4)) set_speed_x(m, 0);
    uint8_t y = m.ram[ram_plr_pos_Y_lo];
    m.ram[ram_0006_t012_pos_Y_lo] = y;
    grant_gravity(m);
    if (m.ram[ram_05C1_plr] != 0 && m.tweaks.stair_jumps && catch_stairs(m)) return;
    if (m.ram[ram_05C1_plr] != 0) {   // falling: landed?
        bool landed = true;
        if (solid_at(m, 0xFB, 0x0C) || solid_at(m, 0x05, 0x0C)) {
            grant_land(m);
        } else if (m.ram[ram_008B] == 1) {   // on a platform (see air_move_y)
            player_on_object(m, m.ram[ram_0091_object_index]);
        } else if (m.ram[ram_008B] == 5 || m.ram[ram_008B] == 6) {
            m.ram[ram_plr_pos_Y_lo] = uint8_t(y + m.ram[ram_0091_object_index]);
        } else {
            landed = false;
        }
        if (landed) {   // loc_A05D
            state(m) = con_plr_state_idle_on_ground;
            move_x(m);
            return;
        }
    } else if (wall_at(m, 0x05, 0x00) || wall_at(m, 0xFB, 0x00)) {
        grant_start_falling(m);   // rising into a wall
    }
    move_y(m);
    move_x(m);
}

// sub_9CEB: ducking lasts while Down is held. Ducking at the edge of a drop,
// with his back to it, climbs down onto the wall below (sequence 40).
void grant_duck_end(Machine& m) {
    if (!(m.ram[ram_btn_hold] & con_btn_Down)) {
        state(m) = con_plr_state_idle_on_ground;
        return;
    }
    if (state(m) != con_plr_state_duck) return;
    if (!at_drop(m)) return;   // nothing below the floor here?
    if ((solid_at(m, 0x05, 0x0C) ? 1 : 0) != m.ram[ram_plr_facing]) return;   // sub_9D28
    m.ram[ram_05C1_plr] = m.ram[ram_plr_facing];
    set_wall_x(m, 7);
    m.ram[ram_00D3_pos_Y_lo] = uint8_t(m.ram[ram_plr_pos_Y_lo] + 0x0C);
    start_sequence(m, con_plr_state_40);
}

// 04: ofs_Grant_state_9D3B_04_move_on_ground: faster than the others
// (1.25 pixels per frame); walking into a wall grabs it.
void grant_walk_to(Machine& m, uint8_t facing) {
    m.ram[ram_plr_facing] = facing;
    bool special_ground = special_ground_walk(m, facing != 0);
    uint8_t dx = facing ? 0xF8 : 0x08;
    if (special_ground) {
        if (solid_at(m, dx, 0x00) || solid_at(m, dx, 0xF4)) {
            set_speed_x(m, 0);
            land_animate_and_move(m);
        } else {
            animate_and_move(m);
        }
        return;
    }
    // (sic) to the right any block is a wall to grab, to the left only one
    // sub_840B accepts.
    if (facing ? wall_at(m, dx, 0x00) : solid_at(m, dx, 0x00)) {
        grab_wall(m, facing == 1, 0x18);
        return;
    }
    set_speed_x(m, solid_at(m, dx, 0xF4) ? 0 : facing ? 0xFEC0 : 0x0140);
    land_animate_and_move(m);
}

void grant_walk(Machine& m) {
    Floor floor = check_floor(m, 0x0C);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        grant_start_falling(m);
        return;
    }
    if (m.ram[ram_btn_press] & con_btn_A) {   // loc_9DFF_pressed_A
        state(m) = con_plr_state_06;
        land_animate_and_move(m);
        return;
    }
    if (m.ram[ram_btn_press] & con_btn_B) {
        if ((m.ram[ram_btn_hold] & con_btn_Up) && throw_subweapon(m)) {
            set_state_and_animation(m, con_plr_state_subw_atk_on_ground);
            clear_speed_y(m);
            move(m);
        } else {
            start_whip(m, con_plr_state_normal_atk_on_ground);
            land_animate_and_move(m);
        }
        return;
    }
    uint8_t hold = m.ram[ram_btn_hold];
    if (hold & con_btn_Right) {
        grant_walk_to(m, 0);
    } else if (hold & con_btn_Left) {
        grant_walk_to(m, 1);
    } else {
        state(m) = con_plr_state_idle_on_ground;
        land_animate_and_move(m);
    }
}

// 08, 0C: ofs_Grant_state_9F3C_08_jump.
void grant_jump(Machine& m) {
    if (m.ram[ram_btn_press] & con_btn_B) {
        if ((m.ram[ram_btn_hold] & con_btn_Up) && throw_subweapon(m))
            set_state_and_animation(m, con_plr_state_subw_atk_jump);
        else
            start_whip(m, con_plr_state_normal_atk_jump);
    }
    grant_air(m);
}

// 0A: ofs_Grant_state_9CD5_0A_duck.
void grant_duck(Machine& m) {
    Floor floor = check_floor(m, 0x0C);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        grant_start_falling(m);
        return;
    }
    ground_effects(m);
    if (m.ram[ram_btn_press] & con_btn_B) start_whip(m, con_plr_state_normal_atk_duck);
    grant_duck_end(m);
}

// 18: ofs_Grant_state_9C8B_18_normal_attack_on_ground.
void grant_whip_on_ground(Machine& m) {
    Floor floor = check_floor(m, 0x0C);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        grant_attack_cancelled(m);
        return;
    }
    ground_effects(m);
    whip_on_ground_done(m);
}

// 1C: ofs_Grant_state_9C9F_1C_normal_attack_duck.
void grant_whip_duck(Machine& m) {
    Floor floor = check_floor(m, 0x0C);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        grant_attack_cancelled(m);
        return;
    }
    ground_effects(m);
    grant_duck_end(m);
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

// 1A, 22: ofs_Grant_state_9EEB_1A_normal_attack_jump and
// ofs_Grant_state_9EC0_22_subweapon_attack_jump.
void grant_whip_jump(Machine& m) { whip_jump(m, grant_air); }
void grant_subweapon_jump(Machine& m) { subweapon_jump(m, grant_air); }

// bra_A2E4: climbing the wall, a pixel per frame.
void climb_wall(Machine& m) {
    uint8_t hold = m.ram[ram_btn_hold];
    if (hold & con_btn_Down) {
        m.ram[ram_05AA_plr] = 0x0D;   // the climbing animation, downwards
        if (!wall_at(m, 0x00, 0x0C)) {
            m.ram[ram_plr_spd_Y_lo] = 1;
            m.ram[ram_plr_spd_Y_fr] = 0;
            move_y(m);
        }
    } else if (hold & con_btn_Up) {
        m.ram[ram_05AA_plr] = 1;
        if (m.ram[ram_plr_pos_Y_lo] < 8) {
            m.ram[ram_plr_pos_Y_lo] = 8;
        } else if (!wall_at(m, 0x00, 0xF8)) {
            m.ram[ram_plr_spd_Y_lo] = 0xFF;
            m.ram[ram_plr_spd_Y_fr] = 0;
            move_y(m);
        }
    } else {
        return;
    }
    objects::animate(m, 0);
}

// 30: ofs_Grant_state_A23B_30: on a wall. Holding towards it climbs;
// where it ends climbs around the corner; letting go falls, or with Up
// takes the ceiling above.
void grant_on_wall(Machine& m) {
    if ((m.ram[ram_btn_press] & con_btn_B) && throw_subweapon(m)) {
        set_state_and_animation(m, con_plr_state_46);
        return;
    }
    if (m.ram[ram_btn_press] & con_btn_A) {   // 8 frames up the wall, fast
        state(m) = con_plr_state_44;
        m.ram[ram_05D8_plr] = 8;
        m.ram[ram_plr_anim_id] = 0x1A;
        m.ram[ram_plr_spd_Y_lo] = 0xFE;
        m.ram[ram_plr_spd_Y_fr] = 0x00;
        return;
    }
    if (m.ram[ram_05D8_plr] != 0) {
        m.ram[ram_05D8_plr]--;
        return;
    }
    bool left = m.ram[ram_05C1_plr] != 0;
    uint8_t hold = m.ram[ram_btn_hold];
    if (hold & (left ? con_btn_Left : con_btn_Right)) {
        uint8_t dx = left ? 0xF7 : 0x08;
        if (!wall_at(m, dx, 0x00)) {
            grant_start_falling(m);
        } else if (!wall_at(m, dx, 0x01)) {   // loc_A1F9 / loc_A207: around the bottom, onto the ceiling
            m.ram[ram_05C1_plr] = left;
            m.ram[ram_05D8_plr] = uint8_t(m.ram[ram_plr_pos_X_lo] + (left ? -8 : 8));
            set_sequence_y(m);
            start_sequence(m, con_plr_state_38);
        } else if (!wall_at(m, dx, 0xFF)) {   // loc_A1CB / loc_A1D9: over the top
            m.ram[ram_05C1_plr] = left;
            m.ram[ram_05D8_plr] = uint8_t(m.ram[ram_plr_pos_X_lo] + (left ? -8 : 8));
            set_sequence_y(m);
            start_sequence(m, con_plr_state_3C);
        } else {
            climb_wall(m);
        }
        return;
    }
    if ((hold & con_btn_Up) && solid_at(m, 0x00, 0xF8)) {   // bra_A2A0
        m.ram[ram_plr_facing] ^= 1;
        grab_ceiling(m);
        return;
    }
    grant_start_falling(m);
}

// 44: ofs_Grant_state_A188_44: up the wall at 2 pixels per frame; where
// the wall ends he jumps off the top.
void grant_wall_dash(Machine& m) {
    bool done = --m.ram[ram_05D8_plr] == 0 || wall_at(m, 0x00, 0xF8);
    if (!done && m.ram[ram_plr_pos_Y_lo] < 8) {
        m.ram[ram_plr_pos_Y_lo] = 8;
        done = true;
    }
    if (done) {   // bra_A1B5: back on the wall
        m.ram[ram_05D8_plr] = 0;
        m.ram[ram_plr_anim_id] = 0x18;
        state(m) = con_plr_state_30;
        return;
    }
    if (!wall_at(m, m.ram[ram_plr_facing] ? 0xF7 : 0x08, 0x00)) {
        state(m) = con_plr_state_06;
        return;
    }
    move_y(m);
}

// 46: ofs_Grant_state_A226_46: a subweapon thrown from a wall.
void grant_subweapon_on_wall(Machine& m) {
    if (!throw_animation(m)) return;
    start_sequence(m, con_plr_state_30);
}

// sub_A349: has the ceiling ended (fall), or is it spikes (kinds 5, 7:
// sub_83F4 kills unless invincible)? True if he isn't hanging any more.
bool ceiling_lost(Machine& m) {
    uint8_t kind = block_at(m, 0x00, 0xF8);
    if (kind == 0 || kind == 1) {
        grant_start_falling(m);
        return true;
    }
    if ((kind != 5 && kind != 7) || m.ram[ram_invinc_timer] != 0) return false;
    spike_death(m);
    return true;
}

// 32: ofs_Grant_state_A365_32: hanging from the ceiling while Up is held.
// Letting go towards a wall grabs it.
void grant_on_ceiling(Machine& m) {
    if ((m.ram[ram_btn_press] & con_btn_B) && throw_subweapon(m)) {
        set_state_and_animation(m, con_plr_state_48);
        return;
    }
    uint8_t hold = m.ram[ram_btn_hold];
    if (!(hold & con_btn_Up)) {
        if (hold & con_btn_Right) {
            if (wall_at(m, 0x0C, 0x00)) {
                m.ram[ram_plr_pos_X_lo] += 4;
                grab_wall(m, false, 0x18);
                return;
            }
        } else if (hold & con_btn_Left) {
            if (wall_at(m, 0xF4, 0x00)) {
                m.ram[ram_plr_pos_X_lo] -= 4;
                grab_wall(m, true, 0x18);
                return;
            }
        }
        grant_start_falling(m);
        return;
    }
    if (ceiling_lost(m)) return;
    bool left;
    if (!wall_at(m, 0xFF, 0xF8)) {
        left = true;
    } else if (!wall_at(m, 0x01, 0xF8)) {
        left = false;
    } else {   // loc_A3E9: along the ceiling
        if (hold & con_btn_Right) {
            m.ram[ram_plr_facing] = 0;
            set_speed_x(m, wall_at(m, 0x0C, 0x00) ? 0 : 0x0140);
        } else if (hold & con_btn_Left) {
            m.ram[ram_plr_facing] = 1;
            set_speed_x(m, wall_at(m, 0xF4, 0x00) ? 0 : 0xFEC0);
        } else {
            m.ram[ram_plr_anim_id] = 0x1E;
            return;
        }
        objects::animate(m, 0);
        move_x(m);
        return;
    }
    // The ceiling ends: around its edge onto the wall above (sequence 34).
    m.ram[ram_05C1_plr] = left;
    set_wall_x(m, 2);
    m.ram[ram_00D3_pos_Y_lo] = uint8_t(m.ram[ram_plr_pos_Y_lo] - 8);
    start_sequence(m, con_plr_state_34);
}

// 48: ofs_Grant_state_A333_48: a subweapon thrown from the ceiling.
void grant_subweapon_on_ceiling(Machine& m) {
    if (!throw_animation(m)) return;
    set_animation_set(m, 2);
    state(m) = con_plr_state_32;
}

// The climbing sequences and the pause after each (A42E-A4B2): a sequence,
// then a few frames still, then the new state.
void grant_sequence(Machine& m, uint8_t entry, uint8_t next, uint8_t pause) {
    if (!climb_sequence(m, entry)) return;
    state(m) = next;
    m.ram[ram_plr_anim_timer] = pause;
}
bool pause_over(Machine& m) { return --m.ram[ram_plr_anim_timer] == 0; }

void grant_state_34(Machine& m) { grant_sequence(m, 0, con_plr_state_36, 8); }   // ceiling -> wall
void grant_state_36(Machine& m) {
    if (!pause_over(m)) return;
    grab_wall(m, m.ram[ram_05C1_plr] == 0, 0x18);
    m.ram[ram_plr_anim_timer] = 1;   // loc_A455
}
void grant_state_38(Machine& m) { grant_sequence(m, 2, con_plr_state_3A, 0x10); }   // wall -> ceiling
void grant_state_3A(Machine& m) {
    if (pause_over(m)) grab_ceiling(m);
}
void grant_state_3C(Machine& m) { grant_sequence(m, 4, con_plr_state_3E, 8); }   // wall -> floor
void grant_state_3E(Machine& m) {
    if (pause_over(m)) state(m) = con_plr_state_idle_on_ground;
}
void grant_state_40(Machine& m) { grant_sequence(m, 6, con_plr_state_42, 8); }   // floor -> wall
void grant_state_42(Machine& m) {
    if (!pause_over(m)) return;
    grab_wall(m, m.ram[ram_05C1_plr] == 0, 0x36);
}

}  // namespace game::player
