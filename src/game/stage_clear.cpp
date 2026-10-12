// The end of a stage (bank_82.asm, gameplay state 11 with ram_07EC 0-2):
// the tally (time and hearts into points, the health refilled), where the
// game goes next, and the fade into a partner scene.
//
// Each runs one step a frame (ram_07ED; sub_890C_jump_to_pointers picks
// it), with bank $82 mapped. ram_07F3 counts the frames between steps.
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/player.h"
#include "game/rewrite.h"
#include "game/stage_clear.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }

// sub_890C_jump_to_pointers' scratch: list k of tbl_8929, the step's entry.
void dispatch_scratch(Machine& m, uint8_t k) {
    uint16_t list = uint16_t(m.read(uint16_t(lbl::tbl_8929 + k)) | m.read(uint16_t(lbl::tbl_8929 + k + 1)) << 8);
    ram(m, ram_0000_t022_data) = uint8_t(list);
    ram(m, ram_0000_t022_data + 1) = uint8_t(list >> 8);
    uint8_t y = uint8_t((ram(m, ram_07ED) & 0x7F) << 1);
    ram(m, ram_0002_t009_jmp) = m.read(uint16_t(list + y));
    ram(m, ram_0002_t009_jmp + 1) = m.read(uint16_t(list + uint8_t(y + 1)));
}

void step_on(Machine& m) { ram(m, ram_07ED)++; }

void count_down(Machine& m) {   // ofs_048_838A: wait ram_07F3 frames
    if (--ram(m, ram_07F3) == 0) step_on(m);
}

// loc_83C1: $00 tens of points (sub_0x03E787_add_points: $01-$03).
void points(Machine& m) {
    ram(m, ram_0000_t046_add + 1) = ram(m, ram_0000_t098_score);
    ram(m, ram_0000_t046_add + 2) = 0;
    ram(m, ram_0000_t046_add + 3) = 0;
    far_call(m, 0x80, add_score);   // sub_E777
}

void clear_object(Machine& m, uint8_t x) {   // sub_966F
    for (uint16_t f : {ram_obj_id, ram_obj_config, ram_061D_obj, ram_obj_0634, ram_obj_0646, ram_obj_anim_id, ram_obj_type, ram_05AA_obj})
        ram(m, uint16_t(f + x)) = 0;
}

// Step 0E: the player's character and partner as scene objects (slots 1-4;
// the Forest's boss's slot kept as object 06).
void scene_objects(Machine& m) {
    // (enhancement: the boss randomizer) after another boss than the room's,
    // what it left (its parts, copies, shots: objects the scene would wait
    // for to land, or the boss's lying body it would make the partner of)
    // goes; the scene then makes its own (the statue, the partner anew).
    // (With every slot free the loop below would make the partner in each
    // one after the player's: once is enough then.)
    bool cleaned = false, other_made = false;
    if (m.tweaks.random_bosses && m.boss_swapped && m.read(uint16_t(lbl::tbl_826F + ram(m, ram_blk_id_hi))) != 0) {
        for (uint8_t i = 0x01; i < 0x0D; i++) clear_object(m, i);
        m.boss_swapped = false;
        cleaned = true;
    }
    ram(m, ram_0000_t062) = 0x04;
    ram(m, ram_0001_t012) = 0;
    uint8_t x = 0x01;
    bool partner_made = false;
    do {
        uint8_t stage = ram(m, ram_blk_id_hi);
        if (ram(m, uint16_t(ram_obj_id + x)) != 0) {
            if (stage == 0x02) {   // Forest of Madness
                clear_object(m, x);
            } else {
                ram(m, uint16_t(ram_obj_id + x)) = m.read(uint16_t(lbl::tbl_826F + stage));
                ram(m, uint16_t(ram_obj_config + x)) = 0x03;
                partner_made = true;
            }
        } else if (ram(m, ram_0000_t062) == 0x01) {   // loc_8245
            if (stage == 0x02) {
                ram(m, uint16_t(ram_obj_id + x)) = 0x06;
                ram(m, uint16_t(ram_obj_flags + x)) = con_obj_flag_not_visible;
                for (uint16_t f : {ram_obj_anim_id, ram_obj_type, ram_obj_config, ram_061D_obj}) ram(m, uint16_t(f + x)) = 0;
            }
        } else if (ram(m, ram_0001_t012) == 0) {   // the player
            uint8_t who = ram(m, ram_plr_id);
            ram(m, uint16_t(ram_obj_config + x)) = ram(m, ram_player) ? 0x02 : 0x01;   // (sic: who ?, Trevor first)
            ram(m, uint16_t(ram_obj_id + x)) = uint8_t(who + 1);
            ram(m, uint16_t(ram_obj_anim_id + x)) = ram(m, ram_plr_anim_id);
            ram(m, uint16_t(ram_obj_type + x)) = ram(m, ram_plr_type);
            ram(m, uint16_t(ram_obj_facing + x)) = ram(m, ram_plr_facing);
            ram(m, uint16_t(ram_obj_flags + x)) = con_obj_flag_40;
            ram(m, uint16_t(ram_obj_pos_X_lo + x)) = ram(m, ram_plr_pos_X_lo);
            ram(m, uint16_t(ram_obj_pos_Y_lo + x)) = ram(m, ram_plr_pos_Y_lo);
            ram(m, ram_plr_flags) |= con_obj_flag_not_visible;
            ram(m, ram_0001_t012)++;
        } else if (ram(m, ram_partner) != 0xFF && !(cleaned && other_made)) {   // the partner (hidden)
            other_made = true;
            // The other of the two (the original: by ram_plr_id, Trevor first).
            uint8_t other = ram(m, ram_player) ^ 0x01;
            ram(m, uint16_t(ram_obj_config + x)) = uint8_t(other + 1);
            uint8_t y = ram(m, uint16_t(ram_0039 + other));
            ram(m, uint16_t(ram_obj_anim_id + x)) = m.read(uint16_t(lbl::tbl_8286 + y));
            ram(m, uint16_t(ram_obj_type + x)) = m.read(uint16_t(lbl::tbl_828A + y));
            ram(m, uint16_t(ram_obj_id + x)) = uint8_t(y + 1);
            ram(m, uint16_t(ram_obj_flags + x)) = con_obj_flag_not_visible;
        }
        x++;
    } while (--ram(m, ram_0000_t062) != 0);
    // (enhancement: the boss randomizer) Grant's and Alucard's scenes make
    // the partner of the boss left lying in its slot; another boss in their
    // room leaves none (it went with its orb): the partner made anew, across
    // the screen from the player, facing it.
    uint8_t stage = ram(m, ram_blk_id_hi);
    uint8_t partner = m.read(uint16_t(lbl::tbl_826F + stage));
    if (!partner_made && stage != 0x02 && partner >= 0x02 && partner <= 0x04) {
        for (uint8_t i = 0x01; i < 0x0D; i++) {
            if (ram(m, uint16_t(ram_obj_id + i)) != 0) continue;
            clear_object(m, i);
            bool left = ram(m, ram_plr_pos_X_lo) >= 0x80;
            ram(m, uint16_t(ram_obj_id + i)) = partner;
            ram(m, uint16_t(ram_obj_config + i)) = 0x03;
            ram(m, uint16_t(ram_obj_pos_X_lo + i)) = left ? 0x40 : 0xC0;
            ram(m, uint16_t(ram_obj_pos_Y_lo + i)) = ram(m, ram_plr_pos_Y_lo);
            ram(m, uint16_t(ram_obj_facing + i)) = left ? 0x00 : 0x01;
            ram(m, uint16_t(ram_obj_flags + i)) = 0;
            break;
        }
    }
    step_on(m);
}

// Step 0C: on to the next stage, the partner scene, the ending or the map.
void where_next(Machine& m) {
    uint8_t stage = ram(m, ram_blk_id_hi);
    if (stage == 0x01) ram(m, ram_002F_flag) = stage;   // Clock Tower
    uint8_t kind = m.read(uint16_t(lbl::tbl_8171 + stage));
    bool map = false;
    if (kind == 0) {
        map = true;
    } else if (kind == 0x02) {   // the end of a route: the ending / the next part
        ram(m, ram_main_script) = stage == 0x0E ? con_0018_credits_1 : con_0018_08;
        ram(m, ram_0019_subscript) = 0;
        return;
    } else if (stage == 0x01 && ram(m, ram_blk_id_lo) == 0x05) {
        ram(m, ram_002A_script) = con_002A_18;
        ram(m, ram_006B_subscript) = 0x02;
        return;
    } else if (ram(m, ram_quest) != 0) {
        map = true;
    } else {
        // sub_E593: bank $80's name check, bank $82 after
        const bool special = in_bank_then(m, 0x80, [](Machine& mm) { return special_name(mm, false); }, 0x82);
        if (special || (ram(m, ram_blk_id_hi) == 0x07 && ram(m, ram_blk_id_lo) == 0x06))   // (Caves of Alucard)
            map = true;
    }
    if (!map) return step_on(m);
    ram(m, ram_002A_script) = con_002A_1E;
    ram(m, ram_006B_subscript) = 0;
}

void tally_step(Machine& m) {
    switch (ram(m, ram_07ED) & 0x7F) {
    case 0x00:
        ram(m, uint16_t(ram_obj_anim_id + con_obj_index_1A)) = 0;
        ram(m, uint16_t(ram_obj_anim_id + con_obj_index_1B)) = 0;
        ram(m, ram_07F3) = 0xFF;
        return step_on(m);
    case 0x02:   // (the last stage: a longer pause)
        if (ram(m, ram_blk_id_hi) == 0x0E) {
            ram(m, ram_07F3) = 0xD0;
            return step_on(m);
        }
        ram(m, ram_07ED) += 2;
        return;
    case 0x04:
        ram(m, ram_07F3) = 0x10;
        return step_on(m);
    case 0x05:   // the time left into points
        if ((ram(m, ram_blk_timer_0xx) | ram(m, ram_blk_timer_x00)) == 0) {
            ram(m, ram_07F3) = 0x12;
            return step_on(m);
        }
        with_bank(m, 0x9C, decrease_timer);   // sub_E656
        ram(m, ram_0000_t098_score) = 0x10;
        if (ram(m, ram_07F3) == 0) {
            ram(m, ram_07F3) = 0x08;
            play_sound(m, con_sfx_score_count);
        } else {
            ram(m, ram_07F3)--;
        }
        return points(m);
    case 0x07:   // the hearts into points
        if (ram(m, ram_07F3) != 0) {
            ram(m, ram_07F3)--;
            return;
        }
        if (ram(m, ram_hearts) == 0) {
            ram(m, ram_07F3) = 0x40;
            return step_on(m);
        }
        ram(m, ram_hearts)--;
        if ((ram(m, ram_hearts) & 0x0F) >= 0x0A) ram(m, ram_hearts) = uint8_t((ram(m, ram_hearts) & 0xF0) | 0x09);   // (BCD)
        ram(m, ram_07F3) = 0x02;
        ram(m, ram_0000_t098_score) = 0x20;
        play_sound(m, con_sfx_heart_count);
        return points(m);
    case 0x09:
        if (ram(m, ram_hp_player) != 0x40) play_sound(m, con_sfx_pick_up_meat);
        return step_on(m);
    case 0x0A:   // the health refilled
        if (ram(m, ram_07F3) != 0) {
            ram(m, ram_07F3)--;
            return;
        }
        if (uint8_t(ram(m, ram_hp_player) + 0x04) >= 0x40) {
            ram(m, ram_hp_player) = 0x40;
            ram(m, ram_07F3) = 0x40;
            return step_on(m);
        }
        ram(m, ram_hp_player) += 0x04;
        ram(m, ram_0000_t098_score) = 0;
        return points(m);
    case 0x0C:
        return where_next(m);
    case 0x0D: {   // the stage's objects gone, but its partner (tbl_8078)
        ram(m, ram_0000_t063) = m.read(uint16_t(lbl::tbl_8078 + ram(m, ram_blk_id_hi)));
        for (uint8_t x = 0x01; x != 0x0D; x++)
            if (ram(m, uint16_t(ram_obj_id + x)) != ram(m, ram_0000_t063)) clear_object(m, x);
        step_on(m);
        ram(m, uint16_t(ram_wpn_anim_id + con_obj_index_weapon)) = 0;
        for (uint8_t k = 1; k <= 3; k++) ram(m, uint16_t(ram_obj_anim_id + con_obj_index_weapon + k)) = 0;
        ram(m, uint16_t(ram_obj_anim_id + con_obj_index_18)) = 0;
        ram(m, uint16_t(ram_obj_anim_id + con_obj_index_19)) = 0;
        return;
    }
    case 0x0E:
        return scene_objects(m);
    case 0x0F:
        ram(m, ram_07ED) = 0;
        ram(m, ram_07F3) = 0;
        ram(m, ram_07EC)++;
        map_dpcm_bank(m, kBankDpcm2);
        return;
    default:   // 01 03 06 08 0B
        return count_down(m);
    }
}

// A bank $80 routine by the fixed bank's indirect jump (loc_0x03E63F).
template <class F>
void bank_80(Machine& m, F f) { with_bank(m, 0x80, f); }

void fade_start(Machine& m) {   // loc_82C3
    ram(m, ram_00B5_brightness_timer) = 0x01;
    ram(m, ram_00B4_t001_flag) = 0;
}

// loc_82CC: the palettes faded (ram_07EC 1: out, 2: in) a step a frame
// until done (ram_00B4 FF).
void fade(Machine& m) {
    if (ram(m, ram_00B4_t001_flag) == 0xFF) {
        ram(m, ram_for_2000) = 0xB0;
        step_on(m);
        ram(m, ram_07F1) = 0;
        ram(m, ram_07F2) = 0;
        return;
    }
    uint8_t index = ram(m, ram_index_ppu_buffer);
    bank_80(m, update_palettes);   // sub_831E (tbl_8332): the palettes queued
    uint8_t i = uint8_t(ram(m, ram_index_ppu_buffer) - 0x19);   // the sprite palette's (tbl_9D69)
    uint16_t list = uint16_t(m.read(lbl::tbl_9D69_sprite_palette) | m.read(uint16_t(lbl::tbl_9D69_sprite_palette + 1)) << 8);
    ram(m, ram_0000_t023_data) = uint8_t(list);
    ram(m, ram_0000_t023_data + 1) = uint8_t(list >> 8);
    for (uint8_t y = 0x02;; y++) {
        uint8_t v = m.read(uint16_t(list + y));
        ram(m, uint16_t(ram_ppu_buffer + i++)) = v;
        if (v == 0xFF) break;
    }
    ram(m, ram_0015_t001_copy_index_ppu_buffer) = index;
    // tbl_831A: darker, then brighter
    if (ram(m, ram_07EC) < 0x02) return bank_80(m, [](Machine& mm) { fade_step(mm, 0x00); });
    bank_80(m, [](Machine& mm) { fade_step(mm, 0x02); });
    ram(m, ram_0015_t001_copy_index_ppu_buffer) = index;
    if (ram(m, ram_00B4_t001_flag) == 0x05) ram(m, ram_00B4_t001_flag) = 0xFF;
}

void fade_out_step(Machine& m) {
    switch (ram(m, ram_07ED) & 0x7F) {
    case 0x00:   // (not in the Forest)
        if (ram(m, ram_blk_id_hi) == 0x02) return;
        step_on(m);
        ram(m, ram_07F0) = 0;
        return;
    case 0x01:
        ram(m, ram_07EF) = m.read(uint16_t(lbl::tbl_82BB + ram(m, ram_blk_id_hi)));
        return fade_start(m);
    case 0x02:
        return fade(m);
    case 0x03: {   // until enough of the scene's objects are done (ram_07F0)
        ram(m, ram_07EF) = 0x04;
        ram(m, ram_0000_t061) = 0;
        for (uint8_t x = 0x01; x != 0x0D; x++)
            if (ram(m, uint16_t(ram_obj_id + x)) != 0) ram(m, ram_0000_t061)++;
        if (ram(m, ram_07F0) < ram(m, ram_0000_t061)) return;
        step_on(m);
        ram(m, ram_07EF) = 0;
        ram(m, ram_07F0) = 0;
        ram(m, ram_07F3) = 0x01;
        return;
    }
    case 0x04:
        return count_down(m);
    default:   // 05: the scene's screen drawn, its music
        ram(m, ram_chr_bank_5123) = con__chr_bank + 0x1D;
        chr_sprite_banks(m);
        ram(m, ram_chr_bank_5124_5128) = con__chr_bank + 0x41;
        ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x6F;
        chr_5124_to_512B(m);
        draw_scene_screen(m);
        ram(m, ram_07ED) = 0;
        ram(m, ram_07EC)++;
        ram(m, ram_0072_chr_banks_config) = 0;
        ram(m, ram_next_irq_handler) = con_irq_80;
        play_sound(m, con_music_encounter);
    }
}

void meet_step(Machine& m) {
    switch (ram(m, ram_07ED) & 0x7F) {
    case 0x00: {
        for (uint8_t x = 0x0D; x < con_max_obj_enemy_index + 1; x++) {   // sub_8931_clear_obj_data_0D_12
            ram(m, uint16_t(ram_obj_anim_id + x)) = 0;
            ram(m, uint16_t(ram_obj_id + x)) = 0;
            ram(m, uint16_t(ram_obj_flags + x)) = 0;
        }
        ram(m, ram_0000_t060) = 0x0B;
        uint8_t x = 0x01;
        do {
            if (ram(m, uint16_t(ram_obj_config + x)) == 0x01) {
                ram(m, ram_07F1) = x;
                break;
            }
            x++;
        } while (--ram(m, ram_0000_t060) != 0);
        return step_on(m);
    }
    case 0x01: {   // the partner next to the player
        ram(m, ram_0000_t05F) = 0x0B;
        uint8_t x = 0x01;
        do {
            if (ram(m, uint16_t(ram_obj_config + x)) == 0x02) {
                ram(m, ram_0001_t028) = x;
                uint8_t from = ram(m, ram_07F1), to = x;
                if (ram(m, ram_player) != 0) {   // (the original: ram_plr_id, Trevor first)
                    from = x;
                    to = ram(m, ram_07F1);
                }
                ram(m, uint16_t(ram_obj_pos_Y_lo + to)) = ram(m, uint16_t(ram_obj_pos_Y_lo + from));
                ram(m, uint16_t(ram_obj_pos_X_lo + to)) = uint8_t(ram(m, uint16_t(ram_obj_pos_X_lo + from)) + 0x10);
                ram(m, uint16_t(ram_obj_flags + to)) &= uint8_t(~con_obj_flag_not_visible);
                break;
            }
            x++;
        } while (--ram(m, ram_0000_t05F) != 0);
        step_on(m);
        ram(m, ram_07F3) = 0;
        ram(m, ram_07EF) = 0x06;
        return fade_start(m);
    }
    case 0x02:
        return fade(m);
    default:   // 03
        if (ram(m, ram_07EF) != 0) return;
        ram(m, ram_07EC)++;
        ram(m, ram_07ED) = 0;
        ram(m, ram_07F3) = 0;
    }
}

}  // namespace

void stage_tally(Machine& m) {   // sub_0x004011
    dispatch_scratch(m, 0x00);
    tally_step(m);
}

void stage_fade_out(Machine& m) {   // sub_0x00429E
    dispatch_scratch(m, 0x02);
    fade_out_step(m);
}

void stage_meet(Machine& m) {   // sub_0x0043DF
    dispatch_scratch(m, 0x04);
    meet_step(m);
}

}  // namespace game
