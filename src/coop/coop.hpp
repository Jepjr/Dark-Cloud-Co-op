#pragma once

#include "coop/game_ns.hpp"

#include "coop/player_no.hpp"
#include <string> // coop-warmreset: CoopJobLeftovers

// Couch co-op (game.coop, off by default): on a dungeon floor, the second controller plays a second
// party member beside the player, on the same screen. The partner is the first party member other
// than the one in control (Xiao when she has joined), with its own CCharacter, model arena and
// texture block, so the game's CharaMain and CharaModelBuffer are left alone.
//
// Pad 2's left stick walks and runs it, Cross swings its weapon at the monsters. L3 swaps pad 2 to the
// next party member (Select+L3 the one before), never the player's; a downed partner gets up after
// 10 s, or after 2 s of the player standing still beside it (coop_party.cpp, StepDown). // coop-party
// The monsters go after
// whichever of the two is nearer (coop_target.cpp) and their hits take the partner's life, which is
// its character's own in the party status. The camera looks between the two and draws back as they
// part.

// Turns the camera to take in both before motionDrive steps it. DunMoveChara calls it each tick.
// Linked copies give each player a camera instead: the player's
// is the game's, the partner's its own (coop_camera.cpp), and each copy shows its own player's.
void CoopBeforeMotion();

// coop-wave1a (localaudit 3.2): player 1's first-person view (his R2) is his own row, retail's viewMode__2, not the world's
// gameTask: the task stays GAME_TASK_PLAY under it, so the world and the other players play on as while he stands (her Cross
// on a chest, a lock or a door). Reads of "his plain play" (CoopPlainPlay: play, not in his view) and of "his view in play"
// (CoopEyePlay) keep what GAME_TASK_PLAY and GAME_TASK_EYE_CAMERA meant before. CoopEyeTask is the task his view runs under:
// GAME_TASK_PLAY, or retail's GAME_TASK_EYE_CAMERA under DC_COOP_MUTATE=eye_task_shared (the twin).
bool CoopPlainPlay();
bool CoopEyePlay();
int  CoopEyeTask();
bool CoopOwnFirstPerson(bool dungeon, bool town_view); // this copy's own player's view (the look on the left stick: local input)

namespace dc::game {
class CFrameVu1;
} // namespace dc::game

// Around DunMainDraw: while the cameras are independent, the partner's copy draws from the partner's
// camera, round the partner, and drawing leaves nothing behind that the next tick reads (the random
// generator, the map cells' distances from the camera). Both copies call them.
void CoopViewBegin();
void CoopViewEnd();

// The character the floor is drawn round (the chests, water, fires and lights near it): the partner
// on its own copy while the cameras are independent, else the player.
CFrameVu1 *CoopViewFrame();
// coop-camflash2: what this tick's floor draw was drawn from: 1 the other's opening-scene view, 0 another camera, -1 no floor
// draw this tick (the arrival hold lifts for the view only from a frame drawn from it); CoopViewTickStart clears it each tick.
int  CoopViewDrewScene();
int  CoopViewChosenWhy();
void CoopViewDrawnRef(float *ref); // coop-menutpose: the last floor draw's camera target
void CoopViewTickStart();
// coop-camflash2: how black this copy's screen is as its last floor draw left it (the floor's curtain, DispFade, and the event
// fade, together; 0 to 128), and the floor draw's own: that and the black of the other's view it was drawn from (-1 none).
int CoopScreenBlack();
int CoopViewBlack(int *his);

// coop-fpvisible: whether this copy draws the game's player (Toan, or whoever he plays) on the floor and its map
// arrow. As the game has it (BtActStatus.player_visible, shared state), except on player 2's linked copy while player 1
// looks in first person: her screen is hers, so he stays in it. Draw-only.
bool CoopPlayerShown();
bool CoopPartnerEyeDrawn(); // coop-p2actions: this copy's draw is from player 2's first-person view (her body left out)
// Draws him (Draw_MainUnit, which tests player_visible as well) when CoopPlayerShown, and notes where on screen.
void CoopDrawPlayer();
// coop-fpvisible (DC_COOP_DEBUG): once a second, how many frames this copy drew its player on the floor.
void CoopPlayerDrawReport(bool drawn);
// coop-joinvisuals (DC_COOP_DEBUG): where on screen (640x480) the last floor frame put the player's and the partner's feet
// and heads (-1 off screen): x y of feet then head, player first. For the tests' frame checks.
void CoopScreenSpots(int out[8]);

// The partner's camera, for the linked copies' checksum: false while the cameras are shared.
bool CoopPartnerCamera(float *angle, float *pos);
void CoopPartnerCameraTrace(long long tick); // coop-choosing: the partner camera's state, each traced tick

// Moves, swings and animates the partner, and takes the monsters' hits on it. DunMoveChara calls it
// each tick after motionDrive; playing is whether the player is under control on the floor (no
// pause, menu or event).
void CoopStep(bool playing);
void CoopTestDesyncKnock(); // (test hook DC_NETPLAY_TEST_DESYNC_AT: the dungeon's tick and the town's)

// Draws the partner's shadow and model. DunMainDraw calls them beside the player's.
void CoopDrawShadow();
void CoopDraw();

// Draws the partner's life bar and name under the player's status; y is the status panel's slide-in.
void CoopDrawHud(int y);

// coop: minimap
// The other copy's player's arrow on the map (Jep's "different color minimap icons"): true and the vertex
// colour it takes; this copy's own keeps retail's. DC_COOP_MUTATE=maparrows: false, one colour for both.
bool CoopMiniMapOtherColour(unsigned char *red, unsigned char *green, unsigned char *blue);
bool CoopMiniMapArrowColour(bool other, unsigned char *red, unsigned char *green, unsigned char *blue); // coop-uinotice
// coop-six wave 2d, coop-sixfold: player p's arrow on the floor map (slot p - 1, players 2-6): its body's place and heading while it
// plays on this floor and is not the game's player (whose arrow is retail's); false otherwise. Draw only.
bool CoopMiniMapBody(int slot, float *pos, float *yaw);
// With DC_COOP_MAPARROWS, every frame the map draws: where its arrows went (logical 640x480, -1 for
// none), this copy's own and the other's, for the minimap test's frame check.
void CoopMiniMapArrows(int own_x, int own_y, int other_x, int other_y);
// coop-six6 (Jep's player-colour rule): an arrow's colour by its own player; this copy's own body's slot, players 2-6 (its arrow last);
// the draw order's test line (DC_COOP_TEST_MAP_ORDER).
bool CoopMiniMapArrowColourOf(int player, bool other, unsigned char *red, unsigned char *green, unsigned char *blue);
int  CoopMiniMapOwnSlot();
void CoopMiniMapArrowNote(int player);
// coop-minimapfill
// Retail's dungeon map (its dark-blue tiles; Jep, 2026-10-28: a solid fill). The seen cells' tiles take alpha; under
// DC_COOP_MUTATE=mapfill (v-minimap-fill's twin) a quarter of it, see-through as Chronicle's old aerial map read.
int CoopMiniMapFillAlpha(int alpha);
// With DC_COOP_MAPTILES, every frame the map draws: the alpha the seen cells' tiles take and where retail's tiles for them
// go (logical 640x480, each tile's top-left corner, x y pairs), for the minimap fill test's frame check.
// coop-mapedge: returns the x the map's pieces are cut at, 640 (its frame's right edge, where retail's screen cut them:
// dungeonmap.cpp CutAtFrame); under DC_COOP_MUTATE=map_past_frame (its twin) past any piece, drawn past the edge as before.
int CoopMiniMapTiles(int alpha, const int *places, int count);
// coop-p2marks: the game's "!" over her head (mark: the dungeon's bicCursorFrame) while her Cross or Square would act on
// something where she stands, as his own over him. DunMainDraw calls it after his. Draw-only (coop_interact.cpp).
namespace dc::game {
class CFrame;
} // namespace dc::game
void CoopDrawBodyMarks(CFrame *mark); // coop-six6 (R1): every body's "!" over it (was CoopDrawPartnerMark, player 2's)

// Draws the partner's shots. DunMainDraw calls it beside NowShotData->draw.
void CoopDrawShots();

// Whether the monsters may go after the partner (it is on the floor and standing), and if so where it
// stands, the way it last moved, ticks since its last swing and which character it is. Any out
// pointer but the first may be null.
bool CoopPartnerTarget(float *out_position, float *out_heading, int *out_since_attack, int *out_chara);

// coop-standwitness (DC_TEST_STAND_WITNESS=<ms>, coop_crashlog.cpp): once, two threads that say this process's stands of ms or more
// (the machine's, not the game's), with their wall-clock end.
void CoopStandWitness();

// WS5 (a test copy's alone, coop_core.cpp): hold this copy's log lines in memory, then write them as one.
void QaLogHold(bool hold);
double QaLogCost(long long *lines);
void   QaLogTotals(double *ms, long long *lines); // coop-small1b: the game thread's log write time (ms) and lines since the start // coop-small1b: the game thread's log write time (ms) and lines since the last call

// Whom monster monster_no goes after: 0 the player, 1 the partner.
int CoopMonsterTarget(int monster_no);

// Test, debug and launcher variables (DC_COOP_*, DC_NETPLAY_*, DC_TICK_STATS ...), all read through
// these. TestEnv: the value, or null when it is unset or empty.
const char *TestEnv(const char *name);
// coop-serve: a persistent test client's job sets its own test switches ("env NAME=VALUE" in its job file): TestEnv
// reads them before the process's environment. A switch read once into a static keeps its first value; the few the jobs
// drive (the dungeon driver, the menu presses) re-read theirs when TestJobGeneration() changes.
void TestEnvSetJob(const char *name, const char *value);
void TestEnvClearJob();
int  TestJobGeneration();
// coop-fx51a (switchreread, train 52's slice): COOP_TEST_SWITCH(type, name, expr) declares a function's static `name`
// holding expr, read again whenever TestJobGeneration() changes, so a warm pair's next job reaches a switch read once
// into a static before (its own value, or none). DC_COOP_MUTATE=switch_stale (warm-switch-selftest's twin): read once.
bool TestSwitchStale();
// coop-fx51a (shortest in ticks, qa\lib\Waste.ps1): with DC_QA_TICK_MARK=1 (a fixture test copy) every line the copy writes on
// stdout or stderr starts "f<frame> ", its own game frame at the write (the dev build wraps the CRT's formatted output,
// debug\build\reproducible.cmake DCO_QA_STAMP). NetplayFrameStart sets the frame.
void TestLogFrame(long long frame);
// coop-fx51a: a test trace's said-once (or last said) state, put back to value at each job on a warm pair, so each job says
// its lines as a fresh copy would (coop_keytab's Attach board line, said once a process, missed p1attach on a pair a row
// before it had opened that board). DC_COOP_MUTATE=trace_once_kept (warm-repeat-selftest -TraceTwin): kept, as before.
bool TestTraceKept();
#define COOP_TEST_TRACE_RESET(var, value)                                                                                   \
    do {                                                                                                                    \
        static int var##_job = TestJobGeneration();                                                                         \
        if (var##_job != TestJobGeneration()) {                                                                             \
            var##_job = TestJobGeneration();                                                                                \
            if (!TestTraceKept()) {                                                                                         \
                var = (value);                                                                                              \
            }                                                                                                               \
        }                                                                                                                   \
    } while (0)
// coop-warmreset (test-time plan WS7 step 1): a warm pair's job begins with its own generation (ServeResetForJob, just
// before its fixture goes back), so a counter reset at a generation change starts from the fixture's moment, not from the
// last job's end (the pair idles between jobs).
void TestJobBegin();
// Whether DC_COOP_MUTATE (the process's own) names mutation: a per-job reset's twin keeps that leftover (warm-repeat-selftest).
bool TestJobResetKept(const char *mutation);
// A test counter or said-once state that a check line rests on, put back to value at each job (as COOP_TEST_TRACE_RESET), its
// twin its own mutation (DC_COOP_MUTATE=<mutation>: kept, as before) rather than trace_once_kept.
#define COOP_TEST_JOB_RESET(var, value, mutation)                                                                           \
    do {                                                                                                                    \
        static int var##_job = TestJobGeneration();                                                                         \
        if (var##_job != TestJobGeneration()) {                                                                             \
            var##_job = TestJobGeneration();                                                                                \
            if (!TestJobResetKept(mutation)) {                                                                              \
                var = (value);                                                                                              \
            }                                                                                                               \
        }                                                                                                                   \
    } while (0)
#define COOP_TEST_SWITCH(type, name, expr)                                                                                  \
    static type name{};                                                                                                     \
    static int  name##_generation = -1;                                                                                     \
    if (name##_generation != TestJobGeneration() && (name##_generation < 0 || !TestSwitchStale())) {                         \
        name##_generation = TestJobGeneration();                                                                            \
        name = (expr);                                                                                                      \
    }
// R0 (Jep 11-26): the one way a module's Mutated helper reads its twin switch: the switch's value read again only when the job
// changes (COOP_TEST_SWITCH, NetplayMutated's pattern: a getenv scan on every call costs the tick), then matched the way that
// helper always matched it. Each helper keeps its name, its switch and its match:
//   kMutateList       one name or a comma list (DC_NETPLAY_MUTATE)
//   kMutateListPlus   a comma or plus list (DC_COOP_MUTATE's Mutated: a test's --prove=DC_COOP_MUTATE=a+b)
//   kMutateSubstring  the name anywhere in the value (DC_WORLDS_MUTATE's)
//   kMutateWhole      the value is the name, nothing more (DC_LOBBY_MUTATE, DC_COOP_AUDIO_MUTATE)
enum TestMutateMatch { kMutateList, kMutateListPlus, kMutateSubstring, kMutateWhole };
bool TestMutateMatches(const char *value, const char *what, TestMutateMatch how);
// The helper's whole body: bool Mutated(const char *what) { COOP_TEST_MUTATED("DC_WORLDS_MUTATE", what, kMutateSubstring); }
#define COOP_TEST_MUTATED(env, what, how)                                                                                   \
    COOP_TEST_SWITCH(const char *, coop_mutation, TestEnv(env)); /* (a job's own value on a warm pair) */                   \
    return TestMutateMatches(coop_mutation, (what), (how))
// The value, or fallback when it is unset or empty.
const char *TestEnvOr(const char *name, const char *fallback);
// The value as a number (atoi), or fallback when it is unset or empty.
int TestEnvInt(const char *name, int fallback);
// coop-seatswap (player-type B, Jep 12-01): the player a two-copy test's joiner plays: DC_NETPLAY_TEST_SEAT (3-6, a seat-swap run), else 2.
// A test hook that means "the joiner" (its old "player 2's" spellings) reads this, so the same row runs at any seat.
int TestJoinerPlayer();
// A test spec's player number at this run's seats: 2 (the joiner's old number) is TestJoinerPlayer(), any other as it is.
int TestSeatOf(int named);
namespace coop {
// A test spec's player number (an env setting) as a player at this run's seats (TestSeatOf): nobody unless 1-6. The one way a test's
// number becomes a player (sixlint counts it, from_test).
MaybePlayer TestSeatPlayer(int named);
// A player a test spec names by number, as written (no seat swap: the spec's own player, nobody unless 1-6).
MaybePlayer TestNamedPlayer(int named);
} // namespace coop
// Whether this copy is the test's joiner (TestJoinerPlayer): a two-copy row's copy B, at its seat (its old "player 2's copy").
bool TestJoinerCopy();
// A switch naming a player by number, read at this run's seats (TestSeatOf of TestEnvInt).
int TestEnvPlayer(const char *name, int fallback);
// Whether a switch is on: set, not empty and not starting with '0' (DC_PERF_TWIN=1, DC_COOP_MOUSE_TWIN=1).
bool TestEnvOn(const char *name);
// Whether the variable is exactly value (DC_COOP_TEST_UNHURT=p2).
bool TestEnvIs(const char *name, const char *value);
// DC_COOP_DEBUG: the headless tests' extra log lines. Read once.
bool CoopDebug();

// Session reset: puts every co-op module's own state back to what a fresh session starts with, so two
// copies that restart from the host's save after a resync or reconnect go on alike. Netplay calls it
// on both copies at the resync tick. Each module resets its own part (coop_core.cpp lists them).
// coop-menushut: own_take, a copy taking its own checkpoint again (TakeState(own)): its own player's local menu goes on.
void CoopResetForSession(bool own_take = false);

// coop-warmreset (test-time plan WS7 step 1): a warm pair's job start, on both copies on the job's tick, just before its fixture
// goes back (netplay.cpp ServeResetForJob): CoopResetForSession (what a resync resets: the wheels, the monsters' targets, the
// partner's shot ring, the key picker, the prompts, the menus, the cameras; whatever of it the state set holds, the fixture puts
// back after), then the per-job scratch the session reset leaves (the door vote, the worlds' said-once lines, the presence clock,
// the partner voice, the message tags, the camera tests). None of it is in the state set or the checksum. Twins (DC_COOP_MUTATE):
// job_session_kept (no session reset), job_gate_kept (the door vote and the gate's shown build kept), job_scratch_kept (the rest).
void CoopResetForJob();
// The job's leftovers line (qa-job: N leftovers: ...): what a job finds outside the state set once its fixture is back, for
// warm-repeat-selftest to compare with the pair's first job.
std::string CoopJobLeftovers();

// coop-lockhud: DunMainDraw's lock-on marker, name and bar per copy (LockHudBegin, LockHudEnd, LockHudPlayerPreview).
#include "coop/coop_lockhud.hpp"
