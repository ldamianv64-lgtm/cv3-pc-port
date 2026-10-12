#include "platform/menu.h"

#include <algorithm>

#include "runtime/ppu.h"

namespace {

constexpr int kFontBank = 0x41;   // 1 KB CHR bank with the digits, letters and punctuation

// The font's tile for a character (0: blank). Tiles $01-$0A are 0-9, $10-$29 A-Z.
uint8_t glyph(char c) {
    if (c >= '0' && c <= '9') return uint8_t(0x01 + (c - '0'));
    if (c >= 'A' && c <= 'Z') return uint8_t(0x10 + (c - 'A'));
    if (c >= 'a' && c <= 'z') return uint8_t(0x10 + (c - 'a'));
    switch (c) {
        case '.': return 0x0B;
        case '=': return 0x0C;
        case '-': return 0x0D;
        case '!': return 0x2A;
        case '?': return 0x2B;
        default: return 0x00;
    }
}

constexpr uint32_t kTitle = 0xFFE45C10;    // the game's orange-red
constexpr uint32_t kHeader = 0xFF9290FF;   // pale blue
constexpr uint32_t kText = 0xFFC4C4C4;
constexpr uint32_t kSelected = 0xFFFCFCFC;
constexpr uint32_t kValue = 0xFFF8B800;    // gold
constexpr uint32_t kHint = 0xFF7C7C7C;

const char* filter_label(Settings::Filter f) {
    switch (f) {
        case Settings::Filter::Sharp: return "SHARP";
        case Settings::Filter::SharpSmooth: return "SHARP SMOOTH";
        case Settings::Filter::Smooth: return "SMOOTH";
        case Settings::Filter::Scanlines: return "SCANLINES";
    }
    return "";
}

const char* aspect_label(Settings::Aspect a) {
    switch (a) {
        case Settings::Aspect::Square: return "SQUARE";
        case Settings::Aspect::Nes: return "TV 8-7";
        case Settings::Aspect::Wide4x3: return "4-3";
    }
    return "";
}

template <class E>
E cycle(E v, int dir, int count) {
    return E((int(v) + dir + count) % count);
}

const char* on_off(bool b) { return b ? "ON" : "OFF"; }

}  // namespace

Menu::Menu(const Rom& rom, Settings& settings) : settings_(settings) {
    size_t at = size_t(kFontBank) * 1024;
    if (rom.chr.size() >= at + 1024) font_.assign(rom.chr.begin() + long(at), rom.chr.begin() + long(at + 1024));
    build();
}

void Menu::open(bool starting) {
    starting_ = starting;
    open_ = true;
    page_ = starting ? Page::Main : Page::Paused;
    replacing_ = -1;
    build();
    selected_ = 0;
}

void Menu::go(Page p) {
    next_page_ = p;
    rebuild_ = true;
}

// The rows: entries with a `change` are selectable.
void Menu::build() {
    rows_.clear();
    switch (page_) {
    case Page::Main:
        rows_.push_back({"NEW GAME", nullptr, [this](int dir) {
                             if (dir == 0) go(Page::NewGame);
                             return Action::None;
                         }});
        for (int i = 0; i < 3; i++) {
            const bool used = i < int(slots_.size()) && slots_[size_t(i)].used;
            std::string text = used ? slots_[size_t(i)].text : "EMPTY";
            Row row{" SLOT " + std::to_string(i + 1), [text] { return text; }, nullptr};
            if (used)
                row.change = [this, i](int dir) {
                    if (dir != 0) return Action::None;
                    slot_ = i;
                    return Action::Load;
                };
            rows_.push_back(row);
        }
        rows_.push_back({"", nullptr, nullptr});
        rows_.push_back({"OPTIONS", nullptr, [this](int dir) {
                             if (dir == 0) go(Page::Options);
                             return Action::None;
                         }});
        break;
    case Page::NewGame:
        rows_.push_back({"NEW GAME IN", nullptr, nullptr});
        for (int i = 0; i < 3; i++) {
            const bool used = i < int(slots_.size()) && slots_[size_t(i)].used;
            std::string text = !used ? "EMPTY" : replacing_ == i ? "REPLACE?" : slots_[size_t(i)].text;
            rows_.push_back({" SLOT " + std::to_string(i + 1), [text] { return text; }, [this, i, used](int dir) {
                                 if (dir != 0) return Action::None;
                                 if (used && replacing_ != i) {   // asks first
                                     replacing_ = i;
                                     go(page_);
                                     return Action::None;
                                 }
                                 slot_ = i;
                                 return Action::NewGame;
                             }});
        }
        rows_.push_back({"", nullptr, nullptr});
        randomizer_rows();
        rows_.push_back({"", nullptr, nullptr});
        rows_.push_back({" BACK", nullptr, [this](int dir) {
                             if (dir == 0) go(Page::Main);
                             return Action::None;
                         }});
        return;
    case Page::Options:
        option_rows(true);
        rows_.push_back({"", nullptr, nullptr});
        rows_.push_back({" BACK", nullptr, [this](int dir) {
                             if (dir == 0) go(Page::Main);
                             return Action::None;
                         }});
        return;
    case Page::Paused:
        rows_.push_back({"CONTINUE", nullptr, [](int dir) { return dir == 0 ? Action::Resume : Action::None; }});
        rows_.push_back({"", nullptr, nullptr});
        option_rows(false);
        break;
    }
    rows_.push_back({"", nullptr, nullptr});
    rows_.push_back({"QUIT", nullptr, [](int dir) { return dir == 0 ? Action::Quit : Action::None; }});
}

void Menu::option_rows(bool new_game) {
    auto toggle = [](bool& b) {
        return [&b](int) {
            b = !b;
            return Action::Changed;
        };
    };
    Settings& s = settings_;
    rows_.push_back({"DISPLAY", nullptr, nullptr});
    rows_.push_back({" FILTER", [&s] { return std::string(filter_label(s.filter)); }, [&s](int dir) {
                         s.filter = cycle(s.filter, dir ? dir : 1, 4);
                         return Action::Changed;
                     }});
    rows_.push_back({" ASPECT", [&s] { return std::string(aspect_label(s.aspect)); }, [&s](int dir) {
                         s.aspect = cycle(s.aspect, dir ? dir : 1, 3);
                         return Action::Changed;
                     }});
    rows_.push_back({" WIDESCREEN", [&s] { return std::string(s.widescreen ? "16-9" : "OFF"); },
                     toggle(s.widescreen)});
    rows_.push_back({" FULLSCREEN", [&s] { return std::string(on_off(s.fullscreen)); }, toggle(s.fullscreen)});
    rows_.push_back({" SMOOTH MOVES", [&s] { return std::string(on_off(s.smooth_motion)); }, toggle(s.smooth_motion)});
    rows_.push_back({" RUN AHEAD", [&s] {
                         return std::string(s.run_ahead == 0 ? "OFF" : s.run_ahead == 1 ? "1 FRAME" : "2 FRAMES");
                     },
                     [&s](int dir) {
                         s.run_ahead = (s.run_ahead + (dir ? dir : 1) + 3) % 3;
                         return Action::Changed;
                     }});
    rows_.push_back({" MUSIC", [&s] { return std::string(s.famicom_music ? "FAMICOM" : "NES"); },
                     toggle(s.famicom_music)});
    rows_.push_back({"", nullptr, nullptr});
    rows_.push_back({"GAMEPLAY", nullptr, nullptr});
    rows_.push_back({" DIFFICULTY", [&s] { return std::string(s.modern_difficulty ? "MODERN" : "NES"); },
                     toggle(s.modern_difficulty)});
    rows_.push_back({" SPRITE LIMIT", [&s] { return std::string(s.unlimited_sprites ? "NONE" : "8 A LINE"); },
                     toggle(s.unlimited_sprites)});
    rows_.push_back({" FLICKER", [&s] { return std::string(s.no_flicker ? "NONE" : "AS NES"); },
                     toggle(s.no_flicker)});
    rows_.push_back({" AIR CONTROL", [&s] { return std::string(on_off(s.air_control)); }, toggle(s.air_control)});
    rows_.push_back({" STAIR JUMPS", [&s] { return std::string(on_off(s.stair_jumps)); }, toggle(s.stair_jumps)});
    rows_.push_back({" DOORS", [&s] { return std::string(s.fast_doors ? "FAST" : "AS NES"); }, toggle(s.fast_doors)});
    rows_.push_back({" SWAPPING", [&s] { return std::string(s.fast_swap ? "FAST" : "AS NES"); }, toggle(s.fast_swap)});
    (void)new_game;
}

// A new game's choices (game/randomizer.h).
void Menu::randomizer_rows() {
    auto toggle = [](bool& b) {
        return [&b](int) {
            b = !b;
            return Action::Changed;
        };
    };
    Settings& s = settings_;
    rows_.push_back({"RANDOMIZER", nullptr, nullptr});
    rows_.push_back({" ENEMIES", [&s] { return std::string(on_off(s.random_enemies)); }, toggle(s.random_enemies)});
    rows_.push_back({" PLACES", [&s] { return std::string(s.random_anywhere ? "ANY" : "ALIKE"); },
                     toggle(s.random_anywhere)});
    rows_.push_back({" BOSSES", [&s] { return std::string(on_off(s.random_bosses)); }, toggle(s.random_bosses)});
    rows_.push_back({" ENDLESS ONES", [&s] { return std::string(s.random_streams ? "RANDOM" : "AS NES"); },
                     toggle(s.random_streams)});
    rows_.push_back({" START AS", [&s] { return std::string(s.random_start ? "RANDOM" : "TREVOR"); },
                     toggle(s.random_start)});
    rows_.push_back({" ALLIES", [&s] { return std::string(s.random_allies ? "RANDOM" : "AS NES"); },
                     toggle(s.random_allies)});
}

void Menu::move(int dir) {
    int n = int(rows_.size());
    for (int i = 0; i < n; i++) {
        selected_ = (selected_ + dir + n) % n;
        if (rows_[size_t(selected_)].change) return;
    }
}

Menu::Action Menu::press(Key k) {
    Action a = Action::None;
    switch (k) {
        case Key::Up: move(-1); break;
        case Key::Down: move(1); break;
        case Key::Left:
        case Key::Right: {
            Row& row = rows_[size_t(selected_)];
            if (row.value && row.change) a = row.change(k == Key::Left ? -1 : 1);
            break;
        }
        case Key::Accept: {
            Row& row = rows_[size_t(selected_)];
            if (row.change) a = row.change(0);
            break;
        }
        case Key::Back:
            if (page_ == Page::Paused) return Action::Resume;
            if (page_ != Page::Main) go(Page::Main);
            break;
    }
    if (rebuild_) {   // (not from inside a row's own function)
        rebuild_ = false;
        bool same = next_page_ == page_;
        if (!same) replacing_ = -1;
        page_ = next_page_;
        build();
        if (!same) selected_ = 0;
        if (selected_ >= int(rows_.size())) selected_ = 0;
        if (!rows_[size_t(selected_)].change) move(1);
    } else if (replacing_ >= 0 && a == Action::None) {   // moved away: no longer asking
        replacing_ = -1;
        build();
    }
    return a;
}

void Menu::text(uint32_t* rgb, int width, int x, int y, const std::string& s, uint32_t colour) const {
    x += (width - Ppu::kWidth) / 2;
    if (font_.empty()) return;
    for (char c : s) {
        const uint8_t* t = &font_[size_t(glyph(c)) * 16];
        for (int r = 0; r < 8; r++) {
            uint8_t bits = uint8_t(t[r] | t[r + 8]);
            for (int b = 0; b < 8; b++) {
                int px = x + b, py = y + r;
                if (!(bits & (0x80 >> b)) || px < 0 || px >= width || py < 0 || py >= Ppu::kHeight) continue;
                rgb[py * width + px] = colour;
            }
        }
        x += 8;
    }
}

void Menu::draw(uint32_t* rgb, int width) const {
    for (int i = 0; i < width * Ppu::kHeight; i++) {   // the game, dimmed to a quarter
        uint32_t c = rgb[i];
        rgb[i] = 0xFF000000 | ((c >> 2) & 0x3F3F3F);
    }
    // A long menu (the start-up one) packs its rows closer; the longest
    // (the options with a new game's choices) as close as the letters go.
    int count = 0;
    for (const Row& row : rows_) count += !row.label.empty();
    const bool packed = count > 16, tight = count > 19;
    const int line = tight ? 9 : packed ? 10 : 11, gap = tight ? 2 : packed ? 3 : 7;
    const std::string title = "CASTLEVANIA III";
    text(rgb, width, (Ppu::kWidth - int(title.size()) * 8) / 2, packed ? 10 : 20, title, kTitle);
    int y = packed ? 24 : 44;
    for (size_t i = 0; i < rows_.size(); i++, y += line) {
        const Row& row = rows_[i];
        if (row.label.empty()) {
            y += gap - line;   // a gap
            continue;
        }
        bool sel = int(i) == selected_;
        uint32_t colour = !row.change ? kHeader : sel ? kSelected : kText;
        text(rgb, width, 20, y, row.label, colour);
        if (sel) text(rgb, width, 10, y, "-", kValue);
        if (row.value) text(rgb, width, 148, y, row.value(), sel ? kValue : kText);
    }
    text(rgb, width, 16, packed ? 228 : 222, page_ == Page::Main ? "ENTER CHOOSE" : "ESC BACK   ARROWS CHANGE", kHint);
}
