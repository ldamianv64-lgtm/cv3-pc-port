// stair_jumps.cpp (enhancement, Machine::tweaks.stair_jumps): jumping off
// the stairs and landing on them, as in later Castlevanias.
//
// On the stairs, A jumps (Left or Right: that way; Up or nothing: straight
// up) and Down + A lets go (a fall). In the air with Up or Down held
// (diagonals too), the feet passing a staircase's line, coming down onto it
// or rising up through it, stand on it: the stairs are "sticky"; after
// letting go with Down + A, Down catches again once it has been let go.
//
// The original only knows where stairs begin and end: each part of a level
// has a list of the stairs' ends (sub_0x01F54F_prepare_stairs_data_pointers,
// ram_data_stairs, in bank $8E), which find_stairs (small_banks.cpp)
// searches when the player presses Up or Down. Each end is 3 bytes: bit 7
// for an upper end (stairs going down from it), bit 6 for stairs rising to
// the left, then
//   in horizontal rooms: the height in 16s (low nibble), and X (2 bytes);
//   in vertical rooms: the screen (low nibble), the line in it, and X.
// The player stands on an end at exactly its X and height (vertical rooms:
// the line + $33), Grant 4 pixels lower; each step is 8 pixels across and
// 8 up. So a lower end and the upper end on its diagonal make a staircase,
// and an end without its other end runs on past the screen's edge.
#include "game/player_internal.h"

#include <cstdlib>
#include <vector>

#include "runtime/rom.h"

namespace game::player {

namespace {

struct Staircase {
    int x, y;         // an end, in world pixels
    int way;          // +1 rising to the right, -1 rising to the left
    int kmin, kmax;   // the steps on it: (x + 8 k way, y - 8 k)
};

constexpr int kSteps = 32;   // how far a staircase with one end runs on

// A byte of the stairs list (bank $8E, mapped when the game reads it).
uint8_t stairs_byte(const Machine& m, uint16_t addr) {
    const Rom& rom = m.mapper.rom();
    size_t banks = rom.prg.size() / 0x2000;
    unsigned bank8k = (0x8E & 0x7E) | ((addr - 0x8000) >> 13 & 1);
    return rom.prg[(bank8k % banks) * 0x2000 + (addr & 0x1FFF)];
}

bool vertical_room(const Machine& m) { return (m.ram[ram_blk_scroll_type] & 0x80) != 0; }

// The camera's world position (horizontal rooms: X; vertical rooms: Y,
// screens 240 lines tall).
int camera(const Machine& m) {
    if (vertical_room(m)) return m.ram[ram_cam_pos_hi] * 240 + m.ram[ram_cam_pos_lo];
    return m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo];
}

// The player's feet as an end's coordinates (Grant's 4 pixels lower).
int grant_drop(const Machine& m) { return m.ram[ram_plr_id] == 2 ? 4 : 0; }
int player_x(const Machine& m) { return m.ram[ram_plr_pos_X_lo] + (vertical_room(m) ? 0 : camera(m)); }
int player_y(const Machine& m) {
    return m.ram[ram_plr_pos_Y_lo] - grant_drop(m) + (vertical_room(m) ? camera(m) : 0);
}

std::vector<Staircase> staircases(const Machine& m) {
    struct End {
        int x, y, way;
        bool upper, paired = false;
    };
    std::vector<End> ends;
    const bool vertical = vertical_room(m);
    uint16_t p = uint16_t(m.ram[ram_data_stairs] | m.ram[ram_data_stairs + 1] << 8);
    for (int i = 0; i < 64; i++, p = uint16_t(p + 3)) {
        uint8_t v = stairs_byte(m, p);
        if (v == 0xFF) break;
        uint8_t b1 = stairs_byte(m, uint16_t(p + 1)), b2 = stairs_byte(m, uint16_t(p + 2));
        End e;
        e.upper = (v & 0x80) != 0;
        e.way = (v & 0x40) ? -1 : 1;
        if (vertical) {
            e.x = b2;
            e.y = (v & 0x0F) * 240 + b1 + 0x33;
        } else {
            e.x = b1 | b2 << 8;
            e.y = (v & 0x0F) << 4;
        }
        ends.push_back(e);
    }
    std::vector<Staircase> out;
    for (End& low : ends) {
        if (low.upper) continue;
        Staircase s{low.x, low.y, low.way, 1, kSteps};
        for (End& high : ends) {
            if (!high.upper || high.way != low.way) continue;
            int rise = low.y - high.y;
            if (rise > 0 && rise % 8 == 0 && (high.x - low.x) * low.way == rise) {
                s.kmax = rise / 8 - 1;
                high.paired = true;
                break;
            }
        }
        if (s.kmax >= s.kmin) out.push_back(s);
    }
    for (const End& high : ends)
        if (high.upper && !high.paired) out.push_back({high.x, high.y, high.way, -kSteps, -1});
    return out;
}

}  // namespace

// On the stairs (idle or mid-step): A jumps off, Down + A lets go.
bool jump_off_stairs(Machine& m) {
    if (!(m.ram[ram_btn_press] & con_btn_A)) return false;
    m.stairs_jumped_off = true;
    if (m.ram[ram_btn_hold] & con_btn_Down) {
        m.stairs_let_go = true;   // (not caught again at once by holding Down)
        clear_speed_y(m);
        if (m.ram[ram_plr_id] == 2)
            grant_start_falling(m);
        else
            start_falling(m);
        return true;
    }
    if (ceiling_blocks_jump(m)) return false;
    set_speed_x(m, 0);
    clear_speed_y(m);
    state(m) = con_plr_state_06;   // the take-off: its way from the buttons held
    return true;
}

// In the air (jump or fall state, rising or falling) with Up or Down held,
// this frame's vertical speed set: onto the step of a staircase the feet
// cross, either way (the one nearest where they were if more than one).
// Where the feet were is measured against the stairs where they were (the
// X the frame before): moving along a staircase isn't crossing it, so a
// jump up the stairs' slope takes off.
bool catch_stairs(Machine& m) {
    if (state(m) != con_plr_state_jump && state(m) != con_plr_state_fall) return false;
    const int px = player_x(m), y0 = player_y(m), y1 = y0 + int8_t(m.ram[ram_plr_spd_Y_lo]);
    const int x0 = m.stairs_in_air ? m.stairs_air_x : px;
    m.stairs_in_air = true;
    m.stairs_air_x = px;
    const uint8_t hold = m.ram[ram_btn_hold];
    if (!(hold & con_btn_Down)) m.stairs_let_go = false;
    const bool down_held = (hold & con_btn_Down) && !m.stairs_let_go;
    if (!(hold & con_btn_Up) && !down_held) return false;
    const Staircase* best = nullptr;
    int best_k = 0, best_line = 0;
    std::vector<Staircase> all = staircases(m);
    for (const Staircase& s : all) {
        int along = (px - s.x) * s.way;   // pixels across from the end, upward
        int k = along >= 0 ? (along + 4) / 8 : -((-along + 3) / 8);
        if (k < s.kmin || k > s.kmax) continue;
        int line = s.y - along;   // the stairs' height under the feet
        int line0 = s.y - (x0 - s.x) * s.way;   // ... and where they were
        // Rising through from below: not in a jump off the stairs (taking off
        // up a staircase's slope, the first frame moves across before it
        // rises, leaving the feet a pixel under the stairs).
        const bool down = y0 < line0 && y1 >= line, up = !m.stairs_jumped_off && y0 > line0 && y1 <= line;
        if (!down && !up) continue;   // not crossed this frame
        if (best && std::abs(line - y0) >= std::abs(best_line - y0)) continue;
        best = &s;
        best_k = k;
        best_line = line;
    }
    if (!best) return false;
    const bool vertical = vertical_room(m);
    int x = best->x + 8 * best_k * best->way, y = best->y - 8 * best_k;
    int sx = x - (vertical ? 0 : camera(m)), sy = y - (vertical ? camera(m) : 0) + grant_drop(m);
    if (sx < 0 || sx > 0xFF || sy < 0 || sy > 0xEF) return false;
    m.ram[ram_plr_pos_X_lo] = uint8_t(sx);
    m.ram[ram_plr_pos_Y_lo] = uint8_t(sy);
    m.ram[ram_plr_pos_X_fr] = 0;
    m.ram[ram_plr_pos_Y_fr] = 0;
    set_speed_x(m, 0);
    clear_speed_y(m);
    // Nor does the camera move this frame: move_x may have set it to scroll
    // by the speed just cleared (going left, adding a speed of 0 with the
    // high byte's $FF would take it a screen back).
    m.ram[ram_camera_movement_direction] = 2;
    m.ram[ram_05EF_plr] = best->way < 0 ? 1 : 0;
    m.ram[ram_00B9_disable_movement_timer] = 0;
    // Standing as after a step: up the stairs if facing up them.
    bool up = m.ram[ram_plr_facing] == m.ram[ram_05EF_plr];
    m.ram[ram_plr_anim_cnt] = up ? 3 : 1;   // (a step's last frame)
    stairs_animation(m);
    state(m) = con_plr_state_idle_on_stairs;
    return true;
}

}  // namespace game::player
