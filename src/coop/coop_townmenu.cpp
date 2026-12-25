// coop-town: the game's menu in a linked town, each player's own (Jep, 2026-10-21, two-PC test: player 2's Esc
// "immediately makes P2 control P1 (Toan) and then opens P1's menu"; player 1's Triangle menu froze player 2 on
// "Toan is in the menu"). His rule: the world pauses only when every player in the zone is paused or in a menu.
//
// Player 1's menu (the town's walk opens it on Triangle, editloop): player 2 walks on through it (coop_town's
// CoopTownStepAside, CoopTownDrawnMode); her copy draws the town walking and steps his menu into a target nobody
// sees, so both copies step the same menu state (its draw steps some) and stay alike.
//
// Player 2's own menu: her Triangle (Esc on a keyboard) while the town walks opens the game's menu for her member
// and, with separate bags, her bag. Toan stays player 1's and walks on. Each tick both copies step it from the pad
// they agreed on, with the game pad (its menu mode and repeats kept in a pad of its own) and the party's member and
// bag hers for the step and back after (as coop_fullmenu steps her menu on a floor); only her copy draws it, over
// the live town dimmed as his menu dims it. It closes as the menu closes itself, or when the town changes.
//
// coop-townmenus (Jep, 2026-10-24: "the menu screen doesn't pause P2's game. P2 can still move around with the analogue
// stick and can't use the menu with the analogue. It also doesn't dim the screen"; "they can't be in the triangle menu
// at the same time"): her menu is her pause: she stands while it is open (coop_town's step). Her game pad is a whole
// one of her own, updated as the game's is (PadUpdateFrom: the menu mode turns her stick into the d-pad, the repeats
// run). Her menu keeps every global of the game's menu, its texture blocks and its work buffer to itself (coop_fullmenu's
// second menu's means), put in place around her step and draw only, so his menu opens beside hers and hers beside his,
// the second half a second after the first (a tick count, the same on both copies, as on a floor).
// Her Start is her own pause in the linked town (Jep, 2026-10-24: Start is each player's pause): she stands, her copy
// shows the town's own pause (its dim and picture) over the live town; Start again, or the town changing, ends it.
// The town goes on (Georama is no pause either; the town has no foes to hold). Her Triangle waits while she is paused.
// DC_COOP_MUTATE=townmenu_shared: his menu freezes her as before (twin); p2townmenu_off: her Triangle opens nothing;
// townmenu_rawpad: her pad copied in as before (no stick mode, no repeats); townmenu_nodim: no dim under hers;
// townmenuboth_off: one menu at a time, as before; townmenu_oneset: hers on the globals in place (his, if open).

#include "coop/coop_deathmenu.hpp" // coop-downrevive: ApartReviveView*
#include "coop/game_ns.hpp"
#include <algorithm>
#include <cstdint>
#include <optional>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

#include "battlemenu.hpp"
#include "menu_misc.hpp" // coop-downrevive: ItemUseFunc (a test hook)
#include "platform/arena.hpp" // coop-crashmenuchar: the menu work area
#include "dataread.hpp" // coop-crashmenuchar: read_buffer
#include "dun/gameloop.hpp"
#include "editloop.hpp"
#include "edit.hpp"
#include "editloop3.hpp"
#include "editmapscript.hpp"
#include "npcharacter.hpp"
#include "gamepad.hpp"
#include "gamepad.hpp"
#include "menu_draw.hpp"
#include "menu_inventory.hpp"  // coop-parkitem: PersonalBoardItemGetorSwap, WhatIsKindofItem
#include "menuiconautoget.hpp" // coop-parkitem
#include "mglib.hpp"
#include "rect.hpp"
#include "texture.hpp"
#include "gfx/gfx.hpp"
#include "platform/input.hpp"
#include "memcard.hpp"
#include "menu_save.hpp"
#include "savedata.hpp"
#include "shop.hpp"
#include "shop_menu.hpp" // coop-parkitem: ShopMenu, ChargeOrShopFlag
#include "snd.hpp"
#include "userstatus.hpp"

#include "coop/coop.hpp"
#include "coop/coop_actor.hpp"
#include "coop/coop_camera.hpp" // coop-stage4: DrawRng
#include "coop/coop_audio.hpp"
#include "coop/coop_core.hpp"
#include "coop/coop_fullmenu.hpp"
#include "coop/coop_georama.hpp"
#include "coop/coop_interact.hpp" // coop-gatepopup3: DrawCallQuestion
#include "coop/coop_inventory.hpp" // coop-forcedclose: OwnBags
#include "coop/coop_items.hpp" // coop-forcedkeep: ItemsWaits
#include "coop/coop_menu.hpp"
#include "coop/coop_town.hpp"
#include "coop/coop_townmenu.hpp"
#include "coop/coop_perf.hpp" // coop-firstopen
#include "coop/coop_prompt.hpp" // v0.3 playtest 2 item 7: TownMemberOf (player 1's menu member)
#include "coop/coop_writeguard.hpp" // coop-guard
#include "coop/coop_worlds.hpp"
#include "coop/coop_whereis.hpp" // coop-whereis
#include "coop/netplay.hpp"
#include "coop/coop_members.hpp" // v0.3 playtest 2 item 7: ShownMember
#include "coop/coop_state.hpp"

using namespace coop;

// The ring's chooser (save or load, quit) and its choice (port/src/battlemenu/main_ring.cpp).
namespace dc::battlemenu {
bool BattleMenuQuitConfirmActive();
int *BattleMenuQuitConfirmChoicePtr();
} // namespace dc::battlemenu
namespace dc::game {
extern int AtoraTextureEnterFlag;
extern int AtoraTextureReadBlock;
void EdSaveFrameImage(CTexture texture); // coop-menubackdrop: the menu's still (ps2/src/edit.cpp)

extern s32 mode;
extern s32 MapNo;
int EdGetShopNo(); // coop-p1parts (edit.cpp)
void ShopGoodsHome();            // coop-forcedclose (shop.cpp)
bool ShopTestLayGood(int place); // (a test's)
int  ShopTestTakeGood(int other); // (a test's)
void ShopGoodsTake(void (*each)(int item, int place, const MENU_ITEMDATA &data, bool unpaid));
void EdInMenuToWalk(); // coop-stage4 4c (edit_in.cpp)
} // namespace dc::game
namespace dc::quest {
void CustomShopEnd();   // coop-stage4 r6: a parked shop puts retail's prices back (quest/custom_shop)
bool CustomShopActive();                // coop-pt1111e
s16 *PortGetItemShopList(int shop_no);
} // namespace dc::quest

static bool EngineHandKeep(int player); // coop-forcedclose (below)
static void TestShopLayStep(int player); // (a test's)

namespace {

// coop-playerno-a3 (same rules): "her copy", the copy of any player 2-6, which shows its own town body from its own camera (F0b's rule,
// PresentsOwnBody). These town and menu reads said player 2's copy by number: a joiner seated at 3-6 got the host's view of its talk window,
// merge window, Georama sky, drawn mode and pause, and no "loaded a save" notice. DC_COOP_MUTATE=town_copy_two_only (twin): player 2's
// copy alone, as before.
static bool HerCopy() {
    return coop::Mutated("town_copy_two_only") ? coop::LinkPlayer() == coop::PlayerNum{2} : coop::PresentsOwnBody();
}


constexpr int kTownMode = 2; // GAME_MODE_EDIT
// coop-joinload (daytrans2's owed item, design for three): the player whose own town menu this file runs (player 2's today); read by
// number where its player is asked of (CoopDayTransHolds), not a literal index.
constexpr int kMenuPlayer = 2;

int  g_p1_menu = -1; // the menu the walk opened last (ED_MENU_*), for "his battle menu"
COOP_SHARED(g_p1_menu);
// coop-soakdesync: the battle menu or shop now open in retail's own mode for the game's player (ED_MENU_*, -1 none), noted as it opens, on every
// copy that steps the opening (RetailMenuLeavesLockstep). Not g_p1_menu: that is the last one opened, kept after its close, and none after a merge's session reset.
int  g_retail_open = -1;
COOP_SHARED(g_retail_open);
int  g_p1_ticks = 0;  // ticks his battle menu has been open (its step's count)
COOP_SHARED(g_p1_ticks);
bool g_drawing_hers = false;
COOP_LOCAL(g_drawing_hers, "this copy's drawing: what it drew and how (presentation)");
bool g_drawing_his = false; // coop-menuanim: his menu's draw over the live town in progress
COOP_LOCAL(g_drawing_his, "this copy's drawing: what it drew and how (presentation)");
bool g_his_frame = false;   // coop-menuanim: this tick's frame draws his menu over the live town (the town drawn walking)
COOP_LOCAL(g_his_frame, "this copy's drawing: what it drew and how (presentation)");
// (coop-sixlintdown: her own town pause (Start), its ticks and the link tick her menu or pause last let go of her pad (coop-menucross) are
// her record's, g_owns[1], as players 3-6's are theirs: PausedOf / PausedTicksOf / LetGoOf)
bool g_hidden_on = false;
COOP_LOCAL(g_hidden_on, "this copy's drawing: what it drew and how (presentation)");
bool g_in_hers = false; // coop-saveload: her menu's globals are the ones in place (HerIn to HerOut)
COOP_LOCAL(g_in_hers, "a call's: her menu's globals in place (HerIn to HerOut)");
gfx::TextureHandle g_hidden = gfx::kNullTexture;
COOP_LOCAL(g_hidden, "this copy's textures (presentation)");
gfx::TextureHandle g_previous = gfx::kNullTexture;
COOP_LOCAL(g_previous, "this copy's textures (presentation)");
std::optional<SoundOwner> g_his_sound; // coop-menuse: around the town's menu step, its sounds are his
COOP_LOCAL(g_his_sound, "a call's: the sounds' owner around the town menu's step");

struct Own {
    bool          on = false;
    int           map = -1;
    int           ticks = 0;
    std::uint16_t prev = 0;
    InputPadState before{};
    CGamePad      pad{};
    int           chara = -1; // the party's own member, while hers is swapped in
    bool          bag_swapped = false;
    int           page = -1; // her menu's page on the ring (MenuSelect[1]), as last logged
    // Her menu's own globals (while the ones in place are aside), its work buffer and the town menu allocator over it.
    std::vector<unsigned char> state;
    std::vector<unsigned char> aside;
    u_long128                 *buffer = nullptr;
    CDataAlloc2<1>             alloc;
    int                        jump = -1; // the map her closed menu leaves town for, till the town takes it
    int                        kind = ED_MENU_BATTLE; // coop-stage4 r6: the battle menu, or a shop
    MenuCameraOwn              camera{}; // coop-stabfix2: its own menu camera (EngineIn)
    // (coop-six5 N4: these three were globals, player 2's alone)
    bool local_engine = false; // on is a local engine (this copy is its player's)
    int  bit_ticks = 0;        // ticks its player's town bit has been set (every copy alike: his Triangle's wait reads player 2's)
    int  close_jump = -1;      // its closed local engine's map jump, till the close command carries it
    // coop-v04-townout (Jep's 12-08 playtest: player 2's "go outside" in a house took nobody out, and player 1 was warped when he left the
    // house later): its closed local engine's way out of the room (retail's interior-out page), till the close command carries it; and the
    // close command's, every copy alike, till the room's step takes it (its player's own door out of the room, CoopTownMenuTakeRoomOut).
    bool close_room_out = false;
    bool room_out = false;
    int  shop = 0;             // (coop-six5 N2: was g_her_shop) a keeper's talk's shop due for its player, ED_MENU_* (0 none)
    // (coop-six5 N4 tail: its player's own town pause; coop-sixlintdown: player 2's too, her globals before: see PausedOf)
    bool         paused = false;
    int          paused_ticks = 0;
    long long    let_go = -1;
};

// coop-six5 (N4): each player's town menu record (index p-1; [1] player 2's, the g_own before), and the player whose record the
// code below reads as g_own now (OwnFor; player 2's outside one). A copy runs its own player's engine; every copy keeps each
// player's bit count and pad edge. DC_COOP_MUTATE=townmenu_partner_only (twin): player 2's alone, as before.
Own g_owns[kMaxPlayers];
COOP_CARRIED(g_owns, "town pause", "of each walker's record: pause, its ticks, let-go tick, map, menu count, pad edge (PauseSync); its engine (state, buffers, allocator, camera, pad) is each copy's own");
int g_own_player = 2;
COOP_LOCAL(g_own_player, "a scope's: the record OwnFor reads as g_own");

Own &OwnOfScope() {
    return g_owns[g_own_player - 1];
}
#define g_own OwnOfScope()
#define g_local_engine g_own.local_engine
#define g_bit_ticks g_own.bit_ticks
#define g_close_jump g_own.close_jump

int MenuOwnPlayer() {
    return g_own_player;
}

struct OwnFor {
    int was;
    explicit OwnFor(int player) : was(g_own_player) { g_own_player = player; }
    ~OwnFor() { g_own_player = was; }
    OwnFor(const OwnFor &) = delete;
    OwnFor &operator=(const OwnFor &) = delete;
};

// coop-six5 N4 tail: each walker's own town pause (Start in their walk), its record's. coop-sixlintdown: player 2's too (her globals before:
// her pause, its ticks, her pad's last let-go), the state set's PauseSync carrying every walker's alike. DC_COOP_MUTATE=townpause_partner_only (twin):
// player 2's alone, as before.
bool &PausedOf(int player) {
    return g_owns[std::clamp(player, 1, (int) kMaxPlayers) - 1].paused;
}
int &PausedTicksOf(int player) {
    return g_owns[std::clamp(player, 1, (int) kMaxPlayers) - 1].paused_ticks;
}
long long &LetGoOf(int player) {
    return g_owns[std::clamp(player, 1, (int) kMaxPlayers) - 1].let_go;
}
bool          PauseFor(int player) {
    return player >= 2 && player <= kMaxPlayers && !(player >= 3 && Mutated("townpause_partner_only"));
}

// The body slot a record's player's view runs in: players 3-6 their own, player 2's the partner slot (the one in scope).
int OwnSlotFor(int player) {
    // (R3 S11, Jep 11-28: player 1's by number, player 2's slot, the one CurSlot() gave: each caller opens it outside any scope)
    return player > 1 && player <= kMaxPlayers ? BodySlotOf(player) : coop::BesidePlayer().slot(); // (coop-onepath S5: BesidePlayer's, was player 2's)
}

// coop-stage4 4b (Jep, 2026-11-07: town menus local for both players, always): his battle menu from his Triangle in the linked
// town runs as hers does, on his copy alone. The press (his agreed pad) sets his in-menu bit (town + local) on every copy and the
// town stays in its walk on every copy (Toan stands: the bit routes his pad to nothing, netplay's stage 3a); his copy starts the
// engine (retail's BattleMenuInit for the town, its own globals, pad and the town menu allocator, as hers), its writes as pokes
// and its random numbers its copy's own. Its close is one command (kCmdMenu) carrying his map jump (and indoors the room's way
// out), taken on every copy on its tick, as retail's close takes TownMapJump. The menus retail opens for him by itself (the bag's
// overflow, an event's goto_menu other than the battle menu) stay retail's mode. DC_COOP_MUTATE=p1townmenu_lockstep (twin):
// his menu is retail's mode on both copies, as before.
// coop-stage4 r6: now those too. The bag's overflow is his battle menu (its close clears the flag on every copy, retail's close, by the
// command). A keeper's shop (goto_menu) is retail's own init (EdInitModeFinish) and loop (CommonShopLoop) on his copy alone; that
// loop steps and draws in one call, so it runs where his menu draws, over the town. Its writes go as pokes, the stock and the game
// flags with the status (coop_fullmenu's LocalWrites). The menus a talk's script opens inside the talk (Use Item, names, the
// world map, fishing) are the opener's copy's too, in the event's own step (coop_scriptmenu.cpp). DC_COOP_MUTATE=retailmenu_lockstep (twin): as before, retail's mode.
bool          IsShop(int kind) { return kind == ED_MENU_SHOP || kind == ED_MENU_UNK_4; }
// The player whose engine it is, so a copy asks "is it mine" by the engine, not by a player number (the n-player lint).
constexpr int kHisPlayer = 1;
// R3 S6b (r3-design.md 8.2, Jep 11-27): his engine is his record, g_owns[0], beside every other player's (it was a record of its own,
// g_his, with its count a global): one record per player, players 1-6, read by the same rules (CoopTownMenuRunsFor, RunsLocalHere,
// the session's reset, the merge's park). Meaning only: player 1's record was unused.
Own &HisRecord() {
    return g_owns[PlayerSlot(kHisPlayer)];
}
#define g_his HisRecord()
#define g_his_bit_ticks g_his.bit_ticks // ticks his town bit has been set (every copy alike: the state set's PauseSync carries it)
// coop-menustays (Jep's rule, merge-no-wait mirrored for leaving: someone else coming or going never touches the player who is there): his
// local engine open on his copy as the link goes down (the other player quit, closed, dropped or left town): it runs on, alone, his own
// controller its pads, the world's pad at rest under it (NetplayPad), its close as alone commands apply. Before, HisTick ended it ("the town
// changed") and he lost the page he was on. DC_COOP_MUTATE=his_menu_ends_alone (twin): ended, as before.
// v03pt2 G9 (item 9 as one rule, the round-2 review): someone else leaving never ends a player's own town menu or pause. When the link
// goes down under it on its own copy (the others left the town, quit or dropped), a player's open local engine or its pause goes on
// alone, its own controller its pad (NetplayAgreedPad: the copy's own player's pad with no link, the solo tick's while it records), till
// its own Circle or Start, its own map change or its own leaving. One predicate for players 1-6 (it was HisAlone for player 1's menu and
// PlayerAlone for players 2-6's menus, and no pause at all: her pause stayed paused with no pad to end it).
// DC_COOP_MUTATE=his_menu_ends_alone / her_menu_ends_alone (twins): ended, as before, for player 1 / players 2-6.
bool GoesOnAlone(int player) {
    if (player < 1 || player > kMaxPlayers) {
        return false;
    }
    const Own &own = g_owns[player - 1];

    return ((own.on && own.local_engine) || own.paused) && !NetplayLinkUp() && coop::OwnPlayer() == coop::PlayerFromWire(player) && mode == kTownMode &&
           MapNo == own.map && !Mutated(player == kHisPlayer ? "his_menu_ends_alone" : "her_menu_ends_alone");
}
bool HisAlone() {
    return GoesOnAlone(kHisPlayer);
}
bool          HisHere() { return coop::LinkPlayer() == coop::kHost || HisAlone(); }
int           g_his_flag = 0;         // his engine's page state (BattleMenuFlag) as it last stepped, for the log
bool          g_his_was_alone = false; // coop-menustays: his engine last stepped alone (for its line)
COOP_LOCAL(g_his_was_alone, "a log's: his engine last stepped alone (his copy's)");
bool          g_his_ran_alone = false; // coop-menustays: his engine open has run alone since it opened (parked at a join's resync, as a carried one)
COOP_LOCAL(g_his_ran_alone, "his copy's: his local engine ran alone since it opened, till it closes");
COOP_LOCAL(g_his_flag, "a log's: his engine's page state as it last stepped (his copy's)");
int           g_his_close_code = 0;   // his closed engine's close code for the command (jump + 1, 0 none; kRoomOut: the room left)
COOP_LOCAL(g_his_close_code, "his copy's: his local engine's close code, till his close command carries it");
int           g_his_jump = -1;        // his close command's map jump, every copy, till the town (or the room) takes it
COOP_SHARED(g_his_jump); // R2 5c (Jep 11-28): set by his close command on every copy, taken by the town later
bool          g_his_room_out = false; // indoors: the room left with it (retail's SetInteriorOutFlag from the menu)
COOP_SHARED(g_his_room_out); // R2 5c: as g_his_jump
constexpr int kRoomOut = 0x10000;
constexpr int kClearOver = 0x20000; // coop-stage4 r6: his battle menu's close (retail's EdClearItemOverFlag)
constexpr int kCloseJump = 0xFFFF;  // (his map jump + 1, 0 none)
COOP_BITS_APART("his close command's code", kCloseJump, kRoomOut, kClearOver); // coop-v04-flagbits

// coop-stage4 (Jep, 2026-11-07: town menus local for both players, always): linked with local menus on, her menu's engine runs on
// her copy alone. Her Triangle (her agreed pad: every copy sees it on one tick) sets her in-menu bit on every copy (town + local)
// and starts the engine on hers; its writes to the party status go out as pokes (FullMenuWritesBegin), its random numbers are
// her copy's own (DrawRng), and its close is one command (kCmdMenu with her map jump) that lets go of her pad and takes her out
// of town on every copy on its tick. Every simulation read of "her menu open" reads the bit (HerMenuOpen). The other copy no
// longer steps or draws her menu out of sight. DC_COOP_MUTATE=townmenu_lockstep (twin): her menu stepped on every copy, as before.

// coop-stage4 4c (Jep, 2026-11-06/07: a merge lands at once, neither player waits, the menu stays open): apart a town menu is retail's
// mode on its copy. As a merge comes, the sender's goes on as its local engine (its pack, globals and pad are the ones in place:
// the town back in its walk, the bit in the state set), so it stays exactly where it is. The taker's cannot: the state set replaces
// the texture table and the menu's work memory, so it closes as the link starts and opens again on its page once the copy has
// landed (g_reopen).
// (coop-foldtalks, v0.3 same rules: every player's, players 3-6's own engines by OwnFor; was players 1 and 2's alone)
int  g_reopen[kMaxPlayers] = {-1, -1, -1, -1, -1, -1}; // the page each player's parked menu opens again on (-1 none)
COOP_LOCAL(g_reopen, "this copy's own: its player's parked menu page (parked by its own link, opened again on its copy alone)");
bool g_carried = false;      // a sender's menu goes on through the merge's own ticks (no session reset ends it)
COOP_LOCAL(g_carried, "this copy's own: its local menu carried through a merge (the sender's copy alone)");

bool LocalOn() {
    return FullMenuLocalOn() && !Mutated("townmenu_lockstep");
}

// The merge's own ticks: linked, still apart (Linked() is false until the two copies step alike).
bool MergeUnderWay() {
    return NetplayLinkUp() && CoopWorldsPairApart() && mode == kTownMode;
}

// Her menu open as the simulation knows it: the bit, local; her engine, in the lockstep.
bool HerMenuOpen() {
    return LocalOn() ? PlayerInMenu(MenuOwnPlayer(), kActorMenuTown) : g_own.on; // (coop-six5 N4: the record's player)
}

CUserStatus *Status() {
    return UserStatus != nullptr ? UserStatus : SaveData != nullptr ? (CUserStatus *) SaveData->GetDngStatus() : nullptr;
}

// coop-inbuild: inside a building too, once her character is placed in it.
// coop-atlamenu: or still apart in a catch-up's ticks that both copies step (his long load as he comes back to her town: her
// menu and pause were refused all through it). DC_COOP_MUTATE=catchupmenu_apart (the twin): apart is never linked, as before.
bool Linked() {
    float at[3];

    return Enabled() && coop::LinkPlayer().has() && mode == kTownMode && (EdInteriorFlag == 0 || CoopTownIndoorPose(at)) &&
           (!CoopWorldsPairApart() || (NetplayStepsAlike() && !Mutated("catchupmenu_apart"))); // (R1 11-27: the schedule's window)
}

// The town (or the room) walks: player 1 is in none of his own modes, so her menu may open.
bool TownWalks() {
    return EdInteriorFlag == 0 ? ::GameMode == ED_MODE_WALK : CoopTownIndoorWalks();
}

// coop-pausegeo (Jep's playtest, 2026-10-25: "P2 can't pause when P1 is in georama"): his Georama (its edit, its menu
// and his pause from it) is never a pause of hers to wait out; her Start pauses her beside it. Outdoors only (a house has
// no Georama). DC_COOP_MUTATE=p2pause_notingeorama: her Start waits for his walk, menu or pause, as before (twin).
bool HisGeorama() {
    return EdInteriorFlag == 0 && !Mutated("p2pause_notingeorama") &&
           (::GameMode == ED_MODE_GEORAMA || ::GameMode == ED_MODE_GEORAMA_MENU_INIT || ::GameMode == ED_MODE_GEORAMA_MENU ||
            ::GameMode == ED_MODE_RETURN_MENU_GEORAMA);
}

// A town menu of player's may open or go on: linked in town, menus on, and its own player's walker shown on this side of a door (player 1's: any
// other player's, TownWalkerShown). coop-a3-townmenu (same rules, found by A3's typing): it read the link's pair partner's body (player 2's)
// whoever's menu it was, by the scope it was called in: player 1's had none, so with player 2 gone (quit) or in a house his Triangle in a
// town of three opened retail's menu in the lockstep, on player 3's copy too, and player 3's own Triangle opened nothing (test_townpause's
// gone-partner row). DC_COOP_MUTATE=townmenu_pair_body (twin): the pair partner's body, as before.
bool Allowed(coop::MaybePlayer player) {
    return Linked() && MenusOn() && !Mutated("p2townmenu_off") &&
           (Mutated("townmenu_pair_body") ? TownPartnerShown(nullptr, nullptr) : player.has() && TownWalkerShown(player.get()));
}

// Her pad on the game pad's first port, as it is now and as it was the tick before (Down reads the change).
void SetPortOne(CGamePad &pad, const InputPadState &now, const InputPadState &before) {
    PAD_DATA *data = reinterpret_cast<PAD_DATA *>(&pad); // pad[0], pad[1], previous_pad[0], previous_pad[1]

    for (int i : {0, 2}) {
        const InputPadState &from = i == 0 ? now : before;
        PAD_STATUS          &to = data[i].input.status;

        to.button = from.buttons & 0xFFFF;
        to.left_x = from.left_x;
        to.left_y = from.left_y;
        to.right_x = from.right_x;
        to.right_y = from.right_y;
    }
}

int PartnerMember() {
    int member = -1;

    return TownPartnerShown(nullptr, &member) ? member : -1;
}

// Around a town menu engine's step and draw: its player's member is the party's current one (the menu's character pages, portrait and
// model read cur_chara), and players 2-6's bag the party's.
// v0.3 playtest 2 item 7 (Jep 11-30: "P1s inventory screen is showing toan even though P1 chose ruby on the lobby screen"; never-see-Toan):
// retail's town init makes the game's player Toan (editloop.cpp: cur_chara = 0), and only players 2-6's engines put their member in place,
// so player 1's engine opened on Toan's pages while he played Ruby. Now one rule for players 1-6: player 1's is his own member
// (TownMemberOf(0): the one he plays, Toan when none); his bag is the game's pack already. DC_COOP_MUTATE=p1menu_toan (twin): player 1's
// engine shows the game's player (Toan in town), as before.
// coop-p12sweep2 (review round 2, the class "the other player is player 2's"): players 2-6's member was the pair partner's town body's
// (PartnerMember) and their bag player 2's by number (MenuSwapBag(2)): player 3's Items page opened on player 2's bag (its uses and throws
// on hers). Now the engine's own player's member (TownMemberOf, the members' word) and bag. DC_COOP_MUTATE=townmenu_bag_two (twin): the pair
// partner's member and player 2's bag, as before.
static bool BagTwo() {
    return Mutated("townmenu_bag_two");
}

int ViewMember(int player) {
    if (player != kHisPlayer && BagTwo()) {
        return PartnerMember();
    }
    if (player == kHisPlayer && Mutated("p1menu_toan")) {
        return -1;
    }
    return ShownMember(player); // (v0.3 playtest 2 item 7's one rule, players 1-6: the member it plays, Toan only when played)
}

void ViewBegin(Own &engine, int player) {
    CUserStatus *status = Status();
    const int    member = ViewMember(player);

    engine.chara = -1;
    if (status == nullptr || member < 0) {
        return;
    }
    engine.chara = status->cur_chara;
    status->cur_chara = (s8) member;
    if (player != kHisPlayer) {
        // (v03pt2 item 9: apart on her own copy the split already put her bag in the game's pack (CoopWorldsBagsSwapped): not swapped again,
        // as the floor's menus read it, coop_fullmenu's poke view)
        engine.bag_swapped = MenuP2BagInPack() == CoopWorldsBagsSwapped() || Mutated("her_menu_ends_alone") ? MenuSwapBag(BagTwo() ? 2 : player) : false; // (the twin: player 2's bag by number)
        // (a row's word: whose bag this menu's pack holds, once an open)
        COOP_LOCAL_FN(log) static int said_bag[kMaxPlayers] = {};
        const int  holds = engine.bag_swapped ? MenuBagInPackPlayer() : CoopWorldsBagsSwapped() ? coop::PlayerToWire(coop::LinkedAs()) : 1; // (the town menus' records are by number)

        if (player >= 1 && player <= kMaxPlayers && said_bag[player - 1] != holds) {
            said_bag[player - 1] = holds;
            std::fprintf(stderr, "coop-townmenu: player %d's menu has player %d's bag in the pack at link tick %lld\n", player, holds, (long long) NetplayLinkTick());
        }
    }
    if (COOP_LOCAL_FN(log) static bool said[kMaxPlayers] = {}; player >= 1 && player <= kMaxPlayers && !said[player - 1]) {
        said[player - 1] = true;
        std::fprintf(stderr, "coop-townmenu: player %d's menu shows member %d (the game's player is %d)\n", player, member, engine.chara);
    }
}

void ViewEnd(Own &engine) {
    CUserStatus *status = Status();

    if (engine.chara < 0 || status == nullptr) {
        return;
    }
    status->cur_chara = (s8) engine.chara;
    if (engine.bag_swapped) {
        MenuSwapBagBack(); // (the bag ViewBegin put in: its player's)
        engine.bag_swapped = false;
    }
    engine.chara = -1;
}

// Her menu in place around its init, step and draw: its globals (the ones in place aside), the town menu allocator over
// its own buffer, her pad as the game pad, her member and bag. HerOut puts all back.
// coop-stage4 4b: an engine's in and out, hers (g_own) or his (g_his): its globals, allocator and pad; her member and bag hers.
// coop-townally: the player whose town menu engine is in place now (its step and draw), 0 none: the Allies page's picker.
int g_engine_player = 0;
COOP_LOCAL(g_engine_player, "a call's: the player whose engine steps now, 0 again after it");

void EngineIn(Own &engine, int player) {
    g_engine_player = player;
    MenuStateSave(engine.aside);
    MenuStateLoad(engine.state);
    std::swap(EdMenuBuffer, engine.alloc);
    std::swap(GamePad, engine.pad);
    MenuCameraSwap(engine.camera); // coop-stabfix2: its pages' camera its own, the world's kept
    ViewBegin(engine, player); // (v0.3 playtest 2 item 7: every player's, 1-6)
    if (player != kHisPlayer) { // (coop-six5 N4: players 2-6)
        g_in_hers = true;
    }
}

void EngineOut(Own &engine, int player) {
    g_engine_player = 0;
    if (player != kHisPlayer) {
        g_in_hers = false;
    }
    ViewEnd(engine);
    MenuCameraSwap(engine.camera);
    std::swap(GamePad, engine.pad);
    std::swap(EdMenuBuffer, engine.alloc);
    MenuStateSave(engine.state);
    MenuStateLoad(engine.aside);
}

void HerIn() {
    EngineIn(g_own, MenuOwnPlayer());
}

void HerOut() {
    EngineOut(g_own, MenuOwnPlayer());
}

// An agreed pad into its engine's game pad: its whole update (the menu mode's stick to d-pad, the repeats), or (the twin)
// copied in as before.
void FeedPadTo(Own &engine, const InputPadState &now) {
    if (Mutated("townmenu_rawpad")) {
        SetPortOne(engine.pad, now, engine.before);
    } else {
        PadUpdateFrom(engine.pad, now);
    }
    engine.before = now;
}

void FeedPad(const InputPadState &now) {
    FeedPadTo(g_own, now);
}

void DeleteOwnBlocks() {
    int        count = 0;
    const int *blocks = MenuSecondBlocks(&count);

    for (int i = 0; i < count; i++) {
        TexManager.DeleteTextureBlock(blocks[i]);
    }
}

// The other menu open long enough for this one to open beside it (half a second: its pictures have loaded on both
// copies alike), or not open at all.
bool BesideOk(bool other_open, int other_ticks) {
    return !other_open || (!Mutated("townmenuboth_off") && other_ticks >= 30);
}

// DC_COOP_MENUDEBUG (coop::Debug in coop_menu): the menu draws, shown on this copy or out of sight, each second.
int g_draws[2][2] = {}; // [his, hers][shown, hidden]
COOP_LOCAL(g_draws, "this copy's drawing: what it drew and how (presentation)");

void CountDraw(int whose, bool hidden) {
    COOP_TEST_SWITCH(bool, debug, TestEnv("DC_COOP_MENUDEBUG") != nullptr);
    COOP_LOCAL_FN(log) static int        n = 0;

    g_draws[whose][hidden ? 1 : 0]++;
    if (debug && ++n % 60 == 1) {
        std::printf("coop-townmenu: draws on player %d's copy: his menu shown %d hidden %d, hers shown %d hidden %d\n", coop::LinkPlayer().n(),
                    g_draws[0][0], g_draws[0][1], g_draws[1][0], g_draws[1][1]);
    }
}

void HiddenBegin() {
    if (g_hidden == gfx::kNullTexture) {
        g_hidden = gfx::CreateRenderTarget(640, 480, true);
    }
    g_previous = gfx::CurrentRenderTarget();
    gfx::SetRenderTarget(g_hidden);
    g_hidden_on = true;
}

void HiddenEnd() {
    if (g_hidden_on) {
        gfx::SetRenderTarget(g_previous);
        g_hidden_on = false;
    }
}

// coop-saveload (DC_COOP_MENUDEBUG): the save screen as a menu has it in place (its chooser and choice, its page's
// state, the save screen's mode and step), logged on a change for each menu; and where each menu's save screen is drawn.
bool SaveScreenUp() {
    return dc::battlemenu::BattleMenuQuitConfirmActive() || BattleMenuFlag == BTLMENU_STATE_SAVE || BattleMenuFlag == BTLMENU_STATE_SAVE_OPEN ||
           BattleMenuFlag == BTLMENU_STATE_SAVE_CLOSE;
}

// R3 lane C (Jep 11-28, test_six5's player 3 save red at tick 180): a row for every player, 1-6. It held two rows, and player 3's menu
// (NoteSaveScreen(MenuOwnPlayer())) wrote its row past them over the statics the link put next: coop_useprompt's g_who (a shared cursor, the
// registry's sum since R2) took the save screen's mode, -1, on that copy alone, and g_script_choice the rest. (Only with DC_COOP_MENUDEBUG.)
void NoteSaveScreen(int whose) {
    COOP_TEST_SWITCH(bool, debug, TestEnv("DC_COOP_MENUDEBUG") != nullptr);
    COOP_LOCAL_FN(log) static int        last[kMaxPlayers][6];
    static const bool unset = [] { std::memset(last, 0xFF, sizeof last); return true; }(); // (every row -1: nothing logged yet)

    (void) unset;
    if (!debug || whose < 1 || whose > kMaxPlayers) {
        return;
    }

    const bool chooser = dc::battlemenu::BattleMenuQuitConfirmActive();
    const bool up = SaveScreenUp() && !chooser;
    const int  now[6] = {chooser ? 1 : 0, chooser ? *dc::battlemenu::BattleMenuQuitConfirmChoicePtr() : -1, (int) BattleMenuFlag,
                         up ? (int) ::SaveMenu.mode : -1, up ? (int) ::SaveMenu.key_no : -1, up ? (int) ::SaveMenu.file_no : -1};

    if (std::memcmp(now, last[whose - 1], sizeof now) != 0) {
        std::memcpy(last[whose - 1], now, sizeof now);
        std::printf("coop-saveload: player %d's menu: chooser %d choice %d state %d save mode %d step %d file %d\n", whose, now[0], now[1],
                    now[2], now[3], now[4], now[5]);
    }
}

int g_save_draws[2][2] = {}; // [his, hers][shown, hidden]
COOP_LOCAL(g_save_draws, "this copy's drawing: what it drew and how (presentation)");

void CountSaveDraw(int whose, bool hidden) {
    COOP_TEST_SWITCH(bool, debug, TestEnv("DC_COOP_MENUDEBUG") != nullptr);
    COOP_LOCAL_FN(log) static int        n = 0;

    if (!SaveScreenUp()) {
        return;
    }
    g_save_draws[whose][hidden ? 1 : 0]++;
    if (debug && ++n % 30 == 1) {
        std::printf("coop-saveload: save screens drawn on player %d's copy: his shown %d hidden %d, hers shown %d hidden %d\n",
                    coop::LinkPlayer().n(), g_save_draws[0][0], g_save_draws[0][1], g_save_draws[1][0], g_save_draws[1][1]);
    }
}

// coop-menubackdrop (Jep's 2026-10-28 online playtest: "when P2 opens the weapons menu after leaving the mayor's house,
// the menu background still shows the inside of the house"): her menu's pages draw parts of the game's still frame
// ("frame_image", the Weapons page's side bands), which only the walk's own menu kept (EdInitModeFinish), so hers showed
// whatever was kept last. Her copy keeps her screen's frame before her menu as she opens it (the town's step takes it
// from the frame before, EdSaveFrameImageTask). The still is drawing only: no lockstep state.
void KeepStill(int player = 2) {
    if (coop::LinkPlayer() != coop::PlayerFromWire(player)) {
        return;
    }
    if (CTexture *still = TexManager.GetTexture("frame_image", -1)) {
        EdSaveFrameImage(*still);
        std::fprintf(stderr, "coop-townmenu: player %d's menu keeps %s screen's still (town mode %d, indoors %d)\n", player, player != kHisPlayer ? "her" : "his",
                     (int) ::GameMode, EdInteriorFlag != 0 ? 1 : 0);
    }
}

void End(const char *why) {
    g_own.on = false;
    if (!g_local_engine) {
        LetGoOf(2) = NetplayLinkTick(); // coop-menucross (a local one's: its close command, on every copy)
    }
    g_local_engine = false;
    DeleteOwnBlocks();
    std::printf("coop-townmenu: player %d's menu closes (%s) after %d ticks\n", MenuOwnPlayer(), why, g_own.ticks);
}

// coop-stage4 4b: his menu local (g_his above).
bool HisLocalOn() {
    return LocalOn() && !Mutated("p1townmenu_lockstep");
}

bool HisLocalMenu() {
    return HisLocalOn() && PlayerInMenu(1, kActorMenuTown);
}

void HisEnd(const char *why) {
    g_his.on = false;
    g_his.local_engine = false;
    g_his_ran_alone = false;
    std::printf("coop-townmenu: player 1's menu closes (%s) after %d ticks\n", why, g_his.ticks);
}

// Every copy, each town tick: his bit's count and (DC_COOP_DEBUG) where both stand under it; his copy steps his engine.
void HisTick() {
    // coop-stage4: retail's save screen opens with EditSave (the town's live Georama and clock into the SaveData), now on the
    // saver's copy alone. That state is every copy's alike, so while a town menu runs local every copy writes it each tick
    // before the menus step: the saver's own call then changes nothing the others lack.
    // (coop-p1parts: a parts menu has the Save page too; coop-six5: players 3-6's own town menus as player 2's)
    bool a_menu = CoopPartsMenuLocalOpen();

    for (const coop::PlayerNum player : coop::Players()) {
        if (a_menu) {
            break;
        }
        a_menu = PlayerInMenu(player, kActorMenuTown | kActorMenuLocal);
    }
    if (LocalOn() && Linked() && pEditGround != nullptr && a_menu) {
        EditSave();
    }
    g_his_bit_ticks = PlayerInMenu(1, kActorMenuTown) ? g_his_bit_ticks + 1 : 0;
    if (HisLocalMenu() && CoopDebug() && g_his_bit_ticks % 30 == 1) {
        float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        float toan[4] = {0.0f, 0.0f, 0.0f, 1.0f};

        TownPartnerShown(at, nullptr);
        if (Chara != nullptr) {
            Chara->GetPosition(toan);
        }
        std::printf("coop-townmenu: player 1's menu open, player 2 at (%.1f %.1f), Toan at (%.1f %.1f), %d ticks%s (page state %d)\n", at[0], at[2], toan[0],
                    toan[2], g_his_bit_ticks, g_his.on ? ", its engine here" : "", g_his_flag);
    }
    if (!g_his.on) {
        return;
    }
    const bool alone = HisAlone();

    if ((!Linked() && !MergeUnderWay() && !alone) || MapNo != g_his.map) {
        EngineHandKeep(kHisPlayer); // coop-forcedclose
        HisEnd("the town changed");
        return;
    }
    g_his_ran_alone = g_his_ran_alone || alone;
    if (alone != g_his_was_alone) {
        g_his_was_alone = alone;
        std::printf("coop-townmenu: player 1's menu goes on %s at page %d after %d ticks\n", alone ? "alone (the link is down)" : "linked again", g_his.page,
                    g_his.ticks);
    }

    InputPadState pad;

    if (!NetplayMenuPad(coop::kHost, pad) && !(alone && NetplayAgreedPad(coop::kHost, pad))) {
        EngineHandKeep(kHisPlayer); // coop-forcedclose
        HisEnd("no player 1");
        return;
    }
    g_his.ticks++;

    WriteGuardMenu guard("his town menu step"); // coop-guard (a test's: DC_QA_WRITE_GUARD)
    SoundOwner     sound(1); // coop-menuse
    DrawRng        rng;      // its random numbers this copy's own
    const int      jump_before = MenuMapJumpMode;
    const int  out_before = GetInteriorOutFlag();

    FeedPadTo(g_his, pad);
    if (IsShop(g_his.kind)) {
        return; // (its loop steps and draws in one call: HisDraw)
    }
    EngineIn(g_his, 1);
    MenuMapJumpMode = -1; // (retail's menu step, editloop)
    FullMenuStepping(1);
    FullMenuWritesBegin(true);
    CoopPerfTimedPart step_part("the town menu's step"); // coop-firstopen
    int open = BattleMenuCursor();
    FullMenuWritesEnd();
    FullMenuStepping(0);
    if (open != 0 && EdInteriorFlag != 0 && CoopTownRoomMenuTestClose()) { // (coop-roommenu's test hook, as the room's menu step)
        open = 0;
    }
    // (coop-v04-townout's test hook DC_COOP_TEST_ROOM_MENU_OUT=1: his menu's way out of the room at its 30th tick, as players 2-6's: HerEngineStep)
    if (static const char *room_out = TestEnv("DC_COOP_TEST_ROOM_MENU_OUT");
        room_out != nullptr && std::atoi(room_out) == 1 && open != 0 && g_his.ticks == 30 && EdInteriorFlag != 0) {
        std::fprintf(stderr, "coop-townmenu: test: player 1's menu picks the room's way out at link tick %lld\n", (long long) NetplayLinkTick());
        std::fflush(stderr);
        MenuMapJumpMode = 0;
        SetInteriorOutFlag(1);
        open = 0;
    }
    const int  page = MenuSelect[1];
    const int  jump = MenuMapJumpMode;
    const bool room_out = EdInteriorFlag != 0 && GetInteriorOutFlag() != 0;
    g_his_flag = (int) BattleMenuFlag;
    NoteSaveScreen(1);
    EngineOut(g_his, 1);
    MenuMapJumpMode = jump_before; // (the close command sets them on every copy)
    SetInteriorOutFlag(out_before);

    if (page != g_his.page) {
        std::printf("coop-townmenu: player 1's menu at page %d (was %d) after %d ticks\n", page, g_his.page, g_his.ticks);
        g_his.page = page;
    }
    if (open == 0) {
        HisEnd("closed");
        g_his_close_code = (jump >= 0 ? jump + 1 : 0) | (room_out ? kRoomOut : 0) | kClearOver;
        if (jump >= 0 || room_out) {
            std::fprintf(stderr, "coop-townmenu: player 1's menu picks map %d%s on his copy\n", jump, room_out ? " (out of the room)" : "");
        }
    }
}

// coop-stage4 r6: a shop's one call (step and draw), an engine's: its own writes as pokes. True when it closed.
bool ShopCall(Own &engine, int player) {
    WriteGuardMenu guard(player == 1 ? "his shop" : "her shop"); // coop-guard (a test's: DC_QA_WRITE_GUARD)
    const auto     render_info = mgRenderInfo; // (as HisDraw: its keeper's model sets its own view)
    DrawRng    rng;

    MenuOverWorldDepth(player);
    EngineIn(engine, player);
    FullMenuStepping(player);
    FullMenuWritesBegin(true);
    TestShopLayStep(player); // coop-forcedclose (a test's)
    const bool closed = CommonShopLoop() != 0;
    FullMenuWritesEnd();
    FullMenuStepping(0);
    EngineOut(engine, player);
    mgRenderInfo = render_info;
    return closed;
}

// coop-pt1108 (Jep's 11-08 shot, not reproduced yet: the Atla page's cards, pictures and chips gone, its labels there): a line when its picture block, entered, holds no pictures, for the next playtest's log.

static void AtlaBlockCheck() {
    COOP_LOCAL_FN(log) static bool said = false;
    const bool  empty = AtoraTextureEnterFlag != 0 && TexManager.GetTexture(const_cast<char *>("sozai"), AtoraTextureReadBlock) == nullptr;

    if (empty != said) {
        said = empty;
        std::fprintf(stderr, "coop-townmenu: the Atla page's picture block %d %s at link tick %lld (town mode %d, clock %.2f)\n", AtoraTextureReadBlock, empty ? "holds no pictures" : "has its pictures",
                     (long long) NetplayLinkTick(), (int) ::GameMode, (double) NowTime);
    }
}

// coop-pt1108 (Jep's 11-08 playtest: the battle menu's Georama Parts page: half the screen frozen, its bands lit differently): retail's pages draw pieces of the
// still "frame_image" over themselves (the Atla page's right half and its top and bottom bands, the Weapons page's bands), which match only a backdrop that is that
// still at retail's dim (FrameImageDraw at 0x40). Over the live town the still was the one kept as the menu opened. So here it is the town as just drawn, every frame,
// before the dim, and the dim is retail's half. Drawing only.
const spRGBA *KeepLiveStill() {
    AtlaBlockCheck();
    static const spRGBA kDim = {0x00, 0x00, 0x00, 0x40};
    static const spRGBA kDimOld = {0x00, 0x00, 0x00, 0x50};

    MenuStillFromScreen(); // (coop-swapmenulook: shared with the floor's menus)
    return &kDim;
}

// coop-crashmenuchar: every 60 of his menu's draws, how many had his Items page's character built (the model MenuCharaPolyDraw steps and
// draws) and where its work area lies: inside the world's read_buffer (retail's span, which the town's loads read into while it runs on)
// or outside it. With his engine's globals in place.
void ModelDrawTally() {
    COOP_LOCAL_FN(log) static int draws = 0;
    COOP_LOCAL_FN(log) static int built = 0;

    draws++;
    built += MenuExTextureReadFlag == MENU_EX_TEX_READY && MenuExCashBuffer.base != nullptr ? 1 : 0;
    if (draws < 60) {
        return;
    }
    const auto      *read = reinterpret_cast<const unsigned char *>(read_buffer);
    const std::ptrdiff_t past = MenuExCashBuffer.base - read;
    const bool       inside = MenuExCashBuffer.base != nullptr && past >= 0 && past < std::ptrdiff_t{0x3A2E0} * 16;

    std::fprintf(stderr, "coop-townmenu: his menu's character model built in %d of %d draws, chara %d, its work area %s the world's read buffer\n", built, draws,
                 ItemMenuMode.chara, MenuExCashBuffer.base == nullptr ? "not set, so outside" : inside ? "inside" : "outside");
    draws = 0;
    built = 0;
}

// His engine's draw over the live town, his copy: the town dimmed under it, as under hers.
void HisDraw() {
    if (IsShop(g_his.kind)) {
        SoundOwner sound(1);

        CountDraw(0, false);
        g_drawing_his = true;
        const bool closed = ShopCall(g_his, 1);
        g_drawing_his = false;
        if (closed) {
            HisEnd("closed");
            g_his_close_code = 0;
        }
        return;
    }
    COOP_LOCAL_FN(log) static int          dims = 0;
    WriteGuardMenu      guard("his town menu draw"); // coop-guard (a test's: DC_QA_WRITE_GUARD)
    SoundOwner          sound(1);
    DrawRng             rng;

    spRGBA *dim = const_cast<spRGBA *>(KeepLiveStill());
    if (Mutated("menulook")) { // coop-swapmenulook: retail's dim (fade and all) comes with the menu's draw (MenuBackdrop)
        set2DSpriteC4(Vif1Packet, CRect_i_(0, 0, 640, 512), dim, dim, dim, dim);
        MenuOldFillTrace(dim->a);
    }
    if (++dims % 60 == 1) {
        std::printf("coop-townmenu: player 1's menu over the live town, dimmed (%d draws)\n", dims);
    }
    // The menu's draw sets its own projection and view (MenuWorldTrans) in the render info the next tick's clip tests read in a
    // room (netplay's view part): on his copy alone now, so the room's are put back after it. DC_COOP_MUTATE=hisdraw_view (twin):
    // left, as the first local draw had it.
    const auto render_info = mgRenderInfo;

    MenuOverWorldDepth(1); // coop-menudepth
    CountDraw(0, false);
    EngineIn(g_his, 1);
    CountSaveDraw(0, false); // (its save screen's state is the engine's own)
    FullMenuWritesBegin(false); // the draw shows its own edits too
    g_drawing_his = true;
    CoopPerfTimedPart draw_part("the town menu's draw"); // coop-firstopen
    BattleMenuDraw();
    g_drawing_his = false;
    ModelDrawTally();
    FullMenuWritesEnd();
    EngineOut(g_his, 1);
    if (!Mutated("hisdraw_view")) {
        mgRenderInfo = render_info;
    }
}

} // namespace

static void HisEngineStart(int page);
static void HerEngineStart(const InputPadState &pad, bool local, bool beside, int page, int kind = ED_MENU_BATTLE);
static void HerEngineStep(const InputPadState &agreed);

// coop-crashmenuchar (soak seed 51117109, the host's crash in MenuCharaPolyDraw -> CCharacter::Step -> SetMotionEX after the time of
// day's event with his menu on its Items page): retail's InitWorkBuffer puts the town menu's work area (EdMenuBuffer, 0x3A2E0 quads) 1.5 MB
// before read_buffer, so its far end runs into read_buffer: the Items page's character pack and the model built after it sit there (his
// model at read_buffer + 80 KB). Retail stands the town while its menu is open, so nothing else reads a file then. Together the town runs
// on under every player's menu, and its loads read into read_buffer (the period's villagers, EdLoadVillager's LoadFile2): the model's
// motions were overwritten under the open page and its next step read a wild pointer. The menu works in a block of its own now, the
// same size, so the world's reads never meet it, whichever menu (his, a carried one, a shop) uses EdMenuBuffer.
unsigned char *CoopTownMenuWorkBuffer(unsigned char *retail) {
    static const char kMenuWorkArena = 0;

    if (Mutated("menuwork_readbuffer")) {
        return retail;
    }
    return ArenaBlock(&kMenuWorkArena, std::size_t{0x3A2E0} * 16);
}

void CoopTownNoteMenu(int menu_no) {
    g_p1_menu = menu_no;
}

// coop-menubackdrop: his menu opening beside hers keeps no still on her copy (it would be her open menu, under his
// hidden one); hers stays.
bool CoopTownMenuStillHere() {
    if (g_own.on && HerCopy() && Linked()) {
        std::fprintf(stderr, "coop-townmenu: player 1's menu keeps no still on player 2's copy (her menu open)\n");
        return false;
    }
    return true;
}

bool CoopTownP1Menu() {
    return Linked() && !Mutated("townmenu_shared") && g_p1_menu == ED_MENU_BATTLE &&
           (EdInteriorFlag == 0 ? ::GameMode == ED_MODE_MENU_INIT || ::GameMode == ED_MODE_MENU : CoopTownIndoorP1Menu()); // coop-inbuild
}

bool CoopTownDrawsRoomUnderMenu() {
    return EdInteriorFlag != 0 && HerCopy() && CoopTownP1Menu();
}

// coop-roommenu: his menu stepped with its draw in a room (not over the live room: she is in her own menu or pause), and
// her copy draws the room under it: the menu's draw set the menu's projection (MenuWorldTrans, 800) and the room drew with
// it, zoomed in on her screen. True when the room's projection is to be set again before the room's draw.
// DC_COOP_MUTATE=roommenu_zoom (twin): left, as before.
bool CoopTownRoomMenuProjection() {
    return CoopTownDrawsRoomUnderMenu() && !CoopTownP1MenuLive() && !Mutated("roommenu_zoom");
}

static bool HisMenuRunsLocal(int menu_no); // (below: CoopTownP1MenuOpensLocal's rule)

bool CoopTownMenuOpeningHolds() {
    // coop-stage4 r6: his local menu open: the walk opens nothing more (the overflow's flag stays set till its close).
    if (HisLocalMenu()) {
        return true;
    }
    // town36b (12-01: with players 1 and 2 or 3 pressing Triangle on one tick, his menu never opened: the walkers' menus step first, so
    // theirs had opened that tick and his press, a one-tick edge, was refused here and lost): the half second is for a menu that opens in
    // the lockstep beside another (its pictures loading alike on every copy). A menu of his that runs local is his copy's own, as each
    // walker's is theirs, and a walker's opens beside his local one at once (PlayerTownTick's beside): his opens beside theirs the same.
    // DC_COOP_MUTATE=his_local_menu_waits (twin): it waits (and the press is lost), as before.
    if (!Mutated("his_local_menu_waits") && HisMenuRunsLocal(goto_menu != 0 ? goto_menu : ED_MENU_BATTLE)) {
        return false;
    }
    // R3 S11 town (Jep 11-29): every walker's menu in its first half second, players 2-6 by their own records; it read player 2's
    // alone (the default scope). DC_COOP_MUTATE=menu_opening_two_only (twin): player 2's alone, as before.
    const int last = Mutated("menu_opening_two_only") ? kMenuPlayer : kMaxPlayers;

    for (int player = kMenuPlayer; player <= last; ++player) {
        OwnFor own(player);

        if (LocalOn() ? PlayerInMenu(player, kActorMenuTown) && !BesideOk(true, g_bit_ticks) : g_own.on && !BesideOk(true, g_own.ticks)) {
            return true;
        }
    }
    return false;
}

bool CoopP2TownMenuDrawing() {
    return g_drawing_hers;
}

void CoopTownMenuStepBegin() {
    // coop-downrevive: the Items page's Revival Powder on a member played apart (another world), as the local menus' step has it
    ApartReviveViewBegin(CoopTownMenuStepPlayer() > 0 ? CoopTownMenuStepPlayer() : coop::PlayerToWire(coop::LinkedAs()));
    g_his_sound.emplace(1);
    // DC_COOP_DEBUG: where player 2 stands while his menu is open, every 30 ticks (the tests read her walk).
    COOP_LOCAL_FN(log) static int ticks = 0;
    float      at[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    if (CoopDebug() && CoopTownP1Menu() && ++ticks % 30 == 1 && TownPartnerShown(at, nullptr)) {
        std::printf("coop-townmenu: player 1's menu open, player 2 at (%.1f %.1f)\n", at[0], at[2]);
    }
    g_p1_ticks = CoopTownP1Menu() ? g_p1_ticks + 1 : 0;
    // His menu's step draws (BattleMenuDraw in EdMenuMode): on her copy into the hidden target. Over the live town it
    // steps only, and draws after the town's frame (CoopTownP1MenuDraw).
    if (CoopTownP1MenuLive()) {
        return;
    }
    if (HerCopy() && CoopTownP1Menu()) {
        HiddenBegin();
    }
    if (CoopTownP1Menu()) {
        CountDraw(0, g_hidden_on);
        CountSaveDraw(0, g_hidden_on);
    }
}

// coop-downrevive test hook (DC_COOP_TEST_MENU_USE=<player>:<item>:<member>, as a local menu's): at the 30th step of that player's town menu
// (a player alone in its world: the game's own menu), the item from its bag on that member, as the Items page's portrait does (retail's
// ItemUseFunc, the bag's one taken when used). Once a process.
static void TestTownMenuUse(int owner) {
    static const char *use = TestEnv("DC_COOP_TEST_MENU_USE");
    COOP_LOCAL_FN(test) static int         steps = 0;

    // (":call" at its end: its steps count only once a call for help from apart has been heard here, so a copy apart, at its own pace,
    // uses it after the call it answers, whenever that comes)
    if (use == nullptr || std::atoi(use) != owner || UserStatus == nullptr || (std::strstr(use, ":call") != nullptr && !DeathMenuCallHeardApart()) ||
        ++steps != 30) {
        return;
    }
    const char *item_at = std::strchr(use, ':');
    const char *member_at = item_at != nullptr ? std::strchr(item_at + 1, ':') : nullptr;

    if (item_at == nullptr || member_at == nullptr) {
        return;
    }
    const int item = std::atoi(item_at + 1);
    const int member = std::atoi(member_at + 1);
    int       slot = -1;

    for (int i = 0; i < UserStatus->item_pack.num && i < 103 && slot < 0; i++) {
        slot = UserStatus->item_pack.item[i] == item ? i : -1;
    }
    const int before = UserStatus->hp[member];
    const int result = slot >= 0 ? ItemUseFunc(UserStatus, item, member, ITEM_USE_ON_CHARA, nullptr) : -1;

    if (result > 0 && result < 4) {
        UserStatus->item_pack.item[slot] = -1;
        UserStatus->item_pack.item_vol[slot] = 0;
        // DC_COOP_TEST_MENU_USE_THEN=ITEM: another item takes its place at once (a bag full again before what was used can come back)
        if (static const int then = TestEnvInt("DC_COOP_TEST_MENU_USE_THEN", 0); then > 0) {
            UserStatus->item_pack.item[slot] = (s16) then;
            UserStatus->item_pack.item_vol[slot] = (s16) ItemDataToHaveCopy(then);
        }
    }
    std::fprintf(stderr, "coop-localmenu: test: player %d's menu uses item %d (bag slot %d) on member %d: result %d, life %d -> %d (its town menu)\n", owner,
                item, slot, member, result, before, (int) UserStatus->hp[member]);
}

void CoopTownMenuStepEnd() {
    TestTownMenuUse(CoopTownMenuStepPlayer() > 0 ? CoopTownMenuStepPlayer() : coop::PlayerToWire(coop::LinkedAs())); // coop-downrevive (a test's)
    ApartReviveViewCheck(CoopTownMenuStepPlayer() > 0 ? CoopTownMenuStepPlayer() : coop::PlayerToWire(coop::LinkedAs())); // coop-downrevive
    ApartReviveViewEnd();
    HiddenEnd();
    g_his_sound.reset();
    if (CoopTownP1Menu()) {
        NoteSaveScreen(1);
    }
}

// coop-menuanim: his battle menu over the live town (Jep, 2026-10-24), linked and with player 2 in the town; the menu's
// step leaves out its draw (editloop) and the town draws walking under it on both copies (CoopTownDrawnMode).
// DC_COOP_MUTATE=p1menu_still: retail's still frame under it and the town held, as before (twin).
// coop-roommenu (Jep's 2026-10-28 online playtest, both in the mayor's house: P1's menu "zooms P2's camera in", stops the
// room and the mayor): in a room too, the room's menu mode (ED_IN_MODE_MENU, 7). DC_COOP_MUTATE=roommenu_still (twin): in
// a room his menu steps and draws as retail's, over its still frame, as before.
bool CoopTownP1MenuLive() {
    if (!CoopTownP1Menu() || Mutated("p1menu_still")) {
        return false;
    }
    // (indoors her shown state as her step left it this tick: the room's first step puts her body away)
    // (coop-a3-roomrule: any other player 2-6 shown on this side of the door, not the pair partner's body alone: CoopTownOtherPlayerShown)
    return EdInteriorFlag == 0 ? ::GameMode == ED_MODE_MENU && CoopTownOtherPlayerShown()
                               : CoopTownRoomModeNow() == 7 && CoopTownRoomPartnerShown() && !Mutated("roommenu_still"); // ED_IN_MODE_MENU
}

// coop-menuflash (Jep's 2026-10-27 playtest: "when P1 closes his menu, a blue flash shows on both screens"): the tick his
// live menu closes, editloop's step returns before its draw; it draws the town instead.
bool CoopTownMenuCloseFrame() {
    std::printf("coop-townmenu: player 1's menu closes over the live town: its close tick draws the town\n");
    return true;
}

// coop-clockblink (Jep's 2026-10-28 online playtest: "the HUD clock disappears for one frame on both screens, only when P1
// opens the menu"): retail's opening tick (MENU_INIT) hides the clock for the still frame it saves under the menu. That tick
// runs on both copies, and his menu now has the live town under it, so the clock came back the next tick: a one-frame
// blink on both. Her menu never enters MENU_INIT. Over the live town the clock stays; alone (the still frame) as retail.
// DC_COOP_MUTATE=clockblink (twin): hidden that tick, as before.
bool CoopTownMenuOpenKeepsClock() {
    if (!CoopTownP1Menu() || ::GameMode != ED_MODE_MENU_INIT || !CoopTownOtherPlayerShown() ||
        Mutated("p1menu_still") || Mutated("clockblink")) {
        return false;
    }
    std::printf("coop-townmenu: player 1's menu opens over the live town: the clock stays\n");
    return true;
}

bool CoopTownP1MenuDrawing() {
    return g_drawing_his;
}

void CoopTownP1MenuNoteFrame() {
    g_his_frame = CoopTownP1MenuLive() || (g_his.on && HisHere()); // coop-stage4 4b: or his local engine
}

void CoopTownP1MenuDraw() {
    if (!g_his_frame) {
        return;
    }
    if (g_his.on && HisHere()) { // coop-stage4 4b
        HisDraw();
        return;
    }

    SoundOwner sound(1); // coop-menuse

    if (!HisHere()) {
        HiddenBegin();
    } else {
        // The town under his menu dimmed, as under hers (CoopTownMenusDraw).
        COOP_LOCAL_FN(log) static int          dims = 0;

        spRGBA *dim = const_cast<spRGBA *>(KeepLiveStill());
        if (Mutated("menulook")) { // coop-swapmenulook: retail's dim comes with the menu's draw (MenuBackdrop)
            set2DSpriteC4(Vif1Packet, CRect_i_(0, 0, 640, 512), dim, dim, dim, dim);
            MenuOldFillTrace(dim->a);
        }
        if (++dims % 60 == 1) {
            std::printf("coop-townmenu: player 1's menu over the live town, dimmed (%d draws)\n", dims);
        }
        MenuOverWorldDepth(1); // coop-menudepth: the town's depth gone before his page's models
    }
    CountDraw(0, g_hidden_on);
    CountSaveDraw(0, g_hidden_on);
    g_drawing_his = true;
    CoopPerfTimedPart draw_part("the town menu's draw"); // coop-firstopen
    BattleMenuDraw();
    g_drawing_his = false;
    HiddenEnd();
}

bool CoopP2TownMenuOn() {
    return HerMenuOpen();
}

// coop-localmenu: each player's own town menu as this copy runs it (players past 2 have none of their own yet).
bool CoopTownMenuRunsFor(int player) {
    // (coop-six5 N4: players 2-6 each by its record)
    // (R3 S6b: every player's record by one rule; his retail-mode menu besides)
    return (player == kHisPlayer && CoopTownP1Menu()) || (player >= 1 && player <= kMaxPlayers && g_owns[player - 1].on);
}

bool CoopTownMenuRunsLocalHere(int player) {
    return player >= 1 && player <= kMaxPlayers && g_owns[player - 1].on && g_owns[player - 1].local_engine; // (R3 S6b: his too)
}

bool CoopTownMenuRunsLocalHere(coop::MaybePlayer player) {
    return player.has() && g_owns[player.get().slot()].on && g_owns[player.get().slot()].local_engine;
}

int CoopTownMenuCloseJump(int player) {
    if (player == kHisPlayer) {
        return g_his_close_code;
    }
    if (player < 1 || player > kMaxPlayers) {
        return 0;
    }
    const Own &own = g_owns[player - 1];

    return (own.close_jump + 1) | (own.close_room_out ? kRoomOut : 0);
}

static int g_quest_shop_item = -1; // coop-pt1111e: the open quest shop's first good (CoopTownMenuQuestShopTick), -1 none
COOP_SHARED(g_quest_shop_item); // R2 5c (Jep 11-28): every copy each tick (the quest shop opens on every copy), read by its close command

void CoopTownMenuQuestShopTick() {
    if (dc::quest::CustomShopActive()) {
        g_quest_shop_item = dc::quest::PortGetItemShopList(0)[0];
    }
}

void CoopTownMenuClosedByCommand(int player, int code, long long tick) {
    // coop-pt1111e: a quest's shop (custom_shop) is opened by its talk on every copy (QuestHostTakeShop in the talk's step) and runs
    // on its owner's copy alone (CommonShopLoop, his local menu), whose end put retail's prices back there alone: its close command
    // ends it on every copy, the prices it laid over put back alike (CustomShopEnd does nothing where none is open, as on its owner's).
    if (g_quest_shop_item >= 0) {
        const int item = g_quest_shop_item;

        g_quest_shop_item = -1;
        dc::quest::CustomShopEnd();
        if (item >= ITEM_ATTACH_START && item - ITEM_ATTACH_START < 296) {
            std::fprintf(stderr, "coop-townmenu: the quest shop ends with player %d's close at link tick %lld (item %d buys at %d again)\n", player, tick, item,
                         (int) PriceList[item - ITEM_ATTACH_START].buy_price);
        }
    }
    if (player == 1) {
        // coop-stage4 4b: his close on every copy, its tick: his map jump (and indoors the room's way out) for the town to take
        g_his_jump = (code & kCloseJump) - 1;
        g_his_room_out = (code & kRoomOut) != 0;
        g_his_close_code = 0;
        if ((code & kClearOver) != 0 && EdCheckItemOver() != 0) {
            EdClearItemOverFlag();
            std::printf("coop-townmenu: his close clears the bag's overflow flag at link tick %lld\n", tick);
        }
        CoopWorldsBagDump("his shop over"); // (coop-bags: DC_WORLDS_TEST_BAGDUMP, x-town-storage reads the storage on both copies)
        std::printf("coop-townmenu: player 1's local menu close runs at link tick %lld (map jump %d%s)\n", tick, g_his_jump,
                    g_his_room_out ? ", out of the room" : "");
        return;
    }
    if (player < 1 || player > kMaxPlayers) {
        return;
    }
    OwnFor own(player); // (coop-six5 N4: players 2-6)

    if (player == kMenuPlayer) {
        LetGoOf(2) = tick; // coop-menucross: the close's press is the menu's on every copy (player 2's pad hold)
    }
    CoopWorldsBagDump("her shop over"); // (DC_WORLDS_TEST_BAGDUMP; x-town-hershop reads it on both copies)
    const int  jump = (code & kCloseJump) - 1;
    const bool room_out = (code & kRoomOut) != 0;

    // coop-v04-townout: in a room retail's menu has no map jump (its step clears MenuMapJumpMode, edit_in.cpp): its way out is the room's
    // (the interior-out page's flag), which takes its player alone out by the room's door (CoopTownMenuTakeRoomOut). A map jump read there
    // (her step took the page's MenuMapJumpMode 0 for one) was kept on every copy and taken by the next copy to walk the town: player 1's,
    // after his own door split him off, which jumped him to Norune. DC_COOP_MUTATE=room_pick_jumps (twin): kept as a map jump, as before.
    if (room_out && !Mutated("room_pick_jumps")) {
        g_own.room_out = true;
        std::fprintf(stderr, "coop-townmenu: player %d's menu leaves the room (her close command at link tick %lld)\n", player, tick);
        std::fflush(stderr);
    } else if (jump >= 0 && (EdInteriorFlag == 0 || Mutated("room_pick_jumps"))) {
        g_own.jump = jump;
        g_own.map = MapNo;
        std::fprintf(stderr, "coop-townmenu: player %d's menu leaves town for map %d (her close command at link tick %lld)\n", player, g_own.jump, tick);
        std::fflush(stderr);
    }
    std::printf("coop-townmenu: player %d's local menu close runs at link tick %lld (map jump %d%s)\n", player, tick, jump, room_out ? ", out of the room" : "");
}

bool CoopTownP1MenuLocalOn() {
    return HisLocalOn() && Allowed(coop::kHost);
}

bool CoopTownMenuLinked() {
    return Linked();
}

bool CoopTownP1MenuRunsLocal(int menu_no) {
    const bool retail_only = Mutated("retailmenu_lockstep");

    return CoopTownP1MenuLocalOn() && ((menu_no == ED_MENU_BATTLE && (EdCheckItemOver() == 0 || !retail_only)) || (IsShop(menu_no) && !retail_only));
}

// coop-six5 (N2): a keeper's talk of player p's (2-6) ended on every copy: p's own shop next, in p's record.
bool CoopTownShopOpensFor(int player, int kind) {
    if (player < 2 || player > kMaxPlayers) {
        return false;
    }
    OwnFor own(player);
    return CoopTownHerShopOpens(kind);
}

// Whether his walk's menu menu_no opens as his copy's own (local), not retail's in the lockstep. (town36b: the opening hold's rule too)
static bool HisMenuRunsLocal(int menu_no) {
    const bool retail_only = Mutated("retailmenu_lockstep");

    return !((menu_no != ED_MENU_BATTLE && (!IsShop(menu_no) || retail_only)) || (EdCheckItemOver() != 0 && retail_only) || !HisLocalOn() || !Allowed(coop::kHost) || PlayerInMenu(1));
}

bool CoopTownP1MenuOpensLocal(int menu_no) {
    // coop-p1parts: a keeper's talk of hers the merge carried: her shop, not his (its goto_menu runs in the town's own walk on every copy).
    if (IsShop(menu_no) && CoopTownSwapDeferred() && CoopTownHerShopOpens(menu_no)) {
        std::printf("coop-townmenu: the carried talk's shop is hers: it waits for the swap\n");
        return true;
    }
    if (!HisMenuRunsLocal(menu_no)) {
        // coop-menuaudit (diagnostic): retail's town menu while linked (the lockstep's, beside local menus)
        if (NetplayPartnerLinked()) {
            std::printf("coop-menuaudit: retail's town menu %d opens while linked at link tick %lld (linked %d, allowed %d, local %d, in menu %d/%d, overflow %d, indoors %d)\n",
                        menu_no, (long long) NetplayLinkTick(), Linked() ? 1 : 0, Allowed(coop::kHost) ? 1 : 0, HisLocalOn() ? 1 : 0, PlayerInMenu(1) ? 1 : 0,
                        PlayerInMenu(2) ? 1 : 0, EdCheckItemOver() != 0 ? 1 : 0, EdInteriorFlag != 0 ? 1 : 0);
        }
        g_retail_open = menu_no == ED_MENU_BATTLE || IsShop(menu_no) ? menu_no : -1;
        return false;
    }
    g_his.kind = menu_no;
    MGFlipWaitVSync(0); // (EdInitMenu's, for retail's menu mode: the town walks on)
    ActorMenuOpenHere(1, kActorMenuTown | kActorMenuLocal);
    g_his_bit_ticks = 0;
    g_his_close_code = 0;
    g_his_jump = -1;
    g_his_room_out = false;
    if (!HisHere()) {
        std::printf("coop-townmenu: player 1's menu opens on his own copy at link tick %lld\n", (long long) NetplayLinkTick());
        return true;
    }
    HisEngineStart(-1);
    return true;
}

static void HisEngineStart(int page) {
    WriteGuardMenu guard("his town menu open"); // coop-guard (a test's: DC_QA_WRITE_GUARD)
    SoundOwner    sound(1);
    DrawRng       rng;
    InputPadState pad;
#ifdef PAL
    int texture_block[6] = {16, 17, 18, 25, 32, 33}; // retail's (EdInitModeFinish)
#else
    int texture_block[5] = {16, 17, 18, 25, 32};
#endif

    NetplayPlayerPad(coop::kHost, pad);
    g_his.pad = GamePad;
    g_his.pad.AutoRepeatOff();
    g_his.before = pad;
    FeedPadTo(g_his, pad); // (his Triangle no fresh press in the menu)
    FeedPadTo(g_his, pad);
    g_his.alloc = EdMenuBuffer; // the town menu allocator, as retail's (her engine's has its own buffer)
    if (Mutated("menuwork_readbuffer")) {
        // (the twin, here too: a saved state's EdMenuBuffer is the work area InitWorkBuffer gave it, so his engine's allocator alone takes retail's span)
        g_his.alloc.base = reinterpret_cast<unsigned char *>(read_buffer) - 0x180000;
    }
    MenuStateSave(g_his.state);
    KeepStill(1); // the pages' still (retail's EdInitModeFinish keeps it)
    EngineIn(g_his, 1);
    FullMenuWritesBegin(true);
    GamePad.MenuModeOn(120);
    if (IsShop(g_his.kind)) {
        // retail's own opening, its four frames at once (the still kept above; menu_mode as EdInitMenu set it on every copy)
        for (int i = 0; i < 4; i++) {
            EdInitModeFinish(nullptr, nullptr);
        }
    } else {
        BattleMenuInit(texture_block, BATTLE_MENU_MODE_TOWN);
    }
    if (page >= 0) {
        MenuSelect[1] = page; // (coop-stage4 4c: a parked menu, on its page)
    }
    g_his.page = MenuSelect[1];
    FullMenuWritesEnd();
    EngineOut(g_his, 1);
    g_his.on = true;
    g_his.local_engine = true; // (his engine runs on his copy alone, as every local engine: R3 S6b, one rule with the others')
    g_his.map = MapNo;
    g_his.ticks = 0;
    std::printf("coop-townmenu: player 1's menu opens at link tick %lld, its engine on this copy alone%s (menu %d, bag overflow %d)\n", (long long) NetplayLinkTick(),
                HerMenuOpen() ? ", beside player 2's" : "", g_his.kind, EdCheckItemOver() != 0 ? 1 : 0);
}

static int HisMenuTakeJump() {
    if (g_his_jump < 0 || g_his_room_out) {
        return -1;
    }
    const int map = g_his_jump;

    g_his_jump = -1;
    std::fprintf(stderr, "coop-townmenu: player 1's menu leaves town for map %d (his close command)\n", map);
    return map;
}

bool CoopTownP1MenuTakeRoomOut() {
    if (!g_his_room_out) {
        return false;
    }
    // coop-v04-townout (one rule for every player, as players 2-6's menu way out and every player's own door): together in the room, his menu's way
    // out takes him alone out, the others stay inside (CoopWorldsLeaveBuildingBy splits his copy off, as his door's Cross does when no door window
    // opens); it took every copy out with him. DC_COOP_MUTATE=his_room_menu_all_out (twin): every copy goes out with him, as before.
    if (!Mutated("his_room_menu_all_out") && !CoopWorldsLeaveBuildingBy(coop::kHost)) {
        std::fprintf(stderr, "coop-townmenu: player 1's menu takes him out of the room alone; this copy stays inside (his close command)\n");
        std::fflush(stderr);
        g_his_room_out = false;
        g_his_jump = -1;
        return false;
    }
    MenuMapJumpMode = g_his_jump; // (as retail's close leaves it for the town)
    SetInteriorOutFlag(1);
    std::fprintf(stderr, "coop-townmenu: player 1's menu leaves the room (map jump %d, his close command)\n", g_his_jump);
    g_his_room_out = false;
    g_his_jump = -1;
    return true;
}

bool CoopTownP1MenuLocal() {
    return HisLocalMenu();
}

// This copy's own player as the town menus' records name it: by number.
static int OwnNumber() {
    return coop::PlayerToWire(coop::OwnPlayer());
}

bool CoopTownOwnMenuAlone() {
    return GoesOnAlone(OwnNumber());
}

// coop-foldtalks (v0.3 same rules): the players whose retail town menu parks or goes on through a merge: every player (players 3-6 by
// their own engine records, g_owns). It was players 1 and 2: a player 3-6's menu open as its merge came was neither parked nor
// carried. DC_COOP_MUTATE=menupark_two_only (twin): players 1 and 2 alone, as before.
static int PlayersCarried() {
    return Mutated("menupark_two_only") ? 2 : kMaxPlayers;
}

// coop-stage4 4c (see g_reopen): this copy's player in retail's battle menu.
static bool RetailBattleMenu() {
    const bool open = EdInteriorFlag == 0 ? ::GameMode == ED_MODE_MENU_INIT || ::GameMode == ED_MODE_MENU : CoopTownIndoorP1Menu();

    if (Mutated("retailmenu_lockstep")) {
        return mode == kTownMode && open && g_p1_menu == ED_MENU_BATTLE && EdCheckItemOver() == 0;
    }
    return mode == kTownMode && open && (g_p1_menu == ED_MENU_BATTLE || IsShop(g_p1_menu)); // (coop-stage4 r6: the overflow's and a shop too)
}

bool CoopTownMenuCarries() {
    // (apart there is no linked partner yet, so not LocalOn(): its own conditions but that one)
    return Enabled() && MenusOn() && !Mutated("fullmenu_lockstep") && !Mutated("fullmenufreeze") && !Mutated("townmenu_lockstep") && !Mutated("p1townmenu_lockstep") &&
           RetailBattleMenu();
}

// The town (or the room) back in its walk under the menu, as retail's close leaves it.
static void RetailMenuLeave() {
    g_retail_open = -1;
    EdExitMenu();
    if (EdInteriorFlag == 0) {
        ::GameMode = ED_MODE_WALK;
        EdInitVillagerOnOff(EdVillager, EdVillagerInfo, pEditGround);
    } else {
        EdInMenuToWalk();
        CoopTownIndoorMenuLeft();
    }
}

// coop-parkitem (found reading coop-joinpieces; no player's report): what is picked up in a menu is on its cursor and in no bag. Retail's menus do not
// close while something is held, but a park closed them under it, and the board's opening empties the cursor: the thing (a weapon with all it was
// built up to) was gone, and the lists told every copy so. It goes home first: to the place it came from, or, that one taken since, the first free
// one of its kind (the three past the bag's room last, as a give past the room). Inside its player's own bag (CoopWorldsInOwnBag: a park comes in
// the link's tick, every bag home). DC_COOP_MUTATE=park_drops_hand (twin): closed under it, as before.
template <class Free> static int FreePlace(int first, int count, Free is_free) {
    if (first >= 0 && first < count && is_free(first)) {
        return first;
    }
    for (int i = 0; i < count; i++) {
        if (is_free(i)) {
            return i;
        }
    }
    return -1;
}

static bool HandGoesHome(const IHAVEITEM &hand, const WEAPON_HAVE &weapon, const ATTACH_LIST &attach, int equipped, bool from_quick) {
    CUserStatus *party = Status();
    const s16    item = hand.item_no;

    if (party == nullptr) {
        return false;
    }
    switch (WhatIsKindofItem(item)) {
        case BOARD_PAGE_ITEM: {
            ITEM_PACK &pack = party->item_pack;

            if (from_quick && hand.from_slot >= 0 && hand.from_slot < 3) {
                const int        quick = hand.from_slot;
                const ITEM_DATA *data = GetItemData(item);

                if (pack.quick_item_slot[quick] < ITEM_ATTACH_START) {
                    pack.quick_item_slot[quick] = item;
                    pack.quick_item_qty[quick] = 1;
                    party->active_item_vol[quick] = std::max<int>(hand.volume, 0);
                    return true;
                }
                if (pack.quick_item_slot[quick] == item && pack.quick_item_qty[quick] < 9 && data != nullptr && data->stack_kind == ITEM_STACK_MULTI) {
                    pack.quick_item_qty[quick]++;
                    return true;
                }
            }
            const int place = FreePlace(!from_quick && hand.from_page == BOARD_PAGE_ITEM && hand.from_slot < pack.num ? hand.from_slot : -1, pack.num + 3,
                                        [&](int i) { return pack.item[i] < ITEM_ATTACH_START; });

            if (place < 0) {
                return false;
            }
            pack.item[place] = item;
            pack.item_vol[place] = hand.volume;
            party->overflow_flag = place >= pack.num ? 1 : party->overflow_flag;
            return true;
        }
        case BOARD_PAGE_WEAPON: {
            const int chara = WhoIsWeaponEquip(item);

            if (chara < 0 || chara >= 6) {
                return false;
            }
            WEAPON_HAVE *row = party->chara_weapons[chara];
            const int    place = FreePlace(hand.from_page == BOARD_PAGE_WEAPON && hand.from_slot / 10 == chara ? hand.from_slot % 10 : -1, 11,
                                           [&](int i) { return row[i].item_no < ITEM_WEAPON_START; });

            if (place < 0) {
                return false;
            }
            row[place] = weapon;
            row[place].item_no = item;
            if (equipped >= 0 && place < 10) {
                party->equipped_weapon_slot[chara] = (s8) place; // (it was the one in use: in use again)
            }
            party->overflow_flag = place >= 10 ? 1 : party->overflow_flag;
            return true;
        }
        case BOARD_PAGE_ATTACH: {
            ATTACH_LIST *list = reinterpret_cast<ATTACH_LIST *>(party->consumable_items);

            if (hand.from_page == WEP_MENU_ATTACH_SOCKETS && BtlHaveItemPt == &hand && DngWepHavePt != nullptr && hand.from_slot >= 0 && hand.from_slot < 6) {
                ATTACH_LIST &socket = DngWepHavePt[WepMenu.weapon_slot].attach[hand.from_slot]; // (out of a weapon: back into it)

                if (socket.item_no < ITEM_ATTACH_START) {
                    socket = attach;
                    socket.item_no = item;
                    return true;
                }
            }
            const bool board = hand.from_page == BOARD_PAGE_ATTACH || hand.from_page == WEP_MENU_ATTACH_BOARD;
            const int  place = FreePlace(board && hand.from_slot < 40 ? hand.from_slot : -1, 43, [&](int i) { return list[i].item_no < ITEM_ATTACH_START; });

            if (place < 0) {
                return false;
            }
            list[place] = attach;
            list[place].item_no = item;
            party->overflow_flag = place >= 40 ? 1 : party->overflow_flag;
            return true;
        }
        default:
            return false;
    }
}

static void HandHomeSay(int item, bool home, bool waits = false) {
    std::fprintf(stderr, "coop-townmenu: item %d, on the menu's cursor as it closed, %s\n", item,
                 home ? "is back in its bag" : waits ? "waits for room in its bag" : "has no place to go");
}

// coop-forcedkeep (found reading coop-forcedclose; no player's report): with no free place at all, not even past the room, the held thing was gone (or, kept
// over a state, on this copy alone: gone if its player quit or player 1 loaded a save). It waits on the items' list instead (ItemsWaits), as a gift for a
// full bag does, on its player's own copy alone. DC_COOP_MUTATE=no_room_hand_lost (twin): as before.
static bool HandWaits(int player, const IHAVEITEM &hand, const WEAPON_HAVE &weapon, const ATTACH_LIST &attach) {
    const s16 item = hand.item_no;

    if (player != OwnNumber() || Mutated("no_room_hand_lost")) {
        return false;
    }
    switch (WhatIsKindofItem(item)) {
        case BOARD_PAGE_ITEM: {
            const std::uint32_t word = (std::uint32_t) (std::uint16_t) item | (std::uint32_t) (std::uint16_t) hand.volume << 16;

            return ItemsWaits(player, RecordKind::Item, 0, &word, sizeof word);
        }
        case BOARD_PAGE_WEAPON: {
            WEAPON_HAVE record = weapon;

            record.item_no = item;
            return ItemsWaits(player, RecordKind::Weapon, WhoIsWeaponEquip(item), &record, sizeof record);
        }
        case BOARD_PAGE_ATTACH: {
            ATTACH_LIST record = attach;

            record.item_no = item;
            return ItemsWaits(player, RecordKind::Attachment, 0, &record, sizeof record);
        }
        default:
            return false;
    }
}

static int g_closing = 0;
COOP_LOCAL(g_closing, "a call's: the player whose menu is being closed");

// (what ShopGoodsHome found no place for lies on the counter still)
static void LeftGood(int item, int, const MENU_ITEMDATA &data, bool unpaid) {
    IHAVEITEM   hand{};
    WEAPON_HAVE weapon{};
    ATTACH_LIST attach{};
    const int   page = WhatIsKindofItem((s16) item);

    if (unpaid) {
        return;
    }
    hand.item_no = (s16) item;
    if (page == BOARD_PAGE_ITEM) {
        hand.volume = (s16) data.volume;
    } else if (page == BOARD_PAGE_WEAPON) {
        weapon = data.weapon;
    } else if (page == BOARD_PAGE_ATTACH) {
        attach = data.attach;
    }
    HandHomeSay(item, false, HandWaits(g_closing, hand, weapon, attach));
}

static void MenuHandHome(int kind, int player) {
    if (IsShop(kind)) {
        if (ShopMenu.ready == 0) {
            return; // (its opening still runs: what its board and counter say is an older visit's)
        }
        // coop-forcedclose: an icon on its way, and the goods laid on an item shop's counter and not dealt for (theirs were lost, the shop's kept
        // unpaid). DC_COOP_MUTATE=close_keeps_counter (twin): left as they lie, as before.
        if (!Mutated("close_keeps_counter")) {
            ShopGoodsHome();
            g_closing = player;
            ShopGoodsTake(LeftGood);
            g_closing = 0;
        }
        // (a storage's or a shop's: a thing out of the storage is theirs too; a shop's good not paid for is the shop's)
        const bool goods = ChargeOrShopFlag == SHOP_KIND_ITEM && ShopHaveItemPt != nullptr && ShopHaveItemPt->slot_state == SHOP_SLOT_SHOP_GOOD;

        if (ShopHaveItemPt != nullptr && ShopHaveWepPt != nullptr && ShopHaveAttachPt != nullptr && ShopHaveItemPt->item_no >= ITEM_ATTACH_START && !goods) {
            const bool home = HandGoesHome(*ShopHaveItemPt, *ShopHaveWepPt, *ShopHaveAttachPt, ShopMenu.board.held_equipped_slot, false);

            HandHomeSay(ShopHaveItemPt->item_no, home, !home && HandWaits(player, *ShopHaveItemPt, *ShopHaveWepPt, *ShopHaveAttachPt));
            InitAllHaveData();
            ShopMenu.board.held_equipped_slot = -1;
        }
        return;
    }
    const bool items = BattleMenuFlag == BTLMENU_STATE_ITEM, weapons = BattleMenuFlag == BTLMENU_STATE_WEAPON;

    if (!items && !weapons) {
        return; // (nothing can be held on another page: what the cursor's record says there is an older visit's)
    }
    for (int i = 0; items && i < 64 && IconAutoGet.IsMoveIcon() != 0; i++) {
        IconAutoGet.IconAutoMove(); // (on its way to a quick-use slot, in no place yet: it lands now)
    }
    PERSONAL_BOARD &board = items ? ItemMenuMode.board : WepMenu.board;
    IHAVEITEM      &hand = board.held_item;

    if (BtlHaveItemPt == &hand && hand.item_no >= ITEM_ATTACH_START) {
        const bool home = HandGoesHome(hand, board.weapon, board.held_attach, board.held_equipped_slot, items && hand.slot_state == ITEM_MENU_QUICK_SLOTS);

        HandHomeSay(hand.item_no, home, !home && HandWaits(player, hand, board.weapon, board.held_attach));
        InitHaveData(&hand);
        InitHaveWep(&board.weapon);
        InitHaveAttach(&board.held_attach);
        board.held_equipped_slot = -1;
    }
}

// coop-forcedclose (found reading, after coop-parkitem): the other ways a menu is closed under its player lose what is on its cursor the same
// way, so they put it back too (HandGoesHome). A floor's, as its player goes down in it (the likeliest: the floor runs on under a menu of one's own), at a
// split or a question (coop_fullmenu's LocalMenuExit, FullMenuEndForSplit): at once, in its player's view, its writes to every copy as the menu's own.
// A state taken over the menu (a resync, a catch-up from another place), and a town menu that ends as the town changes under it or its player is shown
// nowhere (EngineHandKeep): the bag cannot be written then, so the held thing is kept here and goes back once this copy plays on with its player shown
// (CoopMenuHandsBack), unless the state has it in the bag again: that one was taken before the pick-up. A save loaded by player 1 puts nothing back
// (the held thing was the game's before the load). DC_COOP_MUTATE=close_drops_hand (twin): all of these drop it, as before.
void CoopMenuHandHome(int player) {
    if (!Mutated("close_drops_hand")) {
        MenuHandHome(ED_MENU_BATTLE, player);
    }
}

struct KeptHand {
    int         player = 0;
    IHAVEITEM   hand{};
    WEAPON_HAVE weapon{};
    ATTACH_LIST attach{};
    int         equipped = -1;
    bool        quick = false;
    int         had = 0;    // how many its player's bag held as the state came, this one not among them
    int         waited = 0; // ticks played on since
    int         rest = 0;   // ticks till it is tried again: its player's bag had no place at all
    bool        full = false; // that was so once: said, and not looked for in the bag any more (more of its kind may have come since)
    bool        unpaid = false; // the shop's, in the bag and not paid for (had: this one among them): out of it again, not back
};
static std::vector<KeptHand> g_kept_hands;
COOP_LOCAL(g_kept_hands, "this copy's own: what its player's menu held as a state closed it, till it goes back (as the menu's own writes, by command)");

static int CountOf(int item) {
    const CUserStatus *party = Status();
    int                n = 0;

    for (int i = 0; party != nullptr && i < 103; i++) {
        n += party->item_pack.item[i] == item ? 1 : 0;
    }
    for (int i = 0; party != nullptr && i < 3; i++) {
        n += party->item_pack.quick_item_slot[i] == item ? (int) party->item_pack.quick_item_qty[i] : 0;
    }
    for (int i = 0; party != nullptr && i < 66; i++) {
        const WEAPON_HAVE &weapon = party->chara_weapons[i / 11][i % 11];

        n += weapon.item_no == item ? 1 : 0;
        // (an attachment taken out of a weapon: a state from before that has it in there still)
        for (const ATTACH_LIST &set : weapon.attach) {
            n += weapon.item_no >= ITEM_WEAPON_START && set.item_no == item ? 1 : 0;
        }
    }
    for (int i = 0; party != nullptr && i < 43; i++) {
        n += reinterpret_cast<const ATTACH_LIST *>(party->consumable_items)[i].item_no == item ? 1 : 0;
    }
    return n;
}

// What lies on an item shop's counter, or is on its way to a place, is in no bag either, and the shop's goods in the bag are not paid for: kept the same way
// (ShopGoodsTake, shop.cpp). The shop's first: their places are free again for the player's own. DC_COOP_MUTATE=close_keeps_counter (twin): left, as before.
static int g_keeping = 0;
COOP_LOCAL(g_keeping, "a call's: the player whose shop's goods are being kept");

static void KeepGood(int item, int place, const MENU_ITEMDATA &data, bool unpaid) {
    KeptHand  kept;
    const int page = WhatIsKindofItem((s16) item);

    kept.player = g_keeping;
    kept.unpaid = unpaid;
    kept.hand.item_no = (s16) item;
    kept.hand.volume = page == BOARD_PAGE_ITEM ? (s16) data.volume : (s16) 0;
    kept.hand.from_page = place < 0 ? (int) BOARD_PAGE_NONE : page;
    kept.hand.from_slot = place;
    if (page == BOARD_PAGE_WEAPON) {
        kept.weapon = data.weapon;
    } else if (page == BOARD_PAGE_ATTACH) {
        kept.attach = data.attach;
    }
    kept.had = CountOf(item);
    g_kept_hands.insert(unpaid ? g_kept_hands.begin() : g_kept_hands.end(), kept);
    std::fprintf(stderr, "coop-townmenu: item %d, %s as player %d's shop is closed under them, is kept till this copy plays on\n", item,
                 unpaid ? "the shop's and not paid for" : "on the counter or on its way", g_keeping);
}

// (and an item on its way to a quick-use slot from the Items page)
static void KeepFlying(int player) {
    for (MENU_AUTO_GET_ICON &icon : IconAutoGet.icon) {
        if (icon.item < ITEM_ATTACH_START || icon.slot < 0 || icon.slot >= 3) {
            continue;
        }
        KeptHand kept;

        kept.player = player;
        kept.hand.item_no = icon.item;
        kept.hand.volume = icon.volume;
        kept.hand.from_page = BOARD_PAGE_NONE;
        kept.hand.from_slot = icon.slot;
        kept.quick = true;
        kept.had = CountOf(icon.item);
        g_kept_hands.push_back(kept);
        std::fprintf(stderr, "coop-townmenu: item %d, on its way to player %d's quick-use slot %d as a state is taken over the menu, is kept till this copy plays on\n",
                     (int) icon.item, player, (int) icon.slot);
        std::memset((void *) &icon, -1, sizeof icon);
    }
}

void CoopMenuHandKeep(int player, int kind) {
    if (IsShop(kind) && ShopMenu.ready != 0 && !Mutated("close_keeps_counter")) {
        g_keeping = player;
        ShopGoodsTake(KeepGood);
        g_keeping = 0;
    }
    if (!IsShop(kind) && BattleMenuFlag == BTLMENU_STATE_ITEM && !Mutated("close_drops_hand")) {
        KeepFlying(player);
    }
    const bool      shop = IsShop(kind), items = BattleMenuFlag == BTLMENU_STATE_ITEM;
    PERSONAL_BOARD *board = shop ? &ShopMenu.board : items ? &ItemMenuMode.board : BattleMenuFlag == BTLMENU_STATE_WEAPON ? &WepMenu.board : nullptr;

    if (Mutated("close_drops_hand") || board == nullptr || (shop && ShopMenu.ready == 0) || (shop ? ShopHaveItemPt : BtlHaveItemPt) != &board->held_item ||
        board->held_item.item_no < ITEM_ATTACH_START ||
        (shop && ChargeOrShopFlag == SHOP_KIND_ITEM && board->held_item.slot_state == SHOP_SLOT_SHOP_GOOD)) { // (not paid for: the shop's)
        return;
    }
    KeptHand kept;

    kept.player = player;
    kept.hand = board->held_item;
    kept.weapon = board->weapon;
    kept.attach = board->held_attach;
    kept.equipped = board->held_equipped_slot;
    kept.quick = !shop && items && kept.hand.slot_state == ITEM_MENU_QUICK_SLOTS;
    kept.had = CountOf(kept.hand.item_no);
    // (an attachment goes back to the board, not into the weapon it came out of: the state may have another weapon there)
    if (kept.hand.from_page == WEP_MENU_ATTACH_SOCKETS) {
        kept.hand.from_page = BOARD_PAGE_NONE;
    }
    g_kept_hands.push_back(kept);
    InitHaveData(&board->held_item);
    std::fprintf(stderr, "coop-townmenu: item %d, on player %d's menu's cursor as a state is taken over it, is kept till this copy plays on\n", (int) kept.hand.item_no,
                 player);
}

static bool EngineHandKeep(int player) {
    Own &engine = g_owns[player - 1];

    if (!engine.on || !engine.local_engine || engine.state.empty()) {
        return false;
    }
    EngineIn(engine, player);
    FullMenuWritesBegin(false); // (its own edits not applied yet over the bag, as its draw reads it)
    CoopMenuHandKeep(player, engine.kind);
    FullMenuWritesEnd();
    EngineOut(engine, player);
    return true;
}

void CoopMenuHandsKeep(bool in_lockstep) {
    const int player = OwnNumber();

    if (player < 1 || player > kMaxPlayers || EngineHandKeep(player) || coop::FullMenuHandKeep(player) || !CoopTownMenuCarries()) {
        return;
    }
    // (retail's own, in place: apart, the pack is its player's bag. In a lockstep that menu is player 1's on every copy: his copy alone keeps what is in it.
    // And only once it is built: as it opens, a shop's counter is an older visit's)
    const bool built = EdInteriorFlag == 0 ? ::GameMode == ED_MODE_MENU : CoopTownRoomModeNow() == 7; // ED_IN_MODE_MENU

    if (built && (!in_lockstep || player == kHisPlayer)) {
        CoopMenuHandKeep(player, g_p1_menu);
    }
}

// (of several of one kind kept, one is settled: `more` in the bag than they counted)
static void KeptSettled(int item, int more) {
    g_kept_hands.erase(g_kept_hands.begin());
    for (KeptHand &other : g_kept_hands) {
        other.had += other.hand.item_no == item ? more : 0;
    }
}

// A shop's good out of the bag again, from its place or from where the state has it. False: it is not there.
static bool UnpaidOut(const KeptHand &kept) {
    CUserStatus *party = Status();
    const int    item = kept.hand.item_no, at = kept.hand.from_slot;

    if (party == nullptr) {
        return false;
    }
    switch (WhatIsKindofItem((s16) item)) {
        case BOARD_PAGE_ITEM: {
            ITEM_PACK &pack = party->item_pack;
            const int  place = FreePlace(at, 103, [&](int i) { return pack.item[i] == item; });

            if (place < 0) {
                return false;
            }
            pack.item[place] = 0;
            pack.item_vol[place] = 0;
            return true;
        }
        case BOARD_PAGE_WEAPON: {
            // (another of its kind may be the player's own, built up: only this very one)
            const int place = FreePlace(at, 60, [&](int i) { return std::memcmp(&party->chara_weapons[i / 10][i % 10], &kept.weapon, sizeof(WEAPON_HAVE)) == 0; });

            if (place < 0) {
                return false;
            }
            InitHaveWep(&party->chara_weapons[place / 10][place % 10]);
            return true;
        }
        case BOARD_PAGE_ATTACH: {
            ATTACH_LIST *list = reinterpret_cast<ATTACH_LIST *>(party->consumable_items);
            const int    place = FreePlace(at, 43, [&](int i) { return std::memcmp(&list[i], &kept.attach, sizeof(ATTACH_LIST)) == 0; });

            if (place < 0) {
                return false;
            }
            InitHaveAttach(&list[place]);
            return true;
        }
        default:
            return false;
    }
}

static void HandBackNow() {
    KeptHand  &kept = g_kept_hands.front();
    const int  item = kept.hand.item_no;

    if (kept.unpaid) {
        const bool out = CountOf(item) >= kept.had && UnpaidOut(kept);

        std::fprintf(stderr, "coop-townmenu: item %d, the shop's and not paid for, %s\n", item, out ? "is out of the bag again" : "is not in the bag");
        KeptSettled(item, -1);
        return;
    }
    const bool there = !kept.full && CountOf(item) > kept.had;
    const bool home = there || HandGoesHome(kept.hand, kept.weapon, kept.attach, kept.equipped, kept.quick);

    if (there) {
        std::fprintf(stderr, "coop-townmenu: item %d, held as its menu was closed, is in its bag already\n", item);
    } else if (home || !kept.full) {
        HandHomeSay(item, home);
    }
    if (home) {
        KeptSettled(item, 1);
        return;
    }
    if (HandWaits(kept.player, kept.hand, kept.weapon, kept.attach)) {
        HandHomeSay(item, false, true);
        KeptSettled(item, 0);
        return;
    }
    kept.full = true; // (it stays kept till a place is free, and those kept after it go first)
    kept.rest = 30;
    std::rotate(g_kept_hands.begin(), g_kept_hands.begin() + 1, g_kept_hands.end());
}

void CoopMenuHandsBack() {
    if (g_kept_hands.empty()) {
        return;
    }
    const int player = g_kept_hands.front().player;

    if (player != OwnNumber()) { // (this copy is another player's now: another game)
        g_kept_hands.erase(g_kept_hands.begin());
        return;
    }
    if (NetplayLinkUp() && (NetplayNoLockstep() || NetplayArrivingNow() || CoopWorldsPairApart())) {
        return; // (landing)
    }
    for (KeptHand &kept : g_kept_hands) {
        kept.rest -= kept.rest > 0 ? 1 : 0;
    }
    const auto due = std::find_if(g_kept_hands.begin(), g_kept_hands.end(), [](const KeptHand &kept) { return kept.rest == 0; });

    if (due == g_kept_hands.end()) {
        return;
    }
    std::rotate(g_kept_hands.begin(), due, g_kept_hands.end()); // (the first one due to the front)
    // (its menu's writes still on their way first: the pick-up may be one of them)
    if (coop::FullMenuWritesOut() && g_kept_hands.front().waited++ < 300) {
        return;
    }
    if (mode != kTownMode) {
        coop::FullMenuInOwnView(player, HandBackNow);
        return;
    }
    if (NetplayLinkUp() && !Allowed(coop::LinkPlayer())) {
        return; // (not shown in the town yet: its writes land in its bag by its walker)
    }
    Own view;

    ViewBegin(view, player);
    if (player == kHisPlayer || !coop::OwnBags() || view.bag_swapped || CoopWorldsBagsSwapped()) {
        FullMenuWritesBegin(true);
        HandBackNow();
        FullMenuWritesEnd();
    }
    ViewEnd(view);
}

void CoopTownMenuPark(int player) {
    if (!CoopTownMenuCarries() || player < 1 || player > PlayersCarried()) {
        return;
    }
    const bool built = EdInteriorFlag == 0 ? ::GameMode == ED_MODE_MENU : CoopTownRoomModeNow() == 7; // ED_IN_MODE_MENU

    if (built && !Mutated("park_drops_hand")) {
        CoopWorldsInOwnBag(player, [player] { MenuHandHome(g_p1_menu, player); });
    }
    if (IsShop(g_p1_menu)) {
        // coop-stage4 r6: an arriver's shop closes at the link (Jep 11-08: an arriver's menu may): its visit was in the world the set replaces.
        std::printf("coop-townmenu: player %d's shop closes for the landing (indoors %d)\n", player, EdInteriorFlag != 0 ? 1 : 0);
        if (built) {
            dc::quest::CustomShopEnd();
        }
        RetailMenuLeave();
        return;
    }
    g_reopen[player - 1] = built ? MenuSelect[1] : 0;
    std::printf("coop-townmenu: player %d's menu parks for the landing on page %d (indoors %d)\n", player, g_reopen[player - 1], EdInteriorFlag != 0 ? 1 : 0);
    RetailMenuLeave();
}

// coop-menuyields (random play: player 1 opened a menu, the Georama or the pause as he came out of a house, and stayed apart from players 2 and 3 for
// as long as it was open, his screen black for its first 8 s): a menu parked only as a link starts. His way back to a group that played on without
// him keeps his link, and a menu can open after any link's start. So the rule is asked where it counts: his word that he is ready to come back,
// and each landing of a player who comes back (CatchJoinTick). A pause over the fishing stays: his line is out.
// DC_COOP_MUTATE=menu_holds_join (twin): he is not ready till the menu is closed, as before. =menu_holds_landing (twin): ready, but the join that
// has begun lands only once it is closed.
static bool PauseYields() {
    return EdInteriorFlag == 0 ? ::GameMode == ED_MODE_RETURN_MENU_WALK && oldGameMode == ED_MODE_WALK : CoopTownIndoorMode() == 5; // ED_IN_MODE_PAUSE
}

bool CoopTownMenuYields() {
    return mode == kTownMode && !Mutated("menu_holds_join") && (PauseYields() || CoopTownMenuCarries() || CoopGeoramaCarries());
}

bool CoopTownMenuYield() {
    if (!CoopTownMenuYields() || Mutated("menu_holds_landing")) {
        return false;
    }
    const int player = OwnNumber();

    if (PauseYields()) {
        std::printf("coop-townmenu: player %d's pause closes for the landing (indoors %d)\n", player, EdInteriorFlag != 0 ? 1 : 0);
        PlayTimeCountFlag(1);
        if (EdInteriorFlag == 0) {
            ::GameMode = ED_MODE_WALK;
        } else {
            EdInMenuToWalk();
        }
        return true;
    }
    CoopTownMenuPark(player);
    CoopGeoramaPark(player);
    return true;
}

// Test hook (coop-parkitem: DC_WORLDS_TEST_MERGE_IN_MENU_P2=holditem / holdweapon, this copy apart with its menu open): once on the Items page, retail's
// own pick-up puts the bag's first item (a Repair Powder where there is none) or a spare weapon (one like that in use where there is none) on the cursor.
// Not the weapon in use: player 1's copy keeps that one while its slot there still names it. What is planted lies there 90 ticks first, so that player 1's
// copy has it (the lists tell every 30) and can lose it. Held from 40 ticks after the pick-up, told by then, as the merge comes. Said again each second
// once landed: how many of it its player has.
struct TestHand {
    bool weapon = false;
    int  item = 0, had = 0, chara = 0, slot = 0, waited = 0, ticks = 0, player = 0;
};
static TestHand g_test_hand;
COOP_LOCAL(g_test_hand, "a test's");

static int TestHandCount() {
    const CUserStatus *party = Status();
    int                n = 0;

    for (int i = 0; party != nullptr && i < party->item_pack.num + 3; i++) {
        n += party->item_pack.item[i] == g_test_hand.item ? 1 : 0;
    }
    for (int i = 0; party != nullptr && i < 11; i++) {
        n += party->chara_weapons[g_test_hand.chara][i].item_no == g_test_hand.item ? 1 : 0;
    }
    return n;
}

bool CoopTownMenuTestRing() {
    return ::GameMode == ED_MODE_MENU && EdInteriorFlag == 0 && BattleMenuFlag == BTLMENU_STATE_MAIN;
}

bool CoopTownMenuTestHeld() {
    return g_test_hand.ticks > 40;
}

static void TestHandPlant() {
    CUserStatus *party = Status();
    TestHand    &hand = g_test_hand;

    if (party == nullptr) {
        return;
    }
    hand.chara = std::clamp((int) party->cur_chara, 0, 5);
    const int used = std::clamp((int) party->equipped_weapon_slot[hand.chara], 0, 9);

    hand.slot = !hand.weapon ? 0 : used == 1 ? 2 : 1;
    if (hand.weapon && party->chara_weapons[hand.chara][hand.slot].item_no < ITEM_WEAPON_START) {
        party->chara_weapons[hand.chara][hand.slot] = party->chara_weapons[hand.chara][used];
    }
    if (!hand.weapon && party->item_pack.item[0] < ITEM_ATTACH_START) {
        party->item_pack.item[0] = ITEM_REPAIR_POWDER;
        party->item_pack.item_vol[0] = 0;
    }
}

static void TestHandTake() {
    CUserStatus *party = Status();
    TestHand    &hand = g_test_hand;

    if (party == nullptr) {
        return;
    }
    const int slot = hand.slot;

    hand.item = hand.weapon ? party->chara_weapons[hand.chara][slot].item_no : party->item_pack.item[0];
    hand.had = TestHandCount();
    ItemMenuMode.mode = ITEM_MENU_BOARD;
    ItemMenuMode.board.page = hand.weapon ? BOARD_PAGE_WEAPON : BOARD_PAGE_ITEM;
    ItemMenuMode.board.cursor = hand.weapon ? hand.chara * 10 + slot : 0;
    const int took = PersonalBoardItemGetorSwap(ItemMenuMode.board.cursor);

    ItemMenuMode.board.held_item.slot_state = ITEM_MENU_BOARD; // (as the page's Cross sets it)
    std::fprintf(stderr, "coop-townmenu: test: item %d is on the menu's cursor (taken %d): %d had, %d left\n", hand.item, took, hand.had, TestHandCount());
}

// (coop-forcedclose: DC_COOP_TEST_MENU_FLY=<player>: the bag's first item sent to a quick-use slot instead, and kept on its way there)
static void TestHandFly() {
    CUserStatus *party = Status();
    TestHand    &hand = g_test_hand;

    if (party == nullptr) {
        return;
    }
    ITEM_PACK &pack = party->item_pack;
    int        slot = 0;

    while (slot < 2 && pack.quick_item_slot[slot] >= ITEM_ATTACH_START) {
        slot++;
    }
    hand.item = pack.item[0];
    hand.had = TestHandCount();
    IconAutoGet.IconMoveTarSet(0, slot, hand.item, pack.item_vol[0], 376.0f, 120.0f);
    pack.item[0] = -1;
    std::fprintf(stderr, "coop-townmenu: test: item %d is on its way to quick-use slot %d: %d had, %d left\n", hand.item, slot, hand.had, TestHandCount());
}

// (coop-forcedclose: DC_COOP_TEST_MENU_HOLD=<player>: the same on a floor, once on its own menu's Items page, inside that menu's view and writes)
void CoopTownMenuTestHoldHere(int player, bool fly) {
    if (fly && g_test_hand.item != 0) {
        IconAutoGet.icon[0].x = IconAutoGet.icon[0].item > 0 ? 376.0f : IconAutoGet.icon[0].x;
        return;
    }
    if (g_test_hand.item == 0 && BattleMenuFlag == BTLMENU_STATE_ITEM && ItemMenuMode.state == ITEM_MENU_STATE_IDLE) {
        g_test_hand.player = player;
        if (const int waited = g_test_hand.waited++; waited == 0) {
            TestHandPlant();
        } else if (waited >= 90) {
            fly ? TestHandFly() : TestHandTake();
        }
    }
}

// The session ends on this copy (Quit Game, the ending): a thing kept is not the next game's.
void CoopMenuHandsForget() {
    g_kept_hands.clear();
    CoopGeoramaParkForget();
}

// (a test run's next job, FullMenuEndForJob: its own pick-up, and nothing kept from the last one's)
void CoopMenuHandsForJob() {
    g_test_hand = TestHand{};
    CoopMenuHandsForget();
}

void CoopTownMenuTestHoldStep(int player, bool weapon) {
    if (g_test_hand.item != 0) {
        g_test_hand.ticks++;
    } else if (::GameMode == ED_MODE_MENU && EdInteriorFlag == 0 && BattleMenuFlag == BTLMENU_STATE_ITEM && ItemMenuMode.state == ITEM_MENU_STATE_IDLE) {
        g_test_hand.weapon = weapon;
        g_test_hand.player = player;
        if (const int waited = g_test_hand.waited++; waited == 0) {
            CoopWorldsInOwnBag(player, TestHandPlant);
        } else if (waited >= 90) {
            CoopWorldsInOwnBag(player, TestHandTake);
        }
    }
}

// (coop-forcedclose: =holdgood, the shop open: the bag's first item laid on its counter)
static void TestHandLay() {
    CUserStatus *party = Status();

    if (party == nullptr) {
        return;
    }
    if (party->item_pack.item[0] < ITEM_ATTACH_START) {
        party->item_pack.item[0] = ITEM_REPAIR_POWDER;
        party->item_pack.item_vol[0] = 0;
    }
    const int item = party->item_pack.item[0];

    g_test_hand.item = item;
    g_test_hand.had = TestHandCount();
    if (!ShopTestLayGood(0)) { // (its board not up yet)
        g_test_hand.item = 0;
        return;
    }
    std::fprintf(stderr, "coop-townmenu: test: item %d is on the shop's counter: %d had, %d left\n", item, g_test_hand.had, TestHandCount());
}

void CoopTownMenuTestLayStep(int player) {
    if (g_test_hand.item != 0) {
        g_test_hand.ticks++;
    } else if (::GameMode == ED_MODE_MENU && EdInteriorFlag == 0) { // (her shop: the hook opens no other menu)
        g_test_hand.player = player;
        if (const int waited = g_test_hand.waited++; waited == 0) {
            CoopWorldsInOwnBag(player, TestHandPlant);
        } else if (waited >= 90) {
            CoopWorldsInOwnBag(player, TestHandLay);
        }
    }
}

// (coop-forcedclose: DC_COOP_TEST_SHOP_LAY=<player>:<tick>, the same on every copy: that player's shop opens in the linked town as a keeper's talk opens it, and
// inside its view and writes the bag's first item is laid on its counter and one of the shop's is in the bag, not paid for)
static bool TestShopLayFor(int player, int *at) {
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_SHOP_LAY"));
    int who = 0;

    return spec != nullptr && std::sscanf(spec, "%d:%d", &who, at) == 2 && who == player;
}

static void TestShopLayOpens(int player) {
    COOP_LOCAL_FN(test) static bool opened = false;
    int at = 0;

    COOP_TEST_TRACE_RESET(opened, false);
    if (!opened && TestShopLayFor(player, &at) && NetplayLinkTick() >= at) {
        opened = true;
        EdSetShopNo(1);
        CoopTownHerShopOpens(ED_MENU_SHOP);
    }
}

static void TestShopLayStep(int player) {
    int at = 0;

    if (!TestShopLayFor(player, &at) || g_test_hand.item != 0 || ShopMenu.ready == 0) {
        return;
    }
    g_test_hand.player = player;
    if (const int waited = g_test_hand.waited++; waited == 0) {
        TestHandPlant();
    } else if (waited >= 90) {
        TestHandLay();
        if (g_test_hand.item != 0) {
            std::fprintf(stderr, "coop-townmenu: test: the shop's item %d is in the bag, not paid for\n", ShopTestTakeGood(g_test_hand.item));
        }
    }
}

static void TestHandLine() {
    const CUserStatus *party = Status();

    if (party != nullptr) {
        std::fprintf(stderr, "coop-townmenu: test: landed, link tick %lld: %d of item %d (%d had), weapon in use: slot %d\n", (long long) NetplayLinkTick(),
                     TestHandCount(), g_test_hand.item, g_test_hand.had, (int) party->equipped_weapon_slot[g_test_hand.chara]);
    }
}

static void TestHandSay() {
    if (g_test_hand.item != 0 && NetplayLinkUp() && !NetplayArrivingNow() && !CoopWorldsPairApart() && NetplayLinkTick() % 60 == 0) {
        CoopWorldsInOwnBag(g_test_hand.player, TestHandLine);
    }
}

// Retail's menu, open, as player's local one: its globals, pad and work memory in place as that player's engine where it runs (here), the bits set and
// the town back in its walk on each copy that calls it.
static void RetailMenuGoesLocal(int player, int kind, bool here) {
    OwnFor scope(player >= 2 ? player : g_own_player); // (coop-foldtalks: its own record, players 2-6 alike)

    if (here) {
        Own &engine = player == 1 ? g_his : g_own;

        engine.kind = kind; // (coop-stage4 r6: the battle menu or a shop)
        engine.pad = GamePad;
        NetplayMenuPad(coop::PlayerFromWire(player), engine.before);
        engine.alloc = EdMenuBuffer;
        MenuStateSave(engine.state);
        engine.on = true;
        engine.map = MapNo;
        engine.ticks = 0;
        engine.page = MenuSelect[1];
        engine.local_engine = true; // (R3 S6b: his too, his record's, as RunsLocalHere reads every player's)
    }
    if (player == 1) {
        g_his_bit_ticks = 0;
        g_his_close_code = 0;
        g_his_jump = -1;
        g_his_room_out = false;
    } else {
        g_bit_ticks = 0;
        g_close_jump = -1;
    }
    ActorMenuOpenHere(player, kActorMenuTown | kActorMenuLocal);
    RetailMenuLeave();
}

void CoopTownMenuRetailToLocal(int player) {
    if (!CoopTownMenuCarries() || player < 1 || player > PlayersCarried()) {
        return;
    }
    if (EdInteriorFlag == 0 ? ::GameMode != ED_MODE_MENU : CoopTownRoomModeNow() != 7) {
        CoopTownMenuPark(player); // (still building its first frames: nothing to carry yet, it opens as soon as it may)
        return;
    }

    const int page = MenuSelect[1];

    RetailMenuGoesLocal(player, g_p1_menu, true);
    g_carried = true;
    std::printf("coop-townmenu: player %d's menu goes on as a local menu through the merge, page %d, page state %d (read done %d)\n", player, page, (int) BattleMenuFlag,
                BtlMenuReadEndFlag != 0 ? 1 : 0);
}

// coop-soakdesync (soak seed 20261223016: OUT OF SYNC at 1140 on the save's bag): player 1 opened his town menu while player 2's copy was catching
// up, after the state set's take. Nobody was linked with him yet, so it opened as retail's mode, on his copy and in her replay; the take's
// step above was past, so it went on into the lockstep and both copies stepped one retail menu from his pad. That menu also reads what is each
// copy's own: the save's menu cursor (coop-menucursor), written on her copy as she left her own Items page. His Items page then opened on another
// cell on her copy, and his next Cross changed the bag on his copy alone. (A floor's has FullMenuFullToLocal at the lockstep's start.)
// So the rule is the state, not one way into it: on a tick two or more copies play together in the town, no battle menu or shop stays in retail's
// mode. It goes on as its player's local menu, on every copy on that tick: the engine on its player's copy, the town back in its walk and the bits set
// on all of them. Everything read here is alike on every copy. While retail still opens it (four ticks, then the ring: no page opened yet) it
// waits; and a merge's own ticks pass first (its session reset would end the engine).
// DC_COOP_MUTATE=town_menu_stays_retail (twin): it stays retail's mode on every copy, as before.
static void RetailMenuLeavesLockstep() {
    const bool open = EdInteriorFlag == 0 ? ::GameMode == ED_MODE_MENU_INIT || ::GameMode == ED_MODE_MENU : CoopTownIndoorP1Menu();

    if (!open) {
        g_retail_open = -1;
        return;
    }
    if (g_retail_open < 0 || !HisLocalOn() || !MenusOn() || !Linked() || CoopWorldsPairApart() || Mutated("retailmenu_lockstep") ||
        Mutated("town_menu_stays_retail")) {
        return;
    }
    const int player = CoopTownSwapDeferred() ? CoopTownSwapDeferPlayer() : kHisPlayer; // (an event of a player 2-6 a merge carried: its menu)
    int       copies = 0;
    bool      here = false;

    for (const coop::PlayerNum who : coop::Players()) {
        copies += NetplayCopySteps(who) ? 1 : 0;
        // localtaint: the engine is each copy's own, on its player's copy alone; what every copy writes (the bits, the counts, the town's mode) does not read it
        here = here || (who.slot() == PlayerSlot(player) && coop::LinkPlayer() == who);
    }
    if (copies < 2 || (EdInteriorFlag == 0 ? ::GameMode != ED_MODE_MENU : CoopTownIndoorMode() != 7)) { // ED_IN_MODE_MENU
        return;
    }
    const int kind = g_retail_open;

    RetailMenuGoesLocal(player, kind, here);
    std::printf("coop-townmenu: player %d's retail menu %d goes on as a local menu at link tick %lld (%s, indoors %d)\n", player, kind,
                (long long) NetplayLinkTick(), here ? "its engine on this copy" : "on their own copy", EdInteriorFlag != 0 ? 1 : 0);
}

// coop-soakfix5 (the soak's apart seed 1269, copy A's crash 0xC0000005 in DrawPersonalBoard under CoopTownP1MenuDraw at link tick
// 34): his battle menu was open as her merge came, so it went on as his local engine (g_carried, "no session reset ends it": the
// sender's own checkpoint take reloads nothing). But this merge's copies were not alike and no catch-up could do: the host's
// resync (zone RESET) loaded the town again on his copy too, under the engine, and its first draw after the load read the
// menu's memory the load had replaced. A resync that loads the town is the taker's case on every copy: the carried menu parks
// and opens again on its page once landed (ReopenParked), and the session reset after this closes its engine.
// DC_COOP_MUTATE=resync_keeps_carried (twin): the carried menu goes on through the resync's load, as before.
void CoopTownMenuParkCarriedForResync() {
    // coop-menustays: his menu that ran alone (the other player left under it) and is still open as their join's resync loads the town: parked
    // and opened again on its page as the join lands, as a menu carried through a merge. Before, the resync took it away with no close.
    // DC_COOP_MUTATE=his_menu_ends_alone (twin): not parked, as before.
    const bool his_alone = g_his_ran_alone && g_his.on && !Mutated("his_menu_ends_alone");

    if ((!g_carried && !his_alone) || Mutated("resync_keeps_carried")) {
        return;
    }
    g_his_ran_alone = false;
    g_carried = false;

    const int player = coop::PlayerToWire(coop::LinkPlayer()); // (the town menus' records are by number)
    const Own &engine = g_owns[std::clamp(player, 1, (int) kMaxPlayers) - 1]; // (coop-foldtalks: its own record; R3 S6b: his too)

    if (player >= 1 && player <= PlayersCarried() && engine.on && engine.kind == ED_MENU_BATTLE) {
        g_reopen[player - 1] = engine.page >= 0 ? engine.page : 0;
        std::printf("coop-townmenu: the resync loads the town under player %d's menu carried through the merge: it parks for the landing on page %d\n",
                    player, g_reopen[player - 1]);
    } else {
        std::printf("coop-townmenu: the resync loads the town under the menu carried through the merge: it closes\n");
    }
}

bool CoopP2TownPaused() {
    return PausedOf(2);
}

// coop-daytrans2 (design for three): whether walker n (1 up, beside the game's player) has their own town pause or town menu up, every copy
// alike; the game's player's are retail's (GameMode, EdPauseFlag), and walkers past the second have none of their own yet.
// coop-a3-p2town (same rules): one rule for players 2-6, each its own record's pause or town menu (OwnFor: HerMenuOpen is the record in
// scope's); it was player 2's pause and menu but players 3-6's pause alone (their menus came in through the callers' PlayerInMenu).
bool CoopTownWalkerPaused(coop::MaybePlayer player) {
    const int number = coop::PlayerToWire(player); // (the town menus' records are by number)

    if (!player.joiner() || !PauseFor(number)) { // (players 2-6; player 1's are retail's)
        return false;
    }
    OwnFor own(number);

    return PausedOf(number) || HerMenuOpen();
}

bool CoopTownWalkerPaused(int player) {
    return CoopTownWalkerPaused(coop::PlayerFromWire(player));
}

void CoopP2TownPauseForTest() {
    if (PausedOf(2) || HerMenuOpen()) {
        return;
    }
    PausedOf(2) = true;
    PausedTicksOf(2) = 0;
    g_own.map = MapNo;
    std::fprintf(stderr, "coop-townmenu: test: player 2 paused at the split (the town goes on), town mode %d\n", (int) ::GameMode);
}

// coop-mergecam (w-town-apart-bags-new, nightly 2026-11-01: OUT OF SYNC at tick 120 after her merge, a resync at 245): her
// pause is this module's, not the game's, so a merge's state set left each copy its own. The copy that went into a building
// alone reset its session (her pause gone); hers kept her paused through the split until the merge ended it, and held her
// pad on the link tick it let go: her first step after the state set walked on his replay and stood on hers, and her place
// and camera parted from there. Her pause, its count, the tick it let go and her last buttons travel with the state set
// (an extra beside her town place): taken on the sender, put back on the taker.
// coop-seed090 (the v0.3 release soak's 3-copy seed 20261124090, red on main 3 of 3: OUT OF SYNC at tick 1080 on player 3's copy, a
// RESET at 1331): player 2's town menu had been open 900 ticks when player 3 joined by the host's state set. The set carried her menu bit
// (the actor table) but not its count (her record's bit_ticks), so on the joiner's copy alone it began again at 0, and player 1's Triangle
// 27 ticks into its replay found her menu "not open half a second" (BesideOk) and opened nothing there: his menu bit came a tick late, by
// his copy's command, and the copies parted. Every walker's menu count, pad edge and map (their record's lockstep half, alike on every
// copy), and his menu's count, travel with the set as each walker's pause does. DC_COOP_MUTATE=townmenu_counts_own (twin): each copy
// keeps its own (player 2's map and pad edge alone carried), as before.
struct PauseSync {
    std::int32_t  menu_on; // her own menu open as the set was taken (not carried: said, the taker's left as it is)
    // (coop-six5 N4 tail: each walker's own pause, index p-1; coop-sixlintdown: player 2's in it too)
    std::int32_t  seat_paused[kMaxPlayers];
    std::int32_t  seat_paused_ticks[kMaxPlayers];
    std::int64_t  seat_let_go[kMaxPlayers];
    // (coop-seed090: each walker's record's lockstep half, index p-1, and his menu's count)
    std::int32_t  seat_map[kMaxPlayers];
    std::int32_t  seat_bit_ticks[kMaxPlayers];
    std::uint16_t seat_prev[kMaxPlayers];
    std::int32_t  his_bit_ticks;
};
PauseSync g_pause_sync;
COOP_CARRIED(g_pause_sync, "town pause", "the walkers' pauses and menu counts as the set is taken (CoopP2TownPauseTake), put by CoopP2TownPauseApply");

unsigned char *CoopP2TownPauseBytes(std::size_t *size) {
    *size = sizeof g_pause_sync;
    return reinterpret_cast<unsigned char *>(&g_pause_sync);
}

void CoopP2TownPauseTake() {
    g_pause_sync = PauseSync{};
    g_pause_sync.menu_on = HerMenuOpen() ? 1 : 0;
    for (const coop::PlayerNum player : coop::Joiners()) {
        const int k = player.slot();

        g_pause_sync.seat_paused[k] = g_owns[k].paused ? 1 : 0;
        g_pause_sync.seat_paused_ticks[k] = g_owns[k].paused_ticks;
        g_pause_sync.seat_let_go[k] = g_owns[k].let_go;
        g_pause_sync.seat_map[k] = g_owns[k].map;
        g_pause_sync.seat_bit_ticks[k] = g_owns[k].bit_ticks;
        g_pause_sync.seat_prev[k] = g_owns[k].prev;
    }
    g_pause_sync.his_bit_ticks = g_his_bit_ticks;
}

void CoopP2TownPauseApply() {
    for (const coop::PlayerNum player : coop::Joiners()) { // (each walker's said, as hers was)
        const int p = coop::PlayerToWire(player); // (the town menus' records are by number)

        if (g_pause_sync.seat_paused[p - 1] != (PausedOf(p) ? 1 : 0) || g_pause_sync.seat_let_go[p - 1] != LetGoOf(p)) {
            std::fprintf(stderr, "coop-townmenu: player %d's pause from the state set: paused %d (here %d), let go at %lld (here %lld)\n", p,
                         (int) g_pause_sync.seat_paused[p - 1], PausedOf(p) ? 1 : 0, (long long) g_pause_sync.seat_let_go[p - 1], LetGoOf(p));
        }
    }
    if (g_pause_sync.menu_on != 0) {
        std::fprintf(stderr, "coop-townmenu: the sender's state set was taken with her menu open (not carried)\n");
    }
    const bool counts_own = Mutated("townmenu_counts_own");

    for (const coop::PlayerNum player : coop::Joiners()) {
        const int p = coop::PlayerToWire(player); // (the town menus' records are by number)
        Own      &record = g_owns[p - 1];

        record.paused = g_pause_sync.seat_paused[p - 1] != 0;
        record.paused_ticks = g_pause_sync.seat_paused_ticks[p - 1];
        record.let_go = g_pause_sync.seat_let_go[p - 1];
        if (counts_own && p != kMenuPlayer) {
            continue; // (the twin: players 3-6's map and pad edge, and every count, this copy's own)
        }
        record.map = g_pause_sync.seat_map[p - 1];
        record.prev = g_pause_sync.seat_prev[p - 1];
        if (counts_own) {
            continue;
        }
        if (record.bit_ticks != g_pause_sync.seat_bit_ticks[p - 1]) {
            std::fprintf(stderr, "coop-townmenu: player %d's menu count from the state set: %d ticks (here %d)\n", p, (int) g_pause_sync.seat_bit_ticks[p - 1],
                         record.bit_ticks);
        }
        record.bit_ticks = g_pause_sync.seat_bit_ticks[p - 1];
    }
    if (!counts_own) {
        g_his_bit_ticks = g_pause_sync.his_bit_ticks;
    }
}

// coop-p1parts (Jep 11-08): her talk to a keeper opens her own shop, on her copy, as his does (4b/r6): the bit on every copy on one tick, retail's ShopNoInput and
// CommonShopLoop on her copy alone in her engine (its buffer and blocks, her member, her bag and purse in), its writes pokes, its close the command; the world runs on
// for him and he may shop at the same time. Her talk ended on every copy on one tick, so the opening is due on every copy alike. A talk she started apart that a merge
// carried is retail's on every copy till the swap runs (its goto_menu: CoopTownP1MenuOpensLocal), so it waits for that (her bag home, she the partner).
// DC_COOP_MUTATE=hershop_off (twin): none, as before.
#define g_her_shop g_own.shop // (coop-six5 N2: each talker's own)

bool CoopTownHerShopOpens(int kind) {
    if (!LocalOn() || Mutated("hershop_off") || Mutated("retailmenu_lockstep")) {
        return false;
    }
    g_her_shop = kind;
    return true;
}

static bool HerShopDue(const InputPadState &pad) {
    if (g_her_shop == 0) {
        return false;
    }
    if (!Linked()) {
        std::printf("coop-townmenu: player %d's shop is dropped (the town changed)\n", MenuOwnPlayer());
        g_her_shop = 0;
        return false;
    }
    if (CoopTownSwapDeferred() || CoopWorldsPairApart() || !Allowed(coop::PlayerFromWire(MenuOwnPlayer())) || HerMenuOpen() || (PausedOf(2) && MenuOwnPlayer() == kMenuPlayer)) {
        return false;
    }
    const int kind = g_her_shop;

    g_her_shop = 0;
    ActorMenuOpenHere(MenuOwnPlayer(), kActorMenuTown | kActorMenuLocal);
    g_bit_ticks = 0;
    g_own.map = MapNo;
    g_close_jump = -1;
    std::fprintf(stderr, "coop-townmenu: player %d's shop opens on her own copy at link tick %lld (menu %d)\n", MenuOwnPlayer(), (long long) NetplayLinkTick(), kind);
    if (coop::LinkPlayer() == coop::PlayerFromWire(MenuOwnPlayer())) {
        HerEngineStart(pad, true, false, -1, kind);
    }
    return true;
}

static void HerEngineStart(const InputPadState &pad, bool local, bool beside, int page, int kind) {
    WriteGuardMenu         guard("her town menu open", local); // coop-guard (a test's: DC_QA_WRITE_GUARD)
    std::optional<DrawRng> rng;

    if (local) {
        rng.emplace();
    }
    int        count = 0;
    const int *own = MenuSecondBlocks(&count);
    int        texture_block[6] = {};

    std::copy(own, own + count, texture_block);
    g_own.kind = kind;
    // Her pad: the game pad's copy, its repeats off, her pad in it as now and as before (her Triangle no fresh
    // press in the menu); the town menu allocator over her own buffer; her globals start as the ones in place.
    g_own.pad = GamePad;
    g_own.pad.AutoRepeatOff();
    g_own.before = pad;
    FeedPad(pad);
    FeedPad(pad);
    g_own.buffer = MenuSecondBuffer();
    g_own.alloc = EdMenuBuffer;
    g_own.alloc.base = reinterpret_cast<u_char *>(MenuCalcBufAlignment(g_own.buffer));
    g_own.alloc.used = 0;
    MenuStateSave(g_own.state);
    HerIn();
    if (local) {
        FullMenuWritesBegin(true);
    }
    GamePad.MenuModeOn(120);
    if (IsShop(kind)) {
        ShopNoInput(texture_block, EdGetShopNo(), 1); // (coop-p1parts: retail's EdInitModeFinish's own call for a shop)
    } else {
        BattleMenuInit(texture_block, BATTLE_MENU_MODE_TOWN);
    }
    if (page >= 0) {
        MenuSelect[1] = page; // (coop-stage4 4c: a parked menu, on its page)
    }
    g_own.page = MenuSelect[1];
    if (local) {
        FullMenuWritesEnd();
    }
    HerOut();
    KeepStill(MenuOwnPlayer());
    g_own.on = true;
    g_local_engine = local;
    g_own.map = MapNo;
    g_own.ticks = 0;
    // The open sound retail plays when Toan's Triangle opens his menu (editloop's walk); her open skipped it.
    if (!Mutated("townmenu_nosound")) {
        SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
        std::printf("coop-townmenu: player %d's menu open sound played\n", MenuOwnPlayer());
    }
    // (coop-atlamenu: and its link tick, and whether the pair was still apart in a catch-up, the tests' word of when)
    std::printf("coop-townmenu: player %d's menu opens (member %d), Toan stays player 1's%s at link tick %lld%s%s\n", MenuOwnPlayer(), PartnerMember(),
                beside ? ", beside player 1's" : "", (long long) NetplayLinkTick(), CoopWorldsPairApart() ? ", apart in a catch-up" : "",
                local ? ", its engine on this copy alone" : "");
}

namespace coop {
int TownAlliesPick(int chara); // coop_prompt.cpp (coop-six6: the town Allies test hook)
}

// Her step, on her own pad and menu; all back after.
static void HerEngineStep(const InputPadState &agreed) {
    InputPadState pad = agreed;

    NetplayMenuPad(coop::PlayerFromWire(MenuOwnPlayer()), pad); // (coop-stage4 4c: through a merge's own ticks, her own controller)
    g_own.ticks++;

    WriteGuardMenu         guard("her town menu step", g_local_engine); // coop-guard (a test's: DC_QA_WRITE_GUARD)
    std::optional<DrawRng> rng;

    if (g_local_engine) {
        rng.emplace();
    }
    FeedPad(pad);
    if (IsShop(g_own.kind)) {
        return; // (coop-stage4 r6: carried through her merge; its one call runs in her draw)
    }
    HerIn();
    FullMenuStepping(MenuOwnPlayer()); // coop-quitown: her menu's Quit Game is hers
    if (g_local_engine) {
        FullMenuWritesBegin(true);
    }
    CoopPerfTimedPart step_part("the town menu's step"); // coop-firstopen
    int open = BattleMenuCursor();
    if (g_local_engine) {
        FullMenuWritesEnd();
    }
    // coop-six6 test hook (DC_COOP_TEST_TOWN_ALLIES=<player>:<member>): at its 30th tick that player's own town menu engine picks the member
    // as its Allies page's Cross does (TownAlliesPick), on its own copy.
    if (static const char *allies = TestEnv("DC_COOP_TEST_TOWN_ALLIES"); allies != nullptr && g_local_engine && std::atoi(allies) == MenuOwnPlayer() &&
                                                                         g_own.ticks == 30 && std::strchr(allies, ':') != nullptr) {
        std::fprintf(stderr, "coop-townmenu: test: player %d's Allies page picks member %d\n", MenuOwnPlayer(), std::atoi(std::strchr(allies, ':') + 1));
        coop::TownAlliesPick(std::atoi(std::strchr(allies, ':') + 1));
    }
    // coop-v04-townout test hook (DC_COOP_TEST_ROOM_MENU_OUT=<player>): in a room, at its 30th tick that player's own town menu engine ends as
    // retail's interior-out page's Yes leaves it (the page's MenuMapJumpMode 0, the room's way-out flag, the menu closed), on its own copy.
    if (static const char *room_out = TestEnv("DC_COOP_TEST_ROOM_MENU_OUT");
        room_out != nullptr && g_local_engine && std::atoi(room_out) == MenuOwnPlayer() && g_own.ticks == 30 && EdInteriorFlag != 0) {
        std::fprintf(stderr, "coop-townmenu: test: player %d's menu picks the room's way out at link tick %lld\n", MenuOwnPlayer(), (long long) NetplayLinkTick());
        std::fflush(stderr);
        MenuMapJumpMode = 0;
        SetInteriorOutFlag(1);
        open = 0;
    }
    FullMenuStepping(0);
    int page = MenuSelect[1];
    int jump = MenuMapJumpMode; // her menu's own (its globals are hers till HerOut)
    // coop-v04-townout: in a room her menu's way out is the room's (retail's interior-out page sets its flag; the room reads no map jump)
    const bool room_out = EdInteriorFlag != 0 && GetInteriorOutFlag() != 0;

    if (EdInteriorFlag != 0 && !Mutated("room_pick_jumps")) {
        jump = -1;
    }
    NoteSaveScreen(MenuOwnPlayer());
    HerOut();

    if (page != g_own.page) {
        std::printf("coop-townmenu: player %d's menu at page %d (was %d) after %d ticks\n", MenuOwnPlayer(), page, g_own.page, g_own.ticks);
        g_own.page = page;
    }

    if (CoopDebug() && g_own.ticks % 30 == 1) {
        float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};

        TownPartnerShown(at, nullptr);
        std::printf("coop-townmenu: player %d's menu open %d ticks, at (%.1f %.1f)%s\n", MenuOwnPlayer(), g_own.ticks, at[0], at[2],
                    CoopTownP1Menu() || HisLocalMenu() ? ", player 1's menu open too" : "");
    }

    if (open == 0) {
        const bool local = g_local_engine;

        End("closed");
        if (local) {
            // its close command (ActorMenuSync, next tick) carries the jump to every copy
            if (jump >= 0 || room_out) {
                std::fprintf(stderr, "coop-townmenu: player %d's menu picks map %d%s on her copy\n", MenuOwnPlayer(), jump, room_out ? " (out of the room)" : "");
            }
            g_close_jump = jump >= 0 ? jump : -1;
            g_own.close_room_out = room_out;
            return;
        }

        // Her menu's way out of town (its "go to the dungeon", or a world map's place): she takes it, as his menu's
        // takes him (editloop's TownMapJump).
        if (room_out && !Mutated("room_pick_jumps")) {
            g_own.room_out = true;
            std::fprintf(stderr, "coop-townmenu: player %d's menu leaves the room\n", MenuOwnPlayer());
            std::fflush(stderr);
        } else if (jump >= 0) {
            g_own.jump = jump;
            g_own.map = MapNo;
            std::fprintf(stderr, "coop-townmenu: player %d's menu leaves town for map %d\n", MenuOwnPlayer(), g_own.jump);
            std::fflush(stderr);
        }
    }
}

// coop-v04-townout: player's (2-6) menu way out of the room, its close command's on every copy: true once, as the room's step takes it (that
// player alone goes out by the room's way in, the door retail's interior-out takes: CoopTownInteriorStep).
bool CoopTownMenuTakeRoomOut(coop::PlayerNum player) {
    if (player == coop::kHost || !g_owns[player.slot()].room_out) {
        return false;
    }
    g_owns[player.slot()].room_out = false;
    return true;
}

// coop-sixlintdown: a walker's own town menu or pause holds its pad (or let it go this tick), players 2-6 by its record.
bool CoopTownWalkerMenuHoldsPad(int player) {
    OwnFor own(player);

    return HerMenuOpen() || PausedOf(player) || LetGoOf(player) == NetplayLinkTick();
}

bool CoopP2TownMenuHoldsPad() {
    return CoopTownWalkerMenuHoldsPad(2);
}

// coop-stage4 4c: a parked menu opens again as soon as this copy has landed and its player stands in the town's walk. Only this copy
// runs it, so the bit comes by its command (ActorMenuSync), as any local engine's change does.
static void ReopenParked() {
    const int player = coop::PlayerToWire(coop::LinkPlayer()); // (the town menus' records are by number)

    // coop-stayer36: and landed means at its lockstep (the arriver's link start to its lockstep: NetplayArrivingNow; the catch-up itself, as
    // the parked Georama's press waits, CoopGeoramaParkedPress): a player taken back into its group's lockstep is out of apart from its
    // link's start (the worlds' merge at Begin), so its menu opened again at link tick 1, before the group's state set came, and the set
    // landed over its engine.
    if (player < 1 || player > PlayersCarried() || g_reopen[player - 1] < 0 || !Allowed(coop::LinkPlayer()) || !TownWalks() || CoopWorldsPairApart() || PlayerInMenu(player) ||
        ((NetplayArrivingNow() || (NetplayLinkUp() && !NetplayCopyPlays(coop::PlayerFromWire(player)))))) { // (R1 step 6: not in the set at the tick yet)
        return;
    }
    const int page = g_reopen[player - 1];

    g_reopen[player - 1] = -1;
    std::printf("coop-townmenu: player %d's parked menu opens again on page %d at link tick %lld, landed\n", player, page, (long long) NetplayLinkTick());
    if (player == 1) {
        g_his_bit_ticks = 0;
        g_his_close_code = 0;
        g_his_jump = -1;
        g_his_room_out = false;
        g_his.kind = ED_MENU_BATTLE;
        HisEngineStart(page);
        return;
    }

    InputPadState pad;
    OwnFor        scope(player); // (coop-foldtalks: its own record and pad, players 2-6 alike)

    g_close_jump = -1;
    if (NetplayPlayerPad(coop::PlayerFromWire(player), pad)) {
        HerEngineStart(pad, true, false, page);
    }
}

// Test hook (DC_COOP_TEST_TOWN_RETAILMENU, both copies alike): at link tick T, in the walk, what retail itself would open:
// =over:T the bag's overflow flag (an item past the bag); =shop:N:T shop N, as its keeper's talk ends with goto_menu; apart prefix
// (apartover:0, apartshop:N:0): on this copy once apart (the merge's rows).
static bool g_room_shop_test = false;
COOP_LOCAL(g_room_shop_test, "a test's hook or line (this copy's)");

bool CoopTownRoomShopTestOpen() {
    const bool open = g_room_shop_test;

    g_room_shop_test = false;
    return open;
}

static void TestRetailMenu() {
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_TOWN_RETAILMENU"));
    COOP_LOCAL_FN(test) static bool done = false;

    COOP_TEST_TRACE_RESET(done, false);
    if (spec == nullptr || done || mode != kTownMode || !TownWalks()) {
        return;
    }
    const bool  apart = std::strncmp(spec, "apart", 5) == 0;
    const char *what = apart ? spec + 5 : spec;
    int         shop = 0, at = 0;
    const bool  over = std::sscanf(what, "over:%d", &at) == 1;
    const bool  beside = std::strncmp(what, "beside", 6) == 0; // (coop-p1parts: besideshop:N:T: his shop once her menu is open, x-town-hershop)

    if (beside) {
        what += 6;
        if (!PlayerInMenu(2, kActorMenuTown)) {
            return;
        }
    }

    if (!over && std::sscanf(what, "shop:%d:%d", &shop, &at) != 2) {
        return;
    }
    if (apart ? !CoopWorldsApart() : !Linked() || CoopWorldsApart() || NetplayLinkTick() < at) {
        return;
    }
    done = true;
    if (over) {
        SaveData->GetDngStatus()->overflow_flag = true;
    } else {
        EdSetShopNo(shop);
        if (EdInteriorFlag != 0) {
            g_room_shop_test = true; // (the room's own goto_menu, its step: CoopTownRoomShopTestOpen)
        } else {
            goto_menu = ED_MENU_SHOP;
        }
    }
    std::printf("coop-townmenu: test: retail opens %s at link tick %lld (%s)\n", over ? "the bag's overflow" : "a shop", (long long) NetplayLinkTick(), apart ? "apart" : "linked");
}

static void PlayerTownTick(int player); // (coop-six5 N4, below)
namespace coop {
void MoreBagsMadeForPlaying(); // coop_inventory.cpp
}

void CoopTownMenusTick() {
    if (g_carried && !MergeUnderWay()) {
        g_carried = false;
    }
    TestRetailMenu();
    RetailMenuLeavesLockstep(); // coop-soakdesync (before the swap due: her menu goes local first, as at a take)
    CoopTownSwapDeferTick(); // coop-stage4 4e part 2
    ReopenParked();
    TestHandSay(); // (coop-parkitem's test)
    coop::MoreBagsMadeForPlaying(); // (B seat runs, G3: every playing seat's bag made on every copy, before a local menu's scope)
    HisTick(); // coop-stage4 4b: his local menu (every copy its bit, his its engine)

    // (B seat runs, G3, Jep 12-01: the pair partner's tick at its own number, any player 2-6, and every other seat beside it. It was player 2's
    // tick by number and the seats' from 3, so a pair partner seated at 3 (no player 2) had none: its Start, its Triangle and its menu never
    // stepped (test_trianglemenu's rows at seat 3). DC_COOP_MUTATE=townmenu_pair_two (twin): player 2's, as before.)
    const int pair = Mutated("townmenu_pair_two") ? kMenuPlayer : NetplayPairPartner();

    PlayerTownTick(pair);
    for (int player = kMenuPlayer; player <= kMaxPlayers && LocalOn() && !Mutated("townmenu_partner_only"); player++) {
        if (player != pair && NetplaySeatPlays(coop::PlayerFromWire(player)) && NetplayCopySteps(coop::PlayerFromWire(player))) {
            PlayerTownTick(player);
        }
    }
}

// coop-six5 (N4): one player's town menu tick, every copy (the bit by the agreed pad) and its engine on its own copy: player 2's as
// before; players 3-6 each in its own record and body (OwnFor, OwnSlotFor). Their pause and a talk's shop stay player 2's yet.
static void PlayerTownTick(int player) {
    OwnFor    own(player);
    BodyScope body(OwnSlotFor(player));

    SoundOwner    sound(player); // coop-menuse: her menu's and her pause's sounds are hers
    InputPadState pad;

    const bool alone = GoesOnAlone(player); // (v03pt2 item 9, G9: menus and pauses, players 1-6)

    const coop::MaybePlayer who = coop::PlayerFromWire(player); // (its typed player, for the calls below)

    if (!NetplayPlayerPad(who, pad) && !(alone && NetplayAgreedPad(who, pad))) {
        if (g_own.on) {
            EngineHandKeep(player); // coop-forcedclose
            End("no player");
        }
        return;
    }
    if (COOP_LOCAL_FN(log) static bool said[kMaxPlayers] = {}; alone != said[player - 1]) {
        said[player - 1] = alone;
        std::printf("coop-townmenu: player %d's menu goes on %s at page %d after %d ticks\n", player, alone ? "alone (the link is down)" : "linked again",
                    g_own.page, g_own.ticks);
    }
    TestShopLayOpens(player);  // coop-forcedclose (a test's)
    if (HerShopDue(pad)) { // coop-p1parts
        g_own.before = pad;
        return;
    }

    std::uint16_t pressed = pad.buttons & ~g_own.prev;

    g_own.prev = pad.buttons;
    g_bit_ticks = PlayerInMenu(player, kActorMenuTown) ? g_bit_ticks + 1 : 0;

    if (g_own.on && ((!Allowed(who) && !(g_local_engine && MergeUnderWay()) && !alone) || MapNo != g_own.map)) {
        EngineHandKeep(player); // coop-forcedclose
        End("the town changed");
        return;
    }

    // Her pause: Start in her walk (not in her menu or her Georama), Start again to end it.
    if (PauseFor(player) && PausedOf(player)) { // (coop-six5 N4 tail: each walker's own pause; player 2's in its globals)
        PausedTicksOf(player)++;
        if ((!Allowed(who) && !alone) || MapNo != g_own.map || (player == kMenuPlayer && CoopP2Building()) || (pressed & kInputStart) != 0) {
            PausedOf(player) = false;
            LetGoOf(player) = NetplayLinkTick(); // coop-menucross
            std::printf("coop-townmenu: player %d resumes after %d ticks%s at link tick %lld\n", player, PausedTicksOf(player),
                        (pressed & kInputStart) != 0 ? "" : " (the town changed)", (long long) NetplayLinkTick());
        } else if (CoopDebug() && PausedTicksOf(player) % 30 == 1) { // (B seat runs, G3: its own count; it read player 2's)
            float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};

            TownPartnerShown(at, nullptr);
            std::printf("coop-townmenu: player %d paused %d ticks, player %d at (%.1f %.1f)\n", player, PausedTicksOf(player), player, at[0], at[2]);
        }
        g_own.before = pad;
        return;
    }
    if (PauseFor(player) && !HerMenuOpen() && (pressed & kInputStart) != 0 && Allowed(who) && !Mutated("townstart_handover") &&
        !(player == kMenuPlayer && CoopP2Building()) && !(player > kMenuPlayer && CoopGeoramaWalkerBuilds(player)) && change_time_event == 0 &&
        !CoopDayTransHoldsPlayer(player) && // (coop-daytrans)
        (TownWalks() || CoopTownP1Menu() || ::GameMode == ED_MODE_RETURN_MENU_WALK || HisGeorama())) { // coop-inbuild: TownWalks
        PausedOf(player) = true;
        PausedTicksOf(player) = 0;
        g_own.map = MapNo;
        {
            SoundOwner sound(player);
            SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
        }
        std::printf("coop-townmenu: player %d paused (the town goes on), town mode %d at link tick %lld\n", player, (int) ::GameMode, (long long) NetplayLinkTick());
        g_own.before = pad;
        return;
    }

    if (!HerMenuOpen()) {
        // A walker's Triangle is its Georama's while it builds, and nobody's menu opens under its day scene: the walker's own, players 2-6.
        // It read player 2's for every walker: player 3's Triangle did nothing while player 2 built, and opened its town menu over its own
        // Georama. DC_COOP_MUTATE=townmenu_builder_two (twin): player 2's, as before.
        const int  asked = Mutated("townmenu_builder_two") ? kMenuPlayer : player;
        const bool held = CoopGeoramaWalkerBuilds(asked) || CoopDayTransHoldsPlayer(asked);

        // In the walk, or beside his menu once it has been open half a second.
        // coop-inbuild: indoors, the room's walk and its menu mode.
        const bool walk = TownWalks();
        const bool his_menu_runs = EdInteriorFlag == 0 ? ::GameMode == ED_MODE_MENU : CoopTownIndoorP1Menu();
        const bool beside = (CoopTownP1Menu() && his_menu_runs && BesideOk(true, g_p1_ticks)) || HisLocalMenu(); // (coop-stage4 4b: or his local one)
        // coop-pt1111d (Jep's 11-11 playtest, items 5 and 5a: "P2 cannot open her menu while P1 is in the Georama menu", and only one
        // way: his Triangle opens his menu beside her Georama): her Triangle asked for the walk (TownWalks reads ::GameMode, player 1's own
        // mode) or his town menu, so his Georama, its edit or its parts menu, refused hers, where her Start already pauses her beside it
        // (coop-pausegeo, HisGeorama). His Georama is his: its parts menu steps on his copy alone (HisPartsLocal) and hers on her own
        // blocks (MenuSecondBlocks), so hers opens beside it; not where his parts menu would run on her copy's engine (its lockstep twin).
        // Outdoors only (a room has no Georama). DC_COOP_MUTATE=townmenu_notingeorama (twin): as before.
        const bool p1_georama = EdInteriorFlag == 0 && CoopP1GeoramaBesideHerMenu() && !Mutated("townmenu_notingeorama");

        if ((pressed & kInputTriangle) != 0 && Allowed(who) && (walk || beside || p1_georama) && !held && change_time_event == 0 && // (held: coop-daytrans)
            !(HisLocalMenu() && Mutated("townmenuboth_off"))) { // (coop-stage4 4b: the twin's one at a time beside his local menu too)
            // coop-stage4: local, the bit on every copy now and the engine on hers alone.
            const bool local = LocalOn();

            if (local) {
                ActorMenuOpenHere(player, kActorMenuTown | kActorMenuLocal);
                g_bit_ticks = 0;
                g_own.map = MapNo;
                g_close_jump = -1;
                if (coop::LinkPlayer() != coop::PlayerFromWire(player)) {
                    std::printf("coop-townmenu: player %d's menu opens on her own copy (member %d)%s at link tick %lld%s\n", player, PartnerMember(),
                                beside ? ", beside player 1's" : "", (long long) NetplayLinkTick(), CoopWorldsPairApart() ? ", apart in a catch-up" : "");
                    g_own.before = pad;
                    return;
                }
            }
            HerEngineStart(pad, local, beside, -1);
        }
        g_own.before = pad;
        return;
    }

    if (!g_own.on) {
        g_own.before = pad; // (local: her bit set on a copy with no engine of hers, or her close not applied yet)
        if (CoopDebug() && g_bit_ticks % 30 == 1) { // (her stand as this copy sees it, the line her engine's copy logs)
            float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};

            TownPartnerShown(at, nullptr);
            float toan[4] = {0.0f, 0.0f, 0.0f, 1.0f};

            if (EdInteriorFlag != 0 ? EdExchangeInfo.player != nullptr : Chara != nullptr) {
                (EdInteriorFlag != 0 ? EdExchangeInfo.player : Chara)->GetPosition(toan); // (coop-p1parts: the world runs on under hers)
            }
            std::printf("coop-townmenu: player %d's menu open %d ticks, at (%.1f %.1f)%s, Toan at (%.1f %.1f)\n", player, g_bit_ticks, at[0], at[2],
                        CoopTownP1Menu() || HisLocalMenu() ? ", player 1's menu open too" : "", toan[0], toan[2]);
        }
        return;
    }

    HerEngineStep(pad);
}

// coop-warplight test hook (DC_COOP_TEST_P2_WARP=<map>, every copy): her menu's "go to the dungeon" for map, as its close command
// takes it on every copy (CoopTownMenuClosedByCommand), on the first town-walk tick after a state file's load (one link tick on all)
// and the test warps the copy runs with (CoopWorldsTestWarpsDone).
// =<map>:apart: player 1's own pick first (his close command: his copy leaves, hers stays), then hers on her copy once it walks
// apart (retail's own menu there, its TownMapJump). =<map>:p1: his pick alone. =<map>:p<N>, N 3-6: that player's pick, its close command's
// on every copy (R3 S11 town). The menu's pages are not what the warp-light rows check.
static void TestP2Warp() {
    COOP_TEST_SWITCH(const char *, spec, TestEnv("DC_COOP_TEST_P2_WARP"));
    COOP_LOCAL_FN(test) static int phase = 0; // 0 waits for the load, 1 his pick made (apart), 2 done

    COOP_TEST_TRACE_RESET(phase, 0);
    int map = -1;

    if (spec == nullptr || phase >= 2 || std::sscanf(spec, "%d", &map) != 1 || !NetplayStateFileLoaded() || !TownWalks() || !CoopWorldsTestWarpsDone()) {
        return;
    }
    const bool apart = std::strstr(spec, ":apart") != nullptr;
    const bool his = std::strstr(spec, ":p1") != nullptr; // (his pick alone: the -p1 row)

    if (phase == 0 && (apart || his)) {
        phase = his ? 2 : 1;
        g_his_jump = map;
        std::fprintf(stderr, "coop-townmenu: test: player 1's pick of map %d (his close command) at link tick %lld\n", map, (long long) NetplayLinkTick());
        std::fflush(stderr);
        return;
    }
    if (phase == 1 && !(CoopWorldsApart() && NetplayJoins())) {
        return;
    }
    phase = 2;
    const char *of = std::strstr(spec, ":p");
    int         player = kMenuPlayer;

    if (of == nullptr || std::sscanf(of + 2, "%d", &player) != 1 || player < kMenuPlayer || player > kMaxPlayers) {
        player = kMenuPlayer;
    }
    player = TestSeatOf(player); // (seat3words: its player 2, the joiner, at its seat)
    OwnFor own(player);

    g_own.jump = map;
    g_own.map = MapNo;
    std::fprintf(stderr, "coop-townmenu: test: player %d's pick of map %d (%s) at link tick %lld\n", player, map, apart ? "her copy apart" : "her close command",
                 (long long) NetplayLinkTick());
    std::fflush(stderr);
}

// R3 S11 town (Jep 11-29): every player's menu way out of town, one entry. Players 2-6 each by its own record (it read player 2's alone,
// the default scope: player 3's "go to the dungeon" was kept and never taken), each starting the town's event as its own (its copy
// leaves, the rest stay); then player 1's (his close command, retail's TownMapJump), last as before: the last pick taken wins.
// DC_COOP_MUTATE=menu_jump_two_only (twin): player 2's and player 1's alone, as before.
int CoopTownMenuTakeJump() {
    TestP2Warp();
    const int last = Mutated("menu_jump_two_only") ? kMenuPlayer : kMaxPlayers;
    int       map = -1;

    bool apart[kMaxPlayers] = {}; // (by slot: the players this copy is apart from)

    for (const coop::PlayerNum who : coop::Joiners()) {
        apart[who.slot()] = CoopWorldsApartFrom(who);
    }
    for (int player = kMenuPlayer; player <= last; ++player) {
        OwnFor own(player);
        int    jump = MapNo == g_own.map ? g_own.jump : -1; // a town left meanwhile drops it

        g_own.jump = -1;
        g_own.room_out = false; // (a room left meanwhile drops its way out)
        // coop-v04-townout: a pick is its player's alone: a copy apart from that player (split off since its close command) never takes it as
        // its own (TownEventBy keeps its starter apart: the jump took player 1's copy). DC_COOP_MUTATE=room_pick_jumps (twin): taken, as before.
        if (jump >= 0 && apart[player - 1] && !Mutated("room_pick_jumps")) {
            std::fprintf(stderr, "coop-townmenu: player %d's menu way out to map %d dropped at link tick %lld: this copy is apart from them\n", player, jump,
                         (long long) NetplayLinkTick());
            jump = -1;
        }
        if (jump >= 0) {
            CoopWorldsTownEventBy(player);
            std::fprintf(stderr, "coop-townmenu: player %d's menu way out of town to map %d taken at link tick %lld\n", player, jump, (long long) NetplayLinkTick());
            map = jump;
        }
    }
    if (const int his = HisMenuTakeJump(); his >= 0) {
        map = his;
    }
    return map;
}

// Her pause on her copy: the town's own (editloop's: the screen's dim and the "pause" picture where retail puts it).
static void DrawPause() {
    const int self = coop::PlayerToWire(coop::LinkPlayer()); // (the town menus' records are by number)

    if (self < 2 || self > kMaxPlayers || !PauseFor(self) || !PausedOf(self)) { // (coop-six5 N4 tail: this copy's own player's pause)
        return;
    }

    char      name[] = "pause";
    CTexture *pause = TexManager.GetTexture(name, -1);

    if (pause == nullptr) {
        return;
    }
    MGFillBox(CRect_i_(0, 0, 0x2800, SCREEN_HALF_HEIGHT << 4), 0, 0, 0, 0x40);
    setbilinear(0);
    set2DSprite(GetVif1Packet(), pause, CRect_i_(0x100, 0xdc, 0x80, 0x28), CRect_i_(0, 0, 0x80, 0x28), 0x80);

    COOP_LOCAL_FN(log) static int draws = 0;

    if (++draws % 60 == 1) {
        std::printf("coop-townmenu: player %d's copy draws their pause (%d draws)\n", self, draws);
    }
}

void CoopTownMenusDraw() {
    CoopTownCaveDraw(); // coop-doorfix: the user's own screen fades as they walk into the cave
    coop::DrawWhereIs(); // coop-whereis: the where-is-everyone list (a placeholder), with the town's late 2D
    // coop-gatepopup3: an apart call's question and the asker's waiting box, with the town's late 2D (over the characters).
    if (!Mutated("call_under_world")) {
        // coop-firstvisit: a held story arrival waits on black (the transition's), its box or question over it.
        if (CoopWorldsArrivalBlack()) {
            MGFillBox(CRect_i_(0, 0, 0x2800, SCREEN_HALF_HEIGHT << 4), 0, 0, 0, 0x80);
        }
        DrawCallQuestion();
        CoopTownOwnUiLateDraw(); // G11 (#20): this player's prompts and rings over the characters too

        // (once a call: the test's line that it went with the late 2D, after the town's characters)
        COOP_LOCAL_FN(log) static bool said = false;
        COOP_TEST_TRACE_RESET(said, false);
        int         from = 0, map = 0, to = 0, floor = 0, cursor = 0;
        const bool  asked = CoopWorldsCallQuestion(&from, &map, &to, &floor, &cursor);

        if (asked && !said) {
            std::fprintf(stderr, "coop: the call's question drawn with the town's late 2D, over the characters\n");
            std::fflush(stderr);
        }
        said = asked;
    }

    {
        SoundOwner sound(kMenuPlayer); // coop-menuse
        DrawPause();
    }
    // (coop-six5 N4: this copy's own player's record when its engine runs here, players 3-6; else player 2's, as before)
    const int  local = coop::PlayerToWire(coop::LinkPlayer()); // (the town menus' records are by number)
    const int  whose = local > 1 && local <= kMaxPlayers && g_owns[local - 1].on ? local : kMenuPlayer;
    OwnFor     own(whose);
    BodyScope  body(OwnSlotFor(whose));
    SoundOwner sound(whose);

    if (!g_own.on) {
        return;
    }

    bool hers = coop::LinkPlayer() == coop::PlayerFromWire(whose);

    if (IsShop(g_own.kind)) { // coop-stage4 r6: her shop carried through her merge
        g_drawing_hers = true;
        const bool closed = ShopCall(g_own, whose);
        g_drawing_hers = false;
        if (closed) {
            End("closed");
            g_close_jump = -1;
        }
        return;
    }
    if (!hers) {
        HiddenBegin();
    } else if (!Mutated("townmenu_nodim")) {
        // The town under her menu dimmed, as the floor's under a menu beside the world (coop_fullmenu's Draw).
        COOP_LOCAL_FN(log) static int          dims = 0;

        spRGBA *dim = const_cast<spRGBA *>(KeepLiveStill());
        if (Mutated("menulook")) { // coop-swapmenulook: retail's dim comes with the menu's draw (MenuBackdrop)
            set2DSpriteC4(Vif1Packet, CRect_i_(0, 0, 640, 512), dim, dim, dim, dim);
            MenuOldFillTrace(dim->a);
        }
        if (++dims % 60 == 1) {
            std::printf("coop-townmenu: the town dimmed under player %d's menu (%d draws)\n", whose, dims);
        }
    }
    CountDraw(1, g_hidden_on);
    g_drawing_hers = true;
    WriteGuardMenu         guard("her town menu draw", g_local_engine); // coop-guard (a test's: DC_QA_WRITE_GUARD)
    std::optional<DrawRng> rng;

    if (g_local_engine) {
        rng.emplace();
    }
    // coop-guard (the write guard's town row, her menu: mgRenderInfo+0x10 on her copy alone): her menu's draw sets its own projection
    // and view (MenuWorldTrans) in the render info the next tick's clip tests read in a room, as his did before HisDraw put the
    // room's back (hisdraw_view). Hers is put back the same way. DC_COOP_MUTATE=herdraw_view (twin): left, as before.
    const auto render_info = mgRenderInfo;

    HerIn();
    if (g_local_engine) {
        FullMenuWritesBegin(false); // the draw shows her menu's own edits too
    }
    if (hers) {
        MenuOverWorldDepth(whose); // coop-menudepth (as his, CoopTownP1MenuDraw)
    }
    CountSaveDraw(1, g_hidden_on);
    CoopPerfTimedPart draw_part("the town menu's draw"); // coop-firstopen
    BattleMenuDraw();
    if (g_local_engine) {
        FullMenuWritesEnd();
    }
    HerOut();
    if (!Mutated("herdraw_view")) {
        mgRenderInfo = render_info;
    }
    g_drawing_hers = false;
    HiddenEnd();
}

// coop-savelocal (Jep 11-19, option C): only the host loads while a session is on, linked or apart: the world is the host's, and a
// joiner's load screen lists her own PC's saves (no copy holds the host's any more), so her load would put a game of her own
// under the host's. The menu is its stepper's (FullMenuStepping: her engine linked), else this copy's own player's (her retail
// menu on her copy apart). After the session (the host gone) her copy's game is hers and she loads as alone.
// DC_COOP_MUTATE=saveload_p2load (twin): her Load opens, as before.
bool CoopMenuLoadAllowed() {
    const int  stepping = FullMenuSteppingPlayer();
    const int  owner = stepping != 0 ? stepping : g_in_hers ? 2 : NetplayJoins() ? coop::PlayerToWire(coop::OwnPlayer()) : 1; // (coop-foldself: a joiner copy's own player)
    const bool session = Linked() || CoopWorldsPairApart() || NetplayLinkUp();

    if (owner == 1 || !session || Mutated("saveload_p2load")) {
        return true;
    }

    std::printf("coop-saveload: player %d's Load refused (the host's game: only the host loads)\n", owner);
    if (coop::LinkPlayer() == coop::PlayerFromWire(owner) || (CoopWorldsPairApart() && coop::OwnPlayer() == coop::PlayerFromWire(owner))) {
        NetplayShowNotice("Only the host can load a save");
    }
    return false;
}

bool CoopMenuLoads() {
    return SaveScreenUp();
}

void CoopMenuLoaded() {
    CoopMenuHandsForget(); // coop-forcedclose: a thing kept from before this load is not the loaded game's (apart and alone too)
    // Apart (her copy in its own world, no lockstep): she hears it; the merge takes both copies to his.
    if (Enabled() && CoopWorldsPairApart()) {
        std::fprintf(stderr, "coop-saveload: player 1's load done while apart (file %d)\n", (int) ::SaveMenu.file_no);
        CoopWorldsLoaded(::SaveMenu.file_no);
        return;
    }

    if (!Linked()) {
        return;
    }

    std::printf("coop-saveload: player %d's load done%s\n", g_in_hers ? 2 : 1, g_own.on ? ", player 2's menu open" : "");
    if (!g_in_hers) {
        NetplayMenuLoadResync();
    }
}

void CoopTownMenuClosedByLoad() {
    g_kept_hands.clear(); // (coop-forcedclose: a thing held before the load is not the loaded game's)
    // What she was doing as the load's resync came (the resync then resets every module: her Georama, her pause).
    const char *was = g_own.on ? "in her menu" : CoopP2Building() ? "in her Georama" : PausedOf(2) ? "paused" : mode == kTownMode ? "in town" : "elsewhere";

    std::fprintf(stderr, "coop-saveload: player 1's load reaches player 2 %s (mode %d)\n", was, (int) mode);
    if (g_own.on) {
        End("player 1 loaded a save");
    }
    if (g_his.on) {
        HisEnd("player 1 loaded a save"); // coop-stage4 4b
    }
    if (HerCopy() && !Mutated("saveload_nonotice")) {
        NetplayShowNotice((NetplayShownName(coop::kHost) + " loaded a save").c_str());
        std::printf("coop-saveload: notice on player 2's copy: player 1 loaded a save\n");
    }
}

void CoopTownAfterLoad() {
    std::fprintf(stderr, "coop-saveload: after the load player 2's menu %d Georama %d paused %d\n", g_own.on ? 1 : 0, CoopP2Building() ? 1 : 0,
                 PausedOf(2) ? 1 : 0);
}

void CoopP2TownMenuResetForSession(int slot_alone) {
    // coop-stage4 4c: a menu carried through a merge is its copy's own, not the session's (g_reopen likewise lives through the landing).
    if (g_carried && slot_alone < 0) {
        std::fprintf(stderr, "coop-townmenu: the session reset leaves the menu carried through the merge\n");
        return;
    }
    for (const coop::PlayerNum who : coop::Players()) { // (coop-six5 N4: every player's record; R3 S6b: his too)
        const int player = coop::PlayerToWire(who); // (the town menus' records are by number)

        if (slot_alone >= 0 && PlayerSlot(player) != slot_alone) {
            continue; // (coop-rejoin: one gone player's alone, PlayerForget)
        }
        OwnFor own(player);

        g_own.on = false;
        g_local_engine = false;
        g_bit_ticks = 0;
        g_close_jump = -1;
        g_own.ticks = 0;
        g_own.prev = 0;
        g_own.state.clear();
        g_own.aside.clear();
        PausedOf(player) = false; // (coop-sixlintdown: every walker's pause, as hers was; players 3-6's were kept)
        LetGoOf(player) = -1;
    }
    if (slot_alone >= 0) {
        return;
    }
    g_own.state.clear();
    g_own.aside.clear();
    g_p1_menu = -1;
    g_p1_ticks = 0;
    g_his_close_code = 0; // coop-stage4 4b (his record's engine and count: the loop above)
    g_his_jump = -1;
    g_his_room_out = false;
}

// coop-townally: the player whose town menu steps now, 0 when no co-op engine runs (retail's own town menu: alone, apart, or the
// lockstep's on every copy). Must be outside the anonymous namespace: g_engine_player is file-local.
int CoopTownMenuStepPlayer() {
    return g_engine_player;
}
