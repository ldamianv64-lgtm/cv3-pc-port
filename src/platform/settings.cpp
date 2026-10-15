#include "platform/settings.h"

#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>

namespace {

const char* const kFilters[] = {"sharp", "sharp-smooth", "smooth", "scanlines"};
const char* const kAspects[] = {"square", "nes", "4:3"};

template <class E, size_t N>
bool parse_enum(const std::string& v, const char* const (&names)[N], E& out) {
    for (size_t i = 0; i < N; i++)
        if (v == names[i]) {
            out = E(i);
            return true;
        }
    return false;
}

bool parse_bool(const std::string& v, bool& out) {
    if (v == "on" || v == "1" || v == "true") out = true;
    else if (v == "off" || v == "0" || v == "false") out = false;
    else return false;
    return true;
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

}  // namespace

const char* filter_name(Settings::Filter f) { return kFilters[int(f)]; }
const char* aspect_name(Settings::Aspect a) { return kAspects[int(a)]; }

// Next to the executable (an unzipped release), unless that folder can't be
// written (one installed for all users): then the user's own folder
// (SDL_GetPrefPath: %APPDATA%\cv3, ~/.local/share/cv3). The save slots go
// next to it.
std::string Settings::default_path() {
    std::string dir;
    if (char* base = SDL_GetBasePath()) {
        dir = base;
        SDL_free(base);
    }
    std::string path = dir + "cv3.ini";
    if (FILE* f = std::fopen(path.c_str(), "a")) {
        std::fclose(f);
        return path;
    }
    if (char* pref = SDL_GetPrefPath("", "cv3")) {
        path = std::string(pref) + "cv3.ini";
        SDL_free(pref);
    }
    return path;
}

bool Settings::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq)), v = line.substr(eq + 1);
        v = trim(v.substr(0, v.find('#')));   // (save() writes comments after some values)
        bool ok = true;
        if (key == "filter") ok = parse_enum(v, kFilters, filter);
        else if (key == "aspect") ok = parse_enum(v, kAspects, aspect);
        else if (key == "fullscreen") ok = parse_bool(v, fullscreen);
        else if (key == "smooth_motion") ok = parse_bool(v, smooth_motion);
        else if (key == "vsync") ok = parse_bool(v, vsync);
        else if (key == "unlimited_sprites") ok = parse_bool(v, unlimited_sprites);
        else if (key == "no_flicker") ok = parse_bool(v, no_flicker);
        else if (key == "widescreen") ok = parse_bool(v, widescreen);
        else if (key == "fast_doors") ok = parse_bool(v, fast_doors);
        else if (key == "air_control") ok = parse_bool(v, air_control);
        else if (key == "stair_jumps") ok = parse_bool(v, stair_jumps);
        else if (key == "fast_swap") ok = parse_bool(v, fast_swap);
        else if (key == "modern_difficulty") ok = parse_bool(v, modern_difficulty);
        else if (key == "random_enemies") ok = parse_bool(v, random_enemies);
        else if (key == "random_anywhere") ok = parse_bool(v, random_anywhere);
        else if (key == "random_streams") ok = parse_bool(v, random_streams);
        else if (key == "random_bosses") ok = parse_bool(v, random_bosses);
        else if (key == "random_start") ok = parse_bool(v, random_start);
        else if (key == "random_allies") ok = parse_bool(v, random_allies);
        else if (key == "famicom_music") ok = parse_bool(v, famicom_music);
        else if (key == "run_ahead") run_ahead = std::clamp(std::atoi(v.c_str()), 0, 2);
        else if (key == "window_scale") window_scale = std::clamp(std::atoi(v.c_str()), 1, 8);
        if (!ok) std::fprintf(stderr, "cv3: %s: unknown value '%s' for %s\n", path.c_str(), v.c_str(), key.c_str());
    }
    return true;
}

bool Settings::save(const std::string& path) const {
    std::ofstream out(path);
    if (!out) return false;
    auto onoff = [](bool b) { return b ? "on" : "off"; };
    out << "# Castlevania III settings (the in-game menu writes this file; Esc opens it).\n"
        << "filter = " << filter_name(filter) << "        # sharp, sharp-smooth, smooth, scanlines\n"
        << "aspect = " << aspect_name(aspect) << "        # square, nes (8:7 pixels), 4:3\n"
        << "fullscreen = " << onoff(fullscreen) << "\n"
        << "smooth_motion = " << onoff(smooth_motion) << "\n"
        << "run_ahead = " << run_ahead << "\n"
        << "vsync = " << onoff(vsync) << "\n"
        << "window_scale = " << window_scale << "\n"
        << "unlimited_sprites = " << onoff(unlimited_sprites) << "\n"
        << "no_flicker = " << onoff(no_flicker) << "\n"
        << "widescreen = " << onoff(widescreen) << "\n"
        << "air_control = " << onoff(air_control) << "\n"
        << "stair_jumps = " << onoff(stair_jumps) << "\n"
        << "fast_swap = " << onoff(fast_swap) << "\n"
        << "modern_difficulty = " << onoff(modern_difficulty) << "\n"
        << "random_enemies = " << onoff(random_enemies) << "\n"
        << "random_anywhere = " << onoff(random_anywhere) << "\n"
        << "random_streams = " << onoff(random_streams) << "\n"
        << "random_bosses = " << onoff(random_bosses) << "\n"
        << "random_start = " << onoff(random_start) << "\n"
        << "random_allies = " << onoff(random_allies) << "\n"
        << "fast_doors = " << onoff(fast_doors) << "\n"
        << "famicom_music = " << onoff(famicom_music) << "\n";
    return bool(out);
}
