#pragma once

#include "coop/player_no.hpp"

// coop-v04-roles (v0.4, the transitions audit's proposal, debug\scratch\issues-1207\transitions.md): one hand-over for the game's single "player 1"
// state. The game's player (ResidentPlayer: the player whose member retail's globals play) changes at a dozen transitions (her floor merge, a
// scene's end, a host-less group's leader, a story role, a stay, a split, a drop, a merge, a state set...). Each moved the pieces it remembered,
// by hand. Now every place that changes one of the inputs ResidentPlayer reads calls RolesMove(why), and once the change is seen (RolesTick, the
// tick's resident hint) every piece kept for "the game's player" moves from the old player to the new one by the movers registered beside their
// tables (COOP_ROLE_MOVER). A change with no RolesMove since the last look is a gap: "coop: ROLES FAIL" (the harness's CHECK), so a new
// transition that skips it is red on the first row that crosses it.
namespace coop {

// A change of the game's player, as RolesTick saw it: from (the old one, nobody off a floor) to (the new one) and why (the RolesMove that
// named it).
// (ints, 0 nobody, as ResidentPlayer answers them: typed when ResidentPlayer is, item 10's)
struct RoleChange {
    int         from;
    int         to;
    const char *why;
};

using RoleMover = void (*)(const RoleChange &change);

// A piece of the game's player's state kept by player (or by body slot) registers its mover beside its table: run at every change, in the
// order registered. (Static registration: one line at file scope.)
struct RoleMoverAdd {
    RoleMoverAdd(const char *name, RoleMover mover);
};
#define COOP_ROLE_MOVER(name, mover) static const coop::RoleMoverAdd coop_role_mover_##name(#name, mover)

// The transition that changes the game's player says so, why a short literal ("stay", "group resident", "state set"...): the next RolesTick
// runs the movers if the game's player changed, and says the change without a FAIL.
void RolesMove(const char *why);

// Each look at the game's player (ResidentHintTick: the tick's start, the motion's, the step's, the draw's): a change runs the movers; one
// with no RolesMove since the last look says "coop: ROLES FAIL: player A -> player B without a hand-over". DC_COOP_MUTATE=roles_handover_skipped
// (twin): no RolesMove is marked (every change then says the FAIL).
void RolesTick();

// A player out of this copy's lockstep while this copy plays on linked (a split's stayer, a stay, a drop, a catch-up's leave, a failed merge):
// the stayers' per-player baseline for that player (slotsync::StarLeft: its slots' versions, its characters' word) runs here. RolesTick
// sees each player leave the copies; one whose baseline was not marked within kLeaveGrace link ticks says "coop: ROLES FAIL: player N
// left ... without its leave baseline" (the catch-up's leave skipped it: coop-v04-catchupmeet). DC_COOP_MUTATE=roles_leave_skipped (twin):
// none is marked.
void RolesLeft(int leaver);
// A gone player's leave (a drop, a quit, a crash: PlayerForget): who comes again comes as a first join, so its stayers keep no baseline for
// it; the leave check takes this as its step (DC_COOP_MUTATE=roles_leave_skipped: not marked either).
void RolesGone(PlayerNum player);

} // namespace coop
