// The bosses' script commands (bank_92.asm tbl_8671, $9206-$A14E).
//
// A boss's script is a list of steps; each names a command and three
// parameters, which the boss frame puts at ram_0012-$0015 with ($02)
// pointing there. Commands move on with the next step (ram_obj_ai_subscript)
// when done. Many share ram_obj_stun_timer as a direction: 00-0F (or 00-1F
// for the finer ones) round the circle, bit 3 (bit 4) the left half.
#include "game/boss_internal.h"

namespace game::objects::boss {

namespace {

struct Cmd {
    Machine& m;
    uint8_t x;
    uint8_t arg(int k) const { return m.read(uint16_t(word(m, ram_0002_t001_data) + k)); }
};

void next(Machine& m, uint8_t x) { field(m, ram_obj_ai_subscript, x)++; }

void clear_speed(Machine& m, uint8_t x) {   // sub_0x03FED8_clear_XY_speed
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
}

uint8_t distance(uint8_t a, uint8_t b) { return a >= b ? uint8_t(a - b) : uint8_t(b - a); }
uint8_t negate(uint8_t v) { return uint8_t(-v); }

// A 16-bit value (whole `hi`, fraction `lo`) in scratch RAM, negated.
void negate16(Machine& m, uint16_t hi, uint16_t lo) {
    uint16_t v = uint16_t(-(m.ram[hi] << 8 | m.ram[lo]));
    m.ram[lo] = uint8_t(v);
    m.ram[hi] = uint8_t(v >> 8);
}

// sub_95CE_EOR_16bit: the speed in $00 (whole) / $01 (fraction) negated.
void negate_speed(Machine& m) { negate16(m, ram_0000_t0E1_spd_lo, ram_0001_t044_spd_fr); }

// --- Moving -------------------------------------------------------------------------------

// loc_9589: speed $13.$14 one way for $15 frames: across (direction $05
// not straight up or down; left in bit 3) or else down (up: bit 3).
void move_way(Cmd c, uint8_t way) {
    Machine& m = c.m;
    m.ram[ram_0005_t00D_obj_state] = way;
    next(m, c.x);
    clear_speed(m, c.x);
    m.ram[ram_0000_t0E1_spd_lo] = c.arg(1);
    m.ram[ram_0001_t044_spd_fr] = c.arg(2);
    field(m, ram_05D8_t001_delay, c.x) = c.arg(3);
    if (way & 0x07) {
        if (way & 0x08) negate_speed(m);
        field(m, ram_obj_spd_X_lo, c.x) = m.ram[ram_0000_t0E1_spd_lo];
        field(m, ram_obj_spd_X_fr, c.x) = m.ram[ram_0001_t044_spd_fr];
    } else {
        if (!(way & 0x08)) negate_speed(m);
        field(m, ram_obj_spd_Y_lo, c.x) = m.ram[ram_0000_t0E1_spd_lo];
        field(m, ram_obj_spd_Y_fr, c.x) = m.ram[ram_0001_t044_spd_fr];
    }
}

void cmd_move(Cmd c) { move_way(c, field(c.m, ram_obj_stun_timer, c.x)); }   // 00
void cmd_move_back(Cmd c) { move_way(c, uint8_t((field(c.m, ram_obj_stun_timer, c.x) + 0x08) & 0x0F)); }   // 0F

// tbl_96DB_spd_X entry k into $00 / $01, negated facing left (direction
// bit 3), then the X speed.
void speed_x_from_table(Cmd c, uint8_t k) {
    Machine& m = c.m;
    uint16_t at = uint16_t(lbl::tbl_96DB_spd_X + uint8_t(k * 2));
    m.ram[ram_0000_t0E1_spd_lo] = m.read(at);
    m.ram[ram_0001_t044_spd_fr] = m.read(uint16_t(at + 1));
    if (field(m, ram_obj_stun_timer, c.x) & 0x08) negate_speed(m);
    field(m, ram_obj_spd_X_lo, c.x) = m.ram[ram_0000_t0E1_spd_lo];
    field(m, ram_obj_spd_X_fr, c.x) = m.ram[ram_0001_t044_spd_fr];
}

void cmd_jump_speed(Cmd c) {   // 0E: X speed $15 (FF: kept), Y speed $14.$13
    if (c.arg(3) != 0xFF) speed_x_from_table(c, c.arg(3));
    field(c.m, ram_obj_spd_Y_fr, c.x) = c.arg(1);
    field(c.m, ram_obj_spd_Y_lo, c.x) = c.arg(2);
    next(c.m, c.x);
}

void cmd_jump(Cmd c) {   // 01: X speed $14, Y speed $13 (tbl_96D3_spd_Y)
    speed_x_from_table(c, c.arg(2));
    uint16_t at = uint16_t(lbl::tbl_96D3_spd_Y + uint8_t(c.arg(1) * 2));
    field(c.m, ram_obj_spd_Y_fr, c.x) = c.m.read(at);
    field(c.m, ram_obj_spd_Y_lo, c.x) = c.m.read(uint16_t(at + 1));
    next(c.m, c.x);
}

// loc_96E3: landed: on the block's top.
void land(Machine& m, uint8_t x) {
    next(m, x);
    field(m, ram_obj_spd_Y_lo, x) = 0;
    field(m, ram_obj_spd_Y_fr, x) = 0;
    field(m, ram_obj_pos_Y_lo, x) &= field(m, ram_obj_id, x) == 0x01 ? 0xF8 : 0xF0;
}

// 02 / 18 / 44: falling, gravity $15, at most tbl_96D3 $13 (negated); 02
// lands on a block below the front, 44 stops once falling.
void cmd_fall(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    m.ram[ram_0000_t106_spd_Y_fr] = c.arg(3);
    unsigned fr = field(m, ram_obj_spd_Y_fr, x) + c.arg(3);
    field(m, ram_obj_spd_Y_fr, x) = uint8_t(fr);
    field(m, ram_obj_spd_Y_lo, x) = uint8_t(field(m, ram_obj_spd_Y_lo, x) + (fr >> 8));
    if (field(m, ram_obj_spd_Y_lo, x) & 0x80) return;   // still rising
    uint8_t command = c.arg(0);
    if (command == 0x44) {
        next(m, x);
        field(m, ram_obj_spd_Y_lo, x) = 0;
        field(m, ram_obj_spd_Y_fr, x) = 0;
        return;
    }
    if (command == 0x02) {
        uint8_t dy = field(m, ram_obj_id, x) == 0x01 ? 0x18 : 0x10;
        uint8_t dx = field(m, ram_obj_facing, x) ? 0xFC : 0x04;
        if (block_at_object(m, x, dx, dy) != 0) return land(m, x);
    }
    uint16_t at = uint16_t(lbl::tbl_96D3_spd_Y + uint8_t(c.arg(1) * 2));
    m.ram[ram_0001_t044_spd_fr] = m.read(at);
    m.ram[ram_0000_t0E1_spd_lo] = m.read(uint16_t(at + 1));
    negate_speed(m);
    if (field(m, ram_obj_spd_Y_lo, x) >= m.ram[ram_0000_t0E1_spd_lo]) {
        field(m, ram_obj_spd_Y_lo, x) = m.ram[ram_0000_t0E1_spd_lo];
        field(m, ram_obj_spd_Y_fr, x) = m.ram[ram_0001_t044_spd_fr];
    }
}

void cmd_wait(Cmd c) {   // 05: ram_05D8 frames
    if (--field(c.m, ram_05D8_t001_delay, c.x) == 0) next(c.m, c.x);
}

void cmd_turn_quarter(Cmd c) {   // 06
    field(c.m, ram_obj_stun_timer, c.x) = uint8_t((field(c.m, ram_obj_stun_timer, c.x) + 0x04) & 0x0F);
    next(c.m, c.x);
}

// sub_97D6: the sine of the wave's phase (ram_obj_0646: 00-3F a quarter,
// bit 6 the falling quarters, bit 7 the lower half).
uint8_t sine(Machine& m, uint8_t x) {
    uint8_t phase = field(m, ram_obj_0646, x);
    uint8_t k = phase & 0x3F;
    if (phase & 0x40) k = uint8_t(0x3F - k);
    m.ram[ram_0008_t04D_table_index] = k;
    return m.read(uint16_t(lbl::tbl_97F1 + k));
}

// 07 (loc_9779): bobbing up and down: the phase on by $13, Y by the
// sine's change, halved $14 times.
void cmd_wave(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    m.ram[ram_0000_t0E2_flag] = 0;
    m.ram[ram_0001_t045_pos_Y_lo] = sine(m, x);
    field(m, ram_obj_0646, x) = uint8_t(c.arg(1) + field(m, ram_obj_0646, x));
    uint8_t now = sine(m, x);
    uint8_t before = m.ram[ram_0001_t045_pos_Y_lo];
    m.ram[ram_0001_t045_pos_Y_lo] = uint8_t(now - before);
    if (now < before) {
        m.ram[ram_0001_t045_pos_Y_lo] = negate(m.ram[ram_0001_t045_pos_Y_lo]);
        m.ram[ram_0000_t0E2_flag] = 0xFF;
    }
    m.ram[ram_0002_t037_loop_counter] = c.arg(2);
    while (m.ram[ram_0002_t037_loop_counter] != 0) {
        m.ram[ram_0001_t045_pos_Y_lo] >>= 1;
        m.ram[ram_0002_t037_loop_counter]--;
    }
    if (field(m, ram_obj_0646, x) & 0x80) m.ram[ram_0000_t0E2_flag] ^= 0xFF;
    if (m.ram[ram_0000_t0E2_flag]) m.ram[ram_0001_t045_pos_Y_lo] = negate(m.ram[ram_0001_t045_pos_Y_lo]);
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + m.ram[ram_0001_t045_pos_Y_lo]);
}

void cmd_wave_for(Cmd c) {   // 1B: bobbing for ram_05D8 frames
    if (--field(c.m, ram_05D8_obj, c.x) == 0) return next(c.m, c.x);
    cmd_wave(c);
}

// sub_9753: bobbing, turning back (once: ram_obj_0634) across.
void wave_turning(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    if (field(m, ram_obj_0634, x) == 0) {
        uint16_t v = uint16_t(-(field(m, ram_obj_spd_X_lo, x) << 8 | field(m, ram_obj_spd_X_fr, x)));
        field(m, ram_obj_spd_X_fr, x) = uint8_t(v);
        field(m, ram_obj_spd_X_lo, x) = uint8_t(v >> 8);
        field(m, ram_obj_0634, x) = 0x01;
    }
    cmd_wave(c);
}

void cmd_wave_turn(Cmd c) {   // 09: turning back in the wave's lower half... (phase 10+)
    if ((field(c.m, ram_obj_0646, c.x) & 0x7F) < 0x10) {
        field(c.m, ram_obj_0634, c.x) = 0;
        return cmd_wave(c);
    }
    wave_turning(c);
}

void cmd_wave_turn_once(Cmd c) {   // 0A
    Machine& m = c.m;
    uint8_t x = c.x;
    if (field(m, ram_obj_0646, x) < 0x10) {
        field(m, ram_obj_0634, x) = 0;
        return cmd_wave(c);
    }
    wave_turning(c);
    if (field(m, ram_obj_0646, x) >= 0x10 || (field(m, ram_obj_spd_X_lo, x) & 0x80)) return;
    next(m, x);
    field(m, ram_obj_0646, x) = 0;
}

// sub_9866_load_speed_data: from ($00) + Y: X speed $08.$09, Y speed
// $0A.$0B; sub_987A swaps them.
void load_speeds(Machine& m, uint8_t y) {
    uint16_t at = word(m, ram_0000_t01D_data);
    m.ram[ram_0008_t05D_spd_lo_1] = m.read(uint16_t(at + y));
    m.ram[ram_0009_t015_spd_fr_1] = m.read(uint16_t(at + uint8_t(y + 1)));
    m.ram[ram_000A_t029_spd_lo_2] = m.read(uint16_t(at + uint8_t(y + 2)));
    m.ram[ram_000B_t00F_spd_fr_2] = m.read(uint16_t(at + uint8_t(y + 3)));
}

void swap_speeds(Machine& m) {
    std::swap(m.ram[ram_0008_t05D_spd_lo_1], m.ram[ram_000A_t029_spd_lo_2]);
    std::swap(m.ram[ram_0009_t015_spd_fr_1], m.ram[ram_000B_t00F_spd_fr_2]);
}

// loc_9991: the speeds' signs by the quadrant (tbl_988B Y, tbl_988F X),
// then the object's speed.
void set_speeds(Machine& m, uint8_t x, uint8_t quadrant) {
    if (m.read(uint16_t(lbl::tbl_988B + quadrant))) negate16(m, ram_000A_t029_spd_lo_2, ram_000B_t00F_spd_fr_2);
    if (m.read(uint16_t(lbl::tbl_988F + quadrant))) negate16(m, ram_0008_t05D_spd_lo_1, ram_0009_t015_spd_fr_1);
    field(m, ram_obj_spd_X_lo, x) = m.ram[ram_0008_t05D_spd_lo_1];
    field(m, ram_obj_spd_X_fr, x) = m.ram[ram_0009_t015_spd_fr_1];
    field(m, ram_obj_spd_Y_lo, x) = m.ram[ram_000A_t029_spd_lo_2];
    field(m, ram_obj_spd_Y_fr, x) = m.ram[ram_000B_t00F_spd_fr_2];
}

// 08: speed $13 the way of direction 00-0F (tbl_9893 / tbl_98A3), for
// $14 frames.
void cmd_fly(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    field(m, ram_05D8_t001_delay, x) = c.arg(2);
    m.ram[ram_0008_t05C] = uint8_t(c.arg(1) << 2);
    next(m, x);
    uint8_t way = field(m, ram_obj_stun_timer, x);
    uint8_t k = m.read(uint16_t(lbl::tbl_9893 + way));
    uint16_t list = word(m, uint16_t(lbl::tbl_98A3_speed + uint8_t(k * 2)));
    m.ram[ram_0000_t01D_data] = uint8_t(list);
    m.ram[ram_0000_t01D_data + 1] = uint8_t(list >> 8);
    load_speeds(m, m.ram[ram_0008_t05C]);
    if (k & 0x80) swap_speeds(m);
    set_speeds(m, x, uint8_t(way >> 2));
}

}  // namespace

// sub_0x02597D: speed $05 the way of direction 00-1F (tbl_99CD / tbl_99ED).
void speed_toward(Machine& m, uint8_t x, uint8_t way) {
    uint8_t k = m.ram[ram_0004_t01A_swap_speed_flag] = m.read(uint16_t(lbl::tbl_99CD + way));
    uint16_t list = word(m, uint16_t(lbl::tbl_99ED_speed + uint8_t(k * 2)));
    m.ram[ram_0000_t01D_data] = uint8_t(list);
    m.ram[ram_0000_t01D_data + 1] = uint8_t(list >> 8);
    load_speeds(m, uint8_t(m.ram[ram_0005_t00F_speed_data_offset] << 2));
    if (k & 0x80) swap_speeds(m);
    set_speeds(m, x, uint8_t(way >> 3));
}

namespace {

void fly_fine(Machine& m, uint8_t x) {   // loc_9967
    next(m, x);
    speed_toward(m, x, field(m, ram_obj_stun_timer, x));
}

void cmd_fly_fine(Cmd c) {   // 22: speed $13 for $14 frames
    field(c.m, ram_05D8_t001_delay, c.x) = c.arg(2);
    c.m.ram[ram_0005_t00F_speed_data_offset] = c.arg(1);
    fly_fine(c.m, c.x);
}

void cmd_fly_fine_on(Cmd c) {   // 42: speed $13
    c.m.ram[ram_0005_t00F_speed_data_offset] = c.arg(1);
    fly_fine(c.m, c.x);
}

void cmd_fly_by_part(Cmd c) {   // 23 / 24: speed and frames by slot 1's ram_061D (tbl_9940 / tbl_994D)
    Machine& m = c.m;
    m.ram[ram_0000_tFF5_useless_00] = 0;
    uint8_t k = field(m, ram_061D_obj, 0x01);
    field(m, ram_05D8_t001_delay, c.x) = m.read(uint16_t(lbl::tbl_9940 + k));
    m.ram[ram_0005_t00F_speed_data_offset] = m.read(uint16_t(lbl::tbl_994D_speed_data_offset + k));
    fly_fine(m, c.x);
}

// --- Turning toward a point -----------------------------------------------------------------

// bra_9BB3: facing it: skip $13 steps.
void reached(Cmd c) {
    field(c.m, ram_obj_ai_subscript, c.x) = uint8_t(c.arg(1) + field(c.m, ram_obj_ai_subscript, c.x));
    field(c.m, ram_obj_0634, c.x) &= 0x7F;
}

void turned(Machine& m, uint8_t x, uint8_t way) {   // loc_9B61
    field(m, ram_obj_stun_timer, x) = way;
    next(m, x);
}

// loc_9B3F (00-1F, by $17 a step) / bra_9B85 (00-0F, by 1): toward the
// way kept in ram_obj_0634, the shorter way round.
void turn_toward(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    uint8_t way = field(m, ram_obj_stun_timer, x);
    uint8_t d = uint8_t((field(m, ram_obj_0634, x) & 0x7F) - way);
    if (c.arg(2) != 0) {
        if (d == 0) return reached(c);
        bool ahead = !(d & 0x80);   // turning up the circle
        uint8_t size = ahead ? d : negate(d);
        if (size < 0x03) return reached(c);
        if ((size >= 0x10) == ahead)
            return turned(m, x, uint8_t((way - m.ram[ram_0017_t010_obj_state]) & 0x1F));
        return turned(m, x, uint8_t((way + m.ram[ram_0017_t010_obj_state]) & 0x1F));
    }
    if (d == 0) return reached(c);
    bool ahead = !(d & 0x80);
    uint8_t size = ahead ? d : negate(d);
    if ((size >= 0x08) == ahead) return turned(m, x, uint8_t((way - 1) & 0x0F));
    turned(m, x, uint8_t((way + 1) & 0x0F));
}

// loc_9B2A: the way to the point $04 / $05 kept, then turning.
void aim_at(Cmd c) {
    uint8_t x = c.x;
    uint8_t way = direction(c.m, x);
    Cmd d{c.m, x};
    if (c.arg(2) != 0)
        field(c.m, ram_obj_0634, x) = uint8_t((way & 0x1F) | 0x80);
    else
        field(c.m, ram_obj_0634, x) = uint8_t(((way >> 1) & 0x0F) | 0x80);
    turn_toward(d);
}

// loc_9B08: toward point $00 of tbl_9BD0 (set on the first step).
void turn_to_point(Cmd c, uint8_t k) {
    Machine& m = c.m;
    m.ram[ram_0000_t108_table_index] = k;
    if (field(m, ram_obj_0634, c.x) & 0x80) return turn_toward(c);
    field(m, ram_obj_0634, c.x) |= 0x80;
    uint16_t at = uint16_t(lbl::tbl_9BD0_pos_XY_lo + uint8_t(k * 2));
    m.ram[ram_0004_t013_pos_X_lo] = m.read(at);
    m.ram[ram_0005_t009_pos_Y_lo] = m.read(uint16_t(at + 1));
    aim_at(c);
}

void cmd_turn_to_random_point(Cmd c) {   // 19
    c.m.ram[ram_0017_t010_obj_state] = 0x01;
    turn_to_point(c, c.m.ram[ram_random] & 0x07);
}

void cmd_turn_to_point(Cmd c) {   // 43: point $15
    c.m.ram[ram_0017_t010_obj_state] = 0x02;
    turn_to_point(c, c.arg(3));
}

void cmd_turn_to_player(Cmd c) {   // 1A
    Machine& m = c.m;
    m.ram[ram_0017_t010_obj_state] = 0x02;
    if (field(m, ram_obj_0634, c.x) & 0x80) return turn_toward(c);
    field(m, ram_obj_0634, c.x) |= 0x80;
    m.ram[ram_0004_t013_pos_X_lo] = m.ram[ram_plr_pos_X_lo];
    m.ram[ram_0005_t009_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];
    aim_at(c);
}

// 41: turning by 2 toward the player's way (taken once), round one way or
// the other (ram_061D, flipped when there); $13 / $14 frames a step.
void cmd_circle_to_player(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    if (field(m, ram_obj_0634, x) == 0) {
        m.ram[ram_0004_t013_pos_X_lo] = m.ram[ram_plr_pos_X_lo];
        m.ram[ram_0005_t009_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];
        uint8_t way = direction(m, x);
        field(m, ram_obj_0646, x) = way & 0x1E;
        field(m, ram_obj_0634, x) = 0x01;
    }
    if (field(m, ram_obj_0646, x) == field(m, ram_obj_stun_timer, x)) {
        field(m, ram_061D_obj, x) = (field(m, ram_061D_obj, x) + 1) & 0x01;
        field(m, ram_obj_0634, x) = 0;
        field(m, ram_05D8_obj, x) = c.arg(2);
        return next(m, x);
    }
    uint8_t way = field(m, ram_obj_stun_timer, x);
    way = field(m, ram_061D_obj, x) ? uint8_t(way + 2) : uint8_t(way - 2);
    field(m, ram_obj_stun_timer, x) = way & 0x1E;
    field(m, ram_05D8_obj, x) = c.arg(1);
    next(m, x);
}

// 32 (unused): the player's way (00-1F), on the side faced, kept off
// straight up and down.
void cmd_face_player_way(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    m.ram[ram_0004_t013_pos_X_lo] = m.ram[ram_plr_pos_X_lo];
    m.ram[ram_0005_t009_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];
    uint8_t way = direction(m, x);
    if (((way & 0x10) ? 1 : 0) != field(m, ram_obj_facing, x)) m.ram[ram_0000_t07B] = (way + 0x10) & 0x1F;
    way = m.ram[ram_0000_t07B];
    if (way & 0x10)
        way = way < 0x15 ? 0x15 : way >= 0x1C ? 0x1B : way;
    else
        way = way < 0x05 ? 0x05 : way >= 0x0C ? 0x0B : way;
    field(m, ram_obj_stun_timer, x) = way;
    next(m, x);
}

// --- Groups (ram_07EC the first, ram_07ED / ram_07EE / ram_07F1) -------------------------

bool in_formation(Machine& m, uint8_t y) {   // scripts 1A, 1E, 1F
    uint8_t s = field(m, ram_obj_ai_script, y) & 0x7F;
    return s == 0x1F || s == 0x1E || s == 0x1A;
}

// 1D: into formation: each to its place (tbl_9318 list $14: by slot from
// the first, around it with $15) and waiting; when all are there, all on
// to step $13.
void cmd_formation(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    if (m.ram[ram_07EC] == 0) {   // sub_92FF: the first is the first not on script 48
        uint8_t y = 0x01;
        while (y != 0x0D && !(field(m, ram_obj_id, y) != 0 && (field(m, ram_obj_ai_script, y) & 0x7F) != 0x48)) y++;
        m.ram[ram_07EC] = y;
    }
    if (x <= m.ram[ram_07EC]) {   // the first: counting them
        m.ram[ram_07EC] = x;
        m.ram[ram_07ED] = 0;
        m.ram[ram_07F1] = 0x01;
        for (uint8_t y = m.ram[ram_07EC]; y != 0x0D; y++)
            if (field(m, ram_obj_id, y) != 0 && in_formation(m, y)) m.ram[ram_07ED]++;
    }
    m.ram[ram_0004_t019] = uint8_t((x - 1) << 1);
    uint16_t list = word(m, uint16_t(lbl::tbl_9318_pos_XY_lo + uint8_t(c.arg(2) * 2)));
    m.ram[ram_0000_t010_pos_XY_data] = uint8_t(list);
    m.ram[ram_0000_t010_pos_XY_data + 1] = uint8_t(list >> 8);
    uint8_t k = m.ram[ram_0004_t019];
    m.ram[ram_0004_t013_pos_X_lo] = m.read(uint16_t(list + k));
    m.ram[ram_0005_t009_pos_Y_lo] = m.read(uint16_t(list + uint8_t(k + 1)));
    if (c.arg(3) != 0) {
        m.ram[ram_0004_t013_pos_X_lo] = uint8_t(field(m, ram_obj_pos_X_lo, m.ram[ram_07EC]) + m.ram[ram_0004_t013_pos_X_lo]);
        m.ram[ram_0005_t009_pos_Y_lo] = uint8_t(0xB0 + m.ram[ram_0005_t009_pos_Y_lo]);
    }
    if (distance(field(m, ram_obj_pos_X_lo, x), m.ram[ram_0004_t013_pos_X_lo]) >= 0x08 ||
        distance(field(m, ram_obj_pos_Y_lo, x), m.ram[ram_0005_t009_pos_Y_lo]) >= 0x08) {   // bra_92C1: heading there
        uint8_t way = direction(m, x);
        field(m, ram_obj_stun_timer, x) = (way >> 1) & 0x0F;
        return next(m, x);
    }
    field(m, ram_obj_pos_Y_lo, x) = m.ram[ram_0005_t009_pos_Y_lo];
    if (x == m.ram[ram_07EC] || m.ram[ram_07F1] == 0) {
        if (--m.ram[ram_07ED] == 0) {   // bra_92D0: all there
            m.ram[ram_0000_t089] = c.arg(1);
            for (uint8_t y = m.ram[ram_07EC]; y != 0x0D; y++)   // (the script checked is x's own)
                if (field(m, ram_obj_id, y) != 0 && in_formation(m, x)) field(m, ram_obj_ai_subscript, y) = m.ram[ram_0000_t089];
            m.ram[ram_07EE] = 0x02;
            return;
        }
        m.ram[ram_07F1] = 0;
    }
    clear_speed(m, x);
}

void cmd_formation_script(Cmd c) {   // 1E: script $13 for the first, $14 the others
    Machine& m = c.m;
    m.ram[ram_07EE] = 0x03;
    uint8_t k = c.x == m.ram[ram_07EC] ? 1 : 2;
    field(m, ram_obj_ai_script, c.x) = uint8_t((field(m, ram_obj_ai_script, c.x) & 0x80) | c.arg(k));
    field(m, ram_obj_ai_subscript, c.x) = 0;
}

void stop_script(Machine& m, uint8_t x) {   // loc_9560
    field(m, ram_obj_ai_script, x) = 0;
    field(m, ram_obj_ai_subscript, x) = 0;
}

void end_script(Machine& m, uint8_t x) {   // loc_9569: keeping bit 7
    field(m, ram_obj_ai_script, x) &= 0x80;
    field(m, ram_obj_ai_subscript, x) = 0;
}

// 1F: the formation's ways passed round: each takes the next one's (on
// script 1B), the last the first's.
void cmd_formation_pass(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    next(m, x);
    uint8_t y = m.ram[ram_07EC];
    if (y == 0) return stop_script(m, x);
    if (field(m, ram_obj_id, y) == 0) m.ram[ram_07EE] = 0x03;
    if (m.ram[ram_07EE] == 0) return end_script(m, x);
    do {
        do y++;
        while ((field(m, ram_obj_ai_script, y) & 0x7F) != 0x1B);
    } while (field(m, ram_obj_id, y) == 0);
    m.ram[ram_0000_t101] = x;
    if (y == x) {
        uint8_t way = field(m, ram_obj_stun_timer, m.ram[ram_07EC]);
        field(m, ram_obj_stun_timer, x) = way;
        m.ram[ram_07ED] = way;
        return;
    }
    m.ram[ram_0000_t102_obj_state] = m.ram[ram_07ED];
    m.ram[ram_07ED] = field(m, ram_obj_stun_timer, x);
    field(m, ram_obj_stun_timer, x) = m.ram[ram_0000_t102_obj_state];
}

void cmd_shift(Cmd c) {   // 16: stopped, then $13 along its way (across or up and down)
    Machine& m = c.m;
    uint8_t x = c.x;
    clear_speed(m, x);
    next(m, x);
    m.ram[ram_0000_t103_pos_lo] = c.arg(1);
    uint8_t way = field(m, ram_obj_stun_timer, x);
    if (way & 0x04) {
        if (way & 0x08) m.ram[ram_0000_t103_pos_lo] = negate(m.ram[ram_0000_t103_pos_lo]);
        field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) + m.ram[ram_0000_t103_pos_lo]);
    } else {
        if (!(way & 0x08)) m.ram[ram_0000_t103_pos_lo] = negate(m.ram[ram_0000_t103_pos_lo]);
        field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + m.ram[ram_0000_t103_pos_lo]);
    }
}

// --- Pictures -----------------------------------------------------------------------------

// 17: sprite $13 of type 0A's animation ram_obj_0634, still, for $14 frames.
void cmd_picture(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    uint16_t base = word(m, uint16_t(lbl::tbl_0x03EFC4_animation_data_0A + con_obj_type_0A));
    uint8_t k = field(m, ram_obj_0634, x);
    unsigned at = (base & 0xFF) + uint8_t(uint8_t(k << 1) + k);
    uint16_t data = uint16_t(((base >> 8) + (at >> 8)) << 8 | uint8_t(at));
    m.ram[ram_0000_t009_data] = uint8_t(data);
    m.ram[ram_0000_t009_data + 1] = uint8_t(data >> 8);
    next(m, x);
    field(m, ram_obj_anim_id, x) = uint8_t(uint8_t(c.arg(1) << 1) + m.read(data));
    field(m, ram_obj_flags, x) = uint8_t((field(m, ram_obj_flags, x) & con_obj_flag_40) | con_obj_flag_20);
    field(m, ram_05D8_t001_delay, x) = c.arg(2);
}

void cmd_animation_0A(Cmd c) {   // 14: type 0A's animation ram_obj_0646
    next(c.m, c.x);
    prepare_animation(c.m, c.x, con_obj_type_0A, field(c.m, ram_obj_0646, c.x));
}

void cmd_animation(Cmd c) {   // 28: type $13's animation $14
    next(c.m, c.x);
    c.m.ram[ram_0000_t0EA] = c.arg(1);
    prepare_animation(c.m, c.x, c.arg(1), c.arg(2));
}

void cmd_next_animation(Cmd c) {   // 0C: the next set, then moved by $13 forward and $14 down
    Machine& m = c.m;
    uint8_t x = c.x;
    prepare_animation(m, x, field(m, ram_obj_type, x), uint8_t(field(m, ram_05AA_obj, x) + 1));
    next(m, x);
    uint8_t dx = m.ram[ram_0000_t105_pos_X_lo] = c.arg(1);
    if (dx != 0) {
        if (field(m, ram_obj_facing, x))
            field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) - dx);
        else
            field(m, ram_obj_pos_X_lo, x) = uint8_t(field(m, ram_obj_pos_X_lo, x) + dx);
    }
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(c.arg(2) + field(m, ram_obj_pos_Y_lo, x));
}

void cmd_sprite(Cmd c) {   // 46: facing $15, sprite $13 / $14 (FF / FE: the next / previous)
    Machine& m = c.m;
    uint8_t x = c.x;
    next(m, x);
    if (c.arg(3) != 0xFF) field(m, ram_obj_facing, x) = c.arg(3);
    uint8_t type = c.arg(1);
    if (type == 0xFF) {
        field(m, ram_obj_anim_id, x) += 2;
    } else if (type == 0xFE) {
        field(m, ram_obj_anim_id, x) -= 2;
    } else {
        field(m, ram_obj_type, x) = type;
        field(m, ram_obj_anim_id, x) = c.arg(2);
    }
}

// --- The Grant / Trevor bosses' entry (1st form: ids 03, 08 in slots 14-16) ----------------

// sub_94DE: a player partner (ids 03 / 08) in slots $14-$16: C, Y.
bool partner(Machine& m, uint8_t& y) {
    for (y = 0x02; y != 0xFF; y--) {
        uint8_t id = field(m, ram_obj_id, uint8_t(0x14 + y));
        if (id == 0x03 || id == 0x08) return true;
    }
    return false;
}

void cmd_over_player(Cmd c) {   // 11: above the player (or the partner), in front
    Machine& m = c.m;
    uint8_t x = c.x;
    next(m, x);
    uint8_t y;
    m.ram[ram_0000_t104_pos_X_lo] = partner(m, y) ? field(m, ram_obj_pos_X_lo, uint8_t(0x14 + y)) : m.ram[ram_plr_pos_X_lo];
    uint8_t dx = field(m, ram_obj_facing, x) ? 0xFC : 0x04;
    field(m, ram_obj_pos_X_lo, x) = uint8_t(dx + m.ram[ram_0000_t104_pos_X_lo]);
    field(m, ram_obj_pos_Y_lo, x) = 0x30;
}

void cmd_drop_in(Cmd c) {   // 12
    Machine& m = c.m;
    uint8_t x = c.x;
    uint8_t y;
    if (partner(m, y)) {
        field(m, ram_obj_pos_Y_lo, x) = 0x70;
        next(m, x);
        field(m, ram_05D8_obj, x) = c.arg(1);
        field(m, ram_obj_flags, x) &= uint8_t(~(con_obj_flag_08 | con_obj_flag_not_visible));
        return prepare_animation(m, x, con_obj_type_0A, 0x0C);
    }
    field(m, ram_obj_ai_subscript, x) = 0x01;
    field(m, ram_obj_flags, x) &= uint8_t(~(con_obj_flag_08 | con_obj_flag_not_visible));
    field(m, ram_05D8_obj, x) = 0x10;
    field(m, ram_obj_ai_script, x) = 0x91;
    prepare_animation(m, x, con_obj_type_0A, 0x0B);
}

// --- Plain steps ------------------------------------------------------------------------------

void cmd_script(Cmd c) {   // 15: script $13 (bit 7 set)
    field(c.m, ram_obj_ai_script, c.x) = c.arg(1) | 0x80;
    field(c.m, ram_obj_ai_subscript, c.x) = 0;
}

void cmd_turn_round_facing(Cmd c) {   // 13 (unused)
    Machine& m = c.m;
    next(m, c.x);
    uint8_t way = field(m, ram_obj_stun_timer, c.x) = (field(m, ram_obj_stun_timer, c.x) + 0x08) & 0x0F;
    field(m, ram_obj_facing, c.x) = (way & 0x08) ? 0x01 : 0x00;
}

void cmd_head_left_edge(Cmd c) {   // 10 (unused): speed to cross the screen to the right
    Machine& m = c.m;
    uint8_t x = c.x;
    uint8_t d = uint8_t(0xFF - field(m, ram_obj_pos_X_lo, x));
    m.ram[ram_0001_t043_pos_X_fr] = uint8_t(d << 1);
    field(m, ram_obj_spd_X_lo, x) = d >> 7;
    field(m, ram_obj_spd_X_fr, x) = m.ram[ram_0001_t043_pos_X_fr];
    next(m, x);
    field(m, ram_obj_facing, x) = 0;
    field(m, ram_obj_stun_timer, x) = 0x04;
}

void cmd_stop_wait(Cmd c) {   // 0B: stopped, waiting $13 frames
    clear_speed(c.m, c.x);
    next(c.m, c.x);
    field(c.m, ram_05D8_t001_delay, c.x) = c.arg(1);
}

void cmd_set_wait(Cmd c) {   // 0D
    next(c.m, c.x);
    field(c.m, ram_05D8_t001_delay, c.x) = c.arg(1);
}

void cmd_stop_script(Cmd c) { stop_script(c.m, c.x); }   // 04
void cmd_end_script(Cmd c) { end_script(c.m, c.x); }     // 1C
void cmd_restart(Cmd c) { field(c.m, ram_obj_ai_subscript, c.x) = 0; }   // 03
void cmd_nothing(Cmd) {}                                 // 21
void cmd_next(Cmd c) { next(c.m, c.x); }                 // 2A

void cmd_add_speed_y(Cmd c) {   // 49: $13 more down
    unsigned fr = c.arg(1) + field(c.m, ram_obj_spd_Y_fr, c.x);
    field(c.m, ram_obj_spd_Y_fr, c.x) = uint8_t(fr);
    field(c.m, ram_obj_spd_Y_lo, c.x) = uint8_t(field(c.m, ram_obj_spd_Y_lo, c.x) + (fr >> 8));
}

void cmd_become_18(Cmd c) {   // 4A: on to script 18, hidden
    Machine& m = c.m;
    field(m, ram_obj_ai_script, c.x) = 0x18;
    field(m, ram_obj_ai_subscript, c.x) = 0;
    field(m, ram_obj_0658_damage_type, c.x) = 0;
    field(m, ram_obj_flags, c.x) = 0;
    field(m, ram_obj_anim_id, c.x) = 0;
}

void cmd_hide(Cmd c) {   // 3E
    field(c.m, ram_obj_flags, c.x) |= con_obj_flag_08 | con_obj_flag_not_visible;
    next(c.m, c.x);
}

void cmd_show(Cmd c) {   // 39
    field(c.m, ram_obj_flags, c.x) &= uint8_t(~(con_obj_flag_08 | con_obj_flag_not_visible));
    next(c.m, c.x);
}

void cmd_palette_bits(Cmd c) {   // 3B: ram_obj_spr_A $13
    field(c.m, ram_obj_spr_A, c.x) = c.arg(1);
    next(c.m, c.x);
}

void cmd_set_counter(Cmd c) {   // 3C: ram_obj_0634 $13
    field(c.m, ram_obj_0634, c.x) = c.arg(1);
    next(c.m, c.x);
}

void cmd_skip(Cmd c) {   // 40 / 47: $13 steps on (back)
    field(c.m, ram_obj_ai_subscript, c.x) = uint8_t(c.arg(1) + field(c.m, ram_obj_ai_subscript, c.x));
}

void cmd_repeat(Cmd c) {   // 3D: back $13 steps until ram_obj_0634 counts out
    if (--field(c.m, ram_obj_0634, c.x) == 0) return next(c.m, c.x);
    cmd_skip(c);
}

void cmd_sound(Cmd c) {   // 3A
    play_sound(c.m, c.arg(1));
    next(c.m, c.x);
}

void cmd_turn_round(Cmd c) {   // 38
    field(c.m, ram_obj_stun_timer, c.x) = (field(c.m, ram_obj_stun_timer, c.x) + 0x08) & 0x0F;
    next(c.m, c.x);
}

void cmd_call(Cmd c) {   // 45 (unused): script $13's bit 7, from its start; this one kept
    Machine& m = c.m;
    uint8_t x = c.x;
    field(m, ram_obj_0646, x) = field(m, ram_obj_ai_script, x);
    next(m, x);
    field(m, ram_obj_0634, x) = field(m, ram_obj_ai_subscript, x);
    field(m, ram_obj_ai_subscript, x) = 0;
    field(m, ram_obj_ai_script, x) = c.arg(1) & 0x80;
}

void cmd_return(Cmd c) {   // 37 (unused)
    field(c.m, ram_obj_ai_script, c.x) = field(c.m, ram_obj_0646, c.x);
    field(c.m, ram_obj_ai_subscript, c.x) = field(c.m, ram_obj_0634, c.x);
}

void cmd_not_moving(Cmd c) {   // 35
    field(c.m, ram_obj_flags, c.x) &= uint8_t(~con_obj_flag_40);
    next(c.m, c.x);
}

void cmd_moving(Cmd c) {   // 36
    field(c.m, ram_obj_flags, c.x) |= con_obj_flag_40;
    next(c.m, c.x);
}

void cmd_only_moving(Cmd c) {   // 2B
    field(c.m, ram_obj_flags, c.x) = con_obj_flag_40;
    next(c.m, c.x);
}

void cmd_move_by(Cmd c) {   // 33: by $13 across, $14 down
    Machine& m = c.m;
    field(m, ram_obj_pos_X_lo, c.x) = uint8_t(c.arg(1) + field(m, ram_obj_pos_X_lo, c.x));
    field(m, ram_obj_pos_Y_lo, c.x) = uint8_t(c.arg(2) + field(m, ram_obj_pos_Y_lo, c.x));
    next(m, c.x);
}

void cmd_turn_to(Cmd c) {   // 2E: direction $13
    field(c.m, ram_obj_stun_timer, c.x) = c.arg(1);
    next(c.m, c.x);
}

void cmd_random_wait(Cmd c) {   // 2F: 1-16 frames
    field(c.m, ram_05D8_t001_delay, c.x) = uint8_t(random(c.m) + 1);
    next(c.m, c.x);
}

// 48 / 2D: moved by entry ram_obj_config of tbl_A03A / tbl_A0B5's list
// $13; waiting $14 frames.
void move_by_list(Cmd c, uint16_t table) {
    Machine& m = c.m;
    uint8_t x = c.x;
    uint16_t list = word(m, uint16_t(table + uint8_t(c.arg(1) * 2)));
    m.ram[ram_0000_t008_data] = uint8_t(list);
    m.ram[ram_0000_t008_data + 1] = uint8_t(list >> 8);
    uint8_t k = uint8_t(field(m, ram_obj_config, x) * 2);
    field(m, ram_obj_pos_X_lo, x) = uint8_t(m.read(uint16_t(list + k)) + field(m, ram_obj_pos_X_lo, x));
    field(m, ram_obj_pos_Y_lo, x) = uint8_t(m.read(uint16_t(list + uint8_t(k + 1))) + field(m, ram_obj_pos_Y_lo, x));
    next(m, x);
    field(m, ram_05D8_t001_delay, x) = c.arg(2);
}

void cmd_move_by_list_A03A(Cmd c) { move_by_list(c, lbl::tbl_A03A_position); }
void cmd_move_by_list_A0B5(Cmd c) { move_by_list(c, lbl::tbl_A0B5_position); }

void cmd_blink(Cmd c) {   // 2C: blinking for ram_05D8 frames (hidden 3 frames of 4)
    Machine& m = c.m;
    if (--field(m, ram_05D8_t001_delay, c.x) == 0) return next(m, c.x);
    field(m, ram_obj_flags, c.x) = con_obj_flag_10 | con_obj_flag_40;
    if (field(m, ram_05D8_t001_delay, c.x) & 0x03)
        field(m, ram_obj_flags, c.x) = con_obj_flag_08 | con_obj_flag_10 | con_obj_flag_not_visible;
}

// 26: the screen shaking (IRQ handler 16, ram_07ED the offset: tbl_9FAC
// or with $13 tbl_9FBC) for ram_05D8 frames.
void cmd_shake(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    m.ram[ram_next_irq_handler] = con_irq_16;
    uint8_t t = field(m, ram_05D8_t001_delay, x);
    if (t == 0) {
        next(m, x);
        m.ram[ram_next_irq_handler] = con_irq_01;
        return;
    }
    m.ram[ram_07ED] = c.arg(1) == 0 ? m.read(uint16_t(lbl::tbl_9FAC + (t & 0x0F))) : m.read(uint16_t(lbl::tbl_9FBC + (t & 0x07)));
    field(m, ram_05D8_t001_delay, x)--;
}

void cmd_random_place(Cmd c) {   // 27: hidden at a random spot across, Y 40
    Machine& m = c.m;
    uint8_t x = c.x;
    random(m);
    uint8_t px = uint8_t(m.ram[ram_random] << 4);
    if (px >= 0xD0) px = uint8_t(px + 0x80);
    field(m, ram_obj_pos_X_lo, x) = px;
    field(m, ram_obj_pos_Y_lo, x) = 0x40;
    field(m, ram_obj_spd_X_lo, x) = 0;
    field(m, ram_obj_spd_X_fr, x) = 0;
    next(m, x);
    uint8_t t = random(m);
    field(m, ram_05D8_obj, x) = t ? t : 0x01;
    field(m, ram_obj_flags, x) = con_obj_flag_08 | con_obj_flag_not_visible;
}

void cmd_clear(Cmd c) { boss_clear_object(c.m, c.x); }   // 29

void cmd_last_one(Cmd c) {   // 30: the last object 1A stays (hidden), the others go
    Machine& m = c.m;
    m.ram[ram_0000_t0EB_counter] = 0;
    for (uint8_t y = 0x01; y != 0x0D; y++)
        if (field(m, ram_obj_id, y) == 0x1A) m.ram[ram_0000_t0EB_counter]++;
    if (uint8_t(m.ram[ram_0000_t0EB_counter] - 1) != 0) return boss_clear_object(m, c.x);
    field(m, ram_obj_flags, c.x) = con_obj_flag_08 | con_obj_flag_not_visible;
    next(m, c.x);
}

void cmd_defeated(Cmd c) {   // 31: the boss beaten: the orb
    Machine& m = c.m;
    m.ram[ram_07F3] = 0x02;
    if (boss_death(m, c.x, 0x00, uint8_t(0x31 * 2))) return boss_clear_object(m, c.x);
    m.ram[ram_07F3] = 0x01;
}

// --- Making objects -----------------------------------------------------------------------

void cmd_create(Cmd c) {   // 34: object $13, facing and heading the same way
    Machine& m = c.m;
    uint8_t x = c.x;
    uint8_t y = create_object(m, x, c.arg(1), 0x01).y;
    field(m, ram_obj_facing, y) = field(m, ram_obj_facing, x);
    field(m, ram_obj_stun_timer, y) = field(m, ram_obj_stun_timer, x);
    field(m, ram_obj_config, y) = 0;
    field(m, ram_obj_ai_subscript, y) = 0;
    next(m, x);
}

// 20: $14 objects $13 aimed at the player ($15: 0 fanned out (tbl_9EED),
// 1 as made, 4 with script 80, else stopped and numbered, 3 aimed).
void cmd_create_aimed(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    m.ram[ram_0005_t009_pos_Y_lo] = m.ram[ram_plr_pos_Y_lo];
    m.ram[ram_0004_t013_pos_X_lo] = m.ram[ram_plr_pos_X_lo];
    uint8_t way = direction(m, x);
    m.ram[ram_0006_t00A] = way;
    m.ram[ram_0005_t00E] = (way >> 1) & 0x0F;
    m.ram[ram_0000_t109] = c.arg(1);
    m.ram[ram_0001_t04A_loop_counter] = c.arg(2);
    m.ram[ram_0002_t03C] = c.arg(3);
    do {
        Made made = create_object(m, x, m.ram[ram_0000_t109], 0x03);
        if (!made.found) break;
        uint8_t y = m.ram[ram_0004_t01B] = made.y;
        uint8_t kind = m.ram[ram_0002_t03C];
        if (kind == 0) {
            uint8_t k = uint8_t(m.ram[ram_0001_t04A_loop_counter] - 1);
            uint8_t w = (m.read(uint16_t(lbl::tbl_9EED + k)) + m.ram[ram_0005_t00E]) & 0x0F;
            field(m, ram_obj_stun_timer, y) = w;
            field(m, ram_obj_facing, y) = (w & 0x08) ? 0x01 : 0x00;
        } else if (kind == 0x04) {
            field(m, ram_obj_ai_subscript, y) = 0;
            field(m, ram_obj_anim_id, y) = 0;
            field(m, ram_obj_flags, y) = 0;
            field(m, ram_obj_stun_timer, y) = m.ram[ram_0006_t00A];
            field(m, ram_obj_ai_script, y) = 0x80;
        } else if (kind != 0x01) {
            field(m, ram_obj_spd_X_lo, y) = 0;
            field(m, ram_obj_spd_X_fr, y) = 0;
            field(m, ram_obj_spd_Y_lo, y) = 0;
            field(m, ram_obj_spd_Y_fr, y) = 0;
            field(m, ram_obj_config, y) = uint8_t(m.ram[ram_0001_t04A_loop_counter] - 1);
            if (kind == 0x03) field(m, ram_obj_stun_timer, y) = m.ram[ram_0005_t00E];
        }
    } while (--m.ram[ram_0001_t04A_loop_counter] != 0);
    next(m, x);
}

// 25: object 18 above, thrown toward the player (faster the farther).
void cmd_throw(Cmd c) {
    Machine& m = c.m;
    uint8_t x = c.x;
    Made made = create_object(m, x, 0x18, uint8_t(0x25 * 2));
    if (!made.found) return;
    uint8_t y = made.y;
    field(m, ram_obj_pos_Y_lo, y) = uint8_t(field(m, ram_obj_pos_Y_lo, y) - 0x20);
    uint8_t d = distance(m.ram[ram_plr_pos_X_lo], field(m, ram_obj_pos_X_lo, y));
    m.ram[ram_0005_t010_object_index] = y;
    uint16_t at = uint16_t(lbl::tbl_9F56_spd_X + ((d & 0xF0) >> 3));
    m.ram[ram_0000_t0E9_spd_X_fr] = m.read(at);
    m.ram[ram_0001_t059_spd_X_lo] = m.read(uint16_t(at + 1));
    if (field(m, ram_obj_facing, x)) negate16(m, ram_0001_t059_spd_X_lo, ram_0000_t0E9_spd_X_fr);
    field(m, ram_obj_spd_X_fr, y) = m.ram[ram_0000_t0E9_spd_X_fr];
    field(m, ram_obj_spd_X_lo, y) = m.ram[ram_0001_t059_spd_X_lo];
    next(m, x);
}

// 3F: a palette colour: entry $13 * 4 + $14 of tbl_9CF1's palette record
// (queued whole) made $15.
void cmd_colour(Cmd c) {
    Machine& m = c.m;
    m.ram[ram_0010_t02E_save_X] = c.x;
    m.ram[ram_0016_t011_buffer_index] =
        uint8_t(uint8_t(uint8_t(uint8_t(c.arg(1) << 2) + c.arg(2)) + 0x03) + m.ram[ram_index_ppu_buffer]);
    m.ram[ram_0015_t00C_tile] = c.arg(3);
    uint8_t i = m.ram[ram_index_ppu_buffer];   // sub_9D04
    m.ram[ram_ppu_buffer + i++] = 0x01;
    uint8_t y = 0;
    for (;;) {
        uint8_t v = m.read(uint16_t(lbl::tbl_9CF1_palette + y));
        m.ram[ram_ppu_buffer + i++] = v;
        if (v == 0xFF) break;
        y++;
    }
    m.ram[ram_index_ppu_buffer] = i;
    write_ppu_data(m, con_98E4_3F00_0000);
    m.ram[ram_ppu_buffer + m.ram[ram_0016_t011_buffer_index]] = m.ram[ram_0015_t00C_tile];
    next(m, m.ram[ram_0010_t02E_save_X]);
}

using Command = void (*)(Cmd);

// tbl_8671, by command.
constexpr Command kCommands[0x4B] = {
    cmd_move,                  // 00
    cmd_jump,                  // 01
    cmd_fall,                  // 02
    cmd_restart,               // 03
    cmd_stop_script,           // 04
    cmd_wait,                  // 05
    cmd_turn_quarter,          // 06
    cmd_wave,                  // 07
    cmd_fly,                   // 08
    cmd_wave_turn,             // 09
    cmd_wave_turn_once,        // 0A
    cmd_stop_wait,             // 0B
    cmd_next_animation,        // 0C
    cmd_set_wait,              // 0D
    cmd_jump_speed,            // 0E
    cmd_move_back,             // 0F
    cmd_head_left_edge,        // 10
    cmd_over_player,           // 11
    cmd_drop_in,               // 12
    cmd_turn_round_facing,     // 13
    cmd_animation_0A,          // 14
    cmd_script,                // 15
    cmd_shift,                 // 16
    cmd_picture,               // 17
    cmd_fall,                  // 18
    cmd_turn_to_random_point,  // 19
    cmd_turn_to_player,        // 1A
    cmd_wave_for,              // 1B
    cmd_end_script,            // 1C
    cmd_formation,             // 1D
    cmd_formation_script,      // 1E
    cmd_formation_pass,        // 1F
    cmd_create_aimed,          // 20
    cmd_nothing,               // 21
    cmd_fly_fine,              // 22
    cmd_fly_by_part,           // 23
    cmd_fly_by_part,           // 24
    cmd_throw,                 // 25
    cmd_shake,                 // 26
    cmd_random_place,          // 27
    cmd_animation,             // 28
    cmd_clear,                 // 29
    cmd_next,                  // 2A
    cmd_only_moving,           // 2B
    cmd_blink,                 // 2C
    cmd_move_by_list_A0B5,     // 2D
    cmd_turn_to,               // 2E
    cmd_random_wait,           // 2F
    cmd_last_one,              // 30
    cmd_defeated,              // 31
    cmd_face_player_way,       // 32
    cmd_move_by,               // 33
    cmd_create,                // 34
    cmd_not_moving,            // 35
    cmd_moving,                // 36
    cmd_return,                // 37
    cmd_turn_round,            // 38
    cmd_show,                  // 39
    cmd_sound,                 // 3A
    cmd_palette_bits,          // 3B
    cmd_set_counter,           // 3C
    cmd_repeat,                // 3D
    cmd_hide,                  // 3E
    cmd_colour,                // 3F
    cmd_skip,                  // 40
    cmd_circle_to_player,      // 41
    cmd_fly_fine_on,           // 42
    cmd_turn_to_point,         // 43
    cmd_fall,                  // 44
    cmd_call,                  // 45
    cmd_sprite,                // 46
    cmd_skip,                  // 47
    cmd_move_by_list_A03A,     // 48
    cmd_add_speed_y,           // 49
    cmd_become_18,             // 4A
};

}  // namespace

bool run_command(Machine& m, uint8_t x, uint8_t command) {
    if (command >= 0x4B) return false;
    kCommands[command](Cmd{m, x});
    return true;
}

}  // namespace game::objects::boss
