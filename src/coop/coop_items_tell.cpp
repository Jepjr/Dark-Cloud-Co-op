// coop-itemloss: what this copy has heard of the party's lists, what it tells the others of them, and what it has its group put in by its commands
// (the lists themselves and their ids: coop_items.cpp, every copy alike).

#include "coop/coop_items_held.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp" // kMaxPlayers
#include "coop/coop_core.hpp" // Mutated
#include "coop/coop_inventory.hpp" // coop-waitingsave: ProfileBagOwner
#include "coop/coop_state.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp"
#include "coop/netplay_socket.hpp"
#include "main.hpp" // coop-waitingsave: GAME_MODE_EDIT

namespace dc::game {
extern s32 mode;
}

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
    bool                       had = false;     // a purse's change: this copy's world has it in its sum already, also once its list of the last 256 has let it go
    std::uint32_t              nth = 0;         // a purse's change: its place in the order this copy heard of them, or first saw them in its world's list
    bool                       listed = false;  // a purse's change: seen in its world's list once
    std::uint8_t               said = 0;        // a purse's change: the players who said themselves that it is in their sum, in a world of their own (bit player - 1)
    std::int64_t               told = 0;        // a purse's change: the tick this copy last told a player of it (0: never)
    bool                       homeless = false; // coop-forcedkeep: this copy alone knew of it (ItemsWaits), in no list yet: player 1 is told, linked too
    std::string                owner;            // coop-waitingsave: a bag's thing: the profile whose bag it was for as this copy first knew of it
    std::vector<std::uint32_t> record;
};
std::unordered_map<std::uint64_t, Known> g_known;
COOP_LOCAL(g_known, "what this copy has heard of; into the group by its commands alone");
std::vector<ItemWaiting> g_saved;
COOP_LOCAL(g_saved, "player 1's copy: what waits in no list and for nobody who plays (a loaded save's, a profile's not playing); into the group by commands alone");
std::uint32_t g_known_world = 0;
COOP_LOCAL(g_known_world, "the world g_known is of");
std::int64_t g_tick = 1000;
COOP_LOCAL(g_tick, "this copy's own clock for what it tells again");
bool g_own_world = false;
COOP_LOCAL(g_own_world, "this copy went apart: its ids are its own from its next tick alone");
std::uint32_t g_nth = 0;
COOP_LOCAL(g_nth, "this copy's own count of the purse changes it has heard of (Known::nth)");
std::uint8_t g_state_of = 1;
COOP_LOCAL(g_state_of, "the player whose state this copy took last, or is about to take (bit player - 1)");
std::uint8_t g_sum_of = 0;
COOP_LOCAL(g_sum_of, "the player whose purses' sums this copy's world took last and still shares (bit player - 1); 0: its own");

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
    // (coop-lostword: one command goes a tick, so it is in once those waiting are: seen not done from then on, not from now)
    k.put = g_tick + (Mutated("items_queued_again") ? 0 : (std::int64_t) NetplayCommandsWaiting());
}

std::uint8_t Group() {
    std::uint8_t group = (std::uint8_t) (1u << LinkedAs().or_host().slot());

    for (const PlayerNum p : Players()) {
        group |= NetplayPlayerInCopies(p) ? (std::uint8_t) (1u << p.slot()) : (std::uint8_t) 0;
    }
    return group;
}

// Whether this world's purse changes go on from those this copy looked at last. Not so: another copy's state took their place (a merge, a catch-up, a resync).
bool ChangesGoOn() {
    COOP_LOCAL_FN(cache) static std::vector<Change> seen(kChanges);
    COOP_LOCAL_FN(cache) static std::uint32_t       seen_n = 0;
    const Held                                     &lists = Lists();
    bool                                            on = lists.changes_n - seen_n < (std::uint32_t) kChanges;

    for (std::uint32_t i = lists.changes_n; on && i != seen_n + kChanges; i++) { // (the places nothing was written to since)
        on = seen[i % kChanges].uid == lists.changes[i % kChanges].uid;
    }
    seen.assign(std::begin(lists.changes), std::end(lists.changes));
    seen_n = lists.changes_n;
    return on;
}

// coop-waitingsave: the profile whose bag a list is now ("": no bag, or a bag nobody has named). (A joiner's bag is in its seat before anything of
// theirs is heard: coop-bagload2.)
std::string OwnerNow(int list) {
    return IsBag(list) ? ProfileBagOwner(BagPlayer(list)) : std::string();
}

// The things this copy knows that are in no list of this world and not gone: no room yet, or on their way in.
std::vector<std::uint64_t> InNoList() {
    std::unordered_set<std::uint64_t> has(std::begin(Lists().gone), std::end(Lists().gone));
    std::vector<std::uint64_t>        out;

    for (const Place &p : Lists().place) {
        has.insert(p.uid);
    }
    for (const auto &[uid, k] : g_known) {
        if (g_known_world == Lists().world && !k.gone && !k.together && k.list < kLists && k.list != kEquipped && has.count(uid) == 0) {
            out.push_back(uid);
        }
    }
    return out;
}

// What the save held and what was set aside for a profile not playing: known as any other thing from the moment its list is there (a bag's: its
// profile plays and has their bag), so Compare puts it in once there is room. Its id is new: a load makes a world whose ids are all new.
// DC_COOP_MUTATE=waiting_by_seat (twin): a bag's thing to whoever has the seat it was for.
void TakeSaved() {
    if (ThisCopyJoins() || (dc::game::mode != GAME_MODE_EDIT && dc::game::mode != GAME_MODE_DUNGEON)) {
        return;
    }
    for (auto it = g_saved.begin(); it != g_saved.end();) {
        int list = it->list;

        if (IsBag(list) && !Mutated("waiting_by_seat")) {
            const int seat = ProfileBagOwner(BagPlayer(list)).empty() ? BagPlayer(list) : 0;
            const int player = it->owner.empty() ? seat : ProfileBagPlayer(it->owner);

            list = player != 0 ? kBags + player - 1 : -1;
        }
        if (list < 0) {
            ++it;
            continue;
        }
        const std::uint64_t uid = (std::uint64_t) std::random_device{}() << 32 | std::random_device{}() | 1;
        Known              &k = g_known[uid];

        k = Known{};
        k.list = list;
        k.rev = it->rev;
        k.owner = it->owner;
        k.record = std::move(it->record);
        std::fprintf(stderr, "items: %016llx (list %d, item %d) waited in the save or for its player: it goes in once there is room\n", (unsigned long long) uid, list,
                     (int) (std::int16_t) (k.record[0] & 0xFFFF));
        it = g_saved.erase(it);
    }
}

// The player whose state this copy takes: its catch-up's source; at a resync its group's leader.
std::uint8_t StateOf() {
    const MaybePlayer source = NetplayCatchSourceTaken();
    const MaybePlayer from = source.has() ? source : MaybePlayer{NetplayGroupResident()};

    return (std::uint8_t) (1u << from.or_host().slot());
}

// What this world's list may have let go of: the changes this copy heard of before this one (Known::nth). 0: none, the list is not full. A change newer
// than it that the list has not got is not in the sum. (Not the oldest in the list but one near it: two worlds have the same changes in slightly other
// orders. One this copy does not know: any may be gone.)
std::uint32_t LetGoBefore() {
    constexpr std::uint32_t kOrdersDiffer = 64;
    const Held             &lists = Lists();

    if (lists.changes_n <= (std::uint32_t) kChanges) {
        return 0;
    }
    const auto it = g_known.find(lists.changes[(lists.changes_n + kOrdersDiffer) % kChanges].uid);

    return it != g_known.end() ? it->second.nth : UINT32_MAX;
}

// Whether this copy plays in one world with those players: in its group, or its catch-up plays theirs.
bool OneWorld(std::uint8_t players, std::uint8_t group) {
    const MaybePlayer source = NetplayCatchSourceTaken();

    return (group & players) != 0 || (source.has() && (players & (1u << source.get().slot())) != 0);
}

// coop-purse41: what this copy knows of the purses' changes, before its world's list is read: the list forgets all but the last 256, this does not.
// A "has" bit of a purse's change says it is in the sum of that player's world, never that the player has only heard of it (Shared).
void KnownPurses(std::uint8_t group) {
    const bool          on = ChangesGoOn();
    const std::uint8_t  own = (std::uint8_t) (1u << LinkedAs().or_host().slot()), others = (std::uint8_t) (group & ~own);
    const std::uint32_t let_go = on ? 0 : LetGoBefore();
    std::uint8_t        from = g_state_of;
    int                 known = 0, in = 0;

    // (into a group without player 1 by a link of his: it is that group's state)
    from = others != 0 && (group & from) == 0 ? (std::uint8_t) (others & (~others + 1u)) : from;
    // (DC_COOP_MUTATE=purse_state_of_nobody, player 1's return's twin: whose state it is does not count: every change let go is lacking)
    from = Mutated("purse_state_of_nobody") ? (std::uint8_t) 0 : from;
    for (auto &[uid, k] : g_known) {
        if (k.list != kPurses) {
            continue;
        }
        if (!on) {
            // (another copy's state took this one's place. In its sum: what its player has, unless the list would still show it. Player 1 not in
            // that group: also what he has and the list may have let go: it was put in there long ago, by his telling. coop-lostword: and what the state's
            // player said is in his sum, whatever this copy's own list showed since: it takes in what it hears in an order of its own, so one put in here
            // last may be long gone from his list. It was taken for lacking and added twice. DC_COOP_MUTATE=purse_own_order (twin): as before)
            const bool old = k.nth < let_go;

            k.had = ((k.has & from) != 0 && (old || !k.listed || ((k.said & from) != 0 && !Mutated("purse_own_order")))) || (own != 1 && (k.has & 1) != 0 && old);
            known++;
            in += k.had ? 1 : 0;
        }
        // (one group, one world: it is in for all of them or for none)
        k.has = k.had ? (std::uint8_t) (k.has | group) : (std::uint8_t) (k.has & ~group);
        k.said = k.had ? k.said : (std::uint8_t) (k.said & ~group);
    }
    g_sum_of = !on ? (std::uint8_t) (from & ~own) : g_sum_of;
    g_sum_of = OneWorld(g_sum_of, group) ? g_sum_of : (std::uint8_t) 0;
    if (known > 0) {
        std::fprintf(stderr, "items: this copy (player %d) goes on from the purses of player bit %02x: of %d changes it knows, %d are in them and out of the list [link tick %lld]\n",
                     LinkedAs().or_host().slot() + 1, (unsigned) from, known, in, (long long) NetplayLinkTick());
    }
}

// Whether a player may be told of it, or answered that this copy has it: a purse's change once it is in this world's sum, not from the moment it is
// heard of. Till then nobody counts on it being here: a resync or a drop before this copy has put it in lost it.
bool Shared(const Known &k) {
    return k.list != kPurses || k.had;
}

// This world's lists and what this copy knows, each way. alone (with put): nobody else is in the game: only what this world lacks stays known.
void Compare(CUserStatus *party, bool apart, bool put, bool alone = false) {
    std::unordered_set<std::uint64_t> here, as_known, gone(std::begin(Lists().gone), std::end(Lists().gone));
    const std::uint8_t                group = Group();
    // (one of a group's copies is enough: the next ones wait to see it done)
    const int                         wait = NetplayLinkUp() ? 60 * LinkedAs().or_host().slot() : 0;

    if (g_known_world != Lists().world) {
        g_known.clear();
        g_known_world = Lists().world;
    }
    if (put && !g_saved.empty()) {
        TakeSaved();
    }
    KnownPurses(group);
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

            k.homeless = false;
            std::vector<std::uint32_t> now(record, record + ListWords(list));

            if (fresh || (!k.gone && Later(p.rev, now, k.rev, k.record))) {
                k.together = !apart;
                k.owner = fresh ? OwnerNow(list) : k.owner;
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
    for (std::uint32_t i = 0; i < (std::uint32_t) kChanges; i++) { // v04 itemsbyid: the purse changes this world made or took, the oldest first
        const Change &c = Lists().changes[(Lists().changes_n + i) % kChanges];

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
        k.nth = k.listed ? k.nth : ++g_nth;
        k.listed = true;
        k.had = true;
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
        // (DC_COOP_MUTATE=purse_put_forgotten, the purse row's twin: a change the list of 256 has let go is lacking, as before)
        const bool in_sum = k.list == kPurses && (Mutated("purse_put_forgotten") ? Changed(it->first) : k.had);
        const bool lacks = again || (k.list == kPurses ? !in_sum : k.gone ? in : gone.count(it->first) == 0 && as_known.count(it->first) == 0);

        if (!lacks) {
            it = alone ? g_known.erase(it) : std::next(it);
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
        if (k.put < 0) {
            k.put = g_tick + wait - kAgain;
        }
        const Place *list = k.list < kLists ? Lists().place + First(k.list) : nullptr;
        const bool   room = in || k.gone || list == nullptr || std::any_of(list, list + Room(party, k.list), [](const Place &p) { return p.uid == 0; });

        // (a full list: it waits here till there is room. coop-lostword: and only so many at a time: with more than some 20 to put in, each was queued
        // again every 120 ticks before its first turn came, and this player's own commands, his menu's, waited behind them all.
        // DC_COOP_MUTATE=items_queued_again (twin): all at once, and again, as before)
        if (g_tick - k.put >= kAgain && room && (NetplayCommandsWaiting() < kPutsWaiting || Mutated("items_queued_again"))) {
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

// Test hook DC_COOP_TEST_ITEM_WORD_LATE=1: what a player tells of the first purse change this copy hears of comes only once this copy has their sums.
struct HeldWord {
    int     from = 0;
    ItemMsg msg{};
};
HeldWord g_word_held;
COOP_LOCAL(g_word_held, "a test's: the word it holds back");

bool TestHoldsWord(int from, const ItemMsg &msg) {
    if (!TestEnvOn("DC_COOP_TEST_ITEM_WORD_LATE") || g_sum_of != 0 || (g_word_held.from != 0 && g_word_held.msg.uid != msg.uid)) {
        return false;
    }
    g_word_held = {from, msg};
    return true;
}

// coop-forcedkeep: what this copy alone knows of goes to player 1 also while linked: his copy writes the save, and goes on if this one's player quits.
// DC_COOP_MUTATE=no_room_hand_untold (twin): only once it is apart, as other things.
std::uint8_t ToldTo(const Known &k, std::uint8_t to) {
    return k.homeless && !k.gone && LinkedAs() != kHost && !Mutated("no_room_hand_untold") ? (std::uint8_t) (to | 1) : to;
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

    // (the purses' changes last, and of them those told longest ago first: one stays unanswered till it is in the other's sum, for good where a join was
    // given up, and must not keep the rest waiting)
    for (const bool purses : {false, true}) {
        std::vector<std::pair<const std::uint64_t, Known> *> tell;

        for (auto &known : g_known) {
            if ((known.second.list == kPurses) == purses && Shared(known.second) && (ToldTo(known.second, to) & ~known.second.has) != 0) {
                tell.push_back(&known);
            }
        }
        if (purses) {
            std::stable_sort(tell.begin(), tell.end(), [](const auto *a, const auto *b) { return a->second.told < b->second.told; });
        }
        for (auto it = tell.begin(); budget > 0 && it != tell.end(); ++it) {
            auto &[uid, k] = **it;

            k.told = g_tick;
            for (const PlayerNum p : Players()) {
                if ((ToldTo(k, to) & ~k.has & (1u << p.slot())) == 0) {
                    continue;
                }
                ItemMsg msg{};

                msg.magic = kItemsMagic;
                msg.player = (std::uint32_t) LinkedAs().or_host().slot() + 1;
                msg.kind = kTold;
                msg.world = Lists().world;
                msg.uid = uid;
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
    if (!g_saved.empty() && ThisCopyJoins() && NetplayLinkUp()) {
        g_saved.clear(); // (in another player's game: what a save of this copy's own held is not in it)
    }
    if (!in_game) { // (nobody else in the game, or its state not here yet)
        // (coop-waitkept: what waited for room as the last of them left is this world's still: it goes in once there is room. It was forgotten here)
        if (g_tick % 30 == 0 && (!g_known.empty() || !g_saved.empty())) {
            Compare(party, true, true, true);
        }
        return;
    }
    // Test hook (DC_COOP_TEST_ITEMS_DUE_AT_LINK=1): the half second's compare also falls on every tick of a link that waits for its state (by
    // itself it does about once in thirty links: test_p3join's given-up join, red now and then).
    static const bool at_link = TestEnvOn("DC_COOP_TEST_ITEMS_DUE_AT_LINK");
    // (DC_COOP_TEST_ITEMS_DUE_AT_LOAD=1: and on every tick that a loaded save's things are held aside: by itself about every second load made apart
    // has one between the save's reading and the menu's end)
    static const bool at_load = TestEnvOn("DC_COOP_TEST_ITEMS_DUE_AT_LOAD");
    const bool        due = g_tick % 30 == 0 || (at_link && NetplayAwaitsState()) || (at_load && !g_saved.empty());

    if (due || chain != Lists().chain || gone != Lists().gone_n) {
        // (coop-purse41: nor while this copy replays another's play to join it: what it lacks there may come yet, and its commands go out from J on)
        Compare(party, apart, due && !NetplayNoLockstep() && !NetplayCatchSourceTaken().has());
    }
    if (due) {
        TellAll();
    }
    if (g_sum_of != 0 && g_word_held.from != 0) {
        const HeldWord late = std::exchange(g_word_held, {});

        std::fprintf(stderr, "items: test: player %d's word of %016llx, held back, comes now\n", late.from, (unsigned long long) late.msg.uid);
        ItemsReceive(late.from, &late.msg, sizeof late.msg);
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
    g_state_of = StateOf();
}

void ItemsForget() {
    g_saved.clear();
    // (coop-waitingsave: a load that makes no new world, linked or alone: every copy takes player 1's state next, or as it comes back, and with it that
    // these are gone: another copy that knows of one would put it into the loaded game. Compare marks them so here, and they are told to those apart)
    for (const std::uint64_t uid : InNoList()) {
        LetGo(uid);
    }
    // (and a gift still on its way: what was sent in the last game is in its sender's bag again in this one, or in what its save has waiting. The word went on
    // to its friend all the same: two of it. DC_COOP_MUTATE=gift_over_load (twin): as before)
    if (!ThisCopyJoins() && !Mutated("gift_over_load")) {
        for (const GiftOnWay &gift : CoopWorldsGiftsOnWay()) {
            LetGo(GiftId(gift.gift));
        }
        CoopWorldsGiftsForget();
    }
    if (!NetplayLinkUp()) {
        g_known.clear();
    }
}

bool ItemsWaitingFits(const ItemWaiting &thing) {
    return thing.list >= 0 && thing.list < kLists && thing.list != kEquipped && thing.rev >= 0 && thing.rev <= 0xFFFF &&
           (int) thing.record.size() == ListWords(thing.list) && (IsTown(thing.list) || (std::int16_t) (thing.record[0] & 0xFFFF) > 0) && RecordFits(thing.list, thing.record.data(), thing.record.size());
}

std::vector<ItemWaiting> ItemsWaiting() {
    std::vector<ItemWaiting> out = g_saved;

    for (const std::uint64_t uid : InNoList()) {
        const Known &k = g_known[uid];

        out.push_back({k.list, k.rev, !IsBag(k.list) ? std::string() : !k.owner.empty() ? k.owner : ProfileBagOwner(BagPlayer(k.list)), k.record, uid});
    }
    // (a gift its friend's copy has not answered for: in no bag of this world. Answered or not, one this copy has heard of as theirs is known by that id
    // already, and not written twice; one they have and he has not heard of is gone from the loaded game by its id. DC_COOP_MUTATE=gift_unsaved (twin): not
    // in the save, as before)
    for (const GiftOnWay &gift : CoopWorldsGiftsOnWay()) {
        const std::uint64_t uid = GiftId(gift.gift);
        const bool          known = IsGone(uid) || (g_known_world == Lists().world && g_known.count(uid) != 0) ||
                           std::any_of(std::begin(Lists().place), std::end(Lists().place), [uid](const Place &p) { return p.uid == uid; });

        if (!known && ItemsOwnKind(ItemKind::Bags) && !Mutated("gift_unsaved")) {
            out.push_back({kBags + gift.player - 1, 0, !gift.owner.empty() ? gift.owner : ProfileBagOwner(gift.player),
                           {(std::uint32_t) (std::uint16_t) gift.item | (std::uint32_t) (std::uint16_t) gift.uses << 16}, uid});
        }
    }
    return out;
}

void ItemsWaitingTake(std::vector<ItemWaiting> things) {
    g_saved = std::move(things);
    // (each under a new id: the one it was saved with may be gone in this world, the thing having gone in and been used since, and would never go in again.
    // The old one is gone from here: a friend's copy may know the thing by it still, also where this one does not, its game started anew. One that is in a
    // list has gone in since the save: the lists' next look finds it gone, or the loaded thing in its place has its id.)
    for (const ItemWaiting &thing : g_saved) {
        if (std::none_of(std::begin(Lists().place), std::end(Lists().place), [&thing](const Place &p) { return p.uid == thing.id; })) {
            LetGo(thing.id);
        }
    }
}

bool ItemsGiftWaits(int player, std::uint32_t gift, int item, int uses) {
    if (gift == 0 || player < 1 || player > kMaxPlayers || !ItemsOwnKind(ItemKind::Bags)) {
        return false;
    }
    if (g_known_world != Lists().world) {
        g_known.clear();
        g_known_world = Lists().world;
    }
    const auto [it, fresh] = g_known.try_emplace(GiftId(gift));

    if (fresh) {
        it->second.list = kBags + player - 1;
        it->second.owner = OwnerNow(it->second.list);
        it->second.record = {(std::uint32_t) (std::uint16_t) item | (std::uint32_t) (std::uint16_t) uses << 16};
    }
    return true;
}

bool ItemsWaits(int player, RecordKind kind, int chara, const void *record, std::size_t size) {
    // (one bag for all: player 1's. The weapons are each character's, the attachments the party's)
    const int list = kind == RecordKind::Item ? kBags + (OwnBags() ? player : 1) - 1 : kind == RecordKind::Weapon ? 1 + chara : 0;

    if (player < 1 || player > kMaxPlayers || chara < 0 || chara >= 6 || !ListOwn(list) || size != (std::size_t) ListWords(list) * 4) {
        return false;
    }
    std::vector<std::uint32_t> words(size / 4);

    std::memcpy(words.data(), record, size);
    if ((std::int16_t) (words[0] & 0xFFFF) <= 0 || !RecordFits(list, words.data(), words.size())) {
        return false;
    }
    if (g_known_world != Lists().world) {
        g_known.clear();
        g_known_world = Lists().world;
    }
    // (an id of its own, as what a save held gets: the one it had went as it was picked up)
    const std::uint64_t uid = (std::uint64_t) std::random_device{}() << 32 | std::random_device{}() | 1;
    Known              &k = g_known[uid];

    k = Known{};
    k.list = list;
    k.owner = OwnerNow(list);
    k.homeless = true;
    k.record = std::move(words);
    std::fprintf(stderr, "items: %016llx (list %d, item %d) was in no bag and no place is free: it goes in once there is room\n", (unsigned long long) uid, list,
                 (int) (std::int16_t) (k.record[0] & 0xFFFF));
    return true;
}

// coop-seatwaits: what this copy knows of and this world has not got yet (no room in that bag) goes by the seat's number: with the seat another person's, it went
// into their bag. The seat's is gone from here on: not put in, a player elsewhere who still tells of it is not believed, and a put on its way as the bag passed is
// taken out again. coop-waitingsave: player 1's copy (keep) holds the thing for its own person, by their name, over a save too. A purse's change counts as in the
// old owner's sum. What lay in the bag is not touched: it is kept with it. DC_COOP_MUTATE=seat_waits_kept (twin): as before
void ItemsSeatPasses(int player, const std::string &now, const std::string &filed, bool keep) {
    // (a joiner's own copy, which may not know whose bag it had: what waits there is theirs. Player 1's knows every seat's)
    if (Mutated("seat_waits_kept") || (!keep && LinkedAs().or_host().slot() + 1 == player)) {
        return;
    }
    int things = 0, purses = 0;

    // (a nameless bag's thing from a save: the bag is somebody's now, or filed under a name: so is the thing)
    for (ItemWaiting &thing : g_saved) {
        if (IsBag(thing.list) && BagPlayer(thing.list) == player && thing.owner.empty() && !Mutated("waiting_by_seat")) {
            thing.owner = !filed.empty() ? filed : now;
        }
    }
    for (const std::uint64_t uid : InNoList()) {
        Known            &k = g_known[uid];
        const std::string owner = !k.owner.empty() ? k.owner : filed;

        // (no name at all: a bag nobody had named gets its first one, and is that person's)
        if (!IsBag(k.list) || BagPlayer(k.list) != player || owner.empty() || owner == now || Mutated("waiting_by_seat")) {
            continue;
        }
        k.gone = true;
        k.has = 0;
        k.put = -1;
        things++;
        if (keep) {
            g_saved.push_back({k.list, k.rev, owner, k.record, uid});
            QueuePut(uid, k); // (gone for every copy, also one that has put it in on this tick)
            std::fprintf(stderr, "items: %016llx waited for %s's bag: it goes on waiting for them, not for %s, who has player %d's seat now\n", (unsigned long long) uid,
                         owner.c_str(), now.empty() ? "nobody" : now.c_str(), player);
        }
    }
    for (auto &[uid, k] : g_known) {
        if (k.list == kPurses && !k.record.empty() && (int) k.record[0] == player && !k.had && !Changed(uid)) {
            k.had = true;
            k.listed = false;
            k.has = (std::uint8_t) ((1u << kMaxPlayers) - 1); // (KnownPurses: in the sum, whoever's state is taken: so for one no list has)
            k.put = -1;
            purses++;
        }
    }
    if (things + purses > 0) {
        std::fprintf(stderr, "items: player %d's bag passes to another: %d things wait for their own person now, %d purse changes that waited are dropped\n", player, things, purses);
    }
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
    g_sum_of = 0;
}

std::vector<unsigned char> ItemsBytes(int loads) {
    const std::uint8_t                      loader = loads >= 1 && loads <= kMaxPlayers ? (std::uint8_t) (1u << (loads - 1)) : (std::uint8_t) 0;
    std::unordered_set<std::uint64_t> in(std::begin(Lists().gone), std::end(Lists().gone));

    for (const Place &p : Lists().place) {
        in.insert(p.uid);
    }
    // (that player has from here on what the load has: a purse's change in this world's sums, a thing in its lists. coop-newcopy: and nothing else: a
    // new copy in their seat was not told what the last one was, if this world had no room for it yet)
    for (auto &[uid, k] : g_known) {
        const bool has = k.list == kPurses ? k.had : in.count(uid) != 0;

        k.has = has ? (std::uint8_t) (k.has | loader) : (std::uint8_t) (k.has & ~loader);
    }
    const auto *at = reinterpret_cast<const unsigned char *>(&Lists());

    return {at, at + sizeof Lists()};
}

void ItemsTake(const unsigned char *data, std::size_t size) {
    TakeLists(data, size);
    g_known.clear();
    g_saved.clear(); // (another player's game: what a save of this copy's own held is not in it)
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
    if (msg.kind == kTold && msg.list == kPurses && TestHoldsWord(from, msg)) {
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
            it->second.said |= theirs;
        }
        return true;
    }
    if (msg.world == Lists().world) {
        const auto [it, fresh] = g_known.try_emplace(msg.uid);
        Known     &k = it->second;

        if (fresh || (!k.gone && (msg.gone != 0 || Later(msg.rev, record, k.rev, k.record)))) {
            std::fprintf(stderr, "items: player %d tells of %016llx (list %d, item %d%s)\n", from, (unsigned long long) msg.uid, msg.list,
                         msg.words > 0 ? (int) (std::int16_t) msg.record[0] : -1, msg.gone != 0 ? ", gone" : "");
            k.owner = fresh ? OwnerNow(msg.list) : k.owner;
            k.list = msg.list;
            k.rev = msg.rev;
            k.gone = msg.gone != 0;
            k.record = std::move(record);
            k.has = 0;
            k.said = 0;
            k.together = false;
            k.nth = ++g_nth;
        }
        k.has |= theirs;
        k.said |= theirs;
        // (coop-lostword: on its way as this copy took that player's state: it is in the sums taken, and was added twice. DC_COOP_MUTATE=purse_late_word: as before)
        k.had = k.had || (k.list == kPurses && (g_sum_of & theirs) != 0 && OneWorld(theirs, Group()) && !Mutated("purse_late_word"));
        if (!Shared(k)) {
            return true; // (told again each half second; answered once this copy has put it in)
        }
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
