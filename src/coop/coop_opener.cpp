#include "coop/game_ns.hpp"
#include "coop/coop_opener.hpp"

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp"
#include "coop/coop_camera.hpp"
#include "coop/coop_writeguard.hpp" // coop-tripwires2
#include "coop/coop_core.hpp"
#include "coop/coop_menu.hpp"
#include "coop/coop_message.hpp"
#include "coop/coop_player.hpp" // coop-chestarrive: ResidentPlayer (OpenerHere)
#include "coop/coop_present.hpp"
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp"

#include <libvu0.h>

#include <algorithm> // coop-atlaparts: std::count, std::find
#include <cmath>
#include <cstdio>
#include <cstdlib> // coop-tripwires2: std::abort
#include <cstring>
#include <utility>

#include "btactstatus.hpp"
#include "btitem.hpp"
#include "btmisc.hpp" // getAtraToSaveData
#include "coop/coop_interact.hpp" // the Atla's stance for a member who is not Toan (PlayerAtla*); the partner's body (PartnerPresent*)
#include "coop/coop_inventory.hpp" // the partner's own bag (PartnerCheckItemGet, PartnerGetItem)
#include "savedata.hpp"
#include "camerafollow.hpp"
#include "character.hpp"
#include "dataread.hpp"
#include "dngmessageman.hpp"
#include "dngstatusdata.hpp"
#include "dungeonparts.hpp" // coop-atlaparts: BtAtraListMake (a test hook)
#include "editatra.hpp"      // coop-r265: GetEditAtraPartsData (a plot's elements)
#include "editpartsdata.hpp" // coop-r265: AtraAppearData (each dungeon's Atla)
#include "dispctrl.hpp" // coop-p2camjump: DispFade__3 held at black past the engine's done step
#include "dun/gameloop.hpp"
#include "main.hpp" // coop-atlaleave: mode, GAME_MODE_DUNGEON
#include "framevu1.hpp"    // coop-camflash
#include "motionmodel.hpp" // coop-camflash
#include "dungeonmap.hpp"
#include "gamepad.hpp"
#include "itemdata.hpp"
#include "memcard.hpp" // GetAtraMsgNo (coop-pt1111b)
#include "menu_save.hpp" // PlayerAllItemCheck
#include "platform/arena.hpp"
#include "platform/input.hpp"
#include "snd.hpp"
#include "sysmes.hpp"
#include "userstatus.hpp"
#include "coop/coop_state.hpp"

namespace dc::game {
extern s32            iventActive;
extern s32            gameTask;
extern int            iventInfo;
extern int            CMonUnitHold;
extern int            CMonUnitHyde;
extern int            CEffectHold;
extern int            CEffectHyde;
extern s32            driveNoInterpolate;
extern s32            selectMapNo;
extern s32            itemOpenSmallFlag;
extern s32            itemOpenBigFlag;
extern CCameraFollow  MainCamera__4;
extern CCameraFollow *NowCamera__3;

int  createAttachVolume(int item_no, int dungeon);
void BtGetTreasureboxSmall_Init(int dungeon);
int  BtGetTreasureboxSmall_Loop();
void BtGetTreasureboxBig_Init();
int  BtGetTreasureboxBig_Loop();
void BtAtraGetShort_Init();
int  BtAtraGetShort_Loop(int dungeon, int floor);
extern s32            atraGetStatus;
extern s32            iventMarker;
extern s32            atraGetMsgBord;
extern s32            infoMap;
extern s32            infoMapOld;
void ClearSystemMes();
void SystemMesStep();
void SystemMesDraw();
void SysMesStateRanges(void (*add)(void *at, std::size_t bytes, const char *name, void *context), void *context); // sysmes.cpp
} // namespace dc::game
void CoopPlayCameraBack(); // coop-floorcam: the play camera's wall pass as it is handed back (coop_camera.cpp)

namespace coop {

namespace {

// repin: the Atla's pose pack as upstream's BtAtraGetShort_Init names it (retail's BtAtraShortCharaFile, a global the old pin had).
char kAtlaPoseFile[] = "dun/mainchara/c01d_ex00.chr";
COOP_CONST(kAtlaPoseFile, "the Atla pose file's name");

// The world half, per player (1 up = index + 1): in the state set (snapshot-allow.txt coop::*::g_present) and the checksum
// (PresentHash), the same on every copy. refusal: a small chest's CheckItemGet (1 no room, 2 other), a large one's 1 (its
// owner has ten); the box then stays shut and nobody is posed.
struct Present {
    std::uint8_t  kind = kPresentNone;
    std::int8_t   refusal = 0;
    std::int16_t  active = -1; // the floor's event slot
    std::int16_t  entry = -1;  // the box
    std::int32_t  item = -1;
    std::int32_t  volume = 0;
    std::int32_t  ticks = 0; // since the start, every copy alike
    float         turn = 0.0f; // an Atla: the effect's turn to a member who stands in its stance (posed)
    std::int8_t   posed = 0;
    // (R2, Jep 11-27: a "named" byte here, set on the copies that showed the Atla's name and read nowhere, parted the registry's
    // sum: each copy's own notice is not world state; gone)
    std::int8_t   pad1 = 0;
    std::int16_t  pad = 0;
};

Present g_present[kMaxPlayers];
COOP_SHARED(g_present);

// coop-chestarrive: the player whose entry of the table it is. The game's player's entry (ActorNumber(0)) is its player's, whatever its
// number (a host-less group's leader, a Toan story event's holder); it was read as player 1's, so on a copy of such a group no engine ran
// that player's presentation (OpenerHere), and one renumbered to it at a role swap read the pad of player 1, gone, and never ended
// (EngineAgreedPad), and its end, sent by its own player, was refused as not player 1's (ApplyEnd). DC_COOP_MUTATE=opener_resident_one
// (twin): player 1's, as before.
static int EntryPlayer(int entry) {
    const int resident = ResidentPlayer();

    return entry == ActorNumber(0) && resident >= 1 && !Mutated("opener_resident_one") ? resident : entry;
}

// coop-bigchestp2 (Jep's 11-15 playtest: "Opening a big chest as P2 didn't prompt with the chest opening options, it just played
// the non-cinematic chest opening animation and said that the sword was acquired without actually showing the sword"): whether
// the opener is this copy's own player, so its engine (retail's presentation: its camera, the item held up, its message and
// the end that frees the opener) runs here. Linked, the link's player. Unlinked (apart, or a host alone) the copy plays one
// player, the game's player (the resident, CharaMain): NetplayLocalPlayer() is 0 there unless the copy records a catch-up
// (g_solo), so on her copy gone ahead alone onto a floor (no recording) her own chest was taken for another player's: no
// engine, the others' notice, and no end (she stayed posed in it).
bool OpenerHere(int opener) {
    const coop::MaybePlayer local = coop::LinkPlayer();

    if (local.has()) {
        return local == coop::PlayerFromWire(EntryPlayer(opener)); // (the entry's player's number)
    }
    return opener == ActorNumber(0);
}

// The opener's chest pose pack (its member's _ex00.chr, retail's Init loads it into BtCashBuffer for sled 0's LoadPackData),
// loaded on every copy into pinned arenas: one address on every copy, carried by the state set, as CharaMain's motions point
// into it.
constexpr std::size_t kPosePackBytes = 512u * 1024;
constexpr int         kPoseQuads = 0x10000;
const char            kPosePackArena = 0;
const char            kPoseModelArena = 0;
CDataAlloc2<1>        g_pose_arena;
COOP_LOCAL(g_pose_arena, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");

const char *const kChestPacks[6] = {"dun/mainchara/c01d_ex00.chr", "dun/mainchara/c04b_ex00.chr", "dun/mainchara/c06b_ex00.chr",
                                    "dun/mainchara/c05a_ex00.chr", "dun/mainchara/c10b_ex00.chr", "dun/mainchara/c18a_ex00.chr"};

// The local half on this copy (never in the state set: the name stays out of snapshot-allow.txt's patterns).
struct Engine {
    int            player = 0; // the presentation it runs, 0 none
    int            kind = kPresentNone;
    bool           started = false;
    bool           done = false;
    CCameraFollow *camera = nullptr;
    bool           box_up = false; // coop-chestlid: its opening box has taken the floor box's place (retail's, once its files are in)
    bool           told = false;  // coop-annexmsg: its engine has come to its message and sent word of it
    bool           mes_waits = false; // ... and waits for that word's tick to show it, as the others do theirs
    CGamePad       pad{};
    InputPadState  before{};
    int            steps = 0;
    bool           zero_pad = false; // the twin's line said (once per presentation)
    bool           fade_held = false; // coop-p2camjump: its done step's fade in held at black till the world's end (EngineClear)
    float          fade_speed = 0.0f; // ... and that fade's speed, its lift's
};

Engine g_opener_engine;
COOP_LOCAL(g_opener_engine, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");

// coop-atlaframe: the opener's held view (PresentEngineView), on this copy's heap; whether it is drawn, and the presentation it holds
// for (OpenerViewHoldDraw: its player, kind and entry; 0 none), its engine's camera come or not.
CCameraFollow *HeldView() {
    COOP_LOCAL_FN(cache) static CCameraFollow *view = new CCameraFollow(20.0f, 15.0f, 0.0f, 8.0f);
    return view;
}
struct ViewHold {
    bool on = false;
    int  key = 0;
};
ViewHold g_view_hold;
COOP_LOCAL(g_view_hold, "the opener's own screen: the view it holds till its engine's camera comes (draw only)");
constexpr int kBoxSoundTick = 10;
constexpr int kAtlaNameTick = 130;
bool   g_in_engine = false;
COOP_LOCAL(g_in_engine, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");
bool   g_installed = false;
COOP_LOCAL(g_installed, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");
int    g_reload_due = 0; // the reload test hook's word (PresentTestStateDue)
COOP_LOCAL(g_reload_due, "a test's hook or line (this copy's)");
float  g_lit[kMaxPlayers] = {}; // the Atla light's rate each player's body was last drawn with on this copy (the test's line)
COOP_LOCAL(g_lit, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");

// The engine's screen state, as a state set's take or apply on its copy keeps it (PresentSetScope).
struct ScreenKept {
    s32  small = 0, big = 0, atla = 0, board = 0, map = 0;
    bool window = true;
};
ScreenKept g_screen_kept;
COOP_LOCAL(g_screen_kept, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");

void ScreenSave(ScreenKept &k) {
    k.small = itemOpenSmallFlag;
    k.big = itemOpenBigFlag;
    k.atla = atraGetStatus;
    k.board = atraGetMsgBord;
    k.map = infoMap;
    k.window = DngMessMan.enabled;
}

void ScreenPut(const ScreenKept &k) {
    itemOpenSmallFlag = k.small;
    itemOpenBigFlag = k.big;
    atraGetStatus = k.atla;
    atraGetMsgBord = k.board;
    infoMap = k.map;
    DngMessMan.enabled = k.window;
}

// coop-tripwires3 (the write guard on the engine's early stop: EngineClear wrote DngMessMan.enabled, itemOpenSmallFlag and infoMap on
// the opener's copy alone when a state set without the presentation ended its world half): the engine's screen state (the opening
// box's and the Atla's flags, the message window's switch, the mini-map's and its kept value) is the engine's own, not the world's.
// It is exchanged in around what reads or writes it for the presentation, on the opener's copy alone: the engine's step, the floor's
// draw (CoopViewBegin/End) and motionDrive's steps of the presentation's effects; the world's words are left as every copy has
// them, so nothing is put back at its end or kept around a state set (PresentSetScope has nothing to do). Made at the engine's
// start from the world's words, as retail's presentation starts from them. DC_COOP_MUTATE=opener_screen_world (twin): the world's
// words, kept and put back as before.
struct ScreenOwn {
    ScreenKept k;
    s32        map_old = 0;
    bool       made = false;
    int        depth = 0;
};
ScreenOwn g_engine_screen;
COOP_LOCAL(g_engine_screen, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");

void EngineScreenSwap() {
    ScreenOwn &s = g_engine_screen;

    std::swap(itemOpenSmallFlag, s.k.small);
    std::swap(itemOpenBigFlag, s.k.big);
    std::swap(atraGetStatus, s.k.atla);
    std::swap(atraGetMsgBord, s.k.board);
    std::swap(infoMap, s.k.map);
    std::swap(infoMapOld, s.map_old);
    const bool window = DngMessMan.enabled != 0;

    DngMessMan.enabled = s.k.window;
    s.k.window = window;
}

void EngineScreenStart() {
    if (Mutated("opener_screen_world")) {
        return;
    }
    ScreenSave(g_engine_screen.k);
    g_engine_screen.map_old = infoMapOld;
    g_engine_screen.made = true;
}

bool LoadPosePack(const char *path) {
    COOP_LOCAL_FN(cache) static u_char *pack = nullptr;
    COOP_LOCAL_FN(cache) static u_char *model = nullptr;

    if (path == nullptr) {
        return false;
    }
    if (pack == nullptr) {
        pack = ArenaBlock(&kPosePackArena, kPosePackBytes);
        model = ArenaBlock(&kPoseModelArena, static_cast<std::size_t>(kPoseQuads) * 16);
    }

    int size = 0;

    if (LoadFile((char *) path, reinterpret_cast<u_int *>(pack), &size) == 0 || size <= 0 || size > (int) kPosePackBytes) {
        std::fprintf(stderr, "coop-opener: cannot load %s\n", path);
        return false;
    }
    g_pose_arena.base = model;
    g_pose_arena.buffer = model;
    g_pose_arena.used = 0;
    g_pose_arena.limit = kPoseQuads;
    CharaMain.LoadPackData(reinterpret_cast<u_int *>(pack), (char *) "base2.cfg", &g_pose_arena, &g_pose_arena);
    return true;
}

// The opening pose, every copy: retail's sled 1 (the body on the box, unturned, the opening motion), then the hold motion at
// the pose's frame 79 (retail's PAL rule, read from the body: the copies step it alike).
void PoseBody(const Present &p) {
    sceVu0FVECTOR position;

    sceVu0CopyVector(position, NowDngMap->boxes[p.entry].pos);
    CharaMain.SetPosition(position);
    CharaMain.SetRotation(0.0f, 0.0f, 0.0f);
    BtActStatus.motion_no = p.kind == kPresentBig ? 0x2C : 0x2A;
}

void EndWorld(coop::PlayerNum player, std::int64_t tick) {
    Present &p = g_present[player.slot()];

    if (p.kind == kPresentNone) {
        return;
    }
    if (player.host()) { // the game's player (players past 2 get theirs with their bodies)
        if (p.kind == kPresentAtla) {
            // retail's step 5: turned round (hers to the ball, Toan's -PI), the game's camera following again
            CharaMain.SetRotation(0.0f, PlayerAtlaEndTurn(), 0.0f);
            OthersAtlaFxEnd(player); // coop-pt1111b (item 12: draw only, the others' copies)
            MainCamera__4.SetSpeed(6.0f);
            MainCamera__4.FollowOn();
        } else if (p.refusal != 0) {
            NowDngMap->boxes[p.entry].lid_angle = 0.0f;
        } else {
            sceVu0FVECTOR position; // retail's close: ten in front of the box, turned round to it

            sceVu0CopyVector(position, CharaMain.pos);
            position[2] += 10.0f;
            CharaMain.SetPosition(position);
            CharaMain.SetRotation(0.0f, -PI, 0.0f);
        }
        BtActStatus.motion_no = 0;
        BtActStatus.shadow_visible = true;
        BtActStatus.in_presentation = 0;
        UserStatus->step_disable = 0;
        // coop-chestcam531 (DCO-531, Jep's v0.3 playtests 11-30 and 12-02: "for a single frame the camera jumps"): the presentation
        // hands the play camera back here, as retail's close does (NowCamera__3 = &MainCamera__4), and play's wall pass
        // (autoCamTrial) ran only in the next tick, so the first frames drew the eye where it stood and the next pulled it in front
        // of what stood between it and the moved body with no cut (2.50 apart, 4.09 together; none where nothing stands between).
        // The pass runs as the camera comes back, as at a floor's start (coop-floorcam), on every copy alike (the camera is the
        // world's). DC_COOP_MUTATE=chest_camera_back_late (twin): the pass waits for the next tick, and the opener's view leaves the
        // chest's camera when its engine is done, before this end (both as before).
        if (!Mutated("chest_camera_back_late")) {
            CoopPlayCameraBack();
        }
    } else { // a body of the table: the partner's (player 2), or players 3-6's own slot (coop-six6: the command's tick is out of any scope)
        BodyScope scope(BodySlotOf(player));

        PartnerPresentEnd(p.kind, p.posed != 0);
    }
    if (p.kind != kPresentAtla) {
        OthersResidentChestEnd(player); // coop-v03pt2-chests (draw only, the others' copies; none started: nothing)
    }
    std::fprintf(stderr, "coop-opener: player %d's %s ends at tick %lld after %d ticks\n", player.n(),
                 p.kind == kPresentAtla ? "Atla" : p.kind == kPresentBig ? "large chest" : "small chest",
                 (long long) tick, (int) p.ticks);
    p = Present{};
}

// coop-annexmsg (Jep's 12-03 playtest: "the annex room message appears on P2s screen before it appears on P1s"): the others' own notice of
// what the opener found, on the tick the opener's own message shows: its engine comes to its message and sends word (kCmdPresent,
// c = kPresentMes: EngineTick), and every copy shows its message on that command's tick, the opener's own included. The others' came at a
// tick counted from the press (an Atla's 130th, a chest's 138th), where the opener's comes when its engine's effect gets there, its files
// loaded first: an Atla's 250 ticks in, so the others' 120-tick notice was over as the opener's message came up.
// DC_COOP_MUTATE=notice_fixed_tick (twin): the counted ticks, as before (StepWorld).
constexpr std::uint32_t kPresentMes = 1;

// The opener's engine waits for its word no more: its message shows from this tick (its own copy; nothing elsewhere).
void EngineMesShow(int player) {
    if (g_opener_engine.player == player) {
        g_opener_engine.mes_waits = false;
    }
}

void OthersNotice(int player) {
    const Present &p = g_present[player - 1];

    if (OpenerHere(player) || p.refusal != 0) {
        return;
    }
    if (p.kind != kPresentAtla) {
        OthersKeyItemMes(player, p.item, p.volume);
    } else if (!Mutated("atlaname_opener_only")) {
        OthersAtlaNotice(player, selectMapNo, p.item);
    }
}

// kCmdPresent: a = the kind that ended, b = the player (1 up). Linked, a copy speaks for its own player alone.
void ApplyEnd(int sender, const NetCommand &command, std::int64_t tick) {
    const int               player = command.b; // (the wire's; printed)
    const coop::MaybePlayer who = coop::PlayerFromWire(player);

    if (!who.has() || (NetplayLinkUp() && coop::PlayerFromWire(EntryPlayer(player)) != coop::PlayerFromWire(sender))) { // (coop-chestarrive: the entry's player's own)
        std::fprintf(stderr, "coop-opener: end for player %d from player %d refused at tick %lld\n", player, sender, (long long) tick);
        return;
    }
    if (g_present[who.get().slot()].kind != command.a) {
        std::fprintf(stderr, "coop-opener: end of kind %d for player %d, who has %d, at tick %lld (ignored)\n", (int) command.a, player,
                     (int) g_present[who.get().slot()].kind, (long long) tick);
        return;
    }
    if (command.c == kPresentMes) {
        EngineMesShow(player);
        OthersNotice(player);
        return;
    }
    EndWorld(who.get(), tick);
}

// What the engine's step may write of the world, kept and put back after it (the recipe keeps the rest off: the item, the body).
struct WorldKept {
    explicit WorldKept(const Present &p) : p_(p) {
        std::memcpy(camera_, (const void *) &MainCamera__4, sizeof camera_);
        now_camera_ = NowCamera__3;
        holds_[0] = CMonUnitHold;
        holds_[1] = CMonUnitHyde;
        holds_[2] = CEffectHold;
        holds_[3] = CEffectHyde;
        info_ = iventInfo;
        active_ = iventActive;
        std::memcpy(act_, (const void *) &BtActStatus, sizeof act_);
        step_disable_ = UserStatus->step_disable;
        if (p.kind == kPresentAtla) {
            std::memcpy(atla_, (const void *) &NowDngMap->atra[p.entry], sizeof atla_);
        } else {
            std::memcpy(box_, (const void *) &NowDngMap->boxes[p.entry], sizeof box_);
        }
        std::memcpy(event_, (const void *) &NowDngMap->events[p.active], sizeof event_);
        interpolate_ = driveNoInterpolate;
    }
    ~WorldKept() {
        std::memcpy((void *) &MainCamera__4, camera_, sizeof camera_);
        NowCamera__3 = now_camera_;
        CMonUnitHold = holds_[0];
        CMonUnitHyde = holds_[1];
        CEffectHold = holds_[2];
        CEffectHyde = holds_[3];
        iventInfo = info_;
        iventActive = active_;
        std::memcpy((void *) &BtActStatus, act_, sizeof act_);
        UserStatus->step_disable = step_disable_;
        if (p_.kind == kPresentAtla) {
            std::memcpy((void *) &NowDngMap->atra[p_.entry], atla_, sizeof atla_);
        } else {
            std::memcpy((void *) &NowDngMap->boxes[p_.entry], box_, sizeof box_);
        }
        std::memcpy((void *) &NowDngMap->events[p_.active], event_, sizeof event_);
        driveNoInterpolate = interpolate_;
    }
    WorldKept(const WorldKept &) = delete;
    WorldKept &operator=(const WorldKept &) = delete;

  private:
    const Present &p_;
    alignas(16) unsigned char camera_[sizeof(CCameraFollow)];
    CCameraFollow *now_camera_;
    int            holds_[4];
    int            info_;
    int            active_;
    alignas(16) unsigned char act_[sizeof BtActStatus];
    int           step_disable_;
    alignas(16) unsigned char box_[sizeof NowDngMap->boxes[0]];
    alignas(16) unsigned char atla_[sizeof NowDngMap->atra[0]];
    alignas(16) unsigned char event_[sizeof NowDngMap->events[0]];
    int           interpolate_;
};

// coop-i269 (GitHub #269, v0.2.3: hosting a lobby with no one joined, a chest's or an Atla's item message never closed): a host alone
// recording for a catch-up routes his pads as a link does, so his pad reaches the world at rest while he presents; NetplayPlayerPad
// gave none with no link up, so below he read that world pad, at rest: his engine never saw his Cross on its message and never ended.
// His agreed pad is the solo tick's now (NetplayAgreedPad), so a group of one opens as a linked group does.
// DC_COOP_MUTATE=opener_pad_solo_world (twin): the world's pad alone, as before.
static bool EngineAgreedPad(int player, InputPadState &out) {
    // (coop-chestarrive: the game's player's entry, its player's pad: EntryPlayer)
    return Mutated("opener_pad_solo_world") ? NetplayPlayerPad(coop::PlayerFromWire(EntryPlayer(player)), out) : NetplayAgreedPad(coop::PlayerFromWire(EntryPlayer(player)), out);
}

// coop-bigchestp2: unlinked (apart, a host alone) the copy has no agreed pads (NetplayPlayerPad false: a zero pad, so her
// engine never saw her Cross on its message and never ended). There the game's pad is the copy's own player's, as in retail:
// the engine reads it as it is.
void PadIn(Engine &e, int player) {
    InputPadState now{};

    if (!EngineAgreedPad(player, now)) {
        e.pad = GamePad;
        return;
    }

    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&e.pad);

    for (int i : {0, 2}) {
        const InputPadState &from = i == 0 ? now : e.before;
        PAD_STATUS          &to = data[i].input.status;

        to.button = from.buttons;
        to.left_x = from.left_x;
        to.left_y = from.left_y;
        to.right_x = from.right_x;
        to.right_y = from.right_y;
    }
    e.before = now;
}

// coop-tripwires2 (the write guard's floor tour: the engine wrote SystemMessage, SystemMesNo, SystemMesCount and SystemMesInputKey
// on the opener's copy alone): retail's one system message slot is the world's on a floor (the state set carries it, and the step
// reads it: PickerGetsDrop holds a pickup while another player's message waits for a key), but the engine's "acquired" went into it
// on the opener's copy alone, so her pickup under it was held there and taken on hers (OUT OF SYNC). The engine now keeps its own
// message slot (the ranges sysmes.cpp's SysMesStateRanges and the owner's tag name, as the town's per-player slots): exchanged in
// around its step, and stepped and drawn after the world's in the floor's draw (CoopOpenerMesStepDraw), on the opener's copy
// alone; the world's slot is left as every copy has it. DC_COOP_MUTATE=opener_mes_world (twin): the world's slot, as before.
struct MesRange {
    void       *at;
    std::size_t bytes;
    std::size_t offset;
};
constexpr std::size_t kMesBytes = 96 * 1024;
MesRange              g_mes_ranges[16] = {};
COOP_LOCAL(g_mes_ranges, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");
int                   g_mes_range_count = 0;
COOP_LOCAL(g_mes_range_count, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");
std::size_t           g_mes_range_bytes = 0;
COOP_LOCAL(g_mes_range_bytes, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");
alignas(16) unsigned char g_engine_mes[kMesBytes];
COOP_LOCAL(g_engine_mes, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");
bool                  g_engine_mes_made = false;
COOP_LOCAL(g_engine_mes_made, "the opener's cinematic engine and screen, on the opener's copy alone (cinematic: world only)");

void AddMesRange(void *at, std::size_t bytes, const char *name, void *) {
    if (g_mes_range_count >= 16 || g_mes_range_bytes + bytes > kMesBytes) {
        std::fprintf(stderr, "coop-opener: the message slot does not fit (%d ranges, at %s)\n", g_mes_range_count, name);
        std::fflush(stderr);
        std::abort();
    }
    g_mes_ranges[g_mes_range_count++] = {at, bytes, g_mes_range_bytes};
    g_mes_range_bytes += (bytes + 15) & ~static_cast<std::size_t>(15);
}

void EngineMesSwap() {
    for (int i = 0; i < g_mes_range_count; i++) {
        auto *live = static_cast<unsigned char *>(g_mes_ranges[i].at);
        auto *kept = g_engine_mes + g_mes_ranges[i].offset;

        for (std::size_t b = 0; b < g_mes_ranges[i].bytes; b++) {
            std::swap(live[b], kept[b]);
        }
    }
}

// The engine's slot made at its start: the live one's bytes, cleared (no message up, no owner), as a fresh slot is.
void EngineMesStart() {
    if (Mutated("opener_mes_world")) {
        return;
    }
    if (g_mes_range_count == 0) {
        SysMesStateRanges(AddMesRange, nullptr);
        MessageTagRanges(AddMesRange, nullptr);
    }
    for (int i = 0; i < g_mes_range_count; i++) {
        std::memcpy(g_engine_mes + g_mes_ranges[i].offset, g_mes_ranges[i].at, g_mes_ranges[i].bytes);
    }
    EngineMesSwap();
    ClearSystemMes();
    MessageTagClear();
    EngineMesSwap();
    g_engine_mes_made = true;
}

struct EngineMesIn {
    EngineMesIn() : on_(g_engine_mes_made) {
        if (on_) {
            EngineMesSwap();
        }
    }
    ~EngineMesIn() {
        if (on_) {
            EngineMesSwap();
        }
    }
    EngineMesIn(const EngineMesIn &) = delete;
    EngineMesIn &operator=(const EngineMesIn &) = delete;

  private:
    bool on_;
};

// The engine's presentation state off this copy's screen (its end, or a state load that ended the world half under it).
void EngineClear(const char *why) {
    Engine &e = g_opener_engine;

    if (e.player == 0) {
        return;
    }
    WriteGuardMenu guard("chest opener stop"); // coop-tripwires3: on the opener's copy alone (a test's: DC_QA_WRITE_GUARD)
    if (!e.done && !g_engine_screen.made) { // coop-tripwires3: its own screen goes with it; the world's words are not its to put back
        itemOpenSmallFlag = 0;
        itemOpenBigFlag = 0;
        DngMessMan.enabled = true;
        SetMIniMapStatus(1);
        if (!g_engine_mes_made) { // coop-tripwires2: its own slot goes with it; the world's is not its to clear
            ClearSystemMes();
        }
    }
    g_engine_mes_made = false;
    g_engine_screen = ScreenOwn{};
    if (e.fade_held && DispFade__3.mode == DispFadeMode::FadeOut && DispFade__3.rate >= 128.0f) { // coop-p2camjump: the held black lifts now
        DispFade__3.FadeInStart(e.fade_speed);
        std::fprintf(stderr, "coop-opener: player %d's fade in lifts at tick %lld, the play camera back\n", e.player, (long long) NetplayLinkTick());
    }
    std::fprintf(stderr, "coop-opener: player %d's engine stops (%s) after %d steps\n", e.player, why, e.steps);
    e = Engine{};
}

// coop-openerframe (Jep's v0.4 playtest 12-09, split screen: "P2 is still doing the 1 frame jump on opening Atla and chests"): the
// Atla's ChestCameraOwe. Retail's Atla step 0 (BtAtraGetShort_Loop, btitem.cpp) puts the presentation on SubCamera with `SubCamera =
// MainCamera__4`, whose operator= copies only follow, distance and height: its eye and look stay where its last user left them, and
// the effect's camera keys (SetMotionCamera) put them right only as motionDrive steps the effect. Player 2's engine steps after
// motionDrive (players 3-6's too), so that tick was drawn from SubCamera's last eye (838 off on player 2's pane, by player 1's start),
// then the close-up. Here, the tick the engine's camera is made: the effect posed at its clock (its frame events and foot sounds
// off), then the effect and its clock put back as they were, so motionDrive's own step this tick or the next poses the very same
// frame: the first drawn frame is the close-up's, whatever order the opener's step and motionDrive run in. Every opener alike
// (player 1's step runs before motionDrive: the same pose). DC_COOP_MUTATE=atla_camera_stale (twin): drawn from SubCamera's last eye.
static bool AtlaCameraOwe() {
    CCharacter &fx = shortAtraEffect;
    int         index = -1;
    int         set = 0;

    if (Mutated("atla_camera_stale") || fx.frame == nullptr || fx.motion_no < 0) {
        return false;
    }
    tagMOTION_TYPE *const motion = fx.GetMotionParam(fx.motion_no, &index, nullptr, nullptr, &set);

    if (motion == nullptr || motion->motion_info == nullptr || motion->state.camera == nullptr) {
        return false;
    }
    const MOTION_STATE clock = motion->state;
    alignas(16) unsigned char kept[sizeof(CCharacter)];

    std::memcpy(kept, (const void *) &fx, sizeof kept);
    fx.event_enable = 0;
    fx.foot_sound_enable = 0;
    fx.Step();
    motion->state = clock;
    std::memcpy((void *) &fx, kept, sizeof kept);
    return true;
}

void EngineTick(int player) {
    Present &p = g_present[player - 1];
    Engine  &e = g_opener_engine;

    if (e.player != 0 && (e.player != player || e.kind != p.kind)) {
        EngineClear("the world half ended");
    }
    if (e.player == 0) {
        e.player = player;
        e.kind = p.kind;
        e.pad = GamePad;
        EngineAgreedPad(player, e.before);
        EngineMesStart(); // coop-tripwires2
        EngineScreenStart(); // coop-tripwires3
    }
    if (e.done) {
        return; // its end sent; the world frees the opener on the command's tick
    }

    bool done = false;
    bool mes_up = false;

    e.mes_waits = e.mes_waits && NetplayLinkUp(); // (alone, nobody to show it with)
    {
        // coop-tripwires2: the engine runs on the opener's copy alone, so the write guard watches it as a local menu's scope (outermost:
        // what is left changed after its pad, camera and WorldKept are back is what this copy alone wrote into the state set).
        WriteGuardMenu guard("chest opener step"); // (a test's: DC_QA_WRITE_GUARD)
        present::Scope scope(present::For{player}, COOP_PRESENT_HERE); // the guard: the step leaves the lockstep's state as it was
        EngineMesIn    mes; // coop-tripwires2: its own message slot
        PresentScreenIn screen; // coop-tripwires3: its own screen state
        DrawRng        rng;
        WorldKept      kept(p);
        CCameraFollow *world_camera = NowCamera__3;
        PadIn(e, player);
        std::swap(GamePad, e.pad);
        if (e.camera != nullptr) {
            NowCamera__3 = e.camera;
        }
        iventActive = p.active;
        g_in_engine = true;
        if (!e.started) {
            if (p.kind == kPresentAtla) {
                BtAtraGetShort_Init();
            } else if (p.kind == kPresentBig) {
                BtGetTreasureboxBig_Init();
            } else {
                BtGetTreasureboxSmall_Init(selectMapNo);
            }
            e.started = true;
        } else if (!e.mes_waits) { // (its message not shown yet: retail's steps after it, its Cross, wait too; its effect holds by itself)
            done = p.kind == kPresentAtla ? BtAtraGetShort_Loop(selectMapNo, UserStatus->cur_floor) == 1
                                          : (p.kind == kPresentBig ? BtGetTreasureboxBig_Loop() : BtGetTreasureboxSmall_Loop()) != 0;
        }
        g_in_engine = false;
        e.box_up = e.box_up || itemOpenSmallFlag != 0 || itemOpenBigFlag != 0;
        mes_up = atraGetMsgBord != 0 || itemOpenSmallFlag == 2 || itemOpenBigFlag == 2; // (retail's words, set with the message)
        if (!done || Mutated("chest_camera_back_late")) { // (DCO-531: the done step's close put the play camera back; its view stays the last)
            CCameraFollow *const before = e.camera;

            e.camera = NowCamera__3 != world_camera && NowCamera__3 != &MainCamera__4 ? NowCamera__3 : nullptr;
            if (before == nullptr && e.camera != nullptr) { // (coop-openerframe: the step that made it, and what it is drawn from)
                const bool owed = p.kind == kPresentAtla && AtlaCameraOwe();

                std::fprintf(stderr, "coop-opener: player %d's engine camera made at tick %lld, %s: eye (%.2f %.2f %.2f) ref (%.2f %.2f %.2f)\n",
                             player, (long long) NetplayLinkTick(), owed ? "the effect's first pose" : "as the step left it", e.camera->pos[0],
                             e.camera->pos[1], e.camera->pos[2], e.camera->ref[0], e.camera->ref[1], e.camera->ref[2]);
            }
        }
        std::swap(GamePad, e.pad);
        (void) world_camera;
    }
    e.steps++;

    if (mes_up && !e.told && !Mutated("notice_fixed_tick")) {
        NetCommand command;

        e.told = true;
        e.mes_waits = true; // (before the queue: alone, the command applies at once)
        command.kind = kCmdPresent;
        command.a = p.kind;
        command.b = (std::uint16_t) player;
        command.c = kPresentMes;
        NetplayQueueCommand(command);
    }
    if (done) {
        e.done = true;
        // coop-p2camjump (Jep's v0.4 playtest 12-10, split screen: player 2's Atla, "the single-frame jump at both the start and the end"):
        // retail's Atla fades to black, starts its fade in (BtAtraGetShort_Loop step 4) and puts the play camera back on the next step
        // (step 5, this done step), so its fade lifts over the play camera. Here the opener's view stays the engine's camera after its
        // done step till the world's end hands the play camera back (DCO-531: EndWorld's CoopPlayCameraBack, the end command's tick,
        // two or three ticks on), and the fade lifted over the Atla's close-up meanwhile: its cut back to play came in sight (96 of 128
        // black in his log). The fade in is held at black from here till the engine stops at the world's end (EngineClear), and lifts
        // then at retail's speed: the same order as retail's, the play camera back under black. Every opener alike, its own copy (the
        // engine is the opener's alone). DC_COOP_MUTATE=opener_fade_lifts (twin): it lifts at once, as before.
        if (DispFade__3.mode == DispFadeMode::FadeIn && DispFade__3.rate > 0.0f && !Mutated("opener_fade_lifts")) {
            e.fade_held = true;
            e.fade_speed = DispFade__3.speed;
            DispFade__3.mode = DispFadeMode::FadeOut; // (FadeOut at 128 and no speed: the curtain drawn whole each frame, unmoved)
            DispFade__3.rate = 128.0f;
            DispFade__3.speed = 0.0f;
            std::fprintf(stderr, "coop-opener: player %d's fade in held at black from tick %lld till the world's end\n", player, (long long) NetplayLinkTick());
        }
        if (Mutated("chest_camera_back_late")) { // (else drawn till the world's end hands the play camera back: EndWorld, DCO-531)
            e.camera = nullptr;
        }

        NetCommand command;

        command.kind = kCmdPresent;
        command.a = p.kind;
        command.b = (std::uint16_t) player;
        NetplayQueueCommand(command);
        std::fprintf(stderr, "coop-opener: player %d's engine done after %d steps, end sent at tick %lld\n", player, e.steps,
                     (long long) NetplayLinkTick());
    }
}

} // namespace

// coop-soakfix3 (Jep: a join never waits): a co-op session's host alone too, not only once linked. Alone, his chest or Atla ran
// retail's presentation task (BOX_*_LOOP, ATRA_GET_LOOP) until his Cross on its message, which a join's take waits out (3
// minutes, then the replay from tick 0); on the local path the world stays at play, the set carries present[n] and the joiner
// lands at once beside his posed body (opt7-design.md, "host alone"). Alone the path is the same: his engine's end command
// applies at once.
bool PresentLocalOn() {
    const bool session = NetplayPartnerLinked() || NetplayConfigured();

    return Enabled() && MenusOn() && session && !Mutated("present_lockstep");
}

void PresentInstall() {
    if (!g_installed) {
        NetplaySetCommandHandler(kCmdPresent, ApplyEnd);
        g_installed = true;
    }
}

// An Atla's world half (retail's Init and step 0, their world part), every copy at the agreed Cross: the ball taken (its save
// bit), the opener posed (Toan's reach, or a member's stance where she pressed, coop-atlaswap), still and out of harm.
static bool StartAtla(int player, int active) {
    CDngStatusData *status = (CDngStatusData *) UserStatus;
    const int       index = NowDngMap->events[active].index;
    Present        &p = g_present[player - 1];
    sceVu0FVECTOR   stood;
    AtlaBallLive(selectMapNo, index); // coop-atlaparts (#265)
    sceVu0FVECTOR   ball;

    p = Present{};
    p.kind = kPresentAtla;
    p.active = (std::int16_t) active;
    p.entry = (std::int16_t) index;
    if (player != ActorNumber(0)) { // the partner's body: her stance (coop-actorswap's rules), the effect turned to her
        p.item = status->atra_registry[selectMapNo][NowDngMap->atra[index].atra_no].id;
        NowDngMap->atra[index].used = 0;
        NowDngMap->events[active].kind = DNG_EVENT_NONE;
        getAtraToSaveData(p.item, NowDngMap->atra[index].atra_no, SaveData, selectMapNo, UserStatus->cur_floor);
        float     turn = 0.0f;
        BodyScope opener(BodySlotOf(player)); // (R3 lane D, Jep 11-28: the opener's body, as the caller's Interact scope named it)

        PartnerPresentAtla(index, coop::LinkPlayer() != coop::PlayerFromWire(player), &turn);
        p.turn = turn;
        p.posed = 1;
        std::fprintf(stderr, "coop-opener: player %d takes Atla %d (ball %d) at tick %lld: posed %d\n", player, p.item, index,
                     (long long) NetplayLinkTick(), (int) p.posed);
        return true;
    }
    ResetMovePower();
    UserStatus->step_disable = 1;
    BtActStatus.in_presentation = 1;
    BtActStatus.motion_no = 0;
    iventMarker = 0;
    iventInfo = DNG_EVENT_NONE;
    sceVu0CopyVector(stood, CharaMain.pos);
    sceVu0CopyVector(ball, NowDngMap->atra[index].pos);
    p.item = status->atra_registry[selectMapNo][NowDngMap->atra[index].atra_no].id;
    NowDngMap->atra[index].used = 0;
    NowDngMap->events[active].kind = DNG_EVENT_NONE;
    getAtraToSaveData(p.item, NowDngMap->atra[index].atra_no, SaveData, selectMapNo, UserStatus->cur_floor);

    // The pose pack, as retail's Init and step 0 load it (a member who is not Toan: her own chest set, coop-atlaswap).
    const char *pack = PlayerAtlaPack(kAtlaPoseFile);
    const bool  toan = UserStatus->cur_chara == CHARA_TOAN;

    if ((toan || PlayerAtlaPosed()) && PlayerAtlaPackFits()) {
        LoadPosePack(pack);
    }
    BtActStatus.shadow_visible = false;
    CharaMain.SetPosition(ball);
    CharaMain.SetRotation(0.0f, 0.0f, 0.0f);
    BtActStatus.motion_no = toan ? 0x2E : 0;
    if (float turn = 0.0f; PlayerAtlaStance(ball, stood, &turn)) {
        p.turn = turn;
        p.posed = 1;
    }
    driveNoInterpolate = 1;
    if (!OpenerHere(player)) { // coop-pt1111b (item 12): the others see its effect stand in the ball's place
        OthersAtlaFxStart(player, index, p.turn);
    }
    std::fprintf(stderr, "coop-opener: player %d takes Atla %d (ball %d) at tick %lld: posed %d\n", player, p.item, index,
                 (long long) NetplayLinkTick(), (int) p.posed);
    return true;
}

// coop-six6 (wave 6, B4; p2-like-p1: players 2+ run P1's routines): whose presentation is run as P1's, the world half on every copy and
// retail's Init and Loop as the engine on the opener's own copy. Player 1 (the resident) and player 2 (the partner body) as before;
// players 3-6 when they have a copy of their own in the lockstep (a star copy, NetplayCopyPlays: its engine runs there, its end comes
// by its own command): their chests, posed in their own body slot (the caller's BodyScope: Interact runs in the body's). A test seat
// (DC_COOP_TEST_SEATS, played by copy 1 or 2) has no copy to run an engine on: its old path (OpenBox). Atlas too, the partner's Atla
// pose per body slot (coop_interact g_atla_poses). DC_COOP_MUTATE=atla_p2_only (twin): players 3-6's Atlas on the old path (TakeAtla).
// DC_COOP_MUTATE=present_p2_only (twin): players 1 and 2 alone, as before.
static bool PresentRunsFor(int player, int active) {
    if (const coop::MaybePlayer who = coop::PlayerFromWire(player); who == coop::kHost || who == coop::FirstJoinerSeat()) { // (pair rule: players 1 and 2 always have a copy (the pair's, or this one unlinked); 3-6 their star copy
        return true;
    }
    return player >= 3 && player <= kMaxPlayers && NetplayCopyPlays(coop::PlayerFromWire(player)) && !Mutated("present_p2_only") &&
           (NowDngMap->events[active].kind != DNG_EVENT_ATRA || !Mutated("atla_p2_only")); // (coop-six6: Atlas too; twin atla_p2_only)
}

bool PresentStartFor(int player, int active) {
    // Any player of the table whose body is in the world: the resident's (player 1), the partner's (player 2), or a star copy's own
    // body slot (players 3-6, PresentRunsFor).
    if (player < 1 || player > kMaxPlayers || !PresentLocalOn() || active < 0 || g_present[player - 1].kind != kPresentNone ||
        !PresentRunsFor(player, active)) {
        return false;
    }

    PresentInstall();
    if (NowDngMap->events[active].kind == DNG_EVENT_ATRA) {
        return StartAtla(player, active);
    }

    CDngStatusData *status = (CDngStatusData *) UserStatus;
    const int       entry = NowDngMap->events[active].index;
    TREASURE_BOX   &box = NowDngMap->boxes[entry];
    const bool      big = box.kind == TREASURE_BOX_LARGE;
    Present        &p = g_present[player - 1];
    const bool      resident = player == ActorNumber(0); // the game's player's body (CharaMain), else the partner's

    p = Present{};
    p.kind = big ? kPresentBig : kPresentSmall;
    p.active = (std::int16_t) active;
    p.entry = (std::int16_t) entry;
    p.item = box.item_no;
    if (resident) {
        ResetMovePower();
    }

    // Retail's Init, its world part (the refusal, the item and its volume: createAttachVolume draws the game's random, so
    // here, on every copy).
    if (big) {
        p.refusal = status->CheckWeaponRot(p.item) >= 10 ? 1 : 0;
        if (p.refusal == 0 && p.item == ITEM_WEAPON_STEVE && PlayerAllItemCheck(ITEM_WEAPON_STEVE) != 0) {
            p.item = ITEM_WEAPON_BONE_SLINGSHOT;
        }
    } else {
        p.refusal = (std::int8_t) (resident ? status->CheckItemGet(p.item) : PartnerCheckItemGet(player, p.item)); // (coop-inventory: her own bag)
        if (p.refusal == 0) {
            if (p.item >= ITEM_ATTACH_START && ITEM_NAME_TBL_NEW[p.item - ITEM_ATTACH_START] == NULL) {
                p.item = ITEM_ATTACH_PERIDOT;
            }
            p.volume = createAttachVolume(p.item, selectMapNo);
        }
    }

    if (resident) {
        iventInfo = DNG_EVENT_NONE;
        UserStatus->step_disable = 1;
        BtActStatus.in_presentation = 1;
        BtActStatus.motion_no = 0;
    }

    if (p.refusal != 0) {
        box.lid_angle = -20.0f;
    } else {
        // Jep (11-09, opt7): the item goes in at the opening press, on every copy at once.
        NowDngMap->events[active].kind = DNG_EVENT_NONE;
        box.lid_angle = -30.0f;
        box.closed = 0;
        if (!big && (unsigned int) (p.item - ITEM_MAP) < 2U) {
            if (p.item == ITEM_MAP) {
                BtEquipMap = 1;
            } else {
                BtEquipMasuisyou = 1;
            }
        } else if (resident || big || !PartnerGetItem(player, p.item, -1, false)) { // (coop-inventory: a bag item into her own bag)
            status->GetItem(p.item, big ? 0 : p.volume);
        }
        if (!resident) {
            p.posed = 1;
        } else if (UserStatus->cur_chara >= 0 && UserStatus->cur_chara < 6 && LoadPosePack(kChestPacks[UserStatus->cur_chara])) {
            BtActStatus.shadow_visible = false;
            PoseBody(p);
        }
    }
    if (!resident) {
        BodyScope opener(BodySlotOf(player)); // (R3 lane D: the opener's body, as the caller's Interact scope named it)

        PartnerPresentChest(entry, big, p.item, p.refusal == 0, coop::LinkPlayer() != coop::PlayerFromWire(player));
    } else if (p.refusal == 0 && !OpenerHere(player)) { // coop-v03pt2-chests: the game's player's glow and item on the others' copies
        OthersResidentChestStart(player, entry, big, p.item);
    }
    std::fprintf(stderr, "coop-opener: player %d opens %s box %d at tick %lld: item %d x%d refusal %d\n", player, big ? "large" : "small", entry,
                 (long long) NetplayLinkTick(), p.item, p.volume, (int) p.refusal);
    return true;
}

bool PlayerPresenting(coop::MaybePlayer player) {
    return player.has() && g_present[player.get().slot()].kind != kPresentNone;
}

bool AnyPresenting() {
    for (const Present &p : g_present) {
        if (p.kind != kPresentNone) {
            return true;
        }
    }
    return false;
}

// One tick of a player's presentation, its world half on every copy alike, then on the opener's own copy its engine. resident:
// the game's player (CharaMain's body, DunMoveChara's play task), else the partner (her walk's StepBusy).
static bool StepWorld(int opener, bool resident) {
    const bool here = OpenerHere(opener); // this copy is the opener's: the engine runs here

    if (!PlayerPresenting(coop::PlayerFromWire(opener))) {
        if (g_opener_engine.player == opener) {
            EngineClear("the world half ended");
        }
        return false;
    }

    Present &p = g_present[opener - 1];

    p.ticks++;
    // (once each: the load puts the presentation's ticks back to 40, so 70 comes again; this copy's own flags, alike on both)
    // coop-tripwires3: DC_COOP_TEST_PRESENT_RELOAD=file: nothing taken midway, so the load at 70 is DC_STATE_LOAD_AT's file, from
    // before the presentation: the world half ends under the opener's engine, as a state set without it does (a merge, a rejoin).
    if (static const bool reload = TestEnvOn("DC_COOP_TEST_PRESENT_RELOAD"); reload) {
        static const bool from_file = TestEnvIs("DC_COOP_TEST_PRESENT_RELOAD", "file");
        COOP_LOCAL_FN(test) static bool       taken = false;
        COOP_LOCAL_FN(test) static bool       loaded = false;

        if (p.ticks == 40 && !taken) {
            taken = true;
            g_reload_due = from_file ? 0 : 1;
        } else if (p.ticks == 70 && taken && !loaded) {
            loaded = true;
            g_reload_due = 2;
        }
    }
    // The box's own sound on the others' copies, placed at the box (heard by distance, coop-chestsound's rule), about where the
    // opener's presentation plays it (retail: its effect's frame 19-20, some ten ticks in). The jingle is the opener's alone.
    // DC_COOP_AUDIO_MUTATE=chestflat (twin): flat, as retail's presentation played it on every copy; flat out of any place around
    // it too (coop-opt7e: a partner's step plays inside her own SoundFrom, which placed it at her and hid the twin).
    if (p.ticks == kBoxSoundTick && p.refusal == 0 && p.kind != kPresentAtla && !here) {
        const char *audio = TestEnv("DC_COOP_AUDIO_MUTATE");
        const int   se = p.kind == kPresentBig ? SE_CHEST_OPEN_BIG : SE_CHEST_OPEN_SMALL;

        if (audio != nullptr && std::strstr(audio, "chestflat") != nullptr) {
            SoundFrom flat(nullptr);
            SndSePlay(se, -1, 0);
        } else {
            present::Scope at(present::At{NowDngMap->boxes[p.entry].pos}, COOP_PRESENT_HERE);
            SndSePlay(se, -1, 0);
        }
    }

    bool held_up = false; // the opener holds the item up this tick (retail's frame 79)

    if (!resident) {
        BodyScope body(BodySlotOf(opener)); // (R3 lane D: the opener's body, as PresentStepFor's caller's scope named it)

        held_up = PartnerPresentStep(p.kind, p.ticks, !here);
    } else if (p.kind == kPresentAtla) {
        // retail's step 1, its world part: Toan's reach held at its frame 129 (PAL's rule), a member's stance stepped
        if (BtActStatus.motion_no == 0x2E && CharaMain.GetNowTime() >= 129.0f && !PlayerAtlaPosed()) {
            BtActStatus.motion_no = 0x2F;
        }
        PlayerAtlaStep(AtlaWorldFrame(p.ticks)); // (coop-xiaoatla: her grab to the effect's chime, by the world's clock)
        if (!here) {
            OthersAtlaFxStep(opener); // coop-pt1111b (item 12)
        }
    } else {
        // The hold motion at the opening's frame 79 (retail's PAL rule, read from the body, which every copy steps alike).
        const int opening = p.kind == kPresentBig ? 0x2C : 0x2A;

        if (p.refusal == 0 && BtActStatus.motion_no == opening && CharaMain.GetNowTime() >= 79.0f) {
            BtActStatus.motion_no = opening + 1;
            held_up = true;
        }
        if (!here) {
            OthersResidentChestStep(opener); // coop-v03pt2-chests (draw only)
        }
    }
    if (p.kind == kPresentAtla) {
        LogAtlaFly(opener, here, p.ticks); // coop-atlafly test hook
    }
    // (coop-annexmsg's twin: the others' notice at a tick counted from the press; else as the opener's own message comes up, OthersNotice)
    if (Mutated("notice_fixed_tick") && (p.kind == kPresentAtla ? p.ticks == kAtlaNameTick : held_up)) {
        OthersNotice(opener);
    }
    if (here) {
        EngineTick(opener);
    }
    return true;
}

bool PresentPlayTick() {
    // The game's player (the actor table's resident entry: CharaMain's body), the one whose free play this task runs.
    return StepWorld(ActorNumber(0), true);
}

bool PresentStepFor(int player) {
    return player != ActorNumber(0) && player >= 1 && player <= kMaxPlayers && StepWorld(player, false);
}

int PresentKindOf(int player) {
    return player >= 1 && player <= kMaxPlayers ? g_present[player - 1].kind : kPresentNone;
}

bool PresentEngineStance(float *turn) {
    if (g_opener_engine.player <= 0) {
        return false;
    }
    const Present &p = g_present[g_opener_engine.player - 1];

    *turn = p.turn;
    return p.posed != 0;
}

bool PresentEngine() {
    return g_in_engine;
}

int PresentEngineItem() {
    return g_opener_engine.player > 0 ? g_present[g_opener_engine.player - 1].item : -1;
}

int PresentEngineVolume() {
    return g_opener_engine.player > 0 ? g_present[g_opener_engine.player - 1].volume : 0;
}

int PresentEngineRefusal() {
    return g_opener_engine.player > 0 ? g_present[g_opener_engine.player - 1].refusal : 0;
}

int PresentEngineAtla(int map_no, int read) {
    if (!g_in_engine || g_opener_engine.player <= 0) {
        return read; // retail's own task (unlinked, present_lockstep)
    }

    const int opener = g_opener_engine.player;
    const int id = Mutated("atlaname_reread") ? read : g_present[opener - 1].item;

    if (CoopDebug()) {
        std::fprintf(stderr, "coop-opener: player %d's engine names Atla %d (message %d; the registry read %d)\n", opener, id, GetAtraMsgNo(map_no, id),
                     read);
    }
    return id;
}

// coop-chestlid (draw only): whether this copy's engine has its opening box up, and the chest this copy's own player (unlinked: the game's)
// opens while it hasn't, -1 none.
static bool EngineBoxUp() {
    return g_opener_engine.box_up;
}

int PresentBoxWaits() {
    const coop::PlayerNum own = coop::LinkPlayer().has() ? coop::LinkPlayer().get() : coop::kHost;
    const Present        &p = g_present[own.slot()];

    return (p.kind == kPresentSmall || p.kind == kPresentBig) && p.refusal == 0 && !EngineBoxUp() ? p.entry : -1;
}

// Test hook (DC_COOP_TEST_LID=1): each floor draw, every chest being opened as this copy draws it: the floor's box (drawn, or an opening
// box in its place) and its lid. Read only; called with the draw's own words in (PartnerBoxDrawBegin).
void PresentLidTrace() {
    static const bool on = TestEnvOn("DC_COOP_TEST_LID");

    if (!on || NowDngMap == nullptr) {
        return;
    }
    for (const Present &p : g_present) {
        if ((p.kind == kPresentSmall || p.kind == kPresentBig) && p.refusal == 0) {
            const TREASURE_BOX &box = NowDngMap->boxes[p.entry];
            const bool          floor = box.used != 0 && itemOpenSmallFlag == 0 && itemOpenBigFlag == 0;

            std::fprintf(stderr, "coop-lid: test: chest %d: floor box %d lid %.0f\n", (int) p.entry, floor ? 1 : 0, box.lid_angle);
        }
    }
}

CCameraFollow *PresentEngineCamera() {
    return g_opener_engine.player > 0 ? g_opener_engine.camera : nullptr; // (DCO-531: its last view till the world's end; twin nulls it at done)
}

// coop-atlaframe (Jep's v0.4 playtest 12-09: "the 1 frame camera move still happens when P1 is opening an atla"): the world half puts
// the opener's body on the ball or the box at the press (StartAtla, PoseBody; players 2-6's PartnerPresentAtla/Chest), on every copy,
// while its engine's camera comes only once retail's step has its files in (an Atla's two ticks on): the opener's play camera (or body
// camera) followed the moved body through those ticks with no cut (2.74 and 2.40 along its view). Retail moves the body on the tick
// its camera cuts, so its view stands till then. Each floor draw, before its view is chosen: from the first draw of this copy's own
// player's presentation till its engine's camera comes, the view as drawn before the press is held (CoopViewLast); its camera's coming
// is a cut (CameraSwitchCut). Draw only, the opener's copy alone. DC_COOP_MUTATE=opener_view_follows (twin): no hold, as before.
void OpenerViewHoldDraw() {
    int key = 0;

    for (const coop::PlayerNum player : coop::Players()) {
        const Present &p = g_present[player.slot()];

        if (key == 0 && p.kind != kPresentNone && OpenerHere(player.slot() + 1)) { // (the table's number, as EndWorld's)
            key = ((player.slot() + 1) << 24) ^ (p.kind << 20) ^ ((p.entry & 0xFFF) << 8) ^ (p.active & 0xFF) ^ 0x40000000;
        }
    }
    if (key != g_view_hold.key) { // (a presentation of this copy's player begins, or none: the view as drawn before it)
        g_view_hold.key = key;
        g_view_hold.on = key != 0 && !Mutated("opener_view_follows") && CoopViewLast(HeldView());
    }
    if (g_opener_engine.player > 0 && g_opener_engine.camera != nullptr) {
        g_view_hold.on = false; // (its own camera came: held no more for this presentation)
    }
}

CCameraFollow *PresentEngineView() {
    const Engine &e = g_opener_engine;

    return e.player > 0 && e.camera != nullptr ? e.camera : g_view_hold.on ? HeldView() : nullptr;
}

// coop-atlaparts (GitHub #265: Norune's floors all showed their Atla taken, yet parts and villagers never came). A floor's
// random Atla are drawn as it is built (BtAtraFloorCyoice) from the dungeon's list (atra_registry: each entry's part and how
// many balls still hold it), on a copy of the list: the draw itself takes nothing. Retail builds one floor at a time, so a ball
// never holds an entry another floor's ball has taken since. Apart, two players are on two floors of one dungeon at once, each
// copy drew its floor from the list as it stood, and an entry with one ball left could be drawn on both. The first taker got
// its part (GetAtraData: its count to 0 and its id to -1, on both copies by the progress); the second read id -1, so
// AtraPartsGet/AtraChipGet gave nothing, while GetAtraData still marked that floor's slot taken and counted the spent entry
// down past 0. The entry the second ball should have drawn kept its count with no slot left on any floor to draw it: that part
// could never be had. Here, at the take: a ball still on the floor whose random entry is spent takes the first entry of its half
// (the list's -1 front, -2 back) that still has a ball to give: that is the one left over. On every copy alike (the list is the
// same on copies taking it on one tick). DC_COOP_MUTATE=atla_spent_read (twin): the spent entry read, as before.
void AtlaBallLive(int dungeon, int entry) {
    if (NowDngMap == nullptr || UserStatus == nullptr || dungeon < 0 || dungeon >= 6 || entry < 0 || entry >= 8) {
        return;
    }

    ATRA_BOLL &ball = NowDngMap->atra[entry];

    if (ball.used == 0 || ball.atra_no < 0 || ball.atra_no >= 100) {
        return;
    }

    ATRA_SAVE      *list = UserStatus->atra_registry[dungeon];
    const ATRA_SAVE drawn = list[ball.atra_no];

    if ((drawn.id != -1 && drawn.refcount > 0) || (drawn.floor != -1 && drawn.floor != -2)) {
        return; // its part is still to be had, or a fixed Atla (its own floor's alone, never drawn twice)
    }

    int live = -1;

    for (int i = 0; i < 100 && live < 0; i++) {
        if (list[i].id != -1 && list[i].refcount > 0 && list[i].floor == drawn.floor) {
            live = i;
        }
    }

    const bool twin = Mutated("atla_spent_read");

    std::fprintf(stderr, "coop-atlaparts: ball %d's entry %d is spent (id %d, count %d): %s entry %d (atla %d)\n", entry, ball.atra_no, (int) drawn.id,
                 (int) drawn.refcount, twin ? "read as it is (atla_spent_read), not" : "takes", live, live >= 0 ? (int) list[live].id : -1);
    if (live >= 0 && !twin) {
        ball.atra_no = live;
    }
}

// coop-atlaparts (GitHub #265): a save the bug above already hurt. Each lost take left a floor's random slot marked taken (-3)
// with no part given, and an entry of the list still owed (count > 0) with no open slot (-2) left in its half to be drawn into:
// in a healthy list, the counts its half still owes equal its open slots (BtAtraListMake lays one slot per count; each take
// spends one of each). At a slot's load, each half owing more than its open slots gets an open slot back for each one, laid as
// BtAtraListMake lays one (a floor of that half with room that already holds Atla, so one retail lays them on (chkAtraFloor);
// the one holding fewest, the first of a tie), so the
// floor menu shows that Atla to find again and the next visit draws it. A healthy save is left byte for byte. Logged once a load.
// Retail's CenterFloorTbl and MaxFloorTbl (dungeonparts.cpp, internal there). DC_COOP_MUTATE=atla_repair_off (twin): not repaired.
// Test hook DC_COOP_TEST_ATLA_LOST=N: first, N open slots of the first dungeon laid out are marked taken, as N lost takes left them.
void AtlaRepairAfterLoad(CUserStatus *status) {
    static const int  kCenter[6] = {8, 9, 9, 9, 8, 13};
    static const int  kMax[6] = {15, 17, 18, 18, 15, 25};
    static const char *const kNames[6] = {"the Divine Beast Cave", "Wise Owl Forest", "the Shipwreck", "the Sun and Moon Temple", "the Moon Sea", "the Gallery of Time"};
    static const int  lose = TestEnvInt("DC_COOP_TEST_ATLA_LOST", 0);

    if (status == nullptr) {
        return;
    }
    CDngStatusData *dng = (CDngStatusData *) status;

    // Test hook DC_COOP_TEST_ATLA_LAYOUT=D: dungeon D's list laid out first if the save has none yet, as its first entry lays it
    // (BtAtraListMake, through UserStatus), so the check below runs on a real list.
    if (static const int layout = TestEnvInt("DC_COOP_TEST_ATLA_LAYOUT", -1); layout >= 0 && layout < 6) {
        bool laid = false;

        for (const ATRA_SAVE &e : status->atra_registry[layout]) {
            laid = laid || e.floor == -1 || e.floor == -2;
        }
        if (!laid) {
            CUserStatus *was = UserStatus;

            UserStatus = status;
            BtAtraListMake(layout);
            UserStatus = was;
            std::fprintf(stderr, "coop-atlaparts: test: dungeon %d's Atla list laid out on the loaded save\n", layout);
        }
    }

    for (int d = 0, marked = 0; d < 6 && lose > 0 && marked == 0; d++) {
        for (int f = 0; f < 40; f++) {
            for (int s = 0; s < 8 && marked < lose; s++) {
                if (status->atra_grid[d][f][s] == -2) {
                    status->atra_grid[d][f][s] = -3;
                    marked++;
                    std::fprintf(stderr, "coop-atlaparts: test: dungeon %d floor %d slot %d marked taken with nothing given (a lost take)\n", d, f + 1, s);
                }
            }
        }
    }
    // The lists' print (every floor's slots and every entry, all six dungeons), before and after: the same on a healthy save.
    const auto print = [status] {
        std::uint32_t        h = 0x811c9dc5u;
        const unsigned char *a = (const unsigned char *) status->atra_grid;
        const unsigned char *b = (const unsigned char *) status->atra_registry;

        for (std::size_t i = 0; i < sizeof status->atra_grid; i++) {
            h = (h ^ a[i]) * 0x01000193u;
        }
        for (std::size_t i = 0; i < sizeof status->atra_registry; i++) {
            h = (h ^ b[i]) * 0x01000193u;
        }
        return h;
    };
    const std::uint32_t before = print();
    int                 total = 0;

    for (int d = 0; d < 6; d++) {
        int repaired = 0;

        for (int half = -1; half >= -2; half--) {
            int owed = 0;
            int open = 0;

            for (const ATRA_SAVE &e : status->atra_registry[d]) {
                owed += e.id != -1 && e.refcount > 0 && e.floor == half ? e.refcount : 0;
            }
            for (int f = 0; f < 40; f++) {
                if ((f > kCenter[d] - 1 ? -2 : -1) == half) {
                    open += (int) std::count(status->atra_grid[d][f], status->atra_grid[d][f] + 8, -2);
                }
            }
            if (owed > open) {
                std::fprintf(stderr, "coop-atlaparts: %s's %s owes %d Atla with %d open slots%s\n", kNames[d], half == -1 ? "front half" : "back half", owed, open,
                             Mutated("atla_repair_off") ? ": left as it is (atla_repair_off)" : "");
            }
            for (int lost = owed - open; lost > 0 && !Mutated("atla_repair_off"); lost--) {
                // BtAtraListMake's floors for the half: the front [0, center - 1), the back [center, max - 1).
                const int first = half == -1 ? 0 : kCenter[d];
                const int end = half == -1 ? kCenter[d] - 1 : kMax[d] - 1;
                int       best = -1;

                for (int f = first; f < end; f++) {
                    if (dng->GetMaxAtraNum(d, f) > 0 && dng->GetMaxAtraNum(d, f) < 8 && (best < 0 || dng->GetMaxAtraNum(d, f) < dng->GetMaxAtraNum(d, best))) {
                        best = f;
                    }
                }
                if (best >= 0) {
                    dng->SetGetAtra(d, best, -2);
                } else { // no floor of the half has room: one taken slot of it opens again
                    int *taken = nullptr;

                    for (int f = first; f < end && taken == nullptr; f++) {
                        int *at = std::find(status->atra_grid[d][f], status->atra_grid[d][f] + 8, -3);

                        taken = at != status->atra_grid[d][f] + 8 ? at : nullptr;
                        best = taken != nullptr ? f : best;
                    }
                    if (taken == nullptr) {
                        break;
                    }
                    *taken = -2;
                }
                repaired++;
                std::fprintf(stderr, "coop-atlaparts: %s floor %d gets back an Atla to find\n", kNames[d], best + 1);
            }
        }
        if (repaired > 0) {
            std::fprintf(stderr, "atla: repaired %d lost Atla on %s\n", repaired, kNames[d]);
        }
        total += repaired;
    }
    std::fprintf(stderr, "coop-atlaparts: load check: Atla lists %08x before, %08x after, %d repaired\n", before, print(), total);
}

// coop-r265 (GitHub #265 reopened): a save that lost an Atla's content with the Atla still taken (the Georama board's close putting
// the town's old plot back, above all: its part or element gone, its floor's slot and its list entry spent, so no floor can give it
// again and AtlaRepairAfterLoad sees nothing owed). Each dungeon's Atla are retail's fixed table (AtraAppearData: an entry's content,
// a part below 0x28 or an element, a villager among them, past it, and how many floors hold it); the save's list says how many of each
// entry were taken (its count down from the table's, the id cleared at 0). The town holds a part once it is obtained, an element
// while it waits in the town's element list or stands attached to a plot (GetAtraTipNowHave, counted). A part taken and not obtained,
// or an element taken more times than the town holds it, is given back as the take gives it (getAtraToSaveData: AtraPartsGet,
// AtraChipGet). A healthy save is left as it is (an element a story script gave counts as held: it only ever hides a loss). Not
// the Moon Sea's town: a story script clears its plots and elements to be built again (editloop's EdDeleteE05RoboParts), with its
// Atla still taken. DC_COOP_MUTATE=atla_content_repair_off (twin): not given. Test hook DC_COOP_TEST_ATLA_CONTENT_LOST=N: first,
// N Atla of the first dungeon laid out still to be found are taken as GetAtraData takes them (a floor's open slot and the entry's
// count), with nothing given, as a lost content leaves them.
int AtlaContentRepairAfterLoad(CSaveData *save, CUserStatus *status) {
    static const char *const kTowns[6] = {"Norune", "Matataki", "Queens", "Muska Racka", "the Moon Sea's town", "the Gallery's town"};
    static const int         kCenter[6] = {8, 9, 9, 9, 8, 13};
    static const int         kMax[6] = {15, 17, 18, 18, 15, 25};
    static const int         lose = TestEnvInt("DC_COOP_TEST_ATLA_CONTENT_LOST", 0);

    if (save == nullptr || status == nullptr) {
        return 0;
    }
    // (the list laid out: every entry's floor is the table's; a save that never entered the dungeon has none)
    const auto laid = [status](int d) {
        const ATRA_APPEAR *appear = AtraAppearData[d];
        int                n = 0;

        for (; appear[n].id != -1 && n < 100; n++) {
            if (status->atra_registry[d][n].floor != appear[n].floor) {
                return false;
            }
        }
        return n > 0;
    };

    for (int d = 0, lost = 0; d < 6 && lose > 0 && lost == 0; d++) {
        if (!laid(d)) {
            continue;
        }
        for (int j = 0; j < 100 && AtraAppearData[d][j].id != -1 && lost < lose; j++) {
            ATRA_SAVE &e = status->atra_registry[d][j];

            if (e.id == -1 || e.refcount <= 0 || (e.floor != -1 && e.floor != -2)) {
                continue;
            }
            const int first = e.floor == -1 ? 0 : kCenter[d];
            const int end = e.floor == -1 ? kCenter[d] - 1 : kMax[d] - 1;

            for (int f = first; f < end; f++) {
                int *open = std::find(status->atra_grid[d][f], status->atra_grid[d][f] + 8, -2);

                if (open != status->atra_grid[d][f] + 8) {
                    std::fprintf(stderr, "coop-atlaparts: test: Atla %d (entry %d) of dungeon %d taken on floor %d with nothing given (a lost content)\n",
                                 (int) e.id, j, d, f + 1);
                    *open = -3;
                    if (--e.refcount == 0) {
                        e.id = -1;
                    }
                    lost++;
                    break;
                }
            }
        }
    }

    int given = 0;

    for (int d = 0; d < 6; d++) {
        if (d == 4 || !laid(d)) {
            continue;
        }
        const ATRA_APPEAR *appear = AtraAppearData[d];
        int                taken_elements[128] = {};

        for (int j = 0; j < 100 && appear[j].id != -1; j++) {
            const ATRA_SAVE &e = status->atra_registry[d][j];

            if (e.id != -1 && e.id != appear[j].id) {
                continue; // (not the table's: leave it)
            }
            const int left = e.id == -1 ? 0 : std::max<int>(e.refcount, 0);
            const int taken = std::max(appear[j].count - left, 0);

            if (taken <= 0) {
                continue;
            }
            if (appear[j].id < 0x28) {
                SV_EDIT_PARTS_INFO *part = save->GetEditPartsInfo(d, appear[j].id);

                if (part != nullptr && part->obtained == 0) {
                    std::fprintf(stderr, "atla: %s's part %d was taken from an Atla (entry %d) and never reached the town%s\n", kTowns[d], appear[j].id, j,
                                 Mutated("atla_content_repair_off") ? ": left as it is (atla_content_repair_off)" : ": given back");
                    if (!Mutated("atla_content_repair_off") && save->AtraPartsGet(d, appear[j].id) != 0) {
                        given++;
                    }
                }
            } else if (appear[j].id - 0x28 < 128) {
                taken_elements[appear[j].id - 0x28] += taken;
            }
        }

        // (the elements the town holds: waiting in its list, or attached to a plot)
        int       held[128] = {};
        const s16 *list = save->GetElemData(d);

        for (int i = 0; list != nullptr && i < 128; i++) {
            if (list[i] >= 0 && list[i] < 128) {
                held[list[i]]++;
            }
        }
        for (int plot = 0; plot < 24; plot++) {
            SV_EDIT_PARTS_INFO *info = save->GetEditPartsInfo(d, plot);
            EDIT_PARTS_ATRA    *atra = GetEditAtraPartsData(d, plot);

            for (int slot = 0; info != nullptr && atra != nullptr && slot < 6; slot++) {
                const int id = atra->elements[slot].id;

                if (id >= 0 && id < 128 && info->element_enabled[slot] != 0) {
                    held[id]++;
                }
            }
        }
        for (int c = 0; c < 128; c++) {
            for (int owed = taken_elements[c] - held[c]; owed > 0; owed--) {
                std::fprintf(stderr, "atla: %s's element %d (Atla %d) was taken %d times and the town holds it %d times%s\n", kTowns[d], c, c + 0x28,
                             taken_elements[c], held[c], Mutated("atla_content_repair_off") ? ": left as it is (atla_content_repair_off)" : ": one given back");
                if (Mutated("atla_content_repair_off") || save->AtraChipGet(d, c) == 0) {
                    break;
                }
                held[c]++;
                given++;
            }
        }
    }
    std::fprintf(stderr, "coop-atlaparts: content check: %d Atla contents given back\n", given);
    return given;
}

int PresentLitPlayer() {
    if (atraGetStatus == 0) {
        return 0;
    }
    if (g_opener_engine.player > 0 && g_opener_engine.kind == kPresentAtla && !Mutated("atlalight_resident")) {
        return g_opener_engine.player; // the opener's own copy runs retail's Atla as its engine: the light is the opener's
    }
    return ActorNumber(0); // retail's own task (unlinked, or player 1's under present_lockstep): the game's player
}

bool PresentLight(int player, const float *stood, float light[4][4], float colour[4][4]) {
    if (player < 1 || player > kMaxPlayers) {
        return false;
    }
    g_lit[player - 1] = 0.0f;

    CFrame *lamp = PresentLitPlayer() == player ? shortAtraEffect.frame->SearchFrame((char *) "light01") : nullptr;

    if (lamp == nullptr) {
        return false;
    }

    // Retail's (Draw_MainUnit): a point light at the effect's "light01" frame on the body standing at stood.
    sceVu0FVECTOR up = {lamp->local[3][0], lamp->local[3][1], lamp->local[3][2], 1.0f};
    sceVu0FVECTOR world;
    sceVu0FVECTOR towards;

    lamp->GetWorldPosition(world, up);
    towards[0] = world[0] - stood[0];
    towards[1] = world[1] - stood[1] - 12.0f;
    towards[2] = world[2] - stood[2];
    towards[3] = 0.0f;

    float dist = sqrtf(towards[0] * towards[0] + towards[1] * towards[1] + towards[2] * towards[2]);

    if (dist <= 10.0f) {
        dist = 10.0f;
    }

    const float power = 5.0f * (100.0f / (dist * dist));

    sceVu0Normalize(towards, towards);
    light[0][3] = towards[0] * power;
    light[1][3] = towards[1] * power;
    light[2][3] = towards[2] * power;
    light[3][3] = 0.0f;
    colour[3][0] = 0.8359375f * atraGetStatusRate__2;
    colour[3][1] = 0.9765625f * atraGetStatusRate__2;
    colour[3][2] = 0.66015625f * atraGetStatusRate__2;
    colour[3][3] = 0.5f * atraGetStatusRate__2;
    g_lit[player - 1] = atraGetStatusRate__2 > 0.0f ? atraGetStatusRate__2 : 1.0f;
    return true;
}

void PresentTestTick(bool held) {
    static const int  opener = TestEnvPlayer("DC_COOP_TEST_OPENER", 0); // (1: player 1's; else the player under test)
    COOP_LOCAL_FN(test) static long long  last = -1;
    const long long   clock = NetplayTestPressClock();

    if (opener < 1 || opener > kMaxPlayers || clock < 0 || clock % 10 != 0 || clock == last) {
        return;
    }
    last = clock;
    // (motion: the opener's body's, the game's player's BtActStatus or the partner's own)
    const int motion = opener == ActorNumber(0) ? (int) BtActStatus.motion_no : CurBody().motion;
    // (lit: the players whose bodies the Atla's light was last drawn on here, comma-joined, 0 none)
    char lit[4 * kMaxPlayers + 2] = "";
    int  at = 0;

    for (int i = 0; i < kMaxPlayers; ++i) {
        if (g_lit[i] > 0.0f) {
            at += std::snprintf(lit + at, sizeof lit - at, "%s%d", at > 0 ? "," : "", i + 1);
        }
    }
    const PresentScreenIn screen; // coop-tripwires3: the opener's own screen state, as its screen has it
    std::fprintf(stderr, "coop-opener: test: p%d clock %lld task %d presenting %d engine %d mesoff %d motion %d held %d atla %d lit %s\n", coop::LinkPlayer().n(), clock,
                 (int) gameTask, (int) g_present[opener - 1].kind, g_opener_engine.player != 0 && !g_opener_engine.done ? 1 : 0, DngMessMan.enabled ? 0 : 1,
                 motion, held ? 1 : 0, (int) atraGetStatus, at > 0 ? lit : "0");
}

PresentScreenIn::PresentScreenIn() : on_(false), counted_(g_engine_screen.made) {
    if (counted_) {
        on_ = g_engine_screen.depth++ == 0; // (the outermost alone: an inner one is the outer's)
        if (on_) {
            EngineScreenSwap();
        }
    }
}

PresentScreenIn::~PresentScreenIn() {
    if (on_) {
        EngineScreenSwap();
    }
    if (counted_ && g_engine_screen.depth > 0) {
        g_engine_screen.depth--;
    }
}

PresentSetScope::PresentSetScope(bool take) : take_(take) {
    const Engine &e = g_opener_engine;

    if (e.player == 0 || e.done || g_engine_screen.made) { // (coop-tripwires3: own screen)
        return;
    }
    ScreenSave(g_screen_kept);
    kept_ = true;
    if (take) { // the set gets the screen of a copy with no presentation on it
        ScreenKept none;

        none.map = infoMap == 0 ? infoMapOld : infoMap;
        ScreenPut(none);
        std::fprintf(stderr, "coop-opener: a state set taken beside player %d's presentation: its screen left out (box %d %d, Atla %d, window %d)\n",
                     e.player, (int) g_screen_kept.small, (int) g_screen_kept.big, (int) g_screen_kept.atla, g_screen_kept.window ? 1 : 0);
    }
}

PresentSetScope::~PresentSetScope() {
    if (!kept_) {
        return;
    }
    ScreenPut(g_screen_kept);
    if (!take_) {
        std::fprintf(stderr, "coop-opener: a state set applied beside player %d's presentation: its screen kept\n", g_opener_engine.player);
    }
}

int PresentTestStateDue() {
    const int due = g_reload_due;

    g_reload_due = 0;
    return due;
}

std::uint32_t PresentHash() {
    std::uint32_t bits = 0;

    for (int i = 0; i < kMaxPlayers; i++) {
        bits |= (std::uint32_t) (g_present[i].kind & 3) << (2 * i);
    }
    return bits;
}

// coop-atlaleave (the v0.2.2 windowed #265 repro's crash: copy B, AV in MotionProc under motionDrive on the first frame of a
// rebuilt floor): a presentation belongs to its floor (its box or ball, its effect loaded in BtCashBuffer). Her copy left the floor
// with her Atla's presentation still running: nothing ended it, the floor's init cleared the world's atraGetStatus but the engine
// keeps its own (EngineScreenSwap), so motionDrive swapped it back in on the new floor and stepped shortAtraEffect, whose motion
// data the new floor's loads had written over. Every mode end on a floor (NetplayModeEnded, while the floor is still there): each
// presentation on it ends as its end command would (EndWorld: the opener free again, step_disable off), and the engine stops.
// Alike on copies leaving one floor together; apart the floor is this copy's alone. DC_COOP_MUTATE=present_floor_kept (twin): kept,
// as before.
void PresentFloorEnded() {
    if (mode != GAME_MODE_DUNGEON || NowDngMap == nullptr || Mutated("present_floor_kept")) {
        return;
    }
    for (const coop::PlayerNum player : coop::Players()) {
        if (g_present[player.slot()].kind != kPresentNone) {
            std::fprintf(stderr, "coop-opener: player %d's %s still presenting as the floor ends: ended with it\n", player.n(),
                         g_present[player.slot()].kind == kPresentAtla ? "Atla" : "chest");
            EndWorld(player, NetplayLinkTick());
        }
    }
    EngineClear("the floor ended");
}

// coop-v03pt2-chests2 (round-2 review: the opener's chest glow on the watchers' copies did not end when the opener left): a presentation
// ended on the other copies only by its opener's own end command (ApplyEnd: a copy speaks for its own player alone) or its floor's end
// (PresentFloorEnded). A player gone mid-opening (their Quit Game, their Leave, a drop) never sent it, so their world half stayed on every
// copy left: the box held open, their glow and item drawn (OthersResidentChestStart, or a body's PartnerPresentChest) for good. The rule:
// a player gone ends their presentation on each copy left as their end command would (EndWorld), where each of them applies the going
// alike (netplay_hold.cpp ReleaseGoneMember); a session's reset (player 1 gone: the session over) ends what each copy drew of the others'
// before it clears them. DC_COOP_MUTATE=present_gone_kept (twin): kept, as before.
void PresentPlayerGone(int player, const char *why) {
    const coop::MaybePlayer who = coop::PlayerFromWire(player); // (the going's player: netplay_hold's number)

    if (!who.has() || g_present[who.get().slot()].kind == kPresentNone || Mutated("present_gone_kept")) {
        return;
    }
    std::fprintf(stderr, "coop-opener: player %d is gone (%s) with their %s still presenting: ended on this copy at link tick %lld\n", player, why,
                 g_present[who.get().slot()].kind == kPresentAtla ? "Atla" : "chest", (long long) NetplayLinkTick());
    EndWorld(who.get(), NetplayLinkTick());
}

void PresentPlayerGone(PlayerNum player, const char *why) {
    PresentPlayerGone(player.slot() + 1, why); // (the table's number, as EndWorld's)
}

// coop-chestarrive (GitHub #308: player 2 alone on a floor opened a chest, player 1 came onto the floor as it played: she stayed stuck
// in it and his camera went to her). The table books the game's player's presentation by the game's-player slot (ActorNumber(0)), the
// resident's body (CharaMain), and a table body's by its body slot. A role swap (coop_worlds FloorRolesSwap: her floor merge, her scene's
// end, a host-less group's leader in or out, a Toan story event's holder in or out) trades the game's player's role with one body slot's:
// the presentations stayed booked by the slots, so each became the other role's player's (her lone chest the arriver's: his copy ran its
// engine on her box, his view on it, her body posed by nothing; a leader's chest left on a body slot its member no longer has). At the swap,
// on every copy that swaps: the two entries trade places with the roles, each posed for its new role at the tick it had reached (a table
// body's chest or Atla, or the game's player's CharaMain), the opener's engine on its own copy going on under its new entry (not started
// again). Any of players 1-6 either way. DC_COOP_MUTATE=present_roles_kept (twin): left booked by the slots, as before.
static void PoseAsBody(Present &p, PlayerNum to) {
    BodyScope body(to.slot()); // (its body slot, BodySlotOf's)

    if (p.kind == kPresentAtla) {
        float turn = 0.0f;

        PartnerPresentAtla(p.entry, false, &turn);
        p.turn = turn;
        p.posed = 1;
        return;
    }
    PartnerPresentChest(p.entry, p.kind == kPresentBig, p.item, p.refusal == 0, false);
    p.posed = p.refusal == 0 ? 1 : 0;
    for (int tick = 1; p.refusal == 0 && tick <= p.ticks; tick++) { // (its pose where the presentation had come to: the hold from its tick)
        PartnerPresentStep(p.kind, tick, false);
    }
}

// (the game's player's body in a presentation, as PresentStartFor and StartAtla set it at a press; the hold's frame by StepWorld's rule)
static void PoseAsResident(Present &p, PlayerNum body) {
    const bool as_body = Mutated("present_record_as_body"); // (twin: read as a body, as before)

    if (!as_body && body.slot() == ResidentPlayer() - 1) { // rolesslice (P2): apart, its player the game's: its record is no body any more
        PartnerPresentForget(body.slot());
    } else {
        BodyScope was(body.slot()); // (the body it played on until now: its opening's pose and glow end)

        PartnerPresentEnd(p.kind, p.posed != 0);
    }
    ResetMovePower();
    iventInfo = DNG_EVENT_NONE;
    UserStatus->step_disable = 1;
    BtActStatus.in_presentation = 1;
    BtActStatus.motion_no = 0;
    if (p.kind == kPresentAtla) {
        sceVu0FVECTOR stood;
        sceVu0FVECTOR ball;
        const bool    toan = UserStatus->cur_chara == CHARA_TOAN;

        sceVu0CopyVector(stood, CharaMain.pos);
        sceVu0CopyVector(ball, NowDngMap->atra[p.entry].pos);
        if ((toan || PlayerAtlaPosed()) && PlayerAtlaPackFits()) {
            LoadPosePack(PlayerAtlaPack(kAtlaPoseFile));
        }
        BtActStatus.shadow_visible = false;
        CharaMain.SetPosition(ball);
        CharaMain.SetRotation(0.0f, 0.0f, 0.0f);
        BtActStatus.motion_no = toan ? 0x2E : 0;
        float turn = 0.0f;

        p.posed = PlayerAtlaStance(ball, stood, &turn) ? 1 : 0;
        p.turn = p.posed != 0 ? turn : 0.0f;
        driveNoInterpolate = 1;
        if (!OpenerHere(ActorNumber(0))) {
            OthersAtlaFxStart(ActorNumber(0), p.entry, p.turn);
        }
        return;
    }
    p.posed = 0;
    if (p.refusal == 0 && UserStatus->cur_chara >= 0 && UserStatus->cur_chara < 6 && LoadPosePack(kChestPacks[UserStatus->cur_chara])) {
        BtActStatus.shadow_visible = false;
        PoseBody(p);
        p.posed = 1;
    }
    if (p.refusal == 0 && !OpenerHere(ActorNumber(0))) {
        OthersResidentChestStart(ActorNumber(0), p.entry, p.kind == kPresentBig, p.item);
    }
}

// coop-chestarrive: this copy's engine of a presentation that goes on under another entry (PresentRolesSwap) goes on as that entry's, not
// started again (EngineTick starts one whose player changed). On the opener's copy alone (the engine is never in the state set).
static void EngineGoesOnAs(int from, int to) {
    if (g_opener_engine.player == from) {
        g_opener_engine.player = to;
        std::fprintf(stderr, "coop-opener: this copy's engine of player %d's presentation goes on as player %d's\n", from, to);
    } else if (g_opener_engine.player == to) {
        g_opener_engine.player = from;
        std::fprintf(stderr, "coop-opener: this copy's engine of player %d's presentation goes on as player %d's\n", to, from);
    }
}

void PresentRolesSwap(PlayerNum to) {
    const int game = ActorNumber(0);

    if (to.slot() == game - 1 || (g_present[game - 1].kind == kPresentNone && g_present[to.slot()].kind == kPresentNone) ||
        Mutated("present_roles_kept")) {
        return;
    }

    const Present to_body = g_present[game - 1];   // the game's player's until now: its member a table body from here
    const Present to_game = g_present[to.slot()];  // that body's until now: its member the game's player from here

    g_present[to.slot()] = to_body;
    g_present[game - 1] = to_game;
    if (to_game.kind != kPresentNone) {
        PoseAsResident(g_present[game - 1], to); // (first: its body's pose ends before that body is posed for the other entry)
    } else { // the game's player's body is the other member now: out of the presentation, as an end frees it (EndWorld), nothing ended
        BtActStatus.motion_no = 0;
        BtActStatus.shadow_visible = true;
        BtActStatus.in_presentation = 0;
        UserStatus->step_disable = 0;
    }
    if (to_body.kind != kPresentNone) {
        PoseAsBody(g_present[to.slot()], to);
        std::fprintf(stderr, "coop-opener: player %d's %s goes on as player %d's at the role swap, %d ticks in\n", game,
                     to_body.kind == kPresentAtla ? "Atla" : "chest", to.slot() + 1, (int) to_body.ticks);
    }
    if (to_game.kind != kPresentNone) {
        std::fprintf(stderr, "coop-opener: player %d's %s goes on as player %d's at the role swap, %d ticks in\n", to.slot() + 1,
                     to_game.kind == kPresentAtla ? "Atla" : "chest", game, (int) to_game.ticks);
    }
    EngineGoesOnAs(game, to.slot() + 1);
}

void PresentResetForSession() {
    EngineClear("session reset");
    for (const coop::PlayerNum player : coop::Players()) {
        if (g_present[player.slot()].kind != kPresentNone && !Mutated("present_gone_kept")) {
            OthersAtlaFxEnd(player);        // (what this copy drew of it: draw only, no world left to end)
            OthersResidentChestEnd(player);
        }
        g_present[player.slot()] = Present{};
    }
}

// coop-camflash: see coop_opener.hpp. On the opener's copy alone (its engine's step 1; the camera written is the presentation's,
// SubCamera, which no other copy draws or checks; the effect is stepped on that copy alone too).
void ChestCameraOwe(CMotionModel *effect) {
    if (Mutated("camflash_stale")) {
        std::fprintf(stderr, "coop-camflash: the chest's first frame left on SubCamera's last eye at link tick %lld (camflash_stale)\n",
                     (long long) NetplayLinkTick());
        return;
    }
    if (effect == nullptr || effect->frame == nullptr || NowCamera__3 == nullptr) {
        return;
    }
    // The effect posed at the frame step 1 set (10): its step evaluates the pose at its clock, then moves the clock on, so with
    // the clock put back motionDrive's own step this tick evaluates the very same pose, as retail's. Then retail's step-2 read.
    const MOTION_STATE clock = effect->motion.state;

    effect->Step();
    effect->motion.state = clock;
    setCameraPassData(static_cast<CFrameVu1 *>(effect->frame), NowCamera__3, (char *) "cam", (char *) "int");
    if (TestEnvOn("DC_COOP_DEBUG")) {
        std::fprintf(stderr, "coop-camflash: the chest's camera from its effect's first pose at link tick %lld\n", (long long) NetplayLinkTick());
    }
}
} // namespace coop

// coop-tripwires2: gameloop.cpp DrawDungeon, after the world's SystemMesStep and SystemMesDraw: the opener's engine's own message
// slot stepped and drawn as retail's one was (on the opener's copy alone: only it has an engine).
void CoopOpenerMesStepDraw() {
    if (!coop::g_engine_mes_made || coop::g_opener_engine.mes_waits) { // (coop-annexmsg: its message waits for its word's tick)
        return;
    }
    coop::EngineMesIn mes;

    dc::game::SystemMesStep();
    dc::game::SystemMesDraw();
}
