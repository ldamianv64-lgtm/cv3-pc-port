// Bank $80 (bank_80.asm $9DDB-$AE2A): the screens between stages.
//
// - gameplay state 17 (loc_0x001DEB): the map of Wallachia between two
//   stages (tbl_A48B/tbl_A49C by ram_00A4_blk_data_index): the ground
//   shakes while the route is drawn on (tbl_A581), the map may scroll, a
//   ship sails or a bridge falls (map objects, tbl_A4AD), the characters
//   walk across, and the screen fades out into the next stage
//   (tbl_A11D_blk_id). ram_07ED/07EE/07F1 hold the map's options;
// - main script 08's path choice (loc_0x0025C7): after Warakiya, the
//   Forest of Madness and the third stage, Trevor stands on a little
//   map with stairs and walks off the screen's side to pick the next
//   stage (tbl_A9A5_blk_id). The view drops in (scrolling, tbl_A715), the
//   paths are drawn, then the character is moved like on stairs in play
//   (con_path_sel_* states in ram_plr_state).
#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/player.h"
#include "game/small_banks.h"
#include "game/rewrite.h"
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

uint8_t& buffer(Machine& m, int at) { return m.ram[uint16_t(ram_ppu_buffer + uint8_t(at))]; }

uint8_t& timer(Machine& m) { return ram(m, ram_screen_timer_lo); }

void animate(Machine& m, uint8_t x) {
    objects::animate(m, x);
}

void animate_player(Machine& m) { animate(m, 0); }   // loc_0x03EF83_player_animation_handler

void prepare_player_animation(Machine& m, uint8_t set) {   // sub_0x03EF67_prepare_player_animation
    objects::set_animation_set(m, 0, set);
}

// sub_AD48_write_data_to_buffer: records of mode 1 from ram_0008 (address
// high, low, then runs: [0, count, tile] repeats a tile, [tag, count,
// bytes...] copies; $FE ends the record, $FF the list).
void write_runs(Machine& m) {
    uint8_t y = 0;
    for (;;) {
        ram(m, ram_ppu_address_hi) = at_pointer(m, ram_0008_t028_data, y++);
        ram(m, ram_ppu_address_lo) = at_pointer(m, ram_0008_t028_data, y++);
        uint8_t x = open_record(m, con_buf_mode_01);
        for (;;) {
            uint8_t tag = at_pointer(m, ram_0008_t028_data, y);
            if (tag == 0xFF || tag == 0xFE) break;
            y++;
            uint8_t& count = ram(m, tag == 0 ? ram_000A_t022 : ram_000A_t021);
            count = at_pointer(m, ram_0008_t028_data, y++);
            if (tag == 0) {   // a tile, count times
                uint8_t tile = at_pointer(m, ram_0008_t028_data, y++);
                do buffer(m, x++) = tile;
                while (--count);
            } else {
                do buffer(m, x++) = at_pointer(m, ram_0008_t028_data, y++);
                while (--count);
            }
        }
        bool last = at_pointer(m, ram_0008_t028_data, y) == 0xFF;
        close_record(m, x);
        if (last) return;
        y++;
    }
}

// Entry n of a list of runs lists (ram_0781 counts them; a $FFFF pointer
// ends it). False once at the end.
bool next_runs(Machine& m, uint16_t lists, uint16_t zp) {
    set_pointer(m, zp, word(m, uint16_t(lists + uint8_t(ram(m, ram_0780) << 1))));
    uint8_t y = uint8_t(ram(m, ram_0781) << 1);
    uint8_t lo = at_pointer(m, zp, y++);
    uint8_t hi = at_pointer(m, zp, y);
    ram(m, ram_0008_t028_data) = lo;
    if (lo == 0xFF && hi == 0xFF) return false;
    ram(m, ram_0008_t028_data + 1) = hi;
    write_runs(m);
    ram(m, ram_0781)++;
    return true;
}

// --- The map (gameplay state 17) ---------------------------------------------------------------

uint8_t& map_step(Machine& m) { return ram(m, ram_006B_subscript); }
uint8_t map_kind(Machine& m) { return ram(m, ram_07F1); }   // ram_07ED & $1F

// sub_9E49: the next step, its sub-step (ram_07F3) back to 0.
void next_step(Machine& m) {
    map_step(m)++;
    ram(m, ram_07F3) = 0;
}

void go_to_step(Machine& m, uint8_t step, uint8_t frames) {
    next_step(m);
    map_step(m) = step;
    timer(m) = frames;
}

// sub_A257_clear_object_data
void clear_object(Machine& m, uint8_t x) {
    for (uint16_t f : {ram_obj_anim_id, ram_obj_type, ram_obj_pos_X_lo, ram_obj_pos_Y_lo, ram_obj_spr_A, ram_obj_flags,
                       ram_obj_facing, ram_05AA_obj})
        obj(m, f, x) = 0;
}

void clear_objects(Machine& m) {   // sub_A247
    for (uint8_t x = 0; x < 0x1C; x++) clear_object(m, x);
}

// sub_A2A3_set_palette_for_map: 4 colors of tbl_A2D3_palette from y into
// ram_pal_buffer + 2 + x.
void map_colors(Machine& m, uint8_t& y, uint8_t& x) {
    for (int i = 0; i < 4; i++) ram(m, uint16_t(ram_pal_buffer + 2 + x++)) = m.read(uint16_t(lbl::tbl_A2D3_palette + y++));
    ram(m, ram_0000_t048_colors_counter) = 0;
}

// sub_A2B4: the map's palettes into ram_pal_buffer (a record for $3F00).
void map_palettes(Machine& m) {
    uint8_t y = 0x10, x = 0;
    for (int i = 0; i < 8; i++) map_colors(m, y, x);
    ram(m, ram_0002_t010_palette_counter) = 0;
    ram(m, ram_pal_buffer) = 0x00;
    ram(m, ram_pal_buffer + 1) = 0x3F;
    ram(m, ram_pal_buffer + 0x22) = 0xFF;   // end token
}

// loc_A299: ram_pal_buffer into the PPU buffer.
void write_map_palettes(Machine& m) {
    write_ppu_data(m, con_98E4_custom_palette);
    write_ppu_data(m, con_98E4_3F00_0000);
}

// sub_A272_change_1_color: background color $21 (the sea's or the sky's).
void change_color(Machine& m, uint8_t color) {
    ram(m, ram_pal_buffer + 0x21) = color;
    write_map_palettes(m);
}

// loc_A27F: the scrolled map's own colors (sprite palettes 2 and 3).
void scrolled_map_colors(Machine& m) {
    uint8_t y = 0, x = 0x18;
    map_colors(m, y, x);
    map_colors(m, y, x);
}

// bra_A289: Grant's or Alucard's colors for a partner, then the palettes written.
void partner_colors(Machine& m) {
    uint8_t partner = ram(m, ram_partner);
    if (!(partner & 0x80) && partner >= con_player_Grant) {
        uint8_t y = uint8_t(partner << 2), x = 0x14;
        map_colors(m, y, x);
    }
    write_map_palettes(m);
}

// sub_A278: the map's colors.
void map_sprite_colors(Machine& m) {
    if (ram(m, ram_07EE) & 0x02) scrolled_map_colors(m);
    partner_colors(m);
}

// sub_A1D2: the map's CHR banks: the character, the partner, the map's sprites, blank background.
void map_chr_banks(Machine& m) {
    ram(m, ram_chr_bank_5120) = con__chr_bank + 0x00;
    uint8_t second = ram(m, ram_partner) == con_player_Trevor ? ram(m, ram_0039) : ram(m, ram_partner);   // (enhancement: Trevor joined)
    ram(m, ram_chr_bank_5121) = m.read(uint16_t(lbl::tbl_A1F5_chr_bank + uint8_t(second + 1)));
    ram(m, ram_chr_bank_5122) = con__chr_bank + 0x7E;
    ram(m, ram_chr_bank_5123) = con__chr_bank + 0x7B;
    for (uint16_t at : {ram_chr_bank_5124_5128, ram_chr_bank______5129, ram_chr_bank_5126_512A, ram_chr_bank_5127_512B})
        ram(m, at) = con__chr_bank + 0x7F;
}

// sub_A172: the map's screens (tbl_A15D_screen from tbl_A16A by the
// scrolling kind, nametable layout tbl_A16E); $FE: four quarters of a
// screen (tbl_A14D at tbl_A155_ppu_address). Past the third map, list 17.
void draw_map(Machine& m) {
    uint8_t kind = ram(m, ram_07EE) & 0x03;
    ram(m, ram_0010_t005_obj_id) = m.read(uint16_t(lbl::tbl_A16A + kind));
    ram(m, ram_for_5105) = m.read(uint16_t(lbl::tbl_A16E_nametable_mapping + kind));
    m.write(0x5105, ram(m, ram_for_5105));
    uint8_t screen;
    for (;;) {
        screen = m.read(uint16_t(lbl::tbl_A15D_screen + ram(m, ram_0010_t005_obj_id)));
        if (screen & 0x80) break;
        draw_screen(m, screen == con_EC77_0C ? 0x98 : 0x8A, screen);
        ram(m, ram_0010_t005_obj_id)++;
    }
    if (screen != 0xFF) {
        for (ram(m, ram_0010_t007) = 0; ram(m, ram_0010_t007) < 0x08; ram(m, ram_0010_t007) += 2) {
            uint8_t y = ram(m, ram_0010_t007);
            set_pointer(m, ram_0000_t000_data, word(m, uint16_t(lbl::tbl_A14D + y)));
            draw_screen_at(m, 0x8A, word(m, uint16_t(lbl::tbl_A155_ppu_address + y)));
        }
    }
    if (map_kind(m) >= 0x03) write_ppu_data(m, con_98E4_17);
}

// sub_A06D: IRQ handler 1A (the map's split), lines 1 and $1E.
void map_irq(Machine& m) {
    set_irq(m, con_irq_1A, 0x01, 0x1E);
    ram(m, ram_0783) = 0x80;
    ram(m, ram_0782) = ram(m, ram_07EE) & 0x02;
}

// sub_A084 / sub_A0A2: the map objects 3-6 off, or the ship (object 3) on.
void objects_off(Machine& m) {
    for (uint8_t x = 3; x <= 6; x++) obj(m, ram_obj_anim_id, x) = 0;
}
void ship_on(Machine& m) { obj(m, ram_obj_anim_id, 0x03) = 0xAA; }

// sub_A0A8 / sub_A0B1: object 3 blinks by the timer's sixteenths (tbl_A0C6, tbl_A0CB).
void blink(Machine& m, uint16_t masks) {
    uint8_t mask = m.read(uint16_t(masks + (timer(m) >> 4)));
    if (mask & timer(m)) objects_off(m);
    else ship_on(m);
}

// sub_A1FA: the ground shakes: the earthquake's sound, the screen
// sideways by tbl_A237_scroll_X (both ways in turn).
void shake(Machine& m) {
    if ((timer(m) & 0x0F) == 0 && timer(m) < 0xD0) play_sound(m, con_sfx_earthshake);
    uint8_t dx = m.read(uint16_t(lbl::tbl_A237_scroll_X + (timer(m) >> 4)));
    if (ram(m, ram_frm_cnt) & 0x02) dx = uint8_t(0 - dx);
    ram(m, ram_0000_t094_scroll_X) = dx;
    ram(m, ram_scroll_X) = dx;
    ram(m, ram_0000_t095_base_nametable) = ram(m, ram_for_2000) & 0xFE;
    ram(m, ram_for_2000) = uint8_t(ram(m, ram_0000_t095_base_nametable) | dx >> 7);
}

// sub_A55F: piece n of the route (tbl_A581: a tile and its address).
void route_piece(Machine& m, uint8_t n) {
    ram(m, ram_0000_t096) = n;
    write_byte_to_buffer(m, con_buf_mode_01);
    uint8_t y = uint8_t(n * 3);
    for (int i = 0; i < 3; i++) write_byte_to_buffer(m, m.read(uint16_t(lbl::tbl_A581 + y + i)));
    close_buffer(m);
}

// sub_A447: map objects list `list` (tbl_A4AD: count, then anim, x, y each) from slot x.
void map_objects(Machine& m, uint8_t list, uint8_t x) {
    set_pointer(m, ram_0000_t01C_data, word(m, uint16_t(lbl::tbl_A4AD + uint8_t(list << 1))));
    uint8_t count = at_pointer(m, ram_0000_t01C_data, 0);
    if (count == 0) return;
    ram(m, ram_0002_t02A_objects_counter) = count;
    uint8_t y = 1;
    do {
        obj(m, ram_obj_type, x) = con_obj_type_0C;
        obj(m, ram_obj_flags, x) = con_obj_flag_00;
        obj(m, ram_obj_spr_A, x) = 0;
        obj(m, ram_obj_facing, x) = 0x01;   // facing left
        obj(m, ram_obj_anim_timer, x) = 0x01;
        obj(m, ram_obj_anim_id, x) = at_pointer(m, ram_0000_t01C_data, y++);
        obj(m, ram_obj_pos_X_lo, x) = at_pointer(m, ram_0000_t01C_data, y++);
        obj(m, ram_obj_pos_Y_lo, x) = at_pointer(m, ram_0000_t01C_data, y++);
        x++;
    } while (--ram(m, ram_0002_t02A_objects_counter));
}

// sub_A367: the falling bridge's pieces' animation (another for map $16).
void bridge_piece_set(Machine& m, uint8_t x) {
    obj(m, ram_05AA_obj, x) = map_kind(m) == 0x16 ? 0x3B : 0x3A;
}

// sub_A303: the map's objects through their cycle (ram_07EC): maps from
// $0E on animate the bridge (objects 4 and 5) and flash object 3; others
// blink objects 3-9 every 32 frames, and map 6 (the sea) also turns the
// ship and the sea's color in turn.
void map_objects_frame(Machine& m) {
    uint8_t sea = 1;
    if (map_kind(m) == 0) return;
    if (map_kind(m) != 0x06) sea = 0;
    ram(m, ram_0011_t000) = sea;
    uint8_t t = ++ram(m, ram_07EC);
    if ((ram(m, ram_07ED) & 0x1F) >= 0x0E) {   // bra_A340
        ram(m, ram_0000_t047) = t & 0x7F;
        obj(m, ram_obj_flags, 0x03) = uint8_t((t & 0x20) << 2 | ram(m, ram_0000_t047));
        bridge_piece_set(m, 0x04);
        animate(m, 0x04);
        if (obj(m, ram_obj_anim_id, 0x05) == 0) return;
        bridge_piece_set(m, 0x05);
        animate(m, 0x05);
        return;
    }
    uint8_t phase = t & 0x3F;
    if (phase == 0x3F) {   // shown again
        if (sea) {   // bra_A38B: the ship gone, the sea's color
            objects_off(m);
            map_objects(m, 0x06, 0x03);
            ram(m, ram_0010_tFFF_useless) = 0x17;
            change_color(m, 0x17);
            return;
        }
        for (uint8_t x = 3; x < 0x0A; x++) obj(m, ram_obj_flags, x) &= ~con_obj_flag_not_visible;
    } else if (phase == 0x1F) {   // hidden
        if (sea) {   // bra_A39C: the ship back
            ship_on(m);
            map_objects(m, 0x07, 0x03);
            ram(m, ram_0010_tFFF_useless) = 0x20;
            change_color(m, 0x20);
            return;
        }
        for (uint8_t x = 3; x < 0x0A; x++) obj(m, ram_obj_flags, x) |= con_obj_flag_not_visible;
    }
}

// loc_A3B5: character y (tbl_A40D-A419) walks onto the map in slot x, from
// the side ram_07ED's bit 6 says.
void walker(Machine& m, uint8_t x, uint8_t y) {
    obj(m, ram_obj_spr_A, x) = m.read(uint16_t(lbl::tbl_A419 + y));
    obj(m, ram_obj_pos_Y_lo, x) = m.read(uint16_t(lbl::tbl_A415 + y));
    obj(m, ram_05AA_obj, x) = m.read(uint16_t(lbl::tbl_A411 + y));
    obj(m, ram_obj_type, x) = m.read(uint16_t(lbl::tbl_A40D + y));
    obj(m, ram_obj_anim_timer, x) = 0x01;
    obj(m, ram_obj_anim_cnt, x) = 0;
    uint8_t start = (ram(m, ram_07ED) & 0x40) ? 0xFF : 0x01;
    obj(m, ram_obj_pos_X_lo, x) = start;
    if (start & 0x80) obj(m, ram_obj_facing, x)++;   // facing left
    animate(m, x);
}

// sub_A3EE: once the first is at x $20 (or $E0), the partner follows
// (Trevor, when the partner leads).
void partner_follows(Machine& m) {
    uint8_t lead_x = obj(m, ram_obj_pos_X_lo, 0x01);
    if (lead_x != 0x20 && lead_x != 0xE0) return;
    if (obj(m, ram_obj_anim_id, 0x02) != 0) return;
    if (ram(m, ram_partner) & 0x80) return;
    // The other of the two (the original: the partner, or Trevor when the partner leads).
    walker(m, 0x02, ram(m, uint16_t(ram_0039 + (ram(m, ram_player) ^ 0x01))));
}

// (enhancement) With Trevor not first of the two (game/randomizer.h), any
// two may walk the map: each walker gets its own art, the banks as loaded
// with its character's map sprites where it looks for them (Trevor's in the
// first bank, the others' in the second) and its palette's colors.
void walker_art(Machine& m, uint8_t x, uint8_t who) {
    if (who > 3 || obj(m, ram_obj_anim_id, x) == 0) return;
    SpriteArt& art = m.obj_art[x];
    static const uint16_t kBanks[8] = {ram_chr_bank_5120,      ram_chr_bank_5121,      ram_chr_bank_5122,
                                       ram_chr_bank_5123,      ram_chr_bank_5124_5128, ram_chr_bank_5125_____,
                                       ram_chr_bank_5126_512A, ram_chr_bank_5127_512B};
    for (int i = 0; i < 8; i++) art.banks[i] = ram(m, kBanks[i]);
    if (who == con_player_Trevor) art.banks[0] = con__chr_bank + 0x00;
    else art.banks[1] = m.read(uint16_t(lbl::tbl_A1F5_chr_bank + uint8_t(who + 1)));
    for (int i = 0; i < 16; i++) art.palette[i] = m.ppu.palette[0x10 + i];
    uint8_t slot = m.read(uint16_t(lbl::tbl_A419 + who)) & 0x03;
    uint16_t colors = who >= con_player_Grant ? uint16_t(lbl::tbl_A2D3_palette + (who << 2))
                                              : uint16_t(lbl::tbl_A2D3_palette + 0x20 + slot * 4);
    for (int i = 1; i < 4; i++) art.palette[slot * 4 + i] = m.read(uint16_t(colors + i));
    m.obj_art_frame[x] = m.frame_count + 1;
}

void walkers_art(Machine& m) {
    if (ram(m, ram_0039) == con_player_Trevor) return;   // (the original's banks do)
    walker_art(m, 0x01, ram(m, uint16_t(ram_0039 + ram(m, ram_player))));
    if (!(ram(m, ram_partner) & 0x80)) walker_art(m, 0x02, ram(m, uint16_t(ram_0039 + (ram(m, ram_player) ^ 0x01))));
}

// sub_A41D: a pixel a frame; gone at the far side.
void walk_across(Machine& m, uint8_t x) {
    if (obj(m, ram_obj_anim_id, x) == 0) return;
    uint8_t& px = obj(m, ram_obj_pos_X_lo, x);
    if (!(ram(m, ram_07ED) & 0x40)) {
        if (++px >= 0xFC) clear_object(m, x);
    } else {
        if (--px < 0x04) clear_object(m, x);
    }
}

// sub_A0D0: the walkers' frame.
void walkers_frame(Machine& m) {
    walkers_art(m);
    if (obj(m, ram_obj_anim_id, 0x01) != 0) {
        walk_across(m, 0x01);
        animate(m, 0x01);
        partner_follows(m);
    }
    if (ram(m, ram_partner) & 0x80) return;
    if (obj(m, ram_obj_anim_id, 0x02) == 0) return;
    walk_across(m, 0x02);
    animate(m, 0x02);
}

// ofs_030_9DFA_00: the map's screen, banks, palettes, objects and split.
void map_start(Machine& m) {
    ram(m, ram_for_2000) = 0xB0;
    ram(m, ram_screen_timer_hi) = 0;
    for (uint8_t x = 0; x < 8; x++) ram(m, uint16_t(ram_07EC + x)) = 0;
    far_call(m, 0x80, clear_some_stuff);   // sub_E795
    ram(m, ram_pause_ability_flag) = 0x01;   // forbid
    no_split(m);
    map_palettes(m);
    stop_sound(m);
    m.write(0x5105, 0x44);
    clear_nametables(m);
    clear_objects(m);
    uint8_t y = ram(m, ram_00A4_blk_data_index);
    ram(m, ram_07ED) = m.read(uint16_t(lbl::tbl_A48B + y));
    ram(m, ram_07F1) = ram(m, ram_07ED) & 0x1F;
    ram(m, ram_07EE) = m.read(uint16_t(lbl::tbl_A49C + y));
    map_chr_banks(m);
    map_sprite_colors(m);
    draw_map(m);
    map_irq(m);
    ram(m, ram_disable_rendering_timer) = 0x04;
    next_step(m);
}

// ofs_030_9E51_01: maps with a route to draw shake first (from piece 9 on
// map 2's way back); the others wait.
void map_route_start(Machine& m) {
    if (!(ram(m, ram_07ED) & 0x80)) {
        go_to_step(m, 0x03, 0x40);
        return;
    }
    ram(m, ram_screen_timer_hi) = 0;
    ram(m, ram_07EF) = map_kind(m) == 0x02 ? 0x00 : 0x09;
    timer(m) = 0;
    next_step(m);
}

// ofs_030_9E88_02: the route drawn a piece every 16 frames while the
// ground shakes, nine pieces (eighteen on map 2, then a pause).
void map_route(Machine& m) {
    if (ram(m, ram_screen_timer_hi) != 0) {   // bra_9EB6: the pause
        if (++ram(m, ram_screen_timer_hi) < 0x3D) return;
        timer(m) = 0x20;
        next_step(m);
        return;
    }
    if (--timer(m) == 0) {   // bra_9E7B
        ram(m, ram_for_2000) &= 0xFC;
        ram(m, ram_scroll_X) = 0;
        next_step(m);
        return;
    }
    shake(m);
    if (timer(m) >= 0xA0 || (timer(m) & 0x0F) != 0) return;
    route_piece(m, ram(m, ram_07EF));
    uint8_t piece = ++ram(m, ram_07EF);
    if (piece < 0x09) return;
    if (piece == 0x09) {
        timer(m) = 0x20;
        next_step(m);
        return;
    }
    if (piece >= 0x12) ram(m, ram_screen_timer_hi)++;
}

// ofs_030_9EC5_03: maps that scroll wait, then start the split's scroll (ram_0782-0784).
void map_scroll_wait(Machine& m) {
    if (!(ram(m, ram_07ED) & 0x20)) {
        go_to_step(m, 0x05, 0x40);
        return;
    }
    if (ram(m, ram_07F3) == 0) {
        if (--timer(m) != 0) return;
        timer(m) = 0x20;
        ram(m, ram_07F3)++;
        return;
    }
    if (--timer(m) != 0) return;
    ram(m, ram_0782) = 0x01;
    ram(m, ram_0783) = 0x80;
    ram(m, ram_0784) = 0x01;
    next_step(m);
}

// ofs_030_9EFF_04: the map scrolls by 128 lines, then its colors.
void map_scroll(Machine& m) {
    ram(m, ram_0784)++;
    if (--ram(m, ram_0783) != 0) return;
    ram(m, ram_0782)++;
    next_step(m);
    ram(m, ram_0783) = 0x80;
    timer(m) = 0x20;
    scrolled_map_colors(m);   // loc_A27F
    partner_colors(m);
}

// ofs_030_9F19_05: maps with a height (ram_07EE's top bits) scroll up to it.
void map_rise(Machine& m) {
    uint8_t top = ram(m, ram_07EE) & 0xF8;
    if (top == 0) return next_step(m);
    if (ram(m, ram_07F3) == 0) {
        if (!(ram(m, ram_07ED) & 0x20)) ram(m, ram_scroll_Y) = 0xEF;
        if (--timer(m) != 0) return;
        ram(m, ram_07F3)++;
        return;
    }
    uint8_t& y = ram(m, ram_scroll_Y);
    if (--y >= 0xF0) y -= 0x10;
    if (top < y) return;
    next_step(m);
}

// ofs_030_9F50_06: on the sea maps (6, 8) the ship appears (map 8: it sails, step 8).
void map_ship(Machine& m) {
    uint8_t kind = map_kind(m);
    if (kind != 0x06 && kind != 0x08) {
        go_to_step(m, 0x0A, 0x40);
        return;
    }
    ram(m, ram_screen_timer_hi) = 0;
    change_color(m, 0x17);
    map_objects(m, 0x06, 0x03);
    if (map_kind(m) == 0x08) {
        go_to_step(m, 0x08, 0x40);
        return;
    }
    timer(m) = 0x4F;
    next_step(m);
}

// ofs_030_9F91_07: the ship blinks in, then stays (map 6).
void map_ship_blinks_in(Machine& m) {
    blink(m, lbl::tbl_A0C6);
    if (--timer(m) != 0) return;
    objects_off(m);
    ship_on(m);
    go_to_step(m, 0x0A, 0x40);
}

// ofs_030_9FAC_08: the ship sails up and right to x $9A (map 8).
void map_ship_sails(Machine& m) {
    if (ram(m, ram_07F3) == 0) {
        if (--timer(m) != 0) return;
        ram(m, ram_07F3)++;
        return;
    }
    ship_on(m);
    const uint8_t x = 0x03;
    unsigned px = (obj(m, ram_obj_pos_X_lo, x) << 8 | obj(m, ram_obj_pos_X_fr, x)) + 0x0024;
    obj(m, ram_obj_pos_X_fr, x) = uint8_t(px);
    obj(m, ram_obj_pos_X_lo, x) = uint8_t(px >> 8);
    unsigned py = (obj(m, ram_obj_pos_Y_lo, x) << 8 | obj(m, ram_obj_pos_Y_fr, x)) + 0xFFF0;
    obj(m, ram_obj_pos_Y_fr, x) = uint8_t(py);
    obj(m, ram_obj_pos_Y_lo, x) = uint8_t(py >> 8);
    if (obj(m, ram_obj_pos_X_lo, x) < 0x9A) return;
    timer(m) = 0x4F;
    next_step(m);
}

// ofs_030_9FF0_09: the ship blinks out.
void map_ship_blinks_out(Machine& m) {
    blink(m, lbl::tbl_A0CB);
    if (--timer(m) != 0) return;
    obj(m, ram_obj_anim_id, 0x03) = 0;
    next_step(m);
    timer(m) = 0x40;
    change_color(m, 0x20);
}

// ofs_030_A008_0A: the map's objects (map ram_07F1's list), then the characters set off.
void map_objects_start(Machine& m) {
    if (ram(m, ram_07F3) == 0) {
        if (--timer(m) != 0) return;
        timer(m) = 0x20;
        ram(m, ram_07F3)++;
        map_objects(m, map_kind(m), 0x03);   // loc_A442
        return;
    }
    map_objects_frame(m);
    if (--timer(m) != 0) return;
    walker(m, 0x01, ram(m, uint16_t(ram_0039 + ram(m, ram_player))));   // sub_A3AD
    next_step(m);
}

// ofs_030_A028_0B: the characters walk across (a step's sound every 16
// frames); once gone, the fade out.
void map_walk(Machine& m) {
    map_objects_frame(m);
    walkers_frame(m);
    if ((++ram(m, ram_07F2) & 0x0F) == 0) play_sound(m, con_sfx_step);
    if ((obj(m, ram_obj_anim_id, 0x01) | obj(m, ram_obj_anim_id, 0x02)) != 0) return;
    ram(m, ram_00B4_t001_flag) = 0;
    ram(m, ram_00B5_brightness_timer) = 0x01;
    next_step(m);
}

// loc_A0F1: the next stage (tbl_A11D_blk_id), through gameplay state 1F.
void map_done(Machine& m) {
    no_split(m);
    ram(m, ram_for_5105) = 0x44;   // vertical nametable mapping
    ram(m, ram_for_2000) &= 0xFC;
    map_step(m) = 0;
    ram(m, ram_002A_script) = con_002A_1F;
    uint8_t y = uint8_t(ram(m, ram_00A4_blk_data_index) * 3);
    ram(m, ram_blk_id_hi) = m.read(uint16_t(lbl::tbl_A11D_blk_id + y));
    ram(m, ram_blk_id_lo) = m.read(uint16_t(lbl::tbl_A11D_blk_id + y + 1));
    ram(m, ram_blk_id_fr) = m.read(uint16_t(lbl::tbl_A11D_blk_id + y + 2));
}

// ofs_030_A050_0C: the fade out.
void map_fade(Machine& m) {
    map_objects_frame(m);
    ram(m, ram_0015_t001_copy_index_ppu_buffer) = ram(m, ram_index_ppu_buffer);
    write_map_palettes(m);
    brightness_step(m, false);
    if (ram(m, ram_00B4_t001_flag) == 0xFF) map_done(m);
}

}  // namespace

// loc_0x001DEB (gameplay state 17)
void map_screen(Machine& m) {
    using Step = void (*)(Machine&);
    static const Step kSteps[13] = {map_start,          map_route_start,     map_route,          map_scroll_wait,
                                    map_scroll,         map_rise,            map_ship,           map_ship_blinks_in,
                                    map_ship_sails,     map_ship_blinks_out, map_objects_start,  map_walk,
                                    map_fade};
    uint8_t k = map_step(m);
    if (k < 13) kSteps[k](m);
}

namespace {

// --- The path choice (main script 08) ----------------------------------------------------------

uint8_t& choice_step(Machine& m) { return ram(m, ram_0019_subscript); }
uint8_t which_choice(Machine& m) { return ram(m, ram_0780); }   // 0 Warakiya, 1 the Forest, 2 the third stage

// sub_A7B3 / sub_A7B9: the four path signs (slots from ram_0791) blink, or show.
void signs(Machine& m, uint8_t flags) {
    ram(m, ram_0007_t006_obj_flags) = flags;
    for (uint8_t y = 0; y < 4; y++) obj(m, ram_obj_flags, uint8_t(ram(m, uint16_t(ram_0791 + y)) + 1)) = flags;
}
void blink_signs(Machine& m) { signs(m, (ram(m, ram_frm_cnt) & 0x10) ? con_obj_flag_00 : con_obj_flag_not_visible); }
void show_signs(Machine& m) { signs(m, con_obj_flag_00); }

// sub_A7D5: the signs' flags (tbl_A826_road_fork), and which four blink
// by the character's height (ram_0791-0794).
void road_fork(Machine& m) {
    uint8_t row = uint8_t(which_choice(m) << 2);
    ram(m, ram_0007_t005) = row;
    set_pointer(m, ram_0008_t022_road_fork_data_pointer, word(m, uint16_t(lbl::tbl_A826_road_fork + row)));
    uint8_t x = 1;
    for (uint8_t y = 0;; y++) {
        uint8_t flags = at_pointer(m, ram_0008_t022_road_fork_data_pointer, y);
        if (flags == 0xFF) break;
        obj(m, ram_obj_flags, x++) = flags;
    }
    set_pointer(m, ram_0008_t023_road_fork_data_pointer, word(m, uint16_t(lbl::tbl_A826_road_fork + row + 2)));
    uint8_t y = ram(m, ram_plr_pos_Y_lo) >= at_pointer(m, ram_0008_t023_road_fork_data_pointer, 0) ? 0x03 : 0x01;
    set_pointer(m, ram_000A_t012_road_fork_data,
                uint16_t(at_pointer(m, ram_0008_t023_road_fork_data_pointer, y) |
                         at_pointer(m, ram_0008_t023_road_fork_data_pointer, uint8_t(y + 1)) << 8));
    for (y = 0; y < 4; y++) ram(m, uint16_t(ram_0791 + y)) = at_pointer(m, ram_000A_t012_road_fork_data, y);
}

// sub_A871: the signs as objects (tbl_ADD7: anim, x, y each; hidden).
void sign_objects(Machine& m) {
    set_pointer(m, ram_0008_t024_data, word(m, uint16_t(lbl::tbl_ADD7 + uint8_t(which_choice(m) << 1))));
    uint8_t x = 1, y = 0;
    for (;;) {
        uint8_t anim = at_pointer(m, ram_0008_t024_data, y);
        if (anim == 0xFF) return;
        obj(m, ram_obj_anim_id, x) = anim;
        obj(m, ram_obj_type, x) = con_obj_type_0C;
        obj(m, ram_obj_facing, x) = 0x01;   // facing left
        obj(m, ram_obj_flags, x) = con_obj_flag_not_visible;
        obj(m, ram_obj_pos_X_lo, x) = at_pointer(m, ram_0008_t024_data, ++y);
        obj(m, ram_obj_pos_Y_lo, x) = at_pointer(m, ram_0008_t024_data, ++y);
        y++;
        x++;
    }
}

// sub_A8AD: the character's palette, the signs' colors (tbl_A8C3_palette) over its end.
void choice_sprite_colors(Machine& m) {
    uint8_t bank = ram(m, ram_prg_bank);   // sub_0x03E726_write_partner_sprite_palette
    prg_bankswitch(m, 0x80);
    write_partner_sprite_palette(m);
    prg_bankswitch(m, bank);
    uint8_t x = ram(m, ram_index_ppu_buffer);
    for (uint8_t y = 0; y < 8; y++) buffer(m, x++ - 0x11) = m.read(uint16_t(lbl::tbl_A8C3_palette + y));
    ram(m, ram_000C_t004_colors_counter) = 0;
}

// ofs_029_A5D6_00
void choice_start(Machine& m) {
    stop_sound(m);
    clear_nametables(m);
    far_call(m, 0x80, enter_stage_state);   // sub_E78A
    uint8_t stage = ram(m, ram_blk_id_hi);
    ram(m, ram_0780) = stage == 0x00 ? 0 : stage == 0x02 ? 1 : 2;   // Warakiya, Forest of Madness
    choice_step(m)++;
}

// ofs_029_A5F3_01: the screen (static screen 0C of bank $98 and tbl_AE1F's
// runs), its banks (tbl_A63F), the theme "Destiny".
void choice_screen(Machine& m) {
    far_call(m, 0x80, player_chr_banks);   // sub_E73D
    for (uint8_t y = 0; y < 6; y++) ram(m, uint16_t(ram_chr_banks + 2 + y)) = m.read(uint16_t(lbl::tbl_A63F + y));
    write_ppu_data(m, con_98E4_18_bg_pal);
    write_ppu_data(m, con_98E4_3F00_0000);
    draw_screen(m, 0x98, con_EC77_0C);
    if (which_choice(m) != 0) write_ppu_data(m, con_98E4_17);
    set_pointer(m, ram_0008_t028_data, word(m, uint16_t(lbl::tbl_AE1F + uint8_t(which_choice(m) << 1))));
    write_runs(m);
    set_screen_timer(m, 0x0078);
    play_sound(m, con_music_destiny);
    choice_step(m)++;
}

// ofs_029_A645_02: two seconds.
void choice_wait(Machine& m) {
    if (decrease_screen_timer(m)) return;
    ram(m, ram_0781) = 0;
    ram(m, ram_0782) = 0x01;
    choice_step(m)++;
}

// ofs_029_A657_03: the background fades in (tbl_A69C_palette: 3 colors
// and how long, $FF ends).
void choice_fade_in(Machine& m) {
    if (--ram(m, ram_0782) != 0) return;
    uint8_t y = uint8_t(ram(m, ram_0781) << 2);
    if (m.read(uint16_t(lbl::tbl_A69C_palette + y)) == 0xFF) {
        ram(m, ram_0781) = 0;
        choice_step(m)++;
        return;
    }
    ram(m, ram_0007_t002) = y;
    write_ppu_data(m, con_98E4_18_bg_pal);
    uint8_t x = m.cpu.x;
    for (int i = 0; i < 3; i++) buffer(m, x - 0x0C + i) = m.read(uint16_t(lbl::tbl_A69C_palette + y + i));
    ram(m, ram_0782) = m.read(uint16_t(lbl::tbl_A69C_palette + y + 3));
    write_ppu_data(m, con_98E4_3F00_0000);
    ram(m, ram_0781)++;
}

// ofs_029_A6B1_04: the paths' runs (tbl_AE25), then the drop's scroll (tbl_A715).
void choice_paths(Machine& m) {
    if (next_runs(m, lbl::tbl_AE25, ram_000A_t013_data)) return;
    uint8_t y = uint8_t(which_choice(m) * 5);
    for (uint8_t i = 0; i < 5; i++) ram(m, uint16_t(ram_0783 + i)) = m.read(uint16_t(lbl::tbl_A715 + y + i));
    ram(m, ram_0788) = 0;
    ram(m, ram_0789) = 0;
    choice_step(m)++;
}

// ofs_029_A724_05: the view moves (x by -ram_0784.0783 a frame, y by
// ram_0786.0785) for ram_0787 frames; then the signs, colors, and the
// split (IRQ handler 19) with its scroll (ram_078A-078D).
void choice_drop(Machine& m) {
    ram(m, ram_0001_t024) = (ram(m, ram_0784) & 0x80) ? 0xFF : 0x00;
    ram(m, ram_0788) = sbc(m, ram(m, ram_0788), ram(m, ram_0783), true);
    ram(m, ram_scroll_X) = sbc(m, ram(m, ram_scroll_X), ram(m, ram_0784), m.cpu.c);
    ram(m, ram_0789) = uint8_t(ram(m, ram_0789) - ram(m, ram_0001_t024) - (m.cpu.c ? 0 : 1));
    ram(m, ram_0000_t097_base_nametable) = ram(m, ram_0789) & 0x01;
    ram(m, ram_for_2000) = uint8_t((ram(m, ram_for_2000) & 0xFE) | ram(m, ram_0000_t097_base_nametable));
    ram(m, ram_0789) = adc(m, ram(m, ram_0789), ram(m, ram_0785), false);
    ram(m, ram_scroll_Y) = uint8_t(ram(m, ram_scroll_Y) + ram(m, ram_0786) + (m.cpu.c ? 1 : 0));
    if (--ram(m, ram_0787) != 0) return;
    sign_objects(m);
    choice_sprite_colors(m);
    write_ppu_data(m, m.read(uint16_t(lbl::tbl_A7AA_background_palette + which_choice(m))));
    write_ppu_data(m, con_98E4_3F00_0000);
    set_irq(m, con_irq_19, 0x59);
    uint8_t y = uint8_t(which_choice(m) << 1);
    ram(m, ram_078D) = m.read(uint16_t(lbl::tbl_A7AD_ppu_address + y));
    ram(m, ram_078C) = m.read(uint16_t(lbl::tbl_A7AD_ppu_address + y + 1));
    ram(m, ram_078A) = 0;
    ram(m, ram_078B) = ram(m, ram_for_2000) | 0x01;
    ram(m, ram_0781) = 0;
    choice_step(m)++;
}

// ofs_029_A8CB_06: the lower half's runs (tbl_AE2B), the signs blinking.
void choice_lower_half(Machine& m) {
    blink_signs(m);
    if (next_runs(m, lbl::tbl_AE2B, ram_000A_t011_data)) return;
    ram(m, ram_0784) = m.read(uint16_t(lbl::tbl_A90D + which_choice(m)));
    ram(m, ram_0782) = 0x01;
    choice_step(m)++;
}

// ofs_029_A910_07: the split's scroll moves to 0; then the character comes.
void choice_split_scroll(Machine& m) {
    road_fork(m);
    ram(m, ram_0001_t023) = (ram(m, ram_0784) & 0x80) ? 0xFF : 0x00;
    ram(m, ram_078A) = sbc(m, ram(m, ram_078A), ram(m, ram_0784), true);
    ram(m, ram_0782) = uint8_t(ram(m, ram_0782) - ram(m, ram_0001_t023) - (m.cpu.c ? 0 : 1));
    ram(m, ram_0000_t06B) = ram(m, ram_0782) & 0x01;
    ram(m, ram_078B) = uint8_t((ram(m, ram_078B) & 0xFE) | ram(m, ram_0000_t06B));
    if (ram(m, ram_078A) != 0) return;
    ram(m, ram_plr_state) = con_path_sel_00;
    choice_step(m)++;
}

void path_select_character(Machine& m);

// ofs_029_A94B_08: the character moves; walking off the side picks the
// path (tbl_A9A5_blk_id by ram_0790), then the fade.
void choice_walk(Machine& m) {
    road_fork(m);
    uint8_t state = ram(m, ram_plr_state);
    if (state == con_path_sel_auto_walk_to_exit || state == con_path_sel_off_screen) show_signs(m);
    else blink_signs(m);
    path_select_character(m);
    if (ram(m, ram_plr_state) != con_path_sel_off_screen) return;
    set_pointer(m, ram_0008_t025_data, word(m, uint16_t(lbl::tbl_A9A5_blk_id + uint8_t(which_choice(m) << 1))));
    uint8_t y = uint8_t(ram(m, ram_0790) * 3);
    ram(m, ram_blk_id_hi) = at_pointer(m, ram_0008_t025_data, y);
    ram(m, ram_blk_id_lo) = at_pointer(m, ram_0008_t025_data, uint8_t(y + 1));
    ram(m, ram_blk_id_fr) = at_pointer(m, ram_0008_t025_data, uint8_t(y + 2));
    ram(m, ram_015B_se + 5) = 0x07;
    timer(m) = 0xB4;
    ram(m, ram_00B4_t001_flag) = 0;
    ram(m, ram_00B5_brightness_timer) = 0x01;
    choice_step(m)++;
}

// ofs_029_A9C0_09: three seconds, the last fading out.
void choice_fade_out(Machine& m) {
    if (--timer(m) == 0) {
        choice_step(m)++;
        return;
    }
    if (timer(m) >= 0x30 || ram(m, ram_00B4_t001_flag) == 0xFF) return;
    uint8_t index = ram(m, ram_index_ppu_buffer);
    write_ppu_data(m, m.read(uint16_t(lbl::tbl_A7AA_background_palette + which_choice(m))));
    choice_sprite_colors(m);
    ram(m, ram_0015_t001_copy_index_ppu_buffer) = index;
    brightness_step(m, false);
}

// ofs_029_A9EA_0A: into the chosen stage (Warakiya's choice refills health and hearts).
void choice_done(Machine& m) {
    clear_nametables(m);
    if (which_choice(m) == 0) default_hp_and_hearts(m);
    far_call(m, 0x80, enter_stage_state);      // sub_E78A
    far_call(m, 0x88, part_timer_and_spawn);   // sub_E68F
    ram(m, ram_main_script) = con_0018_gameplay;
    ram(m, ram_002A_script) = con_002A_00;
}

void choice_nothing(Machine&) {}   // ofs_029_AA04_0B_RTS

}  // namespace

// loc_0x0025C7 (main script 08)
void path_choice(Machine& m) {
    using Step = void (*)(Machine&);
    static const Step kSteps[13] = {choice_start,        choice_screen,     choice_wait,  choice_fade_in,
                                    choice_paths,        choice_drop,       choice_lower_half,
                                    choice_split_scroll, choice_walk,       choice_fade_out,
                                    choice_done,         choice_nothing,    choice_nothing};
    uint8_t k = choice_step(m);
    if (k < 13) kSteps[k](m);
}

namespace {

// --- The character at the path choice (ram_plr_state: con_path_sel_*) ---------------------------

// sub_ABCB: x by the speed.
void move_x(Machine& m) {
    ram(m, ram_plr_pos_X_fr) = adc(m, ram(m, ram_plr_pos_X_fr), ram(m, ram_plr_spd_X_fr), false);
    ram(m, ram_plr_pos_X_lo) = uint8_t(ram(m, ram_plr_pos_X_lo) + ram(m, ram_plr_spd_X_lo) + (m.cpu.c ? 1 : 0));
}

// loc_AB93: animation set `set` from its second sprite.
void walk_animation(Machine& m, uint8_t set) {
    ram(m, ram_05AA_plr) = set;
    ram(m, ram_plr_anim_cnt) = 0x02;
    ram(m, ram_plr_anim_timer) = 0x01;
}

// ofs_034_AA6B_00: the character's start (tbl_AADE: x, y, facing, speed,
// path; Grant 4 lower) walking in, the stairs (tbl_AD96_stairs_data).
void path_start(Machine& m) {
    ram(m, ram_plr_type) = m.read(uint16_t(lbl::tbl_AADA + ram(m, ram_plr_id)));
    ram(m, ram_plr_anim_id) = 0x02;
    ram(m, ram_0000_t06A) = uint8_t(which_choice(m) << 1);
    uint16_t at = uint16_t(lbl::tbl_AADE + uint8_t(uint8_t(which_choice(m) << 2) + ram(m, ram_0000_t06A)));
    ram(m, ram_plr_pos_X_lo) = m.read(at);
    uint8_t y = m.read(uint16_t(at + 1));
    m.cpu.x = ram(m, ram_plr_id);
    if (m.cpu.x == con_player_Grant) y = uint8_t(y + 0x04);
    ram(m, ram_plr_pos_Y_lo) = y;
    ram(m, ram_plr_facing) = m.read(uint16_t(at + 2));
    ram(m, ram_plr_spd_X_lo) = m.read(uint16_t(at + 3));
    ram(m, ram_plr_spd_X_fr) = m.read(uint16_t(at + 4));
    ram(m, ram_0790) = m.read(uint16_t(at + 5));
    ram(m, ram_0787) = 0x44;
    ram(m, ram_blk_scroll_type) = 0;   // horizontal
    ram(m, ram_cam_pos_lo) = 0;
    ram(m, ram_cam_pos_hi) = 0;
    uint8_t row = uint8_t(which_choice(m) << 1);
    ram(m, ram_data_stairs) = m.read(uint16_t(lbl::tbl_AD96_stairs_data + row));
    ram(m, ram_data_stairs + 1) = m.read(uint16_t(lbl::tbl_AD96_stairs_data + row + 1));
    prepare_player_animation(m, 0x00);
    ram(m, ram_plr_state) += 2;   // con_path_sel_auto_walk_out_of_screen
}

// ofs_034_AAF0_02 / _10: walking by itself (a step's sound every 16
// frames) until ram_0787 runs out or the screen's edge.
void path_auto_walk(Machine& m) {
    if ((ram(m, ram_frm_cnt) & 0x0F) == 0) play_sound(m, con_sfx_step);
    animate_player(m);
    move_x(m);
    uint8_t x = ram(m, ram_plr_pos_X_lo);
    if (x < 0xFE && x >= 0x02 && --ram(m, ram_0787) != 0) return;
    ram(m, ram_plr_anim_id) = 0;
    ram(m, ram_plr_state) += 2;   // idle on the ground, or off the screen
}

// ofs_034_AB2A_04: standing: left/right walk, up/down take stairs here.
void path_idle(Machine& m) {
    uint8_t hold = ram(m, ram_btn_hold);
    if (hold & con_btn_Right || hold & con_btn_Left) {   // bra_ABA6_set_facing
        ram(m, ram_plr_facing) = (hold & con_btn_Right) ? 0x00 : 0x01;
        ram(m, ram_plr_spd_X_lo) = 0;
        ram(m, ram_plr_spd_X_fr) = 0;
        ram(m, ram_plr_state) = con_path_sel_move_on_ground;
        walk_animation(m, 0x00);
        return;
    }
    bool down = hold & con_btn_Down;
    if (down || hold & con_btn_Up) {
        // sub_E6D4 / sub_E6DF
        if (far_call(m, 0x8E, [down](Machine& mm) { return find_stairs(mm, down ? 0x01 : 0x00); })) {
            // bra_AB58: onto the stairs ($0A-$0D: how they lie)
            ram(m, ram_05C1_plr) = down ? 0x00 : 0x01;
            uint8_t facing = down ? 0x01 : 0x00, side = 0;
            if (ram(m, ram_000A_t01F) & 0x80) {
                facing ^= 0x01;
                side = 0x01;   // facing left
            }
            ram(m, ram_05EF_plr) = side;
            ram(m, ram_plr_facing) = facing;
            ram(m, ram_061D_plr) = ram(m, ram_000B_t006);
            ram(m, ram_plr_config) = (ram(m, ram_000B_t006) & 0x80) ? 0x01 : 0x00;
            bool left = ram(m, ram_000D_t003_where_are_stairs) != 0;
            ram(m, ram_plr_spd_X_fr) = 0x00;
            ram(m, ram_plr_spd_X_lo) = left ? 0xFF : 0x01;
            ram(m, ram_plr_state) = con_path_sel_move_towards_stairs;
            walk_animation(m, 0x00);
            return;
        }
    }
    ram(m, ram_plr_anim_id) = 0x02;   // bra_AB38
}

// sub_AC28: the walkable stretch of path ram_0790 (tbl_ADAE: left, right at 1, 2).
void path_limits(Machine& m) {
    set_pointer(m, ram_0008_t026_data, word(m, uint16_t(lbl::tbl_ADAE + uint8_t(which_choice(m) << 1))));
    uint8_t y = uint8_t(ram(m, ram_0790) << 1);
    set_pointer(m, ram_000A_t003_data,
                uint16_t(at_pointer(m, ram_0008_t026_data, y) | at_pointer(m, ram_0008_t026_data, uint8_t(y + 1)) << 8));
}

// ofs_034_ABBB_06: walking while left or right is held, to the path's ends.
void path_walk(Machine& m) {
    uint8_t hold = ram(m, ram_btn_hold);
    if (!(hold & (con_btn_Right | con_btn_Left))) {
        ram(m, ram_plr_state) = con_path_sel_idle_on_ground;
        animate_player(m);
        move_x(m);
        return;
    }
    uint16_t speed = 0x0000;
    if (hold & con_btn_Right) {
        ram(m, ram_plr_facing) = 0x00;
        path_limits(m);
        if (at_pointer(m, ram_000A_t003_data, 2) >= ram(m, ram_plr_pos_X_lo)) speed = 0x0100;
    } else {
        ram(m, ram_plr_facing) = 0x01;   // facing left
        path_limits(m);
        if (at_pointer(m, ram_000A_t003_data, 1) < ram(m, ram_plr_pos_X_lo)) speed = 0xFF00;
    }
    ram(m, ram_plr_spd_X_fr) = uint8_t(speed);
    ram(m, ram_plr_spd_X_lo) = uint8_t(speed >> 8);
    ram(m, ram_plr_spd_Y_lo) = 0;
    ram(m, ram_plr_spd_Y_fr) = 0;
    animate_player(m);
    move_x(m);
}

// sub_AC46: a landing at the character's height (within 3; tbl_AD9C:
// height, path)? C set, A the path, X the height.
bool landing(Machine& m) {
    set_pointer(m, ram_0008_t027_data, word(m, uint16_t(lbl::tbl_AD9C + uint8_t(which_choice(m) << 1))));
    for (uint8_t y = 0;; y = uint8_t(y + 2)) {
        uint8_t height = at_pointer(m, ram_0008_t027_data, y);
        if (height == 0xFF) {
            return false;
        }
        ram(m, ram_0000_t069) = height;
        if (ram(m, ram_plr_id) == con_player_Grant) ram(m, ram_0000_t069) = uint8_t(height + 4);
        uint8_t h = ram(m, ram_0000_t069), py = ram(m, ram_plr_pos_Y_lo);
        uint8_t distance = h >= py ? uint8_t(h - py) : uint8_t(py - h);
        if (distance < 0x04) {
            m.cpu.x = h;
            m.cpu.a = at_pointer(m, ram_0008_t027_data, uint8_t(y + 1));
            return true;
        }
    }
}

// ofs_034_AC89_08: to the stairs' foot.
void path_to_stairs(Machine& m) {
    if (ram(m, ram_061D_plr) == 0) {
        ram(m, ram_plr_state) = con_path_sel_attach_to_stairs;
        return;
    }
    ram(m, ram_061D_plr)--;
    animate_player(m);
    move_x(m);
}

// loc_AD36 and its ways in: a step up or down (the fixed bank's far calls
// sub_E6F5 / sub_E700) or sideways (sub_E70B: the frame, the speeds).
void stairs_step(Machine& m, bool up) {
    far_call(m, 0x9C, [up](Machine& mm) { step_up_or_down(mm, up); });
    ram(m, ram_plr_state) = con_path_sel_move_on_stairs;
}
void step_sideways(Machine& m, uint8_t frame, uint8_t y) {
    far_call(m, 0x9C, [frame, y](Machine& mm) { stair_step(mm, frame, y); });
    ram(m, ram_plr_state) = con_path_sel_move_on_stairs;
}

// ofs_034_AC9D_0A: the first step, the way it was taken.
void path_attach(Machine& m) { stairs_step(m, ram(m, ram_05C1_plr) != 0); }

// ofs_034_ACA8_0C: standing on stairs: the d-pad steps.
void path_idle_on_stairs(Machine& m) {
    uint8_t hold = ram(m, ram_btn_hold);
    bool slope_left = ram(m, ram_05EF_plr) != 0;
    if (hold & con_btn_Right) {
        ram(m, ram_plr_facing) = 0x00;
        return slope_left ? step_sideways(m, 0x00, 0x00) : step_sideways(m, 0x02, 0x08);
    }
    if (hold & con_btn_Left) {
        ram(m, ram_plr_facing) = 0x01;
        return slope_left ? step_sideways(m, 0x02, 0x0C) : step_sideways(m, 0x00, 0x04);
    }
    if (hold & con_btn_Down) return stairs_step(m, false);
    if (hold & con_btn_Up) return stairs_step(m, true);
}

// ofs_034_ACEA_0E: a step's movement; at its end, a landing, or standing on the stairs.
void path_move_on_stairs(Machine& m) {
    move_x(m);
    ram(m, ram_plr_pos_Y_fr) = adc(m, ram(m, ram_plr_pos_Y_fr), ram(m, ram_plr_spd_Y_fr), false);
    ram(m, ram_plr_pos_Y_lo) = uint8_t(ram(m, ram_plr_pos_Y_lo) + ram(m, ram_plr_spd_Y_lo) + (m.cpu.c ? 1 : 0));
    if (ram(m, ram_061D_plr) != 0) {
        ram(m, ram_061D_plr)--;
        if (ram(m, ram_plr_anim_timer) != 0) {
            ram(m, ram_plr_anim_timer)--;
            return;
        }
        far_call(m, 0x9C, climb_frame);   // sub_E6EA
        return;
    }
    ram(m, ram_plr_pos_X_fr) = 0;
    ram(m, ram_plr_pos_Y_fr) = 0;
    if (landing(m)) {
        ram(m, ram_0790) = m.cpu.a;
        ram(m, ram_plr_pos_Y_lo) = m.cpu.x;
        ram(m, ram_plr_state) = con_path_sel_idle_on_ground;
        return;
    }
    ram(m, ram_plr_state) = con_path_sel_idle_on_stairs;
}

// sub_AA05: past the screen's sides (tbl_AA61), the character walks off by
// itself (tbl_AA67_spd_X); then its state's routine.
void path_select_character(Machine& m) {
    uint8_t state = ram(m, ram_plr_state);
    if (state != con_path_sel_00 && state != con_path_sel_auto_walk_out_of_screen && state != con_path_sel_auto_walk_to_exit) {
        uint8_t y = uint8_t(which_choice(m) << 1), x = ram(m, ram_plr_pos_X_lo);
        bool inside = x >= m.read(uint16_t(lbl::tbl_AA61 + y)) && x < m.read(uint16_t(lbl::tbl_AA61 + y + 1));
        if (!inside) {   // bra_AA26
            y = uint8_t(ram(m, ram_plr_facing) << 1);
            ram(m, ram_plr_spd_X_lo) = m.read(uint16_t(lbl::tbl_AA67_spd_X + y));
            ram(m, ram_plr_spd_X_fr) = m.read(uint16_t(lbl::tbl_AA67_spd_X + y + 1));
            ram(m, ram_plr_state) = con_path_sel_auto_walk_to_exit;
            ram(m, ram_0787) = 0x58;
            prepare_player_animation(m, 0x00);
        }
    }
    state = ram(m, ram_plr_state);
    switch (state) {
        case con_path_sel_00: return path_start(m);
        case con_path_sel_auto_walk_out_of_screen:
        case con_path_sel_auto_walk_to_exit: return path_auto_walk(m);
        case con_path_sel_idle_on_ground: return path_idle(m);
        case con_path_sel_move_on_ground: return path_walk(m);
        case con_path_sel_move_towards_stairs: return path_to_stairs(m);
        case con_path_sel_attach_to_stairs: return path_attach(m);
        case con_path_sel_idle_on_stairs: return path_idle_on_stairs(m);
        case con_path_sel_move_on_stairs: return path_move_on_stairs(m);
        default: return;   // con_path_sel_off_screen
    }
}

}  // namespace

}  // namespace game
