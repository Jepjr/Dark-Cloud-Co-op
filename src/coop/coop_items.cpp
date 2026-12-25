// coop-itemloss: the party's lists of things while players are in different places. They went slot by slot ("slot 7 now holds these bytes"): two
// players who each got something filled the same free slot and one thing was gone. Here a thing has an id of its own that is never given twice, and
// what is told is the thing: "this one is here (so it is now)" or "this one is gone for good". Each copy puts it in a free slot of its own.
//
// Two parts:
// - g_held, game state: which thing lies in which slot of this world, and which are gone. Every copy of a group makes it alike from the lists
//   themselves, at one point of each tick (Look), so no path of the game that gives, moves, uses or sells anything need say so. It goes along in the
//   state a joiner takes.
// - what this copy alone knows (coop_items_tell.cpp): every thing it has heard of or seen, with who else has. It tells the others what they have not got, till they answer;
//   and what its world lacks goes into it by a command, the same on every copy of the group (a copy alone: at once). So told twice, told by a third
//   player, or taken back with another's state, a thing is in once; and a used one stays used.
// DC_COOP_MUTATE=items_by_slot (twin): slot by slot, as before.

#include "coop/coop_items_held.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "itemdata.hpp"
#include "savedata.hpp"
#include "userstatus.hpp"

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp" // kMaxPlayers
#include "coop/coop_core.hpp"
#include "coop/coop_inventory.hpp" // v04 itemsbyid: RingOn, SharedRing, OwnBags, MadeBagOf
#include "coop/coop_menu.hpp"      // MenuP2BagInPack
#include "coop/coop_state.hpp"
#include "coop/coop_worlds.hpp"
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp"
#include "coop/netplay_socket.hpp"
#include "coop/wire_reader.hpp"

bool coop::ItemRecordFits(RecordKind kind, const void *record, std::size_t size, const char *what) {
    WireReader read(what, record, size);
    const auto of = [&read](int item, int wanted, const char *name) { // (wanted -1: any kind)
        const COM_ITEM_INFO *info = GetCommonItemInfo(item);

        read.fits(item <= 0 || (info != nullptr && (wanted < 0 || info->kind == wanted)), name, item);
    };

    if (kind != RecordKind::Weapon) {
        of(read.take<std::int16_t>("item"), kind == RecordKind::Item ? ITEMKIND_ITEM : ITEMKIND_ATTACH, "item");
        return read.ok();
    }
    const auto weapon = read.take<WEAPON_HAVE>("weapon");

    of(weapon.item_no, ITEMKIND_WEAPON, "weapon");
    for (const ATTACH_LIST &set : weapon.attach) {
        of(set.item_no, -1, "attachment");
    }
    return read.ok();
}

namespace coop::items {

static Held g_held = {};
bool        ListOwn(int list);

// (the records' own bytes are summed where the game's status is; a sum or a count of changes says nothing more)
static std::uint32_t HeldSum(int) {
    std::uint32_t sum = g_held.gone_n ^ g_held.world;

    for (const Place &p : g_held.place) {
        sum = (sum ^ (std::uint32_t) (p.uid ^ p.uid >> 32)) * 16777619u;
    }
    return sum;
}
COOP_SHARED_SUM(g_held, HeldSum, COOP_IMAGE_ONLY, carried); // (coop-arrivaldesync: plain values, ids and sums: a resync carries them, or a split stays split: 17 resyncs in a row)

struct Staged { // a command's words, as they come
    std::int32_t  list, rev, gone, got;
    std::uint32_t words[2 + kWords]; // its id, its record
};
static Staged g_staged[kMaxPlayers] = {};
COOP_SHARED(g_staged);

CUserStatus *Party() {
    return UserStatus != nullptr ? UserStatus : SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;
}

static SV_GRD_PART *Town(int list) {
    return SaveData->GetGrdData(list - kTowns)->placed_parts;
}

int ListWords(int list) {
    if (list >= kBags) {
        return 1; // (an item and its uses)
    }
    return IsTown(list) ? (int) sizeof(SV_GRD_PART) / 4 : list == 0 ? (int) sizeof(DNG_CONSUMABLE) / 4 : list == kEquipped ? 2 : (int) sizeof(WEAPON_HAVE) / 4;
}

bool RecordFits(int list, const std::uint32_t *record, std::size_t words) {
    if (IsTown(list) || list == kEquipped || list == kPurses) { // (no item: the town's own part lookup, an id, a sum)
        return true;
    }
    return ItemRecordFits(list >= kBags ? RecordKind::Item : list == 0 ? RecordKind::Attachment : RecordKind::Weapon, record, words * 4, "a told item");
}

// v04 itemsbyid: a bag's (its size), the ring's (coop-worldkeys: only while the ring is on), the rest the list's own
int Room(const CUserStatus *, int list) {
    if (IsBag(list)) {
        const ITEM_PACK *pack = CoopWorldsBagPack(BagPlayer(list), false);

        return pack != nullptr ? std::clamp((int) pack->num, 0, kPlaces[list]) : BagPlayer(list) > 1 ? 50 : 0;
    }
    if (list == kRingList) {
        return RingOn() ? std::clamp((int) SharedRing().num, 0, kPlaces[list]) : 0;
    }
    return kRoom[list];
}

// v04 itemsbyid: an item and its uses as one word (a bag's, the ring's)
static bool ReadPair(s16 item, s16 vol, std::uint32_t *out) {
    out[0] = (std::uint32_t) (std::uint16_t) item | (std::uint32_t) (std::uint16_t) vol << 16;
    return item >= ITEM_DUNGEON_START;
}

static void WritePair(s16 *item, s16 *vol, const std::uint32_t *in) {
    *item = (s16) (in[0] & 0xFFFF);
    *vol = (s16) (in[0] >> 16);
}

// The item a record is of, as a place keeps it (0: none)
static std::int16_t ItemOf(int, const std::uint32_t *record) {
    return (std::int16_t) (record[0] & 0xFFFF);
}

// retail's count of a pack's carried items (shop.cpp's ItemCount loop), after a thing is put in or taken out here
static void Recount(ITEM_PACK &pack) {
    pack.item_count = 0;
    for (int i = 0; i < 3; i++) {
        if (pack.quick_item_slot[i] >= 0) {
            pack.item_count += (s8) pack.quick_item_qty[i];
        }
    }
    for (int i = 0; i < pack.num && i < 103; i++) {
        if (pack.item[i] >= ITEM_DUNGEON_START) {
            pack.item_count++;
        }
    }
}
static_assert(sizeof(DNG_CONSUMABLE) % 4 == 0 && sizeof(WEAPON_HAVE) == kWords * 4);

// The thing in a place and its record; false: an empty place.
bool Read(const CUserStatus *party, int list, int i, std::uint32_t *out) {
    if (IsBag(list)) {
        const ITEM_PACK *pack = CoopWorldsBagPack(BagPlayer(list), false);

        return pack != nullptr ? ReadPair(pack->item[i], pack->item_vol[i], out) : ReadPair(-1, 0, out);
    }
    if (list == kRingList) {
        return RingOn() ? ReadPair(SharedRing().item[i], SharedRing().item_vol[i], out) : ReadPair(-1, 0, out);
    }
    if (IsTown(list)) {
        std::memcpy(out, &Town(list)[i], sizeof(SV_GRD_PART));
        return Town(list)[i].part_id >= 0;
    }
    if (list == 0) {
        std::memcpy(out, &party->consumable_items[i], sizeof(DNG_CONSUMABLE));
        return party->consumable_items[i].id >= ITEM_ATTACH_START;
    }
    if (list == kEquipped) {
        const int at = party->equipped_weapon_slot[i];

        std::memcpy(out, &g_held.place[First(i + 1) + (at >= 0 && at < 11 ? at : 0)].uid, 8);
        return true;
    }
    const WEAPON_HAVE &weapon = party->chara_weapons[list - 1][i];

    std::memcpy(out, &weapon, sizeof weapon);
    return weapon.item_no >= ITEM_WEAPON_START;
}

static bool Write(CUserStatus *party, int list, int i, const std::uint32_t *in) {
    if (IsBag(list)) {
        ITEM_PACK *pack = CoopWorldsBagPack(BagPlayer(list), true);

        if (pack == nullptr) {
            return false;
        }
        WritePair(&pack->item[i], &pack->item_vol[i], in);
        Recount(*pack);
        return true;
    }
    if (list == kRingList) {
        WritePair(&SharedRing().item[i], &SharedRing().item_vol[i], in);
        return true;
    }
    if (IsTown(list)) {
        std::memcpy((void *) &Town(list)[i], in, sizeof(SV_GRD_PART));
        return true;
    }
    if (list == 0) {
        std::memcpy((void *) &party->consumable_items[i], in, sizeof(DNG_CONSUMABLE));
        return true;
    }
    if (list == kEquipped) {
        for (int k = 0; k < kPlaces[i + 1]; k++) {
            if (const std::uint64_t uid = g_held.place[First(i + 1) + k].uid; uid != 0 && std::memcmp(&uid, in, sizeof uid) == 0) {
                party->equipped_weapon_slot[i] = (s8) k;
                return true;
            }
        }
        return false; // (that weapon is not here yet)
    }
    std::memcpy((void *) &party->chara_weapons[list - 1][i], in, sizeof(WEAPON_HAVE));
    return true;
}

static std::uint32_t Sum(const std::uint32_t *record, int words) {
    std::uint32_t sum = 2166136261u;

    for (int w = 0; w < words; w++) {
        sum = (sum ^ record[w]) * 16777619u;
        sum ^= sum >> 15;
    }
    return sum;
}

static std::uint64_t Mix(std::uint64_t x) { // (splitmix64)
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ x >> 30) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ x >> 27) * 0x94D049BB133111EBull;
    return (x ^ x >> 31) | 1;
}

bool IsGone(std::uint64_t uid) {
    return std::find(std::begin(g_held.gone), std::end(g_held.gone), uid) != std::end(g_held.gone);
}

static void Gone(std::uint64_t uid) {
    g_held.gone[g_held.gone_n++ % kGone] = uid;
}

// (DC_COOP_MUTATE=waiting_old_id (twin): not said: a copy that knows the thing by its old id puts it in beside the one from the save)
void LetGo(std::uint64_t uid) {
    if (uid != 0 && !IsGone(uid) && !Mutated("waiting_old_id")) {
        Gone(uid);
    }
}

std::uint64_t GiftId(std::uint32_t gift) {
    return Mix((std::uint64_t) g_held.world << 32 | gift);
}

// One list against what it last held: what moved is the same thing, what changed where it lay too (a weapon worn, or built up into another); the
// rest is gone or new.
static void LookAt(const CUserStatus *party, int list) {
    struct Now {
        Place place = {};
        bool  found = false;
    };
    std::uint32_t record[kWords];
    Now           now[kMost];
    Place        *was = g_held.place + First(list);
    bool          kept[kMost] = {}, same = true;
    const int     n = kPlaces[list], words = ListWords(list);

    for (int i = 1; IsTown(list) && i < n; i++) { // (the list ends at its first empty place: what the game left past it is nothing)
        Town(list)[i].part_id = Town(list)[i - 1].part_id < 0 ? -1 : Town(list)[i].part_id;
    }
    for (int i = 0; i < n; i++) {
        if (Read(party, list, i, record)) {
            now[i].place.sum = Sum(record, words);
            now[i].place.item = IsTown(list) ? (std::int16_t) (Town(list)[i].part_id + 1) : list == 0 ? party->consumable_items[i].id : list == kEquipped ? 1
                                : list >= kBags ? ItemOf(list, record) : party->chara_weapons[list - 1][i].item_no;
        }
        same = same && (now[i].place.item != 0) == (was[i].uid != 0) && now[i].place.sum == was[i].sum;
    }
    if (same) {
        return;
    }
    const auto keep = [&](int to, int from) {
        now[to].place.uid = was[from].uid;
        now[to].place.rev = (std::uint16_t) (was[from].rev + (now[to].place.sum != was[from].sum ? 1 : 0));
        now[to].found = kept[from] = true;
    };

    for (int i = 0; i < n; i++) {
        if (now[i].place.item != 0 && was[i].uid != 0 && now[i].place.sum == was[i].sum) {
            keep(i, i);
        }
    }
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n && list != kEquipped && now[i].place.item != 0 && !now[i].found; j++) {
            if (was[j].uid != 0 && !kept[j] && now[i].place.sum == was[j].sum) {
                keep(i, j);
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (now[i].place.item != 0 && !now[i].found && was[i].uid != 0 && !kept[i] && (!SameItemOnly(list) || now[i].place.item == was[i].item)) {
            keep(i, i);
        }
    }
    for (int i = 0; i < n; i++) { // (moved and changed at once: a weapon equipped as the list is sorted)
        for (int j = 0; j < n && now[i].place.item != 0 && !now[i].found; j++) {
            if (was[j].uid != 0 && !kept[j] && now[i].place.item == was[j].item) {
                keep(i, j);
            }
        }
    }
    for (int i = 0; i < n; i++) {
        if (was[i].uid != 0 && !kept[i]) {
            Gone(was[i].uid);
        }
        if (list == kEquipped) {
            now[i].place.uid = (std::uint64_t) i + 1;
        } else if (now[i].place.item != 0 && !now[i].found) {
            g_held.chain = now[i].place.uid = Mix(g_held.chain ^ (std::uint64_t) (list << 16 | now[i].place.item) << 32);
        }
    }
    for (int i = 0; i < n; i++) {
        was[i] = now[i].place;
    }
}

bool Changed(std::uint64_t uid) {
    return std::any_of(std::begin(g_held.changes), std::end(g_held.changes), [uid](const Change &c) { return c.uid == uid; });
}

static void Purses() {
    for (const PlayerNum player : Players()) {
        const int            at = player.slot(); // (the purse's place; its wire number at + 1)
        const std::uint16_t *purse = ItemsOwnKind(ItemKind::Purses) ? CoopWorldsPurse(at + 1, false) : nullptr;

        if (purse == nullptr || (at > 0 && !OwnBags())) {
            continue;
        }
        const int d = (int) *purse - g_held.purse[at];

        if (g_held.purse[at] >= 0 && d != 0) {
            g_held.chain = Mix(g_held.chain ^ (std::uint64_t) (kPurses << 16 | (at + 1)) << 32 ^ (std::uint32_t) d);
            g_held.changes[g_held.changes_n++ % kChanges] = Change{g_held.chain, at + 1, d};
        }
        g_held.purse[at] = *purse;
    }
}

void Look(const CUserStatus *party) {
    if (g_held.chain == 0) {
        std::fill(std::begin(g_held.purse), std::end(g_held.purse), -1);
    }
    g_held.chain |= g_held.chain == 0 ? 1 : 0;
    // (DC_COOP_MUTATE=items_world_per_copy, the save row's twin: each copy mints from a chain of its own, as if a load's ids were not the
    // group's: a bag's things given at a join get other ids on each copy)
    g_held.chain ^= Mutated("items_world_per_copy") ? (std::uint64_t) LinkedAs().or_host().slot() << 40 : 0;
    Purses();
    for (int list = 0; list < kLists; list++) {
        // (v04 itemsbyid: never while a menu or an event has lent a joiner's bag into the game's pack: every copy alike, MenuP2BagInPack is
        // the group's state)
        if (ListOwn(list) && (!InSave(list) || SaveData != nullptr) && (!IsBag(list) || !MenuP2BagInPack())) {
            LookAt(party, list);
        }
    }
}

// coop-itemloss2: a building into a town's list (gone: out of it). Two players apart may each have put down the last one of a building they had, or two
// on one spot: the same one stays on every copy, the one with the lower id, and the other is back in the parts menu (the list is in the ids' order, and
// the game puts down what it finds a spot for in that order). One whose building this world has not got yet waits, as for a full list.
static void PutTown(int list, std::uint64_t uid, int rev, bool gone, const std::uint32_t *record) {
    struct Thing {
        Place       place;
        SV_GRD_PART part;
    };
    std::vector<Thing> all;
    SV_GRD_PART       *town = Town(list);
    Place             *place = g_held.place + First(list);
    Thing              it{};

    std::memcpy((void *) &it.part, record, sizeof it.part);
    it.place = Place{uid, Sum(record, ListWords(list)), (std::uint16_t) rev, (std::int16_t) (it.part.part_id + 1)};
    for (int i = 0; i < kPlaces[list] && place[i].uid != 0; i++) {
        all.push_back(Thing{place[i], town[i]});
    }
    const auto at = std::find_if(all.begin(), all.end(), [uid](const Thing &t) { return t.place.uid == uid; });

    if (gone) {
        Gone(uid);
        if (at != all.end()) {
            all.erase(at);
        }
    } else if (at != all.end()) {
        std::vector<std::uint32_t> now(ListWords(list)), then(record, record + ListWords(list));

        std::memcpy(now.data(), &at->part, sizeof at->part);
        if (!Later(rev, then, at->place.rev, now)) {
            return;
        }
        *at = it;
    } else {
        const SV_EDIT_PARTS_INFO *info = SaveData->GetEditPartsInfo(list - kTowns, it.part.part_id);
        auto                      last = all.end();
        int                       stand = 0;

        for (auto t = all.begin(); t != all.end(); ++t) {
            if (t->part.part_id == it.part.part_id) {
                stand++;
                last = last == all.end() || t->place.uid > last->place.uid ? t : last;
            }
        }
        if (info == nullptr || info->stock <= 0 || (int) all.size() >= kRoom[list]) {
            return;
        }
        if (stand >= info->stock && uid > last->place.uid) {
            Gone(uid);
            return;
        }
        if (stand >= info->stock) {
            Gone(last->place.uid);
            all.erase(last);
        }
        all.push_back(it);
    }
    std::sort(all.begin(), all.end(), [](const Thing &a, const Thing &b) { return a.place.uid < b.place.uid; });
    for (int i = 0; i < kPlaces[list]; i++) {
        const bool in = i < (int) all.size();

        place[i] = in ? all[i].place : Place{};
        if (in) {
            town[i] = all[i].part;
        } else {
            town[i].part_id = -1;
        }
    }
}

// A thing into this world's lists, as every copy of it does on this tick.
static void Put(int player, const Staged &staged, std::int64_t tick) {
    CUserStatus  *party = Party();
    std::uint64_t uid = 0;
    Staged        s = staged;

    std::memcpy(&uid, s.words, sizeof uid);
    if (party == nullptr || s.list < 0 || s.list > kPurses || uid == 0 || (s.gone == 0 && !RecordFits(s.list, s.words + 2, kWords))) {
        return;
    }
    if (s.list == kPurses) { // v04 itemsbyid: a change to a purse, once
        const int      p = (int) s.words[2], d = (std::int32_t) s.words[3];
        std::uint16_t *purse = p >= 1 && p <= kMaxPlayers ? CoopWorldsPurse(p, true) : nullptr;

        Look(party); // (what this world changed first is its own change)
        if (purse == nullptr || (Changed(uid) && !Mutated("items_put_again"))) { // (the twin: put again each time it is told)
            return;
        }
        *purse = (std::uint16_t) std::clamp((int) *purse + d, 0, 65535);
        g_held.purse[p - 1] = *purse;
        g_held.changes[g_held.changes_n++ % kChanges] = Change{uid, p, d};
        std::fprintf(stderr, "items: %016llx: %+d to player %d's purse, now %d, by player %d's command [link tick %lld]\n", (unsigned long long) uid, d, p,
                     (int) *purse, player, (long long) tick);
        return;
    }
    // (coop-itemloss2: what is gone, from the list it lies in here: a copy that only heard it is gone does not know which)
    for (int list = 0; s.gone != 0 && list < kLists; list++) {
        const Place *place = g_held.place + First(list);

        s.list = std::any_of(place, place + kPlaces[list], [uid](const Place &p) { return p.uid == uid; }) ? list : s.list;
    }
    if (InSave(s.list) && SaveData == nullptr) {
        return;
    }
    if (IsTown(s.list)) {
        CoopWorldsTownParts(s.list - kTowns, false); // (what stands there now into the save's list first)
    }
    Look(party); // (what the game changed since: a place just emptied still has its thing's id)
    if (IsGone(uid)) {
        return;
    }
    if (IsTown(s.list)) {
        PutTown(s.list, uid, s.rev, s.gone != 0, s.words + 2);
        CoopWorldsTownParts(s.list - kTowns, true);
        std::fprintf(stderr, "items: %016llx %s town %d's buildings, by player %d's command [link tick %lld]\n", (unsigned long long) uid,
                     s.gone != 0 ? "out of" : "into", s.list - kTowns, player, (long long) tick);
        return;
    }
    Place    *list = g_held.place + First(s.list);
    int       at = -1, free = -1;
    const int room = Room(party, s.list);

    for (int i = kPlaces[s.list] - 1; i >= 0; i--) {
        at = list[i].uid == uid ? i : at;
        free = list[i].uid == 0 && i < room ? i : free;
    }
    // (DC_COOP_MUTATE=items_put_again, the bag and purse row's twin: a thing told again goes in again beside the one it is)
    at = at >= 0 && s.gone == 0 && IsBag(s.list) && Mutated("items_put_again") ? -1 : at;
    const char *did = "taken out";

    if (s.gone != 0) {
        if (at >= 0 && s.list >= 1 && s.list <= 6 && party->equipped_weapon_slot[s.list - 1] == at) {
            return; // (in its character's hand here till another is: it goes then)
        }
        Gone(uid);
        if (at >= 0) {
            std::uint32_t none[kWords] = {};
            const s16     empty = -1;

            std::memcpy(none, &empty, sizeof empty);
            Write(party, s.list, at, none);
            list[at] = Place{};
        }
    } else {
        std::uint32_t here[kWords];
        const int     words = ListWords(s.list);

        did = at >= 0 ? "changed" : "put";
        if (at >= 0) {
            Read(party, s.list, at, here);
            if (!Later(s.rev, {s.words + 2, s.words + 2 + words}, list[at].rev, {here, here + words})) {
                return;
            }
        } else if (free < 0) {
            return; // (no room: it stays known, and goes in once there is)
        }
        at = at >= 0 ? at : free;
        if (!Write(party, s.list, at, s.words + 2)) {
            return;
        }
        Read(party, s.list, at, here);
        s16 item = 1;

        if (s.list >= kBags) {
            item = ItemOf(s.list, here);
        } else if (s.list != kEquipped) {
            std::memcpy(&item, here, sizeof item);
        }
        list[at] = Place{uid, Sum(here, words), (std::uint16_t) s.rev, item};
    }
    std::fprintf(stderr, "items: %016llx %s in list %d place %d, by player %d's command [link tick %lld]\n", (unsigned long long) uid, did, s.list, at, player,
                 (long long) tick);
}

static void ApplyItem(int player, const NetCommand &command, std::int64_t tick) {
    if (player < 1 || player > kMaxPlayers) {
        return;
    }
    Staged &s = g_staged[player - 1];

    if (command.a == 0) {
        s = Staged{};
        s.list = command.b & 0xFF;
        s.gone = command.b >> 8;
        s.rev = (std::int32_t) command.c;
    } else if (command.a == 1 && command.b < std::size(s.words)) {
        s.words[command.b] = command.c;
        s.got++;
    } else if (command.a == 2) {
        if ((std::uint32_t) s.got == command.c) {
            Put(player, s, tick);
        }
        s = Staged{};
    } else if (command.a == 3) {
        g_held.chain = Mix(g_held.chain ^ (std::uint64_t) command.c << 16 ^ command.b);
    }
}
[[maybe_unused]] const bool g_item_handler = (NetplaySetCommandHandler(kCmdItem, ApplyItem), true);
COOP_CONST(g_item_handler, "a message handler's id, set once at the start");

const Held &Lists() {
    return g_held;
}

void TakeLists(const unsigned char *data, std::size_t size) {
    if (size == sizeof g_held) {
        std::memcpy((void *) &g_held, data, size);
    }
}

} // namespace coop::items

namespace coop {

bool ItemsOwn(int) {
    return !Mutated("items_by_slot");
}

bool ItemsOwnKind(ItemKind kind) {
    static const char *const twins[] = {"items_bag_by_slot", "items_ring_by_slot", "items_purse_by_value"};

    return ItemsOwn(0) && !Mutated(twins[(int) kind]);
}

bool ItemsCountBag() {
    return ItemsOwnKind(ItemKind::Bags) && !Mutated("bag_count_in_header");
}

void ItemsRecount(ITEM_PACK &pack) {
    items::Recount(pack);
}

namespace items {
bool ListOwn(int list) {
    return list < kBags ? ItemsOwn(list)
           : ItemsOwnKind(IsBag(list) ? ItemKind::Bags : ItemKind::Ring);
}
} // namespace items

// pt0305 (Jep's v0.3 split start, OUT OF SYNC on g_held with nothing to say how): each copy says its ids' state where the copies part, so
// the two lines name what moved apart (the world, the chain, the gone count, or which list's ids).
void ItemsSay(long long tick) {
    const items::Held &h = items::g_held;
    std::string        line;
    char               one[48];
    int                at = 0;

    for (int list = 0; list < items::kLists; list++) {
        std::uint32_t sum = 2166136261u;
        int           n = 0;

        for (int i = 0; i < items::kPlaces[list]; i++, at++) {
            n += h.place[at].uid != 0 ? 1 : 0;
            sum = (sum ^ (std::uint32_t) (h.place[at].uid ^ h.place[at].uid >> 32)) * 16777619u;
        }
        std::snprintf(one, sizeof one, " %d:%d/%08x", list, n, sum);
        line += one;
    }
    std::fprintf(stderr, "items: this copy's ids at tick %lld: world %08x chain %016llx gone %u; lists%s\n", tick, h.world,
                 (unsigned long long) h.chain, h.gone_n, line.c_str());
}

// coop-bagload2: another profile's bag, the purse in it, takes the place of the one in that player's seat (give), on one tick on every copy of this world.
// The one that lay there is looked at first and the new one at once: what leaves the seat is gone from it for everyone, each new thing has its id, and what
// the purse differs by is this world's change, made once. (A seat with no bag yet: a purse of 0, so its first gilda is told too.) A load made on this
// tick has the bag and its ids as they are here.
void ItemsBagGiven(int player, const std::function<void()> &give) {
    const CUserStatus *party = items::Party();
    const bool         purses = player >= 2 && player <= kMaxPlayers && ItemsOwnKind(ItemKind::Purses) && OwnBags();

    if (party != nullptr) {
        items::Look(party);
    }
    if (party != nullptr && purses) {
        const std::uint16_t *purse = CoopWorldsPurse(player, false);

        items::g_held.purse[player - 1] = purse != nullptr ? *purse : 0;
    }
    give();
    if (party != nullptr) {
        items::Look(party);
    }
}

Gift ItemsGift(int player, std::uint32_t gift, int item, const std::function<bool()> &put) {
    const CUserStatus  *party = items::Party();
    const int           list = items::kBags + player - 1;
    const bool          named = gift != 0 && party != nullptr && items::ListOwn(list) && !Mutated("gift_no_id");
    const std::uint64_t uid = items::GiftId(gift);
    items::Place       *place = items::g_held.place;

    if (named && (items::IsGone(uid) || std::any_of(place, place + items::First(items::kLists), [uid](const items::Place &p) { return p.uid == uid; }))) {
        return Gift::Had;
    }
    if (!put()) {
        return Gift::Full;
    }
    // (its id at once, before the lists are looked at, which would give it the next new one. Not found, its bag lent to a menu now: that one)
    for (int i = 0; named && i < items::kPlaces[list]; i++) {
        items::Place &p = place[items::First(list) + i];
        std::uint32_t record[items::kWords];

        if (p.uid == 0 && items::Read(party, list, i, record) && items::ItemOf(list, record) == item) {
            p = items::Place{uid, items::Sum(record, items::ListWords(list)), 0, (std::int16_t) item};
            break;
        }
    }
    return Gift::Put;
}

bool ItemsFit(std::size_t size) {
    if (size != sizeof items::g_held) {
        std::fprintf(stderr, "items: another copy's lists are %zu bytes, this copy's %zu: not taken, nor the state they came with\n", size, sizeof items::g_held);
    }
    return size == sizeof items::g_held;
}

void ItemsLoaded() {
    items::g_held = items::Held{};
    std::fill(std::begin(items::g_held.purse), std::end(items::g_held.purse), -1);
    items::g_held.world = std::random_device{}() | 1;
    items::g_held.chain = items::Mix(items::g_held.world);
}

} // namespace coop
