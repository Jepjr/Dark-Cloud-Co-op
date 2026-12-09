#pragma once

#include "coop/player_no.hpp" // coop-playerno-a3: the player type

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
coop::MaybePlayer Resident(); // (ResidentPlayer as a player: nobody where it says 0)
// coop-p12sweep: the player whose slot holds no body (its member in the globals, or nowhere): the resident, except while another player plays
// a Toan story scene for it (CoopWorldsStoryTaker): then the game's player before it; the taker's own slot holds that player's member as a
// body meanwhile (StoryTakeToan's swap), stepped and drawn as one.
int ResidentSlotPlayer();
// coop-ownobjsweep: the game's player by the roles, an actor swap's swapped player aside (ResidentPlayer() outside a swap), and the
// player whose body slot holds no body by the roles (ResidentSlotPlayer() outside a swap): coop_core's BodyLoaded reads it.
int RolesResidentPlayer();
int NoBodySlotPlayer();
// rolesslice (the transitions audit's G4): a per-player table booked by role (recipe 0043's, the use prompt's: entry 1 the game's player,
// any other entry its body's slot) read beside a real player's number (the link's, a command's sender). Entry 1 is the game's player
// (ResidentPlayer), whoever it is; that player's own entry then holds player 1's member (the role swap traded the two); every other entry
// its own number. Off a floor (no game's player), each its own. DC_COOP_MUTATE=role_entry_one (twin): entry 1 player 1's, as before.
int RoleEntryPlayer(int entry);
int PlayerRoleEntry(int player);

// R3 S1 (r3-design.md 0R, B1/R class): the resident's own record (g_own[ResidentPlayer() - 1]; with nobody resident, player 1's
// slot): where the fields about "the player" live that the default scope had filed in the partner slot (the game camera's widening
// and midpoint, the event hold). struct PlayerOwn is coop_core.hpp's.
struct PlayerOwn;
PlayerOwn &ResidentOwn();

// The players whose bodies this copy steps as bodies (the players in play but the resident), in player order: what the step's one
// loop walks (r3-design.md 0R, S-2). fn(player).
template <class Fn>
void ForEachBody(Fn &&fn);

bool PlaysAsBody(coop::MaybePlayer player); // (ForEachBody's test: player p is in play here and is not the resident)

template <class Fn>
void ForEachBody(Fn &&fn) {
    for (const coop::PlayerNum player : coop::Players()) {
        if (PlaysAsBody(player)) {
            fn(player);
        }
    }
}

// The adapter (r3-design.md 1.1, 0R "town is in the adapter"): where player p stands on this copy (4 floats), false when p is not
// on this map here. A floor: the resident's is the game's player (CharaMain), the others' their bodies (shown); a town: the town's
// table (CoopTownPlayerPos: the resident Toan and the walkers; its player-1 rule moves here at S7). The lanes add the rest of the
// accessors (heading, member, life, down) as their rules need them, each one place that asks who is resident.
bool PosOf(coop::MaybePlayer player, float *out);

// R3 S3 (r3-design.md 0R, the converting accessors): whether player p lies down now (the co-op down). The resident by his own record
// (PlayerOwn::down_ticks, PlayerGoesDown; DC_COOP_MUTATE=p1spin, its twin: never, he turns), a body by its record while it plays here
// (coop_combat.cpp BodyDown). PlayerDown(p) (coop_combat.hpp) is this with co-op on.
bool DownOf(coop::MaybePlayer player);

// R3 S3: player p as the monsters see it on this floor here, down or not (coop_target.cpp reads the down apart): where it stands, its
// heading, ticks since its last swing and its member (any out pointer may be null). False when p has no body on this floor here. The
// resident's from the game's player (CharaMain, BtActStatus, UserStatus->cur_chara) and *globals true (its swing timer is the game's own,
// _GUARD_SEARCH writes it); a body's from its record while it plays here and is shown (BodySlotPlays, visible).
bool TargetPoseOf(coop::MaybePlayer player, float *pos, float *heading, int *since_attack, int *chara, bool *globals);

// Once a tick, from the world's tick: the lint's hint of the resident's slot (g_resident_slot_hint, coop_core.hpp CurBody).
void ResidentHintTick();

// The test hook's line (DC_COOP_TEST_RESIDENT=1, coop_members.cpp ResidentTrace) reads it too.

} // namespace coop
