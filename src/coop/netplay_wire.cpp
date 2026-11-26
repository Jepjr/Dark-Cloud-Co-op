// netplay_wire.cpp: the tick packets: seats and copies, Send, the acks and slack, Receive and ReceivePass.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/netplay_internal.hpp"

namespace {
void SlackSay(Packet &packet); // coop-inputdelay2 (below, beside ReceiveTick)
} // namespace
namespace netplay_internal {
Seats g_seats;
} // namespace netplay_internal
namespace {

void SeatsRead() {
    static bool read = false;

    if (read) {
        return;
    }
    read = true;
    const std::string spec = TestEnv("DC_COOP_TEST_SEATS") != nullptr ? TestEnv("DC_COOP_TEST_SEATS") : "";

    for (std::size_t from = 0; from < spec.size();) {
        std::size_t       comma = spec.find(',', from);
        const std::string entry = spec.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
        from = comma == std::string::npos ? spec.size() : comma + 1;
        const std::size_t eq = entry.find('=');
        const int         seat = eq == std::string::npos ? 0 : std::atoi(entry.substr(0, eq).c_str());
        if (seat < 3 || seat > coop::kMaxPlayers) {
            continue;
        }
        const std::string value = entry.substr(eq + 1);
        if (!value.empty() && value[0] >= '1' && value[0] <= '2' && value.size() == 1) {
            g_seats.owner[seat] = value[0] - '0';
            g_seats.on = true;
            std::snprintf(g_seats.name[seat], sizeof g_seats.name[seat], "Player %d", seat);
        } else {
            const std::size_t colon = value.find(':');
            std::snprintf(g_seats.name[seat], sizeof g_seats.name[seat], "%s", value.substr(0, colon).c_str());
            g_seats.full[seat] = colon != std::string::npos && value.substr(colon + 1) == "full";
        }
        g_seats.listed[seat] = true;
    }
    g_seats.seed = (std::uint32_t) TestEnvInt("DC_COOP_TEST_SEAT_SEED", 1);
    if (g_seats.on) {
        std::string list;

        for (int s = 3; s <= coop::kMaxPlayers; s++) {
            if (g_seats.owner[s] != 0) {
                list += " " + std::to_string(s) + " by player " + std::to_string(g_seats.owner[s]) + "'s copy";
            }
        }
        std::fprintf(stderr, "seats: test seats:%s (seed %u)\n", list.c_str(), g_seats.seed);
    }
}
} // namespace
namespace netplay_internal {

bool SeatsOn() {
    SeatsRead();
    return g_seats.on;
}
} // namespace netplay_internal
namespace {

// Seat s's pad for frame f: a walk that turns every second, Cross now and then (the seat's own copy alone makes it).
InputPadState SeatPad(int seat, std::int64_t frame) {
    std::uint32_t h = g_seats.seed * 2654435761u ^ (std::uint32_t) seat * 40503u ^ (std::uint32_t) (frame / 60) * 2246822519u;

    h ^= h >> 15;
    h *= 2654435761u;
    h ^= h >> 13;
    InputPadState pad = Neutral();
    // (DC_COOP_TEST_SEAT_AT_MONSTER's seat stands still where the test put it)
    static const int still = TestEnvInt("DC_COOP_TEST_SEAT_AT_MONSTER", 0);
    // (DC_COOP_TEST_SEAT_STILL=<seat>: that seat stands still, Cross every second: a chest's or a door's press)
    static const int stands = TestEnvInt("DC_COOP_TEST_SEAT_STILL", 0);
    // (DC_COOP_TEST_SEAT_IDLE=<seat>: that seat's pad stays at rest, but for DC_COOP_TEST_SEAT_START's press)
    static const int idle = TestEnvInt("DC_COOP_TEST_SEAT_IDLE", 0);

    if (idle == seat) {
    } else if (stands == seat) {
        pad.buttons = frame % 60 >= 20 && frame % 60 < 24 ? kInputCross : 0;
    } else if (still == seat) {
        // (Circle locks on the nearest monster 1.5 s into every 5 s, past a fixture's load; Cross swings at it every second)
        pad.buttons = frame % 300 >= 90 && frame % 300 < 94 ? kInputCircle : frame % 60 >= 20 && frame % 60 < 24 ? kInputCross : 0;
    } else {
        static const unsigned char kWays[8][2] = {{128, 0}, {255, 0}, {255, 128}, {255, 255}, {128, 255}, {0, 255}, {0, 128}, {0, 0}};

        if ((h & 3) != 0) {
            pad.left_x = kWays[(h >> 2) & 7][0];
            pad.left_y = kWays[(h >> 2) & 7][1];
        }
        if (frame % 120 == 7 && (h & 16) != 0) {
            pad.buttons = kInputCross;
        }
    }
    // (DC_COOP_TEST_SEAT_START=<seat>:<frame>: that seat presses Start for 4 frames from frame, its own pause)
    // (DC_COOP_TEST_SEAT_START=<seat>:<frame>[:square]: or Square)
    static int           start_seat = 0, start_frame = -1;
    static std::uint16_t start_button = kInputStart;
    if (static bool read = false; !read) {
        read = true;
        if (const char *at = TestEnv("DC_COOP_TEST_SEAT_START"); at != nullptr) {
            std::sscanf(at, "%d:%d", &start_seat, &start_frame);
            start_button = std::strstr(at, ":square") != nullptr ? kInputSquare : std::strstr(at, ":cross") != nullptr ? kInputCross : kInputStart;
        }
    }
    // (Square again every second from there: a hurt motion swallows a press made inside it)
    if (seat == start_seat && frame >= start_frame &&
        (frame < start_frame + 4 || (start_button == kInputSquare && (frame - start_frame) % 60 < 4))) {
        pad.left_x = pad.left_y = 128;
        pad.buttons = start_button;
    }
    return pad;
}
} // namespace
namespace netplay_internal {

// The local fill: this copy's own seats' pads for frame at, beside its own player's.
void SeatsFill(std::int64_t at) {
    if (!SeatsOn()) {
        return;
    }
    for (int s = 3; s <= coop::kMaxPlayers; s++) {
        if (g_seats.owner[s] == g_link.player) {
            Slot &slot = g_seats.ring[s][at % kRing];

            slot.frame = at;
            slot.pad = SeatPad(s, at);
            // coop-six6reds (test_six6's cave opening, red since coop-hookpads): a test's ready answer is pressed on the pad of the player it
            // answers for by the copy that makes that pad; a test seat's is made here (SeatPad), and no copy pressed it: players 3-6 in a seats
            // test never answered, the story start's box waited on them, and the host's Cross took CANCEL. DC_NETPLAY_MUTATE=seat_answer_none
            // (twin): no press on a seat's pad, as before.
            if (!NetplayMutated("seat_answer_none")) {
                slot.pad.buttons |= CoopWorldsTestAnswerPress(s);
            }
            slot.command = NetCommand{};
        }
    }
}

// Whether every seat the other copy plays has its pad for tick.
bool SeatsHave(std::int64_t tick) {
    if (!SeatsOn()) {
        return true;
    }
    for (int s = 3; s <= coop::kMaxPlayers; s++) {
        if (g_seats.owner[s] != 0 && g_seats.owner[s] != g_link.player && g_seats.ring[s][tick % kRing].frame != tick) {
            return false;
        }
    }
    return true;
}

// The tick's agreed pads of the seats (every copy alike), and a line every 60 ticks for the test.
void SeatsTake(std::int64_t tick) {
    if (!SeatsOn()) {
        return;
    }
    std::string line;

    for (int s = 3; s <= coop::kMaxPlayers; s++) {
        if (g_seats.owner[s] == 0) {
            continue;
        }
        const Slot &slot = g_seats.ring[s][tick % kRing];
        // DC_NETPLAY_MUTATE=seats_unheard (the seats test's twin): the other copy's seats taken at rest, as no seat was carried.
        const bool  unheard = g_seats.owner[s] != g_link.player && NetplayMutated("seats_unheard");

        g_link.synced[s - 1] = slot.frame == tick && !unheard ? slot.pad : Neutral();
        char one[64];
        std::snprintf(one, sizeof one, " seat %d %04x %d %d", s, (unsigned) g_link.synced[s - 1].buttons, (int) g_link.synced[s - 1].left_x,
                      (int) g_link.synced[s - 1].left_y);
        line += one;
    }
    if (tick % 60 == 0) {
        std::fprintf(stderr, "seats: tick %lld:%s\n", (long long) tick, line.c_str());
    }
}

// The seats' pads as the checksum takes them (0 with no seats: two players' sums as before).
std::uint32_t SeatsHash() {
    std::uint32_t h = 0;

    // coop-six wave 3 (T5): a star's copies past player 2 have no body yet (waves 5-7), so their agreed pads go in here, the
    // only place a wrong relay would show (star tests only: two players' and seats' sums as before).
    // (coop-stayer36b step 3: every player but the pair partner, player 2 too when another is the partner)
    const int partner = NetplayPairPartner();

    for (int p = 2; StarCopiesAt(g_link.tick) && p <= coop::kMaxPlayers; p++) {
        if (p != partner && (CopiesAt(g_link.tick) & CopyBit(p)) != 0) {
            h = h * 31u + (std::uint32_t) (p + 100);
            h = h * 31u + g_link.synced[p - 1].buttons;
            h = h * 31u + g_link.synced[p - 1].left_x;
            h = h * 31u + g_link.synced[p - 1].left_y;
        }
    }
    for (int s = 3; SeatsOn() && s <= coop::kMaxPlayers; s++) {
        const InputPadState &pad = g_link.synced[s - 1];

        h = h * 31u + (std::uint32_t) s;
        h = h * 31u + pad.buttons;
        h = h * 31u + pad.left_x;
        h = h * 31u + pad.left_y;
        // coop-six wave 2c: and the seat's body, where it stands and what it plays (its walk is stepped on every copy alike)
        const coop::Partner &body = coop::g_bodies[s - 1];
        std::uint32_t        bits[3];

        std::memcpy(bits, body.pos, sizeof bits);
        h = h * 31u + bits[0];
        h = h * 31u + bits[1];
        h = h * 31u + bits[2];
        h = h * 31u + (std::uint32_t) body.loaded_chara;
        // coop-six wave 5: and its town walker's place, on a town walk
        if (float town[3]; CoopTownSeatPlace(s - 1, town)) {
            std::memcpy(bits, town, sizeof bits);
            h = h * 31u + bits[0];
            h = h * 31u + bits[1];
            h = h * 31u + bits[2];
        }
    }
    return h;
}

// coop-six wave 3 (T5, the star): the players whose copies play in the lockstep at tick (bit player - 1).
std::uint8_t CopiesAt(std::int64_t tick) {
    // coop-replayseats (rca-1125 A, step 2): a star joiner replaying the group's ticks: the group's set as the host recorded it, by the tick
    // it held from (its own set is its link's, {the host, itself}, till J: every other seat went unplayed, its replay parting at stage 2 from
    // its first tick, coop-replaysums). Only inside the catch-up and before J (from J the live set), never on the host (the host-less group's
    // host replays with its own set, H5). DC_NETPLAY_MUTATE=replay_copies_own (twin): its own set, as before.
    if (g_solo.replay && g_catch.active && g_catch.star_join && g_link.player != 1 && !g_replay_copies.empty() &&
        (g_catch.star_join_at < 0 || tick < g_catch.star_join_at) && !NetplayMutated("replay_copies_own")) {
        std::uint8_t copies = g_replay_copies.front().second; // (before its first change: the oldest it has)

        for (const auto &change : g_replay_copies) {
            if (change.first <= tick) {
                copies = change.second;
            }
        }
        return copies;
    }
    // coop-desync33 (test_sixsplit's 3+3, OUT OF SYNC at 240-300 one run in 5-6, the earlier of two joins a few ticks apart): the game's step
    // of its last replayed tick, J - 1, reads J (the tick SoloTick counted on to, as the lockstep's step of a tick reads the next), and J is
    // past the recorded sets above. It read the link's own set, {the host, itself}, unless the host's word of J's set still waited in
    // copies_next: when the later join's word (its own J) came in the catch-up first, it took that slot, and this copy stepped neither
    // player 2's copy nor players 3-4 on the tick every other copy stepped them; they walked a step behind here for good, and their walls
    // parted Toan or player 2 some 30-70 ticks on. J's set is the last blob's word (the set EnterLockstep commits at J), on every run.
    // DC_NETPLAY_MUTATE=replay_j_heard (twin): the link's own set or the word heard, as before.
    if (g_solo.replay && g_catch.active && g_catch.star_join && g_link.player != 1 && g_catch.star_join_at >= 0 && tick >= g_catch.star_join_at &&
        g_catch.star_copies != 0 && !NetplayMutated("replay_j_heard")) {
        return g_catch.star_copies;
    }
    return g_link.copies_next_from >= 0 && tick >= g_link.copies_next_from ? g_link.copies_next : g_link.copies;
}

// More than two copies play (a star's lockstep), or are due to.
bool StarCopies() {
    return (g_link.copies & ~(CopyBit(1) | CopyBit(2))) != 0 || (g_link.copies_next_from >= 0 && (g_link.copies_next & ~(CopyBit(1) | CopyBit(2))) != 0);
}

// coop-starfirstlink: the host of a star, whose wait for its joiners' ticks is StarWaitStep's, each joiner by itself. A star's
// joiner waits on its one peer, the host, as a pair's joiner does: the host's leave and its new session (its side of the link
// closed) end its link. Before, the tick wait read StarCopies() alone and a joiner never acted on either: player 2's copy, its
// host gone at the first link, said "its side of the link closed: gone" 43,000 times and played no further. DC_NETPLAY_MUTATE=
// star_joiner_never_gone (twin): as before.
bool StarHostWaits() {
    return StarCopies() && (g_link.player == 1 || NetplayMutated("star_joiner_never_gone"));
}

// Player p's pads as this copy holds them: its own ring for this copy's player; the host's peers' remote rings; a joiner's host
// from its one peer, every other joiner from the relayed ring.
const Slot &PadSlot(int player, std::int64_t tick) {
    if (player == g_link.player) {
        return g_link.local[tick % kRing];
    }
    if (g_link.player == 1) {
        const int k = PeerOfPlayer(player);

        return g_link.peers[k < 0 ? 0 : k].remote[tick % kRing];
    }
    return player == 1 ? g_link.peers[0].remote[tick % kRing] : g_link.relayed[player - 1][tick % kRing];
}

// coop-six wave 3 (T11): the host: the slowest round trip of the joiners in the lockstep but peer `but` (-1: every one).
double StarSlowestRtt(int but) {
    double slowest = 0.0;

    for (int p = 2; g_link.player == 1 && p <= coop::kMaxPlayers; p++) {
        const int k = PeerOfPlayer(p);

        if (k >= 0 && k != but && (CopiesAt(g_link.tick) & CopyBit(p)) != 0) {
            slowest = std::max(slowest, g_link.peers[k].rtt_avg_ms);
        }
    }
    return slowest;
}

// Whether every other copy's pad for tick is here (two players: the one peer's, as before).
bool PadsHave(std::int64_t tick) {
    const std::uint8_t copies = CopiesAt(tick);

    for (int p = 1; p <= coop::kMaxPlayers; p++) {
        // (coop-six 4f: a joiner not yet live is at rest by agreement; coop-dropfreeze: or held)
        if (p != g_link.player && (copies & CopyBit(p)) != 0 && tick >= g_link.live_from[p - 1] && PadSlot(p, tick).frame != tick && !HostHolds(p, tick) &&
            !(g_link.leaver_rest[p - 1] > 0 && tick == g_link.leaver_rest[p - 1])) { // (coop-gatedesync: a split's leaver at rest)
            return false;
        }
    }
    return true;
}

// coop-six wave 4 (4b): the group table a set of copies makes today, one lockstep: the copies in it are one group led by its
// lowest player; every other player whose copy this host links (a joiner told to wait, T10's queue) plays alone, its own group.
// Two players linked: one group of both, led by player 1. (Apart there is no link and no table: each copy alone.)
void GroupsMake(std::uint8_t copies, std::uint8_t out[coop::kMaxPlayers]) {
    int lead = 0;

    for (int p = 1; p <= coop::kMaxPlayers && lead == 0; p++) {
        lead = (copies & CopyBit(p)) != 0 ? p : 0;
    }
    for (int p = 1; p <= coop::kMaxPlayers; p++) {
        const bool linked = p == g_link.player || PeerOfPlayer(p) >= 0;

        out[p - 1] = (std::uint8_t) ((copies & CopyBit(p)) != 0 ? lead : linked ? p : 0);
    }
    // (the host-less group, H1: its joiners one group, led by its lowest player)
    for (int p = 2, low = 0; g_link.hostless != 0 && p <= coop::kMaxPlayers; p++) {
        low = low == 0 && (g_link.hostless & CopyBit(p)) != 0 ? p : low;
        out[p - 1] = (g_link.hostless & CopyBit(p)) != 0 ? (std::uint8_t) low : out[p - 1];
    }
    // (a test seat, wave 2b: its player plays on its owner's copy, so in its owner's group)
    for (int p = 1; SeatsOn() && p <= coop::kMaxPlayers; p++) {
        if (g_seats.owner[p] >= 1 && g_seats.owner[p] <= coop::kMaxPlayers) {
            out[p - 1] = out[g_seats.owner[p] - 1];
        }
    }
}
} // namespace netplay_internal
namespace {

std::string GroupsText(const std::uint8_t group_of[coop::kMaxPlayers]) {
    std::string out;

    for (int lead = 1; lead <= coop::kMaxPlayers; lead++) {
        std::string members;

        for (int p = 1; p <= coop::kMaxPlayers; p++) {
            if (group_of[p - 1] == lead) {
                members += (members.empty() ? "" : " ") + std::to_string(p);
            }
        }
        if (!members.empty()) {
            out += (out.empty() ? "" : "; ") + std::string("led by ") + std::to_string(lead) + ": " + members;
        }
    }
    return out.empty() ? "none" : out;
}
} // namespace
namespace netplay_internal {

// The group table becomes group_of, said once a change ("netplay: groups: ...").
void GroupsSet(const std::uint8_t group_of[coop::kMaxPlayers], const char *whose) {
    if (std::memcmp(g_link.group_of, group_of, sizeof g_link.group_of) == 0) {
        return;
    }
    std::memcpy(g_link.group_of, group_of, sizeof g_link.group_of);
    std::fprintf(stderr, "netplay: groups: %s (%s); this copy (player %d) %s [link tick %lld]\n", GroupsText(g_link.group_of).c_str(), whose,
                 g_link.player, Leads() ? "leads its group" : "is led by its group's leader", (long long) g_link.tick);
}
} // namespace netplay_internal
namespace {

// A joiner: the host's group table, as each of its tick packets comes. A packet with no table (all 0s: a host before wave 4)
// leaves it as the copy set makes it.
void TakeGroups(const Packet &packet) {
    std::uint8_t none[coop::kMaxPlayers] = {};

    if (std::memcmp(packet.group_of, none, sizeof none) == 0) {
        std::uint8_t made[coop::kMaxPlayers];

        GroupsMake(CopiesAt(g_link.tick), made);
        GroupsSet(made, "made from the copies: the host sent no table");
        return;
    }
    GroupsSet(packet.group_of, "the host's word");
    if (!g_link.groups_heard) {
        g_link.groups_heard = true;
        std::fprintf(stderr, "netplay: groups: the host's table heard: %s; this copy (player %d) %s [link tick %lld]\n", GroupsText(packet.group_of).c_str(),
                     g_link.player, Leads() ? "leads its group" : "is led by its group's leader", (long long) g_link.tick);
    }
}

std::int64_t g_later_word_once = -1; // (tests, DC_NETPLAY_TEST_LATER_WORD_ONCE: the later word set aside last, TakeCopies)
} // namespace
namespace netplay_internal {

// coop-join120: the host's word of a set from a tick past the change still due, kept in tick order (a newer word for the same tick replaces it)
void CopiesLaterKeep(std::int64_t from, std::uint8_t copies) {
    if (NetplayMutated("next_later_dropped")) {
        return;
    }
    auto at = std::find_if(g_copies_later.begin(), g_copies_later.end(), [from](const auto &w) { return w.first >= from; });

    if (at != g_copies_later.end() && at->first == from) {
        at->second = copies;
    } else {
        g_copies_later.insert(at, {from, copies});
    }
}
} // namespace netplay_internal
namespace {

// coop-join120: a set played from since: the earliest word kept for a tick past it waits next (one for since or before is the past's)
void CopiesLaterNext(std::int64_t since) {
    while (!g_copies_later.empty() && g_copies_later.front().first <= since) {
        g_copies_later.erase(g_copies_later.begin());
    }
    if (g_copies_later.empty() || g_link.copies_next_from >= 0) {
        return;
    }
    g_link.copies_next = g_copies_later.front().second;
    g_link.copies_next_from = g_copies_later.front().first;
    g_copies_later.erase(g_copies_later.begin());
    std::fprintf(stderr, "netplay: star: the copies will be %02x from tick %lld, the host's word kept while the change at %lld was due [link tick %lld]\n",
                 (unsigned) g_link.copies_next, (long long) g_link.copies_next_from, (long long) since, (long long) g_link.tick);
}

// (a star joiner before its J's step: catching up the group's ticks)
bool CatchingUpStar() {
    return g_link.player != 1 && g_catch.active && g_catch.star_join && (g_catch.star_join_at < 0 || g_link.tick < g_catch.star_join_at);
}

// A joiner: the host's word on the copies (Packet::copies), taken as each of its tick packets comes.
void TakeCopies(const Packet &packet) {
    if (packet.copies == 0) {
        return;
    }
    const std::int64_t from = packet.copies_from == kNone ? 0 : (std::int64_t) packet.copies_from;

    // (tests, DC_NETPLAY_TEST_LATER_WORD_ONCE=1; coop-join120): a later word set aside is heard once, its repeats lost till 4 ticks past its
    // own, as the loaded copy had them: every packet naming it in while the earlier change was due, none more till 5 ticks past (its host
    // stalled: "3f from 116" heard again at link tick 121)
    if (static const bool once = TestEnvOn("DC_NETPLAY_TEST_LATER_WORD_ONCE"); once && g_later_word_once >= 0 && from == g_later_word_once) {
        if (g_link.tick <= from + 4) {
            return;
        }
        g_later_word_once = -1;
    }
    if (CatchingUpStar() && from > g_link.tick && !NetplayMutated("join_drops_next")) {
        auto at = std::find_if(g_heard_copies.begin(), g_heard_copies.end(), [from](const auto &w) { return w.first == from; });

        if (at == g_heard_copies.end()) {
            g_heard_copies.emplace_back(from, packet.copies);
        } else {
            at->second = packet.copies;
        }
    }

    // coop-gatedesync: the host's packets in flight, sent before its own step of a split this copy has already run, carry the set as it was
    // then: that word neither forgets the split still to come (it was CopiesSet's) nor puts back the set the split left (one older than the
    // set's own tick): either way the leaver's pads played on here alone (test_groups' house: a second split two ticks on).
    // DC_NETPLAY_MUTATE=split_next_tick (twin): taken as before.
    if (!NetplayMutated("split_next_tick") && ((from <= g_link.tick && packet.copies == g_link.copies && g_link.copies_next_from > g_link.tick) ||
                                               (from < g_link.copies_since && packet.copies != g_link.copies))) {
        return;
    }
    if (from <= g_link.tick) {
        if (g_link.copies != packet.copies) {
            std::fprintf(stderr, "netplay: star: the copies are %02x (were %02x) from tick %lld, the host's word [link tick %lld]\n", (unsigned) packet.copies,
                         (unsigned) g_link.copies, (long long) from, (long long) g_link.tick);
        }
        CopiesSet(packet.copies, from);
    } else if (g_link.copies_next_from != from || g_link.copies_next != packet.copies) {
        // (coop-joinnext: one change waits at a time; the host's word for a later tick never replaces one still due earlier: joins 5 ticks
        // apart named 1f from 121 while 0f from 116 still waited, and this copy played 116-120 without player 4. DC_NETPLAY_MUTATE=
        // next_later_replaces (twin): replaced, as before.)
        // (coop-join120: the later word is kept, g_copies_later, not left to the host's saying it again: a copy behind the host may hear
        // no packet more before its tick)
        // (live only: in a catch-up the waiting slot is the join's own word, g_heard_copies keeps the rest)
        if (!CatchingUpStar() && g_link.copies_next_from > g_link.tick && from > g_link.copies_next_from && !NetplayMutated("next_later_replaces")) {
            CopiesLaterKeep(from, packet.copies);
            if (static std::int64_t said = -1; said != from) { // (once a word: the host says it each tick)
                said = from;
                g_later_word_once = from; // (tests: DC_NETPLAY_TEST_LATER_WORD_ONCE)
                std::fprintf(stderr, "netplay: star: the host's word of the copies %02x from tick %lld waits: the change at %lld is still due [link tick %lld]\n",
                             (unsigned) packet.copies, (long long) from, (long long) g_link.copies_next_from, (long long) g_link.tick);
            }
            return;
        }
        g_link.copies_next = packet.copies;
        g_link.copies_next_from = from;
        std::fprintf(stderr, "netplay: star: the copies will be %02x from tick %lld, the host's word [link tick %lld]\n", (unsigned) packet.copies,
                     (long long) from, (long long) g_link.tick);
    }
}
} // namespace
namespace netplay_internal {

std::int64_t g_test_six_from = -1; // (tests: the link tick all six copies first played in one lockstep, every copy alike; NetplayTestSixFrom)

// The lockstep's set becomes copies, holding from tick since (a copy that left it is at rest from that tick: the tick's take).
void CopiesSet(std::uint8_t copies, std::int64_t since) {
    if (copies == 0x3F && g_test_six_from < 0) {
        g_test_six_from = since;
        std::fprintf(stderr, "netplay: test: all six copies in one lockstep from link tick %lld\n", (long long) since);
    }
    g_link.star_left &= (std::uint8_t) ~copies; // (4g: one back in the lockstep is no longer apart from it)
    if (g_link.copies != copies) {
        g_link.copies_before = g_link.copies; // (coop-six wave 4, 4e: the set a split came out of, NetplayStarLeaverOut)
    }
    g_link.copies = copies;
    g_link.copies_since = since;
    g_link.copies_next_from = -1;
    CopiesLaterNext(since); // coop-join120
}

// Whether a star's copies past player 2 play at tick (the checksum's star part: alike on every copy at every tick).
bool StarCopiesAt(std::int64_t tick) {
    return (CopiesAt(tick) & ~(CopyBit(1) | CopyBit(2))) != 0;
}

// At each tick's start: a set due from this tick on becomes the set.
void CopiesCommit(std::int64_t tick) {
    // (coop-six wave 4, the host-less group: an orderly leave heard ahead, its tick passed)
    for (int p = 2; p <= coop::kMaxPlayers && g_link.hostless != 0; p++) {
        if (g_hostless_out_at[p - 1] >= 0 && tick > g_hostless_out_at[p - 1]) {
            g_hostless_out_at[p - 1] = -1;
            HostlessOutHeard(p, -1);
        }
    }
    // (tests, DC_NETPLAY_TEST_COPIES_LINE=1: each change of this copy's set for the tick it plays, from its first lockstep tick)
    if (static const bool copies_line = TestEnvOn("DC_NETPLAY_TEST_COPIES_LINE"); copies_line) {
        static int said = -1;

        if (said != (int) CopiesAt(tick)) {
            said = (int) CopiesAt(tick);
            std::fprintf(stderr, "netplay: test: the copies at tick %lld: %02x\n", (long long) tick, (unsigned) said);
        }
    }
    // (the host-less group, H5: player 1 back in the lockstep ends it, on every copy on that tick)
    if (g_link.hostless != 0 && g_link.copies_next_from >= 0 && tick >= g_link.copies_next_from && (g_link.copies_next & CopyBit(1)) != 0 &&
        (g_link.copies_next & g_link.hostless) != 0) {
        std::fprintf(stderr, "netplay: star: tick %lld: player 1 is back in the lockstep: the host-less group (%02x) ends\n", (long long) tick,
                     (unsigned) g_link.hostless);
        g_link.hostless = 0;
        g_link.source = 1; // (the host's again, on every copy: the leader's while it served the join, H5)
        // (the host merges at J + 1, as a pair's catch-up ends in a worlds merge: J and J + 1 are not compared, on every copy of the group;
        // DC_NETPLAY_MUTATE=hostless_join_compared (twin): compared)
        if (!NetplayMutated("hostless_join_compared")) {
            g_link.joined_at = tick;
            std::fprintf(stderr, "netplay: star: the host's join at tick %lld ends in its worlds merge: J and J+1 not compared\n", (long long) tick);
        }
    }
    if (g_link.copies_next_from >= 0 && tick >= g_link.copies_next_from) {
        std::fprintf(stderr, "netplay: star: tick %lld: the lockstep's copies %02x -> %02x\n", (long long) tick, (unsigned) g_link.copies,
                     (unsigned) g_link.copies_next);
        CopiesSet(g_link.copies_next, g_link.copies_next_from);
    }
}
} // namespace netplay_internal
namespace {
void TakeCopies(const Packet &packet);                             // (below)

// A joiner: another joiner's tick packet, relayed by the host, fills that player's ring (true); false for one that is not.
bool RelayedReceive(const Packet &packet) {
    const int p = (int) packet.player;

    if (g_link.player == 1 || p == 1 || p == g_link.player || p < 1 || p > coop::kMaxPlayers || (SeatsOn() && g_seats.owner[p] != 0)) {
        return false;
    }
    if (static int said = 0; (said & CopyBit(p)) == 0) {
        said |= CopyBit(p);
        std::fprintf(stderr, "netplay: star: player %d's pads come relayed by the host (first frame %u) [link tick %lld]\n", p, packet.entries[0].frame,
                     (long long) g_link.tick);
    }
    for (const Entry &entry : packet.entries) {
        if (entry.frame == kNone) {
            continue;
        }
        Slot &slot = g_link.relayed[p - 1][entry.frame % kRing];

        slot.frame = entry.frame;
        slot.pad = Neutral();
        slot.pad.buttons = entry.buttons;
        slot.pad.left_x = entry.lx;
        slot.pad.left_y = entry.ly;
        slot.pad.right_x = entry.rx;
        slot.pad.right_y = entry.ry;
        slot.pad.steer = entry.steer;
        slot.command = entry.command;
    }
    // (the host-less group, H5: its leader's word on the copies (the host's join, named by it), relayed)
    if ((g_link.hostless & CopyBit(p)) != 0 && p == NetplayHostlessLeader() && packet.copies != 0) {
        TakeCopies(packet);
        for (int q = 0; q < coop::kMaxPlayers; q++) {
            if (q + 1 != g_link.player && packet.live_from[q] != 0 && g_link.live_from[q] != (std::int64_t) packet.live_from[q]) {
                g_link.live_from[q] = (std::int64_t) packet.live_from[q];
                std::fprintf(stderr, "netplay: star: player %d's pads are its own from tick %lld, the group's leader's word [link tick %lld]\n", q + 1,
                             (long long) g_link.live_from[q], (long long) g_link.tick);
            }
        }
    }
    // (the host-less group, H2: its leader's resync tick, relayed, as a joiner takes the host's)
    if ((g_link.hostless & CopyBit(p)) != 0 && p == NetplayHostlessLeader() && !Leads() && packet.resync_tick != kNone &&
        (std::int64_t) packet.resync_tick > g_link.resynced_at && g_link.resync_tick != (std::int64_t) packet.resync_tick) {
        g_link.resync_tick = packet.resync_tick;
        std::memset(LinkPeer().resync_held, 0, sizeof LinkPeer().resync_held);
        g_link.resync_state.clear();
        g_link.resync_in_part = 0;
        g_link.resync_in_last = false;
        std::fprintf(stderr, "netplay: the group's leader (player %d) resyncs at tick %lld\n", p, (long long) g_link.resync_tick);
    }
    // (the host-less group, H1: its members compare each other's sums, relayed with their pads (4d); the host plays none of it.
    // DC_NETPLAY_MUTATE=hostless_uncompared (twin-only): not compared)
    if ((g_link.hostless & CopyBit(p)) != 0 && (g_link.hostless & CopyBit(g_link.player)) != 0 && packet.checksum_frame != kNone &&
        !NetplayMutated("hostless_uncompared")) {
        CompareChecksum(packet.checksum_frame, packet.checksum);
    }
    return true;
}

// coop-six wave 4 (4d): the players a joiner's tick packet goes on to: the other joiners in the sender's group (the host's group
// table, Send's: the set due next counted in), never the host's own copy (it plays its group's pads itself, or none of another
// group's), never a copy alone in its group (a joiner waiting in T10's queue). Bit player - 1. DC_NETPLAY_MUTATE=relay_all
// (the 4d test's twin): every joiner the host links, whatever its group.
std::uint8_t RelayTargets(int sender) {
    const int    lead = sender >= 1 && sender <= coop::kMaxPlayers ? (int) g_link.group_of[sender - 1] : 0;
    const bool   all = NetplayMutated("relay_all");
    std::uint8_t to = 0;

    for (int p = 2; p <= coop::kMaxPlayers; p++) {
        if (p != sender && PeerOfPlayer(p) >= 0 && (all || (lead != 0 && (int) g_link.group_of[p - 1] == lead))) {
            to |= CopyBit(p);
        }
    }
    return to;
}

// The host: a joiner's tick packet goes on to the other joiners in its group (RelayTargets), under the host's session (the one
// each joiner linked with). Its group without the host (wave 4: a group of joiners standing where player 1 is not) is relayed, not
// played, by it: the sender's checksum and resync word go on with its pads, since the group's leader compares and decides there,
// not the host. With the host in the group the host compares each joiner's sum itself, as before. Said once a change of who a
// player's packets go to ("netplay: star: relay: ..."). DC_NETPLAY_MUTATE=star_no_relay (the relay test's twin): kept, as before
// the star.
void RelayTick(const Packet &packet, int from_peer) {
    if (g_link.player != 1 || NetplayMutated("star_no_relay")) {
        return;
    }
    const int          sender = (int) packet.player;
    const std::uint8_t to = sender >= 2 && sender <= coop::kMaxPlayers ? RelayTargets(sender) : 0;
    static int said[coop::kMaxPlayers] = {}; // (who to and its group's leader: the host-less group's relay said too, H1)

    if (sender >= 2 && sender <= coop::kMaxPlayers && said[sender - 1] != (to | g_link.group_of[sender - 1] << 8)) { // (a pair's player 2, relayed to no one: never said)
        said[sender - 1] = to | g_link.group_of[sender - 1] << 8;
        std::string players;

        for (int p = 2; p <= coop::kMaxPlayers; p++) {
            players += (to & CopyBit(p)) != 0 ? (players.empty() ? "" : " ") + std::to_string(p) : "";
        }
        std::fprintf(stderr, "netplay: star: relay: player %d's packets go to %s (its group led by %d) [link tick %lld]\n", sender,
                     players.empty() ? "no one" : ("players " + players).c_str(), (int) g_link.group_of[sender - 1], (long long) g_link.tick);
    }
    if (to == 0) {
        return;
    }
    const bool host_in = g_link.group_of[0] != 0 && g_link.group_of[0] == g_link.group_of[sender - 1];
    Packet     out = packet;

    out.session = g_link.session;
    if (host_in) {
        out.checksum_frame = kNone; // (the host compares each joiner's sum itself)
    }
    for (int p = 2; p <= coop::kMaxPlayers; p++) {
        const int k = PeerOfPlayer(p);

        if (k >= 0 && k != from_peer && (to & CopyBit(p)) != 0) {
            NetSocketSendTo(k, &out, sizeof out);
        }
    }
}

// Send's: one packet per seat this copy plays, its player the seat, the last kResend frames up to newest.
void SeatsSend(const Packet &base, std::int64_t newest) {
    if (!SeatsOn()) {
        return;
    }
    for (int s = 3; s <= coop::kMaxPlayers; s++) {
        if (g_seats.owner[s] != g_link.player) {
            continue;
        }
        Packet packet = base;

        packet.player = (std::uint32_t) s;
        packet.checksum_frame = kNone;
        packet.resync_tick = kNone;
        for (int i = 0; i < kResend; i++) {
            const std::int64_t frame = newest - i;
            Entry             &entry = packet.entries[i];
            const Slot        &slot = g_seats.ring[s][(frame < 0 ? 0 : frame) % kRing];

            if (frame < 0 || slot.frame != frame) {
                entry.frame = 0xFFFFFFFFu;
                continue;
            }
            entry.frame = (std::uint32_t) frame;
            entry.buttons = slot.pad.buttons;
            entry.lx = slot.pad.left_x;
            entry.ly = slot.pad.left_y;
            entry.rx = slot.pad.right_x;
            entry.ry = slot.pad.right_y;
            entry.command = NetCommand{};
        }
        LinkSend(&packet, sizeof packet);
        if (static bool said = false; !said) {
            said = true;
            std::fprintf(stderr, "seats: first packet of seat %d sent (frames to %lld)\n", s, (long long) newest);
        }
    }
}

// ReceiveTick's: a packet of a seat the other copy plays fills that seat's ring and nothing else (true); else false.
bool SeatsReceive(const Packet &packet) {
    const int s = (int) packet.player;

    if (s < 3 || s > coop::kMaxPlayers || !SeatsOn()) {
        return false;
    }
    if (g_seats.owner[s] == 0 || g_seats.owner[s] == g_link.player) {
        return true; // (not one this copy waits for: dropped)
    }
    if (static bool said = false; !said) {
        said = true;
        std::fprintf(stderr, "seats: first packet of seat %d heard (frame %u)\n", s, packet.entries[0].frame);
    }
    for (const Entry &entry : packet.entries) {
        if (entry.frame == kNone) {
            continue;
        }
        Slot &slot = g_seats.ring[s][entry.frame % kRing];

        slot.frame = entry.frame;
        slot.pad = Neutral();
        slot.pad.buttons = entry.buttons;
        slot.pad.left_x = entry.lx;
        slot.pad.left_y = entry.ly;
        slot.pad.right_x = entry.rx;
        slot.pad.right_y = entry.ry;
        slot.command = NetCommand{};
    }
    return true;
}
} // namespace
namespace netplay_internal {

// newest: the last input the packet carries (the kResend before it with it); this copy's newest by default. kept: a copy
// of the packet sent (coop-gatelost: the leaver's last inputs, LingerAnswers).
void Send(std::int64_t newest, Packet *kept) {
    // DC_NETPLAY_DROP_GROWTH: the packets of the tick the input delay first grew on are lost.
    if (g_link.drop_tick >= 0 && g_link.tick == g_link.drop_tick) {
        return;
    }

    Packet packet{};

    packet.magic = kMagic;
    packet.player = (std::uint32_t) g_link.player;
    packet.session = g_link.session;
    packet.checksum_frame = (std::uint32_t) g_link.last_checksum_frame;
    packet.checksum = g_link.last_checksum;
    packet.resync_tick = Leads() && g_link.resync_tick >= 0 ? (std::uint32_t) g_link.resync_tick : kNone;
    // coop-six wave 3 (T5): the host's word on the lockstep's copies (the set due next, with its tick, once one is due)
    // (the host-less group's leader says its group's, relayed to the others: H5, the host's join named by it)
    const bool says_copies = g_link.player == 1 || (g_link.hostless != 0 && Leads());

    packet.copies = says_copies ? (g_link.copies_next_from >= 0 ? g_link.copies_next : g_link.copies) : 0;
    packet.copies_from = !says_copies ? kNone : (std::uint32_t) (g_link.copies_next_from >= 0 ? g_link.copies_next_from : g_link.copies_since);
    if (g_link.player != 1 && says_copies) {
        for (int p = 0; p < coop::kMaxPlayers; p++) {
            packet.live_from[p] = (std::uint32_t) g_link.live_from[p];
        }
    }
    // coop-six wave 4 (4b): the host's group table (as its copy set makes it, the set due next once one is due)
    if (g_link.player == 1) {
        std::uint8_t made[coop::kMaxPlayers];

        GroupsMake(packet.copies, made);
        GroupsSet(made, "this host's");
        if (!NetplayMutated("groups_unsaid")) {
            std::memcpy(packet.group_of, g_link.group_of, sizeof packet.group_of);
        }
        for (int p = 0; p < coop::kMaxPlayers; p++) {
            packet.live_from[p] = (std::uint32_t) g_link.live_from[p]; // coop-six wave 4 (4f)
        }
    }

    auto now = std::chrono::steady_clock::now();

    packet.send_ms = (std::uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(now - g_link.epoch).count();
    // coop-steamjoin: an echo held past what echo_hold_ms carries is no echo. A Steam joiner sent no tick for its 112 s
    // catch-up, the hold stopped at 65535, and its first round trip on the lockstep read 50887 ms (Jep's 2026-10-27 join):
    // its input delay went to 30 ticks and took 10 s to come down. DC_NETPLAY_MUTATE=echo_hold_cap (the twin): echoed so.
    long long hold = LinkPeer().peer_send_got ? std::chrono::duration_cast<std::chrono::milliseconds>(now - LinkPeer().peer_send_at).count() : 0;
    bool      echo = LinkPeer().peer_send_got && (hold <= 65535 || NetplayMutated("echo_hold_cap"));

    packet.echo_ms = echo ? LinkPeer().peer_send_ms : kNone;
    packet.echo_hold_ms = echo ? (std::uint16_t) std::min<long long>(65535, hold) : 0;
    packet.relay_rtt_ms = (std::uint16_t) std::clamp(StarSlowestRtt(LinkSocketPeer()), 0.0, 65535.0); // coop-six wave 3 (T11)
    SlackSay(packet); // coop-inputdelay2

    if (newest < 0) {
        newest = g_link.newest;
    }

    // Each packet carries this copy's last kResend inputs, so a lost one only delays them.
    // (The no_resend twin breaks that from tick 600, once the link is up and the game under way.)
    const bool lossy = NetplayMutated("no_resend") && g_link.tick >= 600;
    const int  resend = lossy ? 1 : kResend;

    for (int i = 0; i < kResend; i++) {
        std::int64_t frame = newest - i;
        Entry       &entry = packet.entries[i];

        if (i >= resend || frame < 0 || g_link.local[frame % kRing].frame != frame) {
            entry.frame = 0xFFFFFFFFu;
            continue;
        }

        const InputPadState &pad = g_link.local[frame % kRing].pad;
        entry.frame = (std::uint32_t) frame;
        entry.buttons = pad.buttons;
        entry.lx = pad.left_x;
        entry.ly = pad.left_y;
        entry.rx = pad.right_x;
        entry.ry = pad.right_y;
        entry.steer = pad.steer; // coop-wave3
        entry.command = g_link.local[frame % kRing].command;
    }

    // coop-six wave 4 (4g): the host: peer 0's player out of the lockstep (a split took it out, 4e, or it is catching up to come back) hears
    // none of it: its catch-up's words are its own (StarJoinServe), and its link begins at J as any star joiner's
    const bool peer0_out = g_link.player == 1 && g_link.cur_peer == 0 && (StarCopies() || g_link.hostless != 0) && g_link.peers[0].player >= 2 &&
                           ((g_link.copies | (g_link.copies_next_from >= 0 ? g_link.copies_next : 0)) & CopyBit(g_link.peers[0].player)) == 0 &&
                           !NetplayMutated("star_rejoin_off");

    if (!peer0_out) {
        LinkSend(&packet, sizeof packet);
    }
    SeatsSend(packet, newest); // coop-six wave 2b (tests)
    if (kept != nullptr) {
        *kept = packet;
    }

    // Until the other copy is past its handshake, it may still wait for this copy's Hello.
    if (!LinkPeer().peer_ticking && !peer0_out) {
        LinkSend(&g_link.my_hello, sizeof g_link.my_hello);
    }

    // coop-six wave 3 (T5, the star): the host's packet goes to every other joiner in the lockstep too, each with its own echo
    // (its round trip) and, until its ticks come, the Hello the host linked with.
    // (coop-stayer36c: player 2 too when it is no pair partner (peer 0's is above): a player 2 back into the host and player 3's group, at peer
    // 1, had none of the host's tick packets, waited on its pads every tick and was held again and again. DC_NETPLAY_MUTATE=pair_left_forgotten.)
    for (int p = NetplayMutated("pair_left_forgotten") ? 3 : 2; g_link.player == 1 && g_link.cur_peer == 0 && StarCopies() && p <= coop::kMaxPlayers; p++) {
        const int k = PeerOfPlayer(p);

        if (k <= 0 || ((g_link.copies | (g_link.copies_next_from >= 0 ? g_link.copies_next : 0)) & CopyBit(p)) == 0) {
            continue;
        }
        PeerScope scope(k);
        const long long held = LinkPeer().peer_send_got ? std::chrono::duration_cast<std::chrono::milliseconds>(now - LinkPeer().peer_send_at).count() : 0;
        const bool      echoes = LinkPeer().peer_send_got && held <= 65535;

        packet.echo_ms = echoes ? LinkPeer().peer_send_ms : kNone;
        packet.echo_hold_ms = echoes ? (std::uint16_t) held : 0;
        packet.relay_rtt_ms = (std::uint16_t) std::clamp(StarSlowestRtt(k), 0.0, 65535.0);
        LinkSend(&packet, sizeof packet);
        if (!LinkPeer().peer_ticking) {
            LinkSend(&g_link.star_hello, sizeof g_link.star_hello);
        }
    }
}
} // namespace netplay_internal
namespace {

bool LingerAnswers(std::uint32_t session) {
    if (g_linger.split < 0 || session != g_linger.peer_session) {
        return false;
    }
    const auto now = std::chrono::steady_clock::now();

    if (now > g_linger.until) {
        std::fprintf(stderr, "netplay: the link left at tick %lld: %d of the other copy's pads answered with this copy's last inputs, "
                             "none heard since\n", (long long) g_linger.split, g_linger.answered);
        g_linger = Linger{};
        return false;
    }
    g_linger.answered++;
    if (now - g_linger.last >= std::chrono::milliseconds(15)) {
        g_linger.last = now;
        for (const Packet &packet : g_linger.packets) {
            LinkSend(&packet, sizeof packet);
        }
        LinkSend(&g_linger.leave, sizeof g_linger.leave);
    }
    if (g_linger.answered == 1) {
        std::fprintf(stderr, "netplay: the other copy still plays the link this copy left at tick %lld: its last inputs (%zu packets) "
                             "and its Leave sent again\n", (long long) g_linger.split, g_linger.packets.size());
    }
    return true;
}
} // namespace
namespace netplay_internal {

AckDue g_ack_due;

void SendAckNow(std::uint32_t tick) {
    Ack ack{};

    ack.magic = kAckMagic;
    ack.player = (std::uint32_t) g_link.player;
    ack.session = g_link.session;
    ack.tick = tick;
    ack.part = g_link.resync_in_part; // coop-joinstuck
    std::memcpy(ack.held, LinkPeer().resync_held, sizeof ack.held);
    LinkSend(&ack, sizeof ack);
}

void SendAck(std::uint32_t tick) {
    if (NetplayMutated("ack_per_piece")) {
        SendAckNow(tick);
        return;
    }

    if (g_ack_due.resync && g_ack_due.resync_tick != tick) {
        SendAckNow(g_ack_due.resync_tick);
    }

    g_ack_due.resync = true;
    g_ack_due.resync_tick = tick;
}

bool AllHeld(std::uint32_t count) {
    for (std::uint32_t i = 0; i < count; i++) {
        if ((LinkPeer().resync_held[i / 32] & (1u << (i % 32))) == 0) {
            return false;
        }
    }

    return true;
}
} // namespace netplay_internal
namespace {

// DC_NETPLAY_TEST_RTT_SPIKE=from:to:ms[:every] (load-input-drift): the round trip the delay follows (AdaptDelay) reads ms
// longer from link tick from to to, as a busy PC's does (copies stopped hundreds of ms in a tick: 50 to 110 ms on
// 127.0.0.1, train 51), so the delay grows there and shrinks after it on the same ticks every run (on the samples
// themselves it moved the delay on some runs only: samples after a stall are skipped by wall time); with every, again
// each every ticks. RttSpiked: a spike is set at all.
struct RttSpike {
    long long from = -1, to = -1, ms = 0, every = 0;
};

const RttSpike &RttSpikeSet() {
    static const RttSpike spike = [] {
        RttSpike    s;
        const char *at = TestEnv("DC_NETPLAY_TEST_RTT_SPIKE");

        if (at == nullptr || std::sscanf(at, "%lld:%lld:%lld:%lld", &s.from, &s.to, &s.ms, &s.every) < 3) {
            s.from = s.to = -1;
        }
        return s;
    }();
    return spike;
}
} // namespace
namespace netplay_internal {

bool RttSpiked() {
    return RttSpikeSet().from >= 0;
}

double RttSpikeMs(std::int64_t tick) {
    const RttSpike &s = RttSpikeSet();

    if (s.from < 0 || tick < s.from) {
        return 0.0;
    }
    long long into = s.every > 0 ? (tick - s.from) % s.every : tick - s.from;

    return into < s.to - s.from ? (double) s.ms : 0.0;
}
} // namespace netplay_internal
namespace {
constexpr int kSlackBlock = 60;

bool SlackOn() {
    static const bool on = !NetplayMutated("slack_off");

    return on;
}

void SlackKeep(SlackBlock &b, int value, std::int64_t tick) {
    const std::int64_t at = tick / kSlackBlock;

    if (at != b.block) {
        b.prev = at == b.block + 1 ? b.cur : kSlackNone;
        b.cur = kSlackNone;
        b.block = at;
    }
    if (b.cur == kSlackNone || value > b.cur) {
        b.cur = value;
    }
}

// The longest of the block pair as of tick; kSlackNone: none in the last two blocks.
int SlackOf(const SlackBlock &b, std::int64_t tick) {
    const std::int64_t at = tick / kSlackBlock;
    int                value = kSlackNone;
    auto               take = [&](int v) {
        if (v != kSlackNone && (value == kSlackNone || v > value)) {
            value = v;
        }
    };

    if (at == b.block) {
        take(b.cur);
        take(b.prev);
    } else if (at == b.block + 1) {
        take(b.cur);
    }
    return value;
}
} // namespace
namespace netplay_internal {
SlackState g_slack;
} // namespace netplay_internal
namespace {

// coop-inputdelay2 (Jep 11-23, round 12 on PC-02): no trip while a copy catches up or before its own pads (live_from). A joiner
// replaying a catch-up sends on its replay's tick, far behind the group's: its packets read as trips of many ticks (one 3+3 run's
// joiners grew to 9 ticks a tick at a time) and what it measured itself is of the replay, not the link. The windows start empty at
// each link (they kept the last link's, by tick blocks that may come round again). DC_NETPLAY_MUTATE=slack_catchup_trips (twin):
// measured through a catch-up and carried across links, as before.
bool SlackCatchupGuard() {
    static const bool off = NetplayMutated("slack_catchup_trips");

    return !off;
}

bool SlackLive(int player) {
    // (coop-heldcmds: nor while this copy plays a hold: it sends on its replay's tick, far behind the group's, as a catch-up does)
    if (player == g_link.player && HeldNoTrips()) {
        return false;
    }
    return !SlackCatchupGuard() || (!g_catch.active && g_link.tick >= g_link.live_from[player - 1]);
}
} // namespace
namespace netplay_internal {

void SlackReset() {
    if (SlackCatchupGuard()) {
        g_slack = SlackState{};
    }
}
} // namespace netplay_internal
namespace {

// Every tick packet (direct or relayed): its trip here, and what its sender saw of this copy's.
void SlackTake(const Packet &packet) {
    const int from = (int) packet.player;

    if (from < 1 || from > coop::kMaxPlayers || from == g_link.player || !g_link.up || packet.send_tick == kNone) {
        return;
    }
    if (std::chrono::steady_clock::now() >= LinkPeer().rtt_quiet_until && SlackLive(g_link.player) && SlackLive(from)) {
        const std::int64_t trip = std::clamp<std::int64_t>(g_link.tick - (std::int64_t) packet.send_tick + (g_slack.waiting ? 1 : 0), 0, 100);

        // (tests: DC_NETPLAY_TEST_SLACK_TRACE=N: a trip of N ticks or more measured here, or told of this copy's, is said)
        if (static const int trace = TestEnvInt("DC_NETPLAY_TEST_SLACK_TRACE", 0); trace > 0 && trip >= trace) {
            std::fprintf(stderr, "netplay: test: slack: player %d's packet sent at its tick %u read at tick %lld: trip %lld\n", from, packet.send_tick,
                         (long long) g_link.tick, (long long) trip);
        }
        SlackKeep(g_slack.seen[from - 1], (int) trip, g_link.tick);
    }
    if (static const int trace = TestEnvInt("DC_NETPLAY_TEST_SLACK_TRACE", 0); trace > 0 && packet.trip[g_link.player - 1] != kSlackNone &&
                                                                                   packet.trip[g_link.player - 1] >= trace) {
        std::fprintf(stderr, "netplay: test: slack: player %d's packet (its tick %u) says this copy's took %d ticks [link tick %lld]\n", from, packet.send_tick,
                     (int) packet.trip[g_link.player - 1], (long long) g_link.tick);
    }
    if (const int said = packet.trip[g_link.player - 1]; said != kSlackNone) {
        SlackKeep(g_slack.told, said, g_link.tick);
    }
}

// What this copy says in its tick packets: its tick, and the longest trip it saw of each player's.
void SlackSay(Packet &packet) {
    packet.send_tick = SlackLive(g_link.player) ? (std::uint32_t) std::max<std::int64_t>(0, g_link.tick) : kNone;
    for (int p = 0; p < coop::kMaxPlayers; p++) {
        packet.trip[p] = (std::int8_t) (SlackOn() ? std::min(SlackOf(g_slack.seen[p], g_link.tick), (int) kSlackNone) : kSlackNone);
    }
}
} // namespace
namespace netplay_internal {

// The longest trip of this copy's packets any other copy told of in the last one to two blocks; kSlackNone: none told.
int SlackTrip() {
    return SlackOn() ? SlackOf(g_slack.told, g_link.tick) : kSlackNone;
}
} // namespace netplay_internal
namespace {

void ReceiveTick(const Packet &packet) {
    if (SeatsReceive(packet)) { // coop-six wave 2b (tests): a test seat's pads
        return;
    }
    SlackTake(packet); // coop-inputdelay2: direct or relayed
    if (RelayedReceive(packet)) { // coop-six wave 3 (T5): another joiner's pads, relayed by the host
        return;
    }
    // (the host-less group, H1: a joiner in it takes nothing of the host's ticks (its copy set, table and pads are the group's own now);
    // the host takes nothing of the group's (it relayed them: RelayTick))
    if (g_link.hostless != 0 && g_link.player != 1 && packet.player == 1) {
        return;
    }
    const bool hostless_member = g_link.player == 1 && (g_link.hostless & CopyBit((int) packet.player)) != 0; // (H5: its pads kept, no compare)
    if (g_link.player != 1) {
        TakeCopies(packet); // coop-six wave 3 (T5): the host's word on the copies
        TakeGroups(packet); // coop-six wave 4 (4b): and on the groups
        for (int p = 0; p < coop::kMaxPlayers; p++) { // coop-six wave 4 (4f): and on each player's first own tick (a star join's slack)
            if (p + 1 != g_link.player && g_link.live_from[p] != (std::int64_t) packet.live_from[p]) {
                g_link.live_from[p] = (std::int64_t) packet.live_from[p];
                std::fprintf(stderr, "netplay: star: player %d's pads are its own from tick %lld, the host's word [link tick %lld]\n", p + 1,
                             (long long) g_link.live_from[p], (long long) g_link.tick);
            }
        }
        g_link.relay_rtt_ms = NetplayMutated("star_delay_own") ? 0.0 : (double) packet.relay_rtt_ms; // (T11; its twin: its own trip alone)
    }

    auto now = std::chrono::steady_clock::now();

    LinkPeer().peer_ticking = true;
    LinkPeer().received++;

    if (!LinkPeer().peer_send_got || packet.send_ms > LinkPeer().peer_send_ms) {
        // The other copy sent nothing for kRttStallMs (it was loading, or one slow tick): its next echoes may be of packets
        // that waited in its socket meanwhile.
        if (LinkPeer().peer_send_got && packet.send_ms - LinkPeer().peer_send_ms > (std::uint32_t) RttStallMs()) {
            LinkPeer().rtt_quiet_until = now + std::chrono::milliseconds(kRttQuietMs);
        }

        LinkPeer().peer_send_ms = packet.send_ms;
        LinkPeer().peer_send_at = now;
        LinkPeer().peer_send_got = true;
    }

    if (packet.echo_ms != kNone) {
        double sent = (double) packet.echo_ms + packet.echo_hold_ms;
        double rtt = (double) std::chrono::duration_cast<std::chrono::microseconds>(now - g_link.epoch).count() / 1000.0 - sent;
        static const int fake_ms = TestEnvInt("DC_NETPLAY_FAKE_RTT_MS", 0);

        rtt += fake_ms; // a test's round trip on 127.0.0.1

        // DC_NETPLAY_TEST_RTT_FROM=tick (load-input-drift -LateRtt): no sample before link tick tick, as on a full PC
        // (train 53's warm run: the first average at tick 150+, after the fixture load's quiet).
        static const int rtt_from = TestEnvInt("DC_NETPLAY_TEST_RTT_FROM", -1);

        if (rtt >= 0.0 && (now >= LinkPeer().rtt_quiet_until || NetplayMutated("stale_rtt")) && g_link.tick >= rtt_from) {
            if (rtt_from >= 0 && LinkPeer().rtt_avg_ms < 0.0) {
                std::fprintf(stderr, "netplay: test: first round-trip sample at tick %lld (%.0f ms)\n", (long long) g_link.tick, rtt);
            }
            LinkPeer().rtt_ms = rtt;
            LinkPeer().rtt_avg_ms = LinkPeer().rtt_avg_ms < 0.0 ? rtt : LinkPeer().rtt_avg_ms * 0.9 + rtt * 0.1;
            RttLargestNote(rtt); // coop-inputdelay (tests)
        }
    }

    for (const Entry &entry : packet.entries) {
        if (entry.frame == kNone) {
            continue;
        }

        Slot &slot = LinkPeer().remote[entry.frame % kRing];
        slot.frame = entry.frame;
        slot.pad = Neutral();
        slot.pad.buttons = entry.buttons;
        slot.pad.left_x = entry.lx;
        slot.pad.left_y = entry.ly;
        slot.pad.right_x = entry.rx;
        slot.pad.right_y = entry.ry;
        slot.pad.steer = entry.steer; // coop-wave3
        slot.command = entry.command;
    }

    // coop-six4 (b2's 3+3 test, OUT OF SYNC at tick 720 on the host in the cave): a player just out of the host-less group (its copy left by a
    // door) still had the group's ticks in flight; no longer a member here, its checksum of the group's tick was weighed against this host's
    // own copy, apart. The host relaying plays alone in its lockstep: nothing of a joiner's is its to compare.
    // DC_NETPLAY_MUTATE=hostless_leaver_compared (twin): compared, as before.
    const bool relays_only = g_link.player == 1 && NetplayHostRelaysOnly() && !NetplayMutated("hostless_leaver_compared");

    if (packet.checksum_frame != kNone && !hostless_member && !relays_only) {
        CompareChecksum(packet.checksum_frame, packet.checksum);
    }

    // The joiner: the host's resync tick, if it is one not yet done.
    if (!Leads() && packet.resync_tick != kNone && (std::int64_t) packet.resync_tick > g_link.resynced_at &&
        g_link.resync_tick != (std::int64_t) packet.resync_tick) {
        g_link.resync_tick = packet.resync_tick;
        std::memset(LinkPeer().resync_held, 0, sizeof LinkPeer().resync_held);
        g_link.resync_state.clear();
        g_link.resync_in_part = 0; // coop-joinstuck
        g_link.resync_in_last = false;
        std::fprintf(stderr, "netplay: the host resyncs at tick %lld\n", (long long) g_link.resync_tick);
    }
}
} // namespace
namespace netplay_internal {

// A pad as the link carries it (an Entry's buttons and sticks), so a recording plays as a linked copy's would.
InputPadState LinkPad(const InputPadState &pad) {
    InputPadState out = Neutral();

    out.buttons = pad.buttons;
    out.left_x = pad.left_x;
    out.left_y = pad.left_y;
    out.right_x = pad.right_x;
    out.right_y = pad.right_y;
    out.steer = pad.steer; // coop-wave3
    return out;
}

// coop-steamceiling: Steam's view of the link beside a blob's log line, on both copies (Jep's 2026-10-28 Steam join: two in
// three pieces sent never reached the joiner, which acknowledged almost exactly one copy of each; this says whether Steam
// saw them lost on the way, and whether the way is a Valve relay).
void SteamLinkLine(const char *what, std::uint32_t id) {
    char line[256];

    if (NetSocketSteamLineOf(LinkSocketPeer(), line, sizeof line)) {
        std::fprintf(stderr, "%s %u, Steam: %s\n", what, id, line);
    }
}
} // namespace netplay_internal
namespace {

int ReceiveNext(void *data, std::size_t size) {
    g_rx_from_peer = 0;
    {
        std::lock_guard<std::mutex> hold(g_rx.lock);

        if (!g_rx.queue.empty()) {
            RxItem &front = g_rx.queue.front();

            if (front.whole) {
                g_rx_whole = std::move(front);
                g_rx.queue.pop_front();
                return kRxWholeGot;
            }
            const int got = (int) std::min(size, front.bytes.size());

            std::memcpy(data, front.bytes.data(), (std::size_t) got);
            g_rx_from_peer = NetplayMutated("rx_queue_peer_zero") ? 0 : front.peer;
            g_rx.queue.pop_front();
            return got;
        }
        if (g_rx.running) {
            return 0;
        }
    }
    const int got = NetSocketReceive(data, size);

    g_rx_from_peer = got > 0 ? NetSocketSenderPeer() : 0;
    return got;
}

void StarQueue(int from) {
    if (g_link.player != 1 || from <= 0 || !g_link.up || (g_link.copies & CopyBit(g_link.peers[from].player)) != 0 || NetplayMutated("star_wait_unsaid")) {
        return;
    }
    // coop-six wave 4 (4g): a player apart after a split is not told to wait: it plays on apart and comes back by its own merge rule (StarBack)
    if ((g_link.star_left & CopyBit(g_link.peers[from].player)) != 0 && !NetplayMutated("star_left_joins")) {
        return;
    }
    if (std::find(g_star_queue.begin(), g_star_queue.end(), from) == g_star_queue.end()) {
        g_star_queue.push_back(from);
    }
    static std::chrono::steady_clock::time_point told[kNetSocketPeers] = {};
    const auto now = std::chrono::steady_clock::now();

    if (now - told[from] < std::chrono::milliseconds(500)) {
        return;
    }
    if (told[from] == std::chrono::steady_clock::time_point{}) {
        std::fprintf(stderr, "netplay: star: player %d waits to join: the game is under way (%s); told to wait [link tick %lld]\n", g_link.peers[from].player,
                     g_catch.active ? "a catch-up is being served" : "a running game takes a third copy from wave 4", (long long) g_link.tick);
    }
    told[from] = now;
    Busy wait{kStarWaitMagic, 1, g_link.session, (std::uint32_t) g_link.peers[from].player};

    NetSocketSendTo(from, &wait, sizeof wait);
}

// A joiner told to wait (StarQueue): said on its screen once, waiting as long as the game takes (no timeout); its Hellos go on.
void StarWaitHeard() {
    static bool said = false;

    if (said) {
        return;
    }
    said = true;
    std::snprintf(g_link.status, sizeof g_link.status, "Waiting to join: the game is under way. You join once it can take you");
    SetNotice("Waiting to join: the game is under way. You join once it can take you");
    std::fprintf(stderr, "netplay: star: the host says wait: this copy (player %d) waits to join, as long as it takes [t %lld]\n", g_link.player, LogMs());
}
} // namespace
namespace netplay_internal {

// coop-six wave 3: a host takes joiners past player 2 up to the players a game takes (coop-wave7: six, NetplayLinkPlayers; a test's
// DC_NETPLAY_TEST_PLAYERS=N up to player N).
// coop-stayer36b (step 1, v0.3 same rules: any peer can be the link's pair partner): every player but the link's own (peer 0's), player 2
// too when another player linked first (LinkPartnerFromAnyPeer). It was players 3-6 alone: peer 0 was always player 2.
// DC_NETPLAY_MUTATE=pair_partner_two_only (twin): players 3-6 alone, as before.
bool StarJoinerAllowed(int player) {
    if (NetplayMutated("pair_partner_two_only")) {
        return player >= 3 && player <= NetplayLinkPlayers();
    }
    return player >= 2 && player <= NetplayLinkPlayers() && g_link.peers[0].player != player;
}
} // namespace netplay_internal
namespace {

// coop-stayer36b: the host's peer slot for a joiner's first Hello from an address it does not know: the slot already named for it, else
// its usual one (player p at peer p - 2) when free, else the first free slot past peer 0. -1 none.
int PeerSlotFor(int player) {
    if (const int k = PeerOfPlayer(player); k >= 0) {
        return k;
    }
    if (player - 2 > 0 && player - 2 < kNetSocketPeers && g_link.peers[player - 2].player == 0) {
        return player - 2;
    }
    for (int k = 1; k < kNetSocketPeers; k++) {
        if (g_link.peers[k].player == 0) {
            return k;
        }
    }
    return -1;
}

// DC_NETPLAY_TEST_RECEIVE_COST=from:window:ms (load-receive-pass): from link tick from, for window ms of wall time, each
// datagram this copy's Receive takes costs it ms more, as a dear log line per datagram did beside a full PC (WS5's
// 18.5 s wait; kReceivePassMs). At the window's end one line: the datagrams taken, the longest pass, the passes cut.
struct ReceiveCost {
    long long                             from = -1, window = 0, ms = 0;
    bool                                  read = false, on = false, said = false;
    std::chrono::steady_clock::time_point began;
    long long                             taken = 0, cuts_from = 0;
    double                                longest = 0.0;
};
ReceiveCost g_receive_cost;

void ReceiveCostOver() {
    ReceiveCost &c = g_receive_cost;

    c.said = true;
    std::fprintf(stderr, "netplay: test: receive cost over at tick %lld: %lld datagrams taken, longest pass %.0f ms, %lld passes cut [t %lld]\n",
                 (long long) g_link.tick, c.taken, c.longest, g_link.receive_cuts - c.cuts_from, LogMs());
}

bool ReceiveCostOn() {
    ReceiveCost &c = g_receive_cost;

    if (!c.read) {
        c.read = true;
        const char *at = TestEnv("DC_NETPLAY_TEST_RECEIVE_COST");

        if (at == nullptr || std::sscanf(at, "%lld:%lld:%lld", &c.from, &c.window, &c.ms) < 3) {
            c.from = -1;
        }
    }
    if (c.from < 0 || c.said || !g_link.up || g_link.tick < c.from) {
        return false;
    }
    const auto now = std::chrono::steady_clock::now();

    if (!c.on) {
        c.on = true;
        c.began = now;
        c.cuts_from = g_link.receive_cuts;
        std::fprintf(stderr, "netplay: test: receive cost %lld ms a datagram from tick %lld for %lld ms [t %lld]\n", c.ms, (long long) g_link.tick,
                     c.window, LogMs());
    }
    if (now - c.began > std::chrono::milliseconds(c.window)) {
        ReceiveCostOver();
        return false;
    }
    return true;
}

void ReceivePass(std::chrono::steady_clock::time_point pass_from);
} // namespace
namespace netplay_internal {

void Receive() {
    const auto from = std::chrono::steady_clock::now();
    const bool cost = ReceiveCostOn();

    ReceivePass(from);
    if (cost) {
        g_receive_cost.longest = std::max(g_receive_cost.longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    }
}
} // namespace netplay_internal
namespace {

void ReceivePass(std::chrono::steady_clock::time_point pass_from) {
    alignas(8) unsigned char buffer[sizeof(Chunk) + 64];
    auto                     now = pass_from;

    // Whatever waited in the socket since a stall of this copy's (no read for kRttStallMs) measures the
    // stall, not the round trip. (coop-inputdelay: every peer's: a star's host stalls for each of its joiners alike; before, only
    // the peer in scope)
    if (now - g_link.last_receive_at > std::chrono::milliseconds(RttStallMs())) {
        for (Peer &peer : g_link.peers) {
            peer.rtt_quiet_until = now + std::chrono::milliseconds(kRttQuietMs);
        }
    }

    g_link.last_receive_at = now;

    TakePrelinkPieces();

    for (long long taken = 0;; taken++) {
        // coop-ws5left: kReceivePassMs a pass at most (one datagram at least), then the tick looks at what came.
        // DC_NETPLAY_MUTATE=receive_drains_all (load-receive-pass~twin): until the socket is empty, as before.
        if (taken > 0 && !NetplayMutated("receive_drains_all") &&
            std::chrono::steady_clock::now() - pass_from > std::chrono::milliseconds(kReceivePassMs)) {
            g_link.receive_cuts++;
            const auto at = std::chrono::steady_clock::now();

            if (at - g_link.receive_cut_said > std::chrono::seconds(1)) {
                g_link.receive_cut_said = at;
                std::fprintf(stderr, "netplay: a receive pass cut after %lld datagrams, %.0f ms (the rest on the next; %lld cut this link) [t %lld]\n",
                             taken, std::chrono::duration<double, std::milli>(at - pass_from).count(), g_link.receive_cuts, LogMs());
            }
            SendAcksDue();
            return;
        }

        int got = ReceiveNext(buffer, sizeof buffer); // (coop-joinbudget: the catch-up receiver's queue first)

        if (got == kRxWholeGot) { // coop-small1: a catch-up blob the receiver thread put together
            CatchReceiveWhole(g_rx_whole);
            continue;
        }
        if (got < 8) {
            SendAcksDue();
            return;
        }
        if (g_receive_cost.on && !g_receive_cost.said) {
            g_receive_cost.taken++;
            std::this_thread::sleep_for(std::chrono::milliseconds(g_receive_cost.ms));

            // The window ends inside a pass too, so a pass that never returns (the twin's) still says its length.
            const auto at = std::chrono::steady_clock::now();

            if (at - g_receive_cost.began > std::chrono::milliseconds(g_receive_cost.window)) {
                g_receive_cost.longest = std::max(g_receive_cost.longest, std::chrono::duration<double, std::milli>(at - pass_from).count());
                ReceiveCostOver();
            }
        }

        std::uint32_t magic;
        std::uint32_t player;

        std::memcpy(&magic, buffer, 4);
        std::memcpy(&player, buffer + 4, 4);

        // coop-six wave 3 (T5, the star): whose datagram this is, read in its peer's scope (LinkPeer). A joiner's are all the
        // host's (peer 0); a host's are peer 0's (player 2, as before: a sender the socket does not know is peer 0's too) or a
        // joiner's past player 2, learnt by its first Hello into peer player - 2.
        int from = g_rx_from_peer > 0 ? g_rx_from_peer : 0;

        if (g_link.player == 1 && g_rx_from_peer < 0 && magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello) && StarJoinerAllowed((int) player) &&
            (NetplayMutated("pair_partner_two_only") ? (int) player - 2 : PeerSlotFor((int) player)) > 0) {
            from = NetplayMutated("pair_partner_two_only") ? (int) player - 2 : PeerSlotFor((int) player); // (coop-stayer36b: its own slot)
            g_link.peers[from].player = (int) player;
            std::fprintf(stderr, "netplay: star: player %d is at %s (peer %d)\n", (int) player, NetSocketTakeSenderAs(from), from);
        }
        // coop-six wave 4 (4f): a joiner whose address the lobby already put at its seat's peer (AimSeat: seat s at peer s - 1) is known to the
        // socket before its first link Hello: that Hello names the peer's player all the same (else StarJoinWant read player 0 and queued it)
        if (g_link.player == 1 && from > 0 && from < kNetSocketPeers && magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello) &&
            StarJoinerAllowed((int) player) && g_link.peers[from].player == 0 && from == (int) player - 2) {
            g_link.peers[from].player = (int) player;
            std::fprintf(stderr, "netplay: star: player %d is at peer %d (its address from the lobby)\n", (int) player, from);
        }
        PeerScope scope(from);
        StarJoinDatagram sj_scope(from); // coop-six wave 4 (4f): a star joiner's catch-up words go to its own catch-up

        // coop-lobby: the lobby's own messages (a joiner waiting in the host's lobby hears its table here).
        if (coop::lobby::Receive(magic, buffer, got)) {
            continue;
        }

        // coop-six wave 4 (4g, W4): the host: a worlds progress (or its acknowledgement) from a joiner past player 2, whose worlds layer names
        // itself by its role (player 2: Settings().netplay) where the link names it by its player: taken as that player's (CoopWorldsStarReceive).
        // (coop-mainreds: peer 0 too, since coop-stayer36b2 gives it to a player past 2 apart where player 2 plays elsewhere: player 3's call from
        // apart came by the pair's way, taken as player 2's (test_sixapart's gate call, red since). DC_NETPLAY_MUTATE=peer0_as_player_two
        // (twin): peer 0's by the pair's way, as before.)
        // (coop-stayer36c: and player 2 when it is no pair partner, a seat past another one (player 3 linked first): its worlds words name it 2
        // as its role, its link's player too, so the two-player test let them by to the pair's way and they were dropped there: its presence apart
        // never reached its star row and StarBack never took it back. DC_NETPLAY_MUTATE=pair_left_forgotten (twin): as before.)
        const bool seat_two = LinkPeer().player == 2 && NetplayPairPartner() != 2 && !NetplayMutated("pair_left_forgotten"); // sixlint: player 2 as a seat (above)
        if (g_link.player == 1 && (from > 0 || !NetplayMutated("peer0_as_player_two")) &&
            ((LinkPeer().player >= 3 && (int) player != LinkPeer().player) || (seat_two && from > 0)) &&
            CoopWorldsStarReceive(LinkPeer().player, magic, buffer, got)) {
            LinkPeer().heard_datagrams++;
            continue;
        }

        // coop-six wave 4 (the host-less group, H2): the host: a member's resync pieces go on to the other members, their acknowledgements to the
        // group's leader, under the host's session (the one each linked with); a catch-up's (the host's own join, H5) are this copy's own
        if (g_link.player == 1 && g_link.hostless != 0 && from >= 0 && (g_link.hostless & CopyBit(LinkPeer().player)) != 0 &&
            ((magic == kChunkMagic && got == (int) sizeof(Chunk)) || (magic == kAckMagic && got == (int) sizeof(Ack)))) {
            std::uint32_t tick_word = 0;

            std::memcpy(&tick_word, buffer + 12, 4);
            if ((tick_word & kCatchBit) == 0) {
                const int sender = LinkPeer().player;
                const int lead = NetplayHostlessLeader();

                std::memcpy(buffer + 8, &g_link.session, 4);
                for (int q = 2; q <= coop::kMaxPlayers; q++) {
                    const int kq = PeerOfPlayer(q);
                    const bool to = magic == kChunkMagic ? q != sender : q == lead && q != sender;

                    if (kq >= 0 && to && (g_link.hostless & CopyBit(q)) != 0) {
                        NetSocketSendTo(kq, buffer, (std::size_t) got);
                    }
                }
                LinkPeer().heard_datagrams++;
                continue;
            }
        }
        // coop-six wave 4 (the host-less group, H5): a joiner in it: the host's presence apart (its zone, ready) to the group's leader
        if (g_link.player != 1 && g_link.hostless != 0 && from == 0 && (int) player == 1 && CoopWorldsHostlessReceive(magic, buffer, got)) {
            LinkPeer().heard_datagrams++;
            continue;
        }

        // coop-stayer36b (step 2): the host's pair partner past player 2 (peer 0's, coop-stayer36b1): its worlds layer names itself by its role
        // (player 2) as every joiner's does, and the host's pair layer reads it as that role (PeerPlayer: its presence apart, its characters'
        // word, its progress): heard from peer 0 as player 2's own are (the host never heard it apart and never linked again).
        // DC_NETPLAY_MUTATE=stayer_source_two_only (twin): dropped, as before.
        const bool role_word = g_link.player == 1 && from == 0 && LinkPeer().player >= 3 && LinkPeer().player <= coop::kMaxPlayers &&
                               (int) player == 2 && !NetplayMutated("stayer_source_two_only"); // sixlint: a joiner's worlds role word (2)

        // coop-six wave 2b: a test seat the other copy plays sends its own pads under its own player number (SeatsSend).
        // coop-six wave 3 (T5): and a joiner hears every other joiner's pads from the host (its one peer), relayed.
        const bool relayed = (magic == kMagic || ((magic == kChunkMagic || magic == kAckMagic) && (g_link.hostless & CopyBit((int) player)) != 0)) &&
                             g_link.player != 1 && from == 0 && (int) player >= 2 && (int) player <= coop::kMaxPlayers &&
                             (int) player != g_link.player && !(SeatsOn() && g_seats.owner[player] != 0);
        if ((int) player != LinkPeerPlayer() && !relayed && !role_word && !(magic == kMagic && (int) player >= 3 && (int) player <= coop::kMaxPlayers &&
                                                              SeatsOn() && g_seats.owner[player] != 0 && g_seats.owner[player] != g_link.player)) {
            continue;
        }

        LinkPeer().heard_datagrams++;
        for (int i = 0; i < 8 && StallWatchOn(); i++) {
            if (g_stall_watch.magics[i] == magic || g_stall_watch.magics[i] == 0) {
                g_stall_watch.magics[i] = magic;
                g_stall_watch.magic_count[i]++;
                break;
            }
        }

        // coop-worlds: its own messages ("WWCD"), linked or apart.
        if (CoopWorldsReceive(magic, buffer, got)) {
            continue;
        }

        // coop-partnerlog: the other copy's log lines and its acknowledgements of this one's, linked or apart.
        const auto log_from = std::chrono::steady_clock::now();

        if (PartnerLogReceive(magic, buffer, got)) {
            if (!StallWatchOn()) {
                continue;
            }
            const double log_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - log_from).count();

            g_stall_watch.log_ms += log_ms;
            g_stall_watch.log_most = std::max(g_stall_watch.log_most, log_ms);
            g_stall_watch.log_pieces++;
            continue;
        }

        // coop-joinload: a join's load pieces (the joiner) and their acknowledgements (the host), outside any link's session.
        if (magic == kLoadPieceMagic && got == (int) sizeof(Chunk)) {
            Chunk chunk;
            std::memcpy(&chunk, buffer, sizeof chunk);
            if (chunk.tick == kPreloadBlobTick) {
                PreloadPiece(chunk); // coop-p2boot
            } else {
                JoinLoadPiece(chunk);
            }
            continue;
        }
        if (magic == kLoadAckMagic && got == (int) sizeof(Ack)) {
            Ack ack;
            std::memcpy(&ack, buffer, sizeof ack);
            JoinLoadAck(ack);
            PreloadAck(ack); // coop-p2boot (its own tick word)
            continue;
        }

        // coop-hellosize51 (train 51's x-protocol-refuse red): a Hello of another size is another protocol's (buildid's
        // protocol 16 grew it), so it is kept as far as it reaches, its protocol read, and the link refused as a different
        // version of the link, never dropped unheard (both copies listened on, 0 Hellos). A size that differs with the same
        // protocol says protocol 0 (refused the same way). DC_NETPLAY_MUTATE=hello_size_exact (x-protocol-refuse~hellosize):
        // only an exact size is a Hello, as before.
        const int helloHead = (int) (offsetof(NetplayHello, protocol) + sizeof(std::uint32_t));
        if (magic == kNetplayHelloMagic && got != (int) sizeof(NetplayHello) && got >= helloHead && !NetplayMutated("hello_size_exact")) {
            std::memset(&LinkPeer().peer_hello, 0, sizeof LinkPeer().peer_hello);
            std::memcpy(&LinkPeer().peer_hello, buffer, std::min((std::size_t) got, sizeof LinkPeer().peer_hello));
            // version-scheme: a later version's Hello (the protocol frozen at 28, its layout grown) says its version right after the
            // protocol: kept, so the refusal names it; one of this version with another size is no Hello of ours (protocol 0).
            const bool release_read = got >= (int) (offsetof(NetplayHello, release) + sizeof LinkPeer().peer_hello.release);
            if (LinkPeer().peer_hello.protocol == NetplayHelloProtocol() &&
                (!release_read || std::strncmp(LinkPeer().peer_hello.release, NetplayHelloRelease(), sizeof LinkPeer().peer_hello.release) == 0)) {
                LinkPeer().peer_hello.protocol = 0;
            }
            static int said = 0;
            if (said != got) {
                said = got;
                std::fprintf(stderr, "netplay: a Hello of %d bytes (this protocol's is %d), protocol %u\n", got, (int) sizeof(NetplayHello),
                             (unsigned) LinkPeer().peer_hello.protocol);
            }
            LinkPeer().peer_hello_got = true;
            RememberPeerName(); // coop-areanotice
            LinkPeer().heard_hellos++;
            if (from == 0) { // (a learnt peer 0's address, for Begin's NetSocketAnswerHello; a joiner past it is learnt above)
                NetSocketKeepLinkSender();
            }
            continue;
        }
        // coop-six wave 3 (T10): the host's word to wait (a third copy at a game under way), before any session of a link is asked.
        if (magic == kHostlessOutMagic && got == (int) sizeof(Busy) && g_link.player != 1 && from == 0) {
            Busy word;

            std::memcpy(&word, buffer, sizeof word);
            HostlessOutHeard((int) (word.unused & 15), (std::int64_t) (word.unused >> 4) - 1);
            continue;
        }
        if (magic == kStarWaitMagic && got == (int) sizeof(Busy) && g_link.player != 1 && from == 0) {
            StarWaitHeard();
            continue;
        }
        if (magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello)) {
            // (coop-stayer36b: while linked, peer 0's Hello changing session names whose it is: a catch-up's whole blobs check it)
            if (g_link.up && from == 0 && g_link.player == 1) {
                NetplayHello heard;

                std::memcpy(&heard, buffer, sizeof heard);
                if (heard.session != LinkPeer().peer_hello.session) {
                    std::fprintf(stderr, "netplay: peer 0's Hello session %08x -> %08x while linked (its player %d, the Hello's %u, sender peer %d) [link tick %lld]\n",
                                 LinkPeer().peer_hello.session, heard.session, LinkPeer().player, (unsigned) player, g_rx_from_peer, (long long) g_link.tick);
                }
            }
            std::memcpy(&LinkPeer().peer_hello, buffer, sizeof LinkPeer().peer_hello);
            LinkPeer().peer_hello_got = true;
            RememberPeerName(); // coop-areanotice
            LinkPeer().heard_hellos++;
            if (from == 0) { // (a learnt peer 0's address, for Begin's NetSocketAnswerHello; a joiner past it is learnt above)
                NetSocketKeepLinkSender();
            }
            // coop-six wave 4 (4f): a joiner past player 2 asking to join (the lobby's join-as-load) gets the host's load beside the lockstep;
            // once loaded in, its Hellos link it by the star join (a catch-up, one at a time); else it waits (T10's queue)
            // (the host-less group, H5: the group's leader serving the host's join into its lockstep: this copy takes its state)
            if (g_link.up && g_link.player == 1 && g_link.hostless != 0 && LinkPeer().peer_hello.start_mode == kStarBack &&
                LinkPeer().player == NetplayHostlessLeader()) {
                if (g_link.source != LinkPeer().player) {
                    g_link.source = LinkPeer().player;
                    std::fprintf(stderr, "netplay: star: player %d (the host-less group's leader) serves this copy's join into its group's lockstep: "
                                         "this copy takes its state [link tick %lld]\n",
                                 LinkPeer().player, (long long) g_link.tick);
                }
                continue;
            }
            if (g_link.up && g_link.player == 1 && from > 0 && LinkPeer().peer_hello.start_mode == kJoinAsks) {
                if (!JoinLoadHostAnswers(HelloMake(false))) {
                    StarQueue(from);
                }
            } else if (!StarJoinWant(from)) {
                StarQueue(from);
            }
            continue;
        }

        // Anything else must come from the session this copy linked with.
        std::uint32_t session;

        std::memcpy(&session, buffer + 8, 4);

        // coop-worlds: the other copy's link traffic (its pads, its state) under the session its Hellos give while this copy
        // still listens: it has started the merge's link (NetplayPeerLinking).
        // (coop-catchupdrop: not its Leave: a copy that gave up a catch-up says so under that link's session, its last Hello's)
        if (!g_link.up && session == LinkPeer().peer_hello.session && session != LinkPeer().last_peer_session && magic != kLeaveMagic) {
            // coop-natsplitflake: which of its messages said so, once per session of its, for the logs.
            static std::uint32_t said = 0;

            if (said != session) {
                said = session;
                std::fprintf(stderr, "netplay: the other copy's link traffic heard while listening (magic %08x, %d bytes, session %08x)\n",
                             (unsigned) magic, got, (unsigned) session);
            }
            LinkPeer().peer_linking_at = std::chrono::steady_clock::now();
            LinkPeer().peer_linking_session = session;
        }

        // (the last Hello heard, not one in this pass: Listen clears peer_hello_got each pass, and the host's linking Hellos
        // stop once it has linked, so most of its first pieces come in passes without one)
        if (!g_link.up && LinkPeer().peer_hello.session != 0 && session == LinkPeer().peer_hello.session && session != LinkPeer().last_peer_session &&
            magic == kChunkMagic && got == (int) sizeof(Chunk)) {
            g_prelink_seen++;

            if (!NetplayMutated("pieces_before_link_dropped") && g_prelink_pieces.size() < (std::size_t) kChunks * 2) {
                if (g_prelink_session != session) {
                    g_prelink_pieces.clear();
                    g_prelink_session = session;
                }
                g_prelink_pieces.emplace_back();
                std::memcpy(&g_prelink_pieces.back(), buffer, sizeof(Chunk));
                continue;
            }
        }

        if (!g_link.up && magic == kMagic && LingerAnswers(session)) {
            continue;
        }

        // coop-gatelost: under the session this copy LINKED with (last_peer_session, set as the link came up), not the
        // last Hello's. A copy that went apart at a split takes a new session and Hellos under it at once, and every
        // Hello lands in peer_hello; the copy still playing on to that split took it, and from then dropped the link's own
        // last inputs and Leave as another session's (gatelost2 probe, w-world-next-floor-lostleave on PC-02: 400+ of
        // the leaver's LingerAnswers dropped, peer 66afec3d -> 1be6bab9 at tick 119, then the 5 s wait and a drop
        // instead of the split). DC_NETPLAY_MUTATE=link_takes_last_hello (twin): the last Hello's, as before.
        const std::uint32_t linked = NetplayMutated("link_takes_last_hello") ? LinkPeer().peer_hello.session : LinkPeer().last_peer_session;
        if (!g_link.up || !LinkPeer().peer_hello_got || session != linked) {
            // coop-replayload: a catch-up piece read and dropped says why (his merge's checkpoint lost 31 of its first 32).
            if (magic == kChunkMagic) {
                std::fprintf(stderr, "catchup: a piece dropped unread: link %s, Hello %s, its session %08x, the Hello's %08x [t %lld]\n",
                             g_link.up ? "up" : "down", LinkPeer().peer_hello_got ? "heard" : "not heard", session, LinkPeer().peer_hello.session, LogMs());
            }
            continue;
        }

        LinkPeer().link_heard = true;
        g_catch.heard = std::chrono::steady_clock::now();

        // coop-gatelost (tests): DC_NETPLAY_TEST_DEAF_FROM=F:MS: the other copy's pads from its frame F on, and its Leave,
        // lost on the way for MS ms from the first of them (its last inputs before a split it plays first: the split at 120
        // of w-world-next-floor, F 119, as 10% loss lost them in -harsh's 1 run in 3).
        static const char *const deaf = TestEnv("DC_NETPLAY_TEST_DEAF_FROM");
        static long long         deaf_from = -1;
        static int               deaf_ms = 0;
        static std::chrono::steady_clock::time_point deaf_began{};
        static int               deaf_dropped = 0;

        if (deaf != nullptr && deaf_from < 0 && std::sscanf(deaf, "%lld:%d", &deaf_from, &deaf_ms) != 2) {
            deaf_from = -1;
        }
        if (deaf_from >= 0 && (magic == kMagic || magic == kLeaveMagic)) {
            Packet head{};

            std::memcpy(&head, buffer, std::min<std::size_t>((std::size_t) got, sizeof head));
            const bool tail = magic == kLeaveMagic || (head.entries[0].frame != 0xFFFFFFFFu && (long long) head.entries[0].frame >= deaf_from);
            const auto now = std::chrono::steady_clock::now();

            if (tail && deaf_began == std::chrono::steady_clock::time_point{}) {
                deaf_began = now;
                std::fprintf(stderr, "netplay: test: the other copy's pads from its frame %lld and its Leave are lost for %d ms (at link tick %lld)\n",
                             deaf_from, deaf_ms, (long long) g_link.tick);
            }
            if (tail && now - deaf_began < std::chrono::milliseconds(deaf_ms)) {
                deaf_dropped++;
                continue;
            }
            // Only once the window is over: a packet of older frames inside it (the other copy's resends of what it sent
            // before frame F, NetplayGoApart's rounds among them) passes but must not end it, or the frames from F on
            // that follow it pass too (PC-02 gatelost2: 6 lost, then its blind resend's older packet ended it at tick 119
            // and the twin passed).
            if (deaf_began != std::chrono::steady_clock::time_point{} && deaf_dropped > 0 &&
                now - deaf_began >= std::chrono::milliseconds(deaf_ms)) {
                std::fprintf(stderr, "netplay: test: %d of the other copy's packets were lost; its next heard (link tick %lld)\n", deaf_dropped,
                             (long long) g_link.tick);
                deaf_dropped = 0;
                deaf_from = 1LL << 40; // (once)
            }
        }

        LinkPeer().word_at = std::chrono::steady_clock::now(); // coop-falsedrop: any word of the link's (past the test's deaf window)

        if (magic == kHoldMagic || magic == kHoldReportMagic) { // coop-dropfreeze
            HoldReceive(magic, buffer, got, from);
        } else if (magic == kMagic && got == (int) sizeof(Packet)) {
            Packet packet;
            std::memcpy(&packet, buffer, sizeof packet);
            if (g_link.player == 1) {
                HoldFilter(packet); // coop-dropfreeze: a held player's own pads of its held ticks are not the lockstep's
            }
            if (g_link.player == 1 && PeerOfPlayer((int) packet.player) == from) {
                RelayTick(packet, from); // coop-six wave 3 (T5): a joiner's pads on to the others
            }
            ReceiveTick(packet);
        } else if (magic == kChunkMagic && got == (int) sizeof(Chunk)) {
            Chunk chunk;
            std::memcpy(&chunk, buffer, sizeof chunk);
            ReceiveChunk(chunk);
        } else if (magic == kBusyMagic && got == (int) sizeof(Busy)) {
            LinkPeer().peer_busy_at = std::chrono::steady_clock::now();
            Busy busy;
            std::memcpy(&busy, buffer, sizeof busy);
            LinkPeer().busy_waiting = busy.unused == kBusyWaitingLink; // (coop-talkhold)
        } else if (magic == kLeaveMagic && got == (int) sizeof(Busy)) {
            Busy leave;
            std::memcpy(&leave, buffer, sizeof leave);
            LinkPeer().peer_left = true;
            LinkPeer().peer_left_done = leave.unused == 1;
            LinkPeer().peer_gave_up = leave.unused == kLeaveGaveUp;
            LinkPeer().peer_ended = leave.unused == kLeaveEnded && leave.player == 1; // coop-quittitle: only the host's ends it
            LinkPeer().peer_ending = leave.unused == kLeaveEnding && leave.player == 1; // coop-savelocal
            LinkPeer().peer_apart_at = (leave.unused & kCatchBit) != 0 ? (std::int64_t) (leave.unused & ~kCatchBit) : -1;
        } else if (magic == kPageNeedMagic && got == (int) sizeof(PageNeed)) {
            PageNeed need;
            std::memcpy(&need, buffer, sizeof need);
            const std::uint32_t words = (need.pages + 31) / 32;

            if (SendsState() && g_snap.on && g_snap.page_step == 2 && need.first < words && need.first % kPageNeedWords == 0) {
                if (g_snap.need.size() != words) {
                    g_snap.need.assign(words, 0);
                    g_snap.need_got.assign((words + kPageNeedWords - 1) / kPageNeedWords, false);
                }
                std::memcpy(g_snap.need.data() + need.first, need.words, std::min<std::uint32_t>(kPageNeedWords, words - need.first) * 4);
                g_snap.need_got[need.first / kPageNeedWords] = true;
            }
        } else if (magic == kPageWholeMagic && got == (int) sizeof(Busy)) {
            if (SendsState() && g_snap.on && !g_snap.whole_asked) {
                g_snap.whole_asked = true;
                std::fprintf(stderr, "pagediff: the taker asks for the whole state set\n");
            }
        } else if (magic == kSnapRefusedMagic && got == (int) sizeof(Busy)) {
            if (SendsState() && g_snap.on && !g_snap.refused) {
                g_snap.refused = true;
                std::fprintf(stderr, "catchup: the joiner refused the snapshot\n");
            }
        } else if (magic == kRestartMagic && got == (int) sizeof(Busy)) {
            Busy ask;
            std::memcpy(&ask, buffer, sizeof ask);
            // (an ask from before the last fresh set's apply, still in flight, is that set's: his tick is under its S)
            if (SendsState() && g_catch.active && g_snap.on && g_snap.pads_begun && g_catch.join_tick < 0 && !g_snap.take_due &&
                g_snap.sent >= g_snap.parts && (std::int64_t) ask.unused >= g_catch.restart_tick && !NetplayMutated("no_replay_fallback")) {
                g_catch.restarts++;
                g_snap.take_due = true;
                g_snap.taken = false;
                g_snap.due_at = std::chrono::steady_clock::now();
                g_snap.due_drawn = g_frames_drawn;
                SnapshotTakePrepare(); // jointake: the take's arena test and room ahead, off the game thread
                g_snap.parts = g_snap.sent = 0;
                g_snap.mark = kSnapMark;
                g_snap.page_step = 0;
                g_snap.raw.reset(); // (coop-offthread: a shared set; this copy lets go of it)
                g_snap.need.clear();
                g_snap.need_got.clear();
                g_snap.whole_asked = false;
                g_snap.job.reset(); // (cand57: a page job of the last set still on its thread lets go; offthread's SnapJob)
                std::fprintf(stderr, "catchup: player %u's replay is not gaining (his tick %u, this copy's %lld): a fresh state set (fallback %d) [t %lld]\n",
                             ask.player, ask.unused, (long long) g_link.tick, g_catch.restarts, LogMs());
            }
        } else if (magic == kCaughtMagic && got == (int) sizeof(Busy)) {
            Busy caught;
            std::memcpy(&caught, buffer, sizeof caught);
            g_catch.caught = std::max(g_catch.caught, (std::int64_t) caught.unused);
        } else if (magic == kEntranceShownMagic && got == (int) sizeof(Busy)) { // coop-b4arrive
            Busy shown;
            std::memcpy(&shown, buffer, sizeof shown);
            if (g_catch.entrance_shown != (int) shown.unused) {
                std::fprintf(stderr, "catchup: player %u's own arrival showed %u record ticks before the state set landed\n", shown.player, shown.unused);
            }
            g_catch.entrance_shown = (int) shown.unused;
        } else if (magic == kAckMagic && got == (int) sizeof(Ack)) {
            Ack ack;
            std::memcpy(&ack, buffer, sizeof ack);
            ReceiveAck(ack);
        }
    }
}
} // namespace
