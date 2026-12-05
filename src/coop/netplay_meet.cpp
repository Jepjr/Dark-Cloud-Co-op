// coop-zonegroups (Jep's D2: the players of one place are one lockstep, 1 to 6 alike): players 2 to 6 reach player 1's copy alone, so two of them
// meeting where he is not were two games. His copy brings them together, his own game taking no part:
// - both alone: they merge as two players apart do, by the pair's catch-up (the one there first plays on apart until the other is in), each with
//   player 1 at the link's other end: his copy passes each one's datagrams on to the other as his own (his number, his session: MeetPass).
// - the one there first in a group already: its leader serves the one that came as it serves player 1 (H5, StarJoinServe), its datagrams behind
//   a Via.
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp"
#include "coop/coop_whereis.hpp"
#include "coop/coop_worlds.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

struct Via {
    std::uint32_t magic;
    std::uint32_t from; // the player whose datagram it is (CopyBit)
    std::uint32_t to;   // the player it is for
    std::uint32_t unused;
};
static_assert(sizeof(Via) == kNetSocketViaHead);

struct Meet {
    bool                                  on = false;
    bool                                  joined = false; // the arriver's own ticks say it plays with the first
    bool                                  lone = false;   // the first was alone: the pair's merge (MeetPass)
    std::uint8_t                          linked = 0;     // (lone) who has linked for it: its link's datagrams came
    bool                                  over = false;   // (lone) one of them left it: its word is passed on a moment
    coop::Where                           place[2];       // (lone) where the arriver and the first were as it began
    std::chrono::steady_clock::time_point at{};           // when it began, or the arriver joined
    std::chrono::steady_clock::time_point hello_at{};
};
Meet g_meets[coop::kMaxPlayers]; // by the arriver (the first: Link::served_by)
COOP_LOCAL(g_meets, "this copy's link: the joins it passes on (transport)");

// The host, relaying others, come where this player is alone, there first: its copy leads a group of one, which takes him in as any group does (H5).
// Every group he relays was ended for it, its players apart till they had merged again.
struct Coming {
    coop::MaybePlayer                     first;
    std::chrono::steady_clock::time_point at{};
    std::chrono::steady_clock::time_point hello_at{};
};
Coming g_coming;
COOP_LOCAL(g_coming, "this copy's link: the player it comes to (transport)");

coop::MaybePlayer OfBit(std::uint32_t bit) {
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (bit == CopyBit(p)) {
            return p;
        }
    }
    return {};
}

// (a joiner's) the peer slot of another joiner reached through player 1's copy, -1 none free
int ViaPeer(coop::PlayerNum player) {
    int k = PeerOfPlayer(player);

    for (int i = 1; k < 0 && i < kNetSocketPeers; i++) {
        k = g_link.peers[i].player.none() ? i : -1;
    }
    if (k > 0 && g_link.peers[k].player.none()) {
        const Via head{kViaMagic, CopyBit(g_link.player), CopyBit(player), 0};

        g_link.peers[k] = Peer{};
        g_link.peers[k].player = player;
        NetSocketViaFirst(k, &head);
        std::fprintf(stderr, "netplay: star: meeting: %02x is reached through player 1's copy (peer %d)\n", (unsigned) CopyBit(player), k);
    }
    return k;
}

// The host: the meeting of two lone players that this one is in, and the other one.
Meet *LoneMeetOf(coop::PlayerNum player, coop::MaybePlayer &other) {
    for (const coop::PlayerNum p : coop::Joiners()) {
        const coop::MaybePlayer first = g_link.served_by[p.slot()];

        if (g_meets[p.slot()].on && g_meets[p.slot()].lone && first.has() && (p == player || first == player)) {
            other = p == player ? first : coop::MaybePlayer{p};
            return &g_meets[p.slot()];
        }
    }
    return nullptr;
}

void MeetJoined(Meet &meet, coop::PlayerNum arriver, coop::MaybePlayer first) {
    meet.joined = true;
    meet.at = std::chrono::steady_clock::now();
    std::fprintf(stderr, "netplay: star: meeting: %02x plays in the group of %02x, player 1 not in it [link tick %lld]\n", (unsigned) CopyBit(arriver), (unsigned) CopyBit(first), (long long) g_link.tick);
}

// The host: a datagram of one of two lone players merging, on to the other as his own. False: his link's as any other.
bool MeetPass(coop::PlayerNum sender, std::uint32_t magic, const void *data, int got) {
    coop::MaybePlayer other;
    Meet             *meet = LoneMeetOf(sender, other);

    if (meet == nullptr || got < 12 || got > 2048 || (meet->joined && magic != kNetplayHelloMagic && magic != kChunkMagic && magic != kAckMagic)) {
        return false;
    }
    if (magic == kNetplayHelloMagic) { // (its session, which its ticks come under; never a join to player 1)
        if (got == (int) sizeof(NetplayHello)) {
            std::memcpy(&LinkPeer().peer_hello, data, sizeof(NetplayHello));
            LinkPeer().peer_hello_got = true;
            if (!meet->joined && !meet->over) { // (over: its next link's, his to take)
                LinkPeer().last_peer_session = LinkPeer().peer_hello.session;
            }
        }
        return true;
    }
    if (magic == kMagic) { // (its ticks: relayed, RelayTargets)
        return false;
    }
    static constexpr std::uint32_t kPassed[] = {kChunkMagic, kAckMagic,         kBusyMagic,     kLeaveMagic,   kCaughtMagic,
                                                kEntranceShownMagic, kRestartMagic, kSnapRefusedMagic, kPageNeedMagic, kPageWholeMagic};

    if (std::find(std::begin(kPassed), std::end(kPassed), magic) == std::end(kPassed)) {
        return false;
    }
    std::uint32_t       session;
    unsigned char       out[2048];
    const std::uint32_t host = (std::uint32_t) coop::kHost.slot() + 1; // (the wire's number)

    std::memcpy(&session, (const unsigned char *) data + 8, 4);
    if (session != LinkPeer().peer_hello.session) {
        return true; // (an earlier link's)
    }
    LinkPeer().word_at = std::chrono::steady_clock::now();
    if (magic == kLeaveMagic) {
        if (!meet->over) {
            std::fprintf(stderr, "netplay: star: meeting: %02x leaves it before they play together [link tick %lld]\n", (unsigned) CopyBit(sender), (long long) g_link.tick);
            meet->over = true;
            meet->at = std::chrono::steady_clock::now();
        }
    } else if (magic != kBusyMagic) {
        meet->linked |= CopyBit(sender);
    }
    std::memcpy(out, data, (std::size_t) got);
    std::memcpy(out + 4, &host, 4);
    std::memcpy(out + 8, &g_link.session, 4);
    if (const int k = PeerOfPlayer(other); k >= 0) {
        NetSocketSendTo(k, out, (std::size_t) got);
    }
    return true;
}

// The host: a group's leader takes him in (its kStarBack Hello): the meeting it came of is over, and what its copy sends from here is his. Passed
// on to the other one 5 s more, the other took his join for its own and left the group. DC_NETPLAY_MUTATE=meet_keeps_back (twin)
bool MeetEndsByBack(coop::PlayerNum sender, std::uint32_t magic, const void *data, int got) {
    NetplayHello hello;

    if (magic != kNetplayHelloMagic || got != (int) sizeof hello || NetplayMutated("meet_keeps_back")) {
        return false;
    }
    std::memcpy(&hello, data, sizeof hello);
    if (hello.start_mode != kStarBack) {
        return false;
    }
    MeetOver(sender);
    return true;
}

// A meeting's Hello: the host's link's own (as any joiner served beside it gets: BeginStar), with player 1's own pair partner: every copy that may
// come to play with him has to step the same player as "the pair's" (a player 1 coming to a lone one who named another: OUT OF SYNC at 120). So
// the copies depend on player 1's value, till a player 1 who comes takes the group's with its state (the one-sender work's open item).
// DC_NETPLAY_MUTATE=meet_partner_first (twin): the one there first.
NetplayHello MeetHelloFrom(coop::PlayerNum first) {
    NetplayHello hello = g_link.my_hello;

    hello.pair_partner = (std::uint8_t) NetplayPairPartner();
    if (NetplayMutated("meet_partner_first")) {
        hello.pair_partner = (std::uint8_t) (first.slot() + 1);
    }
    return hello;
}

// The host's Hello a lone player links with: the other one's arrival words, the one there first the source.
void MeetHello(coop::PlayerNum to, coop::PlayerNum first, coop::PlayerNum arriver) {
    const int k = PeerOfPlayer(to);
    const int other = PeerOfPlayer(to == first ? arriver : first);
    const int come = PeerOfPlayer(arriver);

    if (k < 0 || other < 0 || come < 0) {
        return;
    }
    NetplayHello        hello = MeetHelloFrom(first);
    const NetplayHello &theirs = g_link.peers[other].peer_hello;

    hello.start_mode = (std::uint8_t) (kMeet | CopyBit(first) | CopyBit(arriver));
    hello.link_source = (std::uint8_t) (first.slot() + 1);
    hello.link_stayer = 1;
    hello.fresh = hello.first_link = 0;
    hello.stayer = theirs.stayer;
    hello.walk_in = theirs.walk_in;
    hello.walk_gap = theirs.walk_gap;
    hello.arrival_cut = theirs.arrival_cut;
    hello.has_stand = 0;
    hello.entrance_walk = g_link.peers[PeerOfPlayer(first)].peer_hello.walk_in == 1 && g_link.peers[come].peer_hello.walk_in == 2 ? (std::uint8_t) (arriver.slot() + 1) : 0;
    hello.cut_walk = g_link.peers[come].peer_hello.arrival_cut != 0 ? (std::uint8_t) (arriver.slot() + 1) : 0;
    NetSocketSendTo(k, &hello, sizeof hello);
}

// (the host) this player's copy hears that the link it is in is given up: it plays on apart, and links again.
void MeetGaveUpSay(coop::PlayerNum player) {
    if (const int k = PeerOfPlayer(player); k >= 0) {
        PeerScope scope(k);

        JoinGaveUpSay();
    }
}

bool SamePlace(const coop::Where &a, const coop::Where &b) {
    return a.kind == b.kind && a.map == b.map && a.floor == b.floor && a.half == b.half && a.room == b.room;
}

// coop-sixstall: two lone players are to meet in one place. One of them gone from there before it linked, or linked with player 1 instead, and the
// meeting is off for both: whoever linked for it hears so, and each meets whoever is where it is now. It went on 40 s, wherever they were.
// DC_NETPLAY_MUTATE=meet_outlives_place (twin): as before.
void MeetOffIfLeft(Meet &meet, coop::PlayerNum arriver, coop::PlayerNum first) {
    if (!meet.lone || meet.joined || meet.over || NetplayMutated("meet_outlives_place")) {
        return;
    }
    for (const coop::PlayerNum p : {arriver, first}) {
        coop::Where now;
        const bool  linked = (meet.linked & CopyBit(p)) != 0; // (it plays on in the place, or catches up: it goes nowhere unsaid)
        const bool  left = !linked && CoopWorldsWhere(p, &now) && !SamePlace(now, meet.place[p == arriver ? 0 : 1]);
        const bool  his = (g_link.said_copies[p.slot()] & CopyBit(coop::kHost)) != 0;

        if (!left && !his) {
            continue;
        }
        std::fprintf(stderr, "netplay: star: meeting: %02x %s before it played with %02x: the meeting is off for both [link tick %lld]\n", (unsigned) CopyBit(p),
                     left ? "left the place" : "linked with player 1", (unsigned) CopyBit(p == arriver ? first : arriver), (long long) g_link.tick);
        for (const coop::PlayerNum q : {arriver, first}) {
            if ((meet.linked & CopyBit(q)) != 0 || (his && q == p)) {
                MeetGaveUpSay(q);
            }
        }
        meet.over = true;
        meet.at = std::chrono::steady_clock::now() - std::chrono::milliseconds(meet.linked != 0 || his ? 0 : 1001); // (nobody linked: over at once)
        return;
    }
}

void ComingServe(std::chrono::steady_clock::time_point now) {
    if (g_coming.first.none()) {
        return;
    }
    const coop::PlayerNum first = g_coming.first.get();
    const int             k = PeerOfPlayer(first);

    if ((g_link.hostless & CopyBit(first)) == 0 || HostlessGroupOf(first) != CopyBit(first) || k < 0) { // (he plays with it, it left, or others came to it)
        g_coming = Coming{};
        return;
    }
    if ((g_link.said_copies[first.slot()] & CopyBit(first)) == 0 && now - g_coming.hello_at > std::chrono::milliseconds(100)) {
        NetplayHello hello = MeetHelloFrom(first);

        hello.start_mode = (std::uint8_t) (kMeet | CopyBit(first));
        hello.link_source = (std::uint8_t) (first.slot() + 1);
        hello.link_stayer = 1;
        hello.fresh = hello.first_link = hello.has_stand = hello.walk_in = hello.arrival_cut = 0;
        NetSocketSendTo(k, &hello, sizeof hello);
        g_coming.hello_at = now;
    }
    if (!g_catch.active && now - g_coming.at > std::chrono::seconds(10)) {
        std::fprintf(stderr, "netplay: star: player 1 never came in to %02x: it plays on apart [link tick %lld]\n", (unsigned) CopyBit(first), (long long) g_link.tick);
        HostlessOneEnd(first);
        g_coming = Coming{};
    }
}

} // namespace

namespace netplay_internal {

// coop-sixstall, the last resort: a joiner's ticks say it plays with player 1, who plays without it, 10 s on end: it waits for pads that never come.
// Its link is given up (apart, it links again), whatever brought it there. DC_NETPLAY_MUTATE=stranded_for_good (twin): it waits on.
void MeetStranded(coop::PlayerNum player, std::uint8_t copies) {
    COOP_LOCAL_FN(own) static std::chrono::steady_clock::time_point since[coop::kMaxPlayers], last[coop::kMaxPlayers];
    const auto                                   now = std::chrono::steady_clock::now();
    auto                                        &from = since[player.slot()];
    const bool                                   stranded = (copies & CopyBit(coop::kHost)) != 0 && (MembersNowAndNext() & CopyBit(player)) == 0;

    if (!stranded || now - last[player.slot()] > std::chrono::seconds(1)) {
        from = now;
    }
    last[player.slot()] = now;
    if (now - from > std::chrono::seconds(10) && !NetplayMutated("stranded_for_good")) {
        from = now;
        std::fprintf(stderr, "netplay: star: %02x plays with player 1, who plays without it (%02x): its link is given up, it links again [link tick %lld]\n",
                     (unsigned) CopyBit(player), (unsigned) MembersNow(), (long long) g_link.tick);
        MeetGaveUpSay(player);
    }
}

bool ComingTo(coop::PlayerNum player) {
    return g_coming.first == player;
}

void MeetByHost(coop::PlayerNum first) {
    {
        PeerScope scope(PeerOfPlayer(first));

        PeerLinkFresh();
    }
    g_link.said_copies[first.slot()] = 0;
    g_link.sums_from[first.slot()] = INT64_MAX;
    g_link.star_left &= (std::uint8_t) ~CopyBit(first);
    HostlessGroupAdd(CopyBit(first));
    g_coming = Coming{first, std::chrono::steady_clock::now(), {}};
    std::fprintf(stderr, "netplay: star: player 1 came where %02x was first, alone: its copy takes him in, the groups he relays go on [link tick %lld]\n",
                 (unsigned) CopyBit(first), (long long) g_link.tick);
}

// The host: the meeting player is in is over: what its copy sends from here is his.
void MeetOver(coop::PlayerNum player) {
    for (const coop::PlayerNum p : coop::Joiners()) {
        const coop::MaybePlayer first = g_link.served_by[p.slot()];

        if (g_meets[p.slot()].on && (p == player || first == player)) {
            if (!g_meets[p.slot()].joined) {
                MeetJoined(g_meets[p.slot()], p, first);
            }
            g_meets[p.slot()] = Meet{};
            g_link.served_by[p.slot()] = coop::MaybePlayer{};
        }
    }
}

coop::MaybePlayer MeetOther() {
    return OfBit((std::uint32_t) g_link.meet_copies & ~(g_link.player.has() ? CopyBit(g_link.player) : 0u));
}

void HostlessFromHere(const char *why) {
    std::uint8_t made[coop::kMaxPlayers];

    // (player 1 plays none of this link's ticks: as in a group he left, this copy waits for none and says no more link Hellos for them)
    g_link.peers[0].peer_ticking = true;
    g_link.hostless = MembersNow();
    g_link.met = true;
    GroupsMake(MembersNow(), made);
    made[0] = 1;
    GroupsSet(made, why);
    CoopWorldsGroupMet();
}

NetplayHello g_test_passed{};
COOP_LOCAL(g_test_passed, "tests: the last Hello passed on (MeetServe)");

bool ViaTake(unsigned char *buffer, int &got) {
    Via head;

    if (got < (int) (sizeof head + 12)) {
        return false;
    }
    std::memcpy(&head, buffer, sizeof head);
    got -= (int) sizeof head;
    std::memmove(buffer, buffer + sizeof head, (std::size_t) got);

    const coop::MaybePlayer from = OfBit(head.from);
    const coop::MaybePlayer to = OfBit(head.to);

    if (!from.joiner() || !to.joiner()) {
        return false;
    }
    if (g_link.player.host()) { // on to the arriver, as this copy's own
        const int           k = PeerOfPlayer(to);
        const std::uint32_t host = (std::uint32_t) coop::kHost.slot() + 1; // (the wire's number)
        std::uint32_t       magic = 0;

        std::memcpy(&magic, buffer, 4);
        std::memcpy(buffer + 4, &host, 4);
        if (magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello)) {
            std::memcpy(buffer + offsetof(NetplayHello, session), &g_link.session, 4);
            std::memcpy(&g_test_passed, buffer, sizeof g_test_passed);
        } else {
            std::memcpy(buffer + 8, &g_link.session, 4);
        }
        if (k >= 0 && g_link.up && g_link.served_by[to.get().slot()] == from.get()) {
            NetSocketSendTo(k, buffer, (std::size_t) got);
        }
        return false;
    }
    const int k = to == g_link.player.get() ? ViaPeer(from.get()) : -1;

    if (k <= 0) {
        return false;
    }
    g_rx_from_peer = k;
    return true;
}

bool ViaPassBack(int from, std::uint32_t magic, const void *data, int got) {
    const coop::MaybePlayer sender = from >= 0 && from < kNetSocketPeers ? g_link.peers[from].player : coop::MaybePlayer{};

    if (!g_link.player.host() || !g_link.up || !sender.joiner()) {
        return false;
    }
    if (MeetEndsByBack(sender.get(), magic, data, got)) {
        return false;
    }
    if (coop::MaybePlayer other; LoneMeetOf(sender.get(), other) != nullptr) {
        return MeetPass(sender.get(), magic, data, got);
    }
    if (!g_meets[sender.get().slot()].on || got + (int) sizeof(Via) > 2048) {
        return false;
    }
    static constexpr std::uint32_t kPassed[] = {kNetplayHelloMagic, kChunkMagic,   kAckMagic,         kBusyMagic,     kLeaveMagic,    kCaughtMagic,
                                                kEntranceShownMagic, kRestartMagic, kSnapRefusedMagic, kPageNeedMagic, kPageWholeMagic};

    if (std::find(std::begin(kPassed), std::end(kPassed), magic) == std::end(kPassed)) {
        return false; // (its ticks: relayed, RelayTargets; its worlds' words: this copy's)
    }
    const coop::MaybePlayer first = g_link.served_by[sender.get().slot()];
    const int               k = PeerOfPlayer(first);
    const Via               head{kViaMagic, CopyBit(sender), CopyBit(first), 0};
    unsigned char           out[2048];

    LinkPeer().word_at = std::chrono::steady_clock::now();
    std::memcpy(out, &head, sizeof head);
    std::memcpy(out + sizeof head, data, (std::size_t) got);
    if (k >= 0) {
        NetSocketSendTo(k, out, sizeof head + (std::size_t) got);
    }
    // (a Hello heard is the arriver's session, which its ticks come under: kept as any Hello of its is)
    if (magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello)) {
        std::memcpy(&LinkPeer().peer_hello, data, sizeof(NetplayHello));
        LinkPeer().peer_hello_got = true;
    }
    return true;
}

// The host, each tick his link is up: two lone players told to link till they have; a meeting over once its arriver plays there.
void MeetServe() {
    if (!g_link.player.host()) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();

    ComingServe(now);
    for (const coop::PlayerNum p : coop::Joiners()) {
        Meet                   &meet = g_meets[p.slot()];
        const coop::MaybePlayer first = g_link.served_by[p.slot()];

        if (!meet.on) {
            continue;
        }
        if (!meet.joined && !meet.over && first.has() && (g_link.said_copies[p.slot()] & CopyBit(first.get())) != 0 && (g_link.said_copies[first.get().slot()] & CopyBit(p)) != 0) {
            MeetJoined(meet, p, first);
            // (tests, DC_NETPLAY_TEST_HELLO_AGAIN=1: the first's last Hello comes to the arriver once more, as it plays already: on its way as it joined)
            if (const int k = PeerOfPlayer(p); !meet.lone && k >= 0 && TestEnvOn("DC_NETPLAY_TEST_HELLO_AGAIN")) {
                NetSocketSendTo(k, &g_test_passed, sizeof g_test_passed);
            }
        }
        if (first.has()) {
            MeetOffIfLeft(meet, p, first.get());
        }
        // (its last answers passed on a while; or it never came)
        if (first.none() || (g_link.hostless & CopyBit(first)) == 0 || (g_link.hostless & CopyBit(p)) == 0 ||
            now - meet.at > std::chrono::seconds(meet.over ? 1 : meet.joined ? 5 : 40)) {
            if (!meet.joined) {
                std::fprintf(stderr, "netplay: star: meeting: the join of %02x into the group of %02x is given up [link tick %lld]\n", (unsigned) CopyBit(p), (unsigned) CopyBit(first), (long long) g_link.tick);
                const std::uint8_t out = (std::uint8_t) (CopyBit(p) | (meet.lone && first.has() ? CopyBit(first) : 0));

                g_link.hostless &= (std::uint8_t) ~out;
                g_link.star_left |= out;
                // (who never linked for it still says the Hello it said then (MeetPass took it as a link's own): player 1's copy takes it as a new one. It
                // never did, and player 3, out of the house beside player 1, stood apart from him for good)
                for (const coop::PlayerNum q : coop::Joiners()) {
                    if (const int k = PeerOfPlayer(q); meet.lone && k >= 0 && (out & ~meet.linked & CopyBit(q)) != 0) {
                        g_link.peers[k].last_peer_session = 0;
                    }
                }
            }
            meet = Meet{};
            g_link.served_by[p.slot()] = coop::MaybePlayer{};
            if (g_link.hostless == 0 && (CopiesAt(g_link.tick) & ~CopyBit(coop::kHost)) == 0) {
                CloseGroupOver("the meeting is over: every player apart");
                return;
            }
            continue;
        }
        // (tests, DC_NETPLAY_TEST_MEET_LATE=MS: the two hear of their link that much later; DC_NETPLAY_TEST_MEET_FIRST_LATE=MS: the one there first alone)
        static const int late_ms = TestEnvInt("DC_NETPLAY_TEST_MEET_LATE", 0);
        static const int first_late_ms = TestEnvInt("DC_NETPLAY_TEST_MEET_FIRST_LATE", 0);

        if (meet.lone && !meet.joined && !meet.over && now - meet.at >= std::chrono::milliseconds(late_ms) && now - meet.hello_at > std::chrono::milliseconds(100)) {
            meet.hello_at = now;
            for (const coop::PlayerNum to : {first.get(), p}) {
                if ((meet.linked & CopyBit(to)) == 0 && (to == p || now - meet.at >= std::chrono::milliseconds(first_late_ms))) {
                    MeetHello(to, first.get(), p);
                }
            }
        }
    }
}

void ThereWatch() {
    COOP_LOCAL_FN(log) static std::chrono::steady_clock::time_point last{};
    COOP_LOCAL_FN(log) static long long                             worst = 0, worst_at = 0, ticks = 0, rests = 0, after = -1;
    const auto                                   now = std::chrono::steady_clock::now();
    const bool                                   joining = g_link.up && ((g_catch.active && SendsState()) || StarJoinAny() || NetplayMeeting() != 0);

    if (joining && after < 0) {
        worst = ticks = rests = 0;
        last = now;
    }
    after = joining ? 60 : after; // (a second on from when both play)
    if (after >= 0 && g_link.player.has()) {
        const InputPadState &pad = g_link.synced[g_link.player.get().slot()];

        const long long gap = std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count();

        worst_at = gap > worst ? (long long) g_link.tick : worst_at;
        worst = std::max(worst, gap);
        ticks++;
        rests += pad.buttons == 0 && std::abs((int) pad.left_x - 128) <= 40 && std::abs((int) pad.left_y - 128) <= 40;
        if (--after < 0) {
            std::fprintf(stderr, "netplay: there first: %02x's copy while another joined, %lld ticks: the worst gap %lld ms (before link tick %lld), its own pad at rest on %lld [link tick %lld]\n",
                         (unsigned) CopyBit(g_link.player), ticks, worst, worst_at, rests, (long long) g_link.tick);
        }
    }
    last = now;
}

void MeetForget() {
    g_link.meet_copies = 0;
    g_coming = Coming{};
    for (const coop::PlayerNum p : coop::Joiners()) {
        g_meets[p.slot()] = Meet{};
        g_link.served_by[p.slot()] = coop::MaybePlayer{};
    }
    for (int k = 1; k < kNetSocketPeers && g_link.player.joiner(); k++) { // (a joiner's own: its way to each was this link's)
        if (g_link.peers[k].player.has()) {
            g_link.peers[k] = Peer{};
            NetSocketViaFirst(k, nullptr);
        }
    }
}

} // namespace netplay_internal

void NetplayMeet(coop::PlayerNum first, coop::PlayerNum arriver) {
    int kf = PeerOfPlayer(first);
    int ka = PeerOfPlayer(arriver);

    if (coop::MaybePlayer other; !g_link.player.host() || kf < 0 || ka < 0 || g_meets[arriver.slot()].on || g_catch.active || LoneMeetOf(first, other) != nullptr ||
                                 LoneMeetOf(arriver, other) != nullptr) {
        // (test_hubload's third arriving: player 2 never taken into the group of 3 and 4, 3 runs in 8: which of these holds it, said as it changes)
        const int        why = (kf < 0 || ka < 0 ? 1 : 0) | (g_meets[arriver.slot()].on ? 2 : 0) | (g_catch.active ? 4 : 0) |
                               (LoneMeetOf(first, other) != nullptr ? 8 : 0) | (LoneMeetOf(arriver, other) != nullptr ? 16 : 0);
        COOP_LOCAL_FN(log) static int       said = 0;
        COOP_LOCAL_FN(log) static std::uint8_t said_of = 0;

        if (g_link.player.host() && (why != said || said_of != CopyBit(arriver))) {
            said = why;
            said_of = CopyBit(arriver);
            std::fprintf(stderr, "netplay: star: meeting: %02x waits to be taken to %02x: peer unknown %d, its own meeting on %d, player 1 catching up %d, the first's meeting on %d, "
                                 "another's with it %d [link tick %lld]\n",
                         (unsigned) CopyBit(arriver), (unsigned) CopyBit(first), why & 1, why >> 1 & 1, why >> 2 & 1, why >> 3 & 1, why >> 4 & 1, (long long) g_link.tick);
        }
        return;
    }
    const bool lone = (g_link.hostless & CopyBit(first)) == 0;

    if (!g_link.up) {
        // (the first is this link's pair partner on every copy, so it takes peer 0, the link's own, as any pair partner does (LinkPartnerFromAnyPeer).
        // At another peer, a lockstep of player 1 and it waited on peer 0's player, who was not in it: both stood for good.
        // DC_NETPLAY_MUTATE=relay_partner_any_peer (twin))
        if (kf != 0 && !NetplayMutated("relay_partner_any_peer")) {
            std::swap(g_link.peers[0], g_link.peers[kf]);
            NetSocketSwapPeers(0, kf);
            ka = ka == 0 ? kf : ka;
            kf = 0;
        }
        BeginRelay(kf);
        if (!g_link.up) {
            return;
        }
        for (const Peer &peer : g_link.peers) { // (every player he knows is apart from his own lockstep)
            g_link.star_left |= peer.player.joiner() ? CopyBit(peer.player) : 0;
        }
    }
    for (const int k : {kf, ka}) {
        const coop::PlayerNum p = k == kf ? first : arriver;

        if ((g_link.hostless & CopyBit(p)) == 0) { // (the first may lead a group already)
            PeerScope scope(k);

            PeerLinkFresh();
            g_link.said_copies[p.slot()] = 0;
            g_link.sums_from[p.slot()] = INT64_MAX;
            g_link.star_left &= (std::uint8_t) ~CopyBit(p);
        }
    }
    HostlessGroupAdd((std::uint8_t) (HostlessGroupOf(first) | CopyBit(first) | CopyBit(arriver)));
    g_link.served_by[arriver.slot()] = first;
    g_meets[arriver.slot()] = Meet{};
    g_meets[arriver.slot()].on = true;
    g_meets[arriver.slot()].lone = lone;
    g_meets[arriver.slot()].at = std::chrono::steady_clock::now();
    CoopWorldsWhere(arriver, &g_meets[arriver.slot()].place[0]);
    CoopWorldsWhere(first, &g_meets[arriver.slot()].place[1]);
    std::fprintf(stderr, "netplay: star: meeting: %02x came where %02x was first, player 1 elsewhere: they become one group [link tick %lld]\n", (unsigned) CopyBit(arriver), (unsigned) CopyBit(first),
                 (long long) g_link.tick);
}

std::uint8_t NetplayMeeting() {
    std::uint8_t both = 0;

    for (const coop::PlayerNum p : coop::Joiners()) {
        const Meet &meet = g_meets[p.slot()];

        // (into a group: the arriver alone, the group plays on. Not counted, it heard player 1's own place again and held its link back for good.
        // DC_NETPLAY_MUTATE=meeting_lone_only (twin))
        if (meet.on && !meet.joined && (meet.lone || !NetplayMutated("meeting_lone_only"))) {
            both |= CopyBit(p) | (meet.lone ? CopyBit(g_link.served_by[p.slot()]) : 0);
        }
    }
    return both;
}

bool NetplayFirstPeerOf(std::uint8_t players) {
    return g_link.peers[0].player.has() && (players & CopyBit(g_link.peers[0].player)) != 0;
}
