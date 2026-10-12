#include "game/wide_gameplay.h"

#include <cstdlib>

#include "game/rewrite.h"
#include "game/room_map.h"
#include "names/val.h"

namespace game::wide {

int margin(const Machine& m) {
    if (m.tweaks.wide_margin == 0) return 0;
    if (m.ram[ram_main_script] != con_0018_gameplay) return 0;
    if (m.ram[ram_blk_scroll_type] & 0x80) return 0;
    return m.tweaks.wide_margin;
}

int object_x(const Machine& m, uint8_t slot) {
    return screen_x(m.ram[ram_obj_pos_X_lo + slot], m.ram[ram_obj_flags + slot] & con_obj_flag_01);
}

bool object_in_margin(const Machine& m, uint8_t slot) {
    int w = margin(m);
    if (w == 0 || !(m.ram[ram_obj_flags + slot] & con_obj_flag_01)) return false;
    return in_view(w, object_x(m, slot));
}

void set_object_x(Machine& m, uint8_t slot, int sx) {
    m.ram[ram_obj_pos_X_lo + slot] = uint8_t(sx);
    uint8_t& flags = m.ram[ram_obj_flags + slot];
    flags = (sx < 0 || sx > 0xFF) ? flags | con_obj_flag_01 : flags & uint8_t(~con_obj_flag_01);
}

void follow_x(Machine& m, uint8_t slot, uint8_t before) {
    int moved = int8_t(m.ram[ram_obj_pos_X_lo + slot] - before);
    int sx = screen_x(before, m.ram[ram_obj_flags + slot] & con_obj_flag_01) + moved;
    set_object_x(m, slot, sx);
}

void adopt_screen(Machine& m, uint8_t slot, int parent_x) {
    uint8_t x = m.ram[ram_obj_pos_X_lo + slot];
    int here = x, over = screen_x(x, true);
    set_object_x(m, slot, std::abs(over - parent_x) < std::abs(here - parent_x) ? over : here);
}

bool ring_holds(const Machine& m, int world) {
    int camera = m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo];
    int column = world >> 5, camera_column = camera >> 5;
    auto section = [&](int side) {   // relative to the camera's column
        return camera_column + int8_t(m.ram[ram_blk_section + side] - uint8_t(camera_column));
    };
    return column > section(0) && column < section(1);
}

uint8_t kind_beyond(const Machine& m, int world, uint8_t row) {
    return RoomMap::current(m).kind_at(m, world, row);
}

}  // namespace game::wide
