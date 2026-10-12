// Name entry and the password (bank_82.asm): main script 0A (entering a
// name, then optionally a password: loc_0x006F75) and 0B (showing the
// password on game over: loc_0x0075B2).
//
// A password is a 4 x 4 grid with 9 marks (whip, rosary, heart and blank,
// ram_0790), encoding the stage, quest, partner and a check value bound to
// the name's hash (sub_B64A makes one, sub_B656 checks one; ram_078B
// collects what's wrong with it).
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/rewrite.h"
#include "game/title_screens.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t base, uint8_t x) { return m.ram[uint16_t(base + x)]; }

void close_buffer(Machine& m) { write_byte_to_buffer(m, 0xFF); }   // sub_0x03ED22_close_buffer

void brightness_start(Machine& m) {   // sub_B066
    ram(m, ram_00B4_t001_flag) = 0;
    ram(m, ram_00B5_brightness_timer) = 0x01;
}

// sub_B598 then a brightness step (the palette queued, then made lighter /
// darker in the buffer); true when done (and then the record cut off).
bool fade(Machine& m, bool in) {
    ram(m, ram_0015_t001_copy_index_ppu_buffer) = ram(m, ram_index_ppu_buffer);
    write_ppu_data(m, con_98E4_1E_bg_spr_pal);
    write_ppu_data(m, con_98E4_3F00_0000);
    brightness_step(m, in);
    return ram(m, ram_00B4_t001_flag) == 0xFF;
}

void cut_palette(Machine& m) {
    uint8_t x = ram(m, ram_0015_t001_copy_index_ppu_buffer);
    ram(m, uint16_t(ram_ppu_buffer + x)) = 0;
    ram(m, ram_index_ppu_buffer) = x;
}

void clear_objects(Machine& m, uint8_t from) {   // sub_B625 / sub_B627
    for (uint8_t x = from; x < 0x17; x++)
        for (uint16_t f : {ram_obj_anim_id, ram_obj_pos_Y_lo, ram_obj_pos_X_lo, ram_obj_spr_A, ram_obj_flags, ram_obj_type, ram_obj_facing,
                           ram_obj_id})
            obj(m, f, x) = 0;
}

void clear_0780(Machine& m) {   // sub_B675_clear_0780_078F
    for (uint8_t x = 0; x < 0x10; x++) ram(m, uint16_t(ram_0780 + x)) = 0;
}

void chr_banks(Machine& m) {   // sub_B1C7
    for (uint8_t x = 0; x < 0x08; x++) ram(m, uint16_t(ram_chr_banks + x)) = m.read(uint16_t(lbl::tbl_B1D4_chr_banks + x));
}

// --- The name -----------------------------------------------------------------------------------

// sub_B2A0: a record at the name's cursor (tbl_B2B5 y: the entry line or
// the password screen's).
void name_record(Machine& m, uint8_t y) {
    write_byte_to_buffer(m, 0x01);
    write_byte_to_buffer(m, uint8_t(ram(m, ram_0784) + m.read(uint16_t(lbl::tbl_B2B5_ppu_address + y))));
    write_byte_to_buffer(m, m.read(uint16_t(lbl::tbl_B2B5_ppu_address + y + 1)));
}

void draw_name(Machine& m, uint8_t y) {   // sub_B28D
    name_record(m, y);
    for (uint8_t k = 0; k < 0x08; k++) write_byte_to_buffer(m, ram(m, uint16_t(ram_name + k)));
    close_buffer(m);
}

void draw_letter(Machine& m, uint8_t letter) {   // sub_B27E
    name_record(m, 0x00);
    write_byte_to_buffer(m, letter);
    close_buffer(m);
}

// sub_B12B_get_buttons: the grid's buttons: pressed, or (x 0) repeating
// while held 14 frames.
void get_buttons(Machine& m, uint8_t x) {
    uint8_t a;
    if (x >= 0x01) {
        a = ram(m, ram_btn_press);
    } else {
        bool repeat = false;
        uint8_t y = 0;
        if (ram(m, ram_btn_hold) & con_btns_Dpad) {
            y = uint8_t(ram(m, ram_07B0) + 1);
            if (y >= 0x0E) {
                y = 0;
                repeat = true;
            }
        }
        ram(m, ram_07B0) = y;
        a = repeat ? ram(m, ram_btn_hold) : ram(m, ram_btn_press);
    }
    ram(m, ram_0010_t015_buttons) = a;
}

// sub_B0CC: the cursor (ram_0780 across, ram_0781 down) moved in grid x
// (tbl_B127 / tbl_B129 its size), wrapping.
void move_cursor(Machine& m, uint8_t x) {
    get_buttons(m, x);
    uint8_t b = ram(m, ram_0000_t06E_buttons) = ram(m, ram_0010_t015_buttons);
    if (b & con_btns_Dpad) play_sound(m, con_sfx_heart_count);
    uint8_t w = m.read(uint16_t(lbl::tbl_B127 + x)), h = m.read(uint16_t(lbl::tbl_B129 + x));
    if (b & 0x01) {   // right
        uint8_t v = uint8_t(ram(m, ram_0780) + 1);
        ram(m, ram_0780) = v >= w ? 0 : v;
    }
    if (b & 0x02) {   // left
        uint8_t v = uint8_t(ram(m, ram_0780) - 1);
        ram(m, ram_0780) = (v & 0x80) ? uint8_t(w - 1) : v;
    }
    if (b & 0x04) {   // down
        uint8_t v = uint8_t(ram(m, ram_0781) + 1);
        ram(m, ram_0781) = v >= h ? 0 : v;
    }
    if (b & 0x08) {   // up
        uint8_t v = uint8_t(ram(m, ram_0781) - 1);
        ram(m, ram_0781) = (v & 0x80) ? uint8_t(h - 1) : v;
    }
    ram(m, ram_0000_t06E_buttons) = uint8_t(b >> 4);
}

// sub_B082: on the bottom line (the wide END / move keys, tbl_B275 FC):
// to their main column.
void bottom_line(Machine& m) {
    if (ram(m, ram_0781) < 0x03) return;
    uint8_t b = ram(m, ram_0010_t015_buttons);
    if (b & con_btns_UP) {
        uint8_t y = ram(m, ram_0780);
        if (m.read(uint16_t(lbl::tbl_B275_4th_line_name + y)) == 0xFC) ram(m, ram_0780) = y == 0x03 ? 0x02 : y == 0x04 ? 0x05 : 0x08;
    }
    if (b & con_btns_LR) {
        uint8_t y = ram(m, ram_0780);
        if (m.read(uint16_t(lbl::tbl_B275_4th_line_name + y)) == 0xFC)
            ram(m, ram_0780) = uint8_t(m.read(uint16_t(lbl::tbl_B0C6 + (b & con_btns_LR))) + y);
    }
}

// sub_B1AC: sprite y (tbl_B1C3 / tbl_B1C5) of object x at $00 / $01.
void place(Machine& m, uint8_t x, uint8_t y) {
    obj(m, ram_obj_pos_Y_lo, x) = ram(m, ram_0000_t080_pos_Y_lo);
    obj(m, ram_obj_pos_X_lo, x) = ram(m, ram_0001_t032_pos_X_lo);
    obj(m, ram_obj_type, x) = m.read(uint16_t(lbl::tbl_B1C3 + y));
    obj(m, ram_obj_spr_A, x) = m.read(uint16_t(lbl::tbl_B1C5 + y));
}

void grid_cursor(Machine& m) {   // sub_B17A: the letter grid's blinking cursor (object 0)
    ram(m, ram_0000_t080_pos_Y_lo) = uint8_t(uint8_t(ram(m, ram_0781) << 4) + 0x88);   // sub_B190
    ram(m, ram_0001_t032_pos_X_lo) = uint8_t(uint8_t(ram(m, ram_0780) << 4) + 0x3C);
    place(m, 0x00, 0x00);
    obj(m, ram_obj_anim_timer, 0)++;
    obj(m, ram_obj_anim_id, 0) = (obj(m, ram_obj_anim_timer, 0) & 0x08) ? 0xF8 : 0xFA;
}

void name_cursor(Machine& m) {   // loc_B14E: the name's cursor (object 1)
    if (!(ram(m, ram_frm_cnt) & 0x10)) {
        obj(m, ram_obj_anim_id, 1) = 0;
        return;
    }
    ram(m, ram_0000_t080_pos_Y_lo) = uint8_t(ram(m, ram_0785) + 0x47);
    ram(m, ram_0001_t032_pos_X_lo) = uint8_t(uint8_t(ram(m, ram_0784) << 3) + 0x60);
    place(m, 0x01, 0x01);
    obj(m, ram_obj_anim_id, 1) = 0xF6;
}

void name_back(Machine& m) {   // sub_B23A
    uint8_t y = uint8_t(ram(m, ram_0784) - 1);
    ram(m, ram_0784) = (y & 0x80) ? 0x07 : y;
}

void name_on(Machine& m) {
    uint8_t y = uint8_t(ram(m, ram_0784) + 1);
    ram(m, ram_0784) = y >= 0x08 ? 0 : y;
}

// sub_B1DC: A types the letter under the cursor (or the grid's arrows /
// END); B erases.
void type(Machine& m) {
    if (!(ram(m, ram_btn_press) & con_btns_AB)) return;
    if (!(ram(m, ram_btn_press) & con_btn_A)) {   // bra_B22F
        name_back(m);
        ram(m, uint16_t(ram_name + ram(m, ram_0784))) = 0;
        return draw_letter(m, 0x00);
    }
    ram(m, ram_0000_t081) = ram(m, ram_0781);
    uint8_t row = 0;
    for (uint8_t k = ram(m, ram_0781); k != 0; k--) row = uint8_t(row + m.read(lbl::tbl_B127));
    ram(m, ram_0000_t081) = 0;
    uint8_t letter = m.read(uint16_t(lbl::tbl_B25A_3_lines_name + uint8_t(row + ram(m, ram_0780))));
    if (letter == 0xFF) {   // END
        ram(m, ram_002D_flag) = 0x01;
        return;
    }
    if (letter == 0xFE) return name_on(m);
    if (letter == 0xFD) return name_back(m);
    if (letter == 0xFC) return;
    ram(m, uint16_t(ram_name + ram(m, ram_0784))) = letter;
    draw_letter(m, letter);
    play_sound(m, con_sfx_pick_up_heart);
    name_on(m);
}

void name_frame(Machine& m) {   // sub_B06E
    move_cursor(m, 0x00);   // sub_B07A
    bottom_line(m);
    bottom_line(m);   // (twice: sub_B07A runs on into it)
    grid_cursor(m);
    type(m);
    name_cursor(m);
}

// --- The password -------------------------------------------------------------------------------

// ASL x3 / ADC: g * 9, plus the carry the shifts leave (bit 5).
uint8_t times9(uint8_t g) { return uint8_t(uint8_t(g << 3) + g + ((g & 0x20) ? 1 : 0)); }

// sub_B7E2: a mark's code (bits 4-5 the row, 0-1 the column) as a cell.
uint8_t cell_of(Machine& m, uint8_t code) {
    ram(m, ram_0007_t00E) = uint8_t((code & 0x30) >> 2);
    return uint8_t((code & 0x03) | ram(m, ram_0007_t00E));
}

uint8_t name_hash(Machine& m) {   // sub_B6CD_get_name_hash
    ram(m, ram_0000_t0A6_hash) = 0;
    for (uint8_t x = 0; x < 0x08; x++)
        ram(m, ram_0000_t0A6_hash) =
            uint8_t(uint8_t(ram(m, uint16_t(ram_name + x)) + m.read(uint16_t(lbl::tbl_B6E6_hash + x))) + ram(m, ram_0000_t0A6_hash));
    return ram(m, ram_0000_t0A6_hash) & 0x07;
}

// sub_B72A: the check value of the data byte ram_0788 with key $04.
uint8_t check_value(Machine& m) {
    uint8_t data = ram(m, ram_0788);
    ram(m, ram_0002_t032) = data & 0xF0;
    ram(m, ram_0003_t012) = uint8_t(data << 4);
    ram(m, ram_0001_t038) = uint8_t(ram(m, ram_0003_t012) + ram(m, ram_0002_t032));
    ram(m, ram_0000_t08C) = ram(m, ram_0004_t015) ^ ram(m, ram_0002_t032);
    uint8_t a = uint8_t((ram(m, ram_0004_t015) ^ ram(m, ram_0003_t012)) + ram(m, ram_0000_t08C));
    return uint8_t(((a >> 4) | ram(m, ram_0001_t038)) + ram(m, ram_002E));
}

void wrong(Machine& m, uint8_t bits) { ram(m, ram_078B) |= bits; }   // loc_B7D8

// sub_B6EE: the data byte (name hash, stage, a random bit, partner, quest)
// and its check value.
void encode(Machine& m) {
    ram(m, ram_0000_t0A7) = ram(m, ram_078A);
    uint8_t stage = ram(m, ram_002E);
    if (stage >= 0x11) stage = 0x11;   // (unused)
    ram(m, ram_002E) = stage;
    auto rol = [&](bool in) {
        uint8_t v = ram(m, ram_0000_t0A7);
        bool out = v & 0x80;
        ram(m, ram_0000_t0A7) = uint8_t((v << 1) | (in ? 1 : 0));
        return out;
    };
    rol(stage & 0x01);
    bool c = rol(ram(m, ram_frm_cnt) & 0x01);
    c = rol(c);
    rol(c);
    uint8_t partner = ram(m, ram_partner);
    if (partner & 0x80) partner = 0;
    ram(m, ram_0788) = uint8_t(uint8_t((partner | ram(m, ram_0000_t0A7)) << 1) | ram(m, ram_quest));
    ram(m, ram_0004_t015) = (ram(m, ram_frm_cnt) & 0x01) ? 0xA0 : 0x50;
    ram(m, ram_0789) = check_value(m);
}

// loc_B8C4: the two bytes spread over the 9 marks (2 bits each), the
// marks' grid from the stage's set (tbl_B937 / tbl_B6B3).
void spread(Machine& m) {
    ram(m, ram_0000_t074_lo) = ram(m, ram_0788);
    ram(m, ram_0001_t057_hi) = ram(m, ram_0789);
    for (int x = 8; x >= 0; x--) ram(m, uint16_t(ram_0008_t06C_password + x)) = 0;
    for (uint8_t x = 0; x < 0x08; x++) {
        uint8_t& p = ram(m, uint16_t(ram_0008_t06C_password + x));
        bool c = ram(m, ram_0000_t074_lo) & 0x01;
        ram(m, ram_0000_t074_lo) >>= 1;
        p = uint8_t((p << 1) | (c ? 1 : 0));
        c = ram(m, ram_0001_t057_hi) & 0x01;
        ram(m, ram_0001_t057_hi) >>= 1;
        p = uint8_t((p << 1) | (c ? 1 : 0));
    }
    uint8_t set = m.read(uint16_t(lbl::tbl_B937 + (ram(m, ram_002E) >> 1)));
    int x = 2;
    for (; x >= 0; x--) {
        ram(m, ram_0000_t075) = uint8_t((set & 0x0C) >> 2);
        if (uint8_t((set & 0x30) | ram(m, ram_0000_t075)) == m.read(uint16_t(lbl::tbl_B7DF + x))) break;
    }
    ram(m, ram_078F) = uint8_t(x);
    uint8_t y = times9(uint8_t(x));
    for (uint8_t k = 0; k < 0x09; k++, y++) {
        uint8_t v = m.read(uint16_t(lbl::tbl_B6B3 + y));
        ram(m, ram_0001_t022) = v & 0x30;
        ram(m, uint16_t(ram_07A1 + k)) = uint8_t(((v & 0x03) << 2) | ram(m, ram_0001_t022) | ram(m, uint16_t(ram_0008_t06C_password + k)));
    }
    ram(m, ram_pal_buffer) = set;
}

void make_password(Machine& m) {   // sub_B64A
    ram(m, ram_078A) = name_hash(m);
    encode(m);
    spread(m);
}

// sub_B79A: one (and only one) of the stage marks entered: the stage.
void find_stage(Machine& m) {
    ram(m, ram_0000_t0A5) = 0x02;
    ram(m, ram_0001_t03C_counter) = 0;
    do {
        uint8_t y = cell_of(m, m.read(uint16_t(lbl::tbl_B7DF + ram(m, ram_0000_t0A5))));
        if (ram(m, uint16_t(ram_0790 + y)) & 0x03) {
            ram(m, ram_078F) = ram(m, ram_0000_t0A5);
            ram(m, ram_0001_t03C_counter)++;
            uint8_t mark = ram(m, uint16_t(ram_0790 + y));
            uint8_t x = 0;
            while (x != 0x09 && m.read(uint16_t(lbl::tbl_B937 + x)) != mark) x++;
            ram(m, ram_002E) = uint8_t(x << 1);
        }
    } while (!(--ram(m, ram_0000_t0A5) & 0x80));
    if (ram(m, ram_0001_t03C_counter) != 0x01) wrong(m, 0x01);
}

// sub_B7F0: no marks outside the stage's set's cells.
void marks_in_place(Machine& m) {
    ram(m, ram_0000_t0A8) = times9(ram(m, ram_078F));
    for (int8_t c = 0x0F; c >= 0; c--) {
        ram(m, ram_0001_t018) = uint8_t(c);
        if (!(ram(m, uint16_t(ram_0790 + c)) & 0x03)) continue;
        ram(m, ram_0002_t028) = ram(m, ram_0000_t0A8);
        ram(m, ram_0003_t00B) = 0x09;
        bool found = false;
        do {
            if (cell_of(m, m.read(uint16_t(lbl::tbl_B6B2 + ram(m, ram_0002_t028)))) == uint8_t(c)) {
                found = true;
                break;
            }
            ram(m, ram_0002_t028)++;
        } while (--ram(m, ram_0003_t00B) != 0);
        if (!found) return wrong(m, 0x02);
    }
    ram(m, ram_0001_t018) = 0xFF;
}

void read_marks(Machine& m) {   // sub_B68F: the set's 9 cells' marks, in order
    ram(m, ram_0000_t0A4) = times9(ram(m, ram_078F));
    for (uint8_t x = 0; x < 0x09; x++, ram(m, ram_0000_t0A4)++) {
        uint8_t y = cell_of(m, m.read(uint16_t(lbl::tbl_B6B2 + ram(m, ram_0000_t0A4))));
        ram(m, uint16_t(ram_pal_buffer + x)) = ram(m, uint16_t(ram_0790 + y));
    }
}

void gather(Machine& m) {   // sub_B82C: the two bytes back from the marks
    for (uint8_t x = 0; x < 0x08; x++) ram(m, uint16_t(ram_0008_t06B_array + x)) = ram(m, uint16_t(ram_07A1 + x));
    ram(m, ram_0000_t0E5) = 0;
    ram(m, ram_0001_t046) = 0;
    for (uint8_t x = 0; x < 0x08; x++) {
        uint8_t& v = ram(m, uint16_t(ram_0008_t06B_array + x));
        bool c = v & 0x01;
        v >>= 1;
        ram(m, ram_0001_t046) = uint8_t((ram(m, ram_0001_t046) >> 1) | (c ? 0x80 : 0));
        c = v & 0x01;
        v >>= 1;
        ram(m, ram_0000_t0E5) = uint8_t((ram(m, ram_0000_t0E5) >> 1) | (c ? 0x80 : 0));
    }
    ram(m, ram_0789) = ram(m, ram_0001_t046);
    ram(m, ram_0788) = ram(m, ram_0000_t0E5);
    ram(m, ram_002E) |= (ram(m, ram_0788) & 0x10) >> 4;
}

void special_stage(Machine& m) {   // sub_B87F
    if (ram(m, ram_0788) & 0x01) return;
    uint8_t stage = ram(m, ram_002E);
    if (stage >= 0x12) return wrong(m, 0x08);   // (unused)
    if (stage >= 0x10) return;
    ram(m, ram_0000_t0A9) = ram(m, ram_0788) & 0x06;
    if (ram(m, ram_0000_t0A9) == 0) return;
    uint8_t y = uint8_t(((stage & 0x08) >> 3) | ram(m, ram_0000_t0A9));   // (unused) the partner met there
    uint8_t x = stage & 0x07;
    if (m.read(uint16_t(lbl::tbl_B8B6 - 2 + y)) & m.read(uint16_t(lbl::tbl_B8BC + x))) return;
    wrong(m, 0x08);
}

void apply(Machine& m) {   // sub_B756: quest, partner, stage half; the name's hash
    uint8_t data = ram(m, ram_0788);
    ram(m, ram_quest) = data & 0x01;
    uint8_t p = (data >> 1) & 0x03;
    ram(m, ram_partner) = p ? p : 0xFF;
    if (data & 0x10) ram(m, ram_002E) |= 0x01;
    ram(m, ram_078A) = uint8_t(data >> 5);
    if (ram(m, ram_078A) != ram(m, ram_0010_t014)) return wrong(m, 0x10);
    if (ram(m, ram_002E) == 0x02 || ram(m, ram_002E) == 0x04) ram(m, ram_002F_flag) = 0x01;   // (unused)
}

void check_password(Machine& m) {   // sub_B656
    ram(m, ram_0010_t014) = name_hash(m);
    find_stage(m);
    marks_in_place(m);
    read_marks(m);
    gather(m);
    prg_bankswitch(m, 0x80);   // sub_E593
    const bool special = special_name(m, false);
    prg_bankswitch(m, 0x82);
    if (!special) special_stage(m);
    apply(m);
    ram(m, ram_0004_t015) = (ram(m, ram_0788) & 0x08) ? 0xA0 : 0x50;   // loc_B865
    if (check_value(m) != ram(m, ram_0789)) wrong(m, 0x04);
}

// --- The password grid's drawing ------------------------------------------------------------------

// sub_B4A0: a block of tiles (tbl_B437 from y: rows, columns, tiles) at $00 / $01.
void tile_block(Machine& m, uint8_t y) {
    ram(m, ram_0003_t001_rows) = m.read(uint16_t(lbl::tbl_B437_tiles + y++));
    ram(m, ram_0004_t003_columns) = m.read(uint16_t(lbl::tbl_B437_tiles + y++));
    do {
        write_byte_to_buffer(m, 0x01);
        write_byte_to_buffer(m, ram(m, ram_0000_t083_ppu_lo));
        write_byte_to_buffer(m, ram(m, ram_0001_t033_ppu_hi));
        ram(m, ram_0005_t001_tiles_counter) = ram(m, ram_0004_t003_columns);
        do write_byte_to_buffer(m, m.read(uint16_t(lbl::tbl_B437_tiles + y++)));
        while (--ram(m, ram_0005_t001_tiles_counter) != 0);
        close_buffer(m);
        unsigned at = unsigned(ram(m, ram_0000_t083_ppu_lo) | ram(m, ram_0001_t033_ppu_hi) << 8) + 0x20;
        ram(m, ram_0000_t083_ppu_lo) = uint8_t(at);
        ram(m, ram_0001_t033_ppu_hi) = uint8_t(at >> 8);
    } while (--ram(m, ram_0003_t001_rows) != 0);
}

void at_cell(Machine& m, uint8_t row, uint8_t col) {   // sub_B4EB_calculate_ppu_address
    uint8_t k = uint8_t(row << 1);
    ram(m, ram_0000_t083_ppu_lo) = m.read(uint16_t(lbl::tbl_B500_ppu_base + k));
    ram(m, ram_0001_t033_ppu_hi) = m.read(uint16_t(lbl::tbl_B500_ppu_base + k + 1));
    ram(m, ram_0000_t083_ppu_lo) = uint8_t(ram(m, ram_0000_t083_ppu_lo) + m.read(uint16_t(lbl::tbl_B508_ppu_offset + col)));
}

void at_mark(Machine& m, uint8_t k) {   // sub_B4DF_calculate_ppu_address
    ram(m, ram_0000_t083_ppu_lo) = uint8_t(uint8_t(k << 2) + 0x08);
    ram(m, ram_0001_t033_ppu_hi) = 0x21;
}

void grid_frame(Machine& m) {   // sub_B471: the grid's frame moved to the cursor
    at_cell(m, ram(m, ram_0783), ram(m, ram_0782));
    tile_block(m, 0x2F);
    at_cell(m, ram(m, ram_0781), ram(m, ram_0780));
    tile_block(m, 0x24);
}

void mark_frame(Machine& m) {   // sub_B48D: the chosen mark's frame
    at_mark(m, ram(m, ram_0787));
    tile_block(m, 0x12);
    at_mark(m, ram(m, ram_0786));
    tile_block(m, 0x00);
}

void mark_sprite(Machine& m, uint8_t x, uint8_t k) {   // sub_B414
    obj(m, ram_obj_anim_id, x) = m.read(uint16_t(lbl::tbl_B427 + k));
    obj(m, ram_obj_type, x) = m.read(uint16_t(lbl::tbl_B42B + k));
    obj(m, ram_obj_spr_A, x) = m.read(uint16_t(lbl::tbl_B42F + k));
}

void mark_choices(Machine& m) {   // sub_B3FB: the three marks to choose from
    for (uint8_t x = 0x02, k = 0x01; x < 0x05; x++, k++) {
        mark_sprite(m, x, k);
        obj(m, ram_obj_pos_X_lo, x) = m.read(uint16_t(lbl::tbl_B433_pos_X_lo + k));
        obj(m, ram_obj_pos_Y_lo, x) = 0x50;
    }
}

// sub_B533: B picks the next mark; A puts it in the cell (blank: none).
void place_mark(Machine& m) {
    if (ram(m, ram_btn_press) & con_btn_B) {
        play_sound(m, con_sfx_heart_count);
        ram(m, ram_078D) = 0x01;
        ram(m, ram_0787) = ram(m, ram_0786);
        ram(m, ram_0786) = (ram(m, ram_0786) + 1) & 0x03;
    }
    if (!(ram(m, ram_btn_press) & con_btn_A)) return;
    play_sound(m, con_sfx_pick_up_heart);
    uint8_t cell = uint8_t(uint8_t(ram(m, ram_0781) << 2) + ram(m, ram_0780));
    uint8_t code = uint8_t((ram(m, ram_0781) << 2) | ram(m, ram_0780));
    uint8_t x = uint8_t(code + 0x05);
    ram(m, ram_0000_t0A3) = uint8_t((code << 2) | ram(m, ram_0786));
    ram(m, uint16_t(ram_0790 + cell)) = (ram(m, ram_0000_t0A3) & 0x03) ? ram(m, ram_0000_t0A3) : 0x00;
    obj(m, ram_obj_pos_X_lo, x) = ram(m, ram_plr_pos_X_lo);
    obj(m, ram_obj_pos_Y_lo, x) = ram(m, ram_plr_pos_Y_lo);
    mark_sprite(m, x, ram(m, ram_0786));
}

void grid_input(Machine& m) {   // sub_B3DB
    place_mark(m);
    mark_choices(m);
    if (ram(m, ram_btn_press) & con_btns_Dpad) {
        ram(m, ram_0783) = ram(m, ram_0781);
        ram(m, ram_0782) = ram(m, ram_0780);
        ram(m, ram_078C) = 0x01;
    }
    move_cursor(m, 0x01);   // loc_B0CA
}

void grid_hand(Machine& m) {   // sub_B50C: the hand (object 0) at the cell
    ram(m, ram_0000_t0A2) = uint8_t(ram(m, ram_0781) << 3);
    obj(m, ram_obj_pos_Y_lo, 0) = uint8_t(uint8_t(uint8_t(ram(m, ram_0000_t0A2) << 1) + ram(m, ram_0000_t0A2)) + 0x7A);
    ram(m, ram_0001_t073) = uint8_t(ram(m, ram_0780) << 3);
    obj(m, ram_obj_pos_X_lo, 0) = uint8_t(uint8_t(uint8_t(ram(m, ram_0001_t073) << 1) + ram(m, ram_0001_t073)) + 0x5D);
}

void grid_redraw(Machine& m) {   // sub_B3B9: a frame each, alternately
    if (ram(m, ram_frm_cnt) & 0x01) {
        if (ram(m, ram_078C) == 0) return;
        grid_frame(m);
        ram(m, ram_078C) = 0;
        return;
    }
    if (ram(m, ram_078D) == 0) return;
    mark_frame(m);
    ram(m, ram_078D) = 0;
}

void show_marks(Machine& m) {   // loc_B940_arrange_password_symbols
    ram(m, ram_0000_t076_psw_buffer_index) = 0;
    uint8_t x = 0x05;
    do {
        uint8_t mark = ram(m, uint16_t(ram_psw_buffer + ram(m, ram_0000_t076_psw_buffer_index)));
        obj(m, ram_obj_anim_id, x) = m.read(uint16_t(lbl::tbl_B982 + (mark & 0x03)));
        obj(m, ram_obj_type, x) = m.read(uint16_t(lbl::tbl_B97E + (mark & 0x03)));
        uint8_t k = uint8_t((mark & 0x3C) >> 1);
        obj(m, ram_obj_pos_Y_lo, x) = m.read(uint16_t(lbl::tbl_B986_password_position + k));
        obj(m, ram_obj_pos_X_lo, x) = m.read(uint16_t(lbl::tbl_B986_password_position + k + 1));
        obj(m, ram_obj_spr_A, x) = 0;
        x++;
    } while (++ram(m, ram_0000_t076_psw_buffer_index) < 0x09);
}

void blink_text(Machine& m, uint8_t id) {   // sub_B3AB
    ram(m, ram_0000_t082) = id;
    write_ppu_data(m, uint8_t(((ram(m, ram_screen_timer_lo) & 0x10) << 3) | ram(m, ram_0000_t082)));
}

void password_screen_draw(Machine& m) {   // the grid's screen (step 06)
    clear_nametables(m);
    draw_screen(m, 0x98, con_EC77_password);
}

}  // namespace

void enter_your_name(Machine& m) {   // loc_0x006F75_enter_your_name_handler
    uint8_t& step = ram(m, ram_0019_subscript);
    switch (step & 0x7F) {
    case 0x00:
        if (!(step & 0x80)) {
            ram(m, ram_disable_rendering_timer) = 0x03;
            step = 0x80;
        }
        clear_nametables(m);
        ram(m, ram_for_5105) = 0x44;
        m.write(0x5105, 0x44);
        play_sound(m, con_music_epiraph);
        step = 0x01;
        return;
    case 0x01:
        clear_objects(m, 0x00);
        draw_list(m, con_EC77_enter_your_name);
        draw_name(m, 0x00);
        map_dpcm_bank(m, kBankDpcm1);
        chr_banks(m);
        brightness_start(m);
        ram(m, ram_disable_rendering_timer) = 0x03;
        step++;
        return;
    case 0x02:
        if (!fade(m, true)) return;
        cut_palette(m);
        clear_0780(m);
        step++;
        return;
    case 0x03:
        name_frame(m);
        if (!(ram(m, ram_btn_press) & con_btn_Start) && ram(m, ram_002D_flag) == 0) return;
        ram(m, ram_002D_flag) = 0;
        step++;
        return;
    case 0x04:
        if (ram(m, ram_006B_subscript) != 0) {   // on to the password
            step++;
            return brightness_start(m);
        }
        ram(m, uint16_t(ram_015B_se + 5)) = 0x07;
        brightness_start(m);
        ram(m, ram_screen_timer_lo) = 0x78;
        step++;
        return;
    case 0x05: {
        grid_cursor(m);
        obj(m, ram_obj_anim_id, 1) = 0;
        bool done;
        if (ram(m, ram_006B_subscript) != 0) {
            if (fade(m, false)) cut_palette(m);
            done = ram(m, ram_00B4_t001_flag) == 0xFF;
        } else {
            done = --ram(m, ram_screen_timer_lo) == 0;
            if (!done) {
                if (ram(m, ram_00B4_t001_flag) == 0xFF || ram(m, ram_screen_timer_lo) >= 0x30) return;
                if (fade(m, false)) cut_palette(m);
                return;
            }
        }
        if (!done) return;
        ram(m, ram_002D_flag) = 0;
        if (ram(m, ram_006B_subscript) != 0) {
            step = 0x06;
            return;
        }
        ram(m, ram_partner) = con_player_off;
        return prepare_script(m, con_0018_prayer);
    }
    case 0x06:   // the password grid
        password_screen_draw(m);
        clear_0780(m);
        draw_name(m, 0x02);
        ram(m, ram_disable_rendering_timer) = 0x02;
        clear_objects(m, 0x00);
        brightness_start(m);
        step++;
        return chr_banks(m);
    case 0x07:
        if (ram(m, ram_00B4_t001_flag) == 0xFF) {
            step++;
            mark_frame(m);
            return grid_frame(m);
        }
        if (fade(m, true)) cut_palette(m);
        return;
    case 0x08:
        grid_input(m);
        grid_hand(m);
        grid_redraw(m);
        if (!(ram(m, ram_btn_press) & con_btns_SS) && ram(m, ram_002D_flag) == 0) return;
        if (ram(m, ram_btn_press) & con_btn_Select) {   // back to the name
            brightness_start(m);
            step = 0x0B;
            return;
        }
        check_password(m);
        clear_objects(m, 0x05);
        if (ram(m, ram_078B) != 0) {
            play_sound(m, con_sfx_wrong_psw);
            step = 0x09;
            write_ppu_data(m, con_98E4_23);
            ram(m, ram_screen_timer_lo) = 0x78;
            return;
        }
        ram(m, ram_screen_timer_lo) = 0x78;
        ram(m, uint16_t(ram_015B_se + 5)) = 0x07;
        step = 0x0A;
        return brightness_start(m);
    case 0x09:   // "not complete, try again"
        blink_text(m, con_98E4_not_complete_try_again);
        if (--ram(m, ram_screen_timer_lo) != 0) return;
        brightness_start(m);
        step = 0x0C;
        ram(m, ram_index_ppu_buffer) = 0;
        for (uint8_t y = 0; y < 0x10; y++) ram(m, uint16_t(ram_0790 + y)) = 0;   // loc_B682_clear_0790_079F
        return;
    case 0x0A:   // accepted: on to the game
        if (ram(m, ram_00B4_t001_flag) != 0xFF) fade(m, false);
        if (--ram(m, ram_screen_timer_lo) != 0) return;
        return prepare_script(m, con_0018_0E);
    case 0x0B:
        if (fade(m, false)) step = 0x01;
        return;
    case 0x0C:
        if (fade(m, false)) step = 0x06;
        return;
    default:
        return;
    }
}

void show_password(Machine& m) {   // loc_0x0075B2: main script 0B
    uint8_t& step = ram(m, ram_0019_subscript);
    switch (step) {
    case 0x00:
        ram(m, ram_for_5105) = 0x44;
        m.write(0x5105, 0x44);
        password_screen_draw(m);
        map_dpcm_bank(m, kBankDpcm1);
        play_sound(m, con_music_epiraph);
        step++;
        chr_banks(m);
        clear_objects(m, 0x00);
        clear_0780(m);
        make_password(m);
        draw_name(m, 0x02);
        show_marks(m);
        brightness_start(m);
        ram(m, ram_disable_rendering_timer) = 0x03;
        return mark_choices(m);
    case 0x01:
        if (ram(m, ram_00B4_t001_flag) == 0xFF) {
            if (!(ram(m, ram_btn_press) & con_btn_Start)) return;
            brightness_start(m);
            step++;
            return;
        }
        if (fade(m, true)) cut_palette(m);
        return;
    default:   // 02
        if (ram(m, ram_00B4_t001_flag) == 0xFF) return prepare_script(m, con_0018_title_screen);
        fade(m, false);
        return;
    }
}

}  // namespace game
