// The level objects $79-$8F (bank_84.asm, sub_0x00801C_object_handler_79_8F):
// platforms that move, swing or rotate, crushers, falling blocks, spike
// pieces; run after the other objects, each by its id. Many end in a
// level script (level_scripts.cpp).
//
// Their places are kept as 16-bit level positions and turned into screen
// positions every frame (sub_8627 / sub_8661, $0C-$0F); one a screen away
// past X $41-$BE goes, its slot in the loader's table (ram_0782) freed
// (sub_93A8). Handlers not rewritten yet run the original's code, with
// what its dispatch leaves: the handler in ram_0000, A its high byte, Y
// (id - $79) * 2, C clear.
#include "game/level_internal.h"

#include "game/bank80.h"
#include "game/fixed_bank.h"
#include "game/items.h"
#include "game/kernel.h"
#include "game/main_script.h"
#include "game/objects.h"
#include "game/rewrite.h"
#include "game/small_banks.h"
#include "recomp/rt.h"
#include "names/val.h"

namespace game::objects::level {

namespace {

uint16_t word(Machine& m, uint16_t at) { return uint16_t(m.read(at) | m.read(uint16_t(at + 1)) << 8); }

// sub_9439: shown and moving, or a screen away hidden.
void show_or_hide(Machine& m, uint8_t x) {
    uint8_t& flags = field(m, ram_obj_flags, x);
    if (flags & con_obj_flag_01)
        flags |= con_obj_flag_08 | con_obj_flag_not_visible;
    else
        flags = con_obj_flag_40;
}

// sub_9427: script `script` (keeping bit 7) from its start.
void set_script(Machine& m, uint8_t x, uint8_t script) {
    m.ram[ram_0000_t0AF] = script;
    field(m, ram_obj_ai_script, x) = uint8_t((field(m, ram_obj_ai_script, x) & 0x80) | script);
    field(m, ram_obj_ai_subscript, x) = 0;
}

// loc_93C4: gone (C clear) when ram_0000 says which side and the camera
// moves away from it; the loader's slot (ram_078F) freed and its edge
// (ram_07A1 by side) moved. Y: what the original leaves in it.
bool culled_by_side(Machine& m, uint8_t x, uint8_t& y) {
    uint8_t side = m.ram[ram_0000_t0AF];
    y = side;
    uint8_t loader = field(m, ram_078F, x);
    bool right = m.ram[ram_camera_movement_direction] != 0;
    if (right ? side != 0 : side == 0) return false;
    bool below = uint8_t(loader - m.ram[ram_07A1 + side]) & 0x80;
    if (right ? !below : below) m.ram[ram_07A1 + side] = loader;   // bra_93E4
    y = loader;   // bra_93EA
    m.ram[ram_0782 + loader] = 0;
    delete_object(m, x);
    return true;
}

// sub_93B6: a screen away and past $41-$BE (by `at`): culled.
bool culled_at(Machine& m, uint8_t x, uint8_t at, uint8_t& y) {
    if (at < 0x41 || at >= 0xBF) return false;
    if (!(at & 0x80)) m.ram[ram_0000_t0AF]++;
    return culled_by_side(m, x, y);
}

// sub_93A8 / sub_9398 / sub_9387: by its X, an X in ram_0001, its Y.
bool culled(Machine& m, uint8_t x, uint8_t at, uint8_t& y) {
    if (!(field(m, ram_obj_flags, x) & con_obj_flag_01)) return false;
    m.ram[ram_0000_t0AF] = 0;
    return culled_at(m, x, at, y);
}
bool culled(Machine& m, uint8_t x) {
    uint8_t y = 0;
    return culled(m, x, field(m, ram_obj_pos_X_lo, x), y);
}

// sub_93F7: from a swing table ($02, 64 entries by the angle's low 6 bits)
// the offsets across ($08) and down ($09), swapped for the second quarter
// ($06 set); $05 the direction across.
void swing_offsets(Machine& m, uint8_t angle) {
    uint16_t table = uint16_t(m.ram[ram_0002_t000_data] | m.ram[ram_0002_t000_data + 1] << 8);
    m.ram[ram_0004_t016] = angle;
    uint8_t k = angle & 0x3F;
    m.ram[ram_0005_t00B] = k;
    m.ram[ram_0008_t04B] = m.read(uint16_t(table + k));
    m.ram[ram_0009_t00C] = m.read(uint16_t(table + uint8_t(0x3F - k)));
    m.ram[ram_0005_t00C_flag] = 0;
    m.ram[ram_0006_t015_flag] = 0;
    if ((angle & 0x7F) < 0x40) return;
    std::swap(m.ram[ram_0008_t04B], m.ram[ram_0009_t00C]);
    m.ram[ram_0006_t015_flag] = 1;
}

// The second half turn: the other way both ways.
void flip_offsets(Machine& m) {
    m.ram[ram_0005_t00C_flag] ^= 1;
    m.ram[ram_0006_t015_flag] ^= 1;
}

// sub_8627 / sub_8661: X ($0C:$0D) and Y ($0E:$0F) on screen plus or minus
// the offsets; off the screen (high byte not 0): hidden.
void place_x(Machine& m, uint8_t x) {
    uint8_t& lo = m.ram[ram_000D_t010_cam_pos_lo];
    uint8_t& hi = m.ram[ram_000C_t019_cam_pos_hi];
    uint8_t d = m.ram[ram_0008_t04B];
    if (m.ram[ram_0005_t00C_flag]) {
        unsigned borrow = lo < d;
        lo = uint8_t(lo - d);
        hi = uint8_t(hi - borrow);
    } else {
        unsigned sum = lo + d;
        lo = uint8_t(sum);
        hi = uint8_t(hi + (sum >> 8));
    }
    if (hi != 0) field(m, ram_obj_flags, x) |= con_obj_flag_08 | con_obj_flag_not_visible;
    field(m, ram_obj_pos_X_lo, x) = lo;
}

void place_y(Machine& m, uint8_t x) {
    uint8_t& lo = m.ram[ram_000F_t013_lo];
    uint8_t& hi = m.ram[ram_000E_t017_hi];
    uint8_t d = m.ram[ram_0009_t00C];
    if (!m.ram[ram_0006_t015_flag]) {
        unsigned borrow = lo < d;
        lo = uint8_t(lo - d);
        hi = uint8_t(hi - borrow);
    } else {
        unsigned sum = lo + d;
        lo = uint8_t(sum);
        hi = uint8_t(hi + (sum >> 8));
    }
    if (hi != 0) field(m, ram_obj_flags, x) |= con_obj_flag_08 | con_obj_flag_not_visible;
    field(m, ram_obj_pos_Y_lo, x) = lo;
}

// A level position (lo, hi) relative to the camera into $0C:$0D.
void screen_x(Machine& m, uint16_t level_x) {
    unsigned cam = unsigned(m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]);
    uint16_t rel = uint16_t(level_x - cam);
    m.ram[ram_000D_t010_cam_pos_lo] = uint8_t(rel);
    m.ram[ram_000C_t019_cam_pos_hi] = uint8_t(rel >> 8);
}

// --- Swinging and turning platforms -------------------------------------------------------

// 7A: a platform on a turning arm (around object ram_obj_0634's angle in
// ram_obj_stun_timer; config 0 is the hub, turned by ram_obj_0646's
// weight, $20-$60).
void obj_7A(Machine& m, uint8_t x) {
    if (field(m, ram_obj_config, x) == 0) {
        m.ram[ram_0001_t06C_pos_X_lo] = uint8_t(field(m, ram_obj_pos_X_lo, x) + 0x08);   // (C clear from the dispatch)
        uint8_t y = 0;
        if (culled(m, x, m.ram[ram_0001_t06C_pos_X_lo], y)) {   // sub_9398
            field(m, ram_061D_obj, x) = 0xFF;
            return;
        }
    }
    uint8_t hub = field(m, ram_obj_0634, x);
    if (field(m, ram_061D_obj, hub) == 0xFF) {
        delete_object(m, x);
        return;
    }
    if (field(m, ram_obj_config, x) != 0) field(m, ram_obj_stun_timer, x) = field(m, ram_obj_stun_timer, hub);
    field(m, ram_obj_0658_damage_type, x) = 0x01;
    if (field(m, ram_obj_config, x) == 0) {
        uint8_t weight = field(m, ram_obj_0646, x);
        if (weight != field(m, ram_05D8_t007, x)) {
            field(m, ram_05D8_t007, x) = weight;
            play_sound(m, con_sfx_06);
        }
        if (weight != 0) {
            uint8_t a = uint8_t(((weight & 0x07) ? 0x01 : 0xFF) + field(m, ram_obj_stun_timer, x));
            if (a < 0x20) a = 0x20;
            if (a >= 0x61) a = 0x60;
            field(m, ram_obj_stun_timer, x) = a;
        }
    }
    uint8_t shape = m.ram[ram_0000_t08F] = m.read(uint16_t(lbl::tbl_853F + field(m, ram_obj_config, x)));
    uint16_t table = word(m, uint16_t(lbl::tbl_8561 + (shape & 0x0F) * 2));
    m.ram[ram_0002_t000_data] = uint8_t(table);
    m.ram[ram_0002_t000_data + 1] = uint8_t(table >> 8);
    swing_offsets(m, field(m, ram_obj_stun_timer, field(m, ram_obj_0634, x)));
    if (shape & 0x80) flip_offsets(m);
    uint8_t k = uint8_t(field(m, ram_061D_obj, x) * 2);
    m.ram[ram_000F_t013_lo] = m.read(uint16_t(lbl::tbl_8553 + k));
    m.ram[ram_000E_t017_hi] = m.read(uint16_t(lbl::tbl_8553 + k + 1));
    screen_x(m, word(m, uint16_t(lbl::tbl_8545 + k)));
    field(m, ram_obj_flags, x) &= uint8_t(~(con_obj_flag_08 | con_obj_flag_not_visible));
    place_x(m, x);
    place_y(m, x);
    field(m, ram_obj_facing, x) = 0;
    uint8_t angle = field(m, ram_obj_stun_timer, x);
    uint8_t set = angle < 0x40 ? m.read(uint16_t(lbl::tbl_8527 + (uint8_t(angle + 4) >> 3)))
                               : m.read(uint16_t(lbl::tbl_8530 + (uint8_t(0x84 - angle) >> 3)));
    prepare_animation(m, x, con_obj_type_0C, set);
}

// 7F: a pendulum (config 0, the pivot; the others hang from it, swinging
// $60-$9F with a speed by the angle, tbl_8F11).
void obj_7F(Machine& m, uint8_t x) {
    field(m, ram_obj_0658_damage_type, x) = 0;
    auto pivot = [&] {   // sub_8ED6
        uint8_t k = uint8_t(field(m, ram_obj_0634, x) * 2);
        m.ram[ram_000F_t013_lo] = m.read(uint16_t(lbl::tbl_8EFD + k));
        m.ram[ram_000E_t017_hi] = m.read(uint16_t(lbl::tbl_8EFD + k + 1));
        screen_x(m, word(m, uint16_t(lbl::tbl_8F07 + k)));
    };
    if (field(m, ram_obj_config, x) == 0) {
        m.ram[ram_0010_t017_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);
        m.ram[ram_0011_t01C_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, x);
        field(m, ram_obj_0658_damage_type, x) = 0x01;
        m.ram[ram_0012_t00C] = field(m, ram_obj_0634, x);
        pivot();
        if (m.ram[ram_000C_t019_cam_pos_hi] != 0) {
            m.ram[ram_0000_t0AF] = 0;
            uint8_t y = 0;
            if (culled_at(m, x, m.ram[ram_000D_t010_cam_pos_lo], y)) {
                m.ram[ram_07EC + m.ram[ram_0012_t00C]] = 0xFF;
                return;
            }
        }
    }
    if (m.ram[ram_07EC + field(m, ram_obj_0634, x)] == 0xFF) {
        delete_object(m, x);
        return;
    }
    uint8_t& timer = field(m, ram_05D8_t007, x);
    if (timer == 0) {
        unsigned half = field(m, ram_obj_0646, x) + 0x80;
        field(m, ram_obj_0646, x) = uint8_t(half);
        uint8_t a = uint8_t(field(m, ram_061D_obj, x) + field(m, ram_obj_stun_timer, x) + (half >> 8));
        if (a < 0x60) {
            field(m, ram_061D_obj, x) ^= 0xFF;
            a = 0x60;
        }
        if (a >= 0xA0) {
            field(m, ram_061D_obj, x) ^= 0xFF;
            a = 0x9F;
        }
        field(m, ram_obj_stun_timer, x) = a;
        uint8_t d = a >= 0x80 ? uint8_t(a - 0x80) : uint8_t(0x80 - a);
        timer = m.read(uint16_t(lbl::tbl_8F11 + (d >> 1)));
    } else {
        timer--;
    }
    uint16_t set = word(m, uint16_t(lbl::tbl_8F26 + m.read(uint16_t(lbl::tbl_8F21_index + field(m, ram_obj_0634, x)))));
    m.ram[ram_0000_t018_data] = uint8_t(set);
    m.ram[ram_0000_t018_data + 1] = uint8_t(set >> 8);
    uint16_t table = word(m, uint16_t(set + uint8_t(field(m, ram_obj_config, x) * 2)));
    m.ram[ram_0002_t000_data] = uint8_t(table);
    m.ram[ram_0002_t000_data + 1] = uint8_t(table >> 8);
    swing_offsets(m, field(m, ram_obj_stun_timer, x));
    if (m.ram[ram_0004_t016] >= 0x80) flip_offsets(m);
    pivot();
    field(m, ram_obj_flags, x) = con_obj_flag_00;
    place_x(m, x);
    place_y(m, x);
    if (field(m, ram_obj_flags, x) != 0) field(m, ram_obj_flags, x) |= con_obj_flag_01;
    uint8_t angle = field(m, ram_obj_stun_timer, x);
    field(m, ram_obj_facing, x) = angle < 0x80 ? 1 : 0;
    if (field(m, ram_obj_config, x) != 0) {
        uint8_t k = uint8_t(uint8_t(angle - 0x60 + 0x04) >> 3);
        if (k >= 0x05) {
            m.ram[ram_0000_t08E] = k;
            k = uint8_t(0x08 - k);
        }
        prepare_animation(m, x, con_obj_type_0C, uint8_t(k + 0x22));
        animate(m, x);
        return;
    }
    field(m, ram_obj_spd_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) - m.ram[ram_0010_t017_pos_X_lo]);
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) - m.ram[ram_0011_t01C_pos_Y_lo]);
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
    field(m, ram_obj_facing, x) = 1;
    prepare_animation(m, x, con_obj_type_0C, 0x27);
    animate(m, x);
}

// 80: a platform turning with its partner (ram_061D) by 1/512 turns, its
// speed the move (to carry the player); config picks the arm (tbl_92D3 /
// tbl_92EB) and the way round (tbl_92BB).
void obj_80(Machine& m, uint8_t x) {
    if (field(m, ram_obj_id, field(m, ram_061D_obj, x)) == 0) {
        delete_object(m, x);
        return;
    }
    m.ram[ram_0012_t014_pos_X_lo] = m.ram[ram_0010_tFFC_useless] = field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_0013_t008_pos_Y_lo] = m.ram[ram_0011_t00F_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, x);
    field(m, ram_obj_0658_damage_type, x) = 0;
    uint8_t config = field(m, ram_obj_config, x);
    bool shaped = m.read(uint16_t(lbl::tbl_92AF_index + config)) != 0;
    uint8_t& angle = field(m, ram_obj_stun_timer, x);
    uint8_t& sub = field(m, ram_obj_0634, x);
    if (m.read(uint16_t(lbl::tbl_92BB + config)) != 0) {
        if (shaped && angle == 0xAA) angle = 0x55;
        if (sub < 0x80) angle--;
        sub = uint8_t(sub - 0x80);
    } else {
        if (shaped && angle == 0x55) angle = 0xAA;
        if (sub >= 0x80) angle++;
        sub = uint8_t(sub + 0x80);
    }
    if (field(m, ram_obj_066A, x) != 0) {   // hit: its piece in the table goes
        field(m, ram_obj_066A, x) = 0;
        uint8_t k = m.read(uint16_t(lbl::tbl_92C7 + config));
        m.ram[ram_07EC + k] = 0;
        m.ram[ram_07ED + k] = 0x80;
    }
    uint16_t table = word(m, uint16_t(lbl::tbl_9303 + m.read(uint16_t(lbl::tbl_92AF_index + config))));
    m.ram[ram_0002_t000_data] = uint8_t(table);
    m.ram[ram_0002_t000_data + 1] = uint8_t(table >> 8);
    swing_offsets(m, angle);
    if (m.ram[ram_0004_t016] >= 0x80) flip_offsets(m);
    uint8_t k = uint8_t(config * 2);
    m.ram[ram_000F_t013_lo] = m.read(uint16_t(lbl::tbl_92D3 + k));
    m.ram[ram_000E_t017_hi] = m.read(uint16_t(lbl::tbl_92D3 + k + 1));
    m.ram[ram_000D_t010_cam_pos_lo] = m.read(uint16_t(lbl::tbl_92EB + k));
    m.ram[ram_000C_t019_cam_pos_hi] = m.read(uint16_t(lbl::tbl_92EB + k + 1));
    if (m.ram[ram_blk_scroll_type] & 0x80) {
        // sub_9296: the camera in 240-line screens ($10 per screen less).
        uint8_t cam_hi = m.ram[ram_cam_pos_hi], cam_lo = m.ram[ram_cam_pos_lo];
        m.ram[ram_0010_t01A_hi] = uint8_t((cam_hi + 1) << 4);
        unsigned borrow = cam_lo < m.ram[ram_0010_t01A_hi];
        m.ram[ram_0011_t010_lo] = uint8_t(cam_lo - m.ram[ram_0010_t01A_hi]);
        m.ram[ram_0010_t01A_hi] = uint8_t(cam_hi - borrow);
        uint16_t y16 = uint16_t(m.ram[ram_000E_t017_hi] << 8 | m.ram[ram_000F_t013_lo]);
        y16 = uint16_t(y16 - (m.ram[ram_0010_t01A_hi] << 8 | m.ram[ram_0011_t010_lo]));
        m.ram[ram_000F_t013_lo] = uint8_t(y16);
        m.ram[ram_000E_t017_hi] = uint8_t(y16 >> 8);
    } else {
        screen_x(m, uint16_t(m.ram[ram_000C_t019_cam_pos_hi] << 8 | m.ram[ram_000D_t010_cam_pos_lo]));
    }
    field(m, ram_obj_flags, x) = con_obj_flag_00;
    place_x(m, x);
    place_y(m, x);
    field(m, ram_obj_spd_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) - m.ram[ram_0012_t014_pos_X_lo]);
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) - m.ram[ram_0013_t008_pos_Y_lo]);
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
    if (config != 0 && field(m, ram_obj_pos_Y_lo, x) >= 0xE1) field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_not_visible;
    field(m, ram_obj_facing, x) = angle < 0x80 ? 1 : 0;
    uint8_t f = uint8_t(uint8_t(angle + 4) >> 3);
    if (f >= 0x12) {
        m.ram[ram_0000_t0AE] = f;
        f = uint8_t(0x20 - f);
    }
    field(m, ram_obj_anim_id, x) = uint8_t((f & 0xFE) + 0x36);
    field(m, ram_obj_type, x) = con_obj_type_0C;
}

// --- The moving bridge (object $79) -----------------------------------------------------

// loc_83C4: shown (or hidden a screen away), then its script ($03: as 81).
void obj_81(Machine& m, uint8_t x);
void bridge_script(Machine& m, uint8_t x) {
    show_or_hide(m, x);
    if (field(m, ram_obj_ai_script, x) == 0x03) {
        obj_81(m, x);
        return;
    }
    run_level_script(m, x);
}

// sub_8366: the next piece ($79, script 1) at its place while ram_07ED
// counts down; it moves 16 on (a screen over when X wraps) and waits
// ram_061D:config frames ($C, $F outside the Causeway).
void bridge_piece(Machine& m, uint8_t x) {
    uint8_t i = spawn_at(m, x, 0x79);
    if (!i) {
        bridge_script(m, x);
        return;
    }
    m.ram[ram_07ED]--;
    field(m, ram_obj_flags, i) = uint8_t((field(m, ram_obj_flags, x) & ~(con_obj_flag_08 | con_obj_flag_not_visible)) | con_obj_flag_40);   // sub_841B
    field(m, ram_obj_config, i) = 0;
    field(m, ram_061D_obj, i) = 0;
    m.ram[ram_0017_t01B_object_index] = x;
    prepare_animation(m, i, con_obj_type_0E, 0x09);
    animate(m, i);
    set_script(m, i, 0x01);
    unsigned px = field(m, ram_obj_pos_X_lo, x) + 0x10;
    field(m, ram_obj_pos_X_lo, x) = uint8_t(px);
    if (px > 0xFF) field(m, ram_obj_flags, x) = uint8_t(((field(m, ram_obj_flags, x) & con_obj_flag_01) ^ con_obj_flag_01) | con_obj_flag_08 | con_obj_flag_not_visible);
    field(m, ram_061D_obj, x) = m.ram[ram_blk_id_hi] == 0x05 ? 0x0C : 0x0F;
    field(m, ram_obj_config, x) = 0;
}

// sub_AF64: a screen away to the left within the sections drawn ahead
// (ram_section_ahead, 32-pixel ones).
bool beyond_drawn(Machine& m, uint8_t x) {
    if (!(field(m, ram_obj_flags, x) & con_obj_flag_01)) return false;
    uint8_t px = field(m, ram_obj_pos_X_lo, x);
    if (px >= 0x80) return false;
    unsigned at = unsigned((m.ram[ram_cam_pos_hi] + 1) << 8) + m.ram[ram_cam_pos_lo] + px;
    m.ram[ram_000F_t008_hi] = uint8_t(at >> 8);
    m.ram[ram_000E_t010_lo] = uint8_t(uint8_t(at >> 3) >> 2);
    return uint8_t(m.ram[ram_000E_t010_lo] - 1) >= m.ram[ram_section_ahead];
}

// 79: the moving bridge (the Causeway's and another): pieces laid one
// after another (ram_07ED left; $14 / $30 in all) with a pause between;
// once the player is past (tbl_83FA + $40) the laying stops (ram_00C8).
void obj_79(Machine& m, uint8_t x) {
    field(m, ram_obj_0658_damage_type, x) = 0x01;
    field(m, ram_obj_066A, x) = 0;
    field(m, ram_obj_flags, x) |= con_obj_flag_08 | con_obj_flag_not_visible;
    field(m, ram_obj_spr_A, x) = 0x02;
    bool causeway = m.ram[ram_blk_id_hi] == 0x05;
    m.ram[ram_0000_t072] = causeway ? 0x14 : 0x30;
    uint8_t& lo = field(m, ram_061D_obj, x);
    uint8_t& hi = field(m, ram_obj_config, x);
    if (m.ram[ram_07ED] == m.ram[ram_0000_t072]) {
        if ((lo | hi) == 0) goto idle;
        unsigned plr = unsigned(m.ram[ram_cam_pos_hi] << 8 | m.ram[ram_cam_pos_lo]) + m.ram[ram_plr_pos_X_lo];
        uint16_t start = uint16_t(m.read(uint16_t(lbl::tbl_83FA + (causeway ? 0 : 2))) | m.read(uint16_t(lbl::tbl_83FA + (causeway ? 1 : 3))) << 8);
        unsigned d = (plr & 0xFFFF) - start;
        m.ram[ram_0000_t073_lo] = uint8_t(d);
        m.ram[ram_0001_t03B_hi] = uint8_t(d >> 8);
        if ((plr & 0xFFFF) < start) goto wait;   // bra_8345
        if (m.ram[ram_0001_t03B_hi] == 0 && m.ram[ram_0000_t073_lo] < 0x40) goto wait;
        m.ram[ram_00C8_flag] = 0x01;   // bra_8308
        lo = 0;
        hi = 0;
    }
    if ((lo | hi) == 0) goto idle;   // bra_8314
    if (--lo == 0xFF) hi--;
    {
        // sub_83FE: a screen away, keep X from $80 to $DF on the screen's far side.
        uint8_t& px = field(m, ram_obj_pos_X_lo, x);
        if ((field(m, ram_obj_flags, x) & con_obj_flag_01) && (px & 0x80) && (px & 0xF0) < 0xE0) px = uint8_t((px & 0x0F) | 0xE0);
    }
    if (field(m, ram_obj_ai_script, x) & 0x7F) return;
    if (beyond_drawn(m, x)) {
        m.ram[ram_00B3_flag] = 0x01;
        m.ram[ram_0000_t0AF] = 0;
        bridge_piece(m, x);
        uint8_t y = 0;
        culled_by_side(m, x, y);
        return;
    }
wait:   // bra_8345
    if (!culled(m, x)) prepare_animation(m, x, con_obj_type_0E, 0x09);
    return;
idle:   // bra_8352
    if (field(m, ram_obj_ai_script, x) & 0x7F) {
        bridge_script(m, x);
        return;
    }
    if (m.ram[ram_07ED] == 0x01) {
        m.ram[ram_00B3_flag] = 0x01;
        set_script(m, x, 0x01);
        return;
    }
    bridge_piece(m, x);
}

// 85: a sparkle on a turning platform: a sound every $2A frames (those with
// a shape), hidden; culled by height (ram_061D set) or by X.
void obj_85(Machine& m, uint8_t x) {
    if (m.read(uint16_t(lbl::tbl_92AF_index + field(m, ram_obj_0634, x))) != 0 && field(m, ram_obj_0646, x) >= 0x2A) {
        play_sound(m, con_sfx_0E);
        field(m, ram_obj_0646, x) = 0;
    }
    field(m, ram_obj_0646, x)++;
    field(m, ram_obj_flags, x) |= con_obj_flag_08 | con_obj_flag_not_visible;
    field(m, ram_obj_anim_id, x) = 0x88;
    uint8_t y = 0;
    if (field(m, ram_061D_obj, x) != 0)
        culled(m, x, field(m, ram_obj_pos_Y_lo, x), y);   // sub_9387
    else
        culled(m, x);
}

// --- Spawned pieces ------------------------------------------------------------------------

// sub_8707: object $83 (a falling piece, script $08) above, from its run
// of places (tbl_87C6 / tbl_87D6 in the Mountain Range's 0A-02) along
// ram_061D's span (tbl_87E6-tbl_87F8); none past the span or off the
// screen.
void drop_piece(Machine& m, uint8_t x) {
    uint8_t i = spawn_at(m, x, 0x83);
    if (!i) return;
    m.ram[ram_0004_t017] = i;
    uint8_t config = field(m, ram_obj_config, x);
    bool range = m.ram[ram_blk_id_hi] == 0x0A && m.ram[ram_blk_id_lo] == 0x02;
    m.ram[ram_0000_t090] = m.read(uint16_t((range ? lbl::tbl_87D6 : lbl::tbl_87C6) + config));
    uint8_t k = uint8_t(field(m, ram_061D_obj, x) * 2);
    m.ram[ram_0003_t015_pos_fr] = m.read(uint16_t(lbl::tbl_87E6 + k));
    m.ram[ram_0002_t04D_pos_lo] = m.read(uint16_t(lbl::tbl_87E6 + k + 1));
    m.ram[ram_000B_t010_pos_fr] = m.read(uint16_t(lbl::tbl_87F8 + k));
    m.ram[ram_000A_t02A_pos_lo] = m.read(uint16_t(lbl::tbl_87F8 + k + 1));
    bool vertical = m.ram[ram_blk_scroll_type] & 0x80;
    if (vertical && m.ram[ram_cam_pos_hi] == 0 && m.ram[ram_cam_pos_lo] < 0x90) m.ram[ram_0003_t015_pos_fr] = 0x40;
    unsigned lo = m.ram[ram_0000_t090] + m.ram[ram_0003_t015_pos_fr];
    m.ram[ram_0003_t015_pos_fr] = uint8_t(lo);
    m.ram[ram_0002_t04D_pos_lo] = uint8_t(m.ram[ram_0002_t04D_pos_lo] + (lo >> 8));
    uint16_t at = uint16_t(m.ram[ram_0002_t04D_pos_lo] << 8 | m.ram[ram_0003_t015_pos_fr]);
    uint16_t end = uint16_t(m.ram[ram_000A_t02A_pos_lo] << 8 | m.ram[ram_000B_t010_pos_fr]);
    bool keep = at < end;
    if (keep && !vertical) {
        unsigned borrow = m.ram[ram_0003_t015_pos_fr] < m.ram[ram_cam_pos_lo];
        m.ram[ram_0003_t015_pos_fr] = uint8_t(m.ram[ram_0003_t015_pos_fr] - m.ram[ram_cam_pos_lo]);
        m.ram[ram_0002_t04D_pos_lo] = uint8_t(m.ram[ram_0002_t04D_pos_lo] - m.ram[ram_cam_pos_hi] - borrow);
        keep = m.ram[ram_0002_t04D_pos_lo] == 0;
    }
    if (!keep) {   // bra_8783
        m.ram[ram_0000_t091] = x;
        delete_object(m, i);
        return;
    }
    field(m, ram_obj_flags, i) = con_obj_flag_40;
    field(m, ram_obj_pos_X_lo, i) = m.ram[ram_0003_t015_pos_fr];
    field(m, ram_obj_pos_Y_lo, i) = 0x30;
    field(m, ram_obj_ai_script, i) = m.ram[ram_0008_t05E];
    field(m, ram_obj_spr_A, i) = 0;
    m.ram[ram_000F_t00E_save_X] = x;
    prepare_animation(m, i, m.ram[ram_000C_t011_obj_type], m.ram[ram_000D_t00B]);
    if (m.ram[ram_0008_t05E] == 0x08 && block_at_object(m, i, 0x00, 0x20) != 0) delete_object(m, i);
}

// 7B / 7C: a dropper (hidden): every while (tbl_86F7 in turn) a piece
// (script 8; 7C's 9-$0B by ram_061D, sprite set $35 / $29).
void dropper(Machine& m, uint8_t x) {
    if (culled(m, x)) return;
    uint8_t& timer = field(m, ram_05D8_t007, x);
    if (timer == 0) {
        drop_piece(m, x);
        uint8_t& turn = field(m, ram_obj_config, x);
        turn = uint8_t((turn + 1) & 0x0F);
        timer = m.read(uint16_t(lbl::tbl_86F7 + turn));
    }
    timer--;
    field(m, ram_obj_flags, x) |= con_obj_flag_08 | con_obj_flag_not_visible;
}
void obj_7B(Machine& m, uint8_t x) {
    if (m.ram[ram_blk_scroll_type] & 0x80) field(m, ram_obj_pos_X_lo, x) = 0x30;
    m.ram[ram_000C_t011_obj_type] = con_obj_type_0C;
    m.ram[ram_000D_t00B] = 0x35;
    m.ram[ram_0008_t05E] = 0x08;
    dropper(m, x);
}
void obj_7C(Machine& m, uint8_t x) {
    m.ram[ram_000C_t011_obj_type] = con_obj_type_0C;
    m.ram[ram_000D_t00B] = 0x29;
    uint8_t script = uint8_t(0x09 + field(m, ram_061D_obj, x));
    if (script >= 0x0C) script--;
    m.ram[ram_0008_t05E] = script;
    dropper(m, x);
}

// sub_8892: on the block grid (vertically by the camera), still.
void land(Machine& m, uint8_t x) {
    uint8_t& y = field(m, ram_obj_pos_Y_lo, x);
    if (!(m.ram[ram_blk_scroll_type] & 0x80)) {
        y = uint8_t((y & 0xF0) | 0x08);
    } else {
        uint8_t cam = m.ram[ram_cam_pos_lo];
        y = uint8_t(((y + cam) & 0xF0) - cam + 0x0B);
    }
    clear_object_speed(m, x);
}

// 83: a falling piece: gone a screen away or at the bottom; hurts (damage
// $10) once falling in scripts 8 (step 1) and $0C (step $10), landing on a
// block (script $0C first skips to step $1B if it starts in one).
void obj_83(Machine& m, uint8_t x) {
    if ((field(m, ram_obj_flags, x) & con_obj_flag_01) || field(m, ram_obj_pos_Y_lo, x) >= 0xF8) {
        delete_object(m, x);
        return;
    }
    field(m, ram_obj_0658_damage_type, x) = 0;
    field(m, ram_obj_flags, x) |= con_obj_flag_40;
    uint8_t script = field(m, ram_obj_ai_script, x);
    uint8_t& step = field(m, ram_obj_ai_subscript, x);
    bool falling;
    if (script == 0x08) {
        falling = step == 0x01;
    } else {
        if (script == 0x0C && step == 0 && block_at_object(m, x, 0x04, 0x08) != 0) step = 0x1B;
        falling = step == 0x10;
    }
    if (falling) {   // loc_8857
        field(m, ram_obj_0658_damage_type, x) = 0x10 + 0x00;
        if (block_at_object(m, x, 0x04, 0x08) != 0) {
            land(m, x);
            if (step != 0x01 && m.ram[ram_blk_id_hi] == 0x0A && m.ram[ram_blk_id_lo] == 0 &&
                (field(m, ram_obj_pos_X_lo, x) & 0xF0) == 0x80 && field(m, ram_obj_pos_Y_lo, x) >= 0xB0) {
                delete_object(m, x);
                return;
            }
            step++;
        }
    }
    run_level_script(m, x);
}

// 81: a piece falling off the bottom: on (step 2 to 3), letting go of the
// player standing on it.
void obj_81(Machine& m, uint8_t x) {
    show_or_hide(m, x);
    uint8_t& step = field(m, ram_obj_ai_subscript, x);
    if (step == 0x02 && field(m, ram_obj_pos_Y_lo, x) >= 0xF8) {
        step++;
        if (m.ram[ram_0081_damage_type] != 0 && x == m.ram[ram_0091_object_index]) m.ram[ram_0081_damage_type] = 0;
    }
    run_level_script(m, x);
}

// 7D / 82: a flipping platform: when the player lands on it from a jump
// or knockback (within 32 above, 18 across) it flips (tbl_8A01 script,
// tbl_8A04 / tbl_8A07 sprites) the way it is pushed; 82 hurts (damage
// $11) from the side away from config. At the screen's sides its tiles are
// drawn (6502: sub_9B00 / loc_9792).
void flipper(Machine& m, uint8_t x, uint8_t y) {
    if (culled(m, x, field(m, ram_obj_pos_X_lo, x), y)) return;   // (its checks can leave the side in Y)
    field(m, ram_obj_spr_A, x) = 0x02;
    m.ram[ram_0000_t0B8] = field(m, ram_061D_obj, x);
    field(m, ram_061D_obj, x) = m.ram[ram_plr_state];
    uint8_t script = field(m, ram_obj_ai_script, x);
    if (script != 0) {   // loc_89AD
        if (script == 0x07 && field(m, ram_obj_ai_subscript, x) >= 0x02) field(m, ram_obj_0658_damage_type, x) = 0;
        run_level_script(m, x);
        return;
    }
    bool flip = false;
    uint8_t px = m.ram[ram_plr_pos_X_lo], ox = field(m, ram_obj_pos_X_lo, x);
    uint8_t py = m.ram[ram_plr_pos_Y_lo], oy = field(m, ram_obj_pos_Y_lo, x);
    if (!(field(m, ram_obj_flags, x) & con_obj_flag_01) && py < oy && uint8_t(oy - py) < 0x20 &&
        (px >= ox ? uint8_t(px - ox) : uint8_t(ox - px)) < 0x12) {
        uint8_t was = m.ram[ram_0000_t0B8], now = m.ram[ram_plr_state];
        if (was == con_plr_state_knockback || was == con_plr_state_jump || was == con_plr_state_normal_atk_jump || was == con_plr_state_subw_atk_jump)
            flip = now != was;
    }
    if (flip) {   // bra_896C (sub_944F)
        uint8_t side = px >= ox ? 0 : 1;
        m.ram[ram_0000_t0AC_obj_facing] = side;
        m.ram[ram_0001_t03D_pos_X_lo_distance] = px >= ox ? uint8_t(px - ox) : uint8_t(ox - px);
        field(m, ram_obj_facing, x) = field(m, ram_obj_config, x) ? side : uint8_t(side ^ 1);
        if (m.ram[ram_0001_t03D_pos_X_lo_distance] >= 0x01) {
            play_sound(m, con_sfx_rotate_platform);
            field(m, ram_obj_flags, x) &= con_obj_flag_01;
            m.ram[ram_0000_t0AA] = m.read(uint16_t(lbl::tbl_8A01 + y));
            m.ram[ram_0001_t021] = m.read(uint16_t(lbl::tbl_8A04 + y));
            prepare_animation(m, x, m.read(uint16_t(lbl::tbl_8A07 + y)), m.ram[ram_0001_t021]);
            set_script(m, x, m.ram[ram_0000_t0AA]);
            return;
        }
    }
    field(m, ram_obj_flags, x) |= con_obj_flag_08 | con_obj_flag_not_visible;   // loc_89C3
    uint8_t col = field(m, ram_obj_pos_X_lo, x) & 0xF0;
    if (col == 0x00 || col == 0xF0) {
        m.ram[ram_0000_t071] = y;
        uint8_t k = uint8_t(y * 3);
        m.ram[ram_0008_t064] = m.read(uint16_t(lbl::tbl_8A0A + k));
        m.ram[ram_0009_t022] = m.read(uint16_t(lbl::tbl_8A0A + k + 1));
        m.ram[ram_000A_t035_loop_counter] = m.read(uint16_t(lbl::tbl_8A0A + k + 2));
        object_block_address(m, x);   // sub_9B00
        write_block_tiles(m, x);       // loc_9792
        return;
    }
    m.ram[ram_0001_t01F] = m.read(uint16_t(lbl::tbl_8A04 + y));
    prepare_animation(m, x, m.read(uint16_t(lbl::tbl_8A07 + y)), m.ram[ram_0001_t01F]);
}
void obj_7D(Machine& m, uint8_t x) {
    field(m, ram_obj_0658_damage_type, x) = 0x01;
    flipper(m, x, 0);
}
void obj_82(Machine& m, uint8_t x) {
    field(m, ram_obj_0658_damage_type, x) = 0x01;
    m.ram[ram_0000_t0B1] = m.ram[ram_plr_pos_Y_lo] >= field(m, ram_obj_pos_Y_lo, x) ? 1 : 0;
    if (field(m, ram_obj_config, x) != m.ram[ram_0000_t0B1]) field(m, ram_obj_0658_damage_type, x) = 0x10 + 0x01;
    flipper(m, x, uint8_t(1 + field(m, ram_obj_config, x)));
}

// --- Rising and sinking blocks (objects $7E / $84) ------------------------------------------

// sub_8BDD: the block's sprite (set $3C in the Castle Tower, else $28).
void block_sprite(Machine& m, uint8_t x) {
    prepare_animation(m, x, con_obj_type_0C, m.ram[ram_blk_id_hi] == 0x0D ? 0x3C : 0x28);
}

// 7E / 84: a block moving between two heights (tbl_8BEF top, tbl_8BFB
// bottom; ram_061D the way): drawn into the nametable ones (tbl_8C07)
// step 8 pixels every 16 frames and are drawn as they go (sub_8C2B), the
// others glide (1/2 up, 2 down) as sprites, waiting $20 frames at the
// ends. A drawn one a screen away is drawn whole (sub_8CCF) when the
// player faces it and its section is being drawn.
void obj_7E(Machine& m, uint8_t x) {
    if (culled(m, x)) return;
    uint8_t config = field(m, ram_obj_config, x);
    uint8_t& flags = field(m, ram_obj_flags, x);
    if ((flags & con_obj_flag_01) && m.read(uint16_t(lbl::tbl_8C07 + config)) != 0) {
        uint8_t side = m.ram[ram_plr_facing] ^ 1;
        m.ram[ram_0000_t070] = m.ram[ram_blk_section + side];
        m.ram[ram_0001_t01B] = m.ram[ram_blk_drawing + side];
        if (m.read(uint16_t(lbl::tbl_8C13 + config)) == m.ram[ram_0000_t070] && m.ram[ram_0001_t01B] != 0) {
            if (field(m, ram_obj_0634, x) != 0 || (m.ram[ram_00A3_frm_cnt] & 0x01)) return;
            field(m, ram_obj_0634, x) = 0x01;
            m.ram[ram_0016_t005_save_X] = x;
            draw_block_whole(m, x);
            m.ram[ram_0012_tFFE_useless] = m.read(uint16_t(lbl::tbl_8C07 + config));
            field(m, ram_obj_pos_Y_lo, x) = m.read(uint16_t(lbl::tbl_8BEF_pos_Y_lo + config));
            field(m, ram_061D_obj, x) = 0;
            field(m, ram_05D8_obj, x) = 0x04;
            return;
        }
    }
    field(m, ram_obj_0634, x) = 0;   // bra_8A76
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
    if (flags & con_obj_flag_01)
        flags |= con_obj_flag_08 | con_obj_flag_not_visible;
    else
        flags &= uint8_t(~(con_obj_flag_08 | con_obj_flag_not_visible));
    m.ram[ram_0012_t013_flag] = m.read(uint16_t(lbl::tbl_8C07 + config));
    bool drawn = m.ram[ram_0012_t013_flag] != 0;
    m.ram[ram_0000_t0B9_pos_Y_lo] = m.ram[ram_0010_tFFB_useless] = m.read(uint16_t(lbl::tbl_8BEF_pos_Y_lo + config));
    m.ram[ram_0001_t06D_pos_Y_lo] = m.ram[ram_0011_t01E_pos_Y_lo] = m.read(uint16_t(lbl::tbl_8BFB_pos_Y_lo + config));
    m.ram[ram_0013_t010] = field(m, ram_061D_obj, x);
    uint8_t& timer = field(m, ram_05D8_obj, x);
    uint8_t& y = field(m, ram_obj_pos_Y_lo, x);
    uint8_t a;
    if (m.ram[ram_0013_t010] != 0) {   // going up
        if (drawn) {
            if (timer == 0) {
                y = uint8_t(y - 0x08);
                timer = 0x10;
            }
            timer--;
            a = y;
        } else if (timer != 0) {
            timer--;
            a = y;
        } else {
            uint8_t& fr = field(m, ram_obj_pos_Y_fr, x);
            unsigned borrow = fr < 0x80;
            fr = uint8_t(fr - 0x80);
            a = uint8_t(y - borrow);
        }
        if (a < m.ram[ram_0000_t0B9_pos_Y_lo]) {   // the top: turn
            field(m, ram_061D_obj, x) ^= 0xFF;
            timer = 0x20;
            a = m.ram[ram_0000_t0B9_pos_Y_lo];
        }
    } else {   // going down
        if (drawn) {
            if (timer == 0) {
                field(m, ram_obj_stun_timer, x) = field(m, ram_061D_obj, x);
                y = uint8_t(y + 0x08);
                timer = 0x04;
            }
            timer--;
            a = y;
        } else if (timer != 0) {
            timer--;
            a = y;
        } else {
            a = uint8_t(y + 0x02);   // (pos_Y_fr + 0: no carry)
        }
        if (a >= m.ram[ram_0001_t06D_pos_Y_lo]) {   // the bottom: turn
            field(m, ram_061D_obj, x) ^= 0xFF;
            m.ram[ram_0013_t010] = field(m, ram_061D_obj, x);
            if (!drawn) timer = 0x20;
            a = --m.ram[ram_0001_t06D_pos_Y_lo];
        }
    }
    y = a;
    block_sprite(m, x);
    if (!drawn) return;
    flags |= con_obj_flag_08 | con_obj_flag_not_visible;
    object_block_address(m, x);
    uint16_t offset = (y & 0x08) ? 0xFFDE : 0xFFBE;
    if (m.ram[ram_0013_t010]) offset = uint16_t(offset + 0x20);
    m.ram[ram_0001_t03E_lo] = uint8_t(offset);
    m.ram[ram_0000_t0AD_hi] = uint8_t(offset >> 8);
    uint16_t ppu = uint16_t((m.ram[ram_0004_t014_ppu_hi] << 8 | m.ram[ram_0005_t00A_ppu_lo]) + offset);
    m.ram[ram_0005_t00A_ppu_lo] = uint8_t(ppu);
    m.ram[ram_0004_t014_ppu_hi] = uint8_t(ppu >> 8);
    if (m.ram[ram_0013_t010]) {
        m.ram[ram_0001_t06E] = y & 0xF8;
        m.ram[ram_0000_t092_tiles_counter] = 0x03;
        uint8_t rows = uint8_t(uint8_t(m.ram[ram_0011_t01E_pos_Y_lo] - m.ram[ram_0001_t06E]) >> 3);
        if (rows < 0x03) m.ram[ram_0000_t092_tiles_counter] = m.read(uint16_t(lbl::tbl_8BEC_tiles_counter + rows));
        m.ram[ram_0008_t04C] = 0;
    } else {
        m.ram[ram_0000_t092_tiles_counter] = 0x03;
        m.ram[ram_0008_t04C] = 0x02;
    }
    draw_block_rows(m, x);
}

// 89: a falling piece (gravity $20/256, from the dispatch's clear carry),
// gone at the bottom.
void obj_89(Machine& m, uint8_t x) {
    if (field(m, ram_obj_pos_Y_lo, x) >= 0xF0) {
        clear_object_state(m, x);
        field(m, ram_obj_id, x) = 0;
        field(m, ram_obj_anim_id, x) = 0;
        return;
    }
    unsigned fr = field(m, ram_obj_spd_Y_fr, x) + 0x20;
    field(m, ram_obj_spd_Y_fr, x) = uint8_t(fr);
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(field(m, ram_obj_spd_Y_lo, x) + (fr >> 8));
}

// ofs_045_8036_8A: bank $98's boss room platform (tbl_8047), by the fixed
// bank's indirect jump.
void obj_8A(Machine& m, uint8_t x) {
    with_bank(m, 0x98, [x](Machine& mm) { boss_platform(mm, x); });
}

void obj_8B(Machine&, uint8_t) {}   // ofs_045_806F_8B_RTS

using Handler = void (*)(Machine&, uint8_t);

// tbl_8049, by id - $79 (8C-8F: past its end, never used).
constexpr Handler kHandlers[0x17] = {
    obj_79, obj_7A, obj_7B, obj_7C, obj_7D, obj_7E, obj_7F, obj_80,     // 79-80
    obj_81, obj_82, obj_83, obj_7E, obj_85, obj_86, obj_87, obj_88,      // 81-88
    obj_89, obj_8A, obj_8B, nullptr, nullptr, nullptr, nullptr,          // 89-8F
};

}  // namespace

}  // namespace game::objects::level

namespace game::objects {

// sub_0x00801C_object_handler_79_8F: each level object's handler (while
// ram_0078_flag is set only in the Main Hall and the Final Clock Tower).
void run_level_objects(Machine& m) {
    using namespace level;
    if (m.ram[ram_0078_flag] != 0 && m.ram[ram_blk_id_hi] != 0x0C && m.ram[ram_blk_id_hi] != 0x0E) return;   // bra_8001
    for (uint8_t x = 1; x != con_max_obj_enemy_index + 1; x++) {
        uint8_t id = field(m, ram_obj_id, x);
        if (id >= 0x90 || id < 0x79) continue;
        uint8_t k = uint8_t(id - 0x79);
        uint16_t handler = word(m, uint16_t(lbl::tbl_8049 + k * 2));
        m.ram[ram_0000_t026_jmp] = uint8_t(handler);
        m.ram[ram_0000_t026_jmp + 1] = uint8_t(handler >> 8);
        if (k < 0x17 && kHandlers[k]) {
            kHandlers[k](m, x);
            continue;
        }
        no_handler("level object", handler);
    }
}

}  // namespace game::objects
