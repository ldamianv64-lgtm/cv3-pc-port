// Couch co-op, milestone 1: player 2 by swapping a saved copy of the
// player's state in around player_frame. See coop.h and COOP_DESIGN.md.
#include "game/coop.h"

#include <cstring>

#include "game/kernel.h"
#include "game/objects.h"
#include "game/player.h"
#include "game/sprites.h"
#include "names/labels.h"
#include "names/ram.h"
#include "names/val.h"

namespace game::coop {

namespace {

// Object slots the player code owns: the player and its four weapon slots.
constexpr uint8_t kSlots[] = {0, con_obj_index_weapon, con_obj_index_weapon + 1,
                              con_obj_index_weapon + 2, con_obj_index_weapon + 3};
constexpr int kSlotCount = sizeof(kSlots);

// The per-slot arrays (names/ram.h): seven of 0x1C slots from $0400, then
// sixteen of 0x17 slots from $04C4. Every slot in kSlots is below 0x17, so
// all of these hold it. ($0633 and up are enemy-only arrays of slots
// 1-$12; they are not the player's.)
constexpr int kWideArrays = 7, kWideSize = 0x1C, kWideBase = 0x0400;
constexpr int kNarrowArrays = 16, kNarrowSize = 0x17, kNarrowBase = 0x04C4;
constexpr int kArrays = kWideArrays + kNarrowArrays;

uint16_t array_base(int k) {
    return k < kWideArrays ? uint16_t(kWideBase + k * kWideSize)
                           : uint16_t(kNarrowBase + (k - kWideArrays) * kNarrowSize);
}

// Player-owned zero page: state that carries from one frame to the next
// and belongs to one player. (Chosen by reading player*.cpp; the port's
// --ram-liveness run is the way to check this list. See COOP_DESIGN.md.)
constexpr uint16_t kOwnZeroPage[] = {
    ram_player,
    ram_0039,        // the pair of characters: player 2 is alone, as its own character
    ram_partner,
    ram_hp_player,
    ram_invinc_timer,
    ram_0081_damage_type,
    ram_copy_plr_id,
    ram_subweapon_id,
    ram_subweapon_multiplier,
    ram_subweapon_power,
    ram_008B,
    ram_0090,
    ram_0091_object_index,
    ram_0093_speed_config,
    ram_0094_object_index,
    ram_0095_speed_config,
    ram_009D_flag,
    ram_00AD_timer,
    ram_00AE_Alucard_bat_timer,
    ram_00AF,
    ram_00B7_flag,
    ram_00B8_object_index,
    ram_00B9_disable_movement_timer,
    ram_00BF_death_script,
    ram_00C8_flag,
    ram_00CF,
    ram_00D0_pos_X_lo,
    ram_00D2,
    ram_00D3_pos_Y_lo,
    ram_00D4,
    ram_hearts,      // player 2 has its own hearts (added last: the others keep their positions)
};
constexpr int kOwnCount = sizeof(kOwnZeroPage) / sizeof(kOwnZeroPage[0]);

// Shared state: put back after player 2's frame, so it cannot change them.
// The camera and level scripts are player 1's; the timer, lives, hearts and
// stopwatch must not be counted twice.
constexpr uint16_t kShared[] = {
    ram_cam_pos_lo,
    ram_cam_pos_hi,
    ram_0058,
    ram_camera_movement_direction,
    ram_blk_scroll_type,
    ram_006B_subscript,
    ram_006E_cam_speed,
    ram_0071_blk_config_cam_pos_hi,
    ram_prev_blk_scroll_type,
    ram_0074_flag,
    ram_0078_flag,
    ram_007D,
    ram_blk_timer_0xx,
    ram_blk_timer_x00,
    ram_lives,
    ram_stopwatch_flag,
    ram_stopwatch_timer,
    ram_main_script,
    ram_0019_subscript,
    ram_002A_script,
    ram_009F_copy_002A_script,
    ram_frm_cnt,
    ram_pause_ability_flag,
    uint16_t(ram_btn_hold + 0),
    uint16_t(ram_btn_press + 0),
};
constexpr int kSharedCount = sizeof(kShared) / sizeof(kShared[0]);

struct Context {
    uint8_t slot[kArrays][kSlotCount];
    uint8_t own[kOwnCount];
};

struct Saved {
    Context ctx;
    uint8_t shared[kSharedCount];
};

void save(const Machine& m, Context& c) {
    for (int k = 0; k < kArrays; k++)
        for (int s = 0; s < kSlotCount; s++) c.slot[k][s] = m.ram[array_base(k) + kSlots[s]];
    for (int i = 0; i < kOwnCount; i++) c.own[i] = m.ram[kOwnZeroPage[i]];
}

void load(Machine& m, const Context& c) {
    for (int k = 0; k < kArrays; k++)
        for (int s = 0; s < kSlotCount; s++) m.ram[array_base(k) + kSlots[s]] = c.slot[k][s];
    for (int i = 0; i < kOwnCount; i++) m.ram[kOwnZeroPage[i]] = c.own[i];
}

static_assert(sizeof(Context) <= sizeof(Machine::CoopState::ctx), "Machine::CoopState::ctx is too small");

// Player 2's saved state lives in the Machine (run-ahead and save states copy it).
Context& saved_player2(Machine& m) { return *reinterpret_cast<Context*>(m.coop.ctx); }

constexpr uint8_t kIconX = 0x60, kIconY = 0x2C;   // player 2's subweapon icon in the HUD
constexpr uint8_t kStartOffsetX = 0x10;   // appears this far right of player 1
constexpr uint8_t kMinX = 0x08, kMaxX = 0xF0;   // player 2 stays on player 1's screen
constexpr int kDownFrames = 90;           // out of play after dying
constexpr int kPos = 2;                   // array index of pos_X_lo (see array_base)

// Player 1's state and the shared bytes, held while player 2's is swapped in.
class SwapIn {
public:
    SwapIn(Machine& m, const Context& other) : m_(m) {
        save(m_, p1_);
        for (int i = 0; i < kSharedCount; i++) shared_[i] = m_.ram[kShared[i]];
        load(m_, other);
    }
    // Player 2's state as the code left it, and player 1 back.
    // keep_economy: hearts and lives are not put back (what player 2 picks up is shared).
    void finish(Context& other, bool keep_economy = false) {
        save(m_, other);
        load(m_, p1_);
        for (int i = 0; i < kSharedCount; i++) {
            if (keep_economy && kShared[i] == ram_lives) continue;
            m_.ram[kShared[i]] = shared_[i];
        }
    }
    const Context& player1() const { return p1_; }
private:
    Machine& m_;
    Context p1_;
    uint8_t shared_[kSharedCount];
};

bool horizontal_play(const Machine& m) { return !(m.ram[ram_blk_scroll_type] & 0x80); }

void clamp_x(uint8_t& x) {
    if (x < kMinX) x = kMinX;
    if (x > kMaxX) x = kMaxX;
}

bool p1_dying(const Machine& m) { return (m.ram[ram_00BF_death_script] | m.ram[ram_plr_state]) & 0x80; }

int array_of(uint16_t addr) { return addr < kNarrowBase ? (addr - kWideBase) / kWideSize : kWideArrays + (addr - kNarrowBase) / kNarrowSize; }

int own_index(uint16_t addr) {
    for (int i = 0; i < kOwnCount; i++)
        if (kOwnZeroPage[i] == addr) return i;
    return 0;
}

// Sprite banks of each character (0 Trevor, 1 Sypha, 2 Grant, 3 Alucard), tbl_800F_chr_bank in bank $80
// (the port's partner_scene.cpp keeps the same list).
constexpr uint8_t kBankOf[4] = {0x00, 0x04, 0x02, 0x06};

// Player 2 appears beside player 1, as its own character, standing, at player 1's health.
void spawn(Machine& m) {
    Context& p2 = saved_player2(m);
    save(m, p2);
    uint8_t x = uint8_t(p2.slot[kPos][0] + kStartOffsetX);
    if (x > kMaxX) x = uint8_t(p2.slot[kPos][0] - kStartOffsetX);
    p2.slot[kPos][0] = x;
    if (m.coop.character > 3) m.coop.character = m.tweaks.coop_character & 3;
    const uint8_t who = m.coop.character;
    auto slot = [&](uint16_t array, uint8_t v) { p2.slot[array_of(array)][0] = v; };
    slot(ram_plr_id, who);              // the player's object id is its character
    slot(ram_obj_type, uint8_t(who << 1));   // and its sprite type (Trevor 0, Sypha 2, Grant 4, Alucard 6)
    slot(ram_obj_anim_id, 0x02);        // standing, like the others' idle pose
    slot(ram_plr_state, 0x02);
    slot(ram_obj_spr_A, 0);
    slot(ram_obj_flags, 0);
    for (uint16_t speed : {ram_plr_spd_X_lo, ram_plr_spd_X_fr, ram_plr_spd_Y_lo, ram_plr_spd_Y_fr}) slot(speed, 0);
    auto own = [&](uint16_t a, uint8_t v) { p2.own[own_index(a)] = v; };
    own(ram_player, 0);
    own(ram_0039, who);
    own(ram_partner, 0xFF);             // no partner
    own(ram_subweapon_id, m.coop.inventory[0]);
    own(ram_subweapon_multiplier, m.coop.inventory[1]);
    own(ram_subweapon_power, m.coop.inventory[2]);
    own(ram_hearts, m.coop.inventory[3]);
    own(ram_0081_damage_type, 0);
    own(ram_00BF_death_script, 0);
    m.coop.have = true;
    m.coop.dead = 0;
}

void reset_state(Machine& m) {
    m.coop.have = false;
    m.coop.ran = false;
    m.coop.dead = 0;
}

}  // namespace

void reset(Machine& m) { reset_state(m); }

void player2_frame(Machine& m) {
    m.coop.ran = false;
    // Horizontal rooms in play only (milestone 1); a gap in the frames (a door, a
    // cutscene, a death, the map) puts player 2 beside player 1 again.
    if (!horizontal_play(m) || p1_dying(m)) {
        reset_state(m);
        return;
    }
    if (m.frame_count != m.coop.last + 1) reset_state(m);
    m.coop.last = m.frame_count;

    if (m.coop.dead > 0) {
        if (--m.coop.dead > 0) return;   // still down: not on the screen
        reset_state(m);
    }
    if (m.coop.have && (m.ram[ram_btn_press + 1] & con_btn_Select)) {   // Select on pad 2: the next character
        m.coop.character = uint8_t((m.coop.character + 1) & 3);
        const uint8_t fresh[4] = {0, 0, 0, 5};       // (a new character starts with nothing and 5 hearts)
        for (int i = 0; i < 4; i++) m.coop.inventory[i] = fresh[i];
        reset_state(m);
    }
    if (!m.coop.have) spawn(m);
    Context& player2 = saved_player2(m);

    const uint8_t pad2_hold = m.ram[ram_btn_hold + 1];
    const uint8_t pad2_press = m.ram[ram_btn_press + 1];

    SwapIn swap(m, player2);
    m.ram[ram_btn_hold + 0] = pad2_hold;     // the player code reads pad 1's bytes
    m.ram[ram_btn_press + 0] = pad2_press;
    m.ram[ram_0078_flag] = 1;   // no scrolling by player 2: it walks the whole screen (move_x_free); player 1 moves the camera
    prg_bankswitch(m, 0x9C);
    player_frame(m);
    clamp_x(m.ram[ram_plr_pos_X_lo]);
    // Down (health gone, or the death state): not played out, since the original's
    // death plays the death music and ends the level. Out for a while instead.
    const bool down = m.ram[ram_hp_player] == 0 || (m.ram[ram_00BF_death_script] & 0x80) != 0;
    m.coop.inventory[0] = m.ram[ram_subweapon_id];
    m.coop.inventory[1] = m.ram[ram_subweapon_multiplier];
    m.coop.inventory[2] = m.ram[ram_subweapon_power];
    m.coop.inventory[3] = m.ram[ram_hearts];
    swap.finish(player2);

    if (down) m.coop.dead = kDownFrames;
    else m.coop.ran = true;
}

// After the camera has moved (ram_006E_cam_speed): player 2 keeps its place in the
// world like any object (scroll_with_camera), and stays on the screen.
void scroll(Machine& m) {
    if (!m.coop.ran || !horizontal_play(m) || m.ram[ram_0078_flag] != 0) return;
    uint8_t& x = saved_player2(m).slot[kPos][0];
    x = uint8_t(x - m.ram[ram_006E_cam_speed]);
    clamp_x(x);
}

// Object x against player 2 and its weapons, after player 1's (object_frame.cpp).
void contact(Machine& m, uint8_t x) {
    if (!m.coop.ran) return;
    Context& player2 = saved_player2(m);
    SwapIn swap(m, player2);
    objects::contact_and_hits(m, x);
    swap.finish(player2);
}

bool shows_player2_bar(const Machine& m) {
    return m.tweaks.coop && m.coop.have && m.ram[ram_hp_boss] == 0x40;
}

uint8_t player2_hearts(const Machine& m) {
    const Context& c = *reinterpret_cast<const Context*>(m.coop.ctx);
    for (int i = 0; i < kOwnCount; i++)
        if (kOwnZeroPage[i] == ram_hearts) return c.own[i];
    return 0;
}

uint8_t player2_hp(const Machine& m) {
    const Context& c = *reinterpret_cast<const Context*>(m.coop.ctx);
    for (int i = 0; i < kOwnCount; i++)
        if (kOwnZeroPage[i] == ram_hp_player) return c.own[i];
    return 0;
}

bool as_player2(Machine& m, const std::function<void()>& fn) {
    if (!m.coop.ran) return false;
    Context& player2 = saved_player2(m);
    SwapIn swap(m, player2);
    fn();
    swap.finish(player2, true);
    return true;
}

// Player 2's art: the frame's sprite banks and palettes with its character's own
// tiles in $5120/$5121 and its colors in sprite palette 0 (read from the ROM:
// tbl_85C9 names a list in tbl_98E4 of [PPU address] followed by 4 colors).
void character_art(Machine& m, SpriteArt& art, uint8_t who) {
    static const uint16_t kBanks[8] = {ram_chr_bank_5120,      ram_chr_bank_5121,      ram_chr_bank_5122,
                                       ram_chr_bank_5123,      ram_chr_bank_5124_5128, ram_chr_bank_5125_____,
                                       ram_chr_bank_5126_512A, ram_chr_bank_5127_512B};
    for (int i = 0; i < 8; i++) art.banks[i] = m.ram[kBanks[i]];
    art.banks[0] = uint16_t(con__chr_bank + kBankOf[who & 3]);
    art.banks[1] = uint16_t(art.banks[0] + 1);
    for (int i = 0; i < 16; i++) art.palette[i] = m.ppu.palette[0x10 + i];
    prg_bankswitch_saving_previous(m, 0x80);
    const uint8_t id = m.read(uint16_t(lbl::tbl_85C9_partner_sprite_palette + (who & 3)));
    const uint16_t list = uint16_t(m.read(uint16_t(lbl::tbl_98E4 + id * 2)) | m.read(uint16_t(lbl::tbl_98E4 + id * 2 + 1)) << 8);
    for (int i = 1; i < 4; i++) art.palette[i] = m.read(uint16_t(list + 2 + i));
    m.cpu.a = m.ram[ram_0022_prg_bank];
    prg_bankswitch(m, m.cpu.a);
}

// A piece of player 2 to draw: values for the seven drawing arrays (array_base order),
// and whether it uses its character's art (the icon uses the HUD's own).
struct Piece {
    uint8_t v[kWideArrays];
    bool character_art;
};

// Its subweapon's icon (tbl_8ECF, bank $80: anim, type, X, Y, palette), under its bar.
bool icon_piece(Machine& m, Piece& out) {
    const Context& c = *reinterpret_cast<const Context*>(m.coop.ctx);
    uint8_t id = 0;
    for (int i = 0; i < kOwnCount; i++)
        if (kOwnZeroPage[i] == ram_subweapon_id) id = c.own[i];
    if (id == 0) return false;
    prg_bankswitch_saving_previous(m, 0x80);
    const uint16_t at = uint16_t(lbl::tbl_8ECF + uint8_t(uint8_t(id << 2) + id));
    uint8_t e[5];
    for (int i = 0; i < 5; i++) e[i] = m.read(uint16_t(at + i));
    m.cpu.a = m.ram[ram_0022_prg_bank];
    prg_bankswitch(m, m.cpu.a);
    out.v[0] = e[0];                  // anim_id
    out.v[1] = kIconY;                // pos_Y_lo
    out.v[2] = kIconX;                // pos_X_lo
    out.v[3] = e[4];                  // spr_A
    out.v[4] = 0;                     // flags
    out.v[5] = e[1];                  // type
    out.v[6] = 0x01;                  // facing
    out.character_art = false;
    return true;
}

// Player 2 is shown through object slots that nothing is using at the moment:
// its body (its slot 0), up to four pieces of weapon (its slots $13-$16: the
// whip, spells, thrown subweapons) and its subweapon's icon in the HUD. The
// hosts are the spare slots $17, $1A, $1B first, then any enemy slot without an
// animation. $18/$19 are the HUD's. Their arrays are put back after the one draw.
void draw(Machine& m) {
    static const uint8_t kHosts[] = {0x17, 0x1A, 0x1B, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06,
                                     0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12};
    constexpr int kHostCount = sizeof(kHosts);
    constexpr int kMaxPieces = kSlotCount + 1;
    Piece piece[kMaxPieces];
    uint8_t host[kMaxPieces] = {};
    uint8_t saved[kMaxPieces][kWideArrays];
    int count = 0;
    if (m.coop.ran) {
        const Context& player2 = saved_player2(m);
        for (int s = 0; s < kSlotCount; s++) {
            if (player2.slot[0][s] == 0) continue;                // no animation: not shown
            for (int k = 0; k < kWideArrays; k++) piece[count].v[k] = player2.slot[k][s];
            piece[count++].character_art = true;
        }
        if (icon_piece(m, piece[count])) count++;
    }
    int h = 0;
    for (int n = 0; n < count; n++) {
        while (h < kHostCount && m.ram[array_base(0) + kHosts[h]] != 0) h++;   // busy (anim_id)
        if (h == kHostCount) break;
        host[n] = kHosts[h++];
        for (int k = 0; k < kWideArrays; k++) {
            saved[n][k] = m.ram[array_base(k) + host[n]];
            m.ram[array_base(k) + host[n]] = piece[n].v[k];
        }
        if (piece[n].character_art) {
            character_art(m, m.obj_art[host[n]], m.coop.character);
            m.obj_art_frame[host[n]] = m.frame_count + 1;
        }
    }
    sprites::draw(m);
    for (int n = 0; n < count; n++) {
        if (host[n] == 0) continue;
        for (int k = 0; k < kWideArrays; k++) m.ram[array_base(k) + host[n]] = saved[n][k];
    }
    m.coop.ran = false;
}

}  // namespace game::coop
