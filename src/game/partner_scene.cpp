// The partner scenes (bank_82.asm, gameplay state 11 with ram_07EC 3+):
// meeting Grant, Sypha or Alucard after their boss fight: the scene's
// screen drawn in, the boss turning into the partner, the dialogue, the
// take-or-leave choice, and (with a partner already) the swap.
//
// partner_scene_step (sub_0x00446E) runs the scene's step (ram_07ED, top
// bit: the "leave" answer); scene_objects (loc_0x0054C8) runs its objects:
// the player and partner (ids 1-4, each with its own list of actions picked
// by ram_07EF), the Clock Tower's falling rocks (5), the boss turning into
// the partner (6) and its debris (7).
#include "game/bank80.h"
#include "game/kernel.h"
#include "game/level_engine.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/randomizer.h"
#include "game/rewrite.h"
#include "game/stage_clear.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t base, uint8_t x) { return m.ram[uint16_t(base + x)]; }
uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

void step_on(Machine& m) { ram(m, ram_07ED)++; }

void put(Machine& m, uint8_t& x, uint8_t v) {   // sub_8A21_write_to_buffer_and_INX
    ram(m, uint16_t(ram_ppu_buffer + x)) = v;
    x++;
}

// --- The scene's screen -----------------------------------------------------------------------

// sub_8F3C: the stage's scene's block data (sub_0x03EB6D, + tbl_8F34).
void scene_blocks(Machine& m) {
    cutscene_map_pointer(m);
    unsigned lo = m.read(uint16_t(lbl::tbl_8F34_offset + ram(m, ram_blk_id_hi))) + ram(m, ram_0000_t00B_blk_data);
    ram(m, ram_0000_t00B_blk_data) = uint8_t(lo);
    ram(m, ram_0000_t00B_blk_data + 1) = uint8_t(ram(m, ram_0000_t00B_blk_data + 1) + (lo >> 8));
}

// sub_8EBD: from the nametable address ($06/$07, $80 into the screen):
// the block ($0A), its tile column ($0C) and row ($0B).
void block_of(Machine& m) {
    unsigned a = unsigned(ram(m, ram_0006_t004_ppu_lo) | ram(m, ram_0007_t00C_ppu_hi) << 8) - 0x0080;
    ram(m, ram_000C_t003) = uint8_t(a);
    ram(m, ram_000B_t001) = uint8_t(a >> 8);
    uint8_t r = ram(m, ram_000C_t003) & 0x80;
    uint8_t hi = ram(m, ram_000B_t001) & 0x03;
    for (int k = 0; k < 4; k++) {   // LSR A / ROR
        uint8_t c = hi & 0x01;
        hi >>= 1;
        r = uint8_t((c << 7) | (r >> 1));
    }
    ram(m, ram_0001_t02B) = r;
    ram(m, ram_000A_t01E) = uint8_t(((ram(m, ram_000C_t003) & 0x1F) >> 2) | r);
    ram(m, ram_000B_t001) = uint8_t((ram(m, ram_000C_t003) & 0x60) >> 3);
    ram(m, ram_000C_t003) &= 0x03;
}

// sub_8EFA_read_byte_from_blk_data: the tile at block $0A, column $0C, row $0B.
uint8_t block_tile(Machine& m) {
    scene_blocks(m);
    cutscene_map_byte(m, uint8_t(ram(m, ram_000A_t01E) + 1));
    cutscene_tile_blocks(m, ram(m, ram_blk_id_hi));
    uint8_t t = ram(m, ram_0000_t049);
    ram(m, ram_0000_t049) = uint8_t(t << 4);
    uint8_t top = t >> 4;
    unsigned lo = ram(m, ram_0002_t01D_data_pointer) + ram(m, ram_0000_t049);
    ram(m, ram_0000_t00B_blk_data) = uint8_t(lo);
    ram(m, ram_0000_t00B_blk_data + 1) = uint8_t(top + ram(m, ram_0002_t01D_data_pointer + 1) + (lo >> 8));
    ram(m, ram_0002_t01B_blk_data_index) = uint8_t(ram(m, ram_000B_t001) + ram(m, ram_000C_t003));
    cutscene_map_byte_at(m);
    return ram(m, ram_0002_t01C);
}

// sub_8E9F: $0D of the scene's tiles from $06/$07 on into the buffer.
void scene_tiles(Machine& m, uint8_t& x) {
    block_of(m);
    for (;;) {
        put(m, x, block_tile(m));
        ram(m, ram_000C_t003)++;
        if (--ram(m, ram_000D_t002) == 0) return;
        if (ram(m, ram_000C_t003) == 0x04) {
            ram(m, ram_000A_t01E)++;
            ram(m, ram_000C_t003) = 0;
        }
    }
}

// sub_93D6 / sub_93FF: the nametable attribute byte of block
// ($0B - $20) / ($02).
uint8_t attribute(Machine& m, bool from_cell) {
    if (from_cell) {
        ram(m, ram_000E_t006_save_Y) = m.cpu.y;
        uint8_t lo = ram(m, ram_0010_t003_data), hi = ram(m, ram_0010_t003_data + 1);
        scene_blocks(m);
        ram(m, ram_0010_t003_data + 1) = hi;
        ram(m, ram_0010_t003_data) = lo;
        uint8_t c = ram(m, ram_000C_t007) = uint8_t(ram(m, ram_000B_t003) - 0x20);
        ram(m, ram_000F_t002) = uint8_t((c & 0xE0) >> 2);
        ram(m, ram_0002_t01B_blk_data_index) = uint8_t((((c & 0x0F) >> 1) | ram(m, ram_000F_t002)) + 1);
    }
    cutscene_map_byte_at(m);
    ram(m, ram_0000_t079) = ram(m, ram_0002_t01C);
    cutscene_attributes(m, ram(m, ram_blk_id_hi));
    cutscene_attribute(m);
    return ram(m, ram_0016_t00A_nametable_attribute);
}

// sub_92DA: the scene's attributes for curtain step ram_07F3 (tbl_9423
// lists: runs of cells kept or cleared, by quarter).
void scene_attributes(Machine& m) {
    uint8_t step = ram(m, ram_07F3);
    ram(m, ram_0006_t008_tile) = m.read(uint16_t(lbl::tbl_9415 + step));
    uint16_t list = word(m, uint16_t(lbl::tbl_9423 + uint8_t(step << 1)));
    ram(m, ram_0010_t003_data) = uint8_t(list);
    ram(m, ram_0010_t003_data + 1) = uint8_t(list >> 8);
    ram(m, ram_000A_t019) = m.read(uint16_t(lbl::tbl_941C + step));
    uint8_t y = 0;
    uint8_t x = ram(m, ram_index_ppu_buffer);
    for (;;) {   // loc_92FD_loop: a row of attributes
        uint8_t cell = ram(m, ram_000A_t019);
        ram(m, ram_0009_t003_ppu_lo) = uint8_t((((cell & 0xE0) >> 2) | ((cell & 0x0F) >> 1)) + 0xC0);
        ram(m, ram_0008_t040_ppu_hi) = ram(m, ram_0017_t000_ppu_hi) | 0x03;
        put(m, x, 0x0A);
        put(m, x, ram(m, ram_0009_t003_ppu_lo));
        put(m, x, ram(m, ram_0008_t040_ppu_hi));
        put(m, x, ram(m, ram_0006_t008_tile));
        ram(m, ram_0015_t002_copy_index_ppu_buffer) = x;
        ram(m, ram_000B_t003) = ram(m, ram_000A_t019);
        bool upper = true;
        for (;;) {
            uint8_t v = m.read(uint16_t(list + y));
            if (v == 0xFE) {
                ram(m, ram_index_ppu_buffer) = x;
                return;
            }
            if (v == 0xFF) {
                y++;
                ram(m, ram_000A_t019) = uint8_t(ram(m, ram_000A_t019) + 0x10);
                if (!upper) break;   // bra_93C8_FF: the next row
                upper = false;   // bra_937D_FF: the lower half of the same bytes
                x = ram(m, ram_0015_t002_copy_index_ppu_buffer);
                continue;
            }
            if (upper) ram(m, ram_0012_t010) = v;
            else ram(m, ram_0012_t00D) = v;
            y++;
            uint8_t& count = upper ? ram(m, ram_0007_t016_loop_counter) : ram(m, ram_0007_t015_loop_counter);
            count = m.read(uint16_t(list + y));
            do {
                bool right = ram(m, ram_000B_t003) & 0x01;
                uint8_t mask;
                if (upper) {
                    if (right) {
                        mask = 0xF3;
                    } else {
                        m.cpu.y = y;
                        ram(m, uint16_t(ram_ppu_buffer + x)) = attribute(m, true);
                        mask = 0xFC;
                    }
                    ram(m, ram_0014_t006) = mask;
                    if (ram(m, ram_0012_t010) == 0) ram(m, uint16_t(ram_ppu_buffer + x)) &= mask;
                } else {
                    mask = right ? 0x3F : 0xCF;
                    ram(m, ram_0014_t005) = mask;
                    if (ram(m, ram_0012_t00D) == 0) ram(m, uint16_t(ram_ppu_buffer + x)) &= mask;
                }
                if (right) x++;
                ram(m, ram_000B_t003)++;
            } while (--count != 0);
            y++;
        }
    }
}

// sub_8D82 / sub_8D86: the curtain: the scene's nametable rows drawn in two
// at a time (tbl_8F50 strips at tbl_9173), its attributes after each band
// (ram_07F3 down / up the bands; ram_07F0 frames apart).
void curtain(Machine& m, bool up) {
    auto band_done = [&]() {
        scene_attributes(m);
        if (up) ram(m, ram_07F3)--;
        else ram(m, ram_07F3)++;
        ram(m, ram_07F0) = 0x07;
    };
    if (ram(m, ram_07F0) & 0x80) {
        ram(m, ram_07F0)--;
        if ((ram(m, ram_07F0) & 0x7F) == 0) band_done();
        return;
    }
    if (--ram(m, ram_07F0) == 0) return band_done();
    for (;;) {   // loc_8DB6_loop: a row
        uint8_t k = uint8_t(ram(m, ram_07F3) << 1);
        ram(m, ram_0006_t003_ppu_lo) = m.read(uint16_t(lbl::tbl_9173_ppu + k));
        ram(m, ram_0007_t010_ppu_hi) = m.read(uint16_t(lbl::tbl_9173_ppu + k + 1));
        uint16_t strip = word(m, uint16_t(lbl::tbl_8F50 + k));
        ram(m, ram_0004_t002_data) = uint8_t(strip);
        ram(m, ram_0004_t002_data + 1) = uint8_t(strip >> 8);
        unsigned row = unsigned(ram(m, ram_07F1)) << 5;
        ram(m, ram_0010_t009_ppu_hi) = uint8_t(row >> 8);
        unsigned lo = (row & 0xFF) + ram(m, ram_0006_t003_ppu_lo);
        ram(m, ram_0006_t003_ppu_lo) = uint8_t(lo);
        ram(m, ram_0008_t049_ppu_lo_final) = uint8_t(lo);
        ram(m, ram_0007_t010_ppu_hi) = uint8_t(ram(m, ram_0007_t010_ppu_hi) + ram(m, ram_0010_t009_ppu_hi) + (lo >> 8));
        ram(m, ram_0009_t00A_ppu_hi_final) = ram(m, ram_0007_t010_ppu_hi) | ram(m, ram_0017_t000_ppu_hi);
        uint8_t x = ram(m, ram_index_ppu_buffer);
        bool record = true;
        for (;;) {
            if (record) {   // loc_8DF8_loop
                put(m, x, 0x01);
                put(m, x, ram(m, ram_0008_t049_ppu_lo_final));
                put(m, x, ram(m, ram_0009_t00A_ppu_hi_final));
                record = false;
            }
            uint8_t y = ram(m, ram_07F2);
            uint8_t v = m.read(uint16_t(strip + y));
            if (v == 0xFF) {   // the row's end
                ram(m, ram_07F2) = uint8_t(y + 1);
                ram(m, ram_07F1)++;
                put(m, x, 0xFF);
                ram(m, ram_index_ppu_buffer) = x;
                if (ram(m, ram_07F1) & 0x01) break;
                return;
            }
            if (v == 0xFE) {   // the band's end
                put(m, x, 0xFF);
                ram(m, ram_index_ppu_buffer) = x;
                ram(m, ram_07F0) |= 0x80;
                ram(m, ram_07F2) = 0;
                ram(m, ram_07F1) = 0;
                return;
            }
            if (v == 0x03) {   // (unused) a skip: a new record
                y++;
                unsigned l = m.read(uint16_t(strip + y)) + ram(m, ram_0006_t003_ppu_lo);
                ram(m, ram_0006_t003_ppu_lo) = uint8_t(l);
                ram(m, ram_0008_t049_ppu_lo_final) = uint8_t(l);
                ram(m, ram_07F2) = uint8_t(y + 1);
                put(m, x, 0xFF);
                record = true;
                continue;
            }
            if (v == 0x01) {   // the scene's own tiles
                y++;
                ram(m, ram_07F2) = y;
                ram(m, ram_000D_t002) = m.read(uint16_t(strip + y));
                scene_tiles(m, x);
                y = ram(m, ram_07F2);
                uint8_t l = uint8_t(m.read(uint16_t(strip + y)) + ram(m, ram_0006_t003_ppu_lo));
                ram(m, ram_0006_t003_ppu_lo) = l;
                ram(m, ram_0008_t049_ppu_lo_final) = l;
                ram(m, ram_07F2) = uint8_t(y + 1);
                continue;
            }
            ram(m, ram_000E_t00C) = v;   // a run of one tile
            y++;
            ram(m, ram_000F_t003) = m.read(uint16_t(strip + y));
            uint8_t l = uint8_t(ram(m, ram_000F_t003) + ram(m, ram_0006_t003_ppu_lo));
            ram(m, ram_0006_t003_ppu_lo) = l;
            ram(m, ram_0008_t049_ppu_lo_final) = l;
            do put(m, x, ram(m, ram_000E_t00C));
            while (--ram(m, ram_000F_t003) != 0);
            ram(m, ram_07F2) = uint8_t(y + 1);
        }
    }
}

void flip_screen(Machine& m, bool second) {   // the page drawn into: the other one shown
    if (!second) {
        ram(m, ram_0017_t000_ppu_hi) = 0x20;
        ram(m, ram_for_2000) |= 0x01;
    } else {
        ram(m, ram_0017_t000_ppu_hi) = 0x24;
        ram(m, ram_for_2000) &= 0xFE;
    }
}

// --- Text ---------------------------------------------------------------------------------------

// Trevor joining has no lines in the game: his own (speech kTrevorSpeech + n).
constexpr uint8_t kTrevorSpeech = 0xF0;
const char* const kTrevorLines[4][3] = {
    {"I am Trevor Belmont.", "The Church sent me", "to stop Dracula."},
    {"We stand a better", "chance against him", "together."},
    {"Thank you. Let us", "end Dracula's curse", "together."},
    {"I understand. I will", "fight on alone.", "Be careful."},
};

// The scene's font: a-z $E0-, A-Z $C0-, space 0, . $DB, , $DC, ' $DA.
uint8_t letter_tile(char c) {
    if (c >= 'a' && c <= 'z') return uint8_t(0xE0 + (c - 'a'));
    if (c >= 'A' && c <= 'Z') return uint8_t(0xC0 + (c - 'A'));
    if (c == '.') return 0xDB;
    if (c == ',') return 0xDC;
    if (c == '\'') return 0xDA;
    return 0x00;
}

// sub_8944_partner_speech: speech Y (tbl_8A26), a letter a frame: line
// ram_07F2, letter ram_07F1. C: all said.
bool speech(Machine& m, uint8_t y) {
    if (y >= kTrevorSpeech) {   // (enhancement) Trevor's own lines, a letter a frame like the others
        const char* const* lines = kTrevorLines[(y - kTrevorSpeech) & 3];
        uint8_t row = ram(m, ram_07F2), col = ram(m, ram_07F1);
        if (row >= 3) return true;
        char c = lines[row][col];
        if (c == 0) {
            ram(m, ram_07F2)++;
            ram(m, ram_07F1) = 0;
            return false;
        }
        uint8_t x = ram(m, ram_index_ppu_buffer);
        unsigned a = uint8_t(uint8_t(row << 6) + col) + 0xE6;
        put(m, x, 0x01);
        put(m, x, uint8_t(a));
        put(m, x, uint8_t(0x20 + (a >> 8)));
        put(m, x, letter_tile(c));
        put(m, x, 0xFF);
        ram(m, ram_index_ppu_buffer) = x;
        ram(m, ram_07F1)++;
        return false;
    }
    uint16_t lines = word(m, uint16_t(lbl::tbl_8A26_partner_speech + y));
    ram(m, ram_0000_t021_data_pointer) = uint8_t(lines);
    ram(m, ram_0000_t021_data_pointer + 1) = uint8_t(lines >> 8);
    uint8_t k = uint8_t(ram(m, ram_07F2) << 1);
    uint8_t lo = m.read(uint16_t(lines + k));
    if (lo == 0xFF) {
        if (m.read(uint16_t(lines + uint8_t(k + 1))) == 0xFF) return true;
        lo = m.read(uint16_t(lines + k));   // (unused)
    }
    ram(m, ram_0002_t006_data) = lo;
    ram(m, ram_0002_t006_data + 1) = m.read(uint16_t(lines + uint8_t(k + 1)));
    uint16_t line = word(m, ram_0002_t006_data);
    uint8_t letter = m.read(uint16_t(line + ram(m, ram_07F1)));
    if (letter == 0xFF) {   // the line's end
        ram(m, ram_07F2)++;
        ram(m, ram_07F1) = 0;
        return false;
    }
    ram(m, ram_0004_t011) = letter;
    uint8_t x = ram(m, ram_index_ppu_buffer);
    put(m, x, 0x01);
    unsigned a = uint8_t(uint8_t(ram(m, ram_07F2) << 6) + ram(m, ram_07F1)) + 0xE6;
    ram(m, ram_0000_t077_ppu_lo) = uint8_t(a);
    ram(m, ram_0001_t029_ppu_hi) = uint8_t(0x20 + (a >> 8));
    put(m, x, ram(m, ram_0000_t077_ppu_lo));
    put(m, x, ram(m, ram_0001_t029_ppu_hi));
    bool marked = letter >= 0x40 && letter < 0xC0;   // (unused: kana with marks)
    uint8_t tile = letter;
    if (marked) tile = letter < 0x80 ? (letter & 0x1F) : uint8_t((letter & 0x1F) | 0xC0);
    put(m, x, tile);
    put(m, x, 0xFF);
    ram(m, ram_index_ppu_buffer) = x;
    if (marked) {   // its mark on the line above
        uint8_t mark = (letter < 0x80 ? letter < 0x60 : letter < 0xA0) ? 0x10 : 0xC0;
        ram(m, ram_0004_t012_tile) = mark;
        unsigned at = unsigned(ram(m, ram_0000_t078_ppu_lo) | ram(m, ram_0001_t02A_ppu_hi) << 8) - 0x20;
        ram(m, ram_0000_t078_ppu_lo) = uint8_t(at);
        ram(m, ram_0001_t02A_ppu_hi) = uint8_t(at >> 8);
        put(m, x, 0x01);
        put(m, x, ram(m, ram_0000_t078_ppu_lo));
        put(m, x, ram(m, ram_0001_t02A_ppu_hi));
        put(m, x, ram(m, ram_0004_t012_tile));
        put(m, x, 0xFF);
        ram(m, ram_index_ppu_buffer) = x;
    }
    ram(m, ram_07F1)++;
    return false;
}

// loc_8597_select_cutscene_text: speech y, a letter every 3 frames (1
// with A held); then on.
void say(Machine& m, uint8_t y) {
    if (ram(m, ram_07F3) == 0) {
        if (speech(m, y)) {
            ram(m, ram_07EF) = 0;
            ram(m, ram_07F3) = 0;
            ram(m, ram_07F1) = 0;
            step_on(m);
            ram(m, ram_07F2) = 0xFF;
            return;
        }
        ram(m, ram_07F3) = (ram(m, ram_btn_hold) & con_btn_A) ? 0x02 : 0x04;
    }
    ram(m, ram_07F3)--;
}

uint8_t by_stage(Machine& m, uint16_t table) { return m.read(uint16_t(table + ram(m, ram_blk_id_hi))); }

// --- (enhancement) The ally randomizer -------------------------------------------------------
// randomizer::ally_for: another character joins where one would. The scene
// plays as the stage has it up to the dialogue (the boss turning into its
// partner); then the one joining (role 3) becomes the ally, and the
// dialogue is the ally's own (the text tables are by the stage where each
// partner is met).

constexpr uint8_t kHomeStage[4] = {0x00, 0x02, 0x01, 0x07};   // where Sypha, Grant, Alucard are met

uint8_t joining_slot(Machine& m) {   // the object joining (role 3), or 0
    for (uint8_t x = 0x01; x != 0x0D; x++)
        if (obj(m, ram_obj_id, x) != 0 && obj(m, ram_obj_config, x) == 0x03) return x;
    return 0;
}

void standing_pose(Machine& m, uint8_t x);

// The one joining becomes the ally (once: then it is the ally already).
void bring_ally(Machine& m) {
    uint8_t x = joining_slot(m);
    if (!x) return;
    uint8_t who = uint8_t(obj(m, ram_obj_id, x) - 1);
    if (who < 1 || who > 3 || kHomeStage[who] != ram(m, ram_blk_id_hi)) return;   // (done)
    uint8_t ally = randomizer::ally_for(m, who);
    if (ally == who || ally > 3) return;
    obj(m, ram_obj_id, x) = uint8_t(ally + 1);
    obj(m, ram_obj_spr_A, x) = m.read(uint16_t(lbl::tbl_9B07 + ally));
    standing_pose(m, x);
}

// A text table by the stage where the one joining is met (Trevor: his own).
uint8_t by_ally(Machine& m, uint16_t table) {
    uint8_t x = joining_slot(m);
    uint8_t who = x ? uint8_t(obj(m, ram_obj_id, x) - 1) : 0xFF;
    if (who == con_player_Trevor) {
        if (table == lbl::tbl_85C9_partner_intro_1) return kTrevorSpeech + 0;
        if (table == lbl::tbl_85D1_partner_intro_2) return kTrevorSpeech + 1;
        if (table == lbl::tbl_85D9_partner_take) return kTrevorSpeech + 2;
        if (table == lbl::tbl_85E1_partner_leave) return kTrevorSpeech + 3;
        return by_stage(m, table);
    }
    if (who < 1 || who > 3 || kHomeStage[who] == ram(m, ram_blk_id_hi)) return by_stage(m, table);
    return m.read(uint16_t(table + kHomeStage[who]));
}

// ofs_051_8609: the text box's 3 x 2 rows cleared, a pair a frame.
void clear_text(Machine& m) {
    uint8_t x = ram(m, ram_index_ppu_buffer);
    ram(m, ram_0003_t010) = 0x02;
    unsigned a = uint8_t(ram(m, ram_07F1) << 6) + 0xC6;
    ram(m, ram_0000_t05B_ppu_lo) = uint8_t(a);
    ram(m, ram_0001_t02E_ppu_hi) = uint8_t(0x20 + (a >> 8));
    do {
        put(m, x, 0x01);
        put(m, x, ram(m, ram_0000_t05B_ppu_lo));
        put(m, x, ram(m, ram_0001_t02E_ppu_hi));
        ram(m, ram_0002_t024) = 0x14;
        do put(m, x, 0x00);
        while (--ram(m, ram_0002_t024) != 0);
        put(m, x, 0xFF);
        unsigned at = unsigned(ram(m, ram_0000_t05B_ppu_lo) | ram(m, ram_0001_t02E_ppu_hi) << 8) + 0x20;
        ram(m, ram_0000_t05B_ppu_lo) = uint8_t(at);
        ram(m, ram_0001_t02E_ppu_hi) = uint8_t(at >> 8);
    } while (--ram(m, ram_0003_t010) != 0);
    ram(m, ram_index_ppu_buffer) = x;
    if (++ram(m, ram_07F1) != 0x03) return;
    ram(m, ram_07F1) = 0;
    step_on(m);
}

// sub_86A8 / loc_86B3: the choice's cursor (tbl_86DB from y).
void cursor(Machine& m, uint8_t y) {
    uint8_t x = ram(m, ram_index_ppu_buffer);
    put(m, x, 0x02);
    put(m, x, 0x26);
    put(m, x, 0x21);
    ram(m, ram_0000_t099) = 0x03;
    do put(m, x, m.read(uint16_t(lbl::tbl_86DB_tiles + y++)));
    while (--ram(m, ram_0000_t099) != 0);
    put(m, x, 0xFF);
    ram(m, ram_index_ppu_buffer) = x;
}

void cursor_at_answer(Machine& m) { cursor(m, (ram(m, ram_07ED) & 0x80) ? 0x03 : 0x00); }

void clear_partner_weapon(Machine& m) {   // sub_87EC_clear_partner_weapon_data
    ram(m, ram_subweapon_power + 1) = 0;
    ram(m, ram_subweapon_id + 1) = con_subweapon_none;
    ram(m, ram_subweapon_multiplier + 1) = 0;
}

void act(Machine& m, uint8_t a) {   // bra_8536: the objects' action a
    ram(m, ram_07EF) = a;
    step_on(m);
    ram(m, ram_07F3) = 0;
    ram(m, ram_07F2) = 0;
}

void wait_text(Machine& m) {   // ofs_051_85F1: a pause (A cuts it short)
    if (ram(m, ram_07F2) == 0) return step_on(m);
    ram(m, ram_07F2)--;
    if (ram(m, ram_btn_hold) & con_btn_A) ram(m, ram_07F2) = 0;
}

void scene_step(Machine& m) {
    switch (ram(m, ram_07ED) & 0x7F) {
    case 0x00:
        step_on(m);
        ram(m, ram_07F0) = 0x07;
        ram(m, ram_07F2) = 0;
        ram(m, ram_07F1) = 0;
        ram(m, ram_07F3) = 0;
        return;
    case 0x01: {   // the curtain down
        uint8_t band = ram(m, ram_07F3);
        if (band < 0x07) flip_screen(m, band & 0x01);
        if (band == 0x07) {
            ram(m, ram_0017_t000_ppu_hi) = 0x24;
            ram(m, ram_for_2000) &= 0xFE;
            ram(m, ram_07F3)--;
            curtain(m, false);
            ram(m, ram_07F3)++;
            return;
        }
        if (band == 0x08) {
            step_on(m);
            ram(m, ram_07F1) = 0;
            ram(m, ram_07F0) = 0;
            return;
        }
        return curtain(m, false);
    }
    case 0x02:
    case 0x06:
    case 0x0A:
    case 0x10:
        return act(m, by_stage(m, lbl::tbl_8545));
    case 0x19: {   // the partner's own action
        uint8_t x = 0x01, id = 0;
        for (; x != 0x0D; x++) {
            id = obj(m, ram_obj_id, x);
            if (id != 0 && obj(m, ram_obj_config, x) == 0x03) break;
        }
        return act(m, m.read(uint16_t(lbl::tbl_852D + uint8_t(id - 1))));
    }
    case 0x03:
        bring_ally(m);
        return say(m, by_ally(m, lbl::tbl_85C9_partner_intro_1));
    case 0x07:
        return say(m, by_ally(m, lbl::tbl_85D1_partner_intro_2));
    case 0x0B:
        ram(m, ram_07EF) = 0;
        return say(m, con_8A26_what_will_you_do);
    case 0x1A:
        if (ram(m, ram_partner) == 0xFF) {   // (unused)
            ram(m, ram_07ED) = uint8_t(ram(m, ram_07ED) + 0x03);
            return;
        }
        return say(m, by_ally(m, lbl::tbl_85E9_swap_partner));
    case 0x11:
        return say(m, by_ally(m, (ram(m, ram_07ED) & 0x80) ? lbl::tbl_85E1_partner_leave : lbl::tbl_85D9_partner_take));
    case 0x04:
    case 0x08:
    case 0x12:
    case 0x1B:
    case 0x25:
        return wait_text(m);
    case 0x05:
    case 0x09:
    case 0x0F:
    case 0x13:
    case 0x1C:
        return clear_text(m);
    case 0x0C:
        ram(m, ram_07ED) = (ram(m, ram_07ED) + 1) & 0x7F;
        return;
    case 0x0D:   // the choice: up / down picks, A answers
        if (ram(m, ram_btn_press) & con_btns_UD) {
            play_sound(m, con_dmc_whip);
            ram(m, ram_07ED) = uint8_t(ram(m, ram_07ED) + 0x80);
        }
        cursor_at_answer(m);
        if (!(ram(m, ram_btn_press) & con_btn_A)) return;
        step_on(m);
        ram(m, ram_07EF) = 0;
        ram(m, ram_07F0) = 0;
        ram(m, ram_07F3) = 0;
        ram(m, ram_07F2) = 0x20;
        return;
    case 0x0E:   // the answer flashing
        if (ram(m, ram_07F2) == 0) return step_on(m);
        ram(m, ram_07F2)--;
        ram(m, ram_07EF) = (ram(m, ram_07ED) & 0x80) ? 0x10 : 0x0F;
        if (!(ram(m, ram_07F2) & 0x04)) return cursor_at_answer(m);
        return cursor(m, 0x06);
    case 0x14:
        if (ram(m, ram_07ED) & 0x80) {   // left: on to the leaving
            ram(m, ram_07ED) = uint8_t(ram(m, ram_07ED) + 0x0B);
            return;
        }
        if (ram(m, ram_07EF) == 0 && ram(m, ram_07F3) != 0) {
            step_on(m);
            ram(m, ram_07EF) = 0;
            ram(m, ram_07F3) = 0;
            ram(m, ram_07F0) = 0;
            return;
        }
        ram(m, ram_07EF) = 0x08;
        return;
    case 0x15:
        if (ram(m, ram_07F3) == 0) {
            ram(m, ram_07EF) = 0x09;
            return;
        }
        step_on(m);
        ram(m, ram_07F3) = 0;
        ram(m, ram_07EF) = 0;
        ram(m, ram_07F0) = 0x40;
        return;
    case 0x16:
        if (ram(m, ram_07F3) == 0) {
            ram(m, ram_07EF) = 0x0A;
            return;
        }
        step_on(m);
        ram(m, ram_07EF) = 0;
        ram(m, ram_07F0) = 0;
        ram(m, ram_07F3) = 0;
        return;
    case 0x17:   // taken: the partner joins (or swaps, with one already)
        if (ram(m, ram_partner) != 0xFF) {
            ram(m, ram_07EF) = 0x11;
            return step_on(m);
        }
        for (uint8_t x = 0x01; x != 0x0D; x++) {
            if (obj(m, ram_obj_id, x) == 0 || obj(m, ram_obj_config, x) != 0x03) continue;
            obj(m, ram_obj_config, x)--;
            ram(m, ram_partner) = uint8_t(obj(m, ram_obj_id, x) - 1);
            clear_partner_weapon(m);
        }
        ram(m, ram_07ED) = uint8_t(ram(m, ram_07ED) + 0x08);
        return;
    case 0x18:
        if (ram(m, ram_07EF) != 0) return;
        step_on(m);
        for (uint8_t x = 0x01; x != 0x0D; x++) {
            if (obj(m, ram_obj_id, x) == 0) continue;
            uint8_t role = obj(m, ram_obj_config, x);
            if (role == 0x02) {
                obj(m, ram_obj_config, x)++;
            } else if (role == 0x03) {
                obj(m, ram_obj_config, x)--;
                ram(m, ram_partner) = uint8_t(obj(m, ram_obj_id, x) - 1);
                clear_partner_weapon(m);
                if (ram(m, ram_player) != 0) ram(m, ram_plr_id) = ram(m, ram_partner);   // (sic: ram_plr_id)
            }
        }
        return;
    case 0x1D:
        ram(m, ram_07EF) = 0x12;
        if (ram(m, ram_blk_id_hi) == 0x01) {   // (unused: Clock Tower)
            ram(m, ram_07F2) = 0x80;
        } else {
            ram(m, ram_07EF) = 0;
            step_on(m);
        }
        return step_on(m);
    case 0x1E:   // (unused)
        if (--ram(m, ram_07F2) == 0) step_on(m);
        return;
    case 0x1F:
        step_on(m);
        ram(m, ram_07F0) = 0x07;
        ram(m, ram_07F3) = 0x06;
        ram(m, ram_07F2) = 0;
        ram(m, ram_07F1) = 0;
        ram(m, ram_07EF) = 0;
        return;
    case 0x20:   // the curtain up
        flip_screen(m, ram(m, ram_07F3) & 0x01);
        if (ram(m, ram_07F3) != 0xFF) return curtain(m, true);
        step_on(m);
        ram(m, ram_07F1) = 0;
        ram(m, ram_07F0) = 0;
        ram(m, ram_07F2) = 0;
        ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x43;
        return chr_5124_to_512B(m);
    case 0x21:
        ram(m, ram_07EF) = 0x0B;
        if (ram(m, ram_blk_id_hi) == 0x01) {   // Clock Tower: three falling rocks
            ram(m, ram_0000_t09A) = 0x03;
            do {
                uint8_t x = 0x01;   // sub_0x03FEC9_find_empty_object_slot_01_0C
                while (x != 0x0D && obj(m, ram_obj_id, x) != 0) x++;
                obj(m, ram_obj_id, x) = 0x05;
                obj(m, ram_obj_config, x) = ram(m, ram_0000_t09A);
            } while (--ram(m, ram_0000_t09A) != 0);
        }
        step_on(m);
        ram(m, ram_07F3) = 0;
        return;
    case 0x22:   // the tower shaking
        if (ram(m, ram_07F3) == 0xD0) {
            step_on(m);
            ram(m, ram_07EF) = 0;
            return;
        }
        if (ram(m, ram_blk_id_hi) == 0x01) {
            uint8_t shake = m.read(uint16_t(lbl::tbl_88CC + ((ram(m, ram_07F3) >> 1) & 0x0F)));
            ram(m, ram_scroll_Y) = shake;
            ram(m, ram_scroll_X) = shake;
            if ((ram(m, ram_07F3) & 0x0F) == 0) play_sound(m, con_sfx_earthshake);
        }
        ram(m, ram_07F3)++;
        return;
    case 0x23:
        return step_on(m);
    case 0x24:
        ram(m, uint16_t(ram_015B_se + 5)) = 0x07;
        ram(m, ram_07F2) = 0xB4;
        return step_on(m);
    case 0x26:   // done: the map
        ram(m, ram_002A_script) = con_002A_1E;
        for (uint16_t a = ram_07EC; a <= ram_07F3; a++) ram(m, a) = 0;
        return;
    default:
        return;
    }
}

// --- The scene's objects ----------------------------------------------------------------------

void move(Machine& m, uint8_t x) {   // sub_9DD6_move_object
    unsigned fx = obj(m, ram_obj_spd_X_fr, x) + obj(m, ram_obj_pos_X_fr, x);
    obj(m, ram_obj_pos_X_fr, x) = uint8_t(fx);
    obj(m, ram_obj_pos_X_lo, x) = uint8_t(obj(m, ram_obj_spd_X_lo, x) + obj(m, ram_obj_pos_X_lo, x) + (fx >> 8));
    unsigned fy = obj(m, ram_obj_spd_Y_fr, x) + obj(m, ram_obj_pos_Y_fr, x);
    obj(m, ram_obj_pos_Y_fr, x) = uint8_t(fy);
    obj(m, ram_obj_pos_Y_lo, x) = uint8_t(obj(m, ram_obj_spd_Y_lo, x) + obj(m, ram_obj_pos_Y_lo, x) + (fy >> 8));
}

void fall(Machine& m, uint8_t x, uint8_t g) {   // speed Y + g
    unsigned fr = obj(m, ram_obj_spd_Y_fr, x) + g;
    obj(m, ram_obj_spd_Y_fr, x) = uint8_t(fr);
    obj(m, ram_obj_spd_Y_lo, x) = uint8_t(obj(m, ram_obj_spd_Y_lo, x) + (fr >> 8));
}

void pose(Machine& m, uint8_t x, uint8_t type, uint8_t set) {   // sub_9DFD_prepare_animation
    obj(m, ram_obj_type, x) = type;
    obj(m, ram_05AA_obj, x) = set;
    obj(m, ram_obj_anim_cnt, x) = 0;
    obj(m, ram_obj_anim_timer, x) = 0;
}

// sub_9E0D: the scene's own animation lists (tbl_9E5B). True when one
// that doesn't loop has ended.
bool animate_scene(Machine& m, uint8_t x) {
    if (obj(m, ram_obj_anim_timer, x) == 0) {
        uint16_t list = word(m, uint16_t(lbl::tbl_9E5B + uint8_t(obj(m, ram_05AA_obj, x) << 1)));
        ram(m, ram_0000_t01F_data) = uint8_t(list);
        ram(m, ram_0000_t01F_data + 1) = uint8_t(list >> 8);
        uint8_t frame = obj(m, ram_obj_anim_cnt, x);
        if (frame == 0xFF) return true;
        uint8_t k = uint8_t(frame << 1);
        uint8_t t = m.read(uint16_t(list + k));
        if (t == 0xFE) {
            obj(m, ram_obj_anim_timer, x) = 0;
            obj(m, ram_obj_anim_cnt, x) = 0xFF;
            return true;
        }
        if (t == 0xFF) {
            obj(m, ram_obj_anim_cnt, x) = 0;
            obj(m, ram_obj_anim_timer, x) = 0;
            return false;
        }
        obj(m, ram_obj_anim_timer, x) = t;
        obj(m, ram_obj_anim_id, x) = m.read(uint16_t(list + uint8_t(k + 1)));
        obj(m, ram_obj_anim_cnt, x)++;
    }
    obj(m, ram_obj_anim_timer, x)--;
    return false;
}

void remove(Machine& m, uint8_t x) {   // sub_966F
    for (uint16_t f : {ram_obj_id, ram_obj_config, ram_061D_obj, ram_obj_0634, ram_obj_0646, ram_obj_anim_id, ram_obj_type, ram_05AA_obj})
        obj(m, f, x) = 0;
}

void stop(Machine& m, uint8_t x) {   // ofs_053_*_97EF: (the X fraction left, sic)
    obj(m, ram_obj_spd_Y_fr, x) = 0;
    obj(m, ram_obj_spd_Y_lo, x) = 0;
    obj(m, ram_obj_spd_X_lo, x) = 0;
    obj(m, ram_obj_spd_X_lo, x) = 0;
    obj(m, ram_061D_obj, x) = 0;
}

void clear_speed(Machine& m, uint8_t x) {   // sub_993F_clear_speed
    obj(m, ram_obj_spd_Y_lo, x) = 0;
    obj(m, ram_obj_spd_Y_fr, x) = 0;
    obj(m, ram_obj_spd_X_lo, x) = 0;
    obj(m, ram_obj_spd_X_fr, x) = 0;
}

// sub_9D2F / sub_9D33: a sprite palette (tbl_9D69 entry y) queued.
void sprite_palette(Machine& m, uint8_t x, uint8_t y) {
    uint16_t list = word(m, uint16_t(lbl::tbl_9D69_sprite_palette + y));
    ram(m, ram_0000_t019_data) = uint8_t(list);
    ram(m, ram_0000_t019_data + 1) = uint8_t(list >> 8);
    ram(m, ram_0016_t007_save_X) = x;
    uint8_t i = ram(m, ram_index_ppu_buffer);
    put(m, i, 0x01);
    for (uint8_t k = 0;; k++) {
        uint8_t v = m.read(uint16_t(list + k));
        if (v == 0xFF) break;
        put(m, i, v);
    }
    put(m, i, 0xFF);
    ram(m, ram_index_ppu_buffer) = i;
    write_ppu_data(m, con_98E4_3F00_0000);
}

void transform_sound(Machine& m) { play_sound(m, con_sfx_boss_to_partner); }   // sub_9A25

void partner_chr(Machine& m) {
    ram(m, ram_chr_bank_5121) = con__chr_bank + 0x2A;
    ram(m, ram_chr_bank_5122) = con__chr_bank + 0x2B;
    chr_sprite_banks(m);
}

void scene_done(Machine& m) {
    step_on(m);
    ram(m, ram_07EF) = 0;
    ram(m, ram_07F0) = 0;
}

// 01 (Grant): turning from the boss into Grant, flashing.
void grant_turns(Machine& m, uint8_t x) {
    uint8_t phase = ram(m, ram_07F0);
    if (phase == 0) {
        transform_sound(m);
        partner_chr(m);
        ram(m, ram_07F0)++;
        obj(m, ram_061D_obj, x) = 0xA0;
        pose(m, x, con_obj_type_0A, 0x00);
        animate_scene(m, x);
        return;
    }
    if (phase == 0x01) {
        obj(m, ram_061D_obj, x)--;
        obj(m, ram_obj_spr_A, x) = 0;
        uint8_t t = obj(m, ram_061D_obj, x);
        if (t == 0) {
            obj(m, ram_obj_spr_A, x) = 0x01;
            ram(m, ram_07F0)++;
            pose(m, x, con_obj_type_0A, 0x0B);
            animate_scene(m, x);
            return;
        }
        if (t < 0x20) {
            obj(m, ram_obj_spr_A, x) = 0x01;
        } else {
            uint8_t a = t;
            if (t == 0x20) {
                sprite_palette(m, x, 0x00);
                a = m.cpu.a;
            }
            if (a & 0x04) obj(m, ram_obj_spr_A, x) = 0x01;
        }
        animate_scene(m, x);
        return;
    }
    scene_done(m);
    obj(m, ram_061D_obj, x) = 0;
}

void timed_pose(Machine& m, uint8_t x, uint8_t frames, uint8_t set) {   // loc_99C5
    obj(m, ram_05D8_obj, x) = frames;
    pose(m, x, con_obj_type_14, set);
}

bool waiting(Machine& m, uint8_t x) {
    if (obj(m, ram_05D8_obj, x) == 0) return false;
    obj(m, ram_05D8_obj, x)--;
    animate_scene(m, x);
    return true;
}

// 02 (Sypha): turning from the statue into Sypha.
void sypha_turns(Machine& m, uint8_t x) {
    switch (obj(m, ram_061D_obj, x)) {
    case 0:
        sprite_palette(m, x, 0x02);
        obj(m, ram_061D_obj, x)++;
        obj(m, ram_obj_pos_X_lo, x) = 0x78;
        obj(m, ram_obj_pos_Y_lo, x) = 0xA8;
        obj(m, ram_obj_flags, x) = 0;
        return timed_pose(m, x, 0x40, 0x0D);
    case 1:
        if (waiting(m, x)) return;
        obj(m, ram_061D_obj, x)++;
        transform_sound(m);
        return timed_pose(m, x, 0x40, 0x0E);
    case 2:
        if (waiting(m, x)) return;
        obj(m, ram_061D_obj, x)++;
        return timed_pose(m, x, 0x40, 0x0F);
    case 3: {
        if (waiting(m, x)) return;
        ram(m, ram_0016_t006_save_X) = x;   // sub_9D93
        uint8_t i = ram(m, ram_index_ppu_buffer);
        for (uint8_t k = 0; k < 0x0A; k++) put(m, i, m.read(uint16_t(lbl::tbl_9DAA + k)));
        ram(m, ram_index_ppu_buffer) = i;
        obj(m, ram_061D_obj, x)++;
        return timed_pose(m, x, 0x10, 0x10);
    }
    case 4:
        if (obj(m, ram_05D8_obj, x) != 0) {
            obj(m, ram_05D8_obj, x)--;
            animate_scene(m, x);
            return clear_speed(m, x);
        }
        fall(m, x, 0x10);
        move(m, x);
        if (obj(m, ram_obj_pos_Y_lo, x) < 0xB8) return;
        obj(m, ram_obj_pos_Y_lo, x) = 0xB8;
        obj(m, ram_061D_obj, x)++;
        return timed_pose(m, x, 0x10, 0x11);
    case 5:
        if (waiting(m, x)) return;
        obj(m, ram_obj_pos_Y_lo, x) = 0xB0;
        obj(m, ram_061D_obj, x)++;
        return timed_pose(m, x, 0x04, 0x13);
    default:
        if (waiting(m, x)) return;
        scene_done(m);
        obj(m, ram_061D_obj, x) = 0;
        clear_speed(m, x);
        partner_chr(m);
        obj(m, ram_obj_config, x) = 0x03;
    }
}

// 03 (Alucard): from the boss's shape into Alucard.
void alucard_turns(Machine& m, uint8_t x) {
    switch (ram(m, ram_07F0)) {
    case 0:
        transform_sound(m);
        partner_chr(m);
        ram(m, ram_07F0)++;
        pose(m, x, con_obj_type_0A, 0x18);
        obj(m, ram_061D_obj, x) = 0xA0;
        return;
    case 1:
        if (--obj(m, ram_061D_obj, x) == 0) {
            ram(m, ram_07F0)++;
            return;
        }
        animate_scene(m, x);
        return;
    case 2:   // sub_9DB4: the fixed bank's animation from the start
        obj(m, ram_obj_type, x) = con_obj_type_0A;
        obj(m, ram_05AA_obj, x) = 0x33;
        obj(m, ram_obj_anim_cnt, x) = 0;
        objects::next_sprite(m, x);
        ram(m, ram_07F0)++;
        return;
    case 3: {   // sub_9DC4: until it's played
        bool done = obj(m, ram_obj_anim_cnt, x) == 0 && uint8_t(obj(m, ram_obj_anim_timer, x) - 1) == 0;
        if (!done) return objects::animate(m, x);
        ram(m, ram_07F0)++;
        return;
    }
    default:
        scene_done(m);
    }
}

// loc_9A4E: walking to $00 (then facing the middle; when all have, ram_07F3
// has their bits: the action done).
void walk_to(Machine& m, uint8_t x, uint8_t target) {
    ram(m, ram_0000_t09E_pos_X_lo) = target;
    uint8_t who = uint8_t(obj(m, ram_obj_id, x) - 1);
    if (obj(m, ram_061D_obj, x) == 0) {
        obj(m, ram_obj_spr_A, x) = m.read(uint16_t(lbl::tbl_9B07 + who));
        pose(m, x, con_obj_type_0C, m.read(uint16_t(lbl::tbl_9B03 + who)));
        animate_scene(m, x);
        obj(m, ram_061D_obj, x)++;
        return;
    }
    obj(m, ram_obj_spd_X_lo, x) = 0x01;
    obj(m, ram_obj_spd_X_fr, x) = 0x00;
    obj(m, ram_obj_facing, x) = 0;
    bool left;
    uint8_t d;
    if (obj(m, ram_obj_flags, x) & con_obj_flag_01) {   // (unused)
        ram(m, ram_0000_t09E_pos_X_lo) = 0x80;
        d = obj(m, ram_obj_pos_X_lo, x);
        left = !(d & 0x80);
    } else {
        d = uint8_t(target - obj(m, ram_obj_pos_X_lo, x));
        ram(m, ram_0000_t09E_pos_X_lo) = d;
        left = target < obj(m, ram_obj_pos_X_lo, x);
    }
    if (left) {
        ram(m, ram_0000_t09E_pos_X_lo) = uint8_t(-d);
        obj(m, ram_obj_spd_X_lo, x) = 0xFF;
        obj(m, ram_obj_spd_X_fr, x) = 0x00;
        obj(m, ram_obj_facing, x) = 0x01;
    }
    if (ram(m, ram_0000_t09E_pos_X_lo) < 0x03) {
        obj(m, ram_obj_spd_X_lo, x) = 0;
        obj(m, ram_obj_spd_X_fr, x) = 0;
        ram(m, ram_0000_t09F) = ram(m, ram_partner) != 0xFF ? 0x0E : 0x0A;
        obj(m, ram_obj_facing, x) = obj(m, ram_obj_pos_X_lo, x) >= 0x80 ? 0x01 : 0x00;
        ram(m, ram_07F3) |= m.read(uint16_t(lbl::tbl_9AF8_bits + obj(m, ram_obj_config, x)));
        if (ram(m, ram_07F3) == ram(m, ram_0000_t09F)) {
            ram(m, ram_07EF) = 0;
            return;
        }
    }
    move(m, x);
    animate_scene(m, x);
}

void standing_pose(Machine& m, uint8_t x) {   // loc_9BFF
    pose(m, x, con_obj_type_0C, m.read(uint16_t(lbl::tbl_9B03 + uint8_t(obj(m, ram_obj_id, x) - 1))));
    animate_scene(m, x);
}

// 09: the handshake (the partner, config 3).
void handshake(Machine& m, uint8_t x) {
    uint8_t who = uint8_t(obj(m, ram_obj_id, x) - 1);
    if (ram(m, ram_07F0) == 0) play_sound(m, con_sfx_handshake);
    if (obj(m, ram_obj_config, x) != 0x03) {
        if (obj(m, ram_obj_config, x) == 0x02) return;
        obj(m, ram_obj_flags, x) = (ram(m, ram_07F0) & 0x80) ? 0x00 : con_obj_flag_08 | con_obj_flag_not_visible;
        return;
    }
    if (ram(m, ram_07F0) == 0) {
        ram(m, ram_07F0)++;
        obj(m, ram_obj_spr_A, x) = 0;
        obj(m, ram_obj_pos_X_lo, x) = 0x80;
        obj(m, ram_obj_facing, x) ^= 0x01;
        pose(m, x, con_obj_type_0C, m.read(uint16_t(lbl::tbl_9BAA + who)));
        animate_scene(m, x);
        return;
    }
    if (ram(m, ram_07F0) < 0x80) {
        ram(m, ram_07F0)++;
        animate_scene(m, x);
        return;
    }
    obj(m, ram_obj_spr_A, x) = m.read(uint16_t(lbl::tbl_9B07 + who));
    obj(m, ram_obj_pos_X_lo, x) = 0x76;
    ram(m, ram_07EF) = 0;
    ram(m, ram_07F0) = 0;
    obj(m, ram_obj_facing, x) ^= 0x01;
    ram(m, ram_07F3) = 0x01;
    standing_pose(m, x);
}

// 0B: walking off (the partner left, the one leaving right).
void walk_off(Machine& m, uint8_t x) {
    bool partner = obj(m, ram_obj_config, x) == 0x03;
    obj(m, ram_obj_spd_X_lo, x) = partner ? 0xFF : 0x01;
    obj(m, ram_obj_spd_X_fr, x) = 0x00;
    move(m, x);
    uint8_t px = obj(m, ram_obj_pos_X_lo, x);
    if (partner ? px < 0x04 : px >= 0xFC) {
        obj(m, ram_obj_id, x) = 0;
        obj(m, ram_obj_anim_id, x) = 0;
        obj(m, ram_obj_type, x) = 0;
        obj(m, ram_05AA_obj, x) = 0;
        return;
    }
    obj(m, ram_obj_facing, x) = partner ? 0x01 : 0x00;
    if (obj(m, ram_061D_obj, x) == 0) {
        obj(m, ram_061D_obj, x)++;
        pose(m, x, con_obj_type_0C, m.read(uint16_t(lbl::tbl_9B03 + uint8_t(obj(m, ram_obj_id, x) - 1))));
        obj(m, ram_obj_flags, x) = con_obj_flag_40;
    }
    animate_scene(m, x);
}

// sub_9CC0: the player walking to the middle ($70).
void to_middle(Machine& m, uint8_t x) {
    ram(m, ram_0000_t0A0_obj_facing) = 0;
    uint8_t d = uint8_t(0x70 - obj(m, ram_obj_pos_X_lo, x));
    if (obj(m, ram_obj_pos_X_lo, x) > 0x70) {
        d = uint8_t(-d);
        ram(m, ram_0000_t0A0_obj_facing)++;
    }
    if (d >= 0x20) {
        obj(m, ram_obj_facing, x) = ram(m, ram_0000_t0A0_obj_facing);
        obj(m, ram_061D_obj, x) = 0;
        ram(m, ram_07EF) = 0;
        return;
    }
    obj(m, ram_obj_spd_X_lo, x) = ram(m, ram_0000_t0A0_obj_facing) ? 0x01 : 0xFF;
    obj(m, ram_obj_spd_X_fr, x) = 0;
    obj(m, ram_obj_spd_Y_lo, x) = 0;
    obj(m, ram_obj_spd_Y_fr, x) = 0;
    move(m, x);
}

// 0C: the player stepping back to the middle.
void step_back(Machine& m, uint8_t x) {
    uint8_t role = obj(m, ram_obj_config, x);
    if (ram(m, ram_player) != 0 ? role != 0x02 : role != 0x01) return;   // (sic: ram_plr_id, Trevor first)
    if (obj(m, ram_061D_obj, x) == 0) {
        to_middle(m, x);
        obj(m, ram_061D_obj, x)++;
        return pose(m, x, uint8_t((obj(m, ram_obj_id, x) - 1) << 1), 0x12);
    }
    to_middle(m, x);
    animate_scene(m, x);
}

// 04: falling to the floor (tbl_98B6 + tbl_98BE); counted in ram_07F0.
void land(Machine& m, uint8_t x) {
    uint8_t floor = m.read(uint16_t(lbl::tbl_98B6_B0 + ram(m, ram_blk_id_hi)));
    ram(m, ram_0000_t09D_pos_Y_lo) = uint8_t(floor + m.read(uint16_t(lbl::tbl_98BE_pos_Y_lo + uint8_t(obj(m, ram_obj_id, x) - 1))));
    obj(m, ram_obj_spd_X_fr, x) = 0;
    obj(m, ram_obj_spd_X_lo, x) = 0;
    fall(m, x, 0x20);
    move(m, x);
    if (obj(m, ram_obj_pos_Y_lo, x) < ram(m, ram_0000_t09D_pos_Y_lo)) return;
    obj(m, ram_obj_pos_Y_lo, x) = ram(m, ram_0000_t09D_pos_Y_lo);
    ram(m, ram_07F0) = ++ram(m, ram_0007_t017_counter);
}

void pose_once(Machine& m, uint8_t x, uint8_t set) {   // bra_9BE3
    if (ram(m, ram_07F0) != 0) return (void)animate_scene(m, x);
    pose(m, x, con_obj_type_0C, set);
    ram(m, ram_07F0)++;
}

// The actions (ram_07EF) of ids 1-4 (tbl_95A1 lists by character).
void character(Machine& m, uint8_t x, uint8_t list) {
    uint16_t actions = word(m, uint16_t(lbl::tbl_95A1 + list));   // sub_95A9_jump_to_pointers' scratch
    ram(m, ram_0000_t020_data) = uint8_t(actions);
    ram(m, ram_0000_t020_data + 1) = uint8_t(actions >> 8);
    uint8_t a = ram(m, ram_07EF);
    uint8_t k = uint8_t(a << 1);
    ram(m, ram_0002_t00E_jmp) = m.read(uint16_t(actions + k));
    ram(m, ram_0002_t00E_jmp + 1) = m.read(uint16_t(actions + uint8_t(k + 1)));
    uint8_t c = uint8_t(obj(m, ram_obj_config, x) - 1);
    switch (a) {
    case 0x01:
        if (list == 0x04) return grant_turns(m, x);
        return stop(m, x);
    case 0x02:
        if (list == 0x04) obj(m, ram_obj_spr_A, x) = 0x01;
        if (list == 0x02) return sypha_turns(m, x);
        return stop(m, x);
    case 0x03:
        if (list == 0x06) return alucard_turns(m, x);
        return stop(m, x);
    case 0x04:
        return land(m, x);
    case 0x05:
        return;
    case 0x06:
        ram(m, ram_0001_t076) = c;
        return walk_to(m, x, m.read(uint16_t(lbl::tbl_9B00_pos_X_lo + c)));
    case 0x07:
        if (list == 0x04) return pose_once(m, x, 0x05);
        return stop(m, x);
    case 0x08:
        ram(m, ram_0001_t075) = c;
        return walk_to(m, x, m.read(uint16_t(lbl::tbl_9B1D_pos_X_lo + c)));
    case 0x09:
        return handshake(m, x);
    case 0x0A:
        if (ram(m, ram_07F0) == 0) {
            ram(m, ram_07F3) = 0x01;
            return;
        }
        ram(m, ram_07F0)--;
        obj(m, ram_obj_flags, x) = 0;
        obj(m, ram_061D_obj, x) = 0;
        return standing_pose(m, x);
    case 0x0B:
        return walk_off(m, x);
    case 0x0C:
        return step_back(m, x);
    case 0x0D:
        if (list == 0x02) return pose_once(m, x, 0x14);
        return stop(m, x);
    case 0x0E:
        if (list == 0x06) return pose_once(m, x, 0x15);
        return stop(m, x);
    case 0x0F:
        if (list == 0x00) return pose_once(m, x, 0x16);
        return stop(m, x);
    case 0x10:
        if (list == 0x00) return pose_once(m, x, 0x17);
        return stop(m, x);
    case 0x11:
        ram(m, ram_0001_t074) = c;
        return walk_to(m, x, m.read(uint16_t(lbl::tbl_9A3C_pos_X_lo + c)));
    case 0x12:   // (unused)
        if (obj(m, ram_obj_config, x) == 0x03) walk_off(m, x);
        return;
    default:   // 00
        return stop(m, x);
    }
}

// 05: a falling rock (Clock Tower).
void rock(Machine& m, uint8_t x) {
    switch (obj(m, ram_061D_obj, x)) {
    case 0:
        obj(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_not_visible;
        obj(m, ram_obj_pos_Y_lo, x) = 0;
        obj(m, ram_obj_pos_X_lo, x) = m.read(uint16_t(lbl::tbl_968A + ((obj(m, ram_obj_config, x) + obj(m, ram_obj_0634, x)) & 0x0F)));
        obj(m, ram_061D_obj, x)++;
        obj(m, ram_obj_spd_X_lo, x) = 0;
        obj(m, ram_obj_spd_X_fr, x) = 0;
        obj(m, ram_obj_spd_Y_lo, x) = 0;
        obj(m, ram_obj_spd_Y_fr, x) = 0;
        pose(m, x, con_obj_type_0C, 0x09);
        animate_scene(m, x);
        obj(m, ram_obj_0646, x) = uint8_t(obj(m, ram_obj_config, x) << 2);
        return;
    case 1:
        if (--obj(m, ram_obj_0646, x) != 0) return;
        obj(m, ram_061D_obj, x)++;
        obj(m, ram_obj_flags, x) = con_obj_flag_40;
        return;
    case 2:
        fall(m, x, 0x20);
        move(m, x);
        if (obj(m, ram_obj_pos_Y_lo, x) < 0xB8) return;
        play_sound(m, con_sfx_block);
        obj(m, ram_061D_obj, x)++;
        return;
    case 3:
        pose(m, x, con_obj_type_0E, 0x0A);
        animate_scene(m, x);
        obj(m, ram_061D_obj, x)++;
        return;
    case 4:
        if (animate_scene(m, x)) obj(m, ram_061D_obj, x)++;
        return;
    default:
        obj(m, ram_061D_obj, x) = 0;
        if (++obj(m, ram_obj_0634, x) == 0x02) remove(m, x);
    }
}

// sub_9D02: object id at x's place in a free slot 1-0C. Y: it.
bool spawn(Machine& m, uint8_t x, uint8_t id, uint8_t& y) {
    ram(m, ram_0010_t004) = id;
    ram(m, ram_0016_t008_save_X) = x;
    uint8_t i = 0x01;
    while (i != 0x0D && obj(m, ram_obj_id, i) != 0) i++;
    if (i == 0x0D) return false;
    remove(m, i);
    y = i;
    obj(m, ram_obj_pos_X_lo, y) = obj(m, ram_obj_pos_X_lo, x);
    obj(m, ram_obj_pos_Y_lo, y) = obj(m, ram_obj_pos_Y_lo, x);
    obj(m, ram_obj_id, y) = ram(m, ram_0010_t004);
    obj(m, ram_obj_spr_A, y) = 0;
    return true;
}

// 06: the boss's shape, flashing (tbl_976B), bursting into debris (7).
void boss_shape(Machine& m, uint8_t x) {
    switch (obj(m, ram_061D_obj, x)) {
    case 0:
        play_sound(m, con_sfx_3F);
        ram(m, ram_07EF) = 0x0C;
        ram(m, ram_chr_bank_5123) = con__chr_bank + 0x7B;
        chr_sprite_banks(m);
        obj(m, ram_obj_0634, x) = 0;
        obj(m, ram_obj_0646, x) = 0;
        obj(m, ram_05D8_obj, x) = 0;
        obj(m, ram_obj_flags, x) = con_obj_flag_not_visible;
        obj(m, ram_obj_pos_X_lo, x) = 0x78;
        obj(m, ram_obj_pos_Y_lo, x) = 0x90;
        obj(m, ram_061D_obj, x)++;
        return pose(m, x, con_obj_type_0A, 0x0C);
    case 1: {
        if (obj(m, ram_05D8_obj, x) != 0) {
            obj(m, ram_05D8_obj, x)--;
            animate_scene(m, x);
            return;
        }
        uint8_t k = uint8_t(obj(m, ram_obj_0634, x) << 1);
        obj(m, ram_05D8_obj, x) = m.read(uint16_t(lbl::tbl_976B + k + 1));
        obj(m, ram_obj_0634, x)++;
        uint8_t show = m.read(uint16_t(lbl::tbl_976B + k));
        if (show == 0) {
            obj(m, ram_obj_flags, x) = con_obj_flag_not_visible;
            animate_scene(m, x);
            return;
        }
        if (show == 0x01) {
            obj(m, ram_obj_flags, x) = 0;
            animate_scene(m, x);
            return;
        }
        obj(m, ram_061D_obj, x)++;   // the burst
        obj(m, ram_05D8_obj, x) = 0x04;
        ram(m, ram_0001_t030) = 0x07;
        do {
            uint8_t y;
            if (!spawn(m, x, 0x07, y)) return;
            x = ram(m, ram_0016_t008_save_X);
            obj(m, ram_061D_obj, y) = 0;
            obj(m, ram_obj_config, y) = ram(m, ram_0001_t030);
            obj(m, ram_obj_pos_Y_lo, y) = uint8_t((ram(m, ram_0001_t030) << 2) + obj(m, ram_obj_pos_Y_lo, y));
        } while (!(--ram(m, ram_0001_t030) & 0x80));
        return;
    }
    case 2:
        if (obj(m, ram_05D8_obj, x) != 0) {
            obj(m, ram_05D8_obj, x)--;
            obj(m, ram_obj_flags, x) = 0;
            animate_scene(m, x);
            return;
        }
        obj(m, ram_obj_flags, x) = con_obj_flag_not_visible;
        obj(m, ram_061D_obj, x)++;
        ram(m, ram_chr_bank_5122) = con__chr_bank + 0x17;
        return chr_sprite_banks(m);
    default:   // the partner (hidden) in its place
        step_on(m);
        ram(m, ram_07F0) = 0;
        remove(m, x);
        obj(m, ram_obj_id, x) = 0x02;
        obj(m, ram_obj_flags, x) = con_obj_flag_not_visible;
    }
}

// 07: debris flying out (tbl_97CA / tbl_97DA by piece).
void debris(Machine& m, uint8_t x) {
    if (obj(m, ram_061D_obj, x) == 0) {
        obj(m, ram_obj_anim_id, x) = 0x18;
        obj(m, ram_obj_type, x) = con_obj_type_0E;
        uint8_t k = uint8_t(obj(m, ram_obj_config, x) << 1);
        obj(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_97CA_spd_Y + k));
        obj(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_97CA_spd_Y + k + 1));
        obj(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_97DA_spd_X + k));
        obj(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_97DA_spd_X + k + 1));
        obj(m, ram_061D_obj, x)++;
        return;
    }
    fall(m, x, 0x20);
    move(m, x);
    if (obj(m, ram_obj_pos_Y_lo, x) >= 0xF8) remove(m, x);
}

}  // namespace

void partner_scene_step(Machine& m) {   // sub_0x00446E_partner_cutscene_handler
    uint16_t list = word(m, uint16_t(lbl::tbl_8929 + 0x06));   // sub_890C_jump_to_pointers' scratch
    ram(m, ram_0000_t022_data) = uint8_t(list);
    ram(m, ram_0000_t022_data + 1) = uint8_t(list >> 8);
    uint8_t k = uint8_t((ram(m, ram_07ED) & 0x7F) << 1);
    ram(m, ram_0002_t009_jmp) = m.read(uint16_t(list + k));
    ram(m, ram_0002_t009_jmp + 1) = m.read(uint16_t(list + uint8_t(k + 1)));
    scene_step(m);
}

// (enhancement) With Trevor not the first of the two (a random start), the
// scenes' banks are not always those its characters are drawn from (the
// original's are laid out with Trevor's in the first): each character
// (ids 1-4) gets its own art: in its scene poses (types from $08) Trevor's
// first bank and the partners' scene banks ($2A, $2B), in the gameplay
// ones (types 0-6, by character) its gameplay banks (tbl_800F).
void scene_art(Machine& m) {
    if (ram(m, ram_0039) == con_player_Trevor) return;
    static const uint16_t kBanks[8] = {ram_chr_bank_5120,      ram_chr_bank_5121,      ram_chr_bank_5122,
                                       ram_chr_bank_5123,      ram_chr_bank_5124_5128, ram_chr_bank_5125_____,
                                       ram_chr_bank_5126_512A, ram_chr_bank_5127_512B};
    static const uint8_t kGameplayBank[4] = {0x00, 0x04, 0x02, 0x06};   // tbl_800F_chr_bank (bank $80)
    for (uint8_t x = 0x01; x != 0x0D; x++) {
        uint8_t id = obj(m, ram_obj_id, x);
        if (id < 0x01 || id > 0x04) continue;
        SpriteArt& art = m.obj_art[x];
        for (int i = 0; i < 8; i++) art.banks[i] = ram(m, kBanks[i]);
        for (int i = 0; i < 16; i++) art.palette[i] = m.ppu.palette[0x10 + i];
        uint8_t type = obj(m, ram_obj_type, x);
        if (type < 0x08) {
            art.banks[0] = uint16_t(con__chr_bank + kGameplayBank[(type >> 1) & 0x03]);
            art.banks[1] = uint16_t(art.banks[0] + 1);
        } else {
            art.banks[0] = con__chr_bank + 0x00;
            art.banks[1] = con__chr_bank + 0x2A;
            art.banks[2] = con__chr_bank + 0x2B;
        }
        m.obj_art_frame[x] = m.frame_count + 1;
    }
}

void scene_objects(Machine& m) {   // loc_0x0054C8_object_handler
    if (ram(m, ram_07EC) == 0) return;
    scene_art(m);
    ram(m, ram_0007_t017_counter) = 0;
    for (uint8_t x = 0x01; x != 0x0C; x++) {
        uint8_t id = obj(m, ram_obj_id, x);
        if (id == 0) continue;
        uint16_t at = word(m, uint16_t(lbl::tbl_94E1 + uint8_t(id << 1)));
        ram(m, ram_0000_t028_jmp) = uint8_t(at);
        ram(m, ram_0000_t028_jmp + 1) = uint8_t(at >> 8);
        switch (id) {
        case 0x01: character(m, x, 0x00); break;
        case 0x02: character(m, x, 0x02); break;
        case 0x03: character(m, x, 0x04); break;
        case 0x04: character(m, x, 0x06); break;
        case 0x05: rock(m, x); break;
        case 0x06: boss_shape(m, x); break;
        case 0x07: debris(m, x); break;
        default: stop(m, x); break;   // (00 unused)
        }
    }
}

// sub_9181: the scene's screen drawn straight into VRAM (rendering off):
// both nametables' top cleared, their rows of the scene's tiles, the
// attributes, and the stage's blank spots.
void draw_scene_screen(Machine& m) {
    disable_nmi_and_rendering(m);
    ram(m, ram_scroll_X) = 0;
    ram(m, ram_scroll_Y) = 0;
    for (uint8_t page : {uint8_t(0x20), uint8_t(0x24)}) {   // sub_921C_clear_80h_ppu
        ram(m, ram_0000_t09B_ppu_hi) = page;
        m.read(0x2002);
        m.write(0x2006, page);
        m.write(0x2006, 0x00);
        for (int k = 0; k < 0x80; k++) m.write(0x2007, 0x00);
    }
    for (uint8_t page : {uint8_t(0x24), uint8_t(0x20)}) {   // sub_91CF: 24 rows from $80
        ram(m, ram_0007_t00C_ppu_hi) = page;
        m.read(0x2002);
        m.write(0x2006, page);
        ram(m, ram_0006_t004_ppu_lo) = 0x80;
        m.write(0x2006, 0x80);
        ram(m, ram_0008_t057_loop_counter) = 0x18;
        for (;;) {
            ram(m, ram_000D_t001) = 0x20;
            block_of(m);   // sub_91FE
            for (;;) {
                m.write(0x2007, block_tile(m));
                ram(m, ram_000C_t003)++;
                if (--ram(m, ram_000D_t001) == 0) break;
                if (ram(m, ram_000C_t003) == 0x04) {
                    ram(m, ram_000A_t01E)++;
                    ram(m, ram_000C_t003) = 0;
                }
            }
            if (--ram(m, ram_0008_t057_loop_counter) == 0) break;
            unsigned at = unsigned(ram(m, ram_0006_t004_ppu_lo) | ram(m, ram_0007_t00C_ppu_hi) << 8) + 0x20;
            ram(m, ram_0006_t004_ppu_lo) = uint8_t(at);
            ram(m, ram_0007_t00C_ppu_hi) = uint8_t(at >> 8);
        }
    }
    for (uint8_t page : {uint8_t(0x23), uint8_t(0x27)}) {   // sub_923C: the attributes from $C8
        ram(m, ram_0000_t08B_ppu_hi) = page;
        m.read(0x2002);
        m.write(0x2006, page);
        m.write(0x2006, 0xC8);
        for (ram(m, ram_0007_t011_loop_counter) = 0; ram(m, ram_0007_t011_loop_counter) != 0x38; ram(m, ram_0007_t011_loop_counter)++) {
            scene_blocks(m);
            ram(m, ram_0002_t01B_blk_data_index) = uint8_t(ram(m, ram_0007_t011_loop_counter) + 1);
            m.write(0x2007, attribute(m, false));
        }
    }
    m.write(0x2000, uint8_t((ram(m, ram_for_2000) & 0x67) | 0x04));
    for (uint8_t page : {uint8_t(0x20), uint8_t(0x24)}) {   // sub_9265_clear_certain_ppu_locations
        ram(m, ram_0000_t09C_ppu_hi) = page;
        uint8_t y = m.read(uint16_t(lbl::tbl_9296_offset + ram(m, ram_blk_id_hi)));
        while (m.read(uint16_t(lbl::tbl_929E + y)) != 0xFE) {
            m.read(0x2002);
            m.write(0x2006, m.read(uint16_t(lbl::tbl_929E + y)) | page);
            m.write(0x2006, m.read(uint16_t(lbl::tbl_929E + y + 1)));
            uint8_t n = m.read(uint16_t(lbl::tbl_929E + y + 2));
            do m.write(0x2007, 0x00);
            while (--n != 0);
            y = uint8_t(y + 3);
        }
    }
    set_2000(m);
}

}  // namespace game
