// Loading the level objects as the camera moves (bank_84.asm $9D17-$9FFF,
// $A6EA-$AF63).
//
// A room's list (tbl_A199 by stage, block and room, into ram_009A) has
// 8-byte entries: a 16-bit level position, a width, a creator (tbl_A04F)
// and four bytes for it; $FF ends it. ram_07A1 / ram_07A2 are the first
// entries before and after the screen not yet made, ram_0782 marks those
// made (an object's ram_078F is its entry, freed again when it goes).
// At the start the entries on the screen are made; then one as it comes
// into view on the side the camera moves to. Creators make the platforms
// ($79-$85) and the floating and drifting ones ($86-$88), whose handlers
// are here too.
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

namespace {

uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

uint8_t data(Machine& m, uint8_t k) {   // (ram_009A_t000_data),Y
    uint16_t base = uint16_t(m.ram[ram_009A_t000_data] | m.ram[ram_009A_t000_data + 1] << 8);
    return m.read(uint16_t(base + k));
}

void clear_slot(Machine& m, uint8_t i) {   // sub_0x03FEE7_clear_object_speed_and_data
    clear_object_state(m, i);
}

uint8_t free_slot(Machine& m, uint8_t first, uint8_t end) {   // 0: none
    for (uint8_t i = first; i < end; i++)
        if (field(m, ram_obj_id, i) == 0) return i;
    return 0;
}

// sub_9EA5: the room's list (true if it has one).
bool find_list(Machine& m) {
    uint16_t stage = word(m, uint16_t(lbl::tbl_A073 + uint8_t(m.ram[ram_blk_id_hi] * 2)));
    m.ram[ram_0008_t01A_data] = uint8_t(stage);
    m.ram[ram_0008_t01A_data + 1] = uint8_t(stage >> 8);
    uint16_t block = word(m, uint16_t(stage + uint8_t(m.ram[ram_blk_id_lo] * 2)));
    m.ram[ram_000A_t00D_data] = uint8_t(block);
    m.ram[ram_000A_t00D_data + 1] = uint8_t(block >> 8);
    uint8_t k = m.read(uint16_t(block + m.ram[ram_blk_id_fr]));
    if (k == 0) return false;
    uint16_t list = word(m, uint16_t(lbl::tbl_A199 + uint8_t(k * 2)));
    m.ram[ram_009A_t000_data] = uint8_t(list);
    m.ram[ram_009A_t000_data + 1] = uint8_t(list >> 8);
    return true;
}

// --- The objects' speeds (shared by $86-$88) -------------------------------------------------

void speed_x_from_table(Machine& m, uint8_t x) {   // sub_AECA
    uint8_t k = uint8_t((field(m, ram_obj_0646, x) & 0x07) * 2);
    field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_AF0C_speed + k));
    field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_AF0C_speed + k + 1));
}

void speed_y_from_table(Machine& m, uint8_t x) {   // sub_AEF8
    uint8_t k = uint8_t((field(m, ram_obj_0646, x) & 0x07) * 2);
    field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_AF0C_speed + k));
    field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_AF0C_speed + k + 1));
}

void invert_x(Machine& m, uint8_t x) {   // loc_AEB8_invert_speed_X
    uint16_t v = uint16_t(-(field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x)));
    field(m, ram_obj_spd_X_fr, x) = uint8_t(v);
    field(m, ram_obj_spd_X_lo, x) = uint8_t(v >> 8);
}

void invert_y(Machine& m, uint8_t x) {   // loc_AEE6_invert_speed_Y
    uint16_t v = uint16_t(-(field(m, ram_obj_spd_Y_lo, x) << 8 | field(m, ram_obj_spd_Y_fr, x)));
    field(m, ram_obj_spd_Y_fr, x) = uint8_t(v);
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(v >> 8);
}

// sub_AEDE: the vertical speed, upwards with ram_obj_0646 bit 7.
void speed_y_set(Machine& m, uint8_t x) {
    speed_y_from_table(m, x);
    if (field(m, ram_obj_0646, x) & 0x80) invert_y(m, x);
}

// sub_AE58 / sub_AE62: the platform's look (type 0E, sprite $16).
void platform_look(Machine& m, uint8_t x) {
    field(m, ram_obj_type, x) = con_obj_type_0E;
    field(m, ram_obj_anim_id, x) = 0x16;
    field(m, ram_obj_spr_A, x) = 0;
    field(m, ram_05AA_obj, x) = 0;
}
void platform_start(Machine& m, uint8_t x) {
    field(m, ram_078F, x) = m.ram[ram_006C_object_index];
    field(m, ram_obj_flags, x) = con_obj_flag_20 | con_obj_flag_40;
    platform_look(m, x);
}

// sub_ADB0 / bra_ADA2: on or off (a screen away, hidden, harmless).
void show(Machine& m, uint8_t x) {
    field(m, ram_obj_flags, x) &= uint8_t(~(con_obj_flag_01 | con_obj_flag_not_visible));
    field(m, ram_obj_0658_damage_type, x) = 0x01;
}
void hide(Machine& m, uint8_t x) {
    field(m, ram_obj_flags, x) |= con_obj_flag_01 | con_obj_flag_not_visible;
    field(m, ram_obj_0658_damage_type, x) = 0;
}

// sub_AD55: shown while its level X (config:script) is on the screen.
void show_by_level_x(Machine& m, uint8_t x) {
    unsigned cam = unsigned(m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]);
    unsigned at = unsigned(field(m, ram_obj_config, x) << 8 | field(m, ram_obj_ai_script, x));
    if (cam >= at || ((cam + 0x100) & 0xFFFF) <= at)
        hide(m, x);
    else
        show(m, x);
}

// sub_AD12: gone, its entry free; Y: the entry.
uint8_t release(Machine& m, uint8_t x) {
    delete_object(m, x);
    uint8_t entry = field(m, ram_078F, x);
    m.ram[ram_0782 + entry] = 0;
    field(m, ram_078F, x) = 0;
    return entry;
}

// --- Creators ------------------------------------------------------------------------------

// sub_AA76_read_5_bytes_from_data: the entry's bytes 2, 4-7.
void read_entry(Machine& m) {
    uint8_t k = uint8_t(m.ram[ram_006C_object_index] * 8);
    m.ram[ram_0000_tFF8_useless] = data(m, uint8_t(k + 2));
    m.ram[ram_0004_t029] = data(m, uint8_t(k + 4));
    m.ram[ram_0005_t013] = data(m, uint8_t(k + 5));
    m.ram[ram_0006_t018] = data(m, uint8_t(k + 6));
    m.ram[ram_0007_tFFE_useless] = data(m, uint8_t(k + 7));
}

// sub_AA9D / sub_AAA2: object $01 at ($02, $04) (swapped with ram_0011 set),
// a screen over by $03.
void make(Machine& m, uint8_t i, bool remember = true) {
    if (remember) field(m, ram_078F, i) = m.ram[ram_006C_object_index];
    clear_slot(m, i);
    if (m.ram[ram_0003_t01E_hi] != 0) field(m, ram_obj_flags, i) = con_obj_flag_01;
    if (m.ram[ram_0011_t016_flag] != 0) std::swap(m.ram[ram_0002_t04A_lo], m.ram[ram_0004_t029]);
    field(m, ram_obj_pos_X_lo, i) = m.ram[ram_0002_t04A_lo];
    field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_0004_t029];
    field(m, ram_obj_ai_script, i) = 0;
    field(m, ram_obj_id, i) = m.ram[ram_0001_t064_obj_id];
}

void hidden(Machine& m, uint8_t i) { field(m, ram_obj_flags, i) |= con_obj_flag_08 | con_obj_flag_not_visible; }   // sub_AADE

// 00: the moving bridge's first piece ($79; not while ram_00B3 is set).
void make_bridge(Machine& m, uint8_t) {
    if (m.ram[ram_00B3_flag] != 0) return;
    m.ram[ram_0011_t016_flag] = 0;
    m.ram[ram_0001_t064_obj_id] = 0x79;
    read_entry(m);
    uint8_t i = free_slot(m, 1, 0x0D);
    if (!i) return;
    m.ram[ram_07ED] = m.ram[ram_blk_id_hi] == 0x05 ? 0x14 : 0x30;
    make(m, i);
    field(m, ram_obj_config, i) = 0x01;
    field(m, ram_061D_obj, i) = 0xC0;
}

// 01: a turning arm ($7A): a hub and five platforms.
void make_arm(Machine& m, uint8_t) {
    m.ram[ram_0011_t016_flag] = 0;
    m.ram[ram_0001_t064_obj_id] = 0x7A;
    read_entry(m);
    m.ram[ram_0008_t060] = m.ram[ram_0005_t013];
    for (m.ram[ram_0009_t017] = 0; m.ram[ram_0009_t017] != 0x06; m.ram[ram_0009_t017]++) {
        uint8_t i = free_slot(m, 1, 0x0D);
        if (!i) {   // bra_A71F: the entry not made after all
            uint8_t e;
            if (m.ram[ram_camera_movement_direction] != 0)
                e = --m.ram[ram_07A2];
            else
                e = ++m.ram[ram_07A1];
            m.ram[ram_0782 + e] = 0;
            return;
        }
        make(m, i);
        hidden(m, i);
        uint8_t n = m.ram[ram_0009_t017];
        if (n == 0) m.ram[ram_000A_t02D] = i;
        field(m, ram_obj_config, i) = n;
        field(m, ram_061D_obj, i) = m.ram[ram_0008_t060];
        field(m, ram_obj_0634, i) = m.ram[ram_000A_t02D];
        field(m, ram_obj_stun_timer, i) = m.read(uint16_t(lbl::tbl_A780_obj_state + m.ram[ram_0008_t060]));
    }
}

// 02 / 03: flipping platforms ($7D / $82) at their places (tbl_A7E0 /
// tbl_A828 from byte 6, byte 5 of them).
void make_flippers(Machine& m, uint8_t id) {
    m.ram[ram_0001_t064_obj_id] = id;
    m.ram[ram_0011_t016_flag] = 0;
    read_entry(m);
    m.ram[ram_0008_t04F_loop_counter] = m.ram[ram_0005_t013];
    m.ram[ram_0009_t00E_table_index] = m.ram[ram_0006_t018];
    do {
        uint8_t i = free_slot(m, 1, 0x0D);
        if (!i) return;
        make(m, i);
        uint8_t k = uint8_t(m.ram[ram_0009_t00E_table_index] * 2);
        m.ram[ram_000B_t00A_cam_pos_lo] = m.read(uint16_t(lbl::tbl_A7E0_camera_position + k));
        m.ram[ram_000A_t016_cam_pos_hi] = m.read(uint16_t(lbl::tbl_A7E0_camera_position + k + 1));
        m.ram[ram_000D_t006_pos_Y_lo] = m.read(uint16_t(lbl::tbl_A828 + k));
        m.ram[ram_000D_t006_pos_Y_lo - 1] = m.read(uint16_t(lbl::tbl_A828 + k + 1));   // ($0C, unused)
        unsigned borrow = m.ram[ram_000B_t00A_cam_pos_lo] < m.ram[ram_cam_pos_lo];
        field(m, ram_obj_pos_X_lo, i) = uint8_t(m.ram[ram_000B_t00A_cam_pos_lo] - m.ram[ram_cam_pos_lo]);
        if (uint8_t(m.ram[ram_000A_t016_cam_pos_hi] - m.ram[ram_cam_pos_hi] - borrow) != 0) field(m, ram_obj_flags, i) = con_obj_flag_01;
        field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_000D_t006_pos_Y_lo];
        m.ram[ram_0009_t00E_table_index]++;
    } while (--m.ram[ram_0008_t04F_loop_counter] != 0);
}
void make_7D(Machine& m, uint8_t) { make_flippers(m, 0x7D); }
void make_82(Machine& m, uint8_t) { make_flippers(m, 0x82); }

// 04 / 0A: a turning platform pair ($80, with sparkles $85 first), the
// wheel's angles from tbl_A94A; no room: the wheel's pieces made so far go
// and the entry with them.
void make_wheel(Machine& m, uint8_t swapped) {
    m.ram[ram_0011_t016_flag] = swapped;
    m.ram[ram_0001_t064_obj_id] = 0x80;
    read_entry(m);
    m.ram[ram_000B_t013] = m.ram[ram_0005_t013];
    m.ram[ram_000C_t012] = m.ram[ram_0006_t018];
    m.ram[ram_000D_t00D] = m.read(uint16_t(lbl::tbl_A948_counter + m.ram[ram_000B_t013]));
    uint16_t angles = word(m, uint16_t(lbl::tbl_A94A + uint8_t(m.ram[ram_000B_t013] * 2)));
    m.ram[ram_000E_t000_data] = uint8_t(angles);
    m.ram[ram_000E_t000_data + 1] = uint8_t(angles >> 8);
    m.ram[ram_07EC] = m.ram[ram_07ED] = m.ram[ram_07EE] = 0;
    m.ram[ram_0009_t025_loop_counter] = m.ram[ram_000D_t00D];
    uint8_t wheel = m.ram[ram_000C_t012];
    do {
        bool high = wheel >= 0x05;
        uint8_t i = high ? free_slot(m, 0x03, con_max_obj_enemy_index + 1) : free_slot(m, 1, 0x0D);
        if (!i) {   // bra_A90C / bra_A910
            for (uint8_t j = high ? 0x03 : 0x01; j != con_max_obj_enemy_index + 1; j++) {
                uint8_t id = field(m, ram_obj_id, j);
                bool mine = (id == 0x80 && field(m, ram_obj_config, j) == wheel) || (id == 0x85 && field(m, ram_obj_0634, j) == wheel);
                if (!mine) continue;
                field(m, ram_obj_id, j) = 0;
                field(m, ram_obj_anim_id, j) = 0;
                field(m, ram_obj_type, j) = con_obj_type_00;
            }
            uint8_t e = m.ram[ram_006C_object_index];
            m.ram[ram_0782 + e] = 0;
            m.ram[ram_07A1] = e;
            return;
        }
        make(m, i, false);
        hidden(m, i);
        uint8_t n = m.ram[ram_0009_t025_loop_counter];
        if (n == m.ram[ram_000D_t00D]) {   // the first: the sparkle
            m.ram[ram_0012_t012] = i;
            field(m, ram_obj_id, i) = 0x85;
            field(m, ram_obj_ai_script, i) = 0;
            field(m, ram_obj_config, i) = m.ram[ram_000B_t013];
            field(m, ram_061D_obj, i) = m.ram[ram_0011_t016_flag];
            field(m, ram_obj_0634, i) = wheel;
            field(m, ram_078F, i) = m.ram[ram_006C_object_index];
        } else {
            uint8_t k = uint8_t(n - 1);
            field(m, ram_obj_stun_timer, i) = m.read(uint16_t(angles + k));
            field(m, ram_obj_config, i) = wheel;
            field(m, ram_obj_0646, i) = k;
            field(m, ram_obj_0634, i) = 0;
            field(m, ram_061D_obj, i) = m.ram[ram_0012_t012];
        }
    } while (--m.ram[ram_0009_t025_loop_counter] != 0);
}
void make_wheel_04(Machine& m, uint8_t) { make_wheel(m, 0); }
void make_wheel_0A(Machine& m, uint8_t) { make_wheel(m, 1); }

// 05: a pendulum ($7F; slots 3-$12 in the Castle Courtyard).
void make_pendulum(Machine& m, uint8_t) {
    m.ram[ram_0011_t016_flag] = 0;
    m.ram[ram_0001_t064_obj_id] = 0x7F;
    read_entry(m);
    m.ram[ram_000C_t013] = m.ram[ram_0005_t013];
    m.ram[ram_07EC + m.ram[ram_000C_t013]] = 0;
    m.ram[ram_000A_t03B] = m.ram[ram_0006_t018];
    m.ram[ram_000B_tFFF_useless_80] = 0x80;
    m.ram[ram_000D_t00C] = m.read(uint16_t(lbl::tbl_A9C1 + m.ram[ram_000C_t013]));
    for (m.ram[ram_0009_t018] = 0; m.ram[ram_0009_t018] != m.ram[ram_000D_t00C]; m.ram[ram_0009_t018]++) {
        uint8_t i = m.ram[ram_blk_id_hi] == 0x0B ? free_slot(m, 0x03, con_max_obj_enemy_index + 1) : free_slot(m, 1, 0x0D);
        if (!i) return;
        make(m, i);
        hidden(m, i);
        field(m, ram_obj_config, i) = m.ram[ram_0009_t018];
        field(m, ram_061D_obj, i) = m.ram[ram_000A_t03B];
        field(m, ram_obj_stun_timer, i) = m.ram[ram_000B_tFFF_useless_80];
        field(m, ram_obj_0634, i) = m.ram[ram_000C_t013];
        field(m, ram_obj_0646, i) = 0;
    }
}

// 06 / 07: a row of byte-5 rising blocks ($7E / $84), 32 apart.
void make_blocks(Machine& m, uint8_t id) {
    m.ram[ram_0001_t064_obj_id] = id;
    m.ram[ram_0011_t016_flag] = 0;
    read_entry(m);
    m.ram[ram_000B_t012] = m.ram[ram_0006_t018];
    m.ram[ram_000A_t02E_max_pos_X_lo_offset] = m.ram[ram_0005_t013];
    if (!free_slot(m, 1, 0x0D)) return;
    m.ram[ram_000C_t014] = m.read(uint16_t(lbl::tbl_AA2A_pos_Y_lo + m.ram[ram_000B_t012]));
    for (m.ram[ram_0009_t019_pos_X_lo_offset] = 0; m.ram[ram_0009_t019_pos_X_lo_offset] != m.ram[ram_000A_t02E_max_pos_X_lo_offset];
         m.ram[ram_0009_t019_pos_X_lo_offset]++) {
        uint8_t i = free_slot(m, 1, 0x0D);
        if (!i) return;
        make(m, i);
        field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_000C_t014];
        unsigned px = uint8_t(m.ram[ram_0009_t019_pos_X_lo_offset] << 5) + field(m, ram_obj_pos_X_lo, i);
        field(m, ram_obj_pos_X_lo, i) = uint8_t(px);
        if (px > 0xFF) field(m, ram_obj_flags, i) = con_obj_flag_01;
        field(m, ram_05D8_obj, i) = 0x04;
        field(m, ram_obj_config, i) = m.ram[ram_000B_t012];
        field(m, ram_061D_obj, i) = 0;
    }
}
void make_7E(Machine& m, uint8_t) { make_blocks(m, 0x7E); }
void make_84(Machine& m, uint8_t) { make_blocks(m, 0x84); }

// 08 / 09: a dropper ($7B; only one in the Mountain Range's 0A-04, in slot 1) / ($7C).
void make_dropper(Machine& m, uint8_t id) {
    m.ram[ram_0001_t064_obj_id] = id;
    m.ram[ram_0011_t016_flag] = 0;
    read_entry(m);
    m.ram[ram_0008_t050] = m.ram[ram_0005_t013];
    uint8_t i = free_slot(m, 1, 0x0D);
    if (!i) return;
    make(m, i);
    field(m, ram_061D_obj, i) = m.ram[ram_0008_t050];
    field(m, ram_obj_config, i) = 0;
    field(m, ram_obj_stun_timer, i) = 0;
}
void make_7B(Machine& m, uint8_t) {
    if (m.ram[ram_blk_id_hi] == 0x0A && m.ram[ram_blk_id_lo] == 0x04 && field(m, ram_obj_id, 1) == 0x7B) return;
    make_dropper(m, 0x7B);
}
void make_7C(Machine& m, uint8_t) { make_dropper(m, 0x7C); }

// 0B / 0C: a floating platform ($86 up and down / $87 across) at the
// entry, with its turn point (byte 5) and speed (byte 6). The original
// doesn't check for a free slot.
void make_floater(Machine& m, uint8_t id) {
    uint8_t i = free_slot(m, 1, 0x0D);
    if (!i) i = 0x0D;
    field(m, ram_obj_id, i) = id;
    clear_object(m, i);
    platform_start(m, i);   // loc_AE75
    uint8_t k = uint8_t(m.ram[ram_006C_object_index] * 8);
    unsigned borrow = data(m, uint8_t(k + 1)) < m.ram[ram_cam_pos_lo];
    field(m, ram_obj_pos_X_lo, i) = uint8_t(data(m, uint8_t(k + 1)) - m.ram[ram_cam_pos_lo]);
    uint8_t screens = uint8_t(data(m, k) - m.ram[ram_cam_pos_hi] - borrow);
    if (screens != 0) field(m, ram_obj_flags, i) |= uint8_t((screens & con_obj_flag_01) | con_obj_flag_not_visible);
    field(m, ram_obj_pos_Y_lo, i) = data(m, uint8_t(k + 4));
    field(m, ram_obj_0634, i) = data(m, uint8_t(k + 5));
    field(m, ram_obj_0646, i) = data(m, uint8_t(k + 6));
    speed_y_set(m, i);
    speed_x_from_table(m, i);
    if (field(m, ram_obj_0646, i) & 0x80) invert_x(m, i);
}
void make_86(Machine& m, uint8_t) { make_floater(m, 0x86); }
void make_87(Machine& m, uint8_t) { make_floater(m, 0x87); }

// 0D: a stream of drifting platforms ($88): a hidden source, and the ones
// listed in tbl_ABA1 (level X, Y, way and speed each).
void make_stream(Machine& m, uint8_t) {
    uint8_t s = free_slot(m, 1, 0x0D);
    if (!s) s = 0x0D;
    field(m, ram_obj_id, s) = 0x88;
    field(m, ram_obj_stun_timer, s) = 0;
    field(m, ram_obj_flags, s) = con_obj_flag_01 | con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_20 | con_obj_flag_40 | con_obj_flag_not_visible;
    m.ram[ram_000D_t00E_save_X] = s;
    uint8_t which = data(m, uint8_t(m.ram[ram_006C_object_index] * 8 + 7));
    uint16_t list = word(m, uint16_t(lbl::tbl_ABA1 + which));
    m.ram[ram_0008_t019_data] = uint8_t(list);
    m.ram[ram_0008_t019_data + 1] = uint8_t(list >> 8);
    m.ram[ram_000A_t036_loop_counter] = m.read(list);
    m.ram[ram_000C_t018_data_index] = 0x01;
    do {
        uint8_t i = free_slot(m, 1, 0x0D);
        if (!i) i = 0x0D;
        field(m, ram_obj_id, i) = 0x88;
        field(m, ram_obj_stun_timer, i) = 0x01;
        uint8_t k = m.ram[ram_000C_t018_data_index];
        field(m, ram_obj_ai_script, i) = m.read(uint16_t(list + k));
        field(m, ram_obj_pos_X_lo, i) = uint8_t(field(m, ram_obj_ai_script, i) - m.ram[ram_cam_pos_lo]);
        field(m, ram_obj_config, i) = m.read(uint16_t(list + uint8_t(k + 1)));
        field(m, ram_obj_pos_Y_lo, i) = m.read(uint16_t(list + uint8_t(k + 2)));
        field(m, ram_obj_0646, i) = m.read(uint16_t(list + uint8_t(k + 3)));
        m.ram[ram_000C_t018_data_index] = uint8_t(k + 4);
        platform_start(m, i);
        speed_y_set(m, i);
        field(m, ram_obj_spd_X_fr, i) = 0;
        field(m, ram_obj_spd_X_lo, i) = 0;
        show_by_level_x(m, i);
        field(m, ram_obj_flags, i) |= field(m, ram_obj_config, i) & 0x01;
    } while (--m.ram[ram_000A_t036_loop_counter] != 0);
}

// 10 / 11: a special object in slot $1A / $1B (none free: none), at the
// entry's X with Y from the list (10) or the other way (11); its kind
// (ram_079D) marked taken at ram_00F4 waits (ram_078D $80).
void make_special(Machine& m, uint8_t y, bool across) {
    y++;
    m.ram[ram_0007_t01A_data_index] = y;
    uint8_t i = 0x1A;   // sub_9C95_find_object_slot_1A_1B
    while (i < 0x1C && field(m, ram_obj_flags, i) != 0) i++;
    if (i == 0x1C) return;
    field(m, ram_obj_flags, i) = con_obj_flag_02;
    if (across) {
        field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_0002_t04A_lo];
        field(m, ram_obj_pos_X_lo, i) = data(m, y);
    } else {
        field(m, ram_obj_pos_X_lo, i) = m.ram[ram_0002_t04A_lo];
        field(m, ram_obj_pos_Y_lo, i) = data(m, y);
    }
    field(m, ram_078B, i) = data(m, uint8_t(y + 1));
    field(m, ram_0797, i) = data(m, uint8_t(y + 2));
    uint8_t kind = field(m, ram_079D, i) = data(m, uint8_t(y + 3));
    field(m, ram_078D, i) = m.ram[ram_00F4 + kind] ? 0x80 : 0x00;
    field(m, ram_obj_type, i) = con_obj_type_00;
    field(m, ram_obj_anim_id, i) = 0;
    field(m, ram_obj_facing, i) = 0x01;
    field(m, ram_078F, i) = m.ram[ram_006C_object_index];
    field(m, ram_0799, i) = 0;
    field(m, ram_079B, i) = 0;
}
void make_special_10(Machine& m, uint8_t y) { make_special(m, y, false); }
void make_special_11(Machine& m, uint8_t y) { make_special(m, y, true); }

using Creator = void (*)(Machine&, uint8_t);

// tbl_A04F (0E / 0F: as 0A, unused).
constexpr Creator kCreators[0x12] = {
    make_bridge, make_arm, make_7D, make_82, make_wheel_04, make_pendulum, make_7E, make_84,
    make_7B, make_7C, make_wheel_0A, make_86, make_87, make_stream, make_wheel_0A, make_wheel_0A,
    make_special_10, make_special_11,
};

// Entry ram_006C's creator (at data index y); its jump address in $08.
void create(Machine& m, uint8_t y) {
    uint8_t k = data(m, y);
    uint16_t at = word(m, uint16_t(lbl::tbl_A04F + uint8_t(k * 2)));
    m.ram[ram_0008_t01A_data] = uint8_t(at);
    m.ram[ram_0008_t01A_data + 1] = uint8_t(at >> 8);
    if (k < 0x12) {
        kCreators[k](m, y);
        return;
    }
    no_handler("level object creator", at);
}

// The entry at index k's position relative to the camera into $02/$03.
uint8_t entry_offset(Machine& m, uint8_t k, uint16_t hi_addr, uint16_t lo_addr) {
    uint8_t hi = data(m, k);
    m.ram[hi_addr] = hi;
    m.ram[lo_addr] = data(m, uint8_t(k + 1));
    unsigned borrow = m.ram[lo_addr] < m.ram[ram_cam_pos_lo];
    m.ram[ram_0002_t04A_lo] = uint8_t(m.ram[lo_addr] - m.ram[ram_cam_pos_lo]);
    m.ram[ram_0003_t01E_hi] = uint8_t(hi - m.ram[ram_cam_pos_hi] - borrow);
    return hi;
}

// The vertical entry's screen-relative height (in 240-line screens) in
// view: `up_limit_equal` lets $B9 itself through when above.
enum class Seen { Yes, Before, After };

Seen vertical_view(Machine& m, uint8_t hi, uint8_t width_k, bool up_limit_equal, uint16_t sum_addr) {
    uint8_t cam_hi = m.ram[ram_cam_pos_hi];
    uint8_t& lo = m.ram[ram_0002_t04A_lo];
    uint8_t& hi3 = m.ram[ram_0003_t01E_hi];
    if (hi3 & 0x80) {   // above the camera
        uint8_t d = uint8_t(cam_hi - hi);
        if (d != 0) {
            if (d != 1) return Seen::Before;
            unsigned sum = lo + 0x10;
            lo = uint8_t(sum);
            hi3 = uint8_t(hi3 + (sum >> 8));
        }
        unsigned sum = lo + data(m, width_k);
        m.ram[sum_addr] = uint8_t(sum);
        uint8_t high = uint8_t(hi3 + (sum >> 8));
        m.ram[sum_addr + 1] = high;
        if (high != 0 || m.ram[sum_addr] >= 0xB9) return Seen::Before;
        return Seen::Yes;
    }
    uint8_t d = uint8_t(hi - cam_hi);   // below
    if (d != 0) {
        if (d != 1) return Seen::After;
        if (lo < 0x10) hi3--;
        lo = uint8_t(lo - 0x10);
    }
    if (hi3 == 0 && lo < 0xB9) return Seen::Yes;
    unsigned borrow = lo < data(m, width_k);
    m.ram[sum_addr] = uint8_t(lo - data(m, width_k));
    uint8_t high = uint8_t(hi3 - borrow);
    m.ram[sum_addr + 1] = high;
    if (high != 0) return Seen::After;
    if (m.ram[sum_addr] < 0xB9 || (up_limit_equal && m.ram[sum_addr] == 0xB9)) return Seen::Yes;
    return Seen::After;
}

// $37 lower on the screen: the status bar.
void below_status_bar(Machine& m) {
    unsigned sum = m.ram[ram_0002_t04A_lo] + 0x37;
    m.ram[ram_0002_t04A_lo] = uint8_t(sum);
    m.ram[ram_0003_t01E_hi] = uint8_t(m.ram[ram_0003_t01E_hi] + (sum >> 8));
}

}  // namespace

// --- Objects $86-$88 -------------------------------------------------------------------------

// sub_AF1C / sub_AF40: the 24-bit level position (script:config:ram_061D,
// relative to its start) moved by the speed across / up and down.
void add_speed_to_offset(Machine& m, uint8_t x, uint8_t fr, uint8_t lo) {
    unsigned a = fr + field(m, ram_obj_ai_script, x);
    field(m, ram_obj_ai_script, x) = uint8_t(a);
    unsigned b = lo + field(m, ram_obj_config, x) + (a >> 8);
    field(m, ram_obj_config, x) = uint8_t(b);
    field(m, ram_061D_obj, x) = uint8_t(((lo & 0x80) ? 0xFF : 0x00) + field(m, ram_061D_obj, x) + (b >> 8));
}

// sub_ADBE / sub_AE23: past its turn point (ram_obj_0634 from the start)
// it is pulled back (tbl_AE50 by ram_obj_0646 bits 4-5), else it moves at
// its set speed the way it went.
bool past_turn(Machine& m, uint8_t x) {
    uint8_t lo = field(m, ram_obj_config, x), hi = field(m, ram_061D_obj, x);   // sub_ADEB
    m.ram[ram_0000_t0BA_lo] = lo;
    m.ram[ram_0001_t06B_hi] = hi;
    if (hi & 0x80) {
        uint16_t v = uint16_t(-(hi << 8 | lo));
        m.ram[ram_0000_t0BA_lo] = uint8_t(v);
        m.ram[ram_0001_t06B_hi] = uint8_t(v >> 8);
    }
    return m.ram[ram_0001_t06B_hi] != 0 || m.ram[ram_0000_t0BA_lo] >= field(m, ram_obj_0634, x);   // sub_AE05
}

uint8_t pull_index(Machine& m, uint8_t x) {   // sub_AE11
    uint8_t k = uint8_t((field(m, ram_obj_0646, x) & 0x30) >> 2);
    if (!(field(m, ram_061D_obj, x) & 0x80)) k = uint8_t(k + 2);
    return k;
}

void spring_x(Machine& m, uint8_t x) {
    if (past_turn(m, x)) {
        uint8_t k = pull_index(m, x);
        uint16_t v = uint16_t((field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x)) + word(m, uint16_t(lbl::tbl_AE50_speed + k)));
        field(m, ram_obj_spd_X_fr, x) = uint8_t(v);
        field(m, ram_obj_spd_X_lo, x) = uint8_t(v >> 8);
        return;
    }
    uint8_t was = field(m, ram_obj_spd_X_lo, x);
    speed_x_from_table(m, x);
    if (was & 0x80) invert_x(m, x);
}

void spring_y(Machine& m, uint8_t x) {
    if (past_turn(m, x)) {
        uint8_t k = pull_index(m, x);
        uint16_t v = uint16_t((field(m, ram_obj_spd_Y_lo, x) << 8 | field(m, ram_obj_spd_Y_fr, x)) + word(m, uint16_t(lbl::tbl_AE50_speed + k)));
        field(m, ram_obj_spd_Y_fr, x) = uint8_t(v);
        field(m, ram_obj_spd_Y_lo, x) = uint8_t(v >> 8);
        return;
    }
    uint8_t was = field(m, ram_obj_spd_Y_lo, x);
    speed_y_from_table(m, x);
    if (was & 0x80) invert_y(m, x);
}

// 86: floating up and down; a screen away it goes once past $60-$9F,
// moving the entry edge it came from.
void obj_86(Machine& m, uint8_t x) {
    add_speed_to_offset(m, x, field(m, ram_obj_spd_Y_fr, x), field(m, ram_obj_spd_Y_lo, x));
    spring_y(m, x);
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_X_lo, x) = 0;
    if (!(field(m, ram_obj_flags, x) & con_obj_flag_01)) {   // loc_AD2D
        show(m, x);
        return;
    }
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    if (px >= 0xA0 || px < 0x60) return;
    uint8_t e = release(m, x);
    if (px < 0x80)
        m.ram[ram_07A2] = e;
    else
        m.ram[ram_07A1] = e;
}

// 87: floating across; shown within $7F of the screen's middle, and gone
// once $180 beyond it (its entry edge moved back).
void obj_87(Machine& m, uint8_t x) {
    add_speed_to_offset(m, x, field(m, ram_obj_spd_X_fr, x), field(m, ram_obj_spd_X_lo, x));
    spring_x(m, x);
    field(m, ram_obj_spd_Y_fr, x) = 0;
    field(m, ram_obj_spd_Y_lo, x) = 0;
    find_list(m);   // loc_ACA0
    unsigned mid = unsigned(m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]) + 0x80;   // sub_AD1F
    m.ram[ram_0002_t036_flag] = 0;
    uint8_t k = uint8_t(field(m, ram_078F, x) * 8);
    uint16_t start = uint16_t(data(m, k) << 8 | data(m, uint8_t(k + 1)));
    uint16_t rel = uint16_t(start - mid);
    m.ram[ram_0000_t0BB_lo] = uint8_t(rel);
    m.ram[ram_0001_t06A_hi] = uint8_t(rel >> 8);
    uint16_t at = uint16_t(rel + (field(m, ram_061D_obj, x) << 8 | field(m, ram_obj_config, x)));   // sub_AD78
    if (at & 0x8000) at = uint16_t(-at);
    m.ram[ram_0004_t026_lo] = uint8_t(at);
    m.ram[ram_0005_t01B_hi] = uint8_t(at >> 8);
    if (at < 0x007F)
        show(m, x);
    else
        hide(m, x);
    if (rel & 0x8000) {
        m.ram[ram_0002_t036_flag] = 0xFF;
        rel = uint16_t(-rel);
        m.ram[ram_0000_t0BB_lo] = uint8_t(rel);
        m.ram[ram_0001_t06A_hi] = uint8_t(rel >> 8);
    }
    at = uint16_t(at + 0x0180);
    m.ram[ram_0004_t026_lo] = uint8_t(at);
    m.ram[ram_0005_t01B_hi] = uint8_t(at >> 8);
    if (at > rel) return;
    uint8_t e = release(m, x);
    if (m.ram[ram_0002_t036_flag] & 0x80) {
        if ((m.ram[ram_07A1] & 0x80) || e >= m.ram[ram_07A1]) m.ram[ram_07A1] = e;
    } else if (e < m.ram[ram_07A2]) {
        m.ram[ram_07A2] = e;
    }
}

// 88: drifting up or down (ram_obj_0646 bit 7: up); past $38 / $E0 it
// starts again at the other end as a fresh object (the player riding it
// lets go).
void obj_88(Machine& m, uint8_t x) {
    uint8_t y = field(m, ram_obj_pos_Y_lo, x);
    bool up = field(m, ram_obj_0646, x) & 0x80;
    if (up ? y < 0x38 : y >= 0xE0) {   // sub_AC1F
        m.ram[ram_0000_t0B0_object_index] = x;
        uint8_t i = free_slot(m, 1, 0x0D);
        if (!i) i = 0x0D;
        m.ram[ram_0001_tFFF_useless] = i;
        field(m, ram_obj_id, i) = 0x88;
        clear_object(m, i);
        field(m, ram_obj_ai_script, i) = field(m, ram_obj_ai_script, x);
        field(m, ram_obj_config, i) = field(m, ram_obj_config, x);
        field(m, ram_obj_0646, i) = field(m, ram_obj_0646, x);
        field(m, ram_obj_stun_timer, i) = field(m, ram_obj_stun_timer, x);
        field(m, ram_obj_flags, i) = uint8_t(field(m, ram_obj_flags, x) | con_obj_flag_not_visible);
        field(m, ram_078F, i) = field(m, ram_078F, x);
        field(m, ram_obj_pos_X_lo, i) = field(m, ram_obj_pos_X_lo, x);
        field(m, ram_obj_spd_X_fr, i) = 0;
        speed_y_set(m, i);
        platform_look(m, i);
        field(m, ram_obj_pos_Y_lo, i) = up ? 0xE0 : 0x38;
        if (m.ram[ram_0081_damage_type] == 0x01 && m.ram[ram_0091_object_index] == x) m.ram[ram_0081_damage_type]--;
        delete_object(m, x);
        return;
    }
    if (field(m, ram_obj_stun_timer, x) != 0) show_by_level_x(m, x);
}

}  // namespace game::objects::level

namespace game::objects {

using namespace level;

// loc_0x009D40: across, at the start: the entries on the screen made.
void load_level_objects_across(Machine& m) {
    m.ram[ram_0096_flag] = 0;
    if (!find_list(m)) return;
    m.ram[ram_0096_flag] = 0x01;
    m.ram[ram_07A1] = 0;
    m.ram[ram_07A2] = 0;
    for (uint8_t e = 0; e < 0x0D; e++) m.ram[ram_0782 + e] = 0;
    m.ram[ram_006C_object_index] = 0;   // sub_9E2D
    for (;; m.ram[ram_006C_object_index]++) {
        uint8_t k = uint8_t(m.ram[ram_006C_object_index] * 8);
        if (data(m, k) == 0xFF) break;
        entry_offset(m, k, ram_0001_t066_hi, ram_0000_tFFC_useless_lo);
        uint8_t screens = m.ram[ram_0003_t01E_hi];
        k = uint8_t(k + 2);
        if (screens != 0) {
            if (screens & 0x80) {   // before the screen: in if it reaches into it
                unsigned sum = m.ram[ram_0002_t04A_lo] + data(m, k);
                m.ram[ram_0004_tFFD_useless] = uint8_t(sum);
                m.ram[ram_0005_tFF7_useless] = uint8_t(screens + (sum >> 8));
                if (m.ram[ram_0005_tFF7_useless] != 0) {
                    m.ram[ram_07A1] = m.ram[ram_006C_object_index];
                    continue;
                }
            } else {
                unsigned borrow = m.ram[ram_0002_t04A_lo] < data(m, k);
                m.ram[ram_0004_tFFD_useless] = uint8_t(m.ram[ram_0002_t04A_lo] - data(m, k));
                m.ram[ram_0005_tFF7_useless] = uint8_t(screens - borrow);
                if (m.ram[ram_0005_tFF7_useless] != 0) break;
            }
        }
        m.ram[ram_0782 + m.ram[ram_006C_object_index]] = 0x01;   // bra_9E82
        create(m, uint8_t(k + 1));
    }
    m.ram[ram_07A2] = m.ram[ram_006C_object_index];   // bra_9E27_exit
}

// sub_0x009D27: up and down, at the start.
void load_level_objects_vertical(Machine& m) {
    m.ram[ram_0096_flag] = 0;
    if (!find_list(m)) return;
    m.ram[ram_0096_flag] = 0x01;
    m.ram[ram_07A1] = 0;
    m.ram[ram_07A2] = 0;
    m.ram[ram_006C_object_index] = 0;   // sub_9D59
    for (;; m.ram[ram_006C_object_index]++) {
        uint8_t k = uint8_t(m.ram[ram_006C_object_index] * 8);
        if (data(m, k) == 0xFF) break;
        uint8_t hi = entry_offset(m, k, ram_0001_t065_hi, ram_0000_tFFB_useless_lo);
        m.ram[ram_0007_t01C_data_index] = uint8_t(k + 2);
        Seen seen = vertical_view(m, hi, uint8_t(k + 2), false, ram_0004_t01F_lo);
        if (seen == Seen::After) break;
        if (seen == Seen::Before) {   // bra_9DEE
            m.ram[ram_07A1] = m.ram[ram_006C_object_index];
            continue;
        }
        below_status_bar(m);   // bra_9DFE
        create(m, uint8_t(m.ram[ram_0007_t01C_data_index] + 1));
    }
    m.ram[ram_07A2] = m.ram[ram_006C_object_index];   // bra_9D53_exit
}

// sub_0x009FBA: across, while scrolling: the next entry before or after
// the screen as it comes into view (by the way the camera moves).
void load_level_objects_scrolling(Machine& m) {
    if (m.ram[ram_0096_flag] == 0) return;
    uint8_t dir = m.ram[ram_camera_movement_direction];
    if (dir > 1) return;
    uint8_t e = dir ? m.ram[ram_07A2] : m.ram[ram_07A1];
    if (!dir && (e & 0x80)) return;
    if (m.ram[ram_0782 + e] != 0) return;
    uint8_t k = uint8_t(e * 8);
    if (dir && data(m, k) == 0xFF) return;
    entry_offset(m, k, dir ? ram_0001_t069_hi : ram_0001_t068_hi, dir ? ram_0000_tFFF_useless_lo : ram_0000_tFFE_useless_lo);
    k = uint8_t(k + 2);
    uint8_t screens = m.ram[ram_0003_t01E_hi];
    if (screens != 0) {
        if (!dir) {
            unsigned sum = m.ram[ram_0002_t04A_lo] + data(m, k);
            m.ram[ram_0004_tFFE_useless] = uint8_t(sum);
            m.ram[ram_0005_tFF9_useless] = uint8_t(screens + (sum >> 8));
            if (m.ram[ram_0005_tFF9_useless] != 0) return;
        } else {
            if (screens & 0x80) return;
            unsigned borrow = m.ram[ram_0002_t04A_lo] < data(m, k);
            m.ram[ram_0004_tFFF_useless] = uint8_t(m.ram[ram_0002_t04A_lo] - data(m, k));
            m.ram[ram_0005_tFFA_useless] = uint8_t(screens - borrow);
            if (m.ram[ram_0005_tFFA_useless] != 0) return;
        }
    }
    m.ram[ram_0782 + e] = 0x01;
    if (dir)
        m.ram[ram_07A2]++;
    else
        m.ram[ram_07A1]--;
    m.ram[ram_006C_object_index] = e;   // loc_A03B
    create(m, uint8_t(k + 1));
}

// sub_0x009EE6: up and down, while scrolling.
void load_level_objects_vertical_scrolling(Machine& m) {
    if (m.ram[ram_0096_flag] == 0) return;
    uint8_t dir = m.ram[ram_camera_movement_direction];
    if (dir > 1) return;
    uint8_t e = dir ? m.ram[ram_07A2] : m.ram[ram_07A1];
    if (!dir && (e & 0x80)) return;
    uint8_t k = uint8_t(e * 8);
    if (data(m, k) == 0xFF) return;
    uint8_t hi = entry_offset(m, k, ram_0001_t067_hi, ram_0000_tFFD_useless_lo);
    m.ram[ram_0007_t01D_data_index] = uint8_t(k + 2);
    if (vertical_view(m, hi, uint8_t(k + 2), true, ram_0004_t027) != Seen::Yes) return;
    m.ram[ram_006C_object_index] = e;   // bra_9F7D
    if (dir) {
        if (++m.ram[ram_07A2] == 0) m.ram[ram_07A1]--;   // (the original's INC falls into the DEC at 0)
    } else {
        m.ram[ram_07A1]--;
    }
    below_status_bar(m);
    create(m, uint8_t(m.ram[ram_0007_t01D_data_index] + 1));
}

}  // namespace game::objects
