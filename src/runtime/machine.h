#pragma once
#include <bitset>
#include <cstdint>
#include <vector>

#include "runtime/apu.h"
#include "runtime/input.h"
#include "runtime/mmc5.h"
#include "runtime/ppu.h"

struct Rom;

// 6502 register file. Shared by the interpreter and (later) recompiled code,
// so flags are kept unpacked for cheap access from generated C++.
#ifdef CV3_CPU_PROBE
// A build with -DCV3_CPU_PROBE (tools/cpu_probe.sh) records, for every
// place in the code that writes a register or flag, how often the value
// it wrote was read before the next write: writes nobody reads are dead.
namespace cpu_probe {
void wrote(void* site, int reg, bool previous_read, void* previous_site);
void dump(const char* path);
}  // namespace cpu_probe

template <class T, int R>
struct Reg {
    T v{};
    mutable bool read = true;
    void* site = nullptr;
    Reg() = default;
    Reg(T x) : v(x) {}
    Reg(const Reg&) = default;
    Reg& operator=(const Reg&) = default;
    operator T() const {
        read = true;
        return v;
    }
    __attribute__((noinline)) Reg& operator=(T x) {
        void* at = __builtin_return_address(0);
        cpu_probe::wrote(at, R, read, site);
        site = at;
        read = false;
        v = x;
        return *this;
    }
    __attribute__((noinline)) Reg& operator++() {
        void* at = __builtin_return_address(0);
        read = true;
        cpu_probe::wrote(at, R, read, site);
        site = at;
        read = false;
        ++v;
        return *this;
    }
    __attribute__((noinline)) Reg& operator--() {
        void* at = __builtin_return_address(0);
        read = true;
        cpu_probe::wrote(at, R, read, site);
        site = at;
        read = false;
        --v;
        return *this;
    }
    T operator++(int) { T old = *this; ++*this; return old; }
    T operator--(int) { T old = *this; --*this; return old; }
    Reg& operator+=(T x) { return *this = T(T(*this) + x); }
    Reg& operator-=(T x) { return *this = T(T(*this) - x); }
    Reg& operator&=(T x) { return *this = T(T(*this) & x); }
    Reg& operator|=(T x) { return *this = T(T(*this) | x); }
    Reg& operator^=(T x) { return *this = T(T(*this) ^ x); }
    Reg& operator<<=(int k) { return *this = T(T(*this) << k); }
    Reg& operator>>=(int k) { return *this = T(T(*this) >> k); }
};
#define CV3_REG8(R) Reg<uint8_t, R>
#define CV3_FLAG(R) Reg<bool, R>
#else
#define CV3_REG8(R) uint8_t
#define CV3_FLAG(R) bool
#endif

struct Cpu {
    CV3_REG8(0) a = 0;
    CV3_REG8(1) x = 0;
    CV3_REG8(2) y = 0;
    uint8_t s = 0xFD;
    uint16_t pc = 0;
    CV3_FLAG(3) c = false;
    CV3_FLAG(4) z = false;
    bool i = true, d = false;
    CV3_FLAG(5) v = false;
    CV3_FLAG(6) n = false;
    uint64_t cycles = 0;

    uint8_t get_p(bool brk) const {
        return (c ? 0x01 : 0) | (z ? 0x02 : 0) | (i ? 0x04 : 0) | (d ? 0x08 : 0) |
               (brk ? 0x10 : 0) | 0x20 | (v ? 0x40 : 0) | (n ? 0x80 : 0);
    }
    void set_p(uint8_t p) {
        c = p & 0x01; z = p & 0x02; i = p & 0x04; d = p & 0x08; v = p & 0x40; n = p & 0x80;
    }
};

// The whole console: CPU state, 2KB RAM, MMC5 cartridge, PPU, APU, pads.
// Which object drew each OAM sprite, and where that object was on screen,
// for in-between frames (platform/inbetween.h).
struct OamOwners {
    static constexpr uint8_t kNone = 0xFF;
    static constexpr int kObjects = 32;
    uint8_t owner[64];           // object slot that drew the sprite, or kNone
    uint8_t obj_x[kObjects], obj_y[kObjects], obj_type[kObjects];
    uint8_t oam[256];            // the OAM bytes as written with these owners
    const SpriteArt* art[64];    // the sprite's own art (game/randomizer.h), or null
    // Widescreen (game/widescreen.h): the sprites the engine hid because
    // they hang past the screen's left or right edge, at the screen x they
    // would have had.
    struct Overhang {
        int16_t x;
        uint8_t y, tile, attr;
        const SpriteArt* art;
        uint8_t owner;   // the object slot that drew it
    };
    Overhang overhang[128];
    uint8_t overhang_count;
    void clear() {
        for (uint8_t& o : owner) o = kNone;
        for (const SpriteArt*& a : art) a = nullptr;
        overhang_count = 0;
    }
    void add_overhang(int x, uint8_t y, uint8_t tile, uint8_t attr, const SpriteArt* a, uint8_t obj) {
        if (overhang_count < 128) overhang[overhang_count++] = {int16_t(x), y, tile, attr, a, obj};
    }
};

// Optional watch on game RAM accesses (--ram-liveness): which bytes some
// frame reads before writing them, i.e. which carry state from one frame
// to the next. The rest are scratch: their value at a frame's end matters
// to nothing.
struct RamProbe {
    std::bitset<0x800> written;   // this frame
    std::bitset<0x800> live;      // read before being written, in some frame
    std::bitset<0x800> used;      // accessed at all
    uint16_t first_pc[0x800] = {};   // where the first such read was (the CPU's PC)
    uint8_t first_bank[0x800] = {};
    uint16_t pc = 0;                 // set by the reader before each access
    uint8_t bank = 0;
    bool armed = false;           // (power-on frames read RAM nothing wrote yet)
    void read(uint16_t a) {
        used.set(a);
        if (armed && !written[a] && !live[a]) {
            live.set(a);
            first_pc[a] = pc;
            first_bank[a] = bank;
        }
    }
    void write(uint16_t a) {
        used.set(a);
        written.set(a);
    }
    void new_frame(uint64_t frame) {
        written.reset();
        armed = frame >= 120;
    }
};

class Machine {
public:
    explicit Machine(const Rom& rom);
    void reset();   // power-on state; does not run any code
    // Makes this machine an exact copy of `o` (same ROM): a save state, used
    // for run-ahead.
    void copy_state_from(const Machine& o);

    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t val);
    uint16_t read16(uint16_t addr) { return read(addr) | (read(addr + 1) << 8); }

    void push(uint8_t v) { ram[0x100 | cpu.s--] = v; }
    uint8_t pop() { return ram[0x100 | ++cpu.s]; }

    Cpu cpu;
    uint8_t ram[0x800];
    RamProbe* probe = nullptr;
    Mmc5 mapper;
    Ppu ppu;
    Apu apu;
    Input input;

    // Audio produced since the frame driver last collected it.
    std::vector<int16_t> audio;
    // Frame timing: CPU cycle of the next vblank (NMI), and frames so far.
    uint64_t next_vblank = 0;
    uint64_t frame_count = 0;

    // APU register writes ($4000-$4017) in order, as addr << 8 | value, while
    // log_apu is set (lockstep compares them frame by frame).
    bool log_apu = false;
    std::vector<uint32_t> apu_log;

    // Sprite owners: written with the OAM buffer by the sprite engine
    // (game/sprites.cpp), and copied to oam_owners_shown by the OAM DMA,
    // minus slots changed in between by other code.
    OamOwners oam_owners_buffer{}, oam_owners_shown{};

    // Widescreen gameplay (game/spawner_loading.cpp): the 64-pixel column
    // of spawners and candles each of the six slots holds ($FF: unknown),
    // and the way the camera last moved (1: right).
    uint8_t wide_columns[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t wide_way = 1;

    // The enemy randomizer (game/randomizer.h): each object slot's enemy
    // kind ($FF: none) while its id is still kind_id, and the random
    // numbers' state.
    uint8_t obj_kind[0x1C] = {};
    uint8_t obj_kind_id[0x1C] = {};
    uint32_t random_state = 1;
    uint32_t random_seed = 1;   // the game's (the bosses: one per room for the whole game)
    uint8_t boss_room_id = 0;   // the boss the room's spawner made, before the randomizer
    uint8_t boss_room_y = 0;    //   and where (its Y)
    bool boss_swapped = false;  //   another boss came instead
    uint8_t boss_away[0x13] = {};   // frames each randomized boss has been off the screen in its fight
    uint16_t boss_entrance = 0;     // frames a randomized boss's entrance has lasted in its locked room
    // A sound effect cut short after its first part (fast swaps' sound,
    // game/sound.cpp): its id (0: none) and the parts begun so far.
    uint8_t short_effect = 0, short_effect_parts = 0;
    // (stair jumps, game/stair_jumps.cpp) let go of the stairs with Down + A:
    // Down doesn't catch stairs again until it is let go.
    bool stairs_let_go = false;
    // (stair jumps) In the air: the feet's world X the frame before (the
    // stairs' height there is where the feet were measured against).
    bool stairs_in_air = false;
    int stairs_air_x = 0;
    bool stairs_jumped_off = false;   // this jump began on the stairs
    uint8_t obj_spawned_id[0x1C] = {};   // (the enemy randomizer) what the spawner made there
    // (the ally randomizer, game/partner_scene.cpp) by character (0 Trevor,
    // 1 Sypha, 2 Grant, 3 Alucard): who joins where that one would.
    uint8_t ally_at[4] = {0, 1, 2, 3};
    // (enhancement) an object's own art for this frame (the map screen's
    // walkers when Trevor is not the first of the two; set every frame).
    SpriteArt obj_art[0x1C] = {};
    uint64_t obj_art_frame[0x1C] = {};   // frame_count + 1 it was set for (0: none)

    // (couch co-op, game/coop.cpp) player 2's saved state; state, so run-ahead and save states keep it.
    struct CoopState {
        alignas(8) uint8_t ctx[192] = {};   // game/coop.cpp's Context
        bool have = false;                  // player 2 exists
        bool ran = false;                   // it ran this frame (it is on the screen)
        int dead = 0;                       // frames left sitting out after being hurt to death
        uint8_t character = 0xFF;           // player 2's character (0xFF: not chosen yet, Tweaks::coop_character)
        uint8_t inventory[4] = {0, 0, 0, 5};   // its subweapon, multiplier, power and hearts, kept across respawns
        uint64_t last = 0;                  // the frame it last ran in
    } coop;

    // (couch co-op, game/coop.cpp) player 2's saved state; state, so run-ahead and save states keep it.
    struct CoopState {
        alignas(8) uint8_t ctx[192] = {};   // game/coop.cpp's Context
        bool have = false;                  // player 2 exists
        bool ran = false;                   // it ran this frame (it is on the screen)
        int dead = 0;                       // frames left sitting out after being hurt to death
        uint8_t character = 0xFF;           // player 2's character (0xFF: not chosen yet, Tweaks::coop_character)
        uint8_t inventory[4] = {0, 0, 0, 5};   // its subweapon, multiplier, power and hearts, kept across respawns
        uint64_t last = 0;                  // the frame it last ran in
        int pdown = 0;                      // frames left while the primary player is down as well (WAITING)
        uint8_t leader = 0;                 // who is the primary player (object slot 0): 0 player 1, 1 player 2
        uint8_t cam_req = 2;                // the camera direction player 2's frame asked for (0 left, 1 right, 2 none)
        uint8_t cam_spd_lo = 0, cam_spd_fr = 0;   // and its speed
        uint8_t scroller = 0;               // who moved the camera this frame: 0 nobody, 1 the primary, 2 the secondary
        uint8_t safe_x = 0x20, safe_y = 0xB0;     // the primary's last place on the ground
    } coop;

    // Enhancements the game code checks (settings, not state: copy_state_from
    // leaves them). All off is the original game.
    struct Tweaks {
        bool fixed_sprite_order = false;   // no flicker: objects fill OAM in order
        bool fast_doors = false;           // doors open and the camera scrolls faster (game/gameplay.cpp)
        bool air_control = false;          // Left/Right steer jumps and falls (game/player_motion.cpp)
        bool stair_jumps = false;          // jumping off stairs and landing on them (game/stair_jumps.cpp)
        bool coop = false;                 // a second player on pad 2 (game/coop.cpp)
        uint8_t coop_character = 0;        // its first character: 0 Trevor, 1 Sypha, 2 Grant, 3 Alucard
        bool fast_swap = false;            // Select swaps characters at once (game/stage_events.cpp)
        bool modern_difficulty = false;    // unlimited lives: deaths restart at the checkpoint (game/main_script.cpp)
        int wide_margin = 0;               // widescreen gameplay: the margins' width (game/wide_gameplay.h)
        bool random_enemies = false;       // enemy randomizer (game/randomizer.h)
        bool random_anywhere = false;      //   any enemy at any spawner (else one for the same kind of place)
        bool random_streams = false;       //   the spawners that keep making enemies too
        bool random_bosses = false;        //   the bosses fight in each other's rooms
        int force_boss = -1;               //   (tests: this boss in every room, by its place in the table)
        int force_enemy = -1;              //   (tests: this kind, kEnemyKinds' index, from every spawner it changes)
        bool random_start = false;         //   a new game starts as a random character (Trevor the other)
        bool random_allies = false;        //   other partners join where each would (game/partner_scene.cpp)
        bool famicom_music = false;        // the music channels silent: platform/music.h plays the soundtrack
        bool famicom_sound = false;        // all channels silent: sound_listener plays everything
    } tweaks;

    // (enhancement) Hears every call the game makes into its sound engine
    // (game/sound.h), so another engine can play them: the Famicom
    // version's, from its ROM (platform/famicom_sound.h). Not state: set
    // only on the real frames (run-ahead's run without it).
    struct SoundListener {
        virtual ~SoundListener() = default;
        virtual void play(uint8_t id) = 0;
        virtual void update(uint8_t pause_flag) = 0;   // ram_pause_flag
        virtual void stop() = 0;
        virtual void silence() = 0;
        virtual void cut_after_first_part(uint8_t id) = 0;
        // The DPCM samples' bank the game maps at $C000 (map_dpcm_bank).
        virtual void dpcm_bank(uint8_t bank) = 0;
    };
    SoundListener* sound_listener = nullptr;

    // RAM addresses ever changed by a scanline IRQ handler. On hardware the
    // IRQs interleave with the game logic, so these hold timing-dependent
    // values when compared against hardware snapshots (verify/trace).
    std::bitset<0x800> irq_written;
};

// Executes the game's code against a Machine. M1 provides an interpreter;
// M2 adds the statically recompiled code behind the same interface.
class CodeRunner {
public:
    virtual ~CodeRunner() = default;
    // Runs the reset handler until the CPU reaches the main loop.
    virtual void power_on(Machine& m) = 0;
    // Runs the handler at `vector` ($FFFA NMI, $FFFE IRQ) until its RTI.
    virtual void interrupt(Machine& m, uint16_t vector) = 0;
    // Runs the main loop (RNG spin, loc_E047_loop) for about `cycles` cycles.
    virtual void idle(Machine& m, int64_t cycles) = 0;
    // Frames that elapsed during power_on (the reset handler waits for vblank).
    virtual int power_on_frames() const { return 0; }
};

// loc_E047_loop in bank_FF.asm: the reset handler ends here and spins
// forever, stirring ram_random, while NMIs run the game.
constexpr uint16_t kMainLoopAddr = 0xE047;
constexpr uint16_t kNmiVector = 0xFFFA, kResetVector = 0xFFFC, kIrqVector = 0xFFFE;
