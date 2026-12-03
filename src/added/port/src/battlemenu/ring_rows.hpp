#pragma once

// Jep (co-op), coop-ringrows: the triangle menu's rows, in order, as ONE list per menu mode. Every row's caption, help, icon and
// pick reads the row's page from here, never a fixed index, so a row put in anywhere (co-op's MULTIPLAYER above OPTIONS, a mod's
// own) moves every row after it at once. A mod that takes over a row finds it by its page (RingRowOf), wherever it sits.

#include <array>

#include "battlemenu.hpp"
#include "battlemenu/internal.hpp"

namespace dc::battlemenu {

using namespace dc::game;

/** The MULTIPLAYER row: co-op's lobby over the menu, no page of the menu's own (beside BTLMENU_PAGE_LOAD and _QUIT). */
inline constexpr int BTLMENU_PAGE_MULTIPLAYER = 101;

inline constexpr int kRingRowMax = 10;

// [BATTLE_MENU_MODE_DUNGEON, BATTLE_MENU_MODE_TOWN]: retail's rows, MULTIPLAYER above OPTIONS.
inline constexpr int kRingRowCount[2] = {9, 10};
inline constexpr std::array<std::array<int, kRingRowMax>, 2> kRingRows = {{
    {BTLMENU_PAGE_ITEM, BTLMENU_PAGE_WEAPON, BTLMENU_PAGE_CHARA, BTLMENU_PAGE_ATLA, BTLMENU_PAGE_MOVE, BTLMENU_PAGE_MULTIPLAYER,
     BTLMENU_PAGE_OPTION, BTLMENU_PAGE_MANUAL, BTLMENU_PAGE_QUIT, BTLMENU_PAGE_NONE},
    {BTLMENU_PAGE_ITEM, BTLMENU_PAGE_WEAPON, BTLMENU_PAGE_CHARA, BTLMENU_PAGE_ATLA, BTLMENU_PAGE_MOVE, BTLMENU_PAGE_SAVE,
     BTLMENU_PAGE_MULTIPLAYER, BTLMENU_PAGE_OPTION, BTLMENU_PAGE_MANUAL, BTLMENU_PAGE_QUIT},
}};

/** The page of the ring's row `index` in `menu_mode`; BTLMENU_PAGE_NONE past its rows. */
inline int RingPage(int menu_mode, int index) {
    const int mode = menu_mode == BATTLE_MENU_MODE_DUNGEON ? 0 : 1;
    return index >= 0 && index < kRingRowCount[mode] ? kRingRows[mode][index] : BTLMENU_PAGE_NONE;
}

/** The ring row that holds `page` in `menu_mode`, or -1. */
inline int RingRowOf(int menu_mode, int page) {
    const int mode = menu_mode == BATTLE_MENU_MODE_DUNGEON ? 0 : 1;
    for (int i = 0; i < kRingRowCount[mode]; i++) {
        if (kRingRows[mode][i] == page) {
            return i;
        }
    }
    return -1;
}

} // namespace dc::battlemenu
