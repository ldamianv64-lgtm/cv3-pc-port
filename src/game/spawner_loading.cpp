// Loading the spawners and candles of a block as the camera moves
// (bank_94.asm $8001-$84E9).
//
// A block's spawner data (tbl_937F by stage, block and room, into
// ram_0098) differs by scrolling:
// - across: two bytes per 64-pixel column (ram_0076 = camera / 64): the
//   column's spawner (a template, tbl_A03F: script, X, Y, ram_07E6, delay;
//   the column's slot by tbl_840C) and its candle or item (tbl_A644: id,
//   ram_05D8, X, Y; slots $0D-$12, unless taken: the bits at ram_00F0).
//   Six columns are loaded at the start, then one as the camera crosses a
//   column's edge, ahead of the way it moves;
// - up and down: a list of 7-byte entries (camera position, then a
//   spawner or, with bit 7, an object) taken as the camera reaches them
//   (ram_0079 the next one, ram_007A the first not yet reached at the start).
// The original's scratch RAM ($00-$0F) is kept.
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/items.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "game/wide_gameplay.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects {

namespace {

uint8_t& field(Machine& m, uint16_t base, uint8_t x) { return m.ram[base + x]; }

uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

uint8_t data(Machine& m, uint8_t k) {   // (ram_0098_t000_blk_spawner_data),Y
    uint16_t base = uint16_t(m.ram[ram_0098_t000_blk_spawner_data] | m.ram[ram_0098_t000_blk_spawner_data + 1] << 8);
    return m.read(uint16_t(base + k));
}

// sub_801E_prepare_blk_spawner_data_pointers.
void find_block_data(Machine& m) {
    uint16_t stage = word(m, uint16_t(lbl::tbl_937F_blk_spawner_data + uint8_t(m.ram[ram_blk_id_hi] * 2)));
    m.ram[ram_0006_t001_data] = uint8_t(stage);
    m.ram[ram_0006_t001_data + 1] = uint8_t(stage >> 8);
    uint16_t block = word(m, uint16_t(stage + uint8_t(m.ram[ram_blk_id_lo] * 2)));
    m.ram[ram_0004_t000_data] = uint8_t(block);
    m.ram[ram_0004_t000_data + 1] = uint8_t(block >> 8);
    uint16_t room = word(m, uint16_t(block + uint8_t(m.ram[ram_blk_id_fr] * 2)));
    m.ram[ram_0098_t000_blk_spawner_data] = uint8_t(room);
    m.ram[ram_0098_t000_blk_spawner_data + 1] = uint8_t(room >> 8);
}

// sub_8011 / sub_8001: ram_0076 = the camera's column of 64 pixels (2
// further on for sub_8001).
void camera_column(Machine& m, uint8_t ahead) {
    unsigned cam = unsigned(m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]) + ahead;
    m.ram[ram_0076] = uint8_t(cam >> 6);
}

// sub_81E9_clear_object_data.
void clear_object_data(Machine& m, uint8_t i) {
    field(m, ram_obj_id, i) = 0;
    field(m, ram_obj_flags, i) = con_obj_flag_00;
    field(m, ram_obj_anim_id, i) = 0;
    field(m, ram_obj_ai_script, i) = 0;
}

void clear_slot(Machine& m, uint8_t i) {   // sub_0x03FEE7_clear_object_speed_and_data
    clear_object_state(m, i);
}

// A template from a table with two pages (the first quest uses page 1's
// entries $50-$7F as template 0).
uint16_t template_at(Machine& m, uint16_t table, uint8_t k, bool quest_limit) {
    uint8_t twice = uint8_t(k << 1);
    if (!(k & 0x80)) return word(m, uint16_t(table + twice));
    if (quest_limit && m.ram[ram_quest] == 0 && twice >= 0xA0) return word(m, table);
    return word(m, uint16_t(table + 0x100 + twice));
}

// sub_80FC: column ram_0076's spawner and candle, at $09 across ($0A: a
// screen over).
void load_column(Machine& m) {
    uint8_t column = m.ram[ram_0076];
    uint8_t x = m.read(uint16_t(lbl::tbl_840C + column));
    m.ram[ram_000B_t00B_data_index] = uint8_t(column * 2);
    uint16_t t = template_at(m, lbl::tbl_A03F_spawner_templates_data, data(m, m.ram[ram_000B_t00B_data_index]), true);
    m.ram[ram_0000_t007_spawners_data] = uint8_t(t);
    m.ram[ram_0000_t007_spawners_data + 1] = uint8_t(t >> 8);
    uint8_t script = m.read(t);
    field(m, ram_spawner_script, x) = script;
    if (script != con_sp_en_00) {
        unsigned px = m.read(uint16_t(t + 1)) + m.ram[ram_0009_t023_pos_X_lo_spawner];
        field(m, ram_spawner_pos_X_lo, x) = uint8_t(px);
        field(m, ram_07E0_spawner_cfg, x) = uint8_t((m.ram[ram_000A_t038_pos_X_hi_spawner] + (px >> 8)) & 0x01);
        field(m, ram_spawner_pos_Y_lo, x) = m.read(uint16_t(t + 2));
        field(m, ram_07E6_spawner_cfg, x) = m.read(uint16_t(t + 3));
        field(m, ram_spawner_delay, x) = m.read(uint16_t(t + 4));
        // The object it spawned last no longer belongs to it.
        field(m, ram_obj_flags, uint8_t(field(m, ram_spawner_subscript, x) >> 4)) &= uint8_t(~con_obj_flag_04);
        field(m, ram_spawner_subscript, x) = 0;
    }
    // bra_8178_skip: no candles in the Final Clock Tower's 0E-01-01.
    if (m.ram[ram_blk_id_hi] == 0x0E && m.ram[ram_blk_id_lo] == 0x01 && m.ram[ram_blk_id_fr] == 0x01) return;
    uint8_t i = uint8_t(x + 0x0D);
    m.ram[ram_000F_t016] = m.read(uint16_t(lbl::tbl_844D + column));   // sub_843C
    bool taken = m.ram[ram_00F0 + m.read(uint16_t(lbl::tbl_846D + column))] & m.ram[ram_000F_t016];
    uint8_t candle = taken ? 0 : data(m, uint8_t(m.ram[ram_000B_t00B_data_index] + 1));
    if (candle == 0) {   // bra_81E6_remove_object
        clear_slot(m, i);
        clear_object_data(m, i);
        return;
    }
    uint16_t c = template_at(m, lbl::tbl_A644_candles_spawn_data, candle, false);
    m.ram[ram_0000_t006_data] = uint8_t(c);
    m.ram[ram_0000_t006_data + 1] = uint8_t(c >> 8);
    clear_slot(m, i);
    field(m, ram_obj_id, i) = m.read(c);
    field(m, ram_05D8_obj, i) = m.read(uint16_t(c + 1));
    unsigned px = m.read(uint16_t(c + 2)) + m.ram[ram_0009_t023_pos_X_lo_spawner];
    field(m, ram_obj_pos_X_lo, i) = uint8_t(px);
    field(m, ram_obj_flags, i) = uint8_t((m.ram[ram_000A_t038_pos_X_hi_spawner] + (px >> 8)) & 0x01);
    field(m, ram_obj_pos_Y_lo, i) = m.read(uint16_t(c + 3));
    field(m, ram_obj_ai_script, i) = m.read(uint16_t(lbl::tbl_8325 + uint8_t(field(m, ram_obj_id, i) - 0x90)));
    field(m, ram_obj_0646, i) = column;
}

// sub_831D: an entry's camera position ($09 hi, $0A lo) and how far below
// the camera it is ($02 / $03; the next screen's are 16 shorter, screens
// being 240 high). True when within `limit` (Y then $0A, $37 lower).
bool entry_in_view(Machine& m, uint8_t hi, uint8_t k, uint8_t limit, uint16_t lo_addr, uint16_t hi_addr) {
    m.ram[ram_0009_t01A_cam_pos_hi] = hi;
    m.ram[ram_000A_t02F_cam_pos_lo] = data(m, uint8_t(k + 1));
    uint8_t cam_lo = m.ram[ram_cam_pos_lo], cam_hi = m.ram[ram_cam_pos_hi];
    unsigned borrow = m.ram[ram_000A_t02F_cam_pos_lo] < cam_lo;
    m.ram[lo_addr] = uint8_t(m.ram[ram_000A_t02F_cam_pos_lo] - cam_lo);
    m.ram[hi_addr] = uint8_t(hi - cam_hi - borrow);
    if (m.ram[hi_addr] & 0x80) return false;
    uint8_t screens = uint8_t(hi - cam_hi);
    if (screens != 0) {
        if (screens != 1) return false;
        if (m.ram[lo_addr] < 0x10) m.ram[hi_addr]--;
        m.ram[lo_addr] = uint8_t(m.ram[lo_addr] - 0x10);
    }
    if (m.ram[hi_addr] != 0 || m.ram[lo_addr] >= limit) return false;
    m.ram[ram_000A_t030_pos_Y_lo] = uint8_t(m.ram[lo_addr] + 0x37);
    return true;
}

// sub_8271: the entry at ram_0079 (then 7 on): a spawner in a free spawner
// slot, or (bit 7) an object in slots $0D-$12, at height $0A.
void take_entry(Machine& m) {
    uint8_t k = m.ram[ram_0079];
    m.ram[ram_0079] = uint8_t(k + 7);
    uint8_t kind = data(m, uint8_t(k + 2));
    if (!(kind & 0x80)) {
        uint8_t x = 0;   // sub_835B_find_empty_spawner_slot
        while (x < 6 && field(m, ram_spawner_script, x) != con_sp_en_00) x++;
        if (x == 6) return;
        field(m, ram_spawner_script, x) = kind;
        field(m, ram_spawner_pos_X_lo, x) = data(m, uint8_t(k + 3));
        field(m, ram_07E6_spawner_cfg, x) = data(m, uint8_t(k + 5));
        field(m, ram_spawner_delay, x) = data(m, uint8_t(k + 6));
        field(m, ram_spawner_pos_Y_lo, x) = m.ram[ram_000A_t030_pos_Y_lo];
        field(m, ram_07E0_spawner_cfg, x) = 0;
        field(m, ram_spawner_subscript, x) = 0;
        return;
    }
    uint8_t i = 0x0D;   // sub_834D_find_empty_object_slot_0D_12
    while (i < con_max_obj_enemy_index + 1 && field(m, ram_obj_id, i) != 0) i++;
    if (i == con_max_obj_enemy_index + 1) return;
    clear_slot(m, i);
    field(m, ram_obj_flags, i) = con_obj_flag_00;
    field(m, ram_obj_id, i) = kind;
    field(m, ram_obj_pos_X_lo, i) = data(m, uint8_t(k + 3));
    field(m, ram_05D8_obj, i) = data(m, uint8_t(k + 4));
    field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_000A_t030_pos_Y_lo];
    field(m, ram_obj_ai_script, i) = m.read(uint16_t(lbl::tbl_8325 + uint8_t(kind - 0x90)));
}

}  // namespace

// sub_0x028057: across: the six columns from the camera's, none taken.
void load_spawners_across(Machine& m) {
    for (uint8_t i = 0; i < 4; i++) m.ram[ram_00F0 + i] = 0;
    camera_column(m, 0);
    find_block_data(m);
    m.ram[ram_0008_t066] = m.ram[ram_cam_pos_lo] & 0x3F;
    m.ram[ram_0009_t023_pos_X_lo_spawner] = uint8_t(0xC0 - m.ram[ram_0008_t066]);
    m.ram[ram_000A_t038_pos_X_hi_spawner] = 0x01;
    for (m.ram[ram_000C_t00C_loop_counter] = 6; m.ram[ram_000C_t00C_loop_counter] != 0; m.ram[ram_000C_t00C_loop_counter]--) {
        load_column(m);
        m.ram[ram_0076]++;
        unsigned px = m.ram[ram_0009_t023_pos_X_lo_spawner] + 0x40;
        m.ram[ram_0009_t023_pos_X_lo_spawner] = uint8_t(px);
        m.ram[ram_000A_t038_pos_X_hi_spawner] = uint8_t((m.ram[ram_000A_t038_pos_X_hi_spawner] + (px >> 8)) & 0x01);
    }
    m.ram[ram_0077_prev_cam_pos_lo] = 0xFF;
    for (uint8_t i = 0; i < 6; i++) {   // (widescreen gameplay: the columns held)
        uint8_t c = uint8_t(m.ram[ram_0076] - 6 + i);
        m.wide_columns[c % 6] = c;
    }
}

namespace {

// (widescreen gameplay) column c's spawner and candle, placed from the
// camera: its things lie from (c - 1) * 64 in the level.
void load_column_at(Machine& m, int c) {
    int camera = m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo];
    int base = (c - 1) * 64 - camera;
    m.ram[ram_0076] = uint8_t(c);
    m.ram[ram_0009_t023_pos_X_lo_spawner] = uint8_t(base);
    m.ram[ram_000A_t038_pos_X_hi_spawner] = (base < 0 || base > 0xFF) ? 0x01 : 0x00;
    load_column(m);
    m.wide_columns[c % 6] = uint8_t(c);
}

// (widescreen gameplay) instead of a column as the camera crosses one: the
// six columns kept ahead of the way the camera moves, so that what is
// ahead is made before it comes into view in the margins (one column
// behind the screen's side to five past it, the other way the NES's
// window, which reaches only a column past the screen's sides). Columns
// not held are made now.
void load_spawners_wide(Machine& m) {
    uint8_t way = m.ram[ram_camera_movement_direction];
    if (way <= 1) m.wide_way = way;
    int camera = m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo];
    int column = camera >> 6;
    int first = m.wide_way ? column + 1 : column - 1;
    int last_in_room = (m.ram[ram_0071_blk_config_cam_pos_hi] + 1) * 4 + 1;   // as far as the NES's reaches
    for (int c = first; c < first + 6; c++) {
        if (c < 0 || c > last_in_room) continue;
        if (m.wide_columns[c % 6] != c) load_column_at(m, c);
    }
}

}  // namespace

// sub_0x02809A: across, as the camera crosses a column's edge (by speed:
// 1 at 0, 2 at 1, -1 at 0, faster backwards at $3F): the column coming
// into view, 5 columns on or 1 back by the way the camera moves
// (ram_camera_movement_direction).
void load_spawners_scrolling(Machine& m) {
    if (wide::margin(m) != 0) {
        load_spawners_wide(m);
        return;
    }
    uint8_t speed = m.ram[ram_006E_cam_speed];
    if (speed == 0) return;
    uint8_t lo = m.ram[ram_cam_pos_lo];
    uint8_t at;
    if (speed == 2) {
        if ((lo & 0x3F) != 0x01) {
            if ((lo & 0x3F) != 0) return;
            at = lo;
        } else {
            at = lo & 0xFE;
        }
    } else if (speed != 1 && speed != 0xFF && (lo & 0x3F) == 0x3F) {
        at = uint8_t(lo + 1);
    } else {
        if ((lo & 0x3F) != 0) return;
        at = lo;
    }
    if (at == m.ram[ram_0077_prev_cam_pos_lo]) return;   // loc_80C1
    m.ram[ram_0077_prev_cam_pos_lo] = at;
    camera_column(m, 2);
    bool right = m.ram[ram_camera_movement_direction] != 0;
    m.ram[ram_0009_t023_pos_X_lo_spawner] = right ? 0x00 : 0xC0;
    m.ram[ram_0008_t067] = right ? 0x05 : 0x00;
    m.ram[ram_000E_t00E] = lo & 0x3F;
    uint8_t offset = (m.ram[ram_000E_t00E] & 0x20) ? uint8_t(m.ram[ram_000E_t00E] | 0xC0) : m.ram[ram_000E_t00E];
    m.ram[ram_0009_t023_pos_X_lo_spawner] = uint8_t(m.ram[ram_0009_t023_pos_X_lo_spawner] + offset);
    m.ram[ram_0076] = uint8_t(m.ram[ram_0076] + m.ram[ram_0008_t067]);
    m.ram[ram_000A_t038_pos_X_hi_spawner] = 0x01;
    load_column(m);
}

// sub_0x028208: up and down: no spawners; the entries already in view
// taken, ram_0079 left at the first not reached (ram_007A).
void load_spawners_vertical(Machine& m) {
    for (uint8_t x = 0; x < 6; x++) field(m, ram_spawner_script, x) = con_sp_en_00;   // sub_8369_clear_spawners
    m.ram[ram_0079] = 0;
    m.ram[ram_007A] = 0;
    for (;;) {
        find_block_data(m);
        uint8_t k = m.ram[ram_0079];
        uint8_t hi = data(m, k);
        if (hi == 0xFF) break;
        if (entry_in_view(m, hi, k, 0xB9, ram_0002_t039_cam_pos_lo, ram_0003_t017_cam_pos_hi)) {
            m.ram[ram_007A] = uint8_t(m.ram[ram_007A] + 7);
            take_entry(m);
        } else {
            m.ram[ram_0079] = uint8_t(m.ram[ram_0079] + 7);   // bra_8253
        }
    }
    m.ram[ram_0079] = m.ram[ram_007A];
}

// sub_0x028272: up and down, every 16 pixels the camera moves: the next
// entry when it comes into view.
void load_spawners_vertical_scrolling(Machine& m) {
    uint8_t at = m.ram[ram_cam_pos_lo] & 0xF0;
    if (at == m.ram[ram_0077_prev_cam_pos_lo]) return;
    m.ram[ram_0077_prev_cam_pos_lo] = at;
    uint8_t k = m.ram[ram_0079];   // sub_82D7
    uint8_t hi = data(m, k);
    if (hi == 0xFF) return;
    if (!entry_in_view(m, hi, k, 0xB8, ram_0002_t03A_cam_pos_lo, ram_0003_t018_cam_pos_hi)) return;
    take_entry(m);
}

// sub_0x0284AE: items and such in slots 1-$12 gone (but not $93 / $95 for
// Grant, nor $97 and $9F up other than $AF / $B0), and the subweapons.
void clear_items(Machine& m) {
    auto clear = [&](uint8_t i) {   // sub_84D8_clear_obj_data
        field(m, ram_obj_id, i) = 0;
        field(m, ram_obj_anim_id, i) = 0;
        field(m, ram_obj_flags, i) = con_obj_flag_00;
        field(m, ram_obj_pos_X_lo, i) = 0;
        field(m, ram_obj_pos_Y_lo, i) = 0;
    };
    for (uint8_t i = 1; i < con_max_obj_enemy_index + 1; i++) {
        uint8_t id = field(m, ram_obj_id, i);
        if (id < con_index_all_items || id == 0x97) continue;
        if (id == con_index_all_items || id == 0x95) {
            if (m.ram[ram_partner] != con_player_Grant && m.ram[ram_0039] != con_player_Grant) clear(i);
            continue;
        }
        if (id == 0xAF || id == 0xB0 || id < 0x9F) clear(i);
    }
    for (uint8_t i = 0x14; i < 0x17; i++) clear(i);
}

}  // namespace game::objects
