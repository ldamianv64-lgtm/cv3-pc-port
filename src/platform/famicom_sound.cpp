#include "platform/famicom_sound.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>

#include "game/kernel.h"
#include "runtime/cpu6502.h"
#include "runtime/rom.h"

namespace {

// The Famicom engine's entry points (the NES engine's, at their addresses
// in Akumajou Densetsu): the fixed bank's wrappers map the sound bank
// (16KB bank $0C at $8000) around the engine's routines.
constexpr uint8_t kSoundBank = 0x0C;
constexpr uint16_t kBankSwitch = 0xE2D0;    // A -> ram $23 and the VRC6's $8000 register
constexpr uint16_t kUpdate = 0xE238;        // sub_E24E_update_sound_engine_2's twin
constexpr uint16_t kPlay = 0xE249;          // sub_E25F_play_sound's twin: plays A
constexpr uint16_t kStop = 0x87AE;          // loc_875E_disable_sound_engine's twin
constexpr uint16_t kPauseFlag = 0x2D;       // ram_pause_flag ($2B on the NES)
constexpr uint16_t kGameBank = 0x23;        // ram_prg_bank ($21 on the NES)
constexpr uint16_t kSoundId = 0x109;        // the 9 channels' sound ids ($0107, 7 on the NES)
constexpr int kChannels = 9;
constexpr uint16_t kChannel = 0xEE;         // the channel being updated (ram_00EE_se_channel_index)
// The Famicom version plays many effects on both pulses, louder than the
// NES (the heart's: two pulses at 14, against one at 11; about twice as
// loud): an effect's channels at this level (the music's unchanged).
constexpr float kEffectGain = 0.6f;
// A sound effect's channel starts a new part (a note length header): loc_8E58
// on the NES, where cut_after_first_part ends it (loc_864E_FF, the end of a
// stream).
constexpr uint16_t kEffectHeader = 0x8E64;
constexpr uint16_t kEndChannel = 0x8628;
constexpr long kRunawayLimit = 1'000'000;

uint32_t crc32_of(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

}  // namespace

FamicomSound::FamicomSound() : apu_([this](uint16_t a) { return read(a); }) {}

std::string FamicomSound::load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return "cannot open " + path;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < 16 || data[0] != 'N' || data[1] != 'E' || data[2] != 'S' || data[3] != 0x1A)
        return path + " is not an NES ROM";
    const size_t prg = size_t(data[4]) * 0x4000, chr = size_t(data[5]) * 0x2000;
    const size_t offset = 16 + ((data[6] & 4) ? 512 : 0);
    if (prg != 0x40000 || data.size() < offset + prg + chr || crc32_of(&data[offset], prg + chr) != kCrc32)
        return path + " is not Akumajou Densetsu (Japan)";
    prg_.assign(data.begin() + long(offset), data.begin() + long(offset + prg));
    failed_ = false;
    reset();
    return "";
}

void FamicomSound::reset() {
    if (prg_.empty()) return;
    std::fill(std::begin(ram_), std::end(ram_), uint8_t(0));
    std::fill(std::begin(wram_), std::end(wram_), uint8_t(0));
    cpu = Cpu();
    failed_ = false;
    bank_8000_ = kSoundBank;
    bank_c000_ = 0x1E;   // what the game keeps there (the DPCM samples)
    apu_.reset();
    apu_.vrc6 = true;
    for (float& g : apu_.gain) g = 1.0f;
    pending_.clear();
    frame_end_ = 0;
    short_id_ = 0;
    std::fill(std::begin(short_parts_), std::end(short_parts_), uint8_t(0));
    ram_[kGameBank] = kSoundBank;
    write(0x4017, 0x40);
    write(0x4015, 0x0F);
    stop();
}

// The sound effects' ids (01-4D on the NES, 01-4F on the Famicom), matched
// by what each writes to the APU when played alone (tools/famicom_ids.py):
// most are in the same order, with the Famicom's two extra ones in between
// and a few moved. The Famicom versions often double an effect on the other
// pulse; score_count ($19) is on a VRC6 pulse there. $06 (an empty effect)
// is one of the Famicom's empty ones. $0A (a boss's, bank $92 $BD00) has no
// Famicom twin: the NES engine plays it (game/sound.cpp keeps it audible).
// Music ($4E-$6C) and the DPCM samples ($6D-$7C) are 2 further on, in the same
// order (the songs both tables list twice are the same ones).
constexpr uint8_t kEffectIds[0x4E] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x22, 0x06, 0x0E, 0x07, 0x00, 0x08, 0x09, 0x0A, 0x0B, 0x0C,
    0x0D, 0x10, 0x0F, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D,
    0x1E, 0x1F, 0x20, 0x21, 0x23, 0x25, 0x26, 0x27, 0x28, 0x24, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E,
    0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x36, 0x37, 0x38, 0x39, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41,
    0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F,
};

uint8_t FamicomSound::famicom_id(uint8_t nes_id) {
    if (nes_id < 0x4E) return kEffectIds[nes_id];
    if (nes_id <= 0x7C) return uint8_t(nes_id + 2);
    return 0;
}

// --- The calls --------------------------------------------------------------

void FamicomSound::play(uint8_t id) {
    const uint8_t famicom = famicom_id(id);
    if (!loaded() || famicom == 0) return;   // (0: the NES engine plays it)
    cpu.a = famicom;
    run(kPlay);
}

void FamicomSound::update(uint8_t pause_flag) {
    if (!loaded()) return;
    ram_[kPauseFlag] = pause_flag;
    run(kUpdate);
    if (short_id_ != 0) {   // (as the NES engine: gone some other way)
        bool playing = false;
        for (int c = 0; c < kChannels; c++) playing |= ram_[kSoundId + c] == short_id_;
        if (!playing) short_id_ = 0;
    }
}

void FamicomSound::stop() {
    if (!loaded()) return;
    call_in_sound_bank(kStop);
}

// sub_0x0307F2's twin, with the VRC6's channels: silences without stopping.
void FamicomSound::silence() {
    if (!loaded()) return;
    write(0x4015, 0x0B);
    write(0x4008, 0x30);
    write(0x4000, 0x30);
    write(0x4004, 0x30);
    write(0x400C, 0x30);
    write(0x9000, 0x00);
    write(0xA000, 0x00);
    write(0xB000, 0x00);
    write(0x4015, 0x0F);
}

void FamicomSound::dpcm_bank(uint8_t bank) {
    // E2C0 / E2C4, the twins of the NES's sub_0x03E2E6 / sub_E2DA.
    bank_c000_ = bank & 0x1F;
}

void FamicomSound::cut_after_first_part(uint8_t id) {
    short_id_ = famicom_id(id);
    std::fill(std::begin(short_parts_), std::end(short_parts_), uint8_t(0));
}

void FamicomSound::frame(uint64_t cycles, std::vector<int16_t>& audio) {
    if (!loaded()) return;
    frame_end_ += cycles;
    if (cpu.cycles < frame_end_) cpu.cycles = frame_end_;   // (the engine waits for the next frame)
    catch_up();
    // (As loud as the NES engine over a whole playthrough: walkthrough 3's
    // RMS 0.94 of the NES's, peaks alike; the first stage's music is softer.)
    const size_t n = std::min(audio.size(), pending_.size());
    const int16_t last = pending_.empty() ? 0 : pending_.back();
    for (size_t i = 0; i < audio.size(); i++) {
        int v = audio[i] + (i < n ? pending_[i] : last);
        audio[i] = int16_t(std::clamp(v, -32768, 32767));
    }
    pending_.erase(pending_.begin(), pending_.begin() + long(n));
    if (pending_.size() > 4096) pending_.clear();   // (never: the two make samples alike)
}

// --- Tests ----------------------------------------------------------------------

bool write_famicom_ids(const Rom& rom, FamicomSound& fs, const std::string& path) {
    if (!fs.loaded()) {
        std::fprintf(stderr, "cv3: --famicom-ids needs Akumajou Densetsu's ROM (--famicom-rom)\n");
        return false;
    }
    FILE* out = std::fopen(path.c_str(), "w");
    if (!out) return false;
    constexpr int kFrames = 150;
    for (int id = 1; id <= 0x7C; id++) {   // the NES engine
        auto sim = std::make_unique<Machine>(rom);
        sim->write(0x5100, 2);   // the PRG layout the reset code sets: 16 KB, 8 KB, 8 KB
        sim->write(0x5117, 0xFF);
        sim->log_apu = true;
        game::play_sound(*sim, uint8_t(id));
        for (int t = 0; t < kFrames; t++) {
            std::fprintf(out, "N %02X %d:", id, t);
            for (uint32_t w : sim->apu_log) std::fprintf(out, " %04X=%02X", w >> 8, w & 0xFF);
            std::fprintf(out, "\n");
            sim->apu_log.clear();
            game::update_sound_engine(*sim);
        }
    }
    std::vector<FamicomSound::Write> log;
    for (int id = 1; id <= 0x7E; id++) {   // the Famicom engine
        fs.reset();
        fs.write_log = &log;
        log.clear();
        fs.cpu.a = uint8_t(id);
        fs.run(0xE249);
        for (int t = 0; t < kFrames; t++) {
            std::fprintf(out, "F %02X %d:", id, t);
            for (const auto& w : log) std::fprintf(out, " %04X=%02X", w.addr, w.val);
            std::fprintf(out, "\n");
            log.clear();
            fs.update(0);
        }
        fs.write_log = nullptr;
    }
    // "C": the swap's sound, cut after its first part (a fast swap).
    fs.reset();
    fs.write_log = &log;
    log.clear();
    fs.play(0x46);   // con_sfx_swap_player
    fs.cut_after_first_part(0x46);
    for (int t = 0; t < kFrames; t++) {
        std::fprintf(out, "C 46 %d:", t);
        for (const auto& w : log) std::fprintf(out, " %04X=%02X", w.addr, w.val);
        std::fprintf(out, "\n");
        log.clear();
        fs.update(0);
    }
    fs.write_log = nullptr;
    fs.reset();
    std::fclose(out);
    return true;
}

// --- The machine --------------------------------------------------------------

// Every call starts on an empty stack, as a JSR from the game's NMI would
// (the engine keeps its channels' data low in the stack's page, $0100-$01BF).
void FamicomSound::run(uint16_t addr) {
    cpu.s = 0xFF;
    push(0xFF);   // a return address for the RTS (where it goes is never run)
    push(0xFE);
    const uint8_t s_entry = cpu.s;
    cpu.pc = addr;
    for (long n = 0; n < kRunawayLimit; n++) {
        if (cpu.pc == kEffectHeader && short_id_ != 0 && bank_8000_ == kSoundBank && cpu.x < kChannels &&
            ram_[kSoundId + cpu.x] == short_id_ && ++short_parts_[cpu.x] >= 2) {
            // The effect's second part on this channel: it ends here (update
            // lets the effect go once no channel plays it).
            cpu.pc = kEndChannel;
        }
        const uint8_t op = read(cpu.pc);
        if (!cpu6502_step(*this)) break;
        if ((op == 0x60 || op == 0x40) && int8_t(cpu.s - s_entry) > 0) return;
    }
    std::fprintf(stderr, "famicom sound: the engine stopped at $%04X (bank $%02X); sound off\n", cpu.pc,
                 bank_8000_);
    failed_ = true;
}

void FamicomSound::call_in_sound_bank(uint16_t addr) {
    cpu.a = kSoundBank;
    run(kBankSwitch);
    run(addr);
}

// A write to a channel's registers: the channel's level by who writes them,
// an effect (ids $01-$4F) or the music.
void FamicomSound::set_gain(Apu::Channel c) {
    const uint8_t writer = ram_[kChannel];
    if (writer >= kChannels) return;
    const uint8_t id = ram_[kSoundId + writer];
    apu_.gain[c] = id != 0 && id < 0x50 ? kEffectGain : 1.0f;
}

uint8_t FamicomSound::read(uint16_t addr) {
    if (addr < 0x2000) return ram_[addr & 0x7FF];
    if (addr < 0x4000) return (addr & 7) == 2 ? 0x80 : 0;   // (PPU: in vblank)
    if (addr == 0x4015) {
        catch_up();
        return apu_.read_status();
    }
    if (addr < 0x6000) return 0;
    if (addr < 0x8000) return wram_[addr - 0x6000];
    if (addr < 0xC000) return prg_[(size_t(bank_8000_ & 0x0F) << 14) + (addr - 0x8000)];
    if (addr < 0xE000) return prg_[(size_t(bank_c000_ & 0x1F) << 13) + (addr - 0xC000)];
    return prg_[(size_t(31) << 13) + (addr - 0xE000)];
}

void FamicomSound::write(uint16_t addr, uint8_t val) {
    if (addr < 0x2000) {
        ram_[addr & 0x7FF] = val;
        return;
    }
    if (addr >= 0x4000 && addr <= 0x4017 && addr != 0x4014 && addr != 0x4016) {
        catch_up();
        if (addr < 0x4014) set_gain(Apu::Channel((addr - 0x4000) >> 2));
        apu_.write(addr, val);
        if (write_log) write_log->push_back({cpu.cycles, addr, val});
        return;
    }
    if (addr >= 0x6000 && addr < 0x8000) {
        wram_[addr - 0x6000] = val;
        return;
    }
    // The VRC6's registers (mapper 24: A12-A15 and A0-A1 decoded).
    const uint16_t reg = addr & 0xF003;
    switch (reg) {
    case 0x8000: case 0x8001: case 0x8002: case 0x8003: bank_8000_ = val & 0x0F; return;
    case 0xC000: case 0xC001: case 0xC002: case 0xC003: bank_c000_ = val & 0x1F; return;
    case 0x9000: case 0x9001: case 0x9002: case 0x9003:
    case 0xA000: case 0xA001: case 0xA002:
    case 0xB000: case 0xB001: case 0xB002:
        catch_up();
        if (reg != 0x9003) set_gain(Apu::Channel(Apu::kVrc6Pulse1 + ((reg >> 12) - 9)));
        apu_.write_vrc6(reg, val);
        if (write_log) write_log->push_back({cpu.cycles, reg, val});
        return;
    default: return;   // (CHR banks, mirroring, IRQ: nothing to do with sound)
    }
}
