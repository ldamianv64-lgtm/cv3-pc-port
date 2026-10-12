// Bank $98's game code (bank_98.asm $A190-$A2C0, $A3FE, $B2E5; the rest of
// the bank is the sound engine and bosses):
//
// - main script 0F's hidden sound test: up and down pick a tune
//   (tbl_A2C1_music, its name from tbl_A2DB_soundtrack_names), B plays it,
//   A stops it, Start leaves for the title screen;
// - the wave split's line offsets (ram_0782-07C1) growing;
// - six objects $8B in a ring (tbl_B31B/tbl_B321).
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t field, uint8_t x) { return m.ram[uint16_t(field + x)]; }

uint8_t& tune(Machine& m) { return ram(m, ram_0780); }

void name_address(Machine& m) {
    ram(m, ram_ppu_address_lo) = 0x2B;
    ram(m, ram_ppu_address_hi) = 0x23;
}

// sub_A240_clear_ppu_buffer: the name's 10 tiles blank.
void clear_name(Machine& m) {
    name_address(m);
    uint8_t x = open_record(m, con_buf_mode_01);
    for (int i = 0; i < 0x0A; i++) m.ram[uint16_t(ram_ppu_buffer + x++)] = 0;
    close_record(m, x);
}

// sub_A259_print_soundtrack_name
void print_name(Machine& m) {
    uint8_t y = uint8_t(tune(m) << 1);
    ram(m, ram_0008_t011_data) = m.read(uint16_t(lbl::tbl_A2DB_soundtrack_names + y));
    ram(m, ram_0008_t011_data + 1) = m.read(uint16_t(lbl::tbl_A2DB_soundtrack_names + y + 1));
    uint16_t name = uint16_t(ram(m, ram_0008_t011_data) | ram(m, ram_0008_t011_data + 1) << 8);
    name_address(m);
    uint8_t x = open_record(m, con_buf_mode_01);
    for (y = 0;; y++) {
        uint8_t tile = m.read(uint16_t(name + y));
        if (tile == 0xFF) break;
        m.ram[uint16_t(ram_ppu_buffer + x++)] = tile;
    }
    close_record(m, x);
}

// ofs_006_A1F7_02_hidden_sound_test: a frame of the menu (ram_006B $FF once left).
void menu(Machine& m) {
    uint8_t press = ram(m, ram_btn_press);
    if (press & con_btn_Start) {
        stop_sound(m);
        ram(m, ram_006B_subscript) = 0xFF;
        return;
    }
    if (press & (con_btn_Up | con_btn_Down)) {
        if (press & con_btn_Up) {
            if (--tune(m) & 0x80) tune(m) = 0;
        } else if (++tune(m) >= 0x19) {
            tune(m) = 0x19;
        }
        clear_name(m);
        return print_name(m);
    }
    if (press & con_btn_A) return stop_sound(m);
    if (press & con_btn_B) play_sound(m, m.read(uint16_t(lbl::tbl_A2C1_music + tune(m))));
}

// sub_A1DE: the menu's own steps: the first tune's name, a frame's wait, the menu.
void menu_step(Machine& m) {
    uint8_t k = ram(m, ram_006B_subscript);
    if (k == 0) print_name(m);
    if (k <= 1) {
        ram(m, ram_006B_subscript)++;
        return;
    }
    menu(m);
}

}  // namespace

// loc_0x0321A0 (main script 0F's sound test): the title's text cleared,
// the menu's screen (list $67), the menu, back to the title.
void sound_test(Machine& m) {
    uint8_t k = ram(m, ram_0019_subscript);
    switch (k) {
        case 0:
            map_dpcm_bank(m, kBankDpcm1);
            write_ppu_data(m, con_98E4_opening + 0x80);   // ($80 and up: zeros)
            write_ppu_data(m, con_98E4_26_password + 0x80);
            write_ppu_data(m, con_98E4_konami + 0x80);
            ram(m, ram_plr_anim_id) = 0;
            ram(m, ram_006B_subscript) = 0;
            tune(m) = 0;
            ram(m, ram_0019_subscript)++;
            return;
        case 1:
            write_ppu_data(m, con_98E4_67, con_prg_bank + 0x98);
            ram(m, ram_0019_subscript)++;
            return;
        case 2:
            menu_step(m);
            if (ram(m, ram_006B_subscript) & 0x80) ram(m, ram_0019_subscript)++;
            return;
        case 3:
            map_dpcm_bank(m, kBankDpcm2);
            ram(m, ram_006B_subscript) = 0;
            ram(m, ram_main_script) = con_0018_title_screen;
            ram(m, ram_0019_subscript) = 0x03;
            return;
    }
}

// sub_0x03240E: the wave's 16-bit offsets (ram_0782.., every $12 bytes
// mod $40) each grow by 4 more than the one before.
void wave_offsets(Machine& m) {
    ram(m, ram_0000_t054_lo) = 0;
    ram(m, ram_0001_t072_hi) = 0;
    uint8_t y = 0;
    do {
        ram(m, ram_0000_t054_lo) = adc(m, ram(m, ram_0000_t054_lo), 0x04, false);
        ram(m, ram_0001_t072_hi) = uint8_t(ram(m, ram_0001_t072_hi) + 0x00 + (m.cpu.c ? 1 : 0));
        ram(m, uint16_t(ram_0782 + y)) = adc(m, ram(m, uint16_t(ram_0782 + y)), ram(m, ram_0000_t054_lo), false);
        ram(m, uint16_t(ram_0783 + y)) = uint8_t(ram(m, uint16_t(ram_0783 + y)) + ram(m, ram_0001_t072_hi) + (m.cpu.c ? 1 : 0));
        y = uint8_t(y + 0x12) & 0x3F;
    } while (y != 0);
}

// sub_0x0332F5: six objects $8B (free slots of 1-$0C) at tbl_B31B/tbl_B321.
void six_objects(Machine& m) {
    for (int8_t y = 5; y >= 0; y--) {
        const uint8_t x = find_empty_slot(m);
        clear_object_state(m, x);
        obj(m, ram_obj_id, x) = 0x8B;
        obj(m, ram_obj_type, x) = con_obj_type_0E;
        obj(m, ram_obj_anim_id, x) = 0x50;
        obj(m, ram_obj_flags, x) = con_obj_flag_10 + con_obj_flag_20 + con_obj_flag_40;
        obj(m, ram_obj_spr_A, x) = 0x02;
        obj(m, ram_obj_ai_script, x) = 0x80;
        obj(m, ram_obj_pos_Y_lo, x) = m.read(uint16_t(lbl::tbl_B31B_pos_Y_lo + y));
        obj(m, ram_obj_pos_X_lo, x) = m.read(uint16_t(lbl::tbl_B321_pos_X_lo + y));
    }
}

}  // namespace game
