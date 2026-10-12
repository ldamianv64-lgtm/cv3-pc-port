// Changing the level's blocks (bank_84.asm $962C-$9C94): the level script
// opcodes 0C and 0F and their nametable writes.
//
// A level object that breaks or changes a 16x16 block writes the new tiles
// to the PPU buffer (records of mode 1: address, tiles, $FF), its
// attribute bits, and the collision map (ram_06E0_level_data: a nibble per
// block, by 32-pixel columns). The tile lookups from the level's block data
// (bank $9A and the fixed bank) are still the 6502 routines.
#include "game/level_internal.h"

#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/level_engine.h"
#include "game/small_banks.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects::level {

namespace {

// The buffer, written directly (STA ram_ppu_buffer,X / INX).
struct Buffer {
    Machine& m;
    uint8_t at;
    explicit Buffer(Machine& mm) : m(mm), at(mm.ram[ram_index_ppu_buffer]) {}
    void put(uint8_t v) { m.ram[ram_ppu_buffer + at++] = v; }   // sub_96F3 / sub_8CA2
    void close() { m.ram[ram_index_ppu_buffer] = at; }
};

uint16_t ppu(Machine& m) { return uint16_t(m.ram[ram_0004_t014_ppu_hi] << 8 | m.ram[ram_0005_t00A_ppu_lo]); }
void set_ppu(Machine& m, uint16_t a) {
    m.ram[ram_0005_t00A_ppu_lo] = uint8_t(a);
    m.ram[ram_0004_t014_ppu_hi] = uint8_t(a >> 8);
}
void next_row(Machine& m) { set_ppu(m, uint16_t(ppu(m) + 0x20)); }

// loc_9B2C: the nametable address of object x's block ($04/$05) in the
// nametable $01 ($20 / $24, the next one when X wraps past the screen).
void block_address(Machine& m, uint8_t x) {
    unsigned px = field(m, ram_obj_pos_X_lo, x) + m.ram[ram_cam_pos_lo];
    m.ram[ram_0000_t07C] = uint8_t(px);
    if (px > 0xFF) m.ram[ram_0001_t020] = uint8_t((m.ram[ram_0001_t020] + 0x04) & 0x27);
    m.ram[ram_0000_t07C] >>= 3;
    unsigned row = (field(m, ram_obj_pos_Y_lo, x) & 0xF0) << 2;
    m.ram[ram_0005_t00A_ppu_lo] = uint8_t(row);
    m.ram[ram_0004_t014_ppu_hi] = uint8_t(row >> 8);
    unsigned lo = (m.ram[ram_0000_t07C] & 0x1F) + m.ram[ram_0005_t00A_ppu_lo];
    m.ram[ram_0005_t00A_ppu_lo] = uint8_t(lo & 0xFE);
    m.ram[ram_0004_t014_ppu_hi] = uint8_t(m.ram[ram_0004_t014_ppu_hi] + m.ram[ram_0001_t020] + (lo >> 8));
}

}  // namespace

// sub_9B00: by the object (a screen away: the other nametable).
void object_block_address(Machine& m, uint8_t x) {
    m.ram[ram_0001_t020] = 0x20;
    if (((((field(m, ram_obj_flags, x) & con_obj_flag_01) + m.ram[ram_cam_pos_hi]) & 0x01) ^ m.ram[ram_0075]) & 0x01) m.ram[ram_0001_t020] = 0x24;
    block_address(m, x);
}

namespace {

// sub_9B1A: by the camera's screen.
void camera_block_address(Machine& m, uint8_t x) {
    m.ram[ram_0001_t020] = 0x20;
    if (((m.ram[ram_cam_pos_hi] & 0x01) ^ m.ram[ram_0075]) & 0x01) m.ram[ram_0001_t020] = 0x24;
    block_address(m, x);
}

// sub_9B69: the object's block in the collision map ($08 its level X).
uint8_t map_index(Machine& m, uint8_t x) {
    unsigned at = field(m, ram_obj_pos_X_lo, x) + m.ram[ram_cam_pos_lo];
    m.ram[ram_0000_t085] = m.ram[ram_0008_t045_pos_X_lo] = uint8_t(at);
    uint8_t screen = uint8_t(m.ram[ram_cam_pos_hi] + (at >> 8));
    m.ram[ram_0001_t035] = uint8_t(uint8_t(screen << 1) + ((at & 0x80) ? 1 : 0));
    uint8_t column = uint8_t((uint8_t(at) & 0x7F) >> 5);
    m.ram[ram_0000_t086] = uint8_t(m.read(uint16_t(lbl::tbl_9BE6 + column)) + m.read(uint16_t(lbl::tbl_9BB0 + m.ram[ram_0001_t035])));
    return uint8_t((uint8_t(field(m, ram_obj_pos_Y_lo, x) - 0x20) >> 4) + m.ram[ram_0000_t086]);
}

// The block's nibble in the collision map: cleared (or set to $8).
void clear_map(Machine& m, uint8_t y) {
    uint8_t& cell = m.ram[ram_06E0_level_data + y];
    cell &= (m.ram[ram_0008_t045_pos_X_lo] & 0x10) ? 0xF0 : 0x0F;
}
void set_map_8(Machine& m, uint8_t y) {   // sub_9963
    uint8_t& cell = m.ram[ram_06E0_level_data + y];
    cell = (m.ram[ram_0008_t045_pos_X_lo] & 0x10) ? uint8_t((cell & 0xF0) | 0x08) : uint8_t((cell & 0x0F) | 0x80);
}

// sub_99F0: the attribute bits for a map cell (3 for the left block, $C
// for the right, where solid).
uint8_t solid_bits(Machine& m, uint8_t cell) {
    m.ram[ram_0000_t0B5] = cell;
    uint8_t bits = (cell & 0xF0) ? 0x03 : 0x00;
    if (cell & 0x0F) bits |= 0x0C;
    m.ram[ram_0001_t036] = bits;
    return bits;
}

// sub_99C4 / sub_999A: the bits for the block and its neighbour above or
// below (by Y bit 4) / beside (by the map index's bit 3), into $15.
void pair_bits_vertical(Machine& m, uint8_t x, uint8_t y) {
    m.ram[ram_0008_t047] = solid_bits(m, m.ram[ram_06E0_level_data + y]);
    if (field(m, ram_obj_pos_Y_lo, x) & 0x10)
        m.ram[ram_0015_t004] = uint8_t((solid_bits(m, m.ram[ram_06DF + y]), m.ram[ram_0008_t047] << 4) | m.ram[ram_0001_t036]);
    else
        m.ram[ram_0015_t004] = uint8_t((solid_bits(m, m.ram[ram_06E0_level_data + uint8_t(y + 1)]) << 4) | m.ram[ram_0008_t047]);
}
void pair_bits_across(Machine& m, uint8_t y) {
    m.ram[ram_0008_t046] = solid_bits(m, m.ram[ram_06E0_level_data + y]);
    if (y & 0x08)
        m.ram[ram_0015_t003] = uint8_t((solid_bits(m, m.ram[ram_06D8 + y]), m.ram[ram_0008_t046] << 4) | m.ram[ram_0001_t036]);
    else
        m.ram[ram_0015_t003] = uint8_t((solid_bits(m, m.ram[ram_06E0_level_data + uint8_t(y + 8)]) << 4) | m.ram[ram_0008_t046]);
}

// sub_9897: the 2x2 tiles at $10-$13 to the block's address.
void write_tiles_from_10(Machine& m) {
    Buffer b(m);
    uint8_t k = 0;
    for (m.ram[ram_0001_t034] = 2; m.ram[ram_0001_t034] != 0; m.ram[ram_0001_t034]--) {
        b.put(0x01);
        b.put(m.ram[ram_0005_t00A_ppu_lo]);
        b.put(m.ram[ram_0004_t014_ppu_hi]);
        for (m.ram[ram_0000_t084] = 2; m.ram[ram_0000_t084] != 0; m.ram[ram_0000_t084]--) b.put(m.ram[ram_0010_t012_2x2_block + k++]);
        b.put(0xFF);
        next_row(m);
    }
    b.close();
}

// sub_9A07: the 2x2 tiles at ($00).
void write_tiles_from_table(Machine& m) {
    uint16_t tiles = uint16_t(m.ram[ram_0000_t017_data] | m.ram[ram_0000_t017_data + 1] << 8);
    Buffer b(m);
    uint8_t k = 0;
    for (m.ram[ram_0009_t008] = 2; m.ram[ram_0009_t008] != 0; m.ram[ram_0009_t008]--) {
        b.put(0x01);
        b.put(m.ram[ram_0005_t00A_ppu_lo]);
        b.put(m.ram[ram_0004_t014_ppu_hi]);
        for (m.ram[ram_000A_t024] = 2; m.ram[ram_000A_t024] != 0; m.ram[ram_000A_t024]--) b.put(m.read(uint16_t(tiles + k++)));
        b.put(0xFF);
        next_row(m);
    }
    b.close();
}

// sub_9A45: tile $09 four times along the row, the rest (ram_000A) on the
// next nametable when the row ends.
void write_tile_run(Machine& m) {
    Buffer b(m);
    b.put(0x01);
    m.ram[ram_000B_t014_ppu_lo] = m.ram[ram_0005_t00A_ppu_lo];
    b.put(m.ram[ram_0005_t00A_ppu_lo]);
    b.put(m.ram[ram_0004_t014_ppu_hi]);
    m.ram[ram_000A_t034_loop_counter] = 0x04;
    for (;;) {
        b.put(m.ram[ram_0009_t022]);
        m.ram[ram_000B_t014_ppu_lo]++;
        uint8_t start = m.ram[ram_0005_t00A_ppu_lo] & 0xE0;
        if (start >= m.ram[ram_000B_t014_ppu_lo]) break;   // (no borrow)
        if (uint8_t(start - m.ram[ram_000B_t014_ppu_lo]) < 0xE1) break;   // the row's end
        if (--m.ram[ram_000A_t034_loop_counter] == 0) break;
    }
    b.put(0xFF);
    b.close();
    if (m.ram[ram_000A_t035_loop_counter] == 0 || --m.ram[ram_000A_t035_loop_counter] == 0) return;
    b.put(0x01);
    b.put(uint8_t(m.ram[ram_000B_t014_ppu_lo] - 0x20));
    b.put(uint8_t((m.ram[ram_0004_t014_ppu_hi] + 0x04) & 0x27));
    do b.put(m.ram[ram_0009_t022]);
    while (--m.ram[ram_000A_t035_loop_counter] != 0);
    b.put(0xFF);
    b.close();
}

// sub_9C27 / sub_9C5C: the attribute byte's address ($0B / $08) and the
// block's quarter in it ($09).
// From $09 / $08 (a copy of the block's address) in place.
void attribute_from_copy(Machine& m) {
    m.ram[ram_000B_t015_ppu_lo] = uint8_t((m.ram[ram_0009_t001_ppu_lo] & 0x1F) >> 2);
    uint8_t row = m.ram[ram_0009_t001_ppu_lo] & 0xC0;
    uint8_t hi = m.ram[ram_0008_t069_ppu_hi] & 0x03;
    // LSR / ROR twice, then two more RORs: the nametable's rows into bits 3-5.
    bool c = hi & 1;
    hi >>= 1;
    row = uint8_t(row >> 1 | c << 7);
    c = hi & 1;
    row = uint8_t(row >> 1 | c << 7);
    row = uint8_t(row >> 1);   // (the carries left are 0: bits 0-5 of the row are clear)
    row = uint8_t(row >> 1);
    m.ram[ram_0009_t001_ppu_lo] = row;
    m.ram[ram_000B_t015_ppu_lo] = uint8_t(((row & 0x38) + m.ram[ram_000B_t015_ppu_lo]) | 0xC0);
    m.ram[ram_0008_t069_ppu_hi] |= 0x03;
}
void attribute_quarter(Machine& m) {   // sub_9C5C
    uint8_t q = (m.ram[ram_0005_t00A_ppu_lo] & 0x20) ? 0x02 : 0x00;
    if (m.ram[ram_0005_t00A_ppu_lo] & 0x02) q++;
    m.ram[ram_0009_t029] = q;
}
void attribute_address(Machine& m) {   // (sub_9C27 runs on into sub_9C5C)
    m.ram[ram_0009_t001_ppu_lo] = m.ram[ram_0005_t00A_ppu_lo];
    m.ram[ram_0008_t069_ppu_hi] = m.ram[ram_0004_t014_ppu_hi];
    attribute_from_copy(m);
    attribute_quarter(m);
}

// loc_9C73_write_to_buffer: the attribute byte $11.
void write_attribute(Machine& m) {
    Buffer b(m);
    b.put(0x01);
    b.put(m.ram[ram_000B_t015_ppu_lo]);
    b.put(m.ram[ram_0008_t069_ppu_hi]);
    b.put(m.ram[ram_0011_t009]);
    b.put(0xFF);
    b.close();
}

// loc_9C0F: the attribute without the bits of the block's quarter
// (tbl_9C23) where $15 says it is now empty.
void write_attribute_masked(Machine& m) {
    m.ram[ram_0015_t004] = uint8_t(~m.ram[ram_0015_t004]);
    m.ram[ram_0011_t009] = uint8_t(m.read(uint16_t(lbl::tbl_9C23 + m.ram[ram_0009_t029])) & m.ram[ram_0015_t004] & m.ram[ram_0011_t007_nametable_attribute]);
    write_attribute(m);
}

// sub_9950: a bank $9A routine (tbl_995F: 0 the block's nametable address,
// 2 its attribute's), by the fixed bank's indirect jump.
void call_bank_9A(Machine& m, uint8_t k) {
    if (k == 0) with_bank(m, 0x9A, game::object_block_address);
    else with_bank(m, 0x9A, game::attribute_address);
}

// sub_98D6: a block destroyed for good: the map cleared, the attribute
// from the level data (nmt_attr set $17 - 3) without it.
void destroy_block(Machine& m, uint8_t x) {
    uint8_t y = map_index(m, x);
    clear_map(m, y);
    pair_bits_vertical(m, x, y);
    uint8_t k = uint8_t((m.ram[ram_0017_t019] - 3) * 2);
    attribute_address(m);   // sub_9BEA
    m.ram[ram_0000_t00E_nmt_attr_index_data] = m.read(uint16_t(lbl::tbl_988D_nmt_attr_index + k));
    m.ram[ram_0000_t00E_nmt_attr_index_data + 1] = m.read(uint16_t(lbl::tbl_988D_nmt_attr_index + k + 1));
    m.cpu.x = x;
    object_attribute(m, x);
    m.ram[ram_0015_tFFF_useless] = uint8_t(~m.ram[ram_0015_t004]);
    m.ram[ram_0011_t009] = uint8_t(m.ram[ram_0015_tFFF_useless] & m.ram[ram_0011_t008_nametable_attribute]);
    write_attribute(m);
}

// sub_9900: a block that becomes solid (the map's $8), its attribute
// updated (vertically through bank $9A's routines and sub_0x03E945).
void make_solid(Machine& m, uint8_t x) {
    if (!(m.ram[ram_blk_scroll_type] & 0x80)) {
        uint8_t y = map_index(m, x);
        set_map_8(m, y);
        pair_bits_vertical(m, x, y);
        attribute_address(m);   // sub_9C09
        m.cpu.x = x;
        attribute_under_object(m, x);
        write_attribute_masked(m);
        return;
    }
    m.cpu.x = x;
    call_bank_9A(m, 0);
    uint8_t save12 = m.ram[0x12], save13 = m.ram[0x13];   // sub_9981
    block_at_object(m, x, 0x00, 0x00);
    uint8_t y = m.cpu.y;   // (the index the lookup leaves)
    m.ram[0x13] = save13;
    m.ram[0x12] = save12;
    m.ram[ram_0008_t045_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);
    set_map_8(m, y);
    pair_bits_across(m, y);
    uint8_t bits = m.ram[ram_0015_t003];
    m.ram[ram_0005_t00A_ppu_lo] = m.ram[ram_0012_t011_ppu_lo];
    m.ram[ram_0004_t014_ppu_hi] = m.ram[ram_0013_t009_ppu_hi];
    m.ram[ram_0014_t007_pos_Y_lo] = uint8_t(field(m, ram_obj_pos_Y_lo, x) - 0x10);
    m.ram[ram_0015_t008_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);
    attribute_at_point_vertical(m);
    call_bank_9A(m, 2);
    m.ram[ram_000B_t015_ppu_lo] = m.ram[ram_0014_t008_ppu_lo];
    m.ram[ram_0008_t069_ppu_hi] = m.ram[ram_0015_t009_ppu_hi];
    m.ram[ram_0015_t004] = bits;
    attribute_quarter(m);
    write_attribute_masked(m);
}

}  // namespace

// loc_9792: tiles at $04/$05 by $08: 0 one row of tbl_980A tile $09 two
// blocks left, 1 two rows of tbl_980C ($09, +3 from stage $0A), else a
// 2x2 set $09 (tbl_9849 0-2, else from the level data, nmt_attr set $09 -
// 3), the block first destroyed ($0A 2) or made solid ($0A 1).
void write_block_tiles(Machine& m, uint8_t x) {
    uint8_t mode = m.ram[ram_0008_t064];
    if (mode != 0x02) {
        uint8_t col = m.ram[ram_0005_t00A_ppu_lo] & 0x1F;
        m.ram[ram_0006_t017] = uint8_t(col - 2);
        if (col < 2) m.ram[ram_0004_t014_ppu_hi] = uint8_t((m.ram[ram_0004_t014_ppu_hi] + 0x04) & 0x27);
        m.ram[ram_0006_t017] &= 0x1F;
        m.ram[ram_0005_t00A_ppu_lo] = uint8_t((m.ram[ram_0005_t00A_ppu_lo] & 0xE0) | m.ram[ram_0006_t017]);
        if (mode == 0x00) {
            m.ram[ram_0009_t022] = m.read(uint16_t(lbl::tbl_980A + m.ram[ram_0009_t022]));
            m.ram[ram_0017_t017_save_X] = x;
            write_tile_run(m);
            next(m, x);
            return;
        }
        if (mode == 0x01) {
            m.ram[ram_0016_t00C_loop_counter] = 0x02;
            uint8_t set = m.ram[ram_blk_id_hi] >= 0x0A ? uint8_t(m.ram[ram_0009_t022] + 3) : m.ram[ram_0009_t022];
            uint8_t k = uint8_t(set * 2);
            m.ram[ram_0017_t017_save_X] = x;
            do {
                m.ram[ram_0009_t022] = m.read(uint16_t(lbl::tbl_980C + k));
                write_tile_run(m);
                next_row(m);
                k++;
            } while (--m.ram[ram_0016_t00C_loop_counter] != 0);
            next(m, x);
            return;
        }
    }
    m.ram[ram_0017_t019] = m.ram[ram_0009_t022];   // loc_9818
    uint8_t change = m.ram[ram_000A_t035_loop_counter];
    if (change == 0x01)
        make_solid(m, x);
    else if (change != 0)
        destroy_block(m, x);
    uint8_t set = m.ram[ram_0017_t019];
    if (set < 0x03) {
        uint8_t k = uint8_t(set * 2);
        m.ram[ram_0000_t017_data] = m.read(uint16_t(lbl::tbl_9849_tiles + k));
        m.ram[ram_0000_t017_data + 1] = m.read(uint16_t(lbl::tbl_9849_tiles + k + 1));
        m.ram[ram_0017_t018_save_X] = x;
        write_tiles_from_table(m);
        next(m, x);
        return;
    }
    uint8_t k = uint8_t((set - 3) * 2);
    m.ram[ram_0000_t01A_nmt_attr_index_data] = m.read(uint16_t(lbl::tbl_988D_nmt_attr_index + k));
    m.ram[ram_0000_t01A_nmt_attr_index_data + 1] = m.read(uint16_t(lbl::tbl_988D_nmt_attr_index + k + 1));
    m.ram[ram_0017_t012_save_X] = x;
    m.ram[ram_0009_t011] = (m.ram[ram_0005_t00A_ppu_lo] & 0x40) ? 0x02 : 0x00;
    if (m.ram[ram_0005_t00A_ppu_lo] & 0x02) m.ram[ram_0009_t011]++;
    m.cpu.x = x;
    quarter_tiles_at_object(m, x);
    write_tiles_from_10(m);
    next(m, x);
}

// 0F: arg1 the kind, arg2 the tiles, arg3 how the block changes.
void op_change_block(Machine& m, uint8_t x, uint8_t kind, uint8_t tiles, uint8_t change) {
    m.ram[ram_0008_t064] = kind;
    m.ram[ram_0009_t022] = tiles;
    m.ram[ram_000A_t035_loop_counter] = change;
    camera_block_address(m, x);
    write_block_tiles(m, x);
}

// 0C: a block crumbles away: the map cleared, its tiles blank ($3F) with
// attribute $55 (in the Main Hall: the level's own tiles redrawn).
void op_crumble_block(Machine& m, uint8_t x) {
    if (field(m, ram_obj_flags, x) & con_obj_flag_01) {
        next(m, x);
        return;
    }
    uint8_t y = map_index(m, x);
    clear_map(m, y);
    m.ram[ram_000E_tFFF_useless] = m.ram[ram_06E0_level_data + y];
    object_block_address(m, x);
    if (m.ram[ram_blk_id_hi] == 0x0C) {   // loc_96F8
        unsigned at = field(m, ram_obj_pos_X_lo, x) + m.ram[ram_cam_pos_lo];
        m.ram[ram_0002_t035] = m.ram[ram_0008_t063] = uint8_t(at);
        unsigned column = unsigned(uint8_t(m.ram[ram_cam_pos_hi] + (at >> 8)) << 8 | uint8_t(at)) << 3;
        m.ram[ram_0002_t035] = uint8_t(column);
        uint8_t a = uint8_t(column >> 8);
        m.ram[ram_0007_tFFF_useless] = a;
        m.ram[ram_0009_t011] = (m.ram[ram_0008_t063] & 0x10) ? 0x03 : 0x02;
        quarter_tiles_of_listed(m, a);
        write_tiles_from_10(m);
        next(m, x);
        return;
    }
    m.ram[ram_0009_t00F_ppu_lo] = m.ram[ram_0005_t00A_ppu_lo];
    m.ram[ram_0008_t055_ppu_hi] = m.ram[ram_0004_t014_ppu_hi];
    m.ram[ram_0007_t01F_save_X] = x;
    for (m.ram[ram_0003_t020_loop_counter] = 2; m.ram[ram_0003_t020_loop_counter] != 0; m.ram[ram_0003_t020_loop_counter]--) {
        Buffer b(m);
        b.put(0x01);
        b.put(m.ram[ram_0005_t00A_ppu_lo]);
        b.put(m.ram[ram_0004_t014_ppu_hi]);
        for (m.ram[ram_0006_t016] = 2; m.ram[ram_0006_t016] != 0; m.ram[ram_0006_t016]--) b.put(0x3F);
        b.put(0xFF);
        b.close();
        next_row(m);
    }
    attribute_from_copy(m);   // (from the copy at $09 / $08: $04 / $05 stay two rows on)
    Buffer b(m);
    b.put(0x01);
    b.put(m.ram[ram_000B_t00E_ppu_lo]);
    b.put(m.ram[ram_0008_t055_ppu_hi]);
    b.put(0x55);
    b.put(0xFF);
    b.close();
    next(m, x);
}

// sub_8C2B: a rising block's rows ($00 of them, from tile set $08,
// tbl_8CA7, 4 later in the Castle Tower and stage 2) at $04/$05, on its
// frame (tbl_8C1F by config, of 4); ram_obj_0646 its height drawn.
void draw_block_rows(Machine& m, uint8_t x) {
    if ((m.ram[ram_00A3_frm_cnt] & 0x03) != m.read(uint16_t(lbl::tbl_8C1F + field(m, ram_obj_config, x)))) return;
    field(m, ram_obj_0646, x) = field(m, ram_obj_pos_Y_lo, x);
    m.ram[ram_0017_t006_save_X] = x;
    if (m.ram[ram_blk_id_hi] == 0x0D || m.ram[ram_blk_id_hi] == 0x02) m.ram[ram_0008_t04C] = uint8_t(m.ram[ram_0008_t04C] + 4);
    m.ram[ram_0001_t03A] = 0;
    Buffer b(m);
    do {
        b.put(0x01);
        b.put(m.ram[ram_0005_t00A_ppu_lo]);
        b.put(m.ram[ram_0004_t014_ppu_hi]);
        uint8_t k = m.ram[ram_0008_t04C];
        uint16_t tiles = uint16_t(m.read(uint16_t(lbl::tbl_8CA7 + k)) | m.read(uint16_t(lbl::tbl_8CA7 + k + 1)) << 8);
        m.ram[ram_0002_t003_data] = uint8_t(tiles);
        m.ram[ram_0002_t003_data + 1] = uint8_t(tiles >> 8);
        uint8_t t = uint8_t(m.ram[ram_0001_t03A] * 4);
        for (m.ram[ram_0007_t012] = 4; m.ram[ram_0007_t012] != 0; m.ram[ram_0007_t012]--) b.put(m.read(uint16_t(tiles + t++)));
        b.put(0xFF);
        next_row(m);
        m.ram[ram_0001_t03A]++;
    } while (--m.ram[ram_0000_t092_tiles_counter] != 0);
    b.close();
}

// sub_8CCF: a rising block drawn whole (mode 3 runs: two of tile 3, then
// two rows of tile tbl_8D79) at tbl_8D85 by config (the other nametable
// by ram_0075), its height from ram_obj_0646.
void draw_block_whole(Machine& m, uint8_t x) {
    uint8_t config = field(m, ram_obj_config, x);
    m.ram[ram_0007_t00F] = m.read(uint16_t(lbl::tbl_8D79 + config));
    uint8_t k = m.read(uint16_t(lbl::tbl_8D6D + config));
    m.ram[ram_0000_t06F_ppu_lo] = m.read(uint16_t(lbl::tbl_8D85_ppu + k));
    m.ram[ram_0001_t01C_ppu_hi] = m.read(uint16_t(lbl::tbl_8D85_ppu + k + 1));
    if (m.ram[ram_0075] & 0x01) m.ram[ram_0001_t01C_ppu_hi] = uint8_t(((m.ram[ram_0001_t01C_ppu_hi] & 0x04) ^ 0x04) | 0x20);
    unsigned row = unsigned(uint8_t((field(m, ram_obj_0646, x) + 0xF8) & 0xF8)) << 2;
    m.ram[ram_0002_t031] = uint8_t(row);
    m.ram[ram_0003_t00F] = uint8_t(row >> 8);
    Buffer b(m);
    auto run = [&](uint8_t count) {   // sub_8D64
        b.put(count);
        b.put(0x00);
    };
    b.put(0x03);
    m.ram[ram_0002_t031] = uint8_t((m.ram[ram_0000_t06F_ppu_lo] & 0x1F) | m.ram[ram_0002_t031]);
    b.put(m.ram[ram_0002_t031]);
    m.ram[ram_0003_t00F] = uint8_t((m.ram[ram_0001_t01C_ppu_hi] & 0x24) | m.ram[ram_0003_t00F]);
    b.put(m.ram[ram_0003_t00F]);
    run(0x03);
    b.put(0x03);
    b.put(uint8_t(m.ram[ram_0002_t031] + 0x03));
    b.put(m.ram[ram_0003_t00F]);
    run(0x03);
    for (m.ram[ram_0006_t01A] = 2; m.ram[ram_0006_t01A] != 0; m.ram[ram_0006_t01A]--) {
        b.put(0x03);
        b.put(++m.ram[ram_0000_t06F_ppu_lo]);
        b.put(m.ram[ram_0001_t01C_ppu_hi]);
        run(m.ram[ram_0007_t00F]);
    }
    b.close();
}

}  // namespace game::objects::level
