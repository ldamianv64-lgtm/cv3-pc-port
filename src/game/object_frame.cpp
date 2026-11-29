// The objects' frame (bank_FF.asm, sub_FDE3): every object in slots 1-18
// (enemies, items, effects), then the spawners.
//
// For each object: moving with the camera, contact with the player and the
// player's weapons (combat.cpp), then what it does: enemies $01-$3F run
// their own code in bank $92, $40-$78 and $90 up an AI script (bank $96's
// interpreter), $79-$8F are run later by their own loop (sub_0x00801C);
// objects with con_obj_flag_02 by bank $82. Then moving (con_obj_flag_40),
// animating (unless con_obj_flag_20), and the checks for leaving the
// screen (bank $88's sub_0x013740 / sub_0x013867). The stopwatch freezes
// enemies $40-$67.
//
// The original keeps the slot in X, reloading it from ram_006C only at
// some points, so the C++ does the same with m.cpu.x.
#include <algorithm>
#include <cstring>

#include "game/coop.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/randomizer.h"
#include "game/rewrite.h"
#include "game/spawn_log.h"
#include "game/wide_gameplay.h"
#include "names/val.h"

namespace game::objects {

namespace {

// sub_0x007C9D (bank $82): an object frozen by the stopwatch / holy water
// (con_obj_flag_02): stun_timer's top bits the phase: 00 set (loc_0x03FF9A:
// grey, 80 frames), 40 counting down, 80 thawing (flashing every 4 frames;
// the bats 57 / 5B their own palette).
void frozen(Machine& m, uint8_t x) {
    uint8_t phase = m.ram[ram_obj_stun_timer + x] >> 6;
    uint8_t& timer = m.ram[ram_05D8_obj + x];
    uint8_t& look = m.ram[ram_obj_spr_A + x];
    uint8_t& stun = m.ram[ram_obj_stun_timer + x];
    if (phase == 0) {
        timer = 0x80;
        look = 0x04;
        stun = uint8_t((stun & 0x3F) | 0x40);
        return;
    }
    if (phase == 1) {
        if (--timer != 0) return;
        timer = 0x08;
        stun = uint8_t((stun & 0xBF) | 0x80);
        return;
    }
    if (m.ram[ram_frm_cnt] & 0x03) return;
    uint8_t id = m.ram[ram_obj_id + x];
    if (id == 0x57 || id == 0x5B) {
        look = (look & 0x04) ? 0x03 : 0x04;
        if (timer != 0 && --timer != 0) return;
        look = 0x03;
    } else {
        look ^= 0x04;
        if (timer != 0 && --timer != 0) return;
        look &= 0xFB;
    }
    m.ram[ram_obj_flags + x] &= uint8_t(~con_obj_flag_02);   // thawed
}

// sub_FF0C: enemies $48-$67 hit by a weapon are stunned for a few frames
// (the low 6 bits of ram_obj_stun_timer). True while stunned.
bool stunned(Machine& m, uint8_t x) {
    uint8_t id = m.ram[ram_obj_id + x];
    if (id < 0x48 || id >= 0x68) return false;
    uint8_t& stun = m.ram[ram_obj_stun_timer + x];
    if ((stun & 0x3F) == 0) return false;
    stun = uint8_t((stun & 0xC0) | ((stun & 0x3F) - 1));
    return true;
}

// sub_0x013916 (bank $88): objects keep their place in the world as the
// camera moves (ram_006E_cam_speed): across, a screen over by the borrow;
// in vertical levels down, objects wrapping off (or above Y $30 when
// scrolling the other way) go, except $78-$8F. Object $4B keeps a 16-bit
// height (ram_061D:config) with the camera.
void scroll_with_camera(Machine& m, uint8_t x) {
    uint8_t& flags = m.ram[ram_obj_flags + x];
    uint8_t cam = m.ram[ram_006E_cam_speed];
    m.ram[ram_0001_t05B_some_obj_flags] = flags & uint8_t(~con_obj_flag_01);
    m.ram[ram_0000_t118] = (cam & 0x80) ? 0xFF : 0x00;
    uint8_t scroll = m.ram[ram_blk_scroll_type];
    if (!(scroll & 0x80)) {
        uint8_t& px = m.ram[ram_obj_pos_X_lo + x];
        unsigned borrow = px < cam;
        px = uint8_t(px - cam);
        flags = uint8_t((((flags & con_obj_flag_01) - m.ram[ram_0000_t118] - borrow) & 0x01) | m.ram[ram_0001_t05B_some_obj_flags]);
        return;
    }
    uint8_t& py = m.ram[ram_obj_pos_Y_lo + x];
    unsigned sum = py + cam;
    py = uint8_t(sum);
    flags = uint8_t((((flags & con_obj_flag_01) + m.ram[ram_0000_t118] + (sum >> 8)) & 0x01) | m.ram[ram_0001_t05B_some_obj_flags]);
    bool gone = (scroll & 0x01) ? py < 0x30 : (flags & con_obj_flag_01) != 0;
    if (gone) {   // bra_B951
        uint8_t id = m.ram[ram_obj_id + x];
        if (id >= 0x78 && id < 0x90) return;
        m.ram[ram_obj_id + x] = 0;
        m.ram[ram_obj_anim_id + x] = 0;
        return;
    }
    if (cam == 0 || m.ram[ram_obj_id + x] != 0x4B) return;   // bra_B983
    m.ram[ram_0004_t00F] = (scroll & 0x01) ? 0xFF : 0x00;
    sum = m.ram[ram_obj_config + x] + cam;
    m.ram[ram_obj_config + x] = uint8_t(sum);
    m.ram[ram_061D_obj + x] = uint8_t(m.ram[ram_061D_obj + x] + m.ram[ram_0004_t00F] + (sum >> 8));
}

// sub_B79B: an object cleared out.
void clear_out(Machine& m, uint8_t x) {
    m.ram[ram_obj_0658_damage_type + x] = 0;
    m.ram[ram_obj_flags + x] = con_obj_flag_00;
    m.ram[ram_obj_ai_subscript + x] = 0;
    m.ram[ram_obj_anim_id + x] = 0;
    m.ram[ram_obj_id + x] = 0;
}

// loc_B76C: an object gone; $5D takes its partner along if that is off
// the screen too.
void remove(Machine& m, uint8_t x) {
    if (m.ram[ram_obj_id + x] == 0x5D) {
        uint8_t partner = m.ram[ram_061D_obj + x];
        if (m.ram[ram_obj_flags + partner] & (con_obj_flag_not_visible | con_obj_flag_01)) clear_out(m, partner);
        clear_out(m, m.ram[ram_006C_object_index]);
        return;
    }
    m.ram[ram_obj_id + x] = 0;
    m.ram[ram_obj_flags + x] = con_obj_flag_00;
    m.ram[ram_obj_anim_id + x] = 0;
    m.ram[ram_obj_ai_script + x] = 0;
}

// sub_B7AD: whether enemy x ($40-$76) a screen away goes (tbl_B806: 0
// always, 2 by position; 1 also stops moving near the screen's sides
// unless frozen): beyond X $31-$CF ($41-$BF for $59).
bool goes_off_screen(Machine& m, uint8_t x) {
    uint8_t id = m.ram[ram_obj_id + x];
    if (id < 0x40 || id >= 0x77) return false;
    uint8_t rule = m.read(uint16_t(lbl::tbl_B806 + (id - 0x40)));
    if (rule == 0) return true;
    uint8_t px = m.ram[ram_obj_pos_X_lo + x];
    if (int margin = wide::margin(m)) {
        // (widescreen gameplay) as far past the margins as the original
        // allows past the screen, within X's reach (game/wide_gameplay.h).
        int sx = wide::object_x(m, x);
        int past = sx < 0 ? -margin - sx : sx - (Ppu::kWidth + margin) + 1;
        uint8_t& flags = m.ram[ram_obj_flags + x];
        if (rule != 2) {
            if (past > 0x20)
                flags &= uint8_t(~con_obj_flag_40);
            else if (!(flags & con_obj_flag_02))
                flags |= con_obj_flag_40;
        }
        return past > std::min(id == 0x59 ? 0x40 : 0x31, 0x78 - margin);
    }
    uint8_t& flags = m.ram[ram_obj_flags + x];
    if (rule != 2) {
        if (px >= 0x20 && px < 0xE0)
            flags &= uint8_t(~con_obj_flag_40);
        else if (!(flags & con_obj_flag_02))
            flags |= con_obj_flag_40;
    }
    if (id == 0x59) return px < 0xC0 && px >= 0x41;
    return px < 0xD0 && px >= 0x31;
}

// sub_0x013740: objects a screen away or hidden (con_obj_flag_08) are not
// drawn (con_obj_flag_not_visible); a screen away, items ($90 up) and
// enemies by sub_B7AD go, their spawner (con_obj_flag_04: ram_obj_0646)
// ready to spawn again (step 3 for spawners $18 and $4B, else 2). Slots
// $0D up stay, except in the Final Clock Tower's 0E-01-01.
void check_off_screen(Machine& m, uint8_t x) {
    uint8_t& flags = m.ram[ram_obj_flags + x];
    if (!(flags & (con_obj_flag_01 | con_obj_flag_08))) {
        flags &= uint8_t(~con_obj_flag_not_visible);
        return;
    }
    // (widescreen gameplay) enemies and items in the margins are on the
    // screen (bosses and the level's platforms show and hide themselves).
    uint8_t id = m.ram[ram_obj_id + x];
    if (!(flags & con_obj_flag_08) && (id >= 0x90 || (id >= 0x40 && id < 0x79)) && wide::object_in_margin(m, x)) {
        flags &= uint8_t(~con_obj_flag_not_visible);
        return;
    }
    flags |= con_obj_flag_not_visible;
    bool clock_tower = m.ram[ram_blk_id_hi] == 0x0E && m.ram[ram_blk_id_lo] == 0x01 && m.ram[ram_blk_id_fr] == 0x01;   // sub_B8DA
    if (!clock_tower && x >= 0x0D) return;
    if (!(flags & con_obj_flag_01)) return;
    if (m.ram[ram_obj_id + x] < 0x90) {
        if (!goes_off_screen(m, x)) return;
        if (flags & con_obj_flag_04) {   // sub_B83E
            uint8_t spawner = m.ram[ram_obj_0646 + x];
            uint8_t script = m.ram[ram_spawner_script + spawner];
            m.ram[ram_spawner_subscript + spawner] = (script == con_sp_en_18 || script == con_sp_en_4B) ? 0x03 : 0x02;
        }
    }
    remove(m, x);
}

// sub_0x013867: enemies ($40-$75) fallen below Y $F8 go.
void check_fell_off(Machine& m, uint8_t x) {
    uint8_t id = m.ram[ram_obj_id + x];
    if (id < 0x40 || id >= 0x76) return;
    if (m.ram[ram_obj_pos_Y_lo + x] < 0xF8) return;
    remove(m, x);
}

void run_object(Machine& m) {
    uint8_t x = m.cpu.x;
    m.ram[ram_006C_object_index] = x;
    prg_bankswitch(m, 0x96);
    if (m.ram[ram_0078_flag] == 0) scroll_with_camera(m, x);
    contact_and_hits(m, x);
    x = m.ram[ram_006C_object_index];
    m.cpu.x = x;
    uint8_t id = m.ram[ram_obj_id + x];
    if (id == 0) return;   // destroyed
    if (m.tweaks.coop) {   // (couch co-op) the same against player 2
        coop::contact(m, x);
        x = m.ram[ram_006C_object_index];
        m.cpu.x = x;
        id = m.ram[ram_obj_id + x];
        if (id == 0) return;
    }
    bool skip = false;   // to loc_FE73
    if (id < 0x40) {
        prg_bankswitch(m, 0x92);
        run_boss(m, x);
        m.cpu.x = m.ram[ram_006C_object_index];
    } else if (m.ram[ram_obj_flags + x] & con_obj_flag_02) {
        uint8_t current = m.read(0x8000);
        prg_bankswitch(m, 0x82);
        frozen(m, x);
        prg_bankswitch(m, current);
        skip = true;
    } else if (id >= 0x90 || id < 0x79) {
        if (id < 0x90 && stunned(m, x)) {
            skip = true;
        } else {
            run_ai_script(m, x);
            m.cpu.x = m.ram[ram_006C_object_index];
        }
    }
    if (!skip) {   // bra_FE46
        x = m.cpu.x;
        id = m.ram[ram_obj_id + x];
        if (!(id >= 0x40 && id < 0x68 && m.ram[ram_stopwatch_flag] != 0)) {
            if (m.ram[ram_obj_flags + x] & con_obj_flag_40) {
                prg_bankswitch(m, 0x96);
                move_object(m, x);
            }
            x = m.cpu.x;
            if (m.ram[ram_obj_id + x] == 0) return;
            if (!(m.ram[ram_obj_flags + x] & con_obj_flag_20)) animate(m, x);
        }
    }
    prg_bankswitch(m, 0x88);   // loc_FE73
    x = m.cpu.x;
    check_off_screen(m, x);
    check_fell_off(m, x);
    m.cpu.x = m.ram[ram_006C_object_index];
}

// (widescreen gameplay) an object a screen over: what it makes (flames,
// drops, shots, the hit spark in slot $17), and itself if its flags were
// reset where it was (not moved: some jump to the player), go on the
// screen nearer where it was (game/wide_gameplay.h).
void run_object_a_screen_over(Machine& m) {
    const uint8_t x = m.cpu.x;
    const int was = wide::object_x(m, x);
    const uint8_t was_lo = m.ram[ram_obj_pos_X_lo + x];
    uint8_t ids[0x1C], anims[0x1C];
    for (uint8_t i = 0; i < 0x1C; i++) {
        ids[i] = m.ram[ram_obj_id + i];
        anims[i] = m.ram[ram_obj_anim_id + i];
    }
    run_object(m);
    for (uint8_t i = 1; i < 0x1C; i++) {
        if (m.ram[ram_obj_id + i] == 0 && i != 0x17) continue;
        bool reset = i == x && !(m.ram[ram_obj_flags + x] & con_obj_flag_01) &&
                     std::abs(int8_t(m.ram[ram_obj_pos_X_lo + x] - was_lo)) < 0x20;
        bool made = reset || (i != x && ids[i] == 0 && m.ram[ram_obj_id + i] != 0) ||
                    (i == 0x17 && m.ram[ram_obj_anim_id + i] != anims[i]);
        if (made && i >= con_obj_index_weapon && i != 0x17) made = false;   // the player's weapons
        if (made) wide::adopt_screen(m, i, was);
    }
}

}  // namespace

void object_frame(Machine& m) {   // sub_FDE3
    m.ram[ram_00A3_frm_cnt]++;
    m.ram[ram_0092_useless] = 0xFF;
    m.cpu.x = 1;
    do {
        if (m.ram[ram_obj_id + m.cpu.x] != 0) {
            const uint8_t x = m.cpu.x;
            uint8_t ids[0x1C];
            std::memcpy(ids, m.ram + ram_obj_id, sizeof(ids));
            if (wide::margin(m) != 0 && (m.ram[ram_obj_flags + x] & con_obj_flag_01))
                run_object_a_screen_over(m);
            else
                run_object(m);
            for (uint8_t i = 1; i < 0x1C; i++)   // what it made (the enemy randomizer's art)
                if (ids[i] == 0 && m.ram[ram_obj_id + i] != 0) {
                    randomizer::made_by(m, i, x);
                    spawn_log::made(m, i, x);
                }
        }
        m.cpu.x++;
    } while (m.cpu.x < con_obj_index_weapon);
    prg_bankswitch(m, 0x94);
    run_spawners(m);
    spawn_log::appeared(m);
    // ram_008C_timer: how long object $17's sprite stays.
    uint8_t& timer = m.ram[ram_008C_timer];
    if (timer & 0x80) return;
    if (--timer & 0x80) m.ram[ram_obj_anim_id + 0x17] = 0;
}

}  // namespace game::objects
