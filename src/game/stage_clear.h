#pragma once
// The end of a stage (stage_clear.cpp, bank $82): run with bank $82 mapped.
#include <cstdint>

#include "runtime/machine.h"

namespace game {

void stage_tally(Machine& m);       // sub_0x004011: time, hearts and health
void stage_fade_out(Machine& m);    // sub_0x00429E: into the partner scene
void stage_meet(Machine& m);        // sub_0x0043DF: the partner next to the player

// The partner scene (partner_scene.cpp): its step (sub_0x00446E), its
// objects (loc_0x0054C8), and its screen drawn in at its start (sub_9181).
void partner_scene_step(Machine& m);
void scene_objects(Machine& m);
void draw_scene_screen(Machine& m);

}  // namespace game
