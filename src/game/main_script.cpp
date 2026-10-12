// The top-level game state machine, rewritten from bank_FF.asm ($E37B-$E5A0).
//
// ram_main_script selects what the game is doing (con_0018_* in
// bank_val.inc); each state steps through its own ram_0019_subscript. The
// NMI runs the current state once per frame.
//
//   00 title screen         05 death            0A name / password entry
//   02 enter-your-name init 06 game over        0B password
//   03 game start           07 debug menu       0C, 0D ending and credits
//   04 gameplay             08 path choice      0E continue
//                           09 prayer           0F sound test
//
// Gameplay has its own state machine (gameplay.cpp); the states that live
// in other banks run with their bank mapped (their files: bank80.h,
// title_screens.h, credits.h, small_banks.h).
#include "game/main_script.h"
#include "game/randomizer.h"

#include <stdexcept>

#include "game/bank80.h"
#include "game/credits.h"
#include "game/fixed_bank.h"
#include "game/gameplay.h"
#include "game/kernel.h"
#include "game/player.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "game/title_screens.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& subscript(Machine& m) { return m.ram[ram_0019_subscript]; }

// sub_E55B_swap_option_via_Select: Select toggles ram_006B_subscript between
// the two menu options (with a whip sound).
void swap_option_via_select(Machine& m) {
    if (!(m.ram[ram_copy_btn_press] & con_btn_Select)) return;
    play_sound(m, con_dmc_whip);
    m.ram[ram_006B_subscript] ^= 1;
}

// sub_E819 and sub_E68F: far calls into banks $80 and $88.
void prepare_continue(Machine& m) { far_call(m, 0x80, clear_for_continue); }
void prepare_player_spawn(Machine& m) { far_call(m, 0x88, part_timer_and_spawn); }

// loc_E4A8: (re)enter gameplay at its first script.
void start_gameplay(Machine& m) {
    m.ram[ram_002A_script] = con_002A_00;
    m.ram[ram_main_script] = con_0018_gameplay;
}

// sub_E2E0_prg_bankswitch then a JMP: the states living in other banks.
template <uint8_t Bank, void (*State)(Machine&)>
void in_bank(Machine& m) {
    prg_bankswitch(m, Bank);
    State(m);
}

// --- States ----------------------------------------------------------------------

// ofs_000_E3A2_00_title_screen: the opening, then the title menu (OPENING /
// PASSWORD). Start begins the game after the selected option blinks.
void title_screen(Machine& m) {
    switch (subscript(m)) {
    case 0:
        m.ram[ram_001E_useless_00] = 0;
        clear_memory(m, 0x26);
        m.ram[ram_07EC] = 0;
        subscript(m)++;
        return;
    case 1:   // the opening cutscene; Start or Select skips it
        prg_bankswitch(m, 0x82);
        title_intro(m);
        if (m.ram[ram_copy_btn_press] & con_btns_SS) subscript(m)++;
        return;
    case 2:
        clear_memory(m, 0x26);
        m.ram[ram_chr_bank_5120] = con__chr_bank + 0x00;
        m.ram[ram_chr_bank_5121] = con__chr_bank + 0x01;
        m.ram[ram_chr_bank_5124_5128] = con__chr_bank + 0x41;
        m.ram[ram_chr_bank______5129] = con__chr_bank + 0x70;
        m.ram[ram_chr_bank_5126_512A] = con__chr_bank + 0x71;
        m.ram[ram_chr_bank_5127_512B] = con__chr_bank + 0x72;
        subscript(m)++;
        m.ram[ram_for_5105] = 0x44;   // loc_F75F: vertical nametable mapping
        return;
    case 3:
        draw_title_screen(m);
        set_screen_timer(m, 0x100);
        subscript(m)++;
        return;
    case 4:
        if (!decrease_screen_timer(m)) {   // idle: back to the opening
            prepare_script(m, con_0018_title_screen);
            return;
        }
        prg_bankswitch(m, 0x80);
        title_cursor(m);
        swap_option_via_select(m);
        if (!(m.ram[ram_copy_btn_press] & con_btn_Start)) return;
        if (m.ram[ram_btn_hold] & con_btns_AB) {   // Start with A or B held
            prepare_script(m, con_0018_0F);
            return;
        }
        m.ram[ram_screen_timer_lo] = 0x80;
        subscript(m)++;
        return;
    default: {   // the chosen option blinks for 128 frames
        uint8_t option = m.ram[ram_006B_subscript];
        uint8_t text = m.read(uint16_t(lbl::tbl_E440_word + option));
        if (m.ram[ram_screen_timer_lo] & 0x08) text |= 0x80;   // hidden
        write_ppu_data(m, text);
        if (--m.ram[ram_screen_timer_lo] != 0) return;
        prepare_script(m, con_0018_enter_your_name);
        return;
    }
    }
}

// ofs_000_E442_02_enter_your_name___init. Keeps the menu option.
void enter_your_name_init(Machine& m) {
    uint8_t option = m.ram[ram_006B_subscript];
    clear_memory(m, 0x26);
    m.ram[ram_001E_useless_00] = 0;
    m.ram[ram_006B_subscript] = option;
    prepare_script(m, con_0018_name_password);
}

// ofs_000_E454_03: a new game.
void new_game(Machine& m) {
    m.ram[ram_002A_script] = con_002A_00;
    clear_memory(m, 0x50);
    prg_bankswitch(m, 0x80);   // sub_E782
    new_game_state(m);
    randomizer::new_game(m);   // (enhancement) a random starting character
    prepare_player_spawn(m);
    prepare_next_script(m);   // -> gameplay
}

// ofs_000_E464_05_death: restart the block, or game over without lives.
// (enhancement) The modern difficulty (Machine::tweaks.modern_difficulty):
// lives are never spent, so a death always restarts at the checkpoint.
void death(Machine& m) {
    m.ram[ram_disable_rendering_timer] = 2;
    switch (subscript(m)) {
    case 0:
        subscript(m)++;
        return;
    case 1:
        prepare_continue(m);
        // Dying in the Final Clock Tower's block 02 restarts in block 01.
        if (m.ram[ram_blk_id_hi] == 0x0E && m.ram[ram_blk_id_lo] == 0x02) m.ram[ram_blk_id_lo] = 0x01;
        prepare_player_spawn(m);
        clear_nametables(m);
        if (m.tweaks.modern_difficulty) {   // (enhancement) no life spent, no game over
            subscript(m)++;
            return;
        }
        if (m.ram[ram_lives] == 0) {
            prepare_script(m, con_0018_game_over);
            return;
        }
        prg_bankswitch(m, 0x9C);
        decrease_lives(m);
        subscript(m)++;
        return;
    case 2:
        m.ram[ram_screen_timer_lo] = 1;
        subscript(m)++;
        return;
    default:
        if (--m.ram[ram_screen_timer_lo] != 0) return;
        start_gameplay(m);
        return;
    }
}

// loc_E50A / ofs_000_E50A_0E: continue after a game over.
void continue_game(Machine& m) {
    prepare_continue(m);
    prg_bankswitch(m, 0x80);
    new_game_at_checkpoint(m);
    prepare_player_spawn(m);
    start_gameplay(m);
}

// ofs_000_E4B6_06_game_over: CONTINUE / PASSWORD.
void game_over(Machine& m) {
    if (subscript(m) == 0) {
        play_sound(m, con_music_game_over);
        prg_bankswitch(m, 0x80);
        set_checkpoint(m);
        m.ram[ram_chr_bank_5120] = con__chr_bank + 0x00;
        m.ram[ram_chr_bank_5121] = con__chr_bank + 0x01;
        m.ram[ram_chr_bank_5124_5128] = con__chr_bank + 0x40;
        m.ram[ram_chr_bank______5129] = con__chr_bank + 0x41;
        m.ram[ram_chr_bank_5127_512B] = con__chr_bank + 0x43;
        write_ppu_data(m, con_98E4_game_over);
        write_ppu_data(m, con_98E4_continue);
        write_ppu_data(m, con_98E4_28_password);
        m.ram[ram_006B_subscript] = 0;
        subscript(m)++;
        return;
    }
    prg_bankswitch(m, 0x80);
    game_over_cursor(m);
    swap_option_via_select(m);
    if (!(m.ram[ram_copy_btn_press] & con_btn_Start)) return;
    if (m.ram[ram_006B_subscript] != 0) {   // PASSWORD
        prepare_script(m, con_0018_0B);
        return;
    }
    continue_game(m);
}

void unused_state(Machine&) {}   // ofs_000_E421_01_RTS

}  // namespace

// --- Shared helpers ------------------------------------------------------------------

void prepare_script(Machine& m, uint8_t state) {
    m.ram[ram_main_script] = state;
    m.ram[ram_0019_subscript] = 0;
}

void prepare_next_script(Machine& m) { prepare_script(m, uint8_t(m.ram[ram_main_script] + 1)); }

void set_screen_timer(Machine& m, uint16_t frames) {
    m.ram[ram_screen_timer_lo] = uint8_t(frames);
    m.ram[ram_screen_timer_hi] = frames >> 8;
}

bool decrease_screen_timer(Machine& m) {
    uint16_t t = m.ram[ram_screen_timer_lo] | m.ram[ram_screen_timer_hi] << 8;
    if (t == 0) return false;
    set_screen_timer(m, uint16_t(t - 1));
    return true;
}

// The RAM a new screen starts from: $from-$DF, $0300-$03BF (PPU buffer),
// $0400-$069F, $06E0-$06FF, $0700-$07F5 and $F0-$F7. The sound engine's
// RAM, the stack and $07F6-$07FF stay.
void clear_memory(Machine& m, uint8_t from) {
    for (unsigned a = from; a < 0xE0; a++) m.ram[a] = 0;
    for (unsigned a = 0x400; a < 0x600; a++) m.ram[a] = 0;
    for (unsigned a = 0x700; a < 0x7F6; a++) m.ram[a] = 0;
    for (unsigned a = 0x600; a < 0x6A0; a++) m.ram[a] = 0;
    for (unsigned a = 0x6E0; a < 0x700; a++) m.ram[a] = 0;
    for (unsigned a = 0x300; a < 0x3C0; a++) m.ram[a] = 0;
    for (unsigned a = 0xF0; a < 0xF8; a++) m.ram[a] = 0;
}

void main_script_handler(Machine& m) {
    using State = void (*)(Machine&);
    static constexpr State kStates[16] = {
        title_screen,
        unused_state,
        enter_your_name_init,
        new_game,
        gameplay,
        death,
        game_over,
        in_bank<0x80, debug_menu>,                                   // 07: unused debug menu
        in_bank<0x80, path_choice>,                                  // 08
        in_bank<0x82, prayer>,                                       // 09
        in_bank<0x82, enter_your_name>,                              // 0A
        in_bank<0x82, show_password>,                                // 0B: password
        in_bank<0x94, ending>,                                       // 0C: credits 1
        in_bank<0x94, credits>,                                      // 0D: credits 2
        continue_game,                                               // 0E
        in_bank<0x98, sound_test>,                                   // 0F
    };
    m.ram[ram_frm_cnt]++;
    uint8_t state = m.ram[ram_main_script];
    if (state >= 16) throw std::runtime_error("main_script_handler: ram_main_script past the table (never in the original)");
    kStates[state](m);
    spend(m, 40);
}

// --- Used by other files -----------------------------------------------------------

void clear_taken_marks(Machine& m) {
    for (unsigned a = ram_00F0; a < ram_00F0 + 8; a++) m.ram[a] = 0;
}

}  // namespace game
