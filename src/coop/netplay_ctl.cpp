// coop-v04-answered (v0.4 item 5A, debug\scratch\v04\designs.md part A; netreview row 9): one answered channel for every control word.
// Before, each word survived loss its own way: a give-up said 3 times in a row, a Leave 3 times and again to each packet after a split, a
// member out of the host-less group 5 times, an ask for a fresh state set and a refused state set every 200 ms while their state lasted, a
// wait-to-join to each Hello, the worlds' leaving resent every 60 ms till its own answer (at most 1 s). A burst lost whole was lost for good.
// Now every one is a word on its peer's channel: numbered (seq, per outbox epoch), answered (the highest seq held in order), sent again
// every max(50 ms, 1.5 round trips) till answered, delivered in order and once, then read by the very code that read it alone before
// (the receive pass takes it as if it had come alone: CtlNext). The channel lives in the Peer: a peer forgotten (Peer{}) settles it, and
// a new player at a peer begins a new outbox. Player 1's copy passes a meeting's words on as it passed them alone (MeetPassBy: the
// word's own magic decides; an answer to player 1 is his own), so the seq runs end to end between the two players.
// DC_NETPLAY_MUTATE=ctl_unanswered (twin): each word sent once, never again (a lost word is lost, the class this channel ends).
#include "coop/netplay_internal.hpp"
#include "coop/coop_state.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <random>
#include <vector>

namespace {

#pragma pack(push, 1)
struct CtlHead {
    std::uint32_t magic;   // kCtlMagic
    std::uint32_t player;  // (the word's own player and session, rewritten on the way as the word's were: MeetPassBy)
    std::uint32_t session;
    std::uint32_t epoch;   // the sender's outbox (0: an answer alone)
    std::uint32_t seq;
    std::uint32_t base;    // the sender's oldest word not yet answered (those before it were answered: by whoever held them)
    std::uint32_t ack_epoch; // (an answer) the outbox it answers, and the highest seq held of it in order
    std::uint32_t ack;
    std::uint32_t copy;     // coop-newcopy: the sender's copy (OwnCopy), 0 not said
    std::uint32_t to_copy;  // (a word) the copy it is for, 0 not known yet: another copy in that seat takes none of it
    std::uint32_t stamp_ms; // the word's first send (LogMs, one clock on one PC: the delivery's latency in the tests' logs)
    std::uint8_t  from;    // the sender's player (the wire's number; never rewritten)
    std::uint8_t  to;      // (an answer) the player whose words it answers
    std::uint16_t len;     // the word's bytes, after the head
};
#pragma pack(pop)
static_assert(sizeof(CtlHead) == 48);

constexpr int         kCtlWordMax = 512;
constexpr std::size_t kCtlInFlight = 8192; // (bytes sent and not yet answered, per peer)
constexpr int         kCtlHeldMax = 256;   // (words held ahead of a gap, per sender)

std::mutex g_ctl_lock;
COOP_LOCAL(g_ctl_lock, "this copy's link: its control channel (transport)");
std::uint32_t g_ctl_epochs = 0;
COOP_LOCAL(g_ctl_epochs, "this copy's link: its control channel (transport)");
} // namespace
namespace netplay_internal {
std::deque<CtlReady> g_ctl_ready; // (under g_ctl_lock)
COOP_LOCAL(g_ctl_ready, "this copy's link: its control channel (transport)");
} // namespace netplay_internal
namespace {

std::uint32_t NewEpoch() {
    if (g_ctl_epochs == 0) {
        std::random_device seed;

        g_ctl_epochs = (std::uint32_t) seed() ^ (std::uint32_t) std::chrono::steady_clock::now().time_since_epoch().count();
    }
    g_ctl_epochs += 0x9E3779B9u;
    return g_ctl_epochs == 0 ? 1 : g_ctl_epochs;
}

// A player's wire number (0 nobody): the channel's from and to bytes, and its lines
std::uint8_t WireOf(coop::MaybePlayer p) {
    return (std::uint8_t) (p.has() ? p.get().slot() + 1 : 0);
}

std::uint8_t OwnWire() {
    return WireOf(g_link.player);
}

// coop-newcopy: this copy's stamp as its words say it: none while its seat is not named (its player is a guess then: another player's words)
std::uint32_t OwnCopy() {
    return NetplayCtlUnseated() ? 0 : NetplayCopyStamp();
}

// The words whose layout is a Busy's: player and session at 4 and 8, which player 1's copy rewrites as it passes them (MeetPassBy).
bool BusyLaid(std::uint32_t magic) {
    return magic == kLeaveMagic || magic == kRestartMagic || magic == kSnapRefusedMagic || magic == kHostlessOutMagic || magic == kStarWaitMagic;
}

double ResendMs(const Peer &peer) {
    const double rtt = peer.rtt_avg_ms > 0 ? peer.rtt_avg_ms : peer.hello_rtt_ms > 0 ? peer.hello_rtt_ms : 0.0;

    return std::max(50.0, 1.5 * rtt);
}

void SendWord(int k, const CtlOut &word) {
    unsigned char out[sizeof(CtlHead) + kCtlWordMax];
    CtlHead       head{};
    const Peer   &peer = g_link.peers[k];

    head.magic = kCtlMagic;
    std::memcpy(&head.player, word.bytes.data() + 4, 4);
    std::memcpy(&head.session, word.bytes.data() + 8, 4);
    head.epoch = peer.ctl.epoch;
    head.seq = word.seq;
    head.base = peer.ctl.out.empty() ? word.seq : peer.ctl.out.front().seq;
    head.copy = OwnCopy();
    head.to_copy = peer.ctl.to == peer.copy_of && !NetplayMutated("new_copy_unseen") ? peer.copy : 0;
    head.stamp_ms = (std::uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(word.first.time_since_epoch()).count();
    head.from = OwnWire();
    head.len = (std::uint16_t) word.bytes.size();
    std::memcpy(out, &head, sizeof head);
    std::memcpy(out + sizeof head, word.bytes.data(), word.bytes.size());
    NetSocketSendTo(k, out, sizeof head + word.bytes.size());
}

void SendAnswer(int k, int from) {
    CtlIn  &in = g_link.peers[k].ctl.in[from];
    CtlHead head{};

    head.magic = kCtlMagic;
    head.player = OwnWire();
    head.session = g_link.session;
    head.ack_epoch = in.epoch;
    head.ack = in.next - 1;
    head.copy = OwnCopy();
    head.from = OwnWire();
    head.to = (std::uint8_t) from;
    NetSocketSendTo(k, &head, sizeof head);
    in.ack_due = false;
}

// coop-newcopy: the one place that says whose copy is at a peer: the stamp its Hello and every head on this channel carry, one a run of the game and one more after each Quit Game. A friend
// whose game stopped and who came back to their seat was the same player at the same peer, so the outbox went on in the middle, and what the last
// copy had been told (where player 1 is, his offer to join) was never told to the new one: it never linked. Another stamp is another copy: a new outbox (every
// ticket of the last is gone, so its caller says it again), and the worlds forget what they heard of the last (CoopWorldsNewCopy). The same stamp
// after a silence, from any address, is the same copy: nothing is forgotten, the outbox goes on and says again what was not answered.
// DC_NETPLAY_MUTATE=new_copy_unseen (twin): by its player alone, as before. (g_ctl_lock held)
// (by player too: a peer forgotten in between knows no copy, and the worlds still hold what they heard of that player's last one)
std::uint32_t g_copy_of[coop::kMaxPlayers] = {}; // role: by_number (the player whose copy it is)
COOP_LOCAL(g_copy_of, "this copy's link: the copy last heard of each player (transport)");
void CopyAt(int k, coop::MaybePlayer player, std::uint32_t copy) {
    Peer &peer = g_link.peers[k];

    if (copy == 0 || player.none() || !(peer.player == player)) {
        return;
    }
    std::uint32_t &last = g_copy_of[player.get().slot()];
    const bool     told = peer.copy_of == player && peer.copy != 0 && peer.copy != copy, heard = last != 0 && last != copy;

    peer.copy = copy;
    peer.copy_of = player;
    last = copy;
    if ((!told && !heard) || NetplayMutated("new_copy_unseen")) {
        return;
    }
    std::fprintf(stderr, "ctl: a new copy of player %d is at peer %d: %s (%zu of the last one's words not answered) [t %lld]\n", (int) WireOf(player), k,
                 told ? "what the last one was told is told again" : "its peer is new too", peer.ctl.out.size(), LogMs());
    if (told) {
        peer.ctl.epoch = 0; // (CtlSend begins another)
        peer.ctl.out.clear();
    }
    CoopWorldsNewCopy(player.get());
}

// An answer to this copy's words at peer k: what it holds goes.
void TakeAnswer(int k, const CtlHead &head) {
    CtlChannel &c = g_link.peers[k].ctl;
    const auto  now = std::chrono::steady_clock::now();

    if (head.to != OwnWire() || head.ack_epoch != c.epoch || c.epoch == 0) {
        return;
    }
    while (!c.out.empty() && c.out.front().seq <= head.ack) {
        const CtlOut &word = c.out.front();
        std::uint32_t magic = 0;

        std::memcpy(&magic, word.bytes.data(), 4);
        std::fprintf(stderr, "ctl: word %08x seq %u to player %d answered by player %d after %.0f ms, %d sends\n", (unsigned) magic, (unsigned) word.seq,
                     (int) WireOf(c.to), (int) head.from, std::chrono::duration<double, std::milli>(now - word.first).count(), word.sends);
        c.out.pop_front();
    }
}

void ResendDue(std::chrono::steady_clock::time_point now) {
    for (int k = 0; k < kNetSocketPeers; k++) {
        CtlChannel &c = g_link.peers[k].ctl;
        std::size_t flight = 0;
        const auto  gap = std::chrono::duration<double, std::milli>(ResendMs(g_link.peers[k]));

        for (CtlOut &word : c.out) {
            flight += word.bytes.size() + sizeof(CtlHead);
            if (flight > kCtlInFlight) {
                break;
            }
            if (word.sends == 0 || now - word.sent >= gap) {
                word.sends++;
                word.sent = now;
                SendWord(k, word);
            }
        }
    }
}

void AnswersDue() {
    for (int k = 0; k < kNetSocketPeers; k++) {
        for (int from = 0; from <= coop::kMaxPlayers; from++) {
            if (g_link.peers[k].ctl.in[from].ack_due) {
                SendAnswer(k, from);
            }
        }
    }
}

bool HeadOf(const void *data, int got, CtlHead &head) {
    if (got < (int) sizeof head) {
        return false;
    }
    std::memcpy(&head, data, sizeof head);
    return head.magic == kCtlMagic && head.len <= kCtlWordMax && (int) (sizeof head + head.len) <= got && head.from <= coop::kMaxPlayers &&
           (head.seq == 0 ? head.len == 0 : head.len >= 12);
}

// coop-lostwords test hook DC_NETPLAY_TEST_UNSEATED_WORD, a lobby's handed window's own (DC_NETPLAY_LOCAL_CHILD_ENV_PAD<n>): the kept red's
// order every run, two outboxes as player 2 on player 1's peer 0 before it knows player 2's address. -MS (seat 2's window): its first word
// at once, nothing in the lobby till 3 MS past it. MS (seat 3's): its first word MS late, nothing in the lobby (its table too: its seat
// not named) till 2 MS past it. 1 (seat 4's): its words wait for its seat (one stray outbox, not two: a third flips peer 0's back).
std::chrono::steady_clock::time_point &FirstWordAt() {
    COOP_LOCAL_FN(test) static std::chrono::steady_clock::time_point at{};

    return at;
}

int UnseatedWordMs() {
    static const int ms = TestEnvInt("DC_NETPLAY_TEST_UNSEATED_WORD", 0);

    return ms;
}
} // namespace

// coop-lostwords (the lost-words row's flake, 7 reds in 24: player 2 never taken in where player 3 was first): a lobby join's player is a
// guess (2) till the host's table names its seat. The handed windows of seats 3-6 said their place on this channel as player 2 then;
// player 1's copy, not knowing player 2's address yet, read them as peer 0's, player 2's own inbox there. A second outbox from one player
// is that player's new copy (CtlReceive), so player 2's own words after it were "the outbox before" and dropped, unanswered, for good: its
// place inside never numbered, it was never offered. A copy whose seat is not named says nothing on this channel (its caller says it
// again, as for an outbox gone: a word sent once its player is its own). Players 2-6 alike, a seat's window or a joiner from another PC.
// DC_NETPLAY_MUTATE=unseated_words (twin): said as player 2, as before.
bool NetplayCtlUnseated() {
    using namespace netplay_internal;

    return !g_link.player.host() && NetplayLobbyJoining() && !g_lobby_seat_named;
}

// coop-newcopy: Quit Game ends this copy's session with its game still open, and the counts of its words start over with the next one (CoopWorldsSessionEnded):
// to the others it is a new copy from there, as a game closed and started again is. EndSessionHere asks for the new stamp once its last words are out.
// (A join given up at the title starts no count over: the same copy.) DC_NETPLAY_MUTATE=quit_stamp_kept (twin): one stamp a run of the game, as before.
namespace {
std::atomic<std::uint32_t> g_copy_stamp = std::random_device{}() | 1u; // (the keepalive's thread reads it too)
COOP_LOCAL(g_copy_stamp, "this copy's link: which copy it is to the others (a run of the game, till its Quit Game)");
} // namespace

std::uint32_t NetplayCopyStamp() {
    return g_copy_stamp;
}

void NetplayCopyRenewed() {
    if (NetplayMutated("quit_stamp_kept")) {
        return;
    }

    std::uint32_t next = std::random_device{}() | 1u;

    if (next == g_copy_stamp) {
        next += 2; // (odd, so never 0)
    }
    g_copy_stamp = next;
    std::fprintf(stderr, "ctl: this copy's session is over: a new copy to the others from here\n");
}

// (the hook: seat 2's and seat 3's windows keep out of the lobby a while past their first word; at most 10 s)
bool NetplayTestLobbyLate() {
    COOP_LOCAL_FN(test) static std::chrono::steady_clock::time_point first_ask{};
    const int  v = UnseatedWordMs();
    const auto now = std::chrono::steady_clock::now();
    const auto at = FirstWordAt();

    if (v == 0 || v == 1) {
        return false;
    }
    first_ask = first_ask == std::chrono::steady_clock::time_point{} ? now : first_ask;
    if (now - first_ask > std::chrono::seconds(10)) {
        return false;
    }
    return at == std::chrono::steady_clock::time_point{} || now - at < std::chrono::milliseconds(v < 0 ? -3 * v : 2 * v);
}

namespace netplay_internal {

CtlTicket CtlSend(PeerIx px, const void *word, std::size_t size, bool lose_first) {
    if (size < 12 || size > (std::size_t) kCtlWordMax) {
        std::fprintf(stderr, "ctl: a word of %zu bytes refused (12 to %d)\n", size, kCtlWordMax);
        return {};
    }
    const bool first_word = FirstWordAt() == std::chrono::steady_clock::time_point{};

    FirstWordAt() = first_word ? std::chrono::steady_clock::now() : FirstWordAt();
    if (NetplayCtlUnseated() && (!NetplayMutated("unseated_words") || UnseatedWordMs() == 1)) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "ctl: this copy's seat is not named yet (its player a guess): its words wait for it [t %lld]\n", LogMs());
        }
        return {};
    }
    const bool late = first_word && UnseatedWordMs() > 1; // (the hook: seat 3's window's first word, held)

    std::lock_guard<std::mutex> hold(g_ctl_lock);
    Peer                       &peer = LinkPeer(px);
    CtlChannel                 &c = peer.ctl;
    const auto                  now = std::chrono::steady_clock::now();

    if (c.epoch == 0 || !(c.to == peer.player)) { // (a new player at this peer: its own outbox; the last one's words were not its)
        c.epoch = NewEpoch();
        c.to = peer.player;
        c.next = 1;
        c.out.clear();
    }
    CtlOut out;

    out.seq = c.next++;
    out.bytes.assign((const unsigned char *) word, (const unsigned char *) word + size);
    out.first = out.sent = now;
    out.sends = 1;
    std::uint32_t magic = 0;

    std::memcpy(&magic, word, 4);
    std::fprintf(stderr, "ctl: word %08x seq %u to player %d (peer %d) [t %lld]\n", (unsigned) magic, (unsigned) out.seq, (int) WireOf(peer.player),
                 px.k(), LogMs());
    if (late) { // (DC_NETPLAY_TEST_UNSEATED_WORD: its first send UnseatedWordMs late, by the resend's clock)
        out.sent = now + std::chrono::milliseconds(UnseatedWordMs());
        std::fprintf(stderr, "ctl: test: word seq %u, this window's first, sent %d ms late\n", (unsigned) out.seq, UnseatedWordMs());
    } else if (lose_first) { // (a test's lossy link: its first send lost on the way; the channel's own resend brings it)
        std::fprintf(stderr, "ctl: test: word seq %u's first send lost\n", (unsigned) out.seq);
    } else {
        SendWord(px.k(), out);
    }
    const CtlTicket ticket{c.epoch, out.seq};

    if (!NetplayMutated("ctl_unanswered")) {
        c.out.push_back(std::move(out));
    }
    return ticket;
}

// A word's state by its ticket: kCtlWaiting (out, not yet answered), kCtlAnswered, kCtlGone (its outbox is gone: its peer forgotten, or a new
// player there; the caller says it again if it still means it)
void CopyHeard(int k, coop::MaybePlayer player, std::uint32_t copy) {
    std::lock_guard<std::mutex> hold(g_ctl_lock);

    CopyAt(k, player, copy);
}

int CtlState(CtlTicket ticket) {
    std::lock_guard<std::mutex> hold(g_ctl_lock);

    for (const Peer &peer : g_link.peers) {
        if (ticket.epoch != 0 && peer.ctl.epoch == ticket.epoch) {
            const bool out = std::any_of(peer.ctl.out.begin(), peer.ctl.out.end(), [&](const CtlOut &o) { return o.seq == ticket.seq; });

            return out ? kCtlWaiting : kCtlAnswered;
        }
    }
    return kCtlGone;
}

// A word no longer meant (its news is old, or its player no longer waits for it): what goes again in its seq is a void word, which the other
// copy takes as nothing (the seq stays, so the words after it are never held for a gap)
void CtlWithdraw(CtlTicket ticket) {
    std::lock_guard<std::mutex> hold(g_ctl_lock);

    for (Peer &peer : g_link.peers) {
        if (ticket.epoch == 0 || peer.ctl.epoch != ticket.epoch) {
            continue;
        }
        for (CtlOut &o : peer.ctl.out) {
            if (o.seq == ticket.seq) {
                o.bytes.assign(12, 0);
            }
        }
    }
}

// (PeersTradePlaces: a word delivered and not read yet stays its sender's)
void CtlPeersTraded(int a, int b) {
    std::lock_guard<std::mutex> hold(g_ctl_lock);

    for (CtlReady &ready : g_ctl_ready) {
        ready.peer = ready.peer == a ? b : ready.peer == b ? a : ready.peer;
    }
}

void CtlTick() {
    std::lock_guard<std::mutex> hold(g_ctl_lock);

    AnswersDue();
    ResendDue(std::chrono::steady_clock::now());
}

bool CtlReceive(PeerIx px, int from_peer, const unsigned char *data, int got) {
    CtlHead head;

    if (!HeadOf(data, got, head)) {
        return got >= 4 && std::memcmp(data, &kCtlMagic, 4) == 0; // (a Ctl that does not fit: refused)
    }
    std::lock_guard<std::mutex> hold(g_ctl_lock);
    const int                   k = px.k();

    if (head.from == WireOf(g_link.peers[k].player)) { // (a meeting's words pass through a peer that is another's)
        CopyAt(k, g_link.peers[k].player, head.copy);
    }
    if (head.seq == 0) {
        TakeAnswer(k, head);
        return true;
    }
    CtlIn &in = LinkPeer(px).ctl.in[head.from];

    if (head.to_copy != 0 && head.to_copy != NetplayCopyStamp()) { // (coop-newcopy: the copy's before this one: the answer's stamp tells its sender)
        in.ack_due = true;
        return true;
    }
    if (in.epoch != head.epoch) { // (the sender's new outbox: a new player there, or a new copy; a late word of the one before it is none)
        if (head.epoch == in.before) {
            return true;
        }
        const std::uint32_t before = in.epoch;

        in = CtlIn{};
        in.epoch = head.epoch;
        in.before = before;
    }
    if (head.base > in.next) { // (the words before base were answered by the copy that held them then: a meeting's other end, or this one)
        in.next = head.base;
        in.held.erase(in.held.begin(), in.held.lower_bound(head.base));
    }
    in.ack_due = true;
    // (coop-newcopy3: a word held for a gap that the base has closed since is delivered as it comes again: it was "again", and held for good.
    // DC_NETPLAY_MUTATE=held_past_base, twin)
    const bool again = in.held.count(head.seq) != 0;

    if (head.seq < in.next || (again && (head.seq != in.next || NetplayMutated("held_past_base"))) || (!again && (int) in.held.size() >= kCtlHeldMax)) {
        return true; // (again: answered again)
    }
    std::vector<unsigned char> word(data + sizeof head, data + sizeof head + head.len);
    std::uint32_t              magic = 0;

    std::memcpy(&magic, word.data(), 4);
    if (BusyLaid(magic)) { // (as passed on: the player and session player 1's copy gave it)
        std::memcpy(word.data() + 4, &head.player, 4);
        std::memcpy(word.data() + 8, &head.session, 4);
    }
    in.held.insert_or_assign(head.seq, std::move(word)); // (as it is said now: one withdrawn since is void)
    for (auto it = in.held.find(in.next); it != in.held.end() && it->first == in.next; it = in.held.find(in.next)) {
        std::uint32_t inner = 0;

        std::memcpy(&inner, it->second.data(), 4);
        if (inner == 0) { // (a void word: withdrawn by its sender)
            in.held.erase(it);
            in.next++;
            continue;
        }
        const long long late = (long long) (std::uint32_t) ((std::uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(
                                                                std::chrono::steady_clock::now().time_since_epoch()).count() - head.stamp_ms);
        std::fprintf(stderr, "ctl: word %08x seq %u from player %d delivered%s, %lld ms after its first send [t %lld]\n", (unsigned) inner,
                     (unsigned) it->first, (int) head.from, it->first == head.seq ? "" : " (held for a gap)", it->first == head.seq ? late : -1LL, LogMs());
        g_ctl_ready.push_back(CtlReady{from_peer, std::move(it->second)});
        in.held.erase(it);
        in.next++;
    }
    return true;
}

// coop-v04-quitack: a word from a copy that said its Leave and whose peer is forgotten (the receive pass's stranger rule): no channel of its
// is left here, so the answer is made from the word's own head (its outbox and seq) and goes back to its sender, which then stops saying it.
void CtlAnswerLeft(const unsigned char *data, int got) {
    CtlHead head;

    if (!HeadOf(data, got, head) || head.seq == 0) {
        return;
    }
    CtlHead       answer{};
    std::uint32_t inner = 0;

    std::memcpy(&inner, data + sizeof head, 4);
    answer.magic = kCtlMagic;
    answer.player = OwnWire();
    answer.session = g_link.session;
    answer.ack_epoch = head.epoch;
    answer.ack = head.seq;
    answer.from = OwnWire();
    answer.to = head.from;
    NetSocketSendBack(&answer, sizeof answer);
    std::fprintf(stderr, "ctl: word %08x seq %u from player %d, who left: answered, taken by no one [t %lld]\n", (unsigned) inner, (unsigned) head.seq,
                 (int) head.from, LogMs());
}

int CtlNext(void *data, std::size_t size, int &from_peer) {
    std::lock_guard<std::mutex> hold(g_ctl_lock);

    if (g_ctl_ready.empty()) {
        return 0;
    }
    CtlReady  ready = std::move(g_ctl_ready.front());
    const int got = (int) std::min(size, ready.bytes.size());

    g_ctl_ready.pop_front();
    std::memcpy(data, ready.bytes.data(), (std::size_t) got);
    from_peer = ready.peer;
    return got;
}

std::uint32_t CtlInner(const void *data, int got) {
    CtlHead       head;
    std::uint32_t magic = 0;

    if (!HeadOf(data, got, head) || head.seq == 0) {
        return 0;
    }
    std::memcpy(&magic, (const unsigned char *) data + sizeof head, 4);
    return magic;
}

// coop-newcopy3: a word passed on names the copy at its sender's peer, which is player 1's: the one it goes on to took it for another copy's and refused it,
// each time it came. A player who left a meeting was not heard by the other one.
void CtlForNoCopy(void *data, int got) {
    CtlHead head;

    if (HeadOf(data, got, head)) {
        head.to_copy = 0;
        std::memcpy(data, &head, sizeof head);
    }
}

bool CtlBusy(const void *data, int got, Busy &word) {
    if (CtlInner(data, got) == 0 || got < (int) (sizeof(CtlHead) + sizeof word)) {
        return false;
    }
    std::memcpy(&word, (const unsigned char *) data + sizeof(CtlHead), sizeof word);
    return true;
}

bool CtlNumber(const void *data, int got, std::uint32_t &epoch, std::uint32_t &seq) {
    CtlHead head;

    if (!HeadOf(data, got, head) || head.seq == 0) {
        return false;
    }
    epoch = head.epoch;
    seq = head.seq;
    return true;
}

bool CtlAnswers(const void *data, int got, std::uint32_t epoch, std::uint32_t seq) {
    CtlHead head;

    return HeadOf(data, got, head) && head.seq == 0 && head.ack_epoch == epoch && head.ack >= seq;
}

std::uint8_t CtlTo(const void *data, int got) {
    CtlHead head;

    return HeadOf(data, got, head) && head.seq == 0 ? head.to : 0;
}

// A quit or an exit: nothing else this copy reads matters now (its session is over), so the socket is read here for answers alone, the
// words still out sent again as they fall due; the other copy's own words are answered, never taken.
bool CtlFlush(int wait_ms) {
    const auto began = std::chrono::steady_clock::now();
    int        words = 0;

    for (const Peer &peer : g_link.peers) {
        words += (int) peer.ctl.out.size();
    }
    if (words == 0) {
        return true;
    }
    alignas(8) unsigned char buffer[sizeof(CtlHead) + kCtlWordMax + 64];
    bool                     all = false;

    for (;;) {
        {
            std::lock_guard<std::mutex> hold(g_ctl_lock);

            ResendDue(std::chrono::steady_clock::now());
            all = std::all_of(std::begin(g_link.peers), std::end(g_link.peers), [](const Peer &peer) { return peer.ctl.out.empty(); });
        }
        if (all || std::chrono::steady_clock::now() - began >= std::chrono::milliseconds(wait_ms)) {
            break;
        }
        const int got = NetSocketReceive(buffer, sizeof buffer);
        CtlHead   head;

        if (got <= 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        const int k = NetSocketSenderPeer();

        if (k < 0 || k >= kNetSocketPeers || !HeadOf(buffer, got, head)) {
            continue;
        }
        std::lock_guard<std::mutex> hold(g_ctl_lock);

        if (head.seq == 0) {
            TakeAnswer(k, head);
        } else {
            CtlIn &in = g_link.peers[k].ctl.in[head.from];

            if (in.epoch == head.epoch && head.seq < in.next) {
                SendAnswer(k, head.from); // (a word it has: its sender stops)
            }
        }
    }
    std::fprintf(stderr, "ctl: flush: %d words out, %s after %lld ms\n", words, all ? "all answered" : "NOT all answered",
                 (long long) std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count());
    std::fflush(stderr);
    return all;
}
} // namespace netplay_internal

void NetplayCtlSendRoot(const void *word, std::size_t size) {
    netplay_internal::CtlSend(netplay_internal::RootPeer(), word, size);
}

bool NetplayCtlFlush(int wait_ms) {
    return netplay_internal::CtlFlush(wait_ms);
}

// (the peer as NetplaySendToPlayer finds it: a joiner linked reaches player 1 alone, at peer 0; root: the link's own peer, as NetSocketSend)
NetplayCtlTicket NetplayCtlSendToPlayer(coop::MaybePlayer player, bool root, const void *word, std::size_t size, bool lose_first) {
    using namespace netplay_internal;
    const int k = root ? 0 : g_link.player.host() || !g_link.up ? PeerOfPlayer(player) : player == coop::kHost ? 0 : -1;

    return k >= 0 && k < kNetSocketPeers ? CtlSend(PeerIx::Of(k), word, size, lose_first) : NetplayCtlTicket{};
}

int NetplayCtlState(NetplayCtlTicket ticket) {
    return netplay_internal::CtlState(ticket);
}

void NetplayCtlWithdraw(NetplayCtlTicket ticket) {
    netplay_internal::CtlWithdraw(ticket);
}

bool NetSocketControlWordAlone(const void *data, std::size_t size) {
    std::uint32_t magic = 0;

    if (size != sizeof(netplay_internal::Busy)) {
        return false;
    }
    std::memcpy(&magic, data, 4);
    if (!BusyLaid(magic)) {
        return false;
    }
    COOP_LOCAL_FN(log) static std::atomic<std::uint32_t> said{0};

    if (said.exchange(magic) != magic) {
        std::fprintf(stderr, "ctl: refused: a control word (%08x) sent alone, outside its channel (CtlSend)\n", (unsigned) magic);
    }
    return true;
}
