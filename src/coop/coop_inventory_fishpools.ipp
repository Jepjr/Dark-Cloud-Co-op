// coop_inventory.cpp's part: each player's own fishing points. Included by coop_inventory.cpp (one translation unit), never compiled alone (v0.4 item 10 part 5).

// ---- coop-fishpools (Jep 11-17): each player's own fishing points, always (coop-eventslots' records, Jep 11-11) ----
// Every seated player has their own fishing record (g_fish_records, by player index, 0 = player 1): the points, the log (the
// game's 64 biggest catches) and Mardan Garayan's count. A profile not playing keeps theirs by name (g_fish_kept), and every
// one is written to the slot's coop-bags.json beside the bags. The save's own record (SaveData's fishing_point, fish_data,
// mardan_garayan_caught: what the game's fishing, its exchange and its log read and write) is only a VIEW of them (FishPut):
//   - game.coop_fishing_shared on (the party's): the TOTAL of every player in the game (points and Mardan's count summed, the
//     points shown at most 9999 as the game's counter; the log the 64 biggest of all their catches);
//   - off (each player's, FishingPerPlayer): the own record of the player whose activity runs (their fishing, their own event's
//     menus, their menu's writes: FishRecordSwap in and out around it), else player 1's.
// What the game changed in the view since it was put there is the activity's player's (FishTake): their own record takes it
// whole when the view is theirs; in the party's view a gain (a catch) goes to their own pool and its log entry to their own
// log, and a spend (the exchange) comes off every player in the game equally (FishSpend). The view is made again at every
// turn and every tick (FishPoolsStep), so switching the setting either way only changes what is shown: no point moves.
// Cause of the bug this replaces (coop-eventslots' one party pool, the save's): switching to the party's folded every
// player's record into player 1's (the save's) and emptied theirs, so switching back left every point with player 1.
// Every copy alike: the records and the view are in the state set (snapshot-allow.txt *g_fish_records, *g_fish_pools) and in
// the checksum (FishPoolsHash); the players in the game are the lockstep's (FishPresent); the join gives the joiner's profile
// record with their bag (ProfileBagsJoinBag/Take). Out of co-op (no own bags) there are no profiles: the
// save's record alone is the party's, as retail's.
namespace coop {
void ProfileBagsGive(CUserStatus &status_ref, const std::vector<std::string> &players); // (coop-fishing3's test hook seats profiles by it)
namespace {
constexpr int kFishNameBytes = 24; // (a profile name, zero-padded; longer ones are cut)
constexpr int kFishKeptNames = 16; // (the kept board's names: more profiles than that keep their biggest catches unnamed: never shown)

struct FishRecord {
    std::int32_t points = 0;
    SV_FISH_DATA log[64] = {};
    std::int32_t mardan = 0;
};

static_assert(16 + sizeof(ProfileBag) + sizeof(FishRecord) + 3 <= kJoinWordsMax, "a join bag's words fit their buffer");
FishRecord                        g_fish_records[kMaxPlayers]; // every seated player's own, by player index (0: player 1)
COOP_SHARED(g_fish_records);
std::map<std::string, FishRecord> g_fish_kept;                 // the records of profiles not playing, by name (coop-bags.json)
COOP_LOCAL(g_fish_kept, "this copy's slot file's fishing records of profiles not playing (its own save)");
bool                              g_fish_saved_per_player = false; // the setting the slot's coop-bags.json was written under
COOP_LOCAL(g_fish_saved_per_player, "the setting this copy's slot file was written under");

struct FishPools {
    FishRecord   view;            // what FishPut last put in the save: a change to the save since is the game's (FishTake)
    std::int32_t on = 0;          // the records are the players' (a load, the lobby's give, or the first step with own bags)
    std::int32_t per_player = 0;  // the setting the view was made under
    std::int32_t present = 1;     // the players in the game it was made with (bit k: player index k)
    std::int32_t owner = 0;       // whose own record the view is (each player's), or whose activity it is (the party's)
    std::int32_t inside[kMaxPlayers] = {}; // FishRecordSwap: player k's activity under way (1), and the owner before it
    std::int32_t outer[kMaxPlayers] = {};
    // coop-fishpools2: apart, each copy's own changes to every pool (points, Mardan's count), summed since the game began, by the
    // player whose copy made them: apart[w][k]. Each is written on one copy alone (w's), so the apart sync carries them with no
    // clash (FishSlotRead/Write, coop_worlds.cpp kFishGain): the other copy adds what it had not had yet.
    std::int32_t apart[kMaxPlayers][kMaxPlayers][2] = {};
    // coop-fishing3 (Jep 11-17: the fishing log names each catch's player by profile, profiles not in the game too): each seat's
    // profile name; the kept board, the 64 biggest catches of the slot's profiles not seated (g_fish_kept is the host's alone, so
    // the board is what every copy shows of them), each with its name; and whose each entry of the view's log is (FishLogWho).
    // Every copy alike: set from the host's file at its load, carried to a joiner in the state set, changed at a join by the
    // joiner's name on every copy (FishJoinTake). Names are zero-padded, so the bytes (the checksum's) are the same everywhere.
    char         seat_names[kMaxPlayers][kFishNameBytes] = {};
    char         kept_names[kFishKeptNames][kFishNameBytes] = {};
    SV_FISH_DATA kept_log[64] = {};
    std::int8_t  kept_who[64] = {};  // (a kept name's number, -1 none)
    std::int8_t  view_who[64] = {};  // the view's log entry i: its seat (0-5), a kept name (kMaxPlayers + n), -1 none
};
FishPools g_fish_pools;
COOP_SHARED(g_fish_pools);

int g_exchange_open_point = 0; // this copy's own exchange's points at its open (FishExchangeOpens; only its own menu reads it)
COOP_LOCAL(g_exchange_open_point, "this copy's own exchange's points at its open (FishExchangeOpens; only its own menu reads it)");
std::int64_t g_test_seed_tick = -1; // (tests: the link tick DC_COOP_TEST_FISH_POOLS set the records on, the hooks below count from it)
COOP_LOCAL(g_test_seed_tick, "a test's hook or line (this copy's)");

FishRecord SaveRecord() {
    FishRecord r;

    if (SaveData != nullptr) {
        r.points = *SaveData->CoopFishingPointWord();
        std::memcpy(r.log, SaveData->CoopFishLog(), sizeof r.log);
        r.mardan = *SaveData->CoopMardanWord();
    }
    return r;
}

void SavePut(const FishRecord &r) {
    if (SaveData != nullptr) {
        *SaveData->CoopFishingPointWord() = r.points;
        std::memcpy(SaveData->CoopFishLog(), r.log, sizeof r.log);
        *SaveData->CoopMardanWord() = r.mardan;
    }
}

bool LogEntry(const SV_FISH_DATA &e) {
    return e.rank > 0.0f && e.fish_id >= 0;
}

bool SameEntry(const SV_FISH_DATA &a, const SV_FISH_DATA &b) {
    return std::memcmp(&a, &b, sizeof a) == 0;
}

// A catch into a log, as the game's CSaveData::SetFishingRank does it (the first empty entry, else over the smallest; then
// biggest first).
void LogInsert(SV_FISH_DATA *log, const SV_FISH_DATA &catch_entry) {
    float lowest = -1.0f;
    int   lowest_at = -1;
    int   i = 0;

    for (; i < 64; i++) {
        if (log[i].rank <= 0.0f) {
            log[i] = catch_entry;
            break;
        }
        if (lowest < 0.0f || lowest > log[i].rank) {
            lowest_at = i;
            lowest = log[i].rank;
        }
    }
    if (i == 64 && lowest_at >= 0) {
        log[lowest_at] = catch_entry;
    }
    for (int j = 0; j < 63; j++) {
        for (int k = j + 1; k < 64; k++) {
            if (log[j].rank < log[k].rank) {
                std::swap(log[j], log[k]);
            }
        }
    }
}

// The party's log: the 64 biggest catches of every seat's record (coop-fishing3: in the game or not: a player who left keeps
// theirs in their seat) and of the kept board (the slot's other profiles), biggest first (a tie: the lower player number, then
// that player's own order, then the board's); who[i]: whose entry i is (a seat, kMaxPlayers + a kept name, -1 none).
// DC_COOP_MUTATE=fishlog_present_only (twin): the players in `present` alone, as before.
void LogOfParty(const FishRecord *records, int present, SV_FISH_DATA *out, std::int8_t *who, const FishPools *board) {
    std::vector<std::pair<SV_FISH_DATA, int>> all;
    const bool                                everyone = board != nullptr && !Mutated("fishlog_present_only");

    for (int k = 0; k < kMaxPlayers; k++) {
        for (int i = 0; (everyone || (present >> k & 1) != 0) && i < 64; i++) {
            if (LogEntry(records[k].log[i])) {
                all.emplace_back(records[k].log[i], k);
            }
        }
    }
    for (int i = 0; everyone && i < 64; i++) {
        if (LogEntry(board->kept_log[i]) && board->kept_who[i] >= 0) {
            all.emplace_back(board->kept_log[i], kMaxPlayers + board->kept_who[i]);
        }
    }
    std::stable_sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.first.rank > b.first.rank; });
    for (int i = 0; i < 64; i++) {
        out[i] = i < (int) all.size() ? all[(std::size_t) i].first : SV_FISH_DATA{};
        if (who != nullptr) {
            who[i] = (std::int8_t) (i < (int) all.size() ? all[(std::size_t) i].second : -1);
        }
    }
}

// The view of `records` for the players in `present`: the party's total, or `owner`'s own. who (may be null): whose each log
// entry is; board (may be null): the names and the kept board (FishPools), whose catches the party's log shows too.
FishRecord ViewOf(const FishRecord *records, int present, bool per_player, int owner, std::int8_t *who = nullptr, const FishPools *board = nullptr) {
    if (per_player) {
        const int k = owner >= 0 && owner < kMaxPlayers ? owner : 0;

        for (int i = 0; who != nullptr && i < 64; i++) {
            who[i] = (std::int8_t) (LogEntry(records[k].log[i]) ? k : -1);
        }
        return records[k];
    }
    FishRecord   view;
    std::int64_t points = 0, mardan = 0;

    for (int k = 0; k < kMaxPlayers; k++) {
        if ((present >> k & 1) != 0) {
            points += records[k].points;
            mardan += records[k].mardan;
        }
    }
    view.points = (std::int32_t) std::min<std::int64_t>(points, 9999);
    view.mardan = (std::int32_t) std::min<std::int64_t>(mardan, 0x7fffffff);
    LogOfParty(records, present, view.log, who, board);
    return view;
}

// A spend off the players in `present`, equally: each pays an equal share; a player whose pool runs out pays what they have and
// the rest is shared out the same way among the others, until it is paid. A share that does not divide: one point more each
// from the largest pools left (a tie: the lower player number). Returns what could not be paid (nobody has any left).
// `field` picks the points or Mardan's count.
int SpendOf(FishRecord *records, int present, int amount, std::int32_t FishRecord::*field) {
    while (amount > 0) {
        int seats[kMaxPlayers], n = 0;

        for (int k = 0; k < kMaxPlayers; k++) {
            if ((present >> k & 1) != 0 && records[k].*field > 0) {
                seats[n++] = k;
            }
        }
        if (n == 0) {
            break;
        }
        const int share = amount / n;
        int       more = amount % n;
        int       take[kMaxPlayers] = {};

        for (int i = 0; i < n; i++) {
            take[seats[i]] = std::min(records[seats[i]].*field, share);
        }
        // (the remainder: by what is left after the share, largest first, then the lower player number)
        int order[kMaxPlayers];

        std::copy(seats, seats + n, order);
        std::stable_sort(order, order + n, [&](int a, int b) { return records[a].*field - take[a] > records[b].*field - take[b]; });
        for (int i = 0; i < n && more > 0; i++) {
            if (records[order[i]].*field - take[order[i]] > 0) {
                take[order[i]]++;
                more--;
            }
        }
        for (int i = 0; i < n; i++) {
            records[seats[i]].*field -= take[seats[i]];
            amount -= take[seats[i]];
        }
    }
    return amount;
}

// coop-fishing3: a name into a pools field, zero-padded (cut to its room).
void NameInto(char *field, const std::string &name) {
    std::memset(field, 0, kFishNameBytes);
    std::memcpy(field, name.data(), std::min<std::size_t>(name.size(), kFishNameBytes - 1));
}

// The kept board's number for a name: its own, or a free one taken (-1: the board's names are full).
int KeptName(FishPools &p, const std::string &name) {
    for (int n = 0; n < kFishKeptNames; n++) {
        if (p.kept_names[n][0] != 0 && name.compare(0, kFishNameBytes - 1, p.kept_names[n]) == 0) {
            return n;
        }
    }
    for (int n = 0; n < kFishKeptNames; n++) {
        if (p.kept_names[n][0] == 0) {
            NameInto(p.kept_names[n], name);
            return n;
        }
    }
    return -1;
}

// The board's entries plus `more` (each with its kept name's number), the 64 biggest kept, biggest first (a tie: the board's
// own order first); names no entry uses any more are let go.
void KeptBoardPut(FishPools &p, const std::vector<std::pair<SV_FISH_DATA, int>> &more) {
    std::vector<std::pair<SV_FISH_DATA, int>> all;

    for (int i = 0; i < 64; i++) {
        if (LogEntry(p.kept_log[i]) && p.kept_who[i] >= 0) {
            all.emplace_back(p.kept_log[i], p.kept_who[i]);
        }
    }
    all.insert(all.end(), more.begin(), more.end());
    std::stable_sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.first.rank > b.first.rank; });
    bool used[kFishKeptNames] = {};

    for (int i = 0; i < 64; i++) {
        const bool in = i < (int) all.size();

        p.kept_log[i] = in ? all[(std::size_t) i].first : SV_FISH_DATA{};
        p.kept_who[i] = (std::int8_t) (in ? all[(std::size_t) i].second : -1);
        if (in) {
            used[all[(std::size_t) i].second] = true;
        }
    }
    for (int n = 0; n < kFishKeptNames; n++) {
        if (!used[n]) {
            std::memset(p.kept_names[n], 0, kFishNameBytes);
        }
    }
}

// The kept board made again from the host's kept records (a load, the lobby's seating): every one of their catches, by name.
void KeptBoardBuild() {
    FishPools &p = g_fish_pools;
    std::vector<std::pair<SV_FISH_DATA, int>> all;

    std::memset(p.kept_names, 0, sizeof p.kept_names);
    std::fill(std::begin(p.kept_log), std::end(p.kept_log), SV_FISH_DATA{});
    std::fill(std::begin(p.kept_who), std::end(p.kept_who), (std::int8_t) -1);
    // (biggest first over every profile, so the board's 16 names are those of the biggest catches)
    std::vector<std::pair<SV_FISH_DATA, std::string>> catches;

    for (const auto &[name, r] : g_fish_kept) { // (one set aside as name#2: that profile's too)
        for (const SV_FISH_DATA &e : r.log) {
            if (LogEntry(e)) {
                catches.emplace_back(e, name.substr(0, name.find('#')));
            }
        }
    }
    std::stable_sort(catches.begin(), catches.end(), [](const auto &a, const auto &b) { return a.first.rank > b.first.rank; });
    for (const auto &[e, name] : catches) {
        if (all.size() >= 64) {
            break;
        }
        if (const int n = KeptName(p, name); n >= 0) {
            all.emplace_back(e, n);
        }
    }
    KeptBoardPut(p, all);
}

// A seat's profile changes on every copy (a join): the joiner's catches leave the board (their record is their seat's now),
// and the seat's old profile's record goes on it, under its name.
void KeptBoardSeat(int seat, const std::string &name) {
    FishPools        &p = g_fish_pools;
    const std::string was(p.seat_names[seat], strnlen(p.seat_names[seat], kFishNameBytes));
    std::string       cut = name.substr(0, kFishNameBytes - 1);

    for (int i = 0; i < 64; i++) {
        if (p.kept_who[i] >= 0 && cut == p.kept_names[p.kept_who[i]]) {
            p.kept_log[i] = SV_FISH_DATA{};
            p.kept_who[i] = -1;
        }
    }
    std::vector<std::pair<SV_FISH_DATA, int>> more;

    if (!was.empty() && was != cut) {
        const int n = KeptName(p, was);

        for (int i = 0; n >= 0 && i < 64; i++) {
            if (LogEntry(g_fish_records[seat].log[i])) {
                more.emplace_back(g_fish_records[seat].log[i], n);
            }
        }
    }
    KeptBoardPut(p, more);
    NameInto(p.seat_names[seat], name);
}

nlohmann::json RecordJson(const FishRecord &r) {
    nlohmann::json log = nlohmann::json::array();

    for (const SV_FISH_DATA &e : r.log) {
        log.push_back({e.fish_id, e.rank, e.unk_8, e.unk_C});
    }
    return {{"points", r.points}, {"mardan", r.mardan}, {"log", log}};
}

FishRecord JsonRecord(const nlohmann::json &j) {
    FishRecord r;

    r.points = j.value("points", 0);
    r.mardan = j.value("mardan", 0);
    const nlohmann::json log = j.value("log", nlohmann::json::array());

    for (std::size_t i = 0; i < 64 && i < log.size(); i++) {
        r.log[i].fish_id = log[i].at(0).get<std::int32_t>();
        r.log[i].rank = log[i].at(1).get<float>();
        r.log[i].unk_8 = log[i].at(2).get<float>();
        r.log[i].unk_C = log[i].at(3).get<float>();
    }
    return r;
}

std::string PoolsSaid(const FishRecord *records, int present) {
    std::string said;

    for (int k = 0; k < kMaxPlayers; k++) {
        if ((present >> k & 1) != 0) {
            said += (said.empty() ? "P" : ", P") + std::to_string(k + 1) + " " + std::to_string(records[k].points);
        }
    }
    return said;
}

// The players in the game now, on every copy alike: player 1 always; the linked player from the lockstep's join tick
// (NetplayPartnerLinked: the same tick on every copy) until they leave or drop. (Netplay links two players; a third's seat
// joins this mask when the link carries one.)
int FishPresent() {
    // (coop-stayer36c, same rules: linked, the players in the lockstep's copies, alike on every copy: "player 2 linked" was the host's pair
    // partner's link on the host and the copy's own on player 2's, so a player 2 coming back to the host and player 3 took the state set with
    // the pools present 0b11 where the group's said 0b01, its replay parting there. DC_COOP_MUTATE=fish_present_two (twin): as before.)
    // (a pair's catch-up keeps the rule below: the host's recording was its own, alone, as the joiner's replay of it; a star joiner's replay
    // plays the group's copy set, NetplayStarReplaying)
    // (R1 step 6: by the schedule alone: a catch-up's S..J has an empty set, so no bits and the rule below, as before; a star join's replay
    // the group's set)
    if (NetplayLinkUp() && !Mutated("fish_present_two")) {
        int bits = 0;

        for (const coop::PlayerNum p : coop::Players()) {
            bits |= NetplayCopySteps(p) ? 1 << p.slot() : 0;
        }
        if (bits != 0) {
            return bits;
        }
    }
    // (coop-fishpools2: apart the link is down, but both players are still in the game, each in their own world)
    return NetplayPartnerLinked() || (CoopWorldsSteppedApart() && !Mutated("fishpools_apart_off")) ? 0b11 : 0b01;
}

bool Nothing(const FishRecord &r) {
    return r.points == 0 && r.mardan == 0 && std::none_of(std::begin(r.log), std::end(r.log), LogEntry);
}

// How full: the points, then the catches in the log, then Mardan Garayan's count.
std::array<int, 3> Fullness(const FishRecord &r) {
    return {(int) r.points, (int) std::count_if(std::begin(r.log), std::end(r.log), LogEntry), (int) r.mardan};
}

bool PoolsOn() {
    return OwnBags() && SaveData != nullptr && !Mutated("fishpools_off");
}

std::int64_t TotalPoints() {
    std::int64_t total = 0;

    for (const FishRecord &r : g_fish_records) {
        total += r.points;
    }
    for (const auto &[name, r] : g_fish_kept) {
        total += r.points;
    }
    return total;
}

// coop-fishpools2: apart, each copy plays its own world: what its game changes is its own player's (no activity of another player
// runs there), and its view (each player's) is its own player's. DC_COOP_MUTATE=fishpools_apart_off (twin): as together (player 1's).
bool ApartHere() {
    return CoopWorldsSteppedApart() && !Mutated("fishpools_apart_off"); // (coop-fishjoin: alike in a new friend's join)
}

// coop-arrivegather (her catch-up into his held Matataki arrival, OUT OF SYNC at 180, the pools' owner alone apart: 0 on his copy, 1 on
// hers from the replay's first tick): apart, the view's default owner is the game's player's (GamePlayerIndex), not this copy's own
// player: a catch-up's replay steps the other's world, whose game's player is the other (coop-mergeload's rule, DCO-157), so the
// replay credited his world's fishing view to her. DC_COOP_MUTATE=fish_owner_own (twin): this copy's own player, as before.
int DefaultOwner() {
    if (!ApartHere()) {
        return 0;
    }
    return std::clamp(Mutated("fish_owner_own") ? coop::OwnPlayer().or_host().slot() : GamePlayerIndex(), 0, kMaxPlayers - 1);
}

void FishTakeView();

// What the game changed in the view since FishPut: the view's player's (g_fish_pools.owner); apart, also counted as this copy's.
void FishTake() {
    std::int32_t before[kMaxPlayers][2];

    for (int k = 0; k < kMaxPlayers; k++) {
        before[k][0] = g_fish_records[k].points;
        before[k][1] = g_fish_records[k].mardan;
    }
    FishTakeView();
    if (ApartHere()) {
        const int w = DefaultOwner();

        for (int k = 0; k < kMaxPlayers; k++) {
            g_fish_pools.apart[w][k][0] += g_fish_records[k].points - before[k][0];
            g_fish_pools.apart[w][k][1] += g_fish_records[k].mardan - before[k][1];
        }
    }
}

// coop-signfix: what was taken is the view now, so a second take before the next FishPut takes nothing again. Cause of the bug
// (tests/test_sign.py's exchange: the save's 500 points became player 1's 1000): FishPoolsStep takes twice a step (before its
// test hooks and after them) and the view stayed the one FishPut had made, so a change of the save outside an activity's swap
// (a script's or a hook's) was taken twice in that step: a gain added twice, a spend paid twice, a catch logged twice.
// DC_COOP_MUTATE=fishtake_twice (twin): the view left as FishPut made it, as before.
void FishTaken(const FishRecord &now) {
    if (!Mutated("fishtake_twice")) {
        g_fish_pools.view = now;
    }
}

void FishTakeView() {
    FishPools       &p = g_fish_pools;
    const FishRecord now = SaveRecord();

    if (std::memcmp(&now, &p.view, sizeof now) == 0) {
        return;
    }
    const int who = p.owner >= 0 && p.owner < kMaxPlayers ? p.owner : 0;
    FishRecord &own = g_fish_records[who];

    if (p.per_player != 0) {
        if (own.points != now.points) {
            std::fprintf(stderr, "coop-fishpools: player %d's own fishing points %d -> %d at link tick %lld (each player's own)\n", who + 1, own.points, now.points,
                         (long long) NetplayLinkTick());
        }
        own = now; // (their own record was the view: what the game made of it is theirs)
        FishTaken(now);
        return;
    }
    const int gain = now.points - p.view.points;
    const int mardan = now.mardan - p.view.mardan;

    if (gain > 0) {
        own.points = std::min(own.points + gain, 9999);
        std::fprintf(stderr, "coop-fishpools: player %d gains %d fishing points into their own (%d) at link tick %lld: %s\n", who + 1, gain, own.points,
                     (long long) NetplayLinkTick(), PoolsSaid(g_fish_records, p.present).c_str());
    } else if (gain < 0) {
        const std::string was = PoolsSaid(g_fish_records, p.present);
        const int         left = SpendOf(g_fish_records, p.present, -gain, &FishRecord::points);

        std::fprintf(stderr, "coop-fishpools: player %d spends %d fishing points, every player alike, at link tick %lld: %s -> %s%s\n", who + 1, -gain,
                     (long long) NetplayLinkTick(), was.c_str(), PoolsSaid(g_fish_records, p.present).c_str(),
                     left > 0 ? (" (" + std::to_string(left) + " not paid: nobody has any left)").c_str() : "");
    }
    if (mardan > 0) {
        own.mardan += mardan;
    } else if (mardan < 0) {
        SpendOf(g_fish_records, p.present, -mardan, &FishRecord::mardan);
    }
    // The log: what is in the view now and was not before (a catch: SetFishingRank's entry) goes into their own log.
    bool used[64] = {};

    for (const SV_FISH_DATA &e : now.log) {
        if (!LogEntry(e)) {
            continue;
        }
        bool was = false;

        for (int i = 0; i < 64 && !was; i++) {
            if (!used[i] && SameEntry(p.view.log[i], e)) {
                used[i] = was = true;
            }
        }
        if (!was) {
            LogInsert(own.log, e);
            std::fprintf(stderr, "coop-fishpools: player %d's catch (fish %d, %.0f) into their own log at link tick %lld\n", who + 1, (int) e.fish_id,
                         (double) e.rank, (long long) NetplayLinkTick());
        }
    }
    FishTaken(now);
}

// The view for the players in the game now, under the setting now, into the save.
void FishPut(int owner) {
    FishPools &p = g_fish_pools;
    const int  present = FishPresent();
    const bool per_player = FishingPerPlayer();

    const bool said = per_player != (p.per_player != 0) || present != p.present;

    p.per_player = per_player ? 1 : 0;
    p.present = present;
    p.owner = owner;
    p.view = ViewOf(g_fish_records, present, per_player, owner, p.view_who, &p);
    if (said) { // (shown: what player 1's view shows outside an activity: the total, or his own)
        std::fprintf(stderr, "coop-fishpools: shown now %s, %d points, at link tick %lld (%s)\n", per_player ? "each player's own" : "the party's total",
                     (int) p.view.points, (long long) NetplayLinkTick(), PoolsSaid(g_fish_records, present).c_str());
    }
    SavePut(p.view);
}

// Test hook (DC_COOP_TEST_FISH_POOLS_MATH=1, every copy at its first pool step): the pools' rules on made-up players, three and
// more (netplay links two; the rules are written for any number): each case's records before and after, said.
void FishPoolsMathSelfTest() {
    COOP_TEST_SWITCH(bool, on, TestEnvOn("DC_COOP_TEST_FISH_POOLS_MATH"));
    COOP_LOCAL_FN(test) static int done = -1;

    if (!on || done == TestJobGeneration()) {
        return;
    }
    done = TestJobGeneration();
    struct Case {
        const char *name;
        int         points[4];
        int         present;
        int         spend;
    };
    const Case cases[] = {
        {"three alike", {300, 300, 300, 0}, 0b0111, 90},
        {"three, a remainder of 2", {100, 100, 100, 0}, 0b0111, 8},
        {"three, one runs out", {10, 200, 300, 0}, 0b0111, 120},
        {"three, two run out", {5, 7, 500, 0}, 0b0111, 100},
        {"three, a tie for the remainder", {50, 80, 80, 0}, 0b0111, 4},
        {"four, one not in the game", {100, 100, 100, 999}, 0b0111, 30},
        {"three, more than all", {10, 20, 30, 0}, 0b0111, 100},
    };
    for (const Case &c : cases) {
        FishRecord r[kMaxPlayers];

        for (int k = 0; k < 4; k++) {
            r[k].points = c.points[k];
        }
        const FishRecord view = ViewOf(r, c.present, false, 0);
        const int        left = SpendOf(r, c.present, c.spend, &FishRecord::points);

        std::fprintf(stderr, "coop-fishpools: test: math: %s: shown %d, spend %d: %d %d %d %d, %d not paid\n", c.name, view.points, c.spend, r[0].points,
                     r[1].points, r[2].points, r[3].points, left);
    }
    // The party's log: three players' catches, the 64 biggest of them, biggest first.
    FishRecord r[kMaxPlayers];

    for (int k = 0; k < 3; k++) {
        for (int i = 0; i < 30; i++) {
            LogInsert(r[k].log, SV_FISH_DATA{k * 10 + i % 10, (float) (1 + i * 3 + k), 0.0f, 0.0f});
        }
    }
    const FishRecord view = ViewOf(r, 0b0111, false, 0);
    int              n = 0, ordered = 1;

    for (int i = 0; i < 64; i++) {
        n += LogEntry(view.log[i]) ? 1 : 0;
        ordered &= i == 0 || view.log[i - 1].rank >= view.log[i].rank ? 1 : 0;
    }
    std::fprintf(stderr, "coop-fishpools: test: math: the party's log of three: %d entries, biggest %.0f, smallest %.0f, %s\n", n, (double) view.log[0].rank,
                 (double) view.log[63].rank, ordered ? "biggest first" : "OUT OF ORDER");
}
// Test hooks, counted in link ticks from the seed's (DC_COOP_TEST_FISH_POOLS):
//   DC_COOP_TEST_FISH_SHARED_FLIP=N1/N2/...  player 1's copy turns game.coop_fishing_shared over at each, as his settings would
//                                            (a shared key: kCmdSetting runs it on every copy from one tick)
//   DC_COOP_TEST_FISH_GAIN=N:P:POINTS        every copy, at N: player P gains POINTS as a catch does (their activity's view,
//                                            SaveData->AddFishingPoint, as ebattle's catch inside their fishing step)
//   DC_COOP_TEST_FISH_LOGCATCH=N:P:FISH:SIZE    coop-fishing3, every copy, at N: player P's catch of fish FISH, SIZE long, into the log
//                                            as the game's catch puts it (their activity's view, SaveData->SetFishingRank)
//   DC_COOP_TEST_FISH_SEATS=N:A:B            coop-fishing3, every copy, at N: profiles A and B take the seats (ProfileBagsGive: the
//                                            lobby's and a load's path), the profile a seat held before kept
void FishPoolsTestHooks() {
    COOP_TEST_SWITCH(const char *, flips, TestEnv("DC_COOP_TEST_FISH_SHARED_FLIP"));
    COOP_TEST_SWITCH(const char *, gain, TestEnv("DC_COOP_TEST_FISH_GAIN"));
    COOP_TEST_SWITCH(const char *, catches, TestEnv("DC_COOP_TEST_FISH_LOGCATCH"));
    COOP_TEST_SWITCH(const char *, seats, TestEnv("DC_COOP_TEST_FISH_SEATS"));

    // (coop-fishjoin: DC_COOP_TEST_FISH_IN_CATCHUP=K:P:POINTS, every copy: as DC_COOP_TEST_FISH_GAIN, K ticks after a catch-up's state set was
    // taken, a tick both copies step while the sender still counts as apart; POINTS < 0 a spend)
    COOP_TEST_SWITCH(const char *, in_catchup, TestEnv("DC_COOP_TEST_FISH_IN_CATCHUP"));
    if (int k = -1, p = 0, n = 0; in_catchup != nullptr && std::sscanf(in_catchup, "%d:%d:%d", &k, &p, &n) == 3 && NetplayCatchupStateTick() >= 0 &&
                                  NetplayLinkTick() == NetplayCatchupStateTick() + k && p >= 1 && p <= kMaxPlayers && SaveData != nullptr) {
        FishRecordSwap(p - 1);
        SaveData->AddFishingPoint(n);
        FishRecordSwap(p - 1);
        std::fprintf(stderr, "coop-fishpools: test: player %d's %d points in a catch-up, %d ticks after its take, at link tick %lld\n", p, n, k, (long long) NetplayLinkTick());
    }
    // (coop-fishjoin2: DC_COOP_TEST_FISH_RECORDED=T:P:POINTS, every copy: the same on tick T of a catch-up's recording and of its replay)
    COOP_TEST_SWITCH(const char *, recorded, TestEnv("DC_COOP_TEST_FISH_RECORDED"));
    if (int t = -1, p = 0, n = 0; recorded != nullptr && std::sscanf(recorded, "%d:%d:%d", &t, &p, &n) == 3 && NetplayCatchupTicks() && NetplayLinkTick() == t &&
                                  p >= 1 && p <= kMaxPlayers && SaveData != nullptr) {
        FishRecordSwap(p - 1);
        SaveData->AddFishingPoint(n);
        FishRecordSwap(p - 1);
        std::fprintf(stderr, "coop-fishpools: test: player %d's %d points on tick %d of a recording or its replay\n", p, n, t);
    }
    if (g_test_seed_tick < 0) {
        return;
    }
    const std::int64_t since = ++g_test_seed_tick; // (this copy's own steps since the seed: the link tick stops apart)

    for (const char *f = flips; f != nullptr && *f != 0 && !coop::LinkPlayer().joiner();
         f = std::strchr(f, '/') != nullptr ? std::strchr(f, '/') + 1 : f + std::strlen(f)) {
        if (std::atoi(f) == since) {
            dc::platform::Config config = dc::platform::ConfigGet();

            config.coop_fishing_shared = !config.coop_fishing_shared;
            dc::platform::ConfigChange(config);
            std::fprintf(stderr, "coop-fishpools: test: player 1 turns shared fishing points %s at link tick %lld\n", config.coop_fishing_shared ? "on" : "off",
                         (long long) NetplayLinkTick());
        }
    }
    int at = -1, who = 0, points = 0;

    for (const char *g = gain; g != nullptr && *g != 0; g = std::strchr(g, '/') != nullptr ? std::strchr(g, '/') + 1 : g + std::strlen(g)) { // (several: N:P:POINTS/...; POINTS < 0 a buy's spend)
    if (std::sscanf(g, "%d:%d:%d", &at, &who, &points) == 3 && at == since && (who = TestSeatOf(who)) >= 1 && who <= kMaxPlayers && SaveData != nullptr) {
        FishRecordSwap(who - 1);
        SaveData->AddFishingPoint(points);
        FishRecordSwap(who - 1);
        std::fprintf(stderr, "coop-fishpools: test: player %d's catch of %d points at link tick %lld\n", who, points, (long long) NetplayLinkTick());
    }
    }
    const auto items = [](const char *list, auto &&each) {
        for (const char *at = list; at != nullptr && *at != 0; at = std::strchr(at, '/') != nullptr ? std::strchr(at, '/') + 1 : at + std::strlen(at)) {
            each(at);
        }
    };
    items(catches, [&](const char *at) {
        int n = -1, player = 0, fish = 0, size = 0;

        if (std::sscanf(at, "%d:%d:%d:%d", &n, &player, &fish, &size) == 4 && n == since && (player = TestSeatOf(player)) >= 1 && player <= kMaxPlayers && SaveData != nullptr) {
            FishRecordSwap(player - 1);
            SaveData->SetFishingRank(fish, (float) size);
            FishRecordSwap(player - 1);
            std::fprintf(stderr, "coop-fishpools: test: player %d's catch of fish %d, %d long, at link tick %lld\n", player, fish, size, (long long) NetplayLinkTick());
        }
    });
    items(seats, [&](const char *at) {
        int  n = -1;
        char a[16] = {}, b[16] = {};

        if (std::sscanf(at, "%d:%15[^:]:%15[^/]", &n, a, b) == 3 && n == since && SaveData != nullptr) {
            ProfileBagsGive(*(CUserStatus *) SaveData->GetDngStatus(), {a, b});
            std::fprintf(stderr, "coop-fishpools: test: profiles %s and %s take the seats at link tick %lld\n", a, b, (long long) NetplayLinkTick());
        }
    });
}

// coop-fishpools2: a buy at the fishing exchange while linked (shared or each player's): the menu claims it, and every copy grants
// or refuses it on the claim's tick, in the lockstep's order, from the points as they stand then (FishBuyApply): a second buy
// made from the same shown points sees the first's spend. The claim goes out from the town's step, after the menu's step has
// put the live state back (a command a catch-up's sender applies at once must not land inside the menu's own view).
struct FishBuy {
    int  item = -1;
    int  price = 0;
    bool due = false;     // made by this copy's menu, not sent yet
    bool waiting = false; // sent, not landed
    int  landed = 0;      // 1 granted, -1 refused: for this copy's menu to read once
    int  landed_item = -1;
};
FishBuy g_buy; // (this copy's own menu's: never in the state set)
COOP_LOCAL(g_buy, "(this copy's own menu's: never in the state set)");

void FishBuyQueue() {
    // (test hook DC_COOP_TEST_FISH_BUY_HOLD=N: the claim held N steps on its way, as a slow link would, so two are out at once)
    COOP_TEST_SWITCH(int, hold, TestEnvInt("DC_COOP_TEST_FISH_BUY_HOLD", 0));
    COOP_LOCAL_FN(test) static int held = 0;

    if (!g_buy.due || (hold > 0 && ++held <= hold)) {
        return;
    }
    held = 0;
    g_buy.due = false;
    g_buy.waiting = true;
    NetCommand command;

    command.kind = kCmdFishBuy;
    command.b = (std::uint16_t) g_buy.item;
    command.c = (std::uint32_t) g_buy.price;
    NetplayQueueCommand(command);
}

// Test hook (DC_COOP_TEST_FISH_TRACE_POOLS=1): each player's own points on each change, this copy's (apart or together).
// coop-fishing3 test hook (DC_COOP_TEST_FISH_BAIT=ITEM): each change of how many ITEM (a bait) each player's own bag holds, from
// the town's step (outside every player's event: the game's pack is player 1's, the other bag player 2's).
void FishBaitTrace() {
    COOP_TEST_SWITCH(int, item, TestEnvInt("DC_COOP_TEST_FISH_BAIT", -1));
    COOP_LOCAL_FN(log) static int said[2] = {-1, -1};

    if (item < 0 || SaveData == nullptr) {
        return;
    }
    int now[2] = {};
    const ITEM_PACK *packs[2] = {&PartyStatus()->item_pack, &PartnerPack(TestJoinerPlayer())}; // (the trace's two: player 1's and the joiner's)

    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < packs[k]->num && i < 103; i++) {
            now[k] += packs[k]->item[i] == item ? 1 : 0;
        }
    }
    if (now[0] != said[0] || now[1] != said[1]) {
        said[0] = now[0];
        said[1] = now[1];
        std::fprintf(stderr, "coop-fishpools: test: bait %d in the bags: P1 %d, P%d %d at link tick %lld\n", item, now[0], TestJoinerPlayer(), now[1], (long long) NetplayLinkTick());
    }
}

void FishPoolsTrace() {
    COOP_TEST_SWITCH(bool, on, TestEnvOn("DC_COOP_TEST_FISH_TRACE_POOLS"));
    COOP_LOCAL_FN(log) static std::int32_t said[kMaxPlayers] = {-1, -1, -1, -1, -1, -1};

    if (!on) {
        return;
    }
    bool changed = false;

    for (int k = 0; k < kMaxPlayers; k++) {
        changed = changed || said[k] != g_fish_records[k].points;
        said[k] = g_fish_records[k].points;
    }
    if (changed) {
        std::fprintf(stderr, "coop-fishpools: test: pools P1 %d, P2 %d at link tick %lld (%s)\n", (int) said[0], (int) said[1], (long long) NetplayLinkTick(),
                     CoopWorldsPairApart() ? "apart" : "together");
    }
}

// Test hook (DC_COOP_TEST_FISH_POOLS=P1/P2/...): each player's own points, set once the state is loaded (every copy alike).
void FishPoolsSeed() {
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_FISH_POOLS"));
    COOP_LOCAL_FN(test) static int done = -1;

    if (spec == nullptr || done == TestJobGeneration() || (TestEnv("DC_STATE_LOAD_AT") != nullptr && !NetplayStateFileLoaded())) {
        return;
    }
    done = TestJobGeneration();
    g_test_seed_tick = 0;
    const char *at = spec;

    for (int k = 0; k < kMaxPlayers && *at != 0; k++) {
        g_fish_records[k].points = std::atoi(at);
        at = std::strchr(at, '/') != nullptr ? std::strchr(at, '/') + 1 : at + std::strlen(at);
    }
    FishPut(g_fish_pools.owner);
    std::fprintf(stderr, "coop-fishpools: test: each player's own points set at link tick %lld: %s\n", (long long) NetplayLinkTick(),
                 PoolsSaid(g_fish_records, 0b111111).c_str());
}
} // namespace

bool FishPoolsOn() {
    return PoolsOn();
}

// coop-fishing3: the fishing log board's columns, Jep's layout (11-18, after the mockups): RANK | NAME | FISH | SIZE of FISH. The NAME
// column is each catch's player by profile name, between the rank and the fish (the fish names move right to make room); its
// header is the board's own NAME button, the fish column's the board's own art too (FishLogBoardHeaders, shop.cpp). Only the
// game's own UI: its board, its header art, its menu font; nothing of ours over other game UI. The fish names are the game's own
// messages (the ones retail's window draws), drawn in the menu font as the names are, each fitted to its column (shrunk only
// when wider). A name is cut at kFishNameShown letters, then fitted. Test lines (DC_COOP_TEST_FISHLOG=1): each change of what the
// rows show, and the rectangles drawn, the board's, in the game's 640 x 448 screen.
bool FishLogColumnsOn() {
    return PoolsOn() && g_fish_pools.on != 0 && !Mutated("fishlog_names_off");
}

void FishLogNamesDraw(int board_x, int board_y, int alpha, int top, int cursor) {
    using namespace fishlog;
    constexpr int             kFishNameShown = 10; // (the one cut length)
    COOP_LOCAL_FN(own) static dc::text::GameText names[5], fish[5];
    COOP_LOCAL_FN(log) static std::string        said;
    static const bool         test = TestEnvOn("DC_COOP_TEST_FISHLOG");
    std::string               now, rects;

    if (!FishLogColumnsOn()) {
        return;
    }
    for (int i = 0; i < 5; i++) {
        const int    row_y = board_y + kRowTop + i * kRowStep;
        std::string  name = FishLogWho(top + i);
        const short *message = AtoraNameMes.mes_no[i] > 0 && AtoraNameMes.buff_system != nullptr ? AtoraNameMes.GetTextLineDataTop_system(AtoraNameMes.mes_no[i]) : nullptr;
        std::string  fish_name = message != nullptr ? dc::text::GameTextDecode(message) : std::string();
        const SV_FISH_DATA *record = SaveData != nullptr ? SaveData->GetFishingRank(top + i) : nullptr;

        while (!fish_name.empty() && (fish_name.back() == '\n' || fish_name.back() == ' ')) {
            fish_name.pop_back();
        }
        if (record == nullptr) {
            name.clear(), fish_name.clear();
        }
        if ((int) name.size() > kFishNameShown) {
            name.resize(kFishNameShown);
        }
        now += (i > 0 ? " | " : "") + name;
        if (!name.empty()) {
            names[i].KeepGameRandom(true); // (each copy's own menu: never the game's random numbers)
            names[i].Set(name);
            names[i].FitWidth(kNameW);
            names[i].Draw(board_x + kNameX, row_y, alpha);
            rects += " name " + std::to_string(board_x + kNameX) + ".." + std::to_string(board_x + kNameX + names[i].Width());
        }
        if (!fish_name.empty()) {
            // (up to the row's size number, right-aligned before the cm at kSizeX: its digits' width)
            const int digits = record->rank >= 100.0f ? 3 : record->rank >= 10.0f ? 2 : 1;
            const int room = kSizeX - digits * kDigitW - kGap - kFishX;

            fish[i].KeepGameRandom(true);
            fish[i].Set(fish_name);
            fish[i].FitWidth(room);
            fish[i].Draw(board_x + kFishX, row_y, alpha);
            rects += " fish " + std::to_string(board_x + kFishX) + ".." + std::to_string(board_x + kFishX + fish[i].Width()) + "<" +
                     std::to_string(board_x + kSizeX - digits * kDigitW);
        }
    }
    if (test && now != said) {
        said = now;
        std::fprintf(stderr, "coop-fishlog: test: rows %d..%d: %s (p%d's copy) at link tick %lld\n", top + 1, top + 5, now.c_str(), coop::LinkPlayer().n(),
                     (long long) NetplayLinkTick());
        std::fprintf(stderr, "coop-fishlog: test: board (%d %d)-(%d %d), cursor row %d, headers RANK %d..%d NAME %d..%d FISH %d..%d SIZE %d..%d (y %d..%d), cm %d..%d, "
                     "rows:%s (p%d's copy) at link tick %lld\n",
                     board_x, board_y, board_x + kBoardW, board_y + kBoardH, cursor + 1, board_x + kHeadRankX, board_x + kHeadRankX + kHeadW,
                     board_x + kHeadNameX, board_x + kHeadNameX + kHeadW, board_x + kHeadFishX, board_x + kHeadFishX + kFishCapW + kFishWordW, board_x + kHeadSizeX,
                     board_x + kHeadSizeX + kSizeHeadW, board_y - 0xE, board_y - 0xE + 0x1B, board_x + kSizeX, board_x + kSizeX + 2 * kDigitW, rects.c_str(),
                     coop::LinkPlayer().n(), (long long) NetplayLinkTick());
    }
}

// coop-fishing3: whose the shown log's entry `rank` is, by profile name ("" when the records are not the players': retail's log;
// "P<n>" for a seat with no profile, a save from before them).
std::string FishLogWho(int rank) {
    const FishPools &p = g_fish_pools;

    if (!PoolsOn() || p.on == 0 || rank < 0 || rank >= 64 || Mutated("fishlog_names_off")) {
        return std::string();
    }
    const int who = p.view_who[rank];

    if (who >= 0 && who < kMaxPlayers) {
        return p.seat_names[who][0] != 0 ? std::string(p.seat_names[who], strnlen(p.seat_names[who], kFishNameBytes)) : "P" + std::to_string(who + 1);
    }
    if (who >= kMaxPlayers && who < kMaxPlayers + kFishKeptNames) {
        return std::string(p.kept_names[who - kMaxPlayers], strnlen(p.kept_names[who - kMaxPlayers], kFishNameBytes));
    }
    return std::string();
}

void FishPoolsReset() {
    for (FishRecord &r : g_fish_records) {
        r = FishRecord{};
    }
    g_fish_kept.clear();
    g_fish_pools = FishPools{};
}

bool FishingPerPlayer() {

    return OwnBags() && !dc::platform::ConfigGet().coop_fishing_shared; // (twin)
}

// Turn the records on: the save's record becomes player 1's own (a game begun without the profile records: until now the
// save's was the whole of it).
void FishPoolsBegin(const char *why) {
    FishPools &p = g_fish_pools;

    if (p.on != 0 || !PoolsOn()) {
        return;
    }
    p.on = 1;
    g_fish_records[0] = SaveRecord();
    p.per_player = FishingPerPlayer() ? 1 : 0;
    p.present = FishPresent();
    p.owner = 0;
    p.view = ViewOf(g_fish_records, p.present, p.per_player != 0, 0, p.view_who, &p);
    SavePut(p.view);
    std::fprintf(stderr, "coop-fishpools: the records are each player's (%s): %s\n", why, PoolsSaid(g_fish_records, 0b111111).c_str());
}

void FishRecordSwap(int index) {
    if (index < 0 || index >= kMaxPlayers || !PoolsOn()) {
        return;
    }
    FishPoolsBegin("a player's activity");
    FishPools &p = g_fish_pools;

    if (ApartHere()) {
        return; // (coop-fishpools2: apart every change on this copy is its own player's: FishPoolsStep)
    }
    FishTake(); // (what the game did under the view so far is its player's)
    if (p.inside[index] == 0) {
        p.inside[index] = 1;
        p.outer[index] = p.owner;
        FishPut(index);
    } else {
        p.inside[index] = 0;
        FishPut(p.outer[index]);
    }
}

// Every tick (the town's and a room's step, every copy alike): what changed in the save outside any activity is player 1's (the
// test seeds', say); then the view as the setting and the players in the game are now.
void FishPoolsStep() {
    if (!PoolsOn()) {
        return;
    }
    FishPoolsBegin("the first step with own bags");
    FishTake();
    FishPoolsSeed();
    FishPoolsMathSelfTest();
    FishPoolsTestHooks();
    FishTake(); // (a hook's change apart, where no activity's swap takes it)
    FishBuyQueue();
    bool inside = false;

    for (const std::int32_t in : g_fish_pools.inside) {
        inside = inside || in != 0;
    }
    FishPut(inside ? g_fish_pools.owner : DefaultOwner());
    FishPoolsTrace();
    FishBaitTrace();
}

bool FishBuyByCommand() {
    return PoolsOn() && NetplayPartnerLinked() && !CoopWorldsPairApart() && !Mutated("fishbuy_local");
}

void FishBuyClaim(int item, int price) {
    g_buy.item = item;
    g_buy.price = price;
    g_buy.due = true;
    g_buy.landed = 0;
    std::fprintf(stderr, "coop-fishpools: player %d claims item %d for %d fishing points at link tick %lld\n", coop::LinkPlayer().n(), item, price,
                 (long long) NetplayLinkTick());
}

bool FishBuyWaiting() {
    return g_buy.due || g_buy.waiting;
}

int FishBuyLanded(int *item) {
    const int landed = g_buy.landed;

    if (landed < 0) {
        std::fprintf(stderr, "coop-fishpools: the exchange refuses: not enough points (the claim landed after another's) at link tick %lld\n", (long long) NetplayLinkTick());
    }

    g_buy.landed = 0;
    *item = g_buy.landed_item;
    return landed;
}

// The exchange's shown points, each of its steps while buys go by claims: the points as they stand (the claims spend them on every
// copy), and what it showed at its open moves with them, so its close writes nothing more.
void FishExchangeLive(int *point) {
    if (FishBuyByCommand() && SaveData != nullptr) {
        *point = std::clamp((int) *SaveData->CoopFishingPointWord(), 0, 9999);
        g_exchange_open_point = *point;
    }
}

namespace {
// Every copy, on the claim's tick: the buyer's view (their own, or the party's total) pays it, or it is refused.
void FishBuyApply(int player, const NetCommand &command, std::int64_t tick) {
    if (!PoolsOn() || SaveData == nullptr || player < 1 || player > kMaxPlayers) {
        return;
    }
    const int price = (int) command.c;

    FishRecordSwap(player - 1);
    const int  shown = *SaveData->CoopFishingPointWord();
    const bool granted = shown >= price;

    if (granted) {
        SaveData->AddFishingPoint(-price);
    }
    FishRecordSwap(player - 1);
    std::fprintf(stderr, "coop-fishpools: player %d's buy of item %d for %d fishing points %s at link tick %lld (%d shown to them)\n", player,
                 (int) command.b, price, granted ? "granted" : "REFUSED: not enough points", (long long) tick, shown);
    if (coop::PlayerFromWire(player) == coop::OwnPlayer() && g_buy.waiting) {
        g_buy.waiting = false;
        g_buy.landed = granted ? 1 : -1;
        g_buy.landed_item = (int) command.b;
    }
}
} // namespace

void FishBuyCommandHandler() {
    NetplaySetCommandHandler(kCmdFishBuy, FishBuyApply);
}

// coop-fishpools2: the apart sync's fishing slots (coop_worlds.cpp): which 0, kFishGain: index w * kMaxPlayers + k, pool k's
// changes made on player w's copy (points, Mardan's count; 8 bytes); which 1, kFishLog: index k * 64 + i, player k's own log's
// entry i (16 bytes; only k's copy changes it apart). Off without the records (no own bags) or with the twin.
int FishSlotRead(int which, int index, std::uint8_t *out) {
    if (!PoolsOn() || Mutated("fishpools_apart_off")) {
        return 0;
    }
    if (which == 0 && index >= 0 && index < kMaxPlayers * kMaxPlayers) {
        std::memcpy(out, g_fish_pools.apart[index / kMaxPlayers][index % kMaxPlayers], 8);
        return 8;
    }
    if (which == 1 && index >= 0 && index < kMaxPlayers * 64) {
        std::memcpy(out, &g_fish_records[index / 64].log[index % 64], sizeof(SV_FISH_DATA));
        return (int) sizeof(SV_FISH_DATA);
    }
    return 0;
}

void FishSlotWrite(int which, int index, const std::uint8_t *in) {
    if (!PoolsOn() || Mutated("fishpools_apart_off")) {
        return;
    }
    FishTake(); // (this copy's own changes first, to its own player)
    if (which == 0 && index >= 0 && index < kMaxPlayers * kMaxPlayers) {
        const int     w = index / kMaxPlayers, k = index % kMaxPlayers;
        std::int32_t  now[2];
        std::int32_t *had = g_fish_pools.apart[w][k];

        std::memcpy(now, in, 8);
        g_fish_records[k].points = std::clamp(g_fish_records[k].points + now[0] - had[0], 0, 9999);
        g_fish_records[k].mardan = std::max(0, g_fish_records[k].mardan + now[1] - had[1]);
        std::fprintf(stderr, "coop-fishpools: apart: player %d's copy changed player %d's points by %d more: now %d at link tick %lld\n", w + 1, k + 1,
                     (int) (now[0] - had[0]), (int) g_fish_records[k].points, (long long) NetplayLinkTick());
        had[0] = now[0];
        had[1] = now[1];
    } else if (which == 1 && index >= 0 && index < kMaxPlayers * 64) {
        std::memcpy(&g_fish_records[index / 64].log[index % 64], in, sizeof(SV_FISH_DATA));
    }
    FishPut(DefaultOwner());
}

int FishPointsOf(int index) {
    if (index < 0 || index >= kMaxPlayers || !PoolsOn()) {
        return SaveData != nullptr ? *SaveData->CoopFishingPointWord() : 0;
    }
    return g_fish_records[index].points;
}

int FishPointsShown() {
    return SaveData != nullptr ? *SaveData->CoopFishingPointWord() : 0;
}

std::uint32_t FishPoolsHash() {
    std::uint32_t h = 2166136261u;
    const auto    add = [&](const void *at, std::size_t bytes) {
        for (std::size_t i = 0; i < bytes; i++) {
            h = (h ^ static_cast<const unsigned char *>(at)[i]) * 16777619u;
        }
    };

    add(g_fish_records, sizeof g_fish_records);
    add(&g_fish_pools, sizeof g_fish_pools);
    return h;
}

// A resync carries the save and the carried parts, not the state set: the records and the view go with it (the host's taken).
void FishPoolsTake(std::vector<unsigned char> &out) {
    const auto *records = reinterpret_cast<const unsigned char *>(g_fish_records);
    const auto *pools = reinterpret_cast<const unsigned char *>(&g_fish_pools);

    out.insert(out.end(), records, records + sizeof g_fish_records);
    out.insert(out.end(), pools, pools + sizeof g_fish_pools);
}

void FishPoolsPut(const unsigned char *data, std::size_t size) {
    if (size != sizeof g_fish_records + sizeof g_fish_pools) {
        return;
    }
    std::memcpy(g_fish_records, data, sizeof g_fish_records);
    std::memcpy(&g_fish_pools, data + sizeof g_fish_records, sizeof g_fish_pools);
    std::fprintf(stderr, "coop-fishpools: the host's records carried: %s\n", PoolsSaid(g_fish_records, g_fish_pools.present).c_str());
}

void FishExchangeOpens(int point) {
    g_exchange_open_point = point;
    std::fprintf(stderr, "coop-fishpools: the fishing exchange opens showing %d points at link tick %lld\n", point, (long long) NetplayLinkTick());
}

int FishExchangeOpenPoint() {
    return Mutated("fish_exchange_absolute") ? (SaveData != nullptr ? *SaveData->CoopFishingPointWord() : 0) : g_exchange_open_point;
}

// Test hook, kept from coop-eventslots: DC_COOP_TEST_FISHING_POINTS_P2=N, the joiner's own points (player 2's; --seat N's player N).
void FishTestSeed() {
    if (static const int points = TestEnvInt("DC_COOP_TEST_FISHING_POINTS_P2", -1); points >= 0) {
        g_fish_records[TestJoinerPlayer() - 1] = FishRecord{};
        g_fish_records[TestJoinerPlayer() - 1].points = points;
        std::fprintf(stderr, "coop: test: player %d's own points %d\n", TestJoinerPlayer(), points);
    }
}

// The setting at a load, against the one the slot's file was written under: nothing moves (each record is its player's either
// way); kept for the file's word and the lobby's call.
void FishModeSwitch(bool to_per_player) {
    g_fish_saved_per_player = to_per_player;
}

// The profiles' records at a seat change (ProfileBagsGive's names): each player takes their profile's record, the one they held is
// kept under its owner, whichever way the setting is.
// candreds2: owners and names by player index (count of them), as the bags' (player 1's too: the records are each player's).
void FishProfilesGive(const std::string owners[], const std::string names[], int count) {
    if (!PoolsOn()) {
        return;
    }
    FishPoolsBegin("the lobby's start");
    FishTake();
    count = std::min(count, kMaxPlayers);
    FishRecord held[kMaxPlayers];

    for (int p = 0; p < count; p++) {
        held[p] = g_fish_records[p];
    }
    // coop-panebags: a record nobody has named is its seat's new player's, as the seat's bag is: at the first lobby's start of a save, player 1's fishing
    // points and log were put out of the game by an empty record. DC_COOP_MUTATE=nameless_fish_dropped (twin): as before.
    for (int p = 0; p < count; p++) {
        const std::string &owner = !owners[p].empty() || Mutated("nameless_fish_dropped") ? owners[p] : names[p];

        if (!owner.empty() && owners[p] != names[p]) {
            KeepOf(g_fish_kept, owner, held[p]);
        }
    }
    for (int p = 0; p < count; p++) {
        if (owners[p] == names[p] || names[p].empty()) {
            continue;
        }
        auto             found = g_fish_kept.find(names[p]);
        const FishRecord r = found != g_fish_kept.end() ? found->second : FishRecord{};

        if (found != g_fish_kept.end()) {
            g_fish_kept.erase(found);
        }
        g_fish_records[p] = r;
        std::fprintf(stderr, "coop-inv: profile fishing: P%d is %s, %d points\n", p + 1, names[p].c_str(), r.points);
    }
    for (int p = 0; p < count && !Mutated("fishlog_names_off"); p++) { // coop-fishing3: the seats' names and the kept board
        NameInto(g_fish_pools.seat_names[p], names[p].empty() ? owners[p] : names[p]);
    }
    if (!Mutated("fishlog_names_off")) {
        KeptBoardBuild();
    }
    FishPut(g_fish_pools.owner);
}

// A join (ProfileBagsJoinBag on the host): the record the joiner's profile takes, after their bag: their seat's as it is when it
// is that profile's already (a rejoin), else the profile's kept one, else none.
void FishJoinRecord(int p, const std::string &name, std::vector<unsigned char> &out) {
    if (!PoolsOn() || p < 0 || p >= kMaxPlayers) {
        return;
    }
    FishRecord r;

    if (!g_bag_owner[p].empty() && g_bag_owner[p] == name) {
        r = g_fish_records[p];
    } else if (auto found = g_fish_kept.find(name); found != g_fish_kept.end()) {
        r = found->second;
    }
    const auto *bytes = reinterpret_cast<const unsigned char *>(&r);

    out.insert(out.end(), bytes, bytes + sizeof r);
}

// Every copy, on one tick (ProfileBagsJoinTake): the joiner's seat takes the record that came with their bag; the host files the
// one the seat held under its owner when the profile is another (never dropped). In the party's total from the lockstep's join
// tick, as the player is (FishPresent); a player who leaves takes theirs with them (out of the total, kept in their seat and,
// at the next save, under their profile).
void FishJoinTake(int p, const std::string &name, const unsigned char *bytes, std::size_t size, bool host) {
    if (!PoolsOn() || p < 0 || p >= kMaxPlayers || size != sizeof(FishRecord)) {
        return;
    }
    FishPoolsBegin("a join");
    FishTake();
    FishRecord r;

    std::memcpy(&r, bytes, sizeof r);
    const std::string &was = g_bag_owner[p];

    if (host && was != name) {
        if (!was.empty()) {
            KeepOf(g_fish_kept, was, g_fish_records[p]);
        }
        g_fish_kept.erase(name); // (it is the seat's now)
    }
    if (!Mutated("fishlog_names_off")) {
        KeptBoardSeat(p, name); // coop-fishing3 (every copy: the names and the board are in the state set)
    }
    g_fish_records[p] = r;
    FishPut(g_fish_pools.owner);
    std::fprintf(stderr, "coop-fishpools: the joiner (P%d) is %s with %d fishing points of their own at link tick %lld\n", p + 1, name.c_str(), r.points,
                 (long long) NetplayLinkTick());
    if (static const bool test = TestEnvOn("DC_COOP_TEST_FISHLOG"); test) { // coop-fishing3: whose the shown log's first catches are now
        std::string who;

        for (int i = 0; i < 5; i++) {
            who += (i > 0 ? " | " : "") + FishLogWho(i);
        }
        std::fprintf(stderr, "coop-fishlog: test: after the join (P%d %s) the log's first catchers: %s (p%d's copy) at link tick %lld\n", p + 1, name.c_str(),
                     who.c_str(), coop::LinkPlayer().n(), (long long) NetplayLinkTick());
    }
}

// (owners: kMaxPlayers of them, by player index; every seat's record, player 1's too, and the kept ones; "pools": the file
// knows the records are each player's always; "shown": the save's points as written, so a later load can tell a change made
// with the game alone)
nlohmann::json FishProfilesJson(const std::string owners[]) {
    nlohmann::json                    records = nlohmann::json::object();
    std::map<std::string, FishRecord> all = g_fish_kept;

    for (int p = 0; p < kMaxPlayers && PoolsOn(); p++) { // (a name in two seats, or in one and among the kept: both are in the file)
        if (!owners[p].empty()) {
            KeepOf(all, owners[p], g_fish_records[p]);
        }
    }
    for (const auto &[name, r] : all) {
        records[name] = RecordJson(r);
    }
    nlohmann::json out = {{"per_player", FishingPerPlayer()}, {"records", records}};

    if (PoolsOn()) {
        out["pools"] = true;
        out["shown"] = FishPointsShown();
        if (owners[0].empty()) {
            out["p1"] = RecordJson(g_fish_records[0]); // (a nameless player 1's own: kept by seat)
        }
    }
    return out;
}

// Reading a slot's file. A file from before coop-fishpools ("pools" missing) kept the save's record as the party's pool (the
// setting on) or as player 1's own (off): either way it becomes player 1's own (the host's profile), so the shown total is
// what it was, nothing is guessed, and every other record stays its own. Each player's records ("pools"): as written; points
// the save gained or lost with the game alone (no co-op since) are player 1's.
void FishProfilesRead(const nlohmann::json &root, const std::string owners[]) {
    g_fish_kept.clear();
    const nlohmann::json fishing = root.value("fishing", nlohmann::json::object());
    // (DC_COOP_MUTATE=fish_old_save_unread, twin: an old file read as a new one, the save's points player 1's own never)
    const bool           pools = fishing.value("pools", false) || Mutated("fish_old_save_unread");

    g_fish_saved_per_player = fishing.value("per_player", false);
    for (FishRecord &r : g_fish_records) {
        r = FishRecord{};
    }
    for (const auto &[name, r] : fishing.value("records", nlohmann::json::object()).items()) {
        int seat = -1;

        for (int p = 0; p < kMaxPlayers && seat < 0 && (pools || g_fish_saved_per_player); p++) {
            seat = !owners[p].empty() && name == owners[p] && (pools || p > 0) ? p : -1;
        }
        if (seat >= 0) {
            g_fish_records[seat] = JsonRecord(r);
        } else {
            g_fish_kept[name] = JsonRecord(r);
        }
    }
    g_fish_pools = FishPools{};
    if (!PoolsOn()) {
        return;
    }
    for (int p = 0; p < kMaxPlayers && !Mutated("fishlog_names_off"); p++) { // coop-fishing3: the seats' names and the kept board
        NameInto(g_fish_pools.seat_names[p], owners[p]);
    }
    if (!Mutated("fishlog_names_off")) {
        KeptBoardBuild();
    }
    std::string kept;

    for (const auto &[name, r] : g_fish_kept) {
        kept += " " + name + " " + std::to_string(r.points);
    }
    std::fprintf(stderr, "coop-fishpools: the slot's file read (%s): kept profiles' records:%s\n", pools ? "each player's records" : "from before them",
                 kept.empty() ? " none" : kept.c_str());
    const FishRecord save = SaveRecord();

    if (!pools) {
        g_fish_records[0] = save; // (the file before coop-fishpools: the save's record is player 1's own)
        std::fprintf(stderr, "coop-fishpools: a slot from before each player's records: the save's %d points are player 1's own (%s)\n", save.points,
                     g_fish_saved_per_player ? "they were" : "the party's pool before");
    } else {
        if (owners[0].empty() && fishing.contains("p1")) {
            g_fish_records[0] = JsonRecord(fishing["p1"]);
        }
        const int shown = fishing.value("shown", save.points);

        if (save.points != shown) {
            g_fish_records[0].points = std::clamp(g_fish_records[0].points + save.points - shown, 0, 9999);
            std::fprintf(stderr, "coop-fishpools: the save's points moved %d with the game alone: player 1's own now %d\n", save.points - shown,
                         g_fish_records[0].points);
        }
    }
    g_fish_pools.on = 1;
    g_fish_pools.present = 0; // (said at the first view)
    FishPut(0);
}

// save6 test hook (DC_COOP_TEST_SAVE6=<a scratch folder>, x-eventslots -Case save6): the slot's co-op files for 6 players, on the
// files themselves (no host check), each copy in its own folder, every record put back after (both copies alike).
//   DC_COOP_TEST_SAVE6_OLD=<folder>: an older release's slot files (v0.1.1 wrote them): read, saved as this release saves (the
//   backups made once), read again, saved again (the backups untouched), and read by v0.1.1's own reader (its 1024 and 8 bytes);
//   then every player 2 to 6 given a bag, an owner and a pick, through the files and back, compared.
namespace {
