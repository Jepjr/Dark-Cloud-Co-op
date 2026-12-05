#pragma once

// coop-itemloss: what coop_items.cpp (the lists, every copy alike) shows coop_items_tell.cpp (what this copy knows and tells).
#include "coop/coop_items.hpp"
#include "coop/game_ns.hpp"

#include "itemdata.hpp"
#include "dun/gameloop.hpp"
#include "userstatus.hpp"

using namespace dc::game;

namespace coop::items {

constexpr int           kWords = 62;             // the longest record, a weapon's
constexpr int           kEquipped = 7;           // which of its weapons each character holds, by that weapon's id (uid: character + 1)
constexpr int           kTowns = 8;              // from here on (coop-itemloss2): what stands in each town, in its save's packed list
constexpr int           kLists = 14;             // the carried attachments, each character's weapons, those, the towns
constexpr int           kMost = 130;             // the longest list's places
constexpr int           kPlaces[kLists] = {43, 11, 11, 11, 11, 11, 11, 6, kMost, kMost, kMost, kMost, kMost, kMost};
constexpr int           kRoom[kLists] = {40, 10, 10, 10, 10, 10, 10, 0, 128, 128, 128, 128, 128, 128}; // (the places past it are the game's own for one thing too many)
constexpr int           First(int list) {        // where a list's places begin
    int at = 0;

    for (int i = 0; i < list; i++) {
        at += kPlaces[i];
    }
    return at;
}
constexpr int           kAgain = 120;            // ticks till a command not seen done goes again
constexpr int           kGone = 1024;

struct Place {
    std::uint64_t uid; // 0: empty
    std::uint32_t sum; // of its record, to see it changed
    std::uint16_t rev; // how often it changed
    std::int16_t  item;
};

struct Held {
    std::uint64_t chain; // the next id comes from it; 0: the lists not looked at yet
    std::uint32_t world; // another one after each save player 1 loads
    std::uint32_t gone_n;
    Place         place[First(kLists)];
    std::uint64_t gone[kGone];
};
const Held  &Lists();
CUserStatus *Party();
int          ListWords(int list);
bool         Read(const CUserStatus *party, int list, int i, std::uint32_t *out); // the thing in a place and its record; false: an empty place
void         Look(const CUserStatus *party);                                       // the lists against what they last held
void         TakeLists(const unsigned char *data, std::size_t size);
// Whether a is the later of two states of one thing (two players changed it apart: one of them, the same everywhere).
inline bool Later(int rev, const std::vector<std::uint32_t> &a, int than_rev, const std::vector<std::uint32_t> &b) {
    return rev != than_rev ? rev > than_rev : a > b;
}


} // namespace coop::items
