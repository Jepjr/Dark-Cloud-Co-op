#pragma once

#include "coop/player_no.hpp" // coop-playerno-a3: the player type

#include "coop/game_ns.hpp"

// The partner's swings and shots, the monsters' hits on it, and pad 2's combat buttons: charging,
// lock-on, aiming, weapons and items.
//
// Pad 2 (fixed buttons, so linked copies agree whatever each one's OK/NO setting):
//   Cross       tap swings (or opens a door or chest), and a tap mid-swing goes on with a melee member's combo
//               (coop-swapcombo: its retail key's chain); held past the first swing it charges, and letting go
//               lands a charged blow or shot (one and a half times the damage); the second level,
//               which a character reaches once it has its event skill, adds a wave as strong round
//               the partner, as the player's does.
//   Circle      tap locks onto the nearest awake monster in front, or the next one when locked; held
//               for 24 ticks lets go. Locked, the partner faces the monster and its shots fly at it.
//   R2          held plants the partner's feet: the left stick turns it and tilts the aim, a line of
//               dots shows where a shot goes, and Cross fires.
//   Square      uses the item picked from the shared pack: food heals the partner, bombs, stones and
//               fruit are thrown ahead (or at the locked monster).
//   D-pad       Left and Right pick the item; Up opens her element ring with her Element Quick Select on (coop_wheel.cpp).
//   Triangle    opens the partner's panel under its life bar (weapons and items; the game does not
//               pause): Up and Down move, Left and Right change page, Cross equips or uses,
//               Triangle or Circle closes. The partner stands still while it is open.
//
// Everything here moves only with the two pads and the game's state, so linked copies keep step.

#include <cstdint>
#include <vector>

#include "platform/input.hpp"
#include "coop/coop_actor.hpp" // coop-six: kMaxPlayers
#include "healeffect.hpp"

namespace dc::game {
class CCharacter;

struct WEAPON_HAVE;
struct COLLISION_HIT; // G15: MemberSwitchHitAny
class CDungeonEventData;
// coop-p2hurt2 (recipe, game/dun/gameloop.cpp): retail's ambient pulse state exchanged with a body's own (PulseRun).
void UnitAmbientAnimeExchange(float *rgb, float *count, float *speed, int *timer, int *flag);
} // namespace dc::game

namespace coop {

constexpr int kThrows = 2;

// A thrown item in flight: where it is, its velocity, the item and the ticks it has left.
struct Throw {
    float pos[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float vector[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int   item = -1;
    int   life = 0;

    bool operator==(const Throw &) const = default;
};

struct Combat {
    // Pad 2's buttons last tick, for presses and releases.
    std::uint16_t buttons = 0;

    // Cross is held this tick; Cross has been held since the swing began.
    bool cross_down = false;
    bool held = false;

    // The charge under way: whether the swing is held at its charge, ticks charged, the level reached
    // (0 to 2), and the damage scale of the blow or shot it releases.
    bool  charging = false;
    int   charge_ticks = 0;
    int   charge_level = 0;
    bool  charged_blow = false;
    float scale = 1.0f;
    int   charges = 0;
    // v03pt-b (Jep's playtest 1, report 11): Ruby's charge light, as BattleActionPlay_Ruby sets it on her ring hand when
    // her charge (motion 14) starts: the ring effect's slot it holds (-1 none), and charge_time as retail counts it (to 60).
    int   charge_light = -1;
    int   ruby_charge_time = 0;

    // coop-swapcombo: a melee member's chain and charge as its retail key runs them (MeleeRule, coop_combat.cpp): a press
    // in a stage queues the next; the stages that hit in the chain under way and in the last one ended; the charge's
    // wind-up (Ungaga's 13 before his pose); the charged release's motions (its index + 1, 0 none; release_two: the
    // second level's), and the motion its blow last landed in (the tests').
    bool combo_queued = false;
    int  chain_hits = 0;
    int  last_chain = 0;
    bool winding = false;
    int  release_step = 0;
    bool release_two = false;
    int  release_blow_motion = -1;

    // coop-comboaudio: Toan's leap as retail's (BtActStatus.jumping, jump_velocity_y: Walk adds it to her step each tick and takes
    // 0.1 off, as DunMoveChara does the player's), and her height over the floor below her (ground_height: the leap lands under 2).
    bool  jumping = false;
    float jump_vy = 0.0f;
    float ground_height = 0.0f;
    bool  swinging = false; // ToanKey_Play's / UngagaKey_Play's BtActStatus.swinging: set by her key step, cleared by StepGauge

    // The partner's "speed" gauge (0 to 100) as the game keeps the player's (BtActStatus.action_gauge):
    // a tap's swing costs none of it, a charge empties it, and it fills back at its weapon's speed
    // (StepGauge). The bottom-left panel shows it on the copy whose player is P2.
    float gauge = 100.0f;

    // coop-swapfix: the partner's guard, as the player's (DunMoveChara, action_on 6): R1 held while
    // locked on raises it (motion 8), holds it (9) and lowers it once let go (10); 0 when not guarding.
    // Blows (hit kind 3) that land while it holds are blocked; blocks counts them.
    int guard = 0;
    int guard_ticks = 0;
    int blocks = 0;

    // The monster locked onto, or -1, and how long Circle has been held.
    int lock = -1;
    int circle_ticks = 0;
    // coop-p2controls3: her L1's place in the lock-on's order and how many it had (retail's targetCursorShiftNo / ShiftRot).
    int lock_shift_no = 0;
    int lock_shift_rot = 0;
    // coop-lockon1118: her lock-on cursor's count, retail's targetCursorCnt for her (setTargetCursor's countdown, LockOnCountdown): 8 as a
    // lock is taken, down to 0 while it holds, up a quarter a tick while it slips; past 8 the lock lets go. Her corners' size reads it.
    float lock_cursor = 8.0f;

    // R2 held: the partner's aim, a yaw and a tilt (up positive).
    bool  aiming = false;
    float aim_yaw = 0.0f;
    float aim_pitch = 0.0f;

    // The item Square uses (an item number, -1 for none) and ticks before the next.
    int item = -1;
    int item_wait = 0;

    // coop-p2feather: her Square held with a Dran's Feather selected, her run boosted this tick.
    bool boost = false;

    // coop-p2throw: her quick-slot throw as retail's (BattleActionThlow): 0 none, 1 aiming (Square held, motion 26, the landing
    // point walked with the stick), 2 throwing (motion 27 up to the release frame), 3 the throw's tail. Locked on, it starts at 2.
    // v03pt-effects: her field drink as retail's (motion 0x1C, BattleActionDrink): the item being drunk (-1 none), the motion's
    // clock last tick.
    int   drink_item = -1;
    float drink_time = 0.0f;
    int   drink_stage = 0; // 1 its sound played, 2 its glow
    int   throw_stage = 0;
    int   throw_item = -1;
    int   throw_ticks = 0;
    bool  throw_locked = false;
    float throw_aim[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float stick_x = 0.0f;
    float stick_y = 0.0f;

    // The panel: open, its page (0 weapons, 1 items) and row.
    bool panel = false;
    int  page = 0;
    int  row = 0;

    // Each shot's damage scale, beside the shots it scales.
    float shot_scale[4] = {1.0f, 1.0f, 1.0f, 1.0f};

    Throw throws[kThrows];

    // The member the partner was last tick: a swap drops what the last one was doing.
    int chara = -1;

    // Pad 2's wheel was open last tick.
    bool wheel = false;

    // Ticks before healing water heals the partner again.
    int heal_wait = 0;

    // Monsters whose kill StepKills has credited (until alive again); kills credited and the last one's ABS.
    bool credited[16] = {};
    int  kills = 0;
    int  last_kill_exp = 0;

    // The weapon (item and slot) the partner's hand was last seen with (-2 for not yet), wear and
    // breaks taken, and ticks toward a healing weapon's next point of life.
    int held_item = -2;
    int held_slot = -2;
    int wear_ticks = 0;
    int breaks = 0;
    int regen_ticks = 0;

    // Ticks toward the partner's poison's next bite.
    int poison_ticks = 0;

    // coop-p2hurt: the hurt motion a blow it lived through plays (6 the flinch, 4 the knockdown; 0 none) and the
    // knock-back it pushes it with, as BtCheckDamageProc's action_on 5/4 and blowVelo for the player; hurts counts them.
    int   hurt = 0;
    float blow[3] = {0.0f, 0.0f, 0.0f};
    int   hurts = 0;

    // The turn of Osmond's propeller.
    float propeller = 0.0f;

    // Counts the automated tests (coop_combat_test.cpp) read: blows and shots made and the last one's
    // damage, charge waves, shots that struck a monster, thrown items landed, hand models reloaded.
    int blows = 0;
    int last_blow_damage = 0;
    int waves = 0;
    int last_wave_damage = 0;
    int shots_hit = 0;
    int throws_landed = 0;
    int reloads = 0;

    // Every field, for the reset test's check against a fresh boot.
    bool operator==(const Combat &) const = default;
};

// coop-six wave 1: each player's fighting, by player number - 1, beside g_bodies (coop_core.hpp): CurCombat() is the body's
// that a BodyScope points at (R3 S0: none outside one: UnscopedCombat).
extern Combat  g_combats[kMaxPlayers];
extern Combat *g_body_combat;
Combat &UnscopedCombat(); // R3 S0 (coop_core.cpp): a read outside any BodyScope, said once; a zeroed record (R3 S12)
inline Combat &CurCombat() {
    if (g_body_combat == nullptr) [[unlikely]] {
        return UnscopedCombat();
    }
    return *g_body_combat;
}
// coop-p2actions: her first-person view (retail's R2 view, GAME_TASK_EYE_CAMERA) is on, on every copy alike; its eye and the
// point it looks at (EyeCamera's). Her own copy draws from it (CoopViewChoose).
bool PartnerFirstPerson();
void PartnerEyeView(float *eye, float *ref);
void PartnerHandStep(); // coop-p2eyehand: her view's hand (retail's CharaHand) and the slingshot it holds, stepped on every copy
bool PartnerWeaponHold(bool hold); // coop-p2eyehand: her weapon onto her view's hand's "pati1" (true) or back to her body's "weapon"
int CombatPressCount(); // coop-p2actions: new Circle/Triangle/Square presses her combat input took so far (a test's count)

// The partner's equipped weapon, or null when its slot holds none (a stand-in that has not joined has
// slot -1).
const WEAPON_HAVE *EquippedWeapon(int chara);

// A blow's damage before the charge, from the member's own weapon (or its starting one), and the
// defence a hit on it is reduced by; the member that has a weapon when it has not joined starts with.
int  BaseAttack(int chara);
int  Guard(int chara);
int  StarterWeapon(int chara);
bool Stamina(int chara);

// The test bot (DC_COOP_TEST=name, coop_combat_test.cpp): CombatTestTick runs it once a tick from
// DunMoveChara, CombatTestPad puts the pad 2 buttons it holds into pad. Both do nothing unless set.
void CombatTestTick();
bool CombatTestPad(InputPadState &pad);
// coop-comboaudio: pad 1's buttons the bot holds (the combo rows' P1 attack), ORed into the game pad's port 0 as it is read
// (MenuFilterPort); 0 unless set.
std::uint16_t CombatTestP1Buttons();

// Puts all of combat's state (CurCombat(), the floor it last saw, whom each monster goes after) back as a
// fresh boot has it. CoopResetForSession calls it when a linked session starts over.
void CombatResetForSession();

// The partner's "weapon ready" gauge (0 to 100), as the copy whose player is P2 shows it in the
// bottom-left panel: full when it can swing, filling through a swing and through a charge (full at the
// level its character can reach). Read only.
int PartnerGauge();

// coop-comboaudio: whether her attack runs her member's retail key (coop-swapcombo's MeleeRule: Toan, Goro, Ungaga), whose sounds
// coop_audio plays at retail's frames.
bool PartnerMeleeKey();

// Fills the partner's gauge back one tick, as MotionDrive fills the player's; Walk calls it each tick.
void StepGauge();

// What CoopDrawWeaponPanel last drew (for the tests; draw-side only, nothing in the tick reads it but
// the test bot): whether it drew the panel in place of the player's, the weapon, the gauge, and
// whether the weapon's own icon could be drawn, and the sheet it was copied from (1 itemlst.img's,
// which shares the HUD's palette; 2 allicon.img's; 0 none).
struct WeaponPanelShown {
    bool drawn = false;
    int  item = -1;
    int  gauge = -1;
    bool icon = false;
    int  icon_item = -1;
    int  icon_sheet = 0;
    int  frames = 0;
};

extern WeaponPanelShown g_weapon_panel_shown;

// What CoopTopStatusInfo last drew in P2's place (tests only): whose, its life and weapon line.
struct TopStatusShown {
    bool drawn = false;
    int  chara = -1;
    int  life = 0;
    int  life_max = 0;
    int   whp = 0;
    int   whp_max = 0;
    int   item = -1;
    float water = 0.0f;
};

extern TopStatusShown g_top_status_shown;

// Whether this copy's own player is P2 (linked copy B) with P2 on the floor.
bool LocalIsPartner();

// Ruby's ring magic for the partner: ring shots launched, how many fly now, and the element loaded
// (-1 for none).
int RingShots(int *active, int *element);

// Osmond's muzzle flashes set off for the partner, and whether his gun's own effect is the one loaded.
int MuzzleFlashes(bool *loaded_osmond);

// The texture block P2's effect (Ruby's ring, Osmond's muzzle flash) is loaded into.
int PartnerEffectBlock();
// coop-osmondflash: that block's textures as the effect loaded them (the effectblock test's reference).
const std::vector<u_long> &PartnerEffectLoaded();

// Whether that state is as a fresh boot has it; why says what is not.
bool CombatIsFresh(char *why, int size);

int  Damage();

// The partner's own ailments (its member's in the save), set as BtSetStatusErr sets the player's,
// and whether it has one.
void PartnerSetAilment(int player, int status); // (R3 S4: player p's member)
bool PartnerAilment(int player, int status);
void PartnerSetAilment(int status); // (the body in scope's)
bool PartnerAilment(int status);

// Event scripts 0xF and 0x10 (a trapped chest) are the partner's: their bomb and ailment go to it.
extern bool g_trap_by_partner;
void        TrapOpenedByPartner();

// coop: gaps2
// A trap circle (CDungeonMap's trap_circle) the partner steps on springs for the partner, as
// DistTrapCircle and Run_TrapCircle do for the player: its own stamina, its own weapon's change, its
// purse, or all the monsters' stamina. Walk calls it each tick of play.
void PartnerTrapCircle();

// coop: gaps2
// Whether the partner sits out this floor: only one member may fight on it (res_limit_zone_current 0
// to 5) and the partner is not that member. Its swing, shot, aim and items are then refused.
bool SitsOutFightZone();

// The player's own down while the partner is up (Jep: eject only when every player is down):
// PlayerGoesDown takes the player down instead of the game's death and is true when it did;
// PlayerDownStep runs it each tick (0 not down, 1 down, 2 both now down: the game's death runs);
// BothDown is whether the partner is down too, so the game's death goes to its game over.
bool PlayerGoesDown();
int  PlayerDownStep();
// Whether the player lies down now (it neither walks nor turns; DC_COOP_MUTATE=p1spin turns it, the twin).
bool PlayerLiesDown();
bool BothDown();
// coop-downmenu (the developer's rc5b playtest, 11-19): whether player (1 up) lies down now: player 1 by the co-op down (PlayerLiesDown, the one
// rule coop-fpsound's first-person refusal reads too), every other player by its own body (BodyPlays, coop_core's BodySlotOf: players 2-6 alike).
// Retail never had a player lying down in play (its down is the game over), so its lock-on, its monsters' target and its menu never
// asked; each asks this now.
bool PlayerDown(int player);
// R3 S3: whether player p's body (any player but the resident: BodyPlays) lies down; DownOf's body half (coop_player.cpp).
bool BodyDown(int player);
// coop-foldcombat (v0.3 same rules): whether player (2 up) has a body playing on this copy (player 2's partner body, players 3-6's own
// bodies: a star copy's or a test seat's; its slot coop_core's BodySlotOf): the one rule the down, the revive and the down menu read.
bool BodyPlays(int player);
// coop-downmenu: player (1 up), lying down, leaves the dungeon by their menu's way out (its close command, every copy): they get up with a
// quarter of their life (the old free get-up's) as the fade begins, so they arrive in the town standing, not with no life.
void DownPlayerLeaves(int player);
// coop-downmenu test hooks, on every copy alike (coop_pause's test tick): DC_COOP_TEST_DOWN=P:T, player P goes down at press clock T (its
// life out, the co-op down as a blow gives it); DC_COOP_TEST_DOWNTRACE=1, every 30 ticks of the press clock each present player's down,
// lock-on (held, and the monster ready for it) and how many monsters go after it.
void DownTestTick();

// Whether owner (a hit's) is the partner's: its character, on the floor, not the controlled one's.
int  HitBodySlot(int owner); // coop-six wave 2d: the body slot whose member owner is, -1 the game's player's

// Wears the partner's weapon as BattleSubWeaponDmg wears the player's (break, Auto Repair Powder and
// all); 1 or 2 when it broke, as that returns.
int PartnerWeaponWear(float amount, int kind);
// Gives one of the partner's hit records its weapon's element and monster bonuses.
// G11b: what a co-op body's hit is, for its tags (MarkHit): a plain blow, its charged special (the wave), a shot
enum class HitKind { Melee, Special, Shot };
void MarkHit(int hit, HitKind kind);
// G11b: a hit's owner as its member (a co-op body's blow is tagged kBodyMeleeOwner + its member: MarkHit); -1 none
constexpr int kBodyMeleeOwner = 100;
int           HitMember(int owner);
// G15 (Jep 12-01, playtest 2 #16: game.coop_member_spots_any, the host's, default off): member's spots for every player.
// MemberSpotsAny: the option is on and member (0-5) has joined the party (MemberAvailable; the game's debug mode lends every one).
bool MemberSpotsAny(int member);
// A member's hit switch (dungeoneventman.cpp CheckCollisionDataHit: chara_no its member, key_id its attack or element) and a hit
// retail's own test refused (not the member's, or not its attack): whether it opens by the option's rule for that member.
bool MemberSwitchHitAny(int chara_no, int key_id, const dc::game::COLLISION_HIT &hit);
// The game's event search at pos (CDungeonEventMan::SearchDataSlotPos, the dungeon loop's two calls in movechara.cpp); when it finds
// nothing, the first switch (on, a member's) a live hit opens by MemberSwitchHitAny within its radius, as retail's own hit test.
dc::game::CDungeonEventData *SearchDataSlotPosAny(float *pos);
// The member a spot's program (360-375: Goro's, Ruby's, Ungaga's switches, Osmond's spots) is told it is used by
// (_GET_NOW_USER_ID), user being the user's own: the spot's member while MemberSpotsAny holds for it; user otherwise (Xiao's gaps
// 300-302/350/351 untouched: their scene is G16's).
int  MemberSpotUser(int script_no, int user);
int  MemberSpotMember(int script_no); // the member a spot program (360-375) is (Goro's, Ruby's, Ungaga's, Osmond's); -1 another
bool Ranged(int chara);
void StartStage(int stage);
// coop-xiaostamina: whether the partner may start an attack now (Xiao's and Ruby's shot waits for a
// full gauge, which StartAttack then spends).
bool AttackReady();
void StartAttack();
void Shoot();
void StepAttack();
void StepShots();
void TakeHits();
void BeginHurt(int hurt, int kind); // coop-p2hurt: her hurt motion from CurCombat().blow

// coop-p2hurt2 (p2-like-p1): retail's ambient pulse on a player's body after a hit or a revive (setUnitAmbientAnime: the model
// lit to a colour and back over `speed` draws, `time` times; unitAmbientAnime steps it each draw). Player 1's is retail's own; each
// other player's body runs that same routine on its own state (coop_party.cpp, UnitAmbientAnimeExchange). Draw-only, not game
// state. Player is 1 up.
void SparkleStart(int player); // v03pt-fx2: a body's swap sparkle model (coop_party.cpp)
void SparkleTick(int player);
void DrawSwapSparkle();
coop::PlayerNum PulseOwner(); // v03pt-b: the pulse of the body in scope: its own player's (coop_party.cpp)
void PulseSet(coop::MaybePlayer player, float speed, float time, float red, float green, float blue);
bool PulseStep(coop::MaybePlayer player, float *colour); // the draw's ambient while it runs (true)
void PulseRead(coop::MaybePlayer player, int *flag, int *timer, float *count); // its state now (tests)
constexpr int kReviveInvincible = 0xA0; // retail's revive (GAME_TASK_REVIVE_DONE): BtActStatus.invincible_frames 0xA0

// coop-p2hurt: the partner at no life lies down (Jep's down rule): its play stops and the dead motion holds. A blow,
// thirst and poison (Jep's 2026-10-28 playtest: P2 poisoned to 0 showed near death but was never down) all come here.
// why names the cause in the log.
void PartnerFalls(const char *why);

// coop-p2hurt: a blow it lived through plays its hurt motion to its end (6 the flinch, 4 the knockdown) and holds its
// play meanwhile, as action_on 5/4 hold the player's. True while it plays; Walk adds HurtPush's knock-back to the walk.
bool StepHurt();
void HurtPush(float *velocity);

// Reads pad 2's combat buttons for the tick, cross_pressed being Cross's press. Returns true when
// the partner stands still this tick: swinging, charging, aiming or in its panel.
bool CombatInput(const InputPadState &pad, bool cross_pressed);
void PartnerSwapLock(bool keep); // coop-p2controls: her ring swap keeps or drops her lock-on (her own Swap Keeps Lock-On)
// coop-lockon1118: her lock-on kept or let go each tick by player 1's rule (setTargetCursor's keep and countdown, run for her body).
void StepHerLock();

// The partner's guard for the tick (R1 held while locked on); true while it guards.
bool StepGuard(std::uint16_t buttons);

// Drops pad 2's charge, aim and panel while something else (the member wheel) has pad 2, and takes
// its held buttons as already pressed, so none fires when pad 2 comes back.
void CombatCancel(std::uint16_t buttons);

// coop-strafe: whether the partner walks locked on this tick, as the player does with a lock (DunMoveChara's lock-on
// branch): locked, not aiming, not down. DC_COOP_MUTATE=strafe (twin): never (she ran at the run's pace and motions).
bool Strafing();

// coop-p2feather (Jep's 2026-11-04 playtest: the cheated Dran's Feather did nothing for P2): the Dran's Feather is retail's running item
// (ACTIVE_ITEM_FEATHER, DunMoveChara): Square held on the floor runs at 3.0 for 1.45, a use spent each frame. True while her Square
// holds the boost this tick. DC_COOP_MUTATE=p2feather (twin): never, as before.
bool SpeedBoosted();

// coop-strafe: the partner's motion while Strafing, from the way she steps (move_x, move_z, her camera's) against the
// way she faces the monster; walk when the model lacks it.
int StrafeMotion(float move_x, float move_z, int walk);

// Turns the partner to the monster it is locked onto, or the way it aims. Walk calls it after the
// stick has turned it.
void CombatFace();

// Turns Osmond's propeller on chara's model one tick on (angle is that model's).
void SpinPropeller(CCharacter *chara, float *angle);

// The propeller's turn as drawn (its world x axis in its parent's), -9 without one.
float PropellerTurn(CCharacter *chara);

// The partner's usable items in the shared pack, in pack order, each once; returns how many.
int UsableItems(int *out, int max);
int ItemCount(int item);

// The partner's weapon slots that hold a weapon; returns how many.
int WeaponSlots(int *out, int max);

// The partner's heal sparkle (HealingWater's, its own) and where it was last drawn; the heal the
// partner takes standing in a heal spring or healing water, which sets it off.
extern CHealEffect g_heal;
extern float       g_heal_drawn_at[3];
void               PartnerSpringHeal();

} // namespace coop

// On the linked copy whose player is P2, draws the bottom-left weapon panel for P2 (its weapon's icon
// and its own gauge) in place of the controlled character's, and returns true; otherwise draws nothing
// and returns false, and the game draws its own. alpha is the panel's. DunMainDraw calls it.
bool CoopDrawWeaponPanel(int alpha);

// topStatusInfo for the player this copy plays (P2's life and weapon line on linked copy B).
// DunMainDraw calls it in place of topStatusInfo.
void CoopTopStatusInfo(int y, int selected_item, int floor);

// coop-p2hurt (Jep's 2026-10-28 playtest: P1 poisoned, P2's screen showed the poison icon top right): BtStatusErrDraw for the
// player this copy plays, as CoopTopStatusInfo: on linked copy B her member's ailments, not the controlled character's. Draw only.
// DC_COOP_MUTATE=errdraw_player (twin): the controlled character's on both, as before.
void CoopStatusErrDraw(int y);

// Forgets whom each monster goes after (coop_target.cpp); CombatResetForSession calls it.
void CoopTargetReset();
