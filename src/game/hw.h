#pragma once
// NES and MMC5 register addresses used by the game code.
#include <cstdint>

namespace hw {

constexpr uint16_t kPpuCtrl = 0x2000;
constexpr uint16_t kPpuMask = 0x2001;
constexpr uint16_t kPpuStatus = 0x2002;
constexpr uint16_t kOamAddr = 0x2003;
constexpr uint16_t kPpuScroll = 0x2005;
constexpr uint16_t kPpuAddr = 0x2006;
constexpr uint16_t kPpuData = 0x2007;
constexpr uint16_t kOamDma = 0x4014;
constexpr uint16_t kApuStatus = 0x4015;
constexpr uint16_t kJoy1 = 0x4016;   // writes strobe both pads
constexpr uint16_t kJoy2 = 0x4017;   // writes: APU frame counter

constexpr uint16_t kMmc5NametableMapping = 0x5105;
constexpr uint16_t kMmc5Prg8000 = 0x5115;   // 16KB at $8000-$BFFF
constexpr uint16_t kMmc5PrgC000 = 0x5116;   // 8KB at $C000-$DFFF
constexpr uint16_t kMmc5ChrSprite0 = 0x5120;   // $5120-$5127: sprite CHR banks
constexpr uint16_t kMmc5ChrBg0 = 0x5128;       // $5128-$512B: background CHR banks
constexpr uint16_t kMmc5IrqScanline = 0x5203;
constexpr uint16_t kMmc5IrqStatus = 0x5204;

}  // namespace hw
