// coop-downrevive (Jep 11-30): retail's death menu for a downed player, players 1-6 alike (coop_deathmenu.hpp).
#include "coop/coop_deathmenu.hpp"

#include "coop/game_ns.hpp"
#include "coop/coop.hpp"
#include "coop/coop_actor.hpp"     // kMaxPlayers, g_bodies
#include "coop/coop_audio.hpp"     // SoundOwner, HelpCallSound
#include "coop/coop_combat.hpp"    // PlayerDown, BodyPlays, DownPlayerLeaves
#include "coop/coop_fullmenu.hpp"  // FullMenuSteppingPlayer
#include "coop/coop_core.hpp"      // PlayerSlot, BodySlotOf, BodyScope
#include "coop/coop_inventory.hpp" // BagHeld, SpendBagItem, PartnerGilda, PartnerSetGilda
#include "coop/coop_members.hpp"   // Member, SetPick
#include "coop/coop_party.hpp"     // MemberAvailable
#include "coop/coop_player.hpp"    // ResidentPlayer
#include "coop/coop_prompt.hpp"    // PromptChangePlayer
#include "coop/coop_state.hpp"     // COOP_SHARED
#include "coop/coop_worlds.hpp"    // CoopWorldsExitBy
#include "coop/netplay.hpp"
#include "platform/config.hpp" // game.coop_revive_anywhere
#include "platform/input.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>

#include "battlemenu.hpp" // MenuMapJumpMode
#include "btactstatus.hpp"
#include "dun/gameloop.hpp"
#include "itemdata.hpp"
#include "menu_draw.hpp" // MENU_SOUND_*
#include "snd.hpp"
#include "userstatus.hpp"

namespace coop {

namespace {

enum Step : std::int32_t { kNone = 0, kFalling = 1, kMenu = 2 };
enum Note : std::int32_t { kNoNote = 0, kLimited = 1, kRisky = 2, kNoPowder = 3, kNoFree = 4 };

// One player's death menu: lockstep state (every copy steps it alike from the agreed pads).
struct Death {
    std::int32_t step = kNone;
    std::int32_t ticks = 0;        // in this step
    std::int32_t cursor = 0;       // 0 Stand-in Powder, 1 Leave, 2 Request help
    std::int32_t note = kNoNote;   // the last refusal's words, until the hand moves
    std::int32_t request_wait = 0; // ticks before the next call for help is taken
    std::int32_t requests = 0;     // calls made while down this time
    std::int32_t stand_in = -1;    // a body's Stand-in member, picked and not loaded yet (PickPartner loads it though the body lies down)
};
Death g_death[kMaxPlayers] = {};
COOP_SHARED(g_death);

// Unlinked (one copy alone): this copy's own pad edges.
std::uint16_t g_held[kMaxPlayers] = {};
COOP_LOCAL(g_held, "one copy alone's pad edges (linked, the death menu reads the lockstep's presses)");

bool Pressed(coop::PlayerNum player, std::uint16_t mask) {
    if (NetplayLinkUp()) {
        return NetplayPlayerPressed(player, mask);
    }
    InputPadState pad = InputGetPad(player.slot());
    const bool    edge = (pad.buttons & ~g_held[player.slot()] & mask) != 0;

    g_held[player.slot()] = pad.buttons;
    return edge;
}

// Player is on this world's floor now: the game's player, or a player whose body plays here.
bool Here(coop::MaybePlayer player) {
    return player.has() && (player == coop::Resident() || BodyPlays(player));
}

int MemberOf(coop::PlayerNum player) {
    if (player == coop::Resident()) {
        return UserStatus->cur_chara;
    }
    return g_bodies[PlayerSlot(player)].loaded_chara;
}

const char *NoteText(int note) {
    switch (note) {
        case kLimited:
            return "Limited Zone. Can't change characters."; // (retail's qchr.mes 4)
        case kRisky:
            return "Too risky to change characters here."; // (qchr.mes 5)
        case kNoPowder:
            return "No Stand-in Powder. Can't change chara."; // (qchr.mes 6)
        case kNoFree:
            return "No ally is free to change to.";
        default:
            return nullptr;
    }
}

// Retail's greying of Stand-in Powder (CharaChangeInit: a Limited Zone, or Osmond on ground kind 10); 0 free.
int StandInBlocked(coop::PlayerNum player) {
    const int zone = UserStatus->res_limit_zone_current;

    if (zone >= 0 && zone < 6) {
        return kLimited;
    }
    if (player == coop::Resident() && UserStatus->cur_chara == CHARA_OSMOND && BtActStatus.ground_kind == 10) {
        return kRisky;
    }
    return kNoNote;
}

// A member player may stand in as: joined, with life, and played by no player (any of 1-6) nor this player's own; -1 none.
int FreeMember(coop::PlayerNum player) {
    for (int chara = 0; chara < 6; chara++) {
        bool held = chara == UserStatus->cur_chara;

        for (const coop::PlayerNum p : coop::Players()) {
            if (held) {
                break;
            }
            held = Member(p.slot()) == chara || (p != coop::Resident() && BodyPlays(p) && g_bodies[PlayerSlot(p)].loaded_chara == chara);
        }
        if (!held && chara != MemberOf(player) && MemberAvailable(UserStatus, chara) && UserStatus->hp[chara] > 0) {
            return chara;
        }
    }
    return -1;
}

void Refuse(coop::PlayerNum player, Death &d, int note) {
    d.note = note;
    SoundOwner sound(player);
    SndSePlay(MENU_SOUND_REFUSE, -1, 0);
    std::printf("coop-deathmenu: player %d's %s refused: %s\n", player.n(), d.cursor == 0 ? "Stand-in Powder" : d.cursor == 1 ? "Leave" : "Request help",
                note != kNoNote ? NoteText(note) : "it waits");
}

void StandIn(coop::PlayerNum player, Death &d) {
    if (const int blocked = StandInBlocked(player); blocked != kNoNote) {
        Refuse(player, d, blocked);
        return;
    }
    if (BagHeld(player, ITEM_STAND_IN_POWDER) <= 0) {
        Refuse(player, d, kNoPowder);
        return;
    }
    const int chara = FreeMember(player);

    if (chara < 0 && deathrules::kStandInRefusesWithNoFree) {
        Refuse(player, d, kNoFree);
        return;
    }
    bool changed = false;

    if (player == coop::Resident()) {
        changed = PromptChangePlayer(chara, MemberWhy::kChange);
    } else {
        BodyScope body(BodySlotOf(player));

        changed = SetPick(player.slot(), chara, MemberWhy::kPick);
        if (changed) {
            d.stand_in = chara; // (a body lying down keeps its member until this is loaded: DeathMenuStandInFor)
        }
    }
    if (!changed) {
        Refuse(player, d, kNoFree);
        return;
    }
    SpendBagItem(player, ITEM_STAND_IN_POWDER);
    {
        SoundOwner sound(player);
        SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
    }
    // (up as the new member, with its own life: the down's own rule, a life above 0 while down, gets the player up on this tick or the next)
    std::printf("coop-deathmenu: player %d stands in as member %d with a Stand-in Powder at link tick %lld\n", player.n(), chara, (long long) NetplayLinkTick());
}

void Leave(coop::PlayerNum player, Death &d) {
    if (gameTask != GAME_TASK_PLAY) {
        Refuse(player, d, kNoNote); // (a scene or another way out under way: asked again once play is back)
        return;
    }
    const int before = player.host() ? (int) UserStatus->money : PartnerGilda(player);
    if (deathrules::kLeaveAlwaysHalf) {
        if (player.host()) {
            UserStatus->money = (u16) (before >> 1);
        } else {
            PartnerSetGilda(player, before >> 1);
        }
    }
    {
        SoundOwner sound(player);
        SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
    }
    std::printf("coop-deathmenu: player %d leaves the dungeon for half its gilda (%d -> %d) at link tick %lld\n", player.n(), before,
                deathrules::kLeaveAlwaysHalf ? before >> 1 : before, (long long) NetplayLinkTick());
    DownPlayerLeaves(player); // (up as the fade begins, as the Move page's leave)
    CoopWorldsExitBy(coop::PlayerToWire(player)); // (coop_worlds' int entries: frozen for the transitions item)
    MenuMapJumpMode = 1; // (the Escape's way out, as the menu's close takes it: GAME_TASK_MENU_CLOSE -> GAME_TASK_ESCAPE_INIT)
    gameTask = GAME_TASK_MENU_CLOSE;
    d = Death{};
}

// The call for help, presented on this copy: its player hears and sees it when on this floor and not the caller.
void HelpHeard(coop::PlayerNum caller) {
    const coop::MaybePlayer local = coop::LinkPlayer();
    const bool              hears = local.has() && local != caller && Here(local);
    const std::string       name = NetplayShownName(caller);

    std::printf("coop-deathmenu: player %d calls for help at link tick %lld: %s on player %d's copy\n", caller.n(), (long long) NetplayLinkTick(),
                hears ? "heard" : "not heard", local.n());
    if (!hears) {
        return;
    }
    HelpCallSound(caller, deathrules::kRequestSound);
    const std::string text = name + " is requesting a revive";

    NetplayShowPlayerNotice(caller, text.c_str(), deathrules::kPartyRowRequest);
}

// The last call heard from each player apart (its count and when), so one call that comes more than one way is heard once. coop-staleperson: a count
// is a call's number within one time down (Death.requests begins again with each), so the same one later is another call.
struct HeardCall {
    int       count = -1;
    long long at_ms = 0;
};
constexpr long long kSameCallMs = 1000; // (the knock-out before the next time down's menu, kFallTicks, is as long, and its first call comes after it)
HeardCall           g_heard_apart[kMaxPlayers] = {};
COOP_LOCAL(g_heard_apart, "this copy's calls for help heard from apart (presentation: a sound and a notice)");

void Request(coop::PlayerNum player, Death &d) {
    if (d.request_wait > 0) {
        Refuse(player, d, kNoNote);
        return;
    }
    d.request_wait = deathrules::kRequestWaitTicks;
    d.requests++;
    {
        SoundOwner sound(player);
        SndSePlay(MENU_SOUND_CONFIRM, -1, 0);
    }
    HelpHeard(player);
    CoopWorldsHelpCall(coop::PlayerToWire(player), MemberOf(player), d.requests, ReviveAnywhere()); // (the players apart: another world)
}

void StepOne(coop::PlayerNum player) {
    Death &d = g_death[player.slot()];

    // A body's Stand-in loaded (its load takes the new member's own down count, 0: it stands): retail's swapped_on_death, invincible 0xA0.
    if (d.stand_in >= 0 && player != coop::Resident() && BodyPlays(player) && g_bodies[PlayerSlot(player)].loaded_chara == d.stand_in) {
        BodyScope body(BodySlotOf(player));

        BodyHoldUnhurt(kReviveInvincible); // (root1 step 7b: her retail count)
        std::printf("coop-deathmenu: player %d stands up as member %d (life %d/%d) at link tick %lld\n", player.n(), d.stand_in, Life(), MaxLife(),
                    (long long) NetplayLinkTick());
        d.stand_in = -1;
    }

    if (!Here(player) || !PlayerDown(player)) {
        if (d.step != kNone) {
            std::printf("coop-deathmenu: player %d's death menu closes (%s) at link tick %lld\n", player.n(), Here(player) ? "up" : "gone",
                        (long long) NetplayLinkTick());
        }
        d = Death{};
        return;
    }
    if (d.request_wait > 0) {
        d.request_wait--;
    }
    d.ticks++;
    if (d.step == kNone) {
        d = Death{};
        d.step = kFalling;
        d.ticks = 0;
        return;
    }
    if (d.step == kFalling) {
        if (d.ticks >= deathrules::kFallTicks) {
            d.step = kMenu;
            d.ticks = 0;
            d.cursor = 0;
            std::printf("coop-deathmenu: player %d's death menu opens at link tick %lld (gilda %d, Stand-in Powder %d%s)\n", player.n(),
                        (long long) NetplayLinkTick(), player.host() ? (int) UserStatus->money : PartnerGilda(player), BagHeld(player, ITEM_STAND_IN_POWDER),
                        StandInBlocked(player) != kNoNote ? ", greyed" : "");
        }
        return;
    }
    // The menu: Up and Down move the hand (retail's two rows; the twin's three), Cross takes the row, Triangle asks for help (Jep's B: the
    // prompt under the box, not a row), Circle is refused (retail: it cannot be closed).
    const int was = d.cursor;
    const int rows = DeathMenuRetailLook() ? 2 : 3;

    if (DeathMenuRetailLook() && Pressed(player, kInputTriangle)) {
        std::printf("coop-deathmenu: player %d's Triangle (Request help) at link tick %lld\n", player.n(), (long long) NetplayLinkTick());
        const int row = d.cursor;

        d.cursor = 2; // (Request's refusal names the request)
        Request(player, d);
        d.cursor = row;
        return;
    }
    if (Pressed(player, kInputUp)) {
        d.cursor = (d.cursor + rows - 1) % rows;
    } else if (Pressed(player, kInputDown)) {
        d.cursor = (d.cursor + 1) % rows;
    }
    if (d.cursor != was) {
        d.note = kNoNote;
        SoundOwner sound(player);
        SndSePlay(MENU_SOUND_CURSOR, -1, 0);
        return;
    }
    if (Pressed(player, kInputCross)) {
        std::printf("coop-deathmenu: player %d takes row %d at link tick %lld\n", player.n(), d.cursor, (long long) NetplayLinkTick());
        switch (d.cursor) {
            case 0:
                StandIn(player, d);
                break;
            case 1:
                Leave(player, d);
                break;
            default:
                Request(player, d);
                break;
        }
    } else if (Pressed(player, kInputCircle)) {
        SoundOwner sound(player);
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
    }
}

} // namespace

bool ReviveAnywhere() {
    // (DC_COOP_TEST_REVIVE_ANYWHERE=1 on every copy: on for a test whose saved state was made with the key off; a shared key set in a
    // test's config would part from the state's settings)
    COOP_TEST_SWITCH(bool, test_on, TestEnvOn("DC_COOP_TEST_REVIVE_ANYWHERE"));
    return (dc::platform::ConfigGet().coop_revive_anywhere || test_on) && !Mutated("revive_local_only");
}

namespace {

// Players apart known to be down (their call, anywhere): their member and when they called (this copy's; the Items page's reach).
struct RemoteDown {
    int       member = -1;
    long long called_ms = 0;
    long long powder_ms = 0; // (coop-staleperson: when this copy's player last used a powder on them)
};
RemoteDown g_remote_down[kMaxPlayers] = {};
COOP_LOCAL(g_remote_down, "this copy's knowledge of players apart who called for help (the Items page's reach, on the menu's own copy)");

long long NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// The player apart (not on this world's floor) who plays chara, nobody none.
coop::MaybePlayer ApartPlayerOf(int chara) {
    for (const coop::PlayerNum p : coop::Players()) {
        // (not NetplayLinkUp: a copy apart has its link down; a copy alone with no co-op never gets here, DeathMenuOn)
        if (Member(p.slot()) == chara && !Here(p) && p != coop::Resident()) {
            return p;
        }
    }
    return {};
}

} // namespace

bool DeathMenuCallHeardApart() {
    for (const RemoteDown &r : g_remote_down) {
        if (r.member >= 0 && NowMs() - r.called_ms < 60000) {
            return true;
        }
    }
    return false;
}

void DeathMenuHelpHeardApart(int caller_no, int member, int count, bool anywhere, bool on_floor) {
    const coop::MaybePlayer local = coop::LinkedAs(); // (apart the link is down: this copy's own player by its link)
    const coop::MaybePlayer caller = coop::PlayerFromWire(caller_no);
    const bool              hears = anywhere || on_floor;

    if (caller.has() && anywhere) {
        g_remote_down[caller.get().slot()] = RemoteDown{member, NowMs(), g_remote_down[caller.get().slot()].powder_ms};
    }

    if (caller.none() || local == caller) {
        return;
    }
    // coop-staleperson: the first call of a player's next time down has the number of the last one's first, and was taken for it: not heard.
    // DC_COOP_MUTATE=call_number_alone (twin): by the number alone, as before.
    HeardCall &last = g_heard_apart[caller.get().slot()];

    if (last.count == count && (NowMs() - last.at_ms < kSameCallMs || Mutated("call_number_alone"))) {
        return;
    }
    last = HeardCall{count, NowMs()};
    std::printf("coop-deathmenu: player %d's call for help from apart (member %d, call %d): %s on player %d's copy at link tick %lld\n", caller.n(), member, count,
                hears ? "heard" : "not heard (its floor's alone)", local.n(), (long long) NetplayLinkTick());
    if (!hears) {
        return;
    }
    HelpCallMemberSound(member, deathrules::kRequestSound);
    const std::string text = NetplayShownName(caller) + " is requesting a revive";

    NetplayShowPlayerNotice(caller, text.c_str(), deathrules::kPartyRowRequest);
}

namespace {

// The Items page's reach for member chara: 0 the game's own rule (its player is here, or nobody plays it), 1 a revive may go to its
// player apart (revive from anywhere, it called for help within a minute), 2 refused (its player apart: local only, or no call).
int RevivePowderReach(int chara) {
    if (!DeathMenuOn() || chara < 0 || chara > 5) {
        return 0;
    }
    const coop::MaybePlayer p = ApartPlayerOf(chara);

    if (p.none()) {
        return 0;
    }
    const RemoteDown &r = g_remote_down[p.get().slot()];
    // (coop-staleperson: or till they are heard to be up again)
    const bool        called = r.member == chara && NowMs() - r.called_ms < 60000 && !CoopWorldsHeardUp(p.get(), chara, r.called_ms);

    // (coop-staleperson: a copy linked behind another has no way to tell a world apart of its powder: it was spent and nobody heard of it.
    // DC_COOP_MUTATE=powder_unsent (twin): offered there too, as before)
    return ReviveAnywhere() && called && (CoopWorldsReviveCanGo() || Mutated("powder_unsent")) ? 1 : 2;
}

// The view's lives while a local menu steps (this copy alone, put back within the step: never a write of the menu's).
struct ApartView {
    int  depth = 0; // (nested steps: the outer one's view stands)
    bool on = false;
    s16  real[6] = {};
    s16  shown[6] = {};
    int  reach[6] = {};
};
ApartView g_apart_view;
COOP_LOCAL(g_apart_view, "a local menu's view of the members played apart, inside its step on its own copy (put back before the step ends)");

} // namespace

void ApartReviveViewBegin(int owner) {
    if (g_apart_view.depth++ > 0) {
        return;
    }
    g_apart_view = ApartView{};
    g_apart_view.depth = 1;
    if (UserStatus == nullptr || !DeathMenuOn()) {
        return;
    }
    for (int chara = 0; chara < 6; chara++) {
        const int reach = RevivePowderReach(chara);

        g_apart_view.reach[chara] = reach;
        if (reach == 0) {
            continue;
        }
        g_apart_view.on = true;
        g_apart_view.real[chara] = UserStatus->hp[chara];
        g_apart_view.shown[chara] = reach == 1 ? (s16) 0 : (s16) std::max<int>(1, UserStatus->hp[chara]);
        UserStatus->hp[chara] = g_apart_view.shown[chara];
    }
    (void) owner;
}

void ApartReviveViewCheck(int owner) {
    if (!g_apart_view.on || UserStatus == nullptr || g_apart_view.depth != 1) {
        return;
    }
    for (int chara = 0; chara < 6; chara++) {
        const int reach = g_apart_view.reach[chara];

        if (reach == 0) {
            continue;
        }
        const coop::MaybePlayer p = ApartPlayerOf(chara);

        if (reach == 1 && g_apart_view.shown[chara] == 0 && UserStatus->hp[chara] > 0 && p.has()) {
            g_remote_down[p.get().slot()] = RemoteDown{-1, 0, NowMs()};
            CoopWorldsReviveSend(coop::PlayerToWire(p), owner); // (coop_worlds' int entries: frozen for the transitions item)
            std::fprintf(stderr, "coop-deathmenu: player %d's Revival Powder goes to player %d apart (member %d) at link tick %lld\n", owner, p.n(), chara,
                        (long long) NetplayLinkTick());
        }
        UserStatus->hp[chara] = g_apart_view.shown[chara];
    }
}

void ApartReviveViewEnd() {
    if (g_apart_view.depth > 1) {
        g_apart_view.depth--;
        return;
    }
    if (!g_apart_view.on || UserStatus == nullptr) {
        g_apart_view = ApartView{};
        return;
    }
    for (int chara = 0; chara < 6; chara++) {
        if (g_apart_view.reach[chara] != 0) {
            UserStatus->hp[chara] = g_apart_view.real[chara];
        }
    }
    g_apart_view = ApartView{};
}

void DeathMenuReviveFromApart(int downed_no, int reviver, std::uint32_t gift) {
    const coop::MaybePlayer downed = coop::PlayerFromWire(downed_no);

    if (UserStatus == nullptr || !Here(downed) || !PlayerDown(downed)) {
        std::printf("coop-deathmenu: player %d's revive from player %d apart: not down here (nothing to do)\n", downed_no, reviver);
        InventoryPowderBack(downed_no, reviver, gift); // coop-staleperson
        return;
    }
    if (downed == coop::Resident()) {
        const int chara = UserStatus->cur_chara;

        UserStatus->ailments[chara] = 0;
        UserStatus->hp[chara] = (s16) std::max(1, UserStatus->max_hp[chara] >> 1);
    } else {
        BodyScope body(BodySlotOf(downed.get()));

        SetLife(std::max(1, MaxLife() >> 1));
    }
    std::printf("coop-deathmenu: player %d revived from apart by player %d's Revival Powder at link tick %lld\n", downed.n(), reviver,
                (long long) NetplayLinkTick());
}

void DeathMenuPowderCameBack(int downed_no) {
    for (const coop::PlayerNum p : coop::Players()) {
        // (not this copy's player's: none used, or so long ago that this one is another player's)
        if (p.slot() + 1 != downed_no || g_remote_down[p.slot()].powder_ms == 0 || NowMs() - g_remote_down[p.slot()].powder_ms > 30000) {
            continue;
        }
        g_remote_down[p.slot()].powder_ms = 0;
        const std::string text = NetplayShownName(p) + " is not down: your Revival Powder is back";

        NetplayShowPlayerNotice(p, text.c_str(), deathrules::kPartyRowUp);
    }
}

bool DeathMenuOn() {
    return Enabled() && !Mutated("deathmenu_off");
}

bool DeathMenuRetailLook() {
    return !Mutated("deathmenu_box");
}

int DeathMenuStandInFor(int player_no) {
    const coop::MaybePlayer player = coop::PlayerFromWire(player_no);

    return DeathMenuOn() && player.has() ? g_death[player.get().slot()].stand_in : -1;
}

void DeathMenuStep() {
    if (!DeathMenuOn() || UserStatus == nullptr) {
        return;
    }
    // The game over (every player down: the game's own death and its way out) closes every menu.
    if (gameTask == GAME_TASK_DEAD || gameTask == GAME_TASK_DEAD_GAMEOVER || gameTask == GAME_TASK_DEAD_CHANGE_CHARA ||
        gameTask == GAME_TASK_EXIT_FADE_START || gameTask == GAME_TASK_EXIT_FADE_WAIT) {
        for (const coop::PlayerNum player : coop::Players()) {
            if (g_death[player.slot()].step != kNone) {
                std::printf("coop-deathmenu: player %d's death menu closes (the game over) at link tick %lld\n", player.n(), (long long) NetplayLinkTick());
            }
            g_death[player.slot()] = Death{};
        }
        return;
    }
    for (const coop::PlayerNum player : coop::Players()) {
        StepOne(player);
    }
}

bool DeathMenuUp(coop::MaybePlayer player) {
    return DeathMenuOn() && player.has() && g_death[player.get().slot()].step != kNone;
}

bool DeathMenuUp(int player_no) {
    return DeathMenuUp(coop::PlayerFromWire(player_no));
}

bool DeathMenuView(coop::MaybePlayer who, int *cursor, bool *standin_grey, bool *request_waits, const char **note, int *gilda, int *powders) {
    if (!DeathMenuOn() || who.none() || g_death[who.get().slot()].step != kMenu || UserStatus == nullptr) {
        return false;
    }
    const coop::PlayerNum player = who.get();
    const Death          &d = g_death[player.slot()];

    *cursor = d.cursor;
    *standin_grey = StandInBlocked(player) != kNoNote;
    *request_waits = d.request_wait > 0;
    *note = NoteText(d.note);
    *gilda = player.host() ? (int) UserStatus->money : PartnerGilda(player);
    *powders = BagHeld(player, ITEM_STAND_IN_POWDER);
    return true;
}

void DeathMenuReset() {
    for (Death &d : g_death) {
        d = Death{};
    }
}

} // namespace coop
