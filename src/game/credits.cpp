// The ending (bank_94.asm $B0EA-$BA6D): main scripts 0C and 0D.
//
// - 0C (loc_0x02B0FA): Dracula's castle falls: fade out, the castle
//   screen, the partner's farewell (tbl_B57D-B59D's characters, a little
//   scene per partner through ofs_015's steps), the epilogue text scrolling
//   up (tbl_B5A9_final_cutscene_text, a line at a time through bank $80's
//   sub_0x001883), the credits logo, Trevor and the castle at sunset;
// - 0D (loc_0x02B641): the credits: five screens of the stages
//   (tbl_BA27_credits_screen_data: the room, the camera, the cast as
//   objects) scrolling by with the staff's names (tbl_BA6E_credits_text),
//   the player's name, then "press Start" for the second quest.
//
// Holding Select through the ending keeps ram_0789 (the 2nd quest's
// credits text). Several steps call fixed-bank and bank $80 routines
// through tbl_B616 (sub_B5FF_execute_script), mapping their bank and bank
// $94 back.
#include "game/credits.h"

#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/level_engine.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& ram(Machine& m, uint16_t at) { return m.ram[at]; }
uint8_t& obj(Machine& m, uint16_t field, uint8_t x) { return m.ram[uint16_t(field + x)]; }

uint8_t& step(Machine& m) { return ram(m, ram_0019_subscript); }
uint8_t& timer(Machine& m) { return ram(m, ram_screen_timer_lo); }
uint8_t partner_index(Machine& m) { return ram(m, ram_copy_partner_0782); }
bool fade_done(Machine& m) { return ram(m, ram_00B4_t001_flag) == 0xFF; }

void next_step(Machine& m) { step(m)++; }   // loc_B21A_next_subscript

// loc_B4D9: a fade from the start, then the next step.
void start_fade(Machine& m) {
    ram(m, ram_00B4_t001_flag) = 0;
    ram(m, ram_00B5_brightness_timer) = 0x01;
    next_step(m);
}

void start_fade_counter(Machine& m) {   // sub_B65F
    ram(m, ram_00B4_t001_flag) = 0;
    ram(m, ram_00B5_brightness_timer) = 0x01;
}

// sub_B5F3: releasing Select forgets the 2nd quest's credits.
void select_check(Machine& m) {
    if (!(ram(m, ram_btn_hold) & con_btn_Select)) ram(m, ram_0789) = 0;
}

void scroll_reset(Machine& m) {   // sub_B19B_set_scroll_00
    ram(m, ram_0072_chr_banks_config) = 0;
    ram(m, ram_scroll_Y) = 0;
    ram(m, ram_scroll_X) = 0;
}

// sub_B1AA_select_partner_palette: the partner's index (0 without one) and its sprite palette list.
uint8_t partner_palette(Machine& m) {
    uint8_t y = ram(m, ram_partner);
    if (y == con_player_off) y = 0;
    // (enhancement: Trevor joined as an ally) the other than Trevor of the two.
    if (y == con_player_Trevor || (ram(m, ram_0039) != con_player_Trevor && y == 0)) y = ram(m, ram_0039);
    ram(m, ram_copy_partner_0782) = y;
    return m.read(uint16_t(lbl::tbl_B1B9_sprite_palette + y));
}

void partner_palette_write(Machine& m) { write_ppu_data(m, partner_palette(m)); }   // sub_B1A4

// A fade's frame: the palettes (written by `palettes`) faded from their
// start by `fade` (the fixed bank's brightness step, or tbl_B616's).
template <typename F, typename G>
void fade_with(Machine& m, F palettes, G fade) {
    uint8_t index = ram(m, ram_index_ppu_buffer);
    palettes();
    ram(m, ram_0015_t001_copy_index_ppu_buffer) = index;
    fade();
}
template <typename F>
void fade_frame(Machine& m, F palettes, bool brighter) {
    fade_with(m, palettes, [&] { brightness_step(m, brighter); });
}

// sub_B491: the sunset's palettes.
void sunset_palettes(Machine& m) {
    write_ppu_data(m, con_98E4_5E_bg_pal);
    write_ppu_data(m, uint8_t(partner_palette(m) + 4));
    write_ppu_data(m, con_98E4_3F00_0000);
}

// sub_B55F: cast member `y` (tbl_B57D: animation, place) in slot x.
void cast(Machine& m, uint8_t y, uint8_t x) {
    obj(m, ram_obj_anim_id, x) = m.read(uint16_t(lbl::tbl_B57D_animation + y));
    obj(m, ram_obj_pos_X_lo, x) = m.read(uint16_t(lbl::tbl_B585_pos_X_lo + y));
    obj(m, ram_obj_pos_Y_lo, x) = m.read(uint16_t(lbl::tbl_B58D_pos_Y_lo + y));
    obj(m, ram_obj_facing, x) = 0x01;   // facing left
    obj(m, ram_obj_type, x) = con_obj_type_14;
}

// sub_B556: cast entry y of the partner's pair (tbl_B595/tbl_B59D).
void cast_entry(Machine& m, uint8_t y) {
    cast(m, m.read(uint16_t(lbl::tbl_B595_index_for_tables + y)), m.read(uint16_t(lbl::tbl_B59D_index_for_addresses + y)));
}

void animate(Machine& m, uint8_t x) {
    objects::animate(m, x);
}

// sub_B521: slot x's animation set y, a frame of it.
void animation_set(Machine& m, uint8_t x, uint8_t y) {
    objects::prepare_animation(m, x, con_obj_type_14, y);
    animate(m, x);
}

// sub_B518: slot x shows sprite `anim`.
void pose(Machine& m, uint8_t x, uint8_t anim) {
    obj(m, ram_obj_anim_id, x) = anim;
    obj(m, ram_obj_type, x) = con_obj_type_14;
}

// --- The partner's farewell (ofs_015, ram_0783) ------------------------------------------------

uint8_t& scene(Machine& m) { return ram(m, ram_0783); }

void wait(Machine& m, uint8_t frames) {   // loc_B2A7
    scene(m)++;
    set_screen_timer(m, frames);
}

void wait_frame(Machine& m) {   // ofs_015_B2B8
    if (!decrease_screen_timer(m)) scene(m)++;
}

void farewell(Machine& m) {
    uint8_t k = scene(m);
    switch (k) {
        case 0x00: animation_set(m, 0x00, 0x00); return wait(m, 0x80);
        case 0x01: animate(m, 0x00); return wait_frame(m);
        case 0x04: case 0x08: case 0x11: case 0x14: animate(m, 0x01); return wait_frame(m);
        case 0x06: case 0x0A: case 0x0C: case 0x0E: return wait_frame(m);
        case 0x03: animation_set(m, 0x01, 0x03); return wait(m, 0x18);
        case 0x05: case 0x09: return wait(m, 0x40);
        case 0x07: animation_set(m, 0x01, 0x04); return wait(m, 0x30);
        case 0x0B:
            ram(m, ram_plr_anim_id) = 0;
            pose(m, 0x01, 0x3E);
            return wait(m, 0x20);
        case 0x0D: pose(m, 0x01, 0x40); return wait(m, 0x80);
        case 0x10: animation_set(m, 0x01, 0x01); return wait(m, 0x20);
        case 0x13: animation_set(m, 0x01, 0x02); return wait(m, 0x80);
        default: return next_step(m);   // 02, 0F, 12, 15
    }
}

// --- The epilogue text -------------------------------------------------------------------------

// sub_B5EE: a line of the text (list `id`, bank $94) at ram_0790/0791.
void text_line(Machine& m, uint8_t id) { write_ppu_rows(m, id, con_prg_bank + 0x94); }

void text_speed(Machine& m) {   // sub_B366
    ram(m, ram_078A) = m.read(uint16_t(lbl::tbl_B370 + partner_index(m)));
}

// sub_B390: the text scrolls a line every tbl_B3D1 frames, across the two nametables.
void scroll_text(Machine& m) {
    uint8_t y = partner_index(m);
    if (++ram(m, ram_0788) != m.read(uint16_t(lbl::tbl_B3D1 + y))) return;
    ram(m, ram_0788) = 0;
    if (++ram(m, ram_scroll_Y) != 0xF0) return;
    ram(m, ram_scroll_Y) = 0;
    ram(m, ram_for_2000) ^= 0x02;
}

// --- Main script 0C ----------------------------------------------------------------------------

}  // namespace

void ending(Machine& m) {
    uint8_t k = step(m);
    switch (k) {
        case 0x00:
            clear_all_objects(m);
            map_dpcm_bank(m, kBankDpcm2);
            for (uint8_t x : {con_obj_index_18, con_obj_index_19, con_obj_index_1A, con_obj_index_1B}) obj(m, ram_obj_anim_id, x) = 0;
            ram(m, ram_0789) = 0x01;
            return start_fade(m);
        case 0x01:   // the fade out
            select_check(m);
            if (fade_done(m)) {
                ram(m, ram_disable_rendering_timer) = 0x02;
                return next_step(m);
            }
            return fade_frame(m, [&] {
                write_ppu_data(m, con_98E4_62_bg_pal);
                with_bank(m, 0x80, write_partner_sprite_palette);   // sub_E716
            }, false);
        case 0x02:
            select_check(m);
            no_split(m);
            return next_step(m);
        case 0x03:   // the falling castle's banks and colors
            select_check(m);
            clear_all_objects(m);
            ram(m, ram_for_2000) = 0xB0;   // sub_B452
            scroll_reset(m);
            ram(m, ram_chr_bank_5120) = con__chr_bank + 0x38;
            ram(m, ram_chr_bank_5121) = con__chr_bank + 0x39;
            ram(m, ram_chr_bank_5122) = con__chr_bank + 0x3D;
            ram(m, ram_chr_bank_5123) = con__chr_bank + 0x3B;
            ram(m, ram_chr_bank_5124_5128) = con__chr_bank + 0x41;
            ram(m, ram_chr_bank______5129) = con__chr_bank + 0x3A;
            ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x47;
            ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x6F;
            next_step(m);
            write_ppu_data(m, con_98E4_2A_bg_pal);
            partner_palette_write(m);
            return write_ppu_data(m, con_98E4_3F00_0000);
        case 0x04:   // its screen, the castle and the characters
            select_check(m);
            draw_list(m, con_EC77_20);
            cast(m, 0x00, 0x03);
            cast(m, 0x01, 0x02);
            next_step(m);
            scene(m) = 0;
            cast_entry(m, uint8_t(partner_index(m) << 1));   // sub_B54A
            cast_entry(m, uint8_t((partner_index(m) << 1) + 1));
            ram(m, ram_for_5105) = 0x44;   // vertical nametable mapping
            set_irq(m, con_irq_23, 0x70);
            return set_screen_timer(m, 0x0080);
        case 0x05:   // the castle starts falling
            select_check(m);
            if (decrease_screen_timer(m)) return;
            ram(m, ram_078A) = 0xF0;
            obj(m, ram_obj_spd_Y_lo, 0x03) = 0;
            obj(m, ram_obj_spd_X_lo, 0x03) = 0;
            obj(m, ram_obj_spd_Y_fr, 0x03) = 0x40;
            obj(m, ram_obj_spd_X_lo, 0x03) = 0x01;
            ram(m, ram_0784) = 0x01;
            play_sound(m, con_sfx_07);
            return next_step(m);
        case 0x06: {   // it sinks, shaking
            select_check(m);
            if (--ram(m, ram_078A) == 0) {
                obj(m, ram_obj_anim_id, 0x03) = 0;
                scene(m) = m.read(uint16_t(lbl::tbl_B268 + partner_index(m)));
                return next_step(m);
            }
            const uint8_t x = 0x03;
            obj(m, ram_obj_pos_Y_fr, x) = adc(m, obj(m, ram_obj_pos_Y_fr, x), obj(m, ram_obj_spd_Y_fr, x), false);
            obj(m, ram_obj_pos_Y_lo, x) = uint8_t(obj(m, ram_obj_pos_Y_lo, x) + obj(m, ram_obj_spd_Y_lo, x) + (m.cpu.c ? 1 : 0));
            obj(m, ram_obj_pos_X_lo, x) = uint8_t(obj(m, ram_obj_pos_X_lo, x) + obj(m, ram_obj_spd_X_lo, x));
            if (--ram(m, ram_0784) != 0) return;
            ram(m, ram_0784) = 0x02;
            obj(m, ram_obj_spd_X_lo, x) ^= 0xFE;
            return;
        }
        case 0x07: return farewell(m);
        case 0x08: return start_fade(m);
        case 0x09:   // the fade out
            if (fade_done(m)) {
                write_ppu_data(m, con_98E4_2E_bg_pal);
                write_ppu_data(m, uint8_t(partner_palette(m) + 4));
                return next_step(m);
            }
            fade_frame(m, [&] {
                write_ppu_data(m, con_98E4_2A_bg_pal);
                ram(m, ram_0787) = ram(m, ram_index_ppu_buffer);
                partner_palette_write(m);
            }, false);
            ram(m, ram_index_ppu_buffer) = ram(m, ram_0787);
            return partner_palette_write(m);
        case 0x0A: {   // the epilogue: "Evergreen", its first line
            uint8_t p = partner_index(m);
            ram(m, ram_0790) = m.read(uint16_t(lbl::tbl_B374 + p));
            ram(m, ram_0791) = 0x28;
            play_sound(m, con_music_evergreen);
            clear_nametables(m);
            no_split(m);
            ram(m, ram_for_5105) = 0x50;   // horizontal nametable mapping
            ram(m, ram_0785) = m.read(uint16_t(lbl::tbl_B5A5_offset + partner_index(m)));
            text_line(m, m.read(uint16_t(lbl::tbl_B5A9_final_cutscene_text + ram(m, ram_0785))));
            ram(m, ram_0785)++;
            scroll_reset(m);
            ram(m, ram_chr_bank_5124_5128) = con__chr_bank + 0x41;
            ram(m, ram_chr_bank______5129) = con__chr_bank + 0x41;
            ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x36;
            ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x6F;
            ram(m, ram_0788) = 0;
            next_step(m);
            return text_speed(m);
        }
        case 0x0B:   // a line every ram_078A frames until the end ($FF)
            if (--ram(m, ram_078A) == 0) {
                text_speed(m);
                uint8_t line = m.read(uint16_t(lbl::tbl_B5A9_final_cutscene_text + ram(m, ram_0785)));
                if (line == 0xFF) {   // bra_B3B6_FF
                    uint8_t p = partner_index(m);
                    ram(m, ram_0000_t0DD_screen_timer_hi) = m.read(uint16_t(lbl::tbl_B3C9_screen_timer_hi + p));
                    set_screen_timer(m, uint16_t(ram(m, ram_0000_t0DD_screen_timer_hi) << 8 | m.read(uint16_t(lbl::tbl_B3CD_screen_timer_lo + p))));
                    return next_step(m);
                }
                text_line(m, line);
                ram(m, ram_0785)++;
            }
            return scroll_text(m);
        case 0x0C:
            scroll_text(m);
            if (decrease_screen_timer(m)) return;
            next_step(m);
            ram(m, ram_078A) = m.read(uint16_t(lbl::tbl_B3E9 + partner_index(m)));
            return;
        case 0x0D:
            if (--ram(m, ram_078A) == 0) start_fade(m);
            return;
        case 0x0E:   // the fade out
            if (fade_done(m)) {
                for (uint8_t x = 0; x < 4; x++) obj(m, ram_obj_anim_id, x) = 0;
                set_screen_timer(m, 0x0040);
                return next_step(m);
            }
            return fade_frame(m, [&] { sunset_palettes(m); }, false);
        case 0x0F:   // the credits logo
            if (decrease_screen_timer(m)) return;
            scroll_reset(m);
            ram(m, ram_chr_bank_5124_5128) = con__chr_bank + 0x41;
            ram(m, ram_chr_bank______5129) = con__chr_bank + 0x70;
            ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x71;
            ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x72;
            ram(m, ram_for_2000) = 0xB2;
            draw_screen(m, con_prg_bank + 0x84, con_EC77_credits_logo);
            return next_step(m);
        case 0x10:   // the sunset
            draw_list(m, con_EC77_24);
            set_screen_timer(m, 0x0078);
            return start_fade(m);
        case 0x11:   // fading in
            if (!decrease_screen_timer(m)) {
                set_screen_timer(m, 0x0100);
                return next_step(m);
            }
            if (fade_done(m)) return;
            fade_frame(m, [&] { sunset_palettes(m); }, true);
            if (!fade_done(m)) return;
            ram(m, ram_index_ppu_buffer) = ram(m, ram_0015_t001_copy_index_ppu_buffer);
            return sunset_palettes(m);
        case 0x12:
            if (decrease_screen_timer(m)) return;
            return start_fade(m);
        case 0x13:   // fading out
            if (fade_done(m)) return next_step(m);
            return fade_frame(m, [&] {
                write_ppu_data(m, con_98E4_5E_bg_pal);
                write_ppu_data(m, con_98E4_Trevor_spr_pal);
                write_ppu_data(m, con_98E4_3F00_0000);
            }, false);
        case 0x14:   // on to the credits
            ram(m, ram_0781) = ram(m, ram_0789);
            ram(m, ram_main_script) = con_0018_credits_2;
            step(m) = 0;
            return;
    }
}

namespace {

// --- The credits -------------------------------------------------------------------------------

// sub_B5FF_execute_script: entry k of tbl_B616 (a routine and its bank),
// bank $94 after (loc_0x03FBCA_execute_script and ofs_FBC8). C passes through.
// (The fixed-bank routines' entries map bank $00, PRG RAM, as the original's.)
struct Listed {
    void (*run)(Machine&);
    uint8_t bank;
};
constexpr Listed kListed[] = {
    {update_palettes, 0x80},                                         // con_B616_update_bg_spr_palette
    {player_chr_banks, 0x80},                                        // 01
    {stage_chr_banks, 0x80},                                         // 02
    {load_room, 0x00},                                               // 03
    {place_camera, 0x00},                                            // 04
    {[](Machine& mm) { draw_column_by_0075(mm); }, 0x00},            // 05
    {hud_chr_banks, 0x80},                                           // con_B616_set_chr_banks
    {[](Machine& mm) { brightness_step(mm, true); }, 0x80},          // con_B616_increase_brightness
    {[](Machine& mm) { brightness_step(mm, false); }, 0x80},         // con_B616_decrease_brightness
};

void run_listed(Machine& m, uint8_t k) {
    ram(m, ram_0000_t04D) = k;
    const Listed& listed = kListed[k];
    prg_bankswitch(m, listed.bank);
    listed.run(m);
    prg_bankswitch(m, con_prg_bank + 0x94);
}

// sub_B9D8_clear_ppu_area: area ram_07A6 of tbl_BA0B (address, count)
// blanked, one a call; C set once all are.
bool clear_area(Machine& m) {
    uint8_t y = uint8_t(ram(m, ram_07A6) * 3);
    uint8_t hi = m.read(uint16_t(lbl::tbl_BA0B + y));
    if (hi == 0xFF) {
        return true;
    }
    ram(m, ram_ppu_address_hi) = hi;
    ram(m, ram_ppu_address_lo) = m.read(uint16_t(lbl::tbl_BA0B + y + 1));
    ram(m, ram_0010_t029_tiles_counter) = m.read(uint16_t(lbl::tbl_BA0B + y + 2));
    uint8_t x = open_record(m, con_buf_mode_01);
    do m.ram[uint16_t(ram_ppu_buffer + x++)] = 0;
    while (--ram(m, ram_0010_t029_tiles_counter));
    close_record(m, x);
    ram(m, ram_07A6)++;
    return false;
}

uint8_t credits_byte(Machine& m, uint8_t y) {   // sub_0x03FBA5_get_byte_from_credits_screen_data
    return credits_data_byte(m, y);
}

// sub_B95C_credit_screen_data: credits screen ram_07A0's room, camera,
// scrolling way (ram_07A1), character and cast (objects: type, sprite,
// place, facing; $FF ends).
void credits_screen(Machine& m) {
    uint8_t y = uint8_t(ram(m, ram_07A0) << 1);
    ram(m, ram_0008_t02E_credits_screen_data) = m.read(uint16_t(lbl::tbl_BA27_credits_screen_data + y));
    ram(m, ram_0008_t02E_credits_screen_data + 1) = m.read(uint16_t(lbl::tbl_BA27_credits_screen_data + y + 1));
    ram(m, ram_blk_id_hi) = credits_byte(m, 0) >> 4;
    ram(m, ram_blk_id_lo) = credits_byte(m, 0) & 0x0F;
    ram(m, ram_blk_id_fr) = credits_byte(m, 1) >> 4;
    ram(m, ram_cam_pos_hi) = credits_byte(m, 1) & 0x0F;
    ram(m, ram_0075) = ram(m, ram_cam_pos_hi) & 0x01;
    ram(m, ram_cam_pos_lo) = 0;
    ram(m, ram_07A1) = credits_byte(m, 2);
    ram(m, ram_plr_id) = credits_byte(m, 3);
    y = 4;
    for (uint8_t x = 1;; x++) {
        uint8_t type = credits_byte(m, y);
        if (type == 0xFF) return;
        obj(m, ram_obj_type, x) = type;
        obj(m, ram_obj_anim_id, x) = credits_byte(m, ++y);
        obj(m, ram_obj_pos_X_lo, x) = credits_byte(m, ++y);
        obj(m, ram_obj_pos_Y_lo, x) = credits_byte(m, ++y);
        obj(m, ram_obj_facing, x) = credits_byte(m, ++y);
        y++;
        obj(m, ram_obj_id, x) = 0x01;
    }
}

// sub_BA31: the screen's next name (tbl_BA6E_credits_text: the 1st quest's,
// or with the 2nd quest or Select held the other list); C set at its end.
bool credits_name(Machine& m) {
    uint8_t y = (ram(m, ram_quest) != 0 || ram(m, ram_0781) != 0) ? 0x02 : 0x00;
    ram(m, ram_0008_t012_data) = m.read(uint16_t(lbl::tbl_BA6E_credits_text + y));
    ram(m, ram_0008_t012_data + 1) = m.read(uint16_t(lbl::tbl_BA6E_credits_text + y + 1));
    uint16_t list = uint16_t(ram(m, ram_0008_t012_data) | ram(m, ram_0008_t012_data + 1) << 8);
    y = uint8_t(ram(m, ram_pal_buffer) << 1);
    ram(m, ram_000A_t00A_data) = m.read(uint16_t(list + y));
    ram(m, ram_000A_t00A_data + 1) = m.read(uint16_t(list + uint8_t(y + 1)));
    uint16_t names = uint16_t(ram(m, ram_000A_t00A_data) | ram(m, ram_000A_t00A_data + 1) << 8);
    uint8_t name = m.read(uint16_t(names + ram(m, ram_07A5)));
    if (name == 0xFF) {
        return true;
    }
    write_ppu_data(m, name, con_prg_bank + 0x90);
    ram(m, ram_07A5)++;
    return false;
}

// sub_B8C2: the player's name at $26A2 (letters + $70).
void players_name(Machine& m) {
    ram(m, ram_ppu_address_lo) = 0xA2;
    ram(m, ram_ppu_address_hi) = 0x26;
    uint8_t x = open_record(m, con_buf_mode_01);
    for (uint8_t y = 0; y < 8; y++) {
        uint8_t c = ram(m, uint16_t(ram_name + y));
        if (c == 0x4B) c = 0xF9;
        else if (c != 0) c = uint8_t(c + 0x70);
        m.ram[uint16_t(ram_ppu_buffer + x++)] = c;
    }
    close_record(m, x);
}

// sub_B667 / sub_B686 / sub_B6A0: the screen scrolls (a pixel a frame, the
// way ram_07A1 says), the cast with it, gone past the edge.
void credits_scroll(Machine& m) {
    bool back = ram(m, ram_07A1) != 0;
    ram(m, ram_0010_t01B) = 0x00;
    ram(m, ram_0010_t01B + 1) = back ? 0xFF : 0x01;
    ram(m, ram_0010_t01B + 2) = back ? 0xFF : 0x00;
    ram(m, ram_07A2) = adc(m, ram(m, ram_07A2), ram(m, ram_0010_t01B), false);
    ram(m, ram_unk_07A3_scroll_X) = adc(m, ram(m, ram_unk_07A3_scroll_X), ram(m, ram_0010_t01B + 1), m.cpu.c);
    ram(m, ram_unk_07A4) = uint8_t(ram(m, ram_unk_07A4) + ram(m, ram_0010_t01B + 2) + (m.cpu.c ? 1 : 0));
    for (uint8_t x = 1; x < 0x17; x++) {
        if (obj(m, ram_obj_id, x) == 0) continue;
        obj(m, ram_obj_pos_X_fr, x) = sbc(m, obj(m, ram_obj_pos_X_fr, x), ram(m, ram_0010_t01B), true);
        obj(m, ram_obj_pos_X_lo, x) = sbc(m, obj(m, ram_obj_pos_X_lo, x), ram(m, ram_0010_t01B + 1), m.cpu.c);
        bool negative = ram(m, ram_0010_t01B + 2) & 0x80;
        if (m.cpu.c ? !negative : negative) continue;
        obj(m, ram_obj_anim_id, x) = 0;
        obj(m, ram_obj_id, x) = 0;
    }
}

// sub_B7EE: a credits screen (ofs_013, ram_006B).
void credits_screen_step(Machine& m) {
    uint8_t& k = ram(m, ram_006B_subscript);
    switch (k) {
        case 0x00:   // the room's data, banks and first columns
            ram(m, ram_disable_rendering_timer) = 0x02;
            if (!clear_area(m)) return;
            clear_all_objects(m);
            credits_screen(m);
            ram(m, ram_for_2000) = 0xB0;
            ram(m, ram_scroll_X) = 0;
            ram(m, ram_scroll_Y) = 0x10;
            run_listed(m, con_B616_update_bg_spr_palette);
            run_listed(m, con_B616_01);
            run_listed(m, con_B616_02);
            run_listed(m, con_B616_set_chr_banks);
            ram(m, ram_chr_bank_5127_512B) = con__chr_bank + 0x37;
            run_listed(m, con_B616_03);
            run_listed(m, con_B616_04);
            ram(m, ram_0064_timer) = 0x08;   // sub_B653
            ram(m, ram_section_ahead) = uint8_t(ram(m, ram_section_behind) + 0x02);
            k++;
            return;
        case 0x01:   // the room drawn a column a frame
            ram(m, ram_disable_rendering_timer) = 0x02;
            run_listed(m, con_B616_05);
            if (!m.cpu.c) return;
            start_fade_counter(m);
            timer(m) = 0x78;
            k++;
            return;
        case 0x02:   // fading in
            if (--timer(m) == 0) {
                timer(m) = 0x78;
                k++;
                return;
            }
            if (fade_done(m)) return;
            fade_with(m, [&] { run_listed(m, con_B616_update_bg_spr_palette); }, [&] { run_listed(m, con_B616_increase_brightness); });
            if (!fade_done(m)) return;
            ram(m, ram_index_ppu_buffer) = ram(m, ram_0015_t001_copy_index_ppu_buffer);
            return run_listed(m, con_B616_update_bg_spr_palette);
        case 0x03:
            if (--timer(m) != 0) return;
            ram(m, ram_07A5) = 0;
            k++;
            return;
        case 0x04:   // the names (on the 5th screen the player's too)
            if (!credits_name(m)) return;
            if (ram(m, ram_pal_buffer) == 0x04) players_name(m);
            ram(m, ram_07A2) = 0;
            ram(m, ram_unk_07A3_scroll_X) = 0;
            ram(m, ram_unk_07A4) = 0;
            timer(m) = 0x80;
            k++;
            return;
        case 0x05:   // scrolling
            if (--timer(m) == 0) {
                k++;
                return;
            }
            credits_scroll(m);
            ram(m, ram_scroll_X) = ram(m, ram_unk_07A3_scroll_X);
            ram(m, ram_0000_t0DE_base_nametable) = ram(m, ram_unk_07A4) & 0x01;
            ram(m, ram_for_2000) = uint8_t((ram(m, ram_for_2000) & 0xFE) | ram(m, ram_0000_t0DE_base_nametable));
            return;
        case 0x06:
            timer(m) = 0xE0;
            k++;
            return;
        case 0x07:
            if (--timer(m) != 0) return;
            start_fade_counter(m);
            timer(m) = 0x78;
            k++;
            return;
        case 0x08:   // fading out
            if (--timer(m) == 0) {
                k++;
                return;
            }
            if (fade_done(m)) return;
            return fade_with(m, [&] { run_listed(m, con_B616_update_bg_spr_palette); }, [&] { run_listed(m, con_B616_decrease_brightness); });
        case 0x09:   // the next screen (5 in all)
            ram(m, ram_07A6) = 0;
            k = ++ram(m, ram_07A0) == 0x05 ? 0xFF : 0x00;
            return;
        default: return;
    }
}

// The title cards' palettes and fades.
void card_palettes(Machine& m) {
    write_ppu_data(m, con_98E4_5D_bg_pal);
    write_ppu_data(m, con_98E4_Trevor_spr_pal);
    write_ppu_data(m, con_98E4_3F00_0000);
}

// --- Main script 0D ----------------------------------------------------------------------------

}  // namespace

void credits(Machine& m) {
    uint8_t k = step(m);
    switch (k) {
        case 0x00: {
            map_dpcm_bank(m, kBankDpcm2);
            no_split(m);
            m.write(0x5105, ram(m, ram_for_5105));
            uint8_t keep = ram(m, ram_0781);
            clear_memory(m, 0x50);
            ram(m, ram_0781) = keep;
            clear_nametables(m);
            return next_step(m);
        }
        case 0x01:   // "Flash Back"
            play_sound(m, con_music_flash_back);
            ram(m, ram_006B_subscript) = 0;   // sub_B64E
            return next_step(m);
        case 0x02:
            credits_screen_step(m);
            if (ram(m, ram_006B_subscript) == 0xFF) next_step(m);
            return;
        case 0x03:   // the end card
            ram(m, ram_disable_rendering_timer) = 0x02;
            if (!clear_area(m)) return;
            clear_all_objects(m);
            ram(m, ram_chr_bank_5126_512A) = con__chr_bank + 0x6E;
            timer(m) = 0x30;
            ram(m, ram_scroll_Y) = 0;
            ram(m, ram_scroll_X) = 0;
            ram(m, ram_for_2000) = 0xB1;
            write_ppu_data(m, con_98E4_5B_credits, con_prg_bank + 0x90);
            return next_step(m);
        case 0x04: case 0x09:
            if (--timer(m) != 0) return;
            start_fade_counter(m);
            timer(m) = 0x78;
            return next_step(m);
        case 0x05: case 0x0A:   // fading in
            if (--timer(m) == 0) {
                timer(m) = 0x78;
                return next_step(m);
            }
            if (fade_done(m)) return;
            fade_with(m, [&] { card_palettes(m); }, [&] { run_listed(m, con_B616_increase_brightness); });
            if (!fade_done(m)) return;
            ram(m, ram_index_ppu_buffer) = ram(m, ram_0015_t001_copy_index_ppu_buffer);
            return write_ppu_data(m, con_98E4_5D_bg_pal);
        case 0x06:
            if (--timer(m) != 0) return;
            start_fade_counter(m);
            timer(m) = 0x78;
            return next_step(m);
        case 0x07:   // fading out
            if (--timer(m) == 0) {
                ram(m, ram_07A6) = 0;
                return next_step(m);
            }
            if (fade_done(m)) return;
            return fade_with(m, [&] { card_palettes(m); }, [&] { run_listed(m, con_B616_decrease_brightness); });
        case 0x08:   // "press Start"
            if (!clear_area(m)) return;
            timer(m) = 0x08;
            write_ppu_data(m, con_98E4_5C_credits, con_prg_bank + 0x90);
            return next_step(m);
        case 0x0B:   // the second quest, from Warakiya
            if (!(ram(m, ram_btn_press) & con_btn_Start)) return;
            ram(m, ram_quest) = 0x01;
            ram(m, ram_blk_id_hi) = 0;
            ram(m, ram_blk_id_lo) = 0;
            ram(m, ram_blk_id_fr) = 0;
            ram(m, ram_002F_flag) = 0;
            ram(m, ram_plr_id) = ram(m, uint16_t(ram_0039 + ram(m, ram_player)));
            ram(m, ram_main_script) = con_0018_gameplay;
            ram(m, ram_002A_script) = con_002A_1F;
            return;
    }
}

}  // namespace game
