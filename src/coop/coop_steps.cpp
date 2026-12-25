#include "coop/game_ns.hpp"
#include "coop/coop_steps.hpp"

#include "coop/coop_core.hpp"
#include "coop/coop_state.hpp"
#include "coop/netplay.hpp"

#include <cstdio>
#include <iterator>

// coop-v04-steps: the one step list per membership transition (coop_steps.hpp).
namespace coop {

namespace {

constexpr int kSteps = (int) Step::Count;
constexpr int kKinds = 4;
constexpr int kImpls = 64;

struct Impl {
    StepKind    kind;
    Step        step;
    const char *name;
    StepFn      fn;
};
Impl g_impls[kImpls] = {}; // (registered at start-up, before any tick: code, not game state)
COOP_LOCAL(g_impls, "the steps' implementations, registered at start-up (code, not game state)");
int g_impl_count = 0;
COOP_LOCAL(g_impl_count, "the steps' implementations, registered at start-up (code, not game state)");

// The check (b): each kind's last transition (its link tick), the primitive changes seen and not yet matched, and the ones said once.
std::int64_t g_opened[kKinds] = {-1, -1, -1, -1};
COOP_LOCAL(g_opened, "the steps' check: each kind's last transition, its link tick (this copy's own bookkeeping)");
struct Seen {
    StepKind     kind;
    std::uint8_t kinds; // (the kinds that match it, a bit each: its own, and a take that sets this copy apart or together)
    const char  *what;
    std::int64_t tick; // (-1: free)
};
constexpr int kSeen = 16;
Seen g_seen[kSeen] = {};
COOP_LOCAL(g_seen, "the steps' check: primitive changes seen, waiting for their transition within the grace");
std::int64_t g_steps_tick = -1;
COOP_LOCAL(g_steps_tick, "the steps' check: the link tick of the last look (a new link starts again at 0)");
// (the check says each primitive change once a process: one line a cause, not one a tick)
constexpr int kSaidMax = 32;
const char  *g_said[kSaidMax] = {};
COOP_LOCAL(g_said, "the steps' check: the changes said once");
std::uint8_t g_said_kind[kSaidMax] = {};
COOP_LOCAL(g_said_kind, "the steps' check: the kinds of the changes said once");
int g_said_count = 0;
COOP_LOCAL(g_said_count, "the steps' check: the changes said once, how many");

// The twins: one switch per step, the step skipped in every kind (literal names: hookinv reads them).
bool Skipped(Step step) {
    switch (step) {
    case Step::Flush: return Mutated("step_skip_flush");
    case Step::Opener: return Mutated("step_skip_opener");
    case Step::Roles: return Mutated("step_skip_roles");
    case Step::Baseline: return Mutated("step_skip_baseline");
    case Step::Bags: return Mutated("step_skip_bags");
    case Step::Meeting: return Mutated("step_skip_meeting");
    case Step::Presence: return Mutated("step_skip_presence");
    case Step::Forget: return Mutated("step_skip_forget");
    case Step::Member: return Mutated("step_skip_member");
    case Step::Session: return Mutated("step_skip_session");
    case Step::Hold: return Mutated("step_skip_hold");
    case Step::Notice: return Mutated("step_skip_notice");
    case Step::Reset: return Mutated("step_skip_reset");
    case Step::Count: break;
    }
    return false;
}

const char *WhyName(const Transition &t) {
    static const char *const leave[] = {"split", "stay", "drop", "quit", "catch-up", "give-up", "failed merge", "game over", "group over", "silent apart", "gone elsewhere"};
    static const char *const take[] = {"catch-up", "resync", "state set", "state file", "preload", "replay", "join's load", "join's wait", "merge state in", "own checkpoint", "join served"};
    static const char *const back[] = {"merge back", "rejoin", "late join", "catch-up back", "host back"};

    switch (t.kind) {
    case StepKind::Leave: return t.why < std::size(leave) ? leave[t.why] : "?";
    case StepKind::TakeState: return t.why < std::size(take) ? take[t.why] : "?";
    case StepKind::Return: return t.why < std::size(back) ? back[t.why] : "?";
    case StepKind::HandOver: return HandName((HandWhy) t.why);
    }
    return "?";
}

const char *PartName(TakePart part) {
    static const char *const names[] = {"it leaves for the state", "the state is put", "the save is in", "the state is taken"};

    return (std::size_t) part < std::size(names) ? names[(std::size_t) part] : "?";
}

const char *SideName(const Transition &t) {
    return t.gone == LeavePart::LinkDown ? "this copy's link down" : t.gone == LeavePart::Link ? "a player gone from this copy's link" : t.gone == LeavePart::Worlds ? "this copy apart, its link down already"
           : t.side == Side::Leaves ? "this copy leaves" : t.side == Side::Stays ? "this copy stays linked" : "this copy apart";
}

// (slice 5: every kind's is said for real; the harness reads the line as a red check of its row, dcq game.py, beside ROLES FAIL)
void Fail(const char *what) {
    std::fprintf(stderr, "coop: STEPS FAIL: %s [link tick %lld]\n", what, (long long) NetplayLinkTick());
    std::fflush(stderr);
}

const char *BackName(ReturnPart part) {
    return part == ReturnPart::Links ? "its link starts" : part == ReturnPart::Together ? "its worlds together" : part == ReturnPart::Members ? "into the copies"
           : part == ReturnPart::StarLinks ? "its star link starts" : part == ReturnPart::Held ? "its merge held" : "its load";
}

const char *PartOf(const Transition &t) {
    return t.kind == StepKind::TakeState ? PartName(t.part) : t.kind == StepKind::Return ? BackName(t.back) : t.kind == StepKind::HandOver ? "every copy in its lockstep" : SideName(t);
}

bool g_step_did = false; // (StepDid: the step under way was done by an implementation)
COOP_LOCAL(g_step_did, "the steps' runner: the step under way was done (this copy's own bookkeeping)");

void Run(const Transition &t) {
    const std::int64_t tick = NetplayLinkTick();
    // (a transition inside a step of another: a split's Session step ends the link, whose close is a leave of its own parts: the outer step's
    // "done" is kept across it)
    const bool outer_did = g_step_did;

    g_opened[(int) t.kind] = tick;
    // coop-redsB: a change seen just before is answered here, by its own transition. StepsTick alone compared it with the latest one: a copy apart
    // stands at its old link's last tick, no look between; its next link up and down again at tick 0 (the host closed while this copy caught up)
    // put 0 over the old leave's 123, and the old link down was called unanswered. DC_COOP_MUTATE=steps_latest_only (twin): as before.
    for (Seen &seen : g_seen) {
        if (seen.what != nullptr && (seen.kinds >> (int) t.kind & 1) != 0 && tick >= seen.tick && tick - seen.tick <= kStepsGrace &&
            !Mutated("steps_latest_only")) {
            seen = Seen{};
        }
    }
    std::fprintf(stderr, "coop: steps: %s (%s, %s) at %s: players %02x [link tick %lld]\n", KindName(t.kind), WhyName(t),
                 PartOf(t), t.site,
                 (unsigned) t.players, (long long) tick);
    // The order: the steps as listed (Step), with two exceptions.
    // (a take's order, the design's: flush, bags, reset, roles, then the apart baseline and presence of a join's load)
    // (slice 2) A copy that goes apart itself (a leave's Leaves or Alone side) takes its baseline LAST, after its bags and its session's end:
    // slotsync::Begin reads every slot where the bags step put it (FollowApart) and takes over what the closing link hands back (GroupOver:
    // the records on their way into the lockstep), which is the order every path ran by hand (FollowApart, NetplayGoApart, then Begin). A
    // stayer's baseline stays early: taken on the leave's tick as the leaver takes it, before anything of the leaver is forgotten.
    static const Step take[] = {Step::Flush, Step::Bags, Step::Reset, Step::Roles, Step::Baseline, Step::Presence};
    const bool        takes = t.kind == StepKind::TakeState;
    const bool        late = t.kind == StepKind::Leave && t.side != Side::Stays;

    for (int at = 0; at < (takes ? (int) std::size(take) : kSteps + (late ? 1 : 0)); at++) {
        const Step step = takes ? take[at] : at == kSteps ? Step::Baseline : (Step) at;

        if (late && at < kSteps && step == Step::Baseline) {
            continue;
        }
        if (!StepNeeded(t, step)) {
            continue;
        }
        // (a twin's skip re-creates the old bug: its row goes red by its effect and by the check below)
        const bool skipped = Skipped(step);
        int        ran = 0;

        g_step_did = false;
        if (skipped) {
            std::fprintf(stderr, "coop: steps: test: %s's step %s skipped (DC_COOP_MUTATE=step_skip_*)\n", KindName(t.kind), StepName(step));
        }
        for (int i = 0; i < g_impl_count && !skipped; i++) {
            if (g_impls[i].kind == t.kind && g_impls[i].step == step) {
                g_impls[i].fn(t);
                ran++;
            }
        }
        // The check (a), every kind (slice 5; a return's since slice 4, the audit's S11): a needed step that nothing did. A registered
        // implementation that returns by its own guard did not do it: counted as run, a drop's missing notice showed nowhere (the audit's S2).
        if (!g_step_did) {
            char line[280];

            std::snprintf(line, sizeof line, "%s (%s, %s) at %s skipped %s (%s)", KindName(t.kind), WhyName(t),
                          PartOf(t), t.site, StepName(step),
                          skipped ? "its twin" : ran == 0 ? "no implementation of it is registered" : "no implementation of it took this transition");
            Fail(line);
        }
    }
    g_step_did = outer_did;
    std::fflush(stderr);
}

void SayOnce(StepKind kind, const char *what, std::int64_t at) {
    for (int i = 0; i < g_said_count; i++) {
        if (g_said[i] == what && g_said_kind[i] == (std::uint8_t) kind) {
            return;
        }
    }
    if (g_said_count < kSaidMax) {
        g_said[g_said_count] = what;
        g_said_kind[g_said_count++] = (std::uint8_t) kind;
    }
    char line[200];

    std::snprintf(line, sizeof line, "%s at link tick %lld with no %s transition within %lld link ticks (said once a process)", what, (long long) at,
                  KindName(kind), (long long) kStepsGrace);
    Fail(line);
}

} // namespace

void StepDid() {
    g_step_did = true;
}

StepAdd::StepAdd(StepKind kind, Step step, const char *name, StepFn fn) {
    if (g_impl_count < kImpls) {
        g_impls[g_impl_count++] = Impl{kind, step, name, fn};
    } else {
        std::fprintf(stderr, "coop: steps: no room for the step %s (raise kImpls)\n", name);
    }
}

const char *StepName(Step step) {
    static const char *const names[] = {"flush", "opener", "roles", "baseline", "bags", "meeting", "presence", "forget", "member", "session", "hold", "notice", "reset"};

    return (int) step < kSteps ? names[(int) step] : "?";
}

const char *KindName(StepKind kind) {
    return kind == StepKind::Leave ? "leave" : kind == StepKind::TakeState ? "take state" : kind == StepKind::Return ? "return" : "hand-over";
}

const char *HandName(HandWhy why) {
    static const char *const names[] = {"story role", "story role over", "group resident", "group resident ends apart", "her scene handover", "her scene handover over",
                                        "her scene handover due", "her floor merge", "her floor merge (scene)", "floor start", "scene took the player",
                                        "state file loaded"};

    return (std::size_t) why < std::size(names) ? names[(std::size_t) why] : "?";
}

// The table (debug\scratch\v04\steps\matrix.md, its columns): which steps each transition needs. The one place a step is "not applicable".
bool StepNeeded(const Transition &t, Step step) {
    switch (t.kind) {
    case StepKind::Leave: {
        const auto why = (LeaveWhy) t.why;
        const bool stays = t.side == Side::Stays;               // (a star's stayer: its lockstep goes on)
        const bool gone = why == LeaveWhy::Drop || why == LeaveWhy::Quit || why == LeaveWhy::GiveUp || why == LeaveWhy::GroupOver;
        if (why == LeaveWhy::Elsewhere) { // (coop-gonetold: gone from the game, never of this copy's lockstep: player 1's list says so, the player here is told)
            return step == Step::Notice;
        }
        const bool still = why == LeaveWhy::Stay || why == LeaveWhy::GameOver; // (no copy leaves the lockstep: the game's player changes)

        // (slice 5: each row names only what an implementation does for it. Until the check counted what was done, a row could name a step
        // that every registered implementation returned from by its guard; those cells are gone, each with where its work really is.)
        if (t.gone == LeavePart::Link) { // (the other player gone from this copy's link, this copy alone: LeaveAlone. Its own leave apart, the
            // roles, bags, meeting, presence and baseline, is the worlds' a tick later: LeavePart::Worlds; the link's end is the close's own)
            // (a close that names nobody gone, netplay_link.cpp Close: a silence's apart ends the silent player's opening; a split's says the area's notice)
            if (why == LeaveWhy::Silent || why == LeaveWhy::Split || why == LeaveWhy::CatchUp) {
                return step == (why == LeaveWhy::Silent ? Step::Opener : Step::Notice);
            }
            // (Session: a player gone while this copy was apart already: its session Dropped, NetplayPeerGoneApart; a close's is its LinkDown part's)
            return step == Step::Opener || step == Step::Forget || step == Step::Member || step == Step::Session || step == Step::Hold || step == Step::Notice;
        }
        if (t.gone == LeavePart::LinkDown) { // (every close, once this copy's link is down: netplay_link.cpp CloseMeeting, CloseSession, LeaveHold)
            return step == Step::Meeting || step == Step::Session || step == Step::Hold;
        }
        if (why == LeaveWhy::Silent) { // (coop-hostsilent: the player is apart, not gone: no member or session of it)
            switch (step) {
            case Step::Opener: return stays;   // (its opening ends on every stayer, as a gone player's)
            case Step::Baseline: return stays; // (synced with as a star split's leaver: slotsync::StarLeft, the roles' leave with it: RolesLeft)
            case Step::Forget: return stays;   // (as a drop's on every stayer: coop-rejoin's clean start; the roles' RolesGone with it)
            case Step::Notice: return !stays;  // (its own copy apart: the silent host named gone; its roles moved as it went apart, DropApart)
            case Step::Session: return !stays; // (its own copy apart: the gone host's session forgotten, its join back is a late join's: coop-netrejoin)
            default: return false;
            }
        }
        if (stays && why == LeaveWhy::CatchUp) { // (its player is out to catch up, not gone: its opening, seat and tables stay for its return)
            return step == Step::Baseline;       // (synced with as a star split's leaver: slotsync::StarLeft)
        }
        if (stays && why == LeaveWhy::Split) { // (a split's stayer hands nothing over: the roles' leave is its baseline's, RolesLeft; nothing is said)
            return step == Step::Opener || step == Step::Baseline || step == Step::Meeting;
        }
        if (stays && gone) { // (a player out of this copy's running lockstep, by the command, on every stayer: the roles' leave is the forget's
            // RolesGone; no baseline or meeting of a gone player's; a drop's seat is freed at its detection on the host, StarDrop)
            return step == Step::Opener || step == Step::Forget || step == Step::Notice || (step == Step::Member && (why == LeaveWhy::Quit || why == LeaveWhy::Drop));
        }
        if (still) { // (a stay: its bag into the game's pack once it is the game's player)
            return step == Step::Roles || (step == Step::Bags && why == LeaveWhy::Stay);
        }
        // This copy goes apart itself (Leaves or Alone): a split's whole leave, its link's end in its Session step, or with its link down
        // already (LeavePart::Worlds: a drop, a catch-up's leaver, a merge that did not hold: the Session step says its lines alone).
        switch (step) {
        case Step::Opener: return why != LeaveWhy::MergeFailed;
        case Step::Roles:
        case Step::Bags:
        case Step::Meeting:
        case Step::Presence:
        case Step::Session:
        case Step::Hold: return true;
        // (a failed merge takes none: a baseline is every copy's on one tick, and a merge that did not hold is seen by one copy alone: the
        // last split's goes on, matrix S7)
        case Step::Baseline: return why != LeaveWhy::Quit && why != LeaveWhy::MergeFailed;
        // (Flush: a leave tells on, its take later flushes, matrix S8. Notice: the area's notice is the link's close's own, inside the Session
        // step; a gone player's is its Link part's. Forget, Member: the Link part's.)
        default: return false;
        }
    }
    case StepKind::TakeState: {
        const auto why = (TakeWhy) t.why;
        const bool checkpoint = why == TakeWhy::CatchUp || why == TakeWhy::Resync || why == TakeWhy::OwnCheckpoint || why == TakeWhy::Preload ||
                                why == TakeWhy::Replay; // (a checkpoint's take: TakeState, as its mode ends)
        const bool set = why == TakeWhy::StateSet || why == TakeWhy::StateFile;
        const bool join = why == TakeWhy::JoinLoad || why == TakeWhy::JoinServed; // (apart from the join on)

        switch (t.part) {
        case TakePart::Leaves: return step == Step::Flush; // (LeaveForState: what this copy changed goes before it leaves for the state)
        case TakePart::Puts:
            switch (step) {
            case Step::Flush: return set || why == TakeWhy::JoinLoad || why == TakeWhy::JoinWait; // (a checkpoint's take flushed as it left)
            case Step::Bags: return checkpoint; // (each bag home before the save is put)
            default: return false;
            }
        case TakePart::Saved: return step == Step::Reset && (checkpoint || set || why == TakeWhy::JoinLoad); // (this copy's own options kept)
        case TakePart::Taken:
            switch (step) {
            case Step::Reset: return checkpoint || set; // (the session reset; a set's members said)
            case Step::Roles: return true;
            case Step::Bags: return join;
            case Step::Baseline: return join;
            case Step::Presence: return join;
            default: return false;
            }
        }
        return false;
    }
    case StepKind::Return: {
        const auto why = (ReturnWhy) t.why;

        // (slice 4: by its moment. No return has a presence step: what each copy heard of the others is told on by their words through a
        // merge, and a link's start resets its peer's own flags with the link, in Begin: nothing of presence starts again at a return.)
        switch (t.back) {
        case ReturnPart::Links: // (Begin: every link's start)
            return step == Step::Session || step == Step::Member || step == Step::Notice;
        case ReturnPart::Together: // (this copy's worlds; a new copy let in says its session Rejoining here and has no merge to hold)
            switch (step) {
            case Step::Session: return why == ReturnWhy::Rejoin;
            case Step::Meeting: return why != ReturnWhy::Rejoin;
            case Step::Roles: return true;
            case Step::Bags: return true;
            default: return false;
            }
        case ReturnPart::Members: // (the command, on every copy: the player's member; the host back: the group's game's player is his again)
            return step == Step::Member || (step == Step::Roles && why == ReturnWhy::HostBack);
        case ReturnPart::StarLinks: // (the host's link of a joiner past the pair: the host's own session stays, nothing is said at the link)
            return step == Step::Session || step == Step::Member;
        case ReturnPart::Loads: // (a join's load: in the game, apart)
            return step == Step::Session || step == Step::Member || step == Step::Notice;
        case ReturnPart::Held: // (the merge held: the meeting's merge is pending no longer, BackHeldMeeting)
            return step == Step::Meeting;
        }
        return false;
    }
    case StepKind::HandOver: return step == Step::Roles; // (the game's player's hand-over, every copy still in its lockstep)
    }
    return false;
}

void TransitionLeave(LeaveWhy why, Side side, std::uint8_t players, const char *site, LeavePart part) {
    Transition t{StepKind::Leave, (std::uint8_t) why, side, players, site};

    t.gone = part;
    Run(t);
}

void TransitionTakeState(TakeWhy why, TakePart part, const char *site) {
    Run(Transition{StepKind::TakeState, (std::uint8_t) why, Side::Alone, 0, site, part});
}

void TransitionReturn(ReturnWhy why, ReturnPart part, std::uint8_t players, const char *site) {
    Run(Transition{StepKind::Return, (std::uint8_t) why, Side::Alone, players, site, TakePart::Leaves, part});
}

void TransitionHandOver(HandWhy why, const char *site) {
    Run(Transition{StepKind::HandOver, (std::uint8_t) why, Side::Alone, 0, site});
}

void StepsSeen(StepKind kind, const char *what, std::uint8_t also) {
    const std::int64_t tick = NetplayLinkTick();
    const std::uint8_t kinds = (std::uint8_t) (StepKindBit(kind) | also);

    for (int k = 0; k < kKinds; k++) {
        if (const std::int64_t opened = g_opened[k]; (kinds >> k & 1) != 0 && opened >= 0 && opened <= tick && tick - opened <= kStepsGrace) {
            return; // (its transition ran first)
        }
    }
    for (Seen &seen : g_seen) {
        if (seen.what == nullptr) {
            seen = Seen{kind, kinds, what, tick};
            return;
        }
    }
    SayOnce(kind, what, tick); // (no room to wait: said now)
}

void StepsTick() {
    const std::int64_t tick = NetplayLinkTick();

    if (tick == g_steps_tick) {
        return;
    }
    // (a new link: its ticks start again. What waited is matched against the old link's transitions first: a link down and its leave on the old
    // link's last tick, the next link up before a tick passed, a merge that did not hold and the one after it)
    const bool again = tick < g_steps_tick;

    g_steps_tick = tick;
    for (Seen &seen : g_seen) {
        if (seen.what == nullptr) {
            continue;
        }
        std::int64_t opened = -1; // (the latest transition of a kind that matches it)

        for (int k = 0; k < kKinds; k++) {
            opened = (seen.kinds >> k & 1) != 0 && g_opened[k] > opened ? g_opened[k] : opened;
        }

        if (opened >= seen.tick && opened - seen.tick <= kStepsGrace) {
            seen = Seen{}; // (its transition came within the grace)
        } else if (tick < seen.tick || tick - seen.tick > kStepsGrace) {
            SayOnce(seen.kind, seen.what, seen.tick);
            seen = Seen{};
        }
    }
    // (slice 4: only the old link's: a transition of the new link's first ticks stays. A new copy let in is together again before its link
    // starts (CoopWorldsMayLink), seen at the new link's tick 1, after this forgot the link's own return at its tick 0: the rejoin's row)
    if (again) {
        for (std::int64_t &opened : g_opened) {
            opened = opened > tick ? -1 : opened;
        }
    }
}

} // namespace coop
