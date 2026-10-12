#include "game/spawn_log.h"

#include "game/randomizer.h"
#include "game/rewrite.h"
#include "names/val.h"

namespace game::spawn_log {

std::FILE* file = nullptr;
long frame = 0;
bool collect = false;
std::vector<std::pair<uint8_t, uint8_t>> frame_spawns;

namespace {

uint8_t ids_[0x1C];

// The playfield's sprite banks ($5120-$5127) as the game keeps them in RAM
// (the registers themselves hold the status bar's in the logic's time:
// IRQs switch the playfield's in mid-frame).
void art(const Machine& m) {
    static const uint16_t kBanks[8] = {ram_chr_bank_5120,      ram_chr_bank_5121,      ram_chr_bank_5122,
                                       ram_chr_bank_5123,      ram_chr_bank_5124_5128, ram_chr_bank_5125_____,
                                       ram_chr_bank_5126_512A, ram_chr_bank_5127_512B};
    std::fprintf(file, " banks");
    for (uint16_t at : kBanks) std::fprintf(file, " %03X", m.ram[at]);
    std::fprintf(file, " pal");
    for (int i = 0x10; i < 0x20; i++) std::fprintf(file, " %02X", m.ppu.palette[i]);
    std::fprintf(file, " b0 %02X\n", m.ram[ram_00B0_oam_flag]);
}

void room(const Machine& m) {
    std::fprintf(file, "%ld room %02X-%02X-%02X", frame, m.ram[ram_blk_id_hi], m.ram[ram_blk_id_lo], m.ram[ram_blk_id_fr]);
}

}  // namespace

void spawned(Machine& m, uint8_t slot, uint8_t spawner) {
    if (collect) frame_spawns.emplace_back(slot, m.ram[ram_spawner_script + spawner]);
    if (!file) return;
    room(m);
    std::fprintf(file, " SPAWN spawner %u type %02X step %02X%02X slot %02X id %02X script %02X x %02X y %02X over %u",
                 spawner, m.ram[ram_spawner_script + spawner], m.ram[ram_0002_t00D_jmp + 1], m.ram[ram_0002_t00D_jmp],
                 slot, m.ram[ram_obj_id + slot], m.ram[ram_obj_ai_script + slot], m.ram[ram_obj_pos_X_lo + slot],
                 m.ram[ram_obj_pos_Y_lo + slot], m.ram[ram_07E0_spawner_cfg + spawner]);
    std::fprintf(file, " floor %d", randomizer::floor_below(m, slot));
    art(m);
}

void made(const Machine& m, uint8_t child, uint8_t parent) {
    if (!file) return;
    room(m);
    std::fprintf(file, " MADE parent %02X id %02X child %02X\n", parent, m.ram[ram_obj_id + parent], m.ram[ram_obj_id + child]);
}

void appeared(const Machine& m) {
    if (!file) return;
    if (frame % 30 == 0)
        for (uint8_t i = 1; i < 0x13; i++) {
            uint8_t id = m.ram[ram_obj_id + i];
            if (id == 0 || id >= 0x40 || m.ram[ram_obj_anim_id + i] == 0 || (m.ram[ram_obj_flags + i] & 0x88)) continue;
            room(m);
            std::fprintf(file, " BOSS slot %02X id %02X fight %02X", i, id, m.ram[ram_07F3]);
            art(m);
        }
    for (uint8_t i = 1; i < 0x1C; i++) {
        uint8_t id = m.ram[ram_obj_id + i];
        if (id != 0 && id != ids_[i]) {
            room(m);
            std::fprintf(file, " APPEAR slot %02X id %02X script %02X type %02X x %02X y %02X flags %02X", i, id,
                         m.ram[ram_obj_ai_script + i], m.ram[ram_obj_type + i], m.ram[ram_obj_pos_X_lo + i],
                         m.ram[ram_obj_pos_Y_lo + i], m.ram[ram_obj_flags + i]);
            art(m);
        }
        ids_[i] = id;
    }
}

}  // namespace game::spawn_log
