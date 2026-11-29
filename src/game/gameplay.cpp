// The gameplay state (ram_main_script = con_0018_gameplay), rewritten from
// bank_FF.asm $F384-$FB68.
//
// Gameplay runs its own state machine in ram_002A_script (con_002A_*): load
// a block, draw its screen, then play it frame by frame; doors, stage intros
// and partner scenes are states of their own, two of them with sub-states in
// ram_006B_subscript. Loading and drawing take several frames, with
// rendering off (ram_disable_rendering_timer).
//
// The work itself is elsewhere (the player, the objects, the level engine's
// scrolling and drawing, the HUD); the states here say what runs, in what
// order, and with which bank mapped: the routines read their tables through
// the bank at $8000, so the bank switches stay as the original makes them.
#include "game/gameplay.h"

#include <stdexcept>

#include "game/bank80.h"
#include "game/coop.h"
#include "game/fixed_bank.h"
#include "game/kernel.h"
#include "game/level_engine.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/player.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "game/stage_clear.h"
#include "names/val.h"

namespace game {

namespace {

uint8_t& script(Machine& m) { return m.ram[ram_002A_script]; }
uint8_t& subscript(Machine& m) { return m.ram[ram_006B_subscript]; }

void rendering_off(Machine& m) { m.ram[ram_disable_rendering_timer] = 2; }

// sub_F753 / F757 / F75B / F75F: $5105 nametable mapping for the next frame.
constexpr uint8_t kMappingFill = 0xFF;       // single screen, fill mode
constexpr uint8_t kMappingE4 = 0xE4;
constexpr uint8_t kMappingD8 = 0xD8;
constexpr uint8_t kMappingVertical = 0x44;
void set_nametable_mapping(Machine& m, uint8_t mapping) {
    m.ram[ram_for_5105] = mapping;
}

// sub_F683_pause_and_unpause: Start pauses (with con_sfx_4D) and unpauses,
// unless pausing is forbidden right now.
void pause_and_unpause(Machine& m) {
    if (m.ram[ram_for_5105] == 0xFF) return;
    if (m.ram[ram_001E_useless_00] | m.ram[ram_pause_ability_flag] | m.ram[ram_disable_rendering_timer] |
        m.ram[ram_stopwatch_flag])
        return;
    if (!m.ram[ram_pause_flag]) {
        if (!(m.ram[ram_copy_btn_press] & con_btn_Start)) return;
        m.ram[ram_pause_flag] = 1;
        play_sound(m, con_sfx_4D);
        return;
    }
    if (script(m) == con_002A_0A) {
        prg_bankswitch(m, 0x80);
        update_palettes(m);
    }
    if (m.ram[ram_copy_btn_press] & con_btn_Start) m.ram[ram_pause_flag] = 0;
}

// sub_F55D_try_to_swap_players: Select swaps Trevor and the partner when the
// game allows it. True if the swap started (the frame stops there).
bool try_to_swap_players(Machine& m) {
    if (m.ram[ram_pause_ability_flag] != 0) return false;
    if (!(m.ram[ram_btn_press] & con_btn_Select)) return false;
    prg_bankswitch(m, 0x88);
    if (special_object(m)) return false;
    if (script(m) == con_002A_1B) return false;
    prg_bankswitch(m, 0x88);
    if (!try_to_swap(m)) return false;
    prg_bankswitch(m, 0x94);
    objects::clear_items(m);
    return true;
}

bool player_dying(Machine& m) { return (m.ram[ram_00BF_death_script] | m.ram[ram_plr_state]) & 0x80; }

// The HUD's and the player's part of a frame.
void hud_and_player(Machine& m) {
    prg_bankswitch(m, 0x80);
    hud_frame(m);
    prg_bankswitch(m, 0x9C);
    player_frame(m);
}

// The objects' part of a gameplay frame: special slots, enemies, items.
void run_objects(Machine& m) {
    prg_bankswitch(m, 0x84);
    objects::run_hidden_blocks(m);
    prg_bankswitch(m, 0x94);
    objects::load_spawners_scrolling(m);
    objects::object_frame(m);   // sub_FDE3 (switches to bank $96 itself)
    prg_bankswitch(m, 0x84);
    objects::load_level_objects_scrolling(m);
    objects::run_level_objects(m);   // sub_0x00801C (bank $84 is mapped)
}

// ofs_001_F516_03: a frame of play in a horizontal block.
void play_frame(Machine& m) {
    if (try_to_swap_players(m)) return;
    hud_and_player(m);
    if (m.tweaks.coop) coop::player2_frame(m);   // (couch co-op: player 2 on pad 2)
    if (player_dying(m)) return;
    if (m.ram[ram_0078_flag] == 0) horizontal_scrolling(m);
    if (m.tweaks.coop) coop::scroll(m);
    run_objects(m);
}

// ofs_001_F5BE_05: a frame of play in a vertical block.
void play_frame_vertical(Machine& m) {
    if (try_to_swap_players(m)) return;
    hud_and_player(m);
    if (player_dying(m)) return;
    vertical_scrolling(m);
    prg_bankswitch(m, 0x9C);
    ride_auto_scroll(m);
    prg_bankswitch(m, 0x84);
    objects::run_hidden_blocks(m);
    objects::object_frame(m);   // sub_FDE3 (switches to bank $96 itself)
    prg_bankswitch(m, 0x94);
    objects::load_spawners_vertical_scrolling(m);
    prg_bankswitch(m, 0x84);
    objects::load_level_objects_vertical_scrolling(m);
    objects::run_level_objects(m);   // sub_0x00801C (bank $84 is mapped)
}

// bra_F7E4 (the second half of ofs_001_F7BC_16).
void play_frame_without_player(Machine& m) {
    if (player_dying(m)) return;
    if (m.ram[ram_0078_flag] == 0) horizontal_scrolling(m);
    prg_bankswitch(m, 0x80);
    rising_line(m);
    run_objects(m);
}

// Shared by the block loaders: the block's data, camera and stairs.
void load_block_data(Machine& m, bool dpcm_bank, bool centered) {
    set_nametable_mapping(m, kMappingFill);
    if (dpcm_bank) map_dpcm_bank(m, kBankDpcm2);
    room_look(m);
    load_room(m);
    prg_bankswitch(m, 0x9C);
    camera_to_room_end(m);
    place_after_stairs(m);
    if (centered) center_camera(m);
    place_camera(m);
    prg_bankswitch(m, 0x8E);
    stairs_pointer(m);
}

// loc_F483 / loc_F486: the first frame of drawing a screen.
void start_drawing(Machine& m, uint8_t mapping) {
    set_nametable_mapping(m, mapping);
    prg_bankswitch(m, 0x80);
    prepare_hud_info(m);
    m.ram[ram_008D_flag]++;
}

// sub_F4D4.
void start_stage_music(Machine& m) {
    prg_bankswitch(m, 0x9C);
    stage_music(m);
}

// loc_F6F7.
void reset_for_redraw(Machine& m) {
    set_nametable_mapping(m, kMappingE4);
    m.ram[ram_00C9_counter] = 0;
    rendering_off(m);
}

// The player walks up into the next screen (stage intros).
void walk_up(Machine& m) {
    m.ram[ram_btn_hold] = con_btn_Up;
    m.ram[ram_btn_press] = con_btn_Up;
    with_bank(m, 0x9C, player_frame);   // sub_E6C5
}

// --- ram_002A_script states --------------------------------------------------------

// 00: ofs_001_F3F0.
void clear_screen(Machine& m) {
    clear_nametables(m);
    script(m)++;
}

// loc_F425: start drawing the block (vertical blocks go to state 04).
void block_loaded(Machine& m) {
    if (m.ram[ram_blk_scroll_type] & 0x80) {
        m.ram[ram_00B6] = 0;   // sub_CD7B
        draw_from_behind(m, 0x10);
        m.ram[ram_008D_flag] = 0;
        script(m) = con_002A_04;
        return;
    }
    draw_from_behind(m, 0x0C);
    m.ram[ram_008D_flag] = 0;
    script(m)++;
}

// 01: ofs_001_F3F6: loads the block. Some blocks start with a scene
// (ram_007D: $10 elevator-like scene to state 09, $40, $70 to state 13).
void load_block(Machine& m) {
    load_block_data(m, true, true);
    prg_bankswitch(m, 0x80);
    if (!room_effect(m)) {
        block_loaded(m);
        return;
    }
    switch (m.ram[ram_007D] & 0xF0) {
    case 0x10:
        rendering_off(m);
        draw_from_behind(m, 0x0C);
        set_nametable_mapping(m, kMappingE4);
        m.ram[ram_0064_timer] = 0;
        script(m) = con_002A_09;
        return;
    case 0x40:
        m.ram[ram_0780] = 0;
        m.ram[ram_0781] = 1;
        block_loaded(m);
        return;
    case 0x70:
        script(m) = con_002A_13;
        return;
    default:
        block_loaded(m);
        return;
    }
}

// 02: ofs_001_F47B: draws a horizontal block's screen over several frames.
void draw_block(Machine& m) {
    rendering_off(m);
    if (m.ram[ram_008D_flag] == 0) {
        start_drawing(m, kMappingE4);
        return;
    }
    if (!draw_whole_column(m)) return;   // not done yet
    m.ram[ram_disable_rendering_timer] = 0;
    horizontal_room(m);
    spawn_and_load(m);
    start_stage_music(m);
    switch (m.ram[ram_007D] & 0xF0) {
    case 0x10:
        prg_bankswitch(m, 0x80);
        effect_irq_02(m);
        script(m) = con_002A_0A;
        return;
    case 0x20:
        script(m) = con_002A_0F;
        return;
    case 0x30:
        prg_bankswitch(m, 0x80);
        effect_irq(m);
        script(m)++;
        return;
    default:
        script(m)++;
        return;
    }
}

// 04: ofs_001_F58D: draws a vertical block's screen.
void draw_vertical_block(Machine& m) {
    rendering_off(m);
    if (m.ram[ram_008D_flag] == 0) {
        start_drawing(m, kMappingD8);
        return;
    }
    if (!draw_band(m)) return;
    m.ram[ram_disable_rendering_timer] = 0;
    start_stage_music(m);
    vertical_room(m);
    prg_bankswitch(m, 0x94);
    objects::load_spawners_vertical(m);
    prg_bankswitch(m, 0x84);
    objects::load_level_objects_vertical(m);
    script(m)++;
}

// 06: ofs_001_F609.
void state_06(Machine& m) {
    rendering_off(m);
    map_dpcm_bank(m, kBankDpcm2);
    next_part(m);
    script(m) = con_002A_07;
}

// 07: ofs_001_F618: back to loading a block.
void state_07(Machine& m) {
    rendering_off(m);
    far_call(m, 0x80, enter_room_state);   // sub_E7A0
    set_nametable_mapping(m, kMappingVertical);
    blank_2780(m);
    script(m) = con_002A_01;
}

// 0A: ofs_001_F506.
void state_0A(Machine& m) {
    prg_bankswitch(m, 0x98);
    wave_offsets(m);
    prg_bankswitch(m, 0x9C);
    behind_background(m);
    play_frame(m);
}

// 0F: ofs_001_F4DC.
void state_0F(Machine& m) {
    prg_bankswitch(m, 0x80);
    if (on_effect_stairs(m)) {
        script(m) = con_002A_10;
        subscript(m) = 0;
        return;
    }
    play_frame(m);
}

// 11: ofs_001_F633: partner scenes (ram_07EC: 0 meeting, 1-3 the scene).
void partner_scene(Machine& m) {
    prg_bankswitch(m, 0x82);
    uint8_t step = m.ram[ram_07EC];
    if (step == 0) {
        stage_tally(m);
        if (m.ram[ram_07EC] != 0) return;
        if ((m.ram[ram_07ED] & 0x7F) >= 0x0C) return;
        prg_bankswitch(m, 0x80);
        hud_frame(m);
        return;
    }
    if (step <= 3) {
        if (step == 1)
            stage_fade_out(m);
        else if (step == 2)
            stage_meet(m);
        else
            partner_scene_step(m);
    } else {
        m.cpu.x = uint8_t(step - 3);
    }
    if (m.ram[ram_07EE] != 0) {
        m.ram[ram_07ED] = 0;
        m.ram[ram_07EE] = 0;
        m.ram[ram_07EC]++;
        return;
    }
    scene_objects(m);
}

// 13: ofs_001_F6EE.
void state_13(Machine& m) {
    m.ram[ram_blk_id_lo] = 3;
    far_call(m, 0x88, part_timer_and_spawn);   // sub_E68F
    script(m)++;
    reset_for_redraw(m);
}

// 14: ofs_001_F718: loads a block once the floor has crumbled.
void state_14(Machine& m) {
    prg_bankswitch(m, 0x80);
    if (!crumble_metatiles(m)) {
        rendering_off(m);
        return;
    }
    load_block_data(m, false, false);
    prg_bankswitch(m, 0x80);
    room_effect(m);
    draw_from_behind(m, 0x0C);
    m.ram[ram_008D_flag] = 0;
    script(m)++;
}

// 15: ofs_001_F778: draws the screen; the first time, starts con_music_pressure.
void state_15(Machine& m) {
    rendering_off(m);
    if (m.ram[ram_008D_flag] == 0) {
        start_drawing(m, kMappingE4);
        return;
    }
    if (!draw_whole_column(m)) return;
    m.ram[ram_disable_rendering_timer] = 0;
    rising_line_room(m);
    spawn_and_load(m);
    player_and_icons(m, con_obj_flag_00);
    if (m.ram[ram_0074_flag] == 0) {
        m.ram[ram_0074_flag]++;
        play_sound(m, con_music_pressure);
    }
    script(m)++;
}

// 16: ofs_001_F7BC.
void state_16(Machine& m) {
    prg_bankswitch(m, 0x80);
    if (on_effect_stairs(m)) {
        script(m) = con_002A_10;
        subscript(m) = 8;
        return;
    }
    if (try_to_swap_players(m)) return;
    hud_and_player(m);
    play_frame_without_player(m);
}

// 1B: ofs_001_F4EF: waits ram_00C7_timer frames, then vanish_end each frame.
void state_1B(Machine& m) {
    if (m.ram[ram_00C7_timer] != 0) {
        if (--m.ram[ram_00C7_timer] != 0) {
            play_frame(m);
            return;
        }
        subscript(m) = 0;
    }
    prg_bankswitch(m, 0x80);
    vanish_end(m);
    play_frame(m);
}

// 1C: ofs_001_F6CF.
void state_1C(Machine& m) {
    subscript(m) = 0;
    map_dpcm_bank(m, kBankDpcm2);
    script(m)++;
}

// 1F: ofs_001_F3D1.
void state_1F(Machine& m) {
    rendering_off(m);
    prg_bankswitch(m, 0x80);
    restart_room(m);
    far_call(m, 0x88, part_timer_and_spawn);   // loc_E68F
}

// --- 10: ofs_001_F836: stage intro (ram_006B_subscript) ----------------------

void intro_prepare(Machine& m) {   // 00, 08: ofs_002_F85B
    set_pausing(m, false);
    clear_all_objects(m);
    subscript(m)++;
}

void intro_walk(Machine& m) {   // 01, 09: ofs_002_F870 / F864
    walk_up(m);
    horizontal_scrolling(m);
}

void intro_clear(Machine& m) {   // 02, 0A: ofs_002_F87C
    rendering_off(m);
    next_part(m);
    subscript(m)++;
}

void intro_reset(Machine& m) {   // 03, 0B: ofs_002_F886
    rendering_off(m);
    clear_taken_marks(m);
    prg_bankswitch(m, 0x80);
    clear_stopwatch(m);
    far_call(m, 0x80, enter_room_state);   // sub_E7A0
    set_pausing(m, false);
    subscript(m)++;
}

void intro_load(Machine& m) {   // 04: ofs_002_F89E
    load_block_data(m, false, true);
    prg_bankswitch(m, 0x80);
    room_effect(m);
    draw_from_behind(m, 0x0C);
    m.ram[ram_008D_flag] = 0;
    subscript(m)++;
}

void intro_draw(Machine& m) {   // 05: ofs_002_F8D2: also sets up the HUD split
    rendering_off(m);
    if (m.ram[ram_008D_flag] == 0) {
        start_drawing(m, kMappingE4);
        return;
    }
    if (!draw_whole_column(m)) return;
    m.ram[ram_disable_rendering_timer] = 0;
    horizontal_room(m);
    const uint8_t second = m.ram[ram_blk_id_hi] == 0x0C ? 0xCE : 0xBE;   // Main Hall: lower split
    set_irq(m, con_irq_10, 0x2E, second);
    spawn_and_load(m);
    subscript(m)++;
}

void intro_walk_in(Machine& m) {   // 06: ofs_002_F903: until the player stands
    walk_up(m);
    horizontal_scrolling(m);
    run_objects(m);
    if (m.ram[ram_plr_state] != con_plr_state_idle_on_ground) return;
    m.ram[ram_next_irq_handler] = con_irq_12;
    subscript(m)++;
}

void intro_done(Machine& m) {   // 07: ofs_002_F940
    set_pausing(m, true);
    horizontal_room(m);
    script(m) = con_002A_03;
}

void intro_0C(Machine& m) {   // ofs_002_F6E1
    subscript(m)++;
    m.ram[ram_cam_pos_hi] = 3;
    m.ram[ram_cam_pos_lo] = 0;
    reset_for_redraw(m);
}

// ofs_002_F703 / F768: run state 14 / 15 without leaving state 10; move on
// to the next intro step when they would have.
void intro_0D(Machine& m) {
    uint8_t s = script(m);
    state_14(m);
    if (s != script(m)) {
        subscript(m)++;
        m.ram[ram_plr_pos_X_lo] = 0x80;
    }
    script(m) = s;
}
void intro_0E(Machine& m) {
    uint8_t s = script(m);
    state_15(m);
    if (s != script(m)) subscript(m)++;
    script(m) = s;
}

void intro_0F(Machine& m) {   // ofs_002_F7A4
    walk_up(m);
    if (m.ram[ram_plr_state] != con_plr_state_idle_on_ground) {
        play_frame_without_player(m);
        return;
    }
    set_pausing(m, true);
    script(m) = con_002A_16;
}

void stage_intro(Machine& m) {
    using Step = void (*)(Machine&);
    static constexpr Step kSteps[16] = {
        intro_prepare, intro_walk,    intro_clear,   intro_reset,  intro_load, intro_draw,
        intro_walk_in, intro_done,    intro_prepare, intro_walk,   intro_clear, intro_reset,
        intro_0C,      intro_0D,      intro_0E,      intro_0F,
    };
    uint8_t step = subscript(m);
    if (step >= 16) throw std::runtime_error("stage_intro: subscript past the table (never in the original)");
    kSteps[step](m);
}

// --- 08: ofs_001_F94B_08_go_through_door (ram_006B_subscript) ---------------------

uint8_t direction(Machine& m) { return m.ram[ram_camera_movement_direction]; }   // 0 left, 1 right

// 00: the next block: print its number, load its data.
void door_prepare_next_block(Machine& m) {
    m.ram[ram_blk_id_lo]++;
    far_call(m, 0x80, clear_some_stuff);   // sub_E795_clear_some_stuff
    set_pausing(m, false);
    prg_bankswitch(m, 0x80);
    print_blk_number(m);
    m.ram[ram_plr_flags] = con_obj_flag_00;
    load_room(m);
    place_camera(m);
    prg_bankswitch(m, 0x8E);
    stairs_pointer(m);
    first_section(m);
    prg_bankswitch(m, 0x80);
    room_effect(m);
    if ((m.ram[ram_007D] & 0xF0) == 0x30) {
        prg_bankswitch(m, 0x80);
        effect_irq(m);
    }
    subscript(m)++;
}

// 01, 07: draw the screen ahead while scrolling towards the door.
void door_draw_ahead(Machine& m) {
    if (draw_half_column(m)) subscript(m)++;
    else if (direction(m) != 0) return;
    if (direction(m) != 0) return;
    if (m.ram[ram_drawing_ahead] == 6) m.ram[ram_section_ahead] -= 2;
}

// 02, 08: scroll one pixel per frame (the player stays put on screen) until
// the camera reaches a 128-pixel boundary.
void door_scroll(Machine& m) {
    if (direction(m) != 0) {
        m.ram[ram_plr_pos_X_lo]--;
        camera_right(m);
    } else {
        m.ram[ram_plr_pos_X_lo]++;
        camera_left(m);
    }
    if ((m.ram[ram_cam_pos_lo] & 0x7F) == 0) subscript(m)++;
}

// Queues 6 tiles (a door column) at ram_ppu_address in the PPU buffer.
void queue_door_tiles(Machine& m, const uint8_t (&tiles)[6]) {
    uint8_t x = open_record(m, con_buf_mode_02);
    for (uint8_t t : tiles) m.ram[ram_ppu_buffer + x++] = t;
    close_record(m, x);
}

// 03: open the door: the door becomes an object in the weapon slot, and its
// closed tiles are cleared from the nametable.
void door_open(Machine& m) {
    subscript(m)++;
    prg_bankswitch(m, 0x80);
    update_palettes(m);
    stage_chr_banks(m);
    animation_tile_lists(m);
    play_sound(m, con_sfx_door);
    m.ram[ram_screen_timer_lo] = 0x3C;
    const uint8_t door = con_obj_index_weapon;
    objects::prepare_animation(m, door, con_obj_type_0C, 0);
    m.ram[ram_obj_anim_id + door] = 0;
    m.ram[ram_obj_spr_A + door] = 0;
    m.ram[ram_obj_flags + door] = con_obj_flag_00;
    // ADC without CLC: adds the carry prepare_animation left.
    m.ram[ram_obj_pos_Y_lo + door] = uint8_t(m.ram[ram_plr_pos_Y_lo] + 0x08 + m.cpu.c) & 0xF0;
    uint8_t dir = direction(m);
    m.ram[ram_obj_pos_X_lo + door] = m.read(uint16_t(lbl::tbl_FA95 + uint8_t(dir << 1)));
    m.ram[ram_obj_facing + door] = m.read(uint16_t(lbl::tbl_FA95 + 1 + uint8_t(dir << 1)));

    // Nametable address of the door's top: the row from the player's height
    // (tbl_FA91_pos_Y_lo per character), the column from the direction.
    uint8_t rows = uint8_t(m.ram[ram_plr_pos_Y_lo] - m.read(uint16_t(lbl::tbl_FA91_pos_Y_lo + m.ram[ram_plr_id])));
    uint8_t hi = rows >> 6;
    uint8_t lo = uint8_t((rows << 2) & 0xE0);
    lo = uint8_t(lo + m.read(uint16_t(lbl::tbl_FA8F + dir)));
    uint8_t nametable = dir ? 0x20 : 0x24;
    if (((m.ram[ram_cam_pos_hi] & 1) ^ (m.ram[ram_0075] & 1)) != 0) nametable ^= 0x04;
    hi = uint8_t(hi + nametable);
    m.ram[ram_ppu_address_lo] = lo;
    m.ram[ram_ppu_address_hi] = hi;
    m.ram[ram_05D8_wpn + con_obj_index_weapon] = hi;   // for door_close
    m.ram[ram_05C1_wpn + con_obj_index_weapon] = lo;
    queue_door_tiles(m, {0, 0, 0, 0, 0, 0});
}

// 04: the door swings open, then the player starts walking.
void door_wait_open(Machine& m) {
    const uint8_t door = con_obj_index_weapon;
    if (--m.ram[ram_screen_timer_lo] == 0) {
        objects::set_animation_set(m, 0, 0);   // sub_EF57_prepare_player_animation
        m.ram[ram_screen_timer_lo] = 0x30;
        subscript(m)++;
        return;
    }
    objects::animate(m, door);
    if (m.ram[ram_obj_anim_cnt + door] != 0) return;
    m.ram[ram_obj_anim_timer + door] = 0x80;   // hold the last frame
}

// 05: the player walks through for $30 frames; then the door closes.
void door_walk_through(Machine& m) {
    if (--m.ram[ram_screen_timer_lo] == 0) {
        objects::prepare_animation(m, con_obj_index_weapon, con_obj_type_0C, 1);
        subscript(m)++;
        return;
    }
    uint8_t& x = m.ram[ram_plr_pos_X_lo];
    // sic: walking right from $FF falls through into the left case ($FE).
    if (direction(m) != 0 && uint8_t(x + 1) != 0) x++;
    else x--;
    objects::animate(m, 0);   // loc_EF73_player_animation_handler
}

// 06: once the closing animation ends, restore the door's tiles.
void door_close(Machine& m) {
    const uint8_t door = con_obj_index_weapon;
    objects::animate(m, door);
    if (m.ram[ram_obj_anim_cnt + door] != 0 || m.ram[ram_obj_anim_timer + door] != 1) return;
    subscript(m)++;
    play_sound(m, con_sfx_door);
    m.ram[ram_obj_anim_id + door] = 0;
    set_draw_count(m);
    m.ram[ram_ppu_address_lo] = m.ram[ram_05C1_wpn + con_obj_index_weapon];
    m.ram[ram_ppu_address_hi] = m.ram[ram_05D8_wpn + con_obj_index_weapon];
    queue_door_tiles(m, {0x3C, 0x3A, 0x3C, 0x3B, 0x3A, 0x3C});   // tbl_FB20_tiles
}

// 09: the camera settles in the new block; back to play.
void door_done(Machine& m) {
    uint8_t parity = m.ram[ram_cam_pos_hi] ^ m.ram[ram_0075];
    m.ram[ram_cam_pos_lo] = 0;
    m.ram[ram_0058] = 0;
    uint8_t cam_hi = m.ram[ram_plr_facing] != 0 ? m.ram[ram_0071_blk_config_cam_pos_hi] : 0;
    m.ram[ram_cam_pos_hi] = cam_hi;
    m.ram[ram_0075] |= ((cam_hi ^ parity) & 1) ? 0x90 : 0x80;
    horizontal_room(m);
    if ((m.ram[ram_007D] & 0xF0) == 0x30) {
        prg_bankswitch(m, 0x80);
        effect_irq(m);
    }
    spawn_and_load(m);
    set_pausing(m, true);
    script(m) = con_002A_03;
}

// (enhancement) fast doors: the camera scrolls 4 times as fast and the door
// swings twice as fast, and the player sets off as soon as it is open (the
// original holds it open for the rest of 60 frames). The walk through keeps
// its speed. A step is only repeated up to its end, so each step still
// starts on a frame of its own.
void fast_door(Machine& m, uint8_t step, void (*run)(Machine&)) {
    int times = (step == 2 || step == 8) ? 4 : (step == 4 || step == 6) ? 2 : 1;
    for (int i = 1; i < times && subscript(m) == step; i++) run(m);
    if (step == 4 && subscript(m) == 4 && m.ram[ram_obj_anim_cnt + con_obj_index_weapon] == 0)
        m.ram[ram_screen_timer_lo] = 1;   // open: the next frame starts the walk
}

void go_through_door(Machine& m) {
    using Step = void (*)(Machine&);
    static constexpr Step kSteps[10] = {
        door_prepare_next_block, door_draw_ahead, door_scroll,     door_open,       door_wait_open,
        door_walk_through,       door_close,      door_draw_ahead, door_scroll,     door_done,
    };
    uint8_t step = subscript(m);
    if (step >= 10) throw std::runtime_error("go_through_door: subscript past tbl (never in the original)");
    kSteps[step](m);
    if (m.tweaks.fast_doors) fast_door(m, step, kSteps[step]);
}

// States that run in bank $80.
template <void (*State)(Machine&)>
void in_bank_80(Machine& m) {
    prg_bankswitch(m, 0x80);
    State(m);
}

void unused_state(Machine&) {}   // ofs_001_F62A_12_RTS (and 0D, 0E: loc_0x0016DF_RTS in bank $80)

}  // namespace

// ofs_000_F384_04_gameplay.
void gameplay(Machine& m) {
    using State = void (*)(Machine&);
    static constexpr State kStates[32] = {
        clear_screen,                    // 00
        load_block,                      // 01
        draw_block,                      // 02
        play_frame,                      // 03
        draw_vertical_block,             // 04
        play_frame_vertical,             // 05
        state_06,                        // 06
        state_07,                        // 07
        go_through_door,                 // 08
        fixed_screen,                    // 09
        state_0A,                        // 0A
        in_bank_80<swap_players_h>,      // 0B
        in_bank_80<swap_players_v>,      // 0C
        in_bank_80<unused_state>,        // 0D unused
        in_bank_80<unused_state>,        // 0E unused
        state_0F,                        // 0F
        stage_intro,                     // 10
        partner_scene,                   // 11
        unused_state,                    // 12
        state_13,                        // 13
        state_14,                        // 14
        state_15,                        // 15
        state_16,                        // 16
        in_bank_80<map_screen>,          // 17
        in_bank_80<exit_on_foot>,        // 18
        in_bank_80<flicker_wait>,        // 19
        in_bank_80<vanishing_blocks>,    // 1A
        state_1B,                        // 1B
        state_1C,                        // 1C
        in_bank_80<shaking_room>,        // 1D
        in_bank_80<choose_map>,          // 1E
        state_1F,                        // 1F
    };
    pause_and_unpause(m);
    if (m.ram[ram_pause_flag]) return;
    uint8_t s = script(m);
    if (s >= 32) throw std::runtime_error("gameplay: ram_002A_script past the table (never in the original)");
    kStates[s](m);
}

}  // namespace game
