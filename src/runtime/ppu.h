#pragma once
#include <cstdint>

class Mmc5;

// (enhancement) A sprite's own art: the sprite CHR banks ($5120-$5127) and
// sprite palette to draw it with instead of the frame's (the enemy
// randomizer's enemies away from home, game/randomizer.h).
struct SpriteArt {
    uint16_t banks[8];
    uint8_t palette[16];
};

// 2C02 PPU, rendered one whole scanline at a time. Register writes take
// effect at scanline granularity, which is enough for the game's
// IRQ-driven splits (they write between lines).
class Ppu {
public:
    static constexpr int kWidth = 256, kHeight = 240;

    explicit Ppu(Mmc5& mapper) : mapper_(mapper) { reset(); }
    void reset();
    // Copies the whole state (not the mapper link) from `o`.
    void copy_state_from(const Ppu& o);

    uint8_t reg_read(uint16_t addr);   // $2000-$2007 (mirrored)
    void reg_write(uint16_t addr, uint8_t val);
    void oam_dma(const uint8_t page[256]);

    bool rendering() const { return (mask_ & 0x18) != 0; }
    bool nmi_enabled() const { return (ctrl_ & 0x80) != 0; }

    void begin_vblank() { status_ |= 0x80; }
    void begin_frame();          // pre-render line
    void render_line(int y);

    // Output as 6-bit NES colour indices; see palette.h for RGB.
    uint8_t frame[kWidth * kHeight];

    uint8_t oam[256];
    uint8_t palette[32];
    uint8_t ctrl() const { return ctrl_; }
    uint8_t mask() const { return mask_; }

    // The last frame as layers, for drawing in-between frames
    // (platform/inbetween.h). Filled while `capture` is set; costs nothing
    // otherwise. Colours are NES colour indices (greyscale applied).
    static constexpr int kMargin = 16;          // background pixels beyond each edge
    static constexpr uint8_t kClear = 0xFF;     // transparent pixel
    struct SpriteRow {
        uint8_t oam_index;   // 0-63; lower is in front
        uint8_t x;
        bool behind;         // behind opaque background
        uint8_t px[8];
    };
    struct Line {
        bool rendering;
        bool bg_left, spr_left;          // leftmost 8 pixels shown
        uint8_t backdrop;
        uint16_t scroll_x, scroll_y;     // nametable position (512 x 480) of the line's pixel 0
        uint8_t bg[kWidth + 2 * kMargin];
        uint8_t sprite_count;            // the sprites the PPU drew here (8 at most, unless unlimited_sprites)
        SpriteRow sprites[64];
    };
    bool capture = false;
    // Per OAM sprite: its own art, or null (set with the OAM DMA).
    const SpriteArt* sprite_art[64] = {};
    // Enhancement (off on the NES): every sprite on a line is drawn, not
    // just the first 8 (the overflow flag is still set).
    bool unlimited_sprites = false;
    Line lines[kHeight];

private:
    Mmc5& mapper_;
    uint8_t ctrl_, mask_, status_, oam_addr_, read_buffer_;
    uint16_t v_, t_;
    uint8_t fine_x_;
    bool w_;

    uint8_t vram_read(uint16_t addr);
    void vram_write(uint16_t addr, uint8_t val);
    void increment_y();
    void capture_background(Line& line);
};
