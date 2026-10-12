// Bank $88's game routines (bank_88.asm $B1B4-$BAD3; the rest of the bank
// is the sound engine): starting the character swap, the swapped
// character's state, where a room starts the player and its timer, an
// object's height table, kills (points, drops, the death script), and the
// weapons' hit box offsets.
#include "game/bank80.h"
#include "game/boss_internal.h"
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
uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

void set_pointer(Machine& m, uint16_t zp, uint16_t to) {
    ram(m, zp) = uint8_t(to);
    ram(m, uint16_t(zp + 1)) = uint8_t(to >> 8);
}
uint8_t at_pointer(Machine& m, uint16_t zp, uint8_t y) {
    return m.read(uint16_t((ram(m, zp) | ram(m, uint16_t(zp + 1)) << 8) + y));
}

// --- The character swap ------------------------------------------------------------------------

}  // namespace

// sub_0x0131C4_try_to_swap_players: C set if the swap starts (gameplay
// state 0B or 0C): not with frozen objects, without a partner, or while
// dying. Horizontal rooms keep their split (sub_B1E6_save_some_values).
bool try_to_swap(Machine& m) {
    bool can = (ram(m, ram_00C4_frozen_objects) | ram(m, ram_00C4_frozen_objects + 1)) == 0 &&
               !(ram(m, uint16_t(ram_0039 + (ram(m, ram_player) ^ 0x01))) & 0x80) &&
               ram(m, ram_plr_state) != con_plr_state_2C && ram(m, ram_plr_state) != con_plr_state_death;
    if (!can) {
        return false;
    }
    if (ram(m, ram_blk_scroll_type) & 0x80) {
        ram(m, ram_002A_script) = con_002A_swap_players_V;
    } else {
        ram(m, ram_00A6_copy_003F_copy_irq_handler) = ram(m, ram_next_irq_handler);
        ram(m, ram_00A7_copy_0041_scanline) = ram(m, ram_0041_scanline);
        ram(m, ram_00A8_copy_0042) = ram(m, ram_0042_scanline);
        ram(m, ram_00A9_copy_for_5204) = ram(m, ram_for_5204);
        ram(m, ram_00AA_copy_002A_script) = ram(m, ram_002A_script);
        ram(m, ram_002A_script) = con_002A_swap_players_H;
    }
    ram(m, ram_006B_subscript) = 0;
    return true;
}

// sub_0x01320B: the new character's state for the old one's
// (tbl_B269_state_converter by partner and direction), its animation
// standing or on stairs; Grant is a bit lower (tbl_B211).
void swapped_state(Machine& m) {
    uint8_t state;
    const uint8_t from = ram(m, uint16_t(ram_0039 + ram(m, ram_player))),
                  to = ram(m, uint16_t(ram_0039 + (ram(m, ram_player) ^ 0x01)));
    if (ram(m, ram_0039) == con_player_Trevor) {   // the original
        ram(m, ram_0000_t117) = uint8_t((ram(m, ram_partner) - 1) << 2);
        uint8_t y = uint8_t((ram(m, ram_player) << 1) + ram(m, ram_0000_t117));
        set_pointer(m, ram_0008_t018_data, word(m, uint16_t(lbl::tbl_B269_state_converter + y)));
        state = at_pointer(m, ram_0008_t018_data, ram(m, ram_plr_state) >> 1);
    } else {   // (enhancement: Trevor joined as an ally) through Trevor's states: from -> Trevor -> to
        auto convert = [&](uint8_t partner, bool to_trevor, uint8_t s) {
            uint16_t list = word(m, uint16_t(lbl::tbl_B269_state_converter + uint8_t(((partner - 1) << 2) + (to_trevor ? 2 : 0))));
            return m.read(uint16_t(list + (s >> 1)));
        };
        state = ram(m, ram_plr_state);
        if (from != con_player_Trevor) state = convert(from, true, state);
        if (to != con_player_Trevor) state = convert(to, false, state);
    }
    ram(m, ram_plr_state) = state;
    if (state == con_plr_state_00) {
        ram(m, ram_plr_anim_id) = 0x02;
    } else if (state == con_plr_state_idle_on_stairs) {
        obj(m, ram_wpn_anim_id, con_obj_index_weapon) = 0;
        obj(m, ram_061D_wpn_damage, con_obj_index_weapon) = 0;
        bool up_left = ram(m, ram_05EF_plr) != 0;
        bool facing_left = ram(m, ram_plr_facing) != 0;
        ram(m, ram_plr_anim_id) = (facing_left != up_left) ? 0x0A : 0x0C;
    }
    if (ram(m, ram_0039) != con_player_Trevor) {   // (enhancement) Grant 4 lower
        if (from == con_player_Grant) ram(m, ram_plr_pos_Y_lo) = uint8_t(ram(m, ram_plr_pos_Y_lo) - 4);
        if (to == con_player_Grant) ram(m, ram_plr_pos_Y_lo) = uint8_t(ram(m, ram_plr_pos_Y_lo) + 4);
        return;
    }
    if (ram(m, ram_partner) != con_player_Grant) return;
    m.cpu.y = ram(m, ram_player);
    ram(m, ram_plr_pos_Y_lo) = uint8_t(m.read(uint16_t(lbl::tbl_B211_pos_Y_lo + m.cpu.y)) + ram(m, ram_plr_pos_Y_lo));
}

namespace {

// --- Room starts -------------------------------------------------------------------------------

// sub_B325_prepare_blk_id_fr_and_blk_timer: the room's first part and its
// time (hundreds) from tbl_B3AD.
void room_part_and_timer(Machine& m) {
    set_pointer(m, ram_0008_t017_data, word(m, uint16_t(lbl::tbl_B3AD + uint8_t(ram(m, ram_blk_id_hi) << 1))));
    uint8_t v = at_pointer(m, ram_0008_t017_data, ram(m, ram_blk_id_lo));
    ram(m, ram_blk_id_fr) = v & 0x0F;
    ram(m, ram_blk_timer_x00) = v >> 4;
    ram(m, ram_blk_timer_0xx) = 0;
}

// loc_B357_set_player_spawn_position: the part's start (tbl_B40B_spawn_positions:
// x and y in 16-pixel units, the camera's screen), facing the room's
// middle; Grant 4 lower.
void spawn_position(Machine& m) {
    set_pointer(m, ram_0008_t016_data, word(m, uint16_t(lbl::tbl_B40B_spawn_positions + uint8_t(ram(m, ram_blk_id_hi) << 1))));
    uint8_t y = uint8_t(ram(m, ram_blk_id_lo) << 1);
    set_pointer(m, ram_000A_t00C_data, uint16_t(at_pointer(m, ram_0008_t016_data, y) | at_pointer(m, ram_0008_t016_data, uint8_t(y + 1)) << 8));
    y = uint8_t(ram(m, ram_blk_id_fr) << 1);
    uint8_t place = at_pointer(m, ram_000A_t00C_data, y);
    ram(m, ram_plr_pos_X_lo) = place & 0xF0;
    ram(m, ram_plr_pos_Y_lo) = uint8_t(place << 4);
    ram(m, ram_cam_pos_hi) = at_pointer(m, ram_000A_t00C_data, uint8_t(y + 1));
    ram(m, ram_cam_pos_lo) = 0;
    ram(m, ram_plr_facing) = (ram(m, ram_plr_pos_X_lo) & 0x80) ? 0x01 : 0x00;
    if (ram(m, ram_plr_id) == con_player_Grant) ram(m, ram_plr_pos_Y_lo) = uint8_t(ram(m, ram_plr_pos_Y_lo) + 0x04);
}

}  // namespace

// sub_0x013358_prepare_blk_timer___player_spawn_position: the timer and start, the part kept.
void timer_and_spawn(Machine& m) {
    uint8_t part = ram(m, ram_blk_id_fr);
    room_part_and_timer(m);
    ram(m, ram_blk_id_fr) = part;
    spawn_position(m);
}

// sub_0x013364_prepare_timer___blk_id_fr___player_spawn_position
void part_timer_and_spawn(Machine& m) {
    room_part_and_timer(m);
    spawn_position(m);
}

namespace {

// --- Objects -----------------------------------------------------------------------------------

}  // namespace

// sub_0x0135C7_calculate_weapon_drop: object x becomes a random one of the stage's 4 drops (tbl_B5CC_weapons).
void weapon_drop(Machine& m) {
    uint8_t x = m.cpu.x;
    ram(m, ram_0009_t013_random_00_03) = ram(m, ram_random) & 0x03;
    uint8_t y = uint8_t(uint8_t(ram(m, ram_blk_id_hi) << 2) + ram(m, ram_0009_t013_random_00_03));
    obj(m, ram_obj_id, x) = m.read(uint16_t(lbl::tbl_B5CC_weapons + y));
}

// sub_0x01361C: compares object x's AI step with its script's last (tbl_B616): the flags.
void ai_step_compare(Machine& m) {
    uint8_t x = m.cpu.x;
    m.cpu.y = obj(m, ram_obj_ai_script, x);
    m.cpu.a = obj(m, ram_obj_ai_subscript, x);
    rc::cmp(m.cpu, m.cpu.a, m.read(uint16_t(lbl::tbl_B616 + m.cpu.y)));
}

// sub_0x01369E_kill_enemy: object x becomes the death (object $68) with its own script (tbl_B6A1).
void kill_enemy(Machine& m) {
    uint8_t x = m.cpu.x;
    m.cpu.y = sbc(m, obj(m, ram_obj_id, x), 0x40, true);
    obj(m, ram_obj_ai_script, x) = m.read(uint16_t(lbl::tbl_B6A1 + m.cpu.y));
    obj(m, ram_obj_id, x) = m.cpu.a = con_obj_id_68;
}

// sub_0x013721_add_points_for_killing: enemies ($48 on) give their points (tbl_B6D1, tbl_B6F1).
void points_for_kill(Machine& m) {
    uint8_t x = m.cpu.x;
    uint8_t id = obj(m, ram_obj_id, x);
    if (id < 0x48) return;
    m.cpu.y = sbc(m, id, 0x48, true);
    ram(m, ram_0000_t046_add + 2) = m.read(uint16_t(lbl::tbl_B6D1_score_hundreds + m.cpu.y));
    ram(m, ram_0000_t046_add + 1) = m.read(uint16_t(lbl::tbl_B6F1_score_tens + m.cpu.y));
    ram(m, ram_0000_t046_add + 3) = 0;
    far_call(m, 0x80, add_score);   // sub_E777
    m.cpu.x = ram(m, ram_006C_object_index);
}

// sub_0x01387D: object x's height class (tbl_B889: two to a byte).
uint8_t height_class(Machine& m, uint8_t x) {
    uint8_t id = obj(m, ram_obj_id, x);
    m.cpu.y = id >> 1;
    uint8_t v = m.read(uint16_t(lbl::tbl_B889 + m.cpu.y));
    if (id & 0x01) {
        m.cpu.a = rc::nz(m.cpu, v & 0x0F);
    } else {
        m.cpu.a = rc::nz(m.cpu, uint8_t(v >> 4));
    }
    return m.cpu.a;
}

// sub_0x0138FB: C set if any of objects 1-$0C is object $6C or has flag 02 (X its slot).
bool special_object(Machine& m) {
    for (uint8_t x = 1; x < 0x0D; x++) {
        uint8_t id = obj(m, ram_obj_id, x);
        if (id == 0) continue;
        if (id == 0x6C || (obj(m, ram_obj_flags, x) & con_obj_flag_02)) {
            m.cpu.c = true;
            return true;
        }
    }
    return false;
}

// sub_0x0139BC: the hit box of the weapon hitting object x: by the
// weapons in play (ram_00BA's bits, tbl_BA3E), its frame (ram_00BC,
// tbl_BA59) and an offset for some objects (ram_00BB, tbl_BA46/tbl_BA4D,
// mirrored facing right); or by the object's config (ram_00BA $FF,
// tbl_BA8E/BA92). $02/$03 the distances to compare; C clear if none.
bool hit_box(Machine& m) {
    uint8_t x = m.cpu.x;
    auto distances = [&] {   // loc_BA16
        ram(m, ram_0002_t041_compare_distance_X) = uint8_t(ram(m, ram_000A_t027) + ram(m, ram_0000_t111));
        ram(m, ram_0003_t01A_compare_distance_Y) = uint8_t(ram(m, ram_000B_t007) + ram(m, ram_0001_t04E));
        return true;
    };
    if (ram(m, ram_00BA) == 0xFF) {
        m.cpu.y = obj(m, ram_obj_config, x);
        ram(m, ram_000A_t027) = m.read(uint16_t(lbl::tbl_BA8E + m.cpu.y));
        ram(m, ram_000B_t007) = m.read(uint16_t(lbl::tbl_BA92 + m.cpu.y));
        ram(m, ram_000C_t009_pos_X_lo) = 0;
        ram(m, ram_000D_t005_pos_Y_lo) = 0;
        return distances();
    }
    ram(m, ram_0009_t014_obj_id) = obj(m, ram_obj_id, x);
    ram(m, ram_0008_t056) = ram(m, ram_00BA);
    uint8_t y = 0;
    for (;; y++) {
        bool bit = ram(m, ram_0008_t056) & 0x01;
        ram(m, ram_0008_t056) >>= 1;
        if (bit) {
            if (m.read(uint16_t(lbl::tbl_BA3E_obj_id + y)) == ram(m, ram_0009_t014_obj_id)) break;
        } else if (ram(m, ram_0008_t056) == 0) {
            return false;
        }
        if (y == 7) {
            m.cpu.c = false;
            return false;
        }
    }
    set_pointer(m, ram_0008_t015_data, word(m, uint16_t(lbl::tbl_BA59 + uint8_t(y << 1))));
    y = uint8_t(ram(m, ram_00BC_data_index) << 1);
    ram(m, ram_000A_t027) = at_pointer(m, ram_0008_t015_data, y);
    ram(m, ram_000B_t007) = at_pointer(m, ram_0008_t015_data, uint8_t(y + 1));
    ram(m, ram_000C_t009_pos_X_lo) = 0;
    ram(m, ram_000D_t005_pos_Y_lo) = 0;
    if (ram(m, ram_00BB_table_index) != 0) {
        y = uint8_t(ram(m, ram_00BB_table_index) - 1);
        if (m.read(uint16_t(lbl::tbl_BA46_obj_id + y)) == obj(m, ram_obj_id, x)) {
            y = uint8_t(y << 1);
            ram(m, ram_000C_t009_pos_X_lo) = m.read(uint16_t(lbl::tbl_BA4D_pos_XY_lo + y));
            if (obj(m, ram_obj_facing, x) == 0) ram(m, ram_000C_t009_pos_X_lo) ^= 0xFF;
            ram(m, ram_000D_t005_pos_Y_lo) = m.read(uint16_t(lbl::tbl_BA4D_pos_XY_lo + y + 1));
        }
    }
    return distances();
}

namespace {

// sub_BABB: object x becomes the death (object $68) with script `script`.
void death_object(Machine& m, uint8_t x, uint8_t script) {
    obj(m, ram_obj_ai_script, x) = script;
    obj(m, ram_obj_id, x) = 0x68;
    obj(m, ram_obj_anim_id, x) = 0;
    obj(m, ram_obj_type, x) = con_obj_type_00;
    obj(m, ram_obj_ai_subscript, x) = 0;
    obj(m, ram_obj_flags, x) = con_obj_flag_10 + con_obj_flag_20;
}

}  // namespace

// sub_0x013AA6: object x's death by script $65, after sub_0x03E6C5 (bank
// $92); (objects $04 would end with script $18).
void boss_death_object(Machine& m) {
    const uint8_t boss = m.cpu.x;
    obj(m, ram_obj_hp, boss) = 0;
    with_bank(m, 0x92, [boss](Machine& mm) { objects::boss::beaten_04(mm, boss); });   // sub_E6B5
    uint8_t x = m.cpu.x;
    death_object(m, x, 0x65);
    for (uint8_t i = 1; i < 0x0D; i++)
        if (obj(m, ram_obj_id, i) == 0x04) death_object(m, i, 0x18);
    m.cpu.x = x;
}

}  // namespace game
