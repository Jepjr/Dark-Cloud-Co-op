// coop-actorswap: the player table and the actor swap (coop_actor.hpp says what and why).

#include "coop/game_ns.hpp"
#include "coop/coop_split.hpp" // coop-ingamelobby: SplitHeldByLobby
#include "coop/coop_opener.hpp" // coop-opt7
#include "coop/coop_actor.hpp"
#include "coop/coop_perf.hpp" // root1 step 0: CoopPerfStepMsSoFar

#include <libvu0.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "character.hpp"
#include "dun/gameloop.hpp"
#include "gamepad.hpp"
#include "gamepad.hpp"
#include "btmisc.hpp"
#include "dataread.hpp"
#include "frame.hpp"
#include "weaponeffect.hpp" // root1 step 5: each body's weapon trail
#include "itembombeffect.hpp"
#include "itemdata.hpp" // coop-feathersync: ITEM_DUNGEON_START
#include "mainitemmodel.hpp"
#include "shot_freefuncs.hpp"
#include "dngmessageman.hpp"
#include "dungeonmap.hpp" // coop-v04-doorstuck: DNG_EVENT_NONE (a fresh step state's event)
#include "menu_draw.hpp"
#include "menu_dungeon.hpp"
#include "savedata.hpp"
#include "snd.hpp"
#include "sound_effect.h"
#include "userstatus.hpp"

#include "coop/coop.hpp"
#include "coop/coop_audio.hpp"
#include "coop/coop_combat.hpp" // root1 step 7b: PulseExchange
#include "coop/coop_core.hpp"
#include "coop/coop_fullmenu.hpp" // coop-localmenu: the menus each player runs
#include "coop/coop_townmenu.hpp"
#include "coop/coop_inventory.hpp"
#include "coop/coop_interact.hpp" // coop-seed071: the question's and the prompts' command handlers
#include "coop/coop_message.hpp"
#include "coop/coop_present.hpp" // coop-router: the swapped player's presentation
#include "coop/coop_party.hpp"
#include "coop/netplay.hpp"
#include "coop/netplay_cmd.hpp"
#include "coop/snapshot_state.hpp"
#include "coop/coop_state.hpp"

#include "btactstatus.hpp" // root1 step 2: BtActStatus, one per player
#include "dun/motiondrive.hpp" // root1 step 7a: MotionDriveHealCounter, one per player

namespace dc::game {
class CFrameVu1;
extern CFrameVu1 *CharaFrame;
// root1 step 2: DunPlayerStep's own counters (recipe 0043, port/src/game/dun/movechara.cpp), its function statics before
extern s32 DunStepMaskCount;
extern s32 DunStepHumCount;
extern s32 DunStepHumId;
extern s32 BtDamageSoundWait; // root1 step 7b: BtCheckDamageProc's blocked sound wait (gameloop.cpp)
// root1 step 1: the player a body's run of DunPlayerStep is for (0: the game's player's own step, which owns the world's frame), and a
// body's ask of the frame (the task it would switch to)
extern s32 DunStepBody;
extern s32 DunStepAsked;
extern int poison_counter; // BtStatusErrStep's (root1 step 7a)
// root1 design E: the key and battle actions' own counters, their function statics before (charakey.cpp UngagaKey_Play's charged
// hold; gameloop.cpp BattleActionPlay_Ozumond*'s flash, shot and waits, and their dmg_check_wait)
extern s32 UngagaKeyWait;
extern s32 BtOzumondFlashCount;
extern s32 BtOzumondShotCount;
extern s32 BtOzumondHWait;
extern s32 BtOzumondFWait;
extern s32 dmg_check_wait;
extern float targetCursorCnt; // root1 step 8: the lock-on cursor's count (gameloop.cpp setTargetCursor's keep: 8 lets go)
extern s32 ozumond_snd_cnt; // root1 step 6b: Osmond's shot sound cadence (each copy's own, as his hum's)
} // namespace dc::game

namespace coop {

namespace {

// An entry's own storage for what player 2 keeps in other modules (her bag in coop_inventory): the players past 2 have it here
// until their own modules exist (the six-player plan). Their body and member are in g_bodies since coop-six wave 1.
struct Player {
    CGamePad      pad{};
    // The item models this entry loaded into retail's item model pool for its throws (activeItem.models: model slot, item).
    int           throw_model[3] = {-1, -1, -1};
    int           throw_item[3] = {-1, -1, -1};
    std::uint8_t  in_menu = 0; // coop-localmenu: the menus open (ActorMenuKind bits), as the commands set them
    // root1 step 9: retail's quick-use run state for this player (activeItem.item, activeItem.model: what its slots run, the model slots
    // its hand items draw with in the floor's item pool, [8] the one in its hand) and its thirst's stand (UserStatus->water_drain_disable),
    // exchanged with the game's by the swap as its step state is. Kept here, not in g_step: a body's model slots are its own references
    // in the pool (BodySlotModels), never the game's player's, so a joiner starts with none (-1).
    s32           slot_item[4] = {-1, -1, -1, -1};
    s32           slot_model[9] = {-1, -1, -1, -1, -1, -1, -1, -1, -1};
    s32           drain_off = 0;
};

Player g_players[kMaxPlayers];
COOP_SHARED(g_players);

// The swap under way: who, and what the exchange keeps to put back exactly.
struct Swapped {
    int           index = -1;
    CCharacter   *body = nullptr; // the entry's body CharaMain was exchanged with (null: none)
    CFrameVu1    *chara_frame = nullptr;
    s32           unit_now = 0;
    sceVu0FVECTOR partner_pos = {};
    sceVu0FVECTOR partner_heading = {};
    bool          bags = false;
    // A stand-in member (one the party has not joined: its life is CurBody().stand_in_life's, not the status's) has its
    // life in the status for the swap, as retail reads it; the status's own values are put back after.
    int           stand_in = -1;
    s16           status_hp = 0, status_max_hp = 0, status_next_hp = 0, status_life_step = 0, in_hp = 0;
    int           stand_in_life = -1;
    // The player's weapon as retail's actions read it (NowWeaponHave: the equipped weapon with its attachments counted,
    // SetWeaponAttachStatus), made for the swapped-in member and put back after.
    WEAPON_HAVE   weapon_have{};
    bool          weapon_kept = false;
    // The dungeon's message window (DngMessMan) as it stood: one set inside the swap is the swapped player's (DngMesBy).
    s32           dng_message = 0, dng_timer = 0;
    std::optional<SoundOwner> sound;
    std::optional<MessageBy>  message;
} g_swap;
COOP_LOCAL(g_swap, "one swap's: the resident's values, put back before the swap's call returns (nothing between ticks)");



// root1 step 2 (v0.4 root 1, step 2: per-actor statics): what retail's player step (DunPlayerStep, recipe 0043) keeps between ticks
// for its player, in the game's globals and its own counters, one set per player. The resident's (player 1's, or whoever is the game's
// player) are the globals themselves; entry k's are g_step[k], exchanged with the globals by the swap as the body is, so a body's run
// of the step reads and leaves its own. Every global DunPlayerStep writes is named in debug\build\steplint.txt: actor (here: the
// list below), frame (the game's player's alone: root1 step 1's DunStepOwnsFrame) or world; steplint.py (the dev build) refuses a write
// to one that is not, and an actor name missing below. Each entry starts every floor as the resident's floor start leaves his
// (ActorStepFloorStart). Shared state (every copy runs every body alike): in the state set and the checksum's sum, one sum a player.
// X(the global, the field's name)
#define COOP_ACTOR_STEP_FIELDS(X)                                                                                                \
    X(BtActStatus, act) X(velo__2, velo) X(velo2, velo_right) X(veloOld, velo_old) X(blowVelo, blow_velo) X(run_speed, run)     \
    X(stickVector, stick) X(stickVector2, stick2) X(BtBySpeedFlag, by_speed) X(lockOnTargetFlag, lock_on)                       \
    X(lockOnTargetNo, lock_no) X(targetCursorShiftNo, shift_no) X(targetCursorShiftRot, shift_rot) X(targetCursorCnt, cursor) X(ruby_effect_id, ruby_effect) \
    X(DeadKeyWait, dead_wait) X(DeadKeyStartWait, dead_start_wait) X(itemNowSel, item_sel) X(activeItem.now, item_now)          \
    X(iventActive, event_active) X(iventMarker, event_marker) X(iventInfo, event_info) X(BtEventItemNo, event_item)             \
    X(driveNoInterpolate, no_interpolate) X(BombInfo, bomb) X(ref_off, moved) X(DunStepMaskCount, mask_count) X(DunStepAsked, asked) \
    X(poison_counter, poison) X(MotionDriveHealCounter, heal) X(UngagaKeyWait, ungaga_wait) X(BtOzumondFlashCount, ozumond_flash)           X(BtOzumondShotCount, ozumond_shot) X(BtOzumondHWait, ozumond_h_wait) X(BtOzumondFWait, ozumond_f_wait) X(dmg_check_wait, dmg_wait)

#define COOP_ACTOR_STEP_MEMBER(global, field) std::remove_cv_t<decltype(global)> field{};
struct ActorStep {
    COOP_ACTOR_STEP_FIELDS(COOP_ACTOR_STEP_MEMBER)
};
ActorStep g_step[kMaxPlayers];
COOP_SHARED(g_step);

// The step's presentation counters (Osmond's hum: which of its sounds, when), each copy's own as they were (snapshot-allow's !lines).
struct ActorStepOwn {
    s32 hum_count = 0, hum_id = 0, damage_sound = 0, ozumond_sound = 0;
};
ActorStepOwn g_step_own[kMaxPlayers];
COOP_LOCAL(g_step_own, "draw: the step's sound cadence per player, as DunPlayerStep's own counters were (each copy's)");

template <typename T> void StepExchange(T &a, T &b) {
    T held;

    std::memcpy(&held, &a, sizeof(T));
    std::memcpy(&a, &b, sizeof(T));
    std::memcpy(&b, &held, sizeof(T));
}

void ExchangeStep(int index) {
    ActorStep &entry = g_step[index];

#define COOP_ACTOR_STEP_SWAP(global, field) StepExchange(global, entry.field);
    COOP_ACTOR_STEP_FIELDS(COOP_ACTOR_STEP_SWAP)
#undef COOP_ACTOR_STEP_SWAP
}

// (each copy's own: apart from the shared set, replaylint)
void ExchangeStepSound(int index) {
    StepExchange(DunStepHumCount, g_step_own[index].hum_count);
    StepExchange(DunStepHumId, g_step_own[index].hum_id);
    StepExchange(BtDamageSoundWait, g_step_own[index].damage_sound);
    StepExchange(ozumond_snd_cnt, g_step_own[index].ozumond_sound);
}

void ResetStepSound() {
    for (ActorStepOwn &own : g_step_own) {
        own = ActorStepOwn{};
    }
}

// root1 step 9: entry index's quick-use run state with the game's (Player::slot_item, slot_model, drain_off), and its slot in hand: with
// its own bag in (the swap's bags), retail's itemNowSel and activeItem.now are its bag's pick (P2Bag::selected, what its HUD draws and
// its profile keeps), written back as its step left them.
void ExchangeQuickUse(int index, bool in) {
    const bool bags = OwnBags(); // (the swap's bags: its own bag is in)
    Player &p = g_players[index];

    if (!in && bags) {
        BodyScope scope(index);

        BodyBag().selected = std::clamp((int) itemNowSel, 1, 3);
    }
    // its hand model (activeItem.model[8], a slot of the floor's item pool) is in its hand (ITEM_MODEL_HAND) only inside its swap, parked
    // (ITEM_MODEL_LOADED) outside it: retail's item draw (CMainItemModel::Draw, at the game's player's hand) leaves it, its body's draw
    // draws it at its own hand (DrawBodyHandModels)
    CMainItemModel *pool = activeItem.models;
    const auto      park = [&](int hand, int from, int to) {
        if (pool != nullptr && hand >= 0 && hand < 16 && pool->model[hand] == from) {
            pool->model[hand] = to;
        }
    };

    if (in) {
        park(p.slot_model[8], ITEM_MODEL_LOADED, ITEM_MODEL_HAND);
    }
    std::swap_ranges(activeItem.item, activeItem.item + 4, p.slot_item);
    std::swap_ranges(activeItem.model, activeItem.model + 9, p.slot_model);
    std::swap(UserStatus->water_drain_disable, p.drain_off);
    if (!in) {
        park(p.slot_model[8], ITEM_MODEL_HAND, ITEM_MODEL_LOADED);
    }
    if (in && bags) {
        BodyScope scope(index);

        itemNowSel = std::clamp((int) BodyBag().selected, 1, 3);
        activeItem.now = itemNowSel;
    }
}

bool Leak() {
    static const bool leak = Mutated("actorswap_leak");
    return leak;
}

CCharacter *Body(int index) {
    // coop-six wave 1: every entry past the resident has its body in g_bodies (only slot 1's is loaded while two play).
    // (coop-ownobjsweep: by shared state, BodyObject; it read the copy's own object, so a swap exchanged a body on one copy alone)
    return index >= 1 ? BodyObject(index) : nullptr;
}

// The body's own pointers that may point into the body itself: cloth (it starts at cloth_buf) and each motion set's
// (motion[0] and shadow_motion[0] are motion_type and shadow_motion_type, the others motion_storage's; found by the
// self-test's scan, 2026-10-30). A body swap rebases them to the object they now sit in.
template <typename F> void ForOwnPointers(CCharacter &c, F &&visit) {
    visit(reinterpret_cast<void **>(&c.cloth));
    for (int i = 0; i < CHARA_MOTION_MAX; i++) {
        visit(reinterpret_cast<void **>(&c.motion[i]));
        visit(reinterpret_cast<void **>(&c.shadow_motion[i]));
    }
}

void Rebase(CCharacter &now, const CCharacter *was) {
    const auto from = reinterpret_cast<std::uintptr_t>(was);
    const auto to = reinterpret_cast<std::uintptr_t>(&now);

    ForOwnPointers(now, [&](void **field) {
        const auto value = reinterpret_cast<std::uintptr_t>(*field);

        if (value >= from && value < from + sizeof(CCharacter)) {
            *field = reinterpret_cast<void *>(value - from + to);
        }
    });
}

// CharaMain's bytes and another body's, exchanged, each body's own pointers rebased.
void ExchangeBodies(CCharacter &a, CCharacter &b) {
    alignas(CCharacter) static unsigned char held[sizeof(CCharacter)];
    auto *pa = reinterpret_cast<unsigned char *>(&a);
    auto *pb = reinterpret_cast<unsigned char *>(&b);

    std::memcpy(held, pa, sizeof held);
    std::memcpy(pa, pb, sizeof held);
    std::memcpy(pb, held, sizeof held);
    Rebase(a, &b);
    Rebase(b, &a);
}

// Words in a body that point inside the body itself, other than the ones the swap rebases: a body swap would leave them
// pointing at the other object. The self-test prints how many (0 expected; ForOwnPointers grows by what it finds).
int SelfPointers(const CCharacter &c) {
    const auto  from = reinterpret_cast<std::uintptr_t>(&c);
    const auto  to = from + sizeof(CCharacter);
    const auto *words = reinterpret_cast<const std::uintptr_t *>(&c);
    int         found = 0;
    std::vector<const void *> rebased;

    ForOwnPointers(const_cast<CCharacter &>(c), [&](void **field) { rebased.push_back(field); });
    for (std::size_t i = 0; i < sizeof(CCharacter) / sizeof(std::uintptr_t); i++) {
        if (std::find(rebased.begin(), rebased.end(), &words[i]) != rebased.end()) {
            continue;
        }
        if (words[i] >= from && words[i] < to) {
            if (found == 0) {
                std::fprintf(stderr, "actor: body self-pointer at +0x%zx (to +0x%zx)\n", i * sizeof(std::uintptr_t), (std::size_t) (words[i] - from));
            }
            found++;
        }
    }

    return found;
}

// coop-six (G1): every entry's pack, quick-use uses and purse are its body's bag's (BodyBag: player 2's for entry 1, g_more for players
// 3-6), read in that body's scope, so a player's bag has one home whether a swap or the pickup code reaches it.
ITEM_PACK *Pack(int index) {
    BodyScope scope(index);

    return &PartnerPack();
}

std::int32_t *ActiveVol(int index) {
    BodyScope scope(index);

    return PartnerActiveItemVol();
}

// The member entry index plays, and where it is kept (player 2's in CurBody(), as an int).
void ExchangeChara(int index) {
    if (UserStatus == nullptr) {
        return;
    }

    int &kept = g_bodies[index].loaded_chara; // coop-six wave 1: each entry's body keeps its member

    if (kept < 0) {
        return;
    }

    const int resident = UserStatus->cur_chara;

    UserStatus->cur_chara = (s8) kept;
    kept = resident;
}

void ExchangePurse(int index) {
    const int resident = UserStatus->money;

    BodyScope scope(index); // coop-six (G1): the body's own purse (player 2's for entry 1)

    UserStatus->money = (u16) PartnerGilda();
    PartnerSetGilda(resident);
}

// The sequences held (every copy alike: taken and released in the lockstep's step), as fixed records so the state set carries
// them and the checksum compares them (R2 5c, Jep 11-27: a std::vector of std::string before, in neither).
struct Waiting {
    char sequence[32] = {}; // (empty: the record is free)
    int  holder = -1;
    int  waiter = -1;
};

Waiting g_sequences[8];
COOP_SHARED(g_sequences);

} // namespace


PlayerRgb PlayerColour(int player) {
    static constexpr PlayerRgb kColours[kMaxPlayers] = {
        {244, 142, 226}, // 1 pink: retail's own arrow
        {0x10, 0xFF, 0xC0}, // 2 teal (coop-uinotice's)
        {255, 220, 60},  // 3 yellow
        {90, 220, 90},   // 4 green
        {255, 150, 40},  // 5 orange
        {170, 120, 255}, // 6 violet
    };

    return kColours[player >= 1 && player <= kMaxPlayers ? player - 1 : 0];
}

const char *PlayerColourName(int player) {
    static const char *const kNames[kMaxPlayers] = {"pink", "teal", "yellow", "green", "orange", "violet"};

    return player >= 1 && player <= kMaxPlayers ? kNames[player - 1] : "pink";
}

PlayerRgb PlayerColour(coop::MaybePlayer player) {
    return PlayerColour(player.has() ? player.get().slot() + 1 : 0);
}

const char *PlayerColourName(coop::MaybePlayer player) {
    return PlayerColourName(player.has() ? player.get().slot() + 1 : 0);
}

int ActorNumber(int index) {
    return index + 1;
}

bool ActorPresent(int index) {
    if (index == 0) {
        return true;
    }

    // coop-six wave 1: an entry plays when its body is up (only slot 1 has one while two play).
    return index >= 1 && index < kMaxPlayers && Enabled() && BodyLoaded(index); // (coop-ownobjsweep: shared state)
}

int ActorChara(int index) {
    if (index < 0 || index >= kMaxPlayers) {
        return -1;
    }

    const auto kept = [](int i) { return g_bodies[i].loaded_chara; }; // coop-six wave 1
    const int  status = UserStatus != nullptr ? UserStatus->cur_chara : -1;

    // Swapped in, an entry's member is in the globals and the resident's is kept in that entry's place.
    if (g_swap.index > 0 && index == g_swap.index) {
        return status;
    }
    if (index == 0) {
        return g_swap.index > 0 ? kept(g_swap.index) : status;
    }

    return kept(index);
}

int ActorLocalIndex() {
    const coop::MaybePlayer local = coop::LinkPlayer();

    return local.has() ? local.get().slot() : 0;
}

void ActorTableTrace() {
    static const bool on = TestEnvOn("DC_COOP_TEST_PLAYERS");
    COOP_LOCAL_FN(log) static bool       said = false;

    COOP_TEST_TRACE_RESET(said, false);
    if (!on || said || !ActorPresent(1)) {
        return;
    }

    said = true;
    std::string entries;

    for (int i = 0; i < kMaxPlayers; i++) {
        entries += " [" + std::to_string(ActorNumber(i)) + " " + (ActorPresent(i) ? "present" : "absent") + " " + std::to_string(ActorChara(i)) + "]";
    }
    std::fprintf(stderr, "players: local index %d;%s\n", ActorLocalIndex(), entries.c_str());
    std::fflush(stderr);
}

// ---- coop-localmenu stage 2: the in-menu bits (coop_actor.hpp) -------------------------------------------------------------

namespace {

// Per copy, never state: the kinds this copy last sent for each player it runs, and the link tick it sent them on.
std::uint8_t g_menu_sent[kMaxPlayers] = {};
COOP_LOCAL(g_menu_sent, "the kinds this copy last sent for each player it runs (per copy, never state)");
std::int64_t g_menu_sent_at[kMaxPlayers] = {};
COOP_LOCAL(g_menu_sent_at, "the link tick this copy sent them on (per copy, never state)");
// A command sent waits its input delay before it applies; one not applied after this (a state load put other bits) goes again.
constexpr std::int64_t kMenuResendTicks = 120;
bool         g_menu_handler = false;
COOP_CONST(g_menu_handler, "its command handler registered once (set at the first use, then true on every copy)");

// The menus a player's own engine runs on this copy now.
std::uint8_t MenusRunning(int player) {
    return (std::uint8_t) ((FullMenuRunsFor(player) ? kActorMenuFull : 0) | (CoopTownMenuRunsFor(player) ? kActorMenuTown : 0) |
                           (FullMenuRunsLocalFor(player) || CoopTownMenuRunsLocalHere(player) ? kActorMenuLocal : 0) |
                           (coop::PlayerFromWire(player) == coop::LinkPlayer() && SplitHeldByLobby() ? kActorMenuHeld : 0)); // (coop-ingamelobby: the pause rule)
}

// kCmdMenu: a = the kinds open, b = the player (1 up). Linked, a copy speaks for its own player alone.
void ApplyMenu(int sender, const NetCommand &command, std::int64_t tick) {
    const int player = command.b;

    if (player < 1 || player > kMaxPlayers || (NetplayLinkUp() && player != sender)) {
        std::fprintf(stderr, "actor: menu command for player %d from player %d refused at tick %lld\n", player, sender, (long long) tick);
        return;
    }

    Player &entry = g_players[player - 1];

    if (entry.in_menu != command.a) {
        const bool closed_local = (entry.in_menu & kActorMenuLocal) != 0 && (command.a & kActorMenuLocal) == 0;
        const bool was_town = (entry.in_menu & kActorMenuTown) != 0; // coop-stage4: a town's local menu closes the town's way

        std::fprintf(stderr, "actor: player %d's menus %d -> %d at tick %lld\n", player, (int) entry.in_menu, (int) command.a, (long long) tick);
        entry.in_menu = command.a;
        if (closed_local && was_town) {
            CoopTownMenuClosedByCommand(player, (int) command.c, (long long) tick);
        } else if (closed_local) {
            FullMenuClosedByCommand(player, (int) command.c);
        }
    }
}

} // namespace

// root1 step 5: the blade a body's trail is bound to: its weapon's while it holds it (WeaponFxExchange, coop_party.cpp), null none.
CFrame *BodyWeaponFrame(int index) {
    const Partner &body = g_bodies[index];

    return body.weapon != nullptr && body.weapon_loaded ? body.weapon->frame : nullptr;
}

// coop-soakfix5 (the soak's leave seed 1167: OUT OF SYNC at tick 60 after a dropped player's new copy rejoined by
// the host's resync, parts "in menu" 00000006 against 00000000, menus, stages): the rejoin's link runs link ticks 1-33 before its
// resync on two copies that are not alike, and on hers his pad opened his town menu at tick 33 (ActorMenuOpenHere: his bits town
// and local on her copy alone; his own copy stood elsewhere). The resync's session reset closed every menu engine on both copies
// but left the bits, which no command could clear: only his copy speaks for him, and its engine and bits were both closed. Her
// copy's town then ran under his menu. The bits go with the engines: none, and nothing sent, so a menu still running (a merge's
// carried one, its reopen) sends its bits again and every copy takes them on one tick. DC_COOP_MUTATE=resync_menubits_kept
// (twin): each copy keeps its bits through the resync, as before.
void ActorMenusResetForResync(int slot_alone) {
    if (Mutated("resync_menubits_kept")) {
        return;
    }
    for (int i = 0; i < kMaxPlayers; i++) {
        if (slot_alone >= 0 && i != slot_alone) {
            continue; // (coop-rejoin: one gone player's alone, PlayerForget)
        }
        if (g_players[i].in_menu != 0) {
            std::fprintf(stderr, "actor: player %d's menus %d -> 0 at the %s (tick %lld)\n", ActorNumber(i), (int) g_players[i].in_menu,
                         slot_alone >= 0 ? "player's going" : "resync", (long long) NetplayLinkTick());
        }
        g_players[i].in_menu = 0;
        g_menu_sent[i] = 0;
        g_menu_sent_at[i] = 0;
    }
}

void ActorMenuOpenHere(int player, std::uint8_t kinds) {
    if (player < 1 || player > kMaxPlayers) {
        return;
    }

    Player &entry = g_players[player - 1];

    std::fprintf(stderr, "actor: player %d's menus %d -> %d at tick %lld\n", player, (int) entry.in_menu, (int) (entry.in_menu | kinds),
                 (long long) NetplayLinkTick());
    entry.in_menu |= kinds;
}

bool PlayerInMenu(MaybePlayer player, std::uint8_t kinds) {
    return player.has() && (g_players[player.get().slot()].in_menu & kinds) != 0;
}

bool PlayerInMenu(int player, std::uint8_t kinds) {
    return PlayerInMenu(PlayerFromWire(player), kinds);
}

std::uint32_t ActorMenuBits() {
    std::uint32_t bits = 0;

    for (int i = 0; i < kMaxPlayers; i++) {
        bits |= (std::uint32_t) (g_players[i].in_menu & 0xF) << (4 * i);
    }
    return bits;
}

void ActorMenuSync() {
    if (!g_menu_handler) {
        NetplaySetCommandHandler(kCmdMenu, ApplyMenu);
        PresentInstall(); // coop-opt7: kCmdPresent, on every copy from its first tick
        // (twin: at a menu's opening on this copy alone, as before)
        FullMenuCommandHandlers();
        // coop-seed071 (the 3-copy soak seed 20261124071's twin test): the trade or revive question and the use prompts were handled from
        // this copy's own first ask or opening (QuestionHandlerOnce, PromptHandlerOnce). A copy that joined by the host's state set with
        // one open (carried since coop-soak3desync) had never asked, so the answer's command found no handler there: player 2's withdrawal
        // closed her question on the host and her copy and not on player 3's, and the copies parted. Every copy from its first tick now, as
        // the menus' commands. DC_COOP_MUTATE=question_handler_at_ask (twin): at this copy's own first ask or opening, as before.
        if (!Mutated("question_handler_at_ask")) {
            QuestionCommandHandler();
            UsePromptCommandHandler();
        }
        g_menu_handler = true;
    }

    CoopMenuHandsBack(); // coop-forcedclose

    const coop::MaybePlayer local = coop::LinkPlayer();

    for (int i = 0; i < kMaxPlayers; i++) {
        const int player = ActorNumber(i);

        // Alone, a player who left (the link down with their menu open) has none.
        if (local.has() && coop::PlayerAtSlot(i) != local) {
            continue;
        }

        // (v03pt2 item 9: apart, local 0, this copy's own player's menus are its own engine's: player 2-6 has no body entry here then, and
        // its menu read 'none' and closed at the split. DC_COOP_MUTATE=her_menu_ends_alone (twin): none, as before.)
        const bool         own = !local.has() && coop::PlayerAtSlot(i) == coop::OwnPlayer() && !Mutated("her_menu_ends_alone");
        const std::uint8_t now = local.has() || ActorPresent(i) || own ? MenusRunning(player) : 0;
        const std::int64_t tick = NetplayLinkTick();

        // A state load (a merge, a resync) can bring bits other than the last sent: the command goes again when the bits
        // still disagree with the engine once the last has had its time to apply.
        if (now == g_menu_sent[i] && (now == g_players[i].in_menu || (tick >= g_menu_sent_at[i] && tick < g_menu_sent_at[i] + kMenuResendTicks))) {
            continue;
        }

        const bool town_closes = (g_menu_sent[i] & kActorMenuTown) != 0 && (now & kActorMenuTown) == 0; // coop-stage4

        g_menu_sent[i] = now;
        g_menu_sent_at[i] = tick;
        if (Mutated("menubit_here")) {
            std::fprintf(stderr, "actor: player %d's menus %d -> %d at tick %lld\n", player, (int) g_players[i].in_menu, (int) now, (long long) tick);
            g_players[i].in_menu = now;
            continue;
        }

        NetCommand command;

        command.kind = kCmdMenu;
        command.a = now;
        command.b = (std::uint16_t) player;
        command.c = (now & kActorMenuLocal) != 0 ? 0u : town_closes ? (std::uint32_t) CoopTownMenuCloseJump(player) : (std::uint32_t) FullMenuCloseJump(player);
        NetplayQueueCommand(command);
    }
}

int ActorSwapped() {
    return g_swap.index;
}

int ActorPresenting() {
    return g_swap.index >= 0 ? ActorNumber(g_swap.index) : 0;
}

void ActorStepFloorStart() {
    if (DunStepBody != 0) { // (a swap under way: never at a floor's start)
        return;
    }
    for (PlayerNum p : Joiners()) {
        ActorStep &entry = g_step[p.slot()];

#define COOP_ACTOR_STEP_TAKE(global, field) std::memcpy(&entry.field, &(global), sizeof(global));
        COOP_ACTOR_STEP_FIELDS(COOP_ACTOR_STEP_TAKE)
#undef COOP_ACTOR_STEP_TAKE
        entry.asked = -1;
    }
    for (PlayerNum p : Joiners()) { // root1 step 9: the floor's item pool is made afresh: no body holds a model slot in it
        std::fill(std::begin(g_players[p.slot()].slot_item), std::end(g_players[p.slot()].slot_item), -1);
        std::fill(std::begin(g_players[p.slot()].slot_model), std::end(g_players[p.slot()].slot_model), -1);
        g_players[p.slot()].drain_off = 0;
    }
    ResetStepSound();
}

// root1 slot fix (coop-v04 desync, test_arrivals: her catch-up into his story arrival OUT OF SYNC at 180 on g_step[1], player 2's poison clock
// 63 on his copy, 0 on hers): every entry's step state as a fresh session has it, on every copy (CoopResetForSession). A catch-up's
// checkpoint carries no raw block (a resync alone does: RawTake), so an entry kept from the floor the copies left apart was each copy's own
// in the town: his kept player 2's body's clock from the floor, hers had its link's start (0). The floor's start fills them again
// (ActorStepFloorStart). DC_COOP_MUTATE=step_state_kept (twin): each copy's own, as before.
// coop-v04-doorstuck (Jep's v0.4 playtest 12-08: player 2 came onto the cave's floor 14 after player 1, by his state, and never moved
// again; her run motion played, her place fixed): a fresh session's entry was all zeros, and a zero action state is can_act 0, which
// retail's step reads as "busy": it zeroes the walk's velocity every tick (DunPlayerStep: ok == 0 || can_act == 0). The floor's start
// fills the entries from the game's player's (ActorStepFloorStart), but a link made mid-floor (a pick join: his state lands over hers)
// comes after it, so her entry stayed zero for good. Now a fresh entry is the game's own fresh step state: its action state as retail's
// ResetStatusInfo makes it (with the floor start's gauge and visibility), its item cursor, lock and event "none" values as the floor's
// start sets them; the same on every copy. DC_COOP_MUTATE=step_fresh_zero (twin): all zeros, as before.
static void FreshStep(ActorStep &entry) {
    entry = ActorStep{};
    entry.asked = -1;
    if (Mutated("step_fresh_zero")) {
        return;
    }
    BT_ACT_STATUS act;
    const auto    units = CMonUnitHold, effects = CEffectHold;

    std::memcpy(&act, &BtActStatus, sizeof act);
    std::memset(&BtActStatus, 0, sizeof BtActStatus);
    ResetStatusInfo(); // (retail's: also lets go of the world's holds, put back below)
    BtActStatus.action_gauge = 100.0f; // (the floor's start: its gauge full, the player and its shadow and weapon drawn)
    BtActStatus.player_visible = 1;
    BtActStatus.shadow_visible = 1;
    BtActStatus.weapon_visible = 1;
    std::memcpy(&entry.act, &BtActStatus, sizeof entry.act);
    std::memcpy(&BtActStatus, &act, sizeof act);
    CMonUnitHold = units;
    CEffectHold = effects;
    entry.item_sel = 1; // (the floor's start: itemNowSel, activeItem.now 1; no event, no lock, no shift, no Ruby light)
    entry.item_now = 1;
    entry.event_info = DNG_EVENT_NONE;
    entry.event_active = -1;
    entry.event_item = -1;
    entry.lock_no = -1;
    entry.shift_no = -1;
    entry.ruby_effect = -1;
    entry.bomb.throw_step = -1;
}

void ActorStepsResetForSession() {
    if (Mutated("step_state_kept")) {
        return;
    }
    for (ActorStep &entry : g_step) {
        FreshStep(entry);
    }
    ResetStepSound();
}

// (a step field of player index: the global while it is in the globals, else its entry; the resident's lies in the swapped one's entry)
template <typename T> T &StepField(int index, T &global, T ActorStep::*field) {
    const int in = DunStepBody - 1; // (the entry swapped in, -1 for none: the step's own, set and cleared by the swap)

    if (index <= 0 || index >= kMaxPlayers) {
        return in > 0 ? g_step[in].*field : global;
    }
    return index == in ? global : g_step[index].*field;
}

BT_ACT_STATUS &ActorAct(int index) {
    return StepField(index, BtActStatus, &ActorStep::act);
}

// coop-v04-scenejoin test line (from coop-floorjoinstuck's row hook): player index's step state as its step reads it.
std::string ActorStepSay(int index) {
    const BT_ACT_STATUS &a = ActorAct(index);
    char                 line[320];

    std::snprintf(line, sizeof line, "can_act %d locked %d guard %d slow %d action %d/%d busy %d jump %d gauge %.0f run %.3f by_speed %d mask %d velo (%.2f %.2f %.2f)",
                  (int) a.can_act, a.movement_locked, a.guard_mode, a.slow_walking, a.action_on, a.action_no, a.action_busy, a.jumping, a.action_gauge,
                  (float) StepField(index, run_speed, &ActorStep::run), (int) StepField(index, BtBySpeedFlag, &ActorStep::by_speed),
                  (int) StepField(index, DunStepMaskCount, &ActorStep::mask_count), StepField(index, velo__2, &ActorStep::velo)[0],
                  StepField(index, velo__2, &ActorStep::velo)[1], StepField(index, velo__2, &ActorStep::velo)[2]);
    return line;
}

int &ActorPoisonClock(int index) {
    return StepField(index, poison_counter, &ActorStep::poison);
}

int ActorLock(int index) {
    return StepField(index, lockOnTargetFlag, &ActorStep::lock_on) != 0 ? (int) StepField(index, lockOnTargetNo, &ActorStep::lock_no) : -1;
}

void ActorLockSet(int index, int monster) {
    StepField(index, lockOnTargetFlag, &ActorStep::lock_on) = monster >= 0 ? 1 : 0;
    StepField(index, lockOnTargetNo, &ActorStep::lock_no) = monster;
    if (monster >= 0) {
        StepField(index, targetCursorCnt, &ActorStep::cursor) = 8.0f; // (a new lock's count, as SetNearLockOnTarget's)
    } else {
        StepField(index, targetCursorShiftNo, &ActorStep::shift_no) = 0; // (setTargetCursor's slip lets go so)
        StepField(index, targetCursorShiftRot, &ActorStep::shift_rot) = 0;
    }
}

float &ActorLockCursor(int index) {
    return StepField(index, targetCursorCnt, &ActorStep::cursor);
}

int StepFrameAskTake(int player) {
    if (player < 2 || player > kMaxPlayers || DunStepBody != 0) {
        return -1; // (the game's player never asks: its step owns the frame)
    }
    const int task = g_step[player - 1].asked;

    if (task >= 0) {
        std::fprintf(stderr, "actor: player %d's step asked the frame for task %d (taken at tick %lld)\n", player, task, (long long) NetplayLinkTick());
    }
    g_step[player - 1].asked = -1;
    return task;
}

void ActorFeedPad(int index, const InputPadState &now, const InputPadState &before) {
    if (index < 0 || index >= kMaxPlayers) {
        return;
    }

    PadUpdateFrom(g_players[index].pad, before);
    PadUpdateFrom(g_players[index].pad, now);
}

bool ActorSwapIn(int index, const char *why) {
    if (index < 0 || index >= kMaxPlayers || g_swap.index >= 0 || UserStatus == nullptr) {
        std::fprintf(stderr, "actor: swap of player %d refused (%s): %s\n", ActorNumber(index), why,
                     g_swap.index >= 0 ? "another swap under way" : "no player status");
        return false;
    }
    if (index == 0) {
        return true;
    }

    g_swap.index = index;
    g_swap.body = Body(index);
    g_swap.chara_frame = CharaFrame;
    g_swap.unit_now = nowUnitNow;
    // R3 S1 (r3-design.md 0R, S-3): the swapped player's own record is the one that holds the old resident while the swap lasts
    // (its CCharacter takes his body's bytes in the exchange below, its place and facing his): ResidentPlayer() names the swapped
    // player meanwhile, and the old resident's body is this slot's. Every caller swaps in its own body's scope, so this is the
    // record CurBody() named before; now by its slot.
    Partner &other = g_bodies[index];

    sceVu0CopyVector(g_swap.partner_pos, other.pos);
    sceVu0CopyVector(g_swap.partner_heading, other.heading);
    g_swap.bags = OwnBags();

    if (g_swap.body != nullptr) {
        sceVu0CopyVector(other.pos, CharaMain.pos);
        other.pos[3] = 1.0f;
        ExchangeBodies(CharaMain, *g_swap.body);
        CharaFrame = reinterpret_cast<CFrameVu1 *>(CharaMain.frame);
    }

    ExchangeChara(index);
    nowUnitNow = UserStatus->cur_chara;

    // coop-six (G1): every entry's stand-in life (it was entry 1's alone, so a seat's stand-in was judged by the party's status life)
    if (const int chara = UserStatus->cur_chara; index >= 1 && chara >= 0 && chara < 6 && !OwnLife(chara)) {
        g_swap.stand_in = chara;
        g_swap.status_hp = UserStatus->hp[chara];
        g_swap.status_max_hp = UserStatus->max_hp[chara];
        g_swap.status_next_hp = UserStatus->next_hp[chara];
        g_swap.status_life_step = UserStatus->life_step[chara];
        g_swap.stand_in_life = other.stand_in_life[chara];
        // As coop_party's MaxLife and Life give a stand-in's (they read CurBody().loaded_chara, which holds the resident's now).
        const int most = UserStatus->max_hp[chara] > 0 ? UserStatus->max_hp[chara] : 70;
        const int life = g_swap.stand_in_life < 0 ? most : std::min(g_swap.stand_in_life, most);
        UserStatus->max_hp[chara] = (s16) most;
        UserStatus->hp[chara] = (s16) life;
        UserStatus->next_hp[chara] = (s16) life;
        UserStatus->life_step[chara] = 0;
        g_swap.in_hp = (s16) life;
    }

    if (g_swap.bags) {
        std::swap(UserStatus->item_pack, *Pack(index));
        std::swap_ranges(UserStatus->active_item_vol, UserStatus->active_item_vol + 3, ActiveVol(index));
        ExchangePurse(index);
    }

    std::swap(GamePad, g_players[index].pad);
    ExchangeStep(index); // root1 step 2: the step's own state, the entry's
    ExchangeQuickUse(index, true); // root1 step 9
    ExchangeStepSound(index);
    PulseExchange(index); // root1 step 7b: the hit's red pulse (setUnitAmbientAnime) is the body's own
    DunStepBody = ActorNumber(index); // root1 step 1: the step run now is a body's (it leaves the frame alone)

    g_swap.weapon_kept = NowWeaponHave != nullptr && SaveData != nullptr;
    if (g_swap.weapon_kept) {
        g_swap.weapon_have = *NowWeaponHave;
        SetWeaponAttachStatus(NowWeaponHave);
    }
    // root1 step 5: the weapon model retail's key routines read (NowWeapon: its "dcol1" frame is the blow's spot) and its trail, the
    // swapped body's own while the swap lasts.
    WeaponFxExchange(index, other.weapon != nullptr && other.weapon_loaded && other.weapon->frame != nullptr ? other.weapon : nullptr);
    ShotsExchange(index); // root1 step 6: its shots go to its own pools
    MainEffectIn(index); // root1 design E: its charged blows, rings and flashes go to its own main effect
    g_swap.dng_message = DngMessMan.message;
    g_swap.dng_timer = DngMessMan.timer;

    g_swap.sound.emplace(ActorNumber(index));
    g_swap.message.emplace(ActorNumber(index));
    return true;
}

void ActorSwapOut() {
    const int index = g_swap.index;

    if (index < 0) {
        return;
    }

    g_swap.message.reset();
    g_swap.sound.reset();

    if (DngMessMan.message != g_swap.dng_message || DngMessMan.timer != g_swap.dng_timer) {
        DngMesBy(ActorNumber(index));
    }
    MainEffectBack(index); // root1 design E
    ShotsExchange(index); // root1 step 6: and back (an exchange)
    WeaponFxBack(index); // root1 step 5
    if (g_swap.weapon_kept) {
        *NowWeaponHave = g_swap.weapon_have;
        g_swap.weapon_kept = false;
    }

    DunStepBody = 0;
    PulseExchange(index);
    ExchangeStepSound(index);
    ExchangeQuickUse(index, false); // root1 step 9
    ExchangeStep(index); // root1 step 2
    std::swap(GamePad, g_players[index].pad);

    if (g_swap.bags) {
        ExchangePurse(index);
        std::swap_ranges(UserStatus->active_item_vol, UserStatus->active_item_vol + 3, ActiveVol(index));
        std::swap(UserStatus->item_pack, *Pack(index));
    }

    if (const int chara = g_swap.stand_in; chara >= 0) {
        // Her life as the action left it (a gauge retail would step there over the next ticks: its end at once), or exactly
        // what it was when nothing changed it.
        const s16 hp = UserStatus->life_step[chara] != 0 ? UserStatus->next_hp[chara] : UserStatus->hp[chara];

        g_bodies[index].stand_in_life[chara] = hp == g_swap.in_hp ? g_swap.stand_in_life : hp;
        UserStatus->hp[chara] = g_swap.status_hp;
        UserStatus->max_hp[chara] = g_swap.status_max_hp;
        UserStatus->next_hp[chara] = g_swap.status_next_hp;
        UserStatus->life_step[chara] = g_swap.status_life_step;
        g_swap.stand_in = -1;
    }

    if (!Leak()) {
        ExchangeChara(index);
    }

    nowUnitNow = g_swap.unit_now;

    if (g_swap.body != nullptr) {
        ExchangeBodies(CharaMain, *g_swap.body);
    }

    CharaFrame = g_swap.chara_frame;
    sceVu0CopyVector(g_bodies[index].pos, g_swap.partner_pos);
    sceVu0CopyVector(g_bodies[index].heading, g_swap.partner_heading);
    g_swap.index = -1;
    g_swap.body = nullptr;
}

bool ActorPorted(const char *action) {

    return !Mutated(("actorswap_" + std::string(action) + "_off").c_str());
}

namespace {

// A loaded model of item in retail's item model pool for entry index's throw: one already there (player 1's quick-use slot,
// or this entry's earlier load) is shared, else it is loaded from the disc as BtSetActiveItemModel loads player 1's. Each
// entry keeps up to three; one for an item it no longer carries is let go first. -1 when the pool has no room.
int ThrowModel(int index, int item) {
    CMainItemModel *pool = activeItem.models;
    Player         &p = g_players[index];

    if (pool == nullptr) {
        return -1;
    }

    const auto loaded = [&](int no, int of) {
        return no >= 0 && no < 16 && pool->model[no] == ITEM_MODEL_LOADED && pool->model_cash[no] >= 0 && pool->cash_item[pool->model_cash[no]] == of;
    };

    for (int i = 0; i < 3; i++) {
        if (p.throw_item[i] >= 0 && !loaded(p.throw_model[i], p.throw_item[i])) { // the floor's pool was made afresh
            p.throw_model[i] = p.throw_item[i] = -1;
        }
    }
    for (int no = 0; no < 16; no++) {
        if (pool->model[no] == ITEM_MODEL_LOADED && loaded(no, item)) {
            return no;
        }
    }

    // Room: let go of this entry's models for items its pack no longer holds (the pack is swapped in: it is the entry's).
    for (int i = 0; i < 3; i++) {
        if (p.throw_item[i] < 0) {
            continue;
        }

        bool carried = false;

        for (int s = 0; s < UserStatus->item_pack.num && s < 103 && !carried; s++) {
            carried = UserStatus->item_pack.item[s] == p.throw_item[i];
        }
        for (int s = 0; s < 3 && !carried; s++) {
            carried = UserStatus->item_pack.quick_item_slot[s] == p.throw_item[i];
        }
        if (!carried) {
            pool->DeleteModel(p.throw_model[i]);
            p.throw_model[i] = p.throw_item[i] = -1;
        }
    }

    int free = -1;

    for (int i = 0; i < 3 && free < 0; i++) {
        if (p.throw_item[i] < 0) {
            free = i;
        }
    }
    if (free < 0 || pool->GetFreeCashNo() < 0 || pool->GetFreeModelNo() < 0) {
        std::fprintf(stderr, "actor: player %d's throw of item %d: no room in the item model pool\n", ActorNumber(index), item);
        return -1;
    }

    COOP_LOCAL_FN(cache) static std::vector<u_int> buffer(256 * 1024); // 1 MB: the item models and textures are a few KB
    char model_path[64], texture_path[64];
    int  model_size = 0, texture_size = 0;

    BtGetItemNamePath(model_path, texture_path, item);
    LoadFile(model_path, buffer.data(), &model_size);
    model_size = (u_int) (((model_size >> 6) + 1) << 6) >> 2;
    LoadFile(texture_path, &buffer[model_size], &texture_size);

    const int no = pool->SetCashModel(item, buffer.data(), &buffer[model_size], texture_size);

    p.throw_model[free] = no;
    p.throw_item[free] = item;
    std::fprintf(stderr, "actor: player %d's item %d model loaded (%s, slot %d)\n", ActorNumber(index), item, model_path, no);
    return no;
}

} // namespace

// coop-feathersync (Jep's pack 8 playtest, 11-04: "there was a desync on this dungeon level when P2 opened a mimic"; both of
// that floor's desyncs were player 1's place parting a second after a local menu, while his Square ran): retail's Items page,
// as it closes, sets the items the quick-use slots run (activeItem.item: a Dran's Feather there boosts his Square run and
// spends a use each frame) from the menu's own view of the slots (DngActItemModelBuild). A local menu runs on its owner's copy
// alone, so that copy alone took them: his menu gave his copy the feather the cheat had put in his slot; hers (her bag swapped
// in) gave her copy her slots as his. Each world step, on every copy, the slots run what the game's pack holds (the state every
// copy agrees on), a changed slot's model loaded as the floor's start loads it (BtSetActiveItemModel). Logged on a change.
// DC_COOP_MUTATE=activeitem_local (the twin): as before, the menu's copy alone.
void ActorActiveItemsAgree() {
    CMainItemModel *pool = activeItem.models;

    if (UserStatus == nullptr || pool == nullptr) {
        return;
    }

    // Test trace (DC_COOP_TEST_FEATHER_TRACE, x-feather-run): slot 1's uses left as they change (a feather spends one a frame).
    static const bool trace = TestEnvOn("DC_COOP_TEST_FEATHER_TRACE");
    COOP_LOCAL_FN(log) static int        left = -1;

    if (trace && UserStatus->active_item_vol[0] != left) {
        left = UserStatus->active_item_vol[0];
        std::fprintf(stderr, "coop-test: quick slot 1 (item %d, runs %d) has %d uses left at link tick %lld\n",
                     (int) UserStatus->item_pack.quick_item_slot[0], (int) activeItem.item[1], left, (long long) NetplayLinkTick());
    }
    if (Mutated("activeitem_local")) {
        return;
    }

    for (int slot = 1; slot <= 3; slot++) {
        const int held = UserStatus->item_pack.quick_item_slot[slot - 1];
        const int want = held >= ITEM_DUNGEON_START ? held : -1;
        const int was = activeItem.item[slot];

        if (was == want) {
            continue;
        }

        const int  no = activeItem.model[slot];
        const bool kept = want >= 0 && no >= 0 && no < 16 && pool->model[no] == ITEM_MODEL_LOADED && pool->model_cash[no] >= 0 &&
                          pool->cash_item[pool->model_cash[no]] == want;

        if (!kept && no != -1) {
            pool->DeleteModel(no);
            activeItem.model[slot] = -1;
        }
        if (!kept && want >= 0) {
            COOP_LOCAL_FN(cache) static std::vector<u_int> buffer(256 * 1024); // (as ThrowModel's: the item models and textures are a few KB)
            char model_path[64], texture_path[64];
            int  model_size = 0, texture_size = 0;

            BtGetItemNamePath(model_path, texture_path, want);
            LoadFile(model_path, buffer.data(), &model_size);
            model_size = (u_int) (((model_size >> 6) + 1) << 6) >> 2;
            LoadFile(texture_path, &buffer[model_size], &texture_size);
            activeItem.model[slot] = pool->SetCashModel(want, buffer.data(), &buffer[model_size], texture_size);
            activeItem.model[slot + 4] = 0;
        }
        activeItem.item[slot] = want;
        std::fprintf(stderr, "coop-inv: quick slot %d runs item %d on this copy (was %d), as the pack holds it (model %d)\n", slot, want, was,
                     activeItem.model[slot]);
    }
}

namespace {

// A model slot of the floor's item pool still holds item (the pool is made afresh each floor; a slot let go may hold another's).
bool PoolHolds(const CMainItemModel &pool, int no, int item, int state) {
    return no >= 0 && no < 16 && pool.model[no] == state && pool.model_cash[no] >= 0 && pool.model_cash[no] < 6 && pool.cash[pool.model_cash[no]] != nullptr &&
           pool.cash_item[pool.model_cash[no]] == item;
}

int FreeModels(const CMainItemModel &pool) {
    int n = 0;

    for (int no = 0; no < 16; no++) {
        n += pool.model[no] == ITEM_MODEL_FREE ? 1 : 0;
    }
    return n;
}

constexpr int kPoolKeep = 4; // (model slots a body's reference leaves free: the game's player's hand and throws)

} // namespace

// root1 step 9: the swapped-in body's quick-use slots as retail's step reads them (activeItem.item from its own pack, as the floor's
// start and ActorActiveItemsAgree give the game's player's), and for a hand item (a drink or a throw: SetHandModel takes the slot's
// model) a model slot of its own: a reference to a cache that holds the item (one more lock on it), or the item loaded into a free
// cache as BtSetActiveItemModel loads the game's player's. With no room (6 caches, kPoolKeep model slots kept free) the slot runs
// nothing this tick (item -1: retail's Square does nothing), said once. Runs inside the body's swap, before its step.
void BodySlotModels() {
    CMainItemModel *pool = activeItem.models;

    if (DunStepBody == 0 || UserStatus == nullptr || pool == nullptr) {
        return;
    }
    COOP_LOCAL_FN(log) static int said = -1;

    if (activeItem.model[8] != -1 && !PoolHolds(*pool, activeItem.model[8], pool->model_cash[activeItem.model[8]] >= 0 ? pool->cash_item[pool->model_cash[activeItem.model[8]]] : -2, ITEM_MODEL_HAND)) {
        activeItem.model[8] = -1; // (a hand let go by the pool's own clear)
    }
    for (int slot = 1; slot <= 3; slot++) {
        const int held = UserStatus->item_pack.quick_item_slot[slot - 1];
        const int want = held >= ITEM_DUNGEON_START && UserStatus->item_pack.quick_item_qty[slot - 1] > 0 ? held : -1;
        int      &model = activeItem.model[slot];

        activeItem.item[slot] = want;
        const int  kind = [&] { const s32 was = activeItem.now; activeItem.now = slot; const int k = activeItem.CheckStatusType(); activeItem.now = was; return k; }();
        const bool hand = want >= 0 && (kind == ACTIVE_ITEM_DRINK || kind == ACTIVE_ITEM_ACTION);

        if (model != -1 && (!hand || !PoolHolds(*pool, model, want, ITEM_MODEL_LOADED))) {
            if (model >= 0 && model < 16 && pool->model[model] == ITEM_MODEL_LOADED) {
                pool->DeleteModel(model);
            }
            model = -1;
        }
        if (!hand || model != -1) {
            continue;
        }

        int cash = -1;

        for (int c = 0; c < 6 && cash < 0; c++) {
            cash = pool->cash[c] != nullptr && pool->cash_item[c] == want ? c : -1;
        }
        if (FreeModels(*pool) > kPoolKeep && cash >= 0) {
            const int no = pool->GetFreeModelNo();

            pool->model[no] = ITEM_MODEL_LOADED;
            pool->model_cash[no] = cash;
            pool->cash_lock[cash]++;
            model = no;
        } else if (FreeModels(*pool) > kPoolKeep && pool->GetFreeCashNo() >= 0) {
            COOP_LOCAL_FN(cache) static std::vector<u_int> buffer(256 * 1024); // (as ActorActiveItemsAgree's)
            char model_path[64], texture_path[64];
            int  model_size = 0, texture_size = 0;

            BtGetItemNamePath(model_path, texture_path, want);
            LoadFile(model_path, buffer.data(), &model_size);
            model_size = (u_int) (((model_size >> 6) + 1) << 6) >> 2;
            LoadFile(texture_path, &buffer[model_size], &texture_size);
            model = pool->SetCashModel(want, buffer.data(), &buffer[model_size], texture_size);
        }
        if (model == -1) {
            activeItem.item[slot] = -1;
            if (said != DunStepBody * 100 + want) {
                said = DunStepBody * 100 + want;
                std::fprintf(stderr, "actor: player %d's quick-use slot %d (item %d): no room in the item model pool, runs nothing\n", (int) DunStepBody, slot, want);
            }
        }
    }
}

// root1 step 9: entry index's throw or drink let go unfinished (a menu that opens over it: CombatCancel), as retail's hit lets go of
// the game's player's (BtCheckDamageProc: the aim off, action 0, the hand's model dropped); its item is kept.
void ActorItemDrop(int index) {
    ActorSwap swap(index, "item drop");

    if (index != 0 && !swap.in()) {
        return;
    }
    if (BtActStatus.action_on != 2 && BtActStatus.action_on != 3) {
        return;
    }
    BombInfo.aiming = false;
    BombInfo.throw_step = -1;
    BtActStatus.can_act = 1;
    BtActStatus.action_on = 0;
    BtActStatus.action_busy = 0;
    BtActStatus.motion_no = 0;
    if (activeItem.model[8] != -1) {
        activeItem.models->DeleteModel(activeItem.model[8]);
        activeItem.model[8] = -1;
    }
    std::printf("coop: P%d's item action dropped\n", ActorNumber(index));
}

bool ActorBoosted(int index) {
    return StepField(index, BtBySpeedFlag, &ActorStep::by_speed) != 0;
}

const BOMB_INFO &ActorBomb(int index) {
    return StepField(index, BombInfo, &ActorStep::bomb);
}

// root1 step 9: each body's hand model (Player::slot_model[8], parked outside its swap: ExchangeQuickUse) drawn at its own hand, as
// CMainItemModel::Draw draws the game's player's at CharaMain's: the pool's draw with that one model in hand and the body's frame as
// CharaMain's for the call (CoopDraw, after the bodies). Draw only.
void DrawBodyHandModels() {
    CMainItemModel *pool = activeItem.models;

    if (pool == nullptr) {
        return;
    }
    s32 kept[16];

    std::memcpy(kept, pool->model, sizeof kept);
    for (PlayerNum p : Joiners()) {
        const int   h = g_players[p.slot()].slot_model[8];
        CCharacter *body = Body(p.slot());

        if (h < 0 || h >= 16 || kept[h] != ITEM_MODEL_LOADED || body == nullptr || body->frame == nullptr) {
            continue;
        }
        for (int no = 0; no < 16; no++) {
            pool->model[no] = no == h ? ITEM_MODEL_HAND : ITEM_MODEL_FREE;
        }
        std::swap(CharaMain.frame, body->frame);
        pool->Draw();
        std::swap(CharaMain.frame, body->frame);
    }
    std::memcpy(pool->model, kept, sizeof kept);
}

int ActorThrowItem(int index, int item, const float *to, bool locked) {
    // coop-router: the thrower's refusal is the thrower's; the throw itself is placed at the hand (below). MayStep: the throw runs
    // alike on every copy, in the step.
    present::Scope thrower(present::For{ActorNumber(index)}, COOP_PRESENT_HERE);
    thrower.MayStep();
    ActorSwap      swap(index, "throw");

    if (index != 0 && !swap.in()) {
        return -1;
    }

    const int source = ThrowModel(index, item);

    if (source < 0) {
        SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        return 0;
    }

    // From the swapped-in body's hand, as BattleActionThlow throws: a lob to the point, or straight at a locked target.
    sceVu0FVECTOR from = {CharaMain.pos[0], CharaMain.pos[1] + 12.0f, CharaMain.pos[2], 1.0f};
    sceVu0FVECTOR vector;
    float         offset[4] = {0.0f, 0.0f, 0.0f, 1.0f};

    if (CFrame *hand = CharaMain.frame != nullptr ? CharaMain.frame->SearchFrame("item") : nullptr; hand != nullptr) {
        hand->GetWorldPosition(from, offset);
    }

    if (locked) {
        vector[0] = to[0] - from[0];
        vector[1] = 5.0f + (to[1] - from[1]);
        vector[2] = to[2] - from[2];
        vector[3] = 0.0f;
        sceVu0Normalize(vector, vector);
        sceVu0ScaleVectorXYZ(vector, vector, 4.5f);
    } else {
        sceVu0FVECTOR at = {to[0], to[1], to[2], 1.0f};

        ParabolicInitialVector(vector, from, at, 0.12f, 20.0f);
        sceVu0ScaleVectorXYZ(vector, vector, 0.8f);
    }

    const int thrown = activeItem.models->SetThrowModel(source, from, vector);

    {
        const present::Scope placed(present::At{from}, COOP_PRESENT_HERE); // heard by distance from the hand, as hers were
        SndSePlay(SE_THROW, -1, 0);
    }
    std::fprintf(stderr, "actor: player %d threw item %d (model slot %d) from (%.0f %.0f %.0f)%s\n", ActorNumber(index), item, thrown, from[0], from[1],
                 from[2], locked ? " at its lock" : "");
    return 1;
}

int ActorUseItem(int index, int item, bool quick) {
    // coop-router: the user's own sounds (the refusal, the recovery, retail's power-up inside usedActiveItem). MayStep: the use runs
    // alike on every copy, in the step.
    present::Scope user(present::For{ActorNumber(index)}, COOP_PRESENT_HERE);
    user.MayStep();
    ActorSwap      swap(index, "item");

    if (index != 0 && !swap.in()) {
        return -1;
    }

    s16      &slot = UserStatus->item_pack.quick_item_slot[0];
    const s16 kept = slot;

    slot = (s16) item;
    const bool used = checkItemUsed(0) != 0;
    slot = kept;

    if (!used) {
        if (!quick || Mutated("quick_refuse_sound")) { // coop-playfix: the field's Square refuses quietly, as retail's
            SndSePlay(MENU_SOUND_REFUSE, -1, 0);
        }
        return 0;
    }

    usedActiveItem(UserStatus, item);
    SndSePlay(SE_CHARA_RECOVER, -1, 0);
    return 1;
}

bool ActorSequenceTake(const char *sequence, int index) {
    Waiting *free = nullptr;

    for (Waiting &w : g_sequences) {
        if (w.sequence[0] == 0) {
            free = free != nullptr ? free : &w;
            continue;
        }
        if (std::strncmp(w.sequence, sequence, sizeof w.sequence) != 0) {
            continue;
        }
        if (w.holder == index) {
            return true;
        }
        if (w.waiter != index) {
            w.waiter = index;
            std::fprintf(stderr, "actor: %s serializes: player %d waits for player %d\n", sequence, ActorNumber(index), ActorNumber(w.holder));
        }
        return false;
    }

    if (free == nullptr) { // (more held at once than records: refused, said)
        std::fprintf(stderr, "actor: %s refused: every sequence record is held\n", sequence);
        return false;
    }
    *free = Waiting{};
    std::snprintf(free->sequence, sizeof free->sequence, "%s", sequence);
    free->holder = index;
    return true;
}

void ActorSequenceRelease(const char *sequence, int index) {
    for (Waiting &w : g_sequences) {
        if (w.sequence[0] != 0 && std::strncmp(w.sequence, sequence, sizeof w.sequence) == 0 && w.holder == index) {
            if (w.waiter >= 0) {
                std::fprintf(stderr, "actor: %s free: player %d's wait ends\n", sequence, ActorNumber(w.waiter));
            }
            w = Waiting{};
            return;
        }
    }
}

void ActorSequencesReset() {
    for (Waiting &w : g_sequences) {
        w = Waiting{};
    }
}

// The swap-roundtrip self-test (DC_COOP_TEST_SWAP_ROUNDTRIP=1,2,6): for each player number, the state set before a swap
// in and after its swap out, nothing run between, page-diffed; and what the globals held while it was in.
void ActorTestTick() {
    static const char *spec = TestEnv("DC_COOP_TEST_SWAP_ROUNDTRIP");
    COOP_LOCAL_FN(test) static bool        done = false;
    COOP_LOCAL_FN(test) static int         up = 0;

    if (spec == nullptr || done || !ActorPresent(1)) {
        return;
    }
    // The partner up and stepped for a second first, so its body and the floor are settled.
    if (++up < 60) {
        return;
    }

    done = true;

    const char *at = spec;

    while (*at != '\0') {
        char     *end = nullptr;
        const int number = (int) std::strtol(at, &end, 10);

        if (end == at) {
            break;
        }
        at = *end == ',' ? end + 1 : end;

        const int index = number - 1;

        if (index < 0 || index >= kMaxPlayers) {
            std::fprintf(stderr, "actor: swap roundtrip player %d: no such entry\n", number);
            continue;
        }

        std::vector<unsigned char> before, after, list, need_own;
        std::string                why;

        if (!SnapshotTakeBytes(before, why, {})) {
            std::fprintf(stderr, "actor: swap roundtrip player %d: state set not taken (%s)\n", number, why.c_str());
            continue;
        }

        const int   resident_chara = UserStatus->cur_chara;
        const float resident_pos[3] = {CharaMain.pos[0], CharaMain.pos[1], CharaMain.pos[2]};
        const int   own_chara = ActorChara(index);
        CCharacter *own_body = Body(index);
        const float own_pos[3] = {own_body != nullptr ? own_body->pos[0] : 0.0f, own_body != nullptr ? own_body->pos[1] : 0.0f,
                                  own_body != nullptr ? own_body->pos[2] : 0.0f};
        const int   self_pointers = SelfPointers(CharaMain) + (own_body != nullptr ? SelfPointers(*own_body) : 0);

        if (!ActorSwapIn(index, "roundtrip test")) {
            continue;
        }

        // While in: the globals hold the entry's actor, the partner slot the resident's.
        const int  in_chara = UserStatus->cur_chara;
        const bool body_in = own_body == nullptr || (CharaMain.pos[0] == own_pos[0] && CharaMain.pos[1] == own_pos[1] && CharaMain.pos[2] == own_pos[2]);
        const bool other_resident = own_body == nullptr || (CurBody().pos[0] == resident_pos[0] && CurBody().pos[2] == resident_pos[2] &&
                                                            CurBody().chara->pos[0] == resident_pos[0]);
        const bool frame_follows = (void *) CharaFrame == (void *) CharaMain.frame;
        const int  presenting = ActorPresenting();

        ActorSwapOut();

        if (!SnapshotTakeBytes(after, why, {})) {
            std::fprintf(stderr, "actor: swap roundtrip player %d: state set not taken again (%s)\n", number, why.c_str());
            continue;
        }

        std::size_t differ = 0, first = (std::size_t) -1;

        for (std::size_t i = 0; i < before.size() && i < after.size(); i++) {
            if (before[i] != after[i]) {
                if (differ++ == 0) {
                    first = i;
                }
            }
        }

        std::size_t pages = 0, needed = 0, listed = 0;
        std::vector<std::uint32_t> need;

        if (SnapshotPageList(after, list, &listed)) {
            SnapshotPageNeed(list, before, need, &pages, &needed);
        }

        std::fprintf(stderr,
                     "actor: swap roundtrip player %d: %s, member %d (own %d, resident %d), body %s, other %s, frame %s, presenting %d, "
                     "self-pointers %d, size %zu/%zu, pages %zu needed %zu, bytes differ %zu (first at %lld)\n",
                     number, index == 0 ? "resident" : (ActorPresent(index) ? "present" : "absent"), in_chara, own_chara, resident_chara,
                     own_body == nullptr ? "none" : (body_in ? "in" : "NOT IN"), other_resident ? "resident" : "NOT RESIDENT",
                     frame_follows ? "follows" : "STALE", presenting, self_pointers, before.size(), after.size(), pages, needed, differ,
                     differ != 0 ? (long long) first : -1LL);
    }

    std::fprintf(stderr, "actor: roundtrip done\n");
}

// root1 step 0 (v0.4, root 1's go/no-go, debug\scratch\root1\notes.md): what running players 2-6 through retail's player step costs
// per tick, measured. DC_COOP_TEST_SWAP_COST=N: on a floor, once the partner is up, each tick N swap round trips (in, out, nothing run
// between: the round-trip test's, so nothing in play changes), round robin over the present players with a body; and inside retail's
// DunMoveChara (marks at its start, CoopBeforeMotion and CoopStep), its time less the co-op step inside it (the resident's own player step and the game frame: the step each body
// would run under its swap). Every 600 measured ticks: "swapcost: ..." with the means and the worst. Nothing runs without the switch.
namespace {
struct SwapCost {
    std::int64_t ticks = 0, pairs = 0;
    double       swap_us = 0.0, swap_worst_pair_us = 0.0, swap_worst_tick_us = 0.0;
    double       step_us = 0.0, step_worst_us = 0.0;
    std::int64_t mark_ns[3] = {-1, -1, -1};
    double       mark_coop_ms[3] = {};
    double       half_us = 0.0, half_worst_us = 0.0, motion_us = 0.0, motion_worst_us = 0.0;
    std::int64_t ticks_with_marks = 0;
    int          up = 0, next = 1;
};
SwapCost g_swapcost;
COOP_LOCAL(g_swapcost, "a test's own timing (root1 step 0)");

int SwapCostN() {
    static const int n = TestEnvInt("DC_COOP_TEST_SWAP_COST", 0);
    return n;
}

std::int64_t SwapCostNowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void SwapCostReport() {
    SwapCost &c = g_swapcost;

    if (c.ticks < 600) {
        return;
    }
    std::fprintf(stderr,
                 "swapcost: link tick %lld: %lld ticks, %d swaps a tick: swap pair mean %.1f us, worst pair %.1f us, swaps a tick mean %.1f us, "
                 "worst tick %.1f us; retail step (DunMoveChara less co-op) mean %.1f us, worst %.1f us over %lld ticks; of it the player half "
                 "(to CoopBeforeMotion) mean %.1f us, worst %.1f us, motionDrive mean %.1f us, worst %.1f us over %lld ticks\n",
                 (long long) NetplayLinkTick(), (long long) c.ticks, SwapCostN(), c.pairs ? c.swap_us / (double) c.pairs : 0.0, c.swap_worst_pair_us,
                 c.swap_us / (double) c.ticks, c.swap_worst_tick_us, c.ticks_with_marks ? c.step_us / (double) c.ticks_with_marks : 0.0, c.step_worst_us,
                 (long long) c.ticks_with_marks, c.ticks_with_marks ? c.half_us / (double) c.ticks_with_marks : 0.0, c.half_worst_us,
                 c.ticks_with_marks ? c.motion_us / (double) c.ticks_with_marks : 0.0, c.motion_worst_us, (long long) c.ticks_with_marks);
    const int up = c.up, next = c.next;
    c = SwapCost{};
    c.up = up;
    c.next = next;
}
} // namespace

void ActorSwapCostMark(int at) {
    SwapCost &c = g_swapcost;

    if (SwapCostN() <= 0 || at < 0 || at > 2) {
        return;
    }
    if (at > 0 && c.mark_ns[0] < 0) {
        return;
    }
    c.mark_ns[at] = SwapCostNowNs();
    c.mark_coop_ms[at] = CoopPerfStepMsSoFar();
    if (at < 2) {
        return;
    }
    // (DunMoveChara's end: the player half from its start to CoopBeforeMotion, motionDrive from there to CoopStep, the co-op step's
    // time inside each left out; a tick without the middle mark (another task than play) is not counted)
    if (c.mark_ns[1] >= 0 && c.up >= 60) {
        const double half = (double) (c.mark_ns[1] - c.mark_ns[0]) / 1000.0 - (c.mark_coop_ms[1] - c.mark_coop_ms[0]) * 1000.0;
        const double motion = (double) (c.mark_ns[2] - c.mark_ns[1]) / 1000.0 - (c.mark_coop_ms[2] - c.mark_coop_ms[1]) * 1000.0;

        c.half_us += half;
        c.half_worst_us = std::max(c.half_worst_us, half);
        c.motion_us += motion;
        c.motion_worst_us = std::max(c.motion_worst_us, motion);
        c.step_us += half + motion;
        c.step_worst_us = std::max(c.step_worst_us, half + motion);
        c.ticks_with_marks++;
    }
    c.mark_ns[0] = c.mark_ns[1] = c.mark_ns[2] = -1;
}

void ActorSwapCostTick() {
    const int n = SwapCostN();
    SwapCost &c = g_swapcost;

    if (n <= 0 || ActorSwapped() >= 0 || UserStatus == nullptr) {
        return;
    }
    // (who can be swapped: a present player other than the resident, with a body)
    int  bodies[kMaxPlayers];
    int  count = 0;

    for (PlayerNum p : Joiners()) {
        if (ActorPresent(p.slot()) && Body(p.slot()) != nullptr) {
            bodies[count++] = p.slot();
        }
    }
    if (count == 0 || ++c.up < 60) { // (as the round-trip test: the partner up and stepped for a second first)
        return;
    }

    double tick_us = 0.0;

    for (int k = 0; k < n; k++) {
        const int          index = bodies[(c.next++) % count];
        const std::int64_t t0 = SwapCostNowNs();

        if (!ActorSwapIn(index, "swap cost")) {
            break;
        }
        ActorSwapOut();

        const double us = (double) (SwapCostNowNs() - t0) / 1000.0;

        tick_us += us;
        c.swap_worst_pair_us = std::max(c.swap_worst_pair_us, us);
        c.pairs++;
    }
    c.swap_us += tick_us;
    c.swap_worst_tick_us = std::max(c.swap_worst_tick_us, tick_us);
    c.ticks++;
    SwapCostReport();
}

} // namespace coop
