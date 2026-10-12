// The fixed bank's small routines (bank_FF.asm $E593-$E818, $E8E3,
// $F753-$F767, $FB69-$FBF4, $FE9C-$FFC9): the far calls that map a bank,
// call a routine there and map a bank back, and the object and camera
// helpers around them.
//
// The original's far-call trampolines differ only in what they save and
// map back: the bank found mapped (its id byte at $8000, or ram_prg_bank:
// with_bank), the bank saved in ram_0022 (sub_E2E0_prg_bankswitch /
// loc_E67F_restore_prg_bank: far_call), or a fixed bank (in_bank_then).
#include "game/fixed_bank.h"

#include "game/bank80.h"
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

constexpr uint8_t B(uint8_t n) { return uint8_t(con_prg_bank + n); }

}  // namespace

void far_call_enter(Machine& m, uint8_t bank) { prg_bankswitch_saving_previous(m, bank); }
void far_call_leave(Machine& m) { prg_bankswitch(m, ram(m, ram_0022_prg_bank)); }

uint8_t with_bank_enter(Machine& m, uint8_t bank) {
    uint8_t back = ram(m, ram_prg_bank);
    prg_bankswitch(m, bank);
    return back;
}
void with_bank_leave(Machine& m, uint8_t back) { prg_bankswitch(m, back); }

// --- Far calls of their own ---------------------------------------------------------------------

// sub_E5D3: the room's palettes, character and room CHR banks, animated tiles (bank $80).
void room_look(Machine& m) {
    uint8_t saved = m.read(0x8000);
    prg_bankswitch(m, B(0x80));
    update_palettes(m);
    player_chr_banks(m);
    stage_chr_banks(m);
    animation_tile_lists(m);
    prg_bankswitch(m, saved);
}

// sub_E5EC: spawners (bank $94), the objects' frame end (sub_FDE3, bank
// $96), then the level objects' loading (bank $84; it returns for this).
void spawn_and_load(Machine& m) {
    prg_bankswitch(m, B(0x94));
    objects::load_spawners_across(m);
    prg_bankswitch(m, B(0x96));
    objects::object_frame(m);
    prg_bankswitch(m, B(0x84));
    objects::load_level_objects_across(m);
}

// sub_0x03FBA5_get_byte_from_credits_screen_data: byte y of the credits'
// data (bank $9C) at ram_0008; bank $94 after.
uint8_t credits_data_byte(Machine& m, uint8_t y) {
    prg_bankswitch(m, B(0x9C));
    uint8_t v = m.read(uint16_t((ram(m, ram_0008_t02E_credits_screen_data) | ram(m, ram_0008_t02E_credits_screen_data + 1) << 8) + y));
    prg_bankswitch(m, B(0x94));
    return v;
}

// sub_0x03FEAC: the player held by object x (bank $88's height tables by
// its kind, sub_0x01387D, and the character); bank $9C after. (The second
// subtraction takes the first's borrow, as the original's SBC without SEC.)
void player_on_object(Machine& m, uint8_t x) {
    prg_bankswitch(m, B(0x88));
    uint8_t kind = height_class(m, x);
    uint8_t top = obj(m, ram_obj_pos_Y_lo, x), lift = m.read(uint16_t(lbl::tbl_0x013893_pos_Y_lo + kind));
    uint8_t height = m.read(uint16_t(lbl::tbl_0x0138E1_pos_Y_lo + ram(m, ram_copy_plr_id)));
    ram(m, ram_plr_pos_Y_lo) = uint8_t(top - lift - height - (top < lift ? 1 : 0));
    prg_bankswitch(m, B(0x9C));
}

// --- Helpers -----------------------------------------------------------------------------------

// sub_0x03E676: no scanline IRQ (handler $80 next frame), vertical nametable mapping, CHR config 0.
void no_split(Machine& m) {
    ram(m, ram_for_5105) = 0x44;
    ram(m, ram_irq_handler) = con_irq_00;
    ram(m, ram_for_5204) = 0;
    ram(m, ram_0072_chr_banks_config) = 0;
    ram(m, ram_next_irq_handler) = con_irq_80;
}

// sub_E7F7_clear_all_objects_data: slots 1-$16.
void clear_all_objects(Machine& m) {
    for (uint8_t x = 1; x < 0x17; x++)
        for (uint16_t f : {ram_obj_anim_id, ram_obj_pos_Y_lo, ram_obj_pos_X_lo, ram_obj_spr_A, ram_obj_flags, ram_obj_type,
                           ram_obj_facing, ram_obj_id})
            obj(m, f, x) = 0;
}

// sub_E8E3: the bottom two rows of nametable $2400 ($2780) blank.
void blank_2780(Machine& m) {
    ram(m, ram_ppu_address_lo) = 0x80;
    ram(m, ram_ppu_address_hi) = 0x27;
    uint8_t x = open_record(m, con_buf_mode_01);
    for (int i = 0; i < 0x40; i++) ram(m, uint16_t(ram_ppu_buffer + x++)) = 0;
    close_record(m, x);
}

// sub_F753_prepare_single_screen_fill_mode_nametable_mapping and the like.
void nametable_mapping(Machine& m, uint8_t v) { ram(m, ram_for_5105) = v; }

// sub_FB69_move_camera_right_1_pixel / sub_FB77_move_camera_left_1_pixel
static void move_camera(Machine& m, int dx) {
    uint16_t at = uint16_t((ram(m, ram_cam_pos_hi) << 8 | ram(m, ram_cam_pos_lo)) + dx);
    ram(m, ram_cam_pos_lo) = uint8_t(at);
    ram(m, ram_cam_pos_hi) = uint8_t(at >> 8);
}
void camera_right(Machine& m) { move_camera(m, 1); }
void camera_left(Machine& m) { move_camera(m, -1); }

// sub_0x03FB95 / sub_FB89: the player and the HUD's icons (slots 18, 19) hidden, or shown.
void player_and_icons(Machine& m, uint8_t flags) {
    ram(m, ram_plr_flags) = flags;
    obj(m, ram_obj_flags, con_obj_index_18) = flags;
    obj(m, ram_obj_flags, con_obj_index_19) = flags;
}

// sub_0x03FEC9_find_empty_object_slot_01_0C: the first free slot of
// 1-$0C, else $0D.
uint8_t find_empty_slot(Machine& m) {
    uint8_t x = 1;
    while (x < 0x0D && obj(m, ram_obj_id, x) != 0) x++;
    return x;
}

// sub_FEC8_clear_XY_speed
void clear_object_speed(Machine& m, uint8_t x) {
    for (uint16_t f : {ram_obj_spd_X_lo, ram_obj_spd_X_fr, ram_obj_spd_Y_lo, ram_obj_spd_Y_fr}) obj(m, f, x) = 0;
}

// sub_0x03FEE7_clear_object_speed_and_data
void clear_object_state(Machine& m, uint8_t x) {
    clear_object_speed(m, x);
    for (uint16_t f : {ram_obj_hp, ram_obj_068E, ram_obj_spr_A, ram_obj_flags, ram_obj_066A, ram_obj_stun_timer, ram_obj_pos_X_fr,
                       ram_obj_pos_Y_fr, ram_obj_ai_subscript, ram_05D8_t007, ram_obj_ai_script, ram_obj_config, ram_061D_obj,
                       ram_obj_0634, ram_obj_0646})
        obj(m, f, x) = 0;
}

// sub_0x03FF9A: object x stunned (palette 4, the stun's flag kept with its time).
void stun_look(Machine& m, uint8_t x) {
    obj(m, ram_obj_spr_A, x) = 0x04;
    obj(m, ram_obj_stun_timer, x) = uint8_t((obj(m, ram_obj_stun_timer, x) & 0x3F) | 0x40);
}

}  // namespace game
