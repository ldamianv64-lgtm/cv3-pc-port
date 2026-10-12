#pragma once
// The in-game menu: shown at startup and on Esc (or a pad's Guide/Back
// button), over the paused game. It edits the Settings; the Session applies
// them. Drawn at the NES's resolution in the game's own font (CHR bank $41
// of the ROM), so it scales with the picture.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "platform/settings.h"
#include "runtime/rom.h"

class Menu {
public:
    enum class Key { Up, Down, Left, Right, Accept, Back };
    // NewGame / Load: with slot().
    enum class Action { None, Resume, Changed, Quit, NewGame, Load };
    // A save slot as the menu shows it (platform/main.cpp keeps them).
    struct Slot {
        bool used = false;
        std::string text;   // the name and stage
    };

    Menu(const Rom& rom, Settings& settings);

    bool is_open() const { return open_; }
    // starting: before the game runs: NEW GAME, the save slots, OPTIONS
    // (with a new game's choices); else (paused) CONTINUE and the options.
    void open(bool starting);
    void set_slots(const std::vector<Slot>& slots) { slots_ = slots; }
    int slot() const { return slot_; }   // the slot NewGame / Load chose
    void close() { open_ = false; }

    Action press(Key k);
    // Darkens the width x 240 ARGB picture and draws the menu over its middle.
    void draw(uint32_t* rgb, int width = 256) const;

private:
    struct Row {
        std::string label;
        std::function<std::string()> value;   // empty: no value column
        std::function<Action(int)> change;    // -1 / +1 left and right, 0 accept; null: not selectable
    };

    enum class Page { Main, NewGame, Options, Paused };

    void build();
    void option_rows(bool new_game);   // the settings (and with new_game the randomizer)
    void go(Page p);                   // to page p after this press
    void randomizer_rows();            // a new game's choices (the NEW GAME page)
    void move(int dir);
    void text(uint32_t* rgb, int width, int x, int y, const std::string& s, uint32_t colour) const;

    Settings& settings_;
    std::vector<uint8_t> font_;   // 64 tiles of 16 bytes (CHR bank $41)
    std::vector<Row> rows_;
    int selected_ = 0;
    bool open_ = false;
    bool starting_ = false;
    Page page_ = Page::Paused;
    Page next_page_ = Page::Paused;
    bool rebuild_ = false;   // build() after this press (a page change, a question)
    std::vector<Slot> slots_;
    int slot_ = -1;
    int replacing_ = -1;     // NEW GAME's slot that asks before being replaced
};
