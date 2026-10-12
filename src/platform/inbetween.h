#pragma once
// In-between frames ("--smooth"): pictures between two game frames, so a
// 120 or 165 Hz display gets a new image at every refresh although the game
// makes 60 frames per second.
//
// The PPU captures each frame as layers (Ppu::Line: every scanline's
// background with some margin, its scroll position, and the sprite rows it
// drew), and the sprite engine records which object drew each sprite
// (OamOwners). An in-between picture at time t shows the latest frame moved
// back towards the previous one by (1 - t):
//   - each background line by its scroll change, so the status bar stays put
//     while the playfield scrolls (each run of lines with the same change
//     moves together; rows are pulled from inside the run, so no gaps open);
//   - each sprite by its object's change of screen position.
// Changes larger than a screen tile or two (a new room, a respawned object)
// are not interpolated. It draws at `scale` times the NES resolution so
// moves can be fractions of a pixel. At t = 1 the picture is exactly the
// PPU's own frame (--smooth-check verifies that).
//
// Widescreen: the margins' layers come from game::WideMargins (the room's
// background past the screen's sides, and the sprites hidden off it), and
// move the same way.
#include <cstdint>
#include <vector>

#include "game/widescreen.h"
#include "runtime/machine.h"
#include "runtime/ppu.h"

class InBetween {
public:
    // After each game frame (the PPU had `capture` set while it rendered),
    // with the margins' layers when the picture is wider.
    void push(const Ppu& ppu, const OamOwners& shown, const game::WideMargins::Layers* wide = nullptr);
    // The picture at t in [0, 1] (0 = previous frame, 1 = latest), as RGB,
    // (256 + 2*margin)*scale x 240*scale (margins black without layers for them).
    void draw(double t, int scale, int margin, uint32_t* out);
    bool has_frame() const { return frames_[cur_].valid; }
    // How far past the margins the layers go (moves pull pixels from there).
    static constexpr int kPad = 16;

private:
    struct Frame {
        Ppu::Line lines[Ppu::kHeight];
        OamOwners owners;
        game::WideMargins::Layers wide;    // (margin 0: none)
        bool drawn[OamOwners::kObjects];   // objects with a sprite on screen or in the margins
        bool valid = false;
    };
    Frame frames_[2];
    int cur_ = 0;   // frames_[cur_] is the latest, the other the previous

    // Sprite layer at output resolution: colour and OAM slot (kEmpty if none).
    static constexpr uint8_t kEmpty = 0xFF;
    std::vector<uint8_t> spr_colour_, spr_slot_;
    std::vector<bool> spr_behind_;
    // Each line's background, screen x from -margin - kPad: colour, with
    // WideMargins::kTransparent where it is the backdrop.
    std::vector<uint8_t> rows_;
};
