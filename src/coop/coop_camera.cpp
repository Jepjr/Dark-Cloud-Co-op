#include "coop/game_ns.hpp"
#include "coop/coop_opener.hpp" // coop-opt7
#include "coop/coop.hpp"
#include "coop/coop_perf.hpp"
#include "coop/coop_writeguard.hpp"
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp" // coop-samewalk: kCmdArrivalWalk

#include <SDL3/SDL.h>
#include <libvu0.h>

#include <algorithm>
#include <optional> // coop-tripwires3
#include <string>
#include <utility>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstddef>
#include <cstring>
#include <new>

#include "btactstatus.hpp"
#include "text/caption_text.hpp"
#include "rect.hpp"
#include "shot_freefuncs.hpp"
#include "snd.hpp"
#include "btitem.hpp"
#include "camerafollow.hpp"
#include "character.hpp"
#include "cloth.hpp" // coop-entrance9: the poncho put on at rest (CCloth::Clear)
#include "clothread.hpp"
#include "collision.hpp"
#include "collisiondata.hpp"
#include "dataalloc.hpp"
#include "dataread.hpp"
#include "dataset.hpp" // candfix2: WorkBuffer (CameraLineClear)
#include "dranmapfield.hpp"
#include "dun/gameloop.hpp"
#include "dispctrl.hpp" // coop-openercam: DispFade__3
#include "dngmessageman.hpp"
#include "dungeoneventdata.hpp"
#include "dungeoneventman.hpp"
#include "dungeonmap.hpp"
#include "edit.hpp"      // coop-arrivalcam: EdEventInfo
#include "mathconst.h"   // coop-arrivalcam: PI_SHORT, TWO_PI
#include "sysmes.hpp"
#include "frame.hpp"
#include "frameattr.hpp"
#include "framevu1.hpp" // coop-desync1116: PoseFrame walks the draw's frames
#include "gamepad.hpp"
#include "gameutil.hpp"
#include "hitvalue.hpp"
#include "itemdata.hpp"
#include "menu_draw.hpp"
#include "mglib.hpp"
#include "monstorunit.hpp"
#include "npcharacter.hpp" // coop-entrance2: NPCUnit (the Moon Sea beam actor)
#include "input/mouse_collision.hpp"
#include "shot_utils.hpp"
#include "platform/config.hpp"
#include "platform/input.hpp"
#include "texture.hpp"
#include "textureanime.hpp"
#include "userstatus.hpp"

#include "coop/coop_core.hpp"
#include "coop/coop_player.hpp"
#include "coop/coop_camera.hpp"
#include "coop/coop_camtest.hpp"
#include "coop/coop_combat.hpp"
#include "coop/coop_interact.hpp" // coop-openercam: OpeningCamera
#include "coop/coop_party.hpp"
#include "coop/coop_actor.hpp" // coop-pt1109b: ActorLocalIndex
#include "coop/coop_worlds.hpp" // coop-fpvisible
#include "coop/netplay_test.hpp" // coop-arrivalfull: NetplayMutated
#include "main.hpp"               // coop-arrivalfull: GAME_MODE_DUNGEON
#include "ebattle.hpp"            // coop-wave3: EdMoveCharaInfo (the town walk's camera, the steer row)
#include "editloop.hpp"           // coop-wave3: MainCamera, EditCamera
#include "editmapscript.hpp"      // coop-wave3: GameMode (the Georama)
#include "coop/coop_town.hpp"      // coop-wave3: CoopTownPartnerCameraAngle
#include "coop/coop_georama.hpp"   // coop-integrate1118: CoopP2GeoramaCameraAngle (her Georama's steer row)
#include "render/gs_state.hpp"
#include "coop/coop_state.hpp"

namespace dc::game {
int keyCtrl(float x, float y, MOTION_INFO *motion);

extern CFrameVu1 *CharaFrame;
extern int        statusAlarmRate;
extern s32        gameTask;
extern s32        mode; // coop-arrivalfull
extern s32        iventMarker;

// autoCamTrial's inputs (ps2/src/dun/gameloop.cpp).
extern float         inputH1;
extern float         camera_far_dist_limmit;
extern sceVu0FVECTOR ref_off;
extern s32           lockOnTargetNo;
extern s32           DunStepBody; // root1 step 9: the body whose step runs (movechara.cpp), 0 the game's player

// The minimap's switch (SetMIniMapStatus): the presentations turn it off (ps2/src/dun/gameloop.cpp).
extern s32 infoMap;
extern s32 infoMapOld;

unsigned int PortRandState();
CCameraFollow *CoopRoomCamera(); // coop-wave3 test hook (edit_in.cpp: the room's camera)
void         PortRandSetState(unsigned int state);
void         EdGetFadeColor(float *colour); // editloop3: the event fade (coop-camflash2: CoopScreenBlack)
} // namespace dc::game

namespace {
CFrame *StairDoor(); // (coop-entrance2 round 7, below: the stairwell's door, in_door)

// coop-entrance2 round 7: the walk-in's door, as its script slides it: the Sun and Moon Temple's two halves (in_door_r and in_door_l,
// slid along x from 0 shut to 15 open: script 100's functions 0x25868 open and 0x26268 shut, the shut called as the lead stands at
// 42 inside, before he walks on), else the stairwell's in_door (y). Its pieces in out (2 at most), the axis they slide on; 0 none.
// g_door_script: the script's own value (a frame value other than the hold's last write is the script's), g_door_written the hold's.
float g_door_script = 0.0f;
COOP_SHARED(g_door_script);
float g_door_written = 1e9f;
// coop-entrance8 (Jep 11-12, temple clip e55: "the door animation is now worse than the game's own: it warps mid-animation and then
// slides wrong afterwards; play the game's door close animation UNCHANGED, just started later"): the hold wrote the halves on the
// tick while the script's close loop wrote them too, so the drawn frame flipped between the two. Now nothing writes the halves but
// the script; the delay is draw-only: each tick the walk-in says what the door is drawn at (g_door_draw, 1e9: as the game has it),
// set just before the floor is drawn and put back after (CoopViewBegin/End). Until the last walker reaches where the lead stood as
// the script began to shut it, it stands fully open (as retail has it before its close); then the script's own close, recorded tick
// by tick, plays from its first frame in order, one a tick.
float g_door_draw = 1e9f;
COOP_LOCAL(g_door_draw, "the walk-in door's draw-only value");
float g_door_kept[2][3] = {};
COOP_LOCAL(g_door_kept, "the game's door kept over this copy's draw");
int   g_door_kept_n = 0;
COOP_LOCAL(g_door_kept_n, "the game's door kept over this copy's draw");
// coop-entrance9 (Jep 11-12, clip e57: "the door STILL WARPS in the middle of the cutscene"): the two halves slide opposite ways
// (in_door_r to +15, in_door_l to -15: probe e59d, the script's own positions 15.0/-15.0 open); the draw override put both at
// +15, so the left half jumped onto the right's side the draw it began (draw 142: 15.0/-15.0 then 15.0/15.0). Each half now
// takes the door's value on its own side (g_door_side: +1, -1). And, every draw of the temple's opening, each half as drawn:
// its largest step from the draw before, its side changes, its re-openings once its close began (x-entrance reads them).
float g_door_side[2] = {1.0f, -1.0f};
struct DoorDrawn {
    int   draws = 0;
    float last[2] = {0.0f, 0.0f};
    float most_step[2] = {0.0f, 0.0f};
    int   side_changes[2] = {0, 0};
    int   reopened[2] = {0, 0};
    bool  closing[2] = {false, false};
} g_door_drawn;
COOP_LOCAL(g_door_drawn, "this copy's door draws (a test's line)");

int EntranceDoors(CFrame **out, int *axis) {
    static char right[] = "in_door_r";
    static char left[] = "in_door_l";

    if (mode == GAME_MODE_DUNGEON && NowDngMap != nullptr && selectMapNo == 3) {
        out[0] = NowDngMap->GetFrameSearch(right);
        out[1] = NowDngMap->GetFrameSearch(left);
        *axis = 0;
        return out[0] != nullptr && out[1] != nullptr ? 2 : 0;
    }
    out[0] = StairDoor();
    *axis = 1;
    return out[0] != nullptr ? 1 : 0;
}
} // namespace

namespace coop {

namespace {
unsigned int g_draw_rng = 0x2f6b9d43u; // the draw stream's state (per copy; not in the state set or the checksum)
COOP_LOCAL(g_draw_rng, "the draw stream: each copy draws what it shows (R2 step 4: it parted the dungeon seeds)");
unsigned int g_draw_rng_step = 0;     // the lockstep generator's, while a draw holds the stream
COOP_LOCAL(g_draw_rng_step, "the lockstep generator parked inside one draw (nothing outside a draw reads it)");
int          g_draw_rng_depth = 0;
COOP_LOCAL(g_draw_rng_depth, "the draw stream's nesting, inside one draw");
} // namespace

void DrawRngEnter() {
    if (g_draw_rng_depth == 0) {
        WriteGuardEnter(kGuardDraw, nullptr, __builtin_return_address(0)); // coop-review1109 (a test's: DC_QA_WRITE_GUARD)
    }
    if (g_draw_rng_depth++ != 0 || CoopMutate("draw_rng_shared")) {
        return;
    }
    g_draw_rng_step = PortRandState();
    PortRandSetState(g_draw_rng);
}

bool DrawRngHeld() {
    return g_draw_rng_depth > 0 && !CoopMutate("draw_rng_shared");
}

void DrawRngLeave() {
    if (g_draw_rng_depth == 1) {
        WriteGuardLeave(kGuardDraw); // coop-review1109
    }
    if (g_draw_rng_depth == 0 || --g_draw_rng_depth != 0 || CoopMutate("draw_rng_shared")) {
        return;
    }
    g_draw_rng = PortRandState();
    PortRandSetState(g_draw_rng_step);
}

// Whether the player could walk from from to to: the way DunMoveChara moves the player (MoveCheck
// against the polygons round each eight-unit step), stopped short by a wall or a tree. Used to keep
// the camera's look point out of what stands between the two players.
bool PathClear(const float *from, const float *to) {
    float dx = to[0] - from[0];
    float dz = to[2] - from[2];
    float length = sqrtf(dx * dx + dz * dz);

    if (length < 1.0f) {
        return true;
    }

    int           steps = (int) ceilf(length / 8.0f);
    sceVu0FVECTOR pos = {from[0], from[1], from[2], 1.0f};
    sceVu0FVECTOR step = {dx / steps, 0.0f, dz / steps, 0.0f};

    for (int i = 0; i < steps; i++) {
        CCPoly       *polys;
        int           count = GatherPolys(pos, &polys);
        sceVu0FVECTOR moved;
        MoveCheckInfo info;

        MoveCheck(pos, step, moved, &info, polys, count, 1);

        float mx = moved[0] - pos[0];
        float mz = moved[2] - pos[2];

        if (mx * step[0] + mz * step[2] < 0.8f * (step[0] * step[0] + step[2] * step[2])) {
            return false;
        }

        pos[0] = moved[0];
        pos[2] = moved[2];
    }

    return true;
}

// candfix2 (camtest's circlecam): whether a camera line from from to to meets nothing autoCamTrial pulls a camera in by: the
// floor's camera collision (its parts' camera_collision frames, the cells within 240 of from on a cell-built floor), as
// autoCamTrial gathers it, hit by CheckHits. A walk's walls (PathClear) are not the camera's: trees and the stairs' wall
// stopped the camera where she could walk. For a test hook (both copies run it alike); WorkBuffer is the scratch
// autoCamTrial itself starts over each call.
bool CameraLineClear(const float *from, const float *to) {
    if (NowDngMap == nullptr || WorkBuffer == nullptr) {
        return true;
    }

    CBoxVu0 box;

    for (int i = 0; i < 3; i++) {
        box.max[i] = std::max(from[i], to[i]);
        box.min[i] = std::min(from[i], to[i]);
    }

    WorkBuffer->used = 0;
    CCPoly *poly = (CCPoly *) WorkBuffer->Alloc(0x280);
    int     count = 0;

    if (NowDngMap->map_type != 1) {
        for (int i = 0; NowDngMap->parts[i].frame[0] != nullptr; i++) {
            CDungeonParts *part = &NowDngMap->parts[i];
            CFrame        *frame = part->camera_collision;

            if (frame == nullptr) {
                continue;
            }
            int turn = (int) part->frame_turn[0] + part->camera_collision_turn;

            turn = turn > 3 ? turn - 3 : turn;
            turn = turn == 3 ? -1 : turn;
            frame->SetRotation(0.0f, PI * (-90.0f * turn) / 180.0f, 0.0f);
            frame->SetPosition(part->frame_offset[0]);
            count += frame->PickUpNearPoly(&poly[count], box);
        }
    } else {
        for (int j = 0; j < 20; j++) {
            for (int i = 0; i < 20; i++) {
                const MAP_CELL &cell = NowDngMap->cells[i + j * 20];
                const int       parts_no = cell.parts_no;
                CFrame         *frame = parts_no == -1 ? nullptr : NowDngMap->parts[parts_no].camera_collision;
                const float     delta[4] = {160.0f * i - from[0], 0.0f, 160.0f * j - from[2], 0.0f};

                if (frame == nullptr || !(DistVector(const_cast<float *>(delta)) <= 240.0f)) {
                    continue;
                }
                int turn = cell.direction + NowDngMap->parts[parts_no].camera_collision_turn;

                turn = turn > 3 ? turn - 3 : turn;
                turn = turn == 3 ? -1 : turn;
                frame->SetRotation(0.0f, PI * (-90.0f * turn) / 180.0f, 0.0f);
                frame->SetPosition(160.0f * i, 0.0f, 160.0f * j);
                count += frame->PickUpNearPoly(&poly[count], box);
            }
        }
    }

    int   hit_poly[32];
    float hit_point[32][4];

    return CheckHits(poly, count, const_cast<float *>(from), const_cast<float *>(to), 32, hit_poly, hit_point, 1, 0) <= 0;
}

} // namespace coop

using namespace coop;

void CoopBeforeMotion() {
    ActorSwapCostMark(1);              // root1 step 0: retail's player half ends here (DC_COOP_TEST_SWAP_COST)
    CoopPerfScope perf(kCoopPerfStep); // coop: perf
    ResidentHintTick();                // (R3 S11: the lint's hint, the roles as they are now: coop_player.cpp)
    ArrivalWalkPlayerOne(); // coop-arrivalfull: player 1's arrival, played again once his catch-up is over

    if (BtActStatus.camera_hold != 0 || lockOnTargetFlag != 0 || IndependentCameras()) {
        return;
    }
    // R3 S5 (r3-design.md 8, Jep 11-27): the one shared camera (one copy, no camera each) looks between the player and EVERY player shown
    // on the floor: the centre of them all, drawn back by the farthest. It read one body outside any scope (slot 1, player 2's), so
    // with player 3 beside him it framed nobody, and with players 2 and 3 only player 2. With one other player the sums below are
    // that player's own (the same bits as before). (No twin: the one copy with three players has no row; two players' frames are the
    // same bits, proved by the golden trace.)
    float sum_x = 0.0f, sum_z = 0.0f, apart = 0.0f;
    int   shown = 0;
    bool  clear = true;
    const bool recheck = ResidentOwn().midpoint_wait <= 1; // (the path test below runs this tick)

    ForEachBody([&](coop::PlayerNum player) {
        BodyScope body(PlayerSlot(player));
        if (!CurBody().visible) {
            return;
        }
        const float bx = CurBody().pos[0] - CharaFrame->position[0];
        const float bz = CurBody().pos[2] - CharaFrame->position[2];

        sum_x += bx;
        sum_z += bz;
        apart = std::max(apart, sqrtf(bx * bx + bz * bz));
        clear = clear && (!recheck || PathClear(CharaFrame->position, CurBody().pos));
        shown++;
    });
    if (shown == 0) {
        return;
    }

    CCameraFollow *camera = NowCamera__3;
    // (the centre of the player and the shown: the sum over shown + 1; for one, half its offset, as 0.5 * dx was)
    float          dx = shown == 1 ? sum_x : 2.0f * sum_x / (float) (shown + 1);
    float          dz = shown == 1 ? sum_z : 2.0f * sum_z / (float) (shown + 1);
    float          follow_x = camera->follow[0];
    float          follow_z = camera->follow[2];

    // The camera looks at the point between the two, and draws back as they part, by up to 120
    // units past the player's own distance; the leash keeps the partner within reach of that.
    // The shift eases in while the player could walk straight to the partner, and back out when a tree
    // or a wall stands between them, so the look point never sits in one and neither player is hidden
    // behind one.
    if (--ResidentOwn().midpoint_wait <= 0) {
        ResidentOwn().midpoint_clear = clear;
        ResidentOwn().midpoint_wait = 6;
    }

    ResidentOwn().camera_shift = std::clamp(ResidentOwn().camera_shift + (ResidentOwn().midpoint_clear ? 0.05f : -0.1f), 0.0f, 1.0f);
    camera->follow[0] += 0.5f * dx * ResidentOwn().camera_shift;
    camera->follow[2] += 0.5f * dz * ResidentOwn().camera_shift;
    ResidentOwn().camera_distance = camera->GetDistance();
    ResidentOwn().camera_widened = true;

    float wanted = std::max(ResidentOwn().camera_distance, ResidentOwn().camera_distance + std::clamp(0.7f * (apart - 30.0f), 0.0f, 120.0f));

    // Both go through the mouse zoom's wall test (camera_zoom.cpp): the eye, its look ray and the way
    // the camera eases there must clear the floor's walls. The distance comes in as far as they need;
    // where even the player's own distance is blocked round the point between the two, or the geometry
    // cannot be checked in the work budget, the camera stays the player's for this tick.
    COOP_LOCAL_FN(cache) static std::vector<CCPoly> polys;
    CBoxVu0                    box{};
    float                      radius = std::max({std::fabs(camera->distance), wanted,
                                                  std::hypot(camera->pos[0] - camera->ref[0], camera->pos[2] - camera->ref[2]),
                                                  std::hypot(camera->next_pos[0] - camera->next_ref[0], camera->next_pos[2] - camera->next_ref[2])}) +
                    20.0f;

    for (int i = 0; i < 3; ++i) {
        box.min[i] = std::min({camera->pos[i], camera->next_pos[i], camera->ref[i], camera->next_ref[i], camera->follow[i]}) - radius - std::fabs(camera->height);
        box.max[i] = std::max({camera->pos[i], camera->next_pos[i], camera->ref[i], camera->next_ref[i], camera->follow[i]}) + radius + std::fabs(camera->height);
    }

    int   count = dc::input::MouseCameraPolys(*NowDngMap, box, polys);
    float allowed = count < 0 ? 0.0f : dc::input::MouseCameraClampDistance(*camera, wanted, polys.data(), count, 5.0f);

    if (allowed < ResidentOwn().camera_distance - 0.5f) {
        camera->follow[0] = follow_x;
        camera->follow[2] = follow_z;
        allowed = ResidentOwn().camera_distance;
    }

    COOP_LOCAL_FN(log) static int report = 0;

    if (allowed < wanted - 1.0f && --report <= 0 && CoopDebug()) {
        std::printf("coop-debug: camera wants %.0f, walls allow %.0f (player's %.0f)%s\n", wanted, allowed, ResidentOwn().camera_distance,
                    camera->follow[0] == follow_x && camera->follow[2] == follow_z ? ", on the player" : "");
        report = 30;
    }

    camera->SetDistance(allowed);
}

// coop: cameras
namespace {

// DunMoveChara's limit on the height the stick gives the camera.
constexpr float kCameraHeightMax = 30.0f;

// How far the partner may be from where its camera looks before the camera cuts to it.
constexpr float kCameraCut = 200.0f;

// The partner's own camera: built as MainCamera__4 is, taken from the player's when it first follows
// the partner, then stepped from pad 2's stick on both copies, as the player's is from pad 1's.
struct PartnerCamera {
    CCameraFollow *camera = nullptr;
    bool           ready = false;
    bool           intro = false;
    bool           clear_at_cut = false; // coop-dungeonreds: a test's put asks its next cut for a clear start (PartnerCameraClearAtCut)
    int            idle = 0;
    sceVu0FVECTOR  last = {0.0f, 0.0f, 0.0f, 1.0f};
};

// coop-six wave 1: one per body (by slot, as g_bodies), CurCamera() the one CurBody() has.
PartnerCamera g_cameras[kMaxPlayers];
// (R2 step 4: players 3-6's cameras are stepped on their own copy alone (coop-six5 F0b), so a sum of them parted test_seed3: a camera is
// each player's own, out of the sum since coop-wave3 (netplay_checksum.cpp), the stick read against its steer row, never a camera)
COOP_LOCAL(g_cameras, "each player's camera, its own copy's (coop-wave3: steer rows carry the stick; no step reads a camera)");
PartnerCamera &CurCamera() {
    return g_cameras[CurSlot()];
}

// What DunMainDraw draws from this tick: the camera it found, and, for the floor's opening on the
// partner's copy, that camera moved over onto the partner.
bool           g_view_active = false;
COOP_LOCAL(g_view_active, "set by the floor draw's choice (CoopViewChoose), false again at its end: one draw's, false outside it");
bool           g_view_swapped = false;
COOP_LOCAL(g_view_swapped, "set by the floor draw's choice (CoopViewChoose), false again at its end: one draw's, false outside it");
CCameraFollow *g_view_shown = nullptr;
COOP_LOCAL(g_view_shown, "the floor draw's camera, on this copy's heap");
CCameraFollow *g_view_moved = nullptr;
COOP_LOCAL(g_view_moved, "the floor draw's moved camera, on this copy's heap");
CCameraFollow *g_view_scene = nullptr;  // coop-cutsceneview: the other copy's scene camera (CoopWorldsSceneView)
COOP_LOCAL(g_view_scene, "the other copy's scene camera as this copy draws it, on its heap");
CCameraFollow *g_view_eye = nullptr;     // coop-p2actions: her first-person view on her own copy (PartnerEyeView), draw only
COOP_LOCAL(g_view_eye, "a player's first-person draw camera, on this copy's heap");
bool           g_view_eye_on = false;    // this draw is from it (her body left out: CoopPartnerEyeDrawn)
COOP_LOCAL(g_view_eye_on, "this draw is from the first-person camera (draw only)");
int            g_view_eye_slot = -1;     // coop-six6: whose eye it is (the body left out: that one alone)
COOP_LOCAL(g_view_eye_slot, "whose first-person camera this draw is from (draw only)");
int            g_view_eye_others = 0;    // coop-six6: the other bodies' draws while it was on (the test's line)
COOP_LOCAL(g_view_eye_others, "this copy's draws while the first-person camera was on (a test's line)");
int            g_view_eye_skips = 0;     // the draws her body was left out of (the test's line)
COOP_LOCAL(g_view_eye_skips, "this copy's draws a body was left out of (a test's line)");
CCameraFollow *g_view_arrival = nullptr; // coop-arrivalcam: the arrival's own camera, for the arriver's walk (ArrivalWalkView)
COOP_LOCAL(g_view_arrival, "the arriver's draw camera, on this copy's heap");
bool           g_view_own_frame = false; // the floor drawn round this copy's player all the same
COOP_LOCAL(g_view_own_frame, "the floor draw's choice, by this copy's player (ViewOwn): left set past a draw with no view of its own (ViewEnd returns early), read only with g_view_swapped (false there)");
bool           g_view_private = false;   // coop-gapmark: this draw is its player's own scene (ViewPrivateScene)
COOP_LOCAL(g_view_private, "set by the floor draw's choice (CoopViewChoose), false again at its end: one draw's, false outside it");

// Whether the floor's opening ran last tick (StandBesideArrival).
bool g_opening = false;
COOP_SHARED(g_opening);
// Past the opening script's cut from the map's corner: the walk-in proper (ArrivalTrailTick; the bodies' and the far gate's span).
bool g_walked_in = false;
COOP_SHARED(g_walked_in);

// coop-openercam: what player 1's presentation (retail's chest, Atla, gate key and attachment tasks) does to the screen,
// put back on player 2's copy for its draw (Jep's 2026-10-27 playtest: "if P1 opens a chest, P2 has to watch the chest
// opening animation; if P1 opens an Atla, P2's camera briefly fades"): the shared words as the task left them, restored
// in CoopViewEnd. Draw-only.
struct OtherPresentation {
    bool on = false;
    int  monsters_hidden = 0;
    int  effects_hidden = 0;
    int  minimap = 0;
    DispFadeMode fade_mode = DispFadeMode::None;
    bool tail = false; // his presentation's fade still to finish after his task (the Atla's fade back in)
};

OtherPresentation g_other_pres;
COOP_LOCAL(g_other_pres, "one draw's saved words, put back by its end");

// coop-hischest (Jep, 2026-10-27: "Xiaos camera is still zoomed out while Toan is opening an Atla"): a presentation's motion
// camera keys its field of view too (MOTION_KEY_CAMERA_FOV: MGSetProjection, the Atla's effect saget.chr), and the draw's one
// projection is stepped on both copies. The other player's copy draws with the projection play had before it (play: kept
// from each draw with no presentation), the presentation's put back in CoopViewEnd. Draw-only.
// DC_COOP_MUTATE=presfov: the presentation's projection on both screens, as before (the twin).
struct ViewProjection {
    float play = 0.0f;
    float shown = 0.0f;
    bool  swapped = false;
    bool  tail = false; // the other's presentation just ended, its projection not yet back
};

ViewProjection g_view_projection;
COOP_LOCAL(g_view_projection, "this copy's own play projection and one draw's saved one");

// Player 1's presentation tasks (their INIT tick too).
bool PresentationTask(int task) {
    switch (task) {
        case GAME_TASK_BOX_BIG_INIT:
        case GAME_TASK_BOX_BIG_LOOP:
        case GAME_TASK_BOX_SMALL_INIT:
        case GAME_TASK_BOX_SMALL_LOOP:
        case GAME_TASK_ATRA_GET_INIT:
        case GAME_TASK_ATRA_GET_LOOP:
        case GAME_TASK_GATE_KEY_LOOP:
        case GAME_TASK_ATTACH_LOOP:
            return true;
    }

    return false;
}

// The dungeon's screen fade steps in its draw (CDispCtrl::FadeIn, FadeOut): step it here as that draw would, and keep the
// draw from drawing it (its mode off until CoopViewEnd), so the fade's state stays what both copies agree on.
void StepFadeUndrawn() {
    CDispCtrl &fade = DispFade__3;

    if (fade.mode == DispFadeMode::FadeIn && !(fade.rate == 0.0f && fade.speed == 0.0f)) {
        fade.rate -= fade.speed;
        if (fade.rate <= 0.0f) {
            fade.rate = 0.0f;
            fade.speed = 0.0f;
        }
    } else if (fade.mode == DispFadeMode::FadeOut && !(fade.rate == 0.0f && fade.speed == 0.0f)) {
        fade.rate += fade.speed;
        if (fade.rate >= 128.0f) {
            fade.rate = 128.0f;
            fade.speed = 0.0f;
        }
    }

    g_other_pres.fade_mode = fade.mode;
    fade.mode = DispFadeMode::Fixed;
}

// On player 2's copy through player 1's presentation: her screen as if it were not running.
void OtherPresentationBegin() {
    g_other_pres.on = true;
    g_other_pres.monsters_hidden = CMonUnitHyde;
    g_other_pres.effects_hidden = CEffectHyde;
    g_other_pres.minimap = infoMap;
    CMonUnitHyde = 0;
    CEffectHyde = 0;
    if (infoMap == 0 && infoMapOld != 0) {
        infoMap = infoMapOld;
    }
    StepFadeUndrawn();
    g_other_pres.tail = true;
}

// After his presentation's task: the rest of its fade (the Atla's fade back in runs on after it) stepped undrawn too.
void OtherPresentationTail() {
    if (!g_other_pres.tail) {
        return;
    }

    if ((DispFade__3.mode != DispFadeMode::FadeOut && DispFade__3.mode != DispFadeMode::FadeIn) || DispFade__3.speed == 0.0f) {
        g_other_pres.tail = false;
        return;
    }

    g_other_pres.on = true;
    g_other_pres.monsters_hidden = CMonUnitHyde;
    g_other_pres.effects_hidden = CEffectHyde;
    g_other_pres.minimap = infoMap;
    StepFadeUndrawn();
}

void OtherPresentationEnd() {
    if (!g_other_pres.on) {
        return;
    }

    CMonUnitHyde = g_other_pres.monsters_hidden;
    CEffectHyde = g_other_pres.effects_hidden;
    infoMap = g_other_pres.minimap;
    DispFade__3.mode = g_other_pres.fade_mode;
    g_other_pres.on = false;
}

// coop-hischest: the other player's presentation draws with this copy's play projection (ViewProjection). Hers is her
// opening (her chest's and her Atla's motion cameras, stepped on both copies); his, his presentation task. own: this copy's
// player's presentation, which keeps its own.
void KeepPlayProjection(bool other, bool own) {
    ViewProjection &view = g_view_projection;

    view.swapped = false;

    // The tick the other's presentation ends its last key's projection may stand a tick more (x-opener-view atla -Who 2:
    // one draw at 377): the play projection holds while it differs, until this copy's own presentation.
    view.tail = !own && (other || (view.tail && MGGetProjection() != view.play));
    other = other || view.tail;

    if (!other && !own) {
        view.play = MGGetProjection();
        return;
    }

    if (other && !own && view.play > 0.0f && view.play != MGGetProjection() && !CoopMutate("presfov")) {
        view.shown = MGGetProjection();
        MGSetProjection(view.play);
        view.swapped = true;
    }
}

void PutPresentationProjection() {
    if (g_view_projection.swapped) {
        MGSetProjection(g_view_projection.shown);
        g_view_projection.swapped = false;
    }
}

// Everything Step and the draw read, CCamera's and CCameraFollow's, but the frame.
void CopyCamera(CCameraFollow *to, CCameraFollow *from) {
    sceVu0CopyVector(to->pos, from->pos);
    sceVu0CopyVector(to->ref, from->ref);
    sceVu0CopyVector(to->next_pos, from->next_pos);
    sceVu0CopyVector(to->next_ref, from->next_ref);
    to->roll = from->roll;
    to->limit_move = from->limit_move;
    to->speed = from->speed;
    to->angle_h = from->angle_h;
    to->angle_v = from->angle_v;
    to->snap_range = from->snap_range;
    sceVu0CopyVector(to->follow, from->follow);
    to->distance = from->distance;
    to->height = from->height;
    to->next_angle = from->next_angle;
    to->angle = from->angle;
    to->follow_on = from->follow_on;
}

// DrawMap's distance from the camera to each cell, which the player's collision and autoCamTrial
// read on the next tick (cells within 240 units): as the camera the game shows puts it.
void CellDistances(CCameraFollow *camera) {
    float cam_pos[4];

    camera->GetPos(cam_pos);

    for (int row = 0; row < 20; row++) {
        for (int col = 0; col < 20; col++) {
            float cell_delta[4] = {160.0f * col - cam_pos[0], 0.0f, 160.0f * row - cam_pos[2], 0.0f};

            NowDngMap->cells[col + row * 20].camera_dist = DistVector(cell_delta);
        }
    }
}

// autoCamTrial, retail's camera against the walls, floors and trees of the floor (the eye drawn in to
// what stands between it and the look point, lifted over the floor, its height eased back to 5, the
// camera turned as its walker goes sideways, swung round behind it while it is locked on), on the
// partner's camera: for the one call it reads the partner where it reads the player (its place, its
// facing, and its own lock: the monster lock, or -1 for none), and the cells' distances from this
// camera. All it borrows is put back, on both copies alike.
void AutoCamera(CCameraFollow *camera, float lx, const float *moved, int lock) {
    float          cell_dist[400];
    float          cam_pos[4];
    CCameraFollow *shown = NowCamera__3;
    sceVu0FVECTOR  player;
    sceVu0FVECTOR  player_moved;
    float          player_lx = inputH1;
    float          far_limit = camera_far_dist_limmit;
    s32            lock_on = lockOnTargetFlag;
    s32            lock_no = lockOnTargetNo;
    CFrame        *player_frame = CharaMain.frame;
    s32            slow = BtActStatus.slow_walking;

    camera->GetPos(cam_pos);

    for (int i = 0; i < 400; i++) {
        float cell_delta[4] = {160.0f * (i % 20) - cam_pos[0], 0.0f, 160.0f * (i / 20) - cam_pos[2], 0.0f};

        cell_dist[i] = NowDngMap->cells[i].camera_dist;
        NowDngMap->cells[i].camera_dist = DistVector(cell_delta);
    }

    sceVu0CopyVector(player, CharaMain.pos);
    sceVu0CopyVector(player_moved, ref_off);
    sceVu0CopyVector(CharaMain.pos, CurBody().pos);
    sceVu0CopyVector(ref_off, (float *) moved);
    NowCamera__3 = camera;
    inputH1 = lx;
    lockOnTargetFlag = lock >= 0 ? 1 : 0;
    lockOnTargetNo = lock;
    CharaMain.frame = CurBody().chara->frame;
    BtActStatus.slow_walking = 0;

    autoCamTrial();

    NowCamera__3 = shown;
    inputH1 = player_lx;
    camera_far_dist_limmit = far_limit;
    lockOnTargetFlag = lock_on;
    lockOnTargetNo = lock_no;
    CharaMain.frame = player_frame;
    BtActStatus.slow_walking = slow;
    sceVu0CopyVector(CharaMain.pos, player);
    sceVu0CopyVector(ref_off, player_moved);

    for (int i = 0; i < 400; i++) {
        NowDngMap->cells[i].camera_dist = cell_dist[i];
    }
}

} // namespace

// coop-floorcam (rc3: "at a floor's start the camera visibly pops"; retail's own: ps2/src/dun/gameloop.cpp's "go dungeon"
// is the same): a floor's opening scene hands the camera back to play (BtSystemScriptAfter: behind the player at its kept
// distance, set at once) and that tick draws it there, before any wall pass. autoCamTrial, which puts the eye on what stands
// between it and the player (SetPos on the wall's hit, or the distance drawn in), runs only in the next tick's play, so the
// next frame jumped forward with no cut (B1's stair wall: 21.20 on both copies). Here the wall pass runs once as the camera
// comes back, from the eye it was just given (the cells' distances from that eye, as the next tick's DrawMap would leave them,
// put back after), so the first frame of play is already where play puts it. Both copies run it alike (the camera is the
// world's). DC_COOP_MUTATE=floorstart_cam_late (twin): the wall pass waits for the next tick, as retail's.
void CoopPlayCameraBack() {
    if (CoopMutate("floorstart_cam_late") || NowCamera__3 != &MainCamera__4 || NowDngMap == nullptr || NowDngMap->map_type != 1) {
        return;
    }
    float cell_dist[400];
    float cam_pos[4];

    MainCamera__4.GetPos(cam_pos);
    for (int i = 0; i < 400; i++) {
        float cell_delta[4] = {160.0f * (i % 20) - cam_pos[0], 0.0f, 160.0f * (i / 20) - cam_pos[2], 0.0f};

        cell_dist[i] = NowDngMap->cells[i].camera_dist;
        NowDngMap->cells[i].camera_dist = DistVector(cell_delta);
    }
    autoCamTrial();
    // (A wall between the near and far limits puts the eye on it at once, SetPos, as every tick of play does; a nearer one
    // draws the distance in, which the eye takes here at once too, a cut as the scene's own hand-back is.)
    float placed[4];

    MainCamera__4.GetPos(placed);
    if (placed[0] == cam_pos[0] && placed[1] == cam_pos[1] && placed[2] == cam_pos[2]) {
        MainCamera__4.Step(-1);
    }
    for (int i = 0; i < 400; i++) {
        NowDngMap->cells[i].camera_dist = cell_dist[i];
    }
}

static int CameraViewSlot(); // coop-p2rot90 (below: the view's slot and its camera rule, read by SteerOwnAngle)
bool        OwnBodyCameraShown();

namespace coop {

bool IndependentCameras() {
    return Enabled() && coop::LinkPlayer().has();
}

bool FloorIntro() {
    // coop-b2join: not once the arrival plays a scene (B2's cat): the scene's camera on both screens, not one moved to her
    // (her screen showed her own back in front of the cat), and she stands through it (CoopWorldsPartnerStandsInScene).
    return IndependentCameras() && BtEventMode != 0 && BtEventInfo.running_script_no == 100 && !CoopWorldsArrivalPlaysScene();
}

// coop-b2scene (Jep's 12-03 playtest: Xiao's back over floor 2's cat): a floor's opening scene that takes the player out of its shot (it looks
// from where he stands) takes everyone beside him out of it. DC_COOP_MUTATE=scene_body_drawn (twin): drawn, as before.
// coop-b2catblock (Jep's 12-10 playtest, split, player 2 playing Xiao: "you couldnt see the cat in the cutscene through xiaos head"): and a
// standing body whose box, in the frame's own projection, is over a scene actor's (an event actor the scene draws: the cat) and nearer the
// eye is left out of that frame (draw only), players 2-6 alike. DC_COOP_MUTATE=scene_hidden_drawn (twin, with StandInScene): drawn.
namespace {
constexpr float kCoverActorRadius = 5.0f, kCoverActorHeight = 14.0f; // (generous: the cat is smaller)
constexpr float kCoverBodyRadius = 5.0f, kCoverBodyHeight = 16.0f;

struct CoverBox {
    bool  on;
    int   x0, y0, x1, y1; // pixels, 640x448
    float d;              // from the eye
};

// A standing figure at foot `at` (a box radius around, height high) on this frame's screen: its eight corners through the game's own
// projection (MGRotTransPers, the draw's camera), those before the eye.
CoverBox CoverBoxOf(const float *eye, const float *ref, const float *at, float radius, float height) {
    CoverBox box{false, 1 << 20, 1 << 20, -(1 << 20), -(1 << 20), std::sqrt((at[0] - eye[0]) * (at[0] - eye[0]) + (at[1] - eye[1]) * (at[1] - eye[1]) + (at[2] - eye[2]) * (at[2] - eye[2]))};

    for (int i = 0; i < 8; i++) {
        float p[4] = {at[0] + ((i & 1) ? radius : -radius), at[1] + ((i & 2) ? height : 0.0f), at[2] + ((i & 4) ? radius : -radius), 1.0f};
        int   s[4];

        if ((p[0] - eye[0]) * (ref[0] - eye[0]) + (p[1] - eye[1]) * (ref[1] - eye[1]) + (p[2] - eye[2]) * (ref[2] - eye[2]) <= 0.0f) {
            continue; // (behind the eye)
        }
        MGRotTransPers(s, p, 0);
        const int x = (s[0] - 0x6C00) >> 4, y = ((s[1] - GS_Y_OFFSET) >> 4) * 2;

        box.on = true;
        box.x0 = std::min(box.x0, x), box.x1 = std::max(box.x1, x), box.y0 = std::min(box.y0, y), box.y1 = std::max(box.y1, y);
    }
    return box;
}

bool CoverOver(const CoverBox &body, const CoverBox &actor) {
    return body.on && actor.on && body.d < actor.d && body.x0 < actor.x1 && actor.x0 < body.x1 && body.y0 < actor.y1 && actor.y0 < body.y1;
}

// A frame's place in the world (under a scene's reference, its world matrix's).
void FrameWorldPlace(CFrame *frame, float *at) {
    if (frame->reference != 0) {
        sceVu0FMATRIX world;

        frame->GetLWMatrix(world);
        at[0] = world[3][0], at[1] = world[3][1], at[2] = world[3][2];
        return;
    }
    at[0] = frame->position[0], at[1] = frame->position[1], at[2] = frame->position[2];
}

// The scene's drawn event actors on this frame's screen (the dungeon draws NPCUnit[i] while npc_draw[i], gameloop.cpp), and the eye.
int SceneActorBoxes(CoverBox *out, float *eye, float *ref) {
    if (BtEventMode == 0 || FloorIntro() || NowCamera__3 == nullptr) {
        return -1;
    }
    NowCamera__3->GetPos(eye);
    NowCamera__3->GetRef(ref);
    int n = 0;

    for (int i = 0; i < 6; i++) {
        if (EdEventInfo.npc_draw[i] != 0 && NPCUnit[i].frame != nullptr) {
            float at[3];

            FrameWorldPlace(NPCUnit[i].frame, at);
            out[n++] = CoverBoxOf(eye, ref, at, kCoverActorRadius, kCoverActorHeight);
        }
    }
    return n;
}
} // namespace

bool SceneHidesBodies() {
    if (BtEventMode != 0 && EdEventInfo.player_draw == 0 && !FloorIntro() && CoopWorldsPartnerStandsInScene() && !CoopMutate("scene_body_drawn")) {
        return true;
    }
    CoverBox actors[6];
    float    eye[4], ref[4];
    const int n = ScopeIsResident() || !CoopWorldsPartnerStandsInScene() || CoopMutate("scene_hidden_drawn") ? -1 : SceneActorBoxes(actors, eye, ref);

    if (n > 0) {
        const CoverBox body = CoverBoxOf(eye, ref, CurBody().pos, kCoverBodyRadius, kCoverBodyHeight);

        for (int i = 0; i < n; i++) {
            if (CoverOver(body, actors[i])) {
                return true;
            }
        }
    }
    return false;
}

// coop-b2catblock: the stand-in in the game's player's place (CoopWorldsEntryStandIn, coop-notoan: her member drawn for the hidden Toan) is
// drawn where the game would draw its player, under its scene's word: B2's cat scene takes Toan out of its shots that look through his spot at
// the cat (player_draw 0); the stand-in stayed drawn, her head before the lens (shot eye 960 15 1010, her place 960 0 978). Body: player_draw;
// shadow: player_shadow_draw too (gameloop.cpp's own reads). DC_COOP_MUTATE=scene_hidden_drawn (twin): drawn in every shot, as before.
bool StandInScene(bool shadow) {
    if (CoopWorldsEntryStandIn() < 0 || CoopMutate("scene_hidden_drawn")) {
        return true; // (option C's swap stand-in is the other player on his own way, not the scene's player)
    }
    return EdEventInfo.player_draw != 0 && (!shadow || EdEventInfo.player_shadow_draw != 0);
}

// coop-b2catblock test hook (DC_COOP_TEST_SCENE_COVER=1): each frame a figure (`who`: a standing body, or the stand-in in the game's player's
// place) is drawn or left out in a scene, its screen box (the frame's own projection, 640x448 pixels, a box 5 around and 16 high) and each
// drawn scene actor's (14 high), with their distances from the eye; covers: drawn, the figure's box over an actor's and nearer.
void SceneCoverTrace(const char *who, const float *at, bool drawn) {
    static const bool trace = TestEnvOn("DC_COOP_TEST_SCENE_COVER");
    CoverBox          actors[6];
    float             eye[4], ref[4];
    const int         n = trace ? SceneActorBoxes(actors, eye, ref) : -1;

    if (n < 0) {
        return;
    }
    const CoverBox body = CoverBoxOf(eye, ref, at, kCoverBodyRadius, kCoverBodyHeight);
    std::string    line;
    int            covers = 0;
    char           part[120];

    for (int i = 0; i < n; i++) {
        const bool over = CoverOver(body, actors[i]);

        covers += drawn && over ? 1 : 0;
        std::snprintf(part, sizeof part, " actor%d [%d %d %d %d] %.0f%s", i, actors[i].x0, actors[i].y0, actors[i].x1, actors[i].y1, actors[i].d, over ? " under" : "");
        line += part;
    }
    std::fprintf(stderr, "scenecover: lt %lld %s drawn %d covers %d his shot %d at (%.0f %.0f %.0f) eye (%.0f %.0f %.0f) body [%d %d %d %d] %.0f%s\n",
                 (long long) NetplayLinkTick(), who, drawn ? 1 : 0, covers, EdEventInfo.player_draw != 0 ? 1 : 0, at[0], at[1], at[2], eye[0], eye[1], eye[2],
                 body.x0, body.y0, body.x1, body.y1, body.d, line.c_str());
}

// The partner's own arrival on the floor: the opening loads the player's from its character's pack in
// dun/d0N/stair_mos (motion 100, coming down the stairs, in motion set 3), and the partner loads its
// own the same way into its arena. Wise Owl Forest has them for Toan, Xiao and Goro; elsewhere, or for
// a member without one, the partner stands.
void LoadArrival() {
    static const char *const kCodes[6] = {"c01", "c04", "c06", "c05", "c10", "c18"};
    constexpr int            kArrivalBytes = 4 * 1024 * 1024;
    COOP_LOCAL_FN(cache) static u_int            *pack = nullptr;
    int                      chara = CurBody().loaded_chara;
    char                     path[64];
    int                      size = 0;

    // Once for the model as loaded: a floor that keeps the partner's model keeps its arrival too, and
    // loading it again would fill the arena. (coop-samecam: once a body, the body in scope's: each walker's own stairs motion)
    static int loaded_used[kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
    static int loaded_chara[kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
    static int loaded_map[kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
    const int  slot = CurSlot();

    if (chara < 0 || chara > 5 || (CurBody().arena.used == loaded_used[slot] && chara == loaded_chara[slot] && selectMapNo == loaded_map[slot])) {
        return;
    }

    std::snprintf(path, sizeof path, "dun/d0%d/stair_mos/%sd0%ds.chr", selectMapNo + 1, kCodes[chara], selectMapNo + 1);

    if (pack == nullptr) {
        pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kArrivalBytes]);
    }

    if (LoadFile2(path, pack, &size, 0) == 0 || size <= 0 || size > kArrivalBytes) {
        return;
    }

    CurBody().chara->LoadPackData2(pack, (char *) "info.cfg", &CurBody().arena, PartnerTextureBlock(), &CurBody().arena, 0);
    loaded_used[slot] = CurBody().arena.used;
    loaded_chara[slot] = chara;
    loaded_map[slot] = selectMapNo;
    std::printf("coop: player %d's arrival %s, %d quadwords\n", coop::BodyPlayerNo().n(), path, CurBody().arena.used);
}

// Where the player is drawn, and its own x and z axes on the ground (x, z), unit long. Under a scene's
// reference that is its frame's world matrix (row 3 the place, rows 0 and 2 the axes); otherwise
// CharaMain.pos and its yaw, as RotMatrixY lays them out. The twin (opening_local) always reads the
// latter, as the opening did before the cave was handled.
void PlayerDrawnPlace(float *place, float *axis_x, float *axis_z) {
    CFrame *frame = CharaMain.frame;

    if (frame != nullptr && frame->reference != 0 && !CoopMutate("opening_local")) {
        sceVu0FMATRIX world;

        frame->GetLWMatrix(world);

        float lx = std::hypot(world[0][0], world[0][2]);
        float lz = std::hypot(world[2][0], world[2][2]);

        if (lx > 0.001f && lz > 0.001f) {
            place[0] = world[3][0];
            place[1] = world[3][1];
            place[2] = world[3][2];
            place[3] = 1.0f;
            axis_x[0] = world[0][0] / lx;
            axis_x[1] = world[0][2] / lx;
            axis_z[0] = world[2][0] / lz;
            axis_z[1] = world[2][2] / lz;
            return;
        }
    }

    sceVu0FVECTOR rotation;

    CharaMain.GetRotation(rotation);
    sceVu0CopyVector(place, CharaMain.pos);
    place[3] = 1.0f;
    axis_x[0] = cosf(rotation[1]);
    axis_x[1] = -sinf(rotation[1]);
    axis_z[0] = sinf(rotation[1]);
    axis_z[1] = cosf(rotation[1]);
}

// coop-entrance (Jep 11-11, playtest item 21, clips62 leave-floor: "Xiao should peek out from behind the log like Toan, she stands
// in front of it"): a floor's walk-in (script 100) stands the lead in its entrance's niche, still (Wise Owl Forest's stairs:
// CharaMain.pos (823 0 975) the whole walk-in), and the arrival motion (100) carries his body out of it. The side table below
// asks where his walk reaches: in the niche nothing does but his front (right n left n behind n front y), so the second walker
// stood 14 before him, out past the log, between him and the camera, through the whole shot. Jep's rule: each entrance has its
// own hand-picked spot for every walker after the lead, picked by its frames (in frame, behind the prop like him, not in the
// prop, not covering him). In the lead's frame: right of him, along his way (+ before him), and her facing turned from his.
// The side table is the fallback for an entrance with no entry. DC_COOP_MUTATE=entrance_table_off (twin): the side table
// everywhere, as before. DC_COOP_TEST_ENTRANCE_SPOT=map:right:along:turn (a probe, picking spots): that spot for walker 2 on map.
// [dungeon][walker - 2]: walkers 2 and 3, picked by frames on each dungeon's floor-1 walk-in (debug\scratch\entrance\spots.png;
// "right" is his right hand, so a lead facing the camera has walker 2 on the screen's left). An along of NaN: no entry.
constexpr float kNoSpot = 1e9f;
const EntranceSpot kEntranceSpots[6][2] = {
    // Divine Beast Cave: a scene's node carries the lead down the stairs. coop-entrance2 (Jep 11-12: "w2 does not show Xiao until
    // frame ~300"; probe e1: drawn throughout, but 7 to his right of his way, in the stairwell's wall, till the stairs' foot): the
    // walkers walk his own way down after him, and stand either side of him at the foot (the side 7 the trail had).
    // Round 6 (Jep 11-12, clip e36: "they now run right on top of each other"; "the LIVE version (v0.1.1) was already fine: Xiao
    // runs down slightly behind and slightly to Toan's right"): v0.1.1's trail exactly, not an own entrance: kTrailTicks 20 behind
    // him, 7 to his right, whoever is first in the order (no option C here). Hips (v0.1.1 replayed, its partner's place alike at
    // every tick sampled): 15-17 apart down the stairs, 7.0 beside him at the stairs' foot from tick 195 (his stop).
    {{7.0f, 0.0f, 0.0f, false, 0.0f}, {-7.0f, 0.0f, 0.0f, false, 0.0f}},
    // Wise Owl Forest: coop-entrance2 (Jep 11-12: "copy the exact spot single-player Xiao enters at"): retail plays the same walk-in
    // for whoever is the player (P2 leading apart: her copy's walk-in as Xiao, c04d02s, from the same niche spot and to the same end
    // as his, 343 ticks), so a walker with its own stairs motion starts at his very place playing its own; an overlap is a delay,
    // never a move (the forest's own step, kForestOrderStep). Where it ends: walker 2 on his right, a little behind; walker 3 behind
    // on his left.
    {{10.0f, -12.0f, 0.0f, true, 0.0f}, {-4.0f, -22.0f, 0.0f, true, 0.0f}},
    // Shipwreck: the lift. His right hand is the hook and its rope: both walkers on his left, on the lift's boards. (Parked.)
    {{-14.0f, 0.0f, 0.0f, false}, {-22.0f, 0.0f, 0.0f, false}},
    // Sun and Moon Temple: coop-entrance2 (Jep 11-12: "she comes out and then seems to stand in front of the wall": her spot was 14
    // beside his way, by the wall): the walkers come out of the door his way, after him, 7 to his side (in his very steps the
    // entrance's camera, straight down the stairs, had him hide her: probe e3), and stand either side of him at the end.
    {{14.0f, 0.0f, 0.0f, true, 7.0f}, {-14.0f, 0.0f, 0.0f, true, -7.0f}},
    // Moon Sea: the pad's hexagon by character instead (MoonSpot); these are the fallback when the pad's frame is missing.
    {{14.0f, 0.0f, 0.0f, false}, {-14.0f, 0.0f, 0.0f, false}},
    // Gallery of Time: the hall, one either side of him.
    {{14.0f, 0.0f, 0.0f, false}, {-14.0f, 0.0f, 0.0f, false}},
};

// coop-desynce (#310/#311's desync E, a v0.3 playtest over a NAT code: a late walker's walk-in began in the lead's very steps on one copy and
// 7 to his right on the other, OUT OF SYNC 60 ticks into it): the probe was this function's lazily made static, and the state set takes
// every function static of this file (snapshot-allow.txt, locals:*coop_camera.cpp*) but not its guard. A copy that had read the table once
// took the sender's never-made probe (map 0, its spot all zeros) and kept its own "made": Divine Beast Cave's walker 2 in the lead's steps on
// that copy alone, at every walk-in till the game closed. The probe is this copy's own switch: out of the state set (snapregions.py now
// refuses any lazily made static carried without its guard). DC_SNAPSHOT_MUTATE=entrance_probe_in_set (twin): back in the set, as before.
EntranceSpot g_entrance_probe;
COOP_LOCAL(g_entrance_probe, "a test probe's spot (DC_COOP_TEST_ENTRANCE_SPOT): this copy's own switch");
int g_entrance_probe_map = 0; // (read at the first use: -1 none)
COOP_LOCAL(g_entrance_probe_map, "a test probe's map (DC_COOP_TEST_ENTRANCE_SPOT): this copy's own switch");
bool g_entrance_probe_read = false;
COOP_LOCAL(g_entrance_probe_read, "whether this copy has read its test probe's switch");

void EntranceProbeRegionsAll(void (*each)(void *at, std::size_t size, void *context), void *context) {
    each(&g_entrance_probe, sizeof g_entrance_probe, context);
    each(&g_entrance_probe_map, sizeof g_entrance_probe_map, context);
}

// coop-desynce test hook (DC_COOP_TEST_ENTRANCE_TABLE_FORGET=a|b: copy A's, the host's, or copy B's, the joiner's): as that copy first goes
// apart after being linked, it forgets its read of the entrance table (its probe never made, as a game that never read it: the reporter's
// friend's copy, which never had a floor opening with a partner beside it), while the other copy keeps its read from the floor's opening.
void EntranceTableForgetForTest() {
    static const bool         a = TestEnvIs("DC_COOP_TEST_ENTRANCE_TABLE_FORGET", "a"), b = TestEnvIs("DC_COOP_TEST_ENTRANCE_TABLE_FORGET", "b");
    COOP_LOCAL_FN(test) static bool linked = false;
    COOP_LOCAL_FN(test) static bool done = false;

    if (done || !(a || b)) {
        return;
    }
    if (!CoopWorldsApart()) {
        linked = linked || NetplayHasPlayer();
        return;
    }
    if (!linked || b != TestJoinerCopy()) {
        return;
    }
    done = true;
    g_entrance_probe = EntranceSpot{};
    g_entrance_probe_map = 0;
    g_entrance_probe_read = false;
    std::fprintf(stderr, "coop: test: copy %s forgot its read of the entrance table, apart at link tick %lld\n", b ? "B" : "A", (long long) NetplayLinkTick());
}

constexpr int kProbeWalker = 2; // a test probe's walker: the second in the walk-in's order (an order place, not a player)

const EntranceSpot *EntranceSpotFor(int map, int walker) {
    if (!g_entrance_probe_read) {
        const char *spec = TestEnv("DC_COOP_TEST_ENTRANCE_SPOT");
        int         m = -1;
        int         own = 0;

        g_entrance_probe_read = true;
        g_entrance_probe_map = -1;
        if (spec != nullptr && std::sscanf(spec, "%d:%f:%f:%f:%d", &m, &g_entrance_probe.right, &g_entrance_probe.along, &g_entrance_probe.turn, &own) >= 4) {
            g_entrance_probe.own = own != 0;
            g_entrance_probe.turn *= PI / 180.0f;
            g_entrance_probe_map = m;
        }
        std::fprintf(stderr, "coop: entrance table: first read on this copy at link tick %lld (map %d walker %d; its probe's map %d)\n",
                     (long long) NetplayLinkTick(), map, walker, g_entrance_probe_map);
    }
    if (map < 0 || map > 5 || walker < 2 || walker > 3) {
        return nullptr;
    }
    if (map == g_entrance_probe_map && walker == kProbeWalker) { // (a test probe's walker)
        return &g_entrance_probe;
    }

    const EntranceSpot *spot = &kEntranceSpots[map][walker - 2];

    return std::isnan(spot->along) ? nullptr : spot;
}

// coop-entrance2 (Jep 11-12, on the entrance spots and the Moon Sea pad). Two rules, both keyed by CHARACTER (Toan 0, Xiao 1,
// Goro 2, Ruby 3, Ungaga 4, Osmond 5), never by player number or arrival order:
// 1. Delays: only players who reach a floor TOGETHER (one starts it, the descend/level-start prompt, and everyone is pulled in on
//    the same tick: one copy, the partner beside the lead from the opening's first tick, StandBesideArrival) get one: each
//    entrance starts its character's delay (index x kEntranceDelayStep, 0.4 s; Osmond +2.0 s) after that shared start, the lead's
//    own too. Players who arrive SEPARATELY (the entrance window's walkers, EntranceWalkStart) get no character delay (rule 3).
// Single player: retail, no delay.
// 3. (Jep 11-12) Separate arrivals within kArrivalWindow of the first (each on its own between-floors screen, the same pick at
//    nearly one time) go by ARRIVAL order, not character: the first's entrance starts as it arrived, the second's kArrivalStep
//    after the first's, the third's 2 x kArrivalStep, ... (EntranceArrivalOffsets); a later arrival's starts as it arrived. Each
//    plays its own entrance and sees the others'.
// 2. Moon Sea's pad (dun/d05, script 100's entrance: the retail beam, event actor 0 = dun/d05/effect/d05taiho.chr playing its
//    motion 2 at the pad's centre, the player shown 100 ticks into it): in a linked session every character has its own spot
//    round the pad, a hexagon (kMoonRadius from the centre, kMoonFirst + index x 60 degrees in the pad's frame), and appears in
//    its own beam (the retail model and motion, one posed per character, EntranceBeamsDraw) at its own time; before it a
//    character is not drawn.
constexpr int   kEntranceDelayStep = 24; // ticks (0.4 s at 60)
// Wise Owl Forest's step (Jep 11-12: "Xiao must start at her normal (retail) start spot, peeking behind the log, playing her own
// motion, with a delay just long enough that she never clips Toan"; the step is per floor). Both stairs motions start at the
// niche's one place; the second's held first frame (its body peeking behind the log, (823 957) for 200 ticks of its motion) is
// where the first's body passes on its way out (5.5 apart at tick 186). Hips from its start on (DC_COOP_TEST_ENTRANCE_BODIES,
// lags 150-300): 200 6.3, 215 7.6, 220 8.2, 225 8.8; so 220, and each one waiting is not drawn (EntranceWaitHidden). Its
// walk-in then ends still peeking (17.9 from him), and the camera's cut at the opening's end hides its step to the table's spot.
// Round 6 (x-entrwin-p2first: Xiao first, Toan 220 after: 5.0 apart; his body walks out of the niche sooner in his motion than hers):
// Toan after Xiao, by step: 260 7.7, 270 9.3, 280 9.7, 300 10.9. One step for any order: 270 (Xiao after Toan at 275: 16.2).
constexpr int   kForestOrderStep = 270;
// Round 7 (Jep 11-12, clip e49: "at the end Xiao pushes Toan aside: awkward"; "the earlier walkers walk FORWARD at the end of their
// walk-in to make room, because up to 5 more players may come behind"): in Wise Owl Forest every walker but the last, its stairs
// motion played out, walks on (its own walk motion, kForwardStep a tick) to a forward end (ForestChooseSpots), the k-th to finish
// to end k, so the niche's one end is free for the next; the last walks on to its own out of the opening's view.
constexpr float kForwardStep = 0.8f;

// coop-entrance10 (Jep 11-12, clip e59: "Toan walking forward clips him into a TREE, and then he turns around at the end, which looks
// odd"): straight on 30 from the niche's end ran into the tree beside it (probe e69: the walk stopped before 20, 3-5 of 8 sides
// clear); the turn-back was only there for the camera. Now the walk-on's end is chosen on the floor, once an opening, from the
// game's own data (both copies alike): by the smallest turn from his facing (0, then 15 each side, to 90) and the shortest way
// (20 to 60), the first end where (a) he walks there (PathClear: the game's MoveCheck, 8 a step), his body has room all round
// at the end (8 sides of 8 clear) and along the way from 10 on (7 of 8 sides of 6), (b) a follow camera behind him (25 back, 13.5
// up, CameraLineClear from his head) has a clear line, so he keeps facing the way he walked, and (c) he ends out of the
// opening's view: 55 degrees or more off its camera's axis, or behind it (probe e67s with e57's view log: his waist left the
// frame at 23 walked straight, 27 to 59 degrees off). Up to six ends, each 10 from the others; the last walker walks to the first,
// the one before to the second (in e71's niche only one lane is clear, -30 to -45 degrees: the ends lie along it, the earlier
// walkers the farther), and no walk passes within 8 of an end an earlier walker stands at (a walker who
// finishes first of two walks to the second). None clear: straight on 30 (said).
struct ForestSpot {
    float end[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float dir = 0.0f;  // the walk's yaw
    float dist = 0.0f;
    int   deg = 0;      // its turn from his facing
    int   room_end = 0; // sides of 8 clear at the end
    int   room_way = 0; // the least along the way from 10 on
    bool  camera = false;
    float off = 0.0f;   // degrees off the opening camera's axis (180: behind it)
};
ForestSpot g_forest_spots[6];
COOP_SHARED(g_forest_spots);
int        g_forest_spot_n = -1; // -1 not chosen this opening
COOP_SHARED(g_forest_spot_n);
int        g_forest_lead_spot = 0; // the lead's (the last walker's: the first end)
COOP_SHARED(g_forest_lead_spot);

int ForestRoom(const float *at, float radius) {
    int room = 0;

    for (int k = 0; k < 8; k++) {
        const float b = k * PI / 4.0f;
        const float out[4] = {at[0] + radius * sinf(b), at[1], at[2] + radius * cosf(b), 1.0f};

        room += PathClear(at, out) ? 1 : 0;
    }
    return room;
}

// The body's clearance at a point: the least, over 8 sides, of how far (to 12, by 1) the game's MoveCheck lets him on from it
// (MoveCheck keeps his own collision radius off a wall or a tree, so this is room beyond his body). For the walk-on's log.
float ForestClearance(const float *at) {
    float least = 12.0f;

    for (int k = 0; k < 8; k++) {
        const float b = k * PI / 4.0f;

        for (int r = 1; r <= 12; r++) {
            const float out[4] = {at[0] + r * sinf(b), at[1], at[2] + r * cosf(b), 1.0f};

            if (!PathClear(at, out)) {
                least = std::min(least, static_cast<float>(r - 1));
                break;
            }
        }
    }
    return least;
}

// How far back (from the camera's own distance, by 2, to 10) a follow eye at angle and up above follow sees him clearly: the
// floor's camera collision (CameraLineClear), as the game's own pull-in sees it.
float ForestCameraBack(const float *follow, float angle, float up, float most) {
    float back = most;

    for (; back > 10.0f; back -= 2.0f) {
        const float eye[4] = {follow[0] + back * sinf(angle), follow[1] + up, follow[2] + back * cosf(angle), 1.0f};

        if (CameraLineClear(follow, eye)) {
            break;
        }
    }
    return back;
}

// The nearest a walk from a to b comes to point c (on the ground).
float ForestPathNear(const float *a, const float *b, const float *c) {
    const float d[2] = {b[0] - a[0], b[2] - a[2]};
    const float l2 = d[0] * d[0] + d[1] * d[1];
    const float u = l2 > 0.0f ? std::clamp(((c[0] - a[0]) * d[0] + (c[2] - a[2]) * d[1]) / l2, 0.0f, 1.0f) : 0.0f;

    return std::hypot(a[0] + u * d[0] - c[0], a[2] + u * d[1] - c[2]);
}

void ForestChooseSpots(const float *start, float face) {
    sceVu0FVECTOR eye = {start[0], start[1], start[2], 1.0f};
    sceVu0FVECTOR ref = {start[0], start[1], start[2] + 1.0f, 1.0f};

    if (NowCamera__3 != nullptr) {
        NowCamera__3->GetPos(eye);
        NowCamera__3->GetRef(ref);
    }
    const float fwd[2] = {ref[0] - eye[0], ref[2] - eye[2]};
    const float fl = std::hypot(fwd[0], fwd[1]);
    // (a follow camera 25 back and 13.5 up, the after-script height, must see him: its eye is set at its clear length, ForestCameraClear)
    const float cam_back = 25.0f;
    const float cam_up = 13.5f;
    static const int kDegs[] = {0, -15, 15, -30, 30, -45, 45, -60, 60, -75, 75, -90, 90};

    g_forest_spot_n = 0;
    for (const int deg : kDegs) {
        for (int dist = 20; dist <= 60 && g_forest_spot_n < 6; dist += 5) {
            ForestSpot s;

            s.dir = face + deg * PI / 180.0f;
            s.dist = static_cast<float>(dist);
            s.deg = deg;
            s.end[0] = start[0] + s.dist * sinf(s.dir);
            s.end[1] = start[1];
            s.end[2] = start[2] + s.dist * cosf(s.dir);
            const bool walk = PathClear(start, s.end);

            s.room_end = ForestRoom(s.end, 8.0f);
            s.room_way = 8;
            for (float along = 10.0f; along < s.dist; along += 8.0f) {
                const float at[4] = {start[0] + along * sinf(s.dir), start[1], start[2] + along * cosf(s.dir), 1.0f};

                s.room_way = std::min(s.room_way, ForestRoom(at, 6.0f));
            }
            const float head[4] = {s.end[0], s.end[1] + 13.0f, s.end[2], 1.0f}; // (the follow point, as the reset sets it)
            const float cam[4] = {s.end[0] - cam_back * sinf(s.dir), s.end[1] + 13.0f + cam_up, s.end[2] - cam_back * cosf(s.dir), 1.0f};

            s.camera = CameraLineClear(head, cam);
            const float v[2] = {s.end[0] - eye[0], s.end[2] - eye[2]};
            const float depth = fl > 0.0f ? (v[0] * fwd[0] + v[1] * fwd[1]) / fl : 0.0f;
            const float side = fl > 0.0f ? (v[0] * fwd[1] - v[1] * fwd[0]) / fl : 0.0f;

            s.off = depth <= 0.0f ? 180.0f : atan2f(std::fabs(side), depth) * 180.0f / PI;
            bool spaced = true;

            // (10 from every end chosen before it, and their walks 8 clear of it: the ends are walked to in the opposite order, the
            // last walker to the first end, so an earlier walker stands at this one while those walk on)
            for (int k = 0; k < g_forest_spot_n; k++) {
                spaced = spaced && std::hypot(s.end[0] - g_forest_spots[k].end[0], s.end[2] - g_forest_spots[k].end[2]) >= 10.0f &&
                         ForestPathNear(start, g_forest_spots[k].end, s.end) >= 8.0f;
            }
            if (walk && s.room_end == 8 && s.room_way >= 7 && s.camera && s.off >= 55.0f && spaced) {
                g_forest_spots[g_forest_spot_n++] = s;
            }
        }
    }
    if (g_forest_spot_n == 0) {
        ForestSpot s;

        s.dir = face;
        s.dist = 30.0f;
        s.end[0] = start[0] + 30.0f * sinf(face);
        s.end[1] = start[1];
        s.end[2] = start[2] + 30.0f * cosf(face);
        s.room_end = ForestRoom(s.end, 8.0f);
        g_forest_spots[g_forest_spot_n++] = s;
        std::fprintf(stderr, "coop: opening: map 1 walk-on: no clear end out of the opening's view: straight on 30\n");
    }
    // pt6-resync test hook (DC_COOP_TEST_SPOT_PADDING=B, one copy): the 3 unused bytes after each end's camera flag hold B. What a copy
    // finds there is no value of the code's: the flag's store carries the bytes beside it from its register (01 e4 14 00 in a pair's
    // dump: the flag, then 3 bytes of what the line test last held), its own on each copy (Jep's playtest 6, split panes).
    if (const int pad = TestEnvInt("DC_COOP_TEST_SPOT_PADDING", -1); pad >= 0) {
        for (int k = 0; k < g_forest_spot_n; k++) {
            unsigned char *flag = reinterpret_cast<unsigned char *>(&g_forest_spots[k].camera);

            std::memset(flag + 1, pad, offsetof(ForestSpot, off) - offsetof(ForestSpot, camera) - 1);
        }
    }
    for (int k = 0; k < g_forest_spot_n; k++) {
        const ForestSpot &s = g_forest_spots[k];

        std::fprintf(stderr, "coop: opening: map 1 walk-on spot %d: %+d degrees from his facing, %.0f on, at (%.0f %.0f): body room %d/8 at the end, %d/8 "
                             "on the way; camera line %s (%.0f back, %.0f up); %.0f degrees off the opening's view\n",
                     k + 1, s.deg, s.dist, s.end[0], s.end[2], s.room_end, s.room_way, s.camera ? "clear" : "blocked", cam_back, cam_up, s.off);
    }
}
bool            g_wait_hidden[2] = {false, false}; // (the lead, the partner: waiting for its start, not drawn; draw only)
COOP_SHARED(g_wait_hidden);
constexpr int   kArrivalWindow = 6;      // rule 3: ticks (0.1 s) after the first arrival
constexpr int   kArrivalStep = 24;       // rule 3: ticks (0.4 s) between entrances by arrival order (the forest's kForestOrderStep)
constexpr float kMoonRadius = 12.0f;     // inside the pad's ring
constexpr float kMoonFirst = 2.0f * PI / 3.0f; // Toan's spot: the pad's far side from the entrance camera (-66 25 45 of the pad)
constexpr int   kMoonMap = 4;

const char *EntranceCharaName(int chara) {
    static const char *const kNames[6] = {"Toan", "Xiao", "Goro", "Ruby", "Ungaga", "Osmond"};

    return chara >= 0 && chara < 6 ? kNames[chara] : "none";
}

int EntranceCharaDelay(int chara) {
    return chara >= 0 && chara < 6 ? chara * kEntranceDelayStep : 0;
}

// coop-entrance2 round 3 (Jep 11-12: "one cutscene that always plays the same way"): players together are ordered by the fixed list
// Toan, Xiao, Goro, Ruby, Ungaga, Osmond; the first present starts at 0 and each next present one kEntranceDelayStep after the one
// before (Xiao, Goro, Ruby together: 0, 24, 48; Toan, when there, always 0). Each still at its own spot. out[i] for charas[i];
// a tie (one character twice) by its place in the list.
// The order's step on this floor (the forest's own, kForestOrderStep; rule 3's arrivals too).
int EntranceOrderStep(int fallback) {
    return selectMapNo == 1 ? kForestOrderStep : fallback;
}

void EntranceOrderOffsets(const int *charas, int n, int *out) {
    for (int i = 0; i < n; i++) {
        int rank = 0;

        for (int j = 0; j < n; j++) {
            rank += j != i && (charas[j] < charas[i] || (charas[j] == charas[i] && j < i));
        }
        out[i] = rank * EntranceOrderStep(kEntranceDelayStep);
    }
}

// Rule 3: in[i].start the tick arrival i's walk-in began (one clock), -1 none; out[i] its entrance start after the first's, -1 none.
void EntranceArrivalOffsets(const EntranceArrival *in, int n, int *out) {
    int first = -1;

    for (int i = 0; i < n; i++) {
        if (in[i].start >= 0 && (first < 0 || in[i].start < in[first].start || (in[i].start == in[first].start && in[i].player < in[first].player))) {
            first = i;
        }
    }
    for (int i = 0; i < n; i++) {
        out[i] = -1;
        if (first < 0 || in[i].start < 0) {
            continue;
        }
        const int after = in[i].start - in[first].start;

        if (after > kArrivalWindow) {
            out[i] = after;
            continue;
        }
        int rank = 0; // arrivals within the window before this one (a tie: the lower player number first)

        for (int j = 0; j < n; j++) {
            rank += j != i && in[j].start >= 0 && in[j].start - in[first].start <= kArrivalWindow &&
                    (in[j].start < in[i].start || (in[j].start == in[i].start && in[j].player < in[i].player));
        }
        out[i] = rank * EntranceOrderStep(kArrivalStep);
    }
}

// cand1112c: a window walker's entrance start after the lead's (EntranceWalkStart): the lead the window named comes first on a tie
// in ticks (x-entrance-forest-window: player 1 walked in 0 ticks after player 2, who led by 1 ms, and the tie went to the lower
// player number: the walker's entrance began with the lead's, 0.0 apart); a gap below 0 (the walker's clock a tick ahead) is 0.
// coop-lintdown (Jep 11-23, same rules for everyone): the lead is the one the window named (the catch-up's source), any player 1-6; it
// was "the other of two" (a walker 3's lead player 0; the offsets the same, the lead first on a tie either way).
int EntranceWalkerOffset(int player, int lead, int gap) {
    const int             after = gap > 0 ? gap : player < lead ? 1 : 0;
    const EntranceArrival arrivals[2] = {{lead, 0}, {player, after}};
    int                   at[2] = {0, -1};

    EntranceArrivalOffsets(arrivals, 2, at);
    return at[1];
}

// A character's offset among the players on this floor's opening together (the lead and the partner: the two there are).
int EntranceTogetherOffset(int chara) {
    const int present[2] = {EntranceLeadChara(), CurBodyLoaded() ? CurBody().loaded_chara : -1};
    const int n = present[1] >= 0 ? 2 : 1;
    int       out[2] = {0, 0};

    EntranceOrderOffsets(present, n, out);
    for (int i = 0; i < n; i++) {
        if (present[i] == chara) {
            return out[i];
        }
    }
    return 0;
}

bool MoonEntrance() {
    return selectMapNo == kMoonMap && Enabled() && NetplayHasPlayer() && mode == GAME_MODE_DUNGEON && NowDngMap != nullptr;
}

// The pad's frame (the script's world coordinates: _SET_WORLD_COORD from the map part in_2): its place and yaw. False if none.
bool MoonPad(float *centre, float *yaw) {
    static char name[] = "in_2";
    CFrame     *pad = NowDngMap != nullptr ? NowDngMap->GetFrameSearch(name) : nullptr;

    if (pad == nullptr) {
        return false;
    }
    sceVu0FMATRIX world;

    pad->GetLWMatrix(world);
    centre[0] = world[3][0];
    centre[1] = world[3][1];
    centre[2] = world[3][2];
    centre[3] = 1.0f;
    *yaw = atan2f(world[2][0], world[2][2]);
    return true;
}

// A character's spot round a pad at centre turned pad_yaw (place, w 1).
void MoonSpotAt(int chara, const float *centre, float pad_yaw, float *place) {
    const float angle = kMoonFirst + chara * (PI / 3.0f);
    const float lx = kMoonRadius * sinf(angle); // in the pad's frame (x right, z ahead), as retail's (0 -1 0.1) for the player
    const float lz = kMoonRadius * cosf(angle);

    place[0] = centre[0] + lx * cosf(pad_yaw) + lz * sinf(pad_yaw);
    place[1] = centre[1] - 1.0f;
    place[2] = centre[2] - lx * sinf(pad_yaw) + lz * cosf(pad_yaw);
    place[3] = 1.0f;
}

// A character's spot round the floor's pad and the way it faces (the pad's, as retail's _SET_NPC_ROT(-1, 0 0 0)).
bool MoonSpot(int chara, float *place, float *yaw) {
    float centre[4];
    float pad_yaw = 0.0f;

    if (chara < 0 || chara > 5 || !MoonPad(centre, &pad_yaw)) {
        return false;
    }
    MoonSpotAt(chara, centre, pad_yaw, place);
    *yaw = pad_yaw;
    return true;
}

namespace {

// The Moon Sea entrance's clock, on each copy: ticks since the retail beam (event actor 0's motion 2) began, read from that
// actor's own motion time while it plays (game state, the same on both copies once merged), counted on after it holds on its
// last frame; -1 before it. reveal: the clock when the script showed the player (_NPC_DRAW(1, -1)), -1 till then.
struct MoonClock {
    int  key = -1000; // the floor (FloorKey) this clock is for
    int  clock = -1;
    int  reveal = -1;
    int  length = 0;  // the beam motion's length in ticks
} g_moon;
COOP_SHARED(g_moon);

// Rule 1: this floor's opening began with the partner beside the lead on this copy (both pulled in on one tick), floor key.
int g_together = -1000;
COOP_SHARED(g_together);

// coop-entrance2 round 3, option C (Jep 11-12): together on a way the script walks the game's player along (the Temple, the cave), when
// the partner's character comes first in the order, she plays the scripted walk-in (on his live way, the first at 0) and the
// game's player is drawn as a stand-in of his member on that way his offset behind (the game's player itself not drawn, as a
// scene's stand-in hides it): draw only, his place and control untouched (the handover of coop-sceneowner, as the screen has it).
struct SwapStandIn {
    bool  on = false;
    int   chara = -1;
    float place[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float yaw = 0.0f;
    int   motion = 0;
    int   flags = 0;
    bool  waiting = false; // (at his way's first sample till his offset has passed: not drawn, EntranceSwapStandInWaiting)
} g_swap_stand_in;
COOP_SHARED(g_swap_stand_in);

// coop-entrance2 round 3, the forest's end (Jep 11-12, option A: "her own walk-in curved over its last ~0.5 s to end beside Toan, no
// hop"): her stairs motion carries her body from the niche as his carries his (the same walk-in, the same end), so over its last
// kForestCurve ticks her frame slides by the end spot's offset (the table's, beside him) and she ends there; an opening that ends
// first leaves her motion playing to its end (no hop to the spot), then she stands where her body is. Judged on frames (Jep's
// condition: only if smooth): NOT the default. The opening ends on a camera cut to behind him, so the hop happens across the cut
// and is not seen, while the curve's last ticks play off the new view and she pops in beside him ~20 frames later (spots2's
// forest A-vs-hop rows). DC_COOP_MUTATE=forest_curve: the curve, for the comparison.
// coop-entrance2 round 6 (Jep 11-12, clip e36: "the opening ends too early, when Toan's walk-in finishes instead of Xiao's"): the
// opening now lasts till the last walker's motion ends, so the curve plays inside it: the default for a partner that walks in last
// (DC_COOP_MUTATE=forest_hop: her hop at the end, as round 5), over kForestCurve ticks (DC_COOP_TEST_FOREST_CURVE=N, a probe).
int ForestCurveTicks() {
    static const int ticks = [] {

        return 100; // (probe e41: 30 1.9, 60 5.9, 100 8.2 apart at the nearest)
    }();

    return ticks;
}
struct ForestTail {
    bool  on = false;  // her motion plays on past the opening's end
    float niche[3] = {};
    float side[2] = {}; // the end spot's offset in his frame there
    float yaw = 0.0f;
} g_forest_tail;

// The curve's share at her motion's time now: 0 till its last kForestCurve ticks, then up to 1 (smooth); 2 once it has ended.
float ForestCurve(CCharacter *her) {
    int                   index = -1;
    const tagMOTION_TYPE *m = her != nullptr && her->motion_no == 100 ? her->GetMotionParam(100, &index, nullptr, nullptr, nullptr) : nullptr;

    if (m == nullptr || m->motion_info == nullptr || index < 0) {
        return 2.0f;
    }
    const MOTION_INFO &info = m->motion_info[index];
    const float        speed = info.speed > 0.0f ? info.speed : 1.0f;
    const float        left = (info.end - 1 - m->state.time) / speed; // ticks to its last frame
    if (left <= 0.5f || her->motion_state == 3) {
        return 2.0f;
    }
    const float u = std::clamp(1.0f - left / (float) ForestCurveTicks(), 0.0f, 1.0f);

    return u * u * (3.0f - 2.0f * u);
}

} // namespace

const float *ArrivalRecordEnd(); // (below: the walk-in record's end and the facing there)
float        ArrivalRecordEndYaw();

bool ForestTailOn() {
    return g_forest_tail.on;
}

namespace {

constexpr int kMoonAfter = 400; // the clock runs this long past the script's end (the last delayed beam), then stops

// The beam actor's motion 2 (index, start frame, speed), nullptr when actor 0 is not the beam.
tagMOTION_TYPE *BeamMotion(CCharacter *beam, int *index) {
    if (beam == nullptr || beam->frame == nullptr || beam->motion_no != 2) {
        return nullptr;
    }
    tagMOTION_TYPE *motion = beam->GetMotionParam(2, index, nullptr, nullptr, nullptr);

    return motion != nullptr && motion->motion_info != nullptr && *index >= 0 ? motion : nullptr;
}

} // namespace

int MoonEntranceClock() {
    return g_moon.key == (UserStatus != nullptr ? selectMapNo * 256 + UserStatus->cur_floor : -1000) ? g_moon.clock : -1;
}

#include "coop/coop_camera_entrance.ipp" // (the Moon and Forest entrances, standing beside at an arrival)
#include "coop/coop_camera_steer.ipp" // (the camera object, steering and turning)
#include "coop/coop_camera_arrival.ipp" // (the arrival record and walk)
#include "coop/coop_camera_formation.ipp" // (the seat formation and the Moon seats)
}
