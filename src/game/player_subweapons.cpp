// player_subweapons.cpp: the subweapons in flight (from bank_9C.asm).
//
// They use object slots 14-16. ram_obj_stun_timer is the state (0, 2, 4,
// ...), ram_obj_ai_subscript a frame counter (first the delay before the
// throw, tbl_B478), ram_obj_config the damage, and ram_061D_obj is set
// when it hit something. A subweapon is gone once its X is 0 (sub_AE52
// then frees the slot). ram_0010 is the thrower's slot: 0 for the player,
// 1 for the doppelganger's (doppelganger_subweapon).
#include <stdexcept>
#include <utility>

#include "game/player_internal.h"

namespace game::player {

namespace {

uint8_t thrower(Machine& m) { return m.ram[ram_0010_t01C_object_index]; }

void advance(Machine& m, uint8_t i) { m.ram[ram_obj_stun_timer + i] += 2; }

void set_object_speed_y(Machine& m, uint8_t i, uint16_t speed) {
    m.ram[ram_obj_spd_Y_lo + i] = uint8_t(speed >> 8);
    m.ram[ram_obj_spd_Y_fr + i] = uint8_t(speed);
}

uint16_t object_speed_x(Machine& m, uint8_t i) {
    return uint16_t(m.ram[ram_obj_spd_X_lo + i] << 8 | m.ram[ram_obj_spd_X_fr + i]);
}

uint16_t object_speed_y(Machine& m, uint8_t i) {
    return uint16_t(m.ram[ram_obj_spd_Y_lo + i] << 8 | m.ram[ram_obj_spd_Y_fr + i]);
}

uint8_t distance(uint8_t a, uint8_t b) { return a >= b ? uint8_t(a - b) : uint8_t(b - a); }

using objects::animate;
using objects::prepare_animation;

// loc_AF54: thrown: it may hit everything again, and its damage
// (tbl_AF67_subweapon_damage).
void thrown(Machine& m, uint8_t i) {
    clear_hit_flags(m, i);
    advance(m, i);
    m.ram[ram_obj_config + i] = m.read(uint16_t(lbl::tbl_AF67_subweapon_damage + m.ram[ram_obj_id + i]));
}

// (widescreen gameplay) past the screen's sides a screen over, so that
// it flies on through the margins (game/wide_gameplay.h); X 0 being
// "gone", it skips over it.
void follow_wide(Machine& m, uint8_t i, uint8_t before) {
    if (wide::margin(m) == 0 || before == 0) return;
    wide::follow_x(m, i, before);
    if (m.ram[ram_obj_pos_X_lo + i] == 0)
        wide::set_object_x(m, i, wide::object_x(m, i) + (int8_t(m.ram[ram_obj_spd_X_lo + i]) < 0 ? -1 : 1));
}

// sub_B916_move_object_X_axis (not once its X is 0), sub_B92F_move_object_Y_axis.
void move_object_x(Machine& m, uint8_t i) {
    uint8_t before = m.ram[ram_obj_pos_X_lo + i];
    if (before == 0) return;
    unsigned fraction = m.ram[ram_obj_pos_X_fr + i] + m.ram[ram_obj_spd_X_fr + i];
    m.ram[ram_obj_pos_X_fr + i] = uint8_t(fraction);
    m.ram[ram_obj_pos_X_lo + i] = uint8_t(m.ram[ram_obj_pos_X_lo + i] + m.ram[ram_obj_spd_X_lo + i] + (fraction >> 8));
    follow_wide(m, i, before);
}

void move_object_y(Machine& m, uint8_t i) {
    unsigned fraction = m.ram[ram_obj_pos_Y_fr + i] + m.ram[ram_obj_spd_Y_fr + i];
    m.ram[ram_obj_pos_Y_fr + i] = uint8_t(fraction);
    m.ram[ram_obj_pos_Y_lo + i] = uint8_t(m.ram[ram_obj_pos_Y_lo + i] + m.ram[ram_obj_spd_Y_lo + i] + (fraction >> 8));
}

// loc_B951: it moves with the screen when the camera does.
void scroll_object(Machine& m, uint8_t i) {
    uint8_t before = m.ram[ram_obj_pos_X_lo + i];
    if (m.ram[ram_blk_scroll_type] & 0x80) {
        m.ram[ram_obj_pos_Y_lo + i] += m.ram[ram_006E_cam_speed];
    } else {
        m.ram[ram_obj_pos_X_lo + i] -= m.ram[ram_006E_cam_speed];
        follow_wide(m, i, before);
    }
}

void fly(Machine& m, uint8_t i) {
    move_object_x(m, i);
    move_object_y(m, i);
    scroll_object(m, i);
}

// ofs_035_01_B45C_00 (most subweapons): hidden until the throw, after a
// delay per subweapon (sub_B46E, tbl_B478).
void start_delay(Machine& m, uint8_t i) { m.ram[ram_obj_ai_subscript + i] = m.read(uint16_t(lbl::tbl_B478 + m.ram[ram_obj_id + i])); }

void start(Machine& m, uint8_t i) {
    start_delay(m, i);
    m.ram[ram_obj_flags + i] &= uint8_t(~con_obj_flag_01);   // (widescreen gameplay: from the screen)
    m.ram[ram_obj_pos_X_lo + i] = 0;
    m.ram[ram_obj_pos_Y_lo + i] = 0;
    advance(m, i);
}

bool waiting(Machine& m, uint8_t i) { return --m.ram[ram_obj_ai_subscript + i] != 0; }

// The speed for the player's facing from a table of two (.dbyt).
uint16_t speed_by_facing(Machine& m, uint16_t table) { return word_be(m, uint16_t(table + m.ram[ram_plr_facing] * 2)); }

void from_player(Machine& m, uint8_t i, uint8_t dy) {
    m.ram[ram_obj_pos_X_lo + i] = m.ram[ram_plr_pos_X_lo];
    m.ram[ram_obj_pos_Y_lo + i] = uint8_t(m.ram[ram_plr_pos_Y_lo] - dy);
}

// --- Axe (01) --------------------------------------------------------------------------

void axe_throw(Machine& m, uint8_t i) {   // ofs_035_01_B495_01
    if (waiting(m, i)) return;
    play_sound(m, con_sfx_throw_axe);
    prepare_animation(m, i, con_obj_type_00, 8);
    set_object_speed_x(m, i, speed_by_facing(m, lbl::tbl_B483_spd_X));
    set_object_speed_y(m, i, word_be(m, lbl::tbl_B487_spd_Y_FA80));
    m.ram[ram_obj_facing + i] = 0;
    from_player(m, i, 0);
    thrown(m, i);
}

void axe_fly(Machine& m, uint8_t i) {   // ofs_035_01_B4D7_02: an arc
    set_object_speed_y(m, i, uint16_t(object_speed_y(m, i) + 0x0040));
    animate(m, i);
    fly(m, i);
}

// --- Boomerang (02) ----------------------------------------------------------------------

void boomerang_throw(Machine& m, uint8_t i) {   // ofs_035_02_B4F4_01
    if (waiting(m, i)) return;
    prepare_animation(m, i, con_obj_type_00, 7);
    uint8_t t = thrower(m);
    set_object_speed_x(m, i, word_be(m, uint16_t(lbl::tbl_B489_spd_X + m.ram[ram_obj_facing + t] * 2)));
    m.ram[ram_obj_facing + i] = 0;
    m.ram[ram_obj_pos_X_lo + i] = m.ram[ram_obj_pos_X_lo + t];
    m.ram[ram_obj_pos_Y_lo + i] = uint8_t(m.ram[ram_obj_pos_Y_lo + t] - 4);
    thrown(m, i);
}

void boomerang_spin(Machine& m, uint8_t i) {   // bra_B55B
    if ((m.ram[ram_frm_cnt] & 0x0F) == 0) play_sound(m, con_sfx_15);
    animate(m, i);
    move_object_x(m, i);
    scroll_object(m, i);
}

// ofs_035_02_B52D_02: on the way out it turns at the screen's edges or
// when something sends it back (ram_061D_obj 3).
void boomerang_out(Machine& m, uint8_t i) {
    uint8_t x = m.ram[ram_obj_pos_X_lo + i];
    bool edge = x >= 0xF1 || x < 0x10;
    if (int margin = wide::margin(m)) {   // (widescreen gameplay) the margins' sides
        int sx = wide::object_x(m, i);
        edge = sx >= 0xF1 + margin || sx < 0x10 - margin;
    }
    if ((m.ram[ram_061D_obj + i] & 0x0F) == 3 || edge) {
        clear_hit_flags(m, i);
        set_object_speed_x(m, i, uint16_t(-object_speed_x(m, i)));
        advance(m, i);
    }
    boomerang_spin(m, i);
}

// ofs_035_02_B56F_03: on the way back the thrower catches it.
void boomerang_back(Machine& m, uint8_t i) {
    uint8_t t = thrower(m);
    if (distance(m.ram[ram_obj_pos_X_lo + t], m.ram[ram_obj_pos_X_lo + i]) < 0x10 &&
        distance(m.ram[ram_obj_pos_Y_lo + t], m.ram[ram_obj_pos_Y_lo + i]) < 0x10) {
        m.ram[ram_obj_pos_X_lo + i] = 0;
        return;
    }
    boomerang_spin(m, i);
}

// --- Dagger (03) and Grant's dagger (08) ------------------------------------------------

void dagger_throw(Machine& m, uint8_t i) {   // ofs_035_03_B6B2_01
    if (waiting(m, i)) return;
    play_sound(m, con_sfx_throw_dagger);
    m.ram[ram_obj_type + i] = con_obj_type_00;
    m.ram[ram_obj_anim_id + i] = 0x4E;
    m.ram[ram_obj_facing + i] = m.ram[ram_plr_facing];
    set_object_speed_x(m, i, speed_by_facing(m, lbl::tbl_B48D_spd_X));
    set_object_speed_y(m, i, 0);
    from_player(m, i, 4);
    thrown(m, i);
}

void dagger_fly(Machine& m, uint8_t i) {   // ofs_035_03_B6F4_02: gone once it hit
    if (m.ram[ram_061D_obj + i] != 0) {
        m.ram[ram_obj_pos_X_lo + i] = 0;
        return;
    }
    fly(m, i);
}

// sub_B59B: Grant on a wall (state 46) or ceiling (48) throws another way:
// the row of his throw tables (tbl_B708), or -1 (also for the partner).
int grant_throw_row(Machine& m) {
    if (thrower(m) == 1) return -1;
    for (uint8_t y = 0;; y += 2) {
        uint8_t s = m.read(uint16_t(lbl::tbl_B708 + y));
        if (s == 0xFF) return -1;
        if (s == state(m)) return m.read(uint16_t(lbl::tbl_B708 + y + 1));
    }
}

// ofs_035_08_B62A_01 (tbl_B72E: animation, X, Y, facing flip, speeds for
// facing right and left).
void grant_dagger_throw(Machine& m, uint8_t i) {
    if (waiting(m, i)) return;
    uint8_t t = thrower(m);
    uint8_t x = m.ram[ram_obj_pos_X_lo + t], y = m.ram[ram_obj_pos_Y_lo + t], facing = m.ram[ram_obj_facing + t];
    play_sound(m, con_sfx_throw_dagger);
    int row = grant_throw_row(m);
    uint16_t r = uint16_t(lbl::tbl_B72E + (row < 0 ? 0 : uint8_t(row * 12)));
    m.ram[ram_obj_anim_id + i] = m.read(r);
    m.ram[ram_obj_pos_X_lo + i] = uint8_t(m.read(uint16_t(r + 1)) + x);
    m.ram[ram_obj_pos_Y_lo + i] = uint8_t(m.read(uint16_t(r + 2)) + y);
    if (thrower(m) != 1 && state(m) == con_plr_state_normal_atk_duck) m.ram[ram_obj_pos_Y_lo + i] += 6;
    m.ram[ram_obj_facing + i] = facing ^ m.read(uint16_t(r + 3));
    if (m.ram[ram_obj_facing + i]) r += 4;
    set_object_speed_x(m, i, word_be(m, uint16_t(r + 4)));
    set_object_speed_y(m, i, word_be(m, uint16_t(r + 6)));
    m.ram[ram_obj_type + i] = con_obj_type_00;
    thrown(m, i);
}

// ofs_035_09_B5B9_01: Grant's axe (tbl_B70D: X, Y, facing flip, speeds).
void grant_axe_throw(Machine& m, uint8_t i) {
    if (waiting(m, i)) return;
    uint8_t t = thrower(m);
    uint8_t x = m.ram[ram_obj_pos_X_lo + t], y = m.ram[ram_obj_pos_Y_lo + t], facing = m.ram[ram_obj_facing + t];
    play_sound(m, con_sfx_throw_axe);
    int row = grant_throw_row(m);
    uint16_t r = uint16_t(lbl::tbl_B70D + (row < 0 ? 0 : uint8_t(row * 11)));
    m.ram[ram_obj_pos_X_lo + i] = uint8_t(m.read(r) + x);
    m.ram[ram_obj_pos_Y_lo + i] = uint8_t(m.read(uint16_t(r + 1)) + y);
    m.ram[ram_obj_facing + i] = facing ^ m.read(uint16_t(r + 2));
    if (m.ram[ram_obj_facing + i]) r += 4;
    set_object_speed_x(m, i, word_be(m, uint16_t(r + 3)));
    set_object_speed_y(m, i, word_be(m, uint16_t(r + 5)));
    prepare_animation(m, i, con_obj_type_00, 8);
    thrown(m, i);
}

// --- Holy water (04) ---------------------------------------------------------------------

void holy_water_throw(Machine& m, uint8_t i) {   // ofs_035_04_B752_01
    if (waiting(m, i)) return;
    m.ram[ram_obj_type + i] = con_obj_type_00;
    m.ram[ram_obj_anim_id + i] = 0x52;
    set_object_speed_x(m, i, speed_by_facing(m, lbl::tbl_B491_spd_X));
    set_object_speed_y(m, i, 0xFE80);
    m.ram[ram_obj_facing + i] = m.ram[ram_plr_facing];
    from_player(m, i, 0);
    thrown(m, i);
}

// ofs_035_04_B792_02: falls until it reaches the floor
// (sub_0x03FC2E_check_for_reaching_position), then bursts into flames.
void holy_water_fall(Machine& m, uint8_t i) {
    if (objects::block_at_object(m, i, 0x00, 0x08) != 0) {
        play_sound(m, con_sfx_16);
        clear_hit_flags(m, i);
        m.ram[ram_obj_ai_subscript + i] = 0x4C;
        prepare_animation(m, i, con_obj_type_00, 0x0C);
        advance(m, i);
        return;
    }
    set_object_speed_y(m, i, uint16_t(object_speed_y(m, i) + 0x0020));
    fly(m, i);
}

// ofs_035_04_B7D0_03: the flames burn 76 frames, hitting again every 16.
void holy_water_burn(Machine& m, uint8_t i) {
    if (--m.ram[ram_obj_ai_subscript + i] == 0) {
        m.ram[ram_obj_pos_X_lo + i] = 0;
        return;
    }
    if ((m.ram[ram_frm_cnt] & 0x0F) == 0) clear_hit_flags(m, i);
    animate(m, i);
    scroll_object(m, i);
}

// --- Fire magic (05) ---------------------------------------------------------------------

// ofs_035_05_B390_01: a flame 24 pixels in front of Sypha.
void fire_cast(Machine& m, uint8_t i) {
    if (waiting(m, i)) return;
    play_sound(m, con_sfx_24);
    uint8_t t = thrower(m);
    uint8_t x = m.ram[ram_obj_pos_X_lo + t], y = m.ram[ram_obj_pos_Y_lo + t], facing = m.ram[ram_obj_facing + t];
    m.ram[ram_obj_anim_cnt + i] = 0;
    m.ram[ram_obj_type + i] = con_obj_type_02;
    m.ram[ram_obj_anim_timer + i] = 1;
    m.ram[ram_obj_pos_Y_lo + i] = uint8_t(y - 8);
    m.ram[ram_obj_facing + i] = facing;
    m.ram[ram_obj_pos_X_lo + i] = facing ? uint8_t(x - 0x18) : uint8_t(x + 0x18);
    thrown(m, i);
}

// sub_B3F6: the flame's frames (tbl_B440: a step forward, frames,
// animation). True at the end.
bool flame_frames(Machine& m, uint8_t i) {
    m.ram[ram_obj_spd_X_fr + i] = 0;
    if (--m.ram[ram_obj_anim_timer + i] != 0) {
        m.ram[ram_obj_spd_X_lo + i] = 0;
        return false;
    }
    uint8_t row = uint8_t(m.ram[ram_obj_anim_cnt + i] * 3);
    uint8_t step = m.read(uint16_t(lbl::tbl_B440 + row));
    if (step == 0xFF) return true;
    m.ram[ram_obj_spd_X_lo + i] = m.ram[ram_obj_facing + i] ? uint8_t(-step) : step;
    m.ram[ram_obj_anim_timer + i] = m.read(uint16_t(lbl::tbl_B440 + row + 1));
    m.ram[ram_obj_anim_id + i] = m.read(uint16_t(lbl::tbl_B440 + row + 2));
    m.ram[ram_obj_anim_cnt + i]++;
    return false;
}

void fire_burn(Machine& m, uint8_t i) {   // ofs_035_05_B3DC_02
    if (flame_frames(m, i)) {
        m.ram[ram_obj_id + i] = 0;
        m.ram[ram_obj_pos_X_lo + i] = 0;
        m.ram[ram_obj_pos_Y_lo + i] = 0;
        m.ram[ram_obj_anim_id + i] = 0;
        return;
    }
    move_object_x(m, i);
    scroll_object(m, i);
}

// --- Ice magic (06) ----------------------------------------------------------------------
// Three pieces fly out at different angles; each shows on both sides of
// the player in turn (the other side's X in ram_obj_ai_script /
// ram_05D8_obj). Ending over water (blocks of kinds 2, 3 in areas $3x)
// freezes it (level script state 1A).

// The first piece (slot 14) sets up all three (also ofs_035_07_B03A_00).
void three_pieces(Machine& m, uint8_t i) {
    start_delay(m, i);
    uint8_t delay = uint8_t(m.ram[ram_obj_ai_subscript + i] + 1);
    m.ram[ram_obj_ai_subscript + i + 1] = delay;
    m.ram[ram_obj_ai_subscript + i + 2] = delay;
    for (uint8_t j = i; j < i + 3; j++) {
        m.ram[ram_obj_pos_X_lo + j] = 0;
        m.ram[ram_obj_pos_Y_lo + j] = 0;
    }
    advance(m, i);
}

void ice_start(Machine& m, uint8_t i) {   // ofs_035_06_B7EA_00
    m.ram[ram_obj_id + i + 1] = m.ram[ram_obj_id + i];
    m.ram[ram_obj_id + i + 2] = m.ram[ram_obj_id + i];
    three_pieces(m, i);
    m.ram[ram_obj_stun_timer + i + 1] = m.ram[ram_obj_stun_timer + i];
    m.ram[ram_obj_stun_timer + i + 2] = m.ram[ram_obj_stun_timer + i];
}

void ice_cast(Machine& m, uint8_t i) {   // ofs_035_06_B823_01
    if (waiting(m, i)) return;
    play_sound(m, con_sfx_21);
    prepare_animation(m, i, con_obj_type_02, 9);
    uint16_t speeds = uint16_t(lbl::tbl_B8F1_speed + (i - 0x14) * 4);
    set_object_speed_x(m, i, word_be(m, speeds));
    set_object_speed_y(m, i, word_be(m, uint16_t(speeds + 2)));
    m.ram[ram_obj_facing + i] = 0;
    m.ram[ram_obj_pos_X_lo + i] = m.ram[ram_plr_pos_X_lo];
    m.ram[ram_obj_ai_script + i] = m.ram[ram_plr_pos_X_lo];
    m.ram[ram_obj_pos_X_fr + i] = m.ram[ram_plr_pos_X_fr];
    m.ram[ram_05D8_obj + i] = m.ram[ram_plr_pos_X_fr];
    m.ram[ram_obj_pos_Y_lo + i] = m.ram[ram_plr_pos_Y_lo];
    m.ram[ram_obj_ai_subscript + i] = 0x20;
    thrown(m, i);
}

// ofs_035_06_B8A4_02. False when the spell ends: this piece and the later
// ones vanish and the loop over subweapons stops for this frame (the
// original pops its return address).
bool ice_fly(Machine& m, uint8_t i) {
    if (--m.ram[ram_obj_ai_subscript + i] == 0) {
        for (uint8_t j = i; j < 0x17; j++) {
            m.ram[ram_obj_id + j] = 0;
            m.ram[ram_obj_anim_id + j] = 0;
            m.ram[ram_obj_pos_X_lo + j] = 0;
            m.ram[ram_obj_pos_Y_lo + j] = 0;
        }
        if ((m.ram[ram_007D] & 0xF0) == 0x30) {   // sub_B969
            uint8_t kind = block_at(m, 0x00, 0x10);
            if (kind == 2 || kind == 3) {
                state(m) |= con_plr_state_80;
                m.ram[ram_002A_script] = con_002A_1A;
                m.ram[ram_006B_subscript] = 0;
            }
        }
        return false;
    }
    m.ram[ram_obj_flags + i] = con_obj_flag_00;
    std::swap(m.ram[ram_obj_pos_X_lo + i], m.ram[ram_obj_ai_script + i]);
    std::swap(m.ram[ram_obj_pos_X_fr + i], m.ram[ram_05D8_obj + i]);
    set_object_speed_x(m, i, uint16_t(-object_speed_x(m, i)));
    animate(m, i);
    move_object_x(m, i);
    if (m.ram[ram_obj_ai_script + i] != 0) {   // sub_B8FD: the other side moves too
        uint16_t other = uint16_t((m.ram[ram_obj_ai_script + i] << 8 | m.ram[ram_05D8_obj + i]) - object_speed_x(m, i));
        m.ram[ram_obj_ai_script + i] = uint8_t(other >> 8);
        m.ram[ram_05D8_obj + i] = uint8_t(other);
    }
    move_object_y(m, i);
    scroll_object(m, i);
    if (!(m.ram[ram_blk_scroll_type] & 0x80)) m.ram[ram_obj_ai_script + i] -= m.ram[ram_006E_cam_speed];   // loc_B943
    return true;
}

// --- Lightning magic (07) ----------------------------------------------------------------
// Three balls that home in on enemies: ram_05D8_obj is the target's slot
// ($FF none), ram_obj_ai_script the direction (32 steps, 0 = right,
// clockwise), ram_obj_spd_X_fr how many steps it turns at a time.

void lightning_start(Machine& m, uint8_t i) {   // ofs_035_07_B03A_00
    three_pieces(m, i);
    m.ram[ram_obj_id + i + 1] = m.ram[ram_obj_id + i];
    m.ram[ram_obj_id + i + 2] = m.ram[ram_obj_id + i];
    m.ram[ram_obj_stun_timer + i + 1] = m.ram[ram_obj_stun_timer + i];
    m.ram[ram_obj_stun_timer + i + 2] = m.ram[ram_obj_stun_timer + i];
}

bool can_target(Machine& m, uint8_t enemy) {
    return m.ram[ram_obj_id + enemy] != 0 && !(m.ram[ram_obj_flags + enemy] & con_obj_flag_not_visible);
}

// sub_B0AC: the first visible enemy (slots 1-12) within 64 pixels across
// and 128 up or down becomes the first ball's target. (sic) Only the first
// one found is taken; with none, all three get $FF.
void pick_first_target(Machine& m, uint8_t i) {
    uint8_t x = i;
    for (uint8_t enemy = 1; enemy < 0x0D; enemy++) {
        if (!can_target(m, enemy)) continue;
        if (distance(m.ram[ram_obj_pos_X_lo + enemy], m.ram[ram_obj_pos_X_lo + x]) >= 0x40) continue;
        if (distance(m.ram[ram_obj_pos_Y_lo + enemy], m.ram[ram_obj_pos_Y_lo + x]) >= 0x80) continue;
        m.ram[ram_05D8_obj + x] = enemy;
        if (++x < 0x17) return;
    }
    do {
        m.ram[ram_05D8_obj + x] = 0xFF;
    } while (++x < 0x17);
}

// ofs_035_07_B073_01: the balls leave the player one by one (3, 2, 1
// frames later).
void lightning_cast(Machine& m, uint8_t i) {
    if (waiting(m, i)) return;
    if (i == 0x14) play_sound(m, con_sfx_1E);
    from_player(m, i, 0);
    m.ram[ram_061D_obj + i] = 0;
    if (i == 0x14) pick_first_target(m, i);
    m.ram[ram_obj_ai_subscript + i] = m.read(uint16_t(lbl::tbl_B0A9 + i - 0x14));
    thrown(m, i);
}

// ofs_035_07_B0FA_02: a ball without a target takes the first visible enemy
// no other ball has (sub_B112).
void lightning_target(Machine& m, uint8_t i) {
    if (m.ram[ram_05D8_obj + i] & 0x80) {
        for (uint8_t enemy = 1; enemy < 0x0D; enemy++) {
            if (!can_target(m, enemy)) continue;
            if (enemy == m.ram[ram_05D8_obj + 0x14] || enemy == m.ram[ram_05D8_obj + 0x15] ||
                enemy == m.ram[ram_05D8_obj + 0x16])
                continue;
            m.ram[ram_05D8_obj + i] = enemy;
            break;
        }
    }
    advance(m, i);
}

// ofs_035_07_B136_03: off it goes in its first direction (tbl_B174, per
// ball and facing).
void lightning_launch(Machine& m, uint8_t i) {
    if (waiting(m, i)) return;
    prepare_animation(m, i, con_obj_type_02, 0x0A);
    m.ram[ram_obj_ai_subscript + i] = m.read(lbl::tbl_B17A_10);
    m.ram[ram_obj_spd_X_fr + i] = 1;
    uint8_t k = uint8_t(i - 0x14 + (m.ram[ram_plr_facing] ? 3 : 0));
    m.ram[ram_obj_ai_script + i] = m.read(uint16_t(lbl::tbl_B174 + k));
    m.ram[ram_obj_facing + i] = 0;
    from_player(m, i, 0);
    thrown(m, i);
}

// Moving 2 pixels per frame in one of the 32 directions (sub_B2BB,
// sub_B30A): tbl_B35A_position and tbl_B36C_position are the steps along
// and across, 8 to a quarter turn.
void step(Machine& m, uint16_t fraction, uint16_t whole, uint8_t i, uint16_t table, uint8_t k, bool forward) {
    uint16_t d = word_be(m, uint16_t(table + k * 2));
    uint16_t p = uint16_t(m.ram[whole + i] << 8 | m.ram[fraction + i]);
    p = forward ? uint16_t(p + d) : uint16_t(p - d);
    m.ram[fraction + i] = uint8_t(p);
    m.ram[whole + i] = uint8_t(p >> 8);
}

void move_by_direction(Machine& m, uint8_t i) {
    uint8_t a = m.ram[ram_obj_ai_script + i];
    auto x = [&](uint16_t table, uint8_t k, bool forward) {
        step(m, ram_obj_pos_X_fr, ram_obj_pos_X_lo, i, table, k, forward);
    };
    auto y = [&](uint16_t table, uint8_t k, bool forward) {
        step(m, ram_obj_pos_Y_fr, ram_obj_pos_Y_lo, i, table, k, forward);
    };
    if (a < 0x08)
        x(lbl::tbl_B35A_position, a, true);
    else if (a < 0x10)
        x(lbl::tbl_B36C_position, uint8_t(a - 0x08), false);
    else if (a < 0x18)
        x(lbl::tbl_B36C_position, uint8_t(0x18 - a), false);
    else
        x(lbl::tbl_B35A_position, uint8_t(0x20 - a), true);
    if (a < 0x08)
        y(lbl::tbl_B36C_position, a, true);
    else if (a < 0x10)
        y(lbl::tbl_B36C_position, uint8_t(0x10 - a), true);
    else if (a < 0x18)
        y(lbl::tbl_B35A_position, uint8_t(0x18 - a), false);
    else
        y(lbl::tbl_B35A_position, uint8_t(a - 0x18), false);
}

void lightning_fly(Machine& m, uint8_t i) {   // loc_B182
    animate(m, i);
    move_by_direction(m, i);
    scroll_object(m, i);
}

// sub_AE0D_calculate_spd_Y: 16-bit long division (by 0 gives $FFFF).
uint16_t divide(uint16_t dividend, uint16_t divisor) {
    uint16_t q = dividend, r = 0;
    for (int n = 0; n < 16; n++) {
        r = uint16_t(r << 1 | q >> 15);
        q = uint16_t(q << 1);
        if (r >= divisor) {
            r = uint16_t(r - divisor);
            q |= 1;
        }
    }
    return q;
}

// ofs_035_07_B17D_04: every 16 frames, towards the target: its quadrant
// (in ram_obj_spd_X_lo: +1 above, +2 left) and slope dy/dx (8.8, in the Y
// speed). A target that is gone, or a ball that hit, gives up.
void lightning_aim(Machine& m, uint8_t i) {
    if (--m.ram[ram_obj_ai_subscript + i] != 0) {
        lightning_fly(m, i);
        return;
    }
    uint8_t t = m.ram[ram_05D8_obj + i];
    if ((t & 0x80) || t == 0) {
        lightning_fly(m, i);
        return;
    }
    // (sic) t can be stale and point past the enemies (bzk: $22 in walkthrough 2)
    if (m.ram[ram_obj_id + t] == 0 || (m.ram[ram_obj_flags + t] & con_obj_flag_not_visible) ||
        m.ram[ram_061D_obj + i] != 0) {
        m.ram[ram_05D8_obj + i] = 0xFF;
        lightning_fly(m, i);
        return;
    }
    uint8_t quadrant = 0;
    uint8_t dx = distance(m.ram[ram_obj_pos_X_lo + t], m.ram[ram_obj_pos_X_lo + i]);
    if (m.ram[ram_obj_pos_X_lo + t] < m.ram[ram_obj_pos_X_lo + i]) quadrant += 2;
    uint8_t dy = distance(m.ram[ram_obj_pos_Y_lo + t], m.ram[ram_obj_pos_Y_lo + i]);
    if (m.ram[ram_obj_pos_Y_lo + t] < m.ram[ram_obj_pos_Y_lo + i]) quadrant += 1;
    set_object_speed_y(m, i, divide(uint16_t(dy << 8), dx));
    m.ram[ram_obj_spd_X_lo + i] = quadrant;
    advance(m, i);
    lightning_fly(m, i);
}

// ofs_035_07_B1F6_05: the direction to turn to (sub_B208: the slope against
// tbl_B37E_spd_Y gives 0-8 steps from level, then by quadrant).
void lightning_turn_toward(Machine& m, uint8_t i) {
    uint16_t slope = object_speed_y(m, i);
    uint8_t y = 0;
    for (; y < 0x10; y += 2)
        if (slope <= word_be(m, uint16_t(lbl::tbl_B37E_spd_Y + y))) break;
    uint8_t steps = y >> 1;
    uint8_t direction;
    switch (m.ram[ram_obj_spd_X_lo + i]) {
    case 0: direction = steps; break;                    // right, down
    case 1: direction = uint8_t(0x20 - steps); break;    // right, up
    case 2: direction = uint8_t(0x10 - steps); break;    // left, down
    default: direction = uint8_t(0x10 + steps); break;   // left, up
    }
    m.ram[ram_obj_spd_X_lo + i] = direction;
    advance(m, i);
    m.ram[ram_obj_spd_Y_lo + i] = m.read(lbl::tbl_B17C_spd_Y_lo_02);
    lightning_fly(m, i);
}

// sub_B259: every 2 frames the direction turns ram_obj_spd_X_fr steps
// towards the wanted one (ram_obj_spd_X_lo), the short way round. True once
// there.
bool turn(Machine& m, uint8_t i) {
    if (--m.ram[ram_obj_spd_Y_lo + i] != 0) return false;
    m.ram[ram_obj_spd_Y_lo + i] = m.read(lbl::tbl_B17C_spd_Y_lo_02);
    uint8_t wanted = m.ram[ram_obj_spd_X_lo + i], now = m.ram[ram_obj_ai_script + i];
    uint8_t rate = m.ram[ram_obj_spd_X_fr + i];
    uint8_t diff = uint8_t(wanted - now);
    auto arrive = [&] {
        m.ram[ram_obj_ai_script + i] = wanted;
        return true;
    };
    auto clockwise = [&](uint8_t d) {
        if (d < rate) return arrive();
        uint8_t a = uint8_t(now + rate);
        m.ram[ram_obj_ai_script + i] = a >= 0x20 ? uint8_t(a - 0x20) : a;
        return false;
    };
    auto counterclockwise = [&](uint8_t d) {
        if (d < rate) return arrive();
        uint8_t a = uint8_t(now - rate);
        m.ram[ram_obj_ai_script + i] = (a & 0x80) ? uint8_t(a + 0x20) : a;
        return false;
    };
    if (wanted >= now) return diff < 0x11 ? clockwise(diff) : counterclockwise(uint8_t(0x20 - diff));
    return diff < 0xF0 ? clockwise(uint8_t(diff + 0x20)) : counterclockwise(uint8_t(-diff));
}

// ofs_035_07_B246_06: there: aim again in 16 frames (state 08).
void lightning_steer(Machine& m, uint8_t i) {
    if (turn(m, i)) {
        m.ram[ram_obj_ai_subscript + i] = m.read(lbl::tbl_B17B_10);
        m.ram[ram_obj_stun_timer + i] = 8;
    }
    lightning_fly(m, i);
}

// --- Alucard's fireballs (0A) ------------------------------------------------------------

// ofs_035_0A_AF77_01: the volley spreads (tbl_B006_speed by the shot's
// number in ram_05D8_obj); lower when he ducks (ram_0012: the thrower's
// sprite set, 7 = Alucard ducking).
void fireball_shoot(Machine& m, uint8_t i) {
    if (waiting(m, i)) return;
    if (m.ram[ram_05D8_obj + i] == 0) play_sound(m, con_sfx_ball_of_destruction);
    prepare_animation(m, i, con_obj_type_06, 0x0B);
    uint8_t t = thrower(m);
    uint16_t speeds = word_at(m, lbl::tbl_B006_speed);
    uint8_t k = uint8_t(m.ram[ram_05D8_obj + i] * 4 + (m.ram[ram_obj_facing + t] ? 0x0C : 0));
    m.ram[ram_obj_spd_X_fr + i] = m.read(uint16_t(speeds + k));
    m.ram[ram_obj_spd_X_lo + i] = m.read(uint16_t(speeds + k + 1));
    m.ram[ram_obj_spd_Y_fr + i] = m.read(uint16_t(speeds + k + 2));
    m.ram[ram_obj_spd_Y_lo + i] = m.read(uint16_t(speeds + k + 3));
    m.ram[ram_obj_facing + i] = 0;
    m.ram[ram_obj_pos_X_lo + i] = m.ram[ram_obj_pos_X_lo + t];
    m.ram[ram_obj_pos_Y_lo + i] = uint8_t(m.ram[ram_obj_pos_Y_lo + t] + (m.ram[ram_0012_t00B] == 7 ? 6 : 0));
    m.ram[ram_obj_ai_subscript + i] = 0x18;
    thrown(m, i);
}

// ofs_035_0A_AFEA_02: 24 frames, or until it hit.
void fireball_fly(Machine& m, uint8_t i) {
    if (m.ram[ram_061D_obj + i] != 0 || --m.ram[ram_obj_ai_subscript + i] == 0) {
        m.ram[ram_obj_pos_X_lo + i] = 0;
        return;
    }
    animate(m, i);
    fly(m, i);
}

// --- Debris: drowning bubbles (0C), pieces of a broken block (0D) ------------------------

void debris_start(Machine& m, uint8_t i, uint8_t animation) {   // ofs_035_0C_B99F_00, ofs_035_0D_B984_00
    m.ram[ram_obj_type + i] = con_obj_type_0E;
    m.ram[ram_obj_anim_id + i] = animation;
    m.ram[ram_obj_flags + i] = con_obj_flag_00;
    m.ram[ram_obj_ai_subscript + i] = 0x20;
    advance(m, i);
}

void bubbles_start(Machine& m, uint8_t i) { debris_start(m, i, 0x1A); }
void block_piece_start(Machine& m, uint8_t i) { debris_start(m, i, 0x18); }

// ofs_035_0C_B9C0_02: 32 frames of falling.
void debris_fall(Machine& m, uint8_t i) {
    if (--m.ram[ram_obj_ai_subscript + i] == 0) {
        m.ram[ram_obj_anim_id + i] = 0;
        m.ram[ram_obj_id + i] = 0;
        return;
    }
    if (m.ram[ram_061D_obj + i] != 0) {
        m.ram[ram_obj_pos_X_lo + i] = 0;
        return;
    }
    set_object_speed_y(m, i, uint16_t(object_speed_y(m, i) + 0x0040));
    fly(m, i);
}

void debris_wait(Machine& m, uint8_t i) {   // ofs_035_0C_B9BA_01: on into falling
    advance(m, i);
    debris_fall(m, i);
}

void nothing(Machine&, uint8_t) {}   // the stopwatch (never in flight)

using Handler = void (*)(Machine&, uint8_t);

struct Subweapon {
    Handler states[7];
};

// tbl_AEE0_weapons, by object id, then state / 2.
const Subweapon kSubweapons[] = {
    {{start, axe_throw, axe_fly}},                                    // 00 (as the axe)
    {{start, axe_throw, axe_fly}},                                    // 01 axe
    {{start, boomerang_throw, boomerang_out, boomerang_back}},        // 02 boomerang
    {{start, dagger_throw, dagger_fly}},                              // 03 dagger
    {{start, holy_water_throw, holy_water_fall, holy_water_burn}},    // 04 holy water
    {{start, fire_cast, fire_burn}},                                  // 05 fire magic
    {{ice_start, ice_cast, nullptr}},                                 // 06 ice magic (ice_fly)
    {{lightning_start, lightning_cast, lightning_target, lightning_launch, lightning_aim,
      lightning_turn_toward, lightning_steer}},                       // 07 lightning magic
    {{start, grant_dagger_throw, dagger_fly}},                        // 08 Grant's dagger
    {{start, grant_axe_throw, axe_fly}},                              // 09 Grant's axe
    {{start, fireball_shoot, fireball_fly}},                          // 0A Alucard's fireball
    {{nothing}},                                                      // 0B stopwatch
    {{bubbles_start, debris_wait, debris_fall}},                      // 0C drowning bubbles
    {{block_piece_start, debris_wait, debris_fall}},                  // 0D block piece
};

}  // namespace

// A subweapon's frame (the handlers in tbl_AEE0_weapons). False when the
// loop over subweapons ends here (the ice spell's end).
bool run_subweapon(Machine& m, uint8_t i) {
    uint8_t id = m.ram[ram_obj_id + i], s = m.ram[ram_obj_stun_timer + i];
    if (id == con_subweapon_ice_magic && s == 4) return ice_fly(m, i);
    if (id >= sizeof kSubweapons / sizeof *kSubweapons || (s & 1) || s / 2 >= 7 || !kSubweapons[id].states[s / 2])
        throw std::runtime_error("subweapon: no handler for this object and state");
    kSubweapons[id].states[s / 2](m, i);
    return true;
}

}  // namespace game::player
