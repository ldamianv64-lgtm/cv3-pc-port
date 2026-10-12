// The scanline IRQ handlers (bank_82.asm tbl_0x005F41_irq_handlers): the
// screen splits. Each runs at its scanline (ram_irq_handler picks which),
// sets the scroll, nametable mapping or CHR banks for the screen below,
// arms the next split ($5203) and moves ram_irq_handler on, or ends the
// frame's splits.
//
// The original burns cycles before some writes so they land in hblank;
// here a split happens between scanlines, so those loops only count their
// cycles. Every PPU and mapper access is kept, in order.
#include "game/kernel.h"
#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }

// sub_0x03E011_garbage_loop_X / sub_0x03E015_garbage_loop_0F.
void wait(Machine& m, uint8_t x) {
    spend(m, 5 * (x ? x : 256) + 6);
}

void next(Machine& m) { ram(m, ram_irq_handler)++; }   // INC ram_irq_handler

void at(Machine& m, uint8_t line) { m.write(0x5203, line); }   // the next split

void vertical_mapping(Machine& m) { m.write(0x5105, 0x44); }   // sub_9FCB_set_vertical_nametable_mapping

void scroll(Machine& m, uint8_t x, uint8_t y) {   // the $2005 pair (after resetting the latch)
    m.read(0x2002);
    m.write(0x2005, x);
    m.write(0x2005, y);
}

// sub_A097: the playfield's scroll from the frame's copy of the camera
// (the nametable by the camera's screen and ram_0075).
void playfield(Machine& m) {
    wait(m, 0x03);
    ram(m, ram_0044_t003) = ram(m, ram_0075) & 0x01;
    uint8_t ctrl = uint8_t(((ram(m, ram_copy_cam_pos_hi) & 0x01) ^ ram(m, ram_0044_t003)) | 0xB0);
    scroll(m, ram(m, ram_copy_cam_pos_lo), 0x00);
    m.write(0x2000, ctrl);
}

void playfield_split(Machine& m) {   // sub_A097 + sub_9FCB + sub_0x03E37D
    playfield(m);
    vertical_mapping(m);
    chr_5126_5129_512A(m);
}

void address(Machine& m, uint8_t hi, uint8_t lo) {   // $2002 then the $2006 pair
    m.read(0x2002);
    m.write(0x2006, hi);
    m.write(0x2006, lo);
}

// sub_9F8D: (areas $4x) the background's animated CHR bank: the next of
// its list (tbl_9FBD) every ram_0781 frames.
void animate_chr(Machine& m) {
    if (--ram(m, ram_0781) != 0) return;
    uint16_t list = uint16_t(m.read(uint16_t(lbl::tbl_9FBD_chr_banks + ((ram(m, ram_007D) & 0x0F) << 1))) |
                             m.read(uint16_t(lbl::tbl_9FBD_chr_banks + ((ram(m, ram_007D) & 0x0F) << 1) + 1)) << 8);
    ram(m, ram_0044_t000_data) = uint8_t(list);
    ram(m, ram_0044_t000_data + 1) = uint8_t(list >> 8);
    ram(m, ram_0781) = m.read(list);
    uint8_t y = uint8_t(ram(m, ram_0780) + 1);
    uint8_t bank;
    while ((bank = m.read(uint16_t(list + y))) == 0xFF) y = 0x01;
    ram(m, ram_chr_bank______5129) = bank;
    ram(m, ram_0780) = y;
}

bool area_4x(Machine& m) { return (ram(m, ram_007D) & 0xF0) == 0x40; }

// sub_A0DD: the next band's scroll (ram_0783 by band).
void band_scroll(Machine& m) {
    unsigned x = ram(m, ram_copy_cam_pos_lo) + ram(m, ram_0783 + ram(m, ram_0780));
    ram(m, ram_00D5_scroll_X) = uint8_t(x);
    ram(m, ram_00D6_useless) = uint8_t(ram(m, ram_copy_cam_pos_hi) + (x >> 8));
}

// sub_A307: (the elevator's) the player kept on the screen with the
// moving background (weapon slot's position and speed).
void carried(Machine& m) {
    const uint8_t w = con_obj_index_weapon;
    ram(m, ram_plr_flags) = con_obj_flag_00;
    uint8_t base = ram(m, ram_05C1_wpn + w);
    uint8_t speed = ram(m, ram_wpn_spd_X_lo + w);
    if (speed & 0x80) {
        ram(m, ram_plr_pos_X_lo) = base;
        return;
    }
    unsigned px;
    bool off;
    if (ram(m, ram_061D_wpn_damage + w) != 0) {
        px = uint8_t(base - speed);
        off = base < speed || px < 0x08;
    } else {
        px = base + speed;
        off = px > 0xFF || uint8_t(px) >= 0xF8;
    }
    if (off)
        ram(m, ram_plr_flags) = con_obj_flag_not_visible;
    else
        ram(m, ram_plr_pos_X_lo) = uint8_t(px);
}

void flip_weapon_bit(Machine& m) {
    ram(m, ram_061D_wpn_damage + con_obj_index_weapon) ^= 0x01;
}

uint8_t weapon_line(Machine& m) {
    const uint8_t w = con_obj_index_weapon;
    return uint8_t(ram(m, ram_wpn_config + w) - ram(m, ram_061D_wpn_damage + w));
}

// sub_A527_prepare_chr_banks: background banks set k (tbl_A550).
void bg_set(Machine& m, uint8_t k) {
    uint16_t at = uint16_t(lbl::tbl_A550_chr_banks + uint8_t(k << 2));
    ram(m, ram_chr_bank_5124_5128) = m.read(at);
    ram(m, ram_chr_bank______5129) = m.read(uint16_t(at + 1));
    ram(m, ram_chr_bank_5126_512A) = m.read(uint16_t(at + 2));
    ram(m, ram_chr_bank_5127_512B) = m.read(uint16_t(at + 3));
}

// --- The handlers --------------------------------------------------------------------------

void h01(Machine& m) {   // A0BC: the status bar's end: the playfield
    playfield_split(m);
    if (area_4x(m))
        animate_chr(m);
    else if (ram(m, ram_00B0_oam_flag) != 0)
        chr_sprite_banks(m);
    disable_and_exit_irq(m);
}

void h02(Machine& m) {   // A0EF: the playfield, then bands scrolling apart (tbl_A11D bands)
    playfield(m);
    vertical_mapping(m);
    m.write(0x5105, 0x44);
    m.write(0x5105, 0x44);
    chr_5126_5129_512A(m);
    at(m, ram(m, ram_0089_scanline));
    ram(m, ram_0780) = m.read(uint16_t(lbl::tbl_A11D + (ram(m, ram_007D) & 0x0F)));
    band_scroll(m);
    ram(m, ram_scanline) = uint8_t(0x04 + ram(m, ram_0089_scanline));
    next(m);
    exit_irq(m);
}

void band(Machine& m) {   // loc_A144: the next band, 4 lines on, until the last
    m.write(0x5105, 0x00);
    at(m, ram(m, ram_scanline));
    ram(m, ram_0780) -= 2;
    if (ram(m, ram_0780) == 0) {
        ram(m, ram_irq_handler) = con_irq_2D;
        return exit_irq(m);
    }
    ram(m, ram_scanline) = uint8_t(0x04 + ram(m, ram_scanline));
    band_scroll(m);
    exit_irq(m);
}

void h03(Machine& m) {   // A12F
    wait(m, 0x01);
    scroll(m, ram(m, ram_00D5_scroll_X), 0x00);   // sub_A121_set_scroll
    next(m);
    band(m);
}

void h04(Machine& m) {   // A13C
    wait(m, 0x01);
    scroll(m, ram(m, ram_00D5_scroll_X), 0x00);
    band(m);
}

void h05(Machine& m) {   // A179 (0B): the floor's split a tile row on
    at(m, ram(m, ram_0089_scanline));
    unsigned a = ((ram(m, ram_copy_cam_pos_lo) & 0x07) ^ 0x07) + 0x03;
    ram(m, ram_scanline) = uint8_t(a + ram(m, ram_0089_scanline) + (a >> 8));
    next(m);
    exit_irq(m);
}

void h06(Machine& m) {   // A190 (0C): blank background banks, the vertical scroll's row
    at(m, ram(m, ram_scanline));
    wait(m, 0x0C);
    chr_bg_7F(m);
    m.write(0x5105, 0x55);
    unsigned a = (ram(m, ram_copy_cam_pos_lo) & 0x07) + 0x01;
    ram(m, ram_scanline) = uint8_t(a + ram(m, ram_scanline) + (a >> 8));
    uint8_t lo = ram(m, ram_copy_cam_pos_lo);
    ram(m, ram_copy_cam_pos_lo) = uint8_t(lo << 2);
    ram(m, ram_copy_cam_pos_hi) = uint8_t((lo >> 6) + 0x28);
    next(m);
    exit_irq(m);
}

void h07(Machine& m) {   // A1BF: the nametable row by address
    at(m, ram(m, ram_scanline));
    wait(m, 0x02);
    address(m, ram(m, ram_copy_cam_pos_hi), ram(m, ram_copy_cam_pos_lo));
    m.write(0x2005, 0x00);
    m.write(0x2005, 0x00);
    m.write(0x2000, 0xB0);
    next(m);
    exit_irq(m);
}

void h08(Machine& m) {   // A1E8: the background banks back
    wait(m, 0x01);
    uint8_t a = ram(m, ram_chr_bank______5129);
    uint8_t y = ram(m, ram_chr_bank_5126_512A);
    uint8_t x = ram(m, ram_chr_bank_5124_5128);
    m.write(0x5129, a);
    m.write(0x512A, y);
    m.write(0x5128, x);
    uint8_t b = ram(m, ram_chr_bank_5127_512B);
    m.write(0x512B, b);
    m.write(0x5127, b);
    m.write(0x5124, x);
    m.write(0x5126, y);
    chr_sprite_5122_5123_5125(m);
    if (area_4x(m)) animate_chr(m);
    disable_and_exit_irq(m);
}

void h09(Machine& m) {   // A274: the elevator: the playfield and the moving floor's line
    playfield_split(m);
    at(m, ram(m, ram_0089_scanline));
    carried(m);
    if (ram(m, ram_next_irq_handler) == con_irq_09) ram(m, ram_0042_scanline) = weapon_line(m);
    flip_weapon_bit(m);
    next(m);
    exit_irq(m);
}

void h0A(Machine& m) {   // A2A1 (0F): the sprite banks flickered blank and back
    for (int y = 5; y != 0; y--) {
        for (int k = 0; k < 4; k++) {
            chr_sprite_7F_5120_5121(m);
            wait(m, 0x0F);
            chr_sprite_5120_5121(m);
            if (k < 3) wait(m, 0x0F);
        }
        spend(m, 5 * 0x10 + 4);
    }
    disable_and_exit_irq(m);
}

void h0D(Machine& m) {   // A21E
    at(m, ram(m, ram_scanline));
    wait(m, 0x01);
    address(m, ram(m, ram_copy_cam_pos_hi), ram(m, ram_copy_cam_pos_lo));
    m.write(0x2005, 0x00);
    m.write(0x2005, 0x00);
    m.write(0x2000, 0xB0);
    ram(m, ram_scanline) = ram(m, ram_007C_scanline);
    next(m);
    exit_irq(m);
}

void h0E(Machine& m) {   // A24B
    wait(m, 0x01);
    chr_sprite_5122_5123_5125(m);
    chr_5124_to_512B(m);
    at(m, ram(m, ram_scanline));
    carried(m);
    ram(m, ram_007C_scanline) = weapon_line(m);
    flip_weapon_bit(m);
    next(m);
    exit_irq(m);
}

void h10(Machine& m) {   // A2DC
    playfield_split(m);
    chr_sprite_5120_5121(m);
    at(m, ram(m, ram_0089_scanline));
    next(m);
    exit_irq(m);
}

void h11(Machine& m) {   // A2F2
    chr_sprite_7F_5120_5121(m);
    disable_and_exit_irq(m);
}

void h12(Machine& m) {   // A2F8
    playfield_split(m);
    chr_sprite_5120_5121(m);
    disable_and_exit_irq(m);
}

void h13(Machine& m) {   // A345 (24): the playfield; areas x0 / x1 cycle a CHR bank every 6 frames
    playfield_split(m);
    at(m, ram(m, ram_0089_scanline));
    uint8_t area = ram(m, ram_007D) & 0x0F;
    if (area < 0x02 && ++ram(m, ram_0781) >= 0x06) {
        ram(m, ram_0781) = 0;
        uint8_t y = uint8_t(ram(m, ram_0780) + 1);
        if (y >= 0x03) y = 0;
        ram(m, ram_0780) = y;
        uint8_t bank = m.read(uint16_t(lbl::tbl_A390_chr_bank + y));
        ram(m, ram_chr_bank______5129) = bank;
        ram(m, ram_chr_bank_5125_____) = bank;
    }
    ram(m, ram_scanline) = uint8_t(m.read(uint16_t(lbl::tbl_A393 + area)) + ram(m, ram_0089_scanline));
    next(m);
    exit_irq(m);
}

void blank_sprites_half(Machine& m) {   // bra_A3C6: every other frame
    if (ram(m, ram_frm_cnt) & 0x01) chr_sprite_7F_5120_5123(m);
    next(m);
    exit_irq(m);
}

void h14(Machine& m) {   // A39B (25)
    at(m, ram(m, ram_scanline));
    ram(m, ram_scanline) = uint8_t(ram(m, ram_scanline) + 0x40);
    uint8_t area = ram(m, ram_007D) & 0x0F;
    if (area < 0x02) return blank_sprites_half(m);
    if (m.read(uint16_t(lbl::tbl_A3D4 + uint8_t(area - 2))) != ram(m, ram_cam_pos_hi) && (ram(m, ram_frm_cnt) & 0x03))
        chr_sprite_7F_5120_5123(m);
    next(m);
    exit_irq(m);
}

void h27(Machine& m) {   // A3C1
    at(m, ram(m, ram_scanline));
    blank_sprites_half(m);
}

void h26(Machine& m) {   // A3DA
    at(m, ram(m, ram_scanline));
    chr_sprite_banks(m);
    ram(m, ram_scanline) = uint8_t(ram(m, ram_scanline) + 0x30);
    next(m);
    exit_irq(m);
}

void h15(Machine& m) {   // A3EE (28)
    chr_sprite_banks(m);
    disable_and_exit_irq(m);
}

void h16(Machine& m) {   // A05A: the screen shaking (ram_07ED lines late)
    uint8_t lines = ram(m, ram_07ED);
    if (lines != 0) {
        chr_bg_7F(m);
        for (uint8_t y = lines; y != 0; y--) {
            ram(m, ram_0044_t002_garbage_loop_cnt) = 0;   // (counted down from $0B)
            spend(m, 0x0B * 8 + 8);
        }
    }
    address(m, 0x20, 0xC0);
    m.read(0x2002);
    m.write(0x2005, 0x00);
    m.write(0x2000, uint8_t(((ram(m, ram_cam_pos_hi) ^ ram(m, ram_0075)) & 0x01) | ram(m, ram_for_2000)));
    chr_5124_to_512B(m);
    disable_and_exit_irq(m);
}

void h17(Machine& m) {   // A00D
    playfield_split(m);
    chr_sprite_banks(m);
    at(m, ram(m, ram_0089_scanline));
    next(m);
    exit_irq(m);
}

void h18(Machine& m) {   // A023
    spend(m, 0x12 * 5);
    uint8_t ctrl = uint8_t((ram(m, ram_copy_cam_pos_hi) & 0x01) | 0xB0);
    address(m, 0x29, 0x00);
    m.write(0x2005, ram(m, ram_copy_cam_pos_lo));
    m.write(0x2005, 0x00);
    m.write(0x2000, ctrl);
    m.write(0x5105, 0xA4);
    if (!(ram(m, ram_frm_cnt) & 0x01)) chr_sprite_7F_5120_5123(m);
    disable_and_exit_irq(m);
}

void h19(Machine& m) {   // 9FD9
    m.read(0x2002);
    m.write(0x2006, ram(m, ram_078D));
    m.write(0x2006, ram(m, ram_078C));
    m.write(0x2005, ram(m, ram_078A));
    m.write(0x2005, 0x00);
    m.write(0x2000, ram(m, ram_078B));
    ram(m, ram_chr_bank______5129) = con__chr_bank + 0x7C;
    ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x7D;
    chr_5126_5129_512A(m);
    ram(m, ram_chr_bank______5129) = con__chr_bank + 0x75;
    ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x76;
    disable_and_exit_irq(m);
}

void h1A(Machine& m) {   // A3F4: the splits of ram_0782 (tbl_A41A)
    at(m, ram(m, ram_0089_scanline));
    uint8_t y = ram(m, ram_0789) = ram(m, ram_0782);
    ram(m, ram_irq_handler) = m.read(uint16_t(lbl::tbl_A41A_irq_handlers + y));
    ram(m, ram_078A) = uint8_t(ram(m, ram_0783) + ram(m, ram_0089_scanline));
    ram(m, ram_078B) = uint8_t(ram(m, ram_0784) + ram(m, ram_078A));
    exit_irq(m);
}

void fixed_bg_2(Machine& m) {   // sub_A45E_write_fixed_chr_banks_2
    m.write(0x5128, con__chr_bank + 0x74);
    m.write(0x512B, con__chr_bank + 0x77);
    m.write(0x5129, con__chr_bank + 0x75);
    m.write(0x512A, con__chr_bank + 0x76);
}

void fixed_bg_1(Machine& m) {   // sub_A473_write_fixed_chr_banks_1
    m.write(0x5128, con__chr_bank + 0x78);
    m.write(0x512B, con__chr_bank + 0x7A);
    m.write(0x5129, con__chr_bank + 0x4F);
    m.write(0x512A, con__chr_bank + 0x79);
}

void h1B(Machine& m) {   // A41D
    at(m, ram(m, ram_078A));
    fixed_bg_2(m);
    ram(m, ram_irq_handler) = m.read(uint16_t(lbl::tbl_A431_irq_handlers + ram(m, ram_0789)));
    exit_irq(m);
}

void h1C(Machine& m) {   // A434
    spend(m, 0x11 * 5);
    m.write(0x2000, ram(m, ram_for_2000) ^ 0x01);
    fixed_bg_1(m);
    at(m, ram(m, ram_0789) == 0x01 ? ram(m, ram_078B) : ram(m, ram_078A));
    next(m);
    exit_irq(m);
}

void h1D(Machine& m) {   // A458
    chr_bg_7F(m);
    disable_and_exit_irq(m);
}

void h1E(Machine& m) {   // A488 (21)
    at(m, ram(m, ram_0089_scanline));
    ram(m, ram_0789) = uint8_t(ram(m, ram_078E_scroll_X) + ram(m, ram_0089_scanline));
    ram(m, ram_078B) = ram(m, ram_0790);
    ram(m, ram_078A) = ram(m, ram_078F);
    if (ram(m, ram_0793) != 0) {   // sub_A53F_prepare_chr_banks
        ram(m, ram_chr_bank_5124_5128) = con__chr_bank + 0x41;
        ram(m, ram_chr_bank______5129) = con__chr_bank + 0x3E;
        ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x3F;
        ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x6F;
    } else {
        ram(m, ram_0792) = ram(m, ram_0786);
        bg_set(m, ram(m, ram_0786));
    }
    chr_5124_to_512B(m);
    if (ram(m, ram_078A) != 0) return disable_and_exit_irq(m);
    next(m);
    exit_irq(m);
}

void h1F(Machine& m) {   // A4C8
    at(m, ram(m, ram_0789));
    bg_set(m, uint8_t(ram(m, ram_0792) + 1));
    chr_5124_to_512B(m);
    if (ram(m, ram_078B) != 0) return disable_and_exit_irq(m);
    next(m);
    exit_irq(m);
}

void h20(Machine& m) {   // A4E6
    bg_set(m, uint8_t(ram(m, ram_0792) + 2));
    chr_5124_to_512B(m);
    ram(m, ram_chr_bank_5124_5128) = con__chr_bank + 0x7F;
    ram(m, ram_chr_bank______5129) = con__chr_bank + 0x7F;
    ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x7F;
    ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x7F;
    disable_and_exit_irq(m);
}

void h22(Machine& m) {   // A501 (unused): the intro's clouds, a band of lines each
    for (uint8_t x = 0x08; x != 0x49; x++) {
        m.read(0x2002);
        m.write(0x2005, ram(m, ram_0794 + (x >> 3)));
        m.write(0x2005, 0x00);
        ram(m, ram_0044_t004_garbage_loop_cnt) = 0;
        spend(m, 9 * 8);
    }
    disable_and_exit_irq(m);
}

void h23(Machine& m) {   // 9FD1
    m.write(0x5122, con__chr_bank + 0x7F);
    disable_and_exit_irq(m);
}

void h29(Machine& m) {   // A578
    at(m, ram(m, ram_0089_scanline));
    for (int x = 7; x >= 0; x--) ram(m, uint16_t(ram_0789 + x)) = ram(m, uint16_t(ram_0782 + x));
    ram(m, ram_078A) = uint8_t(ram(m, ram_078A) + ram(m, ram_0089_scanline));
    ram(m, ram_078B) = uint8_t(ram(m, ram_078B) + ram(m, ram_078A));
    next(m);
    exit_irq(m);
}

void h2A(Machine& m) {   // A5A0
    at(m, ram(m, ram_078A));
    m.write(0x5105, 0x55);
    wait(m, 0x05);
    address(m, ram(m, ram_078D), ram(m, ram_078C));
    m.write(0x2005, ram(m, ram_078E_scroll_X));
    m.write(0x2005, 0x00);
    chr_bg_7F(m);
    next(m);
    exit_irq(m);
}

void h2B(Machine& m) {   // A5D2
    at(m, ram(m, ram_078B));
    wait(m, 0x0C);
    chr_5124_to_512B(m);
    next(m);
    exit_irq(m);
}

void h2C(Machine& m) {   // A5E5
    wait(m, 0x14);
    m.write(0x5105, 0x44);
    address(m, 0x23, 0x00);
    m.write(0x2005, 0x00);
    m.write(0x2005, 0x00);
    m.write(0x2000, 0xB0);
    disable_and_exit_irq(m);
}

void h2D(Machine& m) {   // A16A
    playfield(m);
    vertical_mapping(m);
    m.write(0x5105, 0x44);
    m.write(0x5105, 0x44);
    disable_and_exit_irq(m);
}

using Handler = void (*)(Machine&);

constexpr Handler kHandlers[0x2E] = {
    disable_and_exit_irq, h01, h02, h03, h04, h05, h06, h07, h08, h09, h0A, h05, h06, h0D, h0E, h0A,
    h10, h11, h12, h13, h14, h15, h16, h17, h18, h19, h1A, h1B, h1C, h1D, h1E, h1F,
    h20, h1E, h22, h23, h13, h14, h26, h27, h15, h29, h2A, h2B, h2C, h2D,
};

}  // namespace

bool run_irq_handler(Machine& m, uint8_t handler) {
    if (handler >= 0x2E) return false;
    kHandlers[handler](m);
    return true;
}

}  // namespace game
