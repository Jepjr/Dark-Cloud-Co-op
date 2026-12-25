// Each player's own pause on a dungeon floor; see coop_pause.hpp.

#include "coop/coop_actor.hpp" // root1 step 7a: ActorPoisonClock
#include "coop/game_ns.hpp"
#include "coop/coop_pause.hpp"
#include "coop/coop_combat.hpp" // coop-downmenu: DownTestTick
#include "coop/coop_deathmenu.hpp" // coop-downrevive: the death menu's step, its pause

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#include "btactstatus.hpp"
#include "text/caption_text.hpp"
#include "character.hpp"
#include "collisiondata.hpp"
#include "dataread.hpp"
#include "dun/gameloop.hpp"
#include "dungeonmap.hpp"
#include "gamepad.hpp"
#include "menu_draw.hpp"
#include "monstorunit.hpp" // coop-fixtures: TestWake
#include "mglib.hpp"
#include "rect.hpp"
#include "snd.hpp"
#include "texture.hpp"
#include "userstatus.hpp"

#include "coop/coop.hpp"
#include "coop/coop_opener.hpp" // coop-opt7: a presentation counts as paused
#include "coop/coop_interact.hpp" // coop-pt1111d: UsePromptOpen
#include "coop/coop_audio.hpp" // coop-menuse
#include "coop/coop_core.hpp"
#include "coop/coop_fullmenu.hpp"
#include "coop/coop_menu.hpp"
#include "coop/coop_party.hpp"
#include "coop/coop_wheel.hpp" // coop-pausewheel
#include "coop/coop_worlds.hpp" // coop-gatepopup: CoopWorldsQuestionHolds
#include "coop/netplay.hpp"
#include "coop/coop_members.hpp" // v0.3 playtest 2 item 7: ShownMember
#include "coop/coop_player.hpp"
#include "coop/coop_state.hpp"

namespace dc::game {
extern s32 gameTask;
extern int poison_counter; // BtStatusErrStep's
extern int mode;
} // namespace dc::game

namespace coop {

namespace {

constexpr int kDungeonMode = 3; // GAME_MODE_DUNGEON (main.hpp)

struct Pause {
    bool paused[kMaxPlayers] = {};     // coop-six wave 2d: every player's own pause (by player number - 1)
    bool prev_start[kMaxPlayers] = {};
    bool held = false; // this module holds the world (driveStepHold and the rest)
} g_pause;
COOP_SHARED(g_pause);

// The Atlas' bobs as they stood before the frame's DrawAtraBoll, and how often it drew the first (the test's).
float g_atla_phase[8] = {};
COOP_LOCAL(g_atla_phase, "the Atla bobs saved over this copy's draw");
bool  g_atla_saved = false;
COOP_LOCAL(g_atla_saved, "the Atla bobs saved over this copy's draw");
int   g_atla_drawn = 0;
COOP_LOCAL(g_atla_drawn, "this copy's Atla draws (a test's line)");

const char *const kNames[] = {"Toan", "Xiao", "Goro", "Ruby", "Ungaga", "Osmond"};

// coop-pausedraw: each monster's tint as its last running draw had it (PauseMonsterTintDraw), and whether this draw tints it (a test's line).
float g_glow[16][3] = {};
COOP_LOCAL(g_glow, "this copy's draw: each monster's last drawn tint");
bool  g_glow_lit[16] = {};
COOP_LOCAL(g_glow_lit, "this copy's draw: each monster's last drawn tint");
bool  g_glow_drawn[16] = {};
COOP_LOCAL(g_glow_drawn, "this copy's draw: whether each monster's last draw was tinted (a test's line)");

// On a floor under control (the game's menu beside the world counts: its task is play).
// coop-menuaudit (the menu audit: Start in every task): player 1's first-person view (R2, GAME_TASK_EYE_CAMERA) is his control
// of the floor too, and the world runs on in it for player 2 (CoopStep), but only play counted here. So there his Start reached
// retail's own pause (movechara's eye case: GAME_TASK_PAUSE, driveStepHold and the monsters' and effects' holds), which stops
// the world for every player: her character and the monsters stood still till his Start again. And her own pause ended as his
// view went first-person ("pauses end"). Now the view counts: his Start is his own pause there as in play, hers goes on.
// DC_COOP_MUTATE=eye_pause_retail (twin): play only, as before.
bool OnFloor() {
    const bool control = CoopPlainPlay() || (CoopEyePlay() && !Mutated("eye_pause_retail"));

    return PauseOn() && mode == kDungeonMode && control && BtEventMode == 0 && UserStatus != nullptr;
}

bool Down(coop::PlayerNum player) {
    // (R3 S6: players 2-6 by one rule, each its own body; player 2's read the body in scope, slot 1 outside any)
    if (player.joiner()) {
        return g_bodies[PlayerSlot(player)].down > 0;
    }
    return UserStatus != nullptr && UserStatus->hp[UserStatus->cur_chara] <= 0;
}

// coop-sixlintdown: whether a player is in this floor's zone, players 1-6 by one rule: player 1 always (the game's player), players 2-6
// while their body plays here and is on this floor.
// R3 S6b (r3-design.md 8.2, Jep 11-27): the pause's one rule for every player. It read player 2 as the body in scope (CurBody: slot 1
// outside any) and players 3-6 as seats (NetplaySeatPlays: never the pair partner), so with player 3 the pair partner its Start was
// never read and the world's hold waited on nobody for it. DC_COOP_MUTATE=pause_seats_only (twin): players 3-6 as seats alone, as before.
bool InZone(coop::PlayerNum player) {
    if (coop::PastFirstSeat(player) && Mutated("pause_seats_only")) {
        return NetplaySeatPlays(player) && g_bodies[BodySlotOf(player)].visible;
    }
    return player.host() || (BodySlotPlays(BodySlotOf(player)) && g_bodies[BodySlotOf(player)].visible);
}

bool AnyPaused() {
    return std::any_of(std::begin(g_pause.paused), std::end(g_pause.paused), [](bool p) { return p; });
}

bool InMenu(coop::PlayerNum player) {
    return FullMenuOpenFor(player);
}

// coop-pausedraw (Jep's v0.3 playtest 12-05: "If P2 is paused and P1 dies, the game pauses instantly, but the down state pause shouldn't take
// effect until the animation where P1 goes down finishes"): a downed player counted as paused from the first tick of its death state
// (DeathMenuUp: its falling step too), so with the others paused the world held at once and stood the fall on its first frames (the hold
// stands every model). It counts once its own model has played its fall out: the down motion (0x17, retail's knock-out, played once and
// held on its last frame) at its end (CCharacter::Step's motion_state 3), the game's player's (CharaMain) and every body's alike, as the
// tick stepped them (the same on every copy). DC_COOP_MUTATE=down_pauses_at_fall (twin): from its first tick, as before.
bool DownFallEnded(coop::PlayerNum player) {
    if (Mutated("down_pauses_at_fall")) {
        return true;
    }
    const CCharacter *model = player == coop::Resident() ? &CharaMain : BodyPlays(player) ? g_bodies[PlayerSlot(player)].chara : nullptr;

    return model != nullptr && model->motion_no == kDownMotion && model->motion_state == 3;
}

// coop-pt1111d (Jep's 11-11 playtest, item 13: "P1 in his Atla opening + P2 opens a big chest at the same time: world did NOT pause ...
// and P2 was NOT invulnerable as chest opener"; Jep's log: her large chest's lock question, "partner's prompt ... the game plays on",
// came up while his Atla presented, the world ran and she was hit twice in it): a trapped or clown chest's questions (and a gate's)
// run as the user's own prompt beside the running game (coop-p2prompt, coop-hischest), where retail runs them as the world's script
// task: in the game alone nothing moves while the opener answers. So a player in a prompt of their own is in their opening: in a
// pause state (every player paused holds the world, coop-opt7's rule) and out of harm (the opener's rule), every player alike.
// DC_COOP_MUTATE=prompt_runs (twin): a prompt counts as neither, as before.
// What window of a player's own holds them: 1 their prompt (above), 2 their key picker, 0 neither.
// coop-trampause (Jep's v0.3 playtest, 12-05: "When P2 opened up the item selector for the tram while alone, the floor they were in didn't
// pause"; P2's log: "player 1's key picker opens at event ura_2 ..., the game plays on (task 0)" and no hold till the oil's message after
// it): a key picker (Square at a lock, a gate, the tram: the item to use there) is retail's use-item window, which in the game alone holds
// the world as its event task does; ours runs beside the game, so it is a menu of the player's own, a pause state as their menu is (no
// shelter: as in their menu, the world can still hit them). Every player alike. DC_COOP_MUTATE=keypick_runs (twin): a picker never counts.
int OwnWindow(coop::PlayerNum player) {
    return UsePromptOpen(player) && !Mutated("prompt_runs") ? 1 : KeyPickOpenFor(player) && !Mutated("keypick_runs") ? 2 : 0;
}

bool InOwnPrompt(coop::PlayerNum player) {
    return OwnWindow(player) == 1;
}

void Hold(bool hold) {
    // coop-opt7: while a player presents, the hold is retail's presentation's (monsters and effects): driveStepHold would stand
    // the opener's pose on its first frame each tick.
    const int step_hold = hold && !AnyPresenting() ? 1 : 0;

    if (hold == g_pause.held) {
        if (hold && driveStepHold != step_hold) {
            driveStepHold = step_hold;
        }
        return;
    }
    g_pause.held = hold;
    driveStepHold = step_hold;
    CMonUnitHold = hold ? 1 : 0;
    CEffectHold = hold ? 1 : 0;
    PlayTimeCountFlag(hold ? 0 : 1);
    // (R3 S6b: every player's state, player 1 always, players 2-6 while on this floor. coop-seat3r2: player 2 by the same rule; it was always
    // listed, "not here" when absent, and a --seat run read its own player in its place.)
    std::string line;

    for (const coop::PlayerNum p : coop::Players()) {
        if (p.joiner() && !InZone(p)) {
            continue;
        }
        const char *own = p.host() ? "his" : "her"; // (the log's old words)

        char tag[8];

        std::snprintf(tag, sizeof tag, "P%d ", p.n());
        line += std::string(line.empty() ? "" : ", ") + tag +
                (!InZone(p) ? "not here" : g_pause.paused[p.slot()] ? "paused" : DeathMenuUp(p) ? "in a death menu" : PlayerPresenting(p) ? std::string("in ") + own + " chest" :
                 OwnWindow(p) == 1 ? std::string("in ") + own + " prompt" : OwnWindow(p) == 2 ? std::string("in ") + own + " picker" : InMenu(p) ? std::string("in ") + own + " menu" :
                 ElementRingOpen(p) ? std::string("in ") + own + " element ring" : CoopWorldsQuestionHolds(p.slot()) ? "in a question" : "playing");
    }
    std::fprintf(stderr, "coop-pause: the world %s (%s) at link tick %lld\n", hold ? "holds" : "runs", line.c_str(), (long long) NetplayLinkTick());
}

// coop-onesender-open (review 12-04: hit on a floor before its first button counts, up to 1.5 s on a bad link): one who comes to others stands at rest
// till it is heard playing, the world running on: it takes no blow till then, as in its own prompt. DC_COOP_MUTATE=arriver_hit (twin): hit as any other.
// coop-neverwait: and no poison: its bite's clock starts as it plays. DC_COOP_MUTATE=arriver_poisoned (twin): it bites on.
void ArriversOutOfHarm() {
    for (const coop::PlayerNum p : coop::Players()) {
        if (!NetplayArriverRests(p) || Mutated("arriver_hit")) {
            continue;
        }
        if (p.slot() == PlayerSlot(ResidentPlayer())) {
            BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);
        } else if (PlaysAsBody(p)) {
            BodyScope its(p.slot());
            BodyHoldUnhurt(2);
        } else {
            continue;
        }
        if (!Mutated("arriver_poisoned")) {
            coop::ActorPoisonClock(p.slot()) = 0; // (root1 step 7a: every player's own clock, one rule)
        }
    }
}

// Test hook (DC_COOP_TEST_REST_HIT=DAMAGE): a hit where each player at rest so stands, on each of those ticks, poisoned and the first bite due on their
// second; its life at their start and end.
void TestArriverHit() {
    static const int hit = TestEnvInt("DC_COOP_TEST_REST_HIT", 0);
    COOP_LOCAL_FN(test) static int       rested[kMaxPlayers] = {}, life[kMaxPlayers] = {};

    for (const coop::PlayerNum p : coop::Players()) {
        const bool resident = p.slot() == PlayerSlot(ResidentPlayer());
        const bool rests = NetplayArriverRests(p);

        if (hit <= 0 || (!rests && rested[p.slot()] == 0) || (!resident && !PlaysAsBody(p)) || UserStatus == nullptr || NowColData == nullptr) {
            continue;
        }
        BodyScope its(p.slot());
        const int now = resident ? (int) UserStatus->hp[UserStatus->cur_chara] : Life();

        if (!rests) {
            std::fprintf(stderr, "coop-test: an arriver was at rest %d ticks, life %d to %d\n", rested[p.slot()], life[p.slot()], now);
            rested[p.slot()] = 0;
            continue;
        }
        if (rested[p.slot()]++ == 0) {
            life[p.slot()] = now;
            UserStatus->ailments[resident ? (int) UserStatus->cur_chara : CurBody().loaded_chara] |= AILMENT_POISON;
            coop::ActorPoisonClock(p.slot()) = 178;
        }
        float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};

        std::copy_n(resident ? CharaMain.pos : CurBody().pos, 3, at);
        NowColData->Set(at, hit, 2, 8.0f, 0.0f, 1, 2, 0, 0);
    }
}

// Test hook (DC_COOP_PAUSEHIT=P:T:DAMAGE): at T ticks of the menu presses' clock (netplay's test hook), a hit
// of DAMAGE where player P stands, as a scripted hit on the player's side (btsysscript's).
// coop-scopecrash (12-09 nightly: the scope LINT's "resident's body read in its own scope" at TestHit as player 1's game closed at the
// row's end): each player is read where it lives, the game's player in the globals and every other in its own body's scope (HitTarget),
// one rule for players 1-6. It took P as "player 1 the globals, any other the body in scope" (MenuTick's pair scope): once player 1's
// game closed, the copy plays on as its own player (coop-walkinred), the game's player, and that scope is its own slot, no body.
// DC_COOP_MUTATE=testhit_pair_scope (twin): read in the menus' pair scope, as before.
struct HitTarget {
    bool  here = false; // (in play on this copy: the game's player, or a body here)
    int   life = -1, down = 0;
    float pos[3] = {};
};

HitTarget HitTargetOf(coop::MaybePlayer player) {
    HitTarget t;

    if (Mutated("testhit_pair_scope")) {
        const bool globals = player == coop::kHost; // (player 1 the globals, any other the body in scope)

        t.here = globals ? UserStatus != nullptr : CurBody().loaded_chara >= 0;
        t.life = !t.here ? -1 : globals ? (int) UserStatus->hp[UserStatus->cur_chara] : Life();
        t.down = globals ? 0 : CurBody().down;
        std::copy_n(globals ? CharaMain.pos : CurBody().pos, 3, t.pos);
        return t;
    }
    if (player.has() && player == coop::Resident()) {
        t.here = UserStatus != nullptr;
        t.life = t.here ? (int) UserStatus->hp[UserStatus->cur_chara] : -1;
        std::copy_n(CharaMain.pos, 3, t.pos);
    } else if (PlaysAsBody(player)) {
        BodyScope its(player.get().slot());

        t.here = CurBody().loaded_chara >= 0;
        t.life = t.here ? Life() : -1;
        t.down = CurBody().down;
        std::copy_n(CurBody().pos, 3, t.pos);
    }
    return t;
}

// Every player's life full (the game's player's in the globals, each other's in its own body's scope); with unhurt_off, none invincible.
void KeepLivesFull(bool unhurt_off) {
    for (const coop::PlayerNum p : coop::Players()) {
        if (p == coop::Resident()) {
            if (UserStatus != nullptr) {
                const int chara = (int) UserStatus->cur_chara;

                UserStatus->hp[chara] = UserStatus->max_hp[chara];
                UserStatus->next_hp[chara] = UserStatus->hp[chara];
                if (unhurt_off) {
                    BtActStatus.invincible_frames = 0;
                }
            }
        } else if (PlaysAsBody(p)) {
            BodyScope its(p.slot());

            if (CurBody().loaded_chara >= 0 && CurBody().down <= 0) {
                SetLife(MaxLife());
                if (unhurt_off) {
                    BodyAct().invincible_frames = 0; // (root1 step 7b: her retail count)
                }
            }
        }
    }
}

void TestHit() {
    static const char *spec = TestEnv("DC_COOP_PAUSEHIT");
    static const bool  lives_full = TestEnvOn("DC_COOP_TEST_LIVES_FULL");
    int                player = 0, damage = 0;
    long               when = -1;

    // coop-menuflake: DC_COOP_TEST_LIVES_FULL=1 (t-triangle-menu -Case pauseatla): from the first tick of free play the players' lives are
    // kept full, so a test of a pause is not ended by monsters downing the players first (the host stands alone on the floor for as
    // long as the joiner's boot takes).
    if (lives_full && NetplayTestPressClock() >= 0) {
        KeepLivesFull(false);
    }

    if (spec == nullptr || NowColData == nullptr || std::sscanf(spec, "%d:%ld:%d", &player, &when, &damage) != 3) {
        return;
    }
    player = TestSeatOf(player); // (P at this run's seats: B seat runs, G5)
    // coop-menuflake: until the hit the players' lives are full and none is invincible, so what the test shows is the hit and
    // not how long the floor's monsters worked on them first (the host stands alone on the floor for as long as the joiner's
    // boot takes, thousands of ticks on a loaded PC: Toan was at 35, 18 or 0 life, or still invincible, when it came).
    if (NetplayTestPressClock() >= 0 && NetplayTestPressClock() < when) {
        KeepLivesFull(true);
    }
    const int joiner = TestJoinerPlayer(); // (coop-seat3r2: the joiner's body by its number, P2 or its seat's: "P2" at --seat 3 named nobody's)
    const HitTarget one = HitTargetOf(coop::kHost), them = HitTargetOf(coop::TestJoiner());
    HitTarget       target;

    for (const coop::PlayerNum p : coop::Players()) {
        if (p.slot() == PlayerSlot(player)) {
            target = HitTargetOf(p); // (P, by the spec's number)
        }
    }
    // Twenty ticks on, and again at 100, 200, 300 and 400 (coop-menuflake: the hit can land well after the tick it is set, so
    // the test takes the lowest): the lives it left.
    const long since_hit = NetplayTestPressClock() - when;

    if (since_hit == 20 || since_hit == 100 || since_hit == 200 || since_hit == 300 || since_hit == 400) {
        std::printf("coop-pause: after the test hit P1 life %d, P%d life %d down %d\n", one.life, joiner, them.life, them.down);
    }
    // coop-menuflake: a scripted hit is sometimes not taken (the target's hit test did not meet it that tick), so until the target's
    // life has dropped it is set again every 10 ticks for 120 ticks (the first one logs, as before).
    COOP_LOCAL_FN(test) static int first_life = -1;
    const long retry = NetplayTestPressClock() - when;

    if (retry > 0 && retry <= 120 && retry % 10 == 0 && first_life >= 0 && target.here && target.life >= first_life) {
        float again[4] = {target.pos[0], target.pos[1], target.pos[2], 1.0f};

        NowColData->Set(again, damage, 2, 8.0f, 0.0f, 1, 2, 0, 0);
    }
    if (NetplayTestPressClock() != when || !target.here) {
        return;
    }
    first_life = target.life;

    float pos[4] = {target.pos[0], target.pos[1], target.pos[2], 1.0f};
    int   slot = NowColData->Set(pos, damage, 2, 8.0f, 0.0f, 1, 2, 0, 0);

    std::printf("coop-pause: test hit of %d on P%d in slot %d (P1 life %d, P%d life %d, P%d down %d, P1 paused %d, P%d paused %d)\n", damage, player, slot,
                one.life, joiner, them.life, joiner, them.down, (int) g_pause.paused[0], joiner, (int) g_pause.paused[joiner - 1]);
}

// Test hook (coop-recoilhold, DC_COOP_TEST_IFRAMES=T:F): at link tick T player 1's recoil and invincible frames and every other
// player's body's invincible frames on this floor are set to F, as a hit leaves them (the same tick on every copy); from there every 10
// ticks for 400 each copy writes them, with the hold: "coop-pause: frames at link tick N: held H, P1 recoil R invincible I, body slot 1 J ...".
// (coop-wr-hold: and a knock-back's push on player 1, retail's move_power, F hundredths spent a hundredth a tick: ", P1 push P", hundredths.)
void TestFrames() {
    static const char *spec = TestEnv("DC_COOP_TEST_IFRAMES");
    long               when = -1;
    int                frames = 0;

    if (spec == nullptr || UserStatus == nullptr || std::sscanf(spec, "%ld:%d", &when, &frames) != 2) {
        return;
    }
    const long since = (long) NetplayLinkTick() - when;

    if (since == 0) {
        BtActStatus.recoil_frames = frames;
        BtActStatus.invincible_frames = frames;
        BtActStatus.move_power = 0.01f * (float) frames;
        BtActStatus.move_power_decay = 0.01f;
    }
    std::string line;

    for (const coop::PlayerNum p : coop::Joiners()) {
        BodyScope body(p.slot());

        // (coop-mainred4a: the game's player has no body: a joiner is it on its own copy once player 1's game closed)
        if (ScopeIsResident() || !BodySlotPlays(p.slot()) || !CurBody().visible || CurBody().loaded_chara < 0) {
            continue; // (on this floor: InZone's rule)
        }
        if (since == 0) {
            BodyAct().invincible_frames = frames;
        }
        char one[32];

        std::snprintf(one, sizeof one, ", body slot %d %d", p.slot(), (int) BodyAct().invincible_frames);
        line += one;
    }
    if (since >= 0 && since <= 400 && since % 10 == 0) {
        std::printf("coop-pause: frames at link tick %lld: held %d, P1 recoil %d invincible %d%s, P1 push %d\n", (long long) NetplayLinkTick(), (int) g_pause.held,
                    (int) BtActStatus.recoil_frames, (int) BtActStatus.invincible_frames, line.c_str(), (int) std::lround(100.0f * BtActStatus.move_power));
    }
}

// Test hook (DC_COOP_TEST_WAKE=P:D:T, t-triangle-menu -Case floorse, coop-fixtures 2026-11-01): at press clock T the floor's
// first sleeping monster is put D from player P and woken, on both copies (the same tick), so her Circle has a monster to
// lock on and its lock sound is heard (or not) on each copy. (Her field Square is quiet with nothing to use since
// coop-playfix, so floorse's refuse sound no longer exists; the lock sound is the floor's menu sound left to test.)
void TestWake() {
    static const char *spec = TestEnv("DC_COOP_TEST_WAKE");
    int                player = 0;
    long               when = 0;
    int                distance = 0;

    if (spec == nullptr || NowMonstorUnit == nullptr || std::sscanf(spec, "%d:%d:%ld", &player, &distance, &when) != 3 || (player = TestSeatOf(player)) < 0 ||
        NetplayTestPressClock() != when) {
        return;
    }
    const float *beside = player == 1 ? CharaMain.pos : CurBody().pos;
    // coop-p2controls3: D ahead of the player's heading, where the game's lock-on looks (SetNearLockOnTarget takes only a monster in
    // front), as both players' lock-on is the game's now; it was D east of them, which her own lock-on took in any direction.
    float        rotation[4] = {};

    if (player == 1) {
        CharaMain.frame->GetRotation(rotation);
    } else {
        CurBody().chara->frame->GetRotation(rotation);
    }

    for (int i = 0; i < 16; i++) {
        if (NowMonstorUnit->monster[i].state != 1 || NowMonstorUnit->monster[i].hp <= 0) {
            continue;
        }
        float at[4] = {beside[0] + (float) distance * std::sin(rotation[1]), beside[1], beside[2] + (float) distance * std::cos(rotation[1]), 1.0f};

        NowMonstorUnit->chara[i][0].SetPosition(at);
        NowMonstorUnit->monster[i].state = 2;
        // (coop-pausedraw: DC_COOP_TEST_WAKE_ANGRY=1, it wakes angry for 3000 ticks: the game's orange tint, as a back floor's monsters)
        if (static const bool angry = TestEnvOn("DC_COOP_TEST_WAKE_ANGRY"); angry) {
            NowMonstorUnit->monster[i].anger_timer = 3000;
        }
        std::printf("coop-pause: test: monster %d woken %d from P%d at (%.0f %.0f)\n", i, distance, player, at[0], at[2]);
        return;
    }
    std::printf("coop-pause: test: no sleeping monster to wake\n");
}
// Test hook (DC_COOP_TEST_MOTION_TRACE=1, coop-pausemotion): every 10 ticks of the press clock, each player body's motion and its time,
// then each awake monster's (and whether the unit is paused).
void TestMotionTrace() {
    static const bool on = TestEnvOn("DC_COOP_TEST_MOTION_TRACE");
    const long        now = NetplayTestPressClock();

    if (!on || NowMonstorUnit == nullptr || now < 0 || now % 10 != 0) {
        return;
    }
    // (coop-pausedraw: no body once this copy's player is the game's own, as after the other copy closed at a test's end: the scope lint)
    CCharacter *bodies[2] = {&CharaMain, ScopeIsResident() ? nullptr : CurBody().chara};

    for (int p = 0; p < 2; p++) {
        int             index = -1, set = 0;
        tagMOTION_TYPE *motion = bodies[p] != nullptr && bodies[p]->motion_no >= 0 ? bodies[p]->GetMotionParam(bodies[p]->motion_no, &index, nullptr, nullptr, &set) : nullptr;

        std::printf("coop-pausemotion: clock %ld held %d player %d motion %d time %.3f\n", now, (int) g_pause.held, p + 1,
                    bodies[p] != nullptr ? bodies[p]->motion_no : -1, motion != nullptr ? motion->state.time : -1.0f);
    }
    for (int i = 0; i < 16; i++) {
        if (NowMonstorUnit->monster[i].state != 2) {
            continue;
        }
        CCharacter     &chara = NowMonstorUnit->chara[i][0];
        int             index = -1, set = 0;
        tagMOTION_TYPE *motion = chara.motion_no >= 0 ? chara.GetMotionParam(chara.motion_no, &index, nullptr, nullptr, &set) : nullptr;

        std::printf("coop-pausemotion: clock %ld held %d unit paused %d monster %d motion %d time %.3f\n", now, (int) g_pause.held,
                    (int) NowMonstorUnit->paused, i, chara.motion_no, motion != nullptr ? motion->state.time : -1.0f);
    }
}

// Test hook (coop-pausedraw, with DC_COOP_TEST_MOTION_TRACE=1): on the same clocks, whether each awake monster's last draw on this copy was
// tinted (PauseMonsterTintDraw's, this copy's draw alone).
void TestGlowTrace() {
    static const bool on = TestEnvOn("DC_COOP_TEST_MOTION_TRACE");
    const long        now = NetplayTestPressClock();

    if (!on || NowMonstorUnit == nullptr || now < 0 || now % 10 != 0) {
        return;
    }
    for (int i = 0; i < 16; i++) {
        if (NowMonstorUnit->monster[i].state == 2) {
            std::printf("coop-pausedraw: clock %ld monster %d tinted %d\n", now, i, (int) g_glow_drawn[i]);
        }
    }
}

// Once per pause: which picture it drew ("coop-pause: drew the retail|caption pause").
void LogPauseDraw(const char *kind) {
    COOP_LOCAL_FN(log) static int last = -1;
    int        now = (int) AnyPaused();

    if (last != now) {
        last = now;
        std::printf("coop-pause: drew the %s pause\n", kind);
    }
}

} // namespace

bool PauseOn() {
    return MenusOn();
}

void PauseTick(const InputPadState &one_in, const InputPadState &two_in) {
    // Linked: each player's own agreed pad (the menus' routed pads hand port 1 to player 2 while her menu is open).
    InputPadState one = one_in, two = two_in;

    // v03pt2 G9b: apart with no link, player 1's place is this copy's own player's (it stayed: see the pause's move below), so its pad is
    // that player's own agreed pad (NetplayAgreedPad: its controller, or the solo tick's while it records). It read the game's routed port,
    // which gives nothing on a copy apart that is not recording: a stayer's Start never reached its pause.
    if (!NetplayPlayerPad(coop::kHost, one)) {
        NetplayAgreedPad(CoopWorldsPairApart() ? coop::OwnPlayer().or_host() : coop::kHost, one);
    }

    bool start[kMaxPlayers] = {(one.buttons & kInputStart) != 0};
    bool pressed[kMaxPlayers];

    // coop-six wave 2d, coop-playerno-a3 (same rules): players 2-6 alike, each its own agreed pad's Start while its body is on this floor; with
    // no link the game's second port is couch co-op's second controller (player 2's). Player 2's was read apart from the rest, ungated.
    for (const coop::PlayerNum p : coop::Joiners()) {
        InputPadState pad = p.slot() == 1 ? two : InputPadState{};

        start[p.slot()] = InZone(p) && (NetplayPlayerPad(p, pad) || p.slot() == 1) && (pad.buttons & kInputStart) != 0;
    }
    for (int i = 0; i < kMaxPlayers; i++) {
        pressed[i] = start[i] && !g_pause.prev_start[i];
        g_pause.prev_start[i] = start[i];
    }

    // coop-downrevive: each downed player's death menu, on a floor whatever the game's task (its game over closes them), every copy alike.
    if (mode == kDungeonMode) {
        DeathMenuStep();
    }

    // v03pt2 G9b (item 9 on floors): apart with no link (it stayed: the split made its own player this copy's game player), this copy's own player's pause is player
    // 1's place here (its pad is the game's port, its body the game's player): a pause it had in its own place (players 2-6's) goes on
    // there. It was left in a place no body is in ("leaves the pause (away)") and its Start never reached it.
    if (const coop::MaybePlayer own = coop::OwnPlayer(); own.joiner() && g_pause.paused[own.get().slot()] && !NetplayLinkUp() && CoopWorldsPairApart()) {
        g_pause.paused[0] = true;
        g_pause.prev_start[0] = g_pause.prev_start[own.get().slot()];
        g_pause.paused[own.get().slot()] = false;
        std::printf("coop-pause: P%d's pause goes on as this copy's own player's (apart)\n", own.n());
    }

    // v03pt2 G9b (item 9 on floors: someone else's doing never ends a player's own pause). A game task on the floor (the other's Escape or
    // exit fade, the tick or two before the split on every linked copy; the stay's own change of player after it; a chest, an event) is no
    // pause of anyone's own: the pauses stay, the world simply not held through it. It ended every pause ("pauses end"), so a stayer came
    // back unpaused under the other's leaving. Off the floor (this copy left it) they end, as before. DC_COOP_MUTATE=floor_task_ends_pauses
    // (twin): any task ended them, as before.
    if (mode == kDungeonMode && !OnFloor() && AnyPaused() && !Mutated("floor_task_ends_pauses")) {
        Hold(false);
        PresentTestTick(false);
        return;
    }
    if (!OnFloor()) {
        // Off the floor (or the game's own tasks: a chest, an event, retail's menu) nobody is paused here.
        if (AnyPaused()) {
            std::printf("coop-pause: pauses end (mode %d task %d)\n", mode, (int) gameTask);
        }
        for (bool &p : g_pause.paused) {
            p = false;
        }
        Hold(false);
        PresentTestTick(false); // coop-opt7: test hook (a copy in a presentation task, the old path)
        return;
    }

    for (const coop::PlayerNum player : coop::Players()) {
        const int i = player.slot();

        if (player.joiner() && !g_pause.paused[i] && !InZone(player)) {
            continue; // (coop-six wave 2d: players 2-6 only while their bodies are on this floor)
        }
        if (g_pause.paused[i] && (Down(player) || InMenu(player) || !InZone(player))) {
            g_pause.paused[i] = false;
            std::printf("coop-pause: P%d leaves the pause (%s)\n", player.n(), Down(player) ? "down" : InMenu(player) ? "in the menu" : "away");
            continue;
        }
        // Start in one's own menu is the menu's; a downed player has no pause.
        if (pressed[i] && !InMenu(player) && !Down(player) && !PlayerPresenting(player) && InZone(player)) {
            g_pause.paused[i] = !g_pause.paused[i];
            SoundOwner sound(player); // coop-menuse
            SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
            std::printf("coop-pause: P%d %s\n", player.n(), g_pause.paused[i] ? "paused" : "resumes");
            if (g_pause.paused[i]) {
                CloseWheelForPause(player); // coop-pausewheel: one's own ring shuts under one's own pause
            }
        }
    }

    TestHit();
    TestWake();
    TestMotionTrace();
    TestGlowTrace(); // coop-pausedraw
    DownTestTick(); // coop-downmenu: its test hooks
    ArriversOutOfHarm();
    TestArriverHit();
    // coop-pt1111d: player 1 in his own prompt is out of harm as his presentation keeps him (the world's step reads it next).
    if (InOwnPrompt(coop::kHost)) {
        BtActStatus.invincible_frames = std::max<int>(BtActStatus.invincible_frames, 2);
    }
    Hold(PauseZoneHeld() && !FullMenuLive());
    PresentTestTick(g_pause.held); // coop-opt7: test hook
    TestFrames();                  // coop-recoilhold: test hook
}

// coop-pausemotion (the developer's rc4 playtest: "if both players open the menu, enemies still continue their animations even though they're
// frozen ... one that's walking will walk in place, and one that's in the middle of an attack animation will finish it"): a monster's
// motion steps in its draw (CMonstorUnit::DrawMonstor: CCharacter::Step), and the draw holds it only while the unit is paused
// (SetMotion(motion_no, 1): speed 0), which the unit's own tick step sets (CMonstorUnit::Step(pause != 0)). Retail's pause ticks
// GAME_TASK_PAUSE through MoveChara's motionDrive, whose Step(driveStepHold | CMonUnitHold) pauses the unit; the world held beside
// local menus (coop_fullmenu's WorldStep) leaves the world's tick out and only draws, so the unit was never paused and every monster's
// draw stepped its motion: a walk looped in place, a swing played out. Here the held world's tick gives the unit retail's paused step
// (CheckViewLevel and the pause, nothing else), on every copy alike (the hold is the lockstep's); the first running step after it
// restarts their motions as retail's resume does. DC_COOP_MUTATE=held_motions_run (twin): no step, as before.
void PauseHeldWorldStep() {
    if (mode != kDungeonMode || BtEventMode != 0 || BtAllDrawFlag == 0 || NowMonstorUnit == nullptr || Mutated("held_motions_run")) {
        return;
    }
    NowMonstorUnit->Step(1);
}

bool PausePlayer(coop::MaybePlayer player) {
    return player.has() && g_pause.paused[player.get().slot()];
}

bool PausePlayer(int player) {
    return PausePlayer(coop::PlayerFromWire(player));
}

bool PauseShownHere() {
    if (exitMenuFlag != 0) {
        return true;
    }

    const MaybePlayer local = coop::LinkPlayer();

    return PauseOn() && mode == kDungeonMode && local.has() && g_pause.paused[local.get().slot()]; // (PauseDraw's picture: its linked copies)
}

bool PauseZoneHeld() {
    if (!PauseOn() || Mutated("pausezone")) {
        return false;
    }
    // DC_COOP_MUTATE=pauseone (t-pause's twin): one player's pause holds the world, as retail's.
    if (Mutated("pauseone")) {
        return AnyPaused();
    }

    // coop-gatepopup (Jep, 2026-10-28): a player in a gate's question, asking or asked, counts as in a pause.
    // coop-opt7 (Jep 11-09): a player in a presentation of their own (a chest's) is in a pause state too: every player of the zone
    // paused in any mix holds the world (his chest and her menu hold it; his chest while she walks does not). DC_COOP_MUTATE=
    // present_runs (twin): a presentation never counts.
    // coop-pt1106-lockup (Jep, 2026-11-06: a joiner is never made to wait; x-fixture-join-hostmenu-hit): a body's visible flag comes from the
    // world's own step, so with a menu carried across the join the hold kept it false and the hold stood: the joiner landed in a world held
    // till he closed it, the opener out of all harm. Linked in the lockstep a player whose body plays is here, on one tick on every copy.
    // coop-v03-holdfix (soak seed 20261128417, Jep 11-28): "in the lockstep" was this copy's own catch-up lockstep (NetplayTestLockstepFrom), a
    // fact of one copy: a star joiner's copy had one from its J, the host and a player 2 linked from the start none. With players 1 and 2 in
    // their menus player 3 counted here (playing: the world runs) on its own copy alone, the world stepped there only and player 3's body
    // parted. Now each player is in the lockstep by the copy set's schedule at this tick (NetplayInCopySet): its J, the same tick on every copy.
    // DC_COOP_MUTATE=join_here_own_lockstep (twin): this copy's own lockstep, as before.
    const bool own_lockstep = Mutated("join_here_own_lockstep");
    const bool linked       = NetplayLinkUp() && !CoopWorldsSteppedApart() && (!own_lockstep || (NetplayTestLockstepFrom() >= 0 && NetplayLinkTick() >= NetplayTestLockstepFrom()));
    // coop-localfix (Jep, 2026-10-26: "both players being in the triangle menu didnt pause the game in the dungeon"): every player of
    // the zone in a menu holds it too, as one player's menu does in the game alone; a pause was needed before. DC_COOP_MUTATE=menus_run
    // (twin): menus alone never hold it, as before.
    // R3 S6b (Jep 11-27): one rule for players 1-6, each in a pause state of their own or not on this floor: paused, in their menu, a
    // question, a presentation, a prompt or their element ring (coop-p2controls3: a menu of their own). Players 3-6 had only a pause, a
    // presentation and the ring (their menu, question and prompt left the world running), and were here only as seats (never the pair
    // partner). DC_COOP_MUTATE=pause_seats_only (twin, InZone): players 3-6 by the old shorter rule.
    const bool seats_only = Mutated("pause_seats_only");
    bool       held = true;

    for (const coop::PlayerNum p : coop::Players()) {
        if (!held) {
            break;
        }
        const bool old_seat = coop::PastFirstSeat(p) && seats_only;
        const bool joined = linked && (own_lockstep || NetplayInCopySet(p));
        const bool here   = InZone(p) || (!old_seat && joined && PlayerBodyPlays(p));

        if (!here || (coop::PastFirstSeat(p) && Mutated("pause_two_only"))) { // (twin: as with two players)
            continue;
        }
        // (coop-six6 wave 6 item 2: players 3-6's element ring; DC_COOP_MUTATE=wheel_two_only)
        const bool ring = ElementRingOpen(p) && !(coop::PastFirstSeat(p) && Mutated("wheel_two_only"));

        // coop-downrevive (Jep 11-30: "the person who is down counts as being in a pause state"): a player in its death menu counts as
        // paused. DC_COOP_MUTATE=down_runs_world (twin): it never counts, the world runs on beside it as before.
        // coop-pausedraw: once its fall has played out (DownFallEnded).
        const bool down_paused = deathrules::kDownCountsAsPause && DeathMenuUp(p) && DownFallEnded(p) && !Mutated("down_runs_world");

        held = g_pause.paused[p.slot()] || down_paused || PlayerPresenting(p) || ring ||
               (!old_seat && (InMenu(p) || CoopWorldsQuestionHolds(p.slot()) || OwnWindow(p) != 0));
    }
    if (Mutated("menus_run")) {
        return held && AnyPaused();
    }
    return held;
}

void PauseFilterPort(PAD_STATUS *status) {
    if (!OnFloor()) {
        return;
    }
    if (g_pause.paused[0] && !FullMenuHoldsPartner()) {
        status->button = 0;
        status->left_x = status->left_y = status->right_x = status->right_y = 0x80;
        return;
    }
    if (!FullMenuLive()) {
        status->button &= ~kInputStart;
    }
}

// coop-splitpause (tests): DC_COOP_TEST_PAUSE_SHOT=DIR:TICK writes this copy's frame (its pane in a split) at link tick TICK to
// DIR/pause-s<body slot>-play.png and on its own pause's 40th drawn frame to DIR/pause-s<slot>-paused.png: the stills by numbers.
static void PauseShotTest() {
    static const char *const spec = TestEnv("DC_COOP_TEST_PAUSE_SHOT");
    const char *colon = spec != nullptr ? std::strrchr(spec, ':') : nullptr;

    const MaybePlayer local = coop::LinkPlayer();

    if (colon == nullptr || mode != kDungeonMode || local.none()) {
        return;
    }

    COOP_LOCAL_FN(test) static bool played = false;
    COOP_LOCAL_FN(test) static int  shown = 0;
    COOP_LOCAL_FN(test) static char path[512];
    const char *kind = nullptr;

    if (PauseShownHere()) {
        kind = ++shown == 40 ? "paused" : nullptr;
    } else if (!played && shown == 0 && NetplayLinkTick() >= std::atoll(colon + 1)) {
        played = true;
        kind = "play";
    }
    if (kind != nullptr) {
        std::error_code made;

        std::filesystem::create_directories(std::string(spec, colon), made);
        std::snprintf(path, sizeof path, "%.*s/pause-s%d-%s%s.png", (int) (colon - spec), spec, local.get().slot(), kind,
                      Mutated("lock_over_pause") ? "-twin" : ""); // (a proof run beside the green one keeps its own)
        NetplayTestShotTo(path);
        std::fprintf(stderr, "coop-pause: test: still %s of this pane at link tick %lld\n", kind, (long long) NetplayLinkTick());
    }
}

void PauseDraw() {
    PauseShotTest();

    if (!PauseOn() || mode != kDungeonMode) {
        return;
    }

    const coop::MaybePlayer local = coop::LinkPlayer();

    // (R3 S6b: every player's own pause on its own copy, players 1-6: players 3-6's copies drew none)
    for (int i = 0; i < kMaxPlayers; i++) {
        if (!g_pause.paused[i] || (local.has() && local != coop::PlayerAtSlot(i))) {
            continue;
        }

        dc::text::caption::LineStyle style;

        style.status_font = true;
        style.edge_width = 1.5f;
        // The game's own pause picture where retail draws it (gameloop's exitMenuFlag), no dimming (Jep,
        // 2026-10-21). DC_COOP_MUTATE=pausecaption (twin of v-pause-retail) draws the old dim and caption.
        if (Mutated("pausecaption") && local.has()) {
            static const spRGBA kDim = {0x00, 0x00, 0x00, 0x50};

            set2DSpriteC4(Vif1Packet, CRect_i_(0, 0, 640, 448), (spRGBA *) &kDim, (spRGBA *) &kDim, (spRGBA *) &kDim, (spRGBA *) &kDim);
            dc::text::caption::DrawLine(PauseZoneHeld() ? "PAUSE" : "PAUSE  (the world goes on)", 320.0f, 200.0f, 14.0f, 1.0f, 500.0f, style, 1.0f, 1.0f,
                              nullptr);
            LogPauseDraw("caption");
        } else if (local.has()) {
            TexManager.ReloadTexture(Vif1Packet, 7);
            set2DSprite(Vif1Packet, TexManager.GetTexture((char *) "pause", -1), CRect_i_(0x100, 0xCC, 0x80, 0x28), 0, 0);
            LogPauseDraw("retail");
        } else {
            // (one window, no link: a caption a player, two to a row)
            int         chara = ShownMember(i + 1); // (v0.3 playtest 2 item 7's one rule: was the game's cur_chara for player 1, Toan in town)
            std::string line = std::string(chara >= 0 && chara < 6 ? kNames[chara] : "Player") + " is paused";

            dc::text::caption::DrawLine(line, i % 2 == 0 ? 160.0f : 480.0f, 60.0f + 30.0f * (float) (i / 2), 12.0f, 1.0f, 300.0f, style, 1.0f, 1.0f,
                                        nullptr);
        }
    }
}

// The Atla's bob steps in its draw (DrawAtraBoll: phase += 0.1 each frame it is drawn), not in the floor's tick, so the
// world's hold left it bobbing (Jep's playtest, 2026-10-25: "Atla still moves in the world while the game is fully
// paused"). While this module holds the world the bobs are put back after the draw. DC_COOP_MUTATE=pause_atla_bobs:
// left to bob, as before (twin).
void PauseAtlaDrawBegin() {
    g_atla_saved = g_pause.held && NowDngMap != nullptr && !Mutated("pause_atla_bobs");

    for (int i = 0; g_atla_saved && i < 8; i++) {
        g_atla_phase[i] = NowDngMap->atra[i].phase;
    }
}

// (coop-opt7: AtlasShownThroughHis, pt1109c's 1p bandaid, is gone: his Atla's status, atraGetStatus, is set on his copy alone now.)

void PauseAtlaDrawEnd(const float *pos) {
    if (NowDngMap != nullptr && NowDngMap->atra_num > 0 && NowDngMap->atra[0].used != 0 && NowDngMap->atra_model != nullptr &&
        DistVector(NowDngMap->atra[0].pos, (float *) pos) <= 160.0f * NowDngMap->draw_dist_scale) {
        g_atla_drawn++;
    }
    for (int i = 0; g_atla_saved && NowDngMap != nullptr && i < 8; i++) {
        NowDngMap->atra[i].phase = g_atla_phase[i];
    }
    g_atla_saved = false;
}

// coop-chestworld (Jep, 2026-10-30: the world keeps running for player 2 while player 1 opens a chest or takes an Atla):
// retail's presentations (BtGetTreasureboxBig_Init and _Loop, BtGetTreasureboxSmall_Loop, BtAtraGetShort_Loop and
// BtGetGateKey_Loop) set CMonUnitHold, CMonUnitHyde, CEffectHold and CEffectHyde every tick they run (BtGetAttach_Loop the
// two holds; nothing enters its task), so every monster and effect stood still for both players until he closed it. The
// same for his Revival Powder (the two holds from GAME_TASK_DEAD through REVIVE_WAIT and REVIVE_DONE, until his Cross) and a
// drink from his quick slot (the two holds while BtActStatus.action_on is 3, in play, until BattleActionDrink's motion ends;
// Jep, 2026-10-31: the drinker is not sheltered, so he can be hit as in play). His Escape needs nothing here: the pair splits
// as it starts (coop-worlds), so her copy never runs BtEscape_Init's holds.
// The other ways one player stopped the world for both (audit, 2026-11-01): driveStepHold (motionDrive's other hold) and every
// BtGameModeFlag but PLAY (MoveChara, with motionDrive, runs only in PLAY). Each is someone else's already: the pause and the
// menus (this file, coop_fullmenu), his Select ring (coop_wheel's own rings), his knocked-out member change
// (CoopKnockoutEndsForPartner), a door's item window (coop-keypick, his picks too), the gate's escape window
// (EscapeWindowAnswer), the floor menu (coop-gatepopup2), floor scripts (BtEventMode: the scene joins); ATRA_REFUSE and
// ATTACH_LOOP no task enters, and the debug menu is not a player's. With player 2 on the floor (the partner in the zone, the same on both copies) they are
// let go after the task's step, before motionDrive steps the monsters: the monsters and effects run and are drawn on both
// copies alike, as in play (a monster's motion steps in its draw, so hiding them on one copy alone would part the copies).
// The opener stays out of harm: retail's damage check (BtCheckDamageProc) runs only in play, and hers is PartnerPresenting.
// DC_COOP_MUTATE=chestworld (twin): retail's holds, as before.
bool PresentationTask() {
    return gameTask == GAME_TASK_BOX_BIG_INIT || gameTask == GAME_TASK_BOX_BIG_LOOP || gameTask == GAME_TASK_BOX_SMALL_INIT ||
           gameTask == GAME_TASK_BOX_SMALL_LOOP || gameTask == GAME_TASK_ATRA_GET_INIT || gameTask == GAME_TASK_ATRA_GET_LOOP ||
           gameTask == GAME_TASK_GATE_KEY_LOOP || gameTask == GAME_TASK_ATTACH_LOOP;
}

void PresentationWorldRuns() {
    COOP_LOCAL_FN(log) static int said = -1;
    const bool presentation = PresentationTask();
    const bool revive = gameTask == GAME_TASK_REVIVE_WAIT || gameTask == GAME_TASK_REVIVE_DONE;
    const bool drink = CoopPlainPlay() && BtActStatus.action_on == 3;

    // (R3 S6b: any other player on this floor, players 2-6 alike; it read the body in scope, slot 1 outside any)
    bool others = false;

    for (const coop::PlayerNum p : coop::Joiners()) {
        others = others || InZone(p);
    }
    if (mode != kDungeonMode || BtEventMode != 0 || !(presentation || revive || drink) || !others || g_pause.held ||
        Mutated("chestworld")) {
        said = -1;
        return;
    }

    if (said != (int) gameTask && (CMonUnitHold != 0 || CEffectHold != 0)) {
        said = (int) gameTask;
        std::fprintf(stderr, "coop-chestworld: the world runs through P1's %s (task 0x%x)\n",
                     drink ? "drink" : revive ? "revival" : "presentation", (int) gameTask);
    }

    CMonUnitHold = 0;
    CMonUnitHyde = 0;
    CEffectHold = 0;
    CEffectHyde = 0;
}

// coop-recoilhold, coop-wr-hold: retail's pause stops the play step (GAME_TASK_PAUSE), and with it everything that step counts; this
// module's hold is retail's pause flags with the task left at play, so player 1's play step (movechara) and each held body's walk
// (coop_core Walk) read this one rule and stand whole, as retail's pause does (no count stood one by one).
bool PauseWorldHolds() {
    return g_pause.held;
}

// coop-pausedraw (Jep's v0.3 playtest 12-05, split screen, Dran's Cave: "Rockanoff glows when rolling around ... when both players pause,
// he stops glowing"): a monster's tint (anger's orange, a slow's blue, a stop's white) is a colour its tick (CheckDmg) sets for one draw
// (palette_override_pending) and its draw (PalletSet) takes and clears. Any pause's step (retail's GAME_TASK_PAUSE, a presentation's hold,
// ours) pauses the unit before CheckDmg, so no tint was set and every paused frame drew it untinted: the glow went out with the pause
// (retail's own pause too, a retail bug: Jep's rule, it is fixed). From CoopDraw, just before the floor's monsters draw: while the unit
// runs, each monster's tint as the tick set it for this draw is kept (this copy's draw's own); while it is paused, a monster tinted at its
// last running draw has that tint set again for this one draw, for PalletSet to take as the tick's. The tick never reads it (it only sets
// it). Every monster alike, alone or in co-op. DC_COOP_MUTATE=held_glow_dropped (twin): a paused draw untinted, as before.
void PauseMonsterTintDraw() {
    if (mode != kDungeonMode || NowMonstorUnit == nullptr) {
        return;
    }
    const bool paused = NowMonstorUnit->paused != 0;

    for (int i = 0; i < 16; i++) {
        MONSTOR &monster = NowMonstorUnit->monster[i];

        if (!paused) {
            g_glow_lit[i] = monster.palette_override_pending != 0;
            std::copy_n(monster.palette_override, 3, g_glow[i]);
        } else if (g_glow_lit[i] && monster.palette_override_pending == 0 && !Mutated("held_glow_dropped")) {
            std::copy_n(g_glow[i], 3, monster.palette_override);
            monster.palette_override_pending = 1;
        }
        g_glow_drawn[i] = monster.palette_override_pending != 0;
    }
}

// coop-pausedraw (Jep's v0.3 playtest 12-05, split screen, Dran's Cave: "when both players pause ... P2 is also still animating"): a held
// world stands player 1's motion by retail's rule (motionDrive: driveStepHold on, his model steps with motion flag 1: speed 0, no
// blend), but each body of players 2-6 stepped its model in its tick (StepBodyModel), its view's hand (PartnerHandStep) and its
// weapon (its draw) with no hold at all, so a paused player 2 breathed, walked in place or played a swing out beside a frozen player
// 1 on every pane. Each body's model now steps by that same rule: the hold's flag on its step alone, its own flags kept for after the
// hold (a restart it waits on stays waiting, as motionDrive's main_motion keeps his). One rule for players 1-6.
// DC_COOP_MUTATE=held_bodies_animate (twin): the bodies' models step on under the hold, as before.
void PauseStepBodyModel(CCharacter *model) {
    if (model == nullptr) {
        return;
    }
    if (driveStepHold == 0 || Mutated("held_bodies_animate")) {
        model->Step();
        return;
    }
    const int flags = model->motion_flags;

    model->motion_flags = (flags & ~4) | 1;
    model->Step();
    model->motion_flags = flags;
}

std::uint32_t PauseHash() {
    // (bits 0 and 1 players 1 and 2, bit 2 the hold, bits 3-6 players 3-6: R3 S6b, the two-player hash as before)
    std::uint32_t hash = g_pause.held ? 4u : 0u;

    for (int i = 0; i < kMaxPlayers; i++) {
        hash |= g_pause.paused[i] ? 1u << (i < 2 ? i : i + 1) : 0u;
    }
    return hash;
}

void PauseResetForSession() {
    for (bool &p : g_pause.paused) { // (R3 S6b: every player's)
        p = false;
    }
    Hold(false);
}

} // namespace coop
