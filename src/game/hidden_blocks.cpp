// Hidden blocks (bank_84.asm $AF9D-$B57F): special slots $1A / $1B.
//
// A breakable block hides an item (ram_078B: meat, a heart, nothing, the
// double or triple shot, a life); one to three of its 16-pixel parts
// ($0D / $0E, ram_0799 / ram_079B once broken) are hit by the whip or holy
// water. Broken (its kind marked at ram_00F4 so it stays broken), the item
// appears (ram_078D 1), falls with gravity to the floor (2), and is picked
// up within reach (ram_078D $80: done). The blocks move with the camera
// like the objects; one a screen away past X $41-$BF goes, its loader
// entry freed. A broken part's tiles are blanked (two rows of the
// nametable), its collision cleared, and rubble flies (sub_B40D).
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

namespace game::objects {

namespace {

uint8_t& field(Machine& m, uint16_t base, uint8_t x) { return m.ram[base + x]; }

// |a - b|, one short when a < b (the original's EOR without the +1).
uint8_t rough_distance(uint8_t a, uint8_t b) { return a >= b ? uint8_t(a - b) : uint8_t(~(a - b)); }

// sub_B28C: back to its place, invisible, done.
void finish(Machine& m, uint8_t x) {
    field(m, ram_obj_pos_Y_lo, x) = field(m, ram_079F, x);
    field(m, ram_obj_anim_id, x) = 0;
    field(m, ram_obj_type, x) = con_obj_type_00;
    field(m, ram_obj_flags, x) = con_obj_flag_02;
    field(m, ram_078D, x) = 0x80;
}

// sub_B348: the double / triple shot only for Trevor and Grant with a
// subweapon that takes it (tbl_B083); else a heart.
bool shot_upgrade_useless(Machine& m) {
    uint8_t who = m.ram[ram_plr_id];
    if (who == 0x01 || who == 0x03) return true;
    return m.read(uint16_t(lbl::tbl_B083_subweapon_flag + m.ram[ram_subweapon_id + m.ram[ram_player]])) == 0;
}

// loc_B2EB: picked up.
void collect(Machine& m, uint8_t x) {
    finish(m, x);
    uint8_t item = field(m, ram_078B, x);
    auto heart = [&] {
        play_sound(m, con_sfx_pick_up_heart);
        far_call(m, 0x80, [](Machine& mm) { add_hearts(mm, 0x05); });   // sub_E760
    };
    switch (item) {
    case 0x00: {   // meat: 32 hp, at most 64
        play_sound(m, con_sfx_pick_up_meat);
        uint8_t hp = uint8_t(m.ram[ram_hp_player] + 0x20);
        m.ram[ram_hp_player] = hp >= 0x41 ? 0x40 : hp;
        break;
    }
    case 0x01: heart(); break;
    case 0x02: break;
    case 0x04: far_call(m, 0x80, add_life); break;   // sub_E748
    default:   // 03 double, 05 triple
        if (shot_upgrade_useless(m)) {
            heart();
            break;
        }
        m.ram[ram_subweapon_multiplier + m.ram[ram_player]] = item == 0x03 ? 0x01 : 0x02;
        play_sound(m, con_sfx_pick_up_weapon);
        m.ram[ram_009C] = 0;
        break;
    }
}

// sub_B2A5: the parts still whole: $0D (above, or the block) and $0E
// (below); ram_0006 the first, ram_0007 how many.
void whole_parts(Machine& m, uint8_t x) {
    uint8_t parts;
    if (field(m, ram_0797, x) == 0) {
        parts = 0x01;
        m.ram[ram_000D_t011_pair] = field(m, ram_obj_pos_Y_lo, x);
    } else {
        parts = 0;
        if (field(m, ram_0799, x) == 0) {
            m.ram[ram_000D_t011_pair] = uint8_t(field(m, ram_obj_pos_Y_lo, x) - 0x08);
            parts++;
        }
        if (field(m, ram_079B, x) == 0) {
            m.ram[ram_000D_t011_pair + 1] = uint8_t(field(m, ram_obj_pos_Y_lo, x) + 0x08);
            parts = uint8_t(parts + 2);
        }
    }
    m.ram[ram_000F_tFFE_useless] = parts;
    if (parts == 0x03) {
        m.ram[ram_0007_t01E] = 0x02;
        m.ram[ram_0006_t019] = 0;
    } else {
        m.ram[ram_0006_t019] = uint8_t(parts - 1);
        m.ram[ram_0007_t01E] = 0x01;
    }
}

// A row of two blank tiles at ram_ppu_address (mode 1).
void blank_pair(Machine& m) {
    uint8_t x = open_record(m, con_buf_mode_01);
    m.ram[ram_ppu_buffer + x++] = 0;
    m.ram[ram_ppu_buffer + x++] = 0;
    m.ram[ram_index_ppu_buffer] = x;
    close_record(m, x);
}

// loc_B4BB: rubble (object 0D) in the free slots $14-$16 at the block
// (tbl_B528_offset picks tbl_B540's places and speeds by the frame).
void rubble(Machine& m) {
    uint8_t block = m.ram[ram_006C_object_index];
    m.ram[ram_0004_t02B_pos_X_lo] = field(m, ram_obj_pos_X_lo, block);
    m.ram[ram_0005_t019_pos_Y_lo] = field(m, ram_obj_pos_Y_lo, block);
    m.ram[ram_0000_t0BE] = m.ram[ram_frm_cnt] & 0x07;
    m.ram[ram_0000_t0BE] = uint8_t(uint8_t(m.ram[ram_0000_t0BE] << 1) + (m.ram[ram_0000_t0BE]));
    for (uint8_t x = 0x14; x < 0x17; x++) {
        if (field(m, ram_obj_id, x) != 0) continue;
        field(m, ram_obj_id, x) = con_obj_id_0D;
        field(m, ram_obj_stun_timer, x) = 0;
        uint8_t k = m.read(uint16_t(lbl::tbl_B528_offset + m.ram[ram_0000_t0BE]++));
        m.ram[ram_0002_t04B] = uint8_t(k << 1);
        uint8_t y = uint8_t(uint8_t(k << 2) + (m.ram[ram_0002_t04B]));
        field(m, ram_obj_pos_X_lo, x) = uint8_t(m.read(uint16_t(lbl::tbl_B540 + y)) + (m.ram[ram_0004_t02B_pos_X_lo]));
        field(m, ram_obj_pos_Y_lo, x) = uint8_t(m.read(uint16_t(lbl::tbl_B540 + y + 1)) + (m.ram[ram_0005_t019_pos_Y_lo]));
        field(m, ram_obj_spd_X_lo, x) = m.read(uint16_t(lbl::tbl_B540 + y + 2));
        field(m, ram_obj_spd_X_fr, x) = m.read(uint16_t(lbl::tbl_B540 + y + 3));
        field(m, ram_obj_spd_Y_lo, x) = m.read(uint16_t(lbl::tbl_B540 + y + 4));
        field(m, ram_obj_spd_Y_fr, x) = m.read(uint16_t(lbl::tbl_B540 + y + 5));
    }
}

// The part's collision byte: its left or right half (bit 4 of x) cleared.
void clear_collision(Machine& m, uint8_t index, uint8_t x_bits) {
    uint8_t& byte = m.ram[uint16_t(ram_06E0_level_data + index)];
    byte = (x_bits & 0x10) ? (byte & 0xF0) : (byte & 0x0F);
}

// sub_B40D_destroy_hidden_block: part ram_0006 ($0D/$0E its y) of block x:
// its 2x2 tiles blanked, its collision cleared, rubble.
void destroy_part(Machine& m, uint8_t x) {
    uint8_t part_y = m.ram[uint16_t(ram_000D_t011_pair + m.ram[ram_0006_t019])];
    if (m.ram[ram_blk_scroll_type] & 0x80) {   // loc_B362: vertical rooms (nametable $2800)
        write_byte_to_buffer(m, con_buf_mode_01);
        m.ram[ram_ppu_address_hi] = 0;
        uint8_t line = sbc(m, part_y, 0x33, true);
        if (!m.cpu.c) {
            line = adc(m, line, m.ram[ram_cam_pos_lo], false);
            if (!m.cpu.c) line = sbc(m, line, 0x10, true);
        } else {
            line = adc(m, line, m.ram[ram_cam_pos_lo], false);
            if (m.cpu.c) line = adc(m, line, 0x10, false);
        }
        if (line >= 0xF0) line = adc(m, line, 0x10, false);
        unsigned row = (line & 0xF0) << 2;
        m.ram[ram_ppu_address_hi] = uint8_t(row >> 8);
        m.ram[ram_ppu_address_lo] = uint8_t(row);
        m.ram[ram_ppu_address_lo] = uint8_t(uint8_t((field(m, ram_obj_pos_X_lo, m.ram[ram_006C_object_index]) & 0xF0) >> 3) + (m.ram[ram_ppu_address_lo]));
        write_byte_to_buffer(m, m.ram[ram_ppu_address_lo]);
        m.ram[ram_ppu_address_hi] = uint8_t((m.ram[ram_ppu_address_hi]) + 0x28);
        write_byte_to_buffer(m, m.ram[ram_ppu_address_hi]);
        write_byte_to_buffer(m, 0);
        write_byte_to_buffer(m, 0);
        close_record(m, m.ram[ram_index_ppu_buffer]);
        write_byte_to_buffer(m, con_buf_mode_01);
        write_byte_to_buffer(m, uint8_t((m.ram[ram_ppu_address_lo]) + 0x20));
        write_byte_to_buffer(m, m.ram[ram_ppu_address_hi]);
        write_byte_to_buffer(m, 0);
        write_byte_to_buffer(m, 0);
        close_record(m, m.ram[ram_index_ppu_buffer]);
        x = m.ram[ram_006C_object_index];
        block_at_object(m, x, 0xF8, uint8_t(part_y - field(m, ram_obj_pos_Y_lo, x)));
        clear_collision(m, m.cpu.y, field(m, ram_obj_pos_X_lo, x));
        return rubble(m);
    }
    // Horizontal rooms: the column in the world, its nametable by the screen.
    m.ram[ram_000A_t026] = adc(m, field(m, ram_obj_pos_X_lo, x), m.ram[ram_cam_pos_lo], false) & 0xF0;
    m.ram[ram_000B_t005] = uint8_t((m.ram[ram_cam_pos_hi]) + 0x00 + (m.cpu.c ? 1 : 0));
    m.ram[ram_0008_t062] = part_y & 0xF0;
    unsigned row = m.ram[ram_0008_t062] << 2;
    m.ram[ram_ppu_address_hi] = uint8_t(row >> 8);
    m.ram[ram_ppu_address_lo] = uint8_t(uint8_t(m.ram[ram_000A_t026] >> 3) + uint8_t(row));
    uint8_t table = ((m.ram[ram_000B_t005] ^ m.ram[ram_0075]) & 0x01) ? 0x24 : 0x20;
    m.ram[ram_ppu_address_hi] = uint8_t(table + (m.ram[ram_ppu_address_hi]));
    blank_pair(m);
    m.ram[ram_ppu_address_lo] = uint8_t(0x20 + (m.ram[ram_ppu_address_lo]));
    blank_pair(m);
    // The collision byte: the column pair (tbl_0x03FD68 by screen, mod 12), the row.
    m.ram[ram_0000_t0BC] = m.ram[ram_000A_t026] >> 5;
    uint8_t column = uint8_t(m.read(uint16_t(lbl::tbl_0x03FD68 + m.ram[ram_000B_t004_hi])) + (m.ram[ram_0000_t0BC]));
    if (column >= 0x0C) column = uint8_t(column - 0x0C);
    m.ram[ram_0000_t0BD] = m.read(uint16_t(lbl::tbl_0x03FD5C + column));
    uint8_t index = uint8_t(uint8_t(uint8_t((m.ram[ram_0008_t062]) - 0x20) >> 4) + (m.ram[ram_0000_t0BD]));
    clear_collision(m, index, m.ram[ram_000A_t026]);
    rubble(m);
}

// loc_B1F9: part ram_0006 broken: the tiles destroyed; all broken: its kind
// marked, the item next.
void break_part(Machine& m, uint8_t x) {
    play_sound(m, con_sfx_destroy_block);
    destroy_part(m, x);
    if (field(m, ram_0797, x) != 0) {
        if (m.ram[ram_0006_t019] == 0)
            field(m, ram_0799, x) = 0xFF;
        else
            field(m, ram_079B, x) = 0xFF;
        if ((field(m, ram_0799, x) & field(m, ram_079B, x)) != 0xFF) return;
    }
    m.ram[ram_00F4 + field(m, ram_079D, x)] = 0xFF;
    field(m, ram_078D, x)++;
}

// sub_B16E: hit by the whip (a part within 8 of the whip's height, the
// block within the whip's reach, tbl_B22B / tbl_B230) or by holy water
// (object $0A within 8 and 16).
void check_hits(Machine& m, uint8_t x) {
    if (field(m, ram_obj_flags, x) & (con_obj_flag_01 | con_obj_flag_not_visible)) return;
    if (field(m, ram_078D, x) != 0) {   // bra_B147: the item, picked up
        if (field(m, ram_obj_anim_id, x) == 0) return;
        if (rough_distance(m.ram[ram_plr_pos_X_lo], field(m, ram_obj_pos_X_lo, x)) >= 0x0C) return;
        if (rough_distance(m.ram[ram_plr_pos_Y_lo], field(m, ram_obj_pos_Y_lo, x)) >= 0x10) return;
        collect(m, x);
        return;
    }
    whole_parts(m, x);
    if (m.ram[ram_061D_wpn_damage + con_obj_index_weapon] == 0) {   // loc_B23E
        m.ram[ram_0004_t02A_pos_X_lo] = field(m, ram_obj_pos_X_lo, x);
        m.ram[ram_0005_tFFB_useless] = field(m, ram_obj_pos_Y_lo, x);
        for (uint8_t w = 0x14; w < 0x17; w++) {
            if (field(m, ram_obj_id, w) != 0x0A) continue;
            m.ram[ram_0000_t0B7_loop_counter] = m.ram[ram_0007_t01E];
            for (uint8_t p = m.ram[ram_0006_t019];; p++) {
                if (rough_distance(field(m, ram_obj_pos_Y_lo, w), m.ram[ram_000D_t011_pair + p]) < 0x08) {
                    uint8_t wx = field(m, ram_obj_pos_X_lo, w), bx = m.ram[ram_0004_t02A_pos_X_lo];
                    // (SBC with the carry the compare left clear: one more)
                    uint8_t d = uint8_t(wx - bx - 1);
                    if (wx < uint8_t(bx + 1) || bx == 0xFF) d = uint8_t(~d);
                    if (d < 0x10) {
                        field(m, ram_061D_obj, w) = 0x10;
                        break_part(m, x);
                        return;
                    }
                }
                if (--m.ram[ram_0000_t0B7_loop_counter] == 0) break;
            }
        }
        return;
    }
    for (;;) {   // loc_B18F
        uint8_t whip_y = uint8_t(m.ram[ram_plr_pos_Y_lo] + m.read(uint16_t(lbl::tbl_B235_pos_Y_lo + m.ram[ram_copy_plr_id])));
        if (rough_distance(whip_y, m.ram[ram_000D_t011_pair + m.ram[ram_0006_t019]]) < 0x08) {
            uint8_t whip = m.ram[ram_wpn_id + con_obj_index_weapon];
            uint8_t reach = m.read(uint16_t(lbl::tbl_B22B_pos_X_lo + whip));
            uint16_t tip = m.ram[ram_plr_facing] ? uint16_t(m.ram[ram_plr_pos_X_lo] - reach) : uint16_t(m.ram[ram_plr_pos_X_lo] + reach);
            m.ram[ram_000A_t025_lo] = uint8_t(tip);
            m.ram[ram_000B_t004_hi] = uint8_t(tip >> 8);
            uint16_t d = uint16_t(tip - field(m, ram_obj_pos_X_lo, x));
            if (tip < field(m, ram_obj_pos_X_lo, x)) d = uint16_t(-d);   // (only a borrow negates)
            m.ram[ram_0014_t003] = uint8_t(d);
            m.ram[ram_0015_t005] = uint8_t(d >> 8);
            if (m.ram[ram_0015_t005] == 0) {
                if (m.ram[ram_0014_t003] >= m.read(uint16_t(lbl::tbl_B230_pos_X_lo + whip))) return;
                break_part(m, x);
                return;
            }
        }
        m.ram[ram_0006_t019]++;   // bra_B188
        if (--m.ram[ram_0007_t01E] == 0) return;
    }
}

// The item's look by ram_078B (tbl_B077); the shot upgrades by what the
// player has (none useful: a heart, 078B 1; double held: triple, 5).
void item_look(Machine& m, uint8_t x) {
    uint8_t item = field(m, ram_078B, x);
    if (item == 0x03) {   // bra_B042
        uint8_t player = m.ram[ram_player];
        uint8_t takes = m.read(uint16_t(lbl::tbl_B083_subweapon_flag + m.ram[ram_subweapon_id + player]));
        uint8_t shots = m.ram[ram_subweapon_multiplier + player];
        bool heart = takes == 0 || (takes != 0xFF && shots != 0);
        if (!heart) {   // bra_B05F
            if (shots == 0)
                item = 0x03;
            else if (shots == 0x01)
                item = field(m, ram_078B, x) = 0x05;
            else
                heart = true;
        }
        if (heart) item = field(m, ram_078B, x) = 0x01;
    }
    uint8_t k = uint8_t(item * 2);
    field(m, ram_obj_anim_id, x) = m.read(uint16_t(lbl::tbl_B077_animation_data + k));
    field(m, ram_obj_type, x) = m.read(uint16_t(lbl::tbl_B077_animation_data + k + 1));
}

// loc_B08F: with the camera; a screen away past $41-$BF it goes.
void scroll(Machine& m, uint8_t x) {
    uint8_t cam = m.ram[ram_006E_cam_speed];
    auto gone = [&] {   // bra_B123
        field(m, ram_obj_flags, x) = con_obj_flag_00;
        field(m, ram_obj_anim_id, x) = 0;
        field(m, ram_obj_pos_X_lo, x) = 0;
        field(m, ram_obj_pos_Y_lo, x) = 0;
    };
    if (m.ram[ram_blk_scroll_type] & 0x80) {   // loc_B132_vertical
        unsigned sum = field(m, ram_obj_pos_Y_lo, x) + cam;
        field(m, ram_obj_pos_Y_lo, x) = uint8_t(sum);
        bool down = !(cam & 0x80);
        if ((sum > 0xFF) == down) gone();
        return;
    }
    uint8_t& px = field(m, ram_obj_pos_X_lo, x);
    m.ram[ram_0001_t050_some_obj_flags] = field(m, ram_obj_flags, x) & con_obj_flag_01;
    m.ram[ram_0000_t114] = (cam & 0x80) ? 0xFF : 0x00;
    unsigned borrow = px < cam;
    px = uint8_t(px - cam);
    uint8_t away = uint8_t((m.ram[ram_0001_t050_some_obj_flags] - m.ram[ram_0000_t114] - borrow) & 0x01);
    m.ram[ram_0001_t050_some_obj_flags] = away;
    if (away) {   // bra_B0CD
        uint8_t& state = field(m, ram_078D, x);
        if (state != 0 || (field(m, ram_0797, x) != 0 && (field(m, ram_0799, x) | field(m, ram_079B, x)) != 0)) state = 0x80;
        field(m, ram_obj_anim_id, x) = 0;
        if (px >= 0x41 && px < 0xC0) {
            uint8_t entry = field(m, ram_078F, x);
            if (px & 0x80) {
                if ((m.ram[ram_07A1] & 0x80) || entry >= m.ram[ram_07A1]) m.ram[ram_07A1] = entry;
            } else if (entry < m.ram[ram_07A2]) {
                m.ram[ram_07A2] = entry;
            }
            m.ram[ram_0782 + entry] = 0;
            gone();
            return;
        }
        m.ram[ram_0001_t050_some_obj_flags] = away | con_obj_flag_not_visible;   // bra_B0BA
    }
    field(m, ram_obj_flags, x) = uint8_t((field(m, ram_obj_flags, x) & ~(con_obj_flag_01 | con_obj_flag_not_visible)) | m.ram[ram_0001_t050_some_obj_flags]);
}

// sub_AFAD.
void run_block(Machine& m, uint8_t x) {
    m.ram[ram_006C_object_index] = x;
    uint8_t state = field(m, ram_078D, x);
    if (!(state & 0x80)) {
        if (state == 0) {   // hidden
            field(m, ram_079F, x) = field(m, ram_obj_pos_Y_lo, x);
        } else if (state == 0x01) {   // broken: the item appears
            field(m, ram_obj_flags, x) = con_obj_flag_02;
            field(m, ram_0793, x) = 0;
            field(m, ram_0795, x) = 0;
            field(m, ram_078D, x)++;
            item_look(m, x);
        } else if (state == 0x02) {   // falling ($40/256 more each frame) to the floor
            uint16_t speed = uint16_t((field(m, ram_0793, x) << 8 | field(m, ram_0795, x)) + 0x0040);
            field(m, ram_0795, x) = uint8_t(speed);
            field(m, ram_0793, x) = uint8_t(speed >> 8);
            unsigned fr = field(m, ram_0791, x) + field(m, ram_0795, x);
            field(m, ram_0791, x) = uint8_t(fr);
            uint8_t y = field(m, ram_obj_pos_Y_lo, x) = uint8_t(field(m, ram_obj_pos_Y_lo, x) + field(m, ram_0793, x) + (fr >> 8));
            if (y >= 0xE0) {
                finish(m, x);
                return;
            }
            bool floor = (m.ram[ram_blk_scroll_type] & 0x80) ? block_at_object(m, x, 0x00, 0x08) != 0
                                                              : block_at_screen(m, field(m, ram_obj_pos_X_lo, x), uint8_t(y + 0x08)) != 0;
            if (floor) field(m, ram_078D, x)++;
        }
        check_hits(m, x);   // loc_AFBC
    }
    scroll(m, m.ram[ram_006C_object_index]);
}

}  // namespace

// sub_0x00AFAD_object_slots_1A_1B.
void run_hidden_blocks(Machine& m) {
    for (uint8_t x = 0x1A; x < 0x1C; x++)
        if (field(m, ram_obj_flags, x) != con_obj_flag_00) run_block(m, x);
}

}  // namespace game::objects
