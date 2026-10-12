#pragma once
// Fixed-bank kernel ($C000-$FFFF in bank_FF.asm), rewritten in C++:
// interrupt handlers, bank switching, sound engine calls, joypads and the
// PPU update buffer.
#include <cstdint>

#include "recomp/rt.h"
#include "runtime/machine.h"

namespace game {

// PRG banks are numbered like the disassembly's files (con_prg_bank + $80..$9E).
constexpr uint8_t kBankSound = 0x98;    // sound engine (bank_98.asm)
constexpr uint8_t kBankSprites = 0x9A;  // sprite engine (bank_9A.asm)
constexpr uint8_t kBankIrq = 0x82;      // scanline IRQ handlers (bank_82.asm)
constexpr uint8_t kBankDpcm1 = 0x87;    // DPCM samples at $C000 (sub_0x03E2E6_prg_bankswitch_dpcm_1)
constexpr uint8_t kBankDpcm2 = 0x9E;    // (sub_E2DA_prg_bankswitch_dpcm_2)

// sub_E2E6_prg_bankswitch: maps `bank` at $8000-$BFFF and remembers it in
// ram_prg_bank (interrupts restore that bank when they finish).
void prg_bankswitch(Machine& m, uint8_t bank);
// sub_E2E0_prg_bankswitch: the same, first saving the current bank in ram_0022_prg_bank.
void prg_bankswitch_saving_previous(Machine& m, uint8_t bank);
// Maps DPCM sample bank kBankDpcm1 or kBankDpcm2 at $C000-$DFFF.
void map_dpcm_bank(Machine& m, uint8_t bank);

// sub_E899_increase_indirect_address: the zero page pair at zp (low
// first) += a.
void add_to_zp_pair(Machine& m, uint8_t zp, uint8_t a);
// sub_0x03E5D1 / sub_0x03E5CF: the scanline IRQ handler to start at the
// next frame, at `scanline` (and ram_0042 the next split's).
void set_irq(Machine& m, uint8_t handler, uint8_t scanline);
void set_irq(Machine& m, uint8_t handler, uint8_t scanline, uint8_t second);
// sub_E182_disable_nmi_and_rendering: the PPU off, for drawing whole screens.
void disable_nmi_and_rendering(Machine& m);
// sub_E5CA_allow_pausing / sub_E5CE_forbid_pausing
void set_pausing(Machine& m, bool allowed);
// sub_E25F_play_sound: starts sound effect or music `id`.
void play_sound(Machine& m, uint8_t id);
// sub_E24E_update_sound_engine_2: runs one tick of the sound engine.
void update_sound_engine(Machine& m);
// sub_E227_disable_sound_engine: the music and sound effects stopped.
void stop_sound(Machine& m);
// sub_0x03E1A9: the APU silenced (bank $98 meanwhile, the caller's bank kept).
void silence_sound(Machine& m);

// sub_E2EC_write_chr_banks: loads the CHR bank registers for the frame.
void write_chr_banks(Machine& m);

// The CHR bank writers (from the ram_chr_bank_* copies, or $7F: blank).
void chr_sprite_banks(Machine& m);            // sub_0x03E34C: $5120-$5123, $5125
void chr_sprite_5122_5123_5125(Machine& m);   // sub_0x03E352
void chr_sprite_5120_5121(Machine& m);        // sub_0x03E362
void chr_5124_to_512B(Machine& m);            // sub_0x03E36D: the background banks
void chr_5126_5129_512A(Machine& m);          // sub_0x03E37D
void chr_sprite_7F_5120_5123(Machine& m);     // sub_0x03E323
void chr_sprite_7F_5120_5121(Machine& m);     // sub_0x03E332
void chr_bg_7F(Machine& m);                   // sub_0x03E33D

// loc_0x03E14F_exit_irq / loc_0x03E14A_disable_and_exit_irq: the end of a
// scanline IRQ handler (the last split of the frame: no more IRQs).
void exit_irq(Machine& m);
void disable_and_exit_irq(Machine& m);
// tbl_0x005F41_irq_handlers (irq_handlers.cpp): handler k's split, ending
// in one of those. False if k is out of the table.
bool run_irq_handler(Machine& m, uint8_t k);

// PPU update buffer at ram_ppu_buffer ($0300), filled by game code during
// the frame and written to VRAM at the start of the next NMI.
void write_byte_to_buffer(Machine& m, uint8_t value);   // sub_ED14
// sub_0x03ED26_write_byte_to_buffer_X: the same at buffer index x.
void write_byte_to_buffer_at(Machine& m, uint8_t x, uint8_t value);
uint8_t close_buffer(Machine& m);                       // loc_ED12: $FF ends the record
// sub_E8B5_set_buffer_mode_01 and the like: a record of `mode` at
// ram_ppu_address. Returns (and leaves in X) the index after its header.
uint8_t open_record(Machine& m, uint8_t mode);
// sub_E8BB: ram_ppu_address as the next address within a record (modes 4, 5).
uint8_t record_address(Machine& m);
// sub_E8DE_store_index_and_close_buffer: the record's bytes end before x.
// Returns (and leaves in X) the index after the closing $FF.
uint8_t close_record(Machine& m, uint8_t x);
// sub_0x03E90C_print_number: BCD n as two digits at ram_ppu_address.
void print_number(Machine& m, uint8_t n);
void write_buffer_to_ppu(Machine& m);                   // sub_ED27
void set_2000(Machine& m);                              // sub_0x03ED76_set_2000: $2000 from ram_for_2000

// The original's ADC and SBC, leaving A and the flags as it does (some
// callers go on with the carry, as for 16-bit sums).
inline uint8_t adc(Machine& m, uint8_t a, uint8_t b, bool carry) {
    unsigned sum = unsigned(a) + b + (carry ? 1 : 0);
    uint8_t r = uint8_t(sum);
    m.cpu.v = (~(a ^ b) & (a ^ sum) & 0x80) != 0;
    m.cpu.c = sum > 0xFF;
    m.cpu.z = r == 0;
    m.cpu.n = (r & 0x80) != 0;
    m.cpu.a = r;
    return r;
}
inline uint8_t sbc(Machine& m, uint8_t a, uint8_t b, bool carry) { return adc(m, a, uint8_t(~b), carry); }

}  // namespace game
