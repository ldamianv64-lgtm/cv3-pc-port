// Bank $9C's routines that other code calls from outside the player's
// frame (bank_9C.asm): the level timer, losing a life, stair steps, the
// climbing animation, the splash, the player's place when the room or the
// camera changes, the background tint behind some rooms, the stage music.
//
// player.cpp and the player_*.cpp files have the player's own copies;
// these are the entry points the fixed bank's trampolines and the
// gameplay state machine reach, with the registers and flags they leave.
#include "game/kernel.h"
#include "game/player.h"
#include "game/player_internal.h"
#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }

}  // namespace

// sub_0x03897E_decrease_lives (BCD)
void decrease_lives(Machine& m) {
    ram(m, ram_0001_t004_lives_ones) = ram(m, ram_lives) & 0x0F;
    ram(m, ram_0002_t01E_lives_tens) = ram(m, ram_lives) & 0xF0;
    uint8_t ones = uint8_t(ram(m, ram_0001_t004_lives_ones) - 0x01);
    if (ones & 0x80) {   // a ten borrowed
        ram(m, ram_0001_t004_lives_ones) = uint8_t(ones - 0x06);
        ram(m, ram_0002_t01E_lives_tens) = uint8_t(ram(m, ram_0002_t01E_lives_tens) - 0x10);
        ones = ram(m, ram_0001_t004_lives_ones) & 0x0F;
    }
    m.cpu.a = rc::nz(m.cpu, uint8_t(ones | ram(m, ram_0002_t01E_lives_tens)));
    ram(m, ram_lives) = m.cpu.a;
}

// sub_0x0389B3_decrease_blk_timer: the level timer (BCD, 4 digits) down by one.
void decrease_timer(Machine& m) {
    ram(m, ram_0001_t001_blk_timer_0xx_ones) = ram(m, ram_blk_timer_0xx) & 0x0F;
    ram(m, ram_0002_t016_blk_timer_0xx_tens) = ram(m, ram_blk_timer_0xx) & 0xF0;
    ram(m, ram_0003_t002_blk_timer_x00_ones) = ram(m, ram_blk_timer_x00) & 0x0F;
    ram(m, ram_0004_t006_blk_timer_x00_tens) = ram(m, ram_blk_timer_x00) & 0xF0;
    // sub_89CF_decrease_timer
    uint8_t& ones = ram(m, ram_0001_t001_blk_timer_0xx_ones);
    ones = sbc(m, ones, 0x01, true);
    if (!m.cpu.c) {
        ones = uint8_t(ones - 0x06);
        uint8_t& tens = ram(m, ram_0002_t016_blk_timer_0xx_tens);
        tens = sbc(m, tens, 0x10, true);
        if (!m.cpu.c) {
            tens = uint8_t(tens - 0x60);
            uint8_t& hundreds = ram(m, ram_0003_t002_blk_timer_x00_ones);
            hundreds = sbc(m, hundreds, 0x01, true);
            if (!m.cpu.c) {
                hundreds = sbc(m, hundreds, 0x06, true);
                ram(m, ram_0004_t006_blk_timer_x00_tens) = sbc(m, ram(m, ram_0004_t006_blk_timer_x00_tens), 0x10, true);
            }
        }
    }
    ram(m, ram_blk_timer_0xx) = uint8_t((ram(m, ram_0001_t001_blk_timer_0xx_ones) & 0x0F) | ram(m, ram_0002_t016_blk_timer_0xx_tens));
    m.cpu.a = rc::nz(m.cpu, uint8_t((ram(m, ram_0003_t002_blk_timer_x00_ones) & 0x0F) | ram(m, ram_0004_t006_blk_timer_x00_tens)));
    ram(m, ram_blk_timer_x00) = m.cpu.a;
}

// loc_9BAF (X = the climbing frame, Y = the speeds' offset in tbl_9BDC_speed): a stair step.
void stair_step(Machine& m, uint8_t frame, uint8_t y) {
    ram(m, ram_plr_anim_cnt) = frame;
    ram(m, ram_plr_spd_X_lo) = m.read(uint16_t(lbl::tbl_9BDC_speed + y));
    ram(m, ram_plr_spd_X_fr) = m.read(uint16_t(lbl::tbl_9BDC_speed + y + 1));
    ram(m, ram_plr_spd_Y_lo) = m.read(uint16_t(lbl::tbl_9BDC_speed + y + 2));
    ram(m, ram_plr_spd_Y_fr) = m.read(uint16_t(lbl::tbl_9BDC_speed + y + 3));
    ram(m, ram_plr_anim_timer) = 0x01;
    ram(m, ram_061D_plr) = m.read(lbl::tbl_9BDB_0F);
    m.cpu.a = rc::nz(m.cpu, con_plr_state_move_on_stairs);
    ram(m, ram_plr_state) = m.cpu.a;
}

// loc_9B8E (up) / loc_9B9A (down): facing the way the stairs go.
void step_up_or_down(Machine& m, bool up) {
    ram(m, ram_plr_facing) = up ? ram(m, ram_05EF_plr) : ram(m, ram_05EF_plr) ^ 0x01;
    uint8_t y = up ? 0x08 : 0x00;
    if (ram(m, ram_plr_facing) != 0) y = uint8_t(y + 4);
    stair_step(m, up ? 0x02 : 0x00, y);
}

// sub_0x039AC0: the climbing animation's next frame (tbl_9BEC; Grant's tbl_9BF4).
void climb_frame(Machine& m) {
    uint16_t table = ram(m, ram_plr_id) == con_player_Grant ? lbl::tbl_9BF4 : lbl::tbl_9BEC;
    uint8_t y = uint8_t(ram(m, ram_plr_anim_cnt) << 1);
    ram(m, ram_plr_anim_id) = m.read(uint16_t(table + y));
    ram(m, ram_plr_anim_timer) = m.read(uint16_t(table + y + 1));
    ++ram(m, ram_plr_anim_cnt);
}

// sub_0x038539 (sub_852D): sprite priority bit 5 (behind the background)
// in states outside tbl_8561 and between the heights of the room's band (tbl_8568).
void behind_background(Machine& m) {
    uint8_t y = 0;
    for (;;) {
        uint8_t state = m.read(uint16_t(lbl::tbl_8561_plr_state + y));
        if (state == 0xFF) break;
        y++;
        if (state == ram(m, ram_plr_state)) {
            ram(m, ram_plr_spr_A) &= ~0x20;
            return;
        }
    }
    y = uint8_t((ram(m, ram_007D) & 0x0F) << 1);
    uint8_t py = ram(m, ram_plr_pos_Y_lo);
    uint8_t top = m.read(uint16_t(lbl::tbl_8568_pos_Y_lo + y)), bottom = m.read(uint16_t(lbl::tbl_8568_pos_Y_lo + y + 1));
    if (py < top || py >= bottom) {
        ram(m, ram_plr_spr_A) &= ~0x20;
        return;
    }
    ram(m, ram_plr_spr_A) |= 0x20;
}

// sub_0x038580: in self-scrolling rooms the player (and ram_00D3) move with the camera.
void ride_auto_scroll(Machine& m) {
    if (ram(m, ram_blk_scroll_type) < 0x82) return;
    ram(m, ram_plr_pos_Y_lo) = uint8_t(ram(m, ram_plr_pos_Y_lo) + ram(m, ram_006E_cam_speed));
    ram(m, ram_00D3_pos_Y_lo) = uint8_t(ram(m, ram_00D3_pos_Y_lo) + ram(m, ram_006E_cam_speed));
}

// sub_0x038598: a horizontal room entered past its ends: the camera at the
// end (0 or screen ram_0071), the player's x on the screen kept.
void camera_to_room_end(Machine& m) {
    if (ram(m, ram_blk_scroll_type) & 0x80) return;
    uint8_t hi = ram(m, ram_cam_pos_hi);
    if (!(hi & 0x80) && hi != ram(m, ram_0071_blk_config_cam_pos_hi)) return;
    ram(m, ram_plr_pos_X_lo) = uint8_t(ram(m, ram_cam_pos_lo) + ram(m, ram_plr_pos_X_lo));
    ram(m, ram_cam_pos_hi) = (hi & 0x80) ? 0x00 : ram(m, ram_0071_blk_config_cam_pos_hi);
    ram(m, ram_cam_pos_lo) = 0;
    ram(m, ram_0058) = 0;
}

// sub_0x0385C8: off the stairs between rooms (state 16): the player placed
// by the way it climbs (tbl_861A_position: by the rooms' kinds, up or
// down, the stairs' side) and its character (tbl_8632_position).
void place_after_stairs(Machine& m) {
    ram(m, ram_0058) = 0;
    if (ram(m, ram_plr_state) != con_plr_state_16) return;
    uint8_t x = 0x00;
    if (ram(m, ram_blk_scroll_type) & 0x80) x = 0x08;
    else if (ram(m, ram_prev_blk_scroll_type) & 0x80) x = 0x10;
    if (!(ram(m, ram_plr_spd_Y_lo) & 0x80)) x = uint8_t(x + 4);
    if (ram(m, ram_05EF_plr) != 0) x = uint8_t(x + 2);
    ram(m, ram_plr_pos_X_lo) = uint8_t(m.read(uint16_t(lbl::tbl_861A_position + x)) + ram(m, ram_plr_pos_X_lo));
    ram(m, ram_plr_pos_Y_lo) = m.read(uint16_t(lbl::tbl_861A_position + x + 1));
    m.cpu.y = ram(m, ram_plr_id);
    uint8_t shift = m.read(uint16_t(lbl::tbl_8632_position + m.cpu.y));
    ram(m, ram_plr_pos_Y_lo) = uint8_t(shift + ram(m, ram_plr_pos_Y_lo));
    m.cpu.x = ram(m, ram_05EF_plr);
    if (m.cpu.x != 0) ram(m, ram_plr_pos_X_lo) = uint8_t(ram(m, ram_plr_pos_X_lo) + shift);
    else ram(m, ram_plr_pos_X_lo) = uint8_t(ram(m, ram_plr_pos_X_lo) - shift);
}

// sub_0x038652: the camera centered on the player (x $80) as far as the
// room allows; vertical rooms only add the camera's x.
void center_camera(Machine& m) {
    auto set = [&](uint8_t lo) {   // bra_8672
        ram(m, ram_cam_pos_lo) = lo;
        ram(m, ram_plr_pos_X_lo) = 0x80;
    };
    if (ram(m, ram_blk_scroll_type) & 0x80) {
        if (ram(m, ram_cam_pos_lo) != 0) ram(m, ram_plr_pos_X_lo) = uint8_t(ram(m, ram_cam_pos_lo) + ram(m, ram_plr_pos_X_lo));
        return;
    }
    uint8_t px = ram(m, ram_plr_pos_X_lo);
    if (!(px & 0x80)) {   // left of center: the camera back
        if ((ram(m, ram_cam_pos_lo) | ram(m, ram_cam_pos_hi)) == 0) return;
        ram(m, ram_0008_t03E) = uint8_t(0x80 - px);
        uint8_t lo = sbc(m, ram(m, ram_cam_pos_lo), ram(m, ram_0008_t03E), true);
        if (m.cpu.c) return set(lo);
        uint8_t hi = uint8_t(ram(m, ram_cam_pos_hi) - 1);
        if (!(hi & 0x80)) {
            ram(m, ram_cam_pos_hi) = hi;
            return set(lo);
        }
        ram(m, ram_plr_pos_X_lo) = adc(m, lo, 0x80, false);
        ram(m, ram_cam_pos_lo) = 0;
        return;
    }
    if (ram(m, ram_cam_pos_hi) == ram(m, ram_0071_blk_config_cam_pos_hi)) return;
    uint8_t d = uint8_t(px - 0x80);
    if (d == 0) return;
    ram(m, ram_0008_t03F) = d;
    uint8_t lo = adc(m, ram(m, ram_cam_pos_lo), d, false);
    if (!m.cpu.c) return set(lo);
    uint8_t hi = uint8_t(ram(m, ram_cam_pos_hi) + 1);
    if (hi != ram(m, ram_0071_blk_config_cam_pos_hi)) {
        ram(m, ram_cam_pos_hi) = hi;
        return set(lo);
    }
    ram(m, ram_plr_pos_X_lo) = adc(m, lo, 0x80, false);
    ram(m, ram_cam_pos_hi) = hi;
    ram(m, ram_cam_pos_lo) = 0;
}

// loc_0x03BC39: the stage's music, once (tbl_BC45_music; the Final Clock
// Tower's room 2 its own).
void stage_music(Machine& m) {
    if (ram(m, ram_0074_flag) != 0) return;
    ram(m, ram_0074_flag)++;
    uint8_t y = ram(m, ram_blk_id_hi);
    if (y == 0x0E && ram(m, ram_blk_id_lo) == 0x02) y++;
    play_sound(m, m.read(uint16_t(lbl::tbl_BC45_music + y)));
}

// sub_8C58: a splash: three drowning bubbles (object 0C, slots $14-$16;
// tbl_8CC9's places and speeds, a set by the frame from tbl_8CBD_offset).
void drowning_splash(Machine& m) {
    play_sound(m, con_sfx_water_splash_2);
    ram(m, ram_0000_t0C3) = ram(m, ram_frm_cnt) & 0x03;
    ram(m, ram_000F_t012) = uint8_t(uint8_t(ram(m, ram_0000_t0C3) << 1) + ram(m, ram_0000_t0C3));
    for (uint8_t x = 0x14; x < 0x17; x++) {
        uint8_t k = m.read(uint16_t(lbl::tbl_8CBD_offset + ram(m, ram_000F_t012)));
        ram(m, ram_0000_t0C4) = uint8_t(k << 1);
        uint8_t y = uint8_t(uint8_t(k << 2) + ram(m, ram_0000_t0C4));
        ram(m, uint16_t(ram_obj_pos_X_lo + x)) = uint8_t(m.read(uint16_t(lbl::tbl_8CC9 + y)) + ram(m, ram_plr_pos_X_lo));
        uint8_t py = uint8_t(m.read(uint16_t(lbl::tbl_8CC9 + y + 1)) + ram(m, ram_plr_pos_Y_lo));
        ram(m, uint16_t(ram_obj_pos_Y_lo + x)) = uint8_t(py - 0x0C);
        ram(m, uint16_t(ram_obj_spd_X_lo + x)) = m.read(uint16_t(lbl::tbl_8CC9 + y + 2));
        ram(m, uint16_t(ram_obj_spd_X_fr + x)) = m.read(uint16_t(lbl::tbl_8CC9 + y + 3));
        ram(m, uint16_t(ram_obj_spd_Y_lo + x)) = m.read(uint16_t(lbl::tbl_8CC9 + y + 4));
        ram(m, uint16_t(ram_obj_spd_Y_fr + x)) = m.read(uint16_t(lbl::tbl_8CC9 + y + 5));
        ram(m, uint16_t(ram_obj_id + x)) = 0x0C;   // drowning bubbles
        ram(m, uint16_t(ram_obj_flags + x)) = con_obj_flag_00;
        ram(m, uint16_t(ram_obj_stun_timer + x)) = 0;
        ram(m, ram_000F_t012)++;
    }
}

}  // namespace game
