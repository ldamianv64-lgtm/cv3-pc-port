// Fixed-bank kernel, rewritten from bank_FF.asm ($E053-$E37B).
//
// Each routine names the disassembly label it replaces. Entry adapters
// (*_entry) unpack 6502 register arguments for callers that are still
// recompiled code, and leave the registers those callers may rely on.
#include "game/kernel.h"

#include "game/coop.h"
#include "game/hw.h"
#include "game/main_script.h"
#include "game/rewrite.h"
#include "game/sound.h"
#include "game/sprites.h"
#include "names/val.h"

namespace game {

// --- PRG bank switching ------------------------------------------------------

void prg_bankswitch(Machine& m, uint8_t bank) {
    m.ram[ram_prg_bank] = bank;
    m.write(hw::kMmc5Prg8000, bank);
    spend(m, 13);
}

void prg_bankswitch_saving_previous(Machine& m, uint8_t bank) {
    m.ram[ram_0022_prg_bank] = m.ram[ram_prg_bank];
    prg_bankswitch(m, bank);
    spend(m, 13);
}

void add_to_zp_pair(Machine& m, uint8_t zp, uint8_t a) {
    unsigned sum = m.ram[zp] + a;
    m.ram[zp] = uint8_t(sum);
    if (sum > 0xFF) ++m.ram[uint8_t(zp + 1)];
}

void set_irq(Machine& m, uint8_t handler, uint8_t scanline) {
    m.ram[ram_next_irq_handler] = handler;
    m.ram[ram_0041_scanline] = scanline;
    m.ram[ram_for_5204] = 0x80;
}

void set_irq(Machine& m, uint8_t handler, uint8_t scanline, uint8_t second) {
    m.ram[ram_0042_scanline] = second;
    set_irq(m, handler, scanline);
}

void set_pausing(Machine& m, bool allowed) {
    m.ram[ram_pause_ability_flag] = allowed ? 0 : 1;
}

// sub_E2E8_prg_bankswitch: maps a bank without remembering it. The IRQ
// handler uses this for its own bank so the interrupted code's bank can be
// restored.
static void map_bank_unrecorded(Machine& m, uint8_t bank) {
    m.write(hw::kMmc5Prg8000, bank);
    spend(m, 10);
}

// $C000-$DFFF holds either DPCM sample bank $87 or $9E.
void map_dpcm_bank(Machine& m, uint8_t bank) {
    m.write(hw::kMmc5PrgC000, bank);
    if (m.sound_listener) m.sound_listener->dpcm_bank(bank);   // (the Famicom sound's samples too)
    spend(m, 12);
}

// --- Sound engine calls --------------------------------------------------------
//
// The sound engine lives in bank $98. While game code is inside a sound call
// it sets ram_se_prg_bsw_flag, so an NMI arriving in the middle (a lag frame)
// does not run the engine with the wrong bank mapped.

void update_sound_engine(Machine& m) {
    m.ram[ram_se_prg_bsw_flag] = 0xFF;
    prg_bankswitch(m, kBankSound);
    sound::update(m);
    m.ram[ram_se_prg_bsw_flag] = 0;
    spend(m, 30);
}

// sub_E23A_update_sound_engine_1: the lag-frame version. Skips the tick if
// the interrupted code was itself in a sound call, and restores its bank.
static void update_sound_engine_in_lag_frame(Machine& m) {
    if (m.ram[ram_se_prg_bsw_flag] != 0) return;
    uint8_t bank = m.ram[ram_prg_bank];
    prg_bankswitch(m, kBankSound);
    sound::update(m);
    prg_bankswitch(m, bank);
    spend(m, 30);
}

// loc_E271: ends a sound call, mapping the caller's bank again.
static void end_sound_call(Machine& m) {
    m.ram[ram_se_prg_bsw_flag] = 0;
    prg_bankswitch(m, m.ram[ram_0023_prg_bank]);
    spend(m, 11);
}

static void begin_sound_call(Machine& m) {
    m.ram[ram_se_prg_bsw_flag] = 0xFF;
    m.ram[ram_0023_prg_bank] = m.ram[ram_prg_bank];
    prg_bankswitch(m, kBankSound);
    spend(m, 16);
}

void play_sound(Machine& m, uint8_t id) {
    begin_sound_call(m);
    sound::play(m, id);
    end_sound_call(m);
}

void stop_sound(Machine& m) {
    begin_sound_call(m);
    sound::stop(m);
    end_sound_call(m);
}

void silence_sound(Machine& m) {
    prg_bankswitch_saving_previous(m, kBankSound);
    sound::silence(m);
    prg_bankswitch(m, m.ram[ram_0022_prg_bank]);
}

// --- Joypads -------------------------------------------------------------------

namespace {

// sub_E2B1_read_joy_regs: strobes the pads and shifts in 8 bits from each
// ($4016 = pad 1, $4017 = pad 2). A button counts if either the standard
// controller (bit 0) or a Famicom expansion pad (bit 1) has it pressed.
// The first bit read (A) ends up in bit 7.
void read_pads(Machine& m, uint8_t pads[2]) {
    m.write(hw::kJoy1, 1);
    m.write(hw::kJoy1, 0);
    pads[0] = pads[1] = 0;
    for (int bit = 0; bit < 8; bit++) {
        uint8_t v1 = m.read(hw::kJoy1);
        pads[0] = uint8_t(pads[0] << 1 | ((v1 | v1 >> 1) & 1));
        uint8_t v2 = m.read(hw::kJoy2);
        pads[1] = uint8_t(pads[1] << 1 | ((v2 | v2 >> 1) & 1));
    }
    spend(m, 8 * 34 + 22);
}

// sub_E296: new presses are buttons held now but not in the previous frame.
void update_buttons(Machine& m, int pad, uint8_t held) {
    uint8_t pressed = uint8_t((held ^ m.ram[ram_copy_btn_hold + pad]) & held);
    m.ram[ram_btn_press + pad] = pressed;
    m.ram[ram_copy_btn_press + pad] = pressed;
    m.ram[ram_btn_hold + pad] = held;
    m.ram[ram_copy_btn_hold + pad] = held;
    spend(m, 30);
}

}  // namespace

// sub_E27A_read_joysticks: reads both pads twice and only accepts readings
// that agree (DPCM playback can corrupt a read on this hardware).
static void sub_E27A_read_joysticks(Machine& m) {
    uint8_t first[2], second[2];
    read_pads(m, first);
    read_pads(m, second);
    if (first[0] == second[0] && first[1] == second[1]) {
        update_buttons(m, 0, first[0]);
        update_buttons(m, 1, first[1]);
    } else {
        // bra_E2A6: drop this frame's presses.
        m.ram[ram_btn_press] = m.ram[ram_copy_btn_press] = 0;
        m.ram[ram_btn_press + 1] = m.ram[ram_copy_btn_press + 1] = 0;
    }
}

// --- PPU setup -------------------------------------------------------------------

static void set_nametable_and_scroll(Machine& m) {   // sub_E147
    m.read(hw::kPpuStatus);
    m.write(hw::kPpuAddr, 0x20);
    m.write(hw::kPpuAddr, 0x00);
    m.read(hw::kPpuStatus);
    m.write(hw::kPpuScroll, m.ram[ram_scroll_X]);
    m.write(hw::kPpuScroll, m.ram[ram_scroll_Y]);
    m.write(hw::kPpuCtrl, m.ram[ram_for_2000]);
    spend(m, 40);
}

void disable_nmi_and_rendering(Machine& m) {   // sub_E182
    m.write(hw::kPpuCtrl, m.ram[ram_for_2000] & 0x7F);
    m.write(hw::kPpuAddr, 0);
    m.write(hw::kPpuAddr, 0);
    m.write(hw::kPpuMask, m.ram[ram_for_2001] & 0xE7);
    spend(m, 32);
}

// sub_E103_prepare_irq: arms the MMC5 scanline IRQ for this frame's first
// split and selects the handler chain (ram_irq_handler indexes
// tbl_0x005F41_irq_handlers in bank $82).
static void prepare_irq(Machine& m) {
    m.read(hw::kMmc5IrqStatus);   // acknowledge
    m.write(hw::kMmc5IrqStatus, m.ram[ram_for_5204]);
    m.write(hw::kMmc5IrqScanline, m.ram[ram_0041_scanline]);
    m.ram[ram_irq_handler] = m.ram[ram_next_irq_handler];
    m.ram[ram_0089_scanline] = m.ram[ram_0042_scanline];
    m.cpu.i = false;
    spend(m, 30);
}

// --- CHR banks -----------------------------------------------------------------
//
// $5120-$5127 are the sprite pattern banks, $5128-$512B the background
// banks. ram_chr_bank_* hold the values for the current area; some screens
// use fixed banks instead (the $41/$42/$7F constants below).

void chr_sprite_5120_5121(Machine& m) {   // loc_E352
    m.write(0x5120, m.ram[ram_chr_bank_5120]);
    m.write(0x5121, m.ram[ram_chr_bank_5121]);
    spend(m, 18);
}

void chr_sprite_5122_5123_5125(Machine& m) {   // sub_E342
    m.write(0x5122, m.ram[ram_chr_bank_5122]);
    m.write(0x5123, m.ram[ram_chr_bank_5123]);
    m.write(0x5125, m.ram[ram_chr_bank_5125_____]);
    spend(m, 24);
}

void chr_sprite_banks(Machine& m) {   // sub_E33C: $5120-$5123, $5125
    chr_sprite_5122_5123_5125(m);
    chr_sprite_5120_5121(m);
}

void chr_5126_5129_512A(Machine& m) {   // sub_0x03E37D
    m.write(0x5129, m.ram[ram_chr_bank______5129]);
    m.write(0x5126, m.ram[ram_chr_bank_5126_512A]);
    m.write(0x512A, m.ram[ram_chr_bank_5126_512A]);
    spend(m, 22);
}

void chr_5124_to_512B(Machine& m) {   // loc_E35D
    uint8_t a = m.ram[ram_chr_bank_5124_5128];
    m.write(0x5124, a);
    m.write(0x5128, a);
    uint8_t b = m.ram[ram_chr_bank_5127_512B];
    m.write(0x5127, b);
    m.write(0x512B, b);
    chr_5126_5129_512A(m);
}

static void chr_fixed_41_42(Machine& m) {   // loc_E305: fixed background banks $41/$42
    m.write(0x5129, 0x41);
    m.write(0x5126, 0x42);
    m.write(0x512A, 0x42);
    spend(m, 22);
}

static void chr_sprite_7F_5122_5123(Machine& m) {   // sub_E319
    m.write(0x5122, 0x7F);
    m.write(0x5123, 0x7F);
    spend(m, 16);
}

void chr_sprite_7F_5120_5121(Machine& m) {   // loc_E322
    m.write(0x5120, 0x7F);
    m.write(0x5121, 0x7F);
    spend(m, 18);
}

void chr_sprite_7F_5120_5123(Machine& m) {   // sub_0x03E323
    chr_sprite_7F_5122_5123(m);
    chr_sprite_7F_5120_5121(m);
}

void chr_bg_7F(Machine& m) {   // sub_0x03E33D: all background banks $7F
    for (uint16_t r = 0x5128; r <= 0x512B; r++) m.write(r, 0x7F);
    spend(m, 24);
}

// ram_0072_chr_banks_config selects how the frame's CHR banks are set.
void write_chr_banks(Machine& m) {
    switch (m.ram[ram_0072_chr_banks_config]) {
    case 0:   // area banks for sprites and background
        chr_sprite_banks(m);
        chr_5124_to_512B(m);
        break;
    case 1:   // fixed background banks only
        chr_fixed_41_42(m);
        break;
    case 2:   // blank sprite banks, fixed background
        chr_sprite_7F_5122_5123(m);
        chr_fixed_41_42(m);
        break;
    default:   // area sprite banks, fixed background
        chr_sprite_banks(m);
        chr_fixed_41_42(m);
        break;
    }
}

// --- Interrupts ------------------------------------------------------------------
//
// The handlers push A, X and Y on the 6502 stack like the original, and
// the scanline IRQ handlers (irq_handlers.cpp) leave through
// loc_0x03E14F_exit_irq, which pops them again.

namespace {

void push_registers(Machine& m) {
    m.push(m.cpu.a);
    m.push(m.cpu.x);
    m.push(m.cpu.y);
}

}  // namespace

// loc_E0B8_exit_interrupt
static void exit_interrupt(Machine& m) {
    m.cpu.y = m.pop();
    m.cpu.x = m.pop();
    m.cpu.a = m.pop();
    rc::rti(m);
    spend(m, 20);
}

// loc_0x03E14F_exit_irq: back to the interrupted code's PRG bank.
void exit_irq(Machine& m) {
    prg_bankswitch(m, m.ram[ram_prg_bank]);
    exit_interrupt(m);
}

// loc_0x03E14A_disable_and_exit_irq: last split of the frame.
void disable_and_exit_irq(Machine& m) {
    m.write(hw::kMmc5IrqStatus, 0);
    exit_irq(m);
}

// vec_E11A_IRQ: MMC5 scanline IRQ. Runs the handler selected by
// ram_irq_handler from tbl_0x005F41_irq_handlers (bank $82); each handler
// sets up its screen split and leaves through exit_irq. Bit 7 set means no
// more splits this frame.
static void irq(Machine& m) {
    push_registers(m);
    m.read(hw::kMmc5IrqStatus);   // acknowledge
    map_bank_unrecorded(m, kBankIrq);
    uint8_t handler = m.ram[ram_irq_handler];
    if (handler & 0x80) {
        disable_and_exit_irq(m);
        return;
    }
    uint8_t index = uint8_t(handler << 1);
    uint16_t entry = lbl::tbl_0x005F41_irq_handlers + index;
    uint8_t lo = m.read(entry), hi = m.read(entry + 1);
    m.ram[ram_0044_t001_irq_handler_jmp] = lo;
    m.ram[ram_0044_t001_irq_handler_jmp + 1] = hi;
    spend(m, 40);
    if (!run_irq_handler(m, handler)) no_handler("irq", uint16_t(lo | hi << 8));
}
REWRITE_RAW(0x1F, 0xE11A, irq);

namespace {

// Shared by both NMI paths: what has to happen every vblank.
void vblank_common(Machine& m) {
    prepare_irq(m);
    set_nametable_and_scroll(m);
    write_chr_banks(m);
    // ram_0075: a value with bit 7 set is moved to the low nibble once.
    uint8_t v = m.ram[ram_0075];
    if (v & 0x80) m.ram[ram_0075] = uint8_t(v >> 4);
    // The IRQ handlers scroll from this copy, taken before the logic moves the camera.
    m.ram[ram_copy_cam_pos_lo] = m.ram[ram_cam_pos_lo];
    m.ram[ram_copy_cam_pos_hi] = m.ram[ram_cam_pos_hi];
    spend(m, 30);
}

}  // namespace

// vec_E053_NMI: everything the game does happens here, once per frame.
// If the previous frame's logic is still running (ram_001B_nmi_flag set),
// only the per-vblank housekeeping and the sound engine run ("lag").
static void nmi(Machine& m) {
    push_registers(m);
    m.read(hw::kPpuStatus);
    m.write(hw::kMmc5NametableMapping, m.ram[ram_for_5105]);

    if (m.ram[ram_001B_nmi_flag] != 0) {
        vblank_common(m);
        update_sound_engine_in_lag_frame(m);
        exit_interrupt(m);
        return;
    }

    m.ram[ram_001B_nmi_flag]++;
    m.write(hw::kOamAddr, 0);
    m.write(hw::kOamDma, ram_oam >> 8);
    disable_nmi_and_rendering(m);
    write_buffer_to_ppu(m);

    // Rendering stays off while ram_disable_rendering_timer counts down.
    uint8_t mask = m.ram[ram_for_2001];
    if (m.ram[ram_disable_rendering_timer] != 0 && --m.ram[ram_disable_rendering_timer] != 0)
        mask &= 0xE7;
    m.write(hw::kPpuMask, mask);

    vblank_common(m);
    update_sound_engine(m);
    sub_E27A_read_joysticks(m);
    main_script_handler(m);
    prg_bankswitch(m, kBankSprites);
    if (m.tweaks.coop) coop::draw(m);   // (player 2 on pad 2)
    else sprites::draw(m);
    write_byte_to_buffer(m, 0);   // end of this frame's PPU updates
    m.ram[ram_001B_nmi_flag] = 0;
    spend(m, 60);
    exit_interrupt(m);
}
REWRITE_RAW(0x1F, 0xE053, nmi);

}  // namespace game
