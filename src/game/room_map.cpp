#include "game/room_map.h"

#include "game/rewrite.h"
#include "game/wide_gameplay.h"
#include "runtime/rom.h"
#include "names/val.h"

namespace game {

namespace {

// A byte of 8 KB PRG bank `bank8k` at CPU address `addr`.
uint8_t prg_byte(const Machine& m, unsigned bank8k, uint16_t addr) {
    const Rom& rom = m.mapper.rom();
    size_t banks = rom.prg.size() / 0x2000;
    return rom.prg[(bank8k % banks) * 0x2000 + (addr & 0x1FFF)];
}

// sub_C905_select_proper_prg_bank_for_blk, without mapping it: the room's
// data bank from tbl_C94B_prg_bank (in the level engine's bank, 8 KB bank $1E).
uint8_t room_bank(const Machine& m) {
    uint8_t stage = m.ram[ram_blk_id_hi], room = m.ram[ram_blk_id_lo], part = m.ram[ram_blk_id_fr];
    uint8_t y = stage;
    if (stage == 0x0E && room == 0 && part == 0x01) y = 0x01;   // Final Clock Tower
    if (stage == 0x0D) {                                        // Castle Tower
        if (room == 0 && part <= 0x01) y = 0x02;
        else if ((room == 0x02 && part == 0x02) || (room == 0x03 && part == 0)) y = 0x05;
    }
    return prg_byte(m, 0x1E, uint16_t(lbl::tbl_C94B_prg_bank + y));
}

uint16_t word(const Machine& m, uint16_t at) { return uint16_t(m.ram[at] | m.ram[at + 1] << 8); }

// sub_D3B9_convert_byte: a tile's collision class; tiles it has no class
// for leave `y` as it was.
uint8_t collision_class(const Machine& m, uint8_t tile, uint8_t y) {
    if (!(tile & 0x80) || tile < 0xC0) {
        uint16_t thresholds = (tile & 0x80) ? ram_0778 : ram_0770;
        for (y = 0; y < 8; y++)
            if (tile < m.ram[thresholds + y]) break;
        return y;
    }
    if (tile == 0xDC || tile == 0xDD) return 0x05;
    if (tile == 0xDE || tile == 0xDF) return 0x07;
    if (tile == 0xE4 || tile == 0xE5) return 0x00;
    return y;
}

}  // namespace

RoomMap RoomMap::current(const Machine& m) {
    RoomMap r;
    if (m.ram[ram_main_script] != con_0018_gameplay) return r;
    if (m.ram[ram_blk_scroll_type] & 0x80) return r;   // vertical rooms are a screen wide
    r.valid = true;
    r.bank = room_bank(m);
    r.end = (m.ram[ram_0071_blk_config_cam_pos_hi] + 1) * 256;
    r.map = word(m, ram_0050_t000_data);
    r.tiles = word(m, ram_tile_blocks_data);
    r.attributes = word(m, ram_005F_t000_nametable_attr_data);
    return r;
}

uint8_t RoomMap::byte(const Machine& m, uint16_t addr) const {
    return prg_byte(m, (bank & 0x7E) | ((addr - 0x8000) >> 13 & 1), addr);
}

uint8_t RoomMap::metatile(const Machine& m, int world, int row) const {
    int column = world / 32;
    return byte(m, uint16_t(map + 1 + (column / 8) * 0x30 + row * 8 + column % 8));
}

bool RoomMap::tile_at(const Machine& m, int world, int tile_row, uint8_t& tile, unsigned& palette) const {
    if (!valid || world < 0 || world >= end || tile_row < 4 || tile_row > 27) return false;
    int row = (tile_row - 4) / 4, in_row = (tile_row - 4) % 4, in_column = (world / 8) % 4;
    uint8_t id = metatile(m, world, row);
    tile = byte(m, uint16_t(tiles + id * 16 + in_row * 4 + in_column));
    uint8_t attribute = byte(m, uint16_t(attributes + id));
    if (row == 0) attribute &= 0xF0;
    palette = (attribute >> (((in_row / 2) * 2 + in_column / 2) * 2)) & 3;
    return true;
}

// The level engine (horizontal_scrolling) makes a metatile's collision
// bytes from its tile rows 0 and 2 (the top metatile: row 2 only, its
// upper half 0), each byte from the tiles at columns 0 and 2, after
// copying the row: the left class defaults to the tile index reached, the
// right to the left's class.
uint8_t RoomMap::kind_at(const Machine& m, int world, int row) const {
    if (!valid || world < 0 || world >= end || row < 0 || row > 11) return 0;
    if (row == 0) return 0;   // the top metatile's upper half (the HUD's)
    int metatile_row = row / 2, tile_row = (row % 2) * 2;
    uint8_t id = metatile(m, world, metatile_row);
    uint16_t at = uint16_t(tiles + id * 16 + tile_row * 4);
    uint8_t left = collision_class(m, byte(m, at), uint8_t(tile_row * 4 + 4));
    if (!(world & 0x10)) return left;
    return collision_class(m, byte(m, uint16_t(at + 2)), left);
}

uint8_t collision_kind(Machine& m, int sx, int sy) {
    auto nibble = [&](uint8_t index, bool right) {
        uint8_t byte = m.ram[ram_06E0_level_data + index];
        return uint8_t(right ? byte & 0x0F : byte >> 4);
    };
    if (m.ram[ram_blk_scroll_type] & 0x80) {   // vertical_block's arithmetic
        if (sx < 0 || sx > 0xFF || sy < 0 || sy > 0xFF) return 0;
        unsigned dy = uint8_t(sy - 0x33);
        bool above = sy < 0x33;
        unsigned sum = m.ram[ram_cam_pos_lo] + dy;
        uint8_t y = uint8_t(sum);
        bool carry = sum > 0xFF;
        if (above) {
            if (!carry) y = uint8_t(y - 0x10);
            else if (y >= 0xF0) y = uint8_t(y + 0x10);
        } else if (carry || y >= 0xF0) {
            y = uint8_t(y + 0x10);
        }
        return nibble(uint8_t(((y & 0xF0) >> 1) + (sx >> 5)), sx & 0x10);
    }
    if (sy < 0x20 || sy >= 0xE0) return 0;
    uint8_t row = uint8_t((sy - 0x20) >> 4);
    int world = (m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]) + sx;
    if (world < 0) return 0;
    if (!wide::ring_holds(m, world)) return RoomMap::current(m).kind_at(m, world, row);
    uint8_t x_lo = uint8_t(world), x_hi = uint8_t(world >> 8);   // horizontal_block's
    uint8_t column = uint8_t((x_lo >> 5) | m.read(uint16_t(lbl::tbl_FD61 + x_hi)));
    while (column >= 0x0C) column -= 0x0C;
    return nibble(uint8_t(m.read(uint16_t(lbl::tbl_FD4C + column)) + row), x_lo & 0x10);
}

}  // namespace game
