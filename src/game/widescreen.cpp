#include "game/widescreen.h"

#include "game/rewrite.h"
#include "names/val.h"

namespace game {

namespace {

constexpr int kPlayfieldTop = 48;   // the status bar's 6 tile rows above
constexpr int kColumns = 2 * WideMargins::kMaxMargin;
constexpr uint8_t kBehind = 0x80;
constexpr uint8_t kScriptDoor = 0x08;   // ram_002A_script: go_through_door (game/gameplay.cpp)

// A byte of 8 KB PRG bank `bank8k` at CPU address `addr`.
uint8_t prg_byte(const Rom& rom, unsigned bank8k, uint16_t addr) {
    size_t banks = rom.prg.size() / 0x2000;
    return rom.prg[(bank8k % banks) * 0x2000 + (addr & 0x1FFF)];
}

// sub_C905_select_proper_prg_bank_for_blk, without mapping it: the room's
// data bank from tbl_C94B_prg_bank (in the level engine's bank, 8 KB bank $1E).
uint8_t room_bank(const Machine& m, const Rom& rom) {
    uint8_t stage = m.ram[ram_blk_id_hi], room = m.ram[ram_blk_id_lo], part = m.ram[ram_blk_id_fr];
    uint8_t y = stage;
    if (stage == 0x0E && room == 0 && part == 0x01) y = 0x01;   // Final Clock Tower
    if (stage == 0x0D) {                                        // Castle Tower
        if (room == 0 && part <= 0x01) y = 0x02;
        else if ((room == 0x02 && part == 0x02) || (room == 0x03 && part == 0)) y = 0x05;
    }
    return prg_byte(rom, 0x1E, uint16_t(lbl::tbl_C94B_prg_bank + y));
}

uint16_t word(const Machine& m, uint16_t at) { return uint16_t(m.ram[at] | m.ram[at + 1] << 8); }

}  // namespace

WideMargins::Room WideMargins::read_room(const Machine& m, const Rom& rom) {
    Room r;
    if (m.ram[ram_main_script] != con_0018_gameplay) return r;
    if (m.ram[ram_blk_scroll_type] & 0x80) return r;   // vertical rooms are a screen wide
    r.valid = true;
    r.bank = room_bank(m, rom);
    r.end = (m.ram[ram_0071_blk_config_cam_pos_hi] + 1) * 256;
    r.map = word(m, ram_0050_t000_data);
    r.tiles = word(m, ram_tile_blocks_data);
    r.attributes = word(m, ram_005F_t000_nametable_attr_data);
    return r;
}

bool WideMargins::in_door(const Machine& m) {
    return m.ram[ram_main_script] == con_0018_gameplay && m.ram[ram_002A_script] == kScriptDoor;
}

void WideMargins::track(const Machine& m, const Rom& rom) {
    if (!in_door(m)) before_door_ = read_room(m, rom);
}

uint8_t WideMargins::rom_byte(const Room& room, uint16_t addr) const {
    return prg_byte(*rom_, (room.bank & 0x7E) | ((addr - 0x8000) >> 13 & 1), addr);
}

int WideMargins::column(int x) {
    if (x < 0) return x >= -kMaxMargin ? x + kMaxMargin : -1;
    if (x >= Ppu::kWidth) return x < Ppu::kWidth + kMaxMargin ? x - Ppu::kWidth + kMaxMargin : -1;
    return -1;
}

bool WideMargins::begin(const Machine& m, const Rom& rom) {
    m_ = &m;
    rom_ = &rom;
    room_ = read_room(m, rom);
    if (!room_.valid) return false;
    // Through a door the camera keeps the old room's coordinates: the next
    // room starts at the old one's end (or, to the left, ends at its start).
    door_ = in_door(m) && before_door_.valid;
    door_right_ = m.ram[ram_camera_movement_direction] != 0;
    camera_ = int16_t(m.ram[ram_copy_cam_pos_hi] << 8 | m.ram[ram_copy_cam_pos_lo]);
    pattern_table_ = (m.ppu.ctrl() & 0x10) ? 0x1000 : 0x0000;

    // The sprites, front to back: the PPU's (OAM order), then the hidden ones.
    sprites_.assign(size_t(kColumns) * Ppu::kHeight, 0);
    sprite_arts_.assign(sprites_.size(), nullptr);
    sprite_owners_.assign(sprites_.size(), kNone);
    if (m.ppu.mask() & 0x10) {
        for (int i = 0; i < 64; i++) {
            const uint8_t* s = m.ppu.oam + i * 4;
            if (s[3] > Ppu::kWidth - 8) add_sprite(s[3], s[0], s[1], s[2], m.ppu.sprite_art[i], m.oam_owners_shown.owner[i]);
        }
        const OamOwners& shown = m.oam_owners_shown;
        for (int i = 0; i < shown.overhang_count; i++) {
            const OamOwners::Overhang& o = shown.overhang[i];
            add_sprite(o.x, o.y, o.tile, o.attr, o.art, o.owner);
        }
    }
    return true;
}

// The part of the sprite at screen x (OAM bytes Y, tile, attribute) that
// lies in the margins, fetched as the PPU does (8x8 or 8x16).
void WideMargins::add_sprite(int x, uint8_t oam_y, uint8_t tile, uint8_t attr, const SpriteArt* art, uint8_t owner) {
    const int height = (m_->ppu.ctrl() & 0x20) ? 16 : 8;
    for (int row = 0; row < height; row++) {
        int y = oam_y + 1 + row;
        if (y >= Ppu::kHeight) break;
        int r = (attr & 0x80) ? height - 1 - row : row;
        uint16_t addr = height == 16
                            ? uint16_t(((tile & 1) ? 0x1000 : 0) + (tile & 0xFE) * 16 + (r >= 8 ? 16 : 0) + (r & 7))
                            : uint16_t(((m_->ppu.ctrl() & 0x08) ? 0x1000 : 0) + tile * 16 + r);
        uint8_t lo = art ? m_->mapper.chr_read_sprite(addr, art->banks) : m_->mapper.chr_read(addr, Mmc5::Fetch::Sprite);
        uint8_t hi = art ? m_->mapper.chr_read_sprite(uint16_t(addr + 8), art->banks)
                         : m_->mapper.chr_read(uint16_t(addr + 8), Mmc5::Fetch::Sprite);
        for (int b = 0; b < 8; b++) {
            int col = column(x + b);
            if (col < 0) continue;
            int bit = (attr & 0x40) ? b : 7 - b;
            unsigned c = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
            uint8_t& px = sprites_[size_t(y) * kColumns + size_t(col)];
            if (!c || px) continue;   // the first opaque sprite wins
            px = uint8_t(0x10 | (attr & 3) << 2 | c | ((attr & 0x20) ? kBehind : 0));
            sprite_arts_[size_t(y) * kColumns + size_t(col)] = art;
            sprite_owners_[size_t(y) * kColumns + size_t(col)] = owner;
        }
    }
}

bool WideMargins::pixel(int x, int y, uint8_t& colour) const {
    uint8_t bg = 0;
    bool opaque = false;
    bool have_bg = background(x, y, bg, opaque);
    int col = column(x);
    uint8_t s = col < 0 ? 0 : sprites_[size_t(y) * kColumns + size_t(col)];
    if (s && (!(s & kBehind) || !opaque)) {
        const SpriteArt* art = sprite_arts_[size_t(y) * kColumns + size_t(col)];
        colour = art ? art->palette[s & 0x0F] : m_->ppu.palette[s & 0x1F];
        return true;
    }
    colour = bg;
    return have_bg;
}

void WideMargins::layers(bool room, int margin, int pad, Layers& out) const {
    out.margin = margin;
    out.pad = pad;
    out.width = Ppu::kWidth + 2 * (margin + pad);
    const size_t n = size_t(out.width) * Ppu::kHeight;
    out.bg.assign(n, kBlack);
    out.sprite.assign(n, kNone);
    out.owner.assign(n, kNone);
    out.behind.assign(n, 0);
    if (!room) return;
    for (int y = 0; y < Ppu::kHeight; y++) {
        for (int i = 0; i < out.width; i++) {
            int x = i - margin - pad;
            size_t k = size_t(y) * size_t(out.width) + size_t(i);
            if (x < 0 || x >= Ppu::kWidth) {
                uint8_t c = 0;
                bool opaque = false;
                if (background(x, y, c, opaque)) out.bg[k] = uint8_t((c & 0x3F) | (opaque ? 0 : kTransparent));
            }
            int col = column(x);
            if (col < 0) continue;
            size_t at = size_t(y) * kColumns + size_t(col);
            uint8_t s = sprites_[at];
            if (!s) continue;
            const SpriteArt* art = sprite_arts_[at];
            out.sprite[k] = art ? art->palette[s & 0x0F] : m_->ppu.palette[s & 0x1F];
            out.owner[k] = sprite_owners_[at];
            out.behind[k] = (s & kBehind) ? 1 : 0;
        }
    }
}

// The level engine's layout (draw_column): the map is 6 rows of 8 metatiles
// a screen ($30 bytes, past the room's length byte), row 0 at tile row 4
// with only its lower half shown; a metatile is 4 x 4 tiles at tiles +
// id * 16, with one attribute byte (attributes + id).
bool WideMargins::background(int x, int y, uint8_t& colour, bool& opaque) const {
    const Ppu::Line& line = m_->ppu.lines[y];
    if (y < kPlayfieldTop || !line.rendering) return false;
    int world = camera_ + x;
    const Room* room = &room_;
    if (door_) {
        if (door_right_) {
            if (world < before_door_.end) room = &before_door_;
            else world -= before_door_.end;
        } else {
            if (world >= 0) room = &before_door_;
            else world += room_.end;
        }
    }
    if (world < 0 || world >= room->end) return false;
    int ny = line.scroll_y % 240;
    int tile_row = ny / 8;
    if (tile_row < 4 || tile_row > 27) return false;
    int row = (tile_row - 4) / 4, in_row = (tile_row - 4) % 4;
    int column = world / 32, in_column = (world / 8) % 4;
    uint8_t id = rom_byte(*room, uint16_t(room->map + 1 + (column / 8) * 0x30 + row * 8 + column % 8));
    uint8_t tile = rom_byte(*room, uint16_t(room->tiles + id * 16 + in_row * 4 + in_column));
    uint8_t attribute = rom_byte(*room, uint16_t(room->attributes + id));
    if (row == 0) attribute &= 0xF0;
    unsigned palette = (attribute >> (((in_row / 2) * 2 + in_column / 2) * 2)) & 3;
    uint16_t addr = uint16_t(pattern_table_ + tile * 16 + ny % 8);
    uint8_t lo = m_->mapper.chr_read(addr, Mmc5::Fetch::Background);
    uint8_t hi = m_->mapper.chr_read(uint16_t(addr + 8), Mmc5::Fetch::Background);
    int bit = 7 - world % 8;
    unsigned c = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
    opaque = c != 0;
    colour = m_->ppu.palette[c ? (palette << 2 | c) : 0];
    return true;
}

}  // namespace game
