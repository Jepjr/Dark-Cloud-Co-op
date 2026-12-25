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
constexpr int           kBags = 14;              // v04 itemsbyid: from here on each player's bag (14 + player - 1), at its home always
constexpr int           kRingList = 20;          // the party's key ring (coop::SharedRing)
// (no list: atla chips, put on every copy by the progress channel, both worlds alike; the house's storage, the host's alone apart, the
// others' moves by its answers: coop_storage.cpp)
constexpr int           kLists = 21;
constexpr int           kMost = 130;             // the longest list's places
constexpr int           kPlaces[kLists] = {43, 11, 11, 11, 11, 11, 11, 6, kMost, kMost, kMost, kMost, kMost, kMost,
                                           103, 103, 103, 103, 103, 103, 103};
// (the places past it are the game's own for one thing too many; a bag's room is its size, Room())
constexpr int           kRoom[kLists] = {40, 10, 10, 10, 10, 10, 10, 0, 128, 128, 128, 128, 128, 128,
                                         0, 0, 0, 0, 0, 0, 103};
constexpr bool          IsTown(int list) { return list >= kTowns && list < kBags; }
constexpr bool          IsBag(int list) { return list >= kBags && list < kBags + 6; }
constexpr int           BagPlayer(int list) { return list - kBags + 1; }
constexpr bool          InSave(int list) { return IsTown(list); } // (lists read through SaveData)
// a list whose things never change into another (a used one is gone, a new one new): its places keep an id only for the same item
constexpr bool          SameItemOnly(int list) { return list == 0 || list >= kBags; }
constexpr int           First(int list) {        // where a list's places begin
    int at = 0;

    for (int i = 0; i < list; i++) {
        at += kPlaces[i];
    }
    return at;
}
constexpr std::size_t   kPutsWaiting = 36;       // no more is queued with so many of this copy's commands waiting (they are looked at each 30 ticks)
constexpr int           kAgain = 120;            // ticks till a command not seen done goes again
constexpr int           kGone = 1024;
constexpr int           kChanges = 256;
constexpr int           kPurses = 21;            // (not a list of places: a told change to a purse; its record: player, d)

struct Place {
    std::uint64_t uid; // 0: empty
    std::uint32_t sum; // of its record, to see it changed
    std::uint16_t rev; // how often it changed
    std::int16_t  item;
};

struct Change {
    std::uint64_t uid;
    std::int32_t  player, d;
};

struct Held {
    std::uint64_t chain; // the next id comes from it; 0: the lists not looked at yet
    std::uint32_t world; // another one after each save player 1 loads
    std::uint32_t gone_n;
    Place         place[First(kLists)];
    std::uint64_t gone[kGone];
    // v04 itemsbyid: gilda. A purse's change is the thing told ("d to player p's purse", an id of its own), put once: each purse as this
    // world last saw it, and the changes put here (a ring, as gone)
    std::int32_t  purse[6]; // (-1: not seen yet)
    std::uint32_t changes_n, unused; // (no padding the sums or a state set could differ in)
    Change        changes[kChanges];
};
const Held  &Lists();
CUserStatus *Party();
int          ListWords(int list);
bool         ListOwn(int list); // coop-forcedkeep: whether that list goes by ids
bool         RecordFits(int list, const std::uint32_t *record, std::size_t words); // coop-netleft: a told thing's record, for that list
int          Room(const CUserStatus *party, int list); // the places a thing may be put in
bool         Read(const CUserStatus *party, int list, int i, std::uint32_t *out); // the thing in a place and its record; false: an empty place
void         Look(const CUserStatus *party);
bool         Changed(std::uint64_t uid); // a purse change put in this world already                                       // the lists against what they last held
void         TakeLists(const unsigned char *data, std::size_t size);
bool         IsGone(std::uint64_t uid); // of the last things gone from this world
void         LetGo(std::uint64_t uid); // coop-waitingsave: gone from this world, in no list of it (player 1's copy, before all take its state)
std::uint64_t GiftId(std::uint32_t gift); // the id of a gift's thing in this world
// Whether a is the later of two states of one thing (two players changed it apart: one of them, the same everywhere).
inline bool Later(int rev, const std::vector<std::uint32_t> &a, int than_rev, const std::vector<std::uint32_t> &b) {
    return rev != than_rev ? rev > than_rev : a > b;
}


} // namespace coop::items
