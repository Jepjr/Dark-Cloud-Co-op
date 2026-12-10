#pragma once

#include "coop/game_ns.hpp"

// What the co-op units (coop_*.cpp) share: the partner's state, its constants, and the core's helpers.
// coop.hpp is the public header; nothing outside port/src/coop includes this.

#include <libvu0.h>

#include <algorithm>
#include <cstdint>
#include <optional>

#include "character.hpp"
#include "collision.hpp"
#include "dataalloc.hpp"
#include "platform/input.hpp"
#include "textureanime.hpp"
#include "btactstatus.hpp" // root1 step 7b: BodyAct

#include "coop/coop_actor.hpp" // coop-six: kMaxPlayers
#include "coop/player_no.hpp" // coop-whoami (A2): BodyPlayerNo

namespace coop {

// The texture block the partner's pictures live in. GameInit re-initialises the manager on every floor, which
// empties it; an empty block is the sign to load. Not 0x40, which co-op once took for unused: Divine Beast Cave
// loads its waterfall (d01b20) there, and the partner's load emptied it, so the waterfall drew P2's face (Jep,
// 2026-10-21). 0x34, and 0x35 for the weapon, are clear of the blocks the floors were seen to enter (coop-texdup).
// DC_COOP_MUTATE=oldblock: 0x40 and 0x41 again (twin of v-partner-block).
int PartnerTextureBlock();

// The partner's model, motions and pictures: CharaModelBuffer's 0x33450 quadwords, with headroom.
constexpr int kModelQuads = 0x40000;

// The largest character pack on the disc is c04b.chr, 2196000 bytes.
constexpr int kPackBytes = 4 * 1024 * 1024;

// How far from the player the partner appears, and how far it may stray before it is brought
// back beside the player.
constexpr float kSpawnDistance = 14.0f;
constexpr float kLeashDistance = 220.0f;

// (The run's pace is retail's own, DunRunSpeed: coop_move.hpp, coop-onemove.)

// Each character's attack motions, as its key or battle action plays them (charakey.cpp,
// BattleActionPlay_*), -1 past the last: Toan, Xiao (wind-up, throw), Goro, Ruby (wind-up, shot),
// Ungaga, Osmond.
constexpr int kAttackMotions[6][2] = {{0x24, -1}, {11, 13}, {0x24, -1}, {11, 14}, {0x25, -1}, {11, -1}};

// Shots: BattleActionPlay_Jinn's speed and life, at most four in the air.
constexpr float kShotSpeed = 5.0f;
constexpr int   kShotLife = 0x78;
constexpr int   kShots = 4;

// The dead motion DunMoveChara plays at no life.
constexpr int kDownMotion = 0x17;

// Ticks the partner cannot be hit after a hit, lies down at no life, and swings at most.
// coop-revive2 (Jep 11-18): kDownTicks is the free get-up's wait, 3 s, and only while the session's debug mode is on
// (ReviveFreeGetUp); in the base game a player lying down gets up only by a Revive Powder.
constexpr int kInvincibleTicks = 60;
constexpr int kDownTicks = 180;
constexpr int kAttackTicks = 90;

// coop-party: kStandInLife (Toan's 70 for everyone) is gone; a stand-in has its own character's most life.

// coop-party: the texture block the partner's weapon lives in, beside its body's.
int PartnerWeaponBlock();

// coop-party: the texture block pad 2's character wheel keeps its faces in (coop_wheel.cpp). Its own:
// it shared 0x42 with P2's effect (coop_combat.cpp), so opening the wheel freed the effect's textures
// under it (WheelBlock).
constexpr int kWheelTextureBlock = 0x44;

// coop-revive2: how near an alive player stands to one lying down to see its red mark and ask with Cross (the free
// stand-still revive, kReviveTicks, is gone: Jep 11-18, the base game needs a Revive Powder).
constexpr float kReviveDistance = 30.0f;


// Body height the monsters' hits are tested against (CharaHeight's table).
constexpr float kHeight[6] = {16.0f, 14.0f, 16.0f, 16.0f, 18.0f, 15.0f};

struct Shot {
    sceVu0FVECTOR pos = {0.0f, 0.0f, 0.0f, 1.0f};
    sceVu0FVECTOR vector = {0.0f, 0.0f, 0.0f, 0.0f};
    int           damage = 0;
    int           life = 0;
};

struct Partner {
    CCharacter    *chara = nullptr;
    CTexAnimeData *tex_anime = nullptr;
    CDataAlloc2<1> arena;
    u_int         *pack = nullptr;
    u_char        *model = nullptr;
    int            loaded_chara = -1;
    int            motion = -1;
    sceVu0FVECTOR  ground = {0.0f, 0.0f, 0.0f, 0.0f}; // v03-cavefall: where it last landed (w 1 once known), where a fall off the floor puts it back
    // coop-p1follows: the body's motion clock and facing as the state set was taken (the body is each copy's own, not in the
    // set), so the taking copy's body, loaded again, goes on from them (PartnerMotionTake, PartnerSnapshotApplied).
    struct BodyKept {
        bool         set = false;
        float        yaw = 0.0f;
        int          no = -1, flags = 0;
        float        speed = -1.0f;
        float        time = 0.0f, blend = 1.0f, blend_step = 0.0f;
        unsigned int frame = 0, next_frame = 0;
        int          asked = -1, playing = -1, blending = 0;
    } body_kept;
    bool           visible = false;
    sceVu0FVECTOR  pos = {0.0f, 0.0f, 0.0f, 1.0f};
    sceVu0FVECTOR  velocity = {0.0f, 0.0f, 0.0f, 0.0f};
    sceVu0FVECTOR  heading = {0.0f, 0.0f, 1.0f, 1.0f};

    // The swing under way: its motion, ticks played, and whether its hit has been recorded. Each
    // swing records one hit, which the monster it lands on consumes (CMonstorUnit::CheckDmg).
    bool attacking = false;
    int  attack_motion = 0;
    int  attack_stage = 0;
    int  attack_ticks = 0;
    bool attack_hit = false;
    int  since_attack = 3600;
    int  swings = 0;

    int  down = 0;
    int  stand_in_life[6] = {-1, -1, -1, -1, -1, -1}; // coop-party: each stand-in's life, -1 full
    Shot shots[kShots];

    // coop-party: each member's ticks left lying down (down is the loaded one's). (R3 S1: the pick, the swap buttons, the revive
    // stand and the player's last place are PlayerOwn's.)
    int   down_left[6] = {};

    // coop-party: the partner's equipped weapon, held in its "weapon" frame.
    CCharacter *weapon = nullptr;
    bool        weapon_loaded = false;
    // coop-p2eyehand: her first-person view's raised hand (retail's CharaHand, its member's hand_up.cfg: Xiao and Ruby), loaded with
    // her body below weapon_mark; the motion it last took, and whether her weapon hangs from it (retail's EquipReAttach(.., 1)).
    CCharacter *hand = nullptr;
    bool        hand_loaded = false;
    int         hand_motion = -1;
    bool        held_out = false;
    // coop-p2eyehand: the hand's (and the held slingshot's) motion clocks and the two fields above as the state set was taken: the
    // hand is each copy's own object, loaded again with the body at a set's apply, so the taker's goes on from the sender's
    // (PartnerMotionTake, PartnerSnapshotApplied), as body_kept does for the body.
    struct HandKept {
        bool     set = false;
        int      motion = -1;
        bool     held_out = false;
        BodyKept hand, weapon;
    } hand_kept;

    // coop-party: the arena's use just after the body (the weapon goes above it, and a reload rewinds
    // to it), the floor NewFloorCheck last saw and the floor of the last Load.
    int weapon_mark = 0;
    int floor = -100;
    int load_floor = -100;

    // coop-party: the chest motions (its character's _ex00 pack, added as an extra motion set) in an
    // arena of their own, which member they are for (-1 none), and the ticks left of an opening, during
    // which the partner stands still playing it.
    u_int         *ex_pack = nullptr;
    u_char        *ex_model = nullptr;
    CDataAlloc2<1> ex_arena;
    int            ex_chara = -1;
    int            busy = 0;
    // coop-atlaopen: her chest opening as retail's (BtGetTreasurebox*_Loop): ticks into it (-1 none), its box and item,
    // whether it holds on the item (its "acquired" message up) until her Cross or Circle, and her buttons last tick.
    int            open_tick = -1;
    int            open_box = -1;
    int            open_item = -1;
    int            open_volume = 0;
    bool           open_big = false;
    bool           open_hold = false;
    int            open_buttons = 0;
    int            open_message = -1;
    // coop-p2hurt: her gate key's presentation as retail's (BtGetGateKey_Loop): the key, its stage (0 none, 1 the pickup
    // motion 0x22, 2 holding it up, 0x23, with its message until her Cross or Circle) and that message.
    int            key_item = -1;
    int            key_stage = 0;
    int            key_message = -1;
};

// R3 S1 (r3-design.md 0R B1, Jep 11-27): what co-op keeps for EVERY player, the one in the game's globals included, by slot (player -
// 1), beside the bodies (Partner: what the game's globals hold for that one, so a body is only the others'). CurOwn() is the scoped
// player's, as CurBody() is. (These fields were the partner record's; outside a scope they were slot 1's; R3 S12: outside any scope
// a read is said and gets a zeroed record, UnscopedOwn.)
struct PlayerOwn {
    // coop-party: the member the player's pad last picked (-1 for none yet), whether its swap buttons were held last tick, how long
    // the player has stood still beside a downed one, and where the player stood last tick; its Cross last tick.
    int   choice = -1;
    bool  swap_held = false;
    bool  cross_held = false;
    int   revive = 0;
    float player_last[3] = {};

    // The camera distance DunMoveChara left, put back after motionDrive has stepped the camera.
    bool  camera_widened = false;
    float camera_distance = 0.0f;

    // How far (0 to 1) the camera's look point has moved from the player toward the point between the
    // two, and whether the player could last walk straight to the partner.
    float camera_shift = 0.0f;
    bool  midpoint_clear = false;
    int   midpoint_wait = 0;

    // coop: gaps2 (FollowAfterEvent): whether an event is under way that hides the partner, and where
    // the player stood when it began.
    bool  event_held = false;
    float event_from[3] = {};
    // coop-startcell: where the player stood the tick before while the event runs (a cut in the scene she stands through).
    float event_last[3] = {};

    // coop-cutscenejoin: where player 2 came onto the floor (her arrival's end, by the floor's entrance), for a join by
    // player 1's state (selectMapNo * 256 + floor, -100 none): the partner's first Load on that floor stands her there,
    // not beside him. Set on his copy as the join begins, so his state set carries it to hers.
    int   arrive_floor = -100;
    float arrive_pos[3] = {};
    float arrive_yaw = 0.0f;

    // R3 S3 (r3-design.md 0R B1, R class): the co-op down of the player in the game's globals (PlayerGoesDown: lying down while
    // another player stands): ticks left before a debug-mode get-up, 0 not down. A body's own down is its record's (Partner::down).
    // (It was Combat::player_down, read outside any scope: player 2's record held player 1's down.)
    int   down_ticks = 0;
};
extern PlayerOwn g_own[kMaxPlayers];

// coop-six wave 1 (six-players.md D3) and R3 (r3-design.md 0R): a record per player, by player number - 1 (PlayerSlot): PlayerOwn
// g_own[] what co-op keeps for every player, Partner g_bodies[] the bodies the step moves, for every player but the one in the game's
// globals (the resident, coop_player.hpp ResidentPlayer: his body IS the globals). The code that steps, draws and loads a body works
// on CurBody()/CurOwn(), the player a BodyScope names. Outside any scope there is none: such a read says its place once and, until
// R3 S12, gets a zeroed record, no player's (UnscopedBody; slot 1's until S12). The state set takes both tables.
extern Partner  g_bodies[kMaxPlayers];
// coop-ownobjsweep: a record's body slot (a reference into g_bodies), for BodyLoaded.
inline int RecordSlot(const Partner &body) {
    return static_cast<int>(&body - g_bodies);
}
extern Partner *g_body;
// coop-six5: player p's body slot, players 2-6: p - 1 (player 2's slot 1, the partner slot; player 1 plays the resident's globals).
inline int BodySlotOf(int player) {
    return player - 1;
}
inline int BodySlotOf(coop::PlayerNum player) {
    return player.slot();
}
// R3 S0 (r3-design.md 2.1, Jep 11-27): outside any BodyScope g_body is null, and a read there goes through UnscopedBody: it says the
// reading place once ("scope: LINT: ...", debug\build\scopelint.py --runs names its function) and gives a zeroed record
// (R3 S12; it was slot 1, the partner's). R3's steps opened a scope at each place it listed; S11 made the line an assertion's under the tests.
// R3 S1 (0R B1): and a body read with the RESIDENT's slot in scope (the player in the game's globals has no body: his are the
// globals) says its place once too ("scope: LINT: body read for the resident"): the scope's slot against the resident's as the
// roles last were (g_resident_slot_hint, coop_player.cpp: a lint's hint, not a rule), at each read. (R3 S11 lane D, Jep 11-29: it was
// the scope's flag from its open, so a scope open as the roles changed inside it - CoopStep's pair scope at her scene's hand-over,
// CoopWorldsSimTick - named the new partner's every read "resident's body": ~220 places a copy, test_entrance's her walk-in rows.)
Partner &UnscopedBody();
int      UnscopedSlot(); // R3 S12: CurSlot() outside any scope (said once; slot 1, a table's index: coop_core.cpp)
void SayUnscopedTalker(const char *what, const void *from); // R3 S7b item 4: a talker read outside a TalkerFor (coop_town.cpp)
Partner &OddBody(); // (either case: said once per place; the body in scope, or the zeroed record outside any)
extern int g_resident_slot_hint;
inline Partner &CurBody() {
    if (g_body == nullptr || g_body - g_bodies == g_resident_slot_hint) [[unlikely]] {
        return OddBody();
    }
    return *g_body;
}
// The slot (0 up) CurBody() is now: what the per-body tables of other modules (her camera, voice, wheel ...) follow. (Not a body
// read: the resident's scope names his slot without a word.)
inline int CurSlot() {
    return g_body != nullptr ? (int) (g_body - g_bodies) : UnscopedSlot();
}
// root1 step 7b (v0.4 root 1: players 2-6 on the game's own routines): the body in scope's own retail action state (its
// BtActStatus wherever it lies: ActorAct), where its recoil after a hit (recoil_frames) and its invincible count (invincible_frames)
// are, as the game's player's: retail's hit lines (DunBodyStep's hits area) set and count them. Partner::invincible, co-op's one
// count for both, is gone. BodyHoldUnhurt: invincible frames at least n (a hold, a revive: the game's player's are set so too).
inline dc::game::BT_ACT_STATUS &BodyAct() {
    return coop::ActorAct(CurSlot());
}
inline bool BodyUnhittable() {
    return BodyAct().recoil_frames != 0 || BodyAct().invincible_frames > 0;
}
inline void BodyHoldUnhurt(int frames) {
    BodyAct().invincible_frames = std::max<int>(BodyAct().invincible_frames, frames);
}
// R3 S1: the scoped player's own record (PlayerOwn).
PlayerOwn &UnscopedOwn(); // R3 S12: CurOwn() outside any scope: said once, a zeroed record (coop_core.cpp)
inline PlayerOwn &CurOwn() {
    return g_body != nullptr ? g_own[CurSlot()] : UnscopedOwn();
}
// coop-six: the player number of the body in scope: the partner body's 2 (as its code has always named her), players 3-6 their own.
// coop-six: a test seat's member: the one it keeps, -1 till the lockstep's tick gives it one (SeatMembersTick; coop_core.cpp).
int SeatMember(int player);
// coop-six6: whether body slot stands on this floor for the others' walls and keep-apart (the partner's as her step began)
bool BodyStands(int slot);
// coop-ownobjsweep (the class of coop-ringanswer's desync, 12-09): whether body slot has a body on this floor, by shared state alone: its
// player is not the one whose slot holds no body by the roles (NoBodySlotPlayer: the game's player, its body the globals), and its record
// has a member loaded (loaded_chara, summed and carried). Never the record's CCharacter (chara): that is this copy's own heap object,
// kept per copy across a state set's apply and after a town's unload, so a copy that once loaded one still holds it where another never
// did. Every simulation read of "has a body" is this; BodyObject gives the object to use, null exactly when this is false (a copy with
// the record loaded but no object says so: the loads keep the two together). DC_COOP_MUTATE=own_object_reads (twin): the object, as before.
bool BodyLoaded(int slot);
CCharacter *BodyObject(int slot);
bool CurBodyLoaded(); // (the body in scope's)
CCharacter *CurBodyObject();
// coop-ownobjsweep (land red 12-09, test_her_stand_in_with_no_weapon...): the body a hand-over makes the game's player (a stay, a leave
// apart: a copy gone apart names its own player the game's at once, GamePlayer, before the stay runs), read by its record as BodyLoaded
// is, less the roles' no-body slot: that slot is the one this hand-over turns from a body into the globals, its record still the body's
// till it does. Only a hand-over's own read of the body it hands over. DC_COOP_MUTATE=handover_body_gated (twin): BodyObject, the slot
// gated (her stay "could not place its player", her copy left on Toan).
CCharacter *HandOverBodyObject(int slot);
// coop-p12sweep5: the one ring effect's step, once a floor tick (CoopStep; coop_combat.cpp).
// coop-sixlintdown (Jep 11-24, same rules for everyone): whether body slot (1-5: players 2-6) plays on this copy: the one test every
// per-body loop reads (coop_core.cpp).
bool BodySlotPlays(int slot);
bool PlayerBodyPlays(int player);
bool PlayerBodyPlays(MaybePlayer player); // coop-stayer36c: player 1, the pair partner or a seat in the copies
int  PairStepPlayer();            // (coop-onepath S2: StepBesideSlot() + 1, till other files' callers move; then gone)
int  PairBodySlot();              // (coop-onepath S2: OwnOrBesideSlot(), till other files' callers move; then gone)
int  OwnOrBesideSlot();           // coop-onepath S2: this copy's own body's slot (a joiner's), else the one beside the game's player
// R3 S1 (r3-design.md 0R, S-6): player p's slot, players 1-6 (player 1's slot 0: his own record, g_own[0]). (R3 S11, Jep 11-29: the
// one mapping now; ScopeSlotOf, "player 1 -> slot 1", and the partner slot's name are gone.)
constexpr int PlayerSlot(int player) {
    return player - 1;
}
constexpr int PlayerSlot(PlayerNum player) {
    return player.slot();
}
void SeatMembersTick(); // coop-six5: a seat's test member, in the lockstep's tick alone (coop_core.cpp)
void PlayerForget(PlayerNum player); // coop-rejoin: a player gone from the game (coop_core.cpp)
void BesideRunsEnd(int slot_alone = -1); // coop-forestback: what ran beside the game ends as a player becomes the game's (coop_core.cpp); or its own alone
void DrawEachBody(void (*draw)(bool pair, void *with), void *with); // R3 S11: each body a floor's draw draws, in its scope (coop_core.cpp)
// R3 S11 (Jep 11-29): the scope names the game's player (ResidentPlayer(): its body is the globals, its slot no body to read). Not a
// body read itself. DC_COOP_MUTATE=resident_body_read (twin): never, the resident's slot read as a body, as before.
bool ScopeIsResident();
// R3 S11 (Jep 11-29): a reader's name on the runtime lint's lines while it runs (" in <site>"), so a row can ask about one reader's body
// reads among the others' (the lint names a place by its address alone). Its name only: nothing read or stepped changes.
class LintSite {
public:
    explicit LintSite(const char *site);
    ~LintSite();
    LintSite(const LintSite &) = delete;
    LintSite &operator=(const LintSite &) = delete;

private:
    const char *was_;
};

// The stepping body's player (the partner slot's, 1, is player 2: by number for every body). coop-whoami (A2, Jep 12-01): a PlayerNum
// (player_no.hpp), was the int BodyPlayer().
inline PlayerNum BodyPlayerNo() {
    return PlayerFromWire(CurSlot() + 1).get(); // (a body slot 0-5: always a player)
}

// coop-six5 F0b (wave 5's base, six-wave5.md): the body this copy PRESENTS (its camera, HUD, menus, talks follow it): player 1's copy
// the resident (slot 0, the globals), players 2-6 their own slot (player - 1, player 2's the partner slot). Every copy
// steps every body alike; only what it shows and hears follows OwnSlot(). PresentsOwnBody(): this copy's own body is not the resident
// (what the presentation code asked as "NetplayLocalPlayer() == 2" before players 3-6 had copies of their own).
int  OwnSlot();
bool PresentsOwnBody();
// R3 S5 (r3-design.md 8, Jep 11-27): the slot whose view this copy draws and hears (its camera, HUD, lock marks, listener), players
// 1-6: its own player's while its own body is not the resident (OwnSlot), else the pair partner's (PairBodySlot: the body the step
// steps beside the resident; apart, the copy's own player's). It replaces the "OwnSlot() > 0 ? OwnSlot() : CurSlot()" spellings, whose
// fallback was slot 1 whoever the pair partner was (coop_camera.cpp).
int ViewSlot();
// R3 S1 (r3-design.md 0R B2, Jep 11-27): this copy is a joiner's (players 2-6: a pane or a joiner copy), together or apart: a
// session fact, never a body fact. The save rule reads it (a joiner never saves). PresentsOwnBody() is the body/view fact, which R3
// gives its own meaning ("this copy's player is not in the game's globals"); today both say OwnSlot() != 0.
bool ThisCopyJoins();

struct Combat;
// Points CurBody() and CurCombat() at slot (0 up) for its lifetime, then back; nested scopes restore in turn. Never across a frame.
class BodyScope {
public:
    explicit BodyScope(int slot);
    ~BodyScope();
    BodyScope(const BodyScope &) = delete;
    BodyScope &operator=(const BodyScope &) = delete;

private:
    Partner *body_;
    Combat  *combat_;
};

// coop-scopecrash2 (v0.4 soak 12-10, seed 20261210401: the scope LINT's "resident's body read in its own scope" in ApplyPoke on player 3's
// copy as player 1 left): player p's body scope, opened only where p's slot holds a body on this copy: never for the player whose slot
// holds none (ResidentSlotPlayer: the game's player, its member the globals'), nor for a number that names no player. A command's sender
// or a menu's owner taken as "any player but 1, a body" read the game's own player's slot once player 1 left: since coop-walkinred a copy
// whose player 1 closes plays on as its own player, the game's player. Players 1-6 alike. The way to open a player's body scope by its
// number: sixlint's body_by_number (BodyScope on BodySlotOf / PlayerSlot / .slot() / p - 1) only goes down. True while open.
class PlayerBodyScope {
public:
    explicit PlayerBodyScope(int player);
    explicit operator bool() const {
        return open_.has_value();
    }

private:
    std::optional<BodyScope> open_;
};

bool Enabled();

float Stick(std::uint8_t axis);

// coop-party: test hook (DC_COOP_MUTATE=feature): that feature is broken on purpose, so each party
// test's mutation twin can show the test fails without it. Off unless the variable is set.
bool Mutated(const char *feature);

// The collision polygons around pos, gathered the way DunMoveChara gathers the player's.
int GatherPolys(const float *pos, CCPoly **out);

// coop: gaps2: GatherPolys leaves the Atlas out while this is set (the Atla test's measure), and the
// monster-script test's once-a-second line (coop_target.cpp).
extern bool g_skip_atla;
void        TargetOpcodeCheck();

// coop-warmreset (test-time plan WS7 step 1): a warm pair's job start (coop_core.cpp CoopResetForJob): each module's own scratch a
// job left behind, outside the state set, as a fresh copy has it; and the part of the job's leftovers line each reports.
void PartyResetForJob();     // the presence clock of the DC_COOP_BLIP drop-out (coop_party.cpp)
int  PartyJobPresenceCalls();
void AudioResetForJob();     // the partner voice's edge memory (coop_audio.cpp)
void MessageResetForJob();   // the system message's owner tag and her thirst slot (coop_message.cpp)
void CamtestResetForJob();   // the camera tests' accumulator (coop_camtest.cpp)
int  WheelJobOpens();        // both wheels' opens (coop_wheel.cpp)
long long WheelJobStepped(); // the link tick a wheel last stepped on (-10: none since the reset)
int  TargetsOnPartner();     // monsters going after the partner (coop_target.cpp)
void RingJobLeftovers(int *loaded, int *shots, int *flashes); // the partner's shot ring (coop_combat.cpp)
int  VoiceJobChara();        // the partner voice's character (coop_audio.cpp)
int  MessageJobDry();        // her thirst slot's message (coop_message.cpp)

} // namespace coop
