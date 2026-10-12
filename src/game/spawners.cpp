// The enemy spawners (bank_94.asm, sub_0x0284FA_spawners_handler).
//
// Six spawner slots (ram_spawner_script, 0: empty) sit at points of the
// level (ram_spawner_pos_X_lo / _Y_lo; ram_07E0_spawner_cfg: a screen away)
// and put enemies into the object slots. Each spawner type has a list of
// steps (tbl_8527_enemy_spawners); ram_spawner_subscript's low nibble is the
// current one, and most wait (ram_spawner_delay), spawn, and wait again.
// The spawners keep their place in the world as the camera moves, and a
// spawner a screen away vertically is gone.
//
// Steps are looked up by their handler's address (types share them); all
// of them are here (the list's address is left in ram_0000, the
// handler's in ram_0002, as the original's dispatch does).
//
// Some steps index with the X the original happens to have (a found
// object slot as a spawner index, a failed search's end as a slot); those
// are kept, marked "sic" or "the original".
#include <algorithm>
#include <map>

#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/items.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/randomizer.h"
#include "game/small_banks.h"
#include "game/spawn_log.h"
#include "game/wide_gameplay.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects {

namespace {

using Step = void (*)(Machine& m, uint8_t x);

uint8_t& field(Machine& m, uint16_t base, uint8_t x) { return m.ram[base + x]; }
uint8_t spawner(Machine& m) { return m.ram[ram_006C_object_index]; }
// The bosses' spawner types (as leave_room has them).
bool boss_spawner(Machine& m, uint8_t x) {
    uint8_t type = field(m, ram_spawner_script, x);
    return (type >= 0x05 && type < 0x0B) || (type >= 0x1B && type < 0x27);
}

// A screen away; (widescreen gameplay) not when in the margins, but for
// the bosses' spawners: a boss made in the margins would be taken for one
// whose room the player left (boss_room_left), cleared, made again...
// and the camera would never reach its room.
bool away(Machine& m, uint8_t x) {
    if (field(m, ram_07E0_spawner_cfg, x) == 0) return false;
    int margin = wide::margin(m);
    return margin == 0 || boss_spawner(m, x) ||
           !wide::in_view(margin, wide::screen_x(field(m, ram_spawner_pos_X_lo, x), true));
}

// loc_85DE_prepare_next_spawner_subscript.
void next_step(Machine& m) { field(m, ram_spawner_subscript, spawner(m))++; }

// loc_8623: the spawner's delay.
void set_delay(Machine& m, uint8_t frames) { field(m, ram_spawner_delay, spawner(m)) = frames; }

// Counting down the delay: true when it runs out.
bool wait(Machine& m, uint8_t x) { return --field(m, ram_spawner_delay, x) == 0; }

// sub_8E28: the same, every other frame only in the first quest (and in
// the second, in the Tower of Terror for type $0C and in 0D-01).
bool wait_slowly(Machine& m, uint8_t x) {
    bool slow = true;
    if (m.ram[ram_quest] != 0) {
        uint8_t stage = m.ram[ram_blk_id_hi];
        if (stage == 0x04)
            slow = field(m, ram_spawner_script, x) == con_sp_en_0C;
        else
            slow = stage == 0x0D && m.ram[ram_blk_id_lo] == 0x01;
    }
    if (slow && (m.ram[ram_frm_cnt] & 0x01)) return false;
    return wait(m, x);
}

// sub_8DE7_prepare_spawning_object_data: at the spawner, the type's script
// and object (tbl_9282 / tbl_92DA) into $00-$03.
void prepare(Machine& m, uint8_t x) {
    m.ram[ram_0000_t0E6_spawning_pos_X_lo] = field(m, ram_spawner_pos_X_lo, x);
    m.ram[ram_0001_t047_spawning_pos_Y_lo] = field(m, ram_spawner_pos_Y_lo, x);
    uint8_t type = field(m, ram_spawner_script, x);
    m.ram[ram_0002_t038_spawning_ai_script] = m.read(uint16_t(lbl::tbl_9282_spawning_ai_script + type));
    m.ram[ram_0003_t016_spawning_obj_id] = m.read(uint16_t(lbl::tbl_92DA_spawning_obj_id + type));
}

// A free object slot, and the X the original's search leaves either way
// (some steps use it even when none was found).
struct Slot {
    bool found;
    uint8_t x;
};

Slot search(Machine& m, uint8_t first, uint8_t end) {
    for (uint8_t i = first; i < end; i++)
        if (field(m, ram_obj_id, i) == 0) return {true, i};
    return {false, end};
}

Slot slot_01_0C(Machine& m) { return search(m, 0x01, 0x0D); }   // sub_0x03FEC9

// sub_8D73 / sub_8D7B / sub_8D83 / sub_8D8B: a slot in 01-03, 04-06, 07-08
// or 01-0C, not while the spawner is a screen away.
Slot slot_unless_away(Machine& m, uint8_t x, uint8_t first, uint8_t end) {
    if (away(m, x)) return {false, x};
    return search(m, first, end);
}

// loc_8E64: a slot, unless `most` objects like the one to spawn ($03) are in
// first..end already (slots 01-08: then 01-0C; 0D-12: 0D-12).
Slot slot_limited(Machine& m, uint8_t most, uint8_t first, uint8_t end) {
    m.ram[ram_000D_t007_max_same_objects] = most;
    m.ram[ram_000E_t011_same_objects_counter] = 0;
    m.ram[ram_000C_t00D_init_object_index] = first;
    m.ram[ram_000B_t00C_max_object_index] = end;
    for (uint8_t i = first; i < end; i++)
        // (the enemy randomizer: what the spawner made, whatever it became)
        if (randomizer::spawned_id(m, i) == m.ram[ram_0003_t016_spawning_obj_id]) m.ram[ram_000E_t011_same_objects_counter]++;
    if (m.ram[ram_000E_t011_same_objects_counter] >= most) return {false, end};
    return end == con_max_obj_enemy_index + 1 ? search(m, 0x0D, 0x13) : slot_01_0C(m);
}

Slot slot_max_3(Machine& m) { return slot_limited(m, 0x03, 0x01, 0x09); }   // sub_8E54
Slot slot_max_2(Machine& m) { return slot_limited(m, 0x02, 0x01, 0x09); }   // sub_8E50

// (widescreen gameplay) set by side_x for the next spawn: at the margins'
// side, a screen over.
bool g_side_over = false;

// A screen side's X ($08 / $F8, tbl_85E4 / tbl_8882) into $00; (widescreen
// gameplay) the margins' side instead.
void side_x(Machine& m, uint16_t table, uint8_t k) {
    uint8_t x = m.read(uint16_t(table + k));
    g_side_over = false;
    if (int margin = wide::margin(m)) {   // within the room
        int camera = m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo];
        int end = (m.ram[ram_0071_blk_config_cam_pos_hi] + 1) * 256;
        int sx = x < 0x80 ? std::max(x - margin, x - camera) : std::min(x + margin, end - camera - (0x100 - x));
        x = uint8_t(sx);
        g_side_over = sx < 0 || sx > 0xFF;
    }
    m.ram[ram_0000_t0E6_spawning_pos_X_lo] = x;
}

// sub_8DFF_spawn_object: object i fresh from $00-$03.
void spawn(Machine& m, uint8_t i) {
    clear_object_state(m, i);
    field(m, ram_obj_anim_id, i) = 0;
    field(m, ram_obj_pos_X_lo, i) = m.ram[ram_0000_t0E6_spawning_pos_X_lo];
    field(m, ram_obj_pos_Y_lo, i) = m.ram[ram_0001_t047_spawning_pos_Y_lo];
    field(m, ram_obj_ai_script, i) = m.ram[ram_0002_t038_spawning_ai_script];
    field(m, ram_obj_id, i) = m.ram[ram_0003_t016_spawning_obj_id];
    randomizer::spawned(m, i, spawner(m));   // (the enemy randomizer)
    // (widescreen gameplay) spawned at its spawner in the margins: a screen
    // over, as the spawner (steps placing it elsewhere, such as at the
    // screen's sides, keep the screen).
    if (g_side_over) {
        field(m, ram_obj_flags, i) |= con_obj_flag_01;
        g_side_over = false;
    } else if (wide::margin(m) != 0 && field(m, ram_07E0_spawner_cfg, spawner(m)) != 0) {
        uint8_t d = uint8_t(m.ram[ram_0000_t0E6_spawning_pos_X_lo] - field(m, ram_spawner_pos_X_lo, spawner(m)));
        if (d < 0x40 || d >= 0xC0) field(m, ram_obj_flags, i) |= con_obj_flag_01;
    }
    spawn_log::spawned(m, i, spawner(m));
}

// sub_9332_set_hp_for_enemy: $20 for object $08, $40 below $40, else
// tbl_934F.
uint8_t set_hp(Machine& m, uint8_t i) {
    uint8_t id = field(m, ram_obj_id, i);
    uint8_t hp = id == 0x08 ? 0x20 : id < 0x40 ? 0x40 : m.read(uint16_t(lbl::tbl_934F + (id - 0x40)));
    field(m, ram_obj_hp, i) = hp;
    return hp;
}

// loc_0x03E7FC: the damage it does (bank $96's sub_9FC9).
void set_damage(Machine& m, uint8_t i) {
    m.cpu.x = i;
    far_call(m, 0x96, enemy_damage_by_stage);
}

// sub_8DDE_spawn_object___set_hp.
void spawn_enemy(Machine& m, uint8_t i) {
    spawn(m, i);
    set_hp(m, i);
    set_damage(m, i);
}

// sub_8BD5: the object remembers its spawner (con_obj_flag_04,
// ram_obj_0646) and the spawner its slot (high nibble of its step).
void link(Machine& m, uint8_t i) {
    field(m, ram_obj_flags, i) |= con_obj_flag_04;
    field(m, ram_obj_0646, i) = spawner(m);
    m.ram[ram_0006_t005] = uint8_t(i << 4);
    uint8_t& step = field(m, ram_spawner_subscript, spawner(m));
    step = uint8_t((step & 0x0F) | m.ram[ram_0006_t005]);
}

// loc_8BBE: spawned, linked, the next step.
void spawn_linked(Machine& m, uint8_t i) {
    spawn_enemy(m, i);
    link(m, i);
    next_step(m);
}

// sub_89B3 / sub_89B7 / sub_89E5: which screen side (tbl_85E4 / tbl_8882:
// 0 left, 1 right) to spawn on: away from a player near a side (within
// `near` of the left, $50 of the right); in the middle by height and
// ram_random (plus the bit the shifts leave in the carry), or with `timed`
// the left every 32 frames.
uint8_t side(Machine& m, bool timed, uint8_t near = 0x50) {
    m.ram[ram_000F_t017_flag] = timed ? 1 : 0;
    uint8_t px = m.ram[ram_plr_pos_X_lo];
    if (px < near) return 1;
    if (px >= 0xB0) return 0;
    if (timed) return (m.ram[ram_frm_cnt] & 0x1F) == 0 ? 0 : 1;
    uint8_t py = m.ram[ram_plr_pos_Y_lo];
    return uint8_t(((py >> 4) + m.ram[ram_random] + ((py >> 3) & 1)) & 0x01);
}

// sub_89F4: the side the player faces away from, near the sides the far
// one. (The carry it leaves: set from X $C0.)
uint8_t side_behind(Machine& m) {
    uint8_t px = m.ram[ram_plr_pos_X_lo];
    if (px < 0x40) return 1;
    if (px >= 0xC0) return 0;
    return m.ram[ram_plr_facing] ^ 1;
}

// sub_8A44: the far half's side ($00 from tbl_8882).
void far_half(Machine& m) {
    side_x(m, lbl::tbl_8882_pos_X_lo, (m.ram[ram_plr_pos_X_lo] >= 0x80 ? 0 : 1));
}

// --- Steps ------------------------------------------------------------------------------

void step_nothing(Machine&, uint8_t) {}   // the RTS steps

// 8C57: a screen away, back to step 0 (keeping the slot in the high nibble).
void step_reset_when_away(Machine& m, uint8_t x) {
    if (!away(m, x)) return;
    field(m, ram_spawner_subscript, x) &= 0xF0;
}

void step_restart_after_delay(Machine& m, uint8_t x) {   // 870E, 8A54, 8C4C
    if (wait(m, x)) field(m, ram_spawner_subscript, x) = 0;
}

// 01 (sub_85EB): one at a time (slots 1-3) at a screen side ($B0 high);
// over a block at X,$A4, at $90.
void spawn_at_side_low(Machine& m, uint8_t x) {
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x01, 0x04);
    if (s.found) {
        side_x(m, lbl::tbl_85E4_pos_X_lo, side(m, true));
        m.ram[ram_0001_t047_spawning_pos_Y_lo] = 0xB0;
        spawn_enemy(m, s.x);
        m.ram[ram_0008_t065] = field(m, ram_obj_pos_X_lo, s.x);
        field(m, ram_07E6_spawner_cfg, spawner(m)) = s.x;
        if (block_at_screen(m, m.ram[ram_0008_t065], 0xA4) != 0)
            field(m, ram_obj_pos_Y_lo, field(m, ram_07E6_spawner_cfg, spawner(m))) = 0x90;
    }
    set_delay(m, 0x81);
}
void step_85DB(Machine& m, uint8_t x) { spawn_at_side_low(m, x); next_step(m); }
void step_85E6(Machine& m, uint8_t x) { if (wait(m, x)) spawn_at_side_low(m, x); }

// 02: at the spawner, not animating, every $81 frames.
void spawn_still(Machine& m, uint8_t x) {   // bra_8630
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x01, 0x04);
    if (s.found) {
        spawn_enemy(m, s.x);
        field(m, ram_obj_flags, s.x) |= con_obj_flag_20;
    }
    set_delay(m, 0x81);
}
void step_862D(Machine& m, uint8_t x) { field(m, ram_spawner_subscript, x)++; spawn_still(m, x); }
void step_864B(Machine& m, uint8_t x) { if (wait(m, x)) spawn_still(m, x); }

// 3A (sub_8661): at a screen side (by height), every $47 frames.
void spawn_at_side(Machine& m, uint8_t x) {
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x01, 0x04);
    if (s.found) {
        side_x(m, lbl::tbl_85E4_pos_X_lo, side(m, false));
        spawn_enemy(m, s.x);
    }
    set_delay(m, 0x47);
}
void step_8656(Machine& m, uint8_t x) { spawn_at_side(m, x); next_step(m); }
void step_865C(Machine& m, uint8_t x) { if (wait(m, x)) spawn_at_side(m, x); }

// 4F (sub_868B): at a screen side (timed), object $66 / script $70 in the
// second quest, every $41 frames.
void spawn_at_side_4F(Machine& m, uint8_t x) {
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x01, 0x04);
    if (s.found) {
        side_x(m, lbl::tbl_85E4_pos_X_lo, side(m, true));
        if (m.ram[ram_quest] != 0) {
            m.ram[ram_0002_t038_spawning_ai_script] = con_ai_script_70;
            m.ram[ram_0003_t016_spawning_obj_id] = 0x66;
        }
        spawn_enemy(m, s.x);
    }
    set_delay(m, 0x41);
}
void step_8680(Machine& m, uint8_t x) { spawn_at_side_4F(m, x); next_step(m); }
void step_8686(Machine& m, uint8_t x) { if (wait(m, x)) spawn_at_side_4F(m, x); }

// loc_86E4 / loc_86E7: spawned; the spawner waits for it (ram_07E6).
void spawn_watched(Machine& m, uint8_t i) {
    spawn_enemy(m, i);
    next_step(m);
    field(m, ram_07E6_spawner_cfg, spawner(m)) = i;
}

// 12 / 3D / 3E: one at a screen side (by slot, frame and the player's X;
// at most 3 alike) that the spawner then waits for; 3D not in gameplay
// state $1B.
void step_86C9(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    prepare(m, x);
    Slot s = slot_max_3(m);
    if (!s.found) return;
    unsigned sum = s.x + m.ram[ram_frm_cnt];
    uint8_t k = uint8_t((sum + m.ram[ram_plr_pos_X_lo] + (sum >> 8)) & 0x01);
    side_x(m, lbl::tbl_85E4_pos_X_lo, k);
    spawn_watched(m, s.x);
}
void step_86C3(Machine& m, uint8_t x) {
    if (m.ram[ram_002A_script] == con_002A_1B) return;
    step_86C9(m, x);
}

// 86EF: when it is gone, again from step 0.
void step_86EF(Machine& m, uint8_t x) {
    if (field(m, ram_obj_id, field(m, ram_07E6_spawner_cfg, x)) != 0) return;
    field(m, ram_spawner_subscript, x) = 0;
}

// 86FD / 875C: when it is gone, on after a delay.
void watched_gone(Machine& m, uint8_t x, uint8_t delay) {
    if (field(m, ram_obj_id, field(m, ram_07E6_spawner_cfg, x)) != 0) return;
    field(m, ram_spawner_delay, x) = delay;   // loc_8707
    field(m, ram_spawner_subscript, x)++;
}
void step_86FD(Machine& m, uint8_t x) { watched_gone(m, x, 0x40); }
void step_875C(Machine& m, uint8_t x) { watched_gone(m, x, 0x81); }

// 51: with the water line (ram_00CA) below $80, one around the player
// (tbl_874A by facing and ram_random) at the water line.
void step_871F(Machine& m, uint8_t x) {
    if (m.ram[ram_00CA_spawning_pos_Y_lo] < 0x80) return;
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x01, 0x04);
    if (!s.found) return;
    uint8_t k = uint8_t((m.ram[ram_random] & 0x07) + m.read(uint16_t(lbl::tbl_875A_offset + m.ram[ram_plr_facing])));
    m.ram[ram_0000_t0E6_spawning_pos_X_lo] = uint8_t(m.read(uint16_t(lbl::tbl_874A_pos_X_lo + k)) + m.ram[ram_plr_pos_X_lo]);
    m.ram[ram_0001_t047_spawning_pos_Y_lo] = m.ram[ram_00CA_spawning_pos_Y_lo];
    spawn_watched(m, s.x);
}

// bra_8772: a random delay (tbl_8783 by frame and the X of the object in
// the slot numbered like the spawner, plus the carry).
void frog_delay(Machine& m, unsigned carry) {
    uint8_t x = spawner(m);
    uint8_t k = uint8_t((m.ram[ram_frm_cnt] + field(m, ram_obj_pos_X_lo, x) + carry) & 0x03);
    field(m, ram_spawner_delay, x) = m.read(uint16_t(lbl::tbl_8783_spawner_delay + k));
}

// 3C (swamp frogs): after a random delay one around the player (tbl_87B2
// by facing), slots 1-3, then waits for it.
void step_876F(Machine& m, uint8_t) {
    next_step(m);
    frog_delay(m, 0);
}
void step_8787(Machine& m, uint8_t x) {
    if (!wait(m, x)) return;
    prepare(m, x);
    Slot s = search(m, 0x01, 0x04);   // sub_8383
    if (!s.found) {
        frog_delay(m, 1);   // (the search's last compare leaves the carry set)
        return;
    }
    unsigned sum = s.x + m.ram[ram_frm_cnt];
    uint8_t k = uint8_t(((sum + m.ram[ram_plr_pos_X_lo] + (sum >> 8)) & 0x03) + m.read(uint16_t(lbl::tbl_87BA_offset + m.ram[ram_plr_facing])));
    m.ram[ram_0000_t0E6_spawning_pos_X_lo] = uint8_t(m.read(uint16_t(lbl::tbl_87B2_pos_X_lo + k)) + m.ram[ram_plr_pos_X_lo]);
    spawn_enemy(m, s.x);
    next_step(m);   // loc_86E7
    field(m, ram_07E6_spawner_cfg, spawner(m)) = s.x;
}

// 3B (sub_87CB): around the player (tbl_87FD by facing, slot, frame), every
// $47 frames ($30 in the second quest).
void spawn_around_player(Machine& m, uint8_t x) {
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x01, 0x04);
    if (s.found) {
        unsigned sum = s.x + m.ram[ram_frm_cnt];
        uint8_t k = uint8_t(((sum + m.ram[ram_plr_pos_X_lo] + (sum >> 8)) & 0x07) + m.read(uint16_t(lbl::tbl_880D_offset + m.ram[ram_plr_facing])));
        m.ram[ram_0000_t0E6_spawning_pos_X_lo] = uint8_t(m.read(uint16_t(lbl::tbl_87FD_pos_X_lo + k)) + m.ram[ram_plr_pos_X_lo]);
        spawn_enemy(m, s.x);
    }
    set_delay(m, m.ram[ram_quest] ? 0x30 : 0x47);
}
void step_87C0(Machine& m, uint8_t x) { spawn_around_player(m, x); next_step(m); }
void step_87C6(Machine& m, uint8_t x) { if (wait(m, x)) spawn_around_player(m, x); }

// sub_88B6: the delay by stage ($70 from stage $0A, else $A0).
void stage_delay(Machine& m) { set_delay(m, m.ram[ram_blk_id_hi] >= 0x0A ? 0x70 : 0xA0); }

// sub_88C4: script $6D in the second quest, then spawned.
void spawn_flier(Machine& m, uint8_t i) {
    if (m.ram[ram_quest] != 0) m.ram[ram_0002_t038_spawning_ai_script] = con_ai_script_6D;
    spawn_enemy(m, i);
}

// sub_883C: at a screen side near the player's height (scrolling
// vertically, above or below it by tbl_886A).
void spawn_flier_at_side(Machine& m, uint8_t i) {
    side_x(m, lbl::tbl_8882_pos_X_lo, side(m, false, 0x60));
    uint8_t dy = 0;
    uint8_t cam = m.ram[ram_006E_cam_speed];
    if (cam != 0 && (m.ram[ram_blk_scroll_type] & 0x80)) {
        m.ram[ram_000A_t031] = (cam & 0x80) ? 0x04 : 0x00;
        dy = m.read(uint16_t(lbl::tbl_886A + (m.ram[ram_frm_cnt] & 0x03) + m.ram[ram_000A_t031]));
    }
    m.ram[ram_0001_t047_spawning_pos_Y_lo] = uint8_t(dy + m.ram[ram_plr_pos_Y_lo]);
    spawn_flier(m, i);
}

// 4A: slots $0A-$0C.
void spawn_4A(Machine& m, uint8_t x) {   // bra_8816
    prepare(m, x);
    Slot s = search(m, 0x0A, 0x0D);   // sub_83AE
    if (s.found) spawn_flier_at_side(m, s.x);
    stage_delay(m);
}
void step_8813(Machine& m, uint8_t x) { field(m, ram_spawner_subscript, x)++; spawn_4A(m, x); }
void step_8824(Machine& m, uint8_t x) { if (wait(m, x)) spawn_4A(m, x); }

// 48: slots 1-3.
void spawn_48(Machine& m, uint8_t x) {   // bra_8831
    stage_delay(m);
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x01, 0x04);
    if (s.found) spawn_flier_at_side(m, s.x);
}
void step_882E(Machine& m, uint8_t x) { field(m, ram_spawner_subscript, x)++; spawn_48(m, x); }
void step_8872(Machine& m, uint8_t x) { if (wait(m, x)) spawn_48(m, x); }

// 03 (sub_8889): behind the player (in the Mountain Range low down: the
// far half), 4 below its height (plus the carry: set from X $80 / $C0).
void spawn_03(Machine& m, uint8_t x) {
    prepare(m, x);
    Slot s = slot_max_3(m);
    if (s.found) {
        unsigned carry;
        uint8_t px = m.ram[ram_plr_pos_X_lo];
        if (m.ram[ram_blk_id_hi] == 0x0A && m.ram[ram_plr_pos_Y_lo] >= 0xA0) {
            far_half(m);
            carry = px >= 0x80;
        } else {
            side_x(m, lbl::tbl_8882_pos_X_lo, side_behind(m));
            carry = px >= 0xC0;
        }
        m.ram[ram_0001_t047_spawning_pos_Y_lo] = uint8_t(m.ram[ram_plr_pos_Y_lo] + 4 + carry);
        spawn_flier(m, s.x);
    }
    stage_delay(m);
}
void step_887C(Machine& m, uint8_t x) { spawn_03(m, x); next_step(m); }
void step_8884(Machine& m, uint8_t x) { if (wait_slowly(m, x)) spawn_03(m, x); }

// sub_892D: not on the player's side of the screen (near a side).
bool on_players_side(Machine& m) {
    uint8_t px = m.ram[ram_plr_pos_X_lo];
    bool right = m.ram[ram_0000_t0DB] & 0x80;
    if (px >= 0xC0) return right;
    if (px < 0x40) return !right;
    return false;
}

// 46 (sub_88E4): slots 4-6 at 8 places in turn (tbl_891D / tbl_8925;
// the original keeps the turn in ram_07E6 of the found slot's number).
void spawn_46(Machine& m, uint8_t x) {
    prepare(m, x);
    Slot s = search(m, 0x04, 0x07);   // sub_83A0
    if (s.found) {
        uint8_t& turn = field(m, ram_07E6_spawner_cfg, s.x);
        if (turn >= 0x08) turn = 0;
        m.ram[ram_0001_t047_spawning_pos_Y_lo] = m.read(uint16_t(lbl::tbl_8925_pos_Y_lo + turn));
        m.ram[ram_0000_t0E6_spawning_pos_X_lo] = m.read(uint16_t(lbl::tbl_891D_pos_X_lo + turn));
        turn++;
        if (!on_players_side(m)) spawn_enemy(m, s.x);
    }
    set_delay(m, m.ram[ram_blk_id_hi] == 0x0D ? 0x80 : 0xFF);
}
void step_88D4(Machine& m, uint8_t x) {
    field(m, ram_07E6_spawner_cfg, x) = 0;
    spawn_46(m, x);
    next_step(m);
}
void step_88DF(Machine& m, uint8_t x) { if (wait(m, x)) spawn_46(m, x); }

// 2D (sub_8957): behind the player at its height, slots 4-6, every $80.
void spawn_2D(Machine& m, uint8_t x) {
    field(m, ram_spawner_delay, x) = 0x80;
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x04, 0x07);
    if (!s.found) return;
    m.ram[ram_0000_t0E6_spawning_pos_X_lo] = m.read(uint16_t(lbl::tbl_896E_pos_X_lo + m.ram[ram_plr_facing]));
    m.ram[ram_0001_t047_spawning_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];   // loc_89A9
    spawn_enemy(m, s.x);
}
void step_894C(Machine& m, uint8_t x) { spawn_2D(m, x); next_step(m); }
void step_8952(Machine& m, uint8_t x) { if (wait(m, x)) spawn_2D(m, x); }

// 0C / 2B / 47 (sub_897F): at a screen side at the player's height, every
// $C0: slots 0D-12 (at most 2 alike) in the Final Clock Tower's 0E-01-01,
// $0B-$0C in the Clock Tower, else 4-6.
void spawn_0C(Machine& m, uint8_t x) {
    field(m, ram_spawner_delay, x) = 0xC0;
    prepare(m, x);
    Slot s;
    if (m.ram[ram_blk_id_hi] == 0x0E && m.ram[ram_blk_id_lo] == 0x01 && m.ram[ram_blk_id_fr] == 0x01)   // sub_848D
        s = slot_limited(m, 0x02, 0x0D, con_max_obj_enemy_index + 1);
    else if (m.ram[ram_blk_id_hi] == 0x01)
        s = search(m, 0x0B, 0x0D);   // sub_8EC3
    else
        s = slot_unless_away(m, x, 0x04, 0x07);
    if (!s.found) return;
    side_x(m, lbl::tbl_8882_pos_X_lo, side(m, false));
    m.ram[ram_0001_t047_spawning_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];
    spawn_enemy(m, s.x);
}
void step_8974(Machine& m, uint8_t x) { spawn_0C(m, x); next_step(m); }
void step_897A(Machine& m, uint8_t x) { if (wait_slowly(m, x)) spawn_0C(m, x); }

// 04 / 52 (sub_8A22): the far half at the player's height ($18 higher when
// scrolling vertically), not when it is near the top; every $90.
void spawn_04(Machine& m, uint8_t x) {
    field(m, ram_spawner_delay, x) = 0x90;
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x04, 0x07);
    if (!s.found) return;
    far_half(m);
    uint8_t y = m.ram[ram_plr_pos_Y_lo];
    if (y < 0x20) return;
    if (m.ram[ram_blk_scroll_type] & 0x80) y = uint8_t(y - 0x18);
    m.ram[ram_0001_t047_spawning_pos_Y_lo] = y;
    spawn_enemy(m, s.x);
}
void step_8A17(Machine& m, uint8_t x) { spawn_04(m, x); next_step(m); }
void step_8A0D(Machine& m, uint8_t x) { if (wait(m, x)) spawn_04(m, x); }
void step_8A1D(Machine& m, uint8_t x) { if (wait_slowly(m, x)) spawn_04(m, x); }

// 1A / 50: the player within 32 across: two (at most 3 alike) at the
// spawner -$38 and +$38 (tbl_8AA2), then $28 frames.
void step_8A63(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    uint8_t px = field(m, ram_spawner_pos_X_lo, x), plr = m.ram[ram_plr_pos_X_lo];
    if (wide::margin(m) != 0) {   // (widescreen gameplay) from its screen x
        if (std::abs(wide::screen_x(px, field(m, ram_07E0_spawner_cfg, x) != 0) - plr) >= 0x20) return;
    } else if ((px >= plr ? uint8_t(px - plr) : uint8_t(plr - px)) >= 0x20) {
        return;   // sub_8E1A
    }
    field(m, ram_07E6_spawner_cfg, x) = 0x02;
    next_step(m);
    do {
        prepare(m, x);
        Slot s = slot_max_3(m);
        if (s.found) {
            spawn_enemy(m, s.x);
            m.ram[ram_0009_t026_save_X] = s.x;
            uint8_t k = field(m, ram_07E6_spawner_cfg, spawner(m));
            field(m, ram_obj_pos_X_lo, s.x) = uint8_t(m.read(uint16_t(lbl::tbl_8AA2 + k)) + field(m, ram_spawner_pos_X_lo, spawner(m)));
        }
        x = spawner(m);
    } while (--field(m, ram_07E6_spawner_cfg, x) != 0);
    field(m, ram_spawner_delay, x) = 0x28;
}

// 18 / 4B: once on screen; every $80 frames one (at most 3 alike), linked.
void step_8AB5(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    next_step(m);
}
void step_8AC2(Machine& m, uint8_t x) {
    prepare(m, x);
    uint8_t at = x;
    if (!away(m, x)) {
        Slot s = slot_max_3(m);
        if (s.found) {
            spawn_linked(m, s.x);
            at = spawner(m);
        } else {
            at = s.x;   // (the original's delay goes to that index, sic)
        }
    }
    field(m, ram_spawner_delay, at) = 0x80;
}
void step_8ABD(Machine& m, uint8_t x) { if (wait(m, x)) step_8AC2(m, x); }

// 44: one (slots 1-$0C), linked; 2: again.
void step_8ADE(Machine& m, uint8_t x) {
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x01, 0x0D);
    if (s.found) spawn_linked(m, s.x);
}
void step_8AE9_restart(Machine& m, uint8_t x) { field(m, ram_spawner_subscript, x) = 0; }

// 2C / 45 (and 0E / 41, 2A with the delay): linked, carrying the spawner's
// ram_07E6 (or delay) in its ram_obj_0634.
void spawn_with_0634(Machine& m, uint8_t i) {   // loc_8C8E
    spawn_enemy(m, i);
    link(m, i);
    field(m, ram_obj_0634, i) = m.ram[ram_0004_t024];
    next_step(m);
}
void step_8AF5(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    prepare(m, x);
    m.ram[ram_0004_t025] = field(m, ram_07E6_spawner_cfg, x);
    Slot s = slot_01_0C(m);
    if (s.found) spawn_with_0634(m, s.x);
}
void step_8C7C(Machine& m, uint8_t x) {
    prepare(m, x);
    m.ram[ram_0004_t024] = field(m, ram_spawner_delay, x);
    if (away(m, x)) return;
    Slot s = slot_max_3(m);
    if (s.found) spawn_with_0634(m, s.x);
}
void step_8CA2(Machine& m, uint8_t x) {
    prepare(m, x);
    m.ram[ram_0004_t024] = field(m, ram_spawner_delay, x);
    Slot s = slot_01_0C(m);
    if (s.found) spawn_with_0634(m, s.x);
}

// 11 / 49: slots $0A-$0C, linked.
void step_8B1C(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    prepare(m, x);
    Slot s = search(m, 0x0A, 0x0D);
    if (s.found) spawn_linked(m, s.x);
}

// loc_8BCD: none: wait at step 2.
void hold(Machine& m) { field(m, ram_spawner_subscript, spawner(m)) = 0x02; }

// sub_8E9C: one of its objects still about (ram_obj_0646 = this spawner).
bool own_object_about(Machine& m, uint8_t x) {
    uint8_t type = field(m, ram_spawner_script, x);
    m.ram[ram_000A_t039_spawning_obj_id] = m.read(uint16_t(lbl::tbl_92DA_spawning_obj_id + type));
    for (uint8_t i = 1; i < 0x0D; i++)
        if (field(m, ram_obj_id, i) == m.ram[ram_000A_t039_spawning_obj_id] && field(m, ram_obj_0646, i) == spawner(m)) return true;
    return false;
}

// 0F: one at a time (at most 2 alike), linked.
void step_8B32(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    if (own_object_about(m, x)) {
        hold(m);
        return;
    }
    prepare(m, x);
    Slot s = slot_max_2(m);
    if (!s.found) {
        hold(m);
        return;
    }
    spawn_linked(m, s.x);
}

// 0B / 40: linked (at most 3 alike); in the second quest enemy $63 becomes
// $67 (script $71, hp $10, damage $33) outside the Main Hall and 01-xx-01.
void step_8B67(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    prepare(m, x);
    Slot s = slot_max_3(m);
    if (!s.found) return;
    uint8_t stage = m.ram[ram_blk_id_hi];
    if (m.ram[ram_quest] == 0 || m.ram[ram_0003_t016_spawning_obj_id] != 0x63 || stage == 0x0C ||
        (stage == 0x01 && m.ram[ram_blk_id_fr] == 0x01)) {
        spawn_linked(m, s.x);
        return;
    }
    m.ram[ram_0002_t038_spawning_ai_script] = con_ai_script_71;
    m.ram[ram_0003_t016_spawning_obj_id] = 0x67;
    spawn(m, s.x);
    field(m, ram_obj_hp, s.x) = 0x10;
    field(m, ram_obj_0658_damage_type, s.x) = 0x30 + 0x03;
    link(m, s.x);
    next_step(m);
}

// The usual (13, 15-17, 19, 28, 32, 3F): linked, at most 3 alike; none:
// wait at step 2. 10 / 14 / 27: none: try again.
void step_8BB1(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    prepare(m, x);
    Slot s = slot_max_3(m);
    if (!s.found) {
        hold(m);
        return;
    }
    spawn_linked(m, s.x);
}
void step_8BFF(Machine& m, uint8_t x) {
    prepare(m, x);
    if (away(m, x)) return;
    Slot s = slot_max_3(m);
    if (s.found) spawn_linked(m, s.x);
}

// 29: one, waited for (ram_07E6), then $80 frames.
void step_8C15(Machine& m, uint8_t x) {
    prepare(m, x);
    if (away(m, x)) return;
    Slot s = slot_max_3(m);
    if (!s.found) return;
    spawn_enemy(m, s.x);
    field(m, ram_07E6_spawner_cfg, spawner(m)) = s.x;
    field(m, ram_spawner_subscript, spawner(m))++;
}
void step_8C35(Machine& m, uint8_t x) {
    if (field(m, ram_obj_id, field(m, ram_07E6_spawner_cfg, x)) != 0) return;
    field(m, ram_spawner_subscript, x)++;
    field(m, ram_spawner_delay, x) = 0x80;
}

// 2E: slots 7-8, linked.
void step_8C6B(Machine& m, uint8_t x) {
    prepare(m, x);
    Slot s = slot_unless_away(m, x, 0x07, 0x09);
    if (s.found) spawn_linked(m, s.x);
}

// 0D: slots 4-6; none: wait at step 2.
void step_8CB8(Machine& m, uint8_t x) {
    prepare(m, x);
    if (away(m, x)) return;
    Slot s = search(m, 0x04, 0x07);
    if (!s.found) {
        hold(m);
        return;
    }
    spawn_enemy(m, s.x);
    next_step(m);
}

// 43: a two-part enemy in slots 1 (script $2E) and 8 (script $2C, 16
// across by its facing, ram_07E6), both moving, not animating.
void step_8CD9(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    uint8_t facing = m.ram[ram_0017_t007_obj_facing] = field(m, ram_07E6_spawner_cfg, x);
    prepare(m, x);
    uint8_t id = m.ram[ram_0003_t016_spawning_obj_id];
    spawn(m, 1);
    field(m, ram_obj_ai_script, 1) = 0x2E;
    clear_object_speed(m, 1);
    field(m, ram_obj_flags, 1) = con_obj_flag_20 | con_obj_flag_40;
    field(m, ram_obj_facing, 1) = facing;
    set_hp(m, 1);
    set_damage(m, 1);
    clear_object_state(m, 8);
    field(m, ram_obj_anim_id, 8) = 0;
    field(m, ram_obj_pos_Y_lo, 8) = m.ram[ram_0001_t047_spawning_pos_Y_lo];
    unsigned px = m.ram[ram_0000_t0E6_spawning_pos_X_lo] + m.read(uint16_t(lbl::tbl_8D62_pos_X_lo + facing));
    field(m, ram_obj_pos_X_lo, 8) = uint8_t(px);
    uint8_t page = uint8_t(m.read(uint16_t(lbl::tbl_8D64 + facing)) + (px >> 8));
    field(m, ram_obj_flags, 8) = uint8_t((page | con_obj_flag_20 | con_obj_flag_40) & (con_obj_flag_01 | con_obj_flag_20 | con_obj_flag_40));
    field(m, ram_obj_id, 8) = id;
    field(m, ram_obj_ai_script, 8) = 0x2C;
    field(m, ram_obj_facing, 8) = facing;
    set_hp(m, 8);
    set_damage(m, 8);
    field(m, ram_obj_0646, 8) = spawner(m);
    field(m, ram_obj_0634, 8) = field(m, ram_07E6_spawner_cfg, spawner(m));
    next_step(m);
}

// 36 / 39 / 4D / 4E (damage 08) and 42 / 4C (0E): a hidden, still marker
// (sprite 8) in the first free slot, linked; the original doesn't check
// that there was one.
void spawn_marker(Machine& m, uint8_t x, uint8_t damage) {
    if (away(m, x)) return;
    prepare(m, x);
    Slot s = slot_01_0C(m);
    field(m, ram_obj_0658_damage_type, s.x) = damage;
    spawn(m, s.x);   // loc_8DA9
    field(m, ram_obj_anim_id, s.x) = 0x08;
    field(m, ram_obj_type, s.x) = con_obj_type_00;
    field(m, ram_obj_flags, s.x) |= con_obj_flag_08 | con_obj_flag_20 | con_obj_flag_not_visible;
    link(m, s.x);
    next_step(m);
}
void step_8D99(Machine& m, uint8_t x) { spawn_marker(m, x, 0x08); }
void step_8DCB(Machine& m, uint8_t x) { spawn_marker(m, x, 0x0E); }

// --- Bosses and level pieces ------------------------------------------------------------

// sub_8F45_check_for_Clock_Tower_01_03_xx.
bool in_clock_tower_01_03(Machine& m) { return m.ram[ram_blk_id_hi] == 0x01 && m.ram[ram_blk_id_lo] == 0x03; }

// sub_9274_clear_07EC_07F3: the boss parts' table.
void clear_boss_table(Machine& m) {
    for (uint16_t a = ram_07EC; a <= ram_07F3; a++) m.ram[a] = 0;
}

// sub_8F16 / sub_8F73: the boss's sprite banks and colors (6502; the
// second gets the X the first leaves).
void boss_graphics(Machine& m, uint8_t i) {
    m.cpu.x = i;
    own_boss_banks(m);
    own_boss_look(m);
}

// loc_8F0E: on; the boss's spawner (ram_spawner_scr_index).
void boss_next(Machine& m) {
    uint8_t x = spawner(m);
    field(m, ram_spawner_subscript, x)++;
    m.ram[ram_spawner_scr_index] = x;
}

// 05-07, 1B, 20-26: step 0 clears the field, step 1 the boss in slot 1
// (its hp in ram_hp_boss); not in the Clock Tower's 01-03.
void step_8ED7(Machine& m, uint8_t x) {
    if (in_clock_tower_01_03(m) || away(m, x)) return;
    clear_boss_table(m);
    clear_enemy_slots(m);
    boss_next(m);
}
void step_8EEB(Machine& m, uint8_t x) {
    if (in_clock_tower_01_03(m)) return;
    prepare(m, x);
    if (away(m, x)) return;
    m.ram[ram_07F3] = 0x80;
    spawn(m, 1);
    m.ram[ram_hp_boss] = set_hp(m, 1);
    boss_graphics(m, 1);
    boss_next(m);
}

// 1C-1F step 0: the field cleared (the original clears slots 1-$0C twelve
// times over).
void step_9002(Machine& m, uint8_t x) {
    if (away(m, x)) return;
    clear_boss_table(m);
    for (m.ram[ram_0000_t0DC_loop_counter] = 0x0C; m.ram[ram_0000_t0DC_loop_counter] != 0; m.ram[ram_0000_t0DC_loop_counter]--)
        clear_enemy_slots(m);
    boss_next(m);
}

// 1D: a chain of parts (object $2D, script $80 after the first), 12, or
// ram_00BE (at least 1) outside block 2, sharing the boss's hp
// (ram_copy_hp_boss); slots in pairs in ram_07EC-.
void step_901C(Machine& m, uint8_t x) {
    prepare(m, x);
    m.ram[ram_0016_t014_boss_hp] = m.ram[ram_copy_hp_boss];
    bool block_2 = m.ram[ram_blk_id_lo] == 0x02;
    m.ram[ram_0015_t006_loop_counter] = block_2 ? 0x0C : (m.ram[ram_00BE_loop_counter] ? m.ram[ram_00BE_loop_counter] : 0x01);
    m.ram[ram_07F3] = 0x80;
    m.ram[ram_0017_t008] = 0;
    uint8_t i = 1;
    do {
        spawn(m, i);
        m.ram[ram_hp_boss] = set_hp(m, i);
        m.ram[ram_0003_t016_spawning_obj_id] = 0x2D;
        m.ram[ram_0002_t038_spawning_ai_script] = 0x80;
        if (!block_2) {
            field(m, ram_obj_hp, i) = m.ram[ram_0016_t014_boss_hp];
            m.ram[ram_hp_boss] = m.ram[ram_0016_t014_boss_hp];
        }
        m.ram[ram_0010_t026] = i;
        uint8_t n = m.ram[ram_0017_t008];
        field(m, ram_obj_config, i) = n;
        uint8_t& pair = m.ram[ram_07EC + (n >> 1)];
        pair = (n & 0x01) ? uint8_t(pair | i) : uint8_t(i << 4);
        if (n == 0) {
            m.cpu.x = i;
            own_boss_banks(m);
            i = m.cpu.x;
        }
        m.ram[ram_0017_t008]++;
        i++;
    } while (m.ram[ram_0017_t008] != m.ram[ram_0015_t006_loop_counter]);
    field(m, ram_061D_obj, 1) = m.ram[ram_0015_t006_loop_counter];
    m.cpu.x = 1;
    own_boss_look(m);
    field(m, ram_spawner_subscript, spawner(m))++;
}

// 1F: two parts (hp $40 each), each knowing the other's number.
void step_90A6(Machine& m, uint8_t x) {
    prepare(m, x);
    if (away(m, x)) return;
    m.ram[ram_07F3] = 0x80;
    uint8_t i = 1;
    for (m.ram[ram_0016_t015_loop_counter] = 0x02; m.ram[ram_0016_t015_loop_counter] != 0; m.ram[ram_0016_t015_loop_counter]--, i++) {
        spawn(m, i);
        set_hp(m, i);
        m.ram[ram_hp_boss] = 0x40;
        field(m, ram_obj_0646, i) = uint8_t(m.ram[ram_0016_t015_loop_counter] - 1);
    }
    boss_graphics(m, uint8_t(i - 1));
    field(m, ram_spawner_subscript, spawner(m))++;
}

// 1E: four parts spread across (tbl_9142), the ones a screen over hidden,
// the others moving.
void step_90E3(Machine& m, uint8_t x) {
    prepare(m, x);
    if (away(m, x)) return;
    m.ram[ram_07F3] = 0x80;
    uint8_t i = 1;
    for (m.ram[ram_0016_t016_loop_counter] = 0; m.ram[ram_0016_t016_loop_counter] != 0x04; m.ram[ram_0016_t016_loop_counter]++, i++) {
        spawn(m, i);
        m.ram[ram_hp_boss] = set_hp(m, i);
        uint8_t k = m.ram[ram_0016_t016_loop_counter];
        field(m, ram_obj_config, i) = k;
        uint8_t dx = m.read(uint16_t(lbl::tbl_9142_pos_X_lo + k));
        m.ram[ram_0017_t01C] = (dx & 0x80) ? 0xFF : 0x00;
        unsigned px = field(m, ram_obj_pos_X_lo, i) + dx;
        field(m, ram_obj_pos_X_lo, i) = uint8_t(px);
        uint8_t page = uint8_t((m.ram[ram_0017_t01C] + (px >> 8)) & 0x01);
        field(m, ram_obj_flags, i) = page ? uint8_t(page | con_obj_flag_08 | con_obj_flag_not_visible) : con_obj_flag_40;
    }
    boss_graphics(m, uint8_t(i - 1));
    field(m, ram_spawner_subscript, spawner(m))++;
}

// 1C: six parts (script $80, hp $40) across (tbl_91A3), the first with
// config 0, the others 2 (and a delay of config * 8).
void step_9150(Machine& m, uint8_t x) {
    prepare(m, x);
    if (away(m, x)) return;
    m.ram[ram_07F3] = 0x80;
    uint8_t i = 1;
    for (m.ram[ram_0016_t017_loop_counter] = 0; m.ram[ram_0016_t017_loop_counter] != 0x06; m.ram[ram_0016_t017_loop_counter]++, i++) {
        spawn(m, i);
        set_hp(m, i);
        m.ram[ram_hp_boss] = 0x40;
        uint8_t k = m.ram[ram_0016_t017_loop_counter];
        uint8_t config = k ? 0x02 : 0x00;
        field(m, ram_obj_config, i) = config;
        field(m, ram_05D8_t001_delay, i) = uint8_t(config << 3);
        field(m, ram_obj_ai_script, i) = 0x80;
        field(m, ram_obj_pos_X_lo, i) = uint8_t(m.read(uint16_t(lbl::tbl_91A3_pos_X_lo + k)) + field(m, ram_obj_pos_X_lo, i));
    }
    boss_graphics(m, uint8_t(i - 1));
    field(m, ram_spawner_subscript, spawner(m))++;
}

// sub_8D66_find_empty_object_slot: only with the camera at a screen's
// start.
bool camera_at_screen_start(Machine& m, uint8_t x) { return m.ram[ram_cam_pos_lo] == 0 && !away(m, x); }

// bra_91E5: piece $10 at tbl_9217 / tbl_921A, still, hidden.
void place_piece(Machine& m, uint8_t i) {
    uint8_t k = m.ram[ram_0010_t027];
    field(m, ram_obj_pos_X_lo, i) = m.read(uint16_t(lbl::tbl_9217_pos_X_lo + k));
    field(m, ram_obj_pos_Y_lo, i) = m.read(uint16_t(lbl::tbl_921A_pos_Y_lo + k));
    field(m, ram_obj_spd_X_lo, i) = 0;
    field(m, ram_obj_spd_X_fr, i) = 0;
    field(m, ram_obj_spd_Y_lo, i) = 0;
    field(m, ram_obj_spd_Y_fr, i) = 0;
    field(m, ram_obj_ai_subscript, i) = 0;
    field(m, ram_obj_flags, i) = con_obj_flag_08 | con_obj_flag_40 | con_obj_flag_not_visible;
}

// 09: object $13 (no script), piece 0.
void step_91B3(Machine& m, uint8_t x) {
    if (!camera_at_screen_start(m, x)) return;
    m.ram[ram_0010_t027] = 0;
    Slot s = slot_01_0C(m);
    if (!s.found) return;
    field(m, ram_obj_id, s.x) = 0x13;
    field(m, ram_obj_ai_script, s.x) = 0;
    place_piece(m, s.x);
    field(m, ram_spawner_subscript, spawner(m))++;
}

// 08: objects $78 (script $60), pieces 2 and 1.
void step_91CD(Machine& m, uint8_t x) {
    if (!camera_at_screen_start(m, x)) return;
    m.ram[ram_0010_t027] = 0x02;
    do {
        Slot s = slot_01_0C(m);
        if (!s.found) return;
        field(m, ram_obj_id, s.x) = 0x78;
        field(m, ram_obj_ai_script, s.x) = 0x60;
        place_piece(m, s.x);
    } while (--m.ram[ram_0010_t027] != 0);
    field(m, ram_spawner_subscript, spawner(m))++;
}

// 0A: objects $12 (no script), pieces 2, 1, 0 (tbl_926A / tbl_926F),
// hidden, each with $80 + its number.
void step_9221(Machine& m, uint8_t x) {
    if (!camera_at_screen_start(m, x)) return;
    m.ram[ram_0010_t028] = 0x02;
    do {
        Slot s = slot_01_0C(m);
        if (!s.found) return;
        uint8_t i = s.x, k = m.ram[ram_0010_t028];
        field(m, ram_obj_id, i) = 0x12;
        field(m, ram_obj_ai_script, i) = 0;
        field(m, ram_obj_0646, i) = uint8_t(k | 0x80);
        field(m, ram_obj_pos_X_lo, i) = m.read(uint16_t(lbl::tbl_926A_pos_X_lo + k));
        field(m, ram_obj_pos_Y_lo, i) = m.read(uint16_t(lbl::tbl_926F_pos_Y_lo + k));
        field(m, ram_obj_flags, i) = con_obj_flag_08 | con_obj_flag_not_visible;
        field(m, ram_obj_spd_X_lo, i) = 0;
        field(m, ram_obj_spd_X_fr, i) = 0;
        field(m, ram_obj_spd_Y_lo, i) = 0;
        field(m, ram_obj_spd_Y_fr, i) = 0;
    } while (!(--m.ram[ram_0010_t028] & 0x80));
    field(m, ram_spawner_subscript, spawner(m))++;
}

const std::map<uint16_t, Step>& steps() {
    static const std::map<uint16_t, Step> table = {
        {0x85D2, step_nothing},
        {0x85DB, step_85DB}, {0x85E6, step_85E6},
        {0x862D, step_862D}, {0x864B, step_864B},
        {0x8656, step_8656}, {0x865C, step_865C},
        {0x8680, step_8680}, {0x8686, step_8686},
        {0x86C3, step_86C3}, {0x86C9, step_86C9}, {0x86EF, step_86EF}, {0x86FD, step_86FD},
        {0x870E, step_restart_after_delay},
        {0x871F, step_871F}, {0x875C, step_875C},
        {0x876F, step_876F}, {0x8787, step_8787},
        {0x87C0, step_87C0}, {0x87C6, step_87C6},
        {0x8813, step_8813}, {0x8824, step_8824},
        {0x882E, step_882E}, {0x8872, step_8872},
        {0x887C, step_887C}, {0x8884, step_8884},
        {0x88D4, step_88D4}, {0x88DF, step_88DF},
        {0x894C, step_894C}, {0x8952, step_8952},
        {0x8974, step_8974}, {0x897A, step_897A},
        {0x8A17, step_8A17}, {0x8A0D, step_8A0D}, {0x8A1D, step_8A1D},
        {0x8A54, step_restart_after_delay}, {0x8A63, step_8A63},
        {0x8AB5, step_8AB5}, {0x8ABD, step_8ABD}, {0x8AC2, step_8AC2}, {0x8AD7, step_nothing},
        {0x8ADE, step_8ADE}, {0x8AE9, step_8AE9_restart}, {0x8AEE, step_nothing},
        {0x8AF5, step_8AF5}, {0x8B15, step_nothing},
        {0x8B1C, step_8B1C}, {0x8B32, step_8B32}, {0x8B53, step_8B1C}, {0x8B67, step_8B67},
        {0x8BB1, step_8BB1}, {0x8BF8, step_nothing}, {0x8BFF, step_8BFF},
        {0x8C15, step_8C15}, {0x8C35, step_8C35}, {0x8C4C, step_restart_after_delay},
        {0x8C57, step_reset_when_away},
        {0x8C6B, step_8C6B}, {0x8C7C, step_8C7C}, {0x8CA2, step_8CA2}, {0x8CB8, step_8CB8},
        {0x8CD9, step_8CD9}, {0x8D61, step_nothing},
        {0x8D99, step_8D99}, {0x8DC4, step_nothing}, {0x8DCB, step_8DCB},
        {0x8ED7, step_8ED7}, {0x8EEB, step_8EEB}, {0x8F15, step_nothing},
        {0x9002, step_9002}, {0x901C, step_901C}, {0x909F, step_nothing},
        {0x90A6, step_90A6}, {0x90DC, step_nothing}, {0x90E3, step_90E3}, {0x9141, step_nothing},
        {0x9150, step_9150}, {0x91A2, step_nothing},
        {0x91B3, step_91B3}, {0x91CD, step_91CD}, {0x9221, step_9221},
    };
    return table;
}

// sub_83CD: the spawner moves with the camera like the objects do (a
// screen over by the borrow); vertically, a screen away it is gone.
void scroll_spawner(Machine& m, uint8_t x) {
    uint8_t cam = m.ram[ram_006E_cam_speed];
    m.ram[ram_0000_t0DA] = (cam & 0x80) ? 0xFF : 0x00;
    uint8_t& away = m.ram[ram_07E0_spawner_cfg + x];
    if (!(m.ram[ram_blk_scroll_type] & 0x80)) {
        uint8_t& px = m.ram[ram_spawner_pos_X_lo + x];
        unsigned borrow = px < cam;
        px = uint8_t(px - cam);
        away = uint8_t((away - m.ram[ram_0000_t0DA] - borrow) & 0x01);
        return;
    }
    uint8_t& py = m.ram[ram_spawner_pos_Y_lo + x];
    unsigned sum = py + cam;
    py = uint8_t(sum);
    away = uint8_t((away + m.ram[ram_0000_t0DA] + (sum >> 8)) & 0x01);
    if (away) m.ram[ram_spawner_script + x] = con_sp_en_00;
}

// sub_8505_spawner_handler: spawner x's current step.
void run_spawner(Machine& m, uint8_t x) {
    uint16_t entry = uint16_t(lbl::tbl_8527_enemy_spawners + uint8_t(m.ram[ram_spawner_script + x] * 2));
    uint16_t list = uint16_t(m.read(entry) | m.read(uint16_t(entry + 1)) << 8);
    m.ram[ram_0000_t005_data] = uint8_t(list);
    m.ram[ram_0000_t005_data + 1] = uint8_t(list >> 8);
    uint8_t k = uint8_t((m.ram[ram_spawner_subscript + x] & 0x0F) * 2);
    uint16_t handler = uint16_t(m.read(uint16_t(list + k)) | m.read(uint16_t(list + uint8_t(k + 1))) << 8);
    m.ram[ram_0002_t00D_jmp] = uint8_t(handler);
    m.ram[ram_0002_t00D_jmp + 1] = uint8_t(handler >> 8);
    auto it = steps().find(handler);
    if (it != steps().end()) {
        g_side_over = false;
        it->second(m, x);
        return;
    }
    no_handler("spawner step", handler);
}

}  // namespace

// sub_0x0284FA_spawners_handler: every spawner's step (not while
// ram_00B2_counter runs), then its scrolling.
void run_spawners(Machine& m) {
    for (uint8_t x = 0; x < 6; x++) {
        if (m.ram[ram_spawner_script + x] == con_sp_en_00) continue;
        m.ram[ram_006C_object_index] = x;
        if (m.ram[ram_00B2_counter] == 0) {
            run_spawner(m, x);
            x = m.ram[ram_006C_object_index];
        }
        scroll_spawner(m, x);
    }
}

}  // namespace game::objects
