// Static screens (bank_FF.asm $EBB9-$EC76): whole nametables written
// straight to the PPU with rendering off (the title, maps, cutscenes,
// clearing): tbl_EC77_static_screen_data's lists, run-length coded:
//
//   $01-$7E n, tile   the tile n times
//   $81-$FE           (n & $7F) tiles follow
//   $7F lo, hi        a new PPU address
//   $FF               the end
//
// A list starts with its PPU address. sub_0x03EBF0_draw_screen draws one
// from $00/$01 at a given address.
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/hw.h"
#include "game/kernel.h"
#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t data(Machine& m, uint8_t y) {
    return m.read(uint16_t((ram(m, ram_0000_t000_data) | ram(m, ram_0000_t000_data + 1) << 8) + y));
}

// loc_EC17: the PPU address from the list.
void list_address(Machine& m) {
    m.read(hw::kPpuStatus);
    m.write(hw::kPpuAddr, data(m, 1));
    m.write(hw::kPpuAddr, data(m, 0));
    add_to_zp_pair(m, ram_0000_t000_data, 0x02);
}

// loc_EC2E_continue_reading_data: the list's runs up to its end.
void draw_runs(Machine& m) {
    for (;;) {
        uint8_t code = data(m, 0);
        if (code == 0xFF) {
            break;
        }
        if (code == 0x7F) {   // a new address
            add_to_zp_pair(m, ram_0000_t000_data, 0x01);
            list_address(m);
            continue;
        }
        if (code & 0x80) {   // literal tiles
            uint8_t n = code & 0x7F;
            ram(m, ram_0002_t013) = n;
            uint8_t y = 1;
            for (;;) {
                m.write(hw::kPpuData, data(m, y));
                if (y == n || ++y == 0) break;   // ($80: 255 tiles, as the 6502 loop wraps)
            }
            spend(m, 14 * n);
            add_to_zp_pair(m, ram_0000_t000_data, uint8_t(0x01 + n));
        } else {   // one tile, repeated (0: 256 times)
            ram(m, ram_0002_t014) = code;
            uint8_t tile = data(m, 1);
            uint8_t y = code;
            do m.write(hw::kPpuData, tile);
            while (--y);
            spend(m, 9 * (code ? code : 256));
            add_to_zp_pair(m, ram_0000_t000_data, 0x02);
        }
    }
    set_2000(m);
}

}  // namespace

// sub_EC04_draw_screen: list `screen` of tbl_EC77_static_screen_data, rendering off.
void draw_list(Machine& m, uint8_t screen) {
    ram(m, ram_0000_t000_data) = m.read(uint16_t(lbl::tbl_EC77_static_screen_data + screen));
    ram(m, ram_0000_t000_data + 1) = m.read(uint16_t(lbl::tbl_EC77_static_screen_data + screen + 1));
    disable_nmi_and_rendering(m);
    ram(m, ram_scroll_X) = 0;
    ram(m, ram_scroll_Y) = 0;
    list_address(m);
    draw_runs(m);
}

namespace {

// loc_EBDB_restore_prg_basnk
void restore_bank(Machine& m) {
    m.cpu.a = rc::nz(m.cpu, ram(m, ram_0022_prg_bank));
    prg_bankswitch(m, m.cpu.a);
}

}  // namespace

// sub_EBD5_draw_screen (sub_0x03EBE5_draw_screen): list `screen` from `bank`.
void draw_screen(Machine& m, uint8_t bank, uint8_t screen) {
    prg_bankswitch_saving_previous(m, bank);
    draw_list(m, screen);
    restore_bank(m);
}

// sub_EBFD_clear_nametables: list 0 (all four nametables blank), four-screen mapping.
void clear_nametables(Machine& m) {
    m.write(0x5105, 0xE4);
    draw_list(m, con_EC77_clear);
}

// sub_EBB9_draw_title_screen
void draw_title_screen(Machine& m) {
    stop_sound(m);
    clear_nametables(m);
    draw_screen(m, con_prg_bank + 0x84, con_EC77_title);
    write_ppu_data(m, con_98E4_05_bg_spr_pal);
    write_ppu_data(m, con_98E4_opening);
    write_ppu_data(m, con_98E4_26_password);
}

void draw_screen_at(Machine& m, uint8_t bank, uint16_t ppu_address) {
    uint8_t lo = uint8_t(ppu_address), hi = uint8_t(ppu_address >> 8);
    prg_bankswitch_saving_previous(m, bank);
    disable_nmi_and_rendering(m);
    ram(m, ram_scroll_Y) = 0;
    ram(m, ram_scroll_X) = 0;
    m.read(hw::kPpuStatus);
    m.write(hw::kPpuAddr, hi);
    m.write(hw::kPpuAddr, lo);
    draw_runs(m);
    restore_bank(m);
}

}  // namespace game
