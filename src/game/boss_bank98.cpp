// The doppelganger (boss 0B, bank_98.asm) and its weapons (0F), run with
// bank $98 mapped.
//
// It copies the player: the player's character (its look by ram_plr_id),
// and it moves, jumps and throws by the player's own routines in bank $9C
// (tbl_A452, through loc_0x03FBE3), run on its slot as if it were the
// player. ram_obj_stun_timer is its state (tbl at A634).
#include "game/boss_internal.h"
#include "game/player.h"

namespace game::objects::boss {

namespace {

void flags(Machine& m, uint8_t x, uint8_t f) { field(m, ram_obj_flags, x) = f; }   // sub_A8AC..sub_A8C0

void clear_speed(Machine& m, uint8_t x) {
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
}

// sub_A42F_calculate_jump_address: tbl_A452 entry k into $16/$17 (Y
// kept, through $00).
void target(Machine& m, uint8_t k) {
    m.ram[ram_0000_t04E_save_Y] = m.cpu.y;
    uint16_t at = word(m, uint16_t(lbl::tbl_A452 + uint8_t(k * 2)));
    m.ram[ram_0016_t001_jmp] = uint8_t(at);
    m.ram[ram_0016_t001_jmp + 1] = uint8_t(at >> 8);
}

// sub_A44C: the player's routine k (bank $9C) on slot x, like
// loc_0x03FBE3: the bank saved and restored. C and X as it leaves them.
bool player_routine(Machine& m, uint8_t& x, uint8_t k) {
    target(m, k);
    prg_bankswitch_saving_previous(m, 0x9C);
    bool c = doppelganger_routine(m, x, k);
    m.cpu.x = x;
    uint8_t previous = m.ram[ram_0022_prg_bank];   // loc_E67F_restore_prg_bank
    prg_bankswitch(m, previous);
    x = m.cpu.x;
    return c;
}

// sub_A440_deal_damage_to_boss: bank $92's sub_88E0 (by entry 08), the
// same way.
void damage_92(Machine& m, uint8_t x, uint8_t offset) {
    target(m, 0x08);   // (Y kept: the id the dispatch left)
    prg_bankswitch_saving_previous(m, 0x92);
    m.cpu.y = offset;
    boss_damage(m, x, offset);
    uint8_t previous = m.ram[ram_0022_prg_bank];
    prg_bankswitch(m, previous);
}

void set_side(Machine& m, uint8_t x) {   // sub_A8C6
    uint8_t s = field(m, ram_obj_stun_timer, x);
    m.ram[ram_07EC] = (s == 0x11 || s == 0x12) ? uint8_t(field(m, ram_obj_0634, x) + 0x04) : m.ram[ram_plr_id];
}

// sub_A849: the distance across to the player (C: the player to the right;
// to the left one less, as EOR leaves it).
uint8_t player_dx(Machine& m, uint8_t x, bool& right) {
    uint8_t d = uint8_t(m.ram[ram_plr_pos_X_lo] - field(m, ram_obj_pos_X_lo, x));
    right = m.ram[ram_plr_pos_X_lo] >= field(m, ram_obj_pos_X_lo, x);
    return right ? d : uint8_t(d ^ 0xFF);
}

uint8_t face_player(Machine& m, uint8_t x) {   // sub_A856
    bool right;
    uint8_t d = player_dx(m, x, right);
    field(m, ram_obj_facing, x) = right ? 0x00 : 0x01;
    return d;
}

void pick_wait(Machine& m, uint8_t x) {   // sub_A8E0
    m.ram[ram_0000_t0C9] = uint8_t(field(m, ram_obj_0634, x) << 3);
    field(m, ram_obj_config, x) = m.read(uint16_t(lbl::tbl_A8F7 + uint8_t((m.ram[ram_frm_cnt] & 0x07) + m.ram[ram_0000_t0C9])));
}

bool at_wall(Machine& m, uint8_t x) {   // sub_A886_check_for_specific_border
    return block_at_object(m, x, 0x05, 0x10) != 0 || block_at_object(m, x, 0xFB, 0x10) != 0;
}

bool wall_ahead(Machine& m, uint8_t x) {   // sub_A867
    m.ram[ram_0007_t007_pos_X_lo] = (field(m, ram_obj_spd_X_lo, x) & 0x80) ? 0xF8 : 0x08;
    if (block_at_object(m, x, m.ram[ram_0007_t007_pos_X_lo], 0xF8) != 0) return true;
    return block_at_object(m, x, m.ram[ram_0007_t007_pos_X_lo], 0x00) != 0;
}

// sub_A834: at the screen's edge (Y: 1 the right one).
bool at_edge(Machine& m, uint8_t x, uint8_t& y) {
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    if (px >= 0xE8) {
        y = 0x01;
        return true;
    }
    if (px < 0x18) {
        y = 0x00;
        return true;
    }
    return false;
}

// loc_A7FC: the character's look (tbl_A824: type, $00, CHR banks).
void look(Machine& m, uint8_t x) {
    uint8_t k = uint8_t(field(m, ram_obj_0634, x) * 3);
    field(m, ram_obj_type, x) = m.read(uint16_t(lbl::tbl_A824 + k));
    m.ram[ram_0000_t0CC] = m.read(uint16_t(lbl::tbl_A824 + k + 1));
    uint8_t bank = m.ram[ram_chr_bank_5122] = m.read(uint16_t(lbl::tbl_A824 + k + 2));
    m.ram[ram_chr_bank_5123] = uint8_t(bank + 1);
    field(m, ram_obj_anim_id, x) = 0x02;
    field(m, ram_obj_spr_A, x) = 0x02;
}

void become(Machine& m, uint8_t x, uint8_t who) {   // sub_A7DA: (Grant stands 4 higher)
    if (field(m, ram_obj_0634, x) == 0x02) field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) - 0x04);
    field(m, ram_obj_0634, x) = who;
    if (who == 0x02) field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + 0x04);
    look(m, x);
}

void anim_restart(Machine& m) {   // bra_A515
    uint8_t x = m.ram[ram_006C_object_index];
    field(m, ram_obj_anim_cnt, x) = 0;
    field(m, ram_obj_anim_timer, x) = 0x01;
}

// sub_A4B2: a subweapon thrown (tbl_A565 by character, or by the player's
// distance for Grant). C: thrown.
bool throw_subweapon(Machine& m, uint8_t x) {
    uint8_t k = field(m, ram_obj_0634, x);
    if (k == 0x02) {
        bool right;
        k = player_dx(m, x, right) < 0x08 ? 0x04 : 0x02;
    }
    m.ram[ram_0000_t0C8] = k;
    uint8_t i = uint8_t(k * 3);
    uint8_t weapon = m.read(uint16_t(lbl::tbl_A565 + i));
    uint8_t a1 = m.read(uint16_t(lbl::tbl_A565 + i + 1));
    if (weapon == 0x0A) {   // bra_A523: Sypha's three
        uint8_t w = 0x02;
        if (!player_routine(m, w, 0x06)) {
            return false;
        }
        m.ram[ram_0001_t00A] = a1;
        for (uint8_t j = 0x02; j < 0x05; j++) {
            if (field(m, ram_obj_id, j) != 0x0A || field(m, ram_obj_stun_timer, j) != 0) continue;
            field(m, ram_obj_0646, j) = m.ram[ram_0001_t00A];
            field(m, ram_obj_0634, j) = field(m, ram_obj_id, j);
            field(m, ram_obj_id, j) = 0x0F;
            flags(m, j, con_obj_flag_20);
            field(m, ram_obj_0658_damage_type, j) = 0x30;
        }
        anim_restart(m);
        return true;
    }
    m.ram[ram_0008_t038_subweapon_id] = weapon;
    uint8_t a2 = m.read(uint16_t(lbl::tbl_A565 + i + 2));
    m.cpu.y = m.ram[ram_player];
    uint8_t w = 0x02;
    bool thrown = player_routine(m, w, 0x03);
    if (!thrown) {
        return false;
    }
    field(m, ram_obj_0646, w) = a1;
    field(m, ram_obj_0658_damage_type, w) = a2;
    uint8_t id = field(m, ram_obj_0634, w) = field(m, ram_obj_id, w);
    field(m, ram_obj_spr_A, w) = (id == 0x05 || id == 0x0A) ? 0x00 : 0x03;
    field(m, ram_obj_id, w) = 0x0F;
    flags(m, w, con_obj_flag_20);
    m.ram[ram_00BC_data_index] = field(m, ram_obj_0646, w);
    m.ram[ram_00BA] = 0x20;
    m.ram[ram_00BB_table_index] = 0;
    anim_restart(m);
    return true;
}

// sub_A951: near and Trevor / Sypha: the whip (slot 5, sub_A917; Y 0);
// else a subweapon (Y 1). C: done.
bool attack(Machine& m, uint8_t x, uint8_t& y) {
    bool right;
    if (player_dx(m, x, right) < 0x30 && field(m, ram_obj_0634, x) < 0x02) {
        for (uint8_t j = 0x02; j < 0x05; j++)   // sub_A93D: not while any is out
            if (field(m, ram_obj_id, j) != 0) return false;
        field(m, ram_obj_stun_timer, x) = con_obj_index_weapon;
        uint8_t k = field(m, ram_obj_0634, x);
        field(m, ram_obj_0646, 0x05) = m.read(uint16_t(lbl::tbl_A93B + k));
        field(m, ram_obj_id, 0x05) = 0x0F;
        field(m, ram_obj_stun_timer, 0x05) = 0;
        field(m, ram_obj_0658_damage_type, 0x05) = 0;
        flags(m, 0x05, con_obj_flag_20);
        y = 0x00;
        return true;
    }
    if (!throw_subweapon(m, x)) return false;
    y = 0x01;
    return true;
}

// The states (ofs_005, ram_obj_stun_timer).
void state(Machine& m, uint8_t x, uint8_t s, uint8_t y_in) {
    switch (s) {
    case 0x05:   // dying away: becoming someone else
        for (uint8_t j = 0x02; j < 0x06; j++)   // sub_A687_clear_objects_data
            for (uint16_t f : {ram_obj_anim_id, ram_obj_id, ram_obj_pos_X_lo, ram_obj_pos_Y_lo, ram_obj_flags}) field(m, f, j) = 0;
        x = m.ram[ram_006C_object_index];
        field(m, ram_obj_config, x) = 0x18;
        flags(m, x, con_obj_flag_10 | con_obj_flag_20);
        field(m, ram_obj_stun_timer, x)++;
        return;
    case 0x06:
        if (--field(m, ram_obj_config, x) != 0) return;
        m.ram[ram_chr_bank_5123] = con__chr_bank + 0x2F;
        play_sound(m, con_sfx_45);
        [[fallthrough]];
    case 0x00:   // the mist
        flags(m, x, con_obj_flag_10);
        field(m, ram_obj_config, x) = 0x20;
        field(m, ram_obj_stun_timer, x)++;
        return prepare_animation(m, x, con_obj_type_00, 0x0E);
    case 0x01:
    case 0x03:
    case 0x07:
    case 0x09:
        if (--field(m, ram_obj_config, x) != 0) return;
        flags(m, x, con_obj_flag_10 | con_obj_flag_40);
        field(m, ram_obj_stun_timer, x)++;
        return;
    case 0x02:
    case 0x08:
        m.ram[ram_chr_bank_5123] = con__chr_bank + 0x2F;
        flags(m, x, con_obj_flag_10);
        field(m, ram_obj_config, x) = 0x10;
        field(m, ram_obj_stun_timer, x)++;
        return prepare_animation(m, x, con_obj_type_00, 0x0F);
    case 0x04:
    case 0x0A:   // the player's character
        become(m, x, m.ram[ram_plr_id]);
        field(m, ram_obj_stun_timer, x) = m.ram[ram_0000_t0CC];
        field(m, ram_obj_config, x) = 0x04;
        field(m, ram_obj_0658_damage_type, x) = m.read(uint16_t(lbl::tbl_A830 + field(m, ram_obj_0634, x)));
        return;
    case 0x0B:
    case 0x16:
    case 0x17:
    case 0x18:   // standing
        set_side(m, x);
        face_player(m, x);
        pick_wait(m, x);
        field(m, ram_obj_stun_timer, x) = 0x0C;
        return;
    case 0x0C: {   // waiting, then walking or attacking
        set_side(m, x);
        face_player(m, x);
        flags(m, x, con_obj_flag_20);
        if (!at_wall(m, x)) {   // in the air: falling
            flags(m, x, con_obj_flag_20 | con_obj_flag_40);
            player_routine(m, x, 0x02);
            field(m, ram_obj_stun_timer, x) = 0x0F;
            return;
        }
        field(m, ram_obj_anim_id, x) = 0x02;
        if (field(m, ram_obj_config, x) != 0 && --field(m, ram_obj_config, x) != 0) return;
        pick_wait(m, x);
        bool walk = true;
        if (m.ram[ram_07EF] != 0 || (m.ram[ram_frm_cnt] & 0x01)) {   // bra_AA61
            m.ram[ram_07EF] = 0;
            uint8_t y;
            if (attack(m, x, y)) {
                if (y != 0x01) return;
                field(m, ram_obj_stun_timer, x) = 0x10;
                return flags(m, x, con_obj_flag_20);
            }
        }
        if (walk) {   // bra_AA2F
            set_animation_set(m, x, 0x00);
            flags(m, x, con_obj_flag_40);
            uint8_t edge;
            if (at_edge(m, x, edge)) {
                m.ram[ram_0000_t0CA] = edge;
                if ((field(m, ram_obj_pos_X_lo, x) ^ field(m, ram_obj_facing, x)) != 0) field(m, ram_obj_facing, x) = m.ram[ram_0000_t0CA];
            }
            field(m, ram_obj_spd_X_lo, x) = field(m, ram_obj_facing, x) ? 0xFF : 0x01;
            field(m, ram_obj_spd_X_fr, x) = 0x00;
            field(m, ram_obj_stun_timer, x) = 0x0D;
        }
        return;
    }
    case 0x0D: {   // walking
        set_side(m, x);
        if (!at_wall(m, x)) {
            if (m.ram[ram_plr_pos_Y_lo] >= field(m, ram_obj_pos_Y_lo, x)) {
                player_routine(m, x, 0x02);
                field(m, ram_obj_stun_timer, x) = 0x0F;
                return;
            }
        } else {
            uint8_t edge;
            if (at_edge(m, x, edge)) {   // bra_AA96
                field(m, ram_obj_pos_X_lo, x) = edge == 0x01 ? 0xE8 : 0x18;
                field(m, ram_obj_config, x) = 0x10;
                field(m, ram_obj_stun_timer, x) = 0x0C;
                return;
            }
            if (!wall_ahead(m, x)) {
                if (--field(m, ram_obj_config, x) != 0) return;
                uint8_t next = field(m, ram_obj_stun_timer, x) = m.read(uint16_t(lbl::tbl_AAFC + (m.ram[ram_frm_cnt] & 0x07)));
                if (next == 0x10) {   // bra_AAF1
                    uint8_t y;
                    if (attack(m, x, y)) {
                        if (y != 0x01) return;
                        return flags(m, x, con_obj_flag_20);
                    }
                } else {
                    if (next == 0x0C) return;
                    if (face_player(m, x) < 0x40) {
                        m.ram[ram_07ED] = 0;
                        return;
                    }
                }
            }
        }
        m.ram[ram_07ED] = uint8_t(field(m, ram_obj_facing, x) + 1);   // loc_AAE7: a jump
        field(m, ram_obj_stun_timer, x) = 0x0E;
        return;
    }
    case 0x0E:   // the jump: as with these buttons
        set_side(m, x);
        flags(m, x, con_obj_flag_20 | con_obj_flag_40);
        m.ram[ram_0010_t00E_buttons] = m.read(uint16_t(lbl::tbl_AB1B_buttons + m.ram[ram_07ED]));
        player_routine(m, x, 0x00);
        field(m, ram_obj_stun_timer, x)++;
        return;
    case 0x0F:
    case 0x11: {   // in the air: landing
        set_side(m, x);
        uint8_t edge;
        if (at_edge(m, x, edge)) field(m, ram_obj_pos_X_lo, x) = edge == 0x01 ? 0xE8 : 0x18;
        player_routine(m, x, 0x01);
        if (field(m, ram_obj_ai_subscript, x) == 0) return;
        if (field(m, ram_obj_pos_Y_lo, x) >= 0xB4) {
            field(m, ram_obj_pos_Y_lo, x) = 0xB4;
        } else if (block_at_object(m, x, 0x00, 0x10) == 0) {
            return;
        }
        clear_speed(m, x);
        field(m, ram_obj_pos_Y_lo, x) &= 0xF0;
        if (field(m, ram_obj_0634, x) == 0x02) field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + 0x04);
        field(m, ram_obj_stun_timer, x) = 0x0B;
        return;
    }
    case 0x10: {   // throwing: the subweapon's own routine (sub_A574)
        set_side(m, x);
        uint8_t was = field(m, ram_obj_stun_timer, x);
        field(m, ram_obj_stun_timer, x) = m.read(uint16_t(lbl::tbl_A599 + uint8_t(was - 0x10)));
        field(m, ram_obj_id, x) = field(m, ram_obj_0634, x);
        bool done = player_routine(m, x, 0x05);
        x = m.ram[ram_006C_object_index];
        field(m, ram_obj_stun_timer, x) = was;
        field(m, ram_obj_id, x) = 0x0B;
        if (!done) return;
        field(m, ram_obj_stun_timer, x) = 0x0C;
        field(m, ram_obj_anim_id, x) = 0x02;
        return;
    }
    case 0x13: {   // the whip (sub_A976, on slot 5)
        flags(m, x, con_obj_flag_20);
        field(m, ram_obj_id, x) = field(m, ram_obj_0634, x);
        uint8_t was = field(m, ram_obj_stun_timer, x);
        field(m, ram_obj_stun_timer, x) = 0x18;
        uint8_t w = 0x05;
        field(m, ram_obj_id, w) = field(m, ram_obj_0634, w);
        m.ram[ram_0001_t008_flag] = player_routine(m, w, 0x07) ? 0x01 : 0x00;
        field(m, ram_obj_0634, w) = field(m, ram_obj_id, w);
        field(m, ram_obj_id, w) = 0x0F;
        if (field(m, ram_061D_obj, w) != 0) {
            uint8_t k = field(m, ram_obj_0634, w);
            field(m, ram_obj_0658_damage_type, w) = m.read(uint16_t(lbl::tbl_A9D4 + k));
            m.ram[ram_00BA] = 0x40;
            m.ram[ram_00BC_data_index] = m.read(uint16_t(lbl::tbl_A9D8 + k));
            m.ram[ram_00BB_table_index] = m.read(uint16_t(lbl::tbl_A9DC + k));
        }
        x = m.ram[ram_006C_object_index];
        field(m, ram_obj_stun_timer, x) = was;
        field(m, ram_obj_id, x) = 0x0B;
        bool done = m.ram[ram_0001_t008_flag] & 0x01;
        m.ram[ram_0001_t008_flag] >>= 1;
        if (!done) return;
        field(m, ram_obj_stun_timer, x) = 0x0B;
        field(m, ram_obj_anim_id, x) = 0x02;
        return;
    }
    case 0x19: {   // beaten: 5000 points, bursting into flames
        play_sound(m, con_dmc_boss_death);
        m.ram[ram_pause_ability_flag] = 0x01;   // sub_0x03E5DE_forbid_pausing
        m.ram[ram_0000_t046_add + 3] = 0;
        m.ram[ram_0000_t046_add + 1] = 0;
        m.ram[ram_0000_t046_add + 2] = 0x50;
        far_call(m, 0x80, add_score);   // sub_E777
        for (uint8_t j = 0x02; j < 0x06; j++)
            for (uint16_t f : {ram_obj_anim_id, ram_obj_id, ram_obj_pos_X_lo, ram_obj_pos_Y_lo, ram_obj_flags}) field(m, f, j) = 0;
        x = m.ram[ram_006C_object_index];
        m.ram[ram_0000_t053_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);   // sub_A6A2: four flames round it
        m.ram[ram_0001_t009_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, x);
        m.ram[ram_0002_t022] = 0;
        for (uint8_t j = 0x03; j < 0x07; j++) {
            uint8_t k = m.ram[ram_0002_t022];
            field(m, ram_obj_pos_X_lo, j) = uint8_t(m.ram[ram_0000_t053_pos_X_lo] + m.read(uint16_t(lbl::tbl_A6DF_position + k)));
            field(m, ram_obj_pos_Y_lo, j) = uint8_t(m.ram[ram_0001_t009_pos_Y_lo] + m.read(uint16_t(lbl::tbl_A6DF_position + k + 1)));
            flags(m, j, con_obj_flag_10);
            prepare_animation(m, j, con_obj_type_0E, 0x08);
            field(m, ram_obj_spr_A, j) = 0;
            m.ram[ram_0002_t022] += 2;
        }
        x = m.ram[ram_006C_object_index];
        flags(m, x, con_obj_flag_10 | con_obj_flag_20);
        clear_speed(m, x);
        field(m, ram_obj_config, x) = 0xB4;
        field(m, ram_obj_stun_timer, x)++;
        return;
    }
    case 0x1A:
        if (--field(m, ram_obj_config, x) == 0) field(m, ram_obj_stun_timer, x)++;
        for (uint8_t j = 0x03; j < 0x07; j++) animate(m, j);
        x = m.ram[ram_006C_object_index];
        field(m, ram_obj_0634, x) = (m.ram[ram_frm_cnt] >> 2) & 0x03;
        return look(m, x);
    case 0x1B: {   // gone: the orb (bank $92's sub_87F4)
        for (uint8_t j : {uint8_t(1), uint8_t(3), uint8_t(4), uint8_t(5), uint8_t(6)}) field(m, ram_obj_anim_id, j) = 0;
        m.ram[ram_07F3] = 0x02;
        m.ram[ram_0000_t025_jmp] = m.read(lbl::tbl_A769);
        m.ram[ram_0000_t025_jmp + 1] = m.read(uint16_t(lbl::tbl_A769 + 1));
        uint8_t back = m.read(0x8000);
        m.ram[ram_000E_t008_prg_bank_id] = 0x92;
        prg_bankswitch(m, 0x92);
        boss_death(m, x, 0x92, y_in);
        prg_bankswitch(m, back);
        x = m.ram[ram_006C_object_index];
        field(m, ram_obj_anim_id, x) = 0;
        field(m, ram_obj_id, x) = 0;
        return;
    }
    default:   // 12, 1C (and 14 / 15, data)
        return;
    }
}

void fight_0B(Machine& m, uint8_t x) {   // ofs_042_0x0325AB_0B
    field(m, ram_obj_0658_damage_type, x) = 0;
    field(m, ram_obj_ai_script, x) = 0;
    field(m, ram_obj_stun_timer, x) = 0;
    flags(m, x, con_obj_flag_20 | con_obj_flag_40);
    field(m, ram_obj_facing, x) = 0x01;
    field(m, ram_obj_anim_id, x) = 0;
    m.ram[ram_00B0_oam_flag] = 0x01;
    if (m.ram[ram_0078_flag] != 0) m.ram[ram_07F3] = 0;
}

void intro_0B(Machine& m, uint8_t x) {   // ofs_063_0x032620_0B
    damage_92(m, x, 0x03);
    uint8_t y = m.cpu.y;
    bool check = true;
    if (m.ram[ram_hp_boss] == 0) {   // bra_A5C1
        x = m.ram[ram_006C_object_index];
        if (field(m, ram_obj_stun_timer, x) < 0x19) {
            flags(m, x, con_obj_flag_10);
            field(m, ram_obj_stun_timer, x) = 0x19;
        }
        check = false;
    } else if (field(m, ram_obj_066A, x) != 0) {   // bra_A5F2: hit: stunned 12 frames
        field(m, ram_obj_066A, x) = 0;
        field(m, ram_obj_stun_timer, x) |= 0x80;
        field(m, ram_obj_config, x) = 0x0C;
        m.ram[ram_07EE] = field(m, ram_obj_flags, x);
        flags(m, x, con_obj_flag_10 | con_obj_flag_20);
    }
    if (check) {   // sub_A66E: the player changed character: changing too
        x = m.ram[ram_006C_object_index];
        uint8_t s = field(m, ram_obj_stun_timer, x);
        if (s >= 0x0B && s < 0x19 && m.ram[ram_plr_id] != field(m, ram_obj_0634, x)) field(m, ram_obj_stun_timer, x) = 0x05;
    }
    x = m.ram[ram_006C_object_index];
    uint8_t s = field(m, ram_obj_stun_timer, x);
    if (s & 0x80) {   // bra_A5D8
        if (--field(m, ram_obj_config, x) != 0) return;
        field(m, ram_obj_stun_timer, x) = s & 0x7F;
        flags(m, x, m.ram[ram_07EE]);
        m.ram[ram_07EF] = 0x01;
        return;
    }
    m.cpu.y = y;
    state(m, x, s, y);
}

// ofs_063_0x032474_0F: its weapon: the subweapon's routine (bank $9C's
// entry 04), as the player's.
void intro_0F(Machine& m, uint8_t x) {
    uint8_t phase = field(m, ram_obj_0646, x);
    if (phase == 0 || phase == 0x01) return;
    field(m, ram_obj_066A, x) = 0;
    field(m, ram_obj_id, x) = field(m, ram_obj_0634, x);
    player_routine(m, x, 0x04);
    uint8_t id = field(m, ram_obj_id, x);
    if (id == 0) return;
    field(m, ram_obj_type, x) = (id == 0x08 || id == 0x09) ? con_obj_type_16 : field(m, ram_obj_type, 0x01);
    field(m, ram_obj_id, x) = 0x0F;
}

}  // namespace

bool run_handler_98(Machine& m, uint8_t x, uint16_t at) {
    if (at == 0xA59B) fight_0B(m, x);
    else if (at == 0xA610) intro_0B(m, x);
    else if (at == 0xA464) intro_0F(m, x);
    else return false;
    return true;
}

}  // namespace game::objects::boss
