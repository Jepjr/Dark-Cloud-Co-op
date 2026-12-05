#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// coop-itemloss: the party's lists (what is carried, not where it lies) as players change them in different places (coop_items.cpp).
namespace coop {

constexpr std::uint32_t kItemsMagic = 0x44435757; // the worlds' own messages (coop_worlds.cpp kMagic)
constexpr int           kItemMsgBytes = 288;

bool ItemsOwn(int list); // whether that list goes this way (ItemList), else slot by slot (coop_worlds.cpp slotsync)
void ItemsTick(bool apart, bool in_game);   // each tick, at one point of it on every copy
void ItemsApart();                          // this copy goes apart from its group
void ItemsLoaded();                         // player 1 loaded a save: another world
std::vector<unsigned char> ItemsBytes(); // with the load a joining player starts from
void ItemsTake(const unsigned char *data, std::size_t size);
void ItemsJoinTake(const unsigned char *data, std::size_t size); // a catch-up's J: the host's ids with its town's list; what this copy knows kept
bool ItemsReceive(int from, const void *data, int size);
void ItemsSay(long long tick); // pt0305: at a desync, the ids' state (world, chain, gone, each list's ids) on stderr

} // namespace coop
