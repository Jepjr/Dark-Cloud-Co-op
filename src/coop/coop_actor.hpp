#pragma once

#include "coop/game_ns.hpp"
#include "coop/player_no.hpp"

namespace dc::game { struct BT_ACT_STATUS; struct BOMB_INFO; class CFrame; }

// coop-actorswap (root cause 1, root-cause-analysis-20261030T061957-8e89.md and root-cause-review-2026-10-30.md): retail's
// actions read "the player" from the main character's globals (CharaMain, UserStatus->cur_chara, the pack, the purse, the
// game pad's first port). An actor swap puts another player's actor in those globals for one retail action and takes it
// back after, inside the step on every copy alike, so that player runs retail's own code for it (the Georama editor's
// SwapIn/SwapOut, coop_georama_own.cpp, generalised from one subsystem to the player).
//
// Built on a player table, never on "him and her": players[0..kMaxPlayers-1], entry k is player number k + 1. Entry 0's
// actor lives in the globals themselves (the resident); a swap exchanges the resident's values with entry k's, so a second
// exchange puts everything back byte for byte (the swap-roundtrip self-test, TESTING-STANDARD.md "Root fixes"). The copy's
// own entry (ActorLocalIndex, what it presents) is kept apart from the player numbers the step runs.
//
// What one swap exchanges (each read from code, 2026-10-30):
//   - the body: CharaMain's bytes with the entry's CCharacter (player 2: CurBody().chara), its cloth pointer rebased to its
//     own cloth_buf, CharaFrame (= CharaMain.frame) and nowUnitNow following;
//   - the member: UserStatus->cur_chara with the entry's character (player 2: CurBody().loaded_chara); stats per member
//     (hp, weapons, equipped slot, water) are then read for the swapped-in member, as the design wants them shared;
//   - the pack, its quick-use slots' uses and the purse, while the players have a bag each (OwnBags);
//   - the game pad (GamePad) with the entry's own CGamePad, fed from its agreed pad (ActorFeedPad);
//   - the other one: while k is swapped in, k's own record (g_bodies[k]: pos, heading, its body and member) holds the old
//     resident, and ResidentPlayer() (coop_player.hpp) names k (R3 S1, r3-design.md 0R S-3);
//   - the presenting player: a SoundOwner and a MessageBy for k's number live as long as the swap (cause 2's owners).
// Story-flag writes stay with the session's one owner whoever is swapped in (review risk 6): nothing here changes that.
//
// A retail sequence that runs over many ticks with one set of statics (a chest opening, a talk, a door script) either has
// its state in the context or serializes: ActorSequenceTake refuses a second player while one holds it and logs the wait
// ("actor: <sequence> serializes: player N waits for player M"), never silently.
//
// Test hooks: DC_COOP_TEST_SWAP_ROUNDTRIP=<numbers> (e.g. "1,2,6"): on a floor, once the partner is up, for each player
// number the state set is taken, swapped in and out with nothing run between, taken again and page-diffed ("actor: swap
// roundtrip player N ..."), then "actor: roundtrip done". DC_COOP_MUTATE=actorswap_leak: the swap out leaves the member
// unswapped (the self-test's twin).

#include <cstdint>
#include <string>

#include "coop/coop_bits.hpp" // coop-v04-flagbits: COOP_BITS_APART

#include "platform/input.hpp"

namespace coop {

constexpr int kMaxPlayers = 6;

// coop-six (wave 0, player-colours): each player's one colour on every screen, by player number (1 up): 1 pink (retail's own map
// arrow), 2 teal, 3 yellow, 4 green, 5 orange, 6 violet. The map arrows, lock-on corners, where-is lines and the pad's light bar
// read it; a new per-player marker reads it too. (The lobby's seat cards keep their own until Jep picks players 3-6's: six-players.md D5.)
struct PlayerRgb {
    unsigned char r, g, b;
};
PlayerRgb   PlayerColour(int player);
const char *PlayerColourName(int player);
PlayerRgb   PlayerColour(coop::MaybePlayer player);   // (nobody: player 1's, as 0 above)
const char *PlayerColourName(coop::MaybePlayer player);

// The player table.
int  ActorNumber(int index);    // index + 1
bool ActorPresent(int index);   // a player plays entry index this session (0 always)
int  ActorChara(int index);     // the party member entry index plays, -1 none
int  ActorLocalIndex();         // this copy's own entry (what it presents): 0 unlinked (the one copy presents all)

// coop-players: the table as this copy sees it, once (DC_COOP_TEST_PLAYERS=1: on a floor, once the partner is up, "players:
// ..."); coop_core's step calls it.
void ActorTableTrace();

// coop-localmenu stage 2: a player's menus as simulation state. Each copy runs its own
// player's menus; what the step reads is this bit per player and menu kind, set and cleared by an open or close command
// (kCmdMenu) on its link tick on every copy, so the copies agree whichever of them runs the menu. Player is 1 up.
// DC_COOP_MUTATE=menubit_here (twin): the bit set at once on the menu's own copy, never sent.
enum ActorMenuKind : std::uint8_t {
    kActorMenuFull = 1, // the game menu (Triangle), the first or the second
    kActorMenuTown = 2, // a town's own menu
    kActorMenuLocal = 4, // stage 3a: the menu runs on its player's copy alone; its close runs retail's close task everywhere
    kActorMenuHeld = 8,  // coop-ingamelobby: held under another split player's shared lobby screen (no menu engine; its close runs nothing)
};
COOP_BITS_APART("kCmdMenu's a (ActorMenuKind)", kActorMenuFull, kActorMenuTown, kActorMenuLocal, kActorMenuHeld); // coop-v04-flagbits
// coop-a3-roomrule (A3): by player (nobody: not in one); the int entry is the frontier for callers not yet typed (PlayerFromWire).
bool          PlayerInMenu(MaybePlayer player, std::uint8_t kinds = kActorMenuFull | kActorMenuTown | kActorMenuHeld);
bool          PlayerInMenu(int player, std::uint8_t kinds = kActorMenuFull | kActorMenuTown | kActorMenuHeld);
std::uint32_t ActorMenuBits(); // every player's kinds, 4 bits each (the checksum's)
// Once a tick, before the copy's input frame (NetplayTick): queues an open or close for each player this copy runs (its own
// linked, every present one alone) whose menus changed since the last it sent.
void ActorMenuSync();
// A menu opening every copy sees on the same tick (the lockstep's pad): the bits set at once on each, no command.
void ActorMenuOpenHere(int player, std::uint8_t kinds);
// coop-soakfix5: a resync's load (every copy, after the session reset has closed the menu engines): no player's bits and nothing
// sent, so an engine still running says so again by its command.
void ActorMenusResetForResync(int slot_alone = -1); // (slot_alone: that player's alone)

// The swap. Nested swaps are refused (false); a swap of the resident (0) changes nothing and returns true.
bool ActorSwapIn(int index, const char *why);
void ActorSwapOut();
int  ActorSwapped();            // the entry swapped in, -1 for none
int  ActorPresenting();         // the player number retail's presentation is for now: the swapped one, else 0 (everyone's)

// root1 step 1: retail's player step (DunPlayerStep, recipe 0043) run for a body under its swap changes its own actor alone: the swap
// names the body (the step's DunStepBody), and a task the body's step would switch to is its ask (DunStepAsked, the body's own, in its
// step state). StepFrameAskTake (player 2-6) hands the frame the latest ask and clears it (-1: none).
int StepFrameAskTake(int player);
// root1 step 2: the floor's start (NetplayFloorStarted, every copy): every entry's step state (g_step, coop_actor.cpp) as the floor
// start leaves the resident's.
void ActorStepFloorStart();
// root1 slot fix: every entry's step state as a fresh session has it (CoopResetForSession: a catch-up's checkpoint carries none).
void ActorStepsResetForSession();
// root1 step 4: player index's own BtActStatus (what it is doing: its action, its gauge) wherever it lies now: the globals while index
// is swapped in (or is the resident, nothing swapped), else its step state (g_step), where the resident's lies while another is in.
// Co-op's code for a body (its swing, its shot, its HUD panel) reads and spends the gauge here, the one retail's DunPlayerDrive fills.
dc::game::BT_ACT_STATUS &ActorAct(int index);
// root1 step 7a: player index's poison clock (BtStatusErrStep's poison_counter: a bite at 180), wherever it lies, as ActorAct.
int &ActorPoisonClock(int index);
// coop-v04-scenejoin test line: player index's step state as its step reads it (can_act, locks, guard, slow walk, action, run).
std::string ActorStepSay(int index);

// root1 step 9: retail's quick-use for a body (DunPlayerStep's item area). BodySlotModels: inside its swap, before its step, its slots'
// items from its own pack and a model slot of its own for a hand item (drink, throw). ActorItemDrop: its throw or drink let go (a menu
// over it). ActorBoosted: its feather runs (BtBySpeedFlag, its own). ActorBomb: its throw's aim (BombInfo, its own). DrawBodyHandModels:
// each body's hand model at its own hand (CoopDraw; retail's item draw leaves them: parked outside their swap).
void BodySlotModels();
void ActorItemDrop(int index);
bool ActorBoosted(int index);
const dc::game::BOMB_INFO &ActorBomb(int index);
void DrawBodyHandModels();
// root1 step 8: player index's lock-on, retail's own (lockOnTargetFlag / lockOnTargetNo, the L1 cycle targetCursorShiftNo / Rot, the
// cursor's count targetCursorCnt) wherever it lies, as ActorAct: its step's Circle, L1 and facing (DunPlayerStep's lock-on area) and
// setTargetCursor's keep (co-op's StepHerLock for a body) read and leave it there. ActorLock: the monster locked on, -1 none.
// ActorLockSet: locks monster (its count 8) or, with -1, lets go (the cycle back to 0).
int    ActorLock(int index);
void   ActorLockSet(int index, int monster);
float &ActorLockCursor(int index);

// Feeds entry index's own game pad from the pad the copies agreed on this tick (now) and the tick before.
void ActorFeedPad(int index, const InputPadState &now, const InputPadState &before);
// root1 step 5: the bodies' weapon trails (retail's CWeaponFx, each body's own in its swap): stepped with the game's player's
// (motionDrive) and drawn with it (the floor's draw).
void StepBodyWeaponFx();
void DrawBodyWeaponFx();
// root1 step 6: each body's shot pools stepped (motionDrive's world half) and drawn (CoopDrawShots) with its own weapon (coop_party.cpp)
void StepBodyShots();
void DrawBodyShots();
dc::game::CFrame *BodyWeaponFrame(int index); // root1 step 5: the blade a body's trail binds to (its held weapon's), null none

// RAII: in for a scope, out after.
class ActorSwap {
  public:
    ActorSwap(int index, const char *why) : in_(ActorSwapIn(index, why) && index != 0) {}
    ~ActorSwap() {
        if (in_) {
            ActorSwapOut();
        }
    }
    ActorSwap(const ActorSwap &) = delete;
    ActorSwap &operator=(const ActorSwap &) = delete;
    bool in() const { return in_; }

  private:
    bool in_;
};

// Whether an action ported onto the swap takes retail's path (true) or the mod's own one it replaces. Ported one at a time,
// each behind its switch: DC_COOP_MUTATE=actorswap_<action>_off turns that one off (its twin). Ported: "items" (player 2's food, water and cures: checkItemUsed,
// usedActiveItem), "throw" (her throwables, gems included).
bool ActorPorted(const char *action);

// The "items" action: player index uses a food, water or cure item by retail's own rule and use (checkItemUsed, then
// usedActiveItem) with index swapped in: its member's life, water and ailments change, its sounds play on its screen. The
// rule reads a quick-use slot, so the item sits in the first one for the check and the slot is put back. Spending the item
// is the caller's (her quick-use slot first, or a menu's own). 1 used, 0 refused (the refuse sound played), -1 no swap.
// Shaped for the local menus' named "item use" command (coop-localmenu), which calls it
// with the command's player index on every copy.
// coop-playfix: `quick`, the field's Square, refuses quietly (retail's Square says nothing when it has nothing to use).
int ActorUseItem(int index, int item, bool quick = false);

// The "throw" action: player index throws an item (a bomb, stone, fruit, gem or holy water: retail's quick-use throwables)
// as retail's throw does it (BattleActionThlow's release): retail's thrown item model from the swapped-in body's "item" hand,
// lobbed to the point to, or straight at it when locked; retail's item model pool flies and lands it with retail's effect
// for that item (gems included). The item's model is shared from the pool or loaded once for the entry. No hand model:
// retail draws hand models on CharaMain's hand alone. Spending is the caller's. 1 thrown, 0 refused, -1 no swap.
int ActorThrowItem(int index, int item, const float *to, bool locked);

// coop-feathersync: the items the game's quick-use slots run (activeItem.item, what the field's Square reads) taken from the
// game's pack on every copy alike, each world step before the player moves (coop_actor.cpp).
void ActorActiveItemsAgree();

// A single-instance retail sequence: true when entry index holds it (now or already); false (logged) while another holds it.
bool ActorSequenceTake(const char *sequence, int index);
void ActorSequenceRelease(const char *sequence, int index);
void ActorSequencesReset();

// The step's hook (CoopStep, once the partner has stepped): the self-test.
void ActorTestTick();

// root1 step 0 (DC_COOP_TEST_SWAP_COST=N, coop_actor.cpp): N timed swap round trips a tick (CoopStep, beside the self-test), and
// retail's DunMoveChara timed by marks: 0 its start (CoopP1WalkIntoForTest), 1 CoopBeforeMotion (the player half's end, motionDrive
// next), 2 CoopStep (motionDrive's end), the co-op step's time left out. Nothing without the switch.
void ActorSwapCostTick();
void ActorSwapCostMark(int at);

} // namespace coop
