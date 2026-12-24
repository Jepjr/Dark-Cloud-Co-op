#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

// coop-itemloss: the party's lists (what is carried, not where it lies) as players change them in different places (coop_items.cpp).
namespace dc::game {
struct ITEM_PACK;
}

namespace coop {

constexpr std::uint32_t kItemsMagic = 0x44435757; // the worlds' own messages (coop_worlds.cpp kMagic)
constexpr int           kItemMsgBytes = 288;

bool ItemsOwn(int list); // whether that list goes this way (ItemList), else slot by slot (coop_worlds.cpp slotsync)
// v04 itemsbyid: each kind item 13 put on ids, with its twin (DC_COOP_MUTATE=<name>: slot by slot, as before)
enum class ItemKind { Bags, Ring, Purses };
bool ItemsOwnKind(ItemKind kind);
// coop-v04-itemsapart: a bag on ids keeps its count of carried things itself on each copy; no slot record carries it (coop_worlds.cpp, the bag headers)
bool ItemsCountBag();
void ItemsRecount(dc::game::ITEM_PACK &pack); // retail's count of a pack's carried things
void ItemsTick(bool apart, bool in_game);   // each tick, at one point of it on every copy
void ItemsApart();                          // this copy goes apart from its group
void ItemsTellPending(bool apart);          // before this copy takes another's state: what it changed is known and told now (CoopWorldsTellPending)
void ItemsForget();                         // this copy, not linked, starts another game or loads a save: what waited was the last one's
void ItemsLoaded();                         // player 1 loaded a save: another world
std::vector<unsigned char> ItemsBytes(int loads = 0); // with the load a joining player (loads) starts from
void ItemsTake(const unsigned char *data, std::size_t size);
bool ItemsFit(std::size_t size); // whether ItemsTake's bytes are this build's lists: asked before anything of the load they came with is taken
void ItemsBagGiven(int player, const std::function<void()> &give); // around give, which puts another profile's bag and purse in that player's seat
// coop-newcopy: a gift from another world into player's bag (put does it: false, the bag is full). Its number makes the thing's id, the same wherever the gift
// comes, so given again, to a copy or a load that has it or had it and used it up, it is not put (Had). DC_COOP_MUTATE=gift_no_id (twin): an id as any new thing's
enum class Gift { Full, Put, Had };
Gift ItemsGift(int player, std::uint32_t gift, int item, const std::function<bool()> &put);
void ItemsJoinTake(const unsigned char *data, std::size_t size); // a catch-up's J: the host's ids with its town's list; what this copy knows kept
bool ItemsReceive(int from, const void *data, int size);
// coop-netleft: whether a record another copy sent (a bag's or ring's item, an attachment, a weapon with what is set in it) is of an item the
// game has, of the kind that list holds, or empty. False: said as refused; the game's menus look such a number up and read through nothing.
enum class RecordKind { Item, Attachment, Weapon };
bool ItemRecordFits(RecordKind kind, const void *record, std::size_t size, const char *what);
void ItemsSay(long long tick); // pt0305: at a desync, the ids' state (world, chain, gone, each list's ids) on stderr

} // namespace coop
