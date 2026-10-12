#pragma once
#include <cstdint>

struct Rom;

// MMC5 (ExROM) as used by Castlevania III: PRG/CHR banking, nametable
// mapping with ExRAM and fill mode, scanline IRQ and the 8x8 multiplier.
// No PRG-RAM and no expansion audio (the game never enables either).
class Mmc5 {
public:
    enum class Fetch { Background, Sprite, Cpu };

    explicit Mmc5(const Rom& rom);
    void reset();
    // Copies the whole state (not the ROM) from `o`, for save states / run-ahead.
    void copy_state_from(const Mmc5& o);

    uint8_t prg_read(uint16_t addr) const;
    // 8KB PRG bank currently mapped at `addr` ($8000-$FFFF).
    unsigned prg_bank(uint16_t addr) const;
    uint8_t reg_read(uint16_t addr);   // $5000-$5FFF
    void reg_write(uint16_t addr, uint8_t val);

    uint8_t chr_read(uint16_t addr, Fetch kind) const;
    // A sprite fetch with these banks in place of $5120-$5127.
    uint8_t chr_read_sprite(uint16_t addr, const uint16_t (&banks)[8]) const;
    uint8_t nt_read(uint16_t addr) const;   // $2000-$2FFF
    void nt_write(uint16_t addr, uint8_t val);

    // PPU register snooping (the real chip watches $2000/$2001 writes).
    void snoop_ppu_ctrl(uint8_t ctrl) { sprites_8x16_ = (ctrl & 0x20) != 0; }

    // Scanline detection, called by the frame driver before each visible line
    // while rendering is enabled. Returns true when the IRQ line is asserted.
    bool scanline(int line);
    void end_frame() { in_frame_ = false; }
    bool irq_asserted() const { return irq_pending_ && irq_enabled_; }

    // Frame model: game logic runs to completion inside NMI, which on
    // hardware happens while the PPU is rendering. sub_8D60_wait_for_irq
    // polls $5204 bit 6 for that, so it must read as "in frame" here.
    void set_in_frame(bool v) { in_frame_ = v; }

    // Current $8000 bank register, for diagnostics and the recompiler.
    uint8_t prg_reg(int i) const { return prg_regs_[i]; }
    const Rom& rom() const { return rom_; }
    uint16_t chr_a(int i) const { return chr_a_[i]; }   // $5120-$5127

    uint8_t ciram[0x800];
    uint8_t exram[0x400];

private:
    const Rom& rom_;
    uint8_t prg_mode_ = 3, chr_mode_ = 0, exram_mode_ = 0;
    uint8_t nt_map_ = 0, fill_tile_ = 0, fill_attr_ = 0;
    uint8_t prg_regs_[5] = {};   // $5113-$5117
    uint16_t chr_a_[8] = {};     // $5120-$5127 (sprites in 8x16 mode)
    uint16_t chr_b_[4] = {};     // $5128-$512B (background in 8x16 mode)
    uint8_t chr_upper_ = 0;      // $5130
    bool last_chr_b_ = false;    // which set was written last
    bool sprites_8x16_ = false;
    uint8_t irq_target_ = 0;
    bool irq_enabled_ = false, irq_pending_ = false, in_frame_ = false;
    uint8_t scanline_counter_ = 0;
    uint8_t mul_a_ = 0xFF, mul_b_ = 0xFF;

    uint32_t chr_offset(uint16_t addr, bool use_b, const uint16_t* a) const;   // a: $5120-$5127
};
