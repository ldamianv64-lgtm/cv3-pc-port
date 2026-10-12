// PPU update buffer, rewritten from bank_FF.asm ($ED12-$EF47).
//
// During the frame, game code queues VRAM updates in ram_ppu_buffer ($0300)
// as a list of records; the NMI writes them to the PPU while rendering is
// off. Each record starts with a mode byte (0 ends the list):
//
//   1, 2   address (lo, hi), then bytes until $FF. $FF followed by a byte
//          >= $0B is a literal $FF; followed by a mode byte it ends the record.
//   3      address, count, tile: the tile written `count` times.
//   4      four 2x2 metatiles (address + 4 tiles each), then one attribute
//          byte (address + value). Modes 8 and 9 behave like 4.
//   5      like 4 with two metatiles.
//   6      address + 32 bytes (one nametable row or column).
//   7      like 6, followed by address + 8 more bytes.
//   $0A    address, count, then `count` bytes.
//
// tbl_ED1D_for_2000 gives the PPU address increment for each mode: modes 2,
// 3, 8 and 9 write columns (+32), the others rows (+1).
#include "game/hw.h"
#include "game/kernel.h"
#include "game/rewrite.h"
#include "names/val.h"

namespace game {

void write_byte_to_buffer(Machine& m, uint8_t value) {
    uint8_t index = m.ram[ram_index_ppu_buffer];
    m.ram[ram_ppu_buffer + index] = value;
    m.ram[ram_index_ppu_buffer] = ++index;
    m.cpu.x = index;
    spend(m, 15);
}

void write_byte_to_buffer_at(Machine& m, uint8_t x, uint8_t value) {
    m.ram[ram_index_ppu_buffer] = x;
    write_byte_to_buffer(m, value);
}

uint8_t close_buffer(Machine& m) {
    write_byte_to_buffer(m, 0xFF);
    return m.cpu.x;
}

// --- Opening and closing records ($E8AF-$E918) ------------------------------------------------

// loc_E8CE: the record's address (ram_ppu_address), after its mode byte.
static uint8_t put_address(Machine& m, uint8_t x) {
    m.ram[ram_ppu_buffer + x++] = m.ram[ram_ppu_address_lo];
    m.cpu.a = m.ram[ram_ppu_address_hi];
    m.ram[ram_ppu_buffer + x++] = m.cpu.a;
    m.ram[ram_index_ppu_buffer] = x;
    m.cpu.x = x;
    spend(m, 30);
    return x;
}

uint8_t open_record(Machine& m, uint8_t mode) {
    uint8_t x = m.ram[ram_index_ppu_buffer];
    m.ram[ram_ppu_buffer + x++] = mode;
    return put_address(m, x);
}

uint8_t record_address(Machine& m) { return put_address(m, m.ram[ram_index_ppu_buffer]); }

uint8_t close_record(Machine& m, uint8_t x) {
    m.ram[ram_index_ppu_buffer] = x;
    return close_buffer(m);
}

void print_number(Machine& m, uint8_t n) {
    m.ram[ram_0008_t05A_number] = n;
    uint8_t x = open_record(m, con_buf_mode_01);
    m.ram[ram_ppu_buffer + x++] = m.read(lbl::tbl_E91B_number_tiles + (n >> 4));
    m.cpu.y = n & 0x0F;
    m.ram[ram_ppu_buffer + x++] = m.read(lbl::tbl_E91B_number_tiles + m.cpu.y);
    close_record(m, x);
}

void set_2000(Machine& m) {
    m.cpu.a = rc::nz(m.cpu, m.ram[ram_for_2000]);
    m.write(hw::kPpuCtrl, m.cpu.a);
    spend(m, 13);
}

namespace {

// Reads the buffer through a cursor, as the original does with Y. The index
// wraps at 256 bytes like the 6502 register.
struct BufferReader {
    Machine& m;
    uint8_t pos = 0;
    uint8_t next() { return m.ram[ram_ppu_buffer + pos++]; }
    uint8_t peek() const { return m.ram[ram_ppu_buffer + pos]; }
    // Addresses are stored low byte first.
    void set_address() {
        uint8_t lo = next(), hi = next();
        m.read(hw::kPpuStatus);
        m.write(hw::kPpuAddr, hi);
        m.write(hw::kPpuAddr, lo);
        spend(m, 26);
    }
    void copy(int count) {
        for (int i = 0; i < count; i++) m.write(hw::kPpuData, next());
        spend(m, 14 * count);
    }
};

}  // namespace

void write_buffer_to_ppu(Machine& m) {
    BufferReader buf{m};
    for (;;) {
        uint8_t mode = buf.next();
        if (mode == 0) break;
        uint8_t increment = m.read(lbl::tbl_ED1D_for_2000 + mode - 1);
        m.write(hw::kPpuCtrl, (m.ram[ram_for_2000] & 0x18) | increment);
        spend(m, 25);

        if (mode < 4 || mode == 0x0A) {
            buf.set_address();
            if (mode == 0x0A) {
                uint8_t count = buf.next();
                buf.copy(count ? count : 256);
            } else if (mode == 3) {
                uint8_t count = buf.next();
                uint8_t tile = buf.next();
                int n = count ? count : 256;   // the 6502 loop counts down from 0
                for (int i = 0; i < n; i++) m.write(hw::kPpuData, tile);
                spend(m, 9 * n);
            } else {   // modes 1 and 2: bytes until $FF + mode byte
                for (;;) {
                    uint8_t v = buf.next();
                    if (v != 0xFF) {
                        m.write(hw::kPpuData, v);
                        spend(m, 18);
                        continue;
                    }
                    if (buf.peek() < 0x0B) break;
                    m.write(hw::kPpuData, 0xFF);
                }
            }
        } else if (mode == 6 || mode == 7) {
            buf.set_address();
            buf.copy(32);
            if (mode == 7) {
                buf.set_address();
                buf.copy(8);
            }
        } else {   // 4, 5 (and 8, 9): metatiles, then their attribute byte
            int metatiles = mode == 5 ? 2 : 4;
            for (int i = 0; i < metatiles; i++) {
                buf.set_address();
                buf.copy(4);
            }
            buf.set_address();
            buf.copy(1);
        }
    }
    // bra_ED5F_no_more_data: empty the buffer for the next frame.
    m.ram[ram_ppu_buffer] = 0;
    m.ram[ram_index_ppu_buffer] = 0;
    set_2000(m);
}

}  // namespace game
