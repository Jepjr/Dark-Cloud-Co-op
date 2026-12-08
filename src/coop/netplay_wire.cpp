// netplay_wire.cpp: the tick packets: seats and copies, Send, the acks and slack, Receive and ReceivePass.
// (R0, Jep 11-26: out of netplay.cpp, no behaviour change.)
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

namespace {
void SlackSay(Packet &packet); // coop-inputdelay2 (below, beside ReceiveTick)
} // namespace
namespace netplay_internal {
Seats g_seats;
COOP_LOCAL(g_seats, "this copy's link: its wire, acks and relays (transport)");
} // namespace netplay_internal
namespace {

void SeatsRead() {
    COOP_LOCAL_FN(test) static bool read = false;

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
        const int         seat = eq == std::string::npos ? 0 : TestSeatOf(std::atoi(entry.substr(0, eq).c_str())); // (coop-seat3r2: at this run's seats)
        // coop-a3-moonseat (same rules): a seat is any player no copy plays: player 2 too when the seat swap leaves it free
        // (DC_NETPLAY_TEST_SEAT=3..6: the joiner plays that player, nobody player 2), a pair partner past 2 with player 2 a seat behind it.
        if (seat < (TestEnvInt("DC_NETPLAY_TEST_SEAT", 0) >= 3 ? 2 : 3) || seat > coop::kMaxPlayers) {
            continue;
        }
        const std::string value = entry.substr(eq + 1);
        if (!value.empty() && value[0] >= '1' && value[0] <= '6' && value.size() == 1) {
            g_seats.owner[seat] = TestSeatOf(value[0] - '0');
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

        for (int s = 2; s <= coop::kMaxPlayers; s++) { // (2: a seat only under the seat swap)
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
    COOP_LOCAL_FN(test) static int           start_seat = 0, start_frame = -1;
    COOP_LOCAL_FN(test) static std::uint16_t start_button = kInputStart;
    if (COOP_LOCAL_FN(test) static bool read = false; !read) {
        read = true;
        if (const char *at = TestEnv("DC_COOP_TEST_SEAT_START"); at != nullptr) {
            std::sscanf(at, "%d:%d", &start_seat, &start_frame);
            start_seat = TestSeatOf(start_seat); // (coop-seat3r2: at this run's seats)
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
    for (int s = 2; s <= coop::kMaxPlayers; s++) { // (2: a seat only under the seat swap)
        if (g_seats.owner[s] == g_link.player.n()) {
            Slot &slot = g_seats.ring[s][at % kRing];

            slot.frame = at;
            slot.pad = SeatPad(s, at);
            // coop-six6reds (test_six6's cave opening, red since coop-hookpads): a test's ready answer is pressed on the pad of the player it
            // answers for by the copy that makes that pad; a test seat's is made here (SeatPad), and no copy pressed it: players 3-6 in a seats
            // test never answered, the story start's box waited on them, and the host's Cross took CANCEL. DC_NETPLAY_MUTATE=seat_answer_none
            // (twin): no press on a seat's pad, as before.
            if (!NetplayMutated("seat_answer_none")) {
                slot.pad.buttons |= CoopWorldsTestAnswerPress(s);
            }            slot.command = NetCommand{};
        }
    }
}

// Whether every seat the other copy plays has its pad for tick.
bool SeatsHave(std::int64_t tick) {
    if (!SeatsOn()) {
        return true;
    }
    for (int s = 2; s <= coop::kMaxPlayers; s++) { // (2: a seat only under the seat swap)
        if (g_seats.owner[s] != 0 && g_seats.owner[s] != g_link.player.n() && g_seats.ring[s][tick % kRing].frame != tick) {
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

    for (int s = 2; s <= coop::kMaxPlayers; s++) { // (2: a seat only under the seat swap)
        if (g_seats.owner[s] == 0) {
            continue;
        }
        const Slot &slot = g_seats.ring[s][tick % kRing];
        // DC_NETPLAY_MUTATE=seats_unheard (the seats test's twin): the other copy's seats taken at rest, as no seat was carried.
        const bool  unheard = g_seats.owner[s] != g_link.player.n() && NetplayMutated("seats_unheard");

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

    for (const coop::PlayerNum p : coop::Joiners()) {
        if (!(StarCopiesAt(g_link.tick))) {
            break;
        }
        if (p.n() != partner && (CopiesAt(g_link.tick) & CopyBit(p)) != 0) {
            h = h * 31u + (std::uint32_t) (p.n() + 100);
            h = h * 31u + g_link.synced[p.slot()].buttons;
            h = h * 31u + g_link.synced[p.slot()].left_x;
            h = h * 31u + g_link.synced[p.slot()].left_y;
        }
    }
    // (players 3-6 as ever, then player 2 when it is a seat (the seat swap's): a sum without it as before)
    static constexpr int kOrder[] = {3, 4, 5, 6, 2};

    for (const int s : kOrder) {
        if (!SeatsOn() || (s == 2 && g_seats.owner[2] == 0)) {
            break;
        }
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

// coop-starfirstlink: the host of a star, whose wait for its joiners' ticks is StarWaitStep's, each joiner by itself. A star's
// joiner waits on its one peer, the host, as a pair's joiner does: the host's leave and its new session (its side of the link
// closed) end its link. Before, the tick wait read StarCopies() alone and a joiner never acted on either: player 2's copy, its
// host gone at the first link, said "its side of the link closed: gone" 43,000 times and played no further. DC_NETPLAY_MUTATE=
// star_joiner_never_gone (twin): as before.
// coop-zg-freeze: and a host with one player beside him who relays a group in another place: that player's Leave or drop closed his link, and the
// group stood for good. DC_NETPLAY_MUTATE=relay_ends_with_partner (twin): as before.
bool StarHostWaits() {
    if (NetplayPairStar() && g_link.player.host() && g_link.hostless != 0 && !NetplayMutated("relay_ends_with_partner")) {
        return true;
    }
    return StarCopies() && (g_link.player.host() || NetplayMutated("star_joiner_never_gone"));
}

// Player p's pads as this copy holds them: its own ring for this copy's player; the host's peers' remote rings; a joiner's host
// from its one peer, every other joiner from the relayed ring.
const Slot &PadSlot(coop::PlayerNum player, std::int64_t tick) {
    if (g_link.player == player) {
        return g_link.local[tick % kRing];
    }
    if (g_link.player.host()) {
        const int k = PeerOfPlayer(player);

        return g_link.peers[k < 0 ? 0 : k].remote[tick % kRing];
    }
    return player == coop::kHost ? g_link.peers[0].remote[tick % kRing] : g_link.relayed[player.slot()][tick % kRing];
}

// coop-six wave 3 (T11): the host: the slowest round trip of the joiners in the lockstep but peer `but` (-1: every one); -1: none measured.
double StarSlowestRtt(int but) {
    double slowest = -1.0;

    for (const coop::PlayerNum p : coop::Joiners()) {
        if (!(g_link.player.host())) {
            break;
        }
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

    for (const coop::PlayerNum p : coop::Players()) {
        // (coop-six 4f: a joiner not yet live is at rest by agreement; coop-dropfreeze: or held)
        if (g_link.player != p && (copies & CopyBit(p)) != 0 && tick >= g_link.live_from[p.slot()] && PadSlot(p, tick).frame != tick && !HostHolds(p, tick) &&
            !(g_link.leaver_rest[p.slot()] > 0 && tick == g_link.leaver_rest[p.slot()])) { // (coop-gatedesync: a split's leaver at rest)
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

    for (const coop::PlayerNum p : coop::Players()) {
        if (!(lead == 0)) {
            break;
        }
        lead = (copies & CopyBit(p)) != 0 ? p.n() : 0;
    }
    for (const coop::PlayerNum p : coop::Players()) {
        const bool linked = p == g_link.player || PeerOfPlayer(p) >= 0;

        out[p.slot()] = (std::uint8_t) ((copies & CopyBit(p)) != 0 ? lead : linked ? p.n() : 0);
    }
    // (the host-less group, H1: its joiners one group, led by its lowest player)
    // (coop-zonegroups: each such group its own)
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (const std::uint8_t group = HostlessGroupOf(p); group != 0) {
            out[p.slot()] = (std::uint8_t) HostlessLowest(group);
        }
    }
    // (a test seat, wave 2b: its player plays on its owner's copy, so in its owner's group)
    for (const coop::PlayerNum p : coop::Players()) {
        if (!(SeatsOn())) {
            break;
        }
        if (g_seats.owner[p.n()] >= 1 && g_seats.owner[p.n()] <= coop::kMaxPlayers) { // (the seats' table, by player number)
            out[p.slot()] = out[g_seats.owner[p.n()] - 1];
        }
    }
}
} // namespace netplay_internal
namespace {

std::string GroupsText(const std::uint8_t group_of[coop::kMaxPlayers]) {
    std::string out;

    for (const coop::PlayerNum lead : coop::Players()) {
        std::string members;

        for (int p = 1; p <= coop::kMaxPlayers; p++) {
            if (group_of[p - 1] == lead.n()) {
                members += (members.empty() ? "" : " ") + std::to_string(p);
            }
        }
        if (!members.empty()) {
            out += (out.empty() ? "" : "; ") + std::string("led by ") + std::to_string(lead.n()) + ": " + members;
        }
    }
    return out.empty() ? "none" : out;
}
} // namespace
namespace netplay_internal {

std::string GroupsTextOf(const std::uint8_t group_of[coop::kMaxPlayers]) {
    return GroupsText(group_of);
}

// The group table becomes group_of, said once a change ("netplay: groups: ...").
void GroupsSet(const std::uint8_t group_of[coop::kMaxPlayers], const char *whose) {
    if (std::memcmp(g_link.group_of, group_of, sizeof g_link.group_of) == 0) {
        return;
    }
    std::memcpy(g_link.group_of, group_of, sizeof g_link.group_of);
    std::fprintf(stderr, "netplay: groups: %s (%s); this copy (player %d) %s [link tick %lld]\n", GroupsText(g_link.group_of).c_str(), whose,
                 g_link.player.n(), Leads() ? "leads its group" : "is led by its group's leader", (long long) g_link.tick);
}
} // namespace netplay_internal
namespace {

} // namespace
namespace {

} // namespace
namespace netplay_internal {

// At each tick's start: a set due from this tick on becomes the set.
void CopiesCommit(std::int64_t tick) {
    // (coop-six wave 4, the host-less group: an orderly leave heard ahead, its tick passed)
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (!(g_link.hostless != 0)) {
            break;
        }
        if (g_hostless_out_at[p.slot()] >= 0 && tick > g_hostless_out_at[p.slot()]) {
            g_hostless_out_at[p.slot()] = -1;
            HostlessOutHeard(p, -1);
        }
    }
    // (test hook, DC_NETPLAY_TEST_HOSTLESS_OUT=P:N: the host's word that player P quit the host-less group (no split of its own), heard on
    // this copy N ticks after its group began. Two copies given different N hear one quit on different ticks, as a word that overtook the
    // leaver's last relayed frames to one member would: the twin hostless_out_by_arrival's row, test_groups)
    if (static const char *out = TestEnv("DC_NETPLAY_TEST_HOSTLESS_OUT"); out != nullptr) {
        COOP_LOCAL_FN(test) static std::int64_t began = -1;
        COOP_LOCAL_FN(test) static bool         done = false;
        int                 p = 0;
        int                 n = 0;

        if (g_link.hostless == 0) {
            began = -1;
        } else if (began < 0) {
            began = tick;
        }
        if (!done && began >= 0 && std::sscanf(out, "%d:%d", &p, &n) == 2 && tick == began + n && (p = TestSeatOf(p)) > 0) {
            done = true;
            std::fprintf(stderr, "netplay: test: the host's word that player %d quit the host-less group, heard at tick %lld\n", p, (long long) tick);
            HostlessOutHeard(coop::PlayerFromWire(p), -1);
        }
    }
    // (tests, DC_NETPLAY_TEST_COPIES_LINE=1: each change of this copy's set for the tick it plays, from its first lockstep tick)
    if (static const bool copies_line = TestEnvOn("DC_NETPLAY_TEST_COPIES_LINE"); copies_line) {
        COOP_LOCAL_FN(test) static int said = -1;

        if (said != (int) CopiesAt(tick)) {
            said = (int) CopiesAt(tick);
            std::fprintf(stderr, "netplay: test: the copies at tick %lld: %02x\n", (long long) tick, (unsigned) said);
        }
    }
    // (the host-less group, H5: player 1 back in the lockstep ends it, on every copy on that tick)
    if (g_link.hostless != 0 && MembersNextFrom() >= 0 && tick >= MembersNextFrom() && (MembersNext() & CopyBit(coop::kHost)) != 0 &&
        (MembersNext() & g_link.hostless) != 0) {
        std::fprintf(stderr, "netplay: star: tick %lld: player 1 is back in the lockstep: the host-less group (%02x) ends\n", (long long) tick,
                     (unsigned) g_link.hostless);
        g_link.hostless = 0;
        g_link.source = coop::kHost; // (the host's again, on every copy: the leader's while it served the join, H5)
        // (the host merges at J + 1, as a pair's catch-up ends in a worlds merge: J and J + 1 are not compared, on every copy of the group;
        // DC_NETPLAY_MUTATE=hostless_join_compared (twin): compared)
        if (!NetplayMutated("hostless_join_compared")) {
            g_link.joined_at = tick;
            std::fprintf(stderr, "netplay: star: the host's join at tick %lld ends in its worlds merge: J and J+1 not compared\n", (long long) tick);
        }
    }
    if (MembersNextFrom() >= 0 && tick >= MembersNextFrom()) {
        std::fprintf(stderr, "netplay: star: tick %lld: the lockstep's copies %02x -> %02x\n", (long long) tick, (unsigned) MembersNow(),
                     (unsigned) MembersNext());
        CopiesSet(MembersNext(), MembersNextFrom());
    }
}
} // namespace netplay_internal
namespace {

// coop-zonegroups: the host: a joiner's word of the copies its lockstep plays with (its tick packets): in a group without player 1, the group
// it is in now (one of them leaving, or taken in, changes it on their own tick, which the host does not play).
void HostlessSaid(coop::MaybePlayer player, std::uint8_t copies) {
    if (!player.joiner()) {
        return;
    }
    std::uint8_t linked = CopyBit(coop::kHost); // coop-badpackets: only players this copy links

    for (const Peer &peer : g_link.peers) {
        linked |= peer.player.has() ? CopyBit(peer.player.get()) : 0;
    }
    copies &= linked;
    g_link.said_copies[player.get().slot()] = copies;
    MeetStranded(player.get(), copies);
    if ((g_link.hostless & CopyBit(player)) != 0 && (copies & CopyBit(coop::kHost)) == 0 && g_link.zone_group[player.get().slot()] != copies) {
        std::fprintf(stderr, "netplay: star: %02x's group is %02x now, its own word [link tick %lld]\n", (unsigned) CopyBit(player), (unsigned) copies, (long long) g_link.tick);
        g_link.zone_group[player.get().slot()] = copies;
    }
}

// coop-badpackets: whether a pad of that frame has a place in the rings: none far from the tick takes the slot of one not played yet. (A copy
// catching up or held counts its ticks apart from the ones that come: any frame, as the rings are refilled when it is there. So does a player
// of another group, whose pads player 1's copy hears and relays: none of its ring's pads is played here.)
bool FrameFits(std::uint32_t frame, coop::MaybePlayer from) {
    const std::uint8_t here = MembersNowAndNext();

    if (frame == kNone || g_catch.active || g_link.awaiting_sync || g_held.in || (here != 0 && from.has() && (here & CopyBit(from)) == 0)) {
        return frame != kNone;
    }
    if ((std::int64_t) frame >= g_link.tick + kRing) { // (a late copy of an old pad is dropped without a word; none comes from that far ahead)
        if (!HostHasBehind()) { // (coop-holdwake: a copy that stood 8.5 s reads them as it wakes; the host's hold brings it those ticks)
            coop::WireRefused("a pad", sizeof(Entry), "ticks ahead", (std::int64_t) frame - g_link.tick);
        }
        return false;
    }
    return (std::int64_t) frame + kRing / 2 >= g_link.tick;
}

// A joiner: another joiner's tick packet, relayed by the host, fills that player's ring (true); false for one that is not.
bool RelayedReceive(const Packet &packet) {
    const int p = (int) packet.player;

    if (g_link.player.host() || p == 1 || p == g_link.player.n() || p < 1 || p > coop::kMaxPlayers || (SeatsOn() && g_seats.owner[p] != 0)) {
        return false;
    }
    const coop::MaybePlayer from = coop::PlayerFromWire(p);

    if (COOP_LOCAL_FN(log) static int said = 0; (said & CopyBit(from)) == 0) {
        said |= CopyBit(from);
        std::fprintf(stderr, "netplay: star: player %d's pads come relayed by the host (first frame %u) [link tick %lld]\n", p, packet.entries[0].frame,
                     (long long) g_link.tick);
    }
    for (const Entry &entry : packet.entries) {
        if (!FrameFits(entry.frame, from)) {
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
    // (R1 step 3: the host-less group's changes of its copies are its leader's commands, kCmdMembers, in its relayed pads: no word here)
    // (the host-less group, H2: its leader's resync tick, relayed, as a joiner takes the host's)
    if ((g_link.hostless & CopyBit(coop::PlayerFromWire(p))) != 0 && p == NetplayHostlessLeader() && !Leads() && packet.resync_tick != kNone &&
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
    if (const coop::MaybePlayer sent_by = coop::PlayerFromWire(p); (g_link.hostless & CopyBit(sent_by)) != 0 && (g_link.hostless & CopyBit(g_link.player)) != 0 &&
        packet.checksum_frame != kNone && !NetplayMutated("hostless_uncompared")) {
        CompareChecksum(packet.checksum_frame, packet.checksum, sent_by);
    }
    return true;
}

// coop-six wave 4 (4d): the players a joiner's tick packet goes on to: the other joiners in the sender's group (the host's group
// table, Send's: the set due next counted in), never the host's own copy (it plays its group's pads itself, or none of another
// group's), never a copy alone in its group (a joiner waiting in T10's queue). Bit player - 1. DC_NETPLAY_MUTATE=relay_all
// (the 4d test's twin): every joiner the host links, whatever its group.
std::uint8_t RelayTargets(coop::PlayerNum sender) {
    const int    lead = (int) g_link.group_of[sender.slot()];
    const bool   all = NetplayMutated("relay_all");
    std::uint8_t to = 0;

    for (const coop::PlayerNum p : coop::Joiners()) {
        // (coop-zonegroups: and one whose own lockstep still plays the sender: it has yet to play the split the sender has made; none that is alone,
        // whose last word was from before its own split: it answered each packet with its last inputs, LingerAnswers, for good)
        // DC_NETPLAY_MUTATE=relay_to_alone (twin)
        const bool alone = (g_link.star_left & ~g_link.hostless & CopyBit(p)) != 0 && !NetplayMutated("relay_to_alone");

        if (p != sender && PeerOfPlayer(p) >= 0 &&
            (all || (lead != 0 && (int) g_link.group_of[p.slot()] == lead) || (HostlessGroupOf(g_link.served_by[p.slot()]) & CopyBit(sender)) != 0 ||
             (HostlessGroupOf(g_link.served_by[sender.slot()]) & CopyBit(p)) != 0 || (!alone && (g_link.said_copies[p.slot()] & CopyBit(sender)) != 0))) {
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
// coop-relaythread (v0.4 design part 6, step 6.2; Jep 12-05, before v0.3): the relay runs on the socket reader's thread (netplay_socket.cpp),
// by a RelayPlan the game thread publishes after each Receive: who each sender's packets go to, the hold view, the sessions and the peer
// table's generation. A group elsewhere gets its pads as they come, whatever this copy's game thread does (his house or town load: 42-99 ms of
// HubUnderLoadWork passes inside it, the 3p town row). A plan one Receive stale relays to who was in the group then: the receivers drop other
// groups' ticks by session and members, as they always have. A swap or forget of a peer bumps the table's generation: a plan of another is
// not used (the packet waits for the next plan, its frames resent in the next packets). DC_NETPLAY_MUTATE=relay_on_game_thread (twin):
// relayed from Receive on the game thread, as before.
struct RelayPlan {
    bool          on = false;
    std::uint32_t peer_gen = 0;
    std::uint32_t session = 0;
    coop::MaybePlayer peer_player[kNetSocketPeers] = {}; // (each peer's player, none unknown)
    bool          peer_linked[kNetSocketPeers] = {};
    std::uint32_t peer_session[kNetSocketPeers] = {};    // (the session the link took with it: ReceivePass's check)
    int           peer_of[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
    std::uint8_t  to[coop::kMaxPlayers] = {};
    bool          host_in[coop::kMaxPlayers] = {};
    HoldView      holds[coop::kMaxPlayers];
};
std::mutex                       g_plan_lock;
COOP_LOCAL(g_plan_lock, "this copy's link: its wire, acks and relays (transport)");
std::shared_ptr<const RelayPlan> g_plan;
COOP_LOCAL(g_plan, "this copy's link: its wire, acks and relays (transport)");
std::atomic<std::int64_t>        g_reader_newest[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // (the reader's relayed frames, folded in at Receive)
COOP_LOCAL(g_reader_newest, "this copy's link: its wire, acks and relays (transport)");

RelayPlan RelayPlanNow() {
    RelayPlan plan;

    plan.on = g_link.player.host() && g_link.up && !g_link.dead && !NetplayMutated("star_no_relay");
    plan.peer_gen = NetSocketPeerGeneration();
    plan.session = g_link.session;
    if (!plan.on) {
        return plan;
    }
    for (int k = 0; k < kNetSocketPeers; k++) {
        const Peer &peer = g_link.peers[k];

        plan.peer_player[k] = peer.player;
        plan.peer_linked[k] = peer.peer_hello_got;
        plan.peer_session[k] = NetplayMutated("link_takes_last_hello") ? peer.peer_hello.session : peer.last_peer_session;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        plan.peer_of[p.slot()] = PeerOfPlayer(p);
        plan.to[p.slot()] = RelayTargets(p);
        plan.host_in[p.slot()] = g_link.group_of[0] != 0 && g_link.group_of[0] == g_link.group_of[p.slot()];
    }
    HoldViewsNow(plan.holds);
    return plan;
}

// The relay of one tick packet from peer from_peer by plan: false when the plan does not take it as a joiner's own (not relayed).
// On the socket reader's thread (or the game thread under the twin): it reads the plan and sends, nothing else.
bool RelayBy(const RelayPlan &plan, Packet packet, int from_peer) {
    const coop::MaybePlayer said_by = coop::PlayerFromWire((int) packet.player);

    if (!plan.on || from_peer < 0 || from_peer >= kNetSocketPeers || !said_by.joiner() || plan.peer_player[from_peer] != said_by ||
        !plan.peer_linked[from_peer] || packet.session != plan.peer_session[from_peer] || plan.peer_of[said_by.get().slot()] != from_peer) {
        return false;
    }
    HoldFilterBy(plan.holds, packet); // (as ReceivePass filters it for the lockstep: a held player's pads of its hold go on as none)
    for (const Entry &entry : packet.entries) { // (R1 step 3: each sender's newest frame gone on, HostlessWatch's out tick)
        std::int64_t was = g_reader_newest[said_by.get().slot()].load();

        while (entry.frame != kNone && (std::int64_t) entry.frame > was && !g_reader_newest[said_by.get().slot()].compare_exchange_weak(was, (std::int64_t) entry.frame)) {
        }
    }
    const std::uint8_t to = plan.to[said_by.get().slot()];

    if (to == 0) {
        return true;
    }
    Packet out = packet;

    out.session = plan.session;
    if (plan.host_in[said_by.get().slot()]) {
        out.checksum_frame = kNone; // (the host compares each joiner's sum itself)
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        const int k = plan.peer_of[p.slot()];

        if (k >= 0 && k != from_peer && (to & CopyBit(p)) != 0) {
            NetSocketSendTo(k, &out, sizeof out);
        }
    }
    return true;
}

// The socket reader's look at each datagram (NetSocketSetRelay).
int RelayOnReader(const void *data, int size, int from_peer, std::uint32_t peer_gen) {
    std::uint32_t magic = 0;

    if (size < 12) {
        return kNetRxUrgent;
    }
    std::memcpy(&magic, data, 4);
    if (magic == kBusyMagic && size == (int) sizeof(Busy)) {
        return kNetRxLater; // (a keepalive: its stamp at the next tick)
    }
    if (magic != kMagic || size != (int) sizeof(Packet) || NetplayMutated("relay_on_game_thread")) {
        return kNetRxUrgent;
    }
    std::shared_ptr<const RelayPlan> plan;
    {
        std::lock_guard<std::mutex> hold(g_plan_lock);
        plan = g_plan;
    }
    if (plan == nullptr || plan->peer_gen != peer_gen) {
        return kNetRxUrgent; // (no plan yet, or one made against another peer table: the game thread's next plan)
    }
    Packet packet;

    std::memcpy(&packet, data, sizeof packet);
    return RelayBy(*plan, packet, from_peer) ? kNetRxLater : kNetRxUrgent;
}

} // namespace
namespace netplay_internal {
std::int64_t g_relayed_newest[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // (the host: each sender's newest frame relayed)
COOP_LOCAL(g_relayed_newest, "this copy's link: its wire, acks and relays (transport)");

void RelayNewestReset() {
    for (int i = 0; i < coop::kMaxPlayers; i++) {
        g_relayed_newest[i] = -1;
        g_reader_newest[i] = -1;
    }
}

// The game thread, after each Receive: the plan the reader relays by, and the said line when who a player's packets go to changes.
void RelayPlanPublish() {
    COOP_LOCAL_FN(own) static bool set = false;

    if (!set) {
        set = true;
        NetSocketSetRelay(RelayOnReader);
    }
    auto plan = std::make_shared<RelayPlan>(RelayPlanNow());

    if (plan->on) {
        COOP_LOCAL_FN(log) static int said[coop::kMaxPlayers] = {}; // (who to and its group's leader: the host-less group's relay said too, H1)

        for (const coop::PlayerNum p : coop::Joiners()) {
            const std::uint8_t to = plan->to[p.slot()];

            if (plan->peer_of[p.slot()] < 0 || said[p.slot()] == (to | g_link.group_of[p.slot()] << 8)) {
                continue; // (a pair's player 2, relayed to no one: never said)
            }
            said[p.slot()] = to | g_link.group_of[p.slot()] << 8;
            const int   sender = p.n(); // (the wire's number, for the line)
            std::string players;

            for (const coop::PlayerNum q : coop::Joiners()) {
                players += (to & CopyBit(q)) != 0 ? (players.empty() ? "" : " ") + std::to_string(q.n()) : "";
            }
            std::fprintf(stderr, "netplay: star: relay: player %d's packets go to %s (its group led by %d) [link tick %lld]\n", sender,
                         players.empty() ? "no one" : ("players " + players).c_str(), (int) g_link.group_of[p.slot()], (long long) g_link.tick);
        }
    }
    std::lock_guard<std::mutex> hold(g_plan_lock);
    g_plan = std::move(plan);
}

// The game thread, at each Receive: the frames the reader relayed, into g_relayed_newest; a host-less group's held players' rest
// (HostlessHeldRest) as one of its members' newer frames went on (the reader touches no game state).
void RelayNewestFold() {
    bool hostless_on = false;

    for (const coop::PlayerNum p : coop::Joiners()) {
        const std::int64_t newest = g_reader_newest[p.slot()].load();

        if (newest > g_relayed_newest[p.slot()]) {
            g_relayed_newest[p.slot()] = newest;
            hostless_on = hostless_on || (g_link.hostless & CopyBit(p)) != 0;
        }
    }
    if (hostless_on && g_link.player.host()) {
        HostlessHeldRest(); // coop-pt33dun: a held player left in the group, its rest to the frame the group reached (netplay_hold.cpp)
    }
}
} // namespace netplay_internal
namespace {

// Send's: one packet per seat this copy plays, its player the seat, the last kResend frames up to newest.
void SeatsSend(const Packet &base, std::int64_t newest) {
    if (!SeatsOn()) {
        return;
    }
    for (int s = 2; s <= coop::kMaxPlayers; s++) { // (2: a seat only under the seat swap)
        if (g_seats.owner[s] != g_link.player.n()) {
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
        if (COOP_LOCAL_FN(log) static bool said = false; !said) {
            said = true;
            std::fprintf(stderr, "seats: first packet of seat %d sent (frames to %lld)\n", s, (long long) newest);
        }
    }
}

// ReceiveTick's: a packet of a seat the other copy plays fills that seat's ring and nothing else (true); else false.
bool SeatsReceive(const Packet &packet) {
    const int s = (int) packet.player;

    // coop-a3-moonseat: a packet of a player no test seat is (owner 0) is that player's own, not a seat's: the seat swap's joiner at 3
    // sends under its own number, and the host dropped every one of them here as "a seat no copy plays" (both copies then waited on a pad
    // for good). DC_NETPLAY_MUTATE=seats_drop_unlisted (twin): dropped, as before.
    if (s < 2 || s > coop::kMaxPlayers || !SeatsOn() || (g_seats.owner[s] == 0 && !NetplayMutated("seats_drop_unlisted"))) {
        return false;
    }
    if (g_seats.owner[s] == 0 || g_seats.owner[s] == g_link.player.n()) {
        return true; // (not one this copy waits for: dropped)
    }
    if (COOP_LOCAL_FN(log) static bool said = false; !said) {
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
namespace {

// coop-delayrise (12-04, a 10% loss link: 39-52 ticks a second): a copy's slow tick (a load) is no round trip, and only that copy knows it had
// one. The reader took any gap of kRttStallMs between the packets that CAME for one, and on a link that loses or delays packets they come so
// all the time: each gap put its round-trip samples and trips off for kRttQuietMs, so its input delay stayed where it was (2 ticks) and every
// pad came late, for everyone. Each tick packet says what is left of its sender's own quiet instead (a copy that waits sends every 20 ms).
// DC_NETPLAY_MUTATE=quiet_by_gap (twin): by the gaps between the packets that came, as before.
void QuietSay(Packet &packet) {
    Peer &peer = LinkPeer();

    if (peer.sent_ms != 0 && packet.send_ms - peer.sent_ms > (std::uint32_t) RttStallMs()) {
        peer.slow_ms = packet.send_ms;
    }
    peer.sent_ms = packet.send_ms;

    const std::uint32_t since = packet.send_ms - peer.slow_ms;

    packet.quiet_ms = (std::uint16_t) (peer.slow_ms != 0 && since < (std::uint32_t) kRttQuietMs ? kRttQuietMs - since : 0);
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
    packet.player = (std::uint32_t) g_link.player.n();
    packet.session = g_link.session;
    packet.checksum_frame = (std::uint32_t) g_link.last_checksum_frame;
    packet.checksum = g_link.last_checksum;
    packet.resync_tick = Leads() && g_link.resync_tick >= 0 ? (std::uint32_t) g_link.resync_tick : kNone;
    // (R1 step 3: no word on the lockstep's copies or each player's first own tick in a tick packet: both are the schedule's, changed by
    // the source's command kCmdMembers on its tick or by the step itself, the same on every copy and in a joiner's replay)
    packet.link_copies = g_link.player.host() && MembersSince() == 0 && !NetplayMutated("link_copies_unsaid") ? MembersNow() : 0;
    if (!g_link.player.host() && NetplayPairStar()) {
        packet.link_copies = MembersNowAndNext(); // (coop-zonegroups: whom its lockstep plays, for the host's relay and his groups)
    }
    // coop-six wave 4 (4b): the link's group table (the relays, the group's leader), as the copy set makes it, the set due next once one
    // is due. R1 step 5 (Jep 11-26): every copy makes its own from its schedule (alike on every copy: changed only on a tick, by a command
    // or the step), no longer the host's word in its tick packets, taken as they came. DC_NETPLAY_MUTATE=groups_unsaid (twin, re-pointed):
    // a copy other than the host makes none (its link's start's table stays).
    if (g_link.player.host() || !NetplayMutated("groups_unsaid")) {
        std::uint8_t made[coop::kMaxPlayers];

        GroupsMake(MembersLatest(), made);
        GroupsSet(made, "made from the schedule");
        if (!g_link.groups_heard) {
            g_link.groups_heard = true;
            std::fprintf(stderr, "netplay: groups: this copy's table made from its schedule: %s; this copy (player %d) %s [link tick %lld]\n",
                         GroupsTextOf(g_link.group_of).c_str(), g_link.player.n(), Leads() ? "leads its group" : "is led by its group's leader",
                         (long long) g_link.tick);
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
    QuietSay(packet);
    packet.relay_rtt_ms = (std::uint16_t) std::clamp(StarSlowestRtt(LinkSocketPeer()), 0.0, 65535.0); // coop-six wave 3 (T11)
    SlackSay(packet); // coop-inputdelay2
    packet.have = HostHave(LinkPeer().player); // coop-holdwake
    packet.silence_ms = g_link.player.host() ? (std::uint16_t) SilenceHoldMs() : 0; // coop-silencehold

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
    const bool peer0_out = g_link.player.host() && g_link.cur_peer == 0 && (StarCopies() || g_link.hostless != 0) && g_link.peers[0].player.joiner() &&
                           (MembersNowAndNext() & CopyBit(g_link.peers[0].player)) == 0 &&
                           !NetplayMutated("star_rejoin_off");

    // coop-sixstall (six back to Norune: players 2 and 3 stood for good): the host's probe of a quiet player (LinkedCheckIn, in that player's scope)
    // said his link's Hello to one that plays apart from him, two that were to meet among them: player 3 linked with him on it, alone, and player 2
    // waited for player 3. A link's Hello is for his own lockstep's players; one meeting another hears none of his ticks either (MeetHello speaks to it).
    // DC_NETPLAY_MUTATE=probe_says_link (twin): said, as before.
    const bool elsewhere = g_link.player.host() && g_link.cur_peer > 0 && LinkPeer().player.joiner() && (MembersNowAndNext() & CopyBit(LinkPeer().player)) == 0 &&
                           !NetplayMutated("probe_says_link");

    if (!peer0_out && !(elsewhere && (NetplayMeeting() & CopyBit(LinkPeer().player)) != 0)) {
        LinkSend(&packet, sizeof packet);
    }
    SeatsSend(packet, newest); // coop-six wave 2b (tests)
    if (kept != nullptr) {
        *kept = packet;
    }

    // Until the other copy is past its handshake, it may still wait for this copy's Hello.
    if (!LinkPeer().peer_ticking && !peer0_out && !elsewhere) {
        LinkSend(&g_link.my_hello, sizeof g_link.my_hello);
    }

    // coop-six wave 3 (T5, the star): the host's packet goes to every other joiner in the lockstep too, each with its own echo
    // (its round trip) and, until its ticks come, the Hello the host linked with.
    // (coop-stayer36c: player 2 too when it is no pair partner (peer 0's is above): a player 2 back into the host and player 3's group, at peer
    // 1, had none of the host's tick packets, waited on its pads every tick and was held again and again. DC_NETPLAY_MUTATE=pair_left_forgotten.)
    for (int p = NetplayMutated("pair_left_forgotten") ? 3 : 2; g_link.player.host() && g_link.cur_peer == 0 && StarCopies() && p <= coop::kMaxPlayers; p++) {
        const int k = PeerOfPlayer(coop::PlayerFromWire(p));

        if (k <= 0 || (MembersNowAndNext() & CopyBit(coop::PlayerFromWire(p))) == 0) {
            continue;
        }
        PeerScope scope(k);
        const long long held = LinkPeer().peer_send_got ? std::chrono::duration_cast<std::chrono::milliseconds>(now - LinkPeer().peer_send_at).count() : 0;
        const bool      echoes = LinkPeer().peer_send_got && held <= 65535;

        packet.echo_ms = echoes ? LinkPeer().peer_send_ms : kNone;
        packet.echo_hold_ms = echoes ? (std::uint16_t) held : 0;
        QuietSay(packet);
        packet.relay_rtt_ms = (std::uint16_t) std::clamp(StarSlowestRtt(k), 0.0, 65535.0);
        packet.have = HostHave(LinkPeer().player);
        packet.silence_ms = g_link.player.host() ? (std::uint16_t) SilenceHoldMs() : 0; // coop-silencehold
        LinkSend(&packet, sizeof packet);
        if (!LinkPeer().peer_ticking) {
            LinkSend(&g_link.star_hello, sizeof g_link.star_hello);
        }
    }
}

// coop-lastpackets (the group stood where the packets of his last ticks were lost): player 1 leaving a group that plays on linked sends it
// no ticks after the split, so the inputs it needs up to it came two or three times at most. Sent again for 5 s, as a closed link's leaver answers
// with them (LingerAnswers). DC_NETPLAY_MUTATE=host_left_once (twin): not again, as before.
struct HostLeft {
    std::vector<Packet>                   packets;
    std::uint8_t                          to = 0;
    std::int64_t                          tick = 0; // the tick he left at
    std::chrono::steady_clock::time_point until{}, last{};
};
HostLeft g_host_left;
COOP_LOCAL(g_host_left, "the link: this copy's last inputs, for the group it left");

void HostLeftKeep(std::uint8_t to) {
    g_host_left = HostLeft{};
    for (std::int64_t newest = g_link.newest; newest >= 0 && newest > g_link.tick - g_link.delay - kResend && g_link.newest - newest < kRing; newest -= kResend) {
        Packet kept{};

        Send(newest, &kept);
        if (kept.magic == kMagic) {
            g_host_left.packets.push_back(kept);
        }
    }
    g_host_left.to = to;
    g_host_left.tick = g_link.tick;
    g_host_left.until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
}

void HostLeftSend() {
    const auto now = std::chrono::steady_clock::now();

    if (g_host_left.to == 0 || now - g_host_left.last < std::chrono::milliseconds(50) || NetplayMutated("host_left_once")) {
        return;
    }
    g_host_left.last = now;
    g_host_left.to &= now < g_host_left.until ? (std::uint8_t) ~MembersNowAndNext() : 0; // (his again: his ticks go to it)
    for (const coop::PlayerNum p : coop::Joiners()) {
        const int k = PeerOfPlayer(p);

        if (k < 0 || (g_host_left.to & CopyBit(p)) == 0) {
            continue;
        }
        PeerScope scope(k);

        for (Packet packet : g_host_left.packets) {
            packet.send_ms = (std::uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(now - g_link.epoch).count();
            packet.echo_ms = kNone; // (no round trip by it)
            packet.have = HostHave(p) == kNone ? kNone : (std::uint32_t) g_host_left.tick; // (coop-holdwake: he played them all to there)
            packet.silence_ms = (std::uint16_t) SilenceHoldMs(); // coop-silencehold
            LinkSend(&packet, sizeof packet);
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
COOP_LOCAL(g_ack_due, "this copy's link: its wire, acks and relays (transport)");

void SendAckNow(std::uint32_t tick) {
    Ack ack{};

    ack.magic = kAckMagic;
    ack.player = (std::uint32_t) g_link.player.n();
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
COOP_LOCAL(g_slack, "this copy's link: its wire, acks and relays (transport)");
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
    if (player == g_link.player.n() && HeldNoTrips()) {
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

    if (from < 1 || from > coop::kMaxPlayers || from == g_link.player.n() || !g_link.up || packet.send_tick == kNone) {
        return;
    }
    if (std::chrono::steady_clock::now() >= LinkPeer().rtt_quiet_until && SlackLive(g_link.player.n()) && SlackLive(from)) {
        const std::int64_t trip = std::clamp<std::int64_t>(g_link.tick - (std::int64_t) packet.send_tick + (g_slack.waiting ? 1 : 0), 0, 100);

        // (tests: DC_NETPLAY_TEST_SLACK_TRACE=N: a trip of N ticks or more measured here, or told of this copy's, is said)
        if (static const int trace = TestEnvInt("DC_NETPLAY_TEST_SLACK_TRACE", 0); trace > 0 && trip >= trace) {
            std::fprintf(stderr, "netplay: test: slack: player %d's packet sent at its tick %u read at tick %lld: trip %lld\n", from, packet.send_tick,
                         (long long) g_link.tick, (long long) trip);
        }
        SlackKeep(g_slack.seen[from - 1], (int) trip, g_link.tick);
    }
    if (static const int trace = TestEnvInt("DC_NETPLAY_TEST_SLACK_TRACE", 0); trace > 0 && packet.trip[g_link.player.get().slot()] != kSlackNone &&
                                                                                   packet.trip[g_link.player.get().slot()] >= trace) {
        std::fprintf(stderr, "netplay: test: slack: player %d's packet (its tick %u) says this copy's took %d ticks [link tick %lld]\n", from, packet.send_tick,
                     (int) packet.trip[g_link.player.get().slot()], (long long) g_link.tick);
    }
    if (const int said = packet.trip[g_link.player.get().slot()]; said != kSlackNone) {
        SlackKeep(g_slack.told, said, g_link.tick);
    }
}

// What this copy says in its tick packets: its tick, and the longest trip it saw of each player's.
void SlackSay(Packet &packet) {
    packet.send_tick = SlackLive(g_link.player.n()) ? (std::uint32_t) std::max<std::int64_t>(0, g_link.tick) : kNone;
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

// R1 step 3: a joiner linked at the start plays no tick 0 before the host's first tick packet (its start set: Link::start_heard). It
// waits here as for a pad, the game thread held (a return let the game's frame run on: a split pane's random drew ahead of the
// host's, OUT OF SYNC at 60 in test_sixsplit), up to the first wait's bound (a host that never sends: the wait at the input delay
// gives up as before). DC_NETPLAY_MUTATE=start_set_unheard (twin): tick 0 at once, as 111a5764e.
// True: tick 0 may play now (this copy is the host, or the set came, or none came within the first wait); false: the link went
// down or a catch-up began while it waited (NetplayTick returns).
bool StartSetWait() {
    if (g_link.player.host() || g_link.start_heard || NetplayMutated("start_set_unheard")) {
        return true;
    }
    {
        const auto began = std::chrono::steady_clock::now();
        auto       pumped = began;
        auto       any_at = began; // coop-zonegroups: player 1's last datagram of any kind
        long long  any = LinkPeer().heard_datagrams;
        LinkCheck  check;

        for (;;) {
            Receive();
            if (g_link.start_heard || !g_link.up || g_catch.active) { // (a join by catch-up: its set is its recording's, CatchJoinTick)
                break;
            }
            const auto now = std::chrono::steady_clock::now();

            // coop-zonegroups: two players brought together by player 1, his copy dead before the first piece of the state came: all they say goes
            // through him, and the one that came stood here for the first wait (60 s). It asks after him once nothing at all of his came for
            // kCheckInAfterMs, as in CatchLost. DC_NETPLAY_MUTATE=meet_first_wait_silent (twin): as before.
            if (LinkPeer().heard_datagrams != any) {
                any = LinkPeer().heard_datagrams;
                any_at = now;
            }
            if (g_link.meet_copies != 0 && !NetplayMutated("meet_first_wait_silent") &&
                LinkedCheckIn(check, g_link.tick, HeardQuietMs(std::max(any_at, LinkPeer().peer_busy_at), now), kCheckInAfterMs)) {
                Close("the other copy stopped answering");
                return false;
            }
            if (now - began > std::chrono::milliseconds(FirstWaitMs())) {
                g_link.start_heard = true;
                std::fprintf(stderr, "netplay: members: no tick packet of the host's in %d ms: tick 0 on this link's own set %02x\n", FirstWaitMs(),
                             (unsigned) MembersNow());
                break;
            }
            if (now - pumped > std::chrono::milliseconds(100)) {
                SDL_PumpEvents();
                pumped = now;
                if (SDL_HasEvent(SDL_EVENT_QUIT) || SplitQuitAsked()) {
                    SayLeaving();
                    Close("this copy is closing");
                    return false;
                }
            }
            if (QaStopInWait()) {
                SayLeaving();
                Close("this copy is stopping (the test's stop file)");
                return false;
            }
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        if (!g_link.up || g_catch.active) {
            return false;
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();

        if (ms >= 1.0) {
            std::fprintf(stderr, "netplay: members: tick 0 waited %.0f ms for the host's start set\n", ms);
        }
    }
    return true;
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
    if ((g_link.hostless | g_link.meet_copies) != 0 && !g_link.player.host() && packet.player == 1) {
        return;
    }
    if (g_link.player.host() && packet.link_copies != 0) {
        HostlessSaid(coop::PlayerFromWire((int) packet.player), packet.link_copies);
    }
    const bool hostless_member = g_link.player.host() && (g_link.hostless & CopyBit(coop::PlayerFromWire((int) packet.player))) != 0; // (H5: its pads kept, no compare)
    if (!g_link.player.host()) {
        g_link.start_heard = true; // (the host's packet: its start set heard, NetplayTick's tick 0 may play)
        // (R1 step 3: the link's start set, before this copy plays tick 0, a copy linked at the start alone: a catch-up's set is its recording's)
        if (packet.link_copies != 0 && g_link.tick == 0 && !g_catch.active && MembersSince() == 0 && MembersNow() != packet.link_copies) {
            std::fprintf(stderr, "netplay: star: the copies are %02x from tick 0 (the link's start set, was %02x): the host's, before tick 0\n", (unsigned) packet.link_copies,
                         (unsigned) MembersNow());
            MembersBegin(packet.link_copies);
        }
        g_link.relay_rtt_ms = NetplayMutated("star_delay_own") ? 0.0 : (double) packet.relay_rtt_ms; // (T11; its twin: its own trip alone)
    }

    auto now = std::chrono::steady_clock::now();

    LinkPeer().peer_ticking = true;
    LinkPeer().received++;

    if (!LinkPeer().peer_send_got || packet.send_ms > LinkPeer().peer_send_ms) {
        // The other copy sent nothing for kRttStallMs (it was loading, or one slow tick): its next echoes may be of packets
        // that waited in its socket meanwhile. (coop-delayrise: its own word, QuietSay)
        const bool by_gap = NetplayMutated("quiet_by_gap");
        const bool gap = LinkPeer().peer_send_got && packet.send_ms - LinkPeer().peer_send_ms > (std::uint32_t) RttStallMs();

        if (by_gap ? gap : packet.quiet_ms != 0) {
            LinkPeer().rtt_quiet_until = std::max(LinkPeer().rtt_quiet_until, now + std::chrono::milliseconds(by_gap ? kRttQuietMs : (int) packet.quiet_ms));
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

    if (packet.player == 1) {
        HostHasHeard(packet.have, packet.silence_ms); // coop-holdwake, coop-silencehold
    }
    for (const Entry &entry : packet.entries) {
        if (!FrameFits(entry.frame, LinkPeer().player)) {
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
    const bool relays_only = g_link.player.host() && NetplayHostRelaysOnly() && !NetplayMutated("hostless_leaver_compared");

    // onepath H6: nor a player's sum of a tick before its J in this lockstep (the host-less group's ticks of a player the host serves back, in
    // flight or sent through its catch-up: the group's own lockstep, not this one; OUT OF SYNC at the group's tick 2040 on the host).
    const coop::MaybePlayer sender = LinkPeer().player;
    const bool              before_j = g_link.player.host() && sender.has() && (std::int64_t) packet.checksum_frame < g_link.sums_from[sender.get().slot()] &&
                         !NetplayMutated("h6_sums_before_j");

    if (packet.checksum_frame != kNone && !hostless_member && !relays_only && !before_j) {
        CompareChecksum(packet.checksum_frame, packet.checksum, sender);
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

// coop-badpackets (tests): DC_NETPLAY_TEST_BADPACKETS=T:SEED: from link tick T on, between the other copy's own datagrams, this copy hears every
// message kind at every length (cut short, whole, too long), its body random words of SEED (small numbers, the edges and any), under the
// other's player and session; then all of it once more apart. Those that only end the link (a Leave, a quit's word) are left out. 0: none now.
int TestBadPacket(unsigned char *data, std::size_t size) {
    static const char *const spec = TestEnv("DC_NETPLAY_TEST_BADPACKETS");
    COOP_LOCAL_FN(test) static long long         from = -1, sent = 0;
    COOP_LOCAL_FN(test) static std::uint32_t     state = 0;
    COOP_LOCAL_FN(test) static std::size_t       kind = 0, length = 8, round = 0;
    COOP_LOCAL_FN(test) static int               pass = 0;
    constexpr std::uint32_t  kWorlds = 0x44435757, kLog = 0x4443474C, kLobby = 0x44434C42;
    static const std::uint32_t kinds[] = {kMagic, kChunkMagic, kAckMagic, kLoadPieceMagic, kLoadAckMagic, kHoldMagic, kHoldReportMagic, kPageNeedMagic,
                                          kBusyMagic, kCaughtMagic, kEntranceShownMagic, kSnapRefusedMagic, kPageWholeMagic, kViaMagic, kLog, kLobby,
                                          kWorlds, kNetplayHelloMagic};

    if (spec == nullptr) {
        return 0;
    }
    COOP_LOCAL_FN(test) static int sweep = 0;

    if (sweep == 2) { // (sent: past its last, its frames go on)
        if (COOP_LOCAL_FN(test) static int after = 0; ++after == 300) {
            std::fprintf(stderr, "netplay: test: badpackets: this copy plays on\n");
        }
        return 0;
    }
    if (sweep == 1 ? !CoopWorldsPairApart() : !g_link.up && kind == 0) {
        return 0;
    }
    if (from < 0 && std::sscanf(spec, "%lld:%u", &from, &state) != 2) {
        from = 1LL << 40;
    }
    if ((sweep == 0 && g_link.up && g_link.tick < from) || ++pass > 200) { // (two hundred, then the other's own)
        pass = 0;
        return 0;
    }
    const auto word = [] {
        state ^= state << 13, state ^= state >> 17, state ^= state << 5;
        const std::uint32_t any = state * 0x9E3779B1u;
        static constexpr std::uint32_t edges[] = {0u, 1u, 2u, 0xFFFFFFFFu, 0x7FFFFFFFu, 0x80000000u, 0xFFFFu, 0x7FC00000u};

        return (state & 7) < 3 ? any % 24 : (state & 7) < 5 ? edges[any >> 29] : any;
    };
    for (std::size_t at = 0; at + 4 <= size; at += 4) {
        const std::uint32_t w = word();

        std::memcpy(data + at, &w, 4);
    }
    const std::uint32_t head[3] = {kinds[kind], LinkPeer().peer_hello.player, LinkPeer().last_peer_session};
    const int           got = (int) length;
    std::uint32_t       said = 0;

    std::memcpy(data, head, kinds[kind] == kWorlds || kinds[kind] == kLobby ? 8 : 12);
    std::memcpy(&said, data + 8, 4);
    if (kinds[kind] == kWorlds && round % 4 != 0) { // (its kinds are small numbers)
        said = (std::uint32_t) (round % 4 == 1 ? 1 : said % 16);
    }
    if (kinds[kind] == kWorlds) {
        said = said == 6 ? 1 : said; // (6: a quit)
        std::memcpy(data + 8, &said, 4);
    }
    // (a message's own length, which its reader asks for: many of it)
    static const std::size_t whole[] = {sizeof(Packet), sizeof(Chunk), sizeof(Ack), sizeof(Busy), sizeof(PageNeed), sizeof(NetplayHello), 36, 148, 300,
                                        kCoopWorldsScenePacksBytes, kCoopWorldsSceneActorsBytes};
    const std::size_t        rounds = std::find(std::begin(whole), std::end(whole), length) != std::end(whole) ? 64 : 4;

    if (++round % rounds == 0 && ++length > std::min(size, sizeof(Chunk) + 8)) {
        length = 8;
        std::fprintf(stderr, "netplay: test: badpackets: kind %08x done [link tick %lld]\n", (unsigned) kinds[kind], (long long) g_link.tick);
        if (++kind == std::size(kinds) - (std::size_t) sweep) { // (apart no Hello: one of another length is another version, and ends the game together)
            kind = 0;
            sweep++;
            std::fprintf(stderr, "netplay: test: badpackets: all %lld heard %s [link tick %lld]\n", sent + 1, sweep == 1 ? "linked" : "apart", (long long) g_link.tick);
        }
    }
    sent++;
    return got;
}

int ReceiveNext(void *data, std::size_t size) {
    g_rx_from_peer = 0;
    if (const int bad = TestBadPacket(static_cast<unsigned char *>(data), size); bad > 0) {
        return bad;
    }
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
    if (!g_link.player.host() || from <= 0 || !g_link.up || (MembersNow() & CopyBit(g_link.peers[from].player.get())) != 0 || NetplayMutated("star_wait_unsaid")) {
        return;
    }
    // coop-six wave 4 (4g): a player apart after a split is not told to wait: it plays on apart and comes back by its own merge rule (StarBack)
    if ((g_link.star_left & CopyBit(g_link.peers[from].player.get())) != 0 && !NetplayMutated("star_left_joins")) {
        return;
    }
    if (std::find(g_star_queue.begin(), g_star_queue.end(), from) == g_star_queue.end()) {
        g_star_queue.push_back(from);
    }
    COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point told[kNetSocketPeers] = {};
    const auto now = std::chrono::steady_clock::now();

    if (now - told[from] < std::chrono::milliseconds(500)) {
        return;
    }
    if (told[from] == std::chrono::steady_clock::time_point{}) {
        std::fprintf(stderr, "netplay: star: player %d waits to join: the game is under way (%s); told to wait [link tick %lld]\n", g_link.peers[from].player.n(),
                     g_catch.active ? "a catch-up is being served" : "a running game takes a third copy from wave 4", (long long) g_link.tick);
    }
    told[from] = now;
    Busy wait{kStarWaitMagic, 1, g_link.session, (std::uint32_t) g_link.peers[from].player.n()};

    NetSocketSendTo(from, &wait, sizeof wait);
}

// A joiner told to wait (StarQueue): said on its screen once, waiting as long as the game takes (no timeout); its Hellos go on.
void StarWaitHeard() {
    if (std::strncmp(g_link.status, "Waiting to join:", 16) == 0) { // (once a join)
        return;
    }
    std::snprintf(g_link.status, sizeof g_link.status, "Waiting to join: the game is under way. You join once it can take you");
    SetNotice("Waiting to join: the game is under way. You join once it can take you");
    std::fprintf(stderr, "netplay: star: the host says wait: this copy (player %d) waits to join, as long as it takes [t %lld]\n", g_link.player.n(), LogMs());
}
} // namespace
namespace netplay_internal {

// coop-six wave 3: a host takes joiners past player 2 up to the players a game takes (coop-wave7: six, NetplayLinkPlayers; a test's
// DC_NETPLAY_TEST_PLAYERS=N up to player N).
// coop-stayer36b (step 1, v0.3 same rules: any peer can be the link's pair partner): every player but the link's own (peer 0's), player 2
// too when another player linked first (LinkPartnerFromAnyPeer). It was players 3-6 alone: peer 0 was always player 2.
// DC_NETPLAY_MUTATE=pair_partner_two_only (twin): players 3-6 alone, as before.
bool StarJoinerAllowed(coop::MaybePlayer player) {
    if (NetplayMutated("pair_partner_two_only")) {
        return PastFirstSeat(player) && player.n() <= NetplayLinkPlayers(); // (the twin: players 3-6 alone, as before)
    }
    return player.joiner() && player.n() <= NetplayLinkPlayers() && g_link.peers[0].player != player;
}
} // namespace netplay_internal
namespace {

// coop-stayer36b: the host's peer slot for a joiner's first Hello from an address it does not know: the slot already named for it, else
// its usual one (player p at peer p - 2) when free, else the first free slot past peer 0. -1 none.
int PeerSlotFor(coop::PlayerNum player) {
    if (const int k = PeerOfPlayer(player); k >= 0) {
        return k;
    }
    // (its usual slot: one per other player in player order past the host, a transport's index, not a player rule)
    if (const int usual = player.slot() - 1; usual > 0 && usual < kNetSocketPeers && g_link.peers[usual].player.none()) {
        return usual;
    }
    for (int k = 1; k < kNetSocketPeers; k++) {
        if (g_link.peers[k].player.none()) {
            return k;
        }
    }
    return -1;
}
} // namespace

// coop-seattwo: netplay.hpp.
void NetplayJoinWaits() {
    StarWaitHeard();
}

bool NetplayKnowsPlayerId(std::uint64_t id) {
    for (const Peer &peer : g_link.peers) {
        if (id != 0 && peer.peer_hello.player_id == id && !peer.peer_ended && !(peer.peer_left && peer.peer_apart_at < 0)) {
            return true;
        }
    }
    return false;
}

// coop-hostdead: the host's Hello to the sender of the datagram just read, whoever it is (no peer of this copy's is aimed at it): its own copy
// compares it, gives up its join and says why (JoinRefusedHere).
void NetplayAnswerRefusal(const char *say) {
    COOP_LOCAL_FN(log) static std::string said;

    if (const std::string sender = NetSocketSenderText(); say != nullptr && said != sender) { // (once a sender)
        said = sender;
        std::fprintf(stderr, "%s [%s]\n", say, sender.c_str());
    }
    NetplayHello hello = HelloMake(false);

    hello.player = 1;
    hello.session = hello.session != 0 ? hello.session : 1u; // (the lobby before a game: no link's session yet)
    hello.link_source = 1; // (a joiner reads a link's Hello alone)
    NetSocketSendBack(&hello, sizeof hello);
}

// coop-sixregroup: the host's peer for a player of its lobby: the link's own for that player, wherever it is (LinkPartnerFromAnyPeer and
// StarDrop trade places), else its usual one, or a free one when another player has it. The lobby aimed each seat at its usual peer for good:
// after player 3 took peer 0 the next lobby message put player 2's address back there, player 3's copy had no peer and never joined again.
int NetplaySeatPeer(coop::PlayerNum player) {
    if (!player.joiner()) {
        return 0;
    }
    const int usual = player.slot() - 1;
    const int k = PeerOfPlayer(player) < 0 && g_link.peers[usual].player.none() ? usual : PeerSlotFor(player);

    return k >= 0 ? k : usual;
}
namespace {

// DC_NETPLAY_TEST_RECEIVE_COST=from:window:ms (load-receive-pass): from link tick from, for window ms of wall time, each
// datagram this copy's Receive takes costs it ms more, as a dear log line per datagram did beside a full PC (WS5's
// 18.5 s wait; kReceivePassMs). At the window's end one line: the datagrams taken, the longest pass, the passes cut.
// coop-r3-holdrace: from:window:ms:log costs only the other copy's partner-log pieces (coop_partnerlog's "LGCD"), as its first piece's
// file turn on a scanned disk did on PC-02 (1188 ms): a datagram that says nothing of the link (no word_at), then the pass cut.
// :logwait: once, the first such piece taken while this copy already waits on a pad (a lockstep wait's later pass, g_slack.waiting).
struct ReceiveCost {
    long long                             from = -1, window = 0, ms = 0;
    bool                                  read = false, on = false, said = false, log_only = false, wait_once = false;
    std::chrono::steady_clock::time_point began;
    long long                             taken = 0, cuts_from = 0;
    double                                longest = 0.0;
};
ReceiveCost g_receive_cost;
COOP_LOCAL(g_receive_cost, "this copy's link: its wire, acks and relays (transport)");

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

        char kind[8] = {};

        if (at == nullptr || std::sscanf(at, "%lld:%lld:%lld:%7s", &c.from, &c.window, &c.ms, kind) < 3) {
            c.from = -1;
        }
        c.wait_once = std::strcmp(kind, "logwait") == 0;
        c.log_only = c.wait_once || std::strcmp(kind, "log") == 0;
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

    RelayNewestFold(); // coop-relaythread: what the socket reader relayed since
    ReceivePass(from);
    RelayPlanPublish();
    if (cost) {
        g_receive_cost.longest = std::max(g_receive_cost.longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    }
}
} // namespace netplay_internal
namespace {

// coop-badpackets: one line a refused message; the same refusal again within a second is counted, not written (a line costs the game
// thread some ms). On any thread.
struct Refusals {
    std::mutex                            lock;
    std::string                           last;
    std::chrono::steady_clock::time_point until{};
    long long                             more = 0;
};
Refusals g_refusals;
COOP_LOCAL(g_refusals, "this copy's link: the log's word of what it refused (transport)");
} // namespace
bool coop::WireUnchecked() {
    static const bool off = NetplayMutated("wire_unchecked");

    return off;
}
void coop::WireRefused(const char *what, std::size_t size, const char *name, long long value) {
    const auto                  now = std::chrono::steady_clock::now();
    const std::string           key = std::string(what) + '/' + name;
    std::lock_guard<std::mutex> hold(g_refusals.lock);

    if (key == g_refusals.last && now < g_refusals.until) {
        g_refusals.more++;
        return;
    }
    std::fprintf(stderr, "netplay: refused: %s of %zu bytes: its %s (%lld) does not fit (%lld more like the last one dropped)\n", what, size, name, value,
                 g_refusals.more);
    g_refusals.last = key;
    g_refusals.until = now + std::chrono::seconds(1);
    g_refusals.more = 0;
}
namespace {

// coop-badpackets: a Hello's numbers that steer loops and clocks lie in what the game uses (the delay as the join's command carries it).
bool HelloFits(const unsigned char *buffer) {
    NetplayHello hello;

    std::memcpy(&hello, buffer, sizeof hello);
    coop::WireReader read("a Hello", buffer, sizeof hello);

    read.within(hello.delay, 0, 63, "delay");
    read.fits(hello.tick_rate >= 1.0f && hello.tick_rate <= 1000.0f, "tick rate", (long long) 0); // (not a number: refused too)
    return read.ok();
}

// A Hello of another size, as far as it reaches.
NetplayHello HelloOfSize(const void *data, int got) {
    NetplayHello hello{};

    std::memcpy(&hello, data, std::min((std::size_t) got, sizeof hello));
    // version-scheme: a later version's Hello (the protocol frozen at 28, its layout grown) says its version right after the
    // protocol: kept, so the refusal names it; one of this version with another size is no Hello of ours (protocol 0).
    const bool release_read = got >= (int) (offsetof(NetplayHello, release) + sizeof hello.release);
    if (got != (int) sizeof hello && hello.protocol == NetplayHelloProtocol() &&
        (!release_read || std::strncmp(hello.release, NetplayHelloRelease(), sizeof hello.release) == 0)) {
        hello.protocol = 0;
    }
    return hello;
}

// coop-hostdead: player 1's copy weighs a Hello before it is anyone's: one it can't play with (another build, release, disc or language) is
// answered with why and touches nothing of his: no peer, no address, no link. Before, it was read as the player it named: it took that player's
// peer, and the link refused on it closed his door for everyone (g_link.dead). DC_NETPLAY_MUTATE=refused_ends_joining (twin): as before.
bool HelloRefused(const void *data, int got) {
    if (!g_link.player.host() || got < (int) (offsetof(NetplayHello, protocol) + sizeof(std::uint32_t)) || NetplayMutated("refused_ends_joining")) {
        return false;
    }
    const NetplayHello theirs = HelloOfSize(data, got);

    // (a peer's own session, weighed already)
    if (g_rx_from_peer >= 0 && g_rx_from_peer < kNetSocketPeers && theirs.session != 0 && g_link.peers[g_rx_from_peer].peer_hello.session == theirs.session) {
        return false;
    }
    const NetplayHello mine = HelloMake(false);
    const std::string  refusal = NetplayHelloCompare(mine, theirs);

    if (refusal.empty() || NetplayHelloSettingsOnly(mine, theirs)) {
        return false;
    }
    COOP_LOCAL_FN(log) static std::string said[coop::kMaxPlayers + 1]; // (by the player it names)

    if (std::string &last = said[theirs.player <= coop::kMaxPlayers ? theirs.player : 0]; last != refusal) {
        last = refusal;
        std::fprintf(stderr, "netplay: %splayer %u refused: %s (at %s, content %08x; this copy's %08x)\n", g_link.up ? "star: " : "", (unsigned) theirs.player,
                     refusal.c_str(), NetSocketSenderText(), (unsigned) theirs.version_content, (unsigned) mine.version_content);
    }
    if (!NetplayMutated("star_refusal_unsaid")) {
        NetplayAnswerRefusal(nullptr);
        coop::lobby::SeatRefused(theirs.player_id, refusal.c_str());
    }
    return true;
}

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
            g_link.heard_all_at = std::chrono::steady_clock::now(); // coop-r3-holdrace: the socket emptied (or its read failed: nothing left to take)
            SendAcksDue();
            return;
        }
        std::uint32_t cost_magic = 0;

        std::memcpy(&cost_magic, buffer, 4);
        if (g_receive_cost.on && !g_receive_cost.said && (!g_receive_cost.log_only || cost_magic == 0x4443474Cu) &&
            (!g_receive_cost.wait_once || g_slack.waiting)) {
            g_receive_cost.taken++;
            std::this_thread::sleep_for(std::chrono::milliseconds(g_receive_cost.ms));
            if (g_receive_cost.wait_once) { // (once: the window ends with it)
                g_receive_cost.longest = std::max(g_receive_cost.longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - pass_from).count());
                ReceiveCostOver();
            }

            // The window ends inside a pass too, so a pass that never returns (the twin's) still says its length.
            const auto at = std::chrono::steady_clock::now();

            if (!g_receive_cost.said && at - g_receive_cost.began > std::chrono::milliseconds(g_receive_cost.window)) {
                g_receive_cost.longest = std::max(g_receive_cost.longest, std::chrono::duration<double, std::milli>(at - pass_from).count());
                ReceiveCostOver();
            }
        }

        std::uint32_t magic;
        std::uint32_t player;

        std::memcpy(&magic, buffer, 4);
        if (magic == kViaMagic) { // coop-zonegroups
            if (!ViaTake(buffer, got)) {
                continue;
            }
            std::memcpy(&magic, buffer, 4);
        }
        std::memcpy(&player, buffer + 4, 4);
        if (magic == kNetplayHelloMagic && HelloRefused(buffer, got)) { // coop-hostdead
            continue;
        }
        if (magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello) && !HelloFits(buffer)) { // coop-badpackets
            continue;
        }

        // coop-six wave 3 (T5, the star): whose datagram this is, read in its peer's scope (LinkPeer). A joiner's are all the
        // host's (peer 0); a host's are peer 0's (player 2, as before: a sender the socket does not know is peer 0's too) or a
        // joiner's past player 2, learnt by its first Hello into peer player - 2.
        int from = g_rx_from_peer > 0 ? g_rx_from_peer : 0;
        // (coop-playerno-a3: a Hello's own word of its player names its peer, never the slot's guess)
        const coop::MaybePlayer said = magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello) ? coop::PlayerFromWire((int) player) : coop::MaybePlayer{};

        if (g_link.player.host() && g_rx_from_peer < 0 && said.has() && StarJoinerAllowed(said.get()) &&
            (NetplayMutated("pair_partner_two_only") ? said.get().slot() - 1 : PeerSlotFor(said.get())) > 0) {
            from = NetplayMutated("pair_partner_two_only") ? said.get().slot() - 1 : PeerSlotFor(said.get()); // (coop-stayer36b: its own slot)
            g_link.peers[from].player = said;
            std::fprintf(stderr, "netplay: star: player %d is at %s (peer %d)\n", said.n(), NetSocketTakeSenderAs(from), from);
        }
        // coop-six wave 4 (4f): a joiner whose address the lobby already put at a peer (AimSeat) is known to the socket before its first link
        // Hello: that Hello names the peer's player all the same (else StarJoinWant read player 0 and queued it). coop-playerno-a3: whatever
        // slot the lobby gave it (it was only at its usual slot, player - 2).
        if (g_link.player.host() && from > 0 && from < kNetSocketPeers && said.has() && StarJoinerAllowed(said.get()) && g_link.peers[from].player.none()) {
            g_link.peers[from].player = said;
            std::fprintf(stderr, "netplay: star: player %d is at peer %d (its address from the lobby)\n", said.n(), from);
        }
        PeerScope scope(from);
        StarJoinDatagram sj_scope(from); // coop-six wave 4 (4f): a star joiner's catch-up words go to its own catch-up

        LinkPeer().any_at = std::chrono::steady_clock::now(); // coop-hostsilent: heard at all (SilentApartTick)

        if (ViaPassBack(from, magic, buffer, got)) { // coop-zonegroups
            continue;
        }

        // coop-lobby: the lobby's own messages (a joiner waiting in the host's lobby hears its table here).
        if (coop::lobby::Receive(magic, buffer, got)) {
            continue;
        }

        // coop-v03pt2-g13c (G13, HIGH: "any player 3-6 quitting drops player 2"): the host read every datagram from a sender the socket does not
        // know as peer 0's, player 2's (the one peer a link had before the star). A player 3-6 closing its game says its Leave (the star lets it
        // go, its address with it), then its leaving on the worlds channel, resent for a second: those came from an address no peer had any
        // more and were player 2's "leaving": the host dropped player 2, who played on. Once peer 0's address is set, a datagram from an
        // address none of the host's peers has names no player: dropped (said once a sender). A Hello still comes in: it is how a player
        // joins or comes back from a new address (the star's slot, or peer 0's answer learns it), and the lobby's messages above keep their
        // own senders. DC_NETPLAY_MUTATE=stranger_as_peer0 (twin): read as peer 0's.
        // coop-badpackets: on every copy: a joiner read anyone's datagram as player 1's. (Before the link player 1 may answer from another
        // address of his than the one aimed at: the one his Hello came from, which the link then aims at.)
        if (g_rx_from_peer < 0 && (g_link.player.host() || g_link.up || !NetSocketSenderIsKept()) && NetSocketPeerSet(0) && magic != kNetplayHelloMagic && !NetplayMutated("stranger_as_peer0")) {
            COOP_LOCAL_FN(log) static std::string said;
            const std::string  sender = NetSocketSenderText();
            if (said != sender) {
                said = sender;
                std::fprintf(stderr, "netplay: %sa datagram from %s, which no player has (magic %08x): it names nobody, dropped [link tick %lld]\n",
                             g_link.player.host() ? "" : "refused: ", sender.c_str(), (unsigned) magic, (long long) g_link.tick);
            }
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
        const bool seat_two = LinkPeer().player == FirstJoinerSeat() && coop::PlayerFromWire(NetplayPairPartner()) != FirstJoinerSeat() && !NetplayMutated("pair_left_forgotten"); // (player 2 as a seat, above)
        if (g_link.player.host() && (from > 0 || !NetplayMutated("peer0_as_player_two")) &&
            ((PastFirstSeat(LinkPeer().player) && coop::PlayerFromWire((int) player) != LinkPeer().player) || (seat_two && from > 0)) &&
            CoopWorldsStarReceive(LinkPeer().player.n(), magic, buffer, got)) {
            LinkPeer().heard_datagrams++;
            continue;
        }

        // coop-six wave 4 (the host-less group, H2): the host: a member's resync pieces go on to the other members, their acknowledgements to the
        // group's leader, under the host's session (the one each linked with); a catch-up's (the host's own join, H5) are this copy's own
        if (g_link.player.host() && g_link.hostless != 0 && from >= 0 && LinkPeer().player.has() && (g_link.hostless & CopyBit(LinkPeer().player.get())) != 0 &&
            ((magic == kChunkMagic && got == (int) sizeof(Chunk)) || (magic == kAckMagic && got == (int) sizeof(Ack)))) {
            std::uint32_t tick_word = 0;

            std::memcpy(&tick_word, buffer + 12, 4);
            if ((tick_word & kCatchBit) == 0) {
                const coop::MaybePlayer sender = LinkPeer().player;
                const std::uint8_t      group = HostlessGroupOf(sender); // (coop-zonegroups: its own group's)
                const coop::MaybePlayer lead = coop::PlayerFromWire(HostlessLowest(group));

                std::memcpy(buffer + 8, &g_link.session, 4);
                for (const coop::PlayerNum q : coop::Joiners()) {
                    const int kq = PeerOfPlayer(q);
                    const bool to = magic == kChunkMagic ? q != sender : q == lead && q != sender;

                    if (kq >= 0 && to && (group & CopyBit(q)) != 0) {
                        NetSocketSendTo(kq, buffer, (std::size_t) got);
                    }
                }
                LinkPeer().heard_datagrams++;
                continue;
            }
        }
        // coop-six wave 4 (the host-less group, H5): a joiner in it: the host's presence apart (its zone, ready) to the group's leader
        if (!g_link.player.host() && g_link.hostless != 0 && from == 0 && (int) player == 1 && CoopWorldsHostlessReceive(magic, buffer, got)) {
            LinkPeer().heard_datagrams++;
            continue;
        }

        // coop-stayer36b (step 2): the host's pair partner past player 2 (peer 0's, coop-stayer36b1): its worlds layer names itself by its role
        // (player 2) as every joiner's does, and the host's pair layer reads it as that role (PeerPlayer: its presence apart, its characters'
        // word, its progress): heard from peer 0 as player 2's own are (the host never heard it apart and never linked again).
        // DC_NETPLAY_MUTATE=stayer_source_two_only (twin): dropped, as before.
        // (coop-zonegroups: and the leader's of the group this host apart relays, from any peer: the one his pair layer merges with)
        const bool group_lead = NetplayPairStar() && NetplayHostRelaysOnly() && HostlessLeads(LinkPeer().player) && HostlessGroupOf(LinkPeer().player) == HostlessPairGroup();
        const bool role_word = g_link.player.host() && (from == 0 || group_lead) && PastFirstSeat(LinkPeer().player) &&
                               (int) player == 2 && !NetplayMutated("stayer_source_two_only"); // sixlint: a joiner's worlds role word (2)

        // coop-six wave 2b: a test seat the other copy plays sends its own pads under its own player number (SeatsSend).
        // coop-six wave 3 (T5): and a joiner hears every other joiner's pads from the host (its one peer), relayed.
        const bool relayed = (magic == kMagic || ((magic == kChunkMagic || magic == kAckMagic) && (g_link.hostless & CopyBit(coop::PlayerFromWire((int) player))) != 0)) &&
                             !g_link.player.host() && from == 0 && (int) player >= 2 && (int) player <= coop::kMaxPlayers &&
                             (int) player != g_link.player.n() && !(SeatsOn() && g_seats.owner[player] != 0);
        if ((int) player != LinkPeerPlayer().n() && !relayed && !role_word && !(magic == kMagic && (int) player >= 2 && (int) player <= coop::kMaxPlayers &&
                                                              SeatsOn() && g_seats.owner[player] != 0 && g_seats.owner[player] != g_link.player.n())) {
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
            LinkPeer().peer_hello = HelloOfSize(buffer, got);
            LinkPeer().hello_at = std::chrono::steady_clock::now(); // coop-silentrejoin
            COOP_LOCAL_FN(log) static int said = 0;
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
        if (magic == kHostlessOutMagic && got == (int) sizeof(Busy) && !g_link.player.host() && from == 0) {
            Busy word;

            std::memcpy(&word, buffer, sizeof word);
            HostlessOutHeard(coop::PlayerFromWire((int) (word.unused & 7)), (std::int64_t) (word.unused >> 4) - 1, (word.unused & 8) != 0);
            continue;
        }
        if (magic == kStarWaitMagic && got == (int) sizeof(Busy) && !g_link.player.host() && from == 0) {
            StarWaitHeard();
            continue;
        }
        if (magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello)) {
            // (coop-stayer36b: while linked, peer 0's Hello changing session names whose it is: a catch-up's whole blobs check it)
            if (g_link.up && from == 0 && g_link.player.host()) {
                NetplayHello heard;

                std::memcpy(&heard, buffer, sizeof heard);
                if (heard.session != LinkPeer().peer_hello.session) {
                    std::fprintf(stderr, "netplay: peer 0's Hello session %08x -> %08x while linked (its player %d, the Hello's %u, sender peer %d) [link tick %lld]\n",
                                 LinkPeer().peer_hello.session, heard.session, LinkPeer().player.n(), (unsigned) player, g_rx_from_peer, (long long) g_link.tick);
                }
            }
            std::memcpy(&LinkPeer().peer_hello, buffer, sizeof LinkPeer().peer_hello);
            LinkPeer().hello_at = std::chrono::steady_clock::now(); // coop-silentrejoin
            LinkPeer().peer_hello_got = true;
            RememberPeerName(); // coop-areanotice
            LinkPeer().heard_hellos++;
            if (from == 0) { // (a learnt peer 0's address, for Begin's NetSocketAnswerHello; a joiner past it is learnt above)
                NetSocketKeepLinkSender();
            }
            // coop-six wave 4 (4f): a joiner past player 2 asking to join (the lobby's join-as-load) gets the host's load beside the lockstep;
            // once loaded in, its Hellos link it by the star join (a catch-up, one at a time); else it waits (T10's queue)
            // (the host-less group, H5: the group's leader serving the host's join into its lockstep: this copy takes its state)
            if (g_link.up && g_link.player.host() && g_link.hostless != 0 && LinkPeer().peer_hello.start_mode == kStarBack &&
                LinkPeer().player.has() && HostlessLeads(LinkPeer().player)) {
                // (coop-p2rot90 test hook DC_NETPLAY_TEST_BACK_UNANSWERED=1 on the host: the leader's serve is never taken, as Jep's playtest 4's
                // stayed open ~57,000 ticks with player 1 elsewhere: the leader's copy goes on recording the group for a join that never comes)
                if (static const bool unanswered = TestEnvOn("DC_NETPLAY_TEST_BACK_UNANSWERED"); unanswered) {
                    continue;
                }
                if (g_link.source != LinkPeer().player.get()) {
                    g_link.source = LinkPeer().player.get();
                    // pt4-dungeon-tps (DCO-623) / coop-pt4-serveend: the host back into its host-less group keeps its link, so its join is a
                    // catch-up of its own only by starting one here, as Begin does: the catch-up, the state set and the join's hold afresh.
                    // DC_NETPLAY_MUTATE=hostless_catch_kept (twin): kept, as before.
                    if (!g_catch.active && !NetplayMutated("hostless_catch_kept")) {
                        CatchTakeFresh();
                        g_join_hold = JoinHold{};
                    }
                    g_link.arriving = mode == GAME_MODE_EDIT && !NetplayMutated("relay_arrival_shown"); // (coop-zonegroups: black to the lockstep, ArrivalHoldNow)
                    std::fprintf(stderr, "netplay: star: player %d (the host-less group's leader) serves this copy's join into its group's lockstep: "
                                         "this copy takes its state [link tick %lld]\n",
                                 LinkPeer().player.n(), (long long) g_link.tick);
                }
                continue;
            }
            // onepath H6: a player of the host-less group: the host, there first, serves this copy back into its own lockstep (its kStarBack Hello
            // over the link kept): the group is over on this copy, which takes the host's state by a catch-up of its own, as the host does its
            // leader's in H5 (no Close, no relink: a fresh catch-up here). Its next tick is the host's lockstep's, from its J.
            // (coop-zonegroups: not the Hello this link began with, come once more: its group's leader says it till it hears this copy play, player 1's
            // copy passing it on as his own. Player 2 took it for player 1 serving it back and left its group on its copy alone.
            // DC_NETPLAY_MUTATE=own_hello_again (twin))
            const bool again = g_link.met && std::memcmp(&g_link.begun_by, &LinkPeer().peer_hello, sizeof g_link.begun_by) == 0 && !NetplayMutated("own_hello_again");

            if (g_link.up && !g_link.player.host() && from == 0 && g_link.hostless != 0 && !again && LinkPeer().peer_hello.start_mode == kStarBack) {
                const std::uint8_t group = g_link.hostless;

                g_link.hostless = 0;
                g_link.source = coop::kHost;
                if (!g_catch.active) {
                    CatchTakeFresh();
                    g_join_hold = JoinHold{};
                }
                std::fprintf(stderr, "netplay: star: the host (there first) serves this copy back into its lockstep: the host-less group (%02x) is "
                                     "over here, this copy takes the host's state [link tick %lld]\n",
                             (unsigned) group, (long long) g_link.tick);
                continue;
            }
            // (coop-zonegroups: the leader: a player that came to its group's place, player 1 not in it, its Hello passed on by his copy)
            if (g_link.up && !g_link.player.host() && from > 0) {
                if (g_link.hostless != 0 && Leads() && !g_sjs[from].on && !g_catch.active && MembersNextFrom() < 0 && (MembersNow() & CopyBit(LinkPeer().player)) == 0) {
                    g_sjs[from].want = g_sjs[from].back = true;
                }
                continue;
            }
            // (coop-zonegroups: a player of a group he relays plays there: its Hello is no join into his own lockstep)
            if (g_link.up && g_link.player.host() && LinkPeer().player.has() && (g_link.hostless & CopyBit(LinkPeer().player)) != 0 && LinkPeer().peer_hello.start_mode != kJoinAsks) {
                continue;
            }
            if ((g_link.up || LoneHostLoads()) && g_link.player.host() && from > 0 && LinkPeer().peer_hello.start_mode == kJoinAsks) {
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
            COOP_LOCAL_FN(log) static std::uint32_t said = 0;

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
        if (!g_link.up && LinkPeer().peer_hello.session != 0 && session == LinkPeer().peer_hello.session &&
            (session != LinkPeer().last_peer_session || SilentApartRelinkSession(session)) && magic == kChunkMagic && got == (int) sizeof(Chunk)) {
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
        COOP_LOCAL_FN(test) static long long         deaf_from = -1;
        COOP_LOCAL_FN(test) static int               deaf_ms = 0;
        COOP_LOCAL_FN(test) static std::chrono::steady_clock::time_point deaf_began{};
        COOP_LOCAL_FN(test) static int               deaf_dropped = 0;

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

        SilenceGapNote(std::chrono::steady_clock::now()); // coop-silencehold
        LinkPeer().word_at = std::chrono::steady_clock::now(); // coop-falsedrop: any word of the link's (past the test's deaf window)

        if (magic == kHoldMagic || magic == kHoldReportMagic) { // coop-dropfreeze
            HoldReceive(magic, buffer, got, from);
        } else if (magic == kMagic && got == (int) sizeof(Packet)) {
            Packet packet;
            std::memcpy(&packet, buffer, sizeof packet);
            if (g_link.player.host()) {
                HoldFilter(packet); // coop-dropfreeze: a held player's own pads of its held ticks are not the lockstep's
            }
            if (g_link.player.host() && PeerOfPlayer(coop::PlayerFromWire((int) packet.player)) == from) {
                // coop-six wave 3 (T5): a joiner's pads on to the others; coop-relaythread: from the socket reader (RelayOnReader), here only under the twin
                if (NetplayMutated("relay_on_game_thread")) {
                    RelayBy(RelayPlanNow(), packet, from);
                    RelayNewestFold();
                }
            }
            ReceiveTick(packet);
        } else if (magic == kChunkMagic && got == (int) sizeof(Chunk)) {
            Chunk chunk;
            std::memcpy(&chunk, buffer, sizeof chunk);
            ReceiveChunk(chunk);
        } else if (magic == kBusyMagic && got == (int) sizeof(Busy)) {
            Busy busy;
            std::memcpy(&busy, buffer, sizeof busy);
            if (busy.unused != kBusyBeat) { // (coop-silencehold: a beat is heard, its word_at above, and says no more)
                LinkPeer().peer_busy_at = std::chrono::steady_clock::now();
                LinkPeer().busy_waiting = busy.unused == kBusyWaitingLink; // (coop-talkhold)
            }
        } else if (magic == kLeaveMagic && got == (int) sizeof(Busy)) {
            Busy leave;
            std::memcpy(&leave, buffer, sizeof leave);
            LinkPeer().peer_left = true;
            LinkPeer().peer_left_done = leave.unused == 1;
            LinkPeer().peer_went_on = leave.unused == kLeaveWentOn;
            LinkPeer().peer_gave_up = leave.unused == kLeaveGaveUp || leave.unused == kLeaveWentOn;
            LinkPeer().peer_ended = leave.unused == kLeaveEnded && leave.player == 1; // coop-quittitle: only the host's ends it
            LinkPeer().peer_ending = leave.unused == kLeaveEnding && leave.player == 1; // coop-savelocal
            LinkPeer().peer_apart_at = (leave.unused & kCatchBit) != 0 ? (std::int64_t) (leave.unused & ~kCatchBit) : -1;
        } else if (magic == kPageNeedMagic && got == (int) sizeof(PageNeed)) {
            PageNeed need;
            std::memcpy(&need, buffer, sizeof need);
            const std::uint32_t words = (need.pages + 31) / 32;
            if (!coop::WireReader("a page list's answer", &need, sizeof need).within(need.pages, 1, 1 << 20, "pages")) { // coop-badpackets (4 GB of state)
                continue;
            }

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
                if (!g_solo.replay && !g_catch.star_join) {
                    MembersAlikeFrom(g_link.tick, g_link.source, "the joiner refused the state set");
                }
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
