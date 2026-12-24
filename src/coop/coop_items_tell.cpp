// coop-itemloss: what this copy has heard of the party's lists, what it tells the others of them, and what it has its group put in by its commands
// (the lists themselves and their ids: coop_items.cpp, every copy alike).

#include "coop/coop_items_held.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp" // kMaxPlayers
#include "coop/coop_core.hpp" // Mutated
#include "coop/coop_state.hpp"
#include "coop/coop_worlds.hpp" // coop-v04-itemsapart: CoopWorldsJoinerBagWaits
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp"
#include "coop/netplay_socket.hpp"

using namespace coop;
using namespace coop::items;

namespace {

struct Known {
    std::int32_t               list = 0;
    std::int32_t               rev = 0;
    bool                       gone = false;
    bool                       together = false; // seen first in a group this copy plays in: not told it yet what to do with it (ItemsApart)
    std::uint8_t               has = 0;          // the players who have it so (bit player - 1)
    std::int64_t               put = -1;         // the tick this copy put it into its group's commands
    std::vector<std::uint32_t> record;
};
std::unordered_map<std::uint64_t, Known> g_known;
COOP_LOCAL(g_known, "what this copy has heard of; into the group by its commands alone");
std::uint32_t g_known_world = 0;
COOP_LOCAL(g_known_world, "the world g_known is of");
std::int64_t g_tick = 1000;
COOP_LOCAL(g_tick, "this copy's own clock for what it tells again");
bool g_own_world = false;
COOP_LOCAL(g_own_world, "this copy went apart: its ids are its own from its next tick alone");

#pragma pack(push, 1)
struct ItemMsg {
    std::uint32_t magic, player, kind, world;
    std::uint64_t uid;
    std::int32_t  list, rev, gone, words;
    std::uint32_t record[kWords];
};
#pragma pack(pop)
constexpr std::uint32_t kTold = 0x4D455449, kTaken = 0x4B434149;
static_assert(sizeof(ItemMsg) == kItemMsgBytes);

void QueuePut(std::uint64_t uid, Known &k) {
    NetCommand    command;
    std::uint32_t words[2 + kWords] = {};
    int           got = 0;

    k.put = g_tick;
    std::memcpy(words, &uid, sizeof uid);
    if (!k.gone) {
        std::copy(k.record.begin(), k.record.end(), words + 2);
    }
    command.kind = kCmdItem;
    command.b = (std::uint16_t) (k.list | (k.gone ? 1 : 0) << 8);
    command.c = (std::uint32_t) k.rev;
    NetplayQueueCommand(command);
    for (int w = 0; w < (int) std::size(words); w++) {
        if (words[w] != 0) {
            command.a = 1;
            command.b = (std::uint16_t) w;
            command.c = words[w];
            NetplayQueueCommand(command);
            got++;
        }
    }
    command.a = 2;
    command.b = 0;
    command.c = (std::uint32_t) got;
    NetplayQueueCommand(command);
}

std::uint8_t Group() {
    std::uint8_t group = (std::uint8_t) (1u << LinkedAs().or_host().slot());

    for (const PlayerNum p : Players()) {
        group |= NetplayPlayerInCopies(p) ? (std::uint8_t) (1u << p.slot()) : (std::uint8_t) 0;
    }
    return group;
}

// This world's lists and what this copy knows, each way.
void Compare(CUserStatus *party, bool apart, bool put) {
    std::unordered_set<std::uint64_t> here, as_known, gone(std::begin(Lists().gone), std::end(Lists().gone));
    const std::uint8_t                group = Group();
    // (one of a group's copies is enough: the next ones wait to see it done)
    const int                         wait = NetplayLinkUp() ? 60 * LinkedAs().or_host().slot() : 0;

    if (g_known_world != Lists().world) {
        g_known.clear();
        g_known_world = Lists().world;
    }
    for (int list = 0; list < kLists; list++) {
        for (int i = 0; i < kPlaces[list]; i++) {
            const Place  &p = Lists().place[First(list) + i];
            std::uint32_t record[kWords];

            if (p.uid == 0 || !Read(party, list, i, record)) {
                continue;
            }
            here.insert(p.uid);
            const auto [it, fresh] = g_known.try_emplace(p.uid);
            Known                     &k = it->second;
            std::vector<std::uint32_t> now(record, record + ListWords(list));

            if (fresh || (!k.gone && Later(p.rev, now, k.rev, k.record))) {
                k.together = !apart;
                k.list = list;
                k.rev = p.rev;
                k.record = std::move(now);
                k.has = group;
                k.put = -1;
                as_known.insert(p.uid);
            } else if (!k.gone && k.rev == p.rev && k.record == now) {
                k.has |= group;
                k.put = -1;
                as_known.insert(p.uid);
            }
        }
    }
    for (const Change &c : Lists().changes) { // v04 itemsbyid: the purse changes this world made or took
        if (c.uid == 0) {
            continue;
        }
        const auto [it, fresh] = g_known.try_emplace(c.uid);
        Known     &k = it->second;

        if (fresh) {
            k.together = !apart;
            k.list = kPurses;
            k.record = {(std::uint32_t) c.player, (std::uint32_t) c.d};
            k.has = group;
        }
        k.has |= group;
        k.put = -1;
    }
    for (const std::uint64_t uid : gone) {
        if (uid != 0) {
            Known &k = g_known[uid];

            k.has = k.gone ? (std::uint8_t) (k.has | group) : group;
            k.gone = true;
            k.put = -1;
        }
    }
    for (auto it = g_known.begin(); put && it != g_known.end();) {
        Known     &k = it->second;
        const bool in = here.count(it->first) != 0;
        // (DC_COOP_MUTATE=items_put_again, the bag and purse row's twin: no once: a bag's thing or a purse's change is lacking wherever it is)
        const bool again = (k.list == kPurses || IsBag(k.list)) && !k.gone && !k.together && Mutated("items_put_again");
        const bool lacks = again || (k.list == kPurses ? !Changed(it->first) : k.gone ? in : gone.count(it->first) == 0 && as_known.count(it->first) == 0);

        if (!lacks) {
            ++it;
            continue;
        }
        if (k.together) { // (a resync's: that state is this group's, what this copy alone made of it was never there)
            it = g_known.erase(it);
            continue;
        }
        // (DC_COOP_MUTATE=items_bag_waits_for_host, the DCO-760 row's met check's twin: another player's bag thing this world lacks waits for a
        // group with player 1 in it, as the slot sync's apart records did: two players met without him have not got each other's)
        if (IsBag(k.list) && !k.gone && Mutated("items_bag_waits_for_host") && !NetplayPlayerInCopies(kHost)) {
            ++it;
            continue;
        }
        // coop-v04-itemsapart: a thing or a purse change of a player whose join waits (loaded in, not linked) goes in once its join has queued its
        // profile's bag: these commands come after the bag's on every copy. Put at once, it went into the seat's bag the profile's bag then took the
        // place of: the thing was gone from every copy. DC_COOP_MUTATE=items_before_join_bag (twin): at once, as before.
        if (const int owner = IsBag(k.list) ? BagPlayer(k.list) : k.list == kPurses && !k.record.empty() ? (int) k.record[0] : 0;
            CoopWorldsJoinerBagWaits(owner) && !Mutated("items_before_join_bag")) {
            ++it;
            continue;
        }
        if (k.put < 0) {
            k.put = g_tick + wait - kAgain;
        }
        const Place *list = k.list < kLists ? Lists().place + First(k.list) : nullptr;
        const bool   room = in || k.gone || list == nullptr || std::any_of(list, list + Room(party, k.list), [](const Place &p) { return p.uid == 0; });

        if (g_tick - k.put >= kAgain && room) { // (a full list: it waits here till there is room)
            QueuePut(it->first, k);
        }
        ++it;
    }
}

void Tell(PlayerNum to, const ItemMsg &msg) {
    if (NetplayLinkUp() || LinkedAs() == kHost) {
        NetplaySendToPlayer(to, &msg, sizeof msg);
    } else {
        NetSocketSend(&msg, sizeof msg); // (apart: player 1)
    }
}

// Test hook DC_WORLDS_TEST_PART_LOSE=1: the first building this copy tells of is not sent, as a lost packet; it goes half a second later.
bool TestLoses(const Known &k) {
    COOP_LOCAL_FN(test) static bool done = false;

    if (done || !IsTown(k.list) || !TestEnvOn("DC_WORLDS_TEST_PART_LOSE")) {
        return false;
    }
    done = true;
    std::fprintf(stderr, "worlds: test: this copy loses its send of Georama part (town %d%s)\n", k.list - kTowns, k.gone ? ", gone" : "");
    return true;
}

// What the players elsewhere have not got, till they say so: player 1 to everyone apart from him, another to player 1 (a group's leader for it).
void TellAll() {
    std::uint8_t to = 0;

    if (LinkedAs() == kHost) {
        // (coop-itemloss2: and a group playing without him, which heard of his only as he came back)
        to = (std::uint8_t) (NetplayApartFromHost() | (NetplayHostRelaysOnly() ? NetplayHostlessCopies() : 0));
        // (DC_COOP_MUTATE=items_apart_one_told, the two-apart key row's twin (test_sixapart): of several players apart he tells the first alone)
        to = Mutated("items_apart_one_told") ? (std::uint8_t) (to & (~to + 1u)) : to;
    } else if (!NetplayLinkUp() || (NetplayHostlessLeader() == LinkedAs().or_host().slot() + 1 && !Mutated("items_group_untold"))) {
        // (DC_COOP_MUTATE=items_group_untold, the house key row's twin: a group playing without player 1 tells him nothing till a copy of it is alone)
        to = 1;
    }
    int budget = 24; // (the rest at the next half second)

    for (auto it = g_known.begin(); to != 0 && budget > 0 && it != g_known.end(); ++it) {
        const Known &k = it->second;

        for (const PlayerNum p : Players()) {
            if ((to & ~k.has & (1u << p.slot())) == 0) {
                continue;
            }
            ItemMsg msg{};

            msg.magic = kItemsMagic;
            msg.player = (std::uint32_t) LinkedAs().or_host().slot() + 1;
            msg.kind = kTold;
            msg.world = Lists().world;
            msg.uid = it->first;
            msg.list = k.list;
            msg.rev = k.rev;
            msg.gone = k.gone ? 1 : 0;
            msg.words = (std::int32_t) k.record.size();
            std::copy(k.record.begin(), k.record.end(), msg.record);
            budget--;
            if (TestLoses(k)) {
                continue;
            }
            Tell(p, msg);
        }
    }
}

} // namespace

namespace coop {

void ItemsTick(bool apart, bool in_game) {
    CUserStatus *party = Party();

    if (party == nullptr) {
        return;
    }
    if (g_own_world && !NetplayLinkUp() && !NetplayNoLockstep()) {
        NetCommand command;

        g_own_world = false;
        command.kind = kCmdItem;
        command.a = 3;
        command.b = (std::uint16_t) std::random_device{}();
        command.c = std::random_device{}();
        NetplayQueueCommand(command);
    }
    const std::uint64_t chain = Lists().chain;
    const std::uint32_t gone = Lists().gone_n;

    Look(party);
    g_tick++;
    if (!in_game) {
        g_known.clear(); // (nobody else in the game, or its state not here yet)
        return;
    }
    // Test hook (DC_COOP_TEST_ITEMS_DUE_AT_LINK=1): the half second's compare also falls on every tick of a link that waits for its state (by
    // itself it does about once in thirty links: test_p3join's given-up join, red now and then).
    static const bool at_link = TestEnvOn("DC_COOP_TEST_ITEMS_DUE_AT_LINK");
    const bool        due = g_tick % 30 == 0 || (at_link && NetplayAwaitsState());

    if (due || chain != Lists().chain || gone != Lists().gone_n) {
        Compare(party, apart, due && !NetplayNoLockstep());
    }
    if (due) {
        TellAll();
    }
}

// coop-v04-tellpending: this copy is about to take another copy's state (a catch-up's checkpoint, a resync, a state set): what it changed
// since its last look is looked at, known and told now, not at the next half second's tell, which comes after the take has put the other's
// lists in place of its own (the change gone from every copy: a key ring's key set apart as the merge began, test_apart's last-blob row).
// Known, this copy's own puts it into the group's lockstep once there (Compare), or player 1 does from its tell, as for any other change.
void ItemsTellPending(bool apart) {
    CUserStatus *party = Party();

    if (party == nullptr) {
        return;
    }
    Look(party);
    Compare(party, apart, false);
    TellAll();
}

void ItemsApart() {
    CUserStatus *party = Party();

    if (party == nullptr) {
        return;
    }
    Look(party);
    Compare(party, true, false);
    for (auto &[uid, k] : g_known) {
        k.together = false;
        k.put = -1;
    }
    g_own_world = true;
}

std::vector<unsigned char> ItemsBytes() {
    const auto *at = reinterpret_cast<const unsigned char *>(&Lists());

    return {at, at + sizeof Lists()};
}

void ItemsTake(const unsigned char *data, std::size_t size) {
    TakeLists(data, size);
    g_known.clear();
    g_own_world = true;
}

// coop-arrivaldesync: her catch-up's J takes the host's town list (the last blob's Georama), so its ids too: hers were her replay's, the
// list under them his (OUT OF SYNC at the first compare, g_held, and no resync carried it back). What she knows and tells stays hers:
// what she got apart is still told till the group has it.
void ItemsJoinTake(const unsigned char *data, std::size_t size) {
    TakeLists(data, size);
}

bool ItemsReceive(int from, const void *data, int size) {
    ItemMsg msg;

    if (size != (int) sizeof msg) {
        return false;
    }
    std::memcpy(&msg, data, sizeof msg);
    if (msg.magic != kItemsMagic || (msg.kind != kTold && msg.kind != kTaken) || from < 1 || from > kMaxPlayers) {
        return false;
    }
    if (msg.list < 0 || msg.list > kPurses || msg.words < 0 || msg.words > kWords || msg.uid == 0) {
        return true;
    }
    if (msg.kind == kTold && msg.gone == 0 && !RecordFits(msg.list, msg.record, (std::size_t) msg.words)) {
        return true; // (coop-netleft: neither known here nor told on)
    }
    const std::uint8_t         theirs = (std::uint8_t) (1u << (from - 1));
    std::vector<std::uint32_t> record(msg.record, msg.record + msg.words);

    if (msg.kind == kTaken) {
        if (const auto it = g_known.find(msg.uid); it != g_known.end() && it->second.rev == msg.rev && (int) it->second.gone == msg.gone) {
            it->second.has |= theirs;
        }
        return true;
    }
    if (msg.world == Lists().world) {
        const auto [it, fresh] = g_known.try_emplace(msg.uid);
        Known     &k = it->second;

        if (fresh || (!k.gone && (msg.gone != 0 || Later(msg.rev, record, k.rev, k.record)))) {
            std::fprintf(stderr, "items: player %d tells of %016llx (list %d, item %d%s)\n", from, (unsigned long long) msg.uid, msg.list,
                         msg.words > 0 ? (int) (std::int16_t) msg.record[0] : -1, msg.gone != 0 ? ", gone" : "");
            k.list = msg.list;
            k.rev = msg.rev;
            k.gone = msg.gone != 0;
            k.record = std::move(record);
            k.has = 0;
            k.together = false;
        }
        k.has |= theirs;
    }
    msg.kind = kTaken;
    msg.player = (std::uint32_t) LinkedAs().or_host().slot() + 1;
    for (const PlayerNum p : Players()) {
        if (p.slot() + 1 == from) {
            Tell(p, msg);
        }
    }
    return true;
}

} // namespace coop
