#pragma once
// Items (items.cpp, bank $96): pick-ups, drops and candles. Each works on
// the object in X (m.cpu.x) and may leave X changed, as the original does
// (back at ram_006C_object_index after a far call).
#include "runtime/machine.h"

namespace game {

void pick_up(Machine& m);               // sub_A0FC_item_pickup_handler: item x's effect
void drop_for_character(Machine& m);    // sub_A278: drop x for the character holding it
void candle(Machine& m);                // loc_A2E2: candle x broken, its item dropped
void convert_item(Machine& m);          // sub_A30B (A = the item): the character's version
void freeze_in_state_1b(Machine& m);    // sub_8131: enemies freeze while the floor vanishes
void enemy_damage_by_stage(Machine& m); // sub_0x02DFD9: the damage enemy x does

}  // namespace game
