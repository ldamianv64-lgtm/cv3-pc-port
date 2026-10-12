#pragma once
// The player (bank_9C.asm), rewritten in C++ step by step. See player.cpp.
#include "runtime/machine.h"

namespace game {

// sub_0x038A31: the player's part of a frame of play. Expects bank $9C.
void player_frame(Machine& m);

// Bank $9C's entry points for the rest of the game (player_entries.cpp).
void ride_auto_scroll(Machine& m);     // sub_8570: moving with a self-scrolling room's camera
void camera_to_room_end(Machine& m);   // sub_8588: a room entered past its ends
void place_after_stairs(Machine& m);   // sub_85B8: off the stairs between rooms
void center_camera(Machine& m);        // sub_8642: the camera on the player
void behind_background(Machine& m);    // sub_8529: sprite priority in some rooms' bands
void stage_music(Machine& m);          // loc_BC29: the stage's music, once
void drowning_splash(Machine& m);      // sub_8C58: three drowning bubbles
void decrease_lives(Machine& m);       // sub_896E: one life less (BCD)
void decrease_timer(Machine& m);       // sub_89A3: the level timer down by one (BCD)
// Stairs: a step up or down (loc_9B8E / loc_9B9A), any step (loc_9BAF:
// the climbing frame, tbl_9BDC_speed's offset), the climbing animation's
// next frame (sub_9AB0).
void step_up_or_down(Machine& m, bool up);
void stair_step(Machine& m, uint8_t frame, uint8_t y);
void climb_frame(Machine& m);

// tbl_A452: the player's routines the doppelganger (boss 0B) runs on its
// own slots (bank $9C mapped): 0 the take-off (buttons in $10), 1 the jump
// arc, 2 the fall arc, 3 a subweapon thrown (Y the player, $08 which), 4
// a subweapon's frame, 5 the throwing animation, 6 fireballs, 7 the whip
// (slot 1 swinging). x is the slot, and as the routine leaves it; the
// result is the carry it leaves where the callers read it.
bool doppelganger_routine(Machine& m, uint8_t& x, uint8_t k);

}  // namespace game
