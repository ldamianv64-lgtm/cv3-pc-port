// Sprite engine, rewritten from bank_9A.asm ($8001-$823D).
//
// Once per frame, after the game logic, every visible object (ram_obj_*,
// 28 slots) becomes hardware sprites in the OAM buffer (ram_spr_Y/T/A/X at
// $0200), which the next NMI copies to the PPU.
//
// An object's look comes from tbl_823E_sprite_data: a table per object type
// (ram_obj_type), indexed by ram_obj_anim_id, pointing to a frame:
//
//   count
//   per sprite:  Y   offset from the object, signed, times 2; bit 0 set
//                    means the sprite has no attribute byte and reuses
//                    the previous one
//                T   tile
//                A   attribute; bits 0-1 replaced by the object's palette
//                    (ram_obj_spr_A) when that is nonzero
//                X   offset, signed
//
// Objects facing 0 are mirrored: the attribute's horizontal flip toggles and
// the X offset becomes $F8 - X. Sprites that end up off the left or right
// edge are hidden (Y = $F4); widescreen draws them in the margins.
//
// The NES shows at most 8 sprites per scanline. To share out the flicker
// when there are more, the first OAM slot moves by 17 slots every frame and
// consecutive sprites go 49 slots apart, which visits all 64 slots. The
// credits fill OAM in order instead, without clipping.
#include "game/sprites.h"

#include <cstring>

#include "game/randomizer.h"
#include "game/rewrite.h"
#include "game/wide_gameplay.h"
#include "names/val.h"

namespace game::sprites {

namespace {

constexpr uint16_t kTblSpriteData = 0x823E;   // tbl_823E_sprite_data
constexpr uint8_t kObjects = 0x1C;
constexpr uint8_t kSprites = 0x40;            // OAM holds 64 sprites
constexpr uint8_t kHiddenY = 0xF4;
constexpr uint8_t kFrameStep = 0x44;          // first slot moves 17 slots per frame
constexpr uint8_t kSlotStep = 0xC4;           // 49 slots between sprites
// The attribute of the last sprite drawn (ram_0010_temp). It is kept in RAM
// because, as in the original, an object whose first sprite has no
// attribute byte reuses the one left by the previous object.
constexpr uint16_t kLastAttr = 0x0010;

class Engine {
public:
    explicit Engine(Machine& m) : m(m) {}

    // sub_0x034011_sprite_engine.
    void draw() {
        owners_.clear();
        draw_frame();
        // Owners of the sprites just written (for in-between frames).
        std::memcpy(owners_.oam, m.ram + ram_spr_Y, 256);
    }

private:
    void draw_frame() {
        if (m.ram[ram_main_script] == con_0018_credits_1) {
            draw_in_order();
            return;
        }
        budget_ = kSprites;
        m.ram[ram_0020_base_oam_offset] += kFrameStep;
        slot_ = m.ram[ram_0020_base_oam_offset];
        step_ = kSlotStep;
        if (m.tweaks.fixed_sprite_order) {   // (enhancement) the same order every frame: no flicker
            slot_ = 0;
            step_ = 4;
        }
        for (uint8_t obj = 0; obj < kObjects; obj++) {
            if (!visible(obj)) continue;
            if (!draw_spread(obj)) return;   // all 64 sprites used
        }
        do {   // hide the unused slots
            m.ram[ram_spr_Y + slot_] = kHiddenY;
            slot_ += step_;
        } while (--budget_ != 0);
    }

    Machine& m;
    OamOwners& owners_ = m.oam_owners_buffer;
    uint8_t slot_ = 0;     // OAM byte offset of the next sprite
    uint8_t step_ = 0;     // OAM bytes from one sprite to the next
    uint8_t budget_ = 0;   // sprites left

    bool visible(uint8_t obj) {
        return m.ram[ram_obj_anim_id + obj] != 0 && !(m.ram[ram_obj_flags + obj] & 0x80);
    }

    void note_object(uint8_t obj, uint8_t pos_x, uint8_t pos_y) {
        owners_.obj_x[obj] = pos_x;
        owners_.obj_y[obj] = pos_y;
        owners_.obj_type[obj] = m.ram[ram_obj_type + obj];
    }

    // The object's current frame in tbl_823E_sprite_data.
    uint16_t frame(uint8_t obj) {
        uint16_t anims = m.read16(uint16_t(kTblSpriteData + m.ram[ram_obj_type + obj]));
        uint8_t anim = m.ram[ram_obj_anim_id + obj];
        return m.read(uint16_t(anims + anim)) | m.read(uint16_t(anims + uint8_t(anim + 1))) << 8;
    }

    // The Y byte: offset (signed, halved) and whether an attribute follows.
    static uint8_t y_offset(uint8_t b) { return uint8_t(int8_t(b) >> 1); }
    static bool has_attr(uint8_t b) { return !(b & 1); }

    uint8_t attr_with_palette(uint8_t attr, uint8_t palette) {
        return palette ? uint8_t((attr & 0xFC) | palette) : attr;
    }

    // sub_8079_draw_sprites_random_priority. False once the budget is used up
    // (the original pops its caller's return address and leaves the engine).
    bool draw_spread(uint8_t obj) {
        uint8_t type = m.ram[ram_obj_type + obj];
        uint8_t palette = m.ram[ram_obj_spr_A + obj];
        uint8_t pos_y = m.ram[ram_obj_pos_Y_lo + obj];
        uint8_t pos_x = m.ram[ram_obj_pos_X_lo + obj];
        bool mirrored = m.ram[ram_obj_facing + obj] == 0;
        // sub_817B: in ram_00B0_oam_flag mode, object types from $16 on use
        // the other half of the sprite tiles.
        uint8_t tile_add = (m.ram[ram_00B0_oam_flag] != 0 && type >= 0x16) ? 0x80 : 0x00;
        // (the enemy randomizer) an enemy away from home: its home's art.
        const randomizer::EnemyKind* kind = randomizer::kind_of(m, obj);
        const SpriteArt* art = kind ? &kind->art : nullptr;
        if (kind) tile_add = (kind->oam_flag != 0 && type >= 0x16) ? 0x80 : 0x00;
        if (obj < 0x1C && m.obj_art_frame[obj] == m.frame_count + 1) art = &m.obj_art[obj];   // (an object's own)
        uint16_t data = frame(obj);
        uint8_t count = m.read(data);
        uint8_t i = 0;
        note_object(obj, pos_x, pos_y);
        // (widescreen gameplay) objects in the margins, and the pieces off
        // the screen only drawn there (game/wide_gameplay.h).
        const bool wide = wide::margin(m) != 0;
        const int screen_x = wide ? wide::object_x(m, obj) : pos_x;
        for (;;) {
            uint8_t b = m.read(uint16_t(data + ++i));
            uint8_t y = uint8_t(pos_y + y_offset(b));
            uint8_t tile = uint8_t(m.read(uint16_t(data + ++i)) + tile_add);
            if (has_attr(b)) {
                uint8_t attr = attr_with_palette(m.read(uint16_t(data + ++i)), palette);
                m.ram[kLastAttr] = mirrored ? attr ^ 0x40 : attr;
            }
            uint8_t attr = m.ram[kLastAttr];
            uint8_t x_off = m.read(uint16_t(data + ++i));
            if (mirrored) x_off = uint8_t(0xF8 - x_off);
            int x = screen_x + int8_t(x_off);
            bool off = x < 0 || x > 0xFF;
            if (off && wide) {
                owners_.add_overhang(x, y, tile, attr, art, obj);
                if (--count == 0) return true;
                continue;
            }
            owners_.owner[slot_ >> 2] = obj;
            owners_.art[slot_ >> 2] = art;
            m.ram[ram_spr_Y + slot_] = y;
            m.ram[ram_spr_T + slot_] = tile;
            m.ram[ram_spr_A + slot_] = attr;
            if (off) {
                owners_.add_overhang(x, y, tile, attr, art, obj);
                m.ram[ram_spr_Y + slot_] = kHiddenY;
            } else {
                m.ram[ram_spr_X + slot_] = uint8_t(x);
            }
            slot_ += step_;
            if (--budget_ == 0) return false;
            if (--count == 0) return true;
        }
    }

    // loc_8188: the credits.
    void draw_in_order() {
        budget_ = kSprites;
        slot_ = 0;
        for (uint8_t obj = 0; obj < kObjects; obj++)
            if (visible(obj)) draw_in_order(obj);
        do {   // hide the rest (all of OAM if it filled up exactly)
            m.ram[ram_spr_Y + slot_] = kHiddenY;
            slot_ += 4;
        } while (slot_ != 0);
    }

    // sub_81DC_draw_sprites_normally. Once the budget runs out the next
    // objects draw anyway (it wraps), as in the original.
    void draw_in_order(uint8_t obj) {
        uint8_t palette = m.ram[ram_obj_spr_A + obj];
        uint8_t pos_y = m.ram[ram_obj_pos_Y_lo + obj];
        uint8_t pos_x = m.ram[ram_obj_pos_X_lo + obj];
        uint16_t data = frame(obj);
        uint8_t count = m.read(data);
        uint8_t i = 1;
        note_object(obj, pos_x, pos_y);
        for (;;) {
            owners_.owner[slot_ >> 2] = obj;
            uint8_t b = m.read(uint16_t(data + i));
            m.ram[ram_spr_Y + slot_] = uint8_t(pos_y + y_offset(b));
            m.ram[ram_spr_T + slot_] = m.read(uint16_t(data + ++i));
            if (has_attr(b)) m.ram[kLastAttr] = attr_with_palette(m.read(uint16_t(data + ++i)), palette);
            m.ram[ram_spr_A + slot_] = m.ram[kLastAttr];
            m.ram[ram_spr_X + slot_] = uint8_t(m.read(uint16_t(data + ++i)) + pos_x);
            i++;
            slot_ += 4;
            if (--budget_ == 0 || --count == 0) return;
        }
    }
};

}  // namespace

void draw(Machine& m) { Engine(m).draw(); }

}  // namespace game::sprites
