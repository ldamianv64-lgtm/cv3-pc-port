// Bank $80's first half (bank_80.asm $8001-$9214): the status bar and the
// game's bookkeeping.
//
// - the PPU data lists (tbl_98E4: palettes, the HUD frame, portraits...),
//   which every screen writes through sub_ECE9_write_data_to_ppu_buffer;
// - CHR banks for the character and the room, the room's palettes, fades;
// - points (BCD), extra lives, hearts, and the HUD's numbers and bars;
// - the debug menu (main script 07) and the cursors of the menus;
// - starting a game (special names), restarting a room after death.
#include "game/coop.h"
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t field, uint8_t x) { return m.ram[uint16_t(field + x)]; }
uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

// A pointer kept in zero page ($00/$01 and the like), as the original's (zp),Y.
void set_pointer(Machine& m, uint16_t zp, uint16_t to) {
    ram(m, zp) = uint8_t(to);
    ram(m, uint16_t(zp + 1)) = uint8_t(to >> 8);
}
uint8_t at_pointer(Machine& m, uint16_t zp, uint8_t y) {
    return m.read(uint16_t((ram(m, zp) | ram(m, uint16_t(zp + 1)) << 8) + y));
}

void set_ppu_address(Machine& m, uint16_t to) {
    ram(m, ram_ppu_address_hi) = uint8_t(to >> 8);
    ram(m, ram_ppu_address_lo) = uint8_t(to);
}

uint8_t& buffer(Machine& m, int at) { return m.ram[uint16_t(ram_ppu_buffer + uint8_t(at))]; }

// --- The PPU data lists (tbl_98E4) -------------------------------------------------------------

// sub_985E_prepare_pointers: list `id`'s pointer in $00/$01; $02 masks its
// bytes (ids $80 and up: everything written as 0).
void prepare_list(Machine& m, uint8_t id) {
    uint8_t y = uint8_t(id << 1);
    set_pointer(m, ram_0000_t00A_data, word(m, uint16_t(lbl::tbl_98E4 + y)));
    ram(m, ram_0002_t029_mask) = (id & 0x80) ? 0x00 : 0xFF;
}

// sub_0x03ED13_read_byte_from_another_bank: byte y of the list, from bank
// ram_00B1 (then bank $80 again).
uint8_t list_byte(Machine& m, uint8_t y) {
    uint8_t bank = ram(m, ram_00B1_t001_prg_bank);
    if (bank != 0x80) prg_bankswitch(m, bank);
    uint8_t v = at_pointer(m, ram_0000_t00A_data, y);
    if (bank != 0x80) prg_bankswitch(m, 0x80);
    return v;
}

// The list's bytes up to $FF or $FE (masked; Y past the end marker).
// Returns the end marker.
uint8_t list_bytes(Machine& m, uint8_t& y) {
    for (;;) {
        uint8_t v = list_byte(m, y++);
        if (v == 0xFF || v == 0xFE) {
            close_buffer(m);
            return v;
        }
        write_byte_to_buffer(m, v & ram(m, ram_0002_t029_mask));
    }
}

// loc_982B: records of mode 1, each with its own address, $FE between them.
void write_list(Machine& m, uint8_t id, uint8_t bank) {
    ram(m, ram_00B1_t001_prg_bank) = bank;
    prepare_list(m, id);
    uint8_t y = 0;
    uint8_t end;
    do {
        write_byte_to_buffer(m, con_buf_mode_01);
        write_byte_to_buffer(m, list_byte(m, y++));
        write_byte_to_buffer(m, list_byte(m, y++));
        end = list_bytes(m, y);
    } while (end == 0xFE);
    m.cpu.y = y;
}

// sub_98A9: ram_0790/0791 (a nametable address) two rows down, past the
// attribute table into the next nametable down.
void next_rows(Machine& m) {
    unsigned at = (ram(m, ram_0791) << 8 | ram(m, ram_0790)) + 0x40;
    ram(m, ram_0790) = uint8_t(at);
    ram(m, ram_0791) = uint8_t(at >> 8);
    bool past = (ram(m, ram_0791) & 0x08) ? ram(m, ram_0791) >= 0x2B : ram(m, ram_0791) >= 0x23;
    while (past) {   // bra_98C5_loop
        if (ram(m, ram_0790) < 0xC0) return;
        ram(m, ram_0791) ^= 0x0B;
        ram(m, ram_0790) &= 0x2D;
        past = ram(m, ram_0791) >= 0x2B;
    }
}

// sub_0x001883: the list's rows at ram_0790/0791 instead of its own
// addresses, two rows apart.
void write_list_at_0790(Machine& m, uint8_t id, uint8_t bank) {
    ram(m, ram_00B1_t001_prg_bank) = bank;
    prepare_list(m, id);
    uint8_t y = 0;
    uint8_t end;
    do {
        write_byte_to_buffer(m, con_buf_mode_01);
        write_byte_to_buffer(m, ram(m, ram_0790));
        write_byte_to_buffer(m, ram(m, ram_0791));
        end = list_bytes(m, y);
        next_rows(m);
    } while (end == 0xFE);
}

// The fixed bank's ways in (sub_0x03ECEC, sub_ECE9, loc_0x03ED06): map bank
// $80 (saving the bank), write, restore it (loc_E67F_restore_prg_bank).
template <void (*Write)(Machine&, uint8_t, uint8_t)>
void from_fixed_bank(Machine& m, uint8_t id, uint8_t bank) {
    prg_bankswitch_saving_previous(m, 0x80);
    Write(m, id, bank);
    m.cpu.a = ram(m, ram_0022_prg_bank);
    prg_bankswitch(m, m.cpu.a);
}

// --- CHR banks ---------------------------------------------------------------------------------

}  // namespace

// sub_0x000023: the room's background and sprite CHR banks (tbl_8066_chr_banks by stage, room, part).
void stage_chr_banks(Machine& m) {
    set_pointer(m, ram_0008_t01B_data, word(m, uint16_t(lbl::tbl_8066_chr_banks + uint8_t(ram(m, ram_blk_id_hi) << 1))));
    uint8_t lo4 = uint8_t(ram(m, ram_blk_id_lo) << 2);
    ram(m, ram_000F_t000_blk_id_lo_x04) = lo4;
    set_pointer(m, ram_000A_t000_data, uint16_t(at_pointer(m, ram_0008_t01B_data, lo4) | at_pointer(m, ram_0008_t01B_data, uint8_t(lo4 + 1)) << 8));
    uint8_t fr = ram(m, ram_blk_id_fr);
    uint8_t y = uint8_t(uint8_t(fr << 1) + fr);
    ram(m, ram_chr_bank______5129) = at_pointer(m, ram_000A_t000_data, y);
    ram(m, ram_chr_bank_5126_512A) = at_pointer(m, ram_000A_t000_data, uint8_t(y + 1));
    ram(m, ram_chr_bank_5125_____) = at_pointer(m, ram_000A_t000_data, uint8_t(y + 2));
    y = uint8_t(lo4 + 2);
    set_pointer(m, ram_000A_t001_data, uint16_t(at_pointer(m, ram_0008_t01B_data, y) | at_pointer(m, ram_0008_t01B_data, uint8_t(y + 1)) << 8));
    y = uint8_t(fr << 1);
    ram(m, ram_chr_bank_5122) = at_pointer(m, ram_000A_t001_data, y);
    ram(m, ram_chr_bank_5123) = at_pointer(m, ram_000A_t001_data, uint8_t(y + 1));
    chr_sprite_banks(m);
    chr_5124_to_512B(m);
}

namespace {

// sub_83F9: 8 bytes at ram_0770 + x for background CHR bank `bank`'s
// animated tiles (runs of count, value).
void animation_tiles(Machine& m, uint8_t x, uint8_t bank) {
    uint16_t list;
    if (bank == con__chr_bank + 0x33) list = word(m, lbl::tbl_8493);
    else if (bank == con__chr_bank + 0x36) list = word(m, lbl::tbl_8493 + 2);
    else if (bank == con__chr_bank + 0x37) list = word(m, lbl::tbl_8493 + 4);
    else list = word(m, uint16_t(lbl::tbl_843D + uint8_t((bank - 0x44) << 1)));
    set_pointer(m, ram_0008_t01C_data, list);
    uint8_t y = 0;
    do {
        uint8_t count = at_pointer(m, ram_0008_t01C_data, y++);
        uint8_t v = at_pointer(m, ram_0008_t01C_data, y++);
        do ram(m, uint16_t(ram_0770 + x++)) = v;
        while (--count);
        ram(m, ram_000A_t017_loop_counter) = 0;
    } while (x & 0x07);
}

}  // namespace

// sub_0x0003FE: ram_0770-077F for the room's two animated background banks.
void animation_tile_lists(Machine& m) {
    animation_tiles(m, 0x00, ram(m, ram_chr_bank______5129));
    animation_tiles(m, 0x08, ram(m, ram_chr_bank_5126_512A));
}

// sub_90CD_set_chr_banks: the HUD's background banks.
void hud_chr_banks(Machine& m) {
    ram(m, ram_chr_bank_5124_5128) = con__chr_bank + 0x40;
    ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x43;
}

namespace {

// --- Palettes ----------------------------------------------------------------------------------

// sub_8501_prepare_palette_pointers_for_current_area: $08/$09 the stage's
// list (the Main Hall's own in the 2nd quest), $0A/$0B the room's background
// colors, $0E where its sprite colors' pointer is.
void palette_pointers(Machine& m) {
    uint8_t stage = ram(m, ram_blk_id_hi);
    if (stage == 0x0C && ram(m, ram_quest) != 0) stage = 0x0F;
    set_pointer(m, ram_0008_t01D_palette_data_pointer, word(m, uint16_t(lbl::tbl_85CD_palette_indexes + uint8_t(stage << 1))));
    uint8_t y = uint8_t(ram(m, ram_blk_id_lo) << 2);
    set_pointer(m, ram_000A_t015_palette_data, uint16_t(at_pointer(m, ram_0008_t01D_palette_data_pointer, y) |
                                                        at_pointer(m, ram_0008_t01D_palette_data_pointer, uint8_t(y + 1)) << 8));
    ram(m, ram_000E_t00F_data_index) = uint8_t(y + 2);
}

}  // namespace

// loc_8574_update_3_colors_for_sprites: the partner's palette, then 3 of
// the room's sprite colors over its end (tbl_89CE_3_colors_for_sprites).
void room_sprite_colors(Machine& m) {
    write_partner_sprite_palette(m);
    uint8_t y = ram(m, ram_000E_t00F_data_index);
    set_pointer(m, ram_000A_t014_palette_data, uint16_t(at_pointer(m, ram_0008_t01D_palette_data_pointer, y) |
                                                        at_pointer(m, ram_0008_t01D_palette_data_pointer, uint8_t(y + 1)) << 8));
    uint8_t id = at_pointer(m, ram_000A_t014_palette_data, ram(m, ram_blk_id_fr));
    y = uint8_t(uint8_t(id << 1) + id);
    uint8_t x = ram(m, ram_index_ppu_buffer);
    for (int i = 0; i < 3; i++) buffer(m, x++ - 0x10) = m.read(uint16_t(lbl::tbl_89CE_3_colors_for_sprites + y++));
    ram(m, ram_000C_t00B_colors_counter) = 0;
    m.cpu.x = x;
}

namespace {

// sub_85A4_sypha_invincibility_colors
void sypha_invincibility_colors(Machine& m) {
    update_sprite_colors(m);
    uint8_t x = ram(m, ram_index_ppu_buffer);
    for (uint8_t y = 0; y < 3; y++) buffer(m, x++ - 0x18) = m.read(uint16_t(lbl::tbl_85B8_colors + y));
}

// --- Brightness --------------------------------------------------------------------------------

// sub_8BA2_brightness_update: the two palettes (background, sprites) just
// written from ram_0015 on, each color + ram_0012 (black below 0).
void brightness_update(Machine& m) {
    uint8_t x = ram(m, ram_0015_t001_copy_index_ppu_buffer);
    for (int half = 0; half < 2; half++) {
        x = uint8_t(x + 4);   // past the record's header
        for (int palette = 0; palette < 4; palette++) {
            for (int color = 0; color < 3; color++) {
                uint8_t v = uint8_t(buffer(m, x) + ram(m, ram_0012_t001_brightness_change));
                buffer(m, x++) = (v & 0x80) ? 0x0F : v;
            }
            x++;
        }
    }
    ram(m, ram_0000_t04C_main_loop_counter) = 0;
    ram(m, ram_0013_t000_palette_counter) = 0;
    ram(m, ram_0014_t000_colors_counter) = 0;
}

}  // namespace

// sub_0x000B84_decrease_brightness (list 0) and sub_0x000B80_increase_brightness
// (list 2): every 6 frames the next step of tbl_8BD1_brightness
// (ram_00B4; $FF once done, then black: -$40).
void fade_step(Machine& m, uint8_t list) {
    if (--ram(m, ram_00B5_brightness_timer) == 0) {
        ram(m, ram_00B4_t001_flag)++;
        ram(m, ram_00B5_brightness_timer) = 0x06;
    }
    set_pointer(m, ram_0010_t001_brightness_data, word(m, uint16_t(lbl::tbl_8BD1_brightness + list)));
    uint8_t change = at_pointer(m, ram_0010_t001_brightness_data, ram(m, ram_00B4_t001_flag));
    if (change == 0xFF) {
        ram(m, ram_00B4_t001_flag) = 0xFF;
        change = 0xC0;
    }
    ram(m, ram_0012_t001_brightness_change) = change;
    brightness_update(m);
}

namespace {

// --- Points, lives and hearts (BCD) ------------------------------------------------------------
//
// The carry runs through m.cpu.c, as in the original's ADC chain (its
// callers read the carry these leave).

// sub_8C6D_add_X_to_score: BCD a + $00[x] + C. C: past 99.
uint8_t bcd_add(Machine& m, uint8_t a, uint8_t x) {
    uint8_t add = ram(m, uint16_t(ram_0000_t046_add + x));
    ram(m, ram_0006_t002) = a & 0xF0;
    ram(m, ram_0007_t000) = a & 0x0F;
    uint8_t v = uint8_t((add & 0x0F) + ram(m, ram_0007_t000) + (m.cpu.c ? 1 : 0));   // the ones
    rc::cmp(m.cpu, v, 0x0A);
    if (m.cpu.c) v = adc(m, v, 0x05, true);   // +6: a ten
    v = adc(m, v, ram(m, ram_0006_t002), m.cpu.c);
    ram(m, ram_0006_t002) = v;
    v = adc(m, add & 0xF0, v, m.cpu.c);   // the tens
    if (!m.cpu.c) {
        rc::cmp(m.cpu, v, 0xA0);
        if (!m.cpu.c) return v;
    }
    v = uint8_t(v - 0xA0);
    m.cpu.c = true;
    return v;
}

// sub_8C69_add_X_to_number: BCD a + n (the callers clear C first).
uint8_t bcd_add_number(Machine& m, uint8_t a, uint8_t n) {
    ram(m, ram_0000_t046_add) = n;
    m.cpu.c = false;
    return bcd_add(m, a, 0);
}

void print_lives(Machine& m) {   // sub_8E3C_print_lives_amount
    set_ppu_address(m, 0x2097);
    print_number(m, ram(m, ram_lives));
}

}  // namespace

// sub_0x000C2A_add_1_life (up to 99)
void add_life(Machine& m) {
    uint8_t lives = bcd_add_number(m, ram(m, ram_lives), 0x01);
    if (m.cpu.c) return;
    ram(m, ram_lives) = lives;
    play_sound(m, con_sfx_extra_life);
    print_lives(m);
}

// sub_0x000BF3_add_points: $01-$03 (BCD, low first) to the score, 999999
// at most; past ram_extra_life_score (ten thousands) a life, the next one
// 50000 further on.
void add_score(Machine& m) {
    ram(m, ram_0000_t046_add) = 0x03;
    m.cpu.c = false;
    for (uint8_t y = 0; y < 3; y++) {
        uint16_t digits = uint16_t(ram_score_0000xx + y);
        ram(m, digits) = bcd_add(m, ram(m, digits), uint8_t(y + 1));
        ram(m, ram_0000_t046_add)--;
    }
    if (m.cpu.c) {
        ram(m, ram_score_0000xx) = 0x99;
        ram(m, ram_score_00xx00) = 0x99;
        ram(m, ram_score_xx0000) = 0x99;
        return;
    }
    rc::cmp(m.cpu, ram(m, ram_score_xx0000), ram(m, ram_extra_life_score));
    if (!m.cpu.c) return;
    uint8_t next = bcd_add_number(m, ram(m, ram_extra_life_score), 0x05);
    ram(m, ram_extra_life_score) = m.cpu.c ? 0xFF : next;
    add_life(m);
}

// sub_0x000C3F_decrease_hearts (A = cost, less than 10)
void decrease_hearts(Machine& m, uint8_t cost) {
    ram(m, ram_0000_t029_hearts_cost) = cost;
    ram(m, ram_0001_t000_hearts_ones) = ram(m, ram_hearts) & 0x0F;
    ram(m, ram_0002_t00F_hearts_tens) = ram(m, ram_hearts) & 0xF0;
    uint8_t v = sbc(m, ram(m, ram_0001_t000_hearts_ones), cost, true);
    if (!m.cpu.c) {   // borrow a ten
        ram(m, ram_0001_t000_hearts_ones) = uint8_t(v - 0x06);
        ram(m, ram_0002_t00F_hearts_tens) = uint8_t(ram(m, ram_0002_t00F_hearts_tens) - 0x10);
        v = ram(m, ram_0001_t000_hearts_ones) & 0x0F;
    }
    m.cpu.a = rc::nz(m.cpu, uint8_t(v | ram(m, ram_0002_t00F_hearts_tens)));
    ram(m, ram_hearts) = m.cpu.a;
}

// sub_0x000C69_add_hearts (X = how many, BCD; up to 99)
void add_hearts(Machine& m, uint8_t n) {
    uint8_t hearts = bcd_add_number(m, ram(m, ram_hearts), n);
    ram(m, ram_hearts) = m.cpu.c ? 0x99 : hearts;
}

namespace {

// --- The HUD -----------------------------------------------------------------------------------

void print_hearts(Machine& m) {   // sub_8C97_print_hearts_amount
    set_ppu_address(m, 0x2077);
    print_number(m, ram(m, ram_hearts));
    if (m.tweaks.coop) {   // (couch co-op) player 2's hearts, under its bar: heart, "=", two digits (blank when it is not in play)
        const bool in_play = m.coop.have;
        const uint8_t h = in_play ? coop::player2_hearts(m) : 0;
        set_ppu_address(m, 0x20A7);
        uint8_t x = open_record(m, con_buf_mode_01);
        buffer(m, x++) = in_play ? 0x91 : 0x00;
        buffer(m, x++) = in_play ? 0x4C : 0x00;
        buffer(m, x++) = in_play ? uint8_t(0x41 + h / 10 % 10) : 0x00;
        buffer(m, x++) = in_play ? uint8_t(0x41 + h % 10) : 0x00;
        close_record(m, x);
    }
}

// sub_8CD1: a bar of 8 tiles for ram_0008 points of health: a full tile
// ($0A) per 8 points, the last one full from 5 up, half ($0B) below; the
// rest empty ($85).
void health_bar(Machine& m) {
    uint8_t x = open_record(m, con_buf_mode_01);
    uint8_t& hp = ram(m, ram_0008_t06A_hp);
    uint8_t& tiles = ram(m, ram_0009_t000_tiles_counter);
    tiles = 0x08;
    for (;;) {
        if (hp == 0) break;
        rc::cmp(m.cpu, hp, 0x08);
        if (m.cpu.c) {
            buffer(m, x++) = ram(m, ram_000A_t018_fill_tile_1);
            hp = uint8_t(hp - 0x08);
            if (--tiles == 0) break;
            continue;
        }
        rc::cmp(m.cpu, hp, 0x05);
        buffer(m, x++) = m.cpu.c ? ram(m, ram_000A_t018_fill_tile_1) : ram(m, ram_000B_t000_fill_tile_2);
        --tiles;
        break;
    }
    if (tiles != 0) {
        for (uint8_t y = tiles; y != 0; y--) buffer(m, x++) = 0x85;
    }
    close_record(m, x);
}

// sub_8D21_print_timer_amount
void print_timer(Machine& m) {
    set_ppu_address(m, 0x2052);
    print_number(m, ram(m, ram_blk_timer_x00));
    ram(m, ram_ppu_address_lo) += 2;
    print_number(m, ram(m, ram_blk_timer_0xx));
}

// sub_8D3B_print_score_amount
void print_score(Machine& m) {
    set_ppu_address(m, 0x2046);
    print_number(m, ram(m, ram_score_xx0000));
    ram(m, ram_ppu_address_lo) += 2;
    print_number(m, ram(m, ram_score_00xx00));
    ram(m, ram_ppu_address_lo) += 2;
    print_number(m, ram(m, ram_score_0000xx));
}

}  // namespace

// sub_8D96_print_blk_number: the stage's number and the room's letter (tbl_8DCF).
void print_blk_number(Machine& m) {
    set_pointer(m, ram_0008_t020_data, word(m, uint16_t(lbl::tbl_8DCF + uint8_t(ram(m, ram_blk_id_hi) << 1))));
    set_ppu_address(m, 0x205B);
    uint8_t x = open_record(m, con_buf_mode_01);
    buffer(m, x) = at_pointer(m, ram_0008_t020_data, 0);
    close_record(m, uint8_t(x + 1));
    set_ppu_address(m, 0x205E);
    x = open_record(m, con_buf_mode_01);
    uint8_t y = uint8_t(ram(m, ram_blk_id_lo) + 1);
    buffer(m, x) = at_pointer(m, ram_0008_t020_data, y);
    close_record(m, uint8_t(x + 1));
}

namespace {

// The HUD's icons sit 4 lines higher in vertical rooms.
uint8_t hud_y(Machine& m, uint8_t y) {
    m.cpu.x = rc::nz(m.cpu, ram(m, ram_blk_scroll_type));
    return (m.cpu.x & 0x80) ? uint8_t(y - 0x04) : y;
}

// sub_8E92_set_subweapon_data: slot 18, the subweapon's icon (tbl_8ECF).
void subweapon_icon(Machine& m) {
    uint8_t id = ram(m, uint16_t(ram_subweapon_id + ram(m, ram_player)));
    uint16_t at = uint16_t(lbl::tbl_8ECF + uint8_t(uint8_t(id << 2) + id));
    obj(m, ram_obj_anim_id, con_obj_index_18) = m.read(at);
    obj(m, ram_obj_type, con_obj_index_18) = m.read(uint16_t(at + 1));
    obj(m, ram_obj_pos_X_lo, con_obj_index_18) = m.read(uint16_t(at + 2));
    obj(m, ram_obj_pos_Y_lo, con_obj_index_18) = hud_y(m, m.read(uint16_t(at + 3)));
    obj(m, ram_obj_spr_A, con_obj_index_18) = m.read(uint16_t(at + 4));
    obj(m, ram_obj_facing, con_obj_index_18) = 0x01;
}

// sub_8F6A_clear_expansion_memory: ExRAM $5C00-$5CBF and $5FC0-$5FCF.
void clear_exram(Machine& m) {
    for (uint16_t a = 0x5C00; a < 0x5CC0; a++) m.write(a, 0);
    for (uint16_t a = 0x5FC0; a < 0x5FD0; a++) m.write(a, 0);
}

}  // namespace

// sub_0x000D76_prepare_hud_info: once the frame's drawing started (the
// MMC5's in-frame flag), the whole HUD.
void prepare_hud_info(Machine& m) {
    while (!(m.read(0x5204) & 0x40)) {}   // sub_8D60_wait_for_irq
    clear_exram(m);
    write_ppu_data(m, con_98E4_hud);
    print_score(m);
    print_hp(m);
    print_timer(m);
    print_blk_number(m);
    print_hearts(m);
    print_lives(m);
    print_partner_portrait(m);
    uint8_t y = hud_y(m, 0x24);
    obj(m, ram_obj_pos_Y_lo, con_obj_index_18) = y;
    obj(m, ram_obj_pos_Y_lo, con_obj_index_19) = y;
}

namespace {

// --- Menus -------------------------------------------------------------------------------------

// loc_8B4A_set_cursor_animation_data: the player's slot as the menu's cursor.
void cursor_sprite(Machine& m) {
    ram(m, ram_plr_type) = con_obj_type_00;
    ram(m, ram_plr_anim_id) = 0x40;
}

// sub_0x000B39_set_game_over_cursor_position (list 2) and
// loc_8B32_set_debug_menu_cursor_position (list 4): x, and the line of
// choice ram_006B (tbl_8B04_cursor_position).
void vertical_cursor(Machine& m, uint8_t x, uint8_t list) {
    ram(m, ram_plr_pos_X_lo) = x;
    set_pointer(m, ram_0008_t01E_data, word(m, uint16_t(lbl::tbl_8B04_cursor_position + list)));
    ram(m, ram_plr_pos_Y_lo) = at_pointer(m, ram_0008_t01E_data, ram(m, ram_006B_subscript));
    cursor_sprite(m);
}

}  // namespace

void game_over_cursor(Machine& m) { vertical_cursor(m, 0x58, 0x02); }

// sub_0x000B65_set_title_screen_cursor_position
void title_cursor(Machine& m) {
    ram(m, ram_plr_pos_Y_lo) = 0xCB;
    set_pointer(m, ram_0008_t01F_data, word(m, lbl::tbl_8B04_cursor_position));
    ram(m, ram_plr_pos_X_lo) = at_pointer(m, ram_0008_t01F_data, ram(m, ram_006B_subscript));
    cursor_sprite(m);
}

namespace {

// loc_8A42_print_debug_menu_numbers: stage, room, part, character. (Each
// print falls into sub_0x000B39_set_game_over_cursor_position, as the
// original's does.)
void print_debug_menu(Machine& m) {
    const uint8_t values[4] = {ram(m, ram_blk_id_hi), ram(m, ram_blk_id_lo), ram(m, ram_blk_id_fr), ram(m, ram_plr_id)};
    for (uint8_t i = 0; i < 4; i++) {   // sub_8B1A_print_debug_menu_number
        uint8_t y = uint8_t(i * 2);
        ram(m, ram_ppu_address_lo) = m.read(uint16_t(lbl::tbl_8B12_ppu + y));
        ram(m, ram_ppu_address_hi) = m.read(uint16_t(lbl::tbl_8B12_ppu + y + 1));
        print_number(m, values[i]);
        game_over_cursor(m);
    }
    vertical_cursor(m, 0x70, 0x04);
}

}  // namespace

// loc_0x000A2C_debug_menu_handler (main script 07): Select picks a line, A
// and B change it, Start plays from there.
void debug_menu(Machine& m) {
    uint8_t step = ram(m, ram_0019_subscript);
    if (step == 0) {
        far_call(m, 0x80, clear_for_continue);   // sub_E819
        ram(m, ram_chr_bank_5120) = con__chr_bank + 0x00;
        ram(m, ram_chr_bank_5121) = con__chr_bank + 0x01;
        ram(m, ram_chr_bank______5129) = con__chr_bank + 0x41;
        ram(m, ram_006B_subscript) = 0;
        ram(m, ram_0019_subscript)++;
        return;
    }
    if (step == 1) {
        ram(m, ram_0019_subscript)++;
        clear_nametables(m);
        return;
    }
    if (step == 2) {
        ram(m, ram_0019_subscript)++;
        return print_debug_menu(m);
    }
    uint8_t press = ram(m, ram_btn_press);
    uint8_t line = ram(m, ram_006B_subscript);
    if (press & con_btn_Start) {   // bra_8AE0
        far_call(m, 0x80, clear_for_continue);   // sub_E819
        far_call(m, 0x88, timer_and_spawn);      // sub_E684
        ram(m, ram_0039) = 0;
        uint8_t who = ram(m, ram_plr_id);
        ram(m, ram_player) = who ? 0x01 : 0x00;
        ram(m, ram_partner) = who ? who : 0xFF;
        ram(m, ram_main_script) = con_0018_gameplay;
        ram(m, ram_002A_script) = con_002A_00;
        return;
    }
    if (press & con_btn_Select) {
        ram(m, ram_006B_subscript) = line == 3 ? 0 : uint8_t(line + 1);
    } else if (press & con_btn_A) {
        if (line == 0) ram(m, ram_blk_id_hi)++;
        else if (line == 1) ram(m, ram_blk_id_lo)++;
        else if (line == 2) ram(m, ram_blk_id_fr)++;
        else ram(m, ram_plr_id) = (ram(m, ram_plr_id) + 1) & 0x03;
    } else if (press & con_btn_B) {
        auto down = [&](uint16_t at) { if (ram(m, at) != 0) ram(m, at)--; };
        if (line == 0) down(ram_blk_id_hi);
        else if (line == 1) down(ram_blk_id_lo);
        else if (line == 2) down(ram_blk_id_fr);
        else ram(m, ram_plr_id) = (ram(m, ram_plr_id) - 1) & 0x03;
    }
    print_debug_menu(m);
}

namespace {

// --- Starting and restarting -------------------------------------------------------------------

// sub_9031_check_name: ram_name against special name y/2 (tbl_904D_special_names).
bool name_is(Machine& m, uint8_t y) {
    set_pointer(m, ram_0008_t021_data, word(m, uint16_t(lbl::tbl_904D_special_names + y)));
    for (y = 0; y < 8; y++) {
        if (ram(m, uint16_t(ram_name + y)) != at_pointer(m, ram_0008_t021_data, y)) {
            return false;
        }
    }
    return true;
}

}  // namespace

// sub_0x001015_check_for_special_name (from the second name on) and
// sub_8FFE_check_for_special_name (all): the name's code (1 ten lives, 2 2nd
// quest, 3-5 a partner) in Y, C set; Y the mismatch's place otherwise.
bool special_name(Machine& m, bool with_lives) {
    static const uint8_t kCodes[5] = {0x01, 0x02, 0x03, 0x04, 0x05};
    for (uint8_t i = with_lives ? 0 : 1; i < 5; i++) {
        if (name_is(m, uint8_t(i * 2))) {
            m.cpu.y = kCodes[i];
            return true;
        }
    }
    return false;
}

// sub_907F (loc_0x00108F): a new game's state: HUD banks, health, hearts,
// 2 lives, the next life at 20000, and what a special name gives.
void new_game_state(Machine& m) {
    ram(m, ram_for_2000) = 0xB0;
    hud_chr_banks(m);
    default_hp_and_hearts(m);
    ram(m, ram_extra_life_score) = 0x02;
    uint8_t lives = 0x02;
    if (special_name(m, true)) {
        uint8_t code = m.cpu.y;
        if (code == 0x01) {
            lives = 0x10;   // "HELP ME"
        } else if (code == 0x02) {
            ram(m, ram_quest) = 0x01;
        } else if (ram(m, ram_partner) == 0xFF) {   // a partner, if none yet
            static const uint8_t kPartner[3] = {con_player_Alucard, con_player_Sypha, con_player_Grant};
            ram(m, ram_partner) = kPartner[code - 3];
        }
    }
    ram(m, ram_lives) = lives;
}

// sub_0x000F90: a new game from checkpoint ram_002E (tbl_8F9E: stage, room).
void new_game_at_checkpoint(Machine& m) {
    new_game_state(m);
    ram(m, ram_score_0000xx) = 0;
    ram(m, ram_score_00xx00) = 0;
    ram(m, ram_score_xx0000) = 0;
    uint8_t at = m.read(uint16_t(lbl::tbl_8F9E + ram(m, ram_002E)));
    ram(m, ram_blk_id_lo) = at & 0x0F;
    ram(m, ram_blk_id_hi) = at >> 4;
}

// sub_0x000FC0: the checkpoint to continue from (tbl_8FD1: per stage, the
// last room of its first half, then the two halves' checkpoints).
void set_checkpoint(Machine& m) {
    uint8_t y = uint8_t(ram(m, ram_blk_id_hi) * 3);
    if (m.read(uint16_t(lbl::tbl_8FD1 + y)) < ram(m, ram_blk_id_lo)) y++;
    uint8_t at = m.read(uint16_t(lbl::tbl_8FD1 + y + 1));
    if (at == 0x03 && ram(m, ram_002F_flag) != 0) at = 0x04;
    ram(m, ram_002E) = at;
}

void clear_stopwatch(Machine& m) {   // sub_90D6_clear_stopwatch_data
    ram(m, ram_stopwatch_flag) = 0;
    ram(m, ram_stopwatch_timer) = 0;
    ram(m, ram_06C9_se_flag) = 0;
    ram(m, ram_00B3_flag) = 0;
}

namespace {

// loc_9130: a room's state from scratch: flags, timers, the frozen
// objects, every object and ram_0780-07C2.
void reset_room_state(Machine& m) {
    hud_chr_banks(m);
    ram(m, ram_for_2000) = 0xB0;
    ram(m, ram_plr_state) &= ~con_plr_state_80;
    for (uint16_t at : {ram_0078_flag, ram_invinc_timer, ram_00B0_oam_flag, ram_00B2_counter, ram_00AD_timer,
                        ram_pause_ability_flag, ram_00C0_useless_00, ram_00C2_flag, ram_00C8_flag, ram_00C1_obj_id,
                        uint16_t(ram_00C4_frozen_objects), uint16_t(ram_00C4_frozen_objects + 1), uint16_t(ram_00CC_array),
                        uint16_t(ram_00CC_array + 1), ram_00BA})
        ram(m, at) = 0;
    clear_all_objects(m);
    obj(m, ram_obj_anim_id, 0x17) = 0;
    obj(m, ram_obj_anim_id, con_obj_index_1A) = 0;
    obj(m, ram_obj_anim_id, con_obj_index_1B) = 0;
    obj(m, ram_obj_flags, con_obj_index_1A) = 0;
    obj(m, ram_obj_flags, con_obj_index_1B) = 0;
    for (uint8_t x = 0; x < 0x43; x++) ram(m, uint16_t(0x0780 + x)) = 0;
}

}  // namespace

// sub_0x0010F2: a stage's state on entering it.
void enter_stage_state(Machine& m) {
    ram(m, ram_for_2000) = 0xB0;
    no_split(m);
    set_boss_hp(m);
    ram(m, ram_plr_anim_id) = 0;
    obj(m, ram_obj_anim_id, con_obj_index_18) = 0;
    obj(m, ram_obj_anim_id, con_obj_index_19) = 0;
    ram(m, ram_0074_flag) = 0;
    ram(m, ram_0075) = 0;
    ram(m, ram_plr_state) = con_plr_state_00;
    clear_stopwatch(m);
    clear_taken_marks(m);
    reset_room_state(m);
}

// sub_0x001117_clear_some_stuff
void clear_some_stuff(Machine& m) {
    ram(m, ram_plr_spd_Y_lo) = 0;
    ram(m, ram_plr_spd_Y_fr) = 0;
    clear_stopwatch(m);
    clear_taken_marks(m);
    reset_room_state(m);
}

// sub_0x001127: a room's state, its level data cleared (ram_06E0-076F).
void enter_room_state(Machine& m) {
    if (ram(m, ram_0107_se) == 0x5F) ram(m, ram_0074_flag) = 0;
    ram(m, ram_for_2000) = 0xB0;
    no_split(m);
    ram(m, ram_0075) = 0;
    for (uint8_t x = 0; x < 0x90; x++) ram(m, uint16_t(ram_06E0_level_data + x)) = 0;   // sub_917F
    reset_room_state(m);
}

// sub_0x00119B: memory cleared for a continue, keeping the character, the
// boss's health and ram_00BE.
void clear_for_continue(Machine& m) {
    ram(m, ram_for_2000) = 0xB0;
    no_split(m);
    hud_chr_banks(m);
    set_pausing(m, true);
    uint8_t who = ram(m, ram_plr_id), boss_hp = ram(m, ram_copy_hp_boss), count = ram(m, ram_00BE_loop_counter);
    clear_memory(m, 0x50);
    ram(m, ram_00BE_loop_counter) = count;
    ram(m, ram_copy_hp_boss) = boss_hp;
    ram(m, ram_plr_id) = who;
    default_hp_and_hearts(m);
}

// loc_0x0011C2 (gameplay state 19): the player flickers until the screen
// timer runs out, then the saved state goes on.
void flicker_wait(Machine& m) {
    ram(m, ram_invinc_timer) = 0;
    ram(m, ram_plr_flags) = con_obj_flag_00;
    uint8_t spr = 0;
    if (--ram(m, ram_screen_timer_lo) == 0) {
        ram(m, ram_002A_script) = ram(m, ram_009F_copy_002A_script);
        ram(m, ram_plr_state) &= ~con_plr_state_80;
    } else {
        spr = ram(m, ram_frm_cnt) & 0x03;
    }
    ram(m, ram_plr_spr_A) = spr;
}

// sub_0x0011E5: back to the room's start after a death: full health and
// hearts, except at the boss rooms where the boss's health only.
void restart_room(Machine& m) {
    far_call(m, 0x80, clear_some_stuff);   // sub_E795
    uint8_t stage = ram(m, ram_blk_id_hi), room = ram(m, ram_blk_id_lo);
    bool boss_room = (stage == 0x03 && room == 0x03)      // Ship of Fools
                     || (stage == 0x0A && room == 0x04)   // Mountain Range
                     || (stage == 0x0E && room != 0x00);  // Final Clock Tower
    if (boss_room) set_boss_hp(m);
    else default_hp_and_hearts(m);
    ram(m, ram_plr_state) = con_plr_state_00;   // loc_91F1
    ram(m, ram_0075) = 0;
    ram(m, ram_0074_flag) = 0;
    ram(m, ram_002A_script) = con_002A_00;
}

// --- Shared with the rest of bank $80 ----------------------------------------------------------

void write_ppu_data(Machine& m, uint8_t id) { from_fixed_bank<write_list>(m, id, 0x80); }
void write_ppu_data(Machine& m, uint8_t id, uint8_t data_bank) { from_fixed_bank<write_list>(m, id, data_bank); }
void write_ppu_rows(Machine& m, uint8_t id, uint8_t data_bank) { from_fixed_bank<write_list_at_0790>(m, id, data_bank); }

// sub_0x03FBB4_increase_brightness / sub_0x03FBBF_decrease_brightness:
// the fade's step with bank $80 mapped (saving the bank).
void brightness_step(Machine& m, bool brighter) {
    prg_bankswitch_saving_previous(m, 0x80);
    fade_step(m, brighter ? 0x02 : 0x00);
    m.cpu.a = ram(m, ram_0022_prg_bank);
    prg_bankswitch(m, m.cpu.a);
}

void player_chr_banks(Machine& m) {   // sub_8001
    m.cpu.y = ram(m, ram_plr_id);
    uint8_t bank = m.read(uint16_t(lbl::tbl_800F_chr_bank + m.cpu.y));
    ram(m, ram_chr_bank_5120) = bank;
    ram(m, ram_chr_bank_5121) = uint8_t(bank + 0x01);
}

// sub_852C_update_background_and_sprite_palette: the room's 9 background
// colors (tbl_8779_9_colors_for_background, ids from $1C on past the table's
// first 256 bytes) into the sprite palette record's end, then its sprite colors.
void update_palettes(Machine& m) {
    write_ppu_data(m, con_98E4_09_spr_pal);
    palette_pointers(m);
    ram(m, ram_0007_t001_overflow_flag) = 0;
    uint8_t id = at_pointer(m, ram_000A_t015_palette_data, ram(m, ram_blk_id_fr));
    if (id >= 0x1C) {
        id -= 0x1C;
        ram(m, ram_0007_t001_overflow_flag)++;
    }
    ram(m, ram_0000_t02A) = id;
    uint16_t colors = ram(m, ram_0007_t001_overflow_flag) ? uint16_t(lbl::tbl_8779_9_colors_for_background + 0xFC)
                                                           : uint16_t(lbl::tbl_8779_9_colors_for_background);
    uint8_t y = uint8_t((id << 3) + id);
    uint8_t x = ram(m, ram_index_ppu_buffer);
    for (int palette = 0; palette < 3; palette++) {
        for (int color = 0; color < 3; color++) buffer(m, x++ - 0x0C) = m.read(uint16_t(colors + y++));
        x++;
    }
    ram(m, ram_000C_t002_colors_counter) = 0;
    ram(m, ram_000D_t000_palette_counter) = 0;
    room_sprite_colors(m);
}

void update_sprite_colors(Machine& m) {   // sub_859E_update_3_colors_for_sprites
    palette_pointers(m);
    room_sprite_colors(m);
}

// sub_85BB_write_partner_sprite_palette: the character's palette (tbl_85C9) and the end record.
void write_partner_sprite_palette(Machine& m) {
    uint8_t who = ram(m, ram_plr_id);
    write_ppu_data(m, m.read(uint16_t(lbl::tbl_85C9_partner_sprite_palette + who)));
    write_ppu_data(m, con_98E4_3F00_0000);
}

// sub_8CA6_print_hp_amount
void print_hp(Machine& m) {
    set_ppu_address(m, 0x2067);
    ram(m, ram_0008_t06A_hp) = ram(m, ram_hp_player);
    ram(m, ram_000A_t018_fill_tile_1) = 0x83;
    ram(m, ram_000B_t000_fill_tile_2) = 0x84;
    health_bar(m);
    set_ppu_address(m, 0x2087);
    // (couch co-op) the boss bar's place also shows player 2's health, with the same bar and a "P2" label.
    const bool player2 = coop::shows_player2_bar(m);
    ram(m, ram_0008_t06A_hp) = player2 ? coop::player2_hp(m) : ram(m, ram_hp_boss);
    ram(m, ram_000A_t018_fill_tile_1) = 0x93;
    ram(m, ram_000B_t000_fill_tile_2) = 0x94;
    health_bar(m);
    if (m.tweaks.coop) {   // the row's label: "P2" or "ENEMY" (font tiles)
        static const uint8_t kP2[5] = {0x5F, 0x43, 0x00, 0x00, 0x00};
        static const uint8_t kEnemy[5] = {0x54, 0x5D, 0x54, 0x5C, 0x68};
        set_ppu_address(m, 0x2080);
        uint8_t x = open_record(m, con_buf_mode_01);
        for (uint8_t t : player2 ? kP2 : kEnemy) buffer(m, x++) = t;
        close_record(m, x);
    }
}

// sub_8E4B_print_partner_portrait: the other character's (tbl_8E5D), if any.
void print_partner_portrait(Machine& m) {
    uint8_t other = ram(m, uint16_t(ram_0039 + (ram(m, ram_player) ^ 0x01)));
    if (other & 0x80) return;
    write_ppu_data(m, m.read(uint16_t(lbl::tbl_8E5D + other)));
}

// sub_8E61_display_subweapon: slot 18 the subweapon, slot 19 the multiplier (tbl_8EC9).
void display_subweapon(Machine& m) {
    subweapon_icon(m);
    uint8_t y = uint8_t(ram(m, uint16_t(ram_subweapon_multiplier + ram(m, ram_player))) << 1);
    obj(m, ram_obj_anim_id, con_obj_index_19) = m.read(uint16_t(lbl::tbl_8EC9 + y));
    obj(m, ram_obj_type, con_obj_index_19) = m.read(uint16_t(lbl::tbl_8EC9 + y + 1));
    obj(m, ram_obj_spr_A, con_obj_index_19) = 0;
    obj(m, ram_obj_facing, con_obj_index_19) = 0x01;
    obj(m, ram_obj_pos_X_lo, con_obj_index_19) = 0xD8;
    obj(m, ram_obj_pos_Y_lo, con_obj_index_19) = hud_y(m, 0x24);
}

void default_hp_and_hearts(Machine& m) {   // sub_90C0_set_default_hp_and_hearts
    ram(m, ram_hearts) = 0x05;
    ram(m, ram_hp_player) = 0x40;
    set_boss_hp(m);
}

void set_boss_hp(Machine& m) { ram(m, ram_hp_boss) = 0x40; }   // sub_90C8_set_boss_hp

// sub_8F0B (sub_0x000F1B): the sprite colors while they flash (ram_00B2:
// white every 4th frame; ram_00AD: Sypha's invincibility), then one HUD
// item, by the frame: health, time, score, the subweapon and hearts.
void hud_frame(Machine& m) {
    auto normal = [&] { update_sprite_colors(m); };
    if (ram(m, ram_00B2_counter) != 0) {
        uint8_t left = --ram(m, ram_00B2_counter);
        if (left != 0 && (left & 0x03) == 0) {   // bra_8F1F: white
            update_sprite_colors(m);
            uint8_t x = ram(m, ram_index_ppu_buffer);
            for (int at : {0x19, 0x15, 0x11, 0x0D}) buffer(m, x - at) = 0x20;
        } else {
            normal();
        }
    } else if (ram(m, ram_00AD_timer) != 0) {
        bool done = false;
        if (ram(m, ram_frm_cnt) & 0x01) done = --ram(m, ram_00AD_timer) == 0;
        if (done || (ram(m, ram_00AD_timer) & 0x01)) normal();
        else sypha_invincibility_colors(m);
    }
    switch (ram(m, ram_frm_cnt) & 0x03) {
        case 0: return print_hp(m);
        case 1: return print_timer(m);
        case 2: return print_score(m);
        default:
            display_subweapon(m);
            return print_hearts(m);
    }
}

// --- Entry points ------------------------------------------------------------------------------

}  // namespace game
