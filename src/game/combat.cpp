// An object against the player and the player's weapons (bank_96.asm,
// sub_0x02F20B, $B0DC-$BA7D).
//
// Each frame, before it acts, an object is checked:
// - against the player: enemies touching the player set the damage the
//   player takes (ram_0081_damage_type, the side in ram_0090, the object in
//   ram_0091); platforms ($79-$8A) the player can stand on or be carried by
//   set how (ram_0081 01/05/06, ram_0090-0095);
// - against the whip (slot $13) and the subweapons (slots $14-$16): a hit
//   adds the weapon's damage to ram_obj_066A (high nibble), makes a spark
//   (slot $17), and takes the damage off the object's hp: stunned
//   (ram_obj_stun_timer) or killed, with points and a dropped item.
// Hit boxes are a size per object id (tbl_BBC8 across, tbl_BC60 up and
// down) plus one per character (tbl_BB43 / tbl_BB4C) or weapon.
//
// Distances follow the original exactly, including its scratch RAM ($00-$17)
// and the carries some sums take in. Points, item drops and the item
// effects are still the 6502 routines (bank $88, $8A, $8C, and $96 $A0FC-).
#include "game/fixed_bank.h"
#include "game/items.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/wide_gameplay.h"
#include "game/small_banks.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects {

namespace {

uint8_t& field(Machine& m, uint16_t base, uint8_t x) { return m.ram[base + x]; }

// |a - b| (sub_80B6 and its kin).
uint8_t distance(uint8_t a, uint8_t b) { return a >= b ? uint8_t(a - b) : uint8_t(b - a); }

// A routine elsewhere for object x (in m.cpu.x); the original goes on with
// the X it leaves.
template <class F>
uint8_t call_for(Machine& m, uint8_t x, F f) {
    m.cpu.x = x;
    f(m);
    return m.cpu.x;
}

// The fixed bank's far calls for object X.
void kill_enemy_far(Machine& m) { far_call(m, 0x88, kill_enemy); }               // sub_E7C1
void weapon_drop_far(Machine& m) { far_call(m, 0x88, weapon_drop); }             // sub_E7AB
void points_for_kill_far(Machine& m) { with_bank(m, 0x88, points_for_kill); }    // sub_E7CC
void break_apart_far(Machine& m) { with_bank(m, 0x8A, break_apart); }            // sub_FF7A
bool next_piece_far(Machine& m) { return with_bank(m, 0x8C, next_piece); }       // sub_E7DC
bool hit_box_far(Machine& m) { return in_bank_then(m, 0x88, hit_box, 0x96); }    // sub_E611

// The characters' size (by ram_copy_plr_id: Trevor, Sypha, Grant, Alucard,
// then the bat and others).
uint8_t player_half_width(Machine& m) { return m.read(uint16_t(lbl::tbl_BB43_pos_X_lo + m.ram[ram_copy_plr_id])); }

// tbl_B3D2: the player's middle, 5 lower from id 4 on.
uint8_t player_middle_y(Machine& m, unsigned carry = 0) {
    uint8_t k = m.ram[ram_copy_plr_id] >= 0x04 ? 1 : 0;
    return uint8_t(m.read(uint16_t(lbl::tbl_B3D2 + k)) + m.ram[ram_plr_pos_Y_lo] + carry);
}

// --- Hit boxes --------------------------------------------------------------------------
// Each returns true when apart (the original's carry set: "too far").

// sub_B763: against a hit box the bank $88 routine sub_0x03E621 set up
// ($0C,$0D offset, $02,$03 size). The middle sum takes in the carry of the
// id comparison (set from id 4 on).
bool apart_custom(Machine& m, uint8_t x) {
    uint8_t dx = distance(uint8_t(field(m, ram_obj_pos_X_lo, x) - m.ram[ram_000C_t009_pos_X_lo]), m.ram[ram_plr_pos_X_lo]);
    if (dx >= m.ram[ram_0002_t041_compare_distance_X]) return true;
    m.ram[ram_0011_t00B_distance_Y] = player_middle_y(m, m.ram[ram_copy_plr_id] >= 0x04 ? 1 : 0);
    uint8_t dy = distance(uint8_t(field(m, ram_obj_pos_Y_lo, x) - m.ram[ram_000D_t005_pos_Y_lo]), m.ram[ram_0011_t00B_distance_Y]);
    return dy >= m.ram[ram_0003_t01A_compare_distance_Y];
}

// sub_B78D: the same against the point $10,$11.
bool apart_custom_point(Machine& m, uint8_t x) {
    uint8_t dx = distance(uint8_t(field(m, ram_obj_pos_X_lo, x) - m.ram[ram_000C_t009_pos_X_lo]), m.ram[ram_0010_t013_distance_X]);
    if (dx >= m.ram[ram_0002_t041_compare_distance_X]) return true;
    uint8_t dy = distance(uint8_t(field(m, ram_obj_pos_Y_lo, x) - m.ram[ram_000D_t005_pos_Y_lo]), m.ram[ram_0011_t00B_distance_Y]);
    return dy >= m.ram[ram_0003_t01A_compare_distance_Y];
}

// ram_00BA: some objects (bosses) have hit boxes set up in bank $88.
bool custom_box(Machine& m, uint8_t x) {
    if (m.ram[ram_00BA] == 0) return false;
    m.cpu.x = x;
    return hit_box_far(m);
}

// bra_B3D4: a skeleton's sword (sprites $EE up, type 08) by its frame and
// facing (tbl_BB72 / tbl_BB7B size, tbl_BB84 / tbl_BB96 offset).
bool sword_apart(Machine& m, uint8_t x) {
    uint8_t frame = uint8_t(field(m, ram_obj_anim_id, x) - 0xEE);
    m.ram[ram_0007_t009] = uint8_t(frame + field(m, ram_obj_facing, x));
    m.ram[ram_0006_t00B] = uint8_t(frame >> 1);
    uint8_t k = m.ram[ram_0006_t00B], kf = m.ram[ram_0007_t009];
    m.ram[ram_0002_t049] = uint8_t(m.read(uint16_t(lbl::tbl_BB72_pos_X_lo + k)) + m.ram[ram_0000_t06C_pos_X_lo]);
    m.ram[ram_0010_t02C] = uint8_t(m.read(uint16_t(lbl::tbl_BB84 + kf)) + field(m, ram_obj_pos_X_lo, x));
    if (distance(m.ram[ram_0010_t02C], m.ram[ram_plr_pos_X_lo]) >= m.ram[ram_0002_t049]) return true;   // sub_B745
    m.ram[ram_0003_t022] = uint8_t(m.read(uint16_t(lbl::tbl_BB7B_pos_Y_lo + k)) + m.ram[ram_0001_t019_pos_Y_lo]);
    m.ram[ram_0010_t01E_pos_Y_lo_1] = uint8_t(m.read(uint16_t(lbl::tbl_BB96_pos_Y_lo + kf)) + field(m, ram_obj_pos_Y_lo, x));
    m.ram[ram_0011_t015_pos_Y_lo_2] = player_middle_y(m);
    return distance(m.ram[ram_0011_t015_pos_Y_lo_2], m.ram[ram_0010_t01E_pos_Y_lo_1]) >= m.ram[ram_0003_t022];   // sub_B739
}

// sub_B377: the object and the player apart.
bool apart_from_player(Machine& m, uint8_t x) {
    m.ram[ram_0000_t06C_pos_X_lo] = player_half_width(m);
    m.ram[ram_0001_t019_pos_Y_lo] = m.read(uint16_t(lbl::tbl_BB4C_pos_Y_lo + m.ram[ram_copy_plr_id]));
    uint8_t id = field(m, ram_obj_id, x);
    if (field(m, ram_obj_type, x) == con_obj_type_08 && field(m, ram_obj_anim_id, x) >= 0xEE) return sword_apart(m, x);
    if (custom_box(m, x)) return apart_custom(m, x);
    m.ram[ram_0002_t02B_compare_distance_X] = uint8_t(m.read(uint16_t(lbl::tbl_BBC8_distance_X + id)) + m.ram[ram_0000_t06C_pos_X_lo]);
    if (distance(field(m, ram_obj_pos_X_lo, x), m.ram[ram_plr_pos_X_lo]) >= m.ram[ram_0002_t02B_compare_distance_X]) return true;
    m.ram[ram_0003_t00C_compare_distance_Y] = uint8_t(m.read(uint16_t(lbl::tbl_BC60_pos_Y_lo + id)) + m.ram[ram_0001_t019_pos_Y_lo]);
    m.ram[ram_0011_t00B_distance_Y] = player_middle_y(m);
    return distance(field(m, ram_obj_pos_Y_lo, x), m.ram[ram_0011_t00B_distance_Y]) >= m.ram[ram_0003_t00C_compare_distance_Y];   // sub_80C1
}

// loc_B459: the object and a weapon at $10,$11 (size $00,$01) apart.
bool apart_from_point(Machine& m, uint8_t x) {
    if (custom_box(m, x)) return apart_custom_point(m, x);
    uint8_t id = field(m, ram_obj_id, x);
    m.ram[ram_0002_t02E_compare_distance_X] = uint8_t(m.read(uint16_t(lbl::tbl_BBC8_distance_X + id)) + m.ram[ram_0000_t06D]);
    if (distance(field(m, ram_obj_pos_X_lo, x), m.ram[ram_0010_t013_distance_X]) >= m.ram[ram_0002_t02E_compare_distance_X]) return true;   // sub_80CB
    m.ram[ram_0003_t00E_compare_distance_Y] = uint8_t(m.read(uint16_t(lbl::tbl_BC60_pos_Y_lo + id)) + m.ram[ram_0001_t01A]);
    return distance(field(m, ram_obj_pos_Y_lo, x), m.ram[ram_0011_t00B_distance_Y]) >= m.ram[ram_0003_t00E_compare_distance_Y];
}

// sub_B42A: the object out of the whip's reach (whip by ram_wpn_id: size
// tbl_BB55 / tbl_BB5A, reach tbl_BB5F by facing, height tbl_BB69).
bool apart_from_whip(Machine& m, uint8_t x) {
    if (distance(field(m, ram_obj_pos_X_lo, x), m.ram[ram_plr_pos_X_lo]) >= 0x80) return true;
    uint8_t whip = m.ram[ram_wpn_id + con_obj_index_weapon];
    m.ram[ram_0000_t06D] = m.read(uint16_t(lbl::tbl_BB55 + whip));
    m.ram[ram_0001_t01A] = m.read(uint16_t(lbl::tbl_BB5A + whip));
    uint8_t k = uint8_t(whip * 2 + m.ram[ram_plr_facing]);
    m.ram[ram_0010_t013_distance_X] = uint8_t(m.read(uint16_t(lbl::tbl_BB5F + k)) + m.ram[ram_plr_pos_X_lo]);
    m.ram[ram_0011_t00B_distance_Y] = uint8_t(m.ram[ram_wpn_pos_Y_lo + con_obj_index_weapon] + m.read(uint16_t(lbl::tbl_BB69 + m.ram[ram_copy_plr_id])));
    return apart_from_point(m, x);
}

// sub_B485: the object and subweapon ram_009E apart (size by its id:
// tbl_BBA8 / tbl_BBB3; id 5 by the object's animation count).
bool apart_from_subweapon(Machine& m, uint8_t x) {
    uint8_t w = m.ram[ram_009E_object_index];
    uint8_t id = field(m, ram_obj_id, w);
    if (id == 0x05) {
        m.ram[ram_0000_t111] = m.read(uint16_t(lbl::tbl_BBBE + field(m, ram_obj_anim_cnt, x)));
        m.ram[ram_0001_t04E] = 0x08;
    } else {
        m.ram[ram_0000_t111] = m.read(uint16_t(lbl::tbl_BBA8 + id));
        m.ram[ram_0001_t04E] = m.read(uint16_t(lbl::tbl_BBB3 + id));
    }
    m.ram[ram_0010_t013_distance_X] = field(m, ram_obj_pos_X_lo, w);   // loc_B497
    m.ram[ram_0011_t00B_distance_Y] = field(m, ram_obj_pos_Y_lo, w);
    return apart_from_point(m, x);
}

// bra_B66E: the player's feet (tbl_B68B) within 12 of the object's top.
bool apart_from_top(Machine& m, uint8_t x) {
    m.ram[ram_0010_t01E_pos_Y_lo_1] = uint8_t(m.read(uint16_t(lbl::tbl_B68B_pos_Y_lo + m.ram[ram_copy_plr_id])) + m.ram[ram_plr_pos_Y_lo]);
    m.ram[ram_0011_t015_pos_Y_lo_2] = uint8_t(field(m, ram_obj_pos_Y_lo, x) - m.read(uint16_t(lbl::tbl_BC60_pos_Y_lo + field(m, ram_obj_id, x))));
    return distance(m.ram[ram_0011_t015_pos_Y_lo_2], m.ram[ram_0010_t01E_pos_Y_lo_1]) >= 0x0C;   // sub_B739
}

// sub_B663: the player not on top of the object.
bool not_on_top(Machine& m, uint8_t x) {
    if (distance(field(m, ram_obj_pos_X_lo, x), m.ram[ram_plr_pos_X_lo]) >= m.read(uint16_t(lbl::tbl_BBC8_distance_X + field(m, ram_obj_id, x)))) return true;
    return apart_from_top(m, x);
}

// sub_B64C: the same with the player's width added.
bool not_on_top_wide(Machine& m, uint8_t x) {
    m.ram[ram_000E_t00A_distance_X] = distance(field(m, ram_obj_pos_X_lo, x), m.ram[ram_plr_pos_X_lo]);
    uint8_t reach = uint8_t(m.read(uint16_t(lbl::tbl_BBC8_distance_X + field(m, ram_obj_id, x))) + player_half_width(m));
    if (reach < m.ram[ram_000E_t00A_distance_X]) return true;   // bra_B635
    return apart_from_top(m, x);
}

// sub_B84C: the player not beside the object (its height + 3; the
// original's distance up is one short when the player is higher).
bool not_beside(Machine& m, uint8_t x) {
    m.ram[ram_0000_t0D6] = player_half_width(m);
    uint8_t id = field(m, ram_obj_id, x);
    m.ram[ram_0002_t02C_compare_distance_X] = uint8_t(m.read(uint16_t(lbl::tbl_BBC8_distance_X + id)) + m.ram[ram_0000_t0D6]);
    if (distance(field(m, ram_obj_pos_X_lo, x), m.ram[ram_plr_pos_X_lo]) >= m.ram[ram_0002_t02C_compare_distance_X]) return true;
    m.ram[ram_0003_t00D] = uint8_t(m.ram[ram_plr_pos_Y_lo] - m.read(uint16_t(lbl::tbl_B9BB + m.ram[ram_copy_plr_id])));
    m.ram[ram_0002_t02D] = uint8_t(m.read(uint16_t(lbl::tbl_BC60_pos_Y_lo + id)) + 3);
    uint8_t a = m.ram[ram_0003_t00D], b = field(m, ram_obj_pos_Y_lo, x);
    uint8_t dy = a >= b ? uint8_t(a - b) : uint8_t(~(a - b));
    return dy >= m.ram[ram_0002_t02D];
}

// sub_B809: the player on stairs (tbl_B81C's states).
bool player_on_stairs(Machine& m) {
    for (uint16_t at = lbl::tbl_B81C_plr_state;; at++) {
        uint8_t state = m.read(at);
        if (state & 0x80) return false;
        if (state == m.ram[ram_plr_state]) return true;
    }
}

// --- Platforms ----------------------------------------------------------------------------

// sub_B823: $01:$02 = A * X:Y, the original's shift-and-add.
void multiply(Machine& m, uint8_t a, uint8_t lo, uint8_t hi) {
    uint8_t& mc = m.ram[ram_0000_t112_multiplicand];
    uint8_t& rlo = m.ram[ram_0001_t04F_result_lo];
    uint8_t& rhi = m.ram[ram_0002_t042_result_hi];
    mc = a;
    m.ram[ram_0004_t01C_multiplier_lo] = lo;
    m.ram[ram_0005_t011_multiplier_hi] = hi;
    rlo = rhi = 0;
    bool c = mc & 1;
    mc >>= 1;
    for (int i = 0; i < 8; i++) {
        if (c) {
            unsigned sum = lo + rlo;
            rlo = uint8_t(sum);
            sum = hi + rhi + (sum >> 8);
            rhi = uint8_t(sum);
            c = sum >> 8;
        }
        bool c1 = rhi & 1;
        rhi = uint8_t(rhi >> 1 | c << 7);
        bool c2 = rlo & 1;
        rlo = uint8_t(rlo >> 1 | c1 << 7);
        c = mc & 1;
        mc = uint8_t(mc >> 1 | c2 << 7);
    }
}

// loc_B888 (object $80): within 8 of the player both ways: carries the
// player (ram_0094), ram_0093 1 or 2 by side and its turn.
void moving_platform(Machine& m, uint8_t x) {
    m.ram[ram_0000_t0D7_pos_Y_lo] = uint8_t(m.read(uint16_t(lbl::tbl_B9B2_pos_Y_lo + m.ram[ram_copy_plr_id])) + m.ram[ram_plr_pos_Y_lo]);
    uint8_t px = m.ram[ram_plr_pos_X_lo], ox = field(m, ram_obj_pos_X_lo, x);
    if (distance(px, ox) >= 0x08) return;
    m.ram[ram_0001_t056_flag] = px < ox ? 1 : 0;
    uint8_t py = m.ram[ram_0000_t0D7_pos_Y_lo], oy = field(m, ram_obj_pos_Y_lo, x);
    if (distance(py, oy) >= 0x08) return;
    m.ram[ram_0002_t048_flag] = py < oy ? 1 : 0;
    m.ram[ram_0094_object_index] = x;
    uint8_t turn = field(m, ram_obj_stun_timer, x);
    uint8_t side;
    if (!(turn & 0x80))
        side = turn < 0x20 ? m.ram[ram_0001_t056_flag] : m.ram[ram_0002_t048_flag];
    else if (turn < 0xE0)
        side = m.ram[ram_0002_t048_flag];
    else
        side = m.ram[ram_0001_t056_flag] ? 0 : 1;
    m.ram[ram_0093_speed_config] = side ? 0x01 : 0x02;
}

// loc_B8EE (object $85): a slope-topped platform (tbl_BA7E, or tbl_BABF
// for the small one with ram_obj_config 0): the player on it (within 4
// above, or 16 on its flat top part) rides it (ram_0081 6).
void sloped_platform(Machine& m, uint8_t x) {
    if (m.ram[ram_00AF] != 0 && x == m.ram[ram_00D2]) return;
    if (m.ram[ram_0081_damage_type] == 0x06) return;
    m.ram[ram_0000_t0D8_pos_Y_lo] = uint8_t(m.read(uint16_t(lbl::tbl_B9B2_pos_Y_lo + m.ram[ram_copy_plr_id])) + m.ram[ram_plr_pos_Y_lo]);
    bool big = field(m, ram_obj_config, x) != 0;
    uint8_t px = m.ram[ram_plr_pos_X_lo], ox = field(m, ram_obj_pos_X_lo, x);
    uint8_t left = px < ox ? 0x80 : 0x00;
    uint8_t d = distance(px, ox);
    d = d >= 5 ? uint8_t(d - 5) : 0;
    if (d >= (big ? 0x40 : 0x20)) return;
    m.ram[ram_0090] = uint8_t(d | left);
    uint8_t k = m.ram[ram_0090] & 0x7F;
    uint8_t top = uint8_t(field(m, ram_obj_pos_Y_lo, x) - m.read(uint16_t((big ? lbl::tbl_BA7E_pos_Y_lo : lbl::tbl_BABF_pos_Y_lo) + k)));
    uint8_t feet = m.ram[ram_0000_t0D8_pos_Y_lo];
    uint8_t a = uint8_t(top - feet);
    if (top < feet) {
        if (a < 0xFB) return;
    } else if (k >= (big ? 0x3A : 0x1F)) {
        if (a >= 0x10) return;
    } else if (a >= 0x04) {
        return;
    }
    m.ram[ram_0091_object_index] = a;
    m.ram[ram_0095_speed_config] = big ? 0x01 : 0x00;   // loc_B99F
    m.ram[ram_00D4] = x;
    m.ram[ram_0081_damage_type] = 0x06;
    m.ram[ram_00AF] = 0;
}

// loc_B9D0 (object $7A): a seesaw-like platform tilted by ram_obj_stun_timer
// ($40 level): its surface under the player (tbl_BAE0 / tbl_BB01 / tbl_BB22,
// and the slope tbl_0x03FDD2 times the distance); the player on it rides
// it (ram_0081 5, ram_obj_0646 1 or 8 by side).
void tilting_platform(Machine& m, uint8_t x) {
    if (field(m, ram_obj_config, x) != 0) return;
    uint8_t tilt = field(m, ram_obj_stun_timer, x);
    bool down = tilt >= 0x40;
    m.ram[ram_000F_t007_flag] = down ? 1 : 0;
    uint8_t k = down ? uint8_t(tilt - 0x40) : uint8_t(0x40 - tilt);
    m.ram[ram_0007_t008] = k;
    m.ram[ram_0009_t00D_pos_X_lo] = uint8_t(field(m, ram_obj_pos_X_lo, x) - m.read(uint16_t(lbl::tbl_BAE0_pos_X_lo + k)));
    uint8_t edge = m.ram[ram_0009_t00D_pos_X_lo], px = m.ram[ram_plr_pos_X_lo];
    uint8_t d = distance(edge, px);
    if (d >= m.read(uint16_t(lbl::tbl_BB22_pos_X_lo + k))) return;
    m.ram[ram_000A_t01B_pos_X_lo_distance] = d;
    m.ram[ram_000B_t002_flag] = edge < px ? 1 : 0;
    uint8_t rise = m.read(uint16_t(lbl::tbl_BB01_pos_Y_lo + k));
    uint8_t y = field(m, ram_obj_pos_Y_lo, x);
    if (m.ram[ram_000F_t007_flag]) {
        y = uint8_t(y - rise);
        if (y == 0) y = rise;   // the original falls into the add with 0
    } else {
        y = uint8_t(y + rise);
    }
    m.ram[ram_000C_t00A] = uint8_t(y - 0x10);
    multiply(m, m.ram[ram_000A_t01B_pos_X_lo_distance], m.read(uint16_t(lbl::tbl_0x03FDD2 + k)), 0x00);
    bool add = m.ram[ram_000F_t007_flag] ? m.ram[ram_000B_t002_flag] != 0 : m.ram[ram_000B_t002_flag] == 0;
    uint8_t surface = m.ram[ram_000C_t00A];
    uint8_t product = m.ram[ram_0001_t04F_result_lo];
    if (!add) {
        surface = uint8_t(surface - product);
        if (surface == 0) surface = uint8_t(m.ram[ram_000C_t00A] + product);   // the same fall-through
    } else {
        surface = uint8_t(surface + product);
    }
    m.ram[ram_000C_t00A] = surface;
    uint8_t py = m.ram[ram_plr_pos_Y_lo];
    uint8_t a = uint8_t(surface - py);
    if (surface >= py ? a >= 0x08 : a < 0xF8) return;
    m.ram[ram_0091_object_index] = a;
    m.ram[ram_0090] = down ? uint8_t(k | 0x80) : k;
    field(m, ram_obj_0646, x) = m.ram[ram_000B_t002_flag] ? 0x01 : 0x08;
    m.ram[ram_0081_damage_type] = 0x05;
}

// --- Touching the player -------------------------------------------------------------------

enum class Then { Stop, Touch, Weapons };   // RTS, loc_B250, loc_B25F

void kill(Machine& m, uint8_t& x);

// bra_B10F: the player beside a platform: pushed (tbl_B0DC's second byte),
// unless already hurt (ram_0081 1).
Then beside_platform(Machine& m, uint8_t x) {
    if (m.ram[ram_0081_damage_type] == 0x01 || not_beside(m, x)) return Then::Weapons;
    uint8_t id = field(m, ram_obj_id, x);
    uint8_t damage = field(m, ram_obj_0658_damage_type, x);
    if (id == 0x7D) {   // bra_B14F
        if (damage != 0) m.ram[ram_0081_damage_type] = 0x0C;
        return Then::Touch;
    }
    if (id == 0x82) {   // bra_B135
        if (damage != 0) m.ram[ram_0081_damage_type] = field(m, ram_obj_config, x) ? 0x0C : 0x1C;
        return Then::Touch;
    }
    m.ram[ram_0081_damage_type] = m.read(uint16_t(lbl::tbl_B0DC + uint8_t((id - 0x79) * 2) + 1));
    return Then::Touch;
}

// loc_B22E: an enemy touching the player hurts (its damage type), unless the
// player is invincible; enemy $49 dies doing it. Objects with
// con_obj_flag_02 (frozen) are stood on instead.
Then enemy_contact(Machine& m, uint8_t& x) {
    if (field(m, ram_obj_flags, x) & con_obj_flag_02) {   // bra_B1D6
        if (!not_on_top(m, x)) {
            if (player_on_stairs(m)) return Then::Weapons;
            m.ram[ram_0081_damage_type] = 0x01;
            return Then::Touch;
        }
        if (m.ram[ram_0081_damage_type] == 0x01 || apart_from_player(m, x)) return Then::Weapons;
        m.ram[ram_0081_damage_type] = 0x02;
        return Then::Touch;
    }
    if (m.ram[ram_invinc_timer] != 0 || apart_from_player(m, x)) return Then::Weapons;
    m.ram[ram_0081_damage_type] = field(m, ram_obj_0658_damage_type, x);
    if (field(m, ram_obj_id, x) == 0x49) {
        clear_object_speed(m, x);
        kill(m, x);
    }
    return Then::Touch;
}

// loc_B15C: objects $79 up: platforms.
Then platform(Machine& m, uint8_t& x) {
    uint8_t id = field(m, ram_obj_id, x);
    switch (id) {
    case 0x83: return enemy_contact(m, x);
    case 0x85:   // bra_B1CF
        m.ram[ram_0093_speed_config] = 0;
        sloped_platform(m, x);
        return Then::Stop;
    case 0x7A: tilting_platform(m, x); return Then::Stop;   // loc_B100
    case 0x80: moving_platform(m, x); return Then::Stop;    // loc_B103
    case 0x7F:                                               // loc_B106
        if (field(m, ram_obj_config, x) != 0) return Then::Stop;
        break;
    }
    // loc_B17C: standing on it.
    if (not_on_top_wide(m, x)) return beside_platform(m, x);
    uint8_t a = id;
    if ((id == 0x7E || id == 0x84 || id == 0x86 || id == 0x87 || id == 0x8A || id == 0x88) && m.ram[ram_00AF] != 0) {
        if (x == m.ram[ram_00B8_object_index]) return Then::Weapons;
        m.ram[ram_00AF] = 0;
        a = 0;   // (the original goes on with the 0 it stored: tbl_B0DC's row for $80)
    }
    uint8_t type;
    if (a == 0x7D || a == 0x82 || a == 0x83)
        type = field(m, ram_obj_0658_damage_type, x);   // bra_B156 / bra_B1C9
    else
        type = m.read(uint16_t(lbl::tbl_B0DC + uint8_t((a - 0x79) * 2)));
    m.ram[ram_0081_damage_type] = type;   // loc_B1BF
    field(m, ram_obj_066A, x) = 0x10;
    return Then::Touch;
}

// --- Hits -------------------------------------------------------------------------------

// sub_B30B_set_damage: a hit's damage added to ram_obj_066A's high nibble
// (at most $F).
uint8_t add_damage(Machine& m, uint8_t x, uint8_t damage) {
    uint8_t& pending = field(m, ram_obj_066A, x);
    unsigned sum = damage + pending;
    pending = sum > 0xFF ? uint8_t(pending | 0xF0) : uint8_t(sum);
    return pending;
}

// sub_B637: no spark (an object $1B/$1C, or one is already showing).
bool no_spark(Machine& m, uint8_t x) {
    uint8_t id = field(m, ram_obj_id, x);
    return id == 0x1B || id == 0x1C || field(m, ram_obj_anim_id, 0x17) != 0;
}

// loc_B613: the hit spark (slot $17, sprite $12) at $00,$01 for 8 frames;
// the original then reloads X from ram_006C.
void spark(Machine& m, uint8_t& x) {
    uint8_t s = 0x17;
    field(m, ram_obj_flags, s) = con_obj_flag_20;
    field(m, ram_obj_anim_id, s) = 0x12;
    field(m, ram_obj_type, s) = con_obj_type_0E;
    field(m, ram_obj_pos_X_lo, s) = m.ram[ram_0000_t056_pos_X_lo];
    field(m, ram_obj_pos_Y_lo, s) = m.ram[ram_0001_t00B_pos_Y_lo];
    m.ram[ram_008C_timer] = 0x08;
    x = m.ram[ram_006C_object_index];
}

void whip_spark(Machine& m, uint8_t& x) {   // sub_B601
    if (no_spark(m, x)) return;
    m.ram[ram_0001_t00B_pos_Y_lo] = uint8_t(m.ram[ram_wpn_pos_Y_lo + con_obj_index_weapon] + 1);
    m.ram[ram_0000_t056_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);
    spark(m, x);
}

void subweapon_spark(Machine& m, uint8_t& x) {   // sub_B5DD: 4 ahead of it
    if (no_spark(m, x)) return;
    uint8_t w = m.ram[ram_009E_object_index];
    uint8_t ahead = (field(m, ram_obj_spd_X_lo, w) & 0x80) ? 0xFC : 0x04;
    m.ram[ram_0000_t056_pos_X_lo] = uint8_t(ahead + field(m, ram_obj_pos_X_lo, w));
    m.ram[ram_0001_t00B_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, w);
    spark(m, x);
}

}  // namespace

// sub_B584: the object's state cleared (the kill's end).
void clear_killed(Machine& m, uint8_t x) {
    field(m, ram_obj_0658_damage_type, x) = 0;
    field(m, ram_obj_flags, x) = con_obj_flag_00;
    field(m, ram_obj_ai_subscript, x) = 0;
    field(m, ram_obj_anim_id, x) = 0;
}

namespace {

// sub_B581: killed (sub_0x03E7D1_kill_enemy: the flames), then cleared.
void kill(Machine& m, uint8_t& x) {
    x = call_for(m, x, kill_enemy_far);
    clear_killed(m, x);
}

// bra_B59C: every 8th frame's kill drops an item: every 5th of those a
// weapon (sub_0x03E7BB), else hearts and such (sub_A278); the object
// becomes the item (script = id - $60).
void drop_item(Machine& m, uint8_t& x) {
    if (++m.ram[ram_drop_counter] >= 0x05) {
        m.ram[ram_drop_counter] = 0;
        x = call_for(m, x, weapon_drop_far);
        m.cpu.a = field(m, ram_obj_id, x);
        x = call_for(m, x, convert_item);
    } else {
        x = call_for(m, x, drop_for_character);
    }
    field(m, ram_obj_ai_script, x) = uint8_t(field(m, ram_obj_id, x) - 0x60);   // loc_B5D1
    clear_killed(m, x);
}

// loc_B56F: points; then, while an object is dying in pieces (ram_009E),
// this one may become its next piece (and goes through the pick-up
// handler); else a drop or the flames.
void killed_with_points(Machine& m, uint8_t& x) {
    x = call_for(m, x, points_for_kill_far);
    if (m.ram[ram_009E_object_index] != 0) {
        m.cpu.x = x;
        bool piece = next_piece_far(m);
        x = m.cpu.x;
        if (piece) {
            x = call_for(m, x, pick_up);
            return;
        }
    }
    if ((m.ram[ram_frm_cnt] & 0x07) == 0)
        drop_item(m, x);
    else
        kill(m, x);
}

// bra_B53E_enemy_is_killed: a sound; some enemies go on to a last script
// step instead ($5B: 5, $57: $F); $59 and those below $48 just die; $5D
// takes its partner (ram_061D) along.
void killed(Machine& m, uint8_t& x) {
    uint8_t id = field(m, ram_obj_id, x);
    play_sound(m, (id == 0x4D || id == 0x4E || id == 0x5B || id == 0x57) ? con_sfx_kill_enemy : con_sfx_destroy_candle);
    if (id == 0x5B) {
        field(m, ram_obj_ai_subscript, x) = 0x05;
    } else if (id == 0x57) {
        field(m, ram_obj_ai_subscript, x) = 0x0F;
    } else if (id == 0x59 || id < 0x48) {
        kill(m, x);
    } else if (id == 0x5D) {   // bra_B5BC
        uint8_t partner = field(m, ram_061D_obj, x);
        clear_killed(m, partner);
        field(m, ram_obj_id, partner) = 0;
        field(m, ram_obj_ai_script, partner) = 0;
        x = m.ram[ram_006C_object_index];
        killed_with_points(m, x);
    } else {
        killed_with_points(m, x);
    }
}

// sub_B4C4: the pending damage (ram_obj_066A's high nibble) off an
// enemy's hp ($40-$67): stunned for a moment (tbl_B527) or killed.
// Frozen enemies (con_obj_flag_02) shatter; scripts $2D/$2E only flinch.
// Items $90-$92 have their own (loc_A2E2).
void take_damage(Machine& m, uint8_t& x) {
    uint8_t id = field(m, ram_obj_id, x);
    if (id < 0x40) return;
    if (id >= 0x68) {
        if (id >= 0x90 && id < con_index_all_items) x = call_for(m, x, candle);
        return;
    }
    if (field(m, ram_obj_flags, x) & con_obj_flag_02) {   // bra_B529
        x = call_for(m, x, points_for_kill_far);
        x = call_for(m, x, break_apart_far);
        return;
    }
    uint8_t stun_k = 0;
    uint8_t script = field(m, ram_obj_ai_script, x);
    if (script == 0x2D || script == 0x2E) {   // bra_B51E
        play_sound(m, con_sfx_28);
    } else {
        uint8_t pending = field(m, ram_obj_066A, x);
        m.ram[ram_0000_tFF9_useless] = pending;
        if ((pending & 0xF0) == 0) return;
        m.ram[ram_0001_t00C_damage] = uint8_t(pending >> 4);
        field(m, ram_obj_066A, x) = pending & 0x0F;
        uint8_t& hp = field(m, ram_obj_hp, x);
        hp = uint8_t(hp - m.ram[ram_0001_t00C_damage]);
        if (hp == 0 || (hp & 0x80)) {
            killed(m, x);
            return;
        }
        play_sound(m, con_sfx_hit_enemy);
        stun_k = id == 0x64 ? 1 : 0;
    }
    field(m, ram_obj_stun_timer, x) |= m.read(uint16_t(lbl::tbl_B527_stun_timer + stun_k));
}

// sub_B33A: what the subweapon leaves in its ram_061D: the object's damage
// type (objects $1B, $1D, $1E: 0; $67 only from the front, else its high
// nibble).
uint8_t mark_subweapon(Machine& m, uint8_t x, uint8_t w) {
    uint8_t id = field(m, ram_obj_id, x);
    uint8_t type = field(m, ram_obj_0658_damage_type, x);
    if (id == 0x67) {
        uint8_t ox = field(m, ram_obj_pos_X_lo, x), wx = field(m, ram_obj_pos_X_lo, w);
        bool behind = field(m, ram_obj_facing, x) ? ox < wx : ox >= wx;
        if (behind) type &= 0xF0;
    } else if (id >= 0x1B && id < 0x1F && id != 0x1C) {
        type = 0;
    }
    field(m, ram_061D_obj, w) = type;
    return type;
}

// sub_B31A: holy water (subweapon id 2) on an object of type 3 burns it.
void burn(Machine& m, uint8_t x, uint8_t w, uint8_t type) {
    if ((type & 0x0F) != 0x03 || field(m, ram_obj_id, w) != 0x02) return;
    m.ram[ram_obj_hp - 0x12 + w] |= 0x03;
    field(m, ram_obj_066A, x) = uint8_t((field(m, ram_obj_066A, x) & 0xF0) | 0x03);
}

// sub_B6E6: the stopwatch's freeze (subweapon id 6) on an enemy $40-$67:
// frozen (con_obj_flag_02), not stunned; $59 freezes slots 1-8 (the
// chain), $5D its partner too.
void freeze_one(Machine& m, uint8_t x) {   // sub_B700
    field(m, ram_obj_flags, x) |= con_obj_flag_02;
    field(m, ram_obj_stun_timer, x) &= 0x3F;
}

void freeze(Machine& m, uint8_t x) {
    uint8_t id = field(m, ram_obj_id, x);
    if (id < 0x40 || id >= 0x68) return;
    if (id == 0x59) {
        for (uint8_t i = 1; i < 9; i++)
            if (!(field(m, ram_obj_flags, i) & con_obj_flag_02)) freeze_one(m, i);
        return;
    }
    if (field(m, ram_obj_flags, x) & con_obj_flag_02) return;
    freeze_one(m, x);
    if (id == 0x5D) freeze_one(m, field(m, ram_061D_obj, x));
}

// bra_B25F: hit by the whip (once per swing: ram_obj_068E bit 0) or by a
// subweapon (bits 1-3 for slots $14-$16). A kill can leave the original
// another X, which it goes on with.
// (widescreen gameplay) `margin`: object x is in the margins, where the
// whip doesn't reach.
void weapon_hits(Machine& m, uint8_t x, bool margin = false) {
    uint8_t id = field(m, ram_obj_id, x);
    if (id == 0x16 || id == 0x47 || (id >= 0x71 && id < 0x90)) return;
    if (!margin && !(field(m, ram_obj_068E, x) & 0x01) && m.ram[ram_061D_wpn_damage + con_obj_index_weapon] != 0 &&
        m.ram[ram_wpn_anim_id + con_obj_index_weapon] != 0 && !apart_from_whip(m, x)) {
        field(m, ram_obj_068E, x) |= 0x01;
        add_damage(m, x, m.ram[ram_061D_wpn_damage + con_obj_index_weapon]);
        m.ram[ram_009E_object_index] = 0;
        whip_spark(m, x);
        take_damage(m, x);
    }
    for (m.ram[ram_009E_object_index] = 0x14; m.ram[ram_009E_object_index] < 0x17; m.ram[ram_009E_object_index]++) {
        uint8_t w = m.ram[ram_009E_object_index];
        if (field(m, ram_obj_id, w) == 0) continue;
        uint8_t bit = m.read(uint16_t(lbl::tbl_B2FE + (w - 0x14)));   // sub_B301
        if (field(m, ram_obj_068E, x) & bit) continue;
        if (wide::margin(m) != 0) {
            // (widescreen gameplay) compared by screen x: the subweapon's X
            // on the object's screen for the original's 8-bit distances.
            int dx = wide::object_x(m, w) - wide::object_x(m, x);
            if (dx < -0x80 || dx >= 0x80) continue;
            uint8_t real = field(m, ram_obj_pos_X_lo, w);
            field(m, ram_obj_pos_X_lo, w) = uint8_t(field(m, ram_obj_pos_X_lo, x) + dx);
            bool apart = apart_from_subweapon(m, x);
            field(m, ram_obj_pos_X_lo, w) = real;
            if (apart) continue;
        } else if (apart_from_subweapon(m, x)) {
            continue;
        }
        if (!(m.ram[ram_plr_id] & 0x01)) m.ram[ram_009C]++;   // sub_B759
        field(m, ram_obj_068E, x) |= bit;
        uint8_t power = field(m, ram_obj_config, w);
        m.ram[ram_0013_t004] = add_damage(m, x, power & 0xF0) & 0xF0;
        field(m, ram_obj_066A, x) = uint8_t((power & 0x0F) | m.ram[ram_0013_t004]);
        burn(m, x, w, mark_subweapon(m, x, w));
        if (field(m, ram_obj_id, w) == 0x06) {
            freeze(m, x);
            continue;
        }
        subweapon_spark(m, x);
        take_damage(m, x);
    }
}

}  // namespace

// sub_0x02F20B: object x against the player and the player's weapons. Not
// for objects a screen away or hidden (con_obj_flag_01/10), without a
// sprite, $1C, or items ($93 up); $68-$70 never touch.
void contact_and_hits(Machine& m, uint8_t x) {
    if (wide::object_in_margin(m, x) && !(field(m, ram_obj_flags, x) & con_obj_flag_10)) {
        // (widescreen gameplay) in the margins: the subweapons only.
        uint8_t id = field(m, ram_obj_id, x);
        if (field(m, ram_obj_anim_id, x) == 0 || id == 0x1C || id >= con_index_all_items) return;
        weapon_hits(m, x, true);
        return;
    }
    if (field(m, ram_obj_flags, x) & (con_obj_flag_01 | con_obj_flag_10)) return;
    if (field(m, ram_obj_anim_id, x) == 0) return;
    uint8_t id = field(m, ram_obj_id, x);
    if (id == 0x1C || id >= con_index_all_items) return;
    Then then = Then::Weapons;
    if (id < 0x90) {
        if (id >= 0x68 && id < 0x71) return;
        if ((m.ram[ram_0081_damage_type] & 0xF0) == 0)
            then = id >= 0x79 ? platform(m, x) : enemy_contact(m, x);
    }
    if (then == Then::Stop) return;
    if (then == Then::Touch) {   // loc_B250
        m.ram[ram_0091_object_index] = x;
        m.ram[ram_0090] = field(m, ram_obj_pos_X_lo, x) >= m.ram[ram_plr_pos_X_lo] ? 0 : 1;
    }
    weapon_hits(m, x);
}

}  // namespace game::objects
