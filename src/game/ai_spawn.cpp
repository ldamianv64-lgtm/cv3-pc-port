// Spawning: projectiles and shots, dropped enemies, parts and pieces.
//
// The script interpreter and the opcode list: ai_script.cpp.
#include "game/ai_internal.h"

namespace game::objects::ai {

// --- Spawning: projectiles, dropped enemies, parts (bank $96 $89F8-$8F33) --------------

// sub_0x03FEE7_clear_object_speed_and_data: a fresh slot.
void clear_object(Machine& m, uint8_t i) {
    clear_speed(m, i);
    for (uint16_t f : {ram_obj_hp, ram_obj_068E, ram_obj_spr_A, ram_obj_flags, ram_obj_066A, ram_obj_stun_timer,
                       ram_obj_pos_X_fr, ram_obj_pos_Y_fr, ram_obj_ai_subscript, ram_05D8_obj, ram_obj_ai_script,
                       ram_obj_config, ram_061D_obj, ram_obj_0634, ram_obj_0646})
        field(m, f, i) = 0;
}

// sub_9FC9 (sub_0x02DFD9): an enemy's damage to the player: by stage in the
// first quest (tbl_9FE7: up to 02, 03-0B, 0C-0E), $30 in the second.
void enemy_damage(Machine& m, uint8_t i) {
    uint8_t damage;
    if (m.ram[ram_quest] != 0) {
        damage = 0x30;
    } else {
        uint8_t stage = m.ram[ram_blk_id_hi];
        damage = m.read(uint16_t(lbl::tbl_9FE7 + (stage < 0x03 ? 0 : stage < 0x0C ? 1 : 2)));
    }
    field(m, ram_obj_0658_damage_type, i) = damage;
}

// A spawn's parameters, where the original keeps them (ram_0000-ram_000A).
struct Spawn {
    uint8_t id, x, y, ai_script, facing;
    uint16_t speed_x, speed_y;
};

void store_spawn(Machine& m, const Spawn& s) {
    m.ram[ram_0000_t05C_obj_id_projectile] = s.id;
    m.ram[ram_0001_t016_pos_X_lo_projectile] = s.x;
    m.ram[ram_0002_t025_pos_Y_lo_projectile] = s.y;
    m.ram[ram_0003_t009_spd_X_lo_projectile] = uint8_t(s.speed_x >> 8);
    m.ram[ram_0004_t00A_spd_X_fr_projectile] = uint8_t(s.speed_x);
    m.ram[ram_0005_t007_spd_Y_lo_projectile] = uint8_t(s.speed_y >> 8);
    m.ram[ram_0006_t00C_spd_Y_fr_projectile] = uint8_t(s.speed_y);
    m.ram[ram_0007_t00B_ai_script_projectile] = s.ai_script;
    m.ram[ram_000A_t01D_obj_facing_projectile] = s.facing;
}

// sub_8E9F_prepare_XY_speed: a projectile's speeds (tbl_8EEC ... tbl_8F22).
void projectile_speed(Machine& m, Spawn& s, uint8_t k) {
    s.speed_x = uint16_t(m.read(uint16_t(lbl::tbl_8EEC_spd_X_lo + k)) << 8 | m.read(uint16_t(lbl::tbl_8EFE_spd_X_fr + k)));
    s.speed_y = uint16_t(m.read(uint16_t(lbl::tbl_8F10_spd_Y_lo + k)) << 8 | m.read(uint16_t(lbl::tbl_8F22_spd_Y_fr + k)));
}

// loc_8DCF: the spawn in slot i: moving, not animating, with its script.
void spawn_in(Machine& m, uint8_t i, const Spawn& s) {
    clear_object(m, i);
    field(m, ram_obj_pos_X_lo, i) = s.x;
    field(m, ram_obj_pos_Y_lo, i) = s.y;
    field(m, ram_obj_spd_X_lo, i) = uint8_t(s.speed_x >> 8);
    field(m, ram_obj_spd_X_fr, i) = uint8_t(s.speed_x);
    field(m, ram_obj_spd_Y_lo, i) = uint8_t(s.speed_y >> 8);
    field(m, ram_obj_spd_Y_fr, i) = uint8_t(s.speed_y);
    field(m, ram_obj_flags, i) = con_obj_flag_20 | con_obj_flag_40;
    field(m, ram_obj_id, i) = s.id;
    field(m, ram_obj_facing, i) = s.facing;
    enemy_damage(m, i);
    field(m, ram_obj_ai_script, i) = s.ai_script;
    m.ram[ram_0008_t059] = i;
}

// A free slot from `first` to `last` (sub_80E3: 09-0C), or 0.
uint8_t free_slot(Machine& m, uint8_t first, uint8_t last) {
    for (uint8_t i = first; i <= last; i++)
        if (field(m, ram_obj_id, i) == 0) return i;
    return 0;
}

// loc_8DCA: a projectile in a free slot 09-0C (none: nothing).
void spawn_projectile(Machine& m, const Spawn& s) {
    store_spawn(m, s);
    uint8_t i = free_slot(m, 0x09, 0x0C);
    if (i) spawn_in(m, i, s);
}

// sub_8E6F_prepare_enemy_projectile_data: an enemy's projectile kind k
// (con_8E6F: tbl_8EC4 ids, tbl_8ED4 scripts, tbl_8ECC heights, tbl_8EDC
// X by facing; tbl_8EBC: whether it flies the way the thrower faces,
// flipped by tbl_8EB4).
Spawn enemy_projectile(Machine& m, uint8_t x, uint8_t k) {
    Spawn s;
    s.y = uint8_t(field(m, ram_obj_pos_Y_lo, x) + m.read(uint16_t(lbl::tbl_8ECC_pos_Y_lo + k)));
    s.ai_script = m.read(uint16_t(lbl::tbl_8ED4_ai_script + k));
    s.id = m.read(uint16_t(lbl::tbl_8EC4_enemy_projectile_obj_id + k));
    s.facing = m.read(uint16_t(lbl::tbl_8EBC + k)) ? uint8_t(field(m, ram_obj_facing, x) ^ m.read(uint16_t(lbl::tbl_8EB4_facing + k))) : 0;
    uint8_t row = uint8_t(k * 2 + field(m, ram_obj_facing, x));
    s.x = uint8_t(m.read(uint16_t(lbl::tbl_8EDC_pos_X_lo + row)) + field(m, ram_obj_pos_X_lo, x));
    projectile_speed(m, s, row);
    return s;
}

// (Widescreen gameplay: the margins count as the screen.)
bool off_screen_or_hidden(Machine& m, uint8_t x) {
    uint8_t flags = field(m, ram_obj_flags, x);
    if ((flags & con_obj_flag_01) && wide::object_in_margin(m, x)) flags &= uint8_t(~con_obj_flag_01);
    return flags & (con_obj_flag_01 | con_obj_flag_not_visible);
}

// 0D: throw projectile kind arg1 (when on screen).
void op_throw(Step s) {
    next(s.m, s.x);
    if (off_screen_or_hidden(s.m, s.x)) return;
    spawn_projectile(s.m, enemy_projectile(s.m, s.x, s.arg(1)));
}

// 9A: the same with sound $32, unless at the screen's edges (then skipped).
void op_throw_with_sound(Step s) {
    uint8_t px = field(s.m, ram_obj_pos_X_lo, s.x);
    if (off_screen_or_hidden(s.m, s.x) || px >= 0xF8 || px < 0x08) {
        next(s.m, s.x);
        return;
    }
    play_sound(s.m, con_sfx_32);
    op_throw(s);
}

// loc_8A7E: a fireball (object $40, script $58) towards the player
// (tbl_8AC7 / tbl_8ACB / tbl_8ACF by facing and side; faster from stage 09).
void shoot_at_player(Machine& m, uint8_t x) {
    if (off_screen_or_hidden(m, x)) return;
    uint8_t k = uint8_t(field(m, ram_obj_facing, x) * 2 + (player_right_of(m, x) ? 1 : 0));
    Spawn s;
    s.x = uint8_t(m.read(uint16_t(lbl::tbl_8AC7_pos_X_lo + k)) + field(m, ram_obj_pos_X_lo, x));
    s.y = uint8_t(m.read(uint16_t(lbl::tbl_8ACB_pos_Y_lo + k)) + field(m, ram_obj_pos_Y_lo, x));
    s.facing = m.read(uint16_t(lbl::tbl_8ACF_facing + k));
    s.ai_script = 0x58;
    s.id = con_obj_id_40;
    uint8_t speed = uint8_t(((k & 0x01) ^ 0x01) + (m.ram[ram_blk_id_hi] >= 0x09 ? 0x10 : 0x00));
    projectile_speed(m, s, speed);
    spawn_projectile(m, s);
}

// 25: every ram_obj_config frames (arg1, arg2 from stage 09) shoot at the
// player, ram_061D times.
void op_shoot_repeatedly(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (--field(m, ram_obj_config, x) != 0) return;
    if (--field(m, ram_061D_obj, x) == 0) {
        next(m, x);
        return;
    }
    field(m, ram_obj_config, x) = m.ram[ram_blk_id_hi] >= 0x09 ? s.arg(2) : s.arg(1);
    shoot_at_player(m, x);
}

void op_shoot(Step s) {   // 52
    next(s.m, s.x);
    shoot_at_player(s.m, s.x);
}

// 22: appear at one of 8 places relative to the player (tbl_8A16_pos_X_lo
// + arg1). (The carry into the sums is 0: the opcode's top bit.)
void op_appear_around_player(Step s) {
    Machine& m = s.m;
    next(m, s.x);
    uint8_t place = uint8_t((m.ram[ram_frm_cnt] + m.ram[ram_plr_pos_X_lo]) & 0x07);
    m.ram[ram_0010_t02A] = place;
    uint8_t k = uint8_t(s.arg(1) + place);
    field(m, ram_obj_pos_X_lo, s.x) = uint8_t(m.read(uint16_t(lbl::tbl_8A16_pos_X_lo + k)) + m.ram[ram_plr_pos_X_lo]);
}

void op_set_count_and_timer(Step s) {   // 26: ram_061D arg1, ram_obj_config arg2
    next(s.m, s.x);
    field(s.m, ram_061D_obj, s.x) = s.arg(1);
    field(s.m, ram_obj_config, s.x) = s.arg(2);
}

void op_still_count_and_timer(Step s) {   // A7: the same, not animating
    set_flags(s.m, s.x, con_obj_flag_20);
    op_set_count_and_timer(s);
}

void op_palette(Step s) {   // 30
    next(s.m, s.x);
    field(s.m, ram_obj_spr_A, s.x) = s.arg(1);
}

// 23: flash (palette ^ arg1 every arg2 frames), ram_061D times.
void op_flash(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (--field(m, ram_obj_config, x) != 0) return;
    field(m, ram_obj_spr_A, x) ^= s.arg(1);
    field(m, ram_obj_config, x) = s.arg(2);
    if (--field(m, ram_061D_obj, x) != 0) return;
    field(m, ram_obj_spr_A, x) = 0;
    next(m, x);
}

void op_face_saved(Step s) {   // 6E: still, facing as saved in ram_obj_0634
    next(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_20);
    field(s.m, ram_obj_facing, s.x) = field(s.m, ram_obj_0634, s.x);
}

void op_face_and_wait(Step s) {   // 24 (unused): face the player, then 20
    face_player(s.m, s.x);
    op_wait_config(s);
}

// 92: the Harpy drops its enemy (object $52, script $69, in slot 1-3, 16
// pixels below), then waits 16 frames (sprite $72).
void op_harpy_drop(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    m.ram[ram_0000_t059_pos_Y_lo] = uint8_t(field(m, ram_obj_pos_Y_lo, x) + 0x10);
    m.ram[ram_0001_t014_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_0002_t034_obj_facing] = field(m, ram_obj_facing, x);
    m.ram[ram_0003_t013_some_obj_flags] = field(m, ram_obj_flags, x) | con_obj_flag_20 | con_obj_flag_40;
    m.ram[ram_0008_t04A_object_index] = x;
    uint8_t i = free_slot(m, 0x01, 0x03);   // sub_8B5A_search_for_empty_object_slot
    if (!i) return;
    m.ram[ram_0009_t00B_object_index] = i;
    clear_flags(m, x, con_obj_flag_40);
    set_flags(m, x, con_obj_flag_20);
    clear_object(m, i);
    field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_0000_t059_pos_Y_lo];
    field(m, ram_obj_pos_X_lo, i) = m.ram[ram_0001_t014_pos_X_lo];
    field(m, ram_obj_facing, i) = m.ram[ram_0002_t034_obj_facing];
    field(m, ram_obj_flags, i) = m.ram[ram_0003_t013_some_obj_flags];
    enemy_damage(m, i);
    field(m, ram_obj_id, i) = 0x52;
    field(m, ram_obj_ai_script, i) = 0x69;
    field(m, ram_obj_anim_id, x) = 0x72;
    field(m, ram_obj_config, x) = 0x10;
    next(m, x);
}

void op_start_dropping(Step s) {   // 93: moving, still, gravity $14 (in ram_061D)
    next(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_40);
    clear_speed(s.m, s.x);
    field(s.m, ram_061D_obj, s.x) = 0x14;
}

// 94: fall until probe 0E finds the floor.
void op_drop(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    add_speed_y(m, x, field(m, ram_061D_obj, x));
    if (probe(m, x, 0x0E) == 0) return;
    snap_to_block(m, x);
    clear_speed(m, x);
    field(m, ram_061D_obj, x) = 0;
    next(m, x);
}

void op_note_player_near(Step s) {   // 90: ram_obj_config 1 if within 64 pixels across
    next(s.m, s.x);
    field(s.m, ram_obj_config, s.x) = distance_x(s.m, s.x) < 0x40 ? 1 : 0;
}

void op_sprite_30_or_54(Step s) {   // 8F
    next(s.m, s.x);
    uint8_t& sprite = field(s.m, ram_obj_anim_id, s.x);
    sprite = sprite == 0x30 ? 0x32 : 0x54;
}

// 3A: a picture (0B), then one step of arg3's speed (tbl_8BEF by facing).
void op_picture_and_step(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    op_picture(s);
    uint8_t k = uint8_t(s.arg(3) + field(m, ram_obj_facing, x));
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_8BEF_spd_X_lo + k));
    clear_flags(m, x, con_obj_flag_40);
    move_object(m, x);
    clear_speed(m, x);
}

// 96: a part (object $68, no script, in slot 09-0C; its slot in ram_061D),
// animation set 0C.
void op_spawn_part(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    set_flags(m, x, con_obj_flag_10);
    uint8_t i = free_slot(m, 0x09, 0x0C);
    if (!i) return;
    set_flags(m, i, con_obj_flag_10);
    field(m, ram_obj_id, i) = 0x68;
    field(m, ram_obj_ai_script, i) = 0;
    field(m, ram_obj_ai_subscript, i) = 0;
    field(m, ram_061D_obj, x) = i;
    animation(m, x, con_obj_type_08, 0x0C);
    op_next_clear_08(s);
}

// 50: rise or sink (tbl_8C60 / tbl_8C62 by arg1) for 80 frames, facing left;
// the part (ram_061D) follows with script $57.
void op_move_with_part(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    clear_speed(m, x);
    op_next_move(s);
    field(m, ram_obj_facing, x) = 1;
    uint8_t k = s.arg(1);
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_8C60_spd_Y_lo + k));
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_8C62_spd_Y_fr + k));
    field(m, ram_obj_config, x) = 0x50;
    m.ram[ram_0008_t06E_object_index] = x;
    uint8_t part = field(m, ram_061D_obj, x);
    field(m, ram_obj_ai_script, part) = 0x57;
    field(m, ram_obj_ai_subscript, part) = 0;
    field(m, ram_obj_id, part) = 0x68;
    field(m, ram_obj_config, part) = x;
}

// 51: until the time is up; at the top (Y below $30) it stops there,
// hidden, and the part is gone.
void op_move_with_part_end(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (field(m, ram_obj_pos_Y_lo, x) >= 0x30) {
        if (--field(m, ram_obj_config, x) != 0) return;
        clear_speed(m, x);
        next(m, x);
        return;
    }
    set_flags(m, x, con_obj_flag_10);
    op_next_hide(s);
    field(m, ram_obj_pos_Y_lo, x) = 0x30;
    clear_speed(m, x);
    field(m, ram_obj_pos_Y_fr, x) = 0;
    uint8_t part = field(m, ram_061D_obj, x);
    field(m, ram_obj_id, part) = 0;
    field(m, ram_obj_ai_script, part) = 0;
    field(m, ram_obj_anim_id, part) = 0;
}

// 9B: a part's look and place by its parent's (ram_obj_config) distance
// from Y $30 (tbl_8CDB sprites, tbl_8CE5 heights).
void op_follow_parent(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x, parent = field(m, ram_obj_config, x);
    m.ram[ram_0008_t06F_pos_X_lo] = field(m, ram_obj_pos_X_lo, parent);
    m.ram[ram_0009_t01E_some_obj_flags] =
        uint8_t((field(m, ram_obj_flags, parent) | con_obj_flag_10 | con_obj_flag_20) & ~(con_obj_flag_04 | con_obj_flag_40));
    m.ram[ram_0011_t00B_distance_Y] = 0x30;
    uint8_t k = distance(field(m, ram_obj_pos_Y_lo, parent), 0x30) >> 4;
    field(m, ram_obj_anim_id, x) = m.read(uint16_t(lbl::tbl_8CDB + k));
    field(m, ram_obj_type, x) = con_obj_type_08;
    field(m, ram_obj_facing, x) = 1;
    field(m, ram_obj_pos_Y_lo, x) = m.read(uint16_t(lbl::tbl_8CE5_pos_Y_lo + k));
    field(m, ram_obj_pos_X_lo, x) = m.ram[ram_0008_t06F_pos_X_lo];
    field(m, ram_obj_flags, x) = m.ram[ram_0009_t01E_some_obj_flags];
}

// 5D: down onto the first solid block of three heights (tbl_8D1C, from the
// last), at its height (tbl_8D1F); none: gone.
void op_stand_on_ground(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    for (field(m, ram_obj_config, x) = 2;; ) {
        uint8_t k = field(m, ram_obj_config, x);
        if (block_at_screen(m, field(m, ram_obj_pos_X_lo, x), m.read(uint16_t(lbl::tbl_8D1C + k))) != 0) {
            field(m, ram_obj_pos_Y_lo, x) = m.read(uint16_t(lbl::tbl_8D1F_pos_Y_lo + k));
            next(m, x);
            return;
        }
        if (--field(m, ram_obj_config, x) == 0) {
            op_delete(s);
            return;
        }
    }
}

// 89: at height arg1, over a sinking block (kind 1) 16 below; else gone.
void op_place_over_kind_1(Step s) {
    Machine& m = s.m;
    field(m, ram_obj_pos_Y_lo, s.x) = s.arg(1);
    if (block_at_screen(m, field(m, ram_obj_pos_X_lo, s.x), uint8_t(s.arg(1) + 0x10)) != 1) {
        op_delete(s);
        return;
    }
    next(m, s.x);
}

// 5F: at Y $A8 over a sinking block, in empty space: 8 higher, hidden and
// still; else gone.
void op_place_in_sinking_ground(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    field(m, ram_obj_pos_Y_lo, x) = 0xA8;
    if (block_at_screen(m, field(m, ram_obj_pos_X_lo, x), 0xB8) != 1 ||
        block_at_screen(m, field(m, ram_obj_pos_X_lo, x), field(m, ram_obj_pos_Y_lo, x)) != 0) {
        op_delete(s);
        return;
    }
    field(m, ram_obj_pos_Y_lo, x) -= 8;
    field(m, ram_obj_anim_id, x) = 0;
    set_flags(m, x, con_obj_flag_20);
    set_flags(m, x, con_obj_flag_10);
    next(m, x);
}

void op_timer_by_slot(Step s) {   // 8E: tbl_8D84 by odd/even slot
    field(s.m, ram_obj_config, s.x) = s.m.read(uint16_t(lbl::tbl_8D84 + (s.x & 0x01)));
    next(s.m, s.x);
}

// 65: gone if the block at (arg2, arg1) from it isn't empty.
void op_delete_if_blocked(Step s) {
    s.m.ram[ram_0000_t0D2_pos_Y_lo] = s.arg(1);
    if (block_at_object(s.m, s.x, s.arg(2), s.arg(1)) != 0) {
        op_delete(s);
        return;
    }
    next(s.m, s.x);
}

// 4E: type 0E, set 1; palette 3 in some rooms (block 00-02, 03-xx, and
// later blocks past their first room).
void op_look_by_room(Step s) {
    Machine& m = s.m;
    animation(m, s.x, con_obj_type_0E, 0x01);
    next(m, s.x);
    uint8_t lo = m.ram[ram_blk_id_lo], fr = m.ram[ram_blk_id_fr];
    bool palette_3 = lo == 0 ? fr == 2 : (lo == 1 || lo == 2) ? false : lo == 3 ? true : fr != 0;
    field(m, ram_obj_spr_A, s.x) = palette_3 ? 0x03 : 0x00;
}

// 02: four pieces (object $46, script $5E) burst out (tbl_8F92 / tbl_8F97 /
// tbl_8F9C speeds), into free slots 09-0C.
void op_burst(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    next(m, x);
    m.ram[ram_0008_t041] = 4;
    m.ram[ram_0000_t05A_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_0001_t015_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, x);
    m.ram[ram_0009_t005_some_obj_flags] = uint8_t((field(m, ram_obj_flags, x) | con_obj_flag_40) & ~con_obj_flag_04);
    do {
        uint8_t i = free_slot(m, 0x09, 0x0C);
        if (!i) return;
        clear_object(m, i);
        field(m, ram_obj_id, i) = 0x46;
        field(m, ram_obj_ai_script, i) = 0x5E;
        field(m, ram_obj_flags, i) = m.ram[ram_0009_t005_some_obj_flags];
        field(m, ram_obj_pos_X_lo, i) = m.ram[ram_0000_t05A_pos_X_lo];
        field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_0001_t015_pos_Y_lo];
        uint8_t k = m.ram[ram_0008_t041];
        field(m, ram_obj_spd_X_lo, i) = m.read(uint16_t(lbl::tbl_8F92_spd_X_lo + k));
        field(m, ram_obj_spd_X_fr, i) = m.read(uint16_t(lbl::tbl_8F97_spd_X_fr + k));
        field(m, ram_obj_spd_Y_lo, i) = 0xFF;
        field(m, ram_obj_spd_Y_fr, i) = m.read(uint16_t(lbl::tbl_8F9C_spd_Y_lo + k));
        enemy_damage(m, i);
    } while (--m.ram[ram_0008_t041] != 0);
}

// sub_B52F_clear_some_obj_data.
void clear_look(Machine& m, uint8_t i) {
    field(m, ram_obj_ai_subscript, i) = 0;
    field(m, ram_obj_anim_id, i) = 0;
    field(m, ram_obj_type, i) = con_obj_type_00;
    field(m, ram_obj_0658_damage_type, i) = 0;
}

// A2: it breaks (sound $38) into up to two pieces (object and script $6C)
// in free slots 09-0C, and is gone.
void op_split(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    play_sound(m, con_sfx_38);
    m.ram[ram_0004_t009_some_obj_flags] =
        uint8_t((field(m, ram_obj_flags, x) & ~(con_obj_flag_02 | con_obj_flag_04 | con_obj_flag_08)) | con_obj_flag_20 | con_obj_flag_40);
    clear_look(m, x);
    field(m, ram_obj_id, x) = 0;
    m.ram[ram_0000_t059_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, x);
    m.ram[ram_0001_t014_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_0003_t008_objects_counter] = 3;
    for (;;) {
        uint8_t i = free_slot(m, 0x09, 0x0C);
        if (!i || --m.ram[ram_0003_t008_objects_counter] == 0) return;
        field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_0000_t059_pos_Y_lo];
        field(m, ram_obj_pos_X_lo, i) = m.ram[ram_0001_t014_pos_X_lo];
        field(m, ram_obj_id, i) = 0x6C;
        field(m, ram_obj_ai_script, i) = 0x6C;
        field(m, ram_obj_flags, i) = m.ram[ram_0004_t009_some_obj_flags];
        clear_look(m, i);
    }
}

// 2C: throw projectile 1 (sprite $32) or 7 into a free slot 01-0C
// (sub_8E11), remember it in ram_obj_0634 (bit 7 and the slot; when none
// was free, the last spawn's slot, sic), and start the script over.
void op_throw_and_remember(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    Spawn p = enemy_projectile(m, x, field(m, ram_obj_anim_id, x) == 0x32 ? 0x01 : 0x07);
    store_spawn(m, p);
    uint8_t i = free_slot(m, 0x01, 0x0C);   // sub_0x03FEC9_find_empty_object_slot_01_0C
    if (i) {
        p.facing = 0;
        m.ram[ram_000A_t01D_obj_facing_projectile] = 0;
        spawn_in(m, i, p);
    }
    uint8_t mark = uint8_t((m.ram[ram_0008_t059] & 0x0F) | 0x80);
    m.ram[ram_0009_t01F] = mark;
    field(m, ram_obj_0634, x) = uint8_t((field(m, ram_obj_0634, x) & 0x70) | mark);
    field(m, ram_obj_ai_subscript, x) = 0;
    clear_flags(m, x, con_obj_flag_20);
}

// sub_998E / sub_996B: pieces (object $68, script `script`) in every free
// slot 09-0C, dy above the object.
void fill_with_pieces(Machine& m, uint8_t x, uint8_t dy, uint8_t script) {
    m.ram[ram_0000_t057_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_000E_t00D_some_obj_flags] = uint8_t((field(m, ram_obj_flags, x) & ~con_obj_flag_04) | con_obj_flag_20 | con_obj_flag_40);
    m.ram[ram_0001_t017_pos_Y_lo] = uint8_t(field(m, ram_obj_pos_Y_lo, x) - dy);
    while (uint8_t i = free_slot(m, 0x09, 0x0C)) {
        field(m, ram_obj_pos_X_lo, i) = m.ram[ram_0000_t057_pos_X_lo];
        field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_0001_t017_pos_Y_lo];
        field(m, ram_obj_id, i) = 0x68;
        field(m, ram_obj_flags, i) = m.ram[ram_000E_t00D_some_obj_flags];
        field(m, ram_obj_ai_subscript, i) = 0;
        field(m, ram_obj_anim_id, i) = 0;
        field(m, ram_obj_type, i) = con_obj_type_00;
        field(m, ram_obj_0658_damage_type, i) = 0;
        field(m, ram_obj_ai_script, i) = script;
    }
}

// 68: pieces (script arg2) arg1 above the object.
void op_burst_pieces(Step s) {
    next(s.m, s.x);
    fill_with_pieces(s.m, s.x, s.arg(1), s.arg(2));
}

void add_spawn_ops(Op* table) {
    table[0x02] = op_burst;
    table[0x0D] = op_throw;
    table[0x22] = op_appear_around_player;
    table[0x23] = op_flash;
    table[0x24] = op_face_and_wait;
    table[0x25] = op_shoot_repeatedly;
    table[0x26] = op_set_count_and_timer;
    table[0x2C] = op_throw_and_remember;
    table[0x30] = op_palette;
    table[0x3A] = op_picture_and_step;
    table[0x4E] = op_look_by_room;
    table[0x50] = op_move_with_part;
    table[0x51] = op_move_with_part_end;
    table[0x52] = op_shoot;
    table[0x5D] = op_stand_on_ground;
    table[0x5F] = op_place_in_sinking_ground;
    table[0x65] = op_delete_if_blocked;
    table[0x68] = op_burst_pieces;
    table[0x6E] = op_face_saved;
    table[0x89] = op_place_over_kind_1;
    table[0x8E] = op_timer_by_slot;
    table[0x8F] = op_sprite_30_or_54;
    table[0x90] = op_note_player_near;
    table[0x92] = op_harpy_drop;
    table[0x93] = op_start_dropping;
    table[0x94] = op_drop;
    table[0x96] = op_spawn_part;
    table[0x9A] = op_throw_with_sound;
    table[0x9B] = op_follow_parent;
    table[0xA2] = op_split;
    table[0xA7] = op_still_count_and_timer;
}

}  // namespace game::objects::ai
