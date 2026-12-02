// Items: falling, swaying, landing, waiting, and being picked up.
//
// The script interpreter and the opcode list: ai_script.cpp.
#include "game/ai_internal.h"
#include "game/coop.h"

namespace game::objects::ai {

// --- Items (bank $96 $9FEA-$A0EE) ----------------------------------------------------

// sub_A0EF: the player touches the item (12 across, 20 up or down).
bool touching_player(Machine& m, uint8_t x) { return distance_x(m, x) < 0x0C && distance_y(m, x) < 0x14; }

// sub_A0FC_item_pickup_handler, then the HUD's subweapon (sub_E76C).
void pick_up(Machine& m, uint8_t x) {
    m.cpu.x = x;
    game::pick_up(m);
    far_call(m, 0x80, display_subweapon);
}

// (Couch co-op) player 2 touches the item: it takes it, with its own state (its
// subweapon, health, whip); the hearts and lives it gains are shared.
bool player2_takes(Machine& m, uint8_t x) {
    if (!m.tweaks.coop) return false;
    bool took = false;
    coop::as_player2(m, [&] {
        if (!touching_player(m, x)) return;
        took = true;
        m.cpu.x = x;
        game::pick_up(m);
    });
    return took;
}

// loc_A054: picked up (two steps on), or landed (8 pixels down, a big
// heart 2: still, $A0 frames to wait, on); in the flooded Sunken City gone
// below the water line, with a splash unless a big heart.
void item_land(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (touching_player(m, x)) {
        next(m, x);
        next(m, x);
        clear_speed(m, x);
        pick_up(m, x);
        return;
    }
    if (player2_takes(m, x)) {
        next(m, x);
        next(m, x);
        clear_speed(m, x);
        return;
    }
    bool heart = field(m, ram_obj_id, x) == 0xAE;
    if (block_at_object(m, x, 0x00, heart ? 0x02 : 0x08) != 0) {
        clear_speed(m, x);
        field(m, ram_obj_config, x) = 0xA0;
        next(m, x);
        return;
    }
    if (!in_flooded_city(m) || field(m, ram_obj_pos_Y_lo, x) < m.ram[ram_00CA_spawning_pos_Y_lo]) return;
    if (!heart) water_splash(m, x);
    op_delete(s);
}

// 37: falling (24/256) at up to 3 pixels a frame (any 2 or more as
// unsigned), gone off the screen (0E), then landing.
void op_item_fall(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    add_speed_y(m, x, 0x18);
    op_delete_off_screen(s);
    if (field(m, ram_obj_spd_Y_lo, x) >= 2) set_speed_y(m, x, 0x0300);
    item_land(s);
}

// 71: waiting: picked up (on), or with nothing under it falling again
// (step 1), or sinking (A0).
void op_item_wait(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (touching_player(m, x)) {
        next(m, x);
        pick_up(m, x);
        return;
    }
    if (player2_takes(m, x)) {
        next(m, x);
        return;
    }
    if (block_at_object(m, x, 0x00, 0x08) == 0) {
        field(m, ram_obj_ai_subscript, x) = 0x01;
        return;
    }
    sink_in_water(s);
}

// 38: as 71 for ram_obj_config frames, then the item is gone.
void op_item_wait_timed(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (--field(m, ram_obj_config, x) != 0) {
        op_item_wait(s);
        return;
    }
    field(m, ram_obj_anim_id, x) = 0;
    field(m, ram_obj_id, x) = 0;
    field(m, ram_obj_ai_script, x) = 0;
}

// 39: moving at vertical speed arg1.arg2.
void op_item_launch(Step s) {
    clear_speed(s.m, s.x);
    set_flags(s.m, s.x, con_obj_flag_40);
    op_speed_y(s);
}

// 69: ram_061D arg1, ram_obj_config arg2.
void op_set_061D_and_config(Step s) {
    next(s.m, s.x);
    field(s.m, ram_061D_obj, s.x) = s.arg(1);
    field(s.m, ram_obj_config, s.x) = s.arg(2);
}

// 6A: swaying across (8/256 a frame towards the side ram_061D, a new swing
// of 1 pixel every $38 frames) while falling, then landing as 37.
void op_item_sway(Step s) {
    Machine& m = s.m;
    uint8_t x = s.x;
    if (sink_in_water(s)) return;
    if (--field(m, ram_obj_config, x) == 0) {
        uint8_t side = field(m, ram_061D_obj, x) ^= 1;
        field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_A039_spd_X_lo + side));
        field(m, ram_obj_spd_X_fr, x) = 0;
        field(m, ram_obj_config, x) = 0x38;
    }
    if (field(m, ram_061D_obj, x))
        add_speed_x(m, x, 0x08);
    else
        sub_speed_x(m, x, 0x08);
    op_delete_off_screen(s);
    item_land(s);
}

void add_items_ops(Op* table) {
    table[0x37] = op_item_fall;
    table[0x38] = op_item_wait_timed;
    table[0x39] = op_item_launch;
    table[0x69] = op_set_061D_and_config;
    table[0x6A] = op_item_sway;
    table[0x71] = op_item_wait;
}

}  // namespace game::objects::ai
