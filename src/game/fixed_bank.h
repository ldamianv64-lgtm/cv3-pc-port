#pragma once
// The fixed bank's small routines (fixed_bank.cpp) and static screens
// (static_screens.cpp).
#include <cstdint>
#include <type_traits>

#include "runtime/machine.h"

namespace game {

// The trampolines' far calls: f(m) with `bank` mapped, then the bank mapped
// before it mapped back (A and N/Z as that last switch leaves them); f's
// result is returned. far_call keeps the old bank in ram_0022_prg_bank as
// sub_E2E0_prg_bankswitch and loc_E67F_restore_prg_bank do (so a nested
// far_call overwrites it); with_bank keeps ram_prg_bank on the stack.
void far_call_enter(Machine& m, uint8_t bank);
void far_call_leave(Machine& m);
uint8_t with_bank_enter(Machine& m, uint8_t bank);
void with_bank_leave(Machine& m, uint8_t back);

template <class F>
auto far_call(Machine& m, uint8_t bank, F&& f) {
    far_call_enter(m, bank);
    if constexpr (std::is_void_v<decltype(f(m))>) {
        f(m);
        far_call_leave(m);
    } else {
        auto result = f(m);
        far_call_leave(m);
        return result;
    }
}

// in_bank_then: f with `bank` mapped, then bank `back` (the trampolines
// that map a fixed bank afterwards).
template <class F>
auto in_bank_then(Machine& m, uint8_t bank, F&& f, uint8_t back) {
    with_bank_enter(m, bank);
    if constexpr (std::is_void_v<decltype(f(m))>) {
        f(m);
        with_bank_leave(m, back);
    } else {
        auto result = f(m);
        with_bank_leave(m, back);
        return result;
    }
}

template <class F>
auto with_bank(Machine& m, uint8_t bank, F&& f) {
    uint8_t back = with_bank_enter(m, bank);
    if constexpr (std::is_void_v<decltype(f(m))>) {
        f(m);
        with_bank_leave(m, back);
    } else {
        auto result = f(m);
        with_bank_leave(m, back);
        return result;
    }
}

// sub_0x03E676: no scanline IRQ (handler $80 next frame), vertical
// nametable mapping, CHR config 0.
void no_split(Machine& m);
// sub_F753 / F757 / F75B / F75F: $5105's nametable mapping for the next frame.
void nametable_mapping(Machine& m, uint8_t v);
void room_look(Machine& m);           // sub_E5D3: the room's palettes, CHR banks, animated tiles
void spawn_and_load(Machine& m);      // sub_E5EC: the spawners and level objects across the screen
void clear_all_objects(Machine& m);   // sub_E7F7_clear_all_objects_data: slots 1-$16
uint8_t find_empty_slot(Machine& m);  // sub_FEB9: the first free slot of 1-$0C, else $0D
void clear_object_speed(Machine& m, uint8_t x);   // sub_FEC8_clear_XY_speed
void clear_object_state(Machine& m, uint8_t x);   // sub_FED7: speed and data
void stun_look(Machine& m, uint8_t x);            // sub_FF8A: palette 4, the stun flag kept
void blank_2780(Machine& m);          // sub_E8E3: the bottom rows of nametable $2400 blank
void camera_right(Machine& m);        // sub_FB69_move_camera_right_1_pixel
void camera_left(Machine& m);         // sub_FB77_move_camera_left_1_pixel
// sub_0x03FB95 / sub_FB89: the player and the HUD's icons hidden
// (con_obj_flag_not_visible) or shown (con_obj_flag_00).
void player_and_icons(Machine& m, uint8_t flags);

// Static screens, drawn with rendering off: list `screen` of
// tbl_EC77_static_screen_data from the bank mapped (sub_EC04_draw_screen)
// or from `bank` (sub_EBD5_draw_screen); or the list at $00/$01 from `bank`
// at `ppu_address` (sub_0x03EBF0_draw_screen).
void draw_list(Machine& m, uint8_t screen);
void draw_screen(Machine& m, uint8_t bank, uint8_t screen);
void draw_screen_at(Machine& m, uint8_t bank, uint16_t ppu_address);
// sub_0x03FBA5_get_byte_from_credits_screen_data: byte y of the credits'
// data (bank $9C) at ram_0008; bank $94 after.
uint8_t credits_data_byte(Machine& m, uint8_t y);
// sub_0x03FEAC: the player standing on object x (by its height class and
// the character); bank $9C after.
void player_on_object(Machine& m, uint8_t x);

void clear_nametables(Machine& m);    // sub_EBFD_clear_nametables: all four blank
void draw_title_screen(Machine& m);   // sub_EBB9_draw_title_screen

}  // namespace game
