#pragma once

// coop-onemove (Jep 12-05, p2-like-p1 / same-rules): one movement for every player. Retail's paces live in retail's own routines, one
// function each, and every player's body moves by it: the game's player (DunMoveChara, EdMoveChara) and players 2-6 (coop_core.cpp
// Walk, coop_town.cpp TownBodyMove and its town walkers) call the same function with their own player number, so whatever changes
// the game's movement (a mod, a tuning, a later retail fix) reaches every player alike, whoever is resident.
//
// Each player's tuning (a scale on retail's pace) is shared state, one value a player (g_run_scale, coop_move.cpp): a per-player mod's
// value is carried to every copy and compared by the checksum. A game-wide change is this copy's own (OwnRunScale) and must be the
// same on every copy: the Hello carries it and a copy whose differs is refused at the lobby (netplay_hello.cpp), never a silent desync.
//
// Test hook (the proof's "test mod", not a real mod): DC_COOP_TEST_RUN_SCALE=<factor> scales retail's run on this copy, as a mod that
// edits DunMoveChara's and EdMoveChara's paces would (1.1: ten percent faster). DC_COOP_MUTATE=onemove_resident (twin): the scale
// reaches the game's player alone, players 2-6 run untuned (a dungeon body's step swapped in reads 1.0; the town walkers the old constants).

#include "coop/game_ns.hpp"
#include "coop/player_no.hpp"

#include <cstdint>

namespace dc::game {
// Retail's run pace in a dungeon (DunMoveChara: 3.0 with the Dran's Feather, else 1.45), times the stepping player's tuning
// (coop::MoveRunScale) (dun/movechara.cpp, recipe 0043).
float DunRunSpeed(bool boosted, float tuning);
// Retail's town pace (EdMoveChara, third person: 1.0 in a room, else 1.6), times the stepping player's tuning (ebattle.cpp, recipe 0045).
float EdRunSpeed(bool interior, float tuning);
// root1 step 10: EdMoveChara's walk for one town walker (the game's player's, every town walker's: coop_town.cpp TownBodyMove, the fishing
// walk), ebattle.cpp. EdWalkPace: its step (velocity [0], [2]) from its turned stick at the town's pace by its tuning, slowed by the lean of
// the floor it landed on last (normal: that floor's sceVu0FVECTOR), and its motion (1 run, 2 walk at motion_speed, 0 stand). EdWalkFall:
// after its move check, its fall (gravity to -4, 0 once landed) and its land and fall motions, by its mode (chara_mode's bits 2 and 4).
class CCharacter;
void EdWalkPace(float lx, float ly, float move_x, float move_z, bool interior, bool fishing, float tuning, int landed, float *normal,
                float *velocity, int *motion, float *motion_speed);
void EdWalkFall(CCharacter *chara, int landed, bool eye_view, float *fall, int *mode);

// root1 step 3: a body's move by the game's player's own step (DunBodyStep, movechara.cpp: DunPlayerStep's areas given, the move now),
// called with the body swapped in (coop::ActorSwap). In: its place and velocity, its stick (co-op's holds put it at rest), the yaw it
// steers by, the run's feather and co-op's state its step reads as retail's (lock, swing, blow, leap). Out: its place, velocity, the
// step's move, motion, the blow and leap left, the ground under it, whether it landed and on what, the run's pace.
struct DunBodyMove {
    float *pos = nullptr;
    float *velocity = nullptr;
    float  lx = 0.0f;
    float  ly = 0.0f;
    float  angle = 0.0f;
    int    areas = 0;
    bool   behind = false; // root1 step 8: out, its Circle found no monster to lock: its camera comes round behind it (the frame turns his)
    bool   swinging = false;
    bool   hurt = false;   // root1 step 7b: out, it is hurt (retail's action_on 5 the flinch, 4 the knockdown: its motion is the step's)
    bool   leaping = false;
    float  blow[2] = {0.0f, 0.0f};
    float  leap_vy = 0.0f;
    int    motion = 0;
    float  move_x = 0.0f;
    float  move_z = 0.0f;
    float  ground_height = 0.0f;
    bool   landed = false;
    int    foot_sound = 0;
    float  run = 0.0f;
    int    guard = 0;   // root1 step 5a: out, its guard's stage as the step left it (retail's action_no 8 up, 9 held, 10 down; 0 none)
    bool   cut = false; // out, the motion's change takes no blend (driveNoInterpolate, as motionDrive's flag 4)
    bool   struck = false;   // root1 step 7b: out, a hit was taken (BtCheckDamageProc's): its swing, charge and aim end
    bool   unlocked = false; // out, the hit let go of its lock
    int    hit_kind = 0;     // out, the hit's kind (2, 3, 4 do harm)
    bool   blocked = false;  // out, its guard took it
    bool   item = false;     // root1 step 9: out, its throw or drink goes on (retail's action 2, 3: its motion the step's)
};
constexpr int kDunStepMove = 1;       // DunPlayerStep's move area (movechara.cpp DUN_STEP_MOVE)
constexpr int kDunStepHits = 1 << 3;  // its hits area (DUN_STEP_HITS: damage, the hurt's end, recoil and invincible counts; root1 step 7b)
constexpr int kDunStepGuard = 1 << 8; // its guard area (DUN_STEP_GUARD: R1's guard, root1 step 5a)
constexpr int kDunStepMelee = 1 << 2; // its melee area (DUN_STEP_MELEE: a retail key's swings, charge and leap; root1 step 5)
constexpr int kDunStepLockon = 1 << 4; // its lock-on area (DUN_STEP_LOCKON: Circle's lock, L1's shift, the facing and strafe; root1 step 8)
constexpr int kDunStepItems = 1 << 5;  // its item area (DUN_STEP_ITEMS: the quick-use slot, Square's items and feather, throws, drinks, thirst; root1 step 9)
void DunBodyStep(DunBodyMove &move);
} // namespace dc::game

namespace coop {
// Player's run tuning (1.0 untouched): its shared per-player value when one is set, else this copy's own (OwnRunScale).
float MoveRunScale(PlayerNum player);
// The game's player's (ResidentPlayer; player 1's with nobody resident): what DunMoveChara and EdMoveChara run by.
float ResidentRunScale();
// This copy's game-wide run tuning (the test hook's factor; 1.0 without one), as its Hello carries it.
float OwnRunScale();
// Test hook (with DC_COOP_TEST_RUN_SCALE): the stepping body's run pace, once a second while its stick is held ("coop-move: test:").
void SayBodyRunForTest(PlayerNum player, float pace, const char *where);
// The twin (DC_COOP_MUTATE=onemove_resident): bodies run by retail's untuned constants.
bool MoveBodiesUntuned();
} // namespace coop
