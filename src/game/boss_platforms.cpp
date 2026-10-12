// Level object $8A (bank_98.asm $AFDA-$B2E4): the platforms of a boss
// room. Bank $84's level-object handler reaches it through the fixed bank's
// indirect jump with bank $98 mapped.
//
// A platform rises from the floor at one of 8 places (ram_obj_0634:
// tbl_B2C1_pos_X_lo), its tiles drawn into the nametable and its blocks
// into the level's collision data; it then glides out and back (ram_061D
// the way, ram_0646 which side it started on), slows to a stop over its
// place, sinks, and starts over at the next place. ram_obj_config is the
// step.
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "names/val.h"

namespace game::objects {

namespace {

uint8_t& field(Machine& m, uint16_t base, uint8_t x) { return m.ram[uint16_t(base + x)]; }

void set_speed(Machine& m, uint16_t lo, uint16_t fr, uint8_t x, uint16_t speed) {
    field(m, lo, x) = uint8_t(speed >> 8);
    field(m, fr, x) = uint8_t(speed);
}
uint16_t speed_x(Machine& m, uint8_t x) { return uint16_t(field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x)); }
void set_speed_x(Machine& m, uint8_t x, uint16_t s) { set_speed(m, ram_obj_spd_X_lo, ram_obj_spd_X_fr, x, s); }
void set_speed_y(Machine& m, uint8_t x, uint16_t s) { set_speed(m, ram_obj_spd_Y_lo, ram_obj_spd_Y_fr, x, s); }

uint8_t place(Machine& m, uint8_t x) { return field(m, ram_obj_0634, x); }

// sub_B211: the platform's tiles at its place (tbl_B2D1: the address in
// row $23xx; tbl_B2D9 the 8 tiles), or blank: two records of 4.
void draw_tiles(Machine& m, uint8_t x, bool shown) {
    uint8_t i = m.ram[ram_index_ppu_buffer];
    auto put = [&](uint8_t v) { m.ram[uint16_t(ram_ppu_buffer + i++)] = v; };   // sub_B2BC
    uint8_t tile = 0;
    for (uint8_t row = 0; row < 2; row++) {
        put(con_buf_mode_01);
        put(uint8_t((row ? 0x20 : 0x00) + m.read(uint16_t(lbl::tbl_B2D1 + place(m, x)))));
        put(0x23);
        for (int k = 0; k < 4; k++) put(shown ? m.read(uint16_t(lbl::tbl_B2D9 + tile++)) : 0x00);
        put(0xFF);
    }
    m.ram[ram_index_ppu_buffer] = i;
}

// sub_B263: its blocks in the collision data (tbl_B2C9; $66 solid), a
// byte or, when the platform straddles two, a nibble of each.
void set_blocks(Machine& m, uint8_t x, bool solid) {
    uint8_t y = m.read(uint16_t(lbl::tbl_B2C9 + place(m, x)));
    uint8_t v = solid ? 0x66 : 0x00;
    if (!((field(m, ram_obj_pos_X_lo, x) - 0x10) & 0x10)) {
        m.ram[uint16_t(ram_06E0_level_data + y)] = v;
        return;
    }
    uint8_t& a = m.ram[uint16_t(ram_06E0_level_data + y)];
    a = uint8_t((a & 0xF0) | (v & 0x0F));
    uint8_t& b = m.ram[uint16_t(ram_06E0_level_data + uint8_t(y + 0x0C))];
    b = uint8_t((b & 0x0F) | (v & 0xF0));
}

// sub_B114_get_spd_Y: the speed to glide back down or up at (tbl_B2E1_spd_Y).
uint16_t glide_speed(Machine& m, uint8_t x) {
    uint8_t k = uint8_t((place(m, x) & 0x01) << 1);
    return uint16_t(m.read(uint16_t(lbl::tbl_B2E1_spd_Y + k + 1)) << 8 | m.read(uint16_t(lbl::tbl_B2E1_spd_Y + k)));
}

// loc_B126: no vertical speed until it reaches the far side ($C8 going
// right, $38 going left), then `speed` and the next step.
void glide_to_side(Machine& m, uint8_t x, uint16_t speed) {
    set_speed_y(m, x, 0);
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    if (field(m, ram_061D_obj, x) != 0 ? px < 0xC8 : px >= 0x38) return;
    field(m, ram_obj_config, x)++;   // bra_B13A
    set_speed_y(m, x, speed);
}

// loc_B151 / loc_B17D: speed up rightward / leftward by 4/256 a frame to
// $0080 / -$0080 (then the next step); slowing the other way, the way
// turns once stopped. (sub_B1A9 drops to 0 if it wraps.)
void accelerate(Machine& m, uint8_t x, bool right) {
    uint16_t s = speed_x(m, x);
    bool turning = field(m, ram_061D_obj, x) != 0 ? !right : right;
    if (right) s = s >= 0xFFFC ? 0 : uint16_t(s + 4);
    else s = uint16_t(s - 4);
    set_speed_x(m, x, s);
    if (turning) {   // bra_B164 / bra_B190
        if (s == 0) field(m, ram_061D_obj, x) = uint8_t((field(m, ram_061D_obj, x) + 1) & 0x01);
        return;
    }
    // sub_B1F5 / sub_B1D7: at full speed?
    bool full = right ? (!(s & 0x8000) && s >= 0x0080) : ((s & 0x8000) && s < 0xFF80);
    if (!full) return;
    set_speed_x(m, x, right ? 0x0080 : 0xFF80);
    field(m, ram_obj_config, x)++;
}

}  // namespace

void boss_platform(Machine& m, uint8_t x) {
    field(m, ram_obj_066A, x) = 0;
    switch (field(m, ram_obj_config, x)) {
    case 0: {   // leaving the floor: its spot there blanked, rising
        field(m, ram_obj_0658_damage_type, x) = 0x01;
        field(m, ram_obj_0646, x) = 0;
        uint8_t px = m.read(uint16_t(lbl::tbl_B2C1_pos_X_lo + place(m, x)));
        field(m, ram_obj_pos_X_lo, x) = px;
        if (!(px & 0x80)) field(m, ram_obj_0646, x)++;   // the left half
        draw_tiles(m, x, false);
        set_blocks(m, x, false);
        field(m, ram_obj_pos_Y_lo, x) = 0xC8;
        set_speed_y(m, x, 0xFF20);
        set_speed_x(m, x, 0);
        field(m, ram_obj_config, x)++;
        field(m, ram_obj_anim_id, x) = 0x6E;
        field(m, ram_obj_type, x) = con_obj_type_0E;
        return;
    }
    case 1:   // up to line $B0, then off sideways (away from its side)
        if (field(m, ram_obj_pos_Y_lo, x) > 0xB0) return;
        set_speed_x(m, x, field(m, ram_obj_0646, x) ? 0x00E0 : 0xFF20);
        field(m, ram_obj_config, x)++;
        field(m, ram_061D_obj, x) = field(m, ram_obj_0646, x);
        return;
    case 2:
        return glide_to_side(m, x, uint16_t(-glide_speed(m, x)));
    case 3:
        return accelerate(m, x, field(m, ram_obj_0646, x) == 0);
    case 4:
        return glide_to_side(m, x, glide_speed(m, x));
    case 5:
        return accelerate(m, x, field(m, ram_obj_0646, x) != 0);
    case 6: {   // over its place again: stopped there
        set_speed_y(m, x, 0);
        uint8_t target = m.read(uint16_t(lbl::tbl_B2C1_pos_X_lo + place(m, x)));
        uint8_t px = field(m, ram_obj_pos_X_lo, x);
        uint8_t d = target >= px ? uint8_t(target - px) : uint8_t(px - target);
        if (d >= 0x02) return;
        field(m, ram_obj_pos_X_lo, x) = target;
        field(m, ram_obj_config, x)++;
        return;
    }
    case 7:   // sinking
        set_speed_y(m, x, 0x00E0);
        set_speed_x(m, x, 0);
        field(m, ram_obj_config, x)++;
        return;
    default:   // down at the floor: drawn there, solid; the next place
        if (field(m, ram_obj_pos_Y_lo, x) < 0xC8) return;
        field(m, ram_obj_pos_Y_lo, x) = 0xC8;
        draw_tiles(m, x, true);
        set_blocks(m, x, true);
        field(m, ram_obj_config, x) = 0;   // loc_B0F3
        field(m, ram_061D_obj, x) = 0;
        field(m, ram_obj_0634, x) = uint8_t((place(m, x) + 1) & 0x07);
        if (m.ram[ram_07F3] != 0x01) return;
        m.ram[ram_07F0]++;
        with_bank(m, 0x92, [x](Machine& mm) { boss_clear_object(mm, x); });   // loc_B2A9 (tbl_B2BA)
        return;
    }
}

}  // namespace game::objects
