// Moving an object by its speed (bank_96.asm, sub_8001_move_object_XY_axis
// and sub_8037_move_object_X_axis).
//
// Positions and speeds are 16 bits: pixels and 1/256ths. Across, an
// object a screen away (con_obj_flag_01) comes back when X wraps the other
// way, and goes when it wraps. Registers and flags end as the original
// leaves them: A the last byte added, C, V, N, Z from that add, Y the
// sign of the X speed.
#include "game/objects.h"

#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects {

void move_object_x(Machine& m, uint8_t i) {   // sub_8037
    m.cpu.c = false;
    m.cpu.a = m.ram[ram_obj_pos_X_fr + i];
    rc::adc(m.cpu, m.ram[ram_obj_spd_X_fr + i]);
    m.ram[ram_obj_pos_X_fr + i] = m.cpu.a;
    m.cpu.a = m.ram[ram_obj_pos_X_lo + i];
    rc::adc(m.cpu, m.ram[ram_obj_spd_X_lo + i]);
    m.ram[ram_obj_pos_X_lo + i] = m.cpu.a;
}

void move_object(Machine& m, uint8_t i) {   // sub_8001
    uint8_t& flags = m.ram[ram_obj_flags + i];
    m.ram[ram_0000_t0CD_obj_flag] = flags & uint8_t(~con_obj_flag_01);
    uint8_t sign = (m.ram[ram_obj_spd_X_lo + i] & 0x80) ? 0xFF : 0x00;
    m.ram[ram_0001_t041] = sign;
    move_object_x(m, i);
    // The screen: flag 01 plus the speed's sign plus the carry out of X.
    m.cpu.a = flags & con_obj_flag_01;
    rc::adc(m.cpu, sign);
    flags = uint8_t((m.cpu.a & 0x01) | m.ram[ram_0000_t0CD_obj_flag]);
    m.cpu.c = false;
    m.cpu.a = m.ram[ram_obj_pos_Y_fr + i];
    rc::adc(m.cpu, m.ram[ram_obj_spd_Y_fr + i]);
    m.ram[ram_obj_pos_Y_fr + i] = m.cpu.a;
    m.cpu.a = m.ram[ram_obj_pos_Y_lo + i];
    rc::adc(m.cpu, m.ram[ram_obj_spd_Y_lo + i]);
    m.ram[ram_obj_pos_Y_lo + i] = m.cpu.a;
}

}  // namespace game::objects
