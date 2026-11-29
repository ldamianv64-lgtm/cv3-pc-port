#pragma once
// Couch co-op, milestone 1 (see COOP_DESIGN.md): a second player that runs
// the player's own code. Player 2 lives in a saved copy of everything the
// player code owns (object slot 0, the weapon slots $13-$16, and the
// player's zero-page state). Each frame, after player 1's, that copy is
// swapped in, run through player_frame with pad 2's buttons, and swapped out.
// Everything shared (camera, level timer, lives, hearts, scripts) is put
// back afterwards, so only player 1 moves the camera and drives the game.
//
// Off unless Machine::tweaks.coop is set. Milestone 1 plays in horizontal
// rooms only. Not yet done: a second controller in the window, the HUD,
// vertical rooms, doors, different characters, drawing thrown subweapons.
// Player 2 that is hurt to death sits out 90 frames and comes back beside
// player 1 (the original's death would play the death music and end the level).
#include <functional>

#include "runtime/machine.h"

namespace game::coop {

// One frame of player 2, after player 1's player_frame (bank $9C mapped).
void player2_frame(Machine& m);

// After the camera has moved this frame: player 2 keeps its place in the world.
void scroll(Machine& m);

// Object x against player 2 and its weapons (called after player 1's contact).
void contact(Machine& m, uint8_t x);

// Run fn as player 2 (its state swapped in, as for contact): used for items it
// touches. What it gains in hearts and lives stays, since those are shared.
// Returns false, without running fn, when player 2 is not on the screen.
bool as_player2(Machine& m, const std::function<void()>& fn);

// The HUD's second bar (the boss bar's place and look, ram_hp_boss's row) shows
// player 2's health while it is in play and no boss has been hurt yet.
bool shows_player2_bar(const Machine& m);
uint8_t player2_hp(const Machine& m);

// Player 2's own hearts (the HUD prints them under its bar).
uint8_t player2_hearts(const Machine& m);

// The frame's sprite drawing (replaces sprites::draw when coop is on):
// player 2's body and whip are shown through spare object slots
// ($17, $1A, $1B, when free) for this one draw, then put back.
void draw(Machine& m);

// Forget player 2: it appears again beside player 1 on its next frame
// (a new level, a death, a new game).
void reset(Machine& m);

}  // namespace game::coop
