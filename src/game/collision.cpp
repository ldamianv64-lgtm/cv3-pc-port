// The collision map lookup (bank_FF.asm, sub_0x03FCED and its other
// entries).
//
// The map (ram_06E0_level_data) holds the kind of each 16x16 block in a
// nibble, two blocks a byte (the high nibble is the left one). In
// horizontal levels it is a ring of 12 columns, each 32 pixels wide and
// 12 bytes (rows) tall, starting 32 pixels down the screen; in vertical
// levels rows of 8 bytes (256 pixels) that wrap like the 240-line
// nametable. Kinds: 0 empty, 1 sinking, 2 and 3 conveyors, 4 and $0C up
// crumbling, 5 and 7 spikes, the others solid.
//
// Like the original, the lookups leave A (the kind, with Z), Y (the map
// index or the X it was given), C and V from its last arithmetic, and the
// scratch bytes $10-$14 and ram_00A5 (which half of the byte); some
// callers add in that carry.
#include "game/objects.h"

#include "game/rewrite.h"
#include "game/wide_gameplay.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects {

namespace {

// bra_FD31 / bra_FD3F: the block's nibble. The carry is the one the index
// was computed with, except that the left half's CMP #$00 sets it.
uint8_t map_kind(Machine& m, uint8_t index, bool right_half) {
    m.ram[ram_00A5] = right_half;
    uint8_t byte = m.ram[ram_06E0_level_data + index];
    uint8_t kind = right_half ? byte & 0x0F : byte >> 4;
    if (!right_half) m.cpu.c = true;
    m.cpu.y = index;
    return kind;
}

// loc_FD0D: horizontal levels. The column pair is world X / 32 (tbl_FD61:
// 8 per 256 pixels) modulo 12; tbl_FD4C is 12 bytes a column.
uint8_t horizontal_block(Machine& m, uint8_t row, uint8_t x_lo, uint8_t x_hi) {
    m.ram[ram_0014_t002] = x_hi;
    uint8_t column = uint8_t((x_lo >> 5) | m.read(uint16_t(lbl::tbl_FD61 + x_hi)));
    while (column >= 0x0C) column -= 0x0C;
    m.cpu.a = m.read(uint16_t(lbl::tbl_FD4C + column));
    m.cpu.c = false;
    rc::adc(m.cpu, row);
    uint8_t kind = map_kind(m, m.cpu.a, x_lo & 0x10);
    if (wide::margin(m) != 0) {   // (enhancement) past the game's map: the room's, from the ROM
        int world = int16_t(x_hi << 8 | x_lo);
        if (!wide::ring_holds(m, world)) kind = wide::kind_beyond(m, world, row);
    }
    return kind;
}

// loc_FCA1: vertical levels: ram_0011 is the Y relative to the camera's
// (ram_0013 its sign), skipping the 16 lines between the map's 240-line
// halves.
uint8_t vertical_block(Machine& m, uint8_t x) {
    uint8_t column = x >> 5;
    m.ram[ram_0012_t00A] = column;
    uint8_t dy = m.ram[ram_0011_t014_cam_pos_lo];
    unsigned sum = m.ram[ram_cam_pos_lo] + dy;
    uint8_t y = uint8_t(sum);
    bool carry = sum > 0xFF;
    if (m.ram[ram_0013_t007] & 0x80) {
        if (!carry) y = uint8_t(y - 0x10);
        else if (y >= 0xF0) y = uint8_t(y + 0x10);
    } else {
        if (carry) y = uint8_t(y + 0x10);
        else if (y >= 0xF0) y = uint8_t(y + 0x10);
    }
    m.cpu.a = uint8_t((y & 0xF0) >> 1);
    m.cpu.c = false;
    rc::adc(m.cpu, column);
    return map_kind(m, m.cpu.a, m.ram[ram_0010_t01D_pos_X_lo] & 0x10);
}

// loc_FCED: a point on the screen (Y is its X).
uint8_t screen_block(Machine& m, uint8_t x, uint8_t y) {
    m.cpu.a = y;
    m.cpu.c = true;
    rc::sbc(m.cpu, 0x20);   // the map starts 32 lines down
    if (!m.cpu.c) return 0;   // bra_FC7C / bra_FD49: off the map: empty
    rc::cmp(m.cpu, m.cpu.a, 0xC0);
    if (m.cpu.c) return 0;   // bra_FC7C / bra_FD49: off the map: empty
    uint8_t row = m.cpu.a >> 4;
    m.ram[ram_0011_t00F_pos_Y_lo] = row;
    m.ram[ram_0010_t018_pos_X_lo] = x;
    unsigned world = m.ram[ram_cam_pos_lo] + x;
    m.ram[ram_0013_t003] = uint8_t(world);
    return horizontal_block(m, row, uint8_t(world), uint8_t(m.ram[ram_cam_pos_hi] + (world >> 8)));
}

// bra_FC7F_vertical: from the player, in vertical levels. Above ram_00D0
// (the top of the map while the screen scrolls down) is off the map.
uint8_t vertical_from_player(Machine& m, uint8_t dx, uint8_t dy) {
    m.cpu.a = dx;
    m.cpu.c = false;
    rc::adc(m.cpu, m.ram[ram_plr_pos_X_lo]);
    uint8_t x = m.cpu.a;
    m.ram[ram_0013_t007] = x;
    m.cpu.a = dy;
    m.cpu.c = false;
    rc::adc(m.cpu, m.ram[ram_plr_pos_Y_lo]);
    rc::cmp(m.cpu, m.cpu.a, m.ram[ram_00D0_pos_X_lo]);
    if (!m.cpu.c) return 0;   // bra_FC7C / bra_FD49: off the map: empty
    rc::sbc(m.cpu, 0x33);
    m.ram[ram_0011_t014_cam_pos_lo] = m.cpu.a;
    m.ram[ram_0013_t007] = m.cpu.c ? 0x00 : 0xFF;
    m.ram[ram_0010_t01D_pos_X_lo] = x;
    return vertical_block(m, x);
}

}  // namespace

uint8_t block_at_player(Machine& m, uint8_t dx, uint8_t dy) {   // sub_0x03FCED
    if (m.ram[ram_blk_scroll_type] & 0x80) return vertical_from_player(m, dx, dy);
    uint8_t x = uint8_t(dx + m.ram[ram_plr_pos_X_lo]);
    uint8_t y = uint8_t(dy + m.ram[ram_plr_pos_Y_lo]);
    return screen_block(m, x, y);
}

uint8_t block_at_screen(Machine& m, uint8_t x, uint8_t y) {   // sub_0x03FC26_check_tile
    m.ram[ram_0010_t030] = y;
    return screen_block(m, x, y);
}

uint8_t block_at_object(Machine& m, uint8_t i, uint8_t dx, uint8_t dy) {   // sub_0x03FC2E
    m.ram[ram_0010_t01D_pos_X_lo] = dx;
    if (m.ram[ram_blk_scroll_type] & 0x80) {   // bra_FBF5_vertical
        uint8_t x = uint8_t(dx + m.ram[ram_obj_pos_X_lo + i]);
        m.ram[ram_0010_t01D_pos_X_lo] = x;
        m.cpu.a = uint8_t(dy + m.ram[ram_obj_pos_Y_lo + i]);
        m.cpu.c = true;
        rc::sbc(m.cpu, 0x33);
        m.ram[ram_0011_t014_cam_pos_lo] = m.cpu.a;
        m.ram[ram_0013_t007] = m.cpu.c ? 0x00 : 0xFF;
        return vertical_block(m, x);
    }
    // The object's X as a 16-bit offset from the camera: dx sign-extended,
    // and objects marked con_obj_flag_01 are a screen off to the left or
    // (near X 0) to the right.
    uint8_t sign = (dx & 0x80) ? 0xFF : 0x00;
    m.ram[ram_0005_t012_pos_Y_lo] = sign;
    uint8_t page = 0;
    // (widescreen gameplay: objects reach further, see game/wide_gameplay.h)
    const uint8_t split = wide::margin(m) != 0 ? 0x80 : 0x21;
    if (m.ram[ram_obj_flags + i] & con_obj_flag_01) page = m.ram[ram_obj_pos_X_lo + i] < split ? 0x01 : 0xFF;
    m.ram[ram_0011_t00F_pos_Y_lo] = page;
    unsigned x = dx + m.ram[ram_obj_pos_X_lo + i];
    m.ram[ram_0010_t01D_pos_X_lo] = uint8_t(x);
    m.ram[ram_0014_t002] = uint8_t(page + sign + (x >> 8));
    m.cpu.a = uint8_t(dy + m.ram[ram_obj_pos_Y_lo + i]);
    m.cpu.c = true;
    rc::sbc(m.cpu, 0x20);
    if (!m.cpu.c) return 0;   // bra_FC7C / bra_FD49: off the map: empty
    rc::cmp(m.cpu, m.cpu.a, 0xC0);
    if (m.cpu.c) return 0;   // bra_FC7C / bra_FD49: off the map: empty
    uint8_t row = m.cpu.a >> 4;
    m.ram[ram_0011_t00F_pos_Y_lo] = row;
    unsigned world = m.ram[ram_cam_pos_lo] + uint8_t(x);
    m.ram[ram_0013_t003] = uint8_t(world);
    uint8_t hi = uint8_t(m.ram[ram_cam_pos_hi] + m.ram[ram_0014_t002] + (world >> 8));
    return horizontal_block(m, row, uint8_t(world), hi);
}

}  // namespace game::objects
