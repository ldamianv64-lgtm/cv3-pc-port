// The game code in the data banks $8A, $8C, $8E and $90 (whose rest is
// room data and the sound engine):
//
// - bank $8E: doors (the player walking into one: gameplay state 08) and
//   stairs (the foot of one under the player, for up or down);
// - bank $8C: the direction finder (8 or 16 directions toward a point),
//   and an object's pieces on dying;
// - bank $8A: breaking an object into rubble, and a scene's palettes;
// - bank $90: an object's look from tbl_BE49.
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

// --- Bank $8E: doors and stairs ----------------------------------------------------------------

}  // namespace

// sub_0x01F4BE_check_player_collision_with_doors (X = the side): the
// room's door (tbl_B66D_doors_data: part, screen, side, two heights, the
// part beyond) at the screen's edge. C set at a door; walking into it
// starts gameplay state 08.
bool find_door(Machine& m) {
    uint8_t side = m.cpu.x;
    if (ram(m, ram_cam_pos_lo) != 0) return false;
    set_pointer(m, ram_0008_t014_data, word(m, uint16_t(lbl::tbl_B66D_doors_data + uint8_t(ram(m, ram_blk_id_hi) << 1))));
    ram(m, ram_0000_t10B) = uint8_t(ram(m, ram_blk_id_lo) << 1);
    uint8_t y = uint8_t(uint8_t(ram(m, ram_0000_t10B) << 1) + ram(m, ram_0000_t10B));
    if (at_pointer(m, ram_0008_t014_data, y++) != ram(m, ram_blk_id_fr)) return false;
    if (at_pointer(m, ram_0008_t014_data, y++) != ram(m, ram_cam_pos_hi)) return false;
    if (at_pointer(m, ram_0008_t014_data, y++) != side) return false;
    auto near = [&](uint8_t height) {   // within 7 lines (the borrow's complement, not negated)
        uint8_t d = sbc(m, height, ram(m, ram_plr_pos_Y_lo), true);
        if (!m.cpu.c) d ^= 0xFF;
        return d < 0x08;
    };
    bool at_door = near(at_pointer(m, ram_0008_t014_data, y++));
    if (!at_door) at_door = near(at_pointer(m, ram_0008_t014_data, y));
    if (!at_door) return true;
    uint8_t state = ram(m, ram_plr_state);
    if (state == con_plr_state_34) {   // (Alucard flying through)
        if (ram(m, ram_plr_id) == con_player_Alucard) {
            ram(m, ram_plr_state) = con_plr_state_36;
            ram(m, ram_05D8_plr) = side;
        }
        return true;
    }
    if (state != con_plr_state_move_on_ground) return true;
    ram(m, ram_blk_id_fr) = at_pointer(m, ram_0008_t014_data, uint8_t(y + 1));
    ram(m, ram_camera_movement_direction) = side;
    ram(m, ram_plr_facing) = side ^ 0x01;
    ram(m, ram_plr_state) |= con_plr_state_80;
    ram(m, ram_plr_anim_id) = 0x02;
    ram(m, ram_002A_script) = con_002A_go_through_door;
    ram(m, ram_006B_subscript) = 0;
    return true;
}

// sub_0x01F54F_prepare_stairs_data_pointers: the part's stairs list (tbl_B7C6_stairs_data) in ram_data_stairs.
void stairs_pointer(Machine& m) {
    set_pointer(m, ram_0008_t013_data, word(m, uint16_t(lbl::tbl_B7C6_stairs_data + uint8_t(ram(m, ram_blk_id_hi) << 1))));
    uint8_t y = uint8_t(ram(m, ram_blk_id_lo) << 1);
    set_pointer(m, ram_000A_t00B_data, uint16_t(at_pointer(m, ram_0008_t013_data, y) | at_pointer(m, ram_0008_t013_data, uint8_t(y + 1)) << 8));
    y = uint8_t(ram(m, ram_blk_id_fr) << 1);
    ram(m, ram_data_stairs) = at_pointer(m, ram_000A_t00B_data, y++);
    ram(m, ram_data_stairs + 1) = m.cpu.a = at_pointer(m, ram_000A_t00B_data, y);
}

namespace {

// A stairs entry's first byte, for the way pressed: bit 7 set for stairs
// going down from here. The byte shifted (ram_000A), or false to skip it.
bool stairs_this_way(Machine& m, uint8_t v) {
    m.cpu.a = rc::asl(m.cpu, v);
    bool down = ram(m, ram_000E_t003_pressed_Up_or_Down) != 0;
    return down ? bool(m.cpu.c) : !m.cpu.c;
}

// Found: ram_000D which side of the player (0 right, 1 left).
bool stairs_found(Machine& m, uint8_t side) {
    ram(m, ram_000D_t003_where_are_stairs) = side;
    return true;
}

// loc_B568_vertical: in a vertical room, entries are (bit 7 the way, the
// screen and the line's high bits; the line; x). Within 6 lines and 11
// pixels.
bool stairs_vertical(Machine& m) {
    ram(m, ram_0008_t048) = ram(m, ram_cam_pos_hi);
    uint8_t line = sbc(m, ram(m, ram_plr_pos_Y_lo), 0x33, true);
    if (!m.cpu.c) return false;
    line = adc(m, line, ram(m, ram_cam_pos_lo), false);
    ram(m, ram_000C_t005) = line;
    if (m.cpu.c || line >= 0xF0) {
        ram(m, ram_000C_t005) = uint8_t(line + 0x10);
        ram(m, ram_0008_t048)++;
    }
    for (uint8_t y = 0;;) {
        uint8_t v = at_pointer(m, ram_data_stairs, y++);
        if (v == 0xFF) return false;
        if (!stairs_this_way(m, v)) {
            y = uint8_t(y + 2);
            continue;
        }
        ram(m, ram_000A_t01F) = m.cpu.a;
        uint8_t screen = rc::lsr(m.cpu, m.cpu.a) & 0x0F;   // (C clear: the SBC below takes one more)
        ram(m, ram_0009_t009) = screen;
        ram(m, ram_000D_t004) = sbc(m, at_pointer(m, ram_data_stairs, y++), ram(m, ram_000C_t005), m.cpu.c);
        ram(m, ram_000F_t00A) = sbc(m, screen, ram(m, ram_0008_t048), m.cpu.c);
        if (!m.cpu.c) {
            if (ram(m, ram_000F_t00A) != 0xFF) {
                y++;
                continue;
            }
            ram(m, ram_000F_t00A) = 0;
            ram(m, ram_000D_t004) = uint8_t((ram(m, ram_000D_t004) ^ 0xFF) + 0x01);
        }
        if (ram(m, ram_000F_t00A) != 0 || ram(m, ram_000D_t004) >= 0x07) {
            y++;
            continue;
        }
        uint8_t side = 0;
        uint8_t dx = sbc(m, at_pointer(m, ram_data_stairs, y), ram(m, ram_plr_pos_X_lo), true);
        if (!m.cpu.c) {
            side = 0x01;
            dx = uint8_t((dx ^ 0xFF) + 0x01);
        }
        ram(m, ram_000B_t006) = dx;
        if (dx >= 0x0C) {
            y++;
            continue;
        }
        return stairs_found(m, side);
    }
}

}  // namespace

// sub_0x01F602_check_stairs_if_pressed_down / sub_0x01F606_check_stairs_if_pressed_up:
// in a horizontal room, entries are (bit 7 the way and the height in 8s;
// x low; x high). Within 5 lines and 12 pixels; C set if found.
bool find_stairs(Machine& m, uint8_t down) {
    ram(m, ram_000E_t003_pressed_Up_or_Down) = down;
    if (ram(m, ram_blk_scroll_type) & 0x80) return stairs_vertical(m);
    ram(m, ram_000C_t006) = adc(m, ram(m, ram_plr_pos_X_lo), ram(m, ram_cam_pos_lo), false);
    ram(m, ram_0008_t061_cam_pos_hi) = uint8_t(ram(m, ram_cam_pos_hi) + 0x00 + (m.cpu.c ? 1 : 0));
    for (uint8_t y = 0;;) {
        uint8_t v = at_pointer(m, ram_data_stairs, y++);
        if (v == 0xFF) return false;
        if (!stairs_this_way(m, v)) {
            y = uint8_t(y + 2);
            continue;
        }
        ram(m, ram_000A_t01F) = m.cpu.a;
        uint8_t height = rc::asl(m.cpu, rc::asl(m.cpu, rc::asl(m.cpu, m.cpu.a)));
        uint8_t dy = sbc(m, height, ram(m, ram_plr_pos_Y_lo), m.cpu.c);   // (the shift's carry in)
        if (!m.cpu.c) dy ^= 0xFF;
        if (dy >= 0x06) {
            y = uint8_t(y + 2);
            continue;
        }
        ram(m, ram_000B_t006) = sbc(m, ram(m, ram_000C_t006), at_pointer(m, ram_data_stairs, y++), true);
        uint8_t hi = sbc(m, ram(m, ram_0008_t061_cam_pos_hi), at_pointer(m, ram_data_stairs, y), m.cpu.c);
        ram(m, ram_0009_tFFF_useless) = hi;
        if (m.cpu.c) {   // the stairs to the left
            if (hi != 0 || ram(m, ram_000B_t006) >= 0x0D) {
                y++;
                continue;
            }
            return stairs_found(m, 0x01);
        }
        if (hi != 0xFF || ram(m, ram_000B_t006) < 0xF3) {
            y++;
            continue;
        }
        ram(m, ram_000B_t006) = uint8_t((ram(m, ram_000B_t006) ^ 0xFF) + 0x01);
        return stairs_found(m, 0x00);
    }
}

namespace {

// --- Bank $8C ----------------------------------------------------------------------------------

}  // namespace

// sub_0x01BE9E: the direction from object x to point ($04, $05): 16ths of
// the distances' ratio (tbl_BEEA) turned into the quadrant (tbl_BFEA/BFEE)
// in $00.
void direction_toward(Machine& m) {
    uint8_t x = m.cpu.x;
    ram(m, ram_0000_t07A) = 0;
    uint8_t dx = sbc(m, ram(m, ram_0004_t013_pos_X_lo), obj(m, ram_obj_pos_X_lo, x), true);
    if (!m.cpu.c) {
        ram(m, ram_0001_t02C) = dx;
        ram(m, ram_0000_t07A) = 0x01;
        dx = uint8_t((ram(m, ram_0001_t02C) ^ 0xFF) + 0x01);
    }
    ram(m, ram_0001_t02C) = dx >> 4;
    uint8_t dy = sbc(m, ram(m, ram_0005_t009_pos_Y_lo), obj(m, ram_obj_pos_Y_lo, x), true);
    if (!m.cpu.c) {
        ram(m, ram_000A_t023) = dy;
        ram(m, ram_0000_t07A) |= 0x02;
        dy = uint8_t((ram(m, ram_000A_t023) ^ 0xFF) + 0x01);
    }
    m.cpu.y = adc(m, dy & 0xF0, ram(m, ram_0001_t02C), false);
    ram(m, ram_0001_t02D) = m.read(uint16_t(lbl::tbl_BEEA + m.cpu.y));
    m.cpu.y = ram(m, ram_0000_t07A);
    ram(m, ram_0000_t07B) = m.read(uint16_t(lbl::tbl_BFEA + m.cpu.y));
    if (m.read(uint16_t(lbl::tbl_BFEE + m.cpu.y)) != 0) ram(m, ram_0001_t02D) = uint8_t(0x08 - ram(m, ram_0001_t02D));
    ram(m, ram_0000_t07B) = uint8_t(ram(m, ram_0000_t07B) + ram(m, ram_0001_t02D));
}

// sub_0x01BE31: object x becomes the next piece of the dying object ram_009E
// (its count in the config's low bits, up to 4; tbl_BE75 by count, the
// kinds in tbl_BE82). C set if it did.
bool next_piece(Machine& m) {
    uint8_t x = m.cpu.x;
    clear_object_speed(m, x);
    uint8_t parent = ram(m, ram_009E_object_index);
    m.cpu.y = obj(m, ram_obj_id, parent);
    if (m.read(uint16_t(lbl::tbl_BE82 + m.cpu.y)) == 0) return false;
    obj(m, ram_obj_facing, x) = 0x01;   // facing left
    obj(m, ram_obj_flags, x) |= con_obj_flag_20;
    ram(m, ram_0000_t10C) = obj(m, ram_obj_config, parent) & 0xF0;
    uint8_t count = uint8_t((obj(m, ram_obj_config, parent) & 0x0F) + 0x01);
    if (count >= 0x04) count = 0x04;
    obj(m, ram_obj_config, parent) = count | ram(m, ram_0000_t10C);
    if (count == 0x01) return false;
    m.cpu.y = uint8_t(count << 1);
    obj(m, ram_obj_id, x) = m.read(uint16_t(lbl::tbl_BE75 + m.cpu.y));
    obj(m, ram_obj_ai_script, x) = m.read(uint16_t(lbl::tbl_BE75 + m.cpu.y + 1));
    obj(m, ram_obj_ai_subscript, x) = 0x04;
    return true;
}

namespace {

// --- Bank $8A ----------------------------------------------------------------------------------

// sub_BC0B_clear_some_object_data
void clear_some(Machine& m, uint8_t x) {
    for (uint16_t f : {ram_obj_ai_subscript, ram_obj_anim_id, ram_obj_type, ram_obj_0658_damage_type}) obj(m, f, x) = 0;
}

// sub_BC66_find_empty_object_slot_09_0C: Z set (A 0) and X the slot, else A 1.
bool free_slot_9_c(Machine& m) {
    for (uint8_t x = 0x09; x < 0x0D; x++) {
        m.cpu.x = x;
        if (obj(m, ram_obj_id, x) == 0) return true;
    }
    return false;
}

}  // namespace

// sub_0x017BD1: object x breaks (sound 38): rubble (object $6C, script $1B)
// in the free slots 9-$0C at its place. Object $5D takes its partner along;
// object $59 becomes eight pieces (tbl_BC5E).
void break_apart(Machine& m) {
    play_sound(m, con_sfx_38);
    uint8_t x = m.cpu.x;
    uint8_t id = obj(m, ram_obj_id, x);
    if (id == 0x59) {   // bra_BC2C_59
        for (uint8_t i = 1, y = 0; i < 0x09; i++, y++) {
            obj(m, ram_obj_config, i) = m.read(uint16_t(lbl::tbl_BC5E + y));
            obj(m, ram_obj_flags, i) = uint8_t((obj(m, ram_obj_flags, i) & ~con_obj_flag_02) | con_obj_flag_40);
            m.cpu.x = i;
            clear_object_speed(m, i);
            obj(m, ram_obj_id, i) = 0x6C;
            obj(m, ram_obj_ai_script, i) = 0x6B;
            obj(m, ram_obj_0658_damage_type, i) = 0;
            obj(m, ram_obj_ai_subscript, i) = 0;
        }
        m.cpu.x = ram(m, ram_006C_object_index);
        return;
    }
    if (id == 0x5D) {   // bra_BC1A_5D: its partner goes too
        uint8_t other = obj(m, ram_061D_obj, x);
        clear_some(m, other);
        obj(m, ram_obj_id, other) = 0;
        obj(m, ram_obj_ai_script, other) = 0;
        x = ram(m, ram_006C_object_index);
    }
    clear_some(m, x);   // loc_BBD1
    obj(m, ram_obj_id, x) = 0;
    ram(m, ram_0000_t10D_pos_X_lo) = obj(m, ram_obj_pos_X_lo, x);
    ram(m, ram_0001_t04B_pos_Y_lo) = uint8_t(obj(m, ram_obj_pos_Y_lo, x) - 0x08);
    while (free_slot_9_c(m)) {
        uint8_t i = m.cpu.x;
        obj(m, ram_obj_pos_X_lo, i) = ram(m, ram_0000_t10D_pos_X_lo);
        obj(m, ram_obj_pos_Y_lo, i) = ram(m, ram_0001_t04B_pos_Y_lo);
        obj(m, ram_obj_id, i) = 0x6C;
        obj(m, ram_obj_ai_script, i) = 0x1B;
        obj(m, ram_obj_flags, i) = con_obj_flag_20 + con_obj_flag_40;
        clear_some(m, i);
    }
    m.cpu.x = ram(m, ram_006C_object_index);
}

// sub_0x017EC6_bg_and_spr_palette (A = which sprite palettes): the scene's
// background palette (tbl_BEED) and 8 sprite colors (tbl_BF01) over its end.
void scene_palettes(Machine& m) {
    uint8_t which = m.cpu.a;
    ram(m, ram_0016_t010_save_X) = m.cpu.x;
    uint8_t x = ram(m, ram_index_ppu_buffer);
    for (uint8_t y = 0;; y++) {
        uint8_t v = m.read(uint16_t(lbl::tbl_BEED_background_palette + y));
        m.ram[uint16_t(ram_ppu_buffer + x++)] = v;
        if (v == 0xFF) break;
    }
    ram(m, ram_index_ppu_buffer) = x;
    x = uint8_t(x - 0x09);
    for (uint8_t i = 0; i < 8; i++) m.ram[uint16_t(ram_ppu_buffer + x++)] = m.read(uint16_t(lbl::tbl_BF01_sprite_palette + which + i));
    ram(m, ram_0000_t110_colors_counter) = 0;
    write_ppu_data(m, con_98E4_3F00_0000);
}

namespace {

// --- Bank $90 ----------------------------------------------------------------------------------

}  // namespace

// sub_0x023E31: object x's flags, palette and animation from tbl_BE49 (by
// its id); its AI script marked started (bit 7).
void object_look(Machine& m) {
    uint8_t x = m.cpu.x;
    uint8_t y = uint8_t(obj(m, ram_obj_id, x) << 2);
    obj(m, ram_obj_spr_A, x) = m.read(uint16_t(lbl::tbl_BE49 + y + 3));
    obj(m, ram_obj_flags, x) = m.read(uint16_t(lbl::tbl_BE49 + y));
    ram(m, ram_0001_t05A) = m.read(uint16_t(lbl::tbl_BE49 + y + 1));
    uint8_t type = m.read(uint16_t(lbl::tbl_BE49 + y + 2));
    m.cpu.y = ram(m, ram_0001_t05A);
    objects::prepare_animation(m, x, type, m.cpu.y);
    m.cpu.a = rc::nz(m.cpu, uint8_t(0x80 | obj(m, ram_obj_ai_script, x)));
    obj(m, ram_obj_ai_script, x) = m.cpu.a;
}

}  // namespace game
