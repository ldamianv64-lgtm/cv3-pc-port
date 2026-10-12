#pragma once
// Widescreen: the picture continued past the screen's edges.
//
// The game only draws (and keeps in its nametables) a little more than the
// screen, so the platform asks this for the margins:
// - the background of the current room at any screen x (negative left of
//   the screen, 256 and up right of it), decoded from the room's map in the
//   ROM the way the level engine draws it, with the frame's CHR banks and
//   palette. Going through a door the screen shows the end of one room and
//   the start of the next, so the room before the door is remembered;
// - the sprites hanging past the screen's edges: the pieces the sprite
//   engine hid (OamOwners::overhang) and the parts of sprites the PPU cut
//   off at x = 256.
// It only reads the machine; the game itself runs as on the NES.
#include <cstdint>
#include <vector>

#include "runtime/machine.h"
#include "runtime/rom.h"

namespace game {

class WideMargins {
public:
    static constexpr int kMaxMargin = 86;

    // After every frame: remembers the room on screen before a door loads
    // the next one.
    void track(const Machine& m, const Rom& rom);
    // For the frame just drawn. False when there is nothing to continue:
    // outside gameplay, or a vertically scrolling room.
    bool begin(const Machine& m, const Rom& rom);
    // The NES colour index at screen (x, y) in a margin; false where there
    // is nothing (the status bar, outside the room, rendering off).
    bool pixel(int x, int y, uint8_t& colour) const;

    // For in-between pictures (platform/inbetween.h), after begin() (or
    // with `room` false: black): for screen x from -margin - pad to 256 +
    // margin + pad, outside the PPU's 256: the background's colour (with
    // kTransparent where sprites behind it show; kBlack where there is
    // none), and the margin sprite pixels (colour, behind, the object slot
    // that drew it or kNone; colour kNone where there are none).
    static constexpr uint8_t kTransparent = 0x40, kBlack = 0x0F | kTransparent, kNone = 0xFF;
    struct Layers {
        int margin = 0, pad = 0, width = 0;   // width: 256 + 2 * (margin + pad)
        std::vector<uint8_t> bg, sprite, owner, behind;
    };
    void layers(bool room, int margin, int pad, Layers& out) const;

private:
    struct Room {
        bool valid = false;           // a horizontal room in gameplay
        uint8_t bank = 0;             // the room data's PRG bank ($5115 value)
        int end = 0;                  // world x where the room ends
        uint16_t map = 0, tiles = 0, attributes = 0;
    };
    static Room read_room(const Machine& m, const Rom& rom);
    static bool in_door(const Machine& m);
    uint8_t rom_byte(const Room& room, uint16_t addr) const;
    bool background(int x, int y, uint8_t& colour, bool& opaque) const;
    void add_sprite(int x, uint8_t oam_y, uint8_t tile, uint8_t attr, const SpriteArt* art, uint8_t owner);
    static int column(int x);   // index in sprites_ of margin x, or -1

    const Machine* m_ = nullptr;
    const Rom* rom_ = nullptr;
    Room room_;                   // the current room
    Room before_door_;            // the last room seen outside a door
    bool door_ = false;           // going through a door (before_door_ is on screen too)
    bool door_right_ = true;      // the next room is to the right
    int camera_ = 0;              // world x of the screen's left edge
    uint16_t pattern_table_ = 0;
    // The margins' sprite pixels, 2 * kMaxMargin columns a line: the
    // palette entry ($11-$1F), 0 for none; bit 7: behind the background.
    std::vector<uint8_t> sprites_;
    std::vector<const SpriteArt*> sprite_arts_;   // their own art (the enemy randomizer's), or null
    std::vector<uint8_t> sprite_owners_;          // the object that drew each (or kNone)
};

}  // namespace game
