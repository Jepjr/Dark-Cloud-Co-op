#pragma once

#include "coop/game_ns.hpp"

// R3 (debug\notes\r3-design.md 0R, Jep 11-27): the one place that knows where player p's state lives. Every player 1-6 has a slot
// (p - 1): PlayerOwn g_own[] for what co-op keeps for every player, Partner g_bodies[] for the bodies the step moves. The game's
// own globals (CharaMain, UserStatus->cur_chara, BtActStatus, the pad, the camera) hold one player on each copy, the RESIDENT, and
// keep their place, layout and meaning (other mods read them: r3-design.md 7). Code outside this file asks "for player p", never
// "is p the resident / player 1": sixlint's resident check counts such compares elsewhere.

namespace coop {

// The player whose actor the game's globals hold on this copy now (1-6), 0 for none (a copy apart off a floor: the game's Toan stands
// in). One value for every copy of a lockstep group:
//   - together (any group with player 1 in it), and on the copy of a group that left with player 1: player 1;
//   - a group apart without player 1 (the stayers of a split, a host-less group): player 2, on every copy of it (S1a's probe: player
//     3's copy in a 2-3 group holds her too); off a floor 0. (A group without player 2 would name her, absent: S9b's two-player
//     shape, r3-design.md 0R);
//   - while a merge's host state is in (until its scene's hand-over): player 1;
//   - a story event's role (CoopWorldsStoryOwner: the player who plays Toan for it) while it plays;
//   - an actor swap (ActorSwapIn): the swapped player while it lasts.
int ResidentPlayer();

// R3 S1 (r3-design.md 0R, B1/R class): the resident's own record (g_own[ResidentPlayer() - 1]; with nobody resident, player 1's
// slot): where the fields about "the player" live that the default scope had filed in the partner slot (the game camera's widening
// and midpoint, the event hold). struct PlayerOwn is coop_core.hpp's.
struct PlayerOwn;
PlayerOwn &ResidentOwn();

// The players whose bodies this copy steps as bodies (the players in play but the resident), in player order: what the step's one
// loop walks (r3-design.md 0R, S-2). fn(player).
template <class Fn>
void ForEachBody(Fn &&fn);

bool PlaysAsBody(int player); // (ForEachBody's test: player p is in play here and is not the resident)

template <class Fn>
void ForEachBody(Fn &&fn) {
    for (int player = 1; player <= 6; player++) {
        if (PlaysAsBody(player)) {
            fn(player);
        }
    }
}

// The adapter (r3-design.md 1.1, 0R "town is in the adapter"): where player p stands on this copy (4 floats), false when p is not
// on this map here. A floor: the resident's is the game's player (CharaMain), the others' their bodies (shown); a town: the town's
// table (CoopTownPlayerPos: the resident Toan and the walkers; its player-1 rule moves here at S7). The lanes add the rest of the
// accessors (heading, member, life, down) as their rules need them, each one place that asks who is resident.
bool PosOf(int player, float *out);

// Once a tick, from the world's tick: the lint's hint of the resident's slot (g_resident_slot_hint, coop_core.hpp CurBody).
void ResidentHintTick();

// The test hook's line (DC_COOP_TEST_RESIDENT=1, coop_members.cpp ResidentTrace) reads it too.

} // namespace coop
