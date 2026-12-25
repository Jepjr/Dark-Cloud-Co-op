#include "coop/coop_interact.hpp" // coop-xiaogap2: SpotJumpHudY
#include "coop/game_ns.hpp"
#include "coop/coop_opener.hpp" // coop-opt7
#include "coop/coop_fullmenu.hpp"
#include "coop/coop_perf.hpp" // coop-firstopen
#include "coop/coop_combat.hpp" // coop-downmenu: PlayerDown, DownPlayerLeaves
#include "coop/coop_deathmenu.hpp" // coop-downrevive: DeathMenuOn
#include "coop/coop_scriptmenu.hpp" // coop-scriptmenus
#include "coop/coop_storage.hpp"    // coop-small2
#include "coop/coop_writeguard.hpp" // coop-guard
#include "coop/coop_townmenu.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "battlemenu.hpp"
#include "btitem.hpp" // coop-menuleak: the item select beside the menu
#include "coop/coop_worlds.hpp" // coop-dungeonp2: CoopWorldsExitBy
#include "btactstatus.hpp"
#include "dun/gameloop.hpp"
#include "app/gameloop.hpp" // coop-triflake: the twin's stop (GameRequestStop)
#include "camerafollow.hpp"
#include "gamepad.hpp"
#include "gamepad.hpp"
#include "gfx/gfx.hpp"

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp" // coop-localmenu: the in-menu bits
#include "coop/coop_camera.hpp" // coop-localmenu: DrawRng
#include "coop/coop_audio.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_inventory.hpp" // coop-bagsendlocal: InventoryApplyGive
#include "coop/coop_menu.hpp"
#include "coop/coop_pause.hpp"
#include "coop/coop_party.hpp"
#include "coop/coop_player.hpp" // coop-menuresident: ResidentPlayer, DownOf
#include "coop/coop_roles.hpp"  // coop-scopecrash2: the hand-over's test poke (COOP_ROLE_MOVER)
#include "itemdata.hpp" // coop-localmenu: the equip hook's Baselard
#include "coop/coop_prompt.hpp"
#include "coop/coop_wheel.hpp" // coop-wheelcrash
#include "coop/snapshot_state.hpp" // coop-offthread: SnapshotStateHolds
#include "savedata.hpp" // coop-stage4: the town's party status
#include "editloop.hpp" // coop-pt1109a: EditSave
#include "userstatus.hpp"
#include "mglib.hpp"
#include "camera.hpp"  // coop-stabfix2: MenuCamera
#include "menuetc.hpp" // coop-stabfix2: MenuCamera
#include "rect.hpp"
#include "snd.hpp"
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp" // coop-localmenu 3c: the menu's writes as commands
#include "coop/coop_georama.hpp" // coop-stage4: her parts menu close command
#include "coop/coop_town.hpp"    // coop-p1parts: her town member (ApplyPoke)

#include <cstring>
#include <optional>
#include <vector>

#include "clsmes.hpp"
#include "dataread.hpp"
#include "memcard.hpp"
#include "memorycardaccess.hpp"
#include "menu_save.hpp"
#include "platform/paths.hpp"   // coop-savelocal: the save folder for the log
#include "save/save_slots.hpp" // coop-savelocal: the save folder for the log
#include "menu_draw.hpp"
#include "menu_misc.hpp"
#include "menu_save.hpp" // coop-menuleak: InitEventItemSelect, EventItemSelectLoop
#include "menuiconautoget.hpp"
#include "menuitemstep.hpp"
#include "texture.hpp"
#include "weaponlevelup.hpp"
#include "platform/arena.hpp"
#include "coop/coop_members.hpp" // v0.3 playtest 2 item 7: ShownMember
#include "coop/coop_state.hpp" // R2: COOP_LOCAL

namespace dc::game {
extern s8              MenuTrushMark[100];
extern CUserStatus    *PerBoardStatusPt;
extern PERSONAL_BOARD *PerBoardPt;

extern s32 gameTask;
} // namespace dc::game
namespace dc::battlemenu {
// coop-saveload: the ring's choosers and its load under way (port/src/battlemenu/main_ring.cpp).
void BattleMenuRingRegions(void (*add)(void *at, std::size_t size));
void BattleMenuRingChoosersOff(); // coop-pt1109d
} // namespace dc::battlemenu
using dc::battlemenu::BattleMenuRingChoosersOff;
using dc::battlemenu::BattleMenuRingRegions;
namespace dc::game {
// coop-invcrash: the weapons' .chr addresses (port/src/menu_misc.cpp) and the file read slots (port/src/dataread.cpp).
void MenuWeaponFileRegions(void (*add)(void *at, std::size_t size));
void ReadBGRegions(void (*add)(void *at, std::size_t size));
extern s32 oldUnitNow; // coop-localmenu: the member when the menu opened (dun/gameloop.cpp)
extern s32 rogoY3; // the dungeon HUD's slide (dun/gameloop.cpp draws it from this)
extern s32 oldRogoY3; // coop-hudblink: and where it was before the menu's opening slid it away
// The dungeon's MoveChara and MainDraw (port/include/stubs/dun/gameloop.hpp: editloop.cpp has its own).
void DunMoveChara();
void DunMainDraw();

extern s32 mode; // coop-quitown: a town's (2, GAME_MODE_EDIT) own menu is player 1's
extern s32 infoMap;    // coop-menuflash: the dungeon's mini-map switch (dun/gameloop.cpp)
extern s32 infoMapOld; // and what it was before SetMIniMapStatus(0) hid it
// repin: menu_misc.cpp's menu globals, out of its anonymous namespace for the regions below (recipe 0032).
extern float           MenuCharaOldAmbient[4];
extern int             MenuItemUseVolume;
extern u_long128      *WeaponRead_Buf;
extern s16             MenuCharaEffectReadFlag;
extern s16             MenuCharaOldEffect;
extern BT_SHOT_EFFECT *WepEffectMenuPt;
extern int             CharaFileBGReadNo;
extern u_long128      *CharaChangeBaseBuf;
extern u_long128      *menucharReadbuf;
extern u_long128      *menud0wepReadBuf;
extern u_long128      *menud1wepReadBuf;
extern u_long128      *menud2wepReadBuf;
extern u_long128      *MenuWepIconCharaChangePtr;
extern u_long128      *MenuVoiceLoadPtr;
extern s16             CharaNameDrawFlag;
extern s16             CharaNameDrawCase;
} // namespace dc::game

namespace coop {

namespace {


struct FullMenu {
    bool live = false;
    int  owner = 0; // the player whose pad steps the menu (1 for now)
    int  ticks = 0;
    // Player 2's menu: the menu steps and draws with her member and bag in the party status.
    int  player_chara = -1;
    bool bag_swapped = false;
    InputPadState p1_before{};
    bool opening = false; // coop-menuleak: the opening tick draws the world (FullMenuBegin)
};

FullMenu g_full;
// R2 5c (Jep 11-27): the lockstep's menu, stepped by its owner's pad on every copy: what the step reads (its logs' flags and the
// pad kept aside are each copy's).
std::uint32_t FullSum(int) {
    state::Fnv sum;

    sum.Add(g_full.live), sum.Add(g_full.owner), sum.Add(g_full.ticks), sum.Add(g_full.player_chara), sum.Add(g_full.bag_swapped);
    sum.Add(g_full.opening);
    return sum.value;
}
COOP_SHARED_SUM(g_full, FullSum, COOP_IMAGE_ONLY, "FullMenuResetForSession makes it FullMenu{}");
// R2 5c (Jep 11-28): its logs' flags, out of the record (a local menu's open on its owner's copy set one inside the shared block: the
// write guard's floor tour named it).
int  g_full_task_logged = -1;
COOP_LOCAL(g_full_task_logged, "a log's: the world's task last said with the menu open (this copy's)");
bool g_full_view_logged = false;
COOP_LOCAL(g_full_view_logged, "a log's: the menu's member said once (this copy's)");

gfx::TextureHandle g_hidden = gfx::kNullTexture;
COOP_LOCAL(g_hidden, "this copy's textures (presentation)");

// ---- the second menu (Jep, 2026-10-24: both players in the game menu at once) ----------------------------------------
// The game has one menu, kept in globals. While one player's is open (the first, which the game opened its own way),
// the other's Triangle opens a second: every global the menu keeps (the battle menu's, its windows, its model and
// weapon pictures, menu_misc's and menu_draw's) is copied aside per menu and put back around each menu's step and
// draw, as the Georama editor is. The second menu has texture blocks and a work buffer of its own (its pictures and
// models never land on the first's), its own game pad (repeat and menu mode), and its owner's pad on port 1 for its
// step. Both copies step both menus from the agreed pads; each copy shows only its own player's. The link sends only
// pads, so nothing more goes over the wire.
// DC_COOP_MUTATE=menuboth_shared: the second menu runs on the first's globals, not its own (twin of t-triangle-both).
struct Region {
    void       *at;
    std::size_t size;
};

#define COOP_MENU_REGION(v) Region{(void *) &(v), sizeof(v)}

const std::vector<Region> &MenuRegions() {
    static const std::vector<Region> regions = {
        // battlemenu.cpp
        COOP_MENU_REGION(MenuMes), COOP_MENU_REGION(MenuExCashBuffer), COOP_MENU_REGION(NorMenuIcon), COOP_MENU_REGION(SysCur),
        COOP_MENU_REGION(MenuChara), COOP_MENU_REGION(MenuCharaFrame), Region{(void *) DngWeaponFrm, sizeof(CCharacter) * 12},
        COOP_MENU_REGION(WepMenu), COOP_MENU_REGION(ItemMenuMode), COOP_MENU_REGION(IconAutoGet), COOP_MENU_REGION(MenuMove),
        COOP_MENU_REGION(SysChara), COOP_MENU_REGION(BattleMenuFlag), COOP_MENU_REGION(chara_r_long), COOP_MENU_REGION(BtlEffectFlag),
        COOP_MENU_REGION(MenuMapJumpMode), COOP_MENU_REGION(BtlMenuSaveDataPt), COOP_MENU_REGION(BtlMenuStatusPt),
        COOP_MENU_REGION(BtlMenuMode), COOP_MENU_REGION(BtlMenuBGMvol), COOP_MENU_REGION(BtlMenuReadBlock), COOP_MENU_REGION(BtlMenuReadBuf),
        COOP_MENU_REGION(BtlMenuReadEndFlag), COOP_MENU_REGION(ItemMenuWeaponIconReadBlock), COOP_MENU_REGION(ItemMenuAlreadyReadWepIconTexFlag),
        COOP_MENU_REGION(MenuShadowReadBlock),
#ifdef PAL
        COOP_MENU_REGION(BtlMenuExtBlock), COOP_MENU_REGION(BtlEuro),
#endif
        COOP_MENU_REGION(BtlMenuExReadBlock), COOP_MENU_REGION(BtlMenuExReadFlag), COOP_MENU_REGION(MenuExtendReadBlock),
        COOP_MENU_REGION(MenuExTextureReadFlag), COOP_MENU_REGION(ItemMenuCharaReadBuf), COOP_MENU_REGION(BtlMDSBuildCnt),
        COOP_MENU_REGION(BtlMenuManualReadBlock), COOP_MENU_REGION(DngWepHavePt), COOP_MENU_REGION(WepMenuEffectReadBuf),
        COOP_MENU_REGION(CharaStatus), COOP_MENU_REGION(MenuCharaFace), COOP_MENU_REGION(NonCharaFace), COOP_MENU_REGION(BtStatus),
        COOP_MENU_REGION(WepStatus), COOP_MENU_REGION(BtlAlpha), COOP_MENU_REGION(BtlHira), COOP_MENU_REGION(BtlKata),
        COOP_MENU_REGION(HelpWinHead), COOP_MENU_REGION(BtlWakuMake2), COOP_MENU_REGION(BtlHelpWinAlpha), COOP_MENU_REGION(BtlHelpWinW),
        COOP_MENU_REGION(BtlHelpWinH), COOP_MENU_REGION(MenuSelect), COOP_MENU_REGION(MenuItemPackPt), COOP_MENU_REGION(EscapeDngFlg),
        COOP_MENU_REGION(RoomOutFlag), COOP_MENU_REGION(MenuCharaMove), COOP_MENU_REGION(PosAngle), COOP_MENU_REGION(BtlHaveItemPt),
        COOP_MENU_REGION(WepFrameRate), COOP_MENU_REGION(WeaponPos), COOP_MENU_REGION(WepPolyPos), COOP_MENU_REGION(BtlEffectCt),
        COOP_MENU_REGION(MenuWarningMsgFlag), COOP_MENU_REGION(BtlMenuCharaChangeBuf), COOP_MENU_REGION(WeaponMenuSelectKeyLockFlag),
        COOP_MENU_REGION(mapo), COOP_MENU_REGION(mapmovev), COOP_MENU_REGION(NextWorldPos), COOP_MENU_REGION(MapMoveCursor),
        COOP_MENU_REGION(MenuMoveTex),
        // the menu's windows, icons and effects (clsmes, memcard, weaponlevelup, gameloop)
        COOP_MENU_REGION(CommonMenuMes1), COOP_MENU_REGION(CommonMenuMes2), COOP_MENU_REGION(CommonMenuMes3), COOP_MENU_REGION(WepIcon),
        COOP_MENU_REGION(ItemIcon), COOP_MENU_REGION(ItemIcon2), COOP_MENU_REGION(AttachIcon), COOP_MENU_REGION(StayTex),
        COOP_MENU_REGION(CursorVibeCnt), COOP_MENU_REGION(MenuWepLevelUp),
        // menu_misc.cpp and menu_draw.cpp
        COOP_MENU_REGION(MenuWeaponModelData), COOP_MENU_REGION(MenuWeaponModelInfo), COOP_MENU_REGION(MenuCharaOldAmbient),
        /* repin: MenureadFile is gone (9418a550 builds the path in a local) */ COOP_MENU_REGION(MenuItemUseVolume), COOP_MENU_REGION(WeaponRead_Buf),
        COOP_MENU_REGION(MenuCharaEffectReadFlag), COOP_MENU_REGION(MenuCharaOldEffect), COOP_MENU_REGION(WepEffectMenuPt),
        COOP_MENU_REGION(WepEffectMenuReadBuf), COOP_MENU_REGION(MenuWeaponModelBuildBuffer), COOP_MENU_REGION(CharaFileBGReadNo),
        COOP_MENU_REGION(charachangeid), COOP_MENU_REGION(CharaChangeBaseBuf), COOP_MENU_REGION(menucharReadbuf),
        COOP_MENU_REGION(menud0wepReadBuf), COOP_MENU_REGION(menud1wepReadBuf), COOP_MENU_REGION(menud2wepReadBuf),
        COOP_MENU_REGION(MenuWepIconCharaChangePtr), COOP_MENU_REGION(MenuVoiceLoadPtr), COOP_MENU_REGION(CharaNameDrawFlag),
        COOP_MENU_REGION(CharaNameDrawCase), COOP_MENU_REGION(PerBoardStatusPt), COOP_MENU_REGION(PerBoardTex),
        COOP_MENU_REGION(PerBoardPt), COOP_MENU_REGION(MenuTrushMark),
    };
    // coop-guard: the bag's melt timer is the world's, not a menu's (MeltTimer below). DC_COOP_MUTATE=melttimer_menu (twin): a menu's own, as before.
    static const bool timer_added = [] {
        if (Mutated("melttimer_menu")) {
            const_cast<std::vector<Region> &>(regions).push_back(COOP_MENU_REGION(ItemVolumeStep));
        }
        return true;
    }();
    (void) timer_added;
    return regions;
}

#undef COOP_MENU_REGION

// coop-saveload (Jep's note 14): the save screen's own state (its step, the card access it drives) and the ring's
// choosers and load under way, per menu as the rest, so her menu beside his neither answers his save screen with her pad
// nor draws it, nor ends his load. DC_COOP_MUTATE=saveload_shared (twin): one set for both menus, as before.
const std::vector<Region> &SaveRegions() {
    static const std::vector<Region> regions = [] {
        COOP_LOCAL_FN(cache) static std::vector<Region> ring;

        if (!Mutated("saveload_shared")) {
            ring.push_back(Region{(void *) &::SaveMenu, sizeof ::SaveMenu});
            ring.push_back(Region{(void *) &::McAccess, sizeof ::McAccess});
            BattleMenuRingRegions([](void *at, std::size_t size) { ring.push_back(Region{at, size}); });
        }
        return ring;
    }();
    return regions;
}

// coop-invcrash (Jep's 2026-10-27 crash, both players in their menus): the port's own table of the weapons' .chr addresses
// (menu_misc keeps them there, not in MenuWeaponModelData) and the file read slots, per menu as the rest. With one table,
// her weapons page left it pointing into her work buffer, and his weapons page's way out (DngWeaponEquipModelBuild) built
// his weapon from her files, which her later reads had overwritten: both copies crashed in GetPackFile. With one set of read
// slots, a menu's StartReadBG cleared the other's read and its file stood in for the other's.
const std::vector<Region> &FileRegions() {
    static const std::vector<Region> regions = [] {
        COOP_LOCAL_FN(cache) static std::vector<Region> files;

        MenuWeaponFileRegions([](void *at, std::size_t size) { files.push_back(Region{at, size}); });
        ReadBGRegions([](void *at, std::size_t size) { files.push_back(Region{at, size}); });
        return files;
    }();
    return regions;
}

} // namespace

// coop-ports2 (tests): the link tick of the last menu write applied (-1 before one), alike on every copy: the host-menu close hook waits
// on it (DC_NETPLAY_TEST_HOST_MENU_CLOSE_AFTER_WRITE), so the order "the write, then the close" is the ticks', never the clock's.
static std::int64_t g_test_write_tick = -1;
COOP_LOCAL(g_test_write_tick, "a test's hook or line (this copy's)");
std::int64_t        FullMenuTestWriteTick() { return g_test_write_tick; }

// coop-offthread: the battle menu's working globals (MenuRegions, SaveRegions) against the state set: how many the set holds,
// and a hash of the bytes of the ones it does not (a copy's own menu, which a join or a state file must leave as it was).
void MenuWorkCensus(std::size_t *held, std::size_t *total, std::uint32_t *own_hash) {
    std::uint32_t hash = 2166136261u;

    *held = *total = 0;
    for (const std::vector<Region> *list : {&MenuRegions(), &SaveRegions()}) {
        for (const Region &region : *list) {
            ++*total;
            if (SnapshotStateHolds(region.at)) {
                ++*held;
                continue;
            }
            for (std::size_t i = 0; i < region.size; i++) {
                hash = (hash ^ static_cast<const unsigned char *>(region.at)[i]) * 16777619u;
            }
        }
    }
    *own_hash = hash;
}

// coop-pt1111l: and DC_COOP_MUTATE=scriptmenu_merge_retail (x-town-stayermenu-hisscene~mergeretail): a script's retail menu
// stepped in the lockstep through the merge, on the taker too, which never opened it. coop-small2 made that twin on a base without
// e57647e7; at their merge (3e1009de) the set no longer carried the menu's working globals, so the taker's world map step read
// its own BtlMenuStatusPt, null in a copy that never opened a battle menu (the dump: SearchItemIndexNo, this null, from
// EscapeDungeonMode in MenuMoveKey), and the copy crashed before the twin's stop. Its twin carries them too, as before.
// coop-owed1112: and DC_COOP_MUTATE=retailmenu_lockstep (x-town-stayermenu-shop/over/indoors-shop~lockstep): his shop or overflow
// as retail's in the lockstep through the merge, the same way; the taker's ItemShopDraw2 read its own PerBoardPt, null in a copy
// that never opened a menu (PersonalRetMax <- ItemShopDraw2 <- ItemShopLoop2 <- CommonShopLoop <- EditLoop), and crashed.
bool MenuRetailLockstepMutated() {
    return Mutated("scriptmenu_merge_retail") || Mutated("retailmenu_lockstep");
}

bool WeaponPagePrefetchOn() {
    return !Mutated("wepmenu_no_prefetch");
}

// coop-offthread: every one of them, as at, size.
void MenuWorkRegionsAll(void (*add)(void *at, std::size_t size, void *context), void *context) {
    for (const std::vector<Region> *list : {&MenuRegions(), &SaveRegions()}) {
        for (const Region &region : *list) {
            add(region.at, region.size, context);
        }
    }
}

namespace {

std::size_t MenuStateSize() {
    std::size_t size = 0;
    for (const std::vector<Region> *list : {&MenuRegions(), &SaveRegions(), &FileRegions()}) {
        for (const Region &region : *list) {
            size += region.size;
        }
    }
    return size;
}

void SaveMenu(std::vector<unsigned char> &to) {
    to.resize(MenuStateSize());
    unsigned char *at = to.data();
    for (const std::vector<Region> *list : {&MenuRegions(), &SaveRegions(), &FileRegions()}) {
        for (const Region &region : *list) {
            std::memcpy(at, region.at, region.size);
            at += region.size;
        }
    }
}

void LoadMenu(const std::vector<unsigned char> &from) {
    const unsigned char *at = from.data();
    for (const std::vector<Region> *list : {&MenuRegions(), &SaveRegions(), &FileRegions()}) {
        for (const Region &region : *list) {
            std::memcpy(region.at, at, region.size);
            at += region.size;
        }
    }
}

// The second menu's own texture blocks (blocks no floor was seen to enter; coop-texdup) and its work buffer, the size
// of the dungeon's read_buffer that the first one works in.
// coop-pt1108 (Jep's 11-08 shots: her Georama Parts page's cards, pictures and chips gone once the time of day's event started): 0x2D-0x31 are the town event's: every event's start and end
// deletes 45-49 and its sprites load into 45 and 46, under her open menu. One answer with coop-pt1108f's proof below (cand56): blocks past retail's 72, which no script can name.
#ifdef PAL
constexpr int kSecondBlocks[6] = {74, 75, 76, 77, 78, 79}; // (coop-pt1108f: past retail's blocks; 45 to 49 are a town script's)
#else
constexpr int kSecondBlocks[5] = {74, 75, 76, 77, 78};
#endif
const int *SecondBlocks() {
    static const int kOld[6] = {0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31};

    return kSecondBlocks;
}
constexpr int kSecondBlockCount = (int) (sizeof kSecondBlocks / sizeof kSecondBlocks[0]);
constexpr std::size_t kSecondBufferQuads = 0x200000; // 32 MB, past the dungeon read_buffer with headroom: the menu reads its pak,
                                                     // models and pictures into it (6 MB was short of read_buffer)

struct SecondMenu {
    bool                       live = false;
    int                        owner = 0;
    int                        ticks = 0;
    std::vector<unsigned char> state;  // its globals while the first's are in place
    std::vector<unsigned char> first;  // the first's while its are in place
    u_long128                 *buffer = nullptr; // its work buffer: an arena block (zeroed, guard page after it), as read_buffer is
    CGamePad                   pad;
    InputPadState              before{};
    std::uint16_t              prev_other = 0; // the other player's buttons last tick (the Triangle that opens it)
    bool                       first_closed = false; // the first menu shut while this one stays open
    int                        escape = 0;           // coop-localfix: its MenuMapJumpMode as it closed ("escape this dungeon")
};

SecondMenu g_second;

int g_stepping = 0; // coop-quitown: the player whose menu BattleMenuCursor steps now (0: none named)
COOP_LOCAL(g_stepping, "a call's: the player whose menu steps now, 0 again after it");

u_long128 *g_second_arena = nullptr; // coop-invcrash: the second menu's work buffer, for MenuWeaponBuildTrace
COOP_LOCAL(g_second_arena, "a pointer to this copy's work buffer (a trace's)");

// GamePad's port 1 (pad[0] and previous_pad[0]) released: the owner's character, stepped by MoveChara
// on the same pad the menu just read, stands. pad[1] (pad 2, couch) is left as it is.
void ReleasePortOne(CGamePad &pad) {
    static_assert(sizeof(PAD_DATA) == 0x4C);
    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&pad); // pad[0], pad[1], previous_pad[0], previous_pad[1]

    for (PAD_DATA *port : {&data[0], &data[2]}) {
        port->input.status.button = 0;
        port->input.status.left_x = port->input.status.left_y = 0x80;
        port->input.status.right_x = port->input.status.right_y = 0x80;
    }
}

// Player 1's pad, as the copies agreed on it, on port 1 for the world's step while player 2 has the menu.
// Less Triangle and Start: the game has one menu, so his Triangle must not open it again under hers (the world
// went through the menu's tasks and her menu opened a second time) nor his Start pause the world. The lock Jep
// asked for on 2026-10-20 ("if one player has the menu open, the other cant also open the menu"); her side is
// netplay's Route, which gives her no claim while his menu is open.
// In his own pause (coop_pause) his pad reaches nothing.
void SetPortOne(CGamePad &pad, const InputPadState &now, const InputPadState &before) {
    const std::uint32_t keep = PausePlayer(1)            ? 0u
                               : 0xFFFFu & ~(std::uint32_t) (kInputTriangle | kInputStart);
    const bool          still = PausePlayer(1);

    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&pad);

    for (int i : {0, 2}) {
        const InputPadState &from = i == 0 ? now : before;
        PAD_STATUS          &to = data[i].input.status;

        to.button = from.buttons & keep;
        to.left_x = still ? 0x80 : from.left_x;
        to.left_y = still ? 0x80 : from.left_y;
        to.right_x = still ? 0x80 : from.right_x;
        to.right_y = still ? 0x80 : from.right_y;
    }
}

// coop-localmenu (below, stage 3a): this copy's own local menu.
struct LocalMenu {
    bool          live = false;
    int           owner = 0;
    int           ticks = 0;
    int           jump = 0; // the map jump the closed engine left, sent with the close
    int           stills = 0; // coop-menucursor: ticks the world behind it was kept as its still
    CGamePad      pad{};
    InputPadState before{};
    MenuCameraOwn camera{}; // coop-stabfix2: its own menu camera (LocalPad)
    bool          down_only = false; // coop-downmenu: opened by its player lying down: the Move page alone
    bool          down_cursor = false; // coop-downmenu: its ring's hand put on the Move icon
};

LocalMenu g_local;
COOP_LOCAL(g_local, "this copy's own local menu (its engine runs on its opener's copy alone)");

// Whether that player's menu steps on a view of their own (OwnerViewBegin): every player but the one the game's globals play.
// coop-menuresident (Jep, the v0.3 re-cut's release soak, seed3[12]): that was "player 1", but in a group without player 1 on a floor
// (R3 S9b: player 1 left, the group's leader the game's player) the owner of a menu open as the roles changed was the game's player
// itself: her view put her slot's body (the hidden member that was the game's player) in the globals, and the scope lint said
// "resident's body read in its own scope" (OwnerViewBegin/End, the down check in LocalGameLoop). Now the game's player of this copy's
// group (ResidentPlayer; player 1 with none named). DC_COOP_MUTATE=menu_view_player_one (twin): player 1, as before.
bool OwnerHasView(int owner) {
    const int resident = ResidentPlayer();

    return owner != (Mutated("menu_view_player_one") ? 1 : resident >= 1 ? resident : 1);
}

// coop-six5 (M5): the body slot a menu's owner's view runs in: player 2's the partner slot, players 3-6 their own; player 1 none (the
// resident). (Its twin menu_partner_slot, the partner slot for every owner, went with coop-onepath S5.)
int MenuSlot(int owner) {
    // (otherwise BesidePlayer's slot: its callers open it in none. coop-onepath S5: was player 2's by number)
    return owner > 1 && owner <= kMaxPlayers ? BodySlotOf(owner) : coop::BesidePlayer().slot();
}

// Around the menu's step and draw for player 2: her member is the party's current one and her bag the
// party's. A member she picks there (Allies) is hers to take: the partner's pick, or a swap asked of
// player 1 for his.
void OwnerViewBegin(int owner) {
    // (coop-six5 M5: players 2-6, each in its own slot: MenuSlot; was player 2's alone)
    if (!OwnerHasView(owner) || UserStatus == nullptr || CurBody().loaded_chara < 0) {
        g_full.player_chara = -1;
        return;
    }

    g_full.player_chara = UserStatus->cur_chara;
    UserStatus->cur_chara = (s8) CurBody().loaded_chara;
    g_full.bag_swapped = MenuSwapBag(owner);
    if (!g_full_view_logged) {
        g_full_view_logged = true;
        std::printf("coop-fullmenu: player %d's menu shows member %d (her bag %s)\n", owner, CurBody().loaded_chara, g_full.bag_swapped ? "swapped in" : "shared");
    }
}

void OwnerViewEnd() {
    if (g_full.player_chara < 0) {
        return;
    }

    int picked = UserStatus->cur_chara;

    UserStatus->cur_chara = (s8) g_full.player_chara;
    if (g_full.bag_swapped) {
        MenuSwapBagBack();
        g_full.bag_swapped = false;
    }
    if (picked != CurBody().loaded_chara) {
        // coop-localmenu 3c: her local menu's pick is a command (kCmdPick), so every copy takes it on one tick.
        // (coop-six5 M5: players 3-6's own menus too, each its own command; their pick was taken on their copy alone as player 2's)
        if (g_local.live && g_local.owner >= 2) {
            NetCommand command;

            command.kind = kCmdPick;
            command.a = (std::uint8_t) picked;
            NetplayQueueCommand(command);
        } else if (picked == g_full.player_chara) {
            AskSwap(1, picked);
        } else if (Pickable(picked) && !SetPick(1, picked, MemberWhy::kPick)) {
            MemberRefused(1, picked, MemberWhy::kPick);
        }
        std::printf("coop-fullmenu: player %d picks member %d in their menu\n", g_local.live ? g_local.owner : 2, picked);
    }
    g_full.player_chara = -1;
}

// kCmdPick, every copy: a pick from a local menu, as MenuCharaChange and OwnerViewEnd took it from the lockstep one: hers
// changes her member (or asks him for his), his asks her for hers.
void ApplyPick(int player, const NetCommand &command, std::int64_t tick) {
    const int picked = command.a;

    // coop-townally: in a town a local menu's pick is its Allies page's (TownAlliesPick), taken by the town's rules on every copy.
    if (mode == 2) { // (GAME_MODE_EDIT)
        TownAlliesApply(coop::PlayerFromWire(player), picked);
        std::printf("coop-localmenu: player %d's town pick of member %d applied at link tick %lld\n", player, picked, (long long) tick);
        return;
    }
    if (UserStatus == nullptr) {
        return;
    }
    // (inside her menu's view, the twin's, his member is the one OwnerViewBegin kept)
    const int his = g_full.player_chara >= 0 ? g_full.player_chara : UserStatus->cur_chara;

    if (player < 1 || player > kMaxPlayers || (player >= 3 && Mutated("pick_partner_only"))) {
        std::printf("coop-localmenu: player %d's pick of member %d: not carried by a command yet\n", player, picked);
        return;
    }
    const int slot = player - 1;
    // coop-scopecrash2: the pick of a player whose slot holds no body here, the game's player (player 1 together; since coop-walkinred a
    // copy whose player 1 closes plays on as its own player, the game's), as player 1's always was: a member another player holds is asked
    // of them, any other is the game's own change. Its slot was opened as a body for any player but 1 (the scope LINT's "resident's body").
    PlayerBodyScope body(player);

    if (!body) {
        // (coop-sametrade: a member any other player holds is asked of them, as player 2's was. R3 S11, Jep 11-28: player 2's member by
        // number, the one this read in no scope: a command's handler runs in none)
        if (PromptTradeHolder(picked, slot) < 0) { // (coop-onepath S5: any holder alike; player 2's body by number went)
            std::printf("coop-localmenu: player %d's pick of member %d: not carried by a command yet\n", player, picked);
            return;
        }
        AskSwap(slot, picked);
        std::printf("coop-localmenu: player %d's pick of member %d applied at link tick %lld\n", player, picked, (long long) tick);
        return;
    }
    // coop-foldmenus (v0.3 same rules: one path for players 2-6): player 2's pick and players 3-6's were two paths with two rules: hers
    // took Pickable (a party of one's stand-ins, a member left on a floor) and kept quiet on a member she could not take (no refusal
    // sound, its log "applied"); theirs refused out loud but by a rule of their own (joined and with life: no stand-ins, no member
    // left). Now each player's pick is one rule, its own body in scope: the member it plays already, nothing; one another player
    // plays, that player asked (his by the member his menu's view kept); else Pickable and free, taken (SetPick), or refused out loud.
    // (Its twin pick_paths_two, player 2's old path, went with coop-onepath S5.)
    if (picked == CurBody().loaded_chara) {
        std::printf("coop-localmenu: player %d's pick of member %d: its own already at link tick %lld\n", player, picked, (long long) tick);
        return;
    }
    if (picked == his || PromptTradeHolder(picked, slot) >= 0) {
        AskSwap(slot, picked);
        std::printf("coop-localmenu: player %d's pick of member %d asks its player at link tick %lld\n", player, picked, (long long) tick);
        return;
    }
    if (!Pickable(picked) || !SetPick(slot, picked, MemberWhy::kPick)) {
        MemberRefused(slot, picked, MemberWhy::kPick);
        std::printf("coop-localmenu: player %d's pick of member %d refused at link tick %lld (%s)\n", player, picked, (long long) tick,
                    !MemberFree(slot, picked, MemberWhy::kPick) ? "another player holds it" : "not joined, no life or left on a floor");
        return;
    }
    std::printf("coop-localmenu: player %d's pick of member %d applied at link tick %lld\n", player, picked, (long long) tick);
}

bool LocalPick(int player, int wanted) {
    if ((!g_local.live || g_local.owner != player) && !CoopTownMenuRunsLocalHere(player)) { // coop-stage4: or her town menu's
        return false;
    }

    NetCommand command;

    command.kind = kCmdPick;
    command.a = (std::uint8_t) wanted;
    NetplayQueueCommand(command);
    std::printf("coop-localmenu: player %d's menu picks member %d (a command)\n", player, wanted);
    return true;
}

// Whether this copy shows the menu: the owner's copy, or the one screen of couch co-op.
bool ShownHere() {
    const coop::MaybePlayer local = coop::LinkPlayer();

    return local.none() || local == coop::PlayerFromWire(g_full.owner);
}

// One menu's draw (its draw steps its state too, so both copies run it): on its player's copy over the dimmed world,
// on the other into a target nobody sees.
void DrawOne(int owner, bool shown) {
    SoundOwner sound(owner); // coop-menuse: what its draw plays is its player's

    if (shown) {
        OwnerViewBegin(owner);
        MenuOverWorldDepth(owner);
        BattleMenuDraw();
        OwnerViewEnd();
        return;
    }

    if (g_hidden == gfx::kNullTexture) {
        g_hidden = gfx::CreateRenderTarget(640, 480, true);
    }

    gfx::TextureHandle previous = gfx::CurrentRenderTarget();

    gfx::SetRenderTarget(g_hidden);
    OwnerViewBegin(owner);
    BattleMenuDraw();
    OwnerViewEnd();
    gfx::SetRenderTarget(previous);
}

bool SecondShared() {
    return Mutated("menuboth_shared");
}

// The second menu's globals in place (the first's aside) and its pad as the game pad; and back.
void SecondIn() {
    if (!SecondShared()) {
        SaveMenu(g_second.first);
        LoadMenu(g_second.state);
    }
    std::swap(GamePad, g_second.pad);
}

void SecondOut() {
    std::swap(GamePad, g_second.pad);
    if (!SecondShared()) {
        SaveMenu(g_second.state);
        LoadMenu(g_second.first);
    }
}

// coop-forcedclose: a menu every copy steps, closed under its player (they go down, the other escapes): what is on its cursor back into their bag.
void FirstHandHome() {
    BodyScope own(MenuSlot(g_full.owner));

    OwnerViewBegin(g_full.owner);
    CoopMenuHandHome(g_full.owner);
    OwnerViewEnd();
}

void SecondHandHome() {
    BodyScope own(MenuSlot(g_second.owner));

    SecondIn();
    OwnerViewBegin(g_second.owner);
    CoopMenuHandHome(g_second.owner);
    OwnerViewEnd();
    SecondOut();
}

// A player's pad on a game pad's port 1, all of it.
void PlayerPadIn(CGamePad &pad, int player, InputPadState &before) {
    InputPadState now{};

    // coop-016 (option A): apart with her stay waiting (no link: no agreed pads), her menu reads this copy's own pad
    // (her menu's own engine: apart NetplayLocalPlayer names the solo recording's player, not hers)
    if (!NetplayPlayerPad(coop::PlayerFromWire(player), now) && CoopWorldsStayDeferred() && player == g_local.owner) {
        now = CoopWorldsStayPad();
    } else if (g_local.live && player == g_local.owner && !Mutated("apart_menu_pad_none") && NetplayAloneMenuPad(coop::PlayerFromWire(player), now)) {
        // coop-menushut: any player left alone with their own local menu open (the other took a floor's gate, escaped, left or
        // dropped: no link, no agreed pads) closes it with this copy's own pad (its engine runs only on its owner's copy). Without
        // it the menu read an empty pad: it stayed open, the world held under it, and its player's Circle never reached it.
        // DC_COOP_MUTATE=apart_menu_pad_none (twin): the empty pad, as before.
    }

    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&pad);

    for (int i : {0, 2}) {
        const InputPadState &from = i == 0 ? now : before;
        PAD_STATUS          &to = data[i].input.status;

        to.button = from.buttons;
        to.left_x = from.left_x;
        to.left_y = from.left_y;
        to.right_x = from.right_x;
        to.right_y = from.right_y;
    }
    before = now;
}

// The second menu's owner's pad on its game pad's port 1 (Triangle and Start are its menu's).
void SecondPadIn() {
    PlayerPadIn(g_second.pad, g_second.owner, g_second.before);
}

void DeleteSecondBlocks() {
    for (int i = 0; i < kSecondBlockCount; i++) {
        TexManager.DeleteTextureBlock(SecondBlocks()[i]);
    }
}

bool FirstOpen() {
    return g_full.live && !g_second.first_closed;
}

// ---- coop-localmenu stage 3a: the game menu on its player's copy alone -----------------
// Linked, a Triangle that opens the menu (the lockstep's pad: every copy sees it on one tick) sets the opener's in-menu bit
// on every copy and starts the menu's engine on the opener's copy only (FullMenuOpenLocal); the world never enters the
// menu's tasks. The engine reads its player's agreed pad on a game pad of its own, and its step and draw take this copy's own
// random numbers (DrawRng). Its close is one command (kCmdMenu, kinds 0, c = the map jump): on its tick every copy runs
// retail's close task (the escape, the minimap, a member change). Browse only for now: the engine's writes to the party status
// stay on this copy (3c makes them commands). DC_COOP_MUTATE=fullmenu_lockstep: the menu in the lockstep, as before (twin).
// DC_COOP_MUTATE=fullmenufreeze (x-chest-world-menu's twin, coop-stalechecks): retail's menu, which stops the world. A local menu
// never reaches FullMenuBegin, where that mutation acts, so it takes the lockstep's menu too, as when the twin was made.

bool LocalMenusOn() {
    return Enabled() && MenusOn() && NetplayPartnerLinked() && !Mutated("fullmenu_lockstep") && !Mutated("fullmenufreeze");
}

// The engine's own pad as the game pad, around its step and draw; and the view the world's draw left (the next tick's
// clip tests read it, and the checksum sums it), which the menu's draw sets for its own models; and the engine's own menu camera
// (coop-stabfix2, MenuCameraSwap), which its pages set.
struct LocalPad {
    LocalPad() {
        std::swap(GamePad, g_local.pad);
        MenuCameraSwap(g_local.camera);
    }
    ~LocalPad() {
        MenuCameraSwap(g_local.camera);
        std::swap(GamePad, g_local.pad);
        mgRenderInfo = view;
    }
    RenderInfo view = mgRenderInfo;
};

// ---- coop-localmenu 3c: the local menu's writes to the party status, as commands ----------------------------------------------
// The engine runs over the live status with this copy's own writes not yet applied laid on top (the overlay, so the menu sees
// its own edits at once). After its step, every 4-byte word it changed becomes a poke command (kCmdPoke: b = the word, c = its
// value; the player's view, her member and bag, is the command's player's); then the live status is put back, so the world
// steps the same on every copy until the poke applies there, on one tick. A poke applied takes its word off the overlay.
// The current member's byte stays out (a member picked in her menu is OwnerViewEnd's). DC_COOP_MUTATE=localmenu_writes_here
// (twin): the writes stay on the menu's copy at once, as a lockstep menu's would.
void ApplyPoke(int player, const NetCommand &command, std::int64_t tick);

struct Poke {
    std::uint32_t word;
    std::uint32_t value;
};

std::vector<Poke> g_pokes; // this copy's own, sent and not yet applied
COOP_LOCAL(g_pokes, "this copy's own, sent and not yet applied");

std::uint32_t *StatusWords() {
    return reinterpret_cast<std::uint32_t *>(UserStatus);
}

constexpr std::size_t kStatusWords = sizeof(CUserStatus) / 4;

// coop-stage4 r6: a shop writes outside the status too: the stock (the storage board) and the game flags right after it in the
// save (CSaveData: stock_item, game_flags[256]; the flags private there, so reached by the stock's end). Their words come after
// the status's in a poke's number.
static_assert(sizeof(CStockItem) % 4 == 0);
// coop-scriptmenus: and a script's menus write the save before the status (CSaveData): the names screen chara_name[6][32] (at 0x48, 96 words)
// and the fishing exchange fishing_point and fish_data[64] (at 0x1dc, 257 words: the points and the records), after the stock's and flags'
// in a poke's number. Not the words between (map_no, now_time, play_time, day: the world's own).
constexpr std::size_t kStockWords = sizeof(CStockItem) / 4 + 256;
constexpr std::size_t kNamesAt = 0x48, kNamesWords = 6 * 32 * 2 / 4;
constexpr std::size_t kFishAt = 0x1dc, kFishWords = 1 + 64 * 16 / 4;
constexpr std::size_t kExtraWords = kStockWords + kNamesWords + kFishWords;
// coop-fishpools: the fishing points' word (fishing_point, the first fishing word) goes as what a menu took or gave: a poke with
// a = kPokeDelta and c = the word before << 16 | after (both at most 9999), applied as that change to the word as it is on the
// poke's tick. A change another player made meanwhile (a catch landing while the exchange ran, or between its close and its tick)
// stays; a value would have written over it. DC_COOP_MUTATE=fishpoke_absolute (twin): the value, as before.
constexpr std::size_t   kFishPointWord = kStockWords + kNamesWords;
constexpr std::uint8_t  kPokeDelta = 1;
static_assert(kStatusWords + kExtraWords < 0x10000);

std::uint32_t *StockWords() {
    return SaveData != nullptr ? reinterpret_cast<std::uint32_t *>(SaveData->GetStockItem()) : nullptr;
}

bool SaveWordsOn() {
    // (the names' place checked against the save's own accessor once: a moved layout turns these off rather than poke the wrong words)
    static const bool placed = SaveData == nullptr ||
                               reinterpret_cast<unsigned char *>(SaveData->GetCharaName(0)) - reinterpret_cast<unsigned char *>(SaveData) == (std::ptrdiff_t) kNamesAt;

    return placed;
}

// The extra word i (0 up to kExtraWords): the stock and flags, then the names, then the fishing words; null when off.
std::uint32_t *ExtraWord(std::size_t i) {
    if (SaveData == nullptr) {
        return nullptr;
    }
    if (i < kStockWords) {
        return StockWords() + i;
    }
    if (!SaveWordsOn()) {
        return nullptr;
    }
    unsigned char *save = reinterpret_cast<unsigned char *>(SaveData);

    i -= kStockWords;
    return i < kNamesWords ? reinterpret_cast<std::uint32_t *>(save + kNamesAt) + i : reinterpret_cast<std::uint32_t *>(save + kFishAt) + (i - kNamesWords);
}

bool ExtraWritesOn() {
    return StockWords() != nullptr;
}

void ExtraRead(std::vector<std::uint32_t> &to) {
    to.assign(kExtraWords, 0);
    for (std::size_t i = 0; i < kExtraWords; i++) {
        if (const std::uint32_t *w = ExtraWord(i)) {
            to[i] = *w;
        }
    }
}

void ExtraWrite(const std::vector<std::uint32_t> &from) {
    for (std::size_t i = 0; i < kExtraWords && i < from.size(); i++) {
        if (std::uint32_t *w = ExtraWord(i)) {
            *w = from[i];
        }
    }
}

#include "coop/coop_fullmenu_melt.ipp" // (the bag's melt timer and the menu's world writes)
#include "coop/coop_fullmenu_select.ipp" // (the item select beside the menu)
}
