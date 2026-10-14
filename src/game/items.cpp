// Items (bank_96.asm $A0FC-$A40A, $B52F-$B738 and two AI helpers):
//
// - what an item does when picked up (item ids $93-$B0): subweapons (the
//   character's own version: tbl_A14D, tbl_A15B_axe, tbl_A171_subweapon),
//   weapon upgrades, the potion, the rosary (every enemy on the screen
//   killed), money, an extra life, hearts, the multipliers;
// - what a drop becomes for the character holding it: a weapon upgrade
//   while not at full power, a multiplier now and then, a subweapon the
//   character can use (or hearts instead of the one it has);
// - the stopwatch's freeze on enemies, an enemy's damage by stage.
#include "game/items.h"

#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t field, uint8_t x) { return m.ram[uint16_t(field + x)]; }

uint8_t player(Machine& m) { return ram(m, ram_player); }
void back_to_object(Machine& m) { m.cpu.x = rc::nz(m.cpu, ram(m, ram_006C_object_index)); }

// --- Picking up --------------------------------------------------------------------------------

// sub_A17B_pick_up_weapon_sound: a new subweapon: no multiplier.
void new_subweapon_sound(Machine& m) {
    ram(m, ram_009C) = 0;
    ram(m, uint16_t(ram_subweapon_multiplier + player(m))) = 0;
    play_sound(m, con_sfx_pick_up_weapon);
}

void set_subweapon(Machine& m, uint8_t id) {   // bra_A16B
    m.cpu.y = rc::nz(m.cpu, player(m));
    ram(m, uint16_t(ram_subweapon_id + m.cpu.y)) = id;
}

// loc_A1FB_money_bag___1000: points from tbl_A20F/tbl_A218 entry y.
void money_points(Machine& m, uint8_t y) {
    ram(m, ram_0000_t046_add + 2) = m.read(uint16_t(lbl::tbl_A20F_score_hundreds + y));
    ram(m, ram_0000_t046_add + 3) = m.read(uint16_t(lbl::tbl_A218_score_tens + y));
    ram(m, ram_0000_t046_add + 1) = 0;
    far_call(m, 0x80, add_score);   // sub_E777
    back_to_object(m);
}

// sub_B52F_clear_some_obj_data
void clear_some(Machine& m, uint8_t x) {
    for (uint16_t f : {ram_obj_ai_subscript, ram_obj_anim_id, ram_obj_type, ram_obj_0658_damage_type}) obj(m, f, x) = 0;
}

// The rosary: every enemy ($48-$67) of slots 1-$0C killed for its points.
void rosary(Machine& m) {
    play_sound(m, con_sfx_pick_up_rosary);
    for (uint8_t x = 1; x < 0x0D; x++) {
        uint8_t id = obj(m, ram_obj_id, x);
        if (id < 0x48 || id >= 0x68) continue;
        m.cpu.x = x;
        with_bank(m, 0x88, points_for_kill);   // sub_E7CC
        obj(m, ram_obj_id, x) = con_obj_id_6F;
        obj(m, ram_obj_ai_script, x) = 0x18;
        obj(m, ram_obj_ai_subscript, x) = 0;
        obj(m, ram_obj_flags, x) = con_obj_flag_00;
        clear_some(m, x);
    }
    ram(m, ram_00B2_counter) = 0x20;   // the screen flashes
    back_to_object(m);
}

// A multiplier: kept unless the subweapon is the stopwatch (or a magic):
// then 1000 points instead.
void multiplier(Machine& m, uint8_t x, uint8_t id) {
    play_sound(m, con_sfx_pick_up_weapon);
    uint8_t sub = ram(m, uint16_t(ram_subweapon_id + player(m)));
    bool useless = sub == con_subweapon_stopwatch || (sub >= 0x05 && sub < 0x08);
    if (!useless) {
        uint8_t level = uint8_t(id - 0xAE);
        m.cpu.y = rc::nz(m.cpu, player(m));
        ram(m, uint16_t(ram_subweapon_multiplier + m.cpu.y)) = level;
        return;
    }
    obj(m, ram_obj_id, x) = con_obj_id_A7;
    obj(m, ram_obj_ai_script, x) = 0x47;
    obj(m, ram_obj_ai_subscript, x) = 0x04;
    money_points(m, 0x04);
}

}  // namespace

// sub_A0FC_item_pickup_handler: item object x's effect.
void pick_up(Machine& m) {
    uint8_t x = m.cpu.x;
    uint8_t id = obj(m, ram_obj_id, x);
    switch (id) {
        case 0x95: case 0x9B:   // daggers
            new_subweapon_sound(m);
            return set_subweapon(m, m.read(uint16_t(lbl::tbl_A14D + ram(m, ram_plr_id))));
        case 0x93: case 0x9C:   // axes
            new_subweapon_sound(m);
            return set_subweapon(m, m.read(uint16_t(lbl::tbl_A15B_axe + ram(m, ram_plr_id))));
        case 0x94: case 0x96: case 0x97: case 0x98: case 0x99: case 0x9A:   // the others
            new_subweapon_sound(m);
            return set_subweapon(m, m.read(uint16_t(lbl::tbl_A171_subweapon + uint8_t(id - con_index_all_items))));
        case 0x9D: case 0x9E:   // weapon upgrades
            play_sound(m, con_sfx_pick_up_weapon);
            ram(m, ram_00B7_flag) = 0x01;
            m.cpu.y = player(m);
            ram(m, uint16_t(ram_subweapon_power + m.cpu.y)) = uint8_t(id - 0x9C);
            obj(m, ram_obj_anim_id, x) = 0;
            obj(m, ram_obj_id, x) = 0;
            obj(m, ram_obj_ai_script, x) = 0;
            return;
        case 0xA1:   // the invincibility potion
            play_sound(m, con_sfx_invincibility);
            ram(m, ram_00AD_timer) = 0xB4;
            return back_to_object(m);
        case 0xA2: return rosary(m);
        case 0xAC:   // an extra life
            ram(m, ram_00D7_extra_life_flag) = 0x01;
            far_call(m, 0x80, add_life);   // sub_E748
            return back_to_object(m);
        case 0xAD: case 0xAE: {   // hearts
            play_sound(m, con_sfx_pick_up_heart);
            const uint8_t hearts = m.read(uint16_t(lbl::tbl_A240_hearts + uint8_t(id - 0xAD)));
            far_call(m, 0x80, [hearts](Machine& mm) { add_hearts(mm, hearts); });   // sub_E760
            return back_to_object(m);
        }
        case 0xAF: case 0xB0: return multiplier(m, x, id);
        default:
            if (id >= 0xA3 && id <= 0xAB) {   // money
                play_sound(m, con_sfx_pick_up_money);
                return money_points(m, uint8_t(id - 0xA3));
            }
            return;   // $9F, $A0: nothing
    }
}

namespace {

// --- What drops become -------------------------------------------------------------------------

// sub_A3F8_check_if_weapon_upgrade_item_already_exists: Z set (true) if an enemy slot holds item `id`.
bool item_exists(Machine& m, uint8_t id) {
    ram(m, ram_0000_t0D4_weapon_upgrade_obj_id) = id;
    for (uint8_t y = 1; y <= con_max_obj_enemy_index; y++) {
        if (obj(m, ram_obj_id, y) == id) return true;
    }
    return false;
}

// sub_A3E8: (the character holds a subweapon and bit 0 of object slot
// `player`'s id, sic) false lets a multiplier come.
bool no_multiplier(Machine& m) {
    m.cpu.y = player(m);
    if (ram(m, uint16_t(ram_subweapon_id + m.cpu.y)) == 0) return true;
    return obj(m, ram_obj_id, m.cpu.y) & 0x01;
}

// ofs_010_A3B4: a small heart, or (every 10 kills ram_009C, for Trevor and
// Grant, up to their limit tbl_A3E6) the next multiplier (tbl_A3E4).
void heart_or_multiplier(Machine& m, uint8_t x) {
    uint8_t item = con_obj_id_AE;
    if (!no_multiplier(m) && ram(m, ram_009E_object_index) != 0 && ram(m, ram_009C) >= 0x0A) {
        ram(m, ram_009C) = 0;
        if (!(ram(m, ram_plr_id) & 0x01)) {
            m.cpu.y = player(m);
            uint8_t level = ram(m, uint16_t(ram_subweapon_multiplier + m.cpu.y));
            if (level < m.read(uint16_t(lbl::tbl_A3E6_02 + m.cpu.y))) item = m.read(uint16_t(lbl::tbl_A3E4_subweapon_multipliers + level));
        }
    }
    obj(m, ram_obj_id, x) = item;
}

// Trevor and Alucard: a weapon upgrade (tbl_A2AE) unless at full power or
// short of hearts (4, or 8 for the second), and none on the screen.
void upgrade_or_heart(Machine& m, uint8_t x, uint8_t power) {
    uint8_t y = 0;
    bool offer = false;
    if (power == 0) offer = ram(m, ram_hearts) >= 0x04;
    else if (power != 0x02 && ram(m, ram_hearts) >= 0x08) {
        y = 0x01;
        offer = true;
    }
    if (offer && !item_exists(m, m.read(uint16_t(lbl::tbl_A2AE_weapons_upgrade_obj_id + y)))) {
        obj(m, ram_obj_id, x) = ram(m, ram_0000_t0D4_weapon_upgrade_obj_id);
        return;
    }
    heart_or_multiplier(m, x);
}

}  // namespace

// sub_A278_replace_drop_based_on_player. The weapon's level is the
// character's slot's (the original reads Trevor's at slot 0 and Alucard's
// at 1, where they always are; with a random start either can be either,
// and the pickup sets the slot's: an upgrade the drop never saw taken
// came again and again).
void drop_for_character(Machine& m) {
    uint8_t x = m.cpu.x;
    uint8_t who = ram(m, ram_plr_id);
    uint8_t power = ram(m, uint16_t(ram_subweapon_power + ram(m, ram_player)));
    if (who == con_player_Trevor || who == con_player_Alucard) upgrade_or_heart(m, x, power);
    else heart_or_multiplier(m, x);
}

namespace {

// loc_B5CE / loc_B5D1: the item as dropped (its AI script id - $60), then sub_B584.
void finish_drop(Machine& m, bool replace) {
    if (replace) drop_for_character(m);
    uint8_t x = m.cpu.x;
    obj(m, ram_obj_ai_script, x) = uint8_t(obj(m, ram_obj_id, x) - 0x60);
    objects::clear_killed(m, x);
}

// loc_A398: subweapon item `id`, or (the one the character has) hearts and such instead.
void unless_held(Machine& m, uint8_t x, uint8_t id) {
    ram(m, ram_0010_t02B_obj_id) = id;
    uint8_t sub = m.read(uint16_t(lbl::tbl_A171_subweapon + uint8_t(id - con_index_all_items)));
    m.cpu.y = player(m);
    if (sub == ram(m, uint16_t(ram_subweapon_id + m.cpu.y))) return finish_drop(m, true);
    obj(m, ram_obj_id, x) = id;
}

}  // namespace

// sub_A30B_convert_weapon_items_based_on_player (A = the item, $93-$97):
// the version for the character: Sypha's magic for Trevor's subweapons,
// Grant's dagger or axe, Alucard nothing (sub A3B4).
void convert_item(Machine& m) {
    uint8_t x = m.cpu.x;
    uint8_t item = m.cpu.a;
    uint8_t who = ram(m, ram_plr_id);
    if (item == con_obj_id_97) return unless_held(m, x, con_obj_id_97);   // the stopwatch
    if (who == con_player_Alucard) return heart_or_multiplier(m, x);
    auto grant = [&](uint8_t own, uint8_t version) {   // ofs_008_..._02_Grant: a partner's view
        if (who == con_player_Trevor) return unless_held(m, x, version);
        if (ram(m, ram_subweapon_id + 1) == own) return finish_drop(m, true);
        obj(m, ram_obj_id, x) = version;
    };
    switch (item) {
        case con_obj_id_93:   // the axe
            if (who == con_player_Sypha) return unless_held(m, x, con_obj_id_98);
            return grant(con_subweapon_g_axe, con_obj_id_93);
        case con_obj_id_94:   // the boomerang
            if (who == con_player_Trevor) return unless_held(m, x, con_obj_id_94);
            if (who == con_player_Sypha) return unless_held(m, x, con_obj_id_9A);
            return grant(con_subweapon_g_axe, con_obj_id_93);
        case con_obj_id_95:   // the dagger
            if (who == con_player_Sypha) return unless_held(m, x, con_obj_id_98);
            return grant(con_subweapon_g_dagger, con_obj_id_95);
        default:   // holy water
            if (who == con_player_Trevor) return unless_held(m, x, con_obj_id_96);
            if (who == con_player_Sypha) return unless_held(m, x, con_obj_id_99);
            return grant(con_subweapon_g_dagger, con_obj_id_95);
    }
}

// loc_A2E2_90_92: a candle broken: its item (ram_05D8_obj): an extra life
// only once, hearts by the character, Sypha's items as they are, others
// converted; then dropped and sub_0x03FFBA.
void candle(Machine& m) {
    uint8_t x = m.cpu.x;
    play_sound(m, con_sfx_destroy_candle);
    m.cpu.x = x;
    uint8_t item = obj(m, ram_05D8_obj, x);
    bool by_character = false, keep = false;
    if (item == con_obj_id_AC) {
        if (ram(m, ram_00D7_extra_life_flag) == 0) keep = true;
        else by_character = true;
    } else if (item == con_obj_id_AE) {
        by_character = true;
    } else if (item >= con_index_Sypha_items) {
        keep = true;
    } else {
        m.cpu.a = item;
        convert_item(m);
    }
    if (by_character) drop_for_character(m);
    if (!keep) item = obj(m, ram_obj_id, x);
    obj(m, ram_obj_id, x) = item;
    obj(m, ram_obj_ai_script, x) = uint8_t(item - 0x60);
    objects::clear_killed(m, x);
    with_bank(m, 0x82, defeated_bit);   // sub_FFAA
}

namespace {

// --- The stopwatch, damage ---------------------------------------------------------------------

// sub_B700: object x frozen (flag 02), its stun time cleared.
void freeze(Machine& m, uint8_t x) {
    obj(m, ram_obj_flags, x) |= con_obj_flag_02;
    obj(m, ram_obj_stun_timer, x) &= 0x3F;
}

// sub_B6E6: the stopwatch freezes enemy x ($40-$67); object $5D its partner too, $59 slots 1-8.
void stopwatch_freeze(Machine& m) {
    uint8_t x = m.cpu.x;
    uint8_t id = obj(m, ram_obj_id, x);
    if (id < 0x40 || id >= 0x68) return;
    if (id == 0x59) {
        for (uint8_t i = 1; i < 0x09; i++)
            if (!(obj(m, ram_obj_flags, i) & con_obj_flag_02)) freeze(m, i);
        return back_to_object(m);
    }
    if (obj(m, ram_obj_flags, x) & con_obj_flag_02) return;
    freeze(m, x);
    if (id != 0x5D) return;
    freeze(m, obj(m, ram_061D_obj, x));
    back_to_object(m);
}

}  // namespace

// sub_8131: in gameplay state 1B (the vanishing floor) unfrozen enemies
// freeze for its time (A 0); otherwise A the AI script.
void freeze_in_state_1b(Machine& m) {
    uint8_t x = m.cpu.x;
    if (ram(m, ram_002A_script) == con_002A_1B && !(obj(m, ram_obj_flags, x) & con_obj_flag_02)) {
        stopwatch_freeze(m);
        x = m.cpu.x;
        obj(m, ram_05D8_obj, x) = uint8_t(ram(m, ram_00C7_timer) + 0x04);
        stun_look(m, x);
        m.cpu.a = rc::nz(m.cpu, 0);
        return;
    }
    m.cpu.a = rc::nz(m.cpu, obj(m, ram_obj_ai_script, x));
}

// sub_0x02DFD9: the damage enemy x does: by stage (tbl_9FE7: stages 0-2,
// 3-$0B, after), $30 in the 2nd quest.
void enemy_damage_by_stage(Machine& m) {
    uint8_t x = m.cpu.x;
    uint8_t damage;
    if (ram(m, ram_quest) != 0) {
        damage = 0x30;
    } else {
        uint8_t stage = ram(m, ram_blk_id_hi);
        m.cpu.y = stage < 0x03 ? 0 : stage < 0x0C ? 1 : 2;
        damage = m.read(uint16_t(lbl::tbl_9FE7 + m.cpu.y));
    }
    obj(m, ram_obj_0658_damage_type, x) = damage;
}

}  // namespace game
