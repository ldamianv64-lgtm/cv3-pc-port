#include "platform/music.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <unordered_map>

#include "dr_mp3.h"
#include "game/kernel.h"
#include "game/sound.h"

namespace {

// The NES music ids (con_music_*) and the soundtrack album's track numbers.
struct TrackOf {
    uint8_t id;
    int track;
};
constexpr TrackOf kTracks[] = {
    {0x4E, 27},   // death: Player Lose a Life
    {0x4F, 3},    // Beginning (Block 1)
    {0x50, 8},    // Mad Forest
    {0x51, 11},   // Stream
    {0x52, 12},   // Dead Beat
    {0x53, 7},    // Clockwork
    {0x54, 14},   // Aquarius
    {0x55, 10},   // Rising
    {0x56, 9},    // Anxiety
    {0x57, 13},   // Nightmare
    {0x58, 15},   // Demon Seed
    {0x59, 9},    // Anxiety (a copy)
    {0x5A, 14},   // Aquarius (a copy)
    {0x5B, 16},   // Deja Vu
    {0x5C, 17},   // Riddle
    {0x6A, 18},   // Pressure (first: id_of() picks the NES song whose loop guides the file's)
    {0x5D, 18},   // Pressure (a copy)
    {0x5E, 19},   // Overture
    {0x5F, 4},    // Boss Fight
    {0x60, 20},   // Big Battle 1
    {0x61, 21},   // Big Battle 2
    {0x62, 24},   // Epitaph (name and password)
    {0x63, 5},    // Stage Clear
    {0x64, 22},   // All Clear
    {0x65, 28},   // Game Over
    {0x66, 1},    // Prelude
    {0x67, 2},    // Prayer
    {0x68, 25},   // Evergreen (ending)
    {0x69, 26},   // Flashback (staff roll)
    {0x6B, 23},   // Encounter
    {0x6C, 6},    // Destiny
};

int track_of(uint8_t id) {
    for (const TrackOf& t : kTracks)
        if (t.id == id) return t.track;
    return 0;
}
uint8_t id_of(int track) {
    for (const TrackOf& t : kTracks)
        if (t.track == track) return t.id;
    return 0;
}

constexpr double kNesFrameRate = 60.0988;
constexpr float kGain = 1.1f;         // about as loud as the NES music
constexpr float kKnee = 0.8f;         // louder sums are compressed
constexpr int kCrossfade = 1024;      // samples mixed across a loop's jump
constexpr int kStopFrames = 6;        // a looping track fades out over this many frames when its music stops

// --- Finding the loop ------------------------------------------------------------

using Complex = std::complex<double>;

void fft(std::vector<Complex>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        double angle = -2 * 3.14159265358979 / double(len);
        Complex step(std::cos(angle), std::sin(angle));
        for (size_t i = 0; i < n; i += len) {
            Complex w(1);
            for (size_t j = 0; j < len / 2; j++) {
                Complex u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= step;
            }
        }
    }
}

// Where the file `pcm` (mono, `rate` Hz) loops, if it ends in a fade-out:
// it is compared with itself, `L` earlier, by the loudness of 40 frequency
// bands every 1024 samples (which, unlike the waveform, does not depend on
// the oscillators' phases or the noise channel's state). The repeat lengths
// that match well over the 10 s before an anchor 25 s before the end, and
// back to the song's start or over a whole loop, are candidates; the NES
// loop length (seconds, 0 if unknown) picks one, else the best match.
FamicomMusic::Loop find_loop(const std::vector<float>& pcm, double rate, double nes_seconds,
                             const std::atomic<bool>& cancel) {
    FamicomMusic::Loop loop;
    const size_t n = pcm.size();
    const double seconds = double(n) / rate;
    auto power_db = [&](double t0, double t1) {
        size_t i0 = size_t(std::max(0.0, t0) * rate), i1 = std::min(size_t(t1 * rate), n);
        double s = 0;
        for (size_t i = i0; i < i1; i++) s += double(pcm[i]) * pcm[i];
        return 10 * std::log10(s / double(i1 - i0 + 1) + 1e-12);
    };
    if (seconds < 60 || power_db(seconds - 5, seconds) > power_db(seconds - 40, seconds - 20) - 15) return loop;

    constexpr int N = 2048, H = 1024, kBands = 40;
    const size_t frames = (n - N) / H;
    std::vector<float> f(frames * kBands);
    std::vector<int> band_of(N / 2, -1);
    for (int k = 1; k < N / 2; k++) {
        double hz = k * rate / N;
        if (hz >= 80 && hz < 10000) band_of[size_t(k)] = int(std::log(hz / 80) / std::log(10000.0 / 80) * kBands);
    }
    std::vector<double> window(N);
    for (int i = 0; i < N; i++) window[size_t(i)] = 0.5 - 0.5 * std::cos(2 * 3.14159265358979 * i / N);
    std::vector<Complex> a(N);
    for (size_t fr = 0; fr < frames; fr++) {
        if (cancel) return loop;
        for (int i = 0; i < N; i++) a[size_t(i)] = Complex(pcm[fr * H + size_t(i)] * window[size_t(i)], 0);
        fft(a);
        double e[kBands] = {};
        for (int k = 1; k < N / 2; k++)
            if (band_of[size_t(k)] >= 0) e[band_of[size_t(k)]] += std::norm(a[size_t(k)]);
        for (int b = 0; b < kBands; b++) f[fr * kBands + size_t(b)] = float(10 * std::log10(e[b] + 1e-6));
    }
    auto dist = [&](size_t t, size_t u) {
        double d = 0;
        for (int b = 0; b < kBands; b++) d += std::fabs(f[t * kBands + size_t(b)] - f[u * kBands + size_t(b)]);
        return d / kBands;
    };
    const size_t anchor = size_t((seconds - 25) * rate / H), W = size_t(10 * rate / H), Lmin = size_t(4 * rate / H);
    if (anchor < W + Lmin + 2) return loop;
    std::vector<double> dl(anchor, 1e9);
    double best = 1e9;
    size_t best_L = 0;
    for (size_t L = Lmin; L + W <= anchor; L++) {
        if (cancel) return loop;
        double d = 0;
        for (size_t t = anchor - W; t < anchor; t++) d += dist(t, t - L);
        dl[L] = d / double(W);
        if (dl[L] < best) {
            best = dl[L];
            best_L = L;
        }
    }
    // How far back from the anchor the repeat at L holds.
    auto repeat_start = [&](size_t L) {
        size_t s = anchor - L;
        while (s > 0) {
            size_t k = std::min<size_t>(s, 43);
            double d = 0;
            for (size_t t = s - k; t < s; t++) d += dist(t, t + L);
            if (d / double(k) > dl[L] + 2.5) break;
            s -= std::min<size_t>(s, 21);
        }
        return s;
    };
    const size_t intro_max = size_t(20 * rate / H), span_min = size_t(30 * rate / H);
    size_t pick = 0;
    double pick_error = 1;
    for (size_t L = Lmin + 1; L + W <= anchor; L++) {
        if (!(dl[L] <= dl[L - 1] && dl[L] <= dl[L + 1] && dl[L] < best + 1.5)) continue;
        size_t s = repeat_start(L);
        if (!(s <= intro_max || (s + 2 * L <= anchor && anchor - L - s >= span_min))) continue;   // a phrase, not the song
        if (nes_seconds > 0) {
            double l = double(L) * H / rate;
            for (int k = 1; k <= 4; k++) {
                double error = std::fabs(l - k * nes_seconds) / (k * nes_seconds);
                if (error < 0.03 && error < pick_error) {
                    pick = L;
                    pick_error = error;
                }
            }
        }
    }
    if (!pick) pick = best_L;

    // To the sample: the loudness every 32 samples, over the 6 s before the
    // anchor, compared at offsets within a feature step.
    const size_t end = anchor * H;
    const size_t span = size_t(6 * rate);
    auto envelope = [&](size_t at) {
        double s = 0;
        for (size_t i = at; i < at + 32; i++) s += double(pcm[i]) * pcm[i];
        return s;
    };
    size_t best_shift = pick * H;
    double best_d = 1e300;
    for (long off = -H; off <= H; off += 4) {
        size_t L = size_t(long(pick * H) + off);
        if (L + span > end) continue;
        double d = 0;
        for (size_t t = end - span; t < end; t += 32) {
            double v = envelope(t) - envelope(t - L);
            d += v * v;
        }
        if (d < best_d) {
            best_d = d;
            best_shift = L;
        }
    }
    loop.loops = true;
    loop.end = int64_t(end);
    loop.start = int64_t(end - best_shift);
    return loop;
}

}  // namespace

// --- The NES song's loop --------------------------------------------------------------

bool FamicomMusic::nes_loop(const Rom& rom, uint8_t id, int& intro, int& length) {
    auto sim = std::make_unique<Machine>(rom);
    sim->write(0x5100, 2);      // the PRG layout the reset code sets: 16 KB, 8 KB, 8 KB
    sim->write(0x5117, 0xFF);
    game::play_sound(*sim, id);
    std::unordered_map<uint64_t, int> seen;
    // The engine's RAM, but the DPCM bookkeeping (it follows the APU, which
    // does not run here).
    static const std::pair<uint16_t, uint16_t> kRanges[] = {{0x100, 0x192}, {0x193, 0x196}, {0x3C0, 0x3E4}, {0x6A0, 0x6C8}};
    for (int t = 0; t < 60 * 600; t++) {
        game::update_sound_engine(*sim);
        if (game::sound::music_state(*sim).id != id) return false;
        uint64_t h = 1469598103934665603ull;
        for (auto [a, b] : kRanges)
            for (uint16_t i = a; i < b; i++) h = (h ^ sim->ram[i]) * 1099511628211ull;
        auto [it, inserted] = seen.emplace(h, t);
        if (!inserted) {
            intro = it->second;
            length = t - it->second;
            return true;
        }
    }
    return false;
}

// --- Tracks ---------------------------------------------------------------------------

// The file decoded in full and its loop, made by a background thread.
struct FamicomMusic::Analysis {
    std::string path;
    const Rom* rom = nullptr;
    uint8_t id = 0;
    std::atomic<bool> cancel{false}, ready{false}, finished{false};
    std::vector<float> pcm;   // mono
    Loop loop;

    static int run(void* data) {
        auto* holder = static_cast<std::shared_ptr<Analysis>*>(data);
        std::shared_ptr<Analysis> self = *holder;
        delete holder;
        work(self);
        self->finished = true;
        return 0;
    }

    static void work(const std::shared_ptr<Analysis>& self) {
        int intro = 0, length = 0;
        double nes_seconds = nes_loop(*self->rom, self->id, intro, length) ? length / kNesFrameRate : 0;
        drmp3 mp3;
        if (!drmp3_init_file(&mp3, self->path.c_str(), nullptr)) return;
        const unsigned ch = mp3.channels;
        std::vector<float> chunk(4096 * ch);
        std::vector<float> pcm;
        for (;;) {
            if (self->cancel) {
                drmp3_uninit(&mp3);
                return;
            }
            drmp3_uint64 got = drmp3_read_pcm_frames_f32(&mp3, 4096, chunk.data());
            if (!got) break;
            for (drmp3_uint64 i = 0; i < got; i++) {
                float s = 0;
                for (unsigned c = 0; c < ch; c++) s += chunk[i * ch + c];
                pcm.push_back(s / float(ch));
            }
        }
        double rate = mp3.sampleRate;
        drmp3_uninit(&mp3);
        self->loop = find_loop(pcm, rate, nes_seconds, self->cancel);
        self->pcm = std::move(pcm);
        self->ready = true;
    }
};

// A track playing: streamed from the file until the analysis has it whole.
struct FamicomMusic::Track {
    drmp3 mp3{};
    bool open = false;
    unsigned channels = 1;
    double rate = 44100;
    std::shared_ptr<Analysis> analysis;
    std::vector<float> chunk, streamed;   // decoded, not yet played (mono)
    size_t streamed_at = 0;
    int64_t pos = 0;                      // file frame of the next sample
    bool ended = false;
    float prev = 0, next = 0;             // samples around the resampling position
    double frac = 1;                      // position between them (>= 1: fetch)

    ~Track() {
        if (open) drmp3_uninit(&mp3);
        if (analysis) analysis->cancel = true;
    }

    // The file's next sample (mono), looping where the analysis says.
    float source() {
        if (analysis && analysis->ready) {
            if (open) {
                drmp3_uninit(&mp3);
                open = false;
            }
            const std::vector<float>& pcm = analysis->pcm;
            const Loop& loop = analysis->loop;
            if (loop.loops && pos >= loop.end) pos = loop.start;
            if (pos >= int64_t(pcm.size())) {
                ended = true;
                return 0;
            }
            float s = pcm[size_t(pos)];
            if (loop.loops && pos >= loop.end - kCrossfade) {   // into the loop's start
                float a = float(pos - (loop.end - kCrossfade)) / kCrossfade;
                s = s * (1 - a) + pcm[size_t(pos - (loop.end - loop.start))] * a;
            }
            pos++;
            return s;
        }
        if (streamed_at >= streamed.size()) {
            streamed.clear();
            streamed_at = 0;
            drmp3_uint64 got = open ? drmp3_read_pcm_frames_f32(&mp3, 1152, chunk.data()) : 0;
            if (!got) {
                ended = !analysis;   // (else wait for it: silence meanwhile)
                return 0;
            }
            for (drmp3_uint64 i = 0; i < got; i++) {
                float s = 0;
                for (unsigned c = 0; c < channels; c++) s += chunk[i * channels + c];
                streamed.push_back(s / float(channels));
            }
        }
        pos++;
        return streamed[streamed_at++];
    }

    // One output sample at `out_rate`.
    float sample(double out_rate) {
        while (frac >= 1) {
            prev = next;
            next = source();
            frac -= 1;
        }
        float s = prev + (next - prev) * float(frac);
        frac += rate / out_rate;
        return s;
    }
};

FamicomMusic::FamicomMusic(const Rom& rom) : rom_(rom) {}
// The analyses still running are cancelled and waited for (they read the ROM).
FamicomMusic::~FamicomMusic() {
    track_.reset();
    for (auto& [thread, analysis] : threads_) {
        analysis->cancel = true;
        SDL_WaitThread(thread, nullptr);
    }
}

int FamicomMusic::open(const std::string& dir) {
    found_ = 0;
    for (std::string& f : files_) f.clear();
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        std::string name = entry.path().filename().string();
        if (name.size() < 7 || name[2] != '-' || !std::isdigit(uint8_t(name[0])) || !std::isdigit(uint8_t(name[1])))
            continue;
        std::string ext = name.substr(name.size() - 4);
        for (char& c : ext) c = char(std::tolower(uint8_t(c)));
        if (ext != ".mp3") continue;
        int no = (name[0] - '0') * 10 + (name[1] - '0');
        if (no < 1 || no >= 32 || !id_of(no) || !files_[no].empty()) continue;
        files_[no] = entry.path().string();
        found_++;
    }
    return found_;
}

void FamicomMusic::start(int no) {
    track_.reset();
    track_no_ = 0;
    if (no <= 0 || files_[no].empty()) return;
    auto t = std::make_unique<Track>();
    if (!drmp3_init_file(&t->mp3, files_[no].c_str(), nullptr)) {
        std::fprintf(stderr, "cv3: cannot play %s\n", files_[no].c_str());
        return;
    }
    t->open = true;
    t->channels = t->mp3.channels;
    t->rate = t->mp3.sampleRate;
    t->chunk.resize(1152 * t->channels);
    t->analysis = std::make_shared<Analysis>();
    t->analysis->path = files_[no];
    t->analysis->rom = &rom_;
    t->analysis->id = id_of(no);
    for (size_t i = 0; i < threads_.size();) {   // (the finished ones)
        if (threads_[i].second->finished) {
            SDL_WaitThread(threads_[i].first, nullptr);
            threads_.erase(threads_.begin() + long(i));
        } else {
            i++;
        }
    }
    auto* holder = new std::shared_ptr<Analysis>(t->analysis);
    if (SDL_Thread* th = SDL_CreateThread(&Analysis::run, "cv3 music", holder)) {
        threads_.emplace_back(th, t->analysis);
    } else {
        delete holder;
        t->analysis.reset();   // play it once, streamed
    }
    track_ = std::move(t);
    track_no_ = no;
    fade_ = 1;
    fading_out_ = false;
}

void FamicomMusic::stop() {
    track_.reset();
    track_no_ = 0;
    last_id_ = 0;
}

void FamicomMusic::frame(const Machine& m, std::vector<int16_t>& audio, int rate) {
    const game::sound::MusicState s = game::sound::music_state(m);
    if (s.id != last_id_) {
        if (s.id) {
            start(track_of(s.id));
        } else if (track_ && track_->analysis && (!track_->analysis->ready || track_->analysis->loop.loops)) {
            fading_out_ = true;   // a song stopped (a jingle plays on)
        }
        last_id_ = s.id;
    }
    if (!track_ || s.paused) return;
    float gain = kGain * (s.muted ? 0.0f : 1.0f) * std::max(0.0f, 1.0f - float(s.fade) / 12.0f);
    const float fade_step = 1.0f / float(kStopFrames * audio.size() + 1);
    for (int16_t& out : audio) {
        float v = track_->sample(rate) * gain * fade_;
        if (fading_out_) fade_ = std::max(0.0f, fade_ - fade_step);
        // Added to the effects, with a soft knee instead of clipping.
        float x = float(out) / 32768.0f + v;
        float ax = std::fabs(x);
        if (ax > kKnee) x = std::copysign(kKnee + (1 - kKnee) * std::tanh((ax - kKnee) / (1 - kKnee)), x);
        out = int16_t(std::clamp(int(std::lround(x * 32767.0f)), -32768, 32767));
    }
    if (track_->ended || (fading_out_ && fade_ <= 0)) {
        track_.reset();
        track_no_ = 0;
    }
}

void FamicomMusic::print_loops() {
    for (int no = 1; no < 32; no++) {
        uint8_t id = id_of(no);
        if (!id) continue;
        int intro = 0, length = 0;
        bool nes = nes_loop(rom_, id, intro, length);
        std::printf("track %2d (id %02X): NES %s", no, id, nes ? "" : "plays once");
        if (nes) std::printf("loop %.2f s after %.2f s", length / kNesFrameRate, intro / kNesFrameRate);
        if (files_[no].empty()) {
            std::printf(", no file\n");
            continue;
        }
        auto a = std::make_shared<Analysis>();
        a->path = files_[no];
        a->rom = &rom_;
        a->id = id;
        auto* holder = new std::shared_ptr<Analysis>(a);
        Analysis::run(holder);
        double r = a->pcm.empty() ? 1 : 44100;
        if (a->loop.loops)
            std::printf("; file: loop %.3f s, %.3f s -> %.3f s\n", double(a->loop.end - a->loop.start) / r,
                        double(a->loop.end) / r, double(a->loop.start) / r);
        else
            std::printf("; file plays once (%.1f s)\n", double(a->pcm.size()) / r);
    }
}
