// Bank $80 (bank_80.asm $B3E3-$BDFD): rooms that fall apart.
//
// - gameplay state 1D (loc_0x0033FA): a room that shakes apart around the
//   character: rocks bounce down, the character is walked through it by
//   scripted input (tbl_B771), the floor's metatiles crumble row by row
//   (sub_B90E, sub_B63E), a line rises up the screen (ram_00CA, the IRQ
//   split's line), and the character walks on into the next room;
// - sub_0x003593: during play, that rising line catches the character;
// - sub_0x00364E: a metatile row of the crumbling (gameplay state 14 waits
//   on it);
// - gameplay states 1A and 1B (loc_0x003B2A, sub_0x003A56): blocks of the
//   floor vanish around the character (their attributes, then the
//   collision map's bytes at ram_06E0, from tbl_BDFE's lists).
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/level_engine.h"
#include "game/player.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t field, uint8_t x) { return m.ram[uint16_t(field + x)]; }
uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

void set_pointer(Machine& m, uint16_t zp, uint16_t to) {
    ram(m, zp) = uint8_t(to);
    ram(m, uint16_t(zp + 1)) = uint8_t(to >> 8);
}
uint8_t at_pointer(Machine& m, uint16_t zp, uint8_t y) {
    return m.read(uint16_t((ram(m, zp) | ram(m, uint16_t(zp + 1)) << 8) + y));
}

uint8_t& buffer(Machine& m, int at) { return m.ram[uint16_t(ram_ppu_buffer + uint8_t(at))]; }

uint8_t& step(Machine& m) { return ram(m, ram_006B_subscript); }
uint8_t& timer(Machine& m) { return ram(m, ram_screen_timer_lo); }

// --- The room shaking apart (gameplay state 1D) ------------------------------------------------

// sub_B3E3
void clear_state(Machine& m) {
    ram(m, ram_0074_flag) = 0;
    far_call(m, 0x80, clear_some_stuff);   // sub_E795
}

// sub_B845: the camera shakes (tbl_B855, every other frame).
void shake_camera(Machine& m) {
    uint8_t y = ram(m, ram_frm_cnt) & 0x02;
    ram(m, ram_cam_pos_hi) = m.read(uint16_t(lbl::tbl_B855 + y));
    ram(m, ram_cam_pos_lo) = m.read(uint16_t(lbl::tbl_B855 + y + 1));
}

// sub_B83A / sub_B82C: the rumble (sound 3B, or 3D) every 16 frames, the shake.
void rumble(Machine& m, uint8_t sound) {
    if ((ram(m, ram_frm_cnt) & 0x0F) == 0) play_sound(m, sound);
    shake_camera(m);
}
void rumble_3b(Machine& m) { rumble(m, con_sfx_3B); }
void rumble_3d(Machine& m) { rumble(m, con_sfx_3D); }

// sub_B42D: the camera at the room's third screen.
void hold_camera(Machine& m) {
    ram(m, ram_cam_pos_lo) = 0x00;
    ram(m, ram_cam_pos_hi) = 0x02;
}

// sub_B407: the player's frame with ram_0078 set.
void player_frame_held(Machine& m) {
    ram(m, ram_0078_flag) = 0x01;
    with_bank(m, 0x9C, player_frame);   // sub_E6C5
    ram(m, ram_0078_flag) = 0;
}

// sub_B71D: scripted input list n (tbl_B771) from its start.
void start_input(Machine& m, uint8_t n) {
    ram(m, ram_0781) = n;
    ram(m, ram_0782) = 0;
    ram(m, ram_0780) = 0x01;
}

// sub_B716: the rock in slot x is used up; its id picks the input list.
void rock_input(Machine& m, uint8_t x, uint8_t id) {
    obj(m, ram_obj_id, x) = 0;
    start_input(m, id);
}

// sub_B72A: the buttons held this frame (ram_0783 for ram_0780 frames, then the list's next pair).
void scripted_input(Machine& m) {
    ram(m, ram_btn_hold) = ram(m, ram_0783);
    ram(m, ram_btn_press) = ram(m, ram_0783);
    if (--ram(m, ram_0780) != 0) return;
    set_pointer(m, ram_0008_t02A_data, word(m, uint16_t(lbl::tbl_B771 + uint8_t(ram(m, ram_0781) << 1))));
    uint8_t y = uint8_t(ram(m, ram_0782) << 1);
    ram(m, ram_0783) = at_pointer(m, ram_0008_t02A_data, y);
    ram(m, ram_0780) = at_pointer(m, ram_0008_t02A_data, uint8_t(y + 1));
    ram(m, ram_0782)++;
}

// sub_B7C9: object x from the list at ram_0008 (x, y, id), y past it.
void rock(Machine& m, uint8_t x, uint8_t& y) {
    obj(m, ram_obj_type, x) = con_obj_type_00;
    obj(m, ram_obj_anim_id, x) = 0;
    obj(m, ram_obj_spr_A, x) = 0;
    obj(m, ram_obj_flags, x) = con_obj_flag_00;
    obj(m, ram_obj_pos_X_lo, x) = at_pointer(m, ram_0008_t02B_data, y++);
    obj(m, ram_obj_pos_Y_lo, x) = at_pointer(m, ram_0008_t02B_data, y++);
    obj(m, ram_obj_id, x) = at_pointer(m, ram_0008_t02B_data, y++);
}

// sub_B7B0: the five markers the character walks into (tbl_B75A's first list).
void place_markers(Machine& m) {
    set_pointer(m, ram_0008_t02B_data, word(m, lbl::tbl_B75A));
    uint8_t y = 0;
    for (uint8_t x = 1; x < 6; x++) rock(m, x, y);
}

// sub_B79D: the last one (tbl_B75A's second list).
void place_last_marker(Machine& m) {
    set_pointer(m, ram_0008_t02B_data, word(m, lbl::tbl_B75A + 2));
    uint8_t y = 0;
    rock(m, 0x01, y);
}

// sub_B7EE: the marker the character (standing or walking) touches,
// within 7 pixels: C clear and X its slot. (In other states C is the
// compare's: clear below con_plr_state_move_on_ground, X left as it was.)
bool touched_marker(Machine& m) {
    uint8_t state = ram(m, ram_plr_state);
    if (state != con_plr_state_idle_on_ground && state != con_plr_state_move_on_ground) {
        rc::cmp(m.cpu, state, con_plr_state_move_on_ground);
        return !m.cpu.c;
    }
    auto distance = [](uint8_t a, uint8_t b) { return a >= b ? uint8_t(a - b) : uint8_t(b - a); };
    for (uint8_t x = 1; x < 6; x++) {
        if (obj(m, ram_obj_id, x) == 0) continue;
        if (distance(obj(m, ram_obj_pos_X_lo, x), ram(m, ram_plr_pos_X_lo)) >= 0x08) continue;
        if (distance(obj(m, ram_obj_pos_Y_lo, x), ram(m, ram_plr_pos_Y_lo)) >= 0x08) continue;
        m.cpu.x = x;
        return true;
    }
    return false;
}

// sub_B8A5: five rocks (object 0E) burst out (tbl_B8F0: speed, place), for 32 frames.
void burst_rocks(Machine& m) {
    uint8_t y = 0;
    for (uint8_t x = 1; x < 6; x++) {
        obj(m, ram_05D8_t002_timer, x) = 0x20;
        obj(m, ram_obj_type, x) = con_obj_type_0E;
        obj(m, ram_obj_anim_id, x) = 0x18;
        obj(m, ram_obj_spr_A, x) = 0;
        obj(m, ram_obj_flags, x) = con_obj_flag_00;
        for (uint16_t f : {ram_obj_spd_X_lo, ram_obj_spd_X_fr, ram_obj_spd_Y_lo, ram_obj_spd_Y_fr, ram_obj_pos_X_lo, ram_obj_pos_Y_lo})
            obj(m, f, x) = m.read(uint16_t(lbl::tbl_B8F0 + y++));
    }
}

// sub_B859: the rocks fall (gravity $40/256), gone when their timer ends.
void move_rocks(Machine& m) {
    for (uint8_t x = 1; x < 6; x++) {
        if (obj(m, ram_05D8_t002_timer, x) == 0) {
            obj(m, ram_obj_anim_id, x) = 0;
            continue;
        }
        obj(m, ram_05D8_t002_timer, x)--;
        unsigned fr = obj(m, ram_obj_spd_Y_fr, x) + 0x40;
        obj(m, ram_obj_spd_Y_fr, x) = uint8_t(fr);
        if (fr > 0xFF) obj(m, ram_obj_spd_Y_lo, x)++;
        unsigned px = (obj(m, ram_obj_pos_X_lo, x) << 8 | obj(m, ram_obj_pos_X_fr, x)) +
                      (obj(m, ram_obj_spd_X_lo, x) << 8 | obj(m, ram_obj_spd_X_fr, x));
        obj(m, ram_obj_pos_X_fr, x) = uint8_t(px);
        obj(m, ram_obj_pos_X_lo, x) = uint8_t(px >> 8);
        unsigned py = (obj(m, ram_obj_pos_Y_lo, x) << 8 | obj(m, ram_obj_pos_Y_fr, x)) +
                      (obj(m, ram_obj_spd_Y_lo, x) << 8 | obj(m, ram_obj_spd_Y_fr, x));
        obj(m, ram_obj_pos_Y_fr, x) = uint8_t(py);
        obj(m, ram_obj_pos_Y_lo, x) = uint8_t(py >> 8);
    }
}

// sub_B5F2: every 8 frames the room's palettes with the next of
// tbl_B62F's flashes (3 colors) in palette 2.
void flash_palette(Machine& m) {
    if (--ram(m, ram_0787) != 0) return;
    uint8_t x = ram(m, ram_index_ppu_buffer);
    update_palettes(m);
    uint8_t y = uint8_t(ram(m, ram_0786) * 3);
    if (m.read(uint16_t(lbl::tbl_B62F + y)) == 0xFF) {
        ram(m, ram_0786) = 0;
        y = 0;
    }
    for (int i = 0; i < 3; i++) buffer(m, x + 0x08 + i) = m.read(uint16_t(lbl::tbl_B62F + y + i));
    ram(m, ram_0786)++;
    ram(m, ram_0787) = 0x08;
}

// sub_B977: an attribute byte: tbl_BA2A/BA2C's pair (mask, bits) for the
// row's half, masked by ram_0001.
void crumble_attribute(Machine& m, uint8_t& x) {
    uint8_t row = ram(m, ram_0785);
    uint8_t half = row == 0 ? 0x02 : uint8_t((row + 1) & 0x01);
    uint8_t y = uint8_t(half << 1);
    buffer(m, x++) = uint8_t((at_pointer(m, ram_0008_t02C_data, y) & ram(m, ram_0001_t002)) | at_pointer(m, ram_0008_t02C_data, uint8_t(y + 1)));
    ram(m, ram_index_ppu_buffer) = x;
}

// sub_B92E: the row's two attribute bytes (at tbl_BA12_ppu; masks tbl_BA3A).
void crumble_attributes(Machine& m) {
    uint8_t row = ram(m, ram_0785);
    ram(m, ram_ppu_address_hi) = m.read(uint16_t(lbl::tbl_BA12_ppu + uint8_t(row << 1)));
    ram(m, ram_ppu_address_lo) = m.read(uint16_t(lbl::tbl_BA12_ppu + uint8_t(row << 1) + 1));
    uint8_t x = open_record(m, con_buf_mode_01);
    uint8_t y = uint8_t((row + 1) & 0xFE);
    ram(m, ram_0001_t002) = m.read(uint16_t(lbl::tbl_BA3A + y));
    ram(m, ram_0002_t01A) = m.read(uint16_t(lbl::tbl_BA3A + y + 1));
    set_pointer(m, ram_0008_t02C_data, word(m, lbl::tbl_BA2A));
    crumble_attribute(m, x);
    ram(m, ram_0001_t002) = ram(m, ram_0002_t01A);
    set_pointer(m, ram_0008_t02C_data, word(m, lbl::tbl_BA2C));
    crumble_attribute(m, x);
    close_record(m, x);
}

// sub_B990: the row's tiles (tbl_B9E0 from 0, 8 for the first row, $11 for
// the last: 4 a line, one line every 32 bytes, $FF ends).
void crumble_tiles(Machine& m) {
    uint8_t row = ram(m, ram_0785);
    ram(m, ram_ppu_address_hi) = m.read(uint16_t(lbl::tbl_B9FA_ppu + uint8_t(row << 1)));
    ram(m, ram_ppu_address_lo) = m.read(uint16_t(lbl::tbl_B9FA_ppu + uint8_t(row << 1) + 1));
    uint8_t x = open_record(m, con_buf_mode_01);
    uint8_t y = row == 0 ? 0x08 : row == 0x0B ? 0x11 : 0x00;
    for (;;) {
        for (ram(m, ram_0000_t067) = 0x04; ram(m, ram_0000_t067) != 0; ram(m, ram_0000_t067)--) {
            uint8_t tile = m.read(uint16_t(lbl::tbl_B9E0 + y));
            if (tile == 0xFF) {
                close_record(m, x);
                return;
            }
            buffer(m, x++) = tile;
            y++;
        }
        close_record(m, x);
        unsigned lo = ram(m, ram_ppu_address_lo) + 0x20;
        ram(m, ram_ppu_address_lo) = uint8_t(lo);
        if (lo > 0xFF) ram(m, ram_ppu_address_hi)++;
        x = open_record(m, con_buf_mode_01);
    }
}

// sub_B90E: every 6 frames a row crumbles; C set after the 12th.
bool crumble_row(Machine& m) {
    if (--ram(m, ram_0784) != 0) {
        return false;
    }
    crumble_tiles(m);
    crumble_attributes(m);
    if (++ram(m, ram_0785) == 0x0C) {
        return true;
    }
    ram(m, ram_0784) = 0x06;
    return false;
}

// ofs_028_B413_00: DPCM bank, state cleared, no pausing.
void shake_start(Machine& m) {
    map_dpcm_bank(m, kBankDpcm2);
    clear_state(m);
    set_pausing(m, false);
    step(m)++;
}

// ofs_028_B41F_02: the markers, the first input list.
void shake_markers(Machine& m) {
    rumble_3b(m);
    place_markers(m);
    start_input(m, 0x00);
    step(m)++;
}

// loc_B47E: the player's weapons cleared, on to the next step.
void drop_weapons(Machine& m) {
    ram(m, ram_00B9_disable_movement_timer) = 0;
    for (uint8_t i = 0; i < 4; i++) obj(m, ram_wpn_anim_id, uint8_t(con_obj_index_weapon + i)) = 0;
    for (uint8_t i = 1; i < 4; i++) obj(m, ram_wpn_id, uint8_t(con_obj_index_weapon + i)) = 0;
    step(m)++;
}

// ofs_028_B436_03: the room as it is; once the character stands with
// solid ground on both sides at its feet (and none overhead), on.
void shake_wait_for_ground(Machine& m) {
    hud_frame(m);
    hold_camera(m);
    player_frame_held(m);
    rumble_3b(m);
    if (ram(m, ram_plr_state) != con_plr_state_idle_on_ground) return;
    uint8_t feet = ram(m, ram_plr_id) == con_player_Grant ? 0x0C : 0x10;
    ram(m, ram_0008_t05B_pos_Y_lo) = feet;
    if (objects::block_at_player(m, 0xFB, 0xF0) != 0) return;
    if (objects::block_at_player(m, 0x05, 0xF0) != 0) return;
    if (objects::block_at_player(m, 0xFB, ram(m, ram_0008_t05B_pos_Y_lo)) != 0 ||
        objects::block_at_player(m, 0x05, ram(m, ram_0008_t05B_pos_Y_lo)) != 0)
        drop_weapons(m);
}

// ofs_028_B49A_04: walked by the script to the markers (each starts its
// own input list) until x $D0 or marker 5: then the rocks burst.
void shake_walk(Machine& m) {
    if (ram(m, ram_plr_pos_X_lo) < 0xD0) {
        bool burst = false;
        if (touched_marker(m)) {
            uint8_t x = m.cpu.x;
            uint8_t id = obj(m, ram_obj_id, x);
            if (id == 0x05) burst = true;
            else rock_input(m, x, id);
        }
        if (!burst) {
            scripted_input(m);
            hold_camera(m);
            player_frame_held(m);
            rumble_3b(m);
            return;
        }
    }
    rumble_3b(m);   // bra_B4BC
    ram(m, ram_plr_anim_id) = 0x02;
    burst_rocks(m);
    timer(m) = 0x10;
    drop_weapons(m);
}

// ofs_028_B4CE_05: the rocks fly for 16 frames.
void shake_rocks(Machine& m) {
    rumble_3b(m);
    move_rocks(m);
    if (--timer(m) != 0) return;
    ram(m, ram_0785) = 0;
    ram(m, ram_0786) = 0;
    ram(m, ram_0784) = 0x01;
    ram(m, ram_0787) = 0x01;
    step(m)++;
}

// ofs_028_B4EB_06: the floor crumbles row by row, the palette flashing.
void shake_crumble(Machine& m) {
    rumble_3d(m);
    move_rocks(m);
    flash_palette(m);
    if (!crumble_row(m)) return;
    ram(m, ram_00C9_counter) = 0;
    step(m)++;
}

// ofs_028_B501_07: the metatile rows (sub_0x00364E) until done.
void shake_metatiles(Machine& m) {
    rumble_3d(m);
    if (crumble_metatiles(m)) step(m)++;
}

// ofs_028_B50C_08: the background's new CHR banks.
void shake_banks(Machine& m) {
    rumble_3d(m);
    flash_palette(m);
    rising_line_split(m);
    ram(m, ram_0072_chr_banks_config) = 0x03;
    step(m)++;
}

void rise(Machine& m, uint8_t speed);

// ofs_028_B51C_09: the line rises to $A0, then the last marker and input list 6.
void shake_rise(Machine& m) {
    rumble_3d(m);
    flash_palette(m);
    rise(m, 0x10);
    if (ram(m, ram_00CA_spawning_pos_Y_lo) >= 0xA0) return;
    place_last_marker(m);
    start_input(m, 0x06);
    step(m)++;
}

// ofs_028_B536_0A: walked out to x $E8.
void shake_walk_out(Machine& m) {
    flash_palette(m);
    if (ram(m, ram_plr_pos_X_lo) >= 0xE8) {
        rumble_3d(m);
        ram(m, ram_disable_rendering_timer) = 0x02;
        step(m)++;
        return;
    }
    if (touched_marker(m)) rock_input(m, m.cpu.x, obj(m, ram_obj_id, m.cpu.x));
    scripted_input(m);
    hold_camera(m);
    player_frame_held(m);
    rumble_3d(m);
}

// ofs_028_B561_0B: the next room (gameplay state 01).
void shake_done(Machine& m) {
    ram(m, ram_disable_rendering_timer) = 0x02;
    set_pausing(m, true);
    clear_state(m);
    ram(m, ram_next_irq_handler) = con_irq_00;
    ram(m, ram_irq_handler) = con_irq_00;
    ram(m, ram_hp_boss) = 0x40;
    player_and_icons(m, con_obj_flag_not_visible);
    ram(m, ram_blk_id_lo)++;
    ram(m, ram_blk_id_fr) = 0;
    ram(m, ram_002A_script) = con_002A_01;
}

}  // namespace

// loc_0x0033FA (gameplay state 1D)
void shaking_room(Machine& m) {
    using Step = void (*)(Machine&);
    static const Step kSteps[12] = {shake_start,  shake_start,     shake_markers,   shake_wait_for_ground,
                                    shake_walk,   shake_rocks,     shake_crumble,   shake_metatiles,
                                    shake_banks,  shake_rise,      shake_walk_out,  shake_done};
    uint8_t k = step(m);
    if (k < 12) kSteps[k](m);
}

namespace {

// --- The rising line ---------------------------------------------------------------------------

// sub_B5DE and bra_B5E0: the line (ram_00CA.00CB) up by speed/256; the split follows it.
void rise(Machine& m, uint8_t speed) {
    ram(m, ram_000E_t004) = speed;
    ram(m, ram_00CB) = sbc(m, ram(m, ram_00CB), speed, true);
    if (!m.cpu.c) ram(m, ram_00CA_spawning_pos_Y_lo)--;
    ram(m, ram_0042_scanline) = ram(m, ram_00CA_spawning_pos_Y_lo);
}

// loc_B5BD
void caught(Machine& m) {
    ram(m, ram_plr_state) = con_plr_state_death;
    ram(m, ram_00BF_death_script) = 0x80;
}

}  // namespace

// sub_0x003593: during play the line rises ($08/256 a frame, $0C in the
// 2nd quest); once it is up to the character (from line $32 on: its feet
// 16 above it), the character dies (falling, if in the air).
void rising_line(Machine& m) {
    if (ram(m, ram_00BF_death_script) != 0) {
        ram(m, ram_0042_scanline) = ram(m, ram_00CA_spawning_pos_Y_lo);
        return;
    }
    uint8_t line = ram(m, ram_00CA_spawning_pos_Y_lo);
    bool reached = true;
    if (line >= 0x32) {
        uint8_t y = ram(m, ram_plr_pos_Y_lo);
        reached = y >= 0x10 && uint8_t(y - 0x10) >= line;
    }
    if (!reached) {   // bra_B5CD
        if (ram(m, ram_00C0_useless_00) != 0) {
            ram(m, ram_0042_scanline) = line;
            return;
        }
        rise(m, ram(m, ram_quest) ? 0x0C : 0x08);
        return;
    }
    uint8_t state = ram(m, ram_plr_state);
    bool in_air = state == con_plr_state_jump || state == con_plr_state_fall || state == con_plr_state_normal_atk_jump ||
                  state == con_plr_state_subw_atk_jump || state == con_plr_state_2C ||
                  (state == con_plr_state_knockback && obj(m, ram_05EF_wpn, con_obj_index_weapon) == 0);
    if (in_air) with_bank(m, 0x9C, drowning_splash);   // sub_E5AF
    caught(m);
}

namespace {

// --- Crumbling metatiles (sub_0x00364E) --------------------------------------------------------

}  // namespace

// sub_0x00364E: metatile row ram_00C9 (of 16; even and odd from
// tbl_B6E0's two places): three groups of 4 metatiles (2 for group 5)
// with tbl_B6EA's tiles, each with its attribute byte ($55). C set once
// all are done.
bool crumble_metatiles(Machine& m) {
    uint8_t n = ram(m, ram_00C9_counter);
    if (n == 0x10) {
        return true;
    }
    uint8_t y = (n & 0x01) ? 0x05 : 0x00;
    uint8_t row = n >> 1;
    ram(m, ram_0003_t003) = row;
    ram(m, ram_ppu_address_hi) = m.read(uint16_t(lbl::tbl_B6E0 + y));
    ram(m, ram_ppu_address_lo) = m.read(uint16_t(lbl::tbl_B6E0 + y + 1));
    ram(m, ram_000F_t00C_ppu_hi) = m.read(uint16_t(lbl::tbl_B6E0 + y + 2));
    ram(m, ram_000E_t002_ppu_lo) = m.read(uint16_t(lbl::tbl_B6E0 + y + 3));
    ram(m, ram_0002_t017) = m.read(uint16_t(lbl::tbl_B6E0 + y + 4));
    add_to_zp_pair(m, uint8_t(ram_ppu_address_lo), uint8_t(row << 2));
    add_to_zp_pair(m, uint8_t(ram_000E_t002_ppu_lo), row);
    for (ram(m, ram_0003_t004) = 0x03; ram(m, ram_0003_t004) != 0; ram(m, ram_0003_t004)--) {
        uint8_t group = ram(m, ram_0002_t017);
        set_pointer(m, ram_0008_t029_data, word(m, uint16_t(lbl::tbl_B6EA + uint8_t(group << 1))));
        uint8_t metatiles = group == 0x05 ? 0x02 : 0x04;
        ram(m, ram_0001_t025) = metatiles;
        uint8_t x = open_record(m, group == 0x05 ? con_buf_mode_05 : con_buf_mode_04);
        y = 0;
        for (;;) {
            for (ram(m, ram_0000_t068) = 0x04; ram(m, ram_0000_t068) != 0; ram(m, ram_0000_t068)--)
                write_byte_to_buffer(m, at_pointer(m, ram_0008_t029_data, y++));
            add_to_zp_pair(m, uint8_t(ram_ppu_address_lo), 0x20);
            if (--ram(m, ram_0001_t025) == 0) break;
            x = ram(m, ram_index_ppu_buffer);   // sub_0x03E8CB: the next metatile's address
            m.ram[uint16_t(ram_ppu_buffer + x++)] = ram(m, ram_ppu_address_lo);
            m.ram[uint16_t(ram_ppu_buffer + x++)] = ram(m, ram_ppu_address_hi);
            ram(m, ram_index_ppu_buffer) = x;
        }
        write_byte_to_buffer(m, ram(m, ram_000E_t002_ppu_lo));   // the attribute byte
        write_byte_to_buffer(m, ram(m, ram_000F_t00C_ppu_hi));
        write_byte_to_buffer(m, 0x55);
        add_to_zp_pair(m, uint8_t(ram_000E_t002_ppu_lo), 0x08);
        ram(m, ram_0002_t017)++;
    }
    ram(m, ram_00C9_counter)++;
    return false;
}

namespace {

// --- Vanishing blocks (gameplay states 1A and 1B) ----------------------------------------------

// sub_BDE0 / sub_BDDA: the room's block list (tbl_BDFE by ram_007D's low
// bits, the next when the character is low on the screen) in ram_0008.
void block_list(Machine& m, uint8_t n) {
    set_pointer(m, ram_0008_t02D_data, word(m, uint16_t(lbl::tbl_BDFE + uint8_t(n << 1))));
}
void choose_block_list(Machine& m) {
    uint8_t n = ram(m, ram_007D) & 0x0F;
    if (n != 0 && (ram(m, ram_plr_pos_Y_lo) & 0x80)) n++;
    ram(m, ram_0789) = n;
    block_list(m, n);
}

bool vanishing(uint8_t block) { return block == 0x0A || block == 0xA5 || block == 0xAA; }

// sub_BB07: the collision map's byte for column y (tbl_0x03FD5C) in the list's rows ram_000C.
uint8_t collision_byte(Machine& m, uint8_t y, uint16_t rows) {
    uint8_t column = y;
    while (column >= 0x0C) column = uint8_t(column - 0x0C);
    return uint8_t(m.read(uint16_t(lbl::tbl_0x03FD5C + column)) + ram(m, rows));
}

// sub_BAC2: the vanishing blocks of a row list ($0A/$0B) in the 12
// columns from the camera's: their collision bytes cleared ($0A: the
// left one, $A5: the right one, $AA: both).
void clear_row(Machine& m) {
    uint8_t y = ram(m, ram_section_behind);
    ram(m, ram_000F_t006) = y;
    for (ram(m, ram_0000_t04B_loop_counter) = 0x0C; ram(m, ram_0000_t04B_loop_counter) != 0; ram(m, ram_0000_t04B_loop_counter)--) {
        uint8_t block = at_pointer(m, ram_000A_t010_data, y);
        if (block == 0xFF) return;
        if (vanishing(block)) {
            uint8_t at = collision_byte(m, y, ram_000C_t017);
            if (block != 0xA5) ram(m, uint16_t(ram_06E0_level_data + at)) = 0;
            if (block != 0x0A) ram(m, uint16_t(ram_06E0_level_data + 1 + at)) = 0;
        }
        y = ++ram(m, ram_000F_t006);
    }
}

// sub_BA95: both rows of the list.
void clear_vanished(Machine& m) {
    block_list(m, ram(m, ram_0789));
    ram(m, ram_000C_t017) = uint8_t(uint8_t(at_pointer(m, ram_0008_t02D_data, 0) << 1) - 0x02);
    set_pointer(m, ram_000A_t010_data, uint16_t(at_pointer(m, ram_0008_t02D_data, 1) | at_pointer(m, ram_0008_t02D_data, 2) << 8));
    clear_row(m);
    ram(m, ram_000C_t017) = uint8_t(ram(m, ram_000C_t017) + 0x02);
    set_pointer(m, ram_000A_t010_data, uint16_t(at_pointer(m, ram_0008_t02D_data, 3) | at_pointer(m, ram_0008_t02D_data, 4) << 8));
    clear_row(m);
}

}  // namespace

// ofs_027_BA51_00 .. BA7F_02 (sub_0x003A56, gameplay state 1B): the room's
// palette back in 4 steps (tbl_BA7B_background_palette), the blocks'
// collision cleared, play on with the room's split.
void vanish_end(Machine& m) {
    uint8_t k = step(m);
    if (k == 0) {
        ram(m, ram_0788) = 0;
        step(m)++;
    } else if (k == 1) {
        if ((ram(m, ram_frm_cnt) & 0x03) != 0) return;
        write_ppu_data(m, m.read(uint16_t(lbl::tbl_BA7B_background_palette + ram(m, ram_0788))));
        write_ppu_data(m, con_98E4_3F00_0000);
        if (++ram(m, ram_0788) == 0x04) step(m)++;
    } else if (k == 2) {
        clear_vanished(m);
        ram(m, ram_next_irq_handler) = (ram(m, ram_007D) & 0x0F) ? con_irq_24 : con_irq_13;
        ram(m, ram_002A_script) = con_002A_03;
    }
}

namespace {

// sub_BBDE: around point x (0: the left edge, 2: the right; ram_0784/0785
// + x its column and row), a vanishing block's attribute bits set (the
// quarter by the column's and the side's parity), and its collision byte
// marked $88.
void mark_block(Machine& m, uint8_t x) {
    ram(m, ram_000F_t005) = x;
    uint8_t column = ram(m, uint16_t(ram_0784 + x)), row = ram(m, uint16_t(ram_0785 + x));
    uint8_t y = uint8_t(((row - at_pointer(m, ram_0008_t02D_data, 0)) << 1) + 1);
    set_pointer(m, ram_000A_t00F_data, uint16_t(at_pointer(m, ram_0008_t02D_data, y) | at_pointer(m, ram_0008_t02D_data, uint8_t(y + 1)) << 8));
    bool odd = column & 0x01;
    y = column >> 1;
    uint8_t block = at_pointer(m, ram_000A_t00F_data, y);
    static const uint8_t kBits[2][2][3] = {
        // [odd column][right side]: for $AA, $A5, others
        {{0xFF, 0xF0, 0x0F}, {0x33, 0x30, 0x03}},
        {{0xCC, 0xC0, 0x0C}, {0xFF, 0xF0, 0x0F}},
    };
    const uint8_t* bits = kBits[odd][x != 0];
    uint8_t attribute = block | (block == 0xAA ? bits[0] : block == 0xA5 ? bits[1] : bits[2]);
    // loc_BC65: its attribute byte, in the camera's nametable or the other one.
    ram(m, ram_0000_t064) = attribute;
    ram(m, ram_0001_t026) = y;
    ram(m, ram_ppu_address_lo) = uint8_t((row << 3) + (y & 0x07) + 0xC0);
    ram(m, ram_0002_t02F) = (ram(m, ram_0075) << 3) & 0x08;
    ram(m, ram_ppu_address_hi) = ((y & 0x08) ^ ram(m, ram_0002_t02F)) ? 0x27 : 0x23;
    uint8_t i = open_record(m, con_buf_mode_01);
    buffer(m, i++) = attribute;
    ram(m, ram_index_ppu_buffer) = i;
    close_buffer(m);
    ram(m, ram_0001_tFFE_useless) = 0x02;
    // The collision byte.
    x = ram(m, ram_000F_t005);
    ram(m, ram_0000_t065) = uint8_t((ram(m, uint16_t(ram_0785 + x)) << 1) - 2);
    if ((ram(m, ram_007D) & 0x0F) != 0 && (ram(m, ram_plr_pos_Y_lo) & 0x80)) ram(m, ram_0000_t065)++;
    column = ram(m, uint16_t(ram_0784 + x));
    uint8_t c = uint8_t(((column & 0x0F) >> 1) | m.read(uint16_t(lbl::tbl_0x03FD71 + (column >> 4))));
    ram(m, uint16_t(ram_06E0_level_data + collision_byte(m, c, ram_0000_t065))) = 0x88;
}

// ofs_026_BB27_00: from the character's block (column and row), the edges
// spread out (ram_0782-0787), every other frame for 12 steps (IRQ handler 01).
void vanish_start(Machine& m) {
    play_sound(m, con_sfx_35);
    unsigned x = ram(m, ram_plr_pos_X_lo) + ram(m, ram_cam_pos_lo);
    unsigned world = ((ram(m, ram_cam_pos_hi) + (x >> 8)) & 0xFF) << 8 | uint8_t(x);
    uint8_t column = uint8_t(world >> 4);
    ram(m, ram_0000_t066) = column;
    ram(m, ram_0782) = column;
    ram(m, ram_0784) = column;
    ram(m, ram_0786) = column;
    uint8_t row = ram(m, ram_plr_pos_Y_lo) >> 5;
    ram(m, ram_0783) = row;
    ram(m, ram_0785) = row;
    ram(m, ram_0787) = row;
    ram(m, ram_0788) = 0x0C;
    ram(m, ram_next_irq_handler) = con_irq_01;
    step(m)++;
}

// ofs_026_BB6C_01: each edge marks its block, then moves on (left and
// right; up or down along the list's rows when it hits a gap).
void vanish_spread(Machine& m) {
    if ((ram(m, ram_frm_cnt) & 0x01) == 0) return;
    if (--ram(m, ram_0788) == 0) {
        step(m)++;
        return;
    }
    choose_block_list(m);
    mark_block(m, 0x00);
    uint8_t block = at_pointer(m, ram_000A_t00F_data, uint8_t(ram(m, ram_0784) - 1) >> 1);
    bool left = vanishing(block);
    if (!left) {
        if (ram(m, ram_0785) == at_pointer(m, ram_0008_t02D_data, 0)) {
            if (++ram(m, ram_0785) == 0) left = --ram(m, ram_0785) == 0;
        } else {
            left = --ram(m, ram_0785) == 0;
        }
    }
    if (left) ram(m, ram_0784)--;   // bra_BBAB
    mark_block(m, 0x02);
    block = at_pointer(m, ram_000A_t00F_data, uint8_t(ram(m, ram_0786) + 1) >> 1);
    if (vanishing(block)) {
        ram(m, ram_0786)++;
        return;
    }
    if (ram(m, ram_0787) == at_pointer(m, ram_0008_t02D_data, 0)) ram(m, ram_0787)++;
    else ram(m, ram_0787)--;
}

// sub_BD86: list row ($0A/$0B) from column ram_000C, 12 columns: the
// vanishing blocks' attribute bytes as they are (the camera's
// nametable, then the other's past column 8).
void restore_attributes(Machine& m) {
    uint8_t y = ram(m, ram_000C_t008);
    for (ram(m, ram_000F_t004) = 0x0C;;) {
        uint8_t block = at_pointer(m, ram_000A_t00E_data, y);
        if (block == 0xFF) return;
        if (vanishing(block)) {   // bra_BDC6
            uint8_t x = open_record(m, con_buf_mode_01);
            buffer(m, x++) = at_pointer(m, ram_000A_t00E_data, y);
            buffer(m, x++) = 0xFF;
            ram(m, ram_index_ppu_buffer) = x;
        }
        if (--ram(m, ram_000F_t004) == 0) return;
        ram(m, ram_0001_t027) = ram(m, ram_ppu_address_lo) & 0x08;
        ram(m, ram_ppu_address_lo)++;
        if ((ram(m, ram_ppu_address_lo) & 0x08) ^ ram(m, ram_0001_t027)) {
            ram(m, ram_ppu_address_lo) -= 0x08;
            ram(m, ram_ppu_address_hi) ^= 0x04;
        }
        y++;
    }
}

// ofs_026_BCF5_03: the list's attribute bytes put back from the camera's
// column on; then gameplay state 1B after $68 frames.
void vanish_restore(Machine& m) {
    block_list(m, ram(m, ram_0789));
    ram(m, ram_ppu_address_lo) = uint8_t((at_pointer(m, ram_0008_t02D_data, 0) << 3) + 0xC0);
    unsigned cam = ram(m, ram_cam_pos_hi) << 8 | ram(m, ram_cam_pos_lo);
    uint8_t column = uint8_t(cam >> 5);
    column = (uint8_t(column - 2) & 0x80) ? 0x00 : uint8_t(column - 2);
    ram(m, ram_000C_t008) = column;
    ram(m, ram_0000_t04A) = (ram(m, ram_0075) << 3) & 0x08;
    ram(m, ram_0002_t030) = column & 0x07;
    ram(m, ram_ppu_address_hi) = ((column & 0x08) ^ ram(m, ram_0000_t04A)) ? 0x27 : 0x23;
    ram(m, ram_0004_t00C_copy_ppu_hi) = ram(m, ram_ppu_address_hi);
    ram(m, ram_ppu_address_lo) += ram(m, ram_0002_t030);
    ram(m, ram_0005_t000) = ram(m, ram_ppu_address_lo);
    set_pointer(m, ram_000A_t00E_data, uint16_t(at_pointer(m, ram_0008_t02D_data, 1) | at_pointer(m, ram_0008_t02D_data, 2) << 8));
    restore_attributes(m);
    ram(m, ram_ppu_address_hi) = ram(m, ram_0004_t00C_copy_ppu_hi);
    ram(m, ram_ppu_address_lo) = uint8_t(ram(m, ram_0005_t000) + 0x08);
    set_pointer(m, ram_000A_t00E_data, uint16_t(at_pointer(m, ram_0008_t02D_data, 3) | at_pointer(m, ram_0008_t02D_data, 4) << 8));
    restore_attributes(m);
    ram(m, ram_plr_state) &= ~con_plr_state_80;
    ram(m, ram_00C7_timer) = 0x68;
    ram(m, ram_002A_script) = con_002A_1B;
}

}  // namespace

// loc_0x003B2A (gameplay state 1A)
void vanishing_blocks(Machine& m) {
    uint8_t k = step(m);
    switch (k) {
        case 0: return vanish_start(m);
        case 1: return vanish_spread(m);
        case 2:
            write_ppu_data(m, con_98E4_1C_bg_pal);
            write_ppu_data(m, con_98E4_3F00_0000);
            step(m)++;
            return;
        case 3: return vanish_restore(m);
    }
}

}  // namespace game
