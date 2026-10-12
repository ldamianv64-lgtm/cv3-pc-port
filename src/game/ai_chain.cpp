// The chain: links in slots 1-8 unrolled from a body, hanging off each
// other at bending angles, the head (slot 8) spitting fireballs.
//
// The script interpreter and the opcode list: ai_script.cpp.
#include "game/ai_internal.h"

namespace game::objects::ai {

// --- Unrolling (bank $96 $9A3F-$9B73) --------------------------------------------------

// Each link's ram_obj_0634 holds two timers: the low nibble for bending
// (ram_obj_config, its angle of 32, towards ram_061D), the high one for
// taking the next link's angle (the last link: a pattern, tbl_9D3F).
void reload_bend_timer(Machine& m, uint8_t i) {   // sub_9B3C
    uint8_t& timers = field(m, ram_obj_0634, i);
    m.ram[ram_0001_t011] = timers & 0xF0;
    timers = uint8_t(m.read(uint16_t(lbl::tbl_9B60 + i)) | m.ram[ram_0001_t011]);
}

void reload_follow_timer(Machine& m, uint8_t i) {   // sub_9B4E
    uint8_t& timers = field(m, ram_obj_0634, i);
    m.ram[ram_0001_t010] = timers & 0x0F;
    timers = uint8_t(m.read(uint16_t(lbl::tbl_9B69 + i)) | m.ram[ram_0001_t010]);
}

// 77: a chain (slots 1-8, by ram_07ED: 0 right, 1 left) starts unrolling
// from the object; not while a screen away.
void op_chain_start(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (field(m, ram_obj_flags, x) & con_obj_flag_01) return;
    m.ram[ram_07ED] = field(m, ram_obj_0634, x);
    field(m, ram_061D_obj, x) = 0x02;
    op_next_move(s);
    clear_speed(m, x);
    m.ram[ram_07EE] = 0x30;
    m.ram[ram_07EF] = 0x00;
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_9A70_spd_X_lo + m.ram[ram_07ED]));
    field(m, ram_obj_config, x) = 0x09;
}

// 76: every 9 frames a link (object $59, script $2D) into slot ram_061D,
// 8 pixels further; with slots 2-7 out, the links get their timers and
// start (step 2).
void op_chain_unroll(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (--field(m, ram_obj_config, x) != 0) return;
    uint8_t side = m.ram[ram_07ED];
    if (field(m, ram_061D_obj, x) == 0x08) {   // bra_9B02
        next(m, x);
        clear_speed(m, x);
        m.ram[ram_07EC] = 0;
        clear_flags(m, x, con_obj_flag_40);
        m.ram[ram_0007_t00A] = m.read(uint16_t(lbl::tbl_9A76_obj_config + side));
        for (uint8_t i = 1; i < 9; i++) {
            field(m, ram_obj_config, i) = m.ram[ram_0007_t00A];
            field(m, ram_061D_obj, i) = m.ram[ram_0007_t00A];
            reload_bend_timer(m, i);
            reload_follow_timer(m, i);
        }
        for (uint8_t i = 1; i < 8; i++) field(m, ram_obj_ai_subscript, i) = 0x02;
        return;
    }
    m.ram[ram_0000_t0D9_obj_facing] = m.read(uint16_t(lbl::tbl_9A74_facing + side));
    m.ram[ram_0009_t020] = m.read(uint16_t(lbl::tbl_9B72 + side));
    uint8_t i = field(m, ram_061D_obj, x);
    unsigned px = field(m, ram_obj_pos_X_lo, x) + m.read(uint16_t(lbl::tbl_9A72 + side));
    field(m, ram_obj_pos_X_lo, i) = uint8_t(px);
    uint8_t flags = field(m, ram_obj_flags, x);
    m.ram[ram_0008_t033] = uint8_t(flags & ~(con_obj_flag_01 | con_obj_flag_40));
    field(m, ram_obj_flags, i) = uint8_t((((flags & con_obj_flag_01) + m.ram[ram_0009_t020] + (px >> 8)) & 0x01) | m.ram[ram_0008_t033]);
    field(m, ram_obj_facing, i) = m.ram[ram_0000_t0D9_obj_facing];
    field(m, ram_obj_pos_Y_lo, i) = field(m, ram_obj_pos_Y_lo, x);
    field(m, ram_obj_type, i) = con_obj_type_12;
    field(m, ram_obj_ai_script, i) = 0x2D;
    field(m, ram_obj_id, i) = 0x59;
    field(m, ram_obj_spr_A, i) = 0;
    clear_speed(m, i);
    field(m, ram_obj_ai_subscript, i) = 0;
    field(m, ram_obj_hp, i) = 0x20;
    field(m, ram_obj_0658_damage_type, i) = 0x20;
    m.ram[ram_0011_t01A] = i;
    field(m, ram_obj_anim_id, i) = sprite_bank(m, x, 2) == con__chr_bank + 0x14 ? 0x50 : 0x42;
    field(m, ram_061D_obj, x)++;
    field(m, ram_obj_config, x) = 0x09;
}

// --- Moving (bank $96 $9B74-$9E8C) ----------------------------------------------------

// sub_9BD3: the angle a step (of 32) towards ram_061D, the short way.
void bend(Machine& m, uint8_t i) {
    uint8_t& angle = field(m, ram_obj_config, i);
    uint8_t d = uint8_t(field(m, ram_061D_obj, i) - angle);
    if (d == 0) return;
    angle = uint8_t(((d & 0x10) ? angle - 1 : angle + 1) & 0x1F);
}

// sub_9D10: the angle to bend to: the next link's, or for the head the
// next in its pattern (tbl_9D3F from tbl_9D7D by side, $FF: again).
void follow(Machine& m, uint8_t i) {
    if (i != 8) {
        field(m, ram_061D_obj, i) = field(m, ram_obj_config, uint8_t(i + 1));
        return;
    }
    for (;;) {
        uint8_t k = uint8_t(m.read(uint16_t(lbl::tbl_9D7D_offset + m.ram[ram_07ED])) + m.ram[ram_07EC]);
        uint8_t angle = m.read(uint16_t(lbl::tbl_9D3F + k));
        if (angle != 0xFF) {
            field(m, ram_061D_obj, i) = angle;
            m.ram[ram_07EC]++;
            return;
        }
        m.ram[ram_07EC] = 0;
    }
}

// sub_9B83: both timers of every link count down (from 0 they wrap to
// $F, keeping the original's OR into the other nibble).
void chain_timers(Machine& m) {
    for (uint8_t i = 1; i < 9; i++) {
        uint8_t& timers = field(m, ram_obj_0634, i);
        uint8_t t = uint8_t((timers & 0x0F) - 1);
        if (t == 0) {
            reload_bend_timer(m, i);
            bend(m, i);
        } else {
            m.ram[ram_0001_t00F] = t;
            timers = uint8_t((timers & 0xF0) | t);
        }
        t = uint8_t((timers >> 4) - 1);
        if (t == 0) {
            reload_follow_timer(m, i);
            follow(m, i);
        } else {
            m.ram[ram_0001_t00E] = uint8_t(t << 4);
            timers = uint8_t((timers & 0x0F) | m.ram[ram_0001_t00E]);
        }
    }
}

// sub_9D8B: link j at dx across from $04 (link j-1's X), a screen over by
// the carry; hidden while a screen away. $00: the flags to keep.
void place_link(Machine& m, uint8_t j, uint8_t dx) {
    unsigned px = dx + m.ram[ram_0004_t008_pos_X_lo];
    field(m, ram_obj_pos_X_lo, j) = uint8_t(px);
    m.ram[ram_0001_t00D_add_obj_flag] = (dx & 0x80) ? 0xFF : 0x00;
    uint8_t page = uint8_t(((field(m, ram_obj_flags, uint8_t(j - 1)) & con_obj_flag_01) + m.ram[ram_0001_t00D_add_obj_flag] + (px >> 8)) & 0x01);
    uint8_t& flags = field(m, ram_obj_flags, j);
    flags = uint8_t(page | m.ram[ram_0000_t030_some_obj_flags]);
    if (flags & con_obj_flag_01)
        flags |= con_obj_flag_not_visible;
    else
        flags &= uint8_t(~con_obj_flag_not_visible);
}

// sub_9C89: a link's facing and sprite by its angle (+$0E with sprite
// bank $14).
void link_sprite(Machine& m, uint8_t j) {
    uint8_t angle = field(m, ram_obj_config, j);
    field(m, ram_obj_facing, j) = m.read(uint16_t(lbl::tbl_9CC8_facing + angle));
    m.ram[ram_000B_t008_animation] = m.read(uint16_t(lbl::tbl_9CA8_animation + angle));
    uint8_t base = sprite_bank(m, j, 2) == con__chr_bank + 0x14 ? 0x0E : 0x00;
    field(m, ram_obj_anim_id, j) = uint8_t(base + m.ram[ram_000B_t008_animation]);
}

// sub_9BF8: links 2-7 hang off the one before at its angle (tbl_9C47 /
// tbl_9C67); the head off link 7, 15 pixels to its side.
void hang_links(Machine& m) {
    uint8_t i = 1;
    for (; i != 7; i++) {
        m.ram[ram_0010_t00F_object_index] = i;
        m.ram[ram_0004_t008_pos_X_lo] = field(m, ram_obj_pos_X_lo, i);
        m.ram[ram_0005_t005_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, i);
        uint8_t angle = field(m, ram_obj_config, i);
        m.ram[ram_0000_t030_some_obj_flags] = uint8_t(field(m, ram_obj_flags, i) & ~(con_obj_flag_01 | con_obj_flag_40 | con_obj_flag_not_visible));   // sub_9D7F
        uint8_t j = uint8_t(i + 1);
        place_link(m, j, m.read(uint16_t(lbl::tbl_9C47 + angle)));
        field(m, ram_obj_pos_Y_lo, j) = uint8_t(m.read(uint16_t(lbl::tbl_9C67 + angle)) + m.ram[ram_0005_t005_pos_Y_lo]);
        link_sprite(m, j);
    }
    m.ram[ram_0010_t00F_object_index] = i;
    m.ram[ram_0004_t008_pos_X_lo] = field(m, ram_obj_pos_X_lo, 7);
    m.ram[ram_0005_t006_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, 7);
    m.ram[ram_0000_t030_some_obj_flags] = uint8_t(field(m, ram_obj_flags, 7) & ~con_obj_flag_01);
    place_link(m, 8, m.read(uint16_t(lbl::tbl_9C87 + m.ram[ram_07ED])));
    field(m, ram_obj_pos_Y_lo, 8) = m.ram[ram_0005_t006_pos_Y_lo];
}

// sub_9E7B: the head's sprite k (mouth shut 0, open 2; +1 unless sprite
// bank $11).
void head_sprite(Machine& m, uint8_t i, uint8_t k) {
    if (sprite_bank(m, i, 3) != con__chr_bank + 0x11) k++;
    field(m, ram_obj_anim_id, i) = m.read(uint16_t(lbl::tbl_9E89_animation + k));
}

// sub_9DE9: every $80 frames (unless the head is a screen away or hidden)
// the mouth opens, and 16 frames later a fireball (object $40, script $58)
// flies from it in a direction by side (tbl_9E75).
void head_fire(Machine& m, uint8_t x) {
    if (m.ram[ram_07EE] != 0) {
        m.ram[ram_07EE]--;
        return;
    }
    uint8_t shut = x;
    if (!(field(m, ram_obj_flags, 8) & (con_obj_flag_01 | con_obj_flag_not_visible))) {
        if (m.ram[ram_07EF] == 0) {
            head_sprite(m, x, 0x02);
            m.ram[ram_07EE] = 0x10;
            m.ram[ram_07EF]++;
            return;
        }
        uint8_t i = free_slot(m, 0x09, 0x0C);
        if (!i) {
            shut = 0x0D;   // the slot search's X, past the last slot: the original shuts that object's "mouth"
        } else {
            clear_object(m, i);
            field(m, ram_obj_ai_script, i) = 0x58;
            field(m, ram_obj_id, i) = 0x40;
            field(m, ram_obj_facing, i) = field(m, ram_obj_facing, 8) ^ 1;
            enemy_damage(m, i);
            field(m, ram_obj_pos_Y_lo, i) = uint8_t(field(m, ram_obj_pos_Y_lo, 8) + 4);
            uint8_t head = field(m, ram_obj_flags, 8);
            m.ram[ram_0009_t021_some_obj_flags] = uint8_t((head & ~(con_obj_flag_01 | con_obj_flag_04 | con_obj_flag_40)) | con_obj_flag_20 | con_obj_flag_40);
            uint8_t side = m.ram[ram_07ED];
            unsigned px = m.read(uint16_t(lbl::tbl_9E73_pos_X_lo + side)) + field(m, ram_obj_pos_X_lo, 8);
            field(m, ram_obj_pos_X_lo, i) = uint8_t(px);
            uint8_t page = uint8_t(((head & con_obj_flag_01) + m.read(uint16_t(lbl::tbl_9E79 + side)) + (px >> 8)) & con_obj_flag_01);
            field(m, ram_obj_flags, i) = uint8_t(page | m.ram[ram_0009_t021_some_obj_flags]);
            m.ram[ram_0010_tFFE_useless_01] = 0x01;
            aim(m, i, m.read(uint16_t(lbl::tbl_9E75 + side)));
        }
    }
    head_sprite(m, shut, 0x00);   // bra_9E61
    m.ram[ram_07EF] = 0;
    m.ram[ram_07EE] = 0x80;
}

// sub_9DC5: once any link is gone, the whole chain is (flags cleared), and
// its spawner (the head's ram_obj_0646) goes on to step 2.
void chain_break(Machine& m) {
    for (uint8_t i = 1; i < 9; i++) {
        if (field(m, ram_obj_id, i) != 0) continue;
        for (uint8_t j = 1; j < 9; j++) {
            delete_object(m, j);   // sub_84B2
            field(m, ram_obj_ai_script, j) = 0;
            field(m, ram_obj_flags, j) = 0;
        }
        m.ram[ram_spawner_subscript + field(m, ram_obj_0646, 8)] = 0x02;
        return;
    }
}

// 78: the chain moving: timers, links hung, the head's fire, breaking.
void op_chain(Step s) {
    chain_timers(s.m);
    hang_links(s.m);
    head_fire(s.m, s.x);
    chain_break(s.m);
}

void op_chain_break(Step s) { chain_break(s.m); }   // 79

// 7A: slots 1-8 restart as objects and scripts by the frame (tbl_9D0C /
// tbl_9D0E).
void op_chain_reset(Step s) {
    Machine& m = s.m;
    uint8_t k = m.ram[ram_frm_cnt] & 0x01;
    for (uint8_t i = 1; i < 9; i++) {
        field(m, ram_obj_id, i) = m.read(uint16_t(lbl::tbl_9D0C + k));
        field(m, ram_obj_ai_script, i) = m.read(uint16_t(lbl::tbl_9D0E + k));
        field(m, ram_obj_ai_subscript, i) = 0;
        field(m, ram_obj_anim_id, i) = 0;
        field(m, ram_obj_type, i) = con_obj_type_00;
    }
}

void add_chain_ops(Op* table) {
    table[0x76] = op_chain_unroll;
    table[0x77] = op_chain_start;
    table[0x78] = op_chain;
    table[0x79] = op_chain_break;
    table[0x7A] = op_chain_reset;
}

}  // namespace game::objects::ai
