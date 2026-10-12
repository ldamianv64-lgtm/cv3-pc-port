// The object animation handlers (bank_FF.asm, sub_EF5C ... bra_EFB3).
//
// An object's animation: its type (ram_obj_type) picks a list of
// animation sets (tbl_EFB4_animation_data), ram_05AA_obj the set: three
// bytes, the first sprite, the frames per sprite and the end. The sprites
// are every second one from the first (ram_obj_anim_cnt counts by 2), and
// the set loops.
#include "game/objects.h"

#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects {

void set_animation_set(Machine& m, uint8_t i, uint8_t set) {   // sub_0x03EF70
    m.ram[ram_05AA_obj + i] = set;
    m.ram[ram_obj_anim_cnt + i] = 0;
    m.ram[ram_obj_anim_timer + i] = 1;
}

void prepare_animation(Machine& m, uint8_t i, uint8_t type, uint8_t set) {   // sub_0x03EF6C
    m.ram[ram_obj_type + i] = type;
    set_animation_set(m, i, set);
}

// sub_0x03EF8B_object_animation_handler: the next sprite of the set.
void next_sprite(Machine& m, uint8_t i) {
    uint8_t& timer = m.ram[ram_obj_anim_timer + i];
    uint16_t sets = uint16_t(m.read(uint16_t(lbl::tbl_EFB4_animation_data + m.ram[ram_obj_type + i])) |
                             m.read(uint16_t(lbl::tbl_EFB4_animation_data + m.ram[ram_obj_type + i] + 1)) << 8);
    m.ram[ram_0008_t000_animation_data] = uint8_t(sets);
    m.ram[ram_0008_t000_animation_data + 1] = uint8_t(sets >> 8);
    uint8_t row = uint8_t(m.ram[ram_05AA_obj + i] * 3);
    uint8_t& count = m.ram[ram_obj_anim_cnt + i];
    m.cpu.a = m.read(uint16_t(sets + row));   // the first sprite
    m.cpu.c = false;
    rc::adc(m.cpu, count);
    m.ram[ram_obj_anim_id + i] = m.cpu.a;
    timer = m.read(uint16_t(sets + uint8_t(row + 1)));
    count += 2;
    rc::cmp(m.cpu, count, m.read(uint16_t(sets + uint8_t(row + 2))));   // the end
    if (!m.cpu.c) return;
    count = 0;
}

void animate(Machine& m, uint8_t i) {   // sub_0x03EF85_object_animation_handler
    uint8_t& timer = m.ram[ram_obj_anim_timer + i];
    --timer;
    if (timer != 0) return;
    next_sprite(m, i);
}

}  // namespace game::objects
