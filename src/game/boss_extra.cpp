// The boss handlers outside banks $86 / $92: the red orb (bank $90) and
// object 2C (bank $8A), run with their bank mapped.
#include "game/boss_internal.h"

namespace game::objects::boss {

namespace {

uint8_t distance(uint8_t a, uint8_t b) { return a >= b ? uint8_t(a - b) : uint8_t(b - a); }

// ofs_063_0x023EE9_16_red_orb: falling to the floor; touched: the stage
// cleared (its music, and the main script on to 11).
void red_orb(Machine& m, uint8_t x) {
    field(m, ram_obj_0658_damage_type, x) = 0;
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    if (field(m, ram_obj_ai_subscript, x) == 0x01 && block_at_object(m, x, 0x00, 0x08) != 0) {
        field(m, ram_obj_spd_X_lo, x) = 0;   // sub_0x03FED8_clear_XY_speed
        field(m, ram_obj_spd_X_fr, x) = 0;
        field(m, ram_obj_spd_Y_lo, x) = 0;
        field(m, ram_obj_spd_Y_fr, x) = 0;
        field(m, ram_obj_ai_subscript, x)++;
    }
    if (script_of(m, x) == 0x63 && field(m, ram_obj_ai_subscript, x) < 0x02) return;
    if (distance(m.ram[ram_plr_pos_Y_lo], field(m, ram_obj_pos_Y_lo, x)) >= 0x10) return;
    m.ram[ram_0017_tFFF_useless] = 0;   // sub_BF58_get_player_X_distance_to_orb
    m.ram[ram_0000_t10A_X_distance_to_orb] = uint8_t(m.ram[ram_plr_pos_X_lo] - field(m, ram_obj_pos_X_lo, x));
    if (m.ram[ram_plr_pos_X_lo] < field(m, ram_obj_pos_X_lo, x)) {
        m.ram[ram_0017_tFFF_useless] = 0x01;
        m.ram[ram_0000_t10A_X_distance_to_orb] = uint8_t(-m.ram[ram_0000_t10A_X_distance_to_orb]);
    }
    if (distance(m.ram[ram_plr_pos_Y_lo], field(m, ram_obj_pos_Y_lo, x)) >= 0x28 && field(m, ram_obj_id, x) == 0x01)   // (unused)
        m.ram[ram_0017_tFFF_useless] = field(m, ram_obj_facing, x);
    if (m.ram[ram_0000_t10A_X_distance_to_orb] >= 0x08) return;
    m.ram[ram_pause_ability_flag] = 0x01;   // sub_0x03E5DE_forbid_pausing
    play_sound(m, m.ram[ram_blk_id_hi] == 0x0E ? con_music_all_clear : con_music_blk_clear);   // (Final Clock Tower)
    m.ram[ram_00C1_obj_id] = 0;
    field(m, ram_obj_id, x) = 0;
    field(m, ram_obj_flags, x) = 0;
    field(m, ram_obj_anim_id, x) = 0;
    for (uint8_t k = 0x07; k != 0; k--) m.ram[ram_07EC + k] = 0;
    m.ram[ram_07EC] = 0;
    m.ram[ram_002A_script] = con_002A_11;
}

// ofs_042_0x017C85_2C: a ring of 5-8 pieces (2C) flying out, each a step
// further along its way from the first (the MMC5 multiplier).
void ring_2C(Machine& m, uint8_t x) {
    uint8_t step = field(m, ram_obj_ai_subscript, x);
    switch (step) {
    case 0x00: {
        play_sound(m, con_sfx_44);
        uint8_t y = x;
        m.ram[ram_0000_t10E_counter] = 0;
        m.ram[ram_0001_t04C_counter] = uint8_t((m.ram[ram_frm_cnt] & 0x03) + 0x05);
        do {
            field(m, ram_obj_ai_script, y) = 0x80;
            field(m, ram_obj_anim_id, y) = 0;
            field(m, ram_obj_id, y) = 0x2C;
            field(m, ram_obj_ai_subscript, y) = 0x01;
            field(m, ram_obj_config, y) = m.ram[ram_0000_t10E_counter];
            field(m, ram_061D_obj, y) = x;
            field(m, ram_obj_stun_timer, y) = field(m, ram_obj_stun_timer, x) & 0x1F;
            field(m, ram_obj_pos_X_lo, y) = field(m, ram_obj_pos_X_lo, x);
            field(m, ram_obj_pos_Y_lo, y) = field(m, ram_obj_pos_Y_lo, x);
            field(m, ram_obj_flags, y) = con_obj_flag_20;
            y++;
        } while (++m.ram[ram_0000_t10E_counter] != m.ram[ram_0001_t04C_counter]);
        x = m.ram[ram_006C_object_index];
        field(m, ram_obj_ai_subscript, x)++;
        return;
    }
    case 0x01:
        field(m, ram_obj_ai_subscript, x)++;
        return;
    case 0x02: {
        uint8_t k = field(m, ram_obj_stun_timer, x) & 0xFE;
        uint8_t anim = field(m, ram_obj_anim_id, x) = m.read(uint16_t(lbl::tbl_BD3D + k));
        field(m, ram_obj_type, x) = (anim == 0xDE || anim == 0xDC) ? con_obj_type_0A : con_obj_type_10;
        field(m, ram_obj_facing, x) = m.read(uint16_t(lbl::tbl_BD3D + k + 1));
        uint8_t half = m.ram[ram_0002_t047_obj_state] = uint8_t(field(m, ram_obj_stun_timer, x) >> 1);
        uint8_t sx = m.read(uint16_t(lbl::tbl_BD6D_offset_for_spd_X + half));
        field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_BD7D_speed + sx));
        field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_BD7D_speed + sx + 1));
        uint8_t sy = m.read(uint16_t(lbl::tbl_BD5D_offset_for_spd_Y + half));
        field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_BD7D_speed + sy));
        field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_BD7D_speed + sy + 1));
        if (field(m, ram_obj_config, x) == 0) field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
        field(m, ram_obj_0658_damage_type, x) = 0x30;
        field(m, ram_obj_ai_subscript, x)++;
        return;
    }
    case 0x03:
        break;
    default:   // 04
        return;
    }
    field(m, ram_obj_spr_A, x) = (m.ram[ram_frm_cnt] & 0x01) ? 0x03 : 0x00;
    if (field(m, ram_obj_config, x) == 0) {   // the first: the others follow it until it's gone
        uint8_t px = field(m, ram_obj_pos_X_lo, x);
        uint8_t py = field(m, ram_obj_pos_Y_lo, x);
        if (block_at_object(m, x, 0x00, 0x00) == 0 && px >= 0x04 && px < 0xFC && py >= 0x20 && py < 0xEC) return;
        field(m, ram_obj_id, x) = 0;
        field(m, ram_obj_anim_id, x) = 0;
        for (uint8_t i = uint8_t(x + 1); field(m, ram_obj_id, i) == 0x2C; i++) {
            if (--field(m, ram_obj_config, i) == 0)
                field(m, ram_obj_flags, i) = con_obj_flag_20 | con_obj_flag_40;
            else
                field(m, ram_061D_obj, i)++;
        }
        return;
    }
    uint8_t half = m.ram[ram_0002_t040] = uint8_t(field(m, ram_obj_stun_timer, x) >> 1);   // loc_BDEA
    m.write(0x5205, m.read(uint16_t(lbl::tbl_BE96 + half)));
    m.write(0x5206, field(m, ram_obj_config, x));
    m.ram[ram_0000_t10F_pos_X_lo] = m.read(0x5205);
    m.write(0x5205, m.read(uint16_t(lbl::tbl_BEA6 + half)));
    m.write(0x5206, field(m, ram_obj_config, x));
    m.ram[ram_0001_t04D_pos_Y_lo] = m.read(0x5205);
    uint8_t lead = field(m, ram_061D_obj, x);
    bool far;   // sub_BE56: its place along the way reached
    if (m.read(uint16_t(lbl::tbl_BE85 + half)))
        far = distance(field(m, ram_obj_pos_Y_lo, lead), field(m, ram_obj_pos_Y_lo, x)) >= m.ram[ram_0001_t04D_pos_Y_lo];
    else
        far = distance(field(m, ram_obj_pos_X_lo, lead), field(m, ram_obj_pos_X_lo, x)) >= m.ram[ram_0000_t10F_pos_X_lo];
    if (!far) return;
    uint8_t way = field(m, ram_obj_stun_timer, x);
    if (way >= 0x18 || way < 0x08)
        field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, lead) + m.ram[ram_0001_t04D_pos_Y_lo]);
    else
        field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, lead) - m.ram[ram_0001_t04D_pos_Y_lo]);
    if (way < 0x10)
        field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, lead) - m.ram[ram_0000_t10F_pos_X_lo]);
    else
        field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, lead) + m.ram[ram_0000_t10F_pos_X_lo]);
}

}  // namespace

bool run_handler_far(Machine& m, uint8_t x, uint8_t bank, uint16_t at) {
    if (bank == 0x86) return run_handler_86(m, x, at);
    if (bank == 0x98) return run_handler_98(m, x, at);
    if (bank == 0x90 && at == 0xBED9) {
        red_orb(m, x);
        return true;
    }
    if (bank == 0x8A && at == 0xBC75) {
        ring_2C(m, x);
        return true;
    }
    return false;
}

}  // namespace game::objects::boss
