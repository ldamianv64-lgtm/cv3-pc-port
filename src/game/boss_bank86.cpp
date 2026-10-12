// The bosses of bank $86 (bank_86.asm): their fight and intro handlers.
//
// They run with bank $86 mapped (the boss frame switches to it and back,
// as loc_0x03E63F does), so their tables read from it. Bank $92's shared
// routines are reached the original's way (tbl_99A4 through
// loc_0x03E63D / loc_0x03E651): the routine's address in $00/$01, $0E the
// bank or the argument, Y the entry's offset, bank $92 mapped meanwhile.
#include "game/boss_internal.h"

namespace game::objects::boss {

namespace {

constexpr uint8_t kBank86 = 0x86;
constexpr uint8_t kBank92 = 0x92;

// --- Into bank $92 ------------------------------------------------------------------------

// What $0E gets: the bank (the jump_1 entries), the argument (jump_2), or
// nothing (jump_2 entries without an argument).
enum class Arg { bank, value, none };

struct Far92 {
    Machine& m;
    Far92(Machine& m, uint8_t k, Arg kind, uint8_t a = 0) : m(m) {
        uint16_t at = word(m, uint16_t(lbl::tbl_99A4 + k));
        m.ram[ram_0000_t025_jmp] = uint8_t(at);
        m.ram[ram_0000_t025_jmp + 1] = uint8_t(at >> 8);
        if (kind == Arg::bank) m.ram[ram_000E_t005_subroutine_argument_A] = kBank92;
        else if (kind == Arg::value) m.ram[ram_000E_t005_subroutine_argument_A] = a;
        prg_bankswitch(m, kBank92);
    }
    ~Far92() { prg_bankswitch(m, kBank86); }
    Far92(const Far92&) = delete;
    Far92& operator=(const Far92&) = delete;
};

uint8_t random_92(Machine& m) {   // sub_9948_generate_random_number
    Far92 far(m, 0x00, Arg::bank);
    return random(m);
}

void script(Machine& m, uint8_t x, uint8_t s) {   // loc_994C
    Far92 far(m, 0x02, Arg::value, s);
    set_script(m, x, s);
}

void clear(Machine& m, uint8_t x) {   // loc_9952
    Far92 far(m, 0x04, Arg::bank);
    boss_clear_object(m, x);
}

bool death(Machine& m, uint8_t x, uint8_t stays) {   // sub_9956
    Far92 far(m, 0x06, Arg::value, stays);
    return boss_death(m, x, stays, 0x06);
}

void damage(Machine& m, uint8_t x, uint8_t offset) {   // sub_995C_deal_damage_to_boss
    Far92 far(m, 0x08, Arg::value, offset);
    boss_damage(m, x, offset);
}

void damage_part(Machine& m, uint8_t x, uint8_t offset) {   // sub_9962
    Far92 far(m, 0x0A, Arg::value, offset);
    boss_damage_part(m, x, offset);
}

Made create(Machine& m, uint8_t x, uint8_t id) {   // sub_9968
    Far92 far(m, 0x0C, Arg::value, id);
    return create_object(m, x, id, 0x0C);
}

Made create_12(Machine& m, uint8_t x, uint8_t id) {   // sub_996E
    Far92 far(m, 0x0E, Arg::value, id);
    return create_object_12(m, x, id, 0x0E);
}

void parts_02(Machine& m, uint8_t x) {   // loc_9974
    Far92 far(m, 0x10, Arg::bank);
    make_parts_02(m, x);
}

void points(Machine& m, uint8_t x, uint8_t thousands) {   // sub_9978_add_points_to_score
    Far92 far(m, 0x12, Arg::value, thousands);
    add_points(m, x, thousands);
}

void clink_92(Machine& m, uint8_t x) {   // sub_997E
    Far92 far(m, 0x14, Arg::none);
    clink(m, x);
}

void side_92(Machine& m, uint8_t x) {   // sub_999C
    Far92 far(m, 0x16, Arg::none);
    player_side(m, x);
}

void reset_92(Machine& m, uint8_t x) {   // sub_99A0 (bank $92's sub_B562)
    Far92 far(m, 0x18, Arg::none);
    field(m, ram_obj_config, x) = 0;
    field(m, ram_061D_obj, x) = 0;
    field(m, ram_obj_0634, x) = 0;
}

// loc_0x03FF50: speed $05 the way `way` (bank $92's sub_0x02597D).
void speed_way(Machine& m, uint8_t x, uint8_t way) {
    prg_bankswitch(m, kBank92);
    speed_toward(m, x, way);
    prg_bankswitch(m, kBank86);
}

// --- Bank $86's own helpers ---------------------------------------------------------------

void clear_speed(Machine& m, uint8_t x) {   // sub_0x03FED8_clear_XY_speed
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
}

// sub_0x03FEE7_clear_object_speed_and_data.
void clear_data(Machine& m, uint8_t x) {
    clear_speed(m, x);
    for (uint16_t f : {ram_obj_hp, ram_obj_068E, ram_obj_spr_A, ram_obj_flags, ram_obj_066A, ram_obj_stun_timer, ram_obj_pos_X_fr,
                       ram_obj_pos_Y_fr, ram_obj_ai_subscript, ram_05D8_t007, ram_obj_ai_script, ram_obj_config, ram_061D_obj,
                       ram_obj_0634, ram_obj_0646})
        field(m, f, x) = 0;
}

uint8_t distance(uint8_t a, uint8_t b) { return a >= b ? uint8_t(a - b) : uint8_t(b - a); }
uint8_t clamp(uint8_t v, uint8_t lo, uint8_t hi) { return v < lo ? lo : v > hi ? hi : v; }
bool on_screen(Machine& m, uint8_t x, uint8_t top) {
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    uint8_t py = field(m, ram_obj_pos_Y_lo, x);
    return px >= 0x08 && px < 0xF8 && py >= top && py < 0xF8;
}

void touch_damage(Machine& m, uint8_t x) {   // sub_993B
    field(m, ram_obj_0658_damage_type, x) = m.ram[ram_quest] ? 0x30 : 0x20;
}

template <class F>
void call_bank(Machine& m, uint8_t x, F f) {   // a routine elsewhere with X = x
    call_x(m, x, f);
}

// sub_FF60: bank $9A's blank gear row, bank $86 after.
void blank_row_far(Machine& m) { in_bank_then(m, 0x9A, gear_blank_row, 0x86); }

// --- 08: Death? the skull-head rising from the floor (with its body parts) ----------------

void fight_08(Machine& m, uint8_t x) {   // ofs_042_0x00C014_08
    if (m.ram[ram_0078_flag] == 0) {
        field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_not_visible;
        return;
    }
    field(m, ram_05D8_t005_timer, x) = 0;
    m.ram[ram_07F3] &= 0x7F;
    field(m, ram_obj_flags, x) = con_obj_flag_40;
}

// sub_83CD: a body part (object 08, config 80) under it.
uint8_t make_part_08(Machine& m, uint8_t x) {
    uint8_t y = create_12(m, x, 0x08).y;
    field(m, ram_obj_0646, y) = field(m, ram_obj_0646, x);
    field(m, ram_obj_config, y) = 0x80;
    field(m, ram_obj_spd_X_lo, y) = 0;   // sub_84BB_clear_speed
    field(m, ram_obj_spd_X_fr, y) = 0;
    field(m, ram_obj_spd_Y_lo, y) = 0;
    field(m, ram_obj_spd_Y_fr, y) = 0;
    field(m, ram_obj_facing, y) = field(m, ram_obj_facing, x);
    return y;
}

// sub_83E7: how far above its floor (tbl_83C0 by its parts).
uint8_t height_08(Machine& m, uint8_t x) {
    m.ram[ram_0000_t0C0] = m.read(uint16_t(lbl::tbl_83C0 + field(m, ram_061D_obj, x)));
    return uint8_t(uint8_t(0xC0 - m.ram[ram_0000_t0C0]) - field(m, ram_obj_pos_Y_lo, x));
}

// sub_8319: its fire (object 1C) above.
void fire_08(Machine& m, uint8_t x) {
    Made made = create_12(m, x, 0x1C);
    if (!made.found) return;
    field(m, ram_obj_flags, made.y) = con_obj_flag_10;
    field(m, ram_obj_pos_Y_lo, made.y) = uint8_t(field(m, ram_obj_pos_Y_lo, made.y) - 0x10);
}

// sub_84E7: an X not taken by another of them (tbl_83F9 in turn).
uint8_t free_column(Machine& m, uint8_t x, uint8_t px) {
    m.ram[ram_0000_t0C1_pos_X_lo] = px;
    m.ram[ram_0001_t040_object_index] = x;
    for (uint8_t i = 0x01; i < 0x0D; i++) {
        if (i == x || field(m, ram_obj_id, i) != 0x08 || (field(m, ram_obj_config, i) & 0x80)) continue;
        if (m.ram[ram_0000_t0C1_pos_X_lo] != field(m, ram_obj_pos_X_lo, i)) break;
        m.ram[ram_0003_t01D]++;
        return m.read(uint16_t(lbl::tbl_83F9_pos_X_lo + (m.ram[ram_0003_t01D] & 0x03)));
    }
    return m.ram[ram_0000_t0C1_pos_X_lo];
}

void part_08(Machine& m, uint8_t x);

void intro_08(Machine& m, uint8_t x) {   // ofs_063_0x00C031_08
    m.ram[ram_00BA] = 0x08;
    m.ram[ram_00BB_table_index] = 0x06;
    touch_damage(m, x);
    if (field(m, ram_obj_config, x) & 0x80) return part_08(m, x);
    if ((m.ram[ram_07F1] & 0x0C) == 0x0C) {   // both beaten
        points(m, x, 0x50);
        m.ram[ram_07F3] = 0x02;
        death(m, x, 0x00);
        return clear(m, x);
    }
    uint8_t which = field(m, ram_obj_0646, x);
    m.ram[ram_0000_tFF6_useless] = m.read(uint16_t(lbl::tbl_8138 + which));
    if (m.ram[ram_0000_tFF6_useless] & m.ram[ram_07F1]) return clear(m, x);
    if (((which + 1) & m.ram[ram_07F1]) != 0) {   // its body falling apart
        if (field(m, ram_061D_obj, x) != 0) {
            if (field(m, ram_05D8_t004, x) >= 0x20) {
                uint8_t k = uint8_t(which * 2);
                m.ram[ram_07ED + k] = 0xFE;
                m.ram[ram_07EE + k] = field(m, ram_061D_obj, x);
                field(m, ram_061D_obj, x)--;
                field(m, ram_05D8_t004, x) = 0;
            }
            field(m, ram_05D8_t004, x)++;
            return;
        }
        uint8_t s = script_of(m, x);
        uint8_t mine = uint8_t(0x35 + which);
        if (s < 0x35) return script(m, x, mine);
        m.ram[ram_0000_t0BF] = s;
        if (mine == s && field(m, ram_obj_ai_subscript, x) == 0x01 && field(m, ram_obj_pos_Y_lo, x) >= 0xC0) {
            field(m, ram_obj_ai_subscript, x)++;
            return clear_speed(m, x);
        }
        if (field(m, ram_obj_ai_subscript, x) == 0x11) m.ram[ram_07F1] |= m.read(uint16_t(lbl::tbl_8138 + which));
        return;
    }
    bool carry = field(m, ram_061D_obj, x) >= 0x02;   // (the carry the second quest's pick adds in)
    if (carry) {
        uint8_t before = m.ram[ram_hp_boss];
        bool hit = field(m, ram_obj_066A, x) & 0xF0;
        damage_part(m, x, 0x01);
        if (hit) carry = before >= m.ram[ram_0000_t087_damage_amount];
    }
    field(m, ram_obj_066A, x) = 0;
    if (field(m, ram_obj_hp, x) == 0) {   // beaten: the body parts fall
        play_sound(m, con_dmc_boss_death);
        m.ram[ram_07F1] |= uint8_t(which + 1);
        clear_speed(m, x);
        m.ram[ram_0009_t01D] = field(m, ram_061D_obj, x);
        do {
            uint8_t y = make_part_08(m, x);
            field(m, ram_obj_flags, y) = con_obj_flag_10;
            field(m, ram_061D_obj, y) = m.ram[ram_0009_t01D];
            field(m, ram_obj_0634, y) = x;
            m.ram[ram_0008_t068] = y;
            uint8_t up = m.read(uint16_t(lbl::tbl_83C0 + m.ram[ram_0009_t01D]));
            field(m, ram_obj_pos_Y_lo, y) = uint8_t(up + field(m, ram_obj_pos_Y_lo, x));
        } while (--m.ram[ram_0009_t01D] != 0x01);
        return;
    }
    uint8_t phase = field(m, ram_obj_config, x);
    if (phase == 0) {   // under the floor: picking where to rise
        field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_not_visible;
        if (field(m, ram_05D8_t005_timer, x) != 0) {
            field(m, ram_05D8_t005_timer, x)--;
            return;
        }
        uint8_t k;
        if (m.ram[ram_quest] == 0) {
            uint8_t i = (field(m, ram_obj_0634, x) + which) & 0x0F;
            k = m.read(uint16_t(lbl::tbl_81D6_1st_quest + i));
        } else {
            unsigned sum = m.ram[ram_random] + field(m, ram_obj_0634, x) + (carry ? 1 : 0);
            sum = (sum & 0xFF) + which + (sum >> 8);
            k = m.read(uint16_t(lbl::tbl_81C6_2nd_quest + (sum & 0x0F)));
        }
        m.ram[ram_0003_t01D] = k;
        field(m, ram_obj_pos_X_lo, x) = free_column(m, x, m.read(uint16_t(lbl::tbl_83F9_pos_X_lo + k)));
        field(m, ram_obj_pos_Y_lo, x) = 0xC0;
        clear_speed(m, x);
        field(m, ram_obj_spd_Y_lo, x) = 0xFE;
        play_sound(m, con_sfx_30);
        field(m, ram_obj_config, x)++;
        field(m, ram_061D_obj, x) = 0;
        field(m, ram_obj_0634, x) = (field(m, ram_obj_0634, x) + 1) & 0x07;
        uint8_t k2 = uint8_t(which * 2);
        m.ram[ram_07EE + k2] = 0;
        m.ram[ram_07ED + k2] = 0;
        field(m, ram_obj_facing, x) = m.ram[ram_plr_pos_X_lo] >= field(m, ram_obj_pos_X_lo, x) ? 0x00 : 0x01;
        fire_08(m, x);
        return prepare_animation(m, x, con_obj_type_10, 0x08);
    }
    if (phase == 0x01) {   // rising, the body parts coming out under it
        field(m, ram_obj_flags, x) = con_obj_flag_40;
        uint8_t top = m.read(uint16_t(lbl::tbl_83FD + uint8_t(field(m, ram_obj_0634, x) + which)));
        if (top >= field(m, ram_obj_pos_Y_lo, x)) {
            field(m, ram_obj_pos_Y_lo, x) = top;
            field(m, ram_obj_config, x)++;
            field(m, ram_05D8_t006_timer, x) = 0x20;
            return;
        }
        if (height_08(m, x) >= 0x0E && ++field(m, ram_061D_obj, x) < 0x02) {
            uint8_t y = make_part_08(m, x);
            field(m, ram_obj_flags, y) = 0;
            field(m, ram_061D_obj, y) = field(m, ram_061D_obj, x);
            field(m, ram_obj_0634, y) = x;
            field(m, ram_obj_pos_Y_lo, y) = uint8_t(field(m, ram_obj_pos_Y_lo, y) + 0x10);
        }
        uint8_t py = field(m, ram_obj_pos_Y_lo, x);
        return prepare_animation(m, x, con_obj_type_10, py >= 0xA8 ? 0x08 : py >= 0xA0 ? 0x09 : 0x0A);
    }
    if (phase == 0x02) {   // up: breathing fire (two flames)
        if (field(m, ram_05D8_t006_timer, x) != 0) {
            field(m, ram_05D8_t006_timer, x)--;
            clear_speed(m, x);
            m.ram[ram_0012_tFFF_useless] = 0;
            return;
        }
        m.ram[ram_0012_t007_loop_counter] = 0;
        do {
            Made made = create_12(m, x, 0x1B);
            if (!made.found) break;
            uint8_t y = made.y;
            field(m, ram_obj_flags, y) = con_obj_flag_08 | con_obj_flag_20;
            field(m, ram_obj_anim_id, y) = 0x52;
            field(m, ram_obj_ai_script, y) = 0xA2;
            field(m, ram_05D8_obj, y) = 0x01;
            field(m, ram_obj_type, y) = con_obj_type_14;
            field(m, ram_obj_ai_subscript, y) = 0;
            field(m, ram_obj_pos_Y_lo, y) = uint8_t(field(m, ram_obj_pos_Y_lo, y) - 0x0C);
            m.ram[ram_0011_t011_pos_X_lo] = field(m, ram_obj_facing, x) ? 0xF0 : 0x10;
            field(m, ram_obj_facing, y) = field(m, ram_obj_facing, x);
            field(m, ram_obj_pos_X_lo, y) = uint8_t(field(m, ram_obj_pos_X_lo, y) + m.ram[ram_0011_t011_pos_X_lo]);
            field(m, ram_obj_0634, y) = field(m, ram_obj_pos_X_lo, y);
            field(m, ram_obj_spd_X_lo, y) = 0;
            field(m, ram_obj_spd_X_fr, y) = 0;
            field(m, ram_obj_spd_Y_lo, y) = 0;
            field(m, ram_obj_spd_Y_fr, y) = 0;
            m.ram[ram_0017_t005] = m.ram[ram_0012_t007_loop_counter] ? 0x08 : 0x00;
            field(m, ram_obj_config, y) = m.ram[ram_0017_t005];
        } while (++m.ram[ram_0012_t007_loop_counter] < 0x02);
        field(m, ram_obj_config, x)++;
        field(m, ram_05D8_t004, x) = 0x58;
        play_sound(m, con_sfx_24);
        return prepare_animation(m, x, con_obj_type_10, 0x0B);
    }
    if (phase == 0x03) {   // then sinking back
        if (field(m, ram_05D8_t004, x) != 0) {
            field(m, ram_05D8_t004, x)--;
            return;
        }
        field(m, ram_obj_config, x)++;
        clear_speed(m, x);
        field(m, ram_obj_spd_Y_lo, x) = 0x02;
        return prepare_animation(m, x, con_obj_type_10, 0x0A);
    }
    if (field(m, ram_obj_pos_Y_lo, x) >= 0xC0) {   // under again
        play_sound(m, con_sfx_31);
        clear_speed(m, x);
        field(m, ram_obj_config, x) = 0;
        unsigned sum = m.ram[ram_random] + which + (m.cpu.c ? 1 : 0);   // (play_sound's carry)
        field(m, ram_05D8_t005_timer, x) = m.read(uint16_t(lbl::tbl_8406 + (sum & 0x0F)));
        return fire_08(m, x);
    }
    if (height_08(m, x) >= 0x02) return;   // the body parts going back in
    uint8_t k = uint8_t(which * 2);
    m.ram[ram_07EE + k] = field(m, ram_061D_obj, x);
    field(m, ram_061D_obj, x)--;
    m.ram[ram_07ED + k] = 0xFF;
}

// loc_834A: a body part: under the one above; falling when it breaks off.
void part_08(Machine& m, uint8_t x) {
    clink_92(m, x);
    uint8_t k = uint8_t(field(m, ram_obj_0646, x) * 2);
    if (field(m, ram_061D_obj, x) == m.ram[ram_07EE + k] && m.ram[ram_07ED + k] != 0) {
        if (m.ram[ram_07ED + k] != 0xFE) return clear(m, x);
        if (script_of(m, x) != 0x34) {   // bra_8392_FE: falling
            field(m, ram_obj_flags, x) = con_obj_flag_40;
            prepare_animation(m, x, con_obj_type_10, 0x0D);
            return script(m, x, 0x34);
        }
        if (field(m, ram_obj_ai_subscript, x) != 0x01 || field(m, ram_obj_pos_Y_lo, x) < 0xC0) return;
        field(m, ram_obj_ai_subscript, x)++;
        return clear_speed(m, x);
    }
    uint8_t parent = field(m, ram_obj_0634, x);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(m.read(uint16_t(lbl::tbl_83C0 + field(m, ram_061D_obj, x))) + field(m, ram_obj_pos_Y_lo, parent));
    if (((field(m, ram_obj_0646, x) + 1) & m.ram[ram_07F1]) != 0) return prepare_animation(m, x, con_obj_type_10, 0x0C);
    prepare_animation(m, x, con_obj_type_10, m.read(uint16_t(lbl::tbl_83C7 + field(m, ram_061D_obj, parent))));
}

// --- 1B / 1C: its fire, and a fireball ------------------------------------------------------

// sub_8461: the flame's next frame every 4 (tbl_84A5 / tbl_84AC by step).
bool flame_step(Machine& m, uint8_t x) {
    if (--field(m, ram_05D8_obj, x) != 0) return false;
    uint8_t step = field(m, ram_obj_config, x);
    field(m, ram_05D8_obj, x) = 0x04;
    uint8_t dx = m.read(uint16_t(lbl::tbl_84AC_pos_X_lo + step));   // sub_848A
    if (field(m, ram_obj_facing, x) == 0)
        field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_0634, x) + dx);
    else
        field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_0634, x) - dx);
    if (step < 0x08) field(m, ram_obj_anim_id, x) = m.read(uint16_t(lbl::tbl_84A5 + step));
    field(m, ram_obj_flags, x) = step < 0x07 ? con_obj_flag_20 : con_obj_flag_08 | con_obj_flag_20;
    return true;
}

void intro_1B(Machine& m, uint8_t x) {   // ofs_063_0x00C426_1B_dragon_breathes_fire
    uint8_t k = field(m, ram_obj_config, x);
    if (k >= 0x08) k = uint8_t(k - 0x08);
    switch (k) {
    case 0:
        touch_damage(m, x);
        [[fallthrough]];
    case 1:
    case 2:
    case 4:
    case 6:
        if (flame_step(m, x)) field(m, ram_obj_config, x)++;
        return;
    case 3:
        if (!flame_step(m, x)) return;
        field(m, ram_061D_obj, x) = 0x05;
        field(m, ram_obj_config, x)++;
        return;
    case 5:
        if (!flame_step(m, x)) return;
        if (--field(m, ram_061D_obj, x) == 0)
            field(m, ram_obj_config, x)++;
        else
            field(m, ram_obj_config, x)--;
        return;
    default:   // 7
        if (--field(m, ram_05D8_obj, x) == 0) clear(m, x);
    }
}

void intro_1C(Machine& m, uint8_t x) {   // ofs_063_0x00C4DA_1C
    if (script_of(m, x) != 0) {
        if (field(m, ram_obj_ai_subscript, x) == 0x0F) clear(m, x);
        return;
    }
    prepare_animation(m, x, con_obj_type_0A, 0x43);
    script(m, x, 0x25);
}

// --- 09: the doors / the stage's mini bosses in turn (ram_07EE: 0 the 0E,
// 1 the 02, 2 the 09 itself, 3 the Ship's) ------------------------------------------------

// sub_87BF: spawner object $11 + A here (bank $94's loader).
void load_object(Machine& m, uint8_t x, uint8_t k) {
    m.ram[ram_0002_tFFF_useless] = x;
    m.ram[ram_00C1_obj_id] = uint8_t(k + 0x11);
    call_bank(m, x, [](Machine& mm) { with_bank(mm, 0x94, boss_colors); });   // sub_E61E
}

uint8_t room_index(Machine& m) {   // sub_88C7
    return uint8_t((m.ram[ram_blk_id_hi] == 0x03 ? 0x00 : 0x02) + m.ram[ram_07EE]);
}

void write_chr(Machine& m, uint8_t x) { call_bank(m, x, chr_sprite_banks); }

// sub_87C9: the 09 coming down and walking to its place (tbl_88DC / 88E6
// by room), then down off the floor's top (tbl_88EB). C: done.
bool walk_in(Machine& m, uint8_t x) {
    uint8_t phase = field(m, ram_obj_config, x);
    if (phase == 0) {
        m.ram[ram_chr_bank_5122] = con__chr_bank + 0x26;
        m.ram[ram_chr_bank_5123] = con__chr_bank + 0x29;
        write_chr(m, x);
        field(m, ram_061D_obj, x) = 0;
        field(m, ram_obj_flags, x) = con_obj_flag_40;
        prepare_animation(m, x, con_obj_type_10, 0x39);
        field(m, ram_obj_config, x)++;
        return false;
    }
    if (phase == 0x01) {
        if (field(m, ram_obj_pos_Y_lo, x) < 0x70) {
            field(m, ram_061D_obj, x) = 0;
            field(m, ram_obj_config, x)++;
            return false;
        }
        clear_speed(m, x);
        field(m, ram_obj_spd_Y_lo, x) = 0xFF;
        field(m, ram_obj_spd_Y_fr, x) = 0x80;
        return false;
    }
    if (phase == 0x02) {
        m.ram[ram_0000_t0C2_flag] = 0;
        uint8_t leg = field(m, ram_061D_obj, x);
        if (leg == 0x02) {
            field(m, ram_obj_ai_script, x) = 0x80;
            field(m, ram_obj_config, x)++;
            return false;
        }
        uint8_t k = uint8_t((room_index(m) << 1) + leg);
        uint8_t target = m.read(uint16_t(lbl::tbl_88DC + k));
        if (target == 0xFF) target = m.read(uint16_t(lbl::tbl_88E6 + room_index(m)));
        uint8_t d = uint8_t(target - field(m, ram_obj_pos_X_lo, x));
        if (target < field(m, ram_obj_pos_X_lo, x)) {
            d = uint8_t(-d);
            m.ram[ram_0000_t0C2_flag]++;
        }
        if (d < 0x02) {
            field(m, ram_061D_obj, x)++;
            field(m, ram_obj_ai_script, x) = 0;
            return false;
        }
        field(m, ram_obj_spd_X_lo, x) = 0x00;
        field(m, ram_obj_spd_X_fr, x) = 0x80;
        if (m.ram[ram_0000_t0C2_flag]) {
            field(m, ram_obj_spd_X_lo, x) = 0xFF;
            field(m, ram_obj_spd_X_fr, x) = 0x80;
        }
        field(m, ram_obj_spd_Y_lo, x) = 0;
        field(m, ram_obj_spd_Y_fr, x) = 0;
        field(m, ram_obj_ai_script, x) = 0x50 | 0x80;
        return false;
    }
    uint8_t floor = m.read(uint16_t(lbl::tbl_88EB + room_index(m)));
    if (floor < field(m, ram_obj_pos_Y_lo, x)) {
        reset_92(m, x);
        field(m, ram_obj_0646, x) = 0;
        clear_speed(m, x);
        return true;
    }
    if (field(m, ram_obj_pos_Y_lo, x) >= 0x98) field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_40 | con_obj_flag_not_visible;
    if (field(m, ram_obj_pos_Y_lo, x) >= 0x80) field(m, ram_obj_spr_A, x) = 0x21;
    clear_speed(m, x);
    field(m, ram_obj_spd_Y_lo, x) = 0x01;
    return false;
}

// sub_8956 / sub_8987: the door's tiles (tbl_89CA, 4 columns of 8) for
// step $04 queued.
void door_tiles(Machine& m, uint8_t x) {
    uint8_t k = uint8_t(room_index(m) << 1);
    m.ram[ram_ppu_address_lo] = m.read(uint16_t(lbl::tbl_8A2A_ppu_address + k));
    uint8_t page = ((m.ram[ram_cam_pos_hi] & 0x01) ^ m.ram[ram_0075]) ? 0x04 : 0x00;
    m.ram[ram_ppu_address_hi] = page | m.read(uint16_t(lbl::tbl_8A2A_ppu_address + k + 1));
    m.ram[ram_0016_t00F_loop_counter] = 0;
    do {
        open_record(m, con_buf_mode_02);
        uint8_t y = uint8_t((m.ram[ram_0016_t00F_loop_counter] << 3) + m.read(uint16_t(lbl::tbl_89C7_offset + m.ram[ram_0004_t021_table_index])));
        m.ram[ram_0015_t00B_loop_counter] = 0x08;
        do {
            write_byte_to_buffer_at(m, m.cpu.x, m.read(uint16_t(lbl::tbl_89CA_tiles + y)));
            y++;
        } while (--m.ram[ram_0015_t00B_loop_counter] != 0);
        if (++m.ram[ram_ppu_address_lo] == 0) m.ram[ram_ppu_address_hi]++;
        write_byte_to_buffer_at(m, m.cpu.x, 0xFF);
    } while (++m.ram[ram_0016_t00F_loop_counter] != 0x04);
    field(m, ram_05D8_obj, x) = 0x04;
    field(m, ram_obj_config, x)++;
}

// sub_88F0: the door opening (3 steps, 4 frames apart). C: open.
bool open_door(Machine& m, uint8_t x) {
    uint8_t phase = field(m, ram_obj_config, x) & 0x7F;
    if (phase == 0) {
        field(m, ram_05D8_obj, x) = 0x08;
        m.ram[ram_chr_bank______5129] = con__chr_bank + 0x51;
        uint8_t k = uint8_t(m.ram[ram_07EE] << 1);
        m.ram[ram_chr_bank_5122] = m.read(uint16_t(lbl::tbl_89C1_chr_bank + k));
        m.ram[ram_chr_bank_5123] = m.read(uint16_t(lbl::tbl_89C1_chr_bank + k + 1));
        write_chr(m, x);
        field(m, ram_obj_config, x)++;
        return false;
    }
    if (--field(m, ram_05D8_obj, x) != 0) return false;
    if (phase == 0x01) field(m, ram_obj_flags, x) = con_obj_flag_40;
    m.ram[ram_0004_t021_table_index] = phase >= 0x02 ? (phase == 0x02 ? 0x01 : 0x02) : 0x00;
    door_tiles(m, x);
    if (phase < 0x03) return false;
    field(m, ram_obj_config, x) = 0;
    return true;
}

void reset_09(Machine& m, uint8_t x) {   // sub_8676
    field(m, ram_obj_config, x) = 0;
    field(m, ram_061D_obj, x) = 0;
}

void fight_09(Machine& m, uint8_t x) {   // ofs_042_0x00C52A_09
    if (m.ram[ram_0078_flag] == 0) {
        if (field(m, ram_061D_obj, x) != 0) return;
        uint8_t stage = m.ram[ram_blk_id_hi];
        if (stage != 0x03) field(m, ram_obj_pos_Y_lo, x) = stage == 0x0A ? 0x30 : 0x50;   // Mountain Range
        field(m, ram_061D_obj, x)++;
        return prepare_animation(m, x, con_obj_type_10, 0x39);
    }
    uint8_t room = m.ram[ram_07EE];
    if (room == 0) {   // loc_86D0: the 0E next
        if (!(field(m, ram_obj_config, x) & 0x80) && !walk_in(m, x)) return;
        if (field(m, ram_061D_obj, x) == 0) {
            field(m, ram_obj_config, x) = 0x80;
            prepare_animation(m, x, con_obj_type_10, 0x3B);
            field(m, ram_061D_obj, x)++;
            return;
        }
        if (!open_door(m, x)) return;
        m.ram[ram_07F3] &= 0x7F;
        reset_09(m, x);
        field(m, ram_obj_id, x) = 0x0E;
        uint8_t y = create(m, x, 0x0E).y;
        m.ram[ram_hp_boss] = 0x40;
        field(m, ram_obj_flags, y) = con_obj_flag_40;
        field(m, ram_obj_hp, y) = 0x20;
        field(m, ram_obj_hp, x) = 0x20;
        field(m, ram_obj_config, y) = 0x01;
        clear_speed(m, x);
        m.ram[ram_0017_t014_save_X] = x;
        prepare_animation(m, y, con_obj_type_10, 0x3B);
        field(m, ram_obj_spr_A, x) = 0;
        m.ram[ram_07F1] = 0;
        return;
    }
    if (room == 0x01) {   // loc_867F: the 02 next
        if (!(field(m, ram_obj_config, x) & 0x80) && !walk_in(m, x)) return;
        if (field(m, ram_061D_obj, x) == 0) {
            field(m, ram_obj_config, x) = 0x80;
            prepare_animation(m, x, con_obj_type_0A, 0x06);
            if (m.ram[ram_blk_id_hi] == 0x03) play_sound(m, con_sfx_door);
            field(m, ram_061D_obj, x)++;
            return;
        }
        if (!open_door(m, x)) return;
        m.ram[ram_07F3] &= 0x7F;
        reset_09(m, x);
        field(m, ram_obj_id, x) = 0x02;
        m.ram[ram_hp_boss] = 0x40;
        field(m, ram_obj_hp, x) = 0x40;
        field(m, ram_obj_spr_A, x) = 0;
        return parts_02(m, x);
    }
    if (m.ram[ram_blk_id_hi] != 0x03 && room != 0x03) {   // loc_8627: itself
        if (m.ram[ram_07EF] == 0) {
            if (!(field(m, ram_obj_config, x) & 0x80) && !walk_in(m, x)) return;
            if (field(m, ram_061D_obj, x) == 0) {
                field(m, ram_obj_config, x) = 0x80;
                prepare_animation(m, x, con_obj_type_10, 0x2B);
                load_object(m, x, 0x00);
                field(m, ram_061D_obj, x)++;
                return;
            }
            if (!open_door(m, x)) return;
            reset_09(m, x);
            m.ram[ram_hp_boss] = 0x40;
            field(m, ram_obj_hp, x) = 0x40;
            field(m, ram_obj_spr_A, x) = 0;
            m.ram[ram_07EF]++;
            m.ram[ram_07F3] &= 0x80;
            return;
        }
        uint8_t phase = field(m, ram_obj_config, x);   // loc_875E: three objects loaded in turn
        if (phase == 0) {
            load_object(m, x, field(m, ram_061D_obj, x));
            field(m, ram_061D_obj, x) = 0;
            field(m, ram_05D8_obj, x) = 0x04;
            field(m, ram_obj_config, x)++;
            return;
        }
        if (phase == 0x01) {
            field(m, ram_obj_flags, x) = con_obj_flag_40;
            if (--field(m, ram_05D8_obj, x) != 0) return;
            load_object(m, x, field(m, ram_061D_obj, x));
            if (++field(m, ram_061D_obj, x) == 0x03)
                field(m, ram_obj_config, x)++;
            else
                field(m, ram_05D8_obj, x) = 0x04;
            return;
        }
        if (phase == 0x02) {
            prepare_animation(m, x, con_obj_type_10, 0x2B);
            script(m, x, 0x4A);
            field(m, ram_obj_config, x)++;
            return;
        }
        if (script_of(m, x) != 0) return;
        m.ram[ram_07F3] &= 0x7F;
        return reset_09(m, x);
    }
    field(m, ram_obj_flags, x) = con_obj_flag_40;   // bra_855E: the Ship's: rising, then splitting into 7
    uint8_t phase = field(m, ram_obj_config, x);
    if (phase == 0) {
        prepare_animation(m, x, con_obj_type_10, 0x39);
        m.ram[ram_chr_bank_5122] = con__chr_bank + 0x26;
        m.ram[ram_chr_bank_5123] = con__chr_bank + 0x29;
        write_chr(m, x);
        field(m, ram_obj_config, x)++;
        field(m, ram_05D8_obj, x) = 0x40;
        return clear_speed(m, x);
    }
    if (phase == 0x01) {
        if (field(m, ram_05D8_obj, x) != 0) {
            field(m, ram_05D8_obj, x)--;
            return;
        }
        if (field(m, ram_obj_pos_Y_lo, x) >= 0x70) {
            clear_speed(m, x);
            field(m, ram_obj_spd_Y_lo, x) = 0xFE;
            return prepare_animation(m, x, con_obj_type_10, 0x47);
        }
        field(m, ram_obj_config, x)++;
        field(m, ram_obj_spd_Y_lo, x) = 0;
        field(m, ram_obj_spd_Y_fr, x) = 0;
        m.ram[ram_0017_t013] = 0x07;
        do {
            uint8_t y = create(m, x, 0x09).y;
            field(m, ram_061D_obj, y) = m.ram[ram_0017_t013];
            field(m, ram_obj_stun_timer, y) = uint8_t(m.ram[ram_0017_t013] << 2);
            field(m, ram_obj_config, y) = 0x02;
        } while (--m.ram[ram_0017_t013] != 0);
        field(m, ram_061D_obj, x) = 0;
        field(m, ram_obj_stun_timer, x) = 0;
        return play_sound(m, con_sfx_43);
    }
    if (script_of(m, x) != 0x5A) {
        prepare_animation(m, x, con_obj_type_10, 0x3A);
        return script(m, x, 0xDA);
    }
    if (on_screen(m, x, 0x28)) return;
    clear(m, x);
    for (uint8_t y = 0x0D; y != 0; y--)
        if (field(m, ram_obj_id, y) != 0) return;
    field(m, ram_obj_id, x) = 0x09;   // the last one off screen: beaten
    m.ram[ram_07F3] = 0x02;
    death(m, x, 0x02);
    field(m, ram_obj_id, x) = 0;
}

// --- 0E / 27: the Ship's pirate skeleton? and its thrown objects ------------------------------

void throw_27(Machine& m, uint8_t x) {   // sub_8B95
    uint8_t y = create(m, x, 0x27).y;
    field(m, ram_obj_flags, y) = con_obj_flag_40;
    field(m, ram_obj_ai_script, y) = 0x80;
    field(m, ram_obj_stun_timer, y) = field(m, ram_obj_facing, x) ? 0x0C : 0x04;
    field(m, ram_obj_facing, y) = field(m, ram_obj_facing, x);
    m.ram[ram_0000_t116_pos_Y_lo] = (field(m, ram_061D_obj, x) & 0x02) ? 0x0C : 0xF8;
    field(m, ram_obj_pos_Y_lo, y) = uint8_t(field(m, ram_obj_pos_Y_lo, y) + m.ram[ram_0000_t116_pos_Y_lo]);
}

void next_point(Machine& m, uint8_t x) {   // sub_8BD2
    field(m, ram_061D_obj, x) = (field(m, ram_061D_obj, x) + 1) & 0x0F;
}

void intro_0E(Machine& m, uint8_t x) {   // ofs_063_0x00CA4F_0E
    touch_damage(m, x);
    damage_part(m, x, m.ram[ram_blk_id_hi] == 0x03 ? 0x03 : 0x04);
    if (field(m, ram_obj_hp, x) == 0) {
        field(m, ram_obj_066A, x) = 0;
        field(m, ram_obj_0658_damage_type, x) = 0;
        if (script_of(m, x) != 0x59) {
            play_sound(m, con_sfx_destroy_candle);
            field(m, ram_obj_flags, x) = con_obj_flag_40;
            prepare_animation(m, x, con_obj_type_10, 0x3F);
            return script(m, x, 0x59 | 0x80);
        }
        if (field(m, ram_obj_ai_subscript, x) != 0x0B) return;
        if (m.ram[ram_hp_boss] == 0 && m.ram[ram_07F1] != 0) {   // both gone: the 09's turn
            points(m, x, 0x30);
            prepare_animation(m, x, con_obj_type_10, 0x39);
            m.ram[ram_07EE]++;
            field(m, ram_obj_id, x) = 0x09;
            m.ram[ram_07F1] = 0;
            field(m, ram_obj_ai_script, x) = 0;
            field(m, ram_obj_ai_subscript, x) = 0;
            reset_92(m, x);
            field(m, ram_obj_0646, x) = 0;
            m.ram[ram_07F3] |= 0x80;
            return;
        }
        m.ram[ram_07F1] = 0x01;
        return clear(m, x);
    }
    if (field(m, ram_obj_0646, x) == 0) {
        throw_27(m, x);
        field(m, ram_obj_0646, x) = 0x60;
    }
    field(m, ram_obj_0646, x)--;
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    if (field(m, ram_obj_config, x) & 0x80) {   // bra_8B42: along its list of points (tbl_8BDE)
        if (field(m, ram_obj_0634, x) != 0) {   // waiting
            if (--field(m, ram_obj_0634, x) == 0) {
                field(m, ram_obj_flags, x) = con_obj_flag_40;
                next_point(m, x);
            }
            field(m, ram_obj_facing, x) = m.ram[ram_plr_pos_X_lo] >= field(m, ram_obj_pos_X_lo, x) ? 0x00 : 0x01;
            return;
        }
        uint16_t list = word(m, uint16_t(lbl::tbl_8BDE_pos_X_lo + uint8_t((field(m, ram_obj_config, x) & 0x7F) * 2)));
        m.ram[ram_0000_t013_pos_X_data] = uint8_t(list);
        m.ram[ram_0000_t013_pos_X_data + 1] = uint8_t(list >> 8);
        uint8_t px = m.read(uint16_t(list + field(m, ram_061D_obj, x)));
        if (px == 0xFF) {
            field(m, ram_obj_0634, x) = 0x40;
            field(m, ram_obj_flags, x) = con_obj_flag_20;
            return;
        }
        m.ram[ram_0002_t045_pos_X_lo] = px;
    } else {
        m.ram[ram_0002_t045_pos_X_lo] = (field(m, ram_obj_config, x) & 0x7F) ? 0x30 : 0xC0;
    }
    m.ram[ram_0000_t115_obj_facing] = 0x01;   // loc_8AF7: walking to the point
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    uint8_t d = uint8_t(px - m.ram[ram_0002_t045_pos_X_lo]);
    if (px < m.ram[ram_0002_t045_pos_X_lo]) {
        d = uint8_t(-d);
        m.ram[ram_0000_t115_obj_facing]--;
    }
    if (d < 0x04) {
        if (field(m, ram_obj_config, x) & 0x80) next_point(m, x);
        field(m, ram_obj_config, x) |= 0x80;
    } else {
        field(m, ram_obj_stun_timer, x) = 0x04;
        field(m, ram_obj_facing, x) = m.ram[ram_0000_t115_obj_facing];
        if (m.ram[ram_0000_t115_obj_facing]) field(m, ram_obj_stun_timer, x) = 0x0C;
    }
    if (script_of(m, x) != 0) return;
    prepare_animation(m, x, con_obj_type_10, 0x3B);
    script(m, x, 0x57);
}

void intro_27(Machine& m, uint8_t x) {   // ofs_063_0x00CC12_27
    if (m.ram[ram_hp_boss] == 0) return clear(m, x);
    touch_damage(m, x);
    if (field(m, ram_obj_066A, x) != 0) {
        play_sound(m, con_sfx_destroy_candle);
        return clear(m, x);
    }
    if (script_of(m, x) == 0) {
        prepare_animation(m, x, con_obj_type_10, 0x43);
        return script(m, x, 0x58 | 0x80);
    }
    if (!on_screen(m, x, 0x20)) clear(m, x);
}

// loc_8C40: the 09 itself (its third form): jumping and throwing.
void intro_09_on(Machine& m, uint8_t x) {
    uint8_t edge = field(m, ram_obj_pos_X_lo, x) & 0xFC;
    if (edge == 0) field(m, ram_obj_pos_X_lo, x) = 0x04;   // (unused)
    else if (edge == 0xFC) field(m, ram_obj_pos_X_lo, x) = 0xFC;
    if (m.ram[ram_07F3] == 0x01) {   // beaten
        m.ram[ram_next_irq_handler] = con_irq_01;
        if (script_of(m, x) != 0x5B) {
            points(m, x, 0x50);
            clear_speed(m, x);
            prepare_animation(m, x, con_obj_type_10, 0x45);
            return script(m, x, 0x5B);
        }
        if (field(m, ram_obj_ai_subscript, x) != 0x09) return;
        m.ram[ram_07EE]++;
        m.ram[ram_07F3] |= 0x80;
        reset_92(m, x);
        field(m, ram_obj_ai_script, x) = 0;
        field(m, ram_obj_ai_subscript, x) = 0;
        field(m, ram_obj_id, x) = 0x09;
        return;
    }
    death(m, x, m.ram[ram_07F3]);
    if (m.ram[ram_07F3] != 0) return;
    field(m, ram_obj_0658_damage_type, x) = 0x30;
    damage(m, x, 0x05);
    uint8_t s = script_of(m, x);
    if (s == 0) {   // bra_8CEA: the next attack (tbl_8D8E / tbl_8D96)
        field(m, ram_obj_facing, x) = 0;
        field(m, ram_obj_stun_timer, x) = 0x04;
        if (m.ram[ram_plr_pos_X_lo] < field(m, ram_obj_pos_X_lo, x)) {
            field(m, ram_obj_facing, x) = 0x01;
            field(m, ram_obj_stun_timer, x) = 0x0C;
        }
        uint8_t k = m.ram[ram_0006_t00D] = uint8_t(m.read(uint16_t(lbl::tbl_8D8E_index + field(m, ram_obj_config, x))) << 1);
        prepare_animation(m, x, con_obj_type_10, m.read(uint16_t(lbl::tbl_8D96 + k + 1)));
        field(m, ram_obj_config, x) = (field(m, ram_obj_config, x) + 1) & 0x07;
        return script(m, x, m.read(uint16_t(lbl::tbl_8D96 + m.ram[ram_0006_t00D])));
    }
    if (s == 0x4C || s == 0x4D) {   // landing
        uint8_t step = s == 0x4C ? 0x10 : 0x0E;
        if (step != field(m, ram_obj_ai_subscript, x)) return;
        if (block_at_object(m, x, 0x00, 0x20) == 0) return;
        field(m, ram_obj_ai_subscript, x)++;
        play_sound(m, con_sfx_37);
        clear_speed(m, x);
        field(m, ram_obj_pos_Y_lo, x) &= 0xF0;
        return;
    }
    if (s != 0x4E || field(m, ram_obj_ai_subscript, x) != 0x02) return;   // loc_8D2C: three blades
    uint8_t k = uint8_t(field(m, ram_obj_facing, x) << 1);
    m.ram[ram_0008_tFFD_useless_data] = m.read(uint16_t(lbl::tbl_8D9E_0000 + k));
    m.ram[ram_0008_tFFD_useless_data + 1] = m.read(uint16_t(lbl::tbl_8D9E_0000 + k + 1));
    m.ram[ram_0017_t015_obj_state] = 0x01;
    do {
        uint8_t y = create(m, x, 0x23).y;
        field(m, ram_obj_pos_X_lo, y) = field(m, ram_obj_pos_X_lo, x);
        field(m, ram_obj_pos_Y_lo, y) = field(m, ram_obj_pos_Y_lo, x);
        field(m, ram_obj_facing, y) = field(m, ram_obj_facing, x);
        field(m, ram_obj_ai_script, y) = 0xCF;
        field(m, ram_obj_ai_subscript, y) = 0;
        field(m, ram_obj_flags, y) = con_obj_flag_40;
        field(m, ram_obj_stun_timer, y) = uint8_t(m.ram[ram_0017_t015_obj_state] + field(m, ram_obj_stun_timer, x));
        prepare_animation(m, y, con_obj_type_14, 0x0A);
        animate(m, y);
    } while (--m.ram[ram_0017_t015_obj_state] != 0xFE);
}

void intro_09(Machine& m, uint8_t x) {   // ofs_063_0x00CA44_09
    if (m.ram[ram_07EE] == 0x02) intro_09_on(m, x);
}

void intro_23(Machine& m, uint8_t x) {   // ofs_063_0x00CDB2_23: a blade
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    if (m.ram[ram_07F3] != 0x01) {
        field(m, ram_obj_0658_damage_type, x) = 0x30;
        if (!(field(m, ram_obj_066A, x) & 0xF0)) {
            if (field(m, ram_obj_pos_X_lo, x) >= 0x04) return;   // (|0 - X|)
            return clear(m, x);
        }
    }
    field(m, ram_obj_066A, x) = 0;
    clear(m, x);
}

// --- 03: Grant (the wall- and ceiling-crawling fight) -----------------------------------------

void fight_03(Machine& m, uint8_t x) {   // ofs_042_0x00CDE7_03
    if (m.ram[ram_0078_flag] == 0) {
        field(m, ram_obj_flags, x) = con_obj_flag_40;
        field(m, ram_obj_facing, x) = 0;
        field(m, ram_obj_stun_timer, x) = 0x04;
        return animation(m, x, con_obj_type_0A, 0x19);
    }
    if (field(m, ram_05D8_t007, x) < 0x40) {
        field(m, ram_05D8_t007, x)++;
        return;
    }
    field(m, ram_05D8_obj, x) = 0;
    m.ram[ram_07ED] = 0;
    m.ram[ram_07F3] &= 0x7F;
    field(m, ram_obj_0646, x) = 0x1A;
}

// loc_9215: script s, unless on it already (14: counting the jumps, 12
// clears the count).
void script_03(Machine& m, uint8_t x, uint8_t s) {
    m.ram[ram_0007_t013] = s;
    uint8_t now = script_of(m, x);
    if (now == s) return;
    if (now == 0x14) m.ram[ram_07ED]++;
    if (now == 0x12) m.ram[ram_07ED] = 0;
    script(m, x, s);
}

void way_from_facing(Machine& m, uint8_t x) {   // sub_930F_set_obj_state_from_facing
    field(m, ram_obj_stun_timer, x) = m.read(uint16_t(lbl::tbl_9319 + field(m, ram_obj_facing, x)));
}

void crawl(Machine& m, uint8_t x, uint8_t s) {   // loc_9159 / bra_915B
    m.ram[ram_0016_t004] = s;
    way_from_facing(m, x);
    animation(m, x, con_obj_type_0A, 0x19);
    field(m, ram_obj_flags, x) &= uint8_t(~con_obj_flag_20);
    script_03(m, x, m.ram[ram_0016_t004]);
}

void climb(Machine& m, uint8_t x) {   // loc_90D6
    if (field(m, ram_obj_stun_timer, x) == 0) {   // (unused)
        field(m, ram_obj_facing, x) = m.ram[ram_0017_t011_obj_facing];
        way_from_facing(m, x);
    }
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
    if (script_of(m, x) != 0x40) {
        animation(m, x, con_obj_type_0A, 0x12);
        field(m, ram_obj_0646, x) = 0x1A;
    }
    script_03(m, x, 0xC0);
}

// The walls and floors about it ($07: 1 ahead, 2 under or over).
void feel_03(Machine& m, uint8_t x) {
    m.ram[ram_0007_t014_flags] = 0;
    uint8_t dy;
    bool by_facing = true;
    bool on_wall = script_of(m, x) < 0x14;
    if (on_wall && (field(m, ram_obj_stun_timer, x) & 0x04) && field(m, ram_obj_pos_Y_lo, x) >= 0x60) {
        dy = 0x00;
        m.ram[ram_0001_t05C_pos_X_lo] = 0x10;
    } else if (on_wall && !(field(m, ram_obj_stun_timer, x) & 0x04)) {
        dy = (field(m, ram_obj_stun_timer, x) & 0x08) ? 0x10 : 0xF0;
        m.ram[ram_0001_t05C_pos_X_lo] = 0x00;
        by_facing = false;
    } else {
        dy = 0x00;
        m.ram[ram_0001_t05C_pos_X_lo] = 0x08;
    }
    if (by_facing && field(m, ram_obj_facing, x)) m.ram[ram_0001_t05C_pos_X_lo] = uint8_t(-m.ram[ram_0001_t05C_pos_X_lo]);
    if (block_at_object(m, x, m.ram[ram_0001_t05C_pos_X_lo], dy) != 0) m.ram[ram_0007_t014_flags] = 0x01;
    uint8_t dx2, dy2;
    if (script_of(m, x) < 0x14) {
        if (field(m, ram_obj_stun_timer, x) & 0x04) {
            dx2 = 0x00;
            dy2 = field(m, ram_obj_pos_Y_lo, x) >= 0x60 ? 0x10 : 0xF0;
        } else {
            dy2 = 0x00;
            dx2 = field(m, ram_obj_facing, x) ? 0xEF : 0x11;
        }
    } else {
        dx2 = 0x00;
        dy2 = 0x10;
    }
    if (block_at_object(m, x, dx2, dy2) != 0) m.ram[ram_0007_t014_flags] |= 0x02;
}

void intro_03(Machine& m, uint8_t x) {   // ofs_063_0x00CE22_03
    if (m.ram[ram_07F3] == 0x01) {   // loc_9240: beaten
        field(m, ram_obj_0658_damage_type, x) = 0;
        field(m, ram_obj_066A, x) = 0;
        uint8_t s = script_of(m, x);
        if (s == 0x22) {
            m.ram[ram_07F3]++;
            death(m, x, 0x22);
            return;
        }
        if (s == 0x21) {
            field(m, ram_obj_flags, x) = con_obj_flag_40;
            if (block_at_object(m, x, 0x04, 0x0C) != 0) field(m, ram_obj_ai_subscript, x)++;
            return;
        }
        points(m, x, 0x20);
        animation(m, x, con_obj_type_0A, 0x18);
        return script(m, x, 0x21);
    }
    if (death(m, x, 0x01)) return;
    touch_damage(m, x);
    damage(m, x, 0x01);
    m.ram[ram_0016_t003] = field(m, ram_obj_066A, x);
    if ((field(m, ram_obj_066A, x) & 0x0F) != 0x02) {
        uint8_t s = script_of(m, x);
        if (s == 0x41 || s == 0x42) field(m, ram_obj_066A, x) = 0;
    }
    if (script_of(m, x) >= 0x41) return;
    side_92(m, x);
    if (field(m, ram_obj_pos_Y_lo, x) < 0x60) {   // on the ceiling: dropping on the player
        uint8_t px = field(m, ram_obj_pos_X_lo, x);
        bool drop = px >= 0x70 && m.ram[ram_0016_t003] != 0;
        if (!drop) drop = px >= 0x50 && (field(m, ram_obj_config, x) & 0x01) && m.ram[ram_0000_t11B_pos_X_lo_distance] < 0x20;
        if (drop) {
            field(m, ram_obj_config, x) &= 0xFE;
            return crawl(m, x, 0x15);
        }
    }
    if (script_of(m, x) == 0x14 && field(m, ram_obj_pos_X_lo, x) < 0x40 && block_at_object(m, x, 0x00, 0xF0) != 0) return crawl(m, x, 0x15);
    uint8_t s = script_of(m, x);
    if (s == 0x40 || s == 0x12) {   // the attacks
        if (field(m, ram_obj_pos_Y_lo, x) < 0x50) {
            if (field(m, ram_obj_stun_timer, x) & 0x04) {
                field(m, ram_061D_obj, x) &= 0xFD;
                if (!(field(m, ram_061D_obj, x) & 0x01) && !(field(m, ram_obj_config, x) & 0x01) && m.ram[ram_0000_t11B_pos_X_lo_distance] < 0x20 &&
                    field(m, ram_obj_pos_X_lo, x) >= 0x30 && field(m, ram_obj_pos_X_lo, x) < 0xD0) {
                    field(m, ram_061D_obj, x) |= 0x01;
                    return script_03(m, x, 0x42);
                }
            }
        } else {
            field(m, ram_061D_obj, x) &= 0xFE;
            if (!(field(m, ram_061D_obj, x) & 0x02) && m.ram[ram_0017_t011_obj_facing] == field(m, ram_obj_facing, x) &&
                m.ram[ram_0000_t11B_pos_X_lo_distance] >= 0x10 && distance(m.ram[ram_plr_pos_Y_lo], field(m, ram_obj_pos_Y_lo, x)) < 0x0C) {
                field(m, ram_061D_obj, x) |= 0x02;
                animation(m, x, con_obj_type_10, 0x29);
                field(m, ram_obj_flags, x) = 0;
                return script_03(m, x, 0x41);
            }
        }
    }
    if (field(m, ram_obj_pos_X_lo, x) >= 0xF0) {   // (unused) turned back from the right edge
        field(m, ram_obj_pos_X_lo, x) = 0xEF;
        field(m, ram_obj_facing, x) ^= 0x01;
        field(m, ram_obj_stun_timer, x) = (field(m, ram_obj_stun_timer, x) + 0x08) & 0x0F;
        uint16_t v = uint16_t(-(field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x)));
        field(m, ram_obj_spd_X_fr, x) = uint8_t(v);
        field(m, ram_obj_spd_X_lo, x) = uint8_t(v >> 8);
    }
    feel_03(m, x);
    uint8_t& feel = m.ram[ram_0007_t014_flags];
    s = script_of(m, x);
    if (s == 0 || s == 0x40) {   // loc_9104: on the floor
        if (!(feel & 0x02)) return crawl(m, x, 0x15);
        uint8_t col = m.read(uint16_t(lbl::tbl_9138 + (field(m, ram_obj_pos_X_lo, x) >> 4)));
        field(m, ram_obj_config, x) &= 0xFD;
        if (col == 0 && m.ram[ram_0000_t11B_pos_X_lo_distance] >= 0x18) return climb(m, x);
        return script_03(m, x, 0x94);
    }
    if (s < 0x14) {   // loc_9148: on a wall or the ceiling
        if (!(feel & 0x01)) {
            if (feel & 0x02) return;
            return crawl(m, x, 0x15);
        }
        if (!(feel & 0x02)) return crawl(m, x, 0x15);
        uint8_t set;
        if (field(m, ram_obj_stun_timer, x) & 0x04) {   // (unused)
            field(m, ram_obj_config, x) &= 0x0F;
            field(m, ram_obj_stun_timer, x) = 0;
            if (field(m, ram_obj_pos_Y_lo, x) >= 0x60) {
                set = 0x13;
            } else {
                m.ram[ram_0001_t060_pos_X_lo] = field(m, ram_obj_facing, x) ? 0x08 : 0xF8;
                uint8_t px = uint8_t((field(m, ram_obj_pos_X_lo, x) & 0xF8) + m.ram[ram_0001_t060_pos_X_lo]);
                field(m, ram_obj_pos_X_lo, x) = px < 0x28 ? 0x28 : px;
                field(m, ram_obj_stun_timer, x) = 0x08;
                set = 0x15;
            }
        } else {   // bra_91C5: round the corner onto the wall
            field(m, ram_obj_config, x) |= m.ram[ram_random] & 0x01;
            m.ram[ram_0001_t061_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, x) & 0xF0;
            field(m, ram_obj_pos_Y_lo, x) = m.ram[ram_0001_t061_pos_Y_lo] < 0x60 ? uint8_t(m.ram[ram_0001_t061_pos_Y_lo] + 0x0F) : m.ram[ram_0001_t061_pos_Y_lo];
            field(m, ram_obj_facing, x) ^= 0x01;
            set = (field(m, ram_obj_stun_timer, x) & 0x08) ? 0x12 : 0x14;
            field(m, ram_obj_stun_timer, x) = field(m, ram_obj_facing, x) ? 0x0C : 0x04;
        }
        field(m, ram_obj_0634, x) = set;   // bra_9207
        animation(m, x, con_obj_type_0A, set);
        animate(m, x);
        return script_03(m, x, 0x13);
    }
    if (feel & 0x01) {   // walking into a wall: climbing it
        if (field(m, ram_obj_pos_X_lo, x) & 0x0F) {
            bool right = field(m, ram_obj_facing, x) == 0;
            if (!right) {
                field(m, ram_obj_pos_X_lo, x) = (field(m, ram_obj_pos_X_lo, x) + 0x10) & 0xF0;
                if (field(m, ram_obj_pos_X_lo, x) == 0) right = true;
            }
            if (right) field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) - 0x10) & 0xF0;
        }
        if (script_of(m, x) == 0x15 && field(m, ram_obj_pos_X_lo, x) >= 0x38) return crawl(m, x, 0x43);   // (unused)
        field(m, ram_obj_config, x) &= 0x0F;
        field(m, ram_obj_stun_timer, x) = 0;
        field(m, ram_obj_0634, x) = 0x13;
        return script_03(m, x, 0x12);
    }
    if (!(feel & 0x02)) return;   // in the air
    if (!(field(m, ram_obj_config, x) & 0x04)) field(m, ram_obj_config, x) = uint8_t((field(m, ram_obj_config, x) + 0x10) | 0x04);
    if (m.ram[ram_07ED] >= 0x03 && (field(m, ram_obj_pos_Y_lo, x) < 0xA0 || field(m, ram_obj_pos_X_lo, x) >= 0x60)) {
        field(m, ram_obj_stun_timer, x) = 0x0C;
        field(m, ram_obj_facing, x) = 0x01;
    } else {
        field(m, ram_obj_facing, x) = m.ram[ram_0017_t011_obj_facing];
        field(m, ram_obj_stun_timer, x) = field(m, ram_obj_facing, x) ? 0x0C : 0x04;
    }
    if (script_of(m, x) == 0x14 && field(m, ram_obj_ai_subscript, x) < 0x04) return;
    animation(m, x, con_obj_type_0A, 0x19);
    field(m, ram_obj_0646, x) = 0x1A;
    field(m, ram_obj_flags, x) &= uint8_t(~con_obj_flag_20);
    climb(m, x);
}

// 14 / 15: Grant's thrown daggers.
void dagger_gone(Machine& m, uint8_t x) {   // loc_929C
    if ((m.ram[ram_07F3] & 0x3F) == 0 && field(m, ram_obj_pos_Y_lo, x) < 0xF8 && field(m, ram_obj_pos_X_lo, x) >= 0x08 &&
        field(m, ram_obj_pos_X_lo, x) < 0xF8)
        return;
    clear(m, x);
}

void place_dagger(Machine& m, uint8_t x) {   // sub_92F3_move_object
    field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) + m.ram[ram_0000_t11D_pos_X_lo]);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + m.ram[ram_0001_t05D_pos_Y_lo]);
    field(m, ram_obj_config, x)++;
}

void intro_14(Machine& m, uint8_t x) {   // ofs_063_0x00D285_14
    touch_damage(m, x);
    if (field(m, ram_obj_config, x) == 0) {
        m.ram[ram_0000_t11D_pos_X_lo] = 0x00;
        m.ram[ram_0001_t05D_pos_Y_lo] = 0xFA;
        field(m, ram_obj_stun_timer, x) = field(m, ram_obj_facing, x) ? 0x0C : 0x04;
        place_dagger(m, x);
        script(m, x, 0x96);
    }
    dagger_gone(m, x);
}

void intro_15(Machine& m, uint8_t x) {   // ofs_063_0x00D2C9_15
    touch_damage(m, x);
    if (field(m, ram_obj_config, x) == 0) {
        m.ram[ram_0000_t11D_pos_X_lo] = 0x10;
        m.ram[ram_0001_t05D_pos_Y_lo] = 0xF8;
        if (field(m, ram_obj_facing, x)) {   // (unused)
            m.ram[ram_0000_t11D_pos_X_lo] = 0xF0;
            m.ram[ram_0001_t05D_pos_Y_lo] = 0xF8;
        }
        place_dagger(m, x);
        m.ram[ram_0004_t013_pos_X_lo] = m.ram[ram_plr_pos_X_lo];
        m.ram[ram_0005_t009_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];
        field(m, ram_obj_stun_timer, x) = direction(m, x);
        script(m, x, 0xE4);
    }
    dagger_gone(m, x);
}

// --- 07: the Frankenstein? (stomping, hopping) -------------------------------------------------

void fight_07(Machine& m, uint8_t x) {   // ofs_042_0x00D32B_07
    if (m.ram[ram_0078_flag] == 0) {
        field(m, ram_obj_flags, x) = con_obj_flag_01 | con_obj_flag_08 | con_obj_flag_40 | con_obj_flag_not_visible;
        field(m, ram_obj_facing, x) = 0;
        field(m, ram_obj_stun_timer, x) = 0x04;
        field(m, ram_obj_pos_X_lo, x) = 0xF0;
        return animation(m, x, con_obj_type_0A, 0x49);
    }
    if (script_of(m, x) == 0) {
        animation(m, x, con_obj_type_0A, 0x49);
        return script(m, x, 0x2A);
    }
    uint8_t col = field(m, ram_obj_pos_X_lo, x) & 0xF0;
    if (col == 0) {
        field(m, ram_obj_flags, x) &= uint8_t(~(con_obj_flag_01 | con_obj_flag_08 | con_obj_flag_not_visible));
        return;
    }
    if (col != 0x40) return;
    field(m, ram_05D8_obj, x) = 0;
    field(m, ram_obj_0634, x) = 0;
    field(m, ram_obj_ai_script, x) = 0;
    field(m, ram_obj_ai_subscript, x) = 0;
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    m.ram[ram_07F3] &= 0x7F;
}

void set_way_07(Machine& m, uint8_t x, uint8_t way) {   // sub_948F
    field(m, ram_obj_stun_timer, x) = way;
    field(m, ram_obj_facing, x) = (way & 0x08) ? 0x01 : 0x00;
}

void turn_07(Machine& m, uint8_t x) { set_way_07(m, x, field(m, ram_obj_stun_timer, x) ^ 0x08); }   // sub_948A

void keep_in_07(Machine& m, uint8_t x) {   // sub_949C: (unused) turned in at the edges
    uint8_t k;
    if (field(m, ram_obj_pos_X_lo, x) < 0x18) k = 0;
    else if (field(m, ram_obj_pos_X_lo, x) >= 0xD8) k = 1;
    else return;
    field(m, ram_obj_facing, x) = m.read(uint16_t(lbl::tbl_94B7_facing + k));
    field(m, ram_obj_stun_timer, x) = m.read(uint16_t(lbl::tbl_94B9 + k));
}

void intro_07(Machine& m, uint8_t x) {   // ofs_063_0x00D38C_07
    if (m.ram[ram_07F3] == 0x01) {
        m.ram[ram_next_irq_handler] = 0x01;
        field(m, ram_obj_0658_damage_type, x) = 0;
        field(m, ram_obj_066A, x) = 0;
        if (script_of(m, x) == 0x2F) return;
        points(m, x, 0x30);
        clear_speed(m, x);
        animation(m, x, con_obj_type_0A, 0x52);
        field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + 0x10);
        return script(m, x, 0x2F);
    }
    touch_damage(m, x);
    death(m, x, 0x00);
    if (field(m, ram_obj_066A, x) & 0xF0) {
        damage(m, x, 0x03);
        uint8_t s = script_of(m, x);
        if (s == 0x2A || s == 0x2E) {   // knocked back
            field(m, ram_obj_068E, x) = 0x0F;
            field(m, ram_obj_0634, x) = 0x01;
            animation(m, x, con_obj_type_0A, 0x54);
            return script(m, x, 0x2B);
        }
    }
    uint8_t s = script_of(m, x);
    if (s == 0x29 || s == 0x28) field(m, ram_obj_066A, x) = 0;
    if (script_of(m, x) != 0) return keep_in_07(m, x);
    if (field(m, ram_obj_config, x) == 0) {
        field(m, ram_obj_config, x) = 0x04;
        if ((m.ram[ram_random] & 0x03) == 0) {
            animation(m, x, con_obj_type_10, 0x00);
            return script(m, x, 0x29);
        }
        animation(m, x, con_obj_type_0A, 0x4D);
        return script(m, x, 0x28);
    }
    field(m, ram_obj_config, x)--;
    bool hop = field(m, ram_obj_0634, x) != 0;
    if (!hop) {
        if (block_at_object(m, x, field(m, ram_obj_facing, x) ? 0xE8 : 0x18, 0x0C) != 0) turn_07(m, x);
        keep_in_07(m, x);
        if (field(m, ram_061D_obj, x) != 0) {   // bra_9470
            field(m, ram_061D_obj, x)--;
            random_92(m);
            if ((m.ram[ram_random] & 0x03) == 0x01) return turn_07(m, x);
            animation(m, x, con_obj_type_0A, 0x49);
            return script(m, x, 0x2A);
        }
    }
    set_way_07(m, x, m.ram[ram_plr_pos_X_lo] >= field(m, ram_obj_pos_X_lo, x) ? 0x04 : 0x0C);   // bra_944A
    field(m, ram_061D_obj, x) = 0x0A;
    field(m, ram_obj_0634, x) = 0;
    animation(m, x, con_obj_type_0A, 0x50);
    script(m, x, 0x27);
}

// 18 / 19: falling rocks? (landing on the floor).
void land_18(Machine& m, uint8_t x) {   // bra_94DC
    if (field(m, ram_obj_ai_subscript, x) != 0x04 || field(m, ram_obj_pos_Y_lo, x) < 0x60) return;
    if (block_at_object(m, x, 0x00, 0x08) != 0) {
        play_sound(m, con_sfx_block);
        field(m, ram_obj_ai_subscript, x)++;
        return;
    }
    if (field(m, ram_obj_pos_Y_lo, x) >= 0xB8) field(m, ram_obj_ai_subscript, x)++;
}

void intro_18(Machine& m, uint8_t x) {   // ofs_063_0x00D4CB_18
    touch_damage(m, x);
    if (script_of(m, x) == 0) return script(m, x, 0x2C);
    if (field(m, ram_obj_pos_Y_lo, x) >= 0x70 && field(m, ram_obj_pos_Y_lo, x) < 0x90) return;
    land_18(m, x);
}

void intro_19(Machine& m, uint8_t x) {   // ofs_063_0x00D4E4_19
    touch_damage(m, x);
    if (script_of(m, x) == 0) return script(m, x, 0x2D);
    land_18(m, x);
}

// --- 0A: the Cyclops? / the Mummies? (pieces flying into one) -------------------------------------

void fight_0A(Machine& m, uint8_t x) {   // ofs_042_0x00D51F_0A
    field(m, ram_obj_flags, x) =
        (field(m, ram_obj_flags, x) & con_obj_flag_01) ? con_obj_flag_01 | con_obj_flag_08 | con_obj_flag_not_visible : con_obj_flag_40;
    if (m.ram[ram_0078_flag] == 0) return prepare_animation(m, x, con_obj_type_10, 0x1B);
    if (field(m, ram_obj_config, x) == 0x03) {   // the body: when all 7 pieces are in, standing up
        m.ram[ram_07EC] = x;
        if (m.ram[ram_07ED] == 0x07 && field(m, ram_obj_ai_subscript, x) == 0x0E) {
            if (field(m, ram_obj_0634, x) < 0x04) {
                field(m, ram_obj_0634, x)++;
                return;
            }
            field(m, ram_obj_0634, x) = 0;
            m.ram[ram_0000_t11E_pos_X_lo] = 0x08;
            m.ram[ram_0001_t05E_pos_Y_lo] = 0x10;
            uint8_t set = 0x1F;
            if (field(m, ram_061D_obj, x) & 0x01) {
                m.ram[ram_0000_t11E_pos_X_lo] = 0xF8;
                m.ram[ram_0001_t05E_pos_Y_lo] = 0xF0;
                set = 0x20;
            }
            field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) - m.ram[ram_0000_t11E_pos_X_lo]);
            field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + m.ram[ram_0001_t05E_pos_Y_lo]);
            prepare_animation(m, x, con_obj_type_10, set);
            if (++field(m, ram_061D_obj, x) != 0x12) return;
            m.ram[ram_07F3] &= 0x7F;
            m.ram[ram_07EC] = 0;
            m.ram[ram_07ED] = 0;
            field(m, ram_obj_ai_script, x) = 0;
            field(m, ram_obj_ai_subscript, x) = 0;
            field(m, ram_obj_config, x) = 0x60;
            field(m, ram_061D_obj, x) = 0x01;
            field(m, ram_obj_stun_timer, x) = 0x0C;
            return;
        }
        field(m, ram_061D_obj, x) = 0;
        if (script_of(m, x) != 0) return;
        field(m, ram_obj_facing, x) = 0x01;
        prepare_animation(m, x, con_obj_type_10, 0x1C);
        return script(m, x, 0x38);
    }
    uint8_t body = m.ram[ram_07EC];   // loc_95D3: a piece flying to the body
    m.ram[ram_0001_t05F_obj_facing] = 0;
    uint8_t d = uint8_t(field(m, ram_obj_pos_X_lo, body) - field(m, ram_obj_pos_X_lo, x));
    m.ram[ram_0000_t11F_pos_X_lo_distance] = d;
    if (field(m, ram_obj_pos_X_lo, body) < field(m, ram_obj_pos_X_lo, x)) {
        m.ram[ram_0000_t11F_pos_X_lo_distance] = uint8_t(-d);
        m.ram[ram_0001_t05F_obj_facing]++;
    }
    if (m.ram[ram_0000_t11F_pos_X_lo_distance] < 0x04) {
        field(m, ram_obj_spd_X_lo, x) = 0;
        field(m, ram_obj_spd_X_fr, x) = 0;
        m.ram[ram_0003_tFFF_useless] = 0;
        uint8_t k = field(m, ram_obj_config, x);
        if (uint8_t(0xB8 - m.read(uint16_t(lbl::tbl_965C + k))) >= field(m, ram_obj_pos_Y_lo, x)) {
            m.ram[ram_07ED] |= m.read(uint16_t(lbl::tbl_9654 + k));
            return clear(m, x);
        }
        field(m, ram_obj_spd_Y_lo, x) = 0xFF;
        field(m, ram_obj_spd_Y_fr, x) = 0x00;
        return;
    }
    field(m, ram_obj_facing, x) = m.ram[ram_0001_t05F_obj_facing];
    field(m, ram_obj_spd_X_lo, x) = 0x01;
    field(m, ram_obj_spd_X_fr, x) = 0x00;
    if (m.ram[ram_0001_t05F_obj_facing]) {
        field(m, ram_obj_spd_X_lo, x) = 0xFF;
        field(m, ram_obj_spd_X_fr, x) = 0x00;
    }
    if (field(m, ram_061D_obj, x) != 0) return;
    field(m, ram_061D_obj, x)++;
    prepare_animation(m, x, con_obj_type_10, 0x1B);
}

// sub_9813: the direction kept off straight up / down.
void off_vertical(Machine& m) {
    uint8_t& way = m.ram[ram_0000_t07B];
    way &= 0x1F;
    uint8_t k = (way & 0x10) ? 0x02 : 0x00;
    uint8_t low = way & 0x0F;
    if (low >= 0x04 && low < 0x0D) return;
    if (low >= 0x0D) k++;
    way = m.read(uint16_t(lbl::tbl_9836 + k));   // (unused)
}

// sub_97AF: the way to the player's middle ($05: a 00-1F direction).
void aim_0A(Machine& m, uint8_t x) {
    m.ram[ram_0004_t013_pos_X_lo] = m.ram[ram_plr_pos_X_lo];
    uint8_t k = (m.ram[ram_copy_plr_id] & 0x04) ? 0x01 : 0x00;
    m.ram[ram_0005_t009_pos_Y_lo] = uint8_t(m.read(uint16_t(lbl::tbl_980D_pos_Y_lo + k)) + m.ram[ram_plr_pos_Y_lo]);
    direction(m, x);
    off_vertical(m);
    uint8_t way = m.ram[ram_0000_t07B];
    bool left_half = way & 0x10;
    if (field(m, ram_obj_facing, x) ? left_half : !left_half) {
        m.ram[ram_0005_t015_obj_state] = way;
        return;
    }
    uint8_t j = field(m, ram_obj_facing, x) ? 0x00 : 0x01;   // (unused) the other side folded over
    m.ram[ram_0001_t055] = m.read(uint16_t(lbl::tbl_980F + j));
    m.ram[ram_0002_t046] = m.read(uint16_t(lbl::tbl_9811 + j));
    uint8_t a = way & m.ram[ram_0002_t046];
    a ^= m.read(uint16_t(lbl::tbl_9804 + uint8_t(a - 0x04)));
    m.ram[ram_0000_tFFA_useless] = a;
    m.ram[ram_0005_t015_obj_state] = a | m.ram[ram_0001_t055];
}

void face_away_0A(Machine& m, uint8_t x, bool facing_player) {   // sub_983A / sub_985B
    field(m, ram_obj_facing, x) = facing_player ? 0x00 : 0x01;
    bool right = m.ram[ram_plr_pos_X_lo] >= field(m, ram_obj_pos_X_lo, x);
    if (facing_player ? right : !right) {
        field(m, ram_obj_stun_timer, x) = 0x04;
        return;
    }
    field(m, ram_obj_stun_timer, x) = 0x0C;
    field(m, ram_obj_facing, x) ^= 0x01;
}

void intro_0A(Machine& m, uint8_t x) {   // ofs_063_0x00D69F_0A
    if (m.ram[ram_07F3] == 0x01) {   // bra_9663: beaten
        field(m, ram_obj_066A, x) = 0;
        field(m, ram_obj_0658_damage_type, x) = 0;
        if (script_of(m, x) == 0x2F) return;
        points(m, x, 0x50);
        clear_speed(m, x);
        prepare_animation(m, x, con_obj_type_10, 0x1B);
        field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + 0x08);
        return script(m, x, 0x2F);
    }
    death(m, x, 0x00);
    if (m.ram[ram_07F3] == 0x03) return;
    damage(m, x, 0x01);
    touch_damage(m, x);
    uint8_t s = script_of(m, x);
    if (s == 0x39 || s == 0x3A) return;
    if ((m.ram[ram_00A3_frm_cnt] & 0x7F) == 0) {
        if (field(m, ram_061D_obj, x) == 0) {   // four fireballs
            m.ram[ram_0005_t016_obj_state] = field(m, ram_obj_facing, x) ? 0x0C : 0x04;
            m.ram[ram_0004_t022_loop_counter] = 0x04;
            do {
                uint8_t y = create(m, x, 0x1E).y;
                field(m, ram_obj_stun_timer, y) = uint8_t(m.ram[ram_0005_t016_obj_state] << 1);
                field(m, ram_obj_facing, y) = field(m, ram_obj_facing, x);
                field(m, ram_obj_config, y) = uint8_t(m.ram[ram_0004_t022_loop_counter] - 1);
            } while (--m.ram[ram_0004_t022_loop_counter] != 0);
            play_sound(m, con_sfx_06);
            field(m, ram_061D_obj, x) = 0x01;
            prepare_animation(m, x, con_obj_type_10, 0x1A);
            return script(m, x, 0x39);
        }
        field(m, ram_061D_obj, x)--;
    }
    if (field(m, ram_obj_config, x) == 0) {   // a beam at the player
        aim_0A(m, x);
        uint8_t y = create(m, x, 0x1D).y;
        field(m, ram_obj_stun_timer, y) = m.ram[ram_0005_t015_obj_state];
        field(m, ram_obj_facing, y) = field(m, ram_obj_facing, x);
        field(m, ram_obj_config, x) = m.read(uint16_t(lbl::tbl_97AB + (m.ram[ram_frm_cnt] & 0x03)));   // sub_979F
        uint8_t way = m.ram[ram_0005_t015_obj_state];
        prepare_animation(m, x, con_obj_type_10, (way >= 0x1A || way < 0x07) ? 0x17 : 0x14);
        return script(m, x, 0x3A);
    }
    field(m, ram_obj_config, x)--;
    field(m, ram_obj_pos_X_lo, x) = clamp(field(m, ram_obj_pos_X_lo, x), 0x38, 0xDF);
    s = script_of(m, x);
    if (s == 0x3B || s == 0x3F) return;
    if (s == 0) prepare_animation(m, x, con_obj_type_10, 0x13);
    face_away_0A(m, x, false);
    side_92(m, x);
    uint8_t next;
    if (m.ram[ram_0000_t11B_pos_X_lo_distance] >= 0x58) {
        next = 0x3C;
    } else if (field(m, ram_obj_pos_X_lo, x) < 0xD0 && field(m, ram_obj_pos_X_lo, x) >= 0x40) {
        next = 0x3F;
    } else if ((m.ram[ram_random] & 0x01) == 0) {
        next = 0x3F;
    } else {
        face_away_0A(m, x, true);
        next = 0x3B;
    }
    m.ram[ram_0001_t053] = next;
    if (script_of(m, x) != next) script(m, x, next);
}

// 1D / 1E: its beam and fireballs.
void gone_off_screen(Machine& m, uint8_t x) {   // loc_98CA
    if (!on_screen(m, x, 0x20)) clear(m, x);
}

void intro_1D(Machine& m, uint8_t x) {   // ofs_063_0x00D87A_1D
    touch_damage(m, x);
    if (script_of(m, x) == 0x3E) return gone_off_screen(m, x);
    uint8_t way = field(m, ram_obj_stun_timer, x);
    uint8_t k = (way < 0x07 || way >= 0x1A) ? 0x01 : 0x00;
    m.ram[ram_0000_t11C_pos_Y_lo] = m.read(uint16_t(lbl::tbl_98E4_pos_Y_lo + k));
    m.ram[ram_0001_t054_pos_X_lo] = m.read(uint16_t(lbl::tbl_98E6_pos_X_lo + k));
    m.ram[ram_0002_t044_pos_X_lo] = m.read(uint16_t(lbl::tbl_98E8_pos_X_lo + k));
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) - m.ram[ram_0000_t11C_pos_Y_lo]);
    uint8_t dx = field(m, ram_obj_facing, x) && m.ram[ram_0001_t054_pos_X_lo] ? m.ram[ram_0001_t054_pos_X_lo] : m.ram[ram_0002_t044_pos_X_lo];
    field(m, ram_obj_pos_X_lo, x) = uint8_t(dx + field(m, ram_obj_pos_X_lo, x));
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    prepare_animation(m, x, con_obj_type_10, (way < 0x07 || way >= 0x1A) ? 0x22 : 0x21);
    script(m, x, 0x3E);
}

void intro_1E(Machine& m, uint8_t x) {   // ofs_063_0x00D8FA_1E
    field(m, ram_obj_0658_damage_type, x) = 0x0D;
    if (script_of(m, x) == 0x3D) return gone_off_screen(m, x);
    clear_speed(m, x);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) - 0x0E);
    field(m, ram_obj_pos_X_lo, x) = uint8_t((field(m, ram_obj_facing, x) ? 0xF0 : 0x10) + field(m, ram_obj_pos_X_lo, x));
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    field(m, ram_061D_obj, x) = field(m, ram_obj_pos_X_lo, x);
    field(m, ram_05D8_t001_delay, x) = m.read(uint16_t(lbl::tbl_9937 + field(m, ram_obj_config, x)));
    prepare_animation(m, x, con_obj_type_10, 0x23);
    script(m, x, 0x3D);
}

// --- 0C: Dracula's?? the final-stage boss (with its IRQ-drawn body) and 2B -----------------------

void face_player_0C(Machine& m, uint8_t x) {   // sub_9C01_face_object_towards_player
    field(m, ram_obj_facing, x) = field(m, ram_obj_pos_X_lo, x) >= m.ram[ram_plr_pos_X_lo] ? 0x01 : 0x00;
}

void fight_0C(Machine& m, uint8_t x) {   // ofs_042_0x00D9CE_0C
    uint8_t step = field(m, ram_obj_stun_timer, x);
    if (step == 0) {
        prepare_animation(m, x, con_obj_type_10, 0x48);
        field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_40;
        if (m.ram[ram_0078_flag] == 0) return;
        field(m, ram_obj_0646, x) -= 2;
        if (field(m, ram_obj_0646, x) != 0) return;
        face_player_0C(m, x);
        m.ram[ram_07ED] = 0xA7;
        field(m, ram_obj_0646, x) = 0x78;
        field(m, ram_obj_stun_timer, x)++;
        return;
    }
    field(m, ram_obj_flags, x) ^= con_obj_flag_08;   // 01: flickering in
    if (--field(m, ram_obj_0646, x) != 0) return;
    field(m, ram_obj_flags, x) = con_obj_flag_40;
    field(m, ram_obj_0646, x)++;
    m.ram[ram_07F3] = 0;
    field(m, ram_obj_stun_timer, x) = 0;
    m.ram[ram_07EE] = 0x04;
}

void invert_speed_y(Machine& m, uint8_t x) {   // loc_9BC3_invert_speed_Y
    uint16_t v = uint16_t(-(field(m, ram_obj_spd_Y_lo, x) << 8 | field(m, ram_obj_spd_Y_fr, x)));
    field(m, ram_obj_spd_Y_fr, x) = uint8_t(v);
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(v >> 8);
    m.cpu.c = v == 0;
}

void invert_speed_x(Machine& m, uint8_t x) {   // sub_9BDD_invert_speed_X
    uint16_t v = uint16_t(-(field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x)));
    field(m, ram_obj_spd_X_fr, x) = uint8_t(v);
    field(m, ram_obj_spd_X_lo, x) = uint8_t(v >> 8);
    m.cpu.c = v == 0;
}

// loc_9BBB: moving out past the top / bottom: back.
void bounce_y(Machine& m, uint8_t x) {
    if ((field(m, ram_obj_pos_Y_lo, x) ^ field(m, ram_obj_spd_Y_lo, x)) & 0x80) invert_speed_y(m, x);
}

// sub_9BA5: bouncing off the screen's edges. C as it leaves it (the next
// speed add takes it in).
void bounce(Machine& m, uint8_t x) {
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    if (px >= 0xF0 || px < 0x10) {
        if ((px ^ field(m, ram_obj_spd_X_lo, x)) & 0x80) invert_speed_x(m, x);
        return;
    }
    uint8_t py = field(m, ram_obj_pos_Y_lo, x);
    m.cpu.c = py >= 0xB0;
    if (py >= 0x40 && py < 0xB0) return;
    bounce_y(m, x);
}

void face_moving(Machine& m, uint8_t x) {   // sub_9BEF
    if (field(m, ram_obj_spd_X_lo, x) & 0x80) {
        field(m, ram_obj_facing, x) = 0;
        return;
    }
    if (field(m, ram_obj_spd_X_lo, x) == 0) return;
    field(m, ram_obj_facing, x) = 0x01;
}

// sub_9B47: hit (ram_07F3 1): the next phase (ram_07EC bit 6: 0A, else 02).
void hit_0C(Machine& m, uint8_t x) {
    if ((m.ram[ram_07F3] & 0x3F) != 0x01) return;
    m.ram[ram_07EC] &= 0x7F;
    field(m, ram_obj_stun_timer, x) = (m.ram[ram_07EC] & 0x40) ? 0x0A : 0x02;
    m.ram[ram_07F3] = 0;
}

// sub_9B6A: a speed from ram_07ED (tbl_9B9D): across, and up.
void flight_speed(Machine& m, uint8_t x) {
    uint8_t k = m.ram[ram_07ED] & 0x06;
    field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_9B9D_speed + k));
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_9B9D_speed + k + 1));
    if (m.ram[ram_07ED] & 0x08) invert_speed_x(m, x);
    k = (m.ram[ram_07ED] >> 2) & 0x06;
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_9B9D_speed + k));
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_9B9D_speed + k + 1));
    invert_speed_y(m, x);
}

uint8_t count_2B(Machine& m) {   // sub_9C58_count_objects_2B
    m.ram[ram_0003_t01C_objects_counter] = 0;
    for (uint8_t y = 0x02; y < 0x17; y++)
        if (field(m, ram_obj_id, y) == 0x2B) m.ram[ram_0003_t01C_objects_counter]++;
    return m.ram[ram_0003_t01C_objects_counter];
}

void make_2B(Machine& m, uint8_t i) {   // sub_9C6D
    clear_data(m, i);
    prepare_animation(m, i, con_obj_type_10, 0x4A);
    field(m, ram_obj_id, i) = 0x2B;
    field(m, ram_obj_anim_id, i) = 0xB8;
    field(m, ram_obj_0658_damage_type, i) = 0x30;
    field(m, ram_obj_ai_script, i) = 0x80;
    field(m, ram_obj_facing, i) = 0;
    field(m, ram_obj_spr_A, i) = 0;
}

void remove_2B(Machine& m) {   // loc_9AF2
    for (uint8_t i = 0x01; i < 0x17; i++) {
        if (field(m, ram_obj_id, i) != 0x2B) continue;
        clear_data(m, i);
        field(m, ram_obj_id, i) = 0;
        field(m, ram_obj_anim_id, i) = 0;
    }
}

// sub_0x03FEC9_find_empty_object_slot_01_0C: the slot (or 0D), and C as
// it leaves it (the callers add it in).
uint8_t free_slot(Machine& m, bool& carry) {
    for (uint8_t i = 0x01; i < 0x0D; i++) {
        if (field(m, ram_obj_id, i) == 0) {
            carry = false;
            return i;
        }
    }
    carry = true;
    return 0x0D;
}

// sub_9C0E: (ram_07EC bit 7) bats (2B) round the player, up to ram_07EE.
void bats(Machine& m) {
    if (!(m.ram[ram_07EC] & 0x80)) return;
    if (count_2B(m) >= m.ram[ram_07EE]) return;
    m.ram[ram_0001_t063] = m.ram[ram_07EF];
    do {
        bool carry;
        uint8_t i = free_slot(m, carry);
        uint8_t k = m.ram[ram_07EF];
        bool placed = false;   // sub_9C94
        unsigned px = m.read(uint16_t(lbl::tbl_9CBA_pos_X_lo + k)) + m.ram[ram_plr_pos_X_lo] + (carry ? 1 : 0);
        uint8_t ax = uint8_t(px);
        if (ax >= 0x10 && ax < 0xF0) {
            field(m, ram_obj_pos_X_lo, i) = ax;
            uint8_t ay = uint8_t(m.read(uint16_t(lbl::tbl_9CC2_pos_Y_lo + k)) + m.ram[ram_plr_pos_Y_lo]);
            if (ay >= 0x30 && ay < 0xC8) {
                field(m, ram_obj_pos_Y_lo, i) = ay;
                placed = true;
            }
        }
        if (placed) {
            make_2B(m, i);
            field(m, ram_obj_0646, i) = 0x3D;
            field(m, ram_obj_flags, i) = con_obj_flag_10 | con_obj_flag_20 | con_obj_flag_40;
            field(m, ram_obj_stun_timer, i) = 0;
            m.ram[ram_0003_t01C_objects_counter]++;
        }
        m.ram[ram_07EF] = (m.ram[ram_07EF] + 1) & 0x07;
        if (m.ram[ram_07EF] == m.ram[ram_0001_t063]) return;
    } while (m.ram[ram_0003_t01C_objects_counter] < m.ram[ram_07EE]);
}

// sub_9F22: its body (drawn by IRQ handler 29) to its position.
void body_scroll(Machine& m, uint8_t x) {
    m.ram[ram_0000_t120] = field(m, ram_obj_pos_Y_lo, x) & 0x07;
    m.ram[ram_0042_scanline] = uint8_t(m.ram[ram_0000_t120] + 0x2F);
    m.ram[ram_0783] = uint8_t(0x0A - m.ram[ram_0000_t120]);
    m.ram[ram_0784] = 0x86;
    if ((m.ram[ram_07F0] ^ field(m, ram_obj_pos_Y_lo, x)) & 0x08) {   // sub_9F58: a row on
        if (field(m, ram_obj_spd_Y_lo, x) & 0x80) {
            unsigned v = 0x20 + m.ram[ram_0785];
            m.ram[ram_0785] = uint8_t(v);
            if (v > 0xFF) m.ram[ram_0786]++;
            if (m.ram[ram_0786] >= 0x2F && m.ram[ram_0785] >= 0xC0) {   // (unused)
                m.ram[ram_0785] = 0x00;
                m.ram[ram_0786] = 0x2C;
            }
        } else {
            bool borrow = m.ram[ram_0785] < 0x20;
            m.ram[ram_0785] = uint8_t(m.ram[ram_0785] - 0x20);
            if (borrow) m.ram[ram_0786]--;
            if (m.ram[ram_0786] < 0x2C) {   // (unused)
                m.ram[ram_0785] = 0xA0;
                m.ram[ram_0786] = 0x2F;
            }
        }
    }
    m.ram[ram_07F0] = field(m, ram_obj_pos_Y_lo, x);
    m.ram[ram_0787] = uint8_t(0x88 - field(m, ram_obj_pos_X_lo, x));
}

void ppu_data(Machine& m, uint8_t id) { write_ppu_data(m, id); }   // sub_0x03ECF9_write_data_to_ppu_buffer

void palette_86(Machine& m, uint8_t id) {   // sub_9FF0
    ppu_data(m, id);
    ppu_data(m, con_98E4_3F00_0000);
}

// sub_9FA1: every 8 frames the palette record `id` brightened by step
// ram_00B4 of tbl_9FE4 (FF: done, ram_00B4 FF).
void fade(Machine& m, uint8_t id) {
    m.ram[ram_0001_t062] = id;
    if (m.ram[ram_frm_cnt] & 0x07) return;
    m.ram[ram_0004_t023] = m.read(uint16_t(lbl::tbl_9FE4 + m.ram[ram_00B4_t000_table_index]));
    if (m.ram[ram_0004_t023] == 0xFF) {
        m.ram[ram_00B4_t000_table_index] = 0xFF;
        return;
    }
    uint8_t i = uint8_t(m.ram[ram_index_ppu_buffer] + 0x07);
    palette_86(m, m.ram[ram_0001_t062]);
    for (int k = 0; k < 3 * 4; k++, i++) {   // sub_9FD0 x3
        uint8_t v = uint8_t(m.ram[ram_0004_t023] + m.ram[ram_ppu_buffer + i]);
        m.ram[ram_ppu_buffer + i] = (v & 0x80) ? 0x0F : v;
    }
    m.ram[ram_00B4_t000_table_index]++;
}

void aim_at_player(Machine& m, uint8_t i) {   // loc_9D5A
    m.ram[ram_0004_t013_pos_X_lo] = m.ram[ram_plr_pos_X_lo];
    m.ram[ram_0005_t009_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];
    uint8_t way = direction(m, i);
    m.ram[ram_0005_t00F_speed_data_offset] = 0x04;   // sub_9D69
    speed_way(m, i, way);
}

// The fight's steps (ram_obj_stun_timer; ofs_019 by sub_9A1A's table).
void step_0C(Machine& m, uint8_t x, uint8_t step) {
    switch (step) {
    case 0x00:   // floating, then a dash
        field(m, ram_obj_0658_damage_type, x) = 0x30;
        hit_0C(m, x);
        if (--field(m, ram_obj_0646, x) != 0) return;
        flight_speed(m, x);
        field(m, ram_obj_0646, x) = 0xBF;
        field(m, ram_obj_stun_timer, x)++;
        field(m, ram_obj_flags, x) = con_obj_flag_40;
        return;
    case 0x01: {   // dashing about, bouncing off the edges, falling a little
        field(m, ram_obj_flags, x) = con_obj_flag_40;
        hit_0C(m, x);
        face_moving(m, x);
        bounce(m, x);
        unsigned fr = field(m, ram_obj_spd_Y_fr, x) + 0x04 + (m.cpu.c ? 1 : 0);
        field(m, ram_obj_spd_Y_fr, x) = uint8_t(fr);
        field(m, ram_obj_spd_Y_lo, x) = uint8_t(field(m, ram_obj_spd_Y_lo, x) + 0x00 + (fr >> 8));
        m.ram[ram_07EC] = 0x80;
        if (--field(m, ram_obj_0646, x) != 0) return;
        field(m, ram_obj_stun_timer, x) = 0;
        field(m, ram_obj_0646, x) = 0x3F;
        return clear_speed(m, x);
    }
    case 0x02:   // the second form starting
        field(m, ram_05AA_obj, x)++;
        field(m, ram_obj_stun_timer, x)++;
        field(m, ram_obj_0646, x) = 0x80;
        m.ram[ram_07F0] = 0;
        m.ram[ram_07EC] = 0x40;
        clear_speed(m, x);
        return remove_2B(m);
    case 0x03:
        if (!(m.ram[ram_07F1] & 0x80)) call_bank(m, x, blank_row_far);
        x = m.ram[ram_006C_object_index];
        field(m, ram_obj_flags, x) ^= con_obj_flag_08 | con_obj_flag_20;
        if (--field(m, ram_obj_0646, x) != 0) return;
        call_bank(m, x, [](Machine& mm) { with_bank(mm, 0x98, six_objects); });   // sub_FF50
        x = m.ram[ram_006C_object_index];
        field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_20 | con_obj_flag_40;
        field(m, ram_061D_obj, x) = 0;
        m.ram[ram_07F3] = 0;
        field(m, ram_obj_hp, x) = 0x40;
        m.ram[ram_hp_boss] = 0x40;
        field(m, ram_obj_pos_X_lo, x) = 0x80;
        field(m, ram_obj_pos_Y_lo, x) = 0x84;
        field(m, ram_obj_stun_timer, x)++;
        return;
    case 0x04:
        if (!(m.ram[ram_07EC] & 0x08)) {
            m.ram[ram_07EC] |= 0x08;
            m.ram[ram_00C1_obj_id] = 0;
            field(m, ram_obj_0658_damage_type, x) = 0x40;
            call_bank(m, x, room_look);
            m.ram[ram_chr_bank_5123] = con__chr_bank + 0x2D;
            return;
        }
        m.ram[ram_07F0] = 0;
        m.ram[ram_07F1] = 0;
        m.ram[ram_00B4_t000_table_index] = 0x06;
        field(m, ram_obj_stun_timer, x)++;
        call_bank(m, x, [](Machine& mm) { in_bank_then(mm, 0x9A, gear_row, 0x86); });   // sub_FF6D
        return call_bank(m, x, chr_sprite_5122_5123_5125);
    case 0x05:
        fade(m, con_98E4_5F_bg_pal);
        if (!(m.ram[ram_00B4_t001_flag] & 0x80)) return;
        m.ram[ram_00C2_flag] = 0x01;
        set_irq(m, con_irq_29, 0x01, 0x2F);
        m.ram[ram_0785] = 0xA0;
        m.ram[ram_0786] = 0x2C;
        x = m.ram[ram_006C_object_index];
        m.ram[ram_07F0] = field(m, ram_obj_pos_Y_lo, x);
        body_scroll(m, x);
        m.ram[ram_0787] = 0;
        field(m, ram_obj_0646, x) = 0;
        field(m, ram_obj_stun_timer, x)++;
        m.ram[ram_07F0] = 0x01;
        return;
    case 0x06:
        call_bank(m, x, blank_row_far);
        if (!(m.ram[ram_07F1] & 0x80)) return;
        x = m.ram[ram_006C_object_index];
        field(m, ram_obj_stun_timer, x)++;
        m.ram[ram_00B4_t000_table_index] = 0;
        return;
    case 0x07:
        ppu_data(m, uint8_t(field(m, ram_obj_0646, x) + 0x47));
        x = m.ram[ram_006C_object_index];
        if (++field(m, ram_obj_0646, x) < 0x03) return;
        m.ram[ram_chr_bank______5129] = con__chr_bank + 0x2E;
        field(m, ram_obj_stun_timer, x)++;
        return body_scroll(m, x);
    case 0x08:
        fade(m, con_98E4_4A_bg_pal);
        x = m.ram[ram_006C_object_index];
        if (!(m.ram[ram_00B4_t000_table_index] & 0x80)) return;
        m.ram[ram_00BA] = 0x04;
        m.ram[ram_00BC_data_index] = 0;
        m.ram[ram_00BB_table_index] = 0x05;
        field(m, ram_obj_0658_damage_type, x) = 0x30 + 0x03;
        field(m, ram_obj_stun_timer, x)++;
        m.ram[ram_07F0] = field(m, ram_obj_pos_Y_lo, x);
        m.ram[ram_07EC] = 0x40;
        m.ram[ram_07EE] = 0x01;
        return;
    case 0x09: {   // the giant: drifting, shooting, its palette pulsing
        hit_0C(m, x);
        body_scroll(m, x);
        field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_40;
        if (field(m, ram_obj_pos_X_fr, x) < 0x40) field(m, ram_obj_pos_X_lo, x)--;
        field(m, ram_obj_pos_X_fr, x) = uint8_t(field(m, ram_obj_pos_X_fr, x) - 0x40);
        field(m, ram_061D_obj, x)++;
        m.ram[ram_0005_t00F_speed_data_offset] = 0x04;
        speed_way(m, x, uint8_t(field(m, ram_061D_obj, x) >> 3));
        uint8_t t = uint8_t(field(m, ram_obj_0646, x) + 1);
        field(m, ram_obj_0646, x) = t >= 0x0C ? 0 : t;
        if (field(m, ram_obj_0646, x) != 0) return;
        uint8_t beat = ++field(m, ram_05D8_t007, x) & 0x1F;
        uint8_t k = beat >= 0x1C ? uint8_t(beat - 0x1C) : 0;
        palette_86(m, m.read(uint16_t(lbl::tbl_9EF0_background_palette + k)));
        if (beat == 0x1C) return play_sound(m, con_dmc_77);
        if (beat != 0 || count_2B(m) != 0) return;
        bool carry;
        uint8_t i = free_slot(m, carry);
        clear_data(m, i);
        make_2B(m, i);
        uint8_t me = m.ram[ram_006C_object_index];
        field(m, ram_obj_pos_Y_lo, i) = uint8_t(field(m, ram_obj_pos_Y_lo, me) + 0x10);
        field(m, ram_obj_pos_X_lo, i) = field(m, ram_obj_pos_X_lo, me);
        field(m, ram_obj_flags, i) = con_obj_flag_40;
        field(m, ram_obj_0646, i) = 0xB4;
        field(m, ram_obj_stun_timer, i) = 0x01;
        return aim_at_player(m, i);
    }
    case 0x0A:
        field(m, ram_obj_stun_timer, x)++;
        clear_speed(m, x);
        m.ram[ram_00B4_t000_table_index] = 0x06;
        return remove_2B(m);
    default:   // 0B: fading out: beaten
        m.ram[ram_00BA] = 0;
        m.ram[ram_07EC] = 0x40;
        fade(m, con_98E4_4A_bg_pal);
        if (!(m.ram[ram_00B4_t000_table_index] & 0x80)) return;
        m.ram[ram_07F3] = 0x02;
        points(m, x, 0x80);
        death(m, m.ram[ram_006C_object_index], kBank86);
    }
}

void intro_0C(Machine& m, uint8_t x) {   // ofs_063_0x00DA24_0C / sub_9A1A
    death(m, x, 0x00);
    m.ram[ram_07ED]++;
    if (m.ram[ram_07EC] & 0x40) {   // sub_9B0A: the giant: only the head hurts
        uint8_t hit = field(m, ram_obj_066A, x);
        if (hit != 0 && hit == 0x02) {   // (unused: back to the caller's caller)
            palette_86(m, con_98E4_20_bg_pal);
            return;
        }
        if ((hit & 0x0F) == 0x03) {
            play_sound(m, con_sfx_28);
            field(m, ram_obj_066A, x) = field(m, ram_obj_066A, x) >= 0x70 ? 0x33 : 0x03;
        }
    }
    damage(m, x, (m.ram[ram_07EC] & 0x40) ? 0x03 : 0x02);
    bats(m);
    x = m.ram[ram_006C_object_index];
    uint8_t step = field(m, ram_obj_stun_timer, x);
    step_0C(m, x, step);
}

// 2B: the bats.
void handler_2B(Machine& m, uint8_t x) {   // ofs_042_0x00DD06_2B
    if (field(m, ram_obj_066A, x) & 0xF0) {   // bra_9CCA: hit
        clear_data(m, x);
        prepare_animation(m, x, con_obj_type_0E, 0x04);
        field(m, ram_obj_stun_timer, x) = 0x03;
        field(m, ram_obj_ai_script, x) = 0x80;
        field(m, ram_obj_066A, x) = 0;
        field(m, ram_obj_0658_damage_type, x) = 0;
        field(m, ram_obj_0646, x) = 0x20;
        field(m, ram_obj_flags, x) = 0x10;
        play_sound(m, con_sfx_destroy_candle);
        return;
    }
    uint8_t step = field(m, ram_obj_stun_timer, x);
    switch (step) {
    case 0x00:
        field(m, ram_obj_flags, x) ^= con_obj_flag_01;
        [[fallthrough]];
    case 0x02:
        if (--field(m, ram_obj_0646, x) != 0) return;
        field(m, ram_obj_flags, x) = con_obj_flag_40;
        field(m, ram_obj_stun_timer, x)++;
        return aim_at_player(m, x);
    case 0x01:
        if (field(m, ram_obj_pos_Y_lo, x) < 0x30 || field(m, ram_obj_pos_Y_lo, x) >= 0xE8) {   // sub_9D73
            bounce_y(m, x);
        } else if (field(m, ram_obj_flags, x) & con_obj_flag_01) {
            field(m, ram_obj_id, x) = 0;
            field(m, ram_obj_flags, x) = uint8_t(~(con_obj_flag_01 | con_obj_flag_02 | con_obj_flag_04));
        }
        if (--field(m, ram_obj_0646, x) != 0) return;
        field(m, ram_obj_0646, x) = 0x40;
        field(m, ram_obj_stun_timer, x)--;
        return clear_speed(m, x);
    case 0x03:
        if (--field(m, ram_obj_0646, x) != 0) return;
        field(m, ram_obj_anim_id, x) = 0;
        field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
        field(m, ram_obj_stun_timer, x)++;
        return;
    default:   // 04
        field(m, ram_obj_0646, x) -= 2;
        if (field(m, ram_obj_0646, x) != 0) return;
        clear_data(m, x);
        field(m, ram_obj_id, x) = 0;
    }
}

void nothing(Machine&, uint8_t) {}   // ofs_042_0x00C030_*_RTS

struct Handler {
    uint16_t at;
    void (*run)(Machine&, uint8_t);
};

// tbl_8178 / tbl_81D4's entries in bank $86.
constexpr Handler kHandlers[] = {
    {0x8004, fight_08},  {0x8020, nothing},   {0x8021, intro_08},  {0x8416, intro_1B},  {0x84CA, intro_1C},
    {0x851A, fight_09},  {0x8A34, intro_09},  {0x8A3F, intro_0E},  {0x8C02, intro_27},  {0x8DA2, intro_23},
    {0x8DD7, fight_03},  {0x8E12, intro_03},  {0x9275, intro_14},  {0x92B9, intro_15},  {0x931B, fight_07},
    {0x937C, intro_07},  {0x94BB, intro_18},  {0x94D4, intro_19},  {0x950F, fight_0A},  {0x968F, intro_0A},
    {0x986A, intro_1D},  {0x98EA, intro_1E},  {0x99BE, fight_0C},  {0x9A14, intro_0C},  {0x9CF6, handler_2B},
};

}  // namespace

bool run_handler_86(Machine& m, uint8_t x, uint16_t at) {
    for (const Handler& h : kHandlers) {
        if (h.at != at) continue;
        h.run(m, x);
        return true;
    }
    return false;
}

}  // namespace game::objects::boss
