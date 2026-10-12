#include "runtime/mmc5.h"

#include <cstring>

#include "runtime/rom.h"

Mmc5::Mmc5(const Rom& rom) : rom_(rom) { reset(); }

void Mmc5::copy_state_from(const Mmc5& o) {
    std::memcpy(ciram, o.ciram, sizeof(ciram));
    std::memcpy(exram, o.exram, sizeof(exram));
    prg_mode_ = o.prg_mode_;
    chr_mode_ = o.chr_mode_;
    exram_mode_ = o.exram_mode_;
    nt_map_ = o.nt_map_;
    fill_tile_ = o.fill_tile_;
    fill_attr_ = o.fill_attr_;
    std::memcpy(prg_regs_, o.prg_regs_, sizeof(prg_regs_));
    std::memcpy(chr_a_, o.chr_a_, sizeof(chr_a_));
    std::memcpy(chr_b_, o.chr_b_, sizeof(chr_b_));
    chr_upper_ = o.chr_upper_;
    last_chr_b_ = o.last_chr_b_;
    sprites_8x16_ = o.sprites_8x16_;
    irq_target_ = o.irq_target_;
    irq_enabled_ = o.irq_enabled_;
    irq_pending_ = o.irq_pending_;
    in_frame_ = o.in_frame_;
    scanline_counter_ = o.scanline_counter_;
    mul_a_ = o.mul_a_;
    mul_b_ = o.mul_b_;
}

void Mmc5::reset() {
    std::memset(ciram, 0, sizeof(ciram));
    std::memset(exram, 0, sizeof(exram));
    prg_mode_ = 3;
    chr_mode_ = 0;
    exram_mode_ = 0;
    nt_map_ = 0;
    fill_tile_ = fill_attr_ = 0;
    for (auto& r : prg_regs_) r = 0xFF;   // $5117 = $FF at power-on maps the last bank
    std::memset(chr_a_, 0, sizeof(chr_a_));
    std::memset(chr_b_, 0, sizeof(chr_b_));
    chr_upper_ = 0;
    last_chr_b_ = false;
    sprites_8x16_ = false;
    irq_target_ = 0;
    irq_enabled_ = irq_pending_ = in_frame_ = false;
    scanline_counter_ = 0;
    mul_a_ = mul_b_ = 0xFF;
}

unsigned Mmc5::prg_bank(uint16_t addr) const {
    unsigned slot = (addr - 0x8000) >> 13;   // 0..3 for $8000/$A000/$C000/$E000
    unsigned bank;
    switch (prg_mode_) {
    case 0: bank = (prg_regs_[4] & 0x7C) | slot; break;
    case 1: bank = slot < 2 ? (prg_regs_[2] & 0x7E) | slot : (prg_regs_[4] & 0x7E) | (slot & 1); break;
    case 2:
        if (slot < 2) bank = (prg_regs_[2] & 0x7E) | slot;
        else bank = slot == 2 ? prg_regs_[3] : prg_regs_[4];
        break;
    default: bank = prg_regs_[1 + slot]; break;
    }
    return (bank & 0x7F) % (rom_.prg.size() / 0x2000);
}

uint8_t Mmc5::prg_read(uint16_t addr) const {
    return rom_.prg[prg_bank(addr) * 0x2000 + (addr & 0x1FFF)];
}

uint8_t Mmc5::reg_read(uint16_t addr) {
    if (addr == 0x5204) {
        uint8_t v = (irq_pending_ ? 0x80 : 0) | (in_frame_ ? 0x40 : 0);
        irq_pending_ = false;
        return v;
    }
    if (addr == 0x5205) return uint8_t(mul_a_ * mul_b_);
    if (addr == 0x5206) return uint8_t((mul_a_ * mul_b_) >> 8);
    if (addr >= 0x5C00) return exram_mode_ >= 2 ? exram[addr - 0x5C00] : 0;
    return addr >> 8;   // open bus
}

void Mmc5::reg_write(uint16_t addr, uint8_t val) {
    if (addr >= 0x5C00) {
        // Mode 0/1 only accepts writes while rendering; the frame model keeps
        // in_frame set during game logic (see set_in_frame), as on hardware.
        if (exram_mode_ == 3) return;
        if (exram_mode_ < 2 && !in_frame_) val = 0;
        exram[addr - 0x5C00] = val;
        return;
    }
    switch (addr) {
    case 0x5100: prg_mode_ = val & 3; return;
    case 0x5101: chr_mode_ = val & 3; return;
    case 0x5104: exram_mode_ = val & 3; return;
    case 0x5105: nt_map_ = val; return;
    case 0x5106: fill_tile_ = val; return;
    case 0x5107: fill_attr_ = (val & 3) * 0x55; return;
    case 0x5113: case 0x5114: case 0x5115: case 0x5116: case 0x5117:
        prg_regs_[addr - 0x5113] = val;
        return;
    case 0x5130: chr_upper_ = val & 3; return;
    case 0x5203: irq_target_ = val; return;
    case 0x5204: irq_enabled_ = (val & 0x80) != 0; return;
    case 0x5205: mul_a_ = val; return;
    case 0x5206: mul_b_ = val; return;
    }
    if (addr >= 0x5120 && addr <= 0x5127) {
        chr_a_[addr - 0x5120] = val | (chr_upper_ << 8);
        last_chr_b_ = false;
    } else if (addr >= 0x5128 && addr <= 0x512B) {
        chr_b_[addr - 0x5128] = val | (chr_upper_ << 8);
        last_chr_b_ = true;
    }
    // $5000-$5015 (expansion audio), $5102/$5103 (PRG-RAM protect) and
    // $5200-$5202 (vertical split) are unused by the game.
}

uint32_t Mmc5::chr_offset(uint16_t addr, bool use_b, const uint16_t* a) const {
    addr &= 0x1FFF;
    uint32_t bank, size;
    switch (chr_mode_) {
    case 0: size = 0x2000; bank = use_b ? chr_b_[3] : a[7]; break;
    case 1: size = 0x1000; bank = use_b ? chr_b_[3] : a[(addr >> 12) * 4 + 3]; break;
    case 2: size = 0x0800;
        bank = use_b ? chr_b_[((addr >> 11) & 1) * 2 + 1] : a[(addr >> 11) * 2 + 1];
        break;
    default: size = 0x0400; bank = use_b ? chr_b_[(addr >> 10) & 3] : a[addr >> 10]; break;
    }
    return (bank * size + (addr & (size - 1))) % rom_.chr.size();
}

uint8_t Mmc5::chr_read(uint16_t addr, Fetch kind) const {
    bool use_b;
    if (sprites_8x16_ && kind != Fetch::Cpu) use_b = kind == Fetch::Background;
    else use_b = last_chr_b_;
    return rom_.chr[chr_offset(addr, use_b, chr_a_)];
}

uint8_t Mmc5::chr_read_sprite(uint16_t addr, const uint16_t (&banks)[8]) const {
    return rom_.chr[chr_offset(addr, sprites_8x16_ ? false : last_chr_b_, banks)];
}

uint8_t Mmc5::nt_read(uint16_t addr) const {
    unsigned quadrant = (addr >> 10) & 3, off = addr & 0x3FF;
    switch ((nt_map_ >> (quadrant * 2)) & 3) {
    case 0: return ciram[off];
    case 1: return ciram[0x400 + off];
    case 2: return exram_mode_ < 2 ? exram[off] : 0;
    default: return off < 0x3C0 ? fill_tile_ : fill_attr_;
    }
}

void Mmc5::nt_write(uint16_t addr, uint8_t val) {
    unsigned quadrant = (addr >> 10) & 3, off = addr & 0x3FF;
    switch ((nt_map_ >> (quadrant * 2)) & 3) {
    case 0: ciram[off] = val; break;
    case 1: ciram[0x400 + off] = val; break;
    case 2: if (exram_mode_ < 2) exram[off] = val; break;
    default: break;
    }
}

bool Mmc5::scanline(int line) {
    if (line == 0) {
        in_frame_ = true;
        scanline_counter_ = 0;
        irq_pending_ = false;
    } else {
        ++scanline_counter_;
        if (scanline_counter_ == irq_target_ && irq_target_ != 0) irq_pending_ = true;
    }
    return irq_asserted();
}
