#pragma once
#include <cstdint>
#include <functional>
#include <vector>

// 2A03 APU: two pulses, triangle, noise and DMC, clocked in CPU cycles.
// The bus advances it to the current CPU cycle before every register access,
// so status reads (the sound engine polls the DMC bit of $4015) see the same
// timing as on hardware.
class Apu {
public:
    using MemoryRead = std::function<uint8_t(uint16_t)>;   // for DMC sample fetches
    static constexpr int kSampleRate = 48000;

    explicit Apu(MemoryRead read) : read_(std::move(read)) { reset(); }
    void reset();
    // Copies the whole state (not the memory link) from `o`.
    void copy_state_from(const Apu& o) {
        pulse_[0] = o.pulse_[0];
        pulse_[1] = o.pulse_[1];
        tri_ = o.tri_;
        noise_ = o.noise_;
        dmc_ = o.dmc_;
        cycle_ = o.cycle_;
        five_step_ = o.five_step_;
        frame_cycle_ = o.frame_cycle_;
        odd_cycle_ = o.odd_cycle_;
        sample_accum_ = o.sample_accum_;
        sample_sum_ = o.sample_sum_;
        sample_count_ = o.sample_count_;
        hp_prev_in_ = o.hp_prev_in_;
        hp_prev_out_ = o.hp_prev_out_;
        lp_ = o.lp_;
        mute = o.mute;
        for (int c = 0; c < kChannels; c++) gain[c] = o.gain[c];
        vrc6 = o.vrc6;
        vrc6_pulse_[0] = o.vrc6_pulse_[0];
        vrc6_pulse_[1] = o.vrc6_pulse_[1];
        saw_ = o.saw_;
        vrc6_control_ = o.vrc6_control_;
    }

    // Channels left out of the mix (they run on): the Famicom soundtrack
    // options silence the music's or all (game/sound.cpp).
    static constexpr uint8_t kMutePulse1 = 0x01, kMutePulse2 = 0x02, kMuteTriangle = 0x04;
    static constexpr uint8_t kMuteNoise = 0x08, kMuteDmc = 0x10, kMuteAll = 0x1F;
    uint8_t mute = 0;
    // Each channel's level in the mix (1: as the hardware), for the Famicom
    // sound option's effects (platform/famicom_sound.h).
    enum Channel { kPulse1, kPulse2, kTriangle, kNoise, kDmc, kVrc6Pulse1, kVrc6Pulse2, kSaw, kChannels };
    float gain[kChannels] = {1, 1, 1, 1, 1, 1, 1, 1};

    void write(uint16_t addr, uint8_t val);   // $4000-$4013, $4015, $4017
    uint8_t read_status();                    // $4015

    // Konami's VRC6 sound, on Akumajou Densetsu's cartridge (the Famicom
    // version; platform/famicom_sound.h): two pulses with 8 duty cycles
    // ($9000-$9002, $A000-$A002) and a sawtooth ($B000-$B002), mixed in
    // when `vrc6` is on. $9003 halts them or speeds them up.
    bool vrc6 = false;
    void write_vrc6(uint16_t addr, uint8_t val);

    // Runs the APU up to CPU cycle `cycle`, appending mono samples.
    void advance_to(uint64_t cycle, std::vector<int16_t>& out);
    uint64_t cycle() const { return cycle_; }

private:
    struct Envelope {
        bool start = false, loop = false, constant = false;
        uint8_t period = 0, divider = 0, decay = 0;
        void clock();
        uint8_t volume() const { return constant ? period : decay; }
    };
    struct Pulse {
        Envelope env;
        uint8_t duty = 0, seq = 0, length = 0;
        bool enabled = false, halt = false;
        uint16_t period = 0, timer = 0;
        bool sweep_enabled = false, sweep_negate = false, sweep_reload = false;
        uint8_t sweep_period = 0, sweep_shift = 0, sweep_divider = 0;
        bool ones_complement = false;   // pulse 1 negates with ones' complement
        uint16_t target() const;
        bool muted() const { return period < 8 || target() > 0x7FF; }
        void clock_sweep();
        uint8_t output() const;
    };
    struct Triangle {
        bool enabled = false, control = false, linear_reload = false;
        uint8_t linear_load = 0, linear = 0, length = 0, seq = 0;
        uint16_t period = 0, timer = 0;
    };
    struct Noise {
        Envelope env;
        bool enabled = false, halt = false, mode = false;
        uint8_t length = 0;
        uint16_t period = 0, timer = 0, lfsr = 1;
    };
    struct Dmc {
        bool enabled = false, loop = false, silence = true, buffer_full = false;
        uint8_t rate = 0, level = 0, shift = 0, bits = 8, buffer = 0;
        uint16_t sample_addr = 0xC000, sample_len = 1, addr = 0xC000, remaining = 0;
        uint16_t timer = 0;
    };

    struct Vrc6Pulse {
        bool mode = false, enabled = false;   // mode: the volume all the time (no duty cycle)
        uint8_t duty = 0, volume = 0, step = 15;
        uint16_t period = 0, timer = 0;
        uint8_t output() const { return enabled && (mode || step <= duty) ? volume : 0; }
    };
    struct Vrc6Saw {
        bool enabled = false;
        uint8_t rate = 0, step = 0, accumulator = 0;
        uint16_t period = 0, timer = 0;
        uint8_t output() const { return enabled ? accumulator >> 3 : 0; }
    };

    MemoryRead read_;
    Pulse pulse_[2];
    Vrc6Pulse vrc6_pulse_[2];
    Vrc6Saw saw_;
    uint8_t vrc6_control_ = 0;
    Triangle tri_;
    Noise noise_;
    Dmc dmc_;
    uint64_t cycle_ = 0;
    bool five_step_ = false;
    int frame_cycle_ = 0;
    bool odd_cycle_ = false;
    double sample_accum_ = 0, sample_sum_ = 0;
    int sample_count_ = 0;
    double hp_prev_in_ = 0, hp_prev_out_ = 0;
    float lp_ = 0;   // the console's ~14 kHz low-pass, run every CPU cycle

    void quarter_frame();
    void half_frame();
    void step_dmc();
    void step_vrc6();
    float mix() const;
};
