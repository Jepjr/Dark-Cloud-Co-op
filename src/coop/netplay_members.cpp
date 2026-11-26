// netplay_members.cpp: the lockstep's membership schedule (R1, debug/notes/r1-design.md). Every read and write of the copy set goes
// through here: the set in force, the change due next, the later changes kept in tick order, the set before the last change.
// (R1 step 1, Jep 11-26: the storage moved here from Link and netplay_wire.cpp, no behaviour change. Steps 2-3 make its only writers
// a tick-stamped command and the step itself.)
#include "coop/netplay_internal.hpp"

namespace {
struct Members {
    std::uint8_t now = 0;        // the players whose copies play in the lockstep (bit player - 1)
    std::int64_t since = 0;      // the tick the set holds from
    std::uint8_t next = 0;       // the next set ...
    std::int64_t next_from = -1; // ... and the tick it holds from (-1 none due)
    std::uint8_t before = 0;     // coop-six wave 4 (4e): the set before its last change (CopiesSet)
    // coop-join120 (v0.3 soak, seed 20261126915: player 3 OUT OF SYNC at tick 120, only under load): a joiner's words of the host's on the
    // copy sets to come for ticks past the one change still due (next), in tick order. The one waiting slot set a later word aside and
    // counted on the host saying it again once the earlier was played; a loaded copy a second behind the host had every packet naming 3f
    // from 116 in while 1f from 111 was due, then played 111-120 on pads it already held, no packet more, so 116-120 without player 6. Kept
    // here, the earliest moves into the slot as each change is played (CopiesSet). DC_NETPLAY_MUTATE=next_later_dropped (twin): set aside,
    // as before.
    std::vector<std::pair<std::int64_t, std::uint8_t>> later;
};
Members g_members;

// coop-join120: a set played from since: the earliest word kept for a tick past it waits next (one for since or before is the past's)
void CopiesLaterNext(std::int64_t since) {
    while (!g_members.later.empty() && g_members.later.front().first <= since) {
        g_members.later.erase(g_members.later.begin());
    }
    if (g_members.later.empty() || g_members.next_from >= 0) {
        return;
    }
    g_members.next = g_members.later.front().second;
    g_members.next_from = g_members.later.front().first;
    g_members.later.erase(g_members.later.begin());
    std::fprintf(stderr, "netplay: star: the copies will be %02x from tick %lld, the host's word kept while the change at %lld was due [link tick %lld]\n",
                 (unsigned) g_members.next, (long long) g_members.next_from, (long long) since, (long long) g_link.tick);
}
} // namespace
namespace netplay_internal {

std::uint8_t MembersNow() {
    return g_members.now;
}
std::int64_t MembersSince() {
    return g_members.since;
}
std::uint8_t MembersBefore() {
    return g_members.before;
}
std::uint8_t MembersNext() {
    return g_members.next;
}
std::int64_t MembersNextFrom() {
    return g_members.next_from;
}
std::uint8_t MembersLatest() {
    return g_members.next_from >= 0 ? g_members.next : g_members.now;
}
std::uint8_t MembersNowAndNext() {
    return (std::uint8_t) (g_members.now | (g_members.next_from >= 0 ? g_members.next : 0));
}

void MembersSetNext(std::uint8_t copies, std::int64_t from) {
    g_members.next = copies;
    g_members.next_from = from;
}

// A link's start: its own set, from tick 0, nothing due (Begin).
void MembersBegin(std::uint8_t copies) {
    g_members.now = copies;
    g_members.since = 0;
}
void MembersForgetDue() {
    g_members.next_from = -1;
    g_members.later.clear(); // coop-join120
}
// A linked star's start alike (StillStartHere: every window standing alike in from tick 0)
void MembersAddNow(int player) {
    g_members.now |= CopyBit(player);
}
// coop-replayseats (review S4): the set before J as the group had it, the replay's last (EnterLockstep; step 2 removes it)
void MembersReplaceNow(std::uint8_t copies) {
    g_members.now = copies;
}

// coop-join120: the host's word of a set from a tick past the change still due, kept in tick order (a newer word for the same tick replaces it)
void CopiesLaterKeep(std::int64_t from, std::uint8_t copies) {
    if (NetplayMutated("next_later_dropped")) {
        return;
    }
    auto at = std::find_if(g_members.later.begin(), g_members.later.end(), [from](const auto &w) { return w.first >= from; });

    if (at != g_members.later.end() && at->first == from) {
        at->second = copies;
    } else {
        g_members.later.insert(at, {from, copies});
    }
}

std::int64_t g_test_six_from = -1; // (tests: the link tick all six copies first played in one lockstep, every copy alike; NetplayTestSixFrom)

// The lockstep's set becomes copies, holding from tick since (a copy that left it is at rest from that tick: the tick's take).
void CopiesSet(std::uint8_t copies, std::int64_t since) {
    if (copies == 0x3F && g_test_six_from < 0) {
        g_test_six_from = since;
        std::fprintf(stderr, "netplay: test: all six copies in one lockstep from link tick %lld\n", (long long) since);
    }
    g_link.star_left &= (std::uint8_t) ~copies; // (4g: one back in the lockstep is no longer apart from it)
    if (g_members.now != copies) {
        g_members.before = g_members.now; // (coop-six wave 4, 4e: the set a split came out of, NetplayStarLeaverOut)
    }
    g_members.now = copies;
    g_members.since = since;
    g_members.next_from = -1;
    CopiesLaterNext(since); // coop-join120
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
    return g_members.next_from >= 0 && tick >= g_members.next_from ? g_members.next : g_members.now;
}

// More than two copies play (a star's lockstep), or are due to.
bool StarCopies() {
    return (g_members.now & ~(CopyBit(1) | CopyBit(2))) != 0 || (g_members.next_from >= 0 && (g_members.next & ~(CopyBit(1) | CopyBit(2))) != 0);
}

// Whether a star's copies past player 2 play at tick (the checksum's star part: alike on every copy at every tick).
bool StarCopiesAt(std::int64_t tick) {
    return (CopiesAt(tick) & ~(CopyBit(1) | CopyBit(2))) != 0;
}
} // namespace netplay_internal
