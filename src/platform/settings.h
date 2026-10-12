#pragma once
// The player's settings (the in-game menu, platform/menu.h), kept in
// cv3.ini next to the executable. Every addition is off by default: the
// defaults show the game as the NES does.
#include <string>

struct Settings {
    // Display
    enum class Filter { Sharp, SharpSmooth, Smooth, Scanlines };
    enum class Aspect { Square, Nes, Wide4x3 };
    Filter filter = Filter::Sharp;   // Sharp: whole-number scaling, square pixels
    Aspect aspect = Aspect::Square;  // Nes: the 8:7 pixels of a TV; Wide4x3: stretched to 4:3
    bool fullscreen = false;
    bool smooth_motion = false;      // in-between pictures on 120 Hz+ displays (platform/inbetween.h)
    int run_ahead = 0;               // frames (0-2): input lag removed by running ahead
    bool vsync = true;
    int window_scale = 3;

    // Gameplay: past the NES's limits
    bool unlimited_sprites = false;  // all sprites on a line, not just 8
    bool no_flicker = false;         // sprites drawn in the same order every frame
    bool widescreen = false;         // 16:9: the room's background continued past the screen's edges

    // Gameplay: conveniences
    bool air_control = false;        // Left and Right steer while jumping or falling
    bool fast_doors = false;         // going through a door takes 2.5 seconds instead of 7
    bool stair_jumps = false;        // A jumps off stairs; Up held lands on them
    bool fast_swap = false;          // Select swaps characters at once
    bool modern_difficulty = false;  // unlimited lives: no game over, deaths restart at the checkpoint

    // New game: the enemy randomizer (game/randomizer.h; chosen on the
    // start-up menu, fixed for the game)
    bool random_enemies = false;     // every enemy a spawner makes a random one
    bool random_anywhere = false;    // any enemy anywhere (else one for the same kind of place)
    bool random_streams = false;     // the spawners that keep making enemies too
    bool random_bosses = false;      // the bosses fight in each other's rooms
    bool random_start = false;       // a new game starts as a random character
    bool random_allies = false;      // the partners join where others would
    bool famicom_music = false;      // the Famicom version's soundtrack (platform/music.h)

    // The file: `cv3.ini` in the executable's directory.
    static std::string default_path();
    bool load(const std::string& path);   // false if missing or unreadable (defaults kept)
    bool save(const std::string& path) const;
};

const char* filter_name(Settings::Filter f);
const char* aspect_name(Settings::Aspect a);
