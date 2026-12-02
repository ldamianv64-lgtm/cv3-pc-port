#include "runtime/machine.h"

#include <cstring>

#include "runtime/rom.h"

Machine::Machine(const Rom& rom)
    : mapper(rom), ppu(mapper), apu([this](uint16_t a) { return read(a); }) {
    reset();
}

void Machine::copy_state_from(const Machine& o) {
    cpu = o.cpu;
    std::memcpy(ram, o.ram, sizeof(ram));
    mapper.copy_state_from(o.mapper);
    ppu.copy_state_from(o.ppu);
    apu.copy_state_from(o.apu);
    input = o.input;
    audio = o.audio;
    next_vblank = o.next_vblank;
    frame_count = o.frame_count;
    irq_written = o.irq_written;
    log_apu = o.log_apu;
    apu_log = o.apu_log;
    oam_owners_buffer = o.oam_owners_buffer;
    oam_owners_shown = o.oam_owners_shown;
    std::memcpy(wide_columns, o.wide_columns, sizeof(wide_columns));
    wide_way = o.wide_way;
    std::memcpy(obj_kind, o.obj_kind, sizeof(obj_kind));
    std::memcpy(obj_kind_id, o.obj_kind_id, sizeof(obj_kind_id));
    random_state = o.random_state;
    random_seed = o.random_seed;
    boss_room_id = o.boss_room_id;
    boss_room_y = o.boss_room_y;
    boss_swapped = o.boss_swapped;
    std::memcpy(boss_away, o.boss_away, sizeof(boss_away));
    boss_entrance = o.boss_entrance;
    short_effect = o.short_effect;
    short_effect_parts = o.short_effect_parts;
    stairs_let_go = o.stairs_let_go;
    stairs_in_air = o.stairs_in_air;
    stairs_air_x = o.stairs_air_x;
    stairs_jumped_off = o.stairs_jumped_off;
    std::memcpy(obj_spawned_id, o.obj_spawned_id, sizeof(obj_spawned_id));
    std::memcpy(ally_at, o.ally_at, sizeof(ally_at));
    std::memcpy(obj_art, o.obj_art, sizeof(obj_art));
    std::memcpy(obj_art_frame, o.obj_art_frame, sizeof(obj_art_frame));
    coop = o.coop;
}

void Machine::reset() {
    cpu = Cpu();
    std::memset(ram, 0, sizeof(ram));
    mapper.reset();
    ppu.reset();
    apu.reset();
    audio.clear();
    next_vblank = 0;
    frame_count = 0;
    input = Input();
    std::memset(wide_columns, 0xFF, sizeof(wide_columns));
    wide_way = 1;
    std::memset(obj_kind, 0xFF, sizeof(obj_kind));
    std::memset(obj_kind_id, 0, sizeof(obj_kind_id));
    coop = CoopState();
}

uint8_t Machine::read(uint16_t addr) {
    if (addr < 0x2000) {
        if (probe) {
            probe->pc = cpu.pc;
            probe->bank = uint8_t(mapper.prg_bank(cpu.pc));
            probe->read(addr & 0x7FF);
        }
        return ram[addr & 0x7FF];
    }
    if (addr < 0x4000) return ppu.reg_read(addr);
    if (addr == 0x4015) {
        apu.advance_to(cpu.cycles, audio);
        return apu.read_status();
    }
    if (addr == 0x4016) return input.read(0) | 0x40;
    if (addr == 0x4017) return input.read(1) | 0x40;
    if (addr >= 0x8000) return mapper.prg_read(addr);
    if (addr >= 0x5000 && addr < 0x6000) return mapper.reg_read(addr);
    return addr >> 8;   // open bus
}

void Machine::write(uint16_t addr, uint8_t val) {
    if (addr < 0x2000) {
        if (probe) probe->write(addr & 0x7FF);
        ram[addr & 0x7FF] = val;
    } else if (addr < 0x4000) {
        ppu.reg_write(addr, val);
    } else if (addr == 0x4014) {
        uint8_t page[256];
        for (int i = 0; i < 256; i++) page[i] = read(uint16_t(val << 8 | i));
        ppu.oam_dma(page);
        oam_owners_shown = oam_owners_buffer;
        bool engines = true;   // the OAM as the sprite engine left it
        for (int s = 0; s < 64; s++)
            if (std::memcmp(page + s * 4, oam_owners_buffer.oam + s * 4, 4) != 0) {
                oam_owners_shown.owner[s] = OamOwners::kNone;
                oam_owners_shown.art[s] = nullptr;
                engines = false;
            }
        if (!engines) oam_owners_shown.overhang_count = 0;
        for (int s = 0; s < 64; s++) ppu.sprite_art[s] = oam_owners_shown.art[s];
        cpu.cycles += 513;
    } else if (addr == 0x4016) {
        input.write_strobe(val);
    } else if (addr < 0x4018) {
        if (log_apu) apu_log.push_back(uint32_t(addr) << 8 | val);
        apu.advance_to(cpu.cycles, audio);
        apu.write(addr, val);
    } else if (addr >= 0x5000 && addr < 0x6000) {
        mapper.reg_write(addr, val);
    }
}
