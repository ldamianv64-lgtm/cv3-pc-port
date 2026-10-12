// Crumbling blocks (bank_9A.asm $B765-$BE60): floor blocks that crack
// under the player and fall.
//
// The collision map's nibble for a crumbling block counts its cracks
// (tbl_BA48-BA50 by the nibble's half); each frame the player stands on
// one, a counter per 16-pixel column (kept in the PPU buffer's spare tail,
// ram_ppu_buffer + $B0) decides when the next crack comes. A crack swaps a
// tile (tbl_B990 at tbl_B9AE's offset); the last one removes the block:
// its 2x2 tiles and attribute bits are redrawn from the stage's
// replacement metatiles (tbl_BCC2, picked by tbl_BA65 / tbl_BBCA for the
// room), and a falling piece (object $89) appears.
//
// Also two of the bank's PPU helpers: a row of the Clock Tower's gears
// (sub_0x037DCC) and blanking rows of a nametable (sub_0x037DFF).
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/level_engine.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t field, uint8_t x) { return m.ram[uint16_t(field + x)]; }
uint8_t& column_counter(Machine& m, uint8_t x) { return m.ram[uint16_t(ram_ppu_buffer + 0xB0 + (x >> 4))]; }

uint8_t data16(Machine& m, uint8_t y) {   // ($16),Y: the replacement metatile
    return m.read(uint16_t((ram(m, ram_0016_t000_data) | ram(m, ram_0016_t000_data + 1) << 8) + y));
}

// loc_B788: the block at screen point (x, y) in a vertical room: its
// nametable address ($12/$13, nametable $2800), its line in the map ($0B)
// and screen ($0F).
void vertical_address(Machine& m, uint8_t x, uint8_t y) {
    ram(m, ram_0012_t011_ppu_lo) = uint8_t((x & 0xF0) >> 3);
    uint8_t screen = ram(m, ram_cam_pos_hi);
    uint8_t line = sbc(m, y, 0x30, true);
    if (!m.cpu.c) {
        line = sbc(m, line, 0x0F, false);
        screen--;
    }
    line = adc(m, line, ram(m, ram_cam_pos_lo), false);
    if (m.cpu.c || line >= 0xF0) {
        line = uint8_t(line + 0x0F + 1);
        screen++;
    }
    line &= 0xF0;
    ram(m, ram_0000_t0C5) = line;
    ram(m, ram_000B_t017) = line;
    ram(m, ram_000F_t015) = screen;
    ram(m, ram_0013_t009_ppu_hi) = uint8_t((0x0A << 2) | line >> 6);
    ram(m, ram_0000_t0C5) = uint8_t(line << 2);
    ram(m, ram_0012_t011_ppu_lo) |= ram(m, ram_0000_t0C5);
}

// sub_B765: under the player's feet (16 lines down; Grant 12) at x ram_000E.
void vertical_address_at_feet(Machine& m) {
    uint8_t feet = adc(m, ram(m, ram_plr_id) == con_player_Grant ? 0x0C : 0x10, ram(m, ram_plr_pos_Y_lo), false);
    if (m.cpu.c || feet >= 0xF0) feet = adc(m, feet, 0x0F, true);
    vertical_address(m, ram(m, ram_000E_t015_pos_X_lo), feet);
}

// sub_B9B2_calculate_ppu_address: the block under the player in a
// horizontal room (column ram_0013, screen ram_0014).
void horizontal_address(Machine& m) {
    ram(m, ram_0012_t011_ppu_lo) = ram(m, ram_0013_t003) & 0xF0;
    ram(m, ram_0013_t009_ppu_hi) = ((ram(m, ram_0014_t002) ^ ram(m, ram_0075)) & 0x01) ? 0x24 : 0x20;
    uint8_t y = ram(m, ram_plr_pos_Y_lo);
    // The row: bits 3-5 of the feet's line rotated in from the top, bits 6-7 into the high byte.
    uint8_t lo = ram(m, ram_0012_t011_ppu_lo);
    lo = uint8_t(((y >> 3) & 0x01) << 7 | lo >> 1);
    lo = uint8_t(((y >> 4) & 0x01) << 7 | lo >> 1);
    lo = uint8_t(((y >> 5) & 0x01) << 7 | lo >> 1);
    ram(m, ram_0012_t011_ppu_lo) = lo;
    ram(m, ram_0013_t009_ppu_hi) |= uint8_t(y >> 6);
    ram(m, ram_0012_t011_ppu_lo) = adc(m, 0x40, ram(m, ram_0012_t011_ppu_lo), false);
    if (m.cpu.c) ram(m, ram_0013_t009_ppu_hi)++;
}

}  // namespace

// sub_B9E4_calculate_ppu_address: the block's attribute byte address ($14/$15).
void attribute_address(Machine& m) {
    uint8_t hi = ram(m, ram_0013_t009_ppu_hi), lo = ram(m, ram_0012_t011_ppu_lo);
    ram(m, ram_0015_t009_ppu_hi) = uint8_t((hi & 0xFC) | 0x03);
    uint8_t a = uint8_t((hi & 0x03) | 0x0C);
    a = uint8_t(a << 1 | lo >> 7);
    a = uint8_t(a << 1 | ((lo >> 4) & 1));
    a = uint8_t(a << 1 | ((lo >> 3) & 1));
    a = uint8_t(a << 1 | ((lo >> 2) & 1));
    ram(m, ram_0014_t008_ppu_lo) = a;
}

namespace {

// sub_B8B8: the column's counter up; Z set (true) when a crack is due
// (every 2 frames; every 4 in the Caves of Alucard and Mountain Range 1).
bool crack_due(Machine& m) {
    uint8_t slow = ram(m, ram_blk_id_hi) == 0x07 || (ram(m, ram_blk_id_hi) == 0x0A && ram(m, ram_blk_id_lo) == 0x01);
    uint8_t& counter = column_counter(m, ram(m, ram_000E_t015_pos_X_lo));
    counter++;
    m.cpu.a = rc::nz(m.cpu, uint8_t(counter & m.read(uint16_t(lbl::tbl_B8DC + slow))));
    return m.cpu.a == 0;
}

// sub_BA05: the block's crack count advanced in the collision map; $0A the
// crack (negative: the block is gone).
bool crack(Machine& m) {
    uint8_t half = ram(m, ram_00A5);
    uint8_t y = ram(m, ram_0009_t024);
    uint8_t& byte = ram(m, uint16_t(ram_06E0_level_data + y));
    ram(m, ram_0000_t052) = byte & m.read(uint16_t(lbl::tbl_BA50 + half));
    uint8_t v = byte & m.read(uint16_t(lbl::tbl_BA4E + half));
    v = uint8_t(v + m.read(uint16_t((v == m.read(uint16_t(lbl::tbl_BA48 + half)) ? lbl::tbl_BA4A : lbl::tbl_BA4C) + half)));
    column_counter(m, ram(m, ram_000E_t015_pos_X_lo)) = 0;   // sub_BA52
    ram(m, ram_0002_t021_save_Y) = y;
    v &= m.read(uint16_t(lbl::tbl_BA4E + half));
    ram(m, ram_000A_t01A) = v;
    byte = v | ram(m, ram_0000_t052);
    if (v >= 0x10) v >>= 4;
    ram(m, ram_000A_t01A) = uint8_t(v - 0x0C);
    return !(ram(m, ram_000A_t01A) & 0x80);
}

// The PPU writes (mode 1 records).
void record_header(Machine& m) {   // sub_B994_prepare_ppu_buffer
    write_byte_to_buffer(m, con_buf_mode_01);
    write_byte_to_buffer(m, ram(m, ram_0012_t011_ppu_lo));
    write_byte_to_buffer(m, ram(m, ram_0013_t009_ppu_hi));
}

// loc_B982_write_to_buffer: the cracked tile (tbl_B9AE's offset applied, tbl_B990's tile).
void cracked_tile(Machine& m) {
    ram(m, ram_0012_t011_ppu_lo) = uint8_t(m.read(uint16_t(lbl::tbl_B9AE + ram(m, ram_000A_t01A))) + ram(m, ram_0012_t011_ppu_lo));
    record_header(m);
    m.cpu.y = ram(m, ram_000A_t01A);
    write_byte_to_buffer(m, m.read(uint16_t(lbl::tbl_B990 + m.cpu.y)));
    close_buffer(m);
}

// sub_B932: the attribute byte with the replacement's bits (quarter x).
void merge_attribute(Machine& m, uint8_t attr, uint8_t x) {
    ram(m, ram_0001_t005) = attr & m.read(uint16_t(lbl::tbl_B943 + x));
    ram(m, ram_000C_t016_tile) = uint8_t((data16(m, 4) & m.read(uint16_t(lbl::tbl_B947 + x))) | ram(m, ram_0001_t005));
}

// sub_BB91: the Castle Courtyard's first screen and the Mountain Range use other replacements.
void special_replacement(Machine& m) {
    uint8_t v = ram(m, ram_0000_t055);
    uint8_t stage = ram(m, ram_blk_id_hi);
    if (stage == 0x0A) {
        if (v != 0x0E) return;
        ram(m, ram_0000_t055) = ram(m, ram_000B_t017) >= 0xA0 ? 0x0B : 0x0D;
        return;
    }
    if (stage != 0x0B || ram(m, ram_000F_t015) != 0) return;
    uint8_t k = sbc(m, v, 0x0D, true);
    if (!m.cpu.c) return;
    uint8_t y = uint8_t(k << 1);
    if (ram(m, ram_000B_t017) >= 0xA0) y++;
    ram(m, ram_0000_t055) = m.read(uint16_t(lbl::tbl_BBC6 + y));
}

// sub_BB14: replacement metatile `n` of the stage (tbl_BCC2, 5 bytes each) at $16/$17.
void replacement(Machine& m, uint8_t n) {
    ram(m, ram_0000_t055) = n;
    special_replacement(m);
    uint8_t y = uint8_t(ram(m, ram_blk_id_hi) << 1);
    ram(m, ram_0002_t019_data_pointer) = m.read(uint16_t(lbl::tbl_BCC2 + y));
    ram(m, ram_0002_t019_data_pointer + 1) = m.read(uint16_t(lbl::tbl_BCC2 + y + 1));
    ram(m, ram_0000_t055) = uint8_t(uint8_t(ram(m, ram_0000_t055) << 2) + ram(m, ram_0000_t055));
    ram(m, ram_0016_t000_data) = adc(m, ram(m, ram_0000_t055), ram(m, ram_0002_t019_data_pointer), false);
    ram(m, ram_0016_t000_data + 1) = uint8_t(ram(m, ram_0002_t019_data_pointer + 1) + 0x00 + (m.cpu.c ? 1 : 0));
}

// sub_BB5B / sub_BB3E: the room in tbl_BA65's list (stage, room, part,
// screen ram_0007), ram_0003 its place. C clear if found.
bool find_room(Machine& m) {
    ram(m, ram_0002_t018_attempts_counter) = 0x1F;
    ram(m, ram_0004_t00B_match_test_array) = ram(m, ram_blk_id_hi);
    ram(m, ram_0004_t00B_match_test_array + 1) = ram(m, ram_blk_id_lo);
    ram(m, ram_0004_t00B_match_test_array + 2) = ram(m, ram_blk_id_fr);
    ram(m, ram_0003_t006_last_match_index) = 0;
    do {
        uint8_t y = uint8_t(ram(m, ram_0003_t006_last_match_index) << 2);
        uint8_t x = 0;
        for (; x < 4; x++, y++)
            if (ram(m, uint16_t(ram_0004_t00B_match_test_array + x)) != m.read(uint16_t(lbl::tbl_BA65 + y))) break;
        if (x == 4) {
            return true;
        }
        ram(m, ram_0003_t006_last_match_index)++;
    } while (--ram(m, ram_0002_t018_attempts_counter));
    m.cpu.c = true;
    return false;
}

// bra_BAEC: the replacement metatile for the block (tbl_BBCA by room
// and column; the nibble by the column's half).
void block_replacement(Machine& m) {
    ram(m, ram_0000_t0C6) = uint8_t(ram(m, ram_0003_t006_last_match_index) << 3);
    uint8_t x16 = ram(m, ram_000E_t015_pos_X_lo);
    uint8_t half = (x16 >> 4) & 0x01;
    uint8_t y = uint8_t((x16 >> 5) + ram(m, ram_0000_t0C6));
    ram(m, ram_000D_t012) = m.read(uint16_t(lbl::tbl_BBCA + y));
    uint8_t v = ram(m, ram_000D_t012) & m.read(uint16_t(lbl::tbl_BA4E + half));
    if (half == 0) v >>= 4;
    replacement(m, v);
}

bool replacement_vertical(Machine& m) {   // sub_BAE1 (via sub_BB3E)
    uint8_t line = adc(m, sbc(m, ram(m, ram_plr_pos_Y_lo), 0x20, true), ram(m, ram_cam_pos_lo), false);
    bool wrap = m.cpu.c || line >= 0xF0;
    if (wrap) line = uint8_t(line + 0x0F + 1);
    ram(m, ram_000B_t017) = line;
    ram(m, ram_0004_t00B_match_test_array + 3) = uint8_t(ram(m, ram_cam_pos_hi) + wrap);
    if (!find_room(m)) return false;
    block_replacement(m);
    return true;
}

bool replacement_horizontal(Machine& m) {   // sub_BAE7 (via sub_BB5B)
    ram(m, ram_0004_t00B_match_test_array + 3) = ram(m, ram_000F_t015);
    if (!find_room(m)) return false;
    block_replacement(m);
    return true;
}

// sub_B8DE: the attribute byte's new value ($0C): the block's quarter
// (from its address) takes the replacement's palette; if its neighbour
// (the other half of the tbl_BBCA byte) is gone too and not solid, its
// quarter as well.
void new_attribute(Machine& m) {
    uint8_t lo = ram(m, ram_0012_t011_ppu_lo);
    ram(m, ram_0004_t020) = uint8_t(((lo >> 6) & 0x01) << 1 | ((lo >> 1) & 0x01));
    merge_attribute(m, ram(m, ram_0011_t007_nametable_attribute), ram(m, ram_0004_t020));
    uint8_t half = ram(m, ram_00A5);
    uint8_t mask = m.read(uint16_t(lbl::tbl_BA50 + half));
    uint8_t other = ram(m, ram_000D_t012) & mask;
    if (other == mask) return;
    if (half != 0) other >>= 4;
    ram(m, ram_0000_t055) = other;
    m.cpu.y = ram(m, ram_0009_t024);
    if (ram(m, uint16_t(ram_06E0_level_data + m.cpu.y)) & mask) return;
    uint8_t keep16 = ram(m, ram_0016_t000_data), keep17 = ram(m, ram_0016_t000_data + 1);
    replacement(m, ram(m, ram_0000_t055));
    merge_attribute(m, ram(m, ram_000C_t016_tile), ram(m, ram_0004_t020) ^ 0x01);
    ram(m, ram_0016_t000_data + 1) = keep17;
    ram(m, ram_0016_t000_data) = keep16;
}

// sub_B970_write_to_buffer: 2 of the replacement's tiles from y.
uint8_t two_tiles(Machine& m, uint8_t y) {
    record_header(m);
    write_byte_to_buffer(m, data16(m, y++));
    write_byte_to_buffer(m, data16(m, y++));
    close_buffer(m);
    return y;
}

// sub_B94B: the replacement's 2x2 tiles and the attribute byte.
void draw_replacement(Machine& m) {
    uint8_t y = two_tiles(m, 0);
    ram(m, ram_0012_t011_ppu_lo) |= 0x20;
    y = two_tiles(m, y);
    write_byte_to_buffer(m, con_buf_mode_01);
    write_byte_to_buffer(m, ram(m, ram_0014_t008_ppu_lo));
    write_byte_to_buffer(m, ram(m, ram_0015_t009_ppu_hi));
    write_byte_to_buffer(m, ram(m, ram_000C_t016_tile));
    close_buffer(m);
}

// sub_B831: the block gone: its replacement drawn, the sound.
void block_gone(Machine& m) {
    attribute_address(m);
    new_attribute(m);
    draw_replacement(m);
    play_sound(m, con_sfx_block);
}

// sub_B883_find_empty_object_slot_01_11 / sub_B891: the falling piece (object $89).
bool falling_piece(Machine& m) {
    uint8_t x = 1;
    while (x < 0x12 && obj(m, ram_obj_id, x) != 0) x++;
    if (x == 0x12) {
        m.cpu.x = 0x13;
        return false;
    }
    m.cpu.x = x;
    clear_object_state(m, x);
    obj(m, ram_obj_id, x) = 0x89;
    objects::prepare_animation(m, x, con_obj_type_0C, 0);
    obj(m, ram_obj_anim_id, x) = 0xE8;
    obj(m, ram_obj_0658_damage_type, x) = 0x01;
    obj(m, ram_obj_facing, x) = 0x01;   // facing left
    obj(m, ram_obj_flags, x) = con_obj_flag_20 + con_obj_flag_40;
    obj(m, ram_obj_spr_A, x) = 0x03;
    return true;
}

uint8_t half_bit(Machine& m) { return ram(m, ram_00A5) ? 0x10 : 0x00; }

}  // namespace

// sub_0x0377CF_crumbling_blocks (Y = the block's collision byte; ram_00A5 its half).
void crumbling_block(Machine& m) {
    ram(m, ram_0009_t024) = m.cpu.y;
    if (ram(m, ram_blk_scroll_type) & 0x80) {   // vertical rooms
        ram(m, ram_000E_t015_pos_X_lo) = ram(m, ram_0010_t01D_pos_X_lo);
        vertical_address_at_feet(m);
        if (!crack_due(m)) return;
        if (crack(m)) {
            play_sound(m, con_sfx_10);
            return cracked_tile(m);
        }
        if (!replacement_vertical(m)) return;
        ram(m, ram_0014_t007_pos_Y_lo) = uint8_t(ram(m, ram_plr_pos_Y_lo) + 0x08);
        ram(m, ram_0015_t008_pos_X_lo) = ram(m, ram_000E_t015_pos_X_lo);
        attribute_at_point_vertical(m);
        block_gone(m);
        if (!falling_piece(m)) return;   // loc_B83F
        uint8_t x = m.cpu.x;
        obj(m, ram_obj_pos_X_lo, x) = uint8_t((ram(m, ram_000E_t015_pos_X_lo) & 0xE0) | half_bit(m));
        obj(m, ram_obj_pos_Y_lo, x) = uint8_t(ram(m, ram_plr_pos_Y_lo) + 0x1D);
        return;
    }
    ram(m, ram_000E_t015_pos_X_lo) = ram(m, ram_0013_t003);
    ram(m, ram_000F_t015) = ram(m, ram_0014_t002);
    if (!crack_due(m)) return;
    if (crack(m)) {
        play_sound(m, con_sfx_10);
        horizontal_address(m);
        return cracked_tile(m);
    }
    if (!replacement_horizontal(m)) return;
    horizontal_address(m);
    attribute_under_player(m, m.read(uint16_t(lbl::tbl_0x03C95B_prg_bank + ram(m, ram_blk_id_hi))));
    block_gone(m);
    if (!falling_piece(m)) return;   // loc_B85E
    uint8_t x = m.cpu.x;
    uint8_t px = uint8_t((uint8_t(ram(m, ram_0012_t011_ppu_lo) << 3) & 0xE0) | half_bit(m));
    obj(m, ram_obj_pos_X_lo, x) = uint8_t(px - ram(m, ram_cam_pos_lo));
    obj(m, ram_obj_pos_Y_lo, x) = uint8_t(ram(m, ram_plr_pos_Y_lo) + 0x1E);
}

// sub_0x037DCC: a row of tiles $BC/$BE (then $BD/$BF) at $2300.
void gear_row(Machine& m) {
    write_byte_to_buffer(m, con_buf_mode_01);
    write_byte_to_buffer(m, 0x00);
    write_byte_to_buffer(m, 0x23);
    ram(m, ram_0003_t005) = 0xBC;
    for (uint8_t y = 0; y < 0x20; y++) {
        if (y == 0x10) ram(m, ram_0003_t005) = 0xBD;
        write_byte_to_buffer(m, ram(m, ram_0003_t005));
        write_byte_to_buffer(m, uint8_t(ram(m, ram_0003_t005) + 0x02));
    }
    close_buffer(m);
}

// sub_0x037DFF: blanking row ram_07F1 of area ram_07F0 (tbl_BE5D_ppu_address;
// tbl_BE61 rows), a row a call ($FF once done).
void gear_blank_row(Machine& m) {
    if (!(ram(m, ram_07F0) & 0x80)) {
        ram(m, ram_07F0) |= 0x80;
        ram(m, ram_07F1) = 0;
    }
    uint8_t y = uint8_t(ram(m, ram_07F0) << 1);
    unsigned row = ram(m, ram_07F1) << 5;
    ram(m, ram_0001_t02F_ppu_hi) = uint8_t(row >> 8);
    ram(m, ram_0000_t050_ppu_lo) = adc(m, m.read(uint16_t(lbl::tbl_BE5D_ppu_address + y)), uint8_t(row), false);
    ram(m, ram_0001_t02F_ppu_hi) = uint8_t(m.read(uint16_t(lbl::tbl_BE5D_ppu_address + y + 1)) + ram(m, ram_0001_t02F_ppu_hi) + (m.cpu.c ? 1 : 0));
    write_byte_to_buffer(m, con_buf_mode_01);
    write_byte_to_buffer(m, ram(m, ram_0000_t050_ppu_lo));
    write_byte_to_buffer(m, ram(m, ram_0001_t02F_ppu_hi));
    for (int i = 0; i < 0x20; i++) write_byte_to_buffer(m, 0x00);
    close_buffer(m);
    m.cpu.y = ram(m, ram_07F0) & 0x7F;
    ram(m, ram_07F1)++;
    rc::cmp(m.cpu, ram(m, ram_07F1), m.read(uint16_t(lbl::tbl_BE61 + m.cpu.y)));
    if (m.cpu.c) ram(m, ram_07F1) = 0xFF;
}

// ofs_062_0x037792_00 (bank $84's level objects): the nametable address of object x's block.
void object_block_address(Machine& m) {
    uint8_t x = m.cpu.x;
    vertical_address(m, obj(m, ram_obj_pos_X_lo, x), obj(m, ram_obj_pos_Y_lo, x));
}

}  // namespace game
