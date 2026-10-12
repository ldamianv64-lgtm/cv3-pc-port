// Enemies on the ground: walking, jumping and landing, hopping, sliding,
// patrols, carriers and wall crawlers.
//
// The script interpreter and the opcode list: ai_script.cpp.
#include "game/ai_internal.h"

namespace game::objects::ai {

// --- Walking on the ground -------------------------------------------------------------

// sub_B7A6: the block (0 = empty) at one of the probes around the object
// (con_B7BD: tbl_B7BD_pos_X_lo / tbl_B7E3_pos_Y_lo, mirrored by facing).
uint8_t probe(Machine& m, uint8_t x, uint8_t which) {
    uint8_t k = uint8_t(which * 2 + (field(m, ram_obj_facing, x) ? 1 : 0));
    return block_at_object(m, x, m.read(uint16_t(lbl::tbl_B7BD_pos_X_lo + k)), m.read(uint16_t(lbl::tbl_B7E3_pos_Y_lo + k)));
}

// sub_8B91_correct_pos_Y_lo: feet on the block grid (the world's in
// vertical levels, 3 pixels down).
void snap_to_block(Machine& m, uint8_t x) {
    uint8_t& y = field(m, ram_obj_pos_Y_lo, x);
    if (!(m.ram[ram_blk_scroll_type] & 0x80)) {
        y &= 0xF0;
        return;
    }
    uint8_t cam = m.ram[ram_cam_pos_lo];
    y = uint8_t(((y + cam) & 0xF0) - cam + 3);
}

// loc_895E_invert_facing_and_spd_X.
void turn_around(Machine& m, uint8_t x) {
    field(m, ram_obj_facing, x) ^= 1;
    invert_speed_x(m, x);
}

// 2F: walk for ram_obj_config frames, turning at walls and edges (probe 05:
// floor ahead, 00: wall ahead); script $29 also turns before X $70 of the
// Catacombs' first screen. Scripts $13 and $14 fall off ledges (probe 0D).
void op_walk(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x, script = field(m, ram_obj_ai_script, x);
    if ((script == 0x14 || script == 0x13) && probe(m, x, 0x0D) == 0) {   // bra_9192
        start_falling(m, x);
        if (script == 0x14)
            field(m, ram_obj_ai_subscript, x) = 0x25;
        else
            next(m, x);
        return;
    }
    bool turn = probe(m, x, 0x05) == 0;
    if (!turn) {
        snap_to_block(m, x);
        if (script == 0x29 && m.ram[ram_blk_id_hi] == 0x09 && m.ram[ram_cam_pos_hi] == 0 &&
            uint8_t(m.ram[ram_cam_pos_lo] + field(m, ram_obj_pos_X_lo, x)) < 0x70)
            turn = true;
        else
            turn = probe(m, x, 0x00) != 0;
    }
    if (turn) {
        turn_around(m, x);
        return;
    }
    if (--field(m, ram_obj_config, x) == 0) {   // bra_9184
        clear_flags(m, x, con_obj_flag_40);
        next(m, x);
    }
}

// 1C: walk, turning at walls (probe 00); nothing under the feet (probes 01
// and 06) starts a fall. Script 2 walks ram_obj_config frames, then skips
// a step.
void op_walk_or_fall(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (probe(m, x, 0x01) == 0 && probe(m, x, 0x06) == 0) {
        next(m, x);
        start_falling(m, x);
    }
    if (probe(m, x, 0x00) != 0) {
        turn_around(m, x);
        return;
    }
    if (field(m, ram_obj_ai_script, x) != 0x02) return;
    if (--field(m, ram_obj_config, x) == 0) field(m, ram_obj_ai_subscript, x) += 2;
}

// 1D: fall (gravity $14) until probe arg2 finds the floor, then land and go
// to step arg1.
void op_fall_to(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    field(m, ram_obj_config, x) = s.arg(1);
    if (probe(m, x, s.arg(2)) == 0) {
        add_speed_y(m, x, 0x14);
        return;
    }
    clear_speed(m, x);
    clear_flags(m, x, con_obj_flag_20);
    field(m, ram_obj_pos_Y_lo, x) &= 0xF0;
    field(m, ram_obj_ai_subscript, x) = field(m, ram_obj_config, x);
}

// 32: fall with gravity arg1 until off the screen (loc_8E20, as 0E).
void op_fall_away(Step s) {
    add_speed_y(s.m, s.x, s.arg(1));
    op_delete_off_screen(s);
}

// Bobbing around a height (ram_obj_config, kept with the screen in
// vertical levels): the vertical speed goes against the distance (12), or
// in vertical levels against the 16-bit distance from 1:Y to
// ram_061D:config (9D).
void pull_towards(Machine& m, uint8_t x, uint16_t distance) {   // loc_86E8
    uint16_t speed = uint16_t((field(m, ram_obj_spd_Y_lo, x) << 8 | field(m, ram_obj_spd_Y_fr, x)) - distance);
    field(m, ram_obj_spd_Y_fr, x) = uint8_t(speed);
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(speed >> 8);
}

uint16_t distance_from_height(Machine& m, uint8_t x) {   // bra_86D8_horisontal
    uint8_t y = field(m, ram_obj_pos_Y_lo, x), height = field(m, ram_obj_config, x);
    return uint16_t((y >= height ? 0x0000 : 0xFF00) | uint8_t(y - height));
}

void op_bob(Step s) {   // 12
    Machine& m = s.m;
    if (m.ram[ram_blk_scroll_type] & 0x80) field(m, ram_obj_config, s.x) += m.ram[ram_006E_cam_speed];
    pull_towards(m, s.x, distance_from_height(m, s.x));
}

void op_bob_9D(Step s) {   // 9D
    Machine& m = s.m;
    uint8_t x = s.x;
    if (!(m.ram[ram_blk_scroll_type] & 0x80)) {
        pull_towards(m, x, distance_from_height(m, x));
        return;
    }
    uint16_t height = uint16_t(field(m, ram_061D_obj, x) << 8 | field(m, ram_obj_config, x));
    pull_towards(m, x, uint16_t((0x0100 | field(m, ram_obj_pos_Y_lo, x)) - height));
}

// sub_8113_check_for_Sunken_City: the flooded part (blocks 08-03 on).
bool in_flooded_city(Machine& m) { return m.ram[ram_blk_id_hi] == 0x08 && m.ram[ram_blk_id_lo] >= 0x03; }

// sub_8120: in the flooded part of the Sunken City, gone (with its script)
// below the water line (ram_00CA_spawning_pos_Y_lo).
bool sink_in_water(Step s) {
    if (!in_flooded_city(s.m) || field(s.m, ram_obj_pos_Y_lo, s.x) < s.m.ram[ram_00CA_spawning_pos_Y_lo]) return false;
    op_delete(s);
    return true;
}

void op_sink_in_water(Step s) { sink_in_water(s); }   // A0

// 09: appear at one of 8 places relative to the player (tbl_89DD_pos_X_lo;
// 8 a set: by quest, and the block's first room or not), not animating.
// (The carry into the sums is 0: the opcode's top bit.)
void op_appear_near_player(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    set_flags(m, x, con_obj_flag_20);
    uint8_t place = uint8_t((m.ram[ram_frm_cnt] + field(m, ram_obj_pos_X_lo, x)) & 0x07);
    uint8_t set = uint8_t((m.ram[ram_blk_id_lo] ? 1 : 0) + m.ram[ram_quest]);
    uint8_t k = uint8_t(m.read(uint16_t(lbl::tbl_89F5_offset + set)) + place);
    field(m, ram_obj_pos_X_lo, x) = uint8_t(m.read(uint16_t(lbl::tbl_89DD_pos_X_lo + k)) + m.ram[ram_plr_pos_X_lo]);
    if (field(m, ram_obj_ai_script, x) != 0x14) set_flags(m, x, con_obj_flag_10);
}

// --- Jumping and landing (bank $96 $84C8-$8702) -----------------------------------------

// A jump (ram_obj_config: its gravity): bra_8505 is the short hop.
void hop(Machine& m, uint8_t x) {
    field(m, ram_obj_config, x) = 0x24;
    set_speed_y(m, x, 0xFF00);
    set_speed_forward(m, x, 0x0200);
}

// The jump towards the player (when near and facing him; else a hop).
bool facing_each_other(Machine& m, uint8_t x) { return m.ram[ram_plr_facing] != field(m, ram_obj_facing, x); }

// 21: towards the player (turned away after 5 jumps, ram_061D): a high
// jump when he is within 80 pixels and they face each other.
void op_jump_at_player(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    op_face_player_across_screens(s);   // sub_8240
    if (field(m, ram_061D_obj, x) >= 5) field(m, ram_obj_facing, x) ^= 1;
    set_flags(m, x, con_obj_flag_40);
    if (distance_x(m, x) >= 0x50 || !facing_each_other(m, x)) {
        hop(m, x);
        return;
    }
    field(m, ram_061D_obj, x)++;
    field(m, ram_obj_config, x) = 0x1C;
    set_speed_y(m, x, 0xFCC0);
    set_speed_forward(m, x, 0x0100);
}

// 0F: the same, within 64 pixels: a lower, longer jump (counted in
// ram_obj_0634).
void op_leap_at_player(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    face_player(m, x);
    set_flags(m, x, con_obj_flag_40);
    if (distance_x(m, x) >= 0x40 || !facing_each_other(m, x)) {
        hop(m, x);
        return;
    }
    field(m, ram_obj_0634, x)++;
    field(m, ram_obj_config, x) = 0x12;
    set_speed_y(m, x, 0xFE00);
    set_speed_forward(m, x, 0x0120);
}

// 10: in the air (gravity ram_obj_config): bounces off ceilings (probe
// 04) and walls (02); lands on probe 03 (Y on the block grid + 8; object
// $53 thuds).
void op_jump(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    add_speed_y(m, x, field(m, ram_obj_config, x));
    if (probe(m, x, 0x04) != 0) {   // bra_85B2
        if (field(m, ram_obj_spd_Y_lo, x) & 0x80) {
            uint16_t v = uint16_t(-(field(m, ram_obj_spd_Y_lo, x) << 8 | field(m, ram_obj_spd_Y_fr, x)));
            set_speed_y(m, x, v);   // sub_805D_invert_spd_Y
        }
        return;
    }
    if (probe(m, x, 0x02) != 0) {
        turn_around(m, x);
        return;
    }
    if (field(m, ram_obj_spd_Y_lo, x) & 0x80) return;
    if (probe(m, x, 0x03) == 0) return;
    if (field(m, ram_obj_id, x) == 0x53) play_sound(m, con_sfx_0D);
    clear_speed(m, x);
    next(m, x);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t((field(m, ram_obj_pos_Y_lo, x) & 0xF0) | 0x08);
}

// 44: the same, but falling off the bottom (Y $F8 up) goes to step arg1,
// hidden and still.
void op_jump_or_fall_out(Step s) {
    if (field(s.m, ram_obj_pos_Y_lo, s.x) < 0xF8) {
        op_jump(s);
        return;
    }
    field(s.m, ram_obj_anim_id, s.x) = 0;
    field(s.m, ram_obj_ai_subscript, s.x) = s.arg(1);
    clear_speed(s.m, s.x);
}

// loc_860C: landed: two steps on, sprite $14, still.
void land_two_steps_on(Machine& m, uint8_t x) {
    next(m, x);
    field(m, ram_obj_anim_id, x) = 0x14;
    clear_flags(m, x, con_obj_flag_40);
    clear_speed(m, x);
}

// loc_85FE: on a solid block: feet on its grid + 8, three steps on.
void land_on_block(Machine& m, uint8_t x) {
    field(m, ram_obj_pos_Y_lo, x) = uint8_t((field(m, ram_obj_pos_Y_lo, x) & 0xF0) + 0x08);
    next(m, x);
    land_two_steps_on(m, x);
}

// 8A: falling (sprite $16) onto probe 08: through a sinking block (kind 1)
// on to the next step; a solid one lands at step $14 (ram_061D 2).
void op_fall_and_land(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    add_speed_y(m, x, field(m, ram_obj_config, x));
    if (field(m, ram_obj_spd_Y_lo, x) & 0x80) return;
    field(m, ram_obj_anim_id, x) = 0x16;
    uint8_t kind = probe(m, x, 0x08);
    if (kind == 0) return;
    if (kind == 1) {
        next(m, x);
        return;
    }
    field(m, ram_061D_obj, x) = 2;
    field(m, ram_obj_ai_subscript, x) = 0x14;
    land_on_block(m, x);
}

// 5C: falling onto probe 08: a sinking block (kind 1) lands 16 lower.
void op_fall_and_land_5C(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    add_speed_y(m, x, field(m, ram_obj_config, x));
    if (field(m, ram_obj_spd_Y_lo, x) & 0x80) return;
    uint8_t kind = probe(m, x, 0x08);
    if (kind == 0) return;
    if (kind != 1) {
        land_on_block(m, x);
        return;
    }
    field(m, ram_obj_pos_Y_lo, x) = uint8_t((field(m, ram_obj_pos_Y_lo, x) & 0xF0) + 0x10);   // bra_861A
    land_two_steps_on(m, x);
}

// Bobbing: loc_86AC sets the bob's speed and length from its pattern
// (tbl_8692 / tbl_8698 / tbl_869E by ram_obj_0634).
void bob_pattern(Machine& m, uint8_t x) {
    uint8_t k = field(m, ram_obj_0634, x);
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_8692_spd_Y_lo + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_8698_spd_Y_fr + k));
    field(m, ram_061D_obj, x) = m.read(uint16_t(lbl::tbl_869E + k));
}

void op_bob_start(Step s) {   // 73: around the current height
    next(s.m, s.x);
    field(s.m, ram_obj_0634, s.x) = 0;
    field(s.m, ram_obj_config, s.x) = field(s.m, ram_obj_pos_Y_lo, s.x);
    bob_pattern(s.m, s.x);
}

void op_bob_pattern(Step s) {   // 74: the next pattern each time one ends
    if (--field(s.m, ram_061D_obj, s.x) != 0) {
        op_bob(s);
        return;
    }
    field(s.m, ram_obj_0634, s.x)++;
    bob_pattern(s.m, s.x);
}

void op_bob_for(Step s) {   // 59: bob for ram_061D frames
    if (--field(s.m, ram_061D_obj, s.x) != 0) {
        op_bob(s);
        return;
    }
    next(s.m, s.x);
}

// 11: rise (speed tbl_8682 / tbl_868A by arg1) towards a height arg2 below
// (ram_obj_config).
void op_rise(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    uint8_t k = s.arg(1);
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_8682_spd_Y_lo + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_868A_spd_Y_fr + k));
    field(m, ram_obj_config, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + s.arg(2));
}

void op_rise_for(Step s) {   // 58: ... bobbing arg3 frames (then 59)
    field(s.m, ram_061D_obj, s.x) = s.arg(3);
    op_rise(s);
}

void op_rise_and_bob(Step s) {   // 9C: 11, then 9D in the same frame
    field(s.m, ram_061D_obj, s.x) = 1;
    op_rise(s);
    op_bob_9D(s);
}

// --- Walkers and hoppers (bank $96 $91AB-$9438) -----------------------------------------

// sub_93B0 / sub_93BA: a probe ahead of the motion, 8 or 24 pixels.
uint8_t ahead(Machine& m, uint8_t x, uint8_t near) {
    bool left = field(m, ram_obj_spd_X_lo, x) & 0x80;
    return left ? uint8_t(-near) : near;
}

// bra_92C3: friction: the speed creeps towards 0 by 4/256.
void friction(Machine& m, uint8_t x) {
    int16_t v = int16_t(field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x));
    set_speed_x(m, x, uint16_t(v >= 0 ? v - 4 : v + 4));
}

// 66: walk, turning at edges (probe 05) and walls (00); every 64 frames
// towards the player; with sprite $2C at 16 frames, and something ahead
// (probe 0B), it drops a piece (object $47, script $5F) in front.
void op_walk_and_drop(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (probe(m, x, 0x05) == 0 || probe(m, x, 0x00) != 0) {
        turn_around(m, x);
        return;
    }
    if (--field(m, ram_obj_config, x) == 0) {
        field(m, ram_obj_config, x) = 0x40;
        face_player(m, x);
        bool moving_left = field(m, ram_obj_spd_X_lo, x) & 0x80;
        if (field(m, ram_obj_facing, x) ? !moving_left : moving_left) invert_speed_x(m, x);
    }
    if (field(m, ram_obj_anim_id, x) != 0x2C || field(m, ram_obj_anim_timer, x) != 0x10) return;
    if (probe(m, x, 0x0B) == 0) return;
    uint8_t f = field(m, ram_obj_facing, x);
    m.ram[ram_0001_t013_pos_Y_lo] = uint8_t(field(m, ram_obj_pos_Y_lo, x) + 7);
    uint8_t flags = uint8_t((field(m, ram_obj_flags, x) & ~(con_obj_flag_01 | con_obj_flag_04 | con_obj_flag_40)) | con_obj_flag_20);
    m.ram[ram_0009_t004_some_obj_flags] = flags;
    unsigned px = m.read(uint16_t(lbl::tbl_9250_pos_X_lo + f)) + field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_0000_t058_pos_X_lo] = uint8_t(px);
    // The piece's screen (con_obj_flag_01) from the X's carry.
    uint8_t page = uint8_t(((field(m, ram_obj_flags, x) & con_obj_flag_01) + m.read(uint16_t(lbl::tbl_9252 + f)) + (px >> 8)) & 0x01);
    m.ram[ram_000A_t01C_total_obj_flags] = uint8_t(page | flags);
    uint8_t i = free_slot(m, 0x09, 0x0C);
    if (!i) return;
    field(m, ram_obj_pos_X_lo, i) = m.ram[ram_0000_t058_pos_X_lo];
    field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_0001_t013_pos_Y_lo];
    field(m, ram_obj_flags, i) = m.ram[ram_000A_t01C_total_obj_flags];
    field(m, ram_obj_ai_subscript, i) = 0;
    field(m, ram_obj_id, i) = 0x47;
    field(m, ram_obj_ai_script, i) = 0x5F;
    enemy_damage(m, i);
    clear_speed(m, i);
}

// bra_92DB: a hop over (1 pixel across, 2 up), not animating.
void hop_over(Machine& m, uint8_t x) {
    next(m, x);
    field(m, ram_obj_spd_X_lo, x) = (field(m, ram_obj_spd_X_lo, x) & 0x80) ? 0xFF : 0x01;
    field(m, ram_obj_spd_Y_lo, x) = 0xFE;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
    set_flags(m, x, con_obj_flag_20);
}

// 3B: slide (friction) for ram_061D frames, turning at walls and
// crumbling blocks; off a ledge (behind: $FB / $05) it falls.
void op_slide(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (block_at_object(m, x, field(m, ram_obj_facing, x) ? 0x05 : 0xFB, 0x10) == 0) {   // bra_9254
        start_falling(m, x);
        next(m, x);
        return;
    }
    uint8_t dx = ahead(m, x, 0x08);
    uint8_t kind = block_at_object(m, x, dx, 0x10);
    if (kind == 0 || kind == 4 || block_at_object(m, x, dx, 0x08) != 0) {
        invert_speed_x(m, x);   // bra_92D6
        return;
    }
    if (--field(m, ram_061D_obj, x) != 0) {
        friction(m, x);
        return;
    }
    clear_speed(m, x);
    field(m, ram_obj_ai_subscript, x) += 3;
}

// 34: slide; a gap ahead hops over it; a step up (24 pixels ahead) too, a
// wall turns; after ram_061D frames, step 4.
void op_slide_and_hop(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (block_at_object(m, x, ahead(m, x, 0x08), 0x10) == 0) {
        hop_over(m, x);
        return;
    }
    uint8_t far = ahead(m, x, 0x18);
    if (block_at_object(m, x, far, 0x08) != 0) {
        if (block_at_object(m, x, far, 0xF8) != 0)
            invert_speed_x(m, x);
        else
            hop_over(m, x);
        return;
    }
    if (--field(m, ram_061D_obj, x) == 0) {   // bra_92BC
        field(m, ram_obj_ai_subscript, x) = 4;
        return;
    }
    friction(m, x);
}

// 33: falling (gravity $14, at most 2 pixels): landing on probe 06 goes
// on, still; over a gap it drops down at 1.5 to step arg1.
void op_fall_or_drop(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    field(m, ram_obj_config, x) = s.arg(1);
    add_speed_y(m, x, 0x14);
    uint8_t lo = field(m, ram_obj_spd_Y_lo, x);
    if (!(lo & 0x80) && lo >= 2) set_speed_y(m, x, 0x0200);
    if (block_at_object(m, x, ahead(m, x, 0x08), 0x10) == 0) return;
    if (probe(m, x, 0x06) == 0) {   // bra_9342
        clear_speed(m, x);
        set_speed_y(m, x, 0x0180);
        field(m, ram_obj_ai_subscript, x) = field(m, ram_obj_config, x);
        return;
    }
    clear_speed(m, x);
    next(m, x);
    clear_flags(m, x, con_obj_flag_20);
    field(m, ram_obj_pos_Y_lo, x) &= 0xF0;
}

// 35: a 40-frame dash (tbl_9398 / tbl_939C): away from the player when
// within 64 pixels, else towards; objects a screen away the other way.
void op_dash(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    set_flags(m, x, con_obj_flag_40);
    clear_speed(m, x);
    field(m, ram_061D_obj, x) = 0x28;
    face_player(m, x);
    bool near = distance_x(m, x) < 0x40;
    if (across(m, x)) {
        field(m, ram_obj_facing, x) ^= 1;
        near = !near;
    }
    bool player_right = player_right_of(m, x);
    uint8_t k = near ? (player_right ? 0 : 1) : (player_right ? 1 : 0);   // sub_9127 / sub_9134
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_9398_spd_X_lo + k));
    field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_939C_spd_X_fr + k));
}

// 36: the player within arg1 across goes on; else step arg2.
void op_player_near_or_goto(Step s) {
    if (distance_x(s.m, s.x) < s.arg(1))
        next(s.m, s.x);
    else
        field(s.m, ram_obj_ai_subscript, s.x) = s.arg(2);
}

// 7E: blinking set up: a random length (tbl_93FB) from its position and
// ram_random. (The carries: 0 into X+Y, the one shifted out into the next.)
void op_blink_start(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    field(m, ram_obj_config, x) = 0x0F;
    field(m, ram_061D_obj, x) = 0;
    uint8_t sum = uint8_t(field(m, ram_obj_pos_X_lo, x) + field(m, ram_obj_pos_Y_lo, x));
    uint8_t k = uint8_t(((sum >> 3) + m.ram[ram_random] + ((sum >> 2) & 1)) & 0x07);
    field(m, ram_obj_0634, x) = m.read(uint16_t(lbl::tbl_93FB + k));
}

// 7D: blink (con_obj_flag_08 on and off, tbl_9439 frames each) for
// ram_obj_0634 frames, then visible; not while a screen away.
void op_blink(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (field(m, ram_obj_flags, x) & con_obj_flag_01) return;
    if (--field(m, ram_obj_config, x) == 0) {
        field(m, ram_061D_obj, x) ^= 1;
        field(m, ram_obj_config, x) = m.read(uint16_t(lbl::tbl_9439 + field(m, ram_061D_obj, x)));
        field(m, ram_obj_flags, x) ^= con_obj_flag_08;
    }
    if (field(m, ram_obj_0634, x) != 0 && --field(m, ram_obj_0634, x) != 0) return;
    clear_flags(m, x, con_obj_flag_08);
    next(m, x);
}

// 5E: in the air for ram_obj_config frames or until on something (probe
// 03): stop, on.
void op_land_or_time_out(Step s) {
    if (--field(s.m, ram_obj_config, s.x) != 0 && probe(s.m, s.x, 0x03) == 0) return;
    op_next_stop(s);
}

// 5B: with the player close (24 up or down, 48 across): step $17. Else a
// hop forward (the bigger one, arg1, outside the first part of a level);
// after ram_061D hops step $29. The next step is skipped unless the
// object stands on a kind-1 block (probe 08).
void op_hop_forward(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (distance_y(m, x) < 0x18 && distance_x(m, x) < 0x30) {
        field(m, ram_obj_ai_subscript, x) = 0x17;
        return;
    }
    uint8_t k = m.ram[ram_blk_id_fr] ? s.arg(1) : 0;
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_9921_spd_Y_lo + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_9923_spd_Y_fr + k));
    field(m, ram_obj_config, x) = m.read(uint16_t(lbl::tbl_9925 + k));
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_9927_spd_X_lo + k));
    field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_9929_spd_X_fr + k));
    if (--field(m, ram_061D_obj, x) == 0) field(m, ram_obj_ai_subscript, x) = 0x29;
    if (probe(m, x, 0x08) != 0x01) next(m, x);
    next(m, x);
    set_flags(m, x, con_obj_flag_40);
    if (field(m, ram_obj_facing, x)) invert_speed_x(m, x);
}

// sub_9A0E (script $71): the player just ahead (8 up or down, 32 across,
// faced): stop, step 5.
bool spot_player(Machine& m, uint8_t x) {
    if (distance_y(m, x) >= 0x08 || distance_x(m, x) >= 0x20) return false;
    int ox = wide::margin(m) != 0 ? wide::object_x(m, x) : field(m, ram_obj_pos_X_lo, x);
    uint8_t towards = ox < m.ram[ram_plr_pos_X_lo] ? 0 : 1;
    if (towards != field(m, ram_obj_facing, x)) return false;
    clear_speed(m, x);
    field(m, ram_obj_ai_subscript, x) = 0x05;
    return true;
}

// 6B: patrol: off a ledge (probe 06) it falls; else on the grid, turning at
// edges (08), walls (0C), the screen's sides and after ram_obj_config
// frames: then a new random length (tbl_9A0A by frame and the player's X,
// plus the carry from inverting the speed: set when it was 0).
void op_patrol(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (probe(m, x, 0x06) == 0) {
        start_falling(m, x);
        next(m, x);
        return;
    }
    snap_to_block(m, x);
    bool turn = probe(m, x, 0x08) == 0 || probe(m, x, 0x0C) != 0;
    if (!turn) {
        if (field(m, ram_obj_ai_script, x) == 0x71 && spot_player(m, x)) return;
        uint8_t px = field(m, ram_obj_pos_X_lo, x);
        turn = --field(m, ram_obj_config, x) == 0 || (field(m, ram_obj_facing, x) ? px < 0x0C : px >= 0xF4);
        if (!turn) return;
    }
    field(m, ram_obj_facing, x) ^= 1;   // bra_99EE
    unsigned carry = speed_x(m, x) == 0;
    invert_speed_x(m, x);
    uint8_t k = uint8_t((m.ram[ram_frm_cnt] + m.ram[ram_plr_pos_X_lo] + carry) & 0x03);
    field(m, ram_obj_config, x) = m.read(uint16_t(lbl::tbl_9A0A + k));
}

// --- Wall crawlers (bank $96 $9E8D-$9FC8) ---------------------------------------------

// loc_9EA5: the speed for the side it clings to (ram_obj_0634) and its turn
// (ram_061D): 4 sets of 4 directions.
void crawl_speed(Machine& m, uint8_t x) {
    uint8_t k = uint8_t(m.read(uint16_t(lbl::tbl_9F09 + field(m, ram_obj_0634, x))) + field(m, ram_061D_obj, x));
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_9EC9_spd_X_lo + k));
    field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_9ED9_spd_X_fr + k));
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_9EE9_spd_Y_lo + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_9EF9_spd_Y_fr + k));
}

// 84: clinging starts: the direction, turn and side from the side set up
// in ram_obj_0634 (tbl_9F0D / tbl_9F15 / tbl_9F1D), moving.
void op_crawl_start(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x, k = field(m, ram_obj_0634, x);
    field(m, ram_obj_config, x) = m.read(uint16_t(lbl::tbl_9F0D + k));
    field(m, ram_061D_obj, x) = m.read(uint16_t(lbl::tbl_9F15 + k));
    field(m, ram_obj_0634, x) = m.read(uint16_t(lbl::tbl_9F1D + k));
    op_next_move(s);
    crawl_speed(m, x);
}

// sub_9F8E: the probe for the turn (ram_061D) and the direction
// (ram_obj_config: 8 more for the other way); the next one round, +4.
uint8_t crawl_probe(Machine& m, uint8_t x, unsigned& carry) {
    unsigned sum = field(m, ram_061D_obj, x) + m.read(uint16_t(lbl::tbl_9F99 + field(m, ram_obj_config, x)));
    carry = sum >> 8;
    return uint8_t(sum);
}

uint8_t crawl_probe_ahead(Machine& m, uint8_t x) {
    unsigned carry;
    uint8_t k = crawl_probe(m, x, carry);
    return uint8_t(k + 4 + carry);
}

// sub_9F9B: the block at probe k.
uint8_t crawl_block(Machine& m, uint8_t x, uint8_t k) {
    uint8_t dy = m.read(uint16_t(lbl::tbl_9FB9_pos_Y_lo + k));
    m.ram[ram_0000_t0D3_pos_Y_lo] = dy;
    return block_at_object(m, x, m.read(uint16_t(lbl::tbl_9FA9_pos_X_lo + k)), dy);
}

// loc_9F84: the turn for probe k.
void crawl_turn(Machine& m, uint8_t x, uint8_t k) {
    field(m, ram_061D_obj, x) = m.read(uint16_t(lbl::tbl_9F49 + k));
    crawl_speed(m, x);
}

// 85: around an outside corner (nothing at the probe): turn, on; else
// along the wall, or with nothing ahead either, it lets go (hp $7F).
void op_crawl(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    unsigned carry;
    uint8_t k = crawl_probe(m, x, carry);
    if (crawl_block(m, x, k) == 0) {
        next(m, x);
        crawl_turn(m, x, crawl_probe(m, x, carry));
        return;
    }
    if (crawl_block(m, x, crawl_probe_ahead(m, x)) == 0) {
        field(m, ram_obj_hp, x) = 0x7F;
        return;
    }
    crawl_turn(m, x, crawl_probe_ahead(m, x));
}

// 86: back to 85 once on a wall again (turning at an inside corner).
void op_crawl_corner(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    unsigned carry;
    if (crawl_block(m, x, crawl_probe(m, x, carry)) == 0) {
        if (crawl_block(m, x, crawl_probe_ahead(m, x)) == 0) {
            field(m, ram_obj_hp, x) = 0x7F;
            return;
        }
        crawl_turn(m, x, crawl_probe_ahead(m, x));
    }
    field(m, ram_obj_ai_subscript, x)--;
}

// --- Odds and ends ------------------------------------------------------------------

// loc_8164: on, still.
void next_still(Machine& m, uint8_t x) {
    next(m, x);
    clear_speed(m, x);
}

// 6D: falling (16/256) until on something (probe 06): on the grid, still, on.
void op_fall_to_ground(Step s) {
    add_speed_y(s.m, s.x, 0x10);
    if (probe(s.m, s.x, 0x06) == 0) return;
    snap_to_block(s.m, s.x);
    next_still(s.m, s.x);
}

// A1 (unused): falling until probe 0E finds something: on an 8-pixel row,
// still, on.
void op_fall_to_row(Step s) {
    add_speed_y(s.m, s.x, 0x10);
    if (probe(s.m, s.x, 0x0E) == 0) return;
    field(s.m, ram_obj_pos_Y_lo, s.x) &= 0xF8;
    next_still(s.m, s.x);
}

// 9E (unused): falling, not animating; at the bottom a splash sound, on.
void op_fall_into_bottom(Step s) {
    set_flags(s.m, s.x, con_obj_flag_20);
    add_speed_y(s.m, s.x, 0x10);
    if (field(s.m, ram_obj_pos_Y_lo, s.x) < 0xF8) return;
    play_sound(s.m, con_sfx_water_splash_2);
    next(s.m, s.x);
}

// 7C: a loop: back (or on) by arg1 steps until ram_obj_0634 counts down.
void op_repeat_0634(Step s) {
    if (--field(s.m, ram_obj_0634, s.x) == 0)
        next(s.m, s.x);
    else
        field(s.m, ram_obj_ai_subscript, s.x) += s.arg(1);
}

// --- Carriers (bank $96 $8FF1-$90FE) ---------------------------------------------------
// An enemy walking to and fro with a part (ram_obj_0634: bit 7 carrying, the
// low nibble its slot; bits 4-5 a count of turns to skip).

// sub_90C2: a part close to it (within 4 across) is picked up: gone; a
// part that is gone is let go.
void pick_up_part(Machine& m, uint8_t x) {
    uint8_t& state = field(m, ram_obj_0634, x);
    if (!(state & 0x80)) return;
    uint8_t part = state & 0x0F;
    m.ram[ram_0000_t05E] = part;
    if (field(m, ram_obj_id, part) == 0) {
        state &= 0x7F;   // sub_90F6
        return;
    }
    m.ram[ram_0010_t013_distance_X] = field(m, ram_obj_pos_X_lo, part);
    if (distance(field(m, ram_obj_pos_X_lo, x), m.ram[ram_0010_t013_distance_X]) >= 0x04) return;   // sub_80CB
    state &= 0x7F;
    field(m, ram_obj_anim_id, part) = 0;
    field(m, ram_obj_id, part) = 0;
}

// sub_907C: on screen and with a free slot (01-0C), it stops to put
// something down: not animating, a sprite by frame and X (plus the carry
// the original adds in: `carry`, kept by the slot search when slot 1 is
// free, else 0), on, one turn to skip.
void stop_to_put_down(Machine& m, uint8_t x, bool carry) {
    if (field(m, ram_obj_flags, x) & (con_obj_flag_01 | con_obj_flag_not_visible)) return;
    uint8_t i = free_slot(m, 0x01, 0x0C);
    if (!i) return;
    if (i != 1) carry = false;
    set_flags(m, x, con_obj_flag_20);
    clear_flags(m, x, con_obj_flag_40);
    uint8_t k = uint8_t((m.ram[ram_frm_cnt] + field(m, ram_obj_pos_X_lo, x) + carry) & 0x01);
    field(m, ram_obj_anim_id, x) = m.read(uint16_t(lbl::tbl_90AA + k));
    next(m, x);
    field(m, ram_obj_0634, x) |= 0x10;
}

// bra_903C: a new walk ($21 frames): a turn skipped, or the stop above
// (not while carrying); then facing the player (other way a screen
// away), towards it within 96 pixels across, else away (tbl_9398 2-3).
void new_walk(Machine& m, uint8_t x, bool carry) {
    uint8_t& state = field(m, ram_obj_0634, x);
    if (!(state & 0x80)) {
        if (state & 0x30) {
            m.ram[ram_0000_t05D] = uint8_t((((state & 0x30) >> 4) - 1) << 4);
            state = uint8_t((state & 0xCF) | m.ram[ram_0000_t05D]);
        } else {
            stop_to_put_down(m, x, carry);
        }
    }
    field(m, ram_061D_obj, x) = 0x21;
    face_player(m, x);   // sub_8243
    if (across(m, x)) field(m, ram_obj_facing, x) ^= 1;
    bool player_right = player_right_of(m, x);
    uint8_t k = distance_x(m, x) < 0x60 ? (player_right ? 0 : 1) : (player_right ? 1 : 0);   // sub_9127 / sub_9134
    if (across(m, x)) k ^= 1;
    k = uint8_t(k + 2);
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_9398_spd_X_lo + k));   // loc_938B
    field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_939C_spd_X_fr + k));
}

// 28: walking starts (91), damage type +3, animation (type 08, set $0D).
void op_carrier_start(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    op_face_player_across_screens(s);
    set_flags(m, x, con_obj_flag_40);
    field(m, ram_obj_0658_damage_type, x) |= 0x03;
    animation(m, x, con_obj_type_08, 0x0D);
    new_walk(m, x, m.cpu.c);   // the carry the animation handler leaves
}

// 29: walk, picking up parts, turning at walls, crumbling blocks and steps
// (probes ahead 16 / 8 / -8 down); after ram_061D frames a new walk.
void op_carrier_walk(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    pick_up_part(m, x);
    uint8_t dx = ahead(m, x, 0x08);
    uint8_t kind = block_at_object(m, x, dx, 0x10);
    if (kind == 0 || kind == 4 || block_at_object(m, x, dx, 0x08) != 0 || block_at_object(m, x, dx, 0xF8) != 0) {
        invert_speed_x(m, x);
        return;
    }
    if (--field(m, ram_061D_obj, x) != 0) return;
    new_walk(m, x, m.cpu.c);   // the carry the last lookup leaves
}

void add_ground_ops(Op* table) {
    table[0x09] = op_appear_near_player;
    table[0x0F] = op_leap_at_player;
    table[0x10] = op_jump;
    table[0x11] = op_rise;
    table[0x12] = op_bob;
    table[0x1C] = op_walk_or_fall;
    table[0x1D] = op_fall_to;
    table[0x21] = op_jump_at_player;
    table[0x28] = op_carrier_start;
    table[0x29] = op_carrier_walk;
    table[0x2F] = op_walk;
    table[0x31] = op_fall_away;
    table[0x32] = op_fall_away;
    table[0x33] = op_fall_or_drop;
    table[0x34] = op_slide_and_hop;
    table[0x35] = op_dash;
    table[0x36] = op_player_near_or_goto;
    table[0x3B] = op_slide;
    table[0x44] = op_jump_or_fall_out;
    table[0x58] = op_rise_for;
    table[0x59] = op_bob_for;
    table[0x5B] = op_hop_forward;
    table[0x5C] = op_fall_and_land_5C;
    table[0x5E] = op_land_or_time_out;
    table[0x66] = op_walk_and_drop;
    table[0x6B] = op_patrol;
    table[0x6D] = op_fall_to_ground;
    table[0x73] = op_bob_start;
    table[0x74] = op_bob_pattern;
    table[0x7C] = op_repeat_0634;
    table[0x7D] = op_blink;
    table[0x7E] = op_blink_start;
    table[0x84] = op_crawl_start;
    table[0x85] = op_crawl;
    table[0x86] = op_crawl_corner;
    table[0x8A] = op_fall_and_land;
    table[0x9C] = op_rise_and_bob;
    table[0x9D] = op_bob_9D;
    table[0x9E] = op_fall_into_bottom;
    table[0xA0] = op_sink_in_water;
    table[0xA1] = op_fall_to_row;
}

}  // namespace game::objects::ai
