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
#include <atomic>
#include <cstddef>
#include <utility>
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
    bool                                  over = false;   // (lone) one of them left it: its word is passed on till answered
    bool                                  ended = false;  // (lone, over) the leave's answer passed back, or nobody to answer it: it ends
    std::uint8_t                          anew = 0;       // who started its game anew in it: a new join next, not one coming back
    coop::MaybePlayer                     leaver;         // (lone, over) the one whose leave is passed on
    std::uint32_t                         leave_epoch = 0, leave_seq = 0; // (lone, over) that leave's outbox and number on its channel
    std::uint32_t                         copies[2] = {}; // (lone, over) whose copies the leaver and the other one were as it was left (0 not known)
    coop::Where                           place[2];       // (lone) where the arriver and the first were as it began
    std::chrono::steady_clock::time_point at{};           // when it began (the tests' DC_NETPLAY_TEST_MEET_LATE)
    std::chrono::steady_clock::time_point hello_at{};     // (its Hello: a link's opener, said again by its own clock till linked)
    int                                   floor_scene = -1; // coop-soakf7: (lone) NetplayHello::floor_scene, decided once: both hear one word
    std::uint32_t                         number = 0;       // (lone) this meeting's own, counted as it began (coop-backpieces)
};
Meet g_meets[coop::kMaxPlayers]; // by the arriver (the first: Link::served_by)
COOP_LOCAL(g_meets, "this copy's link: the joins it passes on (transport)");
// coop-v04-meetproto: the meetings whose offer was accepted (an Accept passed on), by the arriver: the first, and where the arriver was; opened as
// soon as NetplayMeet can (another meeting of either one over, player 1 caught up)
struct Accepted {
    coop::MaybePlayer first;
    coop::Where       place;
};
Accepted g_accepted[coop::kMaxPlayers];
COOP_LOCAL(g_accepted, "this copy's link: the meetings accepted, still to open (transport)");

// The host, relaying others, come where this player is alone, there first: its copy leads a group of one, which takes him in as any group does (H5).
// Every group he relays was ended for it, its players apart till they had merged again.
struct Coming {
    coop::MaybePlayer                     first;
    std::chrono::steady_clock::time_point hello_at{}; // (its Hello: a link's opener, said again by its own clock till linked)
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
    std::fprintf(stderr, "netplay: star: meeting: %02x plays in the group of %02x, player 1 not in it [link tick %lld]\n", (unsigned) CopyBit(arriver), (unsigned) CopyBit(first), (long long) g_link.tick);
}

// The words a meeting passes on (a lone pair's: MeetPass; a group's arriver's, behind a Via: ViaPassBack, which a Hello is too).
// coop-v04-answered: the control words among them (a Leave, an ask for a fresh state set, a refused state set) go on the control channel
// (kCtlMagic): passed as the words they carry were (CtlPassed), so the channel runs end to end; an answer to player 1 is his own.
constexpr std::uint32_t kLonePassed[] = {kChunkMagic, kAckMagic, kBusyMagic, kCtlMagic, kCaughtMagic, kEntranceShownMagic, kPageNeedMagic, kPageWholeMagic};
constexpr std::uint32_t kViaPassed[] = {kNetplayHelloMagic, kChunkMagic, kAckMagic, kBusyMagic, kCtlMagic, kCaughtMagic, kEntranceShownMagic,
                                        kPageNeedMagic, kPageWholeMagic};
constexpr std::uint32_t kCtlPassed[] = {kLeaveMagic, kRestartMagic, kSnapRefusedMagic}; // (the words a Ctl may carry on: the ones passed alone before)
constexpr int kPassMax = 2048; // (a passed datagram's bytes at most, its Via head in them)

template <std::size_t N> bool AmongPassed(const std::uint32_t (&list)[N], std::uint32_t magic) {
    return std::find(std::begin(list), std::end(list), magic) != std::end(list);
}

// A Ctl player 1's copy passes on: a word it carries that was passed alone before, or an answer to another player's words (not his).
bool CtlPassed(const void *data, int got) {
    const std::uint32_t word = CtlInner(data, got);

    return word != 0 ? AmongPassed(kCtlPassed, word) : CtlTo(data, got) != (std::uint8_t) (coop::kHost.slot() + 1);
}

// The passing's words read for what they carry: a Ctl's own word (0: an answer alone).
std::uint32_t PassedWord(std::uint32_t magic, const void *data, int got) {
    return magic == kCtlMagic ? CtlInner(data, got) : magic;
}

// (the reader's, once a size: a datagram over kPassMax is not passed on; it was dropped silently before)
void PassTooLongSay(std::uint32_t magic, int got) {
    COOP_LOCAL_FN(log) static std::atomic<int> said{0};

    if (said.exchange(got) != got) {
        std::fprintf(stderr, "netplay: star: meeting: a datagram of %d bytes (magic %08x) is over %d: not passed on\n", got, (unsigned) magic, kPassMax);
    }
}

// coop-newcopy3: the copy stamps in what player 1's copy passes on are not this link's. A Ctl was for his copy by its stamp: it goes on for no copy
// (CtlForNoCopy). A Hello passed on as his own (as_his) has the stamp of the one who made it: its reader took player 1 for a new copy, forgot where he is and
// was not told again, so it never linked with him while he stayed there. It goes on with none.
// DC_NETPLAY_MUTATE=passed_word_for_host, passed_hello_stamped (twins): each as it came, as before.
static void PassedStampsOff(unsigned char *word, int size, bool as_his) {
    std::uint32_t magic = 0;

    std::memcpy(&magic, word, 4);
    if (magic == kCtlMagic && !NetplayMutated("passed_word_for_host")) {
        CtlForNoCopy(word, size);
    } else if (as_his && magic == kNetplayHelloMagic && size == (int) sizeof(NetplayHello) && !NetplayMutated("passed_hello_stamped")) {
        std::memset(word + offsetof(NetplayHello, copy), 0, sizeof NetplayHello::copy);
    }
}

// A lone player's word on to the other one (peer k) as player 1's own, of his link's session.
static void PassAsHis(int k, const unsigned char *data, int got, std::uint32_t session) {
    const std::uint32_t host = (std::uint32_t) coop::kHost.slot() + 1; // (the wire's number)
    unsigned char       out[kPassMax];

    std::memcpy(out, data, (std::size_t) got);
    std::memcpy(out + 4, &host, 4);
    std::memcpy(out + 8, &session, 4);
    PassedStampsOff(out, got, true);
    if (k >= 0) {
        NetSocketSendTo(k, out, (std::size_t) got);
    }
}

void MeetGaveUpSay(coop::PlayerNum player);

// The leave of one of a meeting (sender, at peer px) passes to the other: the meeting ends as its answer comes back (MeetAnswered).
static void MeetLeft(PeerIx px, Meet &meet, coop::PlayerNum sender, coop::PlayerNum other, const void *data, int got) {
    if (meet.over) {
        return;
    }
    std::fprintf(stderr, "netplay: star: meeting: %02x leaves it before they play together [link tick %lld]\n", (unsigned) CopyBit(sender), (long long) g_link.tick);
    meet.over = true;
    meet.leaver = sender;
    CtlNumber(data, got, meet.leave_epoch, meet.leave_seq);
    meet.copies[0] = LinkPeer(px).copy;
    meet.copies[1] = PeerOfPlayer(other) >= 0 ? g_link.peers[PeerOfPlayer(other)].copy : 0;
}

// Whether these bytes are the answer that holds the leave a meeting waits on.
static bool MeetAnswered(const Meet &meet, std::uint32_t magic, const void *data, int got) {
    return meet.over && meet.leaver.has() && magic == kCtlMagic && CtlInner(data, got) == 0 && CtlTo(data, got) == (std::uint8_t) (meet.leaver.get().slot() + 1) &&
           (CtlAnswers(data, got, meet.leave_epoch, meet.leave_seq) || NetplayMutated("leave_any_answer"));
}

// The host: a datagram of one of two lone players merging: the socket reader passes it on to the other as his own (MeetPassBy); here its
// bookkeeping (its session, who has linked, a leave). False: his link's as any other.
bool MeetPass(PeerIx px, coop::PlayerNum sender, std::uint32_t magic, const void *data, int got) {
    coop::MaybePlayer other;
    Meet             *meet = LoneMeetOf(sender, other);

    if (meet == nullptr || got < 12 || got > kPassMax || (meet->joined && magic != kNetplayHelloMagic && magic != kChunkMagic && magic != kAckMagic)) {
        return false;
    }
    if (magic == kNetplayHelloMagic) { // (its session, which its ticks come under; never a join to player 1)
        if (got == (int) sizeof(NetplayHello)) {
            std::memcpy(&LinkPeer(px).peer_hello, data, sizeof(NetplayHello));
            LinkPeer(px).peer_hello_got = true;
            if (!meet->joined && !meet->over) { // (over: its next link's, his to take)
                LinkPeer(px).last_peer_session = LinkPeer(px).peer_hello.session;
            }
            // (coop-newcopy3: a game started anew says or answers none of the last one's words: the meeting ends here, and the one left hears it from
            // player 1. It would have waited for that answer for good, the new game's Hellos taken for the meeting's)
            const std::uint32_t was = meet->copies[meet->leaver == sender ? 0 : 1], now = LinkPeer(px).peer_hello.copy;

            if (meet->over && !meet->ended && was != 0 && now != 0 && now != was) {
                std::fprintf(stderr, "netplay: star: meeting: %02x is a new game since it was left: it ends [link tick %lld]\n", (unsigned) CopyBit(sender), (long long) g_link.tick);
                meet->ended = true;
                meet->anew |= CopyBit(sender);
                if (meet->leaver == sender && (meet->linked & CopyBit(other)) != 0) {
                    MeetGaveUpSay(other.get());
                }
            }
        }
        return true;
    }
    if (magic == kMagic) { // (its ticks: relayed, RelayTargets)
        return false;
    }
    if (!AmongPassed(kLonePassed, magic) || (magic == kCtlMagic && !CtlPassed(data, got))) {
        return false;
    }
    // (coop-v04-meetproto: over, it ends as the leave's answer passes back to the one that left: the channel's own answer, no clock. It ended a
    // second on)
    // coop-newcopy3: an answer that holds the leave. A leave said with a word for player 1 before it (where its sender is) is held at the other end for
    // that gap, and answered as not come yet: the meeting ended there, the leave said again was player 1's, and the other one waited for good.
    // Whatever session it comes under: the other one closes on the leave, and may answer it said again under its next.
    // DC_NETPLAY_MUTATE=leave_any_answer (twin): any answer, as before.
    if (MeetAnswered(*meet, magic, data, got)) {
        meet->ended = true;
    }
    std::uint32_t session;

    std::memcpy(&session, (const unsigned char *) data + 8, 4);
    if (session != LinkPeer(px).peer_hello.session) {
        std::uint32_t epoch = 0, seq = 0;

        // (coop-newcopy3: the leave this meeting waits to see answered, said again after its sender's next Hello: the reader kept it back)
        if (meet->over && meet->leaver == sender && magic == kCtlMagic && CtlNumber(data, got, epoch, seq) && epoch == meet->leave_epoch && seq == meet->leave_seq) {
            PassAsHis(PeerOfPlayer(other.get()), (const unsigned char *) data, got, g_link.session);
        }
        return true; // (an earlier link's)
    }
    LinkPeer(px).word_at = std::chrono::steady_clock::now();
    if (const std::uint32_t word = PassedWord(magic, data, got); word == kLeaveMagic) {
        if (!meet->over) {
            MeetLeft(px, *meet, sender, other.get(), data, got);
            meet->ended = (meet->linked & CopyBit(other)) == 0; // (the other never linked: nobody to answer it)
        }
    } else if (word != kBusyMagic && word != 0) { // (a Busy, or an answer alone, says no link)
        meet->linked |= CopyBit(sender);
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
    // Test hook (DC_NETPLAY_TEST_BACK_STOP=MS, coop-backpieces): this copy's game thread stops MS here, once, as a slow frame of its own would: the socket
    // reader goes by the plan with that meeting in it while the leader's pieces come.
    if (COOP_LOCAL_FN(test) static int stop = TestEnvInt("DC_NETPLAY_TEST_BACK_STOP", 0); stop > 0) {
        if (coop::MaybePlayer other; LoneMeetOf(sender, other) != nullptr) {
            std::fprintf(stderr, "netplay: test: this copy stops %d ms as the word of the way back from %02x is read, its meeting with %02x still on\n", stop, (unsigned) CopyBit(sender),
                         (unsigned) CopyBit(other));
            std::this_thread::sleep_for(std::chrono::milliseconds(std::exchange(stop, 0)));
        }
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
    if (Meet &meet = g_meets[arriver.slot()]; meet.floor_scene < 0) {
        meet.floor_scene = g_link.peers[k].peer_hello.floor_scene != 0 || theirs.floor_scene != 0 ? 1 : 0;
    }
    hello.floor_scene = (std::uint8_t) g_meets[arriver.slot()].floor_scene;
    NetSocketSendTo(k, &hello, sizeof hello);
}

// (the host) this player's copy hears that the link it is in is given up: it plays on apart, and links again.
void MeetGaveUpSay(coop::PlayerNum player) {
    if (const int k = PeerOfPlayer(player); k >= 0) {
        [[maybe_unused]] const PeerIx px = PeerIx::Of(k);

        JoinGaveUpSay(px);
    }
}

bool SamePlace(const coop::Where &a, const coop::Where &b) {
    return a.kind == b.kind && a.map == b.map && a.floor == b.floor && a.half == b.half && a.room == b.room;
}

// coop-sixstall: two lone players are to meet in one place. One of them gone from there before it linked, or linked with player 1 instead, and the
// meeting is off for both: whoever linked for it hears so, and each meets whoever is where it is now. It went on 40 s, wherever they were.
// DC_NETPLAY_MUTATE=meet_outlives_place (twin): as before.
void MeetOffIfLeft(PeerIx px, Meet &meet, coop::PlayerNum arriver, coop::PlayerNum first) {
    if (meet.joined || meet.over || NetplayMutated("meet_outlives_place")) {
        return;
    }
    for (const coop::PlayerNum p : {arriver, first}) {
        if (!meet.lone && p == first) { // (coop-groupleave: into a group: the arriver alone, the group plays on)
            continue;
        }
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
            if ((meet.lone || q == arriver) && ((meet.linked & CopyBit(q)) != 0 || (his && q == p))) {
                MeetGaveUpSay(q);
            }
        }
        meet.over = true;
        meet.ended = true; // (each linked one heard so on the channel: it ends now. It went on a second, or ended at once when nobody had linked)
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
        hello.floor_scene = g_link.peers[k].peer_hello.floor_scene; // coop-soakf7: (its own: it leads a group of one)
        NetSocketSendTo(k, &hello, sizeof hello);
        g_coming.hello_at = now;
    }
    // (coop-v04-meetproto: he left its place before he came in: it plays on apart, at once. It was 10 s from his coming, wherever he was)
    if (coop::Where his, its; !RootCatch().c.active && CoopWorldsWhere(coop::kHost, &his) && CoopWorldsWhere(first, &its) && !SamePlace(his, its)) {
        std::fprintf(stderr, "netplay: star: player 1 left before he came in to %02x: it plays on apart [link tick %lld]\n", (unsigned) CopyBit(first), (long long) g_link.tick);
        HostlessOneEnd(first);
        g_coming = Coming{};
    }
}

} // namespace

namespace netplay_internal {

bool ComingTo(coop::PlayerNum player) {
    return g_coming.first == player;
}

// The host: player's sums are this lockstep's from tick on (INT64_MAX: none till it joins it, or he joins its).
void SumsCountFrom(coop::PlayerNum player, std::int64_t tick) {
    g_link.sums_from[player.slot()] = tick;
}
bool SumsLeftOut(coop::PlayerNum player) {
    return g_link.sums_from[player.slot()] == INT64_MAX;
}

void MeetByHost(coop::PlayerNum first) {
    {
        [[maybe_unused]] const PeerIx px = PeerIx::Of(PeerOfPlayer(first));

        PeerLinkFresh(px);
    }
    g_link.said_copies[first.slot()] = 0;
    SumsCountFrom(first, INT64_MAX);
    g_link.star_left &= (std::uint8_t) ~CopyBit(first);
    HostlessGroupAdd(CopyBit(first));
    g_coming = Coming{first, {}};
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

void HostlessFromHere(PeerIx px, const char *why) {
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
    if (g_link.player.host()) { // on to the arriver, as this copy's own: by the socket reader (MeetPassBy); a Hello kept for the tests' again
        const std::uint32_t host = (std::uint32_t) coop::kHost.slot() + 1; // (the wire's number)
        std::uint32_t       magic = 0;

        std::memcpy(&magic, buffer, 4);
        if (Meet &meet = g_meets[to.get().slot()]; meet.on && !meet.lone && g_link.served_by[to.get().slot()] == from.get() && MeetAnswered(meet, magic, buffer, got)) {
            meet.ended = true; // (coop-groupleave: the leader holds the arriver's leave)
        }
        if (magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello)) {
            std::memcpy(buffer + 4, &host, 4);
            std::memcpy(buffer + offsetof(NetplayHello, session), &g_link.session, 4);
            std::memcpy(&g_test_passed, buffer, sizeof g_test_passed);
            g_test_passed.copy = 0; // (as it was passed on: PassedStampsOff)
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

bool ViaPassBack(PeerIx px, int from, std::uint32_t magic, const void *data, int got) {
    const coop::MaybePlayer sender = from >= 0 && from < kNetSocketPeers ? g_link.peers[from].player : coop::MaybePlayer{};

    if (!g_link.player.host() || !g_link.up || !sender.joiner()) {
        return false;
    }
    if (MeetEndsByBack(sender.get(), magic, data, got)) {
        return false;
    }
    if (coop::MaybePlayer other; LoneMeetOf(sender.get(), other) != nullptr) {
        return MeetPass(px, sender.get(), magic, data, got);
    }
    Meet &meet = g_meets[sender.get().slot()];

    if (!meet.on || got + (int) sizeof(Via) > kPassMax) {
        return false;
    }
    if (!AmongPassed(kViaPassed, magic) || (magic == kCtlMagic && !CtlPassed(data, got))) {
        return false; // (its ticks: relayed, RelayTargets; its worlds' words: this copy's; a Ctl answering him or carrying his own words)
    }
    // (to the copy that serves it, behind a Via: by the socket reader, MeetPassBy)
    LinkPeer(px).word_at = std::chrono::steady_clock::now();
    // (a Hello heard is the arriver's session, which its ticks come under: kept as any Hello of its is)
    if (magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello)) {
        std::memcpy(&LinkPeer(px).peer_hello, data, sizeof(NetplayHello));
        LinkPeer(px).peer_hello_got = true;
        // (a game started anew, with or without a leave before it: MeetPass's rule)
        if (!meet.joined && !meet.ended && meet.copies[0] != 0 && LinkPeer(px).peer_hello.copy != 0 && LinkPeer(px).peer_hello.copy != meet.copies[0]) {
            meet.over = meet.ended = true;
            meet.anew |= CopyBit(sender.get());
        }
    }
    // coop-groupleave: the arriver gives its join up, or quits: the leader answers that (ViaTake), and the meeting is over here too. Only the leader
    // knew: the arriver stayed in the group on this copy, what it said next went to the leader for good, and it never linked with player 1.
    // DC_NETPLAY_MUTATE=group_leave_unheard (twin): passed on and no more, as before.
    if (const std::uint32_t word = PassedWord(magic, data, got); !meet.joined && word == kLeaveMagic && g_link.served_by[sender.get().slot()].has() &&
                                                                 !NetplayMutated("group_leave_unheard")) {
        Busy leave{};

        if (CtlBusy(data, got, leave) && leave.unused != kLeaveGaveUp && leave.unused != kLeaveWentOn && (leave.unused & kCatchBit) == 0) { // (it leaves the game: HostlessWatch takes it out and names it)
            LinkPeer(px).peer_left = true;
            LinkPeer(px).peer_apart_at = -1;
        } else {
            MeetLeft(px, meet, sender.get(), g_link.served_by[sender.get().slot()].get(), data, got);
        }
    } else if (word != kNetplayHelloMagic && word != kBusyMagic && word != 0) { // (its link's own words)
        meet.linked |= CopyBit(sender.get());
    }
    return true;
}

// coop-v04-relay (design part 6, step 6.3): the game thread's meetings as the relay plan carries them (RelayPlanNow, each Receive's end).
void MeetPlanNow(MeetPlan &plan) {
    plan = MeetPlan{};
    plan.up = g_link.player.host() && g_link.up;
    for (const coop::PlayerNum p : coop::Joiners()) {
        const Meet             &meet = g_meets[p.slot()];
        const coop::MaybePlayer first = g_link.served_by[p.slot()];

        plan.served_by[p.slot()] = first;
        if (meet.on && meet.lone && first.has()) { // (LoneMeetOf's: the first meeting found, in the players' order)
            for (const auto &[one, other] : {std::pair{p, first.get()}, std::pair{first.get(), p}}) {
                if (plan.lone_other[one.slot()].none()) {
                    plan.lone_other[one.slot()] = other;
                    plan.lone_joined[one.slot()] = meet.joined;
                    plan.lone_number[one.slot()] = meet.number;
                }
            }
        } else if (meet.on) {
            plan.via_on[p.slot()] = true;
            plan.via_over[p.slot()] = meet.over;
        }
    }
    for (int k = 0; k < kNetSocketPeers; k++) {
        plan.hello_session[k] = g_link.peers[k].peer_hello.session;
    }
}

// coop-backpieces: by player, the meeting (Meet::number) in which its copy's word that it serves player 1's way back came by, as the reader read it; and the
// one whose pieces it said it kept.
static std::atomic<std::uint32_t> g_reader_back[coop::kMaxPlayers] = {}, g_reader_kept[coop::kMaxPlayers] = {}; // role: by_number (whose copy sent it)
COOP_LOCAL(g_reader_back, "this copy's link: the joins it passes on (transport)");
COOP_LOCAL(g_reader_kept, "this copy's link: the joins it passes on (transport)");

// The passing on of one datagram by plan: on the socket reader's thread (the game thread's only for one the plan could not judge), reading the
// plan and sending, nothing else (one rule for every player's: ViaTake's, MeetPass's and ViaPassBack's decisions, their sends here).
bool MeetPassBy(const MeetPlan &plan, const int (&peer_of)[coop::kMaxPlayers], std::uint32_t session, int from_peer, coop::MaybePlayer sender,
                std::uint32_t heard_session, const unsigned char *data, int got) {
    const std::uint32_t host = (std::uint32_t) coop::kHost.slot() + 1; // (the wire's number)
    std::uint32_t       magic = 0;
    unsigned char       out[kPassMax];

    if (!plan.up || got < 12) {
        return false;
    }
    std::memcpy(&magic, data, 4);
    if (magic == kViaMagic) { // (ViaTake's: from the copy that serves the arriver, on to it as this copy's own)
        Via head;

        if (got < (int) (sizeof head + 12)) {
            return false;
        }
        std::memcpy(&head, data, sizeof head);
        const coop::MaybePlayer from = OfBit(head.from);
        const coop::MaybePlayer to = OfBit(head.to);
        const int               n = got - (int) sizeof head;

        if (!from.joiner() || !to.joiner() || !(plan.served_by[to.get().slot()] == from.get())) {
            return false;
        }
        const int k = peer_of[to.get().slot()];

        std::memcpy(out, data + sizeof head, (std::size_t) n);
        std::memcpy(&magic, out, 4);
        std::memcpy(out + 4, &host, 4);
        std::memcpy(out + (magic == kNetplayHelloMagic && n == (int) sizeof(NetplayHello) ? offsetof(NetplayHello, session) : 8), &session, 4);
        PassedStampsOff(out, n, true);
        if (k >= 0) {
            NetSocketSendTo(k, out, (std::size_t) n);
        }
        return true;
    }
    if (!sender.joiner() || from_peer < 0 || from_peer >= kNetSocketPeers) {
        return false;
    }
    if (magic == kNetplayHelloMagic && got == (int) sizeof(NetplayHello) && !NetplayMutated("meet_keeps_back")) { // (MeetEndsByBack's: the game thread's)
        NetplayHello hello;

        std::memcpy(&hello, data, sizeof hello);
        if (hello.start_mode == kStarBack) {
            g_reader_back[sender.get().slot()] = plan.lone_number[sender.get().slot()];
            return false;
        }
    }
    const int s = sender.get().slot();

    if (plan.lone_other[s].has()) { // (MeetPass's: on to the other one as this copy's own)
        if (got > kPassMax) {
            PassTooLongSay(magic, got);
            return false;
        }
        if ((plan.lone_joined[s] && magic != kNetplayHelloMagic && magic != kChunkMagic && magic != kAckMagic) || !AmongPassed(kLonePassed, magic) ||
            (magic == kCtlMagic && !CtlPassed(data, got))) {
            return false;
        }
        std::uint32_t said;

        std::memcpy(&said, data + 8, 4);
        if (said != plan.hello_session[from_peer] && said != heard_session) {
            return false; // (an earlier link's)
        }
        // coop-backpieces: this player's copy has said that it serves player 1's way back: the pieces it sends from there on are his, though the plan still
        // has the meeting (till this copy's next Receive). Passed on, the other one took his state for its own, its merge fell apart, and all three stood
        // for good. This meeting's alone: the other one's next join has a new number. DC_NETPLAY_MUTATE=back_pieces_passed (twin): passed on, as before.
        if (magic == kChunkMagic && plan.lone_number[s] != 0 && g_reader_back[s].load() == plan.lone_number[s]) {
            if (g_reader_kept[s].exchange(plan.lone_number[s]) != plan.lone_number[s]) {
                std::fprintf(stderr, "netplay: star: meeting: pieces of %02x come after its word of the way back, its meeting with %02x still on\n", (unsigned) CopyBit(sender.get()),
                             (unsigned) CopyBit(plan.lone_other[s]));
            }
            if (!NetplayMutated("back_pieces_passed")) {
                return false;
            }
        }
        const int k = peer_of[plan.lone_other[s].get().slot()];

        PassAsHis(k, data, got, session);
        return true;
    }
    if (!plan.via_on[s] || !AmongPassed(kViaPassed, magic) || (magic == kCtlMagic && !CtlPassed(data, got))) {
        return false;
    }
    if (got + (int) sizeof(Via) > kPassMax) {
        PassTooLongSay(magic, got);
        return false;
    }
    if (plan.via_over[s] && magic == kNetplayHelloMagic) { // (coop-groupleave: it left: its next link's is not the leader's)
        return true;
    }
    const coop::MaybePlayer first = plan.served_by[s]; // (ViaPassBack's: to the copy that serves it, behind a Via)
    const Via               head{kViaMagic, CopyBit(sender.get()), first.has() ? CopyBit(first.get()) : 0u, 0};
    const int               k = first.has() ? peer_of[first.get().slot()] : -1;

    std::memcpy(out, &head, sizeof head);
    std::memcpy(out + sizeof head, data, (std::size_t) got);
    PassedStampsOff(out + sizeof head, got, false); // (its own Hello: its own stamp)
    if (k >= 0) {
        NetSocketSendTo(k, out, sizeof head + (std::size_t) got);
    }
    return true;
}

// The host, each tick his link is up: two lone players told to link till they have; a meeting over once its arriver plays there.
void MeetServe(PeerIx px) {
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
            MeetOffIfLeft(px, meet, p, first.get());
        }
        // (coop-v04-meetproto: it ends by its words: the arriver's In (NetplayMeetEnded), a leave answered (MeetPass), either one out of the
        // place (MeetOffIfLeft) or of the group. It ended by a clock: 40 s if never joined, 5 s once joined, 1 s once over)
        if (first.none() || (g_link.hostless & CopyBit(first)) == 0 || (g_link.hostless & CopyBit(p)) == 0 || (meet.over && meet.ended)) {
            if (!meet.joined) {
                std::fprintf(stderr, "netplay: star: meeting: the join of %02x into the group of %02x is given up [link tick %lld]\n", (unsigned) CopyBit(p), (unsigned) CopyBit(first), (long long) g_link.tick);
                const std::uint8_t out = (std::uint8_t) (CopyBit(p) | (meet.lone && first.has() ? CopyBit(first) : 0));

                if (!meet.lone && first.has()) { // (coop-groupquit: however it ended: the group's leader may not have heard)
                    HostlessJoinOff(p, first.get());
                }
                // (coop-groupleave: apart from him, to be taken back: who is still of the group. Not a game started anew, nor one that quit
                // (HostlessWatch took it out): marked so, its next join was refused, here and in the lobby)
                for (const coop::PlayerNum q : coop::Joiners()) {
                    if ((out & ~meet.anew & CopyBit(q)) != 0 && RosterHostless().has(q)) {
                        g_link.star_left |= CopyBit(q);
                    }
                }
                g_link.star_left &= (std::uint8_t) ~(out & meet.anew);
                g_link.hostless &= (std::uint8_t) ~out;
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
                CloseGroupOver(RootCatch(), px, "the meeting is over: every player apart");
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
    const bool                                   joining = g_link.up && ((RootCatch().c.active && SendsState(RootCatch())) || StarJoinAny() || NetplayMeeting() != 0);

    if (joining && after < 0) {
        worst = ticks = rests = 0;
        last = now;
    }
    after = joining ? 60 : after; // (a second on from when both play)
    if (after >= 0 && g_link.player.has()) {
        const InputPadState &pad = g_link.synced[g_link.player.get().slot()];

        const long long gap = std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count();

        // (v04 catchupspeed: where a long gap went: the netplay tick's own time, its pad waits, and the game thread's longest wait for the
        // socket's send lock (the piece thread's burst held it; NetSocketSendWaitTake) between the two ticks)
        const NetplayCostTotals costs = NetplayCosts();
        COOP_LOCAL_FN(log) static NetplayCostTotals costs_last{};
        COOP_LOCAL_FN(log) static double            lock_most = 0.0;
        COOP_LOCAL_FN(log) static long long         own_most = 0, own_at = 0;
        const double                                lock = NetSocketSendWaitTake();
        const double                                tick = costs.tick_ms - costs_last.tick_ms;
        // (the last netplay tick's own work: its time less its waits for the others' pads, which are theirs and the link's. The no-hitch bar
        // this copy's code answers for; the whole gap also holds the game's step, its frame and what else the machine runs)
        const long long                             own = ticks == 0 ? 0 : (long long) (tick - (costs.wait_ms - costs_last.wait_ms) + 0.5);

        lock_most = ticks == 0 ? lock : std::max(lock_most, lock);
        own_at = ticks == 0 || own > own_most ? (long long) g_link.tick : own_at;
        own_most = ticks == 0 ? own : std::max(own_most, own);
        if (gap >= 40 && ticks > 0) {

            std::fprintf(stderr, "netplay: there first: a %lld ms gap before link tick %lld [t %lld]: netplay tick %.0f ms (pads %.0f, the send lock at most %.1f), "
                                 "the rest %.0f\n", gap, (long long) g_link.tick, LogMs(), tick, costs.wait_ms - costs_last.wait_ms, lock, (double) gap - tick);
        }
        costs_last = costs;
        worst_at = gap > worst ? (long long) g_link.tick : worst_at;
        worst = std::max(worst, gap);
        ticks++;
        // (DC_NETPLAY_MUTATE=serve_tick_stall, the twin of the rows' no-hitch checks: one netplay tick 60 ms long, 30 ticks into a join)
        if (ticks == 30 && NetplayMutated("serve_tick_stall")) {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
        }
        rests += pad.buttons == 0 && std::abs((int) pad.left_x - 128) <= 40 && std::abs((int) pad.left_y - 128) <= 40;
        if (--after < 0) {
            std::fprintf(stderr, "netplay: there first: %02x's copy while another joined, %lld ticks: the worst gap %lld ms (before link tick %lld), its own pad at rest on %lld, the send lock waited at most %.1f ms, "
                                 "the worst netplay tick's own %lld ms (before link tick %lld) [link tick %lld]\n",
                         (unsigned) CopyBit(g_link.player), ticks, worst, worst_at, rests, lock_most, own_most, own_at, (long long) g_link.tick);
        }
    }
    last = now;
}

void MeetForget() {
    g_link.meet_copies = 0;
    g_coming = Coming{};
    for (const coop::PlayerNum p : coop::Joiners()) {
        g_meets[p.slot()] = Meet{};
        g_accepted[p.slot()] = Accepted{};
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

    if (coop::MaybePlayer other; !g_link.player.host() || kf < 0 || ka < 0 || g_meets[arriver.slot()].on || RootCatch().c.active || LoneMeetOf(first, other) != nullptr ||
                                 LoneMeetOf(arriver, other) != nullptr) {
        // (test_hubload's third arriving: player 2 never taken into the group of 3 and 4, 3 runs in 8: which of these holds it, said as it changes)
        const int        why = (kf < 0 || ka < 0 ? 1 : 0) | (g_meets[arriver.slot()].on ? 2 : 0) | (RootCatch().c.active ? 4 : 0) |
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
            PeersTradePlaces(0, kf);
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
            [[maybe_unused]] const PeerIx px = PeerIx::Of(k);

            PeerLinkFresh(px);
            g_link.said_copies[p.slot()] = 0;
            SumsCountFrom(p, INT64_MAX);
            g_link.star_left &= (std::uint8_t) ~CopyBit(p);
        }
    }
    HostlessGroupAdd((std::uint8_t) (HostlessGroupOf(first) | CopyBit(first) | CopyBit(arriver)));
    g_link.served_by[arriver.slot()] = first;
    g_meets[arriver.slot()] = Meet{};
    g_meets[arriver.slot()].on = true;
    g_meets[arriver.slot()].lone = lone;
    if (COOP_LOCAL_FN(own) static std::uint32_t count = 0; lone) {
        g_meets[arriver.slot()].number = ++count;
    }
    g_meets[arriver.slot()].at = std::chrono::steady_clock::now();
    g_meets[arriver.slot()].copies[0] = ka >= 0 && ka < kNetSocketPeers ? g_link.peers[ka].copy : 0;
    CoopWorldsWhere(arriver, &g_meets[arriver.slot()].place[0]);
    CoopWorldsWhere(first, &g_meets[arriver.slot()].place[1]);
    std::fprintf(stderr, "netplay: star: meeting: %02x came where %02x was first, player 1 elsewhere: they become one group [link tick %lld]\n", (unsigned) CopyBit(arriver), (unsigned) CopyBit(first),
                 (long long) g_link.tick);
}

// coop-v04-meetproto: the host, each tick (the worlds' MeetWordsTick): the meetings accepted open as soon as NetplayMeet takes them, while both
// players are where it was accepted
void NetplayMeetOpenAccepted() {
    if (!g_link.player.host()) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) { // (coop-v04-meetproto: an accepted meeting, while both are where it was accepted)
        Accepted   &a = g_accepted[p.slot()];
        coop::Where at, its;

        if (a.first.none() || g_meets[p.slot()].on) {
            a = g_meets[p.slot()].on ? Accepted{} : a;
            continue;
        }
        if (!CoopWorldsWhere(p, &at) || !SamePlace(at, a.place) || !CoopWorldsWhere(a.first.get(), &its) || !SamePlace(its, a.place)) {
            std::fprintf(stderr, "netplay: star: meeting: %02x and %02x are no longer in the place it was accepted in: not opened [link tick %lld]\n",
                         (unsigned) CopyBit(p), (unsigned) CopyBit(a.first), (long long) g_link.tick);
            a = Accepted{};
            continue;
        }
        NetplayMeet(a.first.get(), p);
    }
}

// coop-v04-meetproto: the host passed on the arriver's Accept of its first's offer: their meeting opens (MeetServe, as soon as NetplayMeet can)
void NetplayMeetAccepted(coop::PlayerNum first, coop::PlayerNum arriver) {
    if (!g_link.player.host() || first == arriver) {
        return;
    }
    Accepted a{first, {}};

    if (!CoopWorldsWhere(arriver, &a.place)) {
        return;
    }
    std::fprintf(stderr, "netplay: star: meeting: %02x accepted the offer of %02x: their meeting opens [link tick %lld]\n", (unsigned) CopyBit(arriver),
                 (unsigned) CopyBit(first), (long long) g_link.tick);
    g_accepted[arriver.slot()] = a;
    NetplayMeetOpenAccepted();
}

// coop-v04-meetproto: the host passed on the arriver's In (it plays in its first's lockstep: the meeting is over, what its copy sends from here is
// its group's) or its Decline (it left: the meeting is off for both)
void NetplayMeetEnded(coop::PlayerNum arriver, bool in) {
    if (!g_link.player.host()) {
        return;
    }
    g_accepted[arriver.slot()] = Accepted{};
    Meet &meet = g_meets[arriver.slot()];

    if (!meet.on) {
        return;
    }
    if (in) {
        MeetOver(arriver);
        return;
    }
    if (!meet.joined && !meet.over) {
        std::fprintf(stderr, "netplay: star: meeting: %02x declined it before they played together: off for both [link tick %lld]\n", (unsigned) CopyBit(arriver),
                     (long long) g_link.tick);
        for (const coop::PlayerNum q : {arriver, g_link.served_by[arriver.slot()].has() ? g_link.served_by[arriver.slot()].get() : arriver}) {
            if ((meet.linked & CopyBit(q)) != 0) {
                MeetGaveUpSay(q);
            }
        }
        meet.over = true;
        meet.ended = true;
    }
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
