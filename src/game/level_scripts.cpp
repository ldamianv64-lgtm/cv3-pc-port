// The level objects' scripts (bank_84.asm, loc_8070).
//
// Objects $79-$8F (platforms, blocks, level pieces) run their own code
// (level_objects); several end in a small script, like the enemies' AI
// scripts but with 23 opcodes of their own (tbl_8277): ram_obj_ai_script
// (bit 7 is a flag) picks the script in tbl_80A4, ram_obj_ai_subscript the
// 4-byte step. Opcodes 0C and 0F change level blocks (level_tiles.cpp). An
// opcode out of range runs the original's handler, which gets what its
// dispatch leaves: the step in ram_0002, the handler in ram_0000, A its
// high byte, Y the opcode * 2, C clear.
#include "game/level_internal.h"

#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/items.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects::level {

uint8_t& field(Machine& m, uint16_t base, uint8_t x) { return m.ram[base + x]; }

void next(Machine& m, uint8_t x) { field(m, ram_obj_ai_subscript, x)++; }   // loc_946A_prepare_next_script

// sub_9AEC_generate_random_number: as bank $96's.
uint8_t random(Machine& m) {
    uint8_t r = m.ram[ram_random];
    uint8_t doubled = uint8_t((r ? r : 0x65) << 1);
    m.ram[ram_0000_t0B6] = doubled;
    r = uint8_t((r >> 1) + doubled);
    m.ram[ram_random] = r;
    return r & 0x0F;
}

// sub_94E7_clear_object_data.
void clear_object(Machine& m, uint8_t i) {
    field(m, ram_obj_ai_script, i) = 0;
    clear_object_state(m, i);
    for (uint16_t f : {ram_obj_anim_id, ram_obj_type, ram_05AA_obj, ram_obj_0658_damage_type, ram_obj_066A, ram_obj_hp, ram_obj_068E})
        field(m, f, i) = 0;
}

// sub_94E2_delete_object.
void delete_object(Machine& m, uint8_t i) {
    field(m, ram_obj_id, i) = 0;
    clear_object(m, i);
}

// sub_94A1: object `id` in a free slot (01-0C) at object x's place; 0: none.
uint8_t spawn_at(Machine& m, uint8_t x, uint8_t id) {
    m.ram[ram_0011_t00E_obj_id] = id;
    m.ram[ram_0010_t016_object_index] = x;
    for (uint8_t i = 1; i < 0x0D; i++) {
        if (field(m, ram_obj_id, i) != 0) continue;
        clear_object(m, i);
        field(m, ram_obj_pos_X_lo, i) = field(m, ram_obj_pos_X_lo, x);
        field(m, ram_obj_pos_Y_lo, i) = field(m, ram_obj_pos_Y_lo, x);
        field(m, ram_obj_id, i) = id;
        return i;
    }
    return 0;
}

namespace {

struct Step {
    Machine& m;
    uint8_t x;
    uint16_t at;
    uint8_t arg(int k) const { return m.read(uint16_t(at + k)); }
};

// 00: vertical speed arg2.arg1; across tbl_95CB by arg3 (none with $FF),
// the other way with ram_obj_stun_timer bit 3.
void op_launch(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x, k = s.arg(3);
    if (k != 0xFF) {
        uint16_t at = uint16_t(lbl::tbl_95CB_spd_X + uint8_t(k * 2));
        m.ram[ram_0000_t0B3_spd_lo] = m.read(at);
        m.ram[ram_0001_t03F_spd_fr] = m.read(uint16_t(at + 1));
        if (field(m, ram_obj_stun_timer, x) & 0x08) {   // sub_95CD_EOR_16bit_speed
            unsigned fr = uint8_t(~m.ram[ram_0001_t03F_spd_fr]) + 1;
            m.ram[ram_0001_t03F_spd_fr] = uint8_t(fr);
            m.ram[ram_0000_t0B3_spd_lo] = uint8_t(uint8_t(~m.ram[ram_0000_t0B3_spd_lo]) + (fr >> 8));
        }
        field(m, ram_obj_spd_X_lo, x) = m.ram[ram_0000_t0B3_spd_lo];
        field(m, ram_obj_spd_X_fr, x) = m.ram[ram_0001_t03F_spd_fr];
    }
    field(m, ram_obj_spd_Y_fr, x) = s.arg(1);
    field(m, ram_obj_spd_Y_lo, x) = s.arg(2);
    next(m, x);
}

// 01: falling, gravity arg3/256, at most the negated tbl_95C9 entry arg1
// (4 pixels).
void op_fall(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    m.ram[ram_0000_t0B4_spd_Y_fr] = s.arg(3);
    unsigned fr = field(m, ram_obj_spd_Y_fr, x) + m.ram[ram_0000_t0B4_spd_Y_fr];
    field(m, ram_obj_spd_Y_fr, x) = uint8_t(fr);
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(field(m, ram_obj_spd_Y_lo, x) + (fr >> 8));
    if (field(m, ram_obj_spd_Y_lo, x) & 0x80) return;
    uint16_t at = uint16_t(lbl::tbl_95C9_spd_Y + uint8_t(s.arg(1) * 2));
    m.ram[ram_0001_t03F_spd_fr] = m.read(at);
    m.ram[ram_0000_t0B3_spd_lo] = m.read(uint16_t(at + 1));
    unsigned nfr = uint8_t(~m.ram[ram_0001_t03F_spd_fr]) + 1;   // sub_95CD_EOR_16bit_speed
    m.ram[ram_0001_t03F_spd_fr] = uint8_t(nfr);
    m.ram[ram_0000_t0B3_spd_lo] = uint8_t(uint8_t(~m.ram[ram_0000_t0B3_spd_lo]) + (nfr >> 8));
    if (field(m, ram_obj_spd_Y_lo, x) < m.ram[ram_0000_t0B3_spd_lo]) return;
    field(m, ram_obj_spd_Y_lo, x) = m.ram[ram_0000_t0B3_spd_lo];
    field(m, ram_obj_spd_Y_fr, x) = m.ram[ram_0001_t03F_spd_fr];
}

// 02: arg2 objects arg1 (script arg3) at its place, its flags.
void op_spawn(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    m.ram[ram_0000_t08D_object_id] = s.arg(1);
    m.ram[ram_0001_t039] = s.arg(2);
    m.ram[ram_0002_t033] = s.arg(3);   // (over the step's address)
    do {
        uint8_t i = spawn_at(m, x, m.ram[ram_0000_t08D_object_id]);
        if (!i) break;
        field(m, ram_obj_flags, i) = field(m, ram_obj_flags, x);
        field(m, ram_obj_ai_script, i) = m.ram[ram_0002_t033];
    } while (--m.ram[ram_0001_t039] != 0);
    next(m, x);
}

void op_delete(Step s) { delete_object(s.m, s.x); }   // 03

void op_set_timer(Step s) {   // 04
    field(s.m, ram_05D8_obj, s.x) = s.arg(1);
    next(s.m, s.x);
}

void op_wait(Step s) {   // 05
    uint8_t& t = field(s.m, ram_05D8_obj, s.x);
    if (t == 0)
        next(s.m, s.x);
    else
        t--;
}

void op_random_timer(Step s) {   // 06: 1-16 frames
    field(s.m, ram_05D8_obj, s.x) = uint8_t(random(s.m) + 1);
    next(s.m, s.x);
}

void op_animation(Step s) {   // 07: type arg1, set arg2
    prepare_animation(s.m, s.x, s.arg(1), s.arg(2));
    next(s.m, s.x);
}

void goto_script(Step s) {   // 08 (loc_9539): script arg1 from its start
    field(s.m, ram_obj_ai_script, s.x) = s.arg(1);
    field(s.m, ram_obj_ai_subscript, s.x) = 0;
}

// 09: arg2 down; with arg3 0 also random(0-15) + arg1 across.
void op_move_random(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    m.ram[ram_0001_t037_pos_X_lo] = s.arg(1);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(s.arg(2) + field(m, ram_obj_pos_Y_lo, x));
    if (s.arg(3) == 0)
        field(m, ram_obj_pos_X_lo, x) = uint8_t(random(m) + m.ram[ram_0001_t037_pos_X_lo] + field(m, ram_obj_pos_X_lo, x));
    next(m, x);
}

void op_show(Step s) {   // 0A: shown, unless a screen away (hidden then)
    uint8_t& flags = field(s.m, ram_obj_flags, s.x);
    if (flags & con_obj_flag_01)
        flags |= con_obj_flag_08;
    else
        flags &= uint8_t(~(con_obj_flag_08 | con_obj_flag_not_visible));
    next(s.m, s.x);
}

void op_hide(Step s) {   // 0B
    field(s.m, ram_obj_flags, s.x) |= con_obj_flag_08;
    next(s.m, s.x);
}

void op_stop_for(Step s) {   // 0D: still, timer arg1
    Machine& m = s.m;
    uint8_t x = s.x;
    field(m, ram_05D8_obj, x) = s.arg(1);
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
    next(m, x);
}

// 0E: the next animation set; moved arg1 forward (by facing), arg2 down.
void op_next_set_and_move(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    prepare_animation(m, x, field(m, ram_obj_type, x), uint8_t(field(m, ram_05AA_obj, x) + 1));
    m.ram[ram_0000_t113_pos_X_lo] = s.arg(1);
    uint8_t dx = m.ram[ram_0000_t113_pos_X_lo];
    if (dx != 0) {
        uint8_t& px = field(m, ram_obj_pos_X_lo, x);
        px = field(m, ram_obj_facing, x) ? uint8_t(px - dx) : uint8_t(px + dx);
    }
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(s.arg(2) + field(m, ram_obj_pos_Y_lo, x));
    next(m, x);
}

void op_end(Step s) {   // 10
    field(s.m, ram_obj_ai_script, s.x) = 0;
    field(s.m, ram_obj_ai_subscript, s.x) = 0;
}

void op_crumble(Step s) { op_crumble_block(s.m, s.x); }   // 0C
void op_change(Step s) { op_change_block(s.m, s.x, s.arg(1), s.arg(2), s.arg(3)); }   // 0F

void op_toggle_config(Step s) {   // 11
    field(s.m, ram_obj_config, s.x) = (field(s.m, ram_obj_config, s.x) + 1) & 0x01;
    next(s.m, s.x);
}

// 12: script arg1, remembering the next step (ram_obj_0646 / 0634);
// 13: back there.
void op_call(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    field(m, ram_obj_0646, x) = field(m, ram_obj_ai_script, x);
    next(m, x);
    field(m, ram_obj_0634, x) = field(m, ram_obj_ai_subscript, x);
    goto_script(s);
}

void op_return(Step s) {
    field(s.m, ram_obj_ai_script, s.x) = field(s.m, ram_obj_0646, s.x);
    field(s.m, ram_obj_ai_subscript, s.x) = field(s.m, ram_obj_0634, s.x);
}

void op_align_y(Step s) {   // 14: on an 8-pixel row
    field(s.m, ram_obj_pos_Y_lo, s.x) &= 0xF8;
    next(s.m, s.x);
}

void op_move_by(Step s) {   // 15: arg1 across, arg2 down
    Machine& m = s.m;
    uint8_t x = s.x;
    field(m, ram_obj_pos_X_lo, x) = uint8_t(s.arg(1) + field(m, ram_obj_pos_X_lo, x));
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(s.arg(2) + field(m, ram_obj_pos_Y_lo, x));
    next(m, x);
}

void op_play_sound(Step s) {   // 16
    play_sound(s.m, s.arg(1));
    next(s.m, s.x);
}

using Op = void (*)(Step);

constexpr Op kOps[] = {
    op_launch, op_fall, op_spawn, op_delete, op_set_timer, op_wait, op_random_timer, op_animation,   // 00-07
    goto_script, op_move_random, op_show, op_hide, op_crumble, op_stop_for, op_next_set_and_move,  // 08-0E
    op_change, op_end, op_toggle_config, op_call, op_return, op_align_y, op_move_by, op_play_sound, // 0F-16
};

}  // namespace

}  // namespace game::objects::level

namespace game::objects {

using namespace level;

// loc_8070: a step of object x's level script.
void run_level_script(Machine& m, uint8_t x) {
    uint8_t script = field(m, ram_obj_ai_script, x);
    if (script == 0) return;
    uint16_t entry = uint16_t(lbl::tbl_80A4 + uint8_t(script * 2));
    uint16_t start = uint16_t(m.read(entry) | m.read(uint16_t(entry + 1)) << 8);
    uint8_t offset = uint8_t(field(m, ram_obj_ai_subscript, x) * 4);
    uint16_t at = uint16_t(start + offset);
    m.ram[ram_0002_t002_data] = uint8_t(at);
    m.ram[ram_0002_t002_data + 1] = uint8_t(at >> 8);
    uint8_t opcode = m.read(at);
    uint16_t handler_at = uint16_t(lbl::tbl_8277 + uint8_t(opcode * 2));
    uint16_t handler = uint16_t(m.read(handler_at) | m.read(uint16_t(handler_at + 1)) << 8);
    m.ram[ram_0000_t024_jmp] = uint8_t(handler);
    m.ram[ram_0000_t024_jmp + 1] = uint8_t(handler >> 8);
    if (opcode < sizeof(kOps) / sizeof(kOps[0]) && kOps[opcode]) {
        kOps[opcode](Step{m, x, at});
        return;
    }
    no_handler("level script", handler);
}

}  // namespace game::objects
