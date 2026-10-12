#pragma once
#include <cstdint>

// Standard controllers on $4016/$4017.
// Button bits as the game sees them after 8 reads: A is read first.
enum Button : uint8_t {
    kButtonA = 0x01, kButtonB = 0x02, kButtonSelect = 0x04, kButtonStart = 0x08,
    kButtonUp = 0x10, kButtonDown = 0x20, kButtonLeft = 0x40, kButtonRight = 0x80,
};

class Input {
public:
    uint8_t buttons[2] = {};

    void write_strobe(uint8_t val) {
        strobe_ = (val & 1) != 0;
        if (strobe_) latch();
    }
    uint8_t read(int port) {
        if (strobe_) latch();
        uint8_t bit = shift_[port] & 1;
        shift_[port] = uint8_t(shift_[port] >> 1) | 0x80;   // official pads return 1 after 8 reads
        return bit;
    }

private:
    bool strobe_ = false;
    uint8_t shift_[2] = {};
    void latch() { shift_[0] = buttons[0]; shift_[1] = buttons[1]; }
};
