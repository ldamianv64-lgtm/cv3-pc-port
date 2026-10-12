// The scripts' basic steps: script flow, timers, flags, looks, moving and
// waiting for the player (bank_96.asm $80xx-$83xx and the helpers they share).
//
// The script interpreter and the opcode list: ai_script.cpp.
#include "game/ai_internal.h"
#include "game/randomizer.h"

namespace game::objects::ai {

uint8_t& field(Machine& m, uint16_t base, uint8_t x) { return m.ram[base + x]; }

void next(Machine& m, uint8_t x) { field(m, ram_obj_ai_subscript, x)++; }

void set_flags(Machine& m, uint8_t x, uint8_t f) { field(m, ram_obj_flags, x) |= f; }
void clear_flags(Machine& m, uint8_t x, uint8_t f) { field(m, ram_obj_flags, x) &= uint8_t(~f); }

// sub_8E36_delete_object.
void delete_object(Machine& m, uint8_t x) {
    field(m, ram_obj_id, x) = 0;
    field(m, ram_obj_anim_id, x) = 0;
}

// sub_8230_set_facing_towards_player.
void face_player(Machine& m, uint8_t x) {
    if (wide::margin(m) != 0) {
        field(m, ram_obj_facing, x) = wide::object_x(m, x) < m.ram[ram_plr_pos_X_lo] ? 0 : 1;
        return;
    }
    field(m, ram_obj_facing, x) = field(m, ram_obj_pos_X_lo, x) < m.ram[ram_plr_pos_X_lo] ? 0 : 1;
}

bool player_right_of(Machine& m, uint8_t x) {
    if (wide::margin(m) != 0) return m.ram[ram_plr_pos_X_lo] >= wide::object_x(m, x);
    return m.ram[ram_plr_pos_X_lo] >= field(m, ram_obj_pos_X_lo, x);
}

// A screen away, for the original's corrections (none with widescreen gameplay).
bool across(Machine& m, uint8_t x) { return wide::margin(m) == 0 && (field(m, ram_obj_flags, x) & con_obj_flag_01); }

// sub_FEC8_clear_XY_speed.
void clear_speed(Machine& m, uint8_t x) {
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
}

// sub_804B_invert_spd_X.
void invert_speed_x(Machine& m, uint8_t x) {
    uint16_t v = uint16_t(-(field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x)));
    field(m, ram_obj_spd_X_fr, x) = uint8_t(v);
    field(m, ram_obj_spd_X_lo, x) = uint8_t(v >> 8);
}

// sub_A524_generate_random_number: ram_random = 2r + r/2 (from $65 when 0);
// the low 4 bits.
uint8_t random(Machine& m) {
    uint8_t r = m.ram[ram_random];
    uint8_t doubled = uint8_t((r ? r : 0x65) << 1);
    m.ram[ram_0000_t0D5] = doubled;
    r = uint8_t((r >> 1) + doubled);
    m.ram[ram_random] = r;
    return r & 0x0F;
}

// --- The opcodes -------------------------------------------------------------------------

void op_end(Step s) { field(s.m, ram_obj_ai_script, s.x) = 0; }   // 00: the script is over
void op_nothing(Step) {}                                          // 19, 72, 75

void op_next_stop(Step s) {   // 01: stop moving
    next(s.m, s.x);
    clear_flags(s.m, s.x, con_obj_flag_40);
}

void op_next_move(Step s) {   // 2A: start moving
    next(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_40);
}

void op_next_clear_08(Step s) {   // 03
    next(s.m, s.x);
    clear_flags(s.m, s.x, con_obj_flag_08);
}

void op_next_hide(Step s) {   // 0A (unused)
    next(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_08 | con_obj_flag_not_visible);
}

void op_next_set_10(Step s) {   // 54
    next(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_10);
}

void op_next_clear_10(Step s) {   // 53
    next(s.m, s.x);
    clear_flags(s.m, s.x, con_obj_flag_10);
}

void op_stop_and_freeze_animation(Step s) {   // 2D: no moving, no animating
    clear_flags(s.m, s.x, con_obj_flag_40);
    next(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_20);
}

void op_goto(Step s) { field(s.m, ram_obj_ai_subscript, s.x) = s.arg(1); }   // 04
void op_restart(Step s) { field(s.m, ram_obj_ai_subscript, s.x) = 0; }       // 18

void op_face_player(Step s) {   // 05
    next(s.m, s.x);
    face_player(s.m, s.x);
}

// 91: facing the player, the other way for objects a screen away (con_obj_flag_01).
void op_face_player_across_screens(Step s) {
    next(s.m, s.x);
    face_player(s.m, s.x);
    if (across(s.m, s.x)) field(s.m, ram_obj_facing, s.x) ^= 1;
}

// 06: the animation set for the enemy (tbl_826C by id - $48), animated now.
void op_enemy_animation(Step s) {
    next(s.m, s.x);
    uint8_t set = s.m.read(uint16_t(lbl::tbl_826C + uint8_t(field(s.m, ram_obj_id, s.x) - 0x48)));
    prepare_animation(s.m, s.x, con_obj_type_08, set);
    animate(s.m, s.x);
}

void op_invert_speed_x(Step s) {   // 2B
    next(s.m, s.x);
    invert_speed_x(s.m, s.x);
}

void op_clear_speed(Step s) {   // 97
    next(s.m, s.x);
    clear_speed(s.m, s.x);
}

void op_damage_type(Step s) {   // 55
    next(s.m, s.x);
    field(s.m, ram_obj_0658_damage_type, s.x) = s.arg(1);
}

void op_move_by(Step s) {   // 62: jump (arg1, arg2) pixels
    field(s.m, ram_obj_pos_X_lo, s.x) += s.arg(1);
    field(s.m, ram_obj_pos_Y_lo, s.x) += s.arg(2);
    next(s.m, s.x);
}

void op_play_sound(Step s) {   // 6C
    next(s.m, s.x);
    play_sound(s.m, s.arg(1));
}

void op_set_0634(Step s) {   // 7B
    field(s.m, ram_obj_0634, s.x) = s.arg(1);
    next(s.m, s.x);
}

// 16, 17: new flags (moving, and 10; 17 also 08).
void op_flags_50(Step s) {
    field(s.m, ram_obj_flags, s.x) = con_obj_flag_10 | con_obj_flag_40;
    next(s.m, s.x);
}

void op_flags_58(Step s) {
    field(s.m, ram_obj_flags, s.x) = con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_40;
    next(s.m, s.x);
}

// 1A / 1B and 1F / 20: wait arg1 frames (in ram_05D8 / ram_obj_config).
void op_set_timer(Step s) {
    field(s.m, ram_05D8_obj, s.x) = s.arg(1);
    next(s.m, s.x);
}

void op_wait(Step s) {
    if (--field(s.m, ram_05D8_obj, s.x) == 0) next(s.m, s.x);
}

void op_set_config_timer(Step s) {
    field(s.m, ram_obj_config, s.x) = s.arg(1);
    next(s.m, s.x);
}

void op_wait_config(Step s) {
    if (--field(s.m, ram_obj_config, s.x) == 0) next(s.m, s.x);
}

// 14: a random wait (tbl_A4BF: frames in ram_05D8 and ram_obj_0646) and
// place; in block 02-04 (the Forest of Madness) a random X too, on the
// same half of the screen. Low near X $20-$4F.
void op_random_wait_and_place(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    uint8_t k = uint8_t((random(m) & 0x07) * 2);
    field(m, ram_05D8_obj, x) = m.read(uint16_t(lbl::tbl_A4BF + k));
    field(m, ram_obj_0646, x) = m.read(uint16_t(lbl::tbl_A4BF + k + 1));
    if (m.ram[ram_blk_id_hi] == 0x02 && m.ram[ram_blk_id_lo] == 0x04) {
        bool right = field(m, ram_obj_pos_X_lo, x) & 0x80;
        uint8_t r = uint8_t(random(m) << 3);
        field(m, ram_obj_pos_X_lo, x) = right ? uint8_t(r | 0x80) : r;
    }
    uint8_t col = field(m, ram_obj_pos_X_lo, x) & 0x7F;
    field(m, ram_obj_pos_Y_lo, x) = (col >= 0x20 && col < 0x50) ? 0x58 : 0x40;
}

// 15: wait the 16-bit count (ram_obj_0646 : ram_05D8) down.
void op_random_wait(Step s) {
    uint8_t& lo = field(s.m, ram_05D8_obj, s.x);
    if (!(--lo & 0x80)) return;
    if (uint8_t(lo + 1) != 0) return;
    if (!(--field(s.m, ram_obj_0646, s.x) & 0x80)) return;
    next(s.m, s.x);
}

// 0E: gone once off the screen (8 pixels from its sides, 24 from top and
// bottom).
void op_delete_off_screen(Step s) {
    uint8_t px = field(s.m, ram_obj_pos_X_lo, s.x), py = field(s.m, ram_obj_pos_Y_lo, s.x);
    if (int margin = wide::margin(s.m)) {   // (widescreen gameplay) the margins' sides
        int sx = wide::object_x(s.m, s.x);
        if (sx < 0x04 - margin || sx >= 0xFC + margin || py < 0x18 || py >= 0xE8) delete_object(s.m, s.x);
        return;
    }
    if (px < 0x04 || px >= 0xFC || py < 0x18 || py >= 0xE8) delete_object(s.m, s.x);
}

void op_delete(Step s) {   // 27
    delete_object(s.m, s.x);
    op_end(s);
}

void op_delete_below(Step s) {   // A8: gone once below Y arg1
    if (s.arg(1) >= field(s.m, ram_obj_pos_Y_lo, s.x)) return;
    op_delete(s);
}

// --- Looks: types and animations ------------------------------------------------------------

// sub_8293_animation_handler: a type and animation set, animated now and
// animating from now on.
void animation(Machine& m, uint8_t x, uint8_t type, uint8_t set) {
    prepare_animation(m, x, type, set);
    animate(m, x);
    clear_flags(m, x, con_obj_flag_20);
}

void op_animation(Step s) {   // 13: type arg1, set arg2
    next(s.m, s.x);
    animation(s.m, s.x, s.arg(1), s.arg(2));
}

// A still picture: type and sprite, no animating (loc_81EC).
void picture(Machine& m, uint8_t x, uint8_t type, uint8_t sprite) {
    field(m, ram_obj_type, x) = type;
    field(m, ram_obj_anim_id, x) = sprite;
    next(m, x);
    set_flags(m, x, con_obj_flag_20);
}

void op_picture(Step s) { picture(s.m, s.x, s.arg(1), s.arg(2)); }   // 0B

// Some enemies come in two looks, by the sprite bank loaded
// (ram_chr_bank_5122 / 5123): the variants in tbl_82CD (types) and
// tbl_82D1 (sets) / tbl_8305 (still sprites).
uint8_t sprite_bank(Machine& m, uint8_t x, int reg) {
    if (const randomizer::EnemyKind* k = randomizer::kind_of(m, x)) return uint8_t(k->art.banks[reg]);
    return m.ram[reg == 2 ? ram_chr_bank_5122 : ram_chr_bank_5123];
}
bool chr_5122_is(Machine& m, uint8_t x, uint8_t bank) { return sprite_bank(m, x, 2) == con__chr_bank + bank; }

// loc_82F0: in block 05-03 (the Causeway) these use palette 3.
void causeway_palette(Machine& m, uint8_t x) {
    if (m.ram[ram_blk_id_hi] == 0x05 && m.ram[ram_blk_id_lo] == 0x03) field(m, ram_obj_spr_A, x) |= 0x03;
}

void variant_animation(Machine& m, uint8_t x, uint8_t k) {   // loc_82BD
    next(m, x);
    animation(m, x, m.read(uint16_t(lbl::tbl_82CD + k)), m.read(uint16_t(lbl::tbl_82D1 + k)));
    causeway_palette(m, x);
}

void op_variant_animation(Step s) { variant_animation(s.m, s.x, chr_5122_is(s.m, s.x, 0x08) ? 0 : 1); }   // 8C

void op_variant_animation_5123(Step s) {   // 95
    variant_animation(s.m, s.x, sprite_bank(s.m, s.x, 3) == con__chr_bank + 0x0F ? 2 : 3);
}

void op_variant_picture(Step s) {   // 8D: facing the player
    face_player(s.m, s.x);
    next(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_20);
    uint8_t k = chr_5122_is(s.m, s.x, 0x08) ? 0 : 1;
    field(s.m, ram_obj_type, s.x) = s.m.read(uint16_t(lbl::tbl_82CD + k));
    field(s.m, ram_obj_anim_id, s.x) = s.m.read(uint16_t(lbl::tbl_8305 + k));
    causeway_palette(s.m, s.x);
}

void op_animation_12(Step s) {   // 8B: type 12, set 7 (or 0A with sprite bank 08)
    next(s.m, s.x);
    animation(s.m, s.x, con_obj_type_12, chr_5122_is(s.m, s.x, 0x08) ? 0x0A : 0x07);
}

void op_animation_14(Step s) {   // A5: type 14, set 7
    next(s.m, s.x);
    animation(s.m, s.x, con_obj_type_14, 0x07);
}

void op_picture_12(Step s) {   // 88: sprite arg1 (+$0E with sprite bank 14)
    uint8_t offset = chr_5122_is(s.m, s.x, 0x14) ? 0x0E : 0x00;
    field(s.m, ram_obj_type, s.x) = con_obj_type_12;
    field(s.m, ram_obj_anim_id, s.x) = uint8_t(s.arg(1) + offset);
    next(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_20);
}

// 4F: an item's look (tbl_8333_obj_type, tbl_8353_animation by id - $93).
void op_item_picture(Step s) {
    field(s.m, ram_obj_facing, s.x) = 1;
    field(s.m, ram_obj_spr_A, s.x) = 0;
    uint8_t k = uint8_t(field(s.m, ram_obj_id, s.x) - con_index_all_items);
    picture(s.m, s.x, s.m.read(uint16_t(lbl::tbl_8333_obj_type + k)), s.m.read(uint16_t(lbl::tbl_8353_animation + k)));
}

void op_picture_0E(Step s) {   // 87: tbl_8389 by id - $A3
    next(s.m, s.x);
    field(s.m, ram_obj_type, s.x) = con_obj_type_0E;
    field(s.m, ram_obj_anim_id, s.x) = s.m.read(uint16_t(lbl::tbl_8389 + uint8_t(field(s.m, ram_obj_id, s.x) - 0xA3)));
}

// --- Moving ------------------------------------------------------------------------------

// loc_83C3 (1E): walk towards the player at speed arg1.arg2.
void walk_at_player(Step s) {
    next(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_40);
    face_player(s.m, s.x);
    clear_speed(s.m, s.x);
    field(s.m, ram_obj_spd_X_lo, s.x) = s.arg(1);
    field(s.m, ram_obj_spd_X_fr, s.x) = s.arg(2);
    if (field(s.m, ram_obj_facing, s.x)) invert_speed_x(s.m, s.x);   // loc_83DC
}

void op_walk_at_player(Step s) { walk_at_player(s); }

void op_enemy_animation_and_walk(Step s) {   // 07
    clear_flags(s.m, s.x, con_obj_flag_20);
    uint8_t set = s.m.read(uint16_t(lbl::tbl_826C + uint8_t(field(s.m, ram_obj_id, s.x) - 0x48)));   // sub_8259
    prepare_animation(s.m, s.x, con_obj_type_08, set);
    animate(s.m, s.x);
    walk_at_player(s);
}

void op_animation_14_and_walk(Step s) {   // A6
    clear_flags(s.m, s.x, con_obj_flag_20);
    prepare_animation(s.m, s.x, con_obj_type_14, 0x08);
    animate(s.m, s.x);
    walk_at_player(s);
}

void add_speed_y(Machine& m, uint8_t x, uint8_t fraction) {   // sub_807F_increase_spd_Y
    unsigned sum = field(m, ram_obj_spd_Y_fr, x) + fraction;
    field(m, ram_obj_spd_Y_fr, x) = uint8_t(sum);
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(field(m, ram_obj_spd_Y_lo, x) + (sum >> 8));
}

void start_falling(Machine& m, uint8_t x) {   // clear the speed, then 1 pixel per frame down
    clear_speed(m, x);
    field(m, ram_obj_spd_Y_lo, x) = 1;
}

void set_speed_x(Machine& m, uint8_t x, uint16_t v) {   // sub_8520_set_spd_X
    field(m, ram_obj_spd_X_lo, x) = uint8_t(v >> 8);
    field(m, ram_obj_spd_X_fr, x) = uint8_t(v);
}

void set_speed_y(Machine& m, uint8_t x, uint16_t v) {   // sub_8518_set_spd_Y
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(v >> 8);
    field(m, ram_obj_spd_Y_fr, x) = uint8_t(v);
}

// loc_84FF_set_spd_X: forward, whichever way the object faces.
void set_speed_forward(Machine& m, uint8_t x, uint16_t v) {
    set_speed_x(m, x, v);
    if (field(m, ram_obj_facing, x)) invert_speed_x(m, x);   // loc_83DC
}

// The 16-bit speeds plus or minus a fraction (sub_806F / sub_808F / sub_807F / sub_80A1).
uint16_t speed_x(Machine& m, uint8_t x) { return uint16_t(field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x)); }
uint16_t speed_y(Machine& m, uint8_t x) { return uint16_t(field(m, ram_obj_spd_Y_lo, x) << 8 | field(m, ram_obj_spd_Y_fr, x)); }
void add_speed_x(Machine& m, uint8_t x, uint8_t f) { set_speed_x(m, x, uint16_t(speed_x(m, x) + f)); }
void sub_speed_x(Machine& m, uint8_t x, uint8_t f) { set_speed_x(m, x, uint16_t(speed_x(m, x) - f)); }
void sub_speed_y(Machine& m, uint8_t x, uint8_t f) { set_speed_y(m, x, uint16_t(speed_y(m, x) - f)); }
void invert_speed_y(Machine& m, uint8_t x) { set_speed_y(m, x, uint16_t(-speed_y(m, x))); }   // sub_805D

// A big-endian (.dbyt) speed from a table.
uint16_t table_word(Machine& m, uint16_t at) { return uint16_t(m.read(at) << 8 | m.read(uint16_t(at + 1))); }

// --- Waiting for the player ------------------------------------------------------------------

uint8_t distance(uint8_t a, uint8_t b) { return a >= b ? uint8_t(a - b) : uint8_t(b - a); }
uint8_t distance_x(Machine& m, uint8_t x) {
    if (wide::margin(m) != 0) return uint8_t(std::min(255, std::abs(wide::object_x(m, x) - m.ram[ram_plr_pos_X_lo])));
    return distance(field(m, ram_obj_pos_X_lo, x), m.ram[ram_plr_pos_X_lo]);
}
uint8_t distance_y(Machine& m, uint8_t x) { return distance(field(m, ram_obj_pos_Y_lo, x), m.ram[ram_plr_pos_Y_lo]); }

void op_wait_player_x(Step s) {   // 0C: until the player is closer than arg1 across
    field(s.m, ram_obj_config, s.x) = s.arg(1);
    if (distance_x(s.m, s.x) < s.arg(1)) next(s.m, s.x);
}

void op_wait_player_near(Step s) {   // 4D: closer than arg1 across and arg2 up or down
    s.m.ram[ram_0009_t007_compare_distance_X] = s.arg(1);
    s.m.ram[ram_0008_t043_compare_distance_Y] = s.arg(2);
    if (distance_x(s.m, s.x) < s.arg(1) && distance_y(s.m, s.x) < s.arg(2)) next(s.m, s.x);
}

void op_wait_player_level(Step s) {   // 9F: within 48 pixels up or down
    if (distance_y(s.m, s.x) < 0x30) next(s.m, s.x);
}

// 08: a random wait (in ram_obj_config) from one of four tables (arg1).
// The randomness mixes the slot, the player's X, ram_random and the frame.
void op_random_config_timer(Step s) {
    Machine& m = s.m;
    auto random_0_3 = [&] {   // sub_841C (the carry in is 0, from the jump table)
        unsigned sum = s.x + m.ram[ram_plr_pos_X_lo];
        return uint8_t(((sum & m.ram[ram_random]) + m.ram[ram_frm_cnt] + (sum >> 8)) & 0x03);
    };
    uint8_t value;
    switch (s.arg(1)) {
    case 0:
        value = m.read(uint16_t(lbl::tbl_840C + random_0_3()));
        break;
    case 1: {   // tbl_8465: 8 a quest
        uint8_t k = uint8_t(((s.x + m.ram[ram_random]) & 0x07) + m.read(uint16_t(lbl::tbl_8475_offset + m.ram[ram_quest])));
        value = m.read(uint16_t(lbl::tbl_8465 + k));
        break;
    }
    case 2:   // (unused)
        value = m.read(uint16_t(lbl::tbl_8418 + random_0_3()));
        break;
    default:
        value = m.read(uint16_t(lbl::tbl_8439 + random_0_3() + (m.ram[ram_quest] ? 4 : 0)));
        break;
    }
    field(m, ram_obj_config, s.x) = value;
    next(m, s.x);
}

void add_basics_ops(Op* table) {
    table[0x00] = op_end;
    table[0x01] = op_next_stop;
    table[0x03] = op_next_clear_08;
    table[0x04] = op_goto;
    table[0x05] = op_face_player;
    table[0x06] = op_enemy_animation;
    table[0x07] = op_enemy_animation_and_walk;
    table[0x08] = op_random_config_timer;
    table[0x0A] = op_next_hide;
    table[0x0B] = op_picture;
    table[0x0C] = op_wait_player_x;
    table[0x0E] = op_delete_off_screen;
    table[0x13] = op_animation;
    table[0x14] = op_random_wait_and_place;
    table[0x15] = op_random_wait;
    table[0x16] = op_flags_50;
    table[0x17] = op_flags_58;
    table[0x18] = op_restart;
    table[0x19] = op_nothing;
    table[0x1A] = op_set_timer;
    table[0x1B] = op_wait;
    table[0x1E] = op_walk_at_player;
    table[0x1F] = op_set_config_timer;
    table[0x20] = op_wait_config;
    table[0x27] = op_delete;
    table[0x2A] = op_next_move;
    table[0x2B] = op_invert_speed_x;
    table[0x2D] = op_stop_and_freeze_animation;
    table[0x4D] = op_wait_player_near;
    table[0x4F] = op_item_picture;
    table[0x53] = op_next_clear_10;
    table[0x54] = op_next_set_10;
    table[0x55] = op_damage_type;
    table[0x62] = op_move_by;
    table[0x6C] = op_play_sound;
    table[0x72] = op_nothing;
    table[0x75] = op_nothing;
    table[0x7B] = op_set_0634;
    table[0x87] = op_picture_0E;
    table[0x88] = op_picture_12;
    table[0x8B] = op_animation_12;
    table[0x8C] = op_variant_animation;
    table[0x8D] = op_variant_picture;
    table[0x91] = op_face_player_across_screens;
    table[0x95] = op_variant_animation_5123;
    table[0x97] = op_clear_speed;
    table[0x9F] = op_wait_player_level;
    table[0xA5] = op_animation_14;
    table[0xA6] = op_animation_14_and_walk;
    table[0xA8] = op_delete_below;
}

}  // namespace game::objects::ai
