#pragma once
// The opening and the screens around starting a game (bank $82), run with
// bank $82 mapped: the title's intro (title_screens.cpp), the prayer, name
// entry and the password screens.
#include <cstdint>

#include "runtime/machine.h"

namespace game {

void title_intro(Machine& m);      // sub_0x0067D3: a step of the intro
void prayer(Machine& m);           // loc_0x00661C_prayer_handler: main script 09
void enter_your_name(Machine& m);  // loc_0x006F75: main script 0A (name_password.cpp)
void show_password(Machine& m);    // loc_0x0075B2: main script 0B

// (internal to the intro, shared by its steps)
void fade_in(Machine& m);
void reset_all(Machine& m);

}  // namespace game
