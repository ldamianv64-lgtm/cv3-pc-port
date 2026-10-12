#pragma once
// (enhancement) The enemy randomizer, chosen before a new game
// (Tweaks::random_enemies): every enemy a spawner makes is a random one,
// rolled each time, from all the game's enemies but the bosses and the
// Medusa heads. With random_anywhere any enemy can come from any spawner,
// else only one for the same kind of place (ground, air, water, ceiling);
// with random_streams also the spawners that keep making enemies (zombies
// rising, bats, ...). With random_bosses the bosses drawn with sprites
// fight in each other's rooms (kBoss kinds, one per boss and home room:
// the room still decides what follows the fight, the orb, the next boss or
// a partner); the serpent / bone dragon, the coffin rooms, the final
// stage's boss and Dracula stay.
//
// The rooms only load their own enemies' sprites and colours, so an enemy
// away from home is drawn with its home room's (kEnemyKinds' art): the
// sprite engine hands each sprite its object's art (OamOwners::art), and
// the PPU fetches its tiles and colours from there (SpriteArt). The
// projectiles it throws take its art too.
#include <cstdint>
#include <cstdio>

#include "runtime/machine.h"

namespace game::randomizer {

enum Place : uint8_t { kNone, kGround, kAir, kWater, kCeiling, kBoss };

// An object id with the AI script a spawner starts it on, and its home
// room's art (and ram_00B0_oam_flag there).
struct EnemyKind {
    uint8_t id, script;
    Place place;   // kNone: changed where it is made, never given (the Medusa heads)
    uint8_t oam_flag;
    SpriteArt art;
    int8_t feet;   // ground kinds: its floor's distance below its Y (-1: not known)
};
struct SpawnerKind {
    Place place;   // kNone: left alone
    bool stream;   // keeps making enemies
};
// Made from the traces' spawn logs by tools/enemy_census.py (enemy_kinds.cpp).
extern const EnemyKind kEnemyKinds[];
extern const int kEnemyKindCount;
extern const SpawnerKind kSpawnerKinds[0x80];

// Spawner `spawner` made an enemy in object slot `slot` (spawners.cpp): a
// random one now, if the randomizer is on and the spawner is one it changes.
void spawned(Machine& m, uint8_t slot, uint8_t spawner);
// Object `child` made by object `parent` in its frame: what it throws or
// is made of takes its art (an enemy's: $40-$8F, not the flames nor
// items; a boss's: all but the orb).
void made_by(Machine& m, uint8_t child, uint8_t parent);
// Object slot's kind, if it has one (and is still the object it was given to).
const EnemyKind* kind_of(const Machine& m, uint8_t slot);
// The id the spawner made in `slot` before the randomizer changed it (the
// spawners' "at most N alike" counts those), else its id.
uint8_t spawned_id(const Machine& m, uint8_t slot);
// How far below object slot's Y the first block it could stand on is (a
// kind other than empty and sinking); -1 if none within 64 lines.
int floor_below(Machine& m, uint8_t slot);

// The id of the boss object `slot` stands in for (the room's own, for the
// tables of where a boss's fight starts), else its own.
uint8_t room_boss_id(const Machine& m, uint8_t slot);

// After boss object x's frame, for a boss in another's room: its entrance
// (ram_07F3 bit 7, untouchable) ended as the game ends one if it has not
// in 8 seconds of the room being locked (one that waits for a place its
// home has, say); then in its fight, back in the screen's middle, at the
// height the room's boss starts at, when it has been off the screen for
// 1.5 seconds (one walking or hopping out of a room without its home's
// walls).
void keep_boss_in(Machine& m, uint8_t x);

// (Tests) the sprites on show from objects with a boss kind; their health
// all 0 (the fight then ends as when they are beaten).
int boss_sprites(const Machine& m);
void kill_bosses(Machine& m);

// (Tests) one line per object with a kind: frame, slot, id, kind, X (and
// the screen-over flag), Y, flags, AI script and subscript, HP.
void log_kinds(const Machine& m, std::FILE* f, long frame);

// A new game has begun (main_script.cpp's new_game, before the player is
// placed): with random_start, as a random one of the four, alone (the
// first of the two, ram_0039: Trevor may join later as an ally).
void new_game(Machine& m);
// The character a new game starts as (con_player_*).
uint8_t start_character(const Machine& m);
// Who joins where `home` (1 Sypha, 2 Grant, 3 Alucard) would: with
// random_allies the seed's shuffle of the three not started as (Trevor
// among them if the game did not start as him; Machine::ally_at); never
// one already of the two (then one who is not).
uint8_t ally_for(const Machine& m, uint8_t home);

// The allies' shuffle (Machine::ally_at) from Machine::random_seed.
void shuffle_allies(Machine& m);

// A new game: the random numbers from `seed` (and the allies' shuffle).
void seed(Machine& m, uint32_t seed);

}  // namespace game::randomizer
