// player_alucard.cpp: Alucard's states (from bank_9C.asm).
#include "game/player_internal.h"

namespace game::player {

// --- Alucard ----------------------------------------------------------------------------
// Alucard has no whip (B shoots, see press_attack). Down + A turns him into
// a bat and back. The bat costs a heart every 60 frames
// (ram_00AE_Alucard_bat_timer), flies with momentum, and bounces off what
// it bumps into (ram_05D8_plr: which side). ram_05C1_plr counts frames in
// the transformation, bounce and flap states.

// Is the state in a $FF-terminated list (tbl_A697_plr_state, tbl_A6A2_plr_state)?
bool in_state_list(Machine& m, uint16_t list, uint8_t s) {
    for (uint16_t a = list;; a++) {
        uint8_t entry = m.read(a);
        if (entry == 0xFF) return false;
        if (entry == s) return true;
    }
}

// sub_A627: walls all around (no room to turn back from a bat)?
bool boxed_in(Machine& m) {
    return wall_at(m, 0x05, 0xF0) && wall_at(m, 0x05, 0x10) && wall_at(m, 0xFB, 0xF0) && wall_at(m, 0xFB, 0x10);
}

// sub_A6A7: the bat's states (tbl_A6A2_plr_state) use the bat's sprites.
void bat_sprites(Machine& m) {
    if (in_state_list(m, lbl::tbl_A6A2_plr_state, state(m))) m.ram[ram_copy_plr_id] = 8;
}

// sub_A64F: Down + A, with hearts, transforms (state 30) or turns the bat
// back (3C), except in the middle of a transformation, on stairs between
// blocks, in cutscenes and dying (tbl_A697_plr_state).
void press_transform(Machine& m) {
    if (m.ram[ram_hp_player] == 0 || m.ram[ram_hearts] == 0) return;
    if (!(m.ram[ram_btn_press] & con_btn_A) || !(m.ram[ram_btn_hold] & con_btn_Down)) return;
    if (in_state_list(m, lbl::tbl_A697_plr_state, state(m))) return;
    if (!in_state_list(m, lbl::tbl_A6A2_plr_state, state(m)))
        state(m) = con_plr_state_30;
    else if (!boxed_in(m))
        state(m) = con_plr_state_3C;
}

// sub_A836_decrease_hearts_while_in_bat_form. True when the hearts have run
// out and there is room to turn back.
bool bat_out_of_hearts(Machine& m) {
    if (m.ram[ram_hearts] == 0) return !boxed_in(m);
    if (--m.ram[ram_00AE_Alucard_bat_timer] == 0) {
        m.ram[ram_00AE_Alucard_bat_timer] = 0x3C;
        far_call(m, 0x80, [](Machine& mm) { decrease_hearts(mm, 1); });   // sub_E753
    }
    return false;
}

// The bat's momentum (bra_A889 ... loc_A9DB): holding a direction
// accelerates by 1/16 pixel per frame per frame, up to 1.25 pixels per frame
// sideways and 1 down or up; otherwise the bat slows down by 1/32 to a stop.
uint16_t slow_down(uint16_t v) {
    if (!(v & 0x8000)) return v < 8 ? 0 : uint16_t(v - 8);
    return v + 8 > 0xFFFF ? 0 : uint16_t(v + 8);
}

void bat_steer_x(Machine& m) {
    uint8_t hold = m.ram[ram_btn_hold];
    uint16_t v = speed_x(m);
    if (hold & con_btn_Right) {
        v = uint16_t(v + 0x10);
        if (v > 0x0140 && v < 0x0200) v = 0x0140;
    } else if (hold & con_btn_Left) {
        v = uint16_t(v - 0x10);
        // (sic) only clamped when the fraction is at most $C0
        if ((v & 0x8000) && (v >> 8) <= 0xFE && (v & 0xFF) <= 0xC0) v = 0xFEC0;
    } else {
        v = slow_down(v);
    }
    set_speed_x(m, v);
}

void bat_steer_y(Machine& m) {
    uint8_t hold = m.ram[ram_btn_hold];
    uint16_t v = speed_y(m);
    if (hold & con_btn_Down) {
        v = uint16_t(v + 0x10);
        if (v > 0x0100 && v < 0x0200) v = 0x0100;
    } else if (hold & con_btn_Up) {
        v = uint16_t(v - 0x10);
        if ((v & 0x8000) && (v >> 8) < 0xFF) v = 0xFF00;
    } else {
        v = slow_down(v);
    }
    set_speed_y(m, v);
}

// bra_A86A / bra_AD1A: the bat faces the way it moves.
void face_motion(Machine& m) {
    if (speed_x(m) != 0) m.ram[ram_plr_facing] = (m.ram[ram_plr_spd_X_lo] & 0x80) ? 1 : 0;
}

// bra_AA48 / bra_AA4C / loc_AB8F: bumped into a wall on the left (0) or
// right (1), the ceiling (2) or the floor (3): bounce off (state 36).
void bat_bump(Machine& m, uint8_t side) {
    m.ram[ram_05D8_plr] = side;
    state(m) = con_plr_state_36;
}

// sub_AA05: walls ahead. In area $60 there are walls the blocks don't show,
// at world X $120 and $2C0 going right and $13E going left (below Y $B0).
void bat_bump_x(Machine& m) {
    if (state(m) == con_plr_state_36) return;
    auto right = [&] {   // loc_AA1C
        if (solid_at(m, 0x08, 0xFA) || solid_at(m, 0x08, 0x06)) bat_bump(m, 1);
    };
    auto left = [&] {   // loc_AA35
        if (solid_at(m, 0xF8, 0xFA) || solid_at(m, 0xF8, 0x06)) bat_bump(m, 0);
    };
    uint16_t world_x = uint16_t(m.ram[ram_plr_pos_X_lo] + (m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]));
    auto near = [&](uint16_t edge) {   // within 4 pixels
        uint16_t d = uint16_t(world_x - edge);
        return d >= 0xFFFC || d < 4;
    };
    auto far_left_of = [&](uint16_t edge) {
        uint8_t hi = uint8_t((world_x - edge) >> 8);
        return (hi & 0x80) && hi != 0xFF;
    };
    bool hidden_walls = m.ram[ram_007D] == 0x60 && m.ram[ram_plr_pos_Y_lo] >= 0xB0;
    if (m.ram[ram_plr_spd_X_lo] & 0x80) {
        if (hidden_walls && near(0x013E))
            bat_bump(m, 0);
        else
            left();
        return;
    }
    if (speed_x(m) == 0) return;
    if (!hidden_walls) {
        right();
    } else if (near(0x0120)) {
        bat_bump(m, 1);
    } else if (far_left_of(0x0120)) {
        left();   // (sic) the wrong side
    } else if (near(0x02C0)) {
        bat_bump(m, 1);
    } else if (far_left_of(0x02C0)) {
        left();   // (sic)
    } else {
        right();
    }
}

// sub_AB15: a solid block at (dx, dy)? Spikes (kinds 5, 7) kill instead.
bool bat_solid_at(Machine& m, uint8_t dx, uint8_t dy) {
    uint8_t kind = block_at(m, dx, dy);
    if (kind == 0) return false;
    if (kind == 5 || kind == 7) {
        kill_player(m);
        return false;
    }
    return true;
}

// sub_AAEC: on one of the moving platforms (objects $7D, $82; see
// air_move_y): its Y minus the player's, else $80.
uint8_t platform_height(Machine& m) {
    uint8_t contact = m.ram[ram_008B] & 0x0F;
    if (contact != 1 && contact != 0x0C) return 0x80;
    uint8_t i = m.ram[ram_0091_object_index];
    uint8_t id = m.ram[ram_obj_id + i];
    if (id != 0x7D && id != 0x82) return 0x80;
    return uint8_t(m.ram[ram_obj_pos_Y_lo + i] - m.ram[ram_plr_pos_Y_lo]);
}

// bra_AB84: the head hit something: bounce down.
void bat_hit_ceiling(Machine& m) {
    snap_to_block(m);
    m.ram[ram_plr_pos_Y_lo] += 6;
    set_speed_y(m, 0);
    bat_bump(m, 2);
}

// bra_ABA0: the feet hit something: bounce up.
void bat_hit_floor(Machine& m) {
    if (state(m) == con_plr_state_death) return;   // spikes
    snap_to_block(m);
    m.ram[ram_plr_pos_Y_lo] += 2;
    set_speed_y(m, 0);
    bat_bump(m, 3);
}

// sub_AB26: floor and ceiling. Water (areas $5x and $60, see sub_8BC0)
// splashes and bounces the bat back up.
void bat_bump_y(Machine& m) {
    if (state(m) == con_plr_state_36) return;
    if (m.ram[ram_plr_spd_Y_lo] & 0x80) {
        if (m.ram[ram_plr_pos_Y_lo] < 0x40 || platform_height(m) > 0x80 || bat_solid_at(m, 0xFA, 0xFA) ||
            bat_solid_at(m, 0x06, 0xFA))
            bat_hit_ceiling(m);
        return;
    }
    if (speed_y(m) == 0) return;
    uint8_t area = m.ram[ram_007D];
    bool water = false;
    if ((area & 0xF0) == 0x50) {
        water = m.ram[ram_plr_pos_Y_lo] >= m.read(uint16_t(lbl::tbl_AC0D + (area & 0x0F)));
    } else if ((area & 0xF0) == 0x60 && (area & 0x0F) == 0 && m.ram[ram_plr_pos_Y_lo] >= 0xBC) {
        uint16_t world_x = uint16_t(m.ram[ram_plr_pos_X_lo] + (m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]));
        water = world_x < 0x0120 || world_x >= 0x02C0;
    }
    if (water) {   // bra_ABC5
        splash(m);
        bat_hit_floor(m);
        return;
    }
    if (platform_height(m) < 0x80 || bat_solid_at(m, 0xFA, 0x06) || bat_solid_at(m, 0x06, 0x06)) bat_hit_floor(m);
}

void animate_and_move_both(Machine& m) {
    objects::animate(m, 0);
    move_x(m);
    move_y(m);
}

// 18, 1A, 1E: ofs_Alucard_state_A5F8_18_RTS: no whip states.
void alucard_none(Machine&) {}

// 1C: ofs_Alucard_state_A5F9_1C_normal_attack_duck: shooting while ducking.
void alucard_shoot_ducking(Machine& m) {
    Floor floor = check_floor(m, 0x10);
    if (floor == Floor::kKilled) return;
    if (floor == Floor::kNone) {
        start_falling(m);
        return;
    }
    ground_effects(m);
    stand_up_unless_down(m);
    if (state(m) == con_plr_state_idle_on_ground) {   // stood up: on with the shot
        state(m) = con_plr_state_subw_atk_on_ground;
        state_subweapon_on_ground(m);
        return;
    }
    if (!throw_animation(m)) return;
    state(m) = con_plr_state_duck;
    m.ram[ram_plr_anim_id] = 0x0E;
}

// 30: ofs_Alucard_state_A6BB_30: the transformation starts.
void alucard_to_bat(Machine& m) {
    play_sound(m, con_sfx_2F);
    set_animation_set(m, 5);
    m.ram[ram_05C1_plr] = 1;
    m.ram[ram_00AE_Alucard_bat_timer] = 1;
    state(m) = con_plr_state_32;
}

// The end of a transformation's animation (bra_A6DE, bra_A742): its first
// frame shown for the last time.
bool transformation_done(Machine& m) {
    if (m.ram[ram_05C1_plr] != 0) {
        m.ram[ram_05C1_plr]--;
        return false;
    }
    return m.ram[ram_plr_anim_cnt] == 0 && m.ram[ram_plr_anim_timer] == 1;
}

// 32: ofs_Alucard_state_A6D3_32: becoming a bat.
void alucard_turning_to_bat(Machine& m) {
    if (!transformation_done(m)) {
        objects::animate(m, 0);
        return;
    }
    set_animation_set(m, 3);
    if (wall_at(m, 0x00, 0x00) && !wall_at(m, 0x00, 0x08)) m.ram[ram_plr_pos_Y_lo] += 8;   // sub_A70A
    set_speed_y(m, 0);
    set_speed_x(m, 0);
    state(m) = con_plr_state_34;
}

// 34: ofs_Alucard_state_A856_34: flying.
void bat_fly(Machine& m) {
    if (bat_out_of_hearts(m)) {
        state(m) = con_plr_state_3C;
        return;
    }
    uint8_t kind = block_at(m, 0x00, 0x10);
    if (kind == 2 || kind == 3) {
        state(m) = con_plr_state_40;
        return;
    }
    face_motion(m);
    if (m.ram[ram_btn_press] & con_btn_A) {   // loc_A776: flap
        set_speed_y(m, 0xFC00);
        m.ram[ram_05C1_plr] = 0x15;
        state(m) = con_plr_state_3A;
        return;
    }
    bat_steer_x(m);
    bat_steer_y(m);
    m.ram[ram_05AA_plr] = (m.ram[ram_btn_hold] & con_btns_Dpad) ? 4 : 3;   // flapping or gliding
    bat_bump_x(m);
    bat_bump_y(m);
    animate_and_move_both(m);
}

// 36: ofs_Alucard_state_AC8F_36: bounce back from what was bumped.
void bat_bounce_start(Machine& m) {
    state(m) = con_plr_state_38;
    m.ram[ram_05C1_plr] = 3;
    uint8_t side = m.ram[ram_05D8_plr];   // tbl_ACBF_speed
    uint16_t speed = (side & 1) ? 0xFF00 : 0x0100;
    if (side < 2)
        set_speed_x(m, speed);
    else
        set_speed_y(m, speed);
}

// 38: ofs_Alucard_state_ACC7_38: 3 frames of bounce (sub_AC11 and
// sub_AC44 stop it at walls).
void bat_bounce(Machine& m) {
    if (bat_out_of_hearts(m)) {
        state(m) = con_plr_state_3C;
        return;
    }
    if (--m.ram[ram_05C1_plr] == 0) {
        if (m.ram[ram_05D8_plr] < 2)
            set_speed_x(m, 0);
        else
            set_speed_y(m, 0);
        state(m) = con_plr_state_34;
        return;
    }
    m.ram[ram_05AA_plr] = 4;
    uint8_t dx = (m.ram[ram_plr_spd_X_lo] & 0x80) ? 0xF8 : 0x08;
    if (solid_at(m, dx, 0xFA) || solid_at(m, dx, 0x06)) set_speed_x(m, 0);
    if (m.ram[ram_plr_spd_Y_lo] & 0x80) {
        if (solid_at(m, 0xFA, 0xFA) || solid_at(m, 0x06, 0xFA)) {
            snap_to_block(m);
            m.ram[ram_plr_pos_Y_lo] += 6;
            set_speed_y(m, 0);
        }
    } else if (solid_at(m, 0xFA, 0x06) || solid_at(m, 0x06, 0x06)) {
        snap_to_block(m);
        m.ram[ram_plr_pos_Y_lo] += 2;
        set_speed_y(m, 0);
    }
    animate_and_move_both(m);
}

// 3A: ofs_Alucard_state_AD07_3A: a flap: 4 pixels per frame up, slowing
// by 1/4 pixel per frame, for 20 frames.
void bat_flap(Machine& m) {
    if (bat_out_of_hearts(m)) {
        state(m) = con_plr_state_3C;
        return;
    }
    if (--m.ram[ram_05C1_plr] == 0) {
        state(m) = con_plr_state_34;
        return;
    }
    face_motion(m);
    bat_steer_x(m);
    set_speed_y(m, uint16_t(speed_y(m) + 0x0040));
    m.ram[ram_05AA_plr] = 4;
    bat_bump_y(m);
    bat_bump_x(m);
    if (state(m) == con_plr_state_36 && m.ram[ram_05D8_plr] < 2) set_speed_y(m, 0);
    animate_and_move_both(m);
}

// 3C: ofs_Alucard_state_A726_3C: turning back.
void bat_to_alucard(Machine& m) {
    set_animation_set(m, 6);
    m.ram[ram_05C1_plr] = 1;
    state(m) = con_plr_state_3E;
}

// 3E: ofs_Alucard_state_A737_3E: then he falls (on the floor if there is one).
void bat_turning_back(Machine& m) {
    if (!transformation_done(m)) {
        objects::animate(m, 0);
        return;
    }
    if (solid_at(m, 0x05, 0x10) || solid_at(m, 0xFB, 0x10)) snap_to_block(m);
    start_falling(m);   // loc_A763
    m.ram[ram_plr_anim_id] = 0x0E;
}

// 40, 42: over blocks of kinds 2 and 3 the bat is carried right or left
// at 1.5 pixels per frame; low over them (42), Up rises and other buttons
// sink, 1/4 pixel per frame.
bool bat_carried_along(Machine& m) {
    uint8_t kind = block_at(m, 0x00, 0x10);
    if (kind != 2 && kind != 3) {
        state(m) = con_plr_state_34;   // bra_A82A
        return false;
    }
    set_speed_x(m, kind == 2 ? 0x0180 : 0xFE80);
    return true;
}

void bat_carried(Machine& m) {   // 40: ofs_Alucard_state_A7ED_40
    if (!bat_carried_along(m)) return;
    m.ram[ram_plr_pos_Y_lo]++;
    if (solid_at(m, 0x00, 0x06)) state(m) = con_plr_state_42;
    move_x(m);
}

void bat_carried_low(Machine& m) {   // 42: ofs_Alucard_state_A78B_42
    uint8_t hold = m.ram[ram_btn_hold];
    bool sink_or_rise = true;
    if (hold & con_btn_Up)
        set_speed_y(m, 0xFFC0);
    else if (hold == 0 || solid_at(m, 0x00, 0x06))
        sink_or_rise = false;
    else
        set_speed_y(m, 0x0040);
    if (sink_or_rise) {   // loc_A7B5
        unsigned fraction = m.ram[ram_plr_pos_Y_fr] + m.ram[ram_plr_spd_Y_fr];
        m.ram[ram_plr_pos_Y_fr] = uint8_t(fraction);
        m.ram[ram_plr_pos_Y_lo] = uint8_t(m.ram[ram_plr_pos_Y_lo] + m.ram[ram_plr_spd_Y_lo] + (fraction >> 8));
    }
    if (!bat_carried_along(m)) return;
    objects::animate(m, 0);
    move_x(m);
}

}  // namespace game::player
