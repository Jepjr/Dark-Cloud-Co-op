#pragma once

#include "coop/game_ns.hpp"
#include "coop/coop_debugunlock.hpp"
#include "coop/player_no.hpp" // coop-onepath S2: StepPresence by player

// The partner's character: which member it is, its life, its model, weapon and motions, where it is
// put, pad 2's member swap, and lying down and getting up.

#include "collision.hpp"
#include "dataalloc_fwd.hpp" // coop-p1body: CDataAlloc2 (LoadWeaponInto)
#include "platform/input.hpp"

namespace dc::game {
class CCharacter;
} // namespace dc::game

namespace coop {
struct Partner; // (coop_core.hpp)

// coop-debugunlock (coop_party.cpp): the session's debug mode lends the members not yet joined (DC_COOP_MUTATE=debugunlock_off:
// not). DebugLoaned: chara is lent now (not joined, not the party of one's stand-in Xiao). MemberAvailable: joined or lent.
bool DebugUnlock();
bool DebugLoaned(const CUserStatus *status, int chara);
bool MemberAvailable(const CUserStatus *status, int chara);
// A start's loans begin afresh (the lobby's open, a slot's load); save_player: the save's own player (the save image's when the
// player plays a loan); loaded: a slot's loaded status, its own data kept aside at once (else before the first loan).
void DebugLoansReset(const char *why, int save_player, const CUserStatus *loaded);
// Each tick (StandInWeaponStep): arms each loan (its starting weapon), and puts a loan's data back when the story takes it.
void DebugLoanStep(CDngStatusData *status);

bool BlockEmpty();
bool Pickable(int chara);
int  PickPartner();
// coop-chestsync: the party test hooks (DC_COOP_PARTY, DC_COOP_PARTNER), once per process: at the first floor start
// (NetplayFloorStarted), else at the first pick. apply false spends them unapplied (a copy taking the host's game).
void PartyTestHooks(bool apply);
// root1 design E: a test's member given its starting weapon when it holds none (as joining the party gives it; DC_COOP_PARTY's, and
// DC_COOP_TEST_SEAT_MEMBER's after the fixture). Whether it now holds one.
bool TestStarterWeapon(int chara);
// coop-gaprejoin: the party test hooks' progress in the state set (an extra); a test's state file keeps this copy's own
unsigned char *PartyHooksBytes(std::size_t *size);
void           PartyHooksKeep(bool before, bool state_file);
void StepSwap(const InputPadState &pad);
bool StepDown();
// coop-downmenu: the partner, lying down, gets up with that life as she leaves the dungeon by her menu's way out (DownPlayerLeaves).
void PartnerUpToLeave(int life);
bool OwnLife(int chara);
int  Life();
int  LifeAimed(); // root1 step 7b: the life it is headed to (a stepping gauge's end: retail's CheckLife reads it so)
int  LifeOf(const Partner &record);    // (R3 S11: by a record given, not the scope's)
int  MaxLifeOf(const Partner &record);
void SetLife(int life);
int  MaxLife();
void PlayMotion(int motion, int flags);
bool HasMotion(int motion);
// coop-pt1109b (Jep's 2026-11-09 playtest: in a long hall the walls go dark past the draw distance and the far player still draws bright over
// the dark): whether the other player's body is hidden on this copy. Linked copies on a floor only.
// coop-farcull (Jep's rc1 playtest: past 300 the other player vanished in plain sight, the walls round them still drawn): hidden exactly
// where this copy's floor hides the world there (BeyondFloorDraw), not at a monster's 300 between the players.
// DC_COOP_MUTATE=farplayer_clip300 (twin): the 300 rule, as before.
bool OtherBeyondClip();
bool JoinerCopy();      // B seat runs, G7 (coop-onepath S2): this copy's own player is a joiner (2-6), coop_party.cpp
// coop-farcull: what the floor's draw (CDungeonMap::DrawMap) decided for the place: a grid floor draws a map cell (160 square, centred
// on 160*col, 160*row) while its centre is within 160 * draw_dist_scale of the camera (the floor's VIEWLEVEL; 4, so 640, by default)
// and not behind the camera past one cell; the darkness past it is no wall drawn there. A place is hidden when the cell it stands in was
// not drawn on this copy's screen this frame. A floor of freely placed parts (a boss room) draws everything: never hidden.
struct FloorCull {
    float from_camera = 0.0f; // flat, from this copy's shown camera
    int   cell = -1;
    float cell_dist = 0.0f;   // the cell's centre from the camera, as DrawMap measures it
    bool  cell_drawn = false;
    bool  has_part = false;   // the cell holds a map part (one with none is never drawn: by the distance)
    float reach = 0.0f;       // 160 * draw_dist_scale
};
bool BeyondFloorDraw(const float *at, FloorCull *out = nullptr);
// coop-entrance2 (DCO-45): where the game's player is drawn (PlayerDrawnPlace: a scene's node carrying him leaves CharaMain.pos at
// (0 0 0)), for this copy's own uses of "where is he".
void PlayerDrawnAt(float *out);
// coop-entrance9: the drawn lead's cloths hanging on him (all: his cloths), for x-entrance-forest's check.
int DrawnLeadClothsOn(int *all);
// Puts the partner at the player's right hand. Every call logs "coop: P2 placed beside P1 (reason)";
// the default reason is Walk's (fallen off the floor, or the shared camera's leash).
void PlaceBesidePlayer(const char *reason = "walk: fell or leash");
void LoadWeapon(int chara, CCharacter *body = nullptr);
// coop-p1body: the same load into any body's own set (pack buffer, arena rewound to weapon_mark, weapon model, texture block); loaded says
// whether it is in holder's hand; whose names the body in the log line ("partner", "player 1's body"). shared_block: the block is the
// body's own too (the entrance stand-in's, as the lobby's models), so it is not emptied first.
void LoadWeaponInto(int chara, CCharacter *holder, u_int *pack, CDataAlloc2<1> &arena, CCharacter *&weapon, int weapon_mark, int block, bool &loaded,
                    const char *whose, bool shared_block = false);
bool ReloadWeapon();
// (test hook DC_COOP_TEST_DRAWN_MEMBERS: the members drawn on this copy's screen each frame, said as they change)
void DrawnMembersPlayer(bool drawn);
void DrawnMembersBody(coop::PlayerNum player, int member);
void DrawnMembersStandIn(int member);
void DrawnMembersGapStandIn(int player); // coop-v03pt2-g16: a stand-in gap jump's Xiao drawn in that player's place
void DrawnMembersReport();
void GrantStandInWeapon(int chara);
// coop-fx51b (tests): DC_COOP_TEST_STANDIN_REGRANT=1, after a state fixture was put back (netplay.cpp's StateFileFrameStart).
void StandInRegrantAfterLoad();
void StandInWeaponStep();
int  StarterCopies(int chara);
void NewFloorCheck();
bool Load(int chara);
bool LoadObjectAlone(int chara); // coop-ownobjsweep: the object alone, for a record already loaded (coop_party_members.ipp)
// coop-pairdesync: the slot whose body loads afresh this step as its seat comes into the lockstep (every copy on one tick), else -1
// (coop_core_joiner.ipp's StepSeatBodies, its g_seat_enters).
int SeatEnteringSlot();
// coop-joinvisuals: a floor's state set taken from the other copy: the partner's textures out of the table before the port's
// registry is made again, and her model loaded again after it where the state set stands her (netplay.cpp's apply).
void PartnerSnapshotTexturesOut();
void PartnerMotionTake(); // coop-p1follows
void PartnerSnapshotApplied();
// coop-six6reds: the seats' opening latch as the applied state set has its opening (coop_core.cpp)
void SeatOpeningsStateSetApplied();
// coop-keydoor: after a join's apply and its texture re-key, the mod's own draw-only texture blocks out of the table, so each
// loads again from this copy's files at its next draw (coop_party.cpp).
void DrawBlocksSnapshotApplied();
// coop-joinvisuals: on the tick, her member's stand-in model loaded for her floor's entrance, or put away after it.
void EntryStandInTick();
// coop-v03pt2-g16 (#16): the Xiao stand-in of a stand-in gap jump (coop_interact.cpp SpotStandInPose): loaded and put away on the tick,
// drawn in each jumper's place (CoopDrawShadow), its block out at a state set's apply.
void GapStandInTick();
void GapStandInDraw();
void GapStandInSnapshotOut();
// coop-entryshadow test measure (with DC_WORLDS_TEST_ENTRY_SHOT): the entrance stand-in's body and shadow as last posed.
struct EntryStandInPoseInfo {
    int   frame = -1;          // its count among the stand-in's poses, -1 never
    int   motion = -1;         // the body's motion
    float time = 0.0f;         // and its time
    float body_reach = 0.0f;   // widest flat reach of the body's frames from its place
    float shadow_reach = 0.0f; // and of the shadow's
    int   shadow_frames = 0;   // frames in the shadow's tree
    int   matched = 0;         // shadow frames with a body frame of their name
    float gap = -1.0f;         // their mean gap, -1 none matched
};
bool EntryStandInPose(EntryStandInPoseInfo *out);
void PartyResetForSession(int slot_alone = -1); // (slot_alone: that player's record alone)
// coop-onepath S2: player's (2-6) presence this tick, latched against a blink of its pad or link; its join and leave lines. Once a tick a joiner.
bool StepPresence(coop::MaybePlayer player, bool *rejoined);
bool StepPresence(bool *rejoined = nullptr); // (the one beside the game's player: the town's caller till S6 moves it)
// coop-pt1111k: whether player counts as there now (StepPresence's last answer), its body loaded or not yet.
bool PresenceCounted(coop::MaybePlayer player);
bool PartnerCounted(); // (the one beside the game's player: the zone's caller till S6 moves it)
// coop-onepath-putaway: whether player counts as there by a rule every linked copy reads alike (summed state: bodies put away, the floor's
// members): linked, the lockstep's membership (NetplayJoinerPlays), never the latch (this copy's IO); a lone copy by its latch (its pads).
bool PresencePlays(coop::MaybePlayer player);
void PresenceResetForSession();
// coop-localfix: the presence latch (whether player 2 counts as there, and for how many calls she has been absent), carried with a
// join's state set from the host (CoopTownSyncTake / Apply).
void PresenceGet(int *was, int *absent);
void PresenceSet(int was, int absent);
// coop-p2absent: test hook (DC_COOP_PRESENCE_TRACE=1): once a second of calls, where (town or dungeon),
// whether the link is up, whether player 2 counts and whether the partner was drawn on the tick before.
void PresenceTrace(const char *where, bool drawn);

} // namespace coop

#include <filesystem>

// Pad 2's pick beside the save slot (coop-party.dat). memorycardaccess.cpp and the new game call them
// beside the inventory's sidecar.
bool CoopPartySave(const std::filesystem::path &save_directory);
void CoopPartyLoad(const std::filesystem::path &save_directory);
void CoopPartyDelete(const std::filesystem::path &save_directory);
// save6: the file itself (no host check), for the slot's self-test; Read gives each player's pick (index p: player p+1, -1
// none) and returns the file's layout (-1 no file, 0 not one, 2 an older release's, 3 up this layout and later ones).
bool CoopPartyFileWrite(const std::filesystem::path &save_directory);
int  CoopPartyFileRead(const std::filesystem::path &save_directory, int picks[6]);
int  CoopPartyMorePick(int p);              // player p+1's kept pick (p 2 up; -1 none): nobody plays them yet
void CoopPartyMorePickSet(int p, int pick); // (the self-test's)
void CoopPartyNewGame();
// coop-lobby: the lobby's locked members (picks[p]: player p+1's member number, -1 none) made the game's; a new game's held until its party is made.
void CoopPartyLobbyPicks(const int (&picks)[6], bool new_game);
