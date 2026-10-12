#include "game/saves.h"

#include "game/main_script.h"
#include "game/randomizer.h"
#include "game/rewrite.h"
#include "runtime/rom.h"
#include "names/val.h"

namespace game::saves {

namespace {

constexpr uint8_t kBank80 = 0x80;   // where the checkpoint and stage number tables are

// A byte of bank $80 (its 8 KB halves 0 and 1) at CPU address `addr`.
uint8_t bank80(const Machine& m, uint16_t addr) {
    const Rom& rom = m.mapper.rom();
    unsigned bank8k = (kBank80 & 0x7E) | ((addr - 0x8000) >> 13 & 1);
    return rom.prg[(bank8k % (rom.prg.size() / 0x2000)) * 0x2000 + (addr & 0x1FFF)];
}

}  // namespace

bool playing(const Machine& m) {
    uint8_t play = m.ram[ram_002A_script];   // playing across (03) or up and down (05)
    return m.ram[ram_main_script] == con_0018_gameplay && (play == 0x03 || play == 0x05);
}

Save capture(const Machine& m) {
    Save s;
    s.used = true;
    for (int i = 0; i < 8; i++) s.name[i] = m.ram[ram_name + i];
    // set_checkpoint (hud.cpp): tbl_8FD1, three a stage: the last room of
    // its first half, then the halves' checkpoints.
    uint8_t y = uint8_t(m.ram[ram_blk_id_hi] * 3);
    if (bank80(m, uint16_t(lbl::tbl_8FD1 + y)) < m.ram[ram_blk_id_lo]) y++;
    uint8_t at = bank80(m, uint16_t(lbl::tbl_8FD1 + y + 1));
    if (at == 0x03 && m.ram[ram_002F_flag] != 0) at = 0x04;
    s.checkpoint = at;
    s.partner = m.ram[ram_partner];
    s.quest = m.ram[ram_quest];
    s.stage = m.ram[ram_blk_id_hi];
    // print_blk_number: tbl_8DCF's list for the stage, its first tile the
    // number (the status bar's font: $41-$4A 0-9, $50 up A-Z).
    uint16_t list = uint16_t(lbl::tbl_8DCF + uint8_t(s.stage << 1));
    uint16_t at_list = uint16_t(bank80(m, list) | bank80(m, uint16_t(list + 1)) << 8);
    uint8_t tile = bank80(m, at_list);
    s.stage_digit = tile >= 0x41 && tile <= 0x4A ? char('0' + tile - 0x41) : tile >= 0x50 && tile <= 0x69 ? char('A' + tile - 0x50) : '?';
    s.random_enemies = m.tweaks.random_enemies;
    s.random_anywhere = m.tweaks.random_anywhere;
    s.random_streams = m.tweaks.random_streams;
    s.random_bosses = m.tweaks.random_bosses;
    s.random_allies = m.tweaks.random_allies;
    s.random_start = m.tweaks.random_start;
    s.first = m.ram[ram_0039];
    s.random_seed = m.random_seed;
    return s;
}

void start(Machine& m, const Save& s) {
    for (int i = 0; i < 8; i++) m.ram[ram_name + i] = s.name[i];
    m.ram[ram_002E] = s.checkpoint;
    m.ram[ram_002F_flag] = 0;
    m.ram[ram_partner] = s.partner;
    m.ram[ram_quest] = s.quest;
    // Trevor, as the name and password screens leave it (they clear the
    // objects; the title's attract scenes leave another character's id,
    // which picks the player's colours).
    // (a random start: the first of the two)
    m.ram[ram_0039] = s.first;
    m.ram[ram_plr_id] = s.first;
    m.ram[ram_copy_plr_id] = s.first;
    m.ram[ram_player] = 0;
    m.tweaks.random_enemies = s.random_enemies;
    m.tweaks.random_anywhere = s.random_anywhere;
    m.tweaks.random_streams = s.random_streams;
    m.tweaks.random_bosses = s.random_bosses;
    m.tweaks.random_allies = s.random_allies;
    m.tweaks.random_start = s.random_start;
    randomizer::seed(m, s.random_seed);
    m.random_seed = s.random_seed;   // (the bosses' rooms as in the saved game)
    randomizer::shuffle_allies(m);   // (and the allies)
    prepare_script(m, con_0018_0E);   // as the password screen does when it is right
}

std::string name_text(const Save& s) {
    std::string out;
    for (uint8_t t : s.name) {
        if (t >= 0x50 && t <= 0x69) out += char('A' + (t - 0x50));   // (the name screen's font)
        else if (t >= 0x41 && t <= 0x4A) out += char('0' + (t - 0x41));
        else out += ' ';
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

}  // namespace game::saves
