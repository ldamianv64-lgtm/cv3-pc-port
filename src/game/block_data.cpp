// Block data lookups (bank_FF.asm $E935-$EBB8): what the room's map holds
// at a point, for code outside the level engine: a metatile's attribute
// (its palette), the 2x2 tiles of a quarter of a metatile, raw map bytes.
//
// Each maps the bank holding the room data (bank $8C, $8E or $90 by
// stage) and maps back the caller's ($84 for the level objects, $82 for
// the cutscenes, or the bank it found mapped), as the original does. The
// results go to fixed scratch addresses ($10-$16) the callers read.
#include "game/kernel.h"
#include "game/level_engine.h"
#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

void set_pointer(Machine& m, uint16_t zp, uint16_t to) {
    ram(m, zp) = uint8_t(to);
    ram(m, uint16_t(zp + 1)) = uint8_t(to >> 8);
}
uint16_t pointer(Machine& m, uint16_t zp) { return uint16_t(ram(m, zp) | ram(m, uint16_t(zp + 1)) << 8); }
uint8_t at_pointer(Machine& m, uint16_t zp, uint8_t y) { return m.read(uint16_t(pointer(m, zp) + y)); }
void add_to_pointer(Machine& m, uint16_t zp, uint16_t delta) { set_pointer(m, zp, uint16_t(pointer(m, zp) + delta)); }

void bank_back(Machine& m, uint8_t bank) { prg_bankswitch(m, bank); }

uint8_t current_bank_id(Machine& m) { return m.read(0x8000); }   // every bank's first byte

// sub_EB50_prg_bank_8C_or_8E: the room data of the stages but the Caves of Alucard (bank $8E).
void bank_8c_or_8e(Machine& m) {
    uint8_t stage = ram(m, ram_blk_id_hi);
    bank_back(m, stage == 0x07 ? con_prg_bank + 0x8E : con_prg_bank + 0x8C);
}

// sub_EBAA_prg_bankswitch_8E_or_90: bank $90 for the first four stages, $8E after.
void bank_8e_or_90(Machine& m) {
    uint8_t stage = ram(m, ram_blk_id_hi);
    bank_back(m, stage < 0x04 ? con_prg_bank + 0x90 : con_prg_bank + 0x8E);
}

void bank_82(Machine& m) { bank_back(m, con_prg_bank + 0x82); }   // loc_EBA5_prg_bankswitch_82

// sub_EA3D_prepare_blk_data_pointers: the room part's map at $00/$01 (via tbl_D5D4_blk_data).
void map_pointer(Machine& m) {
    set_pointer(m, ram_0000_t00C_blk_data_ptr_main, word(m, uint16_t(lbl::tbl_D5D4_blk_data + uint8_t(ram(m, ram_blk_id_hi) << 1))));
    uint8_t y = uint8_t(ram(m, ram_blk_id_lo) << 1);
    set_pointer(m, ram_0010_t000_data_blk_data_ptr_sub,
                uint16_t(at_pointer(m, ram_0000_t00C_blk_data_ptr_main, y) | at_pointer(m, ram_0000_t00C_blk_data_ptr_main, uint8_t(y + 1)) << 8));
    y = uint8_t((ram(m, ram_blk_id_fr) << 1) + 1);
    ram(m, ram_0000_t00B_blk_data) = at_pointer(m, ram_0010_t000_data_blk_data_ptr_sub, y++);
    ram(m, ram_0000_t00B_blk_data + 1) = at_pointer(m, ram_0010_t000_data_blk_data_ptr_sub, y);
}

// sub_EA0D_get_nametable_attribute: stage `stage`'s attribute list
// (tbl_D610) at entry ram_0011: ram_0011 the attribute.
void attribute_of(Machine& m, uint8_t stage) {
    uint8_t y = uint8_t(stage << 1);
    set_pointer(m, ram_0000_t01B_nmt_attr_data, word(m, uint16_t(lbl::tbl_D610_nametable_attributes + y)));
    ram(m, ram_0011_t007_nametable_attribute) = at_pointer(m, ram_0000_t01B_nmt_attr_data, ram(m, ram_0011_t003_nmt_attr_data_index));
}

// sub_EA20: the map pointer moved to screen ram_0010 (tbl_EA67_offset);
// ram_0011 the column of x ram_0011.
void screen_offset(Machine& m) {
    add_to_pointer(m, ram_0000_t00B_blk_data, word(m, uint16_t(lbl::tbl_EA67_offset + uint8_t(ram(m, ram_0010_t00B) << 1))));
    ram(m, ram_0011_t005) = ram(m, ram_0011_t004) >> 5;
}

// sub_E9FB_get_nametable_attribute: the attribute of the metatile at line `y` (from the map's top) in that column.
void attribute_at_line(Machine& m, uint8_t y) {
    ram(m, ram_0011_t006_blk_data_index) = uint8_t(uint8_t((y & 0xE0) >> 2) + ram(m, ram_0011_t005));
    ram(m, ram_0011_t003_nmt_attr_data_index) = at_pointer(m, ram_0000_t00B_blk_data, uint8_t(ram(m, ram_0011_t006_blk_data_index) + 1));
    attribute_of(m, ram(m, ram_blk_id_hi));
}

}  // namespace

// sub_0x03E945: in a vertical room, the attribute of the metatile at
// screen point ($15, $14) (the map scrolled by the camera: 240 lines a screen).
void attribute_at_point_vertical(Machine& m) {
    uint8_t bank = current_bank_id(m);
    map_bank(m, ram(m, ram_blk_id_hi));
    ram(m, ram_0014_t007_pos_Y_lo) = uint8_t(ram(m, ram_0014_t007_pos_Y_lo) - 0x28);
    map_pointer(m);
    uint8_t screen = ram(m, ram_cam_pos_hi);
    unsigned line = ram(m, ram_cam_pos_lo) + ram(m, ram_0014_t007_pos_Y_lo);
    if (line > 0xFF || line >= 0xF0) {
        line = uint8_t(line) + 0x10;
        screen++;
    }
    ram(m, ram_0010_t00A) = uint8_t(line);
    // The screen's part of the map: $40 bytes a screen, past the length byte.
    uint16_t offset = uint16_t(screen << 6);
    ram(m, ram_0011_t001) = uint8_t(offset);
    add_to_pointer(m, ram_0000_t00B_blk_data, uint16_t(offset + 1));
    select_room_bank(m);
    ram(m, ram_0011_t002) = ram(m, ram_0015_t008_pos_X_lo) >> 5;
    uint8_t y = uint8_t(((ram(m, ram_0010_t00A) & 0xE0) >> 2) | ram(m, ram_0011_t002));
    ram(m, ram_0011_t003_nmt_attr_data_index) = at_pointer(m, ram_0000_t00B_blk_data, y);
    uint8_t stage = ram(m, ram_blk_id_hi);
    if (stage == 0x0E && ram(m, ram_blk_id_lo) == 0 && ram(m, ram_blk_id_fr) == 0x01) stage = 0x01;   // (unused)
    map_bank(m, stage);   // sub_C902_select_prg_bank_for_blk_2
    attribute_of(m, stage);
    bank_back(m, bank);
}

// sub_0x03E9C3: the attribute under the player (16 lines above its feet)
// at map column ram_000E, screen ram_000F, from the room data in `data_bank`.
void attribute_under_player(Machine& m, uint8_t data_bank) {
    uint8_t bank = current_bank_id(m);
    prg_bankswitch(m, data_bank);
    map_pointer(m);
    ram(m, ram_0011_t004) = ram(m, ram_000E_t014_blk_id_fr_x2);
    ram(m, ram_0010_t00B) = ram(m, ram_000F_t015);
    screen_offset(m);
    attribute_at_line(m, uint8_t(ram(m, ram_plr_pos_Y_lo) - 0x10));
    bank_back(m, bank);
}

// sub_0x03E9E6_get_nametable_attribute_from_blk_data: the attribute under
// object x (32 lines above it); bank $84 after.
void attribute_under_object(Machine& m, uint8_t x) {
    bank_8c_or_8e(m);
    map_pointer(m);
    unsigned column = ram(m, uint16_t(ram_obj_pos_X_lo + x)) + ram(m, ram_cam_pos_lo);
    ram(m, ram_0011_t004) = uint8_t(column);
    ram(m, ram_0010_t00B) = uint8_t(ram(m, ram_cam_pos_hi) + (column >> 8));
    screen_offset(m);
    attribute_at_line(m, uint8_t(ram(m, uint16_t(ram_obj_pos_Y_lo + x)) - 0x20));
    bank_back(m, con_prg_bank + 0x84);
}

namespace {

// sub_EB29_calculate_data_index: object x's metatile in the screen's map (ram_0011).
void object_map_index(Machine& m, uint8_t x) {
    uint8_t column = uint8_t(ram(m, uint16_t(ram_obj_pos_X_lo + x)) + ram(m, ram_cam_pos_lo)) >> 5;
    uint8_t row = uint8_t((uint8_t(ram(m, uint16_t(ram_obj_pos_Y_lo + x)) - 0x20) & 0xE0) >> 2);
    ram(m, ram_0011_t00C_data_index) = uint8_t(row + column);
}

}  // namespace

// sub_0x03EA99_get_nametable_attribute_from_blk_data: object x's
// metatile's attribute, from the map at $00/$01; bank $84 after.
void object_attribute(Machine& m, uint8_t x) {
    bank_8c_or_8e(m);
    object_map_index(m, x);
    ram(m, ram_0011_t00D_nmt_attr_data_index) = at_pointer(m, ram_0000_t00E_nmt_attr_index_data, ram(m, ram_0011_t00C_data_index));
    set_pointer(m, ram_0000_t00F_data, word(m, uint16_t(lbl::tbl_D610_nametable_attributes + uint8_t(ram(m, ram_blk_id_hi) << 1))));
    ram(m, ram_0011_t008_nametable_attribute) = at_pointer(m, ram_0000_t00F_data, ram(m, ram_0011_t00D_nmt_attr_data_index));
    bank_back(m, con_prg_bank + 0x84);
}

namespace {

// loc_EACA_get_2x2_block: quarter ram_0009 (tbl_EB21) of metatile
// ram_0011: its 4 tiles (tbl_EB25_index) in ram_0010-0013; bank $84 after.
void quarter_tiles(Machine& m) {
    ram(m, ram_0009_t02A) = m.read(uint16_t(lbl::tbl_EB21 + ram(m, ram_0009_t011)));
    uint16_t offset = uint16_t((ram(m, ram_0011_t00A_pointer_lo) << 4) + ram(m, ram_0009_t02A));   // 16 bytes a metatile
    ram(m, ram_0011_t00A_pointer_lo) = uint8_t(offset);
    ram(m, ram_0010_t00C_pointer_hi) = uint8_t(offset >> 8);
    set_pointer(m, ram_0000_t00D_data,
                uint16_t(word(m, uint16_t(lbl::tbl_D5F2_4x4_tile_blocks + uint8_t(ram(m, ram_blk_id_hi) << 1))) + offset));
    for (uint8_t x = 0; x < 4; x++)
        ram(m, uint16_t(ram_0010_t012_2x2_block + x)) = at_pointer(m, ram_0000_t00D_data, m.read(uint16_t(lbl::tbl_EB25_index + x)));
    ram(m, ram_0009_t002_loop_counter) = 0;
    bank_back(m, con_prg_bank + 0x84);
}

}  // namespace

// sub_0x03EABF_get_tiles_for_2x2_block___1: of metatile k of bank $8C's list.
void quarter_tiles_of_listed(Machine& m, uint8_t k) {
    prg_bankswitch(m, con_prg_bank + 0x8C);
    ram(m, ram_0011_t00A_pointer_lo) = m.read(uint16_t(lbl::tbl_0x01BE01_4x4_blocks_indexes + k));
    quarter_tiles(m);
}

// sub_0x03EACE_get_tiles_for_2x2_block___2: of object x's metatile (map at $00/$01).
void quarter_tiles_at_object(Machine& m, uint8_t x) {
    bank_8c_or_8e(m);
    object_map_index(m, x);
    ram(m, ram_0011_t00A_pointer_lo) = at_pointer(m, ram_0000_t01A_nmt_attr_index_data, ram(m, ram_0011_t00C_data_index));
    quarter_tiles(m);
}

// The cutscenes' lookups (bank $82 after each).
void cutscene_map_pointer(Machine& m) {   // sub_0x03EB6D_prepare_blk_data_pointers
    bank_8e_or_90(m);
    map_pointer(m);
    bank_82(m);
}

void cutscene_tile_blocks(Machine& m, uint8_t stage) {   // sub_0x03EB76_prepare_tile_blocks_pointers
    bank_8e_or_90(m);
    set_pointer(m, ram_0002_t01D_data_pointer, word(m, uint16_t(lbl::tbl_D5F2_4x4_tile_blocks + uint8_t(stage << 1))));
    bank_82(m);
}

void cutscene_attributes(Machine& m, uint8_t stage) {   // sub_0x03EB86_prepare_nametable_attributes_pointers
    bank_8e_or_90(m);
    set_pointer(m, ram_0002_t008_data, word(m, uint16_t(lbl::tbl_D610_nametable_attributes + uint8_t(stage << 1))));
    bank_82(m);
}

void cutscene_map_byte(Machine& m, uint8_t y) {   // sub_0x03EB96
    bank_8e_or_90(m);
    ram(m, ram_0000_t049) = at_pointer(m, ram_0000_t00B_blk_data, y);
    bank_82(m);
}

void cutscene_attribute(Machine& m) {   // sub_0x03EBA0_read_nametable_attribute
    bank_8e_or_90(m);
    ram(m, ram_0016_t00A_nametable_attribute) = at_pointer(m, ram_0002_t008_data, ram(m, ram_0000_t079));
    bank_82(m);
}

void cutscene_map_byte_at(Machine& m) {   // sub_0x03EBAC_read_byte_from_blk_data
    bank_8e_or_90(m);
    ram(m, ram_0002_t01C) = at_pointer(m, ram_0000_t00B_blk_data, ram(m, ram_0002_t01B_blk_data_index));
    bank_82(m);
}

}  // namespace game
