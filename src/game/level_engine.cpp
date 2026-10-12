// The level engine (bank_FF.asm $C900-$D5D3, the fixed bank at $C000):
// rooms, the camera and scrolling.
//
// A stage's rooms (ram_blk_id_hi/lo/fr) come from bank $8C-$90 data
// (tbl_C94B_prg_bank picks it): the room's 4x4 metatile map (ram_0050), its
// tiles (ram_tile_blocks_data) and attributes (ram_005F), its scrolling
// type (ram_blk_scroll_type: horizontal, or vertical with bit 7; $82-$84
// scroll by themselves) and its length (ram_0071).
//
// The map is drawn a column (horizontal rooms) or a row (vertical ones) at
// a time as the camera moves: ram_blk_section is the section (a 32-pixel
// column, or an 8-line band) behind and ahead of the camera, ram_blk_drawing
// how far its drawing got, ram_0052/0053 the map data pointer for each.
// Drawing also fills the collision map (ram_06E0_level_data) from the
// tiles' collision classes (sub_D3B9_convert_byte).
//
// These run with the room's bank mapped, as the original does.
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/level_engine.h"
#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& buffer(Machine& m, int at) { return m.ram[uint16_t(ram_ppu_buffer + uint8_t(at))]; }
uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

void set_pointer(Machine& m, uint16_t zp, uint16_t to) {
    ram(m, zp) = uint8_t(to);
    ram(m, uint16_t(zp + 1)) = uint8_t(to >> 8);
}
uint8_t at_pointer(Machine& m, uint16_t zp, uint8_t y) {
    return m.read(uint16_t((ram(m, zp) | ram(m, uint16_t(zp + 1)) << 8) + y));
}

uint8_t& section(Machine& m, uint8_t side) { return ram(m, uint16_t(ram_blk_section + side)); }
uint8_t& drawing(Machine& m, uint8_t side) { return ram(m, uint16_t(ram_blk_drawing + side)); }

// The nametable a section is in: $20xx or $24xx by its bit 3, swapped
// when ram_0075 says the room starts in the second one.
bool other_nametable(uint8_t sec, uint8_t base) { return ((sec & 0x08) ^ base) != 0; }
uint8_t nametable_base(Machine& m) { return (ram(m, ram_0075) & 0x01) ? 0x08 : 0x00; }

}  // namespace

// --- Banks and room data -----------------------------------------------------------------------

// loc_C90F: the room data's bank, entry y of tbl_C94B_prg_bank.
void map_bank(Machine& m, uint8_t y) {
    m.cpu.a = rc::nz(m.cpu, m.read(uint16_t(lbl::tbl_C94B_prg_bank + y)));
    prg_bankswitch(m, m.cpu.a);
}

// sub_C905_select_proper_prg_bank_for_blk: by stage, except a few rooms of
// the Castle Tower (entries 2, 5) and the Final Clock Tower (1).
void select_room_bank(Machine& m) {
    uint8_t stage = ram(m, ram_blk_id_hi), room = ram(m, ram_blk_id_lo), part = ram(m, ram_blk_id_fr);
    uint8_t y = stage;
    if (stage == 0x0E) {   // Final Clock Tower
        if (room == 0) {
            if (part == 0x01) y = 0x01;
        }
        return map_bank(m, y);
    }
    if (stage != 0x0D) return map_bank(m, y);
    // Castle Tower
    if (room == 0) {
        if (part <= 0x01) y = 0x02;
    } else {
        if (room == 0x02) {
            if (part == 0x02) y = 0x05;
        } else {
            if (room == 0x03) {
                if (part == 0) y = 0x05;
            }
        }
    }
    map_bank(m, y);
}

namespace {

// sub_D49B_prepare_blk_data_pointers: $0A/$0B the room's part list
// (tbl_D5D4_blk_data), ram_0050 the part's metatile map.
void room_pointers(Machine& m) {
    set_pointer(m, ram_0008_t001_data, word(m, uint16_t(lbl::tbl_D5D4_blk_data + uint8_t(ram(m, ram_blk_id_hi) << 1))));
    uint8_t y = uint8_t(ram(m, ram_blk_id_lo) << 1);
    set_pointer(m, ram_000A_t002_data, uint16_t(at_pointer(m, ram_0008_t001_data, y) | at_pointer(m, ram_0008_t001_data, uint8_t(y + 1)) << 8));
    y = uint8_t(ram(m, ram_blk_id_fr) << 1);
    ram(m, ram_000E_t014_blk_id_fr_x2) = y;
    y++;
    ram(m, ram_0050_t000_data) = at_pointer(m, ram_000A_t002_data, y++);
    ram(m, ram_0050_t000_data + 1) = m.cpu.a = at_pointer(m, ram_000A_t002_data, y);
}

}  // namespace

// sub_D067: a room part's data: its scrolling type (tbl_D62E_blk_scroll_type),
// map, length, metatiles and attributes (tbl_D5F2, tbl_D610; the Castle
// Tower's and Final Clock Tower's special rooms their own).
void load_room(Machine& m) {
    map_bank(m, ram(m, ram_blk_id_hi));   // sub_C900_select_prg_bank_for_blk_1
    ram(m, ram_prev_blk_scroll_type) = ram(m, ram_blk_scroll_type);
    uint8_t stage2 = uint8_t(ram(m, ram_blk_id_hi) << 1);
    ram(m, ram_000C_t015_blk_id_hi_x2) = stage2;
    set_pointer(m, ram_0008_t002_blk_scroll_type_data_ptr, word(m, uint16_t(lbl::tbl_D62E_blk_scroll_type + stage2)));
    uint8_t y = uint8_t(ram(m, ram_blk_id_lo) << 1);
    ram(m, ram_000D_tFFF_useless) = y;
    set_pointer(m, ram_000A_t005_blk_scroll_type_data,
                uint16_t(at_pointer(m, ram_0008_t002_blk_scroll_type_data_ptr, y) |
                         at_pointer(m, ram_0008_t002_blk_scroll_type_data_ptr, uint8_t(y + 1)) << 8));
    ram(m, ram_blk_scroll_type) = at_pointer(m, ram_000A_t005_blk_scroll_type_data, ram(m, ram_blk_id_fr));
    room_pointers(m);
    select_room_bank(m);
    ram(m, ram_0071_blk_config_cam_pos_hi) = at_pointer(m, ram_0050_t000_data, 0);
    uint8_t stage = ram(m, ram_blk_id_hi), room = ram(m, ram_blk_id_lo), part = ram(m, ram_blk_id_fr);
    y = stage2;
    // (C as the original's compares leave it.)
    if (stage == 0x0D) {   // Castle Tower
        if (room == 0) {
            if (part <= 0x01) y = 0x02 * 2;
        } else if (room == 0x02) {
            if (part == 0x02) y = 0x05 * 2;
        } else {
            if (room == 0x03 && part == 0) y = 0x05 * 2;
        }
    } else if (stage == 0x0E) {   // Final Clock Tower
        if (room == 0) {
            if (part == 0x01) y = 0x01 * 2;
        }
    } else {
    }
    ram(m, ram_tile_blocks_data) = m.read(uint16_t(lbl::tbl_D5F2_4x4_tile_blocks + y));
    ram(m, ram_tile_blocks_data + 1) = m.read(uint16_t(lbl::tbl_D5F2_4x4_tile_blocks + y + 1));
    ram(m, ram_005F_t000_nametable_attr_data) = m.read(uint16_t(lbl::tbl_D610_nametable_attributes + y));
    ram(m, ram_005F_t000_nametable_attr_data + 1) = m.read(uint16_t(lbl::tbl_D610_nametable_attributes + y + 1));
}

// sub_D3FB: through a room's exit (the part list after the parts: per
// part, the way down and the way up): the next part (and the camera's
// screen), a staircase's choice by height ($D0-$D3, tbl_D75A), or the next room ($F1).
void next_part(Machine& m) {
    map_bank(m, ram(m, ram_blk_id_hi));
    room_pointers(m);
    ram(m, ram_0000_tFF7_useless_01) = 0x01;
    uint8_t parts = uint8_t(at_pointer(m, ram_000A_t002_data, 0) + 1);
    ram(m, ram_0000_t02D) = uint8_t((parts << 1) + 1);
    uint8_t y = uint8_t((ram(m, ram_blk_id_fr) << 1) + ram(m, ram_0000_t02D));
    for (;;) {   // loc_D418_loop
        bool up = ram(m, ram_plr_spd_Y_lo) & 0x80;
        if (up) y++;
        uint8_t exit = at_pointer(m, ram_000A_t002_data, y);
        if ((exit & 0xF0) == 0x80) {
            ram(m, ram_blk_id_fr) = exit & 0x0F;
            return;
        }
        if ((exit & 0xF0) == 0xD0) {   // bra_D460_D0_D3: stairs
            set_pointer(m, ram_000A_t002_data, word(m, uint16_t(lbl::tbl_D75A_stairs_transition_data + uint8_t((exit & 0x0F) << 1))));
            uint8_t kind = at_pointer(m, ram_000A_t002_data, 0);
            if (kind == 0xF1) {   // the next room
                ram(m, ram_blk_id_lo)++;
                ram(m, ram_cam_pos_hi) = at_pointer(m, ram_000A_t002_data, 1);
                ram(m, ram_cam_pos_lo) = 0;
                ram(m, ram_blk_id_fr) = 0;
                return;
            }
            if (kind != 0xF0) return;
            y = ram(m, ram_cam_pos_hi) >= at_pointer(m, ram_000A_t002_data, 1) ? 0x04 : 0x02;   // by the camera's screen
            continue;
        }
        if (ram(m, ram_blk_scroll_type) & 0x80) {   // vertical: part and screen
            ram(m, ram_blk_id_fr) = exit >> 4;
            ram(m, ram_cam_pos_hi) = exit & 0x0F;
            ram(m, ram_cam_pos_lo) = 0;
            ram(m, ram_0058) = 0;
            return;
        }
        ram(m, ram_cam_pos_hi) += exit;
        if (up) {
            ram(m, ram_blk_id_fr)++;
        } else if (--ram(m, ram_blk_id_fr) & 0x80) {
            ram(m, ram_blk_id_fr)++;
        }
        return;
    }
}

namespace {

// --- Metatiles ---------------------------------------------------------------------------------

// loc_CF72: metatile `id`: its 16 tiles at $02/$03, the id in ram_0063.
void metatile(Machine& m, uint8_t id) {
    ram(m, ram_0063_block_id) = id;
    unsigned offset = id << 4;
    ram(m, ram_0002_t004_data + 1) = 0;
    ram(m, ram_0002_t004_data) = adc(m, uint8_t(offset), ram(m, ram_tile_blocks_data), false);
    ram(m, ram_0002_t004_data + 1) = uint8_t(uint8_t(offset >> 8) + ram(m, ram_tile_blocks_data + 1) + (m.cpu.c ? 1 : 0));
}

// sub_CF6C_calculate_pointer_for_4x4_block: the metatile at $10/$11 in the map.
void map_metatile(Machine& m) { metatile(m, at_pointer(m, ram_0010_t002_data, 0)); }

// sub_CF31: the same, but with the stopwatch on in rooms $80/$81 the
// fourth row's metatiles from bank $8C's or $8E's frozen list.
void map_metatile_frozen(Machine& m) {
    if (ram(m, ram_00B3_flag) != 0 && (ram(m, ram_007D) & 0xF0) == 0x80) {
        ram(m, ram_0002_t004_data + 1) = 0;
        uint8_t side = ram(m, ram_00A1);
        if (drawing(m, side) == 0x03) {
            uint8_t y = section(m, side);
            uint16_t list = ram(m, ram_007D) == 0x81 ? lbl::tbl_0x01BE01_4x4_blocks_indexes : lbl::tbl_0x01F49E_4x4_blocks_indexes;
            return metatile(m, m.read(uint16_t(list + y)));
        }
    }
    map_metatile(m);
}

// sub_D3B9_convert_byte: a tile's collision class (Y): the animated tiles'
// thresholds at ram_0770 ($00-$7F) and ram_0778 ($80-$BF), a few fixed
// ones above; others leave Y as it was.
uint8_t collision_class(Machine& m, uint8_t tile, uint8_t y) {
    if (!(tile & 0x80) || tile < 0xC0) {
        uint16_t thresholds = (tile & 0x80) ? ram_0778 : ram_0770;
        for (y = 0; y < 8; y++)
            if (tile < ram(m, uint16_t(thresholds + y))) break;
        return y;
    }
    if (tile == 0xDC || tile == 0xDD) return 0x05;
    if (tile == 0xDE || tile == 0xDF) return 0x07;
    if (tile == 0xE4 || tile == 0xE5) return 0x00;
    return y;
}

// The collision byte for a metatile's 2x2 (its tiles at the buffer's x-4
// and x-2): the left half's class high, the right's low.
uint8_t collision_pair(Machine& m, uint8_t x, uint8_t y, uint16_t scratch) {
    y = collision_class(m, buffer(m, x - 4), y);
    ram(m, scratch) = uint8_t(y << 4);
    y = collision_class(m, buffer(m, x - 2), y);
    return uint8_t(y | ram(m, scratch));
}

// 4 tiles of the metatile from y (sub_CBEA's and the like).
uint8_t copy_4_tiles(Machine& m, uint8_t x, uint8_t& y) {
    for (int i = 0; i < 4; i++) buffer(m, x++) = at_pointer(m, ram_0002_t004_data, y++);
    ram(m, ram_index_ppu_buffer) = x;
    return x;
}

// The section's attribute address: $23C0/$27C0 + tbl_D31F_ppu_address_lo[part] + column.
uint8_t attribute_hi(uint8_t sec, uint8_t base) { return other_nametable(sec, base) ? 0x27 : 0x23; }

// --- Horizontal rooms --------------------------------------------------------------------------

// sub_D02C: map pointer y (ram_0052/0053) for section x's column:
// $30 bytes a screen of 8 columns, 6 a column, past the room's length byte.
void column_pointer(Machine& m, uint8_t side, uint8_t y) {
    uint8_t sec = section(m, side);
    ram(m, ram_0005_t01A_hi) = 0;
    uint8_t v = uint8_t((sec & 0xF8) << 1);
    ram(m, ram_0004_t00D_lo) = v;
    unsigned three = v + v;
    if (three > 0xFF) ram(m, ram_0005_t01A_hi)++;
    three = uint8_t(three) + v;
    if (three > 0xFF) ram(m, ram_0005_t01A_hi)++;
    ram(m, ram_0004_t00D_lo) = uint8_t(three);
    m.cpu.x = uint8_t((sec & 0x07) + 1);
    unsigned lo = m.cpu.x + ram(m, ram_0004_t00D_lo);
    ram(m, ram_0004_t00D_lo) = uint8_t(lo);
    if (lo > 0xFF) ram(m, ram_0005_t01A_hi)++;
    ram(m, uint16_t(ram_0052 + y)) = adc(m, ram(m, ram_0004_t00D_lo), ram(m, ram_0050_t000_data), false);
    ram(m, uint16_t(ram_0053 + y)) = uint8_t(ram(m, ram_0005_t01A_hi) + ram(m, ram_0050_t000_data + 1) + (m.cpu.c ? 1 : 0));
}

// sub_D01D: both sides' pointers (behind, if on the map).
void column_pointers(Machine& m) {
    if (!(section(m, 0) & 0x80)) column_pointer(m, 0, 0);
    column_pointer(m, 1, 2);
}

// sub_D13B: sections behind and ahead of a horizontal camera, and where the room ends (ram_007B).
void horizontal_sections(Machine& m) {
    uint8_t hi = ram(m, ram_cam_pos_hi);
    uint8_t first;
    if (hi & 0x80) first = 0;
    else if (hi == ram(m, ram_0071_blk_config_cam_pos_hi)) first = uint8_t(ram(m, ram_0071_blk_config_cam_pos_hi) << 3);
    else {
        unsigned cam = hi << 8 | ram(m, ram_cam_pos_lo);
        ram(m, ram_0000_t036_cam_pos_hi) = uint8_t(hi >> 3);
        first = uint8_t(uint8_t(cam >> 3) >> 2);
    }
    ram(m, ram_section_behind) = uint8_t(first - 0x02);
    ram(m, ram_section_ahead) = uint8_t(ram(m, ram_section_behind) + 0x0B);
    ram(m, ram_007B) = uint8_t(uint8_t(ram(m, ram_0071_blk_config_cam_pos_hi) << 3) + 0x08);
}

// loc_D004: a horizontal room's drawing from scratch.
void start_horizontal(Machine& m) {
    ram(m, ram_0067) = 0;
    ram(m, ram_scroll_Y) = 0;
    ram(m, ram_00A1) = 0x02;
    ram(m, ram_0066) = ram(m, ram_cam_pos_lo) & 0xE0;
    horizontal_sections(m);
    ram(m, ram_drawing_behind) = 0;
    ram(m, ram_drawing_ahead) = 0;
    column_pointers(m);
}

}  // namespace

// sub_CFF9: (IRQ handler 01: the HUD split) and that.
void horizontal_room(Machine& m) {
    set_irq(m, con_irq_01, 0x2E);
    ram(m, ram_0072_chr_banks_config) = 0x01;
    start_horizontal(m);
}

namespace {

// sub_D325: the camera by the player's horizontal speed, kept in the room
// (from 0 to screen ram_0071); every 32 pixels the sections move along.
void move_camera_horizontal(Machine& m) {
    ram(m, ram_0008_t035_cam_pos_lo) = ram(m, ram_cam_pos_lo);
    uint8_t dir = ram(m, ram_camera_movement_direction);
    if (dir < 0x02) {
        ram(m, ram_0000_t02E_cam_pos_hi) = dir == 0 ? 0xFF : 0x00;
        ram(m, ram_0058) = adc(m, ram(m, ram_0058), ram(m, ram_plr_spd_X_fr), false);
        ram(m, ram_cam_pos_lo) = adc(m, ram(m, ram_cam_pos_lo), ram(m, ram_plr_spd_X_lo), m.cpu.c);
        ram(m, ram_cam_pos_hi) = uint8_t(ram(m, ram_cam_pos_hi) + ram(m, ram_0000_t02E_cam_pos_hi) + (m.cpu.c ? 1 : 0));
        if (ram(m, ram_cam_pos_hi) & 0x80) {
            ram(m, ram_cam_pos_lo) = 0;
            ram(m, ram_cam_pos_hi) = 0;
            ram(m, ram_0058) = 0;
        } else {
            if (ram(m, ram_cam_pos_hi) == ram(m, ram_0071_blk_config_cam_pos_hi)) {
                ram(m, ram_cam_pos_lo) = 0;
                ram(m, ram_0058) = 0;
            }
        }
        uint8_t column = ram(m, ram_cam_pos_lo) & 0xE0;
        if (column != ram(m, ram_0066)) {
            ram(m, ram_0066) = column;
            bool forward = ram(m, ram_camera_movement_direction) != 0;
            if (forward) {
                ram(m, ram_section_behind)++;
                if (++ram(m, ram_section_ahead) & 0x80) forward = false;   // (falls into the way back)
            }
            if (!forward) {
                ram(m, ram_section_behind)--;
                ram(m, ram_section_ahead)--;
            }
            ram(m, ram_drawing_behind) = 0;
            ram(m, ram_drawing_ahead) = 0;
            ram(m, ram_0067) = 0x01;
            column_pointers(m);
        }
    }
    ram(m, ram_006E_cam_speed) = uint8_t(ram(m, ram_cam_pos_lo) - ram(m, ram_0008_t035_cam_pos_lo));   // loc_D330
}

}  // namespace

// sub_D175: horizontal scrolling: the camera moves, then (every other
// frame, one frame after the sections moved) a metatile of the column on
// the side it moves to: its tiles, collision bytes and attribute byte. A
// column is 6 metatiles (the top one half: the HUD).
void horizontal_scrolling(Machine& m) {
    uint8_t dir = ram(m, ram_camera_movement_direction);
    ram(m, ram_00A0) = dir == 0x02 ? ram(m, ram_00A1) : dir;
    ram(m, ram_00A1) = dir;
    move_camera_horizontal(m);
    uint8_t side = ram(m, ram_00A0);
    if (side == 0x02) return;
    if (ram(m, ram_0067) != 0) {
        ram(m, ram_0067)--;
        return;
    }
    if (!(ram(m, ram_frm_cnt) & 0x01)) return;
    select_room_bank(m);
    side = ram(m, ram_00A0);
    uint8_t sec = section(m, side);
    if (sec & 0x80 || sec >= ram(m, ram_007B)) return;
    uint8_t part = drawing(m, side);
    if (part >= 0x06) return;
    ram(m, ram_0010_t002_data) = ram(m, uint16_t(ram_0052 + side * 2));
    ram(m, ram_0010_t002_data + 1) = ram(m, uint16_t(ram_0053 + side * 2));
    map_metatile_frozen(m);
    // The metatile's address: the column's, 4 rows down a part (from row 4).
    ram(m, ram_0000_t034) = nametable_base(m);
    ram(m, ram_0000_t035_ppu_hi) = other_nametable(sec, ram(m, ram_0000_t034)) ? 0x24 : 0x20;
    part = drawing(m, side);
    ram(m, ram_ppu_address_lo) = uint8_t((part & 0x01) << 7);
    ram(m, ram_ppu_address_hi) = uint8_t((part >> 1) + ram(m, ram_0000_t035_ppu_hi));
    unsigned lo = (((sec & 0x07) << 2) + 0x80) + ram(m, ram_ppu_address_lo);
    ram(m, ram_ppu_address_lo) = uint8_t(lo);
    if (lo > 0xFF) ram(m, ram_ppu_address_hi)++;
    ram(m, ram_0000_t033) = uint8_t(part << 1);
    uint8_t column = sec;
    while (column >= 0x0C) column -= 0x0C;
    ram(m, ram_0010_t025) = uint8_t(m.read(uint16_t(lbl::tbl_FD4C + column)) + ram(m, ram_0000_t033));
    uint8_t x = ram(m, ram_index_ppu_buffer);
    uint8_t y;
    if (part == 0) {   // the top metatile: its lower half only
        ram(m, uint16_t(ram_06E0_level_data + ram(m, ram_0010_t025)++)) = 0;
        ram(m, ram_ppu_address_lo) += 0x40;
        ram(m, ram_0006_t00E) = 0x02;
        buffer(m, x++) = con_buf_mode_05;
        y = 0x08;
    } else {
        ram(m, ram_0006_t00E) = 0x04;
        buffer(m, x++) = con_buf_mode_04;
        y = 0x00;
    }
    ram(m, ram_index_ppu_buffer) = x;
    do {   // bra_D252_loop: a row of 4 tiles each
        x = ram(m, ram_index_ppu_buffer);
        buffer(m, x++) = ram(m, ram_ppu_address_lo);
        buffer(m, x++) = ram(m, ram_ppu_address_hi);
        x = copy_4_tiles(m, x, y);
        ram(m, ram_0007_t018) = y;
        if (!(ram(m, ram_0006_t00E) & 0x01))
            ram(m, uint16_t(ram_06E0_level_data + ram(m, ram_0010_t025)++)) = collision_pair(m, x, y, ram_0011_t01D);
        y = ram(m, ram_0007_t018);
        unsigned at = ram(m, ram_ppu_address_lo) + 0x20;
        ram(m, ram_ppu_address_lo) = uint8_t(at);
        if (at > 0xFF) ram(m, ram_ppu_address_hi)++;
    } while (--ram(m, ram_0006_t00E));
    // The attribute byte (the top metatile's upper half kept clear).
    side = ram(m, ram_00A0);
    part = drawing(m, side);
    ram(m, ram_ppu_address_lo) = uint8_t((section(m, side) & 0x07) + m.read(uint16_t(lbl::tbl_D31F_ppu_address_lo + part)));
    ram(m, ram_0000_t031) = nametable_base(m);
    ram(m, ram_ppu_address_hi) = attribute_hi(section(m, side), ram(m, ram_0000_t031));
    x = ram(m, ram_index_ppu_buffer);
    buffer(m, x++) = ram(m, ram_ppu_address_lo);
    buffer(m, x++) = ram(m, ram_ppu_address_hi);
    uint8_t attribute = at_pointer(m, ram_005F_t000_nametable_attr_data, ram(m, ram_0063_block_id));
    ram(m, ram_0000_t02F_nametable_attribute) = attribute;
    buffer(m, x++) = part == 0 ? (attribute & 0xF0) : attribute;
    ram(m, ram_index_ppu_buffer) = x;
    drawing(m, side)++;
    uint8_t p = uint8_t(side << 1);
    ram(m, uint16_t(ram_0052 + p)) = adc(m, ram(m, uint16_t(ram_0052 + p)), 0x08, false);
    if (m.cpu.c) ram(m, uint16_t(ram_0053 + p))++;
}

// sub_CD64: the first section to draw: the room's end going left, its start otherwise.
void first_section(Machine& m) {
    ram(m, ram_section_ahead) = ram(m, ram_camera_movement_direction) == 0
                                    ? uint8_t(uint8_t(ram(m, ram_0071_blk_config_cam_pos_hi) << 3) + 0x07)
                                    : 0x00;
    ram(m, ram_0064_timer) = 0x0A;   // sub_CD76_set_timer
}

void set_draw_count(Machine& m) { ram(m, ram_0064_timer) = 0x0A; }   // sub_CD76_set_timer

// sub_CD7B / sub_CD83: drawing a screen's worth from the section behind.
void draw_from_behind(Machine& m, uint8_t sections) {
    ram(m, ram_0064_timer) = sections;
    ram(m, ram_section_ahead) = ram(m, ram_section_behind);
}

namespace {

// sub_CDC8 and its ways in: a column's metatiles (ram_0007 of them, from
// part ram_drawing_ahead) at once, with its collision and attribute bytes;
// then the next section. C set once ram_0064 sections are done.
bool draw_column(Machine& m, uint8_t count, uint8_t base) {
    ram(m, ram_0007_t003) = count;
    ram(m, ram_0008_t036) = base;
    select_room_bank(m);
    uint8_t sec = ram(m, ram_section_ahead);
    if (!(sec & 0x80) && sec < ram(m, ram_007B)) {
        // The column's map data: $30 a screen, 8 a part, the column + 1.
        ram(m, ram_0010_t011_data_ptr_lo) = 0;
        ram(m, ram_0011_t020_data_ptr_hi) = 0;
        for (int8_t screens = int8_t(sec >> 3) - 1; screens >= 0; screens--) add_to_zp_pair(m, ram_0010_t011_data_ptr_lo, 0x30);
        add_to_zp_pair(m, ram_0010_t011_data_ptr_lo, uint8_t(ram(m, ram_drawing_ahead) << 3));
        add_to_zp_pair(m, ram_0010_t011_data_ptr_lo, uint8_t((sec & 0x07) + 1));
        ram(m, ram_ppu_address_hi) = other_nametable(sec, base) ? 0x24 : 0x20;
        ram(m, ram_ppu_address_lo) = uint8_t(((sec & 0x07) << 2) + 0xC0);
        if (ram(m, ram_drawing_ahead) != 0) {
            unsigned at = (ram(m, ram_ppu_address_hi) << 8 | ram(m, ram_ppu_address_lo)) + 0x0140;
            ram(m, ram_ppu_address_lo) = uint8_t(at);
            ram(m, ram_ppu_address_hi) = uint8_t(at >> 8);
        }
        ram(m, ram_0010_t011_data_ptr_lo) = adc(m, ram(m, ram_0050_t000_data), ram(m, ram_0010_t011_data_ptr_lo), false);
        ram(m, ram_0011_t020_data_ptr_hi) = uint8_t(ram(m, ram_0050_t000_data + 1) + ram(m, ram_0011_t020_data_ptr_hi) + (m.cpu.c ? 1 : 0));
        for (;;) {   // loc_CE49_loop
            map_metatile(m);
            uint8_t part = ram(m, ram_drawing_ahead);
            ram(m, ram_0000_t038) = uint8_t(part << 1);
            uint8_t column = ram(m, ram_section_ahead);
            while (column >= 0x0C) column -= 0x0C;
            ram(m, ram_0012_t003) = uint8_t(m.read(uint16_t(lbl::tbl_FD4C + column)) + ram(m, ram_0000_t038));
            uint8_t x;
            if (part == 0) {   // the top metatile: its lower half only
                ram(m, uint16_t(ram_06E0_level_data + ram(m, ram_0012_t003)++)) = 0;
                add_to_zp_pair(m, ram_0002_t004_data, 0x08);
                ram(m, ram_0006_t010) = 0x02;
                x = open_record(m, con_buf_mode_05);
            } else {
                ram(m, ram_0006_t010) = 0x04;
                x = open_record(m, con_buf_mode_04);
            }
            for (;;) {   // loc_CE90
                uint8_t y = 0;
                x = copy_4_tiles(m, x, y);
                if (!(ram(m, ram_0006_t010) & 0x01))
                    ram(m, uint16_t(ram_06E0_level_data + ram(m, ram_0012_t003)++)) = collision_pair(m, x, y, ram_0013_t002);
                add_to_zp_pair(m, ram_0002_t004_data, 0x04);
                add_to_zp_pair(m, ram_ppu_address_lo, 0x20);
                if (--ram(m, ram_0006_t010) == 0) break;
                x = record_address(m);
            }
            part = ram(m, ram_drawing_ahead);
            ram(m, ram_0004_t00E_ppu_lo) = uint8_t((ram(m, ram_section_ahead) & 0x07) + m.read(uint16_t(lbl::tbl_D31F_ppu_address_lo + part)));
            ram(m, ram_0005_t01D_ppu_hi) = attribute_hi(ram(m, ram_section_ahead), ram(m, ram_0008_t036));
            x = ram(m, ram_index_ppu_buffer);
            buffer(m, x++) = ram(m, ram_0004_t00E_ppu_lo);
            buffer(m, x++) = ram(m, ram_0005_t01D_ppu_hi);
            uint8_t attribute = at_pointer(m, ram_005F_t000_nametable_attr_data, ram(m, ram_0063_block_id));
            buffer(m, x++) = part == 0 ? (attribute & 0xF0) : attribute;
            ram(m, ram_index_ppu_buffer) = x;
            add_to_zp_pair(m, ram_0010_t011_data_ptr_lo, 0x08);
            if (++ram(m, ram_drawing_ahead) == 0x06) break;
            if (--ram(m, ram_0007_t003) == 0) goto counted;
        }
    }
    ram(m, ram_section_ahead)++;   // loc_CF27
counted:
    m.cpu.c = --ram(m, ram_0064_timer) == 0;
    return m.cpu.c;
}

// The column's nametable: ram_0075's (behind), or by the camera's (or the
// room end's, going left) screen.
uint8_t column_base(Machine& m, bool by_screen) {
    if (by_screen) {
        uint8_t screen = ram(m, ram_camera_movement_direction) ? ram(m, ram_cam_pos_hi) : ram(m, ram_0071_blk_config_cam_pos_hi);
        if (screen & 0x01) return (ram(m, ram_0075) & 0x01) ? 0x08 : 0x00;   // bra_CDC0
    }
    return (ram(m, ram_0075) & 0x01) ? 0x00 : 0x08;   // bra_CDAE
}

}  // namespace

// sub_CD8C: half a column (3 metatiles, from the top or the middle by
// ram_0064's parity) on the camera's side.
bool draw_half_column(Machine& m) {
    ram(m, ram_0007_t003) = 0x03;
    ram(m, ram_drawing_ahead) = (ram(m, ram_0064_timer) & 0x01) ? 0x03 : 0x00;
    return draw_column(m, 0x03, column_base(m, true));
}

// ofs_041_0x03CDC8_05: a whole column, in the nametable by ram_0075.
bool draw_column_by_0075(Machine& m) {
    ram(m, ram_drawing_ahead) = 0;
    ram(m, ram_0007_t003) = 0x06;
    return draw_column(m, 0x06, (ram(m, ram_0075) & 0x01) ? 0x08 : 0x00);
}

// sub_CDC8: a whole column in the first nametable.
bool draw_whole_column(Machine& m) {
    ram(m, ram_drawing_ahead) = 0;
    ram(m, ram_0007_t003) = 0x06;
    return draw_column(m, 0x06, 0x00);
}

namespace {

// --- Vertical rooms ----------------------------------------------------------------------------

// sub_CFCB: the map pointer of the side being drawn (the band behind, or ahead).
void band_pointer(Machine& m) {
    uint8_t side = 0, p = 0;
    if (ram(m, ram_blk_scroll_type) & 0x01) {
        side = 0x01;
        p = 0x02;
    }
    uint8_t sec = section(m, side);
    ram(m, ram_0005_t01C_data_offset_hi) = (sec >> 5) & 0x03;
    ram(m, uint16_t(ram_0052 + p)) = adc(m, uint8_t(sec << 3), ram(m, ram_0050_t000_data), false);
    ram(m, uint16_t(ram_0053 + p)) = uint8_t(ram(m, ram_0005_t01C_data_offset_hi) + ram(m, ram_0050_t000_data + 1) + (m.cpu.c ? 1 : 0));
    if (++ram(m, uint16_t(ram_0052 + p)) == 0) ram(m, uint16_t(ram_0053 + p))++;
}

// sub_D121: the bands behind and ahead of a vertical camera.
void vertical_sections(Machine& m) {
    unsigned cam = ram(m, ram_cam_pos_hi) << 8 | ram(m, ram_cam_pos_lo);
    ram(m, ram_0000_t037_cam_pos_lo) = uint8_t(ram(m, ram_cam_pos_lo) << 3);
    uint8_t band = uint8_t(cam >> 5);
    ram(m, ram_section_behind) = uint8_t(band - 0x01);
    ram(m, ram_section_ahead) = uint8_t(ram(m, ram_section_behind) + 0x07);
}

}  // namespace

// sub_D0F8: the camera's start: a horizontal room's sections; a vertical
// room at its bottom or top by the way the player moves (or the room's
// direction when still).
void place_camera(Machine& m) {
    if (!(ram(m, ram_blk_scroll_type) & 0x80)) return horizontal_sections(m);
    bool up;
    if ((ram(m, ram_plr_spd_Y_lo) | ram(m, ram_plr_spd_Y_fr)) == 0) up = !(ram(m, ram_blk_scroll_type) & 0x01);
    else up = !(ram(m, ram_plr_spd_Y_lo) & 0x80) ? false : true;
    if (up) {
        ram(m, ram_cam_pos_hi) = ram(m, ram_0071_blk_config_cam_pos_hi);
        ram(m, ram_cam_pos_lo) = 0x30;
    } else {
        ram(m, ram_cam_pos_hi) = 0;
        ram(m, ram_cam_pos_lo) = 0;
    }
    ram(m, ram_0058) = 0;
    vertical_sections(m);
}

namespace {

// sub_C95A_calculate_camera_speed: a vertical camera's speed ($0A/$0B):
// the player's, or the room's own scrolling ($82/$83 at a fixed speed,
// tbl_CA30; $84 with pauses and shakes, ram_07A3/07A4) until its end.
void camera_speed(Machine& m) {
    ram(m, ram_0017_t002_flag) = 0;
    uint8_t type = ram(m, ram_blk_scroll_type);
    auto players = [&] {
        ram(m, ram_000A_t028_spd_Y_fr) = ram(m, ram_plr_spd_Y_fr);
        ram(m, ram_000B_t009_spd_Y_lo) = ram(m, ram_plr_spd_Y_lo);
    };
    auto at_end = [&] { return ram(m, ram_cam_pos_hi) == ram(m, ram_0071_blk_config_cam_pos_hi) && ram(m, ram_cam_pos_lo) == 0x30; };
    if (type < 0x82) return players();
    if (type != 0x84) {
        if (at_end()) return players();
        uint8_t y = type == 0x82 ? 0x00 : 0x03;
        ram(m, ram_000A_t028_spd_Y_fr) = m.read(uint16_t(lbl::tbl_CA30 + y));
        ram(m, ram_000B_t009_spd_Y_lo) = m.read(uint16_t(lbl::tbl_CA30 + y + 1));
        ram(m, ram_camera_movement_direction) = m.read(uint16_t(lbl::tbl_CA30 + y + 2));
        return;
    }
    if ((ram(m, ram_cam_pos_hi) | ram(m, ram_cam_pos_lo)) == 0) {   // bra_C99A: at the top
        ram(m, ram_camera_movement_direction) = 0x02;
        ram(m, ram_000B_t009_spd_Y_lo) = 0;
        return;
    }
    if (at_end()) return players();
    uint8_t& timer = ram(m, ram_unk_07A3_scroll_X);
    uint8_t& phase = ram(m, ram_unk_07A4);
    auto next_phase = [&](uint8_t frames) {   // sub_C9CC
        timer = frames;
        phase++;
    };
    auto move = [&](uint8_t speed, uint8_t dir) {   // loc_CA08
        ram(m, ram_camera_movement_direction) = dir;
        ram(m, ram_000B_t009_spd_Y_lo) = speed;
        ram(m, ram_000A_t028_spd_Y_fr) = 0;
    };
    auto shake = [&](uint16_t table) {
        ram(m, ram_0017_t002_flag)++;
        uint8_t y = uint8_t((timer & 0x01) << 1);
        move(m.read(uint16_t(table + y)), m.read(uint16_t(table + y + 1)));
    };
    if (phase == 0) {   // still for 128 frames
        ram(m, ram_000A_t028_spd_Y_fr) = 0;
        ram(m, ram_000B_t009_spd_Y_lo) = 0;
        if (++timer >= 0x80) next_phase(0x08);
    } else if (phase == 1) {   // a shake, then the sound
        if (--timer == 0) {
            next_phase(0x04);
            play_sound(m, con_sfx_37);
        }
        shake(lbl::tbl_CA36);
    } else if (phase == 2) {   // up 8 pixels a frame
        if (--timer == 0) next_phase(0x10);
        move(0xF8, 0x00);
    } else {   // another shake, then again
        if (--timer == 0) {
            phase = 0;
            timer = 0;
        }
        shake(lbl::tbl_CA3A);
    }
}

// sub_CA3E: a vertical camera moves; past 240 lines a screen. C set when
// it entered a new 8-line band (the band behind or ahead advanced).
bool move_camera_vertical(Machine& m) {
    camera_speed(m);
    ram(m, ram_0008_t037_cam_pos_lo) = ram(m, ram_cam_pos_lo);
    uint8_t dir = ram(m, ram_camera_movement_direction);
    auto done = [&](bool drawn) {
        ram(m, ram_006E_cam_speed) = uint8_t(ram(m, ram_0008_t037_cam_pos_lo) - ram(m, ram_cam_pos_lo));
        return drawn;
    };
    if (dir >= 0x02) return done(false);
    ram(m, ram_0058) = adc(m, ram(m, ram_0058), ram(m, ram_000A_t028_spd_Y_fr), false);
    ram(m, ram_cam_pos_lo) = adc(m, ram(m, ram_cam_pos_lo), ram(m, ram_000B_t009_spd_Y_lo), m.cpu.c);
    if (dir == 0x01) {   // down
        if (ram(m, ram_cam_pos_lo) >= 0xF0) {
            ram(m, ram_cam_pos_lo) = uint8_t(ram(m, ram_cam_pos_lo) + 0x10);
            ram(m, ram_cam_pos_hi)++;
            ram(m, ram_0008_t037_cam_pos_lo) = uint8_t(ram(m, ram_0008_t037_cam_pos_lo) + 0x10);
        }
        if (ram(m, ram_0071_blk_config_cam_pos_hi) == ram(m, ram_cam_pos_hi) && ram(m, ram_cam_pos_lo) >= 0x30)
            ram(m, ram_cam_pos_lo) = 0x30;
    } else if (!m.cpu.c) {   // up, past the screen's top
        if (ram(m, ram_cam_pos_hi) == 0) {   // bra_CA87
            ram(m, ram_cam_pos_lo) = 0;
            ram(m, ram_cam_pos_hi) = 0;
            ram(m, ram_0058) = 0;
        } else {
            ram(m, ram_cam_pos_lo) = uint8_t(ram(m, ram_cam_pos_lo) - 0x10);
            ram(m, ram_cam_pos_hi)--;
            ram(m, ram_0008_t037_cam_pos_lo) = uint8_t(ram(m, ram_0008_t037_cam_pos_lo) - 0x10);
        }
    }
    // loc_CAB3: a new band?
    if (ram(m, ram_0017_t002_flag) != 0) return done(false);
    uint8_t band = ram(m, ram_cam_pos_lo) & 0xF8;
    if (band == ram(m, ram_0066)) return done(false);
    ram(m, ram_0066) = band;
    if (ram(m, ram_camera_movement_direction) == 0) {
        uint8_t y = uint8_t(ram(m, ram_drawing_behind) - 1);
        if (y & 0x80) {
            ram(m, ram_section_behind) = uint8_t(ram(m, ram_section_behind) - 0x08);
            y = 0x1D;
        }
        ram(m, ram_drawing_behind) = y;
    } else {
        uint8_t y = uint8_t(ram(m, ram_drawing_ahead) + 1);
        if (y == 0x1E) {
            ram(m, ram_section_ahead) = uint8_t(ram(m, ram_section_ahead) + 0x08);
            y = 0;
        }
        ram(m, ram_drawing_ahead) = y;
    }
    uint8_t side = ram(m, ram_camera_movement_direction);   // loc_CAD7
    section(m, side) = uint8_t((section(m, side) & 0xF8) | drawing(m, side) >> 2);
    band_pointer(m);
    return done(true);
}

// sub_CBEA_write_4_tiles_to_ppu_buffer: a metatile's 4 tiles of the row,
// then its attribute byte (rows at the metatile's top, mode 7) or its
// collision byte (mode 6, at its second row: $04 the place), the map on.
void row_metatile(Machine& m, uint8_t y) {
    uint8_t x = copy_4_tiles(m, ram(m, ram_index_ppu_buffer), y);
    if (ram(m, ram_0006_t011) != 0x06) {
        uint8_t at = ram(m, ram_0007_t004);
        buffer(m, at + 0x22) = at_pointer(m, ram_005F_t000_nametable_attr_data, ram(m, ram_0063_block_id));
        ram(m, ram_0007_t004)++;
    } else if (ram(m, ram_0004_t010) != 0xFF) {
        uint8_t v = collision_pair(m, x, ram(m, ram_0004_t010), ram_0005_t008);
        ram(m, uint16_t(ram_06E0_level_data + ram(m, ram_0004_t010))) = v;
        ram(m, ram_0004_t010)++;
    }
    if (++ram(m, ram_0010_t002_data) == 0) ram(m, ram_0010_t002_data + 1)++;
}

}  // namespace

// sub_CB0B: vertical scrolling: the camera moves; on a new band, its row
// of tiles (mode 6: 32 tiles; at a metatile's top mode 7, with the 8
// attribute bytes after) and, on its odd rows, the collision bytes.
void vertical_scrolling(Machine& m) {
    if (!move_camera_vertical(m)) return;
    select_room_bank(m);
    uint8_t side = ram(m, ram_camera_movement_direction);
    if (section(m, side) & 0x80) return;
    ram(m, ram_0010_t002_data) = ram(m, uint16_t(ram_0052 + side * 2));
    ram(m, ram_0010_t002_data + 1) = ram(m, uint16_t(ram_0053 + side * 2));
    uint8_t row = drawing(m, side);
    ram(m, ram_0004_t010) = (row & 0x01) ? 0xFF : uint8_t((row & 0xFE) << 2);
    ram(m, ram_0012_t004_data_index) = uint8_t((row & 0x03) << 2);
    uint8_t x = ram(m, ram_index_ppu_buffer);
    uint8_t mode = (row & 0x03) == 0x01 ? con_buf_mode_07 : con_buf_mode_06;
    buffer(m, x) = mode;
    ram(m, ram_0006_t011) = mode;
    x++;
    uint8_t sec = section(m, side);
    ram(m, ram_ppu_address_lo) = uint8_t((sec & 0x01) << 7);
    buffer(m, x + 1) = uint8_t(((sec & 0x07) >> 1) + 0x28);
    buffer(m, x) = uint8_t(((row & 0x03) << 5) + ram(m, ram_ppu_address_lo));
    x = uint8_t(x + 2);
    ram(m, ram_index_ppu_buffer) = x;
    if (mode == con_buf_mode_07) {   // the attribute row's address after the 32 tiles
        buffer(m, x + 0x20) = m.read(uint16_t(lbl::tbl_CD5C_ppu_address_lo + (sec & 0x07)));
        buffer(m, x + 0x21) = 0x2B;
        ram(m, ram_0007_t004) = x;
    }
    for (int i = 0; i < 8; i++) {
        map_metatile(m);
        row_metatile(m, ram(m, ram_0012_t004_data_index));
    }
    if (ram(m, ram_0006_t011) != con_buf_mode_06) ram(m, ram_index_ppu_buffer) = uint8_t(ram(m, ram_index_ppu_buffer) + 0x0A);
}

// sub_CF8C: a vertical room's start: the HUD split (IRQ handler 05), the
// camera's bands, their rows.
void vertical_room(Machine& m) {
    ram(m, ram_for_2001) = 0x1E;
    ram(m, ram_unk_07A3_scroll_X) = 0;
    ram(m, ram_unk_07A4) = 0;
    ram(m, ram_0072_chr_banks_config) = 0x02;
    set_irq(m, con_irq_05, 0x29, 0x2A);
    ram(m, ram_for_2000) = 0xB0;
    ram(m, ram_scroll_Y) = 0x04;
    ram(m, ram_0066) = ram(m, ram_cam_pos_lo) & 0xF8;
    vertical_sections(m);
    ram(m, ram_drawing_behind) = uint8_t(((ram(m, ram_section_behind) & 0x07) << 2) + 1);
    ram(m, ram_drawing_ahead) = uint8_t(uint8_t((ram(m, ram_section_ahead) & 0x07) << 2) + 0x03);
    band_pointer(m);
}

// sub_CC47: a vertical room's screen drawn ahead of time, a band (4
// metatiles a row, then their attribute byte and collision bytes) at a
// time, two metatile columns a call; C set once ram_0064 calls are done.
bool draw_band(Machine& m) {
    select_room_bank(m);
    uint8_t sec = ram(m, ram_section_ahead);
    if (!(sec & 0x80)) {
        ram(m, ram_0010_t010_data_ptr_lo) = uint8_t(sec << 3);
        ram(m, ram_0011_t01F_data_ptr_hi) = (sec >> 5) & 0x03;
        add_to_zp_pair(m, ram_0010_t010_data_ptr_lo, ram(m, ram_00B6));
        add_to_zp_pair(m, ram_0010_t010_data_ptr_lo, 0x01);
        ram(m, ram_0010_t010_data_ptr_lo) = adc(m, ram(m, ram_0050_t000_data), ram(m, ram_0010_t010_data_ptr_lo), false);
        ram(m, ram_0011_t01F_data_ptr_hi) = uint8_t(ram(m, ram_0050_t000_data + 1) + ram(m, ram_0011_t01F_data_ptr_hi) + (m.cpu.c ? 1 : 0));
        do {   // loc_CC7B_loop: a metatile column of the band
            sec = ram(m, ram_section_ahead);
            ram(m, ram_ppu_address_lo) = uint8_t((sec & 0x01) << 7);
            ram(m, ram_ppu_address_hi) = uint8_t(((sec >> 1) & 0x03) + 0x28);
            add_to_zp_pair(m, ram_ppu_address_lo, uint8_t(ram(m, ram_00B6) << 2));
            ram(m, ram_0012_t002) = uint8_t((sec & 0x07) << 4);
            map_metatile(m);
            uint8_t x;
            if ((sec & 0x07) == 0x07) {   // the last band: half a metatile
                ram(m, ram_0006_t00F) = 0x02;
                x = open_record(m, con_buf_mode_05);
            } else {
                ram(m, ram_0006_t00F) = 0x04;
                x = open_record(m, con_buf_mode_04);
            }
            for (;;) {   // loc_CCC0
                uint8_t y = 0;
                x = copy_4_tiles(m, x, y);
                if (!(ram(m, ram_0006_t00F) & 0x01)) {
                    uint8_t v = collision_pair(m, x, y, ram_0013_t001);
                    ram(m, ram_0013_t001) = v;
                    ram(m, uint16_t(ram_06E0_level_data + uint8_t(ram(m, ram_0012_t002) + ram(m, ram_00B6)))) = v;
                    ram(m, ram_0012_t002) = uint8_t(ram(m, ram_0012_t002) + 0x08);
                }
                add_to_zp_pair(m, ram_0002_t004_data, 0x04);
                add_to_zp_pair(m, ram_ppu_address_lo, 0x20);
                if (--ram(m, ram_0006_t00F) == 0) break;
                x = record_address(m);
            }
            ram(m, ram_0004_t02E_ppu_lo) = uint8_t(m.read(uint16_t(lbl::tbl_CD5C_ppu_address_lo + (ram(m, ram_section_ahead) & 0x07))) + ram(m, ram_00B6));
            x = ram(m, ram_index_ppu_buffer);
            buffer(m, x++) = ram(m, ram_0004_t02E_ppu_lo);
            buffer(m, x++) = 0x2B;
            buffer(m, x++) = at_pointer(m, ram_005F_t000_nametable_attr_data, ram(m, ram_0063_block_id));
            ram(m, ram_index_ppu_buffer) = x;
            add_to_zp_pair(m, ram_0010_t010_data_ptr_lo, 0x01);
        } while (++ram(m, ram_00B6) & 0x03);
        if (ram(m, ram_00B6) != 0x08) goto counted;
    }
    ram(m, ram_00B6) = 0;   // loc_CD4E
    ram(m, ram_section_ahead)++;
counted:
    m.cpu.c = --ram(m, ram_0064_timer) == 0;
    return m.cpu.c;
}

namespace {

// --- Special screens (gameplay state 09) -------------------------------------------------------

// sub_D4C7: a room's fixed screen drawn ahead (tbl_D55E by ram_007D: its
// address, attribute address, metatile count and list), a metatile row a
// call. Z set once 8 rows are done.
bool draw_fixed_screen_row(Machine& m) {
    select_room_bank(m);
    uint8_t y = uint8_t((ram(m, ram_007D) & 0x0F) << 3);
    ram(m, ram_ppu_address_hi) = m.read(uint16_t(lbl::tbl_D55E + y));
    ram(m, ram_ppu_address_lo) = m.read(uint16_t(lbl::tbl_D55E + y + 1));
    ram(m, ram_000F_t00B_ppu_hi) = m.read(uint16_t(lbl::tbl_D55E + y + 2));
    ram(m, ram_000E_t001_ppu_lo) = m.read(uint16_t(lbl::tbl_D55E + y + 3));
    ram(m, ram_0008_t034) = m.read(uint16_t(lbl::tbl_D55E + y + 4));
    ram(m, ram_ppu_address_lo) = uint8_t(uint8_t(ram(m, ram_0064_timer) << 2) + ram(m, ram_ppu_address_lo));
    ram(m, ram_000E_t001_ppu_lo) = uint8_t(ram(m, ram_0064_timer) + ram(m, ram_000E_t001_ppu_lo));
    do {
        uint8_t id = m.read(uint16_t(lbl::tbl_D55E + 5 + y));
        y++;
        ram(m, ram_0009_t012_table_index) = y;
        metatile(m, id);
        ram(m, ram_0006_t006) = 0x04;
        uint8_t x = open_record(m, con_buf_mode_04);
        for (;;) {
            uint8_t t = 0;
            x = copy_4_tiles(m, x, t);
            add_to_zp_pair(m, ram_0002_t004_data, 0x04);
            add_to_zp_pair(m, ram_ppu_address_lo, 0x20);
            if (--ram(m, ram_0006_t006) == 0) break;
            x = record_address(m);
        }
        x = ram(m, ram_index_ppu_buffer);
        buffer(m, x++) = ram(m, ram_000E_t001_ppu_lo);
        buffer(m, x++) = ram(m, ram_000F_t00B_ppu_hi);
        buffer(m, x++) = at_pointer(m, ram_005F_t000_nametable_attr_data, ram(m, ram_0063_block_id));
        ram(m, ram_index_ppu_buffer) = x;
        add_to_zp_pair(m, ram_000E_t001_ppu_lo, 0x08);
        y = ram(m, ram_0009_t012_table_index);
    } while (--ram(m, ram_0008_t034));
    uint8_t rows = ++ram(m, ram_0064_timer);
    return rows == 0x08;
}

// loc_D57E: room 2's fixed screen also blanks 2 rows at $2080 and their attributes.
void blank_rows(Machine& m) {
    if ((ram(m, ram_007D) & 0x0F) != 0x02) return;
    ram(m, ram_ppu_address_hi) = 0x20;
    ram(m, ram_ppu_address_lo) = 0x80;
    uint8_t x = open_record(m, con_buf_mode_01);
    for (int i = 0; i < 0x40; i++) buffer(m, x++) = 0x00;
    close_record(m, x);
    ram(m, ram_ppu_address_hi) = 0x23;
    ram(m, ram_ppu_address_lo) = 0xC8;
    x = open_record(m, con_buf_mode_01);
    for (int i = 0; i < 0x08; i++) buffer(m, x++) = 0xF0;
    close_record(m, x);
}

}  // namespace

// ofs_001_D392_09 (gameplay state 09): the room's fixed screen drawn with
// rendering off, then single-screen mode and gameplay state 02.
void fixed_screen(Machine& m) {
    if (ram(m, ram_0064_timer) == 0x08) {
        ram(m, ram_disable_rendering_timer) = 0;
        nametable_mapping(m, 0xFF);   // sub_F753: single screen, fill mode
        ram(m, ram_0064_timer) = 0x0C;
        ram(m, ram_008D_flag) = 0;
        ram(m, ram_002A_script) = con_002A_02;
        return;
    }
    ram(m, ram_disable_rendering_timer) = 0x02;
    if (draw_fixed_screen_row(m)) blank_rows(m);
}

// sub_D5C3 (sub_0x03D5D3): the rising line's split (IRQ handler 17) from line $E0.
void rising_line_split(Machine& m) {
    ram(m, ram_00CA_spawning_pos_Y_lo) = 0xE0;
    ram(m, ram_00CB) = 0;
    set_irq(m, con_irq_17, 0x2E, 0xE0);
}

// sub_D5B9: a horizontal room with the rising line.
void rising_line_room(Machine& m) {
    ram(m, ram_0072_chr_banks_config) = 0x03;
    rising_line_split(m);
    start_horizontal(m);
}

namespace {

// --- Entry points ------------------------------------------------------------------------------

}  // namespace

}  // namespace game
