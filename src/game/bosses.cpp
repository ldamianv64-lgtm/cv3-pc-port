// The bosses (bank_92.asm, sub_0x024011): objects $01-$3F.
//
// Every frame a boss object: the stopwatch is cut short in a boss fight;
// frozen bosses (ram_00C4_frozen_objects, a bit per slot, by Sypha's ice)
// thaw after ram_0790 frames or shatter when hit; stunned ones
// (ram_00CC_array) shake. Then, once the fight is on (ram_07F3 bit 7), its
// fight handler (tbl_8178), else on the camera's screen edge its intro
// handler (tbl_81D4) -- in this bank or in banks $86 / $98
// (tbl_8148_prg_bank). Last, its boss script: steps of a command
// (tbl_8671) and three parameters (tbl_8138 + 3 * the step's second byte)
// into ram_0012-$0015.
//
// Handlers and commands not rewritten yet run the original's code, with
// what its dispatch leaves. The routines banks $86 / $98 share (clearing,
// spawning, damaging and killing objects, scripts, points) are rewritten
// for all callers, leaving the registers and carry they read.
#include "game/boss_internal.h"
#include "game/randomizer.h"

namespace game::objects {

using boss::field;
using boss::word;

namespace {

// --- Freezing ------------------------------------------------------------------------------

// sub_848A_calculate_object_bit: slot x's byte ($00) and bit ($01).
uint8_t object_bit(Machine& m, uint8_t x) {
    m.ram[ram_0000_t0E0_array_index] = x >= 0x08 ? 1 : 0;
    return m.ram[ram_0001_t042_object_bit] = m.read(uint16_t(lbl::tbl_8347_object_bits + (x & 0x07)));
}

bool frozen(Machine& m, uint8_t x) {   // sub_8478_check_if_object_is_frozen
    uint8_t bit = object_bit(m, x);
    return m.ram[ram_00C4_frozen_objects + m.ram[ram_0000_t0E0_array_index]] & bit;
}

bool stunned(Machine& m, uint8_t x) {   // sub_8481
    uint8_t bit = object_bit(m, x);
    return m.ram[ram_00CC_array + m.ram[ram_0000_t0E0_array_index]] & bit;
}

// sub_8412_freeze_object (with $00 / $01 from the check): for $02 frames.
void freeze(Machine& m, uint8_t x) {
    m.ram[ram_00C4_frozen_objects + m.ram[ram_0000_t0E0_array_index]] |= m.ram[ram_0001_t042_object_bit];
    field(m, ram_0790, x) = m.ram[ram_0002_t03B];
    field(m, ram_obj_spr_A, x) |= 0x04;
    field(m, ram_obj_flags, x) = uint8_t((field(m, ram_obj_flags, x) & ~con_obj_flag_40) | con_obj_flag_20);
    field(m, ram_obj_066A, x) = 0;
}

void freeze_if_not(Machine& m, uint8_t x) {   // sub_840D_calculate_and_freeze_object
    if (!frozen(m, x)) freeze(m, x);
}

// sub_83A9 / sub_83AD: the parts ($2D) from slot 2 on frozen too.
void freeze_parts(Machine& m, uint8_t frames) {
    m.ram[ram_0002_t03B] = frames;
    for (uint8_t i = 0x02; i != 0x0D && field(m, ram_obj_id, i) == 0x2D; i++) freeze_if_not(m, i);
}

// loc_83C5: hit by the ice: frozen (with its fellows: $08 the same group
// in ram_obj_0646, $06 its parts and slot 1, $2D slot 1).
void freeze_boss(Machine& m, uint8_t x) {
    uint8_t id = field(m, ram_obj_id, x);
    if (id == 0x08) {
        m.ram[ram_000E_t016] = field(m, ram_obj_0646, x);
        for (uint8_t i = 1; i < 0x0D; i++)
            if (field(m, ram_obj_id, i) == 0x08 && field(m, ram_obj_0646, i) == m.ram[ram_000E_t016]) freeze_if_not(m, i);
        return;
    }
    if (id == 0x06 || id == 0x2D) {
        if (id == 0x06) {
            freeze_parts(m, 0x11);
            m.ram[ram_0002_t03B]--;
        }
        if (field(m, ram_obj_id, 1) == 0x06) freeze_if_not(m, 1);
        return;
    }
    freeze(m, x);
}

// loc_8279 / loc_829E: thawed: moving again (a few keep not animating).
void thaw(Machine& m, uint8_t x) {
    field(m, ram_obj_spr_A, x) &= 0xF3;
    uint8_t id = field(m, ram_obj_id, x);
    if (id == 0x23 || id == 0x06 || id == 0x2D)
        field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
    else
        field(m, ram_obj_flags, x) = uint8_t((field(m, ram_obj_flags, x) & ~con_obj_flag_20) | con_obj_flag_40);
}

void clear_frozen_bit(Machine& m, uint8_t x) {
    uint8_t bit = object_bit(m, x);
    m.ram[ram_00C4_frozen_objects + m.ram[ram_0000_t0E0_array_index]] &= uint8_t(0xFF - bit);
    field(m, ram_obj_066A, x) = 0;
}

}  // namespace

// sub_873A_clear_object_data / sub_8745: the object gone (8745: its data only).
void boss_clear_data(Machine& m, uint8_t x) {
    for (uint16_t f : {ram_05D8_obj, ram_obj_ai_script, ram_obj_config, ram_061D_obj, ram_obj_0634, ram_obj_0646,
                       ram_obj_0658_damage_type, ram_obj_066A, ram_obj_hp, ram_obj_068E})
        field(m, f, x) = 0;
}
void boss_clear_object(Machine& m, uint8_t x) {
    field(m, ram_obj_id, x) = 0;
    field(m, ram_obj_anim_id, x) = 0;
    field(m, ram_obj_type, x) = con_obj_type_00;
    boss_clear_data(m, x);
}

namespace {

// sub_8922_deal_damage_to_object: the hit's damage (tbl_8953 by its
// strength and the boss's offset $00) off its hp (not below 0; $00 the
// damage done). A: the hp left.
uint8_t damage_object(Machine& m, uint8_t x) {
    uint8_t k = uint8_t(((uint8_t(field(m, ram_obj_066A, x) + 0x10) >> 2) & 0xF8) + m.ram[ram_0000_t088_damage_offset]);
    m.cpu.y = k;
    uint8_t damage = m.ram[ram_0000_t087_damage_amount] = m.read(uint16_t(lbl::tbl_8953_damage + k));
    uint8_t hp = field(m, ram_obj_hp, x);
    uint8_t left;
    if (hp >= damage) {
        left = uint8_t(hp - damage);
    } else {
        m.ram[ram_0000_t087_damage_amount] = hp;   // (only what was left)
        left = 0;
    }
    field(m, ram_obj_hp, x) = left;
    return left;
}

}  // namespace

// sub_8905: a part hit: damage off it and the boss's hp bar.
void boss_damage_part(Machine& m, uint8_t x, uint8_t offset) {
    m.ram[ram_0000_t088_damage_offset] = offset;
    if (!(field(m, ram_obj_066A, x) & 0xF0)) return;
    play_sound(m, con_sfx_2B);
    damage_object(m, x);
    uint8_t hp = m.ram[ram_hp_boss];
    m.ram[ram_hp_boss] = hp >= m.ram[ram_0000_t087_damage_amount] ? uint8_t(hp - m.ram[ram_0000_t087_damage_amount]) : 0;
}

// sub_88E0_deal_damage_to_boss: the boss hit: its hp the bar.
void boss_damage(Machine& m, uint8_t x, uint8_t offset) {
    m.ram[ram_0000_t088_damage_offset] = offset;
    if (!(field(m, ram_obj_066A, x) & 0xF0)) return;
    bool final_form = m.ram[ram_blk_id_hi] == 0x0E && m.ram[ram_07EC] == 0x02;
    play_sound(m, final_form ? con_sfx_47 : con_sfx_2B);
    m.ram[ram_hp_boss] = damage_object(m, x);
}

namespace {

// --- The frame ------------------------------------------------------------------------------

// sub_826D: a frozen boss: hit (ram_obj_066A high): shattered or harmed;
// else thawing ($06 at 14 frames left freezes its parts again).
bool frozen_frame(Machine& m, uint8_t x) {
    uint8_t id = field(m, ram_obj_id, x);
    if (field(m, ram_obj_066A, x) & 0xF0) {   // bra_82CA
        bool resist = id == 0x06 || id == 0x2D || id == 0x0C || (id == 0x08 && (field(m, ram_obj_config, x) & 0x80));
        if (!resist && id >= 0x10) {   // shattered (bank $8A's break_apart: tbl_84BD)
            m.cpu.x = x;
            with_bank(m, 0x8A, break_apart);
            x = m.ram[ram_006C_object_index];
            boss_clear_object(m, x);
            clear_frozen_bit(m, x);
            return true;
        }
        if (!resist) {   // bra_82FD
            boss_damage_part(m, x, 0x01);
            if (field(m, ram_obj_hp, x) == 0) {
                field(m, ram_0790, x) = 0;
                thaw(m, x);
                clear_frozen_bit(m, x);
                return true;
            }
        }
        field(m, ram_obj_066A, x) = 0;   // bra_830F
    }
    if (--field(m, ram_0790, x) != 0) {   // loc_8274
        if (field(m, ram_0790, x) == 0x0E && field(m, ram_obj_id, x) == 0x06) freeze_parts(m, 0x10);
        return true;
    }
    thaw(m, x);
    clear_frozen_bit(m, x);
    return true;
}

// sub_8252: bosses that freeze (tbl_8317 frames): frozen ones thaw or
// break; hit by the ice (damage type 2) they freeze.
bool freeze_frame(Machine& m, uint8_t x) {
    m.ram[ram_0002_t03B] = m.read(uint16_t(lbl::tbl_8317 + field(m, ram_obj_id, x)));
    if (m.ram[ram_0002_t03B] == 0) return false;
    if (frozen(m, x)) return frozen_frame(m, x);
    if ((field(m, ram_obj_066A, x) & 0x0F) != 0x02) return false;
    freeze_boss(m, x);
    return true;
}

// sub_834F: stunned: not animating for ram_0790 frames, shaking every 4
// (tbl_849D bosses).
bool stun_frame(Machine& m, uint8_t x) {
    if (!stunned(m, x)) return false;
    field(m, ram_obj_flags, x) |= con_obj_flag_20;
    if (--field(m, ram_0790, x) == 0) {
        field(m, ram_obj_flags, x) = uint8_t((field(m, ram_obj_flags, x) & ~con_obj_flag_20) | con_obj_flag_40);
        uint8_t bit = object_bit(m, x);
        m.ram[ram_00CC_array + m.ram[ram_0000_t0E0_array_index]] &= uint8_t(0xFF - bit);
        return true;
    }
    if (m.read(uint16_t(lbl::tbl_849D + field(m, ram_obj_id, x))) != 0 && (field(m, ram_0790, x) & 0x03) == 0) {
        m.ram[ram_0000_t0DF_pos_X_lo] = (field(m, ram_0790, x) & 0x04) ? 0xFE : 0x02;
        field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) + m.ram[ram_0000_t0DF_pos_X_lo]);
    }
    return true;
}

// sub_8437: hit (and not frozen or stunned already): stunned for tbl_84AD
// frames; the hit used up either way.
void stun_on_hit(Machine& m, uint8_t x) {
    uint8_t id = field(m, ram_obj_id, x);
    if (id == 0x2D || id < 0x10) {
        m.ram[ram_0002_t03B] = m.read(uint16_t(lbl::tbl_84AD + id));
        if (m.ram[ram_0002_t03B] != 0 && !frozen(m, x) && !stunned(m, x) && (field(m, ram_obj_066A, x) & 0xF0)) {
            uint8_t bit = object_bit(m, x);
            m.ram[ram_00CC_array + m.ram[ram_0000_t0E0_array_index]] |= bit;
            field(m, ram_0790, x) = m.ram[ram_0002_t03B];
            field(m, ram_obj_flags, x) &= uint8_t(~con_obj_flag_40);
        }
    }
    field(m, ram_obj_066A, x) = 0;
}

// An indirect jump to $00 in this bank, or (tbl_8148) in another.
void jump(Machine& m, uint8_t x, uint16_t at) {
    m.ram[ram_0000_t025_jmp] = uint8_t(at);
    m.ram[ram_0000_t025_jmp + 1] = uint8_t(at >> 8);
    uint8_t id = field(m, ram_obj_id, x);
    uint8_t bank = m.read(uint16_t(lbl::tbl_8148_prg_bank + id));
    m.cpu.y = id;
    if (bank == 0 && boss::run_handler(m, x, at)) {
        m.cpu.x = x;
        return;
    }
    if (bank != 0) {   // loc_0x03E63F_indirect_jump_custom_bank: there and back
        uint8_t back = m.read(0x8000);
        m.ram[ram_000E_t008_prg_bank_id] = bank;
        prg_bankswitch(m, bank);
        bool done = boss::run_handler_far(m, x, bank, at);
        prg_bankswitch(m, back);
        if (done) {
            m.cpu.x = x;
            return;
        }
    }
    // (tbl_8178's $8230 in the banks other than $92, and tbl_81D4's $A49A,
    // are never taken.)
    no_handler("boss handler", at);
}

// loc_850C: the boss's room left: its spawner reset (some types), the
// palette and the status bar redrawn (bank $80), the bosses ($01-$3F)
// gone.
bool leave_room(Machine& m) {
    uint8_t s = m.ram[ram_spawner_scr_index];
    uint8_t type = m.ram[ram_spawner_script + s];
    if ((type >= 0x05 && type < 0x0B) || (type >= 0x1B && type < 0x27)) m.ram[ram_spawner_subscript + s] = 0;
    m.ram[ram_00C1_obj_id] = 0;
    // sub_857F_prepare_subroutine_pointers: tbl_85AA's bank $80 routines,
    // 2 then 0.
    with_bank(m, 0x80, update_sprite_colors);
    with_bank(m, 0x80, stage_chr_banks);
    for (uint8_t i = 1; i < 0x0D; i++)
        if (field(m, ram_obj_id, i) < 0x40) boss_clear_object(m, i);
    return true;
}

// sub_84BF: (true) a boss whose room the player left; some wait for the
// camera's screen (tbl_858A / tbl_859A), the others for leaving the screen
// a screen away (tbl_85AE-tbl_85DE: right $00, left $FF by stage).
bool boss_room_left(Machine& m, uint8_t x) {
    // (the enemy randomizer: a boss in another's room waits as that one would)
    uint8_t id = randomizer::room_boss_id(m, x);
    uint8_t k;
    if (id == 0x2D)
        k = 0x06;
    else if (id >= 0x10)
        return false;
    else
        k = id;
    if (m.read(uint16_t(lbl::tbl_859A + k)) != 0) {   // loc_8555
        if (m.ram[ram_cam_pos_lo] != 0) return false;
        uint8_t screen;
        if (k == 0x06)
            screen = m.ram[ram_blk_id_lo] == 0x02 ? m.read(uint16_t(lbl::tbl_858A + k)) : 0x00;
        else if (k == 0x07)
            screen = m.ram[ram_blk_id_hi] == 0x04 ? m.read(uint16_t(lbl::tbl_858A + k)) : 0x01;
        else
            screen = m.read(uint16_t(lbl::tbl_858A + k));
        if (screen == m.ram[ram_cam_pos_hi]) return false;
        return leave_room(m);
    }
    if (!(field(m, ram_obj_flags, x) & con_obj_flag_01)) return false;
    if (m.read(uint16_t(lbl::tbl_85AE_02 + 1)) == 0) return false;
    uint8_t side = m.ram[ram_blk_id_hi] == m.read(uint16_t(lbl::tbl_85CE_00_Warakiya + 1)) ? m.read(uint16_t(lbl::tbl_85BE_00 + 1))
                                                                                         : m.read(uint16_t(lbl::tbl_85DE_01 + 1));
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    if (side == 0) {
        if (px >= 0xE0) return false;
    } else {
        if (side == 0xFF || px < 0x20) return false;
    }
    return leave_room(m);
}

// The boss script's step: command $12 with parameters $13-$15.
void run_script(Machine& m, uint8_t x) {
    uint8_t script = uint8_t(field(m, ram_obj_ai_script, x) * 2);
    if (script == 0) return;
    uint16_t list = word(m, uint16_t(lbl::tbl_89EF + script));
    m.ram[ram_0004_t001_data] = uint8_t(list);
    m.ram[ram_0004_t001_data + 1] = uint8_t(list >> 8);
    uint8_t step = uint8_t(field(m, ram_obj_ai_subscript, x) * 2);
    uint8_t command = m.ram[ram_0012_t000_config] = m.read(uint16_t(list + step));
    uint8_t k = m.read(uint16_t(list + uint8_t(step + 1)));
    unsigned base = m.read(lbl::tbl_8138) + uint8_t(k * 2);
    uint8_t hi = m.read(uint16_t(lbl::tbl_8138 + 1));
    uint16_t params = uint16_t((hi + (base >> 8)) << 8 | uint8_t(base));
    m.ram[ram_0000_t011_data] = uint8_t(params);
    m.ram[ram_0000_t011_data + 1] = uint8_t(params >> 8);
    for (uint8_t i = 0; i < 3; i++) m.ram[ram_0012_t000_config + 1 + i] = m.read(uint16_t(params + uint8_t(k + i)));
    m.ram[ram_0002_t001_data] = 0x12;
    m.ram[ram_0002_t001_data + 1] = 0x00;
    if (boss::run_command(m, x, command)) return;
    uint16_t handler = word(m, uint16_t(lbl::tbl_8671 + uint8_t(command * 2)));
    m.ram[ram_0000_t025_jmp] = uint8_t(handler);
    m.ram[ram_0000_t025_jmp + 1] = uint8_t(handler >> 8);
    no_handler("boss script", handler);
}

}  // namespace

namespace boss {

// loc_885B: the next fight's boss (hidden) on the way.
bool next_boss(Machine& m, uint8_t x, uint8_t id, uint8_t px, uint8_t py, uint8_t y) {
    y = create_object(m, x, id, y).y;
    field(m, ram_obj_pos_X_lo, y) = px;
    field(m, ram_obj_pos_Y_lo, y) = py;
    field(m, ram_obj_flags, y) = con_obj_flag_08 | con_obj_flag_20 | con_obj_flag_not_visible;
    field(m, ram_obj_ai_script, y) = 0;
    field(m, ram_obj_anim_id, y) = 0x02;
    field(m, ram_obj_0658_damage_type, y) = 0x0E;
    m.ram[ram_07F3] = 0x03;
    m.ram[ram_0008_t06D_flag] = 0x03;   // (loc_87F4 again, with A 3)
    return true;
}

bool boss_death(Machine& m, uint8_t x, uint8_t stays, uint8_t y) {
    m.ram[ram_0008_t06D_flag] = stays;
    if (m.ram[ram_07F3] == 0) {
        if (field(m, ram_obj_hp, x) != 0) return false;
        bool final_form = m.ram[ram_blk_id_hi] == 0x0E && m.ram[ram_07EC] == 0x02;
        play_sound(m, final_form ? con_dmc_7C : con_dmc_boss_death);
        m.ram[ram_07F3] = 0x01;
        field(m, ram_obj_0658_damage_type, x) = 0;
        field(m, ram_obj_ai_script, x) = 0;
        field(m, ram_obj_spd_X_lo, x) = 0;
        field(m, ram_obj_spd_X_fr, x) = 0;
        field(m, ram_obj_spd_Y_lo, x) = 0;
        field(m, ram_obj_spd_Y_fr, x) = 0;
        return m.cpu.c;   // (play_sound's)
    }
    if (m.ram[ram_07F3] != 0x02) return true;
    if (m.ram[ram_blk_id_hi] == 0x0A && m.ram[ram_blk_id_lo] == 0x03) return next_boss(m, x, 0x73, 0xD0, 0xB0, y);   // Mountain Range
    if (m.ram[ram_blk_id_hi] == 0x03 && m.ram[ram_blk_id_lo] == 0x02) return next_boss(m, x, 0x74, 0xB0, 0xB0, y);   // Ship of Fools
    Made orb = create_object(m, x, 0x16, y);
    if (!orb.found) return false;
    y = orb.y;
    m.ram[ram_07F3] = 0x03;
    field(m, ram_obj_ai_script, y) = 0x63;
    field(m, ram_obj_pos_X_lo, y) = 0x80;
    field(m, ram_obj_pos_Y_lo, y) = 0x80;
    if (m.ram[ram_blk_id_hi] == 0x08 && m.ram[ram_blk_id_lo] != 0x02) {   // Sunken City
        field(m, ram_obj_pos_Y_lo, y) = 0x60;
        field(m, ram_obj_pos_X_lo, y) = 0x90;
    }
    play_sound(m, con_sfx_orb);
    m.ram[ram_pause_ability_flag] = 0x01;   // sub_0x03E5DE_forbid_pausing
    field(m, ram_obj_ai_subscript, y) = 0;
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
    field(m, ram_obj_ai_script, x) = 0;
    field(m, ram_obj_0658_damage_type, x) = 0;
    if (m.ram[ram_0008_t06D_flag] == 0) {
        field(m, ram_obj_id, x) = 0;
        field(m, ram_obj_flags, x) = 0;
        field(m, ram_obj_anim_id, x) = 0;
    }
    return true;
}

void set_script(Machine& m, uint8_t x, uint8_t s) {
    m.ram[ram_0000_t100] = s;
    field(m, ram_obj_ai_script, x) = uint8_t((field(m, ram_obj_ai_script, x) & 0x80) | s);
    field(m, ram_obj_ai_subscript, x) = 0;
}

void add_points(Machine& m, uint8_t x, uint8_t thousands) {
    m.ram[ram_0000_t046_add + 2] = thousands;
    m.ram[ram_0000_t046_add + 1] = 0;
    m.ram[ram_0000_t046_add + 3] = 0;
    far_call(m, 0x80, add_score);   // sub_E777
    m.cpu.x = x;
}

void player_side(Machine& m, uint8_t x) {
    m.ram[ram_0017_t011_obj_facing] = 0;
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_0000_t11B_pos_X_lo_distance] = uint8_t(m.ram[ram_plr_pos_X_lo] - px);
    if (m.ram[ram_plr_pos_X_lo] < px) {
        m.ram[ram_0017_t011_obj_facing] = 0x01;
        m.ram[ram_0000_t11B_pos_X_lo_distance] = uint8_t(px - m.ram[ram_plr_pos_X_lo]);
    }
    uint8_t py = field(m, ram_obj_pos_Y_lo, x);
    uint8_t dy = m.ram[ram_plr_pos_Y_lo] >= py ? uint8_t(m.ram[ram_plr_pos_Y_lo] - py) : uint8_t(py - m.ram[ram_plr_pos_Y_lo]);
    if (dy >= 0x28 && field(m, ram_obj_id, x) == 0x01) m.ram[ram_0017_t011_obj_facing] = field(m, ram_obj_facing, x);
}

uint8_t face_side(Machine& m, uint8_t x) {
    uint8_t side = field(m, ram_obj_facing, x) = m.ram[ram_0017_t011_obj_facing];
    return m.read(uint16_t(lbl::tbl_864D + side));
}

void hide_while_away(Machine& m, uint8_t x) {
    uint8_t& f = field(m, ram_obj_flags, x);
    if (f & con_obj_flag_01)
        f |= con_obj_flag_08 | con_obj_flag_not_visible;
    else
        f = uint8_t((f & ~(con_obj_flag_08 | con_obj_flag_not_visible)) | con_obj_flag_40);
}

void clink(Machine& m, uint8_t x) {
    if (field(m, ram_obj_066A, x) == 0) return;
    field(m, ram_obj_066A, x) = 0;
    play_sound(m, con_sfx_28);
}

// sub_8779: object $11 at object $10 (a bit lower for some).
void place(Machine& m, uint8_t i) {
    boss_clear_data(m, i);
    uint8_t from = m.ram[ram_0010_t008_object_index];
    uint8_t id = m.ram[ram_0011_t012_obj_id];
    field(m, ram_obj_pos_X_lo, i) = field(m, ram_obj_pos_X_lo, from);
    uint8_t dy = 0x00;
    if (id == 0x29) dy = 0x18;
    else if (id == 0x18) dy = 0x10;
    else if (id == 0x1B) dy = 0x08;
    else if (id == 0x1A && (m.ram[ram_blk_id_hi] == 0x00 || m.ram[ram_blk_id_hi] == 0x07)) dy = 0x08;   // Warakiya, Caves of Alucard
    field(m, ram_obj_pos_Y_lo, i) = uint8_t(field(m, ram_obj_pos_Y_lo, from) + dy);
}

bool add_object_11(Machine& m, uint8_t x, uint8_t& y) {
    if (field(m, ram_obj_config, x) >= 0x02) return false;
    m.ram[ram_0010_t02D] = x;
    uint8_t i = 0x01;
    while (i != 0x0D && field(m, ram_obj_id, i) != 0) i++;
    if (i == 0x0D) return false;
    field(m, ram_obj_spr_A, i) = 0;
    field(m, ram_obj_id, i) = 0x11;
    place(m, i);
    field(m, ram_obj_stun_timer, i) = 0x04;
    y = i;
    field(m, ram_obj_config, x)++;
    return true;
}

Made create_in(Machine& m, uint8_t x, uint8_t id, uint8_t y, uint8_t end) {
    m.ram[ram_0011_t012_obj_id] = id;
    m.ram[ram_0010_t008_object_index] = x;
    uint8_t i = 0x01;
    while (i != end && field(m, ram_obj_id, i) != 0) i++;
    if (i == end) return {false, y};
    place(m, i);
    field(m, ram_obj_spr_A, i) = 0;   // loc_87D1
    field(m, ram_obj_id, i) = id;
    return {true, i};
}

Made create_object(Machine& m, uint8_t x, uint8_t id, uint8_t y) { return create_in(m, x, id, y, 0x0D); }   // (sub_0x03FEC9)
Made create_object_12(Machine& m, uint8_t x, uint8_t id, uint8_t y) { return create_in(m, x, id, y, con_max_obj_enemy_index + 1); }

void animation(Machine& m, uint8_t x, uint8_t type, uint8_t set) {
    prepare_animation(m, x, type, set);
    animate(m, x);
}

uint8_t random(Machine& m) {
    uint8_t r = m.ram[ram_random];
    m.ram[ram_0000_t0EC] = uint8_t((r ? r : 0x65) << 1);
    m.ram[ram_random] = uint8_t((r >> 1) + m.ram[ram_0000_t0EC]);
    return m.ram[ram_random] & 0x0F;
}

uint8_t direction(Machine& m, uint8_t& x) {
    m.cpu.x = x;
    with_bank(m, 0x8C, direction_toward);   // sub_FF30
    x = m.cpu.x;
    return m.ram[ram_0000_t07B];
}

}  // namespace boss

// sub_0x024011: boss object x's frame.
void run_boss(Machine& m, uint8_t x) {
    if (m.ram[ram_0078_flag] != 0 && m.ram[ram_stopwatch_flag] != 0 && m.ram[ram_stopwatch_timer] != 0x01)   // sub_8240
        m.ram[ram_stopwatch_timer] = 0x01;
    uint8_t id = field(m, ram_obj_id, x);
    if (id == 0x2D || id < 0x10) {
        if (frozen(m, x) && frozen_frame(m, x)) return;
    } else if (freeze_frame(m, x)) {
        return;
    }
    if (stun_frame(m, x)) return;
    if ((m.ram[ram_07F3] & 0x7F) >= 0x02 && id != 0x16 && id != 0x1A) return;
    if (id >= 0x10 && id != 0x2D) {
        if (!(field(m, ram_obj_ai_script, x) & 0x80)) {
            m.cpu.x = x;
            in_bank_then(m, 0x90, object_look, 0x92);   // sub_E604
            x = m.cpu.x;
        }
        if (field(m, ram_obj_id, x) == 0) return;
    }
    if (m.ram[ram_0078_flag] == 0 && !boss_room_left(m, x) && m.ram[ram_cam_pos_lo] == 0) {   // the fight starts
        m.ram[ram_0078_flag] = 0x01;
        m.cpu.x = x;
        map_dpcm_bank(m, kBankDpcm1);
        with_bank(m, 0x94, boss_banks_and_look);   // sub_FFBA
        m.ram[ram_006E_cam_speed] = 0;
        if (m.ram[ram_blk_id_hi] != 0x0E) play_sound(m, con_music_boss_fight);
    }
    id = field(m, ram_obj_id, x);
    if ((m.ram[ram_07F3] & 0x80) && id != 0x26) {
        jump(m, x, word(m, uint16_t(lbl::tbl_8178 + uint8_t(id * 2))));
        x = m.cpu.x;
        field(m, ram_obj_0658_damage_type, x) = 0;
        if ((m.ram[ram_07F3] & 0xBF) == 0) field(m, ram_obj_flags, x) &= uint8_t(~con_obj_flag_10);
        else field(m, ram_obj_flags, x) |= con_obj_flag_10;
    } else {
        if (m.ram[ram_cam_pos_lo] != 0) return;
        jump(m, x, word(m, uint16_t(lbl::tbl_81D4 + uint8_t(id * 2))));
        x = m.cpu.x;
        if (m.ram[ram_07F3] & 0xBF) field(m, ram_obj_flags, x) |= con_obj_flag_10;
    }
    id = field(m, ram_obj_id, x);   // loc_80D4
    if (id == 0x2D || id < 0x10) {
        freeze_frame(m, x);
        stun_on_hit(m, x);
    }
    run_script(m, x);
    randomizer::keep_boss_in(m, x);   // (the boss randomizer)
}

}  // namespace game::objects
