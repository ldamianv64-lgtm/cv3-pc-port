// player_motion.cpp: moving, the floor, what the ground does, gravity (from bank_9C.asm).
#include "game/player_internal.h"

namespace game::player {

// --- Motion ---------------------------------------------------------------------------------

void set_speed_x(Machine& m, uint16_t speed) { set_object_speed_x(m, 0, speed); }   // 8.8 pixels per frame
void set_object_speed_x(Machine& m, uint8_t x, uint16_t speed) {
    m.ram[ram_obj_spd_X_lo + x] = uint8_t(speed >> 8);
    m.ram[ram_obj_spd_X_fr + x] = uint8_t(speed);
}

void set_speed_y(Machine& m, uint16_t speed) {
    m.ram[ram_plr_spd_Y_lo] = uint8_t(speed >> 8);
    m.ram[ram_plr_spd_Y_fr] = uint8_t(speed);
}

uint16_t speed_x(Machine& m) { return uint16_t(m.ram[ram_plr_spd_X_lo] << 8 | m.ram[ram_plr_spd_X_fr]); }
uint16_t speed_y(Machine& m) { return uint16_t(m.ram[ram_plr_spd_Y_lo] << 8 | m.ram[ram_plr_spd_Y_fr]); }

// sub_840B: a block Grant can hold on to (and that stops the others in a
// few places): not empty and not kind 1.
bool wall_at(Machine& m, uint8_t dx, uint8_t dy) {
    uint8_t kind = block_at(m, dx, dy);
    return kind != 0 && kind != 1;
}

// sub_8712: moves by the vertical speed. In vertical levels the camera
// moves instead (ram_camera_movement_direction: 1 down, 0 up) while the
// player heads past the middle of the screen, up to the level's ends
// (in auto-scrolling levels only once the scroll has ended).
void move_y(Machine& m) {
    uint8_t type = m.ram[ram_blk_scroll_type];
    bool camera_at_top = (m.ram[ram_cam_pos_hi] | m.ram[ram_cam_pos_lo]) == 0;
    bool camera_at_bottom =
        m.ram[ram_cam_pos_hi] == m.ram[ram_0071_blk_config_cam_pos_hi] && m.ram[ram_cam_pos_lo] == 0x30;
    bool camera_follows = (type & 0x80) != 0;
    if (camera_follows && type >= 0x82) camera_follows = (type & 1) ? camera_at_top : camera_at_bottom;   // bra_86B5
    if (camera_follows) {
        bool scrolls_down = type & 1;
        if (m.ram[ram_plr_spd_Y_lo] & 0x80) {
            if (!scrolls_down && !(m.ram[ram_plr_pos_Y_lo] & 0x80) && !camera_at_top) {
                m.ram[ram_camera_movement_direction] = 0;
                return;
            }
        } else {
            if (speed_y(m) == 0) return;
            if (scrolls_down && (m.ram[ram_plr_pos_Y_lo] & 0x80) && !camera_at_bottom) {
                m.ram[ram_camera_movement_direction] = 1;
                return;
            }
        }
    }
    unsigned fraction = m.ram[ram_plr_pos_Y_fr] + m.ram[ram_plr_spd_Y_fr];   // loc_8716
    m.ram[ram_plr_pos_Y_fr] = uint8_t(fraction);
    m.ram[ram_plr_pos_Y_lo] = uint8_t(m.ram[ram_plr_pos_Y_lo] + m.ram[ram_plr_spd_Y_lo] + (fraction >> 8));
}

// sub_8740: moves by the horizontal speed. In horizontal levels the
// camera moves instead (ram_camera_movement_direction: 1 right, 0 left)
// while the player heads past the middle of the screen, up to the level's
// ends (and not with ram_0078_flag, or ram_00C8_flag going left). Near the
// screen's edges a door (sub_0x03E6AA) or the edge itself stops him; the
// bat bounces off the edge.
void move_x_free(Machine& m) {
    uint8_t type = m.ram[ram_blk_scroll_type];
    if (m.ram[ram_0078_flag] == 0 && !(type & 0x80)) {
        if (m.ram[ram_plr_spd_X_lo] & 0x80) {
            if (m.ram[ram_00C8_flag] == 0 && (m.ram[ram_cam_pos_lo] | m.ram[ram_cam_pos_hi]) != 0 &&
                !(uint8_t(m.ram[ram_plr_pos_X_lo] - 1) & 0x80)) {
                m.ram[ram_camera_movement_direction] = 0;
                return;
            }
        } else {
            if (speed_x(m) == 0) return;
            if (m.ram[ram_0071_blk_config_cam_pos_hi] != m.ram[ram_cam_pos_hi] && (m.ram[ram_plr_pos_X_lo] & 0x80)) {
                m.ram[ram_camera_movement_direction] = 1;
                return;
            }
        }
    }
    unsigned fraction = m.ram[ram_plr_pos_X_fr] + m.ram[ram_plr_spd_X_fr];   // bra_8762
    m.ram[ram_plr_pos_X_fr] = uint8_t(fraction);
    m.ram[ram_plr_pos_X_lo] = uint8_t(m.ram[ram_plr_pos_X_lo] + m.ram[ram_plr_spd_X_lo] + (fraction >> 8));
    uint8_t& x = m.ram[ram_plr_pos_X_lo];
    if (!(type & 0x80)) {
        if (x >= 0x18 && x < 0xE9) return;
        uint8_t side = x >= 0xE9;
        m.cpu.x = side;
        if (far_call(m, 0x8E, find_door)) {   // sub_E69A
            x = side ? 0xE9 : 0x17;
            return;
        }
    }
    uint8_t side;   // bra_87A2_vertical
    if (x < 0x10) {
        side = 0;
        x = 0x10;
    } else if (x >= 0xF0) {
        side = 1;
        x = 0xF0;
    } else {
        return;
    }
    if (m.ram[ram_plr_id] == 3 && state(m) == con_plr_state_34) {
        state(m) = con_plr_state_36;
        m.ram[ram_05D8_plr] = side;
    }
}

// sub_873A: the same, except against an object that blocks one way
// (ram_008B 2; ram_0090: 0 lets him move left, else right).
void move_x(Machine& m) {
    if (m.ram[ram_008B] == 2) {
        bool left = m.ram[ram_plr_spd_X_lo] & 0x80;
        if (left ? m.ram[ram_0090] != 0 : m.ram[ram_0090] == 0) return;
    }
    move_x_free(m);
}

// --- The floor -----------------------------------------------------------------------------
// ram_008B is what the player stands on: from the collisions with objects
// (1: a moving platform, ram_0091 its slot; 5, 6: objects that carry him;
// 2: against an object) and from the floor (7 sinking, 9-0B conveyors).

// sub_FBE8: a crumbling block underfoot (bank $9A; Y its collision byte as
// the lookup leaves it), then bank $9C again.
void crumble(Machine& m) { in_bank_then(m, 0x9A, crumbling_block, 0x9C); }

// bra_8413: spikes underfoot kill unless invincible (sub_83F4), and the
// state ends there (the original pops its caller's return address).
Floor spikes_underfoot(Machine& m) {
    if (m.ram[ram_invinc_timer] != 0) return Floor::kStanding;
    spike_death(m);
    return Floor::kKilled;
}

// bra_84C9: blocks of kind 1 sink the player, 1/4 pixel per frame.
void sink(Machine& m) {
    m.ram[ram_008B] = 7;
    unsigned fraction = m.ram[ram_plr_pos_Y_fr] + 0x40;
    m.ram[ram_plr_pos_Y_fr] = uint8_t(fraction);
    m.ram[ram_plr_pos_Y_lo] = uint8_t(m.ram[ram_plr_pos_Y_lo] + (fraction >> 8));
}

// bra_8490 / bra_84AA: conveyors, kinds 2 (to the right) and 3 (left); an
// object's conveyor (ram_008B 8) wins. None in state 1B of the level script.
void conveyor_underfoot(Machine& m, uint8_t kind) {
    uint8_t& contact = m.ram[ram_008B];
    if (m.ram[ram_002A_script] == con_002A_1B)
        contact = 0;
    else if (kind == 2)
        contact = contact == 8 ? 9 : 0x0B;
    else if (contact != 8)
        contact = 0x0A;
}

// sub_8421 (16 pixels down) / sub_841D (Grant: 12): the floor under the
// feet, 5 pixels right of the middle, then left.
Floor check_floor(Machine& m, uint8_t depth) {
    m.ram[ram_0008_t03D_pos_Y_lo] = depth;
    switch (m.ram[ram_008B]) {
    case 1:   // loc_84E0: on a platform, unless a block is underfoot
        if (solid_at(m, 0x05, depth) || solid_at(m, 0xFB, depth)) {
            m.ram[ram_008B] = 0;
            snap_to_block(m);
            if (m.ram[ram_plr_id] == 2) m.ram[ram_plr_pos_Y_lo] += 4;
        } else {
            player_on_object(m, m.ram[ram_0091_object_index]);
        }
        return Floor::kStanding;
    case 5:
    case 6:
        m.ram[ram_plr_pos_Y_lo] += m.ram[ram_0091_object_index];
        return Floor::kStanding;
    }
    // Crumbling blocks (kind 4 and $0C up) crumble when stood on
    // (sub_0x03FBF8, given the block just looked up).
    uint8_t kind = block_at(m, 0x05, depth);
    if (kind != 0) {
        switch (kind) {
        case 1:
            if (!wall_at(m, 0xFB, depth)) sink(m);
            return Floor::kStanding;
        case 2:
        case 3:
            conveyor_underfoot(m, kind);
            return Floor::kStanding;
        case 5:
        case 7:
            return spikes_underfoot(m);
        }
        if (kind == 4 || kind >= 0x0C) {   // bra_83DF
            crumble(m);
            if (block_at(m, 0xFB, depth) == 4) crumble(m);
        }
        return Floor::kStanding;
    }
    kind = block_at(m, 0xFB, depth);   // bra_8461
    switch (kind) {
    case 0:
        return Floor::kNone;
    case 1:
        sink(m);
        return Floor::kStanding;
    case 2:
    case 3:
        conveyor_underfoot(m, kind);
        return Floor::kStanding;
    case 5:
    case 7:
        return spikes_underfoot(m);
    }
    if (kind == 4 || kind >= 0x0C) crumble(m);   // loc_83EF
    return Floor::kStanding;
}

// bra_91F9_01: riding a moving platform: its horizontal speed, unless a
// wall is in the way (not for the bat and the like, ram_copy_plr_id 4 up).
// Objects below $79 don't carry him. (sub_91C2 does nothing for these.)
void ride_platform(Machine& m) {
    uint8_t i = m.ram[ram_0091_object_index];
    m.ram[ram_00B8_object_index] = i;
    bool carried = m.ram[ram_obj_id + i] >= 0x79;
    if (carried && m.ram[ram_copy_plr_id] < 4)
        carried = !solid_at(m, (m.ram[ram_obj_spd_X_lo + i] & 0x80) ? 0xF8 : 0x08, 0xF0);
    if (carried) {
        m.ram[ram_plr_spd_X_fr] = m.ram[ram_obj_spd_X_fr + i];
        m.ram[ram_plr_spd_X_lo] = m.ram[ram_obj_spd_X_lo + i];
    } else {
        set_speed_x(m, 0);
    }
    move_x(m);
}

// loc_9242 ... loc_92EE: a conveyor moves the player unless a wall is in
// the way; slower for ram_copy_plr_id 4 up.
void ride_conveyor(Machine& m, uint8_t dx, uint16_t speed, uint16_t slow_speed) {
    if (solid_at(m, dx, 0x01) || solid_at(m, dx, 0xF0)) return;
    set_speed_x(m, (m.ram[ram_copy_plr_id] & 0x0C) ? slow_speed : speed);
    move_x(m);
}

// sub_918E: what the player stands on moves him.
void ground_effects(Machine& m) {
    switch (m.ram[ram_008B]) {
    case 1:
        ride_platform(m);
        return;
    case 5:   // loc_9314
        set_speed_x(m, 0);
        set_speed_y(m, 0);
        swing_motion(m);
        if (wall_ahead(m)) {
            set_speed_x(m, 0);
            set_speed_y(m, 0);
        }
        break;
    case 6: {   // loc_9340
        m.ram[ram_00D2] = m.ram[ram_00D4];
        uint8_t config = m.ram[ram_0093_speed_config];
        if (config == 1 || config == 2) {
            uint8_t i = m.ram[ram_0094_object_index];
            set_speed_x(m, uint16_t(m.ram[ram_obj_spd_X_lo + i] << 8));
            set_speed_y(m, uint16_t(m.ram[ram_obj_spd_Y_lo + i] << 8));
        } else {
            set_speed_x(m, 0);
            set_speed_y(m, 0);
            rotation_motion(m);
        }
        break;
    }
    case 8:
        if (m.ram[ram_002A_script] != con_002A_1B) ride_conveyor(m, 0xF8, 0xFF40, 0xFFA0);
        return;
    case 9:
        ride_conveyor(m, 0x08, 0x00C0, 0x0060);
        return;
    case 0x0A:
        ride_conveyor(m, 0xF8, 0xFF80, 0xFFC0);
        return;
    case 0x0B:
        ride_conveyor(m, 0x08, 0x0080, 0x0040);
        return;
    default:
        return;
    }
    move_x(m);
    move_y(m);
}

void clear_speed_y(Machine& m) {   // sub_8ABC_clear_speed_Y
    m.ram[ram_plr_spd_Y_lo] = 0;
    m.ram[ram_plr_spd_Y_fr] = 0;
}

// sub_974F (ofs_036_0x03975F_02 for any slot): from the top of the jump
// arc down (see jump_arc), drifting a little forward.
void start_fall_arc(Machine& m, uint8_t x) {
    m.ram[ram_05D8_obj + x] = 0x0C;
    m.ram[ram_obj_ai_subscript + x] = 1;
    set_object_speed_x(m, x, m.ram[ram_obj_facing + x] ? 0xFFE0 : 0x0020);
}

// loc_98BF / ofs_036_0x0398D8_01 (slot x): jumps and falls follow the
// whole pixel speeds in tbl_9874, indexed by ram_05D8. Rising (ram_05C1 =
// 0) walks forward through it to the $81 at the top, then falling walks
// back, up to 6 pixels per frame.
void jump_arc(Machine& m, uint8_t x) {
    m.ram[ram_obj_spd_Y_fr + x] = 0;
    m.ram[ram_obj_pos_Y_fr + x] = 0;
    uint8_t i = m.ram[ram_05D8_obj + x];
    uint8_t speed = m.read(uint16_t(lbl::tbl_9874 + i));
    if (m.ram[ram_obj_ai_subscript + x] == 0) {
        if (speed == 0x81) {   // the top
            m.ram[ram_obj_spd_Y_lo + x] = 0;
            m.ram[ram_05D8_obj + x]--;
            m.ram[ram_obj_ai_subscript + x] = 1;
        } else {
            m.ram[ram_obj_spd_Y_lo + x] = speed;
            m.ram[ram_05D8_obj + x]++;
        }
        return;
    }
    if (speed == 0x80)   // the end: full speed from now on
        speed = m.read(uint16_t(lbl::tbl_9874 + 1 + i));
    else
        m.ram[ram_05D8_obj + x]--;
    m.ram[ram_obj_spd_Y_lo + x] = uint8_t(-speed);
}

// ofs_036_0x039638_00 (slot x): the jump starts, its way fixed by the
// buttons (Right, Left, or straight up).
void take_off(Machine& m, uint8_t x, uint8_t buttons) {
    m.ram[ram_obj_anim_id + x] = 0x16;
    m.ram[ram_obj_ai_subscript + x] = 0;
    m.ram[ram_05D8_obj + x] = 9;
    if (buttons & con_btn_Right) {
        m.ram[ram_obj_facing + x] = 0;
        set_object_speed_x(m, x, 0x0100);
    } else if (buttons & con_btn_Left) {
        m.ram[ram_obj_facing + x] = 1;
        set_object_speed_x(m, x, 0xFF00);
    } else {
        set_object_speed_x(m, x, 0);
    }
}

// bra_9892: knocked back: real gravity, 1/8 pixel per frame per frame, up
// to 5 pixels per frame. ram_05C1_plr: falling.
void knockback_gravity(Machine& m) {
    unsigned speed = (m.ram[ram_plr_spd_Y_lo] << 8 | m.ram[ram_plr_spd_Y_fr]) + 0x0020;
    m.ram[ram_plr_spd_Y_fr] = uint8_t(speed);
    m.ram[ram_plr_spd_Y_lo] = uint8_t(speed >> 8);
    if (m.ram[ram_plr_spd_Y_lo] & 0x80) {
        m.ram[ram_05C1_plr] = 0;
        return;
    }
    if (m.ram[ram_plr_spd_Y_lo] >= 5) {
        m.ram[ram_plr_spd_Y_lo] = 5;
        m.ram[ram_plr_spd_Y_fr] = 0;
    }
    m.ram[ram_05C1_plr] = 1;
}

// sub_984F: the vertical speed for this frame. Rising into the top of the
// screen turns the jump around.
void gravity(Machine& m) {
    bool knockback = state(m) == con_plr_state_knockback;
    if (m.ram[ram_plr_pos_Y_lo] < 8 && m.ram[ram_05C1_plr] == 0) {
        if (knockback)
            clear_speed_y(m);
        else
            start_fall_arc(m);
    }
    if (knockback)
        knockback_gravity(m);
    else
        jump_arc(m);
}

// bra_981E: feet on a block: stand on it. Landing at full fall speed
// (the end of the arc) crouches for 12 frames.
void land(Machine& m) {
    if (m.ram[ram_05D8_plr] == 0 && state(m) != con_plr_state_knockback) {
        play_sound(m, con_sfx_land);
        m.ram[ram_00B9_disable_movement_timer] = 0x0C;
        m.ram[ram_plr_anim_id] = 0x0E;
    }
    snap_to_block(m);
    state(m) = con_plr_state_idle_on_ground;   // loc_983B
}

// sub_83FF: may a foot rest on the block at (dx, 8), just above the one
// under it: empty, solid or kind 8?
bool can_stand_in(Machine& m, uint8_t dx) {
    uint8_t kind = block_at(m, dx, 0x08);
    return kind == 0 || kind == 1 || kind == 8;
}

// sub_97CF: the vertical part of moving through the air.
void air_move_y(Machine& m) {
    uint8_t y = m.ram[ram_plr_pos_Y_lo];
    m.ram[ram_0006_t013_pos_Y_lo] = y;
    gravity(m);
    if (m.ram[ram_05C1_plr] != 0 && m.tweaks.stair_jumps && catch_stairs(m)) return;
    if (m.ram[ram_05C1_plr] != 0) {   // falling: landed on something?
        bool left = solid_at(m, 0xFB, 0x10);
        if (left || solid_at(m, 0x05, 0x10)) {
            if (can_stand_in(m, left ? 0xFB : 0x05)) {
                land(m);
                return;
            }
        } else {
            // On an object: ram_008B and ram_0091 come from the collisions
            // with objects (1: a platform, ram_0091 its slot; 5 and 6:
            // ram_0091 is the height to stand at).
            switch (m.ram[ram_008B]) {
            case 1:
                player_on_object(m, m.ram[ram_0091_object_index]);
                state(m) = con_plr_state_idle_on_ground;
                return;
            case 5:
            case 6:
                m.ram[ram_plr_pos_Y_lo] = uint8_t(y + m.ram[ram_0091_object_index]);
                state(m) = con_plr_state_idle_on_ground;
                return;
            }
        }
    }
    move_y(m);
}

// sub_97A1: moving through the air, stopped by walls.
void air_move(Machine& m) {
    uint8_t dx = (m.ram[ram_plr_spd_X_lo] & 0x80) ? 0xF8 : 0x08;
    if (!solid_at(m, dx, 0x10) && !solid_at(m, dx, 0x08)) move_x(m);
    air_move_y(m);
}

// (enhancement) air control: Left and Right steer through the air at
// walking speed, as Grant does; letting go stops. The player turns the way
// he steers, unless attacking (the whip would turn with him).
void steer(Machine& m) {
    uint8_t hold = m.ram[ram_btn_hold];
    bool attacking = state(m) != con_plr_state_jump && state(m) != con_plr_state_fall;
    if (hold & con_btn_Right) {
        if (!attacking) m.ram[ram_plr_facing] = 0;
        set_speed_x(m, 0x0100);
    } else if (hold & con_btn_Left) {
        if (!attacking) m.ram[ram_plr_facing] = 1;
        set_speed_x(m, 0xFF00);
    } else {
        set_speed_x(m, 0);
    }
}

// sub_979C: a frame in the air, unless sub_83AA finds spikes overhead.
void air_motion(Machine& m) {
    if (spikes_overhead(m)) return;
    if (m.tweaks.air_control) steer(m);
    air_move(m);
}

// --- What moves the player along ------------------------------------------------------------
// Swinging (ram_008B 5) and rotating (6) objects carry the player along
// their circle; ram_0090 is the angle (bit 7: the other half).

// sub_9153: a wall in the way of the speed: at the feet, and at the body's
// heights for the sprite set (tbl_9186_pos_Y_lo; one for ducking).
bool wall_ahead(Machine& m) {
    uint8_t dx = (m.ram[ram_plr_spd_X_lo] & 0x80) ? 0xF8 : 0x08;
    if (solid_at(m, dx, 0x00)) return true;
    uint8_t y = m.ram[ram_copy_plr_id];   // (sic) the bat's set 8 reads past the table once
    do {
        if (solid_at(m, dx, m.read(uint16_t(lbl::tbl_9186_pos_Y_lo + y)))) return true;
        y = uint8_t(y + 4);
    } while (y < 8);
    return false;
}

// sub_8077: the swing's motion (tbl_892C_spd_X_lo, tbl_894D_spd_Y_lo)
// added to the speed.
void swing_motion(Machine& m) {
    uint8_t angle = m.ram[ram_0090], i = angle & 0x7F;
    uint8_t dx = m.read(uint16_t(lbl::tbl_892C_spd_X_lo + i));
    set_speed_x(m, (angle & 0x80) ? uint16_t(speed_x(m) + dx) : uint16_t(speed_x(m) - dx));
    set_speed_y(m, uint16_t(speed_y(m) + m.read(uint16_t(lbl::tbl_894D_spd_Y_lo + i))));
}

// sub_8001: the rotation's motion (tbl_8846_speed per
// ram_0095_speed_config; the steepest part from tbl_8912_spd_Y).
void rotation_motion(Machine& m) {
    uint8_t k = uint8_t(m.ram[ram_0095_speed_config] * 4);
    uint16_t xs = word_at(m, uint16_t(lbl::tbl_8846_speed + k)), ys = word_at(m, uint16_t(lbl::tbl_8846_speed + k + 2));
    uint8_t angle = m.ram[ram_0090], i = angle & 0x7F;
    uint8_t dx = m.read(uint16_t(xs + i));
    set_speed_x(m, (angle & 0x80) ? uint16_t(speed_x(m) - dx) : uint16_t(speed_x(m) + dx));
    uint16_t dy = i < 0x34 ? m.read(uint16_t(ys + i)) : word_at(m, uint16_t(lbl::tbl_8912_spd_Y + uint8_t((i - 0x34) * 2)));
    set_speed_y(m, uint16_t(speed_y(m) + dy));
}

// A speed of 8 bits for the low byte with $FF or 0 above: (sic) -0 is $FF00.
uint16_t signed_fraction(uint8_t fraction, bool negative) {
    return negative ? uint16_t(0xFF00 | uint8_t(-fraction)) : fraction;
}

// loc_8F95 / loc_8FCF: walking on a swing: along its circle at the angle
// (tbl_0x03FD91_speed_fr: the sine table in the fixed bank), plus its
// motion; a wall stops it all.
bool walk_on_swing(Machine& m, bool left) {
    uint8_t angle = m.ram[ram_0090], i = angle & 0x7F;
    auto sine = [&](uint8_t k) { return m.read(uint16_t(lbl::tbl_0x03FD91_speed_fr + k)); };
    bool up = left ? (angle & 0x80) != 0 : !(angle & 0x80);
    set_speed_y(m, signed_fraction(sine(i), up));
    set_speed_x(m, signed_fraction(sine(uint8_t(0x40 - i)), left));
    swing_motion(m);   // loc_9009
    if (wall_ahead(m)) {
        set_speed_x(m, 0);
        set_speed_y(m, 0);
    }
    return true;
}

// loc_9023_01 / loc_90B9_01: walking on a rotating object. Config 1
// (ram_0093_speed_config) only rides it; config 2 walks along it one way and
// is carried, or stopped, the other.
bool walk_on_rotation(Machine& m, bool left) {
    m.ram[ram_00D2] = m.ram[ram_00D4];
    uint16_t speeds = word_at(m, uint16_t(lbl::tbl_87E0_speed + m.ram[ram_0095_speed_config] * 2));
    uint8_t config = m.ram[ram_0093_speed_config], angle = m.ram[ram_0090];
    uint8_t object = m.ram[ram_0094_object_index];
    auto ride = [&] {
        set_speed_x(m, uint16_t(m.ram[ram_obj_spd_X_lo + object] << 8));
        set_speed_y(m, uint16_t(m.ram[ram_obj_spd_Y_lo + object] << 8));
    };
    if (config == 1) {
        ride();
        return true;
    }
    if (config != 2 || (left ? (angle & 0x80) != 0 : !(angle & 0x80))) {   // bra_903D / bra_90D3
        uint8_t i = angle & 0x7F;
        set_speed_x(m, signed_fraction(m.read(uint16_t(speeds + i)), left));
        bool up = left ? !(angle & 0x80) : (angle & 0x80) != 0;
        set_speed_y(m, signed_fraction(m.read(uint16_t(speeds + uint8_t(0x40 - i))), up));
    } else if (((m.ram[ram_obj_spd_X_lo + object] & 0x80) != 0) != left) {
        ride();
    } else {
        set_speed_x(m, 0);
        set_speed_y(m, 0);
    }
    rotation_motion(m);   // loc_913E
    return true;
}

// sub_8E85 / sub_8F01: walking right / left on what moves (ram_008B): the
// speed it gives. False on ordinary ground (and in level script state 1B).
bool special_ground_walk(Machine& m, bool left) {
    uint8_t contact = m.ram[ram_008B];
    if (m.ram[ram_002A_script] == con_002A_1B || contact >= 0x0C || (contact < 5 && contact != 1)) {
        clear_speed_y(m);
        return false;
    }
    auto walk = [&](uint16_t speed) {   // loc_8E7A_set_speed_X_and_clear_speed_Y
        set_speed_x(m, speed);
        clear_speed_y(m);
        return true;
    };
    switch (contact) {
    case 1: {   // a platform: its speed plus walking, stopped by walls
        uint8_t i = m.ram[ram_0091_object_index];
        m.ram[ram_00B8_object_index] = i;
        uint16_t speed = left ? 0xFF00 : 0x0100;
        if (m.ram[ram_obj_id + i] >= 0x79)   // (sub_91C2 does nothing for these)
            speed = uint16_t((m.ram[ram_obj_spd_X_lo + i] << 8 | m.ram[ram_obj_spd_X_fr + i]) + speed);
        set_speed_x(m, speed);   // loc_8F57
        return walk(wall_ahead(m) ? 0 : speed_x(m));
    }
    case 5:
        return walk_on_swing(m, left);
    case 6:
        return walk_on_rotation(m, left);
    case 7:   // sinking
        return walk(left ? 0xFF80 : 0x0080);
    case 8:   // objects' conveyors: to the left, fast
        return walk(left ? 0xFE40 : 0x0040);
    case 9:   // to the right, fast
        return walk(left ? 0xFFC0 : 0x01C0);
    case 0x0A:   // conveyor blocks: to the left
        return walk(left ? 0xFE80 : 0x0080);
    default:   // 0B: to the right
        return walk(left ? 0xFF80 : 0x0180);
    }
}

// --- Hazards and edges ----------------------------------------------------------------------

// sub_83F4: spikes: dead, thrown back (loc_820B_player_dies_from_damage).
void spike_death(Machine& m) {
    if (m.ram[ram_00BF_death_script] != 0) return;
    m.ram[ram_hp_player] = 0;
    knock_back(m, false);
}

// sub_83AA: spikes (kinds 5, 7) overhead kill unless invincible. True if
// they did (the motion stops).
bool spikes_overhead(Machine& m) {
    if (m.ram[ram_invinc_timer] != 0) return false;
    uint8_t kind = block_at(m, 0x00, 0xF8);
    if (kind != 5 && kind != 7) return false;
    spike_death(m);
    return true;
}

// sub_83C4: at the edge of a drop: not on an object, and nothing 12 pixels
// below the feet.
bool at_drop(Machine& m) {
    uint8_t contact = m.ram[ram_008B];
    if (contact == 1 || contact == 5 || contact == 6) return false;
    return !solid_at(m, 0x00, 0x0C);
}

// sub_950B: a low ceiling (24 pixels up, on either side) stops a jump;
// Grant can always jump. Kinds 0, 1, 5 and 7 are no ceiling.
bool ceiling_blocks_jump(Machine& m) {
    if (m.ram[ram_plr_id] == 2) return false;
    auto open = [](uint8_t kind) { return kind == 0 || kind == 1 || kind == 5 || kind == 7; };
    return !open(block_at(m, 0xFB, 0xE8)) || !open(block_at(m, 0x05, 0xE8));
}

// sub_9A2D: climbing stairs off the top or bottom of the screen goes on in
// the next block (level script state 06, the player hidden in state 16).
// In vertical levels only at the level's ends; auto-scrolling ones hold the
// step there instead (true without a change).
bool stairs_off_screen(Machine& m) {
    uint8_t y = m.ram[ram_plr_pos_Y_lo], type = m.ram[ram_blk_scroll_type];
    bool vertical = type & 0x80;
    auto hide = [&] {   // bra_9A63
        state(m) = con_plr_state_16 | con_plr_state_80;
        m.ram[ram_plr_flags] = con_obj_flag_not_visible;   // sub_0x03FB95
        m.ram[ram_obj_flags + con_obj_index_18] = con_obj_flag_not_visible;
        m.ram[ram_obj_flags + con_obj_index_19] = con_obj_flag_not_visible;
        return true;
    };
    auto next_block = [&] {   // bra_9A5F
        m.ram[ram_002A_script] = con_002A_06;
        return hide();
    };
    if (!(m.ram[ram_plr_spd_Y_lo] & 0x80)) {   // down
        if (!vertical) return y >= 0xD3 ? next_block() : false;
        if (y < 0xD6) return false;
        if (m.ram[ram_cam_pos_hi] == m.ram[ram_0071_blk_config_cam_pos_hi] && m.ram[ram_cam_pos_lo] == 0x30)
            return next_block();
        return type == 0x83;
    }
    if (!vertical) {
        if (y >= 0x29) return false;
        if (m.ram[ram_002A_script] == con_002A_10 && ++m.ram[ram_006B_subscript] != 0) return hide();
        return next_block();
    }
    if (y >= 0x34) return false;
    if ((m.ram[ram_cam_pos_lo] | m.ram[ram_cam_pos_hi]) == 0) return next_block();
    return type == 0x82 || type == 0x84;
}

// sub_8C58: a splash: three drowning bubbles (object 0C in slots 14-16)
// from tbl_8CC9 (X, Y, speeds), a set picked by the frame
// (tbl_8CBD_offset).
void splash(Machine& m) {
    play_sound(m, con_sfx_water_splash_2);
    uint8_t k = uint8_t((m.ram[ram_frm_cnt] & 3) * 3);
    for (uint8_t i = 0x14; i < 0x17; i++, k++) {
        uint16_t row = uint16_t(lbl::tbl_8CC9 + uint8_t(m.read(uint16_t(lbl::tbl_8CBD_offset + k)) * 6));
        m.ram[ram_obj_pos_X_lo + i] = uint8_t(m.read(row) + m.ram[ram_plr_pos_X_lo]);
        m.ram[ram_obj_pos_Y_lo + i] = uint8_t(m.read(uint16_t(row + 1)) + m.ram[ram_plr_pos_Y_lo] - 0x0C);
        m.ram[ram_obj_spd_X_lo + i] = m.read(uint16_t(row + 2));
        m.ram[ram_obj_spd_X_fr + i] = m.read(uint16_t(row + 3));
        m.ram[ram_obj_spd_Y_lo + i] = m.read(uint16_t(row + 4));
        m.ram[ram_obj_spd_Y_fr + i] = m.read(uint16_t(row + 5));
        m.ram[ram_obj_id + i] = 0x0C;
        m.ram[ram_obj_flags + i] = con_obj_flag_00;
        m.ram[ram_obj_stun_timer + i] = 0;
    }
}

}  // namespace game::player
