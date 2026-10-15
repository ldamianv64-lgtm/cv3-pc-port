#include "runtime/apu.h"

namespace {

constexpr uint8_t kLengthTable[32] = {
    10, 254, 20, 2, 40, 4, 80, 6, 160, 8, 60, 10, 14, 12, 26, 14,
    12, 16, 24, 18, 48, 20, 96, 22, 192, 24, 72, 26, 16, 28, 32, 30,
};
constexpr uint8_t kDutyTable[4][8] = {
    {0, 1, 0, 0, 0, 0, 0, 0},
    {0, 1, 1, 0, 0, 0, 0, 0},
    {0, 1, 1, 1, 1, 0, 0, 0},
    {1, 0, 0, 1, 1, 1, 1, 1},
};
constexpr uint8_t kTriangleTable[32] = {
    15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
};
constexpr uint16_t kNoisePeriods[16] = {
    4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068,
};
constexpr uint16_t kDmcRates[16] = {
    428, 380, 340, 320, 286, 254, 226, 214, 190, 160, 142, 128, 106, 84, 72, 54,
};
constexpr double kCpuClock = 1789773.0;
constexpr float kLowPass = 0.06454f;   // 1 - exp(-2 pi 19000 / kCpuClock)

}  // namespace

void Apu::Envelope::clock() {
    if (start) {
        start = false;
        decay = 15;
        divider = period;
    } else if (divider == 0) {
        divider = period;
        if (decay) decay--;
        else if (loop) decay = 15;
    } else {
        divider--;
    }
}

uint16_t Apu::Pulse::target() const {
    uint16_t change = period >> sweep_shift;
    if (sweep_negate) return period - change - (ones_complement ? 1 : 0);
    return period + change;
}

void Apu::Pulse::clock_sweep() {
    if (sweep_divider == 0 && sweep_enabled && sweep_shift > 0 && !muted()) period = target();
    if (sweep_divider == 0 || sweep_reload) {
        sweep_divider = sweep_period;
        sweep_reload = false;
    } else {
        sweep_divider--;
    }
}

uint8_t Apu::Pulse::output() const {
    if (!enabled || length == 0 || muted() || !kDutyTable[duty][seq]) return 0;
    return env.volume();
}

void Apu::reset() {
    pulse_[0] = Pulse();
    pulse_[1] = Pulse();
    pulse_[0].ones_complement = true;
    tri_ = Triangle();
    noise_ = Noise();
    noise_.period = kNoisePeriods[0];
    dmc_ = Dmc();
    dmc_.timer = kDmcRates[0];
    vrc6_pulse_[0] = Vrc6Pulse();
    vrc6_pulse_[1] = Vrc6Pulse();
    saw_ = Vrc6Saw();
    vrc6_control_ = 0;
    five_step_ = false;
    frame_cycle_ = 0;
    odd_cycle_ = false;
    cycle_ = 0;
    sample_accum_ = sample_sum_ = 0;
    sample_count_ = 0;
    hp_prev_in_ = hp_prev_out_ = 0;
    lp_ = 0;
}

void Apu::write(uint16_t addr, uint8_t val) {
    if (addr <= 0x4007) {
        Pulse& p = pulse_[(addr >> 2) & 1];
        switch (addr & 3) {
        case 0:
            p.duty = val >> 6;
            p.halt = p.env.loop = (val & 0x20) != 0;
            p.env.constant = (val & 0x10) != 0;
            p.env.period = val & 0x0F;
            break;
        case 1:
            p.sweep_enabled = (val & 0x80) != 0;
            p.sweep_period = (val >> 4) & 7;
            p.sweep_negate = (val & 0x08) != 0;
            p.sweep_shift = val & 7;
            p.sweep_reload = true;
            break;
        case 2: p.period = (p.period & 0x700) | val; break;
        case 3:
            p.period = (p.period & 0xFF) | ((val & 7) << 8);
            if (p.enabled) p.length = kLengthTable[val >> 3];
            p.seq = 0;
            p.env.start = true;
            break;
        }
        return;
    }
    switch (addr) {
    case 0x4008:
        tri_.control = (val & 0x80) != 0;
        tri_.linear_load = val & 0x7F;
        break;
    case 0x400A: tri_.period = (tri_.period & 0x700) | val; break;
    case 0x400B:
        tri_.period = (tri_.period & 0xFF) | ((val & 7) << 8);
        if (tri_.enabled) tri_.length = kLengthTable[val >> 3];
        tri_.linear_reload = true;
        break;
    case 0x400C:
        noise_.halt = noise_.env.loop = (val & 0x20) != 0;
        noise_.env.constant = (val & 0x10) != 0;
        noise_.env.period = val & 0x0F;
        break;
    case 0x400E:
        noise_.mode = (val & 0x80) != 0;
        noise_.period = kNoisePeriods[val & 0x0F];
        break;
    case 0x400F:
        if (noise_.enabled) noise_.length = kLengthTable[val >> 3];
        noise_.env.start = true;
        break;
    case 0x4010:
        dmc_.loop = (val & 0x40) != 0;
        dmc_.rate = val & 0x0F;
        break;
    case 0x4011: dmc_.level = val & 0x7F; break;
    case 0x4012: dmc_.sample_addr = 0xC000 + val * 64; break;
    case 0x4013: dmc_.sample_len = val * 16 + 1; break;
    case 0x4015:
        pulse_[0].enabled = (val & 0x01) != 0;
        pulse_[1].enabled = (val & 0x02) != 0;
        tri_.enabled = (val & 0x04) != 0;
        noise_.enabled = (val & 0x08) != 0;
        dmc_.enabled = (val & 0x10) != 0;
        if (!pulse_[0].enabled) pulse_[0].length = 0;
        if (!pulse_[1].enabled) pulse_[1].length = 0;
        if (!tri_.enabled) tri_.length = 0;
        if (!noise_.enabled) noise_.length = 0;
        if (!dmc_.enabled) {
            dmc_.remaining = 0;
        } else if (dmc_.remaining == 0) {
            dmc_.addr = dmc_.sample_addr;
            dmc_.remaining = dmc_.sample_len;
        }
        break;
    case 0x4017:
        five_step_ = (val & 0x80) != 0;
        frame_cycle_ = 0;
        if (five_step_) {
            quarter_frame();
            half_frame();
        }
        break;
    }
}

uint8_t Apu::read_status() {
    return (pulse_[0].length ? 0x01 : 0) | (pulse_[1].length ? 0x02 : 0) |
           (tri_.length ? 0x04 : 0) | (noise_.length ? 0x08 : 0) | (dmc_.remaining ? 0x10 : 0);
}

void Apu::quarter_frame() {
    pulse_[0].env.clock();
    pulse_[1].env.clock();
    noise_.env.clock();
    if (tri_.linear_reload) tri_.linear = tri_.linear_load;
    else if (tri_.linear) tri_.linear--;
    if (!tri_.control) tri_.linear_reload = false;
}

void Apu::half_frame() {
    for (Pulse& p : pulse_) {
        if (!p.halt && p.length) p.length--;
        p.clock_sweep();
    }
    if (!tri_.control && tri_.length) tri_.length--;
    if (!noise_.halt && noise_.length) noise_.length--;
}

void Apu::step_dmc() {
    if (!dmc_.buffer_full && dmc_.remaining) {
        dmc_.buffer = read_(dmc_.addr);
        dmc_.buffer_full = true;
        dmc_.addr = dmc_.addr == 0xFFFF ? 0x8000 : dmc_.addr + 1;
        if (--dmc_.remaining == 0 && dmc_.loop) {
            dmc_.addr = dmc_.sample_addr;
            dmc_.remaining = dmc_.sample_len;
        }
    }
    if (--dmc_.timer > 0) return;
    dmc_.timer = kDmcRates[dmc_.rate];
    if (!dmc_.silence) {
        if (dmc_.shift & 1) {
            if (dmc_.level <= 125) dmc_.level += 2;
        } else if (dmc_.level >= 2) {
            dmc_.level -= 2;
        }
        dmc_.shift >>= 1;
    }
    if (--dmc_.bits == 0) {
        dmc_.bits = 8;
        dmc_.silence = !dmc_.buffer_full;
        if (dmc_.buffer_full) {
            dmc_.shift = dmc_.buffer;
            dmc_.buffer_full = false;
        }
    }
}

float Apu::mix() const {
    float p = ((mute & kMutePulse1) ? 0 : gain[kPulse1] * pulse_[0].output()) +
              ((mute & kMutePulse2) ? 0 : gain[kPulse2] * pulse_[1].output());
    float pulse_out = p > 0 ? 95.88f / (8128.0f / p + 100.0f) : 0.0f;
    uint8_t t = (mute & kMuteTriangle) ? 0 : kTriangleTable[tri_.seq];
    uint8_t n = (mute & kMuteNoise) || !(noise_.enabled && noise_.length && !(noise_.lfsr & 1)) ? 0 : noise_.env.volume();
    uint8_t d = (mute & kMuteDmc) ? 0 : dmc_.level;
    float tnd = gain[kTriangle] * t / 8227.0f + gain[kNoise] * n / 12241.0f + gain[kDmc] * d / 22638.0f;
    float tnd_out = tnd ? 159.79f / (1.0f / tnd + 100.0f) : 0.0f;
    if (!vrc6) return pulse_out + tnd_out;
    // The VRC6's 6-bit output (0-61), linear; a pulse at full volume about
    // as loud as one of the 2A03's.
    float v = gain[kVrc6Pulse1] * vrc6_pulse_[0].output() + gain[kVrc6Pulse2] * vrc6_pulse_[1].output() +
              gain[kSaw] * saw_.output();
    return pulse_out + tnd_out + v * 0.0095f;
}

void Apu::write_vrc6(uint16_t addr, uint8_t val) {
    if (addr == 0x9003) {
        vrc6_control_ = val;
        return;
    }
    const int reg = addr & 3;
    if (addr >= 0xB000) {
        switch (reg) {
        case 0: saw_.rate = val & 0x3F; break;
        case 1: saw_.period = uint16_t((saw_.period & 0xF00) | val); break;
        case 2:
            saw_.period = uint16_t((saw_.period & 0xFF) | (val & 0x0F) << 8);
            saw_.enabled = val & 0x80;
            if (!saw_.enabled) saw_.step = saw_.accumulator = 0;
            break;
        }
        return;
    }
    Vrc6Pulse& p = vrc6_pulse_[addr >= 0xA000 ? 1 : 0];
    switch (reg) {
    case 0:
        p.mode = val & 0x80;
        p.duty = (val >> 4) & 7;
        p.volume = val & 0x0F;
        break;
    case 1: p.period = uint16_t((p.period & 0xF00) | val); break;
    case 2:
        p.period = uint16_t((p.period & 0xFF) | (val & 0x0F) << 8);
        p.enabled = val & 0x80;
        if (!p.enabled) p.step = 15;   // disabling resets the duty cycle
        break;
    }
}

// One CPU cycle of the VRC6: each channel's 12-bit divider (shifted right
// 4 or 8 bits by $9003's speed-up flags) steps the pulse's 16-step duty
// cycle, or the sawtooth: every second step adds the rate to the
// accumulator, and the 14th clears it.
void Apu::step_vrc6() {
    if (vrc6_control_ & 1) return;   // halted
    const int shift = (vrc6_control_ & 4) ? 8 : (vrc6_control_ & 2) ? 4 : 0;
    for (Vrc6Pulse& p : vrc6_pulse_) {
        if (!p.enabled) continue;
        if (p.timer == 0) {
            p.timer = uint16_t(p.period >> shift);
            p.step = (p.step - 1) & 15;
        } else {
            p.timer--;
        }
    }
    if (saw_.enabled) {
        if (saw_.timer == 0) {
            saw_.timer = uint16_t(saw_.period >> shift);
            if (++saw_.step == 14) {
                saw_.step = 0;
                saw_.accumulator = 0;
            } else if (!(saw_.step & 1)) {
                saw_.accumulator = uint8_t(saw_.accumulator + saw_.rate);
            }
        } else {
            saw_.timer--;
        }
    }
}

void Apu::advance_to(uint64_t cycle, std::vector<int16_t>& out) {
    const double cycles_per_sample = kCpuClock / kSampleRate;
    // One-pole high-pass (~37 Hz) to remove the DC offset of the mixer.
    const double hp_alpha = 1.0 / (1.0 + 2 * 3.14159265 * 37.0 / kSampleRate);

    for (; cycle_ < cycle; cycle_++) {
        // Frame sequencer.
        ++frame_cycle_;
        if (frame_cycle_ == 7457 || frame_cycle_ == 22371) {
            quarter_frame();
        } else if (frame_cycle_ == 14913) {
            quarter_frame();
            half_frame();
        } else if (frame_cycle_ == 29829 && !five_step_) {
            quarter_frame();
            half_frame();
        } else if (frame_cycle_ == 37281 && five_step_) {
            quarter_frame();
            half_frame();
        }
        if (frame_cycle_ >= (five_step_ ? 37282 : 29830)) frame_cycle_ = 0;

        // Triangle timer runs at CPU rate.
        if (tri_.timer == 0) {
            tri_.timer = tri_.period;
            if (tri_.length && tri_.linear && tri_.period >= 2) tri_.seq = (tri_.seq + 1) & 31;
        } else {
            tri_.timer--;
        }

        // Pulse timers run at APU rate (every other CPU cycle).
        odd_cycle_ = !odd_cycle_;
        if (odd_cycle_) {
            for (Pulse& p : pulse_) {
                if (p.timer == 0) {
                    p.timer = p.period;
                    p.seq = (p.seq + 1) & 7;
                } else {
                    p.timer--;
                }
            }
        }

        if (noise_.timer == 0) {
            noise_.timer = noise_.period - 1;
            uint16_t bit = (noise_.lfsr ^ (noise_.lfsr >> (noise_.mode ? 6 : 1))) & 1;
            noise_.lfsr = (noise_.lfsr >> 1) | (bit << 14);
        } else {
            noise_.timer--;
        }

        step_dmc();
        if (vrc6) step_vrc6();

        // The console's analog low-pass (one pole; about 14 kHz on hardware,
        // 19 here: 14 sounded a little muffled next to recordings) on the
        // mixer's output, at the CPU's rate, before the samples are taken:
        // it softens the channels' edges as the hardware does (the VRC6's
        // sawtooth most), and with them their aliasing at 48 kHz.
        lp_ += kLowPass * (mix() - lp_);
        sample_sum_ += lp_;
        sample_count_++;
        sample_accum_ += 1.0;
        if (sample_accum_ >= cycles_per_sample) {
            sample_accum_ -= cycles_per_sample;
            double in = sample_sum_ / sample_count_;
            double hp = hp_alpha * (hp_prev_out_ + in - hp_prev_in_);
            hp_prev_in_ = in;
            hp_prev_out_ = hp;
            double s = hp * 40000.0;
            if (s > 32767) s = 32767;
            if (s < -32768) s = -32768;
            out.push_back(int16_t(s));
            sample_sum_ = 0;
            sample_count_ = 0;
        }
    }
}
