// Enemies in the air and the water: floating, rising and sinking, bobbing,
// fliers, splashes, the bat-like flutter and aimed fliers.
//
// The script interpreter and the opcode list: ai_script.cpp.
#include "game/ai_internal.h"

namespace game::objects::ai {

// --- Floating, rising and sinking (bank $96 $8719-$8939) -------------------------------

// sub_873F_set_random_spd_Y_and_timer: a random float (tbl_875B / tbl_8763
// speeds, tbl_876B frames in ram_obj_0634), from set ram_obj_0646.
void random_float(Machine& m, uint8_t x) {
    uint8_t k = uint8_t((m.ram[ram_random] & 0x03) + field(m, ram_obj_0646, x));
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_875B_spd_Y_lo + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_8763_spd_Y_fr + k));
    field(m, ram_obj_0634, x) = m.read(uint16_t(lbl::tbl_876B + k));
}

// A3: start floating around the current height (the set by the screen's
// half).
void op_float_start(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    field(m, ram_obj_0646, x) = (field(m, ram_obj_pos_Y_lo, x) & 0x80) ? 0 : 4;
    random_float(m, x);
    field(m, ram_obj_0634, x) = 1;
    field(m, ram_061D_obj, x) = 1;
    field(m, ram_obj_config, x) = field(m, ram_obj_pos_Y_lo, x);
}

void op_float(Step s) {   // A4: bobbing (9D), a new random float each time one ends
    if (--field(s.m, ram_obj_0634, s.x) != 0) {
        op_bob_9D(s);
        return;
    }
    random_float(s.m, s.x);
}

void op_set_speed_y_from_table(Step s) {   // 6F: tbl_878F / tbl_8791 by arg1; ram_obj_config arg2
    Machine& m = s.m;
    uint8_t k = s.arg(1);
    field(m, ram_obj_spd_Y_lo, s.x) = m.read(uint16_t(lbl::tbl_878F_spd_Y_lo_01 + k));
    field(m, ram_obj_spd_Y_fr, s.x) = m.read(uint16_t(lbl::tbl_8791_spd_Y_fr_80 + k));
    field(m, ram_obj_config, s.x) = s.arg(2);
    next(m, s.x);
}

// 70: for ram_obj_config frames, the vertical speed drops by arg1/256.
void op_slow_down_y(Step s) {
    if (--field(s.m, ram_obj_config, s.x) == 0) {
        next(s.m, s.x);
        return;
    }
    uint16_t v = uint16_t((field(s.m, ram_obj_spd_Y_lo, s.x) << 8 | field(s.m, ram_obj_spd_Y_fr, s.x)) - s.arg(1));
    set_speed_y(s.m, s.x, v);   // sub_80A1_decrease_spd_Y
}

// 67: blinking (con_obj_flag_08 every other frame) until the player is
// within 64 pixels across (ram_obj_config 0) or farther (not 0).
void op_blink_until_player(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if ((m.ram[ram_frm_cnt] & 0x01) == 0) field(m, ram_obj_flags, x) ^= con_obj_flag_08;
    bool near = distance_x(m, x) < 0x40;
    if (field(m, ram_obj_config, x) == 0 ? near : !near) next(m, x);
}

// 60: bob (59), and with nothing under it (probe 0A) fall: step $16.
void op_bob_or_fall(Step s) {
    op_bob_for(s);
    if (probe(s.m, s.x, 0x0A) != 0) return;
    start_falling(s.m, s.x);
    field(s.m, ram_obj_ai_subscript, s.x) = 0x16;
}

// 61: fall (gravity $14) until probe arg2 finds something: step arg1.
void op_fall_until(Step s) {
    add_speed_y(s.m, s.x, 0x14);
    field(s.m, ram_obj_config, s.x) = s.arg(1);
    if (probe(s.m, s.x, s.arg(2)) == 0) return;
    field(s.m, ram_obj_ai_subscript, s.x) = field(s.m, ram_obj_config, s.x);
}

void op_launch_y(Step s) {   // 63: vertical speed arg1 pixels, ram_obj_config arg2
    next(s.m, s.x);
    clear_speed(s.m, s.x);
    field(s.m, ram_obj_spd_Y_lo, s.x) = s.arg(1);
    field(s.m, ram_obj_config, s.x) = s.arg(2);
}

// 98: jump out of the water (ram_00CA_spawning_pos_Y_lo is its surface):
// arg1 1 straight up; 0 as high as the player is above the water
// (tbl_887F / tbl_8884). Out of the water (the check uses the object's
// own position as the offset, sic) it splashes and faces the player;
// else sub_B584 picks what it becomes.
void op_leap_from_water(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    clear_speed(m, x);
    if (s.arg(1) != 0) {
        field(m, ram_obj_spd_Y_lo, x) = 0xFF;
        return;
    }
    uint8_t d = distance(m.ram[ram_00CA_spawning_pos_Y_lo], m.ram[ram_plr_pos_Y_lo]);
    uint8_t k = d < 0x38 ? 0 : d < 0x48 ? 1 : d < 0x58 ? 2 : d < 0x68 ? 3 : 4;
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_8884_spd_Y_fr + k));
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_887F_spd_Y_lo + k));
    if (block_at_object(m, x, field(m, ram_obj_pos_X_lo, x), field(m, ram_obj_pos_Y_lo, x)) != 0) {
        clear_killed(m, x);
        field(m, ram_obj_id, x) = 0;
        return;
    }
    play_sound(m, con_sfx_water_splash_1);
    set_flags(m, x, con_obj_flag_40);
    face_player(m, x);
    field(m, ram_obj_type, x) = con_obj_type_08;
    field(m, ram_obj_anim_id, x) = 0x46;
    set_flags(m, x, con_obj_flag_20);
}

// sub_992B: a splash at the object: drops (script $2A) 24 pixels up.
void water_splash(Machine& m, uint8_t x) { fill_with_pieces(m, x, 0x18, 0x2A); }

// loc_88B3: landed: feet on the grid, still, the next step.
void land_still(Machine& m, uint8_t x) {
    next(m, x);
    field(m, ram_obj_pos_Y_lo, x) &= 0xF0;   // sub_8B95
    clear_speed(m, x);
}

// 99: falling (gravity $20): arg1 1 splashes in when 16 pixels below the
// surface; 0 lands on probe 06, or splashes in and is gone.
void op_fall_into_water(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    add_speed_y(m, x, 0x20);
    bool under = uint8_t(field(m, ram_obj_pos_Y_lo, x) - 0x10) >= m.ram[ram_00CA_spawning_pos_Y_lo];
    if (s.arg(1) != 0) {
        if (!under) return;
        next(m, x);
        water_splash(m, x);
        return;
    }
    if (field(m, ram_obj_spd_Y_lo, x) & 0x80) return;
    if (probe(m, x, 0x06) != 0) {
        land_still(m, x);
        return;
    }
    if (!under) return;
    water_splash(m, x);
    op_delete(s);
}

// 64: falling (gravity ram_obj_config) until, by arg1: 1 off the bottom
// (Y $F8); 2 into the water line (tbl_8935, by Sunken City or not); 3 the
// same lower down (tbl_8937, by block) going to step arg2; else landing on
// probe 06.
void op_fall_until_kind(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    add_speed_y(m, x, field(m, ram_obj_config, x));
    uint8_t kind = s.arg(1);
    uint8_t y = field(m, ram_obj_pos_Y_lo, x);
    if (kind == 1) {
        if (y >= 0xF8) next(m, x);
        return;
    }
    if (kind == 2) {
        if (y < m.read(uint16_t(lbl::tbl_8935_pos_Y_lo + (m.ram[ram_blk_id_hi] == 0x08 ? 0 : 1)))) return;
        next(m, x);
        water_splash(m, x);
        return;
    }
    if (field(m, ram_obj_spd_Y_lo, x) & 0x80) return;
    if (kind == 3) {
        uint8_t k = m.ram[ram_blk_id_hi] != 0x08 ? 0 : m.ram[ram_blk_id_lo] != 0 ? 1 : 2;
        if (y >= m.read(uint16_t(lbl::tbl_8937_pos_Y_lo + k))) {
            field(m, ram_obj_ai_subscript, x) = s.arg(2);
            water_splash(m, x);
            return;
        }
    }
    if (probe(m, x, 0x06) != 0) land_still(m, x);
}

// --- Fliers and splashes (bank $96 $943B-$9788) -------------------------------------

// 7F: facing the player (91), at a speed by the distance across and up or
// down (16-pixel steps; tbl_9473 / tbl_9487, read on past their ends).
void op_fly_at_player(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    op_face_player_across_screens(s);
    uint8_t k = uint8_t(distance_x(m, x) >> 4);
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_9473_spd_X_lo + k));
    field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_947D_spd_X_fr + k));
    if (field(m, ram_obj_facing, x)) invert_speed_x(m, x);
    k = uint8_t(distance_y(m, x) >> 4);
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_9487_spd_Y_lo + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_9491_spd_Y_fr + k));
}

// 80: slowing down (16/256 a frame) until it goes up: sound $26, the
// animation (type 12, set 6), 48 frames on.
void op_slow_then_rise(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (!(field(m, ram_obj_spd_Y_lo, x) & 0x80)) {
        sub_speed_y(m, x, 0x10);
        return;
    }
    play_sound(m, con_sfx_26);
    clear_flags(m, x, con_obj_flag_20);
    prepare_animation(m, x, con_obj_type_12, 0x06);
    field(m, ram_obj_config, x) = 0x30;
    next(m, x);
}

// 81: keep slowing down (rising faster) for ram_obj_config frames.
void op_rise_for_config(Step s) {
    if (--field(s.m, ram_obj_config, s.x) == 0)
        next(s.m, s.x);
    else
        sub_speed_y(s.m, s.x, 0x10);
}

// 82: rising faster, until above Y $28 (or below $E8): gone, and its
// spawner (ram_obj_0646) may spawn again.
void op_rise_away(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    sub_speed_y(m, x, 0x10);
    uint8_t y = field(m, ram_obj_pos_Y_lo, x);
    if (y >= 0x28 && y < 0xE8) return;
    m.ram[ram_spawner_subscript + field(m, ram_obj_0646, x)] = 0;
    op_delete(s);
}

// 83, 3E: up, 1 pixel per frame.
void op_go_up(Step s) {
    next(s.m, s.x);
    clear_speed(s.m, s.x);
    field(s.m, ram_obj_spd_Y_lo, s.x) = 0xFF;
}

// 3C: step arg2 (once) when ram_obj_0634 is set, else arg1.
void op_branch_on_0634(Step s) {
    uint8_t& flag = field(s.m, ram_obj_0634, s.x);
    uint8_t k = 1;
    if (flag != 0) {
        flag = 0;
        k = 2;
    }
    field(s.m, ram_obj_ai_subscript, s.x) = s.arg(k);
}

// 3D: rising faster until something is above (probe 04: stop, on), or
// above Y $30: no sprite, step arg1.
void op_rise_to_ceiling(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    sub_speed_y(m, x, 0x10);
    if (probe(m, x, 0x04) != 0) {
        clear_speed(m, x);
        next(m, x);
        return;
    }
    if (field(m, ram_obj_pos_Y_lo, x) >= 0x30) return;
    field(m, ram_obj_anim_id, x) = 0;
    clear_speed(m, x);
    field(m, ram_obj_ai_subscript, x) = s.arg(1);
}

// 40: facing the player, 0.75 forward and 1.5 down.
void op_drift_down(Step s) {
    face_player(s.m, s.x);
    set_speed_forward(s.m, s.x, 0x00C0);
    set_speed_y(s.m, s.x, 0x0180);
    next(s.m, s.x);
}

// 41: rising faster (20/256) up to 3 pixels a frame; something above
// (probe 04): ram_obj_0634 set, stop, on; above Y $30: no sprite, step $17.
void op_rise_to_ceiling_41(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (probe(m, x, 0x04) != 0) {
        field(m, ram_obj_0634, x)++;
        clear_speed(m, x);   // loc_95AE
        next(m, x);
        return;
    }
    sub_speed_y(m, x, 0x14);
    uint8_t lo = field(m, ram_obj_spd_Y_lo, x);
    if (!(lo & 0x80) || lo >= 0xFD) return;
    if (field(m, ram_obj_pos_Y_lo, x) >= 0x30) {
        set_speed_y(m, x, 0xFD00);
        return;
    }
    clear_speed(m, x);
    field(m, ram_obj_anim_id, x) = 0;
    field(m, ram_obj_ai_subscript, x) = 0x17;
}

// 43: vertical speed arg1.arg2.
void op_speed_y(Step s) {
    field(s.m, ram_obj_spd_Y_lo, s.x) = s.arg(1);
    field(s.m, ram_obj_spd_Y_fr, s.x) = s.arg(2);
    next(s.m, s.x);
}

// 42: at Y $30 above the player, then 43.
void op_above_player(Step s) {
    field(s.m, ram_obj_pos_Y_lo, s.x) = 0x30;
    field(s.m, ram_obj_pos_X_lo, s.x) = s.m.ram[ram_plr_pos_X_lo];
    op_speed_y(s);
}

// 3F: falling (16/256) up to 2 pixels a frame (any speed of 2 or more as
// unsigned, so rising too) until on something (probe 03): stop, on.
void op_fall_to_floor(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (probe(m, x, 0x03) != 0) {
        clear_speed(m, x);
        next(m, x);
        return;
    }
    add_speed_y(m, x, 0x10);
    if (field(m, ram_obj_spd_Y_lo, x) >= 2) set_speed_y(m, x, 0x0200);
}

// 45: a water drop (a fish leaping out): one of 8 arcs by slot and frame;
// arg1 frames. The original stores the X fraction into the Y fraction, then
// overwrites it: the X fraction stays as it was.
void op_water_drop(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    field(m, ram_061D_obj, x) = s.arg(1);
    uint8_t k = uint8_t((x + m.ram[ram_frm_cnt]) & 0x07);
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_95FB_spd_X_lo + k));
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_960B_spd_Y_lo + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_9613_spd_Y_fr + k));
    field(m, ram_obj_config, x) = m.read(uint16_t(lbl::tbl_961B + k));
    next(m, x);
}

// 2E: gone (with its script) when inside something, or off the screen (0E).
void op_delete_in_wall(Step s) {
    if (block_at_object(s.m, s.x, 0x00, 0x04) != 0)
        op_delete(s);
    else
        op_delete_off_screen(s);
}

// 46: falling (gravity ram_obj_config) for ram_061D frames, then gone.
void op_water_drop_fall(Step s) {
    if (--field(s.m, ram_061D_obj, s.x) == 0) {
        op_delete(s);
        return;
    }
    add_speed_y(s.m, s.x, field(s.m, ram_obj_config, s.x));
    op_delete_in_wall(s);
}

// 5A: falling (gravity 0-7 by slot and frame) with a frame-count X fraction.
void op_debris_fall(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    field(m, ram_obj_spd_X_fr, x) = m.ram[ram_frm_cnt];
    add_speed_y(m, x, uint8_t((x + m.ram[ram_frm_cnt]) & 0x07));
    op_delete_in_wall(s);
}

// 47 (4A-4C unused): bat-like flight starts: still, a random wait (longer
// when the player is within 64 pixels up or down).
void op_flutter_start(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    field(m, ram_obj_0634, x) = 0;
    op_next_move(s);
    field(m, ram_061D_obj, x) = 0;
    clear_speed(m, x);
    uint16_t table = distance_y(m, x) < 0x40 ? lbl::tbl_9673 : lbl::tbl_9677;
    field(m, ram_obj_config, x) = m.read(uint16_t(table + (m.ram[ram_random] & 0x03)));
}

// 48: drifting (8/256 a frame up or down by ram_061D, forward) for
// ram_obj_config frames; then a new random wait, on.
void op_flutter(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (--field(m, ram_obj_config, x) == 0) {
        field(m, ram_obj_config, x) = m.read(uint16_t(lbl::tbl_9694 + (m.ram[ram_frm_cnt] & 0x03)));
        next(m, x);   // loc_819B
        clear_flags(m, x, con_obj_flag_40);
        return;
    }
    face_player(m, x);   // sub_8243
    if (across(m, x)) field(m, ram_obj_facing, x) ^= 1;
    if (field(m, ram_061D_obj, x))
        add_speed_y(m, x, 0x08);
    else
        sub_speed_y(m, x, 0x08);
    if (field(m, ram_obj_facing, x))
        sub_speed_x(m, x, 0x08);
    else
        add_speed_x(m, x, 0x08);
}

// 49: after ram_obj_config frames a swoop at the player (up when below
// it), back to 48; the 8th time it flies off (script over).
void op_swoop(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (--field(m, ram_obj_config, x) != 0) return;
    set_flags(m, x, con_obj_flag_40);
    clear_speed(m, x);
    uint8_t f2 = uint8_t(field(m, ram_obj_facing, x) * 2);
    if (++field(m, ram_obj_0634, x) >= 8) {
        face_player(m, x);
        field(m, ram_obj_ai_script, x) = 0;
        set_speed_x(m, x, table_word(m, uint16_t(lbl::tbl_9750_spd_X + field(m, ram_obj_facing, x) * 2)));
        return;
    }
    field(m, ram_obj_ai_subscript, x)--;
    field(m, ram_061D_obj, x) = field(m, ram_obj_pos_Y_lo, x) < m.ram[ram_plr_pos_Y_lo] ? 0 : 1;   // sub_9779
    uint8_t k = uint8_t((m.ram[ram_random] & 0x03) * 2);
    bool level = distance_y(m, x) < 0x20;   // bra_9709
    set_speed_y(m, x, table_word(m, uint16_t((level ? lbl::tbl_9740_spd_Y : lbl::tbl_9738_spd_Y) + k)));
    field(m, ram_obj_config, x) = m.read(uint16_t((level ? lbl::tbl_974C : lbl::tbl_9748) + k / 2));
    set_speed_x(m, x, table_word(m, uint16_t((level ? lbl::tbl_9758_spd_X : lbl::tbl_9754_spd_X) + f2)));
    if (field(m, ram_061D_obj, x)) invert_speed_y(m, x);   // loc_9700
}

// --- Aimed fliers (bank $96 $9789-$98AA) -----------------------------------------------

// sub_97A1: the speed for direction dir (of 32) from the speed set in
// ram_0010: the speeds are for the first eighth of a turn, mirrored for
// the rest (tbl_97E0).
void aim(Machine& m, uint8_t x, uint8_t dir) {
    m.ram[ram_0000_t07B] = dir;
    uint8_t k = uint8_t((m.read(uint16_t(lbl::tbl_97E0_index + dir)) + m.read(uint16_t(lbl::tbl_9800_offset_12 + m.ram[ram_0010_tFFE_useless_01]))) * 2);
    uint8_t k1 = uint8_t(k + 1);
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_9803_spd_Y + k));
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_9839_spd_X + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_9803_spd_Y + k1));
    field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_9839_spd_X + k1));
    if (dir & 0x10) invert_speed_x(m, x);
    if (uint8_t(dir + 8) & 0x10) invert_speed_y(m, x);
}

// 56: at the player, from one of 32 directions (bank $8C's direction_toward:
// the direction to $04,$05 into $00); arg1 picks the speed set.
void op_aim_at_player(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    m.ram[ram_0010_tFFE_useless_01] = s.arg(1);
    m.ram[ram_0004_t013_pos_X_lo] = m.ram[ram_plr_pos_X_lo];
    m.ram[ram_0005_t009_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];
    m.cpu.x = x;
    with_bank(m, 0x8C, direction_toward);   // sub_FF30
    aim(m, x, m.ram[ram_0000_t07B]);
}

// 57: facing the player (91), forward (faster in the 2nd quest), and 1/4
// up or down towards it.
void op_drift_at_player(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    op_face_player_across_screens(s);
    uint8_t k = uint8_t(m.ram[ram_quest] * 2 + field(m, ram_obj_facing, x));
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_989F_spd_X_lo + k));
    field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_98A3_spd_X_fr + k));
    k = field(m, ram_obj_pos_Y_lo, x) < m.ram[ram_plr_pos_Y_lo] ? 0 : 1;
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_98A7_spd_Y_lo + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_98A9_spd_Y_fr + k));
}

void add_air_ops(Op* table) {
    table[0x2E] = op_delete_in_wall;
    table[0x3C] = op_branch_on_0634;
    table[0x3D] = op_rise_to_ceiling;
    table[0x3E] = op_go_up;
    table[0x3F] = op_fall_to_floor;
    table[0x40] = op_drift_down;
    table[0x41] = op_rise_to_ceiling_41;
    table[0x42] = op_above_player;
    table[0x43] = op_speed_y;
    table[0x45] = op_water_drop;
    table[0x46] = op_water_drop_fall;
    table[0x47] = op_flutter_start;
    table[0x48] = op_flutter;
    table[0x49] = op_swoop;
    table[0x4A] = op_flutter_start;
    table[0x4B] = op_flutter_start;
    table[0x4C] = op_flutter_start;
    table[0x56] = op_aim_at_player;
    table[0x57] = op_drift_at_player;
    table[0x5A] = op_debris_fall;
    table[0x60] = op_bob_or_fall;
    table[0x61] = op_fall_until;
    table[0x63] = op_launch_y;
    table[0x64] = op_fall_until_kind;
    table[0x67] = op_blink_until_player;
    table[0x6F] = op_set_speed_y_from_table;
    table[0x70] = op_slow_down_y;
    table[0x7F] = op_fly_at_player;
    table[0x80] = op_slow_then_rise;
    table[0x81] = op_rise_for_config;
    table[0x82] = op_rise_away;
    table[0x83] = op_go_up;
    table[0x98] = op_leap_from_water;
    table[0x99] = op_fall_into_water;
    table[0xA3] = op_float_start;
    table[0xA4] = op_float;
}

}  // namespace game::objects::ai
