#include "runtime/ppu.h"

#include <cstring>

#include "runtime/mmc5.h"

void Ppu::reset() {
    ctrl_ = mask_ = status_ = oam_addr_ = read_buffer_ = 0;
    v_ = t_ = 0;
    fine_x_ = 0;
    w_ = false;
    std::memset(oam, 0, sizeof(oam));
    std::memset(palette, 0, sizeof(palette));
    std::memset(frame, 0, sizeof(frame));
}

static unsigned palette_index(uint16_t addr) {
    addr &= 0x1F;
    if ((addr & 0x13) == 0x10) addr &= 0x0F;   // $3F10/14/18/1C mirror $3F00/04/08/0C
    return addr;
}

uint8_t Ppu::vram_read(uint16_t addr) {
    addr &= 0x3FFF;
    if (addr < 0x2000) return mapper_.chr_read(addr, Mmc5::Fetch::Cpu);
    if (addr < 0x3F00) return mapper_.nt_read(0x2000 | (addr & 0x0FFF));
    return palette[palette_index(addr)];
}

void Ppu::vram_write(uint16_t addr, uint8_t val) {
    addr &= 0x3FFF;
    if (addr < 0x2000) return;   // CHR-ROM
    if (addr < 0x3F00) mapper_.nt_write(0x2000 | (addr & 0x0FFF), val);
    else palette[palette_index(addr)] = val & 0x3F;
}

uint8_t Ppu::reg_read(uint16_t addr) {
    switch (addr & 7) {
    case 2: {
        uint8_t v = status_;
        status_ &= 0x7F;
        w_ = false;
        return v;
    }
    case 4: return oam[oam_addr_];
    case 7: {
        uint16_t a = v_ & 0x3FFF;
        uint8_t v;
        if (a >= 0x3F00) {
            v = vram_read(a);
            read_buffer_ = mapper_.nt_read(0x2000 | (a & 0x0FFF));
        } else {
            v = read_buffer_;
            read_buffer_ = vram_read(a);
        }
        v_ += (ctrl_ & 0x04) ? 32 : 1;
        return v;
    }
    default: return 0;
    }
}

void Ppu::reg_write(uint16_t addr, uint8_t val) {
    switch (addr & 7) {
    case 0:
        ctrl_ = val;
        t_ = (t_ & 0xF3FF) | ((val & 3) << 10);
        mapper_.snoop_ppu_ctrl(val);
        break;
    case 1: mask_ = val; break;
    case 3: oam_addr_ = val; break;
    case 4: oam[oam_addr_++] = val; break;
    case 5:
        if (!w_) {
            t_ = (t_ & 0xFFE0) | (val >> 3);
            fine_x_ = val & 7;
        } else {
            t_ = (t_ & 0x8C1F) | ((val & 0xF8) << 2) | ((val & 7) << 12);
        }
        w_ = !w_;
        break;
    case 6:
        if (!w_) {
            t_ = (t_ & 0x00FF) | ((val & 0x3F) << 8);
        } else {
            t_ = (t_ & 0xFF00) | val;
            v_ = t_;
        }
        w_ = !w_;
        break;
    case 7:
        vram_write(v_, val);
        v_ += (ctrl_ & 0x04) ? 32 : 1;
        break;
    }
}

void Ppu::oam_dma(const uint8_t page[256]) {
    for (int i = 0; i < 256; i++) oam[uint8_t(oam_addr_ + i)] = page[i];
}

void Ppu::copy_state_from(const Ppu& o) {
    std::memcpy(frame, o.frame, sizeof(frame));
    std::memcpy(oam, o.oam, sizeof(oam));
    std::memcpy(palette, o.palette, sizeof(palette));
    ctrl_ = o.ctrl_;
    mask_ = o.mask_;
    status_ = o.status_;
    oam_addr_ = o.oam_addr_;
    read_buffer_ = o.read_buffer_;
    v_ = o.v_;
    t_ = o.t_;
    fine_x_ = o.fine_x_;
    w_ = o.w_;
    capture = o.capture;
    if (o.capture) std::memcpy(lines, o.lines, sizeof(lines));
    std::memcpy(sprite_art, o.sprite_art, sizeof(sprite_art));
}

void Ppu::begin_frame() {
    status_ &= 0x1F;   // clear vblank, sprite 0 hit, overflow
    if (rendering()) v_ = t_;
}

void Ppu::increment_y() {
    if ((v_ & 0x7000) != 0x7000) {
        v_ += 0x1000;
        return;
    }
    v_ &= ~0x7000;
    unsigned y = (v_ & 0x03E0) >> 5;
    if (y == 29) {
        y = 0;
        v_ ^= 0x0800;
    } else if (y == 31) {
        y = 0;
    } else {
        y++;
    }
    v_ = (v_ & ~0x03E0) | (y << 5);
}

// The background of the current line, kMargin pixels wider on each side.
void Ppu::capture_background(Line& line) {
    std::memset(line.bg, kClear, sizeof(line.bg));
    if (!(mask_ & 0x08)) return;
    uint16_t v = v_;
    unsigned fine_y = (v >> 12) & 7;
    uint16_t table = (ctrl_ & 0x10) ? 0x1000 : 0;
    int first_tile = (-kMargin + int(fine_x_)) >> 3;   // floor
    int last_tile = (kWidth + kMargin - 1 + int(fine_x_)) >> 3;
    for (int k = first_tile; k <= last_tile; k++) {
        int coarse = int(v & 0x1F) + k;
        unsigned nt = ((v >> 10) & 1) ^ unsigned((coarse >> 5) & 1);   // floor division by 32
        uint16_t vt = uint16_t((v & ~0x041F) | (nt << 10) | (coarse & 0x1F));
        uint8_t index = mapper_.nt_read(0x2000 | (vt & 0x0FFF));
        uint8_t attr = mapper_.nt_read(0x23C0 | (vt & 0x0C00) | ((vt >> 4) & 0x38) | ((vt >> 2) & 7));
        unsigned pal = (attr >> (((vt >> 4) & 4) | (vt & 2))) & 3;
        uint16_t row = table + index * 16 + fine_y;
        uint8_t lo = mapper_.chr_read(row, Mmc5::Fetch::Background);
        uint8_t hi = mapper_.chr_read(row + 8, Mmc5::Fetch::Background);
        for (int b = 0; b < 8; b++) {
            int px = k * 8 + b - int(fine_x_);
            if (px < -kMargin || px >= kWidth + kMargin) continue;
            unsigned c = ((lo >> (7 - b)) & 1) | (((hi >> (7 - b)) & 1) << 1);
            if (!c) continue;
            uint8_t colour = palette[pal << 2 | c];
            line.bg[px + kMargin] = (mask_ & 0x01) ? (colour & 0x30) : colour;
        }
    }
}

void Ppu::render_line(int y) {
    uint8_t* out = frame + y * kWidth;
    Line* cap = capture ? &lines[y] : nullptr;
    if (!rendering()) {
        uint8_t backdrop = (v_ & 0x3F00) == 0x3F00 ? palette[palette_index(v_)] : palette[0];
        std::memset(out, backdrop, kWidth);
        if (cap) {
            cap->rendering = false;
            cap->backdrop = backdrop;
            cap->sprite_count = 0;
            cap->scroll_x = cap->scroll_y = 0;
            std::memset(cap->bg, kClear, sizeof(cap->bg));
        }
        return;
    }
    if (cap) {
        cap->rendering = true;
        cap->bg_left = (mask_ & 0x02) != 0;
        cap->spr_left = (mask_ & 0x04) != 0;
        cap->backdrop = (mask_ & 0x01) ? (palette[0] & 0x30) : palette[0];
        cap->scroll_x = uint16_t(((v_ >> 10) & 1) * 256 + (v_ & 0x1F) * 8 + fine_x_);
        cap->scroll_y = uint16_t(((v_ >> 11) & 1) * 240 + ((v_ >> 5) & 0x1F) * 8 + ((v_ >> 12) & 7));
        cap->sprite_count = 0;
        capture_background(*cap);
    }

    // Background: palette-relative colour (0 = transparent) per pixel.
    uint8_t bg[kWidth + 16] = {};
    if (mask_ & 0x08) {
        uint16_t v = v_;
        unsigned fine_y = (v >> 12) & 7;
        uint16_t table = (ctrl_ & 0x10) ? 0x1000 : 0;
        for (int tile = 0; tile < 33; tile++) {
            uint8_t index = mapper_.nt_read(0x2000 | (v & 0x0FFF));
            uint8_t attr = mapper_.nt_read(0x23C0 | (v & 0x0C00) | ((v >> 4) & 0x38) | ((v >> 2) & 7));
            unsigned pal = (attr >> (((v >> 4) & 4) | (v & 2))) & 3;
            uint16_t row = table + index * 16 + fine_y;
            uint8_t lo = mapper_.chr_read(row, Mmc5::Fetch::Background);
            uint8_t hi = mapper_.chr_read(row + 8, Mmc5::Fetch::Background);
            for (int b = 0; b < 8; b++) {
                int px = tile * 8 + b - fine_x_;
                if (px < 0 || px >= kWidth) continue;
                unsigned c = ((lo >> (7 - b)) & 1) | (((hi >> (7 - b)) & 1) << 1);
                bg[px] = c ? uint8_t(pal << 2 | c) : 0;
            }
            if ((v & 0x1F) == 31) v = (v & ~0x1F) ^ 0x0400;
            else v++;
        }
        if (!(mask_ & 0x02)) std::memset(bg, 0, 8);
    }

    // Sprites: first opaque pixel by OAM order wins.
    uint8_t spr[kWidth] = {};
    bool spr_behind[kWidth] = {};
    bool spr_zero[kWidth] = {};
    const SpriteArt* spr_art[kWidth] = {};
    if (mask_ & 0x10) {
        int height = (ctrl_ & 0x20) ? 16 : 8;
        int found = 0;
        for (int i = 0; i < 64; i++) {
            const uint8_t* s = oam + i * 4;
            int row = y - (s[0] + 1);
            if (row < 0 || row >= height) continue;
            if (++found > 8) {
                status_ |= 0x20;
                if (!unlimited_sprites) break;
            }
            uint8_t tile = s[1], attr = s[2];
            if (attr & 0x80) row = height - 1 - row;
            uint16_t addr;
            if (height == 16) {
                addr = ((tile & 1) ? 0x1000 : 0) + (tile & 0xFE) * 16 + (row >= 8 ? 16 : 0) + (row & 7);
            } else {
                addr = ((ctrl_ & 0x08) ? 0x1000 : 0) + tile * 16 + row;
            }
            const SpriteArt* art = sprite_art[i];
            uint8_t lo = art ? mapper_.chr_read_sprite(addr, art->banks) : mapper_.chr_read(addr, Mmc5::Fetch::Sprite);
            uint8_t hi = art ? mapper_.chr_read_sprite(uint16_t(addr + 8), art->banks)
                             : mapper_.chr_read(addr + 8, Mmc5::Fetch::Sprite);
            if (cap) {
                SpriteRow& r = cap->sprites[cap->sprite_count++];
                r.oam_index = uint8_t(i);
                r.x = s[3];
                r.behind = (attr & 0x20) != 0;
                for (int b = 0; b < 8; b++) {
                    int bit = (attr & 0x40) ? b : 7 - b;
                    unsigned c = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
                    uint8_t colour = art ? art->palette[(attr & 3) << 2 | c]
                                         : palette[palette_index(uint16_t(0x10 | (attr & 3) << 2 | c))];
                    r.px[b] = !c ? kClear : (mask_ & 0x01) ? uint8_t(colour & 0x30) : colour;
                }
            }
            for (int b = 0; b < 8; b++) {
                int px = s[3] + b;
                if (px >= kWidth) break;
                int bit = (attr & 0x40) ? b : 7 - b;
                unsigned c = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);
                if (!c || spr[px]) continue;
                if (px < 8 && !(mask_ & 0x04)) continue;
                spr[px] = uint8_t(0x10 | (attr & 3) << 2 | c);
                spr_behind[px] = (attr & 0x20) != 0;
                spr_zero[px] = i == 0;
                spr_art[px] = art;
            }
        }
    }

    for (int x = 0; x < kWidth; x++) {
        if (spr_zero[x] && bg[x] && x != 255) status_ |= 0x40;
        unsigned c;
        if (spr[x] && (!spr_behind[x] || !bg[x])) c = spr_art[x] ? spr_art[x]->palette[spr[x] & 0x0F] : palette[palette_index(spr[x])];
        else if (bg[x]) c = palette[bg[x]];
        else c = palette[0];
        out[x] = (mask_ & 0x01) ? (c & 0x30) : c;
    }

    increment_y();
    v_ = (v_ & ~0x041F) | (t_ & 0x041F);
}
