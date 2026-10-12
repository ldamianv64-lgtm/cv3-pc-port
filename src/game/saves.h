#pragma once
// (enhancement) Save slots: what the game's own password keeps (the name,
// the stage's checkpoint, the partner, the quest), taken as each stage
// starts, and a game started from it the way an accepted password starts
// one (main script $0E, as continuing: the stage from its start, lives,
// hearts and score anew). The enemy randomizer's choices and seed go with
// it. The platform keeps the slots in files (platform/main.cpp).
#include <cstdint>
#include <string>

#include "runtime/machine.h"

namespace game::saves {

struct Save {
    bool used = false;
    uint8_t name[8] = {};    // ram_name: the font's tiles ($50 up A-Z, 0 a space)
    uint8_t checkpoint = 0;  // ram_002E (tbl_8F9E's index)
    uint8_t partner = 0;     // ram_partner
    uint8_t quest = 0;       // ram_quest
    uint8_t stage = 0;       // ram_blk_id_hi, for showing it
    char stage_digit = '1';  // the stage's number as the status bar shows it
    bool random_enemies = false, random_anywhere = false, random_streams = false, random_bosses = false;
    bool random_allies = false, random_start = false;
    uint8_t first = 0;   // ram_0039: the first of the two (Trevor, unless a random start)
    uint32_t random_seed = 0;
};

// Playing (the platform saves when the stage, ram_blk_id_hi, has changed
// since the last save).
bool playing(const Machine& m);
// The game in progress as a save (the checkpoint of the stage's start, as
// set_checkpoint makes it on a game over).
Save capture(const Machine& m);
// At the title screen after power-on: the game from `s`, as an accepted
// password goes on (the randomizer's choices too).
void start(Machine& m, const Save& s);

// The name as text, in the game's letters; "" if none.
std::string name_text(const Save& s);

}  // namespace game::saves
