#pragma once

#include "coop/coop_state.hpp" // COOP_CONST (COOP_STEP)

#include <cstdint>

// coop-v04-steps (v0.4, Jep's yes 12-08; the matrix and design: debug\scratch\v04\steps\matrix.md): one step list per membership transition.
// Each way a copy leaves its lockstep (a split, a stay, a drop, a quit, a catch-up's leave, a give-up, a failed merge, a game over), takes
// another copy's state (a catch-up, a resync, a state set or file, a join's load or wait, a merge's state in) or comes back (a merge back, a
// rejoin, a late join, a catch-up's way back, the host back into his group) ran its own hand-written subset of the steps, and a new or
// replaced path forgot one (6+ fixes of one root, 12-07/08: a catch-up's leave without the split's baseline, drops without the leave step,
// a game over without the hand-over, a joiner without the play-on rule, a take without its flush, a joiner keeping its host's session).
// Now each kind has ONE table of steps in a fixed order (Step below), each transition says what it is (Transition: its kind, why, this
// copy's side, the players it moves), the table decides which steps it needs (StepNeeded: decided here, once, not by a caller leaving a
// call out), and the runner runs every needed step's implementations in order. The implementations live beside their state (COOP_STEP:
// a module's static helpers stay static). stepslint.py refuses a step's primitive called from anywhere but a COOP_STEP implementation.
// The check: (a) a needed step with no implementation registered, or one skipped, says "coop: STEPS FAIL"; (b) a primitive change (this
// copy apart or together, a player out of or into the copies, the link down, a state applied) with no transition of its kind open within
// kStepsGrace link ticks says the same. The harness reads the line as a red check of its row (dcq game.py, beside ROLES FAIL).
// DC_COOP_MUTATE=step_skip_<step> (one twin per step: flush, opener, roles, baseline, bags, meeting, presence, forget, member, session,
// hold, notice, reset): that step is skipped in every kind.
namespace coop {

enum class StepKind : std::uint8_t { Leave, TakeState, Return, HandOver };

// The steps, in the order every kind runs them (a kind runs the ones it needs). One exception, the runner's: a copy that goes apart itself
// (a leave's Leaves or Alone side) takes its baseline last, after its bags and its session's end (coop_steps.cpp Run).
enum class Step : std::uint8_t {
    Flush,    // what this copy changed is told now (CoopWorldsTellPending: progress, slot records, items by id)
    Opener,   // the leaver's or gone player's opener, prompts and notes end (PresentPlayerGone, UsePromptEndForLeaver, FloorPromptsEnd, TownNotesEnd)
    Roles,    // the game's player's hand-over or the gone player's leave (RolesMove, RolesGone), its body the game's player again in place
    Baseline, // the slots' baseline (a star stayer's slotsync::StarLeft -> RolesLeft; apart: slotsync::Begin, floors and party told)
    Bags,     // each bag where its play reads it (FollowApart; a take's BagsBack)
    Meeting,  // the meeting's state (MergeHeld, ThereAgain, MeetForget, HostlessRowReset)
    Presence, // what this copy heard of the others' presence starts again (OtherRow's peer_*, presence_due)
    Forget,   // a gone player's per-player tables (PlayerForget)
    Member,   // a quitter's member and seat free (ReleaseGoneMember, SeatFreed)
    Session,  // the session's state (NetSessionTo; a dropped or given-up link's session forgotten)
    Hold,     // the lockstep's hold and play-on rule (HoldReset, HoldDropBegin, a silent copy's play-on)
    Notice,   // the players told (SetPlayerNotice, SetAreaNotice, SplitPlayerGone)
    Reset,    // a take's session reset (CoopResetForSession, MembersStateSetApplied, KeepOwnOptions)
    Count
};

// (Silent: a copy apart through a silence, coop-hostsilent: on every stayer it is a star split's leaver (Side::Stays); on its own copy apart,
// the check-in names the silent host gone (Side::Alone))
enum class LeaveWhy : std::uint8_t { Split, Stay, Drop, Quit, CatchUp, GiveUp, MergeFailed, GameOver, GroupOver, Silent, Elsewhere };
// (OwnCheckpoint: a copy taking its own checkpoint again as its mode ends; JoinServed: the host's side of a join's load, which takes no state
// and goes apart from the join on as the joiner does: a return's once slice 4 has those)
enum class TakeWhy : std::uint8_t { CatchUp, Resync, StateSet, StateFile, Preload, Replay, JoinLoad, JoinWait, MergeIn, OwnCheckpoint, JoinServed };
// A take's moments, each a call of its own at its place in the path (slice 3): this copy leaves for the other's state (LeaveForState); the
// other's state is about to replace its own; the other's save is in; the state is taken.
enum class TakePart : std::uint8_t { Leaves, Puts, Saved, Taken };
enum class ReturnWhy : std::uint8_t { MergeBack, Rejoin, LateJoin, CatchUpBack, HostBack };
// A return's moments, each a call of its own at its place in the path (slice 4): the link's start on this copy (Begin: its session, the
// player's member and seat back, the players told); this copy's worlds together again (MergeTogether; a new copy of the other player let
// in, CoopWorldsMayLink); a player taken into the lockstep's copies by the source's command, on every copy on its tick (MembersCommandApply).
// StarLinks: the host's link of a joiner past the pair, beside its running lockstep (BeginStar, StarJoinStart): its member and session, no
// session change of the host's own and nothing said. Loads: a join's load on both copies (netplay_join.cpp): the joiner is in the game,
// apart from the join on (its member's pane, the session Apart, the players told); its worlds' side is the take's (TakeWhy::JoinLoad).
// Held (slice 5): the merge held (CoopWorldsTick: by its time linked, or the other's own leaving): the meeting's merge is pending no longer.
enum class ReturnPart : std::uint8_t { Links, Together, Members, StarLinks, Loads, Held };

// A leave's part (slice 5). Whole: one transition is the leave (a split, a stay, a stayer's side of any leave). A pair's end or a link down
// is two, a tick apart, and each names its own steps: Link, the other player gone from this copy's link (LeaveAlone: its opening, its tables,
// its member and seat, the players told), then Worlds, this copy's own leave apart with its link down already (DropApart, a merge that did
// not hold: the roles, bags, meeting, presence and baseline).
// Every close of this copy's link (netplay_link.cpp Close) is a leave of its own parts: Link at the place the gone player is told (a
// silence's apart: the silent player's opening ends; a split's: the area's notice), then LinkDown once the link is down: the meeting
// forgotten, the session's state (apart, dropped; the link's session forgotten where its next link is to be taken). So no close ends a link
// without a leave (a host-less group's end on the copy relaying it ran none: the check's (b), slice 5).
enum class LeavePart : std::uint8_t { Whole, Link, Worlds, LinkDown };

// A hand-over (slice 5): the game's player changes, or may, with every copy still in its lockstep: no copy leaves, takes a state or comes
// back. The story's role (an event that needs Toan), her floor's opening scene handed over at its end, the group's game's player by its
// schedule, a floor's start and a scene that took the player (this copy plays on as its own member). Its one step is Roles; each site
// calls TransitionHandOver, never RolesMove or the become-due flag itself (15 sites did, each by hand: stepslint). Its name is the roles'
// mark (HandName: RolesMove's why, the roles' log line's).
enum class HandWhy : std::uint8_t {
    StoryRole, StoryRoleOver, Resident, ResidentApart, Scene, SceneOver, SceneDue, FloorMerge, FloorMergeScene, // (marks: RolesMove)
    FloorStart, SceneTookPlayer, StateFile                                                                      // (this copy's own member again: become due)
};
const char *HandName(HandWhy why);
inline bool HandBecomes(HandWhy why) {
    return why >= HandWhy::FloorStart;
}

// This copy in a leave: the one going, one staying in the lockstep (a star's stayer), or apart alone (a pair's end, a link down).
enum class Side : std::uint8_t { Leaves, Stays, Alone };

struct Transition {
    StepKind      kind;
    std::uint8_t  why;     // (LeaveWhy, TakeWhy or ReturnWhy, by kind)
    Side          side;    // (a leave's; Alone for the others)
    std::uint8_t  players; // the players it moves (bit player - 1): the leavers, the gone, the returning
    const char   *site;    // the entry point, for the log
    TakePart      part = TakePart::Leaves; // (a take's moment)
    ReturnPart    back = ReturnPart::Together; // (a return's moment)
    LeavePart     gone = LeavePart::Whole;     // (a leave's part)
};

using StepFn = void (*)(const Transition &t);

// One implementation of a step for a kind, registered beside its state (static registration: one line at file scope, after the function).
struct StepAdd {
    StepAdd(StepKind kind, Step step, const char *name, StepFn fn);
};
// (its registration object is code, not game state: COOP_CONST, which build\snapregions.py reads from the COOP_STEP line itself)
#define COOP_STEP(kind, step, fn)                                                                                         static const coop::StepAdd coop_step_##fn(coop::StepKind::kind, coop::Step::step, #fn, fn);                           COOP_CONST(coop_step_##fn, "a step's registration (coop_steps.hpp: code, not game state)")

// The entry points: each path calls its kind's, and nothing else for these steps.
void TransitionLeave(LeaveWhy why, Side side, std::uint8_t players, const char *site, LeavePart part = LeavePart::Whole);
void TransitionTakeState(TakeWhy why, TakePart part, const char *site);
void TransitionReturn(ReturnWhy why, ReturnPart part, std::uint8_t players, const char *site);
void TransitionHandOver(HandWhy why, const char *site);
// A step's implementation says it did its step for the transition under way (StepDid), each call, once past its own guard (the transition
// is its own: what it then does is decided by its site's facts). A needed step that no implementation did (none registered for this path,
// each returned by its own guard, or its twin skipped it) says "coop: STEPS FAIL: <kind> (...) skipped <step>" (the audit's S2 and S11: a
// path that forgot a step showed nowhere while a registered call that returned at once counted as run).
void StepDid();

// A leave of players no longer in this copy's lockstep while it plays on (a stayer's side: a drop, a quit, a give-up, a group's end or a
// silent apart): what they held open with the others (a question, a ready check, an opening) ends on every stayer alike.
inline bool LeaveGone(const Transition &t) {
    const auto why = (LeaveWhy) t.why;

    return t.kind == StepKind::Leave && t.side == Side::Stays &&
           (why == LeaveWhy::Drop || why == LeaveWhy::Quit || why == LeaveWhy::GiveUp || why == LeaveWhy::GroupOver || why == LeaveWhy::Silent);
}

// The table: whether a transition needs a step (the only place "not applicable" is decided).
bool StepNeeded(const Transition &t, Step step);
const char *StepName(Step step);
const char *KindName(StepKind kind);

// The check (b): a primitive change seen (what: "apart", "together", "link down", "state applied", "player out", "player in"). A transition
// of that kind opened within kStepsGrace link ticks before or after it matches it; else the check says it. StepsTick (each tick) lapses them.
// (also: other kinds that match it, a bit each: this copy apart or together by a state it took is a take's; the game's player changed is
// any kind's, each has a roles step)
void StepsSeen(StepKind kind, const char *what, std::uint8_t also = 0);
inline constexpr std::uint8_t StepKindBit(StepKind kind) {
    return (std::uint8_t) (1u << (int) kind);
}
inline constexpr std::uint8_t kStepKindsAll = 0x0f;
void StepsTick();
inline constexpr std::int64_t kStepsGrace = 60;

} // namespace coop
