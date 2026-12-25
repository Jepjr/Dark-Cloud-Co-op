// coop-downrevive (Jep 11-30): a downed player gets retail's death menu (the member change's mode 1, menu_dungeon.cpp: "Use Stand-in
// Powder." / "Leave (1/2 the $)", qchr.mes 1) with a third row of co-op's, "Request help". Design: debug/scratch/down-revive/design.md.
//
// Retail (movechara.cpp GAME_TASK_DEAD): the knock-out plays, then "<name> is nearly destroyed." and the menu, which the player cannot close;
// the world stands still behind it. In co-op the world cannot stop for one player in the lockstep, so the one lying down is in a pause
// state instead: its pad reaches the menu alone, it takes no hits and no monster goes after it (as the co-op down already holds), and it
// counts as paused for the zone's hold (coop_pause: every player of the floor paused, in a menu or down holds the world).
//
//   Use Stand-in Powder.  retail's rules: greyed in a Limited Zone (and Osmond on ground kind 10: "Too risky ..."), refused with none in
//                         the player's own bag, and refused when no member is free to change to (alive, joined, played by nobody): the
//                         player stands up as that member with its own life, the powder spent.
//   Leave (1/2 the $)     retail's death exit: half the player's own purse, always (no Escape Powder spent, not free on a cleared floor);
//                         the player leaves alone (CoopWorldsExitBy), the others play on.
//   Request help          (Jep's B: a prompt under retail's box, its Triangle; not a row) the menu stays open; the others hear the player's member's voice (its first attack shout) and see "Needs
//                         Revive" in its party row; again only after kRequestWaitTicks.
//                         Local only (game.coop_revive_anywhere off, the default): the players on its floor; anywhere: every player.
// The menu closes when the player is up (revived by a Cross question, a bag's Revival Powder, a Stand-in), leaves, or every player is
// down (the game over). Its steps are lockstep state, stepped on every copy from the agreed pads; it is drawn on its player's screen
// alone. DC_COOP_MUTATE=deathmenu_off (twin): no death menu, the down as before (the Triangle's Move-page menu).
#pragma once

#include <cstdint>

#include "coop/player_no.hpp"

namespace coop {

// Jep's answers (11-30), each in one place so a later answer is one edit here.
namespace deathrules {
constexpr bool        kLeaveAlwaysHalf = true;            // Q2 (Jep 11-30): retail's death exit, half always (false: the Move page's rules)
constexpr bool        kDownCountsAsPause = true;          // Q3 (Jep 11-30): the one down counts as paused for the everyone-paused hold; never a freeze alone
constexpr int         kRequestWaitTicks = 30;             // Q4 (Jep 11-30): about 0.5 s between one player's calls
constexpr int         kRequestSound = 420;                // Q5 (Jep 11-30): SE_CHARA_SHOUT, the member's attack sound
constexpr bool        kRequestFlat = true;                // Q5 (Jep 11-30): its table's volume, never by distance
constexpr const char *kRowRequest = "Request help";       // Q6: the menu's third row (its place in retail's box: still to show Jep)
constexpr const char *kPartyRowRequest = "Needs Revive";  // Q6 (Jep 11-30): the party row's words
constexpr const char *kPartyRowUp = "Not Down"; // coop-staleperson: the powder that came back
constexpr bool        kStandInRefusesWithNoFree = true;   // Q1 (Jep 11-30): retail's Stand-in kept, refused when no member is free
constexpr int         kFallTicks = 0x3C;                  // retail's DeadKeyStartWait: the knock-out before the menu
} // namespace deathrules

// Whether the death menu is in play (co-op on, its twin off).
bool DeathMenuOn();
// Every tick of play on a floor, every copy alike (coop_pause's tick): each player's death menu steps on its agreed pad.
void DeathMenuStep();
// Whether player (1 up) has its death menu up now (the pause's hold, the Triangle's down menu, the draw).
bool DeathMenuUp(int player);
bool DeathMenuUp(coop::MaybePlayer player);
// A body's Stand-in member picked in its death menu and not loaded yet, -1 none: coop_party's PickPartner loads it though the body
// lies down (the load takes that member's own down count; the fallen one keeps its own).
int DeathMenuStandInFor(int player);
// The draw's reads (this copy's player's menu): its cursor (0-2), whether Stand-in Powder is greyed, whether Request help waits, the
// refusal note (nullptr none), its purse and its Stand-in Powders (retail's window shows both). False when no menu of that player's is up.
bool DeathMenuView(coop::MaybePlayer player, int *cursor, bool *standin_grey, bool *request_waits, const char **note, int *gilda, int *powders);
// game.coop_revive_anywhere (the host's, adopted by the link): every player hears a call and may revive; off, the players on its floor.
// DC_COOP_MUTATE=revive_local_only (twin): local only whatever the key.
bool ReviveAnywhere();
// A call for help heard from a player apart (another world; coop_worlds' progress kWhatHelp), on this copy: hears (anywhere, or this
// copy's player on its floor's other half) plays member's attack voice and shows the notice, once a call (count).
// anywhere: the call's game.coop_revive_anywhere; on_floor: this copy's player on its floor (its other half). Anywhere, the caller is
// remembered as down apart (its member) for a minute or until revived: the Items page's Revival Powder may reach it (RevivePowderReach).
void DeathMenuHelpHeardApart(int caller, int member, int count, bool anywhere, bool on_floor);
// Whether this copy has heard a call for help from a player apart (anywhere) it may still answer (the tests' menu-use hook).
bool DeathMenuCallHeardApart();
// A local menu's step (coop_fullmenu LocalGameLoop), on its owner's copy, around its writes: the Items page's Revival Powder on a member
// another player plays apart (this world's copy of its life is stale: life is not synced across worlds). Begin, before the step's
// writes are taken: each such member's life in the menu's view is 0 when a revive may go to it (revive from anywhere, and its player
// called for help: retail's own page then offers Use, as for any member with no life), else at least 1 (no Use: local only, or no call).
// Check, at the end of the step, before its writes are taken: a life that rose from 0 was a Revival Powder used on it (retail's
// ItemUseFunc): the revive goes to its player's world (kWhatRevive), and the view's 0 is put back, so the menu writes no life of it.
// End, after: the real lives back. The page's powder is spent as retail's use spends it. DC_COOP_MUTATE=revive_local_only (twin).
// The town's menu (a player alone in its world: a town, a house) steps the same way, inside CoopTownMenuStepBegin / End. Nested: the outer
// step's view stands.
void ApartReviveViewBegin(int owner);
void ApartReviveViewCheck(int owner);
void ApartReviveViewEnd();
// A revive from apart (coop_worlds' kWhatRevive), on each copy of the downed player's world: half its life, as retail's powder; the
// down's own rule (a life above 0 while down) gets it up.
void DeathMenuReviveFromApart(int downed, int reviver, std::uint32_t gift); // (gift: the powder's number if it goes back)
// coop-staleperson: a powder used on that player from apart is back in its user's bag (they were not down): said on its user's own copy.
void DeathMenuPowderCameBack(int downed);
// coop-deathmenub (Jep's B): the menu drawn as retail's own (coop_deathlook.cpp: the member change's mode 1, its ring, window, hand and
// panels) with the prompt "[Triangle] Request help" under it, never a row; false when its pictures or messages will not load (the
// option box then, as before). DC_COOP_MUTATE=deathmenu_box (twin): the option box with Request help as a third row, as before.
bool DrawDeathMenuRetail(coop::MaybePlayer local, int cursor, bool grey, bool waits, int gilda, int powders);
void DrawDeathMenuRetailReset();
// Whether the menu has retail's two rows and Triangle's prompt (Jep's B), or the third row (the twin).
bool DeathMenuRetailLook();
// The session over, a state set laid over this copy: every menu closed.
void DeathMenuReset();

} // namespace coop
