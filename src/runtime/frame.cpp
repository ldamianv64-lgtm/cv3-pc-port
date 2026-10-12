#include "runtime/frame.h"

#include <algorithm>
#include <cstring>

#include "runtime/game.h"
#include "runtime/machine.h"

FrameStats run_frame(Machine& m, CodeRunner& runner, std::vector<int16_t>& audio,
                     const FrameOptions& options) {
    FrameStats stats;

    // The main loop spins until vblank. Vblanks sit on a fixed grid, so a
    // frame whose logic overran does not delay the ones after it.
    if (m.next_vblank == 0) m.next_vblank = (m.cpu.cycles / kCyclesPerFrame + 1) * kCyclesPerFrame;
    if (m.cpu.cycles < m.next_vblank) runner.idle(m, int64_t(m.next_vblank - m.cpu.cycles));
    const uint64_t start = m.cpu.cycles;
    // NTSC frames are 29780.67 CPU cycles: 29781, 29781, 29780, ...
    m.next_vblank += (m.frame_count % 3 == 2) ? kCyclesPerFrame - 1 : kCyclesPerFrame;
    m.frame_count++;

    if (m.probe) m.probe->new_frame(m.frame_count);
    if (options.before_nmi) options.before_nmi(m);
    m.ppu.begin_vblank();
    m.mapper.set_in_frame(true);   // see Mmc5::set_in_frame
    if (m.ppu.nmi_enabled() && !options.skip_nmi) {
        const uint8_t sound_busy = m.ram[kRamSoundBusy];
        if (options.lag) {
            m.ram[kRamNmiFlag] = 1;
            if (options.lag_sound_busy >= 0) m.ram[kRamSoundBusy] = uint8_t(options.lag_sound_busy);
        }
        runner.interrupt(m, kNmiVector);
        if (options.lag) {
            // The interrupted logic would restore both when it finishes.
            m.ram[kRamNmiFlag] = 0;
            m.ram[kRamSoundBusy] = sound_busy;
        }
    }
    if (options.after_nmi) options.after_nmi(m);
    stats.nmi_cycles = int64_t(m.cpu.cycles - start);

    m.ppu.begin_frame();
    for (int y = 0; y < 240; y++) {
        if (m.ppu.rendering() && m.mapper.scanline(y) && !m.cpu.i) {
            uint8_t before[sizeof(m.ram)];
            std::memcpy(before, m.ram, sizeof(before));
            runner.interrupt(m, kIrqVector);
            for (unsigned a = 0; a < sizeof(before); a++)
                if (before[a] != m.ram[a]) m.irq_written.set(a);
            stats.irqs++;
        }
        m.ppu.render_line(y);
    }
    m.mapper.end_frame();

    // On hardware the IRQs interleave with the logic; together they must fit
    // before the next vblank or the game lags a frame.
    stats.would_lag = m.cpu.cycles > m.next_vblank;

    // Sound up to the next vblank (or further, if the logic overran).
    m.apu.advance_to(std::max(m.cpu.cycles, m.next_vblank), m.audio);
    audio.insert(audio.end(), m.audio.begin(), m.audio.end());
    m.audio.clear();
    return stats;
}
