#include "coop/game_ns.hpp"
#include "coop/coop_steps.hpp" // coop-v04-landreds: the return's member step (ReturnStandSpent)
#include "coop/coop.hpp"
#include "coop/coop_actor.hpp" // coop-playfix: whose screen this is (ActorLocalIndex); coop-localmenu: the in-menu bits
#include "coop/coop_worlds.hpp" // coop-worlds
#include "coop/coop_camera.hpp" // coop-onepath S6: BesidePlayer
#include "coop/coop_town.hpp"
#include "coop/coop_townmenu.hpp"
#include "coop/coop_inventory.hpp" // coop-bagapart: BagScreenTrace
#include "coop/coop_message.hpp"   // coop-closetglow: whose the system message is
#include "coop/coop_audio.hpp"     // coop-pt1106-batch: her talk's menu sounds are hers
#include "runscript.hpp" // coop-pt1106-batch: ScriptExtCalls (the event points test hook)
#include "sysmes.hpp" // coop-town: the help bar's trace
#include "coop/coop_georama.hpp" // coop-town: her own Georama
#include "coop/netplay.hpp"
#include "coop/netplay_session.hpp" // coop-townapart: a dropped link is no wait to join
#include "coop/netplay_test.hpp" // coop-localfix: NetplayMutated
#include "gfx/gfx.hpp"               // coop-mayorhouse: his talk window drawn out of sight

#include <libvu0.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <new>
#include <optional>
#include <string>
#include <utility>
#include <limits> // coop-georamavillagers
#include <vector> // coop-wave2: a talking villager's frames saved for a draw

#include "btitem.hpp"
#include "clsmes.hpp" // coop-mayorhouse: the talk window's place (DC_COOP_TEST_TALK_RECT)
#include "dialog/framework.hpp" // coop-pt1111e: each talker's dialog session (TalkSwap)
#include "dialog/npc.hpp"       // coop-pt1111e: and its window
#include "coop/netplay_cmd.hpp" // coop-pt1111e: kCmdDialogPick
#include "camerafollow.hpp"
#include "character.hpp"
#include "cloth.hpp" // coop-gorofish: the fishing body's cloth (its test line)
#include "gameutil.hpp" // coop-wave2: SetMotionEX (a talking villager posed for a draw)
#include "collision.hpp"
#include "dataalloc.hpp"
#include "dataread.hpp"
#include "dataset.hpp" // WorkBuffer (WorkBuffer__2 at 6ec3b808 was its alias)
#include "dun/gameloop.hpp"
#include "ebattle.hpp"
#include "gamepad.hpp" // coop-localfix: the door trace
#include "edit.hpp"
#include "platform/config.hpp" // coop-drawwrite: ConfigDetailDistance
#include "boxvu0.hpp"
#include "editground.hpp"
#include "editarea.hpp" // coop-areaclip: the areas' boxes (test line)
#include "editloop.hpp"
#include "editloop3.hpp" // EdLimitShadowLight; coop-closet: EdGetEvent
#include "edit_in.hpp"   // coop-closet: EdInInfo, the room's event points
#include "editmapscript.hpp"
#include "fishing.hpp" // coop-xiaofish: FishingPickUpPoly (her walk with the rod)
#include "frame.hpp"
#include "frameattr.hpp"
#include "main.hpp"
#include "mapparts.hpp"
#include "mglib.hpp"
#include "common.h" // coop-housefade: GS_Y_OFFSET
#include "render/gs_state.hpp"
#include "npcharacter.hpp" // coop-menuanim: the villagers' trace
#include "objanime.hpp"    // coop-menuanim: and the map's object animations
#include "texture.hpp"
#include "mdt.hpp"               // coop-villagerinvis: MDT_HEADER (a villager's models in its pack)
#include "data/data_read.hpp"     // coop-villagerinvis: DataFileSize
#include "framevu1.hpp"           // coop-villagerinvis: a villager's frames and their models (the mesh trace)
#include "coop/coop_faces.hpp" // coop-faces
#include "textureanime.hpp"
#include "savedata.hpp"
#include "dngstatusdata.hpp"
#include "userstatus.hpp"

#include "coop/coop_camera.hpp" // coop-drawrng: DrawRngEnter/Leave
#include "coop/coop_fishbody.hpp" // coop-xiaofish: a fisher drawn as their own member
#include "coop/coop_core.hpp"
#include "coop/coop_animload.hpp" // anim-next
#include "coop/coop_party.hpp"
#include "coop/coop_members.hpp" // coop-memberstage4: Member
#include "coop/coop_prompt.hpp" // coop-p1body: g_member_of (the game's player's kept member)
#include "coop/coop_combat.hpp"
#include "coop/coop_wheel.hpp"
#include "coop/coop_spawn.hpp"
#include "coop/coop_interact.hpp" // coop-doorprompt: the picker at the cave door
#include "coop/coop_menu.hpp"     // coop-roomevent: MenuSwapBag
#include "coop/coop_move.hpp"     // coop-onemove: EdRunSpeed, each walker's tuning
#include "gamepad.hpp"       // coop-roomevent: PadUpdateFrom
#include "mathutil.hpp"           // coop-doorfix: AngleInterpolate
#include "menu_draw.hpp"          // coop-doorfix: set2DSpriteC4 (the user's fade)
#include "rect.hpp"
#include "snd.hpp"                // coop-doorfix: SndSePlay
#include "coop/coop_audio.hpp"     // coop-doorfix: SoundOwner
#include "coop/coop_present.hpp"   // coop-townchest: whose her box's message and sound are
#include "menu_save.hpp"          // coop-townchest: TransWepNo, GetAddAttachItem
#include "sound_effect.h"         // coop-townchest: SE_BOX_OPEN
#include "coop/coop_state.hpp"
#include "coop/coop_transitions.hpp" // coop-door3: CoopHouseDoorFadeFrames



namespace dc::game {
extern sceVu0FVECTOR camera_pos; // coop-herscreen: the sound listener (snd.cpp)
extern sceVu0FVECTOR camera_dir;
extern sceVu0FVECTOR fix_camera_pos; // coop-housecam2: retail's camera spot out of the last door taken (editloop.cpp)
} // namespace dc::game

namespace dc::game {
int keyCtrl(float x, float y, MOTION_INFO *motion);
extern int start_event_no; // editloop.cpp: the town's queued map event (DC_COOP_TEST_START_TRACE)
extern const std::array<const char *, 6> charaNameTbl; // btitem.cpp: each member's .chr pack
void EdGetFadeColor(float *colour); // editloop3: the editor fade (coop-roomevent)
extern s32 gameTask; // dun/gameloop.cpp (coop-localfix: CoopTownStep)
extern float RandTbl[64];  // clsmes.cpp (v03pt2 item 5: a talk's bubble wobble, each slot's own)
extern float RandTbl2[64];
extern s32 mode;      // main.cpp (coop-doorfix: the cave door's acts are the town's)
extern int chara_mode; // ebattle.cpp (coop-doorfix: EdMoveChara keeps off an act's motion)
extern float camera_near_dist; // ebattle.cpp (coop-housecam)
extern float camera_far_dist;  // ebattle.cpp (coop-housecam)
extern int SystemMesNo;        // sysmes.cpp
struct EdCameraWallInfo {      // ebattle.cpp (coop-housecam: EdMoveChara's camera walls, run on her camera too)
    int left_clear;
    int right_clear;
    int keep_distance;
    int turned;
};
void EdCameraWalls(CCameraFollow *camera, CEditGround *ground, int shallow, int fishing, int turn_at_once, EdCameraWallInfo *info);
// ebattle.cpp (coop-herswing): EdMoveChara's swing round behind its character, run on her camera too
void EdCameraSwingBehind(CCameraFollow *camera, float facing, int pressed, int left_clear, int right_clear, int *count);
} // namespace dc::game
namespace dc::render {
unsigned long PortTextureMisses(); // render/texture_registry.hpp (coop-localfix: her model's draw misses)
bool          PortKeyLive(unsigned key); // (rejointex: her blocks' keys bound in a test frame)
} // namespace dc::render

void CoopTownBodiesGroundLight(); // coop-bodylight (below, global)

static void SeatPlaceRound(int player, const char *why); // coop-stayer36 (below: a free spot round Toan, every body's rule)

namespace coop {

namespace {

// How far beside Toan the partner starts.
constexpr float kTownSpawn = 14.0f;
// How far it may fall below the last ground it stood on, and how long it may go without a floor
// under it, before it is rescued (it roams freely otherwise).
constexpr float kTownFall = 300.0f;
constexpr int   kTownAirborneTicks = 120;
constexpr int   kTownRescueAgain = 300; // ticks after a rescue in which the next one goes beside Toan (a fall takes about 77)

struct Town {
    CCharacter    *body = nullptr;
    CTexAnimeData *anime = nullptr;
    int            loaded = -1;
    int            map = -1;
    bool           visible = false;
    int            motion = -1;
    float          propeller = 0.0f; // Osmond's propeller's turn (SpinPropeller)
    sceVu0FVECTOR  pos = {0.0f, 0.0f, 0.0f, 1.0f};
    sceVu0FVECTOR  velocity = {0.0f, 0.0f, 0.0f, 0.0f};
    int            shadows = 0; // shadows drawn since the last debug line
    int            shadow_alpha = 0;      // the last shadow's blend (MGEndDrawShadow)
    float          shadow_light_y = 0.0f; // the light's [1][0] it was drawn under
    float          scene_light_y = 0.0f;  // and the scene's, before EdLimitShadowLight
    int            airborne = 0;     // ticks without a floor under it
    int            rescued = 0;      // ticks left in which another rescue goes beside Toan, not to its last ground (kTownRescueAgain)
    bool           has_ground = false;
    sceVu0FVECTOR  ground = {0.0f, 0.0f, 0.0f, 1.0f}; // the last ground it stood on
    bool           high_camera = false; // standing on a high-camera floor (EdMoveChara's shallow)
    bool           stood = false;       // coop-nopush: her last step stood her by Toan, so her body walls his walk
    // coop-six5 (indoor seats): every walker's own side of a door (R3 S7b: player 2's too) and every walker's room camera's marker
    // and its hold (coop-samerules: hers too, no longer g_indoor's), as the whole group goes in and out together.
    bool           indoor = false;
    int            marker = -1;
    int            marker_hold = 0;
    // coop-walls6b: its place and facing came from the host's state set (CoopTownSyncApply's seats) before this copy had its model: its first
    // load keeps them (TownLoad), as a reload in place does
    bool           place_given = false;
    float          given_yaw = 0.0f;
    // R3 S7b (Jep): every walker's town exits (player 2's alone were g_partner_ground_kind/event): the ground kind under it as it last
    // landed, and the event of a polygon it stepped onto (taken once, CoopTownWalkerGroundEvent)
    int            ground_kind = 0;
    int            ground_event = 0;
    // coop-soakfix3: its stand waits for the town event's end (kSpawnAfterEvent; every copy alike). R3 S7b: the walker's own (it was
    // g_stand_after_event, player 2's: only her merge's stand sets it yet, PlaceAfterLoad's `hers`)
    bool           stand_after_event = false;
    // coop-townlook (Jep 12-05: "P2 can't enter first person in town"): retail's first-person look (EdMoveChara's viewMode, its R2), every
    // walker's own: on, its R2 down last step (the press's edge), and its eye's angles (viewAngleH/V); stepped on every copy from its pad
    int            view = 0;
    bool           view_r2 = false;
    float          view_h = 0.0f;
    float          view_v = 0.0f;
    // coop-soak3seed4: the town its look went on in (MapNo then), agreed as the look is: a new town starts out of it. (Its body's own `map` is
    // this copy's load's: a joiner loads the body afresh after the state set, which reset the look the set gave it on that copy alone.)
    int            view_map = -1;
};

// coop-six wave 5 (N1): a town walker per body slot (as g_bodies), CurTown() the one of the body in scope: slot 1 (her town body) outside
// any BodyScope, as before; players 3-6's (test seats) in theirs.
using TownWalker = Town; // (a name of its own: coop::Town is another)
Town  g_towns[coop::kMaxPlayers];
COOP_CARRIED(g_towns, "town place", "of each seat's record: its place, step, facing, fall, last ground, exits, side of a door, marker, motion, standing and shown (TownSync seats); its loaded model, body and draw state are each copy's own");
// coop-statics: what a walker's next step (TownBodyMove, CoopTownFishWalk) reads of the last one (the floor it landed on, whose lean slows the
// step, its fishing walk's fall, its walk's mode) is play state. It was the fishing walk's own statics, which no joiner, merge or resync got:
// one who joined with a fisher standing on the bank's slope stepped them at full pace there. DC_COOP_MUTATE=fishstep_own (twin): this copy's
// own, as before. root1 step 10: every walker's (players 2-6), retail's walk reads them (EdWalkPace, EdWalkFall).
struct WalkStepLast {
    std::int32_t landed;
    float        normal[4]; // (as MoveCheck left it: retail keeps it in CMainChara::move_info, a sceVu0FVECTOR)
    float        fall;      // (the fishing walk's: retail's is CObject's velocity, which her fishing walk never sets)
    std::int32_t mode;      // (DC_COOP_MUTATE=walk_mode_shared, the twin's: its mode here, as root1 step 10 had it; g_walk_modes below)
};
WalkStepLast g_walk_steps[coop::kMaxPlayers] = {};
COOP_SHARED(g_walk_steps);
// coop-v04-walksteps: each walker's chara_mode (EdWalkFall: 2 landing, 4 in the air; its walk's motion waits on them) is its body's
// motion gate, and its landing ends by its body's motion (motion_state 3: the motion at its end). A walker's body is each copy's own (a
// joiner loads it afresh after the state set, a stayer's skin becomes it), so the copies' bodies end a motion on ticks of their own: in
// g_walk_steps (shared) the mode parted the sums after a merge (11 merge rows: mode 0 on one copy, 2 on the other). It steers only
// which motion this copy's body plays, so it is this copy's own. DC_COOP_MUTATE=walk_mode_shared (twin): g_walk_steps' mode, as before.
int g_walk_modes[coop::kMaxPlayers] = {}; // role: by_number
COOP_LOCAL(g_walk_modes, "this copy's drawing: which motion its own walker body plays, ended by that body's own motion (presentation)");
// The walker in scope's mode: this copy's own, or (the twin's) the shared one given. Its body's motion alone reads it.
static int &WalkerMode(int *shared) {
    return shared != nullptr ? *shared : g_walk_modes[coop::CurSlot()];
}
// A walker's mode forgotten with its body's walk (slot < 0: every walker's).
static void WalkerModesForget(int slot) {
    if (slot < 0) {
        std::fill(std::begin(g_walk_modes), std::end(g_walk_modes), 0);
    } else {
        g_walk_modes[slot] = 0;
    }
}
// coop-statics: whether each player's Cross was down on the step before, for a room's or the town's event (CoopTownHerRoomEvent) and a room's
// door (RoomDoorPress). They were those functions' own statics: one who joined with a player's Cross held read a fresh press the others'
// copies never had, and started the event or the door there alone. DC_COOP_MUTATE=cross_edges_own (twin, CoopTownSnapshotApplied): none taken.
bool g_event_cross_was[coop::kMaxPlayers] = {};
COOP_SHARED(g_event_cross_was);
bool g_room_door_cross_was[coop::kMaxPlayers] = {};
COOP_SHARED(g_room_door_cross_was);
int   g_town_draws[coop::kMaxPlayers] = {}; // coop-samerules (TownTrace): frames each town body was drawn on this copy since its last trace
COOP_LOCAL(g_town_draws, "this copy's log lines");
Town &CurTown() {
    return g_towns[coop::CurSlot()];
}
// coop-onemove: the run tuning of the walker whose record this is (g_towns[slot]: player slot + 1).
static float WalkerRunScale(const Town &town) {
    const int slot = static_cast<int>(&town - g_towns);

    for (const coop::PlayerNum walker : coop::Players()) {
        if (walker.slot() == slot) {
            return coop::MoveRunScale(walker);
        }
    }
    return coop::MoveRunScale(coop::kHost);
}
int  g_town_warp_ticks = 0; // TownWarpForTest's count, from the partner's last (re)load

// coop-inbuild: the partner inside a building. Whether this tick's step is indoors and whether her last step was (a
// change of side places her afresh, and her camera), the room's parts her walk collides with and its own camera, and
// her camera's marker among the room's fixed cameras, held as SetCameraPos holds Toan's (20 ticks before it changes).
struct Indoor {
    bool           on = false;
    CMapParts     *parts = nullptr;
    int            parts_count = 0;
    CCameraFollow *room = nullptr;
    bool           markers = false;
    int            ticks = 0; // her steps out of the room's events since she was placed in it (the tests' door warp)
    float          stick[2] = {}; // her stick at her last step (DC_COOP_DEBUG)
    int            mode = 0;      // the room's mode this tick (DC_COOP_DEBUG)
    long long      walked = -100; // coop-mayorhide: the link tick the room last stepped in walk mode
};

Indoor g_indoor;
COOP_CARRIED(g_indoor, "town place", "of the room record (R3 S7b: her side of the door is her walker's Town::indoor now); the room camera pointer and the debug counts are each copy's own");

// coop-six5 (indoor seats): whether the body in scope last stepped indoors (Town::indoor). R3 S7b (Jep): every walker's own, player 2's
// too (hers was g_indoor.was, a second copy of it that a seat's step, a stand's load or a state set's seat could leave behind).
static bool BodyIndoors() {
    return CurTown().indoor;
}
// coop-stayer36: and set, the body in scope's side of the door
static void SetBodyIndoors(bool indoor) {
    CurTown().indoor = indoor;
}
static bool g_room_shown_before = false; // coop-housefade: she was shown in the room at the step before this one
COOP_LOCAL(g_room_shown_before, "this copy's drawing: what it drew and how (presentation)");

// Whether this copy's town partner is apart from it: the worlds apart, not her own merge's (coop-localfix2). coop-six6 (sixint round 9, the
// door-follow test's player 3 at another place on its own copy, 3 runs in 6 once main's shorter input delay put the catch-up's snapshot on
// the tick of the host's stand word for it): nor a star joiner replaying its group's ticks from the group's state set. On the joiner the
// worlds' merge runs in the netplay tick, after the room's step of the snapshot's first tick, so that step played her as apart: not shown,
// and the stand's free spot round Toan (SeatPlaceRound), on that same tick, skipped her and took the spot she stands on, on that copy alone.
// The state set is the group's, with her in it, so the replay plays her as the group does (as the dungeon partner's step, NetplayStarReplaying
// in coop_core).
// R1 (Jep 11-27): the joiner's worlds merge at the group's state set's apply now (CoopWorldsJoinedGroupApplied): not apart. Its one twin
// there, DC_COOP_MUTATE=star_replay_partner_apart (this read's star_replay_town_apart was the same switch: gone).
static bool PartnerApart() {
    return CoopWorldsPairApart() && !NetplayStayerMerge();
}

// coop-townghost: whether the game's player (Chara) is anyone here. Player 1 gone by a door, a map or the cave, players 2-6 play on linked in
// the town and his body stands where he left it. It was put out of sight alone: still a wall, still a player out of any menu (the town never
// stood with every other player in one, a story start asked him), still one a villager stops for. By the group's schedule (the same on every copy, in a
// joiner's replay too), never by what this copy draws. DC_COOP_MUTATE=left_player_stands (twin): always somebody, as before.
static bool GamePlayerHere() {
    return PartnerApart() || NetplayGroupResident() == 0 || Mutated("left_player_stands");
}

// coop-roomevent: her room event (CoopTownHerRoomEvent, below).
struct RoomEvent {
    bool           on = false; // her event runs (from its start to the room's tick it ends on)
    int            event = -1;
    long long      tick = 0; // the link tick it started on
    CCharacter    *main = nullptr; // the event's main character and its texture animation before hers (Toan's)
    CTexAnimeData *anime = nullptr;
    int            anime_count = 0;
    CGamePad       pad{};
    int            player = 0;     // coop-small2: the player (1 up) whose pad and Cross started it; its script's menus and sounds are theirs
    bool           pad_in = false; // her pad and bag the game's (StepIn to StepOut)
    bool           bag_in = false;
    const void    *program = nullptr; // the room's script, as the room's walk last gave it (her mark's test)
    int            frames_hidden = 0; // his copy: frames its pictures were drawn out of sight
    long long      pressed = -1;      // the link tick her Cross last started a room event on (the test's frames)
    const char    *view = "none";     // the camera this copy last drew the room from while it ran (the test's lines)
    unsigned       motions_said = 0;  // coop-xiaopose: Toan's motions (by number, under 32) her body was asked for, said once
    int            villager = -1;     // coop-hertalk: the villager her Cross talks to (its talk set up), -1 for a room event
    int            talk_frames_hidden = 0; // his copy: frames her talk's window was drawn out of sight
    float          toan_from[3] = {};      // coop-hertalk: where Toan stood as her talk began, and the farthest he walked from it
    float          toan_far = 0.0f;
    long long      talk_tick = -1;         // coop-hertalk: the link tick her talk began on
    bool           his_talk_placed = false; // coop-talks2 test hook: Toan put before the villager (DC_COOP_TEST_HIS_TALK)
    long long      ended = -1;              // coop-joinfix: the link tick her last event or talk ended on
    bool           held_up = false;         // coop-closetitem: the script's last motion for her was Toan's item held up (6)
    float          cam_angle_from = 0.0f;   // opt8: her camera's angle as her talk began
};

// coop-six5 (N2): each talker's room event and talk start (index p-1; [1] player 2's, the g_room_event before), and the talker whose
// record the code reads as g_room_event now: one in scope (TalkerFor: a talker's Cross, its talk's step and end, the live event's
// hooks), else player 2's. The live event (the town's one script engine: a board's) is one talker's at a time (g_live_talker); every
// talker's talk runs from its own slot beside it (g_talks). DC_COOP_MUTATE=talk_partner_only (twin): player 2 alone, as before.
RoomEvent g_room_events[coop::kMaxPlayers];
int       g_talker_scope = 0;
int       g_live_talker = 0; // the talker whose event the town's script engine runs now (0 none)

// R3 S7b item 4 (Jep 11-28): outside a talker scope still player 2 (the record's default), said by the scope lint where it is read.
__attribute__((noinline)) int Talker() {
    if (g_talker_scope == 0) {
        coop::SayUnscopedTalker("talker", __builtin_return_address(0));
        return 2; // (the default talker, until R3 S7b item 4 folds the reads the lint names)
    }
    return g_talker_scope;
}

// R3 S7a (Jep): the player a town test hook moves or reads (its walk, its box, its talk spot, its trace): DC_COOP_TEST_HOOK_PLAYER, else
// the test's joiner at its seat (TestJoinerPlayer: player 2, or --seat N's), whom the hooks were written for. coop-onepath S6: it was the
// pair partner (a link's word), the same player in every row: a test names its player, never by the link it came by.
static int HookPlayer() {
    static const int named = TestEnvPlayer("DC_COOP_TEST_HOOK_PLAYER", 0);

    return named >= 1 && named <= coop::kMaxPlayers ? named : TestJoinerPlayer();
}

// R3 S7b item 4 (Jep 11-28): the live event's talker, 0 with none: no default. Each reader says what "no live event" means (nothing of a
// talker's runs, the game pad's player), where it took player 2's record before (her pad and bag tidied, her item put back on her hand,
// every frame of an event of Toan's: no change seen, the record was off; the golden trace says so).
int LiveTalker() {
    return g_live_talker;
}
int g_stepped_talker = 0; // the talker whose pad and bag CoopTownLiveEventStepIn put in for this step (0 none): its StepOut's, though the event ends
COOP_LOCAL(g_stepped_talker, "set by an event step's StepIn and cleared by its StepOut in the same call: never across a tick");

RoomEvent &RoomEventOfScope() {
    return g_room_events[Talker() - 1];
}
#define g_room_event RoomEventOfScope()

// R3 S7b item 4: whether any talker's room event (or talk from one) runs, players 2-6.
bool AnyRoomEventOn() {
    for (const RoomEvent &record : g_room_events) {
        if (record.on) {
            return true;
        }
    }
    return false;
}

// A talker in scope, and its body (CurTown): players 3-6 their own slot, player 2's the partner slot.
struct TalkerFor {
    int             was;
    coop::BodyScope body;
    explicit TalkerFor(int player) : was(g_talker_scope), body(player > 1 && player <= coop::kMaxPlayers ? coop::BodySlotOf(player) : coop::CurSlot()) {
        g_talker_scope = player;
    }
    ~TalkerFor() { g_talker_scope = was; }
    TalkerFor(const TalkerFor &) = delete;
    TalkerFor &operator=(const TalkerFor &) = delete;
};

// coop-playerno-a3 (same rules): "her copy", the copy of any player 2-6, which shows its own town body from its own camera (F0b's rule,
// PresentsOwnBody). These town and menu reads said player 2's copy by number: a joiner seated at 3-6 got the host's view of its talk window,
// merge window, Georama sky, drawn mode and pause, and no "loaded a save" notice. DC_COOP_MUTATE=town_copy_two_only (twin): player 2's
// copy alone, as before.
static bool HerCopy() {
    return coop::Mutated("town_copy_two_only") ? coop::LinkPlayer() == coop::PlayerNum{2} : coop::PresentsOwnBody();
}

// R3 S11 town (Jep 11-29, the runtime LINT list): the player a town read means when its caller named none, each place by its meaning (the
// pair partner's body, this copy's own player's, a test hook's player, a talk's talker). Outside any scope those reads took slot 1, player
// 2's, whoever was meant: with player 3 the pair partner they read an empty record. A caller's own scope stands (a walker's step, a talker's).
// DC_COOP_MUTATE=town_reads_slot1 (twin): slot 1 / player 2 for every one of them, as before.
static int TownSlotOf(int player) {
    return player >= 2 && player <= coop::kMaxPlayers && !Mutated("town_reads_slot1") ? coop::PlayerSlot(player) : coop::PlayerSlot(2);
}
// coop-onepath S6 (Jep 12-02, one path for every joiner): the joiner a town read means when its caller named none, the one beside the game's
// player (coop::BesidePlayer: the lowest joiner playing here). It was the pair partner (the host's first link's other end): a joiner told
// apart by the link it came by, so with the pair partner gone and a seat still playing those reads took a body nobody plays.
static int TownBesidePlayer() {
    return coop::BesidePlayer().n();
}
static int TownOwnPlayer() {
    const int own = coop::OwnPlayer().n(); // (this copy's own player; player 1's copy has no town body of its own: the pair partner's)

    return own >= 2 && own <= coop::kMaxPlayers ? own : TownBesidePlayer();
}
struct TownScopeIf {
    std::optional<coop::BodyScope> scope;
    explicit TownScopeIf(int player) {
        if (coop::g_body == nullptr) {
            scope.emplace(TownSlotOf(player));
        }
    }
};
struct TalkerIf {
    std::optional<TalkerFor> talker;
    explicit TalkerIf(int player) {
        if (g_talker_scope == 0) {
            talker.emplace(Mutated("town_reads_slot1") || player < 2 || player > coop::kMaxPlayers ? 2 : player);
        }
    }
};
// The town record of player p (2-6) by its number, whatever is in scope (the twin's: player 2's).
static Town &TownOf(int player) {
    return g_towns[TownSlotOf(player)];
}
// Whether another player's town walker (2-6) is shown as member now (player 1's own body is not drawn twice). The twin: player 2's alone.
static bool WalkerShowsMember(int member) {
    for (int p = 2; p <= coop::kMaxPlayers; p++) {
        const Town &walker = TownOf(p);

        if (walker.visible && walker.loaded == member) {
            return true;
        }
    }
    return false;
}

// The talker's talk slot (g_talks, as the actor table: player p at p-1).
int TalkSlotOf() {
    return Talker() - 1;
}

// A talker's agreed pad (coop-onepath S1: the one joiner pad entry, NetplayJoinerPad).
bool TalkerPad(int player, InputPadState &out) {
    return NetplayJoinerPad(coop::PlayerFromWire(player), out);
}

// The record this copy's own screen shows (its view and talk camera): players 3-6 their own, else player 2's.
// seat3r3 (Jep 12-03): by this copy's own player, kept through the link going down: the link's answer is nobody apart, so at the split
// (HerTalkAtTheSplit) player 3-6's copy read player 2's talk, left its own beside the walk, and the merge after it waited for good for a
// quiet frame. DC_COOP_MUTATE=view_talker_link (twin): the link's answer, as before.
int ViewTalker() {
    const coop::MaybePlayer own = Mutated("view_talker_link") ? coop::LinkPlayer() : coop::OwnPlayer();
    const int               local = own.n();

    return local > 1 && local <= coop::kMaxPlayers ? local : 2; // (players 2-6 their own; player 1's copy shows player 2's)
}


// opt8 (Jep 11-09: one talk path for every player): each player's talk in a slot of its own, indexed as the actor table
// (entry 0 the game's player, the resident; entry 1 player 2), holding what retail's one talk keeps in statics: editloop3's
// talk state (EdTalkStateSwap's block) and the message window. Together every talk runs from its slot through one step
// (CoopTalkStep) and one draw (CoopTalkDrawBegin/End), on every copy from the agreed pads; retail's talk mode stays the
// game's player's alone apart. Carried in the snapshot extras (CoopTownTalksBytes), so a merge or resync carries every talk.
struct TalkSlot {
    alignas(16) unsigned char state[256];
    alignas(16) unsigned char window[sizeof(ClsMes)];
    bool      on;       // the talk runs
    long long tick;     // the link tick it began on
    int       event;    // its result's event (retail's result 4), to start as its talker's own on the next free step; 0 none
    // coop-wave2 (talks local): its talker's end command applied this tick (every copy), with what the talker's own copy's window
    // ended with: retail's result, its choice (the event of result 4), the shop it named and the villager's talk flags it set.
    bool      end_due;
    int       end_result;
    int       end_choice;
    int       end_shop;
    int       end_npc_flags;
    // v03pt2-g10 (Jep's playtest 2 #8): the motion the talker's window asks of the talked villager, from its command's tick (kCmdTalkMotion),
    // for the talk that began on motion_talk (another talk's reads as 0, standing): the villager plays it in the world on every copy.
    int       motion;
    long long motion_talk;
};
TalkSlot g_talks[coop::kMaxPlayers] = {};
COOP_CARRIED(g_talks, "talks", "whole: every player's talk slot");

// coop-wave2: this copy's own part of its own player's talk in retail's window, never state: its end sent and waiting for its
// command's tick, the villager's talk flags its window set (held back from the save till that tick) and the shop it named.
struct TalkOwn {
    bool      sent = false;
    long long talk = -1; // the slot's tick (which talk)
    int       npc_flags = 0;
    int       villager_motion = 0; // the motion the window last asked of its villager (3 talking while a message shows)
    int       motion_sent = 0;     // v03pt2-g10: the last of them sent (kCmdTalkMotion); a talk starts standing
};
TalkOwn g_talk_own[coop::kMaxPlayers];

// v0.3 playtest 2 item 5 (Jep 11-30: "if either player has a dialog open, and another player also opens a dialog with a different NPC, the
// shape of the dialog box changes"): a talk's speech bubble is drawn each frame from retail's wobble tables (clsmes.cpp RandTbl, RandTbl2:
// MakeFukidashi_sub, DrawMaru), one pair for every window, rolled anew by each message a window lays out (ClsMes MakeRandTbl). A slot
// swapped its window (TalkSwap) but not those, so the second talk's first message re-rolled the first talk's bubble. Each slot now keeps
// its own pair, swapped with its window: presentation, this copy's own (as the message look, coop_ownlook.cpp: out of the state set, so
// local, not carried). DC_COOP_MUTATE=talk_look_shared (twin): one pair for all, as before.
struct TalkLook {
    float rand[64] = {};
    float rand2[64] = {};
};
TalkLook g_talk_look[coop::kMaxPlayers];
COOP_LOCAL(g_talk_look, "this copy's own: each talk's speech bubble wobble (presentation, the message look's, coop_ownlook)");

int  GatherTownPolys(const float *pos, CCPoly **out);

// coop-bodylight: every body's floor light at the end of a town tick, whichever way the tick's step returns (its bodies moved).
struct BodiesGroundLightAtEnd {
    ~BodiesGroundLightAtEnd() { ::CoopTownBodiesGroundLight(); }
};

void TownSecondSpot(const float *spot, float yaw, const float *other, float *out);
bool TownGroundAt(float x, float y, float z, float *ground, int *kind); // (below)
bool TownStepClearFrom(const float *from, const float *to); // coop-storywarp: TownStepClear (below), for PlaceBesideToan

// While player 2's copy draws the town from player 2's offset.
struct TownView {
    bool         active = false;
    bool         rand_held = false; // coop-localfix: the draw takes the draw stream until CoopTownViewEnd (coop-drawrng)
    bool         own = false; // the frame is drawn from player 2's own camera (OwnTownView)
    float        eye[3] = {}; // and its eye, and that eye's height over her feet (CoopTownDrawnEye)
    float        over = 0.0f;
};

TownView g_town_view;
float    g_drawn_eye[3] = {}; // coop-pt1109e: the eye and view axis this copy last drew from
COOP_LOCAL(g_drawn_eye, "this copy's drawing: what it drew and how (presentation)");
float    g_drawn_ref[3] = {};
COOP_LOCAL(g_drawn_ref, "this copy's drawing: what it drew and how (presentation)");

// The town's draw takes the draw stream once a frame, however many of the view's branches hold it (coop-drawrng).
void HoldDrawRng() {
    if (!g_town_view.rand_held) {
        g_town_view.rand_held = true;
        DrawRngEnter();
    }
}

// The party in town: the save's dungeon status (UserStatus is the dungeon's and unset here).
int PartySize() {
    return CoopPartyOpen(SaveData->GetDngStatus()); // coop-debugunlock: every member while debug mode lends them
}

// Whether pad 2 may play chara in town: never Toan (the town's player), and a member who has joined;
// in a party of one, any member stands in, as in the dungeons.
bool TownPickable(int chara) {
    return chara > 0 && chara < 6 && (chara < PartySize() || PartySize() <= 1);
}


// R3 S7b (Jep, same rules for everyone): the member player p (2-6) plays in town, one rule for every player. Its member word (coop_members)
// as it is: a player's choice persists, in town too (Jep 11-14's member rules); else its body's pick (PlayerOwn::choice: player 2's partner
// body writes one; players 3-6 have none): Toan kept if a trade gave him, else that member if it has joined, else Xiao standing in; no word
// and no pick: Xiao for player 2's partner body, none for the others (-1: each waits for its word; S2b). It was player
// 2's alone (TownMember: her word too through the joined test, a word for a member not joined turned into Xiao) while players 3-6 read
// SeatMember. (No twin: a word is a lobby's free member, joined or lent by debug, or a trade's, so no state reached plays otherwise.)
// Test hook: DC_COOP_TOWN_MEMBER=n has player 2 play member n in town (a --jump save has Toan alone); "P:n,P:n" names any player. -1: none.
// (coop-mainred-trade: a joiner's lobby pick reads it too, LateJoin through TownMemberHook, so its members' word is that member as its town body is)
int TownMemberHookOf(int player) {
    if (const char *spec = TestEnv("DC_COOP_TOWN_MEMBER"); spec != nullptr) {
        for (const char *at = spec; at != nullptr && *at != '\0'; at = std::strchr(at, ','), at = at != nullptr ? at + 1 : nullptr) {
            int who = 2, chara = -1;

            if ((std::strchr(at, ':') != nullptr && std::sscanf(at, "%d:%d", &who, &chara) == 2) || std::sscanf(at, "%d", &chara) == 1) {
                if (TestSeatOf(who) == player && chara > 0 && chara < 6) { // (a spec's player 2: the joiner, at its seat)
                    return chara;
                }
            }
        }
    }
    return -1;
}

int TownWalkerMember(int player) {
    if (player < 2 || player > coop::kMaxPlayers) {
        return -1;
    }
    if (const int hook = TownMemberHookOf(player); hook >= 0) {
        return hook;
    }

    // coop-memberstage4 (item 4): the town body is the player's member, the members' word; its body's pick (player 2's partner body: a
    // floor's role swap points it at player 1's member on her copy apart) only stands in while no member is kept (a state file's start).
    // A town where the two differ says so once.
    // (coop-memberstage4: on a floor too: her page's change writes her pick with her member, and the apart trade's apply reads her
    // body before its writes; before, a floor read the pick, which her page left behind and a bump on her copy apart points at
    // player 1's member)
    const int  kept = coop::SeatMember(player); // (the members' word: Member(player - 1))
    const int  wish = coop::g_own[player - 1].choice;
    COOP_LOCAL_FN(log) static int said[coop::kMaxPlayers + 1] = {-2, -2, -2, -2, -2, -2, -2};

    if (kept >= 0 && wish >= 0 && kept != wish && said[player] != kept * 8 + (wish & 7)) {
        said[player] = kept * 8 + (wish & 7);
        std::fprintf(stderr, "coop-member: town body: player %d's member %d, its body's pick %d differ on player %d's copy%s at link tick %lld\n", player, kept,
                     wish, (CoopWorldsPairApart() ? coop::OwnPlayer() : coop::LinkPlayer()).n(), CoopWorldsPairApart() ? " (apart)" : "", (long long) NetplayLinkTick());
    }
    if (kept >= 0) { // (traded_toan_xiao: its twin's Xiao)
        return kept;
    }
    const int pick = kept >= 0 ? kept : wish;

    // (no word and no pick: player 2's partner body stands Xiao in, as it always had (test_house's rows: a state with no members, her walk
    // never stepped and its indoor warp waited for good); every other player waits for its word (a seat's SeatMembersTick, a pair partner
    // 3-6's at its J). Not the pair partner 3-6 yet: its walk runs from the link's start (StepTownWalkers' partner_walks), not after her
    // prologue (PartnerStepOfPair), so a Xiao loaded mid-catch-up and the host crashed (test_stayerany, test_town's own-door row): S2b folds it.)
    // coop-seatswap (player-type B, Jep 12-01, same rules for every player): the stand-in is the PAIR PARTNER's, whoever it is (2-6): its
    // prologue walks it since S2b (PartnerStepOfPair, StepTownWalkers' her_walk), so the old reason to keep it player 2's is gone. Player 2
    // alone had it: a pair of players 1 and 3 with no member word (a start with no lobby) left player 3's town body unloaded and hidden on
    // every copy. Never Toan (the pick rules below). Player 2 keeps its own stand-in as a seat beside another pair partner (test_stayerany's
    // player 2 back into the house as a seat, no member word in its fixture): what a seat with no word should show is A3's (players-3-6 seats
    // wait for their word). DC_COOP_MUTATE=standin_two_only (twin): player 2's alone, as before.
    // coop-onepath S6 (Jep 12-02, one path for every joiner): every joiner's, whichever link it came by: a joiner walks from its prologue (its
    // presence, the lockstep's copies at its J: TownBodyPlays) alike, so a seat's stand-in loads when its walk does, as the pair partner's.
    const bool standin = !Mutated("standin_two_only") || player == 2; // (the twin: player 2's alone)
    if (pick < 0 && !standin) {
        return -1;
    }
    // coop-swapcombo (the b9arrive row x-entrwin-p2late-traded: a trade undone at a split): Toan is no town pick (the town's player is
    // Toan), but a trade gives him: the member stays him, apart and in town alike, not Xiao.
    if (pick == CHARA_TOAN) {
        return CHARA_TOAN;
    }
    return TownPickable(pick) ? pick : CHARA_XIAO;
}

// The member player 2 plays in town (her partner body's callers: her skin, her preload, the notices).
int TownMember() {
    return TownWalkerMember(2); // (player 2's partner body; S7b item 4: by the resident)
}

// R3 S2b (Jep 11-28, same rules for everyone): the member of the player whose town body is in scope (a state set's load of the pair
// partner, a player's own body again after its event). Those loaded player 2's (TownMember) into whichever body was in scope: player 3
// joining a lone host first had player 2's stand-in Xiao loaded into its body for the join's state set. DC_COOP_MUTATE=town_load_member_two
// (twin): player 2's, as before.
int TownBodyMember() {
    return Mutated("town_load_member_two") ? TownMember() : TownWalkerMember(coop::BodyPlayerNo().n());
}

// R3 S2b: the pair partner's town body slot (a state set's partner: CoopTownSyncTake/Apply's), player 2's slot 1 with none; the twin's slot 1.
int PairTownSlot() {
    const int partner = NetplayPairPartner();

    return partner >= 2 && partner <= coop::kMaxPlayers && !Mutated("town_load_member_two") ? coop::BodySlotOf(partner) : coop::PlayerSlot(2); // (no partner, or the twin: player 2's)
}

} // namespace
static void SpotBesideToan(int player, const float *at, float yaw, float *spot); // (coop::, below: coop-samerules)
static bool FreeSpotRoundToan(int player, const float *at, float yaw, float *spot, bool (*taken)(const float *) = nullptr);
namespace {

void PlaceBesideToan(const char *reason) {
    sceVu0FVECTOR at;
    sceVu0FVECTOR rotation;

    Chara->GetPosition(at);
    Chara->GetRotation(rotation);
    CurTown().pos[0] = at[0] - kTownSpawn * cosf(rotation[1]);
    CurTown().pos[1] = at[1];
    CurTown().pos[2] = at[2] + kTownSpawn * sinf(rotation[1]);
    // coop-storywarp (Jep's rc1 playtest 11-13: out of Toan's house after its scene, P2 hung in the air, then dropped): his side at his
    // height was her spot, ground or not (Toan on the porch at 43, her spot beside it over the yard at 10: x-door-finished -Case door,
    // "P2 placed beside Toan (out of a building) at (-320 43 -185)", then 10). Now a clear spot beside him on the ground (TownSecondSpot:
    // his side first, then around him, each on ground within a step of his and reached by a walk from him), its height the ground's.
    // DC_COOP_MUTATE=beside_his_height (twin): his side at his height, as before.
    // No such spot on his level (Toan's porch is one body wide: walls to the sides, the steps a drop of 33): the nearest clear ground
    // round him at any lower height within reach (the yard below the porch), stood on at its own height, off any town event's ground
    // and not past a wall; only with none at all, his own spot (on him sooner than in the air).
    if (!Mutated("beside_his_height")) {
        float spot[3];

        SpotBesideToan(coop::CurSlot() + 1, at, rotation[1], spot); // coop-samerules: one rule for players 2-6 (off any other player's body too)
        CurTown().pos[0] = spot[0];
        CurTown().pos[1] = spot[1];
        CurTown().pos[2] = spot[2];
    }
    CurTown().pos[3] = 1.0f;
    CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
    CurTown().body->frame->SetPosition(CurTown().pos);
    CurTown().body->frame->SetRotation(0.0f, rotation[1], 0.0f);
    CurTown().body->SetPosition(CurTown().pos);
    CurTown().body->SetRotation(0.0f, rotation[1], 0.0f);
    std::printf("coop: P%d placed beside Toan (%s) at (%.0f %.0f %.0f)\n", coop::CurSlot() + 1, reason, CurTown().pos[0], CurTown().pos[1], CurTown().pos[2]);
}

// coop-housecam2: the arriver's own game camera, taken across a merge's state set (CoopTownOwnCameraBefore, below)
namespace {
struct OwnCamera {
    bool          held = false;  // taken before this apply
    bool          kept = false;  // kept aside for the deferred swap
    unsigned char bytes[sizeof(CCameraFollow) - offsetof(CCameraFollow, pos)] = {};
};
OwnCamera g_own_camera;
COOP_LOCAL(g_own_camera, "the arriver's own game camera, kept across a merge's apply");
} // namespace

// coop-spawn: a town merge keeps player 2 where her copy had her (the host's stand, the same on both copies) instead of
// beside Toan; if the two stand on one spot, the one who arrived last moves to spot 2 of its arrival. Without a stand (no
// merge) she goes beside Toan, as before.
SpawnStand g_merge_place; // coop-localfix: where TownMergedOutdoors put her at a snapshot merge, for the host's town load to keep
bool       TownGroundAt(float x, float y, float z, float *ground, int *kind); // (below)

// coop-foldstands (v0.3 same rules: one apply path for every player's stand): the body in scope (CurTown) stood at pos facing yaw, still:
// its walker's place, its frame and its model. Player 2's load (PlaceAfterLoad), a seat's load and the host's word for a seat
// (ApplySeatStand) each set it by hand. (Who takes spot 2 when a stand falls on a body still differs: player 2's merge arriver rule
// against a seat's free spot round Toan, the merge protocol's: wave 4's.)
void BodyToStand(const float *pos, float yaw) {
    CurTown().pos[0] = pos[0];
    CurTown().pos[1] = pos[1];
    CurTown().pos[2] = pos[2];
    CurTown().pos[3] = 1.0f;
    CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
    if (CurTown().body != nullptr && CurTown().body->frame != nullptr) {
        CurTown().body->frame->SetPosition(CurTown().pos);
        CurTown().body->frame->SetRotation(0.0f, yaw, 0.0f);
        CurTown().body->SetPosition(CurTown().pos);
        CurTown().body->SetRotation(0.0f, yaw, 0.0f);
    }
}

void PlaceAfterLoad(const char *reason) {
    SpawnStand stand;

    // (coop-mergestand: Toan's own stand after a town resync is applied by the town's walk step, CoopWorldsTestGateWarp,
    // on a tick both copies share; this load's tick can differ between them, and his position is in the checksum.)
    // coop-samerules: the loading body's own stand (players 2-6: one table, coop_spawn's), not player 2's whatever body loads (a seat's
    // load took hers). DC_COOP_MUTATE=stand_two_only (twin): player 2's for every body, as before.
    const int  player = coop::CurSlot() + 1;
    const bool hers = player == 2; // sixlint: player 2's merge place and spot-2 rule below (her merge's arriver: wave 4's)

    if (!(Mutated("stand_two_only") ? SpawnTakeStandFor(coop::PlayerNum{2}, MapNo, &stand) : SpawnTakeStandFor(coop::PlayerFromWire(player), MapNo, &stand))) {
        PlaceBesideToan(reason);
        return;
    }

    sceVu0FVECTOR toan;
    sceVu0FVECTOR rotation;

    Chara->GetPosition(toan);
    Chara->GetRotation(rotation);
    CurTown().pos[0] = stand.pos[0];
    CurTown().pos[1] = stand.pos[1];
    CurTown().pos[2] = stand.pos[2];
    CurTown().pos[3] = 1.0f;

    float yaw = stand.yaw;
    const char *moved = "nobody moves";

    bool merge_placed = false;

    // coop-localfix: a snapshot merge placed her on both copies on its tick (TownMergedOutdoors): kept.
    if (hers && g_merge_place.set && g_merge_place.map == MapNo) {
        CurTown().pos[0] = g_merge_place.pos[0];
        CurTown().pos[1] = g_merge_place.pos[1];
        CurTown().pos[2] = g_merge_place.pos[2];
        yaw = g_merge_place.yaw;
        moved = "placed at the merge (both copies)";
        merge_placed = true;
    }
    if (hers) {
        g_merge_place.set = false;
    }

    // coop-localfix (Jep's 2026-10-26 run: a reload as he came out of the mayor's door onto her) kept a merge by catch-up (a snapshot)
    // from moving anyone here (twin spawn_moves_toan). Gone 11-27 (R1): since coop-onher the host's town load comes before the merge's
    // state set, so no load runs on a set a snapshot linked (green under the twin, even with merge_place_at_load: nothing reached it).

    // coop-stayer36 (v0.3 same rules): one rule for every body whose stand falls on another: a free spot round Toan (SeatPlaceRound, the
    // seats' rule at their stand word, ApplySeatStand), never moving Toan. It was player 2's spot 2 of her arrival, or Toan moved to his
    // when he arrived last. DC_COOP_MUTATE=spawn_spot_two (twin): the spot-2 rule, as before.
    if (SpawnOccupied(toan, CurTown().pos) && !Mutated("spawn_one_spot") && !merge_placed && !Mutated("spawn_spot_two")) {
        ::SeatPlaceRound(player, stand.arriver == 1 ? "beside Toan: Toan arrived last on its stand" : "beside Toan: its stand fell on a body");
        yaw = rotation[1];
        moved = "its stand was on Toan: a free spot round him (Toan stays)";
    } else if (hers && SpawnOccupied(toan, CurTown().pos) && !Mutated("spawn_one_spot") && !merge_placed) {
        float spot[3];

        if (stand.arriver == 2 || stand.arriver == kSpawnAfterEvent) {
            TownSecondSpot(CurTown().pos, stand.yaw, toan, spot);
            CurTown().pos[0] = spot[0];
            CurTown().pos[1] = spot[1];
            CurTown().pos[2] = spot[2];
            moved = "player 2 arrived last: she takes spot 2";
        } else {
            TownSecondSpot(toan, rotation[1], CurTown().pos, spot);
            toan[0] = spot[0];
            toan[1] = spot[1];
            toan[2] = spot[2];
            Chara->SetPosition(toan);
            Chara->frame->SetPosition(toan);
            moved = "player 1 arrived last: he takes spot 2";
        }
    }

    BodyToStand(CurTown().pos, yaw);
    if (hers && stand.arriver == kSpawnAfterEvent) {
        CurTown().stand_after_event = true;
        moved = "her stand waits for the town event's end";
    }
    const float dx = CurTown().pos[0] - toan[0];
    const float dz = CurTown().pos[2] - toan[2];

    std::printf("coop: P2 placed where she stood (%s) at (%.0f %.0f %.0f), stand (%.0f %.0f %.0f), Toan at (%.0f %.0f %.0f), %.0f apart; %s\n", reason,
                CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], stand.pos[0], stand.pos[1], stand.pos[2], toan[0], toan[1], toan[2],
                std::sqrt(dx * dx + dz * dz), moved);
    std::fflush(stdout);
    // coop-localfix (Jep's 2026-10-26 note 2: "when Toan leaves, Xiao gets warped to next to him"): she is where she stood,
    // on this side of every door now. His copy, back out of the mayor's house, still had her step's last place indoors
    // (his room's), so her next step took the room's door out and put her "beside Toan (out of a building)" on his copy
    // alone. DC_COOP_MUTATE=stand_then_beside (twin): left as it was.
    if (!Mutated("stand_then_beside")) {
        SetBodyIndoors(EdInteriorFlag != 0);
    }
}

// rejointex (jointake's two differences after a rejoin in town): in a frame a test writes to a file, her texture blocks as this copy
// draws them: how many slots each holds and how many are bound (image key live in the renderer's registry, a palette's too).
// A slot's key is this copy's own handle (render/texture_registry.hpp: handed out round-robin per process), so it differs between
// copies by design; bound and not empty is what her picture needs. The test reads it beside the frame's pixels.
void SayHerBlocksBound() {
    int slots[2] = {}, bound = 0;

    for (const CTexture &texture : TexManager.textures) {
        const int which = texture.block == PartnerTextureBlock() ? 0 : texture.block == PartnerWeaponBlock() ? 1 : -1;

        if (texture.name[0] == 0 || which < 0) {
            continue;
        }
        slots[which]++;
        const unsigned tbp = (unsigned) (texture.tex0 & 0x3FFF), cbp = (unsigned) ((texture.tex0 >> 37) & 0x3FFF);
        if (dc::render::PortKeyLive(tbp) && (cbp == 0 || dc::render::PortKeyLive(cbp))) {
            bound++;
        }
    }
    std::fprintf(stderr, "coop-town: p%d her blocks in the test frame: %d slots in block %d, %d in block %d, %d bound\n", coop::LinkPlayer().n(), slots[0],
                 PartnerTextureBlock(), slots[1], PartnerWeaponBlock(), bound);
}

// coop-samerules test hook (DC_COOP_TEST_DROP_TOWN_BLOCK=P:K): on this copy alone, at link tick K, player P's town body's texture block
// is emptied (as this copy's own draws and loads may leave it), so its step finds it empty and loads that body again on this copy only.
static void DropTownBlockForTest(int player) {
    static const char *spec = TestEnv("DC_COOP_TEST_DROP_TOWN_BLOCK");
    int                who = 0;
    long long          at = 0;

    if (spec == nullptr || std::sscanf(spec, "%d:%lld", &who, &at) != 2 || TestSeatOf(who) != player || NetplayLinkTick() != at || !NetplayStateFileLoaded()) {
        return;
    }
    TexManager.DeleteTextureBlock(PartnerTextureBlock());
    std::fprintf(stderr, "coop-town: test: player %d's town texture block %d emptied on this copy alone at link tick %lld\n", player, PartnerTextureBlock(), at);
}

bool BlockEmptyNow() {
    for (const CTexture &texture : TexManager.textures) {
        if (texture.block == PartnerTextureBlock()) {
            return false;
        }
    }

    return true;
}

// The member's dungeon pack (only Toan has a town one) into the partner's arena and texture block,
// which the dungeon reloads for itself when it next starts a floor.
bool g_reload_in_place = false; // coop-localfix: CoopTownSnapshotApplied's load keeps her place (its blocks were emptied on purpose)
COOP_LOCAL(g_reload_in_place, "this copy's reload after an apply keeps its place");
bool  g_join_place = false;     // coop-joindesync: her copy's first load after a join keeps the state set's place and facing
COOP_LOCAL(g_join_place, "this copy's first load after a join keeps the set's place: set by the town place's put, read by this copy's load");
int   g_join_place_slot = 1;     // coop-stayer36b (step 3): the body slot it is of (the pair partner's at the apply)
COOP_LOCAL(g_join_place_slot, "the body slot g_join_place is of (this copy's load after an apply)");
float g_join_yaw = 0.0f;
COOP_LOCAL(g_join_yaw, "the facing g_join_place keeps (this copy's load after an apply)");
bool  g_file_load_due = false; // coop-townstand: a state file's partner to load right after its apply (CoopTownSnapshotApplied)
COOP_LOCAL(g_file_load_due, "a state file's partner for this copy to load right after its apply");

// jointake: the last TownLoad's time on the game thread, its file read and its pack's load apart (CoopTownSyncTake says them)
double g_town_load_ms = 0.0, g_town_file_ms = 0.0, g_town_pack_ms = 0.0, g_town_weapon_ms = 0.0;
COOP_LOCAL(g_town_load_ms, "this copy's load timings (the log's)");
COOP_LOCAL(g_town_file_ms, "this copy's load timings (the log's)");
COOP_LOCAL(g_town_pack_ms, "this copy's load timings (the log's)");
COOP_LOCAL(g_town_weapon_ms, "this copy's load timings (the log's)");
// towncrash: a floor partner's load wrote over the model the town body's frames lie in (TownModelArenaTaken), till its next load
bool g_town_body_under = false;
using LoadClock = std::chrono::steady_clock;

double LoadMsSince(LoadClock::time_point at) {
    return std::chrono::duration<double, std::milli>(LoadClock::now() - at).count();
}

// jointake (the coordinator's option B, 11-12): her model loaded ahead of the state set's take, the frame between its checkpoint and
// the take, into a model set of its own (her body, its texture animations, the pack and model buffers and their arena, the
// weapon), so CurTown().body and CurBody()'s buffers are untouched till the take's TownLoad swaps it in (CurTown().loaded stays -1
// and nothing steps, draws or reads it). What it shares: TexManager's partner and weapon blocks, loaded then. chara -1: none.
struct ModelSet {
    CCharacter     *body = nullptr;
    CTexAnimeData  *anime = nullptr;
    u_int          *pack = nullptr;
    u_char         *model = nullptr;
    CDataAlloc2<1>  arena{};
    CCharacter     *weapon = nullptr;
    int             weapon_mark = 0;
    bool            weapon_loaded = false;
};
ModelSet ModelSetNow() {
    return {CurTown().body, CurTown().anime, CurBody().pack, CurBody().model, CurBody().arena, CurBody().weapon, CurBody().weapon_mark, CurBody().weapon_loaded};
}
void ModelSetPut(const ModelSet &set) {
    CurTown().body = set.body;
    CurTown().anime = set.anime;
    CurBody().pack = set.pack;
    CurBody().model = set.model;
    CurBody().arena = set.arena;
    CurBody().weapon = set.weapon;
    CurBody().weapon_mark = set.weapon_mark;
    CurBody().weapon_loaded = set.weapon_loaded;
}

// coop-p1body: a member's dungeon model into any body's set and texture blocks (one routine for every player's town body: Jep's
// rule, P2 like P1, design for 6): its file, the pack into the set's body, arena and block, the weapon in its hand in weapon_block.
// Nothing of a place, facing or state. Returns 0 when the file did not load (the set's buffers made, nothing else touched), 1 when
// the pack gave no model, 2 loaded. ms (may be null): the file read, the pack's load and the weapon's, apart. size: the file's bytes.
int LoadBodyInto(ModelSet &set, int chara, int block, int weapon_block, const char *whose, double *ms = nullptr, int *bytes = nullptr) {
    auto since = LoadMsSince;

    // R3 S2b (Jep 11-28): no member, no load (a player 3-6 with no word yet waits for it: TownWalkerMember). A state set's take loading the
    // pair partner 3's body before its word read charaNameTbl[-1] and the host crashed (test_town's lone-host join row, 11-28).
    if (chara < 0 || chara > CHARA_OSMOND) {
        std::fprintf(stderr, "coop: %s body not loaded: no member yet (%d)\n", whose, chara);
        return 0;
    }

    if (set.pack == nullptr) {
        set.pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kPackBytes]);
        set.model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kModelQuads) * 16];
    }

    if (set.body == nullptr) {
        set.body = new CCharacter();
        set.anime = new CTexAnimeData[64];
    }

    int        size = 0;
    const auto file_start = LoadClock::now();

    if (LoadFile(const_cast<char *>(charaNameTbl[chara]), set.pack, &size) == 0 || size <= 0 || size > kPackBytes) {
        std::fprintf(stderr, "coop: cannot load %s for town\n", charaNameTbl[chara]);
        return 0;
    }
    if (bytes != nullptr) {
        *bytes = size;
    }
    if (ms != nullptr) {
        ms[0] = since(file_start);
    }
    const auto pack_start = LoadClock::now();
    TexManager.DeleteTextureBlock(block);
    TexManager.DeleteTextureBlock(weapon_block);
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();

    CDataAlloc2<1> &arena = set.arena;

    arena.base = set.model;
    arena.buffer = set.model;
    arena.used = 0;
    arena.limit = kModelQuads;

    CCharacter *body = set.body;

    body->Initialize();

    for (int i = 0; i < 64; i++) {
        set.anime[i].Initialize();
    }

    body->InitializeTexAnime(set.anime, 64);
    body->LoadPackData2(set.pack, (char *) "base.cfg", &arena, block, &arena, 0);
    coop::FacesPrepare(); // coop-faces: the face sheets with a body's load, once
    if (ms != nullptr) {
        ms[1] = since(pack_start);
    }

    if (body->frame == nullptr) {
        return 1;
    }

    CFrameAttr attr;

    attr.fog_enable = true;
    attr.clip_enable = false;
    attr.program_option = 0;
    body->frame->SetAttr(attr, 1, 4);
    // coop-doorfade (Jep, 2026-10-27: "both players ... no longer ... hear P2's footsteps"; older: no Xiao footsteps): her steps
    // sound on both copies, as Toan's do, by the ground under her (PartnerStep). DC_COOP_MUTATE=town_silent (twin): off, as before.
    body->FootSoundEnable(Mutated("town_silent") ? 0 : 1);
    body->EventEnable(0);
    // The weapon in its hand, as in a dungeon: the members' town walks are their dungeon walks, posed
    // to hold it, and only Toan has a town model of his own (Jep, 2026-10-20). It goes just above the body.
    set.weapon_mark = arena.used;
    set.weapon_loaded = false;

    const auto weapon_start = LoadClock::now();
    LoadWeaponInto(chara, body, set.pack, set.arena, set.weapon, set.weapon_mark, weapon_block, set.weapon_loaded, whose);
    if (ms != nullptr) {
        ms[2] = since(weapon_start);
    }
    return 2;
}

// jointake: her model alone (her file, its pack into her body and texture block, the weapon in her hand): nothing of her
// place, facing or state. TownLoad's own, or ahead of a state set's take (CoopTownPreloadForTake), held there unused.
bool TownLoadModel(int chara) {
    ModelSet  set = ModelSetNow();
    double    ms[3] = {g_town_file_ms, g_town_pack_ms, g_town_weapon_ms};
    const int got = LoadBodyInto(set, chara, PartnerTextureBlock(), PartnerWeaponBlock(), "partner", ms);

    ModelSetPut(set);
    g_town_file_ms = ms[0];
    g_town_pack_ms = ms[1];
    g_town_weapon_ms = ms[2];
    if (got >= 1) {
        // The dungeon partner's model shared these buffers; it loads again on the next floor.
        CurBody().loaded_chara = -1;
        g_town_body_under = false; // towncrash
    }
    return got == 2;
}

// coop-p1body (the spec's first step: "measure the memory budget" before a second town body is built; TESTING-STANDARD: budgets are
// measured, not assumed): DC_COOP_TEST_BODY_BUDGET=1, once outdoors and once indoors on the town's first walking tick there: what
// the town's texture table holds (slots of its limit: texture.hpp kTextureCount, or DC_COOP_TEST_TEXSLOTS_LIMIT in a slot row (texslots);
// staging quadwords of its buffer, each block in use), then every member's dungeon
// model and weapon loaded as one more town body each, into sets and free blocks of the test's own, one after another (six more
// bodies at the end, or as many as fit: a body that would pass a limit is said and not loaded, since the texture manager stops the
// game there). The test's bodies are deleted again after. A player never sets the variable.
void BodyBudgetMeasure(const char *kind, int map, const char *place);

void BodyBudgetForTest() {
    static const bool on = TestEnvOn("DC_COOP_TEST_BODY_BUDGET");
    COOP_LOCAL_FN(test) static bool       done[2] = {};
    const int         where = EdInteriorFlag != 0 ? 1 : 0;

    COOP_LOCAL_FN(test) static int        ticks[2] = {};

    // (the 120th walking tick there: the other player's body is loaded by then, so it is in the "before" line)
    if (!on || done[where] || (where != 0 ? g_indoor.mode != 0 : ::GameMode != ED_MODE_WALK) || EditMapInfo == nullptr || ++ticks[where] < 120) {
        return;
    }
    done[where] = true;
    BodyBudgetMeasure("town", MapNo, where != 0 ? "indoors" : "outdoors");
}

// The measure itself, wherever it runs (a town's, a dungeon floor's: kind and map name the place in each line).
void BodyBudgetMeasure(const char *kind, int map, const char *place) {
    auto slots_used = [] {
        int used = 0;

        for (const CTexture &texture : TexManager.textures) {
            used += texture.name[0] != 0 ? 1 : 0;
        }
        return used;
    };
    auto block_slots = [](int block) {
        int used = 0;

        for (const CTexture &texture : TexManager.textures) {
            used += texture.name[0] != 0 && texture.block == block ? 1 : 0;
        }
        return used;
    };

    TexManager.CleanUpBuffer();
    std::fprintf(stderr, "coop-budget: %s %d %s before: texture slots %d of %d, staging %d of %d quadwords\n", kind, map, place, slots_used(), PortTextureSlotsLimit(),
                 TexManager.buffer_used, TexManager.buffer_size);
    for (int block = 0; block < kTextureBlockCount; block++) {
        const CTextureBlock &entry = TexManager.blocks[block];
        const int            slots = block_slots(block);

        if (slots > 0 || entry.buffer != nullptr) {
            std::fprintf(stderr, "coop-budget: %s %d %s block %d: %d slots, %d quadwords staged, vram %d of %d\n", kind, map, place, block, slots,
                         (int) (entry.buffer_end - entry.buffer), entry.vram_end - entry.vram_top, TexManager.vram_max - entry.vram_top);
        }
    }

    COOP_LOCAL_FN(test) static ModelSet sets[6];
    int             blocks[12] = {};
    int             found = 0;

    // coop-mainred-data (test_p1body's budget row, red since R3 S11 made a body read outside a BodyScope an assertion under the harness): the
    // blocks every player's body keeps (each slot's pair, read in that body's scope), not the body in no scope's (player 2's by default).
    // DC_COOP_MUTATE=budget_unscoped (twin): the unscoped read, as before.
    bool kept[kTextureBlockCount] = {};

    for (int slot = 0; slot < coop::kMaxPlayers && !Mutated("budget_unscoped"); slot++) {
        BodyScope scope(slot);

        for (const int block : {PartnerTextureBlock(), PartnerWeaponBlock()}) {
            if (block >= 0 && block < kTextureBlockCount) {
                kept[block] = true;
            }
        }
    }
    for (int block = 71; block > 0 && found < 12; block--) {
        if (block_slots(block) == 0 && TexManager.blocks[block].buffer == nullptr && !kept[block] &&
            (!Mutated("budget_unscoped") || (block != PartnerTextureBlock() && block != PartnerWeaponBlock()))) {
            blocks[found++] = block;
        }
    }
    int worst_slots = 0, worst_quads = 0, fit = 0;

    for (int chara = 0; chara < 6 && found >= 2 * (chara + 1); chara++) {
        const int slots = slots_used(), quads = TexManager.buffer_used;

        if (slots + worst_slots > kTextureCount || (worst_quads > 0 && quads + worst_quads >= TexManager.buffer_size)) {
            std::fprintf(stderr, "coop-budget: %s %d %s body %d (%s) not loaded: the largest so far (%d slots, %d quadwords) would pass %s\n", kind, map, place,
                         chara + 1, charaNameTbl[chara], worst_slots, worst_quads, slots + worst_slots > kTextureCount ? "the table's slots" : "the staging buffer");
            break;
        }
        std::fprintf(stderr, "coop-budget: %s %d %s loading body %d (%s) into blocks %d and %d\n", kind, map, place, chara + 1, charaNameTbl[chara],
                     blocks[2 * chara], blocks[2 * chara + 1]);
        std::fflush(stderr);
        int       bytes = 0;
        const int  got = LoadBodyInto(sets[chara], chara, blocks[2 * chara], blocks[2 * chara + 1], "budget test's", nullptr, &bytes);

        worst_slots = std::max(worst_slots, slots_used() - slots);
        worst_quads = std::max(worst_quads, TexManager.buffer_used - quads);
        fit += got == 2 ? 1 : 0;
        std::fprintf(stderr,
                     "coop-budget: %s %d %s body %d (%s) loaded %d: +%d slots (%d body, %d weapon), +%d quadwords staged, model arena %d of %d quadwords, "
                     "file %d of %d bytes; now slots %d of %d, staging %d of %d\n",
                     kind, map, place, chara + 1, charaNameTbl[chara], got, slots_used() - slots, block_slots(blocks[2 * chara]), block_slots(blocks[2 * chara + 1]),
                     TexManager.buffer_used - quads, sets[chara].arena.used, kModelQuads, bytes, kPackBytes, slots_used(), PortTextureSlotsLimit(), TexManager.buffer_used,
                     TexManager.buffer_size);
    }
    const int slots_left = PortTextureSlotsLimit() - slots_used(), quads_left = TexManager.buffer_size - TexManager.buffer_used;

    std::fprintf(stderr, "coop-budget: %s %d %s result: %d more bodies loaded; left %d slots, %d quadwords; the largest body takes %d slots, %d quadwords\n", kind, map,
                 place, fit, slots_left, quads_left, worst_slots, worst_quads);
    for (int i = 0; i < found; i++) {
        TexManager.DeleteTextureBlock(blocks[i]);
    }
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();
    std::fflush(stderr);
}

struct TownPreload {
    int      chara = -1;
    int      slot = -1; // (R3 S11 town: the body slot it was loaded into, the pair partner's then: its blocks are emptied if it is let go)
    int      map = -1;
    double   ms = 0.0;
    ModelSet set; // the model loaded ahead (chara >= 0), else a spare one (the last swapped out), filled again next time
};
TownPreload g_preload;
bool        g_town_ahead = false; // the last TownLoad took up a model loaded ahead
COOP_LOCAL(g_town_ahead, "whether this copy's last load took a model loaded ahead (the log's)");

// Test hook (DC_COOP_TEST_TOWN_LOAD_FAILS=1): this copy's first load of a town body at a place a state set gave it finds no file, once.
static bool TownLoadFailsForTest(bool placed) {
    static const bool on = TestEnvOn("DC_COOP_TEST_TOWN_LOAD_FAILS");
    COOP_LOCAL_FN(test) static bool done = false;

    if (done || !on || !placed) {
        return false;
    }
    done = true;
    std::fprintf(stderr, "coop-town: test: player %d's town body finds no file this once\n", coop::CurSlot() + 1);
    return true;
}

bool TownLoad(int chara) {
    const auto load_start = LoadClock::now();
    auto       since = LoadMsSince;
    // Another member in the same town (pad 2's wheel): it takes the place and facing of the one before.
    // (coop-stayer36b step 3: the apply's partner body alone: player 3's copy, its own join's place still held, kept player 2's (0 0 0) at its
    // first load as a seat while the host placed it beside Toan. DC_NETPLAY_MUTATE=pair_partner_slot_two (twin): any body, as before.)
    const bool    join = g_join_place && CurTown().loaded < 0 && !g_reload_in_place &&
                      (coop::CurSlot() == g_join_place_slot || NetplayMutated("pair_partner_slot_two"));
    // coop-samerules (the six-player game's desync, 11-24): a reload in the same town keeps the body where it stands, also when its texture
    // block was found empty: what this copy's block holds is this copy's alone (what it drew, its own loads), and placing a body again on
    // that put it beside Toan on one copy only. DC_COOP_MUTATE=reload_moves (twin): placed again beside Toan, as before.
    // coop-walls6b (test_sixsplit's 3+3 with every body a wall, 11-25): a seat whose place the state set gave (players 5 and 6 standing in
    // town at the host's tick 287) loaded on the taker as a first load and was placed again by PlaceAfterLoad, at another spot than the
    // host's: the group's player 2 walked into it on the host and not in the replay (stage 2 at tick 294). Its place is the state's, kept.
    // DC_COOP_MUTATE=seat_given_placed (twin): placed again, as before.
    const bool    given = CurTown().place_given && CurTown().loaded < 0 && !Mutated("seat_given_placed");
    bool          swap = g_reload_in_place || join || given ||
                CurTown().loaded >= 0 && CurTown().map == MapNo && CurTown().body != nullptr && CurTown().body->frame != nullptr &&
                (!BlockEmptyNow() || !Mutated("reload_moves"));
    const char   *why = CurTown().loaded < 0 ? "town load: first" : CurTown().map != MapNo ? "town load: new map" : "town load: town reloaded";
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_TOWN_TRACE"); trace) { // (coop-walls6: when and why each body loads, per copy)
        std::fprintf(stderr, "town-trace: tick %lld load player %d member %d (%s) loaded %d map %d->%d keeps its place %d block empty %d stand %d copy p%d\n",
                     (long long) NetplayLinkTick(), coop::CurSlot() + 1, chara, why, CurTown().loaded, CurTown().map, MapNo, swap ? 1 : 0, BlockEmptyNow() ? 1 : 0,
                     coop::SpawnStandFor(coop::PlayerFromWire(coop::CurSlot() + 1)).set ? 1 : 0, coop::LinkPlayer().n());
    }
    sceVu0FVECTOR stood = {CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], 1.0f};
    sceVu0FVECTOR facing = {0.0f, 0.0f, 0.0f, 0.0f};

    // coop-zonegroups: the partner's place is for its own first load, as a seat's (place_given) is: player 1 taking the state of players 2 and 3 in a
    // room, player 3 the partner: player 2's body loaded first and spent it, and player 3 stood beside Toan on his copy alone (OUT OF SYNC later).
    // DC_COOP_MUTATE=join_place_any_load (twin): the first load of any body spends it, as before.
    // coop-townghost: spent once the model is in: a load that fails is tried again, and the next try placed the body beside Toan on this copy
    // alone. DC_COOP_MUTATE=place_spent_first (twin): spent before the model has loaded, as before.
    const auto spend = [] {
        if (coop::CurSlot() == g_join_place_slot || Mutated("join_place_any_load")) {
            g_join_place = false;
        }
        CurTown().place_given = false;
        g_preload.chara = -1;
    };

    if (given && !join) {
        facing[1] = CurTown().given_yaw;
        std::fprintf(stderr, "seats: player %d's first town load keeps the state set's place (%.1f %.1f %.1f)\n", coop::CurSlot() + 1, stood[0], stood[1], stood[2]);
    } else if (join) {
        facing[1] = g_join_yaw;
        std::printf("coop: her first town load after the join keeps the host's place (%.0f %.0f %.0f)\n", stood[0], stood[1], stood[2]);
    } else if (swap) {
        CurTown().body->frame->GetRotation(facing);
    }

    // jointake: her model loaded ahead of the take is swapped in as it is (what was there kept as the spare); only her place and
    // the rest below
    const bool ahead = g_preload.chara == chara && g_preload.map == MapNo && g_preload.set.body != nullptr && g_preload.set.body->frame != nullptr;

    if (Mutated("place_spent_first")) {
        spend();
    }
    g_town_ahead = ahead;
    if (ahead) {
        const ModelSet was = ModelSetNow();

        ModelSetPut(g_preload.set);
        g_preload.set = was;
        CurBody().loaded_chara = -1; // (as TownLoadModel: the dungeon partner's model loads again on the next floor)
    } else if (TownLoadFailsForTest(given || join) || !TownLoadModel(chara)) {
        return false;
    }
    spend();
    if (ahead) {
        g_town_file_ms = g_town_pack_ms = g_town_weapon_ms = 0.0; // (none of them on this tick)
    }
    CCharacter *body = CurTown().body;

    CurTown().loaded = chara;
    CurTown().map = MapNo;
    CurTown().motion = -1;
    g_town_warp_ticks = 0;
    if (swap) {
        sceVu0CopyVector(CurTown().pos, stood);
        body->frame->SetPosition(CurTown().pos);
        body->frame->SetRotation(0.0f, facing[1], 0.0f);
        body->SetPosition(CurTown().pos);
        body->SetRotation(0.0f, facing[1], 0.0f);
    } else {
        CurTown().airborne = 0;
        CurTown().has_ground = false;
        PlaceAfterLoad(why); // coop-spawn
    }
    CoopEventFishingBodyAgain(coop::CurSlot(), body, CurTown().anime, 64); // coop-statics: they fish: the rod again

    std::printf("coop: town partner %d (%s) in town %d\n", chara, charaNameTbl[chara], MapNo);
    g_town_load_ms = since(load_start);
    return true;
}

// The town's collision round pos, as EdMoveChara gathers Toan's: the ground's polygons outdoors, the
// interior's parts indoors.
int GatherTownPolys(const float *pos, CCPoly **out) {
    WorkBuffer->used = 0;
    CCPoly *polys = (CCPoly *) WorkBuffer->Alloc(0x7D0);
    int     count = 0;

    if (!g_indoor.on && EdMoveCharaInfo.interior == 0) {
        CEditGround *ground = EdMoveCharaInfo.ground != nullptr ? EdMoveCharaInfo.ground : pEditGround;

        count = ground->PickUpPoly(polys, pos[0], pos[1], pos[2]);
    } else {
        CBoxVu0 box;

        box.max[0] = pos[0] + 20.0f;
        box.min[0] = pos[0] - 20.0f;
        box.max[2] = pos[2] + 20.0f;
        box.min[2] = pos[2] - 20.0f;
        box.max[1] = pos[1] + 1000.0f;
        box.min[1] = pos[1] - 1000.0f;

        // coop-inbuild: the room's parts as EditInLoop gave them (EdMoveCharaInfo's are Toan's last walk's).
        CMapParts *parts = g_indoor.on ? g_indoor.parts : EdMoveCharaInfo.parts;
        const int  parts_count = g_indoor.on ? g_indoor.parts_count : EdMoveCharaInfo.parts_count;

        for (int i = 0; parts != nullptr && i < parts_count; i++) {
            CFrame *frame = parts[i].GetCollisionFrame();

            if (frame != nullptr) {
                count += frame->PickUpNearPoly(&polys[count], box);
            }
        }
    }

    *out = polys;
    return count;
}

// coop-p2collide (Jep's 2026-10-27 playtest: "P2 has no collision with players or NPCs" while both are in the mayor's house;
// apart, her copy's walk is Toan's and she bumps the mayor): the bodies EdMoveChara adds to Toan's walls, for hers: the event
// points' (EdEventPointCpPoly), each villager's in play, and Toan's own (she stops at him, never pushes him). Appended at
// out. DC_COOP_MUTATE=walk_through (twin): the room's and the town's polygons only, as before.
// coop-nopush (Jep's 2026-10-27 playtest: "P1 can push P2 around"): Toan's only while she moves. Standing still, his wall's
// MoveCheck stepped her off him as he walked up to her; now he stops at her (CoopTownPartnerWall). DC_COOP_MUTATE=
// push_through (twin): his wall always, and none for him.
// coop-samerules (Jep 11-23: "same rules for every player"; his playtest: players 2 and 3 walked through each other in town while players 1
// and 2 stopped at each other): every other town body standing with the walker is a wall in its walk too while it moves, as Toan's is, as
// every body is on a floor (coop_party.cpp CoopBodyWalls). `self` is the walker's own body slot (-1: the one in scope).
} // namespace
static int OtherTownBodyPolys(float *pos, int self, CCPoly *out); // (coop::, below, with g_town_skin)
namespace {

int PartnerBodyPolys(float *pos, bool moving, CCPoly *out, int self = -1) {
    if (Mutated("walk_through")) {
        return 0;
    }

    ED_EVENT_POINT *points = g_indoor.on ? (EdInInfo != nullptr ? EdInInfo->event_points : nullptr) : EdMoveCharaInfo.points;
    const int       point_count = g_indoor.on ? 32 : EdMoveCharaInfo.point_count;
    int             count = points != nullptr ? EdEventPointCpPoly(pos, points, point_count, out, NowTime) : 0;

    for (CNPCharacter &villager : EdVillager) {
        if (villager.initialized != 0 && villager.draw_enabled != 0) { // EdMoveChara's IsVillagerActive
            count += villager.PickUpPoly(pos, &out[count]);
        }
    }

    if (Chara != nullptr && Chara->frame != nullptr && (moving || Mutated("push_through")) && GamePlayerHere()) {
        count += Chara->PickUpPoly(pos, &out[count]);
    }
    if (moving) {
        count += OtherTownBodyPolys(pos, self >= 0 ? self : coop::CurSlot(), &out[count]);
    }

    return count;
}

// coop-doorfade: DC_COOP_DEBUG: footstep sounds (CCharacter::Step sets foot_sound_wait to 5 on one and counts it down once in
// the same step), each 60 steps, by whose: "her" (the partner's walk); coop-footsteps: "skin" (her skin over Chara apart) and
// "own" (Chara under it) (stderr; the footstep tests read them).
static void FootstepNote(const CCharacter *body, const char *whose) {
    static const bool enabled = CoopDebug();
    COOP_LOCAL_FN(log) static int        steps[3] = {};
    COOP_LOCAL_FN(log) static int        sounds[3] = {};

    if (!enabled || body == nullptr) {
        return;
    }

    const int i = whose[0] == 'h' ? 0 : whose[0] == 's' ? 1 : 2;

    sounds[i] += body->foot_sound_wait == 4;
    if (++steps[i] % 60 == 0) {
        std::fprintf(stderr, "coop-town: p%d %s footsteps %d in 60 steps (sound id %d, enabled %d)\n", coop::LinkPlayer().n(), whose, sounds[i],
                     body->foot_sound_id, body->foot_sound_enable);
        sounds[i] = 0;
    }
}

// coop-p2ground: the ground her walk stands on at (x, z), from at most kGroundReach above or below y: the town's or the
// room's polygons, and indoors the room's floor at 0 where its parts have none (EdMoveChara's floor, as her walk takes it).
// coop-townstand: kind, when asked, the polygon's ground event (attr.ground_kind, the event her walk onto it starts; 0 none,
// and 0 on the room's floor).
bool TownGroundAt(float x, float y, float z, float *ground, int *kind) {
    constexpr float kGroundReach = 8.0f;
    sceVu0FVECTOR   at = {x, y, z, 1.0f};
    CCPoly         *polys;
    const int       count = GatherTownPolys(at, &polys);
    CCPoly          poly;
    sceVu0FVECTOR   hit;
    bool            found = false;

    at[1] = y + kGroundReach;
    if (count > 0 && GetFootPoly(at, 2.0f * kGroundReach, &poly, hit, polys, count, 0)) {
        *ground = hit[1];
        found = true;
        if (kind != nullptr) {
            *kind = poly.attr.ground_kind;
        }
    }

    if (kind != nullptr && !found) {
        *kind = 0;
    }

    if ((g_indoor.on || EdMoveCharaInfo.interior != 0) && (!found || *ground < 0.0f) && std::fabs(y) <= kGroundReach) {
        *ground = 0.0f;
        found = true;
    }

    return found;
}

// coop-bodylight (from Jep's 11-23 v0.3 playtest: "Ruby lit as if a light were on her in the shade of Dran's windmill"; that pose
// measured headless is retail's look, Toan alike, see the ledger entry). Retail lights and fades its player by the floor he stands on:
// EdMoveChara (ebattle.cpp) reads his floor polygon's area kind every tick: on AREA_KIND_AMBIENT_0/1 his ambient takes the map's
// CHARA_AMBIENT colour 0/1 (CCharacter::Step eases ambient_tint 10 a tick toward it, CCharacter::Draw adds it), on
// AREA_KIND_FADE_OUT he fades to 0.7 (Matataki's fade-out floor: 15 spots on a 20-unit grid). Only Chara: every body of ours (a
// walker, players 2-6; a member drawn in the game's player's place) is a plain CCharacter no walk of retail's runs on, so it never
// faded or tinted where the game's player does. Now each town tick every loaded body takes retail's lookup at its own spot (the
// floor polygon under it, as the walk's GetFootPoly finds it), on every copy alike. DC_COOP_MUTATE=bodylight_off (twin): none.
static int TownAreaKindAt(const float *at) {
    constexpr float kReach = 8.0f;
    sceVu0FVECTOR   from = {at[0], at[1] + kReach, at[2], 1.0f};
    CCPoly         *polys;
    const int       count = GatherTownPolys(at, &polys);
    CCPoly          poly;
    sceVu0FVECTOR   hit;

    if (count > 0 && GetFootPoly(from, 2.0f * kReach, &poly, hit, polys, count, 0)) {
        return poly.attr.area_kind;
    }
    return -1; // (no polygon: the room's floor at 0, or the air; retail's walk keeps the last floor's then: none here)
}

// Retail's floor light on body, by the area kind under it (EdMoveChara's block, line for line).
static void BodyGroundLight(CCharacter *body, int area_kind) {
    sceVu0CopyVector(body->ground_ambient[0], EditMapInfo->character_ambient[0]);
    sceVu0CopyVector(body->ground_ambient[1], EditMapInfo->character_ambient[1]);
    body->ground_ambient_no = -1;
    body->fade_out = 0;

    switch (area_kind) {
        case AREA_KIND_FADE_OUT:
            body->fade_out = 1;
            break;
        case AREA_KIND_AMBIENT_0:
        case AREA_KIND_AMBIENT_1:
            body->ground_ambient_no = area_kind - 3;
            break;
        default:
            break;
    }
}


// coop-toanvis2: whether a walk from from to to gets there: her walk's MoveCheck against the town's or the room's polygons and
// the bodies in them (PartnerBodyPolys: event points, villagers; not Toan), in four-unit steps, each stopped short by less
// than a fifth. Level: the ground under to is TownGroundAt's.
static bool TownStepClear(const float *from, const float *to) {
    const float dx = to[0] - from[0];
    const float dz = to[2] - from[2];
    const int   steps = std::max(1, static_cast<int>(std::ceil(std::sqrt(dx * dx + dz * dz) / 4.0f)));
    sceVu0FVECTOR pos = {from[0], from[1], from[2], 1.0f};
    sceVu0FVECTOR step = {dx / steps, 0.0f, dz / steps, 0.0f};

    for (int i = 0; i < steps; i++) {
        CCPoly       *polys;
        int           count = GatherTownPolys(pos, &polys);
        sceVu0FVECTOR moved;
        MoveCheckInfo info;

        count += PartnerBodyPolys(pos, false, &polys[count]);
        MoveCheck(pos, step, moved, &info, polys, count, 0);
        if ((moved[0] - pos[0]) * step[0] + (moved[2] - pos[2]) * step[2] < 0.8f * (step[0] * step[0] + step[2] * step[2])) {
            return false;
        }
        pos[0] = moved[0];
        pos[2] = moved[2];
    }

    return true;
}

bool TownStepClearFrom(const float *from, const float *to) {
    return TownStepClear(from, to);
}

// coop-p2ground (Jep's 2026-10-27 run: "P2 spawning to the side of P1 can cause P2 to fall off the stairs and clip into the
// house"): spot 2 as SpawnSecondSpot picks it, on her ground. The farther side first, then the nearer, then a spot behind
// and ahead of the facing (coop-toanvis2: then ahead to each side, then farther ahead), each taken only where her walk has ground within a step of the spot's height (and put on it);
// none: the spot itself, on Toan sooner than off the edge. The same on both copies (their ground is the same).
// DC_COOP_MUTATE=aside_off_ground (twin): SpawnSecondSpot's side, wherever it lands.
// coop-toanvis2 (Jep's 2026-10-31 sweep: "Toan invisible" in the mayor's house on P2's screen, only his boots and weapon): a
// room's floor stands at 0 under every spot (TownGroundAt), walls or not, so his step aside at her merge (he came in on her
// spot) took the side along the door's wall, behind the closed door, which hid all of him but his feet. A spot is taken only
// where a walk from the spot gets to it (TownStepClear). DC_COOP_MUTATE=aside_through_wall (twin): ground alone, as before.
// coop-townstand (fx51b's town debug start: a pair joining in Queens, P2's join stand spot 2 of Toan's (1507 170 32) lay on
// the town's dungeon-entry polygon, her walk's first landing started its event 1, and her copy left for the forest at tick
// 38 with no input; Matataki's the same into Wise Owl): a spot is taken only on ground with no event of its own (ground
// kind 0), as nobody stood there to choose it. DC_COOP_MUTATE=spot_in_event (twin): any ground, as before.
void TownSecondSpot(const float *spot, float yaw, const float *other, float *out) {
    constexpr float kStep = 6.0f;

    SpawnSecondSpot(spot, yaw, other, out);
    if (Mutated("aside_off_ground")) {
        return;
    }

    const float first[3] = {out[0], out[1], out[2]};
    const float ax = kSpawnSpot * std::sin(yaw);
    const float az = kSpawnSpot * std::cos(yaw);
    // coop-toanvis2: then ahead and to each side (45 degrees), then twice as far ahead: at the mayor's door both sides are wall,
    // behind is the door and straight ahead is her.
    const float rx = first[0] - spot[0];
    const float rz = first[2] - spot[2];
    constexpr float kDiagonal = 0.70710678f;
    const float     tries[9][2] = {{first[0], first[2]},
                                   {2.0f * spot[0] - first[0], 2.0f * spot[2] - first[2]},
                                   {spot[0] - ax, spot[2] - az},
                                   {spot[0] + ax, spot[2] + az},
                                   {spot[0] + kDiagonal * (ax + rx), spot[2] + kDiagonal * (az + rz)},
                                   {spot[0] + kDiagonal * (ax - rx), spot[2] + kDiagonal * (az - rz)},
                                   {spot[0] + 2.0f * ax, spot[2] + 2.0f * az},
                                   {spot[0] + 2.0f * kDiagonal * (ax + rx), spot[2] + 2.0f * kDiagonal * (az + rz)},
                                   {spot[0] + 2.0f * kDiagonal * (ax - rx), spot[2] + 2.0f * kDiagonal * (az - rz)}};

    for (const auto &t : tries) {
        const float at[3] = {t[0], spot[1], t[1]};
        float       ground = 0.0f;
        int         kind = 0;

        if (SpawnOccupied(at, other) || !TownGroundAt(t[0], spot[1], t[1], &ground, &kind) || std::fabs(ground - spot[1]) > kStep) {
            continue;
        }
        if (kind > 0 && !Mutated("spot_in_event")) {
            std::printf("coop: spot 2 at (%.0f %.0f %.0f) is on town event %d's ground\n", at[0], ground, at[2], kind);
            continue;
        }
        if (!Mutated("aside_through_wall") && !TownStepClear(spot, at)) {
            std::printf("coop: spot 2 at (%.0f %.0f %.0f) is past a wall from (%.0f %.0f %.0f)\n", at[0], at[1], at[2], spot[0], spot[1], spot[2]);
            continue;
        }

        out[0] = t[0];
        out[1] = ground;
        out[2] = t[1];
        if (&t != &tries[0]) {
            std::printf("coop: spot 2 at (%.0f %.0f %.0f) has no ground or is past a wall: steps aside to (%.0f %.0f %.0f)\n", first[0], first[1], first[2], out[0], out[1],
                        out[2]);
        }
        return;
    }

    // coop-soakfix3: rings outward (8 ways, 2 to 12 spots out), the first spot on her ground's level, off any town event's ground and
    // reached by a walk from the spot: a dungeon gate's ground wider than the tries above (Matataki's, round the forest's way in) left
    // her on it, and her first landing there took her copy into the dungeon alone. DC_COOP_MUTATE=spot_ring_narrow (twin): the tries
    // above only, as before.
    if (!Mutated("spot_ring_narrow")) {
        for (int ring = 2; ring <= 12; ring++) {
            for (int way = 0; way < 8; way++) {
                const float angle = yaw + way * 0.785398f;
                const float t[2] = {spot[0] + ring * kSpawnSpot * std::sin(angle), spot[2] + ring * kSpawnSpot * std::cos(angle)};
                const float at[3] = {t[0], spot[1], t[1]};
                float       ground = 0.0f;
                int         kind = 0;

                if (SpawnOccupied(at, other) || !TownGroundAt(t[0], spot[1], t[1], &ground, &kind) || std::fabs(ground - spot[1]) > kStep || kind > 0 ||
                    !TownStepClear(spot, at)) {
                    continue;
                }
                out[0] = t[0];
                out[1] = ground;
                out[2] = t[1];
                std::printf("coop: spot 2 round (%.0f %.0f %.0f) is all on event ground or walls: ring %d out, at (%.0f %.0f %.0f)\n", spot[0], spot[1], spot[2],
                            ring, out[0], out[1], out[2]);
                return;
            }
        }
    }

    std::printf("coop: spot 2 has no ground round (%.0f %.0f %.0f): she stays where she stood\n", spot[0], spot[1], spot[2]);
    out[0] = spot[0];
    out[1] = spot[1];
    out[2] = spot[2];
}

void TownDebugLog() {
    static const bool enabled = CoopDebug();
    COOP_LOCAL_FN(log) static int        wait = 0;

    if (!enabled || --wait > 0) {
        return;
    }

    wait = 60;

    sceVu0FVECTOR toan;

    Chara->GetPosition(toan);
    std::printf("coop-debug: town %d p1 (%.0f %.0f %.0f) p%d (%.0f %.0f %.0f) member %d motion %d time %.1f shadows %d weapon %d propeller %.2f clock %.3f save clock %.3f\n",
                MapNo, toan[0], toan[1], toan[2], TestJoinerPlayer(), CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], CurTown().loaded, CurTown().motion,
                CurTown().body->motion_type.state.time, CurTown().shadows, (int) CurBody().weapon_loaded, PropellerTurn(CurTown().body), NowTime,
                SaveData != nullptr ? SaveData->GetNowTime() : -1.0f); // (coop-fringefix: the save's own clock beside NowTime)
    CurTown().shadows = 0;
    std::printf("coop-debug: town shadow light %.3f scene %.3f alpha %d\n", CurTown().shadow_light_y, CurTown().scene_light_y,
                CurTown().shadow_alpha);
}

// Player 2's own town camera (linked play): simulation state, stepped on both copies from pad 2's
// shared pad (right stick and R1/L1 turn it, as the town's MoveCamera turns Toan's from pad 1),
// following the partner as EdMoveChara's walk camera follows Toan, and pulled in front of the town's
// camera walls. Player 2's copy draws from it and pad 2 walks relative to it; Toan's camera is never
// touched. Couch play keeps one screen and Toan's camera.
struct TownCam {
    CCameraFollow *camera = nullptr;
    bool           ready = false;
    int            map = -1;
    float          distance = 60.0f;
    sceVu0FVECTOR  last = {0.0f, 0.0f, 0.0f, 0.0f}; // coop-xiaocam: her place on the last step, for her stride
    bool           indoor = false; // coop-herexit2: made in a room (IndoorCamInit, or her merge's room camera)
    float          swing = 0.0f;   // coop-housecam: what is left of her turn round from a wall (radians)
    int            behind = 0;     // coop-herswing: her Circle's swing round behind her, steps left (EdMoveChara's rot_count, hers)
    CCameraFollow *eye = nullptr;  // coop-townlook: its first-person view's camera (retail's ViewCamera), its own copy's draw only
};

// coop-six5 F0b: a town camera per body slot (players 3-6 walk relative to their own camera, as she does to hers: it steps on every copy
// alike, so it is the lockstep's); g_town_cam names the one of the body in scope (slot 1, hers, outside any BodyScope: as before).
TownCam  g_town_cams[coop::kMaxPlayers];
TownCam &TownCamOfScope() {
    return g_town_cams[coop::CurSlot()];
}
#define g_town_cam TownCamOfScope()
bool    g_herswing_began = false; // coop-herswing: her Circle's swing began this town tick (CoopTownView's watch)

bool Linked() {
    return NetplayHasPlayer();
}

void TownCamFollow() {
    g_town_cam.camera->SetFollow(CurTown().pos[0], CurTown().pos[1] + 14.0f, CurTown().pos[2]);
}

void TownCamInit() {
    if (g_town_cam.camera == nullptr) {
        g_town_cam.camera = new CCameraFollow(60.0f, 20.0f, 0.0f, 4.0f);
    }

    CCameraFollow *camera = g_town_cam.camera;

    camera->SetSpeed(7.0f);
    camera->FollowOn();
    camera->SetAngleSoon(MainCamera.GetAngle());
    // coop-localplay test hook (DC_COOP_TEST_HER_CAM_SKEW=S:D, the copy of local seat S, its first one only): its own camera
    // made D degrees off Toan's, as one her copy made from his camera at another tick than his copy did
    // (l-local-play-herwalk~twin: with her copy joining from its title that came only from load timing, 1 run in 3). Her
    // camera from the join's state set replaces it; DC_COOP_MUTATE=town_cam_own keeps it, and her stick then walks her
    // another way on her copy. (The seat in the value, not a player number in the code: the n-player lint.)
    COOP_LOCAL_FN(test) static int skew_seat = -1;
    COOP_LOCAL_FN(test) static int skew = 0;

    if (skew_seat < 0) {

        skew_seat = 0;
        if ((skew_seat = TestSeatOf(skew_seat)) < 0) {
            skew_seat = 0;
        }
    }
    if (skew != 0 && skew_seat == coop::LinkPlayer().n()) {
        camera->SetAngleSoon(MainCamera.GetAngle() + skew * 3.14159265f / 180.0f);
        std::printf("coop: test: her own town camera made %d degrees off Toan's (seat %d)\n", skew, skew_seat);
        skew = 0;
    }
    camera->SetDistance(MainCamera.GetDistance());
    camera->SetHeight(MainCamera.GetHeight());
    g_town_cam.distance = MainCamera.GetDistance();
    TownCamFollow();
    camera->Step(-1);
    sceVu0CopyVector(g_town_cam.last, CurTown().pos);
    g_town_cam.ready = true;
    g_town_cam.map = MapNo;
    g_town_cam.indoor = false;
    g_town_cam.swing = 0.0f;
    g_town_cam.behind = 0; // coop-herswing
}

// Her camera's turn, EdMoveChara's camera block on her camera (walls, right stick, R1/L1, distances, drift, height, the swing
// behind): from her walk (TownCamStep) and, coop-fishcam, from her fishing (CoopTownFishWalk), where retail runs the same block
// for its player with the fishing flag (EdCameraWalls then picks only the fishing area's camera walls). shallow: the ground she
// stands on lifts the camera (AREA_KIND_HIGH_CAMERA). The caller sets the follow and steps the camera.
// coop-mousecam: her town or room camera steps by her own controller this tick (CameraPadOf), so her copy's mouse turns it too.
bool g_town_cam_own = false;

float TownCamMouse(float rate, bool tilt) {
    float x = 0.0f, y = 0.0f;

    if (!g_town_cam_own || !NetplayCameraMouse(1, rate, x, y, !tilt, tilt)) {
        return 0.0f;
    }
    return tilt ? y : x;
}

void TownCamTurn(const InputPadState &pad, int shallow, int fishing) {
    CCameraFollow *camera = g_town_cam.camera;
    sceVu0FVECTOR  look = {CurTown().pos[0], CurTown().pos[1] + 14.0f, CurTown().pos[2], 1.0f};

    constexpr float  kSwingStep = 2.0f * DEG_TO_RAD;
    EdCameraWallInfo walls = {1, 1, 1, 0};

    if (!g_indoor.on && EdMoveCharaInfo.interior == 0) {
        CEditGround *ground = EdMoveCharaInfo.ground != nullptr ? EdMoveCharaInfo.ground : pEditGround;

        if (Mutated("towncam_wall_from_eye")) {
            sceVu0FVECTOR eye;
            sceVu0FVECTOR hit;
            CBoxVu0       box;
            const float   span = g_town_cam.distance + 20.0f;

            camera->GetPos(eye);
            box.max[0] = look[0] + span;
            box.min[0] = look[0] - span;
            box.max[2] = look[2] + span;
            box.min[2] = look[2] - span;
            box.max[1] = look[1] + 100.0f;
            box.min[1] = look[1] - 100.0f;
            WorkBuffer->used = 0;

            CCPoly *polys = (CCPoly *) WorkBuffer->Alloc(0x7D0);
            int     count = ground->PickUpCameraPoly(polys, box, 0xFFFF);

            camera->SetDistance(count > 0 && CheckHit(polys, count, look, eye, hit, 1, 0) >= 0 ? std::max(10.0f, DistVector(look, hit) - 3.0f)
                                                                                             : g_town_cam.distance);
        } else {
            const bool snap = Mutated("towncam_turn_snap");

            EdCameraWalls(camera, ground, shallow, fishing, snap ? 1 : 0, &walls);

            // coop-housecam test hook (DC_COOP_TEST_HER_TURN_ON_PEER=1): her camera turns round on link tick 2 of every link after
            // the first (his house-exit merge's catch-up, where train 51's at-once turn jumped her eye; tick 2, so her
            // step before it is on the same link), as a wall would turn it (t-p2-houseout-view: the turn must not move her eye
            // 15 in a frame). It reads only what a replay reproduces (the link tick), so the copy that replays her ticks
            // in the catch-up turns her on the same tick as the one that played them (coop-fx51c, 2026-11-05: as a once-only
            // latch his copy turned her while it was apart and never again in its replay: OUT OF SYNC at tick 60).
            COOP_LOCAL_FN(test) static bool       latch_left = true;
            COOP_LOCAL_FN(test) static long long  tick_was = -1;
            COOP_LOCAL_FN(test) static bool       relinked_once = false;
            const long long   tick = NetplayLinkTick();

            relinked_once = relinked_once || (tick_was >= 0 && tick < tick_was);
            tick_was = tick;


            if (walls.turned != 0 && !snap && g_town_cam.swing <= 0.0f) {
                g_town_cam.swing = 3.14159265f;
            }
        }

        if (static const bool trace = TestEnv("DC_COOP_TEST_CAMTRACE") != nullptr; trace && walls.turned != 0) {
            std::fprintf(stderr, "coop-wallcam: tick %lld turned round from a wall\n", (long long) NetplayLinkTick());
        }
    }

    // Her right stick, R1 and L1 turn her camera as EdMoveChara's turn Toan's, not into a wall beside the eye.
    float turn = Stick(pad.right_x) + TownCamMouse(0.03f, false); // (coop-mousecam)
    turn = std::clamp(turn, -1.0f, 1.0f);
    bool  drift = false;

    if ((turn > 0.0f && walls.left_clear != 0) || (turn < 0.0f && walls.right_clear != 0)) {
        camera->AddAngle(0.03f * -turn);
    }

    if (turn == 0.0f) {
        if (walls.left_clear != 0 && (pad.buttons & kInputR1) != 0) {
            camera->AddAngle(-DEG_TO_RAD);
        } else if (walls.right_clear != 0 && (pad.buttons & kInputL1) != 0) {
            camera->AddAngle(DEG_TO_RAD);
        } else {
            drift = true;
        }
    }

    // As EdMoveChara eases Toan's: back in toward the far distance, out toward the near one.
    if (camera->GetDistance() > camera_far_dist) {
        camera->AddDistance(-(camera->GetDistance() - camera_far_dist) / 10.0f);
    }

    if (camera->GetDistance() < camera_near_dist) {
        camera->AddDistance(-(camera->GetDistance() - camera_near_dist) / 10.0f);
    }

    // coop-xiaocam (Jep, 2026-10-26: "Xiao's camera doesn't adjust automatically while she moves like Toan's does"): with
    // the right stick, R1 and L1 at rest, her camera swings round behind her as she walks, as EdMoveChara's drift swings
    // Toan's: by the left stick's sideways share (half at least while she walks back toward it; toward the open side by a
    // wall), once her stride is long enough. Her stride is her last step's (she walks after her camera steps).
    // DC_COOP_MUTATE=towncam_no_drift (twin).
    sceVu0FVECTOR stride;
    const float   before = camera->next_angle;

    sceVu0SubVector(stride, CurTown().pos, g_town_cam.last);
    stride[3] = 0.0f;
    sceVu0CopyVector(g_town_cam.last, CurTown().pos);

    if (drift && !Mutated("towncam_no_drift")) {
        float lx = Stick(pad.left_x);
        float ly = Stick(pad.left_y);
        float side = lx;

        if (ly > 0.05f) {
            if (!(side < 0.0f) && side < 0.5f) {
                side = 0.5f;
            }

            if (side <= 0.0f && side > -0.5f) {
                side = -0.5f;
            }

            if (walls.left_clear == 0) {
                side = 0.5f;
            }

            if (walls.right_clear == 0) {
                side = -0.5f;
            }
        }

        side *= DistVector(stride) / EdRunSpeed(false, WalkerRunScale(CurTown())) / 2.0f; // coop-onemove: a full step, as tuned

        if (side > 0.1f && walls.left_clear != 0) {
            camera->AddAngle(2.0f * (-DEG_TO_RAD * std::clamp(lx, 0.4f, 1.0f)));
        }

        if (side < -0.1f && walls.right_clear != 0) {
            camera->AddAngle(2.0f * (-DEG_TO_RAD * std::clamp(lx, -1.0f, -0.4f)));
        }
    }

    // DC_COOP_DEBUG: her camera's angle and her facing twice a second while she walks (t-p2-town-cam's -Case drift reads it).
    if (COOP_LOCAL_FN(log) static int ticks = 0; CoopDebug() && ++ticks % 30 == 0 && DistVector(stride) > 0.0f && CurTown().body != nullptr) {
        sceVu0FVECTOR rot;

        CurTown().body->frame->GetRotation(rot);
        std::printf("coop-debug: p2 town camera drift angle %.3f (turned %.3f) facing %.3f stride %.2f stick %.2f %.2f\n", camera->next_angle,
                    camera->next_angle - before, rot[1], DistVector(stride), Stick(pad.left_x), Stick(pad.left_y));
    }

    if (walls.keep_distance != 0 && !Mutated("towncam_wall_from_eye")) {
        camera->SetDistance(camera_near_dist);
    }

    // The eye's height over her head as EdMoveChara keeps Toan's: the stick moves it only below 30, it stays between 5
    // (35 on a high-camera floor) and 60, and settles back toward the lowest. With no floor the stick took her eye under
    // the town's ground (y -136 by Norune's entrance), and her screen's light jumped as it went.
    {
        if (camera->GetHeight() < 30.0f) {
            camera->AddHeight(-std::clamp(Stick(pad.right_y) + TownCamMouse(0.04f, true), -1.0f, 1.0f)); // (coop-mousecam)
        }

        const float lowest = shallow != 0 ? 35.0f : 5.0f;

        camera->SetHeight(std::clamp(camera->GetHeight(), lowest, 60.0f));

        if (camera->GetHeight() > 5.0f) {
            camera->AddHeight(-std::clamp(0.05f * (camera->GetHeight() - lowest), 0.15f, 0.5f));
        }
    }

    // coop-herswing (Jep 11-13, P2-like-P1): her Circle held swings her camera round behind her, as Toan's walk swings his: retail's
    // EdMoveChara block, split out by recipe (EdCameraSwingBehind) and run here on her camera and her own count (TownCam::behind,
    // simulation state: TownSync::cam_behind), never the game camera's (EdMoveCharaRotCount, the walker's). Her pad is already
    // empty under her menus, pause, Georama and talks (above), as keylock empties his.
    if (!g_indoor.on && CurTown().body != nullptr && CurTown().body->frame != nullptr) { // (retail's: outdoors only)
        sceVu0FVECTOR facing;

        CurTown().body->frame->GetRotation(facing);
        const int before = g_town_cam.behind;

        EdCameraSwingBehind(camera, facing[1], (pad.buttons & kInputCircle) != 0 ? 1 : 0, walls.left_clear, walls.right_clear, &g_town_cam.behind);
        if (before == 0 && g_town_cam.behind > 0) {
            g_herswing_began = true;
            std::fprintf(stderr, "coop-town: p%d's camera swings round behind her (her Circle), link tick %lld\n", coop::OwnPlayer().n(), (long long) NetplayLinkTick());
        }
    }

    if (g_town_cam.swing > 0.0f) {
        const float step = std::min(g_town_cam.swing, kSwingStep);

        camera->AddAngle(step);
        g_town_cam.swing -= step;
    }

}

// coop-wave3 part 2: her camera's pad: her own controller as read now on her copy (the right stick, R1, L1, L2; NetplayCameraPad),
// the agreed pad elsewhere and while her pad is held.
InputPadState CameraPadOf(const InputPadState &pad, bool held) {
    InputPadState own;

    g_town_cam_own = !held && NetplayCameraPad(1, own); // (coop-mousecam: her own camera this tick)
    return g_town_cam_own ? own : pad;
}

void TownCamStep(const InputPadState &pad) {
    if (!g_town_cam.ready || g_town_cam.map != MapNo) {
        TownCamInit();
    }

    CCameraFollow *camera = g_town_cam.camera;
    sceVu0FVECTOR  look = {CurTown().pos[0], CurTown().pos[1] + 14.0f, CurTown().pos[2], 1.0f};

    // coop-pt1109b (Jep's 2026-11-09 playtest: "both outside: P2's camera doesn't move in when she talks to a villager, his does"): her
    // talk's camera (EdTalkMode, given hers) has her follow off and sits at the talk's offsets; it only steps (retail's TalkCamera Step(1)).
    if (TalkerFor talker(coop::BodyPlayerNo().n()); CoopTownHerTalkCamera() != nullptr) { // (stepped by her talk's own step: CoopTownHerTalkStepOut; R3 S7b item 4: the walker's own talk: a talking walker is held, so meaning only)
        return;
    }

    // coop-housecam test hook (DC_COOP_TEST_HER_CAM_SPIN=T:D, set on both copies): from link tick T her camera turns D degrees
    // each step, as R1 held would, round every wall by where she stands (t-p2-house-cam).
    COOP_LOCAL_FN(test) static int   spin_from = -2;
    COOP_LOCAL_FN(test) static float spin = 0.0f;

    if (spin_from == -2) {
        const char *value = TestEnv("DC_COOP_TEST_HER_CAM_SPIN");

        spin_from = -1;
        if (value != nullptr && std::sscanf(value, "%d:%f", &spin_from, &spin) != 2) {
            spin_from = -1;
        }
    }
    if (spin_from >= 0 && NetplayLinkTick() >= spin_from) {
        camera->AddAngle(spin * DEG_TO_RAD);
    }

    // Her camera walls are EdMoveChara's, on her camera (coop-housecam; Jep, 2026-11-04: "I would prefer P2+ to operate as
    // closely as possible to P1 does in the decompile"): EdCameraWalls slides the eye along a wall behind her, keeps it from
    // turning into one beside it, holds it over the floor, and under half the near distance turns it round. Toan's turns at
    // once; hers swings round kSwingStep a step (train 51: at once it moved her eye 105 in a frame as she walked by a wall
    // before his house-exit merge; the merge rows hold her eye under 15 and her view under 3 degrees a frame). The swing is
    // simulation state (TownSync::cam_swing). Before this her camera had its own wall ray only (coop-campulse, coop-housecam's
    // first turn): the eye sat at the back of her head by a house, then turned at once, then spun where both sides were close.
    // DC_COOP_MUTATE=towncam_turn_snap (twin): her turn at once, as Toan's.
    // DC_COOP_MUTATE=towncam_wall_from_eye (t-p2-wall-cam~twin): her old wall ray to the stepped eye (coop-campulse's twin).
    TownCamTurn(pad, CurTown().high_camera ? 1 : 0, 0);
    TownCamFollow();
    camera->Step(1);

    // coop-campulse (DC_COOP_TEST_CAMTRACE): each step her camera's distance (full, and as the walls left it), how far the
    // stepped eye is from her head, and whether a camera wall stands between them ("behind 1": t-p2-house-cam's mode).
    if (static const bool trace = TestEnv("DC_COOP_TEST_CAMTRACE") != nullptr; trace) {
        sceVu0FVECTOR stepped;
        int           behind = 0;

        camera->GetPos(stepped);
        if (!g_indoor.on && EdMoveCharaInfo.interior == 0) {
            CEditGround  *ground = EdMoveCharaInfo.ground != nullptr ? EdMoveCharaInfo.ground : pEditGround;
            CBoxVu0       box;
            sceVu0FVECTOR hit;
            const float   span = DistVector(stepped, look) + 20.0f;

            box.max[0] = look[0] + span;
            box.min[0] = look[0] - span;
            box.max[2] = look[2] + span;
            box.min[2] = look[2] - span;
            box.max[1] = look[1] + 100.0f;
            box.min[1] = look[1] - 100.0f;
            WorkBuffer->used = 0;

            CCPoly *polys = (CCPoly *) WorkBuffer->Alloc(0x7D0);
            int     count = ground->PickUpCameraPoly(polys, box, 0xFFFF);

            behind = count > 0 && CheckHit(polys, count, look, stepped, hit, 1, 0) >= 0 ? 1 : 0;
        }
        std::fprintf(stderr, "coop-wallcam: tick %lld at (%.1f %.1f %.1f) full %.1f wall %.1f eye %.2f angle %.3f height %.1f swing %.2f behind %d eye at (%.1f %.1f %.1f)\n",
                     (long long) NetplayLinkTick(), CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], camera_near_dist, camera->GetDistance(),
                     DistVector(stepped, look), camera->next_angle, camera->GetHeight(), g_town_cam.swing, behind, stepped[0], stepped[1], stepped[2]);
    }
}
} // namespace
} // namespace coop

namespace dc::game {
int EdInCameraMarkerAt(const float *pos, int eye_of, float *eye); // edit_in.cpp (coop-inbuild)
void EdInCameraRetake();                                          // edit_in.cpp (coop-doorflash)
int EdInDoorAt(const float *pos, const float *rot);
bool EdInDoorPose(float *pos, float *rot);
int  EdInLandings(float (*out)[3], int most); // v0.4 item 14
void EdInLeaveByDoor(int link_id);
void EdInOpenDoorBy(int link_id); // coop-housefade
int  EdInDoorOpenPose(int link_id, float *position, float *rotation, int *sound); // coop-pt1106-batch
void EdDoorOpenSe(int door_no, float *position);
void EdFadeIn(int frames, float red, float green, float blue);
void EdFadeOut(int frames, float red, float green, float blue);
void EdFadeStep();
int  EdFadeOutCheck();
void EdInDoorsLog(); // coop-p2doors
} // namespace dc::game

void CoopDoorBodyFollow(dc::game::CCharacter *body, bool step = true); // coop-dooranim (by GameBodyDraw)

static bool FishBodyIs(dc::game::CCharacter *body); // coop-gorofish (below, outside coop: EventFollow reads it)

namespace coop {
namespace {

// coop-inbuild: her camera indoors starts from the room's (Toan's): its angle, distance and height.
void IndoorCamInit() {
    if (g_town_cam.camera == nullptr) {
        g_town_cam.camera = new CCameraFollow(60.0f, 20.0f, 0.0f, 4.0f);
    }

    CCameraFollow *camera = g_town_cam.camera;
    CCameraFollow *room = g_indoor.room;

    camera->SetSpeed(7.0f);
    camera->FollowOn();
    camera->SetAngleSoon(room->GetAngle());
    camera->SetDistance(room->GetDistance());
    camera->SetHeight(room->GetHeight());
    g_town_cam.distance = room->GetDistance();
    g_town_cam.swing = 0.0f;
    g_town_cam.behind = 0; // coop-herswing
    CurTown().marker = -1;
    CurTown().marker_hold = 0;
    TownCamFollow();
    camera->Step(-1);
    g_town_cam.ready = true;
    g_town_cam.map = MapNo;
    g_town_cam.indoor = true;
}

// Her camera indoors, as the room's is Toan's: in a room with fixed camera markers, the eye of the marker whose box she
// stands in (held 20 ticks before it changes, as SetCameraPos holds his) looking at her; else it follows her, turned by
// her right stick, R1 and L1. Both copies step it alike from pad 2's shared pad; her copy draws from it.
void IndoorCamStep(const InputPadState &pad) {
    CCameraFollow *camera = g_town_cam.camera;
    const float   *who = CurTown().pos;
    sceVu0FVECTOR  toan;

    // (opt8 test hook DC_COOP_TEST_ROOM_FOLLOW_CAM=1, w-indoor -FollowCam: the room's camera markers left out, her camera on its follow branch as
    // in a room without markers; the mayor's house, the room talk rows' room, has them)
    static const bool follow_only = TestEnvOn("DC_COOP_TEST_ROOM_FOLLOW_CAM");
    const int         inside = g_indoor.markers && !follow_only ? EdInCameraMarkerAt(who, -1, nullptr) : -1;

    if (follow_only) {
        CurTown().marker = -1;
    }

    if (inside >= 0) {
        if (CurTown().marker < 0 || CurTown().marker_hold <= 0) {
            CurTown().marker = inside;
            CurTown().marker_hold = 0;
        }

        if (inside == CurTown().marker) {
            CurTown().marker_hold = 20;
        } else {
            CurTown().marker_hold--;
        }
    }

    sceVu0FVECTOR eye;

    camera->GetPos(eye);

    if (CurTown().marker >= 0) {
        EdInCameraMarkerAt(who, CurTown().marker, eye);

        sceVu0FVECTOR look = {CurTown().pos[0], CurTown().pos[1] + 17.0f, CurTown().pos[2], 1.0f};

        camera->FollowOff();
        camera->SetPos(eye);
        camera->SetRef(look);
        camera->SetNextPos(nullptr, eye[0], eye[1], eye[2]);
        camera->SetNextRef(nullptr, look[0], look[1], look[2]);
    } else {
        const float turn = std::clamp(Stick(pad.right_x) + TownCamMouse(0.03f, false), -1.0f, 1.0f); // (coop-mousecam)

        camera->FollowOn();
        camera->AddAngle(0.03f * -turn);

        if (turn == 0.0f) {
            if ((pad.buttons & kInputR1) != 0) {
                camera->AddAngle(-DEG_TO_RAD);
            }

            if ((pad.buttons & kInputL1) != 0) {
                camera->AddAngle(DEG_TO_RAD);
            }
        }

        TownCamFollow();
    }

    camera->Step(1);
}

SpawnStand g_room_stand; // coop-localfix: her stand from a merge inside this room (TownMergedIndoors), for PlaceInRoom

// coop-inbuild: indoors she starts a step into the room before Toan, who stands where the door brought him, facing in.
void PlaceInRoom() {
    sceVu0FVECTOR at;
    sceVu0FVECTOR rotation;
    constexpr float kAhead = 12.0f;

    Chara->GetPosition(at);
    Chara->GetRotation(rotation);

    // coop-localfix: a merge inside (she came in by the door while he was in the room): where her own copy had her, the
    // host's stand on both copies, not beside Toan.
    if (g_room_stand.set) {
        g_room_stand.set = false;
        CurTown().pos[0] = g_room_stand.pos[0];
        CurTown().pos[1] = g_room_stand.pos[1];
        CurTown().pos[2] = g_room_stand.pos[2];
        CurTown().pos[3] = 1.0f;

        if (SpawnOccupied(at, CurTown().pos)) {
            float spot[3];

            TownSecondSpot(CurTown().pos, g_room_stand.yaw, at, spot);
            CurTown().pos[0] = spot[0];
            CurTown().pos[1] = spot[1];
            CurTown().pos[2] = spot[2];
        }

        CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
        CurTown().body->frame->SetPosition(CurTown().pos);
        CurTown().body->frame->SetRotation(0.0f, g_room_stand.yaw, 0.0f);
        CurTown().body->SetPosition(CurTown().pos);
        CurTown().body->SetRotation(0.0f, g_room_stand.yaw, 0.0f);
        g_indoor.ticks = 0;
        std::printf("coop: P%d placed in the room %s where she stood (the merge) at (%.0f %.0f %.0f), Toan at (%.0f %.0f %.0f)\n", coop::CurSlot() + 1, EdInteriorName,
                    CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], at[0], at[1], at[2]);
        return;
    }

    CurTown().pos[0] = at[0] + kAhead * sinf(rotation[1]);
    CurTown().pos[1] = at[1];
    CurTown().pos[2] = at[2] + kAhead * cosf(rotation[1]);
    CurTown().pos[3] = 1.0f;
    CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
    CurTown().body->frame->SetPosition(CurTown().pos);
    CurTown().body->frame->SetRotation(0.0f, rotation[1], 0.0f);
    CurTown().body->SetPosition(CurTown().pos);
    CurTown().body->SetRotation(0.0f, rotation[1], 0.0f);
    g_indoor.ticks = 0;
    std::printf("coop: P%d placed in the room %s at (%.0f %.0f %.0f), Toan at (%.0f %.0f %.0f)\n", coop::CurSlot() + 1, EdInteriorName, CurTown().pos[0], CurTown().pos[1],
                CurTown().pos[2], at[0], at[1], at[2]);

    if (CoopDebug()) {
        EdInDoorsLog(); // coop-p2doors
    }
}

// DC_COOP_DEBUG: indoors once a second, both players and her camera (the inbuild tests read it).
void IndoorDebugLog() {
    static const bool enabled = CoopDebug();
    COOP_LOCAL_FN(log) static int        wait = 0;

    if (!enabled || --wait > 0) {
        return;
    }

    wait = 60;

    sceVu0FVECTOR toan;
    sceVu0FVECTOR eye = {0.0f, 0.0f, 0.0f, 0.0f};

    Chara->GetPosition(toan);

    if (g_town_cam.ready) {
        g_town_cam.camera->GetPos(eye);
    }

    const coop::MaybePlayer her = coop::PlayerFromWire(NetplayPairPartner()); // (the pair partner's, whoever: "her" pad of the debug line)
    InputPadState           routed = {};
    InputPadState           synced = {};

    NetplayJoinerPad(her, routed); // (coop-onepath S3: her lane)
    NetplayPlayerPad(her, synced);
    std::printf("coop-debug: drawn eye (%.0f %.0f %.0f) ref (%.0f %.0f %.0f) from %s\n", g_drawn_eye[0], g_drawn_eye[1], g_drawn_eye[2], g_drawn_ref[0], g_drawn_ref[1], g_drawn_ref[2], g_town_view.own ? "her camera" : "the game's");
    std::printf("coop-debug: indoors %s p1 (%.1f %.1f %.1f) p%d (%.1f %.1f %.1f) motion %d stick (%.2f %.2f) pad %d %d synced %d %d room mode %d marker %d eye (%.0f %.0f %.0f)\n",
                EdInteriorName, toan[0], toan[1], toan[2], TestJoinerPlayer(), CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], CurTown().motion, g_indoor.stick[0], g_indoor.stick[1],
                routed.left_x, routed.left_y, synced.left_x, synced.left_y, g_indoor.mode, CurTown().marker, eye[0], eye[1], eye[2]);
}

// Test hook (DC_COOP_TOWN_WARP=tick:x:z[:x2:z2]): on the tick-th walking tick after the partner's last (re)load (a resync
// reloads the town on both copies, so a late joiner counts from the same tick as the host), Toan to (x, z) and the partner beside
// him (or to (x2, z2)), both a little above the ground, as a long run there would leave them. Both linked copies read
// the same value, so it is the same move on both.
// coop-drawwrite (tests): DC_COOP_TEST_VILLAGERS_OUT=T:x:z:x2:z2: on press-clock tick T (DC_COOP_MENUPRESS's, alike on both
// copies) the town's villagers come out, as a built Norune's residents stand (a fixture's Norune places none): every one set up is
// placed, standing (initial_motion 0, no house asked) and drawn; the first at (x z), the second at (x2 z2) (at Toan's height), the
// rest where they were set up. Both copies do it on the same tick from the same state. "coop: test: villager N out at (x z), ..." each.
// coop-herscreen: a sixth field 1 (T:x:z:x2:z2:1): the first two walk instead (retail's wandering villager, initial_motion 1).
static void VillagersOutForTest() {
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_VILLAGERS_OUT"));
    COOP_LOCAL_FN(test) static bool done = false;
    int         at = -1;
    int         walk = 0;
    float       spot[2][2] = {};

    if (spec == nullptr || done || Chara == nullptr ||
        std::sscanf(spec, "%d:%f:%f:%f:%f:%d", &at, &spot[0][0], &spot[0][1], &spot[1][0], &spot[1][1], &walk) < 5 || (int) NetplayTestPressClock() != at) {
        return;
    }
    done = true;
    int           n = 0;
    sceVu0FVECTOR toan;

    Chara->GetPosition(toan);
    for (int i = 0; i < 10; i++) {
        CNPCharacter  &v = EdVillager[i];
        VILLAGER_INFO &info = EdVillagerInfo[i];

        if (v.initialized == 0 || v.frame == nullptr || v.villager_id < 0) {
            continue;
        }
        sceVu0FVECTOR at_pos;

        v.GetPosition(at_pos);
        if (n <= 1) {
            at_pos[0] = spot[n][0];
            at_pos[1] = toan[1];
            at_pos[2] = spot[n][1];
        }
        at_pos[3] = 1.0f;
        info.placed = 1;
        info.initial_motion = n <= 1 && walk != 0 ? 1 : 0;
        v.event_status = info.initial_motion;
        info.character_no = -1;
        sceVu0CopyVector(info.position, at_pos);
        v.draw_enabled = true;
        v.ClearSeq();
        v.SetMotion(0, 0);
        v.SetPosition(at_pos);
        std::fprintf(stderr, "coop: test: villager %d out at (%.0f %.0f), link tick %lld\n", i, at_pos[0], at_pos[2], (long long) NetplayLinkTick());
        n++;
    }
}

void TownWarpForTest() {
    // DC_COOP_TOWN_CLOCK=tick:time: on that tick (the same count), the town clock to time (0 to 12; a period changes at
    // 2.5, 5.5, 8.5 and 11.5), so a test reaches a change of the time of day in seconds.
    // coop-warmconvert (WS7, t-geoview): the three switches are a job's own on a warm pair (COOP_TEST_SWITCH).
    COOP_TEST_SWITCH(const char *, clock, TestEnv("DC_COOP_TOWN_CLOCK"));
    int tick = ++g_town_warp_ticks;
    int                clock_at = 0;
    float              time = 0.0f;
    // coop-georamafix: DC_COOP_TOWN_WARP_PRESS=1: the warps' ticks on the press clock (DC_COOP_MENUPRESS's, alike on both copies
    // after a fixture's load, which this count is not: it runs from each copy's own partner load), -1 before it starts.
    // coop-fx51c: the clock's tick too (n-time-event -Fixture: dusk on the fixture, both copies on one tick).
    COOP_TEST_SWITCH(bool, on_press, TestEnvOn("DC_COOP_TOWN_WARP_PRESS"));

    if (on_press) {
        tick = (int) NetplayTestPressClock();
    }

    if (clock != nullptr && std::sscanf(clock, "%d:%f", &clock_at, &time) == 2 && tick == clock_at) {
        NowTime = time;
        SaveData->SetNowTime(time);
        std::printf("coop: town clock test at tick %d: clock to %.3f\n", clock_at, time);
    }

    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TOWN_WARP"));

    int               at = 0;
    float              x = 0.0f, z = 0.0f, x2 = 0.0f, z2 = 0.0f;

    // DC_COOP_TOWN_WARP_UNTIL_FLOOR=1: no warp once the party has reached a floor past the first (its gate taken): back in town the count starts
    // again at the copies' merge, and the row's walk into the cave ran a second time (the save's own word, alike on every copy).
    COOP_TEST_SWITCH(bool, until_floor, TestEnvOn("DC_COOP_TOWN_WARP_UNTIL_FLOOR"));

    if (spec == nullptr || (until_floor && UserStatus != nullptr && UserStatus->floor_reached[0] >= 1)) {
        return;
    }

    // coop-georama-pt: more warps after the first, ';' between them (t-p2-georama-on -Case p2-beside-toan: Toan onto the part
    // she put down); a later one with no x2:z2 moves Toan alone.
    const char *entry = spec;
    int         index = 0;
    int         fields = 0;

    for (; entry != nullptr; index++) {
        fields = std::sscanf(entry, "%d:%f:%f:%f:%f", &at, &x, &z, &x2, &z2);

        if (fields >= 3 && tick == at) {
            break;
        }

        entry = std::strchr(entry, ';');
        entry = entry != nullptr ? entry + 1 : nullptr;
    }

    if (entry == nullptr) {
        return;
    }

    if (index > 0 && fields < 5) {
        sceVu0FVECTOR toan_to = {x, 20.0f, z, 1.0f};

        Chara->SetPosition(toan_to);
        Chara->frame->SetPosition(toan_to);
        Chara->Step();
        std::printf("coop: town warp test at tick %d: Toan alone to (%.0f %.0f)\n", at, x, z);
        return;
    }

    sceVu0FVECTOR to = {x, 20.0f, z, 1.0f};

    Chara->SetPosition(to);
    Chara->frame->SetPosition(to);
    Chara->Step();

    if (fields >= 5) {
        sceVu0FVECTOR p2 = {x2, 20.0f, z2, 1.0f};

        sceVu0CopyVector(CurTown().pos, p2);
        CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
        CurTown().has_ground = false;
        CurTown().airborne = 0;
    } else {
        if (CurTown().body != nullptr) {
            PlaceBesideToan("warp test");
        }
    }

    std::printf("coop: town warp test at tick %d: Toan to (%.0f %.0f)\n", at, x, z);
    CoopWorldsTestGameFlags(); // (DC_WORLDS_TEST_GAME_FLAG, as the other test warps set it: test_notoan's lobby row, 103 floor 1's story seen)
}

} // namespace

// coop-camjump: the game camera's walk steps since the split handed it her eye (CoopTownStep reports its first), and that eye.
namespace {
int           g_split_cam_check = 0;
COOP_LOCAL(g_split_cam_check, "this copy's drawing: what it drew and how (presentation)");
sceVu0FVECTOR g_split_cam_eye = {};
COOP_LOCAL(g_split_cam_eye, "this copy's drawing: what it drew and how (presentation)");
// coop-pt1111i: her talk ran at the split: the walking circle the game camera takes on the next town tick (SplitTalkCircleTick)
struct SplitTalk {
    bool  on = false;
    float distance = 0.0f, height = 0.0f, angle = 0.0f;
};
SplitTalk g_split_talk;
} // namespace

// coop-worlds: player 2's copy staying in town: Toan, the town's player, stands where the partner stood.
void TownCamPose(CCameraFollow &to); // (below)

// coop-storyreturn: this copy goes apart for its own catch-up (CoopWorldsTick): its own player's body (players 2-6) keeps its place for its
// next load here. The catch-up's member change puts the body away on every copy on one tick (StepTownWalkers: its player plays nowhere in
// the lockstep), this copy's too, and the link's end loads it again here as a first load, beside Toan: TownApartInPlace then stood the game's
// player at his place, not its own (the storyresync row's player 2 on his finished windmill, its scene started apart, back only after it).
// A load keeps a given place (TownLoad's `given`) or TownApartInPlace spends it.
void TownOwnPlaceKeptApart() {
    const coop::MaybePlayer own = coop::OwnPlayer();

    if (!own.joiner()) {
        return; // (player 1's copy: the game's player is its own already)
    }
    coop::BodyScope scope(own.get().slot());

    if (CurTown().map != MapNo || (CurTown().loaded < 0 && !CurTown().visible && CurTown().body == nullptr)) {
        return;
    }
    if (CurTown().body != nullptr && CurTown().body->frame != nullptr) {
        sceVu0FVECTOR rotation;

        CurTown().body->frame->GetRotation(rotation);
        CurTown().given_yaw = rotation[1];
    }
    CurTown().place_given = true;
    std::fprintf(stderr, "coop-town: player %d goes apart for its catch-up: its body's place (%.0f %.0f %.0f) kept for its next load here\n", coop::CurSlot() + 1,
                 CurTown().pos[0], CurTown().pos[1], CurTown().pos[2]);
}

bool TownPlacePlayerAtPartner(float *out) {
    TownScopeIf own(TownOwnPlayer()); // (R3 S11 town: this copy's own player: the game's Toan takes its body's place at the split)
    // Issue 333 (Jep): or its body is put away with its place kept (TownOwnPlaceKeptApart: the catch-up's member change), as when player 1 builds or
    // has paused and nothing has loaded it again: the game's player takes that place all the same. Refused, this copy played on at Toan's place and
    // came back standing on him, moved off him on the others' copies alone: out of sync again, and again. DC_COOP_MUTATE=kept_place_unused (twin).
    const bool kept = CurTown().loaded < 0 && CurTown().place_given && CurTown().map == MapNo && !Mutated("kept_place_unused");

    if (Chara == nullptr || Chara->frame == nullptr || (CurTown().loaded < 0 && !kept)) {
        return false;
    }

    Chara->SetPosition(CurTown().pos);
    Chara->frame->SetPosition(CurTown().pos);
    CurTown().place_given = false; // (coop-storyreturn: a place kept for a load the body had no need of is spent here)

    // coop-localfix (Jep's 2026-10-26 retests: "P2 still turns and faces towards the house, and the camera still looks in
    // that direction" as P1 goes in): her facing too, not Toan's (he faced his door), and her skin and camera follow it.
    // DC_COOP_MUTATE=split_faces_his (twin): Toan's facing, as before.
    if (CurTown().body != nullptr && CurTown().body->frame != nullptr) {
        sceVu0FVECTOR rotation;
        sceVu0FVECTOR his;

        CurTown().body->frame->GetRotation(rotation);
        Chara->frame->GetRotation(his);
        if (!Mutated("split_faces_his")) {
            Chara->SetRotation(0.0f, rotation[1], 0.0f);
            Chara->frame->SetRotation(0.0f, rotation[1], 0.0f);
        }

        sceVu0FVECTOR now;

        Chara->frame->GetRotation(now);
        std::printf("coop: her facing at the split %.2f (hers %.2f, Toan's %.2f)\n", now[1], rotation[1], his[1]);
    }
    Chara->Step();

    // coop-localfix (Jep's 2026-10-26 retests: "P2s camera still jumps when P1 enters the house"): the game camera on her copy, his
    // until here, takes her camera's pose, so her screen does not swing from his door to her. Apart, it is hers alone.
    // DC_COOP_MUTATE=split_cam_his (twin): it follows her from his, as before.
    if (g_town_cam.ready && !Mutated("split_cam_his")) {
        TownCamPose(MainCamera);
        // coop-camjerk2 (Jep, 2026-10-27: her camera still jumped as Toan went into the mayor's house while she stood in town):
        // and the point it circles, its distance and its height, hers too. Left at his door, the game camera's next step
        // pulled her eye some 90 toward it in one frame, and it slid back to her over the next 50.
        // DC_COOP_MUTATE=split_follow_his (twin): the pose alone, as before.
        if (!Mutated("split_follow_his")) {
            CCameraFollow *hers = g_town_cam.camera;

            MainCamera.SetFollow(hers->follow[0], hers->follow[1], hers->follow[2]);
            // coop-camjump (onher-hostsends, 2026-10-27: her view turned 164 degrees in a frame as he went in, she on the porch):
            // the circle of the eye on her screen, measured from the point it circles, not her camera's targets. Her wall rule
            // keeps her distance 3 nearer than a wall and her eye eases onto it, so beside the porch her target was 34.3 while
            // her eye stood 37.6 off. The game camera's first walk step reads a distance under half its near one (35) beside
            // a wall as boxed in and turns round to the far side at once (EdMoveChara: distance 70, height 10, half a turn).
            // From her eye it has no step to take, and its own wall rule measures the wall where it is.
            // DC_COOP_MUTATE=split_cam_targets (twin): her camera's distance, height and angle, as before.
            sceVu0FVECTOR eye;

            hers->GetPos(eye);
            const float dx = eye[0] - hers->follow[0];
            const float dz = eye[2] - hers->follow[2];

            // coop-pt1111i (Jep's 11-11 playtest item 16, P2's side: "a jump"; the tester's log 9297-9317: her talk ended apart just after he
            // went in, "the game camera's first step after the split moved her eye 94.1 (distance 70.0 height 9.8)", her view 156.8 degrees in a
            // frame): with her talk running her camera is the talk's (EdTalkMode, follow off, 24 from her), and its eye circle is no walking one.
            // Handed that, the game camera stood 24 off through the talk the split made the game's, and the walk after it read that beside a wall
            // as boxed in and turned round at once (EdCameraWalls: under 35, distance 70, height 10, half a turn). Retail's game camera keeps its
            // walking circle through a talk. This frame is still the walk's (the split comes in its step, and the town draws the game camera
            // after it), so the game camera takes the talk's pose here as before; from the next town tick, when retail's talk mode draws from
            // its own talk camera, it takes the circle her camera walked with (its distance, height and angle: a talk leaves them) and stands
            // on it (SplitTalkCircleTick). The talk's end then cuts to the walking camera, as retail's does.
            // DC_COOP_MUTATE=split_talk_circle (twin): the talk's eye circle kept, as before.
            g_split_talk.on = [] { TalkerFor talker(ViewTalker()); return CoopTownHerTalkCamera() != nullptr; }() && !Mutated("split_talk_circle"); // (R3 S7b item 4: this copy's own talk)
            g_split_talk.distance = hers->distance;
            g_split_talk.height = hers->height;
            g_split_talk.angle = hers->GetAngle();

            if (Mutated("split_cam_targets")) {
                MainCamera.SetDistance(hers->distance);
                MainCamera.SetHeight(hers->height);
            } else {
                MainCamera.SetDistance(std::sqrt(dx * dx + dz * dz));
                MainCamera.SetHeight(eye[1] - hers->follow[1]);
                MainCamera.SetAngleSoon(std::atan2(dx, dz));
            }

            g_split_cam_check = 1;
            sceVu0CopyVector(g_split_cam_eye, eye);
            std::fprintf(stderr, "coop-town: the split hands the game camera distance %.1f height %.1f (her eye %.1f off, her camera's target %.1f)\n",
                         MainCamera.distance, MainCamera.height, std::sqrt(dx * dx + dz * dz), hers->distance);
        }

        if (TestEnv("DC_COOP_TEST_CAMTRACE") != nullptr) {
            std::fprintf(stderr, "coop-splittrace: the split's pose: game camera dist %.1f h %.1f angle %.2f follow (%.1f %.1f %.1f)\n",
                         MainCamera.distance, MainCamera.height, MainCamera.angle, MainCamera.follow[0], MainCamera.follow[1], MainCamera.follow[2]);
        }
    }

    // coop-doorflash (Jep, 2026-10-27, both in the mayor's house: "the moment P1 opens the door to leave, P2's screen shows
    // something other than her view for about one frame"): inside a building her screen goes to the room's camera once the
    // link is down, not the town's, and the room's was his: posed on his marker at the door, looking at Toan there. It takes
    // her camera's state, and its marker hold lets go, so its next step takes the marker of the box she stands in.
    if (g_town_cam.ready && g_town_cam.indoor && EdInteriorFlag != 0 && g_indoor.room != nullptr) {
        constexpr std::size_t from = offsetof(CCameraFollow, pos);

        std::memcpy(reinterpret_cast<unsigned char *>(g_indoor.room) + from, reinterpret_cast<const unsigned char *>(g_town_cam.camera) + from,
                    sizeof(CCameraFollow) - from);
        EdInCameraRetake();
        std::printf("coop: the room's camera takes hers at the split\n");
    }

    for (int i = 0; i < 3; i++) {
        out[i] = CurTown().pos[i];
    }

    return true;
}

// coop-town: player 2's own Georama starts from her camera (its angle, eye and look), else Toan's.
void TownCamPose(CCameraFollow &to) {
    TownScopeIf own(TownOwnPlayer()); // (R3 S11 town: this copy's own player's camera)
    CCameraFollow *from = g_town_cam.ready ? g_town_cam.camera : &MainCamera;
    sceVu0FVECTOR  at;

    to.SetAngleSoon(from->GetAngle());
    from->GetPos(at);
    to.SetPos(at);
    from->GetRef(at);
    to.SetRef(at);
}

// coop-town: player 2 leaves her Georama where its cursor stood; her camera follows her there.
void TownPlacePartner(const float *at) {
    for (int i = 0; i < 3; i++) {
        CurTown().pos[i] = at[i];
        CurTown().velocity[i] = 0.0f;
    }

    CurTown().has_ground = false;
    CurTown().airborne = 0;

    if (g_town_cam.ready) {
        TownCamFollow();
        g_town_cam.camera->Step(-1);
    }
}

// coop-worlds: player 2's copy while apart plays her own member. The game's player there is Toan (the
// town has only him), so he walks unseen and her model is drawn where he is, in his place. Drawing only.
bool g_town_skin = false;
bool g_town_skin_said = false; // its log line, once per time drawn (TownSkinSaidStep)
COOP_LOCAL(g_town_skin_said, "this copy's log lines");

// R3 S2b (Jep 11-28, same rules for everyone): the player a joiner copy's skin is, its own player (2-6), and the slot it lives in, that
// player's own. It was player 2's member in slot 1 whatever the copy's player: player 3's copy apart drew player 2's member as itself, and
// in a game of the host and player 3 (slot 1 not in play) its skin in a house was stepped where nothing draws it. Player 2's event carried
// through a merge (CoopTownSwapDeferred: the game's player is hers on every copy) is the deferred talk's own player, g_defer.player
// (coop-issuesweep: it was player 2's by number; nothing steps a skin under the defer today, so no behaviour changes).
// DC_COOP_MUTATE=town_skin_two (twin): player 2's in slot 1, as before.
static int SkinPlayer() {
    const int own = CoopTownSwapDeferred() ? CoopTownSwapDeferPlayer() : coop::OwnPlayer().n();

    return own < 2 || own > coop::kMaxPlayers || Mutated("town_skin_two") ? 2 : own;
}

static int SkinSlot() {
    return coop::PlayerSlot(SkinPlayer());
}

// coop-samerules: whether player n's (2-6) town body plays on this copy: player 2's whenever the town steps her (her own checks inside her
// step: presence, apart), players 3-6's while they are in this lockstep (NetplaySeatPlays: its 3-6 boundary is the star catch-up's,
// review-1123-fold-fable). The one test every per-body loop of the town reads.
static bool TownBodyPlays(int player) {
    return NetplayJoinerPlays(coop::PlayerFromWire(player)); // (coop-onepath S1: one rule for every joiner)
}

// coop-samerules: the side of a door town body slot (1-5) last stepped on, its walker's own (Town::indoor; R3 S7b: player 2's
// too, it was g_indoor.was, her room state's).
static bool TownBodyIndoor(int slot) {
    return g_towns[slot].indoor;
}

// coop-foldwalk: its step crossed a door: the side it now stands on (Town::indoor, every walker's: R3 S7b)
static void TownBodyIndoorSet(int slot, bool indoors) {
    g_towns[slot].indoor = indoors;
}

// coop-samerules (the six-player game's desync, 11-24: Toan's place parted between the two PCs at tick 300): nothing a copy alone has (a
// body's model, its texture block, whether it was drawn) may reach a wall, a walk or a place. Each walker's presence here is its last
// step's own mark (Town::stood: cleared as its step begins, set where the step stands or moves it), on this side of a door: the same on
// every copy, as the steps are the lockstep's. Player 2's as players 3-6's (her copy's skin apart is hers alone: she is not a body there).
// DC_COOP_MUTATE=town_wall_visible (twin): players 3-6 by Town::visible, as before (and the walls from the body's own model, below).
static bool TownBodyPresent(int slot) {
    const TownWalker &walker = g_towns[slot];

    if (!TownBodyPlays(slot + 1) || TownBodyIndoor(slot) != (EdInteriorFlag != 0)) {
        return false;
    }
    // (coop-walls6: not by the copy set, NetplayCopyPlays: a star pane's copy set leaves out its own PC's main copy, player 2, while the
    // other copies count it: the traces of 11-24 showed it read 0 on two copies and 1 on the rest; the step's own mark below agrees on all)
    // (coop-onepath S6: apart, no joiner's body stands in this copy's world, whichever slot: it was player 2's slot alone, so a pair partner 3
    // apart kept its walls here. S7 makes the apart rows per player)
    if ((slot == SkinSlot() && g_town_skin) || PartnerApart()) {
        return false;
    }
    if (Mutated("town_wall_visible") && slot != coop::PlayerSlot(2)) { // (R3 S11, by number: the twin's old seat rule)
        return walker.visible && walker.body != nullptr && walker.body->frame != nullptr;
    }
    return walker.stood;
}

// coop-samerules: the member town body slot (1-5) plays, by the members' table every copy steps alike (player 2's town member, players
// 3-6's seat member), never by what this copy has loaded.
static int TownBodyMember(int slot) {
    return TownWalkerMember(slot + 1); // R3 S7b: one member rule for every walker
}

// (a wall in the others' walks: present, and playing a member)
static bool TownBodyWalls(int slot) {
    return TownBodyPresent(slot) && TownBodyMember(slot) >= 0;
}

// coop-samerules: each member's body size, as its model's info script sets it (chararead's BODY_SIZE height,width,depth in charaNameTbl's
// packs, read from the disc 11-24: Ungaga's c10b 20,6; every other member's 17,7), fixed here so that no copy's own load decides a wall.
struct MemberSize {
    float width;
    float height;
};
constexpr MemberSize kMemberSizes[6] = {{7.0f, 17.0f}, {7.0f, 17.0f}, {7.0f, 17.0f}, {7.0f, 17.0f}, {6.0f, 20.0f}, {7.0f, 17.0f}};

// coop-samerules: a town body's wall in another walk, retail's own (CCharacter::PickUpPoly: two upright triangles across the line between
// the walker and the body, radius max(width, 2) from it, reaching 4 radii, within the body's height) from the walker's stepped place
// (Town::pos, every copy's) and its member's size, not from the model's place on this copy. DC_COOP_MUTATE=town_wall_visible (twin): the
// model's own (CCharacter::PickUpPoly), as before.
static int TownBodyWallPolys(int slot, float *position, CCPoly *polygons) {
    const TownWalker &walker = g_towns[slot];

    if (Mutated("town_wall_visible")) {
        return walker.body != nullptr && walker.body->frame != nullptr ? walker.body->PickUpPoly(position, polygons) : 0;
    }
    const int        member = TownBodyMember(slot);
    const MemberSize size = member >= 0 && member < 6 ? kMemberSizes[member] : MemberSize{7.0f, 17.0f};
    const float      radius = std::max(size.width, 2.0f);
    float            direction[4] = {position[0] - walker.pos[0], 0.0f, position[2] - walker.pos[2], 0.0f};
    const float      distance = std::sqrt(direction[0] * direction[0] + direction[2] * direction[2]);

    if (!(distance <= 4.0f * radius) || distance < radius || walker.pos[1] + size.height < position[1] || !(walker.pos[1] - size.height <= position[1])) {
        return 0;
    }
    direction[0] /= distance;
    direction[2] /= distance;
    const float centre[3] = {walker.pos[0] + radius * direction[0], walker.pos[1], walker.pos[2] + radius * direction[2]};
    const float side[3] = {20.0f * -direction[2], 0.0f, 20.0f * direction[0]};
    const float upper_left[4] = {centre[0] + side[0], centre[1] + 30.0f, centre[2] + side[2], 1.0f};
    const float upper_right[4] = {centre[0] - side[0], centre[1] + 30.0f, centre[2] - side[2], 1.0f};
    const float lower_left[4] = {centre[0] + side[0], centre[1] - 30.0f, centre[2] + side[2], 1.0f};
    const float lower_right[4] = {centre[0] - side[0], centre[1] - 30.0f, centre[2] - side[2], 1.0f};
    const float normal[4] = {direction[0], 0.0f, direction[2], 0.0f};

    std::copy(upper_left, upper_left + 4, polygons[0].vertex[0]);
    std::copy(upper_right, upper_right + 4, polygons[0].vertex[1]);
    std::copy(lower_left, lower_left + 4, polygons[0].vertex[2]);
    std::copy(normal, normal + 4, polygons[0].normal);
    std::copy(lower_left, lower_left + 4, polygons[1].vertex[0]);
    std::copy(upper_right, upper_right + 4, polygons[1].vertex[1]);
    std::copy(lower_right, lower_right + 4, polygons[1].vertex[2]);
    std::copy(normal, normal + 4, polygons[1].normal);
    return 2;
}

// (every present town body but the walker's own. DC_COOP_MUTATE=town_wall_two_only (twin): none, as before: a town walker's walls had Toan
// alone, Toan's player 2's body alone)
static int OtherTownBodyPolys(float *pos, int self, CCPoly *out) {
    int count = 0;

    for (int slot = 1; slot < coop::kMaxPlayers && !Mutated("town_wall_two_only"); slot++) {
        if (slot != self && TownBodyWalls(slot)) {
            count += TownBodyWallPolys(slot, pos, &out[count]);
        }
    }
    return count;
}

// coop-samerules: each player's own way round Toan, for its place beside him: player 2 at his side (as hers always was), each later player a
// quarter turn further, so no two players' places fall on one spot. By the player alone and Toan's place, every copy alike: a place that
// read which other bodies stood there at the load parted the copies (the six-player game, 11-24: a copy that joined later loaded the
// seats on its own tick, other bodies standing otherwise). DC_COOP_MUTATE=place_stacked (twin): every player at his side, as before
// (player 3 loaded in on player 2).
static float PlayerTurn(int player) {
    return Mutated("place_stacked") || player < 2 || player > coop::kMaxPlayers ? 0.0f : (float) (2 * (player - 2)) * 0.785398f; // pair: player 2's turn is 0
}

// coop-samerules: the one free spot round Toan (at, facing yaw) for player `player`'s town body, every player alike (player 2's fallback
// and players 3-6's own search were two copies of it): rings round him from the player's own way (PlayerTurn), the ground at his height or
// below within reach, off any town event's ground, its ground steady, not past a wall from him, clear of him. False (spot untouched): none.
// (taken: v0.4 item 14's, a spot it may not take besides Toan's: a door's landing, a body already stood)
static bool FreeSpotRoundToan(int player, const float *at, float yaw, float *spot, bool (*taken)(const float *)) {
    for (int ring = 1; ring <= 6; ring++) {
        for (int way = 0; way < 8; way++) {
            const float angle = yaw + PlayerTurn(player) + (float) way * 0.785398f;
            const float x = at[0] + ring * kSpawnSpot * std::sin(angle);
            const float z = at[2] + ring * kSpawnSpot * std::cos(angle);
            const float level[3] = {x, at[1], z};

            for (float y = at[1]; y >= at[1] - 64.0f; y -= 12.0f) {
                float ground = 0.0f;
                float again = 0.0f;
                int   kind = 0;

                if (!TownGroundAt(x, y, z, &ground, &kind) || ground > at[1] + 1.0f || kind != 0 || !TownGroundAt(x, ground, z, &again, nullptr) ||
                    std::fabs(again - ground) >= 0.05f || !TownStepClearFrom(at, level)) {
                    continue;
                }
                const float try_at[3] = {x, ground, z};

                if (!SpawnOccupied(at, try_at) && (taken == nullptr || !taken(try_at))) {
                    std::copy(try_at, try_at + 3, spot);
                    return true;
                }
            }
        }
    }
    return false;
}

// coop-samerules: the spot beside Toan for player `player`'s town body, every player alike: his side on his level as turned by the player's
// own way (TownSecondSpot: that side first, then around him, each on ground within a step of his and reached by a walk from him), else the
// free spot round him (FreeSpotRoundToan); with none at all, his own spot (on him sooner than in the air).
static void SpotBesideToan(int player, const float *at, float yaw, float *spot) {
    TownSecondSpot(at, yaw + PlayerTurn(player), at, spot);
    if (std::fabs(spot[0] - at[0]) < 1.0f && std::fabs(spot[2] - at[2]) < 1.0f) {
        const bool found = FreeSpotRoundToan(player, at, yaw, spot);

        std::printf("coop: beside Toan at (%.0f %.0f %.0f) no spot on his level: %s (%.0f %.0f %.0f)\n", at[0], at[1], at[2],
                    found ? "the free ground round him at" : "his own spot", spot[0], spot[1], spot[2]);
    }
}

// coop-p1body: a body drawn in the game's player's place follows him for a tick (one routine for every such body: player 2's copy
// apart, where her member is drawn over Toan, and player 1's own member in town): his place and facing, its walk from how far he
// moved this tick, whatever moved him (a pad, the keyboard, a script): full tilt at the partner's full speed, none for a jump (a
// warp, its first tick) or a drift. The first pad's stick alone missed the keyboard, so she slid about standing (Jep, 2026-10-24).
// DC_COOP_MUTATE=skin_pad (twin): the first pad's stick, as before. Its own steps make no sound (coop-footsteps: the steps heard
// are Chara's, by the ground EdMoveChara stands him on; DC_COOP_MUTATE=skin_steps, twin: the skin's sound too). Returns its motion.
int SkinFollow(CCharacter *body, float *pos, int &motion_now, float *moved) {
    sceVu0FVECTOR rotation;
    sceVu0FVECTOR was;

    sceVu0CopyVector(was, pos);
    Chara->GetPosition(pos);
    Chara->frame->GetRotation(rotation);
    body->motion_type.motion_info->speed = 0.05f;

    const float step = std::hypot(pos[0] - was[0], pos[2] - was[2]);
    const float full = EdRunSpeed(EdMoveCharaInfo.interior != 0, coop::ResidentRunScale()); // coop-onemove: EdMoveChara's full step for Chara
    float       tilt = step < 0.1f || step > 8.0f ? 0.0f : std::min(1.0f, step / full);
    float       lx = 0.0f;

    if (Mutated("skin_pad")) {
        InputPadState pad = InputGetPad(0);

        lx = Stick(pad.left_x);
        tilt = Stick(pad.left_y);
    }

    const int motion = keyCtrl(lx, tilt, body->motion_type.motion_info);

    if (motion != motion_now) {
        body->motion_no = motion;
        body->motion_flags = 0;
        body->motion_speed = -1.0f;
        motion_now = motion;
    }

    body->frame->SetPosition(pos);
    body->frame->SetRotation(0.0f, rotation[1], 0.0f);
    body->SetPosition(pos);
    body->SetRotation(0.0f, rotation[1], 0.0f);
    body->FootSoundEnable(Mutated("skin_steps") ? 1 : 0);
    body->Step();
    if (moved != nullptr) {
        *moved = step;
    }
    return motion;
}

// R3 S2b: the member a joiner copy's skin draws in Toan's place, its player's (SkinPlayer). With no word nor pick of its own yet,
// player 2's stand-in as before.
static int TownSkinMember() {
    const int chara = TownWalkerMember(SkinPlayer());

    return chara >= 0 ? chara : TownMember();
}

void TownSkinStep() {
    coop::BodyScope skin(SkinSlot()); // (R3 S2b: its player's own slot)
    int             chara = TownSkinMember();

    SetBodyIndoors(EdInteriorFlag != 0); // (R3 S2b: in Toan's place, on his side of a door: the room's apart step marked slot 1's alone)

    if (CurTown().loaded != chara || CurTown().map != MapNo || BlockEmptyNow()) {
        if (!TownLoad(chara)) {
            CurTown().loaded = -1;
            return;
        }
    }

    if (!g_town_skin_said) {
        g_town_skin_said = true;
        std::printf("coop: player %d apart in town %d: %s drawn in Toan's place\n", coop::OwnPlayer().n(), MapNo, charaNameTbl[chara]); // (R3 S2b: its own)
    }

    CCharacter *body = CurTown().body;
    float       step = 0.0f;
    const int   motion = SkinFollow(body, CurTown().pos, CurTown().motion, &step);

    if (COOP_LOCAL_FN(log) static int ticks = 0; CoopDebug() && ++ticks % 60 == 0) {
        std::fprintf(stderr, "coop-debug: her skin at (%.0f %.0f): step %.2f, motion %d\n", CurTown().pos[0], CurTown().pos[2], step, motion);
    }
    FootstepNote(body, "skin");
    FootstepNote(Chara, "own");
    CoopDoorBodyFollow(body); // coop-dooranim
    body->ShadowStep();
    body->ClothStep(0);
    g_town_skin = true;
    CurTown().visible = true;
}

// coop-cavewalk: a body standing for the game's player through a town event follows him for a tick: his place and facing, and his
// motion where the body has it (0-2: stand, walk, run, coop-xiaopose's shared list), else it stands (a member is never drawn as Toan).
// One routine for her skin and player 1's own body (GameBodyEventStep).
static void EventFollow(CCharacter *body, float *pos, int &motion_now) {
    sceVu0FVECTOR rotation;

    Chara->GetPosition(pos);
    pos[3] = 1.0f;
    Chara->frame->GetRotation(rotation);

    const int motion = Chara->motion_no >= 0 && Chara->motion_no <= 2 ? Chara->motion_no : 0;
    const int flags = motion == Chara->motion_no ? Chara->motion_flags : 0;
    const float speed = motion == Chara->motion_no ? Chara->motion_speed : -1.0f;

    if (motion != motion_now || body->motion_no != motion || body->motion_speed != speed) {
        body->motion_no = motion;
        body->motion_flags = flags;
        body->motion_speed = speed;
        motion_now = motion;
    }
    body->frame->SetPosition(pos);
    body->frame->SetRotation(0.0f, rotation[1], 0.0f);
    body->SetPosition(pos);
    body->SetRotation(0.0f, rotation[1], 0.0f);
    body->FootSoundEnable(0);
    body->Step();
    CoopDoorBodyFollow(body); // coop-dooranim
    body->ShadowStep();
    if (!FishBodyIs(body)) { // coop-gorofish: a fisher's own body's cloth steps in the fishing pose (FishBodiesClothStep)
        body->ClothStep(0);
    }
}

// coop-cavewalk (Jep's 2026-11-16 playtest, 0.1.6: "When P2 enters the cave from Norune as Xiao, Xiao just stands still instead of
// walking in"). Apart, her copy's Cross at the opened cave door runs retail's event 130 there (CoopTownCaveEntry walks a user in
// beside the game only together): the script puts the game's player at the door, plays motion 0, then motion 2 at 0.4 while it
// walks him 0.6 a tick to the cave (event.stb gedit/e01, program 130 at code byte 71604; _SET_NPC_MOTION(-1, ...) and the
// main character's moves, editloop3.cpp). The town's event mode steps no walk (editloop's ED_MODE_EVENT runs EventMode, not
// CoopTownStep), so her skin was never stepped through it: g_town_skin and CurTown().visible stayed as her last walking tick left them
// and her body was drawn standing where she pressed Cross, while Toan, left out of the draw, walked in. The fix: each tick of a town
// event on her copy apart, her body is the game's player's (P2 like P1: the walk the game's player runs is hers): his place and
// facing, and his motion where her body has it (0-2: stand, walk, run, coop-xiaopose's shared list), else she stands (she is never
// Toan). Any town event that moves the game's player, not the cave door's alone. From editloop's event mode (CoopTownEventStep).
// DC_COOP_MUTATE=event_skin_stands (twin): not stepped, as before.
static void TownSkinEventStep() {
    coop::BodyScope skin(SkinSlot()); // (R3 S2b: its player's own slot)
    int             chara = TownSkinMember();

    SetBodyIndoors(EdInteriorFlag != 0); // (R3 S2b: in Toan's place, on his side of a door)

    if (CurTown().loaded != chara || CurTown().map != MapNo || BlockEmptyNow()) {
        if (!TownLoad(chara)) {
            CurTown().loaded = -1;
            return;
        }
    }

    EventFollow(CurTown().body, CurTown().pos, CurTown().motion);
    g_town_skin = true;
    CurTown().visible = true;
}

void TownMergedOutdoors() {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: the merge's arriver, the pair partner)
    // coop-localfix (Jep's 2026-10-26 retest, note 8: back from the dungeon "it did put them on top of each other causing a
    // reinstance"): on the merge's tick, on both copies alike, she stands where her copy had her, a step aside when Toan stands
    // there (the host's town load, which only his copy has, keeps it). DC_COOP_MUTATE=merge_place_at_load (twin): left to
    // the host's load, as before.
    SpawnStand stand;

    // coop-pt1108b (Jep's rule, 11-08: a joiner is hidden through a scene, shown at her arrival spot as it ends): nothing steps her through a town event, so whether she
    // was shown stayed each copy's own from before the merge (his yes, hers no): OUT OF SYNC on the next check inside it. Hidden here on both.
    if (::GameMode == ED_MODE_EVENT) {
        CurTown().visible = false;
    }

    // coop-herexit2 (Jep, 2026-10-27: "P2 leaving the house after P1 is causing P2's screen to go dark and lose input"): their
    // last step together was in a room (he went out first, she after), so her camera on both copies was still the room's,
    // some 650 away in the town (her screen a field with her nowhere in it), and his copy, its last step of her indoors,
    // put her "beside Toan (out of a building)" while hers kept her at the merge's place. She is outdoors now on both:
    // her side of the door this one, and her camera made afresh here from the town's on both copies.
    // DC_COOP_MUTATE=merge_out_room_cam (twin): left as they were.
    bool dropped = false; // coop-housecam

    if (!Mutated("merge_out_room_cam")) {
        SetBodyIndoors(false);
        if (g_town_cam.ready && g_town_cam.indoor) {
            g_town_cam.ready = false;
            dropped = true;
            std::printf("coop: her room camera dropped at the town merge (made afresh from the town's)\n");
        }
    }

    g_merge_place.set = false;
    if (Mutated("merge_place_at_load") || Chara == nullptr || !SpawnPeekStandFor(coop::PlayerFromWire(TownBesidePlayer()), MapNo, &stand)) { // (the pair partner's, whoever: coop-playerno-a3)
        return;
    }

    sceVu0FVECTOR toan;

    Chara->GetPosition(toan);
    if (SpawnOccupied(toan, stand.pos)) {
        float spot[3];

        TownSecondSpot(stand.pos, stand.yaw, toan, spot);
        stand.pos[0] = spot[0];
        stand.pos[1] = spot[1];
        stand.pos[2] = spot[2];
    }

    g_merge_place = stand;
    CurTown().pos[0] = stand.pos[0];
    CurTown().pos[1] = stand.pos[1];
    CurTown().pos[2] = stand.pos[2];
    CurTown().pos[3] = 1.0f;
    CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;

    if (CurTown().body != nullptr && CurTown().body->frame != nullptr) {
        CurTown().body->frame->SetPosition(CurTown().pos);
        CurTown().body->frame->SetRotation(0.0f, stand.yaw, 0.0f);
        CurTown().body->SetPosition(CurTown().pos);
        CurTown().body->SetRotation(0.0f, stand.yaw, 0.0f);
    }

    std::printf("coop: P2 placed at the merge at (%.0f %.0f %.0f), Toan at (%.0f %.0f %.0f)\n", CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], toan[0], toan[1],
                toan[2]);

    // coop-housecam (Jep's 2026-10-28 online playtest: "when P2 left the mayor's house after P1, their camera spawned inside of
    // the mayor's house"): her room camera dropped above, her camera made afresh from the game's camera took its angle, and
    // after the merge's state set that is Toan's, wherever he walks in the town: at her door, an angle from the house's side put
    // her eye inside the house. Made here on both copies as the game's camera shows a player coming out of a door: out on the
    // side she faces (her stand's yaw: she faces away from the door she came out of), looking back at her and the door.
    // (Behind her facing, yaw - pi, is inside the house: tried, l-local-play -HerOutSecond's frames show the house's wall.)
    // DC_COOP_MUTATE=merge_cam_his_angle (twin): his angle, as before.
    if (dropped && !Mutated("merge_cam_his_angle")) {
        float yaw = stand.yaw;

        while (yaw > PI_SHORT) {
            yaw -= TWO_PI;
        }
        while (yaw <= -PI_SHORT) {
            yaw += TWO_PI;
        }
        TownCamInit();
        g_town_cam.camera->SetAngleSoon(yaw);
        g_town_cam.camera->Step(-1);
        std::fprintf(stderr, "coop: her camera at the town merge out of a room: out on the side she faces (angle %.2f, her yaw %.2f) at (%.0f %.0f %.0f)\n", yaw, stand.yaw,
                     CurTown().pos[0], CurTown().pos[1], CurTown().pos[2]);
        std::fflush(stderr);
    }
}

// coop-exitscene (Jep's 2026-10-27 run, run log 2026-10-27c: back from the dungeon after P1, "Xiao stood in front of the
// mayor's house door instead of in front of the dungeon"): a merge's place is for the host's town load of that merge alone. A
// merge with no load after it (a catch-up: the host plays on) left it set; the pair split, and his next "first" load of her,
// as her later merge began, put her there (where an earlier merge had her) and used up her stand, so the merge's own placing
// had none and his state set sent her to the old place. Dropped at every split.
void TownMergePlaceDrop() {
    g_merge_place.set = false;
    g_own_camera.kept = false; // coop-housecam2: kept for one merge's swap alone
}

void TownMergedIndoors() {
    // Apart inside, her step was off and marked her placed (CoopTownInteriorStep): the copy that stayed had her where
    // she last stood outside, the copy that came in beside Toan as her body loaded (house merge, 2026-10-25: OUT OF SYNC
    // 50 ticks on).
    {
        TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: the merge's other player, the pair partner's body; the nightly's LINT)

        SetBodyIndoors(false);
    }

    // coop-localfix: and where her copy had her in the room (the merge's stand, set alike on both copies), for her placing.
    g_room_stand.set = false;
    SpawnTakeStandFor(coop::PlayerFromWire(TownBesidePlayer()), MapNo | kIndoorStand, &g_room_stand); // (the pair partner's, whoever: coop-playerno-a3)
}

static void CaveActsResetForSession(); // coop-escapecave (below, with the acts)

// A player gone: its town record as a first-time joiner's (its model's buffers stay this copy's own).
void TownForget(coop::PlayerNum player) {
    Town &town = g_towns[player.slot()];
    Town  fresh;

    fresh.body = town.body;
    fresh.anime = town.anime;
    town = fresh;
    g_walk_steps[player.slot()] = WalkStepLast{};
    WalkerModesForget(player.slot());
    g_event_cross_was[player.slot()] = false;
    g_room_door_cross_was[player.slot()] = false;
    CoopEventSlotsForget(player.slot()); // coop-fishgone: its fishing and its own parked event
    // (its talk with a villager; a live event is the room's one script engine's, which ends it)
    if (g_live_talker - 1 != player.slot()) {
        g_room_events[player.slot()].on = false;
        std::memset(static_cast<void *>(&g_talks[player.slot()]), 0, sizeof g_talks[0]);
    }
}

void TownResetForSession() {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: the town partner, the pair partner's body: it reloads on the next town tick)
    g_town_cam.ready = false;
    g_town_cam.map = -1;
    CurTown().loaded = -1;
    CurTown().map = -1;
    CurTown().visible = false;
    CurTown().motion = -1;
    CurTown().airborne = 0;
    CurTown().has_ground = false;
    // coop-soakfix62 (the v0.1.1 soak's leave seeds 1431, 1511, 1727: OUT OF SYNC at tick 60 after a rejoin's resync, the town
    // camera's follow apart from link tick 40, Toan's place alike): her wall in Toan's walk (CoopTownPartnerWall) is keyed on
    // Town::stood, which her step sets and clears (PartnerStep), and the reset above ends her body in this load but left stood
    // as the last step before it had it. The resync's town event (ticks 34-38) steps no partner, so at Toan's first walk step
    // after the load (link tick 39, before her placing that tick) the wall still stood, from her body where each copy last had
    // it before the resync (the rejoining copy's own fixture spot, 12.5 ahead of Toan's spawn; the host's where she was): his
    // step slid off her on one copy alone, and the camera's follow (his place plus 7 of that step) stayed apart. Her wall goes
    // with her body; her next step stands her again, in this load. DC_COOP_MUTATE=reset_keeps_wall (twin): left set, as before.
    if (CurTown().stood) {
        const bool kept = Mutated("reset_keeps_wall");

        std::fprintf(stderr, "coop-town: the session reset unloads player 2's town body, which stood as a wall in Toan's walk: %s\n",
                     kept ? "the wall kept (reset_keeps_wall)" : "the wall ends with it");
        if (!kept) {
            CurTown().stood = false;
        }
    }
    SetBodyIndoors(false); // coop-inbuild
    // R3 lane C (Jep, 11-27: test_hertalk's closets-prompt talk, both copies crashed after a resync taken in the mayor's house): the
    // room's parts go with the zone's load, so its record ends here too. Kept on, the first walk tick back in town (before the town
    // step clears it) gathered the old room's parts for its ground (GroundAfterSceneTick's TownGroundAt, GatherTownPolys) and read a
    // freed frame (CFrame::GetLWMatrix at -1). Retail's walk record (EdMoveCharaInfo: interior, its parts) ends here too: only a walk
    // tick sets it (MoveChara outdoors, MoveCharacter in a room), and the load's town event (128) runs before the first walk, so its
    // ticks read "in the room" with the old room's parts (CoopTownTownTalkTick's ground, PickUpNearPoly at -1: the row of a resync
    // taken in the mayor's house). DC_COOP_MUTATE=reset_keeps_room (twin): both left on, pointing into the old load.
    if (!Mutated("reset_keeps_room")) {
        g_indoor.on = false;
        g_indoor.parts = nullptr;
        g_indoor.parts_count = 0;
        EdMoveCharaInfo.interior = false;
        EdMoveCharaInfo.parts = nullptr;
        EdMoveCharaInfo.parts_count = 0;
    }
    CurTown().marker = -1;
    // opt8 (the resync texture flood): her room event and every talk slot end too. A resync takes the host's state and loads the zone
    // again, which ends retail's own talk (its state is the zone's) and makes the message windows and the talk script anew; a talk kept
    // here drew its window from the old load's texture every frame ("gfx: a recorded draw names unavailable texture 0x1", about 100
    // times a tick on both copies, with her talk's state pointing into the old zone). DC_COOP_MUTATE=talk_kept_over_reset (twin): kept, as before.
    if (!Mutated("talk_kept_over_reset")) {
        if (AnyRoomEventOn() || CoopTalkAny()) { // (R3 S7b item 4: any talker's, not player 2's alone)
            std::fprintf(stderr, "coop-talk: the session reset ends every talk and player 2's room event (the zone loads again)\n");
        }
        for (RoomEvent &record : g_room_events) { // (coop-six5 N2: every talker's)
            record.on = false;
            record.villager = -1;
            record.held_up = false;
            record.pad_in = false;
            record.bag_in = false;
        }
        g_live_talker = 0;
        std::memset(static_cast<void *>(g_talks), 0, sizeof g_talks);
    }
    CoopEventSlotsSessionReset(); // coop-eventslots
    std::fill(std::begin(g_walk_steps), std::end(g_walk_steps), WalkStepLast{}); // coop-statics: of the floor that went with the zone
    WalkerModesForget(-1);
    CaveActsResetForSession();    // coop-escapecave
}

// towncrash (Jep's rc3 multi-screen run, 2026-11-13 11:20: both copies crashed back in Norune from Divine Beast Cave B4 after a
// Toan/Xiao trade; his copy in HerItemHeldUp's SearchFrame, hers in CoopTownDraw's DrawShadow): the town body (CurTown().body) and
// a floor's partner (CurBody().chara) load into one model arena, CurBody().model (TownLoadModel, coop_party.cpp's Load). The
// floor's load wrote its model over the town body's frames, and nothing let the town body go: back in town it still had its
// frame pointers (and, on the copy that had not reset, loaded and visible), so the town's step and draw walked frames that now
// lay inside the floor partner's model. With the same member in town and on the floor the two loads laid the model out alike
// and those frames still read as frames; after a trade the floor partner was another member, and they read as garbage. When a
// floor's load takes the arena the town body is unloaded as retail unloads a character (Initialize: no frame, no motions)
// and is marked not loaded, so the next town tick loads it afresh (TownLoad's "first"). Each copy its own (no state set field).
void TownModelArenaTaken(const unsigned char *model) {
    if (coop::ScopeIsResident()) { return; } // (R3 S11 town: the game's player has no town body of co-op's: its body is the globals)
    if (CurTown().body == nullptr || CurTown().body->frame == nullptr || model == nullptr || CurBody().arena.base != model) {
        return; // (no town model there: never loaded, already let go, or the town's model lives in another set's arena)
    }
    g_town_body_under = true;
    std::fprintf(stderr, "towncrash: a floor's partner load writes over the town body's model (member %d, %s): the town body let go\n", CurTown().loaded,
                 CurTown().visible ? "shown" : "hidden");
    CurTown().body->Initialize();
    CurTown().loaded = -1;
    CurTown().visible = false;
    CurTown().stood = false;
}

// towncrash: after a floor's partner load (coop_party.cpp's Load, its last line), whether the town body still has frames in the
// model that load wrote over: what the town's step, draw and her held item walk on the next town tick (the rc3 crash's
// SearchFrame and DrawShadow). The row's check and the twin's stop line.
void TownBodyAfterFloorLoad() {
    if (g_town_body_under && CurTown().body != nullptr && CurTown().body->frame != nullptr) {
        std::fprintf(stderr, "towncrash: after the floor's partner load the town body still has frames in the model it wrote over (member %d)\n",
                     CurTown().loaded);
    }
}

// towncrash (t-zonechara -Case town-crash, DC_COOP_TEST_ZONE_PICKS op townbody): on a floor, the town body as a Norune visit leaves
// it: the floor partner's member loaded into the town body (TownLoadModel, as the town's first tick loads her), member and town
// kept, not shown. TownLoadModel marks the floor partner not loaded, so the floor's next tick loads it again into that arena (Load),
// as the floor's first tick does after the town: the order Jep's run had (Norune, then Divine Beast Cave), in a few ticks.
bool TownBodyOnFloorForTest(int chara) {
    if (chara < 0 || !TownLoadModel(chara)) {
        return false;
    }
    CurTown().loaded = chara;
    CurTown().map = 0;
    CurTown().visible = false;
    std::fprintf(stderr, "towncrash: test: the town body loaded as %d on the floor (as Norune leaves it), the floor's partner to load again\n", chara);
    return true;
}

} // namespace coop

using namespace coop;

void GameBodyStep(); // coop-p1body (below, by CoopTownDraw)
bool GameBodyEventStep(float *pos, int *member, int *motion); // coop-cavewalk (below)
bool GameBodyLoad();
void GameBodyEventTick();
void HostDoorStep(); // coop-p1door (below)
namespace dc::game {
unsigned int PortRandState(); // coop-p1body: its resync test hook (app/runtime.cpp)
void         PortRandSetState(unsigned int state);
} // namespace dc::game

// (coop-worlds: the ground kind under a walker as it last landed and the event it stepped onto are its Town::ground_kind/ground_event)

// coop-nopush (Jep's 2026-10-27 playtest: "P1 can push P2 around, while P1 is solid to P2"; his rule: neither pushes the
// other): her body as a wall in Toan's walk (EdMoveChara, after the villagers'), as a villager's is: he stops at her. Only
// while he moves (standing still, the wall's MoveCheck would step him off her as she walks up), and only while her last
// step stood her in his town or room with him (Town::stood: indoors CoopTownInteriorStep clears visible before his walk):
// not on her own copy apart, where Toan is her (her skin). DC_COOP_MUTATE=push_through
// (twin): no wall, as before.
// coop-samerules: every town body standing with him (TownBodyWalls), players 3-6's too (he walked through them). DC_COOP_MUTATE=
// town_wall_two_only (twin): player 2's alone, as before.
int CoopTownPartnerWall(float *pos, const float *velocity, CCPoly *out) {
    if (!Enabled() || Mutated("push_through") || (velocity[0] == 0.0f && velocity[2] == 0.0f)) {
        return 0;
    }
    if (Mutated("town_wall_two_only")) {
        return TownBodyWalls(coop::PairBodySlot()) ? TownBodyWallPolys(coop::PairBodySlot(), pos, out) : 0; // (the twin's old rule: the pair's body alone)
    }
    int count = 0;

    for (int slot = 1; slot < coop::kMaxPlayers; slot++) {
        if (TownBodyWalls(slot)) {
            count += TownBodyWallPolys(slot, pos, &out[count]);
        }
    }
    return count;
}

// coop-xiaofish (follow-up: player 2 walks with the rod, as retail's player does). Retail's walk (EdMoveChara) runs on its player
// while he fishes too: before the cast (chara_fishing at ED_FISHING_STAND) his stick walks him, never runs (its motion 2, at
// 0.8 * (0.2 + stick) up to 0.85 of its pace), the fishing area's own walls (FishingPickUpPoly) keep him by the water, and his
// camera follows. Together that is player 1's fishing as ever (CoopFishingWalkIn/Out wrap his walk). Cause: another player's
// fishing step (coop_eventslots.cpp FishStep) ran only the fishing half split out of that walk (EdFishingStepIn, the line), never
// the walk itself, so she stood rooted to her spot with the rod in hand. EdMoveChara itself cannot run on her body (it is a
// CCharacter, not the CMainChara with move_info that EdMoveChara casts to), so this is its fishing walk, line for line, on her
// body, her pad (FishStep has swapped it in: EdGetLXf reads it), her camera and her fishing set (fishing_rect is hers), with her
// own walk's walls (GatherTownPolys, PartnerBodyPolys: the ground, the event points, the villagers, Toan). Called by FishStep
// before EdFishingStepIn, as EdMoveChara runs it. DC_COOP_MUTATE=fishwalk_off (twin): she stands rooted, as before.
void CoopTownFishWalk(int index, CCharacter *body, CCameraFollow *camera) {
    TownScopeIf fisher(index + 1); // (R3 S11 town: the fisher's own camera, player index + 1)
    COOP_LOCAL_FN(twin) static WalkStepLast own[coop::kMaxPlayers] = {}; // (the twin's)

    if (index <= 0 || index >= coop::kMaxPlayers || body == nullptr || camera == nullptr || Mutated("fishwalk_off")) {
        return;
    }
    WalkStepLast &before = Mutated("fishstep_own") ? own[index] : g_walk_steps[index];
    MoveCheckInfo last{};
    sceVu0FVECTOR  pos;
    sceVu0FVECTOR  rot;
    sceVu0FVECTOR  velocity = {0.0f, 0.0f, 0.0f, 0.0f};

    body->GetPosition(pos);
    body->GetRotation(rot);
    float lx = EdGetLXf(1);
    float ly = EdGetLYf(1);

    if (chara_fishing > ED_FISHING_STAND) {
        lx = ly = 0.0f;
    }
    // coop-fishing3 (with coop-wave3: each player's camera is their own copy's, out of the checksum): her stick turns by the steer
    // row her pad carries (her own camera's yaw as her pad was read), as her town walk does, never by a camera read here (the
    // copies' cameras differ: a desync). DC_NETPLAY_MUTATE=steer_off (twin): the camera of each copy, as before.
    // (coop-six5 N7: players 3-6 by their own steer row: a port carries two players' rows)
    const std::int32_t row = index >= 2 && !Mutated("fisher_seats_off") ? NetplayPlayerSteer(index + 1) : kInputNoSteer;
    const float        angle = row != kInputNoSteer ? (float) row * (2.0f * PI / 65536.0f) : coop::SteerAngle(index, camera->GetAngleH());
    const float move_x = lx * cosf(angle) + ly * sinf(angle);
    const float move_z = ly * cosf(angle) - lx * sinf(angle);

    // coop-onemove: EdMoveChara's own pace (EdRunSpeed), by the fisher's tuning. DC_COOP_MUTATE=onemove_resident (twin): the 1.6 this copied.
    float tuning = 1.0f;
    for (const coop::PlayerNum fisher_no : coop::Players()) {
        if (fisher_no.slot() == index) { // (player index + 1)
            tuning = coop::MoveRunScale(fisher_no);
        }
    }
    // root1 step 10: retail's walk (EdWalkPace: its pace, the floor's lean, fishing's walk, never the run)
    int   motion = 0;
    float motion_speed = -1.0f;

    EdWalkPace(lx, ly, move_x, move_z, false, true, coop::MoveBodiesUntuned() ? 1.0f : tuning, before.landed, before.normal, velocity, &motion, &motion_speed);
    if (move_x != 0.0f || move_z != 0.0f) {
        body->SetRotation(0.0f, AngleInterpolate(rot[1], atan2f(move_x, move_z), 0.2f, INTERPOLATE_STEP), 0.0f);
    }
    if (chara_fishing < ED_FISHING_CAST_START) {
        body->SetMotion(motion, 0);
        body->SetMotionSpeed(motion_speed);
    }
    CCPoly   *polys;
    int       count = GatherTownPolys(pos, &polys);
    const int ground_count = count;

    count += FishingPickUpPoly(&polys[count]);
    const int fishing_count = count - ground_count;

    count += PartnerBodyPolys(pos, velocity[0] != 0.0f || velocity[2] != 0.0f, &polys[count], index);
    const float asked[2] = {velocity[0], velocity[2]};

    sceVu0FVECTOR next;
    sceVu0FVECTOR move;

    velocity[1] = before.fall;
    MoveCheck(pos, velocity, next, &last, polys, count, 0);
    sceVu0SubVector(move, next, pos);
    body->SetPosition(next);
    if (body->frame != nullptr) {
        body->frame->SetPosition(next);
    }
    before.landed = last.landed;
    std::copy(last.ground_poly.normal, last.ground_poly.normal + 4, before.normal);
    before.fall = last.landed != 0 ? 0.0f : std::max(before.fall - 0.1f, -4.0f);
    camera->FollowOn();
    camera->SetFollow(next[0] + 7.0f * move[0], next[1] + 14.0f + 2.0f * move[1], next[2] + 7.0f * move[2]);

    // coop-fishcam (follow-up: her right stick turned nothing while she fished; retail's player turns his). EdMoveChara runs its
    // camera block (EdCameraWalls with the fishing flag, the right stick, R1/L1, the distances, the drift, the height, the swing
    // behind) for its player while he fishes too. Cause: hers is TownCamStep's, run only by her walk (PartnerStep), which her
    // fishing replaces. Now the same block (TownCamTurn) runs here with fishing 1, after the follow as in EdMoveChara; FishStep
    // steps the camera after the fishing step. DC_COOP_MUTATE=fishcam_off (twin): her camera turns nothing while she fishes.
    if (camera == g_town_cam.camera && g_town_cam.ready && !Mutated("fishcam_off")) {
        InputPadState pad{};

        // seat3evbag (main's --seat 3 fishing camera row): the fisher's own routed pad, players 2-6 alike; NetplayPad takes ports 0 and 1
        // alone, so a player 3-6's camera read controller index of this copy and never turned with its right stick. DC_COOP_MUTATE=
        // fishcam_port_pad (twin): the port's, as before.
        bool agreed = Mutated("fishcam_port_pad") && NetplayPad(index, pad);

        for (const coop::PlayerNum p : coop::Players()) {
            agreed = agreed || (p.slot() == index && !Mutated("fishcam_port_pad") && NetplayRoutedPadOf(p, pad));
        }
        if (!agreed) {
            pad = InputGetPad(index);
        }
        TownCamTurn(pad, last.ground_found != 0 && last.poly.attr.area_kind == AREA_KIND_HIGH_CAMERA ? 1 : 0, 1);
    }

    // DC_COOP_TEST_FISH_WALK=1: one line per step (stderr), her place, motion and fishing state, her facing and her camera's yaw on this copy.
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_FISH_WALK"); trace) {
        const float held_x = EdGetLXf(1);
        const float held_y = EdGetLYf(1);

        std::fprintf(stderr, "coop-fishwalk: test: player %d at (%.2f %.2f %.2f) motion %d state %d stick %.2f step asked (%.2f %.2f) walls %d ground %d fishing %d facing %.3f angle %.3f at link tick %lld\n",
                     index + 1, next[0], next[1], next[2], body->motion_no, chara_fishing, sqrtf(held_x * held_x + held_y * held_y), asked[0], asked[1], count,
                     ground_count, fishing_count, rot[1], camera->GetAngleH(), (long long) NetplayLinkTick());
    }
}

// coop-nopush test hook (DC_COOP_TOAN_WALK_INTO=K): indoors, once K of her steps out of the room's events have passed since she
// was placed in it (as DC_COOP_INDOOR_WALK_INTO counts), for 360 steps Toan's stick (as EdMoveChara reads it, on both copies
// alike) points him at her, as a walk into her by hand (after a second's walk away from her). Every 30 steps (stderr): his place and hers, the flat distance, the
// nearest he has come, and her body's width.
// coop-samerules test hook (DC_COOP_TEST_TOWN_WALK_INTO=P:Q:K): from link tick K after the walker's first town step, for 300 ticks, player
// P's stick (1 Toan's, as EdMoveChara reads it; 2-6 their town body's) points it at player Q's body (a second's walk away first, for a run-up),
// every copy alike. Every 30 ticks: both places, the flat distance, the nearest it has come and Q's body width. True while it steers.
static bool TownWalkIntoForTest(int player, const float *pos, float angle, float &lx, float &ly) {
    static const char *spec = TestEnv("DC_COOP_TEST_TOWN_WALK_INTO");
    int                walker = 0, target = 0, at = 0;

    if (spec == nullptr || std::sscanf(spec, "%d:%d:%d", &walker, &target, &at) != 3 || TestSeatOf(walker) != player || (target = TestSeatOf(target)) == player || target < 1 ||
        target > coop::kMaxPlayers || !NetplayStateFileLoaded() || NetplayStateLoadPending()) {
        return false;
    }
    COOP_LOCAL_FN(test) static long long first = -1;
    COOP_LOCAL_FN(test) static float     nearest = 0.0f;
    sceVu0FVECTOR    there = {0.0f, 0.0f, 0.0f, 1.0f};
    float            width = 0.0f;

    if (first < 0) {
        first = NetplayLinkTick();
    }
    const long long steps = NetplayLinkTick() - first - at;

    if (steps < 0 || steps >= 300) {
        return false;
    }
    if (target == 1) {
        if (Chara == nullptr) {
            return false;
        }
        Chara->GetPosition(there);
        width = Chara->body_width;
    } else {
        const TownWalker &body = g_towns[target - 1];

        if (body.body == nullptr) {
            return false;
        }
        std::copy(body.pos, body.pos + 3, there);
        width = body.body->body_width;
    }
    const float dx = there[0] - pos[0], dz = there[2] - pos[2];
    const float flat = std::hypot(dx, dz);

    nearest = steps <= 60 ? flat : std::min(nearest, flat);
    if (steps % 30 == 0) {
        std::fprintf(stderr, "coop-town: test: player %d walks into player %d at step %lld: it at (%.1f %.1f %.1f), they at (%.1f %.1f %.1f), %.1f flat, nearest %.1f, their width %.1f\n",
                     player, target, steps, pos[0], pos[1], pos[2], there[0], there[1], there[2], flat, nearest, width);
    }
    if (flat < 0.5f) {
        lx = ly = 0.0f;
        return true;
    }
    const float away = steps < 60 ? -1.0f : 1.0f;
    const float mx = away * dx / flat, mz = away * dz / flat;

    lx = mx * cosf(angle) - mz * sinf(angle);
    ly = mx * sinf(angle) + mz * cosf(angle);
    return true;
}

// coop-ledgeguard (Jep's v0.3 sixsplit clip, 11-28: Osmond fell through Norune's ground by its west edge, four times in 14 s): Norune's
// own collision has an open edge, a strip of walkable ground (about x -795..-825, z -146..-282) whose west side drops onto no floor at
// all, with no wall. Retail's walk (EdMoveChara) takes Toan off it too: he falls to -1000 and the game drops him back from +1000; a
// town walker (players 2-6) fell till its rescue 300 below. Same rule for every player (retail bugs get fixed, Jep 11-28): the stick's
// step (step_x, step_z: this tick's walk across the ground) is held, as a wall holds it, when the place it would take the walker has no
// floor within 300 under it; any real drop (a porch, steps, a bank) has its floor under it and goes on as ever. Outdoors only (a room
// stands on its floor at 0). Before the walk's own polygons are gathered (it gathers them itself: WorkBuffer). One log line a contact.
// DC_COOP_MUTATE=town_ledge_open (twin): the step taken, as before.
static bool TownLedgeHolds(int player, const float *pos, float step_x, float step_z) {
    constexpr float kLedgeDrop = 300.0f;
    COOP_LOCAL_FN(log) static long long said[coop::kMaxPlayers + 1] = {-2, -2, -2, -2, -2, -2, -2}; // (the tick each player's step was last held: one line a contact)

    if ((step_x == 0.0f && step_z == 0.0f) || g_indoor.on || EdMoveCharaInfo.interior != 0 || player < 1 || player > coop::kMaxPlayers ||
        Mutated("town_ledge_open")) {
        return false;
    }
    sceVu0FVECTOR probe = {pos[0] + step_x, pos[1] + 4.0f, pos[2] + step_z, 1.0f};
    CCPoly       *polys;
    const int     count = GatherTownPolys(probe, &polys);
    sceVu0FVECTOR hit;
    CCPoly        under{};

    if (count > 0 && GetFootPoly(probe, kLedgeDrop + 4.0f, &under, hit, polys, count, 0) != 0) {
        return false;
    }
    const long long tick = NetplayLinkTick();

    if (said[player] != tick - 1) {
        std::fprintf(stderr, "coop-ledge: player %d's step to (%.1f %.1f %.1f) held at (%.1f %.1f %.1f): no ground within %.0f under it, link tick %lld\n",
                     player, probe[0], pos[1], probe[2], pos[0], pos[1], pos[2], kLedgeDrop, tick);
    }
    said[player] = tick;
    return true;
}

static void ToanWalkIntoForTest(const float *pos, float angle, float *lx, float *ly); // (below: the test walk)

// Retail's walk (EdMoveChara) hands this its stick, his place and his walk's angle each tick, before his step is made from them (the
// ebattle.cpp recipe): the test walk (below), then coop-ledgeguard's hold, his step as EdMoveChara makes it from the stick (third person, outdoors: 1.6).
void CoopTownToanWalkIntoForTest(const float *pos, float angle, float *lx, float *ly) {
    ToanWalkIntoForTest(pos, angle, lx, ly);
    if (viewMode == 0) {
        const float pace = EdRunSpeed(false, coop::ResidentRunScale()); // coop-onemove: EdMoveChara's own pace
        const float step_x = pace * (*lx * cosf(angle) + *ly * sinf(angle));
        const float step_z = pace * (*ly * cosf(angle) - *lx * sinf(angle));

        if (TownLedgeHolds(1, pos, step_x, step_z)) {
            *lx = *ly = 0.0f;
        }
    }
}

static void ToanWalkIntoForTest(const float *pos, float angle, float *lx, float *ly) {
    TownScopeIf hook(HookPlayer()); TalkerIf hook_talker(HookPlayer()); // (R3 S11 town: the hook's player)
    // coop-ledgeguard test trace (DC_COOP_TEST_TOAN_TRACE=1): his place each tick of his walk (EdMoveChara calls this with it), as her-trace.
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_TOAN_TRACE"); trace) {
        const CCharacter *chara = EdMoveCharaInfo.chara; // (root1 step 10: the motion his last step set, as her-trace's)

        std::fprintf(stderr, "toan-trace: tick %lld pos %.3f %.3f %.3f motion %d speed %.3f\n", (long long) NetplayLinkTick(), pos[0], pos[1], pos[2],
                     chara != nullptr ? (int) chara->motion_no : -1, chara != nullptr ? chara->motion_speed : 0.0f);
    }
    if (TownWalkIntoForTest(1, pos, angle, *lx, *ly)) {
        return;
    }
    static const int at = TestEnvInt("DC_COOP_TOAN_WALK_INTO", -1);
    COOP_LOCAL_FN(test) static float     nearest = 0.0f;

    // coop-roomevent test hook (DC_COOP_TEST_ROOMEVENT_TOAN_WALK=1): through her room event his stick walks him away from her
    // for a second, then back towards her, by turns (both copies alike: her event is the same on both).
    if (static const bool walk = TestEnvOn("DC_COOP_TEST_ROOMEVENT_TOAN_WALK"); walk && g_room_event.on && !g_room_event.his_talk_placed && CurTown().body != nullptr) {
        sceVu0FVECTOR her;

        CurTown().body->GetPosition(her);
        const float dx = her[0] - pos[0];
        const float dz = her[2] - pos[2];
        const float flat = std::hypot(dx, dz);
        const float away = (NetplayLinkTick() - g_room_event.tick) / 60 % 2 == 0 ? -1.0f : 1.0f;

        if (flat > 0.5f) {
            const float mx = away * dx / flat;
            const float mz = away * dz / flat;

            *lx = mx * cosf(angle) - mz * sinf(angle);
            *ly = mx * sinf(angle) + mz * cosf(angle);
        }
        return;
    }

    if (at < 0 || !g_indoor.on || !CurTown().stood || CurTown().body == nullptr || g_indoor.ticks < at || g_indoor.ticks >= at + 360) {
        return;
    }

    const int   steps = g_indoor.ticks - at;
    const float dx = CurTown().pos[0] - pos[0];
    const float dz = CurTown().pos[2] - pos[2];
    const float flat = std::hypot(dx, dz);

    nearest = steps <= 60 ? flat : std::min(nearest, flat);
    if (steps % 30 == 0) {
        std::fprintf(stderr, "coop: test: Toan walks into her at step %d: he at (%.1f %.1f %.1f), she at (%.1f %.1f %.1f), %.1f flat, nearest %.1f, her width %.1f\n", steps,
                     pos[0], pos[1], pos[2], CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], flat, nearest, CurTown().body->body_width);
    }

    if (flat < 0.5f) {
        *lx = *ly = 0.0f;
        return;
    }

    const float away = steps < 60 ? -1.0f : 1.0f; // first a second's walk away from her, for a run-up
    const float mx = away * dx / flat;
    const float mz = away * dz / flat;

    *lx = mx * cosf(angle) - mz * sinf(angle);
    *ly = mx * sinf(angle) + mz * cosf(angle);
}

bool CoopTownPlayerPos(coop::MaybePlayer player, float *pos) {
    if (player.host()) {
        if (Chara == nullptr || Chara->frame == nullptr || !GamePlayerHere()) {
            return false;
        }
        Chara->GetPosition(pos);
        return true;
    }
    if (!player.joiner()) {
        return false;
    }
    const auto &walker = g_towns[player.get().slot()];

    if (!walker.visible || walker.body == nullptr || walker.body->frame == nullptr || walker.map != MapNo) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        pos[i] = walker.pos[i];
    }
    pos[3] = 1.0f;
    return true;
}

bool CoopTownPartnerPose(float *pos, float *rot) {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: the pair partner's body)
    if (!CurTown().visible || CurTown().body == nullptr || CurTown().body->frame == nullptr) {
        return false;
    }

    sceVu0FVECTOR rotation;

    CurTown().body->frame->GetRotation(rotation);
    for (int i = 0; i < 3; i++) {
        pos[i] = CurTown().pos[i];
        rot[i] = rotation[i];
    }

    pos[3] = rot[3] = 1.0f;
    return true;
}

bool CoopTownWalkerPose(int player, float *pos, float *rot) {
    if (player < 2 || player > coop::kMaxPlayers) {
        return false;
    }
    coop::BodyScope body(coop::BodySlotOf(player));

    return CoopTownPartnerPose(pos, rot);
}

// R3 S7b (Jep, same rules for everyone): every walker's doors, players 2-6, each by its own pad. Player 2's is the link's port 1 as before
// (NetplayPad: its routing, her menus at rest); players 3-6 have no routing port, so theirs is their agreed pad (as their cameras read it,
// netplay.cpp CameraRouted). Players 3-6 opened no door of their own (the test hook DC_WORLDS_TEST_DOOR_BY stood in for it).
bool CoopTownWalkerTakesDoors(int player) {
    return player >= 1 && player <= coop::kMaxPlayers && !(player >= 3 && Mutated("town_exits_two_only")); // (the twin's: the old two-player bound)
}

static bool CoopTownWalkerDoorPad(int player, InputPadState &pad) {
    // (a walker in play here: the pair partner, or a seat the copies play; player 2's door read the link's port 1 whatever played, its pad at
    // rest when she was not there)
    return CoopTownWalkerTakesDoors(player) && player >= 2 && TownBodyPlays(player) && NetplayRoutedPadOf(coop::PlayerFromWire(player), pad);
}

// R3 S7b: walker player's door press this tick (its own pad's Cross going down), when it may start one (CoopWorldsWalkerMayStart), with its
// place and facing; every walker's press edge is its own, read every tick.
// coop-onepath-h6b (H6 part 2's row, switch ON: she came back as a group of one into his lockstep by his state, and her replay's first tick
// took her back into the building she had left 640 ticks before, LINT REPLAY APART): the edge was left out of the state set (each copy
// reading it every tick from the agreed pads), but a copy coming from another lockstep never read these pads. Her lane in his had held her
// door Cross since her split (his edge: held); her copy kept its own (released) and her replay read a press his step never had. The edge
// is in the state set now (snapshot-allow.txt), with the cave door's Square and the item box's Cross edges (the same class). DC_COOP_MUTATE=door_edge_own
// (twin): each copy's own edge (out of the set), as before.
bool CoopTownWalkerDoorPress(int player, float *pos, float *rot) {
    static bool   cross_was_set[coop::kMaxPlayers + 1] = {};
    COOP_LOCAL_FN(twin) static bool   own_was[coop::kMaxPlayers + 1] = {}; // (the twin's, out of the set)
    bool         *cross_was = Mutated("door_edge_own") ? own_was : cross_was_set;
    InputPadState pad;

    if (player < 1 || player > coop::kMaxPlayers) {
        return false;
    }
    const bool cross = CoopTownWalkerDoorPad(player, pad) && (pad.buttons & kInputCross) != 0;
    const bool pressed = cross && !cross_was[player];

    cross_was[player] = cross;
    return pressed && CoopWorldsWalkerMayStart(player, nullptr, -1) && CoopTownWalkerPose(player, pos, rot);
}

// coop-townstand: spot 2 beside spot as the town picks it (TownSecondSpot: on her ground, short of walls and off event
// ground), for the host's join stand.
void CoopTownSecondSpot(const float *spot, float yaw, const float *other, float *out) {
    TownSecondSpot(spot, yaw, other, out);
}

// R3 S7b item 3 (Jep 11-28): Toan's spot for a resync's header, outdoors with his body loaded (players 2-6's: CoopTownStandForResync).
bool CoopTownToanStandForResync(float *toan_pos, float *toan_yaw) {
    if (g_indoor.on || Chara == nullptr || Chara->frame == nullptr) {
        return false;
    }

    sceVu0FVECTOR at;
    sceVu0FVECTOR rotation;

    Chara->GetPosition(at);
    Chara->GetRotation(rotation);
    toan_pos[0] = at[0];
    toan_pos[1] = at[1];
    toan_pos[2] = at[2];
    *toan_yaw = rotation[1];
    return true;
}

// coop-samerules (the six-player game's desync, 11-24), R3 S7b item 3: player p's (2-6) town body where it stands on this copy now, for a
// resync's header: a copy that joins then loads every body where the host has it, not beside Toan at its own first load (the copies
// already playing had placed it on another tick, with other bodies standing round him). Outdoors, present by its step's own mark
// (TownBodyPresent). One rule for players 2-6: player 2's was the town partner's shown flag in no body's scope (CoopTownPartnerPose).
bool CoopTownStandForResync(int player, float *pos, float *yaw) {
    if (player < 2 || player > coop::kMaxPlayers || g_indoor.on || EdInteriorFlag != 0 || !TownBodyPresent(player - 1)) {
        return false;
    }
    const TownWalker &walker = g_towns[player - 1];
    float             rotation[4] = {};

    if (walker.body != nullptr && walker.body->frame != nullptr) {
        walker.body->frame->GetRotation(rotation);
    }
    std::copy(walker.pos, walker.pos + 3, pos);
    *yaw = rotation[1];
    return true;
}

static void PlaceWalkerForTest(int player, const float *pos);

void CoopTownPlacePartnerForTest(const float *pos) {
    // R3 S11 town (Jep 11-29): the warp's own player, DC_WORLDS_TEST_PARTNER_WARP_PLAYER, player 2 by default (its rows': player 2 by the
    // door). It took the talk hooks' player (DC_COOP_TEST_HOOK_PLAYER, else the pair partner), so with player 3 the hooks' (or the pair
    // partner, a copy that linked first) player 3 was warped and player 2 stayed where it stood: the door then split instead of taking
    // the group in together. DC_COOP_MUTATE=partner_warp_hook (twin): the hooks' player, as before.
    static const int warped = TestEnvPlayer("DC_WORLDS_TEST_PARTNER_WARP_PLAYER", 2);

    PlaceWalkerForTest(Mutated("partner_warp_hook") ? HookPlayer() : warped, pos);
    // coop-v04-roster (DCO-629's row): DC_WORLDS_TEST_PARTNER_WARP2=X:Z[:Y[:YAW]] with DC_WORLDS_TEST_PARTNER_WARP_PLAYER2=P: a second player
    // put at its own place on the same tick, every copy alike (two players at two doors).
    static const char *const second = TestEnv("DC_WORLDS_TEST_PARTNER_WARP2");
    float                    to2[4] = {0.0f, 20.0f, 0.0f, 0.0f};

    if (second != nullptr && std::sscanf(second, "%f:%f:%f:%f", &to2[0], &to2[2], &to2[1], &to2[3]) >= 2) {
        PlaceWalkerForTest(TestEnvPlayer("DC_WORLDS_TEST_PARTNER_WARP_PLAYER2", 3), to2);
    }
}

// A test's warp of one walker (the player's town body) to pos (X, Y, Z, its facing), on this copy.
static void PlaceWalkerForTest(int player, const float *pos) {
    TownScopeIf   hook(player);
    sceVu0FVECTOR to = {pos[0], pos[1], pos[2], 1.0f};

    // pos[3]: her facing (yaw), as the test gives it.
    if (CurTown().body != nullptr && CurTown().body->frame != nullptr) {
        CurTown().body->frame->SetRotation(0.0f, pos[3], 0.0f);
        CurTown().body->SetRotation(0.0f, pos[3], 0.0f);
    }

    sceVu0CopyVector(CurTown().pos, to);
    CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
    CurTown().has_ground = false;
    CurTown().airborne = 0;
    sceVu0FVECTOR now = {0.0f, 0.0f, 0.0f, 0.0f};
    if (CurTown().body != nullptr && CurTown().body->frame != nullptr) {
        // (coop-seat3r2: its drawn body too, as SeatPlaceRound places one: a walker that does not step on this copy that tick, players
        // 3-6's off their own copy, was drawn where it stood)
        CurTown().body->frame->SetPosition(CurTown().pos);
        CurTown().body->SetPosition(CurTown().pos);
        CurTown().body->frame->GetRotation(now);
    }
    std::printf("coop: test: partner to (%.0f %.0f %.0f) facing %.2f (asked %.2f, body %d)\n", pos[0], pos[1], pos[2], now[1], pos[3], CurTown().body != nullptr);
}

// R3 S7b (Jep, same rules for everyone): the town exit a walker stepped onto this tick, and whose (*by): players 2-6 in turn, the first
// that stepped onto one (every walker's taken: one town event a tick, as Toan's walk starts one). It was player 2's alone (her partner's
// g_partner_ground_event): players 3-6 walked over Norune's entrance and nothing started. DC_COOP_MUTATE=town_exits_two_only (twin):
// player 2's alone, as before.
int CoopTownWalkerGroundEvent(int *by, const void *program) {
    int event = 0;

    *by = 0;
    for (int player = 2; player <= coop::kMaxPlayers; player++) {
        TownWalker &walker = g_towns[player - 1];
        const int kind = walker.ground_event;

        walker.ground_event = 0;
        // coop-soakfix3: nothing she stood on before her stand after a town event (her body held on its gate's ground through his walk-out)
        // starts an event: the town's first walk took it before her placement there (link tick 40 against 41). DC_NETPLAY_MUTATE=
        // her_stand_in_event (twin) as for the stand.
        if (walker.stand_after_event && !NetplayMutated("her_stand_in_event")) {
            continue;
        }
        if (!CoopTownWalkerTakesDoors(player)) { // (the twin's old rule: player 2's exits alone)
            continue;
        }
        if (kind > 0 && event == 0 && CoopWorldsWalkerMayStart(player, program, kind)) { // (its exit's own rule: linked, together, its question)
            event = kind;
            *by = player;
        }
    }
    return event;
}

// coop-soakfix3 (tests): the town event of the ground under at (0 none, -1 no ground), for the take's gate line (netplay.cpp).
int CoopTownGroundEventAt(const float *at) {
    float ground = 0.0f;
    int   kind = 0;

    return TownGroundAt(at[0], at[1], at[2], &ground, &kind) ? kind : -1;
}

// coop-joinwarp (tests): the ground under at (her walk's, TownGroundAt), for the story yes's line (coop_worlds' doorgate::DoorYes).
bool CoopTownGroundUnder(const float *at, float *ground) {
    return TownGroundAt(at[0], at[1], at[2], ground, nullptr);
}

// coop-p2skin: Jep's rule (2026-10-24): Xiao is always unlocked for player 2. A linked game's save (game.netplay set, host
// alone included) has her in the party from the start, as her joining does: the party of two and her wooden slingshot,
// equipped. Saved state, so both copies set it on the same town tick (a catch-up replay too) and it is in every save after.
void XiaoAlwaysJoined() {
    if (!Enabled() || !NetplayConfigured() || SaveData == nullptr) {
        return;
    }

    CDngStatusData *status = SaveData->GetDngStatus();

    // coop-townally test hook (DC_COOP_TEST_TOWN_PARTY=N, the town-party3 fixture's maker): the town's party grown to N members, each
    // with its starting weapon equipped, as joining gives it (saved state: every copy on the same town tick, in the fixture after).
    static const int test_party = TestEnvInt("DC_COOP_TEST_TOWN_PARTY", 0);

    if (status != nullptr && test_party > status->party_size && test_party <= 6) {
        static const int starter[6] = {ITEM_WEAPON_DAGGER,    ITEM_WEAPON_WOODEN_SLINGSHOT, ITEM_WEAPON_MALLET,
                                       ITEM_WEAPON_GOLD_RING, ITEM_WEAPON_FIGHTING_STICK,   ITEM_WEAPON_MACHINE_GUN};
        const int        was = status->party_size;

        status->SetPartySize(test_party);
        for (int i = 1; i < test_party; i++) {
            if (status->equipped_weapon_slot[i] < 0 && status->chara_weapons[i][0].item_no < 0) {
                status->GetItem(starter[i], 0);
                status->equipped_weapon_slot[i] = 0;
            }
        }
        std::fprintf(stderr, "coop-test: the town's party grown %d -> %d (DC_COOP_TEST_TOWN_PARTY)\n", was, test_party);
    }

    if (status == nullptr || status->party_size >= 2) {
        if (COOP_LOCAL_FN(log) static bool said = false; status != nullptr && !said) {
            said = true;
            std::fprintf(stderr, "coop: Xiao is in the party already (party %d)\n", status->party_size);
        }

        return;
    }

    const int was = status->party_size;

    status->SetPartySize(2);

    if (status->equipped_weapon_slot[CHARA_XIAO] < 0 && status->chara_weapons[CHARA_XIAO][0].item_no < 0) {
        status->GetItem(ITEM_WEAPON_WOODEN_SLINGSHOT, 0);
        status->equipped_weapon_slot[CHARA_XIAO] = 0;
    }

    std::fprintf(stderr, "coop: Xiao joins the party for player 2 (party %d -> 2; her weapon slot %d, item %d)\n", was,
                status->equipped_weapon_slot[CHARA_XIAO], status->chara_weapons[CHARA_XIAO][0].item_no);
}

// coop-p2doors test hook (DC_COOP_INDOOR_WALK_DOOR=K): once K of her steps have passed in the room (whatever Toan does
// there, his talks and events included), her stick points her at the room's first door (as she would push it, from her
// camera's angle) until she stands on it, as a walk there by hand: her own collision and facing, not a warp. Both
// linked copies step it alike. DC_COOP_DEBUG: her distance to the door every 30 steps.
// coop-foldhooks (Jep 11-24, same rules for everyone): any walker's, in its own step (its BodyScope's CurTown, its own steps in the room):
// DC_COOP_TEST_WALK_DOOR=P:K for player P (2-6); DC_COOP_INDOOR_WALK_DOOR=K is player 2's old spelling. The seats' indoor walk had none.
static bool g_away_done = false; // coop-p2doors: DC_COOP_INDOOR_AWAY's warp done in this room (IndoorDoorForTest)

static bool OwnMesHolds(int player); // coop-pt1111d (below, by CoopTownMesLocksWalker)
static void TalkSpotForTest(int player); // coop-foldhooks (below, by the seats' steps)
static void PlayerAtForTest(int player); // coop-foldhooks (below)

static void WalkToDoorForTest(int player, float &lx, float &ly, float angle) {
    static const char *const spec = TestEnv("DC_COOP_TEST_WALK_DOOR");
    static const int         old_at = TestEnvInt("DC_COOP_INDOOR_WALK_DOOR", 0); // (player 2's)
    COOP_LOCAL_FN(test) static char              room[coop::kMaxPlayers + 1][16] = {};
    COOP_LOCAL_FN(test) static int               steps[coop::kMaxPlayers + 1] = {};
    int                      who = 0, at = 0;
    sceVu0FVECTOR            door;
    float                    rot = 0.0f;

    for (const char *one = spec; one != nullptr && who != player; one = std::strchr(one, ',') != nullptr ? std::strchr(one, ',') + 1 : nullptr) { // (P:K,P:K: several)
        if (std::sscanf(one, "%d:%d", &who, &at) != 2) {
            break;
        }
    }
    if (spec == nullptr) {
        who = old_at > 0 ? TestJoinerPlayer() : 0; // pair: DC_COOP_INDOOR_WALK_DOOR is the joiner's old spelling (coop-seatswap: its seat) (DC_COOP_TEST_WALK_DOOR=P:K names any player)
        at = old_at;
    }
    if (who != player || at <= 0 || player < 2 || player > coop::kMaxPlayers || EdInteriorFlag == 0) {
        return;
    }

    if (std::strncmp(room[player], EdInteriorName, sizeof room[player]) != 0) {
        std::snprintf(room[player], sizeof room[player], "%s", EdInteriorName);
        steps[player] = 0;
    }

    // (after DC_COOP_INDOOR_AWAY's warp, when a test sets one: it walks to the door once Toan is away from it)
    if (++steps[player] < at || (TestEnv("DC_COOP_INDOOR_AWAY") != nullptr && !g_away_done) || !EdInDoorPose(door, &rot)) {
        return;
    }

    const float dx = door[0] - CurTown().pos[0];
    const float dz = door[2] - CurTown().pos[2];
    const float flat = std::hypot(dx, dz);

    if (CoopDebug() && steps[player] % 30 == 0) {
        std::printf("coop: test: walk to the door at step %d (player %d): it at (%.1f %.1f %.1f), door (%.1f %.1f %.1f) facing %.2f, %.1f flat, %.1f in all\n", steps[player], player,
                    CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], door[0], door[1], door[2], rot, flat,
                    std::sqrt(flat * flat + (door[1] - CurTown().pos[1]) * (door[1] - CurTown().pos[1])));
        std::fflush(stdout);
    }

    if (flat < 2.0f) {
        lx = ly = 0.0f;
        return;
    }

    // The walk's move_x = lx cos + ly sin, move_z = ly cos - lx sin, turned back.
    const float mx = dx / flat;
    const float mz = dz / flat;

    lx = mx * cosf(angle) - mz * sinf(angle);
    ly = mx * sinf(angle) + mz * cosf(angle);
}

// coop-p2ground test hook (DC_COOP_INDOOR_WALK_TO=K:X:Z[:X2:Z2]): once K of her steps have passed since she was placed in
// the room (the merge's place, too), her stick points her at (X, Z), then at (X2, Z2), then back, round and round (the
// next leg after 3 s when a wall holds her short of one), as a walk by hand (her own collision). Every 30 steps: where she is and the lowest she has been since the walk began.
static void WalkToSpotForTest(int player, float &lx, float &ly, float angle) {
    if (player != HookPlayer()) { // (coop-foldwalk: every walker's step calls it)
        return;
    }
    COOP_LOCAL_FN(test) static int         leg = 0;
    COOP_LOCAL_FN(test) static int         leg_steps = 0;
    COOP_LOCAL_FN(test) static float       lowest = 0.0f;
    int                at = 0;
    float              to[2][2] = {};

    return;
}

// coop-p2collide test hook (DC_COOP_INDOOR_WALK_INTO=K:villager|toan): once K of her steps out of the room's events have
// passed since she was placed in it, her stick points her at the nearest villager in play (or at Toan) for 360 steps, as a
// walk into them by hand. Every 30 steps (stderr): her flat distance to it, the nearest she has come, and its body's width
// (the radius its wall stands at, CCharacter::PickUpPoly).
static void WalkIntoForTest(int player, float &lx, float &ly, float angle) {
    if (player != HookPlayer()) { // (coop-foldwalk: every walker's step calls it)
        return;
    }
    static const char *spec = TestEnv("DC_COOP_INDOOR_WALK_INTO");
    COOP_LOCAL_FN(test) static float       nearest = 0.0f;
    int                at = 0;
    char               who[16] = "";

    if (spec == nullptr || !g_indoor.on || std::sscanf(spec, "%d:%15s", &at, who) != 2 || g_indoor.ticks < at || g_indoor.ticks >= at + 360) {
        return;
    }

    CCharacter *target = nullptr;
    int         index = -1;
    float       flat = 0.0f;

    if (std::strcmp(who, "toan") == 0) {
        target = Chara;
    } else {
        for (int i = 0; i < 10; i++) {
            sceVu0FVECTOR at_v;

            if (EdVillager[i].initialized == 0 || EdVillager[i].draw_enabled == 0) {
                continue;
            }

            EdVillager[i].GetPosition(at_v);
            const float d = std::hypot(at_v[0] - CurTown().pos[0], at_v[2] - CurTown().pos[2]);

            if (target == nullptr || d < flat) {
                target = &EdVillager[i];
                index = i;
                flat = d;
            }
        }
    }

    if (target == nullptr) {
        return;
    }

    sceVu0FVECTOR to;

    target->GetPosition(to);

    const float dx = to[0] - CurTown().pos[0];
    const float dz = to[2] - CurTown().pos[2];
    const int   steps = g_indoor.ticks - at;

    flat = std::hypot(dx, dz);
    nearest = steps == 0 ? flat : std::min(nearest, flat);

    if (steps % 30 == 0) {
        std::fprintf(stderr, "coop: test: walk into %s %d at step %d: she at (%.1f %.1f %.1f), it at (%.1f %.1f %.1f), %.1f flat, nearest %.1f, its width %.1f\n", who,
                     index, steps, CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], to[0], to[1], to[2], flat, nearest, target->body_width);
    }

    if (flat < 0.5f) {
        lx = ly = 0.0f;
        return;
    }

    const float mx = dx / flat;
    const float mz = dz / flat;

    lx = mx * cosf(angle) - mz * sinf(angle);
    ly = mx * sinf(angle) + mz * cosf(angle);
}

// coop-localfix: player 2's copy waiting to join (its game started, no link yet, not apart): she is drawn as herself there too.
// coop-localfix2: his Toan's arrival in the town her copy waits to join in (PartnerStep's prejoin placing).
struct PreJoinToan {
    bool  set = false;
    int   map = -1;
    float pos[3] = {};
    float yaw = 0.0f;
};
PreJoinToan g_prejoin_toan;

// coop-townapart: a copy whose link just dropped (or went apart) is not waiting to join. On the town step between the link going down and the
// worlds step that takes it apart in place (DropApart), it read as one: the pre-join placing put its game's player beside his Toan's arrival and
// its skin took that place into its own body's record, so it played on there, not where its body stood. DC_COOP_MUTATE=dropped_prejoin (twin):
// as before.
static bool PreJoinP2() {
    const NetSession session = NetSessionNow();
    const bool       left_link = (session == NetSession::Dropped || session == NetSession::Apart) && !Mutated("dropped_prejoin");

    return NetplayJoins() && !NetplayLinkUp() && !CoopWorldsPairApart() && !NetplayHasPlayer() && !left_link && !Mutated("prejoin_toan");
}

// coop-doorfix (Jep's 2026-10-30 Local playtest at Norune's cave door): what the door's event 130 does to its user, played
// beside the game on that player's body, both copies on the same tick (the town's lockstep), so neither player stops the
// other. Read from event.stb (gedit/e01, program 130 at code byte 71604):
// - A wrong item from the Use Item window (_GOTO_USE_ITEM(236)'s answer not 236): CALL 7864 -> 6248 with motion 7: the
//   user turns to the camera over 100 ticks (_TURN_CHARA at 0.2) in motion 7 (flags 2), sound 21 at the 60th, then motion 0
//   and back to the old facing over 60 ticks (0.12). The window itself closed with its confirm sound (menu_save.cpp
//   EventItemSelectKey: a "Miss" pick is confirmed, nothing taken). No message.
// - The cave key (or a Cross at the opened door): the user put at (903.41 0 -497.29) facing 1.5, sound 323, the door's
//   "door1"/"door2" frames of fixed part 3 slide apart 0.3 a tick for 60 ticks, then the user walks (motion 2 at 0.4) to
//   (962 0 -499.24) at 0.6 a tick, turning at 0.1, while the screen fades out over 100 ticks; then _MAP_JUMP(201).
// The user's pad is held throughout (retail's event holds its player). Before, a wrong item was the picker's own "Nothing
// happens." note and the refuse sound, and the key split the pair on its tick, so the other screen lost the user at once.
// DC_COOP_MUTATE=cavenote (twin): the wrong item's note, as before. DC_COOP_MUTATE=cave_split_at_key (twin): the key splits
// the pair at once and the user's copy runs the event alone, as before.
namespace {

constexpr int   kCaveRefusal = 1;
constexpr int   kCaveEntry = 2;
constexpr int   kRefusalTurn = 100; // ticks turning to the camera
constexpr int   kRefusalSound = 60; // its sound 21 on the 60th
constexpr int   kRefusalBack = 60;  // ticks turning back
constexpr int   kEntryDoor = 60;    // ticks the door slides
constexpr int   kEntryWalk = 100;   // ticks walking in under the fade
constexpr float kEntryStart[3] = {903.41f, 0.0f, -497.29f};
constexpr float kEntryTo[3] = {962.0f, 0.0f, -499.24f};
constexpr float kEntryYaw = 1.5f;

} // namespace

struct CaveAct {
    int   kind = 0;  // kCaveRefusal, kCaveEntry, 0 none
    int   ticks = 0; // its steps so far
    float yaw = 0.0f; // the user's facing at its start (refusal: turned back to)
    float from[4] = {}; // where the user stood at its start
    float look[4] = {}; // refusal: the user's camera's eye at its start
    bool  done = false; // entry: walked in, the split due (CoopTownCaveKeyUsed gives the user once)
    int   motion = 0;   // the motion it plays (put back when the game's walk or an event's end set another)
    int   flags = 0;
    float speed = -1.0f;
};

CaveAct g_cave_act[coop::kMaxPlayers]; // by player number - 1 (in snapshot-allow.txt: an act is game state on both copies)
COOP_SHARED(g_cave_act);
int     g_cave_door_open = 0; // the door's slide (in steps of 0.3): opening during an entry, closing on the stayer's copy after it
COOP_SHARED(g_cave_door_open);

bool CaveDoorFixOff(const char *twin) {
    return Mutated(twin);
}

// The player whose body is the game's own (Chara) on this copy: player 1 together; apart, this copy's player.
static int TownResident() {
    return CoopWorldsPairApart() ? coop::OwnPlayer().n() : 1;
}

// The body the player's act moves: the game's walker, or (together) the town partner's.
static CCharacter *CaveActor(int player) {
    if (player == TownResident()) {
        return Chara;
    }

    return CoopWorldsPairApart() ? nullptr : TownOf(player).body;
}

static void CaveActorPos(int player, float *out) {
    if (player == TownResident()) {
        Chara->GetPosition(out);
    } else {
        sceVu0CopyVector(out, TownOf(player).pos);
    }
}

static void CaveActorPlace(int player, const float *at) {
    if (player == TownResident()) {
        Chara->SetPosition(const_cast<float *>(at));
        return;
    }

    for (int i = 0; i < 3; i++) {
        TownOf(player).pos[i] = at[i];
        TownOf(player).velocity[i] = 0.0f;
    }
}

static float CaveActorYaw(int player) {
    sceVu0FVECTOR rotation;

    if (player == TownResident()) {
        Chara->GetRotation(rotation);
    } else {
        TownOf(player).body->frame->GetRotation(rotation);
    }
    return rotation[1];
}

static void CaveActorFace(int player, float yaw) {
    if (player == TownResident()) {
        Chara->SetRotation(0.0f, yaw, 0.0f);
        return;
    }

    TownOf(player).body->frame->SetRotation(0.0f, yaw, 0.0f);
    TownOf(player).body->SetRotation(0.0f, yaw, 0.0f);
}

static void CaveActorMotion(int player, int motion, int flags, float speed) {
    CCharacter *body = CaveActor(player);

    if (player == TownResident()) {
        Chara->SetMotion(motion, flags);
        Chara->SetMotionSpeed(speed);
        return;
    }

    body->motion_no = motion;
    body->motion_flags = flags;
    body->motion_speed = speed;
    TownOf(player).motion = motion;
}

// The user's camera's eye: the game's for the resident, hers for the partner together (both stepped on both copies).
static void CaveActorCameraEye(int player, float *out) {
    if (player != TownResident() && g_town_cam.ready && g_town_cam.camera != nullptr) {
        g_town_cam.camera->GetPos(out);
    } else {
        MainCamera.GetPos(out);
    }
}

static void CaveActorTurnTo(int player, const float *at, const float *to, float rate) {
    CaveActorFace(player, AngleInterpolate(CaveActorYaw(player), atan2f(to[0] - at[0], to[2] - at[2]), rate, INTERPOLATE_STEP));
}

// The act's motion, set now and kept (an event's end, EdEventFinish, sets the main character's to 0).
static void CaveActMotion(int player, CaveAct &act, int motion, int flags, float speed) {
    act.motion = motion;
    act.flags = flags;
    act.speed = speed;
    CaveActorMotion(player, motion, flags, speed);
}

// The door's two leaves, as _HOBJ_FIXPARTS(n, 3, "door1"/"door2") and _SET_OBJ_POS put them: each of fixed part 3's frames'
// named child at (0 0 -/+ 0.3 n).
static void CaveDoorSlide(int steps) {
    if (pEditGround == nullptr) {
        return;
    }

    CMapParts &part = pEditGround->fixed_parts[3];
    CFrame    *frames[9] = {part.frame[0], part.frame[1], part.frame[2], part.frame[3], part.GetCollisionFrame(), part.shadow_frame, part.shade_frame,
                            part.camera_frame, part.ripple_frame};

    for (int leaf = 0; leaf < 2; leaf++) {
        sceVu0FVECTOR at = {0.0f, 0.0f, (leaf == 0 ? -0.3f : 0.3f) * (float) steps, 1.0f};

        for (CFrame *frame : frames) {
            if (CFrame *named = frame != nullptr ? frame->SearchFrame((char *) (leaf == 0 ? "door1" : "door2")) : nullptr) {
                named->SetPosition(at);
            }
        }
    }
    g_cave_door_open = steps;
}

// coop-escapecave (the developer's rc4 playtest, 2026-11-18: "Toan just escaped from the dungeon and after he escaped, it brought him to the
// dungeon level selector instead of town"): an act belongs to the town load it began in, yet nothing ended one when that load did.
// Both walked in at the cave door together, hers first: the split at the end of her walk took her copy out of town with his walk
// still under way there (step 120 of 160), and it stayed in her copy's state set (snapshot-allow.txt). He later joined her on a
// floor she was on first, so his copy took her state, his stale walk with it. Back in Norune (the Escape; any way to town alike),
// the town's walk stepped it on from step 120: about 45 ticks after the arrival it "walked in", and the split and the cave jump
// took him straight back to the cave's floor menu. On this copy his own walk had ended (and was used) long before. Every session
// reset (each mode end's state take, a resync's, a quit: the zone loads again) ends the acts and the door's slide with the town
// they played in; a merge's snapshot sets them again afterwards where the stayer's town still has them. Every copy alike.
// DC_COOP_MUTATE=cave_act_kept_over_reset (twin): kept, as before.
namespace coop {
static void CaveActsResetForSession() {
    if (Mutated("cave_act_kept_over_reset")) {
        return;
    }
    for (int player = 1; player <= coop::kMaxPlayers; player++) {
        if (const CaveAct &act = g_cave_act[player - 1]; act.kind != 0) {
            std::fprintf(stderr, "coop-town: cave act: player %d's %s (step %d%s) ends with the town's load (the session reset)\n", player,
                         act.kind == kCaveRefusal ? "refusal" : "entry", act.ticks, act.done ? ", walked in" : "");
        }
        g_cave_act[player - 1] = CaveAct{};
    }
    g_cave_door_open = 0;
    std::fflush(stderr);
}
} // namespace coop

static void CaveActTrace(int player, const CaveAct &act, const char *what) {
    sceVu0FVECTOR at;

    CaveActorPos(player, at);
    std::fprintf(stderr, "coop-town: cave act: player %d %s step %d at (%.1f %.1f) yaw %.2f motion %d door %d %s at link tick %lld\n", player,
                 act.kind == kCaveRefusal ? "refusal" : "entry", act.ticks, at[0], at[2], CaveActorYaw(player), (int) CaveActor(player)->motion_no,
                 g_cave_door_open, what, (long long) NetplayLinkTick());
    std::fflush(stderr);
}

bool CoopTownCaveActs(int player) {
    return player >= 1 && player <= coop::kMaxPlayers && g_cave_act[player - 1].kind != 0;
}

// The pad the game reads (port 0) is held while its player acts, or (coop-cavehold) a door's message waits for their Cross.
bool CoopTownCaveHoldsGamePad() {
    return mode == GAME_MODE_EDIT && (CoopTownCaveActs(TownResident()) || coop::TownNoteHolds(TownResident()));
}

void CoopTownCaveRefusal(int player) {
    if (CaveActor(player) == nullptr || CoopTownCaveActs(player)) {
        return;
    }

    CaveAct &act = g_cave_act[player - 1];

    act = CaveAct{};
    act.kind = kCaveRefusal;
    act.yaw = CaveActorYaw(player);
    CaveActorPos(player, act.from);
    CaveActorCameraEye(player, act.look);
    CaveActMotion(player, act, 7, 2, -1.0f);
    if (player == TownResident()) {
        chara_mode |= 2; // EdMoveChara keeps off its motion, as off a landing's (ebattle.cpp), from this tick on
    }
    std::fprintf(stderr, "coop-town: cave act: player %d's wrong item at the cave door: retail's refusal on the user (motion 7, to the camera at (%.0f %.0f))\n",
                 player, act.look[0], act.look[2]);
    std::fflush(stderr);
}

// Whether the user's key (or Cross at the opened door) walks them in beside the game first (together), rather than the
// door's event on the user's copy at once (apart, or the twin).
bool CoopTownCaveEntry(int player) {
    if (CaveDoorFixOff("cave_split_at_key") || !CoopWorldsLinkedTogether() || CaveActor(player) == nullptr || CoopTownCaveActs(player)) {
        return false;
    }

    CaveAct &act = g_cave_act[player - 1];

    act = CaveAct{};
    act.kind = kCaveEntry;
    for (int i = 0; i < 3; i++) {
        act.from[i] = kEntryStart[i];
    }
    act.from[3] = 1.0f;
    CaveActorPlace(player, act.from);
    CaveActorFace(player, kEntryYaw);
    CaveActMotion(player, act, 0, 0, -1.0f);
    if (player == TownResident()) {
        chara_mode |= 2;
    }
    {
        SoundOwner sound(0); // the door is the world's: both screens hear it open
        SndSePlay(323, -1, 0);
    }
    CaveActTrace(player, act, "starts");
    return true;
}

// Whether any player (1-6) acts at the cave door now: the opened door stays open for them. It asked players 1 and 2 alone, so the door
// slid shut on a player 3-6 walking in. DC_COOP_MUTATE=cave_door_open_two (twin): players 1 and 2, as before.
static bool AnyCaveAct() {
    const int last = Mutated("cave_door_open_two") ? 2 : coop::kMaxPlayers;

    return std::any_of(g_cave_act, g_cave_act + last, [](const CaveAct &act) { return act.kind != 0; });
}

// Each town tick (walk), both copies: the acts go on a step.
static void CaveActsStep() {
    // The stayer's door closes again after the other walked in (this copy alone, apart: the user's left the town).
    if (g_cave_door_open > 0 && !AnyCaveAct()) {
        CaveDoorSlide(g_cave_door_open - 1);
        if (g_cave_door_open == 0) {
            std::fprintf(stderr, "coop-town: cave act: the cave door shut again on this copy at link tick %lld\n", (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
    }

    for (int player = 1; player <= coop::kMaxPlayers; player++) {
        CaveAct &act = g_cave_act[player - 1];

        if (act.kind == 0 || act.done) {
            continue;
        }
        if (CaveActor(player) == nullptr) { // a split or a merge since it began (the copies start again from one state)
            act = CaveAct{};
            chara_mode &= ~2;
            continue;
        }

        act.ticks++;

        // The user stands where the act has them (the game's walk would push the walker back out of the door's leaves) in
        // its motion.
        CaveActorPlace(player, act.from);
        if (CaveActor(player)->motion_no != act.motion) {
            CaveActorMotion(player, act.motion, act.flags, act.speed);
        }

        if (act.kind == kCaveRefusal) {
            if (player == TownResident()) {
                chara_mode |= 2; // EdMoveChara keeps off its motion, as off a landing's (ebattle.cpp)
            }

            if (act.ticks <= kRefusalTurn) {
                CaveActorTurnTo(player, act.from, act.look, 0.2f);
                if (act.ticks == kRefusalSound) {
                    SoundOwner sound(player); // the user's screen
                    SndSePlay(21, -1, 0);
                    std::fprintf(stderr, "coop-town: cave act: player %d's refusal sound 21 at step %d\n", player, act.ticks);
                }
                if (act.ticks == kRefusalTurn) {
                    CaveActMotion(player, act, 0, 0, -1.0f);
                    act.look[0] = act.from[0] + sinf(act.yaw);
                    act.look[2] = act.from[2] + cosf(act.yaw);
                }
            } else {
                CaveActorTurnTo(player, act.from, act.look, 0.12f);
            }

            if (act.ticks % 10 == 0 || act.ticks == 1) {
                CaveActTrace(player, act, "");
            }
            if (act.ticks >= kRefusalTurn + kRefusalBack) {
                CaveActTrace(player, act, "ends");
                act = CaveAct{};
                if (player == TownResident()) {
                    chara_mode &= ~2;
                }
            }
            continue;
        }

        // The entry: the door slides, then the user walks in under the fade.
        if (player == TownResident()) {
            chara_mode |= 2;
        }

        if (act.ticks <= kEntryDoor) {
            CaveDoorSlide(act.ticks);
            if (act.ticks == kEntryDoor) {
                CaveActMotion(player, act, 2, 0, 0.4f);
            }
        } else {
            CaveActorTurnTo(player, act.from, kEntryTo, 0.1f);
            const float yaw = CaveActorYaw(player);
            const float left = std::hypot(kEntryTo[0] - act.from[0], kEntryTo[2] - act.from[2]);
            const float step = std::min(0.6f, left);

            act.from[0] += step * sinf(yaw);
            act.from[2] += step * cosf(yaw);
            CaveActorPlace(player, act.from);
        }

        if (act.ticks % 10 == 0 || act.ticks == 1) {
            CaveActTrace(player, act, "");
        }
        if (act.ticks >= kEntryDoor + kEntryWalk) {
            act.done = true;
            CaveActTrace(player, act, "walked in: the split");
        }
    }
}

// The user's screen fades out as the user walks in (draw only, the user's copy).
void CoopTownCaveDraw() {
    const int local = coop::LinkPlayer().n();

    if (local < 1 || local > coop::kMaxPlayers || g_cave_act[local - 1].kind != kCaveEntry) {
        return;
    }

    const int     ticks = g_cave_act[local - 1].ticks;
    const int     alpha = std::clamp((ticks - kEntryDoor) * 0x80 / kEntryWalk, 0, 0x80);
    const spRGBA  black = {0x00, 0x00, 0x00, (unsigned char) alpha};

    if (alpha > 0) {
        set2DSpriteC4(Vif1Packet, CRect_i_(0, 0, 640, 512), (spRGBA *) &black, (spRGBA *) &black, (spRGBA *) &black, (spRGBA *) &black);
    }
}

// The user's act body step in place of her walk (the partner's), as the act moved her.
static bool CaveActPartnerStep(int player) {
    if (!CoopTownCaveActs(player) || player == TownResident()) {
        return false;
    }

    CCharacter   *body = CurTown().body;
    sceVu0FVECTOR rotation;

    body->motion_type.motion_info->speed = 0.05f;
    body->frame->SetPosition(CurTown().pos);
    body->frame->GetRotation(rotation);
    body->SetPosition(CurTown().pos);
    body->SetRotation(rotation[0], rotation[1], rotation[2]);
    body->Step();
    body->ShadowStep();
    body->ClothStep(0);
    CurTown().visible = true;
    CurTown().stood = true;
    return true;
}

// coop-doorfade: player 1's copy, his door opening apart: she stands where she was (her pad is no longer this copy's to
// know), at rest, drawn through the fade.
static bool g_doorfade_stood = false; // said once a door
COOP_LOCAL(g_doorfade_stood, "this copy's drawing: what it drew and how (presentation)");
// coop-dunentry: how long her way out's fade runs on her screen, as his copy keeps her drawn (ED_MODE_DOOR_OPEN's 101 frames).
// coop-onepath S7c: in town steps, not wall clock: with a star leaver both copies that stay (the host and player 2, in lockstep) stand it,
// and its body's shown flag is summed state (the seats' hash, the put-away), so both must end the fade on one tick. It was 1700 ms of
// each copy's own clock: the host's and player 2's ended 1300 ticks apart on an unpaced run.
constexpr int kHerLeaveTicks = 101;
// Per player (2-6): the town steps its body has stood through its way out's fade on this copy (0 not yet, -1 said: till its next way out).
static int g_leave_drawn[coop::kMaxPlayers] = {};
COOP_LOCAL(g_leave_drawn, "the town walk's: a leaver's body stood through its way out's fade (each staying copy alike, by town steps)");

// Whether player's way out's fade still holds its body here: its leave on (CoopWorldsLeftMs), its body shown or standing, its fade not yet
// over and said (JoinerPrologue's step after its kHerLeaveTicks). Before the put-away of a body whose player plays nowhere here
// (StepTownWalkers): a star leaver is out of the lockstep on its split's next tick, and was put away before its fade's first step.
static bool LeaveFadeHolds(coop::PlayerNum player) {
    const int drawn = g_leave_drawn[player.slot()];

    return CoopWorldsLeftMs(player) >= 0 && !Mutated("herleave_hides") && drawn >= 0 && drawn <= kHerLeaveTicks &&
           (drawn > 0 || g_towns[player.slot()].visible);
}

// coop-dooranim: the building's door a player 2-6 opens in town (their Cross at it, CoopTownWalkerDoorTakesOver, every copy's one tick): the
// copies that stay show them opening it through their fade.
struct LeaveDoor {
    long long     tick = -1; // the link tick of their Cross
    int           motion = 0;
    bool          on = false;
    sceVu0FVECTOR pos = {}, rot = {};
};
static LeaveDoor g_leave_door[coop::kMaxPlayers];
COOP_LOCAL(g_leave_door, "the town walk's: the door a leaver opens through its way out's fade (each staying copy alike)");

static void DoorLeaveNote(int player) {
    LeaveDoor     &door = g_leave_door[coop::PlayerSlot(player)];
    sceVu0FVECTOR  pos, rot;
    ED_EVENT_PARAM param;

    door = LeaveDoor{};
    if (EditMapInfo == nullptr || !CoopTownWalkerPose(player, pos, rot) ||
        EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &param, pos, rot, NowTime) == 0 || param.kind != ED_EVENT_POINT_DOOR ||
        param.point == nullptr || param.point->side == 0) {
        return;
    }
    door.tick = NetplayLinkTick();
    door.motion = EdGetDoorMotion(param.point->linked_value, param.point->side > 0);
    sceVu0CopyVector(door.pos, param.position);
    sceVu0CopyVector(door.rot, param.rotation);
}

// Its fade's first step: a leave by that door (the Cross a moment ago), not by another way: the body goes to the door's own spot.
static void DoorLeaveBegins(coop::PlayerNum player) {
    LeaveDoor &door = g_leave_door[player.slot()];

    door.on = door.tick >= 0 && std::llabs(NetplayLinkTick() - door.tick) <= 2 && !Mutated("dooranim_off");
    door.tick = -1;
    if (door.on) {
        g_towns[player.slot()].body->SetPosition(door.pos);
        g_towns[player.slot()].body->SetRotation(door.rot[0], door.rot[1], door.rot[2]);
    }
}

static void StandThroughDoorFade(coop::PlayerNum player) { // (player: the body in scope, its log line's)
    CCharacter *body = CurTown().body;

    body->motion_type.motion_info->speed = 0.05f;
    if (const int motion = keyCtrl(0.0f, 0.0f, body->motion_type.motion_info); motion != CurTown().motion) {
        body->motion_no = motion;
        body->motion_flags = 0;
        body->motion_speed = -1.0f;
        CurTown().motion = motion;
    }

    body->Step();
    CoopDoorBodyFollow(body); // coop-dooranim
    body->ShadowStep();
    body->ClothStep(0);
    CurTown().visible = true;

    if (!g_doorfade_stood) {
        g_doorfade_stood = true;
        std::printf("coop: his door opens apart: player %d stands at (%.0f %.0f %.0f) through its fade\n", player.n(), CurTown().pos[0], CurTown().pos[1],
                    CurTown().pos[2]);
    }
}

// The partner's step, in town or (g_indoor.on) inside a building.
// coop-soakfix3: a join's stand taken inside a town event (kSpawnAfterEvent): on the first walk after the event's end, on every copy alike
// (the town's walk, both copies' one tick), she goes to spot 2 of Toan's stand there (his place the event's end gave him), and what her
// body stood on through the event (its gate's ground) starts nothing.
static void StandAfterEvent() {
    if (!CurTown().stand_after_event || ::GameMode != ED_MODE_WALK || EdInteriorFlag != 0 || Chara == nullptr || CurTown().body == nullptr ||
        CurTown().body->frame == nullptr) {
        return;
    }
    CurTown().stand_after_event = false;

    sceVu0FVECTOR toan;
    sceVu0FVECTOR rotation;
    float         spot[3];
    float         ground = 0.0f;
    int           kind = 0;

    Chara->GetPosition(toan);
    Chara->GetRotation(rotation);
    TownSecondSpot(toan, rotation[1], toan, spot);
    CurTown().pos[0] = spot[0];
    CurTown().pos[1] = spot[1];
    CurTown().pos[2] = spot[2];
    CurTown().pos[3] = 1.0f;
    CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
    CurTown().body->frame->SetPosition(CurTown().pos);
    CurTown().body->frame->SetRotation(0.0f, rotation[1], 0.0f);
    CurTown().body->SetPosition(CurTown().pos);
    CurTown().body->SetRotation(0.0f, rotation[1], 0.0f);
    CurTown().ground_event = 0;
    TownGroundAt(spot[0], spot[1], spot[2], &ground, &kind);
    CurTown().ground_kind = kind;

    const float dx = spot[0] - toan[0];
    const float dz = spot[2] - toan[2];

    std::printf("coop: P2 placed at spot 2 of Toan's after the town event at (%.0f %.0f %.0f), Toan at (%.0f %.0f %.0f), %.0f apart, ground event %d, link tick %lld\n",
                spot[0], spot[1], spot[2], toan[0], toan[1], toan[2], std::sqrt(dx * dx + dz * dz), kind, NetplayLinkTick());
    std::fflush(stdout);
}

// Each tick of the town's event mode (editloop, after EventMode): whatever stands for the game's player on an apart copy follows
// what the event did to him. DC_COOP_DEBUG: a line at each change and each 30 ticks, the drawn player's model, place and motion beside
// the game's player's (x-cave-walk reads them).
void CoopTownEventStep() {
    // (coop-ownbody: together too, his body through the event; DC_COOP_MUTATE=talk_body_toan: apart alone, as before)
    if (!Enabled() || (!CoopWorldsPairApart() && Mutated("talk_body_toan")) || EdInteriorFlag != 0 || Chara == nullptr || Chara->frame == nullptr) {
        return;
    }

    const bool hers = NetplayJoins() && !NetplayLinkUp() && !NetplayStayerMerge() && !CoopTownSwapDeferred() && !g_indoor.on && pEditGround != nullptr &&
                      SaveData != nullptr && SaveData->GetDngStatus() != nullptr;

    if (hers && Mutated("event_skin_stands")) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "coop-town: test: event_skin_stands: her skin not stepped in the town's event %d\n", (int) EdEventInfo.event_no);
        }
    } else if (hers) {
        TownSkinEventStep();
    }

    // coop-cavewalk: player 1's own body (he plays another member) on his copy apart, the same way.
    float     body_pos[4] = {};
    int       body_member = -1;
    int       body_motion = -1;
    const bool body = !hers && GameBodyEventStep(body_pos, &body_member, &body_motion);

    if (!hers && Mutated("event_body_toan") && body_member < 0) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said && coop::Member(0) > CHARA_TOAN) {
            said = true;
            std::fprintf(stderr, "coop-town: test: event_body_toan: Toan stands in for player 1's body in the town's event %d\n", (int) EdEventInfo.event_no);
        }
    }

    if (!CoopDebug()) {
        return;
    }
    sceVu0FVECTOR game;
    coop::BodyScope skin_scope(SkinSlot()); // (R3 S2b: the skin's slot)
    const bool    skin = hers && g_town_skin && CurTown().visible && CurTown().body != nullptr;
    const float  *drawn = skin ? CurTown().pos : body ? body_pos : game;
    const int     member = skin ? CurTown().loaded : body ? body_member : CHARA_TOAN;
    const int     motion = skin ? (int) CurTown().body->motion_no : body ? body_motion : (int) Chara->motion_no;
    static const char *const kMemberNames[6] = {"Toan", "Xiao", "Goro", "Ruby", "Ungaga", "Osmond"};

    // coop-loghitch (a tick's line a debug run's hitch): when the event, model or motion changes, and each 30 ticks between
    COOP_LOCAL_FN(log) static int said_event = -1, said_member = -2, said_motion = -2, quiet = 0;
    const int                     event_no = (int) EdEventInfo.event_no;
    if (event_no == said_event && member == said_member && motion == said_motion && ++quiet < 30) {
        return;
    }
    said_event = event_no, said_member = member, said_motion = motion, quiet = 0;
    Chara->GetPosition(game);
    std::fprintf(stderr, "coop-town: p%d apart in town event %d: player %d drawn as %s at (%.1f %.1f) motion %d; the game's player at (%.1f %.1f) motion %d\n",
                 coop::OwnPlayer().n(), (int) EdEventInfo.event_no, coop::OwnPlayer().n(), member >= 0 && member < 6 ? kMemberNames[member] : "?", drawn[0], drawn[2],
                 motion, game[0], game[2], (int) Chara->motion_no);
}

// coop-six wave 5 (N1): a town walker's step from its stick, moved by the camera angle already (move_x, move_z): its speed, the
// town's move check and floor, its rescue, its motion and its frame's step, for the walker in scope (CurTown): her own (PartnerStep,
// partner_body) as before, or a test seat's (players 3-6). Its ground events (its exits) are every walker's (R3 S7b); the debug lines hers.
static void TownBodyMove(float lx, float ly, float move_x, float move_z, bool partner_body) {
    // coop-onemove: EdMoveChara's own pace (EdRunSpeed: 1.0 in a room, else 1.6), by this walker's tuning, so a change to the game's walk
    // reaches players 2-6 as it reaches the game's player. DC_COOP_MUTATE=onemove_resident (twin): the constants this copied, untuned.
    const bool room = g_indoor.on || EdMoveCharaInfo.interior != 0;
    const float tuning = coop::MoveBodiesUntuned() ? 1.0f : coop::MoveRunScale(coop::BodyPlayerNo());
    if (lx != 0.0f || ly != 0.0f) {
        coop::SayBodyRunForTest(coop::BodyPlayerNo(), EdRunSpeed(room, tuning), room ? "town room" : "town"); // (coop-onemove's row)
    }
    // root1 step 10 (onemove report's town gaps): its walk is retail's (EdWalkPace: the pace, slowed by the lean of the floor it landed on
    // last, the run past 0.85 of the stick else the walk at its speed; EdWalkFall: gravity to a floor of -4, the land and fall motions),
    // with its own last step (g_walk_steps: the floor, its lean, its mode). It was co-op's copy: the full step up any slope, a fall to -10
    // a tick (2.5 times Toan's), the dungeon's motion pick (keyCtrl) and no land or fall motion. DC_COOP_MUTATE=walker_walk_own (twin): no
    // floor's lean, the fall to -10 and keyCtrl's pick, as before.
    const bool    own_walk = Mutated("walker_walk_own");
    WalkStepLast &last = g_walk_steps[coop::CurSlot()];
    int          &mode = WalkerMode(Mutated("walk_mode_shared") ? &last.mode : nullptr); // (coop-v04-walksteps: this copy's own)
    float         step[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int           motion = 0;
    float         motion_speed = -1.0f;

    EdWalkPace(lx, ly, move_x, move_z, room, false, tuning, own_walk ? 0 : last.landed, last.normal, step, &motion, &motion_speed);
    // coop-ledgeguard: its step off a town's open edge held, as Toan's is (TownLedgeHolds)
    if (TownLedgeHolds(coop::CurSlot() + 1, CurTown().pos, step[0], step[2])) {
        lx = ly = move_x = move_z = 0.0f;
        step[0] = step[2] = 0.0f;
        motion = 0;
        motion_speed = -1.0f;
    }

    CurTown().velocity[0] = step[0];
    CurTown().velocity[2] = step[2];

    CCharacter *body = CurTown().body;

    // (retail's walk motion, as EdMoveChara sets the game's player's: not while its landing plays or it is in the air)
    if ((mode & 6) == 0 || own_walk) {
        body->motion_type.motion_info->speed = 0.05f;
        if (own_walk) { // (the twin's: the dungeon's pick, its walk's speed in the motion table)
            motion = keyCtrl(lx, ly, body->motion_type.motion_info);
            motion_speed = -1.0f;
        }
        body->SetMotion(motion, 0);
        body->SetMotionSpeed(motion_speed);
    }

    // coop-v03pt2-g12 (Jep's v0.3 playtest 2, item 17: split screen, player 2 as Ruby: "when ruby starts running, her bangles appear in
    // midair in front of her for 1 frame", never on player 1's screen). Its facing turns toward the stick as retail's EdMoveChara turns
    // the game's player in town: AngleInterpolate, at most 0.2 a tick (the game's player 1 turns so on every copy). It was put on the
    // stick's way in one tick: a run start from standing the other way turned her whole body up to half a turn between two ticks, her
    // hands swapped sides (each hand part 20-25 from its last place), and the frames drawn between the ticks (frame interpolation,
    // each part on its own from its last place to its new) carried her bangles across in front of her. Every walker 2-6 alike.
    // DC_COOP_MUTATE=walker_turn_snap (twin): the stick's way in one tick, as before.
    if (move_x != 0.0f || move_z != 0.0f) {
        sceVu0FVECTOR facing;

        body->frame->GetRotation(facing);
        body->frame->SetRotation(0.0f, Mutated("walker_turn_snap") ? atan2f(move_x, move_z) : AngleInterpolate(facing[1], atan2f(move_x, move_z), 0.2f, INTERPOLATE_STEP),
                                 0.0f);
    }

    CCPoly       *polys;
    int           count = GatherTownPolys(CurTown().pos, &polys);
    sceVu0FVECTOR moved = {0.0f, 0.0f, 0.0f, 1.0f}; // (w: MoveCheck leaves it; R2, see coop_core.cpp Walk)
    MoveCheckInfo info;

    count += PartnerBodyPolys(CurTown().pos, CurTown().velocity[0] != 0.0f || CurTown().velocity[2] != 0.0f, &polys[count]); // coop-p2collide, coop-nopush

    MoveCheck(CurTown().pos, CurTown().velocity, moved, &info, polys, count, 0);
    sceVu0CopyVector(CurTown().pos, moved);

    // coop-p2ground (Jep's 2026-10-27 run: "P2 becomes able to fall out of the map when P2 is in the mayor's house with P1"):
    // a room's parts leave holes in its floor (the mayor's, round its lower half), and EdMoveChara stands Toan on the
    // room's floor at 0 below them; her walk stands on it too. DC_COOP_MUTATE=indoor_no_floor (twin): she falls through.
    const bool floor = (g_indoor.on || EdMoveCharaInfo.interior != 0) && CurTown().pos[1] < 0.0f && !Mutated("indoor_no_floor");

    if (floor) {
        CurTown().pos[1] = 0.0f;
    }

    // root1 step 10: its fall, retail's (EdWalkFall: on the room's floor at 0 too, as EdMoveChara lands Toan there)
    last.landed = info.landed != 0 || floor ? 1 : 0;
    // (MoveCheck writes ground_poly only when it found a floor; retail's move_info keeps the last one: on a room's floor at 0 with no
    // polygon under it, as over the mayor's house's holes, its lean stays the last floor's, never this tick's unset info's)
    if (info.ground_found != 0) {
        std::copy(info.ground_poly.normal, info.ground_poly.normal + 4, last.normal);
    }
    if (own_walk) {
        CurTown().velocity[1] = last.landed != 0 ? 0.0f : std::max(CurTown().velocity[1] - 0.1f, -10.0f);
    } else {
        EdWalkFall(body, last.landed, CurTown().view != 0, &CurTown().velocity[1], &mode);
    }

    if (info.landed != 0 || floor) {
        CurTown().airborne = 0;
        sceVu0CopyVector(CurTown().ground, CurTown().pos);
        CurTown().has_ground = true;
        CurTown().high_camera = info.landed != 0 && info.ground_poly.attr.area_kind == AREA_KIND_HIGH_CAMERA;
        if (info.landed != 0) {
            body->SetFootSoundID(info.ground_poly.attr.foot_sound); // coop-doorfade: her footsteps, by the ground
        }

        // coop-worlds: the event of the polygon she stepped onto (once per arrival on it), for her town exits. (The
        // room's floor at 0 is no polygon: kind 0.)
        const int kind = info.landed != 0 ? info.ground_poly.attr.ground_kind : 0;

        // (R3 S7b: every walker's, players 2-6: its own exits)
        if (!g_indoor.on && kind > 0 && kind != CurTown().ground_kind) { // coop-inbuild: a room's are Toan's
            CurTown().ground_event = kind;
        }

        CurTown().ground_kind = kind;
    } else {
        CurTown().airborne++;
    }

    // The partner roams the town freely: exits, doors and talk key off Toan (Chara), so walking onto
    // them does nothing for it. Only when it is off the walkable ground (fallen through, or two seconds
    // without a floor under it) is it rescued: back on the last ground it stood on, or beside Toan if
    // it never stood on any.
    CurTown().rescued = std::max(CurTown().rescued - 1, 0);
    if (CurTown().airborne > kTownAirborneTicks || (CurTown().has_ground && CurTown().pos[1] < CurTown().ground[1] - kTownFall)) {
        // (issue 333: a Georama part put down at its last ground pushed the body off it into a hole, and it was put back there and fell for good:
        // a second fall soon after a rescue goes beside Toan)
        if (CurTown().has_ground && CurTown().rescued == 0) {
            sceVu0CopyVector(CurTown().pos, CurTown().ground);
            CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
        } else {
            PlaceBesideToan(CurTown().has_ground ? "rescue: fell again from its last ground" : "rescue: off the ground, never stood on any");
            CurTown().has_ground = false;
        }
        CurTown().rescued = kTownRescueAgain;

        std::fprintf(stderr, "coop: town partner rescued to (%.0f %.0f %.0f) (%s)\n", CurTown().pos[0], CurTown().pos[1], CurTown().pos[2],
                    CurTown().airborne > kTownAirborneTicks ? "airborne too long" : "fell below its last ground");
        CurTown().airborne = 0;
    }

    CurTown().motion = body->motion_no; // (root1 step 10: retail's walk set it above, its landing and fall in EdWalkFall)

    sceVu0FVECTOR rotation;

    body->frame->SetPosition(CurTown().pos);
    body->frame->GetRotation(rotation);
    body->SetPosition(CurTown().pos);
    body->SetRotation(rotation[0], rotation[1], rotation[2]);
    // Osmond's propeller turns in town too (coop_combat.cpp SpinPropeller).
    if (CurTown().loaded == CHARA_OSMOND) {
        SpinPropeller(body, &CurTown().propeller);
    }

    body->FootSoundEnable(Mutated("town_silent") ? 0 : 1); // coop-footsteps: the skin's are off (TownSkinStep)
    body->Step();
    FootstepNote(body, "her"); // coop-doorfade
    body->ShadowStep();
    body->ClothStep(0); // its cloth (Goro's cape) hangs from it, as in the dungeons
    CurTown().visible = true;
    CurTown().stood = true; // coop-nopush
    if (partner_body) {
        TownDebugLog();
    }
}

// coop-onepath S6 (Jep 12-02, one path for every joiner 2-6): the town's prologue, once a step (TownPrologueOnce: what no walker's record
// holds) and per joiner (JoinerPrologue: its own record, its presence), then every walker's walk (TownWalkerStep, StepTownWalkers' loop).
// It was the pair partner's prologue alone (PartnerStep, PartnerStepOfPair): player 2's skin, pre-join place, fades and presence; players
// 3-6 walked by the link's seats with none of it. The pair worlds layer's gates (this copy apart, its skin, the door's and the way out's
// fades) are per player (CoopWorldsPlayerOut, CoopWorldsLeftMs; coop-onepath S7c).
// (twins: StepTownWalkers')

// (the skin's gate: this copy's own player drawn as the game's player while apart or before its join, or her event carried through a merge)
static bool TownSkinOn() {
    return !g_indoor.on && Enabled() &&
           (CoopTownSwapDeferred() || ((CoopWorldsPairApart() || PreJoinP2()) && NetplayJoins() && (!NetplayLinkUp() || Mutated("replay_skin")) && !NetplayStayerMerge())) &&
           Chara != nullptr && Chara->frame != nullptr && pEditGround != nullptr && SaveData != nullptr && SaveData->GetDngStatus() != nullptr;
}

// coop-toanlog (Jep's 12-03 playtest: 57,000 lines on player 2's copy): the skin's line is due again once this copy's player is no longer drawn
// in Toan's place: together in the link. It was due whenever the copy was not apart, but a copy waiting to join (PreJoinP2) and an event carried
// through a merge (CoopTownSwapDeferred) draw the skin too and are not apart: said every tick. DC_COOP_MUTATE=skin_said_apart (twin): as before.
static void TownSkinSaidStep() {
    if (!CoopWorldsPairApart() && (Mutated("skin_said_apart") || (!PreJoinP2() && !CoopTownSwapDeferred()))) {
        g_town_skin_said = false;
    }
}

// (the town's own gate: nothing of the town to walk in)
static bool TownWalkOff() {
    return !Enabled() || Chara == nullptr || Chara->frame == nullptr || pEditGround == nullptr || SaveData == nullptr || SaveData->GetDngStatus() == nullptr;
}

// Once a town step, before the joiners' own: the stand-in weapons, the presence trace, the skin's flags, the pre-join place, the test hooks.
static void TownPrologueOnce() {
    PresenceTrace("town", TownOf(TownBesidePlayer()).visible); // coop-p2absent
    StandInWeaponStep(); // coop: p2weapon
    g_town_skin = false;

    TownSkinSaidStep();

    // coop-worlds: this copy apart draws its own player in Toan's place.
    // Only while the link is down: a catch-up join's replay and its first lockstep ticks (until the merge) are still
    // apart, but the host, apart as player 1, steps no skin there, and the skin's partner state (loaded, then put on
    // Toan's spot) would part the copies at the merge. DC_COOP_MUTATE=replay_skin (twin): the skin then too.
    // coop-localfix (Jep's 2026-10-26 retest: "on load in, P2 is still Toan until P1 finishes loading"; his rule: she is never
    // Toan): a copy waiting to join (its game started, no link yet) draws its player too. DC_COOP_MUTATE=prejoin_toan
    // (twin): Toan until the join, as before.
    const bool prejoin = PreJoinP2();

    // coop-localfix (Jep's 2026-10-26 retest: "P2 ... still refreshes their position once P1 finishes the town splash art"):
    // waiting to join, the copy has its player where the host will put it as it joins (beside his Toan at the town's arrival, as
    // PlaceBesideToan does), not on Toan's own spot, so the join does not move it. DC_COOP_MUTATE=prejoin_on_toan (twin).
    COOP_LOCAL_FN(own) static bool prejoin_placed = false;

    if (prejoin && !prejoin_placed && Chara != nullptr && Chara->frame != nullptr && !Mutated("prejoin_on_toan")) {
        sceVu0FVECTOR at;
        sceVu0FVECTOR rotation;

        prejoin_placed = true;
        Chara->GetPosition(at);
        Chara->GetRotation(rotation);
        // coop-localfix2: where his Toan arrives (the town's arrival, on the host's copy as on hers), for a join that goes by
        // her state (CoopTownBecomePartner puts Toan there).
        g_prejoin_toan.set = true;
        g_prejoin_toan.map = MapNo;
        g_prejoin_toan.yaw = rotation[1];
        for (int i = 0; i < 3; i++) {
            g_prejoin_toan.pos[i] = at[i];
        }
        at[0] -= kTownSpawn * cosf(rotation[1]);
        at[2] += kTownSpawn * sinf(rotation[1]);
        Chara->SetPosition(at);
        Chara->frame->SetPosition(at);
        std::printf("coop: before her join she stands beside Toan's arrival at (%.0f %.0f %.0f)\n", at[0], at[1], at[2]);
    }

    // (coop-stage4 4e part 2: her event carried through a merge: her skin stays the game's player on every copy till it ends)
    if (TownSkinOn()) {
        {
            coop::BodyScope beside(coop::PlayerSlot(TownBesidePlayer())); // (the record the prologue ran in before: the pair partner's)
            SetBodyIndoors(false); // coop-inbuild: the skin stands in town
        }
        TownSkinStep();
        return;
    }

    if (!TownWalkOff() && !PartnerApart()) {
        coop::BodyScope hook(coop::PlayerSlot(HookPlayer())); // (its warp places the hook player beside Toan: the pair partner before)
        TownWarpForTest(); // test hooks (the clock one runs without a joiner too)
        VillagersOutForTest(); // coop-drawwrite
    }
}

// Player's (2-6) own prologue, in its own record (the caller's scope): true when its walk is due this step. Its stand after an event, the
// skin's and the worlds layer's gates (per player: CoopWorldsPlayerOut, CoopWorldsLeftMs), its presence (StepPresence:
// a pad or link that drops out for a moment changes nothing, and one who comes back finds its body where it was left; only the twin re-places it).
static bool JoinerPrologue(coop::PlayerNum player) {
    StandAfterEvent();
    if (g_town_skin && player.n() == SkinPlayer()) {
        return false; // (its record is the skin's, stepped and drawn by TownSkinStep)
    }
    const bool was_visible = CurTown().visible; // coop-doorfade
    CurTown().visible = false;
    CurTown().stood = false; // coop-nopush

    // (the worlds layer's: this copy apart, a joiner not in its lockstep is not in its world; coop-onepath S7c: per player, every joiner alike;
    // it was the joiner beside the game's player alone, the others held by the presence latch)
    const bool worlds = CoopWorldsPlayerOut(player);

    if (g_town_skin) {
        // (R3 S2b: another player's skin: that joiner's body is not in this copy's world; the skin's own record is its skin's)
        return !worlds;
    }

    // coop-doorfade (Jep, 2026-10-27: "P2 fades from P1's screen immediately when P1 opens the door instead of staying while
    // it's fading out"): his Cross on a door splits the pair on its tick and his copy goes on apart, so the step below put her
    // away as his door began to open. Player 1's copy keeps her standing where she was, drawn, until his door's fade has
    // run (the room's load puts her away). DC_COOP_MUTATE=doorfade_hides (twin): put away at once, as before.
    if (worlds && was_visible && CoopWorldsPairApart() && !NetplayStayerMerge() && !NetplayJoins() && ::GameMode == ED_MODE_DOOR_OPEN && EdInteriorFlag == 0 &&
        CurTown().body != nullptr && CurTown().body->frame != nullptr && !Mutated("doorfade_hides")) {
        StandThroughDoorFade(player);
        return false;
    }

    // coop-dunentry (Jep's 2026-10-30 playtest, item 14: "P2 vanishes on P1's screen the moment she picks go into the dungeon"):
    // her own way out (her town door, or the event that walks her into a dungeon, which splits the pair as it starts) left
    // his copy apart on its tick, and the step below put her away at once, though her screen still shows her walk and its
    // fade. Player 1's copy keeps her standing where she was, drawn, for as long as that fade runs on hers (kHerLeaveTicks, the
    // door's ED_MODE_DOOR_OPEN length, inference for the dungeon's walk-in), as coop-doorfade does through his own door.
    // Draw-only, his copy apart. DC_COOP_MUTATE=herleave_hides (twin): put away at once, as before.
    int &drawn = g_leave_drawn[player.slot()];

    if (const long long left_ms = CoopWorldsLeftMs(player); left_ms >= 0 && !Mutated("herleave_hides")) {
        if (drawn >= 0 && drawn < kHerLeaveTicks && (was_visible || drawn > 0) && !NetplayStayerMerge() && EdInteriorFlag == 0 && CurTown().body != nullptr &&
            CurTown().body->frame != nullptr) {
            if (drawn++ == 0) {
                DoorLeaveBegins(player); // coop-dooranim
                std::printf("coop: her way out apart: player %d stands at (%.0f %.0f %.0f) through her fade\n", player.n(), CurTown().pos[0], CurTown().pos[1],
                            CurTown().pos[2]);
            }
            StandThroughDoorFade(player);
            // coop-pilotfix: DC_COOP_TEST_DUSK_AT_LEAVE=N: N town ticks into her way out on this copy, still drawing her through
            // her fade, the clock to just before dusk, once: his dusk starts with her shown here and holds that through the event
            // (the town walk, and with it this step, does not run in an event), hers has her hidden: pt1108b's play. Counted from
            // hearing her come back (DC_COOP_TEST_DUSK_APART) the fade is over by then whenever the copies run at play speed
            // (kHerLeaveTicks), both had her hidden, and scene_arriver_own's twin had nothing to fail on.
            return false;
        }
        if (drawn > 0) {
            std::fprintf(stderr, "coop: her way out apart: player %d drawn %d frames on player 1's copy after she left\n", player.n(), drawn);
            drawn = -1; // said; until her next way out
        }
    } else if (left_ms < 0) {
        drawn = 0;
    }

    if (TownWalkOff() || worlds) { // coop-worlds: apart, not in this copy's world (coop-localfix2: but its own merge's)
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said && CoopDebug()) {
            said = true;
            std::printf("coop-debug: town partner off: coop %d chara %d frame %d ground %d status %d\n", (int) Enabled(), Chara != nullptr,
                        Chara != nullptr && Chara->frame != nullptr, pEditGround != nullptr, SaveData != nullptr);
        }
        return false;
    }

    // No body without its player (solo, or an online host still waiting for its guest); a pad or link that drops out for a moment
    // changes nothing (StepPresence's latch).
    bool rejoined = false;

    if (!StepPresence(player, &rejoined)) {
        return false;
    }
    if (rejoined && CurTown().loaded >= 0 && CurTown().body != nullptr) {
        PlaceBesideToan("rejoin (twin)");
    }
    return true;
}

// Test hooks (DC_COOP_INDOOR_DOOR=K[:toan], DC_COOP_INDOOR_AWAY=K[:toan]): once K of her steps out of the room's events
// have passed since she was placed in it, she (or Toan, on the first tick after that he walks: a talk turns him to the
// villager) is put at the room's first door, facing the way that takes it (DOOR), or 45 units from it into the room,
// beyond the reach of going out together (AWAY), as a walk there would leave them. Each once per room. Both linked copies
// read the same values on the same step. coop-fx51c (Jep, 2026-11-04: no fixed tick waits): K "loaded": on her first step
// once a state file (a row's fixture, taken in the room) is put back.
static void IndoorWarpForTest(const char *name, float away, bool &done) {
    TownScopeIf hook(HookPlayer()); // (R3 S11 town: the hook's player)
    const char *spec = TestEnv(name);
    int         at = 0;
    char        who[8] = "";
    const bool  on_load = spec != nullptr && std::strncmp(spec, "loaded", 6) == 0;

    if (g_indoor.ticks == 0) {
        done = false;
    }

    if (done || spec == nullptr || (on_load ? std::sscanf(spec + 6, ":%7s", who) < 0 || !NetplayStateFileLoaded() : std::sscanf(spec, "%d:%7s", &at, who) < 1 || g_indoor.ticks < at) ||
        (std::strcmp(who, "toan") == 0 && g_indoor.mode != 0)) {
        return;
    }

    done = true;

    sceVu0FVECTOR pos;
    float         rot = 0.0f;

    if (!EdInDoorPose(pos, &rot)) {
        std::printf("coop: test: indoor warp: the room %s has no door\n", EdInteriorName);
        return;
    }

    pos[0] -= away * sinf(rot);
    pos[2] -= away * cosf(rot);
    pos[3] = 1.0f;

    // coop-housefade test hook (DC_COOP_INDOOR_AWAY_AT=X:Z): AWAY puts her at (X, Z) on the door's floor instead (in his view
    // at his door, still beyond going out together).
    if (float x = 0.0f, z = 0.0f; away > 0.0f && std::strcmp(who, "toan") != 0 && std::sscanf(TestEnv("DC_COOP_INDOOR_AWAY_AT") != nullptr ? TestEnv("DC_COOP_INDOOR_AWAY_AT") : "", "%f:%f", &x, &z) == 2) {
        pos[0] = x;
        pos[2] = z;
    }

    if (std::strcmp(who, "toan") == 0) {
        Chara->SetPosition(pos);
        Chara->frame->SetPosition(pos);
        Chara->SetRotation(0.0f, rot, 0.0f);
        Chara->Step();
    } else {
        sceVu0CopyVector(CurTown().pos, pos);
        CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
        CurTown().body->frame->SetRotation(0.0f, rot, 0.0f);
        CurTown().body->SetRotation(0.0f, rot, 0.0f);
    }

    std::printf("coop: test: indoor warp (%s) at step %d: %s to (%.1f %.1f %.1f) facing %.2f\n", away > 0.0f ? "into the room" : "the door",
                g_indoor.ticks, who[0] != '\0' ? who : "player 2", pos[0], pos[1], pos[2], rot);
    std::fflush(stdout);

    // coop-doorflash: a frame series counted from the leaver's warp to the door (DC_COOP_TEST_SHOT_SERIES_MARK), so it takes in
    // his door's press, the split and the frames after it on her copy.
    if (away == 0.0f) {
        NetplayTestSeriesMark();
    }
}

static void IndoorDoorForTest() {
    COOP_LOCAL_FN(test) static bool door_done = false;

    IndoorWarpForTest("DC_COOP_INDOOR_DOOR", 0.0f, door_done);
    // (coop-cand56: DC_COOP_INDOOR_AWAY_DIST=D puts it D from the door, for w-indoor-walkout: her Cross opens the door up to about 8 short
    // of its point and Toan settles about 3 nearer after the warp, so 45 left him 37.6 from her Cross, inside kDoorTogether's 40 under
    // the row's door_together set-up: both went out, passing or failing by where her press landed on her walk)
    IndoorWarpForTest("DC_COOP_INDOOR_AWAY", (float) TestEnvInt("DC_COOP_INDOOR_AWAY_DIST", 45), g_away_done);
}

// coop-p2doors test hook (DC_COOP_INDOOR_DOOR_APART=K[:pN]): player N's copy (2 unless said) apart inside a building (its
// player went in alone) puts its player at the room's first door facing out once K of its walking steps have passed in the
// room, as a walk there would; once per room. coop-pt1111g (Jep's 11-11 playtest item 16: Toan back out of a house while she
// talks in town): ":p1" for Toan on his copy (DC_COOP_INDOOR_DOOR, the linked room's, puts nobody apart).
static void ApartDoorForTest(int mode) {
    COOP_LOCAL_FN(test) static char room[16] = "";
    COOP_LOCAL_FN(test) static int  steps = 0;
    COOP_LOCAL_FN(test) static bool done = false;

    const int  at = TestEnvInt("DC_COOP_INDOOR_DOOR_APART", 0);
    const char *spec = TestEnv("DC_COOP_INDOOR_DOOR_APART");
    const char *role_at = spec != nullptr ? std::strstr(spec, ":p") : nullptr;
    const int  role = TestSeatOf(role_at != nullptr ? std::atoi(role_at + 2) : 2); // (B seat runs: at this run's seats)

    if (at <= 0 || coop::OwnPlayer().n() != role || Chara == nullptr || Chara->frame == nullptr) {
        return;
    }

    if (std::strncmp(room, EdInteriorName, sizeof room) != 0) {
        std::snprintf(room, sizeof room, "%s", EdInteriorName);
        steps = 0;
        done = false;
    }

    if (done || mode != 0 || ++steps < at) { // ED_IN_MODE_WALK
        return;
    }

    done = true;

    sceVu0FVECTOR pos;
    float         rot = 0.0f;

    if (!EdInDoorPose(pos, &rot)) {
        std::printf("coop: test: apart door warp: the room %s has no door\n", EdInteriorName);
        return;
    }

    pos[3] = 1.0f;
    Chara->SetPosition(pos);
    Chara->frame->SetPosition(pos);
    Chara->SetRotation(0.0f, rot, 0.0f);
    Chara->Step();
    std::printf("coop: test: apart door warp in %s at step %d: player %d to (%.1f %.1f %.1f) facing %.2f\n", EdInteriorName, steps, role, pos[0], pos[1], pos[2], rot);
    std::fflush(stdout);
}

// coop-closet: where the game's own search (EdGetEvent) finds the room's event N from a pose near from: a scan of the floor
// around it, 2 units and eight facings apart. False when none is in reach.
static bool EventSpotNearKind(const float *from, int kind, int event, float *pos, float *yaw);

static bool EventSpotNear(const float *from, int event, float *pos, float *yaw) {
    return EventSpotNearKind(from, ED_EVENT_POINT_EVENT, event, pos, yaw);
}

// (coop-pt1111a: any kind of point; event -1 any side)
static bool EventSpotNearKind(const float *from, int kind, int event, float *pos, float *yaw) {
    for (int r = 0; r <= 120; r += 2) {
        for (int dx = -r; dx <= r; dx += 2) {
            for (int dz = -r; dz <= r; dz += 2) {
                if (std::max(std::abs(dx), std::abs(dz)) != r) {
                    continue;
                }

                for (int f = 0; f < 8; f++) {
                    sceVu0FVECTOR  at = {from[0] + dx, from[1], from[2] + dz, 1.0f};
                    sceVu0FVECTOR  rot = {0.0f, -PI + f * (PI / 4.0f), 0.0f, 0.0f};
                    ED_EVENT_PARAM param;

                    if (EdGetEvent(EdInInfo->event_points, 32, &param, at, rot, NowTime) == 0 || param.kind != kind || param.point == nullptr ||
                        (event >= 0 && param.point->side != event)) {
                        continue;
                    }

                    std::copy(at, at + 4, pos);
                    *yaw = rot[1];
                    return true;
                }
            }
        }
    }

    return false;
}

// coop-pt1111f: where the game's search (EdGetEvent) places a room point: on its part's object (its own position is local
// to it) or its map object, else its own. False when its part is not built.
static bool PointWorld(const ED_EVENT_POINT &point, float *pos) {
    float       rot[4] = {point.rotation[0], point.rotation[1], point.rotation[2], point.rotation[3]};
    CMapObject *object = point.map_object;

    std::copy(point.position, point.position + 4, pos);
    if (point.parts_no >= 0) {
        object = EdExchangeInfo.ground != nullptr ? (CMapObject *) EdExchangeInfo.ground->GetPartsObject(point.parts_no) : nullptr;
        if (object == nullptr) {
            return false;
        }
    }
    if (object != nullptr) {
        GetPosRot(object, pos, rot);
    }
    return true;
}

// coop-pt1111f test hook (DC_COOP_TEST_ROOM_BOX=P:K): on player P's copy (P 0: either copy) apart inside a building, at its
// Kth walk step there each time it comes in, every item box of the room is logged (its flag's value, opened 1, and this
// copy's first-visit mark for it), and its player is put where the game's own search (EdGetEvent) finds a box still shut,
// so its Cross opens it as the game's walk does (ebattle.cpp); 60 steps on, the boxes are logged again.
static long long g_edit_passes = 0; // every pass of the town's and its rooms' edit loop (CoopTownWorldAsideTrace counts it): a test's own clock, never wall time

static void ApartBoxForTest(int mode) {
    static const char *const spec = TestEnv("DC_COOP_TEST_ROOM_BOX");
    COOP_LOCAL_FN(test) static char              room[16] = "";
    COOP_LOCAL_FN(test) static int               player = 0, at = 0, steps = 0, entry = 0;
    COOP_LOCAL_FN(test) static bool              read = false;

    if (!read) {
        read = true;
        if (spec == nullptr || std::sscanf(spec, "%d:%d", &player, &at) != 2 || (player = TestSeatOf(player)) < 0 || at <= 0) {
            player = -1;
        }
    }
    if (player < 0 || (player > 0 && coop::OwnPlayer().n() != player) || Chara == nullptr || Chara->frame == nullptr || EdInInfo == nullptr) {
        return;
    }

    // A new entry: another room, or this one again after a gap in the room's frames (this runs on every one of them, any
    // mode, so a gap is the town between). Counted in edit-loop passes, never in time: a loaded PC's slow frames are not a gap.
    COOP_LOCAL_FN(test) static long long last = -1000;
    const long long  now = g_edit_passes;

    if (std::strncmp(room, EdInteriorName, sizeof room) != 0 || now - last > 10) {
        std::snprintf(room, sizeof room, "%s", EdInteriorName);
        steps = 0;
        entry++;
    }
    last = now;
    if (mode != 0 || (++steps != at && steps != at + 60)) { // ED_IN_MODE_WALK
        return;
    }

    for (ED_EVENT_POINT &point : EdInInfo->event_points) {
        if (point.enabled != 0 && point.event_type == ED_EVENT_POINT_ITEM_BOX && point.completion_flag > 0) {
            sceVu0FVECTOR where;
            const bool    placed = PointWorld(point, where);

            std::fprintf(stderr,
                         "coop: test: room box in %s, entry %d %s: flag %d (map %d) opened %d, first-visit mark %d, item %d, needs floor %d, at (%.1f %.1f %.1f)%s, "
                         "live %d\n",
                         EdInteriorName, entry, steps == at ? "as it comes in" : "60 steps on", point.completion_flag, MapNo, EdGetMapFlag(point.completion_flag),
                         SaveData->GetMapInitFlag(MapNo, point.completion_flag), point.side, point.minimum_progress, where[0], where[1], where[2],
                         placed ? "" : " (no part)", CheckEventPoint(&point, NowTime));
        }
    }
    std::fflush(stderr);
    if (steps != at) {
        return;
    }

    sceVu0FVECTOR toan;

    Chara->GetPosition(toan);
    // Around each box in turn (the room's first first), on the player's floor (the search takes a box from 1 below the
    // player's feet to 20 above them).
    for (const ED_EVENT_POINT &box : EdInInfo->event_points) {
        sceVu0FVECTOR where;

        if (box.enabled == 0 || box.event_type != ED_EVENT_POINT_ITEM_BOX || box.completion_flag <= 0 || !PointWorld(box, where)) {
            continue;
        }

        const float y = where[1] < toan[1] - 1.0f || where[1] > toan[1] + 20.0f ? where[1] : toan[1];

        for (int r = 2; r <= 30; r += 2) {
            for (int dx = -r; dx <= r; dx += 2) {
                for (int dz = -r; dz <= r; dz += 2) {
                    if (std::max(std::abs(dx), std::abs(dz)) != r) {
                        continue;
                    }
                    for (int f = 0; f < 8; f++) {
                        sceVu0FVECTOR  pos = {where[0] + dx, y, where[2] + dz, 1.0f};
                        sceVu0FVECTOR  rot = {0.0f, -PI + f * (PI / 4.0f), 0.0f, 0.0f};
                        ED_EVENT_PARAM param;

                        if (EdGetEvent(EdInInfo->event_points, 32, &param, pos, rot, NowTime) == 0 || param.kind != ED_EVENT_POINT_ITEM_BOX) {
                            continue;
                        }
                        Chara->SetPosition(pos);
                        Chara->frame->SetPosition(pos);
                        Chara->SetRotation(0.0f, rot[1], 0.0f);
                        Chara->Step();
                        std::fprintf(stderr, "coop: test: room box warp in %s, entry %d: player %d to (%.1f %.1f %.1f) facing %.2f, by the shut box\n",
                                     EdInteriorName, entry, coop::OwnPlayer().n(), pos[0], pos[1], pos[2], rot[1]);
                        std::fflush(stderr);
                        return;
                    }
                }
            }
        }
    }
    std::fprintf(stderr, "coop: test: room box warp in %s, entry %d: no shut box in reach (player at %.1f %.1f %.1f)\n", EdInteriorName, entry, toan[0], toan[1],
                 toan[2]);
    std::fflush(stderr);
}

// coop-mayorhouse test hook (DC_COOP_TEST_ROOM_TALK=N:M): Toan put before the room's first villager (the mayor, i01h06),
// facing him, so his next Cross talks to him: on player 1's copy apart, at his Nth walk step in the room; once that talk is
// over, turned away (his later Crosses talk to nobody); and together, on both copies (the same link tick), on the first walk
// step M link ticks after the merge, for a talk she is in the room for.
static void RoomTalkForTest(int mode) {
    static const char *const spec = TestEnv("DC_COOP_TEST_ROOM_TALK");
    COOP_LOCAL_FN(test) static int               at = -1, after = -1, steps = 0, phase = 0; // phase: 0 waits, 1 placed, 2 talking, 3 turned away, 4 placed together

    if (spec == nullptr || Chara == nullptr || Chara->frame == nullptr || EdInteriorFlag == 0) {
        return;
    }
    if (at < 0 && std::sscanf(spec, "%d:%d", &at, &after) < 1) {
        at = 1 << 30;
    }

    CNPCharacter &villager = EdVillager[0];

    if (villager.initialized == 0 || villager.draw_enabled == 0) {
        return;
    }

    auto place = [&](bool toward, const char *why) {
        sceVu0FVECTOR him;
        sceVu0FVECTOR toan;

        villager.GetPosition(him);
        Chara->GetPosition(toan);
        float dx = toan[0] - him[0], dz = toan[2] - him[2];
        const float len = std::sqrt(dx * dx + dz * dz);

        if (toward) {
            dx = len > 0.01f ? dx / len : 0.0f;
            dz = len > 0.01f ? dz / len : 1.0f;
            toan[0] = him[0] + dx * 9.0f;
            toan[2] = him[2] + dz * 9.0f;
        }
        const float yaw = std::atan2(him[0] - toan[0], him[2] - toan[2]) + (toward ? 0.0f : 3.14159265f);

        Chara->SetPosition(toan);
        Chara->frame->SetPosition(toan);
        Chara->SetRotation(0.0f, yaw, 0.0f);
        Chara->Step();
        std::fprintf(stderr, "coop: test: room talk: Toan %s the villager at (%.1f %.1f %.1f): at (%.1f %.1f %.1f) facing %.2f (%s, link tick %lld)\n",
                     toward ? "before" : "turned away from", him[0], him[1], him[2], toan[0], toan[1], toan[2], yaw, why, (long long) NetplayLinkTick());
        std::fflush(stderr);
    };

    if (CoopWorldsPairApart()) {
        // (coop-stage4 4e part 2: DC_COOP_TEST_TOWN_TALK_ROLE=2, her copy: the game's player her skin)
        // (onepath S6: by TestEnvPlayer, its 2 the joiner at its seat (--seat 3): by TestEnvInt the talker at seat 3 was never the role)
        static const int role = TestEnvPlayer("DC_COOP_TEST_TOWN_TALK_ROLE", 1);

        if (coop::OwnPlayer().n() != role) {
            return;
        }
        if (phase == 0 && mode == 0 && ++steps >= at) { // ED_IN_MODE_WALK
            place(true, "apart");
            phase = 1;
        } else if (phase == 1 && mode == 3) { // ED_IN_MODE_TALK
            phase = 2;
        } else if (phase == 2 && mode == 0) {
            place(false, "his talk over");
            phase = 3;
        }
        return;
    }

    // (both copies alike: her copy never saw the apart phases)
    if (phase < 4 && after > 0 && mode == 0 && CoopWorldsTicksSinceMerge() >= after) {
        place(true, "together");
        phase = 4;
    }
}

// coop-talks2: his talk (the room's talk mode, 3) beside hers, each start and end said (the tests read them). Test hook
// DC_COOP_TEST_HIS_TALK=N: N link ticks into her talk, together, Toan is put 9 before the room's first villager (the mayor),
// facing him, on both copies alike, so his next Cross talks to him beside her talk (and DC_COOP_TEST_ROOMEVENT_TOAN_WALK's
// walk stops from then).
static void HisTalkBesideHers(int mode) {
    COOP_LOCAL_FN(log) static bool his_was = false;
    const bool  his = mode == 3 && g_talks[TalkSlotOf()].on;

    if (his != his_was) {
        his_was = his;
        std::fprintf(stderr, "coop-town: his talk %s beside hers (link tick %lld)\n", his ? "runs" : "over", (long long) NetplayLinkTick());
        std::fflush(stderr);
    }

    static const int at = TestEnvInt("DC_COOP_TEST_HIS_TALK", -1);

    if (at < 0 || g_room_event.his_talk_placed || !g_talks[TalkSlotOf()].on || mode != 0 || NetplayLinkTick() - g_room_event.talk_tick < at || Chara == nullptr ||
        Chara->frame == nullptr || CoopWorldsPairApart()) {
        return;
    }

    for (int i = 0; i < 10; i++) {
        CNPCharacter &villager = EdVillager[i];

        if (villager.initialized == 0 || villager.draw_enabled == 0 || villager.villager_id < 0) {
            continue;
        }

        sceVu0FVECTOR him;
        sceVu0FVECTOR rot;
        sceVu0FVECTOR toan;

        villager.GetPosition(him);
        villager.GetRotation(rot);
        // before him on the side he faces, a little round from her (she talks to him from in front of him too)
        toan[0] = him[0] + 9.0f * std::sin(rot[1] + 0.9f);
        toan[1] = him[1];
        toan[2] = him[2] + 9.0f * std::cos(rot[1] + 0.9f);
        toan[3] = 1.0f;

        const float yaw = std::atan2(him[0] - toan[0], him[2] - toan[2]);

        Chara->SetPosition(toan);
        Chara->frame->SetPosition(toan);
        Chara->SetRotation(0.0f, yaw, 0.0f);
        Chara->Step();
        g_room_event.his_talk_placed = true;
        std::fprintf(stderr, "coop: test: his talk beside hers: Toan before villager %d at (%.1f %.1f %.1f) facing %.2f, her talk %lld ticks on\n", i, toan[0],
                     toan[1], toan[2], yaw, (long long) (NetplayLinkTick() - g_room_event.talk_tick));
        std::fflush(stderr);
        return;
    }
}

// coop-p2collide test hook (DC_COOP_INDOOR_EVENT=K:N): linked and together inside a building, her character is put where
// the game's own search finds the room's event N (EventSpotNear, from where she stands), once K of her steps out of the
// room's events have passed since she was placed in it, as her walk there would; once per room. Both linked copies step it
// alike.
static void IndoorEventForTest() {
    COOP_LOCAL_FN(test) static bool              done = false;
    int                      at = 0, event = -1;

    if (g_indoor.ticks == 0) {
        done = false;
    }

    return;
}

// coop-pt1108b test hook (DC_COOP_TEST_HIS_CLOSET=K): K link ticks into her talk, Toan is put where the game's own search finds the room's event 12 (the mayor's closet), on both copies alike;
// his Cross then opens it. (A line anchors the test's press.)
static void IndoorHisClosetForTest() {
    COOP_TEST_SWITCH(int, after, TestEnvInt("DC_COOP_TEST_HIS_CLOSET", 0));
    COOP_LOCAL_FN(test) static bool done = false;
    CCharacter *const toan = EdExchangeInfo.player;

    if (after <= 0 || done) {
        return;
    }
    TalkerFor talker(HookPlayer()); // (R3 S7b item 4: the hook player's talk, not player 2's by default)

    if (!g_room_event.on || !g_talks[TalkSlotOf()].on || NetplayLinkTick() - g_room_event.talk_tick < after || toan == nullptr || toan->frame == nullptr) {
        return;
    }
    done = true;

    sceVu0FVECTOR from, pos;
    float         yaw = 0.0f;

    toan->GetPosition(from);
    if (!EventSpotNear(from, 12, pos, &yaw)) {
        std::fprintf(stderr, "coop: test: his closet spot: no event 12 in reach in %s\n", EdInteriorName);
        return;
    }
    toan->SetPosition(pos);
    toan->frame->SetPosition(pos);
    toan->SetRotation(0.0f, yaw, 0.0f);
    toan->frame->SetRotation(0.0f, yaw, 0.0f);
    std::fprintf(stderr, "coop: test: his closet spot: Toan to (%.1f %.1f %.1f) at link tick %lld\n", pos[0], pos[1], pos[2], (long long) NetplayLinkTick());
    std::fflush(stderr);
}

// coop-pt1111a test hook (DC_COOP_TEST_ROOM_BOX=P, x-room-chest): linked and together in a room, the fixture's state back, player P
// (1 Toan, 2 her) is put where the game's own search finds the room's nearest shut item box (its red chest), the other left where the
// fixture stood them, in the room; once. Both linked copies step it alike. (A line anchors the test's press.)
// coop-roompickup test hook (DC_COOP_TEST_ROOM_PICKUP=N): once in a room with the state file back, together, the hook's player is put where the game's
// search finds the room's event N (the mayor's closet, 12), facing it, on every copy alike.
static void RoomPickupForTest() {
    coop::BodyScope hook(TownSlotOf(HookPlayer()));
    COOP_TEST_SWITCH(int, event, TestEnvInt("DC_COOP_TEST_ROOM_PICKUP", 0));
    COOP_LOCAL_FN(test) static bool done = false;

    if (event <= 0 || done || !NetplayStateFileLoaded() || EdInInfo == nullptr || g_indoor.mode != 0 || CurTown().body == nullptr || CoopWorldsPairApart() || !BodyIndoors()) {
        return;
    }
    done = true;
    for (const ED_EVENT_POINT &one : EdInInfo->event_points) {
        sceVu0FVECTOR pos;
        float         yaw = 0.0f;

        if (one.event_type != ED_EVENT_POINT_EVENT || one.side != event) {
            continue;
        }
        const sceVu0FVECTOR at = {one.position[0], one.position[1], one.position[2], 1.0f};

        if (EventSpotNear(at, event, pos, &yaw)) {
            BodyToStand(pos, yaw);
            std::fprintf(stderr, "coop: test: room pickup %d: player %d to (%.1f %.1f %.1f) facing %.2f in %s at link tick %lld\n", event, HookPlayer(), pos[0], pos[1], pos[2], yaw,
                         EdInteriorName, (long long) NetplayLinkTick());
            std::fflush(stderr);
            return;
        }
    }
    std::fprintf(stderr, "coop: test: room pickup %d: no spot in reach in %s\n", event, EdInteriorName);
}

static void RoomBoxForTest() {
    coop::BodyScope hook(TownSlotOf(HookPlayer())); // (R3 S11 town: the hook's player, always: its caller's scope is the pair partner's)
    COOP_TEST_SWITCH(int, who, TestEnvInt("DC_COOP_TEST_ROOM_BOX", 0));
    COOP_LOCAL_FN(test) static bool done = false;
    CCharacter *const toan = EdExchangeInfo.player; // (the room's Toan, as IndoorHisClosetForTest)
    COOP_LOCAL_FN(test) static int  box_flag = -1; // (its opened flag: said once set, whoever opened it)

    if (done && box_flag > 0 && EdGetMapFlag(box_flag) != 0) {
        std::fprintf(stderr, "coop: test: room box flag %d set at link tick %lld\n", box_flag, (long long) NetplayLinkTick());
        std::fflush(stderr);
        box_flag = -1;
    }
    if (who <= 0 || done || !NetplayStateFileLoaded() || EdInInfo == nullptr || g_indoor.mode != 0 || CurTown().body == nullptr || toan == nullptr || toan->frame == nullptr || CoopWorldsPairApart() ||
        (who != 1 && !BodyIndoors())) { // (R3 S11 town: a walker's once its body is in the room: a seat comes in at its first step there)
        return;
    }
    done = true;

    sceVu0FVECTOR pos;
    float         yaw = 0.0f;

    // (the room's first shut box (Jep's mayor's-house chest is point 1, upstairs at y 35), searched round its own place)
    bool placed = false;

    for (int i = 0; i < 32 && !placed; i++) {
        const ED_EVENT_POINT &one = EdInInfo->event_points[i];

        if (one.event_type != ED_EVENT_POINT_ITEM_BOX || (one.completion_flag > 0 && EdGetMapFlag(one.completion_flag) != 0)) {
            continue;
        }
        sceVu0FVECTOR at = {one.position[0], one.position[1], one.position[2], 1.0f};

        // (a box waits for a dungeon floor reached (CheckEventPoint): the fixture's save is earlier than Jep's, so its progress is
        // raised to the box's, both copies alike, as TownBoxWarpForTest does)
        if (CDngStatusData *status = SaveData != nullptr ? SaveData->GetDngStatus() : nullptr;
            status != nullptr && one.minimum_progress > 0 && status->floor_reached[0] + 1 < one.minimum_progress) {
            status->floor_reached[0] = (s8) (one.minimum_progress - 1);
            std::fprintf(stderr, "coop: test: room box: floor reached raised to %d for point %d\n", one.minimum_progress - 1, i);
        }
        placed = EventSpotNearKind(at, ED_EVENT_POINT_ITEM_BOX, one.side, pos, &yaw);
    }
    if (!placed) {
        std::fprintf(stderr, "coop: test: room box: no shut item box in reach in %s\n", EdInteriorName);
        for (int i = 0; i < 32; i++) { // (what the room's points are)
            const ED_EVENT_POINT &q = EdInInfo->event_points[i];

            if (q.event_type != 0) {
                std::fprintf(stderr, "coop: test: room box: point %d kind %d side %d flag %d (%s) progress %d at (%.1f %.1f %.1f)\n", i, q.event_type, q.side, q.completion_flag,
                             q.completion_flag > 0 && EdGetMapFlag(q.completion_flag) != 0 ? "set" : "clear", q.minimum_progress, q.position[0], q.position[1], q.position[2]);
            }
        }
        return;
    }
    if (who == 1) {
        toan->SetPosition(pos);
        toan->frame->SetPosition(pos);
        toan->SetRotation(0.0f, yaw, 0.0f);
        toan->frame->SetRotation(0.0f, yaw, 0.0f);
        toan->Step();
    } else {
        BodyToStand(pos, yaw); // (R3 S11 town: its place, frame and model, the one apply: a seat's step reads its frame)
    }
    {
        sceVu0FVECTOR  face = {0.0f, yaw, 0.0f, 0.0f};
        ED_EVENT_PARAM param;

        if (EdGetEvent(EdInInfo->event_points, 32, &param, pos, face, NowTime) != 0 && param.point != nullptr) {
            box_flag = param.point->completion_flag;
        }
    }
    std::fprintf(stderr, "coop: test: room box (flag %d): %s to (%.1f %.1f %.1f) facing %.2f in %s at link tick %lld\n", box_flag, who == 1 ? "Toan" : (std::string("player ") + std::to_string(HookPlayer())).c_str(), pos[0], pos[1], pos[2], yaw,
                 EdInteriorName, (long long) NetplayLinkTick());
    std::fflush(stderr);
}

namespace {
bool RoomEventAnyones(const void *program, const char *room, int event);
}

// coop-statics test hook (DC_COOP_TEST_ROOM_ANSWERS=N): once in a room with the state file back, the cat's house's script and then the Divining
// House's are read to one place, as the game reads each room's, and each is asked whether its event N is anyone's.
static void RoomAnswersForTest() {
    static const int event = TestEnvInt("DC_COOP_TEST_ROOM_ANSWERS", -1);
    COOP_LOCAL_FN(test) static bool asked = false;

    if (event < 0 || asked || !NetplayStateFileLoaded()) {
        return;
    }
    asked = true;
    std::vector<u_long128> script(0x4000); // (the two are 105 KB and 91 KB)

    for (const char *const room : {"gedit/e01/in/i01h01", "gedit/e03/in/i03h06"}) {
        std::string path = std::string(room) + "/event.stb";
        int         size = 0;
        const bool  read = LoadFile2(path.data(), script.data(), &size, 0) != 0 && size > 0;

        std::fprintf(stderr, "coop: test: %s's event %d is %s\n", room, event, !read ? "not read" : RoomEventAnyones(script.data(), room, event) ? "anyone's" : "the story's");
    }
}

// coop-hertalk test hook (DC_COOP_INDOOR_TALK_SPOT=K): linked and together in a room, at her Kth step in it (as
// DC_COOP_INDOOR_EVENT), she is put 9 units before the room's first villager drawn (the mayor in i01h06), facing him, as
// her walk there would; once per room. Both linked copies step it alike.
static void IndoorTalkSpotForTest() {
    // (coop-pt1108c's DC_COOP_TEST_HISTALK_CURSOR: opt8, in his talk's own step, CoopTalkStep)
    // coop-pt1108d test hook (DC_COOP_TEST_TOAN_AT_EVENT=N): with the state file back and AWAY's warp done, Toan is put where the game's search
    // finds the room's event N (its prompt over his head), once. Both linked copies step it alike.
    if (static const int toan_event = TestEnvInt("DC_COOP_TEST_TOAN_AT_EVENT", -1); toan_event > 0 && NetplayStateFileLoaded() && (g_away_done || TestEnv("DC_COOP_INDOOR_AWAY") == nullptr) && g_indoor.mode == 0 && EdInInfo != nullptr && Chara != nullptr) {
        COOP_LOCAL_FN(test) static bool toan_done = false;

        if (!toan_done) {
            toan_done = true;

            sceVu0FVECTOR from, spot;
            float         yaw = 0.0f;

            Chara->GetPosition(from);
            if (EventSpotNear(from, toan_event, spot, &yaw)) {
                Chara->SetPosition(spot);
                Chara->frame->SetPosition(spot);
                Chara->SetRotation(0.0f, yaw, 0.0f);
                Chara->Step();
            }
            std::fprintf(stderr, "coop: test: Toan to the room's event %d at (%.1f %.1f %.1f)\n", toan_event, spot[0], spot[1], spot[2]);
            std::fflush(stderr);
        }
    }
    // coop-xiaogap test hook (DC_COOP_TEST_HER_AT_EVENT=N, x-room-cat): as Toan's above, player 2 put where the game's search from her pose finds
    // the room's event N (the cat in Toan's house, 11), once, both linked copies alike.
    if (static const int placed_event = TestEnvInt("DC_COOP_TEST_HER_AT_EVENT", -1); placed_event > 0 && NetplayStateFileLoaded() && (g_away_done || TestEnv("DC_COOP_INDOOR_AWAY") == nullptr) && g_indoor.mode == 0 &&
                                                                               EdInInfo != nullptr && CurTown().body != nullptr && !CoopWorldsPairApart()) {
        COOP_LOCAL_FN(test) static bool placed_done = false;

        if (!placed_done) {
            placed_done = true;

            sceVu0FVECTOR spot = {};
            float         yaw = 0.0f;
            bool          found = false;

            // (searched round the point itself: the cat's is upstairs, at y 37). The fixture's save is past the cat (Xiao joined: its
            // point's map flag 2 set, the point off), so the point's map flag is cleared first, every copy alike: the cat as before
            // the fish.
            for (int i = 0; i < 32 && !found; i++) {
                const ED_EVENT_POINT &one = EdInInfo->event_points[i];

                if (one.event_type == ED_EVENT_POINT_EVENT && one.side == placed_event) {
                    if (one.completion_flag > 0 && EdGetMapFlag(one.completion_flag) != 0) {
                        EdSetMapFlag(one.completion_flag, 0);
                        std::fprintf(stderr, "coop: test: the room's event %d's map flag %d cleared (before its use)\n", placed_event, one.completion_flag);
                    }
                    const sceVu0FVECTOR at = {one.position[0], one.position[1], one.position[2], 1.0f};

                    found = EventSpotNear(at, placed_event, spot, &yaw);
                }
            }

            if (found) {
                sceVu0CopyVector(CurTown().pos, spot);
                CurTown().pos[3] = 1.0f;
                CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
                CurTown().body->frame->SetPosition(CurTown().pos);
                CurTown().body->frame->SetRotation(0.0f, yaw, 0.0f);
                CurTown().body->SetRotation(0.0f, yaw, 0.0f);
            }
            std::fprintf(stderr, "coop: test: player 2 to the room's event %d: %s at (%.1f %.1f %.1f) facing %.2f\n", placed_event, found ? "put" : "no spot", spot[0], spot[1],
                         spot[2], yaw);
            for (int i = 0; i < 32 && !found; i++) { // (what the room's points are)
                const ED_EVENT_POINT &q = EdInInfo->event_points[i];

                if (q.event_type != 0) {
                    std::fprintf(stderr, "coop: test: room point %d kind %d side %d flag %d (%s) enabled %d drawn %d time %.2f-%.2f (now %.2f) at (%.1f %.1f %.1f)\n", i,
                                 q.event_type, q.side, q.completion_flag, q.completion_flag > 0 && EdGetMapFlag(q.completion_flag) != 0 ? "set" : "clear", (int) q.enabled,
                                 q.frame == nullptr ? -1 : (int) (q.frame->attr.draw_on & 1), q.start_time, q.end_time, NowTime, q.position[0], q.position[1], q.position[2]);
                }
            }
            std::fflush(stderr);
        }
    }

    // (coop-foldhooks: her talk spot, DC_COOP_INDOOR_TALK_SPOT, is TalkSpotForTest's, every walker's: PartnerStep and the seats' steps)
}

static bool PartnerOpenBox(const ED_EVENT_PARAM &param, int player); // (coop-pt1111a: a room's item box, HerRoomBoxAt)

// coop-roomevent (Jep's 2026-10-27 playtest of main 52fe4b4: with P1 in the mayor's house P2 saw no "!" at the closet; her
// Cross there warped Toan to it, the item's scene played on his screen, both screens faded, and then her pad drove Toan):
// her Cross was put on Toan's pad, so the closet ran as his event (Toan the script's main character, its camera, window
// and fade drawn on both copies) and the town's "the pad is hers" rule (CoopWorldsP2Drives) gave her pad his port for as
// long as it ran. Now the event is hers: the script's main character is her body (her walk stands, the event moves her),
// and her pad (a game pad of her own, updated each tick as the game's is) and her bag are the game's only around the
// event's own steps (its start and EdEventMode), so nothing of hers outlives them on Toan's port. Toan walks on through it
// with his own camera (his events, talks and doors wait: the room has one event at a time); her copy draws the event's
// camera, his copy his own camera with the event's pictures, item, windows and fade drawn out of sight (they step as they
// draw). Its messages are hers (CoopWorldsPartnerSpeaks), a key item's on both.
namespace {

// Whether any player may start the room's event as their own. The script's whole program list is read for it, so the last answer is kept, for
// that room (its map file's path) and event. coop-statics: it was kept by the script's address, and every room's script loads at the same one:
// after the cat in Toan's house (event 11, anyone's) players 2-6 could start the Divining House's event 11, a story scene, where one who had
// just joined could not. DC_COOP_MUTATE=room_answer_kept (twin): by the address, as before.
bool RoomEventAnyones(const void *program, const char *room, int event) {
    COOP_LOCAL_FN(cache) static std::string checked_room;
    COOP_LOCAL_FN(cache) static const void *checked_program = nullptr;
    COOP_LOCAL_FN(cache) static int         checked_event = -1;
    COOP_LOCAL_FN(cache) static bool        checked = false;

    if (program != checked_program || event != checked_event || (checked_room != room && !Mutated("room_answer_kept"))) {
        checked_room = room;
        checked_program = program;
        checked_event = event;
        checked = CoopWorldsPartnerRoomEvent(program, event);
    }
    return checked;
}

// The room's event whose pickup her Cross starts from where she stands (the game's own search from her pose), or -1.
int HerRoomPickupAt(const void *program) {
    if (!CurTown().visible || !BodyIndoors() || CoopWorldsPairApart() || CurTown().body == nullptr || EdInInfo == nullptr || program == nullptr ||
        !CoopWorldsPartnerMayStart(nullptr, -1)) {
        return -1;
    }

    sceVu0FVECTOR  rotation;
    ED_EVENT_PARAM param;

    CurTown().body->frame->GetRotation(rotation);

    if (EdGetEvent(EdInInfo->event_points, 32, &param, CurTown().pos, rotation, NowTime) == 0 || param.kind != ED_EVENT_POINT_EVENT || param.point == nullptr ||
        param.point->side <= 0) {
        return -1;
    }

    return RoomEventAnyones(program, EdInInfo->name, param.point->side) ? param.point->side : -1;
}

// coop-pt1111a (Jep's 11-11 playtest, items 7/7a: "P2 cannot open the red chest in the mayor's house while P1 is in the house; she
// can once he leaves"): a room's red chest is an item box (ED_EVENT_POINT_ITEM_BOX on the room's points), and only Toan's walk
// (EdMoveChara's item box branch) opens one. Apart her copy's player is the game's walker, so hers opened there; together her
// room Cross took event points and villagers alone (HerRoomPickupAt: "no pickup or villager in reach", Jep's log 4120-4276). The
// town's own (coop-townchest, PartnerTownBox) had the same cause and fix; the room's is that fix on the room's points: her Cross
// where the game's own search from her pose finds a shut box opens it as Toan's walk does (PartnerOpenBox). Not a P1-presence
// gate. DC_COOP_MUTATE=no_partner_room_box (twin): her Cross opens nothing in a room, as before.
bool HerRoomBoxAt() {
    if (!CurTown().visible || !BodyIndoors() || CoopWorldsPairApart() || CurTown().body == nullptr || EdInInfo == nullptr || !CoopWorldsPartnerMayStart(nullptr, -1) ||
        Mutated("no_partner_room_box")) {
        return false;
    }

    sceVu0FVECTOR  rotation;
    ED_EVENT_PARAM param;

    CurTown().body->frame->GetRotation(rotation);
    if (EdGetEvent(EdInInfo->event_points, 32, &param, CurTown().pos, rotation, NowTime) == 0 || param.kind != ED_EVENT_POINT_ITEM_BOX) {
        return false;
    }
    std::fprintf(stderr, "worlds: player %d's Cross at the room's item box (item %d, flag %d) at link tick %lld\n", Talker(), param.point != nullptr ? param.point->side : -1,
                 param.point != nullptr ? param.point->completion_flag : -1, (long long) NetplayLinkTick());
    return PartnerOpenBox(param, Talker());
}

// coop-pt1106-batch (Jep's 2026-11-06 playtest, item 3: "P2 can only use the fishing board sign while P1 is out of the area"):
// outdoors, linked and together, her Cross at one of the town's map event points (Norune's fishing board, event 11) that either
// player may start as their own (CoopWorldsPartnerRoomEvent: no story, nobody taken anywhere), found by the game's own search
// from her pose, as a room's pickup (HerRoomPickupAt).
// coop-six5 (N2): whether the talker in scope may start a talk or an event of its own now: player 2 by the worlds' rule (her doors, questions,
// pad), players 3-6 linked and together with their pad free (no menu or Georama of their own).
bool TalkerMayStart() {
    const int p = Talker();

    // (coop-onepath S6, one path for every joiner: the worlds' walker rule, its own question, picker, pad and door question (CoopWorlds-
    // WalkerMayStart, linked and together). It was the pair partner by player 2's rule (CoopWorldsPartnerMayStart is player 2's: a pair partner
    // 3 read player 2's question and pad) and every other player by a menu and Georama read alone (no question, picker or door hold).
    return CoopWorldsWalkerMayStart(p, nullptr, -1);
}

int HerTownEventAt(const void *program) {
    if (!CurTown().visible || EdInteriorFlag != 0 || CoopWorldsPairApart() || CurTown().body == nullptr || EditMapInfo == nullptr || program == nullptr ||
        !TalkerMayStart()) {
        return -1;
    }

    sceVu0FVECTOR  rotation;
    ED_EVENT_PARAM param;

    CurTown().body->frame->GetRotation(rotation);

    const int found = EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &param, CurTown().pos, rotation, NowTime);

    if (CoopDebug()) { // (DC_COOP_DEBUG: what her Cross outdoors found)
        std::fprintf(stderr, "worlds: player %d's Cross in town at (%.1f %.1f %.1f) facing %.2f: %s kind %d event %d\n", Talker(), CurTown().pos[0], CurTown().pos[1], CurTown().pos[2],
                     rotation[1], found != 0 ? "a point" : "no point", found != 0 ? param.kind : -1,
                     found != 0 && param.point != nullptr ? param.point->side : -1);
    }
    if (found == 0 || param.kind != ED_EVENT_POINT_EVENT || param.point == nullptr || param.point->side <= 0) {
        return -1;
    }

    return CoopWorldsPartnerRoomEvent(program, param.point->side) ? param.point->side : -1;
}

// Her agreed pad into her game pad, as the game's own is updated.
void FeedRoomEventPad() {
    InputPadState now{};

    // rolesslice (the transitions audit's P11): its player gone from the game (a quit, a drop, a crash: the members' word, on every copy on one
    // tick), the live event it left (the town's one script engine: a board's question, a talk's event) backs out as its player would, by
    // its Circle (4 ticks of every 30, the link's tick: alike on every copy), so retail's own script ends it and its end frees the engine.
    // Kept (TownForget keeps a live talker's record for the engine to end), it waited on a pad nobody holds: nobody else read the board or
    // ran an event there till a zone load. DC_COOP_MUTATE=gone_live_kept (twin): nobody's pad, as before.
    // coop-parkedjoin: so too one whose copy is out of the lockstep to catch up (not gone; its own copy goes on with it): it kept the room in the
    // event, and its player's own way back waits for that to end (CoopTownOwnRoomEventOpen).
    bool away = false, group = false; // (group: the lockstep has players; two who meet have none in it till its first tick)

    for (const coop::PlayerNum p : coop::Players()) {
        // Issue #333 (Jep, 12-31): on that player's own copy, apart and as it waits to land, the event is read by their own controller: the pad stood as
        // the link left it, then the Circle below, held (the link's tick stands), so they were kept in the event and never came back.
        // DC_COOP_MUTATE=apart_event_padless (twin): as before.
        if (p.slot() + 1 == g_room_event.player && !Mutated("apart_event_padless") && NetplayAloneEventPad(p, now)) {
            PadUpdateFrom(g_room_event.pad, now);
            return;
        }
        group = group || NetplayInCopySet(p);
        away = away || (p.slot() + 1 == g_room_event.player && !NetplayInCopySet(p));
    }
    if (g_room_event.player > 0 && g_room_event.player <= coop::kMaxPlayers && !Mutated("gone_live_kept") &&
        ((group && away) || (NetplayGone() & (1u << (g_room_event.player - 1))) != 0)) {
        now.buttons = NetplayLinkTick() % 30 < 4 ? kInputCircle : 0;
        // coop-parkedjoin: a room event's got-item message (the mayor's closet) closes by its Cross alone, and while it is open nobody comes into the
        // room (CoopTownOwnRoomEventOpen): in a room its Cross too (its event, never a talk: no buying). DC_COOP_MUTATE=gone_room_circle (twin): Circle alone, as before.
        // Issue #333 (Jep, 12-31): so too the game's got-item event anywhere (a villager's gift outdoors, kEventItemGet: a message, never a choice): the player left
        // stood in it for good (town mode 14) and the other's way back waited on it. DC_COOP_MUTATE=gone_gift_circle (twin): Circle alone outdoors, as before.
        const bool got_item = g_room_event.event == dc::game::kEventItemGet && !Mutated("gone_gift_circle");

        if (const long long at = NetplayLinkTick() % 30;
            (got_item || (EdInteriorFlag != 0 && !g_talks[TalkSlotOf()].on && !Mutated("gone_room_circle"))) && at >= 15 && at < 19) {
            now.buttons = kInputCross;
        }
        PadUpdateFrom(g_room_event.pad, now);
        if (COOP_LOCAL_FN(log) static long long said_for = -1; said_for != g_room_event.tick) {
            said_for = g_room_event.tick;
            std::fprintf(stderr, "coop-town: player %d is gone: its live event %d backs out by its Circle (link tick %lld)\n", g_room_event.player,
                         g_room_event.event, (long long) NetplayLinkTick());
        }
        return;
    }
    if (g_room_event.player > 0 && TalkerPad(g_room_event.player, now)) {
        PadUpdateFrom(g_room_event.pad, now);
        return;
    }
    // coop-famB: an event with no player reads no pad (its Crosses never reach it): said once an event (the twin's stop line)
    COOP_LOCAL_FN(log) static long long said_for = -1;
    if (g_room_event.player <= 0 && said_for != g_room_event.tick) {
        said_for = g_room_event.tick;
        std::fprintf(stderr, "coop: her event or talk carries no player: no pad reaches it (link tick %lld)\n", (long long) NetplayLinkTick());
    }
}

// coop-pt1106-batch (Jep's 2026-11-06 playtest, item 2: "when P2 picks a talk option with the mayor, P1 hears the sound for
// switching between options"): the menu sounds of her event's and her talk's step (the choice cursor, its confirm and
// refuse) are hers, heard on her copy alone, as her menus' are (coop-menuse); the world's sounds in it stay everyone's.
std::optional<coop::SoundOwner> g_room_event_sound;

void RoomEventStepIn() {
    std::swap(GamePad, g_room_event.pad);
    g_room_event.bag_in = MenuSwapBag(g_room_event.player); // (R3 S11: the event's player's, by number)
    g_room_event.pad_in = true;
    g_room_event_sound.emplace(g_room_event.player, true); // coop-small2: the event's player's
}

void RoomEventStepOut() {
    if (!g_room_event.pad_in) {
        return;
    }
    if (g_room_event.bag_in) {
        MenuSwapBagBack();
        g_room_event.bag_in = false;
    }
    std::swap(GamePad, g_room_event.pad);
    g_room_event.pad_in = false;
    g_room_event_sound.reset();
}

// The event's main character back to the room's player, and her walk on from where the event left her.
void RoomEventOver(const char *how) {
    EdEventInfo.main_character = g_room_event.main;
    EdEventInfo.main_texture_animation = g_room_event.anime;
    EdEventInfo.main_texture_animation_count = g_room_event.anime_count;
    g_room_event.on = false;
    g_talks[TalkSlotOf()].on = false; // coop-hertalk
    if (g_live_talker == Talker()) {
        g_live_talker = 0; // (coop-six5 N2)
    }
    g_room_event.villager = -1;
    g_room_event.ended = NetplayLinkTick(); // coop-joinfix
    g_room_event.held_up = false;           // coop-closetitem

    if (CurTown().body != nullptr) {
        CurTown().body->GetPosition(CurTown().pos);
        CurTown().pos[3] = 1.0f;
        CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
        CurTown().motion = -1; // her walk sets its motion afresh
    }

    std::fprintf(stderr, "worlds: player %d's room event %d %s at link tick %lld (%lld ticks), she stands at (%.1f %.1f %.1f)\n", Talker(), g_room_event.event, how,
                 (long long) NetplayLinkTick(), (long long) (NetplayLinkTick() - g_room_event.tick), CurTown().pos[0], CurTown().pos[1], CurTown().pos[2]);
    std::fflush(stderr);
}
} // namespace

// Test hook (DC_COOP_TEST_ROOMEVENT_SHOTS=DIR, w-indoor -Case roomevent): through her room event, every 20 ticks from its
// start, and 10, 60 and 120 ticks after its end, this copy's frame to DIR/p<player>-e<ticks>.png (-a<ticks> after), with a
// line: where Toan and she stand, the fade, the room's mode, and the camera this copy drew the room from.
static void RoomEventTestShots() {

    CCharacter *const toan_body = EdExchangeInfo.player; // (the room's player: Chara is the town's)

    return;
}

// coop-closetitem test hook (DC_COOP_TEST_ITEM_TRACE=1): every tenth link tick (unlinked, room step) while a room event holds its item model
// (EdEventInfo.item_frame[0], the got-item model _LOAD_ITEM made), where the model is drawn (its world matrix's place), the
// frame it hangs from (_SYNC_CHARA_ITEM's reference), and the event's main character: where it stands, which way it faces,
// and whose body it is. The item in front of the getter's body is what retail shows (Toan's hand held up in front of him).
static void RoomItemTestLine() {
    static const bool on = TestEnv("DC_COOP_TEST_ITEM_TRACE") != nullptr;
    CFrame *const     item = EdEventInfo.item_frame[0];
    CCharacter *const main = EdEventInfo.main_character;
    COOP_LOCAL_FN(test) static bool       had = false;
    COOP_LOCAL_FN(test) static int        steps = 0;

    if (!on) {
        return;
    }
    if (item == nullptr && had) {
        had = false;
        std::fprintf(stderr, "coop-closetitem: test: item model p%d gone at link tick %lld\n", coop::LinkPlayer().n(), (long long) NetplayLinkTick());
        std::fflush(stderr);
    }
    // (linked, on link ticks that are tens: the same lines on both copies)
    const bool tens = coop::LinkPlayer().has() ? NetplayLinkTick() % 10 == 0 : steps++ % 10 == 0;

    if (item == nullptr || main == nullptr || main->frame == nullptr || !tens) {
        return;
    }
    had = true;

    sceVu0FMATRIX world;
    sceVu0FVECTOR body;
    sceVu0FVECTOR rotation;

    item->GetLWMatrix(world);
    main->GetPosition(body);
    main->GetRotation(rotation);

    const CFrame *hung = item->reference != 0 ? item->parent : nullptr;
    // (the body's facing: the model's forward is +z turned by its y rotation, as _ITEM_GET_CAMERA places its camera)
    const float dx = world[3][0] - body[0], dz = world[3][2] - body[2];
    const float ahead = dx * std::sin(rotation[1]) + dz * std::cos(rotation[1]);
    const float aside = dx * std::cos(rotation[1]) - dz * std::sin(rotation[1]);
    // (its head: the higher of its face frames, "kao" and "face": Xiao's face is "kao", Toan's "face")
    float head = 0.0f;

    for (const char *name : {"kao", "face"}) {
        char          copy[8];
        sceVu0FMATRIX at;

        std::snprintf(copy, sizeof copy, "%s", name);
        if (CFrame *f = main->frame->SearchFrame(copy); f != nullptr) {
            f->GetLWMatrix(at);
            head = std::max(head, at[3][1] - body[1]);
        }
    }

    std::fprintf(stderr,
                 "coop-closetitem: test: item model p%d link tick %lld at (%.1f %.1f %.1f) hung on %s%s, main character %s at (%.1f %.1f %.1f) facing %.2f: "
                 "%.1f flat from it, %.1f ahead, %.1f up, %.1f aside, head %.1f\n",
                 coop::LinkPlayer().n(), (long long) NetplayLinkTick(), world[3][0], world[3][1], world[3][2], hung == nullptr ? "nothing" : "frame ",
                 hung == nullptr ? "" : hung == main->frame ? "(the body's root)" : hung->name, main == CurTown().body ? "her body" : main == Chara ? "the game's player" : "another",
                 body[0], body[1], body[2], rotation[1], std::hypot(dx, dz), ahead, world[3][1] - body[1], aside, head);

    // coop-closetglow: while a system message is up, where Toan (the game's player, the room's walker) stands and whose it is.
    if (SystemMesNo > 0 && Chara != nullptr && Chara != main) {
        sceVu0FVECTOR toan;

        Chara->GetPosition(toan);
        std::fprintf(stderr, "coop-closetglow: test: walk p%d link tick %lld toan (%.1f %.1f %.1f) message %d for p%d\n", coop::LinkPlayer().n(), (long long) NetplayLinkTick(),
                     toan[0], toan[1], toan[2], (int) SystemMesNo, coop::SystemMesFor());
    }

    // coop-closetglow: each event character the script hung on a frame and draws (the got-item glow, iget.chr), where it is drawn
    // against the item model: on Toan's hand both are one place (the script hangs both on his "item" frame).
    for (int i = 0; EdEventInfo.npcs != nullptr && i < EdEventInfo.npc_count && i < 16; i++) {
        CFrame *const frame = EdEventInfo.npcs[i].frame;

        if (frame == nullptr || frame->reference == 0 || frame->parent == nullptr || EdEventInfo.npc_draw[i] == 0) {
            continue;
        }
        sceVu0FMATRIX at;

        frame->GetLWMatrix(at);
        std::fprintf(stderr, "coop-closetglow: test: glow p%d link tick %lld chara %d at (%.1f %.1f %.1f) hung on frame %s, main character %s: %.1f from the item model, %.1f up from it\n",
                     coop::LinkPlayer().n(), (long long) NetplayLinkTick(), i, at[3][0], at[3][1], at[3][2], frame->parent->name,
                     main == CurTown().body ? "her body" : main == Chara ? "the game's player" : "another",
                     std::sqrt((at[3][0] - world[3][0]) * (at[3][0] - world[3][0]) + (at[3][1] - world[3][1]) * (at[3][1] - world[3][1]) +
                               (at[3][2] - world[3][2]) * (at[3][2] - world[3][2])),
                     at[3][1] - world[3][1]);
    }
    std::fflush(stderr);
}

// coop-talks2: her talk's own state (editloop3's talk statics and EdEventInfo's talk fields) and message window, swapped with
// the room's around her talk's start, steps and draw.
namespace dc::game {
int  EdTalkStateBytes();             // editloop3.cpp (coop-talks2)
void EdTalkStateSwap(void *saved);   // editloop3.cpp
void EdTalkWindowReset();            // editloop3.cpp
void EdInMenuToWalk();               // edit_in.cpp (coop-stage4 4c)
void EdInToTalk();                   // edit_in.cpp (coop-pt1109f)
CNPCharacter *EdNowTalkChara();      // editloop3.cpp
int  EdNowTalkCharaInfoID();         // editloop3.cpp (coop-wave2)
void EdTalkWorldOnly(bool on);       // editloop3.cpp (coop-wave2: EdTalkMode's world half alone)
bool EdTalkInRetailWindow();         // editloop3.cpp (coop-wave2)
void EdTalkEnd(CCameraFollow *camera); // editloop3.cpp (coop-wave2: EdTalkMode's ending, on every copy at the end command)
void EdTalkEndDefer(bool on);         // editloop3.cpp (coop-talkcam: EdTalkMode's endings leave the camera to EdTalkEnd)
int  EdGetShopNo();                  // edit.cpp (coop-p1parts)
} // namespace dc::game

namespace {
// opt8: slot k's window afresh (the live window as it is: its message file and texture), its talk state empty.
void TalkFresh(int k) {
    std::memcpy(g_talks[k].window, static_cast<void *>(&EditMes1), sizeof(ClsMes));
    std::memset(g_talks[k].state, 0, sizeof g_talks[k].state);
    std::memcpy(g_talk_look[k].rand, dc::game::RandTbl, sizeof g_talk_look[k].rand); // (v03pt2 item 5: the live wobble, as the window)
    std::memcpy(g_talk_look[k].rand2, dc::game::RandTbl2, sizeof g_talk_look[k].rand2);
}

// opt8: slot k's talk state and window exchanged with retail's live ones (twice puts everything back).
void TalkSwap(int k) {
    static_assert(sizeof g_talks[0].window == sizeof(ClsMes), "a slot's window holds a ClsMes");
    if (EdTalkStateBytes() > (int) sizeof g_talks[k].state) {
        return;
    }
    EdTalkStateSwap(g_talks[k].state);

    unsigned char *live = reinterpret_cast<unsigned char *>(static_cast<void *>(&EditMes1));

    for (std::size_t i = 0; i < sizeof(ClsMes); i++) {
        std::swap(live[i], g_talks[k].window[i]);
    }
    // v03pt2 item 5: the window's bubble wobble with it (g_talk_look). DC_COOP_MUTATE=talk_look_shared (twin): one pair for all.
    if (!Mutated("talk_look_shared")) {
        std::swap(dc::game::RandTbl, g_talk_look[k].rand);
        std::swap(dc::game::RandTbl2, g_talk_look[k].rand2);
    }
    // coop-pt1111e (design for three): the slot's dialog framework session and its window too (a quest's choices: the mayor's
    // supplies), each talker's own; one global session made two framework talks at once one conversation. The window's text is this
    // copy's own buffer, so EditMes1 is pointed at the one swapped in. DC_COOP_MUTATE=dialog_session_shared (twin): one for all.
    if (!Mutated("dialog_session_shared")) {
        dc::dialog::SwapSession(k);
        dc::dialog::DialogNpcSwapWindow(k);
        dc::dialog::DialogNpcRepoint();
    }
}

void HerTalkStateFresh() {
    TalkFresh(TalkSlotOf()); // (coop-six5 N2: the talker's slot)
}

// coop-npctext (issue 309: "P1 gets only empty text boxes talking to NPCs; P2 cannot interact"): a talk taken into its slot while the
// dialog framework's page is up in the live window (a talk carried through a merge: TalkTake, CarriedTalkBecomesHers) left the live
// window reading that page's text, which went to the slot with its session. Every talk opened after it took that as its villagers'
// messages (DialogNpcOpen keeps EditMes1's file to hand back), so each showed empty lines, for every player, till the zone loaded again.
// The live window reads the villagers' messages again after the take. DC_COOP_MUTATE=take_keeps_page (twin): left on the page, as before.
void LiveWindowBackToVillagers(short *villagers) {
    if (villagers != nullptr && EditMes1.buff != villagers && !Mutated("take_keeps_page")) {
        EditMes1.SetBuff(villagers);
        std::fprintf(stderr, "coop-talk: the live talk window reads the villagers' messages again after its talk went to a slot (link tick %lld)\n",
                     (long long) NetplayLinkTick());
    }
}

// coop-wave2 (Jep's 5.4, 11-17: own-talk message speed): a talk's window reveals its text at its talker's own Message Speed (retail's
// EdInitMesParam rates: 0.6 fast, 0.3 normal), every copy alike (the window steps on every copy, from the talker's row of the own options,
// CoopMessagesFastFor). The room's or town's window it was made from runs at the shared speed (player 1's). A window showing its text
// whole for now (rate 0, a Cross or a choice prompt) keeps that till retail sets it back from the rate set here.
void TalkWindowRate(ClsMes &window, int player) {
    const float rate = CoopMessagesFastFor(coop::PlayerFromWire(player)) ? 0.6f : 0.3f;

    if (window.text_rate == window.text_rate_set) {
        window.text_rate = rate;
    }
    window.text_rate_set = rate;
    std::fprintf(stderr, "coop-talk: player %d's talk window at message speed %s (rate %.1f) on player %d's copy, link tick %lld\n", player,
                 rate > 0.5f ? "fast" : "normal", rate, coop::LinkPlayer().n(), (long long) NetplayLinkTick());
}

void HerTalkSwap() {
    TalkSwap(TalkSlotOf());
}
} // namespace

// coop-hertalk (Jep's 2026-10-28 playtest list: "Xiao can't talk to the mayor while Toan is in the house"): the talks were
// Toan's alone (EdMoveChara's search from his pose, the room's talk mode his). Her Cross, with no pickup in reach, looks for a
// villager as his walk does (EdSearchNearNPC from her body: near, the villager facing her or turning to talk) and sets up its
// talk as his Cross does (EdTalkModeInit; its talk script, 0x100 or the villager's own). The talk then runs as hers
// (CoopTownHerTalkOn).
// coop-machotalk (Jep's 2026-11-04 pack 8 playtest: "while P1 is in a talk with Macho, P2 can't talk to Macho", and P1's talk
// window was drawn on her screen, "like the old mayor's house bug"): all of this was a room's only; the town outdoors had no
// talk of hers, she stood through his, and his window drew on both screens. Outdoors now as in a room (editloop's walk, his
// talk and his menu): her Cross talks to a villager in reach, beside his walk, talk or menu.
static int HerTalkAt() {
    const bool outdoors = EdInteriorFlag == 0;

    if (!CurTown().visible || (!outdoors && !BodyIndoors()) || CoopWorldsPairApart() ||
        CurTown().body == nullptr || !TalkerMayStart()) {
        return -1;
    }

    const int near = EdSearchNearNPC(CurTown().body, EdVillager, 10);

    // (coop-talks2: its talk set up in her own talk state as it starts, CoopTownHerTalkStartIn)
    if (near < 0 || near >= 10 || EdVillager[near].villager_id < 0) {
        return -1;
    }

    g_room_event.villager = near;
    return EdVillagerInfo[near].talk_event_no > 0 && EdVillagerInfo[near].talk_event_level != 0 ? EdVillagerInfo[near].talk_event_no : 0x100;
}

// coop-playfix (Jep's 2026-10-31 Local playtest: "if P1 is standing in front of the mayor, the mayor's name plate shows up on
// P2's screen, but it doesn't if P2 is standing near the mayor"): the villager whose name and red cursor a screen draws
// (editloop.cpp's villager cursors) is the one its own player could talk to. Retail's talk_target is EdMoveChara's search
// from the game's player (Toan's walk, both copies); together, her screen asks the same search from her body, the
// talk_target marks it writes put back (they are both copies' state), and draws only that. Draw only.
// DC_COOP_MUTATE=talkname_his (twin): his on her screen too, as before.
bool CoopTownTalkTarget(int villager) {
    TownScopeIf own(TownOwnPlayer()); // (R3 S11 town: the screen's own player, this copy's)
    if (villager < 0 || villager >= 10) {
        return false;
    }
    // opt8: no name or arrow on a talker's own screen (retail's talk mode draws none), whoever talks: his talk from its slot too.
    // G11 (Jep's v0.3 playtest 2 #20: 'Alnet' over the swap question): a question of ours holding this screen's player (the swap
    // question asked or waited on, a gate's or a call's: CoopWorldsQuestionHolds) leaves it no talk, so no name or arrow either, as a
    // talk's own. DC_COOP_MUTATE=name_over_question (twin): drawn, as before.
    // (the screen's player by port: apart port 0 is this copy's own, as the holds read it; together its player's number less one)
    const int screen_port = CoopWorldsPairApart() ? 0 : std::max(0, coop::OwnPlayer().n() - 1);

    if (CoopWorldsQuestionHolds(screen_port) && !Mutated("name_over_question")) {
        COOP_LOCAL_FN(log) static int held_said = 0;

        if (held_said++ % 60 == 0) {
            std::fprintf(stderr, "coop-talk: p%d held by a question: no name or arrow over villager %d on its screen\n", coop::OwnPlayer().n(), villager);
        }
        return false;
    }
    if (CoopTalkLocal()) {
        COOP_LOCAL_FN(log) static bool hidden_said = false;

        if (!hidden_said) {
            hidden_said = true;
            std::fprintf(stderr, "coop-talk: player %d's talk: no name or arrow over its villager on its screen\n", coop::LinkPlayer().n());
        }
        return false;
    }
    // (the screen of the game's own player, the resident entry, keeps retail's; coop_actor's table, no player number here)
    if (coop::ActorLocalIndex() == 0 || CoopWorldsPairApart() || !CurTown().visible || CurTown().body == nullptr || Mutated("talkname_his")) {
        return EdVillager[villager].talk_target != 0;
    }

    // (coop-pt1108f's rule for her talk: opt8, every talker's, above)
    s32 kept[10];

    for (int i = 0; i < 10; i++) {
        kept[i] = EdVillager[i].talk_target;
    }

    const int near = EdSearchNearNPC(CurTown().body, EdVillager, 10);

    for (int i = 0; i < 10; i++) {
        EdVillager[i].talk_target = kept[i];
    }

    // (each change of her screen's target, against the game's: the w-indoor hertalk check's line)
    COOP_LOCAL_FN(log) static int said = -2;

    if (near != said) {
        int game = -1;

        for (int i = 0; i < 10; i++) {
            game = kept[i] != 0 ? i : game;
        }
        said = near;
        std::fprintf(stderr, "coop-town: her screen's talk target villager %d (the game's %d)\n", near, game);
        std::fflush(stderr);
    }
    return near == villager;
}

// coop-small2 (design for three): the town's other body (CurTown().body) is player 2's today; code that reads its player by number reads
// this (coop-joinload: daytrans2's owed CoopDayTransHolds(1) paths too).
constexpr int kTownBodyPlayer = 2;

// coop-roompickup: a room event of a talker's beside the room's door mode starts in their parked slot (CoopEventSlotsRoomStart).
// DC_COOP_MUTATE=roompickup_held (twin): it waits for the room's next free step, as before.
static bool RoomParks() {
    return EdInteriorFlag != 0 && !Mutated("roompickup_held");
}

// coop-p2collide: linked and together in a room, her Cross (the agreed pad, the same tick on both copies) where the game's
// own search from her pose finds one of the room's events that is a scripted pickup, no story (CoopWorldsPickupEvent: the
// closet, event 12). Story events and talks stay Toan's.
int CoopTownHerRoomEvent(const void *program, int room_mode) {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: with no walker in scope, the pair partner's)
    TalkerIf    pair_talker(TownBesidePlayer());
    bool         &cross_was = g_event_cross_was[Talker() - 1]; // (coop-six5 N2: each talker's)
    InputPadState pad;

    g_room_event.program = program;

    // coop-small2 (design for three): the room event's player is a number it carries, read by its pad, its sounds and its
    // script's menus (CoopTownEventPadPlayer); the town's other body is player 2's today, so its Cross is player 2's pad.
    const bool    linked = TalkerPad(Talker(), pad); // (coop-six5 N2: the talker's)

    // Test hook (DC_COOP_TEST_BUSY_CROSS=1, coop-owed1112: x-eventslots-bothfish~busycross was flaky, its window one tick wide): the
    // first time this reads her Cross while her own parked event or her fishing runs (the tick the live one ended), she pressed it,
    // so the busy rule below is tried on that very tick every run. Every copy alike.
    // candfix1112 (Jep): the Cross goes into her pad itself, not only into "pressed": a board's script reads the press again on its
    // first run (_GET_PADDOWN, ext 1, from her event pad, made from this pad below; no Cross down: it draws its "!" (ext 10) and
    // ends, EdEventInit 0). Before, only her scripted press (anchored on her own copy's log, a tick either way) decided whether
    // it was still held on that tick, so the twin's live board started on some runs and not on others.
    if (COOP_LOCAL_FN(test) static bool busy_given = false; !busy_given && linked && TestEnvOn("DC_COOP_TEST_BUSY_CROSS") &&
                                        (CoopEventSlotParked(Talker() - 1) || CoopFishingOn(Talker() - 1))) {
        busy_given = true;
        pad.buttons |= kInputCross;
        cross_was = false;
        std::fprintf(stderr, "coop-town: test: player %d's Cross put on the first tick it is read while they are busy (link tick %lld)\n", Talker(),
                     (long long) NetplayLinkTick());
    }
    const bool cross = linked && (pad.buttons & kInputCross) != 0;
    bool       pressed = cross && !cross_was;

    cross_was = cross;

    // coop-pt1109d (Jep's 11-08 tick 480, cause open: her closet started on her copy alone): all her Cross's gates, said on every copy, so two copies' lines name the one that differs.
    if (pressed && EdInteriorFlag != 0 && Linked()) {
        sceVu0FVECTOR turned = {0.0f, 0.0f, 0.0f, 0.0f};

        if (CurTown().body != nullptr) {
            CurTown().body->frame->GetRotation(turned);
        }
        std::fprintf(stderr, "worlds: her Cross at link tick %lld: room mode %d, event on %d, ended %lld, visible %d, indoors %d, may start %d, pad free %d, she at (%.3f %.3f %.3f) turned %.4f, clock %.4f, program %p\n",
                     (long long) NetplayLinkTick(), room_mode, g_room_event.on ? 1 : 0, (long long) g_room_event.ended, CurTown().visible ? 1 : 0, BodyIndoors() ? 1 : 0,
                     CoopWorldsPartnerMayStart(nullptr, -1) ? 1 : 0, CoopTownHerPadFree() ? 1 : 0, CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], turned[1], NowTime, program);
    }

    // opt8: her talk's result event (CoopTownHerTalkEnd), at its first free step: as her Cross's own event would start.
    // (coop-exittalk: beside player 1's door opening together (room mode 1, ED_IN_MODE_DOOR_OPEN) a talk's event waits for the room's next free
    // step: it runs on the room's one script engine, whose start would end his door's own mode)
    // (coop-roompickup: beside his door it starts in the talker's parked slot: RoomParks, below)
    if (g_talks[TalkSlotOf()].event > 0 && !g_room_event.on && room_mode == 1 && RoomParks()) {
        const int event = g_talks[TalkSlotOf()].event;

        g_talks[TalkSlotOf()].event = 0;
        std::fprintf(stderr, "coop-town: player %d's talk's event %d starts beside the room's door at link tick %lld\n", Talker(), event, (long long) NetplayLinkTick());
        std::fflush(stderr);
        CoopEventSlotsRoomStart(Talker() - 1, event, -1);
        return -1;
    }
    if (g_talks[TalkSlotOf()].event > 0 && !g_room_event.on && room_mode != 1) {
        const int event = g_talks[TalkSlotOf()].event;

        g_talks[TalkSlotOf()].event = 0;
        std::fprintf(stderr, "coop-town: player %d's talk's event %d starts as their own at link tick %lld\n", Talker(), event, (long long) NetplayLinkTick());
        std::fflush(stderr);
        return event;
    }

    if (!pressed || g_room_event.on) { // coop-hertalk: (her Cross is her talk's while it runs)
        return -1;
    }
    // coop-eventslots: her Cross is her own parked event's or her fishing's while either runs: it starts nothing of the town's
    // (it read the board a second time, as the town's, on the tick his ended).
    if (CoopEventSlotParked(Talker() - 1) || CoopFishingOn(Talker() - 1)) {
        return -1;
    }

    // coop-joinfix (Jep's 2026-10-29 playtest, parked 1: her talk with the mayor started again at each Cross on its last window,
    // so she could not leave it; tonight's log: "talk ends at link tick 1336", "talks to the room's villager 0 ... at link tick
    // 1336"): the Cross that closes her talk's last window ended it earlier this tick, so it starts nothing more, as retail's
    // closing press is spent on the window. DC_COOP_MUTATE=talk_restarts (twin): it starts the talk again, as before.
    if (g_room_event.ended == NetplayLinkTick() && !Mutated("talk_restarts")) {
        return -1;
    }

    g_room_event.villager = -1;
    // coop-pt1111a: a room's item box in reach: opened as Toan's walk opens one (her Cross is spent on it)
    // coop-exittalk2 (Jep 12-09, the same rule as coop-exittalk's talks): a room's item box opens beside player 1's door opening together
    // too (room mode 1, ED_IN_MODE_DOOR_OPEN, which reaches here only then: CoopTownTalkCross). A box runs no script: its flag, its item into
    // the opener's bag, its lid and sound, and its message in the opener's own message slot (CoopSysMesSetIn), stepped and drawn whatever
    // the room's mode (EdSystemMesStep runs every step). It asked for the walk, so a Cross there waited till his door was gone.
    // DC_COOP_MUTATE=exitbox_held (twin): the walk alone, as before.
    if ((room_mode == 0 || (room_mode == 1 && !Mutated("exitbox_held"))) && EdInteriorFlag != 0 && HerRoomBoxAt()) { // ED_IN_MODE_WALK
        return -1;
    }
    // (coop-talks2: a pickup, a script of the room's, only in its walk; a talk beside his talk or menu too)
    // (coop-roompickup: and beside his door, in her parked slot: RoomParks)
    int event = room_mode == 0 || (room_mode == 1 && RoomParks()) ? HerRoomPickupAt(program) : -1; // ED_IN_MODE_WALK, ED_IN_MODE_DOOR_OPEN

    // coop-pt1106-batch: outdoors in the town's walk (editloop passes -2), one of the town's map events of her own
    if (event < 0 && room_mode == -2) {
        event = HerTownEventAt(program);
    }

    if (event < 0) {
        event = HerTalkAt(); // coop-hertalk: else a villager in reach
    }

    if (event < 0) {
        // coop-pt1108b: said always, with what each copy read: tick 480 of Jep's 11-08 log was her closet started on her copy alone, and no line said why his did not.
        if (BodyIndoors() && CurTown().visible) {
            std::fprintf(stderr, "worlds: player %d's Cross in the room at link tick %lld: no pickup or villager in reach (room mode %d, she at (%.2f %.2f %.2f))\n", Talker(), (long long) NetplayLinkTick(), room_mode,
                         CurTown().pos[0], CurTown().pos[1], CurTown().pos[2]);
        }
        return -1;
    }

    if (g_room_event.villager >= 0) {
        std::fprintf(stderr, "worlds: player %d's Cross talks to the %s's villager %d (event %d, hers) at link tick %lld\n", Talker(), EdInteriorFlag != 0 ? "room" : "town",
                     g_room_event.villager, event, (long long) NetplayLinkTick());
    } else {
        std::fprintf(stderr, "worlds: player %d's Cross starts the %s's event %d (hers) at link tick %lld\n", Talker(), EdInteriorFlag != 0 ? "room" : "town", event,
                     (long long) NetplayLinkTick());
    }
    std::fflush(stderr);
    g_room_event.pressed = NetplayLinkTick();

    // coop-roompickup: beside his door (room mode 1) a pickup, or a villager's talk that runs a script, starts in her parked slot: the
    // room's one live engine would end his door's mode. A talk script that goes straight to its talk is the room's talk, as before.
    if (room_mode == 1 && RoomParks() && (g_room_event.villager < 0 || event != 0x100)) {
        const int villager = g_room_event.villager;

        if (CoopEventSlotsRoomStart(Talker() - 1, event, villager) >= 0) {
            g_room_event.villager = -1;
            return -1;
        }
        if (villager < 0) {
            return -1;
        }
    }

    // The twin: his Cross on the game pad's first port for this tick (the event's own press), as before.

    // Her own game pad: the game pad's copy (its modes), its repeats off, her pad of the tick before (no Cross) and now.
    InputPadState before = pad;

    before.buttons &= ~kInputCross;
    g_room_event.player = Talker();
    g_room_event.pad = GamePad;
    g_room_event.pad.AutoRepeatOff();
    PadUpdateFrom(g_room_event.pad, before);
    PadUpdateFrom(g_room_event.pad, pad);
    return event;
}

bool CoopTownHerRoomEventIn(int event) {
    if (CurTown().body == nullptr) {
        return false;
    }

    g_live_talker = Talker(); // (coop-six5 N2: whose event the script engine runs)
    g_room_event.on = true;
    g_room_event.event = event;
    g_room_event.tick = NetplayLinkTick();
    g_room_event.main = EdEventInfo.main_character;
    g_room_event.anime = EdEventInfo.main_texture_animation;
    g_room_event.anime_count = EdEventInfo.main_texture_animation_count;
    g_room_event.frames_hidden = 0;
    g_room_event.talk_frames_hidden = 0;
    g_room_event.motions_said = 0;
    EdEventInfo.main_character = CurTown().body;
    EdEventInfo.main_texture_animation = CurTown().anime;
    EdEventInfo.main_texture_animation_count = 64;
    RoomEventStepIn();
    return true;
}

void CoopTownHerRoomEventInitOut(bool started, bool talk) {
    RoomEventStepOut();

    // coop-hertalk: her villager's talk script went to the talk mode at once (no script step): her talk.
    if (!started && talk && g_room_event.villager >= 0) {
        CoopTownHerTalkBegin();
        return;
    }

    if (!started) {
        RoomEventOver("did not start");
        return;
    }

    NetplayPadProbeArm(); // coop-padswap test hook

    std::fprintf(stderr, "worlds: the room's event %d runs for player %d at link tick %lld, her body its main character\n", g_room_event.event, Talker(),
                 (long long) NetplayLinkTick());
    std::fflush(stderr);
}

// coop-closetitem (Jep's 2026-10-30 playtest, both in the mayor's house: her closet's Prickly was drawn inside her): the script
// hangs its got-item model on its main character's "item" frame (_SYNC_CHARA_ITEM) and asks for Toan's motion 6, which holds
// that hand up before his face. Her body has no such motion (coop-xiaopose: she stands), so the model hung at her lowered hand,
// inside her. Apart it was right only because her copy's event runs on Toan's own hidden body. While the script's last motion
// for her is his item held up, the model hangs from her body where his motion holds it, by her own size: his item frame stands
// at 0.78 of his face's height and 0.23 of it ahead of him (measured 2026-10-30: 11.1 up and 3.2 ahead, face 14.2), so hers at
// those parts of her head's height ("kao", the face), ahead along her facing. Put back as it was once the script lets it go
// (_RELEASE_CHARA_ITEM) or hangs it elsewhere. Both copies alike (the script's own steps).
namespace {
constexpr int   kToanItemHeldUp = 6;
constexpr float kHeldUpHeight = 11.1f / 14.2f;
constexpr float kHeldUpAhead = 3.2f / 14.2f;

struct HeldItem {
    CFrame       *item = nullptr; // the model hung from her body, or null
    sceVu0FMATRIX local;          // its own placing before
    int           srt = 0;
} g_held_item;

// Her head's height above her feet (the face frame, else the head's top), or 0.
float HeadHeight(CCharacter *body) {
    sceVu0FVECTOR feet;
    sceVu0FMATRIX world;
    char          face[] = "kao";
    CFrame       *head = body->frame->SearchFrame(face);

    if (head == nullptr) {
        return 0.0f;
    }
    body->GetPosition(feet);
    head->GetLWMatrix(world);
    return world[3][1] - feet[1];
}

void ItemLetGo() {
    if (g_held_item.item != nullptr) {
        g_held_item.item->SetTransMatrix(g_held_item.local);
        g_held_item.item->srt = g_held_item.srt;
        g_held_item.item = nullptr;
    }
}

// coop-closetglow (Jep's 2026-11-02 playtest: her closet's Prickly before her face, its glow of light far below it): the script
// hangs more than its model on that hand. Its got-item glow (iget.chr, the event's character 5) follows the main character's
// "item" frame too (_SYNC_CHARA_CHARA(-1, "item", 5), before _SYNC_CHARA_ITEM), so on Toan's held-up hand glow and model are one
// place; on hers the glow stayed at her lowered hand. While the model is held up, every event character (and its shadow) the
// script hung on her hand hangs on this point instead: her body's own frame where the model is held (a frame of ours, never
// deleted, so nothing hung on it is left on a freed one), and back on her hand once the model is let go or gone, or her
// event ends.
CFrame g_held_point;
bool   g_glow_said = false;
COOP_LOCAL(g_glow_said, "this copy's log lines");

// Each event character's frame (and shadow) hung on `from` hung on `to` (none: let go, as _RELEASE_CHARA_CHARA does); how many.
int RehangCharas(CFrame *from, CFrame *to) {
    int moved = 0;

    for (int i = 0; from != nullptr && EdEventInfo.npcs != nullptr && i < EdEventInfo.npc_count; i++) {
        CNPCharacter &chara = EdEventInfo.npcs[i];

        for (CFrame *frame : {chara.frame, chara.shadow_frame}) {
            if (frame != nullptr && frame->reference != 0 && frame->parent == from) {
                if (to != nullptr) {
                    frame->SetReference(to);
                } else {
                    frame->DeleteReference();
                }
                moved++;
            }
        }
    }
    return moved;
}
} // namespace

static void HerItemHeldUp() {
    CFrame *const     item = EdEventInfo.item_frame[0];
    CCharacter *const body = CurTown().body;

    if (item == nullptr || item != g_held_item.item) {
        g_held_item.item = nullptr; // (a new model, or none: the old one went with its event)
    }
    if (body == nullptr || body->frame == nullptr) {
        return;
    }

    char          hand_name[] = "item";
    CFrame *const hand = body->frame->SearchFrame(hand_name);
    const float   height = g_room_event.on && g_room_event.held_up ? HeadHeight(body) : 0.0f;

    // (in her body's own space: up its y, ahead its z, as _ITEM_GET_CAMERA places its camera before the main character)
    sceVu0FMATRIX place;

    sceVu0UnitMatrix(place);
    place[3][1] = kHeldUpHeight * height;
    place[3][2] = kHeldUpAhead * height;

    // coop-closetglow: what else the script hung on her hand (its glow, shown before the model is loaded) held up with it
    if (height > 0.0f) {
        std::snprintf(g_held_point.name, sizeof g_held_point.name, "%s", "held-up"); // (its name in the test lines)
        g_held_point.srt = 0;
        g_held_point.SetTransMatrix(place);
        g_held_point.SetReference(body->frame);
        if (const int moved = RehangCharas(hand, &g_held_point); moved > 0 && !g_glow_said) {
            g_glow_said = true;
            std::fprintf(stderr, "coop-closetglow: %d frame(s) her event hung on her hand held up before her face with its item at link tick %lld\n", moved,
                         (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
    } else {
        RehangCharas(&g_held_point, hand); // (her hand again, as the script hung them)
    }

    if (item == nullptr || !g_room_event.on) {
        return;
    }

    const bool hung_hers = item->reference != 0 && item->parent != nullptr && (item->parent == hand || item->parent == body->frame);

    if (!hung_hers || !g_room_event.held_up) {
        if (g_held_item.item != nullptr && (!hung_hers || item->parent == body->frame)) {
            ItemLetGo();
            if (hung_hers) {
                item->SetReference(hand); // (her hand again, as the script hung it)
            }
        }
        return;
    }

    if (height <= 0.0f) {
        return;
    }
    if (g_held_item.item == nullptr) {
        g_held_item.item = item;
        sceVu0CopyMatrix(g_held_item.local, item->local);
        g_held_item.srt = item->srt;
        std::fprintf(stderr, "coop-closetitem: her got-item model held up before her face (head %.1f: %.1f up, %.1f ahead) at link tick %lld\n", height,
                     kHeldUpHeight * height, kHeldUpAhead * height, (long long) NetplayLinkTick());
        std::fflush(stderr);
    }

    item->srt = 0;
    item->SetTransMatrix(place);
    item->SetReference(body->frame);
}

// coop-xiaopose (Jep's 2026-10-27 playtest of 2ff99b4: getting the closet's Prickly "she plays the knockdown animation on
// loop"): a room event's script asks for its main character's motions by town Toan's numbers, and her body plays the
// dungeon's. The two lists share standing, running and walking (0-2: the town's walk in ebattle.cpp, the dungeon's keyCtrl);
// above those the numbers are Toan's own (his 5, the pickup, is empty in hers; his 6, holding the item up, is her
// knock-back), and the dungeon has no got-item motion either (its chest scripts leave the player standing): she stands.
// *over: the motion is done at once (a sequence would wait for the end of one she never plays).
// G15 (Jep 12-01, playtest 2 #16; found by its rows): *over on the way in true = a scene's action sequence asks (editloop3.cpp
// asq_motion_play), false = the NPC motion ext. A sequence's motion: a member's switch scene that poses the game's player (Ungaga's,
// program 370: _ASQ_SYNC_CHARA onto him, _ASQ_MOTION_PLAY 14, his shot's pose) asks for that member's motion whoever the game's player
// is. Retail: only Ungaga ever opens it. In co-op another player as Ungaga opens it too (G11b), and anyone with Member Spots For All:
// the game's player plays Ungaga's motion 14 by his own numbers (Toan a wrong pose; Osmond's motion list has none, and both copies
// crashed in MotionProc on the next step). So a member's switch scene's pose on another member's body is not played: he stands where
// he is, the scene's parts and camera as they are. DC_COOP_MUTATE=switch_pose_raw (twin): played, as before.
int CoopTownEventMotion(CCharacter *character, int motion, bool *over) {
    const bool sequence = *over;

    *over = false;
    if (sequence) {
        const int member = coop::MemberSpotMember(BtEventInfo.running_script_no); // (the scene's member; -1 none)

        if (member >= 0 && character == &CharaMain && UserStatus != nullptr && UserStatus->cur_chara != member && !Mutated("switch_pose_raw")) {
            std::fprintf(stderr, "coop: member %d's switch scene (script %d) asks the game's player (member %d) for motion %d: he stands at link tick %lld\n", member,
                         BtEventInfo.running_script_no, (int) UserStatus->cur_chara, motion, (long long) NetplayLinkTick());
            *over = true;
        }
        return motion;
    }
    // (R3 S11 town: outside a talker's scope, the talker whose body the event moves: its room event's)
    std::optional<TalkerFor> owner;

    if (g_talker_scope == 0) {
        int who = Mutated("town_reads_slot1") ? 2 : TownBesidePlayer();

        for (int p = 2; p <= coop::kMaxPlayers && !Mutated("town_reads_slot1"); p++) {
            who = character != nullptr && g_towns[coop::PlayerSlot(p)].body == character ? p : who;
        }
        owner.emplace(who);
    }

    if (!g_room_event.on || character == nullptr || character != CurTown().body || motion <= 2) {
        return motion;
    }

    *over = true;
    g_room_event.held_up = motion == kToanItemHeldUp; // coop-closetitem: her got-item model held up (HerItemHeldUp)

    if (motion >= 32 || (g_room_event.motions_said & (1u << motion)) == 0) {
        g_room_event.motions_said |= motion < 32 ? 1u << motion : 0u;
        std::fprintf(stderr, "coop-xiaopose: her room event %d asks for Toan's motion %d: she stands (her motion 0)\n", g_room_event.event, motion);
    }

    return 0;
}

// coop-six5 (N2): each hook of the town's start of a talk or an event, by its talker (the editloop's loop over players 2-6). The Her names
// are player 2's (edit_in's rooms: players 3-6 have none till wave 4).
bool CoopTownTalkerPlays(int player) {
    // (coop-foldwalk: every walker whose town body plays here, TownBodyPlays; one in the lockstep's seats while its copy plays too)
    return TownBodyPlays(player) && (!NetplaySeatPlays(coop::PlayerFromWire(player)) || (!Mutated("talk_partner_only") && NetplayCopySteps(coop::PlayerFromWire(player))));
}

int CoopTownTalkers() {
    return coop::kMaxPlayers;
}

// coop-exittalk (Jep's 12-09 playtest: player 2 could not talk to the mayor while player 1 went out of his house, till player 1 was out): player 1's
// door out of a room opens together on every copy (CoopWorldsDoorWindowStart), the room on the game's door mode (ED_IN_MODE_DOOR_OPEN, its
// fade, about 100 ticks) till the split; the room's start of every other player's talk and the step of every talk (edit_in) asked for the walk,
// a talk or a menu mode only, so nobody else could start a talk, and a talk going on stood, till he was gone. Beside his door opening together
// (CoopWorldsDoorOpens(player 1), the rule the others' walk already had) their talks now start and step too, as beside his talk or menu (each
// its own slot): edit_in's gates take the door mode, and here a talk holds on it unless his door opens together (a door taken alone: nobody
// else is in the room's lockstep). Their pickups and boxes still wait for the walk (the room's one script engine and message, which his door's
// mode is in place of). DC_COOP_MUTATE=exittalk_held (twin): held through his door, as before (no start, no step).
static bool ExitTalkHeld() {
    return EdInteriorFlag != 0 && g_indoor.mode == 1 && (!CoopWorldsDoorOpens(coop::kHost) || Mutated("exittalk_held")); // ED_IN_MODE_DOOR_OPEN
}

int CoopTownTalkCross(int player, const void *program, int room_mode) {
    if (room_mode == 1 && ExitTalkHeld()) { // (coop-exittalk: no Cross read on a door mode but his door opening together; its twin: none, as before)
        return -1;
    }
    // R3 S11 town (Jep 11-29, the nightly's LINT: the red chest's bag reads outside any BodyScope): each talker in its own body too, as the
    // loop's note says. It set the talk alone, so the body was the pair partner's (CoopTownHerRoomEvent's TownScopeIf): player 3's Cross in a
    // room was searched from player 2's pose, and a box it opened went into player 2's bag. DC_COOP_MUTATE=talk_cross_pair_body (twin):
    // player 2's body, as an unscoped read had it (the pair partner's was player 3's when its copy linked first).
    TownScopeIf body(Mutated("talk_cross_pair_body") ? 2 : player);
    TalkerFor   talker(player);
    return CoopTownHerRoomEvent(program, room_mode);
}

bool CoopTownTalkPending(int player) {
    TalkerFor talker(player);
    return CoopTownHerTalkPending();
}

void CoopTownTalkStartIn(int player) {
    TalkerFor talker(player);
    CoopTownHerTalkStartIn();
}

void CoopTownTalkStartOut(int player, bool talks, int runs) {
    TalkerFor talker(player);
    CoopTownHerTalkStartOut(talks, runs);
}

bool CoopTownEventIn(int player, int event) {
    TalkerFor talker(player);
    return CoopTownHerRoomEventIn(event);
}

CCamera *CoopTownEventCamera(int player, CCamera *room) {
    TalkerFor talker(player);
    return CoopTownHerRoomEventCamera(room);
}

void CoopTownEventInitOut(int player, bool started, bool talk) {
    TalkerFor talker(player);
    CoopTownHerRoomEventInitOut(started, talk);
}

bool CoopTownHerRoomEventOn() {
    // coop-six5 (houses prep): outside a talker's scope, the live event's talker's (a room's one script engine runs one walker's event at a
    // time: player 2's as before, players 3-6's once they stand in rooms; untestable until wave 4 takes their bodies indoors).
    // (R3 S7b item 4: with no live event and no talker in scope, none: no default talker)
    const int who = g_talker_scope != 0 ? g_talker_scope : LiveTalker();

    if (who == 0) {
        return false;
    }
    TalkerFor talker(who);

    return g_room_event.on && !g_talks[TalkSlotOf()].on; // (coop-talks2: her talk is beside the room, not its script)
}

// coop-parkedjoin: a room event of one player's own is open here, live or in a parked slot. Its script points at that
// player's town body (the action sequences' characters, the frames its item hangs on, the motions it loaded), which every copy allocates at an
// address of its own: a state set taken now crashes the copy that takes it. So the take waits till its player has read it (SnapshotQuietTick).
bool CoopTownOwnRoomEventOpen() {
    if (mode != GAME_MODE_EDIT || EdInteriorFlag == 0) {
        return false;
    }
    for (const coop::PlayerNum p : coop::Players()) { // (one whose player's copy went is dropped at the room's next step, CoopEventSlotsRoomStep)
        if (CoopEventSlotsRoomParked(p.slot())) {
            return true;
        }
    }
    return CoopTownHerRoomEventOn(); // (one whose player's copy went is closed by FeedRoomEventPad)
}

// coop-closetglow (Jep's 2026-11-02 playtest: "while P2 was in that closet cutscene, P1 couldn't move at all"): each step the room
// takes the pad from everything (EdSetKeyMode(0)) while a system message is up or the bag overflows: retail's walker stands
// while his own box waits. Her room event's '"Prickly" acquired.' box is hers (it waits for her Cross, SystemMesCross), so it
// stood Toan for as long as she left it up (80 s in that run). Linked and together, a message for player 2 leaves the room's
// walk his; her event's own step still runs under retail's lock (CoopTownLiveEventStepIn). Both copies alike (the message
// and whose it is are the same on both).
int CoopTownRoomKeyMode(bool message, bool overflow) {
    const bool hers = message && coop::SystemMesFor() == 2;
    const bool notice = message && coop::SystemMesNotice(); // coop-notices: another player's find, timed, holds nobody

    return overflow || (message && !hers && !notice) ? 0 : 0xFFFF;
}

// coop-pt1111d (Jep's 11-11 playtest, item 9: "Town: P2 opens a red chest -> P2 can keep walking, P1 is frozen until the confirmation"):
// outdoors the town's walk takes the pad from player 1 while any system message is up (run_event_check: EdSystemMesCheck), retail's
// walker standing while his own box's message waits, so her box's message (PartnerOpenBox: hers, SystemMesFor 2) stood Toan, and
// nothing stood her. coop-closetglow gave a room this rule (CoopTownRoomKeyMode); the town's walk had none. Now a message that is
// another player's leaves his walk his, and her own holds her (PartnerTownStep's pad, the opener held as retail holds Toan) until
// her Cross takes it (her box's message waits for it, as Toan's does). Both copies alike (the message and whose it is are the same on
// every copy). DC_COOP_MUTATE=townbox_mes_shared (twin): all three as before.
bool CoopTownMesLocksWalker(bool message) {
    if (!message || Mutated("townbox_mes_shared")) {
        return message;
    }
    if (coop::SystemMesNotice()) {
        return false; // coop-notices: another player's find shown here apart, timed: the walk goes on (merge-no-wait)
    }
    const int whose = coop::SystemMesFor();

    return whose == 0 || whose == 1;
}

// coop-pt1111d: whether a system message up now waits for this player's own Cross (the opener held as retail holds its walker).
// cand1111b: with coop-eventslots' message slots a player's own message (her box's: MessageBy, CoopSysMesSetIn) is up in that
// player's own slot, not the live one, so it is asked there too (CoopSysMesHolds); the live one's whose-rule stays for the rest.
static bool OwnMesHolds(int player) {
    if (Mutated("townbox_mes_shared")) {
        return false;
    }
    if (player > 1 && CoopSysMesHolds(player)) {
        return true;
    }
    return EdSystemMesCheck() != 0 && coop::SystemMesFor() == player;
}
static int g_her_sys_token = 0; // coop-eventslots: her message slot live around her own event's step

void CoopTownLiveEventStepIn() {
    g_stepped_talker = LiveTalker(); // (R3 S7b item 4: none with no live event: an event of Toan's takes nobody's pad)
    if (g_stepped_talker == 0) {
        return;
    }
    TalkerFor live(g_stepped_talker); // (coop-six5 N2: the live event's talker)
    if (!g_room_event.on) {
        return;
    }
    g_her_sys_token = CoopSysMesPlayerIn(g_room_event.player > 0 ? g_room_event.player : 2); // coop-eventslots: her messages her own

    EdSetKeyMode(EdSystemMesCheck() != 0 || EdCheckItemOver() != 0 ? 0 : 0xFFFF); // coop-closetglow: her step under retail's lock

    // DC_COOP_DEBUG: once a second of it, where it is (link tick, the room's mode, her body, the script's return code).
    if (COOP_LOCAL_FN(log) static int steps = 0; CoopDebug() && ++steps % 60 == 1) {
        sceVu0FVECTOR her;

        CurTown().body->GetPosition(her);
        const MOTION_INFO *info = CurTown().body->GetMotionInfo(CurTown().body->motion_no);

        std::fprintf(stderr, "coop-roomevent: p%d her event %d step %d link tick %lld room mode %d her (%.1f %.1f %.1f) motion %d time %.2f (%.2f-%.2f by %.3f, set %.3f) return %d\n",
                     coop::LinkPlayer().n(), g_room_event.event, steps, (long long) NetplayLinkTick(), g_indoor.mode, her[0], her[1], her[2], CurTown().body->motion_no,
                     CurTown().body->GetNowTime(), info != nullptr ? info->start : -1.0f, info != nullptr ? info->end : -1.0f, info != nullptr ? info->speed : -1.0f,
                     CurTown().body->motion_speed, (int) EdEventInfo.return_code);
    }
    FeedRoomEventPad();
    RoomEventStepIn();
}

void CoopTownLiveEventStepOut() {
    // (R3 S7b item 4: the talker StepIn put in, though its event ended in the step: its pad and bag back from the game's; nobody's with none)
    const int stepped = g_stepped_talker;

    g_stepped_talker = 0;
    if (stepped == 0) {
        return;
    }
    TalkerFor live(stepped); // (coop-six5 N2)
    RoomEventStepOut();
    CoopSysMesPlayerOut(g_her_sys_token); // coop-eventslots
    g_her_sys_token = 0;
    if (g_room_event.on) {
        EdSetKeyMode(CoopTownRoomKeyMode(EdSystemMesCheck() != 0, EdCheckItemOver() != 0)); // coop-closetglow: the room's again
    }
    HerItemHeldUp(); // coop-closetitem
}

void CoopTownLiveEventEnd(int result) {
    if (LiveTalker() == 0) {
        return; // (R3 S7b item 4: no live event of a talker's, nothing to end)
    }
    TalkerFor live(LiveTalker()); // (coop-six5 N2)
    if (!g_room_event.on) {
        return;
    }

    if (g_room_event.frames_hidden > 0) {
        std::fprintf(stderr, "coop-town: her room event's pictures drawn out of sight on his copy for %d frames\n", g_room_event.frames_hidden);
    }
    RoomEventOver(result == 1 ? "ends" : "ends (asked to leave or talk: not for her, ignored)");
    HerItemHeldUp(); // coop-closetglow: what was held up with her item back on her hand
    g_glow_said = false;
}

// coop-hertalk: her talk, from her villager's script's talk return (or its start): the room's talk mode is hers. She stands and
// faces the villager (EdTalkMode turns her body), her pad and bag the game's around the talk's step only, the villager's
// window on her screen only (her copy lays it out from her own camera), and Toan walks on with his own camera (his events,
// talks and doors wait, as through her room event: one talk at a time). The main character stays her body till it ends.
bool CoopTownHerTalkFromEvent(int result) {
    // (R3 S7b item 4: edit_in's room step asks it after the live event's step: that event's talker, not player 2 by default)
    std::optional<TalkerFor> live;

    if (g_talker_scope == 0 && LiveTalker() != 0) {
        live.emplace(LiveTalker());
    }
    if (!g_room_event.on || g_room_event.villager < 0 || result != ED_EVENT_RETURN_TALK) {
        return false;
    }
    CoopTownHerTalkBegin();
    return true;
}

void CoopTownHerTalkBegin() {
    sceVu0FVECTOR toan = {};

    if (EdExchangeInfo.player != nullptr) {
        EdExchangeInfo.player->GetPosition(toan);
    }
    g_talks[TalkSlotOf()].on = true;
    g_room_event.talk_tick = NetplayLinkTick();
    g_room_event.cam_angle_from = g_town_cam.camera != nullptr ? g_town_cam.camera->GetAngle() : 0.0f; // opt8: her room camera through her talk
    g_room_event.toan_from[0] = toan[0];
    g_room_event.toan_from[1] = toan[1];
    g_room_event.toan_from[2] = toan[2];
    g_room_event.toan_far = 0.0f;
    std::fprintf(stderr, "worlds: player %d's talk with the room's villager %d runs (hers) at link tick %lld, Toan at (%.1f %.1f %.1f)\n", Talker(), g_room_event.villager,
                 (long long) NetplayLinkTick(), toan[0], toan[1], toan[2]);
    std::fflush(stderr);
}

// coop-pt1108f (Jep's 11-09 playtest: P1 in first person is invisible on P2's screen): retail's viewMode is his, stepped on every copy; on her copy, whose
// screen stays on her camera, it hides nothing of his. DC_COOP_MUTATE=town_eye_hides (twin): every copy as his.
bool CoopTownEyeOnThisScreen() {
    COOP_LOCAL_FN(log) static int said = 0;
    const int  look = EdCheckViewMode() != 0 ? 1 : 0;
    const bool here = look != 0 && (coop::ActorLocalIndex() == 0 || CoopWorldsPairApart() || !TownOf(TownOwnPlayer()).visible || Mutated("town_eye_hides")); // (R3 S11 town: this copy's own player's body; the soak's LINT: player 2's)

    if (look != said) { // (the k-first-person town row's line)
        said = look;
        std::fprintf(stderr, "coop-town: his first-person look %s at link tick %lld, player %d's screen %s him\n", look != 0 ? "on" : "off", (long long) NetplayLinkTick(),
                     coop::LinkPlayer().n(), here ? "hides" : "shows");
    }
    return here;
}

bool CoopTownHerTalkOn() {
    // (R3 S7b item 4: outside a talker scope, the live event's talker's: edit_in's room step asks it after that event's step)
    std::optional<TalkerFor> live;

    if (g_talker_scope == 0) {
        live.emplace(LiveTalker() != 0 ? LiveTalker() : Mutated("town_reads_slot1") ? 2 : TownBesidePlayer()); // (R3 S11 town: no live event: the pair partner's)
    }
    return g_room_event.on && g_talks[TalkSlotOf()].on;
}

CCharacter *CoopTownHerTalkBody() {
    return CurTown().body;
}

// (the walk's mover asks once a tick it would run; the test trace counts the asks her talk held and let through)
static int g_villagers_held = 0;
static int g_villagers_let = 0;

// opt8 (Jep 11-09: the world pauses only when every player is in a pause state): the villagers' walk holds while every
// present player talks (coop-daycrash, the developer 11-18: or watches the time of day's scene; a menu or a question no longer: VillagersStand), not for one talker; retail's own rule keeps each talker's villager
// still (it stops within 20 of a player: CoopTownNearestPlayer). Replaces coop-pt1109b's hold of every villager through her talk.
static bool VillagersStand(); // (coop-daycrash, below)

static long long g_walk_asks = 0; // (coop-daycrash's test trace: every ask, and those let run)
COOP_LOCAL(g_walk_asks, "this copy's log lines");
static long long g_walk_let = 0;

void CoopTownVillagerWalkCounts(long long *asks, long long *let) {
    *asks = g_walk_asks;
    *let = g_walk_let;
}

bool CoopTownVillagersHeld() {
    const bool talk = EdInteriorFlag == 0 && CoopTalkAny();
    const bool holds = VillagersStand(); // (coop-daycrash: talks and the scene, not menus or questions)

    g_walk_asks++;
    g_walk_let += holds ? 0 : 1;
    if (COOP_LOCAL_FN(log) static bool was = false; holds != was) { // (coop-townpause: the tick their walk stops and goes again)
        was = holds;
        std::fprintf(stderr, "coop-town: the villagers %s at link tick %lld\n", holds ? "stand" : "walk again", (long long) NetplayLinkTick());
    }

    if (talk) {
        (holds ? g_villagers_held : g_villagers_let)++;
    }
    return holds;
}

// coop-georamavillagers (the developer 11-18: a player in the Georama is not standing where they went in): player `player`'s body standing in the town's
// world (players by number, 1 up), and where. Not while that player builds: their body stands hidden at the spot they went in from, and
// they come back out at their cursor, not there. The game's player is Toan (Chara): player 1 linked, this copy's own player apart; it builds
// while the town's mode is a Georama one. The town's one partner body (CurTown()) is player 2's, linked; she builds in her own Georama
// (CoopP2Building). Players 3 to 6 have no body in the town yet: none here till they do. Every copy alike (the modes, her Georama and her
// body are the step's). DC_COOP_MUTATE=villagers_stop_for_builder (twin): a builder's hidden body counts, as before.
bool CoopTownBodyStands(int player, float *pos) {
    const bool together = Linked() && !CoopWorldsPairApart();
    const int  game_player = !together ? coop::OwnPlayer().or_host().n() : 1; // (coop-rumblepad: its own player apart, recording or not)
    const bool builder_counts = Mutated("villagers_stop_for_builder");

    if (player == game_player) {
        const bool builds = ::GameMode == ED_MODE_GEORAMA || ::GameMode == ED_MODE_GEORAMA_MENU_INIT || ::GameMode == ED_MODE_GEORAMA_MENU ||
                            ::GameMode == ED_MODE_RETURN_MENU_GEORAMA;

        if (Chara == nullptr || (builds && !builder_counts) || !GamePlayerHere()) {
            return false;
        }
        if (pos != nullptr) {
            Chara->GetPosition(pos);
        }
        return true;
    }
    // R3 S11 town (Jep 11-29, the runtime LINT): every walker 2-6 by its own town body, its own Georama by its record. It read the one partner
    // body outside any scope (player 2's) and asked player 2's Georama: a villager beside player 3 walked on through it.
    // DC_COOP_MUTATE=villagers_stop_two_only (twin): player 2's alone, as before.
    const int last = Mutated("villagers_stop_two_only") ? 2 : coop::kMaxPlayers;

    if (player < 2 || player > last || !together) {
        return false;
    }
    const TownWalker &walker = TownOf(player);

    if (CoopGeoramaWalkerBuilds(player) && !builder_counts) {
        return false;
    }
    // coop-bodystands (joinflow's listed sweep, the class of DCO-NEW-coop-pt4-joinflow: a copy-local body load read by a lockstep decision):
    // its presence and place are the walker's own, carried by the state set (CoopTownPlayerPresent, Town::pos), not this copy's loaded body.
    // A star joiner's copy loads the other bodies on its first walker step, after the town's first decisions on the set's tick: there every
    // other player 2-6 counted as not standing on its copy alone, so a villager within reach of one walked a step there only (the stop,
    // the walker spot's avoid list). DC_COOP_MUTATE=stands_by_body (twin): the loaded body and its place, as before.
    if (Mutated("stands_by_body")) {
        if (!walker.visible || walker.body == nullptr) {
            return false;
        }
        if (pos != nullptr) {
            walker.body->GetPosition(pos);
        }
        return true;
    }
    if (!CoopTownPlayerPresent(TownSlotOf(player))) {
        return false;
    }
    if (pos != nullptr) {
        pos[0] = walker.pos[0];
        pos[1] = walker.pos[1];
        pos[2] = walker.pos[2];
    }
    return true;
}

// opt8: retail's villager stops within 20 of the game's player (EdMoveVillager, from EdExchangeInfo.player): so a villager talking
// to another player walked on through the talk. Each villager stops for the nearest player (her body, shown in the town with him).
// coop-georamavillagers: the nearest of every player's body standing in the town (CoopTownBodyStands: a player in a Georama is not there),
// every present player, not Toan and one partner; none standing: no stop.
float CoopTownNearestPlayer(const float *villager, float from_game_player) {
    const bool together = Linked() && !CoopWorldsPairApart();
    const int  game_player = !together ? coop::OwnPlayer().or_host().n() : 1; // (coop-rumblepad: its own player apart, recording or not)
    float      nearest = std::numeric_limits<float>::infinity();
    int        standing = 0; // (the test trace's: who stands, a bit a player)

    for (int player = 1; player <= coop::kMaxPlayers; player++) {
        sceVu0FVECTOR at;

        if (!CoopTownBodyStands(player, at)) {
            continue;
        }
        standing |= 1 << (player - 1);
        // (the game's player: retail's own measure, as passed)
        const float far = player == game_player ? from_game_player
                                                : std::sqrt((at[0] - villager[0]) * (at[0] - villager[0]) + (at[1] - villager[1]) * (at[1] - villager[1]) +
                                                            (at[2] - villager[2]) * (at[2] - villager[2]));
        // (test trace, DC_COOP_TEST_VILLAGER_STOPS=1: the first time a villager comes within retail's 20 of each player)
        if (static const bool trace = TestEnvOn("DC_COOP_TEST_VILLAGER_STOPS"); trace && far < 20.0f) {
            COOP_LOCAL_FN(log) static bool said[coop::kMaxPlayers + 1] = {};

            if (!said[player]) {
                said[player] = true;
                std::fprintf(stderr, "coop: test: a villager within 20 of player %d stops for it at link tick %lld\n", player, (long long) NetplayLinkTick());
                std::fflush(stderr);
            }
        }
        nearest = std::min(nearest, far);
    }
    // (test trace, DC_COOP_TEST_BODY_STANDS=<this copy's label>: the players whose body the villagers stop for (CoopTownBodyStands), each
    // time it changes on this copy: the copies agree at every tick)
    COOP_TEST_SWITCH(const char *, label, TestEnv("DC_COOP_TEST_BODY_STANDS")); // (a served copy takes its job's switches after its first tick)
    if (label != nullptr) {
        if (COOP_LOCAL_FN(log) static long long said = -1; standing != said) {
            said = standing;
            std::fprintf(stderr, "coop: test: copy %s: bodies standing %d at link tick %lld\n", label, standing, (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
    }
    return nearest;
}

// coop-drawwrite (localaudit 3.8; Jep's 5.3: detail distance is each player's own): linked, the town's step keeps every villager
// (KeepNearVillagers, editloop3.cpp): each steps its motion and stands on the ground whatever anyone's setting, so the copies
// never part over it and a villager by player 2 moves however far player 1 is. DC_COOP_MUTATE=detail_step_own (twin): this copy's
// setting decides, from the game's player, as before.
bool CoopTownVillagersKeptAll() {
    return Linked() && !Mutated("detail_step_own");
}

namespace {
struct VillagerFade {
    float alpha[10] = {};   // this copy's own: how far each villager shows on this screen (0..128)
    bool  seen[10] = {};
    float shared[10] = {};  // the step's alpha, put back after the draw
    bool  swapped = false;
    long long stepped = -1; // the link tick the fades last stepped on
    int   models[10] = {};  // (DC_COOP_TEST_VILLAGER_DRAWS: this draw's count of each villager's model and shadow)
    int   shadows[10] = {};
};
VillagerFade g_villager_fade; // (this copy's own, never the step's: not in the state set, never read by the step)
COOP_LOCAL(g_villager_fade, "(this copy's own, never the step's: not in the state set, never read by the step)");

void OwnTownAt(float *at) {
    TownScopeIf own(TownOwnPlayer()); // (R3 S11 town: this copy's own player)
    if ((coop::LinkPlayer().joiner() && (coop::LinkPlayer() == coop::PlayerNum{2} || !Mutated("town_reads_slot1"))) && CurTown().visible && CurTown().body != nullptr) { // (R3 S11 town: any joiner's copy, its own body)
        CurTown().body->GetPosition(at);
    } else {
        Chara->GetPosition(at);
    }
}
} // namespace

// coop-herscreen: this copy's own player in the town (her body on her copy), for what this screen draws and hears by "near".
// Unlinked, the game's player. DC_COOP_MUTATE=herscreen_p1 (twin): the game's player (player 1) on every copy, as before.
void CoopTownOwnAt(float *at) {
    if (Linked() && !Mutated("herscreen_p1")) {
        OwnTownAt(at);
    } else {
        Chara->GetPosition(at);
    }
    at[3] = 1.0f;
}

// coop-herscreen: DC_COOP_TEST_FARPASS_TRACE=1, once a tick, each villager's pass in this copy's town draw (EdDrawBeyondRetailReach):
// "coop-farpass: villager N in the far pass|in the near pass on this copy, D from this copy's player, link tick T".
void CoopTownFarPassTrace(int i, bool far, float from) {
    static const bool on = TestEnvOn("DC_COOP_TEST_FARPASS_TRACE");
    COOP_LOCAL_FN(log) static long long  said[10] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    const long long   tick = NetplayLinkTick();

    if (on && i >= 0 && i < 10 && said[i] != tick) {
        said[i] = tick;
        std::fprintf(stderr, "coop-farpass: villager %d in the %s pass on this copy, %.0f from this copy's player, link tick %lld\n", i, far ? "far" : "near", from, tick);
    }
}

// coop-herscreen: a villager's footsteps are heard on a screen as retail hears them by its player: only the two villagers nearest
// that screen's own player, within retail's 150, in front of that screen's own camera (the sound listener). Retail chose them by
// player 1 (KeepNearVillagers' two nearest), so on her screen a villager walking beside her far from him was silent, and one by him
// was heard. Linked, the step lets every kept villager's foot clock run alike (FootSoundEnable 1, editloop3.cpp); each copy plays
// only its own two (CoopFootSoundHeard, snd.cpp's SndPlayFootSound). DC_COOP_TEST_FOOT_TRACE=1: "coop-foot: villager N's footstep
// heard|silent on this copy, D from this copy's player, link tick T". DC_COOP_MUTATE=herscreen_p1 (twin): by player 1, as before.
namespace {
struct FootHeard {
    int       villager = -1; // the villager stepping now (CoopTownFootHeardBegin), -1 outside one
    long long tick = -1;
    bool      heard[10] = {};
    float     from[10] = {};
};
FootHeard g_foot; // (this copy's own: what its speakers play, never the step's)
COOP_LOCAL(g_foot, "(this copy's own: what its speakers play, never the step's)");
} // namespace

void CoopTownFootHeardBegin(int villager) {
    g_foot.villager = -1;
    if (!CoopTownVillagersKeptAll() || villager < 0 || villager >= 10) {
        return;
    }
    const long long tick = NetplayLinkTick();

    if (tick != g_foot.tick) {
        g_foot.tick = tick;
        sceVu0FVECTOR own;
        int           nearest[2] = {-1, -1};
        float         best[2] = {150.0f, 150.0f};

        CoopTownOwnAt(own);
        for (int i = 0; i < 10; i++) {
            CNPCharacter &v = EdVillager[i];
            sceVu0FVECTOR at;

            g_foot.heard[i] = false;
            g_foot.from[i] = -1.0f;
            if (v.initialized == 0 || v.frame == nullptr || !v.near_camera) {
                continue;
            }
            v.GetPosition(at);
            at[3] = 1.0f;
            const float d = DistVector(own, at);
            const float ahead = (at[0] - dc::game::camera_pos[0]) * dc::game::camera_dir[0] + (at[1] - dc::game::camera_pos[1]) * dc::game::camera_dir[1] +
                                (at[2] - dc::game::camera_pos[2]) * dc::game::camera_dir[2];

            g_foot.from[i] = d;
            if (!(ahead > 0.0f)) {
                continue;
            }
            if (d < best[0]) {
                nearest[1] = nearest[0];
                best[1] = best[0];
                nearest[0] = i;
                best[0] = d;
            } else if (d < best[1]) {
                nearest[1] = i;
                best[1] = d;
            }
        }
        for (const int i : nearest) {
            if (i >= 0) {
                g_foot.heard[i] = true;
            }
        }
    }
    g_foot.villager = villager;
}

void CoopTownFootHeardEnd() {
    // v03pt2-g5 (Jep's playtest 2 #8: villagers posed differently on each split pane): DC_COOP_VILMO_TRACE=1, once a tick after the last
    // villager's step, each villager's motion and its time (motion_no:time) on this copy, for a test to compare copy by copy.
    if (static const bool trace = TestEnvOn("DC_COOP_VILMO_TRACE"); trace && g_foot.villager >= 0) {
        COOP_LOCAL_FN(log) static std::string line;
        if (g_foot.villager == 0) {
            line.clear();
        }
        // (the playing motion's own time: GetMotionParam's, as CCharacter::Step advances it; motion_type's own state stood at 10.000;
        // with its near_camera, its fade alpha and its place, x/z and facing)
        CNPCharacter &v = EdVillager[g_foot.villager];
        char          part[128];
        if (v.initialized != 0 && v.frame != nullptr && v.motion_no >= 0) {
            int             index = -1, set = 0;
            tagMOTION_TYPE *m = v.GetMotionParam(v.motion_no, &index, nullptr, nullptr, &set);
            float           at[4] = {};
            v.GetPosition(at);
            std::snprintf(part, sizeof part, " %d:%d:%.3f:n%d:a%.0f:%.2f,%.2f,%.3f", g_foot.villager, v.motion_no, m != nullptr ? m->state.time : -1.0f,
                          v.near_camera, v.ambient_offset[3], at[0], at[2], v.rotation.y);
        } else {
            std::snprintf(part, sizeof part, " %d:-9", g_foot.villager);
        }
        line += part;
        if (g_foot.villager == 9) {
            std::fprintf(stderr, "coop-vilmo: link tick %lld:%s\n", (long long) NetplayLinkTick(), line.c_str());
        }
    }
    g_foot.villager = -1;
}

// v03pt-steps (Jep 11-30, Jep's playtest 1 report 4: "i can hear footsteps as ruby in a house when shes running against a wall but not
// able to move"; retail does the same: CCharacter::Step plays a foot sound off its motion's frames, moving or not, and retail bugs get
// fixed): a foot sound is played only by a body that moved since its last one. SndPlayFootSound (snd.cpp's recipe) asks here for
// every character's foot sound alike (every player's body, the game's player, villagers): it gives no character, so by its place: a
// foot sound within kFootMoved (floor plane) of one played or held back here within kFootHeld is a body held in place (a walking
// body's next step falls metres on, a held one's on the very spot), silent. The step, its clock, foot_sound_wait and the motion stay
// retail's: only what this copy's speakers play hangs on it (local, wall-clock timed), so linked copies stay alike. DC_COOP_MUTATE=
// foot_unmoved (twin): every one played, as retail. DC_COOP_TEST_FOOT_TRACE=1: "coop-foot: a foot sound at (X Z), D from the nearest
// recent: played|silent, link tick T".
namespace {
constexpr float  kFootMoved = 0.5f;
constexpr double kFootHeld = 1.0; // seconds: a held body's steps come every quarter second or so
struct FootPlace {
    float  x = 0.0f, z = 0.0f;
    double at = -1.0e9;
};
FootPlace g_foot_places[32];
int       g_foot_next = 0;
COOP_LOCAL(g_foot_places, "(this copy's own: which foot sounds its speakers play, never the step's)");
COOP_LOCAL(g_foot_next, "(this copy's own: which foot sounds its speakers play, never the step's)");

bool FootMoved(const float *position) {
    static const bool trace = TestEnvOn("DC_COOP_TEST_FOOT_TRACE");
    const double      now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    FootPlace        *near = nullptr;
    float             best = 1.0e9f;

    for (FootPlace &p : g_foot_places) {
        const float dx = position[0] - p.x, dz = position[2] - p.z, d = std::sqrt(dx * dx + dz * dz);
        if (now - p.at <= kFootHeld && d < best) {
            best = d;
            near = &p;
        }
    }
    const bool moved = near == nullptr || best > kFootMoved || Mutated("foot_unmoved");

    if (near != nullptr && best <= kFootMoved) {
        near->at = now; // (held on the spot: the spot stays fresh while it is)
    } else {
        FootPlace &p = g_foot_places[g_foot_next];
        g_foot_next = (g_foot_next + 1) % static_cast<int>(sizeof g_foot_places / sizeof g_foot_places[0]);
        p.x = position[0];
        p.z = position[2];
        p.at = now;
    }
    if (trace) {
        std::fprintf(stderr, "coop-foot: a foot sound at (%.1f %.1f), %.2f from the nearest recent: %s, link tick %lld\n", position[0], position[2],
                     near != nullptr ? best : -1.0f, moved ? "played" : "silent", (long long) NetplayLinkTick());
    }
    return moved;
}
} // namespace

bool CoopFootSoundHeard(const float *position) {
    if (position != nullptr && !FootMoved(position)) {
        return false;
    }
    if (g_foot.villager < 0) {
        return true;
    }
    static const bool trace = TestEnvOn("DC_COOP_TEST_FOOT_TRACE");
    const bool        heard = g_foot.heard[g_foot.villager];

    if (trace) {
        std::fprintf(stderr, "coop-foot: villager %d's footstep %s on this copy, %.0f from this copy's player, link tick %lld\n", g_foot.villager,
                     heard ? "heard" : "silent", g_foot.from[g_foot.villager], (long long) NetplayLinkTick());
    }
    return heard;
}

// coop-drawwrite: around the drawing of the town's villagers (EdDrawCharacter), each villager past this copy's own detail distance
// of this copy's own player (but never nearer than retail's own 150) fades out on this screen alone: its alpha for the draw is the
// lesser of the step's and this copy's own fade, put back after. Nothing the step reads is left changed.
// DC_COOP_DETAIL_TRACE=1: once a tick, "coop-detail: villager ..." (what a test compares frame by frame).
// coop-wave2 (Jep 11-18 on talks local: the others "should still see the villager talk", cinematic-world-only: in the world): a villager in
// a talk stands (motion 0) in the world on every copy alike (CoopTalkStep), and its talking (retail's motion 3, which the talk's window
// set while a message showed) is posed for the draw alone: on a watcher's copy while the talk is open, on the talker's while its own
// window shows a message. The pose is set on a draw-only clock just before the villagers draw and their frames and motion state put back
// after (TalkPoseEnd), so nothing of it is world state or summed.
// v03pt2-g10 (Jep's playtest 2 #8, his screenshot alnet-talk-split.png: P1 talking to Alnet, her hands clasped on his pane while his
// choice was up, on P2's pane her talking gesture): that pose went by what each copy knew. A watcher's copy posed the talking motion for
// the whole talk, the talker's only while its own window showed the villager's words (retail's motion 0, standing, at a choice), and
// each on its own per-draw clock (a pane's frame rate, not the tick). Now the window's motion goes out as a command whenever it changes
// (kCmdTalkMotion) and the villager plays it in the world on every copy from that tick (CoopTalkStep), stepped as any motion is, so
// every copy shows the same motion and frame on the same tick, for any talker. Nothing is posed for the draw any more.
// DC_COOP_MUTATE=talk_motion_local (twin): the world stands and the talking is posed per copy, as before.
static bool TalkMotionLocal() {
    return Mutated("talk_motion_local");
}
static bool TalkLocalFor(int k);
int         CoopTalkVillager(int k);
namespace {
constexpr int kTalkMotion = 3; // retail's talking motion (EdTalkMode's SetMotion(3, 0) while a message shows)
struct FrameSaved {
    CFrame       *frame;
    unsigned char bytes[sizeof(sceVu0FMATRIX) * 3 + sizeof(sceVu0FVECTOR) * 3 + sizeof(int) * 4];
};
struct TalkPose {
    bool                    on = false;
    CNPCharacter           *villager = nullptr;
    tagMOTION_TYPE         *motion = nullptr;
    MOTION_STATE            state{};
    std::vector<FrameSaved> frames;
    float                   clock[coop::kMaxPlayers] = {};
    long long               talk[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
    long long               said[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
};
TalkPose g_talk_pose;

unsigned char *FramePoseBytes(CFrame *frame) {
    return reinterpret_cast<unsigned char *>(&frame->world);
}
constexpr std::size_t kFramePoseBytes = sizeof(FrameSaved::bytes);
static_assert(offsetof(CFrame, srt) + sizeof(int) - offsetof(CFrame, world) == kFramePoseBytes, "a frame's pose: world to srt");

void SaveFrames(CFrame *frame, std::vector<FrameSaved> &out) {
    for (; frame != nullptr; frame = frame->brother) {
        FrameSaved saved;

        saved.frame = frame;
        std::memcpy(saved.bytes, FramePoseBytes(frame), kFramePoseBytes);
        out.push_back(saved);
        SaveFrames(frame->child, out);
    }
}

// The talking villager of player k's talk, posed for this draw, when this screen shows it talking.
void TalkPoseBegin(int k) {
    const bool own = k == coop::ActorLocalIndex();

    if (!TalkMotionLocal() || !CoopTalkOn(k) || !TalkLocalFor(k) || (own && g_talk_own[k].villager_motion != kTalkMotion)) {
        return;
    }
    const int index = CoopTalkVillager(k);

    if (index < 0) {
        return;
    }
    CNPCharacter &v = EdVillager[index];
    int           at = -1, start = 0, end = 0, set = 0;

    if (v.initialized == 0 || v.frame == nullptr) {
        return;
    }
    tagMOTION_TYPE *motion = v.GetMotionParam(kTalkMotion, &at, &start, &end, &set);

    if (motion == nullptr || motion->motion_info == nullptr || at < 0) {
        return;
    }
    const MOTION_INFO &info = motion->motion_info[at];
    const float        span = (float) (info.end - info.start);
    TalkPose          &pose = g_talk_pose;

    if (pose.talk[k] != g_talks[k].tick) {
        pose.talk[k] = g_talks[k].tick;
        pose.clock[k] = 0.0f;
    }
    pose.clock[k] += info.speed > 0.0f ? info.speed : 1.0f;
    if (span > 1.0f) {
        pose.clock[k] = std::fmod(pose.clock[k], span - 1.0f);
    }
    pose.on = true;
    pose.villager = &v;
    pose.motion = motion;
    pose.state = motion->state;
    pose.frames.clear();
    SaveFrames(v.frame, pose.frames);

    MOTION_STATE &state = motion->state;

    state.motion_no = at;
    state.playing_no = at;
    state.blending = 0;
    state.time = (float) info.start + pose.clock[k];
    SetMotionEX(v.frame, motion, motion->motion_info, &state, motion->frame_info);
    if (pose.said[k] != g_talks[k].tick) {
        pose.said[k] = g_talks[k].tick;
        std::fprintf(stderr, "coop-talk: villager %d drawn talking for player %d's talk on player %d's copy (%s; its world motion %d), link tick %lld\n", index,
                     k + 1, coop::LinkPlayer().n(), own ? "its own window's message" : "a watcher's draw", v.motion_no, (long long) NetplayLinkTick());
    }
    // Test hook (DC_COOP_TALK_POSE_TRACE=1): each posed draw, the pose's motion frame, how far its frames' local matrices moved from the
    // world's pose (the largest element), and the world's own motion and frame.
    if (static const bool trace = TestEnvOn("DC_COOP_TALK_POSE_TRACE"); trace) {
        float moved = 0.0f;

        for (const FrameSaved &saved : pose.frames) {
            const float *was = reinterpret_cast<const float *>(saved.bytes + sizeof(sceVu0FMATRIX) * 2); // (local: after world and inverse)
            const float *now = &saved.frame->local[0][0];

            for (int e = 0; e < 16; e++) {
                moved = std::max(moved, std::fabs(now[e] - was[e]));
            }
        }
        std::fprintf(stderr, "coop-talk: pose: villager %d posed at motion frame %.2f, its frames moved %.4f from the world's pose (world motion %d at %.2f) on player %d's copy, link tick %lld\n",
                     index, state.time, moved, v.motion_no, pose.state.time, coop::LinkPlayer().n(), (long long) NetplayLinkTick());
    }
}

void TalkPoseEnd() {
    TalkPose &pose = g_talk_pose;

    if (!pose.on) {
        return;
    }
    for (const FrameSaved &saved : pose.frames) {
        std::memcpy(FramePoseBytes(saved.frame), saved.bytes, kFramePoseBytes);
    }
    pose.motion->state = pose.state;
    pose.on = false;
}
} // namespace

namespace {
bool InGeorama(int mode); // (below)

// v03pt2-g10 (G5's report, difference 1; Jep's log "p1's walk frame drew villager N's shadow without its body (alpha 0 ...)"): retail's
// shadow pass (EdDrawCharacters, edit.cpp) draws a villager's shadow by its draw mask alone, while its body draws only with an alpha above 0
// (CNPCharacter::CheckDraw): a villager fading in after a load (its alpha up from 0 by its step) or faded out on one screen by that screen's
// own detail distance (VillagerDrawFade) left its shadow on the ground with no one above it. Now, for the draw alone, a villager whose body
// this screen does not draw has no shadow frame (CCharacter::DrawShadow draws none), put back after (CoopTownVillagerDrawEnd).
// DC_COOP_MUTATE=villager_shadow_alone (twin): by the mask alone, as before.
struct ShadowHidden {
    CNPCharacter *npc;
    CFrame       *frame;
};
std::vector<ShadowHidden> g_shadow_hidden; // (this copy's own, the draw's alone: put back after it)
COOP_LOCAL(g_shadow_hidden, "(this copy's own, the draw's alone: put back after it)");

void ShadowsWithBodies(CNPCharacter *npcs, int count) {
    g_shadow_hidden.clear();
    if (npcs == nullptr || Mutated("villager_shadow_alone")) {
        return;
    }
    for (int i = 0; i < count; i++) {
        CNPCharacter &v = npcs[i];

        if (v.initialized != 0 && v.frame != nullptr && v.shadow_frame != nullptr && v.CheckDraw() == 0) {
            g_shadow_hidden.push_back({&v, v.shadow_frame});
            v.shadow_frame = nullptr;
        }
    }
}

void ShadowsBack() {
    for (const ShadowHidden &hidden : g_shadow_hidden) {
        hidden.npc->shadow_frame = hidden.frame;
    }
    g_shadow_hidden.clear();
}

void VillagerDrawFade(CNPCharacter *npcs, int count);
} // namespace

void CoopTownVillagerDrawBegin(CNPCharacter *npcs, int count) {
    VillagerDrawFade(npcs, count);
    ShadowsWithBodies(npcs, count); // (after this screen's fade: by the alpha this screen draws)
}

namespace {
void VillagerDrawFade(CNPCharacter *npcs, int count) {
    VillagerFade &f = g_villager_fade;

    if (npcs == EdVillager) { // coop-wave2: one talk's villager posed a draw (the first talk with one; two talks with one villager share it)
        for (int k = 0; k < coop::kMaxPlayers && !g_talk_pose.on; k++) {
            TalkPoseBegin(k);
        }
        // v03pt2-g10 test hook (DC_COOP_TEST_TALK_MOTION_TRACE=1): the first draw of each link tick, each talk's villager as this copy draws it:
        // "coop-talkmo: player K's talk villager V drawn motion M time T on player P's copy, link tick X" (the pose's when one is set).
        if (static const bool trace = TestEnvOn("DC_COOP_TEST_TALK_MOTION_TRACE"); trace) {
            COOP_LOCAL_FN(log) static long long said = -1;
            const long long  tick = NetplayLinkTick();

            for (int k = 0; k < coop::kMaxPlayers && said != tick; k++) {
                const int index = CoopTalkOn(k) ? CoopTalkVillager(k) : -1;

                if (index < 0 || EdVillager[index].initialized == 0 || EdVillager[index].frame == nullptr) {
                    continue;
                }
                CNPCharacter   &v = EdVillager[index];
                const bool      posed = g_talk_pose.on && g_talk_pose.villager == &v;
                int             at = -1, set = 0;
                tagMOTION_TYPE *m = posed ? g_talk_pose.motion : v.motion_no >= 0 ? v.GetMotionParam(v.motion_no, &at, nullptr, nullptr, &set) : nullptr;

                std::fprintf(stderr, "coop-talkmo: player %d's talk villager %d drawn motion %d time %.3f on player %d's copy, link tick %lld\n", k + 1, index,
                             posed ? kTalkMotion : v.motion_no, m != nullptr ? m->state.time : -1.0f, coop::LinkPlayer().n(), tick);
            }
            said = tick;
        }
    }
    f.swapped = false;
    if (npcs != EdVillager || count > 10 || EdInteriorFlag != 0 || !CoopTownVillagersKeptAll()) {
        return;
    }
    static const bool trace = TestEnvOn("DC_COOP_DETAIL_TRACE");
    const float       detail = dc::platform::ConfigDetailDistance();
    const float       keep = std::max(150.0f, detail);
    const long long   tick = NetplayLinkTick();
    const bool        step = tick != f.stepped;
    sceVu0FVECTOR     own;

    f.stepped = tick;
    OwnTownAt(own);
    for (int i = 0; i < count; i++) {
        CNPCharacter &v = npcs[i];

        if (v.initialized == 0 || v.frame == nullptr) {
            f.seen[i] = false;
            continue;
        }
        sceVu0FVECTOR at;

        v.GetPosition(at);
        const float dist = std::sqrt((at[0] - own[0]) * (at[0] - own[0]) + (at[1] - own[1]) * (at[1] - own[1]) + (at[2] - own[2]) * (at[2] - own[2]));
        const float target = dist < keep ? 128.0f : 0.0f;

        if (!f.seen[i]) {
            f.alpha[i] = target;
            f.seen[i] = true;
        } else if (step) {
            const float by = (float) std::max(v.alpha_step, 8);

            f.alpha[i] = target > f.alpha[i] ? std::min(target, f.alpha[i] + by) : std::max(target, f.alpha[i] - by);
        }
        f.shared[i] = v.ambient_offset[3];
        v.ambient_offset[3] = std::min(f.shared[i], f.alpha[i]);
        if (trace && step) {
            int             index = -1;
            int             set = 0;
            tagMOTION_TYPE *motion = v.motion_no >= 0 ? v.GetMotionParam(v.motion_no, &index, nullptr, nullptr, &set) : nullptr;

            sceVu0FVECTOR p1;
            sceVu0FVECTOR p2 = {0.0f, 0.0f, 0.0f, 1.0f};
            const TownWalker &pair = TownOf(TownBesidePlayer()); // (R3 S11 town: the trace's other player, the pair partner's body; the nightly's LINT)
            const bool    her = pair.visible && pair.body != nullptr;

            Chara->GetPosition(p1);
            if (her) {
                pair.body->GetPosition(p2);
            }
            p1[3] = 1.0f;
            p2[3] = 1.0f;
            at[3] = 1.0f;
            std::fprintf(stderr,
                         "coop-detail: villager %d %s on this copy (alpha %.0f, the step's %.0f), %.0f from this copy's player (detail %s%.0f), %.0f from player 1 and "
                         "%.0f from player 2, motion %d time %.3f, link tick %lld\n",
                         i, v.ambient_offset[3] > 0.0f ? "drawn" : "hidden", v.ambient_offset[3], f.shared[i], dist, std::isinf(detail) ? "all, " : "",
                         std::isinf(detail) ? 0.0f : detail, DistVector(p1, at), her ? DistVector(p2, at) : -1.0f, v.motion_no,
                         motion != nullptr ? motion->state.time : -1.0f, tick);
        }
    }
    f.swapped = true;
}
} // namespace

namespace dc::game {
int Draw3DVisualMeshState(CVisualVu1 *visual, unsigned *why, bool ensure); // port/src/game/visualvu1.cpp (coop-villagerinvis)
} // namespace dc::game

namespace {
// coop-villagerinvis test hook (DC_COOP_TEST_VILLAGER_MESH=1): once every 60 link ticks, after the villagers' draw, each villager's
// models (its frames' blocks) and how many of them hold a mesh built from the model the block names, each first made ready as its
// draw makes it (Draw3DEnsureVisual: the rebuild runs only in a draw, and a villager out of view is not drawn):
// "coop-villagers: villager N 'name' meshes B of M on player P's copy (a missing one's state S; alpha A, near N, drawn D), link tick T".
// B < M is a villager drawn without (part of) a body; S is the first such model's Draw3DVisualMeshState bits (visualvu1.cpp).
void CountMeshes(CFrame *frame, int &models, int &built, unsigned &why) {
    for (; frame != nullptr; frame = frame->brother) {
        if (auto *vu1 = dynamic_cast<CFrameVu1 *>(frame); vu1 != nullptr) {
            unsigned  bits = 0;
            const int state = dc::game::Draw3DVisualMeshState(vu1->visual, &bits, true);

            models += state >= 0 ? 1 : 0;
            built += state > 0 ? 1 : 0;
            if (state == 0 && why == ~0u) {
                why = bits;
            }
        }
        CountMeshes(frame->child, models, built, why);
    }
}

void VillagerMeshTrace() {
    static const bool on = TestEnvOn("DC_COOP_TEST_VILLAGER_MESH");
    COOP_LOCAL_FN(log) static long long  said = -1;
    const long long   tick = NetplayLinkTick();

    if (!on || EdInteriorFlag != 0 || tick == said || tick % 60 != 0) {
        return;
    }
    said = tick;
    for (int i = 0; i < 10; i++) {
        CNPCharacter &v = EdVillager[i];

        if (v.initialized == 0 || v.frame == nullptr) {
            continue;
        }
        int  models = 0, built = 0;
        char name[sizeof EdVillagerInfo[i].name + 1] = {};

        std::memcpy(name, EdVillagerInfo[i].name, sizeof EdVillagerInfo[i].name);
        unsigned why = ~0u;

        CountMeshes(v.frame, models, built, why);
        std::fprintf(stderr,
                     "coop-villagers: villager %d '%s' meshes %d of %d on player %d's copy (a missing one's state %#x; alpha %.0f, near %d, drawn %d), "
                     "link tick %lld\n",
                     i, name, built, models, coop::LinkPlayer().n(), why == ~0u ? 0u : why, v.ambient_offset[3], (int) v.near_camera, v.CheckDraw(),
                     tick);
    }
}
} // namespace

void CoopTownVillagerDrew(CNPCharacter *npcs, int i, int what) {
    VillagerFade &f = g_villager_fade;
    if (npcs == EdVillager && i >= 0 && i < 10 && (what == 1 || npcs[i].shadow_frame != nullptr)) { // (v03pt2-g10: a shadow with no frame draws nothing)
        (what == 1 ? f.models : f.shadows)[i]++;
    }
}

void CoopTownVillagerDrawEnd(CNPCharacter *npcs, int count) {
    VillagerFade &f = g_villager_fade;

    ShadowsBack(); // v03pt2-g10

    // coop-georamashadow test hook (DC_COOP_TEST_VILLAGER_DRAWS=1): every 15th villagers' draw, what this screen drew of each villager on show:
    // "coop-villagers: pN's <georama|walk> frame drew villager I model M shadow S, ..., link tick T".
    if (static const bool count_on = TestEnvOn("DC_COOP_TEST_VILLAGER_DRAWS"); count_on && npcs == EdVillager) {
        COOP_LOCAL_FN(log) static int draws = 0;
        if (++draws % 15 == 1) {
            std::string said;
            for (int i = 0; i < count && i < 10; i++) {
                if (npcs[i].initialized != 0 && npcs[i].draw_enabled != 0) {
                    said += " villager " + std::to_string(i) + " model " + std::to_string(f.models[i]) + " shadow " + std::to_string(f.shadows[i]) + ",";
                }
            }
            std::fprintf(stderr, "coop-villagers: p%d's %s frame drew%s link tick %lld\n", coop::LinkPlayer().n(), InGeorama(GameMode) ? "georama" : "walk",
                         said.c_str(), (long long) NetplayLinkTick());
        }
    }
    // coop-georamashadow (the developer's playtest 3, not reproduced here: in her Georama the villagers' shadows alone): any frame of this copy that
    // drew a villager's shadow without its body says so, once a villager a minute, with what decides each (CNPCharacter::CheckDraw: the
    // alpha drawn, the town's own and this screen's fade; DrawShadow: near_camera), so the next playtest's log names the cause.
    COOP_LOCAL_FN(log) static long long alone_said[10] = {-1 << 30, -1 << 30, -1 << 30, -1 << 30, -1 << 30, -1 << 30, -1 << 30, -1 << 30, -1 << 30, -1 << 30};
    for (int i = 0; i < count && i < 10 && npcs == EdVillager; i++) {
        const long long tick = NetplayLinkTick();

        if (f.shadows[i] > 0 && f.models[i] == 0 && tick - alone_said[i] >= 3600) {
            alone_said[i] = tick;
            std::fprintf(stderr,
                         "coop-villagers: p%d's %s frame drew villager %d's shadow without its body (alpha %.0f: the town's %.0f, this screen's %.0f; "
                         "near %d, step %d, frame %d), link tick %lld\n",
                         coop::LinkPlayer().n(), InGeorama(GameMode) ? "georama" : "walk", i, npcs[i].ambient_offset[3], f.swapped ? f.shared[i] : npcs[i].ambient_offset[3],
                         f.swapped ? f.alpha[i] : -1.0f, (int) npcs[i].near_camera, npcs[i].alpha_step, npcs[i].frame != nullptr ? 1 : 0, tick);
        }
    }
    std::fill(std::begin(f.models), std::end(f.models), 0);
    std::fill(std::begin(f.shadows), std::end(f.shadows), 0);

    TalkPoseEnd(); // coop-wave2
    if (npcs == EdVillager) {
        VillagerMeshTrace(); // coop-villagerinvis
    }
    if (!f.swapped || npcs != EdVillager) {
        return;
    }
    for (int i = 0; i < count; i++) {
        if (npcs[i].initialized != 0 && npcs[i].frame != nullptr) {
            npcs[i].ambient_offset[3] = f.shared[i];
        }
    }
    f.swapped = false;
}

// coop-villagerinvis (the developer's rc4 playtest 11-18: after a load, player 2 saw Macho invisible, his shadow drawn): a villager's model is read
// from its pack into the town's read buffer (EdLoadVillager: LoadFile2(read_buffer), the next villager's read over it), which the state
// set leaves out; its mesh records are built at the load, and a state set's villager block names its model by print. A copy that joins
// by the host's state set rebuilds a block whose model it has not built itself only from a model it keeps (the ones its own load built,
// visualvu1.cpp's KeptModel). Its own load had drawn other villagers than the host's town: EditInit's EdCreateVillagerTable shuffles the
// town's people with rand(), and her join-as-load ran it with her own random state. A villager only the host had stayed without a mesh:
// body never drawn, shadow (EdDrawCharacters' shadow pass) drawn. Here every villager the town holds now is read from this copy's own
// game data (its pack by the name the state set carries, EdVillagerInfo[i].name: EdVillager[i].resource_name is empty after a load),
// once a pack, and its models found by print (Draw3DEnsureVisual, after KeptModel and the scene's packs).
// DC_COOP_MUTATE=villager_models_off (twin): none read, as before.
namespace {
struct VillagerPack {
    std::string                                   path;
    std::vector<u_long128>                        data;
    std::vector<std::pair<std::uint32_t, unsigned *>> models; // (print, start) of every place a model could start
};
std::vector<VillagerPack> g_villager_packs;
COOP_LOCAL(g_villager_packs, "this copy's villager model packs found for drawing (presentation cache)");
int                       g_villager_model_finds = 0;
COOP_LOCAL(g_villager_model_finds, "this copy's villager model packs found for drawing (presentation cache)");
} // namespace

namespace dc::game {
std::uint32_t Draw3DModelPrint(const unsigned int *data); // port/src/game/visualvu1.cpp (coop-joinatla)
} // namespace dc::game

unsigned int *CoopTownVillagerModel(std::uint32_t print) {
    if (print == 0 || Mutated("villager_models_off")) {
        return nullptr;
    }
    char directory[64] = {};

    GetEditDataDir(directory);
    for (int i = 0; i < 10; i++) {
        const CNPCharacter &v = EdVillager[i];
        char                name[sizeof EdVillagerInfo[i].name + 1] = {};

        std::memcpy(name, EdVillagerInfo[i].name, sizeof EdVillagerInfo[i].name);
        if (v.initialized == 0 || name[0] == 0) {
            continue;
        }
        const std::string path = std::string(directory) + "chara/" + name + ".chr";

        if (std::any_of(g_villager_packs.begin(), g_villager_packs.end(), [&](const VillagerPack &p) { return p.path == path; })) {
            continue;
        }
        if (g_villager_packs.size() >= 32) { // (a town has ten at most; the oldest reads go)
            g_villager_packs.erase(g_villager_packs.begin());
        }
        VillagerPack        &pack = g_villager_packs.emplace_back();
        const std::uintmax_t size = dc::data::DataFileSize(path);

        pack.path = path;
        if (size == 0 || size > (32u << 20)) {
            std::fprintf(stderr, "coop-villagers: villager %d's pack %s is not in this copy's game data\n", i, path.c_str());
            continue;
        }
        // (LoadFile2 reads whole sectors: room past the file's end.)
        pack.data.resize((std::size_t) (size / sizeof(u_long128)) + 4096 / sizeof(u_long128) + 1);

        char at_path[96];
        int  read = 0;

        std::snprintf(at_path, sizeof at_path, "%s", path.c_str());
        if (LoadFile2(at_path, pack.data.data(), &read, 0) == 0 || read <= 0) {
            pack.data.clear();
            continue;
        }
        unsigned *const   words = reinterpret_cast<unsigned *>(pack.data.data());
        const std::size_t count = (std::size_t) read / 4;

        for (std::size_t at = 0; at + sizeof(MDT_HEADER) / 4 <= count; at += 4) {
            const MDT_HEADER *header = reinterpret_cast<const MDT_HEADER *>(words + at);

            if (header->size >= sizeof(MDT_HEADER) && header->size / 4 <= count - at) {
                pack.models.emplace_back(dc::game::Draw3DModelPrint(words + at), words + at);
            }
        }
        std::fprintf(stderr, "coop-villagers: villager %d's pack %s read from this copy's game data (%d bytes, %zu places a model could start)\n", i,
                     path.c_str(), read, pack.models.size());
    }
    for (const VillagerPack &pack : g_villager_packs) {
        for (const auto &[at_print, model] : pack.models) {
            if (at_print == print && dc::game::Draw3DModelPrint(model) == print) {
                if (g_villager_model_finds++ < 12) {
                    std::fprintf(stderr, "coop-villagers: model %08x found in %s (this copy's own read)\n", (unsigned) print, pack.path.c_str());
                }
                return model;
            }
        }
    }
    return nullptr;
}

// coop-villseed (test hook, DC_COOP_TEST_VILLAGER_LOAD_SEED=<n>): each mode's load on this copy starts from rand state n (called at the
// load's start, CoopAreaCardLoadStart: no rand is drawn before a town's EditInit shuffles its villagers, EdCreateVillagerTable).
// test_villagers' row needs the joiner's own load to have drawn other villagers than the host's town; by chance (each copy's own rand)
// about one run in fifteen both loads picked the same ones and the row had nothing to test (nightlies 11-25, 11-29). Its two copies
// now load from two seeds that pick different villagers.
void CoopTownVillagerLoadSeed() {
    if (static const int seed = TestEnvInt("DC_COOP_TEST_VILLAGER_LOAD_SEED", 0); seed != 0) {
        dc::game::PortRandSetState((unsigned int) seed);
        std::fprintf(stderr, "coop-villagers: test: this load starts from rand state %d\n", seed);
    }
}

CCameraFollow *CoopTownHerTalkCamera() {
    if (EdInteriorFlag != 0 || g_indoor.on || !g_talks[TalkSlotOf()].on || !g_town_cam.ready || g_town_cam.camera == nullptr) {
        return nullptr;
    }
    return g_town_cam.camera;
}

namespace {
bool          g_talk_view_set = false; // her copy: the view set to her camera around the talk's step
sceVu0FMATRIX g_talk_view_was;
sceVu0FVECTOR g_talk_eye_was;
COOP_LOCAL(g_talk_eye_was, "this copy's drawing: what it drew and how (presentation)");
} // namespace

void CoopTownHerTalkStepIn(CCamera *room) {
    HerTalkSwap(); // coop-talks2: her talk's state and window

    // She stands through it, breathing (as Toan through his talk), on both copies.
    CurTown().body->SetMotion(0, 0);
    CurTown().body->SetVelocity(CVector3_f_(0.0f, 0.0f, 0.0f));
    CurTown().body->Step();
    CurTown().body->ShadowStep();
    CurTown().body->ClothStep(0);

    if (EdExchangeInfo.player != nullptr) {
        sceVu0FVECTOR toan;

        EdExchangeInfo.player->GetPosition(toan);
        g_room_event.toan_far = std::max(g_room_event.toan_far, std::hypot(toan[0] - g_room_event.toan_from[0], toan[2] - g_room_event.toan_from[2]));
    }

    FeedRoomEventPad();
    RoomEventStepIn();

    // Test hook (DC_COOP_TEST_HERTALK_CURSOR=1; coop-pt1106-batch, w-indoor-hertalk): her talk's choice cursor sound once, on
    // its first step, as the talk's choice menu plays it on her Up or Down (DialogNpcStep's ComMenuSePlay), under the step's
    // sound owner: the fixture's talk has no choice menu of its own.
    COOP_LOCAL_FN(test) static bool cursor_played = false;

    // Her copy lays the window out where her screen shows the villager and her (the talk step reads the view).
    g_talk_view_set = false;
    if (HerCopy() && g_town_cam.ready && g_town_cam.camera != nullptr && room != nullptr && !Mutated("hertalk_shown")) {
        sceVu0FMATRIX view;
        sceVu0FVECTOR eye;

        room->GetCameraMatrix(g_talk_view_was);
        room->GetPos(g_talk_eye_was);
        g_town_cam.camera->GetCameraMatrix(view);
        g_town_cam.camera->GetPos(eye);
        MGSetViewMatrix(view, eye);
        g_talk_view_set = true;
    }
}

void CoopTownHerTalkStepOut() {
    if (CCameraFollow *camera = CoopTownHerTalkCamera(); camera != nullptr) { // coop-pt1109b: retail's TalkCamera Step(1), on hers
        camera->Step(1);
        if (COOP_LOCAL_FN(log) static long long said_for = -1; said_for != g_room_event.talk_tick && NetplayLinkTick() >= g_room_event.talk_tick + 30) { // (once a talk, as the camera has moved in: x-town-talk's line)
            sceVu0FVECTOR eye;

            camera->GetPos(eye);
            said_for = g_room_event.talk_tick;
            std::fprintf(stderr, "coop-town: her outdoor talk camera is %.0f from her at link tick %lld\n", DistVector(eye, CurTown().pos), (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
    }
    RoomEventStepOut();
    if (g_talk_view_set) {
        MGSetViewMatrix(g_talk_view_was, g_talk_eye_was);
        g_talk_view_set = false;
    }
    HerTalkSwap(); // coop-talks2: his talk's state and window back
}

// coop-talks2 (Jep, 2026-10-29, on "his talks and scripted events wait through hers": "do it"): her talk has its own talk
// state and message window beside the room's (his), so both talk at once, and his scripted events run through hers. Her
// Cross at a villager starts it beside his walk, talk or menu (not over his script: the room has one script engine): the
// talk set up and its talk script run at once in her state (StartIn, edit_in's EdEventInit, StartOut), her body the script's
// main character and her pad and bag the game's for it. A talk script that runs on in steps is not hers beside the room.
void CoopTownHerTalkStartIn() {
    g_room_event.main = EdEventInfo.main_character;
    g_room_event.anime = EdEventInfo.main_texture_animation;
    g_room_event.anime_count = EdEventInfo.main_texture_animation_count;

    // Her window afresh: the room's window as it is (its message file and texture), closed for a talk's first message.
    HerTalkStateFresh();
    HerTalkSwap();
    EdTalkWindowReset();
    TalkWindowRate(EditMes1, Talker()); // coop-wave2: her own Message Speed (the live window is hers till StartOut)

    if (EdTalkModeInit(&EdVillager[g_room_event.villager], -1) == 0) {
        std::fprintf(stderr, "worlds: player %d's talk with villager %d: the game would not set it up\n", Talker(), g_room_event.villager);
    }

    EdEventInfo.main_character = CurTown().body;
    EdEventInfo.main_texture_animation = CurTown().anime;
    EdEventInfo.main_texture_animation_count = 64;
    RoomEventStepIn(); // (her game pad as her Cross left it, CoopTownHerRoomEvent)
}

void CoopTownHerTalkStartOut(bool talks, int runs) {
    RoomEventStepOut();
    EdEventInfo.main_character = g_room_event.main;
    EdEventInfo.main_texture_animation = g_room_event.anime;
    EdEventInfo.main_texture_animation_count = g_room_event.anime_count;
    HerTalkSwap();

    if (!talks) {
        std::fprintf(stderr, "worlds: player %d's talk with villager %d did not start (its talk script %s)\n", Talker(), g_room_event.villager,
                     runs != 0 ? "runs on in steps: not hers beside the room, cleared" : "went no further");
        std::fflush(stderr);
        g_room_event.villager = -1;
        return;
    }

    g_room_event.on = true;
    g_room_event.event = 0x100;
    g_room_event.tick = NetplayLinkTick();
    g_room_event.frames_hidden = 0;
    g_room_event.talk_frames_hidden = 0;
    g_room_event.motions_said = 0;
    CoopTownHerTalkBegin();
}

bool CoopTownHerTalkPending() {
    return g_room_event.villager >= 0 && !g_room_event.on;
}

// coop-talks2 twin DC_COOP_MUTATE=talks_one: his talk waits for hers (his walk sets none up), as coop-hertalk had it.
bool CoopTownHisTalkWaits() {
    // (R3 S7b item 4: any other talker's talk, players 2-6, not player 2's alone)
    if (!Mutated("talks_one")) {
        return false;
    }
    for (int p = 2; p <= coop::kMaxPlayers; p++) {
        TalkerFor talker(p);

        if (CoopTownHerTalkOn()) {
            return true;
        }
    }
    return false;
}

// Test hook (DC_COOP_TEST_HERTALK_SHOP=N, x-town-hershop): a plain talk's end as a keeper's: retail's shop result, shop N (no fixture has a keeper's talk at hand).
// opt8 test hook (DC_COOP_TEST_HERTALK_EVENT=N, x-town-hertalk-villagers -Event): her plain talk's end as one whose choice runs event N (retail's
// result 4): no fixture's villager has such a talk at hand.
int CoopTownTestTalkEvent(int result, int *event_no) {
    COOP_TEST_SWITCH(int, event, TestEnvInt("DC_COOP_TEST_HERTALK_EVENT", 0));

    if (event <= 0 || result != 1) {
        return result;
    }
    *event_no = event;
    std::fprintf(stderr, "coop-town: test: the talk ends as one whose choice runs event %d\n", event);
    return 4;
}

int CoopTownTestTalkShop(int result) {
    COOP_TEST_SWITCH(int, shop, TestEnvInt("DC_COOP_TEST_HERTALK_SHOP", 0));

    if (shop <= 0 || result != 1) {
        return result;
    }
    EdSetShopNo(shop);
    std::fprintf(stderr, "coop-town: test: the talk ends as a keeper's, shop %d\n", shop);
    return 2;
}

void CoopTownHerTalkEnd(int result, int event_no) {
    if (!CoopTownHerTalkOn()) {
        return;
    }
    result = CoopTownTestTalkShop(result);
    if (EdInteriorFlag != 0 && g_town_cam.camera != nullptr) { // opt8 (w-indoor -FollowCam's line)
        std::fprintf(stderr, "coop-talk: player 2's room camera through her talk: turned %.4f\n", std::remainder(g_town_cam.camera->GetAngle() - g_room_event.cam_angle_from, 6.2831853f));
    }
    std::fprintf(stderr, "worlds: through her talk Toan walked up to %.1f from where he stood as it began\n", g_room_event.toan_far);
    if (g_room_event.talk_frames_hidden > 0) {
        std::fprintf(stderr, "coop-town: her talk's window drawn out of sight on his copy for %d frames\n", g_room_event.talk_frames_hidden);
    }
    result = CoopTownTestTalkEvent(result, &event_no);
    // coop-p1parts (Jep 11-08): a keeper's talk of hers ends in her own shop, as his (retail's result: 2 a shop, 3 the other kind; shop no set by the talk on every copy).
    const bool shop = result == 2 || result == 3;
    const bool opens = shop && CoopTownShopOpensFor(Talker(), result == 2 ? ED_MENU_SHOP : ED_MENU_UNK_4); // (coop-six5 N2: the talker's own shop)
    // opt8: retail's result 4 (the talk's choice runs its event, TalkMode's RunEvent): hers runs as her own event, through her own event's start
    // (CoopTownHerRoomEvent hands it on at the next free step: her body its main character, her camera, nothing of his stopped), when it is one
    // a player may start alone (CoopWorldsPartnerRoomEvent: no story, nobody taken anywhere). A story event from her talk is said and not run:
    // story events stay the game's player's (coop-worlds). DC_COOP_MUTATE=hertalk_event_dropped (twin): never run, as before.
    const bool event = result == 4 && event_no > 0;
    const bool runs = event && !Mutated("hertalk_event_dropped") && CoopWorldsPartnerRoomEvent(g_room_event.program, event_no);

    if (runs) {
        g_talks[TalkSlotOf()].event = event_no;
    }
    RoomEventOver(opens ? "talk ends (her shop opens)" : shop ? "talk ends (its shop is not opened for her)" : runs ? "talk ends (its event runs as hers)"
                  : event ? "talk ends (its event is not run for her)" : "talk ends");
}

// opt8 (Jep 11-09 night: one talk path for every player; review shared-state-review.md, class M): together, the game's player's
// talk no longer puts the town or the room into retail's talk mode, which every copy steps and which made each co-op rule
// around it a patch on "the town is in its talk mode for her too" (she walked through it, her clock and chests drawn back, its
// window drawn out of sight on her copy, its sounds kept off hers). On the tick a talk reaches retail's mode together (his
// Cross, a script's talk return, or a merge into his talk apart) it moves into his slot and the town or room walks: every
// talk then steps from its slot (CoopTalkStep) and draws from it (CoopTalkDrawBegin), whoever's it is. Apart a copy is one
// player and keeps retail's mode. DC_COOP_MUTATE=talk_town_mode (twin): his talk stays the town's mode, as before.
bool CoopTalkOn(int k) {
    return k >= 0 && k < coop::kMaxPlayers && g_talks[k].on;
}

bool CoopTalkAny() {
    for (const TalkSlot &slot : g_talks) {
        if (slot.on) {
            return true;
        }
    }
    return false;
}

// This copy's own player talks (its screen is on its talk: no clock, chests or villager names, as retail's talk mode).
bool CoopTalkLocal() {
    return CoopTalkOn(coop::ActorLocalIndex());
}

// The game's player (the resident) talks from its slot: its walk stands, its menu, pause and Georama do not open. Its walk (EdMoveChara) is also
// where its stick turns its town camera, so the camera holds through its talk as in retail's talk mode (x-town-talk-saved's check).
// DC_COOP_MUTATE=talk_walker_free (twin): the walk runs through the talk.
bool CoopTalkHoldsWalker() {
    // (coop-daytrans: and while it watches the time of day's scene, as retail's event mode holds it: CoopDayTransHolds)
    // (coop-roompickup: apart in a room, this copy's own player's room event goes on in their parked slot: its walk stands)
    return (g_talks[0].on && !Mutated("talk_walker_free")) || CoopDayTransHolds(0) ||
           (EdInteriorFlag != 0 && CoopWorldsPairApart() && CoopEventSlotsRoomParked(coop::OwnPlayer().slot_or(-1)));
}

// coop-daytrans: the villager player k's talk is with (its index in EdVillager), or -1: read from the talk's own slot.
int CoopTalkVillager(int k) {
    if (!CoopTalkOn(k) || EdTalkStateBytes() > (int) sizeof g_talks[k].state) {
        return -1;
    }
    TalkSwap(k);
    const CNPCharacter *talker = EdNowTalkChara();
    TalkSwap(k);
    return talker != nullptr && talker >= EdVillager && talker < EdVillager + 10 ? static_cast<int>(talker - EdVillager) : -1;
}


// Jep 11-09: talking (or a menu) is a pause state for its player; the world (the clock, the villagers' walk) holds only when
// every present player is in one.
// coop-daytrans2 (Jep 11-11): watching the time of day's scene is a pause state too: retail's event mode, which plays it for its one player,
// stands the clock and the villagers. Together the scene runs in a world slot with the town in its walk, so the clock and the villagers ran
// on under it. Now with every present player watching it (or in a talk or a menu beside it) the world holds, as retail's; with anyone free
// of a pause (fishing, an event of their own) it runs on. (The world slot is together's alone:
// apart a copy is one player and plays it as retail's event mode).
// coop-daycrash (the developer's rc4 playtest 11-18: "both players having that prompt open should have paused time"): a player in a question
// or a waiting box is in a pause state as in a menu: the story start's ready box (its initiator) and its question (each asked player
// while it is up on their screen), a door or gate call's question (asker and asked), the swap question, and a chest/gate/door prompt of
// their own. By player (k: index, player k + 1), every present player alike (design for six). DC_COOP_MUTATE=question_clock_runs (twin):
// none counts, as before (the town's clock and villagers ran on under a call both players had up).
// (who plays this town: the game's player, and every other player whose own town walker is shown in it: CoopTownPlayerPresent)
// townclock36 (G16 on coop-starleave, 12-01): players 3-6 were read off the floor's actor table (coop::ActorPresent: a floor body, none in
// town), so a player 3-6 free in town never counted: with every other present player in a pause state the clock, the villagers and the
// town stood under that player's walk. Now one rule for players 2-6: their own town walker, shown (the day's scene's and the events' rule).
// DC_COOP_MUTATE=clock_floor_table (twin): player 2's walker, players 3-6 off the floor's table, as before.
static bool TownPlayerPresent(int k) {
    if (Mutated("clock_floor_table")) {
        return k == 0 || (k == 1 ? TownOf(2).visible && TownOf(2).body != nullptr : coop::ActorPresent(k));
    }
    return CoopTownPlayerPresent(k);
}

static bool InQuestion(int k) {
    if (Mutated("question_clock_runs")) {
        return false;
    }
    return CoopWorldsQuestionHolds(k) || coop::UsePromptOpen(coop::PlayerFromWire(k + 1)); // (a use prompt of its own: kept for every player, coop_useprompt; A3: no longer players 1-2 alone)
}

// swapfix2 (Jep 11-29, the v0.3 blocker: test_arrivals' her-hello row OUT OF SYNC at 120-180 since swapfix, the save's town clock 0x1D0 apart by
// the ticks his ready box stood up): a copy alone in a place records its ticks from the place's tick 0 for a joiner's catch-up (every copy apart,
// with the game's catch-up on), and the lone town's question hold above asks this copy's own box. His copy held his clock under his arrival's
// ready box (ticks 0-63, and the town's first frame before tick 0); her replay of those ticks, no box of his there, ran hers. The hold is the
// recording's word: every copy offers its own hold to the recording once a step, on the recording's first tick and at each change (a word of
// it, kWhatClockHeld, on the step's own tick, as the arrival's release); the copy that records keeps its word, a replay takes the recording's
// (the catch-up applies it on its tick), and with a word for the place's recording or replay the hold is that word, the same on both copies;
// with none (no catch-up) the copy's own hold, as before. On the place's first frames before tick 0, which every copy taking the checkpoint
// steps from it before there is a tick to record on, no copy's own box holds it. No read of this copy's role: the word is data.
// DC_COOP_MUTATE=apart_clock_unrecorded (twin): this copy's own box on every tick, as swapfix had it.
namespace {
struct ApartClockRecord {
    int       starts = -1; // the recording or replay this is for (NetplayCatchupStarts)
    long long tick = -1;   // the link tick its hold was offered on (once a step: every read of the step the same)
    int       word = -1;   // the recording's word: 1 held, 0 runs, -1 none (the copy's own hold)
    int       pending = -1;      // boxclock: the recorder's change, recorded on its read's tick, in force from the next (-1 none)
    long long pending_tick = -1; // the link tick it was recorded on
    long long taken_tick = -1;   // boxclock: the link tick this copy's state set was taken on (CoopTownClockWordTake), -1 none
};
ApartClockRecord g_apart_clock;
COOP_LOCAL(g_apart_clock, "the lone town clock's hold as this place's catch-up recording or replay says it (each copy's own machinery)");
} // namespace

// (a new recording or replay starts over: no word from its tick 0 till its first)
static void ApartClockRecordFor() {
    if (g_apart_clock.starts != NetplayCatchupStarts()) {
        g_apart_clock = ApartClockRecord{};
        g_apart_clock.starts = NetplayCatchupStarts();
    }
}

static bool ApartClockQuestionHeld(bool own) {
    if (Mutated("apart_clock_unrecorded")) {
        return own;
    }
    // boxclock: in a merge's lockstep from its catch-up's J, the worlds still apart (NetplayStepsAlike off the recorded ticks), the hold is
    // read from the stepped player's state, alike on every copy: it is that. (The joiner's catch-up stays due past its replay's end, so
    // NetplayCatchupBeforeTick0 said "the place's first frames" there on the joiner alone: test_stayermenu's chooser row, her clock ran
    // at J+1 while his held, OUT OF SYNC at 60.)
    if (NetplayLinkUp() && !NetplayCatchupTicks() && NetplayStepsAlike() && !Mutated("clock_alike_as_tick0")) {
        return own;
    }
    if (NetplayCatchupBeforeTick0()) {
        return false;
    }
    if (!NetplayCatchupTicks()) { // (no recording or replay of this place's ticks going: the copy's own; a word of an old one never holds it)
        return own;
    }
    ApartClockRecordFor();
    const long long tick = NetplayLinkTick();

    if (g_apart_clock.tick != tick) {
        g_apart_clock.tick = tick;
        // boxclock (Jep 11-29: test_wheel's ring-held-at-her-return row OUT OF SYNC at 60): a change is recorded on the step's own tick (a tick
        // back of the link tick it reads) and in force at once on the recorder, which a replay from before it has in time. But on the read
        // just after the recorder's state set was taken (his ring shut there) that tick is before the set's, and the change is not in the set:
        // a join by it had it a tick late. There the change is recorded on the read's own tick and holds from the next read on every copy, the
        // recorder's too, as a recorded command applies as its tick starts. DC_COOP_MUTATE=clock_word_now (twin): at once there too, as before.
        if (g_apart_clock.pending >= 0 && tick > g_apart_clock.pending_tick) {
            g_apart_clock.word = g_apart_clock.pending;
            g_apart_clock.pending = -1;
        }
        const int  want = own ? 1 : 0;
        const bool now = g_apart_clock.word < 0 || g_apart_clock.taken_tick != tick || Mutated("clock_word_now");

        // (recorded only on the copy that records)
        if (now && g_apart_clock.pending < 0 && want != g_apart_clock.word && CoopWorldsRecordClockHeld(own, std::max<long long>(0, tick - 1))) {
            g_apart_clock.word = want;
        } else if (!now && want != (g_apart_clock.pending >= 0 ? g_apart_clock.pending : g_apart_clock.word) && CoopWorldsRecordClockHeld(own, tick)) {
            g_apart_clock.pending = want;
            g_apart_clock.pending_tick = tick;
        }
    }
    return g_apart_clock.word >= 0 ? g_apart_clock.word != 0 : own;
}

// swapfix2: the recording's word on the lone town clock's hold (kWhatClockHeld), on its tick, for this copy's replay of it
void CoopTownClockHeldRecorded(bool held) {
    ApartClockRecordFor(); // (its tick 0's word comes before the tick's first read)
    g_apart_clock.word = held ? 1 : 0;
    g_apart_clock.pending = -1;
}

// boxclock: apart, this copy's own player's number (coop_eventslots' OwnNo apart: its role's, 1 unconfigured)
static int ApartOwnNo() {
    return NetplayConfigured() ? coop::OwnPlayer().n() : 1;
}

// boxclock (Jep 11-29, v0.4): apart, the player whose state this copy steps now. In a merge's lockstep from its catch-up's J, the worlds still
// apart till it places (NetplayStepsAlike off the recorded ticks), every copy steps the game pad's player's (NetplayGamePadPlayer: agreed on
// every copy); on a catch-up's recorded ticks the recorder steps its own player and a replay holds by the recording's word
// (ApartClockQuestionHeld), so its own player is the recorder's; otherwise (the link down, or a copy apart from its group) its own. Before,
// the apart rule asked this copy's own number on every tick.
static int ApartSteppedPlayer() {
    if (NetplayLinkUp() && !NetplayCatchupTicks() && NetplayStepsAlike() && !Mutated("apart_clock_own_player")) {
        const int pad = NetplayGamePadPlayer();

        return pad >= 1 && pad <= coop::kMaxPlayers ? pad : ApartOwnNo();
    }
    return ApartOwnNo();
}

// boxclock: player's (1 up) co-op-only box: a co-op menu of theirs (the full or town menu, the in-game lobby's hold: PlayerInMenu's bits, the
// step's on every copy) or a town ring of theirs (TownRingOpenFor), the same for players 1-6.
static bool InCoopBox(int player) {
    return coop::PlayerInMenu(player) || coop::TownRingOpenFor(coop::PlayerFromWire(player));
}

// boxclock (Jep 11-29: test_stayermenu's chooser row, her copy's first replayed tick after his state set ran the clock his chooser held: OUT OF
// SYNC at 60): a join by the host's state set replays from the set's tick, and its recording's word (g_apart_clock, each copy's own machinery)
// came only with the changes after it, a tick late. The set carries the recording's word as it was taken; the taker's replay holds by it from
// its first tick. DC_COOP_MUTATE=clock_word_skipped (twin): not carried, as before.
namespace {
std::int32_t g_clock_word_set = -1;
COOP_CARRIED(g_clock_word_set, "clock word", "the lone town clock's recording word as the set was taken (CoopTownClockWordTake), put by CoopTownClockWordApply");
} // namespace

unsigned char *CoopTownClockWordBytes(std::size_t *size) {
    *size = sizeof g_clock_word_set;
    return reinterpret_cast<unsigned char *>(&g_clock_word_set);
}

// clockword (Jep 12-25, soak seed 20261225014: a player whose friend comes back as a new copy counts as together till the set is taken, so the
// town clock's first apart read is of the step right after the take): that read recorded his menu's hold a tick back, after the set and not in
// it, and she had it a step late: the save's town clock a tick apart, OUT OF SYNC at 60. With no word yet the recorder says its own hold here, as
// the read will ask it, so the set carries it. What changes between here and the read goes as any change on a take's tick (pending).
// DC_COOP_MUTATE=clock_word_unset (twin): none said, as before.
static void ApartClockWordBeforeTake() {
    if (mode != GAME_MODE_EDIT || !NetplayCatchupTicks() || Mutated("clock_word_unset") || Mutated("apart_clock_unrecorded")) {
        return;
    }
    ApartClockRecordFor();
    if (g_apart_clock.word >= 0 || g_apart_clock.pending >= 0) {
        return;
    }
    const int  own = ApartOwnNo();
    const bool held = CoopDayTransHoldsPlayer(own) || (!Mutated("apart_question_clock_runs") && InQuestion(0)) || (!Mutated("apart_boxes_clock_runs") && InCoopBox(own));

    if (CoopWorldsRecordClockHeld(held, std::max<long long>(0, NetplayLinkTick() - 1))) { // (only the copy that records)
        g_apart_clock.word = held ? 1 : 0;
    }
}

void CoopTownClockWordTake(bool ticks) {
    if (ticks) {
        ApartClockWordBeforeTake();
    }
    g_apart_clock.taken_tick = NetplayLinkTick(); // (its next read's change holds from the read after: ApartClockQuestionHeld)
    // (a change recorded but not yet in force is the word the taker's replay reads from: it is recorded before the set's tick)
    g_clock_word_set = ticks && g_apart_clock.starts == NetplayCatchupStarts() && !Mutated("clock_word_skipped")
                           ? (g_apart_clock.pending >= 0 ? g_apart_clock.pending : g_apart_clock.word)
                           : -1;
}

void CoopTownClockWordApply(bool applied) {
    if (!applied || g_clock_word_set < 0 || Mutated("clock_word_skipped")) {
        return;
    }
    CoopTownClockHeldRecorded(g_clock_word_set != 0);
    std::fprintf(stderr, "coop-talk: the state set carries the recording's town clock word: %s\n", g_clock_word_set != 0 ? "held" : "running");
}

bool CoopTalkWorldHeld() {

    // coop-joinload: not together (apart, or alone after every other copy's Leave) under a world slot's scene begun together, this copy's
    // own watcher holds it, as retail's event mode holds the world for one (before, the clock ran under it once alone: x-town-daytrans-drop,
    // 11-12, "held 31 of 351 ticks; the clock 2.5000 -> 2.6776"). Talks apart are retail's own talk mode, as before.
    // swapfix (Jep's v0.3 playtest 11-28: P2 alone in town apart, his trade's question up on her screen, and the time of day changed under it,
    // its scene drawn over her question): apart, this zone's players (this copy's own) by the same rule as together's below: a question or a
    // prompt of theirs holds the clock, as retail's menu (ED_MODE_MENU) stands its clock for its one player. Only the time of
    // day's own scene did, so a co-op box (the trade's question or waiting box, a call's, a ready box, a use prompt) left the clock running
    // with retail's mode still the walk. DC_COOP_MUTATE=apart_question_clock_runs (twin): the scene alone, as before.
    // boxclock (Jep 11-29, v0.4): apart by the player this copy steps (ApartSteppedPlayer), not its own number, and every pause state of
    // theirs: the time of day's scene, a question or prompt, and a co-op-only box (a co-op menu, the in-game lobby's hold: PlayerInMenu; a
    // town ring: TownRingOpenFor), as retail's menus (ED_MODE_MENU) stand the clock and no period's change starts under them. All of it is the
    // copy's own hold, which on a catch-up's ticks is the recording's word (kWhatClockHeld: ApartClockQuestionHeld), so a replay of another
    // player's place holds by that player's boxes, never its own (swapfix's lesson: test_stayermenu's save chooser counted here put the merge
    // OUT OF SYNC at 60 before the word; the scene's watch was this copy's own number too, CoopDayTransHolds(0)). Before, a co-op box apart
    // left the clock running under it and the period's change (its scene) came over it. DC_COOP_MUTATE=apart_boxes_clock_runs (twin): no co-op
    // box counts apart, as before.
    if (!Linked() || CoopWorldsSteppedApart()) {
        const int  stepped = ApartSteppedPlayer();
        const bool watching = CoopDayTransHoldsPlayer(stepped);
        // (a question apart is its copy's own box, port 0: it counts on the ticks this copy's own player is stepped, not in a merge's alike lockstep,
        // where another copy steps the same ticks without it)
        const bool asked = !Mutated("apart_question_clock_runs") && stepped == ApartOwnNo() && !(NetplayLinkUp() && !NetplayCatchupTicks() && NetplayStepsAlike()) &&
                           InQuestion(0);
        const bool boxed = !Mutated("apart_boxes_clock_runs") && InCoopBox(stepped);

        if (Mutated("apart_clock_own_player")) { // (twin of the stepped player: the scene by this copy's own number, outside the word, as before)
            if (CoopDayTransHolds(0)) {
                return true;
            }
            return ApartClockQuestionHeld(asked || boxed);
        }
        const bool held = ApartClockQuestionHeld(watching || asked || boxed);

        // (the rule's terms, said as they change: whose state, how it is stepped, which term holds, the recording's word)
        if (COOP_LOCAL_FN(log) static long long said = -1; said != (((long long) stepped << 8) | (NetplayLinkUp() << 7) | (NetplayCatchupTicks() << 6) | (NetplayStepsAlike() << 5) |
                                                   (boxed << 4) | (watching << 3) | (asked << 2) | (held << 1))) {
            said = ((long long) stepped << 8) | (NetplayLinkUp() << 7) | (NetplayCatchupTicks() << 6) | (NetplayStepsAlike() << 5) | (boxed << 4) | (watching << 3) |
                   (asked << 2) | (held << 1);
            std::fprintf(stderr, "coop-talk: apart clock by player %d (link %d, recorded ticks %d, alike %d): box %d scene %d question %d -> %s (word %d) at link tick %lld\n",
                         stepped, (int) NetplayLinkUp(), (int) NetplayCatchupTicks(), (int) NetplayStepsAlike(), (int) boxed, (int) watching, (int) asked,
                         held ? "held" : "runs", g_apart_clock.word, (long long) NetplayLinkTick());
        }
        return held;
    }

    // coop-daycrash (the developer 11-18: in town, every player in a menu, a prompt, a question, a ready box or a call stops the time of day, so its change
    // and scene never come under them; the villagers and the water go on): the clock holds with every present player in any pause state, menus
    // and questions alone too (before, every player in a menu alone left this false: coop-pt1108c put the clock back after the step instead
    // (EveryoneInMenus, two players), after the step had already crossed a period and asked for its change). DC_COOP_MUTATE=menus_alone_clock_runs
    // (twin): every player in a menu or a question alone is not held, as before.
    bool any = false;

    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (!TownPlayerPresent(k)) {
            continue;
        }
        const bool watching = CoopDayTransHolds(k);
        const bool asked = InQuestion(k);
        // (boxclock: a co-op-only box of theirs, their ring too, as a menu; DC_COOP_MUTATE=apart_boxes_clock_runs (twin): their menu alone, as before)
        const bool boxed = Mutated("apart_boxes_clock_runs") ? coop::PlayerInMenu(k + 1) : InCoopBox(k + 1);

        if (!g_talks[k].on && !boxed && !watching && !asked) {
            return false;
        }
        any = any || g_talks[k].on || watching || (Mutated("menus_alone_clock_runs") ? false : boxed || asked);
    }
    return any;
}

// coop-townpause (Jep's 11-21 playtest: "When P1 and P2 have the menu open in town, it doesn't pause the villagers from walking around. It looks like
// the clock stops though"): player k (0 up) is in a menu of theirs in the town: their menu (Triangle, a town menu: PlayerInMenu), their own pause
// or town menu (CoopTownWalkerPaused) or their element ring (a menu of theirs, coop-townrings). Every copy alike: the menu bits and the walkers'
// pauses are the step's (coop-menuclock's audit 11-20: lockstep).
static bool InMenuState(int k) {
    return coop::PlayerInMenu(k + 1) || CoopTownWalkerPaused(k + 1) || coop::ElementRingOpen(coop::PlayerFromWire(k + 1));
}

// coop-daycrash (the developer 11-18): the town's villagers stand only while every present player talks or watches the time of day's scene (retail's
// talk and event modes stand them for their one player); a player in a prompt or a question leaves them walking, as the water. Before,
// the clock's rule held them (every player in a talk or a menu, opt8). DC_COOP_MUTATE=menus_hold_villagers (twin): the clock's rule, as before.
// coop-townpause (Jep 11-21): and a menu: retail's menu in town (editloop's ED_MODE_MENU) runs the menu alone, neither MainMode (the villagers'
// walk, EdMoveVillager) nor MainEditMode, so the town stands under it. With every present player in a talk, the scene or a menu the villagers
// stand; one player out of all of these and they walk, on the tick that player's state changes (every copy alike). One player in a menu
// alone: the world runs on for the others, as before. DC_COOP_MUTATE=menus_villagers_walk (twin): a menu does not count, as before.
static bool VillagersStand() {
    if (Mutated("menus_hold_villagers")) {
        return CoopTalkWorldHeld();
    }

    if (!Linked() || CoopWorldsSteppedApart()) {
        return CoopDayTransHolds(0);
    }
    bool any = false;

    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (!TownPlayerPresent(k)) {
            continue;
        }
        const bool still = g_talks[k].on || CoopDayTransHolds(k) || (!Mutated("menus_villagers_walk") && InMenuState(k));

        if (!still) {
            return false;
        }
        any = true;
    }
    return any;
}

// coop-townpause (Jep 11-21): retail's menu in town steps no part of the town: MainEditMode (the water, the wind, the map parts' motions and the
// map's object animations, the clock) and MainMode (the walkers, the villagers) are both left out (editloop's ED_MODE_MENU). Together, a
// player's menu leaves the town in its walk (coop-stage4 4b), which steps them all for whoever walks on. With every present player in the
// town in a menu (InMenuState) the walk's MainEditMode holds those as retail's menu does (the clock already stands: CoopTalkWorldHeld); the
// first player out of their menu and they step again, that tick. Only linked and together: apart each copy is its own player's game,
// retail's menu mode. Players elsewhere (other zones) are not present (AreaPlayerPresent) and do not count.
// DC_COOP_MUTATE=menus_world_runs (twin): they step on, as before.
// coop-roompause (Jep 11-21: "menu, everyone in this area: everything stands"): a room the same, by this one rule. Retail's room under its
// menu (edit_in's EditInLoop, ED_IN_MODE_MENU_INIT/MENU) plays no object animation, steps no water and no villager (MENU_INIT holds each on
// its frame; MENU steps none). Together both menus are local and the room stays in its walk, which stepped all three under the players'
// menus. Now with every player in the room (on this side of its door: TownPartnerShown; players 3 up by the actor table) in a menu, the
// room's walk holds them; the first one out and they step again, that tick. The same twin (menus_world_runs) turns town and room off.
static long long g_world_still_ticks = 0; // (the test's trace: the town's or room's ticks held)
COOP_LOCAL(g_world_still_ticks, "this copy's log lines");

// Player k (0 up) plays this area: the town's walkers outdoors; indoors those on the room's side of its door (her body as her last step
// left it: asked at the room's tick start, before its first step puts her away for her own step to show her again).
// townclock36: indoors every player's own walker on this side of the door (it was the pair partner's for index 1 and players 3-6 by the
// floor's table, whichever side they stood on). (Twin clock_floor_table: as before.)
static bool AreaPlayerPresent(int k) {
    if (Mutated("clock_floor_table")) {
        return EdInteriorFlag == 0 || k != 1 ? TownPlayerPresent(k) : coop::TownPartnerShown(nullptr, nullptr) && TownOf(2).body != nullptr;
    }
    if (EdInteriorFlag == 0 || k == 0) {
        return TownPlayerPresent(k);
    }
    return TownPlayerPresent(k) && TownBodyIndoor(coop::PlayerSlot(k + 1));
}

// Whether every player in this area is in a menu (two or more of them) with the area in its walk: the one decision for town and room.
static bool AreaAllInMenus(bool walks) {
    if (!Linked() || CoopWorldsSteppedApart() || !walks) {
        return false;
    }
    int here = 0;

    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (!AreaPlayerPresent(k)) {
            continue;
        }
        if (!InMenuState(k)) {
            return false;
        }
        here++;
    }
    return here >= 2;
}

// (room_mode: indoors the room's mode this tick, edit_in's own; outdoors unused)
static bool AreaWalks(int room_mode) {
    return EdInteriorFlag == 0 ? ::GameMode == ED_MODE_WALK : room_mode == 0; // ED_IN_MODE_WALK
}

bool CoopTownWorldStill() {
    return !Mutated("menus_world_runs") && AreaAllInMenus(AreaWalks(CoopTownIndoorMode()));
}

// Once a tick (the town's MainEditMode; the room's tick start, room_mode its mode): whether the area's world steps hold this tick (and the
// trace's count, and its line as it changes).
bool CoopTownWorldStillStep(int room_mode) {
    COOP_LOCAL_FN(log) static bool was = false;
    const bool  still = !Mutated("menus_world_runs") && AreaAllInMenus(AreaWalks(room_mode));

    g_world_still_ticks += still ? 1 : 0;
    if (still != was) {
        was = still;
        char in[32] = "";
        int  at = 0;

        for (int k = 0; k < coop::kMaxPlayers; k++) { // (who is in a menu now: the trace's players still in one as the area steps again)
            if (AreaPlayerPresent(k) && InMenuState(k)) {
                at += std::snprintf(in + at, sizeof in - at, "%sP%d", at > 0 ? " " : "", k + 1); // (coop-seat3r2: P<n>, read alike at any --seat)
            }
        }
        std::fprintf(stderr, "coop-town: the %s %s (every player in a menu) at link tick %lld, players in a menu: %s\n", EdInteriorFlag != 0 ? "room" : "town",
                     still ? "stands" : "steps again", (long long) NetplayLinkTick(), at > 0 ? in : "none");
    }
    return still;
}

// coop-roompause's test trace (DC_COOP_DEBUG, indoors, together): each tick, after the room's step, a fingerprint of the room's villagers
// (places and motion times) and of its object animations: the first tick each changes after standing 30 or more, and every 60 ticks how
// many ticks each changed on, labelled by the rule's own reading (every player in the room in a menu, twin or not) or free.
void CoopTownRoomStillTrace(int room_mode, const OBJ_ANIME_SEQ *anime, int anime_count) {
    struct Still {
        double    was = 0.0;
        long long from = -1;
        int       changed = 0;
    };
    COOP_LOCAL_FN(log) static Still villagers;
    COOP_LOCAL_FN(log) static Still anims;
    COOP_LOCAL_FN(log) static int   ticks = 0;
    COOP_LOCAL_FN(log) static int   menus_ticks = 0;

    if (!CoopDebug() || EdInteriorFlag == 0 || !Linked() || CoopWorldsPairApart()) {
        return;
    }
    double vil = 0.0;
    double anim = 0.0;
    int    drawn = 0;

    for (int i = 0; i < 10; i++) {
        if (EdVillager[i].initialized == 0) {
            continue;
        }
        float at[4] = {};

        EdVillager[i].GetPosition(at);
        vil += (i + 1) * (double) at[0] + (i + 11) * (double) at[2] + (i + 21) * (double) EdVillager[i].motion_type.state.time;
        drawn += EdVillager[i].draw_enabled != 0 ? 1 : 0;
    }
    for (int i = 0; anime != nullptr && i < anime_count; i++) {
        anim += (i + 1) * ((double) anime[i].current[0] + 3.0 * anime[i].current[1] + 7.0 * anime[i].current[2]);
    }
    auto look = [](Still &st, double now, const char *what) {
        if (now != st.was || st.from < 0) {
            if (st.from >= 0 && NetplayLinkTick() - st.from >= 30) {
                std::fprintf(stderr, "coop-town: test: the room's %s move again at link tick %lld, after standing %lld ticks (held %lld ticks)\n", what,
                             (long long) NetplayLinkTick(), NetplayLinkTick() - st.from, g_world_still_ticks);
            }
            st.changed += st.from >= 0 ? 1 : 0;
            st.was = now;
            st.from = NetplayLinkTick();
        }
    };
    look(villagers, vil, "villagers");
    look(anims, anim, "object animations");
    menus_ticks += AreaAllInMenus(AreaWalks(room_mode)) ? 1 : 0;
    if (++ticks % 60 == 0) {
        std::fprintf(stderr, "coop-town: test: the room %s (%s): its villagers changed on %d ticks (%d drawn), its object animations (%d) on %d, at link tick %lld\n",
                     EdInteriorName, menus_ticks == 60 ? "every player in a menu" : menus_ticks == 0 ? "free" : "changing", villagers.changed, drawn, anime_count,
                     anims.changed, (long long) NetplayLinkTick());
        villagers.changed = 0;
        anims.changed = 0;
        menus_ticks = 0;
    }
}

long long CoopTownWorldStillTicks() {
    return g_world_still_ticks;
}

// Retail's live talk into slot k: its state and window to the slot, the live window closed for the next talk.
static void TalkTake(int k) {
    short *const villagers = dc::dialog::DialogNpcVillagerMessages(); // (coop-npctext: before the take moves an open page's window)

    TalkFresh(k);
    TalkSwap(k);
    EdTalkWindowReset();
    TalkSwap(k); // coop-wave2: the talk's window (now the slot's) at its talker's own Message Speed
    TalkWindowRate(EditMes1, k + 1);
    TalkSwap(k);
    g_talks[k].on = true;
    g_talks[k].tick = NetplayLinkTick();
    LiveWindowBackToVillagers(villagers);
}

// Once a tick, before the town's (editloop) or the room's (edit_in) mode switch, on every copy alike.
static void CarriedTalkBecomesHers(); // (below, coop-pt1109a)

static void DialogHooksOnce(); // coop-pt1111e (below, with the draws)
static void TestDialogMouse();

// coop-pt1111i: the tick after a split that made her talk the game's (TownPlacePlayerAtPartner), before the town's mode switch: the game camera,
// which the split's walk frame drew from at the talk's pose, takes the walking circle her camera had (retail's game camera through a talk), placed
// on it at once; retail's talk mode draws from its talk camera from here, and the talk's end cuts to this one.
static void SplitTalkCircleTick() {
    if (!g_split_talk.on) {
        return;
    }
    g_split_talk.on = false;
    if (EdInteriorFlag != 0 || Chara == nullptr) {
        return;
    }
    sceVu0FVECTOR at;

    Chara->GetPosition(at);
    MainCamera.FollowOn();
    MainCamera.SetFollow(at[0], at[1] + 14.0f, at[2]);
    MainCamera.SetDistance(g_split_talk.distance);
    MainCamera.SetHeight(g_split_talk.height);
    MainCamera.SetAngleSoon(g_split_talk.angle);
    MainCamera.Step(-1);
    std::fprintf(stderr, "coop-town: her talk goes on apart: the game camera walks on her circle, distance %.1f height %.1f (town mode %d)\n", MainCamera.distance,
                 MainCamera.height, (int) ::GameMode);
}

void CoopTalkIntoSlots() {
    GameBodyLoad(); // coop-p1body: the game's player's own member's body, loaded whatever the town's mode
    HostDoorStep(); // coop-p1door
    GameBodyEventTick();
    CoopTestDesyncKnock(); // (test hook DC_NETPLAY_TEST_DESYNC_AT, coop-jointick: the town's tick too)
    // coop-ownbody: retail's own talk mode (apart, or alone; a linked talk walks from its slot, GameBodyStep): no walk steps him, so
    // his body follows the talk's player here (twin talk_body_toan: Toan stands in, GameBodyToanNeeded)
    if (Enabled() && (EdInteriorFlag == 0 ? ::GameMode == ED_MODE_TALK : g_indoor.mode == 3) && !Mutated("talk_body_toan")) {
        float pos[4];
        int   member = -1;
        int   motion = -1;

        GameBodyEventStep(pos, &member, &motion);
    }
    SplitTalkCircleTick(); // coop-pt1111i (apart too)
    DialogHooksOnce(); // coop-pt1111e
    CoopTownMenuQuestShopTick();
    TestDialogMouse();
    if (!Linked() || CoopWorldsSteppedApart() || Mutated("talk_town_mode")) {
        return;
    }
    // A carried talk (her merge into her own talk apart, CoopTownSwapDeferred: her skin the game's player in retail's talk mode) goes into her
    // slot here as well, before retail's talk mode would step it together (CoopTownSwapDeferTick did it later in the tick).
    if (CoopTownSwapDeferred()) {
        if ((EdInteriorFlag == 0 ? ::GameMode == ED_MODE_TALK : g_indoor.mode == 3) && !Mutated("dialog_carried")) {
            CarriedTalkBecomesHers();
        }
        return;
    }
    const bool outdoors = EdInteriorFlag == 0;

    if (outdoors ? ::GameMode != ED_MODE_TALK : g_indoor.mode != 3) { // ED_IN_MODE_TALK
        return;
    }
    if (g_talks[0].on) { // (a second talk of the same player: cannot be, said)
        std::fprintf(stderr, "coop-talk: player 1's talk already runs in its slot; retail's talk mode left as it is\n");
        return;
    }
    CNPCharacter *villager = EdNowTalkChara();

    TalkTake(0);
    if (outdoors) {
        ::GameMode = ED_MODE_WALK;
    } else {
        EdInMenuToWalk(); // (the room's own mode, this file's mirror with it)
        g_indoor.mode = 0; // ED_IN_MODE_WALK
    }
    std::fprintf(stderr, "coop-talk: player 1's talk with villager %d runs from its slot at link tick %lld (%s walks)\n",
                 villager != nullptr ? (int) (villager - EdVillager) : -1, (long long) NetplayLinkTick(), outdoors ? "the town" : "the room");
    std::fflush(stderr);
}

// coop-pt1111e (x-talk-follow -Both): each talker's dialog framework session as it opens and ends in its talk's step (its own, swapped
// in with the slot), said with DC_COOP_DEBUG.
static void TalkDialogSaid(int k, bool was) {
    const bool now = dc::dialog::IsSessionActive();

    if (CoopDebug() && now != was) {
        std::fprintf(stderr, "coop-talk: player %d's dialog session %s at link tick %lld\n", k + 1, now ? "opens" : "ends", (long long) NetplayLinkTick());
    }
}

// One step of slot k's talk (the caller asks only for a slot that is on): retail's talk step for that player's body, its pad,
// bag and sounds, its camera. The game's player (k 0) is the resident: retail's TalkMode stand, its sounds on its copy. Player 2
// (the town's second walker today) through her step's pad, bag, sound owner and view (CoopTownHerTalkStepIn). Returns
// EdTalkMode's result, which the caller hands to CoopTalkOver.
static int TalkStepRun(int k, CCharacter *resident, CCamera *room, CCameraFollow *camera, int view_mode, int *choice) {
    // opt8: retail's TalkMode keeps every villager drawn whole through a talk outdoors (alpha_step_override 128, near_camera off: the talk
    // camera comes in close and would fade them), for whoever talks; on every copy alike, as TalkMode ran. DC_COOP_MUTATE=talk_look_off (twin).
    if (EdInteriorFlag == 0 && !Mutated("talk_look_off")) {
        for (int i = 0; i < 10; i++) {
            EdVillager[i].alpha_step_override = 128;
            EdVillager[i].near_camera = false;
        }
        if (COOP_LOCAL_FN(log) static long long said = -1; said != g_talks[k].tick) {
            said = g_talks[k].tick;
            std::fprintf(stderr, "coop-talk: player %d's talk keeps the villagers drawn whole (retail's TalkMode) at link tick %lld\n", k + 1, (long long) NetplayLinkTick());
        }
    }
    if (k != 0) {
        TalkerFor talker(k + 1); // (coop-six5 N2: its talker's record and body)
        CoopTownHerTalkStepIn(room);
        const bool dialog_was = dc::dialog::IsSessionActive();
        const int  result = EdTalkMode(CoopTownHerTalkBody(), CoopTownHerTalkCamera(), 0, choice);
        TalkDialogSaid(k, dialog_was);
        CoopTownHerTalkStepOut();
        return result;
    }

    TalkSwap(0);
    std::optional<coop::SoundOwner> sound;

    if (!Mutated("talk_sound_everyone")) {
        sound.emplace(1, true); // (the talk's choice sounds on its talker's copy alone)
    }
    // coop-pt1108c test hook (DC_COOP_TEST_HISTALK_CURSOR=1, x-town-stayermenu -TalkSound): his talk's choice cursor sound once, as
    // DC_COOP_TEST_HERTALK_CURSOR (the fixture's talk has no choice menu of its own), on every copy in the lockstep's step of it.
    resident->SetMotion(0, 0); // retail's talk stand (TalkMode, edit_in's talk mode)
    resident->SetVelocity(CVector3_f_(0.0f, 0.0f, 0.0f));
    resident->Step();
    resident->ShadowStep();
    resident->ClothStep(0);

    const bool dialog_was = dc::dialog::IsSessionActive();
    const int  result = EdTalkMode(resident, camera, view_mode, choice);
    TalkDialogSaid(0, dialog_was);

    sound.reset();
    TalkSwap(0);
    return result;
}

// coop-wave2 (localaudit 3.5, Jep-approved Wave 2: talks, questions and prompts each player's own): a talk in retail's own window runs
// its window, its pages and its answers on its talker's copy alone, from the talker's agreed pad as before; every other copy runs only
// the talk's world half (EdTalkWorldOnly: the two turning to each other, the talk camera and its view, the talker standing). When the
// window ends on the talker's copy, what it ended with goes out as one command (kCmdTalkEnd: retail's result, its choice, the shop it
// named, the villager's talk flags it set) and every copy ends the talk on that command's tick (EdTalkEnd, then the caller's result rule,
// as before). Nothing of the window is shared state any more: its text speed is the talker's own, its cursor and pages never part the
// copies, and the villager's talk flags (the save) and the shop reach the world only by the command, every copy on one tick. A talk in
// the dialog framework's window (a quest's choices, whose providers write the world as they are chosen) stays in the lockstep as
// before, till it hands back to retail's window ("Talk"). Apart, unlinked or in a catch-up's replay, as before.
// DC_COOP_MUTATE=talk_lockstep (twin): every copy steps every talk's window from the agreed pads, as before.
static bool TalkLocalFor(int k) {
    // (R1 step 6: "replaying alone" is a linked tick with no lockstep, a catch-up's S..J, on both copies alike (the sender's own talk goes by
    // its command too, as its taker's replay of it does, as QuestionLocal's already did): NetplayPartnerLinked by the schedule)
    if (!Linked() || CoopWorldsPairApart() || (NetplayLinkUp() && !NetplayPartnerLinked()) || NetplayTwinReplayLockstep() || Mutated("talk_lockstep") || EdTalkStateBytes() > (int) sizeof g_talks[k].state) {
        return false;
    }
    TalkSwap(k);
    const bool retail = EdTalkInRetailWindow();
    TalkSwap(k);
    return retail;
}

// The villager's talk flags in the save (SV_GRD_NPC's flags, retail's "asked" bit a choice sets) of slot k's talk.
static SV_GRD_NPC *TalkNpcRecord(int k) {
    if (SaveData == nullptr) {
        return nullptr;
    }
    TalkSwap(k);
    const int id = EdNowTalkCharaInfoID();
    TalkSwap(k);
    return id >= 0 ? SaveData->GetGrdNPCData(MapNo, id) : nullptr;
}

static void ApplyTalkEnd(int player, const NetCommand &command, std::int64_t tick) {
    const int slot = player - 1;

    if (slot < 0 || slot >= coop::kMaxPlayers || !g_talks[slot].on) {
        std::fprintf(stderr, "coop-talk: player %d's talk end at link tick %lld finds no talk of theirs: ignored\n", player, (long long) tick);
        return;
    }
    TalkSlot &talk = g_talks[slot];

    talk.end_due = true;
    talk.end_result = command.a & 0x0F;
    talk.end_npc_flags = command.a >> 4;
    talk.end_shop = (int) (std::int16_t) command.b;
    talk.end_choice = (int) (std::int32_t) command.c;
    std::fprintf(stderr, "coop-talk: player %d's talk end (result %d, choice %d, shop %d, talk flags %d) applies on player %d's copy at link tick %lld\n", player,
                 talk.end_result, talk.end_choice, talk.end_shop, talk.end_npc_flags, coop::LinkPlayer().n(), (long long) tick);
}

// v03pt2-g10: the talker's window asked its villager for another motion: every copy plays it from this tick (CoopTalkStep's stand).
static void ApplyTalkMotion(int player, const NetCommand &command, std::int64_t tick) {
    const int slot = player - 1;

    if (slot < 0 || slot >= coop::kMaxPlayers || !g_talks[slot].on) {
        std::fprintf(stderr, "coop-talk: player %d's talk motion %d at link tick %lld finds no talk of theirs: ignored\n", player, command.a, (long long) tick);
        return;
    }
    g_talks[slot].motion = command.a;
    g_talks[slot].motion_talk = g_talks[slot].tick;
    std::fprintf(stderr, "coop-talk: player %d's talk villager plays motion %d on player %d's copy from link tick %lld\n", player, command.a,
                 coop::LinkPlayer().n(), (long long) tick);
}

// Every copy, the end command's tick: what EdTalkMode's ending did on the talker's copy, on every copy, then its result to the caller.
static int TalkEndApplied(int k, CCamera *room, CCameraFollow *camera, int *choice) {
    TalkSlot                &talk = g_talks[k];
    std::optional<TalkerFor> talker; // (coop-six5 N2: its talker's record and body, players 2-6)

    if (k != 0) {
        talker.emplace(k + 1);
    }

    talk.end_due = false;
    g_talk_own[k] = TalkOwn{};
    if (SV_GRD_NPC *npc = TalkNpcRecord(k); npc != nullptr && talk.end_npc_flags != 0) {
        npc->flags |= talk.end_npc_flags;
    }
    if (k != 0) {
        CoopTownHerTalkStepIn(room);
        EdTalkEnd(CoopTownHerTalkCamera());
        CoopTownHerTalkStepOut();
    } else {
        TalkSwap(0);
        EdTalkEnd(camera);
        TalkSwap(0);
    }
    if (talk.end_result == 2 || talk.end_result == 3) {
        EdSetShopNo(talk.end_shop);
    }
    *choice = talk.end_choice;
    std::fprintf(stderr, "coop-talk: player %d's talk ends on every copy at link tick %lld (result %d, %lld ticks), its window run on its own copy\n", k + 1,
                 (long long) NetplayLinkTick(), talk.end_result, (long long) (NetplayLinkTick() - talk.tick));
    return talk.end_result;
}

// coop-wave2 (Jep 11-18: the quest-choice talks local too): a talk in the dialog framework's window (a quest's choices, whose providers
// write the world as they are chosen) steps on every copy as before, but takes no pad of any copy's own: its talker's copy sends each
// press (Up, Down, Cross, Circle, as DialogNpcStep reads them) as one command (kCmdDialogPick, choice -1, as a pointer's wheel or right
// button goes), which presses it on every copy on its tick (ApplyDialogPick). So the session's selection, pages and choices change only
// by commands. DC_COOP_MUTATE=dialog_pad_lockstep (twin): the agreed pad pressed on every copy, as before.
static int g_dialog_pad_slot = -1; // the slot whose framework talk steps now, linked together; -1 none (this copy's own, never state)
COOP_LOCAL(g_dialog_pad_slot, "the slot whose framework talk steps now, linked together; -1 none (this copy's own, never state)");

static bool DialogPick(int choice, int pad_down);
static bool DialogPad(int pad_down) {
    const int k = g_dialog_pad_slot;

    if (k < 0) {
        return false;
    }
    if (pad_down != 0 && k == coop::ActorLocalIndex()) {
        DialogPick(-1, pad_down);
        std::fprintf(stderr, "coop-talk: player %d's dialog press %04x on its own copy at link tick %lld: sent\n", k + 1, (unsigned) pad_down,
                     (long long) NetplayLinkTick());
    }
    return true;
}

int CoopTalkStep(int k, CCharacter *resident, CCamera *room, CCameraFollow *camera, int view_mode, int *choice) {
    if (ExitTalkHeld()) { // (coop-exittalk: every talk stands on a door mode but his door opening together; its twin: there too, as before)
        return 0;
    }
    if (!TalkLocalFor(k)) {
        if (g_talks[k].end_due) { // (an end command that came as the talk left retail's window: cannot be, said)
            g_talks[k].end_due = false;
            std::fprintf(stderr, "coop-talk: player %d's talk end came with the talk back in the lockstep: dropped\n", k + 1);
        }
        g_dialog_pad_slot = Linked() && !CoopWorldsPairApart() && !(NetplayLinkUp() && !NetplayPartnerLinked()) && !NetplayTwinReplayLockstep() && !Mutated("dialog_pad_lockstep") ? k : -1; // (R1 step 6)
        const int result = TalkStepRun(k, resident, room, camera, view_mode, choice);

        g_dialog_pad_slot = -1;
        return result;
    }
    if (g_talks[k].end_due) {
        return TalkEndApplied(k, room, camera, choice);
    }
    TalkOwn &own = g_talk_own[k];

    if (own.talk != g_talks[k].tick) {
        own = TalkOwn{};
        own.talk = g_talks[k].tick;
    }
    // coop-wave2: the villager plays in the world on every copy alike through a local talk (v03pt2-g10: the motion its talker's window
    // asked, from that command's tick; under the twin talk_motion_local it stands and its talking is drawn only, TalkPoseBegin).
    TalkSwap(k);
    CNPCharacter *const villager = EdNowTalkChara();
    // Test hook (DC_COOP_TEST_TALK_LINE=1, coop-npctext): each talk's first step in its slot, the villager's first line its window reads (the
    // messages it keeps to hand back, or its own: DialogNpcTalkLine), every copy alike.
    if (static const bool line = TestEnvOn("DC_COOP_TEST_TALK_LINE"); line) {
        if (COOP_LOCAL_FN(log) static long long said[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; said[k] != g_talks[k].tick) {
            said[k] = g_talks[k].tick;
            const int message = EdEventInfo.talk_select_prompt < 0 ? EdEventInfo.talk_messages[0] : EdEventInfo.talk_select_message;

            std::fprintf(stderr, "coop-talk: test: player %d's talk of link tick %lld reads its villager's line %d: %zu characters\n", k + 1,
                         (long long) g_talks[k].tick, message, dc::dialog::DialogNpcTalkLine(message).size());
        }
    }
    TalkSwap(k);
    const auto stand = [&] {
        if (villager == nullptr) {
            return;
        }
        if (TalkMotionLocal()) {
            villager->SetMotion(0, 0);
            return;
        }
        villager->SetMotion(g_talks[k].motion_talk == g_talks[k].tick ? g_talks[k].motion : 0, 0);
    };

    if (k != coop::ActorLocalIndex() || own.sent) {
        // Another player's talk, or this copy's own sent and waiting for its command's tick: the world half.
        EdTalkWorldOnly(true);
        TalkStepRun(k, resident, room, camera, view_mode, choice);
        EdTalkWorldOnly(false);
        stand();
        *choice = 0;
        if (COOP_LOCAL_FN(log) static long long said[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; said[k] != g_talks[k].tick && !own.sent) {
            said[k] = g_talks[k].tick;
            std::fprintf(stderr, "coop-talk: player %d's talk window runs on its own copy; player %d's copy steps its world half (link tick %lld)\n", k + 1,
                         coop::LinkPlayer().n(), (long long) NetplayLinkTick());
        }
        return 0;
    }
    // This copy's own talk: its window, from its player's agreed pad. What the window writes to the world is held back for the command.
    SV_GRD_NPC *const npc = TalkNpcRecord(k);
    const int         flags_before = npc != nullptr ? npc->flags : 0;
    const int         shop_before = EdGetShopNo();
    // coop-talkcam (the developer's rc4 playtest: "when you end a dialogue with an npc, the camera jumps for a single frame"): the window's end here
    // is not yet the talk's; its camera holds the talk's view till EdTalkEnd turns its follow on with the end command (TalkEndApplied).
    // The close's follow stepped that one frame toward the camera's old follow point, the next tick's world half put it back.
    // DC_COOP_MUTATE=talk_end_follow_early (twin): the window's close turns the follow on, as before.
    EdTalkEndDefer(!Mutated("talk_end_follow_early"));
    const int result = TalkStepRun(k, resident, room, camera, view_mode, choice);
    EdTalkEndDefer(false);

    if (villager != nullptr) { // coop-wave2: what the window asked of the villager reaches the world only by its command (v03pt2-g10)
        own.villager_motion = villager->motion_no;
        if (!TalkMotionLocal() && own.villager_motion != own.motion_sent && own.villager_motion >= 0 && own.villager_motion < 256) {
            NetCommand motion;

            motion.kind = kCmdTalkMotion;
            motion.a = (std::uint8_t) own.villager_motion;
            NetplayQueueCommand(motion);
            own.motion_sent = own.villager_motion;
        }
        stand();
    }
    if (npc != nullptr && npc->flags != flags_before) {
        own.npc_flags |= (npc->flags & ~flags_before) & 0x0F;
        npc->flags = flags_before;
    }
    if (result == 0) {
        return 0;
    }
    const int shop = EdGetShopNo();

    EdSetShopNo(shop_before);
    NetCommand command;

    command.kind = kCmdTalkEnd;
    command.a = (std::uint8_t) ((result & 0x0F) | own.npc_flags << 4);
    command.b = (std::uint16_t) shop;
    command.c = (std::uint32_t) *choice;
    NetplayQueueCommand(command);
    own.sent = true;
    *choice = 0;
    std::fprintf(stderr, "coop-talk: player %d's talk window ends on its own copy at link tick %lld (result %d): its end sent\n", k + 1,
                 (long long) NetplayLinkTick(), result);
    return 0;
}

// Slot k's talk ended with result (EdTalkMode's). For the game's player retail's result rule is the caller's (2 its shop, 3 the
// other one, 4 its event): returns result. Player 2's ends through CoopTownHerTalkEnd (her own shop); 0 returned.
int CoopTalkOver(int k, int result, int choice) {
    if (k != 0) {
        TalkerFor talker(k + 1); // (coop-six5 N2)
        CoopTownHerTalkEnd(result, choice);
        return 0;
    }
    result = CoopTownTestTalkShop(result);
    g_talks[0].on = false;
    std::fprintf(stderr, "coop-talk: player 1's talk ends (result %d, choice %d) at link tick %lld, %lld ticks\n", result, choice, (long long) NetplayLinkTick(),
                 (long long) (NetplayLinkTick() - g_talks[0].tick));
    std::fflush(stderr);
    return result;
}

// opt8: each slot's window drawn on every copy (it steps as it draws, so every copy must), shown on its own player's copy
// alone, out of sight on the others. Replaces coop-mayorhouse's and coop-hertalk's two hides for the two players.
// DC_COOP_MUTATE=talk_shown (twin): shown on every copy (hertalk_shown: player 2's alone, the older twin).
namespace {
gfx::TextureHandle g_slot_hidden = gfx::kNullTexture;
COOP_LOCAL(g_slot_hidden, "this copy's textures (presentation)");
gfx::TextureHandle g_slot_previous = gfx::kNullTexture;
COOP_LOCAL(g_slot_previous, "this copy's textures (presentation)");
int                g_slot_hidden_frames[coop::kMaxPlayers] = {};
COOP_LOCAL(g_slot_hidden_frames, "this copy's drawing: what it drew and how (presentation)");
long long          g_slot_rect_said[coop::kMaxPlayers] = {-1, -1, -1, -1, -1, -1};
COOP_LOCAL(g_slot_rect_said, "this copy's log lines");

bool HideDraw() {
    if (g_slot_hidden == gfx::kNullTexture) {
        g_slot_hidden = gfx::CreateRenderTarget(640, 480, true);
    }
    g_slot_previous = gfx::CurrentRenderTarget();
    gfx::SetRenderTarget(g_slot_hidden);
    return true;
}
} // namespace

// coop-pt1111e (coordinator 11-11: the pointer in a framework window must not part the copies): the window's selection is every
// copy's (the session steps on every copy from the agreed pads), and the dialog's pointer moved it on its own copy alone as it
// hovered, so the copies confirmed two choices. Now a hover is the viewer's own hand (dialog's DialogNpcHoverDraw, on the window
// the viewer's own talk draws) and a click (its choice and the buttons it stands for: Cross, Circle, the wheel's Up and Down) is
// a command (kCmdDialogPick) every copy applies on its tick (the pointer's own presses reach GamePad on its copy alone, past the
// agreed pads). DC_COOP_MUTATE=dialog_hover_shared (twin): no hooks, the hover the selection and the click a local press.
static int g_drawing_slot = -1; // the slot whose window draws now (CoopTalkDrawBegin to End), -1 none
COOP_LOCAL(g_drawing_slot, "this copy's drawing: what it drew and how (presentation)");

static bool DialogPick(int choice, int pad_down) {
    NetCommand command;

    command.kind = kCmdDialogPick;
    command.b = (std::uint16_t) (choice + 1);
    command.c = (std::uint32_t) pad_down;
    NetplayQueueCommand(command);
    return true;
}

static bool DialogWithOwn(void (*fn)(void *), void *ctx) {
    const int own = coop::ActorLocalIndex();

    if (!Linked() || CoopWorldsSteppedApart() || own < 0 || own >= coop::kMaxPlayers || !g_talks[own].on) {
        return false; // (the open conversation is this copy's own: apart, or not yet in a slot)
    }
    TalkSwap(own);
    fn(ctx);
    TalkSwap(own);
    return true;
}

static bool DialogOwns() {
    if (g_drawing_slot >= 0) {
        return g_drawing_slot == coop::ActorLocalIndex();
    }
    return !Linked() || CoopWorldsSteppedApart() || coop::ActorLocalIndex() == 0;
}

static void ApplyDialogPick(int player, const NetCommand &command, std::int64_t tick) {
    const int  slot = player - 1;
    const int  choice = (int) command.b - 1;
    const bool slotted = slot >= 0 && slot < coop::kMaxPlayers && g_talks[slot].on;

    if (slotted) {
        TalkSwap(slot);
    }
    const bool taken = choice < 0 || dc::dialog::SelectChoice(choice);
    const bool session_was = dc::dialog::IsSessionActive(); // coop-wave2: a press may end the session here, outside the talk's step
    // (Jep 12-31: a quest's choice acts as it is picked, so in its talker's bag, as the talk's step has it (RoomEventStepIn): outside it the
    // mayor's supplies another player asked for went into player 1's bag. DC_COOP_MUTATE=dialog_pick_bag (twin): player 1's, as before.)
    const bool bag_in = !Mutated("dialog_pick_bag") && MenuSwapBag(player);
    {
        SoundOwner sound(player, true); // (its cursor and confirm sounds on its clicker's copy alone)

        dc::dialog::DialogNpcPress((int) command.c);
    }
    if (bag_in) {
        MenuSwapBagBack();
    }
    if (slotted) {
        TalkDialogSaid(slot, session_was);
        TalkSwap(slot);
    }
    std::fprintf(stderr, "coop-talk: player %d's dialog pick %d (a pointer's click) at link tick %lld: %s, buttons %04x\n", player, choice, (long long) tick,
                 choice < 0 ? "no choice" : taken ? "selected" : "no such choice", (unsigned) command.c);
}

static void DialogHooksOnce() {
    COOP_LOCAL_FN(own) static bool done = false;

    if (done || !NetplayHasPlayer()) {
        return;
    }
    done = true;
    NetplaySetCommandHandler(kCmdDialogPick, ApplyDialogPick);
    dc::dialog::DialogNpcSetPadHook(DialogPad); // coop-wave2
    NetplaySetCommandHandler(kCmdTalkEnd, ApplyTalkEnd); // coop-wave2
    NetplaySetCommandHandler(kCmdTalkMotion, ApplyTalkMotion); // v03pt2-g10
    if (!Mutated("dialog_hover_shared")) {
        dc::dialog::DialogNpcSetCoopHooks(DialogPick, DialogWithOwn, DialogOwns);
    }
}

// coop-pt1111e test hook (DC_DIALOG_TEST_MOUSE=P:HOVER:FROM:FOR:CLICK:AT, x-talk-follow -Mouse): on player P's copy, the pointer on
// choice row HOVER from FROM link ticks after the merge for FOR ticks, then a click on choice row CLICK at AT ticks after it, as the
// mouse puts them (DialogNpcTestPointer).
static void TestDialogMouse() {
    static const char *const spec = TestEnv("DC_DIALOG_TEST_MOUSE");
    COOP_LOCAL_FN(test) static int               who = 0, hover = -1, from = 0, span = 0, click = -1, at = -1;
    COOP_LOCAL_FN(test) static bool              parsed = false, clicked = false;

    if (spec == nullptr) {
        return;
    }
    if (!parsed) {
        parsed = true;
        std::sscanf(spec, "%d:%d:%d:%d:%d:%d", &who, &hover, &from, &span, &click, &at);
        who = TestSeatOf(who); // (coop-seat3r2: at this run's seats)
    }
    if (coop::LinkPlayer().n() != who || CoopWorldsPairApart() || !Linked()) {
        return;
    }
    const std::int64_t since = CoopWorldsTicksSinceMerge();

    if (since >= from && since < from + span) {
        dc::dialog::DialogNpcTestPointer(hover, false);
        if (since == from) {
            std::fprintf(stderr, "coop-talk: test: the pointer hovers choice row %d on player %d's copy (link tick %lld)\n", hover, who, (long long) NetplayLinkTick());
        }
    } else if (!clicked && since >= at && at >= 0) {
        clicked = true;
        dc::dialog::DialogNpcTestPointer(click, true);
        std::fprintf(stderr, "coop-talk: test: the pointer clicks choice row %d on player %d's copy (link tick %lld)\n", click, who, (long long) NetplayLinkTick());
    }
}

bool CoopTalkDrawBegin(int k) {
    TalkSwap(k);
    g_drawing_slot = k; // coop-pt1111e (DialogOwns)

    // Test hook (DC_COOP_TEST_TALK_RECT=1): each talk's window, once its text is laid out, on every copy: where its text is.
    if (static const bool rect_log = TestEnvOn("DC_COOP_TEST_TALK_RECT"); rect_log && g_slot_rect_said[k] != g_talks[k].tick && EditMes1.text_width > 0) {
        g_slot_rect_said[k] = g_talks[k].tick;
        std::fprintf(stderr, "coop-town: test: talk window text at (%d %d) size (%d %d), bubble %d, link tick %lld, player %d's copy\n", (int) EditMes1.text_x,
                     (int) EditMes1.text_y, (int) EditMes1.text_width, (int) EditMes1.text_height, (int) EditMes1.fukidashi, (long long) NetplayLinkTick(),
                     coop::LinkPlayer().n());
        std::fflush(stderr);
    }

    if (k == coop::ActorLocalIndex() || Mutated("talk_shown") || (k != 0 && Mutated("hertalk_shown"))) {
        return false;
    }
    if (g_slot_hidden_frames[k]++ == 0) {
        std::fprintf(stderr, "coop-talk: player %d's talk window drawn out of sight on player %d's copy (link tick %lld)\n", k + 1, coop::LinkPlayer().n(),
                     (long long) NetplayLinkTick());
        std::fflush(stderr);
    }
    if (k != 0) {
        TalkerIf talker(k + 1); // (R3 S11 town: slot k's talker, player k + 1)
        g_room_event.talk_frames_hidden++; // (her talk's end line, the tests')
    }
    return HideDraw();
}

void CoopTalkDrawEnd(int k, bool hidden) {
    g_drawing_slot = -1;
    if (hidden) {
        gfx::SetRenderTarget(g_slot_previous);
    }
    TalkSwap(k);
}

// Each tick: a slot's talk over says how long its window was drawn out of sight on this copy (the tests' line).
static void TalkHiddenSaid() {
    // Test hook (DC_COOP_TEST_TALK_LOOK=1, v03pt2 item 5): each talk's bubble wobble (the tables its window draws with: its own, or the one pair
    // in the twin) as it changes, every copy alike.
    if (static const bool look = TestEnvOn("DC_COOP_TEST_TALK_LOOK"); look) {
        COOP_LOCAL_FN(log) static std::uint32_t said[coop::kMaxPlayers] = {};

        for (int k = 0; k < coop::kMaxPlayers; k++) {
            if (!g_talks[k].on) {
                said[k] = 0;
                continue;
            }
            const bool           shared = Mutated("talk_look_shared");
            const unsigned char *a = reinterpret_cast<const unsigned char *>(shared ? dc::game::RandTbl : g_talk_look[k].rand);
            const unsigned char *b = reinterpret_cast<const unsigned char *>(shared ? dc::game::RandTbl2 : g_talk_look[k].rand2);
            std::uint32_t        hash = 2166136261u;

            for (std::size_t i = 0; i < sizeof g_talk_look[k].rand; i++) {
                hash = (hash ^ a[i]) * 16777619u;
                hash = (hash ^ b[i]) * 16777619u;
            }
            if (hash != said[k]) {
                said[k] = hash;
                std::fprintf(stderr, "coop-talk: test: player %d's talk bubble wobble %08x at link tick %lld on player %d's copy\n", k + 1, hash,
                             (long long) NetplayLinkTick(), coop::LinkPlayer().n());
            }
        }
    }
    for (int k = 0; k < coop::kMaxPlayers; k++) {
        if (!g_talks[k].on && g_slot_hidden_frames[k] > 0) {
            std::fprintf(stderr, "coop-talk: player %d's talk window drawn out of sight on player %d's copy for %d frames\n", k + 1, coop::LinkPlayer().n(),
                         g_slot_hidden_frames[k]);
            std::fflush(stderr);
            g_slot_hidden_frames[k] = 0;
        }
    }
}

// opt8: the clock and the town's chests (DrawSysGra) are drawn on every copy (the draw steps its own state), out of sight on a
// copy whose own player talks: retail's talk mode draws none for its talker. Replaces coop-pt1109c's CoopTownHudInHisTalk.
// Each step of his talk (editloop): his town camera's angle and distance; at its end, how far they moved through it (x-town-talk-saved's line).
void CoopTalkCameraTrace(float angle, float distance, bool ends) {
    COOP_LOCAL_FN(log) static long long talk = -2;
    COOP_LOCAL_FN(log) static float     angle_from = 0.0f, distance_from = 0.0f;

    if (talk != g_talks[0].tick) {
        talk = g_talks[0].tick;
        angle_from = angle;
        distance_from = distance;
    }
    if (ends) {
        std::fprintf(stderr, "coop-talk: player 1's town camera through his talk: turned %.4f, distance %.2f to %.2f\n", std::remainder(angle - angle_from, 6.2831853f),
                     distance_from, distance);
    }
}

// opt8: retail's talk mode draws no shadows (editloop's draw, shadow_on); a talker's own screen as retail, the others' as in walking.
// Draw only. DC_COOP_MUTATE=talk_look_off (twin): shadows on the talker's screen too.
bool CoopTalkShadowsOff() {
    if (!CoopTalkLocal() || Mutated("talk_look_off")) {
        return false;
    }
    if (COOP_LOCAL_FN(log) static long long said = -1; said != g_talks[coop::ActorLocalIndex()].tick) {
        said = g_talks[coop::ActorLocalIndex()].tick;
        std::fprintf(stderr, "coop-talk: player %d's screen draws no shadows through its own talk (link tick %lld)\n", coop::LinkPlayer().n(), (long long) NetplayLinkTick());
    }
    return true;
}

bool CoopTalkHudHiddenBegin() {
    if (!CoopTalkLocal()) {
        return false;
    }
    COOP_LOCAL_FN(log) static int said = 0;

    if (said++ % 120 == 0) {
        std::fprintf(stderr, "coop-talk: player %d's screen draws no clock or chests through its own talk (link tick %lld)\n", coop::LinkPlayer().n(),
                     (long long) NetplayLinkTick());
    }
    return HideDraw();
}

void CoopTalkHudHiddenEnd(bool hidden) {
    if (hidden) {
        gfx::SetRenderTarget(g_slot_previous);
    }
}

unsigned char *CoopTownTalksBytes(std::size_t *size) {
    *size = sizeof g_talks;
    return reinterpret_cast<unsigned char *>(&g_talks[0]);
}

// coop-wave2 (talks local): a talk's window, pages and answers in retail's window are its talker's copy's alone, so a state set taken
// from another copy (a resync, a merge's set) carries that copy's stale window of it. The talker's copy keeps its own window and talk
// state across the apply when the set carries the same talk (its slot's tick); its end, once sent, stays sent.
namespace {
std::optional<TalkSlot> g_talk_kept;
COOP_LOCAL(g_talk_kept, "this copy's talk window kept across an apply (the talk window block's keep-own hooks)");
}

void CoopTownTalkKeepBefore() {
    const int own = coop::ActorLocalIndex();

    g_talk_kept.reset();
    if (own >= 0 && own < coop::kMaxPlayers && g_talks[own].on && TalkLocalFor(own)) {
        g_talk_kept = g_talks[own];
    }
}

void CoopTownTalkKeepAfter() {
    const int own = coop::ActorLocalIndex();

    if (!g_talk_kept.has_value() || own < 0 || own >= coop::kMaxPlayers) {
        return;
    }
    TalkSlot &slot = g_talks[own];

    if (slot.on && slot.tick == g_talk_kept->tick) {
        std::memcpy(slot.state, g_talk_kept->state, sizeof slot.state);
        std::memcpy(slot.window, g_talk_kept->window, sizeof slot.window);
        std::fprintf(stderr, "coop-talk: player %d's own talk window kept across the state set's apply (its talk of link tick %lld)\n", own + 1,
                     (long long) slot.tick);
    }
    g_talk_kept.reset();
}

// coop-pt1109f (Jep 11-09: one player leaving by a door must not end the other's dialog, on either copy, either player): the reverse of CarriedTalkBecomesHers. Her talk beside the walk
// lives in her own talk state, with her body as its main character, because together the game's player is Toan. The split makes her skin the game's player on her copy, so that state and
// body have no one left to run beside, and the split simply ended it. It is the game's one talk now: her state to the game's, on retail's own talk mode (retail's step, draw and end), as
// a talk she starts apart. His copy has left: her talk has no place there, so it is dropped there alone.
static void HerTalkAtTheSplit(bool walks) {
    // opt8: player 1's talk in its slot, the same rule: on his copy that stayed, it goes on as its own talk on retail's mode; on the copy
    // that left it is dropped.
    if (g_talks[0].on) {
        if (!NetplayHosts() || !CoopWorldsStayedHere()) {
            g_talks[0].on = false;
            std::fprintf(stderr, "coop-talk: player 1's talk ends on player %d's copy (the pair split)\n", coop::LinkPlayer().n());
        } else if (walks) {
            TalkSwap(0);
            g_talks[0].on = false;
            if (EdInteriorFlag == 0) {
                ::GameMode = ED_MODE_TALK;
                NowCamera = (CCamera *) &TalkCamera;
            } else {
                EdInToTalk();
                g_indoor.mode = 3; // ED_IN_MODE_TALK
            }
            std::fprintf(stderr, "coop-talk: player 1's talk goes on as this copy's own talk (the pair split) at link tick %lld\n", (long long) NetplayLinkTick());
        }
        std::fflush(stderr);
    }
    TalkerFor talker(ViewTalker()); // (R3 S7b item 4: this copy's own talk; player 1's copy drops player 2's, as before)

    if (!g_talks[TalkSlotOf()].on) {
        return;
    }
    if (!NetplayJoins() || !CoopWorldsStayedHere()) { // (the role: apart the link is down, no local player)
        RoomEventStepOut();
        RoomEventOver("talk ends (the pair split)");
        return;
    }
    if (!walks) { // (the room or the town still on the door's own mode: retail's talk starts from its walk)
        return;
    }
    RoomEventStepOut();
    HerTalkSwap();
    if (EdInteriorFlag == 0) {
        ::GameMode = ED_MODE_TALK;
    } else {
        EdInToTalk();
        g_indoor.mode = 3; // ED_IN_MODE_TALK
    }
    RoomEventOver("goes on as this copy's own talk (the pair split)");
}

// coop-pt1109f test hook (DC_COOP_TEST_TALK_DOOR=her|his[@x:z:yaw], x-talk-door): linked and together, once a state file is put back, the talker (her, or Toan) put 9 before the first villager there;
// each of the talk's steps then said: when it runs (the row's Crosses wait on it), and how long it ran after the split on the copy that stayed.
static void TalkDoorForTest() {
    TownScopeIf hook(HookPlayer()); // (R3 S11 town: the hook's player, her body in its 2-copy rows; the nightly's LINT)
    static const char *const spec = TestEnv("DC_COOP_TEST_TALK_DOOR");

    if (spec == nullptr || !NetplayStateFileLoaded() || Chara == nullptr || Chara->frame == nullptr || CurTown().body == nullptr || CurTown().body->frame == nullptr) {
        return;
    }
    const bool her = std::strncmp(spec, "her", 3) == 0; // (coop-pt1111i: "her@x:z:yaw", below)
    // (opt8: the game's player's talk, from its slot together or on retail's mode)
    const bool retail = g_talks[0].on || (EdInteriorFlag == 0 ? ::GameMode == ED_MODE_TALK : CoopTownIndoorMode() == 3);
    COOP_LOCAL_FN(test) static bool      placed = false, said = false, apart_said = false, over = false;
    COOP_LOCAL_FN(test) static int       apart_steps = 0; // (apart the link's tick stands: its own count)

    if (!placed && Linked() && !CoopWorldsPairApart() && (EdInteriorFlag == 0 ? ::GameMode == ED_MODE_WALK : CoopTownIndoorMode() == 0)) {
        for (int i = 0; i < 10 && !placed; i++) {
            CNPCharacter &villager = EdVillager[i];

            if (villager.initialized == 0 || villager.villager_id < 0) {
                continue;
            }
            villager.draw_enabled = true;

            sceVu0FVECTOR him;
            sceVu0FVECTOR rot;
            sceVu0FVECTOR to;

            villager.GetPosition(him);
            villager.GetRotation(rot);
            // (coop-pt1111i: "...@x:z:yaw" the villager stood there first, facing yaw: a talk beside a wall, as Jep's 11-11 one by villager 5)
            if (const char *at = std::strchr(spec, '@'); at != nullptr) {
                float x = 0.0f, z = 0.0f, face = 0.0f;

                if (std::sscanf(at + 1, "%f:%f:%f", &x, &z, &face) == 3) {
                    him[0] = x;
                    him[2] = z;
                    rot[1] = face;
                    villager.SetPosition(him);
                    villager.SetRotation(0.0f, face, 0.0f);
                    if (villager.frame != nullptr) {
                        villager.frame->SetPosition(him);
                        villager.frame->SetRotation(0.0f, face, 0.0f);
                    }
                }
            }
            to[0] = him[0] + 9.0f * std::sin(rot[1]);
            to[1] = him[1];
            to[2] = him[2] + 9.0f * std::cos(rot[1]);
            to[3] = 1.0f;

            const float yaw = std::atan2(him[0] - to[0], him[2] - to[2]);

            if (her) {
                sceVu0CopyVector(CurTown().pos, to);
                CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
                CurTown().body->frame->SetRotation(0.0f, yaw, 0.0f);
                CurTown().body->SetRotation(0.0f, yaw, 0.0f);
            } else {
                Chara->SetPosition(to);
                Chara->frame->SetPosition(to);
                Chara->SetRotation(0.0f, yaw, 0.0f);
                Chara->Step();
            }
            placed = true;
            std::fprintf(stderr, "coop: test: talk door: %s%.0d before villager %d at (%.1f %.1f %.1f), link tick %lld\n", her ? "player " : "Toan", her ? TestJoinerPlayer() : 0, i, to[0], to[1], to[2], (long long) NetplayLinkTick());
        }
    }
    if (!said && !CoopWorldsPairApart() && (her ? CoopTownHerTalkOn() : retail)) {
        said = true;
        std::fprintf(stderr, "coop: test: talk door: the talk runs at link tick %lld\n", (long long) NetplayLinkTick());
    }
    if (CoopWorldsPairApart() && CoopWorldsStayedHere() && !over) {
        if (retail && !apart_said) {
            apart_said = true;
            std::fprintf(stderr, "coop: test: talk door: the talk goes on apart on player %d's copy at link tick %lld\n", coop::OwnPlayer().n(), (long long) NetplayLinkTick());
        } else if (retail) {
            apart_steps++;
        } else if (apart_said) {
            over = true;
            sceVu0FVECTOR at;

            Chara->GetPosition(at);
            std::fprintf(stderr, "coop: test: talk door: the talk ended after %d ticks apart, player %d walks from (%.1f %.1f %.1f)\n", apart_steps, coop::OwnPlayer().n(), at[0], at[1], at[2]);
        }
    }
    std::fflush(stderr);
}

CCamera *CoopTownHerRoomEventCamera(CCamera *room) {
    return g_town_cam.ready && g_town_cam.camera != nullptr ? g_town_cam.camera : room;
}

const ED_EVENT_INFO *CoopTownRoomEventForToan(const ED_EVENT_INFO *event) {
    COOP_LOCAL_FN(cache) static ED_EVENT_INFO drawn;

    if (LiveTalker() == 0 || event == nullptr) {
        return event; // (R3 S7b item 4: no live event of a talker's: the event is Toan's own)
    }
    TalkerFor live(LiveTalker()); // (coop-six5 N2: the live event's talker's: Toan is not its player)

    if (!CoopTownHerRoomEventOn()) { // (coop-pt1108b: beside her talk the event is his, its player his)
        return event;
    }

    // Her event's player is her: Toan is drawn as he walks.
    drawn = *event;
    drawn.player_draw = 1;
    drawn.player_shadow_draw = 1;
    return &drawn;
}

// coop-mayorhide (Jep's 2026-10-28 Steam playtest of 0585aff: "the mayor vanishes while P2 opens the closet"): a room
// event's _INITIALIZE (EdInitEventParam) wipes every one of the room's people (the villager buffer, their texture
// animations, each EdVillager Initialize'd and its textures dropped); the closet's script loads the mayor again only at its
// end (_CLEAR_VILLAGER_BUFF, _LOAD_IN_VILLAGER). Alone, Toan's event camera looks at the closet and nobody sees the room
// empty; together the other player walks the room through it and sees the mayor gone for its ~10 s. A room event that is
// hers (CoopWorldsPartnerRoomEvent, which she may start), or a scripted pickup of Toan's (CoopWorldsPickupEvent) with her
// in the room, keeps them: neither loads anybody, so the room's people and their buffer are not the event's (the arrival
// 128 and other story events still start from an empty room). Both copies decide alike (the
// together state and the script). program, event_no: the script running and its event (a system event's, or a room's
// arrival in another room's script, is not the room's own walk-time script: EdEventData). Called from the script's
// _INITIALIZE (editloop3.cpp), not the room's load.
static bool RoomPointEvent(int event_no) {
    if (EdInInfo == nullptr) {
        return false;
    }

    for (const ED_EVENT_POINT &point : EdInInfo->event_points) {
        if (point.enabled != 0 && point.event_type == ED_EVENT_POINT_EVENT && point.side == event_no) {
            return true;
        }
    }
    return false;
}

bool CoopTownRoomKeepsPeople(const void *program, int event_no) {
    // coop-eventslots: outdoors, a player's own event together never displaced the town's villagers (its own arena and blocks)
    if (EdInteriorFlag == 0 && CoopEventKeepsVillagers()) {
        return true;
    }
    // (R3 S11 town: the room's other player is the pair partner, its body and its room event: the room's mayorhide rule is the pair's)
    // coop-roompickup: a room slot's event (a talker's beside the door) keeps them too, as her room event does
    if (EdInteriorFlag != 0 && program != nullptr && program == EdEventData && CoopEventSlotsRoomStepping()) {
        std::fprintf(stderr, "coop-mayorhide: the room keeps its people through event %d (player %d's parked) at link tick %lld\n", event_no, CoopEventSlotsStepPlayer(),
                     (long long) NetplayLinkTick());
        std::fflush(stderr);
        return true;
    }
    TownScopeIf pair(TownBesidePlayer());
    TalkerIf    talker(TownBesidePlayer());

    if (program == nullptr || program != EdEventData || !BodyIndoors()) {
        return false;
    }

    const bool hers = g_room_event.on;
    // (Toan's: one his Cross started at one of the room's event points from its walk, on this tick or the one before; not the
    // room's arrival 128, whose first run is the mayor's story with its item pickups)
    const bool both_here = CurTown().visible && !CoopWorldsPairApart() && NetplayLinkTick() - g_indoor.walked <= 2 && RoomPointEvent(event_no);

    if (!hers && !(both_here && CoopWorldsPickupEvent(program, event_no))) {
        return false;
    }

    std::fprintf(stderr, "coop-mayorhide: the room keeps its people through event %d (%s) at link tick %lld\n", event_no, hers ? "player 2's" : "player 1's, player 2 here",
                 (long long) NetplayLinkTick());
    std::fflush(stderr);
    return true;
}


static void CoopTownDoorFadeSaid(); // coop-doorfade

// coop-doorprompt (Jep's 2026-10-27 playtest: at Norune's cave door player 1's Square put the Use Item window on both screens,
// player 2 could not use the key there, and player 1's key faded her screen as he went in): in a
// linked town together, either player's Square at the cave door (the door point to "dungeon", whose event 130 opens the
// game's Use Item window as a game-wide event on both copies) opens that player's own picker (coop_interact's, drawn on
// their copy alone); the world and the other player go on. His Square is taken off the game's pad for this tick, so the
// event 130 his walk queued in reach does not open the window. Both copies on the same tick (the agreed pads).
static bool AtCaveDoor(const ED_EVENT_PARAM &param) {
    return param.kind == ED_EVENT_POINT_DOOR && param.point != nullptr && std::strcmp(param.point->destination, "dungeon") == 0;
}

// coop-doorfix (Jep's 2026-10-30 Local playtest: P2 could not open the keyring at the cave door while P1 was in the mayor's
// house): apart, the copy's own player is the game's walker (TownResident), and the door's event 130 ran its Use Item window
// over that player's bag alone (her copy: the ring beside the game's pack, so no cave key listed). Now the walker's Square
// at the door opens their own picker apart too, read from the game's pad (no agreed pads apart). DC_COOP_MUTATE=
// cavepick_linked_only (twin): linked and together only, as before.
// coop-pt1111f: Norune's cave door opened (the flag its event 130 reads, game flag 1: the cave key used).
static bool CaveDoorOpened() {
    int flag = -1;

    return EdEventData != nullptr && coop::TownDoorShutMessage(EdEventData, 130, &flag) >= 0 && flag >= 0 && SaveData != nullptr && SaveData->GetGameFlag(flag) != 0;
}

// coop-pt1111f: a Square at the opened cave door, together: what its Cross does there (retail's event 130 takes either).
static void CaveSquareWalksIn(int player) {
    std::fprintf(stderr, "coop-town: player %d's Square at the opened cave door at link tick %lld: as its Cross (no picker)\n", player,
                 (long long) NetplayLinkTick());
    std::fflush(stderr);
    CoopTownCaveCross(player, true);
}

static long long g_cave_door_ready[kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // (CoopTownCaveDoorReadyTick; coop-sixlintdown: players 1-6)

long long CoopTownCaveDoorReadyTick(int player) {
    return player >= 1 && player <= kMaxPlayers ? g_cave_door_ready[player - 1] : -1;
}

static void CaveDoorSquares() {
    static bool   his_was = false;
    COOP_LOCAL_FN(twin) static bool   her_was = false;
    InputPadState one{};
    InputPadState two{};
    PAD_DATA     *data = reinterpret_cast<PAD_DATA *>(&GamePad); // pad[0], pad[1], previous_pad[0], previous_pad[1]

    const bool linked = NetplayPad(0, one);
    const bool apart = CoopWorldsPairApart() && !CaveDoorFixOff("cavepick_linked_only");
    const bool his = apart ? (data[0].input.status.button & kInputSquare) != 0 : linked && (one.buttons & kInputSquare) != 0;
    // (coop-onepath S6: player 2's Square alone feeds the twin below, cavesquare_two_only; every joiner's is read in its loop)
    const bool hers = Mutated("cavesquare_two_only") && NetplayJoinerPad(coop::PlayerNum{2}, two) && (two.buttons & kInputSquare) != 0;
    const bool his_press = his && !his_was;
    const bool her_press = hers && !her_was;
    const int  walker = TownResident(); // the game's walker: player 1, or apart this copy's player

    his_was = his;
    her_was = hers;

    // (coop-menucross: linked and together, whatever has her pad: his Square is his)
    if ((!CoopWorldsLinkedTogether() && !apart) || EdInteriorFlag != 0) {
        return;
    }

    // The tick his picker closes (MenuTick, at the pad's read) his pad reaches the game again with the Cross or Circle that
    // closed it: taken off here too, or the event 130 his walk queued would take it (the door's own entry once the key set
    // flag 1, on the copy that stays as well).
    static bool his_open_was = false;
    const bool  his_open = coop::TownDoorPickOpenFor(walker);

    if (his_open_was && !his_open) {
        CoopWorldsPadTake(kInputCross | kInputCircle | kInputTriangle); // coop-padtake: held, it is no new press the tick after
    }
    his_open_was = his_open;

    // coop-pt1111f (Jep's 2026-11-11 playtest item 8: "Square (Use Item) still opens the item screen at the Norune dungeon door after
    // it is already unlocked"): retail's event 130 (event.stb gedit/e01, code 71604) takes Cross or Square, then reads the door's
    // flag (game flag 1): only while it is clear does Square go to _GOTO_USE_ITEM(236); opened, either goes straight to the
    // door's opening and the walk in (72540). The picker here stood in for that window whatever the flag. Now, at the opened
    // door, a Square is what its Cross is: together, that player's walk in beside the game (CoopTownCaveCross); apart, the
    // game's own event takes it as retail's. DC_COOP_MUTATE=cavesquare_picker (twin): the picker opens there too, as before.
    const bool opened = CaveDoorOpened() && !Mutated("cavesquare_picker");

    // coop-cand1111fix (test hook DC_COOP_MENUPRESS_FROM_DOOR_READY): the link tick each player first stood there ready for the Square.
    if (CaveDoorOpened() && g_cave_door_ready[0] < 0 && EdMoveCharaInfo.event_ready != 0 && AtCaveDoor(EdMoveCharaInfo.param)) {
        g_cave_door_ready[0] = NetplayLinkTick();
    }
    // (coop-sixlintdown: every walker's, players 2-6, by its own town body's pose: player 2's alone before. DC_COOP_MUTATE=
    // cave_ready_two_only (twin): player 2's alone, as before)
    for (int p = 2; p <= kMaxPlayers && CaveDoorOpened() && !apart && EditMapInfo != nullptr; p++) {
        if (g_cave_door_ready[p - 1] >= 0 || !TownBodyPlays(p) || (p >= 3 && Mutated("cave_ready_two_only"))) {
            continue;
        }
        coop::BodyScope body(BodySlotOf(p));
        sceVu0FVECTOR   ready_pos;
        sceVu0FVECTOR   ready_rot;
        ED_EVENT_PARAM  ready_param;

        if (CoopTownPartnerPose(ready_pos, ready_rot) && EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &ready_param, ready_pos, ready_rot, NowTime) != 0 &&
            AtCaveDoor(ready_param)) {
            g_cave_door_ready[p - 1] = NetplayLinkTick();
            std::fprintf(stderr, "coop-town: player %d stands at the opened cave door, its event ready, at link tick %lld\n", p, (long long) NetplayLinkTick());
        }
    }

    if (his_press && EdMoveCharaInfo.event_ready != 0 && AtCaveDoor(EdMoveCharaInfo.param) && !coop::TownDoorPickOpenFor(walker) && !CoopTownCaveActs(walker) &&
        !(opened && apart)) {
        CoopWorldsPadTake(kInputSquare); // coop-padtake: held, it is no new press the tick after
        if (!CoopWorldsCaveDoorRefused(walker)) { // coop-doorgate: B1's story needs both players
            if (opened) {
                CaveSquareWalksIn(walker);
            } else {
                coop::OpenTownDoorPickFor(walker);
            }
        }
    }

    if (apart) {
        return; // (her partner is not in this copy's town apart)
    }

    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;
    ED_EVENT_PARAM param;

    // coop-a3-marks (same rules, found by A3's typing): every walker's Square (players 2-6, its own pad, menus and pose) opens its own
    // picker at the cave door, or walks it in once opened. It was port 1's Square with player 2's records, by number: a joiner seated at 3
    // had no picker there. DC_COOP_MUTATE=cavesquare_two_only (twin): player 2's alone, as before.
    if (Mutated("cavesquare_two_only")) {
        if (her_press && !coop::TownDoorPickOpenFor(2) && !CoopTownCaveActs(2) && !coop::PlayerInMenu(2, coop::kActorMenuTown) && !CoopP2TownPaused() && !CoopP2Building() && CoopTownHerPadFree() &&
            (!CoopWorldsQuestionHolds(1) || CoopWorldsMutatedQuestionCross()) && // (coop-askhold: not while a question holds her)
            EditMapInfo != nullptr &&
            CoopTownPartnerPose(pos, rot) && EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &param, pos, rot, NowTime) != 0 &&
            AtCaveDoor(param) && !CoopWorldsCaveDoorRefused(2)) {
            if (opened) {
                CaveSquareWalksIn(2);
            } else {
                coop::OpenTownDoorPickFor(2);
            }
        }
        return;
    }
    static bool square_was[coop::kMaxPlayers] = {};

    for (const coop::PlayerNum p : coop::Joiners()) {
        const int     n = p.n(); // (the callees below still take a number)
        InputPadState pad;
        const bool    square = NetplayPlayerPad(p, pad) && (pad.buttons & kInputSquare) != 0;
        const bool    pressed = square && !square_was[p.slot()];

        square_was[p.slot()] = square;
        if (!pressed || !TownBodyPlays(n) || coop::TownDoorPickOpenFor(n) || CoopTownCaveActs(n) || coop::PlayerInMenu(p, coop::kActorMenuTown) ||
            CoopTownWalkerPaused(p) || CoopGeoramaWalkerBuilds(p) || !CoopTownWalkerPadFree(n) ||
            (CoopWorldsQuestionHolds(p.slot()) && !CoopWorldsMutatedQuestionCross()) || // (coop-askhold: not while a question holds it; its port)
            EditMapInfo == nullptr) {
            continue;
        }
        TownScopeIf body(n); // (R3 S11 town: that player's body: its pose)

        if (CoopTownPartnerPose(pos, rot) && EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &param, pos, rot, NowTime) != 0 &&
            AtCaveDoor(param) && !CoopWorldsCaveDoorRefused(n)) {
            if (opened) {
                CaveSquareWalksIn(n);
            } else {
                coop::OpenTownDoorPickFor(n);
            }
        }
    }
}

// coop-p2marks (Jep's 2026-10-27 playtest: no "!" for player 2 at the cave door, though her Square works): Toan's comes from
// the door's event 130, which his walk runs in reach and which draws it over him (_DRAW_EXCLAMATION_MARK, EdDrawSysCursor).
// Hers is drawn over her where her Square opens her picker (CaveDoorSquares: linked and together, outdoors, nothing of hers
// open), at his height above the feet (3 + her body's height), on both copies as his is. Draw-only. DC_COOP_MUTATE=nomarks
// (twin): none.
// coop-pt1108f (Jep's 11-09 playtest: no "!" over her head at the fishing sign, as he has at his): where her Cross would start one of the town's map events
// as her own (HerTownEventAt's own test).
static bool HerSignMark(const ED_EVENT_PARAM &param, int slot) { // (the walker's record by its slot: coop-a3-marks, players 2-6)
    COOP_LOCAL_FN(log) static bool said[kMaxPlayers] = {};
    const bool  there = !g_room_events[slot].on && g_room_events[slot].program != nullptr && param.kind == ED_EVENT_POINT_EVENT && param.point != nullptr &&
                       param.point->side > 0 && !CoopWorldsPairApart() && CoopWorldsPartnerRoomEvent(g_room_events[slot].program, param.point->side);

    if (there && !said[slot]) {
        said[slot] = true;
        std::fprintf(stderr, "coop-town: her \"!\" over her head at the town's event %d\n", param.point->side);
    }
    return there;
}

// (the twin, DC_COOP_MUTATE=town_mark_two_only: player 2's "!" alone, by number, as before)
static void TownMarkTwo(CFrame *mark) {
    TownScopeIf body_player(kTownBodyPlayer); // (R3 S11 town: player 2's "!", by number as its checks below)
    TalkerIf    body_talker(kTownBodyPlayer);
    COOP_LOCAL_FN(own) static float  bob = 0.0f;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;
    ED_EVENT_PARAM param;

    // coop-roomevent (Jep's 2026-10-27 playtest: no "!" for her at the mayor's closet): indoors, where her Cross starts one of
    // the room's pickups (CoopTownHerRoomEvent's own test), while the room walks.
    const bool drawn = !coop::PartnerMarkHeld() && CoopWorldsPartnerMayStart(nullptr, -1) && !coop::TownDoorPickOpenFor(2) && !coop::PlayerInMenu(2, coop::kActorMenuTown) &&
                       !CoopP2TownPaused() && !CoopP2Building() &&
                       (EdInteriorFlag == 0 ? EditMapInfo != nullptr && CoopTownPartnerPose(pos, rot) &&
                                                  EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &param, pos, rot, NowTime) != 0 &&
                                                  (AtCaveDoor(param) || HerSignMark(param, kTownBodyPlayer - 1))
                                            : CoopTownIndoorWalks() && !g_room_events[kTownBodyPlayer - 1].on && HerRoomPickupAt(g_room_events[kTownBodyPlayer - 1].program) >= 0 && CoopTownPartnerPose(pos, rot));

    // (coop-xiaogap: the room's "!" said once per event it is over: x-room-cat's line)
    if (COOP_LOCAL_FN(log) static int room_said = -1; drawn && EdInteriorFlag != 0) {
        const int event = HerRoomPickupAt(g_room_events[kTownBodyPlayer - 1].program);

        if (event != room_said) {
            room_said = event;
            std::fprintf(stderr, "coop-town: her \"!\" over her head at the room's event %d (link tick %lld)\n", event, (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
    }

    if (drawn) {
        pos[1] += 3.0f + CurTown().body->body_height + 0.5f * sinf(bob);
        bob += 0.1f;
        if (!(bob <= PI_SHORT)) {
            bob -= TWO_PI;
        }
    }

    coop::DrawPartnerMarkAt(mark, pos, drawn);
}

// coop-a3-marks (same rules, found by A3's typing): every walker's "!" (players 2-6), each over its own body where its own Cross would start
// something (the cave door, a sign of its own, a room's pickup), by its own records. It was player 2's alone, by number: a joiner seated
// at 3 had none at the fishing board (test_sign's reading row at --seat 3), players 3-6 never one in town.
void CoopTownDrawPartnerMark(CFrame *mark) {
    if (Mutated("town_mark_two_only")) {
        TownMarkTwo(mark);
        return;
    }
    COOP_LOCAL_FN(own) static float bob[kMaxPlayers] = {};
    COOP_LOCAL_FN(log) static int   room_said[kMaxPlayers] = {-1, -1, -1, -1, -1, -1};

    for (const coop::PlayerNum p : coop::Joiners()) {
        const int n = p.n(); // (the callees below still take a number)

        if (!TownBodyPlays(n)) {
            continue;
        }
        coop::BodyScope body(p.slot());
        TalkerIf        talker(n);
        sceVu0FVECTOR   pos;
        sceVu0FVECTOR   rot;
        ED_EVENT_PARAM  param;
        const bool      drawn = CurTown().visible && CurTown().body != nullptr && !coop::PartnerMarkHeld() && CoopWorldsWalkerMayStart(n, nullptr, -1) &&
                           !coop::TownDoorPickOpenFor(n) && !coop::PlayerInMenu(p, coop::kActorMenuTown) && !CoopTownWalkerPaused(p) && !CoopGeoramaWalkerBuilds(p) &&
                           (EdInteriorFlag == 0 ? EditMapInfo != nullptr && CoopTownPartnerPose(pos, rot) &&
                                                      EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &param, pos, rot, NowTime) != 0 &&
                                                      (AtCaveDoor(param) || HerSignMark(param, p.slot()))
                                                : CoopTownIndoorWalks() && !g_room_events[p.slot()].on && HerRoomPickupAt(g_room_events[p.slot()].program) >= 0 && CoopTownPartnerPose(pos, rot));

        // (coop-xiaogap: the room's "!" said once per event it is over: x-room-cat's line)
        if (drawn && EdInteriorFlag != 0) {
            const int event = HerRoomPickupAt(g_room_events[p.slot()].program);

            if (event != room_said[p.slot()]) {
                room_said[p.slot()] = event;
                std::fprintf(stderr, "coop-town: her \"!\" over her head at the room's event %d (link tick %lld)\n", event, (long long) NetplayLinkTick());
                std::fflush(stderr);
            }
        }
        if (drawn) {
            pos[1] += 3.0f + CurTown().body->body_height + 0.5f * sinf(bob[p.slot()]);
            bob[p.slot()] += 0.1f;
            if (!(bob[p.slot()] <= PI_SHORT)) {
                bob[p.slot()] -= TWO_PI;
            }
        }
        coop::DrawPartnerMarkAt(mark, pos, drawn, n);
    }
}

// coop-menucross (Jep's 2026-10-27 playtest: Xiao's Triangle in front of the cave door, then her Cross into her bag's page:
// that Cross also used the door, and its "A big key hole" box came up on both screens): her pad is the world's only while
// nothing of hers has it, as Toan's menu keeps his Cross from his walk: not her menu or her pause (nor on the tick either
// lets go), her Georama, her town wheel (nor on the tick it closes); her picker at the cave door is
// CoopWorldsPartnerMayStart's own. Her doors, her cave door and her room pickups ask it there, her Square at the cave door
// here. DC_COOP_MUTATE=menucross (twin): her Cross reaches them whatever has her pad, and the shut cave door's event runs
// for both (CoopTownHerCaveDoorShut), as before.
// coop-sixlintdown (Jep 11-24: Jep's playtest had a story gather start for a player who never agreed): a walker's pad is its own to
// answer with, players 2-6 by one rule (player 2's: CoopTownHerPadFree): no menu or pause of its own, no Georama, no ring, no cave act,
// no message of its own or door message (nor that message's Cross).
bool CoopTownWalkerPadFree(int player) {
    if (Mutated("menucross")) {
        return true;
    }
    coop::BodyScope body(coop::BodySlotOf(player));

    return !CoopTownWalkerMenuHoldsPad(player) && !CoopGeoramaWalkerBuilds(player) && !coop::TownWheelHoldsPad(coop::PlayerFromWire(player)) && !CoopTownCaveActs(player) &&
           !CoopSysMesHolds(player) && !coop::TownNoteHolds(player) && (coop::TownNoteHeldAfter(player) & kInputCross) == 0;
}

// coop-sixlintdown: a walker's own room event (the room's one script engine on its record), players 2-6.
bool CoopTownWalkerRoomEventOn(int player) {
    TalkerFor talker(player);

    return g_room_event.on && !g_talks[TalkSlotOf()].on;
}

// coop-a3-p2town (same rules): player 2's is the walkers' one rule (it was a copy of it in player 2's own names: CoopP2TownMenuHoldsPad is
// CoopTownWalkerMenuHoldsPad(2), CoopP2Building the Georama record CoopGeoramaWalkerBuilds(2) reads). (coop-doorfix: nor her act; coop-eventslots:
// nor her own message; coop-cavehold: nor her door message, nor its Cross.)
bool CoopTownHerPadFree() {
    TownScopeIf her(2); // (R3 S11 town: player 2's, by number as its checks: her wheel too)

    return CoopTownWalkerPadFree(2);
}

// DC_COOP_DEBUG: a joiner's Cross pressed while something of its own has its pad (the menucross test's line), with what has it.
// (coop-onepath S6: every joiner's, by its own lane, menu, pause, georama, wheel and picker; player 2's alone before)
static void HerHeldCrossTrace() {
    COOP_LOCAL_FN(log) static bool cross_was[coop::kMaxPlayers] = {};

    for (const coop::PlayerNum p : coop::Joiners()) {
        const int     n = p.n(); // (the callees below still take a number)
        TownScopeIf   body(n);
        InputPadState pad;
        const bool    cross = NetplayJoinerPad(p, pad) && (pad.buttons & kInputCross) != 0;
        const bool    pressed = cross && !cross_was[p.slot()];

        cross_was[p.slot()] = cross;
        if (!pressed || !CoopDebug() || !CoopWorldsLinkedTogether() || (CoopTownWalkerPadFree(n) && !coop::TownDoorPickHeldFor(n))) {
            continue;
        }
        std::fprintf(stderr, "coop-town: player %d's Cross kept from the world at link tick %lld (menu %d pause %d georama %d wheel %d picker %d)\n", n,
                     (long long) NetplayLinkTick(), (int) coop::PlayerInMenu(p, coop::kActorMenuTown), (int) CoopTownWalkerPaused(p), (int) CoopGeoramaWalkerBuilds(p),
                     (int) coop::TownWheelHoldsPad(p), (int) coop::TownDoorPickHeldFor(n));
        std::fflush(stderr);
    }
}

// coop-menucross: her Cross at Norune's cave door while it is shut (the door's flag clear: no cave key used yet). The door's
// event 130 only shows its message then ("A big key hole", message 300), but as the game's event: both copies stop in the
// event mode and both screens show it. It is her note instead, on her copy alone, and the town plays on. True when it
// took her Cross.
// coop-doorfix (Jep's 2026-10-30 Local playtest: Toan's Cross at the door was taken too): any player's Cross there, together
// (CoopWorldsDungeonEventAlone for the game's walker's). DC_COOP_MUTATE=cavecross_event (twin): the walker's Cross runs the
// door's event for both, as before.
bool CoopTownCaveDoorShutNote(int player) {
    int       flag = -1;
    const int mes = EdEventData != nullptr ? coop::TownDoorShutMessage(EdEventData, 130, &flag) : -1;

    if (mes < 0 || SaveData == nullptr || SaveData->GetGameFlag(flag) != 0 || Mutated("menucross")) {
        return false;
    }

    std::fprintf(stderr, "coop-town: player %d's Cross at the shut cave door (flag %d clear) at link tick %lld: message %d as their note, no event\n", player,
                 flag, (long long) NetplayLinkTick(), mes);
    std::fflush(stderr);
    return coop::TownNotePrompt(player, mes);
}

// (coop-seat3r2: the walker's own Cross, players 2-6; it was player 2's. True also takes the Cross for nothing where this walker takes no
// doors: DC_COOP_MUTATE=town_exits_two_only (twin, CoopTownWalkerTakesDoors): players 3-6's Cross at the cave door does nothing, as before.)
bool CoopTownHerCaveDoorShut(int player) {
    return !CoopTownWalkerTakesDoors(player) || CoopTownCaveDoorShutNote(player);
}

// coop-doorfix: the game walker's Cross at the cave door together (its event 130 starting from his walk, or from her Cross put
// on his pad): shut, that player's note; opened, that player's walk in beside the game (CoopTownCaveEntry). True when it took
// the Cross (no event runs).
bool CoopTownCaveCross(int player, bool open) {
    if (!open) {
        return !CaveDoorFixOff("cavecross_event") && CoopTownCaveDoorShutNote(player);
    }

    if (!CoopTownCaveEntry(player)) {
        return false;
    }

    std::fprintf(stderr, "coop-town: player %d's Cross at the opened cave door: the walk in beside the game\n", player);
    std::fflush(stderr);
    return true;
}

// coop-cavehold: each town tick, both copies, a door's waiting message on its player's agreed pad; and while a note is up,
// where its player stands every 20 link ticks (the x-cave-door cross row's line: held in place).
// (coop-sixlintdown: every player's, players 1-6: a port's player on its routed port, players 3-6 on their agreed pads)
static void DoorNotesStep() {
    for (int player = 1; player <= kMaxPlayers; player++) {
        InputPadState pad{};

        // (coop-onepath S6: every player's routed pad, one read (NetplayRoutedPadOf); player 1's step runs with none, as the game's own)
        if (!NetplayRoutedPadOf(coop::PlayerFromWire(player), pad) && player != 1) {
            continue;
        }
        coop::StepTownNote(player, pad, true);
        if (coop::TownNoteShown(player) && NetplayLinkTick() % 20 == 0 && CaveActor(player) != nullptr) {
            sceVu0FVECTOR at;

            CaveActorPos(player, at);
            std::fprintf(stderr, "coop-town: door message up for player %d at (%.1f %.1f) at link tick %lld (waits %d)\n", player, at[0], at[2],
                         (long long) NetplayLinkTick(), (int) coop::TownNoteHolds(player));
            std::fflush(stderr);
        }
    }
}

// coop-uinotice: the member pad 2 plays in town (the area notices' name).
int CoopTownPartnerMember() {
    return TownMember();
}

// coop-townchest (Jep's 2026-10-30 playtest item 25, again on LAN pack 8 2026-11-04: "P2 can't open the small red chests in
// town while P1 is in the same zone, but can once P1 leaves"): a town chest is an item box on a Georama part, and only Toan's
// walk (EdMoveChara) opened one. Apart her copy's player is the game's walker, so hers opened there; together her Cross
// (PartnerDoor) took doors alone. Now, linked and together outdoors, her Cross (the agreed pad, both copies on the same tick)
// where the game's own search from her pose finds a shut box opens it as Toan's walk does: the box's flag, its item into her
// own bag (the party's when hers keeps no such item), the lid and its sound. Its message is hers and timed (Toan's waits for a
// Cross, which would hold her pad).
// The box's messages on its opener's screen (R3 S11 town: players 2-6; they were player 2's). DC_COOP_MUTATE=box_mes_for_two (twin): player 2's, as before.
static int MesOwner(int player) {
    return Mutated("box_mes_for_two") ? 2 : player;
}

// R3 S11 town: player's box (2-6), its messages on that player's screen and its bag that player's by number (Jep 11-29, the nightly's
// LINT: its bag reads asked the body in scope, ScopePlayer, and her Cross outdoors opened none: player 2's by the scope outside any).
// DC_COOP_MUTATE=townbox_bag_by_scope (twin): the bag asked of the body in scope and her Cross outdoors in no scope of its own, as before.
static bool PartnerOpenBox(const ED_EVENT_PARAM &param, int player) {
    if (param.kind != ED_EVENT_POINT_ITEM_BOX || param.point == nullptr) {
        return false;
    }

    const coop::LintSite site("townbox"); // (the row asks for no body read in it)
    const bool           by_scope = Mutated("townbox_bag_by_scope"); // (the twin: the scoped forms, ScopePlayer's)

    const int     item = param.point->side;
    const int     item_no = TransWepNo(item);
    // coop-bagoverflow: retail's box refuses a full bag (EdCheckGetItem, DontGetItemMes: ebattle.cpp's walk); hers by her own bag's room.
    const bool    keeps = by_scope ? coop::PartnerKeeps(item_no) : coop::PartnerKeeps(player, item_no);
    const int     refused = keeps ? ((by_scope ? coop::PartnerCheckItemGet(item_no) : coop::PartnerCheckItemGet(player, item_no))) : EdCheckGetItem(item);
    sceVu0FVECTOR at = {param.position[0], param.position[1], param.position[2], 1.0f};

    {
        const coop::present::Scope placed(coop::present::At{at}, COOP_PRESENT_HERE); // heard by distance from the box
        SndSePlay(SE_BOX_OPEN, -1, 0);
    }

    if (refused != 0) {
        const coop::present::Scope hers(coop::present::For{MesOwner(player)}, COOP_PRESENT_HERE);
        SetSystemMes(refused == 1 ? 0x48 : 0x51, 0x96, MES_POS_BOTTOM, 0, nullptr, nullptr); // DontGetItemMes's, timed
        std::fprintf(stderr, "coop: partner's item box refused item %d (%d)\n", item, refused);
        std::fflush(stderr);
        return true;
    }

    EdSetMapFlag(param.point->completion_flag, 1);
    int attach = -1;

    if (GetAddAttachItem(item) != 0) {
        attach = rand() % 3 + 1; // (both copies, the same tick: the agreed generator)
    }

    // (coop-bagoverflow: a bag item of hers goes into her bag only, never on into player 1's; story items, weapons and
    // attachments are the party's, by retail's own give)
    const bool bag = attach <= 0 && (by_scope ? coop::PartnerGetItem(item_no, -1, false) : coop::PartnerGetItem(player, item_no, -1, false));

    if (!bag && (!keeps || attach > 0)) {
        EdGetItem(item, param.point->linked_value, attach);
    }

    {
        // coop-pt1111d: hers waits for her Cross as Toan's does (EdItemGetMes: 40 frames, then the button; SystemMesCross reads her
        // agreed pad), and holds her meanwhile (OwnMesHolds); the timed one (0x96, no button) stays the twin's.
        const coop::present::Scope hers(coop::present::For{MesOwner(player)}, COOP_PRESENT_HERE);
        const bool                 own_wait = !Mutated("townbox_mes_shared");

        ItemGetMes(item, attach, own_wait ? 40 : 0x96, own_wait ? 1 : 0);
    }

    sceVu0FVECTOR rotation = {param.rotation[0], param.rotation[1], param.rotation[2], param.rotation[3]};

    EdSetOpenItemBox(at, rotation);
    std::fprintf(stderr, "coop: partner opens the item box at (%.0f %.0f %.0f): item %d into %s, flag %d set (player %d's box, %s)\n", at[0], at[1], at[2], item,
                 bag ? "her bag" : "the party's", param.point->completion_flag, player, bag ? "its own bag" : "no bag");
    std::fflush(stderr);
    return true;
}

// (the twin, DC_COOP_MUTATE=townbox_player_two_only: port 1's Cross, player 2's records, as before)
static void PartnerTownBoxTwo() {
    std::optional<TownScopeIf> body; // (R3 S11 town: player 2's Cross outdoors, its body: its pose; none in the twin, PartnerOpenBox's)

    if (!Mutated("townbox_bag_by_scope")) {
        body.emplace(2);
    }
    COOP_LOCAL_FN(twin) static bool   cross_was = false;
    InputPadState pad;
    sceVu0FVECTOR pos;
    sceVu0FVECTOR rot;

    const bool linked = Mutated("townbox_player_two_only") && NetplayJoinerPad(coop::PlayerNum{2}, pad); // (the twin's: player 2's lane)
    const bool cross = linked && (pad.buttons & kInputCross) != 0;
    const bool pressed = cross && !cross_was;

    cross_was = cross;

    if (!pressed || EdInteriorFlag != 0 || EditMapInfo == nullptr || !CoopWorldsPartnerMayStart(nullptr, -1) || !CoopTownPartnerPose(pos, rot) ||
        coop::TownDoorPickOpenFor(2) || coop::PlayerInMenu(2, coop::kActorMenuTown) || CoopP2TownPaused() || CoopP2Building() ||
        OwnMesHolds(2)) { // coop-pt1111d: the Cross that takes her box's message opens nothing more
        return;
    }

    ED_EVENT_PARAM param;

    if (EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &param, pos, rot, NowTime) != 0) {
        PartnerOpenBox(param, 2);
    }
}

// A walker's Cross outdoors in town (players 2-6), linked and together, nothing of that player's holding its pad: the item box it faces
// opens as its own. coop-a3-townbox (same rules, found by A3's typing): it was port 1's Cross with player 2's records (its pause, menu,
// Georama, door picker, message, body): a joiner seated at 3 stood at a box and its Cross opened nothing (test_chests' red-chest row at
// --seat 3), and players 3-6 never opened one. DC_COOP_MUTATE=townbox_player_two_only (twin): player 2's alone, as before.
static void PartnerTownBox() {
    if (Mutated("townbox_player_two_only")) {
        PartnerTownBoxTwo();
        return;
    }
    static bool cross_was[coop::kMaxPlayers] = {};

    for (const coop::PlayerNum p : coop::Joiners()) {
        const int     n = p.n(); // (the callees below still take a number)
        InputPadState pad;
        const bool    cross = NetplayPlayerPad(p, pad) && (pad.buttons & kInputCross) != 0;
        const bool    pressed = cross && !cross_was[p.slot()];

        cross_was[p.slot()] = cross;
        if (!pressed || EdInteriorFlag != 0 || EditMapInfo == nullptr || !TownBodyPlays(n) || !CoopWorldsWalkerMayStart(n, nullptr, -1) ||
            coop::TownDoorPickOpenFor(n) || coop::PlayerInMenu(p, coop::kActorMenuTown) || CoopTownWalkerPaused(p) || CoopGeoramaWalkerBuilds(p) ||
            OwnMesHolds(n)) { // coop-pt1111d: the Cross that takes its box's message opens nothing more
            continue;
        }
        std::optional<TownScopeIf> body; // (R3 S11 town: that player's body: its pose; none in the bag-by-scope twin, PartnerOpenBox's)

        if (!Mutated("townbox_bag_by_scope")) {
            body.emplace(n);
        }
        sceVu0FVECTOR  pos;
        sceVu0FVECTOR  rot;
        ED_EVENT_PARAM param;

        if (CoopTownPartnerPose(pos, rot) && EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &param, pos, rot, NowTime) != 0) {
            PartnerOpenBox(param, n);
        }
    }
}

// coop-townchest test hook (DC_COOP_TOWN_BOX=K, w-town-chest): K steps after the pair is together in town, she is put in
// reach of the town's item box nearest her that is still shut, as a walk there would leave her: the box's place as the
// game's own search works it out (EdGetEvent over that point alone, its reach widened so the search hands back where the box
// stands), then her spot 6 in front of it on its own facing, checked with the game's search from there. Once. Both linked
// copies alike.
static void TownBoxWarpForTest() {
    TownScopeIf hook(HookPlayer()); // (R3 S11 town: the hook's player, her body in its 2-copy rows; the nightly's LINT)
    static const int  at = TestEnvInt("DC_COOP_TOWN_BOX", 0);
    // (DC_COOP_TOWN_WARP_PRESS=1: K on the press clock instead, alike on both copies after a fixture's load)
    static const bool on_press = TestEnvOn("DC_COOP_TOWN_WARP_PRESS");
    // (coop-pt1111d: DC_COOP_TOWN_BOX_WHO=1: Toan is put by the box instead, his Cross then retail's own open)
    static const int  who = TestEnvInt("DC_COOP_TOWN_BOX_WHO", 2) == 1 ? 1 : TestJoinerPlayer(); // (coop-seatswap: the joiner at its seat)
    COOP_LOCAL_FN(test) static int        steps = 0;
    COOP_LOCAL_FN(test) static bool       done = false;

    if (at <= 0 || done || EdInteriorFlag != 0 || EditMapInfo == nullptr || CurTown().body == nullptr || !CurTown().visible || !CoopWorldsLinkedTogether() ||
        (who == 1 && Chara == nullptr)) {
        return;
    }
    if (on_press ? (steps = (int) NetplayTestPressClock()) < at : ++steps < at) {
        return;
    }

    done = true;
    sceVu0FVECTOR from = {CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], 1.0f};

    if (who == 1) {
        Chara->GetPosition(from);
    }

    ED_EVENT_POINT *points = EditMapInfo->work.events.points;
    float           best = -1.0f;
    sceVu0FVECTOR   best_at = {};
    sceVu0FVECTOR   best_rot = {};
    int             best_no = -1;
    int             boxes = 0;
    bool            best_opened = false;
    int             best_cost = 0;
    CDngStatusData *status = SaveData != nullptr ? SaveData->GetDngStatus() : nullptr;

    for (int i = 0; i < EditMapInfo->event_count; i++) {
        if (points[i].event_type != ED_EVENT_POINT_ITEM_BOX) {
            continue;
        }

        boxes++;
        ED_EVENT_POINT one = points[i];
        ED_EVENT_PARAM param;
        sceVu0FVECTOR  rot = {0.0f, 0.0f, 0.0f, 0.0f};
        // (the search takes a box only from 20 below it to 1 above: a scan of heights around hers)
        bool found = false;
        // (a box the save has opened already is searched as shut: the test opens its flag again below, if it is the one)
        const bool opened = one.completion_flag > 0 && EdGetMapFlag(one.completion_flag) != 0;
        // (and one deeper in Norune's story than the save is: the test takes the save that deep, below; Norune is dungeon 0)
        const bool deeper = MapNo == 0 && status != nullptr && one.minimum_progress > status->floor_reached[0] + 1;

        one.trigger_range[0] = 1.0e9f;
        one.completion_flag = 0;
        if (deeper) {
            one.minimum_progress = 0;
        }
        for (int dy = -200; dy <= 200 && !found; dy += 10) {
            sceVu0FVECTOR level = {from[0], from[1] + dy, from[2], 1.0f};

            found = EdGetEvent(&one, 1, &param, level, rot, NowTime) != 0;
        }
        std::fprintf(stderr, "coop: test: town box %d: enabled %d flag %d %s, part %d %s, frame %s, progress %d, item %d: %s\n", i, points[i].enabled,
                     points[i].completion_flag, opened ? "set" : "clear", points[i].parts_no,
                     points[i].parts_no >= 0 && EdExchangeInfo.ground != nullptr && EdExchangeInfo.ground->GetPartsObject(points[i].parts_no) != nullptr ? "placed" : "not placed",
                     points[i].frame == nullptr ? "none" : (points[i].frame->attr.draw_on & 1) != 0 ? "drawn" : "hidden", points[i].minimum_progress, points[i].side,
                     found ? "found" : "not found");
        if (!found) {
            continue; // not placed, hidden, or not out at this time
        }
        // (a box as the save has it goes before one the test must change, the fewest changes first)
        const int cost = (opened ? 1 : 0) + (deeper ? 1 : 0);

        if (best_no < 0 || cost < best_cost) {
            best = -1.0f;
        } else if (cost > best_cost) {
            continue;
        }

        const float dx = param.position[0] - from[0];
        const float dz = param.position[2] - from[2];
        const float dist = dx * dx + dz * dz;

        if (best < 0.0f || dist < best) {
            best = dist;
            best_no = i;
            best_opened = opened;
            best_cost = cost;
            sceVu0CopyVector(best_at, param.position);
            sceVu0CopyVector(best_rot, param.rotation);
        }
    }

    if (best_no < 0) {
        std::fprintf(stderr, "coop: test: town box warp: no shut item box (%d boxes in %d event points)\n", boxes, EditMapInfo->event_count);
        std::fflush(stderr);
        return;
    }

    if (best_opened) { // (both copies on the same tick, as the box's own open sets it)
        EdSetMapFlag(points[best_no].completion_flag, 0);
        std::fprintf(stderr, "coop: test: town box %d: its flag %d cleared for the test (the save had opened it)\n", best_no, points[best_no].completion_flag);
    }
    if (MapNo == 0 && status != nullptr && points[best_no].minimum_progress > status->floor_reached[0] + 1) { // (both copies alike)
        std::fprintf(stderr, "coop: test: town box %d: dungeon 0's deepest floor reached %d -> %d for the test (it needs progress %d)\n", best_no,
                     (int) status->floor_reached[0], points[best_no].minimum_progress - 1, points[best_no].minimum_progress);
        status->floor_reached[0] = (s8) (points[best_no].minimum_progress - 1);
    }

    // In front of the box on its own facing, 6 out (its reach is wider), level with it; then the game's search from there.
    sceVu0FVECTOR  spot = {best_at[0] + 6.0f * sinf(best_rot[1]), best_at[1], best_at[2] + 6.0f * cosf(best_rot[1]), 1.0f};
    sceVu0FVECTOR  face = {0.0f, best_rot[1] + PI, 0.0f, 0.0f};
    ED_EVENT_PARAM check;
    const bool     finds = EdGetEvent(points, EditMapInfo->event_count, &check, spot, face, NowTime) != 0 && check.kind == ED_EVENT_POINT_ITEM_BOX;

    if (who == 1) {
        Chara->SetPosition(spot);
        Chara->frame->SetPosition(spot);
        Chara->SetRotation(0.0f, face[1], 0.0f);
        Chara->Step();
    } else {
        sceVu0CopyVector(CurTown().pos, spot);
        CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
        CurTown().body->frame->SetRotation(0.0f, face[1], 0.0f);
        CurTown().body->SetRotation(0.0f, face[1], 0.0f);
    }
    std::fprintf(stderr, "coop: test: town box warp at step %d: player %d to (%.1f %.1f %.1f) by the box at (%.1f %.1f %.1f) (point %d of %d boxes, flag %d), %s\n",
                 steps, who, spot[0], spot[1], spot[2], best_at[0], best_at[1], best_at[2], best_no, boxes, points[best_no].completion_flag,
                 finds ? "the game finds it from there" : "NOT found from there");
    // coop-bagoverflow (w-town-chest -Full): DC_COOP_TOWN_BOX_FULL=1 fills player 2's own bag with bread at the warp, both copies
    std::fflush(stderr);
}

// coop-pt1111a: a spot in reach of the town's door point to "dungeon" (the cave door) and the facing the game's search finds it with
// (a door is found only facing its way): its place by the search with the reach widened (as CoopTownDoorWorldForTest), then steps
// out from it along each facing until the search from there finds the door.
static bool CaveDoorSpotForTest(float *spot, float *face) {
    ED_EVENT_POINT *points = EditMapInfo->work.events.points;

    for (int i = 0; points != nullptr && i < EditMapInfo->event_count; i++) {
        if (points[i].event_type != ED_EVENT_POINT_DOOR || std::strcmp(points[i].destination, "dungeon") != 0) {
            continue;
        }
        ED_EVENT_POINT one = points[i];
        ED_EVENT_PARAM param;
        sceVu0FVECTOR  from = {};
        bool           found = false;

        Chara->GetPosition(from);
        one.trigger_range[0] = 1.0e9f;
        one.completion_flag = 0;
        for (int turn = 0; turn < 8 && !found; turn++) {
            sceVu0FVECTOR facing = {0.0f, -PI + turn * (PI / 4.0f), 0.0f, 0.0f};

            for (int dy = -1000; dy <= 1000 && !found; dy += 10) {
                sceVu0FVECTOR level = {from[0], from[1] + dy, from[2], 1.0f};

                found = EdGetEvent(&one, 1, &param, level, facing, NowTime) != 0;
            }
        }
        if (!found) {
            return false;
        }
        // (the nearest spot first: deep in its reach, so his stand there keeps it while the row runs)
        for (float out = 1.0f; out <= 20.0f; out += 1.0f) {
            for (int turn = 0; turn < 16; turn++) {
                const float yaw = -PI + turn * (PI / 8.0f);

                sceVu0FVECTOR  at = {param.position[0] - out * std::sin(yaw), param.position[1], param.position[2] - out * std::cos(yaw), 1.0f};
                sceVu0FVECTOR  facing = {0.0f, yaw, 0.0f, 0.0f};
                ED_EVENT_PARAM check;

                if (EdGetEvent(points, EditMapInfo->event_count, &check, at, facing, NowTime) != 0 && check.kind == ED_EVENT_POINT_DOOR && check.point == &points[i]) {
                    at[1] += 27.0f; // (the point stands below the ground there: dropped in from 20 above it, as w-town-cavereach's stand)
                    std::copy(at, at + 4, spot);
                    std::copy(facing, facing + 4, face);
                    return true;
                }
            }
        }
        return false;
    }
    return false;
}

// coop-pt1111d test trace (DC_COOP_TOWN_BOX_HOLD=1, w-town-chest -Hold): while a system message is up, whose it is (SystemMesFor) and
// where both players stand, as it comes, every 15 ticks and as it goes; both copies alike.
static void MesHoldTraceForTest() {
    TownScopeIf hook(HookPlayer()); // (R3 S11 town: the hook's player, her body in its 2-copy rows; the nightly's LINT)
    static const bool on = TestEnvOn("DC_COOP_TOWN_BOX_HOLD");
    COOP_LOCAL_FN(log) static int        was = 0, ticks = 0;

    if (!on || Chara == nullptr) {
        return;
    }
    int whose = EdSystemMesCheck() != 0 ? std::max(1, coop::SystemMesFor() == 0 ? 1 : coop::SystemMesFor()) * (coop::SystemMesFor() == 0 ? -1 : 1) : 0;

    if (const int hooked = HookPlayer(); whose == 0 && CoopSysMesHolds(hooked)) { // cand1111b: her own message up in her own slot (coop-eventslots; the hook's player, any seat)
        whose = hooked;
    }

    if (whose == 0 && was == 0) {
        return;
    }
    sceVu0FVECTOR toan;

    Chara->GetPosition(toan);
    if (whose != was || (whose != 0 && ++ticks % 15 == 0)) {
        std::fprintf(stderr, "coop: test: message %s for player %d, Toan at (%.1f %.1f), player %d at (%.1f %.1f), link tick %lld%c",
                     whose == 0 ? "gone" : "up", whose != 0 ? whose : was, toan[0], toan[2], HookPlayer(), CurTown().pos[0], CurTown().pos[2], (long long) NetplayLinkTick(), 10);
    }
    if (whose != was) {
        ticks = 0;
    }
    was = whose;
}

// Test hook (DC_COOP_TEST_AT_MAP_EVENT=W; coop-pt1106-batch, x-town-sign): on the town's first walk step (a fixture's load, linked
// and together, or a copy alone for W=1), the players W names ("1" Toan, "2" her, "12" both) are put in reach of the town's
// first map event point (Norune's fishing board, event 11), each 6 out in front of it on its own facing, Toan 3 to its left
// and she 3 to its right, facing it: the game's search from each spot finds it (said). Once; both linked copies alike.
// (Both named: the first at the board, the other 20 to its side facing it, out of its reach: "21" her reading with him by.)
// coop-six5 (the 3+3 town playthrough) test hook (DC_COOP_TEST_HOOKS_AT=T): the hooks a fixture's load starts (the map event's spots, a seat's
// talk spot) start at link tick T instead, every copy alike: a lobby-made game has no fixture, and its copies' first walking ticks differ.
static bool HooksAtSet() {
    static const int at = TestEnvInt("DC_COOP_TEST_HOOKS_AT", -1);
    return at >= 0;
}

static bool HooksDue() {
    static const int at = TestEnvInt("DC_COOP_TEST_HOOKS_AT", -1);
    return at < 0 || (Linked() && NetplayLinkTick() >= at);
}

// coop-foldhooks (Jep 11-24, same rules for everyone): W's digits 1-6 name players alike, each put through its own body (Toan's for 1, its
// town body's BodyScope for 2-6; players 3-6 were a seat's case of their own), each waiting for its body and the group together as player 2's
// did. And "Pa" (any P): player P on its own copy once that copy plays apart (its own body there is Toan's, drawn as its member), on its
// first walk step apart in a town, once: a player apart goes to the board on the one copy that steps it (the link's tick stops apart).
// DC_COOP_MUTATE=map_event_linked_only (twin): no apart placing, as before.
// ("Toan" for player 1, "player N" for 2-6: a test hook's line)
static const char *PlayerNameForTest(int player) {
    static const char *const names[] = {"?", "Toan", "player 2", "player 3", "player 4", "player 5", "player 6"};

    return player >= 1 && player <= coop::kMaxPlayers ? names[player] : names[0];
}

static bool AtMapEventNames(const char *who, int player, bool apart) {
    for (const char *c = who; *c != 0; c++) {
        if (*c >= '1' && *c <= '6' && TestSeatOf(*c - '0') == player && (c[1] == 'a') == apart) { // ("2": the joiner at its seat, coop-seatswap)
            return true;
        }
    }
    // (coop-pt1111a: "2d" / "1d": the one named at the board, the other at the cave door: both of the pair named)
    return !apart && (player == 1 || player == TestJoinerPlayer()) && std::strchr(who, 'd') != nullptr; // (the pair: the board's reader and the cave door's)
}

static void AtMapEventForTest() {
    static const char *const who = TestEnv("DC_COOP_TEST_AT_MAP_EVENT");
    COOP_LOCAL_FN(test) static bool              done = false;
    COOP_LOCAL_FN(test) static bool              apart_done = false;
    const bool               apart = CoopWorldsPairApart();
    const int                own = coop::LinkedAs().n(); // (this copy's own player: it stays so apart, the link down)

    if (who == nullptr || (apart ? apart_done || Mutated("map_event_linked_only") || !AtMapEventNames(who, own, true) : done || !HooksDue()) ||
        EditMapInfo == nullptr || EdInteriorFlag != 0 || Chara == nullptr || ::GameMode != ED_MODE_WALK) {
        return;
    }

    // (each player of the group named waits for its town body and the group together: player 2's rule, every player's)
    for (int p = 2; p <= coop::kMaxPlayers && !apart; p++) {
        if (!AtMapEventNames(who, p, false)) {
            continue;
        }
        coop::BodyScope scope(p - 1);

        if (CurTown().body == nullptr || !CoopWorldsLinkedTogether()) {
            return;
        }
    }
    const bool toan = AtMapEventNames(who, 1, false);
    const bool her = AtMapEventNames(who, 2, false);
    // (a row's fixture first, when it has one: its load puts the town back, and the pond's plot after it, PlacePartTestTick)
    if (TestEnv("DC_STATE_LOAD_AT") != nullptr && !NetplayStateFileLoaded()) {
        return;
    }
    COOP_LOCAL_FN(test) static int tries = 0;

    ED_EVENT_POINT *points = EditMapInfo->work.events.points;
    int             at = -1;

    for (int i = 0; points != nullptr && i < EditMapInfo->event_count && at < 0; i++) {
        at = points[i].event_type == ED_EVENT_POINT_EVENT && points[i].side > 0 ? i : -1;
    }
    if (at < 0) {
        // (coop-windmill: the chosen event's part may come down a tick after the load, PlacePartTestTick: both copies look alike each tick)
        (apart ? apart_done : done) = true;
        std::fprintf(stderr, "coop: test: at the map event: none in this town\n");
        return;
    }

    // (the search hands back where the point stands with its reach widened, as TownBoxWarpForTest's)
    ED_EVENT_POINT one = points[at];
    ED_EVENT_PARAM param;
    sceVu0FVECTOR  none = {0.0f, 0.0f, 0.0f, 0.0f};
    sceVu0FVECTOR  from = {};
    bool           found = false;

    Chara->GetPosition(from);
    one.trigger_range[0] = 1.0e9f;
    one.completion_flag = 0;
    for (int dy = -200; dy <= 200 && !found; dy += 10) {
        sceVu0FVECTOR level = {from[0], from[1] + dy, from[2], 1.0f};

        found = EdGetEvent(&one, 1, &param, level, none, NowTime) != 0;
    }
    if (!found && ++tries < 120) {
        return; // (its part may come down a tick after the load: both copies look alike each tick)
    }
    (apart ? apart_done : done) = true;
    if (!found) {
        std::fprintf(stderr, "coop: test: at the map event: point %d (event %d) not found (part %d %s, frame %s, progress %d/%d, hours %.2f-%.2f, now %.2f)\n", at,
                     points[at].side, points[at].parts_no,
                     points[at].parts_no >= 0 && EdExchangeInfo.ground != nullptr && EdExchangeInfo.ground->GetPartsObject(points[at].parts_no) != nullptr ? "placed" : "not placed",
                     points[at].frame == nullptr ? "none" : (points[at].frame->attr.draw_on & 1) != 0 ? "drawn" : "hidden", points[at].minimum_progress,
                     points[at].secondary_progress, points[at].start_time, points[at].end_time, NowTime);
        return;
    }

    const float   yaw = param.rotation[1];
    const float   side[2] = {std::cos(yaw), -std::sin(yaw)}; // (the point's own left-right)
    sceVu0FVECTOR face = {0.0f, yaw + PI, 0.0f, 0.0f};

    // (coop-six5 N2/N7: "3" to "6" name a star player too, put as she is: at the board, or 3 right of it with "&". coop-foldhooks: one rule,
    // players 2-6 each in its own BodyScope; apart, this copy's own player alone, in its own body, Toan's)
    for (int p = 1; p <= coop::kMaxPlayers; p++) {
        if (apart ? p != own : !AtMapEventNames(who, p, false)) {
            continue;
        }
        const bool                     own_body = p == 1 || apart; // (Toan's body: player 1's, or this copy's own player's apart)
        std::optional<coop::BodyScope> scope;

        if (!own_body) {
            scope.emplace(p - 1);
        }
        // (both named: the first is at the board, the other 20 to its side, out of its reach, in the area)
        // ("1&2": both in its reach, Toan 3 to its left and she 3 to its right)
        const bool     both_reach = std::strchr(who, '&') != nullptr;
        const float    off = both_reach ? (p == 1 ? -3.0f : 3.0f) : !apart && toan && her && p != who[0] - '0' ? 20.0f : 0.0f;
        sceVu0FVECTOR  spot = {param.position[0] + 6.0f * std::sin(yaw) + off * side[0], param.position[1], param.position[2] + 6.0f * std::cos(yaw) + off * side[1], 1.0f};
        ED_EVENT_PARAM check;
        const bool     finds = EdGetEvent(points, EditMapInfo->event_count, &check, spot, face, NowTime) != 0 && check.kind == ED_EVENT_POINT_EVENT;

        // coop-pt1111a ("2d" / "1d": the one named reads at the board, the other stands at the cave door, its "!" over their head;
        // x-town-sign -Case doorherreads / doorhisreads): in reach of the town's door point to "dungeon", as the game's search finds
        // it facing its way.
        if (!apart && std::strchr(who, 'd') != nullptr && p != who[0] - '0') {
            sceVu0FVECTOR door_spot = {};
            sceVu0FVECTOR door_face = {};
            const bool    door = CaveDoorSpotForTest(door_spot, door_face);
            int           door_flag = -1;

            // (the door open, as at Jep's playtest: its event's game flag set; shut, its script plays its message once and the
            // walk's queue ends 20 ticks on)
            if (coop::TownDoorShutMessage(EdEventData, 130, &door_flag) >= 0 && door_flag >= 0 && SaveData != nullptr && SaveData->GetGameFlag(door_flag) == 0) {
                SaveData->SetGameFlag(door_flag, 1);
                std::fprintf(stderr, "coop: test: at the cave door: its game flag %d set (the door open)\n", door_flag);
            }

            if (own_body) {
                Chara->SetPosition(door_spot);
                Chara->frame->SetPosition(door_spot);
                Chara->SetRotation(0.0f, door_face[1], 0.0f);
                Chara->Step();
            } else {
                sceVu0CopyVector(CurTown().pos, door_spot);
                CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
                CurTown().body->frame->SetRotation(0.0f, door_face[1], 0.0f);
                CurTown().body->SetRotation(0.0f, door_face[1], 0.0f);
            }
            std::fprintf(stderr, "coop: test: at the cave door: %s to (%.1f %.1f %.1f) facing %.2f, link tick %lld, %s\n", PlayerNameForTest(p), door_spot[0],
                         door_spot[1], door_spot[2], door_face[1], (long long) NetplayLinkTick(), door ? "the game finds it from there" : "NOT found from there");
            continue;
        }
        if (own_body) {
            Chara->SetPosition(spot);
            Chara->frame->SetPosition(spot);
            Chara->SetRotation(0.0f, face[1], 0.0f);
            Chara->Step();
        } else {
            sceVu0CopyVector(CurTown().pos, spot);
            CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
            CurTown().body->frame->SetRotation(0.0f, face[1], 0.0f);
            CurTown().body->SetRotation(0.0f, face[1], 0.0f);
        }
        std::fprintf(stderr, "coop: test: at the map event: %s%s to (%.1f %.1f %.1f) by point %d (event %d) at (%.1f %.1f %.1f), link tick %lld, %s (found event %d; point: part %d, progress %d/%d, hours %.2f-%.2f, now %.2f, flag %d)\n",
                     PlayerNameForTest(p), apart ? " on its own copy apart" : "", spot[0], spot[1], spot[2], at, points[at].side, param.position[0], param.position[1], param.position[2],
                     (long long) NetplayLinkTick(), off != 0.0f && !both_reach ? (finds ? "IN its reach" : "out of its reach") : finds ? "the game finds it from there" : "NOT found from there",
                     finds && check.point != nullptr ? check.point->side : -1, points[at].parts_no, points[at].minimum_progress, points[at].secondary_progress, points[at].start_time,
                     points[at].end_time, NowTime, points[at].completion_flag);
    }
    coop::InventoryTestSeed(); // coop-scriptmenus: DC_COOP_BAGSEED (x-town-sign: the fishing rod the board's script asks for), both copies alike
    if (static const int points = TestEnvInt("DC_COOP_TEST_FISHING_POINTS", -1); points >= 0 && SaveData != nullptr) {
        SaveData->SetFishingPoint(points); // (x-town-sign -Menu exchange: points to exchange)
        std::fprintf(stderr, "coop: test: fishing points %d\n", points);
    }
    coop::FishTestSeed(); // coop-eventslots: player 2's own points (DC_COOP_TEST_FISHING_POINTS_P2)
    std::fflush(stderr);
}

// coop-soakfix3: a door's place in the world (its point is its part's), by the game's own search with its reach widened, as
// AtMapEventForTest finds the board: what a row's door warp (DC_WORLDS_TEST_PARTNER_WARP / _GATE_WARP) takes. Point i of the town's
// map (DC_COOP_TEST_EVENT_POINTS lists them all); plot >= 0: only a door on that plot (PlacePartTestTick, after it puts the plot down).
void CoopTownDoorWorldForTest(int i, int plot) {
    if (EditMapInfo == nullptr || EditMapInfo->work.events.points == nullptr || i < 0 || i >= EditMapInfo->event_count) {
        return;
    }
    const ED_EVENT_POINT &p = EditMapInfo->work.events.points[i];

    if (p.event_type == 1 && Chara != nullptr && (plot < 0 || p.parts_no == plot)) {
        ED_EVENT_POINT one = p;
        ED_EVENT_PARAM param;
        sceVu0FVECTOR  from = {};

        Chara->GetPosition(from);
        one.trigger_range[0] = 1.0e9f;
        one.completion_flag = 0;
        bool found = false;

        // (a door is found only by one facing its way, within 0.8 of a turn's radians: every facing round, every height a house may stand at)
        for (int turn = 0; turn < 8 && !found; turn++) {
            const sceVu0FVECTOR facing = {0.0f, -3.14159265f + turn * 0.785398f, 0.0f, 0.0f};

            for (int dy = -1000; dy <= 1000 && !found; dy += 10) {
                sceVu0FVECTOR level = {from[0], from[1] + dy, from[2], 1.0f};

                found = EdGetEvent(&one, 1, &param, level, const_cast<float *>(facing), NowTime) != 0;
            }
        }
        if (found) {
            std::fprintf(stderr, "coop-town: test: map %d point %d door to '%.16s' in the world at (%.1f %.1f %.1f) facing %.2f\n", MapNo, i, p.destination,
                         param.position[0], param.position[1], param.position[2], param.rotation[1]);
        } else {
            std::fprintf(stderr, "coop-town: test: map %d point %d door to '%.16s': not found by the game's search from (%.0f %.0f %.0f) (part %d %s, frame %s, progress %d/%d, hours %.2f-%.2f, now %.2f)\n",
                         MapNo, i, p.destination, from[0], from[1], from[2], p.parts_no,
                         p.parts_no >= 0 && EdExchangeInfo.ground != nullptr && EdExchangeInfo.ground->GetPartsObject(p.parts_no) != nullptr ? "placed" : "not placed",
                         p.frame == nullptr ? "none" : (p.frame->attr.draw_on & 1) != 0 ? "drawn" : "hidden", p.minimum_progress, p.secondary_progress, p.start_time,
                         p.end_time, NowTime);
        }
    }
}

void CoopTownPlotDoorsForTest(int plot) {
    for (int i = 0; EditMapInfo != nullptr && i < EditMapInfo->event_count; i++) {
        CoopTownDoorWorldForTest(i, plot);
    }
}

// Test hook (DC_COOP_TEST_CAMREAD=1; coop-issuesweep, class (f)): every _GET_CAMERA_POS (ext 423) and _GET_CAMERA_REF (ext 425) call a
// town script makes, with the value it hands the script, the script's event and the link tick, on every copy: a story scene's script that
// reads the camera before setting one reads each copy's own view, so a difference between copies' lines is a script fed a per-copy value.
// The game's own handlers do the work; the wrappers only log. Off: nothing.
int (*g_camread_own[2])(RS_STACKDATA *, int) = {};
COOP_LOCAL(g_camread_own, "this copy's code addresses (the ext table's own handlers kept aside, a test hook)");

static int CamReadLogged(int which, RS_STACKDATA *stack, int count) {
    const int result = g_camread_own[which](stack, count);
    sceVu0FVECTOR v{};
    if (EdEventInfo.camera != nullptr) {
        if (which == 0) {
            EdEventInfo.camera->GetPos(v);
        } else {
            EdEventInfo.camera->GetRef(v);
        }
    }
    std::fprintf(stderr, "coop: camread: ext %d event %d mode %d camera %s value (%.3f %.3f %.3f) result %d link tick %lld\n", which == 0 ? 423 : 425,
                 (int) EdEventInfo.event_no, (int) ::GameMode, EdEventInfo.camera == nullptr ? "none" : "set", v[0], v[1], v[2], result,
                 (long long) NetplayLinkTick());
    return result;
}
static int CamReadPos(RS_STACKDATA *stack, int count) {
    return CamReadLogged(0, stack, count);
}
static int CamReadRef(RS_STACKDATA *stack, int count) {
    return CamReadLogged(1, stack, count);
}

void CoopTownCamReadForTest() {
    static const bool on = TestEnvOn("DC_COOP_TEST_CAMREAD");
    if (!on || EdEventScript.ext_func_table == nullptr || EdEventScript.ext_func_num <= 425) {
        return;
    }
    auto **table = EdEventScript.ext_func_table;
    if (table[423] != &CamReadPos) {
        g_camread_own[0] = table[423];
        table[423] = &CamReadPos;
    }
    if (table[425] != &CamReadRef) {
        g_camread_own[1] = table[425];
        table[425] = &CamReadRef;
    }
    // Each script set this copy loads: the hook is on, and every program in it that calls 423 or 425 (read from the code, not run).
    COOP_LOCAL_FN(log) static const void *said = nullptr;
    COOP_LOCAL_FN(log) static int         said_map = -1;
    COOP_LOCAL_FN(log) static int         said_in = -1;
    if (EdEventData == nullptr || (said == EdEventData && said_map == MapNo && said_in == (EdInteriorFlag != 0 ? 1 : 0))) {
        return;
    }
    said = EdEventData;
    said_map = MapNo;
    said_in = EdInteriorFlag != 0 ? 1 : 0;
    const auto      *prog = reinterpret_cast<const RS_PROG_HEADER *>(EdEventData);
    std::vector<int> nos(1024);
    const int        count = std::min(ScriptPrograms(prog, nos.data(), 1024), 1024);
    std::string readers;
    for (int i = 0; i < count; i++) {
        const int pos = ScriptExtCalls(prog, nos[i], 423, nullptr, 0);
        const int ref = ScriptExtCalls(prog, nos[i], 425, nullptr, 0);
        if (pos + ref > 0) {
            readers += " " + std::to_string(nos[i]) + ":" + std::to_string(pos) + "/" + std::to_string(ref);
        }
    }
    std::fprintf(stderr, "coop: camread: hook on, map %d indoors %d: %d programs, those calling 423/425:%s\n", MapNo, EdInteriorFlag != 0 ? 1 : 0, count,
                 readers.empty() ? " none" : readers.c_str());
}

// Test hook (DC_COOP_TEST_EVENT_POINTS=1; coop-pt1106-batch): the town's map event points once, on its first walk step: each
// one's slot, kind, script event, place, reach and flags, and for a map event the script's ext calls ("ext:count") and
// whether either player may start it as their own (CoopWorldsPartnerRoomEvent: no story, nobody taken anywhere).
static void EventPointsForTest() {
    static const bool on = TestEnvOn("DC_COOP_TEST_EVENT_POINTS");
    COOP_LOCAL_FN(test) static int        said_map = -1;

    if (!on || EditMapInfo == nullptr || EdInteriorFlag != 0 || said_map == MapNo) {
        return;
    }
    // (coop-soakfix3: a row's fixture first, when it has one: before its load the town's parts have no frames for their doors yet)
    if (TestEnv("DC_STATE_LOAD_AT") != nullptr && !NetplayStateFileLoaded()) {
        return;
    }
    said_map = MapNo;

    const ED_EVENT_POINT *points = EditMapInfo->work.events.points;

    for (int i = 0; points != nullptr && i < EditMapInfo->event_count; i++) {
        const ED_EVENT_POINT &p = points[i];
        std::string           exts;

        if (p.event_type == ED_EVENT_POINT_EVENT && EdEventData != nullptr && p.side > 0) {
            for (int ext = 0; ext < 1200; ext++) {
                if (const int n = ScriptExtCalls(reinterpret_cast<const RS_PROG_HEADER *>(EdEventData), p.side, ext, nullptr, 0); n > 0) {
                    exts += " " + std::to_string(ext) + ":" + std::to_string(n);
                }
            }
        }
        std::fprintf(stderr, "coop-town: test: map %d point %d kind %d on %d event %d at (%.0f %.0f %.0f) reach %.0f parts %d flag %d dest '%.16s'%s%s\n", MapNo, i,
                     p.event_type, p.enabled, p.side, p.position[0], p.position[1], p.position[2], p.trigger_range[0], p.parts_no, p.completion_flag,
                     p.destination, exts.empty() ? "" : " exts", exts.c_str());
        if (p.event_type == ED_EVENT_POINT_EVENT && p.side > 0) {
            std::fprintf(stderr, "coop-town: test: map %d point %d event %d either player's own: %s\n", MapNo, i, p.side,
                         CoopWorldsPartnerRoomEvent(EdEventData, p.side) ? "yes" : "no");
        }
        CoopTownDoorWorldForTest(i, -1);
    }
}

// coop-six wave 5 (N1): players 3-6's town walkers (test seats only), outdoors: each in its own BodyScope (CurTown: g_towns, its blocks
// 150 up), its member loaded as her town body is (TownLoad), walked from its own agreed pad on the floor's axes through her walk's own
// move (TownBodyMove). No talks, doors, menus or exits yet: those run on a player's own copy (a copy per player: the star transport).
// coop-foldhooks (Jep 11-24, same rules for everyone): one place-at hook for players 2-6, in the walker's own step (its BodyScope's CurTown):
// DC_COOP_TEST_PLAYER_AT=P:X:Z (coop-six5's DC_COOP_TEST_SEAT_AT=P:X:Z, its old spelling, for 3-6 alone): once the state is loaded and the
// town walks, player P's town body to (X, Z), every copy alike, once (or at DC_COOP_TEST_HOOKS_AT's link tick).
static void PlayerAtForTest(int player) {
    static const char *const spec = TestEnv("DC_COOP_TEST_PLAYER_AT") != nullptr ? TestEnv("DC_COOP_TEST_PLAYER_AT") : TestEnv("DC_COOP_TEST_SEAT_AT");
    COOP_LOCAL_FN(test) static bool              put[coop::kMaxPlayers + 1] = {};
    int                      who = 0;
    float                    x = 0.0f, z = 0.0f, yaw = 0.0f;
    int                      read = 0;

    // (R3 S7b: with DC_COOP_TEST_HOOKS_AT=T, at link tick T on every copy alike instead of the state's load: a copy that joined late loads none)
    // (coop-townseat: DC_COOP_TEST_PLAYER_AT_AGAIN=1: again each time it stands, from its own record alone, so a copy that joins meanwhile does as the others)
    static const bool again = TestEnvOn("DC_COOP_TEST_PLAYER_AT_AGAIN");
    const bool        due = again ? CurTown().airborne == 0 && CurTown().has_ground : !put[player] && (HooksAtSet() ? HooksDue() : NetplayStateFileLoaded());

    if (spec == nullptr || player < 1 || player > coop::kMaxPlayers || CurTown().body == nullptr || !due || ::GameMode != ED_MODE_WALK) {
        return;
    }
    // (coop-sixlintdown: a list, "P:X:Z[:YAW],P:X:Z...", each player once: two walkers at mirrored spots)
    for (const char *at = spec; at != nullptr && *at != '\0'; at = std::strchr(at, ','), at = at != nullptr ? at + 1 : nullptr) {
        float px = 0.0f, pz = 0.0f, pyaw = 0.0f;
        int   pwho = 0;
        const int n = std::sscanf(at, "%d:%f:%f:%f", &pwho, &px, &pz, &pyaw);

        if (n >= 3 && TestSeatOf(pwho) == player) {
            who = pwho, x = px, z = pz, yaw = pyaw, read = n;
            break;
        }
    }
    if (read < 3 || who != player) {
        return;
    }
    put[player] = true;
    CurTown().pos[0] = x;
    CurTown().pos[2] = z;
    CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
    if (read == 4 && CurTown().body->frame != nullptr) { // (coop-sixlintdown: P:X:Z:YAW, its facing too)
        CurTown().body->frame->SetRotation(0.0f, yaw, 0.0f);
        CurTown().body->SetRotation(0.0f, yaw, 0.0f);
    }
    std::fprintf(stderr, "coop: test: player at: player %d put at (%.1f %.1f), link tick %lld\n", player, x, z, (long long) NetplayLinkTick());
    std::fflush(stderr); // (coop-v04-townsum: a row reads it as the copies part; unflushed, it came out only at the game's close)
}

// coop-foldhooks (Jep 11-24, same rules for everyone): one talk-spot hook for players 2-6, in the walker's own step (its BodyScope's
// CurTown): it was the seats' (SeatTalkSpotForTest, 3-6) and player 2's own (IndoorTalkSpotForTest's, her room alone).
// DC_COOP_TEST_SEAT_TALK=P (coop-six5; P 2-6): once the state is loaded (or DC_COOP_TEST_HOOKS_AT's tick) and the town walks, player P's town
// body is put 9 in front of the town's first villager set up (drawn for the test), facing it, so its Cross talks to it; with
// DC_COOP_TEST_SEAT_TALK_ROOM=1 in a room's walk instead (the room's first villager drawn, the mayor in i01h06). Every copy alike, once.
// DC_COOP_INDOOR_TALK_SPOT=K (coop-hertalk; its spelling names player 2): linked and together in a room, at its Kth step there ("loaded": its
// first step once a state file is put back), the same spot before the room's first villager drawn; once a room.
static void TalkSpotForTest(int player) {
    static const int         want = TestEnvInt("DC_COOP_TEST_SEAT_TALK", 0);
    static const bool        want_room = TestEnvInt("DC_COOP_TEST_SEAT_TALK_ROOM", 0) != 0;
    static const char *const room_spot = TestEnv("DC_COOP_INDOOR_TALK_SPOT");
    COOP_LOCAL_FN(test) static bool              done[coop::kMaxPlayers + 1] = {};
    COOP_LOCAL_FN(test) static bool              room_done[coop::kMaxPlayers + 1] = {};
    COOP_LOCAL_FN(test) static char              room_of[coop::kMaxPlayers + 1][16] = {};
    COOP_LOCAL_FN(test) static int               steps[coop::kMaxPlayers + 1] = {};

    if (player < 2 || player > coop::kMaxPlayers) {
        return;
    }
    const bool indoors = EdInteriorFlag != 0;

    // (the walker's own steps in this room: a room of its own starts them, and the room's spelling's once, again)
    if (indoors && std::strncmp(room_of[player], EdInteriorName, sizeof room_of[player]) != 0) {
        std::snprintf(room_of[player], sizeof room_of[player], "%s", EdInteriorName);
        steps[player] = 0;
        room_done[player] = false;
    }
    if (indoors) {
        steps[player]++;
    }
    const bool on_load = room_spot != nullptr && std::strcmp(room_spot, "loaded") == 0;
    // (DC_COOP_INDOOR_TALK_SPOT: the hook player's, its old spelling; DC_COOP_TEST_SEAT_TALK=P names any player)
    const bool by_room = room_spot != nullptr && player == HookPlayer() && indoors && !room_done[player] &&
                         (on_load ? NetplayStateFileLoaded() : steps[player] >= std::atoi(room_spot));
    const bool by_seat = want == player && !done[player] && indoors == want_room && (HooksAtSet() ? HooksDue() : NetplayStateFileLoaded()) && Linked() &&
                         (indoors ? CoopTownIndoorWalks() : ::GameMode == ED_MODE_WALK);

    if ((!by_room && !by_seat) || CurTown().body == nullptr || CoopWorldsPairApart()) {
        return;
    }
    for (int i = 0; i < 10; i++) {
        CNPCharacter &villager = EdVillager[i];

        if (villager.initialized == 0 || villager.villager_id < 0 || (indoors && villager.draw_enabled == 0)) {
            continue;
        }
        villager.draw_enabled = true;
        // (DC_QUEST_TEST_AT_TALK=N:QUEST:STAGE: that villager is Norune's N to the quests, and QUEST at STAGE, on every copy)
        if (const int npc = CoopWorldsTestQuestAtTalk(); npc >= 0) {
            villager.villager_id = npc;
        }

        sceVu0FVECTOR him;
        sceVu0FVECTOR rot;

        villager.GetPosition(him);
        villager.GetRotation(rot);
        // before him, the way he faces (his talk needs the talker in front of him, EdSearchNearNPC)
        sceVu0FVECTOR to = {him[0] + 9.0f * std::sin(rot[1]), him[1], him[2] + 9.0f * std::cos(rot[1]), 1.0f};
        const float   yaw = std::atan2(him[0] - to[0], him[2] - to[2]);

        sceVu0CopyVector(CurTown().pos, to);
        CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
        CurTown().body->frame->SetRotation(0.0f, yaw, 0.0f);
        CurTown().body->SetRotation(0.0f, yaw, 0.0f);
        done[player] = done[player] || by_seat;
        room_done[player] = room_done[player] || by_room;
        if (indoors) {
            std::fprintf(stderr, "coop: test: indoor talk spot in %s at step %d: player %d to (%.1f %.1f %.1f) facing %.2f, before villager %d at (%.1f %.1f %.1f), link tick %lld\n",
                         EdInteriorName, steps[player], player, to[0], to[1], to[2], yaw, i, him[0], him[1], him[2], (long long) NetplayLinkTick());
        } else {
            std::fprintf(stderr, "coop: test: talk spot in the town: player %d to (%.1f %.1f %.1f) facing %.2f, before villager %d at (%.1f %.1f %.1f), link tick %lld\n",
                         player, to[0], to[1], to[2], yaw, i, him[0], him[1], him[2], (long long) NetplayLinkTick());
        }
        std::fflush(stderr);
        return;
    }
}

// coop-six5 (indoor seats): a seat's body on a side of a door it was not on (the whole group in or out together): a free spot round Toan as
// PlaceBesideToan finds hers with no spot on his level (rings round him, the ground at his height or below within reach, off any town event's
// ground, its ground steady, not past a wall from him), clear of him and of every body already stood this tick (player 2's, the seats before
// it), each seat starting its search at its own way round him. Every copy alike (the walk's state).
static void SeatPlaceRound(int player, const char *why) {
    sceVu0FVECTOR at;
    sceVu0FVECTOR rotation;

    // coop-foldwalk: player 2 crossing into a room steps in ahead of Toan, or where her own copy had her at a merge in it (PlaceInRoom: her
    // room stand, g_indoor's, the indoor fold's); players 3-6 take the free spot round him below.
    // (coop-seat3r2: the pair partner, whose room stand g_room_stand is (TownMergedIndoors), at any number: a joiner at seat 3 took a spot
    // round Toan instead, and walked from another place. DC_COOP_MUTATE=room_place_two (twin): player 2 by number, as before.)
    const bool stepper = Mutated("room_place_two") ? player == 2 : player == TownBesidePlayer(); // sixlint: the twin's old rule
    if (EdInteriorFlag != 0 && stepper) { // her room stand and step-ahead (PlaceInRoom)
        PlaceInRoom();
        std::fprintf(stderr, "seats: player %d placed %s at (%.1f %.1f %.1f), link tick %lld\n", player, why, CurTown().pos[0], CurTown().pos[1],
                     CurTown().pos[2], (long long) NetplayLinkTick());
        return;
    }

    Chara->GetPosition(at);
    Chara->GetRotation(rotation);
    float spot[3] = {at[0], at[1], at[2]};
    // coop-samerules: player 2's rule (out of a building: SpotBesideToan, her PlaceBesideToan's) and the one free-spot search round him
    // (FreeSpotRoundToan) in a room, where player 2's own step-ahead place is still hers (PlaceInRoom: g_indoor's, till the indoor fold).
    // DC_COOP_MUTATE=seat_place_own_search (twin): the free spot round him outdoors too, as before.
    bool found = true;

    if (EdInteriorFlag == 0 && !Mutated("seat_place_own_search")) {
        // (coop-foldwalk: PlaceBesideToan's own: the same spot, SpotBesideToan, and its line, "coop: P<n> placed beside Toan (...)")
        PlaceBesideToan(why);
        std::copy(CurTown().pos, CurTown().pos + 3, spot);
    } else {
        found = FreeSpotRoundToan(player, at, rotation[1], spot);
    }
    CurTown().pos[0] = spot[0];
    CurTown().pos[1] = spot[1];
    CurTown().pos[2] = spot[2];
    CurTown().pos[3] = 1.0f;
    CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
    CurTown().airborne = 0;
    CurTown().has_ground = false;
    CurTown().body->frame->SetPosition(CurTown().pos);
    CurTown().body->frame->SetRotation(0.0f, rotation[1], 0.0f);
    CurTown().body->SetPosition(CurTown().pos);
    CurTown().body->SetRotation(0.0f, rotation[1], 0.0f);
    std::fprintf(stderr, "seats: player %d placed %s at (%.1f %.1f %.1f)%s, Toan at (%.1f %.1f %.1f), link tick %lld\n", player, why, spot[0], spot[1], spot[2],
                 found ? "" : " (on Toan: no free spot round him)", at[0], at[1], at[2], (long long) NetplayLinkTick());
}

// coop-six5 (indoor seats): a seat's own room camera on its own copy, as hers (IndoorCamInit, IndoorCamStep), with its own marker and hold.
// (coop-samerules: the marker and its hold are each walker's own, Town::marker, hers too: no longer swapped in through g_indoor)
static void SeatIndoorCam(const InputPadState &pad, bool held) {
    if (!g_town_cam.ready || !g_town_cam.indoor || g_town_cam.map != MapNo) {
        IndoorCamInit();
    } else {
        IndoorCamStep(CameraPadOf(pad, held));
    }
}

// stand: the room's own event or door runs (Toan's, or a story scene): the seats stand where they are, as she does (CoopTownInteriorStep).
// coop-six6 (wave 4's 4h, N8): kCmdSeatStand, every copy of the group on its tick: player p's town body where its own copy has it as it comes
// back into the group (the host's word); its stand for a later (re)load on this map too (SpawnSetStandFor, the resync header's).
// (N8: arrivals spread round the arrival point: a stand on another body (two who came in by one door stand at its landing) takes a free spot
// round Toan instead, the seats' own search. DC_COOP_MUTATE=seat_stand_stacked (twin): on the other body, as it came.) R3 S11 town (Jep
// 11-29): every stand a walker takes, its stand word's (ApplySeatStand) and its load's (TownWalkerStep): the load's stood it on Toan.
static void SeatStandOffBodies(int player) {
    const TownWalker &seat = g_towns[player - 1];
    bool              on_body = false;

    if (Chara != nullptr && !Mutated("seat_stand_stacked")) {
        sceVu0FVECTOR toan;

        Chara->GetPosition(toan);
        on_body = GamePlayerHere() && SpawnOccupied(toan, seat.pos);
        for (int slot = 1; slot < player - 1 && !on_body; slot++) { // (coop-foldwalk: player 2's body and the seats' before it, one loop)
            on_body = g_towns[slot].visible && SpawnOccupied(g_towns[slot].pos, seat.pos);
        }
    }
    if (on_body && seat.body != nullptr && seat.body->frame != nullptr && (EdInteriorFlag != 0) == seat.indoor) {
        coop::BodyScope body(player - 1);

        SeatPlaceRound(player, "beside the body its stand fell on");
    }
}

// v0.4 item 14 (the six6 door-opener row, 12-05: after player 2 came back into its group in the mayor's house, players 2 and 3 stood within a
// unit of each other on the door's landing spot (33 5 -46), every copy alike): a merge by the stand word keeps each body where it was, and
// SeatStandOffBodies stepped the arriver off Toan and the seats numbered before it alone: a stayer on the landing spot (player 3, there
// first) was never moved, and the arriver, landed there by the same door, was checked against no seat numbered after it. Now on the
// merge's tick, on every copy (the group's state: every copy alike), the seats 2..6 in order, the arriver last: a body on a door's landing
// spot (where the next one in lands, the room's own data), on Toan or on a body already stood steps beside him by the seats' own search.
// DC_COOP_MUTATE=merge_no_step (twin): the arriver off Toan and the seats before it alone, as before (stacked).
static bool OnRoomLanding(const float *pos) {
    float     landings[16][3];
    const int count = EdInLandings(landings, 16);

    for (int i = 0; i < count; i++) {
        if (SpawnOccupied(landings[i], pos)) {
            return true;
        }
    }
    return false;
}

// (FreeSpotRoundToan's taken, while SeatsStandApart searches: a door's landing, or a body it has stood)
static const bool *g_stood_apart = nullptr;
COOP_LOCAL(g_stood_apart, "a search's own pointer, null between searches");
static bool StoodApartTaken(const float *spot) {
    if (EdInteriorFlag != 0 && OnRoomLanding(spot)) {
        return true;
    }
    for (const coop::PlayerNum other : coop::Joiners()) {
        if (g_stood_apart != nullptr && g_stood_apart[other.slot()] && SpawnOccupied(g_towns[other.slot()].pos, spot)) {
            return true;
        }
    }
    return false;
}

// (load: the arriver's body loaded at its stand after the word (TownWalkerLoad): it alone steps, off the others where they stand)
static void SeatsStandApart(coop::MaybePlayer arriver, bool load = false) {
    if (Chara == nullptr) {
        return;
    }
    sceVu0FVECTOR toan;
    bool          stood[coop::kMaxPlayers] = {};
    const bool    indoors = EdInteriorFlag != 0;

    Chara->GetPosition(toan);
    const auto step = [&](coop::PlayerNum player, bool moves) {
        const TownWalker &seat = g_towns[player.slot()];
        const bool        loading = load && arriver == player; // (its body loading now: not shown till its next step)

        if ((!seat.visible && !loading) || seat.body == nullptr || seat.body->frame == nullptr || seat.indoor != indoors) {
            return;
        }
        if (!moves) {
            stood[player.slot()] = true;
            return;
        }
        bool on = (indoors && OnRoomLanding(seat.pos)) || (GamePlayerHere() && SpawnOccupied(toan, seat.pos));

        for (const coop::PlayerNum other : coop::Joiners()) {
            on = on || (stood[other.slot()] && SpawnOccupied(g_towns[other.slot()].pos, seat.pos));
        }
        if (on) {
            coop::BodyScope body(player.slot());
            sceVu0FVECTOR   rotation;
            float           spot[3] = {toan[0], toan[1], toan[2]};

            // (the seats' free spot round Toan, each from its own way round him, and off every landing and body already stood: the step-ahead
            // place of the player beside him (SeatPlaceRound's PlaceInRoom) took the spot player 3 had just stepped to)
            Chara->GetRotation(rotation);
            g_stood_apart = stood;
            const bool found = FreeSpotRoundToan(coop::CurSlot() + 1, toan, rotation[1], spot, StoodApartTaken);

            g_stood_apart = nullptr;
            BodyToStand(found ? spot : CurTown().pos, rotation[1]);
            std::fprintf(stderr, "seats: player %d stepped off the landing and the bodies there%s to (%.1f %.1f %.1f)%s, link tick %lld\n", coop::CurSlot() + 1,
                         arriver == player ? " (it came in last)" : "", CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], found ? "" : " (no free spot: stays)",
                         (long long) NetplayLinkTick());
        }
        stood[player.slot()] = true;
    };
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (arriver != p) {
            step(p, !load);
        }
    }
    if (arriver.has()) {
        step(arriver.get(), true);
    }
}

static void ApplySeatStand(int sender, const NetCommand &command, std::int64_t tick) {
    const int player = command.a & kSeatStandWho;

    // (coop-stayer36, v0.3 same rules: player 2 too, its town body slot 1, in a town: the word for it comes from a town alone)
    if (sender != 1 || !(player >= 2 && player <= coop::kMaxPlayers)) { // (coop-stayer36: player 2 too, its town body slot 1)
        return;
    }
    // coop-six6 (C3, the floor rejoin): on a floor (a & 16), the player's body there, every copy alike, where its own copy has it (its own
    // entrance played on its copy as it arrived); not a town stand. DC_COOP_MUTATE=seat_floor_stand_off (twin): left where the group had it.
    if ((command.a & kSeatStandFloor) != 0) {
        if (mode != GAME_MODE_DUNGEON || Mutated("seat_floor_stand_off")) {
            return;
        }
        coop::BodyScope body(player - 1);
        coop::Partner  &seat = coop::CurBody();

        seat.pos[0] = (float) (std::int16_t) command.b;
        seat.pos[1] = (float) (std::int8_t) ((command.c >> 16) & 0xFF);
        seat.pos[2] = (float) (std::int16_t) (command.c & 0xFFFF);
        seat.pos[3] = 1.0f;
        seat.velocity[0] = seat.velocity[1] = seat.velocity[2] = 0.0f;
        // (it stands on this floor now: a load of its body after this word, its first here on a copy that had it on the last floor, keeps
        // the place, as a reload on its floor does; placed beside player 1 instead, the copies parted by which came first)
        if (UserStatus != nullptr) {
            seat.load_floor = selectMapNo * 256 + UserStatus->cur_floor;
        }
        if (seat.chara != nullptr && seat.chara->frame != nullptr) {
            seat.chara->frame->SetPosition(seat.pos);
            seat.chara->frame->SetRotation(0.0f, (float) ((command.c >> 24) & 0xFF) / 256.0f * 2.0f * 3.14159265f, 0.0f);
        }
        std::fprintf(stderr, "seats: player %d stands on the floor where its own copy had it, (%.0f %.0f %.0f), at link tick %lld\n", player, seat.pos[0],
                     seat.pos[1], seat.pos[2], (long long) tick);
        return;
    }
    coop::SpawnStand stand;

    stand.set = true;
    stand.pos[0] = (float) (std::int16_t) command.b;
    stand.pos[1] = (float) (std::int8_t) ((command.c >> 16) & 0xFF);
    stand.pos[2] = (float) (std::int16_t) (command.c & 0xFFFF);
    stand.yaw = (float) ((command.c >> 24) & 0xFF) / 256.0f * 2.0f * 3.14159265f;
    stand.map = (command.a & kSeatStandIndoor) != 0 ? (MapNo | coop::kIndoorStand) : MapNo;
    const coop::MaybePlayer who = coop::PlayerFromWire(player);

    coop::SpawnSetStandFor(who, stand, "its own copy's, the group's word");

    TownWalker &seat = g_towns[player - 1];

    {
        coop::BodyScope body(player - 1); // (coop-foldstands: the one apply, in its body's scope)

        SetBodyIndoors((command.a & kSeatStandIndoor) != 0); // (coop-stayer36: its side of the door as BodyIndoors reads it)
        BodyToStand(stand.pos, stand.yaw);
    }
    std::fprintf(stderr, "seats: player %d stands where its own copy had it, (%.0f %.0f %.0f), at link tick %lld\n", player, stand.pos[0], stand.pos[1],
                 stand.pos[2], (long long) tick);

    if (Mutated("merge_no_step")) {
        SeatStandOffBodies(player);
    } else {
        SeatsStandApart(who);
    }
}

// (coop-six6 C3: registered at start, not from the town's seat step: a session on a floor takes the host's word too)
[[maybe_unused]] static const bool g_seat_stand_handler = (NetplaySetCommandHandler(kCmdSeatStand, ApplySeatStand), true);
COOP_CONST(g_seat_stand_handler, "a message handler's id, set once at the start");

// coop-threefaults (DCO-1002's class, whole): the place a state set gives a body is for a load the group does not make: it had the body loaded at
// the take. A player who comes into the lockstep after the take was out of it then, gone or only catching up, the pair's partner or not: every copy
// loads them as they come in, at their stand, and spends it. A copy that took the state in between kept the set's place for that load, so they stood
// elsewhere on that copy alone and their stand stayed set there (OUT OF SYNC). The place is dropped here instead, on the tick they come in. (This
// copy's own player is out at its own take, always: its place is the set's. With no stand set and the player not gone, the place is all there is.)
// DC_COOP_MUTATE=come_in_at_set_place (twin): kept.
static bool GoneAtTake(coop::PlayerNum player); // (below, beside the state set's town record)
void CoopTownPlayersComeIn(std::uint8_t players) {
    if (Mutated("come_in_at_set_place")) {
        return;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        TownWalker &seat = g_towns[p.slot()];
        const bool  join = g_join_place && p.slot() == g_join_place_slot;

        if ((players >> p.slot() & 1) == 0 || seat.loaded >= 0 || p == coop::LinkPlayer() || (!seat.place_given && !join) ||
            (!coop::SpawnStandFor(p).set && !GoneAtTake(p))) {
            continue;
        }
        seat.place_given = false;
        g_join_place = g_join_place && !join;
        std::fprintf(stderr, "seats: a player (the players in %02x) comes in after the state this copy took: loaded at its stand, not at the set's place, at link tick %lld\n",
                     1 << p.slot(), (long long) NetplayLinkTick());
    }
}

// coop-v04-landreds (test_fishing's catch-up row, OUT OF SYNC on g_stands at every compare past her return): a player taken back into the
// lockstep whose town body this copy kept loaded through its time out (a catch-up's player is not gone: its body stays, she fishes on) has
// no load here to spend the stand the group's word set (ApplySeatStand, which stood the body there already). Its own copy takes the stand
// at its J (netplay_catchup: landed in place), a copy that let the body go takes it at the body's load; this copy kept it set for good.
// Taken here, at the return's member step, on the members command's tick on every copy of the group, for whichever player comes in.
// DC_COOP_MUTATE=return_stand_kept (twin): kept, as before.
static void ReturnStandSpent(const coop::Transition &t) {
    if (t.kind != coop::StepKind::Return || t.back != coop::ReturnPart::Members) {
        return;
    }
    CoopTownPlayersComeIn(t.players);
    for (const coop::PlayerNum p : coop::Joiners()) {
        const TownWalker &seat = g_towns[p.slot()];
        coop::SpawnStand  stand;

        if ((t.players >> p.slot() & 1) != 0 && seat.loaded >= 0 && seat.body != nullptr && !Mutated("return_stand_kept") &&
            (coop::SpawnTakeStandFor(p, MapNo, &stand) || coop::SpawnTakeStandFor(p, MapNo | coop::kIndoorStand, &stand))) {
            std::fprintf(stderr, "seats: a player back in the lockstep (the players in %02x) with its town body loaded here: its stand (%.0f %.0f %.0f) taken, no load to come\n",
                         (unsigned) t.players, stand.pos[0], stand.pos[1], stand.pos[2]);
        }
    }
    coop::StepDid();
}
COOP_STEP(Return, Member, ReturnStandSpent);

// A walker's member's body loaded, at its place: in its BodyScope.
static bool TownWalkerLoad(int player, int chara) {
    // coop-seattwo: a joiner's first load of a body the group has already (its place the state set's): the group's copies load nothing, so its stand
    // is not spent here either. It was: player 2 back from a house, then player 3 joined: OUT OF SYNC at its first sum, and player 2 stood where they
    // had come out. DC_COOP_MUTATE=join_load_spends_stand (twin): as before.
    const bool kept = CurTown().loaded < 0 && (CurTown().place_given || (g_join_place && coop::CurSlot() == g_join_place_slot)) &&
                      !Mutated("join_load_spends_stand");
    // coop-sixdesync (test_sixperf back_to_town_with_six, 1 run in 3 since before 12-04: OUT OF SYNC at 120, player 2's stand record and the
    // last bits of her height apart): the stand the host sets as a town merge starts (StandForMerge) is the merge's, taken on the merge's tick
    // on both copies (TownMergedOutdoors). The host, still apart, loaded her body as the catch-up's lockstep played: that load spent the stand
    // and stood her off Toan by the seats' search, on his copy alone; at the merge his copy then had no stand, hers placed her by its own (and
    // kept the record). A load before the merge leaves it now. DC_COOP_MUTATE=merge_stand_at_load (twin): spent by that load, as before.
    const bool merge_due = CoopWorldsApart() && !Mutated("merge_stand_at_load");
    // (issue 333) Nor does a load of a body that stands in this town already: what makes it load again is this copy's own (its texture block found
    // empty), and TownLoad keeps its place. A merge's stand is left unspent on both copies (TownMergedOutdoors places the body itself), so after
    // player 2 came out of a house such a load put it back at the house's door on one copy alone: OUT OF SYNC.
    const bool again = CurTown().loaded >= 0 && CurTown().map == MapNo && CurTown().body != nullptr && CurTown().body->frame != nullptr;

    if (!TownLoad(chara)) {
        CurTown().loaded = -1;
        return false;
    }
    std::fprintf(stderr, "seats: player %d's town body loaded as member %d (blocks %d %d)\n", player, chara, PartnerTextureBlock(),
                 PartnerWeaponBlock());
    // coop-six6 (4h, N8/S3): its stand on this map (the group's word as it came back, or a resync's header): there, not where the load put it
    if (coop::SpawnStand seat_stand; !kept && !merge_due && !again && CurTown().body != nullptr && coop::SpawnTakeStandFor(coop::PlayerFromWire(player), EdInteriorFlag != 0 ? (MapNo | coop::kIndoorStand) : MapNo, &seat_stand)) {
        CurTown().indoor = EdInteriorFlag != 0;
        BodyToStand(seat_stand.pos, seat_stand.yaw); // (coop-foldstands: the one apply)
        std::fprintf(stderr, "seats: player %d's town body at its stand (%.0f %.0f %.0f) after its load\n", player, seat_stand.pos[0], seat_stand.pos[1],
                     seat_stand.pos[2]);
        // (v0.4 item 14: and off the door's landing and every body there, not only those numbered before it: player 2's load at its stand
        // after its return's word stood it back on the landing, player 3 beside it. DC_COOP_MUTATE=merge_no_step (twin): as before)
        if (!Mutated("load_stand_stacked") && !Mutated("merge_no_step")) {
            SeatsStandApart(coop::BodyPlayerNo(), true);
        } else if (!Mutated("load_stand_stacked")) { // (R3 S11 town: off Toan and the bodies before it. DC_COOP_MUTATE=load_stand_stacked (twin): on them)
            SeatStandOffBodies(player);
        }
    }
    return true;
}

// coop-groupmeet (players 2-4 after a game over, 12-04: OUT OF SYNC 43 ticks after player 4 came into the time of day's scene): a body its own
// scene, event or talk holds is taken where it stands, and its walk's step, which loads it, is not run. On the copy of a player who had played with
// it before and came back during it, the body was let go and never loaded again: its place, as the state set gave it, was written over by the old
// body's (0 0 0). Loaded first, at that place. DC_COOP_MUTATE=held_body_unloaded (twin): not loaded, as before.
static void HeldBodyLoad(int player) {
    coop::BodyScope scope(player - 1);

    if (CurTown().loaded < 0 && TownBodyPlays(player) && TownBodyMember(player - 1) >= 0 && !Mutated("held_body_unloaded")) {
        TownWalkerLoad(player, TownBodyMember(player - 1));
    }
}

// coop-foldwalk (Jep 11-24, same rules for everyone; review-1123-fold-fable: "fold player 2 INTO the seat loop", "PartnerStep's WALK half"):
// one town walk for players 2-6, in the walker's own BodyScope: its member's body loaded, its side of a door, its pad and holds, its ring,
// its camera, the test hooks, its move. Player 2's own prologue (PartnerStep) says whether her walk is due; what stays hers is by the game's
// ports (her pad, steer and camera are the second port's, couch too) or marked (her room's stand and counts, g_indoor's: the indoor fold's).
// coop-townlook (Jep 12-05: "P2 can't enter first person in town"; root 1: players 2-6 walk by this copy of EdMoveChara, which had no
// first-person look): retail's look outdoors, for the walker in scope, as EdMoveChara runs Toan's. Its R2's press (PadDown(2), not while
// fishing) turns it on, the eye the way the body faces (InitEyeCamera), or off; while on, its left stick turns the eye (EyeCamera: 0.02 a
// tick, up to 0.65 and down to -1) and the body stands (EdMoveChara walks it only out of the view outdoors); its Cross starts nothing
// (CoopTownWalkerLooks: retail's acts outdoors wait for viewMode 0). Its pad is the agreed one, so every copy steps it alike; its own copy
// draws from its eye (OwnTownView) and leaves its body out (DrawTownBody), as retail's view hides Toan on his screen. Indoors none yet (the
// room's view walks: its own row). held: its menu, pause or Georama has its pad (no press, no turn). DC_COOP_MUTATE=town_look_host_only
// (twin): no look for players 2-6, as before.
static void TownLookStep(int player, const InputPadState &pad, bool held, bool indoors) {
    TownWalker &me = CurTown();
    const bool r2 = (pad.buttons & kInputR2) != 0;
    const bool pressed = r2 && !me.view_r2;

    me.view_r2 = r2;
    if (indoors || me.body == nullptr || me.body->frame == nullptr || Mutated("town_look_host_only")) {
        me.view = 0;
        return;
    }
    if (pressed && !held && !CoopFishingOn(player - 1)) {
        me.view = me.view == 0 ? 1 : 0;
        if (me.view != 0) {
            float facing[4] = {};

            me.body->frame->GetRotation(facing);
            me.view_h = facing[1];
            me.view_v = 0.0f;
            me.view_map = MapNo;
        }
        std::fprintf(stderr, "coop-town: player %d's first-person look %s at link tick %lld, heading %.3f\n", player, me.view != 0 ? "on" : "off",
                     (long long) NetplayLinkTick(), me.view_h);
    }
    if (me.view == 0 || held) {
        return;
    }
    constexpr float kTurnRate = 0.02f;
    constexpr float kPi = 3.14159265f;
    const float     stick_x = Stick(pad.left_x);
    const float     stick_y = -Stick(pad.left_y);

    if (stick_x != 0.0f) {
        me.view_h -= stick_x * kTurnRate;
        me.view_h += me.view_h < -kPi ? 2.0f * kPi : me.view_h > kPi ? -2.0f * kPi : 0.0f;
    }
    if ((stick_y > 0.0f && me.view_v < 0.65f) || (stick_y < 0.0f && me.view_v > -1.0f)) {
        me.view_v += stick_y * kTurnRate;
    }
}

bool CoopTownWalkerLooks(int player) {
    return player >= 2 && player <= coop::kMaxPlayers && g_towns[player - 1].view != 0 && EdInteriorFlag == 0;
}

static void TownWalkerStep(int player, bool stand) {
    bool room_event = false; // (its own room event: the room's one script engine on its talker's record)

    if (EdInteriorFlag != 0) {
        TalkerFor talker(player);
        room_event = g_room_event.on;
    }
    coop::BodyScope scope(player - 1);
    const int       slot = player - 1;
    const int       chara = TownBodyMember(slot); // (coop-foldwalk: the members' table, player 2's TownMember too)
    // (coop-onepath S6: its camera is its own copy's, every walker alike (player 2's stepped on every linked copy before, by the game's
    // second port); a camera's own controller (CameraPadOf) on that copy, the agreed pad while held)
    const bool      own = Linked() && coop::LinkPlayer() == coop::BodyPlayerNo();

    CurTown().visible = false;
    CurTown().stood = false; // coop-samerules: its presence is its step's own mark (TownBodyPresent), as player 2's
    // coop-six5 (indoor seats): in a room too, when the whole group went in together (no worlds apart: wave 4's splits take one player in
    // alone). DC_COOP_MUTATE=seats_outdoors_only (twin): outdoors only, as before. (coop-foldwalk: apart as player 2's, PartnerApart: a
    // merge's stayer and a star replay play the group's)
    if (chara < 0 || (EdInteriorFlag != 0 && (PartnerApart() || Mutated("seats_outdoors_only")))) {
        return;
    }
    DropTownBlockForTest(player); // coop-samerules test hook
    // coop-townlook: a new town starts out of the look (EdMoveCharaInit). coop-soak3seed4 (the v0.3 release soak, seed3 4: player 2's look on
    // since tick 274, player 3 joined at 2117; its copy loaded player 2's body afresh, its `map` -1, and turned the look the state set gave it
    // off, so player 2's stick walked her there and looked on the others: OUT OF SYNC at 3000): by the look's own town, which every copy has
    // alike. DC_COOP_MUTATE=look_reset_by_load (twin): by this copy's body load, as before.
    if (Mutated("look_reset_by_load") ? CurTown().map != MapNo : CurTown().view != 0 && CurTown().view_map != MapNo) {
        CurTown().view = 0;
    }
    if ((CurTown().loaded != chara || CurTown().map != MapNo || BlockEmptyNow()) && !TownWalkerLoad(player, chara)) {
        return;
    }
    if (CurTown().body == nullptr) {
        return;
    }
    // (in or out of a building since its last step: a free spot round Toan on this side of the door, and its camera afresh)
    // (coop-foldwalk: its side by TownBodyIndoor, every walker's Town::indoor)
    if (TownBodyIndoor(slot) != (EdInteriorFlag != 0)) {
        TownBodyIndoorSet(slot, EdInteriorFlag != 0);
        CurTown().indoor = EdInteriorFlag != 0;
        CurTown().marker = -1;
        CurTown().marker_hold = 0;
        SeatPlaceRound(player, CurTown().indoor ? "in the room" : "out of a building");
        g_town_cam.ready = false;
    }
    const bool indoors = TownBodyIndoor(slot); // (coop-foldwalk: its side of a door)
    // (coop-onepath S3: every walker's lane, players 2-6 (its menu's and a scene's holds are the routing's); with no link its own controller,
    // the couch's input edge. Player 2 read the routing's port 1, players 3-6 their bare agreed pads.)
    InputPadState pad = {};
    if (!NetplayJoinerPad(coop::BodyPlayerNo(), pad)) { // (its body's scope above: player)
        pad = NetplayCouchPad(coop::BodyPlayerNo());
    }
    // coop-gatepopup test hook (DC_WORLDS_TEST_QUESTION_STICK=1, every copy): its stick held right while a door's call is open (coop-foldwalk:
    // every walker's).
    // coop-six5 (N4, N5): a player in a menu of its own or its Georama stands (its pad is the menu's or the editor's), as player 2.
    // DC_COOP_MUTATE=seat_walks_in_menu (twin): walks on, as before. (Indoor seats: and through the room's own event or door.)
    // (coop-foldwalk: and player 2's holds, every walker's: its picker by the cave door, the cave door's act on it, a door's message or its own
    // message waiting for its Cross. DC_COOP_MUTATE=townmenu_walks, player 2's old twin: walks on in its menu too)
    const bool held = (((stand && indoors) || coop::PlayerInMenu(player) || CoopGeoramaWalkerBuilds(player) || CoopTownWalkerPaused(player)) &&
                       !Mutated("seat_walks_in_menu") && !Mutated("townmenu_walks")) ||
                      coop::TownDoorPickOpenFor(player) || CoopTownCaveActs(player) || coop::TownNoteHolds(player) || OwnMesHolds(player) ||
                      (CoopWorldsQuestionHolds(player - 1) && !Mutated("trade_two_only")); // (coop-six6: and a trade question of its own)
    // coop-six5 (N2, N7): in a talk, an event or fishing of its own, its body is the talk's or the event's (it turns, the script moves it,
    // the rod walks it): its place follows the body, as player 2's pose follows hers. DC_COOP_MUTATE=talk_partner_only (twin): walks on.
    // (Indoor seats: its own room event too.)
    if (!Mutated("talk_partner_only") && CurTown().body != nullptr &&
        (CoopTalkOn(player - 1) || CoopTownOwnTownEvent() == player || CoopEventSlotParked(player - 1) || CoopFishingOn(player - 1) || room_event)) {
        CurTown().body->GetPosition(CurTown().pos);
        CurTown().pos[3] = 1.0f;
        CurTown().visible = true;
        CurTown().stood = true;
        return;
    }
    if (held) {
        pad.left_x = pad.left_y = 128;
    }
    // coop-six6 (wave 6 leftovers): its own town character ring (D-pad Down, R3), as hers (StepTownWheel in its body's scope); its
    // stick stands while the ring has the pad. DC_COOP_MUTATE=wheel_two_only (twin): none.
    if (player == 2 || !Mutated("wheel_two_only")) { // (the twin: none for players 3-6, as before; player 2 always had one)
        InputPadState ring_pad = pad;

        if (held) {
            ring_pad = InputPadState{};
            ring_pad.connected = true;
        }
        coop::StepTownWheel(ring_pad, CurTown().loaded);
        if (coop::TownWheelHoldsPad(coop::PlayerFromWire(player))) {
            pad.buttons = 0;
            pad.left_x = pad.left_y = 128;
        }
    }
    TalkSpotForTest(player); // coop-foldhooks (every walker's)
    PlayerAtForTest(player); // coop-foldhooks (every walker's)
    TownLookStep(player, pad, held, indoors); // coop-townlook
    if (CurTown().view != 0) {
        pad.left_x = pad.left_y = 128; // (its stick looks: the body stands)
    }
    float lx = Stick(pad.left_x);
    float ly = Stick(pad.left_y);

    // coop-six5 F0b: a player with a copy of its own walks relative to the camera it saw (its steer, as hers: SteerAngle); its own copy
    // steps that camera (cameras are each copy's own). A test seat sends none: the floor's axes, as before.
    // (coop-onepath S3: every walker by its own lane's steer row (NetplaySteer's index k > 0: player k + 1's lane); with none, its camera on
    // its own copy, else the floor's axes. Player 2 read the second port's row. S6: every walker's camera steps on its own copy alone; player
    // 2's stepped on every linked copy, by the game's second port)
    const std::int32_t steer = NetplaySteer(player - 1);
    const float        angle = steer != kInputNoSteer ? (float) steer * (2.0f * 3.14159265f / 65536.0f) : own ? CoopTownPartnerCameraAngle() : 0.0f;
    if (own && indoors) {
        SeatIndoorCam(pad, held); // (its own copy's own room camera: the room's draw is from it, CoopTownView)
    } else if (own && CurTown().view == 0) { // (coop-townlook: retail steps its follow camera only out of the look)
        TownCamStep(CameraPadOf(pad, held));
    } else if ((!g_town_cam.ready || g_town_cam.map != MapNo) && !Mutated("fisher_seats_off")) {
        TownCamInit(); // (coop-six5 N7: a camera on every copy for its fishing's step to hold; its own copy's steps it, the others' stand)
    }
    // coop-doorfix: the cave door's act moves it (its refusal, its walk in); it is stepped and shown where it has it (coop-foldwalk: every
    // walker's)
    if (CaveActPartnerStep(player)) {
        return;
    }
    if (slot == coop::PlayerSlot(HookPlayer())) {
        g_indoor.stick[0] = lx; // coop-inbuild: the hook player's room debug line (IndoorDebugLog)
        g_indoor.stick[1] = ly;
    }
    float walk_x = lx, walk_y = ly;

    WalkToDoorForTest(player, walk_x, walk_y, angle); // coop-foldhooks (as player 2's)
    WalkToSpotForTest(player, walk_x, walk_y, angle); // coop-p2ground (its spelling's: player 2)
    WalkIntoForTest(player, walk_x, walk_y, angle);   // coop-p2collide (its spelling's: player 2)
    TownWalkIntoForTest(player, CurTown().pos, angle, walk_x, walk_y); // coop-samerules
    const float move_x = walk_x * cosf(angle) + walk_y * sinf(angle);
    const float move_z = walk_y * cosf(angle) - walk_x * sinf(angle);

    // coop-localfix2 test trace (DC_COOP_TEST_HER_TRACE=1): its step's inputs and place each tick, to diff the copies (coop-foldwalk: every
    // walker's, "her-trace" for player 2 as before)
    if (static const bool trace = TestEnv("DC_COOP_TEST_HER_TRACE") != nullptr; trace) {
        float facing[4] = {};

        CurTown().body->frame->GetRotation(facing);
        // (the hook player's line is "her-trace", DC_COOP_TEST_HER_TRACE's old name, as the tests read it)
        // (root1 step 10: lean, of the floor its last step landed on, which slows this tick's step (EdWalkPace); 1 in the air)
        WalkStepLast &last = g_walk_steps[slot];
        float         lean = 1.0f;

        if (last.landed != 0) {
            sceVu0FVECTOR normal;

            sceVu0Normalize(normal, last.normal);
            lean = std::fabs(normal[1]);
        }
        std::fprintf(stderr, "%s: tick %lld pos %.3f %.3f %.3f stick %.3f %.3f angle %.5f cam %d linked %d air %d facing %.4f motion %d speed %.3f lean %.5f\n",
                     player == HookPlayer() ? "her-trace" : "walker-trace", (long long) NetplayLinkTick(), CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], walk_x,
                     walk_y, angle, (int) g_town_cam.ready, (int) Linked(), CurTown().airborne, facing[1], (int) CurTown().body->motion_no, CurTown().body->motion_speed,
                     lean);
    }
    // (B seat runs, G6, Jep 12-01: the hook player's, the pair partner at any seat; it was player 2's slot by number, so at seat 3 the room's
    // step count never ran and no indoor warp hook fired: test_house's walk-out rows)
    const bool hooked = slot == coop::PlayerSlot(HookPlayer());

    TownBodyMove(walk_x, walk_y, move_x, move_z, hooked); // (TownBodyMove's debug line (TownDebugLog): the hook player's)
    if (hooked && indoors) { // (her room's step count and debug line (g_indoor's: the warps' tests))
        if (g_indoor.mode != 4) { // the warps count ticks out of the room's events (an event moves Toan as it likes)
            g_indoor.ticks++;
        }
        IndoorDebugLog();
    }
    if (NetplayLinkTick() % 60 == 0) {
        std::fprintf(stderr, "seats: tick %lld: player %d's town body at (%.2f %.2f %.2f) steer %d stick (%.3f %.3f) move (%.3f %.3f)\n",
                     (long long) NetplayLinkTick(), player, CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], (int) steer, lx, ly, move_x, move_z);
    }
}

// stand: the room's own event or door runs (Toan's, or a story scene): the walkers stand where they are, as she does (CoopTownInteriorStep).
// prologue: the town's prologue runs first (TownPrologueOnce, then each joiner's own, JoinerPrologue: its presence, the worlds layer's gates)
// and decides whose walk is due. Without it (the callers that step the joiner beside the game's player themselves: its own event, its door,
// Toan's event in a room), every other joiner whose body plays here walks.
// coop-onepath S6 (one path for every joiner 2-6): it was the pair partner's prologue (PartnerStepOfPair) and the link's seats walking
// without one. Twins: DC_COOP_MUTATE=pair_prologue_two_only: the prologue player 2's alone, the others walking without one, as before;
// walk_fold_skip_two: player 2 skipped in the loop; DC_NETPLAY_MUTATE=pair_partner_stands: the joiner beside never stepped.
static bool RoomDoorOpens(coop::PlayerNum player); // coop-door3 (below)
static void StepTownWalkers(bool stand = false, bool prologue = false) {
    if (prologue) {
        TownPrologueOnce();
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        const int  player = p.n(); // (TownWalkerStep still takes a number)
        const bool plays = TownBodyPlays(player);
        const bool beside = player == TownBesidePlayer();

        if (plays && RoomDoorOpens(p)) { // (coop-door3: it stands at its door, RoomDoorsStep)
            continue;
        }
        if (!prologue) {
            if (plays && !beside) {
                TownWalkerStep(player, stand);
            }
            continue;
        }
        if (!plays && !PresencePlays(p) && !LeaveFadeHolds(p)) { // (membership, every copy alike; the latch only on a lone copy: coop-onepath-putaway;
                                                                  // after its way out's fade: coop-onepath S7c)
            // (its town body put away on every copy while its player plays nowhere here: a body kept loaded on one copy and loaded afresh on
            // another parted their places at its join. It was player 2's slot alone, while another was the pair partner)
            coop::BodyScope body(p.slot());

            if (CurTown().loaded >= 0 || CurTown().visible) {
                std::printf("coop: player %d's town body put away: player %d plays nowhere here\n", player, player);
                CurTown().loaded = -1;
                CurTown().visible = false;
            }
            // (its side of a door is none either: a copy alone in a room marks the player beside it as in there (CoopTownInteriorStep), and one
            // left so took no place by the door as its player came in, on that copy alone: OUT OF SYNC in test_stayerany's house row under
            // DC_NETPLAY_PAIR_STAR. DC_COOP_MUTATE=away_side_kept (twin): kept, as before)
            if (!Mutated("away_side_kept")) {
                CurTown().indoor = false;
            }
            continue;
        }
        if ((player == 2 && Mutated("walk_fold_skip_two")) || (beside && NetplayMutated("pair_partner_stands"))) {
            continue;
        }
        if (player != 2 && Mutated("pair_prologue_two_only")) { // (the twin's: a joiner past player 2 walks without one, as the seats did)
            if (plays) {
                TownWalkerStep(player, stand);
            }
            continue;
        }
        bool due;
        {
            coop::BodyScope body(p.slot()); // (its own record: its presence, its fades)
            due = JoinerPrologue(p);
        }
        if (due && plays) {
            TownWalkerStep(player, stand);
        }
    }
}

// Their draw: the shadow, the body, its weapon, from their own blocks.

// The seats' town places, for the checksum's seats part (netplay.cpp SeatsHash): false off a town walk. from: the first slot asked
// (2: test seats; 1: real players past the pair partner, player 2 too when another is the partner).
// coop-mainreds1209: off a town walk by the game's mode, not by the walker's own mark: a walker stays marked shown on a floor its copy walked down
// to, and a copy that came there by a state set had none (test_hubload's player 1 back on a floor come to from town: OUT OF SYNC at 2220 on its
// seats part). DC_COOP_MUTATE=town_place_off_walk (twin): by the mark alone, as before.
bool CoopTownSeatPlace(int slot, float *pos, int from) {
    if (slot < from || slot < 1 || slot >= coop::kMaxPlayers || !g_towns[slot].visible || (mode != GAME_MODE_EDIT && !Mutated("town_place_off_walk"))) {
        return false;
    }
    std::memcpy(pos, g_towns[slot].pos, sizeof(float) * 3);
    return true;
}

// coop-fishing3: retail's fishing mode had no co-op step, so a catch there (a copy fishing apart: hers in town while he is in a
// house) reached the fisher's own record only when they stopped fishing or the pair merged, and apart the other copy heard of
// none of it till then (Jep 11-18's end-to-end catch check). Together the mode never stays (CoopFishingWalkIn). Cause: FishPoolsStep
// ran from CoopTownStep alone (the walk's and events' steps). DC_COOP_MUTATE=fishpools_not_while_fishing (twin): not here, as before.
static void FishBodiesClothStep(); // coop-gorofish (below)

void CoopTownFishingModeStep() {
    CoopPondTick(); // coop-pondfish: retail's own fishing mode (apart or alone): the town's ponds step as in its walk
    if (!Mutated("fishpools_not_while_fishing")) {
        coop::FishPoolsStep();
    }
}

// coop-samerules test trace (DC_COOP_TEST_TOWN_TRACE=1; review-1123-fold-fable: "a per-tick TownTrace(player) of one format"): once a town
// tick, after every walker's step, each town body of players 2-6 that plays here in one line, the same words for every player, so a test
// compares player 2 doing a thing with player 3 doing the same by numbers: shown, place, facing, motion, side of a door, frames drawn.
static void TownTrace(int player) {
    const int         slot = player - 1;
    const TownWalker &walker = g_towns[slot];
    float             facing[4] = {};

    if (walker.body != nullptr && walker.body->frame != nullptr) {
        walker.body->frame->GetRotation(facing);
    }
    // (coop-walls6: and its presence as the walls read it, the copy saying it, its stood mark and whether the group's copy set has it)
    std::fprintf(stderr, "town-trace: tick %lld player %d shown %d at (%.2f %.2f %.2f) facing %.3f motion %d indoor %d drawn %d present %d stood %d copyset %d copy p%d loaded %d map %d seatplays %d\n",
                 (long long) NetplayLinkTick(), player, walker.visible ? 1 : 0, walker.pos[0], walker.pos[1], walker.pos[2], facing[1],
                 walker.body != nullptr ? walker.body->motion_no : -1, TownBodyIndoor(slot) ? 1 : 0, g_town_draws[slot], TownBodyPresent(slot) ? 1 : 0,
                 walker.stood ? 1 : 0, NetplayCopyPlays(coop::PlayerFromWire(player)) ? 1 : 0, coop::LinkPlayer().n(), walker.loaded, walker.map, TownBodyPlays(player) ? 1 : 0);
    g_town_draws[slot] = 0;
}

static long long g_town_trace_apart = 0; // (TownTraceAll's ticks apart)
COOP_LOCAL(g_town_trace_apart, "a test's hook or line (this copy's)");

static void TownTraceAll() {
    static const bool on = TestEnvOn("DC_COOP_TEST_TOWN_TRACE");

    // (R3 S2b: a copy apart says its pair partner's body every 30 ticks of its own, as "town-trace-apart": shown and drawn where it stands)
    if (on && !Linked() && CoopWorldsPairApart() && ++g_town_trace_apart % 30 == 0) {
        const int partner = NetplayPairPartner();

        if (partner >= 2 && partner <= coop::kMaxPlayers) {
            std::fprintf(stderr, "town-trace-apart: tick %lld player %d shown %d drawn %d loaded %d\n", g_town_trace_apart, partner, g_towns[partner - 1].visible ? 1 : 0,
                         g_town_draws[partner - 1], g_towns[partner - 1].loaded);
            g_town_draws[partner - 1] = 0;
        }
    }
    if (!on || !Linked()) {
        return;
    }
    if (Chara != nullptr) { // (coop-walls6: Toan, whose walls are the other bodies)
        sceVu0FVECTOR toan;

        Chara->GetPosition(toan);
        std::fprintf(stderr, "town-trace: tick %lld toan at (%.2f %.2f %.2f) copy p%d\n", (long long) NetplayLinkTick(), toan[0], toan[1], toan[2],
                     coop::LinkPlayer().n());
    }
    for (int player = 2; player <= coop::kMaxPlayers; player++) {
        if (TownBodyPlays(player)) {
            TownTrace(player);
        }
    }
}

// coop-v03pt2-g1b test hook (DC_COOP_TEST_TOWN_MEMBER=<player>:<member>@<link tick>, players 1-6): at that link tick in a town, on every
// copy alike, that player holds that member, as a change on a floor (his ring, a trade) leaves it when the players come back to a town:
// the members' record keeps it while the town's game player stays retail's Toan (coop_prompt's member restore). Once.
void TownMemberForTest() {
    static const char *spec = TestEnv("DC_COOP_TEST_TOWN_MEMBER");
    COOP_LOCAL_FN(test) static bool        done = false;

    if (spec == nullptr || done || std::strchr(spec, ':') == nullptr || std::strchr(spec, '@') == nullptr ||
        NetplayLinkTick() < std::atoll(std::strchr(spec, '@') + 1)) {
        return;
    }
    done = true;
    const int  player = std::atoi(spec);
    const int  member = std::atoi(std::strchr(spec, ':') + 1);
    const bool took = coop::SetPick(player - 1, member, coop::MemberWhy::kTest);

    std::fprintf(stderr, "coop-town: test: player %d holds member %d in town at link tick %lld: %s\n", player, member, (long long) NetplayLinkTick(),
                 took ? "taken" : "refused");
}

void CoopTownStep() {
    struct TraceAfter { ~TraceAfter() { TownTraceAll(); } } trace_after; // coop-samerules (every way out of the step)
    BodiesGroundLightAtEnd lit; // coop-bodylight
    TownMemberForTest(); // coop-v03pt2-g1b (tests)
    coop::animload::Step(); // anim-next: a dev motion file on the own body (DC_COOP_ANIM_LOAD; off: nothing)
    coop::BagSizeStep(); // coop-bags
    coop::FishPoolsStep(); // coop-fishpools: the save's fishing record as the setting and the players in the game are now
    EventPointsForTest(); // coop-pt1106-batch
    CoopTownCamReadForTest(); // coop-issuesweep (class (f))
    CoopEventSlotsStep(); // coop-eventslots
    AtMapEventForTest();  // coop-pt1106-batch
    HerHeldCrossTrace(); // coop-menucross
    coop::StepTownNotes(); // coop-menucross
    DoorNotesStep();       // coop-cavehold
    CaveActsStep(); // coop-doorfix: a player's refusal or walk in at the cave door, beside the game
    CaveDoorSquares(); // coop-doorprompt
    CoopTownDoorFadeSaid(); // coop-doorfade
    // coop-localfix: DC_COOP_DOORTRACE=1: Toan's walk at a door, each tick it is in reach (event ready): its kind, his Cross
    // as the walk reads it, the key lock and her own menu (Jep's bar: his door must open whatever she has open).
    XiaoAlwaysJoined(); // coop-p2skin
    BodyBudgetForTest(); // coop-p1body
    GameBodyStep();      // coop-p1body

    // coop-camjump: after the game's walk step that follows the split (this copy's own walk runs the split, then this), how far
    // that step took the eye her screen was handed, and the circle it left (w-town-apart -SplitCam decides on this line).
    if (g_split_cam_check > 0 && ++g_split_cam_check > 2) {
        sceVu0FVECTOR now;

        g_split_cam_check = 0;
        MainCamera.GetPos(now);
        std::fprintf(stderr, "coop-town: the game camera's first step after the split moved her eye %.1f (distance %.1f height %.1f)\n",
                     DistVector(now, g_split_cam_eye), MainCamera.distance, MainCamera.height);
    }

    // coop-localfix (Jep's 2026-10-26 run: "leaving the dungeon made P2s game freeze"): gameTask is the dungeon loop's, and a
    // dungeon left by its way out leaves it at EXIT_FADE_WAIT (176) in the town, where everything that waits for "play" (the
    // merge's snapshot take, the checkpoints, the menus) waited for good. The town's walk puts it back to play on every copy
    // alike (each town tick).
    if (gameTask >= GAME_TASK_ESCAPE_INIT && gameTask <= GAME_TASK_EXIT_FADE_WAIT) {
        gameTask = GAME_TASK_PLAY;
    }

    g_indoor.on = false; // coop-inbuild

    // coop-machotalk: her own talk outdoors stands her (EdTalkMode turns her to the villager and steps her, CoopTownHerTalkStepIn),
    // shown where it has her, as in a room (CoopTownInteriorStep). coop-eventslots: her own event in her parked slot too (its main character).
    // coop-daytrans: or held while she watches the time of day's scene (her body stood by its tick, CoopDayTransTick).
    // (coop-joinload, daytrans2's owed item, design for three: by the body's player, kTownBodyPlayer, not a literal index)
    if ((g_room_events[kTownBodyPlayer - 1].on || CoopEventSlotParked(kTownBodyPlayer - 1) || CoopFishingOn(kTownBodyPlayer - 1) || CoopDayTransHoldsPlayer(kTownBodyPlayer)) && !CoopWorldsPairApart() &&
        TownOf(kTownBodyPlayer).body != nullptr) {
        HeldBodyLoad(kTownBodyPlayer);
        TownScopeIf body_player(kTownBodyPlayer); // (R3 S11 town: the town body's player, by its number as the line above)
        CoopFishingStepOthers(); // coop-eventslots: her own fishing, where her walk would run
        CurTown().body->GetPosition(CurTown().pos);
        CurTown().pos[3] = 1.0f;
        CurTown().visible = true;
        if (!Mutated("fisher_seats_off")) {
            StepTownWalkers(); // (coop-six5 N7: players 3-6 walk, talk and fish on through her own event or fishing)
        }
        return;
    }
    TownBoxWarpForTest(); // coop-townchest: test hook
    PartnerTownBox();     // coop-townchest: her Cross at a town chest
    MesHoldTraceForTest(); // coop-pt1111d: test trace
    StepTownWalkers(false, true); // coop-foldwalk: the town's prologue (coop-onepath S6: every joiner's), then every walker's walk (players 2-6)
    if (!Mutated("fisher_seats_off")) {
        CoopFishingStepOthers(); // coop-six5 (N7): players 3-6's own fishing (once a tick: player 2's own path may have stepped it)
    }
}

// coop-inbuild, coop-door3 (Jep 12-04, the same rules for everyone): a player 2-6's Cross at a door of the room (linked and together, the game's
// own test of a door from where they stand and the way they face): they go out by it alone, the others stay. As player 1's does (edit_in.cpp),
// the door opens on every copy first (CoopWorldsDoorWindowStart): they stand at it in its open motion, its sound, and as their screen is black
// their copy splits and goes out. A record a player: it was one, read from the lowest joiner's pad, so with three in a room player 3's Cross did
// nothing while player 2 was there, and a door opening stood everyone else. DC_COOP_MUTATE=no_indoor_door (twin): their Cross opens nothing
// indoors.
struct HerDoor {
    bool          on = false;
    bool          opened = false; // coop-dooranim: opened together to its end: they are through it, not stood beside it through a fade
    int           door = -1;
    int           ticks = 0;      // since their press
    int           sound = -1;
    int           motion = 0;     // coop-dooranim: Toan's motion for the door
    sceVu0FVECTOR pos = {};
    sceVu0FVECTOR rot = {};
};

HerDoor g_her_door[coop::kMaxPlayers];
COOP_SHARED(g_her_door);

// Whether player's (2-6) room door opens together now.
static bool RoomDoorOpens(coop::PlayerNum player) {
    return g_her_door[player.slot()].on && CoopWorldsDoorOpens(player);
}

// Its open motion, and the ticks into it.
static int RoomDoorMotion(coop::PlayerNum player, int &motion) {
    motion = g_her_door[player.slot()].motion;
    return g_her_door[player.slot()].ticks;
}

// As long as player 1's door of a room (edit_in.cpp): till its fade is black, ten ticks at least.
static bool RoomDoorDone(const HerDoor &door) {
    return door.ticks > std::max(10, CoopHouseDoorFadeFrames());
}

// This copy's own player's room door opening: its fade (0 clear to 128 black), drawn on this copy alone. The game's one fade is player 1's door's.
static int RoomDoorFade() {
    const coop::MaybePlayer own = coop::LinkPlayer();

    if (!own.joiner() || !RoomDoorOpens(own.get())) {
        return 0;
    }
    return std::min(128, g_her_door[own.get().slot()].ticks * 128 / CoopHouseDoorFadeFrames());
}

static void RoomDoorFadeDraw() {
    const int alpha = RoomDoorFade();

    if (alpha <= 0) {
        return;
    }
    for (int x = 0; x < 640; x += 64) {
        for (int y = 0; y < SCREEN_HALF_HEIGHT; y += 32) {
            MGFillBox(CRect_i_(x * 16, y * 16, 1024, 512), 0, 0, 0, alpha);
        }
    }
}

// Every door opening together, a tick on. True when this copy goes out by its own player's now. (left: a copy split off this tick.)
static bool RoomDoorsStep(bool &left) {
    for (const coop::PlayerNum p : coop::Joiners()) {
        HerDoor &door = g_her_door[p.slot()];

        if (!door.on) {
            continue;
        }
        if (!RoomDoorOpens(p)) {
            door.on = false; // (the room or the link changed)
            continue;
        }
        coop::BodyScope   scope(p.slot());
        CCharacter *const body = CurTown().body;

        door.ticks++;
        if (body != nullptr && body->frame != nullptr) {
            body->SetVelocity(CVector3_f_(0.0f, 0.0f, 0.0f));
            body->Step();
            body->ShadowStep();
            body->SetPosition(door.pos);
            body->frame->SetPosition(door.pos);
            body->SetRotation(door.rot[0], door.rot[1], door.rot[2]);
            body->frame->SetRotation(door.rot[0], door.rot[1], door.rot[2]);
            CoopDoorBodyFollow(body); // coop-dooranim
            body->ClothStep(0);
            sceVu0CopyVector(CurTown().pos, door.pos);
            CurTown().pos[3] = 1.0f;
            CurTown().visible = true;
            CurTown().stood = true;
        }
        if (door.ticks == CoopHouseDoorFadeFrames() * 40 / 100 && door.sound >= 0) {
            EdDoorOpenSe(door.sound, door.pos);
        }
        // (one copy a tick goes out: the next player's door waits for the tick after, player 1's goes first as its fade ends)
        if (!RoomDoorDone(door) || left || (CoopWorldsDoorOpens(coop::kHost) && EdFadeOutCheck() != 0)) {
            continue;
        }
        door.on = false;
        door.opened = !Mutated("dooranim_off");
        CoopWorldsDoorWindowEnd(p);
        left = true;
        if (!CoopWorldsLeaveBuildingBy(p)) {
            continue;
        }

        // Their own copy: its player takes their place (their camera too, as at player 1's door's split) and goes out by the door, its fade done.
        float at[3] = {};

        TownPlacePlayerAtPartner(at);
        EdFadeOut(1, 0.0f, 0.0f, 0.0f);
        EdFadeStep();
        EdInLeaveByDoor(door.door);
        std::fprintf(stderr, "coop-town: player %d goes out by the room's door %d after it opened together (link tick %lld)\n", coop::CurSlot() + 1, door.door, (long long) NetplayLinkTick());
        return true;
    }
    return false;
}

// Another player's door split this copy off as its own player's opened: it opens on, as a door of a copy alone.
static void RoomDoorGoesOnApart() {
    for (const coop::PlayerNum p : coop::Joiners()) {
        HerDoor &door = g_her_door[p.slot()];

        if (door.on && coop::OwnPlayer() == p && Chara != nullptr) {
            EdInOpenDoorBy(door.door);
            for (int i = 0; i < door.ticks; i++) {
                EdFadeStep();
            }
            std::fprintf(stderr, "coop-town: this copy's own room door %d opens on apart, %d ticks into it\n", door.door, door.ticks);
        }
        door.on = false;
    }
}

static bool RoomDoorGo(coop::PlayerNum player, int door, int number);

// Player's (2-6) Cross at a door of the room. True when this copy goes out now.
static bool RoomDoorPress(coop::PlayerNum player) {
    coop::BodyScope scope(player.slot());
    InputPadState   pad;
    const int       number = player.n(); // (its callees and lines still take a number)
    const bool      cross = NetplayJoinerPad(player, pad) && (pad.buttons & kInputCross) != 0; // (its own pad)
    bool           &cross_was = g_room_door_cross_was[player.slot()];
    const bool      pressed = cross && !cross_was;

    cross_was = cross;

    // coop-v04-townout (Jep's 12-08 playtest): its menu's way out of the room (retail's interior-out page), its close command's on every copy:
    // it alone goes out by the room's way in (EdInteriorJumpID, the door retail's interior-out leaves by), as by its own Cross at that door;
    // the others stay. It was read as a map jump: never taken in a room, and taken later by another copy as its own.
    if (CoopTownMenuTakeRoomOut(player)) {
        std::fprintf(stderr, "coop-town: player %d's menu takes them out of the room by its way in, door %d (link tick %lld)\n", number, EdInteriorJumpID,
                     (long long) NetplayLinkTick());
        std::fflush(stderr);
        return !RoomDoorOpens(player) && RoomDoorGo(player, EdInteriorJumpID, number);
    }

    if (!pressed || RoomDoorOpens(player) || !CurTown().visible || !TownBodyIndoor(player.slot()) || CurTown().body == nullptr || CurTown().body->frame == nullptr ||
        !CoopWorldsWalkerMayStart(number, nullptr, -1) || Mutated("no_indoor_door")) {
        return false;
    }
    if (g_room_events[player.slot()].on) { // (its own talk or event has its Cross)
        return false;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (g_room_events[p.slot()].on && !CoopTalkOn(p.slot())) { // (the room's one event: every door waits for its end, player 1's too)
            return false;
        }
    }

    sceVu0FVECTOR rotation;

    CurTown().body->frame->GetRotation(rotation);

    const int door = EdInDoorAt(CurTown().pos, rotation);

    if (CoopDebug()) {
        std::fprintf(stderr, "worlds: player %d's Cross indoors at (%.0f %.0f %.0f) facing %.2f: door %d\n", number, CurTown().pos[0], CurTown().pos[1], CurTown().pos[2],
                     rotation[1], door);
    }

    if (door < 0) {
        return false;
    }
    return RoomDoorGo(player, door, number);
}

// Player's (2-6) way out by the room's door (its Cross at it, or its menu's way out of the room). True when this copy goes out now.
static bool RoomDoorGo(coop::PlayerNum player, int door, int number) {
    coop::BodyScope scope(player.slot());
    HerDoor        &mine = g_her_door[player.slot()];

    // coop-pt1106-batch: together, the door opens on every copy first, the split as it ends (RoomDoorsStep).
    // (coop-reds1109: DC_COOP_MUTATE=herdoor_jumps, w-indoor-inleave-doorfade~twin, skips this door too: out at once, no door, as
    // before coop-housefade; it reached only the apart path below, which no longer runs while both are inside)
    if (!Mutated("herdoor_jumps") && CoopWorldsDoorWindowStart(player)) {
        mine.on = true;
        mine.opened = false;
        mine.door = door;
        mine.ticks = 0;
        mine.motion = EdInDoorOpenPose(door, mine.pos, mine.rot, &mine.sound);
        mine.pos[3] = 1.0f;
        CurTown().body->SetMotion(mine.motion <= 2 ? mine.motion : 0, 6); // (its body has the walk's motions only, coop-xiaopose; coop-dooranim draws it opening the door)
        std::fprintf(stderr, "coop-town: player %d opens the room's door %d together (link tick %lld): Toan's motion %d, she at (%.0f %.0f %.0f)\n", number, door,
                     (long long) NetplayLinkTick(), mine.motion, mine.pos[0], mine.pos[1], mine.pos[2]);
        return false;
    }

    if (!CoopWorldsLeaveBuildingBy(player)) {
        return false;
    }

    // coop-housefade (Jep's 2026-11-02 playtest: "if p1 and p2 are both in the house, p2 won't play the door opening animation
    // when leaving"): her copy, split from his here, went out on this tick with no door at all (no open, no fade, no sound).
    // Its player takes her place and her camera (as at his door's split), then opens the door as Toan's opens: the door's
    // place and facing, its open motion, the fade, its sound (EdInOpenDoorBy); the room's leave mode takes her out. Both going
    // out together (Toan beside her) leaves at once, as before. DC_COOP_MUTATE=herdoor_jumps (twin): out at once, as before.
    if (CoopWorldsPairApart() && NetplayJoins() && !Mutated("herdoor_jumps")) {
        float at[3] = {};

        TownPlacePlayerAtPartner(at);
        EdInOpenDoorBy(door);
        std::fprintf(stderr, "coop-town: player %d opens the room's door %d (link tick %lld): her copy at (%.0f %.0f %.0f), its fade out\n", number, door,
                     (long long) NetplayLinkTick(), at[0], at[1], at[2]);
        return false;
    }

    EdInLeaveByDoor(door);
    return true;
}

static bool RoomDoorPresses() {
    for (const coop::PlayerNum p : coop::Joiners()) {
        if (NetplayJoinerPlays(p) && (p == coop::BesidePlayer() || !Mutated("room_door_lowest")) && RoomDoorPress(p)) {
            return true;
        }
    }
    return false;
}

namespace {
}

namespace dc::game {
int EdInSceneEvent(); // edit_in.cpp (coop-scenejoin)
} // namespace dc::game

// coop-scenejoin (Jep, 2026-10-27: "if P2 joins an area where P1 is in a cutscene, P2 must view that cutscene"): together in a
// room whose story scene runs (its arrival, the mayor's first visit: CoopWorldsSceneEvent), as after her merge into it. Read
// from the room's own statics and mode, the same on both copies. DC_WORLDS_MUTATE=scene_view_own (twin): merged into it, but
// her own camera and her drawn, as before. (Here, not in CoopWorldsSceneEvent: there it also hid the scene's start line the
// twin's mode check reads, so it never ran: coop-twinfix.)
static bool SceneRuns() {
    return EdInteriorFlag != 0 && g_indoor.mode == 4 && EdInSceneEvent() > 0 && !CoopWorldsSteppedApart(); // ED_IN_MODE_EVENT
}

static bool SceneHolds() {
    return SceneRuns() && !CoopWorldsMutated("scene_view_own");
}

// coop-pt1109e: a story scene both copies are watching together, in a room or in town (not her own room event, which he walks on beside).
bool CoopTownSceneWatchedTogether() {
    if (!NetplayHasPlayer() || CoopWorldsSteppedApart() || (Mutated("town_reads_slot1") ? g_room_events[1].on : AnyRoomEventOn())) { // (R3 S11 town: any talker's room event)
        return false;
    }
    // coop-pt1111b (Jep 11-11, item 20: a monster's drop picked up on a floor showed its "acquired" on both screens): the town's
    // modes are the town's own statics, which nothing outside the town sets: the dungeon's entrance is a town event (GameMode
    // ED_MODE_EVENT), and the floors reached through it kept that mode, so every message on them read as a scene's, both
    // players'. In town only (main.cpp's mode, GAME_MODE_EDIT), as CoopWorldsPartnerSpeaks reads it.
    if (mode != GAME_MODE_EDIT) {
        return false;
    }
    return EdInteriorFlag != 0 ? g_indoor.mode == 4 /* ED_IN_MODE_EVENT */ : ::GameMode == ED_MODE_EVENT;
}

// coop-storywarp: a story scene every player watches together (its screens are everyone's): in a room the story scene (SceneRuns:
// its arrival); in town the town's event that is no player's own.
bool CoopTownStorySceneTogether() {
    if (!NetplayHasPlayer() || CoopWorldsSteppedApart() || mode != GAME_MODE_EDIT) {
        return false;
    }
    return EdInteriorFlag != 0 ? SceneRuns() : ::GameMode == ED_MODE_EVENT && CoopTownOwnTownEvent() == 0;
}

// coop-toanfix3: the player whose pad drives a story scene watched together, where player 1 is not in the group: its lowest player, as on a
// floor (CoopWorldsGroupResident); 0 otherwise. Player 1's pad, absent, drove it: its first message waited for good.
// DC_COOP_MUTATE=scene_player_one (twin): player 1 alone plays a scene, as before.
int CoopTownSceneLeader() {
    return CoopTownStorySceneTogether() && !Mutated("scene_player_one") ? NetplayGroupResident() : 0;
}

// Each room step: the scene's start and end on this copy, with how many steps she was held through it (the tests read it).
// coop-mayorhide test hook (DC_COOP_TEST_ROOM_PEOPLE=1, w-indoor -Case mayorstays): together in a room, every 30 link ticks, the
// room's people drawn (the mayor, i01h06) and whether her room event runs, on both copies.
static void RoomPlacesTestLine() {
}

static void SceneHoldLog() {
    COOP_LOCAL_FN(log) static int held = 0;

    if (SceneRuns()) { // (the scene's start and end lines even under scene_view_own: its twin's checks read them)
        if (held++ == 0 && SceneHolds()) {
            std::fprintf(stderr, "coop-town: story scene %d together in %s: she is held and hidden, player 2's screen shows it from the game's camera (link tick %lld), she stands at (%.1f %.1f %.1f)\n",
                         EdInSceneEvent(), EdInteriorName, (long long) NetplayLinkTick(), CurTown().pos[0], CurTown().pos[1], CurTown().pos[2]);
        }
    } else if (held > 0) {
        std::fprintf(stderr, "coop-town: story scene over in %s after %d steps together (link tick %lld), she stands at (%.1f %.1f %.1f)\n", EdInteriorName, held,
                     (long long) NetplayLinkTick(), CurTown().pos[0], CurTown().pos[1], CurTown().pos[2]);
        held = 0;
    }
}

// coop-latejoinscene (the developer's 11-18 playtest, open: P2 walked late into P1's house story scene; P1's first Cross after her merge
// missed on one copy, the screens showed different lines from then on, and one copy ended the scene a Cross early (OUT OF SYNC
// at 7500, the saves alike but for the town clock). Not reproduced headless in 11 runs. Always on, so the next playtest says
// which copy missed it): in a room's story scene (apart too: a catch-up's replay ticks), each of the event's message windows
// whenever it changes (its message, its page, waiting on a page or shown whole, open or shut), and each Cross the scene's script
// can read (the game pad's down edge), with the link tick and whether the tick is a catch-up's replay or apart.
// One line a change: a few a page. DC_COOP_TEST_SCENE_MES=1 (tests): each character of a page's text too, the test's own lines.
static void SceneMesLines() {
    static const bool test = TestEnvOn("DC_COOP_TEST_SCENE_MES");
    COOP_LOCAL_FN(log) static std::uint32_t was[8] = {};

    if (EdInteriorFlag == 0 || g_indoor.mode != 4 || EdInSceneEvent() <= 0) {
        for (std::uint32_t &w : was) {
            w = 0;
        }
        return;
    }
    if (GamePad.Down(PAD_CROSS) != 0) {
        std::fprintf(stderr, "coop-town: scene %d: the game pad's Cross at link tick %lld on player %d's copy (replay %d, apart %d)\n", EdInSceneEvent(),
                     (long long) NetplayLinkTick(), coop::LinkPlayer().n(), NetplayReplaying() ? 1 : 0, CoopWorldsPairApart() ? 1 : 0);
    }
    for (int i = 0; i < 8; i++) {
        ClsMes *mes = EdEventInfo.messages[i];

        if (mes == nullptr) {
            continue;
        }
        const int           state = mes->State();
        const std::uint32_t now = 1u + ((std::uint32_t) mes->mes_made * 2654435761u ^ (std::uint32_t) mes->text_from * 40503u ^ (std::uint32_t) state * 977u ^
                                        (test ? (std::uint32_t) mes->text_no * 31u : 0u));

        if (now == was[i]) {
            continue;
        }
        was[i] = now;
        if (test) {
            std::fprintf(stderr, "coop-town: test: scene window %d at link tick %lld on player %d's copy: message %d, page from %d, text %d of %d, waits %d, fade %.2f, blink %d, "
                                 "cross %d, replay %d\n",
                         i, (long long) NetplayLinkTick(), coop::LinkPlayer().n(), mes->mes_made, mes->text_from, mes->text_no, mes->text_len, mes->waiting, mes->fade,
                         mes->blink, GamePad.Down(PAD_CROSS) != 0 ? 1 : 0, NetplayReplaying() ? 1 : 0);
        } else {
            std::fprintf(stderr, "coop-town: scene %d window %d at link tick %lld on player %d's copy: message %d, page from %d, state %d, text %d of %d (replay %d, apart %d)\n",
                         EdInSceneEvent(), i, (long long) NetplayLinkTick(), coop::LinkPlayer().n(), mes->mes_made, mes->text_from, state, mes->text_no, mes->text_len,
                         NetplayReplaying() ? 1 : 0, CoopWorldsPairApart() ? 1 : 0);
        }
    }
}

bool CoopTownInteriorStep(CMapParts *parts, int parts_count, CCameraFollow *room, bool markers, int mode, bool steps) {
    TownScopeIf pair(TownBesidePlayer()); TalkerIf pair_talker(TownBesidePlayer()); // (R3 S11 town: the room's partner step, the pair partner's)
    CoopWorldsDoorWindowsStep(mode == 1); // coop-door3 (ED_IN_MODE_DOOR_OPEN)
    g_indoor.on = true;
    g_indoor.parts = parts;
    g_indoor.parts_count = parts_count;
    g_indoor.room = room;
    g_indoor.markers = markers;
    g_indoor.mode = mode;
    if (mode == 0) { // ED_IN_MODE_WALK
        g_indoor.walked = NetplayLinkTick();
    }
    CoopEventSlotsRoomStep(); // coop-roompickup: the room's parked slots (together every copy; apart their player's)

    // (opt8: his talk from its slot is his talk for the test hooks and their lines, the room walking)
    const int talk_mode = mode == 0 && g_talks[0].on ? 3 : mode; // ED_IN_MODE_TALK

    RoomTalkForTest(talk_mode); // coop-mayorhouse
    TalkDoorForTest(); // coop-pt1109f
    HisTalkBesideHers(talk_mode); // coop-talks2
    TalkHiddenSaid(); // opt8
    SceneHoldLog(); // coop-scenejoin
    SceneMesLines(); // coop-latejoinscene
    RoomPlacesTestLine(); // coop-xiaogap

    // coop-padswap test hook (DC_COOP_TEST_PAD_PROBE): where Toan and she stand as each phase of the pad probe starts and ends.
    if (COOP_LOCAL_FN(log) static int probe_was = 0; NetplayPadProbePhase() != probe_was && Chara != nullptr) {
        sceVu0FVECTOR toan;

        Chara->GetPosition(toan);
        std::fprintf(stderr, "coop: test: pad probe phase %d at link tick %lld (room mode %d, pad %s's): Toan (%.1f %.1f) her (%.1f %.1f)\n",
                     NetplayPadProbePhase(), (long long) NetplayLinkTick(), mode, CoopWorldsP2Drives() ? "player 2" : "player 1", toan[0], toan[2],
                     CurTown().pos[0], CurTown().pos[2]);
        probe_was = NetplayPadProbePhase();
    }
    RoomEventTestShots(); // coop-roomevent
    RoomItemTestLine(); // coop-closetitem


    // Apart, player 2's copy has her skin on Toan (coop-p2skin's CoopTownInteriorStep, before this) and no partner.
    // coop-houseenter: but her own merge's (she was in the room first): she is the partner from its start, on both copies, as
    // in town (PartnerStep).
    if (PartnerApart()) {
        SetBodyIndoors(true);
        RoomDoorGoesOnApart(); // coop-door3

        // coop-pt1109f: the pair split in a room (his door): her talk goes on on her copy, as this copy's own; his has left.
        HerTalkAtTheSplit(mode == 0); // ED_IN_MODE_WALK

        // DC_COOP_DEBUG: every 60th step, the room's mode and where her copy's player stands (the p2scene test reads it; G6: named by its own number).
        if (COOP_LOCAL_FN(log) static int apart_steps = 0; CoopDebug() && NetplayJoins() && Chara != nullptr && ++apart_steps % 60 == 1) {
            sceVu0FVECTOR pos;
            Chara->GetPosition(pos);
            int villagers = 0; // coop-mayorhouse: the room's people drawn (the mayor, i01h06)

            for (const CNPCharacter &villager : EdVillager) {
                villagers += villager.initialized != 0 && villager.draw_enabled != 0 ? 1 : 0;
            }
            std::fprintf(stderr, "coop-town: player %d apart in %s: room mode %d, at (%.1f %.1f %.1f), step %d, villagers drawn %d\n", TownOwnPlayer(), EdInteriorName, mode, pos[0],
                         pos[1], pos[2], apart_steps, villagers);
        }

        ApartDoorForTest(mode);
        ApartBoxForTest(mode);   // coop-pt1111f

        // coop-housefade (Jep's 2026-11-02 playtest: "when P1 leaves a house, P2 vanishes from P1's screen right away instead
        // of staying until the fade-out"): his Cross on the room's door splits the pair on its tick, and apart this step
        // showed nobody (the skin step before it puts her away), so his copy drew her none of the door's frames. As
        // coop-doorfade does through a town door: player 1's copy keeps her standing where she was, drawn, while his door
        // opens and fades (the town's load puts her away). DC_COOP_MUTATE=roomdoor_hides (twin): put away at once, as before.
        if (mode == 1 && g_room_shown_before && !NetplayJoins() && CurTown().body != nullptr && CurTown().body->frame != nullptr && // ED_IN_MODE_DOOR_OPEN
            !Mutated("roomdoor_hides")) {
            StandThroughDoorFade(coop::BesidePlayer());
        }

        // And her own door out of the room (her copy opens it and fades, RoomDoorPress): player 1's copy keeps her standing
        // where she was, drawn, for as long as that fade runs on hers (kHerLeaveTicks steps), as coop-dunentry does in town.
        COOP_LOCAL_FN(own) static int her_door_drawn = 0;

        if (const long long left_ms = CoopWorldsLeftMs(coop::BesidePlayer()); left_ms >= 0 && !g_her_door[coop::BesidePlayer().slot()].opened) {
            if (her_door_drawn >= 0 && her_door_drawn < kHerLeaveTicks && (g_room_shown_before || her_door_drawn > 0) && CurTown().body != nullptr &&
                CurTown().body->frame != nullptr) {
                if (her_door_drawn++ == 0) {
                    std::printf("coop: her door out of the room apart: player %d stands at (%.0f %.0f %.0f) through her fade\n", coop::BesidePlayer().n(), CurTown().pos[0], CurTown().pos[1],
                                CurTown().pos[2]);
                }
                StandThroughDoorFade(coop::BesidePlayer());
            } else if (her_door_drawn > 0) {
                std::fprintf(stderr, "coop: her door out of the room apart: player %d drawn %d frames on player 1's copy after she left\n", coop::BesidePlayer().n(), her_door_drawn);
                her_door_drawn = -1; // said; until her next way out
            }
        } else if (left_ms < 0) {
            her_door_drawn = 0;
        }
        return false;
    }

    // (coop-fx51c: from a state file's load on, when a row loads one: before it her copy plays as the fixture's maker did, so
    // the load finds the saved game and the twin's own check fails, not its fixture's checksum)
    if (Mutated("no_indoor_partner") && !NetplayStateLoadPending()) {
        CurTown().visible = false;
        SetBodyIndoors(false);
        return false;
    }

    // coop-scenejoin: his story scene in the room (she came in during it, or was here as it started): she stands through it
    // and neither screen draws her (SceneHolds); her screen shows it from the game's camera (OwnTownView).
    if (SceneHolds()) {
        steps = false;
    }

    // coop-pt1106-batch: the doors opening together: each player stands at theirs, then the split (the tick's walk is over for a copy split).
    if (bool left = false; RoomDoorsStep(left)) {
        return true;
    } else if (left) {
        return false;
    }

    IndoorHisClosetForTest(); // coop-pt1108b

    // Toan's event, door or leaving: she stands where she is, as outside in his events; not placed in this room yet, not shown.
    if (!steps) {
        if (!BodyIndoors()) {
            CurTown().visible = false;
        }
        StepTownWalkers(true); // coop-six5 (indoor seats): they stand too

        return false;
    }

    // coop-roomevent: her own room event moves her (her body is its main character): her walk stands, she is shown where it
    // has her. opt8: her talk too, as retail's room talk mode runs no MoveCharacter: her walk and her room camera's step (IndoorCamStep:
    // marker, follow, stick) hold, so her stick turns nothing (w-indoor -FollowCam's check). DC_COOP_MUTATE=talk_partner_walks (twin): her
    // walk and camera step run through her talk.
    // (coop-roompickup: and her room event in her parked slot)
    if ((g_room_event.on && !(g_talks[TalkSlotOf()].on && Mutated("talk_partner_walks"))) || CoopEventSlotsRoomParked(Talker() - 1)) {
        HeldBodyLoad(TownBesidePlayer()); // (its scope is this step's pair's)
        CurTown().body->GetPosition(CurTown().pos);
        CurTown().pos[3] = 1.0f;
        CurTown().visible = true;
        StepTownWalkers(); // coop-six5 (indoor seats): they walk on beside her event, as outdoors
        return RoomDoorPresses(); // coop-door3: and go out by the door beside her talk
    }

    StepTownWalkers(false, true); // coop-foldwalk: the town's prologue (coop-onepath S6: every joiner's), then every walker's walk in the room
    IndoorDoorForTest();
    IndoorEventForTest(); // coop-p2collide
    IndoorTalkSpotForTest(); // coop-hertalk
    RoomAnswersForTest();
    RoomBoxForTest(); // coop-pt1111a
    RoomPickupForTest(); // coop-roompickup
    MesHoldTraceForTest(); // (R3 S11 town: whose message is up, in a room too)
    return RoomDoorPresses();
}

bool CoopTownIndoorPose(float *pos) {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: the pair partner's body)
    if (!CurTown().visible || !BodyIndoors() || EdInteriorFlag == 0) {
        return false;
    }

    std::copy(CurTown().pos, CurTown().pos + 3, pos);
    return true;
}

bool CoopTownIndoorWalks() {
    return EdInteriorFlag != 0 && g_indoor.mode == 0; // ED_IN_MODE_WALK
}

// coop-townally: the town (or the room) walks and nobody talks: the trade question asked from a town's Allies page steps (coop_prompt).
bool CoopTownQuestionFree() {
    return (EdInteriorFlag == 0 ? ::GameMode == ED_MODE_WALK : CoopTownIndoorWalks()) && !CoopTalkAny();
}

// coop-stage4 4c: the room's menu went on as a local one: its walk from now on, not from the room's next step (the take may come this tick).
void CoopTownIndoorMenuLeft() {
    g_indoor.mode = 0; // ED_IN_MODE_WALK
}

bool CoopTownIndoorP1Menu() {
    return EdInteriorFlag != 0 && (g_indoor.mode == 6 || g_indoor.mode == 7); // ED_IN_MODE_MENU_INIT, ED_IN_MODE_MENU
}

int CoopTownIndoorMode() {
    return EdInteriorFlag != 0 ? g_indoor.mode : -1;
}

// coop-mayorhouse (Jep's 2026-10-27 playtest: "when P1 talks to the mayor while P2 is in the house, the mayor's chat bubble
// appears on P2's screen"): together in a room, a talk is his (talks stay Toan's), and both copies step it, so his window
// was drawn on hers too. It steps as it draws (its fade, its bubble), so her copy still draws it, into a target nobody sees.
// DC_COOP_MUTATE=his_talk_shown (twin): drawn on her screen, as before.
namespace {
gfx::TextureHandle g_talk_hidden = gfx::kNullTexture;
COOP_LOCAL(g_talk_hidden, "this copy's textures (presentation)");
gfx::TextureHandle g_talk_previous = gfx::kNullTexture;
COOP_LOCAL(g_talk_previous, "this copy's textures (presentation)");
int                g_talk_hidden_frames = 0;
bool               g_talk_rect_said = false;

} // namespace

void CoopTownHisTalkHiddenEnd(bool hidden) {
    if (hidden) {
        gfx::SetRenderTarget(g_talk_previous);
    }
}

// opt8: his talk outdoors together, from his slot (or on the town's talk mode under the talk_town_mode twin): the tests' lines.
static bool HisTownTalkRuns() {
    return EdInteriorFlag == 0 && Linked() && !CoopWorldsPairApart() && (g_talks[0].on || (::GameMode == ED_MODE_TALK && !CoopTownSwapDeferred()));
}

// coop-pt1106-batch (Jep's 2026-11-06 playtest, item 3: P2 could use Norune's fishing board only with P1 out of the area, and
// "when P1 reads the sign, the text box shows on both screens"): outdoors, linked and together, a town event either player may
// start as their own (one of the town's map event points, CoopWorldsPartnerRoomEvent: no story, nobody taken anywhere) is its
// reader's alone, as a room's pickup is (coop-roomevent): the town's one script engine runs it, its camera and windows on the
// reader's screen; the other player walks on with their own camera, its windows drawn out of sight on their copy. Hers: her
// Cross starts it (HerTownEventAt), her body its main character, her pad its pad, Toan walking on beside it with his camera
// and nothing of his starting till it ends. His: as retail on his copy, she walks on beside it. Story events stay together,
// both screens on them (coop-exitscene). DC_COOP_MUTATE=town_event_shared (twin): his runs together as before, both screens
// on it, she stands; town_event_shown (twin): his windows on her screen too; roomevent_shown (twin): her event's camera and
// windows on his screen too.
namespace {
int          g_own_event_reader = 0; // whose the running town event is (1, 2), 0 none (a shared one)
int          g_own_event_no = 0;
std::int64_t g_own_event_tick = 0;
float        g_own_event_clock = 0.0f; // the clock as it began
int          g_own_event_hidden = 0; // its windows' frames drawn out of sight on the other copy
COOP_LOCAL(g_own_event_hidden, "this copy's drawing: what it drew and how (presentation)");
int          g_own_event_end_reader = 0; // coop-pt1111b: whose own town event ended, and on which link tick (its last frame)
std::int64_t g_own_event_end_tick = -1;
float        g_own_event_from[3] = {}; // where the other player stood as it began
float        g_own_event_far = 0.0f;   // and the furthest they walked from there through it
// coop-desync (Jep 12-01, test_ownbody's 3-copy sign row: player 3 joined during his sign's own event, its replay parted at stage 2 on
// coop_eventslots' g_live_own from its first tick): whose own town event runs is the group's, stepped alike on every copy, so it rides in
// the state set. Unclassed, a joiner taking the set inside the event read none (CoopTownOwnTownEvent 0) and ended the live own event the
// host's copies still ran. DC_COOP_MUTATE=own_event_unshared (twin, CoopTownSnapshotApplied): the reader dropped at the apply, as before.
COOP_SHARED(g_own_event_reader);
COOP_SHARED(g_own_event_no);
COOP_SHARED(g_own_event_tick);
COOP_SHARED(g_own_event_clock);
COOP_SHARED(g_own_event_end_reader);
COOP_SHARED(g_own_event_end_tick);
COOP_SHARED(g_own_event_from);
COOP_SHARED(g_own_event_far);

bool TownMapEvent(int event_no) {
    const ED_EVENT_POINT *points = EditMapInfo != nullptr ? EditMapInfo->work.events.points : nullptr;

    for (int i = 0; points != nullptr && i < EditMapInfo->event_count; i++) {
        if (points[i].event_type == ED_EVENT_POINT_EVENT && points[i].side == event_no) {
            return true;
        }
    }
    return false;
}

void OtherPlayerAt(int reader, float *at) {
    if (reader != 1 && Chara != nullptr) { // (a joiner's own event: the other is Toan; any seat)
        sceVu0FVECTOR toan;

        Chara->GetPosition(toan);
        std::copy(toan, toan + 3, at);
    } else {
        const TownWalker &other = TownOf(TownBesidePlayer()); // (R3 S11 town: player 1 reads the pair partner, the other of the pair)

        std::copy(other.pos, other.pos + 3, at);
    }
}
} // namespace

// coop-pt1106-batch (both by Norune's fishing board): Toan's walk queues a map event he stands at each tick (EdMoveChara), and its
// script then waits for his Cross on his pad; so her Cross with him in reach found the town never free and read nothing, and
// nothing ran. A queued one of those (story-free: either player's own) is hers to take with her Cross, unless his own Cross
// is down this tick (both at once: his, as his walk asked first). DC_COOP_MUTATE=queued_event_holds (twin): his queue holds
// the town, as before.
//
// coop-pt1111a (Jep's 11-11 playtest, item 3: "P1 standing at the dungeon entrance with his red '!': P2 cannot open the fishing
// sign at all; not when reversed"): only a queued story-free map event was hers to take, so the event his walk queues at the cave
// door (editloop's door point to "dungeon": RunEvent(130) on every step in its reach, Cross or not, its script waiting for his
// Cross) held the town, and her Cross read nothing. What decides is how it was queued, not which event: his walk's reach probe
// this step (EdMoveCharaInfo: the event point he stands at, or the cave door's 130), never his Cross (a queued event that runs at
// once without a Cross has already started by the time hers reads it). Her own event is checked as before (HerTownEventAt).
static bool HisWalkProbes(int event_no) {
    const ED_EVENT_PARAM &param = EdMoveCharaInfo.param;
    const bool            probe = EdMoveCharaInfo.interior == 0 && EdMoveCharaInfo.event_ready != 0 && param.point != nullptr &&
                       ((param.kind == ED_EVENT_POINT_EVENT && param.point->side == event_no && EdMoveCharaInfo.event_no == event_no) ||
                        (param.kind == ED_EVENT_POINT_DOOR && event_no == 130 && std::strcmp(param.point->destination, "dungeon") == 0));

    return probe;
}

bool CoopTownMapEventQueued(int event_no) {
    if (EdInteriorFlag != 0 || !Linked() || CoopWorldsSteppedApart() || EditMapInfo == nullptr || !HisWalkProbes(event_no) || Mutated("queued_event_holds")) {
        return false;
    }

    const PAD_DATA *data = reinterpret_cast<const PAD_DATA *>(&GamePad); // pad[0], pad[1], previous_pad[0], previous_pad[1]
    const bool      toan_cross = (data[0].input.status.button & kInputCross) != 0 && (data[2].input.status.button & kInputCross) == 0;

    if (toan_cross) {
        COOP_LOCAL_FN(log) static std::int64_t said = -1;

        if (said != NetplayLinkTick()) {
            said = NetplayLinkTick();
            std::fprintf(stderr, "coop-town: his Cross at the town's event %d this tick (link tick %lld): his\n", event_no, (long long) NetplayLinkTick());
        }
        return false;
    }
    return true;
}

// coop-pt1108d (Jep's 11-08 playtest: P1 before the mayor's closet, its prompt over his head: P2 could not talk to the mayor): as
// the town's above, in a room. EdMoveChara queues the event point he stands at each step, Cross or not, and its script waits for his
// Cross, so edit_in never found the room free and her Cross read nothing. Any event point: her talk is her own whatever the script
// (a pickup of hers is checked by HerRoomPickupAt). His own Cross this tick keeps it his. DC_COOP_MUTATE=room_queue_holds (twin): holds, as before.
bool CoopTownRoomEventQueued(int event_no) {
    if (EdInteriorFlag == 0 || !Linked() || CoopWorldsSteppedApart() || EdInInfo == nullptr || Mutated("room_queue_holds")) {
        return false;
    }

    bool found = false;

    for (int i = 0; i < 32 && !found; i++) {
        found = EdInInfo->event_points[i].event_type == ED_EVENT_POINT_EVENT && EdInInfo->event_points[i].side == event_no;
    }

    if (COOP_LOCAL_FN(log) static int said = -1; found && said != event_no) {
        said = event_no;
        std::fprintf(stderr, "coop-town: his walk queues the room's event %d (link tick %lld)\n", event_no, (long long) NetplayLinkTick());
    }

    const PAD_DATA *data = reinterpret_cast<const PAD_DATA *>(&GamePad); // pad[0], pad[1], previous_pad[0], previous_pad[1]

    return found && !((data[0].input.status.button & kInputCross) != 0 && (data[2].input.status.button & kInputCross) == 0);
}

void CoopTownTownEventStarts(int event_no) {
    // (R3 S7b item 4: with no talker's event live, nobody's in scope: the event is a talker's own only when it is that talker's live one)
    std::optional<TalkerFor> live; // (coop-six5 N2: the live event's talker)

    std::optional<coop::BodyScope> other; // (with none: player 1's event's other walker, OtherPlayerAt's, the pair partner)

    if (LiveTalker() != 0) {
        live.emplace(LiveTalker());
    } else {
        other.emplace(coop::PlayerSlot(TownBesidePlayer())); // (coop-onepath S6: the joiner beside the game's player)
    }
    g_own_event_reader = 0;
    if (EdInteriorFlag != 0 || !Linked() || CoopWorldsSteppedApart() || EditMapInfo == nullptr || event_no <= 0 || !TownMapEvent(event_no) ||
        !CoopWorldsPartnerRoomEvent(EdEventData, event_no)) {
        return;
    }

    const bool hers = live.has_value() && g_room_event.on && !g_talks[TalkSlotOf()].on && g_room_event.event == event_no;

    if (!hers && Mutated("town_event_shared")) {
        return;
    }
    g_own_event_reader = hers ? Talker() : 1;
    g_own_event_no = event_no;
    g_own_event_tick = NetplayLinkTick();
    g_own_event_hidden = 0;
    g_own_event_far = 0.0f;
    OtherPlayerAt(g_own_event_reader, g_own_event_from);
    g_own_event_clock = SaveData != nullptr ? SaveData->GetNowTime() : 0.0f;
    std::fprintf(stderr, "coop-town: the town's event %d is player %d's own at link tick %lld (the other walks on, its windows out of sight on their copy)\n",
                 event_no, g_own_event_reader, (long long) NetplayLinkTick());
    std::fflush(stderr);
}

// coop-fishing3 (Jep 11-18, the fishing clip: "P1's screen flashes black when P2 starts fishing"): a player's own town event can end
// with its fade still running: Norune's board ends _GOTO_FISHING, _FADE_IN 60, so its player starts fishing under a fade from
// black. Through the event its fade is drawn out of sight on the other's copy (CoopTownOwnEventHiddenBegin); once the event is
// over the fade was nobody's, and the other player's screen went black and faded in with it (his frame brightness 118 -> 3 on her
// fishing's first tick, back over 60 ticks). Cause: the hiding asked only whether the town was in an event. Now the fade a
// player's own event leaves running stays theirs until it ends: it steps on every copy as before (CoopTownFadeStepped) and is
// drawn out of sight on the others'. DC_COOP_MUTATE=event_fade_left_shown (twin): drawn on every copy, as before.
static int g_fade_left_owner = 0;  // the player whose own event's closing fade still runs (0 none)
COOP_LOCAL(g_fade_left_owner, "this copy's drawing: what it drew and how (presentation)");
static int g_fade_left_shown = 0;  // frames this copy drew it in sight, and out of sight
COOP_LOCAL(g_fade_left_shown, "this copy's drawing: what it drew and how (presentation)");
static int g_fade_left_hidden = 0;
COOP_LOCAL(g_fade_left_hidden, "this copy's drawing: what it drew and how (presentation)");

int CoopTownOwnTownEvent() {
    return ::GameMode == ED_MODE_EVENT && EdInteriorFlag == 0 ? g_own_event_reader : 0;
}

static int g_beside_asked = 0; // coop-pt1111a: the game's player's walk steps beside another's own event that stood in an event's reach
static int g_beside_moved = 0; // and the steps the running event's camera moved through that walk (CoopTownWalkQueues)

// Each town tick: how far the other player walked through it, and its end said (the tests read both).
static void OwnTownEventTick() {
    if (g_own_event_reader == 0) {
        return;
    }
    if (::GameMode == ED_MODE_EVENT && EdInteriorFlag == 0 && Linked() && !CoopWorldsSteppedApart()) {
        float at[3];


        OtherPlayerAt(g_own_event_reader, at);
        g_own_event_far = std::max(g_own_event_far, std::hypot(at[0] - g_own_event_from[0], at[2] - g_own_event_from[2]));
        return;
    }
    std::fprintf(stderr, "coop-town: player %d's own town event %d over at link tick %lld (%lld ticks): the other walked %.1f through it, its windows %d frames out of sight on player %d's copy\n",
                 g_own_event_reader, g_own_event_no, (long long) NetplayLinkTick(), (long long) (NetplayLinkTick() - g_own_event_tick), g_own_event_far,
                 g_own_event_hidden, coop::OtherOf(g_own_event_reader)); // sixlint: the x-town-sign line's other walker (a pair's test)
    std::fflush(stderr);
    std::fprintf(stderr, "coop-town: the clock moved %.3f through that event\n", SaveData != nullptr ? SaveData->GetNowTime() - g_own_event_clock : 0.0f); // (x-town-sign's line)
    // coop-pt1111a: the game's player's walk beside it: the steps it stood in an event's reach, and the steps the event's camera moved through it (none)
    std::fprintf(stderr, "coop-town: beside player %d's own town event %d the walk stood in an event's reach on %d steps, moved its camera on %d\n", g_own_event_reader,
                 g_own_event_no, g_beside_asked, g_beside_moved);
    g_beside_asked = 0;
    g_beside_moved = 0;
    g_own_event_end_reader = g_own_event_reader;
    g_own_event_end_tick = NetplayLinkTick();
    // coop-fishing3: its closing fade, still running, stays its reader's (CoopTownEventFadeLeftHiddenBegin)
    float fade[4];

    ::EdGetFadeColor(fade);
    g_fade_left_owner = fade[3] > 0.0f ? g_own_event_reader : 0;
    g_fade_left_shown = g_fade_left_hidden = 0;
    g_own_event_reader = 0;
}

// coop-pt1111b (Jep's 11-11 playtest, item 4: "P1's screen flashes for one frame when P2 closes the fishing menu"): the reader of
// the own town event this tick's frame belongs to. Its last tick is still the event's frame: editloop's event step looks through
// the event's camera (NowCamera = &EventCamera) and its end (EventMode: GameMode back to walking) comes inside that step, so that
// frame is drawn through the event's camera while the town is out of event mode (CoopTownOwnTownEvent: 0). Retail's one screen
// was the reader's, who looks through that camera anyway; the other player's copy drew that frame from the reader's event camera
// (shown: x-town-sign herboard, his frame on the tick her sign closed was her view of the sign).
static int OwnTownEventOfFrame() {
    if (const int reader = CoopTownOwnTownEvent(); reader != 0) {
        return reader;
    }
    if (EdInteriorFlag != 0) {
        return 0;
    }
    if (g_own_event_reader != 0 && ::GameMode != ED_MODE_EVENT) { // (it ended in this tick's step; its end not said yet)
        return g_own_event_reader;
    }
    return g_own_event_end_tick == NetplayLinkTick() ? g_own_event_end_reader : 0;
}

// coop-eventslots: the live own event's end said now (a parked one moves into the live engine on the tick it ended, before the
// town's next tick would say it).
void CoopTownOwnEventEndNow() {
    OwnTownEventTick();
}

// Through another player's own town event every other player walks on (editloop's event mode steps the town's walkers as its walk
// does, and the game's player's own walk beside it); its owner is the event's. DC_COOP_MUTATE=town_event_shared (twin): she stands
// through his, as before.
// coop-foldtalks (v0.3 same rules): one rule for every walker (was: player 1 through any other's, player 2 through player 1's alone,
// players 3-6 through none: the other of the two). editloop asks player 1 first (his walk beside the event), then player 2 (the
// town's walkers' step): the same branches as before for every owner. DC_COOP_MUTATE=talk_partner_only (twin): player 1 through
// player 2's alone.
bool CoopTownWalksThroughOwnEvent(int walker) {
    const int owner = CoopTownOwnTownEvent();

    if (walker == 1 && Mutated("talk_partner_only")) {
        return owner == TownBesidePlayer(); // (the twin's old rule: the other of the two's alone)
    }
    return owner > 0 && walker >= 1 && walker <= kMaxPlayers && owner != walker;
}

// coop-pt1111a (Jep's 11-11 playtest, items 2/2a: "P2 in the fishing sign's menu, its camera on the sign: the moment Toan walks
// up to the sign (his '!'), P2's camera pans to Toan"; not reversed): through another player's own town event the game's player
// walks on (editloop's event mode runs MainMode for him), and his walk's step asks for the event point he stands at, as retail's
// does each step in its reach (RunEvent(EdMoveCharaInfo.event_no, &MainCamera)). An event running leaves start_event_no at -1,
// so RunEvent's own guard let it through, and it copied his walk's camera into the one EventCamera the running event plays
// through; editloop put start_event_no back after, never the camera. Retail never walks during an event, so nothing of his walk
// may queue one beside it: no event, no system event (a room already does the same: edit_in's walk through her room event).
bool CoopTownWalkQueues() {
    constexpr int kWalker = 1; // (MainMode walks the game's character, Chara: together, player 1's)

    if (CoopTownOwnTownEvent() == 0 || CoopTownOwnTownEvent() == kWalker) {
        return true;
    }
    if (EdMoveCharaInfo.event_no > 0 || EdMoveCharaInfo.system_event_no > 0 || EdMoveCharaInfo.event_ready != 0) {
        g_beside_asked++;
    }
    return false;
}

void CoopTownBesideWalkCamera(bool moved) {
    g_beside_moved += moved ? 1 : 0;
}

// Toan's walk beside her event: his Cross starts nothing (the town has one script engine: no door, talk or event of his till hers
// ends; editloop also puts back any event his walk asked for). Around MainMode.
static std::uint32_t g_his_cross_was = 0;

void CoopTownHisWalkInHerEventIn() {
    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&GamePad); // pad[0], pad[1], previous_pad[0], previous_pad[1]

    g_his_cross_was = data[0].input.status.button & kInputCross;
    // coop-eventslots: his fishing's Cross is his fishing's own (it casts and reels; it starts no event of the town's)
    if (CoopFishingOn(0)) {
        g_his_cross_was = 0;
        return;
    }
    data[0].input.status.button &= ~kInputCross;
}

void CoopTownHisWalkInHerEventOut() {
    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&GamePad);

    data[0].input.status.button |= g_his_cross_was;
}

// Its windows, sprites and fade on the other player's copy: drawn out of sight (they step as they draw).
bool CoopTownOwnEventHiddenBegin(bool windows) {
    const int reader = CoopTownOwnTownEvent();
    const int local = coop::LinkPlayer().n();

    if (reader == 0 || local == 0 || local == reader || Mutated(reader == 2 ? "roomevent_shown" : "town_event_shown")) {
        return false;
    }
    if (g_talk_hidden == gfx::kNullTexture) {
        g_talk_hidden = gfx::CreateRenderTarget(640, 480, true);
    }
    if (windows) {
        g_own_event_hidden++;
    }
    g_talk_previous = gfx::CurrentRenderTarget();
    gfx::SetRenderTarget(g_talk_hidden);
    return true;
}

// coop-fishing3: around the fade's draw outside event mode (editloop.cpp's EditMainDraw): the fade an own event left running is
// its reader's (CoopTownOwnTownEvent's notes above it); drawn out of sight on the other's copy. Said when that fade ends.
bool CoopTownEventFadeLeftHiddenBegin() {
    float fade[4];

    ::EdGetFadeColor(fade);
    if (g_fade_left_owner != 0 && fade[3] <= 0.0f) {
        std::fprintf(stderr, "coop-town: player %d's own event's closing fade over at link tick %lld: drawn %d frames in sight, %d out of sight on player %d's copy\n",
                     g_fade_left_owner, (long long) NetplayLinkTick(), g_fade_left_shown, g_fade_left_hidden,
                     coop::Mutated("seatlog_two") && TestJoinerCopy() ? 2 : coop::LinkPlayer().n()); // (DC_COOP_MUTATE=seatlog_two, dcq's seat swap twin: the joiner's copy named player 2 at any seat, as a hard-coded line would)
        g_fade_left_owner = 0;
    }
    const int local = coop::LinkPlayer().n();

    if (g_fade_left_owner == 0) {
        return false;
    }
    if (local == 0 || local == g_fade_left_owner || Mutated("event_fade_left_shown")) {
        g_fade_left_shown++;
        return false;
    }
    g_fade_left_hidden++;
    if (g_talk_hidden == gfx::kNullTexture) {
        g_talk_hidden = gfx::CreateRenderTarget(640, 480, true);
    }
    g_talk_previous = gfx::CurrentRenderTarget();
    gfx::SetRenderTarget(g_talk_hidden);
    return true;
}

// A screen's town overlays (retail's clock and villager cursors: EdSetFlag's draw_clock, draw_npc_cursor) follow its own player's lock.
// Retail clears them under key_lock, its walker's input lock (run_event_check): one player, one screen. Here the walker is player 1 on
// every copy, so his lock took every screen's overlays: coop-pt1108f (Jep's 11-09 playtest: the clock gone from his screen through her
// sign) kept the clock for another player's own town event, coop-v03pt2-chests (Jep's v0.3 playtest 2, item 4: "When P1 opened a red
// chest, P2 lost their clock UI") for another player's system message. coop-v03pt2-chests2 (the round-2 review: one rule, every overlay):
// the lock is another player's when the running own town event is another's, or the system message up holds another player
// (OwnMesHolds); then this screen draws the overlay as it would unlocked. The walker's lock itself (his input, the sim's draw_clock) is
// left as retail's: only the draw reads it per screen. DC_COOP_MUTATE=others_lock_hides_overlays (twin): the walker's lock on every screen.
static bool LockIsOthers() {
    const int local = coop::LinkPlayer().n();

    if (local == 0 || Mutated("others_lock_hides_overlays")) {
        return false;
    }
    if (const int reader = CoopTownOwnTownEvent(); reader != 0 && reader != local) {
        return true;
    }
    return !CoopWorldsPairApart() && EdSystemMesCheck() != 0 && SystemMesNo > 0 && !OwnMesHolds(local);
}

int CoopTownOverlayShown(int drawn, int unlocked, int which) {
    const int shown = drawn != 0 || unlocked == 0 || !LockIsOthers() ? drawn : 1;

    // (test hook DC_COOP_TEST_CLOCK=1: each drawn frame with a system message up and the walker's lock taking the overlay, whether this
    // screen draws it: the rows' line)
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_CLOCK"); trace && SystemMesNo > 0 && drawn == 0 && unlocked != 0) {
        std::fprintf(stderr, "coop-%s: test: p%d frame %s %d message %d for p%d link tick %lld\n", which == 0 ? "clock" : "cursor", coop::LinkPlayer().n(),
                     which == 0 ? "clock" : "cursor", shown != 0 ? 1 : 0, SystemMesNo, coop::SystemMesFor(), (long long) NetplayLinkTick());
    }
    return shown;
}

// coop-scriptmenus: the player whose pad the running event reads (its script's menus are theirs): a room or town event of a
// player's own reads that player's pad (CoopTownLiveEventStepIn swaps it in; coop-small2: the player it carries, never a fixed
// 2), anything else the game's pad, whoever's the routing gives it (player 1's, or the starter's of a scene she owns:
// NetplayGamePadPlayer).
int CoopTownEventPadPlayer() {
    if (const int parked = CoopEventSlotsStepPlayer(); parked > 0) { // coop-eventslots: a parked slot's event steps: its player's
        return parked;
    }
    if (LiveTalker() == 0) {
        return NetplayGamePadPlayer(); // (R3 S7b item 4: no talker's event live: the game pad's player)
    }
    TalkerFor live(LiveTalker()); // (coop-six5 N2)
    if (g_room_event.pad_in && g_room_event.player > 0) {
        return g_room_event.player;
    }
    return NetplayGamePadPlayer();
}

// Each town tick (editloop, before her talk's start and step): his talk beside hers said (the tests read it), the time her copy
// hid his window said as it ends, her talk ended if the pair split. Test hook DC_COOP_TEST_TOWN_TALK=K: linked and together
// in the town's walk, from link tick K, the first villager drawn: Toan is put 9 before it (a little round to one side) facing
// it, and 30 link ticks into the talk his Cross then starts she is put 9 before it (round to the other side), on both copies
// alike, so her Cross talks to it beside his talk (Jep's playtest: both at Macho).
// coop-fishjoin test hook (DC_COOP_TEST_TOWN_TALK_APART=1): on player 1's copy apart outdoors, before any link, Toan is put before the town's
// first villager set up (drawn for the test, as DC_COOP_TEST_TOWN_TALK), facing it, once: his next Cross talks to it.
static void TownTalkApartForTest() {
    static const bool on = TestEnvOn("DC_COOP_TEST_TOWN_TALK_APART");
    COOP_LOCAL_FN(test) static bool placed = false;

    if (!on || placed || !CoopWorldsPairApart() || NetplayLinkUp() || !coop::OwnPlayer().host() || EdInteriorFlag != 0 || ::GameMode != ED_MODE_WALK ||
        Chara == nullptr || Chara->frame == nullptr) {
        return;
    }
    for (int i = 0; i < 10 && !placed; i++) {
        CNPCharacter &villager = EdVillager[i];

        if (villager.initialized == 0 || villager.villager_id < 0) {
            continue;
        }
        sceVu0FVECTOR him;
        sceVu0FVECTOR rot;
        sceVu0FVECTOR to;

        villager.draw_enabled = true;
        villager.GetPosition(him);
        villager.GetRotation(rot);
        to[0] = him[0] + 9.0f * std::sin(rot[1]);
        to[1] = him[1];
        to[2] = him[2] + 9.0f * std::cos(rot[1]);
        to[3] = 1.0f;
        Chara->SetPosition(to);
        Chara->frame->SetPosition(to);
        Chara->SetRotation(0.0f, std::atan2(him[0] - to[0], him[2] - to[2]), 0.0f);
        Chara->Step();
        placed = true;
        std::fprintf(stderr, "coop: test: town talk spot: Toan before villager %d, apart\n", i);
    }
}

// coop-storywarp test line (DC_COOP_DEBUG; x-door-finished -Case door): the first 30 link ticks the town walks after a scene or a room
// (a story scene's end: Jep's rc1 playtest had P2 floating there, then dropping), each player's height against the ground under them,
// on every copy: the row reads that both stand on it and do not fall.
static void GroundAfterSceneTick() {
    COOP_LOCAL_FN(test) static bool         was_scene = false;
    COOP_LOCAL_FN(test) static std::int64_t from = -1;

    COOP_LOCAL_FN(test) static std::int64_t last = -1;

    if (!CoopDebug() || mode != GAME_MODE_EDIT || !Linked() || CoopWorldsPairApart()) {
        return;
    }
    // (the town's step is not called in a room: link ticks it missed are a room or its scene, now behind)
    if (last >= 0 && NetplayLinkTick() - last > 1) {
        was_scene = true;
    }
    last = NetplayLinkTick();
    if (EdInteriorFlag != 0 || ::GameMode == ED_MODE_EVENT) {
        was_scene = true;
        from = -1;
        return;
    }
    if (::GameMode != ED_MODE_WALK || Chara == nullptr) {
        return;
    }
    if (was_scene) {
        was_scene = false;
        from = NetplayLinkTick();
    }
    if (from < 0 || NetplayLinkTick() - from >= 30) {
        return;
    }

    float toan[4];
    float partner[4];
    float rot[4];
    float ground = 0.0f;

    Chara->GetPosition(toan);
    const bool his = TownGroundAt(toan[0], toan[1], toan[2], &ground, nullptr);
    std::fprintf(stderr, "coop-town: test: after the scene, tick %lld: the game's player y %.2f ground %s%.2f", (long long) (NetplayLinkTick() - from), toan[1],
                 his ? "" : "none ", ground);
    if (CoopTownPartnerPose(partner, rot)) {
        float partner_ground = 0.0f;
        const bool hers = TownGroundAt(partner[0], partner[1], partner[2], &partner_ground, nullptr);

        std::fprintf(stderr, "; the partner y %.2f ground %s%.2f", partner[1], hers ? "" : "none ", partner_ground);
    }
    std::fprintf(stderr, " (link tick %lld)\n", (long long) NetplayLinkTick());
    std::fflush(stderr);
}

void CoopTownTownTalkTick() {
    GroundAfterSceneTick(); // coop-storywarp (the test line)
    TalkHiddenSaid(); // opt8
    // opt8: the world held (every player in a talk or a menu) or running again, said as it changes (x-town-talk's line).
    if (COOP_LOCAL_FN(log) static bool held_was = false; CoopTalkWorldHeld() != held_was) {
        held_was = !held_was;
        std::fprintf(stderr, "coop-talk: the world %s at link tick %lld\n",
                     !held_was ? "runs" : CoopDayTransOn() ? "holds (every player in a talk, a menu, a question or the time of day's scene)" : "holds (every player in a talk, a menu or a question)",
                     (long long) NetplayLinkTick());
        std::fflush(stderr);
    }
    OwnTownEventTick(); // coop-pt1106-batch
    // Test trace (DC_COOP_TEST_VILLAGER_TRACE=1; coop-pt1109b, x-town-hertalk-villagers): how far the town's villagers moved while her talk ran.
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_VILLAGER_TRACE"); trace && EdInteriorFlag == 0) {
        COOP_LOCAL_FN(log) static float     last[10][3] = {};
        COOP_LOCAL_FN(log) static float     moved = 0.0f;
        COOP_LOCAL_FN(log) static float     hers_moved = 0.0f; // (opt8: the villager she talks to, which stops for her as for him)
        COOP_LOCAL_FN(log) static int       hers_walking = 0;  // (opt8: its ticks with its walk sequence on: retail's stop within 20 of a player turns it off)
        COOP_LOCAL_FN(log) static bool      was_talk = false;
        COOP_LOCAL_FN(log) static long long from = 0;

        if (g_talks[TalkSlotOf()].on && !was_talk) {
            moved = 0.0f;
            hers_moved = 0.0f;
            hers_walking = 0;
            from = NetplayLinkTick();
        }
        for (int i = 0; i < 10; i++) {
            sceVu0FVECTOR at;

            EdVillager[i].GetPosition(at);
            if (g_talks[TalkSlotOf()].on && was_talk && EdVillager[i].draw_enabled != 0 && EdVillager[i].villager_id >= 0) {
                moved += std::hypot(at[0] - last[i][0], at[2] - last[i][2]);
                hers_moved += i == g_room_event.villager ? std::hypot(at[0] - last[i][0], at[2] - last[i][2]) : 0.0f;
                hers_walking += i == g_room_event.villager && EdVillager[i].sequence_enabled != 0 ? 1 : 0;
            }
            last[i][0] = at[0];
            last[i][1] = at[1];
            last[i][2] = at[2];
        }
        if (!g_talks[TalkSlotOf()].on && was_talk) {
            std::fprintf(stderr, "coop-town: test: villagers moved %.1f during her talk (%lld link ticks), their walk held %d times and let run %d; her villager moved %.1f, its walk on %d ticks\n", moved,
                         (long long) NetplayLinkTick() - from, g_villagers_held, g_villagers_let, hers_moved, hers_walking);
            g_villagers_held = g_villagers_let = 0;
            std::fflush(stderr);
        }
        was_talk = g_talks[TalkSlotOf()].on;
    }
    // Test hook (DC_COOP_TEST_START_TRACE=1; coop-pt1106-batch, x-town-sign): each change of the town's mode or of its queued event.
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_START_TRACE"); trace) {
        COOP_LOCAL_FN(log) static int        mode_was = -99, start_was = -99;

        if (::GameMode != mode_was || start_event_no != start_was) {
            mode_was = ::GameMode;
            start_was = start_event_no;
            std::fprintf(stderr, "coop-town: test: town mode %d, queued event %d at link tick %lld\n", mode_was, start_was, (long long) NetplayLinkTick());
        }
    }
    if (EdInteriorFlag != 0) {
        return;
    }
    TownTalkApartForTest(); // coop-stage4 r6

    COOP_LOCAL_FN(log) static bool his_was = false;
    const bool  his = HisTownTalkRuns() && g_talks[TownSlotOf(TownBesidePlayer())].on; // (R3 S11 town: hers = the pair partner's talk; player 2's outside a scope)

    if (his != his_was) {
        his_was = his;
        std::fprintf(stderr, "coop-town: his town talk %s beside hers (link tick %lld)\n", his ? "runs" : "over", (long long) NetplayLinkTick());
        std::fflush(stderr);
    }

    COOP_LOCAL_FN(log) static bool town_was = false;

    if (HisTownTalkRuns() != town_was) {
        town_was = HisTownTalkRuns();
        std::fprintf(stderr, "coop-town: his town talk %s (link tick %lld, player %d's copy, she %s)\n", town_was ? "starts" : "ends", (long long) NetplayLinkTick(),
                     coop::LinkPlayer().n(), g_talks[0].on ? "walks on" : "stands");
        std::fflush(stderr);
    }

    if (CoopWorldsPairApart()) {
        HerTalkAtTheSplit(::GameMode == ED_MODE_WALK); // coop-pt1109f
    }
    TalkDoorForTest(); // coop-pt1109f

    // (coop-fx51c, Jep 2026-11-04: no fixed tick waits: =loaded, once a state file, the row's fixture, is put back: the same tick on
    // both linked copies, as gatekey52's DC_WORLDS_EXIT_AT=loaded; a number, from that link tick)
    static const char *const talk_spec = TestEnv("DC_COOP_TEST_TOWN_TALK");
    // (coop-pt1109b: =herloaded, only she is put before the first villager, to talk alone: nobody else's talk stops the villagers)
    static const bool        second_only = talk_spec != nullptr && std::strcmp(talk_spec, "herloaded") == 0;
    static const bool        on_load = talk_spec != nullptr && (std::strcmp(talk_spec, "loaded") == 0 || second_only);
    static const int         at = on_load ? 0 : TestEnvInt("DC_COOP_TEST_TOWN_TALK", -1);
    COOP_LOCAL_FN(test) static int       placed = -1; // the villager, once Toan is placed
    COOP_LOCAL_FN(log) static long long his_from = -1; // his talk's start after that
    COOP_LOCAL_FN(log) static bool      her_done = false;
    TownScopeIf      hooked(HookPlayer()); // (R3 S11 town: the hook's player's body, as every town test hook; player 2's outside a scope)

    if (placed >= 0 && his_from < 0 && HisTownTalkRuns()) {
        his_from = NetplayLinkTick();
    }
    if (at < 0 || her_done || NetplayLinkTick() < at || (on_load && !NetplayStateFileLoaded()) || CoopWorldsPairApart() || !Linked() || Chara == nullptr || Chara->frame == nullptr || CurTown().body == nullptr ||
        (placed < 0 && ::GameMode != ED_MODE_WALK) || (placed >= 0 && (his_from < 0 || NetplayLinkTick() < his_from + 30))) {
        // (the hook waiting, every 600 link ticks: why)
        if (COOP_LOCAL_FN(log) static long long said = -1; at >= 0 && !her_done && NetplayLinkTick() >= at && NetplayLinkTick() / 600 != said) {
            said = NetplayLinkTick() / 600;
            std::fprintf(stderr, "coop: test: town talk spot waits at link tick %lld: apart %d linked %d body %d mode %d placed %d his talk from %lld\n",
                         (long long) NetplayLinkTick(), (int) CoopWorldsPairApart(), (int) Linked(), CurTown().body != nullptr, (int) ::GameMode, placed, his_from);
        }
        return;
    }

    // (a debug start's Norune stands its people only by the houses built: none. The test's villager is the first one set up,
    // drawn from now on, on both copies alike; each one's state said once)
    if (placed < 0) {
        int first = -1;

        for (int i = 0; i < 10; i++) {
            const CNPCharacter &villager = EdVillager[i];

            std::fprintf(stderr, "coop: test: town talk spot: villager %d set up %d id %d drawn %d\n", i, (int) villager.initialized, (int) villager.villager_id,
                         (int) villager.draw_enabled);
            first = first < 0 && villager.initialized != 0 && villager.villager_id >= 0 ? i : first;
        }
        if (first >= 0 && EdVillager[first].draw_enabled == 0) {
            EdVillager[first].draw_enabled = true;
            std::fprintf(stderr, "coop: test: town talk spot: villager %d drawn for the test\n", first);
        }
    }

    for (int i = placed >= 0 ? placed : 0; i < 10; i++) {
        CNPCharacter &villager = EdVillager[i];

        if (villager.initialized == 0 || villager.draw_enabled == 0 || villager.villager_id < 0) {
            if (placed >= 0) {
                break;
            }
            continue;
        }

        sceVu0FVECTOR him;
        sceVu0FVECTOR rot;
        sceVu0FVECTOR to;

        villager.GetPosition(him);
        villager.GetRotation(rot);

        const float side = placed < 0 && !second_only ? 0.6f : -0.6f; // (his, then hers: both in front of it, apart)

        to[0] = him[0] + 9.0f * std::sin(rot[1] + side);
        to[1] = him[1];
        to[2] = him[2] + 9.0f * std::cos(rot[1] + side);
        to[3] = 1.0f;

        const float yaw = std::atan2(him[0] - to[0], him[2] - to[2]);

        if (placed < 0 && !second_only) {
            Chara->SetPosition(to);
            Chara->frame->SetPosition(to);
            Chara->SetRotation(0.0f, yaw, 0.0f);
            Chara->Step();
            placed = i;
        } else {
            sceVu0CopyVector(CurTown().pos, to);
            CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
            CurTown().body->frame->SetRotation(0.0f, yaw, 0.0f);
            CurTown().body->SetRotation(0.0f, yaw, 0.0f);
            her_done = true;
        }
        std::fprintf(stderr, "coop: test: town talk spot: %s before villager %d at (%.1f %.1f %.1f) facing %.2f, link tick %lld, town mode %d\n",
                     her_done ? "player 2" : "Toan", i, to[0], to[1], to[2], yaw, (long long) NetplayLinkTick(), (int) ::GameMode);
        std::fflush(stderr);
        return;
    }
    her_done = true; // (no villager drawn, or it went: said by the test's missing line)
    std::fprintf(stderr, "coop: test: town talk spot: no villager drawn (link tick %lld)\n", (long long) NetplayLinkTick());
}

// coop-roomevent: around a picture of her room event drawn on his copy (its sprites, item, windows, fade), out of sight.
// coop-pt1108b (Jep's 11-08 playtest: P2 talking to the mayor, P1 opens the closet: no camera move on his screen, a black flash on hers): her talk is
// beside the room, so a room event under it is his: its camera and pictures on his copy, out of sight on hers.
// R3 S7b item 4 (Jep 11-28): this copy's own talker's talk (players 2-6 their own copy's; player 1's copy reads player 2's and hides nothing).
// It read player 2's talk and hid on player 2's copy alone: player 3's copy drew Toan's closet over player 3's talk. (Twin below.)
static int BesideTalkCopy() {
    return Mutated("room_hide_pair_copies") ? 2 : ViewTalker();
}

static bool HisEventBesideHerTalk() {
    TalkerFor talker(BesideTalkCopy());

    return g_room_event.on && g_talks[TalkSlotOf()].on && g_indoor.mode == 4; // ED_IN_MODE_EVENT
}

// R3 S7b item 4 (Jep 11-28): another talker's room event (or talk from one) runs, one not this copy's own player's: its pictures out of sight
// here. It read player 2's record and hid on player 1's copy alone, so player 3's copy drew player 2's event and player 3's event was hidden
// on no copy. DC_COOP_MUTATE=room_hide_pair_copies (twin): player 2's alone, on player 1's copy alone, as before.
// coop-openertext (Jep's 12-09 v0.4 playtest, split screen: player 1 opened the mayor's cupboard and "A spiky bug's coming out!" showed on
// player 2's pane too, which looked elsewhere in the room): a room event the game's walker (player 1) started with no talker's event live
// (LiveTalker 0) ran on every copy and had no owner here: the rule below hid players 2-6's own room events alone, so every other copy drew
// player 1's windows, sprites and fade. Not split screen's (each pane is its copy's own frame; separate PCs drew it too). The town outdoors
// already makes it player 1's own (CoopTownTownEventStarts). Now one rule for every player: a room event at one of the room's points that
// anyone may start (RoomEventAnyones: no story, no scene) is its starter's own, player 1's too, drawn out of sight on every other copy.
// Story scenes stay the party's. DC_COOP_MUTATE=walker_room_event_shown (twin): player 1's drawn on every copy, as before.
static bool WalkerOwnRoomEvent() {
    if (EdInteriorFlag == 0 || g_indoor.mode != 4 || LiveTalker() != 0 || EdInInfo == nullptr || EdEventData == nullptr || !Linked() || CoopWorldsSteppedApart()) { // ED_IN_MODE_EVENT
        return false;
    }
    const int event = EdEventInfo.event_no;

    if (event <= 0 || !RoomPointEvent(event)) {
        return false;
    }
    // (asked once a drawn frame: the answer kept for its event, its room's script and its room, so the walkers' asks keep theirs)
    COOP_LOCAL_FN(cache) static const void *program = nullptr;
    COOP_LOCAL_FN(cache) static std::string room;
    COOP_LOCAL_FN(cache) static int         asked = -1;
    COOP_LOCAL_FN(cache) static bool        anyones = false;

    if (program != EdEventData || asked != event || room != EdInInfo->name) {
        program = EdEventData;
        asked = event;
        room = EdInInfo->name;
        anyones = RoomEventAnyones(EdEventData, EdInInfo->name, event);
    }
    return anyones;
}

// coop-closetcam (Jep's 12-10 playtest, split screen: "P1s camera overtakes P2s when P1 opens the closet door in the mayors house"): a room
// event that is its starter's own (WalkerOwnRoomEvent: player 1's, or the group's walker's, at a point anyone may start; or players 2-6's
// own, the live talker's), drawn out of sight on every other copy, each of them on its own camera. The split screen's story scene key
// (CoopWorldsStorySceneKey) counted it a scene every split player's game plays and showed the opener's view across the window.
bool CoopTownOwnRoomEventRuns() {
    return WalkerOwnRoomEvent() || CoopTownHerRoomEventOn();
}

// coop-openertext: once a drawn frame (the fade's draw), player 1's own room event's frames drawn out of sight and in sight on this copy, said
// as it ends (the row's line).
static void WalkerOwnRoomEventCount(bool hidden) {
    COOP_LOCAL_FN(log) static int event = 0;
    COOP_LOCAL_FN(log) static int frames_hidden = 0;
    COOP_LOCAL_FN(log) static int frames_shown = 0;
    const int now = WalkerOwnRoomEvent() ? EdEventInfo.event_no : 0;

    if (event != 0 && now != event) {
        std::fprintf(stderr, "coop-town: player 1's own room event %d over at link tick %lld: drawn %d frames out of sight, %d in sight on %s copy\n", event,
                     (long long) NetplayLinkTick(), frames_hidden, frames_shown, coop::LinkPlayer().host() ? "its opener's" : "another player's");
        std::fflush(stderr);
        frames_hidden = frames_shown = 0;
    }
    event = now;
    if (now != 0) {
        (hidden ? frames_hidden : frames_shown)++;
    }
}

static bool OthersRoomEventOn() {
    const int local = coop::LinkPlayer().n();

    if (Mutated("room_hide_pair_copies")) {
        return local == 1 && g_room_events[kTownBodyPlayer - 1].on;
    }
    for (int p = 2; p <= coop::kMaxPlayers; p++) {
        if (p != local && g_room_events[p - 1].on) {
            return true;
        }
    }
    return WalkerOwnRoomEvent() && !coop::LinkPlayer().host() && !Mutated("walker_room_event_shown");
}

static bool RoomEventHide(int copy = 0) { // (copy 0: any linked copy, the caller's rule names which)
    if ((copy != 0 ? coop::LinkPlayer().n() != copy : coop::LinkPlayer().none()) || Mutated("roomevent_shown")) {
        return false;
    }

    if (g_talk_hidden == gfx::kNullTexture) {
        g_talk_hidden = gfx::CreateRenderTarget(640, 480, true);
    }
    g_talk_previous = gfx::CurrentRenderTarget();
    gfx::SetRenderTarget(g_talk_hidden);
    return true;
}

static void ScenePropsInHand(); // coop-toanfix (below)
static void ScenePropsAway();

bool CoopTownRoomEventHiddenBegin() {
    ScenePropsInHand();
    if (HisEventBesideHerTalk()) {
        const bool hidden = RoomEventHide(BesideTalkCopy());

        if (COOP_LOCAL_FN(log) static long long said = -1; hidden && said < 0) { // (test_six5's closet-beside-a-talk row reads it)
            said = NetplayLinkTick();
            std::fprintf(stderr, "coop-town: an event beside player %d's talk drawn out of sight on its copy at link tick %lld\n", BesideTalkCopy(), said);
            std::fflush(stderr);
        }
        return hidden;
    }
    return OthersRoomEventOn() && RoomEventHide();
}

// Her event's fade: from her event on, till the screen has cleared after it (its fade in runs on after the script ends).
static int g_door_fade_hidden = 0; // coop-pt1106-batch
COOP_LOCAL(g_door_fade_hidden, "this copy's drawing: what it drew and how (presentation)");

static bool g_door_fade_clears = false; // coop-leaveblack: the leaver's fade, not yet cleared on this copy, which stays
COOP_LOCAL(g_door_fade_clears, "this copy's drawing: what it drew and how (presentation)");

void CoopTownDoorFadeStays() {
    g_door_fade_clears = !Mutated("door_fade_end_shown");
}

int CoopTownDoorFadeHiddenTake() {
    const int frames = g_door_fade_hidden;

    g_door_fade_hidden = 0;
    return frames;
}

bool CoopTownRoomFadeHiddenBegin() {
    // coop-pt1106-batch: a door opening together is its leaver's: its fade out of sight on the other's copy (they walk on).
    float colour[4] = {};

    ::EdGetFadeColor(colour);
    // coop-leaveblack: and after the split till it has cleared, as an event's fade below: the stayer's one-frame fade in starts from the fade's
    // full black, so its first frame was black. DC_COOP_MUTATE=door_fade_end_shown (twin): shown from the split on, as before.
    g_door_fade_clears = g_door_fade_clears && colour[3] > 0.0f;
    // localtaint: a draw: it picks only the target this copy's fade is drawn into; after it, only draw caches and coop-openertext's frame counts are written
    const bool opens =CoopWorldsDoorOpens(coop::kHost) && coop::LinkPlayer().joiner(); // (player 1's: the others' is drawn on their own copy, RoomDoorFadeDraw)
    if (opens || g_door_fade_clears) {
        if (g_talk_hidden == gfx::kNullTexture) {
            g_talk_hidden = gfx::CreateRenderTarget(640, 480, true);
        }
        g_talk_previous = gfx::CurrentRenderTarget();
        gfx::SetRenderTarget(g_talk_hidden);
        g_door_fade_hidden += opens ? 1 : 0;
        return true;
    }

    COOP_LOCAL_FN(own) static bool hers = false;
    // coop-pt1108b: his event's fade beside her talk is his, till it has cleared
    COOP_LOCAL_FN(own) static bool his = false;

    his = HisEventBesideHerTalk() || (his && colour[3] > 0.0f);
    if (his) {
        hers = false;
        return RoomEventHide(BesideTalkCopy());
    }
    hers = OthersRoomEventOn() || (hers && colour[3] > 0.0f);
    const bool hidden = hers && RoomEventHide();

    WalkerOwnRoomEventCount(hidden); // coop-openertext
    return hidden;
}

void CoopTownRoomEventHiddenEnd(bool hidden, bool frame_end) {
    if (frame_end) {
        ScenePropsAway(); // (begun again for the frame's windows)
    }
    if (!hidden) {
        if (frame_end) {
            RoomDoorFadeDraw(); // coop-door3
        }
        return;
    }
    gfx::SetRenderTarget(g_talk_previous);
    if (const int live = LiveTalker(); frame_end && live != 0) {
        g_room_events[live - 1].frames_hidden++; // (R3 S7b item 4: the live event's talker's count)
    }
    if (frame_end) {
        RoomDoorFadeDraw(); // coop-door3
    }
}

static bool HidesPartner(int player);

// coop-doorfade: while Toan's door opens (the screen fading out on it), the frames she was drawn in and the first reason
// she was not, said once the door's mode ends (stderr, DC_COOP_DEBUG; the door-fade test reads it).
static int g_doorfade_drawn = 0;
COOP_LOCAL(g_doorfade_drawn, "this copy's drawing: what it drew and how (presentation)");
static int g_doorfade_skipped = 0;
COOP_LOCAL(g_doorfade_skipped, "this copy's drawing: what it drew and how (presentation)");
static int g_doorfade_why = 0;
COOP_LOCAL(g_doorfade_why, "this copy's drawing: what it drew and how (presentation)");
static bool g_doorfade_room = false; // coop-housefade: a room's door
COOP_LOCAL(g_doorfade_room, "this copy's drawing: what it drew and how (presentation)");

// coop-housefade: Toan's door opening on this copy, a town's (the town's mode) or a room's (ED_IN_MODE_DOOR_OPEN).
static bool HisDoorOpens() {
    return EdInteriorFlag != 0 ? g_indoor.mode == 1 : ::GameMode == ED_MODE_DOOR_OPEN;
}

static void DoorFadeNote(bool drawn, int why) {
    if (HisDoorOpens()) {
        g_doorfade_room = EdInteriorFlag != 0;
        (drawn ? g_doorfade_drawn : g_doorfade_skipped)++;
        if (!drawn && g_doorfade_why == 0) {
            g_doorfade_why = why;
        }
    }
}

static void CoopTownDoorFadeSaid() {
    if (!HisDoorOpens() && g_doorfade_drawn + g_doorfade_skipped > 0) {
        if (CoopDebug()) {
            std::fprintf(stderr, "coop-town: p%d door fade: player 2 drawn %d frames, not drawn %d (first why %d: 1 not shown, 2 no body, 4 building, 8 door side), %s\n",
                         coop::LinkPlayer().n(), g_doorfade_drawn, g_doorfade_skipped, g_doorfade_why, g_doorfade_room ? "a room's door" : "a town door");
            std::fflush(stderr);
        }
        g_doorfade_drawn = g_doorfade_skipped = g_doorfade_why = 0;
        g_doorfade_stood = false;
    }
}

// coop-p1body (Jep's rc3 playtest, 11-13: "P1 went to town and P1 turned back into Toan, so two Toans stand in town"; his rule: each
// player looks like their own character in town). Retail makes the game's player Toan at a town's init and the town has only Toan's
// town model, so a player 1 who plays another member (a trade, his own pick: g_member_of) walked the town as Toan. As player 2's
// member is drawn (her walker's body, her skin apart), the game's player's member is drawn in his place: its dungeon model in a body
// of its own (LoadBodyInto: one loader for every player's body), following him (SkinFollow), Toan's own model not drawn. Drawing
// only: Toan stays the town's simulated player (his walk, doors, talks, events, the town's item page), and the body is each copy's
// own (not in the state set or the checksum; its step rolls the draw stream), made from what every copy has alike: the member kept
// for the game's player (g_member_of), the town and the game's mode. Where the town needs Toan himself on screen (his talk, a town
// event or story scene of his, his fishing, the Georama) Toan is drawn for it and the body again after (the stand-in rule).
// Bodies are per player (kMaxPlayers, design for six): a body's two texture blocks are its player's (texture.hpp: 128 to 139).
// Measured 11-14 (BodyBudgetForTest): a body takes 4 to 8 of the table's slots and no staging; six more fit in every town (texslots:
// the table holds 196 + 16 a player, texture.hpp kTextureCount).
// DC_COOP_MUTATE=p1body_off (twin): no body, Toan as before. =p1body_wrong (twin): the other copies load another member's model.
struct TownBody {
    ModelSet      set;
    int           loaded = -1;
    int           map = -1;
    int           motion = -1;
    sceVu0FVECTOR pos = {0.0f, 0.0f, 0.0f, 1.0f};
    sceVu0FVECTOR stepped = {0.0f, 0.0f, 0.0f, 1.0f}; // (coop-ownbody: where its last walk step left it; the draw moves pos)
    int           said_member = -2; // the last line's member, whether it was shown and why not
    int           said_shown = -1;
    const char   *said_why = nullptr;
    int           draws = 0; // frames it was drawn in / Toan was / nobody was, since the last debug line
    int           toan_draws = 0;
    int           none_draws = 0;
    const char   *refused = nullptr; // why its model was not loaded for refused_member in refused_map (Toan is drawn then)
    int           refused_member = -1;
    int           refused_map = -1;
    int           event_ticks = 0; // town ticks the town's event mode has run (GameBodyLoad counts them)
    int           walk_ticks = 0;  // steps in a row it has walked (the resync test hook's)
    int           ticks = 0;
};
TownBody g_town_body[kMaxPlayers];

// coop-p1door: player 1's body at the house's door it opens, on the copies that stay (below, HostDoorStep).
struct HostDoor {
    ModelSet set;
    int      member = -1; // the member loaded, shown through the door (-1: none)
    int      map = -1;
    int      ticks = 0;
};
HostDoor g_host_door;
COOP_LOCAL(g_host_door, "this copy's drawing: a leaver's body at its door (presentation)");

constexpr int kTownBodyBlocks = 128; // player k's body 128 + 2k, its weapon 129 + 2k
constexpr int kTownBodyEventGrace = 8; // town ticks into an event before Toan stands in for it
constexpr int kTownBodySlotsKept = 24; // texture slots left free for the town's own loads (menus, events) after a body's 8 at most

// coop-bodylight trace (DC_COOP_BODYLIGHT_TRACE=1): every 30th town tick, each lit body (and the game's player, retail's own) with
// the area kind under it, its target colour (none: -1), its ambient tint and its fade now (1 full, retail's fade-out floor 0.7).
static long g_bodylight_ticks = 0; // (town ticks lit: the trace's count, alone too)
COOP_LOCAL(g_bodylight_ticks, "this copy's log lines");

static void BodyLightTrace(const char *who, int player, CCharacter *body, int kind) {
    COOP_TEST_SWITCH(bool, on, TestEnv("DC_COOP_BODYLIGHT_TRACE") != nullptr);

    if (!on || g_bodylight_ticks % 30 != 0) {
        return;
    }
    sceVu0FVECTOR at;

    body->GetPosition(at);
    std::fprintf(stderr, "coop-bodylight: p%d tick %ld %s %d at (%.0f %.0f %.0f) kind %d target %d tint (%.0f %.0f %.0f) fade %.2f\n", coop::LinkPlayer().n(),
                 g_bodylight_ticks, who, player, at[0], at[1], at[2], kind, (int) body->ground_ambient_no, body->ambient_tint[0], body->ambient_tint[1],
                 body->ambient_tint[2], body->fade[0]);
}

void CoopTownBodiesGroundLight() {
    if (EditMapInfo == nullptr) {
        return;
    }
    g_bodylight_ticks++;
    // Each body once (a member's body may be a walker's too).
    CCharacter *done[2 * coop::kMaxPlayers] = {};
    int         n = 0;
    auto        light = [&](CCharacter *body, const char *who, int player) {
        if (body == nullptr || body->frame == nullptr || std::find(done, done + n, body) != done + n) {
            return;
        }
        done[n++] = body;

        sceVu0FVECTOR at;

        body->GetPosition(at);
        const int kind = TownAreaKindAt(at);

        if (!Mutated("bodylight_off")) {
            BodyGroundLight(body, kind);
        }
        BodyLightTrace(who, player, body, kind);
    };

    for (int i = 0; i < coop::kMaxPlayers; i++) {
        if (g_towns[i].loaded >= 0) {
            light(g_towns[i].body, "walker", i + 1);
        }
    }
    for (int i = 0; i < coop::kMaxPlayers; i++) {
        if (g_town_body[i].loaded >= 0) {
            light(g_town_body[i].set.body, "member", i + 1);
        }
    }
    if (g_host_door.member >= 0) {
        light(g_host_door.set.body, "leaver", 1); // coop-p1door
    }
    static const bool trace = TestEnv("DC_COOP_BODYLIGHT_TRACE") != nullptr;

    if (trace && Chara != nullptr && Chara->frame != nullptr) { // (the game's player, retail's own light, for the trace)
        sceVu0FVECTOR at;

        Chara->GetPosition(at);
        BodyLightTrace("game", 0, Chara, TownAreaKindAt(at));
    }
}

static int TownBodyBlock(int k) {
    return kTownBodyBlocks + 2 * k;
}

static int TableSlotsOf(int block) { // (block -1: every slot in use)
    int used = 0;

    for (const CTexture &texture : TexManager.textures) {
        used += texture.name[0] != 0 && (block < 0 || texture.block == block) ? 1 : 0;
    }
    return used;
}

// coop-fishing3 (Jep 11-18: "apart, her own screen fishes as Toan"; measured: her copy apart drew her skin standing, her weapon in
// hand, no rod, through all her fishing). Her copy apart plays her as its game's player (Chara), drawn by her skin (TownSkinStep),
// which only her walk (PartnerStep) and her events (TownSkinEventStep) step: the town's fishing mode steps neither, so the skin stood
// as her board's event left it and hid the fishing model's rod, float and hook with the game's player. The own fishing body
// (coop-xiaofish) is the game's player's own member's, GameBodyMember's, which said none on her copy ("her copy's own player"). Now,
// P2 like P1: while the game's player on her copy apart holds the fishing model, his body is her own member's, as player 1's is on
// his copy (loaded, posed in the fishing model's pose, Toan's rod, float and hook in its right hand, no weapon), and her skin is
// not drawn beside it. Her member: TownMember (the members' word for her). DC_COOP_MUTATE=apart_fish_skin (twin): as before.
// coop-foldfisher (v0.3 same rules): any player 2-6's own copy apart, by its real player (NetplayLocalPlayer): it was "the worlds
// layer's self is 2", which a player 3-6's copy apart says too (the layer is two-ended), and its fishing body was then player 2's member
// (TownMember), not its own. DC_COOP_MUTATE=apart_fisher_two (twin): player 2's member and number on every copy apart, as before.
static int OwnApartPlayer() {
    const int player = coop::OwnPlayer().n(); // (its own player apart: the link's local player reads 0 there)

    return CoopWorldsPairApart() && player >= 2 && player <= coop::kMaxPlayers ? (Mutated("apart_fisher_two") ? 2 : player) : 0;
}

static bool HerCopyApart() {
    return OwnApartPlayer() != 0;
}

static bool JoinerPlaysOwnGame();

// Issue #311 (v0.3, two players: town resets in a row after one came out of a house while the other fished alone): her copy apart
// plays her as its game's player only till a merge makes it player 1's (JoinerPlaysOwnGame: the merge's state in here, or a stayer
// merge's catch-up), as the game's player's body (GameBodyMember) already had it. The fishing line's step ties the line to the
// fisher's member's hand (CoopFishBodyLine), so through a merge's catch-up her copy stepped the line from her member's hand while the
// other copy stepped the same ticks from player 1's: the line, float, hook and the pond's fish parted, OUT OF SYNC at the first
// compare (g_fishing, g_ponds), and the fishing set carried the difference into every fishing after it.
// DC_COOP_MUTATE=apart_fisher_through_merge (twin): her member till the copies count as merged, as before.
static int HerApartFisher() {
    if (!HerCopyApart() || Chara == nullptr || !coop::fishbody::HoldsFishingModel(Chara) || Mutated("apart_fish_skin") ||
        (!JoinerPlaysOwnGame() && !Mutated("apart_fisher_through_merge"))) {
        return -1;
    }
    // (its own member: player 2's by TownMember, the members' word with its test hook and its stand-in; a player 3-6's its own word)
    const int player = OwnApartPlayer();
    const int member = TownWalkerMember(player); // (R3 S7b: one member rule)

    return member > CHARA_TOAN && member < 6 ? member : -1;
}

// The player number fisher k is on this copy's lines (k 0: the game's player, the copy's own player apart).
static int FisherNumber(int k) {
    return k == 0 && HerCopyApart() ? OwnApartPlayer() : k + 1;
}

// A joiner's copy (players 2-6) whose game's player is its own: apart, or waiting to join. Not once a merge makes the game's player player
// 1's: her copy takes the host's state (CoopWorldsMergeStateInHere), or a stayer merge's catch-up runs (NetplayStayerMerge), as
// CoopTownSkinsToan's hide reads it. v0.3 playtest 2 item 14 (Jep 11-30: "When P1 left the dungeon and joined P2 in the town, they showed
// as toan for a few frames before loading xiao"; never-see-Toan): she stayed in Norune, he came back as Xiao; her copy's game's player was
// his Toan from the merge's start (the Toan hide ends there), but his member's body waited for the copies to count as merged (link tick 33
// of the catch-up: "her copy's own player" till then), so her screen drew his Toan for those ticks. Now his body loads and stands for him
// from the merge's start. DC_COOP_MUTATE=arrival_toan (twin): her copy's own player till merged, as before.
static bool JoinerPlaysOwnGame() {
    if (!NetplayJoins() || (!CoopWorldsPairApart() && NetplayLinkUp())) {
        return false;
    }
    return Mutated("arrival_toan") || (!CoopWorldsMergeStateInHere() && !NetplayStayerMerge());
}

// The member the game's player's body shows on this copy now, or -1 with why not.
static bool HostDoorGone(); // coop-p1door (below)

// coop-outdoorscene: the player who plays a story scene in a group without player 1, in a room or outdoors (0 none): outdoors not for an
// arrival event's first ticks (GameBodyToanNeeded), which would load a body and swap it for the walker's and back.
static int SceneLeaderShown() {
    return EdInteriorFlag != 0 || g_town_body[0].event_ticks >= kTownBodyEventGrace ? CoopTownSceneLeader() : 0;
}

// v0.4 item 15 (Jep 12-05: "if P2 plays Ruby and the scene is Toan talking to Ruby, Toan stays Toan"): a story scene's model swap (a player's
// own member drawn in Toan's part) only when that member is not one of the scene's own actors (its loaded NPCs: the cat in Toan's house is
// Xiao's c04cat); else retail's cast, Toan. Who stands in is decided only where there is no such conflict, for every player alike.
// DC_COOP_MUTATE=scene_cast_swapped (twin): swapped in all the same, as before (Xiao holding Xiao).
static bool SceneCastHas(int member) {
    const bool story = mode == GAME_MODE_EDIT && (EdInteriorFlag != 0 ? g_indoor.mode == 4 : ::GameMode == ED_MODE_EVENT);

    return story && member > CHARA_TOAN && member < 6 && CoopWorldsSceneCastHas(member) && !Mutated("scene_cast_swapped");
}

static int GameBodyMember(const char **why) {
    // coop-foldself test hook (DC_COOP_TEST_SELF_TRACE=1): apart, every 120th ask, the player this copy's own rules name (its role says 2
    // on every joiner's copy): its own player and the fisher number of its game's player.
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_SELF_TRACE"); trace && CoopWorldsPairApart()) {
        COOP_LOCAL_FN(log) static int asks = 0;

        if (asks++ % 120 == 0) {
            std::fprintf(stderr, "coop-self: test: this copy apart: its own player %d, its game's player fishes as player %d (role %d) at tick %d\n",
                         OwnApartPlayer(), FisherNumber(0), NetplayJoins() ? 2 : 1, asks);
        }
    }
    if (!Enabled() || Mutated("p1body_off")) {
        *why = "off";
        return -1;
    }
    if (const int her = HerApartFisher(); her >= 0) { // coop-fishing3: her fishing apart, in her own member's body
        return her;
    }
    // (player 2's copy apart, or waiting to join: its game's player is hers, drawn by her skin, TownSkinStep)
    if (JoinerPlaysOwnGame() || g_town_skin) { // (coop-foldself: any joiner copy apart)
        *why = "her copy's own player";
        return -1;
    }
    // coop-toanfix3: a story scene in a group without player 1: its game's player is the group's lowest player
    if (const int leader = SceneLeaderShown(); leader != 0) {
        const int own = TownWalkerMember(leader);

        *why = "the scene's player plays Toan";
        return own > CHARA_TOAN && own < 6 ? own : -1;
    }
    if (HostDoorGone()) {
        *why = "player 1 went into a house";
        return -1;
    }
    int member = coop::Member(0); // (coop-memberstage4 item 4: the members' word for player 1)

    if (member <= CHARA_TOAN || member >= 6) {
        *why = "he plays Toan";
        return -1;
    }
    if (WalkerShowsMember(member)) { // (R3 S11 town: any walker of 2-6)
        *why = "another player's walker is that member";
        return -1;
    }
    return member;
}

// Why the town needs Toan himself on screen now (the stand-in rule), or nullptr: the body is drawn.
static bool FishBodyShown(int k); // coop-xiaofish (below)
extern int  g_town_owner;       // (the walker's player, below)

static const char *GameBodyToanNeeded() {
    // coop-toanfix (Jep 11-30: nobody sees Toan unless they play him): a room's story scene too is played by his own member's body, in Toan's
    // pose (GameBodyScenePose). DC_COOP_MUTATE=room_scene_toan (twin): Toan, as before.
    const bool scene_toan = Mutated("room_scene_toan");

    if (scene_toan && SceneHolds()) {
        return "a story scene";
    }
    // coop-xiaofish: his fishing in his own member's body (the fishing model's rod, float and hook beside it), Toan's not drawn
    if (FishBodyShown(0)) {
        return nullptr;
    }
    // coop-ownbody (Jep's v0.3 playtest, 11-23: playing Ruby, "she turns into Toan" at the fishing sign and talking to a villager
    // indoors): a talk and a town event that is no story scene keep his own member's body, which follows the game's player through it
    // (GameBodyHoldStep: his place and facing, his stand/walk/run, else he stands; a member is never drawn as Toan). Toan stood in for
    // every talk and town event. DC_COOP_MUTATE=talk_body_toan (twin): Toan stands in for them, as before.
    const bool toan_talks = Mutated("talk_body_toan");

    if ((toan_talks && CoopTalkOn(0)) || CoopFishingOn(0)) {
        return CoopTalkOn(0) ? "his talk" : "his fishing";
    }
    if (EdInteriorFlag != 0) {
        // (the room's own modes: 3 its talk, 4 its event; her own room event is hers, he walks beside it)
        // (R3 S11 town: any talker's, players 2-6; outside a talker scope it read player 2's alone)
        const bool others = Mutated("town_reads_slot1") ? g_room_events[coop::PlayerSlot(2)].on : AnyRoomEventOn();

        return others ? nullptr : g_indoor.mode == 3 && toan_talks ? "his talk" : g_indoor.mode == 4 && scene_toan ? "a room event" : nullptr;
    }
    switch (::GameMode) {
        case ED_MODE_TALK:
            return toan_talks ? "his talk" : nullptr;
        case ED_MODE_EVENT:
            // (another player's own event: he walks beside it. An event's first ticks: what stood before stays. A town's arrival runs
            // its arrival event, 128, which ends in four ticks where it has no scene to show: Toan stood there for those ticks at
            // every arrival and after every resync's town load.)
            // coop-cavewalk (Jep 11-16, the member rules: a player who plays another member and walks into the cave apart is seen as that
            // member, not Toan): on a copy apart the event is its own player's alone, and his body follows what it does to the game's player
            // (GameBodyEventStep: his walk, else he stands), so Toan stands in for none of it. DC_COOP_MUTATE=event_body_toan (twin): Toan,
            // as before.
            if (CoopWorldsPairApart() && !Mutated("event_body_toan")) {
                return nullptr;
            }
            // coop-ownbody: together as well (the fishing sign's event 11, a villager's event): his body follows it (CoopTownEventStep)
            if (!toan_talks) {
                return nullptr;
            }
            return CoopTownOwnTownEvent() >= 2 || (g_town_body[0].event_ticks < kTownBodyEventGrace) ? nullptr : "a town event";
        case ED_MODE_FISHING:
            return "his fishing";
        case ED_MODE_GEORAMA:
        case ED_MODE_GEORAMA_MENU_INIT:
        case ED_MODE_GEORAMA_MENU:
        case ED_MODE_RETURN_MENU_GEORAMA:
            return "the Georama";
        default:
            return CoopTownHidesToan() ? "the Georama" : nullptr;
    }
}

static bool GameBodyLoadedNow(const TownBody &body) {
    return body.loaded >= 0 && body.map == MapNo && body.set.body != nullptr && body.set.body->frame != nullptr && TableSlotsOf(TownBodyBlock(0)) > 0;
}

// One line each time what stands for the game's player changes on this copy (the rows read it: the member, its model, shown or
// Toan and why).
static void GameBodySay(TownBody &body, int member, int state, const char *why) {
    if (member == body.said_member && state == body.said_shown && why == body.said_why) {
        return;
    }
    body.said_member = member;
    body.said_shown = state;
    body.said_why = why;
    std::fprintf(stderr, "coop-body: p%d player 1 in town %d%s: member %d, %s (%s) at link tick %lld, town mode %d event %d\n", coop::LinkPlayer().n(), MapNo,
                 EdInteriorFlag != 0 ? " indoors" : "", member, state == 1 ? "his body drawn, Toan not" : state == 2 ? "nobody drawn" : "Toan drawn",
                 state == 1 ? charaNameTbl[body.loaded] : why != nullptr ? why : "", (long long) NetplayLinkTick(), (int) ::GameMode,
                 ::GameMode == ED_MODE_EVENT ? (int) EdEventInfo.event_no : -1);
}

// What stands for the game's player on this copy now (draw and step ask alike): 0 Toan, 1 his body, 2 nobody: his member's body
// is not loaded yet (a town's first frames, before his first step loads it; the frames after a resync's town load), where Toan
// would flash (Jep, 2026-10-26, of player 2's: "should not turn into toan at any point"). A body that could not load: Toan.
static int GameBodyState() {
    TownBody   &body = g_town_body[0];
    const char *why = nullptr;
    const int   member = GameBodyMember(&why);
    int         state = 0;

    // v0.3 playtest 2 (G2, Jep 11-30; never-see-Toan, Jep's rule): her copy joining from the lobby drew the town from the host's checkpoint
    // first (the save's story, no members' words: "he plays Toan") for the ticks till the state set's take (29 on PC-02, test_notoan's
    // lobby row), so his Toan stood there before his Ruby. Till the take, nobody stands for him, as while his body loads.
    // DC_COOP_MUTATE=checkpoint_toan (twin): Toan, as before.
    if (member < 0 && !g_town_skin && !JoinerPlaysOwnGame() && NetplaySnapshotAwaited() && !Mutated("checkpoint_toan")) {
        GameBodySay(body, member, 2, "his member comes with the state set (a join's checkpoint)");
        return 2;
    }
    if (member >= 0) {
        const bool loaded = GameBodyLoadedNow(body) && body.loaded == member;

        why = GameBodyToanNeeded();
        if (why == nullptr && SceneCastHas(member)) {
            why = "his member is in the scene's cast: retail's cast, Toan";
        }
        if (why == nullptr && !loaded) {
            const bool refused = body.refused != nullptr && body.refused_member == member && body.refused_map == MapNo;

            why = refused ? body.refused : "his body loads on his next step";
            state = refused ? 0 : 2;
        } else if (why == nullptr) {
            state = 1;
        }
    }
    GameBodySay(body, member, state, why);
    return state;
}

// Each town tick, whatever the town's mode (its walk, a talk, an event: CoopTalkIntoSlots, before the mode's own step), and right
// after a state set (CoopTownSnapshotApplied): the body loaded for his member (in this town, again after a town's load or a state
// set emptied its blocks), let go when he plays Toan. Left to his next walking step, a town's arrival event or a resync's town load
// drew Toan (or nobody) for the ticks between. Returns whether his body is loaded.
static bool GameBodyLoadFor(TownBody &body, int member);
static void FishBodyTick(); // coop-xiaofish (below)

bool GameBodyLoad() {
    TownBody   &body = g_town_body[0];
    const char *why = nullptr;
    const int   member = GameBodyMember(&why);

    if (mode != GAME_MODE_EDIT || Chara == nullptr || Chara->frame == nullptr || SaveData == nullptr || SaveData->GetDngStatus() == nullptr || pEditGround == nullptr ||
        EditMapInfo == nullptr) {
        return false;
    }
    FishBodyTick(); // coop-xiaofish
    return GameBodyLoadFor(body, member);
}

static bool GameBodyLoadFor(TownBody &body, int member) {
    if (member < 0) {
        if (body.loaded >= 0) {
            TexManager.DeleteTextureBlock(TownBodyBlock(0));
            TexManager.DeleteTextureBlock(TownBodyBlock(0) + 1);
            TexManager.CleanUpTextureList();
            body.loaded = -1;
        }
        GameBodyState();
        return false;
    }
    if (body.loaded != member || !GameBodyLoadedNow(body)) {
        // (a full table stops the game: texture.cpp TextureSlotTaken; never loaded into a table that full)
        const int free_slots = PortTextureSlotsLimit() - TableSlotsOf(-1) + TableSlotsOf(TownBodyBlock(0)) + TableSlotsOf(TownBodyBlock(0) + 1);

        body.loaded = -1;
        if (body.refused != nullptr && body.refused_member == member && body.refused_map == MapNo) {
            GameBodyState();
            return false; // (not tried again each tick: in the next town, or as another member)
        }
        const int got = free_slots < 8 + kTownBodySlotsKept ? -1 : LoadBodyInto(body.set, member, TownBodyBlock(0), TownBodyBlock(0) + 1, "player 1's town body's");

        if (got != 2) {
            body.refused = got < 0 ? "the texture table is too full for his body" : "his body's model did not load";
            body.refused_member = member;
            body.refused_map = MapNo;
            std::fprintf(stderr, "coop-body: p%d player 1's town body not loaded: member %d in town %d: %s (%d of %d texture slots free)\n", coop::LinkPlayer().n(), member,
                         MapNo, body.refused, free_slots, PortTextureSlotsLimit());
            GameBodyState();
            return false;
        }
        body.refused = nullptr;
        body.loaded = member;
        body.map = MapNo;
        body.motion = -1;
        Chara->GetPosition(body.pos);
        std::fprintf(stderr, "coop-body: p%d player 1's town body loaded: member %d (%s) in town %d, blocks %d and %d, %d and %d texture slots, table %d of %d\n",
                     coop::LinkPlayer().n(), member, charaNameTbl[member], MapNo, TownBodyBlock(0), TownBodyBlock(0) + 1, TableSlotsOf(TownBodyBlock(0)),
                     TableSlotsOf(TownBodyBlock(0) + 1), TableSlotsOf(-1), PortTextureSlotsLimit());
    }
    return true;
}

void GameBodyEventTick() {
    TownBody &body = g_town_body[0];

    body.event_ticks = EdInteriorFlag == 0 && ::GameMode == ED_MODE_EVENT ? body.event_ticks + 1 : 0;
}

// Each town tick the game's player walks (the town's and a room's walk, a door's opening): his body stepped where he stands.
static void DoorMembersForTest(); // coop-dooranim (by GameBodyDraw)

void GameBodyStep() {
    TownBody &body = g_town_body[0];

    DoorMembersForTest();

    if (!GameBodyLoad() || GameBodyState() != 1) {
        return;
    }
    float step = 0.0f;

    const int motion_was = body.motion;

    DrawRngEnter(); // (drawing only: its step rolls the draw stream, never the lockstep's)
    // coop-ownbody (Jep's v0.3 playtest, 11-23: playing Ruby, "no walking animation indoors"): his walk is measured from where its last
    // step left it. A room steps him before its walk moves the game's player, and the frame drawn in between had put pos where he stood
    // (GameBodyDraw), so every step read 0 there and he stood while moving. DC_COOP_MUTATE=room_walk_drawn (twin): from pos, as before.
    float    *from = Mutated("room_walk_drawn") ? body.pos : body.stepped;
    const int motion = SkinFollow(body.set.body, from, body.motion, &step);

    std::copy(from, from + 4, body.pos);
    std::copy(from, from + 4, body.stepped);

    CoopDoorBodyFollow(body.set.body); // coop-dooranim
    body.set.body->ShadowStep();
    if (!FishBodyIs(body.set.body)) { // coop-gorofish: a fisher's cloth steps in his fishing pose (FishBodiesClothStep)
        body.set.body->ClothStep(0);
    }
    DrawRngLeave();
    // DC_COOP_DEBUG: each change of its walk (stand, walk, run: keyCtrl's motion from how far he moved), which the rows read.
    if (CoopDebug() && motion != motion_was) {
        std::fprintf(stderr, "coop-body: p%d player 1's body walk: motion %d -> %d, step %.2f, at link tick %lld\n", coop::LinkPlayer().n(), motion_was, motion, step,
                     (long long) NetplayLinkTick());
    }
    // Test hook (DC_COOP_TEST_BODY_RESYNC=1, t-p1body's resync): on every copy but player 1's, linked, once his body has walked (20 steps
    // in a row) and stands again, the game's random is knocked once (as DC_NETPLAY_TEST_DESYNC_AT's): the next checksum parts the copies and the
    // link resyncs, on the row's own event, no tick count.
    body.walk_ticks = step >= 0.1f && step <= 8.0f ? body.walk_ticks + 1 : 0;
    // DC_COOP_DEBUG, every 30th tick: what the rows read by numbers (the model, where it stands against Toan, its walk, its
    // sheets bound, the frames it and Toan were drawn in since the last line).
    if (CoopDebug() && ++body.ticks % 30 == 0) {
        sceVu0FVECTOR toan;
        int           bound = 0;

        Chara->GetPosition(toan);
        for (const CTexture &texture : TexManager.textures) {
            const unsigned tbp = (unsigned) (texture.tex0 & 0x3FFF), cbp = (unsigned) ((texture.tex0 >> 37) & 0x3FFF);

            bound += texture.name[0] != 0 && texture.block == TownBodyBlock(0) && dc::render::PortKeyLive(tbp) && (cbp == 0 || dc::render::PortKeyLive(cbp)) ? 1 : 0;
        }
        std::fprintf(stderr,
                     "coop-body: p%d player 1's body: member %d model %s at (%.1f %.1f %.1f), %.1f from Toan, step %.2f motion %d, %d of %d sheets bound, "
                     "drawn %d frames, Toan %d, nobody %d, at link tick %lld\n",
                     coop::LinkPlayer().n(), body.loaded, charaNameTbl[body.loaded], body.pos[0], body.pos[1], body.pos[2], DistVector(body.pos, toan), step, motion, bound,
                     TableSlotsOf(TownBodyBlock(0)), body.draws, body.toan_draws, body.none_draws, (long long) NetplayLinkTick());
        body.draws = body.toan_draws = body.none_draws = 0;
    }
}

// coop-cavewalk: each tick of a town event on a copy apart (CoopTownEventStep), his body follows what the event does to the game's
// player (EventFollow), as her skin does on hers. Returns whether his body stands for him (its place, member and motion out).
bool GameBodyEventStep(float *pos, int *member, int *motion) {
    TownBody &body = g_town_body[0];

    if (!GameBodyLoad() || GameBodyState() != 1) {
        return false;
    }
    DrawRngEnter(); // (drawing only)
    EventFollow(body.set.body, body.pos, body.motion);
    DrawRngLeave();
    std::copy(body.pos, body.pos + 4, pos);
    *member = body.loaded;
    *motion = body.set.body->motion_no;
    return true;
}

// The town's and a room's draw of the game's player: whether Toan's own model is left out this frame (his body drawn in his
// place, or nobody while it loads).
static int g_game_body_drawn_state = 0;
COOP_LOCAL(g_game_body_drawn_state, "a test's line: the game's player's last draw state (presentation)");

static bool GameBodyDrawn() {
    TownBody  &body = g_town_body[0];

    // Test lines (DC_COOP_TEST_TOWN_TALK set: t-p1body's pad waits on them, whatever stands for him): his talk's start and end.
    if (static const bool test = TestEnv("DC_COOP_TEST_TOWN_TALK") != nullptr; test) {
        COOP_LOCAL_FN(log) static bool was = false;
        const bool  talks = EdInteriorFlag == 0 && (::GameMode == ED_MODE_TALK || CoopTalkOn(0));

        if (talks != was) {
            was = talks;
            std::fprintf(stderr, "coop: test: his town talk %s at link tick %lld\n", talks ? "runs" : "is over", (long long) NetplayLinkTick());
        }
    }
    const int state = GameBodyState();

    (state == 1 ? body.draws : state == 2 ? body.none_draws : body.toan_draws)++;
    g_game_body_drawn_state = state; // (DC_COOP_TEST_DRAWN_MEMBERS: TownDrawnSay)
    return state != 0;
}

// coop-xiaofish (Jep 11-16: each player fishes as their own character; Xiao first; coop-fishing3 11-18: every member). Retail's fishing has one model, Toan's
// (c01d_turi: his body with the rod, float and hook), loaded into the fisher's body by the board's event, so every fisher turned
// into Toan. Now a fisher whose member has a bone map (coop_fishbody.cpp) keeps that model for everything the game's fishing
// reads, and what is drawn is their own member's model in Toan's pose of that frame, with Toan's rod, float and hook carried in
// its right hand and no weapon (Jep: nobody holds a weapon while fishing). The rod hangs on the drawn body's right hand (its
// holding point, turning with the hand), not on Toan's hidden one: where its tip is goes into the fishing line's simulation on
// every copy (CoopFishBodyLine, from EdFishingLineStep: the rod's tip, the float and the hook), worked out from the fishing model's frames and the two models' rest
// poses alone, so every copy steps the same line whether or not it draws the body. The body is each copy's own, as the game's
// player's (g_town_body: player k's set, blocks 128 + 2k). Player 2's copy apart, whose game's player is hers: her own body as
// the game's player's (coop-fishing3, HerApartFisher). DC_COOP_MUTATE=fishbody_toan (twin): Toan, as before.
// coop-six5 (N7): fisher k's town walker (player 2's; a player 3-6 in play: its own town body), or null. DC_COOP_MUTATE=fisher_props_seats_off
// (twin): player 2's alone, as before (a star fisher drawn as the fishing model, Toan, with its weapon).
static TownWalker *FisherWalker(int k) {
    if (k == g_town_owner) {
        return k >= 1 ? &TownOf(k + 1) : &CurTown(); // (R3 S11 town: the owner's own walker, player k + 1)
    }
    // seat3evbag (main's --seat 3 fishing rows, as R3 S2b's WalkerFor): a pair partner 3-6 fishes on its own walker too; NetplaySeatPlays
    // leaves the pair partner out, so player 3 as the pair partner fished drawn as Toan. DC_COOP_MUTATE=fisher_pair_seats_only (twin): as before.
    const bool plays = Mutated("fisher_pair_seats_only") ? NetplaySeatPlays(coop::PlayerFromWire(k + 1)) : TownBodyPlays(k + 1);

    if (k >= 2 && k < kMaxPlayers && !Mutated("fisher_props_seats_off") && plays && g_towns[k].body != nullptr) {
        return &g_towns[k];
    }
    return nullptr;
}

// Its body while it is shown, or null.
static CCharacter *FisherBody(int k) {
    TownWalker *walker = FisherWalker(k);

    return walker != nullptr && walker->visible ? walker->body : nullptr;
}

static int FishMember(int k) {
    if (!Enabled() || EdInteriorFlag != 0) {
        return -1;
    }
    if (k == 0) {
        if (const int her = HerApartFisher(); her >= 0) { // coop-fishing3: her copy apart (GameBodyMember's notes)
            return her;
        }
        // (as GameBodyMember, without its draw-only twin: the line's step is every copy's alike)
        if (Mutated("p1body_off") || JoinerPlaysOwnGame() || g_town_skin) { // (v0.3 playtest 2 item 14: GameBodyMember's one rule)
            return -1;
        }
        const int member = coop::Member(0);

        return member > CHARA_TOAN && member < 6 && !WalkerShowsMember(member) ? member : -1; // (R3 S11 town: any walker of 2-6)
    }
    const TownWalker *walker = FisherWalker(k);

    return walker != nullptr && walker->visible && walker->body != nullptr ? walker->loaded : -1;
}

// The body player k fishes in (the game's player's own, a walker's), holding the fishing model, or null.
static CCharacter *FishFisher(int k) {
    CCharacter *fisher = k == 0 ? Chara : FisherBody(k);

    return fisher != nullptr && coop::fishbody::Mapped(FishMember(k)) && coop::fishbody::HoldsFishingModel(fisher) ? fisher : nullptr;
}

static bool FishBodyLoadedNow(int k, int member) {
    const TownBody &body = g_town_body[k];

    return body.loaded == member && body.map == MapNo && body.set.body != nullptr && body.set.body->frame != nullptr && TableSlotsOf(TownBodyBlock(k)) > 0;
}

// Player k's own member's body is drawn for their fishing on this copy now.
static bool FishBodyShown(int k) {
    return k >= 0 && k < kMaxPlayers && FishFisher(k) != nullptr && FishBodyLoadedNow(k, FishMember(k));
}

struct FishBodySeen {
    int  own = 0, toan = 0; // frames the fisher was drawn in their own body / as Toan while holding the fishing model
    int  weapon = 0;        // times player k's weapon was drawn (ever), and the count at their last fishing draw
    int  weapon_then = 0;
    bool said = false;
};
static FishBodySeen g_fish_seen[kMaxPlayers];
COOP_LOCAL(g_fish_seen, "this copy's drawing: what it drew and how (presentation)");

// Each town tick: a walker's fishing body loaded while they hold the fishing model (the game's player's is his town body, loaded
// by GameBodyLoad), let go after. Test hook DC_COOP_TEST_FISHBODY_P1=<member>: the game's player plays that member (every copy,
// the tick after it is not so: a state file's load puts the fixture's back).
static void FishPropsEnd(int k);

static void FishBodyTick() {
    // (a draw's fishing model is itself again before anything steps: every frame's draw ends it, this is the belt)
    for (int k = 0; k < kMaxPlayers; k++) { // (coop-six5 N7: every fisher's)
        FishPropsEnd(k);
    }
    if (static const int p1 = TestEnvInt("DC_COOP_TEST_FISHBODY_P1", -1); p1 > 0 && p1 < 6 && coop::Member(0) != p1) {
        // (the tick after it is seen not so: a state file's load is checked against its saved sum on the load's own tick)
        COOP_LOCAL_FN(test) static long long seen = -1;

        if (seen >= 0 && NetplayLinkTick() > seen) {
            coop::SetMember(0, p1, coop::MemberWhy::kTest);
            seen = -1;
        } else if (seen < 0) {
            seen = NetplayLinkTick();
        }
    }
    for (int k = 1; k < kMaxPlayers; k++) {
        TownBody  &body = g_town_body[k];
        const int  member = FishMember(k);
        const bool wanted = FishFisher(k) != nullptr;

        if (!wanted) {
            if (body.loaded >= 0) {
                TexManager.DeleteTextureBlock(TownBodyBlock(k));
                TexManager.DeleteTextureBlock(TownBodyBlock(k) + 1);
                TexManager.CleanUpTextureList();
                std::fprintf(stderr, "coop-fishbody: p%d player %d's fishing body let go (member %d) at link tick %lld\n", coop::LinkPlayer().n(), k + 1, body.loaded,
                             (long long) NetplayLinkTick());
                body.loaded = -1;
            }
            continue;
        }
        if (FishBodyLoadedNow(k, member) || (body.refused != nullptr && body.refused_member == member && body.refused_map == MapNo)) {
            continue;
        }
        const int free_slots = PortTextureSlotsLimit() - TableSlotsOf(-1) + TableSlotsOf(TownBodyBlock(k)) + TableSlotsOf(TownBodyBlock(k) + 1);
        const int got = free_slots < 8 + kTownBodySlotsKept ? -1 : LoadBodyInto(body.set, member, TownBodyBlock(k), TownBodyBlock(k) + 1, "a fisher's own body's");

        if (got != 2) {
            body.refused = got < 0 ? "the texture table is too full for the body" : "the body's model did not load";
            body.refused_member = member;
            body.refused_map = MapNo;
            body.loaded = -1;
            std::fprintf(stderr, "coop-fishbody: p%d player %d's fishing body not loaded: member %d: %s (%d of %d texture slots free): drawn as Toan\n",
                         coop::LinkPlayer().n(), k + 1, member, body.refused, free_slots, PortTextureSlotsLimit());
            continue;
        }
        body.refused = nullptr;
        body.loaded = member;
        body.map = MapNo;
        body.set.body->SetMotion(0, 0);
        body.set.body->Step();
        std::fprintf(stderr, "coop-fishbody: p%d player %d's fishing body loaded: member %d (%s), blocks %d and %d, %d texture slots, table %d of %d, at link tick %lld\n",
                     coop::LinkPlayer().n(), k + 1, member, charaNameTbl[member], TownBodyBlock(k), TownBodyBlock(k) + 1, TableSlotsOf(TownBodyBlock(k)), TableSlotsOf(-1),
                     PortTextureSlotsLimit(), (long long) NetplayLinkTick());
    }
    // The twin's own line (DC_COOP_MUTATE=fishbody_toan): a player who would fish in their own body has held the fishing model
    // 30 ticks as Toan (x-fishbody's twin stops on it, both copies' starts long said).
    if (Mutated("fishbody_toan")) {
        COOP_LOCAL_FN(log) static int held[kMaxPlayers] = {};

        for (int k = 0; k < kMaxPlayers; k++) {
            CCharacter *fisher = k == 0 ? Chara : FisherBody(k);

            held[k] = fisher != nullptr && FishMember(k) > CHARA_TOAN && coop::fishbody::HoldsFishingModel(fisher) ? held[k] + 1 : 0;
            if (held[k] == 30) {
                std::fprintf(stderr, "coop-fishbody: p%d player %d has fished 30 ticks as Toan (fishbody_toan) at link tick %lld\n", coop::LinkPlayer().n(), FisherNumber(k),
                             (long long) NetplayLinkTick());
            }
        }
    }
    // One line each time who is drawn for a fisher changes (the rows read it).
    for (int k = 0; k < kMaxPlayers; k++) {
        const bool shown = FishBodyShown(k);

        if (shown != g_fish_seen[k].said) {
            g_fish_seen[k].said = shown;
            g_fish_seen[k].own = g_fish_seen[k].toan = 0;
            std::fprintf(stderr, "coop-fishbody: p%d player %d fishes %s at link tick %lld\n", coop::LinkPlayer().n(), FisherNumber(k),
                         shown ? "in their own member's body, Toan's rod in its right hand" : "no more in their own member's body", (long long) NetplayLinkTick());
        }
    }
}

// The fishing line's step (EdFishingLineStep, every copy, each fishing tick of chara): the rod's tip where the member's hand holds
// the rod, the float and the hook as far from where the motion keys them as that tip is from Toan's. Test lines
// (DC_COOP_TEST_FISHBODY): each tick's numbers, which the rows hold to their limits and to debug\tools\anim\check.py's on the same
// motion frame; and for every fisher, whoever they are drawn as, the box round the drawn body's joints (two fishers stand apart).
void CoopFishBodyLine(CCharacter *chara, float *rod, float *float_pos, float *hook_pos) {
    int k = chara == Chara ? 0 : -1;

    for (int i = 1; k < 0 && i < kMaxPlayers; i++) {
        k = FisherBody(i) != nullptr && FisherBody(i) == chara ? i : -1;
    }
    if (k < 0) {
        return;
    }
    static const bool test = TestEnvOn("DC_COOP_TEST_FISHBODY");
    const int         member = FishMember(k);
    const bool        own = FishFisher(k) == chara;

    if (test) {
        float low[3], high[3];

        if (coop::fishbody::DrawnBox(chara, own ? member : -1, low, high)) {
            std::fprintf(stderr, "coop-fishbody: test: fisher player %d drawn as member %d motion %d: joints from (%.2f %.2f %.2f) to (%.2f %.2f %.2f) at link tick %lld\n", k + 1,
                         own ? member : 0, chara->motion_no, low[0], low[1], low[2], high[0], high[1], high[2], (long long) NetplayLinkTick());
        }
    }
    coop::fishbody::Numbers n;
    coop::fishbody::Rod     held;

    if (!own || !coop::fishbody::Solve(chara, member, &held, test ? &n : nullptr)) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        rod[i] = held.tip[i];
        float_pos[i] += held.prop_step[i]; // (coop-fishhold: the drawn left hand's step where Toan's left hand holds them)
        hook_pos[i] += held.prop_step[i];
    }
    if (test) {
        const MOTION_STATE &state = chara->motion_type.state;

        std::fprintf(stderr,
                     "coop-fishbody: test: player %d member %d motion %d frame %d>%d time %.3f hand (%.3f %.3f %.3f) left (%.3f %.3f %.3f) hold (%.3f %.3f %.3f) "
                     "tip (%.3f %.3f %.3f) leftrod %.3f toan %.3f ankles %.3f %.3f drift %.3f %.3f floor %.3f bend %.1f %.1f %.1f %.1f toan %.1f %.1f %.1f %.1f "
                     "at link tick %lld\n",
                     k + 1, member, chara->motion_no, (int) state.frame, (int) state.next_frame, state.time, n.hand[0], n.hand[1], n.hand[2], n.left[0], n.left[1],
                     n.left[2], n.hold[0], n.hold[1], n.hold[2], n.tip[0], n.tip[1], n.tip[2], n.left_rod, n.left_rod_toan, n.ankle_rise[0], n.ankle_rise[1],
                     n.ankle_slide[0], n.ankle_slide[1], n.floor, n.bend[0], n.bend[1], n.bend[2], n.bend[3], n.bend_toan[0], n.bend_toan[1], n.bend_toan[2],
                     n.bend_toan[3], (long long) NetplayLinkTick());
    }
}

// What the fishing model's draw of a frame drew, read back from its frames while they stood as drawn (FishPropsEnd), for the
// rows: where the rod's own holding point was (its origin and line as its frame had them), and every part of Toan's model in the
// draw by name.
struct FishDrawn {
    bool  on = false;
    float rod_hold[4] = {}, rod_axis[3] = {};
    float rod_tip[4] = {}; // coop-fishline: the drawn rod's tip (its "sao" frame), where the line must start
    char  toan_parts[320] = "";
    int   toan_count = 0;
};
static FishDrawn g_fish_drawn[kMaxPlayers];
COOP_LOCAL(g_fish_drawn, "this copy's drawing: what it drew and how (presentation)");

// coop-fishhold (tests): where each fisher's catch held up was drawn this frame (its model's own place: where the hook holds it),
// from CoopFishingDraw, which draws it before the bodies; FishBodyDrawn holds it to the drawn left hand.
struct CatchDrawn {
    bool      on = false;
    float     at[3] = {};
    long long last_tick = -1;      // the frame before's: its link tick, the drawn left hand's holding point and retail's hook's offset
    float     last_left[3] = {}, last_off = 0.0f;
};
static CatchDrawn g_catch_drawn[kMaxPlayers];
COOP_LOCAL(g_catch_drawn, "this copy's drawing: what it drew and how (presentation)");

void CoopFishCatchDrawnAt(int k, const float *at) {
    if (k >= 0 && k < kMaxPlayers) {
        g_catch_drawn[k].on = true;
        std::memcpy(g_catch_drawn[k].at, at, sizeof g_catch_drawn[k].at);
    }
}

// A draw of fisher's fishing model with nothing of Toan in it: its rod in the member's hand, its float and hook (ended by FishPropsEnd).
static void FishPropsBegin(int k, CCharacter *fisher) {
    coop::fishbody::Rod held;

    if (coop::fishbody::Solve(fisher, FishMember(k), &held, nullptr)) {
        coop::fishbody::PropsOnlyBegin(fisher, held);
    }
}

static void FishPropsEnd(int k) {
    TownWalker *walker = k == 0 ? nullptr : FisherWalker(k);
    CCharacter *fisher = k == 0 ? Chara : walker != nullptr ? walker->body : nullptr;

    if (fisher == nullptr) {
        return;
    }
    if (static const bool test = TestEnvOn("DC_COOP_TEST_FISHBODY"); test && fisher->frame != nullptr && FishBodyShown(k)) {
        FishDrawn &drawn = g_fish_drawn[k];

        drawn.on = false;
        if (CFrame *rod = fisher->frame->SearchFrame((char *) "turizao"); rod != nullptr) {
            sceVu0FMATRIX m;
            const char   *names = "";

            rod->GetLWMatrix(m);
            const float length = std::max(1.0e-6f, std::hypot(m[1][0], m[1][1], m[1][2]));

            for (int i = 0; i < 3; i++) {
                drawn.rod_axis[i] = m[1][i] / length;
                drawn.rod_hold[i] = m[3][i] + drawn.rod_axis[i] * coop::fishbody::HoldAlong();
            }
            drawn.rod_hold[3] = 1.0f;
            if (CFrame *tip = fisher->frame->SearchFrame((char *) "sao"); tip != nullptr) {
                sceVu0FVECTOR origin = {0.0f, 0.0f, 0.0f, 1.0f};

                tip->GetWorldPosition(drawn.rod_tip, origin);
            }
            drawn.rod_tip[3] = 1.0f;
            drawn.toan_count = coop::fishbody::DrawnParts(fisher, &names);
            std::snprintf(drawn.toan_parts, sizeof drawn.toan_parts, "%s", names);
            drawn.on = true;
        }
    }
    coop::fishbody::PropsOnlyEnd(fisher);
}

// The member's body (model, placed where the fisher stands) takes the fisher's pose of this frame.
static unsigned long g_fish_misses_before = 0;
COOP_LOCAL(g_fish_misses_before, "this copy's drawing: what it drew and how (presentation)");

// coop-gorofish: whether player k's fishing body has been drawn since it was last shown, and its cloth stepped in the fishing pose after that
// (FishBodiesClothStep). A step before the first draw counts for nothing: on the tick a fishing starts, the fishing model is not posed yet
// (the line's own trap, coop-fishline), so the pose solved from it is not the one drawn (Ungaga's cape 4.7 off her first drawn frame).
static bool g_fish_cloth_drawn[kMaxPlayers] = {}, g_fish_cloth_stepped[kMaxPlayers] = {};
COOP_LOCAL(g_fish_cloth_drawn, "this copy's drawing: what it drew and how (presentation)");
COOP_LOCAL(g_fish_cloth_stepped, "this copy's drawing: what it drew and how (presentation)");

static void FishBodyPose(int k, CCharacter *fisher, CCharacter *model, bool draw = true) {
    g_fish_misses_before = dc::render::PortTextureMisses();
    if (coop::fishbody::Solve(fisher, FishMember(k), nullptr, nullptr)) {
        coop::fishbody::Pose(model, FishMember(k));
        // coop-gorofish: drawn before its cloth has stepped in the pose (the frame the body comes in: its cape still where it hung
        // before, 4.7 off Ungaga's drawn body): the cloth set at rest on the posed body (its own reset), stepped from there.
        if (draw && !g_fish_cloth_stepped[k] && !Mutated("fishcloth_unposed")) {
            model->ClothStep(-1);
        }
        g_fish_cloth_drawn[k] = g_fish_cloth_drawn[k] || draw;
    }
}

// coop-gorofish (Jep's v0.3 playtest 12-05, player 1 as Goro: "his cloak also detaches from his body while he's walking, and loses physics
// entirely when he casts the rod"). A fisher's own body is drawn in the fishing model's pose, put on its frames around its draw alone
// (FishBodyPose), but its cloth (Goro's cape, Ungaga's) steps against the frames as they stand at its step: player 1's against his own
// walk (GameBodyStep: keyCtrl's stand or walk) or, through a town event (his fishing's own, together), his event walk (EventFollow), so the
// cape hung from a skeleton the draw never shows and swung with none of the rod's walk or the cast; players 2-6's fishing body was never
// cloth-stepped (its cape stood where the body loaded). Now once a town tick, whatever its mode, after its step (CoopTownStepAside, the
// editloop's last call: the first cut stepped at CoopTownStep's end, which a town event's tick never reaches: Goro's cape stayed 0.3-0.6
// off from his rod walk to his bait), every fisher's own body stands where the fisher does (as its draw places it), takes the pose, its
// cloth steps against it and its frames get their own back (the draw poses it again); no other step steps its cloth (FishBodyIs).
// Presentation only. DC_COOP_MUTATE=fishcloth_unposed (twin): as before.

// Whether body is a fisher's own body drawn in the fishing pose now: its cloth steps there alone (not twin fishcloth_unposed).
static bool FishBodyIs(CCharacter *body) {
    for (int k = 0; k < kMaxPlayers && body != nullptr && !Mutated("fishcloth_unposed"); k++) {
        if (g_town_body[k].set.body == body && FishBodyShown(k)) {
            return true;
        }
    }
    return false;
}

static void FishBodiesClothStep() {
    if (Mutated("fishcloth_unposed")) {
        return;
    }
    for (int k = 0; k < kMaxPlayers; k++) {
        CCharacter *fisher = FishFisher(k);
        CCharacter *own = FishBodyShown(k) ? g_town_body[k].set.body : nullptr;

        g_fish_cloth_drawn[k] = g_fish_cloth_drawn[k] && own != nullptr;
        g_fish_cloth_stepped[k] = g_fish_cloth_stepped[k] && own != nullptr;
        if (own == nullptr || fisher == nullptr || fisher->frame == nullptr) {
            continue;
        }
        sceVu0FVECTOR at, turn;

        fisher->GetPosition(at);
        if (k == 0) { // (as GameBodyStand: his place, the turn of his frame about the up axis)
            fisher->frame->GetRotation(turn);
            turn[0] = turn[2] = 0.0f;
        } else {
            fisher->GetRotation(turn);
        }
        own->frame->SetPosition(at);
        own->frame->SetRotation(turn[0], turn[1], turn[2]);
        own->SetPosition(at);
        own->SetRotation(turn[0], turn[1], turn[2]);
        DrawRngEnter(); // (drawing only)
        FishBodyPose(k, fisher, own, false);
        own->ClothStep(0);
        g_fish_cloth_stepped[k] = g_fish_cloth_drawn[k];
        coop::fishbody::PoseEnd(own);
        DrawRngLeave();
    }
}

// After the body's draw: its frames get their own transforms back. Test lines (DC_COOP_TEST_FISHBODY): each drawn frame by numbers,
// read from the frames the two draws used: the drawn body's right wrist against the pose's (the frames took the pose); the drawn
// rod's holding point against the drawn body's right hand's holding point, in the world and on the screen (the rod is in the hand
// the player sees, not Toan's hidden one); the rod's line in that hand's own frame (the same every frame: it moves with the hand);
// every part in the fishing model's draw by name (the rod alone, the float and hook where retail shows them: nothing of Toan) and
// how many parts of the member's own model.
static void FishBodyDrawn(int k, CCharacter *fisher, CCharacter *model) {
    static const bool test = TestEnvOn("DC_COOP_TEST_FISHBODY");
    FishBodySeen     &seen = g_fish_seen[k];
    const int         seen_toan = seen.toan; // (frames a fisher with a body was drawn as Toan since it loaded: none)
    FishDrawn        &drawn = g_fish_drawn[k];

    seen.own++;
    if (test && drawn.on) {
        coop::fishbody::Numbers n;
        sceVu0FVECTOR           origin = {0.0f, 0.0f, 0.0f, 1.0f}, wrist = {}, hold = {};
        const int               member = FishMember(k);
        CFrame                 *wrist_frame = model->frame->SearchFrame(const_cast<char *>(coop::fishbody::RightWrist(member)));
        // (a grip frame of the drawn model's own; a mirrored one ("~", Ruby's) has none: its place in the drawn wrist's own frame)
        const char             *grip = coop::fishbody::Grip(member);
        const bool              mirrored = grip != nullptr && grip[0] == '~';
        CFrame                 *hold_frame = grip != nullptr && !mirrored ? model->frame->SearchFrame(const_cast<char *>(grip)) : nullptr;
        float                   in_wrist[3] = {};

        if (wrist_frame != nullptr && (hold_frame != nullptr || (mirrored && coop::fishbody::HoldInHand(member, in_wrist))) &&
            coop::fishbody::Solve(fisher, member, nullptr, &n)) {
            sceVu0FMATRIX hand;
            const char   *own_names = "";
            const int     own_count = coop::fishbody::DrawnParts(model, &own_names);

            wrist_frame->GetWorldPosition(wrist, origin);
            wrist_frame->GetLWMatrix(hand);
            if (hold_frame != nullptr) {
                hold_frame->GetWorldPosition(hold, origin);
            } else {
                for (int r = 0; r < 3; r++) {
                    hold[r] = hand[3][r];
                    for (int c = 0; c < 3; c++) {
                        const float axis = std::max(1.0e-6f, std::hypot(hand[c][0], hand[c][1], hand[c][2]));

                        hold[r] += hand[c][r] / axis * in_wrist[c];
                    }
                }
            }
            hold[3] = 1.0f;
            const float pose_off = std::hypot(wrist[0] - n.hand_world[0], wrist[1] - n.hand_world[1], wrist[2] - n.hand_world[2]);
            const float rod_off = std::hypot(drawn.rod_hold[0] - hold[0], drawn.rod_hold[1] - hold[1], drawn.rod_hold[2] - hold[2]);
            float       in_hand[3];

            for (int c = 0; c < 3; c++) {
                const float length = std::max(1.0e-6f, std::hypot(hand[c][0], hand[c][1], hand[c][2]));

                in_hand[c] = (hand[c][0] * drawn.rod_axis[0] + hand[c][1] * drawn.rod_axis[1] + hand[c][2] * drawn.rod_axis[2]) / length;
            }
            // (on the screen, in the game's own 1280 x 960 picture's pixels)
            int         at_hand[4] = {}, at_rod[4] = {};
            const bool  inside = MGRotTransPers(at_hand, hold, 0) != 0;
            const bool  rod_inside = MGRotTransPers(at_rod, drawn.rod_hold, 0) != 0;
            const auto  across = [](const int *screen) { return ((screen[0] - 0x6C00) >> 4) / 640.0f; };
            const auto  down = [](const int *screen) { return (((screen[1] - GS_Y_OFFSET) >> 4) * 2) / 448.0f; };
            const float pixels = inside && rod_inside ? std::hypot((across(at_hand) - across(at_rod)) * 1280.0f, (down(at_hand) - down(at_rod)) * 960.0f) : -1.0f;
            const bool  seen_here = inside && across(at_hand) >= 0.0f && across(at_hand) <= 1.0f && down(at_hand) >= 0.0f && down(at_hand) <= 1.0f;

            std::fprintf(stderr,
                         "coop-fishbody: test: p%d draws player %d as member %d: body's wrist %.4f off the pose, rod's hold %.4f from the drawn hand's holding point "
                         "(%.2f pixels), rod in the hand (%.3f %.3f %.3f), Toan's model's parts %d [%s], own parts %d, %lu texture misses, weapon drawn %d, "
                         "Toan's body %d, hand on screen %d at (%.3f %.3f), motion %d time %.3f at link tick %lld\n",
                         coop::LinkPlayer().n(), FisherNumber(k), member, pose_off, rod_off, pixels, in_hand[0], in_hand[1], in_hand[2], drawn.toan_count, drawn.toan_parts, own_count,
                         dc::render::PortTextureMisses() - g_fish_misses_before, seen.own > 1 ? seen.weapon - seen.weapon_then : 0, seen_toan, seen_here ? 1 : 0,
                         across(at_hand), down(at_hand), fisher->motion_no, fisher->motion_type.state.time, (long long) NetplayLinkTick());
            // coop-gorofish (stills for a look, tests only): DC_COOP_TEST_FISHBODY_SHOT=DIR writes this copy's frame once a fisher has
            // stood holding the rod (motion 0) 40 drawn frames in a row, on that fisher's own copy, to DIR/fishhold-member<M>-player<P>.png.
            // coop-gorofish: each forearm's line against the drawn member's torso (negative: outside it) and how much of the left arm
            // placed on the rod is taken (0: let go), the solve's numbers for the frame drawn.
            std::fprintf(stderr, "coop-fisharm: test: draws player %d as member %d: left forearm %.3f in the torso, right %.3f, left hand on the rod %.2f, motion %d time %.3f at link tick %lld\n",
                         FisherNumber(k), member, n.left_in, n.right_in, n.left_holds, fisher->motion_no, fisher->motion_type.state.time, (long long) NetplayLinkTick());
            // coop-fishline (Jep's v0.3 playtest: "the rod in the fishing animation has the string misaligned and the left hand not
            // aligned", Ruby): where the line is tied on (rod_top; its first point beside: retail's passes pull it toward the next) against the drawn rod's tip, in the
            // world and on the screen; the drawn left hand's holding point against the drawn rod's line, and the solve's left wrist
            // against it beside Toan's own (where his hand is on the rod).
            {
                sceVu0FVECTOR left_hold = {};
                CFrame       *lgrip = model->frame->SearchFrame(const_cast<char *>(coop::fishbody::LeftGrip(member)));
                const float  *tip = drawn.rod_tip;
                sceVu0FVECTOR line0 = {0.0f, 0.0f, 0.0f, 1.0f}, first = {0.0f, 0.0f, 0.0f, 1.0f};
                bool          line_drawn = false;
                const bool    line = CoopFishLineStartForTest(k, line0, first, &line_drawn);
                const float   line_off = line ? std::hypot(line0[0] - tip[0], line0[1] - tip[1], line0[2] - tip[2]) : -1.0f;
                const float   first_off = line ? std::hypot(first[0] - tip[0], first[1] - tip[1], first[2] - tip[2]) : -1.0f;
                int           at_tip[4] = {}, at_line[4] = {};
                const bool    both = line && MGRotTransPers(at_tip, const_cast<float *>(tip), 0) != 0 && MGRotTransPers(at_line, line0, 0) != 0;
                const float   line_px = both ? std::hypot((across(at_tip) - across(at_line)) * 1280.0f, (down(at_tip) - down(at_line)) * 960.0f) : -1.0f;
                float         lhold_off = -1.0f;

                if (lgrip != nullptr) {
                    lgrip->GetWorldPosition(left_hold, origin);
                    float to[3], along = 0.0f;

                    for (int i = 0; i < 3; i++) {
                        to[i] = left_hold[i] - drawn.rod_hold[i];
                        along += to[i] * drawn.rod_axis[i];
                    }
                    lhold_off = std::hypot(to[0] - along * drawn.rod_axis[0], to[1] - along * drawn.rod_axis[1], to[2] - along * drawn.rod_axis[2]);
                }
                std::fprintf(stderr,
                             "coop-fishline: test: p%d draws player %d as member %d: line tied on %.4f from the drawn rod tip (%.2f pixels; its first point %.4f; drawn %d), left hold %.4f from the "
                             "drawn rod's line (Toan's item point %.4f from his, his hand on it %.2f), left wrist %.4f (Toan's %.4f), motion %d time %.3f at link tick %lld\n",
                             coop::LinkPlayer().n(), FisherNumber(k), member, line_off, line_px, first_off, line_drawn ? 1 : 0, lhold_off, n.left_hold_toan, n.left_held, n.left_rod, n.left_rod_toan, fisher->motion_no,
                             fisher->motion_type.state.time, (long long) NetplayLinkTick());
            }
            // coop-fishhold: the catch held up in the drawn left hand: its place (where the hook holds it) against the drawn left
            // hand's holding point, read from the drawn model's own frame; retail's own (the hook from Toan's item point) beside it.
            coop::fishbody::Rod held;
            CFrame             *left_frame = model->frame->SearchFrame(const_cast<char *>(coop::fishbody::LeftGrip(member)));

            if (g_catch_drawn[k].on && left_frame != nullptr && coop::fishbody::Solve(fisher, member, &held, nullptr)) {
                sceVu0FVECTOR left = {};
                const float  *at = g_catch_drawn[k].at;

                CatchDrawn   &c = g_catch_drawn[k];
                const float  *last = c.last_left;
                // (the catch hangs on the hook's place as drawn the frame before, as retail draws it: against that frame's hand too)
                const bool    after = c.last_tick == NetplayLinkTick() - 1;

                left_frame->GetWorldPosition(left, origin);
                std::fprintf(stderr,
                             "coop-fishhold: test: p%d draws player %d's catch as member %d: %.4f from the drawn left hand's holding point, retail's hook %.4f "
                             "from Toan's, held %.2f; the frame before's hand %.4f, retail's %.4f (%s), motion %d time %.3f at link tick %lld\n",
                             coop::LinkPlayer().n(), FisherNumber(k), member, std::hypot(at[0] - left[0], at[1] - left[1], at[2] - left[2]), held.hook_off, held.held,
                             std::hypot(at[0] - last[0], at[1] - last[1], at[2] - last[2]), c.last_off, after ? "the tick before" : "none",
                             fisher->motion_no, fisher->motion_type.state.time, (long long) NetplayLinkTick());
                std::memcpy(c.last_left, left, sizeof c.last_left);
                c.last_off = held.hook_off;
                c.last_tick = NetplayLinkTick();
            }
        }
    }
    // coop-gorofish: the cloth the drawn body wears (Goro's cape, Ungaga's): each row's pinned point, where its step carried it on its
    // frame, against where the drawn body's frame puts it now (on the body drawn, not on one the draw never shows).
    if (test && model->cloth != nullptr) {
        float most = 0.0f;
        int   pieces = 0;

        for (int i = 0; i < CHARA_CLOTH_MAX; i++) {
            CCloth *cloth = model->cloth[i];

            if (cloth == nullptr || cloth->frame == nullptr || cloth->num_i <= 0 || cloth->num_i > 16 || cloth->num_j <= 0) {
                continue;
            }
            sceVu0FMATRIX m;

            cloth->frame->GetLWMatrix(m);
            pieces++;
            for (int r = 0; r < cloth->num_i; r++) {
                sceVu0FVECTOR home = {cloth->home[r][0][0], cloth->home[r][0][1], cloth->home[r][0][2], 1.0f}, want;

                sceVu0ApplyMatrix(want, m, home);
                most = std::max(most, std::hypot(want[0] - cloth->point[r][0][0], want[1] - cloth->point[r][0][1], want[2] - cloth->point[r][0][2]));
            }
        }
        if (pieces > 0) {
            std::fprintf(stderr, "coop-fishcloth: test: this copy draws player %d as member %d: %d cloth, pinned rows %.4f at most off the drawn body, motion %d time %.3f at link tick %lld\n",
                         FisherNumber(k), FishMember(k), pieces, most, fisher->motion_no, fisher->motion_type.state.time, (long long) NetplayLinkTick());
        }
    }
    g_catch_drawn[k].on = false;
    drawn.on = false;
    seen.weapon_then = seen.weapon;
    coop::fishbody::PoseEnd(model);
}

// coop-faces (tests): DC_COOP_TEST_FACES_THIRD=1: once the other player's town body is drawn, a third player's body of the same
// member (design for six: a third Toan beside her Toan) loaded by the same loader into the last player's blocks, after hers, so its
// pictures of the same names are the newest in the table; then every face kit is built again. Hers must still find her own (the
// plan's trap: retail's lookup by name anywhere finds the newest, the third body's). The body stays loaded, never drawn. A player
// never sets the variable.
static void FacesThirdBodyForTest() {
    static const bool on = TestEnvOn("DC_COOP_TEST_FACES_THIRD");
    COOP_LOCAL_FN(test) static bool       done = false;
    COOP_LOCAL_FN(test) static ModelSet   third;

    // (linked and together: an apart copy's table is replaced by the state set's at the merge)
    if (!on || done || CurTown().loaded < 0 || CurTown().body == nullptr || !CoopWorldsLinkedTogether()) {
        return;
    }
    done = true;
    const int k = kMaxPlayers - 1;
    const int got = LoadBodyInto(third, CurTown().loaded, TownBodyBlock(k), TownBodyBlock(k) + 1, "a test's third body's");

    std::fprintf(stderr, "coop-faces: test: a third body of member %d loaded in block %d (%d), %d of %d texture slots in use\n", CurTown().loaded, TownBodyBlock(k), got,
                 TableSlotsOf(-1), PortTextureSlotsLimit());
    coop::FacesRebuildForTest();
}

// coop-dooranim (Jep 12-03: "make sure every character has an animation to open the door, like entering and exiting the mayors house, and if
// not, map toans over to them like you did for the fishing animation"). Only Toan's town pack has door motions, so everyone else stood
// still through a door. A body at a door now takes Toan's door pose through the fishing's solver (coop_fishbody.cpp, SolveDoor), for
// its draw only: the game's player's body and a joiner's skin as the game's player (Toan's hidden model) plays the motion, a player 2-6's
// walker by its own door's count. Where it stands (their own hand on the handle) is set in the step too, for its cloth. No weapon in the
// hand that opens. DC_COOP_MUTATE=dooranim_off (twin): they stand, as before.
struct DoorAct {
    int    member = 0, motion = 0;
    float  time = 0.0f;
    bool   first = false;   // its first step
    float *spot = nullptr;  // where each step starts from, for a body nothing else places
};

static bool GameDoorMotion(DoorAct &act) {
    float start, end, speed;

    if (Chara == nullptr || !coop::fishbody::DoorClipOf(Chara->motion_no, &start, &end, &speed)) {
        return false;
    }
    int             index = -1;
    tagMOTION_TYPE *type = Chara->GetMotionParam(Chara->motion_no, &index, nullptr, nullptr, nullptr);

    if (type == nullptr || type->motion_info == nullptr || (float) type->motion_info[index].start != start) {
        return false; // (another model's motion of that number: the fishing's)
    }
    act.motion = Chara->motion_no;
    // (the frame drawn between the door's press and its first step: the motion's first, not where the motion before it stood)
    act.time = type->state.motion_no != index || (Chara->motion_flags & 4) != 0 ? start : std::clamp(type->state.time, start, end);
    act.first = act.time < start + 1.5f * speed;
    return true;
}

// Test hook (DC_COOP_TEST_DOORBODY=members): through a door the game's player plays every member but Toan in turn, 5 steps each, so one
// door shows them all, each with the hand on it (the motion's steps 40 to 67).
static void DoorMembersForTest() {
    COOP_TEST_SWITCH(bool, on, TestEnvIs("DC_COOP_TEST_DOORBODY", "members"));
    DoorAct act;
    float   start, end, speed;

    if (on && GameDoorMotion(act) && coop::fishbody::DoorClipOf(act.motion, &start, &end, &speed)) {
        if (const int member = 1 + (int) ((act.time - start) / speed) / 5 % 5; coop::Member(0) != member) {
            coop::SetMember(0, member, coop::MemberWhy::kTest);
        }
    }
}

// The door motion a body plays now; false when at no door.
static bool DoorMotionOf(const CCharacter *body, DoorAct &act) {
    if (body == nullptr || mode != GAME_MODE_EDIT || Mutated("dooranim_off")) {
        return false;
    }
    if (g_town_body[0].loaded >= 0 && body == g_town_body[0].set.body) {
        act.member = g_town_body[0].loaded;
        return GameDoorMotion(act);
    }
    float start, end, speed;

    if (g_host_door.member >= 0 && body == g_host_door.set.body) { // coop-p1door
        LeaveDoor &door = g_leave_door[coop::kHost.slot()];

        act.member = g_host_door.member;
        act.motion = door.motion;
        act.spot = door.pos;
        act.first = g_host_door.ticks <= 1;
        if (!coop::fishbody::DoorClipOf(act.motion, &start, &end, &speed)) {
            return false;
        }
        act.time = std::min(start + speed * (float) g_host_door.ticks, end);
        return true;
    }
    for (const coop::PlayerNum p : coop::Joiners()) {
        const int k = p.slot();

        if (g_towns[k].body != body || g_towns[k].loaded < 0) {
            continue;
        }
        int ticks = 0;

        act.member = g_towns[k].loaded;
        if (k == SkinSlot() && (g_town_skin || JoinerPlaysOwnGame())) {
            return GameDoorMotion(act);
        }
        if (RoomDoorOpens(p)) {
            ticks = RoomDoorMotion(p, act.motion);
        } else if (g_leave_door[k].on && g_leave_drawn[k] > 0) {
            act.motion = g_leave_door[k].motion;
            act.spot = g_leave_door[k].pos;
            ticks = g_leave_drawn[k];
        } else {
            return false;
        }
        if (!coop::fishbody::DoorClipOf(act.motion, &start, &end, &speed)) {
            return false;
        }
        act.time = std::min(start + speed * (float) ticks, end);
        act.first = ticks <= 1;
        return true;
    }
    return false;
}

// A body just put on a door's own spot stands where its hand meets the handle (step: its cloth afresh there, as retail's Toan's).
void CoopDoorBodyFollow(CCharacter *body, bool step) {
    DoorAct act;
    float   stand[3];

    if (!DoorMotionOf(body, act) || !coop::fishbody::SolveDoor(act.member, act.motion, act.time, stand, nullptr)) {
        return;
    }
    sceVu0FVECTOR at, rotation;

    if (act.spot != nullptr) {
        body->SetPosition(act.spot);
    }
    body->GetPosition(at);
    body->GetRotation(rotation);
    const float s = sinf(rotation[1]), c = cosf(rotation[1]);

    at[0] += stand[0] * c + stand[2] * s;
    at[2] += stand[2] * c - stand[0] * s;
    body->SetPosition(at);
    if (step && act.first) {
        body->ClothStep(-1);
    }
}

// Its pose for a draw; PoseEnd after the draw puts its own back. (The drawn frames by numbers, DC_COOP_TEST_DOORBODY, for the rows: the
// wrist as drawn against the pose's; the palm and Toan's from the door's spot.)
static bool DoorBodyPose(CCharacter *body, int player) {
    DoorAct                     act;
    coop::fishbody::DoorNumbers n;

    if (!DoorMotionOf(body, act) || !coop::fishbody::SolveDoor(act.member, act.motion, act.time, nullptr, &n) || !coop::fishbody::Pose(body, act.member)) {
        return false;
    }
    if (static const bool test = TestEnv("DC_COOP_TEST_DOORBODY") != nullptr; test) {
        CFrame       *frame = body->frame->SearchFrame(const_cast<char *>(coop::fishbody::RightWrist(act.member)));
        sceVu0FVECTOR origin = {0.0f, 0.0f, 0.0f, 1.0f}, wrist = {}, at, rotation;

        body->GetPosition(at);
        body->GetRotation(rotation);
        if (frame != nullptr) {
            frame->GetWorldPosition(wrist, origin);
        }
        const float s = sinf(rotation[1]), c = cosf(rotation[1]);
        const float off = std::hypot(at[0] + n.wrist[0] * c + n.wrist[2] * s - wrist[0], at[1] + n.wrist[1] - wrist[1], at[2] + n.wrist[2] * c - n.wrist[0] * s - wrist[2]);

        std::fprintf(stderr,
                     "coop-doorbody: test: this copy draws player %d as member %d at a door%s: motion %d time %.2f, wrist %.3f off the pose, palm (%.2f %.2f %.2f) "
                     "Toan's (%.2f %.2f %.2f), on the door %.2f, at link tick %lld\n",
                     player, act.member, EdInteriorFlag != 0 ? " out of a room" : "", act.motion, act.time, off, n.palm[0], n.palm[1], n.palm[2], n.toan[0],
                     n.toan[1], n.toan[2], n.on_door, (long long) NetplayLinkTick());
    }
    return true;
}

// coop-toanfix: the room's event whose player is the game's (not a walker's own), or null.
static const ED_EVENT_INFO *GameRoomEvent() {
    return EdInteriorFlag != 0 && g_indoor.mode == 4 && !CoopTownHerRoomEventOn() ? &EdEventInfo : nullptr;
}

static int g_scene_said[2] = {-1, 0};
COOP_LOCAL(g_scene_said, "a debug line's last: what this copy drew in a room's event");

// coop-toanfix: in a room's event his body takes the pose the event gives Toan (its own stand, walk and run stay its own: motions 0 to 2).
static bool GameBodyScenePose(CCharacter *model, int member) {
    float at[3];

    if (GameRoomEvent() == nullptr || (Chara->motion_no >= 0 && Chara->motion_no <= 2) || !coop::fishbody::SolveScene(Chara, member, at)) {
        return false;
    }
    model->frame->SetPosition(at[0], at[1], at[2]);
    model->SetPosition(at[0], at[1], at[2]);
    return coop::fishbody::Pose(model, member);
}

// Where he stands this frame (a mode that steps no walk still moves him, a door's opening or a warp).
static void GameBodyStand(CCharacter *model, float *pos) {
    sceVu0FVECTOR rotation;

    Chara->GetPosition(pos);
    Chara->frame->GetRotation(rotation);
    model->frame->SetPosition(pos);
    model->frame->SetRotation(0.0f, rotation[1], 0.0f);
    model->SetPosition(pos);
    model->SetRotation(0.0f, rotation[1], 0.0f);
}

// coop-toanfix3: whose body plays the room's event on this copy, whichever player: the game's player's own (player 1's, or the lowest player's
// of a group without player 1), or this copy's own player's alone (drawn in Toan's place). Null: Toan himself, or nobody.
struct ScenePlayer {
    CCharacter *body = nullptr;
    int         member = -1;
    int         player = 0;
};

// This copy's own player alone in the room (a copy apart): its walker stands for the game's player.
static const TownWalker *SceneAlone() {
    const TownWalker &own = g_towns[SkinSlot()];

    return GameRoomEvent() != nullptr && g_town_skin && own.visible && own.body != nullptr && !Mutated("scene_player_one") ? &own : nullptr;
}

static ScenePlayer ScenePlays() {
    if (const TownWalker *own = SceneAlone(); own != nullptr) {
        return own->loaded > CHARA_TOAN && !SceneCastHas(own->loaded) ? ScenePlayer{own->body, own->loaded, SkinPlayer()} : ScenePlayer{};
    }
    if (GameRoomEvent() == nullptr || GameBodyState() != 1) {
        return {};
    }
    return {g_town_body[0].set.body, g_town_body[0].loaded, std::max(1, CoopTownSceneLeader())};
}

// Whoever plays it plays Toan: he is drawn as retail draws him.
static bool SceneToanPlays() {
    const TownWalker *own = SceneAlone();
    const int         leader = own == nullptr && (EdInteriorFlag == 0 || GameRoomEvent() != nullptr) ? SceneLeaderShown() : 0;

    const int         member = own != nullptr ? own->loaded : leader != 0 ? TownWalkerMember(leader) : -1;

    return (own != nullptr || leader != 0) && (member == CHARA_TOAN || SceneCastHas(member)); // (v0.4 item 15: or its member is in the scene)
}

static void SceneSay(const ScenePlayer &plays, bool posed);

namespace {
struct SceneHeld {
    CNPCharacter *npc;
    sceVu0FVECTOR at; // (its own place)
};
std::vector<SceneHeld> g_scene_held;
COOP_LOCAL(g_scene_held, "this copy's drawing: what it drew and how (presentation)");
int g_scene_arms = 0; // (how many of them the last frame drew: the debug line's)
COOP_LOCAL(g_scene_arms, "this copy's drawing: what it drew and how (presentation)");

// How high above its first frame's place a model's lowest bone is (a frame that stands on that place itself is no bone of the pose).
void LowestBone(CFrame *frame, const sceVu0FMATRIX root, float &lowest) {
    sceVu0FMATRIX m;

    frame->GetLWMatrix(m);
    if (std::fabs(m[3][0] - root[3][0]) + std::fabs(m[3][1] - root[3][1]) + std::fabs(m[3][2] - root[3][2]) > 0.01f) {
        lowest = std::min(lowest, m[3][1] - root[3][1]);
    }
    for (CFrame *child = frame->child; child != nullptr; child = child->brother) {
        LowestBone(child, root, lowest);
    }
}
} // namespace

// coop-toanfix: a room's event hangs its props on Toan's bones (a got item and its glow, a cat in his arms): for this frame's draw they are
// in the hands of the body shown, whoever it is. From before the event's item is drawn till its characters are (CoopTownInteriorDrawn).
// DC_COOP_MUTATE=scene_props_toan (twin): where the hidden Toan holds them.
static void ScenePropsInHand() {
    const ScenePlayer plays = ScenePlays();
    sceVu0FVECTOR     pos;

    if (plays.body == nullptr || Mutated("scene_props_toan")) {
        return;
    }
    GameBodyStand(plays.body, pos);
    const bool posed = GameBodyScenePose(plays.body, plays.member);

    float      between[3];
    const bool held = coop::fishbody::ScenePropsBegin(Chara, plays.body, plays.member, between);

    if (posed) {
        coop::fishbody::PoseEnd(plays.body);
    }
    // A character that stands on Toan's very place plays a motion made around his body (the cat he lifts up): off the ground it takes the
    // hands' step with it, no further than it is off it.
    for (int i = 0; held && posed && EdEventInfo.npcs != nullptr && i < EdEventInfo.npc_count; i++) {
        CNPCharacter &npc = EdEventInfo.npcs[i];
        sceVu0FVECTOR at, toan;

        if (npc.frame == nullptr || npc.frame->reference != 0 || EdEventInfo.npc_draw[i] == 0 || npc.CheckDraw() == 0) {
            continue;
        }
        npc.GetPosition(at);
        Chara->GetPosition(toan);
        if (std::hypot(at[0] - toan[0], at[2] - toan[2]) > 0.1f || std::fabs(at[1] - toan[1]) > 0.1f) {
            continue;
        }
        sceVu0FMATRIX root; // (where the model was drawn last)
        float         lowest = 1.0e9f;

        npc.frame->GetLWMatrix(root);
        LowestBone(npc.frame, root, lowest);
        const float part = std::clamp(lowest / std::max(std::fabs(between[1]), 1.0f), 0.0f, 1.0f);

        g_scene_held.push_back({&npc, {at[0], at[1], at[2], at[3]}});
        for (int c = 0; c < 3; c++) {
            at[c] += part * between[c];
        }
        npc.SetPosition(at);
    }
}

static void ScenePropsAway() {
    g_scene_arms = (int) g_scene_held.size();
    coop::fishbody::ScenePropsEnd();
    for (SceneHeld &held : g_scene_held) {
        held.npc->SetPosition(held.at);
        for (CFrame *frame : {held.npc->frame, held.npc->shadow_frame}) { // (the draw put it where it was drawn)
            if (frame != nullptr) {
                frame->SetPosition(held.at);
            }
        }
    }
    g_scene_held.clear();
}

static void SceneSay(const ScenePlayer &plays, bool posed) {
    if (const int now = (int) Chara->motion_no * 2 + posed; CoopDebug() && (now != g_scene_said[0] || ++g_scene_said[1] % 60 == 0)) {
        g_scene_said[0] = now;
        std::fprintf(stderr, "coop-body: scene %d in %s draws player %d as member %d: motion %d, %s, %d character(s) in its arms, link tick %lld\n", (int) EdEventInfo.event_no,
                     EdInteriorName, plays.player, plays.member, (int) Chara->motion_no, posed ? "in Toan's pose" : "its own motion", g_scene_arms, (long long) NetplayLinkTick());
    }
}

// His body's draw, where Toan's own was left out (CoopTownSkinsToan): its shadow through the town's shadow buffer as Toan's
// (CoopTownDraw's notes), the body and the weapon in its hand. Not on a screen his first-person look hides him on.
static void GameBodyDraw() {
    TownBody &body = g_town_body[0];

    FishPropsEnd(0); // coop-xiaofish: Toan's fishing model's draw is over (CoopTownSkinsToan began it)
    if (GameBodyState() != 1 || CoopTownEyeOnThisScreen()) {
        return;
    }
    const ED_EVENT_INFO *event = GameRoomEvent();

    if (event != nullptr && event->player_draw == 0) {
        return; // (the event hides its player)
    }
    CCharacter *model = body.set.body;
    const bool  fishes = FishBodyShown(0); // coop-xiaofish: in Toan's fishing pose, no weapon in its hand

    GameBodyStand(model, body.pos);
    if (fishes) {
        FishBodyPose(0, Chara, model);
    }
    CoopDoorBodyFollow(model, false); // coop-dooranim
    const bool door = !fishes && DoorBodyPose(model, FisherNumber(0));
    const bool posed = !fishes && !door && GameBodyScenePose(model, body.loaded);

    CTexture *shadow = TexManager.GetTexture((char *) "shadow_buff", -1);

    if (shadow != nullptr && (event == nullptr || event->player_shadow_draw != 0) && ::GameMode != ED_MODE_TALK && EdSystemMesCheck() == 0) {
        float light[4][4];
        float shadow_light[4][4];
        float colour[4][4];

        MGGetPLight(light, colour);
        sceVu0CopyMatrix(shadow_light, light);
        EdLimitShadowLight(shadow_light, 3.0f);
        MGSetPLight(shadow_light, colour);
        TexManager.ReloadTexture(Vif1Packet, 0x16);
        MGBeginDrawShadow(*(sceGsTex0 *) &shadow->tex0);
        model->DrawShadow();
        MGEndDrawShadow(0x34);
        MGSetPLight(light, colour);
    }
    TexManager.ReloadTexture(Vif1Packet, TownBodyBlock(0));
    model->TextureAnime(TownBodyBlock(0));
    coop::FacesDraw(model, TownBodyBlock(0), fishes ? 0 : -1, "player 1's town body"); // coop-faces
    model->Draw();
    if (fishes) {
        FishBodyDrawn(0, Chara, model);
        return;
    }
    if (event != nullptr) {
        SceneSay(ScenePlays(), posed);
    }
    if (door || posed) {
        coop::fishbody::PoseEnd(model);
        return; // (no weapon in the hand that opens, or that a scene poses)
    }
    if (body.set.weapon_loaded) {
        body.set.weapon->Step();
        TexManager.ReloadTexture(Vif1Packet, TownBodyBlock(0) + 1);
        body.set.weapon->Draw();
        g_fish_seen[0].weapon++;
    }
}

// coop-p1door (Jep's rule: the others see a door's opener in the world, every player alike): player 1's press at a house's door splits the
// game on that tick, and on a joiner's copy the game's player (the body drawn for player 1) is that copy's own player from there, so player 1
// vanished at the press; players 2-6 are shown opening the door through their fade (StandThroughDoorFade). Now a copy that stays shows
// player 1's member at the door too, in a body of its own, as long as theirs (kHerLeaveTicks). Drawing only: it loads on the press
// (other town bodies' loads measured 4 to 5 ms), on copies that stay alone, and nothing reads it. In a group that plays on linked without player 1, the game's player stood
// at the door after it: not drawn there till player 1 is back. DC_COOP_MUTATE=p1door_off (twin): gone at the press, as before.
constexpr int kHostDoorBlock = 150; // and 151: a floor's body of slot 0 (coop_party.cpp BodyBlockPair), which a town never draws

static void HostDoorEnd() {
    if (g_host_door.member < 0) {
        return;
    }
    TexManager.DeleteTextureBlock(kHostDoorBlock);
    TexManager.DeleteTextureBlock(kHostDoorBlock + 1);
    TexManager.CleanUpTextureList();
    g_host_door.member = -1;
}

static bool HostDoorGone() {
    return NetplayJoins() && NetplayLinkUp() && !CoopWorldsPairApart() && (g_host_door.member >= 0 || !GamePlayerHere());
}

static void HostDoorBodyStep() {
    CCharacter *body = g_host_door.set.body;

    DrawRngEnter(); // (drawing only)
    body->Step();
    CoopDoorBodyFollow(body);
    body->ShadowStep();
    body->ClothStep(0);
    DrawRngLeave();
}

// Player 1's door press on a copy that stays, before the split: where the door is, and the body for it.
void coop::TownHostDoorLeaves() {
    ED_EVENT_PARAM &param = EdMoveCharaInfo.param;

    if (!Enabled() || Mutated("p1door_off") || Mutated("dooranim_off") || mode != GAME_MODE_EDIT || EdInteriorFlag != 0 || ::GameMode != ED_MODE_WALK ||
        EdMoveCharaInfo.event_ready == 0 || param.kind != ED_EVENT_POINT_DOOR || param.point == nullptr || param.point->side == 0) {
        return;
    }
    HostDoorEnd();

    LeaveDoor &door = g_leave_door[coop::kHost.slot()];
    const auto since = LoadClock::now();
    const int  member = coop::Member(0);
    const int  free_slots = PortTextureSlotsLimit() - TableSlotsOf(-1);
    const int  got = free_slots < 8 + kTownBodySlotsKept ? -1 : LoadBodyInto(g_host_door.set, member, kHostDoorBlock, kHostDoorBlock + 1, "player 1's at a door");

    if (got != 2) {
        std::fprintf(stderr, "coop-p1door: player 1's body at the door not loaded (member %d: %d, %d texture slots free)\n", member, got, free_slots);
        return;
    }
    door = LeaveDoor{};
    door.motion = EdGetDoorMotion(param.point->linked_value, param.point->side > 0);
    sceVu0CopyVector(door.pos, param.position);
    sceVu0CopyVector(door.rot, param.rotation);
    g_host_door.member = member;
    g_host_door.map = MapNo;
    g_host_door.ticks = 0;

    CCharacter *body = g_host_door.set.body;

    body->FootSoundEnable(0);
    body->SetMotion(0, 0);
    body->SetPosition(door.pos);
    body->SetRotation(door.rot[0], door.rot[1], door.rot[2]);
    HostDoorBodyStep(); // (the press's own frame shows it)
    std::fprintf(stderr, "coop-p1door: player 1 opens a house's door as member %d: shown here from link tick %lld (%.1f ms)\n", member, (long long) NetplayLinkTick(),
                 LoadMsSince(since));
}

// Each town tick, whatever the town's mode.
void HostDoorStep() {
    if (g_host_door.member < 0) {
        return;
    }
    if (mode != GAME_MODE_EDIT || EdInteriorFlag != 0 || MapNo != g_host_door.map || ++g_host_door.ticks >= kHerLeaveTicks) {
        std::fprintf(stderr, "coop-p1door: player 1 is through the door after %d ticks\n", g_host_door.ticks);
        HostDoorEnd();
        return;
    }
    HostDoorBodyStep();
}

static void HostDoorDraw() {
    CCharacter *body = g_host_door.set.body;

    if (g_host_door.member < 0 || EdInteriorFlag != 0 || MapNo != g_host_door.map) {
        return;
    }
    const bool door = DoorBodyPose(body, 1);
    CTexture  *shadow = TexManager.GetTexture((char *) "shadow_buff", -1);

    if (shadow != nullptr && ::GameMode != ED_MODE_TALK && EdSystemMesCheck() == 0) { // (as GameBodyDraw's)
        float light[4][4], shadow_light[4][4], colour[4][4];

        MGGetPLight(light, colour);
        sceVu0CopyMatrix(shadow_light, light);
        EdLimitShadowLight(shadow_light, 3.0f);
        MGSetPLight(shadow_light, colour);
        TexManager.ReloadTexture(Vif1Packet, 0x16);
        MGBeginDrawShadow(*(sceGsTex0 *) &shadow->tex0);
        body->DrawShadow();
        MGEndDrawShadow(0x34);
        MGSetPLight(light, colour);
    }
    TexManager.ReloadTexture(Vif1Packet, kHostDoorBlock);
    body->TextureAnime(kHostDoorBlock);
    coop::FacesDraw(body, kHostDoorBlock, -1, "player 1's body at a door");
    body->Draw();
    if (door) {
        coop::fishbody::PoseEnd(body);
    }
}

// A state set put back on this copy names the host's body textures at the host's addresses: out before the registry is made
// again (CoopTownSnapshotTexturesOut); the body loads its own on its next step.
static void GameBodyTexturesOut() {
    HostDoorEnd(); // coop-p1door
    for (int k = 0; k < kMaxPlayers; k++) {
        TexManager.DeleteTextureBlock(TownBodyBlock(k));
        TexManager.DeleteTextureBlock(TownBodyBlock(k) + 1);
        g_town_body[k].loaded = -1;
    }
}

// coop-warplight (Jep's 11-16 playtest: "when P2 uses go to dungeon, the light particle effect plays behind the player instead of
// around them"). Retail's way out by the town menu (editloop's TownMapJump) runs the town's system event 2 (gedit\system\event.stb
// program 2): escape.chr loaded as its event character 6, put once at its main character (_GET_NPC_POS(-1), _SET_NPC_POS(6)),
// 40 ticks, a 60-tick fade, _MAP_JUMP. Retail draws the player, then the event's characters (EdDrawCharacter), so the light is
// drawn over him, round him.
//
// The light seen from a copy that stays (cinematic-world-only: the leaver's light in this copy's world, never its camera, fade or
// screen): the same file, its pack loaded as retail's _LOAD_CHARA loads an event character, into the leaver's own event texture
// block (CoopEventTexBlock's set: 80 + 8 a player, its "45"; the leaver runs no event on this copy), stood at the leaver's body for
// as long as this copy shows that body leaving (coop-dunentry's kHerLeaveTicks: the light goes with its body), stepped and drawn over it. Per player index; the
// leaver's body here is player 2's (CurTown()) alone today: a player 1 who leaves is gone from the other copies at once, no body to
// stand a light by (owed with that stand). DC_COOP_MUTATE=warplight_unseen (twin): no light on a copy that stays, as before.
namespace {
struct WarpLight {
    CCharacter     *body = nullptr;
    CTexAnimeData  *anime = nullptr;
    u_int          *pack = nullptr;
    u_char         *model = nullptr;
    CDataAlloc2<1>  arena{};
    int             block = -1;
    bool            loaded = false;
    bool            on = false;
    int             map = -1;
    int             ticks = 0;
};
WarpLight g_warp_lights[kMaxPlayers];
COOP_LOCAL(g_warp_lights, "this copy's drawing: what it drew and how (presentation)");
int       g_warp_leaver = 0; // the player whose way out's light this copy shows (1 up), 0 none
COOP_LOCAL(g_warp_leaver, "this copy's drawing: what it drew and how (presentation)");

constexpr int kWarpPackBytes = 256 * 1024; // escape.chr: 168464 bytes
constexpr int kWarpModelQuads = 0x10000;

int WarpLightBlock(int leaver) {
    return 80 + 8 * (leaver - 1) + 3; // (CoopEventTexBlock: player p's own "45")
}

bool WarpLightLoad(WarpLight &light, int leaver) {
    if (light.pack == nullptr) {
        light.pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kWarpPackBytes]);
        light.model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kWarpModelQuads) * 16];
        light.body = new CCharacter();
        light.anime = new CTexAnimeData[64];
    }
    int size = 0;

    if (LoadFile(const_cast<char *>("chara/escape.chr"), light.pack, &size) == 0 || size <= 0 || size > kWarpPackBytes) {
        std::fprintf(stderr, "coop-warplight: cannot load chara/escape.chr (%d bytes)\n", size);
        return false;
    }
    light.block = WarpLightBlock(leaver);
    TexManager.DeleteTextureBlock(light.block);
    TexManager.CleanUpBuffer();
    TexManager.CleanUpTextureList();
    light.arena.base = light.model;
    light.arena.buffer = light.model;
    light.arena.used = 0;
    light.arena.limit = kWarpModelQuads;
    light.body->Initialize();
    for (int i = 0; i < 64; i++) {
        light.anime[i].Initialize();
    }
    light.body->InitializeTexAnime(light.anime, 64);
    light.body->LoadPackData2(light.pack, const_cast<char *>("info.cfg"), &light.arena, light.block, &light.arena, 0);
    if (light.body->frame == nullptr) {
        std::fprintf(stderr, "coop-warplight: escape.chr gave no model\n");
        return false;
    }
    CFrameAttr attr; // (as _LOAD_CHARA sets an event character's)

    attr.clip_enable = false;
    attr.fog_enable = true;
    light.body->frame->SetAttr(attr, 1, 4);
    light.body->EventEnable(0);
    light.body->FootSoundEnable(0);
    light.loaded = true;
    light.map = MapNo;
    std::fprintf(stderr, "coop-warplight: escape.chr loaded for player %d's way out: %d bytes, model %d of %d quadwords, texture block %d\n", leaver, size,
                 (int) light.arena.used, kWarpModelQuads, light.block);
    return true;
}

// The leaver's body as this copy draws it, or null.
CCharacter *WarpLeaverBody(int leaver) {
    // (R3 S11 town: the leaver's own body, players 2-6; the twin: player 2's alone)
    const bool named = leaver == 2 || (leaver >= 3 && leaver <= coop::kMaxPlayers && !Mutated("town_reads_slot1"));
    const TownWalker &body = TownOf(leaver);

    return named && body.visible && body.body != nullptr && body.body->frame != nullptr ? body.body : nullptr;
}

void WarpLightPlace(WarpLight &light, CCharacter *at) {
    sceVu0FVECTOR pos;

    at->GetPosition(pos);
    pos[3] = 1.0f;
    light.body->SetPosition(pos);
    light.body->frame->SetPosition(pos);
}
} // namespace

void coop::TownWarpLightStart(int leaver) {
    if (leaver < 1 || leaver > kMaxPlayers) {
        return;
    }
    if (Mutated("warplight_unseen")) {
        std::fprintf(stderr, "coop-warplight: test: warplight_unseen: no light round player %d on this copy, as before\n", leaver);
        std::fflush(stderr);
        return;
    }
    g_warp_leaver = leaver;
    WarpLight  &light = g_warp_lights[leaver - 1];
    CCharacter *at = WarpLeaverBody(leaver);

    if (at == nullptr) {
        std::fprintf(stderr, "coop-warplight: player %d's way out: no body of theirs on this copy to stand a light by\n", leaver);
        return;
    }
    if ((!light.loaded || light.map != MapNo) && !WarpLightLoad(light, leaver)) {
        return;
    }
    light.on = true;
    light.ticks = 0;
    light.body->motion_no = 0;
    light.body->motion_flags = 0;
    light.body->motion_speed = -1.0f;
    WarpLightPlace(light, at);
    std::fprintf(stderr, "coop-warplight: player %d's way out: the light around their body on this copy from link tick %lld\n", leaver, (long long) NetplayLinkTick());
    std::fflush(stderr);
}

// Each town tick: a light shown here stands at its leaver's body while this copy shows that body leaving, then goes.
static void TownWarpLightStep() {
    for (int k = 0; k < kMaxPlayers; k++) {
        WarpLight &light = g_warp_lights[k];

        if (!light.on) {
            continue;
        }
        CCharacter     *at = WarpLeaverBody(k + 1);
        const long long left_ms = CoopWorldsLeftMs(coop::MaybePlayer{k + 1}); // (light k: player k + 1's)

        if (at == nullptr || mode != GAME_MODE_EDIT || EdInteriorFlag != 0 || light.map != MapNo || left_ms < 0) { // (its body's fade over: at none)
            light.on = false;
            TexManager.DeleteTextureBlock(light.block);
            light.loaded = false;
            std::fprintf(stderr, "coop-warplight: player %d's light here over after %d ticks\n", k + 1, light.ticks);
            continue;
        }
        WarpLightPlace(light, at);
        light.body->Step();
        light.ticks++;
    }
}

// After the leaver's body is drawn (CoopTownDraw): its light over it, as retail draws the event's characters after the player.
static void TownWarpLightDraw() {
    for (WarpLight &light : g_warp_lights) {
        if (light.on && light.loaded) {
            TexManager.ReloadTexture(Vif1Packet, light.block);
            light.body->TextureAnime(light.block);
            light.body->Draw();
        }
    }
}

// coop-warplight draw order (with the trace): which of the game's characters and player 2's body this frame drew first.
static long long g_draw_frame = 0, g_chars_frame = -1, g_body_frame = -1;
COOP_LOCAL(g_body_frame, "this copy's drawing: what it drew and how (presentation)");
COOP_LOCAL(g_chars_frame, "this copy's drawing: what it drew and how (presentation)");
COOP_LOCAL(g_draw_frame, "this copy's drawing: what it drew and how (presentation)");
static int       g_order_said = 0;
COOP_LOCAL(g_order_said, "this copy's log lines");

static bool OwnWarpRuns() {
    return ::GameMode == ED_MODE_EVENT && EdEventInfo.event_no == 2 && NextMapNo >= 200 && EdEventInfo.npcs != nullptr && EdEventInfo.npc_count > 6;
}

static void WarpOrderNote(bool body) {
    COOP_TEST_SWITCH(bool, on, TestEnv("DC_COOP_WARPLIGHT_TRACE") != nullptr);

    if (!on || mode != GAME_MODE_EDIT || EdInteriorFlag != 0 || g_order_said >= 400 || !(OwnWarpRuns() || (g_warp_leaver > 0 && g_warp_lights[g_warp_leaver - 1].on))) {
        return;
    }
    // the second of the two this frame says which came first
    if (g_chars_frame == g_draw_frame && g_body_frame == g_draw_frame) {
        g_order_said++;
        std::fprintf(stderr, "coop-warplight: p%d draw order at link tick %lld: player %d's body drawn %s the game's characters\n", coop::OwnPlayer().n(),
                     (long long) NetplayLinkTick(), SkinPlayer(), body ? "after" : "before"); // (coop-seat3r2: the skin's player, by number)
    }
}

bool CoopTownSkinDrawsFirst() {
    if (!CoopTownSkinsToan()) {
        return false;
    }
    if (Mutated("warplight_order")) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "coop-warplight: test: warplight_order: player 2's member drawn after the game's characters, as before\n");
        }
        return false;
    }
    return true;
}

void CoopTownCharactersDrawn() {
    g_chars_frame = g_draw_frame;
    WarpOrderNote(false);
}

// coop-warplight trace (DC_COOP_WARPLIGHT_TRACE=1): each town tick while a way into a dungeon's light is up on this copy (its own
// system event 2, or the light shown here round a leaver), or this copy shows player 2 leaving: where the light is, where the
// leaver is drawn here (this copy's own player: Toan, or player 2's member in his place; another player's body), their distance.
static void WarpLightTrace() {
    COOP_TEST_SWITCH(bool, on, TestEnv("DC_COOP_WARPLIGHT_TRACE") != nullptr);
    COOP_LOCAL_FN(log) static int frames = 0;

    if (!on || mode != GAME_MODE_EDIT || EdInteriorFlag != 0) {
        return;
    }
    const bool      own = OwnWarpRuns();
    const int       watched = g_warp_leaver > 0 && g_warp_lights[g_warp_leaver - 1].on ? g_warp_leaver : 0;
    const long long left_ms = NetplayHosts() ? CoopWorldsLeftMs(coop::MaybePlayer{}) : -1;

    if (!own && watched == 0 && (left_ms < 0 || left_ms >= 1700)) { // (the fade's length in ms at play speed: a trace's window only)
        return;
    }
    const int   leaver = own ? coop::OwnPlayer().n() : watched > 0 ? watched : 2;
    char        light[96] = "light none";
    float       l[3] = {};
    bool        lit = false;
    CCharacter *source = own ? static_cast<CCharacter *>(&EdEventInfo.npcs[6]) : watched > 0 ? g_warp_lights[watched - 1].body : nullptr;

    if (source != nullptr && source->frame != nullptr) {
        sceVu0FVECTOR at;

        source->GetPosition(at);
        l[0] = at[0], l[1] = at[1], l[2] = at[2];
        lit = true;
        std::snprintf(light, sizeof light, "light (%.1f %.1f %.1f) drawn %d", at[0], at[1], at[2], own ? EdEventInfo.npc_draw[6] : 1);
    }
    sceVu0FVECTOR toan = {};

    if (Chara != nullptr) {
        Chara->GetPosition(toan);
    }
    const char *as = "hidden";
    float       body[3] = {toan[0], toan[1], toan[2]};

    if (leaver == coop::OwnPlayer().n() && !(leaver >= 2 && CoopTownSkinsToan())) { // (coop-p12sweep4: any joiner, players 2-6)
        as = "toan";
    } else if (CCharacter *b = leaver >= 2 ? WarpLeaverBody(leaver) : nullptr; b != nullptr) {
        sceVu0FVECTOR at;

        b->GetPosition(at);
        body[0] = at[0], body[1] = at[1], body[2] = at[2];
        as = leaver == coop::OwnPlayer().n() ? "skin" : "partner";
    }
    const float off = lit && std::strcmp(as, "hidden") != 0 ? std::hypot(l[0] - body[0], l[2] - body[2]) : -1.0f;

    if (frames++ < 400) {
        std::fprintf(stderr, "coop-warplight: p%d frame %d at link tick %lld: %s; player %d drawn as %s at (%.1f %.1f %.1f); Toan at (%.1f %.1f %.1f); off %.1f\n",
                     coop::OwnPlayer().n(), frames, (long long) NetplayLinkTick(), light, leaver, as, body[0], body[1], body[2], toan[0], toan[1], toan[2], off);
    }
}

// coop-cavewalk (DC_COOP_DEBUG): each drawn frame of a town event outdoors on a copy apart, who is drawn as this copy's player (the
// draw's own choice: his body, her skin, nobody, else Toan), where, in which motion, beside the game's player (tests/test_town.py's
// cave walks read it per frame).
static void EventDrawSay() {
    if (!CoopDebug() || !Enabled() || !CoopWorldsPairApart() || EdInteriorFlag != 0 || ::GameMode != ED_MODE_EVENT || Chara == nullptr || Chara->frame == nullptr) {
        return;
    }
    static const char *const kNames[6] = {"Toan", "Xiao", "Goro", "Ruby", "Ungaga", "Osmond"};
    const TownBody &his = g_town_body[0];
    coop::BodyScope skin_scope(SkinSlot()); // (R3 S2b: the skin's slot)
    TalkerIf        skin_talker(SkinPlayer()); // (R3 S11 town: and its talker, the skin's player)
    const bool      body = GameBodyState() == 1 && !CoopTownEyeOnThisScreen() && his.set.body != nullptr;
    const bool      skin = !body && g_town_skin && CurTown().visible && CurTown().body != nullptr && !HidesPartner(coop::CurSlot() + 1) && BodyIndoors() == (EdInteriorFlag != 0) &&
                      !SceneHolds() && !(g_room_event.on && EdEventInfo.player_draw == 0);
    const bool      none = !body && !skin && NetplayJoins() && !CoopWorldsMergeStateInHere() && !NetplayStayerMerge();
    sceVu0FVECTOR   game;

    Chara->GetPosition(game);
    const int    member = body ? his.loaded : skin ? CurTown().loaded : 0;
    const float *at = body ? game : skin ? CurTown().pos : game;   // (his body is put at the game's player each frame: GameBodyDraw)
    const int    motion = body ? (int) his.set.body->motion_no : skin ? (int) CurTown().body->motion_no : (int) Chara->motion_no;

    std::fprintf(stderr, "coop-town: frame: p%d town event %d draws its player as %s at (%.1f %.1f) motion %d; the game's player at (%.1f %.1f) motion %d\n",
                 coop::OwnPlayer().n(), (int) EdEventInfo.event_no, none ? "nobody" : member >= 0 && member < 6 ? kNames[member] : "?", at[0], at[2], motion, game[0],
                 game[2], (int) Chara->motion_no);
}

// coop-keydoor1118 (round 2): this copy's own player's prompts, pickers and rings (CoopDrawWheel) after the town's characters,
// whether or not the other player's model was drawn: they are this player's, not the partner's. Before, CoopDrawWheel was called
// only at the end of the partner's draw (TownPartnerDraw), so with the other player apart, indoors while this player is out (or
// out while this one is in), hidden in a building or a scene, or in their room event, a swap question, use prompt, key picker
// or ring stepped and waited for this player's buttons but was never drawn. DC_COOP_MUTATE=townalonedraw_off (twin): drawn only
// beside the partner's model, as before.
static void TownOwnUiDraw(bool partner_drawn) {
    if (partner_drawn || !Mutated("townalonedraw_off")) {
        CoopDrawWheel(); // this copy's player's prompts and rings (pad 2's character wheel, when open)
    }
}

static bool TownPartnerDraw();
static bool DrawTownBody(int slot); // coop-samerules (below)
static bool DrawWalkerBodies(bool her_own, unsigned *drawn_bits);

// coop-soloxiao (DC_COOP_DEBUG): the frames the other player's town body is drawn, said when that changes (the first frame of a
// town included), so a test reads a solo host's "never" and a join's "from this frame" as numbers.
static bool TownPartnerDrawSaid() {
    COOP_LOCAL_FN(log) static int  drawn_before = -1;
    COOP_LOCAL_FN(log) static long frame = 0;
    const bool  drawn = TownPartnerDraw();

    frame++;
    if (CoopDebug() && (int) drawn != drawn_before) {
        drawn_before = drawn ? 1 : 0;
        std::fprintf(stderr, "coop-town: p%d the other player's town body %s from town draw %ld (link tick %lld)\n", coop::LinkPlayer().n(), drawn ? "drawn" : "not drawn", frame,
                     (long long) NetplayLinkTick());
    }
    return drawn;
}

// G11 (Jep's v0.3 playtest 2 #20, 11-30: a villager in front of the camera stood over the swap question's box and its YES/NO): the
// prompts, pickers and rings were drawn here, among the town's 3D characters (before the villagers when this copy's body draws
// first: CoopTownSkinDrawsFirst), so any body nearer the camera covered them. They are UI, as the game's own message windows: they
// are only made due here and drawn with the town's late 2D, after every character (CoopTownMenusDraw -> CoopTownOwnUiLateDraw), as
// coop-gatepopup3 moved the call's question. DC_COOP_MUTATE=prompt_under_world (twin): drawn here, as before.
static bool g_own_ui_due = false, g_own_ui_partner = false;
COOP_LOCAL(g_own_ui_due, "this copy's drawing: its own UI due for the late 2D");
COOP_LOCAL(g_own_ui_partner, "this copy's drawing: its own UI due for the late 2D");

void CoopTownDraw() {
    const bool drawn = TownPartnerDrawSaid(); // (every other player's body: coop-samerules)

    CoopEventSlotsRoomDraw(); // coop-roompickup: a room's parked events' windows (shown on their player's copy)

    if (Mutated("prompt_under_world")) {
        TownOwnUiDraw(drawn);
        return;
    }
    g_own_ui_due = true;
    g_own_ui_partner = drawn;
}

void CoopTownOwnUiLateDraw() {
    if (!g_own_ui_due) {
        return;
    }
    g_own_ui_due = false;
    // (the row's numbers: while a swap question is up, each 60th frame says whether this frame's characters were drawn before it)
    COOP_LOCAL_FN(log) static int said = 0;
    coop::PromptView view;

    if (coop::PromptQuestion(&view) && said++ % 60 == 0) {
        std::fprintf(stderr, "coop-town: p%d own prompts drawn with the town's late 2D at draw frame %lld, the characters drawn at %lld\n", coop::OwnPlayer().n(),
                     g_draw_frame, g_chars_frame);
    }
    TownOwnUiDraw(g_own_ui_partner);
}

// The other player's model in town (and the game's player's own member: GameBodyDraw); false when nobody was drawn beside him.
// The other players' models in town (and the game's player's own member: GameBodyDraw); false when player 2's was not drawn beside him.
// coop-samerules (Jep 11-23, review-1123-fold-fable: fold the doubled partner/seat pairs): player 2's copy's prologue here (her fishing
// apart, the call question's old place, the game's player's own body), then ONE draw for players 2-6 (DrawTownBody), each the same.
// Before, players 3-6 had a draw of their own beside hers (DrawSeatTownBodies) that never hid them in their Georama, a story scene or
// their own room event, and never drew their face.
static bool TownPartnerDraw() {
    EventDrawSay(); // coop-cavewalk
    // (coop-gatepopup3: the other player's call apart is drawn with the town's late 2D, CoopTownMenusDraw, over her model; here,
    // among the characters, her model was drawn after it and stood in front of its buttons: Jep's 2026-10-28 Steam run. As
    // before with DC_COOP_MUTATE=call_under_world, the twin.)
    if (Mutated("call_under_world")) {
        coop::DrawCallQuestion();
    }
    GameBodyDraw(); // coop-p1body: the game's player's own member, where Toan was left out
    HostDoorDraw(); // coop-p1door
    // coop-fishing3: her copy apart, her fishing: her own body is the game's player's (GameBodyMember's notes)
    // (any joiner's copy apart; it was player 2's body left out alone, so player 3-6's walking body was drawn through its own fisher.
    // DC_COOP_MUTATE=apart_fisher_twice (twin): drawn too)
    const bool her_own = HerApartFisher() >= 0 && GameBodyState() == 1 && !Mutated("apart_fisher_twice");

    return DrawWalkerBodies(her_own, nullptr);
}

// The bodies of players 2-6 (DrawTownBody each: a builder, one across a door, in a scene or its room event hidden); whether player 2's
// was drawn. drawn_bits (when given): a bit per body drawn, by slot (1 << (player - 1)).
static bool DrawWalkerBodies(bool her_own, unsigned *drawn_bits) {
    bool hers = false, any = false;

    for (int player = 2; player <= coop::kMaxPlayers; player++) {
        if (!(TownBodyPlays(player) || (g_town_skin && player - 1 == SkinSlot())) || (her_own && player - 1 == SkinSlot())) {
            continue;
        }
        const bool drawn = DrawTownBody(player - 1);

        any = any || drawn;
        hers = hers || (drawn && player == 2); // sixlint: "drawn beside him" is player 2's answer (TownOwnUiDraw, the drawn-from line)
        if (drawn && drawn_bits != nullptr) {
            *drawn_bits |= 1u << (player - 1); // (by slot)
        }
    }
    if (any) {
        WarpOrderNote(true);
        TownWarpLightDraw(); // coop-warplight: every leaver's light, after the bodies
    }
    return hers;
}

// coop-samerules: one town body's draw, player slot + 1's (2-6), in its own scope: hidden on the other side of a door from its last step,
// in its own Georama, through a story scene in the room, through its own room event that hides its player (as the game's hides Toan);
// fishing in its own member's body (the fishing model's rod, float and hook in its hand, no weapon); else its shadow (as EdDrawCharacter
// draws Toan's), its face, its model and its weapon. Player 2's draw notes and frame-test lines stay hers (their tests read player 2).
// DC_COOP_MUTATE=town_draw_two_paths (twin): players 3-6 drawn as their own draw did (no hiding, no face).
// (test hook DC_COOP_TEST_WALKER_PARTS=1, coop-v03pt2-g12's row: each walker 2-6's drawn tick, its facing and the farthest any of its parts
// moved in the world since its last drawn tick: what the frames drawn between the two ticks carry each part across. A part tree's frames
// in their own world places (GetLWMatrix), after the body's draw.)
static void WalkerPartsForTest(int slot, CCharacter *body) {
    static const bool on = TestEnvOn("DC_COOP_TEST_WALKER_PARTS");
    constexpr int     kParts = 160;
    struct Seen {
        const CCharacter *body = nullptr;
        long long         tick = -1;
        int               n = 0;
        float             at[kParts][3] = {};
    };
    COOP_LOCAL_FN(log) static Seen seen[coop::kMaxPlayers];

    if (!on || body == nullptr || body->frame == nullptr || slot < 0 || slot >= coop::kMaxPlayers || seen[slot].tick == NetplayLinkTick()) {
        return;
    }
    Seen         &s = seen[slot];
    CFrame       *stack[kParts];
    int           depth = 0, n = 0;
    float         farthest = 0.0f;
    const char   *which = "-";
    const bool    fresh = s.body != body || s.tick != NetplayLinkTick() - 1;
    sceVu0FVECTOR facing;

    for (CFrame *part = body->frame->child; part != nullptr || depth > 0;) {
        if (part == nullptr) {
            part = stack[--depth];
            continue;
        }
        if (n < kParts) {
            sceVu0FMATRIX m;

            part->GetLWMatrix(m);
            if (!fresh && n < s.n) {
                const float d = std::hypot(m[3][0] - s.at[n][0], m[3][1] - s.at[n][1], m[3][2] - s.at[n][2]);

                if (d > farthest) {
                    farthest = d;
                    which = part->name;
                }
            }
            std::copy(m[3], m[3] + 3, s.at[n]);
            n++;
        }
        if (part->brother != nullptr && depth < kParts) {
            stack[depth++] = part->brother;
        }
        part = part->child;
    }
    body->frame->GetRotation(facing);
    std::fprintf(stderr, "coop-walkerparts: p%d player %d's body (member %d) at link tick %lld: facing %.3f, motion %d, farthest part move %.2f (%s)%s\n",
                 coop::LinkPlayer().n(), slot + 1, CurTown().loaded, (long long) NetplayLinkTick(), facing[1], body->motion_no, farthest, which,
                 fresh ? ", first" : "");
    s.body = body;
    s.tick = NetplayLinkTick();
    s.n = n;
}

static bool DrawTownBody(int slot) {
    coop::BodyScope scope(slot);
    const int       player = slot + 1;
    const bool      hers = slot == coop::PlayerSlot(HookPlayer()); // (her draw notes (DoorFadeNote, frame and texture lines): the hook player's, any seat; G6: it was player 2's slot)
    const bool      before = !hers && Mutated("town_draw_two_paths");
    const bool      builds = CoopGeoramaWalkerBuilds(player) && !Mutated("georama_builders_shown");
    const bool      side = TownBodyIndoor(slot) == (EdInteriorFlag != 0);

    // coop-inbuild: not on the other side of a door from where it last stepped (a frame between the door and its next step).
    // (coop-scenejoin: nor in his story scene in the room: SceneHolds)
    // coop-townlook: its own screen in its first-person look leaves it out, as retail's leaves Toan out of his (the others' show it)
    const bool looks = CurTown().view != 0 && EdInteriorFlag == 0 && coop::LinkPlayer() == coop::BodyPlayerNo();

    if (!CurTown().visible || CurTown().body == nullptr || looks || (!before && (builds || !side || SceneHolds()))) {
        if (hers) {
            DoorFadeNote(false, !CurTown().visible ? 1 : CurTown().body == nullptr ? 2 : builds ? 4 : SceneHolds() ? 16 : 8);
        }
        return false;
    }

    // coop-roomevent: its room event hides its player as the game's own hides Toan.
    // (coop-toanfix3: and the event it plays alone, as the game's player; Toan himself is drawn where it plays Toan)
    const bool alone = g_town_skin && slot == SkinSlot() && SceneAlone() != nullptr;

    if (!before && (g_room_events[slot].on || alone) && EdEventInfo.player_draw == 0) {
        return false;
    }
    if (alone && SceneToanPlays()) {
        return false;
    }
    // coop-outdoorscene: who plays the scene outdoors is drawn where the scene has its player, not where it walked too.
    if (EdInteriorFlag == 0 && SceneLeaderShown() == player && (SceneToanPlays() || GameBodyState() == 1)) {
        return false;
    }

    // DC_COOP_DEBUG (R3 S2b): indoors, every 60th frame a player's body is drawn in, by its number (a skin's on its copy apart; the inbuild
    // tests read it). One line for every body (mainred-4: since seat-g6 the hook player's body, player 3's skin on its copy apart, had a
    // line of its own that named it "player 2" by the link's player, 0 apart: "p0 indoors draws player 2").
    if (COOP_LOCAL_FN(log) static int drawn_other[coop::kMaxPlayers] = {}; EdInteriorFlag != 0 && CoopDebug() && ++drawn_other[slot] % 60 == 1) {
        std::printf("coop-debug: p%d indoors draws player %d at (%.1f %.1f %.1f), %d frames\n", coop::OwnPlayer().n(), player, CurTown().pos[0], CurTown().pos[1],
                    CurTown().pos[2], drawn_other[slot]);
    }
    if (hers) {
        DoorFadeNote(true, 0); // coop-doorfade

    }

    // Its shadow first, through the town's shadow buffer, as EdDrawCharacter draws Toan's: under the
    // light raised by EdLimitShadowLight (a shorter shadow) and blended at 0x34. Under the scene's own
    // light at the dungeon's 0x40 hers fell longer and darker than his (Jep, 2026-10-24).
    // coop-xiaofish: fishing in its own member's body: its shadow and model in the fishing model's pose, the fishing model's
    // rod, float and hook in its hand, no weapon (nor for a fisher drawn as Toan: Jep, nobody holds a weapon while fishing).
    // (coop-six5 N7: players 3-6's as player 2's; DC_COOP_MUTATE=fisher_props_seats_off: theirs drawn as the fishing model, as before)
    const bool  fishes = FishBodyShown(slot) && (hers || !Mutated("fisher_props_seats_off"));
    const bool  fishing_model = coop::fishbody::HoldsFishingModel(CurTown().body) && !Mutated(hers ? "fishbody_toan" : "fisher_props_seats_off");
    CCharacter *own = fishes ? g_town_body[slot].set.body : nullptr;

    if (fishes) {
        sceVu0FVECTOR at, turn;

        CurTown().body->GetPosition(at);
        CurTown().body->GetRotation(turn);
        own->frame->SetPosition(at);
        own->frame->SetRotation(turn[0], turn[1], turn[2]);
        own->SetPosition(at);
        own->SetRotation(turn[0], turn[1], turn[2]);
        FishBodyPose(slot, CurTown().body, own);
    }
    const bool door = !fishes && DoorBodyPose(CurTown().body, player); // coop-dooranim
    bool       posed = false;

    if (alone && !door) {
        sceVu0FVECTOR pos;

        GameBodyStand(CurTown().body, pos);
        posed = GameBodyScenePose(CurTown().body, CurTown().loaded);
        SceneSay(ScenePlays(), posed);
    }
    CTexture *shadow = TexManager.GetTexture((char *) "shadow_buff", -1);

    if (shadow != nullptr && (!alone || EdEventInfo.player_shadow_draw != 0)) {
        float      light[4][4];
        float      shadow_light[4][4];
        float      colour[4][4];

        MGGetPLight(light, colour);
        sceVu0CopyMatrix(shadow_light, light);
        EdLimitShadowLight(shadow_light, 3.0f);
        MGSetPLight(shadow_light, colour);
        TexManager.ReloadTexture(Vif1Packet, 0x16);
        MGBeginDrawShadow(*(sceGsTex0 *) &shadow->tex0);
        (fishes ? own : CurTown().body)->DrawShadow();
        CurTown().shadow_alpha = 0x34;
        MGEndDrawShadow(CurTown().shadow_alpha);
        MGSetPLight(light, colour);
        CurTown().shadow_light_y = shadow_light[1][0];
        CurTown().scene_light_y = light[1][0];
        CurTown().shadows++;
    }

    // coop-localfix (Jep's 2026-10-26: Xiao invisible on her own screen after the join, her shadow alone drawn): the renderer's
    // texture misses during her model's draw, once a second with DC_COOP_DEBUG (a test reads them).
    const unsigned long misses_before = dc::render::PortTextureMisses();

    if (fishes) {
        FishPropsBegin(slot, CurTown().body);
    }
    TexManager.ReloadTexture(Vif1Packet, PartnerTextureBlock());
    CurTown().body->TextureAnime(PartnerTextureBlock());
    if (!fishes && !before) { // coop-faces (fishing: the fishing model, its face hidden; the fisher's own body shows its looks below)
        if (hers) {
            FacesThirdBodyForTest();
        }
        coop::FacesDraw(CurTown().body, PartnerTextureBlock(), -1, hers ? "the other player's town body" : "a player's town body");
    }
    CurTown().body->Draw();
    if (fishes) {
        FishPropsEnd(slot);
        TexManager.ReloadTexture(Vif1Packet, TownBodyBlock(slot));
        own->TextureAnime(TownBodyBlock(slot));
        coop::FacesDraw(own, TownBodyBlock(slot), slot, "the fisher's own body"); // coop-faces
        own->Draw();
        FishBodyDrawn(slot, CurTown().body, own);
    } else if (fishing_model) {
        g_fish_seen[slot].toan++;
    }
    g_town_draws[slot]++; // (coop-samerules: TownTrace)
    if (hers) {
        g_body_frame = g_draw_frame; // coop-warplight

        COOP_LOCAL_FN(log) static unsigned long misses = 0;
        COOP_LOCAL_FN(log) static int           frames = 0;

        misses += dc::render::PortTextureMisses() - misses_before;

        // coop-houseoutframe (l-local-play -HerShotAt's "her own frame shows her", which counted white pixels where she stands beside
        // Toan and went red whenever the opening went her way and she walked alone in the field): in a frame a test writes to a
        // file, that this copy drew her model there, where her waist came out on its screen (0-1 across and down) and the
        // renderer's texture misses in that draw. The test reads the line before the frame's own.
        if (NetplayTestShotPending()) {
            float       waist[4] = {CurTown().pos[0], CurTown().pos[1] + 8.0f, CurTown().pos[2], 1.0f};
            int         screen[4] = {};
            const bool  seen = MGRotTransPers(screen, waist, 0) != 0;
            const float across = ((screen[0] - 0x6C00) >> 4) / 640.0f, down = (((screen[1] - GS_Y_OFFSET) >> 4) * 2) / 448.0f;

            std::fprintf(stderr, "coop-town: p%d her model in the test frame: drawn, waist on screen %d at (%.3f %.3f), %lu texture misses in the draw\n",
                         coop::LinkPlayer().n(), seen && across >= 0.0f && across <= 1.0f && down >= 0.0f && down <= 1.0f ? 1 : 0, across, down,
                         dc::render::PortTextureMisses() - misses_before);
            SayHerBlocksBound();
        }
        if (++frames % 60 == 0 && CoopDebug()) {
            std::printf("coop-town: p%d drew her model 60 frames, %lu texture misses\n", coop::LinkPlayer().n(), misses);
            misses = 0;
        }
    }

    if (door || posed) {
        coop::fishbody::PoseEnd(CurTown().body);
    }
    // (coop-six5, round 3's rejoin crash: the flag said loaded and the weapon was null; a state set keeps them together now, and the
    // draw says so once if they ever disagree again)
    if (CurBody().weapon_loaded && CurBody().weapon == nullptr) {
        COOP_LOCAL_FN(log) static bool said = false;

        if (!said) {
            said = true;
            std::fprintf(stderr, "seats: BUG: player %d's town body's weapon marked loaded with none (left undrawn)\n", player);
        }
    } else if (CurBody().weapon_loaded && !fishing_model && !fishes && !door && !posed) {
        CurBody().weapon->Step();
        TexManager.ReloadTexture(Vif1Packet, PartnerWeaponBlock());
        CurBody().weapon->Draw();
        g_fish_seen[slot].weapon++;
    }
    WalkerPartsForTest(slot, CurTown().body);
    return true;
}

// (test hook DC_COOP_TEST_DRAWN_MEMBERS=1, the town's side of coop_party's DrawnMembersReport, v0.3 playtest 2 item 14 (never-see-Toan):
// what this copy's town or room draw shows for the game's player: Toan's own model (0), his body or her skin (its member), or nobody
// (-1); said when it changes, in the floor's line format (floor -1, phase "town"), so test_notoan reads both alike.)
static void TownDrawnSay(int shown) {
    static const bool on = TestEnvOn("DC_COOP_TEST_DRAWN_MEMBERS");
    COOP_LOCAL_FN(log) static int        said = -2;
    COOP_LOCAL_FN(log) static bool       said_apart = false;
    COOP_LOCAL_FN(log) static long long  frames = 0;

    if (!on) {
        return;
    }
    ++frames;
    if (shown == said && said_apart == CoopWorldsPairApart()) {
        return;
    }
    std::fprintf(stderr, "drawn-members: p%d screen from link tick %lld (floor -1, apart %d, %lld frames before): town game's player (player %d's) %d, stand-in -1, why: %s\n",
                 coop::OwnPlayer().n(), (long long) NetplayLinkTick(), CoopWorldsPairApart() ? 1 : 0, frames, coop::GamePlayer() + 1, shown,
                 EdInteriorFlag != 0 ? "a room" : "the town");
    said = shown;
    said_apart = CoopWorldsPairApart();
    frames = 0;
}

static bool SkinsToan();

bool CoopTownSkinsToan() {
    const bool skins = SkinsToan();
    const int  body = g_town_body[0].loaded;

    // (his body's fishing draws Toan's fishing model for its rod alone: his body all the same)
    TownDrawnSay(g_game_body_drawn_state == 1 ? body : !skins ? CHARA_TOAN : g_town_skin && g_towns[SkinSlot()].visible ? TownSkinMember() : -1);
    return skins;
}

static bool SkinsToan() {
    g_game_body_drawn_state = 0;
    // coop-p1body: the game's player's own member is drawn in Toan's place (his body: GameBodyDraw, from CoopTownDraw)
    if (GameBodyDrawn()) {
        // coop-xiaofish: his fishing in his member's body: Toan's fishing model is drawn after all, with only its rod, float and hook
        // (in the body's hand), till his body's draw (GameBodyDraw, right after the game's player's)
        if (EdInteriorFlag == 0 && FishBodyShown(0)) {
            FishPropsBegin(0, Chara);
            return false;
        }
        return true;
    }
    if (SceneToanPlays()) { // coop-toanfix3
        return false;
    }
    // (v0.4 item 15: a copy apart in its own story scene whose cast has its player's member: Toan, retail's cast)
    const bool cast = g_town_skin && g_towns[SkinSlot()].visible && SceneCastHas(TownSkinMember());
    const bool skins = g_town_skin && g_towns[SkinSlot()].visible && !cast; // (R3 S2b: the skin's slot)
    // (Not once a merge's host state is in: the game's player is player 1's Toan from there.)
    const bool p2_apart = Enabled() && (CoopWorldsPairApart() || PreJoinP2()) && NetplayJoins() && !CoopWorldsMergeStateInHere() && !NetplayStayerMerge();
    // coop-localfix (Jep, 2026-10-26: "Xiao should not turn into toan at any point"): player 2's copy apart on a frame her
    // skin is not stepped (the frame her door or the cave's event splits the pair, her first frames back in a town, a
    // merge's link coming up) drew the game's player, Toan; it draws nobody then.
    const bool hide = p2_apart && !skins && !cast;

    // coop-localfix: from the town's and the rooms' draws, what player 2's copy apart shows as its player.
    // coop-localrace: and her copy waiting to join whatever draws it (PreJoinP2 off under DC_COOP_MUTATE=prejoin_toan, the
    // ~prejoin twin: Toan then, said so, where it said nothing and the -HerFirst hold waited its minute for the line).
    const bool p2_waiting = Enabled() && NetplayJoins() && !NetplayLinkUp() && !CoopWorldsPairApart();

    if (p2_apart || p2_waiting) {
        CoopWorldsIdentity(skins ? TownSkinMember() : hide ? -1 : 0, EdInteriorFlag != 0 ? "a building" : "a town");
    }
    return skins || hide || HostDoorGone(); // (coop-p1door)
}

// coop-p2skin: indoors the game's player is still Toan (Chara, as EdIn_Chara), so her skin follows him there as it does
// outside (Jep, 2026-10-24: "P2 still turns into Toan when entering the building"). Linked, or player 1's copy, nobody
// is drawn beside him indoors, as before. DC_COOP_MUTATE=indoor_toan (twin): no skin indoors, Toan drawn as before.
void CoopTownInteriorStep() {
    struct TraceAfter { ~TraceAfter() { TownTraceAll(); } } trace_after; // coop-samerules (every way out of the step)
    BodiesGroundLightAtEnd lit; // coop-bodylight
    // (coop-daycrash's test, DC_COOP_TEST_DAYTRANS_ASK=question:<n>: the first step this copy plays in a room, its load done)
    if (COOP_LOCAL_FN(log) static bool said = false; !said && TestEnv("DC_COOP_TEST_DAYTRANS_ASK") != nullptr && std::strncmp(TestEnv("DC_COOP_TEST_DAYTRANS_ASK"), "question:", 9) == 0) {
        said = true;
        std::fprintf(stderr, "coop-daytrans: test: this copy plays in the room %s at link tick %lld\n", EdInteriorName, (long long) NetplayLinkTick());
        std::fflush(stderr);
    }
    coop::BagSizeStep(); // coop-bags (a room has no CoopTownStep)
    coop::FishPoolsStep(); // coop-fishpools
    BodyBudgetForTest(); // coop-p1body
    GameBodyStep();      // coop-p1body
    CoopTownDoorFadeSaid(); // coop-doorfade
    g_room_shown_before = TownOf(TownBesidePlayer()).visible; // coop-housefade (R3 S11 town: the pair partner's, as the room's step shows)
    // (a star joiner: whether the room's first step after the group's state set showed her, as the group's does: PartnerApart's test line)
    if (COOP_LOCAL_FN(log) static int replay_steps = 0; NetplayStarReplaying()) {
        if (++replay_steps == 2) {
            std::fprintf(stderr, "seats: star replay: the room's first step after the group's state set showed player 2: %d (link tick %lld)\n",
                         (int) TownOf(TownBesidePlayer()).visible, (long long) NetplayLinkTick());
        }
    } else {
        replay_steps = 0;
    }
    TownOf(TownBesidePlayer()).visible = false;
    g_town_skin = false;

    TownSkinSaidStep();

    if (Enabled() && CoopWorldsPairApart() && NetplayJoins() && !NetplayLinkUp() && Chara != nullptr && Chara->frame != nullptr &&
        SaveData != nullptr && SaveData->GetDngStatus() != nullptr && !Mutated("indoor_toan")) {
        TownSkinStep();
    }
}

// coop-p2doors: the door she took into a building opening in town (the split's tick on, the link still up, and the
// town's walk, which steps her skin, not running): her copy's player opens it, so her skin stands in Toan's place, not
// Toan warped to the door (Jep's 2026-10-25 note 16). Player 1's copy stays outside and steps none of this, and the
// skin's state is this copy's own until a merge resyncs it. DC_COOP_MUTATE=door_toan (twin): Toan opens it, as before.
// DC_COOP_DEBUG: the frames each was drawn, once the door has opened (the mayor test reads it).
static int g_door_skins = 0;
COOP_LOCAL(g_door_skins, "this copy's drawing: what it drew and how (presentation)");
static int g_door_toans = 0;
COOP_LOCAL(g_door_toans, "this copy's drawing: what it drew and how (presentation)");

void CoopTownDoorOpenStep() {
    GameBodyStep(); // coop-p1body (a door's opening steps no walk)
    if (!Enabled() || !CoopWorldsPairApart() || !NetplayJoins()) {
        return;
    }

    TownOf(SkinPlayer()).visible = false; // (R3 S11 town: the skin's player's own body: its skin stands in Toan's place)
    g_town_skin = false;

    if (Chara != nullptr && Chara->frame != nullptr && pEditGround != nullptr && SaveData != nullptr && SaveData->GetDngStatus() != nullptr &&
        !Mutated("door_toan")) {
        TownSkinStep();
    }

    // coop-housefade: her skin counted only where it stood this frame. CoopTownSkinsToan is also true when her copy draws
    // nobody (coop-localfix's toan_flash), so the twin's frames, where Toan opens the door and nobody is drawn, counted as hers
    // and w-indoor-mayor~toan passed.
    CoopTownSkinsToan(); // (its identity line, as before)
    (g_town_skin && g_towns[SkinSlot()].visible ? g_door_skins : g_door_toans)++; // (R3 S2b: the skin's slot)
}

static void DoorOpenSaid() {
    if (g_door_skins + g_door_toans > 0) {
        if (CoopDebug()) {
            std::fprintf(stderr, "coop-debug: player 2's door opened with her skin %d frames, Toan %d\n", g_door_skins, g_door_toans);
            std::fflush(stderr);
        }

        g_door_skins = g_door_toans = 0;
    }
}

void CoopTownInteriorDrawn(bool skin) {
    COOP_LOCAL_FN(log) static int skins = 0;
    COOP_LOCAL_FN(log) static int toans = 0;

    ScenePropsAway();
    DoorOpenSaid(); // coop-p2doors

    if (!CoopDebug() || !CoopWorldsPairApart() || !NetplayJoins()) {
        return;
    }

    (skin ? skins : toans)++;

    if (skins + toans >= 120) {
        std::fprintf(stderr, "coop-debug: player 2 apart indoors drew her skin %d frames, Toan %d\n", skins, toans);
        skins = toans = 0;
    }
}

// The time of day's event (MainEditMode's change_time_event, then event 0x84: the camera climbs the village sign to the
// sky under "Adventure Day N - Dusk" and the town fades to its new light): from the tick the clock asks for it until
// the town walks again. Town state both copies step alike.
bool TimeOfDayEvent() {
    COOP_LOCAL_FN(draw) static bool asked = false;
    COOP_LOCAL_FN(draw) static bool running = false;

    bool was = running;

    if (change_time_event != 0) {
        asked = true;
    } else if (asked && ::GameMode == ED_MODE_EVENT) {
        running = true;
    } else if (::GameMode != ED_MODE_EVENT) {
        asked = running = false;
    }

    if (running != was) {
        std::printf("coop: time of day event %s (clock %.3f, town tick %d)\n", running ? "starts" : "ends", NowTime, g_town_warp_ticks);
    }

    return running;
}

namespace {

void OwnTownView(float (*view)[4], float *eye, bool walking) {
    TalkerFor talker(ViewTalker()); // (coop-six5 N2: this copy's own talk and event)
    // The time of day's event on player 2's copy: the same climb to the sky, from player 2's character. The event's
    // camera starts from Toan's, so player 2's screen used to jump to Toan and climb with him (Jep, 2026-10-20); now
    // its eye and view are moved by player 2's offset from Toan (below), so the shot climbs from where player 2
    // stands. Player 1's copy plays the event as retail does. Drawing only.
    // DC_COOP_MUTATE=time_event_view gives player 2 the event's camera unmoved again (twin).
    const bool time_event = TimeOfDayEvent() && !Mutated("time_event_view");

    // Player 2's camera stays player 2's in every town mode, not only walking: the mode is the town's, which player 1
    // drives, so a pause, menu, Georama, door, talk or event of player 1's used to cut player 2's screen to Toan's
    // camera (Jep, 2026-10-20). It holds still while player 1 is out of walking. DC_COOP_MUTATE=towncam_walk_only
    // keeps it to walking, as before (twin).
    if (time_event || !Mutated("towncam_walk_only")) {
        walking = true;
    }

    // coop-drawrng (root fix 5, Jep 2026-10-30): every copy's town draw, linked or not, takes its random numbers from the
    // draw stream (the torches' flicker, chimney smoke, culling), so what each copy drew never reaches the next tick. It
    // replaces coop-localfix's hold in linked frames only (Jep's 2026-10-26 Local playtest: OUT OF SYNC after a town join,
    // the host drawing from the game's rand while her catch-up replayed without drawing).
    HoldDrawRng();
    // coop-localfix (Jep's 2026-10-26 retest: "when P1 exits the house, P2 still warps to Toan"): between a merge's host state
    // landing on her copy and the merge itself (its catch-up's replay, about a second), she is drawn by nobody yet, and her
    // screen fell back to the game's camera: his Toan's, at his door. Her own camera holds where it was instead.
    // DC_COOP_MUTATE=merge_view_his (twin): his camera then, as before.
    const bool merge_window = HerCopy() && (CoopWorldsMergeStateInHere() || (CoopWorldsPairApart() && !Mutated("split_cam_his"))) && g_town_cam.ready &&
                              !Mutated("merge_view_his");

    // Its frames, once it ends: how many were drawn from her camera and how many from his (the tests read it).
    COOP_LOCAL_FN(log) static int  window_own = 0, window_his = 0;
    COOP_LOCAL_FN(log) static bool in_window = false;

    if (HerCopy() && CoopWorldsMergeStateInHere()) {
        in_window = true;
        (merge_window || CurTown().visible ? window_own : window_his)++;
    } else if (in_window) {
        in_window = false;
        std::fprintf(stderr, "coop-town: the merge's window drew %d frames from her camera, %d from his\n", window_own, window_his);
        window_own = window_his = 0;
    }

    // coop-daytrans: this copy's player watches the time of day's scene: its climb from their own camera.
    if (EdInteriorFlag == 0 && CoopDayTransView(view, eye)) {
        g_town_view.active = true;
        HoldDrawRng();
        return;
    }

    // coop-eventslots: this copy's player's own event in their parked slot (another's holds the live engine): its camera here.
    if (CoopEventSlotsView(view, eye)) { // (coop-roompickup: a room's too: its own slots alone)
        g_town_view.active = true;
        HoldDrawRng();
        return;
    }

    // coop-pt1106-batch: her own town event outdoors (Norune's fishing board): the event's camera on her copy, his own (the town's
    // MainCamera, following him on through it) on his. DC_COOP_MUTATE=roomevent_shown (twin): the event's camera on both.
    // (Any joiner's own event, and every other joiner's copy its own camera, below. It was player 2's event alone: player 3-6's put its camera on
    // the host's screen; and the host's camera was on every other copy, so on player 3's. DC_COOP_MUTATE=own_event_his_view (twin): so again.)
    if (const int reader = OwnTownEventOfFrame(); reader >= 2 && NetplayHasPlayer() && !Mutated("roomevent_shown")) { // (coop-pt1111b: its last frame too)
        if (coop::LinkPlayer().n() == reader) { // (the reader's copy: its own)
            g_room_event.view = "event";
            return;
        }
        if (coop::LinkPlayer().host() || Mutated("own_event_his_view")) {
            g_room_event.view = "his";
            g_town_view.active = true;
            HoldDrawRng();
            MainCamera.GetCameraMatrix(view);
            MainCamera.GetPos(eye);
            return;
        }
    }

    // coop-roomevent: her room event plays through the game's event camera on her copy; his copy keeps his own camera (the
    // room's, which follows Toan on through it). DC_COOP_MUTATE=roomevent_shown (twin): the event's camera on both.
    if (g_room_event.on && EdInteriorFlag != 0 && NetplayHasPlayer() && !Mutated("roomevent_shown")) {
        // coop-playfix (Jep's 2026-10-31 Local playtest: "if P2 interacts with the mayor, the camera moves over to P1 and follows
        // P1"): a talk has no camera of its own indoors (edit_in's EdTalkMode is given none, as retail's: the room's camera
        // stays on its talker, who stands), and the room's here follows Toan walking on. Her talk stays on her own camera, the
        // one her talk's window is laid out from (CoopTownHerTalkStepIn). DC_COOP_MUTATE=hertalk_room_cam (twin): the room's.
        if (coop::ActorLocalIndex() != 0 && g_talks[TalkSlotOf()].on && g_town_cam.ready && g_town_cam.camera != nullptr && !Mutated("hertalk_room_cam")) {
            g_room_event.view = "hers";
            g_town_view.active = true;
            g_town_view.own = true;
            HoldDrawRng();
            g_town_cam.camera->GetCameraMatrix(view);
            g_town_cam.camera->GetPos(eye);

            // (once a talk: the w-indoor hertalk check's line)
            if (COOP_LOCAL_FN(log) static std::int64_t said_for = -1; said_for != g_room_event.talk_tick) {
                said_for = g_room_event.talk_tick;
                std::fprintf(stderr, "coop-town: her talk drawn from her own camera, eye (%.0f %.0f %.0f), she at (%.0f %.0f)\n", eye[0], eye[1], eye[2],
                             CurTown().pos[0], CurTown().pos[2]);
                std::fflush(stderr);
            }
            return;
        }
        if (HerCopy() || g_indoor.room == nullptr || HisEventBesideHerTalk()) { // (coop-pt1108b: his event, on his screen)
            g_room_event.view = "event";
            return;
        }

        g_room_event.view = "his";
        g_town_view.active = true;
        HoldDrawRng();
        g_indoor.room->GetCameraMatrix(view);
        g_indoor.room->GetPos(eye);
        return;
    }

    // coop-scenejoin: his story scene in the room, together: her screen shows it from the game's camera (the scene's).
    if (!walking || (!CurTown().visible && !merge_window) || !NetplayHasPlayer() || Chara == nullptr || SceneHolds()) {
        return;
    }
    // coop-windmill: a finished part's scene outdoors that this copy's player came along to (its ready check): the scene's camera, as a
    // room's story scene (her own camera stays hers through any other town event of his).
    if (CoopWorldsPartSceneShown()) {
        if (COOP_LOCAL_FN(log) static int said = -1; said != EdEventInfo.event_no) {
            said = EdEventInfo.event_no;
            std::fprintf(stderr, "coop-town: player %d's screen shows the finished part's scene (town event %d) from its camera\n", coop::LinkPlayer().n(),
                         EdEventInfo.event_no);
            std::fflush(stderr);
        }
        return;
    }
    // coop-pt6mata: a story scene of the town's together (an arrival together, L3+R3's picker or a walk-in): the scene's camera on every
    // screen, retail's. DC_COOP_MUTATE=story_scene_own_cam (twin): each copy's own camera through it, still while the town is not walking, as before.
    if (CoopWorldsStorySceneShown() && !Mutated("story_scene_own_cam")) {
        return;
    }

    g_town_view.active = true;
    HoldDrawRng();

    // (coop-six5 F0b: any copy whose own body is not the resident; DC_COOP_MUTATE=town_view_partner (twin): player 2's alone, as before)
    if (Mutated("town_view_partner") ? coop::LinkPlayer() != coop::PlayerNum{2} : !coop::PresentsOwnBody()) {
        return;
    }

    // coop-town: at her own Georama, its camera.
    if (CoopP2DrawCamera(view, eye)) {
        return;
    }

    // coop-townlook: its first-person look: from its eye, as retail's ViewCamera (EdEyeCamera, given its angles)
    if (CurTown().view != 0 && EdInteriorFlag == 0 && CurTown().body != nullptr && !time_event) {
        if (g_town_cam.eye == nullptr) {
            g_town_cam.eye = new CCameraFollow(60.0f, 20.0f, 0.0f, 4.0f);
        }
        const float his_h = EdAGetViewAngleH(), his_v = EdAGetViewAngleV(); // (retail's globals are player 1's: back after)

        EdASetViewAngle(CurTown().view_h, CurTown().view_v);
        EdEyeCamera(g_town_cam.eye, CurTown().body);
        EdASetViewAngle(his_h, his_v);
        g_town_cam.eye->GetCameraMatrix(view);
        g_town_cam.eye->GetPos(eye);
        g_town_view.own = true;
        std::copy(eye, eye + 3, g_town_view.eye);
        g_town_view.over = eye[1] - CurTown().pos[1];
        return;
    }

    // Player 2's own camera
    if (g_town_cam.ready && !time_event) {
        sceVu0FVECTOR look;

        g_town_cam.camera->GetCameraMatrix(view);
        g_town_cam.camera->GetPos(eye);
        g_town_cam.camera->GetRef(look);
        g_town_view.own = true;
        std::copy(eye, eye + 3, g_town_view.eye);
        g_town_view.over = eye[1] - CurTown().pos[1];

        static const bool debug = TestEnv("DC_COOP_DEBUG") != nullptr;
        COOP_LOCAL_FN(log) static int        wait = 0;

        if (debug && --wait <= 0) {
            wait = 60;
            std::printf("coop-debug: town view of player %d's copy eye (%.0f %.0f %.0f) look (%.0f %.0f), p%d (%.0f %.0f)\n", coop::LinkPlayer().n(), eye[0],
                        eye[1], eye[2], look[0], look[2], coop::LinkPlayer().n(), CurTown().pos[0], CurTown().pos[2]);
        }

        return;
    }

    sceVu0FVECTOR toan;
    sceVu0FVECTOR offset;
    sceVu0FVECTOR turned;

    Chara->GetPosition(toan);
    offset[0] = CurTown().pos[0] - toan[0];
    offset[1] = CurTown().pos[1] - toan[1];
    offset[2] = CurTown().pos[2] - toan[2];
    offset[3] = 0.0f;

    // The eye moves by the offset; the view, which takes world to camera, moves the world back by it.
    sceVu0ApplyMatrix(turned, view, offset);

    for (int axis = 0; axis < 3; axis++) {
        eye[axis] += offset[axis];
        view[3][axis] -= turned[axis];
    }

    static const bool debug = TestEnv("DC_COOP_DEBUG") != nullptr;
    COOP_LOCAL_FN(log) static int        wait = 0;

    if (debug && --wait <= 0) {
        wait = 60;
        std::printf("coop-debug: town view of player %d's copy eye (%.0f %.0f %.0f) look (-), p%d (%.0f %.0f), moved by (%.0f %.0f) up %.2f\n", TestJoinerPlayer(), eye[0],
                    eye[1], eye[2], TestJoinerPlayer(), CurTown().pos[0], CurTown().pos[2], offset[0], offset[2], -view[1][2]);
    }
}

} // namespace

// coop-soundpt (Jep's playtest, 2026-10-30: "P2 hear's from P1s perspective in town ... p2 walking away from me and p2 hearing
// themselves walk away"): the town's placed sounds (the parts' rivers, fires and doors, EdSetSoundSrcVol; the footsteps)
// listen from the game's camera, player 1's. On player 2's copy, walking with her own camera, they listen from hers.
// Sound only: what each copy hears changes nothing either steps.
void CoopTownListener(float *eye, float *dir) {
    coop::BodyScope own(coop::OwnSlot() > 0 ? coop::OwnSlot() : TownSlotOf(TownBesidePlayer())); // (coop-six5 F0b: this copy's own body's camera; R3 S11 town: player 1's copy, the pair partner's)
    if (!coop::PresentsOwnBody() || !g_town_cam.ready || g_town_cam.camera == nullptr || !coop::TownPartnerShown(nullptr, nullptr)) {
        return;
    }

    g_town_cam.camera->GetPos(eye);
    g_town_cam.camera->GetDir(dir);

    static const bool debug = TestEnv("DC_COOP_DEBUG") != nullptr;
    COOP_LOCAL_FN(log) static int        wait = 0;

    if (debug && --wait <= 0) {
        wait = 60;
        std::printf("coop-audio: town listener of player 2's copy at (%.0f %.0f), p2 (%.0f %.0f)\n", eye[0], eye[2], CurTown().pos[0], CurTown().pos[2]);
    }
}

// coop-pt1108 (Jep's 11-08 playtest: "when P1 enters Georama mode, P2's listener stays frozen: she hears her steps walking away"): the town's walk alone sets the listener
// (EdSetSoundSrcVol), and his Georama stops that step on every copy. Her copy sets it from her camera each town tick, whatever his mode, while she walks there.
// Sound only.
void CoopAudioListenerAgain(); // (coop_audio.cpp)

void CoopTownListenerTick() {
    CoopAudioListenerAgain(); // (its one gate is CoopTownListener's: her camera on her copy, his listener as it was on his)
}

// DC_COOP_DEBUG on player 2's copy: at each change of the town's mode (and once a second), whose camera the town is
// drawn from: "own" (player 2's), "moved" (Toan's moved by player 2's offset: the time of day's event) or "toan", with
// how far the drawn eye is from Toan's.
namespace {
int g_frame_town_mode = -1; // the town's own mode of the frame being drawn (CoopTownView, before any swap)
COOP_LOCAL(g_frame_town_mode, "this copy's drawing: what it drew and how (presentation)");
}

void CoopTownView(float (*view)[4], float *eye, bool walking) {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: outside its own view's scope, the pair partner's body, as drawn)
    sceVu0FVECTOR toan_eye = {eye[0], eye[1], eye[2], 1.0f};

    g_frame_town_mode = ::GameMode;
    g_town_view.own = false;

    unsigned source = 0; // coop-townlook: what the view is drawn from (CoopSceneViewCut: a change is a switch)
    {
        coop::BodyScope own(coop::OwnSlot() > 0 && !Mutated("town_view_partner") ? coop::OwnSlot() : TownSlotOf(TownBesidePlayer())); // (R3 S11 town: else the pair partner's) // (coop-six5 F0b: the view of this copy's own body)
        OwnTownView(view, eye, walking);
        // (the town's or room's mode: a talk, an event, a door; player 1's look; this copy's own camera or the game's; its own look and talk)
        source = (unsigned) (EdInteriorFlag != 0 ? 0x100 | g_indoor.mode : ::GameMode) | (EdCheckViewMode() != 0 ? 0x1000u : 0u) | (g_town_view.own ? 0x2000u : 0u) |
                 (CurTown().view != 0 ? 0x4000u : 0u) |
                 (coop::OwnPlayer().has() && CoopTalkOn(coop::OwnPlayer().get().slot()) ? 0x8000u : 0u); // (this copy's own player's talk, player 1's too)
    }
    // coop-closetcam: a town's or room's scene drawn from its event camera (CoopEventSlotsView names a parked one's): its cuts are clean ones
    if (const CCamera *scene = EdEventInfo.camera; scene != nullptr && (EdInteriorFlag != 0 ? g_indoor.mode == 4 : ::GameMode == ED_MODE_EVENT) &&
                                                   std::hypot(scene->pos[0] - eye[0], scene->pos[1] - eye[1], scene->pos[2] - eye[2]) < 0.1f) {
        CoopSceneCamera(scene);
    }
    const float look[3] = {view[0][2], view[1][2], view[2][2]};
    CoopSceneViewCut(eye, look, source);
    // coop-pt1111i test hook (DC_COOP_TEST_EYETRACE=1; Jep's 11-11 playtest item 16, P2's side: "a jump"): every drawn town frame on every
    // copy, its drawn eye and look, the town's mode, which camera the game draws through, and her talk's and the merge's state.
    if (static const bool trace = TestEnvOn("DC_COOP_TEST_EYETRACE"); trace) {
        COOP_LOCAL_FN(log) static long long frame_no = 0;
        sceVu0FVECTOR    toan = {};

        if (Chara != nullptr) {
            Chara->GetPosition(toan);
        }
        // (coop-housecam2: and the game's player's place, and retail's camera spot out of the last door taken, fix_camera_pos)
        std::fprintf(stderr, "eyetrace: p%d f%lld lt%lld apart %d mode %d now %s eye (%.1f %.1f %.1f) fwd (%.2f %.2f %.2f) hertalk %d defer %d skin %d own %d toan (%.1f %.1f %.1f) door (%.1f %.1f %.1f)\n",
                     coop::LinkPlayer().n(), frame_no++, (long long) NetplayLinkTick(), CoopWorldsPairApart() ? 1 : 0, (int) ::GameMode,
                     NowCamera == (CCamera *) &MainCamera ? "main" : NowCamera == (CCamera *) &TalkCamera ? "talk" : "other", eye[0], eye[1], eye[2], view[0][2],
                     view[1][2], view[2][2], g_room_events[Mutated("town_reads_slot1") ? coop::PlayerSlot(2) : ViewTalker() - 1].on ? 1 : 0, CoopTownSwapDeferred() ? 1 : 0, g_town_skin ? 1 : 0,
                     g_town_view.own ? 1 : 0, // (hertalk, R3 S11 town: the room event of the talker this screen shows)
                     toan[0], toan[1], toan[2], fix_camera_pos[0], fix_camera_pos[1], fix_camera_pos[2]);
    }
    // coop-pt1111b (item 4, DC_COOP_DEBUG): on a copy whose player is not the reader of the own town event running, the most its
    // drawn eye moved in one frame through that event and the 10 frames after it (a frame drawn from the reader's event camera
    // shows as a jump there and back), said once it is over (x-town-sign's line).
    if (static const bool debug = CoopDebug(); debug && NetplayHasPlayer()) {
        // (a frame's spike: the lesser of its eye's distances to the frame before and the one after, when those two lie near each other: out and back in one frame;
        // a camera's cut, which stays, is no spike)
        COOP_LOCAL_FN(log) static int           watched = 0, after = 0, have = 0;
        COOP_LOCAL_FN(log) static float         most = 0.0f;
        COOP_LOCAL_FN(log) static std::int64_t  most_at = -1;
        COOP_LOCAL_FN(log) static sceVu0FVECTOR before = {}, last = {};
        const int            reader = OwnTownEventOfFrame();
        const bool           others = reader != 0 && reader != coop::LinkPlayer().n();
        auto                 apart = [](const float *a, const float *b) { return std::hypot(std::hypot(a[0] - b[0], a[1] - b[1]), a[2] - b[2]); };

        if (others || after > 0) {
            if (others) {
                watched = reader;
                after = 10;
            }
            if (have >= 2) {
                // (out and back: the frames on either side near each other; a fast move one way is no spike)
                const float out = std::min(apart(last, before), apart(last, eye));
                const float spike = apart(before, eye) < 0.5f * out ? out : 0.0f;

                if (spike > most) {
                    most = spike;
                    most_at = NetplayLinkTick() - 1;
                }
            }
            std::copy(last, last + 3, before);
            std::copy(eye, eye + 3, last);
            have++;
            if (!others && --after == 0) {
                std::fprintf(stderr, "coop-town: p%d's drawn eye through player %d's own town event and 10 frames after: at most %.1f out and back in one frame (link tick %lld)\n",
                             coop::LinkPlayer().n(), watched, most, (long long) most_at);
                most = 0.0f;
                most_at = -1;
                have = 0;
            }
        }
    }
    // coop-pt1111g (Jep's 11-11 playtest, item 16: "P2 in a dialogue; P1 enters and exits -> P1's camera warps to P2 for one frame, and P2's
    // screen also glitches briefly"; DC_COOP_DEBUG): on every copy, over its last 60 town frames before the pair is together again after being
    // apart (a merge in town) and the 60 after it: the most its drawn eye went out and came back in one frame (a frame from someone else's
    // camera), the farthest it stood from the copy's own player (Toan on player 1's copy, her on the others'; a camera left at someone else and
    // sliding back), and the most it moved in one frame (a cut, retail's at a talk's end too), said once it is over (x-talk-door -Back's line);
    // and each frame of those whose eye moved 40 or more. A walking camera moves a few units a frame and stands some 30 to 90 from its player.
    // coop-talkdoor: "before" is the frames apart: the window starts at the split (it held the frames before it, the state load's camera walk
    // to the talk spot when the stay apart was short: 475 from Toan 3 ticks after the load read as the merge's), and a copy apart counts its
    // frames by its role (apart the link is down and no local player is set: those frames were skipped, and the ring kept the ones before the split).
    if (static const bool debug = CoopDebug(); debug && NetplayConfigured()) {
        struct EyeFrame {
            float        move, spike, off;
            std::int64_t tick;
        };
        COOP_LOCAL_FN(log) static EyeFrame      ring[60] = {};
        COOP_LOCAL_FN(log) static EyeFrame      most = {}, back = {}, far = {};
        COOP_LOCAL_FN(log) static int           ring_n = 0, left = 0, have = 0;
        COOP_LOCAL_FN(log) static bool          apart_was = false;
        COOP_LOCAL_FN(log) static std::int64_t  from = -1;
        COOP_LOCAL_FN(log) static sceVu0FVECTOR before = {}, last = {};
        const bool           apart_now = CoopWorldsPairApart();
        auto                 dist = [](const float *a, const float *b) { return std::hypot(std::hypot(a[0] - b[0], a[1] - b[1]), a[2] - b[2]); };
        auto                 summed = []() {
            for (int k = 0; k < std::min(ring_n, 60); k++) {
                most = ring[k].move > most.move ? ring[k] : most;
                back = ring[k].spike > back.spike ? ring[k] : back;
                far = ring[k].off > far.off ? ring[k] : far;
            }
            ring_n = 0;
        };

        if (EdInteriorFlag != 0 || Chara == nullptr) {
            have = 0;
            ring_n = 0;
        } else {
            sceVu0FVECTOR own;

            // (her copy: Toan's body while it walks as her apart, her skin on it; her partner's place otherwise, the merge's state set's too)
            if (!NetplayJoins() || g_town_skin) { // (coop-cand1111fix: the copy whose own player is the game's Toan, by its role: apart the link is down and no local player is set)
                Chara->GetPosition(own);
            } else {
                std::copy(CurTown().pos, CurTown().pos + 3, own);
            }
            EyeFrame frame = {have >= 1 ? dist(last, eye) : 0.0f, 0.0f, std::hypot(eye[0] - own[0], eye[2] - own[2]), NetplayLinkTick()};

            if (have >= 2) { // (the frame before this one: out and back, the frames on either side near each other)
                const float out = std::min(dist(last, before), dist(last, eye));

                frame.spike = dist(before, eye) < 0.5f * out ? out : 0.0f;
            }
            std::copy(last, last + 3, before);
            std::copy(eye, eye + 3, last);
            have++;
            if (!apart_was && apart_now) {
                ring_n = 0; // (the split: the frames before the merge are the ones apart)
            }
            if (apart_was && !apart_now) {
                left = 61;
                from = NetplayLinkTick();
                most = back = far = EyeFrame{};
                summed(); // (the 60 before it)
            }
            if (left > 0 && frame.move >= 40.0f) {
                std::fprintf(stderr, "coop-town: p%d's drawn eye moved %.1f in one frame at link tick %lld (%d frames from the merge): eye (%.0f %.0f %.0f), %.0f from its own player\n",
                             coop::LinkPlayer().n(), frame.move, (long long) frame.tick, 61 - left, eye[0], eye[1], eye[2], frame.off);
            }
            ring[ring_n++ % 60] = frame;
            if (left > 0 && --left == 0) {
                summed(); // (and the 60 after it)
                std::fprintf(stderr, "coop-town: p%d's drawn eye through the merge in town (link tick %lld): at most %.1f out and back in one frame (link tick %lld), at most %.0f from its own player (link tick %lld), at most %.1f in one frame (link tick %lld)\n",
                             coop::LinkPlayer().n(), (long long) from, back.spike, (long long) back.tick, far.off, (long long) far.tick, most.move, (long long) most.tick);
            }
        }
        apart_was = apart_now;
    }
    // coop-pt1111i (Jep's 11-11 playtest item 16, P2's side: "a jump"; DC_COOP_DEBUG): on a copy apart in a town, once the game's own talk there ends
    // (the town walks again after it: a talk that went on as this copy's own at the split), the most its drawn eye moved and its view turned in one
    // frame over the 60 frames after (fewer when the town leaves walking first: another talk), said once they are over (x-talk-door -EndCam's line).
    // Retail's end of a talk cuts once to the walking camera where it stood (the first frame, said apart); after that it walks.
    if (static const bool debug = CoopDebug(); debug && NetplayConfigured()) {
        COOP_LOCAL_FN(log) static int           left = 0, mode_was = -1;
        COOP_LOCAL_FN(log) static float         most = 0.0f, turned = 0.0f, cut = 0.0f, cut_turn = 0.0f, fwd_last[3] = {};
        COOP_LOCAL_FN(log) static sceVu0FVECTOR last = {};
        const float          fwd[3] = {view[0][2], view[1][2], view[2][2]};
        const float          move = std::hypot(std::hypot(eye[0] - last[0], eye[1] - last[1]), eye[2] - last[2]);
        const float          turn = std::acos(std::clamp(fwd[0] * fwd_last[0] + fwd[1] * fwd_last[1] + fwd[2] * fwd_last[2], -1.0f, 1.0f)) * 57.29578f;

        if (EdInteriorFlag == 0 && CoopWorldsPairApart() && mode_was == ED_MODE_TALK && ::GameMode == ED_MODE_WALK) {
            left = 61;
            most = turned = 0.0f;
            cut = move;
            cut_turn = turn;
        } else if (left > 0) {
            const bool walks = ::GameMode == ED_MODE_WALK;

            if (walks) {
                most = std::max(most, move);
                turned = std::max(turned, turn);
            }
            if (--left == 0 || !walks) {
                std::fprintf(stderr, "coop-town: p%d's drawn eye as its talk ended apart: the cut %.1f (%.1f degrees), then at most %.1f in one frame, its view at most %.1f degrees (%d frames)\n",
                             coop::OwnPlayer().n(), cut, cut_turn, most, turned, walks ? 60 : 60 - left);
                left = 0;
            }
        }
        mode_was = EdInteriorFlag == 0 ? (int) ::GameMode : -1;
        std::copy(eye, eye + 3, last);
        std::copy(fwd, fwd + 3, fwd_last);
    }
    // (coop-pt1109e: what this copy drew from, for the debug line: the two copies of a scene alike)
    g_drawn_eye[0] = eye[0];
    g_drawn_eye[1] = eye[1];
    g_drawn_eye[2] = eye[2];
    g_drawn_ref[0] = view[0][2];
    g_drawn_ref[1] = view[1][2];
    g_drawn_ref[2] = view[2][2];

    // coop-localfix: on player 2's copy, for the 120 frames after the pair goes apart in a town, the most her drawn eye moved
    // in one frame (a swing to his door and back shows as a jump; the tests read it).
    {
        COOP_LOCAL_FN(log) static bool          apart_was = false;
        COOP_LOCAL_FN(log) static int           frames = -1;
        COOP_LOCAL_FN(log) static float         most = 0.0f;
        COOP_LOCAL_FN(log) static sceVu0FVECTOR last = {};
        // And how far her view turned in one frame (degrees), over the 90 frames before the split (his door opening) and
        // the 120 after (Jep's 2026-10-26 retests: "P2's camera still looks towards the house for a split second").
        COOP_LOCAL_FN(log) static float         turns[90] = {};
        COOP_LOCAL_FN(log) static int           turn_at = 0;
        COOP_LOCAL_FN(log) static float         turn_before = 0.0f, turn_after = 0.0f;
        COOP_LOCAL_FN(log) static float         forward_last[3] = {};
        const bool           apart = NetplayJoins() && CoopWorldsPairApart();
        const float          forward[3] = {view[0][2], view[1][2], view[2][2]};
        const float          dot = forward[0] * forward_last[0] + forward[1] * forward_last[1] + forward[2] * forward_last[2];
        const float          turn = std::acos(std::clamp(dot, -1.0f, 1.0f)) * 57.29578f;

        std::copy(forward, forward + 3, forward_last);
        turns[turn_at++ % 90] = turn;

        // coop-camjerk2 (DC_COOP_TEST_CAMTRACE): her drawn view each frame from 30 before the split to 120 after it, with
        // the camera it came from (hers or the game's) and where she and Toan stand.
        static const bool split_trace = TestEnv("DC_COOP_TEST_CAMTRACE") != nullptr;

        // (coop-doorflash: the split's own frame too, apart frame 0: it went untraced, and it was the one drawn from his camera)
        if (split_trace && NetplayJoins() && (frames >= 0 || !apart || !apart_was) && Chara != nullptr) {
            sceVu0FVECTOR toan;
            sceVu0FVECTOR game;

            Chara->GetPosition(toan);
            MainCamera.GetPos(game);
            const CCameraFollow *hers = g_town_cam.camera != nullptr ? g_town_cam.camera : &MainCamera;

            std::fprintf(stderr, "coop-splittrace: %s frame %d eye (%.1f %.1f %.1f) fwd (%.3f %.3f %.3f) turn %.2f own %d ready %d game eye (%.1f %.1f %.1f) her (%.1f %.1f %.1f) toan (%.1f %.1f %.1f) mode %d game dist %.1f h %.1f angle %.2f hers dist %.1f h %.1f angle %.2f\n",
                         apart ? "apart" : "together", apart ? frames + 1 : 0, eye[0], eye[1], eye[2], forward[0], forward[1], forward[2], turn,
                         (int) g_town_view.own, (int) g_town_cam.ready, game[0], game[1], game[2], CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], toan[0],
                         toan[1], toan[2], (int) ::GameMode, MainCamera.distance, MainCamera.height, MainCamera.angle, hers->distance, hers->height,
                         hers->angle);
        }

        if (apart && !apart_was) {
            frames = 0;
            most = 0.0f;
            turn_before = *std::max_element(turns, turns + 90);
            turn_after = 0.0f;
        } else if (frames >= 0 && ++frames <= 120) {
            const float dx = eye[0] - last[0], dy = eye[1] - last[1], dz = eye[2] - last[2];

            most = std::max(most, std::sqrt(dx * dx + dy * dy + dz * dz));
            turn_after = std::max(turn_after, turn);
            if (frames == 120) {
                // (stderr: the test stops the copies soon after, and a stopped copy may never flush stdout: "no split line")
                std::fprintf(stderr, "coop-town: after the split her eye moved at most %.1f in a frame\n", most);
                std::fprintf(stderr, "coop-town: around the split her view turned at most %.1f degrees in a frame (%.1f before it, %.1f after)\n",
                             std::max(turn_before, turn_after), turn_before, turn_after);
                std::fflush(stderr);
                frames = -1;
            }
        }
        apart_was = apart;
        std::copy(eye, eye + 3, last);
    }

    // coop-doorcam (Jep's rc1 playtest: P1 went into the mayor's house, "P2's camera spun toward the house"): on every copy whose own
    // player stayed in the town's outside at a split (either player, any number of them), its drawn view over the 120 frames after:
    // the most it turned in one frame and the most it came to look away from where it looked at the split (degrees), and the most
    // its eye moved in a frame. Another player's door is no turn of this one's camera (t-doorcam reads it).
    {
        COOP_LOCAL_FN(log) static bool  stayed_was = false;
        COOP_LOCAL_FN(log) static int   frames = -1;
        COOP_LOCAL_FN(log) static float most = 0.0f, away = 0.0f, moved = 0.0f;
        COOP_LOCAL_FN(log) static float first[3] = {}, prior[3] = {}, eye_was[3] = {};
        const bool   stayed = CoopWorldsStayedHere() && EdInteriorFlag == 0;
        const float  forward[3] = {view[0][2], view[1][2], view[2][2]};
        const auto   degrees = [](const float *a, const float *b) {
            return std::acos(std::clamp(a[0] * b[0] + a[1] * b[1] + a[2] * b[2], -1.0f, 1.0f)) * 57.29578f;
        };

        if (stayed && !stayed_was) {
            frames = 0;
            most = away = moved = 0.0f;
            std::copy(forward, forward + 3, first);
        } else if (frames >= 0 && stayed && ++frames <= 120) {
            most = std::max(most, degrees(prior, forward));
            away = std::max(away, degrees(first, forward));
            moved = std::max(moved, std::hypot(std::hypot(eye[0] - eye_was[0], eye[1] - eye_was[1]), eye[2] - eye_was[2]));
            if (frames == 120) {
                std::fprintf(stderr, "coop-town: p%d stayed outside at the split: over 120 frames its view turned at most %.1f degrees in a frame, "
                                     "%.1f from where it looked, its eye at most %.1f in a frame\n",
                             coop::OwnPlayer().n(), most, away, moved); // (the role: apart the local player reads 0)
                std::fflush(stderr);
                frames = -1;
            }
        } else if (!stayed) {
            frames = -1;
        }
        stayed_was = stayed;
        std::copy(forward, forward + 3, prior);
        std::copy(eye, eye + 3, eye_was);
    }

    // coop-herswing: on every copy, once player 2's Circle swing begins (both copies step her camera), this copy's drawn view over the
    // 120 frames after: the most it turned in one frame and from where it looked (degrees). Hers turns round behind her on her copy;
    // every other copy's screen is its own player's and stays (t-doorcam -Case p2swing reads it).
    {
        COOP_LOCAL_FN(log) static int   frames = -1;
        COOP_LOCAL_FN(log) static float most = 0.0f, away = 0.0f;
        COOP_LOCAL_FN(log) static float first[3] = {}, prior[3] = {};
        const float  forward[3] = {view[0][2], view[1][2], view[2][2]};
        const auto   degrees = [](const float *a, const float *b) {
            return std::acos(std::clamp(a[0] * b[0] + a[1] * b[1] + a[2] * b[2], -1.0f, 1.0f)) * 57.29578f;
        };

        if (g_herswing_began) {
            g_herswing_began = false;
            frames = 0;
            most = away = 0.0f;
            std::copy(prior, prior + 3, first); // (the frame before the swing's first step)
        }
        if (frames >= 0 && ++frames <= 120) {
            most = std::max(most, degrees(prior, forward));
            away = std::max(away, degrees(first, forward));
            if (frames == 120) {
                std::fprintf(stderr, "coop-town: p%d's view over 120 frames from player 2's camera swing: at most %.1f degrees in a frame, %.1f from where it looked\n",
                             coop::OwnPlayer().n(), most, away);
                std::fflush(stderr);
                frames = -1;
            }
        }
        std::copy(forward, forward + 3, prior);
    }

    // coop-houseenter (DC_COOP_DEBUG; Jep, 2026-10-27: P1 came into the house where she was: her screen went black a few
    // seconds, then she was invisible; and "the camera jump was when P1 entered the house"): from the frame the other copy
    // is heard where this one is (apart) to its merge, and the 120 frames after it, on each copy: the frames she was not
    // drawn in, the longest wait between two frames drawn, and how far the drawn eye moved in one frame (the tests read it).
    if (CoopDebug() && NetplayConfigured()) {
        COOP_LOCAL_FN(log) static int                                   phase = 0; // 1 before the merge, 2 after it
        COOP_LOCAL_FN(log) static int                                   frames = 0, hidden = 0, after = 0, after_hidden = 0;
        COOP_LOCAL_FN(log) static float                                 most = 0.0f;
        COOP_LOCAL_FN(log) static sceVu0FVECTOR                         last = {};
        COOP_LOCAL_FN(log) static std::chrono::steady_clock::time_point drawn_at{};
        COOP_LOCAL_FN(log) static long long                             gap = 0;
        COOP_LOCAL_FN(log) static NetplayCostTotals                     costs_last{}; // coop-ws5left
        const auto                                   now = std::chrono::steady_clock::now();
        // (coop-scenejoin: a story scene holds and hides her by design, and its camera is the scene's: those frames count as drawn and still)
        const bool scene = SceneHolds();
        const bool shown = (CurTown().visible && CurTown().body != nullptr && BodyIndoors() == (EdInteriorFlag != 0) && !HidesPartner(TownBesidePlayer())) || scene;

        // coop-camjerk (Jep, 2026-10-27: "P2's camera still jerks when P1 enters the mayor's house"): and how far her view
        // turned in one frame (degrees), from his arrival to 600 frames after the merge (the eye alone missed a turn on the spot).
        COOP_LOCAL_FN(log) static float  turn_most = 0.0f, turn_most_before = 0.0f;
        COOP_LOCAL_FN(log) static int    turn_frame = -1, turn_frames = 0;
        COOP_LOCAL_FN(log) static float  fwd_last[3] = {};
        const float   fwd[3] = {view[0][2], view[1][2], view[2][2]};
        const float   fdot = fwd[0] * fwd_last[0] + fwd[1] * fwd_last[1] + fwd[2] * fwd_last[2];
        const float   turned = scene ? 0.0f : std::acos(std::clamp(fdot, -1.0f, 1.0f)) * 57.29578f;
        static const bool trace = TestEnv("DC_COOP_TEST_CAMTRACE") != nullptr;

        std::copy(fwd, fwd + 3, fwd_last);
        if (phase == 0 && CoopWorldsPairApart() && (CoopWorldsPeerHere() || NetplayStayerMerge())) {
            phase = 1;
            frames = hidden = after = after_hidden = 0;
            most = 0.0f;
            gap = 0;
            turn_most = turn_most_before = 0.0f;
            turn_frame = -1;
            turn_frames = 0;
        } else if (phase != 0) {
            const float dx = eye[0] - last[0], dy = eye[1] - last[1], dz = eye[2] - last[2];

            most = scene ? most : std::max(most, std::sqrt(dx * dx + dy * dy + dz * dz));
            const long long waited = (long long) std::chrono::duration_cast<std::chrono::milliseconds>(now - drawn_at).count();

            // coop-ws5left: and where it went (NetplayCosts since the frame before), from 150 ms (the unloaded merge frame's 180-240)
            const NetplayCostTotals costs = NetplayCosts();
            const std::string       parts = NetplayTickPartsSay(); // coop-small1b: and inside the netplay tick

            if (waited >= 150) { // coop-lockgap: where a long wait falls (the [t] stamp of the catch-up lines)
                const double tick = costs.tick_ms - costs_last.tick_ms, wait = costs.wait_ms - costs_last.wait_ms, take = costs.take_ms - costs_last.take_ms,
                             host = costs.catch_ms - costs_last.catch_ms, send = costs.send_ms - costs_last.send_ms;

                std::fprintf(stderr, "coop-town: a %lld ms wait between frames around the merge (phase %d) [t %lld]: netplay tick %.0f ms (pads %.0f, "
                                     "catch-up host %.0f, sends %.0f), take %.0f, the rest %.0f; inside: %s\n",
                             waited, phase, (long long) (std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 10000000),
                             tick, wait, host, send, take, (double) waited - tick - take, parts.c_str());
            }
            costs_last = costs;
            gap = std::max(gap, waited);
        }
        if (phase != 0 || turn_frames > 0) {
            const int at = phase == 1 ? -frames : (phase == 2 ? after : 120 + (480 - turn_frames));

            if (phase == 1) {
                turn_most_before = std::max(turn_most_before, turned);
            } else if (turned > turn_most) {
                turn_most = turned;
                turn_frame = at;
            }
            if (trace && NetplayJoins()) {
                std::fprintf(stderr, "coop-camtrace: %s %d eye (%.1f %.1f %.1f) fwd (%.3f %.3f %.3f) turn %.2f tick %lld\n", phase == 1 ? "before" : "after", at,
                             eye[0], eye[1], eye[2], fwd[0], fwd[1], fwd[2], turned, (long long) NetplayLinkTick());
            }
            if (phase == 0 && --turn_frames == 0 && NetplayJoins()) {
                std::fprintf(stderr, "coop-town: around the merge her view turned at most %.1f degrees in a frame before it, %.1f in the 600 after "
                                     "(at frame %d after it)\n",
                             turn_most_before, turn_most, turn_frame);
            }
        }
        if (phase == 1 && !CoopWorldsPairApart()) {
            phase = 2;
        }
        if (phase == 1) {
            frames++;
            hidden += shown ? 0 : 1;
        } else if (phase == 2) {
            after_hidden += shown ? 0 : 1;
            if (++after == 120) {
                std::printf("coop-town: around the merge (player %d's copy, %s): before it %d frames, her hidden in %d; after it %d frames, her hidden in "
                            "%d; longest wait between frames %lld ms; the eye moved at most %.1f in a frame\n",
                            coop::OwnPlayer().n(), EdInteriorFlag != 0 ? "a building" : "a town", frames, hidden, after, after_hidden, gap, most);
                std::fflush(stdout);
                phase = 0;
                turn_frames = 480;
            }
        }
        drawn_at = now;
        std::copy(eye, eye + 3, last);
    }

    static const bool debug = CoopDebug();
    COOP_LOCAL_FN(log) static int        mode_was = -1;
    COOP_LOCAL_FN(log) static int        wait = 0;

    // (copy B's log: the joiner's copy, any seat; B seat runs, G3: it was player 2's copy by number)
    if (!debug || !coop::LinkPlayer().joiner() || !CurTown().visible || (::GameMode == mode_was && --wait > 0)) {
        return;
    }

    mode_was = ::GameMode;
    wait = 60;

    float dx = eye[0] - toan_eye[0], dy = eye[1] - toan_eye[1], dz = eye[2] - toan_eye[2];
    float apart = std::sqrt(dx * dx + dy * dy + dz * dz);
    const char *whose = apart < 1.0f ? "toan" : TimeOfDayEvent() ? "moved" : "own";

    std::printf("coop-debug: p%d town camera mode %d %s, eye %.0f from Toan's, p%d (%.0f %.0f)\n", TestJoinerPlayer(), ::GameMode, whose, apart, TestJoinerPlayer(), CurTown().pos[0],
                CurTown().pos[2]);
}

// The sky goes round the eye it is drawn for (EdDrawSky puts the dome, sun and clouds at its camera's eye): on her copy
// drawn from her own camera, around hers. Drawn around the town's NowCamera it followed player 1's edit camera while he
// built, and her sky swung with his cursor (Jep's playtest, 2026-10-25, note 7). Drawing only.
CCamera *CoopTownSkyCamera(CCamera *camera) {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: the pair partner's camera)
    CCamera *sky = camera;

    if (HerCopy() && g_town_view.active && g_town_view.own && g_town_cam.camera != nullptr) {
        sky = g_town_cam.camera;
    }

    // DC_COOP_DEBUG: once a second on her copy, where the sky was drawn, her eye and the town's own mode.
    static const bool debug = CoopDebug();
    COOP_LOCAL_FN(log) static int        wait = 0;

    if (debug && coop::LinkPlayer().joiner() && sky != nullptr && --wait <= 0) { // (coop-onepath S6: any joiner's copy)
        sceVu0FVECTOR at;

        wait = 60;
        sky->GetPos(at);
        std::printf("coop-town: p2 sky drawn at (%.1f %.1f %.1f), her eye (%.1f %.1f %.1f), town mode %d\n", at[0], at[1], at[2], g_town_view.eye[0],
                    g_town_view.eye[1], g_town_view.eye[2], g_frame_town_mode);
    }

    return sky;
}

// coop-lampglow (Jep's 11-20 split-screen playtest, Norune at night: "if Toan turns his camera right or too far left, the
// light effect around the lamp is removed as the camera turns", on player 2's screen): retail's fire (CFireOmni::DrawFire:
// the town's and rooms' lamps, torches and candles) draws its halo at the depth of a point brought 15 toward the eye of
// the camera it is handed (that camera's eye - ref), so the wall the lamp hangs on does not hide it. The town and the
// rooms hand it the game's camera (NowCamera, EdIn_NowCamera), while this copy's frame may be drawn from another view
// (CoopTownView: her own camera on her copy): her halos were brought toward his eye and sank into their walls as his
// camera turned from hers. While this copy draws its own view, the halo is brought toward that view's eye (back: the
// unit vector from the look toward the eye, as retail's eye - ref normalized). Drawing only (no state is written).
// DC_COOP_MUTATE=lampglow_his_camera (twin): the game's camera, as before.
bool CoopTownFireBack(float *back) {
    if (!g_town_view.active || Mutated("lampglow_his_camera")) {
        return false;
    }

    // g_drawn_ref is the drawn view's third row: the unit direction it looks along (CCamera::GetCameraMatrix).
    back[0] = -g_drawn_ref[0];
    back[1] = -g_drawn_ref[1];
    back[2] = -g_drawn_ref[2];
    return true;
}

// coop-areaclip (following coop-lampglow): retail's EditAreaClip picks the town areas (and Matataki's sphere of parts) a frame draws.
// Its frustum test reads the view drawn (MGClipBox: this copy's own), but its choice reads the camera it is handed: Matataki draws
// only the one of its areas 0 and 2 nearer that camera's look point and only the parts within 1200 of its eye; Queens draws the
// area nearest the look point and any within 600 of it. The town's draw handed it the game's camera (NowCamera, player 1's), so
// on her copy, drawn from her own camera, her areas went with his: away from him, the ground and buildings around her were not
// drawn. Norune and Brownboo choose nothing by the camera (only a 20000 reach). The draw now clips from the camera this copy draws
// from (her own on her copy: CoopTownSkyCamera), and puts the game camera's clip back after the frame (the Georama's step reads
// area_visible: its cursor's ground), so only what is drawn changes. DC_COOP_MUTATE=areaclip_his_camera (twin): as before.
void CoopTownOwnAt(float *at); // (below)

namespace {
CCamera *g_area_clip_back = nullptr; // the game's camera to clip back from after the frame (nullptr: nothing to put back)
float    g_area_clip_range = -1.0f;
} // namespace

void CoopTownAreaClip(CCamera *camera, float range) {
    CCamera *drawn = Mutated("areaclip_his_camera") ? camera : CoopTownSkyCamera(camera);

    pEditGround->EditAreaClip(drawn, range);
    g_area_clip_back = drawn != camera ? camera : nullptr;
    g_area_clip_range = range;

    // DC_COOP_TEST_AREACLIP=1: every 20th clip, the areas this frame draws and the eye they were chosen from.
    if (static const bool on = TestEnvOn("DC_COOP_TEST_AREACLIP"); on) {
        COOP_LOCAL_FN(log) static long long n = 0;

        if (n++ % 20 == 0) {
            sceVu0FVECTOR eye = {}, own = {};

            if (drawn != nullptr) {
                drawn->GetPos(eye);
            }
            CoopTownOwnAt(own);
            CEditGround &g = *pEditGround;
            const int   *v = g.area_visible;
            int          near = 0, area_hidden = 0, clip_hidden = 0;

            // (the town's parts within 300 of this copy's own player: what stands around them, which their screen should draw)
            for (CMapParts &part : g.parts) {
                sceVu0FVECTOR at;

                if (part.handle < 0) {
                    continue;
                }
                part.GetPosition(at);
                at[3] = 1.0f;
                if (!(DistVector(at, own) <= 300.0f)) {
                    continue;
                }
                near++;
                if (part.area >= 0 && (part.area >= 4 || v[part.area] == 0)) {
                    area_hidden++;
                } else if (!(g.clip_plane[3] <= 0.0f) && !(DistVector(at, g.clip_plane) <= g.clip_plane[3]) && !part.ChangeDigData()) {
                    clip_hidden++;
                }
            }
            if (COOP_LOCAL_FN(log) static bool boxes = false; !boxes) {
                boxes = true;
                for (int i = 0; i < 4 && g.areas[i] != nullptr; i++) {
                    sceVu0FVECTOR at;

                    g.areas[i]->GetOffset(at);
                    std::fprintf(stderr, "coop-areaclip: test: area %d from (%.0f %.0f) size (%.0f %.0f)\n", i, at[0], at[2],
                                 g.areas[i]->GetUnitSize() * (float) g.areas[i]->GetWidth(), g.areas[i]->GetUnitSize() * (float) g.areas[i]->GetHeight());
                }
            }
            // (the area this copy's own player stands in, -1 none: what is built there is drawn only while it is)
            int own_area = -1;

            for (int i = 0; i < 4 && g.areas[i] != nullptr; i++) {
                sceVu0FVECTOR at;

                g.areas[i]->GetOffset(at);
                if (own[0] >= at[0] && own[0] <= at[0] + g.areas[i]->GetUnitSize() * (float) g.areas[i]->GetWidth() && own[2] >= at[2] &&
                    own[2] <= at[2] + g.areas[i]->GetUnitSize() * (float) g.areas[i]->GetHeight()) {
                    own_area = i;
                }
            }
            std::fprintf(stderr, "coop-areaclip: test: p%d map %d draws areas %d%d%d%d, own area %d, clip sphere %.0f, chosen from eye (%.0f %.0f), own player at (%.0f %.0f), "
                         "parts near it %d: hidden by area %d, by the sphere %d, link tick %lld\n",
                         coop::LinkPlayer().n(), (int) g.map_no, v[0], v[1], v[2], v[3], own_area, g.clip_plane[3], eye[0], eye[2], own[0], own[2], near, area_hidden,
                         clip_hidden, (long long) NetplayLinkTick());
            std::fflush(stderr);
        }
    }
}

void CoopTownAreaClipEnd() {
    if (g_area_clip_back != nullptr) {
        pEditGround->EditAreaClip(g_area_clip_back, g_area_clip_range);
        g_area_clip_back = nullptr;
    }
}

namespace {
// coop-lampglow test hook (DC_COOP_TEST_LAMPGLOW=1): each drawn frame's halos on screen and how many were brought toward the
// eye they are drawn for by at least half of retail's 15 (their own wall cannot hide those).
struct LampGlowFrame {
    int   halos = 0;
    int   toward = 0;
    float least = 1e9f;
};
LampGlowFrame g_lampglow;
COOP_LOCAL(g_lampglow, "this copy's drawing: what it drew and how (presentation)");
} // namespace

void CoopTownFireNoted(const float *at, const float *pull) {
    static const bool on = TestEnvOn("DC_COOP_TEST_LAMPGLOW");

    if (!on) {
        return;
    }

    const float *eye = g_drawn_eye;
    const float  before = std::hypot(std::hypot(at[0] - eye[0], at[1] - eye[1]), at[2] - eye[2]);
    const float  after = std::hypot(std::hypot(at[0] + pull[0] - eye[0], at[1] + pull[1] - eye[1]), at[2] + pull[2] - eye[2]);
    const float  brought = before - after;

    g_lampglow.halos++;
    g_lampglow.toward += brought >= 7.5f ? 1 : 0;
    g_lampglow.least = std::min(g_lampglow.least, brought);
}

static void LampGlowFrameEnd() {
    static const bool on = TestEnvOn("DC_COOP_TEST_LAMPGLOW");
    COOP_LOCAL_FN(log) static long long  frame = 0;

    if (!on) {
        return;
    }
    if (frame++ % 20 == 0 && EdInteriorFlag == 0) {
        sceVu0FVECTOR game_eye = {}, game_ref = {};

        if (NowCamera != nullptr) {
            NowCamera->GetPos(game_eye);
            NowCamera->GetRef(game_ref);
        }
        const float game_yaw = std::atan2(game_ref[0] - game_eye[0], game_ref[2] - game_eye[2]) * 57.29578f;
        const float drawn_yaw = std::atan2(g_drawn_ref[0], g_drawn_ref[2]) * 57.29578f;

        std::fprintf(stderr, "coop-lampglow: test: p%d link tick %lld clock %.2f halos %d toward its eye %d least %.1f, drawn yaw %.0f own %d, game camera yaw %.0f\n",
                     coop::LinkPlayer().n(), (long long) NetplayLinkTick(), NowTime, g_lampglow.halos, g_lampglow.toward, g_lampglow.halos > 0 ? g_lampglow.least : 0.0f,
                     drawn_yaw, g_town_view.own ? 1 : 0, game_yaw);
        std::fflush(stderr);
    }
    g_lampglow = LampGlowFrame();
}

void CoopTownViewEnd(CCamera *camera) {
    LampGlowFrameEnd(); // coop-lampglow's test line (the frame's halos)

    // DC_COOP_DEBUG: each change of the town's mode and of its time-of-day event, with the clock.
    static const bool debug = CoopDebug();
    COOP_LOCAL_FN(log) static int        mode_was = -1;
    COOP_LOCAL_FN(log) static int        event_was = -1;
    COOP_LOCAL_FN(log) static int        frames = 0;

    frames++;

    if (debug && (::GameMode != mode_was || change_time_event != event_was)) {
        std::printf("coop-debug: town mode %d time event %d clock %.3f frame %d\n", ::GameMode, change_time_event, NowTime, frames);
        mode_was = ::GameMode;
        event_was = change_time_event;
    }

    if (!g_town_view.active) {
        if (g_town_view.rand_held) {
            g_town_view.rand_held = false;
            DrawRngLeave();
        }
        return;
    }

    g_town_view.active = false;
    g_town_view.rand_held = false;

    sceVu0FMATRIX view;
    sceVu0FVECTOR eye;

    // coop-localfix test hook (DC_COOP_TEST_DRAW_VIEW_STAYS=1, player 2's copy): her own camera's view is left as the draw's,
    // as a copy whose draw left another view would (the tick's view comes from the game's camera now: CoopTownTickView).
    if (static const bool stays = TestEnvOn("DC_COOP_TEST_DRAW_VIEW_STAYS"); stays && coop::LinkPlayer().joiner()) { // (coop-onepath S6: the joiner's copy, at any seat)
        DrawRngLeave();
        return;
    }

    CCamera *from = camera != nullptr ? camera : NowCamera; // coop-inbuild: the interior's own

    MGPortHoldTickView();
    from->GetCameraMatrix(view);
    from->GetPos(eye);
    MGPortSetViewMatrixNoCut(view, eye);
    DrawRngLeave();
}

void CoopTownSnapshotTexturesOut() {
    GameBodyTexturesOut(); // coop-p1body
    if (Mutated("town_model_after_rebuild")) {
        return;
    }

    // The host's partner textures, named in its texture table at its own addresses with this copy's pixels staged there:
    // out before the registry is made again (her model loads its own after it). (R3 S11 town, Jep 11-29: the pair partner's blocks, the body
    // the set's take loads, as CoopTownPreloadForTake's; outside a scope it emptied player 2's fixed 0x34/0x35 whoever the partner was.)
    coop::BodyScope pair(Mutated("town_reads_slot1") ? coop::PlayerSlot(2) : PairTownSlot());

    TexManager.DeleteTextureBlock(PartnerTextureBlock());
    TexManager.DeleteTextureBlock(PartnerWeaponBlock());
    TexManager.CleanUpTextureList();
}

// jointake (the coordinator's option B, 11-12: the take's tick held the host 9-11 ms under load, 4-6 of them her model's load,
// on a tick that already simulates ~8.5 ms): her model (file, pack, weapon) loads on the frame between the state set's
// checkpoint and its take (SnapFrameStart), dormant (CurTown().loaded stays -1: nothing steps or draws her); the take's TownLoad
// takes it up and does only her place, her camera and the rest.
bool HostLoadsHerForSet();

bool CoopTownPreloadForTake() {
    if (g_preload.chara >= 0 || mode != GAME_MODE_EDIT || !HostLoadsHerForSet()) {
        return false;
    }
    coop::BodyScope pair(PairTownSlot()); // (R3 S2b: the pair partner's body, as the take's)
    const auto     start = LoadClock::now();
    const int      chara = TownBodyMember();
    const ModelSet now = ModelSetNow();
    const int      loaded_chara = CurBody().loaded_chara;

    ModelSetPut(g_preload.set); // (into the spare set: CurTown().body and CurBody()'s buffers as they were, put back below)
    const bool ok = TownLoadModel(chara);

    g_preload.set = ModelSetNow();
    ModelSetPut(now);
    CurBody().loaded_chara = loaded_chara;
    if (!ok) {
        std::printf("coop: her town partner's model could not load ahead of the state set's take: at the take instead\n");
        return false;
    }
    g_preload.chara = chara;
    g_preload.slot = coop::CurSlot();
    g_preload.map = MapNo;
    g_preload.ms = LoadMsSince(start);
    std::printf("coop: her town partner's model loaded ahead of the state set's take, unused till then: %.2f ms (her file %.2f ms, its pack %.2f ms, "
                "the weapon %.2f ms)\n",
                g_preload.ms, g_town_file_ms, g_town_pack_ms, g_town_weapon_ms);
    std::fflush(stdout);
    return true;
}

// jointake: a model loaded ahead that no take took up (the take refused, the session gone): her blocks emptied again, as before
// it (in the town it was loaded in; elsewhere the area's own load already emptied them). Her next load is a whole one.
void CoopTownPreloadDrop(const char *why) {
    if (g_preload.chara < 0) {
        return;
    }
    const bool here = mode == GAME_MODE_EDIT && MapNo == g_preload.map;

    g_preload.chara = -1;
    if (here) {
        // (R3 S11 town: the blocks of the body it was loaded into; outside a scope it emptied player 2's)
        coop::BodyScope body(g_preload.slot >= 0 && !Mutated("town_reads_slot1") ? g_preload.slot : coop::PlayerSlot(2));

        TexManager.DeleteTextureBlock(PartnerTextureBlock());
        TexManager.DeleteTextureBlock(PartnerWeaponBlock());
        TexManager.CleanUpBuffer();
        TexManager.CleanUpTextureList();
    }
    std::printf("coop: her town partner's model loaded ahead was let go (%s)%s\n", why, here ? ": her texture blocks emptied" : "");
    std::fflush(stdout);
}

// jointake: the texture slots (each slot's block, size, depth and name), retail's 72 blocks only (74-79 are player 2's
// menu engine, this copy's own): a state set's take and its apply say it, so a row sees both copies' slots alike.
std::uint32_t CoopTownTextureSlotsHash() {
    std::uint32_t hash = 2166136261u;
    auto          add = [&hash](const void *data, std::size_t size) {
        const auto *bytes = static_cast<const unsigned char *>(data);
        for (std::size_t i = 0; i < size; i++) {
            hash = (hash ^ bytes[i]) * 16777619u;
        }
    };


    for (int i = 0; i < kTextureCount; i++) {
        const CTexture &tex = TexManager.textures[i];

        if (tex.name[0] == 0 || tex.block < 0 || tex.block >= 72) {
            continue;
        }
        add(&i, sizeof i);
        add(&tex.block, sizeof tex.block);
        add(&tex.width, sizeof tex.width);
        add(&tex.height, sizeof tex.height);
        add(&tex.bpp, sizeof tex.bpp);
        add(tex.name, strnlen(tex.name, sizeof tex.name));
        // (not TEX0: its TBP0/CBP are this copy's renderer keys, not VRAM (render/texture_registry.hpp: handed out round-robin per
        // process), so her blocks 52/53 have other keys on a taker that loads her again after its apply; drawing only, read by no tick
        // and no checksum. rejointex: j-joinload's "her copy B draws her" checks what a player sees of them)
    }
    return hash;
}

void CoopTownSnapshotApplied() {
    if (Mutated("cross_edges_own")) { // coop-statics (twin): a joiner's copy has no Cross held from the step before, as a fresh copy had
        std::fill(std::begin(g_event_cross_was), std::end(g_event_cross_was), false);
        std::fill(std::begin(g_room_door_cross_was), std::end(g_room_door_cross_was), false);
    }
    if (Mutated("own_event_unshared")) { // coop-desync (twin): a joiner's reader of the running own event none, as before it was shared
        g_own_event_reader = 0;
    }
    CoopEventSlotsApplied(); // coop-eventslots
    // coop-p1body: the game's player's body, its blocks emptied before the apply (GameBodyTexturesOut), loaded again at once (as her
    // town partner below): left to his next walking tick, Toan stood there for the ticks between on the copy that took the set.
    GameBodyLoad();
    coop::BodyScope pair(PairTownSlot()); // (R3 S2b: the set's town partner, the pair partner's body, as the take's and the apply's)
    // coop-townstand: a state file's partner this copy had not loaded yet (CoopTownSyncApply): loaded now, at its place.
    if (g_file_load_due) {
        g_file_load_due = false;
        if (g_join_place && CurTown().loaded < 0 && CoopWorldsHereFloor() == -1000 && SaveData != nullptr && pEditGround != nullptr) {
            if (!TownLoad(TownBodyMember())) {
                CurTown().loaded = -1;
            } else {
                CurTown().visible = true;
            }
            std::printf("coop: her town partner loaded for the state file (loaded %d)\n", CurTown().loaded);
            std::fflush(stdout);
            return;
        }
    }

    if (Mutated("town_model_after_rebuild") || CurTown().loaded < 0 || CurTown().body == nullptr || CurTown().body->frame == nullptr) {
        return;
    }

    const int chara = CurTown().loaded;

    std::printf("coop: town partner %d loaded again for the state set\n", chara);
    std::fflush(stdout);
    g_reload_in_place = true; // where she stands: the merge's own placing comes on its tick (TownMergedOutdoors)
    if (!TownLoad(chara)) {
        CurTown().loaded = -1;
    }
    g_reload_in_place = false;

    // rejointex twin: her body sheets' keys put on other live sheets' (the town's),
    // every slot still bound and no texture miss, the wrong pictures on her: j-joinload's colour check of her must FAIL on it.
}

void CoopTownTickView() {
    // coop-localfix (Jep, 2026-10-26: "making whatever is camera sync dependent be less dependent"): the view the town's tick
    // reads (MGClipBox: whether its water is in view, and so whether its ripples roll the random state) set from the game's
    // own camera at the tick's start, on every linked copy alike, not left by the last draw (her own camera's, a display
    // frame's). DC_NETPLAY_MUTATE=tick_view_from_draw (twin): the draw's, as before.
    if (!NetplayHasPlayer() || NowCamera == nullptr || EdInteriorFlag != 0 || NetplayMutated("tick_view_from_draw")) {
        return;
    }

    sceVu0FMATRIX view;
    sceVu0FVECTOR eye;

    NowCamera->GetCameraMatrix(view);
    NowCamera->GetPos(eye);
    MGPortSetViewMatrixNoCut(view, eye);
}

bool CoopTownCameraView(float (*view)[4]) {
    if (NowCamera == nullptr || EdInteriorFlag != 0 || NetplayMutated("tick_view_from_draw")) {
        return false;
    }

    NowCamera->GetCameraMatrix(view);
    return true;
}

// coop-localfix (Jep's 2026-10-26 retest: "a reload for P2 when P2 was on the way to the house"; her own Georama then opened
// at another cursor on each copy): her town state is this module's, not the game's, so a join's state set left each copy
// its own: the host placed her beside his Toan as she joined, her copy kept where it had her (2 units apart at the first
// tick), and every later step went on from there. Her place travels with the state set as an extra (CoopTownSyncBytes):
// filled on the host before the take, put back on the joiner after the apply. DC_COOP_MUTATE=town_place_own (twin):
// each copy keeps its own, as before.
// coop-townseat: every player's body by one record (Seat, players 2-6), the pair partner's too; hers alone had its fall, its last ground and its
// camera's floor, the others' place, step and facing only.
struct TownSync {
    std::int32_t  presence_was;    // the presence latch (coop_party), always carried
    std::int32_t  presence_absent;
    // Her own camera (Jep's 2026-10-26 retest: the reload at the mayor's stairs): her stick walks her against its angle, and
    // her copy's camera came from before the join (its own, following her there) while the host made one afresh from his.
    std::int32_t  cam_ready;
    std::int32_t  cam_map;
    std::int32_t  cam_indoor; // coop-herexit2: a room's camera (TownCam::indoor)
    float         cam_distance;
    float         cam_swing; // coop-housecam: TownCam::swing
    unsigned char cam[sizeof(CCameraFollow)];
    // coop-camlast (house-exit desync, 2026-10-31): her place on her camera's last step (TownCam::last), which her camera's
    // drift reads as her stride. Not carried, his copy kept its own stale one, so its first step after her merge turned her
    // camera (and her walk's angle) a little otherwise than hers did: her place parted ~2 units by link tick 60, OUT OF SYNC
    // by 120, whenever she walked into the merge (under load).
    sceVu0FVECTOR cam_last;
    std::int32_t  cam_behind; // coop-herswing: TownCam::behind
    // Each player's town body as the taker has it, by body slot (1-5, players 2-6): all the next step reads of it, so the copy that takes the set steps
    // it as the taker does. The same for every player.
    struct Seat {
        std::int32_t  set;     // the taker has the body loaded (the place, facing and motion below are of it)
        std::int32_t  visible; // shown on the taker (its presence: its last step's, Town::visible)
        std::int32_t  stood;   // its step's own mark (Town::stood: its wall in the others' walks)
        std::int32_t  indoor;  // its side of a door, and its room camera's marker
        std::int32_t  marker;
        std::int32_t  marker_hold;
        std::int32_t  motion;
        std::int32_t  airborne; // its fall (Town::airborne), the last ground it stood on, whether that was a high-camera floor
        std::int32_t  rescued;  // its last rescue's ticks left (Town::rescued)
        std::int32_t  has_ground;
        std::int32_t  high_camera;
        std::int32_t  ground_kind; // its exits (Town::ground_kind, ground_event) and its stand that waits for a town event's end
        std::int32_t  ground_event;
        std::int32_t  stand_after_event;
        std::int32_t  view;    // coop-townlook: its first-person look, its R2's last step, its eye's angles
        std::int32_t  view_r2;
        float         view_h;
        float         view_v;
        std::int32_t  view_map; // coop-soak3seed4: the town its look is in
        float         yaw;
        sceVu0FVECTOR pos;
        sceVu0FVECTOR velocity;
        sceVu0FVECTOR ground;
    } seats[coop::kMaxPlayers];
    // coop-stayer36b (step 3): the pair partner the camera above is of (NetplayPairPartner on the taker): a star joiner's apply comes before
    // its replay knows the group's copy set, and its own link's set named itself the partner (its replay parted at stage 2 on the set's tick).
    std::int32_t partner;
    std::int32_t gone; // coop-starleave: the players gone from the link's game on the taker (MembersGone): a joiner's pair partner gone stays gone
};
TownSync g_town_sync;
COOP_CARRIED(g_town_sync, "town place", "the town place as the set is taken (CoopTownSyncTake), put by CoopTownSyncApply");
static bool GoneAtTake(coop::PlayerNum player) {
    return (g_town_sync.gone & 1u << player.slot()) != 0;
}

unsigned char *CoopTownSyncBytes(std::size_t *size) {
    *size = sizeof g_town_sync;
    return reinterpret_cast<unsigned char *>(&g_town_sync);
}

void CoopTownCamTestLine(long long tick) {
    const CCameraFollow *c = g_town_cam.camera;

    std::fprintf(stderr, "tickdump: tick %lld her town: loaded %d shown %d pos %.5f %.5f %.5f vel %.5f %.5f %.5f last %.5f %.5f cam ready %d map %d dist %.5f",
                 tick, CurTown().loaded, CurTown().visible ? 1 : 0, CurTown().pos[0], CurTown().pos[1], CurTown().pos[2], CurTown().velocity[0], CurTown().velocity[1],
                 CurTown().velocity[2], g_town_cam.last[0], g_town_cam.last[2], g_town_cam.ready ? 1 : 0, g_town_cam.map, g_town_cam.distance);
    if (c != nullptr) {
        std::fprintf(stderr, " angle %.6f next %.6f angle_h %.6f follow %.5f %.5f %.5f pos %.5f %.5f %.5f ref %.5f %.5f %.5f h %.5f",
                     c->angle, c->next_angle, c->angle_h, c->follow[0], c->follow[1], c->follow[2], c->pos[0], c->pos[1], c->pos[2], c->ref[0],
                     c->ref[1], c->ref[2], c->height);
    }
    // coop-soakfix2: the game's own town camera too (player 1's view, the checksum's "view" in a town)
    const CCameraFollow &m = MainCamera;
    std::fprintf(stderr, " | main angle %.6f next %.6f angle_h %.6f follow %.5f %.5f %.5f pos %.5f %.5f %.5f ref %.5f %.5f %.5f h %.5f now %d",
                 m.angle, m.next_angle, m.angle_h, m.follow[0], m.follow[1], m.follow[2], m.pos[0], m.pos[1], m.pos[2], m.ref[0], m.ref[1],
                 m.ref[2], m.height, NowCamera == &MainCamera ? 1 : 0);
    if (Chara != nullptr) {
        const auto &mi = ((CMainChara *) Chara)->move_info;
        std::fprintf(stderr, " | toan landed %d normal %.5f %.5f %.5f", (int) mi.landed, mi.ground_poly.normal[0], mi.ground_poly.normal[1],
                     mi.ground_poly.normal[2]);
    }
    std::fprintf(stderr, "\n");
}

// coop-localfix: a host with no partner in town loads her for the state set (CoopTownSyncTake); jointake: and ahead of it.
bool HostLoadsHerForSet() {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: the set's partner, the pair partner)
    // (coop-zonegroups: in a town alone. On a floor come to from a town, that town's own objects are still there: a join there loaded a town body, 18 ms,
    // over the floor partner's model. DC_COOP_MUTATE=town_body_on_floor (twin): there too, as before)
    return (mode == GAME_MODE_EDIT || Mutated("town_body_on_floor")) && !Mutated("town_place_own") && !Mutated("host_loads_late") && CurTown().loaded < 0 && Chara != nullptr && Chara->frame != nullptr &&
           EdInteriorFlag == 0 && pEditGround != nullptr && SaveData != nullptr && SaveData->GetDngStatus() != nullptr;
}

static void SeatTake(const TownWalker &seat, TownSync::Seat &out) {
    out.stood = seat.stood ? 1 : 0;
    out.indoor = seat.indoor ? 1 : 0;
    out.marker = seat.marker;
    out.marker_hold = seat.marker_hold;
    out.airborne = seat.airborne;
    out.rescued = seat.rescued;
    out.has_ground = seat.has_ground ? 1 : 0;
    out.high_camera = seat.high_camera ? 1 : 0;
    out.ground_kind = seat.ground_kind;
    out.ground_event = seat.ground_event;
    out.stand_after_event = seat.stand_after_event ? 1 : 0;
    out.view = seat.view;
    out.view_r2 = seat.view_r2 ? 1 : 0;
    out.view_h = seat.view_h;
    out.view_v = seat.view_v;
    out.view_map = seat.view_map;
    std::memcpy(out.ground, seat.ground, sizeof out.ground);
    if (seat.loaded < 0 || seat.body == nullptr || seat.body->frame == nullptr) {
        return;
    }
    sceVu0FVECTOR rotation;

    seat.body->frame->GetRotation(rotation);
    out.set = 1;
    out.visible = seat.visible ? 1 : 0;
    out.motion = seat.motion;
    out.yaw = rotation[1];
    std::memcpy(out.pos, seat.pos, sizeof out.pos);
    std::memcpy(out.velocity, seat.velocity, sizeof out.velocity);
}

// partner: the set's pair partner, whose first load here keeps its place by g_join_place (the joiner's own, a state file's), not place_given.
// DC_NETPLAY_MUTATE=seat_record_short (twin): the fall, the ground and the exits of the partner's body alone, as before.
static void SeatPut(int slot, const TownSync::Seat &in, bool partner) {
    TownWalker &seat = g_towns[slot];

    seat.stood = in.stood != 0;
    seat.indoor = in.indoor != 0;
    seat.marker = in.marker;
    seat.marker_hold = in.marker_hold;
    if (partner || !NetplayMutated("seat_record_short")) {
        seat.airborne = in.airborne;
        seat.rescued = in.rescued;
        seat.has_ground = in.has_ground != 0;
        seat.high_camera = in.high_camera != 0;
        seat.ground_kind = in.ground_kind;
        seat.ground_event = in.ground_event;
        seat.stand_after_event = in.stand_after_event != 0;
        std::memcpy(seat.ground, in.ground, sizeof seat.ground);
    }
    seat.view = in.view; // coop-townlook
    seat.view_r2 = in.view_r2 != 0;
    seat.view_h = in.view_h;
    seat.view_v = in.view_v;
    seat.view_map = in.view_map;
    // The taker had no body for this player (it had not joined yet on its tick): none here either, so every copy loads it on one tick, as a first
    // load (coop-midjoin: a joiner's own body from before its join kept its own place, where the group's copies placed it beside Toan), and the
    // town's own steps that ask whether it is shown (its walk under his pause or menu) agree.
    if (in.set == 0) {
        if (seat.loaded >= 0 || seat.visible) {
            std::fprintf(stderr, "seats: player %d's town body put away for the host's state set (it had none) at link tick %lld\n", slot + 1,
                         (long long) NetplayLinkTick());
        }
        seat.loaded = -1;
        seat.visible = false;
        seat.place_given = false;
        return;
    }
    // coop-pt4joinflow: and shown as the taker had it (its presence, CoopTownPlayerPresent). DC_COOP_MUTATE=present_by_body (twin): this copy's own.
    if (!Mutated("present_by_body")) {
        seat.visible = in.visible != 0;
    }
    seat.motion = in.motion;
    std::memcpy(seat.pos, in.pos, sizeof seat.pos);
    std::memcpy(seat.velocity, in.velocity, sizeof seat.velocity);
    if (seat.body != nullptr && seat.body->frame != nullptr) {
        seat.body->frame->SetPosition(seat.pos);
        seat.body->frame->SetRotation(0.0f, in.yaw, 0.0f);
        seat.body->SetPosition(seat.pos);
        seat.body->SetRotation(0.0f, in.yaw, 0.0f);
    }
    seat.place_given = !partner && seat.loaded < 0; // coop-walls6b: its first load here keeps this place (TownLoad); a body loaded already stays put
    seat.given_yaw = in.yaw;
    std::fprintf(stderr, "seats: player %d's town body as the state set has it: %s at (%.1f %.1f %.1f) at link tick %lld%s\n", slot + 1,
                 seat.indoor ? "in the room" : "outdoors", seat.pos[0], seat.pos[1], seat.pos[2], (long long) NetplayLinkTick(), partner ? " (the pair partner's)" : "");
}

void CoopTownSyncTake() {
    // coop-stayer36b (step 3): the pair partner's body, whoever it is (its own slot), on the take as on the apply (which takes it from here)
    const int           partner = NetplayPairPartner();
    coop::BodyScope pair(coop::BodySlotOf(partner));
    g_town_sync = TownSync{};
    g_town_sync.partner = partner;
    g_town_sync.gone = NetplayGone(); // coop-starleave
    PresenceGet(&g_town_sync.presence_was, &g_town_sync.presence_absent);
    // coop-localfix (Jep's 2026-10-26 retest: "P1 leaves the house, P2 ... becomes invisible"): a host with no partner in town
    // (his copy came back from a building or a floor, she is joining) loads her now, where the merge's stand puts her, so the
    // state set carries her and her copy keeps hers loaded (reloaded in place after the apply, CoopTownSnapshotApplied). Her
    // copy put hers away and loaded her again ticks later, and that late load drew her shadow alone. Not shown till she counts
    // as there (her presence), on both copies alike. DC_COOP_MUTATE=host_loads_late (twin): put away there, as before.
    if (HostLoadsHerForSet()) {
        // coop-takestand: this load is the host's alone; while its player plays nowhere here yet (its body is put away again at the town's next step,
        // StepTownWalkers) its stand stays set, for every copy's load of it at its join's tick. The load took it on the host only, so the host's
        // shared stands parted from the group's from the take to the join (OUT OF SYNC on g_stands when a sum check fell between) and its load at
        // the join went without it. DC_COOP_MUTATE=take_load_takes_stand (twin): taken here, as before.
        const coop::PlayerNum   own = coop::BodyPlayerNo();
        const coop::SpawnStand  kept = coop::SpawnStandFor(own);

        if (TownLoad(TownBodyMember())) {
            CurTown().visible = false;
            std::printf("coop: player %d's town body loaded for the state set as member %d\n", coop::BodyPlayerNo().n(), CurTown().loaded); // (R3 S2b)
            std::printf("coop: her town partner loaded for the state set (the host had none): %.2f ms on the game thread (her file %.2f ms, its pack %.2f ms, "
                        "the weapon %.2f ms)%s\n",
                        g_town_load_ms, g_town_file_ms, g_town_pack_ms, g_town_weapon_ms,
                        g_town_ahead ? "; her model loaded ahead" : "; her model loaded here");
            TownCamInit(); // and her camera, from his (so her copy draws from it till the merge, not from his)
        } else {
            CurTown().loaded = -1;
        }
        if (kept.set && !coop::SpawnStandFor(own).set && !NetplayJoinerPlays(own) && !PresencePlays(own) && !Mutated("take_load_takes_stand")) {
            coop::SpawnSetStandFor(own, kept, "kept through the state set's load on the host");
        }
    }

    // coop-mainred4a: a place kept for the first load of a player who does not play here (a state loaded with nobody linked keeps its partner's) is
    // this copy's alone once the set goes out: the set carries no body of theirs. Player 3 joined first; player 2, come after, stood at that place on
    // the host and beside Toan on the others (OUT OF SYNC). DC_COOP_MUTATE=join_place_outlives (twin): kept, as before.
    if (g_join_place && coop::CurSlot() != g_join_place_slot && !TownBodyPlays(g_join_place_slot + 1) && !Mutated("join_place_outlives")) {
        g_join_place = false;
    }

    if (g_town_cam.ready && g_town_cam.camera != nullptr && !Mutated("town_cam_own")) {
        constexpr std::size_t from = offsetof(CCameraFollow, pos);

        g_town_sync.cam_ready = 1;
        g_town_sync.cam_map = g_town_cam.map;
        g_town_sync.cam_indoor = g_town_cam.indoor ? 1 : 0;
        g_town_sync.cam_distance = g_town_cam.distance;
        g_town_sync.cam_swing = g_town_cam.swing;
        g_town_sync.cam_behind = g_town_cam.behind; // coop-herswing
        sceVu0CopyVector(g_town_sync.cam_last, g_town_cam.last); // coop-camlast
        std::memcpy(g_town_sync.cam + from, reinterpret_cast<const unsigned char *>(g_town_cam.camera) + from, sizeof(CCameraFollow) - from);
    }

    for (const coop::PlayerNum p : coop::Joiners()) {
        SeatTake(g_towns[p.slot()], g_town_sync.seats[p.slot()]);
    }
}

bool CoopTownPreJoinHere(float *toan, float *yaw) {
    if (!PreJoinP2() || !g_town_skin || pEditGround == nullptr || EdInteriorFlag != 0 || !g_prejoin_toan.set || g_prejoin_toan.map != MapNo) {
        return false;
    }
    if (toan != nullptr) {
        for (int i = 0; i < 3; i++) {
            toan[i] = g_prejoin_toan.pos[i];
        }
        *yaw = g_prejoin_toan.yaw;
    }
    return true;
}

// (coop-pt1109a, Jep 11-09: for real scripted events only; a villager's dialog goes on beside the arriver's walk, CarriedTalkBecomesHers.)
// coop-stage4 4e part 2 (Jep 11-07: the joiner lands at once into whoever's talk or scene; 11-08 his answer A: the arriver is hidden through
// the stayer's scene and shown at its arrival spot when it ends): on her copy apart the game's player is her skin. Her stayer merge's
// role swap (CoopTownBecomePartner) put Toan there, so the rest of her event played on him. With her own talk or event running as
// the merge starts, the swap is due instead of done: her skin stays the game's player on every copy, her pad the game's pad
// (netplay's routing) and the arriver has no body till it ends; on the tick the town or room walks again every copy runs the swap,
// with his stand from the sender, on one link tick. This travels in the state set (kExtraSwapDefer).
// DC_WORLDS_MUTATE=merge_into_her_event / merge_into_her_town_event (twins): the swap at the merge's start, as before.

namespace {
struct SwapDefer {
    std::int32_t on;
    std::int32_t map;
    std::int32_t indoors; // coop-pt1109e: his stand is a room's (a room's coordinates are no place in the town)
    std::int32_t player;  // coop-famB: the stayer whose talk or event it is (1 up): her carried talk reads that player's pad
    float        toan[3];
    float        yaw;
};
SwapDefer g_defer{};
COOP_CARRIED(g_defer, "swap defer", "whole: her event's due swap");
} // namespace

unsigned char *CoopTownSwapDeferBytes(std::size_t *size) {
    *size = sizeof g_defer;
    return reinterpret_cast<unsigned char *>(&g_defer);
}

bool CoopTownSwapDeferred() {
    return g_defer.on != 0;
}

int CoopTownSwapDeferPlayer() {
    return g_defer.player;
}

void CoopTownSwapDefer(const float *toan, float yaw, int player) {
    g_defer.on = 1;
    g_defer.player = player;
    g_defer.map = MapNo;
    g_defer.indoors = EdInteriorFlag != 0 ? 1 : 0;
    for (int i = 0; i < 3; i++) {
        g_defer.toan[i] = toan[i];
    }
    g_defer.yaw = yaw;
    std::fprintf(stderr, "coop: her merge into her own event (town mode %d, room mode %d): the swap waits for its end, Toan to (%.0f %.0f %.0f)\n", (int) ::GameMode,
                 EdInteriorFlag != 0 ? g_indoor.mode : -1, toan[0], toan[1], toan[2]);
}

// The talk on retail's own mode, her skin the game's player, moved to where her together talk lives (CoopTownHerTalkStartIn, without a new
// start): its state and window to hers, retail's left closed and walking, her skin the partner, Toan the game's player.
static void CarriedTalkBecomesHers() {
    // (R3 S11 town, Jep 11-29: the carried talk is the stayer's whose it is, g_defer.player: its talker scope and body for every read below and
    // CoopTownHerTalkBegin's; outside any it took player 2's. The twin town_reads_slot1: player 2's.)
    TalkerIf talker(CoopTownSwapDeferredPlayer());

    g_room_event.main = EdEventInfo.main_character;
    g_room_event.anime = EdEventInfo.main_texture_animation;
    g_room_event.anime_count = EdEventInfo.main_texture_animation_count;

    CNPCharacter *villager = EdNowTalkChara();

    // Her state takes the live talk, the room's is left empty; the window a copy to hers (as it is on both sides of the swap), the live one closed.
    short *const villagers = dc::dialog::DialogNpcVillagerMessages(); // (coop-npctext: before the take moves an open page's window)

    HerTalkStateFresh();
    HerTalkSwap();
    EdTalkWindowReset();
    LiveWindowBackToVillagers(villagers);

    g_room_event.villager = villager != nullptr ? (int) (villager - EdVillager) : 0;
    // coop-famB: the talk's player is the stayer's the defer carries (coop-small2's FeedRoomEventPad feeds no pad without one: her
    // Cross never reached the talk, which never ended).
    g_room_event.player = g_defer.player;
    if (EdInteriorFlag == 0) {
        ::GameMode = ED_MODE_WALK;
        NowCamera = &MainCamera;
    } else {
        EdInMenuToWalk(); // (the room's own mode, this file's mirror with it)
        g_indoor.mode = 0; // ED_IN_MODE_WALK
    }

    g_defer.on = 0;
    CoopWorldsBagsBack();
    CoopTownBecomePartner(g_defer.toan, g_defer.yaw);
    g_room_event.on = true;
    g_room_event.event = 0x100;
    g_room_event.tick = NetplayLinkTick();
    g_room_event.frames_hidden = 0;
    g_room_event.talk_frames_hidden = 0;
    g_room_event.motions_said = 0;
    CoopTownHerTalkBegin();
    std::fprintf(stderr, "coop: her dialog goes on beside the walk at link tick %lld (villager %d): the arriver walks, every copy\n", (long long) NetplayLinkTick(), g_room_event.villager);
}

void CoopTownSwapDeferTick() {
    if (g_defer.on == 0) {
        return;
    }
    if (mode != 2 || MapNo != g_defer.map) { // GAME_MODE_EDIT: the event took her out of the zone: the arriver went with her
        g_defer.on = 0;
        g_own_camera.kept = false; // coop-housecam2
        CoopWorldsBagsBack();
        std::fprintf(stderr, "coop: her event left the zone with its swap due (mode %d): dropped\n", (int) mode);
        return;
    }
    // coop-pt1109a (Jep 11-09: a villager's dialog is no event needing shared state: "P1 left a house while P2 was in a dialog and got pulled
    // into it"; the arriver just comes out and walks, as when she talks with both there): from the pair's first together tick her talk goes on
    // as her talk beside the walk, every copy, and the swap is due no longer. Real scripted events keep the rest of this.
    // DC_COOP_MUTATE=dialog_carried (twin): the arriver held till it ends, as 4e part 2.
    if ((EdInteriorFlag == 0 ? ::GameMode == ED_MODE_TALK : CoopTownIndoorMode() == 3) && !CoopWorldsPairApart() && !Mutated("dialog_carried")) {
        CarriedTalkBecomesHers();
        return;
    }
    if (EdInteriorFlag == 0 ? ::GameMode != ED_MODE_WALK : !CoopTownIndoorWalks()) {
        // What her event gives is hers: her bag in the party's place through it, as on her copy apart (the state set is taken with each
        // bag home, so every copy lays hers in from its next tick).
        CoopWorldsBagsOf(g_defer.player);
        return;
    }
    // (it may end inside the catch-up: the swap waits for the pair's together tick, one link tick on every copy, not a replayed one)
    if (CoopWorldsPairApart()) {
        return;
    }
    g_defer.on = 0;
    CoopWorldsBagsBack();
    CoopWorldsBagDump("her event over");
    std::fprintf(stderr, "coop: her event is over at link tick %lld: the swap runs, every copy\n", (long long) NetplayLinkTick());
    // coop-pt1109e (Jep's 11-09 playtest, 1l: P1 walked in on her finished house's scene and came out mid-Norune): that scene ends by _GOTO_OUTSIDE, so it ends in the town, she at the
    // door; his stand was taken in the room, and a room's coordinates in the town are somewhere in the middle of it. He arrives where the scene left her: beside her at the door, by the
    // rule every arrival beside someone goes by.
    if (g_defer.indoors != 0 && EdInteriorFlag == 0 && Chara != nullptr && Chara->frame != nullptr) {
        sceVu0FVECTOR her;
        sceVu0FVECTOR turn;

        Chara->GetPosition(her);
        Chara->frame->GetRotation(turn);
        // (her right hand, kTownSpawn off, as PlaceBesideToan puts her beside him out of a building: the door's spot may stand off the ground, where TownSecondSpot finds none)
        g_defer.toan[0] = her[0] - kTownSpawn * cosf(turn[1]);
        g_defer.toan[1] = her[1];
        g_defer.toan[2] = her[2] + kTownSpawn * sinf(turn[1]);
        g_defer.yaw = turn[1];
        g_own_camera.kept = false; // coop-housecam2: he arrives at her door, not where his own camera was
        std::fprintf(stderr, "coop: her scene left the room: he arrives beside her at the door (%.0f %.0f %.0f)\n", g_defer.toan[0], g_defer.toan[1], g_defer.toan[2]);
    }
    CoopTownBecomePartner(g_defer.toan, g_defer.yaw);
}

// coop-housecam2 (the developer's v0.2 rc4 playtest: "after leaving a building, the camera is stuck inside of the building instead of the real spot"):
// player 1 came out of his house apart into the town where she stayed, and the merge went by her state. His copy had already run retail's
// own way out of the door (editloop: the game's camera at the door's camera spot, looking at him), but the state set brought her copy's
// game camera over it, and her copy had put that one behind his facing (CoopTownBecomePartner, as she became the partner): he faces away
// from the door he came out of, so behind him is inside the house. Each player's camera is their own screen's (coop-wave3: out of the
// checksum, nothing in the step reads it), so the copy arriving where it stands keeps its own game camera across the apply. Through her
// event (the swap deferred to its end) it is kept aside for the swap instead, which puts it back where the event leaves the camera to him.
// The partner's camera is the mod's own (TownCam: no state set region) and needs nothing here. DC_COOP_MUTATE=merge_cam_from_set (twin):
// the set's camera, as before.

void CoopTownOwnCameraBefore(bool lands_here) {
    constexpr std::size_t from = offsetof(CCameraFollow, pos);

    g_own_camera.held = false;
    g_own_camera.kept = false;
    if (!lands_here || mode != GAME_MODE_EDIT || EdInteriorFlag != 0 || Mutated("merge_cam_from_set")) {
        return;
    }
    std::memcpy(g_own_camera.bytes, reinterpret_cast<const unsigned char *>(&MainCamera) + from, sizeof g_own_camera.bytes);
    g_own_camera.held = true;
}

void CoopTownOwnCameraAfter() {
    constexpr std::size_t from = offsetof(CCameraFollow, pos);

    if (!g_own_camera.held) {
        return;
    }
    g_own_camera.held = false;
    sceVu0FVECTOR set_eye, own_eye;

    MainCamera.GetPos(set_eye);
    if (CoopTownSwapDeferred()) {
        g_own_camera.kept = true;
        std::fprintf(stderr, "coop: the arriver's own town camera kept aside for the swap at her event's end (the set's eye at (%.0f %.0f %.0f))\n", set_eye[0], set_eye[1],
                     set_eye[2]);
        return;
    }
    std::memcpy(reinterpret_cast<unsigned char *>(&MainCamera) + from, g_own_camera.bytes, sizeof g_own_camera.bytes);
    MainCamera.GetPos(own_eye);
    std::fprintf(stderr, "coop: the arriver's own town camera kept across the state set: eye (%.0f %.0f %.0f), the set's (%.0f %.0f %.0f)\n", own_eye[0], own_eye[1], own_eye[2],
                 set_eye[0], set_eye[1], set_eye[2]);
}

bool CoopTownBecomePartner(const float *toan, float yaw) {
    // coop-stayer36b (step 2, same rules): the stayer's skin becomes its own body, whichever player stayed (player 2's slot 1, as before; players
    // 3-6 their own). DC_NETPLAY_MUTATE=stayer_source_two_only (twin): the slot in scope (player 2's), as before.
    // (coop-stayer36c: on every copy the same body, coop::PairBodySlot: a carried event's deferred swap runs it on the host too, which took slot 1)
    coop::BodyScope own(!NetplayMutated("stayer_source_two_only") ? coop::PairBodySlot() : coop::CurSlot());

    if (Chara == nullptr || Chara->frame == nullptr || CurTown().loaded < 0 || CurTown().body == nullptr || CurTown().body->frame == nullptr) {
        std::printf("coop: her merge: no skin to become the partner (loaded %d)\n", CurTown().loaded);
        return false;
    }

    sceVu0FVECTOR rotation;

    Chara->GetPosition(CurTown().pos);
    CurTown().pos[3] = 1.0f;
    Chara->frame->GetRotation(rotation);
    CurTown().velocity[0] = CurTown().velocity[1] = CurTown().velocity[2] = 0.0f;
    CurTown().airborne = 0;
    CurTown().body->frame->SetPosition(CurTown().pos);
    CurTown().body->frame->SetRotation(0.0f, rotation[1], 0.0f);
    CurTown().body->SetPosition(CurTown().pos);
    CurTown().body->SetRotation(0.0f, rotation[1], 0.0f);
    g_town_skin = false;
    CurTown().visible = true;
    PresenceSet(1, 0);

    // Her camera: the game's, which followed her skin, as it is now (no turn or jump on her screen). coop-houseenter: inside a
    // building, the room's (its own camera, EdIn_MainCamera), and her side of the room is this one (not placed in it again).
    constexpr std::size_t from = offsetof(CCameraFollow, pos);
    const bool            indoors = EdInteriorFlag != 0 && g_indoor.room != nullptr;
    CCameraFollow        *game = indoors ? g_indoor.room : &MainCamera;

    if (g_town_cam.camera == nullptr) {
        g_town_cam.camera = new CCameraFollow(60.0f, 20.0f, 0.0f, 4.0f);
    }
    std::memcpy(reinterpret_cast<unsigned char *>(g_town_cam.camera) + from, reinterpret_cast<const unsigned char *>(game) + from,
                sizeof(CCameraFollow) - from);
    g_town_cam.ready = true;
    g_town_cam.map = MapNo;
    g_town_cam.distance = game->GetDistance();
    g_town_cam.swing = 0.0f;
    g_town_cam.behind = 0; // coop-herswing
    g_town_cam.indoor = indoors;
    if (indoors) {
        SetBodyIndoors(true);
        CurTown().marker = -1;
        CurTown().marker_hold = 0;
    }

    // The game's player: Toan, where player 1's copy has him.
    sceVu0FVECTOR at = {toan[0], toan[1], toan[2], 1.0f};

    Chara->SetPosition(at);
    Chara->frame->SetPosition(at);
    Chara->SetRotation(0.0f, yaw, 0.0f);
    Chara->frame->SetRotation(0.0f, yaw, 0.0f);
    Chara->Step();

    // Standing where he comes out (his door's step): he steps aside, the one who arrived last (as a merge on the host's
    // state puts the arriver, TownMergedOutdoors), behind his own copy's black arrival hold. She stays where she stood.
    // coop-camjerk (Jep, 2026-10-27: "P2's camera still jerks when P1 enters the mayor's house"): she stepped aside, and her
    // camera, aimed at her (a room's fixed marker eye) or following her, swung with her on her screen.
    // DC_COOP_MUTATE=merge_she_steps_aside (twin): she steps aside, as before. DC_COOP_MUTATE=merge_place_at_load (twin):
    // left on him.
    if (SpawnOccupied(at, CurTown().pos) && !Mutated("merge_place_at_load")) {
        float spot[3];

        if (Mutated("merge_she_steps_aside")) {
            TownSecondSpot(CurTown().pos, rotation[1], at, spot);
            for (int i = 0; i < 3; i++) {
                CurTown().pos[i] = spot[i];
            }
            CurTown().body->frame->SetPosition(CurTown().pos);
            CurTown().body->SetPosition(CurTown().pos);
            if (g_town_cam.ready) {
                TownCamFollow();
                g_town_cam.camera->Step(-1);
            }
            std::printf("coop: her merge: he comes in on her spot: she steps aside\n");
        } else {
            TownSecondSpot(at, yaw, CurTown().pos, spot);
            for (int i = 0; i < 3; i++) {
                at[i] = spot[i];
            }
            Chara->SetPosition(at);
            Chara->frame->SetPosition(at);
            Chara->Step();
            std::printf("coop: her merge: he comes in on her spot: he steps aside\n");
        }
    }
    // v0.4 item 16 (item 14's rule for this merge too): a merge by her state (player 1 into the room where player 3 was first) kept every
    // body where it stood: she stayed on the door's landing spot, where she came in and the next one lands, and the others of her group on
    // it or on one another. Now as Toan comes in, the seats 2..6 in order step off the landing, Toan and the bodies already stood, by the
    // seats' own search; on her copy before its state set (which carries it to the arriver's), or on every copy at a carried swap's end.
    // DC_COOP_MUTATE=her_merge_no_step (twin): nobody steps, as before.
    if (!Mutated("her_merge_no_step")) {
        SeatsStandApart(coop::MaybePlayer{});
    }
    // coop-pt1111g (Jep's 11-11 playtest, item 16: "P2 in a dialogue; P1 enters and exits -> P1's camera warps to P2"): the game's
    // camera followed her skin apart, so it stood at her as Toan came in at his door; her camera took it above, and the game's then
    // slid from her to him over the next frames on his copy, whose screen it is (shown: x-talk-door-townher-back, his eye 506 from
    // Toan on the merge's first frame, 91 a frame back to him). Outdoors it comes with him now, as the town's own arrival puts it:
    // behind him, on every copy alike (the state both step). DC_COOP_MUTATE=merge_cam_left (twin): left at her, as before.
    // coop-housecam2: on the copy that arrived, its own camera kept aside at the apply (above CoopTownOwnCameraBefore), where his own door left it.
    if (!indoors && g_own_camera.kept) {
        sceVu0FVECTOR own_eye;

        g_own_camera.kept = false;
        std::memcpy(reinterpret_cast<unsigned char *>(&MainCamera) + from, g_own_camera.bytes, sizeof g_own_camera.bytes);
        MainCamera.GetPos(own_eye);
        std::fprintf(stderr, "coop: her merge: the game camera is this copy's own again, eye (%.0f %.0f %.0f), Toan at (%.0f %.0f %.0f)\n", own_eye[0], own_eye[1], own_eye[2], at[0],
                     at[1], at[2]);
    } else if (!indoors && !Mutated("merge_cam_left")) {
        sceVu0FVECTOR turn;
        float         angle = 0.0f;

        Chara->frame->GetRotation(turn);
        angle = turn[1] - PI_SHORT; // (as editloop's staying: Toan put back facing away from the door)
        if (angle < -PI_SHORT) {
            angle += TWO_PI_SHORT;
        }
        MainCamera.FollowOn();
        MainCamera.SetAngleSoon(angle);
        MainCamera.SetFollow(at[0], at[1] + Chara->body_height - 3.0f, at[2]);
        MainCamera.Step(-1);
        std::fprintf(stderr, "coop: her merge: the game camera comes to Toan at (%.0f %.0f %.0f)\n", at[0], at[1], at[2]);
    }
    std::printf("coop: her merge: she is the partner at (%.0f %.0f %.0f), Toan at (%.0f %.0f %.0f)\n", CurTown().pos[0], CurTown().pos[1], CurTown().pos[2],
                at[0], at[1], at[2]);
    // coop-uiflash: her facing as she stood apart, for the merge's facing check (DC_COOP_DEBUG).
    if (CoopDebug()) {
        std::fprintf(stderr, "coop: her facing before the merge %.2f\n", rotation[1]);
        // coop-toanvis2: whether Toan's place is a walk from where he came in (the room's side of every wall: seen), for the test.
        std::fprintf(stderr, "coop: her merge: Toan's place a walk from his door step (%.0f %.0f): %s\n", toan[0], toan[2],
                     TownStepClear(toan, at) ? "yes" : "no");
    }
    return true;
}

void CoopTownSyncApply() {
    // coop-stayer36b (step 3): the pair partner's body, whoever it is (its own slot): a stayer merge from player 3 loaded "her" partner into
    // player 2's slot 1, unloaded now player 2 is no partner there (an access violation in its model set's load)
    if (const coop::MaybePlayer partner = coop::PlayerFromWire(g_town_sync.partner); partner.joiner()) {
        NetplayPairPartnerTake(partner); // (a star joiner's: the host's partner for the link's life)
        NetplayGoneTake((std::uint8_t) g_town_sync.gone); // coop-starleave: and who is gone
    }
    coop::BodyScope pair(coop::BodySlotOf(g_town_sync.partner >= 2 && g_town_sync.partner <= coop::kMaxPlayers ? g_town_sync.partner : NetplayPairPartner()));

    if (Mutated("town_place_own")) {
        return;
    }
    const int             pair_slot = coop::CurSlot();
    const TownSync::Seat &hers = g_town_sync.seats[pair_slot];

    // coop-localfix2: player 1's copy taking her state for her merge (it had no partner in town as it arrived): her model
    // loaded first, so her place goes onto it (and CoopTownSnapshotApplied loads it again over the new texture table).
    // (coop-dungeonjoin: a town's only; her floor merge's partner is the dungeon's, loaded at its start on both copies)
    // coop-joindesync (Jep's 2026-10-28e Steam session: OUT OF SYNC at town ticks 240, 480 and 1560 seconds after each join):
    // her own copy joining from the title had no partner in town either, so its next step loaded her "beside Toan" where he
    // stood then (the host had placed her at its take), 5 to 90 units from the host's place for her; the checksum read her
    // town place only indoors, so it saw nothing until his walk met her body on one copy alone. That load keeps the place
    // and facing the state set carries (g_join_place; loading her here, inside the apply, cut her pack's read short).
    // DC_COOP_MUTATE=join_place_late (twin): placed beside Toan at that load, as before.
    // coop-townstand (n-debug-start-save-town: town2-debug, saved with her shown, loaded at tick 60 on copies still in Queens'
    // arrival event, before their own first load of her): a state file (a fixture) loads her right after the apply
    // (CoopTownSnapshotApplied; inside it the load faulted, as a join's cut short), at the join's place, so the file's load
    // gives back the saved checksum (her shown and her place) on its own tick, not a step later.
    // Only a file that showed her, with co-op on: a single-player town file (town-single, co-op off) carries her place too
    // (the take loads her, unshown), and loading her there drew her in a game with none (f-interp-parts, d-solo-town: saved
    // DIFFERENT, train 52 45d20b26).
    // (a partner out of the group at the take: its place is dropped as it comes in, CoopTownPlayersComeIn)
    g_join_place = hers.set != 0 && CurTown().loaded < 0 && !NetplayStayerMerge() && !Mutated("join_place_late");
    g_join_place_slot = coop::CurSlot();
    g_join_yaw = hers.yaw;
    // coop-train52 (p-p2-absent-town: a host alone loads town-both, saved with her shown and counted): an online copy with no
    // partner linked has no player 2 whatever the file says (coop-p2absent's rule), so the file neither loads her nor gives
    // back its presence latch; she comes with the join.
    const bool file_alone = NetplayStateFileApplying() && NetplayConfigured() && !NetplayPartnerLinked() && !NetplayStayerMerge();
    g_file_load_due = g_join_place && NetplayStateFileApplying() && !file_alone && ((Enabled() && hers.visible != 0));

    if (hers.set != 0 && CurTown().loaded < 0 && NetplayStayerMerge() && CoopWorldsHereFloor() == -1000 && SaveData != nullptr && pEditGround != nullptr) {
        g_reload_in_place = true;
        if (!TownLoad(TownBodyMember())) {
            CurTown().loaded = -1;
        }
        g_reload_in_place = false;
        CurTown().visible = true;
        std::printf("coop: her town partner loaded for her merge's state set (loaded %d)\n", CurTown().loaded);
    }

    // Whether she counts as there: the host's latch, so her partner shows (and the town steps under his pause) from the same
    // tick on both copies, her copy's own latch from before the join no longer holding her in through its replay.
    // (coop-train52: not from a state file on an online copy with no partner linked: file_alone above)
    if (file_alone) {
        PresenceResetForSession();
    } else {
        PresenceSet(g_town_sync.presence_was, g_town_sync.presence_absent);
    }

    // Her camera as the host's (or none yet, as there: both make it from his on one tick). DC_COOP_MUTATE=town_cam_own (twin).
    if (!Mutated("town_cam_own")) {
        if (g_town_sync.cam_ready != 0) {
            constexpr std::size_t from = offsetof(CCameraFollow, pos);

            if (g_town_cam.camera == nullptr) {
                g_town_cam.camera = new CCameraFollow(60.0f, 20.0f, 0.0f, 4.0f);
            }
            std::memcpy(reinterpret_cast<unsigned char *>(g_town_cam.camera) + from, g_town_sync.cam + from, sizeof(CCameraFollow) - from);
            g_town_cam.ready = true;
            g_town_cam.map = g_town_sync.cam_map;
            g_town_cam.distance = g_town_sync.cam_distance;
            g_town_cam.swing = g_town_sync.cam_swing;
            g_town_cam.behind = g_town_sync.cam_behind; // coop-herswing
            g_town_cam.indoor = g_town_sync.cam_indoor != 0;
            sceVu0CopyVector(g_town_cam.last, g_town_sync.cam_last); // coop-camlast
        } else {
            g_town_cam.ready = false;
        }
    }

    for (const coop::PlayerNum p : coop::Joiners()) {
        SeatPut(p.slot(), g_town_sync.seats[p.slot()], p.slot() == pair_slot);
    }
}

// coop-twinfix (camjump's test hook): how far her town camera's eye stands from the distance its camera eases it to (its
// target), the point it circles measured flat as the split's handover does (TownCamPose's caller); -1 with no camera of hers.
// Her camera steps in the town's step on both copies alike (TownCamStep), so both copies read the same.
float CoopTownCamEaseGap() {
    if (!g_town_cam.ready || g_town_cam.camera == nullptr) {
        return -1.0f;
    }

    CCameraFollow *hers = g_town_cam.camera;
    sceVu0FVECTOR  eye;

    hers->GetPos(eye);
    const float dx = eye[0] - hers->follow[0];
    const float dz = eye[2] - hers->follow[2];

    return std::fabs(std::sqrt(dx * dx + dz * dz) - hers->distance);
}

bool CoopTownCameraNow(float *eye, float *look) {
    if (NowCamera == nullptr) {
        return false;
    }

    sceVu0FVECTOR at;

    NowCamera->GetPos(at);
    std::copy(at, at + 3, eye);
    NowCamera->GetRef(at);
    std::copy(at, at + 3, look);
    return true;
}

bool CoopTownDrawnEye(float *eye, float *over) {
    if (!g_town_view.own || !HerCopy()) {
        return false;
    }

    std::copy(g_town_view.eye, g_town_view.eye + 3, eye);
    *over = g_town_view.over;
    return true;
}

namespace coop {

bool TownPartnerShown(float *pos, int *member) {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: the pair partner's body)
    // coop-inbuild: her place is on this side of the door (coop-samerules: the scoped body's side, players 3-6's too)
    if (!CurTown().visible || TownBodyIndoor(coop::CurSlot()) != (EdInteriorFlag != 0)) {
        return false;
    }

    if (pos != nullptr) {
        pos[0] = CurTown().pos[0];
        pos[1] = CurTown().pos[1];
        pos[2] = CurTown().pos[2];
    }

    if (member != nullptr) {
        *member = CurTown().loaded;
    }

    return true;
}

bool TownWalkerShown(coop::PlayerNum player) {
    if (player == coop::kHost) {
        for (const coop::PlayerNum p : coop::Joiners()) {
            if (TownWalkerShown(p)) {
                return true;
            }
        }
        return false;
    }
    const Town &walker = g_towns[player.slot()];

    return walker.visible && TownBodyIndoor(player.slot()) == (EdInteriorFlag != 0); // (TownPartnerShown's own test, for this player's walker)
}

bool TownMemberPickable(int chara) {
    return TownPickable(chara);
}

// coop-memberstage4 (item 5, the bodies of players 3 to 6 on a floor: design for six, test with two; "prove by numbers what can
// be"): DC_COOP_TEST_BODY_BUDGET=1 on a dungeon floor too, once, at its 120th tick of play: the same measure (every member's dungeon
// model and weapon as one more body each, in free blocks of the test's own, deleted after), so the floor's texture table says how
// many more players' bodies it holds (players 3 to 6: four more, the game's player and the partner body loaded already; a body of
// theirs would be loaded by the same LoadBodyInto, as every town body is). A player never sets the variable.
void CoopBodyBudgetFloorTest() {
    static const bool on = TestEnvOn("DC_COOP_TEST_BODY_BUDGET");
    COOP_LOCAL_FN(test) static bool       done = false;
    COOP_LOCAL_FN(test) static int        ticks = 0;

    if (!on || done || mode != GAME_MODE_DUNGEON || !CoopPlainPlay() || BtEventMode != 0 || UserStatus == nullptr || ++ticks < 120) {
        return;
    }
    done = true;
    char place[48];

    std::snprintf(place, sizeof place, "floor %d (players' bodies on it)", (int) UserStatus->cur_floor + 1);
    BodyBudgetMeasure("dungeon", selectMapNo, place);
}

// R3 S2b (Jep 11-29, same rules for everyone): the member this copy's own player plays in town (its walker or skin's: the members' word,
// else its body's pick), read by a copy apart for its own player (the trade across zones' offer, its body before a trade, a floor merge's
// sender, the member a copy apart on a floor goes on as). It was player 2's on every copy: player 3's copy apart offered player 2's member
// (Xiao standing in with no player 2) as its own in a trade's ask. With no word nor pick of its own yet, player 2's stand-in as before.
// The places that mean player 2 by number (her talk's name, the town Allies page's player 2) read TownMemberTwo. DC_COOP_MUTATE=town_member_two
// (twin): player 2's, as before.
int TownPlayerMember() {
    const int own = coop::OwnPlayer().n();

    if (own < 2 || own > coop::kMaxPlayers || Mutated("town_member_two")) {
        return TownMember();
    }
    const int chara = TownWalkerMember(own);

    return chara >= 0 ? chara : TownMember();
}

int TownMemberHook(int player) {
    return TownMemberHookOf(player);
}

int TownMemberTwo() {
    return TownMember();
}

// R3 S2b (Jep 11-29, the speaker's name by the player talked to): player p's town member (1-6), the talk's player (in a talker's scope, else
// the live event's: 0 with none) and the player whose event a merge carried (0 none).
// v0.3 playtest 1 item 9 (Jep 11-30: Jep's player 1 as Ungaga was called Toan by the villagers): player 1's is the members' word too
// (the member his town body shows, the members' word Member(0), by GameBodyMember's rule without its draw-only twin, as FishMember: every
// copy's line alike), -1 while Toan himself stands for him (he plays Toan; the stand-in rule's story scene: GameBodyToanNeeded), so a line
// names who is on screen. It was -1 always ("the game's Toan"), from before player 1 kept his own member's body in town and through talks
// (coop-p1body, coop-ownbody). DC_COOP_MUTATE=spoken_to_p1_toan (twin): -1, as before.
int TownMemberOfPlayer(int player) {
    if (player == 1) {
        if (Mutated("spoken_to_p1_toan") || !Enabled() || Mutated("p1body_off") || JoinerPlaysOwnGame() || g_town_skin || GameBodyToanNeeded() != nullptr) {
            return -1;
        }
        const int member = coop::Member(0);

        return member > CHARA_TOAN && member < 6 && !WalkerShowsMember(member) ? member : -1;
    }
    return player >= 2 && player <= coop::kMaxPlayers ? TownWalkerMember(player) : -1;
}

int CoopTownTalkPlayer() {
    return g_talker_scope != 0 ? g_talker_scope : LiveTalker();
}

int CoopTownSwapDeferredPlayer() {
    return g_defer.on != 0 && g_defer.player >= 1 && g_defer.player <= coop::kMaxPlayers ? g_defer.player : 0;
}

} // namespace coop

// coop-bagapart (Jep's 2026-10-27 playtest: "P2 has P1's inventory when P1 isn't in the area"): player 2's copy apart in a
// town or a building plays Toan with her member drawn in his place, and her bag is the game's pack (coop_worlds' SwapBags),
// so the town's own menu (Item, Weapon, Allies) showed her items under Toan's name, portrait, weapons and status. Around its
// init, step and draw her member is the party's current one, as her linked menu has it (coop_townmenu's ViewBegin).
// coop-townally (11-16): its end once took a cur_chara her menu changed as her pick, but retail's town Allies page never changed
// it (BATTLE_MENU_MODE_TOWN refuses the Cross): that pick is the page's own now (coop_prompt's TownAlliesPick, every player).
static int g_apart_menu_chara = -1;

void CoopTownApartMenuBegin() {
    CUserStatus *status = SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;
    COOP_LOCAL_FN(log) static bool  said = false;

    g_apart_menu_chara = -1;
    if (!Enabled() || status == nullptr) {
        return;
    }
    // v0.3 playtest 2 item 7 (Jep 11-30, never-see-Toan; same rules for players 1-6): player 1's copy running retail's own town menu
    // (alone, or apart) showed Toan's pages while he played another member: the swap below was a joiner's alone. Now his own member too
    // (TownMemberOf(0), none while he plays Toan), as his linked engine's (coop_townmenu's ViewBegin). DC_COOP_MUTATE=p1menu_toan (twin):
    // the game's player (Toan in town), as before.
    // (one rule, players 1-6, the review's: retail's own town menu runs on a copy that is not linked (alone, or apart): its player is this
    // copy's own, its pages that player's member, ShownMember's. It was two: a joiner apart its skin's member, player 1's copy alone his.)
    const int own = coop::OwnPlayer().or_host().n();
    const bool twin = own == 1 ? Mutated("p1menu_toan") : false;
    const int  member = NetplayLinkUp() || twin ? -1 : coop::ShownMember(own);

    if (member < 0 || member == status->cur_chara) {
        return;
    }

    g_apart_menu_chara = status->cur_chara;
    status->cur_chara = (s8) member;
    if (!said) {
        said = true;
        std::fprintf(stderr, "coop-town: player %d's menu apart shows member %d (the game's player is %d)\n", coop::OwnPlayer().n(), (int) status->cur_chara, g_apart_menu_chara);
    }
}

void CoopTownApartMenuEnd() {
    CUserStatus *status = SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;

    if (g_apart_menu_chara < 0 || status == nullptr) {
        return;
    }

    status->cur_chara = (s8) g_apart_menu_chara;
    g_apart_menu_chara = -1;
}

namespace {

// A linked copy in a town proper (not a house, whose modes are its own), the per-player pause and Georama on.
bool OwnPauseAndGeorama() {
    return Enabled() && NetplayHasPlayer() && EdInteriorFlag == 0;
}

bool PausedFromWalking() {
    return ::GameMode == ED_MODE_RETURN_MENU_WALK;
}

bool InGeorama(int mode) {
    return mode == ED_MODE_GEORAMA || mode == ED_MODE_GEORAMA_MENU_INIT || mode == ED_MODE_GEORAMA_MENU || mode == ED_MODE_RETURN_MENU_GEORAMA;
}

} // namespace

bool CoopTownSplitForTest() {
    static const int at = TestEnvInt("DC_COOP_TOWN_SPLIT", 0);
    COOP_LOCAL_FN(test) static bool      done = false;

    if (at <= 0 || done || !TestJoinerCopy() || ::GameMode != ED_MODE_WALK || g_town_warp_ticks < at) {
        return false;
    }

    done = true;
    std::printf("coop: town split test at tick %d: player 2's copy alone pauses\n", g_town_warp_ticks);
    return true;
}

std::uint32_t CoopTownModeSum() {

    // Packed, one field each: GameMode, then his pause, Georama and menu, then her Georama, parts menu and menu.
    std::uint32_t sum = (std::uint32_t) (::GameMode & 0xFF);

    sum |= (PausedFromWalking() ? 1u : 0u) << 8;
    sum |= (InGeorama(::GameMode) ? 1u : 0u) << 9;
    sum |= (CoopTownP1Menu() ? 1u : 0u) << 10;
    sum |= (CoopP2Building() ? 1u : 0u) << 11;
    sum |= (CoopP2MenuOpen() ? 1u : 0u) << 12;
    sum |= (CoopP2TownMenuOn() ? 1u : 0u) << 13;
    sum |= (std::uint32_t) (EdInteriorFlag & 0xFF) << 16;
    return sum;
}

// coop-townmenus: Toan while his menu is open in the linked town: he stands and breathes (his standing motion played on,
// as retail's talk does), not frozen mid-step (Jep, 2026-10-24: "P1's animation completely freezes when they're in the
// triangle menu instead of going idle"). Both copies step it. DC_COOP_MUTATE=p1menu_frozen: not stepped, as before (twin).
static void ToanIdleInMenu() {
    // coop-stage4 4b: his local menu leaves the town in its walk, his pad routed to nothing: Toan stands in the walk's own idle.
    if (CoopTownP1MenuLocal() && Chara != nullptr && Chara->frame != nullptr) {
        COOP_LOCAL_FN(log) static int local_ticks = 0;

        if (CoopDebug() && ++local_ticks % 30 == 1) {
            std::printf("coop-town: Toan in his menu: motion %d time %.2f (the town's walk)\n", Chara->motion_no, Chara->motion_type.state.time);
        }
        return;
    }
    if (Chara == nullptr || Chara->frame == nullptr || !CoopTownP1Menu() || ::GameMode != ED_MODE_MENU || Mutated("p1menu_frozen")) {
        return;
    }

    Chara->motion_no = 0;
    Chara->motion_flags = 0;
    Chara->motion_speed = -1.0f;
    Chara->SetVelocity(CVector3_f_(0.0f, 0.0f, 0.0f));
    Chara->Step();
    Chara->ShadowStep();
    Chara->ClothStep(0);

    COOP_LOCAL_FN(log) static int ticks = 0;

    if (CoopDebug() && ++ticks % 30 == 1) {
        std::printf("coop-town: Toan in his menu: motion %d time %.2f\n", Chara->motion_no, Chara->motion_type.state.time);
    }
}

// coop-pt1108c (Jep's 11-08 playtest: time runs with both players in Georama's parts menus; his rule, coop-menuanim: the world stops only when
// every player in the zone is paused or in a menu): since his menus went local the town stays in its walk under them (coop-stage4 4b), and the
// walk's step runs the clock. With her in a menu of hers too, or paused, the clock stands, every copy alike from the bits. Only the clock so far:
// the town's people and water still step.
static float g_clock_before = 0.0f;
static float g_now_before = 0.0f;

// townclock36 (12-01): every other present player (TownPlayerPresent: each one's own town walker), not player 2 alone: with players 1 and 2 in
// menus the clock was put back after each step while player 3 walked free. Each in a menu state of theirs (InMenuState), the pair partner's own
// Georama menu too (CoopP2MenuOpen: that walker's record). DC_COOP_MUTATE=clock_floor_table (twin): player 2's alone, as before.
static bool EveryoneInMenus() {
    // coop-townrings: each player's element ring in town is a menu of theirs, as on a floor (coop_wheel.cpp)
    if (!OwnPauseAndGeorama() || CoopWorldsPairApart() || ::GameMode != ED_MODE_WALK || !(CoopTownP1MenuLocal() || coop::ElementRingOpen(coop::kHost))) {
        return false;
    }
    if (Mutated("clock_floor_table")) {
        return TownOf(2).visible && (coop::PlayerInMenu(2, coop::kActorMenuTown) || CoopP2TownPaused() || CoopP2MenuOpen() || coop::ElementRingOpen(coop::PlayerNum{2})); // sixlint: player 2's town walker's own menus (CoopP2*)
    }
    int others = 0;

    for (int k = 1; k < coop::kMaxPlayers; k++) {
        if (!TownPlayerPresent(k)) {
            continue;
        }
        if (!InMenuState(k) && !(k + 1 == TownBesidePlayer() && CoopP2MenuOpen())) {
            return false;
        }
        others++;
    }
    return others > 0;
}

// coop-pt1109c (Jep 11-09, playtest items 1b, 1c): retail's clock (MainEditMode) steps only in the town's walk, so his talk stood the clock on
// both copies while hers did not, and it asks for the day change whatever anyone is doing, so the change's event ran over her talk. In co-op
// time runs through anyone's talk, on both copies, and the day change waits until nobody is talking: the clock goes on, so a change owed through a
// long talk plays once, with the clock as it then is (the LAST period, whatever passed). All of it reads GameMode and her talk's state, which step
// alike on both copies, so it plays on one tick. Alone, as retail. Owed is kept apart from change_time_event: that flag stands the clock and shuts
// the menus (retail's waits of moments), and a talk can be long.
// Twins (opt8: a carried talk on retail's mode alone now; its clock twin went with the together path): day_change_no_hold (no wait), day_change_each (one play for each period owed). coop-joinload: day_change_each retired with its
// row (x-town-talk-time-his~each, gone in coop-daytrans): the owed path is reached under daytrans_off alone, so no row could turn it on.
namespace coop {
namespace {
int g_day_change_owed = 0;      // the changes owed through a talk (state set: both copies alike)
COOP_SHARED(g_day_change_owed);
int g_day_change_owed_loop = 0; // loop_counter as the first was owed: lower later, the town was set up again and its event went with it
COOP_SHARED(g_day_change_owed_loop);
} // namespace
} // namespace coop

// coop-scriptmenus: one player's own town event (the sign, its script's menus) is a talk to this rule (Jep's talk rule, pt1109c): the clock
// runs on for the others and a period's change waits for its end. It was stopped short of the hour instead (coop-pt1108f's bandaid).
// DC_COOP_MUTATE=ownevent_clock_short (twin): short of the hour, as before.
static bool OwnEventTalkClock() {
    return CoopTownOwnTownEvent() != 0 && !Mutated("ownevent_clock_short");
}

bool CoopTownDayChangeHeld() {
    // coop-daytrans (Jep 11-11): together outdoors the change no longer waits for anyone: it starts at once in its world slot, its scene for
    // the players free, the others skip it (CoopDayTransStart). Its parked-event hold (eventslots: a scene begun under a parked event's menu
    // parted the copies) is gone with its cause: the event fade stepped in the draw (CoopTownFadeStepped). coop-daytrans2: apart nothing
    // holds it either: the link is down there (Linked false), and retail's talk mode stands the clock (MainEditMode steps it in the walk
    // alone), so no period falls due in a talk apart (x-town-daytrans apart). The hold below is reached under daytrans_off alone; its own
    // twin day_change_no_hold, which no row could turn on to a failure (apart it changed nothing), went with it.
    if (CoopDayTransTakes()) {
        return false;
    }
    return Linked() && (::GameMode == ED_MODE_TALK || CoopTalkAny() || OwnEventTalkClock()); // (opt8: anyone's talk, from its slot; coop-scriptmenus: one player's own town event)
}

// cand57 (opt8 with coop-scriptmenus): the clock steps through a talk or one player's own town event as through a walk, for the others (Jep's talk
// rule, pt1109c), unless every present player is in a talk or a menu (opt8's CoopTalkWorldHeld, Jep 11-09). opt8 keeps his talk together in the
// walk's mode, so the walk's own rule (editloop: walking and not held) covers it; this covers the town's own talk mode and the own event.
// (coop-daytrans2: apart the link is down and a copy is one player: retail's talk mode stands the clock, so no period falls due in a talk
// there.)
bool CoopTownClockRunsInTalk() {
    const bool linked = Linked();

    return linked && (::GameMode == ED_MODE_TALK || OwnEventTalkClock()) && !CoopTalkWorldHeld();
}

bool CoopTownOwnEventClockShort() {
    return CoopTownOwnTownEvent() != 0 && Mutated("ownevent_clock_short");
}

// The clock crossed a period this step. True: it waits, the caller doesn't ask for the event.
bool CoopTownDayChangeOwe(int from, int to) {
    if (!CoopTownDayChangeHeld()) {
        return false;
    }
    if (coop::g_day_change_owed == 0) {
        coop::g_day_change_owed_loop = loop_counter;
    }
    coop::g_day_change_owed++;
    std::fprintf(stderr, "coop-town: the day change waits for a talk (period %d to %d, %d owed, clock %.3f, link tick %lld)\n", from, to, coop::g_day_change_owed, NowTime,
                 (long long) NetplayLinkTick());
    return true;
}

// Each step of the clock: true when a change owed may ask for its event now.
bool CoopTownDayChangeOwedNow() {
    if (coop::g_day_change_owed == 0) {
        return false;
    }
    if (loop_counter < coop::g_day_change_owed_loop) { // (as retail's change_time_event: set up again, none)
        coop::g_day_change_owed = 0;
        return false;
    }
    if (CoopTownDayChangeHeld() || change_time_event != 0) {
        return false;
    }
    coop::g_day_change_owed = 0;
    std::fprintf(stderr, "coop-town: nobody's talking: the day change asked for (%d still owed, clock %.3f, link tick %lld)\n", coop::g_day_change_owed, NowTime,
                 (long long) NetplayLinkTick());
    return true;
}

void CoopTownDayChangeStarted() {
    std::fprintf(stderr, "coop-town: the day change starts at link tick %lld, clock %.3f, period %d, %s\n", (long long) NetplayLinkTick(), NowTime, EdGetTime(NowTime),
                 CoopTalkAny() || ::GameMode == ED_MODE_TALK ? "someone talking" : "nobody talking");
    std::fflush(stderr);
}

// coop-daytrans (cause of what eventslots' dayhold guarded, x-eventslots dayhold~ignored run past its scene: OUT OF SYNC at 660): the
// event engine's fade (fade_col, fade_in_out, fade_end) is the event's state, a script waiting on its end (_CHECK_FADE), and retail steps
// it in its draw (EdFadeInOut). Linked, a copy whose player has a menu of their own open draws that menu (CoopTownDrawnMode), not the
// town: its EdFadeInOut was not reached. There the board's closing fade-in stood at alpha 40.53 on the bait-menu player's copy and ran to
// 0 on the other's; event 0x84's own fade then ended 16 ticks apart (its scene over at 614 and 630) and the copies parted. In the linked
// town outdoors the fade steps once a tick on every copy, at the town's frame (and each event slot's fade in its own step), and the
// draw only draws it.
namespace dc::game {
void EdFadeStep(); // editloop3.cpp (coop-daytrans)
} // namespace dc::game

bool CoopTownFadeStepped() {
    return Linked() && mode == GAME_MODE_EDIT && EdInteriorFlag == 0;
}

void CoopTownFadeTick() {
    g_draw_frame++; // coop-warplight: this tick's frame (the draw order trace)
    TownWarpLightStep();
    WarpLightTrace(); // (each town tick, drawn or not)
    if (CoopTownFadeStepped()) {
        dc::game::EdFadeStep();
    }
}

// Test hook (DC_COOP_TEST_TALK_CLOCK=A,B[,her|,event]): 60 ticks into a talk (his; with ",her" hers with his over; coop-scriptmenus: with ",event" one
// player's own town event) the clock to A, 120 later to B, on both copies alike, so a talk crosses two periods in seconds (set before a period's end, the
// clock's own step crosses it); its clock said every 30 ticks.
static void TalkClockForTest() {
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_TALK_CLOCK"));
    COOP_LOCAL_FN(test) static float     a = -1.0f;
    COOP_LOCAL_FN(test) static float     b = -1.0f;
    COOP_LOCAL_FN(test) static long long from = -1;
    COOP_LOCAL_FN(test) static int       stage = 0;
    COOP_LOCAL_FN(test) static bool      her = spec != nullptr && std::strstr(spec, "her") != nullptr;
    COOP_LOCAL_FN(test) static bool      own_event = spec != nullptr && std::strstr(spec, "event") != nullptr;
    COOP_LOCAL_FN(test) static bool      parked = spec != nullptr && std::strstr(spec, "parked") != nullptr; // (coop-eventslots: anyone's own event in their parked slot)

    if (spec == nullptr || SaveData == nullptr || (a < 0.0f && std::sscanf(spec, "%f,%f", &a, &b) != 2)) {
        return;
    }

    const bool game_player_talks = g_talks[0].on || ::GameMode == ED_MODE_TALK; // (opt8: from its slot together)
    const bool talk = parked ? CoopEventSlotsAnyParked() : own_event ? CoopTownOwnTownEvent() != 0 : her ? CoopTownHerTalkOn() && !game_player_talks : game_player_talks;

    if (!talk) {
        from = -1;
        return;
    }
    if (from < 0) {
        from = NetplayLinkTick();
    }

    const long long n = NetplayLinkTick() - from;

    if (n % 30 == 0) {
        std::fprintf(stderr, "coop-town: test: talk clock %.4f at link tick %lld\n", SaveData->GetNowTime(), (long long) NetplayLinkTick());
    }
    if ((stage == 0 && n >= 60) || (stage == 1 && n >= 180)) {
        const float to = stage == 0 ? a : b;

        NowTime = to;
        SaveData->SetNowTime(to);
        stage++;
        std::fprintf(stderr, "coop-town: test: talk clock to %.4f (%d of 2) at link tick %lld\n", to, stage, (long long) NetplayLinkTick());
    }
    std::fflush(stderr);
}

void CoopTownClockStepBegin() {
    TalkClockForTest();
    if (SaveData != nullptr) {
        g_clock_before = SaveData->GetNowTime();
        g_now_before = NowTime;
    }
}

static void ClockHoldStepEnd() {
    COOP_LOCAL_FN(log) static bool was = false;
    const bool  holds = EveryoneInMenus();

    if (holds && SaveData != nullptr) {
        SaveData->SetNowTime(g_clock_before);
        NowTime = g_now_before;
    }
    if (holds != was) {
        was = holds;
        std::fprintf(stderr, "coop-town: the clock %s (every player in a menu or paused), link tick %lld\n", holds ? "holds" : "runs", (long long) NetplayLinkTick());
    }
}

void CoopTownStepAside() {
    ClockHoldStepEnd();
    if (OwnPauseAndGeorama() && (PausedFromWalking() || InGeorama(::GameMode) || CoopTownP1Menu())) { // coop-town: and his menu
        CoopTownStep();
    }
    if (OwnPauseAndGeorama()) {
        ToanIdleInMenu();
    }
    FishBodiesClothStep(); // coop-gorofish: every town tick, whatever its mode, after its step (the editloop's last call)
}

// coop-localfix (Jep, 2026-10-26: no menu blocks the other player; coop-stable1's -P1Busy menu found her Cross at a door
// ignored while his town menu or pause was open: her door check ran only in the town's walk mode). Her door is looked for
// while she walks beside his menu or pause too (editloop, after CoopTownStepAside).
bool CoopTownHerDoorAside() {
    // (doors 2/2: his Georama too, where she walks on as under his pause; DC_COOP_MUTATE=aside_door_no_georama: not there, twin.)
    // coop-pt1109f (Jep 11-09: either player): and his talk: she walks on through it (CoopTownWalksThroughHisTalk), but her doors stayed shut, as his talk's mode is no walk.
    // DC_COOP_MUTATE=aside_door_no_talk (twin): not there, as before.
    return OwnPauseAndGeorama() && (PausedFromWalking() || CoopTownP1Menu() || (InGeorama(::GameMode) && !Mutated("aside_door_no_georama"))) &&
           !Mutated("aside_door_held");
}

// Her door found while his menu or pause holds the town's mode, on both copies alike: the pair splits now. His copy keeps
// his menu or pause (a building's door: GotoInterior's split keeps him outside; the cave's: its event never runs there).
// Her copy ends his menu or pause, which it was stepping out of sight, and goes on with her door. Returns whether this
// copy runs her door's event.
// R3 S7b (Jep, same rules for everyone): walker player's (2-6), its own pose and its own door's gate; the split under his menu is the
// opener's copy's (its own number, not player 2's).
bool CoopTownHerDoorTakesOver(bool cave) {
    return CoopTownWalkerDoorTakesOver(2, cave);
}

bool CoopTownWalkerDoorTakesOver(int player, bool cave) {
    // coop-doorgate: her Cross at the cave door while B1's story needs both players: nothing starts (before any split under
    // his menu). Her building's door under his menu or pause too: its room's gate, before her copy ends his menu (GotoInterior
    // would refuse it after, his copy still in the menu).
    if (cave && CoopWorldsCaveDoorRefused(player)) {
        return false;
    }
    if (!cave) {
        DoorLeaveNote(player); // coop-dooranim
    }

    if (!CoopTownHerDoorAside()) {
        return true;
    }

    if (sceVu0FVECTOR pos, rot; !cave && EditMapInfo != nullptr && CoopTownWalkerPose(player, pos, rot)) {
        ED_EVENT_PARAM param;

        if (EdGetEvent(EditMapInfo->work.events.points, EditMapInfo->event_count, &param, pos, rot, NowTime) != 0 && param.point != nullptr &&
            param.kind == ED_EVENT_POINT_DOOR && CoopWorldsDoorRefused(param.point->destination, player)) {
            return false;
        }
    }

    const bool menu = CoopTownP1Menu();
    const bool talk = false; // (opt8: his talk together is from its slot, the town walking: her door is the walk's own)
    const char *what = menu ? "menu" : talk ? "talk" : InGeorama(::GameMode) ? "Georama" : "pause";
    const int  me = coop::LinkPlayer().n(); // (before the split: apart, the link is down)

    std::fprintf(stderr, "coop-town: player %d's door (%s) under player 1's %s\n", player, cave ? "the cave" : "a building", what);
    std::fflush(stderr);
    if (cave) {
        CoopWorldsSplitForEvent(player);
    }
    if (me != player) {
        return !cave;
    }
    if (menu) {
        EdClearItemOverFlag();
        EdExitMenu();
    }
    if (talk) { // coop-pt1109f: his talk goes on on his copy; here, where it ran out of sight, its window closes with the mode
        EdTalkWindowReset();
        NowCamera = &MainCamera;
    }
    ::GameMode = ED_MODE_WALK;
    std::fprintf(stderr, "coop-town: player %d's copy ends player 1's %s for its door\n", player, what);
    return true;
}

// coop-menuanim (Jep, 2026-10-24: Toan's menu "freezes all of the animations playing. it shouldnt let him walk, but it should
// still dim the screen, but since he can still get hit, he should be able to see the world animations updating behind the
// menu"): the world stops only when every player in the zone is paused or in a menu. While player 1's battle menu (drawn over
// the live town, coop_townmenu) or his pause holds the town's mode in a linked town and player 2 is in it, neither paused nor
// in her menu, both copies step the town as its walk does but for Toan (editloop: the water, wind, map animations and the
// villagers; the clock stays, so no time change starts under them). DC_COOP_MUTATE=p1menu_still (his menu over its still
// frame) and p1pause_still (his pause): the town holds, as before (twins).
bool CoopTownWorldRunsAside() {
    // (the twin, sure of its divergence: her shown body was there only while her leave's fade, kHerLeaveMs of wall clock then, outlasted
    // the merge's take; a slower take found her put away (CurTown().visible and CoopTownP1MenuLive's TownPartnerShown both off) and the
    // town held on both. Under the mutation the sender's town runs under his settled menu whatever her body; the joiner's holds.)

    // coop-a3-townaside (same rules, found by A3's typing): another present player walking free (players 2-6, each its own town walker, not in
    // its own pause or town menu) keeps the town running; it was player 2 alone, so with the lobby's first joiner at seat 3 (nobody player 2)
    // the town held under his pause or menu while that player walked (test_trianglemenu's pause row at --seat 3).
    // DC_COOP_MUTATE=aside_player_two_only (twin): player 2's alone, as before.
    bool other_free = false;

    for (const coop::PlayerNum p : coop::Joiners()) {
        other_free = other_free || (TownPlayerPresent(p.slot()) && !CoopTownWalkerPaused(p) && !coop::PlayerInMenu(p, coop::kActorMenuTown));
    }
    if (Mutated("aside_player_two_only")) { // (the twins: player 2's alone, as before)
        other_free = TownOf(2).visible && !CoopP2TownPaused() && !coop::PlayerInMenu(2, coop::kActorMenuTown);
    }
    if (!OwnPauseAndGeorama() || !other_free) {
        return false;
    }
    // coop-pt1106-lockup (x-town-stayermenu: OUT OF SYNC at 60 after a merge's take with his menu open): apart he has the town alone, and it holds
    // under his menu as a game alone's does, till the merge: her body's stale bit let it run on the sender's recorded ticks alone, and the
    // joiner's replay held it, a tick's rand apart for good.
    if (CoopWorldsPairApart()) {
        return false;
    }
    if (PausedFromWalking()) {
        return !Mutated("p1pause_still");
    }
    return CoopTownP1MenuLive();
}

// coop-roommenu (Jep's 2026-10-28 online playtest, both in the mayor's house: P1's menu stopped the room and the mayor;
// "it should keep moving for both"): in a room as in the town, while his battle menu is opening or open and she is in the
// room, neither paused nor in her menu, both copies step the room as its walk does but for Toan (edit_in: the room's object
// animations, water and people; Toan stands and breathes). DC_COOP_MUTATE=roommenu_still (twin): the room holds, as before.
// Decided once a tick after her step (CoopTownRoomMenuNote): the room's first step (CoopTownInteriorStep()) puts her body
// away and her own step shows her again, so asked before it she was never there.
namespace {
bool g_room_shown = false; // her body shown in the room as her step left it this tick
bool g_room_runs = false;
} // namespace

void CoopTownRoomMenuTrace();

// coop-a3-roomrule (same rules, found by A3's typing): another player here is any of players 2-6 whose own town walker is shown on this
// side of the door (and, free, neither in its own pause nor its town menu). The room and his menu over the live world asked the pair
// partner's body and player 2's pause and menu (with the joiner seated at 3, nobody player 2). Only his lockstep menu (retail's mode,
// the p1townmenu_lockstep twin) reads these now: his town menus are local, so no player sees the change; no row of its own.
static bool OtherPlayerHere(bool free) {
    for (const coop::PlayerNum p : coop::Joiners()) {
        const bool here = TownPlayerPresent(p.slot()) && TownBodyIndoor(p.slot()) == (EdInteriorFlag != 0);

        if (here && (!free || (!CoopTownWalkerPaused(p) && !coop::PlayerInMenu(p, coop::kActorMenuTown)))) {
            return true;
        }
    }
    return false;
}

bool CoopTownOtherPlayerShown() {
    return OtherPlayerHere(false);
}

void CoopTownRoomMenuNote() {
    g_room_shown = EdInteriorFlag != 0 && OtherPlayerHere(false);
    g_room_runs = EdInteriorFlag != 0 && Linked() && CoopTownIndoorP1Menu() && OtherPlayerHere(true) && !Mutated("roommenu_still") && !Mutated("p1menu_still");
    CoopTownRoomMenuTrace();
}

bool CoopTownRoomRunsAside() {
    return EdInteriorFlag != 0 && g_room_runs;
}

bool CoopTownRoomPartnerShown() {
    return EdInteriorFlag != 0 && g_room_shown;
}

// (the room's mode is edit_in's own static, not the town's ::GameMode; noted where its menu is asked about mid-tick)
namespace {
int g_room_mode_now = -1;
} // namespace

void CoopTownNoteRoomMode(int mode) {
    g_room_mode_now = mode;
}

int CoopTownRoomModeNow() {
    return EdInteriorFlag != 0 ? g_room_mode_now : -1;
}

// DC_COOP_DEBUG: each change of whether the room runs under his menu, and every 30 ticks it runs the first villager drawn
// (the mayor in i01h06) and its motion clock, for the tests (w-indoor -Case roommenu).
void CoopTownRoomMenuTrace() {
    TownScopeIf hook(HookPlayer()); // (R3 S11 town: the hook's player)
    COOP_LOCAL_FN(log) static int was = -1;
    COOP_LOCAL_FN(log) static int ticks = 0;
    const bool local = CoopTownP1MenuLocal(); // coop-stage4 4b: his local menu: the room walks on
    const int  now = EdInteriorFlag == 0 || !Linked() || (!CoopTownIndoorP1Menu() && !local) ? -1 : CoopTownRoomRunsAside() || local ? 1 : 0;

    if (now != was) {
        was = now;
        ticks = 0;
        if (now >= 0) {
            std::fprintf(stderr, "coop-town: the room %s under player 1's menu (%s, link tick %lld; her body shown %d on this side %d, paused %d, her menu %d)\n",
                         now ? "runs" : "holds", EdInteriorName, (long long) NetplayLinkTick(), CurTown().visible ? 1 : 0, BodyIndoors() ? 1 : 0,
                         CoopP2TownPaused() ? 1 : 0, CoopP2TownMenuOn() ? 1 : 0);
            std::fflush(stderr);
        }
    }
    if (now != 1 || !CoopDebug() || ++ticks % 30 != 1) {
        return;
    }
    for (int i = 0; i < 10; i++) {
        if (EdVillager[i].initialized != 0 && EdVillager[i].draw_enabled != 0) {
            std::fprintf(stderr, "coop-town: under player 1's menu in the room villager %d motion %d time %.2f, link tick %lld\n", i, EdVillager[i].motion_no,
                         EdVillager[i].motion_type.state.time, (long long) NetplayLinkTick());
            break;
        }
    }
}

void CoopTownRoomMenuDrawn(bool drawn, float projection, float room_projection) {
    COOP_LOCAL_FN(log) static int frames = 0;

    if (EdInteriorFlag == 0 || !Linked() || (!CoopTownIndoorP1Menu() && !CoopTownP1MenuLocal())) { // (coop-stage4 4b: or his local menu)
        frames = 0;
        return;
    }
    if (CoopDebug() && frames++ % 30 == 0) {
        std::fprintf(stderr, "coop-town: room frame under player 1's menu on player %d's copy: room %s, projection %.0f (the room's %.0f), live %d, link tick %lld\n",
                     coop::LinkPlayer().n(), drawn ? "drawn" : "not drawn", projection, room_projection, CoopTownP1MenuLive() ? 1 : 0,
                     (long long) NetplayLinkTick());
    }
}

namespace {
long long g_room_menu_opened = -1; // coop-roommenu test hook: the link tick his menu opened on, -1 before
COOP_LOCAL(g_room_menu_opened, "a test's hook or line (this copy's)");
} // namespace

bool CoopTownRoomMenuTestOpen() {
    TownScopeIf hook(HookPlayer()); TalkerIf hook_talker(HookPlayer()); // (R3 S11 town: the hook's player)
    static const char *const spec = TestEnv("DC_COOP_TEST_ROOM_MENU");
    COOP_LOCAL_FN(test) static bool              done = false;
    int                      at = 0, hold = 0;

    // coop-hertalk test hook (DC_COOP_TEST_TALK_MENU=N:H): his menu opens N link ticks into her talk (both copies alike) and
    // closes H ticks after it opened, as DC_COOP_TEST_ROOM_MENU's.
    static const char *const talk_spec = TestEnv("DC_COOP_TEST_TALK_MENU");

    if (!done && talk_spec != nullptr && g_talks[TalkSlotOf()].on && std::sscanf(talk_spec, "%d:%d", &at, &hold) >= 1 && NetplayLinkTick() - g_room_event.talk_tick >= at) {
        done = true;
        g_room_menu_opened = NetplayLinkTick();
        std::fprintf(stderr, "coop-town: test: player 1's menu opens in the room %s at link tick %lld (her talk %lld ticks on)\n", EdInteriorName,
                     g_room_menu_opened, NetplayLinkTick() - g_room_event.talk_tick);
        std::fflush(stderr);
        return true;
    }

    if (done || spec == nullptr || EdInteriorFlag == 0 || !Linked() || CoopWorldsPairApart() || !CurTown().visible || std::sscanf(spec, "%d:%d", &at, &hold) < 1 ||
        g_indoor.ticks < at) {
        return false;
    }
    done = true;
    g_room_menu_opened = NetplayLinkTick();
    std::fprintf(stderr, "coop-town: test: player 1's menu opens in the room %s at link tick %lld (her step %d)\n", EdInteriorName, g_room_menu_opened,
                 g_indoor.ticks);
    std::fflush(stderr);
    return true;
}

bool CoopTownRoomMenuTestClose() {
    static const char *const spec = TestEnv("DC_COOP_TEST_ROOM_MENU") != nullptr ? TestEnv("DC_COOP_TEST_ROOM_MENU") : TestEnv("DC_COOP_TEST_TALK_MENU");
    int                      at = 0, hold = 0;

    if (spec == nullptr || g_room_menu_opened < 0 || std::sscanf(spec, "%d:%d", &at, &hold) < 2 || NetplayLinkTick() < g_room_menu_opened + hold) {
        return false;
    }
    std::fprintf(stderr, "coop-town: test: player 1's menu closes in the room at link tick %lld\n", (long long) NetplayLinkTick());
    std::fflush(stderr);
    g_room_menu_opened = -1;
    return true;
}

namespace dc::game {
void EdGetFadeColor(float *colour); // editloop3: the editor fade
} // namespace dc::game

// coop-doorprompt: test hook DC_COOP_DOORPROMPT=N (l-local-play -CaveKey): at link tick N, both copies together, the party's
// pack gets the cave key (unless it holds one) and game flag 1 is cleared (the cave door locked, as before its key's first
// use). From then each town tick logs what changes: the town's mode (an event: the game's Use Item window), the screen
// going dark and clearing (the editor fade past 32 of 128, clear at 16), game flag 1. Read only but for the key and flag.
static long long g_door_prompt_armed = -1; // the link tick it armed on, -1 before (CoopTownDoorPromptArmed)

long long CoopTownDoorPromptArmed() {
    return g_door_prompt_armed;
}

static void DoorPromptTest() {
    static const int at = TestEnvInt("DC_COOP_DOORPROMPT", -1);
    COOP_LOCAL_FN(test) static bool      armed = false;
    COOP_LOCAL_FN(test) static int       game_mode = -1;
    COOP_LOCAL_FN(test) static int       flag = -1;
    COOP_LOCAL_FN(test) static bool      dark = false;

    if (at < 0 || SaveData == nullptr) {
        return;
    }

    const long long tick = NetplayLinkTick();

    if (!armed) {
        // (coop-cavedoorfix: and not before a state file the copy is to load has been put back, as the tests' presses)
        if (tick < at || !CoopWorldsPartnerMayStart(nullptr, -1) || NetplayStateLoadPending()) {
            return;
        }
        // coop-fixtures (2026-11-01, the root-cause rule: a step waits on what it depends on, not a tick picked with room to
        // spare): N = 0 arms once a test warp has put a player on the cave door and they have landed there (within 12 of it:
        // Toan the same height two ticks running, her town body on its ground), on both copies the same tick.
        if (at == 0) {
            // (Toan: his height steady, within 0.1 tick to tick, for 10 ticks: his ground follow moves it by a hair)
            COOP_LOCAL_FN(test) static float  last_y = -1.0e9f;
            COOP_LOCAL_FN(test) static int    steady = 0;
            sceVu0FVECTOR at = {0.0f, -1.0e9f, 0.0f, 1.0f};

            if (Chara != nullptr) {
                Chara->GetPosition(at); // (the town's Toan, which the gate warp moves)
            }
            const bool toan_near = std::hypot(at[0] - 910.0f, at[2] + 498.0f) < 12.0f;

            steady = toan_near && std::fabs(at[1] - last_y) < 0.1f ? steady + 1 : 0;
            const bool toan = steady >= 10;
            const bool   her = std::hypot(CurTown().pos[0] - 910.0f, CurTown().pos[2] + 498.0f) < 12.0f && CurTown().has_ground && CurTown().airborne == 0;

            last_y = toan_near ? at[1] : -1.0e9f;
            if (!toan && !her) {
                return;
            }
        }

        armed = true;
        g_door_prompt_armed = tick;
        CDngStatusData *status = SaveData->GetDngStatus();
        bool            held = false;

        for (int i = 0; status != nullptr && i < status->item_pack.num && i < 103; i++) {
            held = held || status->item_pack.item[i] == ITEM_CAVE_KEY;
        }
        if (status != nullptr && !held) {
            for (int i = 0; i < status->item_pack.num && i < 103; i++) {
                if (status->item_pack.item[i] < ITEM_DUNGEON_START) {
                    status->item_pack.item[i] = ITEM_CAVE_KEY;
                    status->item_pack.item_vol[i] = 0;
                    break;
                }
            }
        }
        SaveData->SetGameFlag(1, 0);
        std::fprintf(stderr, "doorprompt: tick %lld: test: the party holds the cave key (%s), the cave door locked (flag 1 cleared)\n", tick,
                     held ? "had it" : "given");

    }

    // (step: this trace's own count of town ticks, which goes on apart, where the link's tick stands still)
    COOP_LOCAL_FN(test) static long step = 0;

    step++;
    if (step % 60 == 0) {
        std::fprintf(stderr, "doorprompt: tick %lld step %ld: town mode %d\n", tick, step, ::GameMode);
    }

    float colour[4];

    EdGetFadeColor(colour);

    if (::GameMode != game_mode) {
        game_mode = ::GameMode;
        std::fprintf(stderr, "doorprompt: tick %lld step %ld: town mode %d%s\n", tick, step, game_mode, game_mode == ED_MODE_EVENT ? " (an event)" : "");
    }
    if (const int now = SaveData->GetGameFlag(1); now != flag) {
        flag = now;
        std::fprintf(stderr, "doorprompt: tick %lld step %ld: game flag 1 = %d\n", tick, step, flag);
    }
    // coop-sharedkeys: the party's cave keys, in the game's pack and the bag beside it (her copy apart swaps them).
    COOP_LOCAL_FN(test) static int keys = -1;
    int        keys_now = 0;

    for (int i = 0; i < 103; i++) {
        keys_now += SaveData->GetDngStatus()->item_pack.item[i] == ITEM_CAVE_KEY ? 1 : 0;
        keys_now += coop::BagOf(TestJoinerPlayer()).pack.item[i] == ITEM_CAVE_KEY ? 1 : 0; // (the joiner's record)
    }
    if (keys_now != keys) {
        keys = keys_now;
        std::fprintf(stderr, "doorprompt: tick %lld step %ld: the party holds %d cave keys\n", tick, step, keys);
    }
    if (!dark && colour[3] > 32.0f) {
        dark = true;
        std::fprintf(stderr, "doorprompt: tick %lld step %ld: the screen goes dark (editor fade %.0f), %s\n", tick, step, colour[3],
                     CoopWorldsPairApart() ? "apart" : "together");
    } else if (dark && colour[3] <= 16.0f) {
        dark = false;
        std::fprintf(stderr, "doorprompt: tick %lld step %ld: the screen clears\n", tick, step);
    }
    std::fflush(stderr);
}

void CoopTownWorldAsideTrace() {
    g_edit_passes++;
    DoorPromptTest(); // coop-doorprompt
    // coop-pt1108c: DC_COOP_DEBUG: the clock while both parts menus are open (the tests read that it stands).
    if (COOP_LOCAL_FN(log) static int both_ticks = 0; CoopDebug() && CoopP2MenuOpen() && ::GameMode == ED_MODE_GEORAMA_MENU && ++both_ticks % 30 == 1) {
        std::fprintf(stderr, "coop-town: both parts menus open: clock %.4f (save %.4f), link tick %lld\n", NowTime, SaveData->GetNowTime(), (long long) NetplayLinkTick());
    }
    const bool  local = CoopTownP1MenuLocal(); // coop-stage4 4b: his local menu: the town walks on (not aside)
    const char *what = PausedFromWalking() ? "pause" : (CoopTownP1Menu() && ::GameMode == ED_MODE_MENU) || local ? "menu" : nullptr;
    COOP_LOCAL_FN(log) static int  was = -1;
    COOP_LOCAL_FN(log) static int  ticks = 0;
    int         now = what == nullptr || !OwnPauseAndGeorama() ? -1 : CoopTownWorldRunsAside() || local ? 1 : 0;

    if (now != was) {
        was = now;
        ticks = 0;
        if (now >= 0) {
            std::printf("coop-town: the town %s under player 1's %s\n", now ? "runs" : "holds", what);
        }
    }
    // DC_COOP_DEBUG: every 30 ticks the town runs aside, the map's object animations (their values summed) and the first
    // placed villager on show (a fresh Norune has none), for the tests to read their clocks.
    if (now != 1 || !CoopDebug() || ++ticks % 30 != 1) {
        return;
    }
    if (EditMapInfo != nullptr) {
        double sum = 0.0;

        for (int i = 0; i < EditMapInfo->obj_anime_count; i++) {
            const OBJ_ANIME_SEQ *anime = &EditMapInfo->work.obj_anime[i];

            sum += std::fabs(anime->current[0]) + std::fabs(anime->current[1]) + std::fabs(anime->current[2]);
        }
        std::printf("coop-town: under player 1's %s map animations %d value %.4f\n", what, EditMapInfo->obj_anime_count, sum);
    }
    if (float her[4] = {0.0f, 0.0f, 0.0f, 1.0f}; TownPartnerShown(her, nullptr)) { // (the tests read that she walks under his pause)
        std::printf("coop-town: under player 1's %s player %d at (%.1f %.1f)\n", what, TownBesidePlayer(), her[0], her[2]); // (the pair partner's walker)
    }
    for (int i = 0; i < 10; i++) {
        if (EdVillagerInfo[i].placed != 0 && EdVillager[i].near_camera && EdVillager[i].frame != nullptr && EdVillager[i].CheckDraw() != 0) {
            std::printf("coop-town: under player 1's %s villager %d motion time %.2f at (%.1f %.1f)\n", what, i,
                        EdVillager[i].motion_type.state.time, EdVillager[i].pos[0], EdVillager[i].pos[2]);
            break;
        }
    }
}

// A builder is not in the world, as retail's Toan in build mode (Jep, 2026-10-21: players vanish at the Georama as
// before): player 2's copy leaves Toan out while the town (player 1) builds, both copies leave her body out while she
// builds. DC_COOP_MUTATE=georama_builders_shown: both drawn, as before (twin of t-p2-georama-both's vanish check).
static bool g_toan_builds = false;
static int  g_vanish_logged = -1;
COOP_LOCAL(g_vanish_logged, "this copy's log lines");

bool CoopTownHidesToan() {
    return g_toan_builds && !Mutated("georama_builders_shown");
}

// (coop-seat3r2: the body's own player's Georama, players 2-6 each by its record; it read player 2's record whatever the body, so a
// joiner at seat 3 building stayed drawn on his copy. DC_COOP_MUTATE=builder_hidden_two (twin): player 2's record, as before.)
static bool HidesPartner(int player) {
    const bool builds = Mutated("builder_hidden_two") ? CoopP2Building() : CoopGeoramaWalkerBuilds(player);
    return builds && !Mutated("georama_builders_shown");
}

static void LogVanish() {
    const int pair = TownBesidePlayer(); // (the pair partner: the line's "player 2")
    int       now = (CoopTownHidesToan() ? 1 : 0) | (HidesPartner(pair) ? 2 : 0);

    if (now != g_vanish_logged) {
        g_vanish_logged = now;
        std::printf("coop-town: p%d draws Toan %s, player %d %s\n", coop::LinkPlayer().n(), (now & 1) ? "hidden (building)" : "shown", pair,
                    (now & 2) ? "hidden (building)" : "shown");
    }
}

int CoopTownDrawnMode(int mode) {
    int drawn = mode;

    g_toan_builds = HerCopy() && InGeorama(mode);
    LogVanish();

    if (HerCopy() && OwnPauseAndGeorama() && (InGeorama(mode) || CoopTownP1Menu()) && TownOf(2).visible) { // (R3 S11 town: player 2's copy, its body) // coop-town: and his menu
        drawn = ED_MODE_WALK;
    }
    // coop-menuanim: his menu over the live town, on both copies (each draws it after the town's frame, in walk mode: the
    // frame's draw reads this tick's note).
    CoopTownP1MenuNoteFrame();
    if (CoopTownP1MenuLive()) {
        drawn = ED_MODE_WALK;
    }

    // coop-p1parts: his local parts menu shut on his copy, its close command on the way: his Georama, no gap of no picture.
    if (CoopP1PartsMenuShutHere()) {
        drawn = ED_MODE_GEORAMA;
    }

    // Her own Georama, on her copy only.
    if (coop::ThisCopyJoins() && CoopGeoramaWalkerBuilds(coop::LinkPlayer())) { // (coop-six5 N5: players 2-6)
        drawn = CoopP2DrawnMode() >= 0 ? CoopP2DrawnMode() : drawn;
    }

    // DC_COOP_DEBUG: each change of the mode player 2's copy draws in.
    static const bool debug = CoopDebug();
    COOP_LOCAL_FN(log) static int        town_was = -1;
    COOP_LOCAL_FN(log) static int        drawn_was = -1;

    if (debug && coop::LinkPlayer().joiner() && (mode != town_was || drawn != drawn_was)) { // (coop-onepath S6: any joiner's copy)
        town_was = mode;
        drawn_was = drawn;
        std::printf("coop-debug: p2 town draws mode %d in town mode %d%s\n", drawn, mode, CoopTownHidesPause() ? ", no pause" : "");
    }

    return drawn;
}

// The builder sees the other player walk (Jep, 2026-10-24: "still being able to see the other player walking around
// when you're in georama mode"). A Georama frame draws no characters, as retail's; both copies step the walker each tick
// all the same (her body in CoopTownStepAside, Toan in the town's own step), so this only draws. Builders stay out
// (2026-10-21). DC_COOP_MUTATE=georama_walker_hidden: nobody drawn, as before (twin).
// (the twin, DC_COOP_MUTATE=georama_walker_pair: the pair's draw, as before)
static void GeoramaDrawWalkerPair() {
    TownScopeIf pair(TownBesidePlayer()); // (R3 S11 town: his copy draws the pair partner building beside him)

    int local = coop::LinkPlayer().n();

    if (local == 0 || !OwnPauseAndGeorama() || Mutated("georama_walker_hidden")) {
        return;
    }

    float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    if (local == 1) {
        // His copy, he builds: her body, unless she builds too.
        if (!CurTown().visible || CurTown().body == nullptr || HidesPartner(TownBesidePlayer())) {
            TownOwnUiDraw(false); // coop-keydoor1118: his own prompts all the same (as CoopTownDraw's, with her out of sight)
            return;
        }

        CoopTownDraw();
        sceVu0CopyVector(at, CurTown().pos);
    } else {
        // Her copy, she builds (her frame is the Georama's): Toan, unless the town builds too.
        if (!CoopP2Building() || InGeorama(g_frame_town_mode) || Chara == nullptr || Chara->frame == nullptr) {
            return;
        }

        EdDrawCharacter(Chara, 3, 0, nullptr, nullptr, 1, nullptr);
        Chara->GetPosition(at);
    }

    COOP_LOCAL_FN(log) static int drawn = 0;

    if (++drawn % 60 == 1) { // (the row's line, as the rule's: the pair's one walker)
        std::printf("coop-georama: this copy's Georama drew the walkers, slots %#x, %d frames (at %.0f %.0f)\n", 1u << (local == 1 ? TownBesidePlayer() - 1 : 0), drawn, at[0],
                    at[2]);
    }
}

// coop-a3-georamawalkers (same rules, found by A3's typing): a builder's Georama draws every player who walks, not one: on player 1's
// copy every walker 2-6 (DrawWalkerBodies hides each builder), not nobody once the pair partner built; on a joiner's copy (players 2-6
// build there) Toan unless the town builds and every other walker. Before, a joiner's copy asked player 2's record (CoopP2Building):
// seated at 3 (nobody player 2) its Georama never drew Toan walking, and players 3-6 were drawn on no joiner's Georama.
// DC_COOP_MUTATE=georama_walker_pair (twin): the pair's draw, as before.
void CoopGeoramaDrawWalker() {
    CoopGeoramaDrawVillagers(); // coop-georamavillagers (the developer 11-18): and the villagers, walking (linked or apart)
    const coop::MaybePlayer local = coop::LinkPlayer();

    if (local.none() || !OwnPauseAndGeorama() || Mutated("georama_walker_hidden")) {
        return;
    }
    if (Mutated("georama_walker_pair")) {
        GeoramaDrawWalkerPair();
        return;
    }
    unsigned drawn = 0;

    if (local.host()) {
        CoopTownDraw(); // (every walker 2-6, each builder hidden; his own prompts after the characters)
        for (const coop::PlayerNum p : coop::Joiners()) {
            const auto &walker = g_towns[p.slot()];

            drawn |= walker.visible && walker.body != nullptr && !TownBodyIndoor(p.slot()) && !CoopGeoramaWalkerBuilds(p) ? 1u << p.slot() : 0u;
        }
    } else {
        // (this copy's own player builds: its frame is the Georama's)
        if (!CoopGeoramaWalkerBuilds(local)) {
            return;
        }
        if (!InGeorama(g_frame_town_mode) && Chara != nullptr && Chara->frame != nullptr) {
            EdDrawCharacter(Chara, 3, 0, nullptr, nullptr, 1, nullptr);
            drawn |= 1u << coop::kHost.slot();
        }
        DrawWalkerBodies(false, &drawn);
    }

    COOP_LOCAL_FN(log) static int frames = 0;

    if (++frames % 60 == 1) { // (by slot: bit k is player k + 1's body)
        std::printf("coop-georama: this copy's Georama drew the walkers, slots %#x, %d frames\n", drawn, frames);
    }
}

// coop-georamabar (DC_COOP_TEST_GEO_BAR, test_town's bar row): each frame this copy draws a Georama help bar (its top one: the live
// slot's if shown, else its own player's slot's), whether it is its own player's mode's (the main bar, 100/101, for the main
// Georama; the build and move bars, 120/130, for a part in hand or moving), counted while that mode stood since the frame before.
static void GeoramaBarForTest(int local, bool live_shown) {
    static const bool on = TestEnvOn("DC_COOP_TEST_GEO_BAR");
    COOP_LOCAL_FN(test) static int  was_mode = -9, frames = 0, own = 0, other = 0;

    if (!on || local < 1) {
        return;
    }
    const int live = CoopSysMesHelpNo(1);
    const int bar = live_shown && live > 0 ? live : local >= 2 ? CoopSysMesHelpNo(local) : -1;
    const int mode = local == 1 ? (InGeorama(g_frame_town_mode) && g_frame_town_mode == ED_MODE_GEORAMA ? CoopGeoramaEditorMode(1) : -9)
                                : CoopGeoramaEditorMode(local); // (-9: not in its main Georama view)
    const bool steady = mode == was_mode;

    was_mode = mode;
    if (!steady || (bar != 100 && bar != 101 && bar != 120 && bar != 130)) {
        return;
    }
    const bool main_bar = bar == 100 || bar == 101;
    const bool mine = mode != -9 && main_bar == (mode == -1); // (-1: EDIT_MENU_MODE_CLOSED, the main Georama)

    frames++;
    (mine ? own : other)++;
    if (frames % 60 == 1 || (!mine && other == 1)) {
        std::fprintf(stderr, "coop-georama: test: p%d's screen drew a Georama help bar %d frames: %d its own player's mode's, %d not (now bar %d, mode %d), link tick %lld\n",
                     local, frames, own, other, bar, mode, (long long) NetplayLinkTick());
    }
}

// #333 (Jep 12-31): an event's windows type their text, and its sprites move, only as they are drawn (ClsMes::DrawMesWin, EdEventSpriteDraw),
// and its script waits on them (_CHECK_MES_COMPLETE, _CHECK_MES_WAIT). A copy whose player is in Georama draws its own build view while the
// town's mode is the event's (player 1 at Norune's fishing board, player 2 building): the windows never filled there, so its script fell
// behind the other copies' and the games parted. That frame steps them too, out of sight (CoopGeoramaTownFrameEnd calls this, the drawn
// mode still in GameMode). The build view draws EditMes1 itself; its pause draws none of the three.
// DC_COOP_MUTATE=georama_event_unstepped (twin): not stepped, as before.
void CoopTownEventStepUnderGeorama() {
    COOP_LOCAL_FN(log) static std::int64_t last = -2;

    if (g_frame_town_mode != ED_MODE_EVENT || !InGeorama(::GameMode) || Mutated("georama_event_unstepped")) {
        return;
    }
    if (g_talk_hidden == gfx::kNullTexture) {
        g_talk_hidden = gfx::CreateRenderTarget(640, 480, true);
    }
    g_talk_previous = gfx::CurrentRenderTarget();
    gfx::SetRenderTarget(g_talk_hidden);
    EdEventBackSpriteDraw();
    EdEventSpriteDraw();
    TexManager.ReloadTexture(Vif1Packet, EditMes1.tex_block);
    if (::GameMode != ED_MODE_GEORAMA) {
        EditMes1.DrawMesWin();
    }
    EditEventMes1.DrawMesWin();
    EditSystemMes.DrawMesWin();
    gfx::SetRenderTarget(g_talk_previous);
    if (const std::int64_t tick = NetplayLinkTick(); tick > last + 1 || tick < last) {
        std::fprintf(stderr, "coop-town: an event runs under this copy's Georama: its windows and sprites step out of sight (link tick %lld)\n", (long long) tick);
    }
    last = NetplayLinkTick();
}

bool CoopTownHidesBuildHelp() {
    // The Georama's help bar (its system message: "build", the part's request) is its builder's. coop-georamabar (Jep's 12-09 playtest):
    // every builder's step sets it in its own message slot (coop_georama_own: players 2-6's are drawn from their slots on their own copy
    // alone, CoopSysMesOthersDraw), so the live slot's bar is the game's player's own (player 1's): drawn on his copy, left out on every
    // other copy while he builds. Before, players 2-6's steps wrote the live slot too: the bar was the last builder's on every screen,
    // and this rule hid it by who built (a copy whose own player built drew whoever's it was; player 1's hid hers the frames after her
    // close, coop-georamabar 10-27; the pair's rule before coop-sixlintdown); those rules and their twins went with it.
    const int  local = coop::LinkPlayer().n();
    bool       hide = local >= 2 && OwnPauseAndGeorama() && InGeorama(g_frame_town_mode);

    static const bool debug = CoopDebug();
    COOP_LOCAL_FN(log) static bool       was = false;

    if (debug && hide != was) {
        was = hide;
        std::printf("coop-debug: p%d town %s the Georama's help bar\n", local, hide ? "hides" : "shows");
    }

    // coop-fishhud: and player 1's fishing help bar (the game's live slot) on every other player's copy (coop_eventslots.cpp).
    hide = CoopFishingHidesLiveHelp() || hide;
    GeoramaBarForTest(local, !hide);

    return hide;
}

namespace dc::game {
int CheckEditToWalk(float *position); // editloop.cpp
} // namespace dc::game

void CoopTownTestApartUnbuild() {
    // coop-localplay (DC_COOP_TEST_UNBUILD_APART_FROM_PEER=1): the T ticks count from the first tick her copy hears his in her
    // town, so he is there while it is open whatever the load (houseout-georama~twin: on a loaded PC he came out 1500 ticks
    // late, after it had closed, and merge_in_georama had nothing to merge into).
    COOP_LOCAL_FN(test) static int        ticks = 0;
    COOP_LOCAL_FN(test) static bool       heard = false;

    ticks = 0;
    heard = false;
    return;
}

void CoopTownTraceSystemMes() {
    static const bool debug = CoopDebug();
    COOP_LOCAL_FN(log) static int        was = -1;

    if (debug && SystemMesNo > 0 && SystemMesNo != was) {
        std::printf("coop-debug: p%d town draws system message %d beside the hidden help bar\n", coop::LinkPlayer().n(), SystemMesNo);
    }

    was = SystemMesNo;
}

bool CoopTownHidesPause() {
    return HerCopy() && OwnPauseAndGeorama() && PausedFromWalking();
}

// coop-doorprompt: the cave key picked at the cave door (coop_interact's town picker), both copies on the same tick: the
// door opens for both (game flag 1, which event 130 sets as it takes the key and reads to let a player in: inferred from
// its calls) and the player who used it is returned, so the walk splits the pair and runs the door's event on that
// player's copy alone (editloop's CaveDoorKey). 0: none this tick.
// coop-doorfix: together, the key first walks its user in beside the game (CoopTownCaveEntry); the user is given (walked
// true) on the tick that walk ends, for the split and the jump. A Cross at the opened door starts the same walk
// (CoopWorldsDungeonEventAlone).
int CoopTownCaveKeyUsed(bool *walked) {
    *walked = false;

    for (int player = 1; player <= coop::kMaxPlayers; player++) {
        if (CaveAct &act = g_cave_act[player - 1]; act.kind == kCaveEntry && act.done) {
            act = CaveAct{};
            if (player == TownResident()) {
                chara_mode &= ~2;
            }
            *walked = true;
            return player;
        }
    }

    const int user = coop::TownCaveKeyUsed();

    if (user == 0 || SaveData == nullptr) {
        return 0;
    }

    SaveData->SetGameFlag(1, 1);
    std::fprintf(stderr, "coop-town: player %d used the cave key at the cave door: the door opens (flag 1) for both\n", user);
    std::fflush(stderr);
    return CoopTownCaveEntry(user) ? 0 : user;
}

// coop-eventslots (design for three: Jep 11-09, the coordinator's 11-11 list): each town player's own pieces, by actor index (0 the game's
// player: retail's Chara, MainCamera, block 8, the game's pack). Every other player who walks the town has a walker of their own
// (Town: body, texture animation, own camera, texture block, bag, Cross search); WalkerFor names the one an index has, or none.
// Today the town has one: CurTown(), the walker of the player g_town_owner names (player 2's, actor index 1). A third walker joins by
// another entry here; nothing below names player 2.
int g_town_owner = 1;

// R3 S2b (Jep 11-28, same rules for everyone): every player who plays in this town walks its own town body, slot index, by its slot (not
// the scope's: CurTown() inside another player's scope named that player's): player 2's as before, and the pair partner whoever it is. A pair
// partner 3-6 had none (it is no seat): CoopTownPlayerPresent left it out, so with players 2 and 3 in town the host's way into the cave
// counted one other and went in alone (GroupWayIn), and its fishing and own events found no body. DC_COOP_MUTATE=walker_seats_only (twin):
// player 2's and the seats' alone, as before.
TownWalker *WalkerFor(int index) {
    if (index > 0 && index == g_town_owner) {
        return Mutated("walker_seats_only") ? &CurTown() : &g_towns[index];
    }
    // coop-six5 (N7): a player 3-6 in play (a star copy's or a test seat's) walks its own town body, slot index (player index + 1): its fishing
    // and its own events step on it. DC_COOP_MUTATE=fisher_seats_off (twin): none, as before.
    const bool plays = Mutated("walker_seats_only") ? NetplaySeatPlays(coop::PlayerFromWire(index + 1)) : TownBodyPlays(index + 1);

    if (index >= 2 && index < coop::kMaxPlayers && !Mutated("fisher_seats_off") && plays && g_towns[index].body != nullptr) {
        return &g_towns[index];
    }
    return nullptr;
}

TownCam *WalkerCam(int index) {
    if (WalkerFor(index) == nullptr) {
        return nullptr;
    }
    return index == g_town_owner && Mutated("walker_seats_only") ? &g_town_cam : &g_town_cams[index]; // (R3 S2b: by its slot)
}

// coop-daytrans (Jep 11-11: the time of day's scene plays only for players not busy): player k (0 up) plays in this town now.
bool CoopTownPlayerPresent(int k) {
    if (k == 0) {
        return GamePlayerHere();
    }
    // coop-pt4joinflow (Jep's playtest 4, report 5: OUT OF SYNC 200 ticks after player 3 joined with player 1 in his town menu): presence
    // is the step's own mark (the walker's shown, carried by the state set), not this copy's loaded body. A star joiner's copy loads the other
    // bodies on its first walker step, after the town's first decisions on the set's tick: player 2 not there, only player 1 (in his menu),
    // the villagers stood one tick there alone and the random state parted. DC_COOP_MUTATE=present_by_body (twin): the body too, as before.
    if (Mutated("present_by_body")) {
        TownWalker *walker = WalkerFor(k);

        return walker != nullptr && walker->body != nullptr && walker->visible;
    }
    const bool plays = k == g_town_owner || (k >= 2 && k < coop::kMaxPlayers && TownBodyPlays(k + 1));

    return plays && g_towns[k].visible;
}

// coop-storygaps: where player k's (1 up) own body stands in this town (its walker's), true when they play in it now. Every copy alike
// (the walkers are lockstep state).
bool CoopTownPlayerStandsAt(int k, float *at) {
    TownWalker *walker = WalkerFor(k);

    if (k < 1 || !CoopTownPlayerPresent(k) || walker == nullptr) {
        return false;
    }
    at[0] = walker->pos[0];
    at[1] = walker->pos[1];
    at[2] = walker->pos[2];
    return true;
}

// coop-storygaps: the number of the player whose Cross starts the town's other body's own events (her room event's, her talk's).
int CoopTownBodyPlayerNo() {
    return Talker(); // (coop-six5 N2: the talker in scope; player 2's outside one)
}

// What player k (0 up) is busy with now, or nullptr when free: a talk, an event of their own (live or parked), their fishing, a menu
// (the game's, a town's own, a shop), a message that waits for their Cross (a chest's), a pause or a Georama. All of it is state every
// copy steps alike (the talks' and events' slots, the actor table's menu bits, the agreed pads' pauses), so every copy decides alike.
const char *CoopTownPlayerBusy(int k) {
    if (CoopTalkOn(k) || (k == 0 && ::GameMode == ED_MODE_TALK)) { // (coop-daytrans2: and the game's player's in retail's talk mode)
        return "talking";
    }
    if (CoopEventSlotParked(k) || CoopTownOwnTownEvent() == k + 1) {
        return "in an event of their own";
    }
    if (CoopFishingOn(k)) {
        return "fishing";
    }
    if (coop::PlayerInMenu(k + 1)) {
        return "in a menu";
    }
    if (CoopSysMesHolds(k + 1)) {
        return "answering a message";
    }
    if (InQuestion(k)) { // coop-daycrash: a story start's box or question, a call's, a prompt of their own: the scene goes on without them
        return "in a question";
    }
    // (the game's player: the town's own modes are his, retail's; but the event mode of another player's own event he walks beside: free)
    if (k == 0 && ::GameMode == ED_MODE_EVENT && CoopTownOwnTownEvent() == 0) {
        return "in an event";
    }
    if (k == 0 && ((::GameMode != ED_MODE_WALK && ::GameMode != ED_MODE_EVENT) || EdPauseFlag != 0)) {
        return ::GameMode == ED_MODE_GEORAMA || ::GameMode == ED_MODE_GEORAMA_MENU ? "in the Georama" : "in a menu or paused";
    }
    // (a walker's own, by their number: their pause, town menu, Georama; coop-daytrans2, design for three)
    if (k >= 1 && CoopGeoramaWalkerBuilds(k + 1)) {
        return "in the Georama";
    }
    if (k >= 1 && CoopTownWalkerPaused(k + 1)) {
        return "in a menu or paused";
    }
    return nullptr;
}

// boxclock (Jep 11-29, v0.4): whether player k skips the time of day's scene as it starts: busy (CoopTownPlayerBusy), or in a ring of theirs,
// a co-op-only box, as their menu (a ring is no busy state of the walk's own: the ring itself shuts for one, ApartWalkerBusy). By player number,
// players 1-6 alike (apart index 0 is the copy's stepped player). DC_COOP_MUTATE=apart_boxes_clock_runs (twin): busy alone, as before.
const char *CoopTownPlayerSkipsScene(int k) {
    if (const char *busy = CoopTownPlayerBusy(k); busy != nullptr) {
        return busy;
    }
    const int player = Linked() && !CoopWorldsPairApart() ? k + 1 : k == 0 ? ApartSteppedPlayer() : 0;

    return !Mutated("apart_boxes_clock_runs") && player > 0 && coop::TownRingOpenFor(coop::PlayerFromWire(player)) ? "in a ring" : nullptr;
}

CCharacter *CoopTownPlayerBody(int index, CTexAnimeData **anime, int *anime_count) {
    if (index == 0) {
        if (anime != nullptr) {
            *anime = nullptr; // (retail's own: the event keeps its main character's as EdEventInfo has them)
        }
        return Chara;
    }
    TownWalker *walker = WalkerFor(index);

    if (walker == nullptr || walker->body == nullptr || !walker->visible) {
        return nullptr;
    }
    if (anime != nullptr) {
        *anime = walker->anime;
        *anime_count = 64;
    }
    return walker->body;
}

CCamera *CoopTownPlayerCamera(int index) {
    return CoopTownPlayerFollowCamera(index);
}

// The story-free town map event (either player's own, CoopWorldsPartnerRoomEvent) player index stands in reach of, facing it, or -1:
// the game's player's by his walk's probe this step (EdMoveChara's EdGetEvent), a walker's by the same search from their pose.
int CoopTownPlayerEventAt(int index) {
    if (EdInteriorFlag != 0 || EditMapInfo == nullptr || EdEventData == nullptr) {
        return -1;
    }
    int event = -1;

    if (index == 0) {
        const ED_EVENT_PARAM &param = EdMoveCharaInfo.param;

        if (EdMoveCharaInfo.interior == 0 && EdMoveCharaInfo.event_ready != 0 && param.point != nullptr && param.kind == ED_EVENT_POINT_EVENT) {
            event = param.point->side;
        }
    } else if (WalkerFor(index) != nullptr) {
        // R3 S11 town (Jep 11-29, runtime LINT): the search from player index + 1's own pose, as that talker (its pad free, its menus): it
        // ran in no scope, so every walker's Cross at the board beside another's live event searched from player 2's pose by player 2's
        // rule (player 3 at the board started nothing; with player 2 standing there, it would have started). DC_COOP_MUTATE=
        // town_event_at_slot2 (twin): no scope, as before.
        if (Mutated("town_event_at_slot2")) {
            return HerTownEventAt(EdEventData);
        }
        TalkerFor talker(index + 1);

        return HerTownEventAt(EdEventData); // (CurTown()'s search: the walker's pose)
    }
    return event > 0 && TownMapEvent(event) && CoopWorldsPartnerRoomEvent(EdEventData, event) ? event : -1;
}


// The bag the running event's script reads (its rod check, the bait's Use Item): player index's own (coop_menu's swap with the game's
// pack), the game's for the game's player. Returns whether it was swapped (swap back with MenuSwapBagBack).
// seat3evbag (main's --seat 3 fishing rows): every joiner's own bag; it was player 2's alone (OwnBagPlayer, 2), so player 3's bait menu
// listed player 1's pack and its Cross on the bait's slot picked another item, the menu never ended and the copies parted (OUT OF SYNC).
// DC_COOP_MUTATE=eventbag_two (twin): player 2's alone, as before.
bool CoopTownEventBagSwap(int index) {
    return index > 0 && index < coop::kMaxPlayers && (index == 1 || !Mutated("eventbag_two")) ? MenuSwapBag(index + 1) : false;
}

// coop-eventslots: player index's own body's texture block (the game's player: retail's main character's, 8; a walker: its own).
int CoopTownPlayerTextureBlock(int index) {
    if (index == 0) {
        return 8;
    }
    if (WalkerFor(index) == nullptr) {
        return -1;
    }
    // (R3 S11 town, Jep 11-29: the walker's own body's block, slot index; outside a scope it read player 2's fixed 0x34 for every walker.
    // The twin town_reads_slot1: player 2's.)
    coop::BodyScope walker(Mutated("town_reads_slot1") ? coop::PlayerSlot(2) : index);

    return PartnerTextureBlock();
}

// coop-eventslots: player index's own camera as a follow camera (the game's player's MainCamera, a walker's own).
CCameraFollow *CoopTownPlayerFollowCamera(int index) {
    if (index == 0) {
        return &MainCamera;
    }
    TownCam *cam = WalkerCam(index);

    return cam != nullptr && cam->ready ? cam->camera : nullptr;
}

// coop-eventslots: player index's own body again where it stands (after another model, their fishing's, was loaded into it).
bool CoopTownPlayerBodyAgain(int index) {
    if (WalkerFor(index) == nullptr) {
        return false;
    }
    const bool was = g_reload_in_place;

    g_reload_in_place = true;
    // (R3 S2b: player index's own body, its own member: it was player 2's body and member whoever's event it was)
    coop::BodyScope own(coop::PlayerSlot(Mutated("town_load_member_two") ? 2 : index + 1)); // (the twin: player 2's)
    const bool ok = TownLoad(TownBodyMember());

    g_reload_in_place = was;
    std::fprintf(stderr, "coop-eventslots: player %d's own body loaded again in place at link tick %lld: %s\n", index + 1, (long long) NetplayLinkTick(), ok ? "done" : "FAILED");
    std::fflush(stderr);
    return ok;
}

// Test hook (DC_COOP_TEST_EVENTSLOT_TRIP): each actor index's walker as this table has it (the self-test's line).
void CoopTownWalkersForTest() {
    for (int index = 0; index < coop::kMaxPlayers; index++) {
        std::fprintf(stderr, "coop-eventslots: test: walker %d (player %d): body %s, camera %s, block %d, bag %s\n", index, index + 1,
                     CoopTownPlayerBody(index, nullptr, nullptr) != nullptr ? "yes" : "no", CoopTownPlayerFollowCamera(index) != nullptr ? "yes" : "no",
                     CoopTownPlayerTextureBlock(index), index == 0 ? "the game's" : "own");
    }
}

// coop-eventslots: event_no is one of the town's map event points' (the board's 11), not a door's, a talk's or a story's.
bool CoopTownPlayerEventIsMap(int event_no) {
    return TownMapEvent(event_no);
}

// coop-wave3: the yaw her town stick is read against: her own camera's while linked, else the game's.
float CoopTownPartnerCameraAngle() {
    using namespace dc::game;
    return coop::Linked() && coop::g_town_cam.ready ? coop::g_town_cam.camera->GetAngleH()
           : EdMoveCharaInfo.camera != nullptr      ? EdMoveCharaInfo.camera->GetAngleH()
                                                    : MainCamera.GetAngleH();
}
