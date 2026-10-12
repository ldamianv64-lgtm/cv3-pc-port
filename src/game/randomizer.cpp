#include "game/randomizer.h"

#include <utility>

#include "game/rewrite.h"
#include "game/room_map.h"
#include "game/wide_gameplay.h"
#include "names/val.h"

namespace game::randomizer {

namespace {

constexpr uint8_t kNoKind = 0xFF;

uint32_t mix(uint32_t s) {   // splitmix32's finish
    s += 0x9E3779B9u;
    s = (s ^ (s >> 16)) * 0x85EBCA6Bu;
    s = (s ^ (s >> 13)) * 0xC2B2AE35u;
    return s ^ (s >> 16);
}

uint32_t next(Machine& m) {   // xorshift32
    uint32_t x = m.random_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return m.random_state = x;
}

// 0..n-1 (from the high bits: xorshift's low ones are weaker).
unsigned below(Machine& m, unsigned n) { return unsigned((uint64_t(next(m)) * n) >> 32); }

void give(Machine& m, uint8_t slot, uint8_t kind) {
    m.obj_kind[slot] = kind;
    m.obj_kind_id[slot] = m.ram[ram_obj_id + slot];
}

// A random kind for a place (kNone: any): an enemy first, all alike, then
// one of its scripts.
int pick(Machine& m, Place place) {
    uint8_t ids[64];   // (kEnemyKindCount is below 64)
    int n = 0;
    for (int k = 0; k < kEnemyKindCount; k++) {
        Place p = kEnemyKinds[k].place;
        if (p == kBoss || p == kNone || (place != kNone && p != place)) continue;
        if ((n == 0 || ids[n - 1] != kEnemyKinds[k].id) && n < 64) ids[n++] = kEnemyKinds[k].id;   // (sorted by id)
    }
    if (n == 0) return -1;
    uint8_t id = ids[below(m, unsigned(n))];
    int first = 0, count = 0;
    for (int k = 0; k < kEnemyKindCount; k++) {
        Place p = kEnemyKinds[k].place;
        if (kEnemyKinds[k].id == id && p != kBoss && p != kNone && (place == kNone || p == place)) {
            if (count == 0) first = k;
            count++;
        }
    }
    return first + int(below(m, unsigned(count)));
}

// Collision kinds a body may be in (empty, sinking) and ones it may stand on.
bool open_kind(uint8_t kind) { return kind == 0 || kind == 1; }

int slot_screen_x(const Machine& m, uint8_t slot) {
    return wide::screen_x(m.ram[ram_obj_pos_X_lo + slot], m.ram[ram_obj_flags + slot] & con_obj_flag_01);
}

// A ground enemy with its feet `feet` below Y at screen (x, y): its body
// (the 24 lines above its feet) in the open, a block to stand on under its
// feet, and room to walk: 32 pixels or more of such floor around it.
bool can_stand(Machine& m, int x, int y, int feet) {
    auto stands = [&](int sx) {
        int ground = y + feet;
        return open_kind(collision_kind(m, sx, ground - 4)) && open_kind(collision_kind(m, sx, ground - 20)) &&
               !open_kind(collision_kind(m, sx, ground + 4));
    };
    if (!stands(x)) return false;
    int left = 0, right = 0;
    while (left < 32 && stands(x - left - 4)) left += 4;
    while (right < 32 && stands(x + right + 4)) right += 4;
    return left + right >= 32;
}

// A ground kind just given to object slot: on its feet near where it was
// made: the nearest place within 64 pixels across where it can stand, on
// the floors from 48 lines above to 96 below. False if there is none.
bool place_on_ground(Machine& m, uint8_t slot, const EnemyKind& kind) {
    if (kind.feet < 0) return true;
    const int x0 = slot_screen_x(m, slot), y0 = m.ram[ram_obj_pos_Y_lo + slot];
    const bool vertical = m.ram[ram_blk_scroll_type] & 0x80;
    for (int d = 0; d <= 64; d += 8) {
        for (int side : {1, -1}) {
            if (d == 0 && side < 0) continue;
            int x = x0 + side * d;
            if (vertical && (x < 8 || x > 0xF7)) continue;
            // The floors' tops in this column, nearest the old feet first.
            int best = -1, best_gap = 1 << 30;
            for (int g = y0 - 48 + kind.feet; g <= y0 + 96 + kind.feet; g++) {
                if (g - kind.feet < 0x10 || g - kind.feet > 0xEF) continue;
                if (!open_kind(collision_kind(m, x, g - 1)) || open_kind(collision_kind(m, x, g))) continue;
                int gap = std::abs(g - (y0 + kind.feet));
                if (gap < best_gap && can_stand(m, x, g - kind.feet, kind.feet)) {
                    best = g;
                    best_gap = gap;
                }
            }
            if (best < 0) continue;
            int y = best - kind.feet;
            uint8_t flags = m.ram[ram_obj_flags + slot] & uint8_t(~con_obj_flag_01);
            if (x < 0 || x > 0xFF) flags |= con_obj_flag_01;
            m.ram[ram_obj_flags + slot] = flags;
            m.ram[ram_obj_pos_X_lo + slot] = uint8_t(x);
            m.ram[ram_obj_pos_Y_lo + slot] = uint8_t(y);
            return true;
        }
    }
    return false;
}

}  // namespace

int floor_below(Machine& m, uint8_t slot) {
    int x = slot_screen_x(m, slot), y = m.ram[ram_obj_pos_Y_lo + slot];
    for (int d = 0; d <= 64; d++)
        if (!open_kind(collision_kind(m, x, y + d)) && open_kind(collision_kind(m, x, y + d - 1))) return d;
    return -1;
}

uint8_t spawned_id(const Machine& m, uint8_t slot) {
    if (slot < 0x1C && kind_of(m, slot)) return m.obj_spawned_id[slot];
    return m.ram[ram_obj_id + slot];
}

void seed(Machine& m, uint32_t s) {
    s = mix(s);   // so that nearby seeds start far apart
    m.random_seed = s;
    m.random_state = s ? s : 1;
    for (uint8_t& k : m.obj_kind) k = kNoKind;
    shuffle_allies(m);
}

void shuffle_allies(Machine& m) {
    // The allies' shuffle (from Machine::random_seed alone, so a saved game
    // keeps it): the three the game does not start as.
    uint8_t a[3], n = 0, first = start_character(m);
    for (uint8_t k = 0; k < 4; k++)
        if (k != first) a[n++] = k;
    uint32_t r = mix(m.random_seed ^ 0xA11E5u);
    for (int i = 2; i > 0; i--) {
        int j = int(r % uint32_t(i + 1));
        r = mix(r);
        std::swap(a[i], a[j]);
    }
    m.ally_at[0] = 0;
    for (int i = 0; i < 3; i++) m.ally_at[i + 1] = a[i];
}

uint8_t start_character(const Machine& m) {
    return m.tweaks.random_start ? uint8_t(mix(m.random_seed ^ 0x57A27u) % 4) : uint8_t(con_player_Trevor);
}

void new_game(Machine& m) {
    if (!m.tweaks.random_start) return;
    uint8_t who = start_character(m);
    m.ram[ram_0039] = who;
    m.ram[ram_player] = 0;
    m.ram[ram_plr_id] = who;
    m.ram[ram_copy_plr_id] = who;
}

uint8_t ally_for(const Machine& m, uint8_t home) {
    uint8_t a = m.tweaks.random_allies && home >= 1 && home <= 3 ? m.ally_at[home] : home;
    uint8_t first = m.ram[ram_0039], partner = m.ram[ram_partner];
    if (a != first && a != partner) return a;
    uint8_t others[3], n = 0;   // the ones not of the two
    for (uint8_t k = 0; k < 4; k++)
        if (k != first && k != partner) others[n++] = k;
    return others[mix(m.random_seed ^ home) % n];
}

// The room's boss for this game (the same on a retry), all looks alike, or
// the one the tests force.
int pick_boss(Machine& m) {
    int bosses[32], n = 0;
    for (int k = 0; k < kEnemyKindCount && n < 32; k++)
        if (kEnemyKinds[k].place == kBoss) bosses[n++] = k;
    if (n == 0) return -1;
    if (m.tweaks.force_boss >= 0) return bosses[m.tweaks.force_boss % n];
    uint32_t room = uint32_t(m.ram[ram_blk_id_hi] << 16 | m.ram[ram_blk_id_lo] << 8 | m.ram[ram_blk_id_fr]);
    return bosses[(uint64_t(mix(m.random_seed ^ mix(room))) * unsigned(n)) >> 32];
}

void spawned(Machine& m, uint8_t slot, uint8_t spawner) {
    give(m, slot, kNoKind);
    uint8_t type = m.ram[ram_spawner_script + spawner];
    const SpawnerKind& sk = kSpawnerKinds[type & 0x7F];
    if (sk.place == kBoss) {
        if (!m.tweaks.random_bosses) return;
        m.boss_room_id = m.ram[ram_obj_id + slot];
        m.boss_room_y = m.ram[ram_obj_pos_Y_lo + slot];
        m.boss_swapped = false;
        int k = pick_boss(m);
        if (k < 0) return;
        m.boss_swapped = kEnemyKinds[k].id != m.boss_room_id;
        m.ram[ram_obj_id + slot] = kEnemyKinds[k].id;
        give(m, slot, uint8_t(k));
        return;
    }
    if (!m.tweaks.random_enemies) return;
    if (sk.place == kNone || (sk.stream && !m.tweaks.random_streams)) return;
    // Only what the spawner normally makes there (some make other things).
    uint8_t id = m.ram[ram_obj_id + slot];
    bool regular = false;
    for (int k = 0; k < kEnemyKindCount; k++) regular |= kEnemyKinds[k].id == id;
    if (!regular) return;
    // A ground enemy needs somewhere to stand (place_on_ground). With
    // random_anywhere a roll that has none is rolled again (at most 8 times,
    // then a flier, which goes anywhere: so a Medusa heads' spawner never
    // makes one); else the spawner's own enemy comes.
    const uint8_t x = m.ram[ram_obj_pos_X_lo + slot], y = m.ram[ram_obj_pos_Y_lo + slot],
                  flags = m.ram[ram_obj_flags + slot];
    const bool forced = m.tweaks.force_enemy >= 0;
    for (int roll = 0; roll < (m.tweaks.random_anywhere && !forced ? 10 : 1); roll++) {
        Place place = !m.tweaks.random_anywhere ? sk.place : roll < 9 ? kNone : kAir;
        int k = forced ? m.tweaks.force_enemy % kEnemyKindCount : pick(m, place);
        if (k < 0 || kEnemyKinds[k].place == kBoss || kEnemyKinds[k].place == kNone) return;
        const EnemyKind& kind = kEnemyKinds[k];
        m.ram[ram_obj_id + slot] = kind.id;
        if (kind.place == kGround && !place_on_ground(m, slot, kind)) {   // nowhere to stand
            m.ram[ram_obj_id + slot] = id;
            m.ram[ram_obj_pos_X_lo + slot] = x;
            m.ram[ram_obj_pos_Y_lo + slot] = y;
            m.ram[ram_obj_flags + slot] = flags;
            continue;
        }
        m.ram[ram_obj_ai_script + slot] = kind.script;
        give(m, slot, uint8_t(k));
        m.obj_spawned_id[slot] = id;
        return;
    }
}

void made_by(Machine& m, uint8_t child, uint8_t parent) {
    const EnemyKind* kind = kind_of(m, parent);
    uint8_t id = m.ram[ram_obj_id + child];
    bool takes = kind && (kind->place == kBoss ? id != 0x16 : id >= 0x40 && id < 0x90);   // (not the orb; flames, items)
    give(m, child, takes ? m.obj_kind[parent] : kNoKind);
}

void keep_boss_in(Machine& m, uint8_t x) {
    if (x >= 0x13) return;
    const EnemyKind* k = kind_of(m, x);
    uint8_t& away = m.boss_away[x];
    bool locked = m.ram[ram_0078_flag] != 0 && (m.ram[ram_07F3] & 0x7F) < 0x02;
    if (!k || k->place != kBoss || !locked || k->id == m.boss_room_id) {   // (at home: as on the NES)
        away = 0;
        m.boss_entrance = 0;
        return;
    }
    uint8_t px = m.ram[ram_obj_pos_X_lo + x], py = m.ram[ram_obj_pos_Y_lo + x];
    if (m.ram[ram_07F3] & 0x80) {   // its entrance: left alone, at most 8 seconds
        away = 0;
        if (++m.boss_entrance < 480) return;
        m.boss_entrance = 0;
        if ((m.ram[ram_obj_flags + x] & con_obj_flag_01) || px < 0x10 || px >= 0xF0) m.ram[ram_obj_pos_X_lo + x] = 0x80;
        if (py >= 0xF0 || py < 0x20) m.ram[ram_obj_pos_Y_lo + x] = m.boss_room_y;
        m.ram[ram_obj_flags + x] = con_obj_flag_40;   // as the entrances end (fight_07, fight_04...)
        m.ram[ram_obj_ai_script + x] = 0;
        m.ram[ram_obj_ai_subscript + x] = 0;
        m.ram[ram_07F3] &= 0x7F;
        return;
    }
    bool out = (m.ram[ram_obj_flags + x] & con_obj_flag_01) || px < 0x10 || px >= 0xF0 || py >= 0xF0;
    if (!out) {
        away = 0;
        return;
    }
    if (++away < 90) return;
    away = 0;
    m.ram[ram_obj_pos_X_lo + x] = 0x80;
    if (py >= 0xF0 || py < 0x20) m.ram[ram_obj_pos_Y_lo + x] = m.boss_room_y;
    m.ram[ram_obj_flags + x] &= uint8_t(~(con_obj_flag_01 | con_obj_flag_08 | con_obj_flag_not_visible));
    m.ram[ram_obj_spd_X_lo + x] = 0;
    m.ram[ram_obj_spd_X_fr + x] = 0;
}

uint8_t room_boss_id(const Machine& m, uint8_t slot) {
    const EnemyKind* k = kind_of(m, slot);
    return k && k->place == kBoss ? m.boss_room_id : m.ram[ram_obj_id + slot];
}

int boss_sprites(const Machine& m) {
    int n = 0;
    for (int s = 0; s < 64; s++) {
        uint8_t owner = m.oam_owners_shown.owner[s];
        if (owner == OamOwners::kNone || m.ppu.oam[s * 4] >= 0xEF) continue;
        const EnemyKind* k = kind_of(m, owner);
        n += k && k->place == kBoss;
    }
    return n;
}

void kill_bosses(Machine& m) {
    for (uint8_t i = 1; i < 0x13; i++) {
        const EnemyKind* k = kind_of(m, i);
        if (k && k->place == kBoss && m.ram[ram_obj_id + i] == k->id) m.ram[ram_obj_hp + i] = 0;
    }
    m.ram[ram_hp_boss] = 0;   // (some die by the boss bar)
}

void log_kinds(const Machine& m, std::FILE* f, long frame) {
    for (uint8_t s = 1; s < 0x1C; s++) {
        if (!kind_of(m, s)) continue;
        std::fprintf(f, "%ld %02X id %02X kind %d x %s%02X y %02X flags %02X ai %02X/%02X hp %02X\n", frame, s,
                     m.ram[ram_obj_id + s], m.obj_kind[s], (m.ram[ram_obj_flags + s] & con_obj_flag_01) ? "+" : "",
                     m.ram[ram_obj_pos_X_lo + s], m.ram[ram_obj_pos_Y_lo + s], m.ram[ram_obj_flags + s],
                     m.ram[ram_obj_ai_script + s], m.ram[ram_obj_ai_subscript + s], m.ram[ram_obj_hp + s]);
    }
}

const EnemyKind* kind_of(const Machine& m, uint8_t slot) {
    if (slot >= 0x1C) return nullptr;
    uint8_t k = m.obj_kind[slot], id = m.ram[ram_obj_id + slot];
    if (k >= kEnemyKindCount || id == 0 || id != m.obj_kind_id[slot]) return nullptr;
    return &kEnemyKinds[k];
}

}  // namespace game::randomizer
