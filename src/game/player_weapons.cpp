// player_weapons.cpp: the whip and the subweapons (from bank_9C.asm).
//
// The whip (Sypha's wand, Grant's knife) is object slot con_obj_index_weapon
// (13): it follows the player through the swing, and its frames carry the
// damage (ram_061D_wpn_damage). Subweapons fly in slots 14-16, each running
// its own small state machine (player_subweapons.cpp).
// Objects remember which weapon already hit them in this swing or throw:
// bit n of ram_obj_068E is slot 13 + n.
#include "game/player_internal.h"

namespace game::player {

namespace {

constexpr uint8_t kFirstProjectile = 0x14;   // slots 14-16

// sub_BAA2_check_if_enough_hearts_for_subweapon (tbl_BAB6_hearts_cost).
uint8_t hearts_cost(Machine& m, uint8_t subweapon) { return m.read(uint16_t(lbl::tbl_BAB6_hearts_cost + subweapon)); }

// sub_BAAA_decrease_hearts_from_subweapon_usage.
void pay_hearts(Machine& m, uint8_t subweapon) {
    const uint8_t cost = hearts_cost(m, subweapon);
    far_call(m, 0x80, [cost](Machine& mm) { decrease_hearts(mm, cost); });   // sub_E753
}

// bra_BA2E: the subweapon starts in slot i (the hearts paid for the
// player's slots, 14 and up).
void launch(Machine& m, uint8_t i, uint8_t subweapon) {
    if (i >= kFirstProjectile) pay_hearts(m, subweapon);
    m.ram[ram_obj_id + i] = subweapon;
    m.ram[ram_obj_stun_timer + i] = 0;
    m.ram[ram_061D_obj + i] = 0;
    m.ram[ram_obj_flags + i] = con_obj_flag_00;
}

// ofs_AE9B: a subweapon that left the screen is gone (the ice spell only
// hides, its slot stays taken).
void remove_if_off_screen(Machine& m, uint8_t i) {
    if (m.ram[ram_obj_stun_timer + i] == 2) return;
    uint8_t x = m.ram[ram_obj_pos_X_lo + i], y = m.ram[ram_obj_pos_Y_lo + i];
    if (int margin = wide::margin(m)) {   // (widescreen gameplay) the margins' sides
        int sx = wide::object_x(m, i);   // (X 0 is still "gone")
        if (x != 0 && sx >= 0x09 - margin && sx < 0xF8 + margin && y >= 0x10 && y < 0xE0) return;
        m.ram[ram_obj_flags + i] &= uint8_t(~con_obj_flag_01);
    } else if (x >= 0x09 && x < 0xF8 && y >= 0x10 && y < 0xE0) {
        return;
    }
    if (m.ram[ram_obj_id + i] == con_subweapon_ice_magic) {
        m.ram[ram_obj_pos_X_lo + i] = 0;
        m.ram[ram_obj_flags + i] = con_obj_flag_not_visible;
        return;
    }
    m.ram[ram_obj_id + i] = 0;
    m.ram[ram_obj_anim_id + i] = 0;
    m.ram[ram_obj_pos_X_lo + i] = 0;
    m.ram[ram_obj_pos_Y_lo + i] = 0;
}

}  // namespace

// sub_BC62 / sub_BC55: a new swing or throw from slot 13-16 may hit every
// enemy (slots 1-12) again. (Other slots: nothing.)
void clear_hit_flags(Machine& m, uint8_t slot) {
    if (uint8_t(slot - con_obj_index_weapon) >= 4) return;
    uint8_t mask = uint8_t(~(1 << (slot - con_obj_index_weapon)));   // tbl_BC7D
    for (uint8_t i = 1; i <= con_max_obj_enemy_index; i++) m.ram[ram_obj_068E + i] &= mask;
}

// sub_B9F5: Up + B throws the character's subweapon if there are hearts
// for it and a free slot: ram_subweapon_multiplier more may fly at once
// (double and triple shots); the ice and lightning spells need all three
// slots. The stopwatch stops time instead (and doesn't count as thrown).
bool throw_subweapon(Machine& m) {
    uint8_t player = m.ram[ram_player];
    uint8_t subweapon = m.ram[ram_subweapon_id + player];
    if (subweapon == 0) return false;
    if (m.ram[ram_hearts] < hearts_cost(m, subweapon)) return false;
    if (subweapon == con_subweapon_ice_magic || subweapon == con_subweapon_lightning_magic) {
        if ((m.ram[ram_obj_id + 0x14] | m.ram[ram_obj_id + 0x15] | m.ram[ram_obj_id + 0x16]) != 0) return false;
        launch(m, kFirstProjectile, subweapon);
        return true;
    }
    if (subweapon == con_subweapon_stopwatch) {
        if (m.ram[ram_stopwatch_flag] != 0) return false;
        pay_hearts(m, subweapon);
        m.ram[ram_stopwatch_timer] = 0xB4;
        m.ram[ram_stopwatch_flag] = 1;
        m.ram[ram_06C9_se_flag] = 1;
        silence_sound(m);   // the music
        return false;
    }
    uint8_t x = kFirstProjectile;
    return throw_into_slots(m, x, subweapon, m.ram[ram_subweapon_multiplier + player]);
}

// ofs_036_0x03BA25_03: subweapon `subweapon` into the first free one of
// slots x.. (three; `extra` more than the first may be taken). True if
// thrown; x the slot (or where the search stopped).
bool throw_into_slots(Machine& m, uint8_t& x, uint8_t subweapon, uint8_t extra) {
    for (uint8_t count = 3;; x++) {
        if (m.ram[ram_obj_id + x] == 0) {
            launch(m, x, subweapon);
            return true;
        }
        if (--extra & 0x80) return false;
        if (--count == 0) {
            x++;
            return false;
        }
    }
}

// sub_BA69: Alucard's B: fireballs (object 0A), one more per
// ram_subweapon_power level, in the free ones of slots `first`.. (three;
// ram_05D8: the shot's number in the volley). Free, no hearts. True if
// any flew. X as the original leaves it.
bool shoot_fireballs(Machine& m, uint8_t first) {
    uint8_t extra = m.ram[ram_subweapon_power + m.ram[ram_player]];
    uint8_t shot = 0;
    uint8_t i = first;
    for (uint8_t count = 3;; i++) {
        if (m.ram[ram_obj_id + i] == 0) {
            m.ram[ram_05D8_obj + i] = shot++;
            m.ram[ram_obj_id + i] = 0x0A;
            m.ram[ram_obj_stun_timer + i] = 0;
            m.ram[ram_061D_obj + i] = 0;
        }
        if (--extra & 0x80) break;
        if (--count == 0) {
            i++;
            break;
        }
    }
    return shot != 0;
}

// sub_BAF2: the throwing animation of slot x (the player's, 0; the
// doppelganger's own): tbl_BB76_animation_data per character; which list
// by the state, tbl_BB64_obj_state, and for Grant on walls tbl_BB6F; on
// stairs by the way he faces. True at its end.
bool throw_animation(Machine& m, uint8_t x) {
    if (--m.ram[ram_obj_anim_timer + x] != 0) return false;
    uint8_t s = m.ram[ram_obj_stun_timer + x];
    uint8_t id = m.ram[ram_obj_id + x];
    uint16_t lists = word_at(m, uint16_t(lbl::tbl_BB76_animation_data + id * 2));
    int offset = -1;
    if (id == 2) {   // bra_BAC2_02 (ram_05AA_plr: the player's, whichever slot)
        for (uint8_t i = 0;; i += 2) {
            uint8_t entry = m.read(uint16_t(lbl::tbl_BB6F + i));
            if (entry == 0xFF) break;
            if (entry != s) continue;
            if (entry == con_plr_state_46 && m.ram[ram_05AA_plr] == 0x0D) i += 2;   // climbing down
            offset = m.read(uint16_t(lbl::tbl_BB6F + i + 1));
            break;
        }
    }
    if (offset < 0) {
        offset = m.read(uint16_t(lbl::tbl_BB64_obj_state + 1));   // not listed: the first
        for (uint8_t i = 0;; i += 2) {
            uint8_t entry = m.read(uint16_t(lbl::tbl_BB64_obj_state + i));
            if (entry == 0xFF) break;
            if (entry != s) continue;
            if (entry == con_plr_state_subw_atk_on_stairs) {
                bool down_right = m.ram[ram_obj_ai_script + x] != 0;
                if (m.ram[ram_obj_facing + x] ? down_right : !down_right) i += 2;   // facing down the stairs
            }
            offset = m.read(uint16_t(lbl::tbl_BB64_obj_state + i + 1));
            break;
        }
    }
    uint16_t frames = word_at(m, uint16_t(lists + offset));   // loc_BB3F
    uint8_t n = m.ram[ram_obj_anim_cnt + x];
    uint8_t animation = m.read(uint16_t(frames + n));
    if (animation == 0xFF) return true;
    m.ram[ram_obj_anim_id + x] = animation;
    m.ram[ram_obj_anim_timer + x] = m.read(uint16_t(frames + uint8_t(n + 1)));
    m.ram[ram_obj_anim_cnt + x] += 2;
    return false;
}

// sub_BDC4_clear_obj_animation_13 (and loc_BDC6 for any slot): the whip is
// put away.
void clear_weapon(Machine& m, uint8_t slot) {
    m.ram[ram_obj_anim_id + slot] = 0;
    m.ram[ram_061D_obj + slot] = 0;
}

// sub_BC89: a frame of the whip attack. The first frame takes out the
// weapon: Trevor's whip at its level (ram_subweapon_power: 0-2; the stronger
// two flash), Sypha's wand, Grant's knife (no sprite of its own). Then the
// player's arm (tbl_BDDA by character and state, frames in tbl_BE01) and
// the weapon's frames and damage (tbl_BE91_weapon_animation_data; the
// short whip ducking uses list 5). True at the end. The swinger is slot
// `owner` with its weapon in `slot` (the player: 0 and 13; the
// doppelganger: its own and 5).
bool whip_animation(Machine& m, uint8_t owner, uint8_t slot) {
    uint8_t id = m.ram[ram_obj_id + owner], s = m.ram[ram_obj_stun_timer + owner];
    uint8_t facing = m.ram[ram_obj_facing + owner];
    uint8_t x = m.ram[ram_obj_pos_X_lo + owner], y = m.ram[ram_obj_pos_Y_lo + owner];
    if (m.ram[ram_obj_stun_timer + slot] == 0) {
        if (slot == kWeapon) clear_hit_flags(m, kWeapon);   // sub_BC62
        uint8_t weapon, flags = con_obj_flag_00;
        if (id == 1) {
            weapon = 3;
        } else if (id == 2) {
            weapon = 4;
            flags = con_obj_flag_not_visible;
        } else {   // (Trevor's level in his slot: 0 in the original, 1 when he joins as the ally)
            weapon = m.ram[ram_subweapon_power + (slot == kWeapon ? m.ram[ram_player] : 0)];
        }
        m.ram[ram_obj_flags + kWeapon] = flags;   // (slot 13's, whichever slot swings)
        m.ram[ram_obj_id + slot] = weapon;
        m.ram[ram_obj_anim_cnt + slot] = 0;
        m.ram[ram_obj_spr_A + slot] = 0;
        m.ram[ram_obj_anim_id + slot] = 0;
        m.ram[ram_obj_anim_timer + slot] = 1;
        m.ram[ram_obj_type + slot] = m.ram[ram_obj_type + owner];
        m.ram[ram_obj_facing + slot] = facing;
        m.ram[ram_obj_stun_timer + slot]++;
        return false;
    }
    uint8_t weapon = m.ram[ram_obj_id + slot];
    if (weapon == 1 || weapon == 2) m.ram[ram_obj_spr_A + slot] = m.ram[ram_frm_cnt] & 3;
    uint16_t list = word_at(m, uint16_t(lbl::tbl_BDDA + id * 2));
    m.ram[ram_obj_pos_X_lo + slot] = x;
    m.ram[ram_obj_pos_Y_lo + slot] = s == con_plr_state_normal_atk_duck ? uint8_t(y + 8) : y;
    uint8_t index = 0;
    for (uint8_t i = 0;; i += 2) {
        uint8_t entry = m.read(uint16_t(list + i));
        if (entry == 0xFF) {
            clear_weapon(m, slot);
            return true;
        }
        if (entry != s) continue;
        if (entry == con_plr_state_normal_atk_on_stairs) {
            bool down_right = m.ram[ram_obj_ai_script + owner] != 0;
            if (facing ? down_right : !down_right) i += 2;
        }
        index = m.read(uint16_t(list + i + 1));
        break;
    }
    uint16_t frames = word_at(m, uint16_t(lbl::tbl_BE01 + index));
    if (--m.ram[ram_obj_anim_timer + slot] != 0) return false;
    uint8_t n = m.ram[ram_obj_anim_cnt + slot];
    uint8_t row = uint8_t(n * 3);
    uint8_t animation = m.read(uint16_t(frames + row));
    if (animation == 0xFF) {
        clear_weapon(m, slot);
        return true;
    }
    m.ram[ram_obj_anim_id + owner] = animation;
    m.ram[ram_obj_anim_timer + slot] = m.read(uint16_t(frames + uint8_t(row + 1)));
    uint8_t dx = m.read(uint16_t(frames + uint8_t(row + 2)));
    m.ram[ram_obj_pos_X_lo + owner] = uint8_t((facing ? -dx : dx) + x);
    if (weapon == 0 && s == con_plr_state_normal_atk_duck) weapon = 5;
    uint16_t weapon_frames = word_at(m, uint16_t(lbl::tbl_BE91_weapon_animation_data + weapon * 2));
    m.ram[ram_obj_anim_id + slot] = m.read(uint16_t(weapon_frames + uint8_t(n * 2)));
    m.ram[ram_061D_wpn_damage + slot] = m.read(uint16_t(weapon_frames + uint8_t(n * 2 + 1)));
    m.ram[ram_obj_anim_cnt + slot]++;
    return false;
}

// sub_BECB: standing up in the middle of a whip attack: the arm's frame of
// the swing so far. (sic) The list's low byte is always Trevor's (LDA
// tbl_BDDA without the index).
void whip_stand_up_frame(Machine& m) {
    uint16_t list = uint16_t(m.read(lbl::tbl_BDDA) | m.read(uint16_t(lbl::tbl_BDDA + 1 + m.ram[ram_plr_id] * 2)) << 8);
    uint16_t frames = word_at(m, uint16_t(lbl::tbl_BE01 + m.read(uint16_t(list + 1))));
    uint8_t n = uint8_t(m.ram[ram_obj_anim_cnt + kWeapon] - 1);
    if (n & 0x80) return;
    m.ram[ram_plr_anim_id] = m.read(uint16_t(frames + uint8_t(n * 3)));
}

// sub_AE52: the subweapons in flight, slots 14-16: each runs its state
// (run_subweapon, player_subweapons.cpp), then one that left the screen is
// removed (the original's handlers return through ofs_AE9B, which it
// pushes). While the player dies they stop (all but the drowning bubbles).
void subweapons(Machine& m) {
    m.ram[ram_0010_t01C_object_index] = 0;   // thrown by the player
    m.ram[ram_0012_t00B] = m.ram[ram_copy_plr_id];
    m.ram[ram_0017_t016_loop_counter] = 3;
    uint8_t i = kFirstProjectile;
    for (;;) {
        if (m.ram[ram_obj_id + i] != 0 && !subweapon_frame(m, i)) return;
        if (--m.ram[ram_0017_t016_loop_counter] == 0) return;
        i++;
    }
}

// loc_AE6D: a frame of the subweapon in slot i (its thrower and character
// in $10, $12). False if the frame stops there.
bool subweapon_frame(Machine& m, uint8_t i) {
    if (m.ram[ram_obj_id + i] != 0x0C && (m.ram[ram_00BF_death_script] & 0x80)) return false;
    if (!run_subweapon(m, i)) return false;
    remove_if_off_screen(m, i);
    return true;
}

// ofs_036_0x03AE4F_04: the doppelganger's subweapon in slot i (thrown by
// slot 1, its character ram_07EC).
void doppelganger_subweapon(Machine& m, uint8_t i) {
    m.ram[ram_0010_t01C_object_index] = 1;
    m.ram[ram_0012_t00B] = m.ram[ram_07EC];
    m.ram[ram_0017_t016_loop_counter] = 1;
    subweapon_frame(m, i);
}

}  // namespace game::player

namespace game {

bool doppelganger_routine(Machine& m, uint8_t& x, uint8_t k) {
    using namespace player;
    switch (k) {
    case 0x00: take_off(m, x, m.ram[ram_0010_t00E_buttons]); return false;
    case 0x01: jump_arc(m, x); return false;
    case 0x02: start_fall_arc(m, x); return false;
    case 0x03:   // Y = ram_player (its multiplier), $08 the subweapon
        return throw_into_slots(m, x, m.ram[ram_0008_t038_subweapon_id], m.ram[ram_subweapon_multiplier + m.cpu.y]);
    case 0x04: doppelganger_subweapon(m, x); return false;
    case 0x05: return throw_animation(m, x);
    case 0x06: {
        bool shot = shoot_fireballs(m, x);
        x = m.cpu.x;
        return shot;
    }
    case 0x07: return whip_animation(m, 1, x);   // swung by slot 1 ($10)
    default: no_handler("tbl_A452", k);
    }
}

}  // namespace game
