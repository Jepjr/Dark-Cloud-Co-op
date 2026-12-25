// coop_inventory.cpp's part: profile bags. Included by coop_inventory.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- profile bags (Jep, 2026-11-01 23:57Z: each bag is the lobby profile's, whoever sits where) ----
// A save slot keeps beside it coop-bags.json: whose each player's bag is (the game's pack player 1's, coop-p2.dat player
// 2's) and the bags of profiles not playing. At the lobby's start (ProfileBagsStart) each player takes their profile's bag:
// the two swap when the seats did, a profile with no bag starts empty, a bag nobody takes is kept for its profile. The party's
// story items and gate keys stay in player 1's pack whoever's bag it is (SharedItem: the doors look there). Only the host
// keeps them (as coop-p2.dat): a joiner gets the host's state with the link's apply.
namespace {

struct ProfileBag {
    ITEM_PACK     pack{};
    std::int32_t  active_item_vol[3] = {};
    std::uint16_t gilda = 0;
    std::uint16_t pad = 0; // (R2 step 4, Jep 11-27: no padding: a join's words skip what equals the template, so the padding's garbage stood in a joiner's bag on each copy apart: g_join_words parted)
    std::int32_t  selected = 1;
    std::int32_t  overflow = 0; // coop-bagoverflow: past its room (its three slots past pack.num hold the rest), as P2Bag::overflow
};

constexpr const char *kBagsFile = "coop-bags.json";

} // namespace
// coop-eventslots: each profile's own fishing record (the file's end). owners: by player index, as g_bag_owner.
nlohmann::json FishProfilesJson(const std::string owners[]);
void           FishProfilesRead(const nlohmann::json &root, const std::string owners[]);
void           FishModeSwitch(bool to_per_player);
// coop-fishpools: the joiner's profile record with their bag (ProfileBagsJoinBag/Take, below them in the file).
void FishJoinRecord(int p, const std::string &name, std::vector<unsigned char> &out);
void FishJoinTake(int p, const std::string &name, const unsigned char *bytes, std::size_t size, bool host);
namespace {

// candreds2 (2026-11-12, design for 3+): the owner records are per player (index p: player p+1), not a "player 2" slot. The
// players with a live bag today are kBagSeats: player 1's is the game's own (the status), player 2's is g_bags' (coop-p2.dat); a
// third player's live bag comes with its own storage, and HeldBag/GiveBag are the one place it goes in. coop-bags.json keeps
// its shape: "owners" {"p1", "p2"} always (a player past kBagSeats as "p<n>" only once one owns a bag), so old saves load and a
// two-player slot's file is byte for byte as before.
constexpr int                     kBagSeats = 2;
std::string                       g_bag_owner[kMaxPlayers]; // the profile each player's bag is ("" not known: a save from before)
COOP_LOCAL(g_bag_owner, "this copy's slot file's owners (coop-bags.json: its own save)");
std::map<std::string, ProfileBag> g_kept;                   // the bags of profiles not playing, by name
COOP_LOCAL(g_kept, "this copy's slot file's bags of profiles not playing (coop-bags.json: its own save)");
bool                              g_owners_for_new_game = false; // the lobby named the owners of the new game about to start
COOP_LOCAL(g_owners_for_new_game, "this copy's lobby's start (its own save)");
// The lobby's players, kept for the slot's own load after the lobby (Host > Continue reads the slot again as the game starts:
// Jep's pack 7 log, 2026-11-03, P2's bag back from coop-p2.dat over her profile's), then given their bags again there.
std::vector<std::string>          g_pending;
COOP_LOCAL(g_pending, "this copy's lobby's players, for its own slot's load");
bool                              g_pending_set = false;
COOP_LOCAL(g_pending_set, "this copy's lobby's players, for its own slot's load");

void OwnersClear() {
    for (auto &o : g_bag_owner) {
        o.clear();
    }
}

// "P1 a, P2 b" (each bag seat, and a later player once named): the log lines' list, as the two-player lines read before.
std::string PlayersSaid(const std::string names[], int count) {
    std::string s;

    for (int p = 0; p < count; p++) {
        if (p >= kBagSeats && names[p].empty()) {
            continue;
        }
        s += (s.empty() ? "P" : ", P") + std::to_string(p + 1) + " " + names[p];
    }
    return s;
}

bool Nothing(const ProfileBag &bag) {
    return Carried(bag.pack) == 0 && bag.gilda == 0;
}

// How full: the number of items (a quick slot's stack each one of them), then the gilda.
std::array<int, 2> Fullness(const ProfileBag &bag) {
    return {Carried(bag.pack), (int) bag.gilda};
}

// A bag or fishing record out of a seat, kept under its profile's name. Where one is kept there already, the fuller one has the name (Fullness; alike, the one
// kept first: the lower seat's at a start) and the other is set aside as name#2, #3 ... (no player can type a #), never dropped: a save of v0.4 can have one profile in two
// seats (it came back in another one). Chosen once: from there on nothing else is kept under that name. An empty one is not kept beside a full one.
// DC_COOP_MUTATE=last_bag_named (twin): the one filed last has the name, as before; =empty_pushes_full (twin): an empty one too; =second_bag_dropped (twin): the other
// is dropped.
template <class T> void KeepOf(std::map<std::string, T> &kept, const std::string &name, const T &what) {
    const auto had = kept.find(name);

    if (had == kept.end() || Nothing(had->second)) {
        kept[name] = what;
        return;
    }
    if (Nothing(what) && !Mutated("empty_pushes_full")) {
        return;
    }
    const bool        takes = Nothing(what) || Fullness(what) > Fullness(had->second) || Mutated("last_bag_named");
    std::string       aside;

    for (int n = 2; aside.empty() || kept.count(aside) != 0; n++) {
        aside = name + "#" + std::to_string(n);
    }
    std::fprintf(stderr, "coop-inv: profile bags: %s had something kept already: the %s is set aside as %s\n", name.c_str(), takes ? "kept one" : "new one", aside.c_str());
    if (!Mutated("second_bag_dropped")) {
        kept[aside] = takes ? had->second : what;
    }
    if (takes) {
        kept[name] = what;
    }
}

ProfileBag EmptyBag(int num) {
    ProfileBag bag;

    bag.pack.num = (s8) std::clamp(num, 1, 103);
    for (int i = 0; i < 3; i++) {
        bag.pack.quick_item_slot[i] = -1;
    }
    for (int i = 0; i < 103; i++) {
        bag.pack.item[i] = -1;
    }
    return bag;
}

// A pack's bag with the party's story items and keys left out (they stay in player 1's pack).
ProfileBag BagOf(const ITEM_PACK &pack, const std::int32_t vol[3], int gilda, int selected) {
    ProfileBag bag;

    bag.pack = pack;
    std::memcpy(bag.active_item_vol, vol, sizeof bag.active_item_vol);
    bag.gilda = (std::uint16_t) std::clamp(gilda, 0, kMostGilda);
    bag.selected = selected;
    for (int i = 0; i < 103; i++) {
        if (bag.pack.item[i] >= ITEM_DUNGEON_START && SharedItem(bag.pack.item[i])) {
            bag.pack.item[i] = -1;
            bag.pack.item_vol[i] = 0;
        }
    }
    for (int k = 0; k < 3; k++) {
        if (bag.pack.quick_item_slot[k] != -1 && SharedItem(bag.pack.quick_item_slot[k])) {
            bag.pack.quick_item_slot[k] = -1;
            bag.pack.quick_item_qty[k] = 0;
            bag.active_item_vol[k] = 0;
        }
    }
    bag.pack.item_count = (s8) Carried(bag.pack);
    return bag;
}

// Player 1's pack becomes bag, keeping the party's story items and keys it held (in the first free slots).
void GiveP1(CUserStatus &status, const ProfileBag &bag) {
    const ITEM_PACK old = status.item_pack;
    ITEM_PACK       pack = bag.pack;

    pack.num = old.num;
    for (int i = 0; i < 103; i++) {
        if (old.item[i] >= ITEM_DUNGEON_START && SharedItem(old.item[i]) && RingOn() && RingItem(old.item[i])) {
            if (!Put(SharedRing(), old.item[i], old.item_vol[i])) { // coop-worldkeys: the world's, never the new bag's
                std::fprintf(stderr, "coop-ring: no room in the ring for story item %d\n", old.item[i]);
            }
        } else if (old.item[i] >= ITEM_DUNGEON_START && SharedItem(old.item[i]) && !Put(pack, old.item[i], old.item_vol[i])) {
            std::fprintf(stderr, "coop-inv: profile bags: no room for story item %d in player 1's pack\n", old.item[i]);
        }
    }
    for (int k = 0; k < 3; k++) {
        if (old.quick_item_slot[k] != -1 && SharedItem(old.quick_item_slot[k])) {
            for (int n = 0; n < old.quick_item_qty[k]; n++) {
                Put(RingOn() && RingItem(old.quick_item_slot[k]) ? SharedRing() : pack, old.quick_item_slot[k], status.active_item_vol[k]);
            }
        }
    }
    pack.item_count = (s8) Carried(pack);
    status.item_pack = pack;
    std::memcpy(status.active_item_vol, bag.active_item_vol, sizeof status.active_item_vol);
    status.money = bag.gilda;
    status.overflow_flag = bag.overflow != 0 ? 1 : status.overflow_flag; // coop-bagoverflow (retail's own flag: never cleared here)
}

// A joiner's bag record (index p: player p+1, 1-5) becomes bag. coop-bags: the profile's bag takes the party's size, not the size it was last
// kept at (another game's, or from before an upgrade). The game's pack is player 1's here (not swapped): a give runs at the lobby, a load or
// a join. (coop-onepath S4: one give for every joiner, was GiveP2 and GiveMore)
void GiveJoiner(int p, const ProfileBag &bag) {
    P2Bag &own = g_bags[p];

    own.pack = bag.pack;
    if (!Mutated("bagsize") && SaveData != nullptr && ((CUserStatus *) SaveData->GetDngStatus())->item_pack.num > 0) {
        BagSizeTo(own.pack, ((CUserStatus *) SaveData->GetDngStatus())->item_pack.num);
    }
    std::memcpy(own.active_item_vol, bag.active_item_vol, sizeof own.active_item_vol);
    own.gilda = bag.gilda;
    own.selected = std::clamp((int) bag.selected, 1, 3);
    own.overflow = bag.overflow; // coop-bagoverflow
    own.seeded = true;
}

nlohmann::json BagJson(const ProfileBag &bag) {
    nlohmann::json out, items = nlohmann::json::array(), quick = nlohmann::json::array();

    for (int i = 0; i < bag.pack.num && i < 103; i++) {
        items.push_back({bag.pack.item[i], bag.pack.item_vol[i]});
    }
    for (int k = 0; k < 3; k++) {
        quick.push_back({bag.pack.quick_item_slot[k], bag.pack.quick_item_qty[k], bag.active_item_vol[k]});
    }
    out["slots"] = bag.pack.num;
    out["items"] = items;
    out["quick"] = quick;
    out["gilda"] = bag.gilda;
    out["selected"] = bag.selected;
    // coop-bagoverflow: a bag past its room (a pick given into its three slots past its size, the throw-away not yet taken) keeps
    // those slots and its flag, so a bag filed away then loses nothing.
    {
        nlohmann::json past = nlohmann::json::array();

        for (int i = bag.pack.num; i < bag.pack.num + 3 && i < 103; i++) {
            if (bag.pack.item[i] >= ITEM_DUNGEON_START) {
                past.push_back({i - bag.pack.num, bag.pack.item[i], bag.pack.item_vol[i]});
            }
        }
        if (!past.empty() || bag.overflow != 0) {
            out["past_room"] = past;
            out["overflow"] = bag.overflow;
        }
    }
    return out;
}

ProfileBag JsonBag(const nlohmann::json &in) {
    ProfileBag bag = EmptyBag(in.value("slots", 50));
    int        i = 0, k = 0;

    for (const auto &item : in.value("items", nlohmann::json::array())) {
        if (i < bag.pack.num && item.is_array() && item.size() == 2) {
            bag.pack.item[i] = item[0].get<s16>();
            bag.pack.item_vol[i] = item[1].get<s16>();
        }
        i++;
    }
    for (const auto &slot : in.value("quick", nlohmann::json::array())) {
        if (k < 3 && slot.is_array() && slot.size() == 3) {
            bag.pack.quick_item_slot[k] = slot[0].get<s16>();
            bag.pack.quick_item_qty[k] = slot[1].get<s16>();
            bag.active_item_vol[k] = slot[2].get<std::int32_t>();
        }
        k++;
    }
    bag.gilda = (std::uint16_t) std::clamp(in.value("gilda", 0), 0, kMostGilda);
    bag.selected = std::clamp(in.value("selected", 1), 1, 3);
    for (const auto &slot : in.value("past_room", nlohmann::json::array())) { // coop-bagoverflow
        if (slot.is_array() && slot.size() == 3 && slot[0].get<int>() >= 0 && slot[0].get<int>() < 3 && bag.pack.num + slot[0].get<int>() < 103) {
            bag.pack.item[bag.pack.num + slot[0].get<int>()] = slot[1].get<s16>();
            bag.pack.item_vol[bag.pack.num + slot[0].get<int>()] = slot[2].get<s16>();
        }
    }
    bag.overflow = in.value("overflow", 0) != 0 ? 1 : 0;
    bag.pack.item_count = (s8) Carried(bag.pack);
    return bag;
}

} // namespace

void ProfileBagsGive(CUserStatus &status_ref, const std::vector<std::string> &players);

std::string ProfileBagOwner(int player) {
    return player >= 1 && player <= kMaxPlayers ? g_bag_owner[player - 1] : std::string();
}

int ProfileBagPlayer(const std::string &owner) {
    const auto at = std::find(std::begin(g_bag_owner), std::end(g_bag_owner), owner);

    return !owner.empty() && at != std::end(g_bag_owner) ? (int) (at - std::begin(g_bag_owner)) + 1 : 0;
}

// coop-waitingsave: what no list has room for (ItemsWaiting), in the slot's coop-bags.json as "waiting": [{"kind", "of", "owner", "id", "rev", "record"}].
// kind by name, of: the character (1-6), the town (0-5), the bag's seat; record: the thing as the save's own lists hold it, in 32-bit words. An
// entry this build cannot read (a later release's) is kept as it is and written back. v0.4 never looks at the key: it keeps the rest of the file.
namespace {
std::vector<nlohmann::json> g_waiting_unread;
COOP_LOCAL(g_waiting_unread, "this copy's slot file's waiting entries it cannot read (coop-bags.json: its own save)");

struct WaitingKind {
    const char *name;
    int         first, last, of; // (its lists, coop_items_held.hpp; of: the first one's number)
};
constexpr WaitingKind kWaitingKinds[] = {{"attachment", 0, 0, 0},
                                         {"weapon", 1, 6, 1},
                                         {"building", items::kTowns, items::kTowns + 5, 0},
                                         {"bag", items::kBags, items::kBags + 5, 1},
                                         {"key", items::kRingList, items::kRingList, 0}};

nlohmann::json WaitingJson() {
    nlohmann::json out = nlohmann::json::array();

    for (const ItemWaiting &thing : ItemsWaiting()) {
        for (const WaitingKind &kind : kWaitingKinds) {
            if (thing.list < kind.first || thing.list > kind.last) {
                continue;
            }
            char           id[24];
            std::snprintf(id, sizeof id, "%016llx", (unsigned long long) thing.id);
            nlohmann::json one = {{"kind", kind.name}, {"of", thing.list - kind.first + kind.of}, {"id", id}, {"rev", thing.rev}, {"record", thing.record}};

            if (items::IsBag(thing.list)) {
                one["owner"] = thing.owner;
            }
            out.push_back(std::move(one));
        }
    }
    for (const nlohmann::json &one : g_waiting_unread) {
        out.push_back(one);
    }
    return out;
}

void WaitingRead(const nlohmann::json &root) {
    std::vector<ItemWaiting> things;
    const auto               all = root.find("waiting");

    if (all == root.end()) {
        return;
    }
    if (!all->is_array()) {
        g_waiting_unread.push_back(*all);
        return;
    }
    for (const nlohmann::json &one : *all) {
        ItemWaiting thing;

        thing.list = -1;
        try {
            const std::string name = one.at("kind").get<std::string>();
            const int         of = one.at("of").get<int>();

            for (const WaitingKind &kind : kWaitingKinds) {
                if (name == kind.name && of >= kind.of && of - kind.of <= kind.last - kind.first) {
                    thing.list = kind.first + of - kind.of;
                }
            }
            thing.rev = one.value("rev", 0);
            thing.id = std::stoull(one.value("id", std::string("0")), nullptr, 16);
            thing.owner = one.value("owner", std::string());
            thing.record = one.at("record").get<std::vector<std::uint32_t>>();
        } catch (const std::exception &) {
            thing.list = -1;
        }
        if (thing.list >= 0 && ItemsWaitingFits(thing)) {
            things.push_back(std::move(thing));
        } else {
            g_waiting_unread.push_back(one);
        }
    }
    std::fprintf(stderr, "coop-inv: %zu things that wait for room loaded, %zu more not read and kept as they are\n", things.size(), g_waiting_unread.size());
    ItemsWaitingTake(std::move(things));
}
} // namespace

// B seat runs, G3 (Jep 12-01): every joiner who plays in the lockstep has its bag made on every copy on one tick, before any local scope
// runs (a town tick, every copy). A bag is made on its first use (BagOf), and a joiner seated with no join's bag first used its bag inside
// its own town menu, on its own copy alone: the write guard's red (the checksum reads an unmade bag as the empty one it becomes, so it never
// parted the copies). coop-onepath S4: every joiner 2-6 alike (player 2's was made by the town's readers every tick).
// DC_COOP_MUTATE=bags_made_at_use (twin): made at first use, as before.
void MoreBagsMadeForPlaying() {
    for (PlayerNum p : Joiners()) {
        if (!g_bags[p.slot()].seeded && NetplayPlayerInCopies(p) && SaveData != nullptr && !Mutated("bags_made_at_use")) {
            JoinerBagAt(p.slot());
        }
    }
}

void MoreBagBytes(coop::PlayerNum player, std::vector<unsigned char> &bytes);

// coop-six wave 4 (S2): the bags of players 3-6 whose copies play in the lockstep (the copy set at this tick, every copy's alike), one never
// used as the empty bag of the party's size (its storage seeds only once used, on the copies that use it). Unsummed, a star joiner's bag
// could differ on one copy unseen. Player 2's is in the version-2 bytes before them (InventoryBytes: the codec's).
void MoreBagsHashBytes(std::vector<unsigned char> &bytes) {
    for (const coop::PlayerNum player : coop::PlayersAfter(coop::FirstJoinerSeat())) {
        MoreBagBytes(player, bytes);
    }
}

// R2 step 4 (Jep): a bag's sum in the registry is the bag, as above (one never used is the empty bag of the party's size), never its
// storage's bytes: BagOf seeds the storage on its first use, on the copies that use it (a joiner's own HUD and menu read its own bag on its
// copy alone), so the raw bytes parted test_seed3 seeds 26 and 40 while the bags were the same. coop-onepath S4: every joiner's record alike
// (player 2's was summed as raw bytes, g_bag); index 0 (no player's) none.
static std::uint32_t BagSum(int p) {
    std::vector<unsigned char> bytes;
    coop::state::Fnv           sum;

    if (const coop::MaybePlayer player = coop::PlayerAtSlot(p); player.joiner()) {
        MoreBagBytes(player.get(), bytes);
    }
    sum.Bytes(bytes.data(), bytes.size());
    return sum.value;
}
// Carried whole by a resync, a checkpoint and a start: InventoryRead puts player 2's bag alone, so after a resync players 3-6's bags on every
// copy but the host's were still the ones from before it (the host's loaded save's never came). DC_COOP_MUTATE=not_carried=g_bags (twin).
COOP_SHARED_SUM(g_bags, BagSum, COOP_IMAGE_ONLY, carried);

// Player p+1's bag (p 1 up) as the checksum reads it, when its copy plays in the lockstep (the copy set at this tick, every copy's alike).
void MoreBagBytes(coop::PlayerNum player, std::vector<unsigned char> &bytes) {
    if (!NetplayPlayerInCopies(player) || SaveData == nullptr) {
        return;
    }
    const P2Bag &more = g_bags[player.slot()];
    ProfileBag   bag = more.seeded ? BagOf(more.pack, more.active_item_vol, more.gilda, more.selected)
                                   : EmptyBag(((CUserStatus *) SaveData->GetDngStatus())->item_pack.num);

    bag.overflow = more.seeded ? more.overflow : 0;
    // (by its fields: a struct's padding is no state)
    const auto put = [&bytes](const void *at, std::size_t size) {
        const auto *raw = static_cast<const unsigned char *>(at);

        bytes.insert(bytes.end(), raw, raw + size);
    };
    put(&bag.pack, sizeof bag.pack);
    put(bag.active_item_vol, sizeof bag.active_item_vol);
    put(&bag.gilda, sizeof bag.gilda);
    put(&bag.selected, sizeof bag.selected);
    put(&bag.overflow, sizeof bag.overflow);
}

// coop-bagload: a join's load had the ids of everyone's things and player 2's bag alone: the joiner's copy found the things of players 3-6 in no bag, told
// them as gone, and player 1's copy took them out. Every joiner's bag goes with the ids now, by one rule.
// DC_COOP_MUTATE=load_bags_two_only (twin): player 2's alone, as before. DC_COOP_TEST_LOAD_BAGS_CUT=N or N-M (test hook, player 1's copy): the bags
// of its Nth load (to its Mth) are a byte short, as damaged ones: ids without the bags they lie in are not played (JoinLoadApply).
void BagsTake(std::vector<unsigned char> &out) {
    COOP_LOCAL_FN(test) static int loads = 0;
    static const std::pair<int, int> cut = [] {
        const char *spec = TestEnv("DC_COOP_TEST_LOAD_BAGS_CUT");
        int         first = 0, last = 0;
        const int   got = spec != nullptr ? std::sscanf(spec, "%d-%d", &first, &last) : 0;

        return std::pair{first, got == 2 ? last : first};
    }();
    const bool                     two = Mutated("load_bags_two_only");
    const auto                     put = [&out](const auto &value) {
        const auto *raw = reinterpret_cast<const unsigned char *>(&value);

        out.insert(out.end(), raw, raw + sizeof value);
    };

    for (const PlayerNum p : Joiners()) {
        const P2Bag &bag = g_bags[p.slot()];
        const bool   made = bag.seeded && !(two && p.slot() > 1);

        put((std::uint8_t) made);
        if (made) {
            put(bag.pack);
            put(bag.active_item_vol);
            put(bag.gilda);
            put(bag.selected);
            put(bag.overflow);
        }
    }
    put((std::uint8_t) RingOn());
    if (RingOn()) {
        put(SharedRing());
    }
    if (++loads >= cut.first && loads <= cut.second) {
        out.pop_back();
    }
}

bool BagsLoaded(const unsigned char *data, std::size_t size, bool put) {
    WireReader  read("the bags of a join's load", data, size);
    P2Bag       bags[kMaxPlayers];
    ITEM_PACK   ring{};
    std::string said;

    for (const PlayerNum p : Joiners()) {
        P2Bag &bag = bags[p.slot()];

        if (read.within(read.take<std::uint8_t>("made"), 0, 1, "made") == 0) {
            continue;
        }
        bag.pack = read.take<ITEM_PACK>("pack");
        read.within((int) bag.pack.num, 1, 100, "size");
        for (std::int32_t &vol : bag.active_item_vol) {
            vol = read.take<std::int32_t>("uses");
        }
        bag.gilda = read.take<std::uint16_t>("gilda");
        bag.selected = read.within(read.take<std::int32_t>("selected"), 1, 3, "selected");
        bag.overflow = read.within(read.take<std::int32_t>("overflow"), 0, 1, "overflow");
        bag.seeded = true;
    }
    const bool rings = read.within(read.take<std::uint8_t>("ring"), 0, 1, "ring") != 0;

    if (rings) {
        ring = read.take<ITEM_PACK>("key ring");
        read.within((int) ring.num, 103, 103, "key ring's size");
    }
    if (!read.fits(read.left() == 0, "bytes past the bags", (long long) read.left())) {
        return false;
    }
    if (!put) {
        return true;
    }
    for (const PlayerNum p : Joiners()) {
        const P2Bag &bag = bags[p.slot()];

        g_bags[p.slot()] = bag;
        if (bag.seeded) {
            said += " P" + std::to_string(p.slot() + 1) + " " + std::to_string(Carried(bag.pack)) + " carried " + std::to_string((int) bag.gilda) + " gilda;";
        }
    }
    if (rings) {
        g_key_ring = ring;
    }
    BagSizeNow();
    std::fprintf(stderr, "coop-inv: the bags of player 1's load:%s\n", said.empty() ? " none" : said.c_str());
    return true;
}

// candreds2: player p's live bag (index p: player p+1), and giving it. The one place a player's bag storage is named: player 1's is the
// game's status, every joiner's its own record (g_bags, coop-onepath S4).
bool HeldBag(int p, const CUserStatus &status, ProfileBag &out) {
    if (p == 0) {
        out = BagOf(status.item_pack, status.active_item_vol, status.money, 1);
        out.overflow = status.overflow_flag != 0 ? 1 : 0; // coop-bagoverflow
    } else if (p < kMaxPlayers) {
        const P2Bag &own = JoinerBagAt(p);

        out = BagOf(own.pack, own.active_item_vol, own.gilda, own.selected);
        out.overflow = own.overflow;
    }
    return p >= 0 && p < kMaxPlayers;
}

bool GiveBag(int p, CUserStatus &status, const ProfileBag &bag) {
    if (p == 0) {
        GiveP1(status, bag);
    } else if (p < kMaxPlayers) {
        GiveJoiner(p, bag);
    }
    return p >= 0 && p < kMaxPlayers;
}

void ProfileBagsStart(const std::vector<std::string> &players, bool new_game) {
    if (!OwnBags()) {
        std::fprintf(stderr, "coop-inv: profile bags: %s\n", OwnBags() ? "left as they are (DC_COOP_MUTATE=profilebags)" : "off (one bag for the party)");
        return;
    }
    CUserStatus *status = SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

    g_pending.assign(players.begin(), players.begin() + std::min<std::size_t>(players.size(), kMaxPlayers));
    g_pending.resize(std::max<std::size_t>(g_pending.size(), kBagSeats));
    if (new_game || status == nullptr) {
        // A new game: every player starts with the game's empty bag; they are the players' from here.
        g_kept.clear();
        OwnersClear();
        for (std::size_t p = 0; p < g_pending.size(); p++) {
            g_bag_owner[p] = g_pending[p];
        }
        g_owners_for_new_game = new_game;
        g_pending_set = true;
        std::fprintf(stderr, "coop-inv: profile bags: a new game, %s\n", PlayersSaid(g_pending.data(), (int) g_pending.size()).c_str());
        return;
    }
    g_pending_set = true;
    FishModeSwitch(FishingPerPlayer()); // coop-eventslots: the setting changed since the slot's file: every point kept
    ProfileBagsGive(*status, g_pending);
    RingSay("after the lobby's start"); // coop-worldkeys
}

void FishProfilesGive(const std::string owners[], const std::string names[], int count); // (coop-eventslots, below)

// coop-panebags: what KeepOf set aside for that profile (name#2, #3 ...) goes into player p+1's bag, now theirs, as far as there is room; the rest
// stays set aside for the next start. As ProfileBagsGive, on the copy whose lobby seats the players alone (player 1's). A quick slot's things go in one by one, the last of them with the uses left in it (as Take gives them).
// DC_COOP_MUTATE=asides_left (twin): all of it stays aside, where no player can reach it.
void AsidesInto(std::map<std::string, ProfileBag> &kept, int p, CUserStatus &status, const std::string &name) {
    ITEM_PACK &pack = p == 0 ? status.item_pack : g_bags[p].pack;

    for (auto it = kept.begin(); it != kept.end() && !Mutated("asides_left");) {
        const std::string &key = it->first;

        if (name.empty() || key.size() < name.size() + 2 || key.compare(0, name.size() + 1, name + "#") != 0 ||
            !std::all_of(key.begin() + (std::ptrdiff_t) name.size() + 1, key.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) {
            ++it;
            continue;
        }
        ProfileBag &aside = it->second;
        int         in = 0, left = 0;

        // (its places, and the three past them while it is over its room, coop-bagoverflow: what stands behind those is no thing, as Carried reads it)
        for (int i = 0; i < std::min(aside.pack.num + (aside.overflow != 0 ? 3 : 0), 103); i++) {
            if (aside.pack.item[i] < ITEM_DUNGEON_START) {
                continue;
            }
            if (HasRoom(pack) && Put(pack, aside.pack.item[i], aside.pack.item_vol[i])) {
                aside.pack.item[i] = -1;
                aside.pack.item_vol[i] = 0;
                in++;
            } else {
                left++;
            }
        }
        for (int k = 0; k < 3; k++) {
            s16 &item = aside.pack.quick_item_slot[k];
            s16 &count = aside.pack.quick_item_qty[k];

            while (item != -1 && count > 0 && HasRoom(pack) && Put(pack, item, count == 1 && aside.active_item_vol[k] > 0 ? aside.active_item_vol[k] : ItemDataToHaveCopy(item))) {
                count--;
                in++;
            }
            if (item != -1 && count <= 0) {
                item = -1;
                count = 0;
                aside.active_item_vol[k] = 0;
            }
            left += item != -1 ? count : 0;
        }
        const int purse = p == 0 ? (int) status.money : (int) g_bags[p].gilda;
        const int gilda = std::clamp(kMostGilda - purse, 0, (int) aside.gilda);

        if (p == 0) {
            status.money = (decltype(status.money)) (purse + gilda);
        } else {
            g_bags[p].gilda = (std::uint16_t) (purse + gilda);
        }
        aside.gilda = (std::uint16_t) (aside.gilda - gilda);
        aside.pack.item_count = (s8) Carried(aside.pack);
        std::fprintf(stderr, "coop-inv: profile bags: %s was set aside for %s: %d things and %d gilda go into P%d's bag, %d and %d stay\n", key.c_str(), name.c_str(), in, gilda,
                     p + 1, left, (int) aside.gilda);
        it = left == 0 && aside.gilda == 0 ? kept.erase(it) : std::next(it);
    }
    pack.item_count = (s8) Carried(pack);
}

void ProfileBagsGive(CUserStatus &status_ref, const std::vector<std::string> &players) {
    CUserStatus *status = &status_ref;
    std::string  names[kMaxPlayers];

    for (std::size_t p = 0; p < players.size() && p < (std::size_t) kMaxPlayers; p++) {
        names[p] = players[p];
    }
    // (every player with a bag seat, and any later one named: the loops below go over these)
    int count = kBagSeats;

    for (int p = kBagSeats; p < kMaxPlayers; p++) {
        if (!names[p].empty() || !g_bag_owner[p].empty()) {
            count = p + 1;
        }
    }
    FishProfilesGive(g_bag_owner, names, count); // coop-eventslots: each player's own fishing record follows their profile, as their bag

    // The bags as they are, under their owners (a save from before the profile bags: whoever plays now owns them).
    ProfileBag held[kMaxPlayers];
    bool       seated[kMaxPlayers] = {};

    for (int p = 0; p < count; p++) {
        seated[p] = HeldBag(p, *status, held[p]);
    }

    // coop-joinlobby (Jep, 2026-11-07: a nameless bag is never dropped). A bag nobody owns (a seat nobody named: a lobby
    // started alone, a save from before the profile bags; v0.4's split players 3-6) stays in its seat while nobody takes that seat.
    // coop-panebags: else it is its seat's new player's, beside the one they have (KeepOf: the fuller one has the name, the other goes into it as
    // far as there is room, AsidesInto). It was kept apart as "?P2", a name no player can type, for good.
    bool stays[kMaxPlayers] = {};

    for (int p = 0; p < count; p++) {
        if (!seated[p]) {
            continue; // (no live bag for this player yet: nothing of theirs to file)
        }
        const std::string &owner = !g_bag_owner[p].empty() ? g_bag_owner[p] : names[p];

        if (owner.empty()) {
            stays[p] = true;
        } else {
            KeepOf(g_kept, owner, held[p]);
        }
    }
    // Each player takes their profile's bag, else an empty one.
    for (int p = 0; p < count; p++) {
        if (!seated[p]) {
            std::fprintf(stderr, "coop-inv: profile bags: P%d is %s, no bag seat yet: its bag stays kept\n", p + 1, names[p].empty() ? "?" : names[p].c_str());
            continue;
        }
        if (stays[p]) {
            std::fprintf(stderr, "coop-inv: profile bags: P%d is nobody, the seat's nameless bag stays (%d carried, %d gilda)\n", p + 1, Carried(held[p].pack),
                         held[p].gilda);
            continue;
        }
        auto             found = names[p].empty() ? g_kept.end() : g_kept.find(names[p]);
        const ProfileBag bag = found != g_kept.end() ? found->second : EmptyBag(status->item_pack.num);
        const char      *how = found != g_kept.end() ? "its own" : "none yet: empty";

        if (found != g_kept.end()) {
            g_kept.erase(found);
        }
        GiveBag(p, *status, bag);
        std::fprintf(stderr, "coop-inv: profile bags: P%d is %s, bag %s (%d carried, %d gilda; was %s's)\n", p + 1, names[p].empty() ? "?" : names[p].c_str(), how,
                    Carried(bag.pack), bag.gilda, g_bag_owner[p].empty() ? "nobody's yet" : g_bag_owner[p].c_str());
        AsidesInto(g_kept, p, *status, names[p]);
        const std::string was = g_bag_owner[p]; // (coop-waitingsave: the name the seat's last bag was kept under; "": it is names[p]'s)

        g_bag_owner[p] = names[p];
        if (!ThisCopyJoins()) {
            ItemsSeatPasses(p + 1, names[p], was, true);
        }
    }
}



// coop-bags: the party's size, written where it changes (see BagSizeTo's comment).
// An upgrade (EdAddMaxItem's recipe line): every bag takes the new size at once, the live packs and every profile's kept bag.
void BagSizeRaised(int size) {
    CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

    if (!OwnBags() || Mutated("bagsize") || status == nullptr) {
        return;
    }
    std::fprintf(stderr, "coop-inv: bag size: EdAddMaxItem raised the pack to %d: every bag takes it (%d kept) at link tick %lld\n", size, (int) g_kept.size(),
                 (long long) NetplayLinkTick());
    BagSizeTo(status->item_pack, size);
    for (P2Bag &bag : g_bags) { // (every joiner's, once it has a bag)
        if (bag.seeded) {
            BagSizeTo(bag.pack, size);
        }
    }
    for (auto &entry : g_kept) {
        if (entry.second.pack.num < size) {
            BagSizeTo(entry.second.pack, size);
        }
    }
}

// A copy's own bags after a change it did not make here (the apart slot sync's header apply: the other copy's upgrade; a load;
// a join's bag): the largest size any live pack holds goes to all of them (the game's pack and every joiner's made bag), and up to the
// kept bags.
void BagSizeNow() {
    CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

    if (!OwnBags() || Mutated("bagsize") || status == nullptr) {
        return;
    }
    BagSizeSync(status);
    for (auto &entry : g_kept) {
        if (entry.second.pack.num < status->item_pack.num) {
            BagSizeTo(entry.second.pack, status->item_pack.num);
        }
    }
}

// coop-bags test hooks (rows i-bag-size and w-town-apart -Case bagsize; every one only when its variable is set):
//   DC_COOP_BAGUP=T:P:N[,...]       at link tick T the copy playing P (0: every copy) runs retail's own EdAddMaxItem(N), the call
//                                   the event scripts' bag upgrade makes (_SADD_MAXITEM)
//   DC_COOP_BAGPROFILES=T:A:B[,...] at link tick T every copy gives the seats profiles A and B (ProfileBagsGive: the lobby's
//                                   and a load's path), so a profile's bag is kept, made new and given back in a row
//   DC_COOP_BAGREPORT=T[,...]       at link tick T each copy says the sizes of the game's pack, the other bag and the kept bags
void BagSizeTestTick() {
    static const char *up = TestEnv("DC_COOP_BAGUP");
    static const char *profiles = TestEnv("DC_COOP_BAGPROFILES");
    static const char *report = TestEnv("DC_COOP_BAGREPORT");
    static const char *load = TestEnv("DC_COOP_BAGLOAD");
    COOP_LOCAL_FN(test) static std::set<std::string> fired;

    if (up == nullptr && profiles == nullptr && report == nullptr && load == nullptr && TestEnv("DC_COOP_BAGGIVE") == nullptr && TestEnv("DC_COOP_STOCKGIVE") == nullptr && TestEnv("DC_COOP_AUTOSAVE_AT") == nullptr &&
        TestEnv("DC_COOP_BAGHOLD") == nullptr) {
        return;
    }
    CUserStatus *status = UserStatus != nullptr ? UserStatus : SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;
    const long long now = (long long) NetplayLinkTick();

    if (status == nullptr || !NetplayHasPlayer()) {
        return;
    }
    const auto due = [&](const std::string &item) -> long long { // (T, or NAME+N)
        COOP_LOCAL_FN(test) static std::map<std::string, long long> named;
        const std::size_t plus = item.find('+');

        if (std::isalpha((unsigned char) item[0]) == 0 || plus == std::string::npos) {
            return std::atoll(item.c_str());
        }
        const std::string name = item.substr(0, plus);

        if (named.count(name) == 0 && NetplayTestNamed(name)) {
            named[name] = now;
        }
        return named.count(name) != 0 ? named[name] + std::atoll(item.c_str() + plus + 1) : now + 1;
    };
    auto each = [&](const char *spec, auto &&run) {
        for (const char *at = spec; at != nullptr && *at != '\0';) {
            const char *end = std::strchr(at, ',');
            const std::string item = end != nullptr ? std::string(at, end) : std::string(at);

            if (!item.empty() && now >= due(item) && fired.insert(std::string(spec) + "@" + item).second) {
                run(item);
            }
            at = end != nullptr ? end + 1 : nullptr;
        }
    };

    if (up != nullptr) {
        each(up, [&](const std::string &item) {
            int p = 0, n = 0;

            if (std::sscanf(item.c_str(), "%*d:%d:%d", &p, &n) == 2 && (p == 0 || coop::PlayerFromWire(p) == coop::LinkPlayer())) {
                const int got = EdAddMaxItem(n);

                std::fprintf(stderr, "coop-inv: test: EdAddMaxItem(%d) on player %d's copy at link tick %lld: the pack holds %d\n", n, coop::LinkPlayer().n(), now, got);
                BagSizesSay("in the tick of the upgrade"); // (the second bag read at once)
            }
        });
    }
    // DC_COOP_BAGGIVE=T:P:ITEM[,...]: at link tick T every copy puts ITEM (a full copy) in player P's bag (the storage rows' stock to store). T as NAME+N: N ticks after
    // the lockstep first had a player of that profile name (their own command's tick, one on every copy)
    // coop-six5 (M5): DC_COOP_AUTOSAVE_AT=T: at link tick T this copy writes the autosave's co-op files, as a floor change's autosave
    // does after its image on every copy (the game loop's g_autosave; a debug start's state fixture turns the image itself off): what
    // the save guard (CoopInventorySave, CoopPartySave: the host's files on the host alone) is for.
    static const char *autosave = TestEnv("DC_COOP_AUTOSAVE_AT");

    if (autosave != nullptr) {
        each(autosave, [&](const std::string &) {
            const fs::path dir = dc::save::SaveSlotDirectory(dc::save::kSaveSlotAutosave);
            std::error_code made;

            fs::create_directories(dir, made);
            const bool written = CoopInventorySave(dir) && CoopPartySave(dir);

            std::fprintf(stderr, "coop-inv: test: the autosave written on this copy (player %d) at link tick %lld: %d\n", coop::LinkPlayer().n(), now, (int) written);
        });
    }
    static const char *give = TestEnv("DC_COOP_BAGGIVE");

    if (give != nullptr) {
        each(give, [&](const std::string &item) {
            int p = 0, id = 0;

            if (std::sscanf(item.c_str(), "%*[^:]:%d:%d", &p, &id) == 2) {
                p = TestSeatOf(p); // (the spec's player 2: the run's joiner, the seat swap's)
                P2Bag     *own = OwnBagOf(p); // (coop-six5 M5: every joiner's own)
                ITEM_PACK &pack = own != nullptr ? own->pack : status->item_pack;
                const bool put = Put(pack, id, ItemDataToHaveCopy(id));

                std::fprintf(stderr, "coop-inv: test: item %d into player %d's bag at link tick %lld (%d)\n", id, p, now, (int) put);
            }
        });
    }
    // coop-sendguard: DC_COOP_BAGHOLD=T:ITEM[,...]: at link tick T each copy says how many of ITEM each of the two players' bags
    // holds and how full each is, as every copy holds them outside any menu's view
    static const char *hold = TestEnv("DC_COOP_BAGHOLD");

    if (hold != nullptr) {
        each(hold, [&](const std::string &item) {
            int id = 0;

            if (std::sscanf(item.c_str(), "%*d:%d", &id) == 1) {
                const ITEM_PACK &p1 = *PlayerPack(status, 1);
                const int        joiner = TestJoinerPlayer(); // (coop-seat3r2: the joiner's bag beside his, at its seat; it was player 2's)
                const ITEM_PACK &p2 = *PlayerPack(status, joiner);
                int              listed[kMaxPlayers];

                SessionPlayers(listed); // (pt4-sendlist: this copy says its list of the players in the game)

                std::fprintf(stderr, "coop-inv: test: at link tick %lld (player %d's copy) item %d: P1 holds %d (%d/%d), P%d holds %d (%d/%d)\n", now,
                             coop::LinkPlayer().n(), id, Held(p1, id), Carried(p1), p1.num, joiner, Held(p2, id), Carried(p2), p2.num);
                for (const coop::PlayerNum p : coop::Joiners()) { // coop-sendtarget, coop-six: every test seat's bag too
                    if (coop::PlayerFromWire(joiner) == p || (!NetplaySeatInSession(p) && !NetplayCopyPlays(p))) { // (coop-six5 M5: a star copy's too)
                        continue;
                    }
                    const ITEM_PACK &pn = *PlayerPack(status, p);

                    std::fprintf(stderr, "coop-inv: test: at link tick %lld (player %d's copy) item %d: P%d holds %d (%d/%d)\n", now, coop::LinkPlayer().n(), id,
                                 p.n(), Held(pn, id), Carried(pn), pn.num);
                }
            }
        });
    }
    // DC_COOP_STOCKGIVE=T:SLOT:ITEM[,...]: at link tick T every copy puts ITEM (a full copy) in the house storage's slot SLOT (the take rows' stock)
    static const char *stock_give = TestEnv("DC_COOP_STOCKGIVE");

    if (stock_give != nullptr && SaveData != nullptr && SaveData->GetStockItem() != nullptr) {
        each(stock_give, [&](const std::string &item) {
            int slot = 0, id = 0;

            if (std::sscanf(item.c_str(), "%*d:%d:%d", &slot, &id) == 2 && slot >= 0 && slot < 60) {
                CStockItem *stock = SaveData->GetStockItem();

                stock->dungeon_items[slot] = (s16) id;
                stock->dungeon_item_vols[slot] = (s16) ItemDataToHaveCopy(id);
                std::fprintf(stderr, "coop-inv: test: item %d into the storage's slot %d at link tick %lld\n", id, slot, now);
            }
        });
    }
    // DC_COOP_BAGLOAD=T:DIR: at link tick T every copy makes the save of an OLD game beside DIR\pN (player 2's bag file written at size 50 while the
    // game's pack is larger: a save from before the party's size) and loads it with CoopInventoryLoad, the slot load's own call. DIR autosave: the co-op files
    // DC_COOP_AUTOSAVE_AT wrote last, as they are: the next start from that save
    if (load != nullptr) {
        each(load, [&](const std::string &item) {
            const std::size_t colon = item.find(':');
            if (colon == std::string::npos) {
                return;
            }
            if (item.substr(colon + 1) == "autosave") {
                CoopInventoryLoad(dc::save::SaveSlotDirectory(dc::save::kSaveSlotAutosave));
                std::fprintf(stderr, "coop-inv: test: the autosave's co-op files loaded again at link tick %lld\n", now);
                return;
            }
            const fs::path dir = fs::path(item.substr(colon + 1)) / ("p" + std::to_string(coop::PlayerToWire(coop::LinkPlayer())));
            std::error_code error;
            fs::create_directories(dir, error);
            JoinerBagAt(1).pack.num = 50; // (the version-2 bytes' bag: player 2's record, by the old file's layout)
            std::vector<unsigned char> bytes;
            InventoryWrite(bytes);
            std::ofstream(dir / kFileName, std::ios::binary).write(reinterpret_cast<const char *>(bytes.data()), (std::streamsize) bytes.size());
            std::fprintf(stderr, "coop-inv: test: an old save's P2 bag (size 50, the game's pack %d) beside the slot, loaded at link tick %lld\n", (int) status->item_pack.num, now);
            CoopInventoryLoad(dir);
            BagSizesSay("after loading the old save");
        });
    }
    if (profiles != nullptr) {
        each(profiles,[&](const std::string &item) {
            char a[16] = {}, b[16] = {};

            if (std::sscanf(item.c_str(), "%*d:%15[^:]:%15s", a, b) == 2) {
                const std::vector<std::string> names = {a, b};

                std::fprintf(stderr, "coop-inv: test: profiles %s and %s take the seats at link tick %lld\n", a, b, now);
                ProfileBagsGive(*status, names);
            }
        });
    }
    if (report != nullptr) {
        each(report, [&](const std::string &) {
            std::string kept;

            for (const auto &entry : g_kept) {
                kept += " " + entry.first + "=" + std::to_string((int) entry.second.pack.num);
            }
            std::fprintf(stderr, "coop-inv: bag sizes at link tick %lld (player %d's copy): the game's pack %d, the other bag %d, kept:%s\n", now, coop::LinkPlayer().n(),
                         (int) status->item_pack.num, (int) BagOf(TestJoinerPlayer()).pack.num, kept.empty() ? " none" : kept.c_str());
        });
    }
}
// coop-joinlobby: a joiner's profile bag at a join into a game in progress. The host (ProfileBagsJoinBag, as the catch-up's
// last blob is made) reads the bag the joiner's profile takes: player 2's bag as it is when it is that profile's already (a
// rejoin), else the profile's kept bag, else an empty one; both copies (ProfileBagsJoinTake, at the lockstep, on one tick)
// give it to player 2. The host also files the bag player 2 had under its owner, or set aside for the joiner when nobody owned it (step 1's
// rule: a nameless bag is never dropped). Bags off (OwnBags): nothing.
// cand1112 (Jep): the give is always the blob's bag, even when this copy's owner record already names the joiner. The
// record is not in the state set: a lobby joiner that loaded in first (coop-joinload: its own copy took the profile's bag
// and the record at the load) then merges by the host's state set, whose bag is the host's checkpoint's (the seat's
// nameless bag, from before the host's off-tick give at its answer). Skipping the give on "its own already" kept that bag
// on the joiner's copy while the host had the profile's: a desync at the first checksum (l-lobby-join-card). The one
// source at the join is the joiner's profile bag the host put in the blob, given on every copy at one tick; the record
// decides only what the host files. (wr-harness2 12-02: its twin join_bag_by_owner went with its branch: since coop-samedoorfix the
// joiner that loaded in first merges by the snapshot, never this take, and a rejoin's blob is its own held bag: unreachable.)
// candreds2: by the joiner's player number (1-based), not a fixed player 2: the joiner's seat's record and bag.
bool ProfileBagsJoinBag(int player, const std::string &name, std::vector<unsigned char> &out) {
    out.clear();
    const int p = player - 1;

    if (!OwnBags() || name.empty() || SaveData == nullptr || p < 0 || p >= kMaxPlayers) {
        return false;
    }
    ProfileBag bag;

    if (!g_bag_owner[p].empty() && g_bag_owner[p] == name && HeldBag(p, *(CUserStatus *) SaveData->GetDngStatus(), bag)) {
        // (its seat's bag as it is: a rejoin)
    } else if (auto found = g_kept.find(name); found != g_kept.end()) {
        bag = found->second;
    } else {
        bag = EmptyBag(((CUserStatus *) SaveData->GetDngStatus())->item_pack.num);
    }
    out.resize(sizeof bag);
    std::memcpy(out.data(), &bag, sizeof bag);
    FishJoinRecord(p, name, out); // coop-fishpools: their fishing record after it
    return true;
}

// Player 1's copy: the seat that profile's bag lies in, not player's own, whose player is not in the game: its player's number, 0 none (a profile that comes back
// in another seat than the one it left). DC_COOP_MUTATE=seat_bag_unfound (twin): none, as before: it came back to an empty bag.
int ProfileBagsSeatLeft(int player, const std::string &name) {
    for (const PlayerNum q : Joiners()) {
        if (q.slot() + 1 != player && OwnBags() && !name.empty() && g_bag_owner[q.slot()] == name && !NetplaySeatPlayed(q) && !Mutated("seat_bag_unfound")) {
            return q.slot() + 1;
        }
    }
    return 0;
}

static std::vector<unsigned char> NobodysBag(int p) {
    const ProfileBag           bag = EmptyBag(((CUserStatus *) SaveData->GetDngStatus())->item_pack.num);
    std::vector<unsigned char> out(sizeof bag);

    std::memcpy(out.data(), &bag, sizeof bag);
    FishJoinRecord(p, std::string(), out);
    return out;
}

// That seat is nobody's from here, its bag filed for its owner (player 1's copy, alone in his world; else by words: SeatBagHere).
void ProfileBagsSeatEmptied(int player) {
    ProfileBagsJoinTake(player, std::string(), NobodysBag(player - 1), true);
}

bool ProfileBagsSeatIs(int player, const std::string &name) {
    return !OwnBags() || name.empty() || player < 1 || player > kMaxPlayers || g_bag_owner[player - 1] == name;
}

void ProfileBagsJoinTake(int player, const std::string &name, const std::vector<unsigned char> &bytes, bool host) {
    const int p = player - 1;

    if (bytes.size() < sizeof(ProfileBag) || p < 0 || p >= kMaxPlayers || SaveData == nullptr) {
        return;
    }
    // coop-fishpools: their fishing record (after the bag) takes their seat first, the seat's old one kept under its owner (the host)
    FishJoinTake(p, name, bytes.data() + sizeof(ProfileBag), bytes.size() - sizeof(ProfileBag), host);
    CUserStatus &status = *(CUserStatus *) SaveData->GetDngStatus();
    ProfileBag   bag;

    std::memcpy(&bag, bytes.data(), sizeof bag);
    const bool        same = (!g_bag_owner[p].empty() && g_bag_owner[p] == name);
    const std::string was = g_bag_owner[p];
    ProfileBag        held;
    std::string       filed = was;

    if (host && !same && HeldBag(p, status, held)) {
        if (!was.empty()) {
            KeepOf(g_kept, was, held);
        } else if (Carried(held.pack) > 0 || held.gilda > 0) {
            // coop-panebags: it is the joiner's, as at the lobby's start: set aside for them (name#2, #3 ...), and in their bag at the next start with
            // them in the lobby, or slot load with them in the game (AsidesInto; a join alone does not put it in). DC_COOP_MUTATE=nameless_apart (twin): under "?P2", a name nobody can have, for good, as before.
            const bool        theirs = !name.empty() && !Mutated("nameless_apart");
            const std::string seat = theirs ? name : "?P" + std::to_string(player);
            std::string       key = theirs ? name + "#2" : seat;

            for (int n = theirs ? 3 : 2; g_kept.count(key) != 0; n++) {
                key = seat + "#" + std::to_string(n);
            }
            g_kept[key] = held;
            filed = theirs ? std::string() : key; // (what waits for it is the joiner's too)
            std::fprintf(stderr, "coop-inv: profile bags: the joiner's seat's nameless bag kept apart as %s (%d carried, %d gilda)\n", key.c_str(),
                         Carried(held.pack), held.gilda);
        }
        g_kept.erase(name);
        if (g_pending_set) {
            g_pending.resize(std::max<std::size_t>(g_pending.size(), (std::size_t) player));
            g_pending[p] = name;
        }
    }
    // (coop-six wave 4, 4f: players 3-6 have live bags since G1 (MoreBag): a star joiner's is given as player 2's is. DC_NETPLAY_MUTATE=
    // star_bag_unsent (twin, the host's) sends none, as before: its seat's bag stays as it was)
    GiveBag(p, status, bag);
    g_bag_owner[p] = name;
    if (was != name) {
        ItemsSeatPasses(player, name, filed, host && !ThisCopyJoins()); // coop-seatwaits, coop-waitingsave
    }
    std::fprintf(stderr, "coop-inv: profile bags: the joiner is %s, bag %s (%d carried, %d gilda; was %s's)\n", name.empty() ? "nobody" : name.c_str(),
                 "given",
                 Carried(bag.pack), bag.gilda, was.empty() ? "nobody" : was.c_str());
    if (TestEnv("DC_COOP_TEST_ROD_SAVE") != nullptr) {
        RingSay("after the join's bag"); // (coop-rodring's test: where the keys are on each copy once she has her bag)
    }
}

namespace {
// [16 bytes of name, ProfileBagsJoinBag's bytes] with no name and an empty bag of the party's size: the same on every copy.
std::vector<unsigned char> JoinWordsTemplate(std::size_t bytes) {
    std::vector<unsigned char> out(bytes, 0);
    const CUserStatus         *status = SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

    if (status != nullptr && bytes >= 16 + sizeof(ProfileBag)) {
        const ProfileBag empty = EmptyBag(status->item_pack.num);

        std::memcpy(out.data() + 16, &empty, sizeof empty);
    }
    return out;
}
} // namespace

// A star joiner's name and bag as its words come (kCmdJoinBag), over several ticks: game state, in the state set (snapshot-allow.txt), so a
// copy whose join's state set is taken between the first word and the last still has the first ones (heap storage would part it there).
constexpr std::size_t kJoinWordsMax = 4096;
constexpr std::size_t kJoinNameMost = 15; // (of the name's 16 bytes)
static_assert(kJoinWordsMax / 4 <= (std::size_t) kJoinBagWordsMax, "a join bag's word index fits kCmdJoinBag's a and b under its begin and end bits"); // coop-v04-flagbits
struct JoinWords {
    unsigned char buf[kJoinWordsMax];
    std::int32_t  size;  // its words' bytes (0: none coming)
    std::int32_t  bytes; // its bytes before the last word's padding
    std::int32_t  got;
};
JoinWords g_join_words[kMaxPlayers] = {};
COOP_SHARED(g_join_words);

bool ProfileBagsJoinWords(int player, const std::string &name, std::vector<std::pair<int, std::uint32_t>> &words, int &bytes) {
    std::vector<unsigned char> bag;

    words.clear();
    if (name.empty() && OwnBags() && SaveData != nullptr) { // (the seat is to be nobody's: ProfileBagsSeatLeft)
        bag = NobodysBag(player - 1);
    } else if (!ProfileBagsJoinBag(player, name, bag)) {
        return false;
    }
    std::vector<unsigned char> all(16, 0);

    std::memcpy(all.data(), name.data(), std::min<std::size_t>(name.size(), kJoinNameMost));
    all.insert(all.end(), bag.begin(), bag.end());
    bytes = (int) all.size();
    if ((std::size_t) bytes + 3 > kJoinWordsMax) {
        return false;
    }
    all.resize((all.size() + 3) / 4 * 4, 0);
    const std::vector<unsigned char> base = JoinWordsTemplate(all.size());

    for (std::size_t i = 0; i < all.size(); i += 4) {
        if (std::memcmp(all.data() + i, base.data() + i, 4) != 0) {
            std::uint32_t word = 0;

            std::memcpy(&word, all.data() + i, 4);
            words.emplace_back((int) (i / 4), word);
        }
    }
    return true;
}

namespace {
JoinWords &JoinWordsOf(int p) {
    COOP_LOCAL_FN(test) static JoinWords heap[kMaxPlayers] = {}; // (the twin's: outside the state set)

    return g_join_words[p];
}
} // namespace

void ProfileBagsJoinWordsBegin(int player, int bytes) {
    const int p = player - 1;

    if (p < 0 || p >= kMaxPlayers || bytes < 16 || (std::size_t) bytes > kJoinWordsMax) {
        return;
    }
    JoinWords                       &jw = JoinWordsOf(p);
    const std::vector<unsigned char> base = JoinWordsTemplate(((std::size_t) bytes + 3) / 4 * 4);

    std::memset(jw.buf, 0, sizeof jw.buf);
    std::memcpy(jw.buf, base.data(), base.size());
    jw.size = (std::int32_t) base.size();
    jw.bytes = bytes;
    jw.got = 0;
}

void ProfileBagsJoinWord(int player, int index, std::uint32_t word) {
    const int p = player - 1;

    if (p < 0 || p >= kMaxPlayers || index < 0 || (std::int64_t) index * 4 + 4 > JoinWordsOf(p).size) {
        return;
    }
    JoinWords &jw = JoinWordsOf(p);

    std::memcpy(jw.buf + (std::size_t) index * 4, &word, 4);
    jw.got++;
}

void ProfileBagsJoinWordsEnd(int player, int words, bool host) {
    const int p = player - 1;

    if (p < 0 || p >= kMaxPlayers) {
        return;
    }
    JoinWords &jw = JoinWordsOf(p);

    if (jw.size < 16 || words != jw.got) {
        std::fprintf(stderr, "coop-inv: profile bags: P%d's join bag came with %d of its %d words: not given\n", player, jw.size < 16 ? 0 : (int) jw.got, words);
        jw.size = 0;
        return;
    }
    char name[16] = {};

    std::memcpy(name, jw.buf, kJoinNameMost);
    const std::vector<unsigned char> bag(jw.buf + 16, jw.buf + jw.bytes);

    jw.size = 0;
    std::fprintf(stderr, "coop-inv: profile bags: P%d's join bag from the host (%d words) at link tick %lld\n", player, words, (long long) NetplayLinkTick());
    ItemsBagGiven(player, [&] { ProfileBagsJoinTake(player, name, bag, host); });
}

// coop-bagoverflow test hooks (x-clown-full -Case resync | save), once, the first tick player 2's throw-away is pending (her menu
// up and her bag holding a pick past its room: the same tick on every copy):
//   DC_COOP_TEST_OVERFLOW_DESYNC=1  copy 2's game random knocked (a desync: the link resyncs, her bag by its bytes)
//   DC_COOP_TEST_OVERFLOW_SAVE=1   every copy: her bag through the slot file's bytes (InventoryWrite / InventoryRead, as the save
//                                  writes and a load reads coop-p2.dat) and through a kept profile's JSON (BagJson / JsonBag, as
//                                  coop-bags.json files a bag), each said: the slot past the room and the flag, before and after
void OverflowTestTick() {
    COOP_LOCAL_FN(test) static bool       done = false;
    COOP_LOCAL_FN(test) static long long  said = -1;
    const int         joiner = TestJoinerPlayer(); // ("her": the run's joiner, player 2 or the seat swap's)
    P2Bag            &her = BagOf(joiner);
    const int         at = her.pack.num;

    // (-Case resync: her bag as each copy holds it, every 60 link ticks from the knock on: what the opening after the resync reads)
    return;
}

// False: not written (coop-savefail).
bool ProfileBagsWrite(const std::filesystem::path &save_directory) {
    const fs::path  path = save_directory / kBagsFile;
    // (DC_COOP_MUTATE=waiting_unsaved (twin): not in the file, as before)
    const nlohmann::json waiting = Mutated("waiting_unsaved") ? nlohmann::json::array() : WaitingJson();

    if (std::all_of(std::begin(g_bag_owner), std::end(g_bag_owner), [](const std::string &o) { return o.empty(); }) && g_kept.empty() && waiting.empty()) {
        return dc::save::SaveSlotLeaveOut(save_directory, kBagsFile); // (no lobby named anyone: the slot's bags are the players' as before)
    }
    nlohmann::json root;

    // (each bag seat as "p<n>" always, a later player only once named: a two-player slot's file as before)
    root["owners"] = nlohmann::json::object();
    for (int p = 0; p < kMaxPlayers; p++) {
        if (p < kBagSeats || !g_bag_owner[p].empty()) {
            root["owners"]["p" + std::to_string(p + 1)] = g_bag_owner[p];
        }
    }
    root["fishing"] = FishProfilesJson(g_bag_owner); // coop-eventslots: each profile's own fishing record, and the setting it was kept under
    root["kept"] = nlohmann::json::object();
    for (const auto &[name, bag] : g_kept) {
        root["kept"][name] = BagJson(bag);
    }
    if (!waiting.empty()) {
        root["waiting"] = waiting;
        std::fprintf(stderr, "coop-inv: %zu things that wait for room go into the save\n", waiting.size());
    }
    const std::string text = root.dump(2) + "\n";

    if (FilesWrite(path, text.data(), text.size(), true) != FilesResult::kWritten) {
        std::fprintf(stderr, "coop-inv: could not write %s\n", PathsDisplay(path).c_str());
        return false;
    }
    std::fprintf(stderr, "coop-inv: profile bags saved (%s, %zu kept)\n", PlayersSaid(g_bag_owner, kMaxPlayers).c_str(), g_kept.size());
    return true;
}

// Every slot load while the lobby's players are seated (ProfileBagsStart kept them; Jep, 2026-11-03: a save loaded again after
// the start put the old bags back): the loaded slot's owners may be others, so each player takes their profile's bag from
// what the slot holds. Logged "coop-inv: profile bags: given again after the slot's load".
void ProfileBagsAfterLoad() {
    if (!g_pending_set || !OwnBags() || SaveData == nullptr) {
        return;
    }
    std::fprintf(stderr, "coop-inv: profile bags: given again after the slot's load (%s)\n", PlayersSaid(g_pending.data(), (int) g_pending.size()).c_str());
    ProfileBagsGive(*(CUserStatus *) SaveData->GetDngStatus(), g_pending);
}

void ProfileBagsSay(const char *why) {
    const CUserStatus *status = SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

    std::fprintf(stderr, "coop-inv: bags now (%s): P1 %d carried %d gilda, P2 %d carried %d gilda\n", why, status != nullptr ? Carried(status->item_pack) : -1,
                 status != nullptr ? (int) status->money : -1, Carried(BagOf(TestJoinerPlayer()).pack), (int) BagOf(TestJoinerPlayer()).gilda); // ("P2": the run's joiner)

    // coop-worldkeys test hook DC_COOP_TEST_RING_GET=ITEM (l-lobby -Case keyring): the game gives the party ITEM here, as a
    // floor's pickup does (CDngStatusData::GetItem), once; then where the keys are.
    COOP_LOCAL_FN(test) static bool      got = false;

    RingSay(why);
}

namespace {

int PackKeys(const ITEM_PACK &pack) {
    int count = 0;

    for (int i = 0; i < 103; i++) {
        count += RingItem(pack.item[i]) ? 1 : 0;
    }
    for (int k = 0; k < 3; k++) {
        count += pack.quick_item_slot[k] != -1 && RingItem(pack.quick_item_slot[k]) ? pack.quick_item_qty[k] : 0;
    }
    return count;
}

} // namespace

// coop-worldkeys: where the keys are, on stderr: "coop-inv: keys now (why): ring R, P1's bag K, P2's bag J[, the game finds
// item I: yes|no]" (the ring "off" without one; I: the rod the rod tests seed, through SearchItemIndexNo).
void RingSay(const char *why) {
    CUserStatus     *status = SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;
    static const int seed = TestEnv("DC_COOP_TEST_ROD_SAVE") != nullptr || TestEnvInt("DC_COOP_TEST_GIVE", 0) > 0 ? ITEM_FISHING_ROD : 0;
    char             ring[16];
    char             finds[64] = "";

    if (status == nullptr) {
        return;
    }
    std::snprintf(ring, sizeof ring, "%d", PackKeys(g_key_ring));
    if (seed > 0) {
        std::snprintf(finds, sizeof finds, ", the game finds item %d: %s", seed, ((CDngStatusData *) status)->SearchItemIndexNo(seed) >= 0 ? "yes" : "no");
    }
    std::fprintf(stderr, "coop-inv: keys now (%s): ring %s, P1's bag %d, P2's bag %d%s\n", why, RingOn() ? ring : "off", PackKeys(status->item_pack),
                 PackKeys(BagOf(TestJoinerPlayer()).pack), finds); // ("P2's": the run's joiner's, the tests' name)
}

// coop-ringguard (cand1112b, after coop-ringfix: save6 changed the files the ring is saved in): around a resync's state take
// (NetplayModeEnded). Before: this copy's own ring is kept for the twin. After: with DC_COOP_TEST_RING_SEED set, "coop-inv:
// keys now (after the resync's state): ..." on every copy.
void RingStateTake(bool before) {
    COOP_LOCAL_FN(test) static ITEM_PACK kept;

    if (before) {
        kept = g_key_ring;
        return;
    }
}

namespace {

// coop-rodring: every bag the slot keeps gives its ring items to the ring: player 1's pack, every joiner's made bag (g_bags) and every
// profile's kept bag (g_kept: a profile not playing, whose bag a later lobby or join gives back). A save
// from before the ring (or from before the rod was the ring's) can hold them in any of these, and BagOf, which files a seat's
// bag under its profile, leaves ring items out (gone), so they move first. Once moved no bag holds one: later loads move none.
// DC_COOP_MUTATE=rodkept (twin): player 1's pack and player 2's bag alone, after the profiles' bags, as before.
void RingAdoptAll(CUserStatus *status, bool before_bags) {
    if (!RingOn()) {
        return;
    }
    const bool all = !Mutated("rodkept");

    if (before_bags && !all) {
        return;
    }
    if (status != nullptr) {
        RingAdopt(status->item_pack, "player 1's pack");
    }
    RingAdoptJoinerBags(nullptr, all);
    for (auto it = g_kept.begin(); it != g_kept.end() && all; ++it) {
        const std::string from = it->first + "'s kept bag";

        RingAdopt(it->second.pack, from.c_str());
    }
}

} // namespace

// After a slot's load: the seated players' bags (ProfileBagsAfterLoad), then every key the bags still hold (a save from
// before the ring) into the ring. Without the ring, a ring the file carried goes back into player 1's pack, so a save
// played with it still opens its doors. Test hook DC_COOP_TEST_RING_SEED=ITEM: the first load puts ITEM in player 1's pack
// first, as a save from before keeps a key.
void RingAfterLoad() {
    CUserStatus     *status = SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;
    COOP_LOCAL_FN(test) static bool      seeded = false;

    // coop-rodring test hook DC_COOP_TEST_ROD_SAVE=where,where (p1: player 1's pack; p2: player 2's bag; a profile's name: its
    // kept bag): a save from before keeps the fishing rod there, at every load of the slot (as its files hold it until a save).
    if (static const char *rod = TestEnv("DC_COOP_TEST_ROD_SAVE"); rod != nullptr && status != nullptr) {
        for (const char *at = rod; *at != '\0';) {
            const std::string where(at, std::strcspn(at, ","));
            ITEM_PACK        *pack = where == "p1" ? &status->item_pack : where == "p2" ? &BagOf(TestJoinerPlayer()).pack : nullptr;

            if (pack == nullptr && g_kept.count(where) != 0) {
                pack = &g_kept[where].pack;
            }
            if (pack != nullptr && Put(*pack, ITEM_FISHING_ROD, ItemDataToHaveCopy(ITEM_FISHING_ROD))) {
                std::fprintf(stderr, "coop-inv: test: the save keeps the fishing rod in %s's bag\n", where.c_str());
            }
            at += where.size();
            at += *at != '\0' ? 1 : 0;
        }
    }
    RingAdoptAll(status, true); // coop-rodring: before any bag changes hands (BagOf, filing a seat's bag, leaves ring items out)
    ProfileBagsAfterLoad();
    if (status == nullptr) {
        return;
    }
    if (RingOn()) {
        RingAdoptAll(status, false);
    } else if (g_key_ring.num == 103) {
        for (int i = 0; i < 103; i++) {
            if (RingItem(g_key_ring.item[i]) && Put(status->item_pack, g_key_ring.item[i], g_key_ring.item_vol[i])) {
                std::fprintf(stderr, "coop-ring: ring off: item %d back into player 1's pack\n", g_key_ring.item[i]);
            }
        }
        RingClear();
    }
    RingSay("after the slot's load");
}

void ProfileBagsSeatsClear() {
    g_pending_set = false;
}

void ProfileBagsRead(const std::filesystem::path &save_directory) {
    OwnersClear();
    g_kept.clear();
    g_waiting_unread.clear();
    g_owners_for_new_game = false;
    std::ifstream in(save_directory / kBagsFile);

    if (!in) {
        return;
    }
    try {
        const nlohmann::json root = nlohmann::json::parse(in);

        if (!ThisCopyJoins()) {
            WaitingRead(root); // (first: a fault in the bags' part below loses nothing that waits)
        }
        const nlohmann::json owners = root.value("owners", nlohmann::json::object());

        const int seats = kMaxPlayers;

        for (int p = 0; p < seats; p++) {
            g_bag_owner[p] = owners.value("p" + std::to_string(p + 1), std::string());
        }
        for (const auto &[name, bag] : root.value("kept", nlohmann::json::object()).items()) {
            g_kept[name] = JsonBag(bag);
        }
        FishProfilesRead(root, g_bag_owner); // coop-eventslots
    } catch (const std::exception &e) {
        std::fprintf(stderr, "coop-inv: %s not read (%s)\n", kBagsFile, e.what());
        return;
    }
    std::string said;

    for (int p = 0; p < kMaxPlayers; p++) {
        if (p < kBagSeats || !g_bag_owner[p].empty()) {
            said += (p == 0 ? "P1's bag " : ", P" + std::to_string(p + 1) + "'s ") + g_bag_owner[p] + "'s";
        }
    }
    std::fprintf(stderr, "coop-inv: profile bags loaded (%s, %zu kept)\n", said.c_str(), g_kept.size());
}

// save6: coop-p2.dat itself and its players' section (below CoopInventoryDelete).
namespace {
int  BagFileRead(const fs::path &save_directory);
bool BagFileWrite(const fs::path &save_directory);
} // namespace

} // namespace coop

using namespace coop;

// coop-saveimage: the save menu made the game's image as its screen opened, but the files beside it (coop-p2.dat, coop-bags.json, the quests')
// are written at the confirm, and the others play on in between: an item sent to player 1 was in neither, one taken from the storage in both.
// SaveToMc makes the image again. The copy that writes the files: with every bag home, as they are written. A joiner's copy writes none, and
// its save keeps the bag its menu shows (apart, its own, in the game's pack): made before the bags go home.
// DC_COOP_MUTATE=save_image_opened (twin): the image of the opening, as before.
bool CoopSaveImageAgain(bool bags_home) {
    return bags_home != ThisCopyJoins() && !Mutated("save_image_opened");
}

// coop-savefail-older: a save's files are written beside the slot's old ones and swapped in once all are there (slot_stage.hpp), so a save that
// fails leaves the older one whole. DC_COOP_MUTATE=save_slot_direct (twin): each straight over the old one, as before.
bool CoopSaveSlotDirect() {
    return Mutated("save_slot_direct");
}

bool CoopInventorySave(const std::filesystem::path &save_directory) {
    // The host keeps the bag; a joiner's copy (players 2-6, coop-six5 F0b: was player 2's alone) writes none of its own.
    // DC_COOP_MUTATE=save_p2_only (twin, with CoopPartySave's): player 2's copy alone writes none, as before coop-six5.
    if (!OwnBags() || (Mutated("save_p2_only") ? coop::LinkPlayer() == coop::PlayerNum{2} : ThisCopyJoins())) {
        return true;
    }
    CoopSlotKeepOldLayout(save_directory); // save6: an older release's files kept once before the first write

    // coop-savefail: false when a bags' file could not be written, and the save screen says "Saving failed." (SaveToMc); it said the save was
    // completed, with the friends' bags of the save before beside the new game. DC_COOP_MUTATE=save_bags_unsaid (twin): as before.
    if (!BagFileWrite(save_directory)) {
        return Mutated("save_bags_unsaid");
    }

    std::printf("coop-inv: P2 bag saved beside the slot (%d carried, %d gilda)\n", Carried(JoinerBagAt(1).pack), JoinerBagAt(1).gilda); // (the file's prefix)
    return ProfileBagsWrite(save_directory) || Mutated("save_bags_unsaid");
}

void CoopInventoryLoad(const std::filesystem::path &save_directory) {
    coop::AtlaRepairAfterLoad(SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr); // coop-atlaparts (#265)
    coop::AtlaContentRepairAfterLoad(SaveData, SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr); // coop-r265 (#265 reopened)
    if (CoopMenuLoads()) {
        NetplayMenuLoadRead(); // coop-loadgap: from here on this copy's bags are the loaded game's
    }
    InventoryNewGame();
    if (!NetplayLinkUp() || !ThisCopyJoins()) {
        coop::ItemsForget(); // coop-waitkept
    }
    CoopWorldsLoadRead(); // (before the file's waiting things are read: they are the new world's)
    FishPoolsReset(); // coop-fishpools: the slot's file gives the records (none: the save's are player 1's, FishPoolsBegin)
    ProfileBagsRead(save_directory);

    const int layout = BagFileRead(save_directory);

    if (layout < 0) {
        std::printf("coop-inv: no P2 bag beside the slot; P2 starts with an empty bag\n");
        RingAfterLoad();
        return;
    }

    if (layout == 0) {
        std::fprintf(stderr, "coop-inv: %s is not a P2 bag; P2 starts with an empty bag\n", (save_directory / kFileName).string().c_str());
        RingAfterLoad();
        return;
    }

    if (layout < (int) kLayout) {
        std::fprintf(stderr, "coop-inv: the slot's co-op files are an older release's (layout %d): read as they are, kept once as <file>%s at the next save\n",
                     layout, kSlotBackupSuffix);
    }
    for (const P2Bag &bag : g_bags) { // (every joiner's the file held)
        if (bag.seeded) {
            std::fprintf(stderr, "coop-inv: P%d bag loaded (%d carried, %d gilda)\n", (int) (&bag - g_bags) + 1, Carried(bag.pack), bag.gilda);
        }
    }
    RingAfterLoad();
}

void CoopInventoryDelete(const std::filesystem::path &save_directory) {
    std::error_code error;
    fs::remove(save_directory / kFileName, error);
    fs::remove(save_directory / kBagsFile, error);
    fs::remove(save_directory / (std::string(kFileName) + kSlotBackupSuffix), error); // (save6: the backups with the slot)
    fs::remove(save_directory / (std::string(kBagsFile) + kSlotBackupSuffix), error);
}

namespace coop {
namespace {

void Put32(std::vector<unsigned char> &out, std::uint32_t v) {
    const auto *b = reinterpret_cast<const unsigned char *>(&v);

    out.insert(out.end(), b, b + sizeof v);
}

// save6: the players' section after the version-2 bytes (see kMoreMagic).
void MoreBagsAppend(std::vector<unsigned char> &out) {
    const std::uint32_t record = std::max<std::uint32_t>(g_more_record, kRecordSize);

    out.resize(std::max(out.size(), kPrefixSize), 0);
    Put32(out, kMoreMagic);
    Put32(out, kLayout);
    Put32(out, (std::uint32_t) (kMaxPlayers - 2));
    Put32(out, record);
    for (const coop::PlayerNum player : coop::PlayersAfter(coop::FirstJoinerSeat())) {
        const int    p = player.slot();
        const P2Bag &bag = g_bags[p];
        const auto  *pack = reinterpret_cast<const unsigned char *>(&bag.pack);
        const auto  *vol = reinterpret_cast<const unsigned char *>(bag.active_item_vol);
        const auto   at = out.size();

        out.push_back((unsigned char) coop::PlayerToWire(player));
        out.push_back(bag.seeded ? 1 : 0);
        out.insert(out.end(), pack, pack + sizeof bag.pack);
        out.insert(out.end(), vol, vol + sizeof bag.active_item_vol);
        out.push_back((unsigned char) (bag.gilda & 0xFF));
        out.push_back((unsigned char) (bag.gilda >> 8));
        out.push_back((unsigned char) bag.selected);
        out.insert(out.end(), g_more_tail[p].begin(), g_more_tail[p].end());
        out.resize(at + record, 0);
    }
}

// The section, when the file has one: the layout it was written in (2: an older release's file, players 3 up empty).
int MoreBagsRead(const unsigned char *data, std::size_t size) {
    std::uint32_t head[4] = {};

    if (size < kPrefixSize + sizeof head) {
        return 2;
    }
    std::memcpy(head, data + kPrefixSize, sizeof head);
    if (head[0] != kMoreMagic || head[1] < kLayout) {
        return 2;
    }
    if (head[3] < kRecordSize) {
        std::fprintf(stderr, "coop-inv: coop-p2.dat's players' records are %u bytes, fewer than layout 3's %zu: not read\n", head[3], kRecordSize);
        return (int) head[1];
    }
    std::size_t at = kPrefixSize + sizeof head;

    for (std::uint32_t i = 0; i < head[2] && at + head[3] <= size; i++, at += head[3]) {
        const int p = (int) data[at] - 1;

        if (p < 2 || p >= kMaxPlayers) {
            continue; // (a player past 6: none in this layout)
        }
        P2Bag bag;

        std::memcpy(&bag.pack, data + at + 2, sizeof bag.pack);
        std::memcpy(bag.active_item_vol, data + at + 2 + sizeof bag.pack, sizeof bag.active_item_vol);
        const unsigned char *rest = data + at + 2 + sizeof bag.pack + sizeof bag.active_item_vol;

        bag.gilda = (std::uint16_t) (rest[0] | (rest[1] << 8));
        bag.selected = std::clamp((int) rest[2], 1, 3);
        bag.seeded = data[at + 1] != 0 && bag.pack.num > 0 && bag.pack.num <= 100;
        g_bags[p] = bag.seeded ? bag : P2Bag{};
        g_more_tail[p].assign(data + at + kRecordSize, data + at + head[3]);
    }
    g_more_record = head[3];
    return (int) head[1];
}

// coop-p2.dat read into the bags: -1 no file, 0 not a bag, else its layout (2 an older release's, 3 up this one's and later).
int BagFileRead(const fs::path &save_directory) {
    std::vector<unsigned char> buffer(65536);
    const std::size_t          size = FilesRead(save_directory / kFileName, buffer.data(), buffer.size());

    if (size == 0) {
        return -1;
    }
    if (!InventoryRead(buffer.data(), size)) {
        return 0;
    }
    const int layout = MoreBagsRead(buffer.data(), size);

    if (std::any_of(g_bags + 2, g_bags + kMaxPlayers, [](const P2Bag &b) { return b.seeded; }) && !Mutated("bagsize_read")) {
        BagSizeNow();
    }
    return layout;
}

bool BagFileWrite(const fs::path &save_directory) {
    std::vector<unsigned char> bytes;

    InventoryWrite(bytes);

    MoreBagsAppend(bytes); // save6

    // (test hook DC_COOP_TEST_BAGFILE_FAILS=N: from this copy's Nth write on, into a folder that is not there, so it fails as on a full disk)
    static const int fails_from = TestEnvInt("DC_COOP_TEST_BAGFILE_FAILS", 0);
    COOP_LOCAL_FN(test) static int writes = 0;
    const bool       fails = fails_from > 0 && ++writes >= fails_from;
    const fs::path   path = (fails ? save_directory / "not-there" : save_directory) / kFileName;

    if (FilesWrite(path, bytes.data(), bytes.size(), true) != FilesResult::kWritten) {
        std::fprintf(stderr, "coop-inv: could not write %s\n", PathsDisplay(path).c_str());
        return false;
    }
    return true;
}

} // namespace

bool CoopSlotOldLayout(const std::filesystem::path &save_directory) {
    unsigned char     bag[kPrefixSize + 4] = {};
    unsigned char     party[12] = {};
    const std::size_t bag_size = FilesRead(save_directory / kFileName, bag, sizeof bag);
    const std::size_t party_size = FilesRead(save_directory / "coop-party.dat", party, sizeof party);
    std::uint32_t     magic = 0;

    std::memcpy(&magic, bag + kPrefixSize, sizeof magic);
    return (bag_size > 0 && (bag_size < sizeof bag || magic != kMoreMagic)) || (party_size > 0 && party_size < sizeof party);
}

// An older release's co-op files, kept once beside the slot before this release's first write into it.
void CoopSlotKeepOldLayout(const std::filesystem::path &written) {
    const fs::path save_directory = dc::save::SaveSlotOf(written); // coop-savefail-older: the slot's own files, not the new save's

    if (!CoopSlotOldLayout(save_directory)) {
        return;
    }
    std::string kept;

    for (const char *name : {kFileName, kBagsFile, "coop-party.dat"}) {
        const fs::path  from = save_directory / name;
        const fs::path  to = save_directory / (std::string(name) + kSlotBackupSuffix);
        std::error_code error;

        if (!fs::exists(from, error) || fs::exists(to, error)) {
            continue;
        }
        fs::copy_file(from, to, error);
        kept += (kept.empty() ? "" : ", ") + std::string(name) + (error ? " (not copied: " + error.message() + ")" : "");
    }
    if (!kept.empty()) {
        std::fprintf(stderr, "coop-save: an older release's co-op files kept once beside the slot as <file>%s: %s\n", kSlotBackupSuffix, kept.c_str());
    }
}

} // namespace coop

void CoopInventoryNewGame() {
    InventoryNewGame();
    if (!NetplayLinkUp()) {
        coop::ItemsForget(); // coop-waitkept: nothing of the last game goes into this one
    }
    coop::ItemsWaitingTake({}); // (linked too: the last save's)
    g_waiting_unread.clear();
    coop::FishPoolsReset(); // coop-fishpools
    // (the owners the lobby named for this new game stay; any other new game forgets the last slot's)
    if (!g_owners_for_new_game) {
        OwnersClear();
    }
    g_kept.clear();
    g_owners_for_new_game = false;
}

// Retail's, but a slot player 2 stole (aux_state 2) homes onto the partner while it is on the floor.
// Player 1's slots, and every slot while the bags are shared, move exactly as retail's.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
void CStealItem::Step() {
    sceVu0FVECTOR player;
    sceVu0FVECTOR direction;

    sceVu0CopyVector(player, CharaMain.pos);
    player[1] = 15.0f;

    // (R3 lane D, Jep 11-28: the partner's own target, read outside any scope and used by nothing since coop-sixlintdown's loop, gone.)
    // coop-six6: players 3-6's steals home onto their own bodies (while on the floor), as hers onto hers
    sceVu0FVECTOR bodies[coop::kMaxPlayers];

    for (const coop::PlayerNum joiner : coop::Joiners()) { // (coop-sixlintdown: the partner's by the same rule)
        const int slot = joiner.slot();

        sceVu0CopyVector(bodies[slot], player);
        if (coop::g_bodies[slot].visible) {
            bodies[slot][0] = coop::g_bodies[slot].pos[0];
            bodies[slot][2] = coop::g_bodies[slot].pos[2];
        }
    }

    this->angle += 0.31415927f;

    if (this->angle >= TWO_PI) {
        this->angle -= TWO_PI;
    }

    for (int i = 0; i < STEAL_ITEM_MAX; i++) {
        const int body = this->aux_state[i] >= 11 && this->aux_state[i] < 10 + coop::kMaxPlayers ? this->aux_state[i] - 10 : -1;
        float    *target = body >= 1 ? bodies[body] : player;

        switch (this->state[i]) {
            case StealItemState::Rise:
                this->speed[i] += 0.05f;
                this->pos[i][1] = this->base_height[i] + 12.0f * sinf(this->phase[i]);
                this->phase[i] += 0.034906585f;
                direction[0] = target[0] - this->pos[i][0];
                direction[1] = target[1] - this->pos[i][1];
                direction[2] = target[2] - this->pos[i][2];
                direction[3] = 1.0f;
                sceVu0Normalize(direction, direction);
                sceVu0ScaleVectorXYZ(direction, direction, this->speed[i]);
                this->pos[i][0] += direction[0];
                this->pos[i][1] += direction[1];
                this->pos[i][2] += direction[2];

                if (this->phase[i] >= HALF_PI) {
                    this->state[i] = StealItemState::Home;
                }

                break;

            case StealItemState::Home:
                if (DistVector(target, this->pos[i]) <= 5.0f) {
                    this->state[i] = StealItemState::Arrived;
                    break;
                }

                this->speed[i] += 0.02f;
                direction[0] = target[0] - this->pos[i][0];
                direction[1] = target[1] - this->pos[i][1];
                direction[2] = target[2] - this->pos[i][2];
                direction[3] = 1.0f;
                sceVu0Normalize(direction, direction);
                sceVu0ScaleVectorXYZ(direction, direction, this->speed[i]);
                this->pos[i][0] += direction[0];
                this->pos[i][1] += direction[1];
                this->pos[i][2] += direction[2];
                break;

            default:
                break;
        }
    }
}
} // namespace dc::game

// Retail's, but an arrived slot player 2 stole puts a bag item straight into player 2's bag (with its
// message) instead of handing it to DunMoveChara, which gives the party what it returns. An
// attachment, or a bag item player 2 no longer has room for, goes to the party as retail's does.
// coop-stealback (Jep's rc1 playtest): retail calls this only from player 1's play step while he is up (DunMoveChara:
// CheckLife), so her stolen item, its bag and its message, waited for his knock-down, chest or script to end. Her arrived
// slots (aux_state 2) are now hers to take, on her own step (coop::PartnerStealArrives); this takes them only once she has
// handed one back (aux_state 3: another player's message waits for a key), or she is off the floor.
namespace dc::game { // repin: was PORT_OVERRIDE; a recipe removes the game's own definition
int CStealItem::checkEvent() {
    for (int i = 0; i < STEAL_ITEM_MAX; i++) {
        if (this->state[i] != StealItemState::Arrived) {
            continue;
        }

        // (her slot homes onto her only while she is on the floor, Step; off it, his tick takes it as before)
        const int code = this->aux_state[i];
        const int body = coop::StealCodeSlot(code); // (coop-six6: whose body, -1 player 1's)

        if (body >= 0 && code == coop::StealCodeFlying(body) && coop::g_bodies[body].visible) {
            continue;
        }

        this->state[i] = StealItemState::None;

        bool partners = body >= 0;

        this->aux_state[i] = -1;

        if (partners && coop::PartnerGetItem(body + 1, this->item[i], -1, true)) { // (coop-six6: its own bag and message, by player)
            std::printf("coop-inv: player %d's stolen item %d into its own bag\n", body + 1, this->item[i]); // (coop-onepath S4: one line)
            continue;
        }

        if (partners) {
            coop::PartnerPickupRaised(this->item[i], body + 1); // coop-itemprompt: his tick shows it, but it is its thief's player's
        }

        return this->item[i];
    }

    return -1;
}
} // namespace dc::game

namespace coop {

void SlotTrace() {
    static const bool on = TestEnv("DC_COOP_SLOTTRACE") != nullptr;
    COOP_LOCAL_FN(log) static int        was[2] = {-1, -1};
    COOP_LOCAL_FN(log) static int        ticks = 0;

    if (!on) {
        return;
    }
    ticks++; // (cand57: 86c6a100 dropped it; the trace said tick 0 forever and q-p2-quickslot never reached its end line)
    int now[2] = {(int) itemNowSel, (int) BagOf(TestJoinerPlayer()).selected}; // ("P2": the run's joiner)

    if (now[0] != was[0] || now[1] != was[1] || ticks % 120 == 0) {
        InputPadState local = InputGetPad(0);
        std::printf("coop-slot: tick %d P1 slot %d P2 slot %d local %d pad0 buttons %04x stick %d %d menu mode %d at %.0f %.0f task %#x mode %d\n", ticks,
                    now[0], now[1], coop::LinkPlayer().n(), (unsigned) local.buttons, (int) local.left_x, (int) local.left_y, PadMenuThreshold(),
                    CharaMain.pos[0], CharaMain.pos[2], (unsigned) gameTask, BtGameModeFlag);
        was[0] = now[0];
        was[1] = now[1];
    }
}

} // namespace coop

// coop-keyring: CDngStatusData::LostGateKey's co-op rule (coop::RingLostGateKey).
bool CoopRingLostGateKey(CDngStatusData *status) {
    return coop::RingLostGateKey(status);
}

// coop-keyfloor: CDngStatusData::GetItem's uses for a new item: a floor key's are its floor (coop::KeyFloorTag).
int CoopKeyFloorTag(int item, int volume) {
    return coop::KeyFloorTag(item, volume);
}

// coop-worldkeys: CDngStatusData's lookups for a ring item (RingOn): the world's ring, whichever status asks (the party's,
// a menu's copy: the ring is in none of them). Each logs "coop-ring: ..." for a give and a loss.
bool CoopRingSearch(int item, int *slot) {
    if (!coop::RingOn() || !coop::RingItem(item)) {
        return false;
    }
    const ITEM_PACK &ring = coop::SharedRing();

    *slot = -1;
    for (int i = 0; i < ring.num && i < 103 && *slot < 0; i++) {
        *slot = ring.item[i] == item ? i : -1;
    }
    if (item == ITEM_FISHING_ROD) { // coop-rodring: a fishing board's script (and anything else) asking for the rod
        std::fprintf(stderr, "coop-ring: the fishing rod asked for at link tick %lld (player %d's copy): %s\n", (long long) NetplayLinkTick(), coop::OwnPlayer().n(),
                     *slot >= 0 ? "on the ring" : "not on the ring");
    }
    return true;
}

bool CoopRingLost(int item, int *slot) {
    if (!CoopRingSearch(item, slot)) {
        return false;
    }
    if (*slot >= 0) {
        ITEM_PACK &ring = coop::SharedRing();

        ring.item[*slot] = -1;
        ring.item_vol[*slot] = 0;
        std::fprintf(stderr, "coop-ring: item %d lost from the ring (slot %d)\n", item, *slot);
    }
    return true;
}

// coop-bags (recipe 0068, EdAddMaxItem): retail's one writer of the bag size; every bag takes it at once.
void CoopBagSizeRaised(int size) {
    coop::BagSizeRaised(size);
}

bool CoopRingCheckGet(int item) {
    if (!coop::RingOn() || !coop::RingItem(item)) {
        return false;
    }
    const ITEM_PACK &ring = coop::SharedRing();

    for (int i = 0; i < ring.num && i < 103; i++) {
        if (ring.item[i] < ITEM_DUNGEON_START) {
            return true;
        }
    }
    return false; // (full: the game's own rule, as before)
}

// coop-worldkeys: the event Use Item window (InitEventItemSelect: a door's, a villager's, the town's) lists the pack it is
// given; with the ring on it gets a view of that pack with the ring's items in its empty slots (past its last slot when
// it has none), and the item the window takes (vanish) leaves the pack or the ring it came from. Logs "coop-ring: the
// Use Item window shows N of the ring's items" and "coop-ring: the Use Item window took item I from the ring".
namespace {

ITEM_PACK  g_event_view{};
ITEM_PACK *g_event_pack = nullptr;
s16        g_event_ring_slot[103]; // the ring's slot each view slot shows, -1 the pack's own

} // namespace

ITEM_PACK *CoopEventItemPack(ITEM_PACK *pack) {
    g_event_pack = nullptr;
    if (pack == nullptr || !coop::RingOn()) {
        return pack;
    }
    const ITEM_PACK &ring = coop::SharedRing();
    int              shown = 0;

    g_event_view = *pack;
    g_event_pack = pack;
    std::fill(std::begin(g_event_ring_slot), std::end(g_event_ring_slot), (s16) -1);
    for (int r = 0; r < ring.num && r < 103; r++) {
        if (!coop::RingItem(ring.item[r])) {
            continue;
        }
        int free = -1;

        for (int i = 0; i < 103 && free < 0; i++) {
            free = g_event_view.item[i] < ITEM_DUNGEON_START && (i < g_event_view.num || i == g_event_view.num) ? i : -1;
        }
        if (free < 0) {
            break;
        }
        if (free == g_event_view.num) {
            g_event_view.num++;
        }
        g_event_view.item[free] = ring.item[r];
        g_event_view.item_vol[free] = ring.item_vol[r];
        g_event_ring_slot[free] = (s16) r;
        shown++;
    }
    std::fprintf(stderr, "coop-ring: the Use Item window shows %d of the ring's items\n", shown);
    return &g_event_view;
}

void CoopEventItemTaken(int slot) {
    if (g_event_pack == nullptr || slot < 0 || slot >= 103) {
        return;
    }
    if (g_event_ring_slot[slot] >= 0) {
        ITEM_PACK &ring = coop::SharedRing();
        const int  r = g_event_ring_slot[slot];

        std::fprintf(stderr, "coop-ring: the Use Item window took item %d from the ring\n", ring.item[r]);
        ring.item[r] = 0;
        g_event_ring_slot[slot] = -1;
        return;
    }
    if (slot < g_event_pack->num) {
        g_event_pack->item[slot] = 0;
    }
}

bool CoopRingGet(int item, int *slot) {
    if (!CoopRingCheckGet(item)) {
        return false;
    }
    ITEM_PACK &ring = coop::SharedRing();
    const int  i = coop::RingFree(ring);

    if (i < 0) {
        return false;
    }
    ring.item[i] = (s16) item;
    ring.item_vol[i] = (s16) coop::KeyFloorTag(item, ItemDataToHaveCopy(item));
    *slot = i;
    std::fprintf(stderr, "coop-ring: item %d into the ring (slot %d, player %d's copy)\n", item, i, coop::OwnPlayer().n());
    return true;
}
