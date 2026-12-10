#include "coop/game_ns.hpp"
#include "coop/coop.hpp"
#include "coop/netplay.hpp"
#include "coop/coop_opener.hpp" // coop-opt7 step 3: her own chest and Atla on her copy's engine
#include "coop/coop_actor.hpp" // coop-opt7e: the partner's player number (ActorNumber)
#include "coop/coop_fullmenu.hpp" // coop-016: the item scene test's pick once a player's menu is open

#include <SDL3/SDL.h>
#include <libvu0.h>

#include <algorithm>
#include <array>
#include <optional> // coop-p12sweep3: the item scene hook's user body
#include <cstdint>
#include <filesystem> // coop-keyhide: the keyring hook's go file
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <cstdlib>
#include <cstring>
#include <new>

#include "battlemenu/internal.hpp" // coop-keypick: item names
#include "btitem.hpp"          // coop-keypick: PortItemSelectResult
#include "btactstatus.hpp"
#include "text/caption_text.hpp"
#include "dngstatusdata.hpp"
#include "clsmes.hpp"
#include "menu_save.hpp"
#include "randomitem.hpp"
#include "stealitem.hpp" // coop-stealback
#include "rect.hpp"
#include "render/texture_registry.hpp" // coop-usebands: the key window's pictures in the registry
#include "savedata.hpp"
#include "shot_freefuncs.hpp"
#include "snd.hpp"
#include "btitem.hpp"
#include "btmisc.hpp"
#include "camerafollow.hpp"
#include "mathconst.h" // coop-xiaogap: PI_SHORT, TWO_PI (a spot's camera reset)
#include "character.hpp"
#include "clothread.hpp"
#include "collision.hpp"
#include "collisiondata.hpp"
#include "dataalloc.hpp"
#include "dataread.hpp"
#include "dranmapfield.hpp"
#include "dun/gameloop.hpp"
#include "dngmessageman.hpp"
#include "dungeoneventdata.hpp"
#include "dungeoneventman.hpp"
#include "dungeonmap.hpp"
#include "sysmes.hpp"
#include "frame.hpp"
#include "frameattr.hpp"
#include "gamepad.hpp"
#include "gameutil.hpp"
#include "hitvalue.hpp"
#include "itemdata.hpp"
#include "editmapscript.hpp" // coop-pt1111b: the town's mode (GameMode)
#include "menu_draw.hpp"
#include "language.h" // coop-usebands2: LANG_JAPANESE
#include "main.hpp"     // coop-usebands2: SystemMes
#include "memcard.hpp" // coop-p2keygui: DrawMenuWaku, DrawMenuObjectVibe
#include "coop/coop_itemwindow.hpp" // coop-keylook: the game's window per player
#include "mglib.hpp"
#include "motionmodel.hpp" // coop-openercam: her opening's camera
#include "monstorunit.hpp"
#include "input/mouse_collision.hpp"
#include "runscript.hpp"   // coop-keydoor: the key door's script, run beside the game
#include "btsysscript.hpp" // coop-keydoor: its object handles
#include "shot_utils.hpp"
#include "platform/arena.hpp" // coop-xiaogap2: the jump pack on player 1's body, pinned
#include "platform/config.hpp"
#include "platform/input.hpp"
#include "texture.hpp"
#include "textureanime.hpp"
#include "userstatus.hpp"

#include "coop/coop_core.hpp"
#include "coop/coop_player.hpp" // R3 S3
#include "coop/coop_camtest.hpp" // coop-dungeonp2
#include "coop/coop_combat.hpp" // coop: combat
#include "coop/coop_interact.hpp"
#include "coop/coop_inventory.hpp" // coop-inventory
#include "coop/coop_menu.hpp"      // coop-keypick: MenuNotePrompt
#include "coop/coop_party.hpp"
#include "coop/coop_prompt.hpp"
#include "coop/coop_worlds.hpp" // coop-keyring: CoopWorldsApart
#include "coop/coop_message.hpp" // coop-itemprompt
#include "coop/coop_audio.hpp"   // coop-atlaopen: her presentations' special sounds
#include "coop/coop_camera.hpp"  // coop-skeldoor: CoopCameraObject (her refusal turns to her camera)
#include "coop/coop_town.hpp"    // coop-doorfix: CoopTownCaveRefusal
#include "edit.hpp"              // coop-skeldoor: EdEventInfo (the refusal's character and camera)
#include "coop/coop_state.hpp"
#include "coop/coop_members.hpp" // G2 round 3: BodyMember, BodyDown

namespace dc::game {
int keyCtrl(float x, float y, MOTION_INFO *motion);

extern CFrameVu1 *CharaFrame;
extern std::string BtCfgCash; // coop-chestfix: the floor's map name, as MapLoad last loaded it (a char[64] at 6ec3b808)
extern std::array<char, 32> BtLoadMapFileName; // cand1112c: the floor's map name its script set (_SET_DUNGEON_MAP), in the state set
extern int        statusAlarmRate;
extern s32        gameTask;
extern s32        iventMarker;
extern s32        mode; // coop-doorprompt: the town door's picker closes outside a town
extern s32        infoMap; // coop-xiaogap2: the mini-map's switch, off for the gap cutscene's draw on the jumper's copy

int createAttachVolume(int item_no, int dungeon);

// coop-keydoor: editloop3.cpp's event interpreter (game/editloop3.hpp; the port's EditLoop3_EdEventScript before 9418a550
// made the fork's own one the only one), whose ext table the key door's own interpreter borrows.
extern CRunScript EdEventScript;
// sysmes.cpp's system message state (repin: out of its anonymous namespace for coop).
extern int SystemMesNo;
extern int SystemMesInputKey;
extern CDungeonMap UraDungeonMap; // coop-gatekeyno: the floor's back map (gameloop.cpp), for LogFloorGateKey's line
} // namespace dc::game

namespace coop {

namespace {

bool g_her_script_start = false; // coop-skeldoor: the script starting now is her Cross's (Interact)
COOP_SHARED(g_her_script_start);
int  g_script_starter = 1;       // coop-samevote: whose Cross started the game's script now (the game's own: its resident's; a body's: its player)
COOP_SHARED(g_script_starter);

// The gate keys DunMoveChara gives through its "got the key" presentation (BtGetGateKey_Init).
bool GateKey(int item) {
    switch (item) {
        case ITEM_DRAN_S_CREST:
        case ITEM_SHINY_STONE:
        case ITEM_RED_BERRY:
        case ITEM_HOOK:
        case ITEM_KING_S_SLATE:
        case ITEM_GUN_POWDER:
        case ITEM_CLOCK_HANDS:
        case ITEM_POINTY_CHESTNUT:
        case ITEM_BLACK_KNIGHT_CREST:
            return true;
    }

    return false;
}

// Each character's chest motions, as the player's chest presentation loads them (BtGetTreasurebox*).
const char *const kChestPacks[6] = {"dun/mainchara/c01d_ex00.chr", "dun/mainchara/c04b_ex00.chr", "dun/mainchara/c06b_ex00.chr",
                                    "dun/mainchara/c05a_ex00.chr", "dun/mainchara/c10b_ex00.chr", "dun/mainchara/c18a_ex00.chr"};
constexpr int kChestPackBytes = 512 * 1024;
constexpr int kChestQuads = 0x10000;

// The opening motions: small chest, large chest (the presentation's 0x2A and 0x2C).
constexpr int kOpenSmall = 0x2A;
constexpr int kOpenBig = 0x2C;
// coop-actorswap: her Atla's pose, the chest set's standing grab of the item (big chest: no kneel).
constexpr int kAtlaGrab = 0x2C;
// coop-atlahold: the same set's held pose after it, item up (retail's big chest goes on to it at the grab's end)
constexpr int kAtlaHold = 0x2D;
constexpr int kOpenTicksMax = 150;

// How many frames motion has in whichever of the partner's motion sets holds it (the chest motions are
// an added set, not the base one HasMotion reads), 0 when none.
int ChestMotionFrames(int motion) {
    int             index = -1;
    tagMOTION_TYPE *type = CurBody().chara->GetMotionParam(motion, &index, nullptr, nullptr, nullptr);

    if (type == nullptr || index < 0) {
        return 0;
    }

    return std::max(0, (int) (type->motion_info[index].end - type->motion_info[index].start));
}

// coop-actorswap (Jep's 2026-10-30 playtest: her small chest's opening "sometimes just has her in the end pose"): each motion
// set keeps its own clock (the chest set is an added one), and CCharacter::Step starts a motion from its first frame only when
// it is not the one that set last played. Her second small chest's 0x2A found the chest set still on 0x2A, ended, so it stood
// in the end pose. A presentation's motion therefore restarts from its first frame (flag 4, as retail's 'restart').
// DC_COOP_MUTATE=chestrestart: no restart, as before (twin).
int ChestPlayFlags(int flags) {
    return Mutated("chestrestart") ? flags : flags | 4;
}

// Where the set that holds motion stands: its frame now, and the motion's first and last frames. False when none holds it.
bool ChestMotionAt(int motion, float *now, int *start, int *end) {
    int             index = -1;
    tagMOTION_TYPE *type = CurBodyObject() != nullptr ? CurBody().chara->GetMotionParam(motion, &index, nullptr, nullptr, nullptr) : nullptr;

    if (type == nullptr || index < 0) {
        return false;
    }

    *now = type->state.time;
    *start = (int) type->motion_info[index].start;
    *end = (int) type->motion_info[index].end;
    return true;
}

// Adds the partner's chest motions (base2.cfg of its _ex00 pack) as an extra motion set, in an arena
// of their own that is rewound for each member, so the body, weapon and the player are untouched.
bool LoadChestMotions() {
    int chara = CurBody().loaded_chara;

    if (CurBody().ex_chara == chara) {
        return true;
    }

    if (CurBody().ex_pack == nullptr) {
        CurBody().ex_pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kChestPackBytes]);
        CurBody().ex_model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kChestQuads) * 16];
    }

    int size = 0;

    if (LoadFile((char *) kChestPacks[chara], CurBody().ex_pack, &size) == 0 || size <= 0 || size > kChestPackBytes) {
        std::fprintf(stderr, "coop: cannot load %s\n", kChestPacks[chara]);
        return false;
    }

    CurBody().ex_arena.base = CurBody().ex_model;
    CurBody().ex_arena.buffer = CurBody().ex_model;
    CurBody().ex_arena.used = 0;
    CurBody().ex_arena.limit = kChestQuads;
    CurBody().chara->DeleteExtendMotion();
    CurBody().chara->LoadPackData(CurBody().ex_pack, (char *) "base2.cfg", &CurBody().ex_arena, &CurBody().ex_arena);
    CurBody().ex_chara = chara;

    if (CoopDebug()) {
        CCharacter *partner = CurBody().chara;

        for (int i = 0; i < CHARA_MOTION_MAX; i++) {
            if (partner->motion[i] != nullptr) {
                std::printf("coop-debug: motion set %d: %d to %d, info %p\n", i, partner->motion_start[i], partner->motion_end[i],
                            (void *) partner->motion[i]->motion_info);
            }
        }

        for (int m : {0x24, 0x2A, 0x2B, 0x2C, 0x2D}) {
            int index = -1;
            int set = -1;
            tagMOTION_TYPE *type = partner->GetMotionParam(m, &index, nullptr, nullptr, &set);

            std::printf("coop-debug: motion %#x: set %d index %d frames %d to %d\n", m, set, index,
                        type != nullptr && index >= 0 ? type->motion_info[index].start : -1,
                        type != nullptr && index >= 0 ? type->motion_info[index].end : -1);
        }
    }

    std::printf("coop: partner chest motions %s, %d quadwords, small %d big %d\n", kChestPacks[chara], CurBody().ex_arena.used,
                ChestMotionFrames(kOpenSmall), ChestMotionFrames(kOpenBig));
    return true;
}

// Retail's presentation (BtGetTreasureboxSmall_Loop, BtGetTreasureboxBig_Loop) stands the opener's frame
// on the box, unturned: the opening motion itself carries the body out to the box's front (+z), facing
// it, and the presentation then leaves the opener 10 in front, turned -PI to face the box. The partner's
// motions are the same ones, so it opens the same way: it stands 10 in front of the box and, while the
// motion plays, its frame is on the box (PoseBusy). Turning the frame toward the box from where the
// partner stood instead carried the body into the box, facing back (Jep's Xiao). DC_COOP_MUTATE=chestturn
// does that, for the test's twin.
constexpr float kOpenFront = 10.0f;

// The opening's pose as drawn, for the log line the chest test reads (LogPose): the box, the opening's
// length, the body (the skeleton's root) halfway through it, and the ticks left until the standing check.
struct OpenPose {
    float         box[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    int           ticks = 0;
    bool          sampled = false;
    sceVu0FMATRIX body;
    int           after = 0;
    int           swings = 0; // coop-chestface: her swing count at the close (LogPose: none since)
};

OpenPose g_pose;
COOP_LOCAL(g_pose, "a test's log line (LogPose): the opening's pose as drawn");

// The skeleton's root (the partner frame's first child) in the world; false without one.
bool BodyMatrix(sceVu0FMATRIX matrix) {
    CFrame *bone = CurBodyObject() != nullptr && CurBody().chara->frame != nullptr ? CurBody().chara->frame->child : nullptr;

    if (bone == nullptr) {
        return false;
    }

    bone->GetLWMatrix(matrix);
    return true;
}

// How far (-1 to 1) direction points from `from` toward the box, on the ground.
float TowardBox(const float *from, const float *direction) {
    float dx = g_pose.box[0] - from[0];
    float dz = g_pose.box[2] - from[2];
    float a = sqrtf(dx * dx + dz * dz);
    float b = sqrtf(direction[0] * direction[0] + direction[2] * direction[2]);

    return a > 0.0f && b > 0.0f ? (dx * direction[0] + dz * direction[2]) / (a * b) : 0.0f;
}

// Logs, from the bones, where the opening put the body and which way it faced: the body halfway through
// the opening (its distance from the box, which side) and its facing toward the box (the standing facing,
// the frame's turn, put in the root bone's axes as standing and taken out again as opening); then where
// the partner stands after it and whether it faces the box. Logging only: nothing of the game changes.
void LogPose() {
    sceVu0FMATRIX idle;

    if (!g_pose.sampled || !BodyMatrix(idle)) {
        std::printf("coop: partner chest pose: no sample\n");
        return;
    }

    float rotation[4];

    CurBody().chara->frame->GetRotation(rotation);

    float facing[3] = {sinf(rotation[1]), 0.0f, cosf(rotation[1])};
    float body_facing[3] = {0.0f, 0.0f, 0.0f};

    for (int axis = 0; axis < 3; axis++) {
        float length = idle[axis][0] * idle[axis][0] + idle[axis][1] * idle[axis][1] + idle[axis][2] * idle[axis][2];
        float along = length > 0.0f ? (facing[0] * idle[axis][0] + facing[2] * idle[axis][2]) / length : 0.0f;

        for (int k = 0; k < 3; k++) {
            body_facing[k] += along * g_pose.body[axis][k];
        }
    }

    const float *body = g_pose.body[3];
    float        bx = body[0] - g_pose.box[0];
    float        bz = body[2] - g_pose.box[2];
    float        sx = idle[3][0] - g_pose.box[0];
    float        sz = idle[3][2] - g_pose.box[2];

    std::printf("coop: partner chest pose: chara %d box (%.1f %.1f) body (%.1f %.1f) %.1f from it, %s side, facing %.2f toward it; "
                "stands %.1f from it, facing %.2f toward it; %d swings since the close\n",
                CurBody().loaded_chara, g_pose.box[0], g_pose.box[2], body[0], body[2], sqrtf(bx * bx + bz * bz),
                bz > 0.0f ? "front" : "back", TowardBox(body, body_facing), sqrtf(sx * sx + sz * sz), TowardBox(idle[3], facing),
                CurBody().swings - g_pose.swings);
}

// coop-openercam: her opening's camera, as retail's presentation frames his (Jep's 2026-10-27 playtest: "P2 should get the
// same chest opening animation P1 gets, with whatever character she plays, shown only on her screen"). Retail's camera
// rides the "cam" and "int" frames of the opening's effect model (igetfx, igetfxb in dun/pack/maindat.pac: setCameraPassData
// in BtGetTreasurebox*_Loop); the partner gets a copy of those models of her own, stood on her box, so his presentation's
// (itemOpenSmallFx, itemOpenBigFx) is never touched. Loaded and stepped on both copies alike; only her copy draws from the
// camera (CoopViewBegin). Heap memory, outside the snapshot's state set.
struct OpeningFx {
    u_int         *pack = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    CMotionModel  *fx[2] = {nullptr, nullptr};
    MOTION_INFO    info[2] = {{10, 80, 0.5f, 0}, {10, 80, 0.5f, 0}};
    // coop-six6: under DC_COOP_MUTATE=item_one_a_copy (twin) whose opening's held-up item this copy shows (one a copy, as before), -1
    // none. Otherwise every opener's item is its own (ChestItem, in a texture block of its slot's: ItemBlockOf).
    int            item_owner = -1;
    bool           failed = false;
    // coop-chestfix (Jep's 2026-10-29 playtest, parked 5: her chest's opening "sits on its final frame"): retail draws the opening
    // box itself (itemOpenSmall / itemOpenBig: dun/etc/itemget_s and itemget_b in the floor's .mpd, lid opening by its motion) in
    // place of the floor's box, whose lid it sets open at once (lid_angle -30). Her copy keeps its own of both models, loaded
    // from the floor's .mpd (BtCfgCash) on her first opening there, and draws them at her opening's frame. Draw-only, her copy.
    u_char        *box_pack = nullptr;
    u_char        *box_model = nullptr;
    CDataAlloc2<1> box_arena;
    CMotionModel  *box[2] = {nullptr, nullptr};
    MOTION_INFO    box_info[2] = {{10, 80, 0.5f, 0}, {10, 80, 0.5f, 0}};
    char           box_map[64] = {};
};

constexpr int kFxPackBytes = 2 * 1024 * 1024;
constexpr int kBoxPackBytes = 6400000; // (MapLoad's limit for a floor's .mpd)
constexpr int kBoxQuads = 0x20000;
constexpr int kFxQuads = 0x40000;

// coop-atlaopen (Jep's 2026-10-27 playtest: her chest has "no item-acquired sound and the animation ends at once instead of
// holding on the acquired screen like P1's"): retail's opening runs by its effect's frames (0.5 a tick from 10): the lid's
// sound and the acquired jingle (special set 2) at 19.5 (small) or 14.5 (large), the item grows over the box from 50 to 55,
// and at 79 the opener holds the item up (motion 0x2B / 0x2D) with its "acquired" message until Cross or Circle. Hers
// counts the same ticks (CurBody().open_tick, simulation state), so both copies agree on them. DC_COOP_MUTATE=chestquick:
// her opening as before (the item's message and sound at once, done after the opening motion's length); chestitem: no item.
constexpr int FxTick(float frame) {
    return (int) ((frame - 10.0f) / 0.5f);
}
constexpr int kOpenSoundSmall = FxTick(19.5f);
constexpr int kOpenSoundBig = FxTick(14.5f);
constexpr int kOpenHold = FxTick(79.0f);
constexpr int kItemBlock = 0x3D; // (no other user on a floor: the Atla's is 0x3E, the stand-in's 0x3C)
// coop-six6: the texture block of a body slot's held-up chest item (and its own gate key's): player 2's partner slot (and the resident's
// slot 0) kItemBlock as before; players 3-6's slots 160 to 163 (texture.hpp kTextureBlockCount 164), so every opener's item on a copy
// has pictures of its own (one copy draws at most five other openers: player 1's chest is retail's presentation on his own copy).
constexpr int kMoreItemBlocks = 160;

// coop-v03pt2-chests: slot 0's (player 1's, drawn on the others' copies: OthersResidentChestStart) block 164, its own, so player 1's
// item and player 2's show at once on a third copy.
constexpr int kSlot0ItemBlock = 164;

int ItemBlockOf(int slot) {
    if (slot == 0 && !Mutated("item_one_a_copy")) {
        return kSlot0ItemBlock;
    }
    return slot >= 2 && slot < kMaxPlayers && !Mutated("item_one_a_copy") ? kMoreItemBlocks + slot - 2 : kItemBlock;
}

// coop-atlaopen: the item an opener found, held up over the box (retail's itemBoxModel), on the copies that draw its opening: its
// files, its model and texture (block ItemBlockOf), its full size, how it bobs. coop-six6: one a body slot (was one a copy).
struct ChestItem {
    u_int         *files = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    CFrame        *item = nullptr;
    float          full = 1.0f;
    float          bob = -PI;
};
ChestItem g_chest_items[kMaxPlayers];
COOP_LOCAL(g_chest_items, "this copy's held-up chest items (frames: presentation)");

ChestItem &ItemOf() {
    return g_chest_items[Mutated("item_one_a_copy") ? PlayerSlot(2) : CurSlot()]; // (R3 S11, by number: the twin's one item a copy (the partner slot's))
}
constexpr int kItemFileBytes = 1024 * 1024;
constexpr int kItemQuads = 0x10000;

OpeningFx *g_fx = nullptr;
COOP_LOCAL(g_fx, "this copy's chest opening presentation (heap effects and models: presentation)");

// coop-six6 (the others' copies, any number of openers at once): each opening's own glow and box state, by body slot; the models are
// g_fx's, shared, posed for each opening as it is drawn (its effect kind, its effect frame, its box). Draw only, never in the state set.
// DC_COOP_MUTATE=glow_one_a_copy (twin): one opening's glow a copy, a second opener's not drawn while another's plays, as before.
struct ChestGlow {
    int   playing = -1;   // 0 small, 1 large, -1 none
    float time = 0.0f;    // the effect's frame (retail's: 10 to 79, 0.5 a tick)
    float at[4] = {};     // where it stands (the box)
    int   hidden_box = -1; // the floor's box left out of this frame's DrawItemBox (-1 none), its used flag
    s32   hidden_used = 0;
    float box_drawn = 0.0f;
    float glow_drawn = 0.0f;
    float item_drawn = 0.0f;
    bool  said = false;   // its first draw said
    int   resident_box = -1; // coop-v03pt2-chests: the game's player's opening (no body record): the box it opens, -1 a body's
};
ChestGlow g_chest_glows[kMaxPlayers];
COOP_LOCAL(g_chest_glows, "this copy's drawing: what it drew and how (presentation)");

ChestGlow &GlowOf() {
    return g_chest_glows[CurSlot()];
}

bool AnotherGlowPlays() {
    for (int slot = 0; slot < kMaxPlayers; slot++) {
        if (slot != CurSlot() && g_chest_glows[slot].playing >= 0) {
            return true;
        }
    }
    return false;
}

void StepOpeningFx();
bool DrawsPartnerPresentation();
bool ShowsPartnerChest();
bool LoadOpeningBox();

bool LoadOpeningFx() {
    if (g_fx == nullptr) {
        g_fx = new OpeningFx();
    }

    if (g_fx->fx[0] != nullptr || g_fx->failed) {
        return !g_fx->failed;
    }

    g_fx->pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kFxPackBytes]);
    g_fx->model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kFxQuads) * 16];

    int size = 0;

    if (LoadFile((char *) "dun/pack/maindat.pac", g_fx->pack, &size) == 0 || size <= 0 || size > kFxPackBytes) {
        std::fprintf(stderr, "coop: cannot load dun/pack/maindat.pac for the opening's camera\n");
        g_fx->failed = true;
        return false;
    }

    g_fx->arena.base = g_fx->model;
    g_fx->arena.buffer = g_fx->model;
    g_fx->arena.used = 0;
    g_fx->arena.limit = kFxQuads;

    const char *names[2] = {"igetfx", "igetfxb"};

    for (int i = 0; i < 2; i++) {
        g_fx->fx[i] = new CMotionModel();
        g_fx->fx[i]->LoadPack(g_fx->pack, (char *) names[i], &g_fx->arena, &g_fx->arena, &g_fx->info[i], 0);
    }

    std::printf("coop: partner opening camera models loaded, %d quadwords\n", g_fx->arena.used);
    return true;
}

// Stands her copy of the effect on the box at the start of its motion, as BtGetTreasurebox*_Loop's step 1 stands his.
void StartOpeningFx(const float *box, bool big) {
    if (!LoadOpeningFx()) {
        return;
    }

    int        i = big ? 1 : 0;
    ChestGlow &glow = GlowOf();

    if (AnotherGlowPlays() && Mutated("glow_one_a_copy")) { // (the twin: one opening's glow a copy, as before)
        std::fprintf(stderr, "coop: player %d's chest glow not drawn on this copy: another's plays (glow_one_a_copy)\n", coop::BodyPlayerNo().n());
        return;
    }
    glow = ChestGlow{};
    glow.at[0] = box[0];
    glow.at[1] = box[1];
    glow.at[2] = box[2];
    glow.at[3] = 1.0f;
    glow.time = 10.5f; // (retail's frame 10, stepped once as the effect's Step does)
    glow.playing = i;
    if (g_fx->item_owner < 0 && Mutated("item_one_a_copy")) {
        g_fx->item_owner = CurSlot();
    }
    StepOpeningFx();

    if (ShowsPartnerChest() && !Mutated("chestlid")) { // coop-chestfix; coop-chestseen: every copy
        LoadOpeningBox();
    }
}

// Each tick of her opening: the effect's next frame (coop-opt7 step 4: its camera, coop-openercam's on her copy, is gone: her
// copy shows retail's own presentation).
void StepOpeningFx() {
    ChestGlow &glow = GlowOf(); // (coop-six6: the body in scope's own opening)

    if (g_fx == nullptr || glow.playing < 0) {
        return;
    }

    // coop-atlaopen: none past 79, where retail's stops and holds (stepped on, the effect's motion ran out at 80 and started
    // over at 10, its camera and the item's growth with it).
    if (glow.time < 79.0f || Mutated("chestquick")) {
        glow.time += 0.5f;
        if (glow.time >= 80.0f) {
            glow.time = 10.5f; // (chestquick's: the motion over, from its start again)
        }
    }
}

// The end of the body in scope's opening glow on this copy (and its item's, when the item is its).
void EndOpeningGlow() {
    if (g_fx == nullptr) {
        return;
    }
    GlowOf().playing = -1;
    if (g_fx->item_owner == CurSlot()) {
        g_fx->item_owner = -1;
    }
}

// coop-chestfix: her copy's opening boxes, from the floor's .mpd as MapLoad loads retail's (false: none to draw).
// cand1112c (x-chest-seen-small red once in the 11-12 soak: no box on either screen): the floor's name was BtCfgCash, the map
// loader's own cache, which only a load by the floor's script fills; a copy whose floor came in a state set (a link's resync
// before the floor's script ran, then the fixture; a catch-up join) has it empty, or another floor's. The name is now the
// script's own BtLoadMapFileName (what that load is given, and in the state set). DC_COOP_MUTATE=boxmap_cache (twin): the cache,
// as before. DC_COOP_TEST_MAPCASH_LOST (x-chest-seen -FromSet): this copy's cache emptied here, as on such a copy.
bool LoadOpeningBox() {
    if (TestEnv("DC_COOP_TEST_MAPCASH_LOST") != nullptr) {
        BtCfgCash.clear();
    }

    const std::string map = Mutated("boxmap_cache") ? BtCfgCash : std::string(BtLoadMapFileName.data(), strnlen(BtLoadMapFileName.data(), BtLoadMapFileName.size()));

    if (g_fx == nullptr || map.empty()) {
        if (g_fx != nullptr) {
            std::fprintf(stderr, "coop: no floor map name for her opening's box\n");
        }
        return false;
    }

    if (g_fx->box[0] != nullptr && std::strcmp(g_fx->box_map, map.c_str()) == 0) {
        return true;
    }

    if (g_fx->box_pack == nullptr) {
        g_fx->box_pack = new (std::align_val_t{64}) u_char[kBoxPackBytes];
        g_fx->box_model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kBoxQuads) * 16];
    }

    g_fx->box[0] = g_fx->box[1] = nullptr;
    std::snprintf(g_fx->box_map, sizeof(g_fx->box_map), "%s", map.c_str());

    char path[96];
    int  size = 0;

    std::snprintf(path, sizeof(path), "dun/mpd_pack/%s.mpd", map.c_str());

    if (LoadFile(path, g_fx->box_pack, &size) == 0 || size <= 0 || size > kBoxPackBytes) {
        std::fprintf(stderr, "coop: cannot load %s for her opening's box\n", path);
        return false;
    }

    g_fx->box_arena.base = g_fx->box_model;
    g_fx->box_arena.buffer = g_fx->box_model;
    g_fx->box_arena.used = 0;
    g_fx->box_arena.limit = kBoxQuads;

    const char *names[2] = {"dun/etc/itemget_s/d01i02m", "dun/etc/itemget_b/d01i01m"};

    for (int i = 0; i < 2; i++) {
        g_fx->box[i] = new CMotionModel();
        g_fx->box[i]->LoadPack(reinterpret_cast<u_int *>(g_fx->box_pack), (char *) names[i], &g_fx->box_arena, &g_fx->box_arena, &g_fx->box_info[i], 0);
    }

    std::printf("coop: partner opening boxes loaded from %s, %d quadwords\n", path, g_fx->box_arena.used);
    return true;
}

// Whether this copy draws the partner's own presentations (her chest's and Atla's): her copy. (Unlinked, the one screen
// is player 1's view, as before.) coop-six6: the body in scope's own copy (players 3-6 with copies of their own; outside any scope the
// partner body's, player 2's, as before).
bool DrawsPartnerPresentation() {
    return coop::LinkPlayer() == coop::BodyPlayerNo();
}

// coop-chestseen (Jep's 2026-11-03 ask: player 1 sees her chest open, the item rising with its light and floating there until
// her Cross): her chest's opening box, glow and item are drawn on every copy; only its camera stays her copy's
// (CoopViewChoose: OpeningCamera on local player 2). Draw-only, so the copies still step alike. DC_COOP_MUTATE=chestfx_hers:
// her copy alone, as before (twin).
bool ShowsPartnerChest() {
    return DrawsPartnerPresentation() || !Mutated("chestfx_hers");
}

// coop-atlaopen: the item she found, as retail's presentation loads it (BtGetTreasurebox*_Init: its .mds and .img; a
// weapon laid as its owner's pose has it), over the box at a hundredth of its size. On every copy (coop-chestseen).
void LoadOpeningItem(const float *box, bool big, int item_no) {
    if (!ShowsPartnerChest() || Mutated("chestitem") || !LoadOpeningFx()) {
        return;
    }
    if (Mutated("item_one_a_copy") && g_fx->item_owner != CurSlot()) { // (the twin: one item a copy)
        std::fprintf(stderr, "coop: player %d's chest item not drawn on this copy: slot %d's is up\n", coop::BodyPlayerNo().n(), g_fx->item_owner);
        return;
    }

    if (ItemOf().files == nullptr) {
        ItemOf().files = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[2 * kItemFileBytes]);
        ItemOf().model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kItemQuads) * 16];
    }

    char   model_path[64];
    char   texture_path[64];
    int    model_size = 0;
    int    texture_size = 0;
    u_int *texture = reinterpret_cast<u_int *>(reinterpret_cast<u_char *>(ItemOf().files) + kItemFileBytes);

    ItemOf().item = nullptr;
    GlowOf().item_drawn = 0.0f;
    BtGetItemNamePath(model_path, texture_path, item_no);

    if (LoadFile(model_path, ItemOf().files, &model_size) == 0 || model_size <= 0 || model_size > kItemFileBytes ||
        LoadFile(texture_path, texture, &texture_size) == 0 || texture_size <= 0 || texture_size > kItemFileBytes) {
        std::fprintf(stderr, "coop: cannot load %s for her chest's item\n", model_path);
        return;
    }

    ItemOf().arena.base = ItemOf().model;
    ItemOf().arena.buffer = ItemOf().model;
    ItemOf().arena.used = 0;
    ItemOf().arena.limit = kItemQuads;
    SetTempTexture(ItemBlockOf(CurSlot()), (char *) texture);
    ItemOf().item = LoadMDSFile(ItemOf().files, &ItemOf().arena, 0, NULL, NULL);

    if (ItemOf().item == nullptr) {
        return;
    }

    sceVu0FVECTOR at = {box[0], box[1] + 13.0f, box[2], 1.0f};

    ItemOf().full = 1.0f;

    if (big) { // as BtGetTreasureboxBig_Loop lays the weapon by its owner
        int user = ((CDngStatusData *) UserStatus)->CheckWeaponUser(item_no);

        at[0] -= 5.0f;

        if (user == CHARA_XIAO) {
            ItemOf().item->SetRotation(-HALF_PI, -HALF_PI, 0.0f);
            at[0] += 3.5f;
        } else if (user == CHARA_OSMOND) {
            ItemOf().item->SetRotation(-HALF_PI, PI_SHORT, 0.0f);
            at[0] += 2.5f;
        } else if (user == CHARA_RUBY) {
            ItemOf().item->SetRotation(0.0f, HALF_PI_SHORT, 0.0f);
            at[0] += 3.5f;
            ItemOf().full = 2.0f;
        } else {
            ItemOf().item->SetRotation(HALF_PI, 0.0f, HALF_PI);
        }
    }

    ItemOf().item->SetPosition(at);
    ItemOf().item->SetScale(0.01f, 0.01f, 0.01f);
    ItemOf().bob = -PI;
    std::printf("coop: partner chest item %s, %d quadwords\n", model_path, ItemOf().arena.used);
}

void FreeOpeningItem() {
    if (g_fx != nullptr && ItemOf().item != nullptr && (!Mutated("item_one_a_copy") || g_fx->item_owner < 0 || g_fx->item_owner == CurSlot())) { // (coop-six6: its own)
        ItemOf().item = nullptr;
        GlowOf().item_drawn = 0.0f;
        TexManager.DeleteTextureBlock(ItemBlockOf(CurSlot()));
        TexManager.CleanUpTextureList();
    }
}

// The partner stands in front of the box and plays its opening, still until it is done (StepBusy).
// coop-opt7 (local): her presentation is her copy's engine (its camera, jingle and messages); the world half poses her, and
// the other copies draw the glow and item (draw only; others).
void StartOpening(const float *box, bool big, bool local = false, bool others = false) {
    if (Mutated("chestturn")) {
        float dx = box[0] - CurBody().pos[0];
        float dz = box[2] - CurBody().pos[2];

        if (dx != 0.0f || dz != 0.0f) {
            CurBody().chara->frame->SetRotation(0.0f, atan2f(dx, dz), 0.0f);
        }
    } else {
        CurBody().pos[0] = box[0];
        CurBody().pos[2] = box[2] + kOpenFront;
        CurBody().chara->frame->SetRotation(0.0f, 0.0f, 0.0f);
        CurBody().chara->frame->SetPosition(box[0], CurBody().pos[1], box[2]);
    }

    int motion = big ? kOpenBig : kOpenSmall;

    CurBody().busy = 30;

    int frames = LoadChestMotions() ? ChestMotionFrames(motion) : 0;

    if (frames > 0) {
        PlayMotion(motion, ChestPlayFlags(2));
        CurBody().busy = std::min(kOpenTicksMax, std::max(30, frames));
    } else {
        PlayMotion(0, 0);
    }

    // coop-atlaopen: as long as retail's, then held on the item (StepOpening).
    if (!Mutated("chestquick")) {
        CurBody().busy = 1;
        CurBody().open_tick = 0;
        CurBody().open_big = big;
        CurBody().open_hold = false;
        if (!local) {
            PartnerSpecialLoad(2);
        }
    }

    if (!local || others) {
        StartOpeningFx(box, big); // coop-openercam (coop-opt7: the others' glow; its camera is never shown there)
    }
    std::fprintf(stderr, "coop: partner opening starts at box (%.1f %.1f %.1f), she stands (%.1f %.1f)\n", box[0], box[1], box[2],
                 CurBody().pos[0], CurBody().pos[2]); // coop-openpos: x-atla-open's chest spot
    sceVu0CopyVector(g_pose.box, (float *) box);
    g_pose.ticks = CurBody().open_tick >= 0 ? kOpenHold : CurBody().busy;
    g_pose.sampled = false;
    g_pose.after = 0;
}

// A chest the partner opens itself, in the world: the lid opens, the item goes to the shared
// inventory as the presentation's last step puts it there, and the item's message shows for a few
// seconds without holding anyone. Nothing of the player's is moved, posed or paused. A small chest
// gives an attachment, the map or the magic crystal; a large one a weapon. One the party has no room
// for (or a weapon its owner already has ten of) says so and stays shut.
void OpenBox(int active, int entry_no, bool big) {
    MessageBy       by(coop::BodyPlayerNo()); // coop-itemprompt: its messages are hers (coop-six6: the body's player's)
    CDngStatusData *status = (CDngStatusData *) UserStatus;
    TREASURE_BOX   &box = NowDngMap->boxes[entry_no];
    int             item_no = box.item_no;
    int             volume = 0;

    if (big) {
        if (status->CheckWeaponRot(item_no) >= 10) {
            SndSePlay(SE_CHEST_OPEN_BIG, -1, 0);
            SetSystemMes(status->CheckWeaponUser(item_no) + 0x49, 0x96, MES_POS_BOTTOM, 0, NULL, NULL);
            DngMessMan.hide_timer = 0x96;
            return;
        }

        if (item_no == ITEM_WEAPON_STEVE && PlayerAllItemCheck(ITEM_WEAPON_STEVE) != 0) {
            item_no = ITEM_WEAPON_BONE_SLINGSHOT;
        }
    } else {
        int refusal = PartnerCheckItemGet(item_no); // coop-inventory: P2's own bag, or the party's

        if (refusal != 0) {
            SndSePlay(SE_CHEST_OPEN_SMALL, -1, 0);
            SetSystemMes(refusal == 1 ? 0x48 : 0x51, 0x96, MES_POS_BOTTOM, 0, NULL, NULL);
            DngMessMan.hide_timer = 0x96;
            return;
        }

        if (item_no >= ITEM_ATTACH_START && ITEM_NAME_TBL_NEW[item_no - ITEM_ATTACH_START] == NULL) {
            item_no = ITEM_ATTACH_PERIDOT;
        }

        volume = createAttachVolume(item_no, selectMapNo);
    }

    NowDngMap->events[active].kind = DNG_EVENT_NONE;
    box.lid_angle = -30.0f;
    box.closed = 0;

    if (Mutated("chestquick")) { // coop-atlaopen: else at their frames of her opening (StepOpening)
        SndSePlay(big ? SE_CHEST_OPEN_BIG : SE_CHEST_OPEN_SMALL, -1, 0);
        ItemGetMes(item_no, volume != 0 ? volume : -1, 0x96, 0);
    }

    DngMessMan.hide_timer = 0x96;

    if (!big && (unsigned int) (item_no - ITEM_MAP) < 2U) {
        if (item_no == ITEM_MAP) {
            BtEquipMap = 1;
        } else {
            BtEquipMasuisyou = 1;
        }
    } else if (big || !PartnerGetItem(item_no, -1, false)) { // coop-inventory: a bag item into P2's own bag
        status->GetItem(item_no, volume);
    }

    StartOpening(box.pos, big);
    CurBody().open_box = entry_no;
    CurBody().open_item = item_no;
    CurBody().open_volume = volume;
    LoadOpeningItem(box.pos, big, item_no);
    std::printf("coop: partner opens %s box %d: item %d x%d\n", big ? "large" : "small", entry_no, item_no, volume);
}

// coop-openercam: her Atla's presentation on her screen (Jep's 2026-10-27 playtest: "there is no opening animation for other
// characters, but ... still do the cinematic view and use the Atla moving animation on her screen even if her character stays
// stationary"). Retail's (BtAtraGetShort_Loop) plays the Atla effect (dun/effect/saget.chr) on the ball, its motion driving
// the camera (SetMotionCamera), until the effect's frame 129.5. Her copy of that effect: loaded, put on the ball and stepped
// on both copies alike while she stands still; drawn, and its camera shown, on her copy alone. Its own texture block (0x3E),
// so his presentation's (0x1C) is never touched. Heap memory, outside the snapshot's state set.
struct AtlaFx {
    u_int         *pack = nullptr;
    u_char        *model = nullptr;
    CDataAlloc2<1> arena;
    CCharacter    *chara = nullptr;
    int            ticks = 0; // ticks played, 0 when none
    bool           failed = false;
    float          lit = 0.0f; // the light's rate it was last drawn with on this copy (the test's line), 0 none
    bool           naming = false; // coop-closetitem: the effect over, her name's box up until her own press ends it
    int            board = 0;      // coop-atlacross: retail's message board rate (atraGetMsgBordRate), 4 a tick to 128
    int            fading = 0;      // coop-atlacross: ticks left of retail's fade after her press (steps 3-5), 0 none
    bool           entered = false; // coop-atlasync: the effect's pictures in this copy's texture table (gone after an apply)
    int            pictures = 0;        // coop-atlalight: how many it entered into its block ...
    char           picture[32] = {};    // ... and the first one's name, to tell they are still its own (AtlaOwnsBlock)
    int            said = -1;           // coop-atlalight: the drawn line's last word (-1 none yet this presentation)
    int            opener = 0;          // coop-pt1111b: whose Atla it plays on this copy (1 up; 0 none or her old path's)
    int            drawn = 0;           // coop-pt1111b: frames it was drawn this presentation (the end line)
    int            slot = -1;           // coop-atlathree: its opener's body slot (-1: the game's player's, no body)
};

constexpr int   kAtlaPackBytes = 1024 * 1024;
constexpr int   kAtlaQuads = 0x20000;
// coop-atlalight (Jep's 2026-11-04 pack 8 playtest: "the light effect coming out of the Atla looked badly distorted" as P2 took
// one while P1 fought): the effect's block was 0x3A, inside the game's item model cache (CMainItemModel::SetCashModel puts its
// slot N's pictures in block 0x38 + N, six slots: 0x38-0x3D), so player 1's third quick slot item (slot 2, loaded at every
// floor start and again as his menu closes) took the block's pictures away and put its own in, and the effect drew with an
// item's picture. Now 0x3E, which nothing on a floor uses (the lobby's sixth model's, in the title). DC_COOP_MUTATE=atlablock
// (twin): 0x3A, as before.
int AtlaBlock() {
    static const bool before = Mutated("atlablock");

    return before ? 0x3A : 0x3E;
}
constexpr int   kAtlaTicksMax = 400;
constexpr float kAtlaEnd = 129.5f; // BtAtraGetShort_Loop's step 1 ends there
constexpr int   kAtlaNameMes = 40; // AtraGetMes's system message
constexpr int   kAtlaNameTicks = 0x28; // coop-atlacross: retail's count for it (BtAtraGetShort_Loop step 1)
constexpr int   kAtlaFadeTicks = 17;   // coop-atlacross: its fade after the opener's press (steps 3-5: 128 / 8 + 1)
constexpr float kAtlaFront = 9.4f; // coop-openpos: where retail's Atla pose stands the body, in front of the ball (TakeAtla)

AtlaFx *g_atla = nullptr;
COOP_LOCAL(g_atla, "this copy's Atla presentation (heap effects and models: presentation)");
// coop-actorswap: the way she faces through her Atla, and the effect's turn toward her (radians about y), set by TakeAtla.
// coop-six6 (B4: Atlas per player): every field of the partner's Atla pose below is one record per body slot (g_atla_poses, by slot;
// AtlaOf(): the body in scope's), so players 3-6 take Atlas in their own bodies as player 2 does. Outside any scope the partner slot's,
// as these were. In the state set by name (coop::*::g_atla_*), as they were.
struct AtlaPose {
    float face = -PI;
    float end = -PI; // the way she faces as it ends (retail turns the player round: CharaMain.SetRotation(0, -PI, 0))
    float turn = 0.0f;
    float slide_from[2] = {};
    float slide_to[2] = {};
    int   slide = 0;     // ticks of the slide left
    int   name = -1;     // coop-joinfix: her Atla's id, its name still to show at the presentation's end; -1 none
    bool  pose = false;  // coop-atlaswap
    float pose_ball[2] = {};
    bool  carry_on = false; // coop-atlacam
    float carry[2] = {};
};
AtlaPose g_atla_poses[kMaxPlayers];
COOP_SHARED(g_atla_poses);

AtlaPose &AtlaOf() {
    return g_atla_poses[CurSlot()];
}
// coop-actorswap (Jep, 2026-10-31: "I don't want her to just jump on P1's screen, but I want the cinematic to look proper too"):
// closer to the ball than retail's pose stands Toan (kAtlaFront), she backs straight away from it to that distance over
// kAtlaSlideTicks of her presentation (a short step back on his screen, not a jump); from farther out she does not move.
constexpr int kAtlaSlideTicks = 10;
// coop-atlaswap: the partner's Atla played with retail's own pose (Toan's 0x2E, then 0x2F), its frame on the ball (TakeAtla)
// coop-atlacam (the developer's v0.2 rc4 playtest: "the camera for the Atla cutscene for Xiao is way off on starting and ending
// position"): her stance's grab carries her body out in front of her frame (Xiao's root key 9.1 on her +z through the grab and
// the hold), so with her frame where she pressed (9.4 to 13 out) her body stood 18.5 to 22 out, and retail's camera, which the
// effect carries and which is made for Toan's body 9.4 out on its +z, began beside or past her and ended framing the ball with
// her far off. A posed member's body now stands where retail's pose stands Toan's (kAtlaFront out on her bearing): her frame is
// that place less the grab's carry (read from her pose pack's own keys, so every member's), and as it ends her frame goes to
// where her body stood, so the hand-back starts from what the screen showed. The partner's: CurBody().pos is that place, her
// frame the carry back from it while she is posed (PartnerFramePlace). DC_COOP_MUTATE=atlacarry_off (twin): her frame where
// she pressed (closer: the step back to 9.4), the carry on top, as before.

// The grab's carry in a body's own axes (x across, z forward): its skeleton's root at the grab's first frame less at the idle's
// (motion 0), from the TRANSLATION keys of the root frame. False (no carry) when the body has no such motion or root.
bool GrabCarry(CCharacter *chara, float *carry) {
    carry[0] = carry[1] = 0.0f;
    if (chara == nullptr || chara->frame == nullptr || chara->frame->child == nullptr) {
        return false;
    }

    const int root = (int) ((CFrameVu1 *) chara->frame->child - (CFrameVu1 *) chara->frame);
    auto      root_at = [&](int motion, float *xz) {
        int             index = -1;
        tagMOTION_TYPE *type = chara->GetMotionParam(motion, &index, nullptr, nullptr, nullptr);

        if (type == nullptr || index < 0) {
            return false;
        }
        const u_int at = (u_int) type->motion_info[index].start;

        xz[0] = xz[1] = 0.0f; // (no key for the root: it stays on the frame)
        for (Mot_List *l = type->proc_list; l != nullptr; l = l->next) {
            if (l->type != MOTION_KEY_TRANSLATION || (int) l->frame != root || l->key_count == 0) {
                continue;
            }
            u_int k = 0;

            while (k + 1 < l->key_count && l->keys[k + 1].frame <= at) {
                k++;
            }
            xz[0] = l->keys[k].value[0];
            xz[1] = l->keys[k].value[2];
            break;
        }
        return true;
    };
    float grab[2];
    float idle[2];

    if (root <= 0 || !root_at(kAtlaGrab, grab) || !root_at(0, idle)) {
        return false;
    }
    carry[0] = grab[0] - idle[0];
    carry[1] = grab[1] - idle[1];
    return true;
}

// That carry turned into the world's axes for a body facing face (radians about y; its +z is (sin, cos)).
void CarryInWorld(const float *carry, float face, float *world) {
    world[0] = carry[0] * cosf(face) + carry[1] * sinf(face);
    world[1] = -carry[0] * sinf(face) + carry[1] * cosf(face);
}
constexpr int kAtlaPose = 0x2E;    // BtAtraGetShort_Loop's pose for Toan (his pack, c01d_ex00.chr)
constexpr int kAtlaPoseEnd = 0x2F; // ... and the one from the effect's end (frame 129.5)
constexpr int kAtlaEndTick = 130;   // coop-opt7: its tick as it was counted (the twin atla_tick_clock's; the effect is there at 81.6)
// coop-xiaoatla (Jep's v0.4 split playtest 12-10: "the animation timing for when xiao touches the atla and the atla effects might be
// misaligned"): retail's Atla effect (saget.chr, its info.cfg KEY 30, 130, 0.4) and Toan's pose (c01d_ex00.chr's 0x2E: 30 to 130 at
// 0.4) are one clip made together: his hand is held out on the ball through the effect's chime (BtAtraGetShort_Loop step 1, frame 53,
// 57.5 ticks in) and his end pose comes at its frame 129.5 (249 ticks in). Retail lets Toan alone take an Atla (DunMoveChara:
// NotGetAtraMes for the others); a member's stand-in is her big chest's grab (0x2C: 10 to 80 at 0.5), which was played from the press
// as it is: her reach is at its top 22 to 38 ticks in (Xiao: frame 28, 36 ticks) and her hands are down again when the chime sounds.
// The partner's Toan took his end pose at tick 130 (the effect at 81.6, his hands still rising). Both now go by the effect's clock as
// the world counts it (every copy alike: the frame the others' effect stands at that tick): her grab holds at her reach's top until
// the chime, then goes on; Toan's end pose from his pose's frame 129 (retail's PAL rule, as the game's player's). Every member, players
// 1-6 (the game's player's own Atla too, PlayerAtlaStep). DC_COOP_MUTATE=atla_tick_clock (twin): as before.
constexpr float kAtlaFxStart = 30.0f;
constexpr float kAtlaFxSpeed = 0.4f;
constexpr float kAtlaChime = 53.0f;
// Each member's grab's top of reach: the frame its hands' and held item's highest point is highest (debug\scratch\xiaoatla\peaks.py
// on the disc's dun\mainchara\c??_ex00.chr, motion 0x2C). By member (Toan's is the twin atlaswap_toangrab's).
constexpr float kAtlaTouch[6] = {21.0f, 28.0f, 26.0f, 27.0f, 29.0f, 22.0f};

// The effect's frame at a tick of the presentation (1 the press's), the world's count of it.
float AtlaFxFrame(int ticks) {
    return kAtlaFxStart + kAtlaFxSpeed * (float) (ticks - 1);
}

// A body's grab (chara, and weapon when one plays its motion with it: the game's player's Xiao) held at member's top of reach while the
// effect (fx, its frame) is short of the chime, let go on the tick it gets there.
void AtlaGrabToChime(CCharacter *chara, CCharacter *weapon, int member, float fx) {
    if (Mutated("atla_tick_clock") || chara == nullptr || chara->motion_no != kAtlaGrab || member < 0 || member >= 6) {
        return;
    }
    int             index = -1;
    tagMOTION_TYPE *type = chara->GetMotionParam(kAtlaGrab, &index, nullptr, nullptr, nullptr);

    if (type == nullptr || index < 0) {
        return;
    }
    const bool hold = fx < kAtlaChime && type->state.time >= kAtlaTouch[member];
    const bool go = fx >= kAtlaChime && fx - kAtlaFxSpeed < kAtlaChime; // (that tick alone: a hold another rule set stays its)

    for (CCharacter *c : {chara, weapon}) {
        if (c != nullptr && hold) {
            c->motion_flags |= 1;
        } else if (c != nullptr && go) {
            c->motion_flags &= ~1;
        }
    }
    if (go) {
        std::fprintf(stderr, "coop-xiaoatla: member %d's grab goes on from frame %.1f at the effect's chime (frame %.1f)\n", member,
                     type->state.time, fx);
    }
}

// coop-atlalight: how many pictures the texture table holds in the effect's block, and the first one's name. (Its name, not its
// pixels: another block's load compacts the staging buffer, CleanUpBuffer, and moves them.)
int AtlaBlockPictures(const char **first) {
    int count = 0;

    for (const CTexture &texture : TexManager.textures) {
        if (texture.block != AtlaBlock()) {
            continue;
        }
        if (count++ == 0 && first != nullptr) {
            *first = texture.name;
        }
    }

    return count;
}

// coop-atlalight: the block still holds the pictures the effect entered (not gone with a floor's start, nor another's).
bool AtlaOwnsBlock() {
    const char *first = nullptr;

    return g_atla != nullptr && g_atla->pictures > 0 && AtlaBlockPictures(&first) == g_atla->pictures && first != nullptr &&
           std::strncmp(first, g_atla->picture, sizeof g_atla->picture) == 0;
}

bool LoadAtlaFx() {
    if (g_atla == nullptr) {
        g_atla = new AtlaFx();
    }

    if (g_atla->failed) {
        return false;
    }

    // coop-atlalight: entered once, its pictures can still have gone without an apply: a floor's start (a new floor, a zone
    // reset, a resync's load) makes the whole texture table again (TexManager.Initialize) and loads the quick slots' items, and
    // the pack 8 log's second Atla played after two such loads with nothing entered (her effect drew with whatever the block
    // held). They are checked, and entered again when they are not its own. DC_COOP_MUTATE=atla_owned_off (twin): not checked,
    // as before.
    if (g_atla->entered) {
        if (AtlaOwnsBlock() || Mutated("atla_owned_off")) {
            return true;
        }
        std::printf("coop: partner Atla effect's pictures gone from block 0x%x (%d there): entered again\n", AtlaBlock(), AtlaBlockPictures(nullptr));
        g_atla->entered = false;
    }

    // coop-atlasync: loaded before, its pictures gone (AtlaOwnsBlock above): entered again, as the partner's
    // load does (coop_party.cpp Load), into the same buffers.
    const bool again = g_atla->chara != nullptr;

    if (!again) {
        g_atla->pack = reinterpret_cast<u_int *>(new (std::align_val_t{64}) u_char[kAtlaPackBytes]);
        g_atla->model = new (std::align_val_t{64}) u_char[static_cast<size_t>(kAtlaQuads) * 16];
    }

    int size = 0;

    if (LoadFile((char *) "dun/effect/saget.chr", g_atla->pack, &size) == 0 || size <= 0 || size > kAtlaPackBytes) {
        std::fprintf(stderr, "coop: cannot load dun/effect/saget.chr for her Atla\n");
        g_atla->failed = true;
        return false;
    }

    g_atla->arena.base = g_atla->model;
    g_atla->arena.buffer = g_atla->model;
    g_atla->arena.used = 0;
    g_atla->arena.limit = kAtlaQuads;
    if (again) {
        TexManager.DeleteTextureBlock(AtlaBlock());
        TexManager.CleanUpTextureList();
        g_atla->chara->Initialize();
    } else {
        g_atla->chara = new CCharacter();
    }
    g_atla->chara->LoadPackData2(g_atla->pack, (char *) "info.cfg", &g_atla->arena, AtlaBlock(), &g_atla->arena, 0);
    g_atla->entered = true;
    const char *first = nullptr;

    g_atla->pictures = AtlaBlockPictures(&first);
    std::snprintf(g_atla->picture, sizeof g_atla->picture, "%s", first != nullptr ? first : "");
    std::printf("coop: partner Atla effect %s, %d quadwords\n", again ? "entered again" : "loaded", g_atla->arena.used);
    return true;
}

// Her Atla's name (AtlaOf().name), as retail's presentation shows it at its end.
void ShowAtlaName() {
    if (AtlaOf().name < 0) {
        return;
    }
    {
        MessageBy by(2); // coop-itemprompt: on her screen only
        // coop-atlacross: retail's own count (BtAtraGetShort_Loop step 1: AtraGetMes(..., 0x28)); DC_COOP_MUTATE=atlaname_hang
        // (twin): 0x96, the presentation's end left to the message's own wait, as coop-closetitem had it.
        AtraGetMes(selectMapNo, AtlaOf().name, Mutated("atlaname_hang") ? 0x96 : kAtlaNameTicks);
    }

    // coop-closetitem (Jep, 2026-10-31: "for xiao it should wait for x", the X that ends the presentation): the name stays up
    // until her own press ends the presentation, as retail's does for its opener (StepAtlaFx), and his presses never take it.
    // (coop-itemprompt had it go in its time instead, when the wait read player 1's pad.) DC_COOP_MUTATE=atlaname_timeout
    // (twin): it goes in its time, nothing held.
    if (Mutated("atlaname_timeout")) {
        SystemMesInputKey = 0;
    }

    DngMessMan.hide_timer = 0x96;
    std::printf("coop: partner's Atla name shown (id %d) at effect frame %.1f\n", AtlaOf().name,
                g_atla != nullptr && g_atla->chara != nullptr ? g_atla->chara->motion_type.state.time : -1.0f);
    AtlaOf().name = -1;
}

// Her pose as her Atla starts (every copy): Toan's retail pose, her chest set's standing grab, or idle.
void AtlaPoseStart() {
    // coop-actorswap (Jep, 2026-10-30: "play the animation ... when they're getting an item and they're grabbing it in the air,
    // usually when opening a chest ... not an animation where she kneels first"): retail's Atla pose (0x2E/0x2F) is in Toan's
    // pack alone, so she stood idle; she plays her own chest set's standing grab instead (kAtlaGrab), from its first frame.
    // DC_COOP_MUTATE=atlagrab: idle, as before (twin).
    if (AtlaOf().pose) { // coop-atlaswap: Toan's own, as retail's
        PlayMotion(kAtlaPose, ChestPlayFlags(2));
    } else if (!Mutated("atlagrab") && LoadChestMotions() && ChestMotionFrames(kAtlaGrab) > 0) {
        PlayMotion(kAtlaGrab, ChestPlayFlags(2));
    } else {
        PlayMotion(0, 0);
    }
}

// As BtAtraGetShort_Loop's step 1: the effect on the ball, its motion from the start.
// coop-opt7 (others): her own presentation is her copy's engine; the other copies draw its effect alone (no chime or pose: her
// pose is the world's, AtlaPoseStart). coop-opt7 step 4: no copy gives it a camera any more (coop-atlaopen's camera and zoom on
// her copy, coop-openercam: her copy shows retail's own; unlinked, the one screen is player 1's, which never took it).
// The effect itself, in the ball's place turned by turn: what every copy draws (R3 S11, Jep 11-28: apart from StartAtlaFx's presentation, which
// is the body in scope's, so another player's effect started on the others' copies (OthersAtlaFxStart) reads no body). False: none to draw.
static bool PlaceAtlaFx(const float *ball, float turn) {
    // (x-dungeon-p2 p2atla's camtwin, DC_COOP_MUTATE=atlacam, takes hers just before his: plain, so the twin's frames of his
    // presentation are not her own Atla's.)
    if (Mutated("atlacam") || !LoadAtlaFx()) {
        return false;
    }

    sceVu0FVECTOR at = {ball[0], ball[1], ball[2], 1.0f};

    g_atla->chara->SetPosition(at);
    g_atla->chara->SetRotation(0.0f, turn, 0.0f);
    g_atla->chara->SetMotion(0, 6);
    // (coop-atlaopen: the effect's motion carries a camera's zoom, MOTION_KEY_CAMERA_FOV, which sets the game's one projection:
    // with no camera it never moves anyone's view)
    g_atla->chara->SetMotionCamera(nullptr);
    g_atla->ticks = 1;
    g_atla->naming = false; // coop-closetitem
    g_atla->said = -1;      // coop-atlalight
    g_atla->opener = 0;     // coop-pt1111b (the others' start says whose)
    g_atla->drawn = 0;
    g_atla->slot = -1;
    return true;
}

// The body in scope's Atla: its effect (turned as its stance set, AtlaOf), then, on its own copy, its chime and pose (others: the effect alone).
void StartAtlaFx(const float *ball, bool others = false) {
    if (!PlaceAtlaFx(ball, AtlaOf().turn)) {
        return;
    }
    g_atla->slot = CurSlot();
    if (others) {
        std::printf("coop: partner Atla effect drawn on this copy (her presentation is her copy's)\n");
        return;
    }
    PartnerSpecialLoad(1); // coop-atlaopen: her Atla's chime
    AtlaPoseStart();
    std::printf("coop: partner Atla presentation starts at (%.1f %.1f %.1f), she stands (%.1f %.1f) facing %.3f, effect turned %.3f, steps to (%.1f %.1f)\n",
                ball[0], ball[1], ball[2], CurBody().pos[0], CurBody().pos[2], AtlaOf().face, AtlaOf().turn,
                AtlaOf().slide > 0 ? AtlaOf().slide_to[0] : CurBody().pos[0], AtlaOf().slide > 0 ? AtlaOf().slide_to[1] : CurBody().pos[2]);
}

// coop-atlathree: whether the Atla effect playing on this copy is the body in scope's own. Every joiner's body steps and draws here, and "the
// opener is player 2" was true in player 3's step too: its body stood still through player 2's Atla, stepped the effect a second time a tick
// and was turned round as it ended, on every copy but player 2's (its engine runs there): OUT OF SYNC.
// DC_COOP_MUTATE=atla_fx_player_two (twin): player 2's effect every body's, as before.
bool AtlaFxIsBodys() {
    return Mutated("atla_fx_player_two") ? g_atla->opener == 0 || g_atla->opener == 2 : g_atla->slot == CurSlot();
}

// Each tick of it: the effect's next frame; true while it plays (its opener stands still).
bool StepAtlaFx() {
    // (coop-pt1111b: its opener's alone; another's effect drawn on this copy holds nobody: OthersAtlaFxStep steps it)
    if (g_atla == nullptr || g_atla->ticks == 0 || !AtlaFxIsBodys()) {
        return false;
    }

    if (g_atla->naming) {
        // coop-atlacross (the actor swap thread, 2026-10-31: x-atla-open's Cross 60 ticks after her name ended nothing): the
        // effect over, retail's presentation fades its message board in (step 2: 4 a tick to 128, 32 ticks), then waits for its
        // opener's Circle or Cross (step 3: GamePad.Down(PAD_CIRCLE | PAD_CROSS)) and clears the name as it ends (step 5,
        // ClearSystemMes). Hers did the same only through the name's own wait: Cross alone, and only once its 0x96 count ran
        // down, so a press in its first 2.5 s did nothing. Now her own press on the agreed pads (NetplayPlayerPressed), as
        // retail's steps. The link gone, it ends.
        // DC_COOP_MUTATE=atlaname_hang (twin): held until the name's own wait lets it go, as before.
        const bool hang = Mutated("atlaname_hang");
        const bool name_up = SystemMesNo == kAtlaNameMes && SystemMesInputKey != 0;

        // coop-atlaswap (Jep's 2026-11-02 playtest: "the cutscene has a weird zoom at the end"): retail steps its effect every tick
        // while atraGetStatus is set (motiondrive.cpp), its name's steps 2-4 too, so the effect's camera keys put its close-up and
        // its field of view (376.9) back each tick. Hers stopped at the effect's end, and the name's 3D icon (item_icon3d.cpp,
        // MenuWorldTrans) left the game's projection at 800, which then stood on her close-up camera: her screen zoomed in on it
        // until her press (x-opener-view -Swap: projection 800 from the effect's end, retail's 376.9 to its fade).
        g_atla->chara->Step();
        AtlaFlyToOpener(g_atla->chara, ActorNumber(1)); // coop-atlafly

        if (!hang && g_atla->board < 128) {
            g_atla->board += 4;
            return true;
        }
        // (her press is the presentation's: retail's fade out and in after it (steps 3-5: 8 a tick to 128, then its last step)
        // holds the opener kAtlaFadeTicks more, so the press, and its release, never reach her walk, where Circle locks on and
        // turns her as it is let go)
        if (!hang && g_atla->fading == 0) {
            if (NetplayLinkUp() && !NetplayPlayerPressed(coop::PlayerFromWire(g_atla->opener), kInputCross | kInputCircle)) { // (its opener's own press)
                return true;
            }
            g_atla->fading = kAtlaFadeTicks;
            if (name_up) {
                ClearSystemMes();
            }
            return true;
        }
        if (!hang && --g_atla->fading > 0 && NetplayLinkUp()) {
            return true;
        }
        if (hang && NetplayLinkUp() && name_up) {
            return true;
        }
        g_atla->naming = false;
        g_atla->fading = 0;
        std::fprintf(stderr, "coop: partner's Atla presentation over at link tick %lld: her name's box gone\n", (long long) NetplayLinkTick());
    } else {
        float was = g_atla->chara->motion_type.state.time;

        g_atla->chara->Step();
        AtlaFlyToOpener(g_atla->chara, ActorNumber(1)); // coop-atlafly (her own, the partner's body)

        if (AtlaOf().slide > 0) { // coop-actorswap: her step back to retail's distance
            const float t = (float) (kAtlaSlideTicks - --AtlaOf().slide) / (float) kAtlaSlideTicks;

            CurBody().pos[0] = AtlaOf().slide_from[0] + (AtlaOf().slide_to[0] - AtlaOf().slide_from[0]) * t;
            CurBody().pos[2] = AtlaOf().slide_from[1] + (AtlaOf().slide_to[1] - AtlaOf().slide_from[1]) * t;
            CurBody().chara->frame->SetPosition(CurBody().pos[0], CurBody().pos[1], CurBody().pos[2]);
            if (AtlaOf().slide == 0) {
                std::fprintf(stderr, "coop: partner stepped back to (%.1f %.1f) for her Atla\n", CurBody().pos[0], CurBody().pos[2]);
            }
        }

        // coop-actorswap (DC_COOP_DEBUG): where the effect's light and camera stand against her and the ball, mid-presentation.
        if (g_atla->ticks == 136 && CoopDebug()) {
            CFrame       *lamp = g_atla->chara->frame != nullptr ? g_atla->chara->frame->SearchFrame((char *) "light01") : nullptr;
            sceVu0FVECTOR up = {0.0f, 0.0f, 0.0f, 1.0f};
            sceVu0FVECTOR world = {0.0f, 0.0f, 0.0f, 1.0f};

            if (lamp != nullptr) {
                up[0] = lamp->local[3][0];
                up[1] = lamp->local[3][1];
                up[2] = lamp->local[3][2];
                lamp->GetWorldPosition(world, up);
            }
            std::fprintf(stderr, "coop-debug: atla geometry: effect at (%.1f %.1f) turned %.3f; light (%.1f %.1f); her (%.1f %.1f) facing %.3f\n",
                         g_atla->chara->pos[0], g_atla->chara->pos[2], AtlaOf().turn, world[0], world[2], CurBody().pos[0], CurBody().pos[2], AtlaOf().face);
        }

        // coop-actorswap: where her grab stands a few ticks in (r-chest-motion reads it).
        if (g_atla->ticks == 6) {
            float now = 0.0f;
            int   start = 0, end = 0;

            if (CurBody().motion == kAtlaGrab && ChestMotionAt(kAtlaGrab, &now, &start, &end)) {
                std::fprintf(stderr, "coop: partner Atla grab motion %d at frame %.1f, 6 ticks in (frames %d to %d)\n", kAtlaGrab, now, start, end);
            } else {
                std::fprintf(stderr, "coop: partner Atla grab none: motion %d, 6 ticks in\n", CurBody().motion);
            }
        }

        // coop-atlaopen: its chime (special set 1's sound 1) as the effect passes frame 53, as BtAtraGetShort_Loop plays it.
        if (was < 53.0f && g_atla->chara->motion_type.state.time >= 53.0f) {
            PartnerSpecialSound(1, 1);
        }

        if (g_atla->chara->motion_type.state.time < kAtlaEnd && ++g_atla->ticks <= kAtlaTicksMax) {
            return true;
        }

        std::fprintf(stderr, "coop: partner Atla presentation ends after %d ticks (effect frame %.1f)\n", g_atla->ticks,
                    g_atla->chara->motion_type.state.time);
        ShowAtlaName(); // coop-joinfix (before the ticks go: its line says the effect frame it ended at)

        if (AtlaOf().pose) { // coop-atlaswap: Toan's pose from the effect's end, as retail's step 1 sets it (motion_no 0x2F)
            PlayMotion(kAtlaPoseEnd, ChestPlayFlags(0));
        }

        if (SystemMesNo == kAtlaNameMes && SystemMesInputKey != 0) {
            g_atla->naming = true; // coop-closetitem: held till her press ends it
            g_atla->board = 0;
            g_atla->fading = 0;
            return true;
        }
    }

    g_atla->ticks = 0;

    if (CurBody().motion == kAtlaGrab || AtlaOf().pose) { // coop-actorswap: her grab ends with the presentation (Toan's pose too)
        PlayMotion(0, 0);
    }
    AtlaOf().pose = false; // coop-atlaswap: her frame back on her place (PartnerFramePlace), where the pose stood her body

    // coop-atlaopen: as retail's presentation ends, she turns round (CharaMain.SetRotation(0, -PI, 0)); coop-actorswap: round
    // from the way the effect was turned to her, so toward the ball (AtlaOf().end).
    CurBody().chara->frame->SetRotation(0.0f, AtlaOf().end, 0.0f);
    CurBody().heading[0] = sinf(AtlaOf().end);
    CurBody().heading[1] = 0.0f;
    CurBody().heading[2] = cosf(AtlaOf().end);

    return false;
}

// coop-atlaopen: retail lights the opener from its Atla through the presentation (Draw_MainUnit, while atraGetStatus): a
// point light at the effect's "light01" frame, brightening as the effect rises (atraGetStatusRate, 2 a tick to 256). Her
// body is drawn in it on the copy that shows her Atla. False when there is none to draw her in.
// DC_COOP_MUTATE=atlalight: none, as before.
bool AtlaLight(const float *stood, sceVu0FMATRIX light, sceVu0FMATRIX colour) {
    if (g_atla != nullptr) {
        g_atla->lit = 0.0f;
    }

    // (coop-pt1111b: her body lit by her own Atla's effect alone, not another opener's drawn on this copy)
    if (g_atla == nullptr || g_atla->ticks == 0 || !AtlaFxIsBodys() || (!DrawsPartnerPresentation() && Mutated("atlafx_hers")) ||
        Mutated("atlalight")) {
        return false;
    }

    CFrame *lamp = g_atla->chara->frame != nullptr ? g_atla->chara->frame->SearchFrame((char *) "light01") : nullptr;

    if (lamp == nullptr) {
        return false;
    }

    sceVu0FVECTOR up = {lamp->local[3][0], lamp->local[3][1], lamp->local[3][2], 1.0f};
    sceVu0FVECTOR world;
    sceVu0FVECTOR towards;

    lamp->GetWorldPosition(world, up);
    towards[0] = world[0] - stood[0];
    towards[1] = world[1] - stood[1] - 12.0f;
    towards[2] = world[2] - stood[2];
    towards[3] = 0.0f;

    float dist = sqrtf(towards[0] * towards[0] + towards[1] * towards[1] + towards[2] * towards[2]);
    float power = 5.0f * (100.0f / (std::max(dist, 10.0f) * std::max(dist, 10.0f)));
    float rate = std::min(256.0f, 2.0f * (float) g_atla->ticks);

    sceVu0Normalize(towards, towards);
    light[0][3] = towards[0] * power;
    light[1][3] = towards[1] * power;
    light[2][3] = towards[2] * power;
    light[3][3] = 0.0f;
    colour[3][0] = 0.8359375f * rate;
    colour[3][1] = 0.9765625f * rate;
    colour[3][2] = 0.66015625f * rate;
    colour[3][3] = 0.5f * rate;
    g_atla->lit = rate;
    return true;
}

// coop-actorswap: the stance of a member with no Atla pose of her own, from where she stood at the ball (Jep's 2026-10-30/31
// rules, TakeAtla below): the effect turned to her (turn), she facing that way (face) and round to the ball as it ends (end);
// closer than retail's kAtlaFront, a step straight back to it (slides, to). coop-atlaswap: shared by her partner's Atla and the
// game's player's own (PlayerAtlaStance).
struct AtlaStance {
    float turn = 0.0f;
    float face = -PI;
    float end = -PI;
    bool  slides = false;
    float to[2] = {};
};

AtlaStance StanceAt(const float *ball, const float *stood) {
    AtlaStance stance;
    float      dx = stood[0] - ball[0];
    float      dz = stood[2] - ball[2];
    float      d = sqrtf(dx * dx + dz * dz);

    if (d < 0.01f) { // on the ball itself: retail's front (+z)
        dx = 0.0f;
        dz = 1.0f;
        d = 0.0f;
    }

    const float unit = d > 0.0f ? d : 1.0f;

    stance.turn = atan2f(dx, dz);
    stance.face = Mutated("atlafaceball") ? atan2f(-dx, -dz) : stance.turn; // (twin: toward the ball, as before)
    stance.end = atan2f(-dx, -dz);
    stance.slides = d < kAtlaFront && !Mutated("atlastay");
    stance.to[0] = ball[0] + dx / unit * kAtlaFront;
    stance.to[1] = ball[2] + dz / unit * kAtlaFront;
    return stance;
}

// coop-atlaswap: the game's player's own Atla under her stance (PlayerAtlaStance): its end turn and its step back. In the state
// set (g_atla_*), as hers.
bool  g_atla_player = false;
COOP_SHARED(g_atla_player);
float g_atla_player_end = -PI;
COOP_SHARED(g_atla_player_end);
int   g_atla_player_slide = 0;
COOP_SHARED(g_atla_player_slide);
float g_atla_player_from[2] = {};
COOP_SHARED(g_atla_player_from);
float g_atla_player_to[2] = {};
COOP_SHARED(g_atla_player_to);
// coop-atlaswap: the member whose pose pack the player's Atla Init loaded (PlayerAtlaPack), -1 none asked
int   g_atla_player_pack = -1;
COOP_SHARED(g_atla_player_pack);
// coop-atlahold: her grab's frame at the last tick, and whether it has been seen under way (not the motion before it)
float g_atla_player_time = 0.0f;
COOP_SHARED(g_atla_player_time);
bool  g_atla_player_seen = false;
COOP_SHARED(g_atla_player_seen);
// coop-atlacam: where her body stands through it (retail's place for Toan's), her frame put there as it ends; false: twin/none
bool  g_atla_player_carried = false;
COOP_SHARED(g_atla_player_carried);
float g_atla_player_body[2] = {};
COOP_SHARED(g_atla_player_body);

#include "coop/coop_interact_presentation.ipp" // (Atlas, the key presentation, a presentation's drawing and step)
#include "coop/coop_interact_pickup.ipp" // (pickups, Interact and the pickers)
#include "coop/coop_interact_doors.ipp" // (the door scripts' ext table and messages)
#include "coop/coop_interact_backhalf.ipp" // (the back half (ura), character spots, the bone door)
#include "coop/coop_interact_keypick.ipp" // (the key picker, the gates and their tests)
#include "coop/coop_interact_marks.ipp" // (the key picker drawn, the partner and revive marks)
}
} // namespace coop
