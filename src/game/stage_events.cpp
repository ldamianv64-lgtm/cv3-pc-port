// Bank $80 (bank_80.asm $9215-$981F): a stage's end on foot, swapping
// characters, and the rooms with a raster effect.
//
// - gameplay state 1E (loc_0x001225): which map (tbl_9244) follows the
//   room just finished;
// - gameplay state 18 (loc_0x001298): the character walks out of the
//   screen through a door, which opens and closes behind (or, at the Clock
//   Tower, the stage clear tune);
// - gameplay states 0B and 0C (loc_0x00149B_swap_players_H and
//   loc_0x00147A_swap_players_V): the swap between Trevor and the partner:
//   a flicker, a wave across the character (the weapon slot's speed
//   fields drive it; IRQ handlers 09 and 0B draw it), the new character's
//   banks and icons, and the wave back;
// - the rooms whose split moves with the camera (tbl_9730, tbl_96FA) and
//   their IRQ handlers.
#include "game/sound.h"
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

constexpr uint8_t kWeapon = con_obj_index_weapon;   // the swap's wave keeps its state here

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t field, uint8_t x) { return m.ram[uint16_t(field + x)]; }
uint8_t& weapon(Machine& m, uint16_t field) { return m.ram[uint16_t(field + kWeapon)]; }

uint8_t& step(Machine& m) { return ram(m, ram_006B_subscript); }
uint8_t& timer(Machine& m) { return ram(m, ram_screen_timer_lo); }

// Finds the room (stage, room, part) in a list of 4-byte entries ended by
// $FF. Returns the entry's offset, or the end marker's.
uint8_t find_room(Machine& m, uint16_t list) {
    for (uint8_t y = 0;; y = uint8_t(y + 4)) {
        uint8_t stage = m.read(uint16_t(list + y));
        if (stage == 0xFF) return y;
        if (stage == ram(m, ram_blk_id_hi) && m.read(uint16_t(list + y + 1)) == ram(m, ram_blk_id_lo) &&
            m.read(uint16_t(list + y + 2)) == ram(m, ram_blk_id_fr))
            return y;
    }
}

}  // namespace

// loc_0x001225 (gameplay state 1E): the map screen for the room's exit (tbl_9244).
void choose_map(Machine& m) {
    uint8_t y = find_room(m, lbl::tbl_9244);
    ram(m, ram_00A4_blk_data_index) = m.read(uint16_t(lbl::tbl_9244 + y + 3));
    step(m) = 0;
    ram(m, ram_002A_script) = con_002A_17;
}

namespace {

// --- Walking out through a door (gameplay state 18) ---------------------------------------------

// sub_9331: a step (and its sound every 16 frames), 0.75 pixels a frame.
void walk(Machine& m) {
    if ((ram(m, ram_frm_cnt) & 0x0F) == 0) play_sound(m, con_sfx_step);
    unsigned at = ram(m, ram_plr_pos_X_lo) << 8 | ram(m, ram_plr_pos_X_fr);
    at = ram(m, ram_plr_facing) ? at - 0x00C0 : at + 0x00C0;
    ram(m, ram_plr_pos_X_fr) = uint8_t(at);
    ram(m, ram_plr_pos_X_lo) = uint8_t(at >> 8);
}

void walk_and_animate(Machine& m) {
    walk(m);
    objects::animate(m, 0);
}

// ofs_032_9299_00: which way to walk (tbl_92D5 by stage, then tbl_92E2:
// the facing and where the game goes on), pausing off.
void exit_start(Machine& m) {
    print_hp(m);
    clear_all_objects(m);
    obj(m, ram_obj_anim_id, 0x17) = 0;
    uint8_t y = 0;
    for (;; y = uint8_t(y + 2)) {
        uint8_t stage = m.read(uint16_t(lbl::tbl_92D5 + y));
        if (stage == 0xFF) {
            y = 0;
            break;
        }
        if (stage == ram(m, ram_blk_id_hi)) break;
    }
    y = uint8_t(m.read(uint16_t(lbl::tbl_92D5 + y + 1)) << 2);
    ram(m, ram_plr_facing) = m.read(uint16_t(lbl::tbl_92E2 + y));
    ram(m, ram_00C6_table_index) = y;
    set_pausing(m, false);
    ram(m, ram_plr_flags) = con_obj_flag_00;
    objects::set_animation_set(m, 0, 0x00);
    step(m)++;
}

// ofs_032_92FA_01: walks to the screen's edge. At the Clock Tower the
// stage ends right there (gameplay state 11 with the clear tune).
void exit_walk(Machine& m) {
    uint8_t x = ram(m, ram_plr_pos_X_lo);
    bool at_edge = ram(m, ram_plr_facing) ? x < 0x18 : x >= 0xE8;
    if (!at_edge) return walk_and_animate(m);
    if (ram(m, ram_blk_id_hi) != 0x01) {
        step(m)++;
        return;
    }
    ram(m, ram_002A_script) = con_002A_11;   // Clock Tower
    ram(m, ram_07EC) = 0;
    ram(m, ram_07F3) = 0;
    ram(m, ram_07ED) = 0;
    play_sound(m, con_music_blk_clear);
}

// ofs_032_9365_02: the door opens: its sprite (object 0C in the weapon's
// slot, beside the character, tbl_9408) and its tiles cleared from the
// nametable (6 rows of the column at the character's height; at the Clock
// Tower $2A41).
void exit_door(Machine& m) {
    step(m)++;
    play_sound(m, con_sfx_door);
    bool carry = m.cpu.c;   // ADC #$08 below adds the sound call's carry
    timer(m) = 0x3C;
    objects::prepare_animation(m, kWeapon, con_obj_type_0C, 0);
    weapon(m, ram_obj_anim_id) = 0;
    weapon(m, ram_obj_spr_A) = 0;
    weapon(m, ram_obj_pos_Y_lo) = uint8_t(ram(m, ram_plr_pos_Y_lo) + 0x08 + carry) & 0xF0;
    uint8_t y = uint8_t(ram(m, ram_plr_facing) << 1);
    weapon(m, ram_obj_pos_X_lo) = m.read(uint16_t(lbl::tbl_9408 + y));
    weapon(m, ram_obj_facing) = m.read(uint16_t(lbl::tbl_9408 + y + 1));
    if (ram(m, ram_blk_id_hi) == 0x01) {   // Clock Tower
        ram(m, ram_ppu_address_hi) = 0x2A;
        ram(m, ram_ppu_address_lo) = 0x41;
    } else {
        // The row: (height - tbl_9404[character]) * 4 tiles of 32, the column by facing (tbl_9402).
        uint8_t row = uint8_t(ram(m, ram_plr_pos_Y_lo) - m.read(uint16_t(lbl::tbl_9404 + ram(m, ram_plr_id))));
        uint8_t hi = row >> 6;
        ram(m, ram_ppu_address_hi) = hi;
        ram(m, ram_ppu_address_lo) = uint8_t(row << 2) & 0xE0;
        ram(m, ram_ppu_address_lo) += m.read(uint16_t(lbl::tbl_9402 + ram(m, ram_plr_facing)));
        // The nametable: the camera's screen, or the other one.
        ram(m, ram_0000_t093) = ram(m, ram_0075) & 0x01;
        uint8_t table = ram(m, ram_camera_movement_direction) ? 0x20 : 0x24;
        if ((ram(m, ram_cam_pos_hi) & 0x01) ^ ram(m, ram_0000_t093)) table ^= 0x04;
        ram(m, ram_ppu_address_hi) = uint8_t(table + hi);
    }
    uint8_t x = open_record(m, con_buf_mode_02);
    for (int i = 0; i < 6; i++) ram(m, uint16_t(ram_ppu_buffer + x++)) = 0;
    close_record(m, x);
}

// ofs_032_940C_03: the door's animation; at its last frame it holds.
void exit_door_opens(Machine& m) {
    if (--timer(m) == 0) {
        objects::set_animation_set(m, 0, 0x00);
        timer(m) = 0x14;
        step(m)++;
        return;
    }
    objects::animate(m, kWeapon);
    if (weapon(m, ram_obj_anim_cnt) == 0) weapon(m, ram_obj_anim_timer) = 0x80;
}

// ofs_032_942C_04: walks through.
void exit_through(Machine& m) {
    if (--timer(m) != 0) return walk_and_animate(m);
    ram(m, ram_plr_anim_id) = 0;
    timer(m) = 0x10;
    step(m)++;
}

// ofs_032_9442_05: gone; tbl_92E2's main script, gameplay state and rooms ahead.
void exit_done(Machine& m) {
    if (--timer(m) != 0) return;
    ram(m, ram_plr_anim_id) = 0;
    obj(m, ram_obj_anim_id, con_obj_index_18) = 0;
    obj(m, ram_obj_anim_id, con_obj_index_19) = 0;
    uint8_t y = ram(m, ram_00C6_table_index);
    ram(m, ram_main_script) = m.read(uint16_t(lbl::tbl_92E2 + y + 1));
    ram(m, ram_002A_script) = m.read(uint16_t(lbl::tbl_92E2 + y + 2));
    ram(m, ram_blk_id_lo) += m.read(uint16_t(lbl::tbl_92E2 + y + 3));
    ram(m, ram_0019_subscript) = 0;
}

}  // namespace

// loc_0x001298 (gameplay state 18)
void exit_on_foot(Machine& m) {
    uint8_t k = step(m);
    switch (k) {
        case 0: return exit_start(m);
        case 1: return exit_walk(m);
        case 2: return exit_door(m);
        case 3: return exit_door_opens(m);
        case 4: return exit_through(m);
        case 5: return exit_done(m);
    }
}

namespace {

// --- Swapping characters (gameplay states 0B and 0C) --------------------------------------------
//
// The wave: ram_05C1_wpn the character's x; the wave's offset
// (ram_wpn_spd_X_lo/fr) grows by a speed (ram_05EF_wpn/05D8_wpn) that
// accelerates, and the character is drawn at x +/- the offset on
// alternate frames (ram_061D_wpn_damage), hidden past the screen's edges.

// ofs_031_0C_94AC_00: the swap's sound; pausing off.
void swap_start(Machine& m) {
    play_sound(m, con_sfx_swap_player);
    set_pausing(m, false);
    timer(m) = 0x3C;
    step(m)++;
}

// ofs_031_0C_94BB_01 (and 08/0D's flicker): a frame of the 4 sprite palettes in turn.
bool flicker(Machine& m) {
    if (--timer(m) == 0) return false;
    ram(m, ram_plr_spr_A) = ram(m, ram_frm_cnt) & 0x03;
    return true;
}

void swap_flicker(Machine& m) {
    if (flicker(m)) return;
    ram(m, ram_plr_spr_A) = 0;
    step(m)++;
}

// ofs_031_0C_94CF_02: the wave's start.
void swap_wave_start(Machine& m) {
    timer(m) = 0x4C;
    weapon(m, ram_05C1_wpn) = ram(m, ram_plr_pos_X_lo);
    weapon(m, ram_wpn_spd_X_lo) = 0;
    weapon(m, ram_wpn_spd_X_fr) = 0;
    weapon(m, ram_05EF_wpn) = 0;
    weapon(m, ram_05D8_wpn) = 0x10;
    weapon(m, ram_061D_wpn_damage) = 0x01;
    step(m)++;
}

// sub_94F1: no wave in a horizontal room's swap outside heights $4A-$D7
// (nor in gameplay state 16 or with ram_00C2 set).
bool no_wave_h(Machine& m) {
    if (ram(m, ram_00AA_copy_002A_script) == con_002A_16 || ram(m, ram_00C2_flag) != 0) return true;
    uint8_t v = uint8_t(ram(m, ram_plr_pos_Y_lo) - 0x4A);
    return (v & 0x80) || v >= 0x8E;
}

// sub_950B: the same in a vertical room, $4E-$D7.
bool no_wave_v(Machine& m) {
    uint8_t v = uint8_t(ram(m, ram_plr_pos_Y_lo) - 0x4E);
    return (v & 0x80) || v >= 0x8A;
}

// ofs_031_0D_951B_03: the split (IRQ handler 09) at the character's height.
void swap_split_h(Machine& m) {
    if (no_wave_h(m)) {
        step(m) = 0x09;
        return;
    }
    uint8_t line = uint8_t(ram(m, ram_plr_pos_Y_lo) - 0x18);
    weapon(m, ram_wpn_config) = line;
    set_irq(m, con_irq_09, 0x2E, line);
    step(m)++;
}

// ofs_031_0C_9539_03: (IRQ handler 0B)
void swap_split_v(Machine& m) {
    if (no_wave_v(m)) {
        step(m) = 0x09;
        return;
    }
    ram(m, ram_next_irq_handler) = con_irq_0B;
    uint8_t line = uint8_t(ram(m, ram_plr_pos_Y_lo) - 0x0C);
    weapon(m, ram_wpn_config) = line;
    ram(m, ram_007C_scanline) = line;
    step(m)++;
}

// sub_9555: without the split, the character itself moves: x +/- the
// offset on alternate frames, hidden where that leaves the screen.
void wave_without_split(Machine& m) {
    ram(m, ram_plr_flags) = con_obj_flag_00;
    uint8_t x = weapon(m, ram_05C1_wpn), offset = weapon(m, ram_wpn_spd_X_lo);
    bool hidden = false;
    if (!(offset & 0x80)) {
        if (weapon(m, ram_061D_wpn_damage) != 0) {
            hidden = x < offset || uint8_t(x - offset) < 0x08;
            x = uint8_t(x - offset);
        } else {
            hidden = x + offset > 0xFF || uint8_t(x + offset) >= 0xF8;
            x = uint8_t(x + offset);
        }
    }
    if (hidden) ram(m, ram_plr_flags) = con_obj_flag_not_visible;
    else ram(m, ram_plr_pos_X_lo) = x;
    weapon(m, ram_061D_wpn_damage) ^= 0x01;
}

// ofs_031_0C_959B_04: the wave grows (its speed up by $10/256 per frame once past 8, at most 8).
void swap_wave_out(Machine& m) {
    if (--timer(m) == 0) {
        ram(m, ram_plr_flags) = con_obj_flag_not_visible;
        weapon(m, ram_wpn_anim_id) = 0;
        step(m)++;
        return;
    }
    unsigned v = weapon(m, ram_wpn_spd_X_fr) + weapon(m, ram_05D8_wpn);
    weapon(m, ram_wpn_spd_X_fr) = uint8_t(v);
    weapon(m, ram_wpn_spd_X_lo) = uint8_t(weapon(m, ram_wpn_spd_X_lo) + weapon(m, ram_05EF_wpn) + (v >> 8));
    if (weapon(m, ram_wpn_spd_X_lo) < 0x08) return;
    unsigned speed = (weapon(m, ram_05EF_wpn) << 8 | weapon(m, ram_05D8_wpn)) + 0x0010;
    weapon(m, ram_05D8_wpn) = uint8_t(speed);
    weapon(m, ram_05EF_wpn) = uint8_t(speed >> 8);
    if (weapon(m, ram_05EF_wpn) >= 0x08) {
        weapon(m, ram_05EF_wpn) = 0x08;
        weapon(m, ram_05D8_wpn) = 0;
    }
}

// ofs_031_0C_95E8_05: the other character: its banks, icons and palette type.
void swap_character(Machine& m) {
    far_call(m, 0x88, swapped_state);   // sub_E677
    if (ram(m, ram_plr_anim_id) == 0x48) ram(m, ram_plr_anim_id) = 0x04;
    ram(m, ram_player) ^= 0x01;
    ram(m, ram_plr_id) = ram(m, uint16_t(ram_0039 + ram(m, ram_player)));
    print_partner_portrait(m);
    display_subweapon(m);
    with_bank(m, 0x94, boss_colors);   // sub_E61E
    player_chr_banks(m);
    chr_sprite_banks(m);
    ram(m, ram_plr_type) = uint8_t(ram(m, ram_plr_id) << 1);
    ram(m, ram_plr_flags) = con_obj_flag_00;
    step(m)++;
}

// ofs_031_0C_9625_06: the wave shrinks back (its speed down by $10/256 per frame while past 8).
void swap_wave_in(Machine& m) {
    unsigned v = weapon(m, ram_wpn_spd_X_fr) - weapon(m, ram_05D8_wpn);
    weapon(m, ram_wpn_spd_X_fr) = uint8_t(v);
    uint8_t offset = uint8_t(weapon(m, ram_wpn_spd_X_lo) - weapon(m, ram_05EF_wpn) - ((v >> 8) & 1));
    weapon(m, ram_wpn_spd_X_lo) = offset;
    if (offset >= 0xF0) {   // below 0: done
        step(m)++;
        return;
    }
    if (offset >= 0x08) {
        unsigned speed = (weapon(m, ram_05EF_wpn) << 8 | weapon(m, ram_05D8_wpn)) - 0x0010;
        weapon(m, ram_05D8_wpn) = uint8_t(speed);
        weapon(m, ram_05EF_wpn) = uint8_t(speed >> 8);
        return;
    }
    weapon(m, ram_05D8_wpn) = 0x10;
    weapon(m, ram_05EF_wpn) = 0;
}

void swap_wave_out_moving(Machine& m) { wave_without_split(m); swap_wave_out(m); }        // 09
void swap_character_moving(Machine& m) { wave_without_split(m); swap_character(m); }      // 0A
void swap_wave_in_moving(Machine& m) { wave_without_split(m); swap_wave_in(m); }          // 0B

// ofs_031_0D_969F_08 and the like: the end: back to gameplay state `next`,
// pausing on, the wave's fields cleared.
void swap_end(Machine& m, uint8_t next) {
    ram(m, ram_002A_script) = next;
    ram(m, ram_plr_spr_A) = 0;
    set_pausing(m, true);
    for (uint16_t f : {ram_wpn_spd_X_lo, ram_wpn_spd_X_fr, ram_05C1_wpn, ram_05D8_wpn, ram_05EF_wpn, ram_wpn_config,
                       ram_061D_wpn_damage})
        weapon(m, f) = 0;
}

// ofs_031_0C_9660_07: (vertical) back in place, the split off.
void swap_settle_v(Machine& m) {
    ram(m, ram_plr_pos_X_lo) = weapon(m, ram_05C1_wpn);
    ram(m, ram_next_irq_handler) = con_irq_05;
    timer(m) = 0x3C;
    step(m)++;
}

// ofs_031_0D_9692_0C: (horizontal) back in place.
void swap_settle_h(Machine& m) {
    ram(m, ram_plr_pos_X_lo) = weapon(m, ram_05C1_wpn);
    timer(m) = 0x3C;
    step(m)++;
}

// ofs_031_0D_9682_07: the room's own IRQ split back (saved in ram_00A6-00A9).
void swap_settle_h_split(Machine& m) {
    ram(m, ram_next_irq_handler) = ram(m, ram_00A6_copy_003F_copy_irq_handler);
    ram(m, ram_0041_scanline) = ram(m, ram_00A7_copy_0041_scanline);
    ram(m, ram_0042_scanline) = ram(m, ram_00A8_copy_0042);
    ram(m, ram_for_5204) = ram(m, ram_00A9_copy_for_5204);
    swap_settle_h(m);
}

void swap_end_v(Machine& m) {   // ofs_031_0C_9671_08
    if (!flicker(m)) swap_end(m, con_002A_05);
}

void swap_end_h(Machine& m) {   // ofs_031_0D_969F_08
    if (!flicker(m)) swap_end(m, ram(m, ram_00AA_copy_002A_script));
}

using Step = void (*)(Machine&);

// (enhancement) fast swaps (Machine::tweaks.fast_swap): the other character
// at once, with the swap's sound and a short flicker of the palettes,
// instead of 4 seconds of flicker and wave.
constexpr uint8_t kFastSwapFlicker = 8;

void fast_swap(Machine& m, bool vertical) {
    if (step(m) == 0) {
        swap_start(m);
        sound::cut_after_first_part(m, con_sfx_swap_player);
        weapon(m, ram_wpn_anim_id) = 0;   // (an attack's whip goes, as when the wave hides it)
        swap_character(m);
        timer(m) = kFastSwapFlicker;
        return;
    }
    if (vertical)
        swap_end_v(m);
    else
        swap_end_h(m);
}

}  // namespace

// loc_0x00147A_swap_players_V (gameplay state 0C)
void swap_players_v(Machine& m) {
    if (m.tweaks.fast_swap) {
        fast_swap(m, true);
        return;
    }
    static const Step kSteps[14] = {swap_start,          swap_flicker,         swap_wave_start, swap_split_v,
                                    swap_wave_out,       swap_character,       swap_wave_in,    swap_settle_v,
                                    swap_end_v,          swap_wave_out_moving, swap_character_moving,
                                    swap_wave_in_moving, swap_settle_v,        swap_end_v};
    uint8_t k = step(m);
    if (k < 14) kSteps[k](m);
}

// loc_0x00149B_swap_players_H (gameplay state 0B)
void swap_players_h(Machine& m) {
    if (m.tweaks.fast_swap) {
        fast_swap(m, false);
        return;
    }
    static const Step kSteps[14] = {swap_start,          swap_flicker,         swap_wave_start, swap_split_h,
                                    swap_wave_out,       swap_character,       swap_wave_in,    swap_settle_h_split,
                                    swap_end_h,          swap_wave_out_moving, swap_character_moving,
                                    swap_wave_in_moving, swap_settle_h,        swap_end_h};
    uint8_t k = step(m);
    if (k < 14) kSteps[k](m);
}

namespace {

// --- Rooms with a raster effect -----------------------------------------------------------------

}  // namespace

// sub_0x001712: the room's effect (tbl_9730) in ram_007D (C set), or none (0).
bool room_effect(Machine& m) {
    uint8_t y = find_room(m, lbl::tbl_9730);
    bool found = m.read(uint16_t(lbl::tbl_9730 + y)) != 0xFF;
    ram(m, ram_007D) = found ? m.read(uint16_t(lbl::tbl_9730 + y + 3)) : 0;
    return found;
}

// sub_0x0016E0: C set while the character climbs stairs (states $0E-$15)
// above line $70 with the camera at the effect's spot (tbl_96FA).
// (enhancement) With stair jumps the character can land on those stairs
// past the spot (it is at their first steps: Sunken City's exit up to its
// last room), and climbing on would never come to it: on the stairs up to
// 96 pixels past it, the way they rise (ram_05EF_plr: 1 up to the left),
// counts too, standing or climbing on them. (Else the character climbs
// off the screen's top: a fall, and the room starts again.)
bool on_effect_stairs(Machine& m) {
    uint8_t state = ram(m, ram_plr_state);
    if (state < 0x0E || state >= 0x16) return false;
    if (ram(m, ram_plr_pos_Y_lo) >= 0x70) return false;
    uint8_t y = uint8_t((ram(m, ram_007D) & 0x0F) << 1);
    const uint8_t hi = m.read(uint16_t(lbl::tbl_96FA + y)), lo = m.read(uint16_t(lbl::tbl_96FA + y + 1));
    if (hi == ram(m, ram_cam_pos_hi) && lo == ram(m, ram_cam_pos_lo)) return true;
    if (!m.tweaks.stair_jumps || (ram(m, ram_blk_scroll_type) & 0x80)) return false;   // (horizontal rooms)
    if (state < con_plr_state_idle_on_stairs) return false;   // (on them: not walking to their foot)
    const int spot = hi << 8 | lo, cam = ram(m, ram_cam_pos_hi) << 8 | ram(m, ram_cam_pos_lo);
    if (spot == 0) return false;   // (at the room's left end the camera stays there: never past it)
    const int past = ram(m, ram_05EF_plr) != 0 ? spot - cam : cam - spot;
    return past > 0 && past <= 0x60;
}

// sub_0x0017F1: the effect's IRQ handler (24 for effect $31, else 13) at
// line $2E, the second split from tbl_97FA.
void effect_irq(Machine& m) {
    uint8_t second = m.read(uint16_t(lbl::tbl_97FA + (ram(m, ram_007D) & 0x0F)));
    set_irq(m, ram(m, ram_007D) == 0x31 ? con_irq_24 : con_irq_13, 0x2E, second);
}

// sub_0x001812: ram_0782-07C1 cleared, IRQ handler 02 (second split from tbl_981C).
void effect_irq_02(Machine& m) {
    for (uint8_t y = 0; y < 0x40; y++) ram(m, uint16_t(ram_0782 + y)) = 0;
    uint8_t second = m.read(uint16_t(lbl::tbl_981C + (ram(m, ram_007D) & 0x0F)));
    set_irq(m, con_irq_02, 0x2E, second);
}

}  // namespace game
