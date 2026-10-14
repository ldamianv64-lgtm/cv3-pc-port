// Sound engine, rewritten from bank_98.asm ($875E-$8F22) and the shared
// bank___8001_875D.asm.
//
// Seven channels, each playing a byte-coded event stream:
//
//   0, 1  music, pulse 1 / pulse 2      ($4000 / $4004)
//   2     music, triangle               ($4008)
//   3, 4  sound effects, pulse 1 / 2    (silence music channels 0 / 1 while
//         they play)
//   5     music, drums: each hit starts a sound effect or a DPCM sample
//   6     sound effects, noise          ($400C)
//
// A channel's stream is in one of two formats. Music streams are read by the
// "music reader" (shared code, copied into banks $88, $8A and $98 so it can
// run with the stream's bank mapped). Sound-effect streams (first byte below
// $10, and always on channels 3 and 4) are read by the "effect reader" in
// bank $98. Flow commands (loops, calls, jumps: F0-FF) are shared.
//
// Each tick the engine counts down every channel's note; when it runs out,
// the channel reads events until the next note or rest. Between notes,
// channels 0-1 run a volume envelope, vibrato and an "echo" that replays
// earlier pitches; the triangle fades its linear counter.
//
// The engine keeps all its state in RAM (per-channel arrays at $0100-$0195,
// $03C0-$03E3 and $06A0-$06C9, plus zero page $E0-$EF), exactly where the
// original keeps it, so the rest of the game and the verification see the
// same values. Several arrays are shorter than seven entries and overlap the
// next one; like the original, the code indexes them with any channel.
//
// PRG bank switches happen where the original makes them (ram_prg_bank is
// game RAM), so event data is read through the normal memory map.
#include "game/sound.h"

#include <stdexcept>

#include "game/hw.h"
#include "game/kernel.h"
#include "game/rewrite.h"

namespace game::sound {

namespace {

// --- RAM layout --------------------------------------------------------------
// Per-channel arrays (base address; index = channel).
constexpr uint16_t kDuration = 0x100;       // frames left of the current note
constexpr uint16_t kSoundId = 0x107;        // sound playing on the channel, 0 = idle
constexpr uint16_t kNoteLength = 0x10E;     // frames per length unit
constexpr uint16_t kFlags = 0x115;          // kFlag* below
constexpr uint16_t kLoopCount = 0x11C;      // FE loop repetitions so far
constexpr uint16_t kPtrLo = 0x123;          // event stream position
constexpr uint16_t kPtrHi = 0x12A;
constexpr uint16_t kLoopLo = 0x131;         // FB: loop start
constexpr uint16_t kLoopHi = 0x138;
constexpr uint16_t kReturnLo = 0x13F;       // FD: return address of a call
constexpr uint16_t kReturnHi = 0x146;
constexpr uint16_t kPeriodHiOut = 0x14D;    // period high byte last written ($4003...)
constexpr uint16_t kVolume = 0x154;         // current envelope volume
constexpr uint16_t kVolumeBase = 0x15B;     // instrument volume (triangle: linear setting)
constexpr uint16_t kDutyBits = 0x162;       // upper bits of $4000 (duty, halt, constant volume)
constexpr uint16_t kVolumeCut = 0x169;      // subtracted from the envelope volume
constexpr uint16_t kFlags2 = 0x16E;         // channels 0-4: kFlags2* below
constexpr uint16_t kDetune = 0x173;         // channels 0-4: period offset (bit 7: add)
constexpr uint16_t kPeriodLoOut = 0x178;    // channels 0-2: period low byte last written
constexpr uint16_t kOctave = 0x17D;         // channels 0-2: 0-5, 5 = highest
constexpr uint16_t kTranspose = 0x180;      // channels 0-2: in semitones x2 (bit 7: down)
constexpr uint16_t kPeriodLo = 0x183;       // channels 0-2: period of the current note
constexpr uint16_t kPeriodHi = 0x186;
constexpr uint16_t kEnvelopeId = 0x189;     // channels 0-2: bit 7 = hold volume
constexpr uint16_t kDataBank = 0x195;       // PRG bank of the channel's stream (ram_se_prg_bank)
constexpr uint16_t kEnvTimer = 0x3C0;       // frames until the next envelope step
constexpr uint16_t kEnvIndex = 0x3C3;       // position in the envelope (bit 7: finished)
constexpr uint16_t kEnvLoopCount = 0x3C6;
constexpr uint16_t kEnvLoopStart = 0x3C9;
constexpr uint16_t kReleaseTime = 0x3CC;    // frames before the note's end where release starts
constexpr uint16_t kReleasePoint = 0x3CF;   // release start, in 16ths of the note
constexpr uint16_t kFadeRate = 0x3D2;       // frames per fade step
constexpr uint16_t kFadeTimer = 0x3D5;
constexpr uint16_t kReleaseMode = 0x3D8;    // bit 0/1: alternate duty on note/release,
                                            // bits 2-3: release volume, bits 4-7: alternate duty
constexpr uint16_t kVibratoDelay = 0x3DB;   // frames before vibrato starts
constexpr uint16_t kVibratoTimer = 0x3DE;   // frames until the next vibrato step, $FF = done
constexpr uint16_t kVibratoDepth = 0x3E1;
constexpr uint16_t kVibratoLoopStart = 0x6A0;
constexpr uint16_t kVibratoId = 0x6A3;
constexpr uint16_t kVibratoIndex = 0x6A6;
constexpr uint16_t kVibratoLoopCount = 0x6A9;
constexpr uint16_t kEchoMode = 0x6AC;       // bit 7: off, bit 6: fill history, bit 4: double
                                            // spacing, low nibble: delay in records
constexpr uint16_t kEchoWrite = 0x6AF;      // next history slot (0-3)
constexpr uint16_t kVolumeDecay = 0x6B2;    // subtracted from envelope steps after release
constexpr uint16_t kEchoLo = 0x6B5;         // period history, 4 slots per channel 0/1
constexpr uint16_t kEchoHi = 0x6BF;

// Globals (some reuse channel 5's entries of the arrays above).
constexpr uint16_t kMasterCut = 0x152;      // ram_014D_se + 5: fade-out, subtracted from volumes
constexpr uint16_t kFadeTicks = 0x159;      // ram_0154_se + 5
constexpr uint16_t kFadeSteps = 0x160;      // ram_015B_se + 5: 1 = stop at the next tick
constexpr uint16_t kPauseState = 0x167;     // ram_0162_se + 5: ram_pause_flag as last seen
constexpr uint16_t kApuReg = 0x18C;         // register offset of the channel being updated
constexpr uint16_t kTickCounter = 0x18D;
constexpr uint16_t kTickDivider = 0x18E;    // every Nth tick music-format channels pause
constexpr uint16_t kSkipTick = 0x18F;
constexpr uint16_t kUnused190 = 0x190;      // written, never read
constexpr uint16_t kDmcPriority = 0x192;
constexpr uint16_t kTriangleTicks = 0x193;
constexpr uint16_t kTriangleLinear = 0x194; // last $4008 value
constexpr uint16_t kDmcTimer = 0x6C8;       // runs after long samples, then silences DPCM
constexpr uint16_t kMusicMuted = 0x6C9;     // set by game code: only effects play
// Zero page.
constexpr uint16_t kStreamPtr = 0xE0;       // 2 bytes: stream being read
constexpr uint16_t kTrackPtr = 0xE6;        // 2 bytes: play(): channel stream
constexpr uint16_t kEntryPtr = 0xE8;        // 2 bytes: play(): sound table entry
constexpr uint16_t kChannelsLeft = 0xEA;
constexpr uint16_t kNewBank = 0xEB;
constexpr uint16_t kPeriodWorkLo = 0xEC;    // period being computed
constexpr uint16_t kPeriodWorkHi = 0xED;
constexpr uint16_t kChannel = 0xEE;
constexpr uint16_t kSoundTemp = 0xEF;

// kFlags bits.
constexpr uint8_t kFlagEffectFormat = 0x01;
constexpr uint8_t kPhaseMask = 0x06;        // volume phase: 0 envelope, 2 countdown,
                                            // 4 waiting for release, 6 release
constexpr uint8_t kFlagLooping = 0x08;      // FB seen
constexpr uint8_t kFlagInCall = 0x20;       // inside an FD call
constexpr uint8_t kFlagRest = 0x40;
constexpr uint8_t kFlagSweep = 0x80;
// kFlags2 bits.
constexpr uint8_t kFlags2Vibrato = 0x10;
constexpr uint8_t kFlags2AltDuty = 0x20;
constexpr uint8_t kFlags2EnvelopeNext = 0x80;   // next byte is an envelope id (E7)

// --- ROM tables --------------------------------------------------------------
// Shared code (identical in banks $88, $8A and $98):
constexpr uint16_t kTblDrumSounds = 0x8078;     // tbl_8078_sounds
constexpr uint16_t kTblLowPeriods = 0x870B;     // tbl_870B: notes below the base octave
constexpr uint16_t kTblPeriods = 0x8723;        // tbl_8723
// Bank $98 only:
constexpr uint16_t kTblSounds = 0x8F2E;         // tbl_8F2E_sound_and_music_data
constexpr uint16_t kTblEnvelopes = 0x9E25;      // tbl_9E25
constexpr uint16_t kTblVibratos = 0x9E7B;       // tbl_9E7B
constexpr uint16_t kTblDmc = 0xA150;            // tbl_A150_dmc_setup

// APU register offset of each channel (tbl_8323, tbl_8A57).
constexpr uint8_t kRegOffset[7] = {0x00, 0x04, 0x08, 0x00, 0x04, 0x0C, 0x0C};

constexpr uint8_t kExtraLifeJingle = 0x4B;     // keeps playing through stop()
constexpr uint8_t kNoFamicomTwin = 0x0A;       // (Famicom sound option: the NES engine plays it)
constexpr uint8_t kPauseJingle = 0x4D;          // the only sound while paused
constexpr uint8_t kDeathMusic = 0x4E;

// What the event readers do next (the original's jumps between them).
enum class Go {
    Done,       // the channel waits for its next note
    Music,      // keep reading with the music reader (JMP loc_8001)
    Effect,     // map bank $98, then the effect reader (loc_0x03E214)
    Dispatch,   // map bank $98, then the reader for the channel's format (loc_0x03E20A)
};

class Engine {
public:
    explicit Engine(Machine& m) : m(m) {}

    void play(uint8_t id);
    void update();
    void stop();
    void silence();

    // The 6502 carry play() and stop() leave: the result of their last
    // compare. Some callers go on to ADC without CLC, so it is part of the
    // interface.
    bool carry = false;

private:
    Machine& m;
    uint8_t x = 0;   // channel being processed (ram_00EE_se_channel_index)
    uint8_t y = 0;   // read offset into its stream

    uint8_t& ram(uint16_t addr) { return m.ram[addr]; }
    uint8_t& ch(uint16_t array) { return m.ram[array + x]; }
    uint8_t& ch(uint16_t array, uint8_t c) { return m.ram[array + c]; }
    uint16_t word(uint16_t addr) { return m.read(addr) | m.read(uint16_t(addr + 1)) << 8; }
    void map(uint8_t bank) { prg_bankswitch(m, bank); }
    uint8_t data_bank() { return ch(kDataBank); }

    uint16_t stream() { return ram(kStreamPtr) | ram(kStreamPtr + 1) << 8; }
    void set_stream(uint16_t p) {
        ram(kStreamPtr) = uint8_t(p);
        ram(kStreamPtr + 1) = p >> 8;
    }
    uint8_t cur() { return m.read(uint16_t(stream() + y)); }
    uint16_t period_work() { return ram(kPeriodWorkLo) | ram(kPeriodWorkHi) << 8; }
    void set_period_work(uint16_t p) {
        ram(kPeriodWorkLo) = uint8_t(p);
        ram(kPeriodWorkHi) = p >> 8;
    }

    // sub_8313: music channels 0/1 stay silent while effects use their pulse.
    bool muted(uint8_t c) {
        return (c == 0 && ram(kSoundId + 3) != 0) || (c == 1 && ram(kSoundId + 4) != 0);
    }
    void write_reg(uint8_t c, uint8_t reg, uint8_t v) {
        if (!muted(c)) m.write(uint16_t(0x4000 + kRegOffset[c] + reg), v);
    }

    // Tick.
    void pause_changed(uint8_t paused);
    void fade_out_step(uint8_t steps);
    void tick_channel();
    void sustain();
    void triangle_sustain(uint8_t flags);
    void restore_music_channel(uint8_t c, uint8_t reg);
    void silence_keeping_jingle();

    // Volume.
    void envelope_step();
    void envelope_end();
    void countdown_step();
    void check_release();
    void alt_duty_on_release();
    void release_step();
    void set_volume(uint8_t c, uint8_t v);
    void write_volume(uint8_t c, uint8_t v);

    // Pitch.
    void record_echo();
    void vibrato_step();
    uint8_t vibrato_offset(uint8_t step);
    void apply_detune();
    void set_period();
    void set_period_keep_phase();
    void write_period(bool with_hi);
    void set_duration(uint8_t units);

    // Event readers.
    void read_events();
    Go dispatch_by_format();
    Go music_events();
    Go drum_events();
    Go drum_hit();
    Go note();
    Go pitch();
    Go triangle_note(uint8_t units);
    void set_triangle_linear(uint8_t units);
    Go rest(uint8_t units);
    Go instrument(uint8_t length);
    Go e_command(uint8_t n);
    void read_release();
    void read_envelope_id();
    Go flow_command(uint8_t n);
    Go jump_or_loop();
    Go restart_at_saved_position();
    Go loop_done();
    Go continue_by_format();
    Go call_or_return();
    Go end_channel();
    Go triangle_slide();
    Go advance_and_finish();
    Go effect_events();
    void sweep_write(uint8_t v);
    Go effect_note();

    void play_dmc(uint8_t id);
};

// --- Starting and stopping ---------------------------------------------------

// loc_8837_play_sound. The sound table entry lists, per channel, where its
// stream starts; a sound takes a channel unless a higher id is playing there
// (with two exceptions for effects $16 and $33).
void Engine::play(uint8_t id) {
    ram(kSoundTemp) = id;
    if (id >= kFirstDmc) {
        play_dmc(id);
        return;
    }
    if (id < kFirstMusic) {
        carry = ram(kSoundId + 0) >= kDeathMusic;
        if (ram(kSoundId + 0) == kDeathMusic) {   // only effects 01-05 interrupt it
            carry = id >= 6;
            if (carry) return;
        }
    } else {
        stop();
    }
    uint16_t entry = word(uint16_t(kTblSounds - 2 + uint8_t(id << 1)));
    ram(kEntryPtr) = uint8_t(entry);
    ram(kEntryPtr + 1) = entry >> 8;
    ram(kNewBank) = m.read(entry);
    ram(kChannelsLeft) = m.read(uint16_t(entry + 1));
    uint8_t i = 1;
    do {
        i++;
        uint8_t c = m.read(uint16_t(entry + i));
        uint8_t playing = ch(kSoundId, c);
        bool take;
        if (id == 0x33 && (playing == 0x2D || playing == 0x16)) {
            take = false;
            carry = true;
        } else if (id == 0x16 && (playing == 0x27 || playing == 0x33)) {
            take = true;
        } else {
            take = id >= playing;
            carry = take;
        }
        if (!take) {
            i += 2;
            continue;
        }
        i++;
        uint8_t lo = m.read(uint16_t(entry + i));
        ch(kPtrLo, c) = lo;
        ram(kTrackPtr) = lo;
        i++;
        uint8_t hi = m.read(uint16_t(entry + i));
        ch(kPtrHi, c) = hi;
        ram(kTrackPtr + 1) = hi;
        ch(kLoopCount, c) = 0;
        ch(kDuration, c) = 1;
        if (c != 5) {
            ch(kPeriodHiOut, c) = 0xF8;
            if (c != 6) {
                ch(kFlags2, c) = 0;
                ch(kVolumeCut, c) = 0;
                ch(kDetune, c) = 0;
                if (c != 3 && c != 4) {
                    ch(kTranspose, c) = 0;
                    ch(kReleaseMode, c) = 0;
                    ch(kVibratoTimer, c) = 1;
                    ch(kEchoMode, c) = 0x80;
                }
            }
        }
        ch(kDataBank, c) = ram(kNewBank);
        // sub_0x03E1C5_read_byte_from_data: effect streams start below $10.
        map(ch(kDataBank, c));
        uint8_t first = m.read(uint16_t(hi << 8 | lo));
        map(kBankSound);
        ch(kFlags, c) = (first < 0x10 || c == 3 || c == 4) ? kFlagEffectFormat : 0;
        carry = first >= 0x10 && c >= 3;
        ch(kSoundId, c) = ram(kSoundTemp);
    } while (!(--ram(kChannelsLeft) & 0x80));
}

// loc_88F9_6D_7C_play_dmc: a sample replaces the current one unless that has
// a higher priority (ids from 5 up rank by id).
void Engine::play_dmc(uint8_t id) {
    uint8_t sample = uint8_t(id - kFirstDmc);
    ram(kSoundTemp) = sample;
    if (sample >= 0x0D) ram(kDmcTimer)++;
    if (ram(kDmcPriority) >= 5 && sample < ram(kDmcPriority)) {
        carry = false;
        return;
    }
    ram(kDmcPriority) = sample;
    carry = sample >= 3;
    uint16_t setup = uint16_t(kTblDmc + uint8_t(sample << 2));
    m.write(hw::kApuStatus, 0x0F);
    for (int i = 0; i < 4; i++) m.write(uint16_t(0x4010 + i), m.read(uint16_t(setup + i)));
    m.write(hw::kApuStatus, 0x1F);
    if (sample == 3) play(0x01);   // con_sfx_01 goes with it
}

// loc_875E_disable_sound_engine.
void Engine::stop() {
    for (uint8_t c = 0; c < 3; c++) ch(kSoundId, c) = 0;
    if (ram(kSoundId + 3) != kExtraLifeJingle) ram(kSoundId + 3) = 0;
    for (uint8_t c = 4; c < 7; c++) ch(kSoundId, c) = 0;
    ram(kFadeTicks) = 0;
    ram(kFadeSteps) = 0;
    ram(kMasterCut) = 0;
    ram(kNewBank) = 0;
    ram(kMusicMuted) = 0;
    ram(kSkipTick) = 0;
    ram(kTickDivider) = 0;
    ram(kTickCounter) = 0;
    ram(kDmcTimer) = 0;
    silence_keeping_jingle();
}

// loc_879E.
void Engine::silence_keeping_jingle() {
    m.write(hw::kApuStatus, 0x0B);
    if (ram(kSoundId + 3) != kExtraLifeJingle) {
        m.write(0x4001, 0x7F);
        m.write(0x4000, 0x30);
    }
    m.write(0x4008, 0x30);
    m.write(0x4004, 0x30);
    m.write(0x400C, 0x30);
    m.write(0x4005, 0x7F);
    m.write(hw::kApuStatus, 0x0F);
    carry = ram(kSoundId + 3) >= kExtraLifeJingle;
}

// sub_0x0307F2.
void Engine::silence() {
    m.write(hw::kApuStatus, 0x0B);
    m.write(0x4008, 0x30);
    m.write(0x4000, 0x30);
    m.write(0x4004, 0x30);
    m.write(0x400C, 0x30);
    m.write(hw::kApuStatus, 0x0F);
}

// --- The tick ------------------------------------------------------------------

// sub_0x0309EE_update_sound_engine.
void Engine::update() {
    if (ram(kTickDivider) != 0 && ++ram(kTickCounter) == ram(kTickDivider)) {
        ram(kTickCounter) = 0;
        ram(kSkipTick) = 1;
    } else {
        ram(kSkipTick) = 0;
    }
    if (ram(kDmcTimer) != 0 && ++ram(kDmcTimer) == 0xF0) {
        m.write(hw::kApuStatus, 0x0F);
        ram(kDmcTimer) = 0;
    }
    if (ram(ram_pause_flag) != ram(kPauseState)) pause_changed(ram(ram_pause_flag));
    if (m.short_effect != 0) {   // (cut_after_first_part: gone some other way)
        bool playing = false;
        for (uint8_t c = 0; c < 7; c++) playing |= ram(uint16_t(kSoundId + c)) == m.short_effect;
        if (!playing) m.short_effect = 0;
    }
    if (ram(kFadeSteps) != 0) fade_out_step(ram(kFadeSteps));
    if (!(m.read(hw::kApuStatus) & 0x10)) ram(kDmcPriority) = 0;   // sample finished
    for (x = 0; x < 7; x++) {
        ram(kChannel) = x;
        ram(kApuReg) = kRegOffset[x];
        if (ch(kSoundId) != 0) tick_channel();
    }
    // The Famicom soundtrack option: the music's channels stay out of the
    // mix (the pulses while no effect has them). The APU catches up at each
    // register write, so this holds from the effects' first writes on. The
    // Famicom sound option: all of them (its own engine plays everything),
    // but an effect the Famicom version doesn't have (platform/famicom_sound.cpp).
    const uint8_t own = uint8_t((ram(kSoundId + 3) == kNoFamicomTwin ? Apu::kMutePulse1 : 0) |
                                (ram(kSoundId + 4) == kNoFamicomTwin ? Apu::kMutePulse2 : 0) |
                                (ram(kSoundId + 6) == kNoFamicomTwin ? Apu::kMuteNoise : 0));
    m.apu.mute = m.tweaks.famicom_sound ? uint8_t(Apu::kMuteAll & ~own)
                 : !m.tweaks.famicom_music
                     ? 0
                     : uint8_t(Apu::kMuteTriangle | (ram(kSoundId + 3) ? 0 : Apu::kMutePulse1) |
                               (ram(kSoundId + 4) ? 0 : Apu::kMutePulse2));
}

// sub_8953: pausing silences the music; unpausing restores pulse 1 and 2.
void Engine::pause_changed(uint8_t paused) {
    ram(kPauseState) = paused;
    if (paused) {
        silence_keeping_jingle();
        return;
    }
    if (ram(kSoundId + 3) != 0) return;
    if (ram(kSoundId + 0) != 0) restore_music_channel(0, 0x00);
    if (ram(kSoundId + 1) != 0) restore_music_channel(1, 0x04);
}

// sub_89B1: the music fades out over kFadeSteps x 32 ticks.
void Engine::fade_out_step(uint8_t steps) {
    if (steps == 1) {
        stop();
        return;
    }
    if (steps == 2 && ram(kFadeTicks) == 7) ram(kSoundId + 5) = 0;   // drums stop early
    if (++ram(kFadeTicks) == 0x20) {
        ram(kFadeTicks) = 0;
        ram(kMasterCut)++;
        ram(kFadeSteps)--;
    }
}

// sub_8986: writes a music pulse channel's registers again (after an effect
// or the pause).
void Engine::restore_music_channel(uint8_t c, uint8_t reg) {
    if ((ch(kFlags, c) & (kFlagRest | kFlagEffectFormat)) | ram(kPauseState) | ram(kMusicMuted))
        m.write(uint16_t(0x4000 + c), 0x30);   // sic: $4000,X with X = channel ($4001 for pulse 2)
    else
        write_volume(c, ch(kVolume, c));
    m.write(uint16_t(0x4002 + reg), ch(kPeriodLoOut, c));
    m.write(uint16_t(0x4003 + reg), ch(kPeriodHiOut, c) | 0x08);
}

// sub_8A5E.
void Engine::tick_channel() {
    if (ram(kPauseState) != 0) {
        if (ch(kSoundId) != kPauseJingle) return;
    } else if (ram(kMusicMuted) != 0 && !(ch(kFlags) & kFlagEffectFormat)) {
        return;
    }
    // The tempo divider pauses music-format channels (and channel 6 for
    // effects 01-05).
    bool runs = x == 6 ? ch(kSoundId) >= 6 : (ch(kFlags) & kFlagEffectFormat) != 0;
    if (!runs && ram(kSkipTick) != 0) return;
    if (--ch(kDuration) != 0) {
        sustain();
        return;
    }
    y = 0;
    set_stream(ch(kPtrLo) | ch(kPtrHi) << 8);
    read_events();
}

// bra_8AD0: per-frame work while a note sounds.
void Engine::sustain() {
    if (x == 2) {
        triangle_sustain(ch(kFlags));
        return;
    }
    if (x > 2) return;
    if (ch(kFlags) & (kFlagRest | kFlagEffectFormat)) return;
    bool vibrato = true;
    if (!(ch(kEchoMode) & 0x80)) {
        // Every `spacing` frames into the note, record the pitch for the echo.
        uint8_t spacing = ch(kNoteLength);
        if (ch(kEchoMode) & 0x10) spacing <<= 1;
        uint8_t t = ch(kDuration);
        for (;;) {   // as the original: never ends if spacing is 0
            bool borrow = t < spacing;
            t = uint8_t(t - spacing);
            if (t == 0) {
                ram(kPeriodWorkLo) = ch(kPeriodLo);
                ram(kPeriodWorkHi) = ch(kPeriodHi);
                record_echo();
                break;
            }
            if (borrow) break;
        }
        if ((ch(kFlags) & kPhaseMask) == kPhaseMask) vibrato = false;
    }
    if (vibrato && (ch(kFlags2) & kFlags2Vibrato) && --ch(kVibratoTimer) == 0) {
        ch(kVibratoTimer)++;
        vibrato_step();
        set_period();
    }
    if (--ch(kEnvTimer) != 0) return;
    ch(kEnvTimer)++;
    check_release();
    switch (ch(kFlags) & kPhaseMask) {
    case 0: envelope_step(); break;
    case 2: countdown_step(); break;
    case 4:
        if (ch(kFlags) & 0x02) release_step();
        else check_release();
        break;
    default: release_step(); break;
    }
}

// bra_8AA6: the triangle's linear counter drops by $40 every 16 frames.
void Engine::triangle_sustain(uint8_t flags) {
    ram(kTriangleTicks)++;
    if (flags & kFlagRest) return;
    if (ram(kTriangleTicks) & 0x0F) return;
    uint8_t v = ch(kVolumeBase);
    if (v == 0 || v >= 0x80) return;
    uint8_t linear = ram(kTriangleLinear);
    if (linear < 0x40) return;
    linear -= 0x40;
    ram(kTriangleLinear) = linear;
    m.write(0x4008, linear);
}

// --- Volume --------------------------------------------------------------------

// loc_8B55: one step of the envelope table. Entries: $tv = volume v for t
// frames (t = 0: unchanged); FB-FD loop start; FE n: loop n times; FF: end.
void Engine::envelope_step() {
    uint16_t table = word(uint16_t(kTblEnvelopes + uint8_t(ch(kEnvelopeId) << 1)));
    for (;;) {
        uint8_t i = ch(kEnvIndex);
        uint8_t v = m.read(uint16_t(table + i));
        if (v == 0xFF) {
            envelope_end();
            return;
        }
        if (v == 0xFE) {
            ch(kEnvLoopCount)++;
            if (m.read(uint16_t(table + uint8_t(i + 1))) == ch(kEnvLoopCount)) {
                ch(kEnvLoopCount) = 0;
                ch(kEnvLoopStart) = 0;
                ch(kEnvIndex) += 2;
            } else {
                ch(kEnvIndex) = ch(kEnvLoopStart);
            }
            continue;
        }
        if (v >= 0xFB) {
            ch(kEnvIndex)++;
            ch(kEnvLoopStart) = ch(kEnvIndex);
            continue;
        }
        if (v >= 0x10) ch(kEnvTimer) = v >> 4;
        ch(kEnvIndex)++;
        uint8_t volume = v & 0x0F;
        if (volume != 0) volume = volume > ch(kVolumeDecay) ? uint8_t(volume - ch(kVolumeDecay)) : 1;
        set_volume(x, volume);
        return;
    }
}

// bra_8C58: the envelope ran out; wait for the release.
void Engine::envelope_end() {
    ch(kFlags) = uint8_t((ch(kFlags) | 0x04) & ~0x02);
    ch(kEnvIndex) |= 0x80;
}

// ofs_037_8C0A_01: held volume (envelope id bit 7) drops by one per step,
// for (envelope id & $0F) steps.
void Engine::countdown_step() {
    if (--ch(kEnvIndex) & 0x80) {
        envelope_end();
        return;
    }
    if (--ch(kVolume) & 0x80) {
        ch(kVolume)++;
        return;
    }
    set_volume(x, ch(kVolume));
}

// sub_8C25: starts the release once the note is within kReleaseTime frames
// of its end.
void Engine::check_release() {
    if ((ch(kFlags) & kPhaseMask) == kPhaseMask) return;
    if (ch(kDuration) >= ch(kReleaseTime)) return;
    ch(kFlags) |= kPhaseMask;
    uint8_t mode = ch(kReleaseMode) & 0x0C;
    alt_duty_on_release();
    if (mode != 0) set_volume(x, mode >> 2);
}

// sub_8C48.
void Engine::alt_duty_on_release() {
    if (ch(kReleaseMode) & 0x02) ch(kFlags2) |= kFlags2AltDuty;
}

// ofs_037_8C77_03: the release. Plays the echo's pitch, then either fades
// a held volume or keeps running the envelope with growing decay.
void Engine::release_step() {
    if (!(ch(kEchoMode) & 0x80)) {
        uint8_t delay = ch(kEchoMode) & 0x0F;
        uint8_t slot = uint8_t((ch(kEchoWrite) - 1 - delay) & 3);
        if (x != 0) slot |= 4;
        ram(kPeriodWorkLo) = ram(kEchoLo + slot);
        ram(kPeriodWorkHi) = ram(kEchoHi + slot);
        set_period_keep_phase();
    }
    if (ch(kReleaseMode) & 0x0C) return;
    if ((ch(kEnvelopeId) & 0x80) || (ch(kEnvIndex) & 0x80)) {
        if (--ch(kFadeTimer) != 0) return;
        ch(kFadeTimer) = ch(kFadeRate);
        if ((--ch(kVolume) & 0x80) || ch(kVolume) == 0) {
            ch(kVolume)++;
            return;
        }
        write_volume(x, ch(kVolume));
        return;
    }
    if (--ch(kFadeTimer) == 0) {
        if (++ch(kVolumeDecay) >= 0x10) ch(kVolumeDecay) = 0x0F;
        ch(kFadeTimer) = ch(kFadeRate);
    }
    envelope_step();
}

// loc_8B91.
void Engine::set_volume(uint8_t c, uint8_t v) {
    ch(kVolume, c) = v;
    write_volume(c, v);
}

// sub_8B94: $4000 = duty bits | volume, after kVolumeCut and the fade-out
// (a nonzero volume never drops below 1).
void Engine::write_volume(uint8_t c, uint8_t v) {
    v |= ch(kVolume, c);
    if (v != 0) {
        int cut = v - ch(kVolumeCut, c);
        if (cut <= 0) {
            v = 1;
        } else {
            cut -= ram(kMasterCut);
            v = cut <= 0 ? 1 : uint8_t(cut);
        }
    }
    uint8_t value = (ch(kFlags2, c) & kFlags2AltDuty) ? uint8_t((ch(kReleaseMode, c) & 0xF0) | v)
                                                       : uint8_t(v | ch(kDutyBits, c));
    write_reg(c, 0, value);
}

// --- Pitch ---------------------------------------------------------------------

// sub_8229: remembers the working period in the echo history.
void Engine::record_echo() {
    uint8_t slot = ch(kEchoWrite) | (x != 0 ? 4 : 0);
    ram(kEchoHi + slot) = ram(kPeriodWorkHi);
    ram(kEchoLo + slot) = ram(kPeriodWorkLo);
    if (ch(kEchoMode) & 0x40) {   // first note: fill the whole history
        ch(kEchoMode) &= 0xBF;
        for (int n = 0; n < 3; n++) {
            slot++;
            ram(kEchoHi + slot) = ram(kPeriodWorkHi);
            ram(kEchoLo + slot) = ram(kPeriodWorkLo);
        }
    }
    ch(kEchoWrite) = (ch(kEchoWrite) + 1) & 3;
}

// sub_8CFA: one step of the vibrato table (same format as envelopes; the low
// nibble is an offset, 8-F meaning negative), applied to the note's period.
void Engine::vibrato_step() {
    uint16_t table = word(uint16_t(kTblVibratos + uint8_t(ch(kVibratoId) << 1)));
    for (;;) {
        uint8_t i = ch(kVibratoIndex);
        uint8_t v = m.read(uint16_t(table + i));
        if (v == 0xFF) {
            ch(kVibratoTimer) = 0xFF;
            return;
        }
        if (v == 0xFE) {
            ch(kVibratoLoopCount)++;
            if (m.read(uint16_t(table + uint8_t(i + 1))) == ch(kVibratoLoopCount)) {
                ch(kVibratoLoopCount) = 0;
                ch(kVibratoLoopStart) = 0;
                ch(kVibratoIndex) += 2;
            } else {
                ch(kVibratoIndex) = ch(kVibratoLoopStart);
            }
            continue;
        }
        if (v >= 0xFB) {
            ch(kVibratoIndex)++;
            ch(kVibratoLoopStart) = ch(kVibratoIndex);
            continue;
        }
        if (v >= 0x10) ch(kVibratoTimer) = v >> 4;
        ch(kVibratoIndex)++;
        uint16_t base = ch(kPeriodLo) | ch(kPeriodHi) << 8;
        uint8_t step = v & 0x0F;
        if (step < 8)
            set_period_work(uint16_t(base + vibrato_offset(step)));
        else
            set_period_work(uint16_t(base - vibrato_offset(uint8_t(0x10 - step))));
        return;
    }
}

// sub_8D40: step x depth.
uint8_t Engine::vibrato_offset(uint8_t step) {
    uint8_t n = ch(kVibratoDepth);
    uint8_t v = step;
    while (--n != 0) v = uint8_t(v + step);
    return v;
}

// sub_826F.
void Engine::apply_detune() {
    uint8_t d = ch(kDetune);
    if (d == 0) return;
    if (d & 0x80) set_period_work(uint16_t(period_work() + (d & 0x7F)));
    else set_period_work(uint16_t(period_work() - d));
}

// sub_81CD: writes the working period to the channel's registers.
void Engine::set_period() {
    if (x != 6) {
        apply_detune();
        if (x != 2) {
            if ((ch(kFlags2) & kFlags2Vibrato) && ch(kVibratoTimer) == 0xFF) return;
            set_period_keep_phase();
            return;
        }
    }
    write_period(true);
}

// sub_inc_81E7: writing the high byte restarts the pulse's phase, so with
// constant volume it is skipped when unchanged.
void Engine::set_period_keep_phase() {
    bool same_hi = ram(kPeriodWorkHi) == ch(kPeriodHiOut);
    write_period(!(same_hi && (ch(kFlags) & 0x81) != 0x81 && (ch(kDutyBits) & 0x10)));
}

// loc_8200 / bra_8210: period high byte (bit 3 keeps the length counter
// loaded), then the low byte.
void Engine::write_period(bool with_hi) {
    if (with_hi) {
        uint8_t hi = ram(kPeriodWorkHi);
        ch(kPeriodHiOut) = hi;
        write_reg(x, 3, hi | 0x08);
    }
    uint8_t lo = ram(kPeriodWorkLo);
    if (x < 3) ch(kPeriodLoOut) = lo;
    write_reg(x, 2, lo);
}

// sub_829F: the note lasts (units + 1) x kNoteLength frames. Also restarts
// vibrato and works out when the release starts.
void Engine::set_duration(uint8_t units) {
    uint8_t d = ch(kNoteLength);
    for (uint8_t i = units; i != 0; i--) d = uint8_t(d + ch(kNoteLength));
    ch(kDuration) = d;
    if (x == 5 || x == 2) return;
    if (ch(kFlags2) & kFlags2Vibrato) {
        ch(kVibratoTimer) = uint8_t(ch(kVibratoDelay) + 1);
        ch(kVibratoIndex) = 0;
        ch(kVibratoLoopCount) = 0;
        ch(kVibratoLoopStart) = 0;
    }
    // sub_82E8: kReleasePoint/16 of the note before its end.
    ch(kReleaseTime) = uint8_t((ch(kDuration) * (ch(kReleasePoint) & 0x0F)) >> 4);
    ch(kFadeTimer) = 1;
}

// --- Event readers ---------------------------------------------------------------

// loc_8DC1: reads the channel's events until its next note or rest.
void Engine::read_events() {
    Go go = dispatch_by_format();
    for (;;) {
        switch (go) {
        case Go::Done: return;
        case Go::Music: go = music_events(); break;
        case Go::Effect: map(kBankSound); go = effect_events(); break;
        case Go::Dispatch: map(kBankSound); go = dispatch_by_format(); break;
        }
    }
}

Go Engine::dispatch_by_format() {
    if (ch(kFlags) & kFlagEffectFormat) return effect_events();
    map(data_bank());   // loc_0x03E1D5
    return music_events();
}

// loc_8001_read_next_byte: the music reader.
//   00-BF  note: high nibble = pitch, low nibble = length in units - 1
//   C0-CF  rest     D0-DF  instrument     E0-EF  settings     F0-FF  flow
Go Engine::music_events() {
    for (;;) {
        if (x == 5) {
            Go go = drum_events();
            if (go != Go::Music) return go;
            continue;
        }
        uint8_t b = cur();
        if (b != 0xFF && (ch(kFlags2) & kFlags2EnvelopeNext)) {
            read_envelope_id();   // loc_8408
            continue;
        }
        if ((b & 0xF0) < 0xC0) return note();
        uint8_t n = b & 0x0F;
        Go go;
        switch (b & 0x30) {   // tbl_8703
        case 0x00: go = rest(n); break;
        case 0x10: go = instrument(n); break;
        case 0x20: go = e_command(n); break;
        default: go = flow_command(n); break;
        }
        if (go != Go::Music) return go;
    }
}

// loc_8037: channel 5. D0-DF set the length unit; other bytes below F0 are
// hits: high nibble = drum (tbl_8078_sounds), low nibble = length.
Go Engine::drum_events() {
    for (;;) {
        uint8_t b = cur();
        if ((b & 0xF0) == 0xF0) return flow_command(b & 0x0F);
        if ((b & 0xF0) != 0xD0) break;
        ch(kNoteLength) = b & 0x0F;
        y++;
    }
    set_duration(cur() & 0x0F);
    uint16_t next = uint16_t(stream() + uint8_t(y + 1));   // sub_86C6
    ch(kPtrLo) = uint8_t(next);
    ch(kPtrHi) = next >> 8;
    return drum_hit();
}

// loc_8058.
Go Engine::drum_hit() {
    uint8_t drum = cur() >> 4;
    if (drum == 0x0C) {   // silent
        map(kBankSound);
        return Go::Done;
    }
    if (m.tweaks.famicom_music) {   // (the soundtrack has its own drums)
        map(kBankSound);
        return Go::Done;
    }
    uint8_t id = m.read(uint16_t(kTblDrumSounds + drum));
    if (id >= kFirstDmc) {
        map(kBankSound);
        play_dmc(id);
        return Go::Done;
    }
    game::play_sound(m, id);   // sub_0x03E26F_play_sound, the kernel's sound call
    map(kBankSound);
    return Go::Done;
}

// loc_812C.
Go Engine::note() {
    uint8_t units = cur() & 0x0F;
    set_duration(units);
    if (x == 2) return triangle_note(units);
    ch(kFlags2) &= uint8_t(~kFlags2AltDuty);   // sub_80AC
    if (ch(kReleaseMode) & 0x01) ch(kFlags2) |= kFlags2AltDuty;
    if (ch(kEnvelopeId) & 0x80) {
        // loc_8084: the instrument volume, held, then counted down.
        ch(kEnvTimer) = 1;
        map(kBankSound);   // sub_0x03E1DE
        set_volume(x, ch(kVolumeBase));
        map(data_bank());
        ch(kEnvIndex) = ch(kEnvelopeId) & 0x0F;
        ch(kFlags) = uint8_t((ch(kFlags) & 0xBB) | 0x02);
        ch(kFlags2) &= uint8_t(~kFlags2AltDuty);
    } else {
        ch(kVolumeDecay) = 0;
        ch(kEnvIndex) = 0;
        ch(kEnvLoopStart) = 0;
        ch(kEnvLoopCount) = 0;
        ch(kEnvTimer) = 1;
        map(kBankSound);   // sub_0x03E1EE
        envelope_step();
        map(data_bank());
        ch(kFlags) &= 0xB9;
        ch(kFlags2) &= uint8_t(~kFlags2AltDuty);
    }
    return pitch();
}

// loc_8166: the note's period: tbl_8723 at pitch + transpose, one octave
// down per kOctave step below 5.
Go Engine::pitch() {
    uint8_t note = (cur() & 0xF0) >> 3;   // table offset
    uint8_t transpose = ch(kTranspose);
    uint16_t period;
    if (!(transpose & 0x80)) {
        period = word(uint16_t(kTblPeriods + uint8_t(note + transpose)));
    } else {   // loc_80C3
        uint8_t down = transpose & 0x7F;
        if (note >= down)
            period = word(uint16_t(kTblPeriods + uint8_t(note - down)));
        else
            period = word(uint16_t(kTblLowPeriods + uint8_t(note - down - 0xE8)));
    }
    for (uint8_t octave = ch(kOctave); octave != 5; octave++) period >>= 1;
    set_period_work(period);
    ch(kPeriodLo) = uint8_t(period);
    ch(kPeriodHi) = period >> 8;
    if (x != 2) {
        if (!(ch(kEchoMode) & 0x80)) record_echo();
        if ((ch(kFlags2) & kFlags2Vibrato) && ch(kVibratoDelay) == 0) {
            map(kBankSound);   // sub_0x03E1FC
            vibrato_step();
            map(data_bank());
        }
    }
    set_period();
    return advance_and_finish();
}

// bra_80E1.
Go Engine::triangle_note(uint8_t units) {
    set_triangle_linear(units);
    if (ch(kFlags2) & kFlags2EnvelopeNext) return Go::Done;   // as the original; never happens
    return pitch();
}

// sub_80E5: $4008 = (kVolumeBase + 1) x (units + 1), $90 if that reaches $80.
// kVolumeBase $80-$FF gives value - $80; 0 gives $90.
void Engine::set_triangle_linear(uint8_t units) {
    uint8_t count = uint8_t(units + 1);
    ram(kTriangleTicks) = 0;
    uint8_t v = ram(kVolumeBase + 2);
    uint8_t linear;
    if (v == 0) {
        linear = 0x90;
    } else if (v >= 0x80) {
        linear = uint8_t(v - 0x80);
    } else {
        uint8_t step = uint8_t(v + 1);
        linear = step;
        for (;;) {
            if (--count == 0) {
                if (linear >= 0x80) linear = 0x90;
                break;
            }
            if (linear + step > 0xFF) {
                linear = 0x90;
                break;
            }
            linear = uint8_t(linear + step);
        }
    }
    m.write(0x4008, linear);
    ram(kTriangleLinear) = linear;
}

// ofs_060_833A: C0-CF.
Go Engine::rest(uint8_t units) {
    set_duration(units);
    if (x == 2) {
        m.write(0x4008, 0);   // sub_867C
        map(kBankSound);
    } else {
        write_reg(x, 0, 0x30);
    }
    ch(kFlags) |= kFlagRest;
    return advance_and_finish();
}

// ofs_060_8363: D0-DF: length unit, then $dv (duty bits, volume), envelope
// id, and $rp (fade rate, release point). Triangle: length unit, then the
// linear setting.
Go Engine::instrument(uint8_t length) {
    ch(kNoteLength) = length;
    y++;
    uint8_t b = cur();
    if (x == 2) {
        ram(kVolumeBase + 2) = b;
        y++;
        return Go::Music;
    }
    ch(kDutyBits) = b & 0xF0;
    ch(kVolumeBase) = b & 0x0F;
    y++;
    uint8_t envelope = cur();
    ch(kEnvelopeId) = envelope;
    ch(kVolumeCut) = (envelope & 0x80) ? 0 : ch(kVolumeBase);
    y++;
    read_release();
    return Go::Music;
}

// loc_838C.
void Engine::read_release() {
    uint8_t b = cur();
    ch(kReleasePoint) = b & 0x0F;
    ch(kFadeRate) = b >> 4;
    y++;
}

// loc_8408 / ofs_061_8434: tbl_8420 only covers bytes 00-9F.
void Engine::read_envelope_id() {
    uint8_t b = cur();
    if (b >= 0xA0) throw std::runtime_error("sound engine: envelope id >= $A0 has no handler in tbl_8420");
    ch(kEnvelopeId) = b;
    ch(kFlags2) &= uint8_t(~kFlags2EnvelopeNext);
    y++;
}

// ofs_060_83A7: E0-EF.
//   E0-E5 octave        E6 nn length unit     E7 nn envelope    E8 $rp release
//   E9 nn alt duty      EA nn transpose       EB nn $dd vibrato EC n echo
//   ED nn detune        EE nn tempo divider
Go Engine::e_command(uint8_t n) {
    ch(kFlags2) &= uint8_t(~kFlags2EnvelopeNext);
    if (n < 6) {
        ch(kOctave) = n;
        y++;
        return Go::Music;
    }
    switch (n) {
    case 0x6:
        y++;
        ch(kNoteLength) = cur();
        if (ch(kFlags2) & kFlags2EnvelopeNext) ch(kNoteLength) &= 0x0F;   // never: just cleared
        y++;
        return Go::Music;
    case 0x7:
        y++;
        ch(kFlags2) |= kFlags2EnvelopeNext;
        read_envelope_id();
        return Go::Music;
    case 0x8:
        y++;
        read_release();
        return Go::Music;
    case 0x9: {   // 00: off; $d0: duty bits; else alternate duty mode
        y++;
        uint8_t b = cur();
        if (b == 0) {
            ch(kFlags2) &= uint8_t(~kFlags2AltDuty);
            ch(kReleaseMode) = 0;
        } else if ((b & 0x0F) == 0) {
            ch(kDutyBits) = b;
        } else {
            ch(kReleaseMode) = b;
            ch(kFlags2) |= kFlags2AltDuty;
        }
        y++;
        return Go::Music;
    }
    case 0xA: {   // semitones; bit 7: down
        y++;
        uint8_t b = cur();
        ch(kTranspose) = (b & 0x80) ? uint8_t(b << 1 | 0x80) : uint8_t(b << 1);
        y++;
        return Go::Music;
    }
    case 0xB: {   // vibrato table + $50, then $dD: delay in length units, depth
        y++;
        uint8_t id = cur();
        if (id == 0) {
            ch(kFlags2) &= uint8_t(~kFlags2Vibrato);
            y++;
            return Go::Music;
        }
        ch(kVibratoId) = uint8_t(id - 0x50);
        ch(kFlags2) |= kFlags2Vibrato;
        y++;
        uint8_t b = cur();
        uint8_t units = b >> 4;
        uint8_t delay = 0;
        if (units != 0) {
            // As the original: one CLC, so carries add up between steps.
            delay = ch(kNoteLength);
            unsigned carry = 0;
            for (uint8_t i = uint8_t(units - 1); i != 0; i--) {
                unsigned sum = delay + ch(kNoteLength) + carry;
                delay = uint8_t(sum);
                carry = sum >> 8;
            }
        }
        ch(kVibratoDelay) = delay;
        ch(kVibratoDepth) = b & 0x0F;
        y++;
        return Go::Music;
    }
    case 0xC: {   // 0: off; 1-3: delay; 4+: delay - 3 at double spacing
        y++;
        uint8_t b = cur();
        if (ch(kFlags2) & kFlags2EnvelopeNext) b &= 0x0F;   // never: just cleared
        if (b == 0) {
            ch(kEchoMode) = 0x80;
        } else {
            if (b >= 4) b = uint8_t((b - 3) | 0x10);
            ch(kEchoMode) = b | 0x40;
            ch(kEchoWrite) = 0;
        }
        y++;
        return Go::Music;
    }
    case 0xE:
        y++;
        ram(kTickDivider) = cur();
        y++;
        return Go::Music;
    default:   // ED (and the unused EF): ofs_058_850D
        y++;
        ch(kDetune) = cur();
        y++;
        return Go::Dispatch;
    }
}

// loc_85A3: F0-FF.
//   F0-FA, FC  volume cut = low nibble (triangle: a note one octave up)
//   FB         loop start           FD aa aa  call; FD again: return
//   FE n       repeat from FB until done n times; FE FF aa aa: jump
//   FF         end of the channel
Go Engine::flow_command(uint8_t n) {
    switch (n) {
    case 0xB: {
        y++;
        uint16_t here = uint16_t(stream() + y);
        ch(kLoopLo) = uint8_t(here);
        ch(kLoopHi) = here >> 8;
        ch(kFlags) |= kFlagLooping;
        return Go::Dispatch;
    }
    case 0xD: return call_or_return();
    case 0xE: return jump_or_loop();
    case 0xF: return end_channel();
    default:
        ch(kVolumeCut) = cur() & 0x0F;
        if (x == 2) return triangle_slide();
        y++;
        return Go::Music;
    }
}

// bra_8533_FE.
Go Engine::jump_or_loop() {
    y++;
    uint8_t count = cur();
    if (count == 0xFF) {
        y++;
        uint8_t lo = cur();
        ch(kPtrLo) = lo;
        y++;
        uint8_t hi = cur();
        ch(kPtrHi) = hi;
        set_stream(uint16_t(hi << 8 | lo));
        y = 0;
        return continue_by_format();
    }
    ch(kLoopCount)++;
    if (count == ch(kLoopCount)) return loop_done();
    if (count > ch(kLoopCount)) {
        ch(kPtrLo) = ch(kLoopLo);
        ch(kPtrHi) = ch(kLoopHi);
    }
    return restart_at_saved_position();
}

// loc_8566.
Go Engine::restart_at_saved_position() {
    y = 0;
    set_stream(ch(kPtrLo) | ch(kPtrHi) << 8);
    if (ch(kPtrHi) != 0) return continue_by_format();
    return loop_done();   // as the original; streams are never in page 0
}

// bra_8574: the loop is over; continue after the FE.
Go Engine::loop_done() {
    ch(kLoopCount) = 0;
    ch(kFlags) &= uint8_t(~kFlagLooping);
    set_stream(uint16_t(stream() + uint8_t(y + 1)));
    y = 0;
    if (!(ch(kFlags) & kFlagEffectFormat)) return Go::Music;
    ch(kFlags) &= 0xFB;
    return Go::Effect;
}

// bra_8550.
Go Engine::continue_by_format() {
    return (ch(kFlags) & kFlagEffectFormat) ? Go::Effect : Go::Music;
}

// bra_860F_FD.
Go Engine::call_or_return() {
    if (ch(kFlags) & kFlagInCall) {   // loc_8637
        set_stream(ch(kReturnLo) | ch(kReturnHi) << 8);
        ch(kFlags) &= uint8_t(~kFlagInCall);
        y = 0;
        return Go::Dispatch;
    }
    y++;
    ch(kPtrLo) = cur();
    y++;
    ch(kPtrHi) = cur();
    y++;
    uint16_t ret = uint16_t(stream() + y);
    ch(kReturnLo) = uint8_t(ret);
    ch(kReturnHi) = ret >> 8;
    y = 0;
    ch(kFlags) |= kFlagInCall;
    return restart_at_saved_position();
}

// loc_864E_FF: silences the channel (tbl_86F5). An effect on channel 3/4
// hands its pulse back to the music.
Go Engine::end_channel() {
    ch(kSoundId) = 0;
    switch (x) {
    case 2:
        m.write(0x4008, 0x00);
        break;
    case 3:
    case 4: {
        uint8_t reg = ram(kApuReg);
        m.write(uint16_t(0x4000 + reg), 0x30);
        m.write(uint16_t(0x4001 + reg), 0x7F);
        ch(kFlags) &= 0xF9;
        ch(kDetune) = 0;
        if (ch(kSoundId, uint8_t(x - 3)) != 0) {
            map(kBankSound);   // sub_0x03E21C
            restore_music_channel(uint8_t(x - 3), ram(kApuReg));
            map(data_bank());
        }
        break;
    }
    case 5:
        m.write(0x400C, 0x30);
        break;
    default:   // 0, 1, 6
        write_reg(x, 0, 0x30);
        break;
    }
    map(kBankSound);
    return Go::Done;
}

// bra_85DD_channel_02: a triangle note one octave above the current one.
Go Engine::triangle_slide() {
    ch(kFlags2) |= kFlags2EnvelopeNext;   // makes sub_80E5 return here
    uint8_t units = cur() & 0x0F;
    set_duration(units);
    set_triangle_linear(units);
    set_period_work(uint16_t((ch(kPeriodLo) | ch(kPeriodHi) << 8) >> 1));
    write_period(true);
    ch(kFlags2) &= uint8_t(~kFlags2EnvelopeNext);
    return advance_and_finish();
}

// loc_86D6: the stream continues after the current byte next time.
Go Engine::advance_and_finish() {
    y++;
    uint16_t next = uint16_t(stream() + y);
    ch(kPtrLo) = uint8_t(next);
    ch(kPtrHi) = next >> 8;
    map(kBankSound);
    return Go::Done;
}

// loc_8DDE: the effect reader.
//   01-0F n, dd, ss  length unit, duty bits, sweep (88: off; channel 6: no
//                    sweep byte)
//   00, 10-E5, F0-FA note: high nibble = volume, low nibble = period high,
//                    then the period low byte unless the note byte is 00
//                    (channel 6: the low nibble is the noise period)
//   E6 nn length unit   E7 fixed pitch   E8 nn volume cut   EA nn sweep
//   ED nn detune        FB-FF flow commands
Go Engine::effect_events() {
    for (;;) {
        uint8_t b = cur();
        uint8_t a = b;
        if (b >= 0xF0) {
            if ((b & 0x0F) >= 0x0B) return flow_command(b & 0x0F);
        } else if (b >= 0xE6 && x != 6) {
            switch (b & 0x0F) {   // tbl_8DCA
            case 0x6:
                y++;
                ch(kNoteLength) = cur();
                y++;
                continue;
            case 0x7:
                ch(kFlags) |= 0x02;
                y++;
                continue;
            case 0x8:
                y++;
                ch(kVolumeCut) = cur();
                y++;
                continue;
            case 0x9:   // unused
                y++;
                ch(kDutyBits) = cur();
                if (cur() != 0) {
                    y++;
                    continue;
                }
                [[fallthrough]];
            case 0xA:
                y++;
                sweep_write(cur());
                continue;
            case 0xF:   // unused
                ch(kFlags) &= 0xF9;
                if (ch(kFlags) == 0) {
                    y++;
                    continue;
                }
                a = ch(kFlags);
                break;
            default:   // ED (EB, EC, EE unused): ofs_038_inc_850D
                y++;
                ch(kDetune) = cur();
                y++;
                return Go::Dispatch;
            }
        }
        // loc_8E49
        if ((a & 0xF0) != 0 || (cur() & 0x0F) == 0) return effect_note();
        if (m.short_effect != 0 && ch(kSoundId) == m.short_effect && ++m.short_effect_parts >= 2) {
            m.short_effect = 0;   // (cut_after_first_part)
            return end_channel();
        }
        ch(kNoteLength) = cur() & 0x0F;
        ch(kFlags) &= 0xF9;
        y++;
        if (x == 6) {   // loc_8EB3: the byte is read again as an event
            ch(kDutyBits) = 0x30;
            continue;
        }
        ch(kDutyBits) = cur();
        y++;
        uint8_t sweep = cur();
        if (sweep == 0x88) {
            ch(kFlags) &= uint8_t(~kFlagSweep);
            sweep = 0x7F;
        } else {
            ch(kFlags) |= kFlagSweep;
        }
        sweep_write(sweep);
    }
}

// loc_8E8E: $4001 / $4005 sweep.
void Engine::sweep_write(uint8_t v) {
    if (x == 3) ram(kUnused190) = v;
    write_reg(x, 1, v);
    y++;
}

// loc_8EBB.
Go Engine::effect_note() {
    if (x == 6 && cur() == 0x10) y++;
    ch(kDuration) = ch(kNoteLength);
    uint8_t volume = cur() >> 4;
    ch(kVolumeBase) = volume;
    uint8_t value;
    if (x == 6)
        value = volume | ch(kDutyBits);
    else if (!(ch(kDutyBits) & 0x10))   // envelope mode: duty bits only
        value = ch(kDutyBits);
    else
        value = uint8_t((volume > ch(kVolumeCut) ? volume - ch(kVolumeCut) : 1) | ch(kDutyBits));
    write_reg(x, 0, value);
    if (!(ch(kFlags) & 0x02)) {
        uint8_t lo = cur() & 0x0F;
        if (x != 6) {
            ram(kPeriodWorkHi) = lo;
            if (cur() != 0) {
                y++;
                lo = cur();
            }
        }
        ram(kPeriodWorkLo) = lo;
        set_period();
    }
    return advance_and_finish();
}

}  // namespace

// (Machine::sound_listener hears each call: the Famicom sound option.)
void play(Machine& m, uint8_t id) {
    Engine e(m);
    e.play(id);
    m.cpu.c = e.carry;
    if (m.sound_listener) m.sound_listener->play(id);
}

void update(Machine& m) {
    Engine(m).update();
    if (m.sound_listener) m.sound_listener->update(m.ram[ram_pause_flag]);
}

void stop(Machine& m) {
    Engine e(m);
    e.stop();
    if (m.sound_listener) m.sound_listener->stop();
}

void silence(Machine& m) {
    Engine(m).silence();
    if (m.sound_listener) m.sound_listener->silence();
}

void cut_after_first_part(Machine& m, uint8_t id) {
    m.short_effect = id;
    m.short_effect_parts = 0;
    if (m.sound_listener) m.sound_listener->cut_after_first_part(id);
}

MusicState music_state(const Machine& m) {
    MusicState s;
    for (int c = 0; c < 3; c++)
        if (m.ram[kSoundId + c] >= kFirstMusic && m.ram[kSoundId + c] < kFirstDmc) {
            s.id = m.ram[kSoundId + c];
            break;
        }
    s.paused = m.ram[kPauseState] != 0;
    s.muted = m.ram[kMusicMuted] != 0;
    s.fade = m.ram[kMasterCut];
    return s;
}

}  // namespace game::sound
