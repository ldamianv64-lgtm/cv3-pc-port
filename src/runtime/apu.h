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
        mute = o.mute;
    }

    // Channels left out of the mix (they run on): the Famicom soundtrack
    // option silences the music's (game/sound.cpp).
    static constexpr uint8_t kMutePulse1 = 0x01, kMutePulse2 = 0x02, kMuteTriangle = 0x04;
    uint8_t mute = 0;

    void write(uint16_t addr, uint8_t val);   // $4000-$4013, $4015, $4017
    uint8_t read_status();                    // $4015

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

    MemoryRead read_;
    Pulse pulse_[2];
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

    void quarter_frame();
    void half_frame();
    void step_dmc();
    float mix() const;
};
