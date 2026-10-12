// The bosses of bank $92: their fight handlers (tbl_8178, while the fight
// is on) and intro handlers (tbl_81D4, before it and for their parts).
//
// Each runs once a frame for its object before the boss's script step;
// most pick the next script (set_script) when the current one is done.
// The others' handlers are in banks $86 / $98 and still run the original
// code.
#include "game/boss_internal.h"

namespace game::objects::boss {

namespace {

void clear_speed(Machine& m, uint8_t x) {   // sub_0x03FED8_clear_XY_speed
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
}

uint8_t distance(uint8_t a, uint8_t b) { return a >= b ? uint8_t(a - b) : uint8_t(b - a); }
uint8_t clamp(uint8_t v, uint8_t lo, uint8_t hi) { return v < lo ? lo : v > hi ? hi : v; }

void end_fight_start(Machine& m) { m.ram[ram_07F3] &= 0x7F; }   // sub_A18A

// sub_A1DE: what its touch does to the player: by quest and stage.
void touch_damage(Machine& m, uint8_t x) {
    uint8_t type = m.ram[ram_quest] ? 0x30 : m.ram[ram_blk_id_hi] == 0x00 ? 0x10 : 0x20;   // (Warakiya: less)
    field(m, ram_obj_0658_damage_type, x) = type;
}

void turn_back(Machine& m, uint8_t x) {   // sub_A2FD
    field(m, ram_obj_facing, x) ^= 0x01;
    field(m, ram_obj_stun_timer, x) = (field(m, ram_obj_stun_timer, x) + 0x08) & 0x0F;
    uint16_t v = uint16_t(-(field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x)));
    field(m, ram_obj_spd_X_fr, x) = uint8_t(v);
    field(m, ram_obj_spd_X_lo, x) = uint8_t(v >> 8);
}

// --- 01: the first boss (Trevor's double? the Skull Knight etc. by stage) -------------------

void fight_01(Machine& m, uint8_t x) {   // ofs_042_A14F_01
    field(m, ram_obj_0658_damage_type, x) = 0;
    if (script_of(m, x) != 0) {
        if (field(m, ram_obj_ai_subscript, x) != 0x08) return;
        field(m, ram_obj_0634, x) = 0;
        field(m, ram_obj_ai_script, x) = 0;
        field(m, ram_obj_ai_subscript, x) = 0;
        return end_fight_start(m);
    }
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    field(m, ram_obj_facing, x) = 0x01;
    field(m, ram_obj_stun_timer, x) = 0x0C;
    animation(m, x, con_obj_type_10, 0x26);
    if (m.ram[ram_0078_flag] != 0) set_script(m, x, 0x44);
}

// sub_A2F0: in the Caves of Alucard near the left wall: turned back.
bool cave_wall(Machine& m, uint8_t x) {
    if (m.ram[ram_blk_id_hi] != 0x07 || field(m, ram_obj_pos_X_lo, x) >= 0x30) return false;
    turn_back(m, x);
    return true;
}

void walk(Machine& m, uint8_t x, uint8_t script) {   // loc_A435 / loc_A43C (sub_A444)
    animation(m, x, con_obj_type_0A, 0x04);
    set_script(m, x, script);
}

// loc_A3C5: walking on (by the room's end wall, back into the room);
// sometimes turning to the player.
void walk_on(Machine& m, uint8_t x) {
    bool turn = false;
    if ((field(m, ram_obj_id, x) & 0x1F) == 0x01) {
        bool warakiya = m.ram[ram_blk_id_hi] == 0x00;
        uint8_t px = field(m, ram_obj_pos_X_lo, x);
        if (warakiya ? px < 0x18 : px >= 0xE8) {
            if (field(m, ram_obj_pos_Y_lo, x) < 0x8C) {
                field(m, ram_obj_stun_timer, x) = warakiya ? 0x04 : 0x0C;
                field(m, ram_obj_facing, x) = warakiya ? 0x00 : 0x01;
                return walk(m, x, 0x02);
            }
            turn = true;   // bra_A40E
        }
    }
    if (turn || m.ram[ram_random] >= 0x80) {
        if (m.ram[ram_0000_t11B_pos_X_lo_distance] >= 0x08) field(m, ram_obj_stun_timer, x) = face_side(m, x);
    }
    animation(m, x, con_obj_type_0A, 0x0D);
    set_script(m, x, 0x01);
}

// loc_A329: standing: near the player in front: attacking (whip, or with B
// held a jump attack); closer: backing off once.
void stand(Machine& m, uint8_t x) {
    if (m.ram[ram_0017_t011_obj_facing] != field(m, ram_obj_facing, x)) return walk_on(m, x);
    uint8_t d = m.ram[ram_0000_t11B_pos_X_lo_distance];
    if (d >= 0x50) return walk_on(m, x);
    if (d >= 0x30) {
        // (SBC #8 then SBC Y: the first borrow carried into the second)
        uint8_t py = m.ram[ram_plr_pos_Y_lo];
        int dy = uint8_t(py - 0x08) - field(m, ram_obj_pos_Y_lo, x) - (py >= 0x08 ? 0 : 1);
        uint8_t a = dy < 0 ? uint8_t(-uint8_t(dy)) : uint8_t(dy);
        if (a >= 0x08) return walk_on(m, x);
        if (m.ram[ram_btn_hold] & con_btn_B) {   // bra_A3B0
            if (m.ram[ram_blk_id_hi] != 0x00) field(m, ram_obj_0658_damage_type, x) = 0x13;
            animation(m, x, con_obj_type_10, 0x4B);
            return set_script(m, x, 0x09);
        }
        if (field(m, ram_obj_0634, x) != 0) return walk_on(m, x);
        Made made = create_object(m, x, 0x22, 0x00);
        if (made.found) {
            field(m, ram_061D_obj, made.y) = x;
            field(m, ram_obj_flags, made.y) = con_obj_flag_08 | con_obj_flag_40 | con_obj_flag_not_visible;
        }
        field(m, ram_061D_obj, x) &= 0x7F;
        field(m, ram_obj_0634, x) = 0x01;
        animation(m, x, con_obj_type_0A, 0x01);
        return set_script(m, x, 0x0A);
    }
    if (field(m, ram_061D_obj, x) & 0x80) return walk_on(m, x);   // bra_A38A
    field(m, ram_061D_obj, x) |= 0x80;
    field(m, ram_obj_facing, x) = m.ram[ram_0017_t011_obj_facing];
    field(m, ram_obj_stun_timer, x) = face_side(m, x);
    animation(m, x, con_obj_type_0A, 0x00);
    set_script(m, x, 0x0C);
}

void intro_01(Machine& m, uint8_t x) {   // ofs_063_A1F5_01
    touch_damage(m, x);
    if (m.ram[ram_07F3] == 0x01) {   // beaten
        if (script_of(m, x) == 0x31) {
            field(m, ram_obj_0658_damage_type, x) = 0;
            return;
        }
        add_points(m, x, 0x10);
        clear_speed(m, x);
        animation(m, x, con_obj_type_10, 0x03);
        return set_script(m, x, 0x31);
    }
    boss_death(m, x, 0x00, uint8_t(m.ram[ram_07F3] - 1));
    uint8_t y;
    if (m.ram[ram_blk_id_hi] != 0x00 && field(m, ram_obj_066A, x) != 0 && add_object_11(m, x, y)) {
        field(m, ram_obj_config, y) = x;
        field(m, ram_obj_068E, y) = field(m, ram_obj_068E, x);
        field(m, ram_obj_ai_script, y) = 0x80;
        field(m, ram_obj_flags, y) = con_obj_flag_08 | con_obj_flag_not_visible;
    }
    m.ram[ram_0000_t08A_damage_offset] = m.ram[ram_blk_id_hi] == 0x00 ? 0x00 : 0x03;
    uint8_t offset = field(m, ram_obj_0658_damage_type, x) & 0x03;
    if (offset == 0) offset = uint8_t(m.ram[ram_0000_t08A_damage_offset] + 1);
    boss_damage(m, x, offset);
    if ((field(m, ram_obj_066A, x) & 0x0F) != 0x02 && script_of(m, x) == 0x0A) field(m, ram_obj_066A, x) = 0;
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    if (px & 0x80) {
        if (px >= 0xFB) {
            turn_back(m, x);
            field(m, ram_obj_pos_X_lo, x) = 0xFA;
        }
    } else if (px < 0x02) {
        field(m, ram_obj_pos_X_lo, x) = 0x02;
    }
    player_side(m, x);
    uint8_t s = script_of(m, x);
    if (s == 0) return stand(m, x);
    if (s != 0x01) {
        if (s != 0x0A) field(m, ram_obj_0634, x) = 0;
        return;
    }
    if (field(m, ram_obj_pos_Y_lo, x) < 0xA8) {   // walking: a gap ahead
        uint8_t dx = m.ram[ram_0017_t011_obj_facing] ? 0xFC : 0x04;
        if (block_at_object(m, x, dx, 0x1C) == 0) {   // loc_A42A: down
            animation(m, x, con_obj_type_0A, 0x04);
            return set_script(m, x, 0x62);
        }
    }
    m.ram[ram_0000_t0EE_pos_X_lo] = field(m, ram_obj_facing, x) ? 0xF4 : 0x0C;
    if (block_at_object(m, x, m.ram[ram_0000_t0EE_pos_X_lo], 0x10) != 0) {   // a wall: jumping it
        if (cave_wall(m, x)) return;
        return walk(m, x, 0x0B);
    }
    if (block_at_object(m, x, m.ram[ram_0000_t0EE_pos_X_lo], 0x04) == 0) return;
    if (cave_wall(m, x)) return;
    walk(m, x, 0x02);
}

// 22: boss 01's whip, held out in front while script 0A's step 6.
void intro_22(Machine& m, uint8_t x) {   // ofs_063_A193_22
    field(m, ram_obj_066A, x) = 0;
    field(m, ram_obj_0658_damage_type, x) = 0;
    field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_40 | con_obj_flag_not_visible;
    uint8_t y = field(m, ram_061D_obj, x);
    if (script_of(m, y) != 0x0A) return boss_clear_object(m, x);
    if (field(m, ram_obj_ai_subscript, y) != 0x06) {
        field(m, ram_obj_pos_X_lo, x) = 0x20;
        field(m, ram_obj_pos_Y_lo, x) = 0x20;
        return;
    }
    m.ram[ram_0000_t0ED_pos_X_lo] = field(m, ram_obj_facing, y) ? 0xE4 : 0x1C;
    field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, y) + m.ram[ram_0000_t0ED_pos_X_lo]);
    field(m, ram_obj_pos_Y_lo, x) = field(m, ram_obj_pos_Y_lo, y);
    touch_damage(m, x);
}

// 11: (made by boss 01 when hit) a bat flying at the player.
void intro_11(Machine& m, uint8_t x) {   // ofs_063_A44B_11
    field(m, ram_obj_0658_damage_type, x) = m.ram[ram_quest] ? 0x30 : 0x20;   // sub_A4B6
    if (field(m, ram_obj_066A, x) != 0 || m.ram[ram_07F3] != 0) {   // hit, or the fight over
        field(m, ram_obj_0658_damage_type, x) = 0;
        uint8_t y = field(m, ram_obj_config, x);
        if (field(m, ram_obj_config, y) != 0) field(m, ram_obj_config, y)--;
        if (script_of(m, x) != 0x32) set_script(m, x, 0x32);
        return;
    }
    if (script_of(m, x) == 0) {
        set_script(m, x, 0x87);
        animation(m, x, con_obj_type_0A, 0x05);
        field(m, ram_obj_flags, x) = con_obj_flag_40;
    }
    field(m, ram_obj_pos_X_lo, x) = clamp(field(m, ram_obj_pos_X_lo, x), 0x04, 0xFB);
    field(m, ram_obj_pos_Y_lo, x) = clamp(field(m, ram_obj_pos_Y_lo, x), 0x40, 0xF7);
}

// --- 02: the Cyclops / Mummies (two of them, with heads 1F / 20) -------------------------

void face_left(Machine& m, uint8_t x) {   // sub_A4E7
    field(m, ram_obj_facing, x) = 0x01;
    field(m, ram_obj_stun_timer, x) = 0x0C;
}

}  // namespace

// sub_A500: boss 02's parts 1F and 20 (for banks $86 / $98 too).
void make_parts_02(Machine& m, uint8_t x) {
    m.ram[ram_0012_t005] = 0x02;
    m.ram[ram_0013_t005] = 0x1F;
    do {
        Made made = create_object(m, x, m.ram[ram_0013_t005], 0x00);
        if (!made.found) return;
        uint8_t y = made.y;
        field(m, ram_061D_obj, y) = m.ram[ram_0012_t005];
        field(m, ram_obj_flags, y) = con_obj_flag_08 | con_obj_flag_40 | con_obj_flag_not_visible;
        field(m, ram_obj_0634, y) = x;
        field(m, ram_obj_hp, y) = 0x40;
        m.ram[ram_0013_t005]++;
    } while (--m.ram[ram_0012_t005] != 0);
    field(m, ram_061D_obj, x) = m.ram[ram_0012_t005];
    face_left(m, x);
}

namespace {

void fight_02(Machine& m, uint8_t x) {   // ofs_042_A4C9_02
    if (m.ram[ram_0078_flag] == 0) {
        hide_while_away(m, x);
        face_left(m, x);
        return animation(m, x, con_obj_type_10, 0x06);
    }
    if (field(m, ram_05D8_t007, x) < 0x80) {   // the wait before
        field(m, ram_05D8_t007, x)++;
        return face_left(m, x);
    }
    make_parts_02(m, x);
    field(m, ram_obj_config, x) = 0;
    field(m, ram_05D8_obj, x) = 0;
    end_fight_start(m);
}

void intro_1F(Machine& m, uint8_t x) {   // ofs_063_A530_1F: the attack, in front while script 0E's steps 5+
    if (m.ram[ram_07F3] != 0) return boss_clear_object(m, x);
    field(m, ram_obj_0658_damage_type, x) = 0;
    field(m, ram_obj_066A, x) = 0;
    uint8_t y = field(m, ram_obj_0634, x);
    if (script_of(m, y) != 0x0E || field(m, ram_obj_ai_subscript, y) < 0x05) {
        field(m, ram_obj_pos_X_lo, x) = 0;
        field(m, ram_obj_pos_Y_lo, x) = 0;
        return;
    }
    field(m, ram_obj_0658_damage_type, x) = 0x30;
    m.ram[ram_0000_t0EF_pos_X_lo] = field(m, ram_obj_facing, y) ? 0xF0 : 0x10;
    field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, y) + m.ram[ram_0000_t0EF_pos_X_lo]);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, y) + 0x10);
}

void intro_20(Machine& m, uint8_t x) {   // ofs_063_A584_20: the head: where hits count
    if (m.ram[ram_07F3] != 0) return boss_clear_object(m, x);
    uint8_t y = field(m, ram_obj_0634, x);
    if (script_of(m, y) == 0x2F) return;
    field(m, ram_obj_pos_X_lo, x) = field(m, ram_obj_pos_X_lo, y);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, y) - 0x18);
    touch_damage(m, x);
    field(m, ram_obj_hp, x) = m.ram[ram_hp_boss];
    boss_damage(m, x, 0x02);
    y = field(m, ram_obj_0634, x);
    field(m, ram_obj_hp, y) = field(m, ram_obj_hp, x);
    field(m, ram_obj_066A, x) = 0;
    field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_40 | con_obj_flag_not_visible;
}

void turn_round_02(Machine& m, uint8_t x) {   // sub_A7E0
    uint8_t f = field(m, ram_obj_facing, x) = (field(m, ram_obj_facing, x) ^ 0x01) & 0x01;
    field(m, ram_obj_stun_timer, x) = m.read(uint16_t(lbl::tbl_A801 + f));
}

uint8_t height_to_player(Machine& m, uint8_t x) { return distance(m.ram[ram_plr_pos_Y_lo], field(m, ram_obj_pos_Y_lo, x)); }   // sub_A7F2

void walk_02(Machine& m, uint8_t x) {   // loc_A76D
    animation(m, x, con_obj_type_0A, 0x06);
    set_script(m, x, 0x0D);
}

// loc_A6FD: the fight: close and level: attacking; at the screen's edge:
// turning; else now and then a charge, or turning to the player.
void fight_on_02(Machine& m, uint8_t x) {
    boss_death(m, x, 0x00, field(m, ram_obj_id, x));
    field(m, ram_obj_flags, x) = (m.ram[ram_07F3] & 0x40) ? con_obj_flag_20 : con_obj_flag_40;
    if ((field(m, ram_obj_066A, x) & 0x0F) != 0x02) clink(m, x);
    player_side(m, x);
    uint8_t s = script_of(m, x);
    if (s == 0x0E) return;
    if (s != 0x10 && m.ram[ram_0000_t11B_pos_X_lo_distance] < 0x1A && height_to_player(m, x) < 0x10) {
        if (field(m, ram_obj_facing, x) != m.ram[ram_0017_t011_obj_facing]) turn_round_02(m, x);
        animation(m, x, con_obj_type_0A, 0x08);
        return set_script(m, x, 0x0E);
    }
    if (script_of(m, x) != 0) {   // bra_A753: at the edge it's walking to
        uint8_t px = field(m, ram_obj_pos_X_lo, x);
        if (field(m, ram_obj_facing, x) ? px < 0x10 : px >= 0xF0) {
            turn_round_02(m, x);
            return walk_02(m, x);
        }
    }
    if (script_of(m, x) == 0x10) return;   // bra_A779
    bool charge = false;
    if (field(m, ram_obj_0634, x) != 0) {
        field(m, ram_obj_0634, x)--;
    } else {
        uint8_t px = field(m, ram_obj_pos_X_lo, x);
        if (px >= 0x18 && px < 0xE8) {
            field(m, ram_obj_0634, x) = 0x48;
            if (random(m) < 0x0A) charge = true;
            else field(m, ram_obj_0634, x)--;
        }
    }
    if (charge && height_to_player(m, x) < 0x08) {   // bra_A7C7
        field(m, ram_obj_stun_timer, x) = face_side(m, x);
        animation(m, x, con_obj_type_0A, 0x07);
        return set_script(m, x, 0x10);
    }
    if (m.ram[ram_0017_t011_obj_facing] != field(m, ram_obj_facing, x)) {   // bra_A7A2: turning to the player in a while
        if (field(m, ram_obj_0646, x) == 0) field(m, ram_obj_0646, x) = uint8_t(m.ram[ram_random] << 2);
        if (--field(m, ram_obj_0646, x) == 0) {
            turn_round_02(m, x);
            return walk_02(m, x);
        }
    }
    s = script_of(m, x);
    if (s != 0 && s == 0x0D) return;
    walk_02(m, x);
}

// sub_9D04: the palette record queued (with record con_98E4_3F00_0000).
void queue_palette(Machine& m) {
    uint8_t i = m.ram[ram_index_ppu_buffer];
    m.ram[ram_ppu_buffer + i++] = 0x01;
    uint8_t y = 0;
    for (;;) {
        uint8_t v = m.read(uint16_t(lbl::tbl_9CF1_palette + y));
        m.ram[ram_ppu_buffer + i++] = v;
        if (v == 0xFF) break;
        y++;
    }
    m.ram[ram_index_ppu_buffer] = i;
    write_ppu_data(m, con_98E4_3F00_0000);
}

void intro_02(Machine& m, uint8_t x) {   // ofs_063_A5DF_02
    if (script_of(m, x) != 0x2F) {
        field(m, ram_obj_spr_A, x) = 0;
        bool to_flags = true;
        if (field(m, ram_obj_config, x) != 0) {   // (unused: flashing, then losing 10 hp)
            field(m, ram_obj_flags, x) = con_obj_flag_20;
            field(m, ram_obj_spr_A, x) = (field(m, ram_obj_config, x) & 0x04) ? 0x00 : 0x02;
            if (--field(m, ram_obj_config, x) != 0) return;
            uint8_t hp = field(m, ram_obj_hp, x) >= 0x10 ? uint8_t(field(m, ram_obj_hp, x) - 0x10) : 0;
            field(m, ram_obj_hp, x) = hp;
            m.ram[ram_hp_boss] = hp;
            to_flags = false;
            for (uint8_t y = 0x0D; y != 0; y--) {
                if (field(m, ram_obj_id, y) == 0x02 && field(m, ram_061D_obj, x) == 0x01) {
                    field(m, ram_obj_hp, y) = field(m, ram_obj_hp, x);
                    to_flags = true;
                    break;
                }
            }
            if (!to_flags) return;
        }
        field(m, ram_obj_flags, x) = con_obj_flag_40;   // loc_A636
        if (m.ram[ram_07EC] != 0 && field(m, ram_obj_ai_script, 0x07) != 0x91 && field(m, ram_obj_ai_subscript, 0x07) >= 0x05 &&
            distance(field(m, ram_obj_pos_X_lo, 0x07), field(m, ram_obj_pos_X_lo, x)) < 0x10)
            field(m, ram_obj_config, x) = 0x40;   // (unused)
    }
    if (m.ram[ram_07F3] != 0x01) {   // bra_A665
        field(m, ram_obj_0658_damage_type, x) = 0x30;
        return fight_on_02(m, x);
    }
    if (script_of(m, x) != 0x2F) {   // beaten: the others gone (the Forest: the palette back)
        if (m.ram[ram_blk_id_hi] != 0x02) {
            m.ram[ram_0000_t0F0] = x;
            for (uint8_t y = 0x01; y != 0x0D; y++) {
                if (y == x) continue;
                for (uint16_t f : {ram_obj_id, ram_obj_ai_script, ram_obj_anim_id, ram_obj_type, ram_obj_config, ram_061D_obj, ram_obj_0634,
                                   ram_obj_0646})
                    field(m, f, y) = 0;
            }
        } else {
            queue_palette(m);
        }
        add_points(m, x, 0x30);
        clear_speed(m, x);
        animation(m, x, con_obj_type_10, 0x06);
        return set_script(m, x, 0x2F);
    }
    if (m.ram[ram_blk_id_hi] == 0x02 || field(m, ram_obj_ai_subscript, x) != 0x09) return;   // bra_A6C5: the second one
    m.ram[ram_07EE]++;
    m.ram[ram_07F3] |= 0x81;
    for (uint16_t f : {ram_obj_config, ram_061D_obj, ram_obj_0634, ram_obj_ai_script, ram_obj_ai_subscript}) field(m, f, x) = 0;
    field(m, ram_obj_id, x) = 0x09;
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) - 0x10);
}

// --- 12 / 13: the bat swarm and its bats ----------------------------------------------------

void intro_12(Machine& m, uint8_t x) {   // ofs_063_A803_12
    if (m.ram[ram_07F3] & 0x80) return boss_clear_object(m, x);
    clear_speed(m, x);
    field(m, ram_obj_ai_script, x) = 0x80;
    if (m.ram[ram_07EC] != 0) {
        field(m, ram_obj_flags, x) = m.ram[ram_07EC] >= 0x02 ? con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_40 : con_obj_flag_10 | con_obj_flag_40;
        return;
    }
    if (!(field(m, ram_obj_0646, x) & 0x80)) {
        if (field(m, ram_obj_0634, x) != 0) {
            field(m, ram_obj_0634, x)--;
            return;
        }
        field(m, ram_obj_0634, x) = 0x08;
        field(m, ram_obj_flags, x) = con_obj_flag_10 | con_obj_flag_40;
        field(m, ram_obj_0646, x) |= 0x80;
        return;
    }
    if (field(m, ram_obj_0634, x) != 0) {
        field(m, ram_obj_0634, x)--;
        return;
    }
    field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_40;
    field(m, ram_obj_0646, x)++;
    uint8_t k = field(m, ram_obj_0646, x) & 0x7F;
    if (k == 0x10) k = 0;
    field(m, ram_obj_0646, x) = k;
    field(m, ram_obj_0634, x) = m.read(uint16_t(lbl::tbl_A86F + k));
}

void intro_13(Machine& m, uint8_t x) {   // ofs_063_A87F_13
    touch_damage(m, x);
    if (m.ram[ram_07F3] != 0) return boss_clear_object(m, x);
    if (script_of(m, x) == 0x0F) return;
    if (m.ram[ram_07EC] == 0) {
        uint8_t wait = field(m, ram_obj_0646, x) ? field(m, ram_obj_0646, x) : field(m, ram_05D8_obj, x);   // sub_A91D
        if (wait == 0) {
            field(m, ram_obj_flags, x) |= con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_not_visible;
            field(m, ram_05D8_obj, x) = 0;
            field(m, ram_obj_0646, x) = 0x80;
            m.ram[ram_07EC] = 0x01;
            field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_40 | con_obj_flag_not_visible;
            return set_script(m, x, 0x0F);
        }
        field(m, ram_obj_0646, x)--;
        if (!(field(m, ram_obj_0646, x) & 0x80) || field(m, ram_obj_0646, x) != 0xFF) return;
        if (field(m, ram_05D8_obj, x) != 0) field(m, ram_05D8_obj, x)--;
        return;
    }
    m.ram[ram_07EC] = field(m, ram_obj_ai_subscript, x);
    if (script_of(m, x) == 0) {
        m.ram[ram_07EC] = 0;
        field(m, ram_obj_0646, x) = 0;
        field(m, ram_05D8_obj, x) = 0x01;
        field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_40 | con_obj_flag_not_visible;
        field(m, ram_obj_pos_X_lo, x) = 0x48;
        field(m, ram_obj_pos_Y_lo, x) = 0x48;
        field(m, ram_05D8_obj, x) = 0x03;   // sub_A926
        field(m, ram_obj_0646, x) = 0x80;
    }
    uint8_t step = field(m, ram_obj_ai_subscript, x);
    if (field(m, ram_obj_ai_script, x) == 0x0F && step >= 0x05 && step < 0x08)
        field(m, ram_obj_flags, x) &= uint8_t(~con_obj_flag_10);
    else
        field(m, ram_obj_flags, x) |= con_obj_flag_10;
}

// --- 04: the Mummy? (splitting in two when hit) ----------------------------------------------

void face_right_04(Machine& m, uint8_t x) {   // bra_A95B
    field(m, ram_obj_facing, x) = 0;
    field(m, ram_obj_stun_timer, x) = 0x04;
    prepare_animation(m, x, con_obj_type_0A, 0x1F);
}

void fight_04(Machine& m, uint8_t x) {   // ofs_042_A931_04
    if (m.ram[ram_0078_flag] == 0) {
        hide_while_away(m, x);
        field(m, ram_05D8_t007, x) = 0x80;
        return face_right_04(m, x);
    }
    if (script_of(m, x) == 0) {
        if (--field(m, ram_05D8_t007, x) != 0) return face_right_04(m, x);
        prepare_animation(m, x, con_obj_type_0A, 0x20);
        return set_script(m, x, 0x46);
    }
    if (field(m, ram_obj_ai_subscript, x) != 0x02) return;
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    end_fight_start(m);
    field(m, ram_05D8_obj, x) = 0;
    field(m, ram_obj_ai_script, x) = 0;
    field(m, ram_obj_ai_subscript, x) = 0;
}

void pose_04(Machine& m, uint8_t x) {   // sub_AB31
    prepare_animation(m, x, con_obj_type_0A, uint8_t(0x1B + field(m, ram_obj_config, x)));
}

void hover_04(Machine& m, uint8_t x) {   // loc_AB29
    pose_04(m, x);
    set_script(m, x, 0x18);
}

}  // namespace

// sub_AB98: the boss beaten: 5000 points, the orb (for banks $86 / $98 too).
void beaten_04(Machine& m, uint8_t x) {
    add_points(m, x, 0x50);
    m.ram[ram_07F3] = 0x02;
    m.ram[ram_pause_ability_flag] = 0x01;   // sub_0x03E5DE_forbid_pausing
    boss_death(m, x, 0x01, m.cpu.y);
    play_sound(m, con_dmc_boss_death);
}

namespace {

void palette(Machine& m, uint8_t x, uint8_t a);

void intro_04(Machine& m, uint8_t x) {   // ofs_063_A992_04
    if (m.ram[ram_hp_boss] == 0) {
        call_x(m, x, [](Machine& mm) { with_bank(mm, 0x88, boss_death_object); });   // sub_E6A5
        return;
    }
    if (script_of(m, x) == 0x48) {   // gone: the last one done
        m.ram[ram_00BA] = 0;
        if (field(m, ram_obj_ai_subscript, x) == 0x02) return;   // loc_AB56
        m.ram[ram_0010_t02F_counter] = 0;
        for (uint8_t y = 0x01; y != 0x0D; y++)
            if (field(m, ram_obj_id, y) == 0x04) m.ram[ram_0010_t02F_counter]++;
        if (--m.ram[ram_0010_t02F_counter] == 0) beaten_04(m, x);
        field(m, ram_obj_id, x) = 0;   // sub_A980
        field(m, ram_obj_anim_id, x) = 0;
        field(m, ram_obj_type, x) = 0;
        field(m, ram_obj_ai_script, x) = 0;
        field(m, ram_obj_ai_subscript, x) = 0;
        field(m, ram_obj_id, x) = 0x68;
        field(m, ram_obj_ai_script, x) = 0x65;
        return;
    }
    m.ram[ram_00BA] = 0xFF;
    if (field(m, ram_obj_config, x) == 0) {
        m.ram[ram_07EC] = 0;
        m.ram[ram_07EE] = 0;
    }
    if (field(m, ram_061D_obj, x) != 0) field(m, ram_obj_spr_A, x) = (field(m, ram_061D_obj, x) & 0x08) ? 0x02 : 0x01;
    field(m, ram_obj_pos_X_lo, x) = clamp(field(m, ram_obj_pos_X_lo, x), 0x04, 0xFB);
    field(m, ram_obj_pos_Y_lo, x) = clamp(field(m, ram_obj_pos_Y_lo, x), 0x40, 0x9F);
    uint8_t flash = field(m, ram_061D_obj, x);
    if (flash > 0x01) {   // flashing from a hit
        field(m, ram_061D_obj, x) = uint8_t(flash - 1);
        field(m, ram_obj_068E, x) = 0x0F;
        return;
    }
    if (flash == 0x01) {   // bra_AA68: split in two
        Made made = create_object(m, x, 0x04, 0x00);
        uint8_t y = made.y;
        field(m, ram_obj_config, x)++;
        field(m, ram_obj_config, y) = field(m, ram_obj_config, x);
        field(m, ram_obj_flags, y) = con_obj_flag_40;
        field(m, ram_061D_obj, x) = 0;
        field(m, ram_061D_obj, y) = 0;
        field(m, ram_obj_spr_A, x) = 0;
        field(m, ram_obj_spr_A, y) = 0;
        field(m, ram_obj_068E, x) &= 0xF0;
        field(m, ram_obj_068E, y) = field(m, ram_obj_068E, x);
        m.ram[ram_0017_t009_save_X] = x;
        hover_04(m, y);
        return hover_04(m, x);
    }
    field(m, ram_obj_facing, x) = (field(m, ram_obj_stun_timer, x) & 0x08) ? 0x01 : 0x00;   // bra_A9FC
    if (field(m, ram_obj_066A, x) & 0xF0) {   // hit
        play_sound(m, con_sfx_2B);
        m.ram[ram_07EE] = 0;
        field(m, ram_obj_066A, x) = 0;
        clear_speed(m, x);
        field(m, ram_obj_ai_script, x) &= 0x80;
        m.ram[ram_0000_t0F1_damage] = field(m, ram_obj_config, x) ? 0x04 : 0x08;
        uint8_t hp = m.ram[ram_hp_boss];
        m.ram[ram_hp_boss] = hp >= m.ram[ram_0000_t0F1_damage] ? uint8_t(hp - m.ram[ram_0000_t0F1_damage]) : 0;
        if (field(m, ram_obj_config, x) == 0x03) {   // the smallest: gone
            if (x == m.ram[ram_07EC]) m.ram[ram_07EC] = 0;
            prepare_animation(m, x, 0x0E, con_obj_type_04);
            return set_script(m, x, 0xC8);
        }
        field(m, ram_061D_obj, x) = 0x40;
        field(m, ram_obj_068E, x) = 0x0F;
        return;
    }
    touch_damage(m, x);   // loc_AAA0
    uint16_t at = uint16_t(lbl::tbl_AB86_pos_XY_lo + uint8_t(field(m, ram_obj_config, x) * 2));
    m.ram[ram_0000_t0F2_pos_Y_lo] = m.read(at);
    m.ram[ram_0000_t0F3] = block_at_object(m, x, m.read(uint16_t(at + 1)), m.ram[ram_0000_t0F2_pos_Y_lo]);
    if (field(m, ram_obj_config, x) == 0 && m.ram[ram_0000_t0F3] != 0 && script_of(m, x) == 0 && (m.ram[ram_random] & 0x01)) {
        prepare_animation(m, x, con_obj_type_0A, 0x1F);
        return set_script(m, x, 0x09);
    }
    if (script_of(m, x) != 0) return;
    uint8_t first = 0x01;
    while (first != 0x0D && field(m, ram_obj_id, first) == 0) first++;
    m.ram[ram_0000_t0F4] = first;
    bool together = false;
    if (x == first) {
        if (m.ram[ram_07EE] != 0) {
            if (m.ram[ram_07EE] != 0x03) return;
        } else if (m.ram[ram_random] < 0x20 && field(m, ram_obj_config, x) != 0) {
            together = true;
        }
    }
    if (together) {   // all of them at once
        m.ram[ram_07EE] = 0x01;
        for (uint8_t y = 0x01; y != 0x0D; y++) {   // sub_AB3D
            if (field(m, ram_obj_id, y) != 0x04) continue;
            field(m, ram_obj_ai_script, y) = 0x9A;
            field(m, ram_obj_ai_subscript, y) = 0;
        }
        if (script_of(m, x) != 0x1A) set_script(m, x, 0x1A);
        return;
    }
    field(m, ram_obj_0634, x) = 0;   // bra_AB16
    if (m.ram[ram_random] & 0x01) {
        pose_04(m, x);
        return set_script(m, x, 0x19);
    }
    hover_04(m, x);
}

// --- 05: Grant's fight? (the bats of the Clock Tower's swarm): 05 / 21 ------------------------

void fight_05(Machine& m, uint8_t x);
void intro_05_on(Machine& m, uint8_t x);

void start_05(Machine& m, uint8_t x) {   // loc_ADAF
    if (script_of(m, x) != 0) {
        field(m, ram_obj_config, x) = 0x03;
        return;
    }
    prepare_animation(m, x, con_obj_type_0A, 0x24);
    set_script(m, x, 0x19);
}

void fight_05(Machine& m, uint8_t x) {   // ofs_042_ABAF_05
    if (m.ram[ram_0078_flag] == 0) {
        field(m, ram_obj_flags, x) = con_obj_flag_04 | con_obj_flag_08 | con_obj_flag_40 | con_obj_flag_not_visible;
        field(m, ram_obj_facing, x) = 0;
        field(m, ram_obj_stun_timer, x) = 0;
        prepare_animation(m, x, con_obj_type_0A, 0x24);
        return set_script(m, x, 0x45);
    }
    if (field(m, ram_obj_ai_subscript, x) != 0x04) return;
    if (x == 0x06) {
        end_fight_start(m);
        m.ram[ram_07EE] = 0;
        m.ram[ram_07EC] = 0x01;
        m.ram[ram_07EF] = 0x02;
        m.ram[ram_07F0] = 0x06;
    }
    field(m, ram_05D8_obj, x) = 0;
    field(m, ram_obj_ai_script, x) = 0;
    field(m, ram_obj_ai_subscript, x) = 0;
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    start_05(m, x);
}

void intro_21(Machine& m, uint8_t x) {   // ofs_063_AC01_21: riding on its object (config)
    if (m.ram[ram_07EF] == 0x01) return boss_clear_object(m, x);
    boss_damage(m, x, 0x01);
    uint8_t y = field(m, ram_obj_config, x);
    m.ram[ram_0000_t0F5_pos_X_lo] = field(m, ram_obj_facing, y) ? 0x04 : 0xFC;
    field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, y) + m.ram[ram_0000_t0F5_pos_X_lo]);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, y) - 0x20);
    field(m, ram_obj_hp, y) = field(m, ram_obj_hp, x);
    field(m, ram_obj_066A, x) = 0;
}

void all_05_script(Machine& m, uint8_t from, uint8_t script) {   // sub_AE4B / bra_ADC6
    for (uint8_t y = from; y != 0x0D; y++) {
        if (field(m, ram_obj_id, y) != 0x05) continue;
        field(m, ram_obj_ai_script, y) = script;
        field(m, ram_obj_ai_subscript, y) = 0;
    }
}

void intro_05(Machine& m, uint8_t x) {   // ofs_063_AC3D_05
    touch_damage(m, x);
    field(m, ram_obj_flags, x) = con_obj_flag_10 | con_obj_flag_40;
    if (script_of(m, x) != 0x1E) {
        field(m, ram_obj_pos_X_lo, x) = clamp(field(m, ram_obj_pos_X_lo, x), 0x10, 0xEF);
        field(m, ram_obj_pos_Y_lo, x) = clamp(field(m, ram_obj_pos_Y_lo, x), 0x40, 0xEF);
    }
    m.ram[ram_0000_t121] = field(m, ram_obj_066A, x);
    if (!(field(m, ram_obj_066A, x) & 0x02)) {
        if (m.ram[ram_07EF] == 0) {
            clink(m, x);
            field(m, ram_obj_flags, x) = con_obj_flag_40;
        }
        field(m, ram_obj_066A, x) = 0;
    }
    intro_05_on(m, x);
}

void intro_05_on(Machine& m, uint8_t x) {
    uint8_t phase = m.ram[ram_07EF];
    if (phase == 0) {
        if (m.ram[ram_07F3] == 0x01) {   // beaten
            field(m, ram_obj_0658_damage_type, x) = 0;
            uint8_t s = script_of(m, x);   // loc_AE64
            if (s == 0x22) {
                m.ram[ram_chr_bank_5122] = con__chr_bank + 0x06;
                m.ram[ram_chr_bank_5123] = con__chr_bank + 0x1F;
                call_x(m, x, chr_sprite_banks);
                for (uint8_t y = 0x01; y != 0x0D; y++) {   // sub_AE96: all but the 05s gone
                    uint8_t id = field(m, ram_obj_id, y);
                    if (id == 0 || id == 0x05) continue;
                    for (uint16_t f : {ram_obj_id, ram_obj_ai_script, ram_obj_anim_id, ram_obj_type, ram_obj_pos_X_lo, ram_obj_pos_Y_lo})
                        field(m, f, y) = 0;
                }
                m.ram[ram_07F3]++;
                boss_death(m, x, 0x01, 0x0D);
                return;
            }
            if (s == 0x23) return;
            add_points(m, x, 0x50);
            prepare_animation(m, x, con_obj_type_0A, 0x30);
            return set_script(m, x, 0x23);
        }
        boss_death(m, x, 0x01, uint8_t(m.ram[ram_07F3] - 1));
        if (m.ram[ram_07F3] != 0) return;
        if (field(m, ram_obj_config, x) != 0) {
            if (script_of(m, x) == 0) m.ram[ram_07EF] = 0x01;
            return;
        }
        uint8_t y = create_object(m, x, 0x21, 0xFF).y;   // the rider
        field(m, ram_obj_hp, y) = m.ram[ram_hp_boss];
        field(m, ram_obj_flags, y) = con_obj_flag_08 | con_obj_flag_40 | con_obj_flag_not_visible;
        field(m, ram_obj_config, y) = x;
        m.ram[ram_07EC] = x;
        field(m, ram_obj_config, x) = 0x01;
        uint8_t way = m.ram[ram_plr_pos_X_lo] >= field(m, ram_obj_pos_X_lo, x) ? 0x04 : 0x0C;
        field(m, ram_obj_stun_timer, x) = way;
        field(m, ram_obj_facing, x) = (way & 0x08) ? 0x01 : 0x00;
        prepare_animation(m, x, con_obj_type_0A, 0x21);
        return set_script(m, x, 0x1C);
    }
    if (phase == 0x01) {   // bra_ACFC: splitting into six
        if (x != m.ram[ram_07EC]) return;
        if (field(m, ram_obj_config, x) == 0x01) {   // bra_AD59
            field(m, ram_obj_config, x) = 0x02;
            m.ram[ram_07F0] = 0x06;
            prepare_animation(m, x, con_obj_type_0A, 0x28);
            return set_script(m, x, 0x20);
        }
        if (script_of(m, x) != 0) return;
        do {
            Made made = create_object(m, x, 0x05, 0x00);
            if (!made.found) break;
            uint8_t y = made.y;
            field(m, ram_obj_066A, y) = 0;
            field(m, ram_obj_config, y) = 0x02;
            field(m, ram_obj_flags, y) = con_obj_flag_40;
            field(m, ram_obj_ai_script, x) = 0x80;
            m.ram[ram_0000_t0F6_save_X] = x;
            prepare_animation(m, y, con_obj_type_0A, 0x24);
        } while (--m.ram[ram_07F0] != 0);
        prepare_animation(m, x, con_obj_type_0A, 0x24);
        m.ram[ram_07EF] = 0x02;
        m.ram[ram_07EE] = 0;
        field(m, ram_obj_ai_script, x) = 0x80;
        field(m, ram_061D_obj, x) = 0xC0;
        return;
    }
    field(m, ram_obj_0658_damage_type, x) = 0;   // bra_AD6F
    if (phase == 0x02) {   // flying about
        if (m.ram[ram_07EE] >= 0x02) {
            if (field(m, ram_061D_obj, 0x01) != 0) {
                field(m, ram_061D_obj, x)--;
                if (m.ram[ram_0000_t121] == 0) goto together;
            }
            m.ram[ram_07EF] = 0x03;   // bra_ADC6: gathering
            all_05_script(m, m.ram[ram_07EC], 0x9F);
            m.ram[ram_07ED] = 0;
            m.ram[ram_07EE] = 0;
            return;
        }
    together:
        if (x == m.ram[ram_07EC]) {
            if (m.ram[ram_07EE] != 0) return start_05(m, x);
            m.ram[ram_07EE] = 0x01;
            all_05_script(m, 0x01, 0x9E);
        }
        uint8_t s = script_of(m, x);
        if (s == 0x1E || s == 0x1B) {
            field(m, ram_obj_config, x) = 0x03;
            return;
        }
        return prepare_animation(m, x, con_obj_type_0A, 0x24);
    }
    if (phase == 0x03) {   // bra_ADED
        if (m.ram[ram_07EE] != 0 && x == m.ram[ram_07EC]) m.ram[ram_07EF] = 0x04;
        return;
    }
    if (x != m.ram[ram_07EC]) {   // bra_AE00: one again
        for (uint16_t f : {ram_obj_id, ram_obj_anim_id, ram_obj_type, ram_obj_config, ram_obj_ai_script}) field(m, f, x) = 0;
        return;
    }
    if (field(m, ram_obj_config, x) == 0x03) {   // bra_AE35
        field(m, ram_obj_config, x) = 0x04;
        m.ram[ram_07F0] = 0x06;
        prepare_animation(m, x, con_obj_type_0A, 0x2C);
        return set_script(m, x, 0x20);
    }
    if (script_of(m, x) != 0) return;
    m.ram[ram_07EC] = 0;
    m.ram[ram_07ED] = 0;
    m.ram[ram_07EE] = 0;
    m.ram[ram_07EF] = 0;
    field(m, ram_obj_config, x) = 0;
}

void intro_17(Machine& m, uint8_t x) {   // ofs_063_AEBB_17: a breakable piece, gone when hit or off screen
    touch_damage(m, x);
    if (field(m, ram_obj_066A, x) != 0) {
        play_sound(m, con_sfx_destroy_candle);
        return boss_clear_object(m, x);
    }
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    uint8_t py = field(m, ram_obj_pos_Y_lo, x);
    if (px >= 0x08 && px < 0xF8 && py >= 0x40 && py < 0xF0) return set_script(m, x, 0x1D);
    boss_clear_object(m, x);
}

// --- 06 / 2D: the bone dragon (Forest: the snake) and its vertebrae -------------------------------

// sub_AF62: out of the wall ($20 / $00 across): seen (C clear).
bool still_in_wall(Machine& m, uint8_t x, uint8_t& a) {
    a = field(m, ram_obj_pos_X_lo, x) & 0xF0;
    bool out = m.ram[ram_blk_id_lo] == 0x02 ? a == 0 : a == 0x20;
    if (!out) return true;
    field(m, ram_obj_flags, x) &= uint8_t(~(con_obj_flag_01 | con_obj_flag_08 | con_obj_flag_not_visible));
    return false;
}

void clamp_06(Machine& m, uint8_t x) {   // sub_B416
    field(m, ram_obj_pos_X_lo, x) = clamp(field(m, ram_obj_pos_X_lo, x), 0x04, 0xFB);
    field(m, ram_obj_pos_Y_lo, x) = clamp(field(m, ram_obj_pos_Y_lo, x), 0x30, 0xEF);
}

// sub_B01C / loc_B1F3: facing and picture by direction (00-1F).
void picture_by_way(Machine& m, uint8_t x, uint8_t base) {
    uint8_t way = field(m, ram_obj_stun_timer, x);
    field(m, ram_obj_facing, x) = (way & 0x10) ? 0x01 : 0x00;
    uint8_t a = way >= 0x12 ? uint8_t(0x1F - way) : way;
    field(m, ram_obj_anim_id, x) = uint8_t(((a >> 1) & 0xFE) + base);
}

// sub_B39E: the last object gone: the stage's next part (ram_002A_script 1C).
void last_gone(Machine& m) {
    m.ram[ram_0000_t0F7_counter] = 0;
    for (uint8_t y = 0x01; y != 0x0D; y++)
        if (field(m, ram_obj_id, y) != 0) m.ram[ram_0000_t0F7_counter]++;
    if (m.ram[ram_0000_t0F7_counter] != 0) return;
    m.ram[ram_00BE_loop_counter] = field(m, ram_061D_obj, 0x01);
    m.ram[ram_002A_script] = con_002A_1C;
    m.ram[ram_copy_hp_boss] = m.ram[ram_hp_boss];
}

void remove_06(Machine& m, uint8_t x) {   // sub_B33D
    for (uint16_t f : {ram_obj_id, ram_obj_anim_id, ram_05AA_obj, ram_obj_type, ram_obj_ai_script, ram_obj_ai_subscript}) field(m, f, x) = 0;
    last_gone(m);
}

bool near(Machine& m, uint8_t limit) {   // sub_B355: |$00 - $01| >= $02
    m.ram[ram_0002_t03E] = limit;
    return distance(m.ram[ram_0000_t0E7_pos_lo], m.ram[ram_0001_t048]) >= limit;
}

// loc_B307: the snake's head gone through the wall's middle: noted
// (ram_00D1) for the next part; the pieces gone.
void through_wall(Machine& m, uint8_t x) {
    if (near(m, 0x04)) return;
    if (x == 0x01) {
        uint8_t lo = field(m, ram_obj_spd_Y_lo, x);
        bool across;
        if (lo == 0)
            across = field(m, ram_obj_spd_Y_fr, x) < 0x40;
        else if (lo == 0xFF)
            across = field(m, ram_obj_spd_Y_fr, x) >= 0xC0;
        else
            across = false;
        m.ram[ram_00D1_pos_lo] = across ? uint8_t(field(m, ram_obj_pos_X_lo, x) >> 1) : uint8_t((field(m, ram_obj_pos_Y_lo, x) >> 1) | 0x80);
    }
    remove_06(m, x);
}

void follow_wall_exit(Machine& m, uint8_t x) {   // sub_B2BD
    if (field(m, ram_obj_id, 0x01) != 0) return;
    m.ram[ram_0000_t0E7_pos_lo] = (m.ram[ram_00D1_pos_lo] & 0x80) ? field(m, ram_obj_pos_Y_lo, x) : field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_0001_t048] = uint8_t(m.ram[ram_00D1_pos_lo] << 1);
    through_wall(m, x);
}

void head_exit(Machine& m, uint8_t x) {   // loc_B2DB
    if (script_of(m, 0x01) != 0x49 || field(m, ram_obj_ai_subscript, 0x01) < 0x06) return;
    m.ram[ram_0000_t0E7_pos_lo] = field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_0001_t048] = 0x80;
    if (near(m, 0x38)) return;
    m.ram[ram_0000_t0E7_pos_lo] = field(m, ram_obj_pos_Y_lo, x);
    m.ram[ram_0001_t048] = 0x40;
    through_wall(m, x);
}

// sub_B364: a hit: the last vertebra breaks off.
void lose_vertebra(Machine& m, uint8_t x) {
    uint8_t left = uint8_t(field(m, ram_061D_obj, x) - 1);
    if (left == 0) return;
    field(m, ram_061D_obj, x) = left;
    uint8_t y = 0x02;
    while (field(m, ram_obj_id, y) == 0x2D && field(m, ram_obj_config, y) < 0x80) {
        field(m, ram_obj_066A, y) = 0;
        field(m, ram_obj_068E, y) = field(m, ram_obj_068E, x);
        if (++y == 0x0E) break;
    }
    y--;
    field(m, ram_obj_config, y) = 0xFF;
    set_script(m, y, 0x17);
}

// loc_B3C2: dead: the head and vertebrae falling apart (tbl_B406 delays).
void fall_apart(Machine& m) {
    for (uint8_t y = 0x01; y != 0x0E; y++) {
        uint8_t id = field(m, ram_obj_id, y);
        if (id != 0x06 && id != 0x2D) continue;
        field(m, ram_obj_066A, y) = 0;
        if (y == 0x01)
            field(m, ram_061D_obj, y) = 0xFF;
        else
            field(m, ram_obj_config, y) = 0xFF;
        field(m, ram_05D8_t001_delay, y) = m.read(uint16_t(lbl::tbl_B406 + y));
        field(m, ram_obj_ai_script, y) = 0xD6;
        field(m, ram_obj_ai_subscript, y) = 0;
        field(m, ram_obj_spd_X_lo, y) = 0;
        field(m, ram_obj_spd_X_fr, y) = 0;
        field(m, ram_obj_spd_Y_lo, y) = 0;
        field(m, ram_obj_spd_Y_fr, y) = 0;
    }
}

// sub_B07D: falling apart: off the bottom gone (the Forest); else down to
// the ground, then the falling-bones script. C: whether done.
bool collapse(Machine& m, uint8_t x) {
    field(m, ram_obj_0658_damage_type, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_X_lo, x) = 0;
    if (m.ram[ram_blk_id_lo] == 0x02) {
        if (field(m, ram_obj_pos_Y_lo, x) < 0xF8) return false;
        boss_clear_object(m, x);
        return true;
    }
    if (script_of(m, x) == 0x56 && field(m, ram_obj_ai_subscript, x) != 0x02) return field(m, ram_obj_ai_subscript, x) >= 0x02;
    if (field(m, ram_obj_pos_Y_lo, x) < m.ram[ram_00CA_spawning_pos_Y_lo]) return false;
    if (script_of(m, x) == 0x25) return field(m, ram_obj_ai_subscript, x) == 0x0F;
    if (x != 0x01) field(m, ram_obj_config, x) = 0xFE;
    prepare_animation(m, x, con_obj_type_0A, 0x43);
    set_script(m, x, 0x25);
    return false;
}

void save_way(Machine& m, uint8_t x) {   // sub_B43B: the one before's way, for this one's turn
    uint8_t y = m.ram[ram_0000_t07E_object_index] = uint8_t(x - 1);
    m.ram[ram_0782 + field(m, ram_obj_config, x)] = field(m, ram_obj_stun_timer, y);
}

// sub_B158: a vertebra: at its place round the one before (tbl_B223).
void follow(Machine& m, uint8_t x) {
    uint8_t k = uint8_t(((field(m, ram_obj_stun_timer, x) + 0x10) & 0x1F) << 1);
    if (x == 0x02) k = uint8_t(k + 0x40);
    m.ram[ram_0008_t05F_pos_X_lo] = m.read(uint16_t(lbl::tbl_B223_pos_XY_lo + k));
    m.ram[ram_0009_t016_po_Y_hi] = m.read(uint16_t(lbl::tbl_B223_pos_XY_lo + uint8_t(k + 1)));
    uint8_t y = m.ram[ram_0000_t07E_object_index];
    field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, y) + m.ram[ram_0008_t05F_pos_X_lo]);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, y) + m.ram[ram_0009_t016_po_Y_hi]);
}

// loc_B04E: a vertebra's frame: in the Forest the snake's head leaving
// through the wall; else breaking off, or following the one before it
// (its speed and way a step behind).
void vertebra(Machine& m, uint8_t x) {
    if (m.ram[ram_blk_id_lo] == 0x02) {
        if (field(m, ram_obj_config, x) == 0xFF) {
            collapse(m, x);
            return;
        }
        if (m.ram[ram_hp_boss] < 0x18) {
            follow_wall_exit(m, x);
            if (field(m, ram_obj_id, x) == 0) return;
            field(m, ram_obj_066A, x) = 0;
            goto moving;
        }
    }
    {
        uint8_t config = field(m, ram_obj_config, x);
        if (config >= 0x80) {
            if (config != 0xFE) {
                collapse(m, x);
                return;
            }
            field(m, ram_obj_0658_damage_type, x) = 0;   // bra_B0DC: gone when done
            if (script_of(m, x) != 0) return;
            field(m, ram_obj_id, x) = 0;
            field(m, ram_obj_anim_id, x) = 0;
            field(m, ram_obj_type, x) = 0;
            return;
        }
        if (field(m, ram_obj_066A, x) & 0xF0) {
            play_sound(m, con_sfx_28);
            field(m, ram_obj_066A, x) = 0;
        }
    }
moving:
    if (!(m.ram[ram_07F3] & 0x80)) clamp_06(m, x);
    auto moving_now = [&](uint8_t i) {
        return (field(m, ram_obj_spd_X_lo, i) | field(m, ram_obj_spd_X_fr, i) | field(m, ram_obj_spd_Y_lo, i) | field(m, ram_obj_spd_Y_fr, i)) != 0;
    };
    if (!moving_now(x)) {   // starting off: the head's speed
        if (moving_now(0x01)) {
            field(m, ram_obj_spd_X_lo, x) = field(m, ram_obj_ai_subscript, x) = field(m, ram_obj_spd_X_lo, 0x01);
            field(m, ram_obj_spd_X_fr, x) = field(m, ram_05D8_obj, x) = field(m, ram_obj_spd_X_fr, 0x01);
            field(m, ram_obj_spd_Y_lo, x) = field(m, ram_obj_0634, x) = field(m, ram_obj_spd_Y_lo, 0x01);
            field(m, ram_obj_spd_Y_fr, x) = field(m, ram_obj_0646, x) = field(m, ram_obj_spd_Y_fr, 0x01);
        }
        field(m, ram_obj_stun_timer, x) = field(m, ram_obj_stun_timer, 0x01);
        save_way(m, x);
        return follow(m, x);
    }
    if (field(m, ram_obj_config, x) == 0x0B) {   // the tail: pinned to the one before
        field(m, ram_obj_flags, x) |= con_obj_flag_40;
        m.ram[ram_0000_t07E_object_index] = uint8_t(x - 1);   // sub_B2B7
        follow(m, x);
        if (field(m, ram_obj_id, uint8_t(x - 1)) == 0) remove_06(m, x);
    }
    uint8_t y = m.ram[ram_0000_t07E_object_index] = uint8_t(x - 1);
    if (field(m, ram_061D_obj, x) != 0) {   // bra_B1EC: turning a step behind
        field(m, ram_obj_stun_timer, x) = m.ram[ram_0782 + field(m, ram_obj_config, x)];
        field(m, ram_061D_obj, x)--;
        return;
    }
    field(m, ram_obj_spd_X_lo, x) = field(m, ram_obj_ai_subscript, x);
    field(m, ram_obj_spd_X_fr, x) = field(m, ram_05D8_obj, x);
    field(m, ram_obj_spd_Y_lo, x) = field(m, ram_obj_0634, x);
    field(m, ram_obj_spd_Y_fr, x) = field(m, ram_obj_0646, x);
    field(m, ram_obj_ai_subscript, x) = field(m, ram_obj_spd_X_lo, y);
    field(m, ram_05D8_obj, x) = field(m, ram_obj_spd_X_fr, y);
    field(m, ram_obj_0634, x) = field(m, ram_obj_spd_Y_lo, y);
    field(m, ram_obj_0646, x) = field(m, ram_obj_spd_Y_fr, y);
    save_way(m, x);
    field(m, ram_061D_obj, x) = m.read(uint16_t(lbl::tbl_9940 + field(m, ram_061D_obj, 0x01)));
    m.ram[ram_0002_t03D_animation] = field(m, ram_obj_config, x) == 0x0B ? 0xAE : 0xA4;
    picture_by_way(m, x, m.ram[ram_0002_t03D_animation]);
}

// sub_B454: a bone ($17: which way it flies) from slot 1-12.
void throw_bone(Machine& m, uint8_t x, uint8_t& y) {
    y = create_object_12(m, x, 0x26, y).y;
    field(m, ram_obj_flags, y) = con_obj_flag_08 | con_obj_flag_not_visible;
    field(m, ram_obj_pos_Y_lo, y) = 0x48;
    field(m, ram_obj_pos_X_lo, y) = 0x20;
    m.ram[ram_0016_t00C_object_index] = y;
    uint8_t k = uint8_t((m.ram[ram_0017_t00A] & 0x07) << 1);
    m.ram[ram_0000_t0E8_spd_X_fr] = m.read(uint16_t(lbl::tbl_B4D3_spd_X + k));
    m.ram[ram_0001_t058_spd_X_lo] = m.read(uint16_t(lbl::tbl_B4D3_spd_X + k + 1));
    m.ram[ram_0002_t03F_spd_Y_fr] = m.read(uint16_t(lbl::tbl_B4E1_spd_Y + k));
    m.ram[ram_0003_t023_spd_Y_lo] = m.read(uint16_t(lbl::tbl_B4E1_spd_Y + k + 1));
    field(m, ram_obj_spd_X_fr, y) = m.ram[ram_0000_t0E8_spd_X_fr];
    field(m, ram_obj_spd_X_lo, y) = m.ram[ram_0001_t058_spd_X_lo];
    field(m, ram_obj_spd_Y_fr, y) = m.ram[ram_0002_t03F_spd_Y_fr];
    field(m, ram_obj_spd_Y_lo, y) = m.ram[ram_0003_t023_spd_Y_lo];
    field(m, ram_obj_config, y) = x;
}

void fight_06(Machine& m, uint8_t x) {   // ofs_042_AEE9_06 / _2D
    if (m.ram[ram_0078_flag] == 0) {   // bra_AF20: hidden in the wall
        field(m, ram_obj_flags, x) = con_obj_flag_01 | con_obj_flag_08 | con_obj_flag_20 | con_obj_flag_40 | con_obj_flag_not_visible;
        field(m, ram_obj_facing, x) = 0;
        field(m, ram_obj_stun_timer, x) = 0x08;
        if (field(m, ram_obj_config, x) != 0) {
            field(m, ram_obj_type, x) = con_obj_type_0A;   // loc_B03F
            return vertebra(m, x);
        }
        field(m, ram_obj_anim_id, x) = 0x9E;
        field(m, ram_obj_type, x) = con_obj_type_0A;
        return;
    }
    uint8_t a;
    if (field(m, ram_obj_config, x) != 0) {
        still_in_wall(m, x, a);
        return vertebra(m, x);
    }
    if (script_of(m, x) == 0) {
        if (m.ram[ram_blk_id_lo] != 0x02) {   // bones flying out
            uint8_t y = field(m, ram_obj_id, x);
            m.ram[ram_0017_t00A] = 0x06;
            do throw_bone(m, x, y);
            while (--m.ram[ram_0017_t00A] != 0);
        }
        return set_script(m, x, 0x47);
    }
    if (!still_in_wall(m, x, a)) return;
    if (a != 0x80 || (field(m, ram_obj_flags, x) & con_obj_flag_01)) return;
    field(m, ram_05D8_obj, x) = 0;
    field(m, ram_obj_ai_script, x) = 0;
    field(m, ram_obj_ai_subscript, x) = 0;
    field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
    end_fight_start(m);
}

void intro_06(Machine& m, uint8_t x) {   // ofs_063_AF86_06: the head
    field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
    touch_damage(m, x);
    if (m.ram[ram_blk_id_lo] == 0x02 && m.ram[ram_hp_boss] < 0x18) {   // the snake going into the wall
        m.ram[ram_hp_boss] = 0x17;
        field(m, ram_obj_hp, x) = 0x17;
        picture_by_way(m, x, 0x9A);
        if (script_of(m, x) == 0) return set_script(m, x, 0x49);
        clamp_06(m, x);
        return head_exit(m, x);
    }
    if (field(m, ram_061D_obj, x) == 0xFF) {   // falling apart
        if (!collapse(m, x)) return;
        add_points(m, x, 0x30);
        field(m, ram_obj_id, x) = 0x06;
        m.ram[ram_07F3] = 0x02;
        boss_death(m, x, 0x00, m.cpu.y);
        return;
    }
    if (m.ram[ram_07F3] == 0x01) return;
    boss_death(m, x, 0x00, 0x06);
    if (field(m, ram_obj_066A, x) & 0xF0) {
        boss_damage(m, x, 0x01);
        lose_vertebra(m, x);
    }
    if (m.ram[ram_hp_boss] == 0) {
        play_sound(m, con_dmc_boss_death);
        return fall_apart(m);
    }
    clamp_06(m, x);
    picture_by_way(m, x, 0x9A);
    if (script_of(m, x) != 0) return;
    set_script(m, x, m.ram[ram_random] < 0xA0 ? 0x24 : 0x26);
}

void intro_2D(Machine& m, uint8_t x) {   // ofs_063_B046_2D: a vertebra
    field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
    touch_damage(m, x);
    vertebra(m, x);
}

void intro_26(Machine& m, uint8_t x) {   // ofs_063_B49F_26: a bone, breaking when shown
    uint8_t y = field(m, ram_obj_config, x);
    if (field(m, ram_obj_flags, y) & (con_obj_flag_08 | con_obj_flag_not_visible)) return;
    if (script_of(m, x) == 0) {
        play_sound(m, con_sfx_destroy_block);
        field(m, ram_obj_type, x) = con_obj_type_0E;
        field(m, ram_obj_anim_id, x) = 0x18;
        field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
        return set_script(m, x, 0x55);
    }
    if (field(m, ram_obj_pos_Y_lo, x) >= 0xF8) boss_clear_object(m, x);
}

// --- 0D: Dracula (and 24, 25, 29) -------------------------------------------------------------

void reset_0D(Machine& m, uint8_t x) {   // sub_B562
    field(m, ram_obj_config, x) = 0;
    field(m, ram_061D_obj, x) = 0;
    field(m, ram_obj_0634, x) = 0;
}

void dracula(Machine& m, uint8_t x);

void fight_0D(Machine& m, uint8_t x) {   // ofs_042_B4EF_0D
    if (m.ram[ram_07EC] != 0) return dracula(m, x);
    if (m.ram[ram_0078_flag] == 0) {
        field(m, ram_obj_config, x) = 0x3C;
        field(m, ram_obj_facing, x) = 0x01;
        field(m, ram_obj_pos_Y_lo, x) = 0xA8;
        return prepare_animation(m, x, con_obj_type_10, 0x44);
    }
    if (field(m, ram_obj_config, x) != 0) {
        field(m, ram_obj_config, x)--;
        return;
    }
    field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
    if (script_of(m, x) == 0) {
        uint8_t y = create_object(m, x, 0x25, 0x0D).y;   // its hit box
        field(m, ram_obj_ai_script, y) = 0x80;
        field(m, ram_obj_flags, y) = con_obj_flag_08 | con_obj_flag_20 | con_obj_flag_40 | con_obj_flag_not_visible;
        field(m, ram_obj_config, y) = x;
        field(m, ram_obj_anim_id, y) = 0x02;
        field(m, ram_obj_hp, y) = 0x40;
        field(m, ram_obj_hp, x) = 0x40;
        return set_script(m, x, 0xD1);
    }
    if (field(m, ram_obj_ai_subscript, x) != 0x07) return;
    end_fight_start(m);
    reset_0D(m, x);
    field(m, ram_obj_ai_script, x) = 0;
}

void intro_25(Machine& m, uint8_t x) {   // ofs_063_B56E_25: Dracula's hit box
    field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_20 | con_obj_flag_40 | con_obj_flag_not_visible;
    field(m, ram_obj_anim_id, x) = 0x02;
    uint8_t y = field(m, ram_obj_config, x);
    if (field(m, ram_obj_config, y) < 0x03) {
        boss_damage(m, x, 0x01);
        if (m.ram[ram_hp_boss] == 0) return boss_clear_object(m, x);
    }
    field(m, ram_obj_066A, x) = 0;
    y = field(m, ram_obj_config, x);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, y) - 0x10);
    field(m, ram_obj_pos_X_lo, x) = field(m, ram_obj_pos_X_lo, y);
    field(m, ram_obj_0658_damage_type, x) = field(m, ram_obj_0658_damage_type, y);
}

void face_player_0D(Machine& m, uint8_t x) {   // sub_B885
    field(m, ram_obj_facing, x) = m.ram[ram_plr_pos_X_lo] >= field(m, ram_obj_pos_X_lo, x) ? 0x00 : 0x01;
}

// Dracula's teleporting a column at a time (ram_obj_0646 the target
// column, stun_timer the way): column when it gets past it.
enum class Step { moving, column, done };
Step step_across(Machine& m, uint8_t x) {
    uint8_t px;
    bool passed;
    if (field(m, ram_obj_stun_timer, x)) {
        px = field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) - 0x10);
        uint8_t col = px & 0xF0;
        if (col == field(m, ram_obj_0646, x)) return Step::moving;
        passed = col < field(m, ram_obj_0646, x);
    } else {
        px = field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) + 0x10);
        uint8_t col = px & 0xF0;
        if (col == field(m, ram_obj_0646, x)) return Step::moving;
        passed = col >= field(m, ram_obj_0646, x);
    }
    return passed ? Step::column : Step::done;
}

void intro_0D_alive(Machine& m, uint8_t x) {   // loc_B6A1
    field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
    field(m, ram_obj_0658_damage_type, x) = 0x30;
    uint8_t phase = field(m, ram_obj_config, x);
    if (phase <= 0x01) {
        if (phase == 0x01 && field(m, ram_061D_obj, x) != 0) {
            field(m, ram_061D_obj, x)--;
            return;
        }
        if (script_of(m, x) == 0) {
            face_player_0D(m, x);
            return set_script(m, x, 0xD2);
        }
        uint8_t step = field(m, ram_obj_ai_subscript, x);
        if (step == 0x07) {   // fireballs
            if (phase == 0) {
                m.ram[ram_0017_t00D] = 0x01;
                do {
                    uint8_t y = create_object(m, x, 0x24, 0x00).y;
                    field(m, ram_obj_config, y) = 0;
                    field(m, ram_061D_obj, y) = m.ram[ram_0017_t00D];
                    field(m, ram_obj_flags, y) = con_obj_flag_20 | con_obj_flag_40;
                    field(m, ram_obj_ai_script, y) = 0x80;
                    field(m, ram_obj_pos_Y_lo, y) = 0xC0;
                } while (!(--m.ram[ram_0017_t00D] & 0x80));
                return;
            }
            uint8_t y = create_object(m, x, 0x24, 0x00).y;
            field(m, ram_obj_config, y) = 0x01;
            field(m, ram_061D_obj, y) = 0;
            field(m, ram_obj_flags, y) = con_obj_flag_20 | con_obj_flag_40;
            field(m, ram_obj_ai_script, y) = 0x80;
            field(m, ram_obj_pos_Y_lo, y) = 0xC0;
            return;
        }
        if (step == 0x0D) {
            field(m, ram_obj_config, x)++;
            field(m, ram_061D_obj, x) = phase == 0 ? 0x30 : 0x20;
            field(m, ram_obj_ai_script, x) = 0x80;
        }
        return;
    }
    if (phase == 0x02) {   // the next place picked
        if (field(m, ram_061D_obj, x) != 0) {
            field(m, ram_061D_obj, x)--;
            return;
        }
        field(m, ram_061D_obj, x) = field(m, ram_obj_pos_X_lo, x);
        field(m, ram_obj_0646, x) = field(m, ram_obj_pos_X_lo, x) & 0xF0;
        field(m, ram_obj_stun_timer, x) = 0;
        field(m, ram_obj_ai_subscript, x) = 0;
        if (m.read(uint16_t(lbl::tbl_B8A1 + field(m, ram_obj_0634, x))) < field(m, ram_061D_obj, x)) field(m, ram_obj_stun_timer, x)++;
        field(m, ram_obj_config, x)++;
        return;
    }
    field(m, ram_obj_0658_damage_type, x) = 0;
    if (phase == 0x03) {   // stepping columns out to it
        if (field(m, ram_05D8_obj, x) != 0) {
            field(m, ram_05D8_obj, x)--;
            return;
        }
        Step s = step_across(m, x);
        if (s == Step::column) {   // bra_B7BF
            field(m, ram_obj_pos_X_lo, x) = field(m, ram_061D_obj, x);
            if (++field(m, ram_obj_ai_subscript, x) == 0x04) {
                field(m, ram_obj_ai_subscript, x) = 0;
                if (m.read(uint16_t(lbl::tbl_B8A1 + field(m, ram_obj_0634, x))) == field(m, ram_obj_0646, x)) {
                    field(m, ram_obj_config, x)++;
                    return;
                }
                m.ram[ram_0000_t0F8] = field(m, ram_obj_stun_timer, x) ? 0xF0 : 0x10;
                field(m, ram_obj_0646, x) = (field(m, ram_obj_0646, x) + m.ram[ram_0000_t0F8]) & 0xF0;
            }
        }
        field(m, ram_05D8_obj, x) = 0;
        return;
    }
    face_player_0D(m, x);   // bra_B805: and back
    if (field(m, ram_05D8_obj, x) != 0) {
        field(m, ram_05D8_obj, x)--;
        return;
    }
    Step s = step_across(m, x);
    if (s == Step::column) {   // bra_B83E
        field(m, ram_obj_pos_X_lo, x) = field(m, ram_061D_obj, x);
        if (++field(m, ram_obj_ai_subscript, x) == 0x04) {
            field(m, ram_obj_ai_subscript, x) = 0;
            if ((field(m, ram_061D_obj, x) & 0xF0) == field(m, ram_obj_0646, x)) {
                field(m, ram_obj_config, x) = 0;
                field(m, ram_obj_0634, x) = (field(m, ram_obj_0634, x) + 1) & 0x07;
                return;
            }
            m.ram[ram_0000_t0F9] = field(m, ram_obj_stun_timer, x) ? 0xF0 : 0x10;
            field(m, ram_061D_obj, x) = uint8_t(field(m, ram_061D_obj, x) + m.ram[ram_0000_t0F9]);
            return;
        }
    }
    field(m, ram_05D8_obj, x) = 0;
}

void intro_0D(Machine& m, uint8_t x) {   // ofs_063_B5AC_0D
    m.ram[ram_00BB_table_index] = 0;
    m.ram[ram_00BA] = 0;
    if (m.ram[ram_07EC] != 0) return dracula(m, x);
    clink(m, x);
    if (m.ram[ram_hp_boss] != 0) return intro_0D_alive(m, x);
    if (m.ram[ram_07ED] == 0) {   // beaten: his head off, the body in pieces
        m.ram[ram_07EE] = 0;
        m.ram[ram_0017_t00C] = 0x06;
        uint8_t y = field(m, ram_obj_id, x);
        do {
            y = create_object(m, x, 0x0D, y).y;
            field(m, ram_obj_config, y) = m.ram[ram_0017_t00C];
            field(m, ram_obj_ai_script, y) = 0xDE;
            field(m, ram_obj_flags, y) = con_obj_flag_20 | con_obj_flag_40;
            field(m, ram_obj_type, y) = con_obj_type_10;
            field(m, ram_obj_ai_subscript, y) = 0;
            m.ram[ram_0016_t012_object_index] = y;
            uint8_t k = uint8_t(m.ram[ram_0017_t00B] - 1);
            m.ram[ram_0015_t007_animation] = m.read(uint16_t(lbl::tbl_B895_animation + k));
            field(m, ram_obj_stun_timer, y) = m.read(uint16_t(lbl::tbl_B89B + k));
            field(m, ram_obj_anim_id, y) = m.ram[ram_0015_t007_animation];
            m.ram[ram_07EE]++;
        } while (--m.ram[ram_0017_t00B] != 0);
        field(m, ram_obj_config, x) = m.ram[ram_0017_t00B];
        field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) - 0x10);
        field(m, ram_obj_ai_script, x) = 0x80;
        field(m, ram_obj_anim_id, x) = 0xF0;
        field(m, ram_obj_type, x) = con_obj_type_10;
        field(m, ram_obj_flags, x) = con_obj_flag_20;
        m.ram[ram_07ED]++;
        play_sound(m, con_dmc_boss_death);
        return play_sound(m, con_sfx_43);
    }
    if (field(m, ram_obj_config, x) != 0) {   // bra_B684: a piece, gone off screen
        uint8_t py = field(m, ram_obj_pos_Y_lo, x) & 0xF8;
        uint8_t px = field(m, ram_obj_pos_X_lo, x) & 0xF8;
        if (py != 0 && py != 0xF8 && px != 0 && px != 0xF8) return;
        m.ram[ram_07EE]--;
        return boss_clear_object(m, x);
    }
    uint8_t py = uint8_t(field(m, ram_obj_pos_Y_lo, x) - 1);   // the head rising
    if (py >= 0x80) {
        field(m, ram_obj_pos_Y_lo, x) = py;
        return;
    }
    if (m.ram[ram_07EE] != 0) return;
    m.ram[ram_07EC]++;   // the second form
    m.ram[ram_07F3] = 0x80;
    m.ram[ram_hp_boss] = 0x40;
    field(m, ram_obj_hp, x) = 0x40;
    field(m, ram_obj_0646, x) = 0;
    reset_0D(m, x);
    add_points(m, x, 0x30);
}

void intro_24(Machine& m, uint8_t x) {   // ofs_063_B8A9_24: a fire pillar
    if (m.ram[ram_hp_boss] == 0) return boss_clear_object(m, x);
    field(m, ram_obj_0658_damage_type, x) = 0;
    clear_speed(m, x);
    if (script_of(m, x) == 0) {
        if (field(m, ram_obj_config, x) != 0) {
            field(m, ram_obj_pos_X_lo, x) = m.ram[ram_plr_pos_X_lo];
            return set_script(m, x, 0xD3);
        }
        uint8_t px = field(m, ram_obj_pos_X_lo, x);
        uint8_t plr = m.ram[ram_plr_pos_X_lo];
        uint8_t place;
        if (plr < px) {   // halfway (one each side)
            m.ram[ram_0000_t0FA_pos_X_lo] = uint8_t(px - plr) >> 1;
            place = field(m, ram_061D_obj, x) == 0 ? uint8_t(plr - m.ram[ram_0000_t0FA_pos_X_lo]) : uint8_t(plr + m.ram[ram_0000_t0FB_pos_X_lo]);
        } else {
            m.ram[ram_0000_t0FB_pos_X_lo] = uint8_t(plr - px) >> 1;
            place = field(m, ram_061D_obj, x) != 0 ? uint8_t(plr - m.ram[ram_0000_t0FA_pos_X_lo]) : uint8_t(plr + m.ram[ram_0000_t0FB_pos_X_lo]);
        }
        field(m, ram_obj_pos_X_lo, x) = (place & 0xF0) | 0x08;
        return set_script(m, x, 0xD4);
    }
    if (m.ram[ram_invinc_timer] != 0 || field(m, ram_obj_ai_subscript, x) < 0x04) return;
    m.ram[ram_0000_t0FC] = distance(m.ram[ram_plr_pos_X_lo], field(m, ram_obj_pos_X_lo, x));
    if (m.ram[ram_0000_t0FC] >= (field(m, ram_obj_config, x) ? 0x10 : 0x08)) return;
    uint8_t k = uint8_t(field(m, ram_obj_anim_id, x) - 0x98) >> 1;
    m.ram[ram_0000_t0FD_hitbox_Y] = m.read(uint16_t(lbl::tbl_B95A_hitbox_Y + k));
    if (distance(field(m, ram_obj_pos_Y_lo, x), m.ram[ram_plr_pos_Y_lo]) >= m.ram[ram_0000_t0FD_hitbox_Y]) return;
    m.ram[ram_0081_damage_type] = 0x30;
}

// The second form (ram_07EC 1: the monster and its parts 0D, config 1-5)
// and the last (2: the giant, loc_BD5F).

void set_picture(Machine& m, uint8_t i, uint8_t anim) {   // sub_BBCB / sub_BBD4
    field(m, ram_obj_anim_id, i) = anim;
    field(m, ram_obj_type, i) = con_obj_type_10;
}

void blink_picture(Machine& m, uint8_t x, uint8_t anim) {   // sub_BBDD: shown 1 frame of 4
    field(m, ram_obj_anim_id, x) = (field(m, ram_obj_0634, x) & 0x03) ? 0xF0 : anim;
}

bool count_down(Machine& m, uint8_t x) {   // sub_BBED: the 16-bit timer (061D:0634) on; false at 0
    if ((field(m, ram_061D_obj, x) | field(m, ram_obj_0634, x)) == 0) return false;
    if (field(m, ram_obj_0634, x)-- == 0) field(m, ram_061D_obj, x)--;
    return true;
}

uint8_t part_look(Machine& m, uint8_t x) {   // sub_BCAB
    uint8_t k = field(m, ram_obj_config, x);
    field(m, ram_obj_facing, x) = m.read(uint16_t(lbl::tbl_BD4D_facing + k));
    return m.read(uint16_t(lbl::tbl_BD47_animation + k));
}

void attach_part(Machine& m, uint8_t x) {   // sub_BC86: at its place on the body (05D8)
    uint16_t at = uint16_t(lbl::tbl_BD3B_pos_XY_lo + uint8_t(field(m, ram_obj_config, x) * 2));
    m.ram[ram_0000_t0FF_pos_X_lo] = m.read(at);
    m.ram[ram_0001_t049_pos_Y_lo] = m.read(uint16_t(at + 1));
    uint8_t y = field(m, ram_05D8_obj, x);
    field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, y) + m.ram[ram_0000_t0FF_pos_X_lo]);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, y) + m.ram[ram_0001_t049_pos_Y_lo]);
}

void fall_off(Machine& m, uint8_t x) {   // loc_BC09: a part falling
    field(m, ram_obj_066A, x) = 0;
    field(m, ram_obj_0658_damage_type, x) = 0;
    field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
    uint16_t at = uint16_t(lbl::tbl_BD2F_spd_X + uint8_t(field(m, ram_obj_config, x) * 2));
    field(m, ram_obj_spd_X_fr, x) = m.read(at);
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(at + 1));
    set_script(m, x, 0xDD);
}

// sub_BC2C: fallen: on the floor, crumbling; when all are gone the last
// form. C: crumbled.
bool landed(Machine& m, uint8_t x) {
    field(m, ram_obj_066A, x) = 0;
    field(m, ram_obj_0658_damage_type, x) = 0;
    if (field(m, ram_obj_ai_subscript, x) == 0 && block_at_object(m, x, 0x00, 0x08) != 0) {
        field(m, ram_obj_ai_subscript, x)++;
        prepare_animation(m, x, con_obj_type_0E, 0x08);
        field(m, ram_obj_flags, x) = con_obj_flag_40;
    }
    if (field(m, ram_obj_ai_subscript, x) != 0x06) return false;
    m.ram[ram_07ED] &= uint8_t(m.read(uint16_t(lbl::tbl_BD13 + field(m, ram_obj_config, x))) ^ 0xFF);
    if (m.ram[ram_07ED] == 0) {
        play_sound(m, con_music_big_battle_2);
        m.ram[ram_07EC]++;
        m.ram[ram_07F3] = 0x80;
        m.ram[ram_07EE] = 0;
        m.ram[ram_07EF] = 0;
        palette(m, x, 0);
    }
    return true;
}

// loc_BABE: a part of the second form.
void part_0D(Machine& m, uint8_t x) {
    if (m.ram[ram_07F3] & 0x80) {   // appearing
        field(m, ram_obj_0646, x) = 0;
        attach_part(m, x);
        count_down(m, x);
        return blink_picture(m, x, part_look(m, x));
    }
    field(m, ram_obj_flags, x) = con_obj_flag_20;
    if (m.ram[ram_07F3] == 0x01) {   // the body beaten: falling off
        field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
        if (script_of(m, x) != 0x5D) return fall_off(m, x);
        if (landed(m, x)) boss_clear_object(m, x);
        return;
    }
    attach_part(m, x);
    if (field(m, ram_obj_hp, x) == 0) {
        if (field(m, ram_obj_066A, x) & 0xF0) play_sound(m, con_sfx_28);
    } else {
        boss_damage_part(m, x, 0x04);
        if (field(m, ram_obj_hp, x) == 0) {
            play_sound(m, con_dmc_7A);
        } else if (field(m, ram_obj_066A, x) != 0) {   // sub_BBAC: all parts flash with it
            for (uint8_t y = 0x01; y != 0x0D; y++) {
                if (field(m, ram_obj_id, y) != 0x0D) continue;
                field(m, ram_obj_066A, y) = 0;
                field(m, ram_obj_068E, y) = field(m, ram_obj_068E, x);
            }
        }
    }
    field(m, ram_obj_066A, x) = 0;   // loc_BB23
    if (field(m, ram_obj_hp, x) == 0) {
        field(m, ram_obj_anim_id, x) = uint8_t(part_look(m, x) + 0x04);
        return;
    }
    switch (field(m, ram_obj_0646, x)) {
    case 0: {
        field(m, ram_obj_anim_id, x) = part_look(m, x);
        field(m, ram_obj_0646, x)++;
        uint16_t at = uint16_t(lbl::tbl_BD53 + uint8_t((field(m, ram_obj_config, x) & 0x03) * 2));   // loc_BB98
        field(m, ram_obj_0634, x) = m.read(at);
        field(m, ram_061D_obj, x) = m.read(uint16_t(at + 1));
        return;
    }
    case 1:
        if (count_down(m, x)) return;
        field(m, ram_obj_0634, x) = 0x08;
        field(m, ram_obj_anim_id, x) = uint8_t(part_look(m, x) + 0x02);
        field(m, ram_obj_0646, x)++;
        return;
    case 2: {
        if (--field(m, ram_obj_0634, x) != 0) return;
        field(m, ram_obj_0634, x) = 0x40;
        uint8_t y = create_object(m, x, 0x29, 0x00).y;
        field(m, ram_obj_ai_script, y) = 0xDF;
        field(m, ram_obj_ai_subscript, y) = 0;
        field(m, ram_obj_flags, y) = con_obj_flag_20 | con_obj_flag_40;
        field(m, ram_obj_0646, x)++;
        return;
    }
    default:
        if (--field(m, ram_obj_0634, x) != 0) return;
        field(m, ram_obj_0646, x) = 0;
        field(m, ram_obj_anim_id, x) = part_look(m, x);
    }
}

// loc_B963: the second form's body.
void second_form(Machine& m, uint8_t x) {
    if (field(m, ram_obj_config, x) != 0) return part_0D(m, x);
    if (m.ram[ram_07F3] & 0x80) {   // appearing
        if (field(m, ram_obj_0646, x) == 0) {
            field(m, ram_obj_066A, x) = 0;
            field(m, ram_obj_0658_damage_type, x) = 0;
            m.ram[ram_chr_bank______5129] = con__chr_bank + 0x32;
            m.ram[ram_chr_bank_5126_512A] = con__chr_bank + 0x33;
            m.ram[ram_chr_bank_5122] = con__chr_bank + 0x34;
            m.ram[ram_chr_bank_5123] = con__chr_bank + 0x35;
            x = call_x(m, x, chr_sprite_banks);
            x = call_x(m, x, chr_5124_to_512B);
            set_picture(m, x, 0xF0);
            m.ram[ram_0017_t00E] = 0x05;
            uint8_t y = m.cpu.y;
            do {
                y = create_object(m, x, 0x0D, y).y;
                field(m, ram_05D8_obj, y) = x;
                field(m, ram_obj_config, y) = m.ram[ram_0017_t00E];
                set_picture(m, y, 0xF0);
                field(m, ram_obj_ai_script, y) = 0x80;
                field(m, ram_obj_0634, y) = m.ram[ram_0017_t00E];
                field(m, ram_061D_obj, y) = 0x01;
                field(m, ram_obj_flags, y) = con_obj_flag_20;
                field(m, ram_obj_hp, y) = 0x0D;
            } while (--m.ram[ram_0017_t00E] != 0);
            field(m, ram_obj_0634, x) = 0;
            field(m, ram_061D_obj, x) = 0x01;
            field(m, ram_obj_0646, x)++;
            field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
            m.ram[ram_hp_boss] = 0x40;
            field(m, ram_obj_hp, x) = 0x40;
            return play_sound(m, con_music_big_battle_1);
        }
        blink_picture(m, x, 0xD2);
        if (count_down(m, x)) return;
        set_picture(m, x, 0xD2);
        end_fight_start(m);
        for (uint8_t k = 1; k <= 5; k++) field(m, ram_obj_0658_damage_type, uint8_t(x + k)) = 0x30;
        return;
    }
    field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;   // loc_BA13
    if (m.ram[ram_hp_boss] == 0) {
        m.ram[ram_07F3] = 0x01;
        if (script_of(m, x) == 0x5D) {
            landed(m, x);
            return;
        }
        add_points(m, x, 0x40);
        play_sound(m, con_dmc_boss_death);
        m.ram[ram_07ED] = 0x3F;   // loc_BC04
        return fall_off(m, x);
    }
    field(m, ram_obj_spd_X_lo, x) = 0x00;
    field(m, ram_obj_spd_X_fr, x) = 0x60;
    uint8_t target = m.read(uint16_t(lbl::tbl_BD1B_pos_X_lo + (field(m, ram_obj_0646, x) & 0x0F)));
    if (target == 0xFF) target = m.ram[ram_plr_pos_X_lo];
    m.ram[ram_0000_t0FE_pos_X_lo] = uint8_t(target - field(m, ram_obj_pos_X_lo, x));
    if (target < field(m, ram_obj_pos_X_lo, x)) {
        m.ram[ram_0000_t0FE_pos_X_lo] = uint8_t(-m.ram[ram_0000_t0FE_pos_X_lo]);
        field(m, ram_obj_spd_X_lo, x) = 0xFF;
        field(m, ram_obj_spd_X_fr, x) = 0xA0;
    }
    if (m.ram[ram_0000_t0FE_pos_X_lo] < 0x04) field(m, ram_obj_0646, x) = (field(m, ram_obj_0646, x) + 1) & 0xF3;
    if (!count_down(m, x)) {
        field(m, ram_obj_0646, x) = (field(m, ram_obj_0646, x) + 0x10) & 0x3F;
        uint8_t k = (field(m, ram_obj_0646, x) & 0xF0) >> 3;
        field(m, ram_obj_0634, x) = m.read(uint16_t(lbl::tbl_BD1F + k));
        field(m, ram_061D_obj, x) = m.read(uint16_t(lbl::tbl_BD1F + k + 1));
        field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_BD27_spd_Y + k));
        field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_BD27_spd_Y + k + 1));
    }
    field(m, ram_obj_pos_Y_lo, x) = clamp(field(m, ram_obj_pos_Y_lo, x), 0x30, 0x7F);
}

void palette(Machine& m, uint8_t x, uint8_t a) {   // sub_BF6B_bg_and_spr_palette
    m.cpu.x = x;
    // sub_E5A0: bank $8A's scene palettes (A = which), bank $92 after.
    in_bank_then(m, 0x8A, [a](Machine& mm) { mm.cpu.a = rc::nz(mm.cpu, a); scene_palettes(mm); }, 0x92);
}

// loc_BD5F: the last form: drawn into the background (14 rows of
// tbl_BF6E, two a frame), its palette faded in; then its parts.
void last_form(Machine& m, uint8_t x) {
    if (!(m.ram[ram_07F3] & 0x80)) {   // loc_BE67
        if (field(m, ram_obj_config, x) != 0) {   // a hand: popping up in turn (tbl_BF55)
            field(m, ram_obj_0658_damage_type, x) = 0;
            if (m.ram[ram_07F3] == 0 && !count_down(m, x)) {
                field(m, ram_obj_facing, x) = 0;
                uint8_t k = m.read(uint16_t(lbl::tbl_BF55 + m.ram[ram_07F1]));
                if (k == 0x01) field(m, ram_obj_facing, x) = k;
                m.ram[ram_0010_t024_pos_X_lo] = m.read(uint16_t(lbl::tbl_BF5D_pos_X_lo + k));
                m.ram[ram_0011_t01B_pos_Y_lo] = m.read(uint16_t(lbl::tbl_BF60_pos_Y_lo + k));
                set_picture(m, x, m.read(uint16_t(lbl::tbl_BF63 + k)));
                field(m, ram_obj_ai_script, x) = 0xE0;
                field(m, ram_obj_ai_subscript, x) = 0;
                field(m, ram_obj_pos_X_lo, x) = m.ram[ram_0010_t024_pos_X_lo];
                field(m, ram_obj_pos_Y_lo, x) = m.ram[ram_0011_t01B_pos_Y_lo];
                m.ram[ram_07F1] = (m.ram[ram_07F1] + 1) & 0x07;
                field(m, ram_obj_0634, x) = 0xC0;
                field(m, ram_061D_obj, x) = 0;
                field(m, ram_obj_flags, x) = con_obj_flag_20;
            }
            if (m.ram[ram_07F3] == 0x01) boss_clear_object(m, x);
            return;
        }
        if (m.ram[ram_07F3] == 0x01) {   // beaten: fading out
            if (--m.ram[ram_07EF] != 0) return;
            palette(m, x, m.ram[ram_07EE]);
            if (m.ram[ram_07EE] >= 0x08) {
                m.ram[ram_07EE] -= 0x08;
                m.ram[ram_07EF] = 0x08;
                return;
            }
            if (m.ram[ram_07F0] != 0x02) return;
            add_points(m, x, 0x80);
            m.ram[ram_07F3] = 0x02;
            boss_death(m, x, 0x00, m.cpu.y);
            return;
        }
        if (field(m, ram_061D_obj, x) != 0) {   // flashing from a hit
            uint8_t a = (field(m, ram_061D_obj, x) & 0x04) ? 0x28 : 0x20;
            if (--field(m, ram_061D_obj, x) == 0) a = 0x18;
            palette(m, x, a);
        } else {
            boss_damage(m, x, 0x03);
            boss_death(m, x, 0x00, m.cpu.y);
            if (m.ram[ram_07F3] != 0) {
                m.ram[ram_07EE] = 0x18;
                m.ram[ram_07EF] = 0x01;
            }
            if (field(m, ram_obj_066A, x) != 0) field(m, ram_061D_obj, x) = 0x20;
        }
        field(m, ram_obj_066A, x) = 0;   // loc_BF4C
        field(m, ram_obj_0658_damage_type, x) = 0;
        return;
    }
    field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_not_visible;
    if (m.ram[ram_07ED] < 0x0E) {
        m.ram[ram_0004_t018_loop_counter] = 0x02;
        m.ram[ram_0016_t013_save_X] = x;
        do {
            m.ram[ram_0000_t107] = 0;
            uint16_t at = uint16_t(0x214A + (m.ram[ram_07ED] << 5));
            m.ram[ram_ppu_address_lo] = uint8_t(at);
            m.ram[ram_ppu_address_hi] = uint8_t(at >> 8);
            open_record(m, con_buf_mode_01);
            uint8_t y = m.ram[ram_07EE];
            auto put = [&](uint8_t v) {   // sub_BF66
                m.ram[ram_0000_t107]++;
                write_byte_to_buffer_at(m, m.cpu.x, v);
            };
            do {
                uint8_t v = m.read(uint16_t(lbl::tbl_BF6E + y));
                if (v >= 0xC0) {   // a run of blanks
                    m.ram[ram_0003_t019_loop_counter] = v & 0x0F;
                    do put(0x00);
                    while (--m.ram[ram_0003_t019_loop_counter] != 0);
                } else {
                    put(v);
                }
                y++;
            } while (m.ram[ram_0000_t107] != 0x0C);
            m.ram[ram_07EE] = y;
            m.ram[ram_07ED]++;
            close_buffer(m);
        } while (--m.ram[ram_0004_t018_loop_counter] != 0);
        if (m.ram[ram_07ED] >= 0x0E) {
            m.ram[ram_07EE] = 0;
            m.ram[ram_07EF] = 0x08;
        }
        return;
    }
    if (--m.ram[ram_07EF] != 0) return;
    palette(m, x, m.ram[ram_07EE]);
    uint8_t next = uint8_t(m.ram[ram_07EE] + 0x08);
    if (next < 0x20) {
        m.ram[ram_07EE] = next;
        m.ram[ram_07EF] = 0x08;
        return;
    }
    m.ram[ram_chr_bank_5123] = con__chr_bank + 0x31;   // shown: the fight
    x = call_x(m, x, chr_sprite_banks);
    for (uint16_t a : {ram_07F3, ram_07F1, ram_07F0, ram_07EE, ram_07ED}) m.ram[a] = 0;
    field(m, ram_obj_config, x) = 0;
    field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_not_visible;
    field(m, ram_obj_pos_X_lo, x) = 0x80;
    field(m, ram_obj_pos_Y_lo, x) = 0x60;
    m.ram[ram_hp_boss] = 0x40;
    field(m, ram_obj_hp, x) = 0x40;
    uint8_t y = create_object(m, x, 0x0D, m.cpu.y).y;   // a hand
    field(m, ram_obj_config, y) = 0x01;
    m.ram[ram_0017_t00F] = 0x01;
    field(m, ram_obj_flags, y) = con_obj_flag_08 | con_obj_flag_not_visible;
    do {
        y = create_object(m, x, 0x8A, y).y;
        field(m, ram_obj_ai_script, y) = 0x80;
        field(m, ram_obj_ai_subscript, y) = 0;
        field(m, ram_obj_0646, y) = 0;
        field(m, ram_obj_0634, y) = m.ram[ram_0017_t00F] ? 0x04 : 0x00;
        field(m, ram_obj_flags, y) = con_obj_flag_20 | con_obj_flag_40;
    } while (!(--m.ram[ram_0017_t00F] & 0x80));
}

void dracula(Machine& m, uint8_t x) {   // loc_B5B7
    m.ram[ram_00BA] = 0x03;
    m.ram[ram_00BC_data_index] = uint8_t(m.ram[ram_07EC] - 1);
    if (m.ram[ram_07EC] == 0x01) return second_form(m, x);
    last_form(m, x);
}

void handler_29(Machine& m, uint8_t x) {   // ofs_042_BCB8_29 / ofs_063: the form's falling rock
    if (m.ram[ram_07F3] == 0x01 && m.ram[ram_07EC] == 0x02) return boss_clear_object(m, x);   // (unused)
    field(m, ram_obj_0658_damage_type, x) = 0x30;
    if (m.ram[ram_07EC] != 0x01) {   // (unused) gone at the screen's edge
        auto edge = [](uint8_t v) { v &= 0xF8; return v == 0 || v == 0xF8; };
        if (edge(field(m, ram_obj_pos_Y_lo, x)) || edge(field(m, ram_obj_pos_X_lo, x))) boss_clear_object(m, x);
        return;
    }
    if (field(m, ram_obj_ai_subscript, x) != 0x05) return;
    if (block_at_object(m, x, 0x00, 0x08) == 0) return;
    play_sound(m, con_sfx_0A);
    field(m, ram_obj_pos_Y_lo, x) = (field(m, ram_obj_pos_Y_lo, x) & 0xF0) | 0x08;
    field(m, ram_obj_ai_subscript, x)++;
}

// --- 1A / 28: pieces of rubble ------------------------------------------------------------------

void rubble_done(Machine& m, uint8_t x) {   // bra_89C8: gone in some stages when done
    if (field(m, ram_obj_ai_subscript, x) != 0x0D) return;
    uint8_t stage = m.ram[ram_blk_id_hi];
    if (stage == 0x0A || stage == 0x0B || (stage == 0x03 && m.ram[ram_blk_id_lo] == 0x04)) boss_clear_object(m, x);
}

void handler_28(Machine& m, uint8_t x) {   // ofs_042_898B_28
    if (script_of(m, x) == 0x5C) return rubble_done(m, x);
    field(m, ram_obj_spr_A, x) = 0;
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + 0x10);
    prepare_animation(m, x, con_obj_type_0E, 0x08);
    set_script(m, x, 0xDC);
}

void handler_1A(Machine& m, uint8_t x) {   // ofs_042_89B3_1A
    if (script_of(m, x) == 0x30) return rubble_done(m, x);
    prepare_animation(m, x, con_obj_type_0E, 0x08);
    set_script(m, x, 0x30);
}

void nothing(Machine&, uint8_t) {}   // ofs_042_8230_00_RTS

struct Handler {
    uint16_t at;
    void (*run)(Machine&, uint8_t);
};

// tbl_8178 / tbl_81D4's entries in this bank.
constexpr Handler kHandlers[] = {
    {0x8230, nothing},     {0x898B, handler_28}, {0x89B3, handler_1A}, {0xA14F, fight_01}, {0xA193, intro_22},
    {0xA1F5, intro_01},    {0xA44B, intro_11},   {0xA4C9, fight_02},   {0xA530, intro_1F}, {0xA584, intro_20},
    {0xA5DF, intro_02},    {0xA803, intro_12},   {0xA87F, intro_13},   {0xA931, fight_04}, {0xA992, intro_04},
    {0xABAF, fight_05},    {0xAC01, intro_21},   {0xAC3D, intro_05},   {0xAEBB, intro_17}, {0xAEE9, fight_06},
    {0xAF86, intro_06},    {0xB046, intro_2D},   {0xB49F, intro_26},   {0xB4EF, fight_0D}, {0xB56E, intro_25},
    {0xB5AC, intro_0D},    {0xB8A9, intro_24},   {0xBCB8, handler_29},
};

}  // namespace

bool run_handler(Machine& m, uint8_t x, uint16_t at) {
    for (const Handler& h : kHandlers) {
        if (h.at != at) continue;
        h.run(m, x);
        return true;
    }
    return false;
}

}  // namespace game::objects::boss
