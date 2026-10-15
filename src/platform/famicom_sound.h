#pragma once
// The Famicom sound option: Akumajou Densetsu's own sound engine (the
// Japanese version, whose cartridge adds Konami's VRC6 chip: two more
// pulses and a sawtooth), run from the player's ROM of it.
//
// The game keeps its NES sound engine (game/sound.h): the game reads its
// state, so it runs as always, but all its channels are left out of the mix.
// Each call the game makes into it (play a sound, the per-frame update,
// stop, silence) is made into the Famicom engine too, through its own entry
// points, with the sound's id in the Famicom version's numbering (the
// Japanese version has two more effects, and some are in another order:
// kIdMap). The Famicom engine runs in a machine of its own: a 6502 (the
// interpreter's core), 2KB of RAM, the ROM's banks as the VRC6 maps them,
// and an APU with the VRC6's channels; its sound is added to the frame's.
//
// The engine is the NES one's sibling (same code, two more channels), so
// the few things the port does to the NES engine are done the same way:
// the pause flag is copied in before each update, and a fast swap's
// sound ends after its first part (cut_after_first_part).
#include <cstdint>
#include <string>
#include <vector>

#include "runtime/apu.h"
#include "runtime/machine.h"
#include "runtime/rom.h"

class FamicomSound : public Machine::SoundListener {
public:
    // Akumajou Densetsu (Japan): CRC32 of PRG and CHR (the header left out).
    static constexpr uint32_t kCrc32 = 0xE349AF38;

    FamicomSound();

    // Loads the ROM (checked by its CRC32) and starts the engine. Returns an
    // empty string, or why not.
    std::string load(const std::string& path);
    bool loaded() const { return !prg_.empty() && !failed_; }
    // Back to power-on (a new game, or the option turned on).
    void reset();

    // Machine::SoundListener: the game's calls, by NES id.
    void play(uint8_t id) override;
    void update(uint8_t pause_flag) override;
    void stop() override;
    void silence() override;
    void cut_after_first_part(uint8_t id) override;
    // The game's two sample banks ($87, $9E) are the Famicom version's $07
    // and $1E (the common drums are in both; the long samples only in $07).
    void dpcm_bank(uint8_t bank) override;

    // Ends the frame: its sound (`cycles` CPU cycles long, as the game's
    // frame was) is added to `audio`, the frame's samples.
    void frame(uint64_t cycles, std::vector<int16_t>& audio);

    // The NES id's sound in the Famicom version's numbering.
    static uint8_t famicom_id(uint8_t nes_id);

    // The 6502's bus (cpu6502_step).
    Cpu cpu;
    uint8_t read(uint16_t addr);
    void write(uint16_t addr, uint8_t val);
    uint16_t read16(uint16_t addr) { return uint16_t(read(addr) | read(uint16_t(addr + 1)) << 8); }
    void push(uint8_t v) { ram_[0x100 | cpu.s--] = v; }
    uint8_t pop() { return ram_[0x100 | ++cpu.s]; }

    // (tests) Every APU and VRC6 register write, as (cycle, address, value).
    struct Write {
        uint64_t cycle;
        uint16_t addr;
        uint8_t val;
    };
    std::vector<Write>* write_log = nullptr;

private:
    std::vector<uint8_t> prg_;
    uint8_t ram_[0x800] = {};
    uint8_t wram_[0x2000] = {};
    uint8_t bank_8000_ = 0, bank_c000_ = 0;   // VRC6: 16KB at $8000, 8KB at $C000
    Apu apu_;
    std::vector<int16_t> pending_;   // made, not yet added to a frame
    uint64_t frame_end_ = 0;         // the CPU cycle the last frame ended at
    // cut_after_first_part: the effect (Famicom id) and the parts each channel
    // has started (the Famicom version often plays it on two).
    uint8_t short_id_ = 0, short_parts_[9] = {};
    bool failed_ = false;

    friend bool write_famicom_ids(const Rom& rom, FamicomSound& fs, const std::string& path);
    void catch_up() { apu_.advance_to(cpu.cycles, pending_); }
    void set_gain(Apu::Channel c);
    // Runs the code at `addr` as a subroutine (until its RTS).
    void run(uint16_t addr);
    // Runs `addr` in the sound bank, as the game's sound calls do.
    void call_in_sound_bank(uint16_t addr);
};

// (tests: --famicom-ids FILE) Plays every sound on its own in both engines,
// the NES one by NES id and the Famicom one by Famicom id, for 150 frames
// each, and writes their APU (and VRC6) register writes, a line a frame:
// "N|F id frame: addr=val ...". tools/famicom_ids.py matches them up.
bool write_famicom_ids(const Rom& rom, FamicomSound& fs, const std::string& path);
