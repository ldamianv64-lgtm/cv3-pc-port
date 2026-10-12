// The opening and the prayer screen (bank_82.asm): the title's intro
// (sub_0x0067D3: the castle in the storm, the story text scrolling up, the
// title) and main script 09 (loc_0x00661C: Trevor praying before the
// game starts).
//
// The intro runs a step a frame (ram_07EC, tbl_A7E3) and its objects (the
// clouds 01 and the lightning 02). Its pictures (the castle, the logo, the
// text's letters) are bank $84's routines (tbl_A7B1), still the original's.
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/title_screens.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t base, uint8_t x) { return m.ram[uint16_t(base + x)]; }
uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

void put(Machine& m, uint8_t& x, uint8_t v) {
    ram(m, uint16_t(ram_ppu_buffer + x)) = v;
    x++;
}

void next(Machine& m) { ram(m, ram_07EC)++; }   // loc_A89B

// --- Bank $84's title pictures (tbl_A7B1) ----------------------------------------------------

// ofs_055_00 (B6CA): picture x (tbl_B7DD: a nametable's runs, at most
// $3F bytes a frame; ram_07EF-07F3 where it stopped). C: all drawn.
bool draw_picture(Machine& m, uint8_t x) {
    uint16_t data = word(m, uint16_t(lbl::tbl_B7DD_static_screen_data + x));
    ram(m, ram_0000_t016_data) = uint8_t(data);
    ram(m, ram_0000_t016_data + 1) = uint8_t(data >> 8);
    uint8_t y = 0;
    ram(m, ram_0006_t014) = 0;
    if ((ram(m, ram_07EF) | ram(m, ram_07F0)) == 0) {
        ram(m, ram_0002_t026_ppu_lo) = m.read(data);
        ram(m, ram_0003_t011_ppu_hi) = m.read(uint16_t(data + 1));
        y = 0x02;
        ram(m, ram_0010_t019_flag) = 0;
    } else {   // where it stopped
        ram(m, ram_0002_t026_ppu_lo) = ram(m, ram_07F1);
        ram(m, ram_0003_t011_ppu_hi) = ram(m, ram_07F2);
        ram(m, ram_0000_t016_data) = ram(m, ram_07EF);
        ram(m, ram_0000_t016_data + 1) = ram(m, ram_07F0);
        ram(m, ram_0010_t019_flag) = 0x01;
    }
    data = word(m, ram_0000_t016_data);
    uint8_t i = ram(m, ram_index_ppu_buffer);
    put(m, i, 0x0A);
    put(m, i, ram(m, ram_0002_t026_ppu_lo));
    put(m, i, ram(m, ram_0003_t011_ppu_hi));
    ram(m, ram_0017_t01A_buffer_index) = i;
    i++;   // (the count, filled in at the end)
    auto copy = [&](uint8_t v) {   // sub_B7D6
        ram(m, uint16_t(ram_ppu_buffer + i)) = v;
        ram(m, ram_0006_t014)++;
        i++;
    };
    auto finish = [&]() {   // sub_B7CC
        ram(m, ram_index_ppu_buffer) = i;
        ram(m, uint16_t(ram_ppu_buffer + ram(m, ram_0017_t01A_buffer_index))) = ram(m, ram_0006_t014);
    };
    auto stop = [&]() {   // bra_B7A5: where it stopped kept
        finish();
        unsigned at = ram(m, ram_0002_t026_ppu_lo) + ram(m, ram_0006_t014);
        ram(m, ram_07F1) = uint8_t(at);
        ram(m, ram_07F2) = uint8_t(ram(m, ram_0003_t011_ppu_hi) + (at >> 8));
        unsigned p = y + ram(m, ram_0000_t016_data);
        ram(m, ram_07EF) = uint8_t(p);
        ram(m, ram_07F0) = uint8_t(ram(m, ram_0000_t016_data + 1) + (p >> 8));
        return false;
    };
    // X + count - $3F (TXA / CLC / ADC / SBC #$3E): 0 or a borrow: it fits.
    auto fits = [&](uint8_t count, uint8_t& excess) {
        unsigned sum = i + count;
        unsigned r = (sum & 0xFF) - 0x3E - ((sum > 0xFF) ? 0 : 1);
        excess = uint8_t(r);
        return excess == 0 || (r & 0x100);
    };
    uint8_t a = ram(m, ram_0010_t019_flag) ? ram(m, ram_07F3) : m.read(uint16_t(data + y));
    for (;;) {
        if (a == 0xFF) {
            finish();
            return true;
        }
        uint8_t excess;
        if (a & 0x80) {   // a run of different bytes
            uint8_t count = ram(m, ram_0008_t051_loop_counter) = a & 0x7F;
            if (fits(count, excess)) {
                do copy(m.read(uint16_t(data + ++y)));
                while (--ram(m, ram_0008_t051_loop_counter) != 0);
                y++;
                a = m.read(uint16_t(data + y));
                continue;
            }
            ram(m, ram_07F3) = excess;
            ram(m, ram_0008_t051_loop_counter) = uint8_t(count - excess);
            ram(m, ram_07F3) |= 0x80;
            if (ram(m, ram_0008_t051_loop_counter) != 0) {
                do copy(m.read(uint16_t(data + ++y)));
                while (--ram(m, ram_0008_t051_loop_counter) != 0);
            }
            return stop();
        }
        uint8_t count = ram(m, ram_0008_t052_loop_counter) = a;   // a byte repeated
        if (fits(count, excess)) {
            uint8_t v = m.read(uint16_t(data + ++y));
            do copy(v);
            while (--ram(m, ram_0008_t052_loop_counter) != 0);
            y++;
            a = m.read(uint16_t(data + y));
            continue;
        }
        ram(m, ram_07F3) = excess;
        ram(m, ram_0008_t052_loop_counter) = uint8_t(count - excess);
        if (ram(m, ram_0008_t052_loop_counter) != 0) {
            uint8_t v = m.read(uint16_t(data + ++y));
            do copy(v);
            while (--ram(m, ram_0008_t052_loop_counter) != 0);
            y--;
        }
        return stop();
    }
}

// The row's nametable (the other one than shown).
uint8_t row_page(Machine& m) { return (ram(m, ram_for_2000) & 0x02) ? 0x20 : 0x28; }

// ofs_055_02 (B7E1): picture row ram_07EF of picture x (tbl_B8BB: 8
// blocks of 4 x 4 tiles at tbl_B8B9), and every 4th row its attributes.
void draw_row(Machine& m, uint8_t x) {
    uint16_t blocks = word(m, uint16_t(lbl::tbl_B8BB_indexes + x));
    ram(m, ram_0000_t015_data) = uint8_t(blocks);
    ram(m, ram_0000_t015_data + 1) = uint8_t(blocks >> 8);
    uint8_t row = ram(m, ram_07EF);
    ram(m, ram_0005_t017_data_index) = uint8_t((row & 0xFC) << 1);
    uint8_t i = ram(m, ram_index_ppu_buffer);
    put(m, i, 0x01);
    ram(m, ram_0003_t01F) = row_page(m);
    unsigned at = unsigned(row) << 5;
    ram(m, ram_0002_t04C) = uint8_t(at >> 8);
    put(m, i, uint8_t(at));
    put(m, i, ram(m, ram_0002_t04C) | ram(m, ram_0003_t01F));
    ram(m, ram_0008_t053_loop_counter) = 0x08;
    do {
        uint8_t k = ram(m, ram_0005_t017_data_index);
        unsigned b = unsigned(m.read(uint16_t(blocks + k))) << 4;
        ram(m, ram_000F_t014) = k;
        unsigned tiles = b + word(m, lbl::tbl_B8B9);
        ram(m, ram_0006_t000_ppu_data) = uint8_t(tiles);
        ram(m, ram_0006_t000_ppu_data + 1) = uint8_t(tiles >> 8);
        uint8_t y = uint8_t((row & 0x03) << 2);
        ram(m, ram_0004_t02D_loop_counter) = 0x04;
        do put(m, i, m.read(uint16_t(uint16_t(tiles) + y++)));
        while (--ram(m, ram_0004_t02D_loop_counter) != 0);
        ram(m, ram_0005_t017_data_index)++;
    } while (--ram(m, ram_0008_t053_loop_counter) != 0);
    put(m, i, 0xFF);
    if ((row & 0x03) == 0) {   // sub_B87E: the attributes
        put(m, i, 0x0A);
        ram(m, ram_0005_t018_data_index) = uint8_t((row & 0x1C) << 1);
        put(m, i, ram(m, ram_0005_t018_data_index) | 0xC0);
        put(m, i, ram(m, ram_0003_t01F) | 0x03);
        put(m, i, 0x08);
        ram(m, ram_0008_t054_loop_counter) = 0x08;
        do {
            uint8_t b = m.read(uint16_t(blocks + ram(m, ram_0005_t018_data_index)));
            put(m, i, m.read(uint16_t(lbl::tbl_BD9A + b)));
            ram(m, ram_0005_t018_data_index)++;
        } while (--ram(m, ram_0008_t054_loop_counter) != 0);
    }
    ram(m, ram_index_ppu_buffer) = i;
}

// ofs_055_0E (B8C5): the story's text x (tbl_B98B), line ram_07EF (even
// rows: the marks above, odd rows: the letters). C: the end.
bool draw_text(Machine& m, uint8_t x) {
    uint16_t text = word(m, uint16_t(lbl::tbl_B98B_intro_text + x));
    if ((ram(m, ram_07F1) | ram(m, ram_07F2)) != 0) text = uint16_t(ram(m, ram_07F1) | ram(m, ram_07F2) << 8);
    ram(m, ram_0000_t014_data) = uint8_t(text);
    ram(m, ram_0000_t014_data + 1) = uint8_t(text >> 8);
    uint8_t first = m.read(text);
    if (first == 0x81) return true;
    ram(m, ram_0008_t042_ppu_offset_lo) = first;
    uint8_t row = ram(m, ram_07EF);
    ram(m, ram_0005_tFFC_useless) = uint8_t((row & 0xFC) << 1);
    uint8_t i = ram(m, ram_index_ppu_buffer);
    put(m, i, 0x01);
    ram(m, ram_0003_t00A_ppu_hi_offset) = row_page(m);
    unsigned at = (unsigned(row) << 5) + first;
    ram(m, ram_0009_t006_ppu_lo) = uint8_t(at);
    ram(m, ram_0002_t027_ppu_hi) = uint8_t(at >> 8);
    put(m, i, ram(m, ram_0009_t006_ppu_lo));
    put(m, i, ram(m, ram_0002_t027_ppu_hi) | ram(m, ram_0003_t00A_ppu_hi_offset));
    uint8_t y = 0x01;
    bool letters = row & 0x01;
    for (;;) {
        uint8_t c = m.read(uint16_t(text + y));
        if (c == 0x80) break;
        ram(m, ram_000A_t02B) = c;
        y++;
        uint8_t mark = m.read(uint16_t(text + y));
        if (mark == 0x10 || mark == 0xC0) {   // (unused) a mark after it
            y++;
            ram(m, ram_000B_t016) = mark;
            put(m, i, letters ? ram(m, ram_000A_t02B) : ram(m, ram_000B_t016));
            continue;
        }
        put(m, i, letters ? ram(m, ram_000A_t02B) : 0x00);
    }
    put(m, i, 0xFF);
    ram(m, ram_index_ppu_buffer) = i;
    if (letters) {
        unsigned p = uint8_t(y + 1) + ram(m, ram_0000_t014_data);
        ram(m, ram_07F1) = uint8_t(p);
        ram(m, ram_07F2) = uint8_t(ram(m, ram_0000_t014_data + 1) + (p >> 8));
    }
    return false;
}

// sub_BA22: a band's height (tbl_BA65 entry y minus the scroll, 3 at
// least; past the screen: off, ram_078F + $08 set).
uint8_t band_height(Machine& m, uint8_t y) {
    ram(m, ram_0002_t043_lo) = m.read(uint16_t(lbl::tbl_BA65 + y));
    ram(m, ram_0003_t01B_hi) = m.read(uint16_t(lbl::tbl_BA65 + y + 1));
    unsigned d = unsigned(ram(m, ram_0002_t043_lo) | ram(m, ram_0003_t01B_hi) << 8) -
                 unsigned(ram(m, ram_0000_t11A_lo) | ram(m, ram_0001_t052_hi) << 8);
    ram(m, ram_0000_t11A_lo) = uint8_t(d);
    auto off = [&]() {
        if (ram(m, ram_0008_t04E) == 0) ram(m, ram_0791) = 0x80;
        ram(m, uint16_t(ram_078F + ram(m, ram_0008_t04E))) = 0x01;
        return uint8_t(0x01);
    };
    uint8_t a;
    if (uint8_t(d >> 8) != 0) {
        a = off();
    } else {
        unsigned sum = ram(m, ram_0000_t11A_lo) + ram(m, ram_000A_t037);
        ram(m, ram_000A_t037) = uint8_t(sum);
        a = sum > 0xFF ? off() : ram(m, ram_0000_t11A_lo);
    }
    if (a >= 0xF0) a = off();
    if (a < 0x03) a = 0x03;
    ram(m, ram_0000_t11A_lo) = ram(m, ram_0002_t043_lo);
    ram(m, ram_0001_t052_hi) = ram(m, ram_0003_t01B_hi);
    return a;
}

// ofs_055_04 (B99A): the story's two splits for the scroll (ram_0787:0788)
// past the bands (tbl_BA65, ram_0786 the next).
void story_splits(Machine& m) {
    ram(m, ram_000A_t037) = 0x18;
    ram(m, ram_0791) = 0x80;
    unsigned s = unsigned(ram(m, ram_0787) << 8 | ram(m, ram_0788)) + 0x18;
    ram(m, ram_0001_t051_lo) = uint8_t(s);
    ram(m, ram_0000_t119_hi) = uint8_t(s >> 8);
    uint8_t y = uint8_t((ram(m, ram_0786) + 1) << 1);
    if (word(m, uint16_t(lbl::tbl_BA65 + y)) <= uint16_t(s)) ram(m, ram_0786)++;
    ram(m, ram_078C) = 0x08;
    ram(m, ram_0000_t11A_lo) = uint8_t(s);
    ram(m, ram_0001_t052_hi) = uint8_t(s >> 8);
    y = uint8_t((ram(m, ram_0786) + 1) << 1);
    ram(m, ram_0008_t04E) = 0;
    ram(m, ram_078F) = 0;
    ram(m, ram_078D) = band_height(m, y);
    y = uint8_t((ram(m, ram_0786) + 2) << 1);
    ram(m, ram_0008_t04E) = 0x01;
    ram(m, ram_0790) = 0;
    ram(m, ram_078E_scroll_X) = band_height(m, y);
    ram(m, ram_0041_scanline) = ram(m, ram_078C);
    ram(m, ram_0042_scanline) = uint8_t(ram(m, ram_078D) + ram(m, ram_0041_scanline));
    ram(m, ram_for_5204) = ram(m, ram_0791);
}

// ofs_055_08 (BA7C): a blank row of the castle's nametable a frame. C:
// the 10 rows done.
bool blank_row(Machine& m) {
    uint8_t v = ram(m, ram_07EE);
    bool c = v & 0x01;   // LSR, then ROR x3
    uint8_t a = uint8_t(v >> 1);
    for (int k = 0; k < 3; k++) {
        bool out = a & 0x01;
        a = uint8_t((c ? 0x80 : 0) | (a >> 1));
        c = out;
    }
    uint8_t i = ram(m, ram_index_ppu_buffer);
    put(m, i, 0x01);
    put(m, i, a);
    put(m, i, (v & 0x08) ? 0x25 : 0x24);
    for (int k = 0; k < 0x20; k++) put(m, i, 0x00);
    put(m, i, 0xFF);
    ram(m, ram_index_ppu_buffer) = i;
    return ++ram(m, ram_07EE) >= 0x0A;
}

void storm_start(Machine& m) {   // ofs_055_0A (BABC)
    for (uint8_t y = 0x13; y != 0; y--) ram(m, uint16_t(ram_0794 + y)) = 0;
    ram(m, ram_for_5204) = 0x80;
    ram(m, ram_0041_scanline) = 0x08;
    ram(m, ram_0042_scanline) = 0x0E;
    ram(m, ram_078A) = 0;
    ram(m, ram_078B) = 0x01;
}

// ofs_055_0C (BADD): the clouds' bands sped up (tbl_BB08), each up to $FF
// ($08 counts those there).
void storm_step(Machine& m) {
    ram(m, ram_0008_t058_counter) = 0;
    uint8_t x = 0;
    for (; x < 0x09; x++) {
        uint8_t k = uint8_t(x << 1);
        unsigned fr = m.read(uint16_t(lbl::tbl_BB08 + k)) + ram(m, uint16_t(ram_079E + x));
        ram(m, uint16_t(ram_079E + x)) = uint8_t(fr);
        unsigned v = m.read(uint16_t(lbl::tbl_BB08 + k + 1)) + ram(m, uint16_t(ram_0794 + x)) + (fr >> 8);
        uint8_t a = uint8_t(v);
        if (v > 0xFF) {
            a = 0xFF;
            ram(m, ram_0008_t058_counter)++;
        }
        ram(m, uint16_t(ram_0794 + x)) = a;
    }
    ram(m, uint16_t(ram_0794 + x)) = 0;
}

// sub_A7A2: tbl_A7B1 entry k in bank $84 (there and back, as loc_0x03E63F).
template <class F>
auto in_84(Machine& m, uint8_t k, F f) {
    ram(m, ram_0000_t025_jmp) = m.read(uint16_t(lbl::tbl_A7B1 + k));
    ram(m, ram_0000_t025_jmp + 1) = m.read(uint16_t(lbl::tbl_A7B1 + k + 1));
    ram(m, ram_000E_t008_prg_bank_id) = 0x84;
    uint8_t back = m.read(0x8000);
    prg_bankswitch(m, 0x84);
    auto r = f();
    prg_bankswitch(m, back);
    return r;
}

bool picture(Machine& m, uint8_t x) { return in_84(m, 0x00, [&] { return draw_picture(m, x); }); }        // sub_A780
void text_row(Machine& m, uint8_t x) { in_84(m, 0x02, [&] { draw_row(m, x); return 0; }); }            // sub_A784
void sprites(Machine& m) { in_84(m, 0x04, [&] { story_splits(m); return 0; }); }                        // sub_A788
void vertical_mapping(Machine& m) { in_84(m, 0x06, [&] { ram(m, ram_for_5105) = 0x44; return 0; }); }   // sub_A78C
bool castle(Machine& m) { return in_84(m, 0x08, [&] { return blank_row(m); }); }                          // sub_A790
void castle_done(Machine& m) { in_84(m, 0x0A, [&] { storm_start(m); return 0; }); }                      // sub_A794
void storm(Machine& m) { in_84(m, 0x0C, [&] { storm_step(m); return 0; }); }                             // sub_A798
void print_text(Machine& m, uint8_t x) { in_84(m, 0x0E, [&] { return draw_text(m, x); }); }            // sub_A79C_print_intro_text

void horizontal_mapping(Machine& m) { ram(m, ram_for_5105) = 0x50; }   // sub_AE88

// sub_AE8D: the 16-bit timer (ram_07EE:07ED) on. False at 0.
bool counting(Machine& m) {
    if ((ram(m, ram_07ED) | ram(m, ram_07EE)) == 0) return false;
    if (--ram(m, ram_07ED) != 0xFF) return true;
    return --ram(m, ram_07EE) != 0;   // (never)
}

void set_timer(Machine& m, uint8_t lo) {
    ram(m, ram_07ED) = lo;
    ram(m, ram_07EE) = 0;
}

// sub_AC7C: palette set x (tbl_ACD3) queued: colour 0, then 3 per palette.
void palette(Machine& m, uint8_t x) {
    uint16_t list = word(m, uint16_t(lbl::tbl_ACD3_palette + x));
    ram(m, ram_0000_t01E_data) = uint8_t(list);
    ram(m, ram_0000_t01E_data + 1) = uint8_t(list >> 8);
    uint8_t y = 0;
    uint8_t i = ram(m, ram_index_ppu_buffer);
    for (;;) {
        put(m, i, 0x01);
        put(m, i, m.read(uint16_t(list + y++)));
        put(m, i, m.read(uint16_t(list + y++)));
        for (;;) {
            put(m, i, 0x0F);
            ram(m, ram_0002_t023) = 0x03;
            do put(m, i, m.read(uint16_t(list + y++)));
            while (--ram(m, ram_0002_t023) != 0);
            uint8_t v = m.read(uint16_t(list + y));
            if (v == 0xFE) {
                put(m, i, 0xFF);
                ram(m, ram_index_ppu_buffer) = i;
                return write_ppu_data(m, con_98E4_3F00_0000);
            }
            if (v == 0xFF) {   // (unused) another record
                put(m, i, v);
                y++;
                break;
            }
        }
    }
}

// sub_AEA2: background palette set x (tbl_AF00) faded in to brightness
// ram_07EF (each colour's brightness at most that).
void fade_palette(Machine& m, uint8_t x) {
    ram(m, ram_0004_t01D) = uint8_t(ram(m, ram_07EF) << 4);
    uint16_t list = word(m, uint16_t(lbl::tbl_AF00_background_palette + x));
    ram(m, ram_0000_t01E_data) = uint8_t(list);
    ram(m, ram_0000_t01E_data + 1) = uint8_t(list >> 8);
    uint8_t i = ram(m, ram_index_ppu_buffer);
    uint8_t y = 0;
    put(m, i, 0x01);
    put(m, i, m.read(uint16_t(list + y++)));
    put(m, i, m.read(uint16_t(list + y++)));
    do {
        put(m, i, 0x0F);
        ram(m, ram_0002_t011) = 0x03;
        do {
            uint8_t c = 0x0F;
            uint8_t bright = ram(m, ram_0004_t01D);
            if (bright != 0) {
                uint8_t v = m.read(uint16_t(list + y));
                ram(m, ram_0003_t014) = v & 0x0F;
                uint8_t level = v & 0xF0;
                c = uint8_t((level < bright ? level : bright) | ram(m, ram_0003_t014));
            }
            put(m, i, c);
            y++;
        } while (--ram(m, ram_0002_t011) != 0);
    } while (m.read(uint16_t(list + y)) != 0xFF);
    put(m, i, 0xFF);
    ram(m, ram_index_ppu_buffer) = i;
    write_ppu_data(m, con_98E4_3F00_0000);
}

// sub_AE6F: the screen scrolling up (ram_0781.ram_0780 a frame), skipping
// the attribute rows.
void scroll_up(Machine& m) {
    unsigned fr = ram(m, ram_0780) + ram(m, ram_0782);
    ram(m, ram_0782) = uint8_t(fr);
    unsigned y = ram(m, ram_0781) + ram(m, ram_scroll_Y) + (fr >> 8);
    uint8_t a = uint8_t(y);
    if (a >= 0xF0) a = uint8_t(a + 0x10);
    ram(m, ram_scroll_Y) = a;
}

// sub_AF22: the same, across both nametables, counting the distance in
// ram_0787:0788.
void scroll_story(Machine& m) {
    ram(m, ram_0000_t07F_flag) = 0;
    unsigned fr = ram(m, ram_0780) + ram(m, ram_0782);
    ram(m, ram_0782) = uint8_t(fr);
    if (fr > 0xFF) ram(m, ram_0000_t07F_flag) = 0x01;
    uint8_t a = uint8_t(ram(m, ram_0781) + ram(m, ram_scroll_Y) + (fr >> 8));
    if (a >= 0xF0) {
        ram(m, ram_scroll_Y) = uint8_t(a + 0x10);
        ram(m, ram_for_2000) ^= 0x02;
        return;
    }
    ram(m, ram_scroll_Y) = a;
    unsigned d = ram(m, ram_0781) + ram(m, ram_0788) + (ram(m, ram_0000_t07F_flag) ? 1 : 0);
    ram(m, ram_0788) = uint8_t(d);
    ram(m, ram_0787) = uint8_t(ram(m, ram_0787) + (d >> 8));
}

// sub_ABCB / sub_ABD5 / sub_ABDB: the story's rows (tbl_AC53: runs of
// tiles, or blanks when clearing) written as they scroll into view.
void story_rows(Machine& m, uint8_t page, bool tiles) {
    ram(m, ram_0008_t044_ppu_hi) = page;
    ram(m, ram_0017_t004_flag) = tiles ? 0x01 : 0x00;
    ram(m, ram_0000_t122) = ram(m, ram_0783);
    uint8_t row = ram(m, ram_scroll_Y) & 0xF8;
    ram(m, ram_0783) = row;
    if (row == ram(m, ram_0000_t122)) return;
    uint8_t y = ram(m, ram_0784);
    if (ram(m, ram_0785) == 0) {
        uint8_t n = m.read(uint16_t(lbl::tbl_AC53 + y));
        if (n == 0xFE) return;
        ram(m, ram_0785) = n;
    }
    uint8_t i = ram(m, ram_index_ppu_buffer);
    put(m, i, 0x01);
    unsigned at = unsigned(row) << 2;
    ram(m, ram_0001_t031) = uint8_t(at >> 8);
    put(m, i, uint8_t(at));
    put(m, i, ram(m, ram_0001_t031) | ram(m, ram_0008_t044_ppu_hi));
    for (;;) {
        uint8_t n = m.read(uint16_t(lbl::tbl_AC53 + ++y));
        if (n == 0xFF) {
            put(m, i, n);
            ram(m, ram_index_ppu_buffer) = i;
            if (--ram(m, ram_0785) == 0) ram(m, ram_0784) = uint8_t(y + 1);
            return;
        }
        ram(m, ram_0000_t07D) = n;
        y++;
        uint8_t tile = ram(m, ram_0017_t004_flag) ? m.read(uint16_t(lbl::tbl_AC53 + y)) : 0x00;
        do put(m, i, tile);
        while (--ram(m, ram_0000_t07D) != 0);
    }
}

// --- The intro's objects (sub_AD34) ------------------------------------------------------------

void clear_obj(Machine& m, uint8_t x) {
    obj(m, ram_obj_id, x) = 0;
    obj(m, ram_obj_anim_id, x) = 0;
    obj(m, ram_obj_type, x) = 0;
}

// 01: a cloud drifting up (bigger near the castle in step 08).
void cloud(Machine& m, uint8_t x) {
    bool borrow = obj(m, ram_obj_pos_Y_lo, x) < 0x04;
    obj(m, ram_obj_pos_Y_lo, x) = uint8_t(obj(m, ram_obj_pos_Y_lo, x) - 0x04);
    if (borrow && (obj(m, ram_obj_flags, x) & con_obj_flag_01)) obj(m, ram_obj_flags, x) = con_obj_flag_40;
    uint8_t step = ram(m, ram_07EC);
    if (step == 0x1F) {   // off the top: gone
        ram(m, ram_0016_t00E_flag)++;
        uint8_t py = obj(m, ram_obj_pos_Y_lo, x);
        if (py < 0x04 || py >= 0xFC) clear_obj(m, x);
        return;
    }
    obj(m, ram_obj_type, x) = con_obj_type_14;
    uint8_t py = obj(m, ram_obj_pos_Y_lo, x);
    bool big = step == 0x08 && !(obj(m, ram_obj_pos_X_lo, x) & 0x80) && py >= 0x08 && py < 0x68;
    obj(m, ram_obj_anim_id, x) = big ? 0x12 : 0x10;
}

void lightning_next(Machine& m, uint8_t x) {   // sub_ADC9
    uint8_t k = uint8_t(ram(m, ram_07F0) << 1);
    obj(m, ram_05D8_obj, x) = m.read(uint16_t(lbl::tbl_ADD8 + k + 1));
    ram(m, ram_07F0)++;
}

// 02: the lightning (tbl_ADD8 steps: a bolt at a place, a flash palette,
// dark again, or the end).
void lightning(Machine& m, uint8_t x) {
    ram(m, ram_0010_t006_flag) = 0;
    if (obj(m, ram_05D8_obj, x) != 0) {
        obj(m, ram_05D8_obj, x)--;
        return;
    }
    uint8_t a = m.read(uint16_t(lbl::tbl_ADD8 + uint8_t(ram(m, ram_07F0) << 1)));
    if (a == 0) {
        ram(m, ram_0012_t00F_save_X) = x;
        palette(m, 0x08);
        obj(m, ram_obj_flags, x) = con_obj_flag_not_visible;
        return lightning_next(m, x);
    }
    if (a == 0xFF) {
        ram(m, ram_0010_t006_flag) = 0x01;
        return clear_obj(m, x);
    }
    if (a >= 0x04) {
        lightning_next(m, x);
        ram(m, ram_0012_t00E_save_X) = x;
        return palette(m, uint8_t((a - 0x04 + 1) << 1));
    }
    lightning_next(m, x);
    uint8_t k = uint8_t(a - 1);
    obj(m, ram_obj_pos_X_lo, x) = m.read(uint16_t(lbl::tbl_ADFF_pos_X_lo + k));
    uint8_t py = obj(m, ram_obj_pos_Y_lo, x) = m.read(uint16_t(lbl::tbl_AE02_pos_Y_lo + k));
    obj(m, ram_obj_flags, x) = py & con_obj_flag_40;
    play_sound(m, con_sfx_thunder);
}

void intro_objects(Machine& m) {   // sub_AD34
    for (uint8_t x = 0; x != 0x12; x++) {
        uint8_t id = obj(m, ram_obj_id, x);
        if (id == 0) continue;
        uint16_t at = word(m, uint16_t(lbl::tbl_AD50 + uint8_t(id << 1)));
        ram(m, ram_0000_t027_jmp) = uint8_t(at);
        ram(m, ram_0000_t027_jmp + 1) = uint8_t(at >> 8);
        if (id == 0x01) cloud(m, x);
        else if (id == 0x02) lightning(m, x);
    }
}

void clouds(Machine& m) {   // sub_AB73: 16 clouds down the sides
    for (uint8_t x = 0; x != 0x10; x++) {
        obj(m, ram_obj_id, x) = 0x01;
        obj(m, ram_obj_type, x) = con_obj_type_14;
        obj(m, ram_obj_anim_id, x) = 0x10;
        uint8_t k = uint8_t(x << 1);
        obj(m, ram_obj_pos_Y_lo, x) = m.read(uint16_t(lbl::tbl_ABAB + k));
        obj(m, ram_obj_flags, x) = m.read(uint16_t(lbl::tbl_ABAB + k + 1)) | con_obj_flag_not_visible;
        obj(m, ram_obj_pos_X_lo, x) = x >= 0x08 ? 0xF0 : 0x10;
    }
}

void reset_story(Machine& m) {   // loc_AA83
    ram(m, ram_07EF) = 0;
    ram(m, ram_07F0) = 0;
    ram(m, ram_07F1) = 0;
    ram(m, ram_07F2) = 0;
    next(m);
}

void scroll_restart(Machine& m) {   // sub_AA7A
    ram(m, ram_0783) = 0;
    ram(m, ram_scroll_Y) = 0x01;
    reset_story(m);
}

// loc_AA16 / loc_AA9F: a row of the story's text, every other frame.
void story_line(Machine& m, uint8_t x, bool by_count) {
    if (!(ram(m, ram_07F0) & 0x01)) {
        text_row(m, x);
        ram(m, ram_07F0)++;
        return;
    }
    print_text(m, x);
    ram(m, ram_07EF)++;
    bool end = by_count ? ram(m, ram_07EF) == 0x20 : ram(m, ram_scroll_Y) == 0;
    if (end) {
        ram(m, ram_0783) = 0;
        ram(m, ram_scroll_Y) = 0x01;
        return reset_story(m);
    }
    ram(m, ram_07F0)++;
}

// loc_AAD1: a new row scrolled in (by 4 lines): its text.
void story_scroll(Machine& m, uint8_t x) {
    ram(m, ram_0000_t0E4) = ram(m, ram_0783);
    uint8_t row = ram(m, ram_scroll_Y) & 0xFC;
    ram(m, ram_0783) = row;
    if (row == ram(m, ram_0000_t0E4)) return;
    story_line(m, x, false);
}

void intro_step(Machine& m) {
    switch (ram(m, ram_07EC)) {
    case 0x00:   // the castle's screen, the clouds, the prelude
        map_dpcm_bank(m, kBankDpcm2);
        for (int x = 0x24; x >= 0; x--) ram(m, uint16_t(ram_0780 + x)) = 0;
        set_irq(m, con_irq_1E, 0x08);
        ram(m, ram_0791) = 0x80;
        ram(m, ram_0793) = 0x01;
        ram(m, ram_chr_bank_5124_5128) = con__chr_bank + 0x7F;
        ram(m, ram_chr_bank______5129) = con__chr_bank + 0x7F;
        ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x7F;
        ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x7F;
        ram(m, ram_chr_bank_5120) = con__chr_bank + 0x00;
        ram(m, ram_chr_bank_5121) = con__chr_bank + 0x01;
        chr_sprite_banks(m);
        clouds(m);
        clear_nametables(m);
        horizontal_mapping(m);
        draw_screen(m, 0x98, con_EC77_1E);
        palette(m, 0x00);
        ram(m, ram_for_5105) = 0x55;
        ram(m, ram_for_2000) |= 0x02;
        ram(m, ram_0780) = 0;
        ram(m, ram_0781) = 0x02;
        set_timer(m, 0x80);
        ram(m, ram_0783) = 0;
        ram(m, ram_0784) = 0;
        ram(m, ram_0785) = 0;
        play_sound(m, con_music_prelude);
        return next(m);
    case 0x01:
        if (counting(m)) return intro_objects(m);
        set_timer(m, 0x80);
        return next(m);
    case 0x02:   // the story scrolling up
        if (!counting(m)) return next(m);
        story_rows(m, 0x28, true);
        intro_objects(m);
        return scroll_up(m);
    case 0x03:
        story_rows(m, 0x28, true);
        intro_objects(m);
        scroll_up(m);
        if (ram(m, ram_scroll_Y) == 0) next(m);
        return;
    case 0x04:
        horizontal_mapping(m);
        ram(m, ram_07EF) = 0x03;
        return next(m);
    case 0x05:
        intro_objects(m);
        scroll_story(m);
        if (ram(m, ram_scroll_Y) == 0) next(m);
        return;
    case 0x06:
        intro_objects(m);
        vertical_mapping(m);
        ram(m, ram_07EE) = 0;
        return next(m);
    case 0x07:   // the castle drawn
        intro_objects(m);
        if (!castle(m)) return;
        castle_done(m);
        ram(m, ram_next_irq_handler) = con_irq_21;
        ram(m, ram_078F) = 0x01;
        set_timer(m, 0x80);
        return next(m);
    case 0x08:   // the storm
        intro_objects(m);
        ram(m, ram_0008_tFFE_useless) = 0;
        storm(m);
        if (ram(m, ram_0008_t058_counter) < 0x09) return fade_in(m);
        horizontal_mapping(m);
        ram(m, ram_next_irq_handler) = con_irq_1E;
        ram(m, ram_for_5204) = 0x80;
        ram(m, ram_078F) = 0x01;
        ram(m, ram_07EC)++;
        return next(m);
    case 0x09:
        return fade_in(m);
    case 0x0A:
        intro_objects(m);
        return reset_all(m);
    case 0x0B:   // the credits' logo
        intro_objects(m);
        if (picture(m, 0x02)) reset_all(m);
        return;
    case 0x0C:   // the title
        intro_objects(m);
        if (picture(m, 0x00)) reset_all(m);
        return;
    case 0x0D: {   // the lightning
        intro_objects(m);
        ram(m, ram_for_2000) |= 0x02;
        const uint8_t x = 0x10;
        obj(m, ram_obj_id, x) = 0x02;
        obj(m, ram_obj_flags, x) = con_obj_flag_not_visible;
        ram(m, ram_07EF) = 0;
        ram(m, ram_07F0) = 0;
        ram(m, ram_chr_bank_5123) = con__chr_bank + 0x7B;
        chr_sprite_banks(m);
        obj(m, ram_obj_type, x) = con_obj_type_0C;
        obj(m, ram_obj_anim_id, x) = 0xDA;
        ram(m, ram_0786) = 0;
        ram(m, ram_0793) = 0;
        ram(m, ram_0787) = 0;
        ram(m, ram_0788) = 0;
        return next(m);
    }
    case 0x0E:
        intro_objects(m);
        if (ram(m, ram_0010_t006_flag) != 0) next(m);
        return;
    case 0x0F:   // the background faded in
        intro_objects(m);
        ram(m, ram_for_2000) &= 0xFD;
        if (counting(m)) return;
        fade_palette(m, 0x02);
        set_timer(m, 0x08);
        if (++ram(m, ram_07EF) != 0x04) return;
        ram(m, ram_0780) = 0x48;
        ram(m, ram_0781) = 0;
        return next(m);
    case 0x10:
        return scroll_restart(m);
    case 0x11:
        intro_objects(m);
        return story_line(m, 0x06, true);
    case 0x12:
        intro_objects(m);
        scroll_story(m);
        if (ram(m, ram_scroll_Y) == 0) next(m);
        return;
    case 0x13:
        scroll_restart(m);
        [[fallthrough]];
    case 0x14: {
        intro_objects(m);
        scroll_story(m);
        ram(m, ram_0000_t0E3) = ram(m, ram_0783);
        if (ram(m, ram_scroll_Y) == 0) {
            ram(m, ram_0783) = 0;
            ram(m, ram_scroll_Y) = 0x01;
            return reset_story(m);
        }
        uint8_t row = ram(m, ram_scroll_Y) & 0xFC;
        ram(m, ram_0783) = row;
        if (row == ram(m, ram_0000_t0E3)) return;
        return story_line(m, 0x08, true);
    }
    case 0x15:
        palette(m, 0x00);
        scroll_restart(m);
        [[fallthrough]];
    case 0x16:
        intro_objects(m);
        scroll_story(m);
        return story_scroll(m, 0x00);
    case 0x17:
        scroll_restart(m);
        [[fallthrough]];
    case 0x18:
        intro_objects(m);
        scroll_story(m);
        return story_scroll(m, 0x02);
    case 0x19:
        ram(m, ram_0783) = 0;
        ram(m, ram_scroll_Y) = 0x01;
        return next(m);
    case 0x1A:
        intro_objects(m);
        scroll_story(m);
        return story_scroll(m, 0x04);
    case 0x1B:
        ram(m, ram_for_5105) = 0x55;
        set_timer(m, 0x80);
        ram(m, ram_0784) = 0;
        ram(m, ram_0785) = 0;
        return next(m);
    case 0x1C:
        if (!counting(m)) return next(m);
        story_rows(m, 0x20, true);   // sub_AB18
        intro_objects(m);
        return scroll_story(m);
    case 0x1D:
        story_rows(m, 0x20, true);
        intro_objects(m);
        scroll_story(m);
        if (ram(m, ram_scroll_Y) != 0) return;
        ram(m, ram_0780) = 0;
        ram(m, ram_0781) = 0x02;
        ram(m, ram_0784) = 0;
        ram(m, ram_0785) = 0;
        ram(m, ram_scroll_Y)++;
        return next(m);
    case 0x1E:   // the story cleared away
        story_rows(m, 0x20, false);
        intro_objects(m);
        scroll_story(m);
        if (ram(m, ram_scroll_Y) & 0xFE) return;
        return next(m);
    case 0x1F:   // until the clouds are gone
        ram(m, ram_0016_t00E_flag) = 0;
        intro_objects(m);
        if (ram(m, ram_0016_t00E_flag) != 0) return;
        ram(m, ram_for_5105) = 0x44;
        return next(m);
    case 0x20:
        ram(m, ram_0019_subscript) = 0;
        ram(m, ram_for_2000) &= 0xF0;
        clear_nametables(m);
        return;
    default:
        return;
    }
}

}  // namespace

// sub_A945 (step 09): the castle's palette faded in a step every 8 frames.
void fade_in(Machine& m) {
    if (counting(m)) return;
    if (ram(m, ram_07EF) & 0x80) return;
    fade_palette(m, 0x00);
    set_timer(m, 0x08);
    ram(m, ram_07EF)--;
}

void reset_all(Machine& m) {   // bra_A965
    ram(m, ram_07EF) = 0;
    ram(m, ram_07F0) = 0;
    ram(m, ram_07F1) = 0;
    ram(m, ram_07F2) = 0;
    ram(m, ram_07F3) = 0;
    next(m);
}

void title_intro(Machine& m) {   // sub_0x0067D3
    uint8_t k = uint8_t(ram(m, ram_07EC) << 1);
    ram(m, ram_0000_t027_jmp) = m.read(uint16_t(lbl::tbl_A7E3 + k));
    ram(m, ram_0000_t027_jmp + 1) = m.read(uint16_t(lbl::tbl_A7E3 + k + 1));
    intro_step(m);
    if (ram(m, ram_07EC) >= 0x10) sprites(m);
}

// --- The prayer (main script 09) -----------------------------------------------------------------

namespace {

void prayer_palette(Machine& m) {   // sub_A661
    write_ppu_data(m, con_98E4_1F_bg_spr_pal);
    write_ppu_data(m, con_98E4_3F00_0000);
}

void trevor_pose(Machine& m, uint8_t k) {   // sub_A76D
    ram(m, ram_plr_anim_id) = m.read(uint16_t(lbl::tbl_A77E + k));
    ram(m, ram_plr_type) = con_obj_type_0C;
    ram(m, ram_plr_spr_A) = 0;
}

void flash(Machine& m, uint8_t k) {   // sub_A72F: a lightning flash's bolt (object 1)
    ram(m, uint16_t(ram_obj_facing + 1)) = m.read(uint16_t(lbl::tbl_A764_facing + k));
    ram(m, uint16_t(ram_obj_anim_id + 1)) = 0xDA;
    ram(m, uint16_t(ram_obj_type + 1)) = con_obj_type_0C;
    ram(m, uint16_t(ram_obj_pos_X_lo + 1)) = m.read(uint16_t(lbl::tbl_A752_pos_X_lo + k));
    ram(m, uint16_t(ram_obj_pos_Y_lo + 1)) = m.read(uint16_t(lbl::tbl_A75B_pos_Y_lo + k));
    play_sound(m, con_sfx_3E);
}

}  // namespace

void prayer(Machine& m) {   // loc_0x00661C_prayer_handler
    uint8_t& step = ram(m, ram_0019_subscript);
    if (step >= 0x02 && (ram(m, ram_btn_press) & con_btn_Start)) {   // skipped
        ram(m, ram_main_script) = con_0018_03;
        return;
    }
    switch (step) {
    case 0x00:
        ram(m, ram_disable_rendering_timer) = 0x02;
        play_sound(m, con_music_prayer);
        ram(m, ram_chr_bank_5120) = con__chr_bank + 0x00;
        ram(m, ram_chr_bank_5121) = con__chr_bank + 0x01;
        ram(m, ram_chr_bank_5122) = con__chr_bank + 0x16;
        ram(m, ram_chr_bank_5123) = con__chr_bank + 0x7B;
        ram(m, ram_chr_bank_5124_5128) = con__chr_bank + 0x44;
        ram(m, ram_chr_bank______5129) = con__chr_bank + 0x45;
        ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x47;
        ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x43;
        no_split(m);
        clear_all_objects(m);
        step++;
        return prayer_palette(m);
    case 0x01:
        draw_screen(m, 0x88, con_EC77_16);
        trevor_pose(m, 0);
        ram(m, ram_plr_facing) = 0x01;
        ram(m, ram_plr_pos_X_lo) = 0x80;
        ram(m, ram_plr_pos_Y_lo) = 0xB0;
        step++;
        ram(m, uint16_t(ram_obj_ai_subscript + 1)) = 0x08;
        return set_screen_timer(m, 0x0100);
    case 0x02:   // the lightning, 8 flashes
        if (decrease_screen_timer(m)) return;
        write_ppu_data(m, con_98E4_1D_bg_pal);
        write_ppu_data(m, con_98E4_3F00_0000);
        step++;
        flash(m, ram(m, uint16_t(ram_obj_ai_subscript + 1)));
        return set_screen_timer(m, 0x0002);
    case 0x03:
        if (decrease_screen_timer(m)) return;
        ram(m, uint16_t(ram_obj_anim_id + 1)) = 0;
        ram(m, uint16_t(ram_obj_type + 1)) = con_obj_type_00;
        prayer_palette(m);
        if (--ram(m, uint16_t(ram_obj_ai_subscript + 1)) != 0) {
            step--;
            return set_screen_timer(m, m.read(uint16_t(lbl::tbl_A6DE_screen_timer_lo + ram(m, uint16_t(ram_obj_ai_subscript + 1)))));
        }
        step++;
        return set_screen_timer(m, 0x0040);
    case 0x04:
        if (decrease_screen_timer(m)) return;
        trevor_pose(m, 1);
        step++;
        return set_screen_timer(m, 0x0040);
    case 0x05:
        if (decrease_screen_timer(m)) return;
        objects::prepare_animation(m, 0, con_obj_type_0C, 0x39);
        set_screen_timer(m, 0x0020);
        step++;
        return;
    case 0x06:
        objects::animate(m, 0);
        if (decrease_screen_timer(m)) return;
        set_screen_timer(m, 0x002C);
        step++;
        return;
    default:   // 07
        if (decrease_screen_timer(m)) return;
        ram(m, ram_main_script) = con_0018_03;
    }
}

}  // namespace game
