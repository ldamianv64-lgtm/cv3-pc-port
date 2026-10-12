#include "platform/inbetween.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "runtime/palette.h"

namespace {

constexpr int kW = Ppu::kWidth, kH = Ppu::kHeight, kM = Ppu::kMargin;
constexpr int kMaxScroll = 16;   // larger background changes (a new room) are not interpolated
constexpr int kMaxMove = 24;     // nor larger object moves (respawns, teleports)
constexpr uint8_t kTransparent = game::WideMargins::kTransparent;
constexpr uint8_t kMarginSlot = 64;   // margin sprites: behind every OAM sprite

// a - b on a ring of size n, in [-n/2, n/2).
int ring_diff(int a, int b, int n) {
    int d = ((a - b) % n + n) % n;
    return d >= n / 2 ? d - n : d;
}

int floor_div(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

}  // namespace

void InBetween::push(const Ppu& ppu, const OamOwners& shown, const game::WideMargins::Layers* wide) {
    cur_ ^= 1;
    Frame& f = frames_[cur_];
    std::memcpy(f.lines, ppu.lines, sizeof(f.lines));
    f.owners = shown;
    for (bool& d : f.drawn) d = false;
    for (uint8_t o : shown.owner)
        if (o < OamOwners::kObjects) f.drawn[o] = true;
    if (wide) {
        f.wide = *wide;
        for (uint8_t o : f.wide.owner)
            if (o < OamOwners::kObjects) f.drawn[o] = true;
    } else {
        f.wide.margin = 0;
    }
    f.valid = true;
}

void InBetween::draw(double t, int scale, int margin, uint32_t* out) {
    const Frame& cur = frames_[cur_];
    const Frame& prev = frames_[cur_ ^ 1];
    const int S = scale, M = margin, W = (kW + 2 * M) * S, H = kH * S;
    const bool wide = M > 0 && cur.wide.margin == M && cur.wide.pad == kPad;
    const double back = (prev.valid && t < 1) ? 1 - t : 0;   // how far back towards the previous frame

    // Background: shift per line, in output pixels.
    int shift_x[kH], shift_y[kH];
    for (int y = 0; y < kH; y++) {
        const Ppu::Line& c = cur.lines[y];
        const Ppu::Line& p = prev.lines[y];
        shift_x[y] = shift_y[y] = 0;
        if (back == 0 || !c.rendering || !p.rendering) continue;
        int dx = ring_diff(c.scroll_x, p.scroll_x, 512);
        int dy = ring_diff(c.scroll_y, p.scroll_y, 480);
        if (std::abs(dx) > kMaxScroll || std::abs(dy) > kMaxScroll) continue;
        shift_x[y] = int(std::lround(back * dx * S));
        shift_y[y] = int(std::lround(back * dy * S));
    }
    // Runs of lines that move together.
    int run_first[kH], run_last[kH];
    for (int y = 0; y < kH;) {
        int e = y;
        while (e + 1 < kH && shift_x[e + 1] == shift_x[y] && shift_y[e + 1] == shift_y[y]) e++;
        for (int i = y; i <= e; i++) {
            run_first[i] = y;
            run_last[i] = e;
        }
        y = e + 1;
    }

    // Each object's sprites move back by its change of position.
    int move_x[OamOwners::kObjects], move_y[OamOwners::kObjects];
    for (int o = 0; o < OamOwners::kObjects; o++) {
        move_x[o] = move_y[o] = 0;
        if (back == 0 || !prev.drawn[o] || prev.owners.obj_type[o] != cur.owners.obj_type[o]) continue;
        int dx = int(int8_t(uint8_t(cur.owners.obj_x[o] - prev.owners.obj_x[o])));
        int dy = int(int8_t(uint8_t(cur.owners.obj_y[o] - prev.owners.obj_y[o])));
        if (std::abs(dx) > kMaxMove || std::abs(dy) > kMaxMove) continue;
        move_x[o] = -int(std::lround(back * dx * S));
        move_y[o] = -int(std::lround(back * dy * S));
    }

    // Sprites, drawn into a layer at output resolution: lower OAM slots win
    // (with their behind-background flag, as on the PPU).
    size_t n = size_t(W) * H;
    spr_slot_.assign(n, kEmpty);
    spr_colour_.resize(n);
    spr_behind_.assign(n, false);
    const int left = M * S, left_end = (M + 8) * S;   // the PPU's left 8 pixels, in output pixels
    // One sprite pixel at screen (x, y), moved by (sx, sy).
    auto plot = [&](int x, int y, int sx, int sy, uint8_t colour, uint8_t slot, bool behind, bool spr_left) {
        int x0 = (x + M) * S + sx;
        for (int oy = y * S + sy; oy < (y + 1) * S + sy; oy++) {
            if (oy < 0 || oy >= H) continue;
            size_t row = size_t(oy) * W;
            for (int ox = x0; ox < x0 + S; ox++) {
                if (ox < 0 || ox >= W) continue;
                if (ox >= left && ox < left_end && !spr_left) continue;
                size_t k = row + size_t(ox);
                if (spr_slot_[k] != kEmpty && spr_slot_[k] < slot) continue;
                spr_slot_[k] = slot;
                spr_colour_[k] = colour;
                spr_behind_[k] = behind;
            }
        }
    };
    for (int y = 0; y < kH; y++) {
        const Ppu::Line& line = cur.lines[y];
        for (int i = 0; i < line.sprite_count; i++) {
            const Ppu::SpriteRow& r = line.sprites[i];
            uint8_t o = cur.owners.owner[r.oam_index];
            int sx = o < OamOwners::kObjects ? move_x[o] : 0, sy = o < OamOwners::kObjects ? move_y[o] : 0;
            for (int b = 0; b < 8; b++) {
                if (r.px[b] == Ppu::kClear) continue;
                if (wide && r.x + b >= kW) continue;   // (the margins' layers have it)
                plot(r.x + b, y, sx, sy, r.px[b], r.oam_index, r.behind, line.spr_left);
            }
        }
    }
    const int RW = kW + 2 * (M + kPad);   // background row width
    if (wide) {
        const game::WideMargins::Layers& L = cur.wide;
        for (int y = 0; y < kH; y++) {
            for (int i = 0; i < RW; i++) {
                size_t k = size_t(y) * size_t(RW) + size_t(i);
                uint8_t c = L.sprite[k];
                if (c == game::WideMargins::kNone) continue;
                uint8_t o = L.owner[k];
                int sx = o < OamOwners::kObjects ? move_x[o] : 0, sy = o < OamOwners::kObjects ? move_y[o] : 0;
                plot(i - M - kPad, y, sx, sy, c, kMarginSlot, L.behind[k] != 0, true);
            }
        }
    }

    // Each line's background, the PPU's in the middle.
    rows_.resize(size_t(RW) * kH);
    for (int y = 0; y < kH; y++) {
        const Ppu::Line& line = cur.lines[y];
        uint8_t* row = &rows_[size_t(y) * RW];
        const uint8_t backdrop = uint8_t((line.backdrop & 0x3F) | kTransparent);
        for (int i = 0; i < RW; i++) {
            int x = i - M - kPad;
            uint8_t c;
            if ((x >= 0 && x < kW) || (!wide && x >= -kM && x < kW + kM)) {
                c = line.bg[x + kM];
                c = c == Ppu::kClear ? backdrop : uint8_t(c & 0x3F);
            } else if (wide) {
                c = cur.wide.bg[size_t(y) * RW + size_t(i)];
            } else if (M == 0) {   // (as far as the PPU's own margin goes)
                c = line.bg[x < 0 ? 0 : kW + 2 * kM - 1];
                c = c == Ppu::kClear ? backdrop : uint8_t(c & 0x3F);
            } else {
                c = game::WideMargins::kBlack;
            }
            row[i] = c;
        }
    }

    // Compose row by row.
    for (int oy = 0; oy < H; oy++) {
        int y = oy / S;
        int src = floor_div(oy - shift_y[y], S);
        if (src < run_first[y]) src = run_first[y];
        if (src > run_last[y]) src = run_last[y];
        const Ppu::Line& line = cur.lines[src];
        const uint8_t* bg = &rows_[size_t(src) * RW];
        const uint8_t backdrop = uint8_t((line.backdrop & 0x3F) | kTransparent);
        int sx = shift_x[y];
        uint32_t* o = out + size_t(oy) * W;
        const size_t row = size_t(oy) * W;
        for (int ox = 0; ox < W; ox++) {
            int p = floor_div(ox - sx, S) + kPad;
            if (p < 0) p = 0;
            if (p > RW - 1) p = RW - 1;
            uint8_t b = (ox >= left && ox < left_end && !line.bg_left) ? backdrop : bg[p];
            size_t k = row + size_t(ox);
            uint8_t c;
            if (spr_slot_[k] != kEmpty && (!spr_behind_[k] || (b & kTransparent))) c = spr_colour_[k];
            else c = b;
            o[ox] = kNesPalette[c & 0x3F];
        }
    }
}
