// Small helpers of the spawners and objects (bank_94.asm $81E9-$83CC,
// $8F16-$8FA7; bank_82.asm $BD12):
//
// - clearing object slots 1-$0C;
// - a boss's sprite CHR banks (tbl_8F55/tbl_8F64 by its id) and its
//   colors over the room's sprite palette (tbl_8FA8);
// - a defeated boss's bit in ram_00F0-00F7 (tbl_BD27/tbl_BD47).
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t field, uint8_t x) { return m.ram[uint16_t(field + x)]; }

// sub_81E9_clear_object_data
void clear_object(Machine& m, uint8_t x) {
    for (uint16_t f : {ram_obj_id, ram_obj_flags, ram_obj_anim_id, ram_obj_ai_script}) obj(m, f, x) = 0;
}

}  // namespace

// sub_83BC_clear_objects_data_01_0C
void clear_enemy_slots(Machine& m) {
    for (uint8_t x = 1; x < 0x0D; x++) {
        clear_object(m, x);
        obj(m, ram_obj_0658_damage_type, x) = 0;
        obj(m, ram_obj_066A, x) = 0;
    }
}

namespace {

// sub_8F32: C set for bosses with their own graphics (ids below 5, and 8
// on but $0B).
bool own_graphics(Machine& m, uint8_t x) {
    uint8_t id = m.cpu.y = obj(m, ram_obj_id, x);
    bool own = id != 0x0B && (id >= 0x08 || id < 0x05);
    return own;
}

// sub_8F1B (Y = the boss's id): its sprite banks.
void boss_banks(Machine& m, uint8_t id) {
    uint8_t y = uint8_t(id - 1);
    ram(m, ram_chr_bank_5122) = m.read(uint16_t(lbl::tbl_8F55_chr_bank + y));
    ram(m, ram_chr_bank_5123) = m.read(uint16_t(lbl::tbl_8F64_chr_bank + y));
    chr_sprite_banks(m);
}

}  // namespace

// sub_0x028F8D: the room's sprite colors (bank $80) with boss ram_00C1's 4 colors over them.
void boss_colors(Machine& m) {
    uint8_t x = m.cpu.x;
    ram(m, ram_000F_t00D_save_X) = x;
    in_bank_then(m, 0x80, update_sprite_colors, 0x94);   // sub_E730
    uint8_t boss = ram(m, ram_00C1_obj_id);
    if (boss != 0) {
        uint8_t y = uint8_t(boss << 2);
        uint8_t i = uint8_t(ram(m, ram_index_ppu_buffer) - 0x11);
        for (int k = 0; k < 4; k++) m.ram[uint16_t(ram_ppu_buffer + i++)] = m.read(uint16_t(lbl::tbl_8FA8_colors + y++));
        ram(m, ram_000E_t007_colors_counter) = 0;
    }
    m.cpu.x = ram(m, ram_000F_t00D_save_X);
}

namespace {

// loc_8F78: the boss's colors (it becomes ram_00C1).
void boss_look(Machine& m) {
    ram(m, ram_00C1_obj_id) = obj(m, ram_obj_id, m.cpu.x);
    boss_colors(m);
}

}  // namespace

// sub_8F16 / sub_8F73: boss X's banks / colors, if its own (X as they leave it).
void own_boss_banks(Machine& m) {
    if (own_graphics(m, m.cpu.x)) boss_banks(m, m.cpu.y);
}

// sub_0x028F39: boss X's banks and colors.
void boss_banks_and_look(Machine& m) {
    boss_banks(m, obj(m, ram_obj_id, m.cpu.x));
    boss_look(m);
}

void own_boss_look(Machine& m) {
    if (own_graphics(m, m.cpu.x)) boss_look(m);
}

// sub_0x007D22 (bank $82): object x's defeated bit (by ram_0646) in ram_00F0-00F7.
void defeated_bit(Machine& m) {
    uint8_t k = obj(m, ram_obj_0646, m.cpu.x);
    ram(m, ram_000F_t001) = m.read(uint16_t(lbl::tbl_BD27_bits + k));
    m.cpu.y = m.read(uint16_t(lbl::tbl_BD47_index + k));
    m.cpu.a = rc::nz(m.cpu, uint8_t(ram(m, uint16_t(ram_00F0 + m.cpu.y)) | ram(m, ram_000F_t001)));
    ram(m, uint16_t(ram_00F0 + m.cpu.y)) = m.cpu.a;
}

}  // namespace game
