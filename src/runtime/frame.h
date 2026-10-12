#pragma once
#include <cstdint>
#include <functional>
#include <vector>

class Machine;
class CodeRunner;

#include "runtime/apu.h"

// NTSC: 341 * 262 / 3 = 29780.67 CPU cycles per frame (see run_frame).
constexpr int kCyclesPerFrame = 29781;
constexpr int kAudioRate = Apu::kSampleRate;

struct FrameStats {
    int64_t nmi_cycles = 0;   // cycles spent in the NMI handler (game logic)
    int irqs = 0;             // scanline IRQs taken while rendering
    bool would_lag = false;   // the original would have overrun into the next frame
};

struct FrameOptions {
    // Replay a hardware lag frame: the NMI fires while game logic is still
    // "running" (ram_001B_nmi_flag set), so it takes the game's short path
    // (scroll, IRQ setup, CHR banks, sound) and skips the logic.
    bool lag = false;
    // For lag frames: ram_se_prg_bsw_flag as the interrupted logic had it
    // (-1: leave as is). The lag path skips the sound engine while it is set.
    int lag_sound_busy = -1;
    // Replay a hardware frame in which the game had NMI turned off: render
    // and idle only.
    bool skip_nmi = false;
    // Called at vblank, after the main loop's spin and before the NMI.
    std::function<void(Machine&)> before_nmi;
    // Called right after the NMI handler returns, before rendering.
    std::function<void(Machine&)> after_nmi;
};

// Runs one frame under the frame model shared by every build of the port:
//   1. spin the main loop until the next vblank on the frame grid;
//   2. vblank: run the NMI handler to completion (all game logic);
//   3. render 240 scanlines, taking MMC5 scanline IRQs between lines;
//   4. append the audio up to the next vblank to `audio`.
FrameStats run_frame(Machine& m, CodeRunner& runner, std::vector<int16_t>& audio,
                     const FrameOptions& options = {});
