// Castlevania III PC port: SDL2 front end.
//
//   cv3 [rom.nes] [--headless] [--frames N] [--movie file.fm2 | --trace prefix]
//       [--shot FRAME:out.png]... [--scale N] [--wav out.wav]
//       [--interp | --lockstep] [--no-rewrites] [--skip-rewrite ADDR]...
//
// By default the game runs from the recompiled code, with the hand-written
// C++ of src/game/ replacing the routines it covers (--no-rewrites: pure
// recompiled code; --skip-rewrite: leave one rewrite out, for bisecting).
// --interp runs the original ROM in the 6502 interpreter instead.
// --lockstep runs the interpreter alongside and stops at the first frame
// where the state differs. With rewrites active the comparison ignores CPU
// timing and scratch RAM, and sound-engine timing differences are re-synced
// (see verify/lockstep.h).
//
// --trace replays an FCEUX trace (tools/record_trace.sh) one hardware game
// frame at a time, including lag frames and ram_random, and checks RAM
// against the trace's snapshots taken on hardware.
//
// --dump-ram PC:FRAME:file (with --interp --trace) writes RAM when PC is
// about to execute during game frame FRAME, for bisecting a mismatch with
// tools/fceux_dump.lua, which writes the same dump on hardware.
// --cpu-trace FROM:TO:FRAME:file logs every instruction from FROM to TO in
// that game frame, in the format of tools/fceux_cputrace.lua.

#define SDL_MAIN_HANDLED
#include <SDL.h>

#ifndef CV3_VERSION
#define CV3_VERSION "dev"   // a release's: tools/package_release.sh
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "game/randomizer.h"
#include "game/saves.h"
#include "game/sound.h"
#include "game/spawn_log.h"
#include "game/widescreen.h"
#include "platform/famicom_sound.h"
#include "platform/inbetween.h"
#include "platform/menu.h"
#include "platform/music.h"
#include "platform/png.h"
#include "platform/settings.h"
#include "recomp/rt.h"
#include "recomp/runner.h"
#include "runtime/frame.h"
#include "runtime/game.h"
#include "runtime/interp.h"
#include "runtime/machine.h"
#include "runtime/palette.h"
#include "runtime/rom.h"
#include "verify/fm2.h"
#include "verify/lockstep.h"
#include "verify/trace.h"

// gen/ram_names.cpp: bytes the disassembly names ram_XXXX_temp.

namespace {

struct RamDump {
    uint16_t pc;
    long game_frame;
    std::string path;
    bool done = false;
};

struct Options {
    std::string rom;
    std::string movie;
    std::string trace;
    std::string wav;
    bool headless = false;
    bool interp = false;
    bool lockstep = false;
    bool rewrites = true;
    std::vector<uint16_t> skip_rewrites;
    // --lowlevel: routines to run as low-level recompiled code (bisecting).
    std::vector<std::pair<unsigned, uint16_t>> lowlevel;
    std::string list_hits;
    std::string ram_liveness;   // --ram-liveness FILE (with --interp)
    long frames = -1;
    int scale = 0;               // 0: the settings' window scale
    bool vsync = true;
    bool fullscreen = false;
    bool pacing_stats = false;
    bool smooth = false;         // in-between frames (platform/inbetween.h)
    bool smooth_check = false;
    int run_ahead = -1;          // frames; -1 = default (1 when playing in a window)
    bool run_ahead_check = false;
    std::vector<std::pair<long, std::string>> smooth_shots;   // --smooth-shot FRAME:prefix
    std::vector<std::pair<long, std::string>> shots;
    std::vector<std::pair<long, std::string>> menu_shots;   // --menu-shot FRAME:out.png: with the menu over it
    std::vector<std::pair<long, std::string>> options_shots;   // --options-shot FRAME:out.png: the start-up options
    std::vector<std::pair<long, std::string>> wide_shots;   // --wide-shot FRAME:out.png: 16:9 widescreen
    bool unlimited_sprites = false;   // --unlimited-sprites (also a setting)
    bool no_flicker = false;          // --no-flicker (also a setting)
    bool fast_doors = false;          // --fast-doors (also a setting)
    bool air_control = false;         // --air-control (also a setting)
    bool famicom_music = false;       // --famicom-music (also a setting)
    bool stair_jumps = false;         // --stair-jumps (also a setting)
    int force_enemy = -1;             // --force-enemy K: (tests) kEnemyKinds[K] from every randomized spawner
    int kind_test = -1;               // --kind-test K: (tests) kind K tried at every spawn (Session::kind_test)
    std::string allies;               // --allies SGA: (tests) who joins where Sypha, Grant, Alucard would (T S G A)
    bool fast_swap = false;           // --fast-swap (also a setting)
    bool modern_difficulty = false;   // --modern (also a setting)
    std::string music_dir;            // --music-dir: the soundtrack's files
    std::string famicom_rom;          // --famicom-rom: Akumajou Densetsu's ROM (else found in rom/)
    std::string famicom_ids;          // --famicom-ids FILE: each sound's register writes in both engines, then quit
    bool music_loops = false;         // --music-loops: print where each track loops, then quit
    bool widescreen = false;          // --widescreen (also a setting): plays on the wider screen
    long widescreen_from = -1;        // --widescreen-from FRAME: (for tests) that from a frame on
    std::vector<std::array<long, 3>> pokes;   // --poke FRAME:ADDR:VAL (hex address and value; for tests)
    std::string spawn_log;            // --spawn-log FILE (game/spawn_log.h)
    std::string player_log;           // --player-log FILE: each frame's player state, position and buttons
    std::string kinds_log;            // --kinds-log FILE: each frame's randomized enemies (game/randomizer.h)
    bool random_enemies = false, random_anywhere = false, random_streams = false;   // --random-enemies [--random-anywhere] [--random-streams]
    bool random_bosses = false;       // --random-bosses
    bool random_start = false;        // --random-start
    bool random_allies = false;       // --random-allies
    bool coop = false;                // --coop: a second player on pad 2 (game/coop.cpp; milestone 1)
    int coop_character = 0;           // --p2 NAME: player 2's first character (trevor, sypha, grant, alucard)
    int force_boss = -1;              // --force-boss N: (tests) boss N of the table in every boss room
    int save_slot = -1;               // --save-slot N: (tests) save to slot N (0-2) as stages start
    int load_slot = -1;               // --load-slot N: start the game from slot N
    long kill_boss = -1;              // --kill-boss FRAME: (tests) the randomized bosses' health 0 then; prints what follows
    uint32_t random_seed = 0;         // --random-seed N (0: from the clock)
    long random_from = -1;            // --random-from FRAME: (for tests) the randomizer from a frame on
    long check_until = -1;            // --check-until FRAME: (tests) a trace's hardware check stops there
    long options_from = -1;           // --options-from FRAME: (tests) the gameplay options from a frame on
    std::vector<RamDump> dumps;
    // --cpu-trace
    uint16_t trace_from = 0, trace_to = 0;
    long trace_frame = -1;
    std::string trace_path;
};

void usage() {
    std::fprintf(stderr,
                 "usage: cv3 [rom.nes] [--headless] [--frames N] [--movie file.fm2 | --trace prefix]\n"
                 "           [--shot FRAME:out.png]... [--scale N] [--fullscreen] [--no-vsync] [--smooth] [--run-ahead N] [--pacing-stats] [--wav out.wav]\n"
                 "           [--interp | --lockstep] [--dump-ram PC:FRAME:file]...\n"
                 "           [--no-rewrites] [--skip-rewrite ADDR]...\n");
    std::exit(2);
}

Options parse_args(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) usage();
            return argv[++i];
        };
        if (a == "--headless") o.headless = true;
        else if (a == "--interp") o.interp = true;
        else if (a == "--lockstep") o.lockstep = true;
        else if (a == "--no-rewrites") o.rewrites = false;
        else if (a == "--skip-rewrite") o.skip_rewrites.push_back(uint16_t(std::stoul(next(), nullptr, 16)));
        else if (a == "--list-hits") o.list_hits = next();
        else if (a == "--ram-liveness") o.ram_liveness = next();
        else if (a == "--lowlevel") {
            // BB:AAAA or AAAA (all banks), comma-separated, or @file with one per line.
            std::string v = next(), text;
            if (v == "all") {
                o.lowlevel.emplace_back(0xFFFF, 0);
                continue;
            }
            if (!v.empty() && v[0] == '@') {
                std::ifstream in(v.substr(1));
                std::string line;
                while (std::getline(in, line)) text += line.substr(0, line.find(' ', 3)) + ",";
            } else {
                text = v;
            }
            size_t pos = 0;
            while (pos < text.size()) {
                size_t end = text.find(',', pos);
                std::string item = text.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
                pos = end == std::string::npos ? text.size() : end + 1;
                if (item.empty()) continue;
                size_t sep = item.find_first_of(": ");
                if (sep == std::string::npos)
                    o.lowlevel.emplace_back(0xFF, uint16_t(std::stoul(item, nullptr, 16)));
                else
                    o.lowlevel.emplace_back(unsigned(std::stoul(item.substr(0, sep), nullptr, 16)),
                                            uint16_t(std::stoul(item.substr(sep + 1), nullptr, 16)));
            }
        }
        else if (a == "--frames") o.frames = std::stol(next());
        else if (a == "--movie") o.movie = next();
        else if (a == "--trace") o.trace = next();
        else if (a == "--scale") o.scale = std::stoi(next());
        else if (a == "--no-vsync") o.vsync = false;
        else if (a == "--fullscreen") o.fullscreen = true;
        else if (a == "--pacing-stats") o.pacing_stats = true;
        else if (a == "--smooth") o.smooth = true;
        else if (a == "--smooth-check") o.smooth_check = true;
        else if (a == "--run-ahead") o.run_ahead = std::stoi(next());
        else if (a == "--run-ahead-check") o.run_ahead_check = true;
        else if (a == "--smooth-shot") {
            std::string v = next();
            size_t c = v.find(':');
            if (c == std::string::npos) usage();
            o.smooth_shots.emplace_back(std::stol(v.substr(0, c)), v.substr(c + 1));
        }
        else if (a == "--wav") o.wav = next();
        else if (a == "--dump-ram") {
            std::string v = next();
            size_t c1 = v.find(':'), c2 = v.find(':', c1 + 1);
            if (c1 == std::string::npos || c2 == std::string::npos) usage();
            o.dumps.push_back({uint16_t(std::stoul(v.substr(0, c1), nullptr, 16)),
                               std::stol(v.substr(c1 + 1, c2 - c1 - 1)), v.substr(c2 + 1)});
        } else if (a == "--cpu-trace") {
            std::string v = next();
            unsigned from, to;
            long frame;
            char path[512];
            if (std::sscanf(v.c_str(), "%x:%x:%ld:%511[^\n]", &from, &to, &frame, path) != 4) usage();
            o.trace_from = uint16_t(from);
            o.trace_to = uint16_t(to);
            o.trace_frame = frame;
            o.trace_path = path;
        } else if (a == "--unlimited-sprites") {
            o.unlimited_sprites = true;
        } else if (a == "--no-flicker") {
            o.no_flicker = true;
        } else if (a == "--fast-doors") {
            o.fast_doors = true;
        } else if (a == "--air-control") {
            o.air_control = true;
        } else if (a == "--modern") {
            o.modern_difficulty = true;
        } else if (a == "--fast-swap") {
            o.fast_swap = true;
        } else if (a == "--allies") {
            o.allies = next();
        } else if (a == "--kind-test") {
            o.kind_test = std::stoi(next(), nullptr, 0);
        } else if (a == "--force-enemy") {
            o.force_enemy = std::stoi(next(), nullptr, 0);
        } else if (a == "--stair-jumps") {
            o.stair_jumps = true;
        } else if (a == "--famicom-music") {
            o.famicom_music = true;
        } else if (a == "--music-dir") {
            o.music_dir = next();
        } else if (a == "--famicom-rom") {
            o.famicom_rom = next();
        } else if (a == "--famicom-ids") {
            o.famicom_ids = next();
        } else if (a == "--music-loops") {
            o.music_loops = true;
        } else if (a == "--widescreen") {
            o.widescreen = true;
        } else if (a == "--widescreen-from") {
            o.widescreen_from = std::stol(next());
        } else if (a == "--random-start") {
            o.random_start = true;
        } else if (a == "--random-allies") {
            o.random_allies = true;
        } else if (a == "--coop") {
            o.coop = true;
        } else if (a == "--p2" && i + 1 < argc) {
            std::string v = argv[++i];
            o.coop = true;
            o.coop_character = v == "sypha" ? 1 : v == "grant" ? 2 : v == "alucard" ? 3 : 0;
        } else if (a == "--random-enemies") {
            o.random_enemies = true;
        } else if (a == "--random-anywhere") {
            o.random_anywhere = true;
        } else if (a == "--random-streams") {
            o.random_streams = true;
        } else if (a == "--random-bosses") {
            o.random_bosses = true;
        } else if (a == "--force-boss") {
            o.force_boss = std::stoi(next());
            o.random_bosses = true;
        } else if (a == "--save-slot") {
            o.save_slot = std::stoi(next());
        } else if (a == "--load-slot") {
            o.load_slot = std::stoi(next());
        } else if (a == "--kill-boss") {
            o.kill_boss = std::stol(next());
        } else if (a == "--random-from") {
            o.random_from = std::stol(next());
        } else if (a == "--check-until") {
            o.check_until = std::stol(next());
        } else if (a == "--options-from") {
            o.options_from = std::stol(next());
        } else if (a == "--random-seed") {
            o.random_seed = uint32_t(std::stoul(next()));
        } else if (a == "--spawn-log") {
            o.spawn_log = next();
        } else if (a == "--kinds-log") {
            o.kinds_log = next();
        } else if (a == "--player-log") {
            o.player_log = next();
        } else if (a == "--poke") {
            long frame;
            unsigned addr, val;
            if (std::sscanf(next().c_str(), "%ld:%x:%x", &frame, &addr, &val) != 3) usage();
            o.pokes.push_back({frame, long(addr), long(val)});
        } else if (a == "--wide-shot") {
            std::string s = next();
            size_t colon = s.find(':');
            if (colon == std::string::npos) usage();
            o.wide_shots.emplace_back(std::stol(s.substr(0, colon)), s.substr(colon + 1));
        } else if (a == "--options-shot") {
            std::string s = next();
            size_t colon = s.find(':');
            o.options_shots.emplace_back(std::stol(s.substr(0, colon)), s.substr(colon + 1));
        } else if (a == "--menu-shot") {
            std::string s = next();
            size_t colon = s.find(':');
            if (colon == std::string::npos) usage();
            o.menu_shots.emplace_back(std::stol(s.substr(0, colon)), s.substr(colon + 1));
        } else if (a == "--shot") {
            std::string s = next();
            size_t colon = s.find(':');
            if (colon == std::string::npos) usage();
            o.shots.emplace_back(std::stol(s.substr(0, colon)), s.substr(colon + 1));
        } else if (a.size() > 1 && a[0] == '-') usage();
        else o.rom = a;
    }
    if (!o.movie.empty() && !o.trace.empty()) usage();
    return o;
}

// Where the player's ROMs go: the "rom" folder next to the executable (port/rom
// for build/cv3), or in the user's own folder (~/.local/share/cv3/rom,
// %APPDATA%\cv3\rom: for a game installed where its folder can't be written).
std::vector<std::string> rom_folders(const std::string& base) {
    std::vector<std::string> out = {base + "rom", base + "../rom"};
    std::error_code ec;
    if (!std::filesystem::is_directory(out[0], ec) && !std::filesystem::is_directory(out[1], ec)) {
        if (char* pref = SDL_GetPrefPath("", "cv3")) {
            out.push_back(std::string(pref) + "rom");
            SDL_free(pref);
        }
    }
    return out;
}

// The player's own ROM: any file in the "rom" folder next to the
// executable that is Castlevania III (USA) (Rom checks its CRC32); for
// developing, the disassembly's assembled ROM above the port. Empty if none.
std::string find_rom() {
    std::string base;
    if (char* b = SDL_GetBasePath()) {
        base = b;
        SDL_free(b);
    }
    for (const std::string& folder : rom_folders(base)) {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            Rom probe;
            if (probe.load(entry.path().string()).empty()) return entry.path().string();
        }
    }
    for (const char* p : {"_castlevania_3.nes", "../_castlevania_3.nes", "../../_castlevania_3.nes"}) {
        if (FILE* f = std::fopen(p, "rb")) {
            std::fclose(f);
            return p;
        }
    }
    return "";
}

// No ROM to run: said on the console and, with a window, in a message box.
void no_rom(const std::string& why, bool headless) {
    std::string text = why +
                       "\n\nThis port needs your own copy of Castlevania III - Dracula's Curse (USA). Put the ROM "
                       "file (any name, .nes) in the \"rom\" folder next to cv3.exe and start the game again.";
    std::fprintf(stderr, "cv3: %s\n", text.c_str());
    if (!headless) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Castlevania III: ROM needed", text.c_str(), nullptr);
}

// Mono 16-bit PCM WAV of everything the APU produced.
bool write_wav(const std::string& path, const std::vector<int16_t>& samples) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    uint32_t bytes = uint32_t(samples.size() * 2);
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(1); u32(kAudioRate); u32(kAudioRate * 2); u16(2); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    std::fwrite(samples.data(), 2, samples.size(), f);
    return std::fclose(f) == 0;
}

void to_rgb(const Ppu& ppu, uint32_t* out) {
    for (int i = 0; i < Ppu::kWidth * Ppu::kHeight; i++) out[i] = kNesPalette[ppu.frame[i] & 0x3F];
}

// Widescreen: the margin on each side that makes the picture 16:9 at the
// chosen aspect (85 pixels with square pixels, 58 with the TV's 8:7).
int wide_margin(Settings::Aspect aspect) {
    double par = aspect == Settings::Aspect::Nes ? 8.0 / 7.0 : aspect == Settings::Aspect::Wide4x3 ? 1.25 : 1.0;
    double width = Ppu::kHeight * 16.0 / 9.0 / par;
    return std::max(0, int((width - Ppu::kWidth) / 2 + 0.5));
}
constexpr int kMaxWidth = Ppu::kWidth + 2 * game::WideMargins::kMaxMargin;

// The picture, `margin` pixels wider on each side: the PPU's in the middle,
// the room's background continued in the margins (game/widescreen.h), black
// where there is none.
void compose_wide(const Machine& m, const Rom& rom, game::WideMargins& bg, int margin, uint32_t* out) {
    const int width = Ppu::kWidth + 2 * margin;
    for (int y = 0; y < Ppu::kHeight; y++)
        for (int x = 0; x < Ppu::kWidth; x++)
            out[y * width + margin + x] = kNesPalette[m.ppu.frame[y * Ppu::kWidth + x] & 0x3F];
    if (!margin) return;
    const bool room = bg.begin(m, rom);
    for (int y = 0; y < Ppu::kHeight; y++) {
        for (int i = 0; i < margin; i++) {
            for (int side = 0; side < 2; side++) {
                int x = side == 0 ? -margin + i : Ppu::kWidth + i;   // screen x
                uint8_t c;
                out[y * width + margin + x] = room && bg.pixel(x, y, c) ? kNesPalette[c & 0x3F] : 0xFF000000;
            }
        }
    }
}

uint8_t keyboard_buttons() {
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    uint8_t b = 0;
    if (k[SDL_SCANCODE_X]) b |= kButtonA;
    if (k[SDL_SCANCODE_Z]) b |= kButtonB;
    if (k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_BACKSPACE]) b |= kButtonSelect;
    if (k[SDL_SCANCODE_RETURN]) b |= kButtonStart;
    if (k[SDL_SCANCODE_UP]) b |= kButtonUp;
    if (k[SDL_SCANCODE_DOWN]) b |= kButtonDown;
    if (k[SDL_SCANCODE_LEFT]) b |= kButtonLeft;
    if (k[SDL_SCANCODE_RIGHT]) b |= kButtonRight;
    return b;
}

uint8_t pad_buttons(SDL_GameController* pad) {
    if (!pad) return 0;
    auto held = [&](SDL_GameControllerButton btn) { return SDL_GameControllerGetButton(pad, btn) != 0; };
    const int dead = 16000;
    int lx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
    int ly = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    uint8_t b = 0;
    // Face buttons follow the NES layout: B on the left/bottom, A on the right.
    if (held(SDL_CONTROLLER_BUTTON_B) || held(SDL_CONTROLLER_BUTTON_Y)) b |= kButtonA;
    if (held(SDL_CONTROLLER_BUTTON_A) || held(SDL_CONTROLLER_BUTTON_X)) b |= kButtonB;
    if (held(SDL_CONTROLLER_BUTTON_BACK)) b |= kButtonSelect;
    if (held(SDL_CONTROLLER_BUTTON_START)) b |= kButtonStart;
    if (held(SDL_CONTROLLER_BUTTON_DPAD_UP) || ly < -dead) b |= kButtonUp;
    if (held(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ly > dead) b |= kButtonDown;
    if (held(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || lx < -dead) b |= kButtonLeft;
    if (held(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || lx > dead) b |= kButtonRight;
    return b;
}

// The machine being played, plus the interpreter reference in lockstep
// mode, and the SDL window/audio when not headless.
class Session {
public:
    // The new game's enemy randomizer (the settings, or the command line's;
    // `on`: on whatever they say).
    void start_randomizer(bool on = false);
    void boss_test();   // --kill-boss
    // The save slots (game/saves.h), in cv3_save1-3.ini next to cv3.ini:
    // the one this game saves to as each stage starts, and a slot to start
    // from once the title screen is up.
    void load_slots();
    void write_slot(int i);
    std::vector<Menu::Slot> slot_rows() const;
    void saves_frame();
    void skip_to_saved_game();
    void use_slot(int save_to, int load_from) {
        active_slot_ = save_to;
        load_pending_ = load_from;
    }
    Session(const Rom& rom, const Options& opt) : opt_(opt), rom_(rom), menu_(rom, settings_), m(rom) {
        if (opt.interp) runner_ = std::make_unique<Interpreter>();
        else {
            auto recomp = std::make_unique<RecompRunner>(opt.rewrites, opt.skip_rewrites);
            rewrites_ = recomp->rewrites_installed();
            runner_ = std::move(recomp);
            if (!opt.lowlevel.empty())
                std::printf("lowlevel: %d routines use low-level code\n", rc::use_lowlevel(opt.lowlevel));
        }
        // Exact comparison needs code that counts cycles like the original:
        // the low-level recompiled code with no hand-written routines.
        bool all_lowlevel = opt.lowlevel.size() == 1 && opt.lowlevel[0].first == 0xFFFF;
        if (opt.lockstep && !opt.interp) {
            compare_.relaxed = rewrites_ > 0 || !all_lowlevel;
            if (compare_.relaxed) compare_.ignore_ram.set(kRamDmcPriority);
        }
        if (opt.lockstep) ref_ = std::make_unique<Machine>(rom);
        rgb_.resize(size_t(kMaxWidth) * Ppu::kHeight);
        m.ppu.capture = opt.smooth || opt.smooth_check || !opt.smooth_shots.empty() || !opt.wide_shots.empty();
        run_ahead_ = opt.run_ahead >= 0 ? opt.run_ahead : (opt.run_ahead_check ? 1 : 0);
        saved_ = std::make_unique<Machine>(rom);
        if (opt.kind_test >= 0) {
            kt_before_ = std::make_unique<Machine>(rom);
            kt_ = std::make_unique<Machine>(rom);
            game::spawn_log::collect = true;
        }
    }
    ~Session() { close_window(); }

    bool open_window();
    void power_on() {
        runner_->power_on(m);
        if (ref_) ref_runner_.power_on(*ref_);
    }
    int power_on_frames() const { return runner_->power_on_frames(); }
    Interpreter* interpreter() { return dynamic_cast<Interpreter*>(runner_.get()); }

    // Game frame (NMI that ran the logic) being replayed, for --dump-ram.
    long game_frame = -1;

    // Applies `fn` to every machine (the played one and the reference).
    template <typename Fn>
    void each_machine(Fn fn) {
        fn(m);
        if (ref_) fn(*ref_);
    }

    // Runs one frame on every machine, compares them in lockstep mode, then
    // takes screenshots, collects audio and presents. False means stop.
    bool frame(const FrameOptions& fo = {});

    uint8_t poll_input();   // window events + keyboard/gamepad; sets quit_
    uint8_t second_pad();   // --coop: player 2's gamepad (the only one, else the second)
    // The menu (Esc, and at startup): while it is open the game is paused
    // and menu_frame() shows it instead of a game frame.
    bool menu_open() const { return menu_.is_open(); }
    void menu_frame();
    bool quit() const { return quit_; }
    long frames() const { return frame_; }
    long lag_frames() const { return lag_frames_; }
    int rewrites() const { return rewrites_; }
    bool relaxed() const { return compare_.relaxed; }
    long lockstep_dmc_resyncs() const { return lockstep_dmc_resyncs_; }
    long apu_differs() const { return apu_differs_; }
    long apu_dmc_differs() const { return apu_dmc_differs_; }
    void print_run_ahead_check() const {
        if (opt_.run_ahead_check)
            std::printf("run-ahead: %ld predicted frames checked (same input), %ld differ from the real frame\n",
                        ahead_checked_, ahead_mismatches_);
    }
    void print_smooth_check() const {
        if (opt_.smooth_check)
            std::printf("smooth: %ld frames checked, %ld differ from the PPU at t = 1\n", smooth_checked_,
                        smooth_mismatches_);
    }
    bool failed() const { return failed_; }
    long frame_number() const { return frame_; }
    // The command line's gameplay options (--options-from: from a frame on).
    void gameplay_options() {
        if (opt_.fast_doors) m.tweaks.fast_doors = true;
        if (opt_.air_control) m.tweaks.air_control = true;
        if (opt_.stair_jumps) m.tweaks.stair_jumps = true;
        if (opt_.fast_swap) m.tweaks.fast_swap = true;
        if (opt_.modern_difficulty) m.tweaks.modern_difficulty = true;
    }
    long check_until() const { return opt_.check_until; }
    void fail() { failed_ = true; }
    const std::vector<int16_t>& wav() const { return wav_; }

private:
    const Options& opt_;
    const Rom& rom_;
    Settings settings_;
    std::string settings_path_;
    Menu menu_;
    std::vector<uint32_t> menu_rgb_;
    bool game_started_ = false;
    std::array<game::saves::Save, 3> slots_{};
    int active_slot_ = -1;          // saving to
    int load_pending_ = -1;         // to start from at the title screen
    uint8_t saved_stage_ = 0xFF;    // the stage (ram_blk_id_hi) last saved
    bool hold_input_ = false;   // after the menu: ignore the pads until released
    void apply_settings(bool save);
    void menu_key(Menu::Key k);
    std::unique_ptr<CodeRunner> runner_;
    std::unique_ptr<Machine> ref_;
    Interpreter ref_runner_;
    std::vector<int16_t> audio_, ref_audio_, wav_;
    std::vector<uint32_t> rgb_;
    long frame_ = 0, lag_frames_ = 0;
    int rewrites_ = 0;
    CompareOptions compare_;
    long lockstep_dmc_resyncs_ = 0;
    long apu_differs_ = 0;       // frames whose APU register writes differ
    long apu_dmc_differs_ = 0;   // ... only by a DPCM sample start

    // The APU log without DPCM sample starts (sound engine's play_dmc:
    // $4015=0F, $4010-$4013, $4015=1F).
    static std::vector<uint32_t> strip_dmc_starts(const std::vector<uint32_t>& log) {
        std::vector<uint32_t> out;
        for (size_t i = 0; i < log.size(); i++) {
            if (i + 5 < log.size() && log[i] == 0x40150F && log[i + 5] == 0x40151F &&
                (log[i + 1] >> 8) == 0x4010 && (log[i + 2] >> 8) == 0x4011 &&
                (log[i + 3] >> 8) == 0x4012 && (log[i + 4] >> 8) == 0x4013) {
                i += 5;
                continue;
            }
            out.push_back(log[i]);
        }
        return out;
    }
    bool quit_ = false, failed_ = false;

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    SDL_Texture* prescaled_ = nullptr;   // sharp-smooth / scanlines: the picture at a whole-number scale
    int prescale_ = 0;
    int prescaled_width_ = 0;
    int margin_ = 0;                     // widescreen: extra pixels on each side
    game::WideMargins wide_;             // widescreen: what the margins show
    int width() const { return Ppu::kWidth + 2 * margin_; }
    // The margin of in-between pictures: the window's, or without one
    // (--smooth-shot, --smooth-check) the game's.
    int smooth_margin() const { return window_ ? margin_ : m.tweaks.wide_margin; }
    SDL_Rect picture_rect(int w, int h) const;
    SDL_AudioDeviceID audio_dev_ = 0;
    SDL_GameController* pad_ = nullptr;
    SDL_GameController* pad2_ = nullptr;   // --coop: a second gamepad

    // Pacing (see show_frame): with vsync on a display at about k x 60 Hz,
    // each game frame stays up for exactly k refreshes; otherwise the clock
    // times game frames (60.0988 Hz) and the display shows the latest one.
    bool vsync_ = false;
    int refreshes_per_frame_ = 0;      // k, or 0 when timed by the clock
    double refresh_period_ = 0;        // seconds per display refresh
    uint64_t next_tick_ = 0;           // performance counter: next game frame (clock mode)
    uint64_t last_present_ = 0;
    int checked_presents_ = 0;         // presents measured to check that vsync works
    double measured_ = 0;
    // Audio: resampled by up to 0.5% to keep the device queue at its target.
    double audio_pos_ = 0;             // resampler position into the next frame's samples
    int16_t audio_last_ = 0;

    bool fullscreen_ = false;
    std::vector<double> shown_;   // --pacing-stats: seconds between frames reaching the screen
    uint64_t last_shown_ = 0;
    long audio_refills_ = 0, audio_drops_ = 0;
    double audio_queued_sum_ = 0;
    long audio_checks_ = 0;
    void set_fullscreen(bool on);
    // Run-ahead (F9): after each real frame, save the state, run `run_ahead_`
    // more frames with the same input, show the last one, and restore. The
    // game shows input one frame after reading it, so 1 frame removes that
    // delay (and the one --smooth adds); more frames can mispredict.
    int run_ahead_ = 0;
    std::unique_ptr<Machine> saved_;
    std::unique_ptr<Machine> kt_before_, kt_;   // --kind-test: the frame's start, the trial
    void kind_test();
    std::vector<int16_t> ahead_audio_;
    std::vector<uint8_t> predicted_;   // --run-ahead-check
    uint8_t predicted_input_[2] = {};
    bool have_prediction_ = false;
    long ahead_checked_ = 0, ahead_mismatches_ = 0;

    // --smooth (F10): in-between pictures at every refresh.
    bool smooth_ = false;
    InBetween inbetween_;
    FILE* player_log_ = opt_.player_log.empty() ? nullptr : std::fopen(opt_.player_log.c_str(), "w");
    FILE* kinds_log_ = opt_.kinds_log.empty() ? nullptr : std::fopen(opt_.kinds_log.c_str(), "w");
public:
    FamicomMusic music_{rom_};
    FamicomSound famicom_;
    // The Famicom sound: Akumajou Densetsu's ROM (--famicom-rom, else any
    // file in the rom folders that is it; for developing, a .nes file in the
    // disassembly's folder). Else the soundtrack's files: --music-dir, else
    // "famicom-ost" next to the exe, else the source tree's src/famicom-ost.
    void find_music() {
        std::string base;
        if (char* b = SDL_GetBasePath()) {
            base = b;
            SDL_free(b);
        }
        if (!opt_.famicom_rom.empty()) {
            if (std::string err = famicom_.load(opt_.famicom_rom); !err.empty())
                std::fprintf(stderr, "cv3: %s\n", err.c_str());
        }
        std::vector<std::string> folders = rom_folders(base);
        folders.push_back(base + "../..");
        for (const std::string& folder : folders) {
            if (famicom_.loaded()) break;
            const bool dev = folder == base + "../..";   // (only .nes files there)
            std::error_code ec;
            for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
                if (!entry.is_regular_file(ec) || entry.file_size(ec) > (1 << 20)) continue;
                if (dev && entry.path().extension() != ".nes") continue;
                if (famicom_.load(entry.path().string()).empty()) break;
            }
        }
        if (!opt_.music_dir.empty()) music_.open(opt_.music_dir);
        else if (!music_.open(base + "famicom-ost")) music_.open(base + "../src/famicom-ost");
    }
    // The music setting's FAMICOM: the Famicom engine plays all the sound
    // when its ROM is there (starting with the music already playing), else
    // the soundtrack's files play the music.
    void set_famicom(bool on) {
        const bool sound = on && famicom_.loaded();
        if (sound && !m.tweaks.famicom_sound) {
            famicom_.reset();
            famicom_.dpcm_bank(m.mapper.prg_reg(3));   // ($5116: the samples mapped now)
            if (uint8_t id = game::sound::music_state(m).id) famicom_.play(id);
        }
        m.tweaks.famicom_sound = sound;
        m.sound_listener = sound ? &famicom_ : nullptr;
        m.tweaks.famicom_music = on && !sound && music_.available();
        if (!m.tweaks.famicom_music) music_.stop();
    }
private:
    game::WideMargins::Layers wide_layers_;
    SDL_Texture* smooth_tex_ = nullptr;
    int smooth_width_ = 0;
    int smooth_scale_ = 0;
    std::vector<uint32_t> smooth_rgb_;
    uint64_t frame_time_ = 0;          // performance counter when the latest game frame was made
    long smooth_checked_ = 0, smooth_mismatches_ = 0;
    double smooth_ms_ = 0;
    long smooth_drawn_ = 0;
    std::vector<double> shown_game_time_;   // --pacing-stats: game time of each picture, in frames
    void present_at(double t);
    void check_smooth();

    void choose_pacing();
    void show_frame();
    void draw(SDL_Texture* tex = nullptr);
    void queue_audio();
    void sleep_until(uint64_t tick);
    void close_window();

public:
    // --pacing-stats: how evenly frames reached the screen.
    void print_pacing_stats() const {
        if (shown_.size() < 10) return;
        std::vector<double> v(shown_.begin() + 5, shown_.end());   // skip startup
        double mean = 0;
        for (double d : v) mean += d;
        mean /= v.size();
        double var = 0;
        int uneven = 0;
        for (double d : v) {
            var += (d - mean) * (d - mean);
            if (std::abs(d - mean) > 0.002) uneven++;
        }
        std::printf("pacing: %zu frames, %.3f ms apart on average (%.2f fps), jitter %.3f ms, "
                    "%d frames off by more than 2 ms\n",
                    v.size(), mean * 1000, 1 / mean, std::sqrt(var / v.size()) * 1000, uneven);
        if (shown_game_time_.size() > 20) {
            std::vector<double> d;
            for (size_t i = 11; i < shown_game_time_.size(); i++) d.push_back(shown_game_time_[i] - shown_game_time_[i - 1]);
            double mean = 0, var = 0;
            for (double x : d) mean += x;
            mean /= d.size();
            for (double x : d) var += (x - mean) * (x - mean);
            std::printf("smooth: each refresh advances the picture %.3f game frames (jitter %.3f)\n", mean,
                        std::sqrt(var / d.size()));
        }
        if (smooth_drawn_)
            std::printf("smooth: %ld in-between pictures at %dx, %.2f ms each to draw and upload\n",
                        smooth_drawn_, smooth_scale_, smooth_ms_ / smooth_drawn_);
        if (audio_checks_)
            std::printf("audio: queue %.1f ms on average, ran dry %ld times, backlog dropped %ld times\n",
                        audio_queued_sum_ / audio_checks_ * 1000.0 / kAudioRate, audio_refills_, audio_drops_);
    }

public:
    Machine m;
};

bool Session::open_window() {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "cv3: SDL_Init: %s\n", SDL_GetError());
        return false;
    }
    // cv3.ini, then the command line on top.
    settings_path_ = Settings::default_path();
    settings_.load(settings_path_);
    if (opt_.scale > 0) settings_.window_scale = opt_.scale;
    if (!opt_.vsync) settings_.vsync = false;
    if (opt_.fullscreen) settings_.fullscreen = true;
    if (opt_.smooth) settings_.smooth_motion = true;
    if (opt_.run_ahead >= 0) settings_.run_ahead = std::min(opt_.run_ahead, 2);
    if (opt_.unlimited_sprites) settings_.unlimited_sprites = true;
    if (opt_.no_flicker) settings_.no_flicker = true;
    if (opt_.fast_doors) settings_.fast_doors = true;
    if (opt_.air_control) settings_.air_control = true;
    if (opt_.famicom_music) settings_.famicom_music = true;
    if (opt_.stair_jumps) settings_.stair_jumps = true;
    if (opt_.fast_swap) settings_.fast_swap = true;
    if (opt_.modern_difficulty) settings_.modern_difficulty = true;
    if (opt_.widescreen) settings_.widescreen = true;

    int scale = settings_.window_scale;
    window_ = SDL_CreateWindow("Castlevania III - PC port " CV3_VERSION, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               Ppu::kWidth * scale, Ppu::kHeight * scale, SDL_WINDOW_RESIZABLE);
    Uint32 flags = SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE | (settings_.vsync ? SDL_RENDERER_PRESENTVSYNC : 0);
    renderer_ = SDL_CreateRenderer(window_, -1, flags);
    if (!renderer_) renderer_ = SDL_CreateRenderer(window_, -1, 0);
    SDL_RendererInfo info{};
    vsync_ = renderer_ && SDL_GetRendererInfo(renderer_, &info) == 0 && (info.flags & SDL_RENDERER_PRESENTVSYNC);
    texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                 Ppu::kWidth, Ppu::kHeight);
    SDL_AudioSpec want{}, have{};
    want.freq = kAudioRate;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 512;
    audio_dev_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (audio_dev_) SDL_PauseAudioDevice(audio_dev_, 0);
    else std::fprintf(stderr, "cv3: no audio: %s\n", SDL_GetError());
    m.ppu.capture = true;   // so F10 can switch in-between frames on
    menu_rgb_.resize(rgb_.size());
    rgb_.assign(rgb_.size(), 0xFF000000);
    apply_settings(false);
    if (!settings_.fullscreen) choose_pacing();
    // The menu first, unless a movie plays or the command line asked for frames.
    load_slots();
    menu_.set_slots(slot_rows());
    if (opt_.movie.empty() && opt_.frames < 0 && !opt_.lockstep) menu_.open(true);
    else game_started_ = true;
    return true;
}

// Puts the settings into effect (and writes cv3.ini when `save`).
void Session::apply_settings(bool save) {
    m.ppu.unlimited_sprites = settings_.unlimited_sprites;
    m.tweaks.fixed_sprite_order = settings_.no_flicker;
    m.tweaks.fast_doors = settings_.fast_doors;
    m.tweaks.air_control = settings_.air_control;
    m.tweaks.stair_jumps = settings_.stair_jumps;
    m.tweaks.fast_swap = settings_.fast_swap;
    m.tweaks.modern_difficulty = settings_.modern_difficulty;
    set_famicom(settings_.famicom_music);
    m.tweaks.wide_margin = settings_.widescreen ? wide_margin(settings_.aspect) : 0;
    run_ahead_ = opt_.lockstep ? 0 : settings_.run_ahead;
    smooth_ = settings_.smooth_motion;
    int margin = settings_.widescreen ? wide_margin(settings_.aspect) : 0;
    if (margin != margin_ || !texture_) {
        margin_ = margin;
        if (texture_) SDL_DestroyTexture(texture_);
        texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width(),
                                     Ppu::kHeight);
        std::fill(rgb_.begin(), rgb_.end(), 0xFF000000);
    }
    if (settings_.fullscreen != fullscreen_) set_fullscreen(settings_.fullscreen);
    if (save && !settings_.save(settings_path_))
        std::fprintf(stderr, "cv3: cannot write %s\n", settings_path_.c_str());
}

// --kill-boss: how long a randomized boss was on show (frames with its
// sprites), then, from the frame its health is set to 0, each change of the
// gameplay state (stage clear, partner scene, the next boss: ram_07F3).
void Session::boss_test() {
    static long shown = 0, last = -1;
    static uint8_t script = 0xFF, fight = 0xFF;
    if (game::randomizer::boss_sprites(m) > 0) shown++;
    if (frame_ == opt_.kill_boss) {
        std::printf("boss test: frame %ld: on show %ld frames; health 0" "\n", frame_, shown);
        game::randomizer::kill_bosses(m);
        last = frame_;
    }
    if (last < 0) return;
    // (ram_002A_script, ram_07F3, ram_blk_id_hi/lo/fr)
    uint8_t s = m.ram[0x002A], f = m.ram[0x07F3];
    if (s != script || f != fight)
        std::printf("boss test: frame %ld: state %02X ram_07F3 %02X room %02X-%02X-%02X" "\n", frame_, s, f, m.ram[0x0032],
                    m.ram[0x0033], m.ram[0x0034]);
    script = s;
    fight = f;
}

void Session::start_randomizer(bool on) {
    m.tweaks.random_enemies = (on && !opt_.random_bosses) || settings_.random_enemies || opt_.random_enemies;
    m.tweaks.random_bosses = settings_.random_bosses || opt_.random_bosses;
    m.tweaks.force_boss = opt_.force_boss;
    m.tweaks.random_anywhere = settings_.random_anywhere || opt_.random_anywhere;
    m.tweaks.random_streams = settings_.random_streams || opt_.random_streams;
    m.tweaks.random_start = settings_.random_start || opt_.random_start;
    m.tweaks.random_allies = settings_.random_allies || opt_.random_allies || !opt_.allies.empty();
    m.tweaks.coop = opt_.coop;
    m.tweaks.coop_character = uint8_t(opt_.coop_character);
    uint32_t seed = opt_.random_seed ? opt_.random_seed : uint32_t(SDL_GetPerformanceCounter() ^ (SDL_GetTicks() << 16));
    game::randomizer::seed(m, seed);
    for (size_t i = 0; i < opt_.allies.size() && i < 3; i++) {   // --allies: (tests) instead of the seed's shuffle
        const char* names = "TSGA";
        if (const char* p = std::strchr(names, opt_.allies[i])) m.ally_at[i + 1] = uint8_t(p - names);
    }
}

namespace {

std::string slot_path(const std::string& settings_path, int i) {
    size_t cut = settings_path.find_last_of("/\\");
    std::string dir = cut == std::string::npos ? "" : settings_path.substr(0, cut + 1);
    return dir + "cv3_save" + std::to_string(i + 1) + ".ini";
}

}  // namespace

void Session::load_slots() {
    std::string base = settings_path_.empty() ? Settings::default_path() : settings_path_;
    for (int i = 0; i < 3; i++) {
        game::saves::Save s;
        std::ifstream file(slot_path(base, i));
        std::string text;
        while (std::getline(file, text)) {   // "key value" lines, '#' comments
            if (text.empty() || text[0] == '#') continue;
            std::istringstream in(text);
            std::string key, v;
            in >> key >> v;
            unsigned long n = std::strtoul(v.c_str(), nullptr, 16);
            if (key == "name") {
                s.name[0] = uint8_t(n);
                for (int k = 1; k < 8 && in >> v; k++) s.name[k] = uint8_t(std::strtoul(v.c_str(), nullptr, 16));
            } else if (key == "checkpoint") s.checkpoint = uint8_t(n);
            else if (key == "partner") s.partner = uint8_t(n);
            else if (key == "quest") s.quest = uint8_t(n);
            else if (key == "stage") s.stage = uint8_t(n);
            else if (key == "stage_number") s.stage_digit = v.empty() ? '?' : v[0];
            else if (key == "random_enemies") s.random_enemies = n != 0;
            else if (key == "random_anywhere") s.random_anywhere = n != 0;
            else if (key == "random_streams") s.random_streams = n != 0;
            else if (key == "random_bosses") s.random_bosses = n != 0;
            else if (key == "random_allies") s.random_allies = n != 0;
            else if (key == "random_start") s.random_start = n != 0;
            else if (key == "first") s.first = uint8_t(n);
            else if (key == "random_seed") s.random_seed = uint32_t(n);
            else if (key == "used") s.used = n != 0;
        }
        slots_[size_t(i)] = s;
    }
}

void Session::write_slot(int i) {
    std::string base = settings_path_.empty() ? Settings::default_path() : settings_path_;
    std::ofstream out(slot_path(base, i));
    const game::saves::Save& s = slots_[size_t(i)];
    char line[64];
    out << "# Castlevania III save slot " << (i + 1) << " (written as each stage starts)" "\n";
    out << "used 1" "\n" << "name";
    for (uint8_t t : s.name) {
        std::snprintf(line, sizeof line, " %02X", t);
        out << line;
    }
    std::snprintf(line, sizeof line, "%02X", s.checkpoint);
    out << "\n" << "checkpoint " << line << "\n";
    std::snprintf(line, sizeof line, "%02X", s.partner);
    out << "partner " << line << "\n";
    out << "quest " << int(s.quest) << "\n";
    std::snprintf(line, sizeof line, "%02X", s.stage);
    out << "stage " << line << "\n" << "stage_number " << s.stage_digit << "\n";
    out << "random_enemies " << int(s.random_enemies) << "\n" << "random_anywhere " << int(s.random_anywhere)
        << "\n" << "random_streams " << int(s.random_streams) << "\n" << "random_bosses " << int(s.random_bosses) << "\n"
        << "random_allies " << int(s.random_allies) << "\n"
        << "random_start " << int(s.random_start) << "\n" << "first " << int(s.first) << "\n";
    std::snprintf(line, sizeof line, "%08X", unsigned(s.random_seed));
    out << "random_seed " << line << "\n";
}

std::vector<Menu::Slot> Session::slot_rows() const {
    std::vector<Menu::Slot> rows;
    for (const game::saves::Save& s : slots_) {
        Menu::Slot r;
        r.used = s.used;
        if (s.used) {
            std::string name = game::saves::name_text(s);
            r.text = (name.empty() ? std::string("-") : name) + " ST" + s.stage_digit;
        }
        rows.push_back(r);
    }
    return rows;
}

// After a frame: a game to start from a slot once the title screen is up;
// the slot saved as each stage starts.
void Session::saves_frame() {
    if (load_pending_ >= 0) {
        if (m.ram[0x0018] != 0x00 || frame_ < 60) return;   // ram_main_script: the title screen
        const game::saves::Save& s = slots_[size_t(load_pending_)];
        game::saves::start(m, s);
        saved_stage_ = s.stage;
        load_pending_ = -1;
        return;
    }
    if (active_slot_ < 0 || !game::saves::playing(m) || m.ram[0x0032] == saved_stage_) return;   // (ram_blk_id_hi)
    saved_stage_ = m.ram[0x0032];
    slots_[size_t(active_slot_)] = game::saves::capture(m);
    write_slot(active_slot_);
    menu_.set_slots(slot_rows());
}

// Loading a saved game: the frames until it is being played (the title
// screen it starts from, the black screen and the stage's loading) run at
// once, unseen and unheard, with no buttons held. The Famicom engine hears
// none of them: it starts again with the music the stage started.
void Session::skip_to_saved_game() {
    Machine::SoundListener* listener = m.sound_listener;
    m.sound_listener = nullptr;
    const uint8_t pads[2] = {m.input.buttons[0], m.input.buttons[1]};
    m.input.buttons[0] = m.input.buttons[1] = 0;
    std::vector<int16_t> unheard;
    for (int i = 0; i < 1200 && (load_pending_ >= 0 || !game::saves::playing(m)); i++) {
        unheard.clear();
        run_frame(m, *runner_, unheard, FrameOptions{});
        frame_++;
        saves_frame();
    }
    m.input.buttons[0] = pads[0];
    m.input.buttons[1] = pads[1];
    m.sound_listener = listener;
    if (listener) {
        famicom_.reset();
        famicom_.dpcm_bank(m.mapper.prg_reg(3));
        if (uint8_t id = game::sound::music_state(m).id) famicom_.play(id);
    }
}

void Session::menu_key(Menu::Key k) {
    Menu::Action a = menu_.press(k);
    if (a == Menu::Action::NewGame) {
        use_slot(menu_.slot(), -1);
        a = Menu::Action::Resume;
    } else if (a == Menu::Action::Load) {
        use_slot(menu_.slot(), menu_.slot());
        game_started_ = true;   // (the saved game's randomizer, not the menu's)
        a = Menu::Action::Resume;
    }
    switch (a) {
        case Menu::Action::None: break;
        case Menu::Action::NewGame:
        case Menu::Action::Load: break;
        case Menu::Action::Changed: apply_settings(true); break;
        case Menu::Action::Quit: quit_ = true; break;
        case Menu::Action::Resume:
            menu_.close();
            if (!game_started_) start_randomizer();   // (a new game: its choices are fixed now)
            game_started_ = true;
            hold_input_ = true;
            if (audio_dev_) {
                SDL_ClearQueuedAudio(audio_dev_);
                SDL_PauseAudioDevice(audio_dev_, 0);
            }
            choose_pacing();
            break;
    }
}

// A refresh of the menu over the paused game.
void Session::menu_frame() {
    poll_input();
    if (quit_ || !menu_.is_open()) return;
    std::copy(rgb_.begin(), rgb_.end(), menu_rgb_.begin());
    menu_.draw(menu_rgb_.data(), width());
    SDL_UpdateTexture(texture_, nullptr, menu_rgb_.data(), width() * 4);
    draw();
    if (!vsync_ || (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED)) SDL_Delay(16);
}

void Session::close_window() {
    if (!window_) return;
    if (pad_) SDL_GameControllerClose(pad_);
    if (pad2_) SDL_GameControllerClose(pad2_);
    if (audio_dev_) SDL_CloseAudioDevice(audio_dev_);
    if (smooth_tex_) SDL_DestroyTexture(smooth_tex_);
    if (prescaled_) SDL_DestroyTexture(prescaled_);
    SDL_DestroyTexture(texture_);
    SDL_DestroyRenderer(renderer_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
    window_ = nullptr;
}

uint8_t Session::poll_input() {
    if (!window_) return 0;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) quit_ = true;
        else if (menu_.is_open() && e.type == SDL_KEYDOWN) {
            switch (e.key.keysym.sym) {
                case SDLK_UP: menu_key(Menu::Key::Up); break;
                case SDLK_DOWN: menu_key(Menu::Key::Down); break;
                case SDLK_LEFT: menu_key(Menu::Key::Left); break;
                case SDLK_RIGHT: menu_key(Menu::Key::Right); break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                case SDLK_x: menu_key(Menu::Key::Accept); break;
                case SDLK_ESCAPE:
                case SDLK_z: menu_key(Menu::Key::Back); break;
                default: break;
            }
        } else if (menu_.is_open() && e.type == SDL_CONTROLLERBUTTONDOWN) {
            switch (e.cbutton.button) {
                case SDL_CONTROLLER_BUTTON_DPAD_UP: menu_key(Menu::Key::Up); break;
                case SDL_CONTROLLER_BUTTON_DPAD_DOWN: menu_key(Menu::Key::Down); break;
                case SDL_CONTROLLER_BUTTON_DPAD_LEFT: menu_key(Menu::Key::Left); break;
                case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: menu_key(Menu::Key::Right); break;
                case SDL_CONTROLLER_BUTTON_A:
                case SDL_CONTROLLER_BUTTON_START: menu_key(Menu::Key::Accept); break;
                case SDL_CONTROLLER_BUTTON_B:
                case SDL_CONTROLLER_BUTTON_BACK:
                case SDL_CONTROLLER_BUTTON_GUIDE: menu_key(Menu::Key::Back); break;
                default: break;
            }
        } else if ((e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) ||
                   (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE)) {
            menu_.open(false);
            if (audio_dev_) SDL_PauseAudioDevice(audio_dev_, 1);
        }
        else if (e.type == SDL_CONTROLLERDEVICEADDED && !pad_) pad_ = SDL_GameControllerOpen(e.cdevice.which);
        else if (e.type == SDL_CONTROLLERDEVICEADDED && opt_.coop && !pad2_) pad2_ = SDL_GameControllerOpen(e.cdevice.which);
        else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) choose_pacing();
        else if (e.type == SDL_KEYDOWN && !e.key.repeat &&
                 (e.key.keysym.sym == SDLK_F11 ||
                  (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)))) {
            settings_.fullscreen = !fullscreen_;
            apply_settings(true);
        }
        else if (e.type == SDL_KEYDOWN && !e.key.repeat && e.key.keysym.sym == SDLK_F9) {
            settings_.run_ahead = (settings_.run_ahead + 1) % 3;
            apply_settings(true);
            std::printf("run-ahead: %d frame%s\n", run_ahead_, run_ahead_ == 1 ? "" : "s");
        }
        else if (e.type == SDL_KEYDOWN && !e.key.repeat && e.key.keysym.sym == SDLK_F10) {
            settings_.smooth_motion = !settings_.smooth_motion;
            apply_settings(true);
            std::printf("in-between frames %s%s\n", smooth_ ? "on" : "off",
                        smooth_ && !vsync_ ? " (no effect without vsync)" : "");
        }
    }
    // (--coop) with one gamepad it is player 2's and player 1 uses the keyboard; with two, the first is player 1's.
    uint8_t pads = keyboard_buttons() | pad_buttons(opt_.coop && !pad2_ ? nullptr : pad_);
    if (hold_input_) {   // the key that closed the menu is not the game's
        if (pads != 0) return 0;
        hold_input_ = false;
    }
    return pads;
}

uint8_t Session::second_pad() {
    if (!opt_.coop) return 0;
    return pad_buttons(pad2_ ? pad2_ : pad_);
}

bool Session::frame(const FrameOptions& fo) {
    if (opt_.frames >= 0 && frame_ >= opt_.frames) return false;
    if (window_) poll_input();
    if (quit_) return false;

    if (load_pending_ >= 0 && !ref_) skip_to_saved_game();
    audio_.clear();
    const uint64_t apu_start = m.apu.cycle();
    FrameStats stats;
    if (!ref_) {
        if (kt_) {
            kt_before_->copy_state_from(m);
            game::spawn_log::frame_spawns.clear();
        }
        stats = run_frame(m, *runner_, audio_, fo);
        if (kt_ && !game::spawn_log::frame_spawns.empty()) kind_test();
    } else {
        // The reference (interpreter) runs first. Rewritten code takes
        // different CPU time, which changes how often the main loop stirs
        // ram_random, so in relaxed mode the reference's value is used.
        ref_->input = m.input;
        ref_audio_.clear();
        ref_->log_apu = m.log_apu = true;
        ref_->apu_log.clear();
        m.apu_log.clear();
        uint8_t ref_random = 0;
        FrameOptions ref_fo;
        ref_fo.lag = fo.lag;   // the after_nmi check is for the played machine
        ref_fo.lag_sound_busy = fo.lag_sound_busy;
        ref_fo.skip_nmi = fo.skip_nmi;
        ref_fo.before_nmi = [&](Machine& r) {
            if (fo.before_nmi) fo.before_nmi(r);
            ref_random = r.ram[kRamRandom];
        };
        run_frame(*ref_, ref_runner_, ref_audio_, ref_fo);

        FrameOptions played = fo;
        if (compare_.relaxed) {
            played.before_nmi = [&](Machine& p) {
                if (fo.before_nmi) fo.before_nmi(p);
                p.ram[kRamRandom] = ref_random;
            };
        }
        stats = run_frame(m, *runner_, audio_, played);

        std::string diff = compare_machines(*ref_, m, compare_);
        if (!diff.empty()) {
            std::printf("lockstep: frame %ld differs (interpreter vs recompiled):\n%s", frame_, diff.c_str());
            failed_ = true;
            return false;
        }
        if (m.apu_log != ref_->apu_log && strip_dmc_starts(m.apu_log) == strip_dmc_starts(ref_->apu_log)) {
            // Only a DPCM sample start differs: whether the previous sample
            // still blocks it depends on CPU timing (see kRamDmcPriority).
            apu_dmc_differs_++;
        } else if (m.apu_log != ref_->apu_log) {
            failed_ = true;
            if (apu_differs_++ == 0) {
                std::printf("lockstep: frame %ld: APU writes differ (interpreter vs recompiled):\n", frame_);
                for (const auto* log : {&ref_->apu_log, &m.apu_log}) {
                    std::printf("  ");
                    for (size_t i = 0; i < log->size() && i < 40; i++)
                        std::printf(" %04X=%02X", (*log)[i] >> 8, (*log)[i] & 0xFF);
                    std::printf("%s\n", log->size() > 40 ? " ..." : "");
                }
            }
            return false;
        }
        if (compare_.relaxed && m.ram[kRamDmcPriority] != ref_->ram[kRamDmcPriority]) {
            // CPU timing decided what the sound engine's DMC status read saw.
            m.ram[kRamDmcPriority] = ref_->ram[kRamDmcPriority];
            lockstep_dmc_resyncs_++;
        }
    }
    // --run-ahead-check: the frame predicted last time, if the input stayed.
    if (opt_.run_ahead_check && have_prediction_ && m.input.buttons[0] == predicted_input_[0] &&
        m.input.buttons[1] == predicted_input_[1]) {
        ahead_checked_++;
        if (std::memcmp(predicted_.data(), m.ppu.frame, predicted_.size()) != 0 && ahead_mismatches_++ == 0)
            std::printf("run-ahead: frame %ld differs from its prediction\n", frame_);
    }
    // What changes the game goes here, on the frame itself: run-ahead's
    // frames below are thrown away (saves_frame starting a saved game too).
    game::spawn_log::frame = frame_;
    if (frame_ == opt_.widescreen_from) m.tweaks.wide_margin = wide_margin(Settings::Aspect::Square);
    if (frame_ == opt_.random_from) start_randomizer(true);
    if (frame_ == opt_.options_from) gameplay_options();
    saves_frame();
    if (m.tweaks.famicom_music) music_.frame(m, audio_, kAudioRate);   // (on the real frames' sound)
    if (m.tweaks.famicom_sound) famicom_.frame(m.apu.cycle() - apu_start, audio_);
    if (kinds_log_) game::randomizer::log_kinds(m, kinds_log_, frame_);
    if (player_log_) {
        // frame, character (ram_plr_id), state, X, Y (screen), camera, held and pressed buttons,
        // the two characters (ram_0039, ram_partner), the stage part (ram_blk_id_*), the scripts
        // (ram_main_script, ram_002A_script, ram_006B_subscript), the scene's step (ram_07EC, ram_07ED, ram_07EF)
        std::fprintf(player_log_,
                     "%ld %u %02X %02X %02X %02X%02X %02X %02X %02X %02X %02X-%02X-%02X %02X %02X %02X %02X %02X %02X\n",
                     frame_, m.ram[0x54E], m.ram[0x565], m.ram[0x438], m.ram[0x41C], m.ram[0x57], m.ram[0x56],
                     m.ram[0x28], m.ram[0x26], m.ram[0x39], m.ram[0x3A], m.ram[0x32], m.ram[0x33], m.ram[0x34],
                     m.ram[0x18], m.ram[0x2A], m.ram[0x6B], m.ram[0x7EC], m.ram[0x7ED], m.ram[0x7EF]);
    }
    if (opt_.kill_boss >= 0) boss_test();
    for (auto& [at, addr, val] : opt_.pokes)
        if (at == frame_) m.ram[addr & 0x7FF] = uint8_t(val);
    const bool ahead = run_ahead_ > 0 && !ref_ && (window_ || opt_.run_ahead_check);
    if (ahead) {
        saved_->copy_state_from(m);
        Machine::SoundListener* listener = m.sound_listener;   // (hears the real frames only)
        m.sound_listener = nullptr;
        for (int i = 0; i < run_ahead_; i++) {
            ahead_audio_.clear();
            run_frame(m, *runner_, ahead_audio_, FrameOptions{});
        }
        m.sound_listener = listener;
        if (opt_.run_ahead_check) {
            predicted_.assign(m.ppu.frame, m.ppu.frame + sizeof(m.ppu.frame));
            predicted_input_[0] = m.input.buttons[0];
            predicted_input_[1] = m.input.buttons[1];
            have_prediction_ = run_ahead_ == 1;
        }
    }
    wide_.track(m, rom_);
    if (m.ppu.capture) {
        const int margin = smooth_margin();
        const bool layers = margin > 0 && (smooth_ || opt_.smooth_check || !opt_.smooth_shots.empty());
        if (layers) wide_.layers(wide_.begin(m, rom_), margin, InBetween::kPad, wide_layers_);
        inbetween_.push(m.ppu, m.oam_owners_shown, layers ? &wide_layers_ : nullptr);
        if (opt_.smooth_check) check_smooth();
        for (auto& [at, prefix] : opt_.smooth_shots) {   // pictures between frame - 1 and frame, at 2x
            if (at != frame_) continue;
            const int w = Ppu::kWidth + 2 * margin;
            std::vector<uint32_t> pic(size_t(w * 2) * Ppu::kHeight * 2);
            for (int q = 0; q <= 4; q++) {
                inbetween_.draw(q / 4.0, 2, margin, pic.data());
                std::string path = prefix + "_" + std::to_string(q * 25) + ".png";
                if (!write_png(path, pic.data(), w * 2, Ppu::kHeight * 2))
                    std::fprintf(stderr, "cv3: cannot write %s\n", path.c_str());
            }
        }
    }
    if (stats.would_lag) lag_frames_++;
    if (!opt_.wav.empty()) wav_.insert(wav_.end(), audio_.begin(), audio_.end());

    for (auto& [at, path] : opt_.shots) {
        if (at != frame_) continue;
        std::vector<uint32_t> pic(size_t(Ppu::kWidth) * Ppu::kHeight);
        to_rgb(m.ppu, pic.data());
        if (!write_png(path, pic.data(), Ppu::kWidth, Ppu::kHeight))
            std::fprintf(stderr, "cv3: cannot write %s\n", path.c_str());
    }
    for (auto& [at, path] : opt_.wide_shots) {
        if (at != frame_) continue;
        int margin = wide_margin(Settings::Aspect::Square);
        std::vector<uint32_t> pic(size_t(Ppu::kWidth + 2 * margin) * Ppu::kHeight);
        compose_wide(m, rom_, wide_, margin, pic.data());
        if (!write_png(path, pic.data(), Ppu::kWidth + 2 * margin, Ppu::kHeight))
            std::fprintf(stderr, "cv3: cannot write %s\n", path.c_str());
    }
    for (auto& [at, path] : opt_.options_shots) {
        if (at != frame_) continue;
        std::vector<uint32_t> pic(size_t(Ppu::kWidth) * Ppu::kHeight);
        to_rgb(m.ppu, pic.data());
        Menu shot(rom_, settings_);
        shot.open(true);
        if (path.rfind("newgame", 0) == std::string::npos && path.find("newgame") == std::string::npos) {
            shot.press(Menu::Key::Up);   // (round past QUIT to OPTIONS)
            shot.press(Menu::Key::Up);
        }   // (a file named ...newgame...: the NEW GAME page)
        shot.press(Menu::Key::Accept);
        shot.draw(pic.data());
        if (!write_png(path, pic.data(), Ppu::kWidth, Ppu::kHeight))
            std::fprintf(stderr, "cv3: cannot write %s\n", path.c_str());
    }
    for (auto& [at, path] : opt_.menu_shots) {
        if (at != frame_) continue;
        std::vector<uint32_t> pic(size_t(Ppu::kWidth) * Ppu::kHeight);
        to_rgb(m.ppu, pic.data());
        Menu shot(rom_, settings_);
        shot.set_slots(slot_rows());
        shot.open(false);
        shot.draw(pic.data());
        if (!write_png(path, pic.data(), Ppu::kWidth, Ppu::kHeight))
            std::fprintf(stderr, "cv3: cannot write %s\n", path.c_str());
    }
    if (window_) show_frame();   // shows the run-ahead frame; the audio is the real one
    if (ahead) m.copy_state_from(*saved_);
    frame_++;
    return true;
}

// --- Pacing ------------------------------------------------------------------------
//
// The game makes 60.0988 frames per second; the display refreshes at its own
// rate. With vsync on a display at about 60, 120, 180 or 240 Hz, every game
// frame is shown for exactly 1-4 refreshes, so motion is perfectly even and
// the game runs at the display's rate (60.000 Hz on a 60 Hz display, 0.16%
// slower than an NES). Other refresh rates (75, 144 Hz...) and --no-vsync
// time game frames by the clock and show the latest at each refresh. Audio
// never blocks: it is resampled slightly to keep its queue steady.

// Fullscreen picks a display mode whose refresh rate is a multiple of 60 Hz
// (120 Hz first), so every game frame can be shown for the same number of
// refreshes: a 144 or 165 Hz monitor can only show 60 fps unevenly.
void Session::set_fullscreen(bool on) {
    if (on) {
        int display = SDL_GetWindowDisplayIndex(window_);
        SDL_DisplayMode desktop{}, best{};
        SDL_GetDesktopDisplayMode(display, &desktop);
        int best_rank = 0;
        for (int i = 0, n = SDL_GetNumDisplayModes(display); i < n; i++) {
            SDL_DisplayMode mode{};
            if (SDL_GetDisplayMode(display, i, &mode) != 0) continue;
            if (mode.w != desktop.w || mode.h != desktop.h) continue;
            static const int kPreference[] = {120, 240, 180, 60};   // best first
            for (int r = 0; r < 4; r++) {
                int rank = 4 - r;
                if (std::abs(mode.refresh_rate - kPreference[r]) <= kPreference[r] / 60 && rank > best_rank) {
                    best = mode;
                    best_rank = rank;
                }
            }
        }
        SDL_DisplayMode mode = best_rank ? best : desktop;
        SDL_SetWindowDisplayMode(window_, &mode);
        if (SDL_SetWindowFullscreen(window_, SDL_WINDOW_FULLSCREEN) != 0) {
            std::fprintf(stderr, "cv3: fullscreen: %s\n", SDL_GetError());
            return;
        }
        fullscreen_ = true;
    } else {
        SDL_SetWindowFullscreen(window_, 0);
        fullscreen_ = false;
    }
    choose_pacing();
}

void Session::choose_pacing() {
    SDL_DisplayMode mode{};
    int display = SDL_GetWindowDisplayIndex(window_);
    int hz = (display >= 0 && SDL_GetCurrentDisplayMode(display, &mode) == 0) ? mode.refresh_rate : 0;
    refresh_period_ = hz > 0 ? 1.0 / hz : 1.0 / 60;
    refreshes_per_frame_ = 0;
    for (int k = 1; k <= 4 && vsync_; k++)
        if (std::abs(hz - 60.0 * k) <= 1.0 * k) refreshes_per_frame_ = k;
    next_tick_ = SDL_GetPerformanceCounter();
    last_present_ = next_tick_;
    checked_presents_ = 0;
    measured_ = 0;
    std::printf("display: %d Hz, %s\n", hz,
                refreshes_per_frame_ ? ("vsync, each frame shown for " + std::to_string(refreshes_per_frame_) +
                                        " refresh" + (refreshes_per_frame_ > 1 ? "es" : "")).c_str()
                : vsync_ ? "vsync, frames timed by the clock" : "no vsync, frames timed by the clock");
}

// Where the picture goes in a w x h window: as large as fits at the chosen
// aspect ratio; the sharp filter keeps whole-number scales.
SDL_Rect Session::picture_rect(int w, int h) const {
    double aspect = settings_.aspect == Settings::Aspect::Nes       ? 8.0 / 7.0
                    : settings_.aspect == Settings::Aspect::Wide4x3 ? 320.0 / 256.0
                                                                    : 1.0;
    double pw = width() * aspect, ph = Ppu::kHeight;
    double scale = std::min(w / pw, h / ph);
    if (settings_.filter == Settings::Filter::Sharp && scale >= 1) scale = std::floor(scale);
    int dw = int(pw * scale + 0.5), dh = int(ph * scale + 0.5);
    return SDL_Rect{(w - dw) / 2, (h - dh) / 2, dw, dh};
}

void Session::draw(SDL_Texture* tex) {
    SDL_Texture* src = tex ? tex : texture_;
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(renderer_, &w, &h);
    const SDL_Rect dst = picture_rect(w, h);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);
    switch (settings_.filter) {
        case Settings::Filter::Sharp:
            SDL_SetTextureScaleMode(src, SDL_ScaleModeNearest);
            SDL_RenderCopy(renderer_, src, nullptr, &dst);
            break;
        case Settings::Filter::Smooth:
            SDL_SetTextureScaleMode(src, SDL_ScaleModeLinear);
            SDL_RenderCopy(renderer_, src, nullptr, &dst);
            break;
        case Settings::Filter::SharpSmooth:
        case Settings::Filter::Scanlines: {
            // Sharp-smooth: blocky pixels at the next whole-number scale up,
            // then smoothly to the window, so pixels stay even and crisp at
            // any size or aspect. Scanlines: the same, with every picture
            // line's lower part darkened.
            int p = std::max(1, int(std::ceil(double(dst.h) / Ppu::kHeight)));
            if (p != prescale_ || !prescaled_ || prescaled_width_ != width()) {
                if (prescaled_) SDL_DestroyTexture(prescaled_);
                prescaled_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET,
                                               width() * p, Ppu::kHeight * p);
                prescale_ = p;
                prescaled_width_ = width();
            }
            if (!prescaled_ || SDL_SetRenderTarget(renderer_, prescaled_) != 0) {   // no render targets
                SDL_SetTextureScaleMode(src, SDL_ScaleModeLinear);
                SDL_RenderCopy(renderer_, src, nullptr, &dst);
                break;
            }
            SDL_SetTextureScaleMode(src, SDL_ScaleModeNearest);
            SDL_RenderCopy(renderer_, src, nullptr, nullptr);
            if (settings_.filter == Settings::Filter::Scanlines && p >= 2) {
                SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 120);
                int dark = std::max(1, p / 3);
                for (int y = 0; y < Ppu::kHeight; y++) {
                    SDL_Rect line{0, (y + 1) * p - dark, width() * p, dark};
                    SDL_RenderFillRect(renderer_, &line);
                }
                SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_NONE);
                SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
            }
            SDL_SetRenderTarget(renderer_, nullptr);
            SDL_SetTextureScaleMode(prescaled_, SDL_ScaleModeLinear);
            SDL_RenderCopy(renderer_, prescaled_, nullptr, &dst);
            break;
        }
    }
    SDL_RenderPresent(renderer_);
    // Vsync can be ignored by the driver (or a minimized window): if the
    // first presents return much faster than the refresh, use the clock.
    uint64_t now = SDL_GetPerformanceCounter();
    if (refreshes_per_frame_ && checked_presents_ < 120) {
        measured_ += double(now - last_present_) / SDL_GetPerformanceFrequency();
        if (++checked_presents_ == 120 && measured_ / 120 < 0.6 * refresh_period_) {
            std::printf("display: vsync is not limiting presents; frames timed by the clock\n");
            refreshes_per_frame_ = 0;
            next_tick_ = now;
        }
    }
    last_present_ = now;
}

void Session::sleep_until(uint64_t tick) {
    const uint64_t freq = SDL_GetPerformanceFrequency();
    for (;;) {
        uint64_t now = SDL_GetPerformanceCounter();
        if (now >= tick) return;
        double ms = double(tick - now) * 1000.0 / freq;
        if (ms > 2.0) SDL_Delay(Uint32(ms - 1.5));   // coarse sleep, then spin the last bit
    }
}

void Session::show_frame() {
    compose_wide(m, rom_, wide_, margin_, rgb_.data());
    SDL_UpdateTexture(texture_, nullptr, rgb_.data(), width() * 4);
    if (audio_dev_) queue_audio();

    bool minimized = SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED;
    frame_time_ = SDL_GetPerformanceCounter();
    const bool smooth = smooth_ && vsync_ && !minimized;
    if (opt_.pacing_stats) {
        uint64_t now = SDL_GetPerformanceCounter();
        if (last_shown_) shown_.push_back(double(now - last_shown_) / SDL_GetPerformanceFrequency());
        last_shown_ = now;
    }
    if (refreshes_per_frame_ && !minimized) {
        for (int i = 0; i < refreshes_per_frame_; i++) {   // each waits for a refresh
            if (smooth) present_at(double(i + 1) / refreshes_per_frame_);
            else draw();
        }
        return;
    }
    const uint64_t freq = SDL_GetPerformanceFrequency();
    const uint64_t period = uint64_t(freq / 60.0988);
    next_tick_ += period;
    uint64_t now = SDL_GetPerformanceCounter();
    if (now > next_tick_ + 4 * period) next_tick_ = now;   // fell far behind (a stall): don't race
    if (vsync_ && !minimized) {
        // Show this frame at the next refresh, and again at later ones until
        // the next game frame is due within half a refresh.
        const uint64_t half_refresh = uint64_t(refresh_period_ * freq / 2);
        if (smooth) {
            // Each refresh shows the game as it should be at that refresh,
            // one game frame behind: t runs from the previous frame (0) to
            // this one (1) over this frame's ideal period, whatever refresh
            // the frame was actually made at.
            const uint64_t refresh = uint64_t(refresh_period_ * freq);
            const uint64_t this_tick = next_tick_ - period;
            do {
                // The next refresh: one period after the last present returned
                // (that happens at a refresh), unless that is already past.
                uint64_t now = SDL_GetPerformanceCounter();
                uint64_t shown_at = last_present_ + refresh;
                if (shown_at < now) shown_at = now + refresh;
                double t = shown_at > this_tick ? double(shown_at - this_tick) / double(period) : 0;
                present_at(std::min(t, 1.0));
            } while (SDL_GetPerformanceCounter() + refresh <= next_tick_);
            return;
        }
        do draw();
        while (SDL_GetPerformanceCounter() + half_refresh < next_tick_);
    } else {
        if (!minimized) draw();
        sleep_until(next_tick_);
    }
}

// An in-between picture at t (0 = previous game frame, 1 = latest), drawn at
// the window's integer scale (at most 5; larger scales use a divisor, and
// the GPU scales the rest).
void Session::present_at(double t) {
    if (opt_.pacing_stats) shown_game_time_.push_back(double(frame_) - 1 + std::clamp(t, 0.0, 1.0));
    if (t >= 0.999 || !inbetween_.has_frame()) {
        draw();
        return;
    }
    if (t < 0) t = 0;
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(renderer_, &w, &h);
    int scale = std::max(1, std::min(w / width(), h / Ppu::kHeight));
    int s = scale;
    if (s > 5) {
        s = 4;
        for (int d = 5; d >= 2; d--)
            if (scale % d == 0) {
                s = d;
                break;
            }
    }
    if (s != smooth_scale_ || width() != smooth_width_ || !smooth_tex_) {
        if (smooth_tex_) SDL_DestroyTexture(smooth_tex_);
        smooth_tex_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                        width() * s, Ppu::kHeight * s);
        smooth_scale_ = s;
        smooth_width_ = width();
        smooth_rgb_.resize(size_t(width() * s) * Ppu::kHeight * s);
    }
    uint64_t t0 = SDL_GetPerformanceCounter();
    inbetween_.draw(t, s, margin_, smooth_rgb_.data());
    SDL_UpdateTexture(smooth_tex_, nullptr, smooth_rgb_.data(), width() * s * 4);
    smooth_ms_ += double(SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency();
    smooth_drawn_++;
    draw(smooth_tex_);
}

// --kind-test K: a frame with spawns the randomizer may change is run again
// from its start with enemy kind K forced, then 150 frames with no buttons
// held; a line per forced enemy: where it started, how far it went, how
// long it lasted. (The session itself goes on unchanged.)
void Session::kind_test() {
    namespace rnd = game::randomizer;
    bool any = false;
    for (auto [slot, type] : game::spawn_log::frame_spawns) {
        const rnd::SpawnerKind& sk = rnd::kSpawnerKinds[type & 0x7F];
        any |= sk.place != rnd::kNone && sk.place != rnd::kBoss;
    }
    game::spawn_log::frame_spawns.clear();
    if (!any) return;
    Machine& t = *kt_;
    t.copy_state_from(*kt_before_);
    t.tweaks = m.tweaks;
    t.tweaks.random_enemies = t.tweaks.random_streams = t.tweaks.random_anywhere = true;
    t.tweaks.force_enemy = opt_.kind_test;
    std::vector<int16_t> sound;
    run_frame(t, *runner_, sound, FrameOptions{});
    game::spawn_log::frame_spawns.clear();
    struct Track {
        uint8_t slot;
        int x0, y0, xmin, xmax, ymin, ymax, alive;
    };
    std::vector<Track> tracks;
    auto screen_x = [&](uint8_t s) {
        int lo = t.ram[0x438 + s];   // (the screen-over flag: a screen left or right, split at $80)
        return (t.ram[0x470 + s] & 0x01) ? (lo >= 0x80 ? lo - 256 : lo + 256) : lo;
    };
    for (uint8_t s = 1; s < 0x1C; s++) {
        if (t.obj_kind[s] != opt_.kind_test || !rnd::kind_of(t, s)) continue;
        int x = screen_x(s), y = t.ram[0x41C + s];
        tracks.push_back({s, x, y, x, x, y, y, 0});
    }
    for (int i = 0; i < 150; i++) {
        t.input.buttons[0] = t.input.buttons[1] = 0;
        run_frame(t, *runner_, sound, FrameOptions{});
        for (Track& k : tracks) {
            if (!rnd::kind_of(t, k.slot)) continue;
            int x = screen_x(k.slot), y = t.ram[0x41C + k.slot];
            k.alive++;
            k.xmin = std::min(k.xmin, x), k.xmax = std::max(k.xmax, x);
            k.ymin = std::min(k.ymin, y), k.ymax = std::max(k.ymax, y);
        }
    }
    game::spawn_log::frame_spawns.clear();
    for (const Track& k : tracks)
        std::printf("kindtest %ld room %02X-%02X-%02X slot %02X at %d,%d x %d..%d y %d..%d alive %d\n", frame_,
                    m.ram[0x32], m.ram[0x33], m.ram[0x34], k.slot, k.x0, k.y0, k.xmin, k.xmax, k.ymin, k.ymax, k.alive);
}

// --smooth-check: at t = 1 the in-between picture must be the PPU's frame
// (widescreen: with the margins as compose_wide draws them).
void Session::check_smooth() {
    const int margin = smooth_margin(), w = Ppu::kWidth + 2 * margin;
    static std::vector<uint32_t> out, want, big;
    out.resize(size_t(w) * Ppu::kHeight);
    want.resize(out.size());
    inbetween_.draw(1.0, 1, margin, out.data());
    compose_wide(m, rom_, wide_, margin, want.data());
    smooth_checked_++;
    for (size_t i = 0; i < out.size(); i++) {
        if ((out[i] ^ want[i]) & 0xFFFFFF) {
            if (smooth_mismatches_++ == 0)
                std::printf("smooth: frame %ld differs at x=%d y=%d\n", frame_, int(i % size_t(w)) - margin,
                            int(i / size_t(w)));
            break;
        }
    }
    if (frame_ % 7 == 0) {   // exercise the in-between path too
        big.resize(size_t(w * 3) * Ppu::kHeight * 3);
        inbetween_.draw(0.5, 3, margin, big.data());
    }
}

// Dynamic rate control: the game's audio is resampled by up to 0.5% so the
// device queue stays near its target (about 50 ms) whatever the frame rate.
void Session::queue_audio() {
    const double target = 3.0 * kAudioRate / 60;   // samples
    double queued = double(SDL_GetQueuedAudioSize(audio_dev_)) / sizeof(int16_t);
    if (frame_ > 30) {
        audio_queued_sum_ += queued;
        audio_checks_++;
    }
    if (queued > 4 * target) {   // after a stall: drop the backlog
        SDL_ClearQueuedAudio(audio_dev_);
        queued = 0;
        if (frame_ > 30) audio_drops_++;
    }
    if (queued == 0) {   // start, or ran dry: refill with silence first
        if (frame_ > 30) audio_refills_++;
        std::vector<int16_t> silence(size_t(target / 2), audio_last_);
        SDL_QueueAudio(audio_dev_, silence.data(), Uint32(silence.size() * sizeof(int16_t)));
        queued = double(silence.size());
    }
    if (audio_.empty()) return;
    double ratio = 1.0 + 0.005 * std::clamp(2 * (target - queued) / target, -1.0, 1.0);
    double step = 1.0 / ratio;   // input samples per output sample
    const double n = double(audio_.size());
    std::vector<int16_t> out;
    out.reserve(audio_.size() + 8);
    double pos = audio_pos_;   // may be in [-1, 0): between the last frame's end and this one
    while (pos < n - 1) {
        double fl = std::floor(pos);
        int i = int(fl);
        double f = pos - fl;
        double s0 = i < 0 ? audio_last_ : audio_[size_t(i)];
        double s1 = audio_[size_t(i + 1)];
        out.push_back(int16_t(std::lround(s0 + (s1 - s0) * f)));
        pos += step;
    }
    audio_pos_ = pos - n;
    audio_last_ = audio_.back();
    SDL_QueueAudio(audio_dev_, out.data(), Uint32(out.size() * sizeof(int16_t)));
}

// Free play, or an .fm2 movie fed one input per frame. A finished movie
// ends a headless run; with a window the game keeps running without input.
void play(Session& s, const Fm2Movie& movie, bool headless) {
    // fm2 frames count from power-on; the reset handler waits out a couple.
    size_t movie_pos = s.power_on_frames();
    while (!s.quit()) {
        if (s.menu_open()) {   // paused
            s.menu_frame();
            continue;
        }
        uint8_t pads[2] = {0, 0};
        if (!movie.frames.empty()) {
            if (movie_pos < movie.frames.size()) {
                pads[0] = movie.frames[movie_pos].pad[0];
                pads[1] = movie.frames[movie_pos].pad[1];
                movie_pos++;
            } else if (headless) {
                break;
            }
        } else {
            pads[0] = s.poll_input();
            pads[1] = s.second_pad();
        }
        s.each_machine([&](Machine& mm) {
            mm.input.buttons[0] = pads[0];
            mm.input.buttons[1] = pads[1];
        });
        if (!s.frame()) break;
    }
}

void print_irq_written(const Machine& m) {
    std::string skipped;
    for (unsigned a = 0; a < 0x800; a++)
        if (m.irq_written[a]) skipped += " " + ram_name(uint16_t(a));
    std::printf("trace: not compared (written by IRQ handlers):%s\n", skipped.c_str());
}

// Replays an FCEUX trace: per hardware game frame, its lag frames and the
// frames in which the game had NMI off, then the frame itself with the
// recorded pads and ram_random, checking RAM against any snapshot.
//
// Game-logic RAM must match hardware exactly; a difference ends the replay
// (returns false). Two classes are timing-dependent in the frame model and
// only counted: sound-engine RAM, which may be a tick off after lag frames
// (kRamSoundEngine; re-synced from the snapshot so it cannot accumulate), and
// the OAM buffer, which differs in frames where an IRQ handler moves objects
// mid-frame (kRamOamBuffer; rebuilt by the game every frame).
bool replay_trace(Session& s, const Trace& trace) {
    std::bitset<0x800> sound, oam;
    for (const RamRange& r : kRamSoundEngine)
        for (unsigned a = r.first; a <= r.last; a++) sound.set(a);
    for (unsigned a = kRamOamBuffer.first; a <= kRamOamBuffer.last; a++) oam.set(a);
    uint32_t game_frame = 0, checked = 0, sound_resyncs = 0, oam_diffs = 0;
    bool fresh = true;   // nothing has run since the last power-on
    int64_t prev_hw_frame = -1;
    for (const Trace::Record& r : trace.records) {
        if (r.reset) {
            if (!fresh) s.power_on();
            fresh = true;
            prev_hw_frame = -1;
            continue;
        }
        fresh = false;
        s.game_frame = long(game_frame) - 1;   // lag and NMI-less frames belong to the previous one
        s.each_machine([&](Machine& mm) {
            mm.input.buttons[0] = r.pad[0];
            mm.input.buttons[1] = r.pad[1];
        });
        for (int i = 0; i < r.lag_nmis; i++) {
            FrameOptions lag;
            lag.lag = true;
            if (i < int(r.lag_sound_busy.size())) lag.lag_sound_busy = r.lag_sound_busy[i];
            if (!s.frame(lag)) return !s.failed();
        }
        // Hardware frames with no NMI at all (the game turns NMI off while
        // it rebuilds the screen). The first frame after power-on has no
        // reference point; the port's reset timing differs slightly there.
        if (prev_hw_frame >= 0) {
            FrameOptions off;
            off.skip_nmi = true;
            for (int64_t i = prev_hw_frame + 1 + r.lag_nmis; i < int64_t(r.hw_frame); i++)
                if (!s.frame(off)) return !s.failed();
        }
        prev_hw_frame = r.hw_frame;

        s.game_frame = game_frame;
        FrameOptions fo;
        fo.before_nmi = [&](Machine& mm) { mm.ram[kRamRandom] = r.random; };
        // (--widescreen-from, --random-from: the game plays differently from then on.)
        bool own_game = s.m.tweaks.wide_margin != 0 || s.m.tweaks.random_enemies || s.m.tweaks.random_bosses ||
                        (s.check_until() >= 0 && s.frame_number() >= s.check_until());
        auto snap = own_game ? trace.snapshots.end() : trace.snapshots.find(game_frame);
        bool mismatch = false, resync = false;
        if (snap != trace.snapshots.end()) {
            fo.after_nmi = [&](Machine& mm) {
                std::bitset<0x800> skip = mm.irq_written;
                for (uint16_t a : kRamIrqOwned) skip.set(a);
                // Hand-written code does not reproduce the original's scratch values.
                if (s.rewrites())
                    for (unsigned a = 0; a < 0x800; a++)
                        if (ram_is_scratch(uint16_t(a))) skip.set(a);
                const uint8_t* hw = snap->second.data();
                std::string diff = compare_ram(hw, mm.ram, mm.cpu.s, skip | sound | oam);
                checked++;
                if (!diff.empty()) {
                    std::printf("trace: game frame %u (hardware frame %u) game RAM differs from hardware:\n%s",
                                game_frame, r.hw_frame, diff.c_str());
                    mismatch = true;
                    return;
                }
                if (!compare_ram(hw, mm.ram, mm.cpu.s, skip | ~oam).empty()) oam_diffs++;
                std::string sound_diff = compare_ram(hw, mm.ram, mm.cpu.s, skip | ~sound);
                if (sound_diff.empty()) return;
                if (sound_resyncs < 3) {
                    std::printf("trace: game frame %u (hardware frame %u) sound engine a tick off, re-synced:\n%s",
                                game_frame, r.hw_frame, sound_diff.c_str());
                }
                sound_resyncs++;
                resync = true;
            };
        }
        if (!s.frame(fo)) return !s.failed();
        if (mismatch) {
            print_irq_written(s.m);
            s.fail();
            return false;
        }
        if (resync) {
            s.each_machine([&](Machine& mm) {
                for (unsigned a = 0; a < 0x800; a++)
                    if (sound[a]) mm.ram[a] = snap->second[a];
            });
        }
        game_frame++;
    }
    std::printf("trace: %u game frames replayed, %u RAM snapshots: game RAM matches hardware, "
                "sound engine re-synced %u times, OAM differs in %u\n", game_frame, checked,
                sound_resyncs, oam_diffs);
    print_irq_written(s.m);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    Options opt = parse_args(argc, argv);
    if (opt.rom.empty()) opt.rom = find_rom();
    if (opt.rom.empty()) {
        no_rom("No ROM found in the \"rom\" folder.", opt.headless);
        return 1;
    }

    Rom rom;
    if (std::string err = rom.load(opt.rom); !err.empty()) {
        no_rom(err, opt.headless);
        return 1;
    }
    Fm2Movie movie;
    if (!opt.movie.empty()) {
        if (std::string err = movie.load(opt.movie); !err.empty()) {
            std::fprintf(stderr, "cv3: %s\n", err.c_str());
            return 1;
        }
    }
    Trace trace;
    if (!opt.trace.empty()) {
        if (std::string err = trace.load(opt.trace); !err.empty()) {
            std::fprintf(stderr, "cv3: %s\n", err.c_str());
            return 1;
        }
    }

    Session s(rom, opt);
    s.find_music();
    if (opt.music_loops) {
        s.music_.print_loops();
        return 0;
    }
    if (!opt.famicom_ids.empty()) return write_famicom_ids(rom, s.famicom_, opt.famicom_ids) ? 0 : 1;
    if (!opt.headless && !s.open_window()) return 1;
    if (opt.unlimited_sprites) s.m.ppu.unlimited_sprites = true;
    if (opt.no_flicker) s.m.tweaks.fixed_sprite_order = true;
    if (opt.options_from < 0) s.gameplay_options();   // (else from that frame)
    s.m.tweaks.force_enemy = opt.force_enemy;
    if (opt.famicom_music) s.set_famicom(true);
    if ((opt.random_enemies || opt.random_bosses || opt.random_start || opt.random_allies || !opt.allies.empty()) &&
        opt.random_from < 0)
        s.start_randomizer();   // (else from that frame)

    if (opt.save_slot >= 0 || opt.load_slot >= 0) {
        s.load_slots();
        s.use_slot(opt.save_slot >= 0 ? opt.save_slot : opt.load_slot, opt.load_slot);
    }
    if (opt.widescreen) s.m.tweaks.wide_margin = wide_margin(Settings::Aspect::Square);
    if (!opt.spawn_log.empty()) game::spawn_log::file = std::fopen(opt.spawn_log.c_str(), "w");
    RamProbe probe;
    if (!opt.ram_liveness.empty()) s.m.probe = &probe;
    FILE* cpu_trace = nullptr;
    bool cpu_trace_active = false;
    if (!opt.dumps.empty() || !opt.trace_path.empty()) {
        Interpreter* in = s.interpreter();
        if (!in || opt.trace.empty()) {
            std::fprintf(stderr, "cv3: --dump-ram and --cpu-trace need --interp and --trace\n");
            return 2;
        }
        if (!opt.trace_path.empty()) cpu_trace = std::fopen(opt.trace_path.c_str(), "w");
        in->on_step = [&](Machine& mm) {
            const Cpu& c = mm.cpu;
            if (cpu_trace) {
                if (!cpu_trace_active && c.pc == opt.trace_from && s.game_frame == opt.trace_frame)
                    cpu_trace_active = true;
                if (cpu_trace_active) {
                    std::fprintf(cpu_trace, "%04X A=%02X X=%02X Y=%02X P=%02X S=%02X\n", c.pc, c.a,
                                 c.x, c.y, c.get_p(false), c.s);
                    if (c.pc == opt.trace_to) {
                        std::fclose(cpu_trace);
                        cpu_trace = nullptr;
                    }
                }
            }
            for (RamDump& d : opt.dumps) {
                if (d.done || mm.cpu.pc != d.pc || s.game_frame != d.game_frame) continue;
                if (FILE* f = std::fopen(d.path.c_str(), "wb")) {
                    std::fwrite(mm.ram, 1, sizeof(mm.ram), f);
                    std::fclose(f);
                }
                d.done = true;
            }
        };
    }
    try {
        s.power_on();
        if (!opt.trace.empty()) replay_trace(s, trace);
        else play(s, movie, opt.headless);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "cv3: frame %ld: %s\n", s.frames(), e.what());
        return 1;
    }

    s.print_pacing_stats();
    s.print_smooth_check();
    s.print_run_ahead_check();
    if (!opt.wav.empty() && !write_wav(opt.wav, s.wav()))
        std::fprintf(stderr, "cv3: cannot write %s\n", opt.wav.c_str());
    std::printf("ran %ld frames (%ld would have lagged on hardware)\n", s.frames(), s.lag_frames());
    if (s.rewrites()) std::printf("rewrites: %d hand-written routines active\n", s.rewrites());
    if (opt.lockstep && !s.failed()) {
        if (s.relaxed())
            std::printf("lockstep: all %ld frames match, APU writes too (relaxed: %d rewrites, decompiled code; "
                        "DMC priority re-synced %ld times, DPCM start differs in %ld frames)\n",
                        s.frames(), s.rewrites(), s.lockstep_dmc_resyncs(), s.apu_dmc_differs());
        else
            std::printf("lockstep: all %ld frames identical, APU writes too\n", s.frames());
    }
    if (!opt.interp) rc::print_fallback_stats();
    if (!opt.list_hits.empty()) rc::write_hits(opt.list_hits.c_str());
    if (!opt.ram_liveness.empty()) {   // one line a byte: L live across frames, S scratch, - unused
        if (FILE* f = std::fopen(opt.ram_liveness.c_str(), "w")) {
            for (unsigned a = 0; a < 0x800; a++)
                std::fprintf(f, "%03X %c %02X:%04X\n", a, probe.live[a] ? 'L' : probe.used[a] ? 'S' : '-',
                             probe.first_bank[a], probe.first_pc[a]);
            std::fclose(f);
        }
    }
#ifdef CV3_CPU_PROBE
    if (const char* out = std::getenv("CV3_CPU_PROBE")) cpu_probe::dump(out);
#endif
    return s.failed() ? 1 : 0;
}
