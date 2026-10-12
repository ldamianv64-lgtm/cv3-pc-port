#pragma once
// Sound engine (bank_98.asm $875E-$8F22 and bank___8001_875D.asm), rewritten
// in C++. See sound.cpp for how it works.
#include <cstdint>

#include "runtime/machine.h"

namespace game::sound {

// Sound ids (con_sfx_*, con_music_*, con_dmc_* in bank_val.inc).
constexpr uint8_t kFirstMusic = 0x4E;   // 01-4D sound effects, 4E-6C music
constexpr uint8_t kFirstDmc = 0x6D;     // 6D-7C DPCM samples

// loc_8837_play_sound: starts sound effect, music or DPCM sample `id`.
void play(Machine& m, uint8_t id);
// sub_0x0309EE_update_sound_engine: one tick (once per frame).
void update(Machine& m);
// loc_875E_disable_sound_engine: stops all music and sound effects except
// the extra-life jingle.
void stop(Machine& m);
// sub_0x0307F2: silences the APU channels without stopping anything.
void silence(Machine& m);

// (enhancement) After play(m, id): the effect ends when its stream starts a
// second part (a new note length / duty / sweep header), as it would at its
// end (fast swaps keep only the swap sound's first sweep).
void cut_after_first_part(Machine& m, uint8_t id);

// The music the engine is playing (for platform/music.h): its id (0: none),
// whether the pause or the game (kMusicMuted) silences it, and how far it
// has faded out (each step takes 1 off every volume, out of 15).
struct MusicState {
    uint8_t id = 0;
    bool paused = false, muted = false;
    uint8_t fade = 0;
};
MusicState music_state(const Machine& m);

}  // namespace game::sound
