// netplay_members.cpp: the lockstep's membership schedule (R1, debug/notes/r1-design.md). Every read and write of the copy set goes
// through here: the set in force, the change due next, the later changes kept in tick order, the set before the last change.
// (R1 step 1, Jep 11-26: the storage moved here from Link and netplay_wire.cpp. Step 2: one list of the changes due, in tick order, and a
// join's change by the host's command kCmdMembers on one tick on every copy and in its joiner's replay. Step 3 takes the host's words away.)
#include "coop/netplay_internal.hpp"
#include "coop/coop_steps.hpp" // coop-v04-steps
#include "coop/coop_state.hpp"
#include "coop/coop_opener.hpp" // coop-stardropopen: PresentPlayerGone
#include "coop/coop_worlds.hpp"
#include "coop/coop_split.hpp" // coop-stardropnotice: SplitPlayerGone

#include <bit>

#include <cstring>

namespace {
struct Change {
    std::int64_t from;
    std::uint8_t copies;
    std::uint8_t how; // (kHowPair, kHowSnap, the players a join brought in: netplay_internal.hpp)
};
struct Members {
    std::uint8_t        now = 0;    // the players whose copies play in the lockstep (bit player - 1)
    std::int64_t        since = 0;  // the tick the set holds from
    std::uint8_t        how = 0;    // how the set in force came (R1, Jep 11-27)
    std::vector<Change> due;        // the changes to come, each from its tick, in tick order (all past since)
    std::vector<Change> past;       // DCO-733: the sets before since, newest last (a few: a checksum's tick is at most a second or two back)
    // coop-starleave: the players a members command took out (a leave, a drop, a quit: the host's or the group's source's command, applied on
    // its tick on every copy alike; never a split, which moves the set without one), till one brings them in again
    std::uint8_t        gone = 0;
};
Members g_members;
COOP_LOCAL(g_members, "the link's machinery: the lockstep's membership schedule, kept alike by R1's commands (kCmdMembers), not game state");

// A set from tick on: a change already due from that tick is this one; the changes after it stay.
void DueAdd(std::int64_t from, std::uint8_t copies, std::uint8_t how) {
    auto at = std::find_if(g_members.due.begin(), g_members.due.end(), [from](const Change &c) { return c.from >= from; });

    if (at != g_members.due.end() && at->from == from) {
        at->copies = copies;
        at->how = how;
    } else {
        g_members.due.insert(at, Change{from, copies, how});
        if (g_members.due.size() >= 2) { // (tests: two joins' changes due on one copy at once, the case coop-joinnext and coop-join120 lost one in)
            std::fprintf(stderr, "netplay: members: %zu changes due at once: %02x from %lld, then %02x from %lld [link tick %lld]\n", g_members.due.size(),
                         (unsigned) g_members.due[0].copies, (long long) g_members.due[0].from, (unsigned) g_members.due[1].copies,
                         (long long) g_members.due[1].from, (long long) g_link.tick);
        }
    }
}
} // namespace
namespace netplay_internal {

std::uint8_t MembersNow() {
    return g_members.now;
}
// coop-leaverrest (the wide soak's room seeds, OUT OF SYNC at 120 a minute after a player had gone into a house and met the others again): a split's
// leaver plays its last tick in the set at rest on the copies that stay (Link::leaver_rest), and that tick's number was never taken back. The next
// link counts from 0 again: as it came by the number, the copies that had stayed played that player's tick at rest, its stick, buttons and
// command lost, while its own copy played them. DC_NETPLAY_MUTATE=leaver_rest_kept (twin): kept, as before.
void LeaverRestForget() {
    if (!NetplayMutated("leaver_rest_kept")) {
        std::fill(std::begin(g_link.leaver_rest), std::end(g_link.leaver_rest), 0);
    }
}

std::int64_t MembersSince() {
    return g_members.since;
}
std::uint8_t MembersNext() {
    return g_members.due.empty() ? 0 : g_members.due.front().copies;
}
std::int64_t MembersNextFrom() {
    return g_members.due.empty() ? -1 : g_members.due.front().from;
}
std::uint8_t MembersLatest() {
    return g_members.due.empty() ? g_members.now : g_members.due.front().copies;
}
std::int64_t g_test_split_tick = -1; // (tests: the last star split's tick on this copy, NetplayStarLeaverOut)
COOP_LOCAL(g_test_split_tick, "tests: the host holds a join's J till a split (DC_NETPLAY_TEST_JOIN_AFTER_SPLIT), this copy's own");
std::uint8_t MembersNowAndNext() {
    return RosterNowOrNext().bits();
}

// R1 step 2: a set from tick from on, as a whole (a split, a drop, the host's word): the players it takes out are out of every change due
// after it too (a join due later was named with them in).
void MembersChange(std::uint8_t copies, std::int64_t from, std::uint8_t how) {
    const std::uint8_t out = (std::uint8_t) (CopiesAt(from) & ~copies);

    DueAdd(from, copies, how);
    for (Change &c : g_members.due) {
        if (c.from > from) {
            c.copies &= (std::uint8_t) ~out;
        }
    }
}

// R1 step 2 (kCmdMembers): players in and out from tick from on, every change due after it with them (the command's own word, applied on
// one tick on every copy and in a joiner's replay: the set from its tick is the set that was there then with these players in or out).
void MembersMove(std::uint8_t in, std::uint8_t out, std::int64_t from, std::uint8_t how) {
    DueAdd(from, (std::uint8_t) ((CopiesAt(from) | in) & ~out), how);
    for (Change &c : g_members.due) {
        if (c.from > from) {
            c.copies = (std::uint8_t) ((c.copies | in) & ~out);
        }
    }
}

// coop-threefaults: the host: the players his lockstep's set brings in at tick from: their sums are this lockstep's from there. Whoever leaves out
// a player's sums (a group without him, a catch-up, a meeting) never has to name who counts them again: each way in did it by itself, and two did
// not (DCO-1019's, and the plain merge of a player who had met another without him): that player's game was compared no more, for good.
// DC_NETPLAY_MUTATE=sums_in_unset (twin): only a star join counts them again (StarJoinMembersPlaced), as before.
static void SumsCountIn(std::uint8_t in, std::int64_t from) {
    if (!g_link.player.host() || NetplayMutated("sums_in_unset")) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((in & CopyBit(p)) != 0) {
            SumsCountFrom(p, from);
        }
    }
}

static void TestSixFromStart(); // (tests: below, with the anchor it sets)

// A link's start: its own set, from tick 0, nothing due (Begin).
void MembersBegin(std::uint8_t copies) {
    g_members.past.clear();
    g_members.now = copies;
    g_members.since = 0;
    g_members.how = 0;
    g_members.gone &= (std::uint8_t) ~copies; // coop-missedstop: one gone (ApartGone) who is back on a new link of two is in the game
    SumsCountIn(copies, 0);
    SumsCatchForget(); // (the copies the last link named to catch up, by its ticks; a meeting's leader too)
    TestSixFromStart();
}
void MembersForgetDue() {
    g_members.due.clear();
}
// A linked star's start alike (StillStartHere: every window standing alike in from tick 0)
void MembersAddNow(coop::PlayerNum player) {
    g_members.now |= CopyBit(player);
    SumsCountIn(CopyBit(player), 0);
    TestSixFromStart();
}

// R1 step 2: a star joiner's state set: the group's schedule at S, as the host's recording starts (StarJoinRecordCopies' first entries:
// the set at S, then every change due past S), in place of its link's own {the host, itself}. A change past S this copy heard from the
// host's tick packets in the meantime stays (the host's own word; step 3 takes those words away).
void MembersTakeRecorded(const std::vector<MembersEntry> &entries, std::int64_t at) {
    if (entries.empty()) {
        return;
    }
    std::vector<Change> heard;

    for (const Change &c : g_members.due) {
        if (c.from > at) {
            heard.push_back(c);
        }
    }
    g_members.past.clear(); // (the group's sets before S: not this copy's to know; CopiesWere reads the set at S for them)
    g_members.now = entries.front().second;
    g_members.since = entries.front().first;
    g_members.how = entries.front().how;
    g_members.due = heard;
    for (std::size_t k = 1; k < entries.size(); k++) {
        DueAdd(entries[k].first, entries[k].second, entries[k].how);
    }
    if (!g_members.due.empty()) { // coop-threefaults: (a player on the way in at the take: its command was before it, no step of it comes in this replay)
        CoopTownPlayersComeIn((std::uint8_t) (g_members.due.back().copies & ~g_members.now & ~CopyBit(g_link.player)));
    }
    // (R1 step 6: DC_NETPLAY_MUTATE=star_joiner_plays_early (twin, NetplaySeatPlays'): this copy's player in from the replay's start)
    if (NetplayMutated("star_joiner_plays_early")) {
        g_members.now |= CopyBit(g_link.player.get());
    }
    std::fprintf(stderr, "netplay: members: the group's schedule at the state set's tick %lld: %02x from %lld, %zu change(s) due\n", (long long) at,
                 (unsigned) g_members.now, (long long) g_members.since, g_members.due.size());
}

// A star join's recording's kWhatHostCopies (the joiner): [1] the set, [2] its tick, [3] 1 for the schedule the recording starts with (taken
// in place of the link's own: the run of them makes the group's schedule at S), 0 for a change as the group played it.
void MembersRecorded(const CatchRef &cx, const std::int32_t value[5]) {
    COOP_LOCAL_FN(own) static std::vector<MembersEntry> start;
    COOP_LOCAL_FN(own) static std::int64_t              start_for = -2; // (the state set's tick the run is for: a new join's starts anew)
    COOP_LOCAL_FN(own) static std::uint32_t             start_link = 0; // (coop-leaverrest: and the link: another one's join can come at the same tick)
    // ([1]: the set, its how in bits 8-15, R1 11-27)
    const MembersEntry entry{(std::int64_t) value[2], (std::uint8_t) (value[1] & 0x3F), (std::uint8_t) ((value[1] >> 8) & 0xFF)};

    // coop-rejointwin3: who quit (g_quit_out) is the group's with its set. Every copy marks a player on their quit's tick and clears them on the
    // tick they are taken in again; a copy away meanwhile saw neither, and kept a player who was back long since as one who quit: their later
    // drop was a second quit on that copy alone, their member freed there and kept on the others. (The host back into his host-less group
    // too: before his return below. Its own player's mark goes at its J.) DC_NETPLAY_MUTATE=quit_marks_own (twin): its own kept, as before.
    if (value[3] != 2 && !NetplayMutated("quit_marks_own")) {
        g_quit_out = (std::uint8_t) (value[4] & ~CopyBit(g_link.player));
    }
    // (never on the host: one catching up to its host-less group keeps its own set, playing alone, till its J, H5, as before)
    if (g_link.player.host()) {
        return;
    }
    if (value[3] == 2) { // (R1 step 3: a player's first own tick still to come at the recording's start)
        if (const coop::MaybePlayer p = coop::PlayerFromWire(value[1]); p.has() && p != g_link.player) {
            g_link.live_from[p.get().slot()] = (std::int64_t) value[2];
        }
        return;
    }
    if (value[3] == 1) {
        if (start_for != (std::int64_t) cx.s.in_tick || start_link != g_link.session) {
            start.clear();
            start_link = g_link.session;
            start_for = (std::int64_t) cx.s.in_tick;
        }
        start.push_back(entry);
        MembersTakeRecorded(start, (std::int64_t) cx.s.in_tick); // (each one as it comes: the run's whole by its last)
        return;
    }
    if (CopiesAt(entry.first) != entry.second) {
        MembersChange(entry.second, entry.first, entry.how);
    }
}

// The schedule as the recording's first entries carry it: the set in force, then each change due (StarJoinRecordCopies).
std::vector<MembersEntry> MembersEntries() {
    std::vector<MembersEntry> out{{g_members.since, g_members.now, g_members.how}};

    for (const Change &c : g_members.due) {
        out.push_back(MembersEntry{c.from, c.copies, c.how});
    }
    return out;
}

std::int64_t g_test_six_from = -1; // (tests: the link tick all six copies first played in one lockstep, every copy alike; NetplayTestSixFrom)
COOP_LOCAL(g_test_six_from, "a test's line (NetplayTestSixFrom)");
// (coop-sixrows, Jep 12-01: "six" is all the run's copies, DC_NETPLAY_TEST_PLAYERS of them, six by default: the 3+3 family's rows at
// fewer copies anchor on their own whole set)
static std::uint8_t TestAllCopies() {
    static const int all_players = std::clamp(TestEnvInt("DC_NETPLAY_TEST_PLAYERS", 6), 2, 6);

    return (std::uint8_t) ((1u << all_players) - 1u);
}
// coop-giveupleave (tests): every copy in the link's start set (Begin's, or the host's star start adding each at tick 0, MembersAddNow) is all of
// them from tick 0 too: only a later change (CopiesSet) said so, and a hubload row whose four copies all linked at the start never pressed.
static void TestSixFromStart() {
    if (g_members.now == TestAllCopies() && g_members.since == 0 && g_test_six_from < 0) {
        g_test_six_from = 0;
        std::fprintf(stderr, "netplay: test: all six copies in one lockstep from link tick 0 (the start's set)\n");
    }
}
// R3 lane C (Jep 11-28, tests): the link tick of the host's test command saying DC_NETPLAY_TEST_JOIN_AFTER_SPLIT's player's state set went
// (every copy of the group and the joiner's replay apply it on one tick), -1 none: the gate warp's "setof+K" (NetplayTestStateSetFrom). Shared: a
// later joiner's state set carries it, as it carries the warp once made.
std::int64_t g_test_state_set_from = -1;
COOP_SHARED(g_test_state_set_from);
// coop-jointick (tests): the link tick the lockstep's set first held n copies (every copy alike: a joiner's J and its own set at J),
// -1 not yet; DC_NETPLAY_TEST_DESYNC_AT=+N's anchor (CoopTestDesyncKnock)
std::int64_t g_test_copies_from[coop::kMaxPlayers + 1] = {-1, -1, -1, -1, -1, -1, -1};
COOP_LOCAL(g_test_copies_from, "tests: when the set first held n copies, this copy's own count of the agreed sets");
// (tests, R3 S7b item 3's row: when the set last came back up to n copies, a rejoin's; [0]: the count it held before its last change)
std::int64_t g_test_copies_back[coop::kMaxPlayers + 1] = {0, -1, -1, -1, -1, -1, -1};
COOP_LOCAL(g_test_copies_back, "tests: when the set last grew to n copies, this copy's own count of the agreed sets");

// The lockstep's set becomes copies, holding from tick since (a copy that left it is at rest from that tick: the tick's take); a change due
// for since or before is past.
void CopiesSet(std::uint8_t copies, std::int64_t since, int how) {
    if (how < 0) {
        const auto due = std::find_if(g_members.due.begin(), g_members.due.end(), [since](const Change &c) { return c.from == since; });

        how = due != g_members.due.end() ? due->how : 0;
    }
    for (int n = std::popcount(copies); n >= 1; n--) { // coop-jointick (NetplayTestCopiesFrom)
        if (g_test_copies_from[n] < 0) {
            g_test_copies_from[n] = since;
        }
        if (n > g_test_copies_back[0]) { // (NetplayTestCopiesBack: each count the set grew to now, not held before: its first time too)
            g_test_copies_back[n] = since;
        }
    }
    g_test_copies_back[0] = std::popcount(copies);
    if (copies == TestAllCopies() && g_test_six_from < 0) {
        g_test_six_from = since;
        std::fprintf(stderr, "netplay: test: all six copies in one lockstep from link tick %lld\n", (long long) since);
    }
    g_link.star_left &= (std::uint8_t) ~copies; // (4g: one back in the lockstep is no longer apart from it)
    for (const coop::PlayerNum p : coop::Joiners()) { // (new in the set, or in it since its link began with its sums left out: a meeting's J)
        if ((copies & CopyBit(p)) != 0 && ((g_members.now & CopyBit(p)) == 0 || SumsLeftOut(p))) {
            SumsCountIn(CopyBit(p), since);
        }
    }
    if (since > g_members.since) {
        g_members.past.push_back(Change{g_members.since, g_members.now, g_members.how});
        if (g_members.past.size() > 16) {
            g_members.past.erase(g_members.past.begin());
        }
    }
    g_members.now = copies;
    g_members.since = since;
    g_members.how = (std::uint8_t) how;
    while (!g_members.due.empty() && g_members.due.front().from <= since) {
        g_members.due.erase(g_members.due.begin());
    }
}

namespace {
std::vector<NetCommand> g_member_commands; // kCmdMembers this copy (the lockstep's source) is to put on its next frames, in order
COOP_LOCAL(g_member_commands, "the link's machinery: the host's membership commands not yet sent");
} // namespace

// (coop-leaverrest: a link's start: a change the last link's end left waiting for a frame is of that lockstep, not of this one)
void MembersCommandsForget() {
    g_member_commands.clear();
}
void MembersCommandQueue(const NetCommand &command) {
    if ((command.c & kOutGone) != 0) { // coop-missedstop
        CountedOut((std::uint8_t) (command.b & kMembersCopies));
    }
    g_member_commands.push_back(command);
}
bool MembersCommandQueued() {
    return !g_member_commands.empty();
}
bool MembersCommandTake(NetCommand &command) {
    if (g_member_commands.empty()) {
        return false;
    }
    command = g_member_commands.front();
    g_member_commands.erase(g_member_commands.begin());
    return true;
}

namespace {
std::uint16_t OwnBits(coop::PlayerNum player) {
    return (std::uint16_t) (player.n() << kMembersOwnShift); // (the wire's 3 bits)
}
coop::MaybePlayer OwnOf(const NetCommand &command) {
    return coop::PlayerFromWire((command.b & kMembersOwn) >> kMembersOwnShift);
}
void SayOwnFrom(coop::PlayerNum player, const char *why) {
    std::fprintf(stderr, "netplay: members: player %d's own pads from tick %lld%s\n", player.n(), (long long) g_link.live_from[player.slot()], why);
}
} // namespace

std::int64_t MembersOwnAfter(const NetCommand &command) {
    return (std::int64_t) (command.c & kOwnAfter);
}
NetCommand MembersJoinCommand(coop::PlayerNum player, std::int64_t own_after, int delay, int pick) {
    NetCommand command;

    command.kind = kCmdMembers;
    command.a = CopyBit(player);
    command.b = (std::uint16_t) (OwnBits(player) | std::clamp(delay, 0, 63) << kMembersDelayShift); // (and the joiner's first input delay)
    command.c = ((std::uint32_t) own_after & kOwnAfter) | (std::uint32_t) (pick >= 0 && pick < 6 ? pick + 1 : 0) << kOwnPickShift;
    return command;
}

// coop-joinresend: no one in or out: player's own pads are taken from the next tick on, or from frame first (the first it sent) if later.
NetCommand MembersLiveCommand(coop::PlayerNum player, std::int64_t first) {
    NetCommand command;

    command.kind = kCmdMembers;
    command.b = OwnBits(player);
    command.c = (std::uint32_t) first;
    return command;
}
bool MembersLiveOnly(const NetCommand &command) {
    return command.kind == kCmdMembers && (command.a & kMembersCopies) == 0 && (command.b & kMembersCopies) == 0 && OwnOf(command).has();
}

bool MembersOutQueued(coop::PlayerNum player) {
    return std::any_of(g_member_commands.begin(), g_member_commands.end(), [player](const NetCommand &c) { return (c.b & kMembersCopies & CopyBit(player)) != 0; });
}

// coop-hostsilent: an out command's player plays on apart (kOutApart, c's top bit; c is the joiner's own-pads word only in a join's command).
// coop-stardropnotice: or is gone from the game (kOutGone: StarDrop's drop, close or quit), and left with it (kOutLeft: its own Leave).
NetCommand MembersOutCommand(coop::PlayerNum player, bool apart, bool gone, bool left) {
    NetCommand command;

    command.kind = kCmdMembers;
    command.b = CopyBit(player);
    command.c = apart ? kOutApart : gone ? kOutGone | (left ? kOutLeft : 0) : 0;
    return command;
}

// coop-catchupone (v0.4 item 4, fable-netreview2 row 7): a desync. The lockstep's leader judges every member's sum (CompareChecksum) and names
// the copies that differ from its own; each is out of the lockstep by this command, on one tick on every copy, as a split's leaver is: at rest
// there from the next tick, waited for by nobody, its seat, member and bag kept (not gone, not forgotten: it comes back). Its own copy goes
// apart where it stands (MembersCatchUpApartDue, CoopWorldsTick) and comes back as any player apart does, by a star join served beside the
// group's lockstep (StarBack): its state set from the leader, its pads replayed to live. The others never wait, load or freeze. (Before, every
// copy stopped in Resync, the leader sent its whole state to all and every copy loaded the zone again: DC_NETPLAY_MUTATE=desync_resyncs_all.)
// coop-v04-steps: bit 30, not 31: bit 31 is kOutApart's (coop-hostsilent, main), and an apart out command read as a catch-up's kept its
// player's opening and seat and set it to come back by a star join (the merge of coop-v04 and main gave both one bit). An out command's c
// carries no pick (bits 28-30 are a join's, read only with its own player).
namespace {
bool g_catch_apart_due = false; // this copy's own player was named: it goes apart at the worlds' next tick
COOP_LOCAL(g_catch_apart_due, "the link's machinery: this copy differs and goes apart to catch up (its own)");
} // namespace
NetCommand MembersCatchUpCommand(coop::PlayerNum player) {
    NetCommand command = MembersOutCommand(player);

    command.c = kCatchUpOut;
    return command;
}
bool MembersCatchUpApartDue(bool take) {
    const bool due = g_catch_apart_due;

    g_catch_apart_due = g_catch_apart_due && !take;
    return due;
}

// coop-v04-steps: the opener step of a leave on every stayer of the lockstep (MembersCommandApply's drop, quit or silent apart): each player
// out ends its chest or Atla here (coop-stardropopen, the steps audit's S1). DC_NETPLAY_MUTATE=star_drop_present_kept (twin): kept, as before.
static void LeaveGoneOpener(const coop::Transition &t) {
    if (!coop::LeaveGone(t)) {
        return;
    }
    coop::StepDid();
    if (NetplayMutated("star_drop_present_kept")) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((t.players & CopyBit(p)) != 0) {
            coop::PresentPlayerGone(p, "out of the lockstep");
        }
    }
}
COOP_STEP(Leave, Opener, LeaveGoneOpener);

// coop-v04-steps: the forget step of a leave on every stayer (coop-rejoin: a player out of the lockstep, its per-player tables forgotten
// on every copy on the command's tick alike, so a rejoin starts clean; PlayerForget skips player 1, roles' P12, by role at slot 1).
static void LeaveForget(const coop::Transition &t) {
    if (!coop::LeaveGone(t)) {
        return;
    }
    coop::StepDid();
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((t.players & CopyBit(p)) != 0) {
            coop::PlayerForget(p);
            if (t.why == (std::uint8_t) coop::LeaveWhy::Quit || t.why == (std::uint8_t) coop::LeaveWhy::Drop) { // (coop-staleperson: any other plays on apart)
                CoopWorldsPlaceForget(p, !LeavesAnew(p));
            }
        }
    }
}
COOP_STEP(Leave, Forget, LeaveForget);

// coop-v04-steps (slice 1): the member step of a leave on every stayer: a player out who quit (their Quit Game, applied on every copy on
// its own tick: NetplayPlayerQuit) is gone: their member free on every copy on this command's tick, alike (coop-quitgone). A drop's member
// stays theirs for their return. It reads the catch-up the command serves (g_members_cx: set around MembersCommandApply's leave).
static const CatchRef *g_members_cx = nullptr;
COOP_LOCAL(g_members_cx, "this copy's link: the catch-up the members command under way serves (its leave's member step reads it)");

static void LeaveQuitMember(const coop::Transition &t) {
    if (!coop::LeaveGone(t)) {
        return;
    }
    coop::StepDid(); // (a drop's member stays theirs: decided here)
    if (t.why != (std::uint8_t) coop::LeaveWhy::Quit || g_members_cx == nullptr) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((t.players & CopyBit(p)) != 0) {
            ReleaseGoneMember(*g_members_cx, p, "its Quit Game, out of the lockstep");
        }
    }
}
COOP_STEP(Leave, Member, LeaveQuitMember);

// coop-v04-steps (slice 1, the audit's S2; coop-stardropnotice on main): the notice step of a leave on every stayer: a player gone from the
// game (its copy dropped, closed or quit: the out command's kOutGone, StarDrop's) is named on every copy that stays, on the command's
// tick, by the one rule (players 1-6 alike), and its split pane ends. It reads the command under way (g_members_out_c: set around
// MembersCommandApply's leave); a host-less member's out command names nobody here (S10). DC_NETPLAY_MUTATE=star_drop_unsaid (twin):
// no copy says it.
static std::uint32_t g_members_out_c = 0;
COOP_LOCAL(g_members_out_c, "this copy's link: the out command under way, its c (its leave's notice step reads it)");

static void LeaveGoneNotice(const coop::Transition &t) {
    if (!coop::LeaveGone(t)) {
        return;
    }
    coop::StepDid(); // (a host-less member's out command names nobody here: decided here)
    if ((g_members_out_c & kOutGone) == 0 || NetplayMutated("star_drop_unsaid")) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((t.players & CopyBit(p)) != 0) {
            SetPlayerNotice(p.slot() + 1, NetplayShownName(p) + " has left", kRowLeftGame); // (its player number: the notice's row, the pane's)
            SplitPlayerGone(p.slot() + 1, "out of the lockstep, its copy gone", (g_members_out_c & kOutLeft) != 0);
        }
    }
}
COOP_STEP(Leave, Notice, LeaveGoneNotice);

// coop-v04-steps (slice 4): a player taken into the lockstep's copies by the source's command, on every copy on its tick: a return's
// (ReturnPart::Members). Its steps read the command under way (g_members_in: set around MembersCommandApply's return).
struct MembersIn {
    const CatchRef   *cx = nullptr;
    const NetCommand *command = nullptr;
    coop::PlayerNum   player = coop::kHost; // (the command's sender)
    std::int64_t      tick = 0;
};
static MembersIn g_members_in;
COOP_LOCAL(g_members_in, "this copy's link: the members command under way that takes a player in (its return's steps read it)");

static bool MembersInSteps(const coop::Transition &t) {
    return g_members_in.command != nullptr && t.kind == coop::StepKind::Return && t.back == coop::ReturnPart::Members;
}

// The roles step, the host back into his host-less group: the group's game's player is his again from the command's next tick, his J, on
// every copy by the schedule (NetplayGroupResident; the hand-over itself is the group's resident tick's, coop_worlds GroupResidentTick).
// coop-groupsres: the host's own copy reads the group with him from that tick (GroupCopiesNow).
static void MembersInRoles(const coop::Transition &t) {
    if (!MembersInSteps(t)) {
        return;
    }
    if (g_link.player.host()) {
        g_link.hostless_back_at = g_members_in.tick + 1;
    }
    coop::StepDid();
}
COOP_STEP(Return, Roles, MembersInRoles);

// The member step: the player in is one of this copy's group, and one whose own pads the command names plays its own from that many ticks
// on, its lobby pick applied before its first step.
static void MembersInMember(const coop::Transition &t) {
    if (!MembersInSteps(t)) {
        return;
    }
    const NetCommand       &command = *g_members_in.command;
    const std::uint8_t      in = (std::uint8_t) (command.a & kMembersCopies);
    const coop::MaybePlayer own = OwnOf(command);
    const std::int64_t      from = g_members_in.tick + 1;

    // DCO-889 (S15): a player in the copies again is no longer one who quit, on every copy, on this tick. The mark
    // (g_quit_out, coop-quitgone) was cleared by a link's start alone (Begin, BeginStar): a player 3-6 who picked Quit Game and joined
    // again by the star join stayed marked on the host and on every other guest, so their later drop was a second Quit Game: their member
    // released, not kept for their return. DC_NETPLAY_MUTATE=members_in_quit_kept (twin): as before.
    if (!NetplayMutated("members_in_quit_kept")) {
        g_quit_out &= (std::uint8_t) ~in;
    }
    // coop-panedropback (the steps audit's S15, its last half): and their split pane's "gone" marks go here as well, on every copy, as they
    // are set where a command takes a player out (below). A player taken back by the star join into the copy it dropped from (its
    // network down past the drop, then back: no new pane, no link's start on the host) kept them: PLAYER n DISCONNECTED for good on a
    // pane whose game was in the lockstep again. DC_NETPLAY_MUTATE=members_in_pane_marks_kept (twin): kept, as before.
    for (const coop::PlayerNum p : coop::Joiners()) {
        if ((in & CopyBit(p)) != 0 && !NetplayMutated("members_in_pane_marks_kept")) {
            SplitPlayerBack(p.slot() + 1);
        }
    }
    // (coop-zonegroups: a player taken into a group without player 1 is one of it from here, on every copy of the group)
    if (!g_link.player.host() && (g_link.hostless & CopyBit(g_link.player)) != 0 && (in & CopyBit(coop::kHost)) == 0) {
        g_link.hostless |= in;
    }
    if (own.has()) {
        g_link.live_from[own.get().slot()] = from + MembersOwnAfter(command);
        if (const int pick = (int) ((command.c & kOwnPick) >> kOwnPickShift) - 1; pick >= 0) { // coop-bodyload: before its first step, so nothing stands in for it
            JoinPickApply(*g_members_in.cx, g_members_in.player, (command.b & kMembersOwn) >> kMembersOwnShift, pick, g_members_in.tick); // (the wire's number, as OwnOf reads it)
        }
        g_link.joined_ms[own.get().slot()] = std::chrono::steady_clock::now();
        if (own == g_link.player) {
            g_link.join_delay = (command.b & kMembersDelay) >> kMembersDelayShift;
        }
    }
    coop::StepDid();
}
COOP_STEP(Return, Member, MembersInMember);

// kCmdMembers on its tick: the players in or out from the next tick, and the one whose own pads start that many ticks after. From the
// lockstep's source alone (player 1, or the host-less group's leader). DC_NETPLAY_MUTATE=members_any_sender (twin): from anyone.
void MembersCommandApply(const CatchRef &cx, PeerIx px, coop::PlayerNum player, const NetCommand &command, std::int64_t tick) {
    // coop-joinresend: a joiner heard playing: its own pads sooner (never later than its join's command said). From the copy that served its join,
    // which need not be the source any more (player 1 back in his host-less group is, from his J).
    if (MembersLiveOnly(command)) {
        const coop::PlayerNum joined = OwnOf(command).get();
        std::int64_t         &live = g_link.live_from[joined.slot()];

        live = std::min(live, std::max<std::int64_t>(tick + 1, (std::int64_t) command.c));
        SayOwnFrom(joined, " (heard playing)");
        return;
    }
    // (the host-less group's: its lowest player once the players this takes out are out (R1: a member's quit, stamped by its next source))
    // coop-joinreroute (Jep 12-01): the host's own lone lockstep beside his host-less group (his set at this tick holds him and none of the group)
    // has him as its source. It took the group's leader there too: once his group left him (his door), his lone lockstep's join command (a joiner
    // taken in after it) was refused on his copy and taken on the joiner's, which waited for his pads for good. DC_NETPLAY_MUTATE=
    // members_source_group (twin): the group's leader there too, as before.
    const std::uint8_t set = CopiesAt(tick);
    // (as before: with a host-less group the group's leader, else player 1; the one exception: the host's lone lockstep beside that group, player
    // 1 in its set and no member of the group: player 1)
    const bool         host_alone = g_link.hostless != 0 && (set & CopyBit(coop::kHost)) != 0 && (set & g_link.hostless) == 0 && !NetplayMutated("members_source_group");
    // (coop-zonegroups: a joiner's replay of a group player 1 is not in: that group's lowest. It refused its own join's command, so its first own pad
    // was not the tick the group's was. DC_NETPLAY_MUTATE=join_source_host (twin): player 1)
    const std::uint8_t      stay = (std::uint8_t) (set & ~(command.b & kMembersCopies));
    const coop::MaybePlayer served = g_link.hostless == 0 && !g_link.player.host() && stay != 0 && (stay & CopyBit(coop::kHost)) == 0 && !NetplayMutated("join_source_host")
                                         ? LowestOf(stay)
                                         : coop::MaybePlayer{};
    // (only his own commands there: the group's leader's command that takes him back into the group, met on his copy while its set is still
    // his alone, stays the leader's)
    // (coop-zonegroups: the host relays several groups: the one taking him in.)
    const std::uint8_t      group = NetplayHostTakesGroupState() ? HostlessGroupOf(g_link.source) : g_link.hostless;
    const coop::MaybePlayer source = g_link.hostless != 0 && !(host_alone && player == coop::kHost)
                                         ? coop::PlayerFromWire(HostlessLowest((std::uint8_t) (group & ~(command.b & kMembersCopies))))
                                         : served.has() ? served : coop::MaybePlayer{coop::kHost};

    if (source != player && !NetplayMutated("members_any_sender")) {
        std::fprintf(stderr, "netplay: members: player %d's change of the copies at tick %lld is not the source's (player %d): not taken\n", player.n(),
                     (long long) tick, source.n());
        return;
    }
    // (twin DC_NETPLAY_MUTATE=members_j_command_dropped: a star joiner's own J skips a change of the copies there, the lockstep's first tick
    // whose commands are not in its recording, as if the change were the recording's alone)
    if (NetplayMutated("members_j_command_dropped") && !g_link.player.host() && cx.c.star_join && tick == cx.c.star_join_at) {
        std::fprintf(stderr, "netplay: members: test twin: the change at this copy's J %lld not taken\n", (long long) tick);
        return;
    }
    const std::int64_t from = tick + 1;
    const std::uint8_t in = (std::uint8_t) (command.a & kMembersCopies);
    const std::uint8_t out = (std::uint8_t) (command.b & kMembersCopies);
    const coop::MaybePlayer own = OwnOf(command);

    // (a join's command, its player's own pads named: the set from its tick came by that join, every copy alike: MembersHowAt)
    MembersMove(in, out, from, own.has() ? in : 0);
    if (out != 0) { // coop-v04-steps (the check's (b): a player out of the copies is a leave's, one in a return's)
        coop::StepsSeen(coop::StepKind::Leave, "a player out of the copies");
    }
    if (in != 0) {
        coop::StepsSeen(coop::StepKind::Return, "a player into the copies");
    }
    // coop-catchupone: a copy that differs is out to catch up, not gone: its seat, member and body stay its own for its return
    const bool catch_up = (command.c & kCatchUpOut) != 0 && in == 0 && !own.has();

    if (catch_up) {
        if (g_link.player.host()) {
            g_link.star_left |= out; // (4g: apart from the group, taken back by a star join once its copy is ready where it stands)
            for (const coop::PlayerNum p : coop::Joiners()) {
                if ((out & CopyBit(p)) != 0) {
                    g_link.sums_from[p.slot()] = INT64_MAX; // (its sums are not the group's till its J: StarJoinEnd's join sets it)
                }
            }
        }
        if ((out & CopyBit(g_link.player)) != 0) {
            g_catch_apart_due = true;
        } else { // coop-v04-catchupmeet: as a split's stayer, its baseline: the catch-up's leave on a copy that stays (coop-v04-steps)
            coop::TransitionLeave(coop::LeaveWhy::CatchUp, coop::Side::Stays, out, "MembersCommandApply (a catch-up)");
        }
        std::fprintf(stderr, "netplay: catch-up: the copies %02x differ: out of the lockstep from tick %lld to catch up alone; %s [link tick %lld] [t %lld]\n", (unsigned) out,
                     (long long) from, (out & CopyBit(g_link.player)) != 0 ? "this copy goes apart and comes back by a catch-up" : "this copy plays on",
                     (long long) g_link.tick, LogMs());
    } else {
        g_members.gone = (std::uint8_t) ((g_members.gone | out) & ~in); // coop-starleave (MembersGone)
    }
    // (said before the leave's steps: a gone player's notice comes after this line on every copy, as on main)
    std::fprintf(stderr, "netplay: members: tick %lld: the copies %02x from tick %lld (in %02x, out %02x)%s [link tick %lld]\n", (long long) tick,
                 (unsigned) CopiesAt(from), (long long) from, (unsigned) in, (unsigned) out, own.has() ? ", a player's own pads later" : "",
                 (long long) g_link.tick);
    for (const coop::PlayerNum p : coop::Joiners()) {
        // coop-hostsilent (R4's 3p find, Jep 12-08): a player out apart (its copy went on alone through a silence) is synced with as a split's
        // leaver here, on this tick on every copy that stays, as a star split's stayers all do (slotsync::StarLeft): the host alone did it at
        // its hold's end, outside the lockstep, its save region written on his copy only (OUT OF SYNC on 'save'). DC_NETPLAY_MUTATE=
        // apart_out_host_only (twin): the host alone, at the hold's end, as before (here a drop's leave).
        // coop-stardropopen (the steps audit's S1, 12-08): a player out of a running lockstep whose copy went with no word (player 1's
        // check-in found it gone: StarDrop's command) ended its chest or Atla nowhere: only a pair's link end (Close), a host-less group's
        // watch and a quit (ReleaseGoneMember) ran PresentPlayerGone, so its opening stayed on every copy left (the box held open, its glow
        // drawn). Every copy ends it here, on the command's tick, alike (the leave's opener step: LeaveGoneOpener).
        // coop-v04-steps: both are the steps of one leave on every stayer (coop_steps.hpp): a silent apart's, a quit's or a drop's.
        if ((out & CopyBit(p)) != 0 && p != g_link.player && !catch_up) { // (coop-v04 catchupone: a catch-up's player is not gone: its opening stays)
            const bool apart = (command.c & kOutApart) != 0 && !own.has() && !NetplayMutated("apart_out_host_only");

            // (coop-missedstop: who left by their own word from another place, not in this lockstep: no Quit Game of theirs is played here, and their
            // character stayed taken)
            const bool left_elsewhere = !own.has() && (command.c & (kOutGone | kOutLeft)) == (kOutGone | kOutLeft) && !RosterAt(tick).has(p);

            g_members_cx = &cx;
            g_members_out_c = own.has() ? 0 : command.c;
            coop::TransitionLeave(apart ? coop::LeaveWhy::Silent : NetplayPlayerQuit(p) || left_elsewhere ? coop::LeaveWhy::Quit : coop::LeaveWhy::Drop, coop::Side::Stays, CopyBit(p),
                                  "MembersCommandApply"); // (its steps: the opener's end, a silent apart's baseline, the forget, a quit's member, a gone player's notice)
            g_members_cx = nullptr;
            g_members_out_c = 0;
        }
    }
    // (R1: a member out of the host-less group with it, on this tick on every member: HostlessOutHeard's stamped quit)
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (g_link.hostless != 0 && (out & CopyBit(p)) != 0 && RosterHostless().has(p) && !HostlessMemberOut(cx, px, p, "its source's command")) {
            return;
        }
    }
    // coop-v04-steps (slice 4): the players in are a return's, on every copy on this tick: the host back into his host-less group (its roles
    // step: his J), a player's join or way back (its member step: one of the group, its own pads, its pick).
    if (in != 0) {
        const bool host_back = g_link.hostless != 0 && (in & CopyBit(coop::kHost)) != 0;

        g_members_in = MembersIn{&cx, &command, player, tick};
        coop::TransitionReturn(host_back ? coop::ReturnWhy::HostBack : coop::ReturnWhy::LateJoin, coop::ReturnPart::Members, in, "MembersCommandApply");
        g_members_in = MembersIn{};
    }
    if (own.has()) {
        SayOwnFrom(own.get(), "");
    }
}

// coop-starleave: the players gone from the link's game (out by a members command, not back): their bodies play nowhere. A star joiner
// takes the group's with the town's state set (MembersGoneTake).
std::uint8_t MembersGone() {
    return g_members.gone;
}

void MembersGoneTake(std::uint8_t gone) {
    if (gone != g_members.gone) {
        std::fprintf(stderr, "netplay: members: the players gone %02x, the state set's (was %02x) [link tick %lld]\n", (unsigned) gone, (unsigned) g_members.gone,
                     (long long) g_link.tick);
    }
    g_members.gone = gone;
}

// coop-six wave 3 (T5, the star): the players whose copies play in the lockstep at tick (bit player - 1).
std::uint8_t CopiesAt(std::int64_t tick) {
    std::uint8_t copies = g_members.now;

    for (const Change &c : g_members.due) {
        if (c.from <= tick) {
            copies = c.copies;
        }
    }
    return copies;
}

// DCO-733: the players whose copies played in this copy's lockstep at tick, a tick before the set in force too (CopiesAt reads every tick
// before since as the set now: a checksum heard after a set changed is of a tick in the set before it).
std::uint8_t CopiesWere(std::int64_t tick) {
    if (tick >= g_members.since) {
        return CopiesAt(tick);
    }
    for (auto it = g_members.past.rbegin(); it != g_members.past.rend(); ++it) {
        if (it->from <= tick) {
            return it->copies;
        }
    }
    return g_members.now; // (before every set this copy kept: as CopiesAt, unknown here)
}

// coop-v04-roster (design A): the one membership a judgment reads, CopiesWere's set with its tick (netplay_internal.hpp Roster).
Roster RosterAt(std::int64_t tick) {
    return Roster(tick, CopiesWere(tick));
}

// coop-v04-roster (main 90507c4a's StarPeerZeroDropped on the Roster): the lockstep's members in force with the first change due (a join's
// or a leave's set already scheduled: MembersNowAndNext's set), at this link tick: "in, or coming in" for a judgment of who may join.
Roster RosterNowOrNext() {
    return Roster(g_link.tick, (std::uint8_t) (g_members.now | MembersNext()));
}

// coop-v04-roster: the host-less group the host relays (g_link.hostless: its players play on their own lockstep, apart from his), at this
// link tick. Empty everywhere but in a host-less group's time.
Roster RosterHostless() {
    return Roster(g_link.tick, g_link.hostless);
}

// R1 (Jep 11-27): how the set in force at tick came (kHowPair, kHowSnap, the players a join's command brought in), as CopiesAt.
std::uint8_t MembersHowAt(std::int64_t tick) {
    std::uint8_t how = g_members.how;

    for (const Change &c : g_members.due) {
        if (c.from <= tick) {
            how = c.how;
        }
    }
    return how;
}

// (netplay_internal.hpp) Not summed (CopySetSum: an empty set's how): a copy stepping such ticks unlike the other parts in the step's own parts.
void MembersAlikeFrom(std::int64_t from, coop::PlayerNum sender, const char *why) {
    if (CopiesAt(from) != 0) {
        return;
    }
    const std::uint8_t how = (std::uint8_t) (kHowPair | CopyBit(sender));

    if (from <= g_members.since) {
        g_members.how = how;
    } else {
        DueAdd(from, 0, how);
    }
    std::fprintf(stderr, "netplay: members: the pair's catch-up steps alike from tick %lld (player %d's state; %s) [link tick %lld]\n", (long long) from, sender.n(),
                 why, (long long) g_link.tick);
}

// B seat runs, G4 (Jep 12-01): the pair's two copies, the host's and the pair partner's (NetplayPairPartner: alike on every copy for the link's
// life), any player 2-6. A star is a copy past these. It was players 1 and 2 by number, so a pair of the host and player 3 (the lobby seated
// the joiner at 3, or player 3 linked first) read as a star: player 3's quit was a star drop with the link kept up (no "player 3 left", her
// copy never told the host quit or closed: test_netdrop's rows at seat 3). DC_NETPLAY_MUTATE=pair_copies_two (twin): players 1 and 2, as before.
std::uint8_t PairCopies() {
    const int partner = NetplayMutated("pair_copies_two") ? 2 : NetplayPairPartner(); // pair: the twin's old pair

    return (std::uint8_t) (CopyBit(coop::kHost) | CopyBit(coop::PlayerFromWire(partner)));
}

// More than two copies play (a star's lockstep), or are due to.
bool StarCopies() {
    return ((g_members.now | MembersNext()) & ~PairCopies()) != 0;
}

// Whether a star's copies past the pair's play at tick (the checksum's star part: alike on every copy at every tick).
bool StarCopiesAt(std::int64_t tick) {
    return (CopiesAt(tick) & ~PairCopies()) != 0;
}
} // namespace netplay_internal

// coop-v03-holdfix (netplay.hpp): player's copy is in the lockstep's copy set at this tick by the schedule alone (CopiesAt), the same answer on
// every copy at every tick (a joiner's from its J); false while unlinked.
bool NetplayInCopySet(coop::MaybePlayer player) {
    using namespace netplay_internal;
    return g_link.up && player.has() && (CopiesAt(g_link.tick) & CopyBit(player.get())) != 0;
}

// R2's registry (Jep 11-26, r2-design 1.4): the copy set as one block, "copyset" (not "members": that is the party members' part).
// CopySetTake: the schedule at tick at, the changes at or before it collapsed into the set in force (from at), then each change due past
// it, as (from int64, copies byte) records. CopySetPut: R1's reader of those records (MembersTakeRecorded). A star join's recording
// carries them today (StarJoinRecordCopies -> MembersRecorded); the state set's extra is R2's to move them into.
// CopySetSum: what the step reads of it: the set at the checksum's tick and every change due past it (a parting names it as "copyset").
namespace netplay_internal {
void CopySetTake(std::vector<unsigned char> &out, std::int64_t at) {
    std::vector<MembersEntry> entries{{at, CopiesAt(at), MembersHowAt(at)}};

    for (const Change &c : g_members.due) {
        if (c.from > at) {
            entries.push_back(MembersEntry{c.from, c.copies, c.how});
        }
    }
    out.clear();
    for (const auto &e : entries) {
        const unsigned char *from = reinterpret_cast<const unsigned char *>(&e.first);

        out.insert(out.end(), from, from + sizeof e.first);
        out.push_back(e.second);
        out.push_back(e.how);
    }
}
void CopySetPut(const unsigned char *data, std::size_t size, std::int64_t at) {
    constexpr std::size_t     kRecord = sizeof(std::int64_t) + 2;
    std::vector<MembersEntry> entries;

    for (std::size_t k = 0; k + kRecord <= size; k += kRecord) {
        std::int64_t from = 0;

        std::memcpy(&from, data + k, sizeof from);
        entries.push_back(MembersEntry{from, data[k + sizeof from], data[k + sizeof from + 1]});
    }
    MembersTakeRecorded(entries, at);
}
std::uint32_t CopySetSum() {
    const std::int64_t at = g_link.tick;
    std::uint32_t      h = 2166136261u;
    auto               fold = [&h](std::uint64_t v, int bytes) {
        for (int k = 0; k < bytes; k++) {
            h = (h ^ (std::uint32_t) ((v >> (8 * k)) & 0xFF)) * 16777619u;
        }
    };

    // (an empty set's how, a pair's catch-up's window, is not summed: each end marks it on its own tick of the window, MembersAlikeFrom)
    fold(CopiesAt(at), 1);
    fold(CopiesAt(at) != 0 ? MembersHowAt(at) : 0, 1);
    for (const Change &c : g_members.due) {
        if (c.from > at) {
            fold((std::uint64_t) c.from, 8);
            fold(c.copies, 1);
            fold(c.copies != 0 ? c.how : 0, 1);
        }
    }
    return h;
}
} // namespace netplay_internal
// (a state file's checksum leaves it out, as the seats' part: a file is made with one copy set and loaded into another link's)
COOP_STATE("copyset", .order = 280, .slot = coop::state::kSlotEvery, .sum_when = [] { return !netplay_internal::g_sum_without_seats; },
           .sum = netplay_internal::CopySetSum, .part = &netplay_internal::g_parts.copyset);
