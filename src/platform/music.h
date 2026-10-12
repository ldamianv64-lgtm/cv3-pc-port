#pragma once
// The Famicom soundtrack (a PC option): the music of the Famicom version,
// Akumajou Densetsu, from MP3 files the player supplies, in place of the
// NES music.
//
// The NES sound engine keeps running as always (the game's timing and its
// sound effects are untouched); with Machine::tweaks.famicom_music it leaves
// its music channels out of the mix (game/sound.cpp). After each game frame,
// FamicomMusic looks at which music the engine plays (sound::music_state)
// and streams the matching file: a new id starts its track, the pause holds
// it, a fade-out fades it, and when the engine's music stops, a looping
// track stops while a jingle plays to its end.
//
// The files are named "NN-title.mp3" (the soundtrack album's numbering, see
// kTracks in music.cpp). Rips of looping songs play them twice or so, then
// fade out; to loop them seamlessly the player finds where each one repeats
// (in a background thread, while the track starts playing): the NES song's
// loop length, from running its sound engine until the state repeats, picks
// among the lengths at which the file's spectrum repeats. Files without a
// fade at the end (jingles, the ending) play once.
#include <SDL.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "runtime/machine.h"
#include "runtime/rom.h"

class FamicomMusic {
public:
    explicit FamicomMusic(const Rom& rom);
    ~FamicomMusic();
    FamicomMusic(const FamicomMusic&) = delete;
    FamicomMusic& operator=(const FamicomMusic&) = delete;

    // Looks for the files in `dir`; how many of the soundtrack's were found.
    int open(const std::string& dir);
    bool available() const { return found_ > 0; }
    // After a game frame: follows the engine's music and adds the track to
    // `audio` (the frame's mono samples at `rate` Hz).
    void frame(const Machine& m, std::vector<int16_t>& audio, int rate);
    // Stops the track (the option switched off).
    void stop();

    // The NES song `id`'s loop, in sound-engine ticks (frames): false if it
    // ends by itself.
    static bool nes_loop(const Rom& rom, uint8_t id, int& intro, int& length);
    // --music-loops: every track's loop, as found (blocks until analysed).
    void print_loops();

    struct Loop {
        bool loops = false;              // else the file plays once
        int64_t start = 0, end = 0;      // at `end` playback continues from `start` (frames of the file)
    };

private:
    struct Track;
    struct Analysis;

    const Rom& rom_;
    std::string files_[32];   // by track number
    int found_ = 0;

    std::unique_ptr<Track> track_;
    std::vector<std::pair<SDL_Thread*, std::shared_ptr<Analysis>>> threads_;   // analyses started
    int track_no_ = 0;          // playing (0: none)
    uint8_t last_id_ = 0;       // the engine's music last frame
    float fade_ = 1;            // a fade-out at the end of a looping track's NES music
    bool fading_out_ = false;

    void start(int no);
};
